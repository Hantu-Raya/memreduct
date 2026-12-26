# Regression checks for audit fixes F6 (malformed /D=) and F4 (activate a running original build).
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$out = Join-Path $PSScriptRoot 'out'
New-Item -ItemType Directory -Force $out | Out-Null
$new = Join-Path $root 'bin\64\memreduct.exe'
$installed = 'C:\Program Files\Mem Reduct\memreduct.exe'
$legacy = Join-Path $root 'local\backup\program_files_MemReduct_3.5.2\memreduct.exe'
Add-Type -Namespace W -Name U -MemberDefinition '[DllImport("user32.dll")] public static extern bool IsWindowVisible(System.IntPtr h);'

# F6: "/D=" not last -> folder "C:\Program Files\Mem Reduct /u /S" does not exist -> nothing may change
$pid0 = (Get-Process memreduct).Id; $hash0 = (Get-FileHash $installed).Hash
$cache = Join-Path $out ("update-memreduct-{0}.exe" -f (Get-Random)); Copy-Item $new $cache
$p = Start-Process $cache -ArgumentList '/D=C:\Program Files\Mem Reduct /u /S' -PassThru
if (-not $p.WaitForExit(30000)) { throw 'F6 run hung' }
Start-Sleep 1
$f6 = ((Get-Process memreduct).Id -eq $pid0) -and ((Get-FileHash $installed).Hash -eq $hash0) -and -not (Test-Path "$installed.old")
"F6 reordered /D= leaves install and running copy alone: $(if ($f6) {'PASS'} else {'FAIL'})"

# F4: original 3.5.2 running hidden in the tray; starting Mem Reduct++ must show that window
Stop-Process -Name memreduct -Force; Start-Sleep 1
$legacyProc = Start-Process $legacy -ArgumentList '-minimized' -PassThru; Start-Sleep 3
$h = $legacyProc.MainWindowHandle; $legacyProc.Refresh()
$wnd = (Get-Process -Id $legacyProc.Id).MainWindowHandle
$p = Start-Process $new -PassThru; $p.WaitForExit(15000) | Out-Null; Start-Sleep 1
$hwnds = @(); Add-Type -Namespace W2 -Name E -MemberDefinition @'
public delegate bool CB(System.IntPtr h, System.IntPtr l);
[DllImport("user32.dll")] public static extern bool EnumWindows(CB cb, System.IntPtr l);
[DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(System.IntPtr h, out uint pid);
[DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetWindowText(System.IntPtr h, System.Text.StringBuilder s, int n);
'@
$visible = $false
[W2.E]::EnumWindows({ param($hw, $l) $o = 0; [W2.E]::GetWindowThreadProcessId($hw, [ref]$o) | Out-Null
	if ($o -eq $legacyProc.Id) { $sb = New-Object Text.StringBuilder 64; [W2.E]::GetWindowText($hw, $sb, 64) | Out-Null
		if ($sb.ToString() -eq 'Mem Reduct' -and [W.U]::IsWindowVisible($hw)) { $script:visible = $true } }
	$true }, [IntPtr]::Zero) | Out-Null
$f4 = $visible -and $p.HasExited -and (@(Get-Process memreduct).Count -eq 1)
"F4 Mem Reduct++ start shows the running original window: $(if ($f4) {'PASS'} else {'FAIL'})"

# restore: installed fork running
Stop-Process -Name memreduct -Force; Start-Sleep 1; Start-Process $installed; Start-Sleep 2
"restored: " + ((Get-Process memreduct).Path)
if (-not ($f6 -and $f4)) { exit 1 }
