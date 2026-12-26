"""Select an item by command id in Mem Reduct's open popup menu (#32768) using keyboard messages.

usage: python tray_menu_select.py <command_id>
Exits 2 if no popup menu is open, 3 if the id is not in the top-level popup.
"""
import ctypes as C, ctypes.wintypes as W, sys, time
from mr_ctl import pid_of

u32 = C.WinDLL("user32", use_last_error=True)
u32.SendMessageW.restype = C.c_ssize_t
u32.SendMessageW.argtypes = [W.HWND, W.UINT, W.WPARAM, W.LPARAM]
u32.GetMenuItemID.argtypes = [C.c_void_p, C.c_int]
u32.GetMenuItemCount.argtypes = [C.c_void_p]
u32.GetMenuState.argtypes = [C.c_void_p, W.UINT, W.UINT]
WNDENUMPROC = C.WINFUNCTYPE(W.BOOL, W.HWND, W.LPARAM)
MN_GETHMENU, WM_KEYDOWN, WM_KEYUP, VK_DOWN, VK_RETURN = 0x01E1, 0x100, 0x101, 0x28, 0x0D
MF_BYPOSITION, MF_HILITE, MF_SEPARATOR = 0x400, 0x80, 0x800


def menus(pid):
    found = []
    def cb(hwnd, _):
        p = W.DWORD(); u32.GetWindowThreadProcessId(hwnd, C.byref(p))
        cls = C.create_unicode_buffer(64); u32.GetClassNameW(hwnd, cls, 64)
        if p.value == pid and cls.value == "#32768" and u32.IsWindowVisible(hwnd):
            found.append(hwnd)
        return True
    u32.EnumWindows(WNDENUMPROC(cb), 0)
    return found


def key(hwnd, vk):
    u32.PostMessageW(hwnd, WM_KEYDOWN, vk, 0); u32.PostMessageW(hwnd, WM_KEYUP, vk, 0xC0000001); time.sleep(0.15)


if __name__ == "__main__":
    target = int(sys.argv[1])
    wnds = []
    for _ in range(20):
        wnds = menus(pid_of())
        if wnds: break
        time.sleep(0.25)
    if not wnds:
        print("no popup menu open"); sys.exit(2)
    mw = wnds[0]
    hmenu = u32.SendMessageW(mw, MN_GETHMENU, 0, 0)
    ids = [u32.GetMenuItemID(hmenu, i) for i in range(u32.GetMenuItemCount(hmenu))]
    print("menu window", mw, "items", ids)
    if target not in ids:
        print("id not in menu"); sys.exit(3)
    for _ in range(len(ids) + 1):
        key(mw, VK_DOWN)
        hil = [i for i in range(len(ids)) if u32.GetMenuState(hmenu, i, MF_BYPOSITION) & MF_HILITE]
        if hil and ids[hil[0]] == target:
            print("highlighted", target); key(mw, VK_RETURN); print("selected"); sys.exit(0)
    print("could not highlight"); sys.exit(4)
