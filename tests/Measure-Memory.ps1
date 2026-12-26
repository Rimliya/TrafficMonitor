#requires -Version 5.1
# Optional, read-only. Supports the original single process and the new
# sampler. Keep the output free of paths, command lines and sensor names.
[CmdletBinding()]
param(
    [ValidateRange(1, 2147483647)][int]$AppId,
    [ValidateRange(1, 86400)][int]$Count = 1,
    [ValidateRange(1, 3600)][int]$IntervalSeconds = 5,
    [switch]$IncludeCpu
)
$ErrorActionPreference = 'Stop'
$fields = 'Name','IDProcess','CreatingProcessID','ElapsedTime','PrivateBytes','WorkingSetPrivate'
$memoryFields = 'AvailableBytes','CommitLimit','CommittedBytes'
$start = $null
if ($IncludeCpu) {
    $fields += 'Timestamp_Sys100NS','PercentProcessorTime','HandleCount'
    $logical = (Get-CimInstance Win32_ComputerSystem -Property NumberOfLogicalProcessors).NumberOfLogicalProcessors
    if (!$logical) { throw 'Logical processor count is unavailable.' }
    $previous = $null
}
for ($i = 0; $i -lt $Count; $i++) {
    if ($i) { Start-Sleep -Seconds $IntervalSeconds }
    $processes = Get-CimInstance -ClassName Win32_PerfRawData_PerfProc_Process -Property $fields -Filter "Name LIKE 'TrafficMonitor%'"
    $apps = @($processes | Where-Object {
        $_.Name -match '^TrafficMonitor(?:#\d+)?$' -and (!$AppId -or $_.IDProcess -eq $AppId)
    })
    if ($apps.Count -ne 1) { throw 'Expected one running TrafficMonitor. Use -AppId to select a specific instance.' }
    $app = $apps[0]
    $AppId = $app.IDProcess
    # In the raw counter class ElapsedTime is the fixed creation timestamp.
    if ($null -ne $start -and $app.ElapsedTime -ne $start) { throw 'TrafficMonitor restarted during sampling.' }
    $start = $app.ElapsedTime
    $workers = @($processes | Where-Object {
        $_.Name -match '^TrafficMonitor\.Sensors(?:#\d+)?$' -and
        $_.CreatingProcessID -eq $AppId -and $_.ElapsedTime -ge $start
    })
    $sensorBytes = $sensorResident = 0L
    if ($IncludeCpu) {
        $cpu = [long]$app.PercentProcessorTime
        $handles = [long]$app.HandleCount
    }
    foreach ($worker in $workers) {
        $sensorBytes += $worker.PrivateBytes
        $sensorResident += $worker.WorkingSetPrivate
        if ($IncludeCpu) {
            $cpu += $worker.PercentProcessorTime
            $handles += $worker.HandleCount
        }
    }
    $memory = Get-CimInstance -ClassName Win32_PerfRawData_PerfOS_Memory -Property $memoryFields
    if (!$memory -or !$memory.CommitLimit) { throw 'System memory counters are unavailable.' }
    $row = [ordered]@{
        Time = [DateTimeOffset]::Now.ToString('o')
        AppId = $AppId
        SensorIds = ($workers | ForEach-Object { $_.IDProcess }) -join ','
        AppPrivateMiB = [Math]::Round($app.PrivateBytes / 1MB, 2)
        SensorPrivateMiB = [Math]::Round($sensorBytes / 1MB, 2)
        TotalPrivateMiB = [Math]::Round(($app.PrivateBytes + $sensorBytes) / 1MB, 2)
        TotalPrivateWSMiB = [Math]::Round(($app.WorkingSetPrivate + $sensorResident) / 1MB, 2)
        AvailablePhysicalMiB = [Math]::Round($memory.AvailableBytes / 1MB, 2)
        AvailableSystemCommitMiB = [Math]::Round(($memory.CommitLimit - $memory.CommittedBytes) / 1MB, 2)
    }
    if ($IncludeCpu) {
        # The raw CPU time and the sample timestamp are both in 100 ns units.
        # Never subtract counters across a sampler stop, restart or PID reuse.
        $workersKey = ($workers | Sort-Object IDProcess | ForEach-Object { "$($_.IDProcess)/$($_.ElapsedTime)" }) -join ','
        $stamp = [long]$app.Timestamp_Sys100NS
        $row.TotalHandles = $handles
        $row.LogicalProcessors = $logical
        $row.IntervalSeconds = $row.TotalCpuPercent = $null
        if ($previous -and $workersKey -eq $previous.Workers -and
            $stamp -gt $previous.Stamp -and $cpu -ge $previous.Cpu) {
            $interval = $stamp - $previous.Stamp
            $row.IntervalSeconds = [Math]::Round($interval / 1e7, 4)
            $row.TotalCpuPercent = [Math]::Round(100.0 * ($cpu - $previous.Cpu) / $interval / $logical, 5)
        }
        $previous = @{ Workers = $workersKey; Stamp = $stamp; Cpu = $cpu }
    }
    [pscustomobject]$row
}
