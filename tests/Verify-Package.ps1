#requires -Version 7.0
# Run only on a local build. The test executes the bundled copy script and
# the sensor host, never TrafficMonitor.exe or a system-wide installer.
[CmdletBinding()]
param([Parameter(Mandatory, Position=0)][string]$Zip)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$archive = Get-Item -LiteralPath $Zip
$name = $archive.BaseName
if ($name -notmatch '^TrafficMonitor-[0-9.]+-(LHM096|Lite)-(x64|x86)$') { throw "Unexpected name $name" }
$full = $Matches[1] -eq 'LHM096'
$machine = if ($Matches[2] -eq 'x64') { 0x8664 } else { 0x014c }
$test = "$PSScriptRoot\..\artifacts\unpack-$([guid]::NewGuid().ToString('N'))"
[IO.Compression.ZipFile]::ExtractToDirectory($archive.FullName,$test)
$app = (Resolve-Path -LiteralPath "$test\$name").Path
$files = @(Get-ChildItem -LiteralPath $app -File -Recurse)
foreach ($file in $files) {
    if ($file.Name -match '^(config\.ini|HardwareMonitor\.ini|PluginDemo.*|HardwareMonitor\.dll|WinRing.*|OpenHardwareMonitorApi.*|.*\.(sys|pdb|dat|log|bak))$') {
        throw "Unexpected package content $file"
    }
}
if ((Get-ChildItem -LiteralPath "$app\language" -Filter *.ini).Count -ne 18) { throw 'Incomplete languages' }
$skins = @(Get-ChildItem -LiteralPath "$app\skins" -Directory)
if ($skins.Count -ne 17) { throw 'Incomplete skins' }
foreach ($skin in $skins) {
    $xml = Join-Path $skin.FullName 'skin.xml'
    if (Test-Path -LiteralPath $xml) {
        [xml]$document = Get-Content -LiteralPath $xml -Raw -Encoding utf8
        if (!$document.root.layout.layout_l -or !$document.root.layout.layout_s) { throw "Bad layout $xml" }
    } elseif (!(Test-Path -LiteralPath "$skin\skin.ini")) { throw "Missing layout $skin" }
    if ((Get-ChildItem -LiteralPath $skin.FullName -Filter 'background*').Count -ne 2) { throw "Missing background $skin" }
}
function Test-PEArchitecture([string]$File) {
    $bytes = [IO.File]::ReadAllBytes($File)
    $offset = [BitConverter]::ToInt32($bytes,60)
    if ([BitConverter]::ToInt32($bytes,$offset) -ne 0x4550 -or
        [BitConverter]::ToUInt16($bytes,$offset+4) -ne $machine) { throw "Wrong architecture $File" }
}
Test-PEArchitecture "$app\TrafficMonitor.exe"
# Check the linked executable in both flavors. A function-local compiler DLL
# can be unloaded while static shader blobs still point into its vtable.
function Test-GraphicsImports([string]$File) {
    $stream = [IO.File]::OpenRead($File)
    try {
        $pe = [Reflection.PortableExecutable.PEReader]::new($stream)
        $table = $pe.PEHeaders.PEHeader.DelayImportTableDirectory
        $section = $pe.GetSectionData($table.RelativeVirtualAddress)
        $names = for ($offset = 0; $offset + 32 -le $table.Size; $offset += 32) {
            # MSVC delay descriptors use 32-bit RVAs on both x86 and x64.
            $rva = [BitConverter]::ToInt32([byte[]]$section.GetContent($offset + 4, 4), 0)
            if (!$rva) { break }
            $name = $pe.GetSectionData($rva)
            [Text.Encoding]::ASCII.GetString([byte[]]$name.GetContent(0, [Math]::Min(64, $name.Length))).Split([char]0)[0]
        }
        foreach ($dll in 'd3d10_1.dll','d2d1.dll','dxgi.dll','dwrite.dll','dcomp.dll','d3dcompiler_47.dll') {
            if ($dll -notin $names) { throw "Expected a delay import for $dll in $File" }
        }
    } finally {
        if ($pe) { $pe.Dispose() }
        $stream.Dispose()
    }
}
Test-GraphicsImports "$app\TrafficMonitor.exe"
if ($full) {
    $setup = "$app\sensors\PawnIO_setup.exe"
    if ((Get-FileHash -LiteralPath $setup).Hash -ne '1f519a22e47187f70a1379a48ca604981c4fcf694f4e65b734aaa74a9fba3032' -or
        (Get-AuthenticodeSignature -LiteralPath $setup).Status -ne 'Valid' -or
        (Get-Item -LiteralPath $setup).VersionInfo.ProductVersion -ne '2.2.0.0') {
        throw 'Unverified PawnIO installer'
    }
    $sensor = "$app\sensors\TrafficMonitor.Sensors.exe"
    Test-PEArchitecture "$app\tm_sensors.dll"
    Test-PEArchitecture $sensor
    Test-PEArchitecture "$app\sensors\TrafficMonitor.Options.exe"
    $lib = [Reflection.AssemblyName]::GetAssemblyName("$app\sensors\LibreHardwareMonitorLib.dll")
    if ($lib.Version -ne [version]'0.9.6.0') { throw "Wrong library $lib" }
    $inputFile = "$test\request.bin"
    $outputFile = "$test\reply.bin"
    [IO.File]::WriteAllBytes($inputFile,[byte[]]@(16))
    $oldProfile = $env:TM_SENSOR_ITEMS
    try {
        $env:TM_SENSOR_ITEMS = '0'
        $hostProcess = Start-Process -FilePath $sensor -WorkingDirectory "$app\sensors" -WindowStyle Hidden -PassThru -RedirectStandardInput $inputFile -RedirectStandardOutput $outputFile
        if (!$hostProcess.WaitForExit(15000)) { $hostProcess.Kill(); throw 'Probe timed out' }
        $hostProcess.WaitForExit()
        $frame = [IO.File]::ReadAllBytes($outputFile)
        if ($hostProcess.ExitCode -ne 0 -or $frame.Length -ne 28 -or [BitConverter]::ToInt32($frame,0) -ne 28 -or [Text.Encoding]::ASCII.GetString($frame,4,4) -ne 'TMS1') { throw 'Invalid sensor response' }
    } finally { $env:TM_SENSOR_ITEMS = $oldProfile }
} elseif ($files.Extension -contains '.dll' -or (Test-Path -LiteralPath "$app\sensors") -or
          $files.Name -match 'PawnIO') {
    throw 'Unexpected dependencies in Lite'
}
# Use generated data, including a non-ASCII folder name. Old binaries must stay behind.
$source = "$test\旧配置 01"
[IO.Directory]::CreateDirectory("$source\plugins") | Out-Null
'[config]','show_task_bar_wnd = true','[task_bar]','task_bar_wnd_on_left = false' | Set-Content -LiteralPath "$source\config.ini" -Encoding utf8BOM
'[hardware]','IsCpuEnabled = false','IsGpuEnabled = false','IsMotherboardEnabled = false','IsStorageEnabled = false','[config]','item_count = 0' | Set-Content -LiteralPath "$source\plugins\HardwareMonitor.ini" -Encoding utf8BOM
'fixture' | Set-Content -LiteralPath "$source\history_traffic.dat","$source\plugins\HardwareMonitor.dll","$source\TrafficMonitor.sys"
& "$app\Copy-Settings.ps1" -From $source | Out-Null
foreach ($file in 'config.ini','plugins\HardwareMonitor.ini','history_traffic.dat') {
    if ((Get-FileHash -LiteralPath "$source\$file").Hash -ne (Get-FileHash -LiteralPath "$app\$file").Hash) { throw "Copy mismatch $file" }
}
if ((Test-Path -LiteralPath "$app\plugins\HardwareMonitor.dll") -or (Test-Path -LiteralPath "$app\TrafficMonitor.sys")) { throw 'Copied a legacy binary' }
$blocked = $false
try { & "$app\Copy-Settings.ps1" -From $source | Out-Null }
catch { if ($_.Exception.Message -notlike 'Already exists.*') { throw }; $blocked = $true }
if (!$blocked) { throw 'Copy script allowed overwrite' }
if ($full) { & "$app\sensors\TrafficMonitor.Options.exe" check "$app\plugins" }
Write-Output "PASS $name ($($files.Count) files, $($skins.Count) skins, architecture, dependencies, settings and overwrite protection)"
