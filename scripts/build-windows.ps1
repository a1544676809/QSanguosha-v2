# 太阳神三国杀 Windows 构建脚本(MinGW)
#
# 用法:
#   .\scripts\build-windows.ps1                    # 默认构建 64 位(Release)
#   .\scripts\build-windows.ps1 -Arch x86          # 只构建 32 位
#   .\scripts\build-windows.ps1 -Arch Both         # 同时构建 32 + 64 位
#   .\scripts\build-windows.ps1 -Config Debug      # Debug
#   .\scripts\build-windows.ps1 -Clean             # 清 PCH 后重编
#   .\scripts\build-windows.ps1 -QtRoot C:\Qt      # 指定 Qt 安装根(默认读 $env:QT_ROOT)
#
# 期望 Qt 目录布局(Qt 5.14.2 是历史上最后一个提供 MinGW 32 位预编译包的版本):
#   <QtRoot>\5.14.2\mingw73_32\bin\qmake.exe
#   <QtRoot>\5.14.2\mingw73_64\bin\qmake.exe
#   <QtRoot>\Tools\mingw730_32\bin\mingw32-make.exe
#   <QtRoot>\Tools\mingw730_64\bin\mingw32-make.exe
#
# 其他 Qt 版本只要保留同样的子目录命名亦可。
#
# SWIG:Windows 上需手动下载 swigwin(https://www.swig.org/download.html),
# 解压后将 swig.exe 等放到仓库根的 tools\swig\(`.pro` 引用此路径)。
#
# FMOD/freetype 运行时 DLL 不在仓库内,部署时自行准备并随 exe 一起发布。

[CmdletBinding()]
param(
    [ValidateSet('Both','x64','x86')]
    [string]$Arch = 'x64',
    [ValidateSet('Debug','Release')]
    [string]$Config = 'Release',
    [string]$QtRoot = $env:QT_ROOT,
    [switch]$Clean
)

$ErrorActionPreference = 'Stop'

if (-not $QtRoot) {
    throw "未指定 Qt 安装根目录:请用 -QtRoot 参数或设置环境变量 QT_ROOT(例如 F:\Qt\Qt5.14.2)"
}
if (-not (Test-Path $QtRoot)) { throw "Qt 根目录不存在:$QtRoot" }

$RepoRoot   = Split-Path -Parent $PSScriptRoot
$lowerCfg   = $Config.ToLower()
$makefile   = "Makefile.$Config"

# SWIG 检查(Windows 上 .pro 引用 tools\swig\swig.exe)
$swigExe = Join-Path $RepoRoot 'tools\swig\swig.exe'
if (-not (Test-Path $swigExe)) {
    Write-Warning "未找到 $swigExe;请从 https://www.swig.org/download.html 下载 swigwin 并解压到 tools\swig\(否则首次 qmake 会失败)。"
}

function Build-Arch {
    param([string]$ArchName)

    if ($ArchName -eq 'x64') {
        $qtBin    = Join-Path $QtRoot '5.14.2\mingw73_64\bin'
        $mingwBin = Join-Path $QtRoot 'Tools\mingw730_64\bin'
        $buildDir = Join-Path $RepoRoot 'build_mingw_x64'
    } else {
        $qtBin    = Join-Path $QtRoot '5.14.2\mingw73_32\bin'
        $mingwBin = Join-Path $QtRoot 'Tools\mingw730_32\bin'
        $buildDir = Join-Path $RepoRoot 'build_mingw_x86'
    }

    if (-not (Test-Path $qtBin))    { throw "[$ArchName] Qt bin 不存在:$qtBin" }
    if (-not (Test-Path $mingwBin)) { throw "[$ArchName] MinGW bin 不存在:$mingwBin" }

    Write-Host ""
    Write-Host "========== Build $ArchName ($Config) ==========" -ForegroundColor Cyan
    Write-Host "Qt:     $qtBin"
    Write-Host "MinGW:  $mingwBin"
    Write-Host "Build:  $buildDir"

    if (-not (Test-Path $buildDir)) { New-Item -ItemType Directory -Path $buildDir | Out-Null }

    $jobs = $env:NUMBER_OF_PROCESSORS

    # 用进程级 PATH,避免污染父 shell;每个 arch 独立
    $env:Path = "$qtBin;$mingwBin;" + $env:Path

    Push-Location $buildDir
    try {
        $needQmake = $Clean -or (-not (Test-Path (Join-Path $buildDir $makefile)))
        if ($needQmake) {
            Write-Host "-- qmake --" -ForegroundColor Yellow
            & qmake (Join-Path $RepoRoot 'QSanguosha.pro') -spec win32-g++ "CONFIG+=$lowerCfg"
            if ($LASTEXITCODE -ne 0) { throw "[$ArchName] qmake 失败" }
        }

        if ($Clean) {
            $pch = Join-Path $buildDir "$lowerCfg\pch.h.gch"
            if (Test-Path $pch) { Remove-Item -Recurse -Force $pch }
        }

        Write-Host "-- make -j$jobs -f $makefile --" -ForegroundColor Yellow
        & mingw32-make "-j$jobs" -f $makefile
        if ($LASTEXITCODE -ne 0) { throw "[$ArchName] make 失败(退出码 $LASTEXITCODE)" }

        $exe = Join-Path $buildDir "$lowerCfg\QSanguosha.exe"
        if (Test-Path $exe) {
            $info = Get-Item $exe
            Write-Host ("[$ArchName] Built: {0:N0} bytes  {1}" -f $info.Length, $info.LastWriteTime) -ForegroundColor Green
        }
    }
    finally {
        Pop-Location
    }
}

$archs = if ($Arch -eq 'Both') { @('x86','x64') } else { @($Arch) }
foreach ($a in $archs) { Build-Arch $a }

Write-Host ""
Write-Host "完成。" -ForegroundColor Green
