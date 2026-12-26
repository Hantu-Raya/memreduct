$version = python (Join-Path $PSScriptRoot '..\live\installed.py') version
if ($LASTEXITCODE -or !$version) { throw 'could not read the source version' }
$app = Join-Path $PSScriptRoot 'out\app\memreduct.exe'
$served = Join-Path $PSScriptRoot "out\www\memreduct-plusplus-$version-x64.exe"
foreach ($file in $app, $served) {
	if (!(Test-Path -LiteralPath $file)) { throw "$file is missing; run build_variants.sh first" }
}
'app version: ' + (Get-Item -LiteralPath $app).VersionInfo.FileVersion
'app = served: ' + ((Get-FileHash -LiteralPath $app).Hash -eq (Get-FileHash -LiteralPath $served).Hash)
'old left: ' + (Test-Path -LiteralPath "$app.old")
Get-CimInstance Win32_Process -Filter "Name='memreduct.exe'" | ForEach-Object { [string]$_.ProcessId + ' ' + $_.ExecutablePath }
