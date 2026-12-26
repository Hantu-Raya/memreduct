# Regression checks for audit fixes F6 (malformed /D=) and F4 (activate a running original build).
# Needs a build in bin\64 and the 3.5.2 backup in local\backup\. Only portable copies under out\ run;
# the installed copy is stopped for the checks and restarted afterwards.
$ErrorActionPreference = 'Stop'
try { [Console]::OutputEncoding = [Text.Encoding]::UTF8 } catch {}   # installed.py prints UTF-8 paths
$root = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$out = Join-Path $PSScriptRoot 'out'
$new = Join-Path $root 'bin\64\memreduct.exe'
$legacy = Join-Path $root 'local\backup\program_files_MemReduct_3.5.2\memreduct.exe'
$ini = Join-Path $env:APPDATA 'Henry++\Mem Reduct\memreduct.ini'
foreach ($exe in $new, $legacy) { if (-not (Test-Path -LiteralPath $exe -PathType Leaf)) { throw "missing $exe" } }
New-Item -ItemType Directory -Force $out | Out-Null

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
function WindowVisible([int]$Id) {
	$v = & python -B -c 'import sys; sys.path.insert(0, sys.argv[1]); from mr_ctl import main_window, u32; print(u32.IsWindowVisible(main_window(int(sys.argv[2]))))' $PSScriptRoot $Id
	if ($LASTEXITCODE) { throw "window check of pid $Id failed" }
	$v -ne '0'
}
# fresh folder out\audit\<name> holding a portable copy of the exe
function PortableCopy([string]$Name, [string]$Exe) {
	$dir = Join-Path $out "audit\$Name"
	if (Test-Path -LiteralPath $dir) { Remove-Item -LiteralPath $dir -Recurse -Force }
	New-Item -ItemType Directory -Force $dir | Out-Null
	Copy-Item -LiteralPath $Exe (Join-Path $dir 'memreduct.exe')
	Helper portable_ini $dir
	Join-Path $dir 'memreduct.exe'
}
function IniHash { if (Test-Path -LiteralPath $ini) { (Get-FileHash -LiteralPath $ini).Hash } else { 'absent' } }

try {
	Installed stop   # all copies share one mutex
	$iniBefore = IniHash
	$iniBackup = Join-Path $out ("ini-before-audit-{0:yyyyMMdd-HHmmss}.ini" -f (Get-Date))
	if (Test-Path -LiteralPath $ini) { Copy-Item -LiteralPath $ini $iniBackup }

	# F6: "/D=" not last -> folder "<scratch> /u /S" does not exist -> nothing may change
	$copy = PortableCopy 'f6' $new
	# marker bytes after the image, so a replacement by the same build would still change the hash
	$stream = [IO.File]::Open($copy, 'Append')
	try { $marker = [Text.Encoding]::ASCII.GetBytes('selfupdate-test-old'); $stream.Write($marker, 0, $marker.Length) }
	finally { $stream.Close() }
	Helper launch $copy
	$pid0 = @(Copies)[0].Id; $hash0 = (Get-FileHash -LiteralPath $copy).Hash
	$cache = Join-Path $out ("update-memreduct-{0}.exe" -f (Get-Random)); Copy-Item -LiteralPath $new $cache
	$p = Start-Process $cache -ArgumentList "/D=$([IO.Path]::GetDirectoryName($copy)) /u /S" -PassThru
	if (-not $p.WaitForExit(30000)) { throw 'F6 run hung' }
	Start-Sleep 1
	$running = @(Copies)
	$f6 = $running.Count -eq 1 -and $running[0].Id -eq $pid0 -and (Get-FileHash -LiteralPath $copy).Hash -eq $hash0 -and -not (Test-Path -LiteralPath "$copy.old")
	"F6 reordered /D= leaves install and running copy alone: $(if ($f6) {'PASS'} else {'FAIL'})"

	# F4: original 3.5.2 running hidden in the tray; starting Mem Reduct++ must show that window
	Installed stop
	$legacyCopy = PortableCopy 'legacy' $legacy
	$newCopy = PortableCopy 'new' $new
	Helper launch $legacyCopy
	$legacyId = @(Copies)[0].Id
	$hidden = -not (WindowVisible $legacyId)
	$p = Start-Process $newCopy -PassThru; $p.WaitForExit(15000) | Out-Null; Start-Sleep 1
	$running = @(Copies)
	$f4 = $hidden -and $p.HasExited -and $running.Count -eq 1 -and $running[0].Id -eq $legacyId -and (WindowVisible $legacyId)
	"F4 Mem Reduct++ start shows the running original window: $(if ($f4) {'PASS'} else {'FAIL'})"
	if (-not $hidden) { 'F4: the original window was visible before the start, so nothing was proven' }

	# no portable copy may have touched the real settings
	Installed stop
	$iniSame = (IniHash) -eq $iniBefore
	"real settings file unchanged: $(if ($iniSame) {'PASS'} else {"FAIL (copy from before the test: $iniBackup, not restored)"})"
}
finally {
	try { Installed stop } catch { Write-Warning $_ }
	Installed start | Out-Host
}
if (-not ($f6 -and $f4 -and $iniSame)) { exit 1 }
