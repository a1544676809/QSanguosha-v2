# 武将版本去重:变体归位与默认白名单 实施计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 把混在 16 个基础武将包内部的 56 个变体武将迁出、归入对应的(前缀 × 扩展)家族包,并让新装用户默认只开 16 个基础包 —— 使默认开局每个三国杀角色只有一个版本。

**Architecture:** 用「就地包函数」迁移(spec §3.1.3):变体武将的注册块不跨文件搬动,在原 `.cpp` 包成函数,目标包构造函数调用;技能类、卡牌类一律不动。默认禁用由 `engine.cpp` 在包注册后按「全部 GeneralPack − 16 白名单」计算,`Settings` 只记一个 `BanPackagesConfigured` 标志区分新老用户。

**Tech Stack:** C++/Qt 5.x,qmake,`build-and-deploy.ps1` 构建脚本;Lua(`config.lua` 包清单、`lang/zh_CN/Package/*.lua` 译名)。

**关联 spec:** `docs/specs/2026-05-15-nostalgia-package-split-design.md`

**分支:** 本计划的代码改动应在独立 feature 分支上进行,不直接进 `doom`(见项目 memory `feedback_branch_hygiene`)。执行前先 `git checkout -b feature/package-version-dedup`(或在隔离 worktree 中执行)。

---

## 0. 通用约定(每个任务都适用)

### 0.1 名词

- **基础包(16 个)**:objectName 为 `standard wind fire thicket mountain Yin Lei YJCM YJCM2012 YJCM2013 YJCM2014 YJCM2015 YCZH2016 YCZH2017 YJCM2022 YJCM2023`。
- **注册名 vs objectName**:`config.lua` 的 `package_names` 用 **`ADD_PACKAGE` 宏名**(= `PackageAdder` 注册键),如 `"Wind"`;`Package` 构造函数参数是 **objectName**,如 `"wind"`。两者可不同(`getPackage()`、`BanPackages`、`translate()` 都用 objectName)。

### 0.2 新包类的样板

每个新包在对应基础包的 `.h` 里加类声明(放在已有 `XxxPackage` 类声明之后):

```cpp
class NostalgiaWindPackage : public Package
{
    Q_OBJECT

public:
    NostalgiaWindPackage();
};
```

在对应基础包的 `.cpp` 里加构造函数 + `ADD_PACKAGE`,**放在该文件已有 `ADD_PACKAGE(Xxx)` 那一行之后**(此处所有技能类、卡牌类已定义在上方,可见):

```cpp
NostalgiaWindPackage::NostalgiaWindPackage()
    : Package("nostal_wind")
{
    // 迁入的武将注册块
}
ADD_PACKAGE(NostalgiaWind)
```

`ADD_PACKAGE(NostalgiaWind)` 要求类名为 `NostalgiaWindPackage`、注册键为 `NostalgiaWind`;objectName 由 `Package("nostal_wind")` 决定。

### 0.3 武将注册块的「同文件移动」(新包寄宿在基础包文件时)

新包与其武将的技能类同文件,武将块从 `XxxPackage` 构造体**剪切**进新包构造体即可,**代码原样不改**(`this`、`related_skills`、`addMetaObject`、`skills` 都是 `Package` 继承成员,在两个构造体里都有效)。

定位武将块用锚点 `new General(this, "<objectName>", …)`,不要靠绝对行号 —— 每完成一次剪切,后续行号都会偏移。一个武将块 = 从它的 `new General(...)` 行起,到下一个武将的 `new General(...)` 行之前,期间所有属于它的 `addSkill` / `addMetaObject<XxxCard>()` / `related_skills.insertMulti(...)` / `skills << ...` 行。

### 0.4 武将注册块的「就地包函数」(迁入别文件的现成强化包,或 NewShen 跨文件)

武将块留在原文件,包进一个自由函数。函数定义放原 `.cpp` 已有 `ADD_PACKAGE` 之后(技能类已在上方定义);函数声明加进原 `.h`(`#endif` 之前)。把 `new General` 首参 `this` 换成函数参数 `pkg`,并按下表把 `Package` 继承成员的裸用法改成 `pkg->` 的 public 方法:

| 原写法(构造体内) | 函数内改成 |
|---|---|
| `new General(this, …)` | `new General(pkg, …)` |
| `related_skills.insertMulti(a, b)` | `pkg->insertRelatedSkills(a, b)` |
| `skills << new XxxSkill` | `pkg->addSkills(new XxxSkill)` |
| `addMetaObject<XxxCard>()` | `pkg->addMetaObject<XxxCard>()` |
| `general->addSkill(...)` | 不变(`General` 方法) |

**完整范例**(`mobile_shensimayi`,Task 13 用)。原 `mountain.cpp` 构造体内:

```cpp
General *mobile_shensimayi = new General(this, "mobile_shensimayi", "god", 4);
mobile_shensimayi->addSkill(new MobileRenjie);
mobile_shensimayi->addSkill(new MobileLianpo);
mobile_shensimayi->addSkill(new MobileBaiyin);
skills << new MobileJilve;
```

包成函数后:

```cpp
void MigrateToMobileStMountain(Package *pkg)
{
    General *mobile_shensimayi = new General(pkg, "mobile_shensimayi", "god", 4);
    mobile_shensimayi->addSkill(new MobileRenjie);
    mobile_shensimayi->addSkill(new MobileLianpo);
    mobile_shensimayi->addSkill(new MobileBaiyin);
    pkg->addSkills(new MobileJilve);
}
```

### 0.5 addMetaObject 必须跟着武将走

`addMetaObject<XxxCard>()` 把卡牌元对象注册到**所在包**。迁移武将时,它名下的 `addMetaObject` 必须一并迁到目标包,否则该包单独开启时其技能用到的 SkillCard 无法实例化。

- 行内紧跟武将的 `addMetaObject`(在该武将块行号范围内)—— 随块一起迁。
- 构造体尾部**集中**的 `addMetaObject<…>()` 段 —— 逐条核对:`XxxCard` 属于哪个被迁武将的技能 `Xxx`,就迁到那个武将的目标包;不属于任何被迁武将的留在原包。判断不准的留在原包(基础包默认常开,留着无害),由 Task 15 逐包单开验证兜底。

### 0.6 注释武将

`ol_fazheng`、`ol_xushu`(`yjcm.cpp`)、`ol_guanxingzhangbao`(`yjcm2012.cpp`)当前整块被注释。迁移时连注释块一起搬到目标 `MigrateTo*` 函数体内,**保持注释状态**(不取消注释)。

### 0.7 每个任务的收尾

- 构建:`.\build-and-deploy.ps1`(改了 `.h` 会触发相关 `.cpp` 重编;`config.lua` / `lang` 是运行时资源,脚本会部署)。**必须编译通过**才算完成。
- 提交:每个任务一个 commit,message 用中文,标题讲影响。
- 运行期完整验证集中在 Task 15;各任务只保证「编译通过 + 改动符合本任务描述」。

---

## Task 1:默认白名单机制

**Files:**
- Modify: `src/core/settings.h`(`BanPackages` 声明附近,约 line 32)
- Modify: `src/core/settings.cpp:89-101`
- Modify: `src/core/engine.cpp`(包注册循环之后,约 line 204)

- [ ] **Step 1:settings.h 加标志位**

在 `src/core/settings.h` 的 `QStringList BanPackages;` 之后加一行:

```cpp
    QStringList BanPackages;
    bool BanPackagesConfigured;
```

- [ ] **Step 2:settings.cpp 移除写死的默认 BanPackages**

`src/core/settings.cpp` 当前 89-101 行为:

```cpp
    BanPackages = value("BanPackages").toStringList();
    if (BanPackages.isEmpty()) {
        BanPackages << "ling" << "nostalgia"
            << "nostal_standard" << "nostal_general" << "nostal_wind"
            << "nostal_yjcm" << "nostal_yjcm2012" << "nostal_yjcm2013"
            << "Special3v3" << "Special1v1"
            << "BossMode" << "test" << "GreenHand" << "dragon"
            << "sp_cards" << "GreenHandCard"
            << "New3v3Card" << "New3v3_2013Card" << "New1v1Card"
            << "yitian" << "wisdom" << "BGM" << "BGMDIY"
            << "hegemony" << "h_formation" << "h_momentum";
		setValue("BanPackages", BanPackages);
    }
```

整段替换为:

```cpp
    BanPackages = value("BanPackages").toStringList();
    BanPackagesConfigured = contains("BanPackages");
```

`contains` 是 `QSettings::contains`;只有真正写过 `BanPackages` 键的(老用户)才为 `true`。

- [ ] **Step 3:engine.cpp 在包注册后计算新用户默认禁用包**

`src/core/engine.cpp` 当前 203-204 行是包加载循环:

```cpp
    foreach (QString name, GetConfigFromLuaState(lua, "package_names").toStringList())
        addPackage(name);
```

在这两行**之后**插入:

```cpp
    if (!Config.BanPackagesConfigured) {
        QStringList base_packages;
        base_packages << "standard" << "wind" << "fire" << "thicket" << "mountain"
                      << "Yin" << "Lei" << "YJCM" << "YJCM2012" << "YJCM2013"
                      << "YJCM2014" << "YJCM2015" << "YCZH2016" << "YCZH2017"
                      << "YJCM2022" << "YJCM2023";
        QStringList default_bans;
        default_bans << "nostalgia" << "Special3v3" << "Special1v1" << "BossMode"
                     << "GreenHand" << "sp_cards" << "GreenHandCard"
                     << "New3v3Card" << "New3v3_2013Card" << "New1v1Card";
        foreach (const Package *pkg, getPackages()) {
            if (pkg->getType() != Package::GeneralPack)
                continue;
            const QString pname = pkg->objectName();
            if (base_packages.contains(pname))
                continue;
            if (!default_bans.contains(pname))
                default_bans << pname;
        }
        Config.BanPackages = default_bans;
        Config.setValue("BanPackages", default_bans);
    }
```

说明:`getPackages()` 返回所有已注册包(`engine.cpp:610`);只对 `GeneralPack` 类型、不在 16 白名单内的包加入默认禁用;`default_bans` 预置的 10 项是旧默认里的非武将包(卡牌包 / 剧本包),沿用以维持现状(spec §3.2)。仅 `!BanPackagesConfigured` 的新用户走此计算,算完 `setValue` 持久化;老用户配置不动(spec §3.3)。

- [ ] **Step 4:构建**

`.\build-and-deploy.ps1`,确认编译通过。

- [ ] **Step 5:提交**

```bash
git add src/core/settings.h src/core/settings.cpp src/core/engine.cpp
git commit -m "feat: 新装用户默认只开 16 个基础武将包

引擎在包注册后,按「全部 GeneralPack 武将包 − 16 基础包白名单 + 固定
非武将禁用项」算出默认 BanPackages。Settings 改为只记 BanPackagesConfigured
标志区分新老用户,移除写死的默认禁用清单;老用户已有配置不受影响。"
```

---

## 迁移任务通用结构(Task 2–13)

每个迁移任务都按下列步骤(具体武将清单见各任务):

1. 在基础包 `.h` 加新包类声明(§0.2)+ 需要的 `MigrateTo* / Register*` 函数声明(§0.4)。
2. 在基础包 `.cpp` 的 `ADD_PACKAGE(Xxx)` 之后加新包构造函数 + 其 `ADD_PACKAGE`,和 / 或 `MigrateTo*` 函数定义(空体)。
3. 按武将清单逐个把注册块从基础包构造体迁出:同文件新包用「剪切」(§0.3),迁入函数用「包函数」(§0.4);注意 `addMetaObject`(§0.5)、注释武将(§0.6)。
4. (若有现成强化包接收)在 `ol/mobile/tenyear-strengthen.cpp` 对应构造体里 `#include` 基础包头、在构造体闭合 `}` 前加 `MigrateTo*(this);`。
5. 在 `lua/config.lua` 的 `package_names` 加新包注册名。
6. 构建 + 提交。

---

## Task 2:wind.cpp —— NostalgiaWind + OLStWind/TenyearStWind 接收

**Files:** `src/package/wind.h` `src/package/wind.cpp` `src/package/ol-strengthen.cpp` `src/package/tenyear-strengthen.cpp` `lua/config.lua`

**迁移清单**(行号为改动前参考,定位用锚点):

| 武将 | 锚点 | 参考行 | 去向 |
|---|---|---|---|
| nos_caoren | `new General(this, "nos_caoren"` | 2242–2243 | `NostalgiaWindPackage` 构造体 |
| nos_zhoutai | `new General(this, "nos_zhoutai"` | 2263–2268 | `NostalgiaWindPackage` 构造体 |
| nos_zhangjiao | `new General(this, "nos_zhangjiao$"` | 2276–2279 | `NostalgiaWindPackage` 构造体 |
| nos_yuji | `new General(this, "nos_yuji"` | 2291–2294(含 `addMetaObject<NosGuhuoCard>()`) | `NostalgiaWindPackage` 构造体 |
| tenyear_zhangjiao | `new General(this, "tenyear_zhangjiao$"` | 2286–2289 | `MigrateToTenyearStWind` |
| ol_shenguanyu | `new General(this, "ol_shenguanyu"` | 2306–2312(含 related_skills) | `MigrateToOLStWind` |

- [ ] **Step 1:wind.h 加声明**

在 `wind.h` 的 `WindPackage` 类声明之后加:

```cpp
class NostalgiaWindPackage : public Package
{
    Q_OBJECT

public:
    NostalgiaWindPackage();
};
```

在 `#endif` 之前加两个迁移函数声明:

```cpp
void MigrateToOLStWind(Package *pkg);
void MigrateToTenyearStWind(Package *pkg);
```

- [ ] **Step 2:wind.cpp 加新包构造体 + 迁移函数骨架**

在 `wind.cpp` 的 `ADD_PACKAGE(Wind)`(约 line 2328)之后加:

```cpp
NostalgiaWindPackage::NostalgiaWindPackage()
    : Package("nostal_wind")
{
}
ADD_PACKAGE(NostalgiaWind)

void MigrateToOLStWind(Package *pkg)
{
}

void MigrateToTenyearStWind(Package *pkg)
{
}
```

- [ ] **Step 3:迁出武将块**

按上表:`nos_caoren / nos_zhoutai / nos_zhangjiao / nos_yuji` 四块从 `WindPackage` 构造体剪切进 `NostalgiaWindPackage` 构造体(§0.3,原样)。`tenyear_zhangjiao` 块包进 `MigrateToTenyearStWind`、`ol_shenguanyu` 块包进 `MigrateToOLStWind`(§0.4,`this`→`pkg`、`related_skills.insertMulti`→`pkg->insertRelatedSkills`)。`nos_yuji` 的 `addMetaObject<NosGuhuoCard>()` 随 `nos_yuji` 迁入 `NostalgiaWindPackage`。

迁完检查 `WindPackage` 构造体尾部集中的 `addMetaObject` 段,确认没有遗留属于这 6 个武将的项。

- [ ] **Step 4:强化包接收**

`ol-strengthen.cpp` 已 `#include "wind.h"`。在 `OLStWindPackage::OLStWindPackage()` 构造体闭合 `}` 前(即 `ADD_PACKAGE(OLStWind)` 约 line 6083 之上)加:

```cpp
	MigrateToOLStWind(this);
```

`tenyear-strengthen.cpp`:确认顶部 include 段是否有 `#include "wind.h"`,没有则加上。在 `TenyearStWindPackage::TenyearStWindPackage()` 构造体闭合 `}` 前(`ADD_PACKAGE(TenyearStWind)` 约 line 7590 之上)加:

```cpp
	MigrateToTenyearStWind(this);
```

- [ ] **Step 5:config.lua 注册**

`lua/config.lua` 的 `package_names`,在 `"Strengthen",`(line 84)之后加一行:

```lua
		"NostalgiaWind",
```

- [ ] **Step 6:构建 + 提交**

`.\build-and-deploy.ps1`;提交:

```bash
git add src/package/wind.h src/package/wind.cpp src/package/ol-strengthen.cpp src/package/tenyear-strengthen.cpp lua/config.lua
git commit -m "refactor: 风包内的旧版/OL/十周年武将迁出到对应家族包

风包内 4 个 nos_ 武将归入新建的 nostal_wind 包;ol_shenguanyu 归入
OLStWind、tenyear_zhangjiao 归入 TenyearStWind。技能/卡牌类不动,
用就地包函数迁移(见 spec §3.1.3)。"
```

---

## Task 3:yjcm.cpp —— NostalgiaYJCM + OLStYJ2011/MobileStYJ2011 接收

**Files:** `src/package/yjcm.h` `src/package/yjcm.cpp` `src/package/ol-strengthen.cpp` `src/package/mobile-strengthen.cpp` `lua/config.lua`

**迁移清单:**

| 武将 | 锚点 | 参考行 | 去向 |
|---|---|---|---|
| nos_fazheng | `new General(this, "nos_fazheng"` | 2250–2252 | `NostalgiaYJCMPackage` |
| nos_lingtong | `new General(this, "nos_lingtong"` | 2268–2271 | `NostalgiaYJCMPackage` |
| nos_xushu | `new General(this, "nos_xushu"` | 2292–2294 | `NostalgiaYJCMPackage` |
| nos_zhangchunhua | `new General(this, "nos_zhangchunhua"` | 2317–2322 | `NostalgiaYJCMPackage` |
| nos_zhonghui | `new General(this, "nos_zhonghui"` | 2328–2335(含 `addMetaObject<NosYexinCard>()`、`<NosPaiyiCard>()`) | `NostalgiaYJCMPackage` |
| ol_caozhi | `new General(this, "ol_caozhi"` | 2238–2240 | `MigrateToOLStYJ2011` |
| ol_fazheng | 注释块,锚点 `"ol_fazheng"` | 2258–2260(**注释**) | `MigrateToOLStYJ2011`(保持注释) |
| ol_masu | `new General(this, "ol_masu"` | 2279–2282(含 `addMetaObject<SanyaoCard>()`) | `MigrateToOLStYJ2011` |
| ol_xusheng | `new General(this, "ol_xusheng"` | 2299–2300 | `MigrateToOLStYJ2011` |
| ol_xushu | 注释块,锚点 `"ol_xushu"` | 2306–2308(**注释**) | `MigrateToOLStYJ2011`(保持注释) |
| ol_yujin | `new General(this, "ol_yujin"` | 2313–2315 | `MigrateToOLStYJ2011` |
| mobile_masu | `new General(this, "mobile_masu"` | 2284–2286 | `MigrateToMobileStYJ2011` |

- [ ] **Step 1:yjcm.h 加声明**

`YJCMPackage` 类声明之后加 `NostalgiaYJCMPackage` 类(样板见 §0.2,类名 `NostalgiaYJCMPackage`)。`#endif` 前加:

```cpp
void MigrateToOLStYJ2011(Package *pkg);
void MigrateToMobileStYJ2011(Package *pkg);
```

- [ ] **Step 2:yjcm.cpp 加构造体 + 函数骨架**

`ADD_PACKAGE(YJCM)`(约 line 2355)之后加 `NostalgiaYJCMPackage` 构造体(`: Package("nostal_yjcm")`)+ `ADD_PACKAGE(NostalgiaYJCM)`,及空体 `MigrateToOLStYJ2011` / `MigrateToMobileStYJ2011`。

- [ ] **Step 3:迁出武将块**

5 个 `nos_` 剪切进 `NostalgiaYJCMPackage`;6 个 `ol_`(含 2 个注释块)包进 `MigrateToOLStYJ2011`;`mobile_masu` 包进 `MigrateToMobileStYJ2011`。`ol_masu` 的 `addMetaObject<SanyaoCard>()` 随 `ol_masu` 进 `MigrateToOLStYJ2011`(写成 `pkg->addMetaObject<SanyaoCard>()`)。`nos_zhonghui` 的两个 `addMetaObject` 随其进 `NostalgiaYJCMPackage`。迁完核对 `YJCMPackage` 尾部集中的 `addMetaObject` 段:把 `NosXuanhuoCard`(`nos_fazheng` 的 `nosxuanhuo`)、`NosJujianCard`(`nos_xushu` 的 `nosjujian`)等属于被迁 `nos_` 武将的项迁进 `NostalgiaYJCMPackage`(§0.5)。

- [ ] **Step 4:强化包接收**

`ol-strengthen.cpp` 顶部 include 段加 `#include "yjcm.h"`;`OLStYJ2011Package` 构造体闭合 `}` 前(`ADD_PACKAGE(OLStYJ2011)` 约 line 6284 之上)加 `MigrateToOLStYJ2011(this);`。

`mobile-strengthen.cpp` 顶部加 `#include "yjcm.h"`;`MobileStYJ2011Package` 构造体闭合 `}` 前(`ADD_PACKAGE(MobileStYJ2011)` 约 line 4911 之上)加 `MigrateToMobileStYJ2011(this);`。

- [ ] **Step 5:config.lua**

`package_names` 加 `"NostalgiaYJCM",`。

- [ ] **Step 6:构建 + 提交**

```bash
git commit -m "refactor: 一将成名包内的旧版/OL/手杀武将迁出到家族包

5 个 nos_ 武将归入 nostal_yjcm;6 个 ol_(含 2 个注释武将)归入
OLStYJ2011;mobile_masu 归入 MobileStYJ2011。"
```

---

## Task 4:yjcm2012.cpp —— NostalgiaYJCM2012 + NewYJCM2012 + OLStYJ2012 接收

**Files:** `src/package/yjcm2012.h` `src/package/yjcm2012.cpp` `src/package/ol-strengthen.cpp` `lua/config.lua`

**迁移清单:**

| 武将 | 锚点 | 参考行 | 去向 |
|---|---|---|---|
| nos_guanxingzhangbao | `"nos_guanxingzhangbao"` | 1676–1677 | `NostalgiaYJCM2012Package` |
| nos_handang | `"nos_handang"` | 1685–1690(含 `addMetaObject<NosJiefanCard>()`) | `NostalgiaYJCM2012Package` |
| nos_madai | `"nos_madai"` | 1716–1718 | `NostalgiaYJCM2012Package` |
| nos_wangyi | `"nos_wangyi"` | 1732–1734 | `NostalgiaYJCM2012Package` |
| new_liubiao | `"new_liubiao"` | 1706–1710(含 related_skills) | `NewYJCM2012Package` |
| ol_bulianshi | `"ol_bulianshi"` | 1660–1663(含 `addMetaObject<OlAnxuCard>()`) | `MigrateToOLStYJ2012` |
| ol_guanxingzhangbao | 注释块,锚点 `"ol_guanxingzhangbao"` | 1682–1683(**注释**) | `MigrateToOLStYJ2012`(保持注释) |
| ol_liubiao | `"ol_liubiao"` | 1712–1714 | `MigrateToOLStYJ2012` |
| ol_madai | `"ol_madai"` | 1726–1730(含 related_skills) | `MigrateToOLStYJ2012` |
| ol_wangyi | `"ol_wangyi"` | 1739–1741 | `MigrateToOLStYJ2012` |

- [ ] **Step 1:yjcm2012.h 加声明**

加 `NostalgiaYJCM2012Package`、`NewYJCM2012Package` 两个类声明;`#endif` 前加 `void MigrateToOLStYJ2012(Package *pkg);`。

- [ ] **Step 2:yjcm2012.cpp 加构造体 + 函数骨架**

`ADD_PACKAGE(YJCM2012)`(约 line 1759)之后加:`NostalgiaYJCM2012Package` 构造体(`: Package("nostal_yjcm2012")`)+ `ADD_PACKAGE(NostalgiaYJCM2012)`;`NewYJCM2012Package` 构造体(`: Package("NewYJCM2012")`)+ `ADD_PACKAGE(NewYJCM2012)`;空体 `MigrateToOLStYJ2012`。

- [ ] **Step 3:迁出武将块**

4 个 `nos_` 剪切进 `NostalgiaYJCM2012Package`;`new_liubiao` 剪切进 `NewYJCM2012Package`;5 个 `ol_`(含 1 个注释块)包进 `MigrateToOLStYJ2012`。`addMetaObject`:`NosJiefanCard` 随 `nos_handang`、`OlAnxuCard` 随 `ol_bulianshi`。核对构造体尾部集中段。

- [ ] **Step 4:OLStYJ2012 接收**

`ol-strengthen.cpp` 顶部加 `#include "yjcm2012.h"`;`OLStYJ2012Package` 构造体闭合 `}` 前(`ADD_PACKAGE(OLStYJ2012)` 约 line 6314 之上)加 `MigrateToOLStYJ2012(this);`。

- [ ] **Step 5:config.lua**

`package_names` 加 `"NostalgiaYJCM2012",` 与 `"NewYJCM2012",`。

- [ ] **Step 6:构建 + 提交**

```bash
git commit -m "refactor: 一将2012包内的旧版/新版/OL武将迁出到家族包"
```

---

## Task 5:yjcm2013.cpp —— NostalgiaYJCM2013 + OLStYJ2013 接收

**Files:** `src/package/yjcm2013.h` `src/package/yjcm2013.cpp` `src/package/ol-strengthen.cpp` `lua/config.lua`

**迁移清单:**

| 武将 | 锚点 | 参考行 | 去向 |
|---|---|---|---|
| nos_caochong | `"nos_caochong"` | 1768–1771(含 `addMetaObject<NosRenxinCard>()`) | `NostalgiaYJCM2013Package` |
| nos_fuhuanghou | `"nos_fuhuanghou"` | 1776–1780(含 related_skills) | `NostalgiaYJCM2013Package` |
| nos_liru | `"nos_liru"` | 1806–1814(含 related_skills、`addMetaObject<NosFenchengCard>()`) | `NostalgiaYJCM2013Package` |
| nos_zhuran | `"nos_zhuran"` | 1837–1838 | `NostalgiaYJCM2013Package` |
| ol_guohuai | `"ol_guohuai"` | 1792–1795(含 related_skills) | `MigrateToOLStYJ2013` |

- [ ] **Step 1:yjcm2013.h 加声明** —— `NostalgiaYJCM2013Package` 类;`void MigrateToOLStYJ2013(Package *pkg);`。
- [ ] **Step 2:yjcm2013.cpp 加构造体 + 函数骨架** —— `ADD_PACKAGE(YJCM2013)`(约 line 1856)之后加 `NostalgiaYJCM2013Package` 构造体(`: Package("nostal_yjcm2013")`)+ `ADD_PACKAGE(NostalgiaYJCM2013)` + 空体 `MigrateToOLStYJ2013`。
- [ ] **Step 3:迁出武将块** —— 4 个 `nos_` 剪切进 `NostalgiaYJCM2013Package`;`ol_guohuai` 包进 `MigrateToOLStYJ2013`。`addMetaObject`:`NosRenxinCard` 随 `nos_caochong`、`NosFenchengCard` 随 `nos_liru`。
- [ ] **Step 4:OLStYJ2013 接收** —— `ol-strengthen.cpp` 加 `#include "yjcm2013.h"`;`OLStYJ2013Package` 构造体闭合 `}` 前(`ADD_PACKAGE(OLStYJ2013)` 约 line 6343 之上)加 `MigrateToOLStYJ2013(this);`。
- [ ] **Step 5:config.lua** —— 加 `"NostalgiaYJCM2013",`。
- [ ] **Step 6:构建 + 提交** —— `git commit -m "refactor: 一将2013包内的旧版/OL武将迁出到家族包"`。

---

## Task 6:yjcm2014.cpp —— NewYJCM2014 + OLStYJ2014 接收

**Files:** `src/package/yjcm2014.h` `src/package/yjcm2014.cpp` `src/package/ol-strengthen.cpp` `lua/config.lua`

**迁移清单:**

| 武将 | 锚点 | 参考行 | 去向 |
|---|---|---|---|
| new_caozhen | `"new_caozhen"` | 1717–1718 | `NewYJCM2014Package` |
| new_chenqun | `"new_chenqun"` | 1726–1728 | `NewYJCM2014Package` |
| new_zhoucang | `"new_zhoucang"` | 1769–1770 | `NewYJCM2014Package` |
| new_zhuhuan | `"new_zhuhuan"` | 1775–1777 | `NewYJCM2014Package` |
| ol_wuyi | `"ol_wuyi"` | 1759–1760 | `MigrateToOLStYJ2014` |

- [ ] **Step 1:yjcm2014.h** —— 加 `NewYJCM2014Package` 类;`void MigrateToOLStYJ2014(Package *pkg);`。
- [ ] **Step 2:yjcm2014.cpp** —— `ADD_PACKAGE(YJCM2014)`(约 line 1789)之后加 `NewYJCM2014Package` 构造体(`: Package("NewYJCM2014")`)+ `ADD_PACKAGE(NewYJCM2014)` + 空体 `MigrateToOLStYJ2014`。
- [ ] **Step 3:迁出武将块** —— 4 个 `new_` 剪切进 `NewYJCM2014Package`;`ol_wuyi` 包进 `MigrateToOLStYJ2014`。核对尾部集中 `addMetaObject` 段。
- [ ] **Step 4:OLStYJ2014 接收** —— `ol-strengthen.cpp` 加 `#include "yjcm2014.h"`;`OLStYJ2014Package` 构造体闭合 `}` 前(`ADD_PACKAGE(OLStYJ2014)` 约 line 6362 之上)加 `MigrateToOLStYJ2014(this);`。
- [ ] **Step 5:config.lua** —— 加 `"NewYJCM2014",`。
- [ ] **Step 6:构建 + 提交** —— `git commit -m "refactor: 一将2014包内的新版/OL武将迁出到家族包"`。

---

## Task 7:yjcm2015.cpp —— OLStYJ2015 + NewYJCM2015(均为新包,无现成强化包接收)

**Files:** `src/package/yjcm2015.h` `src/package/yjcm2015.cpp` `lua/config.lua`

**迁移清单:**

| 武将 | 锚点 | 参考行 | 去向 |
|---|---|---|---|
| ol_liuchen | `new General(this, "ol_liuchen$"` | 2123–2125 | `OLStYJ2015Package` |
| ol_sunxiu | `new General(this, "ol_sunxiu$"` | 2138–2141 | `OLStYJ2015Package` |
| new_caorui | `new General(this, "new_caorui$"` | 2094–2101(含 related_skills) | `NewYJCM2015Package` |
| new_caoxiu | `"new_caoxiu"` | 2106–2108 | `NewYJCM2015Package` |
| new_quancong | `"new_quancong"` | 2130–2131 | `NewYJCM2015Package` |
| new_zhuzhi | `"new_zhuzhi"` | 2162–2163 | `NewYJCM2015Package` |

- [ ] **Step 1:yjcm2015.h** —— 加 `OLStYJ2015Package`、`NewYJCM2015Package` 两个类声明。**无 `MigrateTo*` 函数**(两个都是新包,武将同文件直接进构造体)。
- [ ] **Step 2:yjcm2015.cpp** —— `ADD_PACKAGE(YJCM2015)`(约 line 2181)之后加 `OLStYJ2015Package` 构造体(`: Package("OLStYJ2015")`)+ `ADD_PACKAGE(OLStYJ2015)`;`NewYJCM2015Package` 构造体(`: Package("NewYJCM2015")`)+ `ADD_PACKAGE(NewYJCM2015)`。
- [ ] **Step 3:迁出武将块** —— 2 个 `ol_` 剪切进 `OLStYJ2015Package`;4 个 `new_` 剪切进 `NewYJCM2015Package`(§0.3 同文件原样移动)。核对尾部集中 `addMetaObject` 段。
- [ ] **Step 4:config.lua** —— 加 `"OLStYJ2015",` 与 `"NewYJCM2015",`。
- [ ] **Step 5:构建 + 提交** —— `git commit -m "refactor: 一将2015包内的OL/新版武将迁出到家族包"`。

---

## Task 8:yin.cpp —— OLStYin

**Files:** `src/package/yin.h` `src/package/yin.cpp` `lua/config.lua`

**迁移清单:**

| 武将 | 锚点 | 参考行 | 去向 |
|---|---|---|---|
| ol_sunliang | `new General(this, "ol_sunliang$"` | 1492–1497(含 related_skills) | `OLStYinPackage` |
| ol_luzhi | `"ol_luzhi"` | 1521–1523 | `OLStYinPackage` |

- [ ] **Step 1:yin.h** —— 加 `OLStYinPackage` 类声明。
- [ ] **Step 2:yin.cpp** —— `ADD_PACKAGE(Yin)`(约 line 1548)之后加 `OLStYinPackage` 构造体(`: Package("OLStYin")`)+ `ADD_PACKAGE(OLStYin)`。
- [ ] **Step 3:迁出武将块** —— `ol_sunliang`、`ol_luzhi` 剪切进 `OLStYinPackage`。核对尾部集中 `addMetaObject` 段。
- [ ] **Step 4:config.lua** —— 加 `"OLStYin",`。
- [ ] **Step 5:构建 + 提交** —— `git commit -m "refactor: 阴包内的 OL 武将迁出到 OLStYin"`。

---

## Task 9:lei.cpp —— OLStLei + MobileStLei

**Files:** `src/package/lei.h` `src/package/lei.cpp` `lua/config.lua`

**迁移清单:**

| 武将 | 锚点 | 参考行 | 去向 |
|---|---|---|---|
| ol_guanqiujian | `"ol_guanqiujian"` | 2118–2120 | `OLStLeiPackage` |
| ol_shenzhangliao | `"ol_shenzhangliao"` | 2150–2156(含 related_skills ×2) | `OLStLeiPackage` |
| mobile_guanqiujian | `"mobile_guanqiujian"` | 2122–2124 | `MobileStLeiPackage` |

- [ ] **Step 1:lei.h** —— 加 `OLStLeiPackage`、`MobileStLeiPackage` 两个类声明。
- [ ] **Step 2:lei.cpp** —— `ADD_PACKAGE(Lei)`(约 line 2182)之后加 `OLStLeiPackage` 构造体(`: Package("OLStLei")`)+ `ADD_PACKAGE(OLStLei)`;`MobileStLeiPackage` 构造体(`: Package("MobileStLei")`)+ `ADD_PACKAGE(MobileStLei)`。
- [ ] **Step 3:迁出武将块** —— `ol_guanqiujian`、`ol_shenzhangliao` 剪切进 `OLStLeiPackage`;`mobile_guanqiujian` 剪切进 `MobileStLeiPackage`。
- [ ] **Step 4:config.lua** —— 加 `"OLStLei",` 与 `"MobileStLei",`。
- [ ] **Step 5:构建 + 提交** —— `git commit -m "refactor: 雷包内的 OL/手杀武将迁出到 OLStLei、MobileStLei"`。

---

## Task 10:yczh2017.cpp —— OLStYC2017 + MobileStYC2017

**Files:** `src/package/yczh2017.h` `src/package/yczh2017.cpp` `lua/config.lua`

**迁移清单:**

| 武将 | 锚点 | 参考行 | 去向 |
|---|---|---|---|
| ol_xinxianying | `"ol_xinxianying"` | 1964–1970(含 related_skills ×2) | `OLStYC2017Package` |
| mobile_jikang | `"mobile_jikang"` | 1982–1985(含 `addRelateSkill`) | `MobileStYC2017Package` |

- [ ] **Step 1:yczh2017.h** —— 加 `OLStYC2017Package`、`MobileStYC2017Package` 两个类声明。
- [ ] **Step 2:yczh2017.cpp** —— `ADD_PACKAGE(YCZH2017)`(约 line 2019)之后加 `OLStYC2017Package` 构造体(`: Package("OLStYC2017")`)+ `ADD_PACKAGE(OLStYC2017)`;`MobileStYC2017Package` 构造体(`: Package("MobileStYC2017")`)+ `ADD_PACKAGE(MobileStYC2017)`。
- [ ] **Step 3:迁出武将块** —— `ol_xinxianying` 剪切进 `OLStYC2017Package`;`mobile_jikang` 剪切进 `MobileStYC2017Package`(`addRelateSkill` 是 `General` 方法,随块原样)。
- [ ] **Step 4:config.lua** —— 加 `"OLStYC2017",` 与 `"MobileStYC2017",`。
- [ ] **Step 5:构建 + 提交** —— `git commit -m "refactor: 应实2017包内的 OL/手杀武将迁出到家族包"`。

---

## Task 11:fire.cpp —— TenyearStFire

**Files:** `src/package/fire.h` `src/package/fire.cpp` `lua/config.lua`

**迁移清单:** `tenyear_pangde` —— 锚点 `"tenyear_pangde"`,参考行 1121–1123,去向 `TenyearStFirePackage`。

- [ ] **Step 1:fire.h** —— 加 `TenyearStFirePackage` 类声明。
- [ ] **Step 2:fire.cpp** —— `ADD_PACKAGE(Fire)`(约 line 1145)之后加 `TenyearStFirePackage` 构造体(`: Package("TenyearStFire")`)+ `ADD_PACKAGE(TenyearStFire)`。
- [ ] **Step 3:迁出武将块** —— `tenyear_pangde` 剪切进 `TenyearStFirePackage`。
- [ ] **Step 4:config.lua** —— 加 `"TenyearStFire",`。
- [ ] **Step 5:构建 + 提交** —— `git commit -m "refactor: 火包内的十周年庞德迁出到 TenyearStFire"`。

---

## Task 12:thicket.cpp —— TenyearStThicket

**Files:** `src/package/thicket.h` `src/package/thicket.cpp` `lua/config.lua`

**迁移清单:** `tenyear_xuhuang` —— 锚点 `"tenyear_xuhuang"`,参考行 1299–1303(含 related_skills),去向 `TenyearStThicketPackage`。

- [ ] **Step 1:thicket.h** —— 加 `TenyearStThicketPackage` 类声明。
- [ ] **Step 2:thicket.cpp** —— `ADD_PACKAGE(Thicket)`(约 line 1363)之后加 `TenyearStThicketPackage` 构造体(`: Package("TenyearStThicket")`)+ `ADD_PACKAGE(TenyearStThicket)`。
- [ ] **Step 3:迁出武将块** —— `tenyear_xuhuang` 剪切进 `TenyearStThicketPackage`。
- [ ] **Step 4:config.lua** —— 加 `"TenyearStThicket",`。
- [ ] **Step 5:构建 + 提交** —— `git commit -m "refactor: 林包内的十周年徐晃迁出到 TenyearStThicket"`。

---

## Task 13:NewShen + MobileStMountain 接收(thicket.cpp + mountain.cpp)

`new_shencaocao` 的技能 `NewGuixin` 定义在 `thicket.cpp`,`new_shenzhaoyun` 的技能 `NewJuejing/NewJuejingDraw/NewLonghun` 定义在 `mountain.cpp`。`NewShen` 包寄宿 `mountain.cpp`;`new_shencaocao` 用 `thicket.cpp` 里的就地包函数迁入(spec §3.1.3 B)。`mobile_shensimayi` 同在 `mountain.cpp`,迁入现成强化包 `MobileStMountain`。

**Files:** `src/package/thicket.h` `src/package/thicket.cpp` `src/package/mountain.h` `src/package/mountain.cpp` `src/package/mobile-strengthen.cpp` `lua/config.lua`

**迁移清单:**

| 武将 | 锚点 | 参考行 | 去向 |
|---|---|---|---|
| new_shencaocao | `"new_shencaocao"`(thicket.cpp) | 1345–1347 | `RegisterNewShencaocao`(thicket.cpp) |
| new_shenzhaoyun | `"new_shenzhaoyun"`(mountain.cpp) | 2333–2337(含 related_skills) | `NewShenPackage` 构造体 |
| mobile_shensimayi | `"mobile_shensimayi"`(mountain.cpp) | 2357–2361(含 `skills << new MobileJilve`) | `MigrateToMobileStMountain` |

- [ ] **Step 1:thicket.h 加 RegisterNewShencaocao 声明**

`thicket.h` 的 `#endif` 前加:

```cpp
void RegisterNewShencaocao(Package *pkg);
```

- [ ] **Step 2:thicket.cpp 加 RegisterNewShencaocao 定义**

`ADD_PACKAGE(Thicket)`(及 Task 12 加的 `TenyearStThicket` 块)之后加。`new_shencaocao` 原块为:

```cpp
General *new_shencaocao = new General(this, "new_shencaocao", "god", 3);
new_shencaocao->addSkill(new NewGuixin);
new_shencaocao->addSkill("feiying");
```

包成函数(从 `ThicketPackage` 构造体里剪掉原块):

```cpp
void RegisterNewShencaocao(Package *pkg)
{
    General *new_shencaocao = new General(pkg, "new_shencaocao", "god", 3);
    new_shencaocao->addSkill(new NewGuixin);
    new_shencaocao->addSkill("feiying");
}
```

- [ ] **Step 3:mountain.h 加声明**

加 `NewShenPackage` 类声明;`#endif` 前加 `void MigrateToMobileStMountain(Package *pkg);`。

- [ ] **Step 4:mountain.cpp 加 NewShenPackage + MigrateToMobileStMountain**

`mountain.cpp` 顶部 include 段加 `#include "thicket.h"`(为 `RegisterNewShencaocao` 声明)。`ADD_PACKAGE(Mountain)`(约 line 2364)之后加:

```cpp
NewShenPackage::NewShenPackage()
    : Package("NewShen")
{
    RegisterNewShencaocao(this);
    // new_shenzhaoyun 块迁到这里(Step 5)
}
ADD_PACKAGE(NewShen)

void MigrateToMobileStMountain(Package *pkg)
{
    // mobile_shensimayi 块迁到这里(Step 5)
}
```

- [ ] **Step 5:迁出 mountain.cpp 的两个武将块**

`new_shenzhaoyun` 块(2333–2337)从 `MountainPackage` 构造体剪切进 `NewShenPackage` 构造体(§0.3 同文件原样,`related_skills.insertMulti` 在构造体内保持原样)。

`mobile_shensimayi` 块(2357–2361)从 `MountainPackage` 构造体包进 `MigrateToMobileStMountain`(§0.4 范例就是它:`this`→`pkg`、`skills << new MobileJilve`→`pkg->addSkills(new MobileJilve)`)。

- [ ] **Step 6:MobileStMountain 接收**

`mobile-strengthen.cpp` 顶部加 `#include "mountain.h"`(若 Task 3 已加 `yjcm.h`,此处再加 `mountain.h`);`MobileStMountainPackage` 构造体闭合 `}` 前(`ADD_PACKAGE(MobileStMountain)` 约 line 4875 之上)加 `MigrateToMobileStMountain(this);`。

- [ ] **Step 7:config.lua**

`package_names` 加 `"NewShen",`。

- [ ] **Step 8:构建 + 提交**

```bash
git commit -m "refactor: 神曹操/神赵云归入 NewShen,神司马懿归入 MobileStMountain

新神曹操(技能在 thicket.cpp)经就地包函数 RegisterNewShencaocao 迁入,
新神赵云迁入新建的 NewShen 包;mobile_shensimayi 迁入现成的 MobileStMountain。"
```

---

## Task 14:翻译

**Files:** `lang/zh_CN/Package/StandardGeneralPackage.lua`、各新包寄宿文件对应的 `lang/zh_CN/Package/*.lua`

新包名通过 `translate(objectName)` 显示。4 个 `nostal_*` 包的 objectName(`nostal_wind/nostal_yjcm/nostal_yjcm2012/nostal_yjcm2013`)译名 `NostalgiaPackage.lua` 已有,无需改。其余 12 个新包需补译名。

- [ ] **Step 1:修 breakthrough 键**

`StandardGeneralPackage.lua:5` 现为 `["breakthrough"] = "界限突破",`。先确认 `Strengthen` 包的 objectName:`grep` `src/package/` 里 `Package("Strengthen"` 或 `: Package("` 含 strengthen 的构造。把键改成与该 objectName 一致(预期 `["Strengthen"] = "界限突破",`),值保持 `"界限突破"`。若发现别处确有代码用 `breakthrough` 作 translate key,则不动并在提交说明里记录。

- [ ] **Step 2:补 12 个新包译名**

向各 lang 文件的 `return { ... }` 表内加条目(放在表靠前处,该包自身名条目附近即可)。**译名为提议,执行前请用户确认用词**:

| objectName | 译名(待确认) | 加入文件 |
|---|---|---|
| `OLStYin` | `OL强化·阴` | `YinPackage.lua` |
| `OLStLei` | `OL强化·雷` | `LeiPackage.lua` |
| `MobileStLei` | `手杀强化·雷` | `LeiPackage.lua` |
| `OLStYJ2015` | `OL强化·一将2015` | `YJCM2015Package.lua` |
| `NewYJCM2015` | `新版·一将2015` | `YJCM2015Package.lua` |
| `OLStYC2017` | `OL强化·应实2017` | `YCZH2017Package.lua` |
| `MobileStYC2017` | `手杀强化·应实2017` | `YCZH2017Package.lua` |
| `TenyearStFire` | `十周年强化·火` | `FirePackage.lua` |
| `TenyearStThicket` | `十周年强化·林` | `ThicketPackage.lua` |
| `NewYJCM2012` | `新版·一将2012` | `YJCM2012Package.lua` |
| `NewYJCM2014` | `新版·一将2014` | `YJCM2014Package.lua` |
| `NewShen` | `新版·神话` | `MountainPackage.lua` |

条目格式:`	["OLStYin"] = "OL强化·阴",`(Tab 缩进,与文件其他行一致)。

- [ ] **Step 3:构建 + 提交**

`.\build-and-deploy.ps1`(lang 文件由脚本部署);提交:

```bash
git commit -m "i18n: 修正强化包名译名键,补 12 个新武将包中文名"
```

---

## Task 15:最终构建与手动验证

无自动化测试(spec §2.2),靠构建 + 手动对局逐项核对。

- [ ] **Step 1:全量重建**

`.\build-and-deploy.ps1 -Clean`(PCH 失效重编),确认无编译 / 链接错误。

- [ ] **Step 2:用全新配置启动**

白名单只对「从未配置过 `BanPackages`」的新用户生效。开发机若中途构建过,配置里已写入 `BanPackages`。验证前先清掉:删除部署目录的设置 ini 中的 `BanPackages` 键(或临时换一份干净配置),再启动。

- [ ] **Step 3:默认开局武将池**

新配置开局,确认武将池只来自 16 个基础包,每个角色仅一个版本。抽查:马谡只出现 `masu`(无 `ol_masu`/`mobile_masu`)、凌统只出现 `lingtong`(无 `nos_lingtong`/`tenyear_lingtong`)、曹操只出现 `nos_caocao`。

- [ ] **Step 4:选包界面**

确认选包界面新增 16 个新包勾选框(`怀旧·风`、`OLStYin` 等),且默认全部不勾;基础包默认勾选。

- [ ] **Step 5:逐包单开验证(抽查)**

逐个勾选若干新包单独开局,确认其武将能正常上场、技能与 SkillCard 可用(验证 §0.5 的 `addMetaObject` 没漏迁):
- 勾 `OLStYJ2011` —— 对局中可出现 `ol_masu`,其「三跳」技能可用。
- 勾 `怀旧·一将`(`nostal_yjcm`)—— 可出现 `nos_lingtong`、`nos_zhonghui`,技能正常。
- 勾 `NewShen` —— 可出现 `new_shencaocao`、`new_shenzhaoyun`。
- 勾 `MobileStMountain` —— 可出现 `mobile_shensimayi`。

- [ ] **Step 6:老用户配置**

用一份「`BanPackages` 非空」的旧配置启动,确认开关选择原样不变(引擎不重算),武将池与升级前一致。

- [ ] **Step 7:武将一览归属**

打开武将一览,确认迁移后的变体武将归在目标包名下(如 `ol_masu` 在 `OLStYJ2011`、`nos_lingtong` 在 `怀旧·一将`)。

- [ ] **Step 8:迁移完整性核对**

逐包数迁移前后武将数,确认 56 个变体全部迁出、16 个基础包内无残留变体、无武将丢失。

- [ ] **Step 9:提交验证记录(如有修补)**

若验证中发现遗漏(如某 `addMetaObject` 没迁),修好后提交;无问题则本任务无 commit。

---

## 自检备忘(写计划时已核对)

- spec §3 各节均有对应任务:§3.1.1 的 17 个变体 → Task 2/3/4/5/6/13 的 `MigrateTo*`;§3.1.2 的 39 个变体 → Task 2–13 的新包;§3.2 白名单 → Task 1;§3.3 老用户 → Task 1 Step 2/3 + Task 15 Step 6;§3.4 翻译 → Task 14。
- 56 = 17(`MigrateTo*` 迁入现成强化包)+ 39(迁入 16 个新包);新包 16 个 = 4 `nostal_*` + 12 其他。
- 命名一致:`MigrateTo<TargetPackage>`(8 个)、`RegisterNewShencaocao`(1 个);新包类名 `<RegName>Package`。
- 无新增文件 → `.pro` 不改。
