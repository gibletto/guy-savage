[CmdletBinding()]
param(
    [string]$Executable = '',
    [string]$Assets = 'build/assets',
    [switch]$Raiden,
    [switch]$NoNightmare
)
$ErrorActionPreference = 'Stop'
# build.ps1 writes one build directory, so no path is needed to
# find the executable; -Executable still wins when it is given.
if (-not $Executable) { $Executable = 'build/x64/Release/guy-savage.exe' }
$exePath = if ([IO.Path]::IsPathRooted($Executable)) { $Executable } else {
    Join-Path $PSScriptRoot $Executable
}
if (-not (Test-Path -LiteralPath $exePath)) {
    throw "No executable at '$exePath'; run build.ps1 first."
}
$assetPath = if ([IO.Path]::IsPathRooted($Assets)) { $Assets } else {
    Join-Path $PSScriptRoot $Assets
}
$assetPath = (Resolve-Path -LiteralPath $assetPath).Path
if (-not (Test-Path -LiteralPath (Join-Path $assetPath 'manifest.json'))) {
    throw 'Prepare assets with tools/prepare_assets.py first'
}
$previous = [Environment]::GetEnvironmentVariable('GUY_SAVAGE_DATA_ROOT', 'Process')
try {
    [Environment]::SetEnvironmentVariable('GUY_SAVAGE_DATA_ROOT', $assetPath, 'Process')
    $gameArguments = @()
    if ($Raiden) { $gameArguments += '--raiden' }
    if ($NoNightmare) { $gameArguments += '--no-nightmare' }
    & $exePath @gameArguments
    if ($LASTEXITCODE -ne 0) { throw "Game exited with code $LASTEXITCODE" }
} finally {
    [Environment]::SetEnvironmentVariable('GUY_SAVAGE_DATA_ROOT', $previous, 'Process')
}
