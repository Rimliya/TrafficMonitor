# Run in the matching Visual Studio developer shell AFTER building Release.
# The fake executables only live in a fresh, isolated test directory.
[CmdletBinding()]
param(
    [ValidateSet('x64', 'x86')] [string]$Arch = 'x64',
    [ValidateRange(0,86400)] [int]$LiveSamples = 0,
    [switch]$Offline
)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$root = (Resolve-Path "$PSScriptRoot\..").Path
$release = if ($Arch -eq 'x64') { "$root\Bin\x64\Release" } else { "$root\Bin\Release" }
$target = if ($Arch -eq 'x64') { 'x86_64-pc-windows-msvc' } else { 'i686-pc-windows-msvc' }
$testPath = "$root\artifacts\tests-$Arch-$([Guid]::NewGuid().ToString('N'))"
$one = "$testPath\fault"
$two = "$testPath\real"
$feed = "$testPath\feed"
New-Item -ItemType Directory -Path "$one\sensors","$two\config","$feed\sensors" | Out-Null
$manifest = "$root\OpenHardwareMonitorApi\Cargo.toml"
$cargoArgs = @('--locked','--manifest-path',$manifest,'--target',$target)
if ($Offline) { $cargoArgs += '--offline' }
Push-Location $testPath
try {
    Write-Host "Test folder $testPath"
    cargo fmt --manifest-path $manifest --check
    cargo clippy @cargoArgs --all-targets -- -D warnings
    cargo test @cargoArgs
    & "$env:SystemRoot\Microsoft.NET\Framework\v4.0.30319\csc.exe" /nologo "/platform:$Arch" /out:GpuPlanTests.exe "$root\OpenHardwareMonitorApi\SensorHost\GpuPlan.cs" "$PSScriptRoot\GpuPlanTests.cs"
    & .\GpuPlanTests.exe
    $hostSources = "$root\OpenHardwareMonitorApi\SensorHost"
    Add-Type -Path @("$hostSources\Program.cs", "$hostSources\GpuPlan.cs",
        "$hostSources\NvidiaCoreReader.cs", "$PSScriptRoot\SensorReadTests.cs")
    [SensorReadTests]::Run()
    Write-Host 'PASS selective sensor reads, channel order and same-frame fallback'
    $flags = @('/nologo','/std:c++20','/EHsc','/O2','/DUNICODE','/D_UNICODE','/UNDEBUG',"/I$root\TrafficMonitor")
    cl.exe @flags "$PSScriptRoot\native.cpp" iphlpapi.lib /Fenative.exe
    & .\native.exe
    cl.exe @flags "$PSScriptRoot\PawnIOTests.cpp" advapi32.lib ole32.lib user32.lib comctl32.lib /FePawnIOTests.exe
    & .\PawnIOTests.exe "$release\sensors\PawnIO_setup.exe"
    cl.exe @flags "$PSScriptRoot\FakeHost.cpp" "/Fe$one\sensors\TrafficMonitor.Sensors.exe"
    Copy-Item "$one\sensors\TrafficMonitor.Sensors.exe" "$one\sensors\TrafficMonitor.Options.exe"
    cl.exe @flags "$PSScriptRoot\transport.cpp" "/Fe$one\transport.exe"
    Copy-Item "$release\tm_sensors.dll" $one
    Push-Location $one
    try { & .\transport.exe } finally { Pop-Location }
    Copy-Item "$release\tm_sensors.dll","$one\transport.exe" $feed
    Copy-Item "$release\sensors\*.dll","$release\sensors\TrafficMonitor.Sensors.exe" "$feed\sensors"
    Push-Location $feed
    try {
        $refs = @('/r:sensors\TrafficMonitor.Sensors.exe','/r:sensors\LibreHardwareMonitorLib.dll')
        & "$env:SystemRoot\Microsoft.NET\Framework\v4.0.30319\csc.exe" /nologo "/platform:$Arch" @refs /out:sensors\TrafficMonitor.Options.exe "$PSScriptRoot\EditorProbe.cs"
        & .\transport.exe --feed
    } finally { Pop-Location }
    Copy-Item "$release\sensors" $two -Recurse
    Copy-Item "$release\tm_sensors.dll","$one\transport.exe" $two
    $version = [Reflection.AssemblyName]::GetAssemblyName("$two\sensors\LibreHardwareMonitorLib.dll").Version
    if ($version -ne [version]'0.9.6.0') { throw "Unexpected sensor library $version" }
    @(
        '[hardware]','IsCpuEnabled = false','IsGpuEnabled = false',
        'IsMotherboardEnabled = false','IsStorageEnabled = false','[config]','item_count = 0'
    ) | Set-Content "$two\config\HardwareMonitor.ini" -Encoding utf8BOM
    Push-Location $two
    try {
        & .\sensors\TrafficMonitor.Options.exe check "$two\config"
        Write-Host 'PASS options resources and isolated configuration'
        if ($LiveSamples -gt 0) { & .\transport.exe $LiveSamples }
    } finally { Pop-Location }
} finally { Pop-Location }
