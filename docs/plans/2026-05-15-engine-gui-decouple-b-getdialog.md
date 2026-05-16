# 引擎 GUI 解耦 Plan B:C1 getDialog 解耦 实施计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 删掉 `Skill::getDialog()` 虚函数,引擎技能改携带纯数据描述符 `SkillDialogInfo`,对话框类全部迁到 UI 层,由 `SkillDialogRegistry` 据描述符造对话框 —— 让 `src/package`、`src/scenario`、`src/core/lua-wrapper` 不再链 QtWidgets,且主 `QSanguosha.exe` 行为零变化。

**Architecture:** 引擎技能(C++ 与 Lua)只存一个 `{type, param}` 描述符;`src/ui/roomscene.cpp` 改调 `SkillDialogRegistry::dialogFor(skill)`;registry 按 `type` 分发到各对话框的 `getInstance`,缓存 key 用 `skill->objectName()`。12 个对话框类从各 package 头/源迁入新建的 `src/dialog/skill/`。引擎源码中零 `#ifdef`。

**Tech Stack:** C++ / Qt 5.14 / qmake / MinGW GCC 7.3。

**前置文档:** [设计 spec](../specs/2026-05-15-engine-gui-decouple-design.md) §3、§10.3。本计划对应 spec §13 的步骤 6-7。Plan A(A/B/C2/C3/D 类)已完成,`-selftest` 单局无头冒烟测试可作回归基线。

---

## 关键调研结论(写计划前已查实)

1. **66 处 `getDialog()` 实现** = 3 处核心基类(`skill.cpp:280`、`lua-wrapper.cpp:28/65`)+ 63 处 package/scenario 技能。`tenyear2.cpp:17722` 有一处已被 `/* */` 注释掉,不计。
2. **63 处迁移全部安全**:逐处核实了所在技能类的 `objectName`,**每一处 `getInstance` 的第一个参数(缓存 key)都恒等于该技能的 `objectName()`** —— 无论它写成 `objectName()`、字符串字面量、还是参数化成员变量(`ol.cpp:2029 Jinzhi` 的 `skill_name`、`tenyear2.cpp:17835 JingongSkill` 的 `name` 都与 objectName 同源恒等)。**因此 registry 一律用 `skill->objectName()` 作 key,无任何例外,描述符不需要额外携带 key 字段。** spec §3.7 担心的「key ≠ objectName」例外经核实不存在。
3. **12 个对话框类**及其当前位置:`GuhuoDialog`(wind.h/.cpp)、`TiansuanDialog`(mobile)、`JuguanDialog`/`ShefuDialog`/`YoulongDialog`(ol)、`CaozhaoDialog`(olwenwu)、`TaoluanDialog`(yczh2016)、`HuomoDialog`(yjcm2015)、`MobileJianyingDialog`(mobile-strengthen)、`WeidiDialog`(sp)、`PingjianDialog`(tenyear)、`HuashenDialog`(mountain)。其中 `MobileJianyingDialog`/`YoulongDialog`/`ShefuDialog`/`CaozhaoDialog`/`TaoluanDialog`/`HuomoDialog` 都继承 `GuhuoDialog`;`HuashenDialog` 继承 `GeneralOverview`(不是 `QDialog`,但 `GeneralOverview` 本身是对话框,registry 返回 `QDialog *` 仍成立)。
4. **`HuomoDialog`/`WeidiDialog`/`PingjianDialog`/`HuashenDialog` 不按 objectName 索引** —— 它们的 `getInstance()` 无参(`HuashenDialog` 干脆 `new HuashenDialog`)。registry 对这 4 个 type 不传 name。
5. **`GuhuoDialog` flag 字符串编码**(沿用 `lua-wrapper.cpp` 现有约定,见 spec §3.3):registry 解码 `param` —— `l`→left、`r`→right、`!` 前缀→`play_only=false`、`s`→slash_combined、`d`→delayed_tricks、`u`→update;字符缺席即 false。`GuhuoDialog::getInstance` 的 C++ 默认值是 `left=true,right=true,play_only=true`,其余 false;所以裸调 `getInstance("guhuo")` 必须译成 flag `"lr"`(不能译成空串,空串会解出 left=false)。63 处中**没有任何一处** `play_only=false`,故 flag 串里不会出现 `!`。
6. **roomscene.cpp:2405** 有 `if(dialog->objectName()=="qice")` 这种按对话框 objectName 分支的代码 —— registry 用 `skill->objectName()` 造对话框,对话框的 objectName 仍是 `"qice"`,该分支不受影响。
7. **SWIG**:`swig/luaskills.i:9-11`、`261-263` 暴露 `setGuhuoDialog/setJuguanDialog/setTiansuanDialog` —— 名字与签名**保持不变**,只改 C++ 实现体,`lua/` 脚本一行不改。`swig/sanguosha.i:1328` 有 `virtual QDialog*getDialog() const;` —— 删 `Skill::getDialog()` 时这行必须一并删。

---

## 工作环境

所有工作在 worktree 内:
`F:\Projects\QSanguosha-v2\.claude\worktrees\trainer-p1-build-system`(分支 `worktree-trainer-p1-build-system`)。

**构建主 exe:**

```powershell
$env:Path = "F:\Qt\Qt5.14.2\5.14.2\mingw73_64\bin;F:\Qt\Qt5.14.2\Tools\mingw730_64\bin;" + $env:Path
cd F:\Projects\QSanguosha-v2\.claude\worktrees\trainer-p1-build-system\build_mingw
qmake ..\QSanguosha.pro -spec win32-g++ "CONFIG+=debug"
mingw32-make -j8 -f Makefile.Debug
```

规则:
- 改了 `.pro` / `.pri` / 新增源文件 / 改了 `swig/*.i`:必须重跑 `qmake` 再 `mingw32-make`。
- 只改 `.cpp` / `.h`:直接 `mingw32-make` 增量编译。
- 改了 `pch.h` 的 define 或 `CONFIG`:删 `build_mingw\debug\pch.h.gch` 再编(本计划不动 pch,通常不需要)。
- 产物:`build_mingw\debug\QSanguosha.exe`。

**冒烟回归(每个 Task 末尾):**

```powershell
cd F:\Projects\QSanguosha-v2\.claude\worktrees\trainer-p1-build-system
.\build_mingw\debug\QSanguosha.exe -selftest 3
echo "exit code: $LASTEXITCODE"
```

`-selftest` 运行 cwd 须为含 modded `lua/` 的目录(见 Plan A 修订说明);exe 与运行时 DLL 在 worktree 内 `.test-deploy/`,或用 `build-and-deploy.ps1` 部署后在部署目录跑。Expected: 退出码 0。

> **冒烟测试的盲区**:`-selftest` 是纯 AI 无头对局,AI 不弹对话框,**测不到 C1**。C1 的正确性靠 Task 5 的 registry 自检 + 手动 GUI 抽查覆盖。Task 1-4 的 `-selftest` 只验证「没把别的东西改坏」。

---

## 文件结构

| 文件 | 责任 | 本计划动作 |
|---|---|---|
| `src/core/skill.h` / `skill.cpp` | 技能基类 | Task 1 加描述符;Task 4 删 `getDialog` |
| `src/dialog/skill/skilldialogregistry.h` / `.cpp` | 据描述符造对话框的 registry | Task 1 新建 |
| `src/dialog/skill/skilldialogs.h` / `.cpp` | 12 个技能对话框类(从各 package 迁入) | Task 3 新建 |
| `src/core/lua-wrapper.h` / `.cpp` | Lua 技能包装 | Task 2 改 setter、删 `getDialog` |
| `src/package/*.{h,cpp}`、`src/scenario/challengedeveloper-scenario.cpp` | 63 处技能 | Task 2 删 `getDialog` 改 `setDialogInfo`;Task 3 迁出对话框类 |
| `src/ui/roomscene.cpp` | 游戏主场景(GUI,对话框消费侧) | Task 2 改调 registry |
| `src/main.cpp`、`src/selftest.h`/`.cpp` | CLI 入口 | Task 5 加 `-dialogcheck` |
| `swig/sanguosha.i` | SWIG 主接口 | Task 4 删 `getDialog` 绑定行 |
| `engine.pri` / `QSanguosha.pro` | 构建文件清单 | Task 1/3 调整 |

---

## Task 1:描述符 `SkillDialogInfo` + `SkillDialogRegistry` 骨架

加描述符机制与 registry,全部是**新增**,不动现有 `getDialog` 路径 —— 这一 Task 结束后行为完全不变,registry 还没人调用。

**Files:**
- Modify: `src/core/skill.h`、`src/core/skill.cpp`
- Create: `src/dialog/skill/skilldialogregistry.h`、`src/dialog/skill/skilldialogregistry.cpp`
- Modify: `QSanguosha.pro`

- [ ] **Step 1: `src/core/skill.h` 加 `SkillDialogInfo` 结构体**

在 `class Skill` 声明之前(`skill.h` 第 4 行 `class QDialog;` 之后)插入:

```cpp
// 纯数据,无任何 Qt GUI 依赖。引擎技能携带它描述「需要哪种对话框」,
// UI 层的 SkillDialogRegistry 据此造真正的对话框。
struct SkillDialogInfo
{
    QString type;   // "" = 无对话框;"guhuo"/"juguan"/"tiansuan" 等(见 registry)
    QString param;  // guhuo: flag 字符串;juguan/tiansuan: 逗号分隔列表;其余: 空
};
```

- [ ] **Step 2: `src/core/skill.h` 给 `Skill` 类加描述符成员与访问器**

`class Skill` 的 `public:` 区,在 `virtual QDialog *getDialog() const;`(第 39 行)**之后**加:

```cpp
    const SkillDialogInfo &dialogInfo() const;
```

`protected:` 区(原 `Frequency frequency;` 那一段)末尾加:

```cpp
    void setDialogInfo(const QString &type, const QString &param = QString());
    SkillDialogInfo m_dialogInfo;
```

> `virtual QDialog *getDialog() const;` 与 `class QDialog;` 前向声明本 Task **保留**,Task 4 才删 —— Task 1-3 期间新旧两套并存,各自可独立构建。

- [ ] **Step 3: `src/core/skill.cpp` 实现访问器与 setter**

在 `QDialog *Skill::getDialog() const`(第 280 行)那个函数**之后**加:

```cpp
const SkillDialogInfo &Skill::dialogInfo() const
{
    return m_dialogInfo;
}

void Skill::setDialogInfo(const QString &type, const QString &param)
{
    m_dialogInfo.type = type;
    m_dialogInfo.param = param;
}
```

- [ ] **Step 4: 创建 `src/dialog/skill/skilldialogregistry.h`**

```cpp
#ifndef _SKILL_DIALOG_REGISTRY_H
#define _SKILL_DIALOG_REGISTRY_H

class Skill;
class QDialog;

// UI 层。据 skill->dialogInfo() 的描述符造(或取缓存的)对话框。
// 描述符 type 为空 -> 返回 nullptr。是引擎技能与 QtWidgets 对话框之间唯一的桥。
class SkillDialogRegistry
{
public:
    static QDialog *dialogFor(const Skill *skill);
};

#endif
```

- [ ] **Step 5: 创建 `src/dialog/skill/skilldialogregistry.cpp`(Task 1 临时版)**

本 Task 对话框类还在各 package 头里,registry 暂时直接 include 那些 package 头;Task 3 把对话框迁出后会改成只 include `skilldialogs.h`。

```cpp
#include "skilldialogregistry.h"
#include "skill.h"

#include "wind.h"             // GuhuoDialog
#include "mobile.h"           // TiansuanDialog
#include "ol.h"               // JuguanDialog / ShefuDialog / YoulongDialog
#include "olwenwu.h"          // CaozhaoDialog
#include "yczh2016.h"         // TaoluanDialog
#include "yjcm2015.h"         // HuomoDialog
#include "mobile-strengthen.h"  // MobileJianyingDialog
#include "sp.h"               // WeidiDialog
#include "tenyear.h"          // PingjianDialog
#include "mountain.h"         // HuashenDialog

#include <QDialog>
#include <QHash>

QDialog *SkillDialogRegistry::dialogFor(const Skill *skill)
{
    if (skill == nullptr)
        return nullptr;

    const SkillDialogInfo &info = skill->dialogInfo();
    const QString &t = info.type;
    if (t.isEmpty())
        return nullptr;

    const QString &p = info.param;
    const QString name = skill->objectName();

    if (t == "guhuo")
        return GuhuoDialog::getInstance(name, p.contains("l"), p.contains("r"),
            !p.startsWith("!"), p.contains("s"), p.contains("d"), p.contains("u"));
    if (t == "juguan")
        return JuguanDialog::getInstance(name, p);
    if (t == "tiansuan")
        return TiansuanDialog::getInstance(name, p);
    if (t == "youlong")
        return YoulongDialog::getInstance(name);
    if (t == "shefu")
        return ShefuDialog::getInstance(name);
    if (t == "caozhao")
        return CaozhaoDialog::getInstance(name);
    if (t == "taoluan")
        return TaoluanDialog::getInstance(name);
    if (t == "mobilejianying")
        return MobileJianyingDialog::getInstance(name);
    if (t == "huomo")
        return HuomoDialog::getInstance();
    if (t == "weidi")
        return WeidiDialog::getInstance();
    if (t == "pingjian")
        return PingjianDialog::getInstance();
    if (t == "huashen") {
        // HuashenDialog 不按 objectName 索引(getInstance 无参形态);
        // 但原代码两个技能(huashen / olhuashen)各有独立的 static 实例,
        // 为保持「主 exe 行为零变化」,这里按 objectName 各缓存一个。
        static QHash<QString, QDialog *> cache;
        if (!cache.contains(name))
            cache.insert(name, new HuashenDialog);
        return cache.value(name);
    }

    qWarning("SkillDialogRegistry: unknown dialog type '%s' for skill '%s'",
        qPrintable(t), qPrintable(name));
    return nullptr;
}
```

> 说明:`guhuo` 分支的 6 个 bool 解码与 `lua-wrapper.cpp` 原 `getDialog` 完全一致(见调研结论 5);`!p.startsWith("!")` 对应 `play_only`。`HuomoDialog`/`WeidiDialog`/`PingjianDialog::getInstance()` 是无参单例,各自只有一个技能使用,直接返回单例即可。

- [ ] **Step 6: 把新文件加入 `QSanguosha.pro`**

`skilldialogregistry.{h,cpp}` 是 GUI 层(造 QtWidgets 对话框),只进主 exe,**不进** `engine.pri`。在 `QSanguosha.pro` 的 `SOURCES +=` 块(`src/dialog/serverdialogs.cpp \` 附近)加:

```
	src/dialog/skill/skilldialogregistry.cpp \
```

`HEADERS +=` 块(`src/dialog/serverdialogs.h \` 附近)加:

```
	src/dialog/skill/skilldialogregistry.h \
```

`QSanguosha.pro` 已有 `INCLUDEPATH += src/dialog`(第 160 行);新子目录 `src/dialog/skill/` 的头被 `#include "skilldialogregistry.h"` 这种裸名引用,需再加一行 `INCLUDEPATH`。在 `INCLUDEPATH += src/dialog` 之后加:

```
INCLUDEPATH += src/dialog/skill
```

- [ ] **Step 7: 构建验证**

```powershell
$env:Path = "F:\Qt\Qt5.14.2\5.14.2\mingw73_64\bin;F:\Qt\Qt5.14.2\Tools\mingw730_64\bin;" + $env:Path
cd F:\Projects\QSanguosha-v2\.claude\worktrees\trainer-p1-build-system\build_mingw
qmake ..\QSanguosha.pro -spec win32-g++ "CONFIG+=debug"
mingw32-make -j8 -f Makefile.Debug
```

Expected: 编译链接通过。`skilldialogregistry.cpp` 引用的 `GuhuoDialog::getInstance` 等签名若报错,用 Grep 在对应 package 头核对(本计划「调研结论 3」已列出各类位置)。

- [ ] **Step 8: 冒烟回归 + 提交**

```powershell
cd F:\Projects\QSanguosha-v2\.claude\worktrees\trainer-p1-build-system
.\build_mingw\debug\QSanguosha.exe -selftest 3
echo "exit code: $LASTEXITCODE"
```

Expected: 退出码 0。

```powershell
git add src/core/skill.h src/core/skill.cpp src/dialog/skill/skilldialogregistry.h src/dialog/skill/skilldialogregistry.cpp QSanguosha.pro
git commit -m "feat: 新增技能对话框描述符与 registry(getDialog 解耦准备)"
```

> 提交正文:为引擎 GUI 解耦 C1 做准备。技能基类新增纯数据描述符 `SkillDialogInfo`,UI 层新增 `SkillDialogRegistry` 据描述符造对话框。本提交纯新增,旧 `getDialog()` 路径不动,行为零变化。

---

## Task 2:全面切换到描述符 + registry

把 3 处核心 Lua 包装、63 处 package/scenario 技能、`roomscene` 4 处消费点一次性切到描述符 + registry,并删掉所有 `getDialog` override。本 Task 后引擎技能(C++ 与 Lua)不再有 `getDialog` 实现,`roomscene` 改走 registry。对话框类**仍在**各 package 头里(Task 3 才迁出),所以 `package/*.h` 此时还不是 widget-free,但 `package/*.cpp` 与 `lua-wrapper.{h,cpp}` 已不再引用对话框类。

> **本 Task 内部有一段「都改完才能编过」的窗口**:删了 getDialog override、`roomscene` 改了 registry —— 这些必须全部落地后再构建。中途不构建是预期的。Task 末尾统一构建 + 回归 + 提交。

**Files:**
- Modify: `src/core/lua-wrapper.h`、`src/core/lua-wrapper.cpp`
- Modify: 下方对照表列出的 22 个 package/scenario 源文件
- Modify: `src/ui/roomscene.cpp`

### Step 1: Lua 侧 —— `lua-wrapper.h`

`LuaTriggerSkill` 类:

1. 删第 50 行 `QDialog *getDialog() const;`。
2. 把三个 setter(第 33-44 行)改为填描述符:

```cpp
    inline void setGuhuoDialog(const QString &type)
    {
        setDialogInfo("guhuo", type);
    }
    inline void setJuguanDialog(const QString &type)
    {
        setDialogInfo("juguan", type);
    }
    inline void setTiansuanDialog(const QString &type)
    {
        setDialogInfo("tiansuan", type);
    }
```

3. 删 `protected:` 区第 67-69 行三个冗余字段:

```cpp
    QString guhuo_type;
    QString juguan_type;
    QString tiansuan_type;
```

`LuaViewAsSkill` 类做同样三处改动:删第 173 行 `QDialog *getDialog() const;`;把第 144-155 行三个 setter 改成上面同样的 `setDialogInfo(...)` 形式;删 `private:` 区第 175-177 行三个字段。

> `setDialogInfo` 是 `Skill` 的 `protected` 成员,`LuaTriggerSkill`/`LuaViewAsSkill` 是其子类,可直接调用。

### Step 2: Lua 侧 —— `lua-wrapper.cpp`

1. 删 `QDialog *LuaTriggerSkill::getDialog() const { ... }` 整个函数(第 28-39 行)。
2. 删 `QDialog *LuaViewAsSkill::getDialog() const { ... }` 整个函数(第 65-76 行)。
3. 删顶部第 3-5 行的 include —— 它们只为上面两个 `getDialog` 引入对话框类:

```cpp
#include "wind.h"
#include "mobile.h"
#include "ol.h"
```

> 删 include 后构建若报 `lua-wrapper.cpp` 里其它符号未定义,说明该文件还用了这三个头的别的东西 —— 那就只补回缺的那个头。但预期:这三个头此前**只**为 `getDialog` 服务,删干净后 `lua-wrapper.cpp` 即 widget-free。

### Step 3: 63 处 package/scenario 技能迁移

对下方对照表的**每一行**:

1. 用 Read 打开文件、定位 `getDialog() const` 那一行,删掉**整个** `getDialog` override(从 `QDialog *getDialog() const` 到其闭合 `}`,通常 3-5 行)。
2. 找到该技能类的**构造函数**,在构造函数体内(或初始化列表之后的 `{` 内)加一行表中的 `setDialogInfo(...)`。
   - 构造函数形如 `ClassName() : BaseSkill("objname") { ... }`;若构造函数原本是空体 `{ }`,就把 `setDialogInfo` 写进去。
   - 参数化技能(`Jinzhi`/`JingongSkill`)构造函数带 `name` 参数 —— `setDialogInfo` 的两个实参都是常量,照表写即可。
   - `MobileJianying` 的 objectName 由构造函数体内 `setObjectName("mobilejianying")` 设定 —— `setDialogInfo` 只存 type/param、不读 objectName,放构造函数体内任意位置都行。
3. **同一文件有多处时,从文件末尾往前改**(或每改一处重新 Grep `getDialog` 定位)—— 删代码会使后面的行号前移。

下表行号是**改动前**的 `getDialog() const` 行。`新增 setDialogInfo` 列即要写进构造函数的那一行。所有缓存 key 经核实恒等于 objectName,故表中不再单列(registry 自动用 `objectName()`)。

#### 迁移对照表(63 处)

| 文件 | getDialog 行 | 技能类 | 旧 `getDialog` 返回 | 新增 `setDialogInfo` |
|---|---|---|---|---|
| `wind.cpp` | 1274 | Guhuo | `GuhuoDialog::getInstance("guhuo")` | `setDialogInfo("guhuo", "lr");` |
| `wind.cpp` | 1894 | NosGuhuo | `GuhuoDialog::getInstance("nosguhuo")` | `setDialogInfo("guhuo", "lr");` |
| `doudizhu.cpp` | 2041 | Jiejiu | `GuhuoDialog::getInstance(objectName(), true, false)` | `setDialogInfo("guhuo", "l");` |
| `dream.cpp` | 496 | IfYinglve | `JuguanDialog::getInstance(objectName(), "fire_slash,fire_attack")` | `setDialogInfo("juguan", "fire_slash,fire_attack");` |
| `maotu.cpp` | 360 | MTJieli | `TiansuanDialog::getInstance("mtjieli")` | `setDialogInfo("tiansuan", "");` |
| `maotu.cpp` | 2360 | MTZhihe | `GuhuoDialog::getInstance("mtzhihe", true, true, true)` | `setDialogInfo("guhuo", "lr");` |
| `maotu.cpp` | 2586 | MTJishi | `TiansuanDialog::getInstance("mtjishi", "hp,maxhp")` | `setDialogInfo("tiansuan", "hp,maxhp");` |
| `maotu.cpp` | 2726 | MTYitao | `TiansuanDialog::getInstance("mtyitao", "hp,maxhp")` | `setDialogInfo("tiansuan", "hp,maxhp");` |
| `mobile.cpp` | 943 | CsTaoluan | `GuhuoDialog::getInstance(objectName(), true, true)` | `setDialogInfo("guhuo", "lr");` |
| `mobile.cpp` | 2865 | Weizhuang | `JuguanDialog::getInstance(objectName(), "slash,jink,peach,analeptic")` | `setDialogInfo("juguan", "slash,jink,peach,analeptic");` |
| `mobile.cpp` | 8658 | Tiansuan | `TiansuanDialog::getInstance(objectName(), "0,1,2,3,4")` | `setDialogInfo("tiansuan", "0,1,2,3,4");` |
| `mobile.cpp` | 10509 | Yizan | `GuhuoDialog::getInstance(objectName(), true, false)` | `setDialogInfo("guhuo", "l");` |
| `mobile.cpp` | 11713 | SecondZhanyi | `GuhuoDialog::getInstance("secondzhanyi", true, false)` | `setDialogInfo("guhuo", "l");` |
| `mobile.cpp` | 12701 | jiaohua | `TiansuanDialog::getInstance("jiaohua", "basic,trick,equip")` | `setDialogInfo("tiansuan", "basic,trick,equip");` |
| `mobile.cpp` | 19330 | Daozhuan | `GuhuoDialog::getInstance(objectName(), true, false)` | `setDialogInfo("guhuo", "l");` |
| `mobile-strengthen.cpp` | 3968 | MobileJianying | `MobileJianyingDialog::getInstance("mobilejianying")` | `setDialogInfo("mobilejianying", "");` |
| `mobileshiji.cpp` | 1218 | MobileZhiMiewu | `GuhuoDialog::getInstance("mobilezhimiewu", true, true, true, false, true)` | `setDialogInfo("guhuo", "lrd");` |
| `mountain.cpp` | 1256 | Huashen | `new HuashenDialog`(static 缓存) | `setDialogInfo("huashen", "");` |
| `ol.cpp` | 1700 | Youlong | `YoulongDialog::getInstance("youlong")` | `setDialogInfo("youlong", "");` |
| `ol.cpp` | 2029 | Jinzhi | `GuhuoDialog::getInstance(skill_name, true, false)` | `setDialogInfo("guhuo", "l");` |
| `ol.cpp` | 11016 | Shefu | `ShefuDialog::getInstance(objectName())` | `setDialogInfo("shefu", "");` |
| `ol.cpp` | 12040 | Juguan | `JuguanDialog::getInstance(objectName(), "slash,duel")` | `setDialogInfo("juguan", "slash,duel");` |
| `ol.cpp` | 21496 | Leiluan | `GuhuoDialog::getInstance(objectName(), true, false)` | `setDialogInfo("guhuo", "l");` |
| `ol.cpp` | 23845 | Jueya | `GuhuoDialog::getInstance(objectName(), true, false)` | `setDialogInfo("guhuo", "l");` |
| `ol.cpp` | 25248 | Lucun | `GuhuoDialog::getInstance(objectName(), true, true)` | `setDialogInfo("guhuo", "lr");` |
| `ol.cpp` | 27903 | Huanpei | `GuhuoDialog::getInstance(objectName(), true, false)` | `setDialogInfo("guhuo", "l");` |
| `ol.cpp` | 28078 | Fuzhai | `JuguanDialog::getInstance(objectName(), "collateral,ex_nihilo")` | `setDialogInfo("juguan", "collateral,ex_nihilo");` |
| `ol.cpp` | 28583 | OLJinjin | `GuhuoDialog::getInstance(objectName(), false, true)` | `setDialogInfo("guhuo", "r");` |
| `ol-strengthen.cpp` | 1014 | OLGuhuo | `GuhuoDialog::getInstance("olguhuo")` | `setDialogInfo("guhuo", "lr");` |
| `ol-strengthen.cpp` | 2519 | OLHuashen | `new HuashenDialog`(static 缓存) | `setDialogInfo("huashen", "");` |
| `olwenwu.cpp` | 925 | Caozhao | `CaozhaoDialog::getInstance("caozhao")` | `setDialogInfo("caozhao", "");` |
| `olwenwu.cpp` | 3404 | JinBingxin | `GuhuoDialog::getInstance("jinbingxin", true, false)` | `setDialogInfo("guhuo", "l");` |
| `sp.cpp` | 349 | Weidi | `WeidiDialog::getInstance()` | `setDialogInfo("weidi", "");` |
| `sp.cpp` | 1891 | Zhanyi | `GuhuoDialog::getInstance("zhanyi", true, false)` | `setDialogInfo("guhuo", "l");` |
| `tenyear.cpp` | 5124 | Saying | `JuguanDialog::getInstance("saying", "slash,peach,analeptic")` | `setDialogInfo("juguan", "slash,peach,analeptic");` |
| `tenyear.cpp` | 8752 | Zhenyu | `GuhuoDialog::getInstance(objectName(), true, false)` | `setDialogInfo("guhuo", "l");` |
| `tenyear.cpp` | 9489 | Lingshu | `GuhuoDialog::getInstance(objectName(), true, false)` | `setDialogInfo("guhuo", "l");` |
| `tenyear.cpp` | 10274 | Liexiang | `TiansuanDialog::getInstance(objectName(), "1,2,3,4,5")` | `setDialogInfo("tiansuan", "1,2,3,4,5");` |
| `tenyear-strengthen.cpp` | 6036 | TenyearJiaozhao | `TiansuanDialog::getInstance("tenyearjiaozhao")` | `setDialogInfo("tiansuan", "");` |
| `tenyear2.cpp` | 2264 | Pingjian | `PingjianDialog::getInstance()` | `setDialogInfo("pingjian", "");` |
| `tenyear2.cpp` | 3283 | TenyearGue | `GuhuoDialog::getInstance("tenyeargue", true, false)` | `setDialogInfo("guhuo", "l");` |
| `tenyear2.cpp` | 3655 | TenyearQuanjian | `TiansuanDialog::getInstance("tenyearquanjian", "damage,card")` | `setDialogInfo("tiansuan", "damage,card");` |
| `tenyear2.cpp` | 5876 | Dunshi | `GuhuoDialog::getInstance("dunshi", true, false)` | `setDialogInfo("guhuo", "l");` |
| `tenyear2.cpp` | 8888 | Fuping | `GuhuoDialog::getInstance(objectName(), true, true, true, true, true, true)` | `setDialogInfo("guhuo", "lrsdu");` |
| `tenyear2.cpp` | 13131 | Jiusi | `GuhuoDialog::getInstance("jiusi", true, false)` | `setDialogInfo("guhuo", "l");` |
| `tenyear2.cpp` | 14667 | SpMouzhu | `TiansuanDialog::getInstance("spmouzhu", "distance,hp")` | `setDialogInfo("tiansuan", "distance,hp");` |
| `tenyear2.cpp` | 17835 | JingongSkill | `GuhuoDialog::getInstance(name, false, true, true, false, true)` | `setDialogInfo("guhuo", "rd");` |
| `tenyear2.cpp` | 20494 | TenyearHuace | `GuhuoDialog::getInstance("tenyearhuace", false)` | `setDialogInfo("guhuo", "r");` |
| `tenyear2.cpp` | 22576 | Fengyan | `TiansuanDialog::getInstance("fengyan", "hp,hand")` | `setDialogInfo("tiansuan", "hp,hand");` |
| `tenyear2.cpp` | 23480 | Miaoxian | `GuhuoDialog::getInstance("miaoxian", false)` | `setDialogInfo("guhuo", "r");` |
| `tenyear2.cpp` | 26172 | Fengying | `GuhuoDialog::getInstance(objectName(), true, true, true, false, false, true)` | `setDialogInfo("guhuo", "lru");` |
| `tenyear2.cpp` | 28967 | Fuhui | `GuhuoDialog::getInstance(objectName(), true, true)` | `setDialogInfo("guhuo", "lr");` |
| `tenyear2.cpp` | 32317 | Zangmao | `TiansuanDialog::getInstance(objectName(), "1,2,3")` | `setDialogInfo("tiansuan", "1,2,3");` |
| `yczh2016.cpp` | 1189 | Taoluan | `TaoluanDialog::getInstance("taoluan")` | `setDialogInfo("taoluan", "");` |
| `yczh2016.cpp` | 1306 | TenyearTaoluan | `TaoluanDialog::getInstance("tenyeartaoluan")` | `setDialogInfo("taoluan", "");` |
| `yingbian.cpp` | 198 | WuxinghelingshanSkill | `GuhuoDialog::getInstance("wuxinghelingshan", true, false)` | `setDialogInfo("guhuo", "l");` |
| `yinhu.cpp` | 3294 | YHYuren | `GuhuoDialog::getInstance("yhyuren", true, false)` | `setDialogInfo("guhuo", "l");` |
| `yjcm.cpp` | 1291 | OLSanyao | `TiansuanDialog::getInstance("olsanyao")` | `setDialogInfo("tiansuan", "");` |
| `yjcm2012.cpp` | 142 | Qice | `GuhuoDialog::getInstance("qice", false)` | `setDialogInfo("guhuo", "r");` |
| `yjcm2015.cpp` | 851 | Zhenshan | `GuhuoDialog::getInstance("zhenshan", true, false)` | `setDialogInfo("guhuo", "l");` |
| `yjcm2015.cpp` | 1547 | Huomo | `HuomoDialog::getInstance()` | `setDialogInfo("huomo", "");` |
| `challengedeveloper-scenario.cpp` | 420 | DevLvedongVs | `GuhuoDialog::getInstance("dev_lvedong", true, false)` | `setDialogInfo("guhuo", "l");` |
| `challengedeveloper-scenario.cpp` | 2981 | DevTumou | `GuhuoDialog::getInstance("dev_tumou", false, true)` | `setDialogInfo("guhuo", "r");` |

> flag 字符串怎么来的(自查用):`GuhuoDialog::getInstance(name, left, right, play_only, slash, delayed, update)`,默认 `left=right=play_only=true`,其余 false。`l`/`r`/`s`/`d`/`u` 对应 left/right/slash/delayed/update 为 true;`play_only` 为 false 时加 `!` 前缀(本表 63 处无一处 `play_only=false`)。例:`getInstance(obj,true,false)` → left=true,right=false → `"l"`;裸 `getInstance("guhuo")` → 全默认 → `"lr"`。

### Step 4: `roomscene.cpp` 4 处消费点改调 registry

`src/ui/roomscene.cpp` 顶部 include 区加:

```cpp
#include "skilldialogregistry.h"
```

四处改动(行号为改动前):

1. 第 2398 行:
   ```cpp
   QDialog*dialog = skill->getDialog();
   ```
   改为:
   ```cpp
   QDialog*dialog = SkillDialogRegistry::dialogFor(skill);
   ```

2. 第 2773 行:
   ```cpp
   QDialog*dialog = button->getSkill()->getDialog();
   ```
   改为:
   ```cpp
   QDialog*dialog = SkillDialogRegistry::dialogFor(button->getSkill());
   ```

3. 第 2852 行:与第 2 处完全相同的语句,同样改为 `SkillDialogRegistry::dialogFor(button->getSkill())`。

4. 第 3074 行:
   ```cpp
   } else if(skill->inherits("OneCardViewAsSkill")&&Config.EnableIntellectualSelection&&!skill->getDialog())
   ```
   把 `!skill->getDialog()` 改为 `!SkillDialogRegistry::dialogFor(skill)`。

> 第 2405 行的 `if(dialog->objectName()=="qice")` **不动** —— registry 用 `skill->objectName()` 造 `GuhuoDialog`,对话框 objectName 仍是 `"qice"`,分支照常成立。

### Step 5: 构建验证

```powershell
$env:Path = "F:\Qt\Qt5.14.2\5.14.2\mingw73_64\bin;F:\Qt\Qt5.14.2\Tools\mingw730_64\bin;" + $env:Path
cd F:\Projects\QSanguosha-v2\.claude\worktrees\trainer-p1-build-system\build_mingw
mingw32-make -j8 -f Makefile.Debug
```

Expected: 编译链接通过。常见报错:
- 某 package `.cpp` 报 `GuhuoDialog`/`TiansuanDialog` 等未声明 —— 说明该文件还有**没改到**的 `getDialog` override 或别处用到对话框类。用 Grep 在该文件搜 `getDialog`,对照表逐处核对;若是 getDialog 之外的引用,记下来交 Task 3 处理(对话框迁出时一并看)。
- `setDialogInfo` 未声明 —— 确认 Task 1 的 `skill.h` 改动已在;package 文件经 `standard.h` 间接 include `skill.h`,应已可见。
- `lua-wrapper.cpp` 报符号未定义 —— 见 Step 2 的说明,补回最小必要头。

### Step 6: 引擎侧不再引用对话框类的抽查

```
Grep pattern='getDialog' path=src/package
Grep pattern='getDialog' path=src/scenario
Grep pattern='getDialog' path=src/core
```

Expected:`src/package`、`src/scenario`、`src/core` 三处 `getDialog` **全部无结果**(`tenyear2.cpp:17722` 那处注释掉的也建议顺手删掉注释块,使结果干净)。仍有命中说明对照表漏了行,补改。

### Step 7: 冒烟回归 + 提交

```powershell
cd F:\Projects\QSanguosha-v2\.claude\worktrees\trainer-p1-build-system
.\build_mingw\debug\QSanguosha.exe -selftest 3
echo "exit code: $LASTEXITCODE"
```

Expected: 退出码 0。

```powershell
git add src/core/lua-wrapper.h src/core/lua-wrapper.cpp src/ui/roomscene.cpp src/package src/scenario/challengedeveloper-scenario.cpp
git commit -m "refactor: 技能对话框改用描述符,roomscene 改走 registry"
```

> 提交正文:删掉 Lua 包装与 63 处 package/scenario 技能的 `getDialog()` override,改为构造时填 `SkillDialogInfo` 描述符;`roomscene` 的 4 处消费点改调 `SkillDialogRegistry::dialogFor()`。引擎技能代码不再引用 QtWidgets 对话框类。对话框类本身下个提交迁出 package 头。SWIG 的 `setGuhuoDialog` 等 setter 名与签名不变,`lua/` 脚本无需改动。

---

## Task 3:12 个对话框类迁出 package → `src/dialog/skill/skilldialogs.{h,cpp}`

把对话框类的**声明 + 实现**从各 package 的 `.h`/`.cpp` 整体搬到新建的 `src/dialog/skill/skilldialogs.{h,cpp}`。本 Task 后 `package/*.h` 不再声明 QDialog 子类,`package/*` 即 widget-free。

> spec §3.6 提到 `HuashenDialog` 异类、原计划「留在 `src/dialog/` 紧邻 `GeneralOverview`」。实际它当前在 `mountain.h/.cpp`,本计划把它与其余 11 个一并放进 `src/dialog/skill/skilldialogs.{h,cpp}`(仍在 `src/dialog/` 下,且 registry 已对 `huashen` type 单独分支处理,不强行归一)—— 比单开一个一类一文件更省事,与 spec 意图不冲突。

**Files:**
- Create: `src/dialog/skill/skilldialogs.h`、`src/dialog/skill/skilldialogs.cpp`
- Modify: `src/package/wind.{h,cpp}`、`mobile.{h,cpp}`、`ol.{h,cpp}`、`olwenwu.{h,cpp}`、`yczh2016.{h,cpp}`、`yjcm2015.{h,cpp}`、`mobile-strengthen.{h,cpp}`、`sp.{h,cpp}`、`tenyear.{h,cpp}`、`mountain.{h,cpp}`
- Modify: `src/dialog/skill/skilldialogregistry.cpp`、`QSanguosha.pro`

- [ ] **Step 1: 创建 `src/dialog/skill/skilldialogs.h`**

新建文件,框架如下;12 个类的**声明**从各 package 头逐字搬入(顺序很重要 —— 基类 `GuhuoDialog` 必须在 6 个子类之前):

```cpp
#ifndef _SKILL_DIALOGS_H
#define _SKILL_DIALOGS_H

#include "generaloverview.h"   // HuashenDialog 的基类

#include <QDialog>

class QAbstractButton;
class QRadioButton;

// ↓ 基类,必须最先。从 wind.h 第 56 行起的 class GuhuoDialog { ... }; 逐字搬入。
//   class GuhuoDialog : public QDialog { ... };

// ↓ GuhuoDialog 的 6 个子类。从各 package 头逐字搬入:
//   class TaoluanDialog : public GuhuoDialog { ... };   (原 yczh2016.h)
//   class HuomoDialog : public GuhuoDialog { ... };     (原 yjcm2015.h)
//   class MobileJianyingDialog : public GuhuoDialog { ... };  (原 mobile-strengthen.h)
//   class YoulongDialog : public GuhuoDialog { ... };   (原 ol.h)
//   class ShefuDialog : public GuhuoDialog { ... };     (原 ol.h)
//   class CaozhaoDialog : public GuhuoDialog { ... };   (原 olwenwu.h)

// ↓ 直接继承 QDialog 的 3 个:
//   class TiansuanDialog : public QDialog { ... };      (原 mobile.h)
//   class JuguanDialog : public QDialog { ... };        (原 ol.h)
//   class WeidiDialog : public QDialog { ... };         (原 sp.h)
//   class PingjianDialog : public QDialog { ... };      (原 tenyear.h)

// ↓ 继承 GeneralOverview 的异类:
//   class HuashenDialog : public GeneralOverview { ... };  (原 mountain.h)

#endif
```

逐个用 Read 读出各 package 头里对话框类声明的行范围,原样粘进上面对应注释处。各类声明的起始行(调研已确认):`wind.h:56`、`mobile.h:287`、`ol.h:336`(Shefu)/`380`(Juguan)/`715`(Youlong)、`olwenwu.h:53`、`yczh2016.h:120`、`yjcm2015.h:91`、`mobile-strengthen.h:315`、`sp.h:68`、`tenyear.h:715`、`mountain.h:74`。每个类声明从 `class XxxDialog` 到其闭合 `};`。

- [ ] **Step 2: 从各 package 头删除对话框类声明**

对 Step 1 列出的每个 package 头,删掉刚搬走的那段 `class XxxDialog { ... };`。删完后,检查该头是否还为对话框类引入过 `<QDialog>` / `<QtWidgets>` 之类 include —— 若有且不再被其它声明需要,一并删掉(package 头能 widget-free 是本 Task 的目的)。`ol.h` 删掉三个对话框类后,若原本为它们 `#include "wind.h"`(取 `GuhuoDialog` 基类),该 include 也可删。

> 不确定某 include 是否还需要时,保守起见先留着,Task 末尾构建 + Task 5 的 `Grep QtWidgets` 验收会暴露遗漏;但目标是 `package/*.h` 全部 widget-free。

- [ ] **Step 3: 创建 `src/dialog/skill/skilldialogs.cpp`**

新建文件。内容 = 把 12 个对话框类的**所有成员函数实现**从各 package `.cpp` 搬过来。

1. `skilldialogs.cpp` 顶部:
   ```cpp
   #include "skilldialogs.h"
   ```
   其余 include 在构建报错时按需补(见 Step 6)。预计需要:`engine.h`、`skin-bank.h`、`card.h`、`clientplayer.h`、`settings.h` 等 —— 这些是各对话框实现原本在 package `.cpp` 里就依赖的。

2. 逐个对话框类,在其原 package `.cpp` 里用 Grep 搜 `XxxDialog::` 定位所有成员函数实现(构造函数、`getInstance`、`popup`、`selectCard`/`selectChoice`/`selectSkill`、`isButtonEnabled` 等),**整段剪切**到 `skilldialogs.cpp`。要搬的类与源文件:
   - `GuhuoDialog::` —— `wind.cpp`
   - `TiansuanDialog::` —— `mobile.cpp`
   - `JuguanDialog::`、`ShefuDialog::`、`YoulongDialog::` —— `ol.cpp`
   - `CaozhaoDialog::` —— `olwenwu.cpp`
   - `TaoluanDialog::` —— `yczh2016.cpp`
   - `HuomoDialog::` —— `yjcm2015.cpp`
   - `MobileJianyingDialog::` —— `mobile-strengthen.cpp`
   - `WeidiDialog::` —— `sp.cpp`
   - `PingjianDialog::` —— `tenyear.cpp`
   - `HuashenDialog::` —— `mountain.cpp`

> 注意:只搬对话框类的成员函数。各 package `.cpp` 里技能、卡牌、Package 注册等代码**保留不动**。

- [ ] **Step 4: 修各 package `.cpp` 搬空后的 include**

对话框实现搬走后,某些 package `.cpp` 可能不再需要为对话框引入的 include。保守做法同 Plan A Task 5:先不删,Step 6 构建通过后,逐个把可疑 include 注释掉重编,能过即删。重点是确认 package `.cpp` 不再 `#include` 任何 QtWidgets 头。

- [ ] **Step 5: `skilldialogregistry.cpp` 改 include**

Task 1 Step 5 里 registry 临时 include 了 10 个 package 头。现在对话框类都在 `skilldialogs.h` 了,把那 10 行 package 头 include 整体替换为一行:

```cpp
#include "skilldialogs.h"
```

(`#include "skill.h"`、`<QDialog>`、`<QHash>` 保留。)

- [ ] **Step 6: 把 `skilldialogs.{h,cpp}` 加入 `QSanguosha.pro`**

`skilldialogs.{h,cpp}` 是 GUI,只进主 exe。`QSanguosha.pro` 的 `SOURCES +=` 块加 `src/dialog/skill/skilldialogs.cpp \`;`HEADERS +=` 块加 `src/dialog/skill/skilldialogs.h \`。

- [ ] **Step 7: 构建验证**

```powershell
$env:Path = "F:\Qt\Qt5.14.2\5.14.2\mingw73_64\bin;F:\Qt\Qt5.14.2\Tools\mingw730_64\bin;" + $env:Path
cd F:\Projects\QSanguosha-v2\.claude\worktrees\trainer-p1-build-system\build_mingw
qmake ..\QSanguosha.pro -spec win32-g++ "CONFIG+=debug"
mingw32-make -j8 -f Makefile.Debug
```

Expected: 编译链接通过。常见报错:
- `skilldialogs.cpp` 报某符号未定义 —— Step 3 顶部 include 不全,按报错补(`engine.h`/`skin-bank.h` 等)。
- 某对话框成员函数 `undefined reference` —— Step 3 漏搬了该函数,回原 package `.cpp` 用 Grep 找补。
- 某对话框成员函数 `multiple definition` —— Step 3 搬运时原 package `.cpp` 没删干净,删掉残留。
- 某 package `.cpp` 报对话框类未声明 —— 说明它在 getDialog 之外还引用了对话框类(Task 2 Step 5 可能已记录过);给该 `.cpp` 加 `#include "skilldialogs.h"`(它是 GUI-only 的 package 文件路径才行 —— 若是引擎必须 widget-free 的代码引用了对话框类,需进一步排查,但调研未发现此种情况)。

- [ ] **Step 8: 冒烟回归 + GUI 抽查 + 提交**

```powershell
cd F:\Projects\QSanguosha-v2\.claude\worktrees\trainer-p1-build-system
.\build_mingw\debug\QSanguosha.exe -selftest 3
echo "exit code: $LASTEXITCODE"
```

Expected: 退出码 0。

GUI 抽查(本 Task 搬动了对话框实现):手动启动 `QSanguosha.exe`,开一局单机、选一个带蛊惑类技能的武将(如标准包于吉「蛊惑」),确认点技能时对话框正常弹出、能选牌。

```powershell
git add src/dialog/skill/skilldialogs.h src/dialog/skill/skilldialogs.cpp src/dialog/skill/skilldialogregistry.cpp QSanguosha.pro src/package src/scenario
git commit -m "refactor: 技能对话框类迁出 package 到 src/dialog/skill"
```

> 提交正文:`GuhuoDialog` 等 12 个 QDialog 子类原本散落在各扩展包的 `.h`/`.cpp` 里,include 这些 package 头的引擎代码被迫拖入 QtWidgets。本提交把它们整体迁到新建的 `src/dialog/skill/skilldialogs.{h,cpp}`(GUI 层,仅主 exe),`package/*` 自此不再链 QtWidgets。

---

## Task 4:删 `Skill::getDialog()` 基类 + SWIG 绑定

`getDialog` 已无任何 override、无任何调用方,删掉基类声明/实现与 SWIG 绑定,彻底收尾。

**Files:**
- Modify: `src/core/skill.h`、`src/core/skill.cpp`、`swig/sanguosha.i`

- [ ] **Step 1: 确认 `getDialog` 已无引用**

```
Grep pattern='getDialog' path=src
Grep pattern='getDialog' path=lua
```

Expected:`src` 下只剩 `skill.h` 的声明、`skill.cpp` 的实现两处;`lua/` 下无结果(若 `lua/` 有 `:getDialog()` 调用,需先确认那段 Lua 逻辑 —— 调研预期为空)。

- [ ] **Step 2: `src/core/skill.h` 删 `getDialog` 与 `QDialog` 前向声明**

- 删第 39 行 `virtual QDialog *getDialog() const;`。
- 删第 4 行 `class QDialog;`(它只为 `getDialog` 的返回类型存在;`SkillDialogInfo` 不依赖 `QDialog`)。

- [ ] **Step 3: `src/core/skill.cpp` 删 `getDialog` 实现**

删整个函数:
```cpp
QDialog *Skill::getDialog() const
{
    return nullptr;
}
```
(`dialogInfo()` / `setDialogInfo()` 的实现保留。)

- [ ] **Step 4: `swig/sanguosha.i` 删 `getDialog` 绑定**

删第 1328 行:
```cpp
	virtual QDialog*getDialog() const;
```

- [ ] **Step 5: 构建验证(改了 `.i`,需 qmake 重生成 wrapper)**

```powershell
$env:Path = "F:\Qt\Qt5.14.2\5.14.2\mingw73_64\bin;F:\Qt\Qt5.14.2\Tools\mingw730_64\bin;" + $env:Path
cd F:\Projects\QSanguosha-v2\.claude\worktrees\trainer-p1-build-system\build_mingw
qmake ..\QSanguosha.pro -spec win32-g++ "CONFIG+=debug"
mingw32-make -j8 -f Makefile.Debug
```

Expected: 编译链接通过(`swig` 会重生成 `sanguosha_wrap.cxx`)。若 wrapper 仍报 `getDialog` —— 确认 `.i` 改动已存、qmake 已重跑触发 swig。

- [ ] **Step 6: 冒烟回归 + 提交**

```powershell
cd F:\Projects\QSanguosha-v2\.claude\worktrees\trainer-p1-build-system
.\build_mingw\debug\QSanguosha.exe -selftest 3
echo "exit code: $LASTEXITCODE"
```

Expected: 退出码 0。

```powershell
git add src/core/skill.h src/core/skill.cpp swig/sanguosha.i
git commit -m "refactor: 删除已无用的 Skill::getDialog 虚函数及 SWIG 绑定"
```

---

## Task 5:registry 自检 `-dialogcheck` + 手动 GUI 抽查

冒烟测试是纯 AI 局、够不到对话框,C1 的正确性靠本 Task 覆盖。

> **与 spec §10.3 的偏差**:spec 设想自检「挂在 `-selftest` 内」。但 `-selftest` 跑在 `QCoreApplication` 下,而 `QDialog` 是 `QWidget`、构造 `QWidget` 前必须先有 `QApplication`,否则 Qt 致命报错。故自检不能塞进 `-selftest`,改为**独立 CLI 模式 `-dialogcheck`**,用 `QApplication`。两者都是自检,只是一个无头跑对局、一个需要 GUI 环境造对话框。

**Files:**
- Modify: `src/selftest.h`、`src/selftest.cpp`、`src/main.cpp`

- [ ] **Step 1: `src/selftest.h` 加自检入口声明**

在 `runSelfTest` 声明之后加:

```cpp
// 遍历所有带非空 dialogInfo() 的技能,逐个走 SkillDialogRegistry::dialogFor(),
// 断言返回非空。覆盖 63 处 getDialog 迁移。需 QApplication(造 QDialog)。
// 返回进程退出码:0 = 全过;非 0 = 有技能造对话框失败。
int runDialogCheck();
```

- [ ] **Step 2: `src/selftest.cpp` 实现 `runDialogCheck`**

在文件末尾加。需要先确定「枚举所有技能」的 API:用 Grep 在 `src/core/engine.h` 找(如 `getSkill(const QString &)` 以及是否有「列出所有技能名」的接口)。

- 若 `Engine` 已有「取全部技能」的 public 接口(如 `getSkillNames()` + `getSkill()`),直接用。
- 若没有,在 `src/core/engine.h`/`engine.cpp` 加一个:
  ```cpp
  // engine.h,Engine 类 public 区
  QList<const Skill *> getAllSkills() const;
  ```
  ```cpp
  // engine.cpp —— skills 是 Engine 内部 QHash<QString, const Skill *>
  QList<const Skill *> Engine::getAllSkills() const
  {
      return skills.values();
  }
  ```
  (`skills` 容器的确切名字/类型以 `engine.cpp` 实际为准,用 Grep 核对。)

`runDialogCheck` 实现:

```cpp
#include "skilldialogregistry.h"
#include "skill.h"
// ... 已有的 engine.h 等

int runDialogCheck()
{
    int total = 0, failed = 0;
    foreach (const Skill *skill, Sanguosha->getAllSkills()) {
        if (skill->dialogInfo().type.isEmpty())
            continue;
        total++;
        QDialog *dialog = SkillDialogRegistry::dialogFor(skill);
        if (dialog == nullptr) {
            fprintf(stderr, "[dialogcheck] FAIL skill='%s' type='%s' -> nullptr\n",
                qPrintable(skill->objectName()),
                qPrintable(skill->dialogInfo().type));
            failed++;
        } else {
            fprintf(stdout, "[dialogcheck] ok   skill='%s' type='%s'\n",
                qPrintable(skill->objectName()),
                qPrintable(skill->dialogInfo().type));
        }
    }
    fprintf(stdout, "[dialogcheck] %d skills with dialog, %d failed\n", total, failed);
    return failed == 0 ? 0 : 1;
}
```

> `selftest.cpp` 顶部已 include `engine.h` 等;补 `skilldialogregistry.h`、`skill.h`。`Sanguosha` 是全局 `Engine *`。

- [ ] **Step 3: `src/main.cpp` 加 `-dialogcheck` 分支**

在 `-selftest` 分支之后加。`-dialogcheck` 要造 `QDialog`,故用 `QApplication`(不是 `QCoreApplication`):

```cpp
    } else if (argc > 1 && strcmp(argv[1], "-dialogcheck") == 0) {
        new QApplication(argc, argv);
        Sanguosha = new Engine;
        Config.init();
        return runDialogCheck();
    } else
```

(接原有的 `else new QApplication(...)`。`#include "selftest.h"` Plan A 已加。)

- [ ] **Step 4: 构建并跑自检**

```powershell
$env:Path = "F:\Qt\Qt5.14.2\5.14.2\mingw73_64\bin;F:\Qt\Qt5.14.2\Tools\mingw730_64\bin;" + $env:Path
cd F:\Projects\QSanguosha-v2\.claude\worktrees\trainer-p1-build-system\build_mingw
mingw32-make -j8 -f Makefile.Debug
```

```powershell
cd F:\Projects\QSanguosha-v2\.claude\worktrees\trainer-p1-build-system
.\build_mingw\debug\QSanguosha.exe -dialogcheck
echo "exit code: $LASTEXITCODE"
```

Expected:打印每个带对话框的技能 `ok`,最后 `N skills with dialog, 0 failed`,退出码 0。cwd 须为含 modded `lua/` 的目录(要加载全部扩展技能)。

- 某技能打 `FAIL ... -> nullptr`:它的 `dialogInfo().type` 拼错了,或 Task 2 对照表那一行 `setDialogInfo` 没加。回 Task 2 对照表核对该技能,改 `package` 里的 `setDialogInfo`,重编重跑。
- `total` 数明显偏少(远少于 63 + Lua 技能数):`getAllSkills` 没枚举全,或 cwd 没加载 modded lua。

- [ ] **Step 5: 手动 GUI 抽查**

`-dialogcheck` 只验证「对话框造得出来」,不验证「点了能用」。手动启动 `QSanguosha.exe`,各对话框类型挑一个代表技能实际玩一局确认对话框弹出、能选牌:

- `guhuo`:于吉「蛊惑」
- `tiansuan`:抓一个天算类技能(如 maotu「截疠」)
- `juguan`:抓一个拒关类技能(如 ol「拒关」)
- `weidi`:SP 刘协「魏帝」
- `pingjian`:tenyear2「评荐」
- `huashen`:左慈「化身」
- GuhuoDialog 子类抽一两个:如「游龙」(youlong)、「设伏」(shefu)

各确认对话框弹出且能交互即可。抽查不到的扩展技能(modded 武将不全)记为已知盲区。

- [ ] **Step 6: 提交**

```powershell
git add src/selftest.h src/selftest.cpp src/main.cpp src/core/engine.h src/core/engine.cpp
git commit -m "test: 新增 -dialogcheck 校验所有技能对话框可经 registry 造出"
```

> 提交正文:`QSanguosha.exe -dialogcheck` 遍历所有带对话框描述符的技能,逐个走 `SkillDialogRegistry::dialogFor()` 断言非空,覆盖 C1 的 63 处 getDialog 迁移。因 `QDialog` 需 `QApplication`,自检独立成 CLI 模式而非并入 `-selftest`(后者在 `QCoreApplication` 下无头跑对局)。若为枚举技能新增了 `Engine::getAllSkills()`,一并说明。

---

## Task 6:收尾 —— trainer 无 widgets 构建验证

确认 C1 完成后,引擎层(`core`/`server`/`scenario`/`package`)彻底 widget-free,trainer 可无 widgets 构建。这是 spec §11 的验收。

**Files:** 无(仅验证)

- [ ] **Step 1: 引擎侧 QtWidgets 残留检查**

```
Grep pattern='QtWidgets|QDialog|QMessageBox|QApplication::' path=src/core
Grep pattern='QtWidgets|QDialog|QMessageBox|QApplication::' path=src/server
Grep pattern='QtWidgets|QDialog|QMessageBox|QApplication::' path=src/scenario
Grep pattern='QtWidgets|QDialog|QMessageBox|QApplication::' path=src/package
Grep pattern='QSAN_TRAINER_BUILD' path=src/core
Grep pattern='QSAN_TRAINER_BUILD' path=src/package
```

Expected:前四组均无结果(`QSAN_TRAINER_BUILD` 在引擎源码里也应无 —— `pch.h` 的构建系统门控除外)。仍有命中说明该处耦合没解干净,定位修掉。

- [ ] **Step 2: trainer 无 widgets 构建**

```powershell
$env:Path = "F:\Qt\Qt5.14.2\5.14.2\mingw73_64\bin;F:\Qt\Qt5.14.2\Tools\mingw730_64\bin;" + $env:Path
cd F:\Projects\QSanguosha-v2\.claude\worktrees\trainer-p1-build-system\trainer
mkdir -Force build; cd build
qmake ..\trainer.pro -spec win32-g++ "CONFIG+=debug"
mingw32-make -j8 -f Makefile.Debug
```

Expected:`trainer.pro` 在 `QT = core gui network sql`(无 widgets)下编译 + 链接通过。

- 若报某引擎源文件用到 widgets 符号 —— C1 之外还有漏网耦合,回头定位(可能是 Plan A 范围内某处未尽,或新发现)。
- 若 `trainer.pro` 本身骨架不完整(trainer P1 plan 的 Task 4-5 尚未做)—— 那属 trainer P1 后续工作,本步只需确认「引擎侧已不挡路」:即引擎源文件本身无 widgets 编译错误。此情况记录下来,移交 trainer P1 plan。

- [ ] **Step 3: 主 exe 行为抽查**

手动启动 `QSanguosha.exe`:主菜单正常;开一局单机跑几个回合;`-server` 启一次确认无异常。`-selftest 5` 与 `-dialogcheck` 各跑一次,退出码 0。

- [ ] **Step 4: 标记解耦项目完成**

引擎 GUI 解耦(Plan A + Plan B)全部完成,spec §11 验收项满足。回到 [trainer P1 build-system plan](2026-05-15-trainer-p1-build-system.md) 的 Task 4-5(trainer 自身组件),继续 NN 训练器开发。

---

## 自检小结

- **spec 覆盖**:C1 机制(§3.2)→Task 1;Lua 改造(§3.5)+ 63 处迁移(§3.4)+ 消费侧(§3.8)→Task 2;对话框迁移(§3.6)→Task 3;`getDialog` 删除 →Task 4;registry 自检(§10.3)→Task 5;trainer 构建验收(§11)→Task 6。
- **迁移对照表(§3.7)**:Task 2 的 63 行表已逐处核实 —— 每处 getInstance 的 key 参数都恒等于技能 objectName(调研结论 2),故描述符无需 key 字段、registry 一律用 `objectName()`。flag 字符串编码已逐处换算。
- **依赖顺序**:Task 1 纯新增(registry 骨架,临时 include package 头);Task 2 切换(此时对话框类还在 package 头里,所以删 getDialog override 不会断引用);Task 3 把已无人引用的对话框类整体迁出(registry 改 include 到 `skilldialogs.h`);Task 4 删基类残留;Task 5 自检;Task 6 验收。每个 Task 末尾构建 + `-selftest` 回归 + 提交,各为独立可 PR 的增量。
- **buildable 保证**:Task 1-4 期间 `getDialog`(基类)与描述符两套并存到 Task 4 才删基类;Task 2 内部有「全改完才编」的窗口(已注明),Task 边界处始终可构建。
- **C1 测不到处**:`-selftest` 是 AI 局够不到对话框 → Task 5 `-dialogcheck` + 手动 GUI 抽查兜底。
