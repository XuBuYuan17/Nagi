param([ValidateRange(5,120)][int]$Seconds=30,[int]$ProcessId=0)
$ErrorActionPreference='Stop'
$p = if ($ProcessId) { @(Get-Process -Id $ProcessId -ErrorAction Stop) } else { @(Get-Process -Name Nagi,Nagi-windows-x64 -ErrorAction SilentlyContinue) }
if ($p.Count -ne 1) { throw 'Run exactly one Nagi process before measuring.' }
$id = $p[0].Id
$start = Get-Process -Id $id
$clock = [Diagnostics.Stopwatch]::StartNew()
Start-Sleep -Seconds $Seconds
$end = Get-Process -Id $id
$clock.Stop()
$elapsed = $clock.Elapsed.TotalSeconds
[pscustomobject]@{
    ProcessId = $id
    SampleSeconds = [math]::Round($elapsed,2)
    AverageCPUPercentOfMachine = [math]::Round(100*($end.CPU-$start.CPU)/($elapsed*[Environment]::ProcessorCount),3)
    WorkingSetMiB = [math]::Round($end.WorkingSet64/1MB,2)
    PrivateMemoryMiB = [math]::Round($end.PrivateMemorySize64/1MB,2)
    Handles = $end.HandleCount
    Threads = $end.Threads.Count
} | Format-List
Write-Host 'Run separately when idle, playing compact lyrics, expanded, and paused. No upload or system changes.'
