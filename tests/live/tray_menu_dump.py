"""Open Mem Reduct's tray menu, print the limit/interval submenus (text + checked), then close it."""
import ctypes as C, ctypes.wintypes as W, time
from mr_ctl import main_window, pid_of
from tray_menu_select import menus, key, u32, MN_GETHMENU

u32.GetSubMenu.restype = C.c_void_p
u32.GetSubMenu.argtypes = [C.c_void_p, C.c_int]
u32.GetMenuStringW.argtypes = [C.c_void_p, W.UINT, W.LPWSTR, C.c_int, W.UINT]
MF_BYPOSITION, MF_CHECKED, VK_ESCAPE = 0x400, 0x8, 0x1B
WM_APP, WM_CONTEXTMENU = 0x8000, 0x007B


def items(hm):
    out = []
    for i in range(u32.GetMenuItemCount(hm)):
        buf = C.create_unicode_buffer(128)
        u32.GetMenuStringW(hm, i, buf, 128, MF_BYPOSITION)
        if buf.value:
            out.append(("[x] " if u32.GetMenuState(hm, i, MF_BYPOSITION) & MF_CHECKED else "[ ] ") + buf.value)
    return out


if __name__ == "__main__":
    pid = pid_of()
    u32.PostMessageW(main_window(pid), WM_APP + 11, 0, WM_CONTEXTMENU)
    for _ in range(20):
        w = menus(pid)
        if w: break
        time.sleep(0.25)
    hm = u32.SendMessageW(w[0], MN_GETHMENU, 0, 0)
    for pos in range(u32.GetMenuItemCount(hm)):
        sub = u32.GetSubMenu(hm, pos)
        if sub:
            buf = C.create_unicode_buffer(128); u32.GetMenuStringW(hm, pos, buf, 128, MF_BYPOSITION)
            print(buf.value, "->", " | ".join(items(sub)))
    key(w[0], VK_ESCAPE)
