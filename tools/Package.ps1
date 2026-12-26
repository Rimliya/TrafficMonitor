#requires -Version 7.0
[CmdletBinding()]
param(
    [ValidateSet('x64','x86')][string]$Arch = 'x64',
    [switch]$Lite,
    [string]$OutputDir = "$PSScriptRoot\..\artifacts\delivery"
)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path "$PSScriptRoot\..").Path
$bin = if ($Arch -eq 'x64') { "$root\Bin\x64" } else { "$root\Bin" }
$config = if ($Lite) { 'Release (lite)' } else { 'Release' }
$release = "$bin\$config"
$flavor = if ($Lite) { 'Lite' } else { 'LHM096' }
$version = (Get-Item -LiteralPath "$release\TrafficMonitor.exe").VersionInfo.FileVersion
$name = "TrafficMonitor-$version-$flavor-$Arch"
$output = [IO.Directory]::CreateDirectory($ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputDir)).FullName
$zip = Join-Path $output "$name.zip"
$entries = [ordered]@{}

# Only package known output files. A release directory may contain user data,
# development plugins, PDBs and stale driver binaries from earlier builds.
$entries['TrafficMonitor.exe'] = "$release\TrafficMonitor.exe"
$entries['Copy-Settings.ps1'] = "$root\tools\Copy-Settings.ps1"
$entries['README.md'] = "$root\docs\Hardware-monitoring.md"
foreach ($file in 'LICENSE','LICENSE_CN') { $entries[$file] = "$root\$file" }
$entries['licenses/Saira-OFL.txt'] = "$root\third_party\Saira-OFL.txt"
$languages = 'English','French','German','Hebrew','Hungarian','Italian','Japanese','Korean',
    'Polish','Portuguese_Brazilian','Russian','Simplified_Chinese','Slovenian','Spanish',
    'Spanish_Spain','Traditional_Chinese','Turkish','Vietnamese'
foreach ($lang in $languages) {
    $entries["language/$lang.ini"] = "$root\TrafficMonitor\language\$lang.ini"
}
$skins = @('0默认皮肤','默认皮肤2','皮肤10（竖排）','刻度 · 暗','刻度 · 明','刻度 · 双行')
$skins += 1..11 | ForEach-Object { '皮肤{0:00}' -f $_ }
foreach ($skin in $skins) {
    $folder = "$root\TrafficMonitor\skins\$skin"
    $layout = if (Test-Path -LiteralPath "$folder\skin.xml") { 'skin.xml' } else { 'skin.ini' }
    $image = if (Test-Path -LiteralPath "$folder\background.png") { 'png' } else { 'bmp' }
    foreach ($file in $layout,"background.$image","background_l.$image") {
        $entries["skins/$skin/$file"] = "$folder\$file"
    }
}
if (!$Lite) {
    $entries['tm_sensors.dll'] = "$release\tm_sensors.dll"
    $setup = "$release\sensors\PawnIO_setup.exe"
    if ((Get-FileHash -LiteralPath $setup).Hash -ne '1f519a22e47187f70a1379a48ca604981c4fcf694f4e65b734aaa74a9fba3032' -or
        (Get-AuthenticodeSignature -LiteralPath $setup).Status -ne 'Valid') {
        throw 'Expected the unmodified signed PawnIO 2.2.0 installer'
    }
    $entries['sensors/PawnIO_setup.exe'] = $setup
    foreach ($lib in 'BlackSharp.Core','DiskInfoToolkit','HidSharp','LibreHardwareMonitorLib',
        'RAMSPDToolkit-NDD','System.Buffers','System.CodeDom','System.Memory','System.Numerics.Vectors',
        'System.Runtime.CompilerServices.Unsafe','System.Security.AccessControl',
        'System.Security.Principal.Windows','System.Threading.AccessControl') {
        $entries["sensors/$lib.dll"] = "$release\sensors\$lib.dll"
    }
    $assembly = [Reflection.AssemblyName]::GetAssemblyName($entries['sensors/LibreHardwareMonitorLib.dll'])
    if ($assembly.Version -ne [version]'0.9.6.0') { throw "Unexpected sensor assembly $assembly" }
    foreach ($file in 'TrafficMonitor.Sensors.exe','TrafficMonitor.Sensors.exe.config',
        'TrafficMonitor.Options.exe','zh-CN/TrafficMonitor.Options.resources.dll',
        'HardwareMonitor.ico','HardwareMonitor.zh-CN.ini','TrafficMonitorPlugins.LICENSE.txt') {
        $entries["sensors/$file"] = "$release\sensors\$file"
    }
    foreach ($file in 'README.md','MPL-2.0.txt','LibreHardwareMonitor.NOTICES.txt',
        'HidSharp.txt','dotnet-MIT.txt','windows-rs-MIT.txt') {
        $entries["licenses/$file"] = "$root\third_party\$file"
    }
}
foreach ($file in $entries.Values) {
    if (!(Test-Path -LiteralPath $file -PathType Leaf)) { throw "Missing file $file" }
}
$temp = "$zip.$([guid]::NewGuid().ToString('N')).partial"
$archive = [IO.Compression.ZipFile]::Open($temp, 'Create', [Text.Encoding]::UTF8)
try {
    foreach ($entry in $entries.GetEnumerator()) {
        [IO.Compression.ZipFileExtensions]::CreateEntryFromFile(
            $archive,$entry.Value,"$name/$($entry.Key)",'Optimal') | Out-Null
    }
    $stream = $archive.CreateEntry("$name/global_cfg.ini").Open()
    $writer = [IO.StreamWriter]::new($stream,[Text.UTF8Encoding]::new($true))
    try { $writer.WriteLine('[config]'); $writer.WriteLine('portable_mode = true') }
    finally { $writer.Dispose() }
} finally { $archive.Dispose() }
[IO.File]::Move($temp,$zip,$true)
Get-FileHash -LiteralPath $zip -Algorithm SHA256
