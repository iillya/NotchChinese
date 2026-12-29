"""Exercise the isolated Inno build against copied host files; never launch Notch."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import stat
import subprocess
import time
import uuid
import winreg

HOST_FILES = ['Notch.exe', 'Notch-UI.dll', 'WebCore.dll', 'Ultralight.dll', 'Notch-FwdFX.fx', 'NotchIndie.exe']


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--installer', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    receipt = json.loads((args.installer.parent / 'installer-build.json').read_text('utf-8'))
    assert receipt['testMode'] and digest(args.installer) == receipt['sha256']
    scope = uuid.uuid4().hex
    registry_root = rf'Software\NotchChinese\InstallerTests\Runs\{scope}'
    key_path = registry_root + r'\Classes\.dfx'
    test_scope = '/TESTSCOPE=' + scope
    root = args.output.resolve() / ('run-' + scope)
    host = root / 'Notch'
    host.mkdir(parents=True)
    for name in HOST_FILES:
        shutil.copyfile(Path(r'C:\Program Files\Notch 1.0') / name, host / name)
    originals = {name: digest(host / name) for name in HOST_FILES}
    checks = []

    def setup(name, directory, success=True, tasks=''):
        log = root / (name + '.log')
        command = [str(args.installer), '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART',
                   '/DIR=' + str(directory), '/LOG=' + str(log), test_scope]
        if tasks is not None:
            command.append('/TASKS=' + tasks)
        result = subprocess.run(command, timeout=120)
        assert (result.returncode == 0) == success, (name, result.returncode, str(log))
        checks.append(name)

    def uninstall(filename, *options):
        return subprocess.run([str(filename), '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART',
                               test_scope, *options], timeout=120)

    def isolated_uninstaller(patch_directory=None):
        directory = (patch_directory or payload) / '.inno'
        assert directory.resolve(strict=True) == directory
        assert not directory.stat().st_file_attributes & stat.FILE_ATTRIBUTE_REPARSE_POINT
        matches = []
        for filename in directory.iterdir():
            if re.fullmatch(r'unins[0-9]+\.exe', filename.name, re.IGNORECASE):
                info = filename.lstat()
                assert stat.S_ISREG(info.st_mode) and not info.st_file_attributes & stat.FILE_ATTRIBUTE_REPARSE_POINT
                data = filename.with_suffix('.dat')
                info = data.lstat()
                assert stat.S_ISREG(info.st_mode) and not info.st_file_attributes & stat.FILE_ATTRIBUTE_REPARSE_POINT
                matches.append(filename)
        assert len(matches) == 1, (str(directory), matches)
        return matches[0]

    def wait_for_teardown(filename):
        data = filename.with_suffix('.dat')
        deadline = time.monotonic() + 15
        while filename.exists() or data.exists():
            assert time.monotonic() < deadline, ('Inno uninstaller teardown timed out', filename)
            time.sleep(0.1)

    bad = root / 'InvalidHost'
    bad.mkdir()
    setup('reject-wrong-host', bad, False)
    library = host / 'Notch-UI.dll'
    original_library = host / 'Notch-UI.fixture'
    library.rename(original_library)
    try:
        library.write_bytes(b'not a PE image')
        setup('reject-invalid-x64-dependency', host, False)
        assert not (host / 'ChineseLauncher').exists()
    finally:
        library.unlink()
        original_library.rename(library)
    dependency = host / 'WebCore.dll'
    original_dependency = host / 'WebCore.fixture'
    dependency.rename(original_dependency)
    try:
        setup('reject-missing-dependency', host, False)
        assert not (host / 'ChineseLauncher').exists()
    finally:
        original_dependency.rename(dependency)
    payload = host / 'ChineseLauncher'
    outside = root / 'preserve-outside'
    outside.mkdir()
    marker = outside / 'marker.txt'
    marker.write_bytes(b'unchanged')
    subprocess.run(['cmd.exe', '/d', '/c', 'mklink', '/J', str(payload), str(outside)], check=True, capture_output=True)
    try:
        setup('reject-directory-junction', host, False)
        assert marker.read_bytes() == b'unchanged'
    finally:
        os.rmdir(payload)  # Exact test junction; does not recurse into its target.
    payload.mkdir()
    conflict = payload / 'NotchChineseLauncher.exe'
    conflict.write_bytes(b'unowned')
    setup('reject-unowned-payload', host, False)
    assert conflict.read_bytes() == b'unowned'
    conflict.unlink()
    with winreg.CreateKey(winreg.HKEY_CURRENT_USER, key_path) as key:
        winreg.SetValueEx(key, '', 0, winreg.REG_SZ, 'Previous.Notch.Owner')
    setup('opt-out-preserves-association', host)
    with winreg.OpenKey(winreg.HKEY_CURRENT_USER, key_path) as key:
        assert winreg.QueryValueEx(key, '')[0] == 'Previous.Notch.Owner'
    opt_out_uninstaller = isolated_uninstaller()
    assert uninstall(opt_out_uninstaller).returncode == 0
    wait_for_teardown(opt_out_uninstaller)
    setup('fresh-install-default-association', host, tasks=None)
    installed_bytes = sum(p.stat().st_size for p in payload.rglob('*') if p.is_file())
    state = payload / '.inno/install-state.ini'
    assert state.is_file()
    isolated_uninstaller()
    second_host = root / 'Second Notch'
    second_host.mkdir()
    for name in HOST_FILES:
        shutil.copyfile(host / name, second_host / name)
    setup('install-second-directory', second_host)
    second_patch = second_host / 'ChineseLauncher'
    second_uninstaller = isolated_uninstaller(second_patch)
    assert uninstall(second_uninstaller).returncode == 0
    wait_for_teardown(second_uninstaller)
    assert state.is_file() and isolated_uninstaller().is_file()
    assert all(digest(payload / entry['name']) == entry['sha256'] for entry in receipt['payload'])
    assert not (payload / 'build-stamp.json').exists()
    assert not (payload / 'README.md').exists()
    assert not (host / 'NotchChineseRuntime.dll').exists()
    with winreg.OpenKey(winreg.HKEY_CURRENT_USER, key_path) as key:
        assert winreg.QueryValueEx(key, '')[0] == 'NotchChinese.Project'
    command_path = registry_root + r'\Classes\NotchChinese.Project\shell\open\command'
    custom_command = r'"C:\Notch fixture\CustomLauncher.exe" "%1"'
    with winreg.OpenKey(winreg.HKEY_CURRENT_USER, command_path, 0,
                        winreg.KEY_QUERY_VALUE | winreg.KEY_SET_VALUE) as key:
        original_command = winreg.QueryValueEx(key, '')
        winreg.SetValueEx(key, '', 0, winreg.REG_SZ, custom_command)
    try:
        setup('upgrade-preserves-custom-association-command', host, tasks='fileassoc')
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, command_path) as key:
            assert winreg.QueryValueEx(key, '') == (custom_command, winreg.REG_SZ)
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, key_path) as key:
            assert winreg.QueryValueEx(key, '')[0] == 'NotchChinese.Project'
        assert all(digest(payload / entry['name']) == entry['sha256'] for entry in receipt['payload'])
    finally:
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, command_path, 0, winreg.KEY_SET_VALUE) as key:
            winreg.SetValueEx(key, '', 0, original_command[1], original_command[0])
    setup('owned-upgrade', host)
    dictionary = payload / 'translations/dictionary_zh.json'
    edited = dictionary.read_bytes() + b'\nuser-modified\n'
    dictionary.write_bytes(edited)
    setup('upgrade-preserves-modified-backup', host)
    backups = list((payload / '.inno/backups').glob('*/translations/dictionary_zh.json'))
    assert any(path.read_bytes() == edited for path in backups)
    saved = state.read_bytes()
    state.write_bytes(saved.replace(b'Owner=NotchChinese.IsolatedTests', b'Owner=OtherInstaller'))
    setup('reject-foreign-owner', host, False)
    refused = uninstall(isolated_uninstaller())
    assert refused.returncode != 0 and (payload / 'NotchChineseRuntime.dll').is_file()
    checks.append('uninstall-rejects-foreign-owner')
    state.write_bytes(saved)
    dictionary.write_bytes(edited)
    unknown = payload / 'user-file.txt'
    unknown.write_text('preserve user data', 'utf-8')
    # Restore a managed association before exercising uninstall restoration.
    setup('association-upgrade', host, tasks='fileassoc')
    dictionary.write_bytes(edited)
    active_uninstaller = isolated_uninstaller()
    result = uninstall(active_uninstaller, '/LOG=' + str(root / 'uninstall.log'))
    assert result.returncode == 0
    wait_for_teardown(active_uninstaller)
    assert dictionary.read_bytes() == edited and unknown.is_file()
    assert not (payload / 'NotchChineseRuntime.dll').exists()
    assert all(digest(host / name) == expected for name, expected in originals.items())
    with winreg.OpenKey(winreg.HKEY_CURRENT_USER, key_path) as key:
        assert winreg.QueryValueEx(key, '')[0] == 'Previous.Notch.Owner'
    payload.rename(root / 'preserved-user-data')
    setup('association-recovery-install', host, tasks='fileassoc')
    recovery_uninstaller = isolated_uninstaller()
    failed_restore = uninstall(recovery_uninstaller, '/TESTASSOCRESTOREFAIL=1',
                               '/LOG=' + str(root / 'recovery-uninstall.log'))
    assert failed_restore.returncode == 0
    wait_for_teardown(recovery_uninstaller)
    assert state.is_file() and not (payload / 'NotchChineseRuntime.dll').exists()
    with winreg.OpenKey(winreg.HKEY_CURRENT_USER, key_path) as key:
        assert winreg.QueryValueEx(key, '')[0] == 'NotchChinese.Project'
    setup('recover-association-from-retained-record', host)
    with winreg.OpenKey(winreg.HKEY_CURRENT_USER, key_path) as key:
        assert winreg.QueryValueEx(key, '')[0] == 'Previous.Notch.Owner'
    recovered = uninstall(isolated_uninstaller())
    assert recovered.returncode == 0 and not state.exists()
    checks.extend(['association-failure-preserves-recovery', 'current-install-recovers-association'])
    for path in (key_path, registry_root + r'\Classes', registry_root):
        winreg.DeleteKey(winreg.HKEY_CURRENT_USER, path)
    checks.extend(['uninstall-preserves-user-files', 'uninstall-restores-association', 'original-host-unchanged'])
    report = {'passed': True, 'checks': checks, 'evidence': str(root), 'hostLaunched': False,
              'freshInstalledBytes': installed_bytes, 'freshInstalledMiB': round(installed_bytes / 1048576, 2)}
    (args.output / 'result.json').write_text(json.dumps(report, indent=2), 'utf-8')
    print(json.dumps(report))


if __name__ == '__main__':
    main()
