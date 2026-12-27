"""Shared helpers of the updater suite. Importing this only creates out/.

Finding, stopping and restarting copies, portable_ini() and source_version() come from
tests/live/installed.py.

The real ini and the HKCU Run key are only ever read. Every exe the suite starts runs from a
folder under out/ that portable_ini() has made portable.
"""
import ctypes as C, ctypes.wintypes as W, hashlib, json, os, shutil, subprocess, sys, time, winreg
from pathlib import Path

HERE = Path(__file__).resolve().parent
LIVE = HERE.parent / 'live'
ROOT = HERE / 'out'
ROOT.mkdir(exist_ok=True)
RESULTS = ROOT / 'results.json'

sys.path.insert(0, str(LIVE))
from installed import (INI, REPO, installed_exe, portable_ini, processes, source_version,  # noqa: E402
                       start_installed, stop_all)
from mr_ctl import main_window  # noqa: E402

REPOS = {'memreduct': REPO, 'routine': REPO / 'routine'}
BIN = REPO / 'bin/64/memreduct.exe'

# ---- Win32 ------------------------------------------------------------------------------------

u = C.WinDLL('user32', use_last_error=True)
k = C.WinDLL('kernel32', use_last_error=True)
CB = C.WINFUNCTYPE(W.BOOL, W.HWND, W.LPARAM)
INVALID_HANDLE_VALUE = C.c_void_p(-1).value


class SI(C.Structure):
    _fields_ = [('cb', W.DWORD), ('reserved', W.LPWSTR), ('desktop', W.LPWSTR), ('title', W.LPWSTR),
                ('x', W.DWORD), ('y', W.DWORD), ('cx', W.DWORD), ('cy', W.DWORD), ('charsx', W.DWORD),
                ('charsy', W.DWORD), ('fill', W.DWORD), ('flags', W.DWORD), ('show', W.WORD),
                ('reserved2size', W.WORD), ('reserved2', C.c_void_p), ('stdin', W.HANDLE),
                ('stdout', W.HANDLE), ('stderr', W.HANDLE)]


class PI(C.Structure):
    _fields_ = [('process', W.HANDLE), ('thread', W.HANDLE), ('pid', W.DWORD), ('tid', W.DWORD)]


def _declare(function, restype, *argtypes):
    function.restype = restype
    function.argtypes = list(argtypes)


_declare(u.EnumWindows, W.BOOL, CB, W.LPARAM)
_declare(u.EnumChildWindows, W.BOOL, W.HWND, CB, W.LPARAM)
_declare(u.GetWindowThreadProcessId, W.DWORD, W.HWND, C.POINTER(W.DWORD))
_declare(u.GetWindowTextW, C.c_int, W.HWND, W.LPWSTR, C.c_int)
_declare(u.GetClassNameW, C.c_int, W.HWND, W.LPWSTR, C.c_int)
_declare(u.IsWindowVisible, W.BOOL, W.HWND)
_declare(u.IsWindow, W.BOOL, W.HWND)
_declare(u.PostMessageW, W.BOOL, W.HWND, W.UINT, W.WPARAM, W.LPARAM)
_declare(u.SendMessageW, C.c_ssize_t, W.HWND, W.UINT, W.WPARAM, W.LPARAM)
_declare(u.GetDlgItem, W.HWND, W.HWND, C.c_int)
_declare(u.GetDlgCtrlID, C.c_int, W.HWND)
_declare(k.CreateFileW, W.HANDLE, W.LPCWSTR, W.DWORD, W.DWORD, C.c_void_p, W.DWORD, W.DWORD, W.HANDLE)
_declare(k.CloseHandle, W.BOOL, W.HANDLE)
_declare(k.SetFileAttributesW, W.BOOL, W.LPCWSTR, W.DWORD)
_declare(k.WritePrivateProfileStringW, W.BOOL, W.LPCWSTR, W.LPCWSTR, W.LPCWSTR, W.LPCWSTR)
_declare(k.CreateProcessW, W.BOOL, W.LPCWSTR, W.LPWSTR, C.c_void_p, C.c_void_p, W.BOOL, W.DWORD,
         C.c_void_p, W.LPCWSTR, C.POINTER(SI), C.POINTER(PI))
_declare(k.ResumeThread, W.DWORD, W.HANDLE)
_declare(k.WaitForSingleObject, W.DWORD, W.HANDLE, W.DWORD)
_declare(k.TerminateProcess, W.BOOL, W.HANDLE, W.UINT)
_declare(k.GetExitCodeProcess, W.BOOL, W.HANDLE, C.POINTER(W.DWORD))


def windows(pid):
    out = []

    def cb(h, _):
        p = W.DWORD()
        u.GetWindowThreadProcessId(h, C.byref(p))
        if p.value == pid:
            t = C.create_unicode_buffer(2048)
            c = C.create_unicode_buffer(128)
            u.GetWindowTextW(h, t, len(t))
            u.GetClassNameW(h, c, len(c))
            out.append((h, t.value, c.value, bool(u.IsWindowVisible(h))))
        return True

    u.EnumWindows(CB(cb), 0)
    return out


def children(h):
    out = []

    def cb(ch, _):
        b = C.create_unicode_buffer(4096)
        u.GetWindowTextW(ch, b, len(b))
        out.append(b.value)
        return True

    u.EnumChildWindows(h, CB(cb), 0)
    return '\n'.join(out)


def close_dialog(h):
    # WM_CLOSE is native cancellation; no affirmative update or download button is ever clicked.
    u.PostMessageW(h, 0x10, 0, 0)


# ---- processes and files ----------------------------------------------------------------------

def ps(code):
    p = subprocess.run(['powershell', '-NoProfile', '-Command', code], capture_output=True, text=True,
                       errors='replace')
    if p.returncode:
        raise RuntimeError(p.stderr)
    return p.stdout.strip()


def quoted(text):
    return "'" + str(text).replace("'", "''") + "'"


def sha(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def sha_or_none(path):
    return sha(path) if path and Path(path).is_file() else None


def file_version(path):
    return ps('(Get-Item -LiteralPath ' + quoted(path) + ').VersionInfo.FileVersion')


def wait_app(path, timeout=8):
    wanted = os.path.normcase(os.path.normpath(path))
    end = time.time() + timeout
    while time.time() < end:
        for p in processes():
            if p['Path'] and os.path.normcase(p['Path']) == wanted and main_window(p['Id']):
                return p
        time.sleep(.2)
    return None


# ---- scratch copies ---------------------------------------------------------------------------

def portable(folder):
    """installed.portable_ini(), which copies the real ini, plus two overrides in that copy.

    Startup update check off: a copy without memreduct.lng is offered the language pack, so it
    would open the update dialog by itself, and that blocks the manual check the suite makes.
    Automatic install off: otherwise the language pack would be downloaded without a click.
    """
    portable_ini(folder)
    ini = str(Path(folder) / 'memreduct.ini')
    for key, value in [('CheckUpdatesPeriod', '0'), ('IsAutoinstallUpdates', 'false')]:
        if not k.WritePrivateProfileStringW('memreduct', key, value, ini):
            raise C.WinError(C.get_last_error())
    (Path(folder) / 'memreduct.lng').unlink(missing_ok=True)


def scratch(name):
    """out/<name>/memreduct.exe: a fresh copy of the build in a portable folder."""
    folder = ROOT / name
    portable(folder)
    target = folder / 'memreduct.exe'
    for path in (target, Path(str(target) + '.old')):
        if path.exists():
            k.SetFileAttributesW(str(path), 128)  # a killed run can leave it read-only
            path.unlink()
    shutil.copy2(BIN, target)
    return target


def cache_copy(name):
    """The downloaded-update stand-in that is run with /u."""
    portable(ROOT)
    cache = ROOT / ('update-' + name + '.exe')
    shutil.copy2(BIN, cache)
    return cache


def start(exe, args=''):
    return subprocess.Popen('"' + str(exe) + '"' + (' ' + args if args else ''), cwd=str(Path(exe).parent))


def update_args(folder):
    return '/u /S /D=' + str(folder).replace('/', '\\')


def finish_update(p, timeout=25):
    dialogs = []
    end = time.time() + timeout
    while p.poll() is None and time.time() < end:
        for h, _, c, v in windows(p.pid):
            if v and c == '#32770':
                text = children(h)
                if text:
                    if text not in dialogs:
                        dialogs.append(text)
                    close_dialog(h)
        time.sleep(.1)
    if p.poll() is None:
        p.terminate()
        p.wait()
        raise RuntimeError('updater timed out ' + str(dialogs))
    time.sleep(1)
    return p.returncode, dialogs


# ---- results ----------------------------------------------------------------------------------

failed = []


def record(name, ok, observed):
    result = {'name': name, 'status': 'PASS' if ok else 'FAIL', 'script': Path(sys.argv[0]).name,
              'observed': observed}
    results = json.loads(RESULTS.read_text()) if RESULTS.exists() else []
    names = [r['name'] for r in results]
    if name in names:
        results[names.index(name)] = result
    else:
        results.append(result)
    RESULTS.write_text(json.dumps(results, indent=2))
    if not ok:
        failed.append(name)
    print(json.dumps(result), flush=True)


# ---- machine state ----------------------------------------------------------------------------

def run_values():
    with winreg.OpenKey(winreg.HKEY_CURRENT_USER, r'Software\Microsoft\Windows\CurrentVersion\Run') as key:
        return [winreg.EnumValue(key, i) for i in range(winreg.QueryInfoKey(key)[1])]


def repo_status(name):
    return ps('git -C ' + quoted(REPOS[name]) + ' status --porcelain')


def pending_deletions():
    try:
        with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE,
                            r'SYSTEM\CurrentControlSet\Control\Session Manager') as key:
            return [x for x in winreg.QueryValueEx(key, 'PendingFileRenameOperations')[0]
                    if str(ROOT).lower() in x.lower()]
    except FileNotFoundError:
        return []


def _baseline(exe):
    return {'ini': sha_or_none(INI), 'run': run_values(), 'exe': sha_or_none(exe),
            'repos': {name: repo_status(name) for name in REPOS}}


def _restoration(exe, was_running, before):
    state = {'installed_exe': exe and str(exe), 'was_running': was_running}
    unchanged = []
    try:
        stop_all()
        after = _baseline(exe)
        for key, label in [('ini', 'ini_hash'), ('run', 'Run'), ('exe', 'installed_exe_hash'),
                           ('repos', 'repo_status')]:
            state[label + '_unchanged'] = after[key] == before[key]
            unchanged.append(after[key] == before[key])
        state['test_paths_scheduled_for_reboot_deletion'] = pending_deletions()
    finally:
        restarted = None
        if was_running:
            try:
                restarted = start_installed()
            except SystemExit as error:
                state['restart_error'] = str(error)
    state.update(restarted=restarted, processes=processes())
    record('machine restoration', all(unchanged) and (restarted is not None or not was_running), state)


def run(body):
    """Stop the installed copy, take this run's baseline, run body, check and restart, exit."""
    try:
        exe = installed_exe()
    except SystemExit:
        exe = None  # nothing is installed
    was_running = exe is not None and any(
        p['Path'] and os.path.normcase(p['Path']) == os.path.normcase(str(exe)) for p in processes())
    before = None
    try:
        stop_all()
        before = _baseline(exe)
        body()
    finally:
        if before:
            _restoration(exe, was_running, before)
        elif was_running:
            start_installed()
    sys.exit(1 if failed else 0)


# ---- checks shared by several scripts ---------------------------------------------------------

def uia_names(hwnd):
    """Task dialogs draw their own text, so GetWindowText does not see it; UI Automation does."""
    code = ('Add-Type -AssemblyName UIAutomationClient; Add-Type -AssemblyName UIAutomationTypes; '
            '$e=[System.Windows.Automation.AutomationElement]::FromHandle([IntPtr]' + str(hwnd) + '); '
            '@($e.FindAll([System.Windows.Automation.TreeScope]::Subtree,'
            '[System.Windows.Automation.Condition]::TrueCondition) | ForEach-Object { $_.Current.Name }) '
            '| ConvertTo-Json -Compress')
    data = ps(code)
    if not data:
        return []
    names = json.loads(data)
    return names if isinstance(names, list) else [names]


def dialogs_of(pid, main):
    return [h for h, _, c, v in windows(pid) if v and h != main and c == '#32770']


def update_answered(names):
    """The check has ended: an offer, or nothing newer. Which one depends on the live VERSION."""
    offered = any('Update available' in n for n in names) and 'Yes' in names and 'No' in names
    return offered or any('No updates available' in n for n in names)


def check_locked_and_readonly(suffix=''):
    for kind in ['locked', 'readonly']:
        target = scratch(kind + suffix)
        with target.open('ab') as f:
            f.write(b'preserve-me')
        before = sha(target)
        handle = None
        if kind == 'locked':
            handle = k.CreateFileW(str(target), 0x80000000, 1, None, 3, 0, None)
            if handle == INVALID_HANDLE_VALUE:
                raise C.WinError(C.get_last_error())
        elif not k.SetFileAttributesW(str(target), 1):
            raise C.WinError(C.get_last_error())
        try:
            cache = cache_copy(kind + suffix.replace(' ', '-'))
            code, dialogs = finish_update(start(cache, update_args(target.parent)))
            unchanged = sha(target) == before
            replaced = sha(target) == sha(BIN)
            if kind == 'locked':
                ok = unchanged and any('left unchanged' in x for x in dialogs)
            else:
                ok = replaced and not dialogs
            # the updater starts the target again either way; wait so stop_all() does not miss it
            running = wait_app(target)
            record(kind + ' target', ok, {'exit': code, 'original_unchanged': unchanged,
                                          'new_build_installed': replaced, 'dialogs': dialogs,
                                          'target_running': running,
                                          'old_exists': Path(str(target) + '.old').exists()})
        finally:
            if handle is not None:
                k.CloseHandle(handle)
            k.SetFileAttributesW(str(target), 128)
        stop_all()


def start_normal_copy():
    """out/normal start with a stale .old beside it; returns (exe, process or None)."""
    stop_all()
    target = scratch('normal start')
    Path(str(target) + '.old').write_bytes(b'stale backup')
    start(target)
    return target, wait_app(target)


def check_about(pid, main):
    u.PostMessageW(main, 0x111, 163, 0)
    time.sleep(1)
    names = []
    for h, title, _, visible in windows(pid):
        if visible and title == 'About':
            names = uia_names(h)
            close_dialog(h)
    text = '\n'.join(names)
    version = source_version()
    expected = ['Mem Reduct++', version, 'unofficial Windows 11 fork', 'https://github.com/Hantu-Raya/memreduct']
    record('About fork label/version/link', all(x in text for x in expected),
           {'source_version': version, 'uia_names': names})
    time.sleep(.5)


def check_normal_start_about_update_tray():
    target, process = start_normal_copy()
    old = Path(str(target) + '.old')
    record('normal start removes stale backup', process is not None and not old.exists(),
           {'process': process, 'backup_exists': old.exists()})
    stop_all()
    start(target, '/u')
    process = wait_app(target)
    record('/u without /D starts normally', process is not None, {'process': process})
    if process is None:
        raise RuntimeError('the test copy did not start')
    main = main_window(process['Id'])
    check_about(process['Id'], main)
    # update_probe.py asks for updates and watches for 10 s; the offer must still be there then.
    probe = subprocess.run([sys.executable, str(LIVE / 'update_probe.py')], capture_output=True, text=True,
                           errors='replace', timeout=25)
    (ROOT / 'update-probe.log').write_text(probe.stdout + probe.stderr)
    dialogs = []
    for h in dialogs_of(process['Id'], main):
        dialogs.append(uia_names(h))
        close_dialog(h)
    lng = (target.parent / 'memreduct.lng').exists()
    record('manual update dialog remains open',
           probe.returncode == 0 and any(update_answered(n) for n in dialogs) and not lng,
           {'probe': probe.stdout, 'uia_names': dialogs, 'lng_downloaded': lng})
    time.sleep(.5)
    opened = subprocess.run([sys.executable, str(LIVE / 'tray_menu_probe.py')], capture_output=True, text=True)
    selected = subprocess.run([sys.executable, str(LIVE / 'tray_menu_select.py'), '164'], capture_output=True,
                              text=True)
    record('tray Show/Hide native menu', opened.returncode == 0 and selected.returncode == 0,
           {'open': opened.stdout, 'select': selected.stdout})
