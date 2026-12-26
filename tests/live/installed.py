"""Find, stop and restart the installed copy of Mem Reduct / Mem Reduct++, wherever it is installed.

usage: python installed.py path|version|list|stop|start

All copies share one mutex, so a test copy can only run while the installed one is stopped.
"""
import ctypes as C, ctypes.wintypes as W, os, re, shutil, subprocess, sys, time, winreg
from pathlib import Path

from mr_ctl import main_window

REPO = Path(__file__).resolve().parents[2]
INI = Path(os.environ["APPDATA"]) / "Henry++" / "Mem Reduct" / "memreduct.ini"
STATE = REPO / "tests" / "live" / "out" / "installed.txt"  # the copy stop_all() stopped

IMAGE_NAME = re.compile(r"memreduct(-plusplus-.*)?\.exe", re.IGNORECASE)
WM_COMMAND, IDM_TRAY_EXIT = 0x0111, 171
TH32CS_SNAPPROCESS, PROCESS_TERMINATE, PROCESS_QUERY_LIMITED_INFORMATION = 0x2, 0x1, 0x1000
STILL_ACTIVE = 259


class PROCESSENTRY32W(C.Structure):
    _fields_ = [("dwSize", W.DWORD), ("cntUsage", W.DWORD), ("th32ProcessID", W.DWORD),
                ("th32DefaultHeapID", C.c_size_t), ("th32ModuleID", W.DWORD), ("cntThreads", W.DWORD),
                ("th32ParentProcessID", W.DWORD), ("pcPriClassBase", W.LONG), ("dwFlags", W.DWORD),
                ("szExeFile", W.WCHAR * 260)]


k32 = C.WinDLL("kernel32", use_last_error=True)
k32.CreateToolhelp32Snapshot.restype = W.HANDLE
k32.CreateToolhelp32Snapshot.argtypes = [W.DWORD, W.DWORD]
k32.Process32FirstW.argtypes = k32.Process32NextW.argtypes = [W.HANDLE, C.POINTER(PROCESSENTRY32W)]
k32.OpenProcess.restype = W.HANDLE
k32.OpenProcess.argtypes = [W.DWORD, W.BOOL, W.DWORD]
k32.QueryFullProcessImageNameW.argtypes = [W.HANDLE, W.DWORD, W.LPWSTR, C.POINTER(W.DWORD)]
k32.GetExitCodeProcess.argtypes = [W.HANDLE, C.POINTER(W.DWORD)]
k32.TerminateProcess.argtypes = [W.HANDLE, W.UINT]
k32.CloseHandle.argtypes = [W.HANDLE]
u32 = C.WinDLL("user32", use_last_error=True)
u32.PostMessageW.argtypes = [W.HWND, W.UINT, W.WPARAM, W.LPARAM]


def source_version():
    """APP_VERSION from src/app.h, e.g. "3.5.3.3"."""
    header = REPO / "src" / "app.h"
    match = re.search(r'^#define\s+APP_VERSION\s+L"([^"]+)"', header.read_text(encoding="utf-8-sig"), re.MULTILINE)
    if not match:
        raise SystemExit(f"no APP_VERSION in {header}")
    return match[1]


def processes():
    """[{'Id': pid, 'Path': exe}] for every running memreduct.exe or memreduct-plusplus-*.exe."""
    snapshot = k32.CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0)
    if snapshot == W.HANDLE(-1).value:
        raise C.WinError(C.get_last_error())
    found = []
    try:
        entry = PROCESSENTRY32W(dwSize=C.sizeof(PROCESSENTRY32W))
        more = k32.Process32FirstW(snapshot, C.byref(entry))
        while more:
            if IMAGE_NAME.fullmatch(entry.szExeFile):
                path = _image_path(entry.th32ProcessID)
                if path is not None:
                    found.append({"Id": entry.th32ProcessID, "Path": path})
            more = k32.Process32NextW(snapshot, C.byref(entry))
    finally:
        k32.CloseHandle(snapshot)
    return found


def _image_path(pid):
    """The process's exe, "" if it may not be queried, None if it has already exited."""
    handle = k32.OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, False, pid)
    if not handle:
        return ""
    try:
        code = W.DWORD()
        if k32.GetExitCodeProcess(handle, C.byref(code)) and code.value != STILL_ACTIVE:
            return None
        buf, size = C.create_unicode_buffer(32768), W.DWORD(32768)
        return buf.value if k32.QueryFullProcessImageNameW(handle, 0, buf, C.byref(size)) else ""
    finally:
        k32.CloseHandle(handle)


def _in_repo(path):
    return os.path.normcase(os.path.realpath(path)).startswith(os.path.normcase(os.path.realpath(REPO)) + os.sep)


def _same_file(a, b):
    try:
        return os.path.samefile(a, b)
    except OSError:
        return os.path.normcase(os.path.abspath(a)) == os.path.normcase(os.path.abspath(b))


def _autorun_exe():
    """The exe named by the HKCU Run value "Mem Reduct", or None."""
    try:
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, r"Software\Microsoft\Windows\CurrentVersion\Run") as key:
            value = os.path.expandvars(winreg.QueryValueEx(key, "Mem Reduct")[0])
    except OSError:
        return None
    match = re.match(r'\s*"([^"]+)"', value) or re.match(r"\s*(.+?\.exe)(?=\s|$)", value, re.IGNORECASE)
    return Path(match[1]) if match else None


def installed_exe():
    """The installed copy: running outside the repo, else the autorun entry, else Program Files."""
    for process in processes():
        if process["Path"] and not _in_repo(process["Path"]):
            return Path(process["Path"])
    exe = _autorun_exe()
    if exe and exe.is_file() and not _in_repo(exe):
        return exe
    exe = Path(r"C:\Program Files\Mem Reduct\memreduct.exe")
    if exe.is_file():
        return exe
    raise SystemExit('no installed Mem Reduct found: none running outside the repo, no usable HKCU Run value '
                     f'"Mem Reduct", and no {exe}. Start your installed copy and try again.')


def _wait_gone(ids, seconds):
    deadline = time.monotonic() + seconds
    while True:
        left = [p for p in processes() if p["Id"] in ids]
        if not left or time.monotonic() >= deadline:
            return left
        time.sleep(0.1)


def stop_all():
    """Stop every copy, remembering the installed one (if it is running) for start_installed()."""
    running = processes()
    for process in running:
        if process["Path"] and not _in_repo(process["Path"]):
            STATE.parent.mkdir(parents=True, exist_ok=True)
            STATE.write_text(process["Path"], encoding="utf-8")
            break
    for process in running:
        hwnd = main_window(process["Id"])
        if hwnd:
            u32.PostMessageW(hwnd, WM_COMMAND, IDM_TRAY_EXIT, 0)
    ids = {p["Id"] for p in running}
    for process in _wait_gone(ids, 5):
        handle = k32.OpenProcess(PROCESS_TERMINATE, False, process["Id"])
        if handle:
            k32.TerminateProcess(handle, 0)
            k32.CloseHandle(handle)
    left = _wait_gone(ids, 5)
    if left:
        raise SystemExit("could not stop (run from an elevated shell):"
                         + "".join(f"\n  pid {p['Id']} {p['Path']}" for p in left))


def launch(exe):
    """Start one copy with -minimized (unless it already runs), wait for its main window, return its process."""
    exe = os.path.abspath(exe)

    def running():
        return [p for p in processes() if p["Path"] and _same_file(p["Path"], exe)]

    if not running():
        # not through the shell, which may hold a downloaded exe at a warning prompt; DEVNULL so the
        # app does not keep the caller's output pipe open
        try:
            subprocess.Popen([exe, "-minimized"], cwd=os.path.dirname(exe), stdin=subprocess.DEVNULL,
                             stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        except OSError as error:
            raise SystemExit(f"could not start {exe}: {error}")
    deadline = time.monotonic() + 8
    while time.monotonic() < deadline:
        for process in running():
            if main_window(process["Id"]):
                return process
        time.sleep(0.2)
    raise SystemExit(f"{exe} did not show its main window within 8 s")


def start_installed():
    """Start the copy stop_all() remembered; None, and nothing started, if it remembered none."""
    if not STATE.is_file():
        return None
    exe = STATE.read_text(encoding="utf-8-sig").strip()
    if not os.path.isfile(exe):
        raise SystemExit(f"the stopped copy {exe} no longer exists; start the app yourself and delete {STATE}")
    process = launch(exe)
    STATE.unlink()
    return process


def portable_ini(folder):
    """Give folder its own memreduct.ini, so an exe in it runs in portable mode."""
    folder = Path(folder)
    folder.mkdir(parents=True, exist_ok=True)
    target = folder / "memreduct.ini"
    if INI.is_file():
        shutil.copyfile(INI, target)
    else:
        target.write_bytes(b"")


def main(args):
    if len(args) != 1 or args[0] not in ("path", "version", "list", "stop", "start"):
        print("usage: python installed.py path|version|list|stop|start", file=sys.stderr)
        return 2
    sys.stdout.reconfigure(encoding="utf-8")
    if args[0] == "path":
        print(installed_exe())
    elif args[0] == "version":
        print(source_version())
    elif args[0] == "list":
        for process in processes():
            print(f"{process['Id']}\t{process['Path']}")
    elif args[0] == "stop":
        stop_all()
    else:
        process = start_installed()
        print(f"started pid {process['Id']} {process['Path']}" if process else "nothing to start")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
