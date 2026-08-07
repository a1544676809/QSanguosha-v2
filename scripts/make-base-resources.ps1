# Build mobile base-resources.zip (separate game data from .app/.apk).
#
# Usage:
#   powershell -ExecutionPolicy Bypass -File scripts\make-base-resources.ps1
#     [-Source <resource dir, default ..\run-x64>] [-Out <zip, default ..\base-resources.zip>]
#
# Zip root is the resource directories directly (image/audio/font/lua/...).
# Player drops it into the writable data root; BaseResource::ensure() unzips on first run.
param(
    [string]$Source = "",
    [string]$Out = ""
)

$ErrorActionPreference = 'Stop'
if (-not $Source) { $Source = Join-Path (Split-Path $PSScriptRoot -Parent) 'run-x64' }
if (-not $Out)    { $Out    = Join-Path (Split-Path $PSScriptRoot -Parent) 'base-resources.zip' }
$src = [System.IO.Path]::GetFullPath($Source)
if (-not (Test-Path $src)) { throw "source dir not found: $src" }

# Runtime data dirs (kept in sync with the old iOS .app bundle list);
# excludes DLLs / Qt plugins / platform executables.
$dirs = @(
    'image', 'audio', 'font', 'lua', 'extensions', 'lang', 'qss',
    'skins', 'scenarios', 'etc', 'diy', 'ui-script', 'manual', 'resource'
)
$files = @('config.ini', 'sanguosha.qm', 'qt_zh_CN.qm')

$staging = Join-Path ([System.IO.Path]::GetTempPath()) ("base-resources-$PID")
if (Test-Path $staging) { Remove-Item $staging -Recurse -Force }
New-Item -ItemType Directory $staging | Out-Null

foreach ($d in $dirs) {
    $from = Join-Path $src $d
    if (Test-Path $from) { Copy-Item $from (Join-Path $staging $d) -Recurse -Force }
    else { Write-Warning "missing resource dir: $d" }
}
foreach ($f in $files) {
    $from = Join-Path $src $f
    if (Test-Path $from) { Copy-Item $from (Join-Path $staging $f) -Force }
    else { Write-Warning "missing resource file: $f" }
}

# Drop any addon cache to keep it lean and preserve extract-on-update semantics.
if (Test-Path (Join-Path $staging 'addons')) { Remove-Item (Join-Path $staging 'addons') -Recurse -Force }

$outFull = [System.IO.Path]::GetFullPath($Out)
$outDir = Split-Path $outFull
if (-not (Test-Path $outDir)) { New-Item -ItemType Directory $outDir | Out-Null }
Compress-Archive -Path (Join-Path $staging '*') -DestinationPath $outFull -CompressionLevel Optimal -Force
Remove-Item $staging -Recurse -Force
$mb = [math]::Round((Get-Item $outFull).Length / 1MB, 1)
Write-Host "base-resources.zip created: $outFull ($mb MB)"