# 跳过无效询问 + 无懈常驻按钮 + AI 求桃提速

> 设计稿。2026-05-31。分支 doom。

## 背景与目标

濒死求桃、无懈可击这两类「响应询问」在多人/多人阵亡的局里会逐个玩家问一圈,
拖慢节奏:

1. **求桃**:有人濒死时,服务端按出手顺序逐个问每个救援者要不要出桃。手里根本
   没桃/酒、也没有可代替的救援技能(含完杀禁桃)的玩家,问了也只能放弃 —— 纯粹
   是浪费时间。真人要点一次「取消」,AI 要空等一个完整 AIDelay。
2. **无懈**:自己带无懈能力(看破、捷威等可把牌当无懈用的技能,或手里有无懈)的
   真人,每来一张锦囊都要被弹一次询问。现有「不询问无懈可击」按钮只在被问那一刻
   才冒出来,且点了之后只对**当前这张锦囊**生效,换张锦囊又得重点。
3. **AI 求桃节奏**:即使跳过了「救不了」的 AI,几个人接连阵亡时,救得了的 AI 仍
   逐个走完整 AIDelay,整体仍慢。

本设计提供一个总开关,在不改变默认行为的前提下,让这三件事都顺滑:

- **求桃**:救不了的真人在客户端瞬间自动放弃(不弹窗);救不了的 AI 不再空等。
- **无懈**:带无懈能力的真人可常驻一个「不询问无懈」按钮,提前关掉、跨锦囊粘滞,
  摸牌或轮到自己回合时自动恢复询问。
- **AI 求桃**:所有 AI 求桃一律走「单机阵亡后 AI 延迟」(AIDelayAD)这个短值,
  看起来像快速问了一圈,而不是 0 延迟硬跳。

## 总开关

复用已有配置项 `Config.SkipInvalidAsk`(已落在「启动服务器 → 其他选项 /
Miscellaneous」页,默认 **关**)。

- **关**:完全是现状,以下逻辑一律不启用。
- **开**:启用求桃跳过 + 无懈常驻/粘滞。

> AI 求桃提速(走 AIDelayAD)是**独立于此开关**的:它无条件生效,因为它只是把
> 「求桃这一处的 AI 延迟」从完整 AIDelay 改成短值,不涉及"跳过"语义。详见后文。

## 一、无懈跳过没能力的玩家 —— 引擎已天然满足,不改

`Room::_askForNullification`(room.cpp:1245)早已只把 `hasNullification()` 为真
的玩家放进 `validPlayers`,名单空就直接 `return nullptr`。`hasNullification()`
检查手牌无懈 / 手牌堆无懈 / 带可变无懈的技能 —— 三者皆无的玩家**从来不会被问
无懈**,AI 也不会空等。

因此「无懈跳过没能力的人」无需任何代码。这与求桃不同 —— 求桃发起处
(`gamerule` AskForPeaches)没有这层过滤,才需要新增 `canSavePeach`。

## 二、求桃:判定下沉基类,真人走客户端、AI 走服务端

### 2.1 `canSavePeach` 从 ServerPlayer 上移到 Player 基类

判定「该玩家此刻能否对濒死者出桃/酒救援(含可代替桃的技能)」。当前已实现于
`ServerPlayer::canSavePeach`,用到的方法(`getHandcards`、`getHandPile`、
`getVisibleSkillList`、`hasSkill`、`isCardLimited`)**全部在 Player 基类**,故
上移到 `Player`,使客户端 `Self` 与服务端 AI **共用同一份判定**,杜绝两处重复。

```cpp
// player.cpp(从 serverplayer.cpp 原样移入)
bool Player::canSavePeach(const Player *dying) const
{
    bool self = (this == dying);
    foreach (const Card *card, getHandcards()) {
        if (card->isKindOf("Peach") && !isCardLimited(card, Card::MethodUse)) return true;
        if (self && card->isKindOf("Analeptic") && !isCardLimited(card, Card::MethodUse)) return true;
    }
    foreach (int id, getHandPile()) {
        const Card *card = Sanguosha->getCard(id);
        if (card->isKindOf("Peach") && !isCardLimited(card, Card::MethodUse)) return true;
        if (self && card->isKindOf("Analeptic") && !isCardLimited(card, Card::MethodUse)) return true;
    }
    foreach (const Skill *skill, getVisibleSkillList(true)) {
        const ViewAsSkill *vsskill = nullptr;
        if (skill->inherits("ViewAsSkill"))
            vsskill = qobject_cast<const ViewAsSkill *>(skill);
        else if (skill->inherits("TriggerSkill"))
            vsskill = qobject_cast<const TriggerSkill *>(skill)->getViewAsSkill();
        if (!vsskill || !hasSkill(skill->objectName())) continue;
        if (vsskill->isEnabledAtResponse(this, "peach")) return true;
        if (self && vsskill->isEnabledAtResponse(this, "analeptic")) return true;
    }
    return false;
}
```

**判定 oracle 与 askForSinglePeach 验收一致**:`isCardLimited(card, MethodUse)`
正是 `Room::askForSinglePeach`(room.cpp:1740)收牌时用的同一道闸,已含完杀禁桃
(`Global_PreventPeach`)。因此 `canSavePeach==false` 意味着「问了也救不了」——
跳过与不跳过结果完全相同,**绝不会误伤本可生效的救援**。这也是它能安全放客户端
的根本原因。

### 2.2 真人:客户端自动放弃

`Client::askForSinglePeach`(client.cpp:1552)开头加判定:开关开 + Self 救不了
→ 直接 `onPlayerResponseCard(nullptr)` 回复放弃,不进入 RespondingUse 状态、
不弹窗。

```cpp
void Client::askForSinglePeach(const QVariant &arg)
{
    JsonArray args = arg.value<JsonArray>();
    if (args.size() != 2) return;
    ClientPlayer *dying = getPlayer(args[0].toString());
    int peaches = args[1].toInt();

    if (Config.SkipInvalidAsk && !Self->canSavePeach(dying)) {
        onPlayerResponseCard(nullptr);    // 救不了:瞬间自动放弃
        return;
    }
    // ……原有逻辑不变……
}
```

客户端 `Self` 的手牌、技能、`Global_PreventPeach` mark 均由服务端同步
(`setMark` 回调 client.cpp:1469;`isCardLimited` 读该 mark player.cpp:1393),
判定所需数据齐全。

### 2.3 AI / 托管:服务端不再发询问(由提速逻辑覆盖)

服务端发起处 `gamerule.cpp` AskForPeaches 当前的跳过(`break`)需调整:跳过只
针对**有 AI 的玩家**(AI、托管玩家都有 `getAI()`),真人(`getAI()==nullptr`)
不在服务端跳过 —— 真人改由 2.2 的客户端逻辑处理,服务端必须照常发询问包,否则
真人永远收不到询问。

但结合「三、AI 求桃提速」,救不了的 AI 不再是"硬 break 跳过",而是仍调
`askForSinglePeach`、只是延迟变短(AI 在该函数里救不了时本就返回 nullptr,自然
不出桃)。因此 AskForPeaches 处的 `canSavePeach` 跳过 `break` **可以直接删除**:

```cpp
case AskForPeaches: {
    DyingStruct dying = data.value<DyingStruct>();
    // (删除原 SkipInvalidAsk + canSavePeach 的 break)
    while (dying.who->hasFlag("Global_Dying")) {
        const Card *peach = room->askForSinglePeach(player, dying.who);
        if (peach) room->useCard(CardUseStruct(peach, player, dying.who));
        else break;
    }
    break;
}
```

> 取舍:保留服务端 `break` 能让"救不了的 AI"完全 0 开销;但用户要的是
> 「像问了一圈」的短延迟观感,而非硬跳。删除 `break`、让 AI 走短延迟的
> askForSinglePeach,统一了 AI 的求桃节奏,代价是救不了的 AI 多一次极快的
> AI 调用(无网络往返,纯本地)。

## 三、AI 求桃提速:走 AIDelayAD 短延迟

`Room::askForSinglePeach`(room.cpp:1719-1725)中 AI 分支当前用完整
`Config.AIDelay`。改为使用 `Config.AIDelayAD`(「单机阵亡后 AI 延迟」,已有 UI
可调,默认 0):

```cpp
AI *ai = player->getAI();
if (ai) {
    QElapsedTimer timer;
    timer.start();
    card = ai->askForSinglePeach(dying);
    int peachDelay = Config.AIDelayAD;       // 求桃专用短延迟
    if (peachDelay > timer.elapsed())
        thread->delay(peachDelay - timer.elapsed());
}
```

- **无条件生效**,不受 SkipInvalidAsk 管 —— 它只改"求桃这一处 AI 延迟的数值",
  不涉及跳过。
- 语义契合:求桃发生在阵亡时刻,用「阵亡后 AI 延迟」这个值天经地义。
- 默认 AIDelayAD=0,用户需自行调成想要的「一点点」(如 200ms)。

> 不动 room.cpp 其它 30+ 处 AIDelay,只改求桃这一处。无懈/出杀等其它响应节奏
> 维持现状。

## 四、无懈:常驻按钮 + 跨锦囊粘滞(纯客户端)

现有按钮机制(已读清):
- 服务端被问无懈时 `doNotify(S_COMMAND_NULLIFICATION_ASKED, trickName)`
  → 客户端 `setNullification` → `emit nullification_asked(true)`
  → `Dashboard::controlNullificationButton(true)` 显示按钮。
- 锦囊结算完服务端发 `"."` → 按钮隐藏、状态清。
- 点按钮 → `cancelNullification` 翻转 `m_noNullificationThisTime`。
- 询问到来时 `Client::askForNullification` 若
  `m_noNullificationThisTime && m_noNullificationTrickName==trickName`
  → 自动 `onPlayerResponseCard(nullptr)`。粘滞靠**锦囊名匹配**,故换锦囊失效。

### 改造(4 处,均客户端)

1. **常驻显示**:开关开 + Self 带「可当无懈用」的技能(或手有无懈)时,按钮一直
   显示,不再只在被问那一刻冒出。复用 `hasNullification()` 的判定思路在客户端
   实现一个 `Self` 版检查(遍历可见技能问 `isEnabledAtResponse(.,"nullification")`
   + 手牌/手牌堆查无懈)。挂在合适的客户端刷新点(状态/手牌/技能变化)更新按钮
   可见性。

2. **跨锦囊粘滞**:常驻模式(开关开)下点了「不询问」,`askForNullification`
   收到任意无懈询问都直接自动拒,不再比对 `m_noNullificationTrickName`。即把
   现有"锦囊名匹配"放宽为"开关开 + 已置不询问 → 一律拒"。

3. **摸牌重置**:`Client::getCards`(client.cpp:400)检测到 Self 手牌增加,把
   「不询问」重置回「询问」(`m_noNullificationThisTime=false`),按钮回到未按下
   态。语义:摸了新牌,可能有了新打算,重新问。

4. **回合重置**:轮到 Self 回合开始时同样重置回「询问」。借 `handleGameEvent` /
   现有回合开始通知点判断 currentPlayer==Self。

### 联机说明

无懈按钮是**偏好**(我有无懈能力但选择不出),天然属于客户端,服务端无此概念。
开关关 = 完全现状。单机时客户端与服务端同进程,开关一致。

## 技术风险

- **客户端调 `isEnabledAtResponse`**:纯 C++ 技能(看破等)零风险;个别 Lua 技能
  这条在客户端调用**可能**行为不一致。若触雷,退化为「只认 C++ 技能 +
  手牌/手牌堆无懈」,或由服务端下发一个"可无懈"标志位。不影响主体设计。
- **求桃判定下沉基类**:`canSavePeach` 移入 Player 后,ServerPlayer 原声明删除,
  所有调用点(目前仅 gamerule;改造后还有 client)走基类。SWIG 暴露面不变
  (该函数不进 .i)。

## 改动文件清单

| 文件 | 改动 |
|------|------|
| `src/core/player.h` / `player.cpp` | **新增** `canSavePeach`(从 ServerPlayer 移入) |
| `src/server/serverplayer.h` / `serverplayer.cpp` | **删除** `canSavePeach` |
| `src/server/gamerule.cpp` | AskForPeaches 删除 SkipInvalidAsk 跳过 break |
| `src/server/room.cpp` | askForSinglePeach 的 AI 延迟改用 AIDelayAD |
| `src/client/client.cpp` | 求桃客户端自动拒 + 无懈粘滞放宽 + 摸牌/回合重置 |
| `src/ui/dashboard.cpp` / `dashboard.h` | 无懈按钮常驻显示逻辑 |
| `src/core/settings.h` / `settings.cpp` | `SkipInvalidAsk` 配置项(已落) |
| `src/dialog/serverdialogs.h` / `serverdialogs.cpp` | 「其他选项」勾选框(已落) |

> 注意:工作区另有化身 WIP(clientplayer.*、generic-cardcontainer-ui.*),
> 与本功能无关,提交时不带入。

## 验收

AI/玩法类改动靠 selfplay 数据验收,不堆 per-function 单测。

- **off-path**(开关关):`run-selfplay-test.ps1` exit 0,与基线逐场一致 → 无回归。
- **on-path**(开关开):临时改部署 config.ini 开 SkipInvalidAsk + 设 AIDelayAD,
  selftest 多局,断言不崩、求桃流程正常。
- **真人路径**:手动开局,验证救不了时不弹求桃窗、无懈按钮常驻 + 粘滞 + 摸牌/
  回合重置。
