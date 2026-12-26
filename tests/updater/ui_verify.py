from pathlib import Path
exec(Path(__file__).resolve().with_name('remaining.py').read_text().split('try:\n    stop_all()')[0])
# Existing results include the text-only About observation; replace it with native UIA evidence.
results=json.loads((ROOT/'results.json').read_text());results=[r for r in results if r['name'] not in ['About fork label/version/link','machine restoration']]
def names(hwnd):
    code='Add-Type -AssemblyName UIAutomationClient; Add-Type -AssemblyName UIAutomationTypes; $e=[System.Windows.Automation.AutomationElement]::FromHandle([IntPtr]'+str(hwnd)+'); @($e.FindAll([System.Windows.Automation.TreeScope]::Subtree,[System.Windows.Automation.Condition]::TrueCondition) | ForEach-Object { $_.Current.Name }) | ConvertTo-Json -Compress'
    return json.loads(ps(code))
try:
    stop_all();target=ROOT/'normal start/memreduct.exe';start(target);p=wait_app(target);h=main_window(p['Id'])
    u.PostMessageW(h,0x111,163,0);time.sleep(1)
    about=[]
    for dh,title,cl,vis in windows(p['Id']):
        if vis and title=='About':about=names(dh);close_dialog(dh)
    text='\n'.join(about)
    record('About fork label/version/link',all(x in text for x in ['Mem Reduct++','3.5.3.1','unofficial Windows 11 fork','https://github.com/Hantu-Raya/memreduct']),{'uia_names':about})
    time.sleep(.4);u.PostMessageW(h,0x111,162,0);time.sleep(3)
    before=[];dhandle=None
    for dh,title,cl,vis in windows(p['Id']):
        if vis and dh!=h and cl=='#32770':before=names(dh);dhandle=dh
    time.sleep(7);after=names(dhandle) if dhandle and u.IsWindow(dhandle) else []
    text='\n'.join(after)
    record('available-update dialog ten-second persistence',bool(before) and before==after and 'Update available' in text and 'Yes' in text and 'No' in text,{'uia_names':after})
    if dhandle:close_dialog(dhandle)
finally:
    stop_all();changed=INI.read_bytes()!=ini_before
    if changed:INI.write_bytes(ini_before)
    ps("Start-Process 'C:\\Program Files\\Mem Reduct\\memreduct.exe'");restored=wait_app(PF)
    pending=[]
    try:
        with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE,r'SYSTEM\CurrentControlSet\Control\Session Manager') as key:
            pending=[x for x in winreg.QueryValueEx(key,'PendingFileRenameOperations')[0] if str(ROOT).lower() in x.lower()]
    except FileNotFoundError:pass
    state={'ini_was_changed_this_run':changed,'ini_hash_unchanged':INI.read_bytes()==ini_before,'Run_unchanged':runvalues()==run_before,'Program_Files_hash_unchanged':sha(PF)==pf_hash,'processes':procs(),'repo_status_unchanged':all(repo_status(r)==repo_before[r] for r in repo_before),'test_paths_scheduled_for_reboot_deletion':pending}
    record('machine restoration',all([state['ini_hash_unchanged'],state['Run_unchanged'],state['Program_Files_hash_unchanged'],state['repo_status_unchanged'],restored is not None]),state)
    (ROOT/'results.json').write_text(json.dumps(results,indent=2))
