"""Send the update dialog messages that make the task dialog re-read its page config.

usage: python poke.py <pid>
Prints which messages were sent and whether the process survived.
"""
import ctypes, sys, time
from ctypes import wintypes as w

u = ctypes.WinDLL("user32", use_last_error=True)
k = ctypes.WinDLL("kernel32", use_last_error=True)
pid = int(sys.argv[1])
hwnds = []

@ctypes.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)
def cb(h, _):
    p = w.DWORD()
    u.GetWindowThreadProcessId(h, ctypes.byref(p))
    cls = ctypes.create_unicode_buffer(64)
    u.GetClassNameW(h, cls, 64)
    if p.value == pid and cls.value == "#32770" and u.IsWindowVisible(h):
        hwnds.append(h)
    return True

u.EnumWindows(cb, 0)
u.SendMessageTimeoutW.argtypes = [w.HWND, w.UINT, w.WPARAM, w.LPARAM, w.UINT, w.UINT, ctypes.POINTER(ctypes.c_size_t)]
res = ctypes.c_size_t()
msgs = {"WM_SETTINGCHANGE": 0x1A, "WM_THEMECHANGED": 0x31A, "WM_SYSCOLORCHANGE": 0x15, "WM_DISPLAYCHANGE": 0x7E}
for h in hwnds:
    for name, m in msgs.items():
        u.SendMessageTimeoutW(h, m, 0, 0, 0, 3000, ctypes.byref(res))
    # DPI change: wparam = new dpi (x|y<<16), lparam = suggested RECT
    r = w.RECT()
    u.GetWindowRect(h, ctypes.byref(r))
    u.SendMessageTimeoutW(h, 0x2E0, 144 | (144 << 16), ctypes.addressof(r), 0, 3000, ctypes.byref(res))
    u.SendMessageTimeoutW(h, 0x2E0, 96 | (96 << 16), ctypes.addressof(r), 0, 3000, ctypes.byref(res))
time.sleep(2)
hp = k.OpenProcess(0x1000, False, pid)
code = w.DWORD()
k.GetExitCodeProcess(hp, ctypes.byref(code))
print(f"dialogs poked: {len(hwnds)}; process {'alive' if code.value == 259 else 'exited ' + hex(code.value)}")
