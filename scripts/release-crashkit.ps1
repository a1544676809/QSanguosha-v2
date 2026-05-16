# release-crashkit.ps1
#
# 发布"崩溃报告套件":
#   1. 构建并部署 crashreporter.exe(崩溃报告 helper)
#   2.(-Symbols)从带 -g1 调试信息的 Release 构建产物拆出符号文件,
#      压成 zip 放进发行包 symbols/,并 strip 部署目录里的 exe
#
# 本脚本不写死任何本机路径 —— 所有路径由参数传入,供本地的发布脚本
# (如 build-and-deploy.ps1)或 CI 调用。
#
# crash handler 整体设计见 docs/specs/2026-05-15-crash-handler-design.md。
#
# 手动调用示例:
#   .\scripts\release-crashkit.ps1 `
#       -RepoRoot  F:\Projects\QSanguosha-v2 `
#       -DeployDir e:\games\QSanguosha-local `
#       -MingwBin  F:\Qt\Qt5.14.2\Tools\mingw730_64\bin `
#       -QtBin     F:\Qt\Qt5.14.2\5.14.2\mingw73_64\bin `
#       -BuildExe  F:\Projects\QSanguosha-v2\build_mingw_x64\release\QSanguosha.exe `
#       -Symbols

[CmdletBinding()]
param(
    # 仓库根目录(用于定位 crashreporter/ 工程、跑 git 取 build id)
    [Parameter(Mandatory)][string]$RepoRoot,
    # 部署目录:crashreporter.exe 拷到这里,symbols/ 也建在这里
    [Parameter(Mandatory)][string]$DeployDir,
    # MinGW bin 目录(含 mingw32-make / objcopy / strip)
    [Parameter(Mandatory)][string]$MingwBin,
    # Qt bin 目录(含 qmake)
    [Parameter(Mandatory)][string]$QtBin,
    # 带 -g1 的 Release 构建产物 QSanguosha.exe;仅 -Symbols 时需要
    [string]$BuildExe,
    # 加此开关则拆符号:objcopy 拆 .debug → zip 进 symbols/,并 strip 部署的 exe
    [switch]$Symbols
)

$ErrorActionPreference = 'Stop'

if (-not (Test-Path $MingwBin))  { throw "MinGW bin 不存在: $MingwBin" }
if (-not (Test-Path $QtBin))     { throw "Qt bin 不存在: $QtBin" }
if (-not (Test-Path $DeployDir)) { throw "部署目录不存在: $DeployDir" }

$env:Path = "$QtBin;$MingwBin;" + $env:Path

# ---- 1. 构建并部署 crashreporter.exe ----
$reporterDir = Join-Path $RepoRoot 'crashreporter'
$reporterPro = Join-Path $reporterDir 'crashreporter.pro'
if (-not (Test-Path $reporterPro)) { throw "找不到 crashreporter.pro: $reporterPro" }

Write-Host "== 构建 crashreporter ==" -ForegroundColor Cyan
Push-Location $reporterDir
try {
    # 陈旧的 .qmake.stash 偶尔会让 qmake 误报 license 检查失败,先清掉
    Remove-Item .qmake.stash -ErrorAction SilentlyContinue
    & qmake crashreporter.pro -spec win32-g++
    if ($LASTEXITCODE -ne 0) { throw "crashreporter qmake 失败" }
    & mingw32-make -f Makefile.Release
    if ($LASTEXITCODE -ne 0) { throw "crashreporter make 失败" }
} finally { Pop-Location }

$reporterExe = Join-Path $reporterDir 'bin\crashreporter.exe'
if (-not (Test-Path $reporterExe)) { throw "crashreporter.exe 未生成: $reporterExe" }
Copy-Item $reporterExe (Join-Path $DeployDir 'crashreporter.exe') -Force
Write-Host "已部署 -> crashreporter.exe" -ForegroundColor Green

# ---- 2. 拆符号(仅 -Symbols)----
if ($Symbols) {
    if (-not $BuildExe)             { throw "-Symbols 需要 -BuildExe 指向带 -g1 的构建产物" }
    if (-not (Test-Path $BuildExe)) { throw "构建产物不存在: $BuildExe" }

    $objcopy = Join-Path $MingwBin 'objcopy.exe'
    $strip   = Join-Path $MingwBin 'strip.exe'

    # build id 必须与 exe 里烘进去的 QSG_BUILD_ID 完全一致 —— 崩溃时
    # crashreporter 按 exe 的 build id 去 symbols/ 找符号 zip,对不上就
    # 拿不到符号。故直接从生成该 exe 的 Makefile 读,而非独立跑
    # git rev-parse(后者会因 qmake 未在当前 HEAD 重跑而与 exe 漂移)。
    $buildDir = Split-Path (Split-Path $BuildExe -Parent) -Parent
    $makefile = Join-Path $buildDir 'Makefile.Release'
    if (-not (Test-Path $makefile)) { throw "找不到 Makefile.Release: $makefile" }
    $m = Select-String -Path $makefile -Pattern 'QSG_BUILD_ID=\\"([0-9A-Za-z]+)\\"' |
         Select-Object -First 1
    if (-not $m) { throw "Makefile 里未找到 QSG_BUILD_ID" }
    $buildId = $m.Matches[0].Groups[1].Value

    $symDir = Join-Path $DeployDir 'symbols'
    if (-not (Test-Path $symDir)) { New-Item -ItemType Directory -Path $symDir | Out-Null }

    $debugFile = Join-Path $symDir "QSanguosha-$buildId.debug"
    $zipFile   = Join-Path $symDir "QSanguosha-$buildId.debug.zip"
    $deployExe = Join-Path $DeployDir 'QSanguosha.exe'

    Write-Host "== 拆符号 (build $buildId) ==" -ForegroundColor Cyan
    & $objcopy --only-keep-debug $BuildExe $debugFile
    if ($LASTEXITCODE -ne 0) { throw "objcopy 拆符号失败" }
    if (Test-Path $zipFile) { Remove-Item $zipFile -Force }
    Compress-Archive -Path $debugFile -DestinationPath $zipFile -CompressionLevel Optimal
    Remove-Item $debugFile -Force

    # strip 部署目录里的 exe —— 发行包发的是 stripped exe,符号单独在 symbols/。
    # crashreporter 崩溃时会把对应 build 的符号 zip 一并打进崩溃报告。
    if (Test-Path $deployExe) {
        & $strip --strip-all $deployExe
        if ($LASTEXITCODE -ne 0) { throw "strip 失败" }
    }
    Write-Host "符号已打包: $zipFile" -ForegroundColor Green
}
