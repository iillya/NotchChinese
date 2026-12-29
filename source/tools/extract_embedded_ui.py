"""Extract strictly validated UiPak archives embedded directly in a PE image."""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import struct

from unpack_ui_packages import unpack, safe_name, RECORD_BYTES, RECORD_NAME_BYTES


def archives(data: bytes):
    seen = set()
    for match in re.finditer(b'index.html\x00', data):
        for index in range(128):
            base = match.start() - 8 - index * RECORD_BYTES
            if base < 0 or base in seen:
                continue
            version, count = struct.unpack_from('<II', data, base)
            if version != 1 or not index < count <= 1000:
                continue
            payload = base + 8 + count * RECORD_BYTES
            if payload > len(data):
                continue
            end = 0
            try:
                for item in range(count):
                    record = base + 8 + item * RECORD_BYTES
                    safe_name(data[record:record + RECORD_NAME_BYTES])
                    offset, size = struct.unpack_from('<QQ', data, record + RECORD_NAME_BYTES)
                    end = max(end, offset + size)
                    if end > len(data) - payload:
                        raise ValueError('Embedded archive exceeds image')
            except (ValueError, UnicodeError, struct.error):
                continue
            seen.add(base)
            yield base, data[base:payload + end]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--image', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--launcher-output', type=Path)
    args = parser.parse_args()
    output = args.output.resolve()
    project = Path(__file__).resolve().parents[2]
    if output == project or project in output.parents:
        raise ValueError('Extraction output must be outside the source tree')
    output.mkdir(parents=True, exist_ok=True)
    if any(output.iterdir()):
        raise FileExistsError('Refusing non-empty output directory')
    data = args.image.read_bytes()
    if data[:2] != b'MZ':
        raise ValueError('Expected a PE image')
    records = []
    launcher_found = False
    for offset, payload in archives(data):
        archive = output / f'embedded-{offset}.uipak'
        archive.write_bytes(payload)
        report = unpack(archive, output / archive.stem)
        records.append({'imageOffset': offset, **report})
        html = (output / archive.stem / 'index.html').read_text('utf-8')
        if args.launcher_output and '<title>NOTCH Builder - Launcher</title>' in html:
            target = args.launcher_output.resolve()
            if target == project or project in target.parents or launcher_found:
                raise ValueError('Unsafe or ambiguous Launcher resource destination')
            shutil.copytree(output / archive.stem, target)
            launcher_found = True
    if args.launcher_output and not launcher_found:
        raise ValueError('Expected embedded Launcher document was not found')
    manifest = {'image': args.image.name, 'imageSha256': hashlib.sha256(data).hexdigest(),
                'archives': records}
    (output / 'manifest.json').write_text(json.dumps(manifest, indent=2), 'utf-8')
    print(json.dumps({'archives': len(records), 'files': sum(row['fileCount'] for row in records)}))


if __name__ == '__main__':
    main()
