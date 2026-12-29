"""Read window/dialog and string-table resources without loading host modules."""
from __future__ import annotations
import argparse
import json
from pathlib import Path
import struct
import sys
sys.dont_write_bytecode = True
from check_display_bridge import PE


class Reader:
    def __init__(self, data: bytes):
        self.data, self.pos = data, 0

    def take(self, form: str):
        size = struct.calcsize(form)
        if self.pos + size > len(self.data):
            raise ValueError('Truncated dialog resource')
        values = struct.unpack_from(form, self.data, self.pos)
        self.pos += size
        return values[0] if len(values) == 1 else values

    def field(self):
        value = self.take('<H')
        if value == 0xffff:
            return {'ordinal': self.take('<H')}
        words = []
        while value:
            words.append(value)
            value = self.take('<H')
        return struct.pack('<' + 'H' * len(words), *words).decode('utf-16le')

    def align(self):
        self.pos = (self.pos + 3) & ~3


def dialog(data: bytes) -> dict:
    reader = Reader(data)
    extended = len(data) >= 4 and data[:4] == b'\x01\x00\xff\xff'
    if extended:
        _, _, _, ex_style, style, count, x, y, width, height = reader.take('<HHIIIHhhhh')
    else:
        style, ex_style, count, x, y, width, height = reader.take('<IIHhhhh')
    menu, cls, title = reader.field(), reader.field(), reader.field()
    font = None
    if style & 0x40:
        point_size = reader.take('<H')
        if extended:
            weight, italic, charset = reader.take('<HBB')
        else:
            weight, italic, charset = 0, 0, 0
        font = {'points': point_size, 'weight': weight, 'italic': italic,
                'charset': charset, 'face': reader.field()}
    controls = []
    for _ in range(count):
        reader.align()
        if extended:
            help_id, ex, flags, left, top, w, h, identifier = reader.take('<IIIhhhhI')
        else:
            flags, ex, left, top, w, h, identifier = reader.take('<IIhhhhH')
            help_id = 0
        kind, caption = reader.field(), reader.field()
        extra = reader.take('<H')
        # Creation-data length includes its size word when nonzero.
        if extra:
            reader.pos += max(0, extra - 2)
            if reader.pos > len(data):
                raise ValueError('Truncated control creation data')
        controls.append({'id': identifier, 'class': kind, 'text': caption,
                         'style': flags, 'exStyle': ex, 'helpId': help_id,
                         'rect': [left, top, w, h]})
    return {'title': title, 'class': cls, 'menu': menu, 'font': font,
            'style': style, 'exStyle': ex_style, 'rect': [x, y, width, height],
            'controls': controls}


def resources(path: Path):
    pe = PE(path)
    rva = pe.u32(pe.optional + 128)
    if not rva:
        return
    root = pe.offset(rva)
    def directory(relative, trail):
        if len(trail) > 3:
            raise ValueError('Unexpected resource nesting')
        cursor = root + relative
        count = pe.u16(cursor + 12) + pe.u16(cursor + 14)
        for index in range(count):
            name, target = struct.unpack_from('<II', pe.data, cursor + 16 + index * 8)
            if not trail and name not in (5, 6):
                continue
            if target & 0x80000000:
                yield from directory(target & 0x7fffffff, trail + [name])
            else:
                address, size = struct.unpack_from('<II', pe.data, root + target)
                start = pe.offset(address)
                yield trail + [name], pe.data[start:start + size]
    yield from directory(0, [])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--host', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    if args.output.resolve().is_relative_to(Path(__file__).resolve().parents[2]):
        raise ValueError('Reports must remain outside the source tree')
    if args.output.exists():
        raise FileExistsError(args.output)
    windows, strings, errors = [], {}, []
    names = ('Notch.exe', 'NotchLauncher.exe', 'NotchIndie.exe', 'Notch-Core.dll',
             'Notch-GUIComponents.dll', 'Notch-FXBase.dll')
    for name in names:
        path = args.host / name
        if not path.is_file():
            continue
        for trail, data in resources(path):
            try:
                if trail[0] == 5:
                    entry = {'file': name, 'resource': trail, **dialog(data)}
                    windows.append(entry)
                    labels = [entry['title']] + [item['text'] for item in entry['controls']]
                    for label in labels:
                        if isinstance(label, str) and label.strip():
                            strings.setdefault(label, []).append({'file': name, 'dialog': trail[1]})
                else:
                    reader = Reader(data)
                    for index in range(16):
                        length = reader.take('<H')
                        end = reader.pos + length * 2
                        if end > len(data):
                            raise ValueError('Truncated string-table resource')
                        label = data[reader.pos:end].decode('utf-16le')
                        reader.pos = end
                        if label.strip():
                            strings.setdefault(label, []).append({'file': name, 'stringId': (trail[1] - 1) * 16 + index})
            except (ValueError, struct.error, UnicodeError) as error:
                errors.append({'file': name, 'resource': trail, 'error': str(error)})
    result = {'schema': 'notch-window-resources-v1', 'windows': windows,
              'strings': dict(sorted(strings.items())), 'errors': errors}
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(result, ensure_ascii=False, indent=2), 'utf-8')
    print(json.dumps({'dialogs': len(windows), 'strings': len(strings), 'errors': len(errors)}))


if __name__ == '__main__':
    main()
