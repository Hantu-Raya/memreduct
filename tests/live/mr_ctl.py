"""Find the Mem Reduct main window by PID and post a WM_COMMAND to it (show window, clean, ...)."""
import ctypes as C, ctypes.wintypes as W, sys, subprocess

u32 = C.WinDLL("user32", use_last_error=True)
WNDENUMPROC = C.WINFUNCTYPE(W.BOOL, W.HWND, W.LPARAM)

def main_window(pid):
    found = []
    def cb(hwnd, _):
        p = W.DWORD(); u32.GetWindowThreadProcessId(hwnd, C.byref(p))
        if p.value == pid:
            buf = C.create_unicode_buffer(256); u32.GetWindowTextW(hwnd, buf, 256)
            cls = C.create_unicode_buffer(256); u32.GetClassNameW(hwnd, cls, 256)
            if cls.value == "#32770" and buf.value.startswith("Mem Reduct"):
                found.append(hwnd)
        return True
    u32.EnumWindows(WNDENUMPROC(cb), 0)
    return found[0] if found else None

def pid_of():
    out = subprocess.run(["powershell", "-NoProfile", "-c", "(Get-Process memreduct).Id"], capture_output=True, text=True).stdout.split()
    return int(out[0])

if __name__ == "__main__":
    cmd = int(sys.argv[1])
    hwnd = main_window(pid_of())
    print("hwnd", hwnd)
    if hwnd and cmd:
        u32.PostMessageW(hwnd, 0x0111, cmd, 0)
