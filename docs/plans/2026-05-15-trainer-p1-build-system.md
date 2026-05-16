# Trainer P1:Build System 重构 实施计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 把 QSanguosha-v2 的引擎/服务端/Lua 源文件清单抽到共享 `engine.pri`,使主 `QSanguosha.exe` 构建结果不变,同时新建一个能独立构建的 `qsanguosha-trainer.exe`(本阶段仅 stub:构造一次 `Engine` 后打印武将数并退出)。

**Architecture:** qmake 的 `include()` 机制把"非 GUI 源文件清单"提取到 `engine.pri`,`QSanguosha.pro` 与 `trainer/trainer.pro` 各自 `include` 它。主 exe 额外编 client/dialog/ui;trainer exe 只编引擎层 + 自己的 `main.cpp`,不链 QtWidgets。

**Tech Stack:** qmake、MinGW GCC、Qt 5.x(core/gui/network/sql,trainer 不用 widgets/quick)

**关联 spec:** [`docs/specs/2026-05-15-trainer-design.md`](../specs/2026-05-15-trainer-design.md) §3.2、§14 step 1

**前置说明 — 本计划的探索性:** Task 4 是探索性的——引擎层是否在链接期引用 client/ui/dialog 符号,只有真正编译 trainer 才能确认。Task 4 给出确定性的决策流程(读链接错误 → grep 定位 → 归类处理),不是占位符。其余 Task 是机械重构。

---

## 文件结构

| 文件 | 责任 | 本计划动作 |
|---|---|---|
| `engine.pri` | 引擎/服务端/扩展包/场景/工具/Lua/SWIG 的 SOURCES+HEADERS+INCLUDEPATH+SWIG 生成步骤 | 创建 |
| `QSanguosha.pro` | 主 exe:`include(engine.pri)` + client/dialog/ui/breakpad/FORMS + GUI main | 重构 |
| `trainer/trainer.pro` | trainer exe:`include(../engine.pri)` + trainer 源 | 创建 |
| `trainer/main.cpp` | trainer 入口(本阶段为 stub) | 创建 |
| `docs/plans/.../p1-build-system.md` | 本计划 | — |

**engine.pri 收录范围**(非 GUI):`src/core/*`、`src/server/*`、`src/package/*`、`src/scenario/*`、`src/util/*`、`src/lua/*`(CONFIG(lua) 块)、`swig/sanguosha_wrap.cxx`。

**留在 QSanguosha.pro**:`src/main.cpp`、`src/client/*`、`src/dialog/*`、`src/ui/*`、`FORMS`、breakpad 块、CONFIG(audio) 块、translations。

---

## Task 1:创建 engine.pri 并从 QSanguosha.pro 抽出非 GUI 文件清单

**Files:**
- Create: `engine.pri`
- Modify: `QSanguosha.pro`

本任务是**纯重组**:同一批源文件,只是改为经 `include()` 组织。验收 = 主 exe 仍能构建并启动。

- [ ] **Step 1: 创建 `engine.pri`**

创建 `F:/Projects/QSanguosha-v2/engine.pri`,内容:

```qmake
# engine.pri —— QSanguosha 引擎层共享文件清单
# 被 QSanguosha.pro(主 exe)与 trainer/trainer.pro(训练器 exe)共同 include。
# 只收录非 GUI 代码:core / server / package / scenario / util / lua / swig。

ENGINE_SOURCES = \
	src/client/aux-skills.cpp \
	src/client/client.cpp \
	src/client/clientplayer.cpp \
	src/client/clientstruct.cpp \
	src/core/banpair.cpp \
	src/core/card.cpp \
	src/core/engine.cpp \
	src/core/general.cpp \
	src/core/json.cpp \
	src/core/lua-wrapper.cpp \
	src/core/player.cpp \
	src/core/protocol.cpp \
	src/core/settings.cpp \
	src/core/skill.cpp \
	src/core/structs.cpp \
	src/core/util.cpp \
	src/core/record-analysis.cpp \
	src/core/room-state.cpp \
	src/core/wrapped-card.cpp \
	src/core/filehandler.cpp \
	src/package/exppattern.cpp \
	src/package/maneuvering.cpp \
	src/package/package.cpp \
	src/package/standard.cpp \
	src/package/standard-cards.cpp \
	src/package/exclusive-cards.cpp \
	src/package/yingbian.cpp \
	src/package/standard-generals.cpp \
	src/package/thicket.cpp \
	src/package/wind.cpp \
	src/package/yin.cpp \
	src/package/lei.cpp \
	src/package/hegemony.cpp \
	src/package/assassins.cpp \
	src/package/bgm.cpp \
	src/package/boss.cpp \
	src/package/godlailailai.cpp \
	src/package/fire.cpp \
	src/package/h-formation.cpp \
	src/package/h-momentum.cpp \
	src/package/jiange-defense.cpp \
	src/package/mobile.cpp \
	src/package/joy.cpp \
	src/package/ling.cpp \
	src/package/mountain.cpp \
	src/package/mobileshiji.cpp \
	src/package/mobilemougong.cpp \
	src/package/sp.cpp \
	src/package/tenyear.cpp \
	src/package/tenyear2.cpp \
	src/package/special1v1.cpp \
	src/package/special3v3.cpp \
	src/package/wisdom.cpp \
	src/package/yitian.cpp \
	src/package/yjcm.cpp \
	src/package/yjcm2012.cpp \
	src/package/yjcm2013.cpp \
	src/package/yjcm2014.cpp \
	src/package/yjcm2015.cpp \
	src/package/yczh2016.cpp \
	src/package/yczh2017.cpp \
	src/package/yjcm2022.cpp \
	src/package/yjcm2023.cpp \
	src/package/doudizhu.cpp \
	src/package/tenyear-strengthen.cpp \
	src/package/ol-strengthen.cpp \
	src/package/mobile-strengthen.cpp \
	src/package/tw.cpp \
	src/package/ol.cpp \
	src/package/happy2v2.cpp \
	src/package/olwenwu.cpp \
	src/package/yinhu.cpp \
	src/package/maotu.cpp \
	src/package/dream.cpp \
	src/scenario/boss-mode-scenario.cpp \
	src/scenario/couple-scenario.cpp \
	src/scenario/guandu-scenario.cpp \
	src/scenario/miniscenarios.cpp \
	src/scenario/scenario.cpp \
	src/scenario/scenerule.cpp \
	src/scenario/zombie-scenario.cpp \
	src/scenario/fancheng-scenario.cpp \
	src/scenario/challengedeveloper-scenario.cpp \
	src/server/ai.cpp \
	src/server/gamerule.cpp \
	src/server/generalselector.cpp \
	src/server/room.cpp \
	src/server/roomthread.cpp \
	src/server/roomthread1v1.cpp \
	src/server/roomthread3v3.cpp \
	src/server/roomthreadxmode.cpp \
	src/server/server.cpp \
	src/server/serverplayer.cpp \
	src/server/qtupnpportmapping.cpp \
	src/util/detector.cpp \
	src/util/nativesocket.cpp \
	src/util/recorder.cpp \
	swig/sanguosha_wrap.cxx

ENGINE_HEADERS = \
	src/client/aux-skills.h \
	src/client/client.h \
	src/client/clientplayer.h \
	src/client/clientstruct.h \
	src/core/audio.h \
	src/core/banpair.h \
	src/core/card.h \
	src/core/compiler-specific.h \
	src/core/engine.h \
	src/core/general.h \
	src/core/json.h \
	src/core/lua-wrapper.h \
	src/core/player.h \
	src/core/protocol.h \
	src/core/settings.h \
	src/core/skill.h \
	src/core/structs.h \
	src/core/util.h \
	src/core/record-analysis.h \
	src/core/room-state.h \
	src/core/wrapped-card.h \
	src/core/filehandler.h \
	src/core/defines.h \
	src/package/exppattern.h \
	src/package/maneuvering.h \
	src/package/package.h \
	src/package/standard.h \
	src/package/standard-cards.h \
	src/package/exclusive-cards.h \
	src/package/yingbian.h \
	src/package/standard-generals.h \
	src/package/thicket.h \
	src/package/wind.h \
	src/package/hegemony.h \
	src/package/assassins.h \
	src/package/bgm.h \
	src/package/boss.h \
	src/package/godlailailai.h \
	src/package/fire.h \
	src/package/h-formation.h \
	src/package/h-momentum.h \
	src/package/jiange-defense.h \
	src/package/mobile.h \
	src/package/joy.h \
	src/package/yin.h \
	src/package/lei.h \
	src/package/ling.h \
	src/package/mountain.h \
	src/package/sp.h \
	src/package/tenyear.h \
	src/package/special1v1.h \
	src/package/special3v3.h \
	src/package/wisdom.h \
	src/package/yitian.h \
	src/package/yjcm.h \
	src/package/yjcm2012.h \
	src/package/yjcm2013.h \
	src/package/yjcm2014.h \
	src/package/yjcm2015.h \
	src/package/yczh2016.h \
	src/package/yczh2017.h \
	src/package/yjcm2022.h \
	src/package/yjcm2023.h \
	src/package/doudizhu.h \
	src/package/tenyear-strengthen.h \
	src/package/ol-strengthen.h \
	src/package/mobile-strengthen.h \
	src/package/tw.h \
	src/package/ol.h \
	src/package/happy2v2.h \
	src/package/mobileshiji.h \
	src/package/mobilemougong.h \
	src/package/olwenwu.h \
	src/package/yinhu.h \
	src/package/maotu.h \
	src/package/dream.h \
	src/scenario/boss-mode-scenario.h \
	src/scenario/couple-scenario.h \
	src/scenario/guandu-scenario.h \
	src/scenario/miniscenarios.h \
	src/scenario/scenario.h \
	src/scenario/scenerule.h \
	src/scenario/zombie-scenario.h \
	src/scenario/fancheng-scenario.h \
	src/scenario/challengedeveloper-scenario.h \
	src/server/ai.h \
	src/server/gamerule.h \
	src/server/generalselector.h \
	src/server/room.h \
	src/server/roomthread.h \
	src/server/roomthread1v1.h \
	src/server/roomthread3v3.h \
	src/server/roomthreadxmode.h \
	src/server/server.h \
	src/server/serverplayer.h \
	src/server/qtupnpportmapping.h \
	src/util/detector.h \
	src/util/nativesocket.h \
	src/util/recorder.h \
	src/util/socket.h

SOURCES += $$ENGINE_SOURCES
HEADERS += $$ENGINE_HEADERS

INCLUDEPATH += include
INCLUDEPATH += src/client
INCLUDEPATH += src/core
INCLUDEPATH += src/package
INCLUDEPATH += src/scenario
INCLUDEPATH += src/server
INCLUDEPATH += src/util

# 内嵌 Lua(AI 与扩展脚本)
CONFIG(lua){
	android:DEFINES += "\"getlocaledecpoint()='.'\""

	SOURCES += \
		src/lua/lzio.c \
		src/lua/lvm.c \
		src/lua/lundump.c \
		src/lua/ltm.c \
		src/lua/ltablib.c \
		src/lua/ltable.c \
		src/lua/lstrlib.c \
		src/lua/lstring.c \
		src/lua/lstate.c \
		src/lua/lparser.c \
		src/lua/loslib.c \
		src/lua/lopcodes.c \
		src/lua/lobject.c \
		src/lua/loadlib.c \
		src/lua/lmem.c \
		src/lua/lmathlib.c \
		src/lua/llex.c \
		src/lua/liolib.c \
		src/lua/linit.c \
		src/lua/lgc.c \
		src/lua/lfunc.c \
		src/lua/ldump.c \
		src/lua/ldo.c \
		src/lua/ldebug.c \
		src/lua/ldblib.c \
		src/lua/lctype.c \
		src/lua/lcorolib.c \
		src/lua/lcode.c \
		src/lua/lbitlib.c \
		src/lua/lbaselib.c \
		src/lua/lauxlib.c \
		src/lua/lapi.c
	HEADERS += \
		src/lua/lzio.h \
		src/lua/lvm.h \
		src/lua/lundump.h \
		src/lua/lualib.h \
		src/lua/luaconf.h \
		src/lua/lua.hpp \
		src/lua/lua.h \
		src/lua/ltm.h \
		src/lua/ltable.h \
		src/lua/lstring.h \
		src/lua/lstate.h \
		src/lua/lparser.h \
		src/lua/lopcodes.h \
		src/lua/lobject.h \
		src/lua/lmem.h \
		src/lua/llimits.h \
		src/lua/llex.h \
		src/lua/lgc.h \
		src/lua/lfunc.h \
		src/lua/ldo.h \
		src/lua/ldebug.h \
		src/lua/lctype.h \
		src/lua/lcode.h \
		src/lua/lauxlib.h \
		src/lua/lapi.h
	INCLUDEPATH += src/lua
}

# SWIG:由 .i 重新生成 sanguosha_wrap.cxx。主 exe 与 trainer 都需要这个 wrapper,
# 故 swig 生成步骤放在 engine.pri(translations 的 lrelease 仍留在 QSanguosha.pro)。
!build_pass{
	SWIG_bin = "swig"
	contains(QMAKE_HOST.os, "Windows"): SWIG_bin = "$$_PRO_FILE_PWD_/tools/swig/swig.exe"
	system("$$SWIG_bin -c++ -lua $$_PRO_FILE_PWD_/swig/sanguosha.i")
}
```

> 说明:`src/client/*` 暂时收入 engine.pri。QSan 的 `client` 是网络会话状态层(非 UI),`ServerPlayer` / `Room` 可能引用它(如 `ClientStruct`)。若 Task 4 证明 trainer 不需要,再在后续计划移出——本阶段先求"主 exe 不变"。

- [ ] **Step 2: 重构 `QSanguosha.pro` —— 删除已移入 engine.pri 的行,改为 include**

打开 `QSanguosha.pro`。把 `SOURCES += \` 整块(从 `src/main.cpp` 到 `src/package/dream.cpp` 结束,即第 39-180 行)替换为:

```qmake
include(engine.pri)

SOURCES += \
	src/main.cpp \
	src/dialog/cardeditor.cpp \
	src/dialog/cardoverview.cpp \
	src/dialog/choosegeneraldialog.cpp \
	src/dialog/configdialog.cpp \
	src/dialog/connectiondialog.cpp \
	src/dialog/customassigndialog.cpp \
	src/dialog/distanceviewdialog.cpp \
	src/dialog/maxcardsviewdialog.cpp \
	src/dialog/generaloverview.cpp \
	src/dialog/mainwindow.cpp \
	src/dialog/playercarddialog.cpp \
	src/dialog/roleassigndialog.cpp \
	src/dialog/scenario-overview.cpp \
	src/dialog/banipdialog.cpp \
	src/dialog/mainwindowserverlist.cpp \
	src/dialog/dialogslsettings.cpp \
	src/ui/button.cpp \
	src/ui/cardcontainer.cpp \
	src/ui/carditem.cpp \
	src/ui/chatwidget.cpp \
	src/ui/clientlogbox.cpp \
	src/ui/dashboard.cpp \
	src/ui/indicatoritem.cpp \
	src/ui/magatamas-item.cpp \
	src/ui/photo.cpp \
	src/ui/pixmapanimation.cpp \
	src/ui/qsanbutton.cpp \
	src/ui/rolecombobox.cpp \
	src/ui/roomscene.cpp \
	src/ui/sprite.cpp \
	src/ui/startscene.cpp \
	src/ui/window.cpp \
	src/ui/bubblechatbox.cpp \
	src/ui/generic-cardcontainer-ui.cpp \
	src/ui/qsan-selectable-item.cpp \
	src/ui/skin-bank.cpp \
	src/ui/table-pile.cpp \
	src/ui/timed-progressbar.cpp \
	src/ui/ui-utils.cpp \
	src/ui/graphicspixmaphoveritem.cpp \
	src/ui/EmbeddedQmlLoader.cpp
```

然后把 `HEADERS += \` 整块(第 186-328 行)替换为仅保留 client 之外的 GUI 头(client 头已移入 engine.pri):

```qmake
HEADERS += \
	src/dialog/cardeditor.h \
	src/dialog/cardoverview.h \
	src/dialog/choosegeneraldialog.h \
	src/dialog/configdialog.h \
	src/dialog/connectiondialog.h \
	src/dialog/customassigndialog.h \
	src/dialog/distanceviewdialog.h \
	src/dialog/maxcardsviewdialog.h \
	src/dialog/generaloverview.h \
	src/dialog/mainwindow.h \
	src/dialog/playercarddialog.h \
	src/dialog/roleassigndialog.h \
	src/dialog/scenario-overview.h \
	src/dialog/banipdialog.h \
	src/dialog/mainwindowserverlist.h \
	src/dialog/dialogslsettings.h \
	src/ui/button.h \
	src/ui/cardcontainer.h \
	src/ui/carditem.h \
	src/ui/chatwidget.h \
	src/ui/clientlogbox.h \
	src/ui/dashboard.h \
	src/ui/indicatoritem.h \
	src/ui/magatamas-item.h \
	src/ui/photo.h \
	src/ui/pixmapanimation.h \
	src/ui/qsanbutton.h \
	src/ui/rolecombobox.h \
	src/ui/roomscene.h \
	src/ui/sprite.h \
	src/ui/startscene.h \
	src/ui/window.h \
	src/ui/bubblechatbox.h \
	src/ui/generic-cardcontainer-ui.h \
	src/ui/qsan-selectable-item.h \
	src/ui/skin-bank.h \
	src/ui/table-pile.h \
	src/ui/timed-progressbar.h \
	src/ui/ui-utils.h \
	src/ui/graphicspixmaphoveritem.h \
	src/ui/EmbeddedQmlLoader.h \
	src/pch.h
```

接着删除 `QSanguosha.pro` 中已移入 engine.pri 的两段:
1. 第 348-356 行的 `INCLUDEPATH +=`(include / src/client / src/core / src/package / src/scenario / src/server / src/util)——这些已在 engine.pri;**保留** `src/dialog`、`src/ui` 两行:
```qmake
INCLUDEPATH += src/dialog
INCLUDEPATH += src/ui
```
2. 第 523-587 行整个 `CONFIG(lua){ ... }` 块——已移入 engine.pri,删除。
3. 第 589-596 行 `!build_pass{ ... }` 块中的 SWIG 部分——已移入 engine.pri。`!build_pass` 块改为只留 lrelease:
```qmake
!build_pass{
	system("lrelease $$_PRO_FILE_PWD_/builds/sanguosha.ts -qm $$_PRO_FILE_PWD_/sanguosha.qm")
}
```

> `android { SOURCES += src/core/android_assets.cpp }` 与 `android { HEADERS += ... }` 块保留在 QSanguosha.pro(Android 专属,trainer 不涉及)。

- [ ] **Step 3: 运行 qmake 重新生成 Makefile**

Run:
```powershell
cd F:\Projects\QSanguosha-v2\build_mingw
qmake ..\QSanguosha.pro -spec win32-g++ "CONFIG+=debug"
```
Expected: 无报错退出。若报 `Cannot find file: engine.pri` —— 确认 `engine.pri` 在仓库根目录(与 `QSanguosha.pro` 同级)。

- [ ] **Step 4: 全量构建主 exe**

Run:
```powershell
cd F:\Projects\QSanguosha-v2\build_mingw
mingw32-make -j$env:NUMBER_OF_PROCESSORS -f Makefile.Debug
```
Expected: 构建成功,产出 `build_mingw/debug/QSanguosha.exe`。**这是纯重组,不应有任何编译错误**——若有 "undefined reference" 或 "No such file",说明某个源文件被遗漏或重复,核对 Step 1/2 的文件清单与原 `QSanguosha.pro` git 历史版本逐行对照。

- [ ] **Step 5: 冒烟验证主 exe 行为不变**

Run:
```powershell
cd F:\Projects\QSanguosha-v2
.\build_mingw\debug\QSanguosha.exe -manual
echo "exit code: $LASTEXITCODE"
```
Expected: 进程构造引擎后退出,exit code 0,无崩溃。

- [ ] **Step 6: 提交**

```powershell
cd F:\Projects\QSanguosha-v2
git add engine.pri QSanguosha.pro
git commit -m "build: extract engine.pri shared between main exe and trainer"
```

---

## Task 2:创建 trainer 目录骨架与 stub main.cpp

**Files:**
- Create: `trainer/main.cpp`

- [ ] **Step 1: 创建 `trainer/main.cpp`(stub 入口)**

创建 `F:/Projects/QSanguosha-v2/trainer/main.cpp`:

```cpp
// qsanguosha-trainer —— NN 训练器入口(P1 阶段为 stub)
// 见 docs/specs/2026-05-15-trainer-design.md
#include <cstdio>
#include <QCoreApplication>
#include "engine.h"

int main(int argc, char *argv[])
{
	QCoreApplication app(argc, argv);

	// 与 src/main.cpp 的 -manual 分支一致:构造一次引擎用于离线初始化。
	Sanguosha = new Engine(true);

	const int generalCount = Sanguosha->getGeneralCount();
	printf("qsanguosha-trainer stub: engine constructed, general count = %d\n",
	       generalCount);

	return generalCount > 0 ? 0 : 1;
}
```

> `Engine(true)` 的 `true` 与 `src/main.cpp:44` 的 `-manual` 分支一致(`Sanguosha = new Engine(true)`)。`getGeneralCount()` 若在引擎中实为别名,Task 4 Step 3 编译报错时按错误信息改为正确的计数 API(如 `getGenerals().length()`)。

---

## Task 3:创建 trainer/trainer.pro

**Files:**
- Create: `trainer/trainer.pro`

- [ ] **Step 1: 创建 `trainer/trainer.pro`**

创建 `F:/Projects/QSanguosha-v2/trainer/trainer.pro`:

```qmake
# qsanguosha-trainer —— NN 训练器(独立 sibling exe)
# 玩家不需要;contributor 自行 `cd trainer && qmake && make` 构建。
# 见 docs/specs/2026-05-15-trainer-design.md §3.2

TARGET = qsanguosha-trainer
TEMPLATE = app

# 仅控制台程序:不链 QtWidgets / qml / quick。
QT = core gui network sql
CONFIG += console c++11
CONFIG -= app_bundle
CONFIG += lua          # 引擎层需要内嵌 Lua(AI 桥接)
CONFIG -= flat

# engine.pri 中的相对路径(src/... / swig/...)以 _PRO_FILE_PWD_ 为基准。
# trainer.pro 在 trainer/ 子目录,故先切回仓库根。
ENGINE_ROOT = $$PWD/..
include($$ENGINE_ROOT/engine.pri)

# engine.pri 的源文件路径相对仓库根;trainer/ 在子目录,补全为绝对路径。
# (qmake 对 include 进来的相对路径以"被 include 文件所在目录"为基准,
#  engine.pri 在仓库根,故其中 src/... 已相对仓库根,无需额外处理。
#  若 Task 4 出现 "No such file",改用 $$ENGINE_ROOT 前缀重试。)

DEFINES += WIN32 GPP
win32-g++{
	contains(QT_ARCH, x86_64) {
		LIBS += -L"$$ENGINE_ROOT/lib/win/MinGW64"
	} else {
		LIBS += -L"$$ENGINE_ROOT/lib/win/MinGW"
	}
}

SOURCES += trainer/main.cpp

DESTDIR     = $$PWD/build
OBJECTS_DIR = $$PWD/build/obj
MOC_DIR     = $$PWD/build/moc
RCC_DIR     = $$PWD/build/rcc
```

> `DESTDIR` 固定产物到 `trainer/build/qsanguosha-trainer.exe`,使后续验证路径确定。

> trainer 不用 PCH(`src/pch.h` 含 GUI 头),故不加 `CONFIG += precompile_header`。
> trainer 不加 `CONFIG += audio` —— 引擎层音频是 UI 侧职责,trainer 跳过 FMOD。

---

## Task 4:构建 trainer,解决引擎层链接缺口

**Files:**
- Modify(按需): `engine.pri`、`trainer/trainer.pro`、`trainer/main.cpp`

**本任务探索性**:引擎层是否在链接期引用 client/ui/dialog 符号,只有编译才知。以下是确定性决策流程。

- [ ] **Step 1: 首次 qmake trainer**

Run:
```powershell
cd F:\Projects\QSanguosha-v2\trainer
qmake trainer.pro -spec win32-g++ "CONFIG+=debug"
```
Expected: 生成 `Makefile.Debug`。若报 `Cannot find file: .../engine.pri`,核对 `trainer.pro` 中 `ENGINE_ROOT = $$PWD/..` 是否解析到仓库根。

- [ ] **Step 2: 首次构建 trainer**

Run:
```powershell
cd F:\Projects\QSanguosha-v2\trainer
mingw32-make -j$env:NUMBER_OF_PROCESSORS -f Makefile.Debug 2>&1 | Tee-Object build_p1.log
```
Expected:两种结果之一,按 Step 3 处理。

- [ ] **Step 3: 按错误类别处理(确定性决策流程)**

读 `build_p1.log`,按错误类别处理:

**类别 A —— `No such file or directory`(某个 `src/...` 路径找不到)**
原因:engine.pri 的相对路径在 trainer/ 子目录下未正确解析。
处理:在 `trainer/trainer.pro` 的 `include` 之前加一行 `VPATH += $$ENGINE_ROOT`,或把 engine.pri 中 `SOURCES += $$ENGINE_SOURCES` 改为带前缀。具体:在 engine.pri 顶部加
```qmake
ENGINE_PRI_DIR = $$PWD
```
并把所有 `src/` 改为 `$$ENGINE_PRI_DIR/src/`、`swig/` 改为 `$$ENGINE_PRI_DIR/swig/`。重跑 Step 1-2。

**类别 B —— `undefined reference to` 某个符号,且符号属于 `src/ui/`、`src/dialog/` 文件**
原因:引擎层某 .cpp 在链接期引用了 GUI 代码——是真实的耦合。
处理:
1. grep 定位符号所属文件:`Grep` 工具搜符号名(去掉命名空间),确认在 `src/ui/` 或 `src/dialog/`。
2. grep 定位引用方:在 engine.pri 收录的文件里搜该符号的调用点。
3. 判断:
   - 若引用点是少量、可用 `#ifndef QSAN_NO_GUI` 包裹的可选代码 → 在 `trainer.pro` 加 `DEFINES += QSAN_NO_GUI`,并在引用点加守卫(记录到本计划"发现"区,后续 plan 处理)。
   - 若引用是结构性的(引擎核心真的依赖 UI)→ **停下来**,这超出 P1 范围,记录到下方"链接缺口清单",升级给用户决策。

**类别 C —— `undefined reference`,符号属于 Qt 模块(如 `QWidget`、`QQml*`)**
原因:trainer.pro 的 `QT =` 行少了模块。
处理:按符号所属模块补 `QT +=`。常见:QML 相关补 `qml`;但若是 `QWidget` 则同类别 B(引擎不该依赖 widgets)。

**类别 D —— `getGeneralCount` 之类 API 名不存在**
处理:按编译器建议或 grep `engine.h` 找正确的计数 API,改 `trainer/main.cpp`。

每轮处理后重跑 Step 1-2,直到构建通过。

- [ ] **Step 4: 记录链接缺口(若 Step 3 遇到类别 B 结构性耦合)**

若出现无法在 P1 解决的结构性耦合,在本文件末尾"链接缺口清单"区如实记录(文件、符号、引用链),并停止本计划、升级给用户。若全部通过则跳过此步。

- [ ] **Step 5: 提交 trainer 骨架**

```powershell
cd F:\Projects\QSanguosha-v2
git add trainer/ engine.pri
git commit -m "build: add qsanguosha-trainer stub exe with shared engine.pri"
```

---

## Task 5:验证 trainer stub 运行 + 收尾

**Files:**
- Modify: `CLAUDE.md`(构建章节补 trainer 说明)

- [ ] **Step 1: 运行 trainer stub**

Run:
```powershell
cd F:\Projects\QSanguosha-v2
.\trainer\build\qsanguosha-trainer.exe
echo "exit code: $LASTEXITCODE"
```

Expected: 输出 `qsanguosha-trainer stub: engine constructed, general count = NNNN`(NNNN 为正整数),exit code 0。

> 运行时需要资源(`lua/` 等)。若引擎构造因缺资源失败,在仓库根运行,或把 trainer exe 的工作目录设为含 `lua/` 的目录(参照 spec §运行环境)。

- [ ] **Step 2: 验证主 exe 未受影响**

Run:
```powershell
cd F:\Projects\QSanguosha-v2\build_mingw
mingw32-make -j$env:NUMBER_OF_PROCESSORS -f Makefile.Debug
```
Expected: 增量构建无改动需重编(engine.pri 已在 Task 1 提交),或仅少量重编后成功。主 exe 行为不变。

- [ ] **Step 3: 更新 CLAUDE.md 构建章节**

在 `CLAUDE.md` 的"构建"章节末尾(`### 32 位 vs 64 位` 之后)新增一节:

```markdown
### 训练器(qsanguosha-trainer)

`trainer/` 是独立的 NN 训练器子项目(sibling exe),玩家不需要,仅 contributor 构建。
引擎层源文件清单由仓库根 `engine.pri` 共享,主 `QSanguosha.pro` 与 `trainer/trainer.pro` 各自 include。

构建训练器:
\`\`\`powershell
cd trainer
qmake trainer.pro -spec win32-g++ "CONFIG+=debug"
mingw32-make -j$env:NUMBER_OF_PROCESSORS -f Makefile.Debug
\`\`\`

设计见 `docs/specs/2026-05-15-trainer-design.md`。
```

- [ ] **Step 4: 提交收尾**

```powershell
cd F:\Projects\QSanguosha-v2
git add CLAUDE.md
git commit -m "docs: document qsanguosha-trainer build in CLAUDE.md"
```

---

## 验收标准(P1 完成定义)

- [ ] `engine.pri` 存在,主 `QSanguosha.pro` 经 `include(engine.pri)` 构建,产出的 `QSanguosha.exe` 行为与重构前一致(`-manual` 退出码 0、GUI 可启动)
- [ ] `trainer/trainer.pro` 能独立 `qmake && make` 产出 `qsanguosha-trainer.exe`
- [ ] `qsanguosha-trainer.exe` 运行打印正整数武将数、退出码 0
- [ ] trainer 不链 QtWidgets(`trainer.pro` 的 `QT` 行无 `widgets`)
- [ ] `CLAUDE.md` 记录 trainer 构建方式
- [ ] 若遇结构性 GUI 耦合,"链接缺口清单"如实记录并已升级用户

---

## 链接缺口清单(Task 4 执行时填写)

> 执行 Task 4 若发现引擎层对 GUI 的结构性依赖,在此逐条记录:文件、符号、引用链、建议处理。若无则保持"(无)"。

(无)
