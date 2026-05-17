# QSanguosha-v2 选包页按版本线重做 设计

**日期**:2026-05-16
**状态**:Draft / 待评审
**作者**:mutoe \<mutoe@foxmail.com\> (与 Claude Code 协作)
**实现里程碑**:v1(本文档范围)
**关联**:[本仓 CLAUDE.md](../../CLAUDE.md)、[武将版本去重设计](2026-05-15-nostalgia-package-split-design.md)

---

## 0. 给后续会话的快速 onboarding

**问题**:服务器设置对话框里的「扩展包」页,现在把约 120 个武将包**平铺成一个 5 列大网格**,按注册顺序排,没有任何分组。包一多就成了一坨,玩家根本找不到想开的包。

**这要做的事**:把选包页改成**按「版本线」分区、可折叠**的界面 —— 线下版 / OL / 十周年 / 手杀 / TW / 国战 / 特殊玩法 / SP·其他 / 通用卡牌 / 其他·未分类,共 10 个分区(「特殊玩法」为模式专属包,不在选包页显示,见 §6.3)。每个包归进唯一一个分区;分区用可折叠的标题块呈现。

**这不要做的事**:
- 不做新旧武将去重 / 共存按钮(那是后续的功能B,独立 spec)。
- 不改武将 / 卡牌 / 技能 / 数值 / AI。
- 不加搜索框、不持久化折叠状态(YAGNI,见 §8)。
- 不改包的禁用 / 启用语义(`BanPackages`),只改它们怎么**显示分组**。

**与功能B的关系**:本功能引入的「分区归类表」(§3)是共享地基,后续「新旧武将去重」会复用同一张表来定版本线优先级。本 spec 只做分区展示。

**用户的角色 / Claude 的角色**:用户主导方向、负责 C++/Qt 侧 review 与分区归类表的领域校对;实现由 Claude Code 完成。

**更新(2026-05-17)**:实现后经评估,「特殊玩法」分区收的包(1v1/3v3/斗地主/虎牢关/Boss/剧情模式等)全部是「模式专属包」—— 是否启用完全由游戏模式决定,选包页勾选无效。故决定该分区整体不在选包页显示:`createPackageTab()` 跳过 `Scenario` 类以及归在「特殊玩法」分区的包。`PackageGroup::SpecialPlay` 枚举与归类表项保留(作「模式专属」标记),只是不渲染为分区。下文 §2 / §3.1 / §4.3 / §6.3 / §9 已按此订正。

---

## 1. 背景

选包页代码在 `src/server/server.cpp` 的 `ServerDialog::createPackageTab()`(约 127–243 行):

- 遍历 `Sanguosha->findChildren<const Package *>()` 拿到所有 Package 对象。
- `package->inherits("Scenario")` 的包**直接跳过**不显示。
- 按 `package->getType()` 分流:
  - `GeneralPack` → 武将框(box1),5 列网格,按遍历顺序平铺。
  - `CardPack` → 卡牌框(box2),6 列网格。
  - 其他(`SpecialPack`)→ `delete checkbox`,不显示。
- 武将框 / 卡牌框各有一组「全选 / 全不选 / 反选」按钮。
- 勾选状态来源:`!Config.BanPackages.contains(objectName) && !package->isForbid()`。

**关键事实**:`Engine::addPackage` 只能从 `PackageAdder` 注册表(编译进 exe 的 C++ 包)取包。modded 资源只换 lua/lang/skins,**无法新增 C++ Package 对象**。所以选包页列出的每个包,必然是本仓 136 个源码包之一,**全部可在编译期归类**。

---

## 2. 目标与范围

**目标**:把那一坨平铺网格,改成按版本线分区、可折叠的界面,让玩家按「版本线」快速定位包。

**范围内**:
- 新增「分区归类表」:包名 → 分区。
- 重做 `createPackageTab()` 的布局:9 个可折叠分区块(「特殊玩法」分区不渲染)。
- 每个分区一组「全选 / 反选」。
- 「特殊玩法」分区收的模式专属包整体不在选包页显示:`createPackageTab()` 跳过 Scenario 类与该分区的包(见 §6.3)。

**范围外**:去重 / 共存(功能B)、搜索、折叠状态持久化、包的禁用语义改动、武将/卡牌内容改动。

---

## 3. 分区模型

### 3.1 十个分区

按固定顺序排列(此顺序同时也是后续功能B的版本线优先级基础):

| # | 分区 | 收什么 |
|---|---|---|
| 1 | 线下版 | 标准、神话再临(风火林山阴雷神)、一将成名各年、YCZH、怀旧、新版重置 |
| 2 | OL(网络版) | OL强化系列、OLQifu/OLSp/OLMou/OLCcxh/OLDemon、文武将 Li/Bei/Guo/Jie/Yue |
| 3 | 十周年 | 十周年强化系列、TenyearXd/Xh/Mou/Wei/Hc |
| 4 | 手杀(移动版) | mobile 系列、手杀强化系列、MobileZhi/Xin/Ren/Yong/Yan、MobileMou 系列 |
| 5 | TW版 | TaiwanSP、TaiwanYJCM |
| 6 | 国战 | Hegemony、HFormation、HMomentum、HegemonySP |
| 7 | 特殊玩法 | 模式专属包:1v1/3v3 专属、斗地主、倚天剑、虎牢关、Boss、剑阁防守、欢乐2v2 等。**此分区不在选包页显示**,见 §6.3 |
| 8 | SP·其他 | SP、Miscellaneous、Wisdom、Yinhu、Maotu、Assassins、BGM 等 |
| 9 | 通用卡牌 | 与版本线无关的通用卡牌包:标准卡、军争篇、SP 卡、应变、专属卡等 |
| 10 | 其他·未分类 | 归类表里没列到的包(安全网) |

**说明**:

- 分区由包的「分区标签」决定,**与引擎的 `Package::Type`(GeneralPack/CardPack)解耦**。Type 字段保留(引擎算武将池 / 牌堆仍要用),只是不再决定包显示在哪个分区。因此「特殊玩法」分区里武将包和卡牌包混排是正常的。
- 「特殊玩法」收的是**模式专属包**(BossMode、HulaoPass、1v1/3v3 配套、斗地主等)。这些包是否启用由游戏模式决定,选包页勾选无效,故该分区整体不在选包页显示(详见 §6.3)。
- 「怀旧」「新版重置」归入「线下版」:怀旧本就是线下早期版本;新版对应线下实体的重置 / 再版(标准版 2013/2014界/2015/2019新版,神话再临 2018 再版)。
- 「十周年」自成一区:三国杀十周年是独立的数字客户端版本线(2019,WeGame),其「强化」武将是该客户端重做的数值。

### 3.2 分区归类表

新增一张**集中归类表**:`包 objectName → 分区`。

- 放在一处,136 个包的归类集中维护,改 / 查方便,不必去动 40 个武将包源文件。
- 表里没有的包 → 落「其他·未分类」分区。
- 功能B 会复用此表(读版本线 + §3.1 的分区顺序作优先级)。

完整首版归类见 **附录 A**。附录 A 中标 ⚠ 的条目是命名无法确定版本线、需用户领域校对的包。

### 3.3 兜底

- 没归类的包 → 「其他·未分类」分区显示出来(不丢失,不静默)。
- 任何分区若实际包数为 0 → 整个分区块不渲染(例如某部署禁掉了全部 TW 包)。

---

## 4. 架构

三个单元,各自边界清晰:

```
┌─────────────────────┐   查询    ┌──────────────────────┐
│  分区归类表          │ <───────  │  createPackageTab()  │
│  packageGroupOf(名)  │           │  重做后的布局逻辑     │
└─────────────────────┘           └──────────┬───────────┘
                                              │ 每个分区一个
                                              ▼
                                  ┌──────────────────────┐
                                  │  CollapsibleSection   │
                                  │  可折叠分区块控件      │
                                  └──────────────────────┘
```

### 4.1 单元一:分区归类表

- **是什么**:一个枚举 `PackageGroup`(10 个值,顺序同 §3.1)+ 一个函数 `PackageGroup packageGroupOf(const QString &packageObjectName)`。
- **怎么用**:传包的 objectName,返回它属于哪个分区;表里没有则返回 `PackageGroup::Ungrouped`。
- **依赖**:无。纯静态数据 + 查表。
- **放哪**:`src/package/package.h` / `src/package/package.cpp`(Package 类就在这里;`package.cpp` 现仅 9 行)。归类数据用一张静态 `QHash<QString, PackageGroup>`,键为包的 `objectName()`。
- 另提供 `QString packageGroupName(PackageGroup)`,返回分区中文名(硬编码中文常量,见 §6.4)。

### 4.2 单元二:可折叠分区块控件 `CollapsibleSection`

- **是什么**:一个 `QWidget` 子类。构成:可点击的标题栏(▼/▶ 箭头 + 分区名 + 「全选」「反选」按钮)+ 一个内容区(承载该分区的 checkbox 网格)。
- **怎么用**:`new CollapsibleSection(分区名)`,往它的内容区 `addPackageCheckbox(checkbox)`;点标题栏切换展开 / 折叠。
- **依赖**:仅 Qt 控件。不依赖归类表,也不依赖 server 逻辑 —— 是个纯 UI 积木。
- **放哪**:`src/ui/` 下新增 `collapsible-section.h` / `.cpp`。
- 「全选 / 反选」只作用于本分区内的 checkbox。
- v1 默认所有分区**展开**;折叠是玩家临时收纳的工具,状态不持久化(§8)。

### 4.3 单元三:重做后的 `createPackageTab()`

- **是什么**:选包页构建逻辑。
- **新流程**:
  1. 建 9 个 `CollapsibleSection`(按 §3.1 顺序,不含「特殊玩法」),先不加入布局。
  2. 遍历所有 Package:**跳过 Scenario 类、及 `packageGroupOf()` 落「特殊玩法」的包**(模式专属包,见 §6.3)。其余每个包建 checkbox(沿用现有的 objectName / 文本 / 勾选态 / tooltip 逻辑),用 `packageGroupOf()` 查分区,把 checkbox 投进对应的 `CollapsibleSection`。
  3. 把**非空**的分区块按顺序加进一个竖向布局,放进单个 `QScrollArea`。
  4. 「加入神将」复选框位置不变。
- **删除**:原 box1/box2 双框结构、原两组全局「全选 / 反选」按钮(改为每分区一组)。
- **保留**:checkbox 的 `objectName` = 包 objectName;勾选态存取仍走 `Config.BanPackages`(见 §5)。

---

## 5. 数据流:勾选状态的存与取

不变,继续复用现有机制:

- **取**:checkbox 初始勾选 = `!Config.BanPackages.contains(objectName) && !package->isForbid()`;`isForbid()` 的包 checkbox 禁用。
- **存**:对话框确认时遍历 `extension_group->buttons()`,未勾选的包名写入 `BanPackages`。**此逻辑无需改动** —— 只要每个 checkbox 仍 `extension_group->addButton(checkbox)`,存盘照旧工作。原 `m_generalPackages` / `m_cardPackages` 两个列表只服务于旧的「按类型全选」,重做后直接删除(每个分区的全选改由 `CollapsibleSection` 自己管)。

> 即:分区只改「显示分组」,不改「哪些包被禁用」的语义。同一份 `BanPackages`,老配置照样兼容。

---

## 6. 关键实现点

### 6.1 `CollapsibleSection` 折叠实现

Qt 的 `QGroupBox` 不自带折叠,`QToolBox` 是手风琴(同时只能开一个)不符合需求(§3.1 要多区同时展开)。故自实现:

- 标题栏用一个 `QToolButton`,`setCheckable(true)`,箭头随勾选态在 ▼ / ▶ 间切换。
- 内容区是一个 `QWidget`,`toggled` 信号连到内容区的 `setVisible()`。
- 「全选 / 反选」按钮放标题栏右侧。

### 6.2 网格列数

各分区内部仍用网格排 checkbox。沿用现有武将网格的 5 列。分区内包数少时自然只占一两行。

### 6.3 特殊玩法分区不在选包页显示

「特殊玩法」分区收的包全部是**模式专属包**:剧情模式(官渡 / 樊城 / 虎牢关 / Boss 等)、1v1 / 3v3 / 斗地主 / 欢乐2v2 的武将与卡牌包。这些包是否启用**完全由游戏模式决定**,选包页勾选对它们无效(模式与 `BanPackages` 是两套独立机制)。故 `createPackageTab()` 遍历建包列表时跳过它们:

```cpp
if (package->inherits("Scenario")
        || packageGroupOf(package->objectName()) == PackageGroup::SpecialPlay)
    continue;
```

- `inherits("Scenario")` 整类拦下全部 Scenario 子类(C++ 剧情、迷你剧情、Lua 剧情),不依赖名单。
- `packageGroupOf() == SpecialPlay` 拦下非 Scenario 的模式专属包(1v1/3v3/斗地主/虎牢关/Boss/剑阁防卫/神来也/倚天)。

被跳过的包不进 `extension_group`,存盘时也就不会被写入 `BanPackages` —— 恒定保持启用,与选包页重做之前的行为一致。`PackageGroup::SpecialPlay` 枚举与归类表项保留(仅作「模式专属」标记);`groupOrder` 不含它,该分区不渲染。

### 6.4 分区名的翻译

10 个分区名是新字符串。可直接用中文常量(本仓选包页已有「加入神将」等硬编码中文),无需进 `sanguosha.ts`。v1 采用硬编码中文常量,集中定义在 `package.cpp`。

---

## 7. 边界情况

| 情况 | 处理 |
|---|---|
| 包不在归类表里 | 落「其他·未分类」分区 |
| 某分区一个包都没有 | 整个分区块不渲染 |
| `isForbid()` 的包 | checkbox 禁用,逻辑同现状 |
| `isTotallyHidden` 的武将 | tooltip 里照现有逻辑跳过,不影响包归类 |
| modded 部署多出的包 | 不可能多出 C++ Package(§1);真有未归类包则进「其他·未分类」 |
| `Test` 包 | 归「其他·未分类」(见附录 A) |

---

## 8. YAGNI:明确不做

- **不做搜索框**:10 个分区 + 折叠已足够定位。
- **不持久化折叠状态**:v1 每次打开默认全展开;玩家本次会话内可折叠收纳。持久化要新增 config 键,留作后续可选。
- **不做拖拽 / 自定义分区**。
- **不做分区级的「记住上次选择」**。

---

## 9. 测试

无自动化测试框架,靠手动验证:

1. **归类完备**:启动服务器对话框,确认每个包都出现在**且仅出现在**一个分区;「其他·未分类」分区里没有本该归类的包。
2. **折叠**:点各分区标题,展开 / 折叠正常,箭头方向正确;多个分区可同时展开。
3. **分区级全选 / 反选**:只影响本分区,不波及其他分区。
4. **勾选态存取**:勾掉若干包 → 确定 → 重开对话框,勾选态与 `BanPackages` 一致;用旧 `config.ini` 启动,勾选态正确还原。
5. **开局不受影响**:任意勾选组合下能正常开局。
6. **特殊玩法分区不显示**:选包页中没有「特殊玩法」分区;剧情模式、1v1/3v3/斗地主等模式专属包均不出现在选包页;虎牢关 / Boss / 斗地主等模式仍能正常进入。
7. **空分区**:禁掉某分区全部包的部署下,该分区块不显示。

---

## 10. 实现文件清单

| 文件 | 动作 |
|---|---|
| `src/package/package.h` | 加 `PackageGroup` 枚举、`packageGroupOf()` / `packageGroupName()` 声明 |
| `src/package/package.cpp` | 加归类表(`QHash`)、两个函数实现 |
| `src/ui/collapsible-section.h` / `.cpp` | 新增可折叠分区块控件 |
| `src/server/server.cpp` | 重做 `createPackageTab()`;改 `m_generalPackages`/`m_cardPackages` 为 `m_allPackageCheckboxes` |
| `src/server/server.h` | 同步成员变量声明改动 |
| `QSanguosha.pro` | 注册新增的 `collapsible-section.*` |

---

## 附录 A:包 → 分区 首版归类表

下表按 `ADD_PACKAGE` 注册名列出全部 136 个包。**标 ⚠ 者命名无法确定,请用户领域校对。**

### 线下版
Standard、Strengthen、Wind、Fire、Thicket、Mountain、Yin、Lei、God ⚠(在 ol.cpp 内注册,但为神话再临·神武将)、
YJCM、YJCM2012、YJCM2013、YJCM2014、YJCM2015、YJCM2022、YJCM2023、YCZH2016、YCZH2017、
NostalgiaWind、NostalgiaYJCM、NostalgiaYJCM2012、NostalgiaYJCM2013、
NewShen、NewYJCM2012、NewYJCM2014、NewYJCM2015

### OL(网络版)
OLStStandard、OLStWind、OLStThicket、OLStFire、OLStMountain、OLStYin、OLStLei、
OLStYJ2011、OLStYJ2012、OLStYJ2013、OLStYJ2014、OLStYJ2015、OLStYC2016、OLStYC2017、
OLQifu、OLSp、OLCcxh、OLDemon、OLMou、Li、Bei、Guo、Jie、Yue

### 十周年
TenyearStStandard、TenyearStWind、TenyearStFire、TenyearStThicket、
TenyearStYJ2011、TenyearStYJ2012、TenyearStYJ2013、TenyearStYJ2014、TenyearStYJ2015、
TenyearXd、TenyearXh、TenyearMou、TenyearWei、TenyearHc

### 手杀(移动版)
mobile、mobileStar、mobileSp、mobileXh、mobileBsQi、mobileBsZheng、mobileBsShi、mobileBsJie、
MobileStStandard、MobileStWind、MobileStThicket、MobileStFire、MobileStMountain、MobileStLei、
MobileStYJ2011、MobileStYJ2012、MobileStYJ2013、MobileStYJ2014、MobileStYJ2015、MobileStYC2017、
MobileZhi、MobileXin、MobileRen、MobileYong、MobileYan、
MobileMouZhi、MobileMouShi、MobileMouYu、MobileMouNeng、MobileMouTong

### TW版
TaiwanSP、TaiwanYJCM

### 国战
Hegemony、HFormation、HMomentum、HegemonySP

### 特殊玩法
Special1v1、Special1v1Ext、Special3v3、Special3v3Ext、New1v1Card、New3v3Card、New3v3_2013Card、
Doudizhu、Yitian、YitianCard、Happy2v2、JianGeDefense、HulaoPass、BossMode、Godlailailai ⚠

### SP·其他
SP、Miscellaneous、Assassins、Wisdom ⚠、Yinhu ⚠、Maotu ⚠、BGM ⚠、BGMDIY ⚠、Dream ⚠、Ling ⚠

### 通用卡牌
StandardCard、StandardExCard、Maneuvering、LimitationBroken、SPCard、Yingbian、
ExclusiveCards、Disaster、JoyEquip、Joy ⚠

### 其他·未分类
Test

---

**待用户校对的 ⚠ 项**:God、Godlailailai、Wisdom、Yinhu、Maotu、BGM、BGMDIY、Dream、Ling、Joy —— 共 10 个,命名看不出确切版本线,请确认归属。
