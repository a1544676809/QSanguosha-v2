# 太阳神三国杀 一体化构建工具(Windows / MinGW)
#
# 构建 → 剥离调试符号 → 部署 → 启动,一条命令搞定。首次运行交互式生成
# 本机配置 build-config.ini(已 gitignore,存 Qt 安装根 / 资源目录 / 部署目录)。
#
# 用法:
#   .\scripts\build.ps1                   # 编 x64 Release(默认即剥符号),不部署
#   .\scripts\build.ps1 -Deploy           # 编 Release + 部署 + 崩溃报告器
#   .\scripts\build.ps1 -Config Debug     # 编 Debug(不剥符号)
#   .\scripts\build.ps1 -Arch x86 -Deploy # 编 32 位并部署
#   .\scripts\build.ps1 -Arch Both        # 同时编 32 + 64 位
#   .\scripts\build.ps1 -Deploy -Run      # 部署后启动游戏
#   .\scripts\build.ps1 -Run              # 不部署,原地启动(exe 取自构建目录,资源取自部署目录)
#   .\scripts\build.ps1 -Clean            # 清 PCH 后重编(改 .pro/define 后)
#   .\scripts\build.ps1 -Qmake            # 重跑 qmake(改 .pro/新增源文件后)
#   .\scripts\build.ps1 -Gdb              # 用 gdb 启动
#   .\scripts\build.ps1 -Reconfigure      # 重跑首次配置向导
#   .\scripts\build.ps1 -DeployTag foo    # 覆盖 worktree 自动派生的部署标签
#   .\scripts\build.ps1 -Qt5 -Deploy -Run # 回退到 Qt5 工具链构建(见下)
#
# **默认走 Qt6 工具链**(x64 only —— Qt6 无 32 位 MinGW)。Qt6 的 bin /
# MinGW bin 路径走 build-config.ini 的 Qt6Bin / Qt6MingwBin 两行(缺则首次询问)。
# 构建目录 build_qt6_x64\,部署目录 <DeployDir>-qt6[__tag]\。Qt6 部署不复用
# ResourceDir 里的 Qt5 运行时(DLL / 平台插件 / qml),改由 windeployqt6 铺;
# 仅 junction modded 资源目录,FMOD/freetype 等第三方 DLL 另拷。Qt6 模式
# 剥符号、构建 crashreporter 均与 Qt5 一致(crashreporter 是纯 Win32 helper,
# CONFIG -= qt,不依赖 Qt,用 Qt6 配套的 MinGW 工具链构建即可)。
#
# -Qt5:回退到旧 Qt5 工具链(QtRoot 下的 5.14.2)。x86 构建只能走 Qt5。
#
# 默认 Release、默认不部署。Release 构建特意保留 -g1 调试信息供崩溃事后符号化,
# 原始 exe 70MB+;故每次 Release 构建后**立即剥符号**:objcopy 把符号拆进
# build 目录 symbols\QSanguosha-<buildid>.debug.zip 单独留存,strip 瘦身 exe 到约 20MB。
# 默认构建产物即「Release + 已剥符号」。-Deploy 时还构建崩溃报告器 crashreporter.exe。
#
# linked worktree 自动部署到 <部署目录>__<worktree文件夹名>,与主 worktree 互不干扰。
# 配置文件 build-config.ini 始终落在主 worktree 根 —— 一份配置服务所有 worktree。
#
# 想自己改某个资源目录(如 image):删掉它的 junction、换上自己的真实目录即可 ——
# 部署目录里已存在的资源目录,后续部署一律不覆盖、不重新链接(见 Initialize-DeployDir)。

[CmdletBinding()]
param(
    [ValidateSet('Release','Debug')]
    [string]$Config = 'Release',
    [ValidateSet('x64','x86','Both')]
    [string]$Arch = 'x64',
    [switch]$Deploy,
    [switch]$Clean,
    [switch]$Qmake,
    [switch]$Run,
    [switch]$Gdb,
    [switch]$NoStrip,
    [string]$DeployTag = '',
    [switch]$Reconfigure,
    [switch]$Qt5
)

# Qt6 现在是默认;-Qt5 切回旧工具链。下游所有判断仍按 $Qt6 走。
$Qt6 = -not $Qt5
# x86 必须走 Qt5(Qt6 无 32 位 MinGW)。
if ($Arch -eq 'x86' -or $Arch -eq 'Both') { $Qt6 = $false }

$ErrorActionPreference = 'Stop'

# ============================ 路径解析 ============================

# 当前 worktree 根 —— 脚本入库,git worktree add 会带过去,以 git 实际归属为准。
$RepoRoot = (& git -C $PSScriptRoot rev-parse --show-toplevel 2>$null)
if ($LASTEXITCODE -ne 0 -or -not $RepoRoot) { $RepoRoot = Split-Path -Parent $PSScriptRoot }
$RepoRoot = (Resolve-Path $RepoRoot).Path

# 配置文件落在「主 worktree 根」:linked worktree 的 --git-common-dir 指向主仓库 .git,
# 其父目录即主 worktree 根。这样所有 worktree 共用同一份 build-config.ini。
$commonGitDir = (& git -C $RepoRoot rev-parse --git-common-dir 2>$null)
if ($LASTEXITCODE -eq 0 -and $commonGitDir) {
    if (-not [System.IO.Path]::IsPathRooted($commonGitDir)) {
        $commonGitDir = Join-Path $RepoRoot $commonGitDir
    }
    $MainRoot = Split-Path -Parent (Resolve-Path $commonGitDir).Path
} else {
    $MainRoot = $RepoRoot
}
$ConfigPath = Join-Path $MainRoot 'build-config.ini'

# ============================ build-config.ini ============================

function Read-BuildConfig {
    param([string]$Path)
    $cfg = @{ QtRoot = ''; ResourceDir = ''; DeployDir = ''; Qt6Bin = ''; Qt6MingwBin = '' }
    if (Test-Path -LiteralPath $Path) {
        foreach ($line in Get-Content -LiteralPath $Path) {
            $t = $line.Trim()
            if (-not $t -or $t.StartsWith('#') -or $t.StartsWith(';')) { continue }
            $eq = $t.IndexOf('=')
            if ($eq -lt 1) { continue }
            $k = $t.Substring(0, $eq).Trim()
            $v = $t.Substring($eq + 1).Trim()
            if ($cfg.ContainsKey($k)) { $cfg[$k] = $v }
        }
    }
    return $cfg
}

function Write-BuildConfig {
    param([string]$Path, [hashtable]$Cfg)
    $lines = @(
        '# 太阳神三国杀 build.ps1 本机配置 —— 由首次运行向导生成。',
        '# 本文件已被 .gitignore 忽略;写死本机路径,不入库。',
        '# 改路径可直接编辑此文件,或跑 build.ps1 -Reconfigure 重走向导。',
        '',
        "QtRoot=$($Cfg.QtRoot)",
        "ResourceDir=$($Cfg.ResourceDir)",
        "DeployDir=$($Cfg.DeployDir)",
        '',
        '# 仅 build.ps1 -Qt6 需要:Qt6 的 bin 目录与配套 MinGW 的 bin 目录。',
        "Qt6Bin=$($Cfg.Qt6Bin)",
        "Qt6MingwBin=$($Cfg.Qt6MingwBin)"
    )
    Set-Content -LiteralPath $Path -Value $lines -Encoding UTF8
}

# 交互式首次配置向导。$Cfg 传入已有值作默认。返回填好的 $Cfg。
function Invoke-ConfigWizard {
    param([hashtable]$Cfg)

    Write-Host ""
    Write-Host "== build.ps1 首次配置 ==" -ForegroundColor Cyan
    Write-Host "将生成 $ConfigPath(已 gitignore,不入库)。回车可接受方括号内默认值。" -ForegroundColor DarkGray
    Write-Host ""

    # ---- Qt 安装根 ----
    $defQt = if ($Cfg.QtRoot) { $Cfg.QtRoot } elseif ($env:QT_ROOT) { $env:QT_ROOT } else { '' }
    while ($true) {
        $p = "Qt 安装根目录(其下应有 5.14.2\mingw73_64\bin\qmake.exe)"
        if ($defQt) { $p += " [$defQt]" }
        $v = (Read-Host $p).Trim('"', ' ')
        if (-not $v -and $defQt) { $v = $defQt }
        if (-not $v) { Write-Host "  不能为空。" -ForegroundColor Yellow; continue }
        if (-not (Test-Path -LiteralPath $v)) { Write-Host "  目录不存在:$v" -ForegroundColor Yellow; continue }
        $q64 = Join-Path $v '5.14.2\mingw73_64\bin\qmake.exe'
        $q32 = Join-Path $v '5.14.2\mingw73_32\bin\qmake.exe'
        if (-not (Test-Path $q64) -and -not (Test-Path $q32)) {
            Write-Host "  没找到 qmake(5.14.2\mingw73_{64,32}\bin\qmake.exe)。" -ForegroundColor Yellow
            continue
        }
        $Cfg.QtRoot = $v; break
    }

    # ---- 资源目录 ----
    Write-Host ""
    Write-Host "资源目录:存放运行时游戏资源与运行时 DLL(lua/skins/image/audio/平台插件/Qt 与 FMOD DLL 等)。" -ForegroundColor DarkGray
    Write-Host "部署时它会被 junction(目录)/ 复制(文件)进部署目录,exe 由本脚本另行写入。" -ForegroundColor DarkGray
    $defRes = $Cfg.ResourceDir
    while ($true) {
        $p = "资源目录"
        if ($defRes) { $p += " [$defRes]" }
        $v = (Read-Host $p).Trim('"', ' ')
        if (-not $v -and $defRes) { $v = $defRes }
        if (-not $v) { Write-Host "  不能为空。" -ForegroundColor Yellow; continue }
        if (-not (Test-Path -LiteralPath $v)) {
            Write-Host "  目录不存在:$v(资源目录需事先备好资源,不会自动创建)。" -ForegroundColor Yellow
            continue
        }
        $Cfg.ResourceDir = (Resolve-Path -LiteralPath $v).Path; break
    }

    # ---- 部署目录 ----
    Write-Host ""
    Write-Host "部署目录:游戏的运行目录(exe + 指向资源的链接 + 运行时可写文件)。不存在会帮你创建。" -ForegroundColor DarkGray
    $defDep = $Cfg.DeployDir
    while ($true) {
        $p = "部署目录"
        if ($defDep) { $p += " [$defDep]" }
        $v = (Read-Host $p).Trim('"', ' ')
        if (-not $v -and $defDep) { $v = $defDep }
        if (-not $v) { Write-Host "  不能为空。" -ForegroundColor Yellow; continue }
        if (-not (Test-Path -LiteralPath $v)) {
            $yn = Read-Host "  目录不存在,创建?(Y/n)"
            if ($yn -and $yn.Trim().ToLower().StartsWith('n')) { continue }
            New-Item -ItemType Directory -Path $v -Force | Out-Null
            Write-Host "  已创建:$v" -ForegroundColor Green
        }
        $Cfg.DeployDir = (Resolve-Path -LiteralPath $v).Path; break
    }

    Write-BuildConfig -Path $ConfigPath -Cfg $Cfg
    Write-Host ""
    Write-Host "已写入 $ConfigPath" -ForegroundColor Green
    return $Cfg
}

# 读配置;缺失 / -Reconfigure / 缺关键键时走向导。
$cfg = Read-BuildConfig -Path $ConfigPath
$needWizard = $Reconfigure -or (-not (Test-Path -LiteralPath $ConfigPath)) -or (-not $cfg.QtRoot)
if ($Deploy -and (-not $cfg.ResourceDir -or -not $cfg.DeployDir)) { $needWizard = $true }
if ($needWizard) { $cfg = Invoke-ConfigWizard -Cfg $cfg }

$QtRoot = $cfg.QtRoot
if (-not (Test-Path -LiteralPath $QtRoot)) {
    throw "Qt 安装根不存在:$QtRoot(编辑 $ConfigPath 或跑 build.ps1 -Reconfigure)"
}

# ---- Qt6 工具链(仅 -Qt6 时需要)----
if ($Qt6) {
    if ($Arch -ne 'x64') {
        throw "-Qt6 仅支持 x64:Qt6 不再发布 32 位 MinGW 版本。去掉 -Arch 参数或显式 -Arch x64。"
    }
    # 缺 Qt6 路径则询问并补进 build-config.ini(不动既有 Qt5 配置)。
    function Read-Qt6Path {
        param([string]$Prompt, [string]$Default, [string]$Probe)
        while ($true) {
            $p = $Prompt
            if ($Default) { $p += " [$Default]" }
            $v = (Read-Host $p).Trim('"', ' ')
            if (-not $v -and $Default) { $v = $Default }
            if (-not $v) { Write-Host "  不能为空。" -ForegroundColor Yellow; continue }
            if (-not (Test-Path -LiteralPath (Join-Path $v $Probe))) {
                Write-Host "  目录里没找到 ${Probe}:$v" -ForegroundColor Yellow; continue
            }
            return (Resolve-Path -LiteralPath $v).Path
        }
    }
    if (-not $cfg.Qt6Bin -or -not $cfg.Qt6MingwBin -or
        -not (Test-Path -LiteralPath (Join-Path $cfg.Qt6Bin 'qmake.exe'))) {
        Write-Host ""
        Write-Host "== -Qt6 首次配置 ==" -ForegroundColor Cyan
        Write-Host "需要 Qt6 的 bin 目录(含 qmake.exe / windeployqt6.exe)与配套 MinGW 的 bin 目录。" -ForegroundColor DarkGray
        $cfg.Qt6Bin      = Read-Qt6Path 'Qt6 bin 目录(如 F:\Qt\6.11.1\mingw_64\bin)' $cfg.Qt6Bin 'qmake.exe'
        $cfg.Qt6MingwBin = Read-Qt6Path 'Qt6 配套 MinGW bin 目录(如 F:\Qt\Tools\mingw1310_64\bin)' $cfg.Qt6MingwBin 'g++.exe'
        Write-BuildConfig -Path $ConfigPath -Cfg $cfg
        Write-Host "已写入 Qt6 路径到 $ConfigPath" -ForegroundColor Green
    }
    $Qt6Bin      = $cfg.Qt6Bin
    $Qt6MingwBin = $cfg.Qt6MingwBin
    foreach ($d in @($Qt6Bin, $Qt6MingwBin)) {
        if (-not (Test-Path -LiteralPath $d)) {
            throw "Qt6 路径不存在:$d(编辑 $ConfigPath 的 Qt6Bin / Qt6MingwBin)"
        }
    }
}

# ============================ 部署目录派生 ============================

# linked worktree 的 git 目录形如 <main>/.git/worktrees/<名>。
$absGitDir = (& git -C $RepoRoot rev-parse --absolute-git-dir 2>$null)
$isLinkedWorktree = ($LASTEXITCODE -eq 0 -and ($absGitDir -replace '/', '\') -like '*\worktrees\*')

if ($DeployTag) {
    $tag = $DeployTag
} elseif ($isLinkedWorktree) {
    $tag = Split-Path $RepoRoot -Leaf
} else {
    $tag = ''
}
$tag = $tag -replace '[^\w.-]', '_'

# 部署目录 = <配置的 DeployDir>[-x86][__<tag>]。x86 与 x64 互不干扰;
# linked worktree 再加 __tag 后缀。
function Resolve-DeployDir {
    param([string]$ArchName)
    $d = $cfg.DeployDir
    if ($ArchName -eq 'x86') { $d = "$d-x86" }
    if ($Qt6) { $d = "$d-qt6" }   # Qt6 部署目录与 Qt5 彻底分开(运行时 DLL 不兼容)
    if ($tag) { $d = "${d}__${tag}" }
    return $d
}

# ============================ 剥离调试符号 ============================

# build id = 当前 git HEAD 的 short hash。崩溃符号包名与 exe 内嵌的 id 都取它,
# 单一数据源。不在 git 仓库 / git 不可用时回退 'unknown'。
function Get-CurrentBuildId {
    $id = (& git -C $RepoRoot rev-parse --short HEAD 2>$null)
    if ($LASTEXITCODE -ne 0 -or -not $id) { return 'unknown' }
    return $id.Trim()
}

# 把 build id 写进 src/util/build_id.h,供 crashhandler.cpp #include。
# 关键:id 没变就不动文件 —— 否则每次构建都刷新 mtime,白白触发 crashhandler.o
# 重编。只有 HEAD 真的变了才重写,变更随即驱动 make 重编、exe 拿到新 id。
function Write-BuildIdHeader {
    param([string]$BuildId)
    $header = Join-Path $RepoRoot 'src\util\build_id.h'
    $line   = "#define QSG_BUILD_ID `"$BuildId`""
    if ((Test-Path -LiteralPath $header) -and
        (Select-String -LiteralPath $header -Pattern ([regex]::Escape($line)) -SimpleMatch -Quiet)) {
        return
    }
    $content = @(
        '// 由 build.ps1 每次构建前按当前 git HEAD 生成 —— crash handler 内嵌的 build id。',
        '// 本文件已 gitignore,不入库;内容改动会让 crashhandler.o 重新编译。',
        '#pragma once',
        $line
    )
    Set-Content -LiteralPath $header -Value $content -Encoding UTF8
    Write-Host "build id: $BuildId  → src\util\build_id.h" -ForegroundColor DarkGray
}

# Release 构建后立即剥符号:objcopy 把 -g1 调试信息拆进 build 目录
# symbols\QSanguosha-<buildid>.debug.zip 单独留存,再 strip 瘦身 exe。
# 幂等 —— 用 .symdone 标记记录 strip 后的 exe 时间戳;exe 未重新链接则跳过
# (对已 strip 的 exe 再跑 objcopy 会拆出空符号文件,污染 .debug.zip)。
function Invoke-StripSymbols {
    param([string]$BuildDir, [string]$Exe, [string]$MingwBin, [string]$BuildId)

    $marker = "$Exe.symdone"
    $exeTicks = (Get-Item $Exe).LastWriteTimeUtc.Ticks
    if ((Test-Path -LiteralPath $marker) -and
        ((Get-Content -LiteralPath $marker -Raw).Trim() -eq "$exeTicks")) {
        Write-Host "符号已剥离(exe 未重新链接),跳过。" -ForegroundColor DarkGray
        return
    }

    $symDir = Join-Path $BuildDir 'symbols'
    if (-not (Test-Path $symDir)) { New-Item -ItemType Directory -Path $symDir | Out-Null }
    $debugFile = Join-Path $symDir "QSanguosha-$BuildId.debug"
    $zipFile   = Join-Path $symDir "QSanguosha-$BuildId.debug.zip"

    & (Join-Path $MingwBin 'objcopy.exe') --only-keep-debug $Exe $debugFile
    if ($LASTEXITCODE -ne 0) { throw "objcopy 拆符号失败" }
    if (Test-Path $zipFile) { Remove-Item $zipFile -Force }
    Compress-Archive -Path $debugFile -DestinationPath $zipFile -CompressionLevel Optimal
    Remove-Item $debugFile -Force

    & (Join-Path $MingwBin 'strip.exe') --strip-all $Exe
    if ($LASTEXITCODE -ne 0) { throw "strip 失败" }

    # 把剥符号后的 exe 一并打进符号包 —— crash-stackwalk 离线走栈要对应那次构建的
    # QSanguosha.exe 读 .pdata/.xdata(x64 栈展开信息)。strip --strip-all 只剥符号
    # 表与 DWARF,不剥 .pdata/.xdata(运行期必需的已分配段),故这个约 20MB 的剥符号
    # exe 仍可用。.debug 文件被 objcopy 剥成空壳、不含这两段,所以得另带 exe。
    Compress-Archive -Path $Exe -Update -DestinationPath $zipFile -CompressionLevel Optimal

    Set-Content -LiteralPath $marker -Value ((Get-Item $Exe).LastWriteTimeUtc.Ticks)
    $info = Get-Item $Exe
    Write-Host ("符号已剥离 → symbols\QSanguosha-$BuildId.debug.zip;exe 瘦身到 {0:N0} 字节" -f $info.Length) -ForegroundColor Green

    # 滚动保留最近 5 个符号包 —— build id 现在逐 commit 变,不清理会无限累积
    # (每个约 12MB)。留 5 个够回溯前几版,更旧的删掉。
    Get-ChildItem -LiteralPath $symDir -Filter 'QSanguosha-*.debug.zip' |
        Sort-Object LastWriteTime -Descending |
        Select-Object -Skip 5 |
        ForEach-Object {
            Remove-Item $_.FullName -Force
            Write-Host "清理旧符号包:$($_.Name)" -ForegroundColor DarkGray
        }
}

# 构建崩溃报告器 crashreporter.exe(纯 Win32 helper),拷进部署目录。
# 工具链跟随调用方已设好的 $env:Path(与游戏 exe 同架构)。
function Build-CrashReporter {
    param([string]$DeployDir)

    $dir = Join-Path $RepoRoot 'crashreporter'
    $pro = Join-Path $dir 'crashreporter.pro'
    if (-not (Test-Path $pro)) { throw "找不到 crashreporter.pro: $pro" }

    Write-Host "-- 构建 crashreporter --" -ForegroundColor Yellow
    Push-Location $dir
    try {
        # 陈旧的 .qmake.stash 偶尔让 qmake 误报 license 检查失败,先清掉。
        Remove-Item .qmake.stash -ErrorAction SilentlyContinue
        & qmake crashreporter.pro -spec win32-g++
        if ($LASTEXITCODE -ne 0) { throw "crashreporter qmake 失败" }
        & mingw32-make -f Makefile.Release
        if ($LASTEXITCODE -ne 0) { throw "crashreporter make 失败" }
    } finally {
        Pop-Location
    }
    $exe = Join-Path $dir 'bin\crashreporter.exe'
    if (-not (Test-Path $exe)) { throw "crashreporter.exe 未生成: $exe" }
    Copy-Item $exe (Join-Path $DeployDir 'crashreporter.exe') -Force
    Write-Host "已部署 -> crashreporter.exe" -ForegroundColor Green
}

# ============================ 部署目录初始化 ============================

# 脚本/数据目录:全部由 git 仓库管理(lua/扩展/剧本/翻译/配置等纯文本)。部署时从
# 「当前 worktree 的 git 仓库」复制并覆盖到部署目录 —— 改了仓库里的脚本再部署即生效,
# 每个 worktree 跑的就是它自己那个 checkout 的脚本。二进制资源不归这里管。
$ScriptDirs = @('lua', 'extensions', 'extension-doc', 'scenarios',
                'ui-script', 'lang', 'qss', 'skins', 'etc', 'doc')

# 用资源目录把部署目录的「二进制资源 + 运行时骨架」铺好(已存在的条目不动 —— 幂等):
#   大体积资源目录 → junction(image/audio/font/diy/Qt 运行时,只读且各 worktree 相同,
#                   目录符号链接共享,免管理员权限、不占额外空间)
#   运行时子目录   → 部署目录内真实建空目录(dmp/record 等游戏会往里写)
#   config.ini     → 真实复制(每个部署目录各自一份设置,绝不能 hardlink 共享)
#   其余文件       → hardlink(失败回退复制)—— DLL 等只读文件
# 脚本/数据目录($ScriptDirs)在这里跳过 —— 它们由 Sync-RepoScriptDirs 从 git 仓库部署。
# exe / crashreporter.exe / symbols / sanguosha.qm 由构建产物另行写入,这里跳过。
# sanguosha.qm 是 lrelease 从 builds/sanguosha.ts 编出的产物,改由 Sync-RepoTranslation
# 部署 —— 绝不能从 ResourceDir hardlink,否则译文一改就写穿污染共享源、且各 worktree
# 的 .ts 可能不同。
function Initialize-DeployDir {
    param([string]$ResourceDir, [string]$DeployDir)

    if (-not (Test-Path -LiteralPath $DeployDir)) {
        New-Item -ItemType Directory -Path $DeployDir -Force | Out-Null
    }

    $runtimeDirs  = @('dmp', 'record', 'listserver')
    $runtimeFiles = @('config.ini')
    $skip         = @('QSanguosha.exe', 'crashreporter.exe', 'symbols', 'sanguosha.qm')

    foreach ($item in (Get-ChildItem -LiteralPath $ResourceDir -Force)) {
        $name = $item.Name
        if ($skip -contains $name) { continue }
        if ($ScriptDirs -contains $name) { continue }   # 脚本目录改由 git 仓库部署,跳过
        $dst = Join-Path $DeployDir $name
        # 已存在就不动:无论是上次部署的 junction,还是你删掉 junction 后换上的
        # 自己的真实目录(改过的 image 等),后续部署一律不覆盖、不重新链接。
        if (Test-Path -LiteralPath $dst) { continue }

        if ($item.PSIsContainer) {
            if ($runtimeDirs -contains $name) {
                New-Item -ItemType Directory -Path $dst | Out-Null
            } else {
                # 大体积二进制资源(image/audio/font/diy/Qt 运行时)—— junction 共享。
                New-Item -ItemType Junction -Path $dst -Target $item.FullName | Out-Null
            }
        } else {
            if ($runtimeFiles -contains $name) {
                Copy-Item -LiteralPath $item.FullName -Destination $dst -Force
            } else {
                try {
                    New-Item -ItemType HardLink -Path $dst -Target $item.FullName -ErrorAction Stop | Out-Null
                } catch {
                    Copy-Item -LiteralPath $item.FullName -Destination $dst -Force
                }
            }
        }
    }

    # 资源目录里没有、但运行时需要的可写目录,补建空目录。
    foreach ($rd in $runtimeDirs) {
        $p = Join-Path $DeployDir $rd
        if (-not (Test-Path -LiteralPath $p)) { New-Item -ItemType Directory -Path $p | Out-Null }
    }
}

# 把脚本/数据目录从「当前 worktree 的 git 仓库」部署到部署目录 —— 每次部署都重新覆盖,
# 改了仓库里的 lua/扩展再部署即生效。$ScriptDirs 全部入 git;二进制资源不经此函数。
# 旧版本曾把这些目录 junction 到资源目录,这里检测到 junction 只删链接、绝不动目标内容。
function Sync-RepoScriptDirs {
    param([string]$RepoRoot, [string]$DeployDir)

    foreach ($name in $ScriptDirs) {
        $src = Join-Path $RepoRoot $name
        if (-not (Test-Path -LiteralPath $src)) { continue }   # 仓库没有该目录就跳过
        $dst = Join-Path $DeployDir $name
        if (Test-Path -LiteralPath $dst) {
            $existing = Get-Item -LiteralPath $dst -Force
            if ($existing.Attributes -band [System.IO.FileAttributes]::ReparsePoint) {
                [System.IO.Directory]::Delete($dst)             # junction:只删链接
            } else {
                Remove-Item -LiteralPath $dst -Recurse -Force   # 真实目录:整删重铺
            }
        }
        Copy-Item -LiteralPath $src -Destination $dst -Recurse -Force
    }
    Write-Host "已从仓库部署脚本目录:$($ScriptDirs -join ' ')" -ForegroundColor Green
}

# 把翻译文件 sanguosha.qm 部署进部署目录。.qm 是 lrelease 从 builds/sanguosha.ts
# 编出的构建产物(落在仓库根),不是静态资源 —— 改了 .ts 就得重新编、重新覆盖。
# 注意:qmake 的 !build_pass 块只在 qmake 时跑 lrelease,增量构建不会重生成 .qm;
# 这里按 mtime 自己补编一次,确保不带 -Qmake 改翻译也能进游戏。
function Sync-RepoTranslation {
    param([string]$RepoRoot, [string]$DeployDir)

    $ts = Join-Path $RepoRoot 'builds\sanguosha.ts'
    $qm = Join-Path $RepoRoot 'sanguosha.qm'
    if (-not (Test-Path -LiteralPath $ts)) { return }

    # .qm 缺失或旧于 .ts 就重新编译(lrelease 取自 $env:Path 上的 Qt bin)。
    $stale = (-not (Test-Path -LiteralPath $qm)) -or
             ((Get-Item -LiteralPath $ts).LastWriteTimeUtc -gt (Get-Item -LiteralPath $qm).LastWriteTimeUtc)
    if ($stale) {
        & lrelease $ts -qm $qm
        if ($LASTEXITCODE -ne 0) { throw "lrelease 编译翻译失败" }
    }

    $dst = Join-Path $DeployDir 'sanguosha.qm'
    # 部署目录里可能残留旧版从 ResourceDir 硬链来的 .qm —— 先删链接再复制,
    # 直接 Copy -Force 写穿 hardlink 会污染共享源。
    if (Test-Path -LiteralPath $dst) { Remove-Item -LiteralPath $dst -Force }
    Copy-Item -LiteralPath $qm -Destination $dst -Force
    Write-Host "已部署 -> sanguosha.qm(翻译)" -ForegroundColor Green
}

# Qt6 版部署目录初始化。与 Initialize-DeployDir 同样幂等(已存在不覆盖),
# 区别:ResourceDir 里混着 Qt5 的运行时(DLL / 平台插件目录 / qml 目录),
# Qt6 一概不要 —— Qt6 运行时由 Deploy-Qt6Runtime 走 windeployqt6 另铺。
# 这里只把 modded 资源目录 junction 过去,松散 DLL 一律跳过。
function Initialize-DeployDirQt6 {
    param([string]$ResourceDir, [string]$DeployDir)

    if (-not (Test-Path -LiteralPath $DeployDir)) {
        New-Item -ItemType Directory -Path $DeployDir -Force | Out-Null
    }

    $runtimeDirs = @('dmp', 'record', 'listserver', 'etc')
    $runtimeFiles = @('config.ini')
    # ResourceDir 里属于 Qt5 运行时的目录 —— Qt6 不复用,windeployqt6 会铺自己的。
    $qt5RuntimeDirs = @('Qt', 'QtGraphicalEffects', 'QtQml', 'QtQuick', 'QtQuick.2',
        'bearer', 'gamepads', 'geometryloaders', 'iconengines', 'imageformats',
        'platforminputcontexts', 'platforms', 'qmltooling', 'renderplugins',
        'sceneparsers', 'sqldrivers', 'styles', 'translations', 'virtualkeyboard')
    $skip = @('QSanguosha.exe', 'crashreporter.exe', 'symbols')

    foreach ($item in (Get-ChildItem -LiteralPath $ResourceDir -Force)) {
        $name = $item.Name
        if ($skip -contains $name) { continue }
        $dst = Join-Path $DeployDir $name
        if (Test-Path -LiteralPath $dst) { continue }

        if ($item.PSIsContainer) {
            if ($qt5RuntimeDirs -contains $name) { continue }   # Qt5 运行时,跳过
            if ($runtimeDirs -contains $name) {
                New-Item -ItemType Directory -Path $dst | Out-Null
            } else {
                New-Item -ItemType Junction -Path $dst -Target $item.FullName | Out-Null
            }
        } else {
            if ($item.Extension -eq '.dll') { continue }   # DLL 一律跳过(Qt5 的不能用)
            if ($runtimeFiles -contains $name) {
                Copy-Item -LiteralPath $item.FullName -Destination $dst -Force
            } else {
                try {
                    New-Item -ItemType HardLink -Path $dst -Target $item.FullName -ErrorAction Stop | Out-Null
                } catch {
                    Copy-Item -LiteralPath $item.FullName -Destination $dst -Force
                }
            }
        }
    }

    foreach ($rd in $runtimeDirs) {
        $p = Join-Path $DeployDir $rd
        if (-not (Test-Path -LiteralPath $p)) { New-Item -ItemType Directory -Path $p | Out-Null }
    }
}

# 给 Qt6 部署目录铺运行时:windeployqt6 拷 Qt6 DLL / 插件 / qml,
# 再从 ResourceDir 拷 FMOD / freetype 等与 Qt 版本无关的第三方 DLL。
# windeployqt6 幂等,每次部署都跑一遍 —— .pro 新增 Qt 模块也能自动跟上。
function Deploy-Qt6Runtime {
    param([string]$ResourceDir, [string]$DeployDir, [string]$Qt6Bin)

    $windeploy = Join-Path $Qt6Bin 'windeployqt6.exe'
    if (-not (Test-Path $windeploy)) {
        $windeploy = Join-Path $Qt6Bin 'windeployqt.exe'
    }
    if (-not (Test-Path $windeploy)) { throw "找不到 windeployqt:$Qt6Bin" }

    Write-Host "-- windeployqt6 --" -ForegroundColor Yellow
    & $windeploy --release --compiler-runtime --no-translations (Join-Path $DeployDir 'QSanguosha.exe') | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "windeployqt6 失败" }

    # FMOD / freetype 及其传递依赖 —— 与 Qt 版本无关,直接取 ResourceDir 里的。
    # 放在 windeployqt 之后拷,GCC 运行时以 ResourceDir 的版本为准(向后兼容)。
    $thirdParty = @('fmodex64.dll', 'libfreetype-6.dll', 'libpng16-16.dll',
        'libharfbuzz-0.dll', 'libbrotlicommon.dll', 'libbrotlidec.dll', 'libbz2-1.dll',
        'libgraphite2.dll', 'zlib1.dll', 'libglib-2.0-0.dll', 'libgio-2.0-0.dll',
        'libgmodule-2.0-0.dll', 'libgobject-2.0-0.dll', 'libintl-8.dll', 'libiconv-2.dll',
        'libcharset-1.dll', 'libpcre2-8-0.dll', 'libgcc_s_seh-1.dll', 'libstdc++-6.dll',
        'libwinpthread-1.dll', 'libatomic-1.dll', 'libgomp-1.dll', 'libquadmath-0.dll')
    $copied = 0
    foreach ($d in $thirdParty) {
        $src = Join-Path $ResourceDir $d
        if (Test-Path -LiteralPath $src) {
            Copy-Item -LiteralPath $src -Destination (Join-Path $DeployDir $d) -Force
            $copied++
        }
    }
    Write-Host "已部署 Qt6 运行时 + $copied 个第三方 DLL" -ForegroundColor Green
}

# 杀掉指定部署目录下正在运行的游戏 / 调试器(用带尾分隔符的前缀比较,
# 避免 QSanguosha-local 误杀 QSanguosha-local__xxx)。
function Stop-DeployProcesses {
    param([string]$DeployDir)

    $prefix = $DeployDir.TrimEnd('\') + '\'
    $pids = New-Object System.Collections.Generic.List[int]

    Get-Process QSanguosha -ErrorAction SilentlyContinue | Where-Object {
        $_.Path -and $_.Path.StartsWith($prefix, [System.StringComparison]::OrdinalIgnoreCase)
    } | ForEach-Object { $pids.Add($_.Id) }

    # gdb 的 exe 路径是公用的,按命令行(含 exe 路径)区分。
    Get-CimInstance Win32_Process -Filter "Name='gdb.exe' OR Name='gdborig.exe'" -ErrorAction SilentlyContinue |
        Where-Object { $_.CommandLine -and $_.CommandLine -like "*$prefix*" } |
        ForEach-Object { $pids.Add([int]$_.ProcessId) }

    foreach ($procId in ($pids | Select-Object -Unique)) {
        $p = Get-Process -Id $procId -ErrorAction SilentlyContinue
        if ($p) {
            Write-Host "结束进程 $($p.ProcessName) (PID $procId)" -ForegroundColor Yellow
            try { Stop-Process -Id $procId -Force -ErrorAction Stop } catch { }
        }
    }
}

# ============================ 单架构构建 + 部署 ============================

$basePath    = $env:Path
$lowerConfig = $Config.ToLower()
$makefile    = "Makefile.$Config"

# 构建并(可选)部署一个架构。返回构建产物 exe 的路径。
function Invoke-BuildArch {
    param([string]$ArchName)

    if ($Qt6) {
        $qtBin    = $Qt6Bin
        $mingwBin = $Qt6MingwBin
        $buildDir = Join-Path $RepoRoot 'build_qt6_x64'
    } elseif ($ArchName -eq 'x64') {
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

    $deployDir   = Resolve-DeployDir $ArchName
    $srcExe      = Join-Path $buildDir "$lowerConfig\QSanguosha.exe"
    $forceQmake  = $Qmake -or (-not (Test-Path $buildDir))

    Write-Host ""
    Write-Host "========== $ArchName / $Config ==========" -ForegroundColor Cyan
    Write-Host "Qt:     $qtBin"
    Write-Host "构建:   $buildDir"
    if ($Deploy) { Write-Host "部署:   $deployDir" }

    if (-not (Test-Path $buildDir)) { New-Item -ItemType Directory -Path $buildDir | Out-Null }
    $env:Path = "$qtBin;$mingwBin;$basePath"

    # ---- 构建 ----
    Push-Location $buildDir
    try {
        if ($forceQmake -or -not (Test-Path (Join-Path $buildDir $makefile))) {
            Write-Host "-- qmake --" -ForegroundColor Yellow
            & qmake (Join-Path $RepoRoot 'QSanguosha.pro') -spec win32-g++ "CONFIG+=$lowerConfig"
            if ($LASTEXITCODE -ne 0) { throw "[$ArchName] qmake 失败" }
        }
        if ($Clean) {
            $pch = Join-Path $buildDir "$lowerConfig\pch.h.gch"
            if (Test-Path $pch) { Remove-Item -Recurse -Force $pch; Write-Host "已清 PCH" -ForegroundColor Yellow }
        }
        Write-Host "-- make -j$env:NUMBER_OF_PROCESSORS -f $makefile --" -ForegroundColor Yellow
        & mingw32-make "-j$env:NUMBER_OF_PROCESSORS" -f $makefile
        if ($LASTEXITCODE -ne 0) { throw "[$ArchName] make 失败(退出码 $LASTEXITCODE)" }
    } finally {
        Pop-Location
    }
    if (-not (Test-Path $srcExe)) { throw "[$ArchName] 构建产物缺失:$srcExe" }
    $info = Get-Item $srcExe
    Write-Host ("[$ArchName] 构建完成:{0:N0} 字节  {1}" -f $info.Length, $info.LastWriteTime) -ForegroundColor Green

    # ---- 剥符号(Release 默认行为,与是否部署无关)----
    # -NoStrip 保留 -g1 调试信息于 exe 内,供采样剖析器(Very Sleepy 等)按函数名归类。
    if ($Config -eq 'Release' -and -not $NoStrip) {
        Invoke-StripSymbols -BuildDir $buildDir -Exe $srcExe -MingwBin $mingwBin -BuildId $BuildId
    }

    # ---- 部署 ----
    if ($Deploy) {
        if (-not (Test-Path -LiteralPath $cfg.ResourceDir)) {
            throw "资源目录不存在:$($cfg.ResourceDir)(编辑 $ConfigPath 或 build.ps1 -Reconfigure)"
        }
        Stop-DeployProcesses -DeployDir $deployDir
        if ($Qt6) {
            Initialize-DeployDirQt6 -ResourceDir $cfg.ResourceDir -DeployDir $deployDir
        } else {
            Initialize-DeployDir -ResourceDir $cfg.ResourceDir -DeployDir $deployDir
        }
        Sync-RepoScriptDirs -RepoRoot $RepoRoot -DeployDir $deployDir
        Sync-RepoTranslation -RepoRoot $RepoRoot -DeployDir $deployDir

        Write-Host "提示:image/audio/font 等资源以目录 junction 接入。要换成自己改的资源," -ForegroundColor DarkYellow
        Write-Host "      删掉对应 junction 再拷自己的进去即可(部署目录已存在的资源目录不会被覆盖)。" -ForegroundColor DarkYellow
        Write-Host "      删 junction 务必用 'cmd /c rmdir <路径>',勿用 Remove-Item -Recurse —— 后者会" -ForegroundColor DarkYellow
        Write-Host "      顺着链接删掉共享源目录的内容,连累所有 worktree。" -ForegroundColor DarkYellow

        $dstExe = Join-Path $deployDir 'QSanguosha.exe'
        if (Test-Path $dstExe) {
            try {
                Copy-Item $srcExe $dstExe -Force -ErrorAction Stop
            } catch {
                # 旧 exe 被占用(如 gdb 仍持句柄):改名让路再拷。
                $stale = Join-Path $deployDir "QSanguosha.exe.busy.$(Get-Random)"
                Rename-Item $dstExe $stale -Force
                Write-Host "旧 exe 被占用,已改名为 $(Split-Path $stale -Leaf)" -ForegroundColor Yellow
                Copy-Item $srcExe $dstExe -Force
            }
        } else {
            Copy-Item $srcExe $dstExe -Force
        }
        Write-Host "已部署 -> $dstExe" -ForegroundColor Green

        if ($Qt6) {
            # Qt6:windeployqt6 铺运行时 + 第三方 DLL。
            Deploy-Qt6Runtime -ResourceDir $cfg.ResourceDir -DeployDir $deployDir -Qt6Bin $Qt6Bin
            if ($Config -eq 'Release') {
                # crashreporter 是纯 Win32 helper(CONFIG -= qt,不依赖 Qt),
                # 用当前 PATH 上的 Qt6 配套 MinGW 工具链构建即可。
                Build-CrashReporter -DeployDir $deployDir
                # 剥符号产出的符号 zip 随部署放进 dmp\(供事后崩溃符号化)。
                $symZip  = Join-Path $buildDir "symbols\QSanguosha-$BuildId.debug.zip"
                if (Test-Path $symZip) {
                    Copy-Item $symZip (Join-Path $deployDir 'dmp') -Force
                    Write-Host "已部署 -> dmp\$(Split-Path $symZip -Leaf)" -ForegroundColor Green
                } else {
                    Write-Host "警告:符号 zip 不存在,未随部署放入 dmp:$symZip" -ForegroundColor Yellow
                }
            }
        }
        # Release:构建并部署崩溃报告器,并把符号 zip 随发行包放进 dmp\ ——
        # 它供开发者事后符号化,也供玩家在开发者本地符号丢失时回传(crash 包不带符号)。
        elseif ($Config -eq 'Release') {
            Build-CrashReporter -DeployDir $deployDir

            $symZip = Join-Path $buildDir "symbols\QSanguosha-$BuildId.debug.zip"
            if (Test-Path $symZip) {
                # dmp\ 只保留当前这一版的符号包 —— 部署目录代表当前能跑的游戏,
                # 历史版本的符号包堆在这里没意义,先清旧的再拷。
                $dmpDir = Join-Path $deployDir 'dmp'
                Get-ChildItem -LiteralPath $dmpDir -Filter 'QSanguosha-*.debug.zip' -ErrorAction SilentlyContinue |
                    ForEach-Object { Remove-Item $_.FullName -Force }
                Copy-Item $symZip $dmpDir -Force
                Write-Host "已部署 -> dmp\$(Split-Path $symZip -Leaf)" -ForegroundColor Green
            } else {
                Write-Host "警告:符号 zip 不存在,未随发行包部署:$symZip" -ForegroundColor Yellow
            }
        }
    }

    return $srcExe
}

# ============================ 主流程 ============================

$archs = if ($Arch -eq 'Both') { @('x86', 'x64') } else { @($Arch) }

# build id —— 每次构建前按当前 git HEAD 刷新 build_id.h。符号包文件名与 exe
# 内嵌的 id 都源自这一个值,保证崩溃符号化永远对得上。
$BuildId = Get-CurrentBuildId
Write-BuildIdHeader -BuildId $BuildId

$builtExe = @{}
foreach ($a in $archs) { $builtExe[$a] = Invoke-BuildArch $a }

# ---- 启动(-Run / -Gdb)----
if ($Run -or $Gdb) {
    $runArch   = if ($archs -contains 'x64') { 'x64' } else { $archs[0] }
    $deployDir = Resolve-DeployDir $runArch
    if (-not (Test-Path -LiteralPath $deployDir)) {
        throw "部署目录不存在:$deployDir —— 先跑一次 build.ps1 -Deploy。"
    }
    $mingwBin = if ($Qt6) {
        $Qt6MingwBin
    } elseif ($runArch -eq 'x64') {
        Join-Path $QtRoot 'Tools\mingw730_64\bin'
    } else {
        Join-Path $QtRoot 'Tools\mingw730_32\bin'
    }

    # Qt6:把 Qt6 / MinGW bin 放进 PATH —— 原地运行的 exe 与 gdb 都要找到 Qt6 DLL。
    if ($Qt6) { $env:Path = "$Qt6Bin;$Qt6MingwBin;$basePath" }

    if ($Deploy) {
        # 跑部署目录里的 exe。
        $runExe = Join-Path $deployDir 'QSanguosha.exe'
    } else {
        # 原地跑:exe 取自构建目录,工作目录设为部署目录以加载资源/插件。
        $runExe = $builtExe[$runArch]
        $env:QML2_IMPORT_PATH = $deployDir
        $env:QT_PLUGIN_PATH   = $deployDir
        Write-Host "== 原地运行(未部署)exe=$runExe ==" -ForegroundColor Cyan
    }

    Push-Location $deployDir
    try {
        if ($Gdb) {
            & (Join-Path $mingwBin 'gdb.exe') $runExe
        } else {
            & $runExe
        }
    } finally {
        Pop-Location
    }
}

Write-Host ""
Write-Host "完成。" -ForegroundColor Green
