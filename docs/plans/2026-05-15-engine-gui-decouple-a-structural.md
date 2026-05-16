# 引擎 GUI 解耦 Plan A:结构/机械解耦 实施计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 把 QSanguosha-v2 引擎层对 QtWidgets 的"非 getDialog 类"耦合全部解开,并建立一个无头自对战冒烟测试作为回归基线。

**Architecture:** 引擎源文件由 `engine.pri` 共享给主 exe 与 trainer。本计划处理设计 spec 的 A/B/C2/C3 四类耦合 + client 层 widget-free 化 + `-selftest` 冒烟测试。getDialog 解耦(C1)是独立的 Plan B,不在本计划。

**Tech Stack:** C++ / Qt 5.14 / qmake / MinGW GCC 7.3。

**前置文档:** [设计 spec](../specs/2026-05-15-engine-gui-decouple-design.md)。本计划对应 spec §13 的步骤 1-6 + 收尾。

---

## 执行修订(2026-05-15)

Plan A 已开始执行;Task 1 实测推翻了本计划的一个前提——"引擎已能无头跑全 AI 对局,Task 1 只是接入口"。设计 spec 已据实修订(§1 目标、§7.5 新增 D 类、§10.2、§13)。**本节为修订说明,与下文冲突处以本节为准。**

### 已执行(勿重做)

- **Task 1(harness)已完成**,但有偏差,以仓库实际文件为准:
  - `src/selftest.{h,cpp}`、`src/main.cpp` 的 `-selftest` 分支、`QSanguosha.pro` 注册——已落地。
  - 偏差 1:游戏模式用 `08p`(标准 8 人身份局),非本计划 Task 1 写的 `08_zhijian`(后者是非法 mode key,会触发 `engine.cpp:1218` 的 `Q_ASSERT`)。
  - 偏差 2:`selftest.cpp` 加了 `setvbuf(stdout/stderr, _IONBF)`,崩溃时不丢日志。
  - 偏差 3:`getLuaState()` 为空不再致命退出,改为打警告后继续(允许对局走 C++ 后备 AI)。
  - 偏差 4:`src/core/settings.cpp` 的 `Settings::init()` 字体块守卫加 `&& !contains("-selftest")`,让 `-selftest` 跟 `-server` 一样跳过 GUI 字体初始化(否则 `QCoreApplication` 下 `QFont`/`QApplication::font` 崩)。
  - 偏差 5:新建 worktree 内 `.test-deploy/` 目录(已加进 `.gitignore`),放 exe + 运行时 DLL;`-selftest` 运行时 **cwd 须指向含 modded lua 的目录**(仓库自带 `lua/ai` 的 AI 是坏的——`smart-ai.lua` 调用未定义的全局 `patterns`,详见 spec §10.2)。
  - **本计划 Task 1 正文里的 `selftest.cpp` 代码块已过时,以仓库实际文件为准。**
- **Task 2(A 类 9 处 QMessageBox→日志)已完成**,编译链接通过,**尚未提交**(原 Task 2 Step 8 的冒烟回归要等 D 类做完才能跑,故提交时机顺延)。

### 新增 Task:D 类——无头逻辑 bug(插在 Task 3 之后、Task 4 之前)

见 spec §7.5。A/B/C 是编译期解耦;D 是运行时——代码假设有人类玩家 / GUI 存在,纯 AI 无头对局崩溃。迭代修复:

- [x] **D-1**:用 modded lua 跑 `-selftest 1`(exe 在 `.test-deploy/`,cwd 设 `e:\games\QSanguosha-local`),崩溃则用 gdb 抓栈。
- [x] **D-2**:修崩溃 `Room::canPause(ServerPlayer*)`(`room.cpp:2019`)对空 `player` 调 `isOwner()` 崩——`tryPause()` 在全机器人局拿不到房主,传入 `nullptr`。已加 `if (!player) return false;`。
- [x] **D-3**:重编、重跑。modded `-selftest 1` 退出码 0,一局完整跑完。
- [x] **D-4**:`-selftest` 连跑实测。**结论:单局稳定(连过 15 局),单进程连跑约十几局后撞堆损坏 fail-fast(`0xC0000602`,实测 game 16)。**根因是 `runOneGame` 每局 `new Room` 从不释放(`~Room` 删运行中的 `RoomThread` 会触发 QThread 致命错误,故原设计选择泄漏),泄漏对象累积所致——**不是 Plan A 解耦的回归**(game 1 即可重现单局成功;最干净的第一局也能跑完)。`fail-fast` 绕过 VEH,doom 的崩溃处理器无法捕获,属预期。**决定(2026-05-16,用户已拍板)**:不深挖单进程多局堆损坏;`-selftest` 默认局数降到 5(安全余量),`-selftest`(modded lua)作单局回归基线可用;训练器走"一局/一小批一进程"的多进程 worker。

**实测发现(2026-05-15,用户已拍板)**:仓库自带的 `lua/` 跑不起来——补了 `addFunction.lua`(commit `388874c0`)后 `smart-ai.lua` 能加载,但 AI 真正运行时引擎一个技能对象被 Lua GC 提前释放,`Engine::getMaxCardsSkills` 遍历 `skills` 撞悬空指针 → use-after-free 崩溃。同一 exe 跑 modded `lua/` 正常。**决定**:仓库 `lua/` 的 GC bug 记为已知上游缺陷、不在 Plan A 范围;`-selftest`/trainer 的资源基线一律用 modded `lua/`(cwd `e:\games\QSanguosha-local`)。

### 修正后的执行顺序

1. Task 1 harness —— ✅ 已完成
2. Task 2 A 类 —— ✅ 已完成(待提交)
3. Task 3 B 类
4. **新增 D 类**(见上)—— 做完 `-selftest` 才跑得通
5. Task 4 C2
6. Task 5 C3
7. Task 6 收尾

下文 Task 2-6 各步里"改完重跑冒烟测试回归"的字样,要推迟到 D 类完成后才有意义。

---

## 工作环境

所有工作在 worktree 内进行:
`F:\Projects\QSanguosha-v2\.claude\worktrees\trainer-p1-build-system`(分支 `worktree-trainer-p1-build-system`)。

**构建主 exe(本计划的主要验证手段)**,在该 worktree 下:

```powershell
$env:Path = "F:\Qt\Qt5.14.2\5.14.2\mingw73_64\bin;F:\Qt\Qt5.14.2\Tools\mingw730_64\bin;" + $env:Path
cd F:\Projects\QSanguosha-v2\.claude\worktrees\trainer-p1-build-system\build_mingw
qmake ..\QSanguosha.pro -spec win32-g++ "CONFIG+=debug"
mingw32-make -j8 -f Makefile.Debug
```

规则:
- **改了 `.pro` / `.pri` / 新增源文件**:必须重跑 `qmake` 再 `mingw32-make`。
- **只改 `.cpp` / `.h`**:直接 `mingw32-make` 增量编译。
- 产物:`build_mingw\debug\QSanguosha.exe`。

---

## 文件结构

| 文件 | 责任 | 本计划动作 |
|---|---|---|
| `src/selftest.h` / `.cpp` | 无头全 AI 对局冒烟测试入口 | Task 1 新建 |
| `src/main.cpp` | 程序入口,CLI 分发 | Task 1 加 `-selftest` 分支 |
| `src/core/engine.cpp` `general.cpp` `settings.cpp` `util.cpp` | 引擎核心 | Task 2/3 改 QMessageBox/QApplication |
| `src/server/room.cpp` `server.cpp` | 服务端 | Task 2/3 改 QMessageBox/QApplication |
| `src/client/client.cpp` `client.h` | 客户端会话层 | Task 2/3 改 QMessageBox、移除 alertFocus |
| `src/ui/roomscene.cpp` `roomscene.h` | 游戏主场景(GUI) | Task 3 接收 alertFocus 行为 |
| `src/client/serverinfostruct.h` / `.cpp` | 服务器信息纯数据(C2 拆出) | Task 4 新建 |
| `src/client/serverinfowidget.h` / `.cpp` | 服务器信息 GUI 控件(C2 拆出) | Task 4 新建 |
| `src/client/clientstruct.h` / `.cpp` | (旧)数据 + GUI 混头 | Task 4 删除 |
| `src/dialog/serverdialogs.h` / `.cpp` | server 配置对话框(C3 抽出) | Task 5 新建 |
| `src/server/server.h` / `.cpp` | (旧)含 4 个对话框类 | Task 5 移走对话框 |
| `engine.pri` / `QSanguosha.pro` | 构建文件清单 | Task 1/4/5 调整 |

---

## Task 1:`-selftest` 无头全 AI 冒烟测试

**本任务带探索性**:无头起一局全 AI 对局,引擎已具备能力(`Room` 是 QThread、`ServerPlayer` 不需 socket、`addRobotCommand(nullptr, -1)` 可填满机器人),但 `room->start()` 后能否一路跑到 `game_over` 信号、游戏模式字符串取什么值,只有真正运行才能确认。下列步骤给出首次实现 + 确定性调试决策流程。

**Files:**
- Create: `src/selftest.h`、`src/selftest.cpp`
- Modify: `src/main.cpp`、`QSanguosha.pro`

- [ ] **Step 1: 创建 `src/selftest.h`**

```cpp
#ifndef _SELFTEST_H
#define _SELFTEST_H

// 无头自对战冒烟测试:不开 GUI,跑若干局全 AI 标准身份局到结束。
// 返回进程退出码:0 = 全部正常结束;非 0 = 崩溃 / 超时 / 初始化失败。
int runSelfTest(int gameCount);

#endif
```

- [ ] **Step 2: 创建 `src/selftest.cpp`(首次实现)**

```cpp
#include "selftest.h"

#include "engine.h"
#include "room.h"
#include "serverplayer.h"
#include "settings.h"

#include <QCoreApplication>
#include <QEventLoop>
#include <QTimer>
#include <cstdio>

// 跑一局。返回 true = 正常 game_over;false = 超时。
static bool runOneGame(const QString &mode, int timeoutMs)
{
    Room *room = new Room(nullptr, mode);
    if (!room->getLuaState()) {
        fprintf(stderr, "[selftest] room lua state init failed\n");
        return false;
    }

    // addRobotCommand(nullptr, -1):owner 传 nullptr 跳过 owner 校验,
    // arg=-1 表示"补满到 player_count",把房间填满机器人。
    room->addRobotCommand(nullptr, QVariant(-1));

    QEventLoop loop;
    bool finished = false;
    QObject::connect(room, &Room::game_over, &loop, [&](const QString &winner) {
        fprintf(stdout, "[selftest] game over, winner=%s\n", qPrintable(winner));
        finished = true;
        loop.quit();
    });

    QTimer timeout;
    timeout.setSingleShot(true);
    QObject::connect(&timeout, &QTimer::timeout, &loop, [&]() {
        fprintf(stderr, "[selftest] TIMEOUT after %d ms\n", timeoutMs);
        loop.quit();
    });
    timeout.start(timeoutMs);

    room->start();   // QThread::start -> Room::run()
    loop.exec();

    room->wait(2000);
    return finished;
}

int runSelfTest(int gameCount)
{
    const QString mode = "08_zhijian";   // 标准 8 人身份局;Step 5 决策流程可能修正
    const int timeoutMs = 120000;        // 单局 2 分钟上限

    int ok = 0;
    for (int i = 0; i < gameCount; i++) {
        fprintf(stdout, "[selftest] === game %d/%d ===\n", i + 1, gameCount);
        if (runOneGame(mode, timeoutMs))
            ok++;
        else {
            fprintf(stderr, "[selftest] game %d FAILED\n", i + 1);
            return 1;
        }
    }
    fprintf(stdout, "[selftest] all %d games passed\n", ok);
    return 0;
}
```

- [ ] **Step 3: 在 `src/main.cpp` 加 `-selftest` 分支**

`src/main.cpp` 顶部 include 区加一行:

```cpp
#include "selftest.h"
```

在 `-manual` 分支之后、`else` 之前插入 `-selftest` 分支。原代码:

```cpp
    else if (argc > 1 && strcmp(argv[1], "-manual") == 0) {
        new QCoreApplication(argc, argv);
        Sanguosha = new Engine(true);
        return 0;
    } else
        new QApplication(argc, argv);
```

改为:

```cpp
    else if (argc > 1 && strcmp(argv[1], "-manual") == 0) {
        new QCoreApplication(argc, argv);
        Sanguosha = new Engine(true);
        return 0;
    } else if (argc > 1 && strcmp(argv[1], "-selftest") == 0) {
        new QCoreApplication(argc, argv);
        Sanguosha = new Engine;
        Config.init();
        int games = (argc > 2) ? QString(argv[2]).toInt() : 20;
        if (games < 1) games = 20;
        return runSelfTest(games);
    } else
        new QApplication(argc, argv);
```

- [ ] **Step 4: 把新文件加入 `QSanguosha.pro`**

`selftest.cpp/.h` 只服务主 exe(trainer 不需要),加进 `QSanguosha.pro`(不是 `engine.pri`)。在 `QSanguosha.pro` 的 `SOURCES +=` 块找到 `src/main.cpp` 那一行,其后加 `src/selftest.cpp \`;在 `HEADERS +=` 块对应位置加 `src/selftest.h \`。

- [ ] **Step 5: 构建并首次运行 — 确定性调试决策流程**

构建(改了 `.pro`,需 qmake):

```powershell
$env:Path = "F:\Qt\Qt5.14.2\5.14.2\mingw73_64\bin;F:\Qt\Qt5.14.2\Tools\mingw730_64\bin;" + $env:Path
cd F:\Projects\QSanguosha-v2\.claude\worktrees\trainer-p1-build-system\build_mingw
qmake ..\QSanguosha.pro -spec win32-g++ "CONFIG+=debug"
mingw32-make -j8 -f Makefile.Debug
```

运行(工作目录须含 `lua/`、`lang/` 等资源 —— 在 worktree 根运行):

```powershell
cd F:\Projects\QSanguosha-v2\.claude\worktrees\trainer-p1-build-system
.\build_mingw\debug\QSanguosha.exe -selftest 3
echo "exit code: $LASTEXITCODE"
```

按结果分类处理:

- **类别 A —— 编译错误 `addRobotCommand` / `game_over` / `getLuaState` 签名不符**:用 Grep 在 `src/server/room.h` 核对实际签名(如 `game_over` 信号参数、`addRobotCommand` 参数类型),改 `selftest.cpp` 对应调用。重编。
- **类别 B —— 运行报 `[selftest] room lua state init failed`**:Room 构造里 `DoLuaScript(m_lua, "lua/ai/smart-ai.lua")` 失败。确认运行目录下存在 `lua/ai/smart-ai.lua`;确认在 worktree 根运行。
- **类别 C —— TIMEOUT,游戏没动**:`room->start()` 后 `Room::run()` 可能在等"玩家就绪"。用 Grep 读 `Room::run()`(`room.cpp` 约 3147 行)与 `Room::toggleReadyCommand`,确认开局前置条件。可能需要在 `addRobotCommand` 后补一步触发(如设置房间为已满/就绪状态)。把所需调用补进 `runOneGame`。
- **类别 D —— 游戏模式字符串 `08_zhijian` 无效(崩溃或 player_count=0)**:用 Grep 搜 `src/` 里 `getModeList` / `08_` 找标准身份局的正确 mode key,改 `runSelfTest` 里的 `mode`。
- **类别 E —— 跑到一半崩溃**:这是真 bug,记录崩溃栈;若崩溃发生在已知 A 类 QMessageBox 路径(如 Room 构造的 LuaAI 警告)先跳到 Task 2 修该处再回来。
- **类别 F —— 正常打印 `all N games passed`,退出码 0**:成功,进 Step 6。

每轮处理后重编、重跑,直到类别 F。

- [ ] **Step 6: 提交**

```powershell
cd F:\Projects\QSanguosha-v2\.claude\worktrees\trainer-p1-build-system
git add src/selftest.h src/selftest.cpp src/main.cpp QSanguosha.pro
git commit -m "test: 新增 -selftest 无头全 AI 对局冒烟测试"
```

> 提交正文说明:`QSanguosha.exe -selftest [N]` 在无 GUI 下连跑 N 局(默认 5)全 AI 标准身份局到结束,退出码 0/非 0 表示通过/失败;作为引擎 GUI 解耦后续每步的回归基线。单进程连跑约十几局后会撞堆损坏(见 D-4),默认局数已据此设小。

---

## Task 2:A 类 —— 9 处 QMessageBox 改为日志

把 9 处报错弹窗换成 `qWarning()` / `qCritical()`。这些文件靠 `pch.h` 间接获得 `QMessageBox`;改为 `qWarning`(属 QtCore)后不再需要 QtWidgets。

**Files:**
- Modify: `src/core/engine.cpp`、`src/core/general.cpp`、`src/core/settings.cpp`、`src/core/util.cpp`、`src/server/room.cpp`、`src/client/client.cpp`

- [ ] **Step 1: `src/core/engine.cpp` 2 处**

第 387 行,原:
```cpp
				QMessageBox::warning(nullptr, "", tr("Duplicated skill : %1").arg(skill->objectName()));
```
改为:
```cpp
				qWarning("%s", qPrintable(tr("Duplicated skill : %1").arg(skill->objectName())));
```

第 391 行,原:
```cpp
            QMessageBox::warning(nullptr, "", tr("The engine tries to add an invalid skill"));
```
改为:
```cpp
            qWarning("%s", qPrintable(tr("The engine tries to add an invalid skill")));
```

- [ ] **Step 2: `src/core/general.cpp` 1 处**

第 120 行,原:
```cpp
        QMessageBox::warning(nullptr, "", tr("Invalid skill added to general %1").arg(objectName()));
```
改为:
```cpp
        qWarning("%s", qPrintable(tr("Invalid skill added to general %1").arg(objectName())));
```

- [ ] **Step 3: `src/core/settings.cpp` 1 处**

第 72 行,原:
```cpp
            QMessageBox::warning(nullptr, tr("Warning"), tr("Font file %1 could not be loaded!").arg(font_path));
```
改为:
```cpp
            qWarning("%s", qPrintable(tr("Font file %1 could not be loaded!").arg(font_path)));
```

- [ ] **Step 4: `src/core/util.cpp` 1 处**

第 74 行,原:
```cpp
        QMessageBox::critical(nullptr, QObject::tr("Lua script error"), error_msg);
```
改为:
```cpp
        qCritical("%s", qPrintable(error_msg));
```

- [ ] **Step 5: `src/server/room.cpp` 1 处**

第 44 行,原:
```cpp
	QMessageBox::warning(nullptr, "", "LuaAI加载失败，程序将无法进行AI操作");
```
改为:
```cpp
	qWarning("%s", "LuaAI加载失败，程序将无法进行AI操作");
```

- [ ] **Step 6: `src/client/client.cpp` 3 处**

第 291 行,原:
```cpp
		QMessageBox::warning(nullptr, tr("Warning"), tr("Setup string can not be parsed: %1").arg(setup_str));
```
改为:
```cpp
		qWarning("%s", qPrintable(tr("Setup string can not be parsed: %1").arg(setup_str)));
```

第 855 行,原:
```cpp
	QMessageBox::warning(nullptr, tr("Command format warning"), text);
```
改为:
```cpp
	qWarning("%s", qPrintable(text));
```

第 1379 行,原:
```cpp
	QMessageBox::warning(nullptr, tr("Warning"), msg);
```
改为:
```cpp
	qWarning("%s", qPrintable(msg));
```

- [ ] **Step 7: 构建验证**

增量编译(未改 `.pro`):
```powershell
$env:Path = "F:\Qt\Qt5.14.2\5.14.2\mingw73_64\bin;F:\Qt\Qt5.14.2\Tools\mingw730_64\bin;" + $env:Path
cd F:\Projects\QSanguosha-v2\.claude\worktrees\trainer-p1-build-system\build_mingw
mingw32-make -j8 -f Makefile.Debug
```
Expected: 编译链接通过。若报 `qPrintable` / `qWarning` 未定义,确认文件已 include `<QtCore>`(经 `pch.h`,应已有)。

- [ ] **Step 8: 冒烟回归 + 提交**

```powershell
cd F:\Projects\QSanguosha-v2\.claude\worktrees\trainer-p1-build-system
.\build_mingw\debug\QSanguosha.exe -selftest 3
echo "exit code: $LASTEXITCODE"
```
Expected: 退出码 0。

```powershell
git add src/core/engine.cpp src/core/general.cpp src/core/settings.cpp src/core/util.cpp src/server/room.cpp src/client/client.cpp
git commit -m "refactor: 引擎层报错弹窗改为日志输出(解耦 QtWidgets)"
```

---

## Task 3:B 类 —— QApplication 替换 + alertFocus 重定位

**Files:**
- Modify: `src/core/settings.cpp`、`src/server/server.cpp`、`src/client/client.cpp`、`src/client/client.h`、`src/ui/roomscene.cpp`、`src/ui/roomscene.h`

- [ ] **Step 1: `src/core/settings.cpp` 2 处字体**

第 81-82 行,原:
```cpp
        AppFont = value("AppFont", QApplication::font("QMainWindow")).value<QFont>();
        UIFont = value("UIFont", QApplication::font("QTextEdit")).value<QFont>();
```
改为:
```cpp
        AppFont = value("AppFont", QGuiApplication::font()).value<QFont>();
        UIFont = value("UIFont", QGuiApplication::font()).value<QFont>();
```
说明:`QGuiApplication` 无按 widget 类名取字体的重载,改用全局默认字体作 `value()` 的回退默认值;有用户配置时仍读配置,无配置时回退到全局字体——行为差异仅在"从未配置字体"的全新环境,可接受。

- [ ] **Step 2: `src/server/server.cpp` 1 处屏幕**

第 35 行,原:
```cpp
    QScreen *screen = QApplication::primaryScreen();
```
改为:
```cpp
    QScreen *screen = QGuiApplication::primaryScreen();
```
(该行在 `#ifdef ANDROID` 块内,不影响 Windows 构建,但仍按解耦要求改。)

- [ ] **Step 3: 移除 `src/client/client.h` 的 alertFocus 声明**

第 301 行,删除:
```cpp
    void alertFocus();
```

- [ ] **Step 4: 移除 `src/client/client.cpp` 的 alertFocus 连接与实现**

第 138 行,删除整行:
```cpp
	connect(Self, SIGNAL(phase_changed()), this, SLOT(alertFocus()));
```

第 1636-1640 行,删除整个函数:
```cpp
void Client::alertFocus()
{
	if (Self->getPhase() == Player::Play)
		QApplication::alert(QApplication::focusWidget());
}
```

- [ ] **Step 5: 在 `src/ui/roomscene.h` 加接收槽声明**

`roomscene.h` 的 `RoomScene` 类 `private slots:` 区(用 Grep 在 `roomscene.h` 找 `private slots:`)加一行:
```cpp
    void onSelfPhaseAlert();
```

- [ ] **Step 6: 在 `src/ui/roomscene.cpp` 实现并连接**

用 Grep 在 `roomscene.cpp` 找 `RoomScene::RoomScene`(构造函数)中已有的 `connect(ClientInstance,` 或 `connect(Self,` 调用群,在其附近加:
```cpp
    connect(Self, SIGNAL(phase_changed()), this, SLOT(onSelfPhaseAlert()));
```

在 `roomscene.cpp` 末尾(或任意函数定义区)加实现:
```cpp
void RoomScene::onSelfPhaseAlert()
{
    if (Self->getPhase() == Player::Play)
        QApplication::alert(QApplication::focusWidget());
}
```
说明:`roomscene.cpp` 是 GUI 层,`QApplication` 可用;`Self` 为全局 `ClientPlayer*`,`RoomScene` 构造时已存在(`Client` 先于 `RoomScene` 创建)。功能与原 `Client::alertFocus` 完全一致。

- [ ] **Step 7: 构建验证**

```powershell
$env:Path = "F:\Qt\Qt5.14.2\5.14.2\mingw73_64\bin;F:\Qt\Qt5.14.2\Tools\mingw730_64\bin;" + $env:Path
cd F:\Projects\QSanguosha-v2\.claude\worktrees\trainer-p1-build-system\build_mingw
mingw32-make -j8 -f Makefile.Debug
```
Expected: 编译链接通过。`roomscene.h` 改了头,相关 GUI 文件会重编。

- [ ] **Step 8: 冒烟回归 + 提交**

```powershell
cd F:\Projects\QSanguosha-v2\.claude\worktrees\trainer-p1-build-system
.\build_mingw\debug\QSanguosha.exe -selftest 3
echo "exit code: $LASTEXITCODE"
```
Expected: 退出码 0。

```powershell
git add src/core/settings.cpp src/server/server.cpp src/client/client.cpp src/client/client.h src/ui/roomscene.cpp src/ui/roomscene.h
git commit -m "refactor: QApplication 调用改 QGuiApplication,任务栏提醒移到 GUI 层"
```

---

## Task 4:C2 —— clientstruct.h 拆头 + client 层死 include 清理

把 `clientstruct.h`/`.cpp` 拆成纯数据(`serverinfostruct`)与 GUI 控件(`serverinfowidget`)两套,并清掉 client 层的死 include。这是让 `client.cpp` widget-free、从而无需搬迁的关键一步。

**Files:**
- Create: `src/client/serverinfostruct.h`、`src/client/serverinfostruct.cpp`、`src/client/serverinfowidget.h`、`src/client/serverinfowidget.cpp`
- Delete: `src/client/clientstruct.h`、`src/client/clientstruct.cpp`
- Modify: `engine.pri`、`QSanguosha.pro`、所有 `#include "clientstruct.h"` 的文件、`src/client/client.cpp`、`src/scenario/boss-mode-scenario.cpp`、`src/scenario/zombie-scenario.cpp`

- [ ] **Step 1: 创建 `src/client/serverinfostruct.h`**

```cpp
#ifndef _SERVER_INFO_STRUCT_H
#define _SERVER_INFO_STRUCT_H

#include "protocol.h"

struct ServerInfoStruct
{
    bool parse(const QString &str);
    //Get the timeout allowance for a command. Server countdown is more lenient than the client.
    //@param command: type of command
    //@return countdown for command in milliseconds.
    time_t getCommandTimeout(QSanProtocol::CommandType command, QSanProtocol::ProcessInstanceType instance);

    QString Name;
    QString GameMode;
    QString GameRuleMode;
    int OperationTimeout;
    int NullificationCountDown;
    QStringList BanPackages;
    bool RandomSeat;
    bool EnableCheat;
    bool FreeChoose;
    bool Enable2ndGeneral;
    bool EnableSame;
    bool EnableBasara;
    bool EnableHegemony;
    bool EnableAI;
    bool DisableChat;
    int MaxHpScheme;
    int Scheme0Subtraction;

    bool DuringGame;
};

extern ServerInfoStruct ServerInfo;

#endif
```

- [ ] **Step 2: 创建 `src/client/serverinfostruct.cpp`**

内容为旧 `clientstruct.cpp` 中 `ServerInfoStruct` 相关部分(全局变量定义 + 两个方法):

```cpp
#include "serverinfostruct.h"
#include "engine.h"
#include "settings.h"

ServerInfoStruct ServerInfo;

time_t ServerInfoStruct::getCommandTimeout(QSanProtocol::CommandType command, QSanProtocol::ProcessInstanceType instance)
{
    if (OperationTimeout<1)
        return 0;
    time_t timeOut = OperationTimeout * 1000;
    if (command == QSanProtocol::S_COMMAND_CHOOSE_GENERAL
        || command == QSanProtocol::S_COMMAND_ASK_GENERAL)
        timeOut = OperationTimeout * 1500;
    else if (command == QSanProtocol::S_COMMAND_SKILL_GUANXING
        || command == QSanProtocol::S_COMMAND_ARRANGE_GENERAL)
        timeOut = OperationTimeout * 2000;
    else if (command == QSanProtocol::S_COMMAND_NULLIFICATION)
        timeOut = NullificationCountDown * 1000;

    if (instance == QSanProtocol::S_SERVER_INSTANCE)
        timeOut += Config.S_SERVER_TIMEOUT_GRACIOUS_PERIOD;
    return timeOut;
}

bool ServerInfoStruct::parse(const QString &_str)
{
	if (_str.isEmpty()) {
        DuringGame = false;
    } else {
        DuringGame = true;

        QStringList str = _str.split(":");

        QString server_name = str.at(0);
        Name = QString::fromUtf8(QByteArray::fromBase64(server_name.toLatin1()));

        GameMode = str.at(1);
        if (GameMode.startsWith("02_1v1") || GameMode.startsWith("06_3v3")) {
            GameRuleMode = GameMode.mid(6);
            GameMode = GameMode.mid(0, 6);
        }
        OperationTimeout = str.at(2).toInt();
        NullificationCountDown = str.at(3).toInt();

        BanPackages = str.at(4).split("+");

        QString flags = str.at(5);

        RandomSeat = flags.contains("R");
        EnableCheat = flags.contains("C");
        FreeChoose = EnableCheat && flags.contains("F");
        Enable2ndGeneral = flags.contains("S");
        EnableSame = flags.contains("T");
        EnableBasara = flags.contains("B");
        EnableHegemony = flags.contains("H");
        EnableAI = flags.contains("A");
        DisableChat = flags.contains("M");

        if (flags.contains("1"))
            MaxHpScheme = 1;
        else if (flags.contains("2"))
            MaxHpScheme = 2;
        else if (flags.contains("3"))
            MaxHpScheme = 3;
        else {
            MaxHpScheme = 0;
            for (char c = 'a'; c <= 'r'; c++) {
                if (flags.contains(c)) {
                    Scheme0Subtraction = int(c) - int('a') - 5;
                    break;
                }
            }
        }
    }

    return true;
}
```

- [ ] **Step 3: 创建 `src/client/serverinfowidget.h`**

```cpp
#ifndef _SERVER_INFO_WIDGET_H
#define _SERVER_INFO_WIDGET_H

#include "serverinfostruct.h"

#include <QWidget>

class QLabel;
class QListWidget;

class ServerInfoWidget : public QWidget
{
    Q_OBJECT

public:
    ServerInfoWidget(bool show_lack = false);
    void fill(const ServerInfoStruct &info, const QString &address);
    void updateLack(int count);
    void clear();

private:
    QLabel *name_label;
    QLabel *address_label;
    QLabel *port_label;
    QLabel *game_mode_label;
    QLabel *player_count_label;
    QLabel *two_general_label;
    QLabel *same_label;
    QLabel *basara_label;
    QLabel *hegemony_label;
    QLabel *max_hp_label;
    QLabel *random_seat_label;
    QLabel *enable_cheat_label;
    QLabel *free_choose_label;
    QLabel *enable_ai_label;
    QLabel *time_limit_label;
    QLabel *lack_label;
    QListWidget *list_widget;
};

#endif
```

- [ ] **Step 4: 创建 `src/client/serverinfowidget.cpp`**

内容为旧 `clientstruct.cpp` 中 `ServerInfoWidget` 相关部分:

```cpp
#include "serverinfowidget.h"
#include "engine.h"
#include "settings.h"

#include <QLabel>
#include <QListWidget>
#include <QListView>
#include <QFormLayout>
#include <QCheckBox>
#include <QIcon>
#include <QPixmap>

ServerInfoWidget::ServerInfoWidget(bool show_lack)
{
    name_label = new QLabel;
    address_label = new QLabel;
    port_label = new QLabel;
    game_mode_label = new QLabel;
    player_count_label = new QLabel;
    two_general_label = new QLabel;
    same_label = new QLabel;
    basara_label = new QLabel;
    hegemony_label = new QLabel;
    random_seat_label = new QLabel;
    enable_cheat_label = new QLabel;
    free_choose_label = new QLabel;
    enable_ai_label = new QLabel;
    time_limit_label = new QLabel;
    max_hp_label = new QLabel;

    list_widget = new QListWidget;
    list_widget->setViewMode(QListView::IconMode);
    list_widget->setMovement(QListView::Static);

    QFormLayout *layout = new QFormLayout;
    layout->addRow(tr("Server name"), name_label);
    layout->addRow(tr("Address"), address_label);
    layout->addRow(tr("Port"), port_label);
    layout->addRow(tr("Game mode"), game_mode_label);
    layout->addRow(tr("Player count"), player_count_label);
    layout->addRow(tr("2nd general mode"), two_general_label);
    layout->addRow(tr("Same Mode"), same_label);
    layout->addRow(tr("Basara Mode"), basara_label);
    layout->addRow(tr("Hegemony Mode"), hegemony_label);
    layout->addRow(tr("Max HP scheme"), max_hp_label);
    layout->addRow(tr("Random seat"), random_seat_label);
    layout->addRow(tr("Enable cheat"), enable_cheat_label);
    layout->addRow(tr("Free choose"), free_choose_label);
    layout->addRow(tr("Enable AI"), enable_ai_label);
    layout->addRow(tr("Operation time"), time_limit_label);
    layout->addRow(tr("Extension packages"), list_widget);

    if (show_lack) {
        lack_label = new QLabel;
        layout->addRow(tr("Lack"), lack_label);
    } else
        lack_label = nullptr;

    setLayout(layout);
}

void ServerInfoWidget::fill(const ServerInfoStruct &info, const QString &address)
{
    name_label->setText(info.Name);
    address_label->setText(address);
    game_mode_label->setText(Sanguosha->getModeName(info.GameMode));
    int player_count = Sanguosha->getPlayerCount(info.GameMode);
    player_count_label->setText(QString::number(player_count));
    port_label->setText(QString::number(Config.ServerPort));
    two_general_label->setText(info.Enable2ndGeneral ? tr("Enabled") : tr("Disabled"));
    same_label->setText(info.EnableSame ? tr("Enabled") : tr("Disabled"));
    basara_label->setText(info.EnableBasara ? tr("Enabled") : tr("Disabled"));
    hegemony_label->setText(info.EnableHegemony ? tr("Enabled") : tr("Disabled"));

    if (info.Enable2ndGeneral) {
        switch (info.MaxHpScheme) {
        case 0: max_hp_label->setText(QString(tr("Sum - %1")).arg(info.Scheme0Subtraction)); break;
        case 1: max_hp_label->setText(tr("Minimum")); break;
        case 2: max_hp_label->setText(tr("Maximum")); break;
        case 3: max_hp_label->setText(tr("Average")); break;
        }
    } else {
        max_hp_label->setText(tr("2nd general is disabled"));
        max_hp_label->setEnabled(false);
    }

    random_seat_label->setText(info.RandomSeat ? tr("Enabled") : tr("Disabled"));
    enable_cheat_label->setText(info.EnableCheat ? tr("Enabled") : tr("Disabled"));
    free_choose_label->setText(info.FreeChoose ? tr("Enabled") : tr("Disabled"));
    enable_ai_label->setText(info.EnableAI ? tr("Enabled") : tr("Disabled"));

    if (info.OperationTimeout<1)
        time_limit_label->setText(tr("No limit"));
    else
        time_limit_label->setText(tr("%1 seconds").arg(info.OperationTimeout));

    list_widget->clear();

    static QIcon enabled_icon("image/system/enabled.png");
    static QIcon disabled_icon("image/system/disabled.png");

	foreach (const Package *package, Sanguosha->getPackages()) {
		if (package->inherits("Scenario"))
			continue;

        bool disabled = info.BanPackages.contains(package->objectName());
		QString package_name = Sanguosha->translate(package->objectName());
        QCheckBox *checkbox = new QCheckBox(package_name);
        checkbox->setChecked(!disabled);

        new QListWidgetItem(disabled ? disabled_icon : enabled_icon, package_name, list_widget);
    }
}

void ServerInfoWidget::updateLack(int count)
{
    if (lack_label)
        lack_label->setPixmap(QPixmap(QString("image/system/number/%1.png").arg(count)));
}

void ServerInfoWidget::clear()
{
    name_label->clear();
    address_label->clear();
    port_label->clear();
    game_mode_label->clear();
    player_count_label->clear();
    two_general_label->clear();
    same_label->clear();
    basara_label->clear();
    hegemony_label->clear();
    random_seat_label->clear();
    enable_cheat_label->clear();
    free_choose_label->clear();
    time_limit_label->clear();
    list_widget->clear();
}
```

- [ ] **Step 5: 删除旧文件**

```powershell
cd F:\Projects\QSanguosha-v2\.claude\worktrees\trainer-p1-build-system
git rm src/client/clientstruct.h src/client/clientstruct.cpp
```

- [ ] **Step 6: 更新 `engine.pri`**

`engine.pri` 第 9 行 `src/client/clientstruct.cpp \` 改为 `src/client/serverinfostruct.cpp \`。
第 109 行 `src/client/clientstruct.h \` 改为 `src/client/serverinfostruct.h \`。
(`serverinfowidget.{h,cpp}` 不进 engine.pri —— 见下一步。)

- [ ] **Step 7: 把 `serverinfowidget` 加入 `QSanguosha.pro`**

`serverinfowidget.cpp/.h` 是 GUI,只进主 exe。在 `QSanguosha.pro` 的 `SOURCES +=` 块加 `src/client/serverinfowidget.cpp \`,`HEADERS +=` 块加 `src/client/serverinfowidget.h \`。

- [ ] **Step 8: 改 include —— `clientstruct.h` 改名扫描**

用 Grep 列出所有 `#include "clientstruct.h"` 的文件:
```
Grep pattern='#include "clientstruct.h"' path=src
```
对**每一个**命中文件,把该行改为 `#include "serverinfostruct.h"`。

- [ ] **Step 9: 给 ServerInfoWidget 使用者补 widget 头**

用 Grep 找用到 `ServerInfoWidget` 类型的文件:
```
Grep pattern='ServerInfoWidget' path=src
```
排除 `serverinfowidget.h`/`.cpp` 自身。对其余每个命中文件(应为 `src/dialog/` 或 `src/ui/` 下的少数 GUI 文件),在其 include 区补一行 `#include "serverinfowidget.h"`。

- [ ] **Step 10: 清理 client 层死 include**

`src/client/client.cpp` 第 4 行,删除:
```cpp
#include "choosegeneraldialog.h"
```

`src/scenario/boss-mode-scenario.cpp` 第 5 行,删除:
```cpp
#include "client.h"
```

`src/scenario/zombie-scenario.cpp` 第 5 行,删除:
```cpp
#include "client.h"
```

- [ ] **Step 11: 构建验证**

改了 `.pri`/`.pro`/新增文件,需 qmake:
```powershell
$env:Path = "F:\Qt\Qt5.14.2\5.14.2\mingw73_64\bin;F:\Qt\Qt5.14.2\Tools\mingw730_64\bin;" + $env:Path
cd F:\Projects\QSanguosha-v2\.claude\worktrees\trainer-p1-build-system\build_mingw
qmake ..\QSanguosha.pro -spec win32-g++ "CONFIG+=debug"
mingw32-make -j8 -f Makefile.Debug
```
Expected: 编译链接通过。
- 若报某文件找不到 `ServerInfoStruct` —— Step 8 漏了该文件的 include,补改。
- 若报某文件找不到 `ServerInfoWidget` —— Step 9 漏了该文件,补 `#include "serverinfowidget.h"`。
- 若报 `clientstruct.h` 找不到 —— 仍有文件引用旧头,重跑 Step 8 的 Grep。

- [ ] **Step 12: 冒烟回归 + 提交**

```powershell
cd F:\Projects\QSanguosha-v2\.claude\worktrees\trainer-p1-build-system
.\build_mingw\debug\QSanguosha.exe -selftest 3
echo "exit code: $LASTEXITCODE"
```
Expected: 退出码 0。

```powershell
git add -A src/client QSanguosha.pro engine.pri src/scenario/boss-mode-scenario.cpp src/scenario/zombie-scenario.cpp
git commit -m "refactor: 拆分 clientstruct 头(数据/GUI 分离),清理 client 层死 include"
```
> 提交正文:`clientstruct.h` 同时定义纯数据 `ServerInfoStruct` 与 GUI 控件 `ServerInfoWidget`,include 它的引擎代码被迫拖入 QtWidgets。拆成 `serverinfostruct`(数据,留 engine.pri)与 `serverinfowidget`(GUI,仅主 exe)。一并删掉 `client.cpp` / 两个 scenario 的死 include。

---

## Task 5:C3 —— server.h 的 4 个对话框类抽到 src/dialog/

`server.h` 内混了 4 个 QDialog 子类(`Select3v3GeneralDialog`、`BanlistDialog`、`ServerDialog`、`BossModeCustomAssignDialog`)与 `Server` 类。把对话框抽到 `src/dialog/serverdialogs.{h,cpp}`,让 `server.h`/`.cpp` 只剩 `Server`。

**Files:**
- Create: `src/dialog/serverdialogs.h`、`src/dialog/serverdialogs.cpp`
- Modify: `src/server/server.h`、`src/server/server.cpp`、`src/dialog/mainwindow.cpp`、`engine.pri`、`QSanguosha.pro`

- [ ] **Step 1: 创建 `src/dialog/serverdialogs.h`**

新建文件。内容 = `server.h` 第 14-207 行(4 个对话框类的完整声明,逐字照搬),外加头文件框架:

```cpp
#ifndef _SERVER_DIALOGS_H
#define _SERVER_DIALOGS_H

#include "src/pch.h"

class Package;
class QRadioButton;

// ↓↓↓ 此处粘贴 server.h 第 14-207 行的 4 个对话框类声明,逐字不改:
//   class Select3v3GeneralDialog : public QDialog { ... };
//   class BanlistDialog : public QDialog { ... };
//   class ServerDialog : public QDialog { ... };
//   class BossModeCustomAssignDialog : public QDialog { ... };

#endif
```

操作:用 Read 读 `src/server/server.h` 第 14-207 行,把这 194 行原样粘进上面注释标记处。

- [ ] **Step 2: 从 `src/server/server.h` 删除 4 个对话框类**

删除 `server.h` 第 14-207 行(4 个对话框类声明)。删除后 `server.h` 顶部应为:
```cpp
#ifndef _SERVER_H
#define _SERVER_H

class Room;
class QRadioButton;
class ServerSocket;
class ClientSocket;
class QtUpnpPortMapping;

#include "src/pch.h"

class Package;

class ServerPlayer;

class Server : public QObject
{
    ...
```
(即原第 209 行 `class ServerPlayer;` 起的内容直接接在 `class Package;` 之后。)

- [ ] **Step 3: 创建 `src/dialog/serverdialogs.cpp`**

新建文件。内容 = 把 `server.cpp` 中 4 个对话框类的所有成员函数实现搬过来。

操作:
1. `serverdialogs.cpp` 顶部写:
   ```cpp
   #include "serverdialogs.h"
   #include "server.h"
   #include "settings.h"
   #include "engine.h"
   #include "banpair.h"
   #include "choosegeneraldialog.h"
   #include "customassigndialog.h"
   #include "miniscenarios.h"
   #include "skin-bank.h"
   #include "gamerule.h"
   #include "serverinfostruct.h"
   ```
2. 用 Read 读 `server.cpp`,把以下函数实现**整段剪切**到 `serverdialogs.cpp`(按 server.cpp 调查的行号区间,实际以函数签名为准定位):
   - `ServerDialog` 的全部成员函数(构造函数 + `createBasicTab` / `createPackageTab` / `createAdvancedTab` / `createMiscTab` / `createButtonLayout` / `createGameModeBox` / `create1v1Box` / `create3v3Box` / `createXModeBox` / `config` / 全部 private slots:`setMaxHpSchemeBox` / `onConsoleButtonClicked` / `onServerButtonClicked` / `onDetectButtonClicked` / `select3v3Generals` / `edit1v1Banlist` / `updateButtonEnablility` / `doCustomAssign` / `doBossModeCustomAssign` / `setMiniCheckBox` / `selectAllGenerals` / `deselectAllGenerals` / `selectReverseGenerals` / `selectAllCards` / `deselectAllCards` / `selectReverseCards`)
   - `Select3v3GeneralDialog` 的全部成员函数(构造 + `fillTabWidget` / `fillListWidget` / `save3v3Generals` / `toggleCheck`)
   - `BanlistDialog` 的全部成员函数(构造 + `addGeneral` / `add2ndGeneral` / `addPair` / `doAdd2ndButton` / `doAddButton` / `doRemoveButton` / `save` / `saveAll` / `switchTo`)
   - `BossModeCustomAssignDialog` 的全部成员函数(构造 + `config`)
   定位方式:这些函数的实现以 `ReturnType ClassName::method(...)` 形式出现,用 Grep 搜 `Select3v3GeneralDialog::`、`BanlistDialog::`、`ServerDialog::`、`BossModeCustomAssignDialog::` 逐个定位,整段移动。

> 注意:`server.cpp` 中 `Server::` 开头的函数(`Server` 类自身实现)**保留不动**。只搬 4 个对话框类的实现。

- [ ] **Step 4: 修 `server.cpp` 的 include**

对话框实现搬走后,`server.cpp` 若不再用 `choosegeneraldialog.h` / `customassigndialog.h` / `skin-bank.h`,删除对应 `#include`。保守做法:先不删,Step 6 编译通过后,逐个注释掉再编译,能过就删。`server.cpp` 顶部应保留 `#include "server.h"`、`#include "serverdialogs.h"`(因 `Server` 类的某些代码可能 new 对话框——若有则需 include)。用 Grep 在改后的 `server.cpp` 搜 4 个对话框类名,若仍有引用则保留 `#include "serverdialogs.h"`。

- [ ] **Step 5: 修 `mainwindow.cpp` 的 include**

`src/dialog/mainwindow.cpp` 用到 `ServerDialog`(约 170 行)和 `BanlistDialog`(约 853 行)。在 `mainwindow.cpp` 的 include 区加:
```cpp
#include "serverdialogs.h"
```

- [ ] **Step 6: 更新构建文件**

`serverdialogs.{h,cpp}` 是 GUI(QDialog 子类),只进主 exe。在 `QSanguosha.pro` 的 `SOURCES +=` 加 `src/dialog/serverdialogs.cpp \`,`HEADERS +=` 加 `src/dialog/serverdialogs.h \`。

`server.h`/`server.cpp` 仍在 `engine.pri`(`Server` 类是服务端逻辑),不改 engine.pri 的 server 条目。

- [ ] **Step 7: 构建验证**

```powershell
$env:Path = "F:\Qt\Qt5.14.2\5.14.2\mingw73_64\bin;F:\Qt\Qt5.14.2\Tools\mingw730_64\bin;" + $env:Path
cd F:\Projects\QSanguosha-v2\.claude\worktrees\trainer-p1-build-system\build_mingw
qmake ..\QSanguosha.pro -spec win32-g++ "CONFIG+=debug"
mingw32-make -j8 -f Makefile.Debug
```
Expected: 编译链接通过。
- 报 `ServerDialog` 等未定义 —— 某 .cpp 用了对话框但没 include `serverdialogs.h`,补上。
- 报某对话框成员函数 `multiple definition` 或 `undefined reference` —— Step 3 搬运时漏搬或重复,核对该函数。
- 报 `serverdialogs.cpp` 里某符号未定义 —— Step 3 顶部 include 不全,按报错补。

- [ ] **Step 8: 冒烟回归 + GUI 抽查 + 提交**

```powershell
cd F:\Projects\QSanguosha-v2\.claude\worktrees\trainer-p1-build-system
.\build_mingw\debug\QSanguosha.exe -selftest 3
echo "exit code: $LASTEXITCODE"
```
Expected: 退出码 0。

GUI 抽查(C3 动了服务器配置对话框):手动启动 `QSanguosha.exe`,点"开始服务器" → 确认 `ServerDialog` 正常弹出、各标签页正常;点其中"管理 1v1 禁将表" → 确认 `BanlistDialog` 弹出。关闭即可。

```powershell
git add -A src/server src/dialog QSanguosha.pro
git commit -m "refactor: server 配置对话框从 server.h 抽到 src/dialog/serverdialogs"
```
> 提交正文:`server.h` 原本把 4 个 QDialog 子类(Select3v3GeneralDialog / BanlistDialog / ServerDialog / BossModeCustomAssignDialog)与 `Server` 服务端逻辑混在一头,include `server.h` 即被迫拖入 QtWidgets。对话框抽到 `src/dialog/serverdialogs`,`server.h`/`.cpp` 只剩 `Server`。

---

## Task 6:Plan A 收尾验证

确认 Plan A 范围内引擎层已 widget-free,主 exe 行为不变。trainer 完整无 widgets 构建留待 Plan B(C1)完成后。

**Files:** 无(仅验证)

- [ ] **Step 1: 主 exe 全量重建**

```powershell
$env:Path = "F:\Qt\Qt5.14.2\5.14.2\mingw73_64\bin;F:\Qt\Qt5.14.2\Tools\mingw730_64\bin;" + $env:Path
cd F:\Projects\QSanguosha-v2\.claude\worktrees\trainer-p1-build-system\build_mingw
mingw32-make -j8 -f Makefile.Debug
```
Expected: 链接通过,产出 `QSanguosha.exe`。

- [ ] **Step 2: 引擎侧 QtWidgets 残留检查**

```
Grep pattern='QMessageBox|QApplication::|#include <QtWidgets' path=src/core
Grep pattern='QMessageBox|QApplication::|#include <QtWidgets' path=src/server
Grep pattern='QMessageBox|QApplication::|#include <QtWidgets' path=src/scenario
```
Expected: 三处均无结果(C1 范围内 `getDialog` 相关的 QtWidgets 由 Plan B 处理,不计;若 `package/` 仍有 `getDialog`/`QDialog` 属 Plan B 范围)。

- [ ] **Step 3: 冒烟测试连跑**

```powershell
cd F:\Projects\QSanguosha-v2\.claude\worktrees\trainer-p1-build-system
.\build_mingw\debug\QSanguosha.exe -selftest 5
echo "exit code: $LASTEXITCODE"
```
Expected: `all 5 games passed`,退出码 0。注:exe 运行 cwd 须为含 modded `lua/` 的目录;勿用 `-selftest 20` 等大局数,单进程连跑十几局会撞堆损坏(见 D-4)。

- [ ] **Step 4: 主 exe 行为抽查**

手动启动 `QSanguosha.exe`:确认主菜单正常;开一局单机游戏跑几个回合确认正常;`-server` 模式启动一次确认无异常。

- [ ] **Step 5: 标记 Plan A 完成**

无需提交。Plan A 范围(spec §13 步骤 1-4)完成。trainer 此时仍无法无 widgets 构建——`package/` 与 `lua-wrapper` 的 `getDialog` 耦合属 Plan B(C1)。继续 [Plan B](2026-05-15-engine-gui-decouple-b-getdialog.md)。

---

## 自检小结

- **spec 覆盖**:A(§6)→Task 2;B(§7)→Task 3;C2(§4)→Task 4;C3(§5)→Task 5;client 层(§8)→Task 3/4;冒烟测试(§10.2)→Task 1;收尾(§13)→Task 6。C1(§3)= Plan B。
- **依赖顺序**:Task 1(基线)必须最先;Task 2-5 每步后重跑 Task 1 的冒烟测试;Task 4 必须在"清理 client 死 include"前完成 clientstruct 拆分(同一 Task 内有序)。
- Task 1 探索性,采 P1 Task 4 式确定性决策流程,非占位符。
