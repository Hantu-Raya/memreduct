# Replace the installed Mem Reduct with the fork build and restart it from the tray.
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$src = Join-Path $root 'bin\64\memreduct.exe'
$dst = 'C:\Program Files\Mem Reduct\memreduct.exe'
Stop-Process -Name memreduct -Force -ErrorAction SilentlyContinue
Start-Sleep -Milliseconds 800
Copy-Item $src $dst -Force
if ((Get-FileHash $src).Hash -ne (Get-FileHash $dst).Hash) { throw 'hash mismatch after copy' }
Start-Process $dst
Start-Sleep 2
$p = Get-Process memreduct
"deployed {0} pid {1} built {2}" -f $dst, $p.Id, (Get-Item $src).LastWriteTime
