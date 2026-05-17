# Worktree 隔离部署 — 设计文档

日期:2026-05-16(部署脚本 2026-05 已实现并按现状校对)
状态:已实现 —— 脚本后更名为 `build.ps1` 并入库为 `scripts/build.ps1`
范围:`scripts/build.ps1`(已入库)

## 背景与问题

同时在多个 git worktree 里开发不同功能时,每个 worktree 都要 build + deploy 才能测试。改造前的 `build-and-deploy.ps1`(即今 `scripts/build.ps1` 的前身):

1. **杀进程按进程名全局杀** —— `Get-Process QSanguosha,gdb,gdborig` 不区分是哪个 worktree 的进程。
2. **部署目录按 arch 写死** —— x64 永远是 `e:\games\QSanguosha-local`,x86 永远是 `QSanguosha-local-x86`。

结果:worktree A 的 build-and-deploy 会杀掉 worktree B 正在跑的游戏 / 调试器,并把自己的 exe 覆盖到同一个部署目录,两个功能的测试互相串味。

## 目标

- 每个 worktree 有**独立的部署目录**和**独立的游戏进程**,build-and-deploy 互不干扰。
- **主 worktree 行为完全不变**,向后兼容现有使用习惯。
- **不全量复制**:全量拷一份要 ~1.3G/worktree,只隔离真正需要隔离的东西,其余共享。

## 非目标

- 不改 32/64 位构建、qmake、make 流程。
- 不自动探测 Qt 模块变更(见"边角情况")。
- worktree 的创建 / 清理工作流 —— 另起一个 `qsanguosha-worktree-dev` skill 承载,不在本 spec。

## 方案

### 1. worktree 识别与部署目录派生

脚本启动时用 git 判断当前 worktree:

- `$RepoRoot` = `git -C $PSScriptRoot rev-parse --show-toplevel`(当前 worktree 根)。
- **主 worktree 判定**:`git rev-parse --absolute-git-dir` 与 `git rev-parse --git-common-dir`(解析为绝对路径后)指向同一处 → 主 worktree;不同 → linked worktree。
- **部署目录派生**(`$BaseDeploy` 为原写死值 `QSanguosha-local` / `QSanguosha-local-x86`):
  - 主 worktree → `$BaseDeploy`(不变)。
  - linked worktree → `${BaseDeploy}__<worktree文件夹名>`,例如 `QSanguosha-local__feat-x`。
- 新增 `-DeployTag <名>` 参数:手动覆盖派生结果,部署到 `${BaseDeploy}__<DeployTag>`。优先级高于自动派生。
- **worktree 名清洗**:取 `$RepoRoot` 叶子目录名,把 `[^\w.-]` 替换成 `_`,避免非法路径字符。

构建目录 `build_mingw_x64/` / `build_mingw_x86/` 本来就在各 worktree 内,天然隔离,不动。

### 2. 部署目录怎么拼起来

部署目录每次 `build.ps1 -Deploy` 都按以下来源重新拼装(幂等,可反复跑):

| 内容 | 来源 | 方式 |
|---|---|---|
| `QSanguosha.exe`、`crashreporter.exe` | 当前 worktree 的 build 产物 | 真实写入 |
| 脚本/数据目录:`lua extensions extension-doc scenarios ui-script lang qss skins etc doc` | **当前 worktree 的 git 仓库** | 每次部署真实复制并**覆盖**(`Sync-RepoScriptDirs`) |
| 二进制资源:`image audio font diy` + Qt 运行时(`platforms/`、`QtQuick/`、`translations/` 等)+ 根目录 `.dll`、`opengl32sw.dll`、`*.qm` | 资源目录 `$ResourceDir` | 目录 junction / 文件 hardlink,**已存在不覆盖**(`Initialize-DeployDir`) |
| 运行时目录 `dmp record listserver` | —— | 部署目录内建空目录 |
| `config.ini` | 资源目录 | 真实复制一份(各部署目录设置独立) |
| `symbols/` | —— | 不部署;当前版本符号 zip 另放进 `dmp/` |

两个来源各司其职:

- **脚本/数据来自 git 仓库** —— 改了仓库里的 lua/扩展再部署即生效,每个 worktree 跑的就是它自己 checkout 的那套。合计仅 ~12M,每次整体覆盖代价可忽略。`etc/`(含 AI 选将权重表与预置自定义场景)也在其中。
- **二进制资源来自资源目录** —— image/audio/字体/diy/Qt 运行时,大、只读、各 worktree 相同,以 junction(目录)/ hardlink(文件)共享,免管理员、不占额外空间,且不入 git。`Initialize-DeployDir` 对部署目录里已存在的条目一律不覆盖。

**为何脚本从 git 仓库部署**:资源目录 `QSanguosha-local` 里的脚本是某次旧发行版的快照;git 仓库里的 `lua/`、`extensions/` 才是当前持续维护、且彼此配套的版本。早先部署从资源目录取脚本 → 游戏一直跑旧脚本、改仓库代码看不到效果。改为从仓库部署后,仓库即唯一脚本源,「改仓库 → 部署 → 生效」成立,worktree 隔离也天然实现(各跑各的 checkout)。

> 早期曾因「仓库 lua 是上游版、与 modded 扩展不配套会进对局崩溃」而坚持不部署仓库脚本。那是 git 仓库尚未纳入 modded 脚本时的情况;现在仓库的 `lua/` 与 `extensions/` 由同一维护者配套提交,是一套自洽代码,该顾虑已不成立。

### 3. 幂等性与手动替换资源

每次部署都完整跑一遍上面的拼装,没有「首次/增量」之分,也不依赖标记文件:

- **脚本目录** —— `Sync-RepoScriptDirs` 总是从仓库重新覆盖(检测到旧的 junction 只删链接、绝不动目标内容)。
- **二进制资源** —— `Initialize-DeployDir` 对部署目录里已存在的条目一律跳过。所以想换成自己改过的资源(如 `image/`):删掉那个 junction、把自己的真实目录拷进去即可,后续部署不再覆盖、不重新链接。删 junction 用 `cmd /c rmdir`,勿用 `Remove-Item -Recurse`(会顺链接删掉共享源内容)。

**主 worktree**:部署目录就是 `$BaseDeploy`(即资源目录本身)。二进制资源条目早已存在 → 全部跳过;脚本目录照常被仓库版覆盖;exe 真实写入。

### 4. 进程隔离

杀进程从"按进程名全局杀"改为"按本 worktree 部署目录过滤":

- `QSanguosha.exe`:`Get-Process QSanguosha | Where-Object { $_.Path -like "$DeployDir\*" }`。
- `gdb` / `gdborig`:`Get-CimInstance Win32_Process` 取 `CommandLine`,匹配命令行含 `$DeployDir` 的实例,杀其 `ProcessId`。
- 容错保留(进程列表是快照,杀 gdb 连带带走 gdborig)。

只杀本 worktree 的进程,其它 worktree 正在跑的游戏不受影响。

### 5. RunInPlace / Gdb / Run

`-RunInPlace`、`-Gdb`、`-Run` 分支里用到的 CWD、`QT_PLUGIN_PATH`、`QML2_IMPORT_PATH` 等仍指向 `$DeployDir`,逻辑不变 —— `$DeployDir` 已是 worktree 专属派生值,自动正确。

## 边角情况

**新增 Qt 模块** —— 某 worktree 在 `.pro` 里 `QT += xxx`,exe 依赖一个共享目录里没有的新 DLL,游戏起不来。脚本**不自动探测**(判断"游戏是否因缺 DLL 启动失败"不可靠)。处理方式:

- 人工流程:
  1. 往主目录 `$BaseDeploy`(资源目录)跑一次 `windeployqt` 补全新 DLL。
  2. 重新部署该 worktree —— `Initialize-DeployDir` 只对「部署目录里尚不存在」的条目动手,资源目录里新增的 DLL 正好满足,会被 hardlink 进部署目录。

**共享源 `$BaseDeploy` 被删 / 大改** —— junction 的目录会断;hardlink 的文件不受影响(内容在所有链接清空前都在)。已知代价,接受。

**worktree 部署目录清理** —— worktree 用完后删 `${BaseDeploy}__*` 目录(每个 ~280M),归后续 `qsanguosha-worktree-dev` skill,不在本 spec。

## 磁盘占用

每个 linked worktree 部署目录实际占盘 ≈ 已剥符号的 `QSanguosha.exe` ~20M + 脚本/数据类 ~12M + `config.ini`,再加随发行包放进 `dmp/` 的崩溃符号 zip ~12M ≈ **~45M**(全量复制需 ~1.3G)。`audio/`/`image/`/`font/` 与 Qt 运行时全部 junction / hardlink 共享,零额外空间;junction / hardlink 均瞬时完成。

## 验证

- **主 worktree** 跑 `.\scripts\build.ps1 -Deploy`:部署目录仍为 `QSanguosha-local`,exe 与脚本目录刷新、二进制资源不动。
- **linked worktree** 跑:部署到 `QSanguosha-local__<名>`;目录中 `audio/`/`image/` 为 junction,`lua/`/`extensions/`/`etc/` 为真实目录、内容与该 worktree 的 git 仓库一致。
- 改当前 worktree 仓库的某个 `lua/` 文件 → 部署 → 游戏内生效。
- 两个 linked worktree 各跑一个游戏,对其一跑 `build.ps1 -Deploy`,**另一个游戏不被杀**。
- `-DeployTag custom` → 部署到 `QSanguosha-local__custom`。
- x86(`-Arch x86`)同样派生 `QSanguosha-local-x86__<名>`。
