"""Post 'Clean memory' (IDC_CLEAN=103) to Mem Reduct and measure UI-thread responsiveness.

Pings the window with SendMessageTimeout(WM_NULL) every 20 ms and reports the worst
round-trip, plus how long the Clean button stayed disabled (fork worker thread)."""
import ctypes as C, ctypes.wintypes as W, sys, time
from mr_ctl import main_window, pid_of

u32 = C.WinDLL("user32", use_last_error=True)
SMTO_ABORTIFHUNG = 0x2
DURATION = float(sys.argv[1]) if len(sys.argv) > 1 else 25

def ping(hwnd):
    res = C.c_size_t()
    t = time.perf_counter()
    ok = u32.SendMessageTimeoutW(hwnd, 0, 0, 0, 0, 30000, C.byref(res))
    return (time.perf_counter() - t) * 1000, bool(ok)

hwnd = main_window(pid_of())
button = u32.GetDlgItem(hwnd, 103)
print("hwnd", hwnd, "button", button)
u32.PostMessageW(hwnd, 0x0111, 103, 0)
t0 = time.perf_counter()
worst, samples, disabled_since, disabled_total = 0.0, 0, None, 0.0
while time.perf_counter() - t0 < DURATION:
    ms, ok = ping(hwnd)
    worst = max(worst, ms); samples += 1
    enabled = bool(u32.IsWindowEnabled(button))
    now = time.perf_counter()
    if not enabled and disabled_since is None: disabled_since = now
    if enabled and disabled_since is not None: disabled_total += now - disabled_since; disabled_since = None
    time.sleep(0.02)
print(f"samples={samples} worst_ui_roundtrip_ms={worst:.0f} clean_button_disabled_s={disabled_total:.1f}")
