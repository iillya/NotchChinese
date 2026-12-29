"""Read candidate UI labels from host binaries; not a runtime coverage claim."""
import argparse
import json
from pathlib import Path
import re


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--host', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    if args.output.resolve().is_relative_to(Path(__file__).resolve().parents[2]):
        raise ValueError('Report must be external')
    labels = {}
    for name in ('NotchIndie.exe', 'Notch-Core.dll', 'Notch-GUIComponents.dll', 'Notch-FXBase.dll'):
        data = (args.host / name).read_bytes()
        patterns = [('ascii', rb'[\x20-\x7e]{3,240}\x00'),
                    ('utf16', rb'(?:[\x20-\x7e]\x00){3,120}\x00\x00')]
        for encoding, pattern in patterns:
            for match in re.finditer(pattern, data):
                value = match[0].rstrip(b'\0').decode('ascii') if encoding == 'ascii' else match[0][:-2].decode('utf-16le')
                if not re.fullmatch(r'[A-Z][A-Za-z0-9 ()/.,:+%_\-]{2,119}', value):
                    continue
                if not re.search(r'[a-z]', value) or len(value.split()) > 12:
                    continue
                labels.setdefault(value, []).append({'file':name, 'offset':match.start(), 'encoding':encoding})
    result = {'schema':'notch-binary-label-candidates-v1', 'candidateCount':len(labels),
              'labels':dict(sorted(labels.items()))}
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(result, ensure_ascii=False, indent=2), encoding='utf-8')
    print(json.dumps({'candidateCount':len(labels)}))


if __name__ == '__main__':
    main()
