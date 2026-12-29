"""Reject incomplete, extra, stale or altered delivery payloads before compilation."""
import copy
import importlib.util
import json
from pathlib import Path
import tempfile
import sys

sys.dont_write_bytecode = True

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location('notch_installer_package', ROOT / 'source/inno/package.py')
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)


def main():
    checks = 0
    with tempfile.TemporaryDirectory(prefix='NotchChinese-package-checks-') as temporary:
        root = Path(temporary) / 'source-root'
        build = Path(temporary) / 'build'
        (root / 'source').mkdir(parents=True)
        (root / 'translations').mkdir()
        (root / 'source/version.h').write_text('fixture', 'utf-8')
        (root / 'translations/ui_components_zh.json').write_text(json.dumps({'components': {'menu': {}}}), 'utf-8')
        names = ['NotchChineseRuntime.dll', 'NotchChineseLauncher.exe', 'translations/dictionary_zh.json',
                 'licenses/MinHook.txt', 'ui-packages/menu.uipak', 'ui-packages/overlay-manifest.json']
        entries = []
        for name in names:
            file = build / name
            file.parent.mkdir(parents=True, exist_ok=True)
            file.write_bytes(b'fixture')
            entries.append({'name': name, 'sha256': module.sha(file), 'capture': False})
        stamp = {'schema': 'notch-chinese-build-v1', 'configuration': 'Production', 'fontOrCaptureProbeIncluded': False,
                 'artifacts': entries, 'inputs': [{'path': p.relative_to(root).as_posix(), 'sha256': module.sha(p)}
                                                for p in root.rglob('*') if p.is_file()],
                 'host': {key: 'a' * 64 for key in ['notchExeSha256', 'notchUiSha256', 'forwardFxSha256',
                          'indieExeSha256', 'webCoreSha256', 'ultralightSha256']}}
        assert len(module.validated_payload(build, root, stamp)) == 5
        checks += 1
        publication = Path(temporary) / 'published.exe'
        module.publish_installer(build / 'NotchChineseLauncher.exe', publication)
        assert publication.read_bytes() == b'fixture'
        assert not list(Path(temporary).glob('*.publishing-*'))
        checks += 1
        mutations = [lambda s: s.update(configuration='All'), lambda s: s.update(fontOrCaptureProbeIncluded=True),
                     lambda s: s['artifacts'].pop(), lambda s: s['artifacts'].append(copy.deepcopy(entries[0])),
                     lambda s: s['artifacts'][0].update(name='unrelated.exe'),
                     lambda s: s['artifacts'][0].update(capture=True),
                     lambda s: s['artifacts'][0].update(sha256='b' * 64),
                     lambda s: s['inputs'].pop(), lambda s: s['inputs'][0].update(sha256='b' * 64),
                     lambda s: s['host'].pop('webCoreSha256')]
        for mutate in mutations:
            changed = copy.deepcopy(stamp)
            mutate(changed)
            try:
                module.validated_payload(build, root, changed)
            except ValueError:
                checks += 1
            else:
                raise AssertionError('Invalid package was accepted')
    print(f'PASS: {checks} production allowlist, source freshness and host binding checks')


if __name__ == '__main__':
    main()
