#requires -Version 7.0
# The official installer permits redistribution without modification. Never run
# it at build time. To build offline, pre-populate the same pinned cache file.
[CmdletBinding()]
param([Parameter(Mandatory)][string]$OutputDir)
$ErrorActionPreference = 'Stop'
$cache = [IO.Directory]::CreateDirectory("$PSScriptRoot\..\artifacts\pawnio").FullName
$file = Join-Path $cache 'PawnIO_setup.exe'
$url = 'https://github.com/namazso/PawnIO.Setup/releases/download/2.2.0/PawnIO_setup.exe'
$sha256 = '1f519a22e47187f70a1379a48ca604981c4fcf694f4e65b734aaa74a9fba3032'
function Test-PawnIOInstaller([string]$Path) {
    if ((Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash -ne $sha256) {
        throw "Unexpected PawnIO 2.2.0 installer hash in $Path"
    }
    $signature = Get-AuthenticodeSignature -LiteralPath $Path
    if ($signature.Status -ne 'Valid') {
        throw "Untrusted PawnIO installer in $Path ($($signature.Status))"
    }
}
if (!(Test-Path -LiteralPath $file)) {
    $temp = Join-Path $cache "$([guid]::NewGuid().ToString('N')).exe"
    try {
        Invoke-WebRequest -Uri $url -OutFile $temp -TimeoutSec 120
        Test-PawnIOInstaller $temp
        [IO.File]::Move($temp, $file, $true)
    } finally { [IO.File]::Delete($temp) }
}
Test-PawnIOInstaller $file
$destination = Join-Path $OutputDir 'PawnIO_setup.exe'
Copy-Item -LiteralPath $file -Destination $destination -Force
Test-PawnIOInstaller $destination
