param([Parameter(Mandatory)] [string]$Exe)
# start the test client pinned to one CPU so the download thread's exit races the dialog's deferred work
# afterwards, quit it and bring the installed copy back: python tests\live\installed.py start
if (!(Test-Path -LiteralPath $Exe)) { throw "$Exe is missing; run build_variants.sh first" }
python (Join-Path $PSScriptRoot '..\live\installed.py') stop
if ($LASTEXITCODE) { throw 'could not stop the running copies' }
$p = Start-Process -FilePath $Exe -PassThru
Start-Sleep 2
$p.ProcessorAffinity = 1
$p.Id
