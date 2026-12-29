"""Build the Notch Inno installer from a verified Production payload."""
import argparse
import ctypes
from ctypes import wintypes
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import uuid

ROOT = Path(__file__).resolve().parents[2]


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def publish_installer(source, destination):
    # A secure TemporaryDirectory has private ACLs. Create the publication
    # under the destination so it inherits that directory's user permissions.
    pending = destination.with_name(destination.name + '.publishing-' + uuid.uuid4().hex)
    try:
        with source.open('rb') as incoming, pending.open('xb') as outgoing:
            shutil.copyfileobj(incoming, outgoing)
        if sha(source) != sha(pending):
            raise ValueError('Installer changed during publication')
        pending.replace(destination)
    finally:
        pending.unlink(missing_ok=True)


def no_links(path):
    path = path.absolute()
    for item in [path, *path.parents]:
        if item.exists() and (item.is_symlink() or getattr(item.stat(), 'st_file_attributes', 0) & 0x400):
            raise ValueError('Linked package path: ' + str(item))


def validated_payload(build, root, stamp):
    if stamp.get('schema') != 'notch-chinese-build-v1' or stamp.get('configuration') != 'Production' or stamp.get('fontOrCaptureProbeIncluded') is not False:
        raise ValueError('Only a complete production build without probes is accepted')
    components = json.loads((root / 'translations/ui_components_zh.json').read_text('utf-8'))['components']
    allowed = {'NotchChineseRuntime.dll', 'NotchChineseLauncher.exe', 'translations/dictionary_zh.json', 'licenses/MinHook.txt'}
    allowed.update('ui-packages/' + name + '.uipak' for name in components)
    expected = allowed | {'ui-packages/overlay-manifest.json'}
    entries = stamp.get('artifacts', [])
    names = [entry.get('name') for entry in entries]
    if len(names) != len(expected) or set(names) != expected:
        raise ValueError('Production payload must exactly match the maintained allowlist')
    for entry in entries:
        name = entry['name']
        path = build / name
        no_links(path)
        if entry.get('capture') is not False or not re.fullmatch('[0-9a-f]{64}', entry.get('sha256', '')) or sha(path) != entry['sha256']:
            raise ValueError('Payload receipt mismatch: ' + name)
    actual_inputs = {p.relative_to(root).as_posix() for part in ['source', 'translations'] for p in (root / part).rglob('*') if p.is_file()}
    inputs = stamp.get('inputs', [])
    if len(inputs) != len(actual_inputs) or {entry.get('path') for entry in inputs} != actual_inputs:
        raise ValueError('Incomplete or stale source snapshot; rebuild production')
    for entry in inputs:
        no_links(root / entry['path'])
        if sha(root / entry['path']) != entry['sha256']:
            raise ValueError('Source changed after build: ' + entry['path'])
    for key in ['notchExeSha256', 'notchUiSha256', 'forwardFxSha256', 'indieExeSha256', 'webCoreSha256', 'ultralightSha256']:
        if not re.fullmatch('[0-9a-f]{64}', stamp.get('host', {}).get(key, '')):
            raise ValueError('Missing host binding: ' + key)
    return [entry for entry in entries if entry['name'] in allowed]


def binary_version(path):
    api = ctypes.WinDLL('version', use_last_error=True)
    api.GetFileVersionInfoSizeW.argtypes = [wintypes.LPCWSTR, ctypes.POINTER(wintypes.DWORD)]
    api.GetFileVersionInfoW.argtypes = [wintypes.LPCWSTR, wintypes.DWORD, wintypes.DWORD, wintypes.LPVOID]
    api.VerQueryValueW.argtypes = [wintypes.LPVOID, wintypes.LPCWSTR, ctypes.POINTER(ctypes.c_void_p), ctypes.POINTER(wintypes.UINT)]
    size = api.GetFileVersionInfoSizeW(str(path), None)
    if not size:
        raise ValueError('Binary version resource missing: ' + str(path))
    data = ctypes.create_string_buffer(size)
    result = ctypes.c_void_p()
    length = wintypes.UINT()
    if not api.GetFileVersionInfoW(str(path), 0, size, data) or not api.VerQueryValueW(data, '\\', ctypes.byref(result), ctypes.byref(length)) or length.value < 52:
        raise ValueError('Invalid binary version resource: ' + str(path))
    words = ctypes.cast(result, ctypes.POINTER(wintypes.DWORD))
    if words[0] != 0xFEEF04BD:
        raise ValueError('Invalid fixed version signature')
    return (words[2] >> 16, words[2] & 65535, words[3] >> 16, words[3] & 65535)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--support', type=Path, required=True)
    parser.add_argument('--test-mode', action='store_true')
    args = parser.parse_args()
    no_links(args.output)
    output = args.output.resolve()
    if output == ROOT or ROOT in output.parents:
        parser.error('Compile outside the source tree, then publish the verified EXE.')
    no_links(args.build)
    no_links(output)
    no_links(args.support)
    build = args.build.resolve(strict=True)
    stamp = json.loads((build / 'build-stamp.json').read_text('utf-8-sig'))
    if stamp['configuration'] != 'Production' or stamp['fontOrCaptureProbeIncluded']:
        raise ValueError('Only production payloads without probes are accepted')
    version = re.search(r'NOTCH_CHINESE_VERSION\s+L"([^"]+)"', (ROOT / 'source/version.h').read_text('utf-8')).group(1)
    if stamp['version'] != version:
        raise ValueError('Payload version does not match source/version.h')
    artifacts = validated_payload(build, ROOT, stamp)
    support = args.support.resolve(strict=True)
    support_receipt = json.loads((support.parent / 'support-build.json').read_text('utf-8-sig'))
    support_inputs = {'version.h', 'native/product_version.rc', 'inno/support.cpp',
                      'inno/install_process.h', 'inno/install_paths.h'}
    if support_receipt.get('version') != version or support_receipt.get('sha256') != sha(support) or {item['path'] for item in support_receipt.get('inputs', [])} != support_inputs:
        raise ValueError('Installer support receipt mismatch; rebuild support')
    for item in support_receipt['inputs']:
        if sha(ROOT / 'source' / item['path']) != item['sha256']:
            raise ValueError('Installer support source changed; rebuild support')
    expected_version = tuple(map(int, version.split('-')[0].split('.'))) + (0,)
    for path in [support, build / 'NotchChineseRuntime.dll', build / 'NotchChineseLauncher.exe']:
        if binary_version(path) != expected_version:
            raise ValueError('Binary version mismatch: ' + str(path))
    output.mkdir(parents=True, exist_ok=True)
    compiler = ROOT.parent / '_ThirdParty/InnoSetup/7.1.0/ISCC.exe'
    with tempfile.TemporaryDirectory(prefix='NotchChinese-inno-', dir=output.parent) as temporary:
        stage = Path(temporary)
        entries = []
        for entry in artifacts:
            name = entry['name']
            relative = Path(name)
            source = (build / relative).resolve(strict=True)
            if build not in source.parents or relative.is_absolute() or '..' in relative.parts or entry['capture'] or re.search('probe|capture', name, re.I):
                raise ValueError('Unsafe payload: ' + name)
            if sha(source) != entry['sha256']:
                raise ValueError('Payload hash mismatch: ' + name)
            target = stage / relative
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(source, target)
            if sha(target) != entry['sha256']:
                raise ValueError('Payload changed during staging: ' + name)
            entries.append((name, entry['sha256']))
        files = []
        code = [f'SetArrayLength(PayloadNames, {len(entries)});', f'SetArrayLength(PayloadHashes, {len(entries)});']
        for i, (name, digest) in enumerate(entries):
            relative = name.replace('/', '\\')
            parent = str(Path(name).parent).replace('/', '\\')
            dest = '{app}\\ChineseLauncher' + ('\\' + parent if parent != '.' else '')
            files.append(f'Source: "{stage / name}"; DestDir: "{dest}"; Flags: ignoreversion uninsneveruninstall')
            code.extend([f"PayloadNames[{i}] := '{relative}';", f"PayloadHashes[{i}] := '{digest}';"])
        for name, text in [('files.iss', '\n'.join(files)), ('payload.iss', '\n'.join(code))]:
            (stage / name).write_text(text, 'utf-8-sig')
        staged_support = stage / 'installer-support.dll'
        shutil.copyfile(support, staged_support)
        if sha(staged_support) != support_receipt['sha256']:
            raise ValueError('Installer support changed during staging')
        compiled = stage / 'compiled'
        compiled.mkdir()
        command = [str(compiler), '/Qp', '/DSupportDll=' + str(staged_support), '/DPayloadInclude=' + str(stage / 'files.iss'), '/DPayloadCode=' + str(stage / 'payload.iss'), '/DPackageVersion=' + version, '/DNumericVersion=' + version.split('-')[0] + '.0', '/DPackageOutput=' + str(compiled)]
        if args.test_mode:
            command.append('/DTestMode')
        subprocess.run(command + [str(ROOT / 'source/inno/NotchChinese.iss')], check=True)
        validated_payload(build, ROOT, stamp)
        publish_installer(compiled / f'NotchChineseInstaller-{version}.exe', output / f'NotchChineseInstaller-{version}.exe')
    exe = output / f'NotchChineseInstaller-{version}.exe'
    receipt = {'version': version, 'installer': str(exe), 'sha256': sha(exe), 'payloadFiles': len(entries), 'testMode': args.test_mode,
               'payload': [{'name': name, 'sha256': digest} for name, digest in entries],
               'supportSha256': sha(args.support), 'sourceHashes': {str(p.relative_to(ROOT)): sha(p) for p in sorted((ROOT / 'source/inno').glob('*')) if p.is_file()}}
    (output / 'installer-build.json').write_text(json.dumps(receipt, indent=2), 'utf-8')
    print(json.dumps({key: receipt[key] for key in ['version', 'installer', 'sha256', 'payloadFiles', 'testMode']}))


if __name__ == '__main__':
    main()
