$app = Join-Path $PSScriptRoot 'out\app\memreduct.exe'
$served = Join-Path $PSScriptRoot 'out\www\memreduct-plusplus-3.5.3.2-x64.exe'
'app version: ' + (Get-Item $app).VersionInfo.FileVersion
'app = served: ' + ((Get-FileHash $app).Hash -eq (Get-FileHash $served).Hash)
'old left: ' + (Test-Path "$app.old")
Get-CimInstance Win32_Process -Filter "Name='memreduct.exe' or Name='u.exe'" | ForEach-Object { [string]$_.ProcessId + ' ' + $_.ExecutablePath }
Remove-Item E:\u.exe -ErrorAction SilentlyContinue
'E:\u.exe gone: ' + !(Test-Path E:\u.exe)
