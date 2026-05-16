# 太阳神三国杀 崩溃报告解包工具
#
# 解包用户发来的崩溃报告 zip(由游戏内 crashreporter.exe 生成,文件名形如
# crash-<时间戳>.zip),摊开内容、打印崩溃摘要,并尽量自动符号化崩溃地址 ——
# 把 0x... 地址翻译成函数名 + 源文件:行号,开发者无需手动跑 addr2line。
#
# 用法:
#   .\scripts\unpack-crash.ps1 <crash-xxx.zip>
#   .\scripts\unpack-crash.ps1 <crash-xxx.zip> -OutDir <目标目录>
#
# crash zip 内含(崩溃报告只打包必要文件):
#   *.dmp                     minidump —— 核心崩溃现场
#   *.txt                     崩溃摘要 —— 版本 / build id / 崩溃地址 / 玩家阶段等
#   record.txt                出事对局的录像(可能没有)
#   crash-report-readme.txt   给开发者的排查说明
#
# 自动符号化需要与该版本对应的符号文件 QSanguosha-<buildid>.debug.zip。脚本会在
# 崩溃 zip 所在目录,以及脚本所在 / 其上级 / 当前工作目录下的 dmp\(release 发行
# 目录的符号位置)与 build_mingw_x64\symbols\、build_mingw_x86\symbols\(源代码
# 仓库的符号位置)逐一查找 —— 同时兼容脚本放在源码仓库或 release 发行目录两种
# 情况。都找不到就跳过符号化、只打印摘要,此时可向发来 crash zip 的玩家索取他
# 游戏目录 dmp\ 里的 QSanguosha-*.debug.zip。

[CmdletBinding()]
param(
    [Parameter(Mandatory)]
    [string]$ZipPath,
    [string]$OutDir
)

$ErrorActionPreference = 'Stop'

# 符号 / 工具的搜索基准目录:脚本所在目录、其上级(脚本位于 scripts\ 子目录时即
# 仓库或发行根)、当前工作目录 —— 同时覆盖「源代码仓库」与「release 发行目录」。
$SearchBases = @(
    $PSScriptRoot
    (Split-Path $PSScriptRoot -Parent)
    $PWD.Path
) | Where-Object { $_ } | Select-Object -Unique

# 找 addr2line:先看 PATH,再按各基准目录下 build-config.ini 的 QtRoot 找 MinGW 工具链。
function Find-Addr2line {
    $cmd = Get-Command addr2line -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }

    foreach ($base in $SearchBases) {
        $cfg = Join-Path $base 'build-config.ini'
        if (-not (Test-Path -LiteralPath $cfg)) { continue }
        $qtRoot = Get-Content -LiteralPath $cfg |
                  Where-Object { $_ -match '^\s*QtRoot\s*=' } |
                  ForEach-Object { ($_ -split '=', 2)[1].Trim() } |
                  Select-Object -First 1
        if (-not $qtRoot) { continue }
        foreach ($mw in 'mingw730_64', 'mingw730_32') {
            $a = Join-Path $qtRoot "Tools\$mw\bin\addr2line.exe"
            if (Test-Path -LiteralPath $a) { return $a }
        }
    }
    return $null
}

# 按 build id 找符号 zip QSanguosha-<id>.debug.zip,返回首个命中的绝对路径。
function Find-SymbolZip {
    param([string]$BuildId, [string]$CrashZip, [string]$UnpackDir)
    $name = "QSanguosha-$BuildId.debug.zip"

    $candidates = New-Object System.Collections.Generic.List[string]
    # 1. 崩溃 zip 所在目录 —— 玩家把 dmp\ 里的崩溃包发来,符号就在旁边。
    $candidates.Add((Join-Path (Split-Path $CrashZip -Parent) $name))
    # 2. 各基准目录下的 dmp\(release 发行目录)与 build_mingw_x*\symbols\(源码仓库)。
    foreach ($base in $SearchBases) {
        $candidates.Add((Join-Path $base "dmp\$name"))
        $candidates.Add((Join-Path $base "build_mingw_x64\symbols\$name"))
        $candidates.Add((Join-Path $base "build_mingw_x86\symbols\$name"))
    }
    # 3. 解包目录本身(兼容老格式:符号曾内嵌进 crash zip)。
    $candidates.Add((Join-Path $UnpackDir $name))

    foreach ($c in $candidates) {
        if (Test-Path -LiteralPath $c) { return (Resolve-Path -LiteralPath $c).Path }
    }
    return $null
}

# ---- 定位并解包 crash zip ----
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
    Write-Host ("  {0,-44} {1,12:N0} 字节" -f $f.Name, $f.Length)
}

# ---- 打印崩溃摘要,并解析自动符号化要用的字段 ----
$txt = Get-ChildItem -LiteralPath $OutDir -Filter '*.txt' -File |
       Where-Object { $_.Name -ne 'record.txt' -and $_.Name -ne 'crash-report-readme.txt' } |
       Select-Object -First 1

$buildId = $null; $symAddr = $null; $crashMod = $null
if ($txt) {
    Write-Host ""
    Write-Host "== 崩溃摘要($($txt.Name))==" -ForegroundColor Cyan
    foreach ($line in (Get-Content -LiteralPath $txt.FullName)) { Write-Host "  $line" }

    $raw = Get-Content -LiteralPath $txt.FullName -Raw
    if ($raw -match 'Build ID:\s*([0-9A-Za-z]+)')     { $buildId  = $Matches[1] }
    if ($raw -match '符号化地址:\s*(0x[0-9A-Fa-f]+)')  { $symAddr  = $Matches[1] }
    if ($raw -match '崩溃模块:\s*(\S+)')               { $crashMod = $Matches[1] }
}

# ---- 自动符号化崩溃地址 ----
Write-Host ""
if (-not $txt) {
    Write-Host "没有崩溃摘要 txt,跳过自动符号化。" -ForegroundColor Yellow
} elseif (-not ($buildId -and $symAddr)) {
    Write-Host "摘要里缺 build id 或符号化地址,跳过自动符号化。" -ForegroundColor DarkGray
} elseif ($crashMod -and $crashMod -ne 'QSanguosha.exe') {
    Write-Host "崩溃发生在 $crashMod(非 QSanguosha.exe),无对应符号,跳过自动符号化。" -ForegroundColor Yellow
} else {
    $symZip = Find-SymbolZip -BuildId $buildId -CrashZip $zip -UnpackDir $OutDir
    $a2l    = Find-Addr2line
    if (-not $symZip) {
        Write-Host "没找到符号文件 QSanguosha-$buildId.debug.zip,无法自动符号化。" -ForegroundColor Yellow
        Write-Host "  本机看 build_mingw_x64\symbols\;否则向发包玩家要他游戏目录 dmp\ 里的那份。" -ForegroundColor DarkGray
    } elseif (-not $a2l) {
        Write-Host "找到符号文件,但没找到 addr2line(MinGW 工具链),无法自动符号化。" -ForegroundColor Yellow
        Write-Host "  符号文件:$symZip" -ForegroundColor DarkGray
    } else {
        $symDir = Join-Path $OutDir 'symbols'
        Expand-Archive -LiteralPath $symZip -DestinationPath $symDir -Force
        $debug = Get-ChildItem -LiteralPath $symDir -Filter '*.debug' -File | Select-Object -First 1
        if (-not $debug) {
            Write-Host "符号包里没有 .debug 文件:$symZip" -ForegroundColor Yellow
        } else {
            Write-Host "== 自动符号化(addr2line @ $symAddr)==" -ForegroundColor Cyan
            Write-Host "  符号文件:$($debug.Name)(取自 $symZip)" -ForegroundColor DarkGray
            # addr2line -f -C -i:函数名 + 源文件:行号,展开内联帧;每帧两行一组。
            $lines = @(& $a2l -e $debug.FullName -f -C -i $symAddr 2>&1)
            for ($i = 0; $i -lt $lines.Count; $i += 2) {
                $func = $lines[$i]
                $loc  = if ($i + 1 -lt $lines.Count) { $lines[$i + 1] } else { '' }
                Write-Host ("  {0}" -f $func) -ForegroundColor Green
                if ($loc) { Write-Host ("    {0}" -f $loc) -ForegroundColor Gray }
            }
        }
    }
}

# ---- 打印录像尾部(崩溃前最后若干条,看出事时玩家在做什么)----
$record = Get-ChildItem -LiteralPath $OutDir -Filter 'record.txt' -File | Select-Object -First 1
if ($record) {
    $tail = @(Get-Content -LiteralPath $record.FullName -Tail 10)
    Write-Host ""
    Write-Host "== 录像尾部(record.txt 最后 $($tail.Count) 行)==" -ForegroundColor Cyan
    foreach ($line in $tail) { Write-Host "  $line" }
}

# ---- minidump 提示 ----
$dmp = Get-ChildItem -LiteralPath $OutDir -Filter '*.dmp' -File | Select-Object -First 1
if ($dmp) {
    Write-Host ""
    Write-Host "minidump:$($dmp.FullName)" -ForegroundColor Cyan
    Write-Host "  上面只符号化了崩溃指令地址。要完整调用栈,用 WinDbg 打开 dmp," -ForegroundColor DarkGray
    Write-Host "  对栈里每个「模块+偏移」逐个 addr2line。" -ForegroundColor DarkGray
} else {
    Write-Host ""
    Write-Host "警告:zip 里没有 .dmp,可能不是崩溃报告或已损坏。" -ForegroundColor Yellow
}
