"""Trigger Help -> Check for updates and log every top-level window of the app for 10 s."""
import ctypes as C, ctypes.wintypes as W, time
from mr_ctl import main_window, pid_of

u = C.windll.user32
P = C.WINFUNCTYPE(W.BOOL, W.HWND, W.LPARAM)


def snapshot(pid):
    out = []
    def cb(h, _):
        p = W.DWORD(); u.GetWindowThreadProcessId(h, C.byref(p))
        if p.value == pid:
            t = C.create_unicode_buffer(200); u.GetWindowTextW(h, t, 200)
            c = C.create_unicode_buffer(64); u.GetClassNameW(h, c, 64)
            vis = "V" if u.IsWindowVisible(h) else "h"
            out.append(f"{h}:{c.value}:{t.value!r}:{vis}")
        return True
    u.EnumWindows(P(cb), 0)
    return out


if __name__ == "__main__":
    pid = pid_of(); hwnd = main_window(pid)
    if not u.IsWindowVisible(hwnd):
        u.PostMessageW(hwnd, 0x0111, 164, 0); time.sleep(1)
    u.PostMessageW(hwnd, 0x0111, 162, 0)
    t0, last = time.time(), None
    while time.time() - t0 < 10:
        s = snapshot(pid)
        if s != last:
            print(f"{time.time()-t0:5.2f}s", s); last = s
        time.sleep(0.2)
