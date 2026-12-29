"""Run an owned Notch test Job, using a private desktop by default.

Only processes created by this script enter its kill-on-close Job. The probe
does not send input, attach to an existing Notch process, or write the install.
The explicitly authorized visible mode permits the official Computer Use tool
to operate the owned test window. Enumeration always filters by Job membership.
"""
from __future__ import annotations

import argparse
import ctypes as C
from ctypes import wintypes as W
import hashlib
import json
import os
from pathlib import Path
import subprocess
import time
import uuid


class JOB_ACCOUNTING(C.Structure):
    _fields_ = [('user', C.c_longlong), ('kernel', C.c_longlong),
               ('periodUser', C.c_longlong), ('periodKernel', C.c_longlong),
               ('pageFaults', W.DWORD), ('totalProcesses', W.DWORD),
               ('activeProcesses', W.DWORD), ('terminatedProcesses', W.DWORD)]


class STARTUPINFO(C.Structure):
    _fields_ = [
        ('cb', W.DWORD), ('lpReserved', W.LPWSTR), ('lpDesktop', W.LPWSTR),
        ('lpTitle', W.LPWSTR), ('dwX', W.DWORD), ('dwY', W.DWORD),
        ('dwXSize', W.DWORD), ('dwYSize', W.DWORD), ('dwXCountChars', W.DWORD),
        ('dwYCountChars', W.DWORD), ('dwFillAttribute', W.DWORD),
        ('dwFlags', W.DWORD), ('wShowWindow', W.WORD), ('cbReserved2', W.WORD),
        ('lpReserved2', C.POINTER(C.c_ubyte)), ('hStdInput', W.HANDLE),
        ('hStdOutput', W.HANDLE), ('hStdError', W.HANDLE),
    ]


class PROCESS_INFORMATION(C.Structure):
    _fields_ = [('hProcess', W.HANDLE), ('hThread', W.HANDLE),
                ('dwProcessId', W.DWORD), ('dwThreadId', W.DWORD)]


class IO_COUNTERS(C.Structure):
    _fields_ = [('ReadOperationCount', C.c_ulonglong),
                ('WriteOperationCount', C.c_ulonglong),
                ('OtherOperationCount', C.c_ulonglong),
                ('ReadTransferCount', C.c_ulonglong),
                ('WriteTransferCount', C.c_ulonglong),
                ('OtherTransferCount', C.c_ulonglong)]


class JOBOBJECT_BASIC_ACCOUNTING_INFORMATION(C.Structure):
    _fields_ = [('TotalUserTime', C.c_longlong), ('TotalKernelTime', C.c_longlong),
                ('ThisPeriodTotalUserTime', C.c_longlong),
                ('ThisPeriodTotalKernelTime', C.c_longlong),
                ('TotalPageFaultCount', W.DWORD), ('TotalProcesses', W.DWORD),
                ('ActiveProcesses', W.DWORD), ('TotalTerminatedProcesses', W.DWORD)]


class JOBOBJECT_BASIC_LIMIT_INFORMATION(C.Structure):
    _fields_ = [('PerProcessUserTimeLimit', C.c_longlong),
                ('PerJobUserTimeLimit', C.c_longlong), ('LimitFlags', W.DWORD),
                ('MinimumWorkingSetSize', C.c_size_t), ('MaximumWorkingSetSize', C.c_size_t),
                ('ActiveProcessLimit', W.DWORD), ('Affinity', C.c_size_t),
                ('PriorityClass', W.DWORD), ('SchedulingClass', W.DWORD)]


class JOBOBJECT_EXTENDED_LIMIT_INFORMATION(C.Structure):
    _fields_ = [('BasicLimitInformation', JOBOBJECT_BASIC_LIMIT_INFORMATION),
                ('IoInfo', IO_COUNTERS), ('ProcessMemoryLimit', C.c_size_t),
                ('JobMemoryLimit', C.c_size_t), ('PeakProcessMemoryUsed', C.c_size_t),
                ('PeakJobMemoryUsed', C.c_size_t)]


CREATE_SUSPENDED = 0x00000004
CREATE_UNICODE_ENVIRONMENT = 0x00000400
JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE = 0x00002000
JOB_OBJECT_EXTENDED_LIMIT_INFORMATION = 9
JOB_OBJECT_BASIC_ACCOUNTING_INFORMATION = 1
WAIT_TIMEOUT = 0x102


def quote(value: str) -> str:
    return subprocess.list2cmdline([value])


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open('rb') as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b''):
            digest.update(block)
    return digest.hexdigest()


def require_external(path: Path, project: Path) -> Path:
    resolved = path.resolve()
    try:
        resolved.relative_to(project.resolve())
    except ValueError:
        return resolved
    raise ValueError(f'Probe output must be outside the source tree: {resolved}')


def active_processes(kernel: C.WinDLL, job: W.HANDLE) -> int:
    accounting = JOBOBJECT_BASIC_ACCOUNTING_INFORMATION()
    if not kernel.QueryInformationJobObject(job, JOB_OBJECT_BASIC_ACCOUNTING_INFORMATION,
                                             C.byref(accounting), C.sizeof(accounting), None):
        raise C.WinError(C.get_last_error())
    return int(accounting.ActiveProcesses)


def desktop_windows(user: C.WinDLL, desktop: W.HANDLE, kernel: C.WinDLL,
                    job: W.HANDLE) -> list[dict[str, object]]:
    records: list[dict[str, object]] = []
    callback_type = C.WINFUNCTYPE(W.BOOL, W.HWND, W.LPARAM)

    @callback_type
    def collect(window: W.HWND, _parameter: W.LPARAM) -> W.BOOL:
        process = W.DWORD()
        thread = user.GetWindowThreadProcessId(window, C.byref(process))
        handle = kernel.OpenProcess(0x1000, False, process.value)
        if not handle:
            return True
        owned = W.BOOL()
        try:
            if not kernel.IsProcessInJob(handle, job, C.byref(owned)) or not owned.value:
                return True
        finally:
            kernel.CloseHandle(handle)
        title_length = min(int(user.GetWindowTextLengthW(window)), 32767)
        title = C.create_unicode_buffer(title_length + 1)
        class_name = C.create_unicode_buffer(512)
        user.GetWindowTextW(window, title, len(title))
        user.GetClassNameW(window, class_name, len(class_name))
        rectangle = W.RECT()
        user.GetWindowRect(window, C.byref(rectangle))
        records.append({
            'handle': int(window), 'pid': int(process.value), 'tid': int(thread),
            'visible': bool(user.IsWindowVisible(window)),
            'enabled': bool(user.IsWindowEnabled(window)),
            'class': class_name.value, 'title': title.value,
            'rect': [rectangle.left, rectangle.top, rectangle.right, rectangle.bottom],
        })
        if class_name.value == '#32770':
            texts = []

            @callback_type
            def dialog_text(child, _unused):
                child_process = W.DWORD()
                user.GetWindowThreadProcessId(child, C.byref(child_process))
                if child_process.value != process.value or len(texts) >= 32:
                    return False
                label = C.create_unicode_buffer(2048)
                if user.GetWindowTextW(child, label, len(label)) and label.value:
                    texts.append(label.value)
                return True

            user.EnumChildWindows(window, dialog_text, 0)
            records[-1]['dialogText'] = texts
        return True

    if not user.EnumDesktopWindows(desktop, collect, 0):
        error = C.get_last_error()
        if error:
            raise C.WinError(error)
    return records




def isolated_environment(base, directory):
    """Redirect process-local application configuration without changing the user environment."""
    profile = directory / 'profile'
    roaming = profile / 'AppData/Roaming'
    local = profile / 'AppData/Local'
    temporary = local / 'Temp'
    for path in [roaming, local, temporary, profile / 'Desktop']:
        path.mkdir(parents=True, exist_ok=False)
    return dict(base, USERPROFILE=str(profile), HOME=str(profile), APPDATA=str(roaming),
                LOCALAPPDATA=str(local), TEMP=str(temporary), TMP=str(temporary))


def read_statuses(path):
    # A concurrent append can leave the last record incomplete in this snapshot.
    return [json.loads(line) for line in path.read_bytes().splitlines(keepends=True)
            if line.endswith(b'\n') and line.strip()]


def menu_geometry_valid(rows, controls):
    """Standard headings share width; Help also reserves both display controls."""
    expected = {'File', 'Edit', 'Project', 'Devices', 'View', 'Help'}
    if len(rows) != 6 or {row['name'] for row in rows} != expected or len(controls) < 8:
        return False
    ordinary = sorted((row for row in rows if row['name'] != 'Help'), key=lambda row: row['x'])
    widths = [row['width'] for row in ordinary]
    if min(widths) <= 0 or max(widths) - min(widths) > 2:
        return False
    if len({row['y'] for row in rows}) != 1 or len({row['height'] for row in rows}) != 1 or rows[0]['height'] <= 0:
        return False
    ordered = sorted(rows, key=lambda row: row['x'])
    if any(abs(a['x'] + a['width'] - b['x']) > 2 for a, b in zip(ordered, ordered[1:])):
        return False
    if controls[2] <= controls[0] or controls[6] <= controls[4] or controls[4] < controls[2]:
        return False
    help_row = next(row for row in rows if row['name'] == 'Help')
    spacer = controls[12] if len(controls) >= 13 else 0
    if spacer < 0:
        return False
    reserved = controls[6] - controls[0] + spacer
    return max(widths) + reserved <= help_row['width'] <= max(widths) + reserved + help_row['height']


def host_processes_healthy(outcome, fixture):
    exits = outcome.get('builderExitsBeforeTermination', [])
    launcher_exit = outcome.get('launcherExitCodeBeforeTermination')
    # The original gateway returns 1 after handing off to a live Builder.
    # This applies only to the original-gateway baseline with an owned,
    # visible editor still alive at sampling, never to our launcher.
    gateway_handoff = (outcome.get('baselineGateway') is True and launcher_exit == 1 and
                       outcome.get('mainVisibleAfterSeconds') is not None and
                       any(item.get('exitCode') == 259 for item in exits))
    return bool((launcher_exit in (0, 259) or gateway_handoff) and
                all(item.get('exitCode') in (0, 259) for item in exits) and
                (not fixture or bool(exits)))


def probe_succeeded(outcome, *, production, fixture, uniform=False, hits=False, display=False):
    """Host/probe acceptance only, never a claim of complete UI localization."""
    statuses = outcome.get('statuses', [])
    ready = any(item.get('success') is True for item in statuses)
    visible = outcome.get('mainVisibleAfterSeconds') is not None
    clean = outcome.get('activeAfterTermination') == 0 and not outcome.get('incomplete', False)
    healthy = host_processes_healthy(outcome, fixture)
    content = production or outcome.get('probeRecords', 0) > 0
    if display:
        content = content and any(item.get('slug', {}).get('hookState') == 3 and
                                  item['slug'].get('enabled') is True and
                                  (not fixture or item['slug'].get('translated', 0) > 0) for item in statuses)
    return bool(ready and visible and clean and healthy and not outcome.get('timedOut', True) and content and
                (not fixture or outcome.get('fixtureUnchanged') is True) and
                (not uniform or outcome.get('uniformMenuWidths') is True) and
                (not hits or outcome.get('menuCenterHitsMatch') is True))


def open_owned_builder(kernel, job, host, process_id):
    """Keep a query-only identity handle, so early exits retain their code."""
    handle = kernel.OpenProcess(0x101000, False, process_id)  # query + synchronize
    if not handle:
        return None
    try:
        member = W.BOOL()
        name = C.create_unicode_buffer(32768)
        capacity = W.DWORD(len(name))
        if (not kernel.IsProcessInJob(handle, job, C.byref(member)) or not member.value or
                not kernel.QueryFullProcessImageNameW(handle, 0, name, C.byref(capacity))):
            return None
        image = Path(name.value).resolve()
        if image.parent != host or image.name.lower() not in {'notchindie.exe','notchedu.exe','notchvfx.exe','notchrfx.exe'}:
            return None
        result, handle = handle, None
        return result
    finally:
        if handle:
            kernel.CloseHandle(handle)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--launcher', type=Path, required=True)
    parser.add_argument('--host', type=Path, required=True)
    parser.add_argument('--probe-log', type=Path, required=True)
    parser.add_argument('--status-log', type=Path, required=True)
    parser.add_argument('--result', type=Path, required=True)
    parser.add_argument('--timeout', type=int, default=45)
    parser.add_argument('--settle', type=int, default=12)
    parser.add_argument('--production', action='store_true')
    parser.add_argument('--baseline-launcher', action='store_true',
                        help='Launch only the original Launcher inside the same isolated Job, without translation hooks')
    parser.add_argument('--baseline-gateway', action='store_true',
                        help='Open the guarded fixture through the original gateway in the isolated Job, without translation hooks')
    parser.add_argument('--sample-resources', action='store_true',
                        help='Record bounded Job CPU and peak committed memory samples')
    parser.add_argument('--preview', action='store_true', help='Keep one visible production preview open until the user closes it')
    parser.add_argument('--display-diagnostics', action='store_true',
                        help='Opt in to bounded numeric display-gate counters, without text capture')
    parser.add_argument('--geometry-helper', type=Path)
    parser.add_argument('--expect-uniform-menu', action='store_true')
    parser.add_argument('--expect-menu-hits', action='store_true')
    parser.add_argument('--project', type=Path)
    parser.add_argument('--defer-project', action='store_true',
                        help='Hash the fixture but open it later through the authorized UI')
    parser.add_argument('--edition', choices=('indie','edu','vfx','rfx','launcher'),
                        help='Explicitly authorized edition for startup-hook diagnostics')
    parser.add_argument('--visible-desktop', action='store_true',
                        help='Explicitly authorized interactive test; still restricted to this Job')
    parser.add_argument('--stop-file', type=Path)
    args = parser.parse_args()
    baseline = args.baseline_launcher or args.baseline_gateway
    if args.baseline_gateway and (args.baseline_launcher or not args.production or args.edition or
                                  not args.project or args.defer_project or args.visible_desktop or
                                  args.geometry_helper or args.preview or args.display_diagnostics):
        raise ValueError('Gateway baseline requires a private production run of the guarded fixture without translation helpers')
    if args.baseline_launcher and (not args.production or args.edition != 'launcher' or
                                  args.geometry_helper or args.project or args.preview):
        raise ValueError('Baseline is restricted to the original Launcher without capture or project helpers')
    if args.preview and (not args.production or not args.visible_desktop):
        raise ValueError('Preview requires visible production mode')
    project = Path(__file__).resolve().parents[2]
    launcher = args.launcher.resolve(strict=True)
    host = args.host.resolve(strict=True)
    if baseline:
        launcher = (host / ('Notch.exe' if args.baseline_gateway else 'NotchLauncher.exe')).resolve(strict=True)
        if launcher.parent != host:
            raise ValueError('Baseline Launcher must belong to the selected host')
    probe_log = require_external(args.probe_log, project)
    status_log = require_external(args.status_log, project)
    result_path = require_external(args.result, project)
    stop_file = require_external(args.stop_file, project) if args.stop_file else None
    if stop_file and stop_file.exists():
        raise FileExistsError(f'Stop signal already exists: {stop_file}')
    if (args.expect_uniform_menu or args.expect_menu_hits) and not args.geometry_helper:
        raise ValueError('Uniform-menu verification requires a geometry helper')
    helper = args.geometry_helper.resolve(strict=True) if args.geometry_helper else None
    fixture = args.project.resolve(strict=True) if args.project else None
    if args.defer_project and not fixture:
        raise ValueError('Deferred opening requires a guarded project fixture')
    if fixture:
        fixture_root = Path(os.environ['TEMP']) / 'NotchChinese-work' / 'fixtures'
        if not fixture.is_relative_to(fixture_root.resolve()) or fixture.suffix.lower() != '.dfx':
            raise ValueError('Only task-owned .dfx fixtures are allowed')
        fixture_hash = sha256(fixture)
    for path in (probe_log, status_log, result_path):
        path.parent.mkdir(parents=True, exist_ok=True)
        if path.exists():
            raise FileExistsError(f'Refusing to overwrite probe evidence: {path}')
    if (host / 'Notch.exe').resolve(strict=True).parent != host:
        raise ValueError('Host directory must directly contain Notch.exe')

    kernel = C.WinDLL('kernel32', use_last_error=True)
    user = C.WinDLL('user32', use_last_error=True)
    user.CreateDesktopW.argtypes = [W.LPCWSTR, W.LPCWSTR, C.c_void_p, W.DWORD, W.DWORD, C.c_void_p]
    user.CreateDesktopW.restype = W.HANDLE
    user.OpenDesktopW.argtypes = [W.LPCWSTR, W.DWORD, W.BOOL, W.DWORD]
    user.OpenDesktopW.restype = W.HANDLE
    user.CloseDesktop.argtypes = [W.HANDLE]
    user.EnumDesktopWindows.argtypes = [W.HANDLE, C.c_void_p, W.LPARAM]
    user.EnumChildWindows.argtypes = [W.HWND, C.c_void_p, W.LPARAM]
    user.GetWindowTextLengthW.argtypes = [W.HWND]
    user.GetWindowTextW.argtypes = [W.HWND, W.LPWSTR, C.c_int]
    user.GetClassNameW.argtypes = [W.HWND, W.LPWSTR, C.c_int]
    user.GetWindowThreadProcessId.argtypes = [W.HWND, C.POINTER(W.DWORD)]
    user.GetWindowRect.argtypes = [W.HWND, C.POINTER(W.RECT)]
    kernel.CreateProcessW.argtypes = [W.LPCWSTR, W.LPWSTR, C.c_void_p, C.c_void_p,
                                      W.BOOL, W.DWORD, C.c_void_p, W.LPCWSTR,
                                      C.POINTER(STARTUPINFO), C.POINTER(PROCESS_INFORMATION)]
    kernel.CreateJobObjectW.argtypes = [C.c_void_p, W.LPCWSTR]
    kernel.CreateJobObjectW.restype = W.HANDLE
    kernel.SetInformationJobObject.argtypes = [W.HANDLE, C.c_int, C.c_void_p, W.DWORD]
    kernel.QueryInformationJobObject.argtypes = [W.HANDLE, C.c_int, C.c_void_p, W.DWORD, C.c_void_p]
    kernel.AssignProcessToJobObject.argtypes = [W.HANDLE, W.HANDLE]
    kernel.ResumeThread.argtypes = [W.HANDLE]
    kernel.ResumeThread.restype = W.DWORD
    kernel.TerminateJobObject.argtypes = [W.HANDLE, W.UINT]
    kernel.TerminateProcess.argtypes = [W.HANDLE, W.UINT]
    kernel.WaitForSingleObject.argtypes = [W.HANDLE, W.DWORD]
    kernel.GetExitCodeProcess.argtypes = [W.HANDLE, C.POINTER(W.DWORD)]
    kernel.QueryFullProcessImageNameW.argtypes = [W.HANDLE, W.DWORD, W.LPWSTR, C.POINTER(W.DWORD)]
    kernel.CloseHandle.argtypes = [W.HANDLE]
    kernel.OpenProcess.argtypes = [W.DWORD, W.BOOL, W.DWORD]
    kernel.OpenProcess.restype = W.HANDLE
    kernel.IsProcessInJob.argtypes = [W.HANDLE, W.HANDLE, C.POINTER(W.BOOL)]

    desktop_name = 'Default' if args.visible_desktop else 'NotchChineseProbe_' + uuid.uuid4().hex
    desktop = (user.OpenDesktopW(desktop_name, 0, False, 0x01FF) if args.visible_desktop else
               user.CreateDesktopW(desktop_name, None, None, 0, 0x01FF, None))
    if not desktop:
        raise C.WinError(C.get_last_error())
    job_name = 'Local\\NotchChineseProbeJob_' + uuid.uuid4().hex
    job = kernel.CreateJobObjectW(None, job_name)
    if not job:
        user.CloseDesktop(desktop)
        raise C.WinError(C.get_last_error())
    limits = JOBOBJECT_EXTENDED_LIMIT_INFORMATION()
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE
    if not kernel.SetInformationJobObject(job, JOB_OBJECT_EXTENDED_LIMIT_INFORMATION,
                                           C.byref(limits), C.sizeof(limits)):
        kernel.CloseHandle(job)
        user.CloseDesktop(desktop)
        raise C.WinError(C.get_last_error())

    info = STARTUPINFO(cb=C.sizeof(STARTUPINFO), lpDesktop='WinSta0\\' + desktop_name)
    process = PROCESS_INFORMATION()
    environment = dict(isolated_environment(os.environ, status_log.parent), NOTCH_CHINESE_PROBE_LOG=str(probe_log),
                       NOTCH_CHINESE_STATUS_LOG=str(status_log), PYTHONDONTWRITEBYTECODE='1')
    if args.display_diagnostics:
        environment['NOTCH_CHINESE_DISPLAY_DIAGNOSTICS'] = '1'
    block = C.create_unicode_buffer('\0'.join(f'{key}={value}' for key, value in
                                               sorted(environment.items(), key=lambda item: item[0].upper())) + '\0\0')
    mode = '' if args.production else '--probe '
    project_argument = f' -- {quote(str(fixture))}' if fixture and not args.defer_project else ''
    edition_argument = f' --edition {args.edition}' if args.edition else ''
    command = C.create_unicode_buffer(
        f'{quote(str(launcher))} {mode}--no-dialog --host {quote(str(host))}{edition_argument}{project_argument}')
    if baseline:
        command = C.create_unicode_buffer(quote(str(launcher)) +
            (f' {quote(str(fixture))}' if args.baseline_gateway else ''))
    started = time.time()
    retained_builders = {}
    created = kernel.CreateProcessW(str(launcher), command, None, None, False,
                                    CREATE_SUSPENDED | CREATE_UNICODE_ENVIRONMENT,
                                    block, str(launcher.parent), C.byref(info), C.byref(process))
    if not created:
        kernel.CloseHandle(job)
        user.CloseDesktop(desktop)
        raise C.WinError(C.get_last_error())
    outcome: dict[str, object] = {
        'desktop': desktop_name,
        'launcherPid': int(process.dwProcessId),
        'launcherSha256': sha256(launcher),
        'started': started,
        'host': str(host),
        'ownedJob': True,
        'isolatedConfiguration': True,
        'baselineLauncher': args.baseline_launcher,
        'baselineGateway': args.baseline_gateway,
        'profileDirectory': environment['USERPROFILE'],
    }
    try:
        if not kernel.AssignProcessToJobObject(job, process.hProcess):
            error = C.get_last_error()
            kernel.TerminateProcess(process.hProcess, 125)
            kernel.WaitForSingleObject(process.hProcess, 5000)
            raise C.WinError(error)
        if kernel.ResumeThread(process.hThread) == 0xFFFFFFFF:
            raise C.WinError(C.get_last_error())
        deadline = float('inf') if args.preview else time.monotonic() + args.timeout
        ready_at: float | None = None
        hook_ready = baseline
        next_window_check = 0.0
        next_resource_sample = 0.0
        last_status_size = 0
        resource_samples = []
        while time.monotonic() < deadline:
            if args.sample_resources and time.monotonic() >= next_resource_sample and len(resource_samples) < 1800:
                next_resource_sample = time.monotonic() + 1.0
                accounting = JOB_ACCOUNTING()
                memory = JOBOBJECT_EXTENDED_LIMIT_INFORMATION()
                if not kernel.QueryInformationJobObject(job, 1, C.byref(accounting), C.sizeof(accounting), None):
                    raise C.WinError(C.get_last_error())
                if not kernel.QueryInformationJobObject(job, 9, C.byref(memory), C.sizeof(memory), None):
                    raise C.WinError(C.get_last_error())
                resource_samples.append({'elapsedSeconds': round(time.time() - started, 3),
                                         'cpuSeconds': (accounting.user + accounting.kernel) / 10000000,
                                         'peakCommittedBytes': int(memory.PeakJobMemoryUsed),
                                         'activeProcesses': int(accounting.activeProcesses)})
            if stop_file and stop_file.exists():
                outcome['stopRequested'] = True
                break
            if status_log.exists() and status_log.stat().st_size != last_status_size:
                last_status_size = status_log.stat().st_size
                statuses = read_statuses(status_log)
                hook_ready = any(item.get('success') for item in statuses)
                for item in statuses:
                    process_id = item.get('pid')
                    if item.get('success') and process_id and process_id not in retained_builders:
                        retained = open_owned_builder(kernel, job, host, process_id)
                        if retained:
                            retained_builders[process_id] = retained
            # Early CBT readiness is intentionally earlier than first layout.
            # Do not terminate the probe while the main frame is still hidden.
            if hook_ready and time.monotonic() >= next_window_check:
                next_window_check = time.monotonic() + 1.0
                windows = desktop_windows(user, desktop, kernel, job)
                for window in windows:
                    process_id = window['pid']
                    if process_id not in retained_builders:
                        retained = open_owned_builder(kernel, job, host, process_id)
                        if retained:
                            retained_builders[process_id] = retained
                if ready_at is None and any(window['visible'] and
                       (window['title'] == 'Notch Launcher' if args.edition == 'launcher'
                        else window['title'].startswith('Notch -')) for window in windows):
                    ready_at = time.monotonic()
                    outcome['mainVisibleAfterSeconds'] = time.time() - started
            if args.preview and ready_at is not None and retained_builders:
                exits = []
                for retained in retained_builders.values():
                    code = W.DWORD()
                    if kernel.GetExitCodeProcess(retained, C.byref(code)):
                        exits.append(code.value)
                if exits and all(code != 259 for code in exits):
                    outcome['userClosedPreview'] = True
                    break
            if not args.preview and ready_at is not None and time.monotonic() - ready_at >= args.settle:
                break
            if active_processes(kernel, job) == 0:
                break
            time.sleep(0.1)
        outcome['activeBeforeTermination'] = active_processes(kernel, job)
        launcher_exit = W.DWORD()
        if kernel.GetExitCodeProcess(process.hProcess, C.byref(launcher_exit)):
            outcome['launcherExitCodeBeforeTermination'] = launcher_exit.value
        outcome['builderExitsBeforeTermination'] = []
        for process_id, retained in retained_builders.items():
            exit_code = W.DWORD()
            if kernel.GetExitCodeProcess(retained, C.byref(exit_code)):
                outcome['builderExitsBeforeTermination'].append({'pid':process_id,'exitCode':exit_code.value})
        outcome['windows'] = desktop_windows(user, desktop, kernel, job)
        if helper:
            frames = [window for window in outcome['windows'] if window['visible'] and window['title'].startswith('Notch -')]
            if len(frames) != 1:
                outcome['geometryError'] = 'Expected one visible owned frame'
            else:
                frame = frames[0]
                geometry = result_path.with_suffix('.menu.jsonl')
                header = result_path.with_suffix('.frame.bmp' if fixture else '.header.bmp')
                helper_info = STARTUPINFO(cb=C.sizeof(STARTUPINFO), lpDesktop='WinSta0\\' + desktop_name)
                helper_process = PROCESS_INFORMATION()
                full = ' full' if fixture else ''
                helper_command = C.create_unicode_buffer(f'{quote(str(helper))} {frame["handle"]} {frame["pid"]} {quote(str(geometry))} {quote(str(header))}{full}')
                if not kernel.CreateProcessW(str(helper), helper_command, None, None, False,
                        CREATE_SUSPENDED | CREATE_UNICODE_ENVIRONMENT | 0x08000000,
                        block, str(helper.parent), C.byref(helper_info), C.byref(helper_process)):
                    raise C.WinError(C.get_last_error())
                try:
                    if not kernel.AssignProcessToJobObject(job, helper_process.hProcess):
                        error = C.get_last_error()
                        kernel.TerminateProcess(helper_process.hProcess, 125)
                        kernel.WaitForSingleObject(helper_process.hProcess, 5000)
                        raise C.WinError(error)
                    kernel.ResumeThread(helper_process.hThread)
                    waited = kernel.WaitForSingleObject(helper_process.hProcess, 20000)
                    exit_code = W.DWORD()
                    kernel.GetExitCodeProcess(helper_process.hProcess, C.byref(exit_code))
                    outcome['geometryHelperExitCode'] = int(exit_code.value)
                    outcome['geometryHelperTimedOut'] = waited == 258
                    if geometry.exists():
                        rows = [json.loads(line) for line in geometry.read_text('utf-8-sig').splitlines() if line.strip()]
                        outcome['menuGeometry'] = rows
                        outcome['menuCenterHitsMatch'] = len(rows)==6 and all(row.get('hitMatches',False) for row in rows)
                    outcome['headerImage'] = str(header) if header.exists() else None
                finally:
                    kernel.CloseHandle(helper_process.hThread)
                    kernel.CloseHandle(helper_process.hProcess)
        outcome['timedOut'] = time.monotonic() >= deadline
        outcome['statusExists'] = status_log.exists()
        outcome['probeExists'] = probe_log.exists()
        if status_log.exists():
            outcome['statuses'] = read_statuses(status_log)
        if 'menuGeometry' in outcome:
            controls = next((row['menuGeometry'] for row in reversed(outcome.get('statuses', []))
                             if len(row.get('menuGeometry', [])) >= 8 and row['menuGeometry'][6] > 0), [])
            outcome['uniformMenuWidths'] = menu_geometry_valid(outcome['menuGeometry'], controls)
            outcome['menuWidthScope'] = 'standard headings plus measured extended Help controls'
        if probe_log.exists():
            lines = [line for line in probe_log.read_text('utf-8').splitlines() if line.strip()]
            outcome['probeRecords'] = len(lines)
            outcome['probeSha256'] = sha256(probe_log)
        kernel.TerminateJobObject(job, 0)
        stop_deadline = time.monotonic() + 10
        while active_processes(kernel, job) and time.monotonic() < stop_deadline:
            time.sleep(0.05)
        outcome['activeAfterTermination'] = active_processes(kernel, job)
        if fixture:
            outcome['fixtureSha256Before'] = fixture_hash
            outcome['fixtureSha256After'] = sha256(fixture)
            outcome['fixtureUnchanged'] = outcome['fixtureSha256Before'] == outcome['fixtureSha256After']
        outcome['durationSeconds'] = round(time.time() - started, 3)
        if args.sample_resources:
            outcome['resourceSamples'] = resource_samples
        result_path.write_text(json.dumps(outcome, ensure_ascii=False, indent=2), 'utf-8')
        print(json.dumps({key: outcome.get(key) for key in
                          ('launcherPid', 'timedOut', 'probeRecords',
                           'activeBeforeTermination', 'activeAfterTermination')}, ensure_ascii=False))
        if baseline:
            return 0 if (outcome.get('mainVisibleAfterSeconds') is not None and
                         not outcome['timedOut'] and outcome['activeAfterTermination'] == 0 and
                         host_processes_healthy(outcome, bool(fixture)) and
                         (not fixture or outcome.get('fixtureUnchanged') is True)) else 3
        return 0 if probe_succeeded(outcome, production=args.production, fixture=bool(fixture),
                                    uniform=args.expect_uniform_menu, hits=args.expect_menu_hits,
                                    display=args.display_diagnostics) else 3
    finally:
        if active_processes(kernel, job):
            kernel.TerminateJobObject(job, 125)
        cleanup_deadline = time.monotonic() + 10
        while active_processes(kernel, job) and time.monotonic() < cleanup_deadline:
            time.sleep(0.05)
        if not result_path.exists():
            outcome['incomplete'] = True
            outcome['activeAfterTermination'] = active_processes(kernel, job)
            if fixture:
                outcome['fixtureUnchanged'] = sha256(fixture) == fixture_hash
            result_path.write_text(json.dumps(outcome, ensure_ascii=False, indent=2), 'utf-8')
        for retained in retained_builders.values():
            kernel.CloseHandle(retained)
        kernel.CloseHandle(process.hThread)
        kernel.CloseHandle(process.hProcess)
        kernel.CloseHandle(job)
        user.CloseDesktop(desktop)


if __name__ == '__main__':
    raise SystemExit(main())

