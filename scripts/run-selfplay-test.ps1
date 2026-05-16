# 自对战自动化测试:以子进程拉起已部署的 QSanguosha.exe -selftest,
# 跑若干局全 AI 对局,断言退出码 0。子进程崩溃不会带崩本脚本(崩溃隔离)。
# 见 docs/specs/2026-05-17-test-infrastructure-design.md
#
# 用法:
#   .\scripts\run-selfplay-test.ps1                 # 5 人局 3 场,自动定位部署目录
#   .\scripts\run-selfplay-test.ps1 -Games 5        # 5 场
#   .\scripts\run-selfplay-test.ps1 -GameDir <路径> # 显式指定游戏运行目录
param(
    [int]$Games = 3,
    [string]$Mode = "05p",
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

# --- 子进程跑自对战 ---
Write-Host "[selfplay-test] $exe -selftest $Games $Mode  (cwd=$GameDir)"
$proc = Start-Process -FilePath $exe -ArgumentList "-selftest", $Games, $Mode `
            -WorkingDirectory $GameDir -NoNewWindow -PassThru -Wait

if ($proc.ExitCode -eq 0) {
    Write-Host "[selfplay-test] PASS —— $Mode 自对战连跑 $Games 场全部正常结束"
    exit 0
} else {
    Write-Error "[selfplay-test] FAIL —— 子进程退出码 $($proc.ExitCode)(崩溃 / 超时 / 初始化失败)"
    exit 1
}
