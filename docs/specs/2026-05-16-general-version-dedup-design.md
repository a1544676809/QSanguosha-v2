# QSanguosha-v2 同名武将版本去重:固定优先级模式设计

**日期**:2026-05-16
**状态**:Draft / 待评审
**作者**:mutoe \<mutoe@foxmail.com\>(与 Claude Code 协作)
**实现里程碑**:v1(本文档范围)
**关联**:[变体归位与默认白名单设计](2026-05-15-nostalgia-package-split-design.md)、[选包页按版本线重做](2026-05-16-package-selection-page-redesign-design.md)

---

## 0. 给后续会话的快速 onboarding

**背景**:三国杀同一角色在本仓有多个「版本」武将,以 objectName 前缀区分(基础裸名 / 怀旧 `nos_` / OL `ol_` / 十周年 `tenyear_` / 手杀 `mobile_` / 新版 `new_`)。变体归位(见关联 spec)做完后,这些变体被拆进了各自的扩展包。用户若同时勾选基础包和某个变体包(例:`风` + `怀旧风`),同一角色的两个版本就都进了武将池。

**引擎现状**:开局发候选武将的 `Engine::getRandomGenerals()` 已经在去重 —— `sameNameWith()` 把 `张角` 和 `nos_张角` 认作同一角色,一局里同名版本不会同时进同一候选池,**随机留一个**。这套去重是上游/modded 原有代码,不是本仓新增。

**这要做的事**:给去重增加第二种模式,并提供一个开关在两种模式间切:
- **「随机出现」**(默认):维持引擎现状,留哪个版本随机。
- **「固定顺序替换」**:同一角色只保留**版本线优先级最高**的版本,可预测。
  例:勾了 `风` + `怀旧风`,开关开启 → 张角永远是怀旧版。

去重的纯逻辑(优先级判定 + 去重算法)抽到一个自包含小模块 `general-version.{h,cpp}`,**附 QtTest 单元测试** —— 这是本项目第一个自动化测试。

**这不要做的事**:
- 不做真正的「共存」(两个版本同时进池) —— 经讨论,用户要的两种模式下同一角色都只留一个。
- 不改 `sameNameWith()` 本身的模糊匹配算法。
- 不动自由选将 / 武将一览(玩家手动挑选的路径不该被去重干预)。
- 不动武将技能 / 台词 / 立绘 / 数值 / AI 脚本。
- 单元测试只覆盖抽出的纯逻辑;`getLimitedGeneralNames()` 与全引擎的集成仍靠手动对局验证。

**用户的角色 / Claude 的角色**:用户主导方向、负责 C++/Qt 侧 review;实现由 Claude Code 完成。

---

## 1. 背景与动机

### 1.1 现状

`Engine::getRandomGenerals()`(`engine.cpp:1498`)是开局发候选武将的入口,它调 `getLimitedGeneralNames()`(`engine.cpp:1403`)取「未被禁用的武将池」,再 `qShuffle` 随机抽取。抽取循环里用 `sameNameWith()`(`engine.cpp:1483`)对照已抽中的和 `ban_set`,跳过同名武将 —— 因此一局选将不会冒出两个同名新旧版本。

`sameNameWith()` 的判定:把名字按 `_` 拆出末段(`ol_masu` → `masu`),两个名字末段互为后缀即认作同一角色。这是模糊匹配,但它是引擎去重的事实标准。

### 1.2 问题

现有去重**留哪个版本完全随机**。用户的实际诉求是:勾选某个变体包(如 `怀旧风`)时,期望该变体的版本**确定性地**顶替基础包的同角色版本,使「勾了怀旧风 → 池子里张角就是怀旧版」可预测、可控。

现有机制满足不了这一点,且没有任何开关能切换行为。

### 1.3 目标

- 提供「固定顺序替换」模式:同一角色只保留版本线优先级最高的一个版本。
- 提供一个 UI 开关,在「随机出现」(现状)与「固定顺序替换」间切换。
- 默认维持现状(随机),不惊扰现有行为。
- 去重核心逻辑做成可独立测试的纯函数,并附单元测试。

### 1.4 非目标

见 §0「这不要做的事」。

---

## 2. 范围

### 2.1 范围内

- 新增配置项 `GeneralVersionDedup`。
- 选包页(`ServerDialog::createPackageTab()`)新增模式开关 checkbox。
- 新增纯逻辑模块 `src/core/general-version.{h,cpp}`:版本线优先级判定 + 去重算法。
- `getLimitedGeneralNames()` 出口接入「固定顺序替换」过滤。
- 新增测试基础设施 `tests/`,对 `general-version` 模块写 QtTest 单元测试。

### 2.2 范围外

- 自由选将、武将一览、客户端 `ChooseGeneralDialog` 等手动挑选路径。
- 国战(势力模式)的双将逻辑 —— 沿用其现有行为,本特性只作用于 `getRandomGenerals()` 这条公共随机池路径,国战若也走此路径则自然受益,不为其单独设计。
- `sameNameWith()` 算法本身、`sp_`/`heg_` 等非「新旧版本线」前缀的精细处理。
- 老用户配置迁移(新配置项缺省即默认值,见 §3.5)。
- 把 `tests/` 接入主构建或 CI —— 本里程碑只做可独立 `qmake` 构建运行的测试工程,不改 `QSanguosha.pro`、不搭 CI。

---

## 3. 设计

### 3.1 两种模式

| 模式 | `GeneralVersionDedup` | 行为 |
|---|---|---|
| 随机出现(默认) | `false` | 维持引擎现状:`getRandomGenerals()` 的 `sameNameWith` 随机去重,不改。 |
| 固定顺序替换 | `true` | `getLimitedGeneralNames()` 返回的武将池中,同一角色只保留版本线优先级最高的版本。 |

两种模式下同一角色都只在一局里出现一个版本;区别仅在「留哪个」是随机还是按固定优先级。

### 3.2 版本线优先级

按 objectName 前缀判定,优先级由高到低:

```
十周年 tenyear_  >  新版 new_  >  手杀 mobile_  >  OL ol_  >  怀旧 nos_  >  基础(裸名)
```

- 取 objectName 第一个 `_` 之前的段作前缀;命中上表则取对应等级,否则视为「基础(裸名)」级别(即不参与拔高,保持最低优先级)。
- 这样设计的副作用:`sp_`、`heg_`、`god_` 等非版本线前缀的武将被当作「基础」级。它们与裸名同级,若与裸名撞同一角色组,留谁取决于遍历顺序 —— 可接受,因为本特性针对的是「新旧版本」场景,这类前缀不在目标范围(见 §6)。

> 注:本优先级按**武将变体前缀**分级,与 [选包页 spec](2026-05-16-package-selection-page-redesign-design.md) 的 `PackageGroup`(按**扩展线**分类整包)是不同维度,二者不共用。`package.h` 中 `PackageGroup` 枚举原注释称「其顺序可供新旧武将去重作版本线优先级参考」,该说法不准确,实现时一并修正该注释。

### 3.3 纯逻辑模块 `general-version.{h,cpp}`

去重核心逻辑抽到一个**自包含、只依赖 `QString`/`QStringList`** 的新模块,不引入引擎依赖,以便独立编译与单元测试。位于 `src/core/general-version.{h,cpp}`,对外两个函数:

```cpp
// 武将版本线优先级:数字越大越优先。
// 十周年=5 > 新版=4 > 手杀=3 > OL=2 > 怀旧=1 > 基础(裸名)=0。
// 未命中的前缀(sp_/heg_/god_ 等)按基础级 0 处理。
int generalVersionPriority(const QString &objectName);

// 同名武将版本去重:同一角色只保留版本线优先级最高的一个。
// sameChar 注入「判定两个 objectName 是否同一角色」的谓词(实际由 Engine
// 传入 sameNameWith;测试可注入假谓词)。优先级相同时保留先遍历到的;
// 返回值保持输入中保留项的相对顺序。
QStringList dedupByVersion(
    const QStringList &names,
    const std::function<bool(const QString &, const QString &)> &sameChar);
```

`dedupByVersion` 算法:顺序遍历 `names`,对每个名字,在「已保留集合」里找是否有 `sameChar` 判定为同角色的项;有则比较 `generalVersionPriority`,新项更高则替换、否则丢弃;无则加入。

把「判定同角色」作为参数注入,使本模块**完全不依赖** `Engine` —— 这是它能独立测试的关键。

### 3.4 「固定顺序替换」过滤接入

落点:`Engine::getLimitedGeneralNames()` 出口(`engine.cpp:1403`,该函数已构建好武将池,`getRandomGenerals()` 调用它)。

`GeneralVersionDedup` 为 `true` 时,在 `return` 前调:

```cpp
general_names = dedupByVersion(general_names,
    [this](const QString &a, const QString &b) { return sameNameWith(a, b); });
```

`getRandomGenerals()` 的抽取循环不动 —— 此时池子里每个角色本就只剩一个版本,其内部的 `sameNameWith` 去重对结果无害(冗余但不出错)。

`GeneralVersionDedup` 为 `false` 时,`getLimitedGeneralNames()` 行为完全不变。

### 3.5 配置项

- `src/core/settings.h` 加 `bool GeneralVersionDedup;` 成员;`settings.cpp` 初始化时从 `value("GeneralVersionDedup", false)` 读入,缺省 `false`。
- 老用户配置无此键 → 取默认 `false` → 行为与升级前一致,无需迁移。

### 3.6 开关 UI

- `ServerDialog::createPackageTab()`(`server.cpp:210` 一带)在 `加入神将` 同一行(`HLay(disable_lua_checkbox, add_god_general)`)追加一个 checkbox。
- 标签:**「同名武将只保留高版本」**。勾选 = 固定顺序替换;不勾 = 随机出现。默认不勾。
- tooltip 说明两种模式,例:「勾选后,同一角色的多个版本只保留版本最高的一个(十周年>新版>手杀>OL>怀旧>基础);不勾则随机保留一个。」
- `ServerDialog::config()` 中读 checkbox 写入 `Config.GeneralVersionDedup` 与 `Config.setValue("GeneralVersionDedup", …)`。`config()` 末尾已有 `Config.sync()`(选包页 spec 引入),退出不丢。

### 3.7 单元测试

本项目此前自身代码零自动化测试(`src/breakpad/` 下的 `*_unittest.cc` 是第三方 Breakpad 库自带,不参与本项目构建)。本里程碑建立首个测试工程,只覆盖 §3.3 的纯逻辑。

- 新建 `tests/` 目录:
  - `tests/tests.pro` —— 独立 `qmake` 工程,`QT += core testlib`、`QT -= gui`、`CONFIG += console c++11`、`CONFIG -= app_bundle`。`SOURCES` 只含 `tst_general_version.cpp` 与 `../src/core/general-version.cpp`,`INCLUDEPATH += ../src/core`。**不**链接引擎其余部分。
  - `tests/tst_general_version.cpp` —— QtTest 测试类,经 `QTEST_MAIN` 生成可执行体。
- QtTest 是 Qt 自带模块,不引入新第三方依赖。
- 测试用例:
  - `generalVersionPriority`:6 条版本线前缀各返回预期等级;未知前缀(`sp_xxx`)、裸名均返回 0;空串安全。
  - `dedupByVersion`:用合成名字 + 一个「按 `_` 末段相等判定同角色」的假谓词验证 ——
    - 单角色多版本 → 只剩优先级最高的(`{zhangjiao, nos_zhangjiao, tenyear_zhangjiao}` → `{tenyear_zhangjiao}`)。
    - 多角色互不干扰、非同名武将原样保留、保留项相对顺序不变。
    - 优先级相同(同前缀)→ 保留先遍历到的。
    - 空列表 → 空列表。
- 运行方式(独立于主程序构建):`qmake tests/tests.pro` → `make` → 运行生成的 `tst_general_version`,QtTest 退出码 0 即全过。

---

## 4. 受影响文件清单

| 文件 | 改动 |
|---|---|
| `src/core/general-version.h`(新增) | 声明 `generalVersionPriority`、`dedupByVersion` |
| `src/core/general-version.cpp`(新增) | 实现上述两函数,只依赖 `QString`/`QStringList`/`<functional>` |
| `src/core/settings.{h,cpp}` | 加 `GeneralVersionDedup` 成员与读入逻辑 |
| `src/core/engine.cpp` | `getLimitedGeneralNames()` 出口接入 `dedupByVersion`(`#include "general-version.h"`) |
| `src/server/server.{h,cpp}` | `createPackageTab()` 加 checkbox 成员;`config()` 读写配置 |
| `src/package/package.h` | 修正 `PackageGroup` 枚举关于「新旧武将去重」的注释(见 §3.2) |
| `QSanguosha.pro` | `SOURCES`/`HEADERS` 登记 `general-version.{cpp,h}` |
| `tests/tests.pro`(新增) | 独立测试工程 |
| `tests/tst_general_version.cpp`(新增) | `general-version` 模块的 QtTest 单元测试 |

> `general-version.{cpp,h}` 是新源文件,须登记进 `QSanguosha.pro`(改 `.pro` 后需 `qmake`)。其余不动 `sameNameWith()`、不动 `getRandomGenerals()` 抽取循环、不动选包页其余结构;`tests/tests.pro` 独立,不并入主构建。

## 5. 验证方式

### 5.1 单元测试(自动)

构建并运行 `tests/tests.pro`,§3.7 全部用例通过(QtTest 退出码 0)。

### 5.2 构建与手动对局(集成)

项目无引擎级自动化测试,集成靠构建 + 手动对局:

1. 主程序构建通过(`build-and-deploy.ps1`)。
2. 选包页 `加入神将` 旁出现「同名武将只保留高版本」checkbox,默认不勾。
3. 勾选 `风` + `怀旧风`:
   - 开关**关**:多局观察,张角版本在基础版/怀旧版间随机。
   - 开关**开**:多局观察,张角恒为怀旧版。
4. 再加勾十周年强化风(含十周年张角):开关**开**时张角恒为十周年版(十周年 > 怀旧)。
5. 开关状态退出游戏后重启保持(`Config.sync()` 已保证)。
6. 老配置(无 `GeneralVersionDedup` 键)启动:开关默认不勾,选将行为与升级前一致。

## 6. 风险与开放问题

- **`sameNameWith()` 的模糊匹配**:复用引擎现成判定。它用「末段互为后缀」,可能误判(把不同角色当同一人)或漏判。本特性不修它 —— 修了会同时改变「随机出现」模式的现状行为,超出范围。`dedupByVersion` 把该判定作为参数注入,日后若换更精确的判定,只换注入的谓词即可。
- **非版本线前缀**:`sp_`/`heg_`/`god_` 等被当「基础」级(§3.2)。本特性目标是新旧版本去重,这类前缀不在范围;若它们与裸名撞组,留谁取决于遍历顺序,可接受。
- **优先级顺序**:`十周年 > 新版 > 手杀 > OL > 怀旧 > 基础` 已由用户拍板。后续若要调整,只改 `generalVersionPriority` 中的等级表即可。
- **国战双将**:本特性只挂在 `getRandomGenerals()` 这条公共随机池路径上,不为国战单独设计;其双将选将若不走此路径则不受影响(见 §2.2)。
- **测试工程不入主构建**:`tests/tests.pro` 需手动 `qmake` 运行。本里程碑不接 CI、不改主 `.pro` 的构建模板;后续若测试增多可考虑改 `subdirs` 模板统一管理。
