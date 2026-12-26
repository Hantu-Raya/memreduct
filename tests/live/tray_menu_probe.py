"""Open Mem Reduct's tray context menu exactly as Explorer does (RM_TRAYICON + WM_CONTEXTMENU).

The menu is modal (TrackPopupMenuEx), so this only posts; select the item afterwards
(e.g. via accessibility) and measure with clean_probe.snap().
"""
import ctypes as C
from mr_ctl import main_window, pid_of

u32 = C.WinDLL("user32", use_last_error=True)
WM_APP, WM_CONTEXTMENU = 0x8000, 0x007B
RM_TRAYICON = WM_APP + 11

if __name__ == "__main__":
    hwnd = main_window(pid_of())
    print("hwnd", hwnd)
    u32.PostMessageW(hwnd, RM_TRAYICON, 0, WM_CONTEXTMENU)
