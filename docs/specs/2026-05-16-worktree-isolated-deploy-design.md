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

### 2. 部署目录布局与首次初始化

引入"首次初始化"判定:**linked worktree 的部署目录不存在,或缺少标记文件 `.worktree-deploy`** → 执行首次初始化,以主目录 `$BaseDeploy` 为模板源。

首次初始化把模板源的每个条目按以下规则归类。脚本/运行时目录用**显式清单**列出,其余一律默认 junction —— modded build 新增的大体积资源目录会安全地默认共享,不会被误复制撑大部署目录。

**归类(按优先级匹配):**

| 优先级 | 匹配 | 处理 | 理由 |
|---|---|---|---|
| 1 | `QSanguosha.exe`、`crashreporter.exe`、`symbols/` | 跳过,不预置 | exe / crashreporter.exe 由 build 步骤真实写入;`symbols/` 不部署,当前版本的符号 zip 另行放进 `dmp/` |
| 2 | 脚本/数据目录:`lua/ extensions/ extension-doc/ diy/ scenarios/ ui-script/ lang/ qss/ skins/ etc/ doc/` | 真实复制(modded 那一套,**不做仓库脚本 overlay**) | 纯文本/代码,合计 ~12M,隔离代价小;每个 worktree 拿到一份独立、可单独改的 *modded* 脚本。`etc/` 含 AI 选将权重表与自定义场景,真实复制保证静态数据在位、玩家新建场景写入各自副本 |
| 3 | 运行时目录 `dmp/ record/ listserver/` → 建空目录;`config.ini` 文件 → 真实复制一份 | 真实(空/复制) | 两个 worktree 同时跑不抢同一份配置/录像/dump |
| 4 | 其它一切(默认):`audio/ image/ font/` + Qt 运行时(插件目录、QML 模块、`translations/` 等)+ 根目录所有 `.dll`、`opengl32sw.dll`、`qt_zh_CN.qm`、`sanguosha.qm` | 目录 → directory junction;文件 → hardlink | 跨 worktree 完全相同;免管理员、零额外空间 |

> 注:`sanguosha.qm` 虽是构建期 `lrelease` 产物,但 `build.ps1` 的部署逻辑**从不部署它**(主 worktree 也用 `$BaseDeploy` 里那份)。为与主 worktree 行为一致,这里归为共享 hardlink,不当构建产物处理。

默认归到"共享"的好处:Qt 运行时的目录清单又长又随 Qt 版本变,枚举不可靠;反过来"需隔离/独立"的清单(脚本 + 运行时)短且稳定。modded build 新增 Qt-ish 资源目录会自动共享(正确)。

**链接方式**(均免管理员、目标盘 `e:` 同盘):
- 目录:`New-Item -ItemType Junction`。
- 文件:`New-Item -ItemType HardLink`。

初始化完成后写入标记文件 `.worktree-deploy`(可记录模板源路径、初始化时间,便于排查)。

**主 worktree 例外**:部署目录就是 `$BaseDeploy` 本身,它本来就是完整目录,**不做初始化**,只走原有"拷 exe"逻辑。

### 3. 增量部署

linked worktree 非首次部署(`.worktree-deploy` 已存在):

- 真实覆盖 `QSanguosha.exe`(`Copy-Item -Force`)。
- 首次初始化铺好的 modded 脚本、共享目录、运行时目录都不动。

> **为何不 overlay 仓库脚本**:早期设计曾在每次部署后把当前 worktree 仓库的 `lua/`、`lang/`
> 覆盖到部署目录,本意是让 worktree 的脚本改动能直接测。但实测仓库的 `lua/` 是**上游版本**,
> 与 `QSanguosha-local` 里那套 **modded** 脚本是两套分叉的代码(44/77 个 lua、58/104 个 lang
> 文件实质不同,且 `config.lua`/`sanguosha.lua` 等核心文件结构都不一样)。modded 脚本内部
> 自洽,把部分上游文件插进去会破坏自洽性,**进对局崩溃**。因此彻底取消 overlay:部署目录里
> 的脚本始终是纯 modded。要在 modded 环境测 lua 改动,应直接改部署目录里那份 modded `lua/`。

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

- 人工流程写进 `CLAUDE.local.md` + `build.ps1` 头注释:
  1. 往主目录 `$BaseDeploy` 跑一次 `windeployqt` 补全新 DLL。
  2. 删掉该 worktree 部署目录的 `.worktree-deploy` 标记文件(或整个目录),下次部署会重新 init,重新 hardlink 出新 DLL。

**共享源 `$BaseDeploy` 被删 / 大改** —— junction 的目录会断;hardlink 的文件不受影响(内容在所有链接清空前都在)。已知代价,接受。

**worktree 部署目录清理** —— worktree 用完后删 `${BaseDeploy}__*` 目录(每个 ~280M),归后续 `qsanguosha-worktree-dev` skill,不在本 spec。

## 磁盘占用

每个 linked worktree 部署目录实际占盘 ≈ 已剥符号的 `QSanguosha.exe` ~20M + 脚本/数据类 ~12M + `config.ini`,再加随发行包放进 `dmp/` 的崩溃符号 zip ~12M ≈ **~45M**(全量复制需 ~1.3G)。`audio/`/`image/`/`font/` 与 Qt 运行时全部 junction / hardlink 共享,零额外空间;junction / hardlink 均瞬时完成。

## 验证

- **主 worktree** 跑 `.\scripts\build.ps1 -Deploy`:部署目录仍为 `QSanguosha-local`,流程与改造前一致(回归)。
- **linked worktree** 跑:部署到 `QSanguosha-local__<名>`;首次后目录中 `audio/`/`image/` 为 junction、`lua/`/`etc/` 为真实目录、`.worktree-deploy` 标记存在。
- 两个 linked worktree 各跑一个游戏,对其一跑 `build.ps1 -Deploy`,**另一个游戏不被杀**。
- `-DeployTag custom` → 部署到 `QSanguosha-local__custom`。
- x86(`-Arch x86`)同样派生 `QSanguosha-local-x86__<名>`。
