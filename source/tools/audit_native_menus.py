"""Audit native MENU resources separately from the UI package coverage."""
import argparse
from collections import defaultdict
import json
from pathlib import Path
import sys
sys.dont_write_bytecode = True
from merge_ui_suggestions import atomic_json, load


def label(source):
    return source.split('\t')[0].replace('&&', '\0').replace('&', '').replace('\0', '&').strip()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--menus', type=Path, required=True)
    parser.add_argument('--dictionary', type=Path, required=True)
    parser.add_argument('--components', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--apply-aliases', action='store_true')
    args = parser.parse_args()
    project = Path(__file__).resolve().parents[2]
    if args.output.resolve().is_relative_to(project):
        raise ValueError('Report must be external')
    document = load(args.dictionary)
    entries = document['translations']
    candidates = defaultdict(set)
    for mappings in load(args.components)['components'].values():
        for source, target in mappings.items():
            candidates[source].add(target)
    additions = {}
    missing = []
    for source in load(args.menus)['strings']:
        key = label(source)
        target = entries.get(key)
        if target is None and len(candidates[key]) == 1:
            target = next(iter(candidates[key]))
            additions[key] = target
        if target is None:
            missing.append(key)
            continue
        # Native frameworks may draw raw accelerator text or an already stripped
        # copy. Keep both in the display dictionary, never modify the MENU model.
        suffix = '\t' + source.split('\t', 1)[1] if '\t' in source else ''
        if source not in entries:
            additions[source] = target + suffix
    if args.apply_aliases:
        entries.update(additions)
        atomic_json(args.dictionary, document)
    result = {'passed':not missing, 'missing':sorted(set(missing)),
              'missingCount':len(set(missing)), 'aliasCount':len(additions)}
    atomic_json(args.output, result)
    print(json.dumps({key:value for key,value in result.items() if key != 'missing'}))
    return 0 if not missing else 1


if __name__ == '__main__':
    main()
