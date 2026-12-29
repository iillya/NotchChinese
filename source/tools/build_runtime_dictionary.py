"""Share reviewed component labels with native dynamic display menus."""
import argparse
from collections import defaultdict
from pathlib import Path
import sys
sys.dont_write_bytecode = True
from merge_ui_suggestions import atomic_json, load
from build_ui_overlays import node_mapping
from display_terms import window_terms, channel_terms, help_terms


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--base', type=Path, required=True)
    parser.add_argument('--components', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    if args.output.resolve().is_relative_to(Path(__file__).resolve().parents[2]):
        raise ValueError('Generated dictionary must be external')
    document = load(args.base)
    aliases = load(Path(__file__).resolve().parents[2] / 'translations' / 'node_aliases_zh.json')
    for source, target in aliases['translations'].items():
        document['translations'].setdefault(source, target)
    parameter_path = Path(__file__).resolve().parents[2] / 'translations' / 'parameters_zh.json'
    parameters = load(parameter_path)
    if parameters.get('schema') != 'notch-parameter-display-v1':
        raise ValueError('Unsupported parameter display dictionary')
    for source, target in parameters['translations'].items():
        document['translations'].setdefault(source, target)
    for source, target in channel_terms(parameters['translations']).items():
        document['translations'].setdefault(source, target)
    options = load(parameter_path.with_name('parameter_options_zh.json'))
    if options.get('schema') != 'notch-parameter-options-v1':
        raise ValueError('Unsupported parameter option dictionary')
    for source, target in options['translations'].items():
        document['translations'].setdefault(source, target)
    for source, target in window_terms(Path(__file__).resolve().parents[2]).items():
        document['translations'].setdefault(source, target)
    for source, target in help_terms(Path(__file__).resolve().parents[2]).items():
        document['translations'].setdefault(source, target)
    components = load(args.components)['components']
    for source, target in node_mapping(components, aliases['translations'], parameters['translations'], options['translations']).items():
        document['translations'].setdefault(source, target)
    choices = defaultdict(set)
    for entries in components.values():
        for source, target in entries.items():
            choices[source].add(target)
    for source, targets in choices.items():
        if source not in document['translations'] and len(targets) == 1:
            document['translations'][source] = next(iter(targets))
    atomic_json(args.output, document)
    print('Runtime dictionary entries:', len(document['translations']))


if __name__ == '__main__':
    main()
