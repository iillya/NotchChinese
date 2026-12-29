"""Audit actual dialog captions separately from auxiliary resource metadata."""
import argparse
import json
from pathlib import Path
import re
import sys
sys.dont_write_bytecode = True
from merge_ui_suggestions import load, atomic_json
from audit_ui_coverage import template_pattern


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--resources', type=Path, required=True)
    parser.add_argument('--runtime', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    project = Path(__file__).resolve().parents[2]
    if args.output.resolve().is_relative_to(project):
        raise ValueError('Audit reports must remain external')
    resources = load(args.resources)
    dictionary = load(args.runtime)['translations']
    windows = load(project / 'translations/window_labels_zh.json')
    preserved = set(windows['preserve'])
    technical = {'Builder', 'Demolition-Engine', 'HSB', 'CAP', 'NUM', 'SCRL', 'EXT', 'OVR', 'REC'}
    control_metadata = {'Spin1', 'Spin2', 'Spin3'}
    patterns = [pattern for source in dictionary for pattern in [template_pattern(source)] if pattern]
    def status(source):
        if not isinstance(source, str) or not re.search('[A-Za-z]', source):
            return 'non-translatable'
        if source in dictionary:
            return 'exact'
        if source in preserved or source in technical:
            return 'preserved-technical'
        if source in control_metadata:
            return 'control-metadata'
        if any(pattern.fullmatch(source) for pattern in patterns):
            return 'template'
        # A filter table/document template is passed to the host as metadata,
        # not as a single painted label. Its displayed captions are audited
        # separately; do not translate its patterns, ProgIDs or extension data.
        if '|*.' in source or source.startswith('Notch\n\nFX\n'):
            return 'resource-metadata'
        return 'missing'
    result = []
    for window in resources['windows']:
        labels = [window['title']] + [item['text'] for item in window['controls']]
        labels = [value for value in labels if isinstance(value, str) and re.search('[A-Za-z]', value)]
        counts = {name: sum(status(value) == name for value in labels)
                  for name in ('exact', 'template', 'preserved-technical', 'control-metadata', 'missing')}
        result.append({'file': window['file'], 'resource': window['resource'], 'title': window['title'],
                       'counts': counts, 'missing': sorted({value for value in labels if status(value) == 'missing'})})
    strings = {value: status(value) for value in resources['strings']}
    missing = [value for value, state in strings.items() if state == 'missing']
    summary = {'schema': 'notch-window-coverage-v1', 'runtimeVerified': False,
               'dialogCount': len(result), 'dialogMissingCount': sum(item['counts']['missing'] for item in result),
               'resourceStringCount': len(strings), 'resourceMissingCount': len(missing),
               'resourceCounts': {state: sum(value == state for value in strings.values()) for state in sorted(set(strings.values()))},
               'parseErrorCount': len(resources['errors'])}
    atomic_json(args.output, {**summary, 'dialogs': result, 'missingResourceStrings': missing})
    print(json.dumps(summary, ensure_ascii=False))
    return int(bool(summary['dialogMissingCount'] or missing or resources['errors']))


if __name__ == '__main__':
    raise SystemExit(main())
