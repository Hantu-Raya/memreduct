from pathlib import Path
# Reuse the already-tested process, hash and native-window helpers without running its test body.
exec(Path(__file__).resolve().with_name('regression.py').read_text().split('ini_before=INI.read_bytes()')[0])
u.GetDlgCtrlID.argtypes=[W.HWND]; u.GetDlgCtrlID.restype=C.c_int
u.SendMessageW.argtypes=[W.HWND,W.UINT,W.WPARAM,W.LPARAM];u.SendMessageW.restype=C.c_ssize_t
u.GetWindowThreadProcessId.argtypes=[W.HWND,C.POINTER(W.DWORD)]
u.EnumChildWindows.argtypes=[W.HWND,CB,W.LPARAM]
k.SetFileAttributesW.argtypes=[W.LPCWSTR,W.DWORD]; k.SetFileAttributesW.restype=W.BOOL
base=json.loads((ROOT/'baseline.json').read_text()); ini_before=(ROOT/'ini-before.ini').read_bytes(); run_before=[tuple(x) for x in base['run_values']];pf_hash=base['pf_hash'];repo_before=base['repo_status']
previous=json.loads((ROOT/'results.json').read_text());results=[r for r in previous if r['name']!='machine restoration']
def controls(h):
    out=[]
    def cb(ch,_):
        b=C.create_unicode_buffer(4096); cl=C.create_unicode_buffer(128)
        u.GetWindowTextW(ch,b,len(b)); u.GetClassNameW(ch,cl,len(cl))
        out.append({'h':ch,'id':u.GetDlgCtrlID(ch),'class':cl.value,'text':b.value});return True
    u.EnumChildWindows(h,CB(cb),0);return out
def close_dialog(h):
    # WM_CLOSE is native cancellation; never choose an affirmative remote update action.
    return u.PostMessageW(h,0x10,0,0)
def finish(p):
    seen=[];end=time.time()+15
    while p.poll() is None and time.time()<end:
        for h,t,c,v in windows(p.pid):
            if v and c=='#32770':
                cc=controls(h)
                if cc and cc not in seen:seen.append(cc)
                close_dialog(h)
        time.sleep(.2)
    if p.poll() is None:p.terminate();p.wait();raise RuntimeError('native dialog did not close '+str(seen))
    time.sleep(1);return p.returncode,seen
try:
    stop_all()
    for kind in ['locked','readonly']:
        d=ROOT/(kind+' remaining');d.mkdir(exist_ok=True);target=d/'memreduct.exe';shutil.copy2(BIN,target)
        with target.open('ab') as f:f.write(b'preserve-me')
        before=sha(target);handle=None
        if kind=='locked':
            handle=k.CreateFileW(str(target),0x80000000,1,None,3,0,None)
            if handle==C.c_void_p(-1).value:raise C.WinError(C.get_last_error())
        else:
            if not k.SetFileAttributesW(str(target),1):raise C.WinError(C.get_last_error())
        try:
            cache=ROOT/('update-'+kind+'-remaining.exe');shutil.copy2(BIN,cache)
            code,dialogs=finish(start(cache,'/u /S /D='+str(d).replace('/','\\')))
            text=str(dialogs); unchanged=sha(target)==before;installed=sha(target)==sha(BIN)
            ok=(unchanged and 'left unchanged' in text) if kind=='locked' else (installed and not dialogs)
            record(kind+' target',ok,{'exit':code,'original_unchanged':unchanged,'new_build_installed':installed,'dialogs':dialogs,'processes':procs(),'old_exists':Path(str(target)+'.old').exists()})
        finally:
            if handle is not None:k.CloseHandle(handle)
            k.SetFileAttributesW(str(target),128)
        stop_all()
    d=ROOT/'normal start';d.mkdir(exist_ok=True);target=d/'memreduct.exe';shutil.copy2(BIN,target)
    old=Path(str(target)+'.old');old.write_bytes(b'stale backup')
    start(target);normal=wait_app(target)
    record('normal start removes stale backup',normal is not None and not old.exists(),{'process':normal,'backup_exists':old.exists()})
    stop_all(); start(target,'/u');normal=wait_app(target)
    record('/u without /D starts normally',normal is not None,{'process':normal})
    h=main_window(normal['Id']);u.PostMessageW(h,0x111,163,0);time.sleep(1)
    about=[]
    for dh,title,cl,vis in windows(normal['Id']):
        if vis and title=='About':about.append(children(dh));close_dialog(dh)
    text='\n'.join(about)
    record('About fork label/version/link',all(s in text for s in ['Mem Reduct++','3.5.3.1','unofficial Windows 11 fork','https://github.com/Hantu-Raya/memreduct']),{'text':text})
    time.sleep(.5)
    probe=subprocess.run([sys.executable,str(LIVE/'update_probe.py')],capture_output=True,text=True,timeout=25)
    (ROOT/'update-probe.log').write_text(probe.stdout+probe.stderr)
    update_text=[]
    for dh,title,cl,vis in windows(normal['Id']):
        if vis and dh!=h and cl=='#32770':update_text.append(children(dh));close_dialog(dh)
    record('manual update dialog remains open',bool(update_text) and probe.returncode==0,{'probe':probe.stdout,'dialog_text':update_text})
    time.sleep(.5)
    opened=subprocess.run([sys.executable,str(LIVE/'tray_menu_probe.py')],capture_output=True,text=True)
    selected=subprocess.run([sys.executable,str(LIVE/'tray_menu_select.py'),'164'],capture_output=True,text=True)
    record('tray Show/Hide native menu',opened.returncode==0 and selected.returncode==0,{'open':opened.stdout,'select':selected.stdout})
finally:
    stop_all();changed=INI.read_bytes()!=ini_before
    if changed:INI.write_bytes(ini_before)
    ps("Start-Process 'C:\\Program Files\\Mem Reduct\\memreduct.exe'");restored=wait_app(PF)
    state={'ini_was_changed':changed,'ini_hash_unchanged':INI.read_bytes()==ini_before,'Run_unchanged':runvalues()==run_before,'Program_Files_hash_unchanged':sha(PF)==pf_hash,'processes':procs(),'repo_status_unchanged':all(repo_status(r)==repo_before[r] for r in repo_before)}
    record('machine restoration',all([state['ini_hash_unchanged'],state['Run_unchanged'],state['Program_Files_hash_unchanged'],state['repo_status_unchanged'],restored is not None]),state)
    (ROOT/'results.json').write_text(json.dumps(results,indent=2))
