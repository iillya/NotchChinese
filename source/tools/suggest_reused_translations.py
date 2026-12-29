"""Suggest exact translations from established sibling localization dictionaries."""
from __future__ import annotations

import argparse
from collections import defaultdict
import json
from pathlib import Path
import re


PRIORITY = [
    'TouchDesignerChinese', 'MariChinese', 'HoudiniChinese', 'NukeChinese',
    'ToolbagChinese', 'JangaFXChinese', 'SpeedTreeChinese', 'DazStudio6Chinese',
    'CharacterCreatorChinese',
]
NAME = re.compile(r'^(?:dictionary.*\.json|reviewed_terms_zh\.json|daz_terms\.json|frozen_reuse_zh\.json)$',
                  re.IGNORECASE)


def contains_english(value: str) -> bool:
    return bool(re.search(r'[A-Za-z]', value))


def contains_chinese(value: str) -> bool:
    return bool(re.search(r'[\u3400-\u9fff\uf900-\ufaff]', value))


def mappings(value: object):
    if isinstance(value, dict):
        for key, item in value.items():
            if isinstance(key, str) and isinstance(item, str) and contains_english(key) and contains_chinese(item):
                yield key, item
            yield from mappings(item)
    elif isinstance(value, list):
        for item in value:
            yield from mappings(item)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--workspace', type=Path, required=True)
    parser.add_argument('--candidates', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    workspace = args.workspace.resolve(strict=True)
    candidates_path = args.candidates.resolve(strict=True)
    output = args.output.resolve()
    project = Path(__file__).resolve().parents[2]
    try:
        output.relative_to(project)
    except ValueError:
        pass
    else:
        raise ValueError('Suggestion report must be outside the source tree')
    if output.exists():
        raise FileExistsError(f'Refusing to overwrite suggestions: {output}')
    candidate_document = json.loads(candidates_path.read_text('utf-8'))
    wanted = {source for component in candidate_document['components'].values()
              for source in component['strings']}
    found: dict[str, dict[str, list[str]]] = defaultdict(lambda: defaultdict(list))
    loaded = 0
    for project_name in PRIORITY:
        root = workspace / project_name
        if not root.is_dir():
            continue
        for path in root.rglob('*.json'):
            relative_parts = {part.casefold() for part in path.relative_to(root).parts}
            if relative_parts & {'.git', 'build', 'dist', 'node_modules', '__pycache__'} or not NAME.match(path.name):
                continue
            if path.stat().st_size > 64 * 1024 * 1024:
                continue
            try:
                document = json.loads(path.read_text('utf-8-sig'))
            except (OSError, UnicodeError, json.JSONDecodeError):
                continue
            loaded += 1
            source_label = project_name + '/' + path.relative_to(root).as_posix()
            for source, translated in mappings(document):
                if source in wanted and source != translated:
                    found[source][translated].append(source_label)
    priority = {name: index for index, name in enumerate(PRIORITY)}
    components: dict[str, dict[str, object]] = {}
    reused = 0
    conflicts = 0
    for component_name, component in candidate_document['components'].items():
        suggestions: dict[str, object] = {}
        for source in component['strings']:
            choices = found.get(source)
            if not choices:
                continue
            ranked = sorted(choices.items(), key=lambda item: (
                min(priority.get(path.split('/', 1)[0], len(PRIORITY)) for path in item[1]),
                -len(set(item[1])), item[0],
            ))
            selected, sources = ranked[0]
            alternatives = [{'translation': translation, 'sources': sorted(set(paths))}
                            for translation, paths in ranked[1:]]
            suggestions[source] = {'translation': selected, 'sources': sorted(set(sources)),
                                   'alternatives': alternatives}
            reused += 1
            conflicts += bool(alternatives)
        components[component_name] = suggestions
    report = {'schema': 'notch-reused-translation-suggestions-v1',
              'dictionariesLoaded': loaded, 'candidateCount': len(wanted),
              'suggestionCount': reused, 'conflictCount': conflicts, 'components': components}
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(json.dumps(report, ensure_ascii=False, indent=2), 'utf-8')
    print(json.dumps({key: report[key] for key in
                      ('dictionariesLoaded', 'candidateCount', 'suggestionCount', 'conflictCount')},
                     ensure_ascii=False))
    return 0


if __name__ == '__main__':
    raise SystemExit(main())

