"""Extract Notch-UI.dll embedded UI packages without loading the DLL."""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import re
import struct


def u16(data: bytes, offset: int) -> int:
    return struct.unpack_from('<H', data, offset)[0]


def u32(data: bytes, offset: int) -> int:
    return struct.unpack_from('<I', data, offset)[0]


def c_string(data: bytes, offset: int, limit: int = 4096) -> str:
    end = data.find(b'\0', offset, min(len(data), offset + limit))
    if end < 0:
        raise ValueError(f'Unterminated PE string at 0x{offset:x}')
    return data[offset:end].decode('ascii')


def sha256(value: bytes) -> str:
    return hashlib.sha256(value).hexdigest()


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--dll', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    source = args.dll.resolve(strict=True)
    output = args.output.resolve()
    project = Path(__file__).resolve().parents[2]
    try:
        output.relative_to(project)
    except ValueError:
        pass
    else:
        raise ValueError('Extraction output must be outside the source tree')
    if output.exists() and any(output.iterdir()):
        raise FileExistsError(f'Refusing non-empty output directory: {output}')
    output.mkdir(parents=True, exist_ok=True)

    data = source.read_bytes()
    if data[:2] != b'MZ':
        raise ValueError('Missing DOS header')
    pe = u32(data, 0x3C)
    if data[pe:pe + 4] != b'PE\0\0':
        raise ValueError('Missing PE signature')
    section_count = u16(data, pe + 6)
    optional_size = u16(data, pe + 20)
    optional = pe + 24
    if u16(data, optional) != 0x20B:
        raise ValueError('Only PE32+ is supported')
    section_table = optional + optional_size
    sections: list[dict[str, int | str]] = []
    for index in range(section_count):
        cursor = section_table + index * 40
        name = data[cursor:cursor + 8].split(b'\0', 1)[0].decode('ascii')
        sections.append({
            'name': name,
            'virtual_size': u32(data, cursor + 8),
            'rva': u32(data, cursor + 12),
            'raw_size': u32(data, cursor + 16),
            'offset': u32(data, cursor + 20),
        })

    def file_offset(rva: int, size: int = 1) -> int:
        for section in sections:
            start = int(section['rva'])
            available = max(int(section['virtual_size']), int(section['raw_size']))
            if start <= rva and rva + size <= start + available:
                offset = int(section['offset']) + rva - start
                if offset + size > len(data):
                    break
                return offset
        raise ValueError(f'RVA 0x{rva:x} is outside file-backed sections')

    export_rva = u32(data, optional + 112)
    export_size = u32(data, optional + 116)
    if not export_rva or export_size < 40:
        raise ValueError('Missing export directory')
    export = file_offset(export_rva, 40)
    function_count = u32(data, export + 20)
    name_count = u32(data, export + 24)
    function_table = file_offset(u32(data, export + 28), function_count * 4)
    name_table = file_offset(u32(data, export + 32), name_count * 4)
    ordinal_table = file_offset(u32(data, export + 36), name_count * 2)
    pattern = re.compile(r'^\?([A-Za-z0-9]+)UiPakFile(Data|Size)@UI@Demolition@@')
    packages: dict[str, dict[str, int]] = {}
    for index in range(name_count):
        name_rva = u32(data, name_table + index * 4)
        name = c_string(data, file_offset(name_rva))
        match = pattern.match(name)
        if not match:
            continue
        ordinal = u16(data, ordinal_table + index * 2)
        if ordinal >= function_count:
            raise ValueError(f'Invalid export ordinal for {name}')
        target_rva = u32(data, function_table + ordinal * 4)
        packages.setdefault(match.group(1), {})[match.group(2).lower()] = target_rva

    manifest: list[dict[str, object]] = []
    for component, locations in sorted(packages.items()):
        if set(locations) != {'data', 'size'}:
            raise ValueError(f'Incomplete UI package exports for {component}: {locations}')
        size = u32(data, file_offset(locations['size'], 4))
        if not size or size > len(data):
            raise ValueError(f'Invalid package size for {component}: {size}')
        package_offset = file_offset(locations['data'], size)
        payload = data[package_offset:package_offset + size]
        filename = re.sub(r'(?<!^)(?=[A-Z])', '-', component).lower() + '.uipak'
        destination = output / filename
        destination.write_bytes(payload)
        manifest.append({
            'component': component,
            'file': filename,
            'size': size,
            'sha256': sha256(payload),
            'dataRva': locations['data'],
            'sizeRva': locations['size'],
            'prefixHex': payload[:32].hex(),
            'prefixAscii': ''.join(chr(value) if 32 <= value < 127 else '.' for value in payload[:32]),
        })
    result = {
        'schema': 'notch-ui-package-extraction-v1',
        'source': str(source),
        'sourceSize': len(data),
        'sourceSha256': sha256(data),
        'packageCount': len(manifest),
        'packages': manifest,
    }
    (output / 'manifest.json').write_text(json.dumps(result, ensure_ascii=False, indent=2), 'utf-8')
    print(json.dumps({'packageCount': len(manifest), 'output': str(output)}, ensure_ascii=False))
    return 0


if __name__ == '__main__':
    raise SystemExit(main())

