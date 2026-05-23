# 多进程并行自对战:同时拉起 -Jobs 个 QSanguosha.exe 子进程,每进程跑 1 局全 AI
# 对局,一局结束立即补下一局,直到累计 -Games 局。测「吞吐」—— 单位墙钟时间能
# 产出多少局,正是训练器海量自对战数据生成关心的指标。
#
# 与 bench-selfplay.ps1 的分工:
#   - bench-selfplay.ps1  顺序逐局跑,测「单局耗时」(零 CPU 争用,基准用)。
#   - selfplay-parallel.ps1  并行铺满 CPU,测「整体吞吐」(games/min)。
#
# 为何一局一进程:单进程连跑多局会撞 Room 不释放的堆损坏(见 src/selftest.cpp)。
# 进程退出即彻底回收 + 崩溃隔离 —— 正是训练器自对战 worker 选定的架构。
#
# 种子两种模式:
#   -Seed 0(默认):每进程种子 = 该局序号,各局不同 —— 贴近真实自对战数据生成,
#                    但各局长短方差大(实测 12s~300s+),不适合精确测并行效率。
#   -Seed <非0>:所有进程跑同一固定种子 => 每局 bit-exact 相同、零长短方差,
#                测并行加速比就该用这个,straggler 噪声被彻底消除。
#
# 用法:
#   .\scripts\selfplay-parallel.ps1                      # Games=物理核数*2,Jobs=物理核数
#   .\scripts\selfplay-parallel.ps1 -Games 32 -Jobs 1    # 串行基线
#   .\scripts\selfplay-parallel.ps1 -Games 48 -Jobs 24 -Seed 12345  # 固定种子,精确测并行
#   .\scripts\selfplay-parallel.ps1 -TimeoutSec 480      # 放宽单局强杀阈值到 480s
#     (默认 300s。合法对局可能跑几分钟,阈值宜宽;真正卡死的有 selftest 自带
#      600s 上限兜底。后续采样到实际局长分布再收紧。)
#   .\scripts\selfplay-parallel.ps1 -AllPackages         # 临时启用所有 C++/Lua 拓展包,跑完恢复
#   .\scripts\selfplay-parallel.ps1 -GameDir <路径>      # 显式指定游戏运行目录
#
# 默认 Jobs = CPU 物理核数(不含超线程):AI 是 100% 单线程纯计算密集,HT 同核两
# 线程争 ALU 收益边际(13700K 实测,100 局 -AllPackages: 16 路 52.7s/局 12.3
# 局/分,24 路 57.7s/局 13.1 局/分 —— 总吞吐 +6%、单局延迟 +9%)。物理核默认
# 适合「单局延迟敏感」场景(训练 rollout、调试),要榨最大吞吐请显式 -Jobs N。
param(
    [int]$Games = 0,
    [int]$Jobs = 0,
    [string]$Mode = "08p",
    [int]$Seed = 0,
    [int]$TimeoutSec = 300,
    [switch]$AllPackages,
    [string]$GameDir
)
$ErrorActionPreference = "Stop"

# 物理核数(不含超线程):CIM Win32_Processor.NumberOfCores 是每 socket 物理核数,多
# socket 服务器要累加;桌面机一律单 socket。查询失败回退到逻辑核数。
$logicalCores = [int]$env:NUMBER_OF_PROCESSORS
$physicalCores = $logicalCores
try {
    $sum = (Get-CimInstance -ClassName Win32_Processor -ErrorAction Stop |
        Measure-Object -Property NumberOfCores -Sum).Sum
    if ($sum -gt 0) { $physicalCores = [int]$sum }
} catch {
    Write-Warning "查询物理核数失败,回退到逻辑核数 ${logicalCores}:$($_.Exception.Message)"
}
if ($Jobs -le 0)  { $Jobs = $physicalCores }
if ($Games -le 0) { $Games = $physicalCores * 2 }

# --- 定位游戏运行目录(须含 modded lua 资源:真跑 AI,仓库 lua 会 GC 崩溃)---
if (-not $GameDir) {
    $repoRoot = (git rev-parse --show-toplevel).Trim()
    $cfg = Join-Path $repoRoot "build-config.ini"
    if (-not (Test-Path $cfg)) {
        Write-Error "找不到 build-config.ini,无法自动定位部署目录。请用 -GameDir 显式指定。"
        exit 1
    }
    $deployLine = Get-Content $cfg | Where-Object { $_ -match '^DeployDir=' }
    $deployDir = ($deployLine -replace '^DeployDir=', '').Trim()
    # linked worktree 的部署目录带 __<worktree文件夹名> 后缀(见 build.ps1 隔离部署)。
    $gitDir = (git rev-parse --git-dir).Trim()
    $gitCommonDir = (git rev-parse --git-common-dir).Trim()
    if ($gitDir -ne $gitCommonDir) {
        $GameDir = "${deployDir}__" + (Split-Path -Leaf $repoRoot)
    } else {
        $GameDir = $deployDir
    }
}

$exe = Join-Path $GameDir "QSanguosha.exe"
if (-not (Test-Path $exe)) {
    Write-Error "找不到游戏 exe:$exe`n先跑 .\scripts\build.ps1 -Deploy 部署,或用 -GameDir 指定。"
    exit 1
}
if (-not (Test-Path (Join-Path $GameDir "lua"))) {
    Write-Error "运行目录缺 lua/ 资源:$GameDir`n自对战要真跑 AI,须用带 modded 资源的部署目录。"
    exit 1
}

$seedDesc = if ($Seed -ne 0) { "固定种子 $Seed" } else { "种子=局序号(各局不同)" }
Write-Host "[parallel] $exe -selftest 1 $Mode <seed>  共 $Games 局,$Jobs 路并行  (物理核=$physicalCores,逻辑核=$logicalCores)"
Write-Host "[parallel] $seedDesc   cwd=$GameDir"

# -AllPackages 走 exe 自带的 -allpackages 运行时开关:不写回 config.ini,不污染
# 用户配置。引擎在 Config.init() 后清掉 EnabledPackages/BanPackages,改成把所有
# 非 Scenario / 非 SpecialPlay 包都启用(实现见 src/main.cpp 的 -selftest 分支)。
$extraArgs = @()
if ($AllPackages) {
    $extraArgs += '-allpackages'
    Write-Host "[parallel] -AllPackages: 给子进程加 -allpackages 标志(运行时启用全部非 Scenario/SpecialPlay 包)"
}

$running = @()       # 进行中的子进程池,每项 @{ Proc; Index; Out; Start }
$launched = 0
$completed = 0
$failed = 0
$timedout = 0
$gameMs = @()        # 各局自报对局耗时(并行下含 CPU 争用,会高于单跑)
$sw = [System.Diagnostics.Stopwatch]::StartNew()

while ($completed -lt $Games) {
    # 把进程池补满到 $Jobs
    while ($running.Count -lt $Jobs -and $launched -lt $Games) {
        $launched++
        $seedArg = if ($Seed -ne 0) { $Seed } else { $launched }
        $out = [System.IO.Path]::GetTempFileName()
        $argList = @("-selftest", 1, $Mode, $seedArg) + $extraArgs
        $p = Start-Process -FilePath $exe `
                -ArgumentList $argList `
                -WorkingDirectory $GameDir -NoNewWindow -PassThru `
                -RedirectStandardOutput $out
        $running += [pscustomobject]@{ Proc = $p; Index = $launched; Out = $out; Start = Get-Date }
    }

    Start-Sleep -Milliseconds 200

    # 收割已退出的子进程;超时的强杀(防个别超长对局拖垮整批)
    $still = @()
    foreach ($job in $running) {
        if (-not $job.Proc.HasExited) {
            if (((Get-Date) - $job.Start).TotalSeconds -gt $TimeoutSec) {
                Stop-Process -Id $job.Proc.Id -Force -ErrorAction SilentlyContinue
                $completed++; $failed++; $timedout++
                Remove-Item $job.Out -Force -ErrorAction SilentlyContinue
                Write-Warning ("[parallel] 第 {0} 局超时 {1}s 已杀(疑似超长对局)" -f $job.Index, $TimeoutSec)
            } else {
                $still += $job
            }
            continue
        }
        $completed++
        $out = Get-Content $job.Out -Raw
        # 子进程刚退出时 stdout 重定向句柄可能还没释放,删不掉就先留着
        # (临时文件在 %TEMP%,无伤大雅),别让 ErrorActionPreference=Stop 中断整批。
        Remove-Item $job.Out -Force -ErrorAction SilentlyContinue
        if ($job.Proc.ExitCode -ne 0) {
            $failed++
            Write-Warning "[parallel] 第 $($job.Index) 局退出码 $($job.Proc.ExitCode)(崩溃/超时)"
        } else {
            $m = [regex]::Match($out, 'game 1 done in (\d+) ms')
            if ($m.Success) { $gameMs += [int]$m.Groups[1].Value }
        }
        Write-Host ("[parallel] 完成 {0,3}/{1}  (运行中 {2})" -f $completed, $Games, $still.Count)
    }
    $running = $still
}
$sw.Stop()

# --- 统计 ---
$wallSec = $sw.Elapsed.TotalSeconds
$throughput = if ($wallSec -gt 0) { $completed / $wallSec * 60.0 } else { 0 }
$avgGame = if ($gameMs.Count -gt 0) { ($gameMs | Measure-Object -Average).Average } else { 0 }

Write-Host "[parallel] === Games=$Games Jobs=$Jobs Mode=$Mode ==="
Write-Host ("[parallel] 墙钟 {0:N1}s   吞吐 {1:N1} 局/分   单局自报均值 {2:N0} ms" -f `
    $wallSec, $throughput, $avgGame)
if ($failed -gt 0) {
    Write-Warning ("[parallel] {0}/{1} 局失败(其中超时 {2})" -f $failed, $Games, $timedout)
    exit 1
}
Write-Host "[parallel] 全部 $Games 局正常结束"
exit 0
