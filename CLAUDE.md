# CLAUDE.md

本文件为 Claude Code(claude.ai/code)在本仓库工作时提供上下文。

## 提交规范

commit message 用中文。

**标题行**:讲清楚**修复/改善了什么问题**,不要堆专业术语。括号里可补充触发场景,方便日后回查。

**正文(body)**:需要展开的内容放这里 —— 触发条件细节、根因、技术名词解释、影响范围、为什么这么改、相关 issue 等。标题保持简洁,细节进 body。

示例:
- `fix: 武将不够选时不再闪退(开少量扩展包/禁将过多/国战分配时触发)`
- `fix: 4K 屏下界面不再糊成马赛克`
- `docs: 增加 trainer 设计稿`

避免标题里堆术语,例如 `fix: getRandomGenerals 武将池不足时 clamp,不再 fatal Q_ASSERT` —— 这种说明放 body,标题改成讲影响的版本。`update engine.cpp` 这种等于没说的更不行。

### 多行 commit message 的坑

Bash 工具跑的是 POSIX shell,**不是 PowerShell**。给 `git commit` 传多行 message 时**不要**用 PowerShell 的 here-string 语法 `@'...'@` —— Bash 不认,会把开头的 `@` 当字面字符混进标题里(标题变成 `@ docs: ...`)。Bash 里写多行 message 用多个 `-m`(一个标题、一个 body),或 `$'...'`、here-doc。`@'...'@` 只在 PowerShell 工具里用。

## 项目概览

QSanguosha-v2(太阳神三国杀)是一个开源三国杀网络游戏的 C++/Qt 克隆。Qt 5.x(5.12 / 5.14 均可构建,见下文),FMOD 音频引擎,Lua 作 AI 与扩展脚本语言,SWIG 把 C++ 引擎暴露给 Lua。

## 目录结构

### 源码仓库 ≠ 游戏部署版本

先分清两个概念,后面反复用到:

- **源码仓库**(本仓库)—— 全部**源文件**:C++ 引擎代码、Lua 脚本与 AI、`extensions/` 扩展包、`scenarios/` 剧本说明、`etc/` 配置、`lang/` 翻译、`qss/` 样式、文档等。**不含**图片、音频、皮肤贴图、字体等二进制资源 —— 这些体积大、不适合进 git。
- **游戏部署版本** —— 源码编译出的 `QSanguosha.exe` 加一整份资源(图片/音频/皮肤贴图/字体)拼成的、可直接双击运行的目录。资源不在 git 里,需另行获取(见 `CLAUDE.local.md` 描述的 modded 部署目录,或从老 release 提取)。

换句话说:`git clone` 拿到的是「能编译的源码」,不是「能玩的游戏」;要跑起来还得叠加一份资源。`scripts/build.ps1 -Deploy` 做的正是「编译 + 把资源链接进部署目录」这件事。

> 2026-05 这次上游「数据更新」之前,`extensions/`、`extension-doc/`、`scenarios/`、`etc/`、`ui-script/`、`doc/` 只存在于本地 modded 部署目录,不在 git 里 —— 当时只有 C++ 代码进仓库,Lua 与资源都在 modded 目录单独维护。该次上传后,**除图片/音频/皮肤贴图/字体等二进制资源外,所有源文件都已进仓库**。

### 顶层目录一览

| 目录 | 说明 |
|------|------|
| `src/` | C++ 引擎、Qt UI、服务端/客户端源码。内部结构详见下文「整体架构」。 |
| `swig/` | SWIG 接口文件(`*.i`),把 C++ 引擎暴露给 Lua;`sanguosha_wrap.cxx` 构建期生成,不入库。 |
| `lua/` | Lua 入口与运行时脚本:`sanguosha.lua` 入口、`config.lua` 配置、`sgs_ex.lua` 技能/卡牌工厂、`ai/` 各扩展 AI、`lib/`、`qss/`。 |
| `extensions/` | **纯 Lua 扩展包** —— 大批扩展武将/技能/卡牌定义(新将、神话杀、十周年、海外版等)。启动时由 `lua/sanguosha.lua` 自动扫描加载,无需编译。 |
| `extension-doc/` | DIY 扩展开发教程与接口示例(Lua 编写的入门文档)。仅供阅读参考,不参与运行。 |
| `scenarios/` | 各剧本模式(乱斗/Boss/官渡/樊城/僵尸等)的图文说明 HTML,游戏内剧本介绍界面展示。 |
| `etc/` | AI 选将权重与优先级数据(`loyalist/rebel/renegade.txt`、`double-generals.txt`、`1v1/3v3-priority.txt`)、自定义场景配置 `customScenes/`。 |
| `ui-script/` | 运行时加载的 QML 界面脚本(开场动画、特效等)。 |
| `lang/` | 各扩展/模式的中文字符串(武将台词、技能描述),Lua 表形式。 |
| `qss/` | Qt 样式表(QSS),界面主题与配色。 |
| `builds/` | `sanguosha.ts` 翻译源,构建时 `lrelease` 生成 `sanguosha.qm`。 |
| `doc/` | 杂项文档:通信协议说明 `protocol.txt`、AI 策略/对局参考数据等。 |
| `docs/` | 本项目自己的开发文档:`specs/` 设计稿(入库)、`plans/` 实现计划稿(本地,gitignore)。 |
| `skins/` | 皮肤的布局/图片映射 JSON 配置(`*.layout.json` / `*.image.json` 等)。**皮肤贴图本身是资源,不在 git。** |
| `resource/` | Android 打包资源、应用图标(`icon.rc`)等构建期资源。 |
| `lib/` | 各平台 FMOD import lib / 动态库(Windows `.a`、Android `.so`、Linux/macOS)。 |
| `include/` | 第三方库头文件(FMOD、freetype、vld)。 |
| `crashreporter/` | 独立的崩溃报告器子项目(玩家崩溃后打包诊断包)。 |
| `listserver/` | 游戏大厅/服务器列表服务(Node.js)。 |
| `scripts/` | 开发脚本:`build.ps1` 一体化构建、`unpack-crash.ps1` 崩溃报告解包。 |
| `dmp/` | Breakpad 崩溃 dump 输出目录。 |

> 图片、音频、皮肤贴图、字体等二进制资源**不在以上任何目录的 git 内容里** —— 运行游戏时它们来自部署版本叠加的那份资源。

## 构建

项目用 qmake,主构建文件 `QSanguosha.pro`。

### 依赖

- **Qt 5.12+ MinGW**(同时支持 5.12 i686 32 位 和 5.14 mingw73_64 64 位;新版 Qt 同款 mingw 配置应该也行)
- **MinGW GCC 7.3+**(随 Qt 一起装即可)
- **SWIG**:Linux/macOS 用包管理装(`apt install swig` / `brew install swig`,`.pro` 会从 PATH 找 `swig`);**Windows 需手动下** swigwin(<https://www.swig.org/download.html>),解压把内容放到 `tools/swig/`,使 `tools/swig/swig.exe` 可用。`tools/` 不进 git。
- **FMOD Ex**:64 位 `fmodex64.dll`,32 位 `fmodex.dll`。仓库 `lib/win/MinGW*/` 下提供对应 import lib;运行时 DLL 需另行获取(FMOD 官方旧版或 dll-files.com)。
- **(Windows 32 位旧版本可选)freetype + 传递依赖**:`libfreetype-6.dll` 及 `libpng / harfbuzz / brotli / zlib / glib2 / gettext / pcre2 / libiconv / graphite2 / bzip2`。可从 MSYS2 mingw32/mingw64 包抽出,部署到 exe 同目录。

### Windows(MinGW)

```powershell
$env:Path = "<QT_DIR>\<VER>\<MINGW>\bin;<QT_DIR>\Tools\<MINGW>\bin;" + $env:Path
mkdir build_mingw; cd build_mingw
qmake ..\QSanguosha.pro -spec win32-g++ "CONFIG+=debug"
mingw32-make -j$env:NUMBER_OF_PROCESSORS -f Makefile.Debug
```

把 `<QT_DIR>` 替成本地 Qt 安装,`<VER>` 与 `<MINGW>` 按所用版本(如 `5.14.2\mingw73_64`)。

构建期间 `.pro` 的 `!build_pass` 块会自动:
1. `lrelease builds/sanguosha.ts -qm sanguosha.qm` 生成翻译。
2. 调 swig 重新生成 `swig/sanguosha_wrap.cxx`(Windows 用 `tools/swig/swig.exe`,其他平台用 PATH 上的 `swig`)。

改 `swig/*.i` 后下次 qmake/构建自动重生成 wrapper;只改 `.cpp/.h` 不要手工编辑 `sanguosha_wrap.cxx`。

可选 `CONFIG` 开关:`audio`(FMOD 音频,Debug/Release 默认都开)、`lua`(Lua AI/扩展,默认开)、`buildbot`(构建机版本号)、`no_audio`(关闭音频)。

预编译头:`src/pch.h`。改 define 或 `CONFIG` 后必须删 `build_mingw/{debug,release}/pch.h.gch` 才能重编。

### 32 位 vs 64 位

`QSanguosha.pro` 中 `win32-g++` 块按 `QT_ARCH` 选 import lib 目录:`lib/win/MinGW64/`(x86_64)或 `lib/win/MinGW32/`(i386)。两套 import lib 都在仓库里(`libfmodex.a`、`libfmodexL.a`)。

注意:Qt 5.14+ 把 `qmlmodels` 拆成独立模块,`.pro` 已做条件:
```
greaterThan(QT_MAJOR_VERSION,5)|greaterThan(QT_MINOR_VERSION,13): QT += qmlmodels
```

### 部署目录里的 junction —— 删除有坑

`scripts/build.ps1 -Deploy` 把 `image/`、`audio/`、`font/` 等大体积资源以**目录 junction**(符号链接)接进部署目录,多个 worktree 共享同一份、不占额外空间。

**删 junction 千万别用 `Remove-Item -Recurse`** —— 对 junction 加 `-Recurse`,PowerShell 可能顺着链接把**目标目录**(共享的资源源目录)里的内容一并删掉,连累所有 worktree。删 junction 只删链接本身,用 `cmd /c rmdir "<路径>"`、不带 `-Recurse` 的 `Remove-Item`、或 `(Get-Item "<路径>").Delete()`。

想换成自己的资源(如改过的 `image/`):删掉那个 junction、把自己的真实目录拷进去即可 —— 部署目录里已存在的资源目录,后续部署一律不覆盖、不重新链接。

### 训练器(qsanguosha-trainer)

`trainer/` 是独立的 NN 训练器子项目(sibling exe),玩家不需要,仅 contributor 构建。引擎层源文件清单由仓库根 `engine.pri` 共享,主 `QSanguosha.pro` 与 `trainer/trainer.pro` 各自 `include`。trainer 走 headless 构建:`QT = core gui network sql`,不链 QtWidgets/Qml/Quick;`trainer.pro` 定义 `QSAN_TRAINER_BUILD`,使 `src/pch.h` 走 QtGui 而非 QtWidgets 分支。

构建训练器:
```powershell
cd trainer
qmake trainer.pro -spec win32-g++ "CONFIG+=debug"
mingw32-make -j$env:NUMBER_OF_PROCESSORS -f Makefile.Debug
```

产物固定在 `trainer/build/qsanguosha-trainer.exe`。设计见 `docs/specs/2026-05-15-trainer-design.md`。

### 测试

测试体系分两块,见 `docs/specs/2026-05-17-test-infrastructure-design.md`。

**单元测试**:`tests/` 是独立 QtTest 子工程(headless,不链 QtWidgets),护住技能对话框
描述符(`Skill::dialogInfo()` 的 type)。和 `trainer/` 同构,构建:

```powershell
cd tests
qmake tests.pro -spec win32-g++ "CONFIG+=release"
mingw32-make -j$env:NUMBER_OF_PROCESSORS -f Makefile.Release
```

产物 `tests/build/qsanguosha-tests.exe`,在仓库根运行(用仓库自带 `lua/`)。
退出码可靠:0 = 全过,非 0 = 失败数。注意本机 Qt 5.14.2 MinGW 构建下 QtTest
报告经 Windows `OutputDebugString` 输出,管道/重定向运行时看不到 —— 要看完整
报告用 `-o` 落地到文件:

```powershell
.\tests\build\qsanguosha-tests.exe -o report.txt,txt
```

**自对战测试**:`scripts/run-selfplay-test.ps1` 以子进程拉起已部署的
`QSanguosha.exe -selftest`,跑 5 人局 3 场全 AI 对局,断言退出码 0。需先
`build.ps1 -Deploy` 部署(自对战真跑 AI,须用带 modded 资源的部署目录,
仓库 `lua/` 会 GC 崩溃)。

```powershell
.\scripts\run-selfplay-test.ps1
```

**性能基准**:`scripts/bench-selfplay.ps1` 用同一固定种子重复拉起 K 个进程、
每进程跑 1 局,采集每局纯对局耗时,汇总 avg/min/max/stddev。固定种子下 K 局
对局逐一 bit-exact 相同(赢家、流程全一致),工作负载零方差 —— 改代码前后各
跑一次、比 avg,即可判断优化是否有效,不被对局长短的随机方差淹没。

```powershell
.\scripts\bench-selfplay.ps1 -Runs 10            # 种子 12345,08p,跑 10 次
```

确定性由 `-selftest [局数] [模式] [种子]` 的第四参数触发:给非 0 种子即进基准
模式 —— 所有 `qsrand` 走固定种子、`QHash` 与嵌入式 Lua 字符串哈希种子固定、
Lua `math.random` 逐局重播、`os.time` 冻结。**一局一进程**是硬要求:单进程连跑
多局会撞 Room 不释放导致的堆损坏(见 `src/selftest.cpp` 注释)。

**并行吞吐**:`scripts/selfplay-parallel.ps1` 同时拉起 `-Jobs` 个子进程、各跑
1 局,跑完即补,直到累计 `-Games` 局,汇总吞吐(局/分)。这是训练器海量自对战
数据生成的工具 —— 实测 i7-13700K(16 核 / 24 线程)上满核并行约 10-14× 加速。
`-Seed` 非 0 时所有进程跑同一固定局(零长短方差,精确测并行效率);默认每进程
种子=局序号(各局不同,贴近真实数据生成)。个别种子会撞上长达数分钟的超长
对局,`-TimeoutSec`(默认 300s)会把超时的子进程强杀。

```powershell
.\scripts\selfplay-parallel.ps1                                 # 满核,Games=核数*2
.\scripts\selfplay-parallel.ps1 -Games 48 -Jobs 24 -Seed 12345  # 固定种子,精确测加速比
```

## 运行

可执行体接受的 CLI 参数(见 `src/main.cpp`):
- 无参数:启动客户端 GUI(`QApplication`)。
- `-server`:服务端模式(仅 `QCoreApplication`)。
- `-manual`:构造一次 `Engine(true)` 后退出,用于离线/手动初始化。
- `-selftest [局数] [模式] [种子]`:无头全 AI 自对战,用于冒烟测试与性能基准,详见上文「测试」。

运行时工作目录需包含 `lua/`、`lang/`、`skins/`、`resource/`、`qss/` 等资源;Linux 下 `main.cpp` 按 `lua/config.lua` 是否存在自适应当前目录。

Windows 部署:`windeployqt` 拷 Qt DLL + 插件,FMOD/freetype 等运行时 DLL 自行补全。

## 整体架构

C++ 引擎 + Qt UI + Lua 扩展三层结构,源码集中在 `src/`:

- `src/core/` —— 引擎核心:`engine.cpp`(全局 `Sanguosha` 单例,加载 Package、General、Card)、`card.cpp`、`player.cpp`、`skill.cpp`、`structs.cpp`、`wrapped-card.cpp`、`room-state.cpp`、`lua-wrapper.cpp`(Lua 技能/卡牌的 C++ 包装)、`protocol.cpp`、`json.cpp`、`settings.cpp`。
- `src/server/` —— 服务端:`server.cpp` 监听连接、`room.cpp` 单局核心(玩家、卡堆、流程)、`roomthread.cpp` + `gamerule.cpp` 驱动阶段与触发事件、`roomthread1v1/3v3/xmode.cpp` 特殊模式、`ai.cpp` AI 框架与 Lua 桥接入口、`serverplayer.cpp` 服务端玩家。
- `src/client/` —— 客户端会话状态:`client.cpp` 与服务端通信、`clientplayer.cpp` 镜像玩家状态、`aux-skills.cpp` 客户端响应卡牌选择等交互。
- `src/ui/` —— Qt 图形场景:`roomscene.cpp`(游戏主场景)、`dashboard.cpp`、`photo.cpp`、`carditem.cpp`、`skin-bank.cpp`(皮肤/资源加载)、`startscene.cpp` 等,全部基于 `QGraphicsScene`。
- `src/dialog/` —— Qt Designer 对话框(`.ui` 在 `FORMS +=`):`mainwindow`、`connectiondialog`、`configdialog`、`generaloverview`、`cardeditor`。
- `src/package/` —— **武将与卡牌内容包**:标准包、风林火山、神话再临扩展、SP、各年份 OL/YJCM 扩展、神话杀、十周年强化、移动版等。每个 `.cpp` 注册一个 `Package`,内部定义武将、技能、卡牌。新增武将/技能有两条路径:**(1)C++ 内容包** —— 在这里加新文件并在 `.pro` 的 `SOURCES`/`HEADERS` 注册,再在 `engine.cpp` 注册(或通过 Package 自动注册);**(2)纯 Lua 扩展包** —— 不写 C++,直接在仓库根 `extensions/` 下加 `.lua` 文件,启动时由 `lua/sanguosha.lua` 自动扫描加载,免编译(详见上文「目录结构」)。
- `src/scenario/` —— 剧情/特殊模式(Boss、双人、官渡、樊城、僵尸、挑战开发者等)。
- `src/util/` —— `nativesocket.cpp`、`recorder.cpp`(录像)、`detector.cpp`(局域网发现)。
- `src/breakpad/` —— Google Breakpad 崩溃转储(仅 MSVC Release)。
- `src/lua/` —— 内嵌 Lua 5.x 源(项目自带,不依赖系统 Lua)。

以上是 C++ 三层;**游戏内容的另一半在仓库根而非 `src/`**:`lua/` 是 Lua 入口与 AI 脚本,`extensions/` 是纯 Lua 扩展武将/技能包(启动时自动加载),`lang/`、`qss/`、`scenarios/`、`etc/` 等是翻译与配置数据。各目录职责见上文「目录结构」。

### Lua 与 SWIG 桥

- `swig/sanguosha.i` 主接口文件,包含 `card.i`、`luaskills.i`、`ai.i` 等。向 Lua 暴露 `Engine`、`Room`、`Player`、`Card`、`General` 等核心 C++ 类。生成的 `sanguosha_wrap.cxx` 已纳入 `SOURCES`(本身不入 git,构建期生成)。
- `lua/sanguosha.lua` Lua 入口;`lua/ai/` 下按扩展/模式拆分 AI 脚本(`smart-ai.lua` 总调度,`standard-ai.lua`、各 package 的 `*-ai.lua` 注入具体武将 AI)。
- `lua/sgs_ex.lua` 提供 Lua 端的 `sgs.CreateXxxSkill` 等工厂,C++ 通过 `LuaSkill`/`LuaTriggerSkill`/`LuaViewAsSkill` 等包装类(`src/core/lua-wrapper.h`)回调 Lua 函数。

### 触发与技能流程

游戏阶段推进位于 `RoomThread`(`src/server/roomthread.cpp`),通过 `TriggerEvent` 枚举(`src/core/structs.h`)+ `TriggerSkill` 实现技能联动。`Room` 提供绝大多数对玩家、卡牌的操作 API,客户端通过 `Protocol`(`src/core/protocol.cpp`)的 JSON 消息镜像状态。新增技能选择正确触发时点(如 `Damaged`、`CardUsed`、`EventPhaseStart` 等)并在 Package 中 `addSkills(...)` 注册。

## 资源与运行时数据

- `lang/` 各扩展中文字符串(武将台词、技能描述)。
- `qss/`、`skins/`、`resource/` UI 样式、武将皮肤、图标。
- `lua/config.lua`、`lua/sanguosha.lua` Lua 端配置/入口。
- `builds/sanguosha.ts` 翻译源;构建时由 `lrelease` 生成 `sanguosha.qm`。
- `dmp/` Breakpad 崩溃 dump 输出目录(Windows MSVC Release)。

## 本地配置

若需要记录本机路径、个人偏好、modded 资源等不能进 git 的内容,放在 `CLAUDE.local.md`(已被 `.gitignore` 忽略)。Claude Code 启动会一并加载。
