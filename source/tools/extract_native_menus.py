"""Read native Win32 MENU resources without loading or modifying Notch."""
import argparse
import json
from pathlib import Path
import struct
import sys
sys.dont_write_bytecode = True
from check_display_bridge import PE


def menu_strings(data):
    version, offset = struct.unpack_from('<HH', data)
    position = 4 + offset
    result = []
    def word():
        nonlocal position
        value = struct.unpack_from('<H', data, position)[0]
        position += 2
        return value
    def text():
        nonlocal position
        start = position
        while word():
            pass
        return data[start:position-2].decode('utf-16le')
    def items(depth=0):
        nonlocal position
        if depth > 32:
            raise ValueError('MENU nesting exceeds limit')
        while position < len(data):
            if version == 0:
                flags = word()
                popup, last = bool(flags & 16), bool(flags & 128)
                if not popup:
                    word()
                label = text()
            elif version == 1:
                position = (position + 3) & ~3
                position += 12
                flags = word()
                popup, last = bool(flags & 1), bool(flags & 128)
                label = text()
                position = (position + 3) & ~3
                if popup:
                    position += 4
            else:
                raise ValueError('Unknown MENU resource version')
            if label:
                result.append(label)
            if popup:
                items(depth+1)
            if last:
                return
    items()
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--exe', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    if args.output.resolve().is_relative_to(Path(__file__).resolve().parents[2]):
        raise ValueError('Output must be outside source tree')
    pe = PE(args.exe)
    root = pe.offset(pe.u32(pe.optional + 128))
    menus = []
    def directory(relative, path):
        cursor = root + relative
        count = pe.u16(cursor+12) + pe.u16(cursor+14)
        for index in range(count):
            name, target = struct.unpack_from('<II', pe.data, cursor+16+index*8)
            if not path and name != 4:
                continue
            if target & 0x80000000:
                directory(target & 0x7fffffff, path+[name])
            else:
                rva, size = struct.unpack_from('<II', pe.data, root+target)
                start = pe.offset(rva)
                menus.append({'resource':path+[name], 'strings':menu_strings(pe.data[start:start+size])})
    directory(0, [])
    result = {'schema':'notch-native-menus-v1', 'menus':menus,
              'strings':sorted({value for menu in menus for value in menu['strings']})}
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(result, ensure_ascii=False, indent=2), encoding='utf-8')
    print(json.dumps({'menus':len(menus), 'strings':len(result['strings'])}))


if __name__ == '__main__':
    main()
