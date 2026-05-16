# QSanguosha-v2 武将版本去重:变体归位与默认白名单设计

**日期**:2026-05-15
**状态**:Draft / 待评审
**作者**:mutoe \<mutoe@foxmail.com\> (与 Claude Code 协作)
**实现里程碑**:v1(本文档范围)
**关联**:[本仓 CLAUDE.md](../../CLAUDE.md)

> 本文件曾是「怀旧版分包」设计,经多轮 brainstorming 后范围扩大并重写为当前版本。

---

## 0. 给后续会话的快速 onboarding

**问题**:同一三国杀角色在本仓有多个"版本"武将(原版 / 怀旧 `nos_` / OL `ol_` / 手杀 `mobile_` / 十周年 `tenyear_` / 新版 `new_` 等),散落注册在不同包里。默认配置几乎把所有包都打开,导致一局里同一角色冒出好几个(`YJCM` 包内就有 `masu`/`ol_masu`/`mobile_masu` 三个马谡;凌统有 4 个版本)。

**这要做的事**(用户选定的「乙·全部归位」方案):
1. **变体归位**:把混在 16 个基础包里的 56 个变体武将,按"前缀 × 扩展"迁到对应的强化包家族;现成包没有的就新建补齐。使基础包内每个角色只剩一个版本,且每个变体都待在它该在的家族包里(无冗余、无孤儿)。
2. **默认白名单**:代码只维护 16 项基础包白名单;默认禁用包 = 全部武将包 − 白名单(运行时算)。新装用户默认只开 16 个基础包。

**这不要做的事**:
- 不做运行时去重机制(brainstorming 的 C 方案,已否决)。
- 不做 `strengthen` 合并、不动 standard 的 `nos_` 武将(standard 默认用原版)。
- 不改武将技能 / 台词 / 立绘 / 数值,不动 AI 脚本。
- 不对老用户配置做迁移。
- 不引入自动化测试。

**用户的角色 / Claude 的角色**:用户主导方向、负责 C++/Qt 侧 review;实现由 Claude Code 完成。

---

## 1. 背景与动机

### 1.1 现状

本仓约 1500 个武将,大量角色有多版本变体,以 objectName 前缀区分。变体没有被干净隔离:

- 一部分已在专门的强化包家族:`Strengthen`、`MobileSt*`、`TenyearSt*`、`OLSt*`。
- 但还有 **77 个变体武将直接混在 16 个基础包内部**。

`Config.BanPackages`(`settings.cpp:89`)是"要关闭的包"名单,当前很短,故约 100 个武将包绝大多数默认开,两类重复都进入随机池:

1. **跨包重复**:`YJCM` 的 `lingtong` + `TenyearStYJ2011` 的 `tenyear_lingtong` 同时启用。
2. **包内重复**:`masu`/`ol_masu`/`mobile_masu` 同在 `YJCM` 包,关包也分不开。

### 1.2 关键事实(审计结论)

- 基础包嵌入变体共 **77 个**:`standard` 21 个 `nos_` + 其余 56 个。
- 每个嵌入变体都有"裸名"主版本在同一基础包(`ol_masu` ↔ `masu`,无例外)。基础包只保留裸名后,包内每个角色恰好一个版本。
- `nos_`/`ol_`/`tenyear_`/`new_` 是**并列的独立改版线**,各有独立技能实现(`Zishou`/`NewZishou`/`OLZishou`/`TenyearZishou`)。"界限突破"对应 `tenyear_`(十周年);`new_` 是另一条独立"新版"线。
- 引擎武将过滤按 `General::getPackage()` 匹配 `BanPackages`(`engine.cpp:830`、`:1411`)。隔离变体须落到"包"这级。
- 选包界面 `ServerDialog::createPackageTab()`(`server.cpp:157`)遍历真实 `Package` 对象生成勾选框;新建真 Package 自动出现。

### 1.3 目标

- 默认开局每个角色只有一个版本,无重复。
- 每个变体武将归入它所属的(前缀 × 扩展)家族包,作为可勾选整包保留。
- standard 势力默认用原版(`nos_caocao` 等)。

### 1.4 非目标

见 §0「这不要做的事」。

---

## 2. 范围

### 2.1 范围内

- 把 56 个嵌入变体迁出基础包,归入对应家族包(部分进现成包,部分进新建的补缺包)。
- 引入"基础包白名单",默认禁用包由白名单计算。
- 修 `breakthrough`/`strengthen` 翻译错位;给新包补翻译。

### 2.2 范围外

- 运行时去重机制、`strengthen` 合并、standard `nos_` 迁移、老用户配置迁移。
- `convert_pairs` / SP替换。
- 武将技能 / 台词 / 立绘 / 数值 / AI。
- 自动化测试工程。
- `sp`/`tw`/`bgm` 等**非基础包**自身内部的变体:这些包整体默认关(见 §3.3),不逐个拆。

---

## 3. 设计

### 3.1 变体归位

**16 个基础包**:`standard`、`wind`、`fire`、`thicket`、`mountain`、`Yin`、`Lei`、`YJCM`、`YJCM2012`、`YJCM2013`、`YJCM2014`、`YJCM2015`、`YCZH2016`、`YCZH2017`、`YJCM2022`、`YJCM2023`。

**77 个嵌入变体的处置**:`standard` 的 21 个 `nos_*` **原地保留**(standard 默认用原版);其余 **56 个**按"前缀 × 扩展"归位。

#### 3.1.1 迁入现成强化包的(17 个)

直接并入现成包,不新建:

| 变体 | 迁入(现成包) |
|---|---|
| `ol_shenguanyu` | `OLStWind` |
| `ol_caozhi` `ol_fazheng` `ol_masu` `ol_xusheng` `ol_xushu` `ol_yujin` | `OLStYJ2011` |
| `ol_bulianshi` `ol_guanxingzhangbao` `ol_liubiao` `ol_madai` `ol_wangyi` | `OLStYJ2012` |
| `ol_guohuai` | `OLStYJ2013` |
| `ol_wuyi` | `OLStYJ2014` |
| `mobile_masu` | `MobileStYJ2011` |
| `mobile_shensimayi` | `MobileStMountain` |
| `tenyear_zhangjiao` | `TenyearStWind` |

#### 3.1.2 迁入新建包的(39 个)

现成家族缺这些扩展的强化包,新建补齐。**新建 16 个包**:

| 新包 objectName | 武将 | 数 |
|---|---|---|
| `nostal_wind` | `nos_caoren/zhoutai/zhangjiao/yuji` | 4 |
| `nostal_yjcm` | `nos_fazheng/lingtong/xushu/zhangchunhua/zhonghui` | 5 |
| `nostal_yjcm2012` | `nos_guanxingzhangbao/handang/madai/wangyi` | 4 |
| `nostal_yjcm2013` | `nos_caochong/fuhuanghou/liru/zhuran` | 4 |
| `OLStYin` | `ol_sunliang` `ol_luzhi` | 2 |
| `OLStLei` | `ol_guanqiujian` `ol_shenzhangliao` | 2 |
| `OLStYJ2015` | `ol_liuchen` `ol_sunxiu` | 2 |
| `OLStYC2017` | `ol_xinxianying` | 1 |
| `MobileStLei` | `mobile_guanqiujian` | 1 |
| `MobileStYC2017` | `mobile_jikang` | 1 |
| `TenyearStFire` | `tenyear_pangde` | 1 |
| `TenyearStThicket` | `tenyear_xuhuang` | 1 |
| `NewYJCM2012` | `new_liubiao` | 1 |
| `NewYJCM2014` | `new_caozhen/chenqun/zhoucang/zhuhuan` | 4 |
| `NewYJCM2015` | `new_caorui/caoxiu/quancong/zhuzhi` | 4 |
| `NewShen` | `new_shencaocao` `new_shenzhaoyun` | 2 |

> 仓库本就存在仅含 1 个武将的强化包(如 `MobileStWind`),故 1-2 个武将的补缺包不算异类。
> `NewShen` 把 `林`/`山` 的两个"新神武将"合为一包(均为 god 势力),不强行按扩展拆成两个 1 将包。
> 合计 56 = 17(并入现成)+ 39(并入新建,新建 16 包)。

#### 3.1.3 迁移机制

武将的技能类(`TriggerSkill` 等)是各基础包 `.cpp` 文件内部的局部类,头文件只声明 `Package` 子类与卡牌类(`SkillCard`)。因此变体武将的 `new General` 注册块**不能**直接挪进另一文件的目标包构造体 —— 技能类在那里不可见、编译不过。采用「就地包函数」迁移,**技能类、卡牌类定义一律不动,`Package` 类不改**。

**A. 新包寄宿在「其武将技能类所在的基础包文件」**,构造函数直接 `new General(this, …)`,无需 helper。把变体武将的注册块从原 `XxxPackage` 构造体挪进同文件内的新包构造体即可:

| 新包 | 寄宿文件 |
|---|---|
| `nostal_wind` | `wind.cpp` |
| `nostal_yjcm` | `yjcm.cpp` |
| `nostal_yjcm2012`、`NewYJCM2012` | `yjcm2012.cpp` |
| `nostal_yjcm2013` | `yjcm2013.cpp` |
| `NewYJCM2014` | `yjcm2014.cpp` |
| `OLStYJ2015`、`NewYJCM2015` | `yjcm2015.cpp` |
| `OLStYin` | `yin.cpp` |
| `OLStLei`、`MobileStLei` | `lei.cpp` |
| `OLStYC2017`、`MobileStYC2017` | `yczh2017.cpp` |
| `TenyearStFire` | `fire.cpp` |
| `TenyearStThicket` | `thicket.cpp` |

**B. `NewShen`**:两个神将技能分处 `thicket.cpp`(`new_shencaocao`)与 `mountain.cpp`(`new_shenzhaoyun`)。`NewShen` 包寄宿 `mountain.cpp`(`new_shenzhaoyun` 在构造体内直接 `new`);`new_shencaocao` 用就地包函数 `RegisterNewShencaocao(Package *pkg)`(定义在 `thicket.cpp`、声明进 `thicket.h`),`NewShenPackage` 构造体 `#include "thicket.h"` 并调用之。

**C. 17 个并入现成强化包的变体**:现成强化包(`OLStYJ2011` 等)的构造体在 `ol-strengthen.cpp` / `mobile-strengthen.cpp` / `tenyear-strengthen.cpp`,与变体技能类不同文件。每个接收变体的现成强化包配一个迁移函数 `MigrateTo<包名>(Package *pkg)`,定义在变体技能类所在的基础包 `.cpp`、声明进该 `.h`;现成强化包构造体 `#include` 该 `.h` 并调用。每个目标包的来源恰好集中在单一基础包文件,故迁移函数共 8 个(`OLStWind`/`OLStYJ2011`/`OLStYJ2012`/`OLStYJ2013`/`OLStYJ2014`/`MobileStYJ2011`/`MobileStMountain`/`TenyearStWind`)。

**就地包函数写法**:把原注册块整体移入函数,`new General` 首参 `this`→`pkg`,包内成员调用改用 `Package` 的 public 方法 —— `related_skills.insertMulti(a,b)` → `pkg->insertRelatedSkills(a,b)`;`skills << x` → `pkg->addSkills(x)`;`addMetaObject<X>()` → `pkg->addMetaObject<X>()`。

**注释武将**:`ol_fazheng`、`ol_xushu`(`yjcm.cpp`)、`ol_guanxingzhangbao`(`yjcm2012.cpp`)当前被注释,迁移时连注释块一并搬到目标处、保持注释。

`config.lua` 的 `package_names`(`config.lua:51`)加入 16 个新注册名。新包全部寄宿现有 `.cpp`/`.h`,不新增文件,`.pro` 不改。

迁移后,16 个基础包内只剩裸名武将,每个角色恰好一个版本。

### 3.2 默认白名单

引擎只有"禁用包"黑名单(`BanPackages`),无白名单。但黑名单不必手写:

- 代码维护一份**基础包白名单** = §3.1 的 16 个基础包名。
- 默认 `BanPackages` = `引擎注册的全部武将包(GeneralPack 类型) − 白名单` + 一组固定的非武将默认禁用项(卡牌包 / 剧本包,沿用旧默认),在武将包注册完成后于 `engine.cpp` 计算。
- 维护者只改 16 项白名单;新增武将包因不在白名单内,自动默认关。

效果:新装用户默认只开 16 个基础包,每角色一个版本、无重复。强化族、神将、篇章、`BGM`、`SP` 等所有变体 / 扩展包默认关,选包界面可自行勾选。

> 卡牌包、模式 / 剧本包不在白名单计算范围,维持现状。白名单计算落点(`Engine` 初始化后)由实施计划定。

### 3.3 老用户

明确**不做迁移**。`settings.cpp:90` 仅在 `BanPackages` 为空时填默认值,老用户(配置非空)开关选择原样不变。变体武将迁包后,老用户新旧包默认均开,其武将池与升级前一致。仅新装用户走 §3.2 白名单默认。

### 3.4 翻译

- 修错位:`StandardGeneralPackage.lua:5` 的 `["breakthrough"]` 改为 `["strengthen"]`。
- `nostal_wind/yjcm/yjcm2012/yjcm2013` 译名 `NostalgiaPackage.lua` 已有,复用。
- 新增 12 个新包(`OLStYin`/`OLStLei`/`OLStYJ2015`/`OLStYC2017`/`MobileStLei`/`MobileStYC2017`/`TenyearStFire`/`TenyearStThicket`/`NewYJCM2012/2014/2015`/`NewShen`)的包名译名。

---

## 4. 受影响文件清单

| 文件 | 改动 |
|---|---|
| `src/package/wind.{h,cpp}` | 加 `NostalgiaWindPackage`(4 个 `nos_`);加迁移函数 `MigrateToOLStWind`(`ol_shenguanyu`)、`MigrateToTenyearStWind`(`tenyear_zhangjiao`) |
| `src/package/yjcm.{h,cpp}` | 加 `NostalgiaYJCMPackage`(5 个 `nos_`);加 `MigrateToOLStYJ2011`(6 个 `ol_`)、`MigrateToMobileStYJ2011`(`mobile_masu`) |
| `src/package/yjcm2012.{h,cpp}` | 加 `NostalgiaYJCM2012Package`(4 个 `nos_`)、`NewYJCM2012Package`(`new_liubiao`);加 `MigrateToOLStYJ2012`(5 个 `ol_`) |
| `src/package/yjcm2013.{h,cpp}` | 加 `NostalgiaYJCM2013Package`(4 个 `nos_`);加 `MigrateToOLStYJ2013`(`ol_guohuai`) |
| `src/package/yjcm2014.{h,cpp}` | 加 `NewYJCM2014Package`(4 个 `new_`);加 `MigrateToOLStYJ2014`(`ol_wuyi`) |
| `src/package/yjcm2015.{h,cpp}` | 加 `OLStYJ2015Package`(`ol_liuchen`/`ol_sunxiu`)、`NewYJCM2015Package`(4 个 `new_`) |
| `src/package/fire.{h,cpp}` | 加 `TenyearStFirePackage`(`tenyear_pangde`) |
| `src/package/thicket.{h,cpp}` | 加 `TenyearStThicketPackage`(`tenyear_xuhuang`);加 `RegisterNewShencaocao`(供 `NewShen` 用) |
| `src/package/mountain.{h,cpp}` | 加 `NewShenPackage`(`new_shenzhaoyun` + 调 `RegisterNewShencaocao`);加 `MigrateToMobileStMountain`(`mobile_shensimayi`) |
| `src/package/yin.{h,cpp}` | 加 `OLStYinPackage`(`ol_sunliang`/`ol_luzhi`) |
| `src/package/lei.{h,cpp}` | 加 `OLStLeiPackage`(`ol_guanqiujian`/`ol_shenzhangliao`)、`MobileStLeiPackage`(`mobile_guanqiujian`) |
| `src/package/yczh2017.{h,cpp}` | 加 `OLStYC2017Package`(`ol_xinxianying`)、`MobileStYC2017Package`(`mobile_jikang`) |
| `src/package/ol-strengthen.cpp` | `OLStWind/YJ2011/YJ2012/YJ2013/YJ2014` 构造体 `#include` 基础包头并调用对应 `MigrateTo*` |
| `src/package/mobile-strengthen.cpp` | `MobileStYJ2011/MobileStMountain` 构造体调用对应 `MigrateTo*` |
| `src/package/tenyear-strengthen.cpp` | `TenyearStWind` 构造体调用 `MigrateToTenyearStWind` |
| `lua/config.lua` | `package_names` 加 16 个新注册名 |
| `src/core/settings.{h,cpp}` | 加 `BanPackagesConfigured` 标志;移除写死的默认 `BanPackages` 填充 |
| `src/core/engine.cpp` | 包注册后,新用户的默认 `BanPackages` 由「全部 GeneralPack − 16 白名单 + 固定非武将禁用项」计算 |
| `lang/zh_CN/Package/*.lua` | `breakthrough` 键修正;12 个新包译名(加进各新包寄宿文件对应的 lang 文件) |

> 不动 `engine.cpp` 武将过滤逻辑、不动 `server.cpp` 选包界面、不新增文件、不新增运行时机制。

---

## 5. 验证方式

项目无自动化测试,靠构建 + 手动对局验证:

1. 构建通过(`build-and-deploy.ps1`)。
2. 默认开局(新配置):武将池只来自 16 个基础包,每角色仅一个版本 —— 抽查马谡(只剩 `masu`)、凌统(只剩 `lingtong`)、曹操(只剩 `nos_caocao`)。
3. 选包界面新增 16 个新包勾选框,均默认不勾;`界限突破` 等强化包显示中文名。
4. 勾 `OLStYJ2011`:对局中可出现 `ol_masu` 等(确认已并入)。
5. 勾 `怀旧·一将`:可出现 `nos_lingtong` 等。
6. 旧 `settings` 启动:开关选择原样不变,武将池与升级前一致。
7. 武将一览中迁移后的变体武将归在目标包名下。

---

## 6. 风险与开放问题

- **改动面大**:16 个新包、约 12 个基础包迁出、3 个强化包文件接 8 个迁移函数,跨约 20 个文件。每个武将的 `addSkill` / `addMetaObject` / `related_skills` / `skills` 须随注册块一并迁出且不遗漏。须逐包核对迁移前后武将数。
- **就地包函数**:技能类、卡牌类不动 —— 见 §3.1.3。变体武将源码物理上仍留在原基础包文件(逻辑归属由 `new General(pkg, …)` 的 parent 决定),组织上略不直观,但 diff 小、风险低。
- **白名单计算落点**:已定 —— `engine.cpp` 包注册循环(`engine.cpp:204`)之后计算,`Settings` 仅记 `BanPackagesConfigured` 标志。
- **`NewShen` 落点**:已定 —— 包寄宿 `mountain.cpp`,`new_shencaocao` 经 `RegisterNewShencaocao`(`thicket.cpp`)迁入,见 §3.1.3 B。
- **新包命名**:12 个新包的中文译名见 §3.4,具体用词待用户在实施计划评审时确认。
