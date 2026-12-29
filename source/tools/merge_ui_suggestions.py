"""Merge reviewed sibling translations into missing Notch UI component entries."""
from __future__ import annotations

import argparse
from collections import Counter, defaultdict
import json
import os
from pathlib import Path
import re
import sys
import tempfile

sys.dont_write_bytecode = True


def load(path: Path) -> dict:
    return json.loads(path.read_text('utf-8'), object_pairs_hook=unique_object)


def unique_object(pairs: list[tuple[str, object]]) -> dict[str, object]:
    result: dict[str, object] = {}
    for key, value in pairs:
        if key in result:
            raise ValueError(f'Duplicate JSON key: {key}')
        result[key] = value
    return result


def external(path: Path, project: Path) -> Path:
    result = path.resolve()
    if result == project or project in result.parents:
        raise ValueError('Merge report must be outside the source tree')
    return result


def atomic_json(path: Path, document: dict) -> None:
    data = (json.dumps(document, ensure_ascii=False, indent=2) + '\n').encode('utf-8')
    handle, temporary = tempfile.mkstemp(prefix=path.name + '.', suffix='.tmp', dir=path.parent)
    try:
        with os.fdopen(handle, 'wb') as stream:
            stream.write(data)
            stream.flush()
            os.fsync(stream.fileno())
        os.replace(temporary, path)
    except BaseException:
        try:
            os.unlink(temporary)
        except OSError:
            pass
        raise


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--dictionary', type=Path, required=True)
    parser.add_argument('--contextual', type=Path, required=True)
    parser.add_argument('--suggestions', type=Path, required=True)
    parser.add_argument('--report', type=Path, required=True)
    parser.add_argument('--apply', action='store_true')
    args = parser.parse_args()
    project = Path(__file__).resolve().parents[2]
    dictionary_path = args.dictionary.resolve(strict=True)
    if dictionary_path != project / 'translations' / 'ui_components_zh.json':
        raise ValueError('Only the canonical Notch UI dictionary can be updated')
    report_path = external(args.report, project)
    if report_path.exists():
        raise FileExistsError(f'Refusing to overwrite report: {report_path}')
    dictionary = load(dictionary_path)
    contextual = load(args.contextual.resolve(strict=True))
    suggestions = load(args.suggestions.resolve(strict=True))
    if dictionary.get('schema') != 'notch-ui-display-v1':
        raise ValueError('Unsupported UI dictionary schema')
    if contextual.get('schema') != 'notch-ui-contextual-strings-v1':
        raise ValueError('Unsupported contextual report schema')
    if suggestions.get('schema') != 'notch-reused-translation-suggestions-v1':
        raise ValueError('Unsupported suggestion report schema')

    components = dictionary['components']
    established: dict[str, Counter[str]] = defaultdict(Counter)
    for mappings in components.values():
        for source, translated in mappings.items():
            established[source][translated] += 1
    consensus: dict[str, str] = {}
    for source, choices in established.items():
        ranked = choices.most_common()
        if len(ranked) == 1 or ranked[0][1] > ranked[1][1]:
            consensus[source] = ranked[0][0]

    additions: list[dict[str, object]] = []
    skipped = 0
    for component, detail in contextual['components'].items():
        mappings = components.setdefault(component, {})
        reused = suggestions['components'].get(component, {})
        for source in detail['strings']:
            if source in mappings:
                continue
            translated = consensus.get(source)
            origin = 'notch-consensus'
            sources: list[str] = []
            alternatives: list[dict[str, object]] = []
            if translated is None and source in reused:
                item = reused[source]
                translated = item['translation']
                origin = 'reviewed-sibling'
                sources = item['sources']
                alternatives = item['alternatives']
            if not translated or translated == source or not re.search(r'[\u3400-\u9fff\uf900-\ufaff]', translated):
                skipped += 1
                continue
            mappings[source] = translated
            established[source][translated] += 1
            consensus[source] = established[source].most_common(1)[0][0]
            additions.append({'component': component, 'source': source, 'translation': translated,
                              'origin': origin, 'sources': sources, 'alternatives': alternatives})

    for component, mappings in components.items():
        components[component] = dict(sorted(mappings.items(), key=lambda item: (item[0].casefold(), item[0])))
    report = {'schema': 'notch-ui-translation-merge-v1', 'applied': bool(args.apply),
              'additionCount': len(additions), 'skippedCount': skipped, 'additions': additions}
    report_path.parent.mkdir(parents=True, exist_ok=True)
    atomic_json(report_path, report)
    if args.apply:
        atomic_json(dictionary_path, dictionary)
    print(json.dumps({'applied': bool(args.apply), 'additionCount': len(additions),
                      'skippedCount': skipped, 'report': str(report_path)}, ensure_ascii=False))
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
