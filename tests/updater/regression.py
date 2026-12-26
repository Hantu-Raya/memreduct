import ctypes as C, ctypes.wintypes as W, hashlib, json, os, pathlib, shutil, subprocess, sys, time, winreg
# __file__ is this file, or the sibling script that execs its top part; both live in tests/updater.
HERE=pathlib.Path(__file__).resolve().parent; REPO=pathlib.Path(__file__).resolve().parents[2]; LIVE=REPO/'tests/live'
ROOT=HERE/'out'; ROOT.mkdir(exist_ok=True)
REPOS={'memreduct':REPO,'routine':REPO/'routine'}
BIN=REPO/'bin/64/memreduct.exe'; PF=pathlib.Path('C:/Program Files/Mem Reduct/memreduct.exe')
INI=pathlib.Path(os.environ['APPDATA'])/'Henry++/Mem Reduct/memreduct.ini'
sys.path.insert(0,str(LIVE))
from mr_ctl import main_window
u=C.WinDLL('user32',use_last_error=True); k=C.WinDLL('kernel32',use_last_error=True)
CB=C.WINFUNCTYPE(W.BOOL,W.HWND,W.LPARAM)
u.GetWindowTextW.argtypes=[W.HWND,W.LPWSTR,C.c_int]; u.GetClassNameW.argtypes=[W.HWND,W.LPWSTR,C.c_int]
u.PostMessageW.argtypes=[W.HWND,W.UINT,W.WPARAM,W.LPARAM]; u.GetDlgItem.argtypes=[W.HWND,C.c_int]; u.GetDlgItem.restype=W.HWND
k.CreateFileW.argtypes=[W.LPCWSTR,W.DWORD,W.DWORD,C.c_void_p,W.DWORD,W.DWORD,W.HANDLE]; k.CreateFileW.restype=W.HANDLE
k.CloseHandle.argtypes=[W.HANDLE]
k.SetFileAttributesW.argtypes=[W.LPCWSTR,W.DWORD]; k.SetFileAttributesW.restype=W.BOOL
results=[]
def ps(code):
    p=subprocess.run(['powershell','-NoProfile','-Command',code],capture_output=True,text=True)
    if p.returncode: raise RuntimeError(p.stderr)
    return p.stdout.strip()
def repo_status(name): return ps("git -C '"+str(REPOS[name])+"' status --porcelain")
def procs():
    data=ps('@(Get-Process memreduct -ErrorAction SilentlyContinue | Select-Object Id,Path) | ConvertTo-Json -Compress')
    if not data: return []
    x=json.loads(data); return x if isinstance(x,list) else [x]
def sha(p): return hashlib.sha256(pathlib.Path(p).read_bytes()).hexdigest()
def runvalues():
    with winreg.OpenKey(winreg.HKEY_CURRENT_USER,r'Software\Microsoft\Windows\CurrentVersion\Run') as key:
        vals=[]; i=0
        while True:
            try: vals.append(winreg.EnumValue(key,i)); i+=1
            except OSError: break
    return vals
def windows(pid):
    out=[]
    def cb(h,_):
        p=W.DWORD(); u.GetWindowThreadProcessId(h,C.byref(p))
        if p.value==pid:
            t=C.create_unicode_buffer(2048); c=C.create_unicode_buffer(128)
            u.GetWindowTextW(h,t,len(t)); u.GetClassNameW(h,c,len(c))
            out.append((h,t.value,c.value,bool(u.IsWindowVisible(h))))
        return True
    u.EnumWindows(CB(cb),0); return out
def children(h):
    out=[]
    def cb(ch,_):
        b=C.create_unicode_buffer(4096); u.GetWindowTextW(ch,b,len(b)); out.append(b.value); return True
    u.EnumChildWindows(h,CB(cb),0); return '\n'.join(out)
def stop_all():
    for p in procs():
        h=main_window(p['Id'])
        if h: u.PostMessageW(h,0x111,171,0)
    time.sleep(1)
    for p in procs(): ps('Stop-Process -Id '+str(p['Id'])+' -Force')
    time.sleep(.3)
def start(exe,args=''):
    return subprocess.Popen('"'+str(exe)+'"'+(' '+args if args else ''),cwd=str(pathlib.Path(exe).parent))
def wait_app(path,timeout=8):
    end=time.time()+timeout
    while time.time()<end:
        for p in procs():
            if p['Path'] and os.path.normcase(p['Path'])==os.path.normcase(str(path).replace('/','\\')) and main_window(p['Id']): return p
        time.sleep(.2)
    return None
def record(name,ok,observed):
    result={'name':name,'status':'PASS' if ok else 'FAIL','observed':observed}
    results.append(result); (ROOT/'results.json').write_text(json.dumps(results,indent=2)); print(json.dumps(result),flush=True)
def finish_update(p,timeout=25):
    dialogs=[]; end=time.time()+timeout
    while p.poll() is None and time.time()<end:
        for h,t,c,v in windows(p.pid):
            if v and c=='#32770':
                text=children(h)
                if text:
                    if text not in dialogs: dialogs.append(text)
                    # Native dialog OK; no affirmative update/download UI is clicked.
                    u.PostMessageW(h,0x10,0,0)
        time.sleep(.1)
    if p.poll() is None:
        p.terminate(); p.wait(); raise RuntimeError('updater timed out '+str(dialogs))
    time.sleep(1); return p.returncode,dialogs
ini_before=INI.read_bytes(); (ROOT/'ini-before.ini').write_bytes(ini_before)
run_before=runvalues(); pf_hash=sha(PF)
repo_before={r:repo_status(r) for r in REPOS}
(ROOT/'baseline.json').write_text(json.dumps({'ini_hash':sha(INI),'pf_hash':pf_hash,'processes':procs(),'run_values':run_before,'repo_status':repo_before},indent=2))
try:
    # Build from untouched source; the Program Files instance does not lock bin/64.
    build=subprocess.run(['powershell','-NoProfile','-c','cmd /c .\\build_portable.bat'],cwd=str(REPO),capture_output=True,text=True)
    (ROOT/'build.log').write_text(build.stdout+build.stderr)
    record('release x64 build',build.returncode==0,{'exit':build.returncode,'last_lines':(build.stdout+build.stderr).splitlines()[-5:]})
    if build.returncode: raise RuntimeError('build failed')
    resource=ps("(Get-Item '"+str(BIN)+"').VersionInfo | Select-Object FileVersion,ProductVersion,ProductName,FileDescription,Comments | ConvertTo-Json -Compress")
    rv=json.loads(resource); record('version resource',rv['FileVersion']=='3.5.3.1' and 'Mem Reduct++' in str(rv),rv)
    stop_all()
    for name,args,running in [('spaces','/u /S /D={dir}',True),('trailing slash','/u /S /D={dir}\\',True),('no target instance','/u /S /D={dir}',False)]:
        d=ROOT/name; d.mkdir(exist_ok=True); target=d/'memreduct.exe'; shutil.copy2(BIN,target)
        # Distinguish installed bytes from source without modifying PE semantics.
        with target.open('ab') as f: f.write(b'codex-installed-sentinel')
        old=None
        if running:
            start(target); old=wait_app(target)
            if not old: raise RuntimeError('target did not initialize')
        cache=ROOT/('update-'+name.replace(' ','-')+'.exe'); shutil.copy2(BIN,cache)
        t=time.time(); code,dialogs=finish_update(start(cache,args.format(dir=str(d).replace('/','\\'))))
        new=wait_app(target); current=procs()
        ok=code==0 and not dialogs and sha(target)==sha(BIN) and not pathlib.Path(str(target)+'.old').exists() and new is not None and len(current)==1 and (old is None or old['Id'] not in [x['Id'] for x in current])
        record(name,ok,{'exit':code,'seconds':round(time.time()-t,2),'old_pid':None if old is None else old['Id'],'new':new,'hash_equal':sha(target)==sha(BIN),'dialogs':dialogs})
        stop_all()
    d=ROOT/'different target'; d.mkdir(exist_ok=True); target=d/'memreduct.exe'; shutil.copy2(BIN,target)
    otherdir=ROOT/'other instance'; otherdir.mkdir(exist_ok=True); other=otherdir/'memreduct.exe'; shutil.copy2(BIN,other)
    start(other); op=wait_app(other)
    cache=ROOT/'update-different.exe'; shutil.copy2(BIN,cache)
    code,dialogs=finish_update(start(cache,'/u /S /D='+str(d).replace('/','\\')))
    current=procs(); record('different-directory instance survives',op is not None and op['Id'] in [x['Id'] for x in current] and sha(target)==sha(BIN) and not dialogs,{'before':op,'after':current,'exit':code,'dialogs':dialogs})
    stop_all()
    for kind in ['locked','readonly']:
        d=ROOT/kind; d.mkdir(exist_ok=True); target=d/'memreduct.exe'; shutil.copy2(BIN,target)
        with target.open('ab') as f:f.write(b'preserve-me')
        before=sha(target); handle=None
        if kind=='locked':
            handle=k.CreateFileW(str(target),0x80000000,1,None,3,0,None)
            if handle==C.c_void_p(-1).value:raise C.WinError(C.get_last_error())
        else:
            if not k.SetFileAttributesW(str(target),1):raise C.WinError(C.get_last_error())
        try:
            cache=ROOT/('update-'+kind+'.exe'); shutil.copy2(BIN,cache)
            code,dialogs=finish_update(start(cache,'/u /S /D='+str(d).replace('/','\\')))
            unchanged=sha(target)==before
            record(kind+' target',((unchanged and any('left unchanged' in x for x in dialogs)) if kind=='locked' else (sha(target)==sha(BIN) and not dialogs)),{'exit':code,'unchanged':unchanged,'dialogs':dialogs,'target_running':wait_app(target,2)})
        finally:
            if handle is not None:k.CloseHandle(handle)
            k.SetFileAttributesW(str(target),128)
        stop_all()
    d=ROOT/'normal start'; d.mkdir(exist_ok=True); target=d/'memreduct.exe'; shutil.copy2(BIN,target)
    old=pathlib.Path(str(target)+'.old'); old.write_bytes(b'stale backup')
    start(target); normal=wait_app(target)
    record('normal start removes stale backup',normal is not None and not old.exists(),{'process':normal,'backup_exists':old.exists()})
    stop_all()
    start(target,'/u'); normal=wait_app(target)
    record('/u without /D starts normally',normal is not None,{'process':normal})
    # About UI is queried from the real native dialog.
    h=main_window(normal['Id']); u.PostMessageW(h,0x111,163,0); time.sleep(1)
    about=[]
    for dh,title,cl,vis in windows(normal['Id']):
        if vis and title=='About':
            about.append(ps('Add-Type -AssemblyName UIAutomationClient; Add-Type -AssemblyName UIAutomationTypes; $e=[System.Windows.Automation.AutomationElement]::FromHandle([IntPtr]'+str(dh)+'); $e.FindAll([System.Windows.Automation.TreeScope]::Subtree,[System.Windows.Automation.Condition]::TrueCondition) | ForEach-Object { $_.Current.Name }')); u.PostMessageW(dh,0x10,0,0)
    text='\n'.join(about)
    record('About fork label/version/link',all(s in text for s in ['Mem Reduct++','3.5.3.1','unofficial Windows 11 fork','https://github.com/Hantu-Raya/memreduct']),{'text':text})
    # Existing updater probe, decline/close only; never install a remote asset.
    probe=subprocess.run([sys.executable,str(LIVE/'update_probe.py')],capture_output=True,text=True,timeout=25)
    (ROOT/'update-probe.log').write_text(probe.stdout+probe.stderr)
    update_text=[]; observed_windows=windows(normal['Id'])
    for dh,title,cl,vis in observed_windows:
        if vis and dh!=h and cl=='#32770':
            update_text.append(children(dh))
            u.PostMessageW(dh,0x10,0,0)
    record('manual update dialog remains open',bool(update_text) and probe.returncode==0,{'probe':probe.stdout,'dialog_text':update_text})
    # Exercise the existing tray menu probes without changing configuration.
    opened=subprocess.run([sys.executable,str(LIVE/'tray_menu_probe.py')],capture_output=True,text=True)
    selected=subprocess.run([sys.executable,str(LIVE/'tray_menu_select.py'),'164'],capture_output=True,text=True)
    record('tray Show/Hide native menu',opened.returncode==0 and selected.returncode==0,{'open':opened.stdout,'select':selected.stdout})
finally:
    stop_all()
    changed=INI.read_bytes()!=ini_before
    if changed:INI.write_bytes(ini_before)
    values=runvalues()
    if values!=run_before:
        # Restore only the altered Run values, preserving any unrelated additions.
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER,r'Software\Microsoft\Windows\CurrentVersion\Run',0,winreg.KEY_SET_VALUE) as key:
            for name,value,typ in run_before:
                if (name,value,typ) not in values:winreg.SetValueEx(key,name,0,typ,value)
            for name,value,typ in values:
                if name in ['Mem Reduct','Mem Reduct++'] and name not in [x[0] for x in run_before]:winreg.DeleteValue(key,name)
    ps("Start-Process 'C:\\Program Files\\Mem Reduct\\memreduct.exe'")
    restored=wait_app(PF)
    state={'ini_was_changed':changed,'ini_hash_unchanged':INI.read_bytes()==ini_before,'Run_unchanged':runvalues()==run_before,'Program_Files_hash_unchanged':sha(PF)==pf_hash,'processes':procs(),'repo_status_unchanged':all(repo_status(r)==repo_before[r] for r in repo_before)}
    record('machine restoration',all([state['ini_hash_unchanged'],state['Run_unchanged'],state['Program_Files_hash_unchanged'],state['repo_status_unchanged'],restored is not None]),state)
    (ROOT/'results.json').write_text(json.dumps(results,indent=2))
