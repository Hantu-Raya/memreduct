"""Find the Mem Reduct main window by PID and post a WM_COMMAND to it (show window, clean, ...)."""
import ctypes as C, ctypes.wintypes as W, sys

u32 = C.WinDLL("user32", use_last_error=True)
u32.GetPropW.restype = W.HANDLE
u32.GetPropW.argtypes = [W.HWND, W.LPCWSTR]
WNDENUMPROC = C.WINFUNCTYPE(W.BOOL, W.HWND, W.LPARAM)
# routine tags only the main window with a property named after the app (fork, original);
# the title would also match message boxes
WINDOW_TAGS = ("Mem Reduct++", "Mem Reduct")

def main_window(pid):
    found = []
    def cb(hwnd, _):
        p = W.DWORD(); u32.GetWindowThreadProcessId(hwnd, C.byref(p))
        if p.value == pid:
            cls = C.create_unicode_buffer(256); u32.GetClassNameW(hwnd, cls, 256)
            if cls.value == "#32770" and any(u32.GetPropW(hwnd, tag) for tag in WINDOW_TAGS):
                found.append(hwnd)
        return True
    u32.EnumWindows(WNDENUMPROC(cb), 0)
    return found[0] if found else None

def pid_of():
    from installed import processes  # here, not at the top: installed.py imports main_window from this module
    found = processes()
    if len(found) != 1:
        raise SystemExit(f"need exactly one running Mem Reduct, found {len(found)}"
                         + "".join(f"\n  pid {p['Id']} {p['Path']}" for p in found))
    return found[0]["Id"]

if __name__ == "__main__":
    cmd = int(sys.argv[1])
    hwnd = main_window(pid_of())
    print("hwnd", hwnd)
    if hwnd and cmd:
        u32.PostMessageW(hwnd, 0x0111, cmd, 0)
