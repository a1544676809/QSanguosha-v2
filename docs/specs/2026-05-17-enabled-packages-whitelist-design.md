# 选包配置改用「启用包白名单」设计

> 日期:2026-05-17
> 状态:设计稿,待评审

## 0. 背景与目标

选包页的勾选状态当前以**黑名单**(`BanPackages`,「要关掉哪些包」)存储:配置里没列出的包一律默认开。新用户一进来约 120 个武将/卡牌包几乎全勾。

目标:

1. 新用户默认只勾一小撮包(见 §5 白名单)。
2. 配置文件改存**启用包白名单**(`EnabledPackages`),而非禁用包黑名单。
3. 白名单语义的附带收益:以后版本新增的包,因不在白名单里,对所有人默认**关**——默认精简不会被新包污染。
4. 老用户的勾选选择不变。

## 1. 现状

- `settings.cpp:89-101`:新用户(配置无 `BanPackages` 键)启动时,填一份写死的黑名单(约 25 个包),其余默认开。
- `server.cpp:1475-1481`(`applyConfig`):选包对话框确认时,遍历所有 checkbox,把**未勾选**的包名写进 `BanPackages` 并存盘。
- 运行时 `Config.BanPackages`(`settings.h:32`)这份「禁用包」列表被引擎、房间、`gamerule`、几十个武将包 `.cpp`、Lua 扩展、联机协议共约 80 处读取(`Config.BanPackages.contains(...)` / `Engine::getBanPackages()`)。

## 2. 方案

**只改「持久化格式」,不改「运行时表示」。**

配置文件存白名单;游戏运行时内部仍维护那份 `Config.BanPackages`(由白名单反推得到)。那约 80 处读 `Config.BanPackages` / `getBanPackages()` 的代码、联机协议、Lua 扩展**全部不动**——它们读到的运行时值依旧正确。

真正改动只有两个触点:**加载配置**(`settings.cpp`)和**保存勾选**(`server.cpp` 的 `applyConfig`)。

时序前提:`main.cpp` 中 `new Engine`(注册全部包)在 `Config.init()` **之前**,故加载配置时已能用 `Sanguosha->getPackages()` 枚举全部包,白名单反推黑名单无时序障碍。

### 2.1 「可选包全集」(banUniverse)

反推黑名单时,作为补集基准的「可选包全集」= 全部已注册包,**排除**:

- `inherits("Scenario")` 的剧情模式包(官渡 / 樊城等)。
- `packageGroupOf(objectName()) == PackageGroup::SpecialPlay` 的模式专属包(1v1 / 3v3 / Boss / 虎牢关等)。

排除项与选包页 `createPackageTab()` 跳过的包一致——这些包是否启用由游戏模式决定,不进 `BanPackages`。`forbid` 包(`~` 前缀)留在全集内,因不会进白名单,自然落入禁用,与现状一致。

## 3. 加载逻辑(`settings.cpp` `Settings::init()`)

替换现有 `BanPackages` 读取块。按配置文件里有哪个键,分三种情况:

```
若 配置含 "EnabledPackages" 键:          // B 版用户
    EnabledPackages = value("EnabledPackages")

否则若 配置含 "BanPackages" 键:           // 老用户,一次性迁移
    legacyBan = value("BanPackages")
    EnabledPackages = banUniverse − legacyBan
    setValue("EnabledPackages", EnabledPackages)
    remove("BanPackages")                  // 退役旧键

否则:                                     // 全新用户
    EnabledPackages = §5 默认白名单
    setValue("EnabledPackages", EnabledPackages)

// 三种情况之后,统一反推运行时黑名单:
BanPackages = banUniverse − EnabledPackages
```

- 老用户迁移把「当时开着的包」原样转成白名单,其勾选体验不变。迁移后,未来新增的包对老用户也默认关(白名单语义全局生效)。
- `settings.cpp` 需 `#include "engine.h"`、`#include "package.h"`,并通过全局 `Sanguosha` 枚举包。

## 4. 保存逻辑(`server.cpp` `applyConfig()`)

`server.cpp:1475-1481` 现把未勾选包写入 `BanPackages`。改为:勾选包入 `EnabledPackages`,未勾选包仍填运行时 `BanPackages` 与 `Engine::ban_package`(`addBanPackage`),只把**存盘的键**换成 `EnabledPackages`。

```cpp
Config.BanPackages.clear();
Config.EnabledPackages.clear();
foreach (QAbstractButton *checkbox, extension_group->buttons()) {
    if (checkbox->isChecked()) {
        Config.EnabledPackages << checkbox->objectName();
    } else {
        Sanguosha->addBanPackage(checkbox->objectName());
        Config.BanPackages << checkbox->objectName();
    }
}
Config.setValue("EnabledPackages", Config.EnabledPackages);
```

`extension_group` 只含选包页显示的可选包(Scenario / SpecialPlay 已在 `createPackageTab` 跳过),故 `EnabledPackages` 与 §2.1 的可选包全集口径一致。

选包页 checkbox 初始勾选态(`createPackageTab`,`server.cpp:165`)仍读 `!Config.BanPackages.contains(name) && !isForbid()`——`Config.BanPackages` 在加载时已正确反推,**此处无需改动**。

## 5. 默认白名单

全新用户默认启用 10 个包:

| 类型 | 包 objectName | 显示名 |
|---|---|---|
| 武将 | `standard` | 标准版 |
| 武将 | `wind` | 神话再临·风 |
| 武将 | `fire` | 神话再临·火 |
| 武将 | `thicket` | 神话再临·林 |
| 武将 | `mountain` | 神话再临·山 |
| 武将 | `YJCM` | 一将成名2011 |
| 武将 | `YJCM2012` | 一将成名2012 |
| 卡牌 | `standard_cards` | 标准版卡牌 |
| 卡牌 | `standard_ex_cards` | 标准版EX卡牌 |
| 卡牌 | `maneuvering` | 军争篇卡牌 |

定义为 `settings.cpp` 内一个 `static const char *const` 数组。

## 6. 受影响文件

| 文件 | 改动 |
|---|---|
| `src/core/settings.h` | `BanPackages` 旁加 `QStringList EnabledPackages;` |
| `src/core/settings.cpp` | 替换 `BanPackages` 读取块为 §3 三分支逻辑;加默认白名单数组;`#include` 引擎/包头 |
| `src/server/server.cpp` | `applyConfig` 改存 `EnabledPackages`(§4) |

引擎、房间、`gamerule`、武将包 `.cpp`、Lua 扩展、联机协议、SWIG 接口**均不改动**。

## 7. 验证

无自动化测试,靠构建 + 手动验证:

1. 构建通过。
2. **全新配置**(删 `config.ini` 或清空相关键)启动 → 开房 → 选包页:仅 §5 的 10 个包勾选,其余全不勾。
3. 开局可正常进行(标准 + 风火林山 + 一将2011/2012 武将,标准/EX/军争卡牌齐全)。
4. 选包页改勾若干包 → 确定 → 重开对话框,勾选态保持;查 `config.ini` 存的是 `EnabledPackages` 键、且无 `BanPackages` 键。
5. **老配置迁移**:用一份含旧 `BanPackages` 键的 `config.ini` 启动 → 勾选态与迁移前一致;`config.ini` 中 `BanPackages` 键已被 `EnabledPackages` 取代。
6. 联机:host 建房,client 加入,双方包列表一致,对局正常。
