"""Force the updater's copy to fail and check that the original exe is put back and started."""
import ctypes as C, ctypes.wintypes as W, time
from pathlib import Path

from harness import (INVALID_HANDLE_VALUE, PI, ROOT, SI, cache_copy, children, close_dialog, k, record, run,
                     scratch, sha, update_args, wait_app, windows)


def body():
    target = scratch('rollback target')
    with target.open('ab') as f:
        f.write(b'rollback-original-sentinel')
    before = sha(target)
    cache = cache_copy('rollback')
    command = C.create_unicode_buffer('"' + str(cache) + '" ' + update_args(target.parent))
    si = SI()
    si.cb = C.sizeof(si)
    pi = PI()
    if not k.CreateProcessW(str(cache), command, None, None, False, 4, None, str(ROOT), C.byref(si),
                            C.byref(pi)):
        raise C.WinError(C.get_last_error())
    handle = None
    try:
        handle = k.CreateFileW(str(cache), 0x80000000, 4, None, 3, 0, None)
        if handle == INVALID_HANDLE_VALUE:
            handle = None
            raise RuntimeError('Source lock prerequisite failed: ' + str(C.get_last_error()))
        k.ResumeThread(pi.thread)
        dialogs = []
        end = time.time() + 15
        while k.WaitForSingleObject(pi.process, 0) != 0 and time.time() < end:
            for h, _, c, v in windows(pi.pid):
                if v and c == '#32770':
                    text = children(h)
                    if text not in dialogs:
                        dialogs.append(text)
                    close_dialog(h)
            time.sleep(.15)
        exited = k.WaitForSingleObject(pi.process, 0) == 0
        if not exited:
            k.TerminateProcess(pi.process, 1)
        status = W.DWORD()
        k.GetExitCodeProcess(pi.process, C.byref(status))
        old_running = wait_app(target)
        backup = Path(str(target) + '.old')
        record('copy failure rolls back original',
               exited and sha(target) == before and not backup.exists() and old_running is not None
               and any('previous version was restored' in x for x in dialogs),
               {'exit': status.value, 'original_hash_restored': sha(target) == before,
                'backup_exists': backup.exists(), 'restarted': old_running, 'dialogs': dialogs,
                'failure_injection': 'CreateProcess CREATE_SUSPENDED, lock source without FILE_SHARE_READ, '
                                     'ResumeThread'})
    finally:
        if handle is not None:
            k.CloseHandle(handle)
        if k.WaitForSingleObject(pi.process, 0) != 0:
            k.TerminateProcess(pi.process, 1)
        k.CloseHandle(pi.thread)
        k.CloseHandle(pi.process)


if __name__ == '__main__':
    run(body)
