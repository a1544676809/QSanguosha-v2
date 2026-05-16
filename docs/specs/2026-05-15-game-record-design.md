# QSanguosha-v2 对局记录与积分系统设计

**日期**:2026-05-15
**状态**:Draft / 待评审
**作者**:mutoe \<mutoe@foxmail.com\> (与 Claude Code 协作)
**实现里程碑**:v1(本文档范围)
**关联**:[本仓 CLAUDE.md](../../CLAUDE.md)

---

## 0. 给后续会话的快速 onboarding

本 spec 为「对局记录与积分系统」的设计文档。读完本节即可建立全局认知,后续章节按需展开。

**这要做的事**:每局结束时,服务端把全程统计好的每位玩家贡献数据(伤害、过牌、击杀等 30 余项)+ 武将/身份/胜负 + 本局积分 + MVP 评分 + 每回合实力快照,打包进 game-over 广播。每个客户端收到后:(a) 在增强后的结算界面显示全员贡献表与势力趋势图;(b) 把本局写入本机 `records.db`(SQLite);(c) 把本机玩家本局积分累加进总分。开始界面新增「对局记录」按钮,打开历史浏览对话框。

**这不要做的事**(v1 明确不含,见 §2.3,归 v2):逐张牌、逐技能的「发动效果」详细事件日志;装备生效次数(八卦阵触发、仁王盾抵挡等);装备存在率;通用技能发动次数统计;称号 / 等级系统本身(v1 只铺好积分这个底层数据)。

**用户的角色 / Claude 的角色**:用户主导方向、负责 C++/Qt 侧 review;实现由 Claude Code 完成。术语:本 spec 内三国杀术语沿用游戏内通名(主公 / 忠臣 / 反贼 / 内奸 / 锦囊 / 濒死等)。

---

## 1. 背景与动机

### 1.1 现状

QSanguosha 目前对局结束只在 `Room::gameOver`(`src/server/room.cpp:490`)广播 `[winner, roles]`,客户端 `Client::gameOver`(`src/client/client.cpp:1310`)解析后由 `RoomScene::onGameOver`(`src/ui/roomscene.cpp:3399`)显示一个胜者 / 败者表。**全程没有任何统计数据被采集或持久化** —— 玩过的对局结束即蒸发。

录像系统(`src/util/recorder.cpp`)逐字节记录协议消息,但那是回放用的原始流,无法直接做"我用 SP 貂蝉胜率多少""这局谁伤害最高"这类统计。

### 1.2 目标

为本仓引入对局记录能力,作为后续称号 / 等级系统的数据基础:

- 每局自动记录玩家武将、身份、对局时间、胜负与贡献数据
- 结算界面从"只看胜负"升级为"看每人贡献"
- 提供历史对局的浏览与回溯入口
- 引入轻量积分系统,作为称号 / 等级的底层数值

### 1.3 非目标

- **不改变对局逻辑** —— 统计是只读旁路,不影响任何游戏流程与判定
- **不替代录像** —— 录像仍是逐帧回放,本系统是聚合统计
- **不做称号 / 等级 UI** —— v1 只产出积分数据,称号 / 等级是后续独立工作

---

## 2. 范围

### 2.1 v1 范围内

| 项 | 说明 |
|---|---|
| 服务端统计 | 全局 TriggerSkill `StatisticsRule`,全程累加每玩家 30 余项贡献数据 |
| 积分与 MVP | 对局结束时按规则算出每人本局积分与 MVP 综合评分 |
| 协议扩展 | `S_COMMAND_GAME_OVER` 负载追加统计数组(向后兼容) |
| 客户端落地 | `GameRecorder` 把本局写入本机 `records.db`,累加本机玩家总分 |
| 增强结算界面 | `RoomScene` 结算表加贡献列,本机玩家行高亮 + 显示新总分 |
| 势力趋势图 | 每回合采样各玩家实力,结算 / 浏览界面用 QtCharts 画多折线趋势图 |
| 历史浏览界面 | 开始界面新增「对局记录」按钮 → `GameRecordOverview` 对话框 |
| 模式兼容 | 身份局 / 1v1 / 3v3 / 国战 / 剧情模式均能记录 |

### 2.2 v1 不在范围(归 v2 «深度效果日志»)

| 项 | 理由 |
|---|---|
| 逐张牌 / 逐技能的「发动效果」事件日志 | "效果"非统一概念,需逐技能写解析代码,是独立子系统 |
| 装备生效次数(八卦阵触发、仁王盾抵挡黑杀、武器技能发动) | 需逐件装备挂钩,与逐技能统计同属仪表化工程 |
| 装备存在率(仁王盾在场回合占比等) | 需对每个装备槽做逐回合追踪子系统 |
| 通用技能发动次数 | 无干净统一的事件源(TriggerSkill / ViewAsSkill 不一致) |
| ±1 马「生效」统计 | 距离即时计算,引擎不发"某次攻击因马失败"信号,无法干净定义 |
| 拆 / 顺手牵走了什么牌的明细日志 | 可通用实现,但归入 v2 事件日志统一做 |

### 2.3 称号 / 等级系统

v1 **不实现**称号 / 等级。v1 产出的 `profile.total_score`(本机累计总分)与 `game_player` 表是后续称号 / 等级系统的输入。称号 / 等级是独立 milestone,各自走 spec → plan 流程。

---

## 3. 架构总览

### 3.1 数据流

```
对局进行中
  └─ StatisticsRule(服务端全局 TriggerSkill)
       监听 DamageDone / HpRecover / CardsMoveOneTime / CardUsed /
       CardResponded / Death / QuitDying / FinishJudge ...
       累加到每个 ServerPlayer 挂的 GameStatistics 结构体
       并在每个 TurnStart 给全体玩家各记一个实力快照(§4.5)

对局结束 Room::gameOver
  └─ 算每人本局积分(§6.1)与 MVP 评分(§6.2)
  └─ 把 全员武将/身份/存活/胜负 + 约30项统计 + score + mvp
     + 每回合实力快照 + 对局元信息
     打包进 S_COMMAND_GAME_OVER 的 arg[2](§7)

广播到所有客户端 Client::gameOver
  ├─ (a) 解析 arg[2] → 暂存 → RoomScene 增强结算界面显示(§9)
  ├─ (b) GameRecorder 写入本机 records.db(§8)
  └─ (c) 把本机玩家(Self)本局 score 累加进 profile.total_score
```

数据从服务端单向流向客户端。每个客户端各自维护**自己机器上**的 `records.db`,互不干扰。无论本机玩家是房主还是加入别人的房,房主的服务端都会算好并广播,所以每个客户端都能拿到完整数据。

### 3.2 为什么统计放服务端

伤害、过牌等细粒度数据最可靠的来源是服务端引擎事件(`TriggerEvent`)。客户端只收到协议消息,自行解析既脆弱又易错。服务端统一统计、随 game-over 广播,则所有客户端(含加入别人房的)都能拿到一致且完整的数据。

### 3.3 为什么记录落客户端

QSanguosha 无账号体系,玩家进度天然按机器走。客户端在 `Client::gameOver` 落地,记录的就是"这台机器上的玩家参与过的每一局",最贴合后续称号 / 等级这种个人进度系统。

### 3.4 房主自己玩时不会重复记录

房主进程内同时有服务端与客户端。服务端广播 `S_COMMAND_GAME_OVER` 也会发给房主自己的客户端,由该客户端走一次 `Client::gameOver` 落库。落库逻辑只在客户端侧,服务端不直接写库,因此每局每台机器只写一次。

---

## 4. 服务端统计组件

### 4.1 GameStatistics 结构体

每个 `ServerPlayer` 在一局内挂一个 `GameStatistics`(纯计数 POD 结构体,30 余个字段,见 §5)。对局开始(`GameStart`)时清零。

挂载方式在 plan 阶段定,候选:`ServerPlayer` 加成员;或 `Room` 持 `QHash<ServerPlayer*, GameStatistics>`。倾向后者 —— 把统计完全隔离在新代码里,不动 `ServerPlayer` 头文件。

### 4.2 StatisticsRule

新增全局 TriggerSkill `StatisticsRule`,仿 `GameRule` 的注册方式 —— 在 `RoomThread::run()`(`src/server/roomthread.cpp:580` 附近,`GameRule` 注册处)`addTriggerSkill(new StatisticsRule(this))`。

监听的 `TriggerEvent`(枚举见 `src/core/structs.h`)与对应统计:

| TriggerEvent | 更新的字段 |
|---|---|
| `GameStart` | 全员 `GameStatistics` 清零、记 `started_at` |
| `DamageDone` | 造成伤害 / 受到伤害 / 最大单次伤害(归属规则见 §4.3) |
| `HpRecover` | 回复体力;若回复对象非自己,记"给队友回复体力" |
| `HpChanged` / `HpLost` | 体力流失(非伤害掉血) |
| `CardsMoveOneTime` | 摸牌 / 弃牌 / 失去牌 / 装备数 / 送给队友的牌(按 move reason 区分) |
| `CardUsed` | 出牌数;【杀】【桃】【酒】/ 锦囊 / 装备 使用计数;登记"卡牌→使用者"映射(§4.3) |
| `CardResponded` | 打出牌数;【闪】使用 |
| `SlashEffect` / `SlashHit` 或经 `DamageDone` 关联 | 【杀】命中数 |
| `Death` | 击杀数(归属 `damage.from`);死者的"是否存活=否""阵亡回合";"残局在场"标记(§4.4) |
| `Dying` / `QuitDying` | 濒死次数;救人次数(他人为濒死者出【桃】) |
| `FinishJudge` | 判定次数;修改判定次数(改判,归属发动改判者) |
| `TurnStart` | 给全体玩家各采样一次实力快照(§4.5) |

字段精确语义见 §5,边界情况见 §4.3 / §4.4。

### 4.3 伤害归属规则

需求:本机玩家打出的【南蛮入侵】造成的伤害应算在**出牌者**头上,即使孟获【祸首】把引擎的 `damage.from` 改成了孟获。

规则:

> **造成伤害归属 = 造成该伤害那张牌的使用者**;若该伤害无关联牌(`damage.card` 为空,如技能直接造成的伤害),则退回 `damage.from`。

实现:`StatisticsRule` 在 `CardUsed` / `CardResponded` 时维护本局 `卡牌 → 使用者` 映射;`DamageDone` 时用 `damage.card` 查表定位出牌者。【祸首】只改 `damage.from`、不改"谁用了这张牌",所以归属天然落在出牌者名下。

**已知近似**(spec 明示,plan 阶段不必强行做精确):

- 铁索连环的扩散伤害、藤甲被火 / 雷加伤的反伤等,`damage.card` 指向的可能是原攻击牌,归属为原攻击牌使用者 —— 视为可接受的近似。
- 【借刀杀人】令 A 对 B 出【杀】,该【杀】使用者是 A,伤害归 A —— 符合预期。
- 卡牌 id 在一局内会复用,映射需在牌移入弃牌堆 / 再次使用时正确更新;`SkillCard`(如转化技产生的虚拟牌)的归属以其 `subcards` 或使用者为准。细节在 plan 阶段定。

「受到伤害」按 `damage.to` 归属(不受上述规则影响)。

### 4.4 阵营与「残局在场」判定

**阵营关系**(用于"对敌 / 对友"区分,以及积分):在 `Room::gameOver` 时按各玩家**最终身份**确定。

- 身份局:主公 + 忠臣 为一方,反贼为一方,内奸独立(对内奸而言所有其他人皆为敌,"对友"统计恒为 0)。
- 3v3:按队伍。
- 国战:按势力。
- 1v1:对方即敌方。
- 其它 / 模式不明时:"对敌伤害" = 对所有非友方的伤害。

**残局在场**:`Death` 事件后若存活人数降到 2,给当时存活的两名玩家打上 `reached_endgame` 标记。用于内奸"打到 1v1"积分判定(§6.1)。

### 4.5 实力快照与趋势采样

为支持结算界面的「势力趋势图」(§10),`StatisticsRule` 在累加计数之外,还做**时间序列采样**。

**采样时机**:`GameStart` 记一次开局基线(`turn_index = 0`);之后每个 `TurnStart` 记一次,`turn_index` 全局递增(每个玩家回合 +1,不是每轮)。每次采样给**全体玩家**(含已阵亡者)各记一个快照。

**「实力」公式**(快照式综合分,反映某一刻的状态强度,非累计贡献):

```
实力 = 存活 ? ( 当前体力       × 2
              + 体力上限       × 0.5
              + 手牌数         × 1
              + 装备数         × 2
              − 判定区负面牌数 × 1.5     // 乐不思蜀 / 兵粮寸断
              − (被翻面  ? 2 : 0)        // 下个回合可能被跳过
              − (处于连环 ? 1 : 0) )      // 连环伤害扩散风险
            : 0
```

阵亡玩家实力恒为 0。权重为默认值,可调,后续按趋势图观感微调。

**每个快照存的字段**:`turn_index`、`seat`、`strength`(上式结果)、以及原始分量 `hp` / `max_hp` / `handcards` / `equip_count` / `alive`。存原始分量是为了将来调权重时能直接重算曲线、不必重跑对局(详见 §8)。

一局 8 人约 5 轮 ≈ 40 个回合 → 约 40 × 8 = 320 条快照,SQLite 与 JSON 负载均无压力。

---

## 5. 统计字段定义(每玩家)

`GameStatistics` 字段,全部为整数计数(除标注外),对局结束写入 `game_player` 表对应列。

### 5.1 伤害类

| 字段 | 含义 |
|---|---|
| `damage_dealt` | 造成伤害总量(按 §4.3 归属) |
| `damage_dealt_enemy` | 其中对敌方造成的 |
| `damage_dealt_ally` | 其中对友方造成的(误伤 / 内讧) |
| `damage_taken` | 受到伤害总量 |
| `recover` | 回复体力总量 |
| `recover_ally` | 其中回复在队友身上的 |
| `hp_lost` | 非伤害的体力流失 |
| `max_single_damage` | 单次造成的最高伤害 |

### 5.2 牌库类

| 字段 | 含义 |
|---|---|
| `cards_gained` | 摸 / 获得的牌总数 |
| `cards_used` | 主动使用的牌数 |
| `cards_responded` | 响应性打出的牌数(出【闪】应对【杀】等) |
| `cards_discarded` | 弃置的牌数 |
| `cards_lost` | 被动失去的牌数(被拆 / 顺等) |
| `cards_given_ally` | 送 / 转移给队友的牌 / 装备数 |

### 5.3 击杀 / 生存类

| 字段 | 含义 |
|---|---|
| `kills` | 击杀玩家总数 |
| `kills_enemy` | 其中击杀敌方数 |
| `kills_ally` | 其中击杀友方数(背锅) |
| `alive` | 终局是否存活(bool) |
| `death_turn` | 阵亡时的回合序数(存活记 0) |
| `dying_count` | 进入濒死状态的次数 |
| `rescue_count` | 为濒死队友出【桃】救助的次数 |
| `first_blood` | 是否本局首杀(bool) |
| `kill_lord` | 击杀主公的次数 |
| `reached_endgame` | 是否打到残局(存活人数降到 2 时仍在场,bool) |

### 5.4 关键牌计数

| 字段 | 含义 |
|---|---|
| `slash_used` | 【杀】使用次数 |
| `slash_hit` | 【杀】实际造成伤害次数 |
| `jink_used` | 【闪】使用次数 |
| `peach_used` | 【桃】使用次数 |
| `analeptic_used` | 【酒】使用次数 |
| `trick_used` | 锦囊牌使用次数 |
| `equip_used` | 装备牌使用(装到自己身上)次数 |

### 5.5 判定类

| 字段 | 含义 |
|---|---|
| `judge_count` | 经历的判定次数 |
| `judge_modified` | 发动改判(修改判定结果)的次数 |

### 5.6 评分类

| 字段 | 含义 |
|---|---|
| `mvp_score` | MVP 综合评分(浮点,§6.2) |
| `score` | 本局积分(§6.1) |

> **技能发动次数** 不在 v1 字段集 —— 通用计数无干净事件源,归 v2 深度日志。

---

## 6. 积分与 MVP 规则

### 6.1 积分规则

每局结束时,服务端为每位玩家算 `score`。**分档不叠加,同一玩家只命中一档**:

| 情形 | 积分 |
|---|---|
| 内奸单挑获胜(成为唯一胜者) | +2 |
| 内奸打到 1v1(`reached_endgame`)但最终落败 | +1 |
| 非内奸的获胜阵营成员 | +1 |
| 其余(失败方、提前出局的内奸) | 0 |

判定顺序即上表自上而下:先判内奸两档,再判普通获胜档。

**内奸相关两档只在有「内奸」身份的身份局生效**;1v1 / 3v3 / 国战 / 剧情等模式只走「获胜阵营 +1」。

客户端 `Client::gameOver` 落库后,把**本机玩家(`Self`)**的 `score` 累加进 `profile.total_score`。其他玩家的 `score` 仅存进 `game_player` 行,不进 `profile`。

### 6.2 MVP 综合评分

`mvp_score` 是把贡献折成单一数值的加权评分,用于结算界面标出「本局 MVP」。默认公式(**可调,plan / 后续按实战手感微调**):

```
mvp_score =  damage_dealt_enemy * 2.0
           + kills_enemy        * 8.0
           + recover_ally       * 3.0
           + rescue_count       * 5.0
           + (alive ? 4.0 : 0.0)
           + damage_taken       * 0.5
           - damage_dealt_ally  * 2.0
           - kills_ally         * 8.0
```

结算界面取本局 `mvp_score` 最高者标记为 MVP(并列时取座位序最小者)。MVP 仅用于显示,不影响积分。

---

## 7. 协议扩展

`Room::gameOver`(`src/server/room.cpp:536-538`)当前广播:

```cpp
JsonArray arg;
arg << winner << JsonUtils::toJsonArray(all_roles);
doBroadcastNotify(S_COMMAND_GAME_OVER, arg);
```

扩展为追加 `arg[2]` —— 一个统计负载对象。`Client::gameOver`(`src/client/client.cpp:1317`)已有 `if (args.size() < 2) return;` 的保护,**追加 `arg[2]` 对旧客户端 / 不解析方完全向后兼容**。

`arg[2]` 结构(JSON):

```json
{
  "mode": "08p",
  "scenario": "",
  "started_at": "2026-05-15T20:11:03",
  "ended_at":   "2026-05-15T20:39:47",
  "players": [
    {
      "seat": 0,
      "screen_name": "玩家昵称",
      "is_ai": false,
      "general": "caocao",
      "general2": "",
      "role": "lord",
      "alive": true,
      "is_winner": true,
      "score": 1,
      "mvp_score": 47.5,
      "stats": { "damage_dealt": 12, "damage_taken": 8, ... }
    }
  ],
  "turn_snapshots": [
    { "turn_index": 0, "seat": 0, "strength": 11.5, "hp": 4, "max_hp": 4,
      "handcards": 4, "equip_count": 0, "alive": true }
  ]
}
```

`winner` / `roles`(`arg[0]` / `arg[1]`)保持原样不动 —— 现有解析逻辑不受影响,统计是纯增量。

若 plan 阶段发现 `arg[2]` 体积或结构不便,退路是新增独立命令 `S_COMMAND_GAME_STATISTICS` 在 `gameOver` 前发送。优先走 `arg[2]`。

---

## 8. 数据模型(SQLite)

DB 文件:工作目录下 `records.db`(与 `config.ini` 同级)。由客户端侧 `GameRecorder` 负责打开 / 建表 / 写入。

```sql
-- 一局一行
CREATE TABLE game (
    id            INTEGER PRIMARY KEY AUTOINCREMENT,
    started_at    TEXT NOT NULL,         -- ISO8601
    ended_at      TEXT NOT NULL,
    duration_sec  INTEGER NOT NULL,
    mode          TEXT NOT NULL,         -- Config.GameMode 原始标识,如 '08p'
    mode_name     TEXT NOT NULL,         -- 可读名,如 '8 人身份局'
    scenario      TEXT,                  -- 剧情模式的剧情名,非剧情为空
    player_count  INTEGER NOT NULL,
    winner_roles  TEXT NOT NULL          -- 原始 winner 串,如 'lord+loyalist'
);

-- 一局每位玩家一行
CREATE TABLE game_player (
    id           INTEGER PRIMARY KEY AUTOINCREMENT,
    game_id      INTEGER NOT NULL REFERENCES game(id),
    seat         INTEGER NOT NULL,
    screen_name  TEXT,
    is_local     INTEGER NOT NULL,       -- 0/1,本机玩家
    is_ai        INTEGER NOT NULL,       -- 0/1
    general      TEXT NOT NULL,
    general2     TEXT,                   -- 副将(1v1/3v3 双将),无则空
    role         TEXT NOT NULL,          -- 身份局为身份,国战为势力
    is_winner    INTEGER NOT NULL,
    alive        INTEGER NOT NULL,
    score        INTEGER NOT NULL,
    mvp_score    REAL NOT NULL,
    -- §5 全部统计字段,逐列展开
    damage_dealt INTEGER NOT NULL DEFAULT 0,
    damage_dealt_enemy INTEGER NOT NULL DEFAULT 0,
    -- ... 其余统计列同样 NOT NULL DEFAULT 0
    judge_modified INTEGER NOT NULL DEFAULT 0
);

CREATE INDEX idx_gp_game  ON game_player(game_id);
CREATE INDEX idx_gp_local ON game_player(is_local);

-- 一局每回合每玩家一行,势力趋势图数据源
CREATE TABLE game_turn_snapshot (
    id          INTEGER PRIMARY KEY AUTOINCREMENT,
    game_id     INTEGER NOT NULL REFERENCES game(id),
    turn_index  INTEGER NOT NULL,    -- 全局回合序号,0=开局基线,之后每回合 +1
    seat        INTEGER NOT NULL,
    strength    REAL NOT NULL,       -- §4.5 实力快照值
    hp          INTEGER NOT NULL,
    max_hp      INTEGER NOT NULL,
    handcards   INTEGER NOT NULL,
    equip_count INTEGER NOT NULL,
    alive       INTEGER NOT NULL
);
CREATE INDEX idx_ts_game ON game_turn_snapshot(game_id, turn_index);

-- 键值表,存本机累计数据
CREATE TABLE profile (
    key   TEXT PRIMARY KEY,
    value TEXT NOT NULL
);
-- 初始行:('db_version','1')、('total_score','0')
```

设计要点:

- `game_player` 把 §5 统计字段**逐列展开**,所有列 `NOT NULL DEFAULT 0` —— 字段缺失自然填 0,后续称号系统直接走 SQL 聚合。
- 总场次 / 胜率不单独存,浏览界面用 `SELECT COUNT(*) / SUM(is_winner) ... WHERE is_local=1` 实时算。`total_score` 单独存,因为它是按局累加、不便回算(分档规则未来可能变)。
- `profile.db_version` 用于将来 schema 迁移。
- `game_turn_snapshot` 同时存 `strength` 与其原始分量(`hp` / `max_hp` / `handcards` / `equip_count`),便于将来调实力公式权重时无需重跑对局即可重算曲线。

---

## 9. 客户端落地

新增 `src/client/game-recorder.{h,cpp}`:`GameRecorder` 类,封装 `QSqlDatabase`(driver `QSQLITE`)。职责:

1. **首次打开建表** —— `records.db` 不存在或缺表时按 §8 建表并写 `profile` 初始行。
2. **写一局** —— 接收解析好的统计负载,一个事务内插入 1 行 `game` + N 行 `game_player` + 回合数 × N 行 `game_turn_snapshot`。
3. **累加总分** —— 把 `is_local` 玩家的 `score` 加到 `profile.total_score`。

调用点:`Client::gameOver` 解析 `arg[2]` 后调 `GameRecorder`。

`mode_name` 由 `mode` 标识解析(参照引擎现有模式名映射 / `Config` 模式表),解析逻辑在 plan 阶段定。`is_local` 行 = `screen_name` / 座位匹配 `Self` 的那行。

`.pro` 已含 `QT += sql`,无新外部依赖。

---

## 10. 增强结算界面

改 `RoomScene::onGameOver`(`src/ui/roomscene.cpp:3399`)及其 `fillTable`。现有胜者表 / 败者表(`QGraphicsScene` 内表格)**加列**:

| 列 | 来源 |
|---|---|
| 武将(已有) | general / general2 |
| 身份(已有) | role |
| 伤害 | `damage_dealt` |
| 承伤 | `damage_taken` |
| 回复 | `recover` |
| 击杀 | `kills` |
| 过牌 | `cards_gained` |
| MVP 评分 | `mvp_score` |
| 本局积分 | `score` |

要求:

- 本机玩家所在行高亮。
- MVP(本局 `mvp_score` 最高者)行加「MVP」标记。
- 界面某处显示本机玩家更新后的累计总分(`本局 +N → 总分 M`)。
- 列较多,布局可能需要紧凑化或分两屏;具体在 plan / 实现阶段按 `QGraphicsScene` 表格的实际空间定。

统计数据来自 `Client` 解析 `arg[2]` 后的暂存(`Client` 加一个 getter 供 `RoomScene` 取)。

### 10.1 势力趋势图

结算界面在贡献表之外,加一张**势力趋势图**(`GameTrendChart` 控件,§16):

- x 轴 = 回合序号(`turn_index`),y 轴 = 实力值(§4.5)。
- 每位玩家一条折线;玩家阵亡后该回合起曲线归 0。
- 支持「按玩家」/「按阵营」两种视图:按阵营时把同阵营玩家实力相加,直接呈现"势力差距"。
- 折线颜色按阵营区分,本机玩家线加粗。
- 用 QtCharts 实现。`RoomScene` 是 `QGraphicsScene`,`QChartView` 经 `QGraphicsProxyWidget` 嵌入。

数据来自 `arg[2].turn_snapshots`。

---

## 11. 历史浏览界面

开始界面 `StartScene`(`src/ui/startscene.cpp`)新增「对局记录」按钮,点击打开新对话框 `GameRecordOverview`(新增 `src/dialog/game-record-overview.{h,cpp}`,仿 `GeneralOverview` 的对话框模式)。

布局:

- **顶部**:本机累计总分(`profile.total_score`)、总场次、胜场、胜率(后三者 SQL 实时算)。
- **中部**:对局列表 `QTableWidget` —— 时间、模式(`mode_name`)、本机武将、本机身份、胜 / 负、本局积分。按时间倒序。每行对应一条 `game`。
- **下部 / 详情**:选中某局 → 显示该局完整全员贡献表(列同 §10 结算界面)+ 势力趋势图(复用 §10.1 的 `GameTrendChart` 控件)。贡献表数据来自该 `game_id` 的 `game_player` 行,趋势图来自 `game_turn_snapshot` 行。

只读界面,纯查询 `records.db`,不修改数据。`records.db` 不存在时显示空状态提示。

---

## 12. 模式兼容

| 模式 | 处理 |
|---|---|
| 身份局(2-10 人) | 标准路径;`role` 存身份;内奸积分两档生效 |
| 1v1 / 3v3 | `general2` 存副将;3v3 阵营按队;内奸档不生效 |
| 国战 | `role` 存势力;阵营按势力;内奸档不生效 |
| 剧情 / Boss 模式 | `scenario` 存剧情名;阵营按剧情阵营尽力判定 |

`general2` 对单将模式留空。阵营无法明确判定的模式,"对敌伤害"按"对所有非友方"计、"对友伤害"计 0,不阻断记录。

---

## 13. 错误处理

- `records.db` 打不开 / 建表失败 / 写入失败 —— **只记日志,绝不影响游戏**。统计与落库是旁路,任何失败都不能让对局崩溃或卡死。
- 服务端统计:`StatisticsRule` 是只读旁观者,不修改任何对局状态;即便某事件漏统计,最坏结果是某字段偏小,不影响游戏。
- `arg[2]` 缺失或解析失败 —— 客户端跳过本局记录,结算界面回退到原始(只显示胜负)行为。
- 统计字段缺失一律按 0 处理(DB 列 `DEFAULT 0`)。

---

## 14. 验证与成功标准

### 14.1 v1 验收(须全部满足)

| 验收项 | 检验手段 |
|---|---|
| 对局逻辑零影响 | 启用记录前后,标准 8 人身份局走通,无新崩溃 / 卡死 |
| 一局结束生成 1 行 `game` + N 行 `game_player` | 跑一局后查 `records.db` |
| 统计数字合理 | 手动开一局,核对结算界面伤害 / 过牌 / 击杀与实际操作大致吻合 |
| 伤害归属正确 | 用本机玩家打出【南蛮入侵】对孟获在场的局造成伤害,确认伤害计在出牌者名下、不计在孟获名下 |
| 积分规则正确 | 构造内奸单挑获胜 / 内奸打到 1v1 落败 / 普通获胜三种局,核对 `score` 为 2 / 1 / 1 |
| 总分累加正确 | 连打数局,`profile.total_score` == 各局本机 `score` 之和 |
| 增强结算界面显示贡献列 + 本机行高亮 + MVP 标记 | 对局结束目视 |
| 历史浏览界面能列出对局并展开详情 | 开始界面点「对局记录」目视 |
| 势力趋势图正确 | 跑一局,结算界面趋势图回合数与曲线合理、阵亡玩家曲线归 0;`game_turn_snapshot` 行数 == (回合数+1) × 玩家数 |
| 加入别人房也能记录 | 两端各跑一次,加入方 `records.db` 也有该局 |
| DB 失败不影响游戏 | 把 `records.db` 设为只读 / 占用,对局仍正常结束 |

### 14.2 可独立验证的部分

- `score` 计算函数:纯函数(输入身份 / 胜负 / `reached_endgame` → 输出积分),可写单元测试覆盖四种情形。
- `mvp_score` 公式:纯函数,可单元测试。
- DB schema:建表 SQL 可独立跑、查表结构。

### 14.3 v1 不要求

- 每个统计字段绝对精确(连环 / 反伤等近似见 §4.3 已明示)
- 装备生效 / 存在率 / 技能发动次数(归 v2)
- 称号 / 等级(独立 milestone)

---

## 15. 风险与对策

| 风险 | 影响 | 对策 |
|---|---|---|
| 统计代码侵入对局流程引入 bug | 对局崩溃 / 行为变化 | `StatisticsRule` 严格只读,只累加自有结构体,不调任何修改性 `Room` API;§13 错误处理兜底 |
| 伤害归属"卡牌→使用者"映射在卡牌复用 / SkillCard 下出错 | 个别伤害归属错位 | plan 阶段细化映射生命周期;连环 / 反伤近似已 §4.3 明示为可接受 |
| `arg[2]` 体积过大拖慢 game-over 广播 | 结算延迟 | 统计负载仅约 30 字段 × 玩家数,JSON 量很小;实测无问题再考虑退路 `S_COMMAND_GAME_STATISTICS` |
| 结算界面加列后 `QGraphicsScene` 表格放不下 | 显示拥挤 / 溢出 | plan / 实现阶段按实际空间紧凑化或分屏;必要时部分列只在历史详情显示 |
| 阵营判定在国战 / 剧情模式不准 | "对敌 / 对友"统计偏差 | 模式不明时退化为"对所有非友方"(§12),不阻断记录;身份局是主用例,优先保证 |
| 老 `records.db` 与未来 schema 不兼容 | 升级后读不了旧库 | `profile.db_version` 预留;迁移逻辑后续按需加 |
| 改判 / 改判归属难精确挂钩 | `judge_modified` 偏差 | 该字段是次要指标;plan 阶段尽力实现,不精确不阻断 v1 验收 |
| Qt Charts 未安装 / 部署缺 `Qt5Charts.dll` | 编译失败 / 运行缺 DLL | §16 前置依赖已注明需补装组件;`windeployqt` 自动拷 DLL,两个部署目录补齐;构建前确认 Qt Charts 组件已装 |

---

## 16. 新增 / 改动文件清单

**新增**:

| 文件 | 内容 |
|---|---|
| `src/server/game-statistics.h/.cpp` | `GameStatistics` 结构体 + `StatisticsRule` 全局 TriggerSkill |
| `src/client/game-recorder.h/.cpp` | `GameRecorder`,SQLite 建表 / 写入 / 累加总分 |
| `src/dialog/game-record-overview.h/.cpp` | `GameRecordOverview` 历史浏览对话框 |
| `src/ui/game-trend-chart.h/.cpp` | `GameTrendChart`,QtCharts 多折线势力趋势图控件 |

**改动**:

| 文件 | 改动 |
|---|---|
| `src/server/roomthread.cpp` | `RoomThread::run()` 注册 `StatisticsRule` |
| `src/server/room.cpp` | `Room::gameOver` 算积分 / MVP,`arg` 追加 `arg[2]` 统计负载 |
| `src/client/client.cpp` | `Client::gameOver` 解析 `arg[2]`,调 `GameRecorder`,暂存供 UI 取 |
| `src/client/client.h` | 加统计负载 getter |
| `src/ui/roomscene.cpp` | `onGameOver` / `fillTable` 加贡献列、高亮、MVP 标记、总分显示;嵌入 `GameTrendChart` |
| `src/ui/startscene.cpp` | 新增「对局记录」按钮 → 打开 `GameRecordOverview` |
| `QSanguosha.pro` | `SOURCES` / `HEADERS` 注册 4 个新增文件;新增 `QT += charts`(`QT += sql` 已存在) |

**前置依赖**:`QT += charts` 需要 Qt Charts 模块。本机当前 Qt(`mingw73_64`)未安装该组件,需先经 Qt Maintenance Tool 勾选「Qt Charts」(或 aqtinstall 补 `qtcharts`)。部署时 `windeployqt` 会自动拷贝 `Qt5Charts.dll`;x64 / x86 两个部署目录都需带上。

---

## 17. 实施路径建议(供 writing-plans 参考)

建议拆成约 5 个 sub-plan,顺序大致:

1. **数据模型 + GameRecorder** —— SQLite 建表、写入、总分累加;含 schema 与积分 / MVP 纯函数的单元测试。可独立验证,不依赖游戏。
2. **服务端统计** —— `GameStatistics` + `StatisticsRule`,挂事件累加;`Room::gameOver` 算积分 / MVP。
3. **协议打通** —— `gameOver` 打包 `arg[2]`,`Client::gameOver` 解析 + 调 `GameRecorder`。端到端:跑一局能在 `records.db` 看到正确数据。
4. **增强结算界面** —— `RoomScene` 加列、高亮、MVP、总分显示;实现 `GameTrendChart` 并嵌入结算界面。
5. **历史浏览界面** —— `StartScene` 按钮 + `GameRecordOverview` 对话框(含趋势图)。

`GameTrendChart` 在 4 实现、被 4 与 5 复用。每个 sub-plan 独立可验证。1 完成即可单测;3 完成即端到端可用(UI 之前)。

---

## 18. v2 预告(深度效果日志)

v1 之后的「深度效果日志」是独立 milestone,走自己的 spec → plan 流程,内容大致:

- 结构化的逐局事件日志(可查询版录像):每次拆 / 顺手牵羊移动了什么牌、卡牌目标、技能发动记录
- 装备生效次数(八卦阵触发、仁王盾抵挡黑杀、各武器技能发动)
- 装备存在率(各装备在场回合占比)
- 通用技能发动次数

v2 复用 v1 的 `records.db` 与 `StatisticsRule` 框架,扩展新表 / 新字段。

---

**END OF SPEC**
