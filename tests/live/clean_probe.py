"""Post a WM_COMMAND to Mem Reduct and report whether memory actually got cleaned.

usage: python clean_probe.py <cmd_id> [wait_s]
Measures standby + modified lists and total process working sets before/after.
"""
import ctypes as C, ctypes.wintypes as W, sys, time, subprocess
from mr_ctl import main_window, pid_of

u32 = C.WinDLL("user32", use_last_error=True)


class PERF(C.Structure):
    _fields_ = [("cb", W.DWORD), ("CommitTotal", C.c_size_t), ("CommitLimit", C.c_size_t),
                ("CommitPeak", C.c_size_t), ("PhysicalTotal", C.c_size_t), ("PhysicalAvailable", C.c_size_t),
                ("SystemCache", C.c_size_t), ("KernelTotal", C.c_size_t), ("KernelPaged", C.c_size_t),
                ("KernelNonpaged", C.c_size_t), ("PageSize", C.c_size_t), ("HandleCount", W.DWORD),
                ("ProcessCount", W.DWORD), ("ThreadCount", W.DWORD)]


def snap():
    out = subprocess.run(["powershell", "-NoProfile", "-c",
                          "$c=Get-Counter '\\Memory\\Standby Cache Normal Priority Bytes','\\Memory\\Standby Cache Reserve Bytes','\\Memory\\Standby Cache Core Bytes','\\Memory\\Modified Page List Bytes';"
                          "$s=($c.CounterSamples|select -first 3|measure CookedValue -sum).Sum;"
                          "$m=$c.CounterSamples[3].CookedValue;"
                          "$w=(Get-Process|measure WorkingSet64 -sum).Sum;"
                          "'{0} {1} {2}' -f [int64]$s,[int64]$m,[int64]$w"],
                         capture_output=True, text=True).stdout.split()
    return [int(x) // 1048576 for x in out]


if __name__ == "__main__":
    cmd = int(sys.argv[1])
    wait = float(sys.argv[2]) if len(sys.argv) > 2 else 8
    hwnd = main_window(pid_of())
    b = snap()
    print(f"before standby={b[0]}MB modified={b[1]}MB ws_total={b[2]}MB")
    u32.PostMessageW(hwnd, 0x0111, cmd, 0)
    time.sleep(wait)
    a = snap()
    print(f"after  standby={a[0]}MB modified={a[1]}MB ws_total={a[2]}MB")
    print(f"delta  standby={a[0]-b[0]} modified={a[1]-b[1]} ws_total={a[2]-b[2]}")
