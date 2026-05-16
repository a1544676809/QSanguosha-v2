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

## 运行

可执行体接受的 CLI 参数(见 `src/main.cpp`):
- 无参数:启动客户端 GUI(`QApplication`)。
- `-server`:服务端模式(仅 `QCoreApplication`)。
- `-manual`:构造一次 `Engine(true)` 后退出,用于离线/手动初始化。

运行时工作目录需包含 `lua/`、`lang/`、`skins/`、`resource/`、`qss/` 等资源;Linux 下 `main.cpp` 按 `lua/config.lua` 是否存在自适应当前目录。

Windows 部署:`windeployqt` 拷 Qt DLL + 插件,FMOD/freetype 等运行时 DLL 自行补全。

## 整体架构

C++ 引擎 + Qt UI + Lua 扩展三层结构,源码集中在 `src/`:

- `src/core/` —— 引擎核心:`engine.cpp`(全局 `Sanguosha` 单例,加载 Package、General、Card)、`card.cpp`、`player.cpp`、`skill.cpp`、`structs.cpp`、`wrapped-card.cpp`、`room-state.cpp`、`lua-wrapper.cpp`(Lua 技能/卡牌的 C++ 包装)、`protocol.cpp`、`json.cpp`、`settings.cpp`。
- `src/server/` —— 服务端:`server.cpp` 监听连接、`room.cpp` 单局核心(玩家、卡堆、流程)、`roomthread.cpp` + `gamerule.cpp` 驱动阶段与触发事件、`roomthread1v1/3v3/xmode.cpp` 特殊模式、`ai.cpp` AI 框架与 Lua 桥接入口、`serverplayer.cpp` 服务端玩家。
- `src/client/` —— 客户端会话状态:`client.cpp` 与服务端通信、`clientplayer.cpp` 镜像玩家状态、`aux-skills.cpp` 客户端响应卡牌选择等交互。
- `src/ui/` —— Qt 图形场景:`roomscene.cpp`(游戏主场景)、`dashboard.cpp`、`photo.cpp`、`carditem.cpp`、`skin-bank.cpp`(皮肤/资源加载)、`startscene.cpp` 等,全部基于 `QGraphicsScene`。
- `src/dialog/` —— Qt Designer 对话框(`.ui` 在 `FORMS +=`):`mainwindow`、`connectiondialog`、`configdialog`、`generaloverview`、`cardeditor`。
- `src/package/` —— **武将与卡牌内容包**:标准包、风林火山、神话再临扩展、SP、各年份 OL/YJCM 扩展、神话杀、十周年强化、移动版等。每个 `.cpp` 注册一个 `Package`,内部定义武将、技能、卡牌。新增武将/技能通常就是在这里加新文件并在 `.pro` 的 `SOURCES`/`HEADERS` 注册,再在 `engine.cpp` 注册(或通过 Package 自动注册)。
- `src/scenario/` —— 剧情/特殊模式(Boss、双人、官渡、樊城、僵尸、挑战开发者等)。
- `src/util/` —— `nativesocket.cpp`、`recorder.cpp`(录像)、`detector.cpp`(局域网发现)。
- `src/breakpad/` —— Google Breakpad 崩溃转储(仅 MSVC Release)。
- `src/lua/` —— 内嵌 Lua 5.x 源(项目自带,不依赖系统 Lua)。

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
