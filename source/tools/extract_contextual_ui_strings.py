"""Extract strings assigned to presentation keys in Notch UI bundles."""
from __future__ import annotations

import argparse
from collections import Counter
import json
from pathlib import Path
import re


PATTERN = re.compile(
    r'(?P<key>label|title|placeholder|tooltip|description|message|heading|caption|buttonText|emptyText|text|children)'
    r'\s*:\s*(?P<quote>["\'])(?P<value>(?:\\.|(?!\2).){1,240})(?P=quote)',
    re.IGNORECASE,
)
TEXT_NODE_PATTERN = re.compile(
    r'createElement\([^)]{0,150},null,(?P<quote>["\'])(?P<value>(?:\\.|(?!\1).){1,160})(?P=quote)\)'
)
ALTERNATIVES_PATTERN = re.compile(r'alternatives:\[\[(?P<body>.{1,400}?)\]\]')
ALTERNATIVE_LABEL_PATTERN = re.compile(r'(?:^|\],\[)\d+,(?P<quote>["\'])(?P<value>[^"\']{1,120})(?P=quote)')
ARRAY_TEXT_PATTERN = re.compile(r'\b(?P<key>children|labels):\[')


def array_text_literals(source: str, start: int):
    """Yield top-level string elements of a JSX children or labels array."""
    square = 1
    round_depth = curly = 0
    index = start
    while index < len(source) and square:
        char = source[index]
        if char in {'"', "'", '`'}:
            quote = char
            begin = index + 1
            index += 1
            while index < len(source):
                if source[index] == '\\':
                    index += 2
                elif source[index] == quote:
                    break
                else:
                    index += 1
            if index >= len(source):
                break
            if quote != '`' and square == 1 and not round_depth and not curly:
                yield begin - 1, source[begin:index]
        elif char == '[':
            square += 1
        elif char == ']':
            square -= 1
        elif char == '(':
            round_depth += 1
        elif char == ')':
            round_depth -= 1
        elif char == '{':
            curly += 1
        elif char == '}':
            curly -= 1
        index += 1


def decode(value: str) -> str:
    output: list[str] = []
    index = 0
    while index < len(value):
        item = value[index]
        if item != '\\':
            output.append(item)
            index += 1
            continue
        index += 1
        if index >= len(value):
            raise ValueError('Trailing JavaScript escape')
        escape = value[index]
        index += 1
        simple = {'n': '\n', 'r': '\r', 't': '\t', 'b': '\b', 'f': '\f', 'v': '\v',
                  '\\': '\\', '"': '"', "'": "'", '/': '/'}
        if escape in simple:
            output.append(simple[escape])
        elif escape == 'x' and index + 2 <= len(value) and re.fullmatch(r'[0-9a-fA-F]{2}', value[index:index + 2]):
            output.append(chr(int(value[index:index + 2], 16)))
            index += 2
        elif escape == 'u' and index + 4 <= len(value) and re.fullmatch(r'[0-9a-fA-F]{4}', value[index:index + 4]):
            output.append(chr(int(value[index:index + 4], 16)))
            index += 4
        else:
            output.append(escape)
    return ''.join(output)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--unpacked', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    root = args.unpacked.resolve(strict=True)
    output = args.output.resolve()
    project = Path(__file__).resolve().parents[2]
    try:
        output.relative_to(project)
    except ValueError:
        pass
    else:
        raise ValueError('Contextual report must be outside the source tree')
    if output.exists():
        raise FileExistsError(f'Refusing to overwrite report: {output}')
    report: dict[str, object] = {'schema': 'notch-ui-contextual-strings-v1', 'components': {}}
    total = Counter()
    for component in sorted(path for path in root.iterdir() if path.is_dir()):
        found: dict[str, dict[str, object]] = {}
        scripts = sorted(component.glob('static/js/main*.js'))
        for script in scripts:
            source = script.read_text('utf-8')
            for match in list(PATTERN.finditer(source)) + list(TEXT_NODE_PATTERN.finditer(source)):
                value = decode(match.group('value'))
                if not value.strip() or len(value) > 240 or not re.search(r'[A-Za-z]', value):
                    continue
                key = match.group('key') if match.re is PATTERN else 'textNode'
                entry = found.setdefault(value, {'keys': set(), 'occurrences': 0, 'samples': []})
                entry['keys'].add(key)
                entry['occurrences'] = int(entry['occurrences']) + 1
                if len(entry['samples']) < 3:
                    entry['samples'].append({'file': script.name, 'offset': match.start(),
                                             'key': key})
            for group in ALTERNATIVES_PATTERN.finditer(source):
                for match in ALTERNATIVE_LABEL_PATTERN.finditer(group.group('body')):
                    value = decode(match.group('value'))
                    if not re.search(r'[A-Za-z]', value):
                        continue
                    entry = found.setdefault(value, {'keys': set(), 'occurrences': 0, 'samples': []})
                    entry['keys'].add('alternativeLabel')
                    entry['occurrences'] = int(entry['occurrences']) + 1
                    if len(entry['samples']) < 3:
                        entry['samples'].append({'file': script.name, 'offset': group.start() + match.start(),
                                                 'key': 'alternativeLabel'})
            for group in ARRAY_TEXT_PATTERN.finditer(source):
                key = group.group('key') + 'Array'
                for offset, raw in array_text_literals(source, group.end()):
                    value = decode(raw)
                    if not value.strip() or len(value) > 240 or not re.search(r'[A-Za-z]', value):
                        continue
                    entry = found.setdefault(value, {'keys': set(), 'occurrences': 0, 'samples': []})
                    entry['keys'].add(key)
                    entry['occurrences'] = int(entry['occurrences']) + 1
                    if len(entry['samples']) < 3:
                        entry['samples'].append({'file': script.name, 'offset': offset, 'key': key})
        serializable = {key: {'keys': sorted(value['keys']),
                              'occurrences': value['occurrences'], 'samples': value['samples']}
                        for key, value in sorted(found.items(), key=lambda item: item[0].casefold())}
        report['components'][component.name] = {
            'scriptCount': len(scripts), 'stringCount': len(serializable), 'strings': serializable,
        }
        total['components'] += 1
        total['scripts'] += len(scripts)
        total['strings'] += len(serializable)
    report['summary'] = dict(total)
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(json.dumps(report, ensure_ascii=False, indent=2), 'utf-8')
    print(json.dumps(report['summary'], ensure_ascii=False))
    return 0


if __name__ == '__main__':
    raise SystemExit(main())

