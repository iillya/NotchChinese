"""Measure documented dynamic parameter coverage; reuse only exact terms."""
import argparse
from collections import defaultdict
from pathlib import Path
import re
import sys
sys.dont_write_bytecode = True
from merge_ui_suggestions import atomic_json, load


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--official', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--reuse', action='store_true')
    args = parser.parse_args()
    project = Path(__file__).resolve().parents[2]
    if args.output.resolve().is_relative_to(project):
        raise ValueError('Audit report must be external')
    official = load(args.official)
    path = project / 'translations' / 'parameters_zh.json'
    document = load(path)
    entries = document['translations']
    choices = defaultdict(lambda: defaultdict(list))
    candidates = [project / 'translations' / 'dictionary_zh.json']
    candidates += [project.parent / name / 'translations' / 'dictionary_zh.json'
                   for name in ('TouchDesignerChinese', 'HoudiniChinese', 'NukeChinese', 'MariChinese', 'ToolbagChinese')]
    for candidate in candidates:
        if not candidate.is_file():
            continue
        data = load(candidate)
        for source, target in data.get('translations', {}).items():
            if isinstance(target, str) and source in official['labels'] and re.search(r'[\u3400-\u9fff]', target):
                choices[source][target].append(str(candidate))
    added = {}
    if args.reuse:
        for source, targets in choices.items():
            if source not in entries and len(targets) == 1:
                target = next(iter(targets))
                entries[source] = target
                added[source] = {'translation':target, 'sources':targets[target]}
        atomic_json(path, document)
    missing = {key:urls for key,urls in official['labels'].items() if key not in entries}
    option_document = load(project / 'translations' / 'parameter_options_zh.json')
    option_entries = option_document['translations']
    # Numeric values, coordinates, standard abbreviations and product names
    # retain their official spelling. This explicit list is not a generic
    # permission to ignore arbitrary English enum labels.
    preserved = set('''+Z|-Z|100%|1024|128|16|16384|2048|256|32|32768|4096|50%|512|64|66%|75%|8192|A|ACEScg|B|DLSS|F1|F2 - F1|FBM|FLIP|FSAA|Fbm|ID|Intel OIDN|Kinect v1|Kinect v2|MOSYS|MSAA|MSAA 16x|MSAA 4x|MSAA 8x|Mck 1|Mck 4|NCAM|NVIDIA|NVIDIA Optix|PIC|PIP|RGBA|SPH|SPNET|SSAO|SSS|STYPE|Spout|UV 1|UV 2|UV 3|UV 4|UV X|UV Y|Verity Drones|Worley F1|Worley F2+F1|Worley F2-F1|X|XY|Y|Z'''.split('|'))
    official_options = official.get('options', {})
    option_missing = {key:urls for key,urls in official_options.items()
                      if key not in entries and key not in option_entries and key not in preserved}
    option_preserved = sorted(key for key in official_options if key in preserved)
    official_ports = official.get('ports', {})
    port_missing = {key:urls for key,urls in official_ports.items()
                    if key not in entries and key not in option_entries}
    result = {'documentedCount':len(official['labels']), 'coveredCount':len(official['labels'])-len(missing),
              'missingCount':len(missing), 'missing':missing, 'added':added,
              'optionCount':len(official_options), 'optionMissingCount':len(option_missing),
              'optionPreservedCount':len(option_preserved),
              'optionTranslatedCount':len(official_options)-len(option_preserved)-len(option_missing),
              'optionMissing':option_missing, 'optionPreserved':option_preserved,
              'portCount':len(official_ports), 'portMissingCount':len(port_missing), 'portMissing':port_missing,
              'downloadFailures':official['failures']}
    atomic_json(args.output, result)
    print({key:value for key,value in result.items() if key not in ('missing','added','downloadFailures','optionMissing','optionPreserved','portMissing')})
    return int(bool(missing or option_missing or port_missing or official['failures']))


if __name__ == '__main__':
    raise SystemExit(main())
