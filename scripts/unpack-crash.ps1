# 太阳神三国杀 崩溃报告解包工具
#
# 解包用户发来的崩溃报告 zip(由游戏内 crashreporter.exe 生成,文件名形如
# crash-<时间戳>.zip),把内容摊开并打印崩溃摘要,方便开发者排查。
#
# 用法:
#   .\scripts\unpack-crash.ps1 <crash-xxx.zip>
#   .\scripts\unpack-crash.ps1 <crash-xxx.zip> -OutDir <目标目录>
#
# crash zip 内含(崩溃报告只打包必要文件):
#   *.dmp        minidump —— 核心崩溃现场
#   *.txt        崩溃摘要 —— 版本 / build id / 调用栈线索 / 玩家阶段等,纯文本可直接读
#   record.txt   出事对局的录像(可能没有)
#
# 符号**不在** zip 里。符号化:按摘要 txt 里的 build id,找你留存的
# build_mingw_x64\symbols\QSanguosha-<buildid>.debug.zip 配对分析(addr2line 等)。

[CmdletBinding()]
param(
    [Parameter(Mandatory)]
    [string]$ZipPath,
    [string]$OutDir
)

$ErrorActionPreference = 'Stop'

if (-not (Test-Path -LiteralPath $ZipPath)) { throw "找不到崩溃报告 zip:$ZipPath" }
$zip = (Resolve-Path -LiteralPath $ZipPath).Path

if (-not $OutDir) {
    $OutDir = Join-Path (Split-Path $zip -Parent) ([System.IO.Path]::GetFileNameWithoutExtension($zip))
}
if (Test-Path -LiteralPath $OutDir) {
    Write-Host "目标目录已存在,覆盖解包:$OutDir" -ForegroundColor Yellow
} else {
    New-Item -ItemType Directory -Path $OutDir -Force | Out-Null
}

Expand-Archive -LiteralPath $zip -DestinationPath $OutDir -Force

# 兼容老格式:早期崩溃报告会把符号 .debug.zip 也塞进来,遇到就一并解出。
foreach ($nested in (Get-ChildItem -LiteralPath $OutDir -Filter '*.debug.zip' -File)) {
    Expand-Archive -LiteralPath $nested.FullName -DestinationPath $OutDir -Force
    Write-Host "已解出内嵌符号包:$($nested.Name)" -ForegroundColor DarkGray
}

Write-Host ""
Write-Host "== 解包完成:$OutDir ==" -ForegroundColor Green
foreach ($f in (Get-ChildItem -LiteralPath $OutDir -File)) {
    Write-Host ("  {0,-36} {1,12:N0} 字节" -f $f.Name, $f.Length)
}

# 打印崩溃摘要 txt(排除录像 record.txt)。
$txt = Get-ChildItem -LiteralPath $OutDir -Filter '*.txt' -File |
       Where-Object { $_.Name -ne 'record.txt' } | Select-Object -First 1
if ($txt) {
    Write-Host ""
    Write-Host "== 崩溃摘要($($txt.Name))==" -ForegroundColor Cyan
    foreach ($line in (Get-Content -LiteralPath $txt.FullName)) { Write-Host "  $line" }
}

$dmp = Get-ChildItem -LiteralPath $OutDir -Filter '*.dmp' -File | Select-Object -First 1
if ($dmp) {
    Write-Host ""
    Write-Host "minidump:$($dmp.FullName)" -ForegroundColor Cyan
    Write-Host "符号化:按上面摘要里的 build id 找 build_mingw_x64\symbols\QSanguosha-<id>.debug.zip 配对分析。" -ForegroundColor DarkGray
} else {
    Write-Host ""
    Write-Host "警告:zip 里没有 .dmp,可能不是崩溃报告或已损坏。" -ForegroundColor Yellow
}
