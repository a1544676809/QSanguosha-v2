# 引擎 GUI 解耦 —— 工作交接文档

**日期**:2026-05-15
**用途**:供新会话 / 新 worktree 接手"引擎层从 QtWidgets 解耦"工作。读完本文即可恢复上下文。

---

## 1. 全局背景

**大目标**:给 QSanguosha-v2 加一个 NN AI 训练器,独立 `qsanguosha-trainer.exe`(sibling exe),跑 SmartAI 自对战采数据 + ONNX 推理。完整设计见 [`docs/specs/2026-05-15-trainer-design.md`](../specs/2026-05-15-trainer-design.md)。

**实施拆 8 个 sub-plan**(见 trainer spec §14)。第一个是 **P1 build-system**:[`docs/plans/2026-05-15-trainer-p1-build-system.md`](2026-05-15-trainer-p1-build-system.md)。

**P1 执行中遇阻**:trainer 要求 headless、不链 QtWidgets。但实测发现 QSanguosha 引擎层(core/server/scenario/package/client)**弥散依赖 QtWidgets**,trainer 无法在不链 QtWidgets 的前提下构建。

**用户决策**:不接受 trainer 强链 QtWidgets;投入做一个"引擎 GUI 解耦"子项目,走完整 brainstorm → spec → plan 流程。**这份文档就是为接手该子项目准备的。**

---

## 2. P1 已完成部分(已提交)

P1 build-system 的铺垫已完成并提交。**这些提交保留在分支 `worktree-trainer-p1-build-system` 上,未合并入 `doom`**(用户要求 doom 保持干净)。

| commit | 位置 | 内容 |
|---|---|---|
| `4339c468` | doom(及分支) | docs:trainer 设计 spec + P1 plan |
| `034a3b1f` | 仅分支 | build:抽出 `engine.pri` —— 主 exe 与 trainer 共享的非 GUI 文件清单,`$$PWD` 锚定路径 |
| `85613329` | 仅分支 | build:trainer P1 半成品 —— sibling exe 骨架(WIP) |
| `318f2ad3` | 仅分支 | docs:本交接文档 |

> trainer 设计 spec 与 P1 plan(`4339c468`)在 `doom` 上;engine.pri/trainer 骨架/pch.h 门控/本文档只在 `worktree-trainer-p1-build-system` 分支上。

具体已落地:

- **`engine.pri`**:仓库根新增,列出引擎/服务端/扩展包/场景/工具/Lua/SWIG 的 SOURCES+HEADERS。用 `$$PWD` 锚定,可被仓库根 `QSanguosha.pro` 与 `trainer/trainer.pro` 共同 include。INCLUDEPATH 含仓库根(因 `card.h` 等用 `#include "src/pch.h"` 前缀路径)。
- **`QSanguosha.pro`**:重构为 `include(engine.pri)` + 仅保留 GUI 层(client?见下/dialog/ui)。**主 exe 构建结果已验证不变**(完整构建 + 链接通过)。
- **`trainer/main.cpp`**:stub 入口,构造 `Engine(true)` 打印武将数。
- **`trainer/trainer.pro`**:trainer 的 qmake 子项目,`QT = core gui network sql`(无 widgets),`include(../engine.pri)`,定义 `QSAN_TRAINER_BUILD`,强制包含 pch.h。
- **`src/pch.h`**:加 `QSAN_TRAINER_BUILD` 门控 —— 该宏定义时走 `<QtGui>` 分支(不拉 `<QtWidgets>`/`<QtQml>`/`<ft2build.h>`);主 exe 不定义该宏,行为与历史完全一致。

### 构建环境注意(踩过的坑)

- **`swig/` 与 `tools/` 整个目录被 `.gitignore` 忽略** —— 全新 checkout 的 worktree 缺这两个目录。`swig/` 含手写的 `.i` 接口文件 + 生成的 `sanguosha_wrap.cxx`;`tools/swig/swig.exe` 是 SWIG 二进制。新 worktree 必须从主仓 `F:/Projects/QSanguosha-v2/` 复制这两个目录过去才能构建。
- Qt:`F:\Qt\Qt5.14.2\5.14.2\mingw73_64\bin`;MinGW:`F:\Qt\Qt5.14.2\Tools\mingw730_64\bin`。
- `mingw32-make` 的 `-j` 必须给显式数字(如 `-j8`),`$env:NUMBER_OF_PROCESSORS` 在工具上下文里可能为空。
- 主 exe 构建产物缺运行时 DLL(debug 版需 `fmodexL.dll` 等),`e:/games/QSanguosha-local/` 只有 release DLL。这是部署问题,与重构无关。

---

## 3. P1 阻塞点

- **P1 Task 4(构建 trainer)、Task 5(验证)未完成**,等本解耦子项目做完再续。
- 阻塞根因:见下节调研结论。

---

## 4. 解耦调研结论(已核实)

调研范围:`src/core`、`src/server`、`src/scenario`、`src/util`、`src/package`、`src/client`(不含本就是 GUI 的 `src/ui`、`src/dialog`)。

### A 类 —— 平凡(QMessageBox)

约 11 处 `QMessageBox::warning/information` 报错弹窗,分布在 ~6 文件:`engine.cpp`、`general.cpp`、`settings.cpp`、`util.cpp`、`room.cpp`、`client.cpp`。**全部可机械替换为 `qWarning()`/`qCritical()` 日志**。无设计争议,是纯改进。

### B 类 —— 中等(QApplication)

3 处:
- `settings.cpp` L81-82:`QApplication::font(...)` 取全局字体 → 改 `QGuiApplication` 或从配置读。
- `server.cpp` L35:`QApplication::primaryScreen()`(Android 屏幕检测)→ `QGuiApplication::primaryScreen()`。
- `client.cpp` L1639:`QApplication::alert(...)` 窗口告警 → GUI 层专属。

### C 类 —— 结构性(真耦合,有设计取舍)

1. **`Skill::getDialog()` 返回 `QDialog*`**:`src/core/skill.h` L4 已是前向声明 `class QDialog;`,L39 `virtual QDialog *getDialog() const;`。skill.h 本身**不拉 QtWidgets**(前向声明足够)。真正耦合在 **~11 个 package 文件 + server.cpp 真的 `new` 出 QDialog 子类**(技能选择 UI):`mobile-strengthen / mobile / mountain / ol-strengthen / ol / olwenwu / sp / tenyear2 / wind / yczh2016 / yjcm2015`。共 21 个 package 文件提到 `getDialog`,其中约 11 个真正创建对话框。

2. **`clientstruct.h` 数据与 GUI 混头**:`src/client/clientstruct.h` 同时定义 `ServerInfoStruct`(纯数据,被 `engine.cpp`/`general.cpp`/`room.cpp` 等 core/server 代码 include 使用 `extern ServerInfoStruct ServerInfo`)与 `ServerInfoWidget : public QWidget`(17 个 `QLabel*` + 1 个 `QListWidget*` 成员,纯 GUI)。include 该头即被迫拖入 QtWidgets。**拆头**:`serverinfostruct.h`(纯数据)/ `serverinfowidget.h`(GUI)。

3. **`server.h` 的 QDialog 子类**:`server.h` 内有 `Select3v3GeneralDialog`/`BanlistDialog`/`ServerDialog`(~60 成员)/`BossModeCustomAssignDialog`,均 `: public QDialog`,与 server 逻辑混在一头。`server.cpp` L8-9 include `choosegeneraldialog.h`/`customassigndialog.h`,L1173/L1181 在按钮槽里 `new` 它们。

### core ↔ client 耦合

`src/core/` 的 `card.cpp`/`skill.cpp`/`general.cpp`/`player.cpp` include `clientplayer.h` 但**疑似无实际使用(死 include,可删)**。`engine.cpp`/`room.cpp` include `clientstruct.h` 是为访问 `ServerInfoStruct`(纯数据)——拆头后即解决。

> 注:P1 阶段把 `src/client/*` 暂收入了 `engine.pri`。解耦时需重新判断 client 4 个文件(aux-skills/client/clientplayer/clientstruct)的归属——`client.cpp`/`clientstruct.cpp` 是 GUI 耦合的,可能该移出 engine.pri 回 GUI 侧;但 core 需要 `ServerInfoStruct`。

### 难度结论

中等。机械部分(A+B,~14 处)数小时。硬骨头(C,3 项)是头文件拆分 + 对话框归属重构。引擎与 GUI **非深度纠缠**(ServerInfo 只是数据传递,dialog 限于 UI 初始化),可干净切分。

---

## 5. brainstorm 卡在哪 —— 待回答的设计问题

解耦子项目正在 brainstorm 阶段,**卡在第一个、也是决定全局形状的问题:解耦激进度**。三个选项:

| 选项 | 内容 | 代价 |
|---|---|---|
| **混合(推荐)** | 头文件拆分(clientstruct/server.h)、QMessageBox→qWarning、QApplication→QGuiApplication 这些纯改进干净做;只有 ~11 个 package 真正 `new` 对话框处用 `#ifdef QSAN_TRAINER_BUILD` 守护 | 快、可控、主 exe 零影响 |
| **彻底干净** | 对话框类全移到 UI 层,getDialog 走 factory/registry 注册,引擎零 `#ifdef` | 工作量 ×2-3,改动面大,但最上游友好 |
| **最小** | 全程 `#ifdef`,连头文件都不拆 | 最快,但引擎代码被构建开关污染,上游难接受 |

**新会话从这个问题继续 brainstorm。**

---

## 6. 新会话如何接手

1. **新建 worktree,基于 `worktree-trainer-p1-build-system` 分支**(P1 铺垫都在该分支上,未进 doom)。
   - 注意:`EnterWorktree` 默认从 `worktree.baseRef` 指定的 ref 分支(当前配置为 `head`,即当前 HEAD)。要让新 worktree 含 P1 铺垫,创建后需 `git reset --hard worktree-trainer-p1-build-system` 把新分支对齐到该分支,或用 `git worktree add` 显式指定基线分支。
2. 复制 `swig/`、`tools/` 两个目录到新 worktree(它们 gitignored,见 §2 构建环境注意)。
3. 读:本文档 + [`trainer 设计 spec`](../specs/2026-05-15-trainer-design.md)。
4. 重新 invoke `superpowers:brainstorming` skill,继续解耦子项目的设计 —— 从 §5 那个"激进度"问题答起。
5. brainstorm → 写解耦 spec(`docs/specs/2026-05-15-engine-gui-decouple-design.md`)→ writing-plans → 执行。
6. 解耦完成后,回到 P1 [plan](2026-05-15-trainer-p1-build-system.md) 的 Task 4-5,完成 trainer 构建与验证。

---

## 7. 任务状态快照

- P1:Task 1-3 完成(engine.pri / trainer 骨架),Task 4-5 阻塞。
- 解耦子项目:brainstorm 进行中,卡在"激进度"问题(§5)。
