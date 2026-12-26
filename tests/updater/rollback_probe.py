from pathlib import Path
exec(Path(__file__).resolve().with_name('remaining.py').read_text().split('try:\n    stop_all()')[0])
results=json.loads((ROOT/'results.json').read_text());results=[r for r in results if r['name']!='machine restoration']
class SI(C.Structure):
    _fields_=[('cb',W.DWORD),('reserved',W.LPWSTR),('desktop',W.LPWSTR),('title',W.LPWSTR),('x',W.DWORD),('y',W.DWORD),('cx',W.DWORD),('cy',W.DWORD),('charsx',W.DWORD),('charsy',W.DWORD),('fill',W.DWORD),('flags',W.DWORD),('show',W.WORD),('reserved2size',W.WORD),('reserved2',C.c_void_p),('stdin',W.HANDLE),('stdout',W.HANDLE),('stderr',W.HANDLE)]
class PI(C.Structure):_fields_=[('process',W.HANDLE),('thread',W.HANDLE),('pid',W.DWORD),('tid',W.DWORD)]
k.CreateProcessW.argtypes=[W.LPCWSTR,W.LPWSTR,C.c_void_p,C.c_void_p,W.BOOL,W.DWORD,C.c_void_p,W.LPCWSTR,C.POINTER(SI),C.POINTER(PI)];k.CreateProcessW.restype=W.BOOL
k.ResumeThread.argtypes=[W.HANDLE];k.ResumeThread.restype=W.DWORD
k.WaitForSingleObject.argtypes=[W.HANDLE,W.DWORD];k.WaitForSingleObject.restype=W.DWORD
k.TerminateProcess.argtypes=[W.HANDLE,W.UINT]
k.GetExitCodeProcess.argtypes=[W.HANDLE,C.POINTER(W.DWORD)]
handle=None;pi=PI();started=False
try:
    stop_all();d=ROOT/'rollback target';d.mkdir(exist_ok=True);target=d/'memreduct.exe';shutil.copy2(BIN,target)
    with target.open('ab') as f:f.write(b'rollback-original-sentinel')
    before=sha(target);cache=ROOT/'update-rollback.exe';shutil.copy2(BIN,cache)
    command=C.create_unicode_buffer('"'+str(cache)+'" /u /S /D='+str(d).replace('/','\\'))
    si=SI();si.cb=C.sizeof(si)
    if not k.CreateProcessW(str(cache),command,None,None,False,4,None,str(ROOT),C.byref(si),C.byref(pi)):raise C.WinError(C.get_last_error())
    started=True
    handle=k.CreateFileW(str(cache),0x80000000,4,None,3,0,None)
    if handle==C.c_void_p(-1).value:
        handle=None;raise RuntimeError('Source lock prerequisite failed: '+str(C.get_last_error()))
    k.ResumeThread(pi.thread)
    dialogs=[];end=time.time()+15
    while k.WaitForSingleObject(pi.process,0)!=0 and time.time()<end:
        for h,t,c,v in windows(pi.pid):
            if v and c=='#32770':
                text=children(h)
                if text not in dialogs:dialogs.append(text)
                close_dialog(h)
        time.sleep(.15)
    exited=k.WaitForSingleObject(pi.process,0)==0
    if not exited:k.TerminateProcess(pi.process,1)
    status=W.DWORD();k.GetExitCodeProcess(pi.process,C.byref(status))
    old_running=wait_app(target)
    record('copy failure rolls back original',exited and sha(target)==before and not Path(str(target)+'.old').exists() and old_running is not None and any('previous version was restored' in x for x in dialogs),{'exit':status.value,'original_hash_restored':sha(target)==before,'backup_exists':Path(str(target)+'.old').exists(),'restarted':old_running,'dialogs':dialogs,'failure_injection':'CreateProcess CREATE_SUSPENDED, lock source without FILE_SHARE_READ, ResumeThread'})
finally:
    if handle is not None:k.CloseHandle(handle)
    if started:
        if k.WaitForSingleObject(pi.process,0)!=0:k.TerminateProcess(pi.process,1)
        k.CloseHandle(pi.thread);k.CloseHandle(pi.process)
    stop_all();changed=INI.read_bytes()!=ini_before
    if changed:INI.write_bytes(ini_before)
    ps("Start-Process 'C:\\Program Files\\Mem Reduct\\memreduct.exe'");restored=wait_app(PF)
    state={'ini_was_changed_this_run':changed,'ini_hash_unchanged':INI.read_bytes()==ini_before,'Run_unchanged':runvalues()==run_before,'Program_Files_hash_unchanged':sha(PF)==pf_hash,'processes':procs(),'repo_status_unchanged':all(repo_status(r)==repo_before[r] for r in repo_before)}
    record('machine restoration',all([state['ini_hash_unchanged'],state['Run_unchanged'],state['Program_Files_hash_unchanged'],state['repo_status_unchanged'],restored is not None]),state)
