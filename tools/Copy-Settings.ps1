# Copy data into a new portable installation, without starting either program.
[CmdletBinding(SupportsShouldProcess)]
param([Parameter(Mandatory, Position=0)][string]$From)
$ErrorActionPreference = 'Stop'
$source = (Resolve-Path -LiteralPath $From).Path
$target = $PSScriptRoot
if (!(Test-Path -LiteralPath "$target\TrafficMonitor.exe" -PathType Leaf) -or
    !(Test-Path -LiteralPath "$target\global_cfg.ini" -PathType Leaf) -or
    !(Select-String -LiteralPath "$target\global_cfg.ini" -Pattern '^\s*portable_mode\s*=\s*(true|1)\s*$' -Quiet)) {
    throw 'Run this copy of the script from the extracted portable package.'
}
if (!(Test-Path -LiteralPath "$source\config.ini" -PathType Leaf)) {
    throw 'Choose the folder with the original config.ini.'
}
$data = @('config.ini', 'history_traffic.dat', 'plugins\HardwareMonitor.ini') |
    Where-Object { Test-Path -LiteralPath (Join-Path $source $_) -PathType Leaf }
foreach ($file in $data) {
    $dest = Join-Path $target $file
    if (Test-Path -LiteralPath $dest) { throw "Already exists. No settings copied. $dest" }
}
foreach ($file in $data) {
    $dest = Join-Path $target $file
    if ($PSCmdlet.ShouldProcess($dest,'Copy settings')) {
        [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($dest)) | Out-Null
        [IO.File]::Copy((Join-Path $source $file),$dest,$false)
        Write-Output $file
    }
}
