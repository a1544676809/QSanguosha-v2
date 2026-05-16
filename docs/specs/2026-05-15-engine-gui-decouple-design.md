# 引擎 GUI 解耦设计

**日期**:2026-05-15
**状态**:设计已定稿 → 已转 Plan A/B;**2026-05-15 执行 Plan A 时实测推翻部分前提,据实修订**(§1 目标、§2 范围、§7.5 新增 D 类、§10.2 冒烟测试、§12 风险、§13 顺序)
**前置**:[trainer 设计 spec](2026-05-15-trainer-design.md)、[引擎 GUI 解耦交接文档](../plans/2026-05-15-engine-gui-decouple-handoff.md)

---

## 1. 背景与目标

QSanguosha-v2 正在做 NN AI 训练器(独立 `qsanguosha-trainer.exe`,headless 跑 SmartAI 自对战)。trainer 要求 **不链 QtWidgets**。但引擎层(`src/core` / `src/server` / `src/scenario` / `src/package` / `src/util`)弥散依赖 QtWidgets,trainer 无法构建。trainer 项目 P1(build-system)因此阻塞,衍生出本"引擎 GUI 解耦"子项目。

**目标**:让 `engine.pri` 列出的引擎侧源文件能在 `QT = core gui network sql`(**无 widgets**)下编译、链接通过,且**主 `QSanguosha.exe` 行为零变化**。

> **执行修订(2026-05-15)**:Plan A Task 1 实测发现,引擎不仅"链 QtWidgets",还存在**只在无头全 AI 对局下才暴露的运行时 bug**——代码假设有人类房主 / 有 GUI 存在(如 `Room::canPause` 对空 `player` 取值崩溃)。"编译链接通过"不等于"能跑"。目标因此扩展:引擎还须能真正无头跑完一局标准身份局(见 §7.5 D 类、§10.2)。

**激进度决策**:采用**彻底干净**方案——对话框类全部移到 UI 层,`getDialog()` 走 registry,引擎代码里**零 `#ifdef QSAN_TRAINER_BUILD`**。理由:这次解耦要回馈上游开源项目,引擎代码不应被构建开关污染。代价是工作量比"混合方案"大 2-3 倍,可接受。

---

## 2. 范围

覆盖交接文档调研得出的 A / B / C 三类耦合,外加 Plan A 执行中实测发现的 D 类:

| 类 | 内容 | 量级 |
|---|---|---|
| A | `QMessageBox::*` → 日志 | 9 处 |
| B | `QApplication::*` → `QGuiApplication::*` / 重定位 | 3 处 |
| C1 | `getDialog()` 虚函数 → 描述符 + UI 层 registry | 66 处 override + 12 个对话框类迁移 |
| C2 | `clientstruct.h` 拆头(数据 / GUI 分离) | 1 头拆 2 |
| C3 | `server.h` 的 4 个 QDialog 子类抽到 UI 层 | 4 类 |
| D | 无头逻辑 bug:代码假设有人类玩家 / GUI 存在,纯 AI 无头对局下运行时崩溃 | 数量未知,迭代发现 |

**附带**:`src/client/` 文件的构建归属处理(见 §8)——经核实绝大部分留在 `engine.pri` 即可。

**不在范围**:trainer 自身组件、Room signals 注入、ONNX 集成等——属 trainer 后续 sub-plan。

---

## 3. C1:getDialog 解耦

### 3.1 问题

技能(`Skill`)用到时有时要弹对话框让玩家选东西(于吉蛊惑选猜牌等)。现状:技能类自带 `virtual QDialog *getDialog() const`,各扩展包技能 override 它**直接 `new` 出对话框**。对话框类用 QtWidgets,所以编译技能代码就拉入 QtWidgets。

调研事实:

- 66 处 `getDialog()` 实现:3 处核心基类(`skill.cpp`、`lua-wrapper.cpp` ×2)+ 63 处 package/scenario 技能。
- distinct 对话框类只有 **12 个**:3 个通用参数化对话框(`GuhuoDialog` 用 36 次、`TiansuanDialog` 12 次、`JuguanDialog` 5 次)覆盖 53 处;其余 9 个一次性对话框 + 异类 `HuashenDialog`。
- 绝大多数 override 是 trivial 的一句 `return XxxDialog::getInstance(name, flags...)`。
- 关键耦合:`src/core/lua-wrapper.cpp`(引擎核心)`#include` package 对话框头并 `new` 对话框。
- Lua 技能已用 `guhuo_type` / `juguan_type` / `tiansuan_type` 三个字符串字段描述对话框需求——本质已是"描述符"模式。

### 3.2 机制:引擎技能携带无 GUI 依赖的描述符

`Skill::getDialog()` 虚函数删除。引擎技能改为携带一个纯数据描述符,UI 层据此造对话框。

`src/core/skill.h`(直接写在 skill.h 内,不单开头文件):

```cpp
struct SkillDialogInfo {       // 纯数据,无任何 Qt GUI 依赖
    QString type;   // "" = 无对话框;"guhuo"/"juguan"/"tiansuan";或自定义 key(如 "weidi")
    QString param;  // guhuo: flag 字符串;juguan/tiansuan: 逗号分隔列表;custom: 通常空
};
```

`Skill` 基类:

- 删 `class QDialog;` 前向声明、删 `virtual QDialog *getDialog() const;`
- 删 `skill.cpp:280` 的基类实现
- 加 `protected: SkillDialogInfo m_dialogInfo;`
- 加 `public: const SkillDialogInfo &dialogInfo() const;`
- 加 `protected: void setDialogInfo(const QString &type, const QString &param = QString());`

### 3.3 guhuo flag 字符串编码

`GuhuoDialog::getInstance` 取 6 个 bool。沿用 Lua 现有约定,用 flag 字符串编码到 `param`:

| 字符 | 含义 | 默认(字符缺席时) |
|---|---|---|
| `l` | left(显示红牌区) | 见下 |
| `r` | right(显示黑牌区) | 见下 |
| `!`(前缀) | `play_only = false` | `play_only = true` |
| `s` | `slash_combined` | false |
| `d` | `delayed_tricks` | false |
| `u` | `update`(强制刷新缓存) | false |

注意 left/right:`getInstance` 的 C++ 默认值是 `left=true, right=true`。迁移时一处一处按实参翻译成 flag 字符串(完整对照表见 §3.7)。

### 3.4 package / scenario 技能迁移(63 处)

每处 `getDialog()` override 删掉,改在技能构造函数里一句 `setDialogInfo(...)`。例:

```cpp
// 之前(yjcm2012.cpp Qice):
QDialog *getDialog() const override { return GuhuoDialog::getInstance("qice", true, true, true); }

// 之后(构造函数内):
setDialogInfo("guhuo", "lr");
```

- 通用对话框:`type` = `"guhuo"`/`"juguan"`/`"tiansuan"`,`param` = flag 字符串 / 卡牌列表 / 选项列表。
- 一次性对话框:`type` = 自定义 key(`"weidi"`/`"pingjian"`/`"youlong"`/`"shefu"`/`"caozhao"`/`"taoluan"`/`"huomo"`/`"mobilejianying"`/`"huashen"`),`param` 通常空。
- registry 用 `skill->objectName()` 作 `getInstance` 的缓存 key;迁移对照表须标注任何 key ≠ objectName 的例外。
- `src/scenario/challengedeveloper-scenario.cpp` 的 2 处 getDialog 同样转描述符。

### 3.5 Lua 侧改造(关键解耦点)

`src/core/lua-wrapper.{h,cpp}`:

- `LuaTriggerSkill` / `LuaViewAsSkill` 的 `getDialog()` override 删除。
- 三个 setter `setGuhuoDialog` / `setJuguanDialog` / `setTiansuanDialog` 改为只填 `m_dialogInfo`:
  - `setGuhuoDialog(t)` → `setDialogInfo("guhuo", t)`
  - `setJuguanDialog(t)` → `setDialogInfo("juguan", t)`
  - `setTiansuanDialog(t)` → `setDialogInfo("tiansuan", t)`
- 删 `guhuo_type` / `juguan_type` / `tiansuan_type` 三个冗余字段(信息已进 `m_dialogInfo`)。
- 结果:`lua-wrapper.cpp` 不再 `#include` 任何对话框头 → 不再拉 QtWidgets。
- **SWIG 接口签名与 Lua 脚本 API 保持不变**:`swig/*.i` 暴露的 setter 名与参数不变,`lua/` 下脚本一行不改。仅 C++ 实现体改写。

### 3.6 UI 侧:registry + 对话框迁移

新子目录 `src/dialog/skill/`,放:

- `skilldialogregistry.{h,cpp}` —— `static QDialog *SkillDialogRegistry::dialogFor(const Skill *skill)`。按 `skill->dialogInfo().type` 分发到对应 `getInstance`;`type` 为空返回 `nullptr`。
- **11 个对话框类**从各 package 的 `.h`/`.cpp` 迁入(类声明 + 实现一并搬,如 `GuhuoDialog` 约 250 行实现现在 `wind.cpp` 里);第 12 个 `HuashenDialog` 例外,见表后说明:

| 对话框类 | 原属 package | 基类 | registry type key |
|---|---|---|---|
| GuhuoDialog | wind | QDialog | `guhuo` |
| TiansuanDialog | mobile | QDialog | `tiansuan` |
| JuguanDialog | ol | QDialog | `juguan` |
| MobileJianyingDialog | mobile-strengthen | GuhuoDialog | `mobilejianying` |
| YoulongDialog | ol | GuhuoDialog | `youlong` |
| ShefuDialog | ol | GuhuoDialog | `shefu` |
| CaozhaoDialog | olwenwu | GuhuoDialog | `caozhao` |
| TaoluanDialog | yczh2016 | GuhuoDialog | `taoluan` |
| HuomoDialog | yjcm2015 | GuhuoDialog | `huomo` |
| WeidiDialog | sp | QDialog | `weidi` |
| PingjianDialog | tenyear | QDialog | `pingjian` |

- `HuashenDialog`(异类,继承 `GeneralOverview` 而非 `QDialog`)留在 `src/dialog/` 紧邻 `GeneralOverview`,只改注册方式(registry type key `huashen`),不强行归一。

迁移后这些对话框类只被 UI 层引用;它们引用 `Card`/`Skill` 等引擎类是 UI→引擎方向,允许。

### 3.7 迁移对照表

C1 的正确性靠一张**完整的 63 处迁移对照表**(旧 `getDialog` 调用 → 新 `setDialogInfo` 实参),逐条可审。该表是机械枚举,在 writing-plans 阶段生成并随 plan 落档;调研已得到约 80% 的原始数据(见交接文档与 getDialog 调研)。

### 3.8 消费侧

`src/ui/roomscene.cpp` 约 5 处 `skill->getDialog()` / `button->getSkill()->getDialog()` → 改为 `SkillDialogRegistry::dialogFor(skill)`。`roomscene.cpp` 已是 GUI 层,改动只是换调用点。

---

## 4. C2:clientstruct.h 拆头

`src/client/clientstruct.h` 同时定义纯数据 `ServerInfoStruct`(被 `engine.cpp`/`general.cpp`/`room.cpp` 等以 `extern ServerInfoStruct ServerInfo` 使用)与 GUI 类 `ServerInfoWidget : public QWidget`。include 该头即被迫拖入 QtWidgets。

拆分:

- `src/client/serverinfostruct.h` —— 纯数据 `struct ServerInfoStruct` + `extern ServerInfoStruct ServerInfo;`
- `src/client/serverinfowidget.h` —— `ServerInfoWidget` GUI 类
- core/server 侧的 include 改指 `serverinfostruct.h`;用到 widget 的 GUI 代码改指 `serverinfowidget.h`
- 全局变量 `ServerInfo` 的**定义**(非声明)所在 `.cpp` 必须在 `engine.pri` 里,引擎才能链到它。该 `.cpp` 的确认与归置在 plan 阶段处理。

---

## 5. C3:server.h 对话框抽出

`src/server/server.h` 内有 4 个 QDialog 子类与 `Server` 逻辑混在一头:`Select3v3GeneralDialog`、`BanlistDialog`、`ServerDialog`、`BossModeCustomAssignDialog`。

- 4 个对话框类从 `server.h` 抽到 `src/dialog/`(它们是服务器配置 UI)。
- `server.h` 只留 `Server` 类。
- `server.cpp` 中 `new` 这些对话框的代码(配置 UI 的按钮槽,如交接文档所记 L1173/L1181)属 GUI 交互,迁到 GUI 侧文件。`server.cpp` 的具体切分(哪些函数移出)在 plan 阶段按代码实际依赖确定。

---

## 6. A 类:QMessageBox → 日志

9 处 `QMessageBox::warning` / `QMessageBox::critical`,全部是报错/提示弹窗,机械替换为 `qWarning()` / `qCritical()`:

- 引擎/服务端侧 6 处:`engine.cpp` 2、`general.cpp` 1、`settings.cpp` 1、`util.cpp` 1(`critical`)、`room.cpp` 1。
- `client.cpp` 3 处:`client.cpp` 留在 `engine.pri`(见 §8),其 QMessageBox 一并在此清理。

无设计争议。

---

## 7. B 类:QApplication → QGuiApplication / 重定位

- `settings.cpp` 2 处 —— `QApplication::font(...)` 取全局字体 → `QGuiApplication::font()`。
- `server.cpp` 1 处 —— `QApplication::primaryScreen()`(Android 屏幕检测)→ `QGuiApplication::primaryScreen()`。
- `client.cpp` 的 `Client::alertFocus()` —— `QApplication::alert(QApplication::focusWidget())`(轮到自己时闪任务栏)是 QtWidgets 专属,无 QtGui 等价物。`client.cpp` 要留在 `engine.pri`,故把"闪任务栏"行为**移到 GUI 层**:删掉 `Client::alertFocus` 槽及其 `connect`,改由 `roomscene.cpp`(GUI)连接 `Self` 的 `phase_changed` 信号执行 alert。功能不变,无 `#ifdef`。

---

## 7.5 D 类:无头逻辑 bug(headless-readiness,2026-05-15 执行中发现)

A / B / C 三类都是**编译期**耦合——目标是引擎不链 QtWidgets。但 Plan A Task 1 实测发现:即使 QtWidgets 耦合全部解开,引擎跑纯 AI 无头对局**仍会崩**,因为部分**运行时逻辑**假设"有人类玩家"或"有 GUI"存在。

已确认实例:

- `Room::canPause(player)`(`room.cpp:2021`)对传入的 `player` 调 `isOwner()`;`Room::tryPause()`(`room.cpp:2033`)在全机器人对局里拿不到房主玩家,传入 `nullptr` → 空指针崩溃。栈:`Room::run` → `chooseGenerals` → `askForGeneral` → `tryPause` → `canPause(0)` → `Player::isOwner` 解引用 `this=0`。

这类 bug 的特点:

- 不是 `#include` / 链接问题,grep 不到,**只能跑起来才暴露**。
- 数量未知。引擎从未被当作纯无头全机器人对局跑过,可能还有更多(cross-thread、依赖 GUI 单例等;`CLAUDE.local.md` 已记录一个 Debug 下选将阶段 cross-thread `sendEvent` 隐患,可能在 D 类修复过程中浮现)。

处理方式:不是一次性枚举,而是**迭代发现**——反复跑 `-selftest`,抓一个崩溃修一个,直到能无头跑完一局。每个修复以"不改变主 exe 既有行为"为约束(如 `canPause` 加 `nullptr` 守卫,语义上"无房主则不可暂停",对正常有人类玩家的对局无影响)。

D 类是**新增范围**。理由:本项目的真实目的是让 trainer 能无头自对战;一个"能编译但一跑就崩"的引擎对 trainer 毫无价值。验收必须以"`-selftest` 能跑完"为准(§10.2、§11)。

---

## 8. client 层处理(clientplayer / aux-skills / client / record-analysis)

调研结论(plan 阶段已逐一核实):

- **`clientplayer.h/.cpp`**:只 include `player.h`/`json.h`,不拉 QtWidgets。全局 `Self`(`ClientPlayer*`)被 `aux-skills` 的 `ResponseSkill` 使用,`ResponseSkill` 又被 `server/ai.cpp` 使用——属引擎需要的非 UI 会话状态层。**留在 `engine.pri`,不动。**
- **`aux-skills.h/.cpp`**:只 include `skill.h`,不拉 QtWidgets。`ResponseSkill` 被 `server/ai.cpp` 用。**留在 `engine.pri`,不动。**
- **`client.h/.cpp`**:`client.h` 只 include `standard.h`/`room-state.h`,不拉 widget。`client.cpp` 的 widget 耦合只有两条且都易切:
  1. `#include "choosegeneraldialog.h"` 是**死 include**(全文不用)→ 删。
  2. 经 `clientstruct.h` 间接拉 `ServerInfoWidget` → C2 拆头后改指 `serverinfostruct.h` 自动消失。
  另有 3 处 QMessageBox(§6 处理)、1 处 `alertFocus` 的 alert(§7 处理)。以上落地后 `client.cpp` widget-free,**留在 `engine.pri`**。
- **`engine.cpp` 的 `qobject_cast<Client*>`**(`currentRoomState`/`getCardOwner`/`getCardPlace`/`getCard` 4 处):因 `client.cpp` 仍参与编译链接而照常工作。**engine.cpp 不动,不需要抽 `RoomStateProvider` 接口。**
- **`record-analysis.{h,cpp}`**:用 `ClientInstance->getRecords()`(1 处,服务复盘分析)。`client.h` widget-free 后 `record-analysis` 随之 widget-free,**留在 `engine.pri`,不动**。
- **`boss-mode-scenario.cpp`、`zombie-scenario.cpp`**:对 `client.h` 是死 include → 删(整洁)。
- `src/core` 对 `clientplayer.h` 的死 include(`skill.cpp` 等):纯整洁性,对解耦无影响,本项目**不强制处理**。

> **修订说明**:本节早期版本(及交接文档)假设"`src/client/` 4 文件移出 `engine.pri`"。plan 阶段核实发现 `clientplayer`/`aux-skills`/`client`/`record-analysis` 经上述轻量处理后均 widget-free,全部留在 `engine.pri` 即可;唯一移出引擎侧的是 C2 从 `clientstruct.h` 拆出的 GUI 半边 `serverinfowidget`。原独立的"§9 文件归属"章节因此并入本节。

---

## 9. (已并入 §8)

原"`src/client/` 文件归属"章节结论已并入 §8:除 C2 拆出的 `serverinfowidget` 归 GUI 侧外,`src/client/` 其余文件全部留在 `engine.pri`。

---

## 10. 测试与验证策略

分三层。

### 10.1 第 1 层:编译门(覆盖 A / B / C2 / C3)

- 主 `QSanguosha.exe`(含 widgets)完整编译 + 链接通过。
- `trainer/trainer.pro`(`QT = core gui network sql`,无 widgets)完整编译 + 链接通过。
- `grep -rn "QtWidgets" src/{core,server,scenario,package}` 无结果。
- `grep -rn "QSAN_TRAINER_BUILD" src/{core,server,scenario,package}` 无结果(`pch.h` 的构建系统门控除外——那是机制,不算引擎源码污染)。

结构性改动,无 widgets 能编过基本即正确。

### 10.2 第 2 层:无头冒烟测试(覆盖引擎逻辑回归)

主 exe 新增 CLI 模式 `QSanguosha.exe -selftest [N]`:

- `QCoreApplication` 下创建全 AI `Room`(`new Room(nullptr, "08p")` + `addRobotCommand(nullptr, -1)` 填满机器人;AI 玩家 `socket=nullptr`,消息静默丢弃)。
- `room->start()` 跑标准身份局(mode `08p`)到 `game_over` 信号。
- 连跑 N 局(默认 20),带单局超时(防死锁),全部正常结束 → 退出码 0;崩溃 / 超时 → 非 0。
- 输出无缓冲(`setvbuf`),崩溃时也能看到进度。

**实测修订(2026-05-15)**:harness(`src/selftest.{h,cpp}` + `-selftest` CLI)已建好,但实测推翻原设计的两个前提:

1. **原以为"引擎已能无头跑,Task 1 只是接入口、可作改动前的回归基线"——不成立。** `-selftest` 一跑就连环崩:`Config.init()` 字体子系统(无 GUI 时崩,已让 `-selftest` 跳过字体块)、`Room` 构造里的 `QMessageBox`(A 类)、`canPause` 空指针(D 类)……"冒烟测试能跑完"本身要等 **A + B + D 全部做完**才成立。它不是"改动前的基线",而是 A/B/D 完成后的**验收里程碑**;之后才作为 C2/C3/C1 的回归基线。
2. **仓库自带的 `lua/ai/` 依赖一个未入库的 helper 文件,缺它则 SmartAI 加载失败。** `smart-ai.lua` 顶层(第 2553 行)调用全局函数 `patterns`;`patterns` 连同 `dummyCard`/`RandomList` 等约 53 个 AI 工具函数,定义在 `addFunction.lua` 中。该文件不在仓库(`extensions/` 被 gitignore),上游 `wdlwx/QSanguosha-v2` 同样不带——是上游遗留缺陷(搬入了消费方 AI 脚本、漏带依赖库)。缺它时 `-selftest` 报 `lua/ai/smart-ai.lua:2553: attempt to call global 'patterns' (a nil value)`,LuaAI 加载失败、对局退化为 C++ 后备 `TrustAI`。**2026-05-15 已实测**:把 `addFunction.lua` 放进 `extensions/` 后,仓库自带 `lua/ai/` 正常加载,`patterns` 错误消失。**修法**:将 `addFunction.lua` 纳入 git(`.gitignore` 放行该单文件);此事独立于本解耦,单列任务跟踪。

运行约定:exe 与运行时 DLL 放 worktree 内的 `.test-deploy/`(已 gitignore);**运行时 cwd 指向含完整运行资源的目录**(`lua/`、`lang/`、`sanguosha.qm` 等 + `extensions/addFunction.lua`)——worktree 根目录放入 `addFunction.lua` 后即满足。

落点说明:

- 放主 exe 而非 trainer——验证"主 exe 行为零变化",且不被解耦阻塞。
- 复用价值:这个 Room bootstrap 是 trainer sub-plan 5 `IdentityModeAdapter::setupRoom` 的雏形,非一次性代码。标准身份局也正对应 trainer v1 的唯一模式。
- **盲区**:AI 玩家不触发 `getDialog`(对话框是给真人选的),故冒烟测试**测不到 C1**;C1 由 §10.3 registry 自检覆盖。

### 10.3 第 3 层:C1 专项(覆盖 getDialog 迁移)

因冒烟测试够不到对话框,C1 单独补,均挂在 `-selftest` 内、不另起 testlib 工程:

- **registry 自检**:`-selftest` 增一步,遍历所有带非空 `dialogInfo()` 的技能,逐个调 `SkillDialogRegistry::dialogFor()`,断言返回非空且对话框类型与描述符 `type` 匹配。把 63 处迁移逐处过一遍,抓 null / 崩溃 / 类型错。
- **手动 GUI 抽查**:每个对话框类挑一个代表技能,主 exe 实际玩一局确认对话框弹出、能选牌(蛊惑 / 天算 / 拒关各一 + weidi / pingjian / huashen + 一两个 GuhuoDialog 子类)。"点了真能用"自动化代价过高,以手动抽查兜底。

---

## 11. 验收标准

全部满足方为完成:

1. 主 `QSanguosha.exe` 编译 + 链接通过,且 §10.2 冒烟测试连跑 N 局退出码 0。
2. `trainer/trainer.pro`(无 widgets)编译 + 链接通过,跑出 `Engine(true)` 武将数。
3. `grep -rn "QtWidgets" src/{core,server,scenario,package}` 无结果。
4. 引擎源码(core/server/scenario/package)中无 `#ifdef QSAN_TRAINER_BUILD`。
5. §10.3 registry 自检全过;手动 GUI 抽查对话框全部正常。
6. 主 exe 行为零变化:GUI / `-server` / `-manual` 路径手测正常。

---

## 12. 风险与对策

| 风险 | 对策 |
|---|---|
| 63 处 getDialog 迁移翻译出错(flag 字符串编码错) | §3.7 完整对照表逐条可审 + §10.3 registry 自检逐处覆盖 |
| 对话框类从 package 迁出后,package `.cpp` 仍残留对其引用 | 迁移时全仓 grep 每个对话框类名,确认只剩 UI 层引用 |
| `clientstruct` / `server.h` 拆头后 include 链遗漏 | 编译门(§10.1)直接暴露 |
| D 类无头逻辑 bug 数量未知,可能拖长工期 | 迭代发现:每轮 `-selftest` 抓一个崩溃修一个;超时机制兜底死锁;每个修复以"主 exe 行为零变化"为约束 |
| 仓库自带 `lua/ai/` 缺 helper 文件 `addFunction.lua`,SmartAI 无法加载 | 把 `addFunction.lua` 纳入 git(`.gitignore` 放行单文件);单列任务跟踪,独立于本解耦 |
| `HuashenDialog` 异类(非 QDialog)破坏 registry 返回类型 | 保持其现状返回路径不动,registry 仅多一个 type 分支,不强行归一 |

---

## 13. 实施顺序建议(2026-05-15 据实测修订)

每步可独立验证。**修订要点**:原"步骤 1 冒烟测试作改动前基线"不成立——冒烟测试要等 A/B/D 做完才跑得起来。

1. **冒烟测试 harness**:`-selftest` CLI + `src/selftest.{h,cpp}` + worktree 内 `.test-deploy/` 测试部署目录。先把壳建好(**已完成**),但此时它**跑不通**,这是预期的。
2. **A 类 + B 类**:QMessageBox→日志(9 处,含 `client.cpp` 3 处)、QApplication→QGuiApplication、`alertFocus` 重定位到 `roomscene`。`-selftest` 要跑到对局阶段,A 类(尤其 `util.cpp` / `room.cpp` 的 QMessageBox)是前置。
3. **D 类:无头逻辑 bug**(新增):迭代跑 `-selftest`,逐个修无头崩溃(`canPause` 空指针起步),直到能无头跑完一局标准身份局。**此步完成后 `-selftest` 才成为真正的回归基线。**
4. **C2 + client 层 widget-free 化**:`clientstruct.h`/`.cpp` 拆头;删 `client.cpp` 死 include `choosegeneraldialog.h` + `boss-mode-scenario.cpp`/`zombie-scenario.cpp` 死 include `client.h`。
5. **C3**:`server.h` 对话框抽出。
6. **C1**:descriptor 机制 + Lua 侧改造 + 对话框迁移 `src/dialog/skill/` + registry + roomscene 消费侧;**给 `-selftest` 补上 §10.3 registry 自检**。最大一块,生成 §3.7 对照表。
7. **收尾验证**:trainer.pro 无 widgets 构建,回到 trainer P1 plan 的 Task 4-5。

每步是独立可 PR 的增量。步骤 4-7 每步完成后重跑步骤 3 已跑通的冒烟测试确认无回归。
