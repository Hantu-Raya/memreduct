# E2E check of the self-installing update path, the same command line routine's updater uses:
#   "<cache>\update-memreduct-XXXX.exe" /u /S /D=<install folder>
# Usage: selfupdate_test.ps1 -NewExe <path> [-InstallDir <dir>]
param(
	[Parameter(Mandatory)] [string]$NewExe,
	[string]$InstallDir = 'C:\Program Files\Mem Reduct'
)
$ErrorActionPreference = 'Stop'
$target = Join-Path $InstallDir 'memreduct.exe'
$ini = Join-Path $env:APPDATA 'Henry++\Mem Reduct\memreduct.ini'
$iniBefore = (Get-FileHash $ini).Hash
$run = (Get-ItemProperty 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run').'Mem Reduct'

if (-not (Get-Process memreduct -ErrorAction SilentlyContinue)) { Start-Process $target; Start-Sleep 3 }
$old = Get-Process memreduct
"before: pid $($old.Id) $($old.Path) version $((Get-Item $target).VersionInfo.FileVersion)"

$out = Join-Path $PSScriptRoot 'out'
New-Item -ItemType Directory -Force $out | Out-Null
$cache = Join-Path $out ("update-memreduct-{0}.exe" -f (Get-Random))
Copy-Item $NewExe $cache
$p = Start-Process $cache -ArgumentList "/u /S /D=$InstallDir" -PassThru
# not -Wait: that waits for the whole process tree, including the relaunched app
if (-not $p.WaitForExit(60000)) { throw "updater did not finish within 60 s" }
"updater exit code: $($p.ExitCode), took {0:N1} s" -f ($p.ExitTime - $p.StartTime).TotalSeconds
Start-Sleep 3

$new = Get-Process memreduct -ErrorAction SilentlyContinue
$checks = [ordered]@{
	'old instance exited'          = -not (Get-Process -Id $old.Id -ErrorAction SilentlyContinue)
	'installed exe = new build'    = (Get-FileHash $target).Hash -eq (Get-FileHash $NewExe).Hash
	'one new instance running'     = ($new | Measure-Object).Count -eq 1
	'running from install folder'  = $new.Path -eq $target
	'no .old left behind'          = -not (Test-Path "$target.old")
	'settings file unchanged'      = (Get-FileHash $ini).Hash -eq $iniBefore
	'autorun entry unchanged'      = (Get-ItemProperty 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run').'Mem Reduct' -eq $run
}
$checks.GetEnumerator() | ForEach-Object { "{0,-30} {1}" -f $_.Key, $(if ($_.Value) { 'PASS' } else { 'FAIL' }) }
"after: pid $($new.Id) version $((Get-Item $target).VersionInfo.FileVersion)"
if ($checks.Values -contains $false) { exit 1 }
