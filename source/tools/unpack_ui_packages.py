"""Strictly unpack extracted Notch UiPak archives for offline review."""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path, PurePosixPath
import struct


RECORD_NAME_BYTES = 2048
RECORD_BYTES = RECORD_NAME_BYTES + 16


def sha256(value: bytes) -> str:
    return hashlib.sha256(value).hexdigest()


def safe_name(raw: bytes) -> PurePosixPath:
    end = raw.find(b'\0')
    if end <= 0 or any(raw[end + 1:]):
        raise ValueError('UiPak filename is empty, unterminated or has non-zero tail bytes')
    name = raw[:end].decode('utf-8', 'strict')
    if name.startswith(('\\', '/')) or (len(name) >= 2 and name[1] == ':'):
        raise ValueError(f'UiPak filename is absolute: {name!r}')
    path = PurePosixPath(name.replace('\\', '/'))
    if path.is_absolute() or not path.parts or any(part in ('', '.', '..') for part in path.parts):
        raise ValueError(f'Unsafe UiPak filename: {name!r}')
    return path


def unpack(source: Path, destination: Path) -> dict[str, object]:
    data = source.read_bytes()
    if len(data) < 8:
        raise ValueError(f'UiPak is truncated: {source}')
    version, count = struct.unpack_from('<II', data, 0)
    if version != 1 or count == 0 or count > 10000:
        raise ValueError(f'Unsupported UiPak header in {source.name}: version={version}, count={count}')
    payload_base = 8 + count * RECORD_BYTES
    if payload_base > len(data):
        raise ValueError(f'UiPak table exceeds file: {source.name}')
    records: list[dict[str, object]] = []
    names: set[str] = set()
    ranges: list[tuple[int, int, str]] = []
    for index in range(count):
        record = 8 + index * RECORD_BYTES
        name = safe_name(data[record:record + RECORD_NAME_BYTES])
        offset, size = struct.unpack_from('<QQ', data, record + RECORD_NAME_BYTES)
        end = offset + size
        if end < offset or end > len(data) - payload_base:
            raise ValueError(f'Payload range exceeds UiPak for {name}')
        folded = str(name).casefold()
        if folded in names:
            raise ValueError(f'Duplicate UiPak filename: {name}')
        names.add(folded)
        ranges.append((offset, end, str(name)))
        payload = data[payload_base + offset:payload_base + end]
        target = destination.joinpath(*name.parts)
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(payload)
        records.append({'file': str(name), 'offset': offset, 'size': size, 'sha256': sha256(payload)})
    occupied = sorted(item for item in ranges if item[0] != item[1])
    for previous, current in zip(occupied, occupied[1:]):
        if previous[1] > current[0]:
            raise ValueError(f'Overlapping UiPak payloads: {previous[2]} and {current[2]}')
    return {
        'archive': source.name,
        'archiveSize': len(data),
        'archiveSha256': sha256(data),
        'version': version,
        'fileCount': count,
        'payloadBase': payload_base,
        'files': records,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--input', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    source = args.input.resolve(strict=True)
    output = args.output.resolve()
    project = Path(__file__).resolve().parents[2]
    try:
        output.relative_to(project)
    except ValueError:
        pass
    else:
        raise ValueError('Unpacked output must be outside the source tree')
    if output.exists() and any(output.iterdir()):
        raise FileExistsError(f'Refusing non-empty output directory: {output}')
    output.mkdir(parents=True, exist_ok=True)
    archives = sorted(source.glob('*.uipak')) if source.is_dir() else [source]
    if not archives:
        raise FileNotFoundError(f'No .uipak files in {source}')
    manifest: list[dict[str, object]] = []
    for archive in archives:
        component = archive.stem
        manifest.append(unpack(archive, output / component))
    result = {'schema': 'notch-ui-unpacked-v1', 'archiveCount': len(manifest), 'archives': manifest}
    (output / 'manifest.json').write_text(json.dumps(result, ensure_ascii=False, indent=2), 'utf-8')
    print(json.dumps({'archiveCount': len(manifest),
                      'fileCount': sum(int(item['fileCount']) for item in manifest),
                      'output': str(output)}, ensure_ascii=False))
    return 0


if __name__ == '__main__':
    raise SystemExit(main())

