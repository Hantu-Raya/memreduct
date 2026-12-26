param([Parameter(Mandatory)] [string]$Exe)
# start the test client pinned to one CPU so the download thread's exit races the dialog's deferred work
Get-Process memreduct -ErrorAction SilentlyContinue | Stop-Process -Force
Start-Sleep 1
$p = Start-Process $Exe -PassThru
Start-Sleep 2
$p.ProcessorAffinity = 1
$p.Id
