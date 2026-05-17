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
# 仓库或发行根)、当前工作目录,以及主 worktree 根(linked worktree 里 build-config.ini
# 只存在于主 worktree;通过 git --git-common-dir 解析)—— 同时覆盖「源代码仓库」「linked
# worktree」与「release 发行目录」。
$BaseList = New-Object System.Collections.Generic.List[string]
$BaseList.Add($PSScriptRoot) | Out-Null
$BaseList.Add((Split-Path $PSScriptRoot -Parent)) | Out-Null
$BaseList.Add($PWD.Path) | Out-Null
$repoRoot = (& git -C $PSScriptRoot rev-parse --show-toplevel 2>$null)
if ($LASTEXITCODE -eq 0 -and $repoRoot) {
    $commonGitDir = (& git -C $repoRoot rev-parse --git-common-dir 2>$null)
    if ($LASTEXITCODE -eq 0 -and $commonGitDir) {
        if (-not [System.IO.Path]::IsPathRooted($commonGitDir)) {
            $commonGitDir = Join-Path $repoRoot $commonGitDir
        }
        $mainRoot = Split-Path -Parent (Resolve-Path $commonGitDir).Path
        if ($mainRoot) { $BaseList.Add($mainRoot) | Out-Null }
    }
}
$SearchBases = $BaseList | Where-Object { $_ } | Select-Object -Unique

# 收集所有候选 MinGW bin 目录:先 build-config.ini 的 Qt6MingwBin(Qt6 显式给的完整路径),
# 再按 QtRoot 扫 Tools\mingw*\bin\(Qt5 老布局或新版扫描),最后兜底硬编码两个老 Qt5 工具链名。
function Get-MingwBinCandidates {
    $bins = New-Object System.Collections.Generic.List[string]
    foreach ($base in $SearchBases) {
        $cfg = Join-Path $base 'build-config.ini'
        if (-not (Test-Path -LiteralPath $cfg)) { continue }
        $lines = Get-Content -LiteralPath $cfg
        # Qt6 配置直接给 bin 完整路径,优先用。
        $qt6Bin = $lines | Where-Object { $_ -match '^\s*Qt6MingwBin\s*=' } |
                  ForEach-Object { ($_ -split '=', 2)[1].Trim() } |
                  Select-Object -First 1
        if ($qt6Bin) { $bins.Add($qt6Bin) }
        # Qt5 / 老布局:QtRoot\Tools\mingw*\bin\,扫所有 mingw* 子目录(版本无关)。
        $qtRoot = $lines | Where-Object { $_ -match '^\s*QtRoot\s*=' } |
                  ForEach-Object { ($_ -split '=', 2)[1].Trim() } |
                  Select-Object -First 1
        if ($qtRoot) {
            $toolsDir = Join-Path $qtRoot 'Tools'
            if (Test-Path -LiteralPath $toolsDir) {
                Get-ChildItem -LiteralPath $toolsDir -Directory -Filter 'mingw*' -ErrorAction SilentlyContinue |
                    ForEach-Object { $bins.Add((Join-Path $_.FullName 'bin')) }
            }
        }
    }
    return $bins | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -Unique
}

# 找 addr2line:先看 PATH,再按 MinGW 候选目录找。
function Find-Addr2line {
    $cmd = Get-Command addr2line -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    foreach ($bin in Get-MingwBinCandidates) {
        $a = Join-Path $bin 'addr2line.exe'
        if (Test-Path -LiteralPath $a) { return $a }
    }
    return $null
}

# 找 g++:先看 PATH,再按 MinGW 候选目录找。
function Find-Gpp {
    $cmd = Get-Command g++ -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    foreach ($bin in Get-MingwBinCandidates) {
        $g = Join-Path $bin 'g++.exe'
        if (Test-Path -LiteralPath $g) { return $g }
    }
    return $null
}

# 返回 crash-stackwalk.exe 路径;若没编过,自动用 g++ 现编。失败返回 $null。
function Get-StackWalkTool {
    $dir = Join-Path $PSScriptRoot 'crash-stackwalk'
    $src = Join-Path $dir 'crash-stackwalk.cpp'
    $exe = Join-Path $dir 'crash-stackwalk.exe'
    if (-not (Test-Path -LiteralPath $src)) { return $null }
    # 源文件比 exe 新(或 exe 不存在)就重编。
    if ((Test-Path -LiteralPath $exe) -and
        (Get-Item $exe).LastWriteTimeUtc -ge (Get-Item $src).LastWriteTimeUtc) {
        return $exe
    }
    $gpp = Find-Gpp
    if (-not $gpp) {
        Write-Host "没找到 g++(MinGW 工具链),无法编译 crash-stackwalk。" -ForegroundColor Yellow
        return $null
    }
    Write-Host "首次使用,正在编译 crash-stackwalk ..." -ForegroundColor DarkGray
    # g++ 派生的 cc1plus.exe 在 libexec\ 下,它依赖的 libwinpthread-1.dll 在 bin\ 下;
    # 用绝对路径调 g++ 时 bin\ 不在 PATH 上,cc1plus 会因找不到 DLL 静默失败(退出码
    # 非 0、无任何报错)。故先把 g++ 所在 bin\ 加进 PATH 再编。
    $env:Path = (Split-Path $gpp -Parent) + ';' + $env:Path
    & $gpp -O2 -std=c++11 -static -o $exe $src -ldbghelp
    if ($LASTEXITCODE -ne 0 -or -not (Test-Path -LiteralPath $exe)) {
        Write-Host "crash-stackwalk 编译失败。" -ForegroundColor Yellow
        return $null
    }
    return $exe
}

# 按 build id 找符号 zip QSanguosha-<id>.debug.zip,返回首个命中的绝对路径。
function Find-SymbolZip {
    param([string]$BuildId, [string]$CrashZip, [string]$UnpackDir)
    $name = "QSanguosha-$BuildId.debug.zip"

    $candidates = New-Object System.Collections.Generic.List[string]
    # 1. 崩溃 zip 所在目录 —— 玩家把 dmp\ 里的崩溃包发来,符号就在旁边。
    $candidates.Add((Join-Path (Split-Path $CrashZip -Parent) $name))
    # 2. 各基准目录下的 dmp\(release 发行目录)与 build_*\symbols\(源码仓库)。
    foreach ($base in $SearchBases) {
        $candidates.Add((Join-Path $base "dmp\$name"))
        $candidates.Add((Join-Path $base "build_qt6_x64\symbols\$name"))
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

# ---- 调 crash-stackwalk 走全线程栈,再逐帧符号化 ----
Write-Host ""
$dmpFile = Get-ChildItem -LiteralPath $OutDir -Filter '*.dmp' -File | Select-Object -First 1

if (-not $dmpFile) {
    Write-Host "zip 里没有 .dmp,无法走栈。" -ForegroundColor Yellow
} elseif (-not $buildId) {
    Write-Host "摘要里缺 build id,无法定位符号,跳过走栈。" -ForegroundColor DarkGray
} else {
    $tool   = Get-StackWalkTool
    $symZip = Find-SymbolZip -BuildId $buildId -CrashZip $zip -UnpackDir $OutDir
    $a2l    = Find-Addr2line

    # 解出符号包 —— 里面有匹配版本的 QSanguosha.exe(走栈要)和 .debug(符号化要)。
    $symDir = $null; $debug = $null
    if ($symZip) {
        $symDir = Join-Path $OutDir 'symbols'
        Expand-Archive -LiteralPath $symZip -DestinationPath $symDir -Force
        $debug = Get-ChildItem -LiteralPath $symDir -Filter '*.debug' -File |
                 Select-Object -First 1
    }

    if (-not $tool) {
        Write-Host "crash-stackwalk 不可用,跳过走栈。" -ForegroundColor Yellow
    } elseif (-not $symZip) {
        Write-Host "没找到符号包 QSanguosha-$buildId.debug.zip,无法走栈。" -ForegroundColor Yellow
        Write-Host "  本机看 build_mingw_x64\symbols\;否则向发包玩家要他游戏目录 dmp\ 里的那份。" -ForegroundColor DarkGray
    } else {
        # 搜索目录:symbols\(匹配版本的 exe)优先,再加游戏目录(Qt 等 DLL)。
        # 游戏目录按惯例推导:崩溃 zip 在 <游戏目录>\dmp\ 下,故其祖父目录即游戏目录。
        $searchDirs = @($symDir)
        $gameDir = Split-Path (Split-Path $zip -Parent) -Parent
        if ($gameDir -and (Test-Path (Join-Path $gameDir 'QSanguosha.exe'))) {
            $searchDirs += $gameDir
        }

        Write-Host "== 调用栈(crash-stackwalk + addr2line)==" -ForegroundColor Cyan
        $walk = @(& $tool $dmpFile.FullName @searchDirs 2>&1)

        # addr2line 单帧:返回 函数名 / 文件:行号(可能多组,内联展开)。
        function Resolve-Va {
            param([string]$DebugPath, [string]$Va)
            if (-not $a2l -or -not $DebugPath) { return @() }
            # addr2line 对 CRT 等预编译目标会往 stderr 抛 "Dwarf Error" 警告。脚本顶部
            # 设了 $ErrorActionPreference='Stop',而 Windows PowerShell 下只要原生命令写
            # stderr 就抛终止性 NativeCommandError —— 连 2>$null / 2>&1 都拦不住,整个
            # 解包会半途中止。这里把 ErrorActionPreference 降为 Continue,再用 2>$null
            # 丢掉警告:赋值只作用于本函数作用域,函数返回即自动还原,不影响别处。
            # 丢掉警告不影响结果 —— 函数名 / 行号(或 ??)仍在 stdout 正常给出。
            $ErrorActionPreference = 'Continue'
            $out = @(& $a2l -e $DebugPath -f -C -i $Va 2>$null)
            $r = @()
            for ($i = 0; $i -lt $out.Count; $i += 2) {
                $fn  = $out[$i]
                $loc = if ($i + 1 -lt $out.Count) { $out[$i + 1] } else { '' }
                $r += [pscustomobject]@{ Func = $fn; Loc = $loc }
            }
            return $r
        }

        # 栈底/帧里出现这些函数名 → 判定线程角色。
        $roleMarks = [ordered]@{
            'RoomThread::run'   = 'RoomThread(对局逻辑线程)'
            'ServerSocket'      = '网络线程'
            'qMain'             = '主线程(UI)'
            'WinMain'           = '主线程(UI)'
        }
        # 崩溃线程开头这些帧是 crash handler 自己,SIGABRT/terminate 类崩溃(由 handler
        # 自身线程写 dump)要跳过它们。列的都是 crashhandler.cpp 里匿名命名空间的自由
        # 函数名 —— 不要加 'CrashHandler::':该命名空间里只有公开 API,唯一会上崩溃栈的
        # 是 -crashtest 的 CrashHandler::selfTest,而它正是测试崩溃点,跳掉就丢了现场。
        $handlerMarks = @('writeMiniDump', 'handleCrash', 'sigabrtHandler',
                          'terminateHandler', 'sehFilter')

        $curThreadCrashing = $false
        $curFrames = New-Object System.Collections.Generic.List[object]

        function Flush-Thread {
            if ($curFrames.Count -eq 0) { return }
            # 线程角色:扫所有帧找标志函数。
            $role = '未识别'
            foreach ($fr in $curFrames) {
                foreach ($k in $roleMarks.Keys) {
                    if ($fr.Sym -and $fr.Sym -match [regex]::Escape($k)) {
                        $role = $roleMarks[$k]; break
                    }
                }
                if ($role -ne '未识别') { break }
            }
            $tag = if ($curThreadCrashing) { '【崩溃线程】' } else { '' }
            Write-Host ""
            Write-Host ("  线程 $($script:curTid)  $role $tag") -ForegroundColor Yellow

            # 崩溃线程:跳过开头的 crash handler 帧。
            $skip = 0
            if ($curThreadCrashing) {
                for ($i = 0; $i -lt $curFrames.Count; $i++) {
                    $s = $curFrames[$i].Sym
                    $isHandler = $false
                    foreach ($h in $handlerMarks) {
                        if ($s -and $s -match [regex]::Escape($h)) { $isHandler = $true; break }
                    }
                    if ($isHandler) { $skip = $i + 1 } else { break }
                }
                if ($skip -gt 0) {
                    Write-Host "    (跳过开头 $skip 帧 crash handler 自身代码)" -ForegroundColor DarkGray
                }
            }
            for ($i = $skip; $i -lt $curFrames.Count; $i++) {
                $fr = $curFrames[$i]
                $n = '#{0,-3}' -f ($i - $skip)
                Write-Host ("    $n $($fr.Text)") -ForegroundColor Green
                if ($fr.Loc) { Write-Host ("         $($fr.Loc)") -ForegroundColor Gray }
            }
            $curFrames.Clear()
        }

        foreach ($line in $walk) {
            $s = [string]$line
            if ($s -match '^ERROR\s+(.+)$') {
                Write-Host "  crash-stackwalk: $($Matches[1])" -ForegroundColor Yellow
            } elseif ($s -match '^THREAD\s+(\d+)\s+(\S+)') {
                Flush-Thread
                $script:curTid = $Matches[1]
                $curThreadCrashing = ($Matches[2] -eq 'crashing')
            } elseif ($s -match '^FRAME\s+(\S+)\s+\+0x([0-9A-Fa-f]+)\s+va=0x([0-9A-Fa-f]+)') {
                $mod = $Matches[1]; $off = $Matches[2]; $va = '0x' + $Matches[3]
                $text = "$mod +0x$off"
                $sym = ''; $loc = ''
                if ($mod -eq 'QSanguosha.exe' -and $va -ne '0x0') {
                    # 必须套 @():Resolve-Va 只返回一帧时会被解包成单个 PSCustomObject,
                    # 而 Windows PowerShell 下裸 PSCustomObject 没有 .Count,下面的
                    # $resolved.Count -gt 0 会恒为假、符号化被整个跳过。@() 强制成数组。
                    $resolved = @(Resolve-Va -DebugPath $debug.FullName -Va $va)
                    # addr2line 走不出符号时给 ?? —— 那就保留「模块+偏移」,比光一个 ?? 强。
                    if ($resolved.Count -gt 0 -and $resolved[0].Func -ne '??') {
                        $text = $resolved[0].Func
                        $sym  = $resolved[0].Func
                        $loc  = $resolved[0].Loc
                        # 内联展开的其余层一并显示
                        for ($k = 1; $k -lt $resolved.Count; $k++) {
                            $text += "  ← (内联) " + $resolved[$k].Func
                        }
                    }
                }
                $curFrames.Add([pscustomobject]@{ Text = $text; Sym = $sym; Loc = $loc })
            }
        }
        Flush-Thread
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
    Write-Host "  调用栈已在上方走出;如需更深入,可用 WinDbg 打开此 dmp。" -ForegroundColor DarkGray
} else {
    Write-Host ""
    Write-Host "警告:zip 里没有 .dmp,可能不是崩溃报告或已损坏。" -ForegroundColor Yellow
}
