"""Extract reviewable display-string candidates from unpacked Notch UI bundles."""
from __future__ import annotations

import argparse
from collections import Counter
import json
from pathlib import Path
import re


CONTEXT = re.compile(
    r'(?:label|title|placeholder|tooltip|description|message|heading|caption|buttonText|emptyText|text)\s*[:=]\s*$',
    re.IGNORECASE,
)
REJECT = re.compile(
    r'^(?:https?://|file:|data:|#[0-9a-f]{3,8}$|[./\\]|[a-z]+(?:[-_.][a-z0-9]+){1,}|[A-Za-z]:\\)',
    re.IGNORECASE,
)
TECHNICAL = {
    'production', 'development', 'function', 'undefined', 'object', 'boolean', 'number',
    'string', 'symbol', 'webpack', 'react', 'redux', 'stylesheet', 'javascript', 'anonymous',
    'mouseenter', 'mouseleave', 'mousedown', 'mouseup', 'mousemove', 'keydown', 'keyup',
    'click', 'change', 'resize', 'scroll', 'focus', 'blur', 'none', 'block', 'inline',
    'relative', 'absolute', 'hidden', 'visible', 'auto', 'normal', 'transparent',
}


def decode_escape(source: str, index: int) -> tuple[str, int]:
    if index >= len(source):
        return '', index
    value = source[index]
    simple = {'n': '\n', 'r': '\r', 't': '\t', 'b': '\b', 'f': '\f', 'v': '\v', '0': '\0'}
    if value in simple:
        return simple[value], index + 1
    if value == 'x' and index + 2 < len(source):
        raw = source[index + 1:index + 3]
        if re.fullmatch(r'[0-9a-fA-F]{2}', raw):
            return chr(int(raw, 16)), index + 3
    if value == 'u' and index + 4 < len(source):
        raw = source[index + 1:index + 5]
        if re.fullmatch(r'[0-9a-fA-F]{4}', raw):
            return chr(int(raw, 16)), index + 5
    if value in '\n\r':
        return '', index + 1 + (value == '\r' and index + 1 < len(source) and source[index + 1] == '\n')
    return value, index + 1


def strings(source: str):
    index = 0
    while index < len(source):
        quote = source[index]
        if quote not in "'\"`":
            index += 1
            continue
        start = index
        index += 1
        value: list[str] = []
        dynamic = False
        while index < len(source):
            item = source[index]
            if item == quote:
                index += 1
                if quote != '`' or not dynamic:
                    yield ''.join(value), start, source[max(0, start - 96):start]
                break
            if item == '\\':
                decoded, index = decode_escape(source, index + 1)
                value.append(decoded)
                continue
            if quote == '`' and item == '$' and index + 1 < len(source) and source[index + 1] == '{':
                dynamic = True
            value.append(item)
            index += 1
        else:
            break


def confidence(value: str, prefix: str) -> str | None:
    text = value.strip()
    if text != value or len(text) < 2 or len(text) > 180 or '\n' in text or '\r' in text:
        return None
    if not re.search(r'[A-Za-z]', text) or REJECT.search(text):
        return None
    if any(item in text for item in ('{', '}', '<', '>', '=>', '://')):
        return None
    if text.casefold() in TECHNICAL:
        return None
    if re.fullmatch(r'[A-Za-z_$][A-Za-z0-9_$]*(?:\.[A-Za-z_$][A-Za-z0-9_$]*)+', text):
        return None
    if re.fullmatch(r'[a-z][A-Za-z0-9_]*', text) and ' ' not in text:
        return None
    tail = re.sub(r'["\']?[^A-Za-z0-9_$.-]+$', '', prefix)
    if CONTEXT.search(tail):
        return 'high'
    if ' ' in text and re.search(r'[a-z]', text) and not re.search(r'[();=]', text):
        return 'medium'
    if re.fullmatch(r'[A-Z][A-Za-z0-9 +/&_.-]{1,48}', text):
        return 'medium'
    return None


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
        raise ValueError('Candidate report must be outside the source tree')
    if output.exists():
        raise FileExistsError(f'Refusing to overwrite candidate report: {output}')
    output.parent.mkdir(parents=True, exist_ok=True)
    report: dict[str, object] = {'schema': 'notch-ui-candidates-v1', 'components': {}}
    totals = Counter()
    for component_root in sorted(path for path in root.iterdir() if path.is_dir()):
        candidates: dict[str, dict[str, object]] = {}
        scripts = sorted(component_root.glob('static/js/main*.js'))
        for script in scripts:
            source = script.read_text('utf-8', errors='strict')
            for value, offset, prefix in strings(source):
                level = confidence(value, prefix)
                if not level:
                    continue
                entry = candidates.setdefault(value, {'confidence': level, 'occurrences': 0, 'samples': []})
                if level == 'high':
                    entry['confidence'] = 'high'
                entry['occurrences'] = int(entry['occurrences']) + 1
                if len(entry['samples']) < 3:
                    entry['samples'].append({'file': script.name, 'offset': offset,
                                             'context': prefix[-80:]})
        ordered = dict(sorted(candidates.items(), key=lambda item: (
            0 if item[1]['confidence'] == 'high' else 1, item[0].casefold())))
        report['components'][component_root.name] = {
            'scriptCount': len(scripts), 'candidateCount': len(ordered), 'candidates': ordered,
        }
        totals['components'] += 1
        totals['scripts'] += len(scripts)
        totals['candidates'] += len(ordered)
        totals['high'] += sum(1 for item in ordered.values() if item['confidence'] == 'high')
    report['summary'] = dict(totals)
    output.write_text(json.dumps(report, ensure_ascii=False, indent=2), 'utf-8')
    print(json.dumps(report['summary'], ensure_ascii=False))
    return 0


if __name__ == '__main__':
    raise SystemExit(main())

