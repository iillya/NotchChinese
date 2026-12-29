"""Audit current documented node captions against production display mappings."""
import argparse
from pathlib import Path
import sys

sys.dont_write_bytecode = True
from build_ui_overlays import node_mapping
from merge_ui_suggestions import atomic_json, load


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--official', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    project = Path(__file__).resolve().parents[2]
    if args.output.resolve().is_relative_to(project):
        raise ValueError('Node audit must remain outside the source tree')
    official = load(args.official)
    if not official.get('nodeTitles'):
        raise ValueError('Recollect the official corpus with node titles included')
    translations = project / 'translations'
    mapping = node_mapping(
        load(translations / 'ui_components_zh.json')['components'],
        load(translations / 'node_aliases_zh.json')['translations'],
        load(translations / 'parameters_zh.json')['translations'],
        load(translations / 'parameter_options_zh.json')['translations'])
    missing = {source: urls for source, urls in official['nodeTitles'].items()
               if source not in mapping}
    result = {'documentedCount': len(official['nodeTitles']),
              'coveredCount': len(official['nodeTitles']) - len(missing),
              'missingCount': len(missing), 'missing': missing,
              'downloadFailures': official['failures'], 'runtimeVerified': False}
    atomic_json(args.output, result)
    print({key: value for key, value in result.items()
           if key not in ('missing', 'downloadFailures')})
    return int(bool(missing or official['failures']))


if __name__ == '__main__':
    raise SystemExit(main())
