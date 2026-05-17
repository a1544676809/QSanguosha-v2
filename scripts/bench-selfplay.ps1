# 自对战性能基准:同一固定种子重复拉起 K 个进程,每进程跑 1 局全 AI 对局,
# 采集每局纯对局耗时(不含引擎启动),汇总 avg / min / max / stddev。
#
# 固定种子 => K 局对局逐一 bit-exact 相同(赢家、流程、出牌全一致),工作负载
# 零方差,K 次耗时之差纯属测量噪声。改代码前后各跑一次、比 avg,即可判断
# 优化是否有效,不会被对局长短的随机方差淹没。
#
# 为何一局一进程:单进程连跑多局会撞 Room 从不释放导致的堆损坏 fail-fast
# (见 src/selftest.cpp 注释)。每进程只跑 1 局即彻底绕开。
#
# 用法:
#   .\scripts\bench-selfplay.ps1                       # 种子 12345,08p,跑 10 次
#   .\scripts\bench-selfplay.ps1 -Runs 20 -Seed 999
#   .\scripts\bench-selfplay.ps1 -Mode 05p
#   .\scripts\bench-selfplay.ps1 -GameDir <路径>       # 显式指定游戏运行目录
param(
    [int]$Seed = 12345,
    [int]$Runs = 10,
    [string]$Mode = "08p",
    [string]$GameDir
)
$ErrorActionPreference = "Stop"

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

Write-Host "[bench] $exe -selftest 1 $Mode $Seed  x$Runs  (cwd=$GameDir)"
Write-Host "[bench] 固定种子 ${Seed}:$Runs 局应逐一相同,耗时之差即测量噪声。"

$samples = @()
$winners = @()
$tmp = [System.IO.Path]::GetTempFileName()
for ($i = 1; $i -le $Runs; $i++) {
    $proc = Start-Process -FilePath $exe -ArgumentList "-selftest", 1, $Mode, $Seed `
                -WorkingDirectory $GameDir -NoNewWindow -PassThru -Wait `
                -RedirectStandardOutput $tmp
    $out = Get-Content $tmp -Raw
    if ($proc.ExitCode -ne 0) {
        Write-Error "[bench] 第 $i 次运行退出码 $($proc.ExitCode)(崩溃 / 超时)。输出:`n$out"
        Remove-Item $tmp -Force
        exit 1
    }
    $m = [regex]::Match($out, 'game 1 done in (\d+) ms')
    if (-not $m.Success) {
        Write-Error "[bench] 第 $i 次运行没解析到对局耗时。输出:`n$out"
        Remove-Item $tmp -Force
        exit 1
    }
    $ms = [int]$m.Groups[1].Value
    $samples += $ms
    $w = [regex]::Match($out, 'winner=(\S+)')
    if ($w.Success) { $winners += $w.Groups[1].Value }
    Write-Host ("[bench] run {0,2}/{1}: {2} ms" -f $i, $Runs, $ms)
}
Remove-Item $tmp -Force

# --- 统计 ---
$n = $samples.Count
$avg = ($samples | Measure-Object -Average).Average
$min = ($samples | Measure-Object -Minimum).Minimum
$max = ($samples | Measure-Object -Maximum).Maximum
$var = 0.0
foreach ($s in $samples) { $var += [math]::Pow($s - $avg, 2) }
$std = if ($n -gt 1) { [math]::Sqrt($var / ($n - 1)) } else { 0 }
$cv = if ($avg -gt 0) { $std / $avg } else { 0 }

# 确定性自检:固定种子下 K 局赢家必须全一致,否则说明还有非确定性残留。
$uniqWinners = @($winners | Select-Object -Unique)
if ($uniqWinners.Count -gt 1) {
    Write-Warning "[bench] $Runs 局赢家不一致($($uniqWinners -join ','))—— 确定性被破坏,基准数不可信!"
} else {
    Write-Host "[bench] 确定性 OK:$Runs 局赢家一致 = $($uniqWinners[0])"
}

Write-Host "[bench] === seed=$Seed mode=$Mode runs=$n ==="
Write-Host ("[bench] avg={0:N0} ms   min={1} ms   max={2} ms   stddev={3:N1} ms ({4:P1})" -f `
    $avg, $min, $max, $std, $cv)
exit 0
