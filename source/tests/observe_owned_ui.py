"""Attach a verified read-only UI observer only to this runner's owned host."""
import ctypes as C
from ctypes import wintypes as W
import hashlib
import json
from pathlib import Path
import sys

import run_probe


def main():
    observer = Path(sys.argv.pop(1)).resolve(strict=True)
    receipt = json.loads((observer.parent / 'build-stamp.json').read_text('utf-8-sig'))
    digest = hashlib.sha256(observer.read_bytes()).hexdigest()
    if not any(row['name'] == observer.name and row['capture'] is True and
               row['sha256'] == digest for row in receipt['artifacts']):
        raise ValueError('Expected a verified capture-only probe build')
    host = Path(sys.argv[sys.argv.index('--host') + 1]).resolve(strict=True)
    edition = sys.argv[sys.argv.index('--edition') + 1]
    images = {'launcher': 'NotchLauncher.exe', 'indie': 'NotchIndie.exe'}
    if edition not in images:
        raise ValueError('UI observation is scoped to the authorized Launcher and Indie hosts')
    expected = host / images[edition]
    library = C.WinDLL(str(observer))
    callback = C.cast(library.NotchChinese_LaunchHook, C.c_void_p)
    user = C.WinDLL('user32', use_last_error=True)
    user.SetWindowsHookExW.argtypes = [C.c_int, C.c_void_p, W.HINSTANCE, W.DWORD]
    user.SetWindowsHookExW.restype = W.HANDLE
    user.UnhookWindowsHookEx.argtypes = [W.HANDLE]
    original = run_probe.desktop_windows
    hooks = {}

    def inspect(windows_api, desktop, kernel, job):
        rows = original(windows_api, desktop, kernel, job)
        for row in rows:
            main = row['title'] == 'Notch Launcher' if edition == 'launcher' else row['title'].startswith('Notch -')
            if not main or row['pid'] in hooks:
                continue
            process = kernel.OpenProcess(0x1000, False, row['pid'])
            if not process:
                continue
            try:
                member = W.BOOL()
                image = C.create_unicode_buffer(32768)
                capacity = W.DWORD(len(image))
                if not kernel.IsProcessInJob(process, job, C.byref(member)) or not member.value:
                    continue
                if not kernel.QueryFullProcessImageNameW(process, 0, image, C.byref(capacity)):
                    continue
                if Path(image.value).resolve(strict=True) != expected:
                    continue
                actual_pid = W.DWORD()
                thread = windows_api.GetWindowThreadProcessId(row['handle'], C.byref(actual_pid))
                if actual_pid.value != row['pid'] or thread != row['tid']:
                    continue
                hook = user.SetWindowsHookExW(3, callback, library._handle, thread)
                if not hook:
                    raise C.WinError(C.get_last_error())
                hooks[row['pid']] = hook
            finally:
                kernel.CloseHandle(process)
        return rows

    run_probe.desktop_windows = inspect
    try:
        return run_probe.main()
    finally:
        for hook in hooks.values():
            user.UnhookWindowsHookEx(hook)


if __name__ == '__main__':
    raise SystemExit(main())
