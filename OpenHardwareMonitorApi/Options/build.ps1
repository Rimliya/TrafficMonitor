param([Parameter(Mandatory)][string]$OutputDir, [string]$Sources, [ValidateSet('x64','x86')][string]$Arch = 'x64')
$ErrorActionPreference='Stop'
$root=(Resolve-Path "$PSScriptRoot\..\..").Path
if (!$Sources) { $Sources="$root\artifacts\plugin-src" }
$ref='6e16f66572df917f6bb34356c605d4133cf9697c'
if (!(Test-Path "$Sources\.git")) {
    git clone --no-checkout --filter=blob:none --sparse https://github.com/zhongyang219/TrafficMonitorPlugins.git $Sources
    if ($LASTEXITCODE) { throw 'Could not get the upstream settings UI' }
    git -C $Sources sparse-checkout set Plugins/HardwareMonitor utilities
    if ($LASTEXITCODE) { throw 'Could not select the settings sources' }
    git -C $Sources checkout --detach $ref
    if ($LASTEXITCODE) { throw 'Could not check out the pinned settings sources' }
}
$Sources = (Resolve-Path -LiteralPath $Sources).Path
if ((git -C $Sources rev-parse HEAD) -ne $ref) { throw 'Unexpected upstream version' }
git -C $Sources diff --quiet HEAD -- LICENSE Plugins/HardwareMonitor utilities
if ($LASTEXITCODE) { throw 'Unexpected changes to upstream sources' }
$src="$Sources\Plugins\HardwareMonitor"
$util="$Sources\utilities"
$out=(Resolve-Path $OutputDir).Path
$work="$root\artifacts\options-$Arch"
$tools="${env:ProgramFiles(x86)}\Microsoft SDKs\Windows\v10.0A\bin\NETFX 4.8 Tools"
$fx="${env:ProgramFiles(x86)}\Windows Kits\NETFXSDK\4.8\Lib\um\$Arch"
New-Item -ItemType Directory -Force "$out\zh-CN",$work | Out-Null
Copy-Item "$Sources\LICENSE" "$out\TrafficMonitorPlugins.LICENSE.txt"
Copy-Item "$src\res\logo.ico" "$out\HardwareMonitor.ico"
[xml]$labels=Get-Content -LiteralPath "$src\resource.zh-CN.resx" -Raw -Encoding UTF8
$lines=@('[labels]') + @($labels.root.data | Where-Object { !$_.type -and $_.value -is [string] -and $_.value -notmatch "[\r\n]" } | ForEach-Object { "$($_.name) = $($_.value)" })
[IO.File]::WriteAllLines("$out\HardwareMonitor.zh-CN.ini",[string[]]$lines,[Text.UTF8Encoding]::new($true))
Push-Location $work
try {
    $base=@()
    $zh=@()
    foreach ($name in 'resource','SettingsForm','HardwareInfoForm') {
        foreach ($lang in '','.zh-CN') {
            $res="HardwareMonitor.$name$lang.resources"
            & "$tools\resgen.exe" /useSourcePath "$src\$name$lang.resx" $res | Out-Null
            if ($LASTEXITCODE) { throw "resgen $res" }
            if ($lang) { $zh+="/embed:$res" } else { $base+="/ASSEMBLYRESOURCE:$res" }
        }
    }
    $env:_CL_=''
    $env:_LINK_=''
    $env:CL=''
    $flags=@('/nologo','/MD','/DUNICODE','/D_UNICODE','/std:c++17',"/I$root\include","/I$src","/I$Sources\Plugins")
    & cl.exe @flags /c /EHsc /FoUtilCommon.obj "$util\Common.cpp"
    if ($LASTEXITCODE) { throw 'Utilities' }
    & cl.exe @flags /c /EHsc "$util\IniHelper.cpp" "$util\Variant.cpp"
    if ($LASTEXITCODE) { throw 'INI utilities' }
    $cppFiles=@('Common','CommonData','HardwareInfoForm','HardwareMonitor','HardwareMonitorHelper','HardwareMonitorItem','SettingsForm','UpdateVisitor') | ForEach-Object { "$src\$_.cpp" }
    & cl.exe @flags /clr /EHa /FU"System.dll" /FU"System.Data.dll" /FU"System.Xml.dll" /FU"System.Drawing.dll" /FU"System.Windows.Forms.dll" "/FU$out\LibreHardwareMonitorLib.dll" "/FU$out\TrafficMonitor.Sensors.exe" @cppFiles "$PSScriptRoot\Options.cpp" UtilCommon.obj IniHelper.obj Variant.obj "/Fe$out\TrafficMonitor.Options.exe" /link "/LIBPATH:$fx" /SUBSYSTEM:CONSOLE /IMPLIB:Options.lib @base
    if ($LASTEXITCODE) { throw 'Options host' }
    & "$tools\al.exe" /nologo /culture:zh-CN "/template:$out\TrafficMonitor.Options.exe" "/out:$out\zh-CN\TrafficMonitor.Options.resources.dll" @zh
    if ($LASTEXITCODE) { throw 'Satellite resources' }
} finally { Pop-Location }
