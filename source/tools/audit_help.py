"""Audit documented help prose independently from parameter-name coverage.

This measures exact corpus coverage only; runtime tooltip capture remains a
separate acceptance check. Conflicting component translations are reported.
"""
import argparse
from collections import defaultdict
from pathlib import Path
import sys

sys.dont_write_bytecode = True
from merge_ui_suggestions import atomic_json, load


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--official', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    project = Path(__file__).resolve().parents[2]
    if args.output.resolve().is_relative_to(project):
        raise ValueError('Help audit must remain outside the source tree')
    official = load(args.official)
    if 'help' not in official or official.get('includesNodeDescriptions') is not True:
        raise ValueError('Recollect the official corpus with parameter help and node descriptions')
    choices = defaultdict(set)
    for name in ('dictionary_zh.json', 'parameters_zh.json', 'parameter_options_zh.json', 'window_labels_zh.json', 'help_zh.json'):
        for source, target in load(project / 'translations' / name)['translations'].items():
            choices[source].add(target)
    for entries in load(project / 'translations/ui_components_zh.json')['components'].values():
        for source, target in entries.items():
            choices[source].add(target)
    missing = {}
    conflicts = {}
    for source, contexts in official['help'].items():
        if not choices[source]:
            missing[source] = contexts
        elif len(choices[source]) > 1:
            conflicts[source] = {'translations':sorted(choices[source]), 'contexts':contexts}
    summary = {'documentedHelpCount':len(official['help']),
               'nodeDescriptionCount':sum(
                   any(c.get('kind') == 'node' for c in contexts)
                   for contexts in official['help'].values()),
               'missingCount':len(missing),
               'conflictCount':len(conflicts),
               'coveredCount':len(official['help']) - len(missing) - len(conflicts),
               'runtimeVerified':False, 'downloadFailures':official['failures'],
               'documentedContextCount':sum(len(contexts) for contexts in official['help'].values()),
               'coveredContextCount':sum(len(contexts) for source,contexts in official['help'].items() if source not in missing and source not in conflicts)}
    atomic_json(args.output, {**summary, 'missing':missing, 'conflicts':conflicts})
    print(summary)
    return int(bool(missing or conflicts or official['failures']))


if __name__ == '__main__':
    raise SystemExit(main())
