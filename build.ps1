[CmdletBinding()]
param(
    [string]$GameData = '',
    [ValidateSet('Release', 'RelWithDebInfo')][string]$Configuration = 'Release',
    [string]$BuildDirectory = '',
    [string]$SdlSource = '',
    [string]$CMake = '',
    [string]$Package = '',
    [string]$PackageData = '',
    [string]$GameplayAssets = '',
    [switch]$Diagnostics,
    [switch]$Zip
)
$ErrorActionPreference = 'Stop'
$sourceRoot = $PSScriptRoot
if (-not $BuildDirectory) { $BuildDirectory = 'build/x64' }
$buildRoot = if ([IO.Path]::IsPathRooted($BuildDirectory)) { $BuildDirectory } else {
    Join-Path $sourceRoot $BuildDirectory
}
if (-not $CMake) {
    # A devkitPro/MSYS2 cmake.exe earlier on PATH has no Visual Studio
    # generator; prefer the standalone Kitware install when present.
    $standaloneCMake = Join-Path $env:ProgramFiles 'CMake\bin\cmake.exe'
    $CMake = if (Test-Path -LiteralPath $standaloneCMake) { $standaloneCMake } else { 'cmake' }
}
# The gameplay scenarios read the traces a diagnostics build writes, so
# -GameplayAssets implies -Diagnostics rather than registering tests that
# would then have nothing to compare.
if ($GameplayAssets) { $Diagnostics = $true }
$arguments = @('-S', $sourceRoot, '-B', $buildRoot, '-G', 'Visual Studio 17 2022',
    '-A', 'x64', "-DGS_ENABLE_DIAGNOSTICS=$(if ($Diagnostics) { 'ON' } else { 'OFF' })")
if ($GameData) { $arguments += "-DGS_GAME_DATA=$((Resolve-Path -LiteralPath $GameData).Path)" }
if ($SdlSource) { $arguments += "-DGS_SDL_SOURCE=$((Resolve-Path -LiteralPath $SdlSource).Path)" }
if ($PackageData) { $arguments += "-DGS_PACKAGE_DATA=$((Resolve-Path -LiteralPath $PackageData).Path)" }
if ($GameplayAssets) {
    $arguments += "-DGS_GAMEPLAY_ASSETS=$((Resolve-Path -LiteralPath $GameplayAssets).Path)"
}
& $CMake @arguments
if ($LASTEXITCODE -ne 0) { throw 'CMake configuration failed' }
& $CMake --build $buildRoot --config $Configuration --parallel
if ($LASTEXITCODE -ne 0) { throw 'Build failed' }
Write-Host "Executable: $(Join-Path $buildRoot "$Configuration/guy-savage.exe")"

# -Package writes the shipping layout: the executable, the MSVC runtime DLLs,
# licenses, shaders and - with -PackageData - the prepared assets as data/.
if ($Package) {
    $packageRoot = if ([IO.Path]::IsPathRooted($Package)) { $Package } else {
        Join-Path $sourceRoot $Package
    }
    & $CMake --install $buildRoot --config $Configuration --prefix $packageRoot
    if ($LASTEXITCODE -ne 0) { throw 'Install failed' }
    Write-Host "Package: $packageRoot"
    if (-not $PackageData) {
        Write-Host 'No -PackageData given: copy a prepared asset tree into the package as data\.'
    }
}
if ($Zip) {
    $cpack = Join-Path (Split-Path -Parent $CMake) 'cpack.exe'
    if (-not (Test-Path -LiteralPath $cpack)) { $cpack = 'cpack' }
    & $cpack --config (Join-Path $buildRoot 'CPackConfig.cmake') -C $Configuration -B $buildRoot
    if ($LASTEXITCODE -ne 0) { throw 'Packaging failed' }
    Get-ChildItem -LiteralPath $buildRoot -Filter 'guy-savage-*.zip' |
        ForEach-Object { Write-Host "Archive: $($_.FullName)" }
}
