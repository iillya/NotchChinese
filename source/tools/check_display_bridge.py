"""Read-only PE preflight for the display bridge; never loads host code."""
from __future__ import annotations
import argparse
import hashlib
import json
from pathlib import Path
import struct


class PE:
    def __init__(self, path: Path):
        self.data = path.read_bytes()
        if self.data[:2] != b'MZ':
            raise ValueError('Missing DOS signature')
        pe = self.u32(0x3c)
        if self.data[pe:pe + 4] != b'PE\0\0' or self.u16(pe + 24) != 0x20b:
            raise ValueError('Expected x64 PE')
        self.optional = pe + 24
        table = self.optional + self.u16(pe + 20)
        self.sections = []
        for index in range(self.u16(pe + 6)):
            offset = table + index * 40
            self.sections.append((self.u32(offset + 12), self.u32(offset + 16), self.u32(offset + 20)))

    def u16(self, offset):
        return struct.unpack_from('<H', self.data, offset)[0]

    def u32(self, offset):
        return struct.unpack_from('<I', self.data, offset)[0]

    def offset(self, rva):
        for start, size, raw in self.sections:
            if start <= rva < start + size:
                return raw + rva - start
        raise ValueError('Unmapped file RVA')

    def string(self, rva):
        offset = self.offset(rva)
        end = self.data.find(b'\0', offset, offset + 4096)
        if end < 0:
            raise ValueError('Unterminated PE string')
        return self.data[offset:end].decode('ascii')

    def exports(self):
        root = self.offset(self.u32(self.optional + 112))
        count = self.u32(root + 24)
        names = self.offset(self.u32(root + 32))
        return {self.string(self.u32(names + index * 4)) for index in range(count)}

    def imports(self):
        rva = self.u32(self.optional + 120)
        size = self.u32(self.optional + 124)
        root = self.offset(rva)
        result = set()
        for cursor in range(root, root + size, 20):
            thunk, _, _, library, _ = struct.unpack_from('<IIIII', self.data, cursor)
            if not library:
                break
            if not thunk:
                continue
            offset = self.offset(thunk)
            for index in range(len(self.data) // 8):
                value = struct.unpack_from('<Q', self.data, offset + index * 8)[0]
                if not value:
                    break
                if value >> 63:
                    continue
                result.add((self.string(library).lower(), self.string(value + 2)))
        return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--host', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    project = Path(__file__).resolve().parents[2]
    if args.output.resolve().is_relative_to(project):
        raise ValueError('Reports must be outside the source tree')
    exports = PE(args.host / 'WebCore.dll').exports()
    required = {'JSContextGetGlobalObject', 'JSStringCreateWithUTF8CString', 'JSStringRelease',
                'JSObjectMakeFunctionWithCallback', 'JSObjectSetProperty', 'JSObjectHasProperty',
                'JSValueIsNumber', 'JSValueToNumber', 'JSValueMakeNumber'}
    entry = ('ultralight.dll', '??BJSContext@ultralight@@QEAAPEBUOpaqueJSContext@@XZ')
    editions = {}
    for name in ('NotchIndie.exe', 'NotchEDU.exe', 'NotchVFX.exe', 'NotchRFX.exe'):
        path = args.host / name
        if path.is_file():
            editions[name] = entry in PE(path).imports()
    missing = sorted(required - exports)
    number_import = ('webcore.dll','JSValueMakeNumber') in PE(args.host / 'Ultralight.dll').imports()
    result = {'passed': not missing and bool(editions) and all(editions.values()) and number_import,
              'missingExports': missing, 'editionContextImports': editions,
              'ultralightNumberContextImport':number_import,
              'webCoreSha256': hashlib.sha256((args.host / 'WebCore.dll').read_bytes()).hexdigest()}
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(result, ensure_ascii=False, indent=2), encoding='utf-8')
    print(json.dumps(result))
    return 0 if result['passed'] else 1


if __name__ == '__main__':
    raise SystemExit(main())
