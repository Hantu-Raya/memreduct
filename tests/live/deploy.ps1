# Replace the installed Mem Reduct with the fork build and restart it from the tray.
# Usage: deploy.ps1 [-Target <exe>]     default: the installed copy ("python installed.py path")
# The replaced exe is kept in out\. Anything that fails after the app is stopped puts it back.
param([string]$Target)
$ErrorActionPreference = 'Stop'
try { [Console]::OutputEncoding = [Text.Encoding]::UTF8 } catch {}   # installed.py prints UTF-8 paths
$root = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$out = Join-Path $PSScriptRoot 'out'
$state = Join-Path $out 'installed.txt'   # the copy "installed.py start" starts
$src = Join-Path $root 'bin\64\memreduct.exe'

function Installed([string]$Command) {
	& python -B (Join-Path $PSScriptRoot 'installed.py') $Command
	if ($LASTEXITCODE) { throw "installed.py $Command failed" }
}
# starts one copy, waits for its main window and returns its pid
function Launch([string]$Exe) {
	& python -B -c 'import sys; sys.path.insert(0, sys.argv[1]); import installed; print(installed.launch(sys.argv[2])[''Id''])' $PSScriptRoot $Exe
	if ($LASTEXITCODE) { throw "$Exe did not start" }
}

if (-not (Test-Path -LiteralPath $src -PathType Leaf)) { throw "no build at $src (build first)" }
if (-not $Target) { $Target = Installed path }
if (-not (Test-Path -LiteralPath $Target -PathType Leaf)) { throw "no target exe at $Target" }
$Target = (Resolve-Path -LiteralPath $Target).Path
if ($Target -eq $src) { throw 'the target is the build itself' }

New-Item -ItemType Directory -Force $out | Out-Null
$backup = Join-Path $out ("deploy-backup-{0:yyyyMMdd-HHmmss}-{1}" -f (Get-Date), (Split-Path $Target -Leaf))
Copy-Item -LiteralPath $Target $backup
"target: $Target"
"backup: $backup"

# the copy to bring back if the deploy fails: the running one, else one an earlier "stop" remembered
$previous = @(Installed list) | ForEach-Object { ($_ -split "`t", 2)[1] } |
	Where-Object { $_ -and -not $_.StartsWith("$root\", 'OrdinalIgnoreCase') } | Select-Object -First 1
if (-not $previous -and (Test-Path -LiteralPath $state)) { $previous = [IO.File]::ReadAllText($state) }

$done = $false
try {
	Installed stop
	Start-Sleep -Milliseconds 800
	Copy-Item -LiteralPath $src $Target -Force
	if ((Get-FileHash -LiteralPath $src).Hash -ne (Get-FileHash -LiteralPath $Target).Hash) { throw 'hash mismatch after copy' }
	$id = Launch $Target
	Remove-Item -LiteralPath $state -ErrorAction SilentlyContinue
	$done = $true
}
finally {
	if (-not $done) {
		Write-Warning "deploy failed; restoring $Target from $backup"
		try { Installed stop; Start-Sleep -Milliseconds 800 } catch { Write-Warning $_ }
		try {
			if (-not (Test-Path -LiteralPath $Target) -or (Get-FileHash -LiteralPath $Target).Hash -ne (Get-FileHash -LiteralPath $backup).Hash) {
				Copy-Item -LiteralPath $backup $Target -Force
			}
		}
		finally {
			if ($previous) {
				[IO.File]::WriteAllText($state, $previous)
				Installed start | Out-Host
			}
			else { Remove-Item -LiteralPath $state -ErrorAction SilentlyContinue }
		}
	}
}
"deployed {0} pid {1} built {2}" -f $Target, $id, (Get-Item -LiteralPath $src).LastWriteTime
