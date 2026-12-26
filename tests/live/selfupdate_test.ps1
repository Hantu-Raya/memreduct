# E2E check of the self-installing update path, the same command line routine's updater uses:
#   "<cache>\update-memreduct-XXXX.exe" /u /S /D=<install folder>
# Usage: selfupdate_test.ps1 -NewExe <path> [-InstallDir <dir>]
#   without -InstallDir: updates a scratch portable copy in out\selfupdate; the installed copy is only stopped and restarted
#   with -InstallDir: updates the real copy in <dir> (its running exe, else memreduct.exe) and leaves it replaced
param(
	[Parameter(Mandatory)] [string]$NewExe,
	[string]$InstallDir
)
$ErrorActionPreference = 'Stop'
try { [Console]::OutputEncoding = [Text.Encoding]::UTF8 } catch {}   # installed.py prints UTF-8 paths
$root = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$out = Join-Path $PSScriptRoot 'out'
$state = Join-Path $out 'installed.txt'   # the copy "installed.py start" starts
$ini = Join-Path $env:APPDATA 'Henry++\Mem Reduct\memreduct.ini'
$NewExe = (Resolve-Path -LiteralPath $NewExe).Path

function Installed([string]$Command) {
	& python -B (Join-Path $PSScriptRoot 'installed.py') $Command
	if ($LASTEXITCODE) { throw "installed.py $Command failed" }
}
function Copies {
	Installed list | ForEach-Object { $id, $path = $_ -split "`t", 2; [pscustomobject]@{ Id = [int]$id; Path = $path } }
}
# calls a function of installed.py that has no command of its own (launch, portable_ini)
function Helper([string]$Function, [string]$Argument) {
	& python -B -c "import sys; sys.path.insert(0, sys.argv[1]); import installed; installed.$Function(sys.argv[2])" $PSScriptRoot $Argument
	if ($LASTEXITCODE) { throw "installed.$Function $Argument failed" }
}
function IniHash { if (Test-Path -LiteralPath $ini) { (Get-FileHash -LiteralPath $ini).Hash } else { 'absent' } }
function Autorun { (Get-ItemProperty 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run').'Mem Reduct' }

$running = @(Copies)
$scratch = -not $InstallDir
if ($scratch) {
	$InstallDir = Join-Path $out 'selfupdate'
	$target = Join-Path $InstallDir 'memreduct.exe'
}
else {
	$InstallDir = (Resolve-Path -LiteralPath $InstallDir).Path.TrimEnd('\')
	$target = ($running | Where-Object { $_.Path -and [IO.Path]::GetDirectoryName($_.Path) -eq $InstallDir } | Select-Object -First 1).Path
	if (-not $target) { $target = Join-Path $InstallDir 'memreduct.exe' }
	if (-not (Test-Path -LiteralPath $target -PathType Leaf)) { throw "no Mem Reduct exe at $target" }
}
New-Item -ItemType Directory -Force $out | Out-Null

# the copy to restart at the end: the running one, else one an earlier "stop" remembered
$restore = ($running | Where-Object { $_.Path -and -not $_.Path.StartsWith("$root\", 'OrdinalIgnoreCase') } | Select-Object -First 1).Path
if (-not $restore -and (Test-Path -LiteralPath $state)) { $restore = [IO.File]::ReadAllText($state) }

try {
	Installed stop   # all copies share one mutex
	if ($scratch) {
		if (Test-Path -LiteralPath $InstallDir) { Remove-Item -LiteralPath $InstallDir -Recurse -Force }
		New-Item -ItemType Directory -Force $InstallDir | Out-Null
		Copy-Item -LiteralPath $NewExe $target
		# marker bytes after the image: the exe still runs, but differs from the new build until it is replaced
		$stream = [IO.File]::Open($target, 'Append')
		try { $marker = [Text.Encoding]::ASCII.GetBytes('selfupdate-test-old'); $stream.Write($marker, 0, $marker.Length) }
		finally { $stream.Close() }
		Helper portable_ini $InstallDir
	}

	# the installed copy is stopped, so only the test can change the real settings from here on
	$iniBefore = IniHash
	$iniBackup = Join-Path $out ("ini-before-selfupdate-{0:yyyyMMdd-HHmmss}.ini" -f (Get-Date))
	if (Test-Path -LiteralPath $ini) { Copy-Item -LiteralPath $ini $iniBackup }
	$run = Autorun

	Helper launch $target
	$old = @(Copies)[0]
	"before: pid $($old.Id) $($old.Path) version $((Get-Item -LiteralPath $target).VersionInfo.FileVersion)"

	$cache = Join-Path $out ("update-memreduct-{0}.exe" -f (Get-Random))
	Copy-Item -LiteralPath $NewExe $cache
	$p = Start-Process $cache -ArgumentList "/u /S /D=$InstallDir" -PassThru
	# not -Wait: that waits for the whole process tree, including the relaunched app
	if (-not $p.WaitForExit(60000)) { throw "updater did not finish within 60 s" }
	"updater exit code: $($p.ExitCode), took {0:N1} s" -f ($p.ExitTime - $p.StartTime).TotalSeconds
	Start-Sleep 3

	$new = @(Copies)
	$oldExited = -not (Get-Process -Id $old.Id -ErrorAction SilentlyContinue)
	Installed stop   # the settings are compared with everything stopped
	$checks = [ordered]@{
		'old instance exited'          = $oldExited
		'installed exe = new build'    = (Get-FileHash -LiteralPath $target).Hash -eq (Get-FileHash -LiteralPath $NewExe).Hash
		'one new instance running'     = $new.Count -eq 1
		'running from install folder'  = $new[0].Path -eq $target
		'no .old left behind'          = -not (Test-Path -LiteralPath "$target.old")
		'settings file unchanged'      = (IniHash) -eq $iniBefore
		'autorun entry unchanged'      = (Autorun) -eq $run
	}
	$checks.GetEnumerator() | ForEach-Object { "{0,-30} {1}" -f $_.Key, $(if ($_.Value) { 'PASS' } else { 'FAIL' }) }
	if (-not $checks['settings file unchanged']) { "the settings from before the test: $iniBackup (not restored)" }
	"after: pid $($new[0].Id) version $((Get-Item -LiteralPath $target).VersionInfo.FileVersion)"
}
finally {
	try { Installed stop } catch { Write-Warning $_ }
	if ($restore) { [IO.File]::WriteAllText($state, $restore) }
	else { Remove-Item -LiteralPath $state -ErrorAction SilentlyContinue }
	Installed start | Out-Host
}
if ($checks.Values -contains $false) { exit 1 }
