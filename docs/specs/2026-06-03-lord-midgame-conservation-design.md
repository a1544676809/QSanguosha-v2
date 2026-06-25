# 主公对局中「保留实力」行为设计

> 续 `2026-06-02-lord-early-conservation-design.md`(开局敌我未明保守)。本稿管的是
> **对局中、场上已出现明反贼之后**主公的资源保留与攻击对象约束。

## 一、问题

主公出杀的目标在 `useCardSlash`(`standard_cards-ai.lua:466-485`):把 `self.enemies`
按防御值排序,挨个挑「够得着 + `objectiveLevel>3`」的砍。`self.enemies` 由
`objectiveLevel` 决定 —— 在「忠臣方人数不够」的人数博弈里,它会**把攻击范围内的中立
直接标成 5(敌人)**。于是出现:

- 明反贼 A 在场,但**够不着**(射程判定 `CanToCard` 失败,进不了 `slashNoTarget`);
- 范围内的中立 B 被人数博弈标成敌人(level 5);
- 主公手里有杀,A 砍不到,就把 B 砍了 —— **而 B 可能是忠臣/内奸,造成误伤**。

用户(高玩)要的是:主公在这种局面下**保留实力**,不拿实力去赌一个身份不明的人。

## 二、「保留实力」的完整定义(用户口径)

| 维度 | 规则 |
|---|---|
| **手牌** | 维持在上限(`getMaxCards()`),只动用溢出的牌(沿用现有 `getOverflow` 门控) |
| **尽量用(不算消耗实力)** | 锦囊(非攻击)、防具、+1马、宝物 —— 净增益/防御性的,照用 |
| **留在手里(算实力)** | 武器、-1马 —— 除非弃牌阶段超限被迫弃 |
| **攻击对象** | 身份不明的人**不主动打**,只打**明反贼**;单体攻击锦囊(决斗/借刀)同理 |
| **优先级随人数** | 人多 → 只冲明反贼;人少 → 转防内,反贼+疑似内奸都打 |

## 三、关键定义

- **明反贼**:`sgs.ai_role[名字]=="rebel"`(AI 当前判定为反贼的人;有把握才贴此标签,
  随对局证据收紧)。统计存活的其他玩家里有几个。
- **人多/人少切换**:看**明反贼剩余数**。常量 `sgs.lord_few_rebel = 1`:
  - 明反贼数 **>** 阈值(人多):攻击白名单 = `{rebel}`,只打反贼。
  - 明反贼数 **≤** 阈值(人少,可能有内):攻击白名单 = `{rebel, renegade}`,
    反贼和疑似内奸(`ai_role=="renegade"`)都打 —— 这是「防内」的落地:别把最后的
    反贼秒了让内奸捡漏,而是把内奸也纳入打击面。
  - **无明反贼(明反贼数==0):本规则不接管**,回到开局保守那套(另一份 spec)。

## 四、改动点(全部 lord-only,新增判定函数 + 三处插桩)

### 判定函数(定义在 `smart-ai.lua`,紧挨现有 `getLordThreat`/`isClearThreatToLord`)

```lua
sgs.lord_few_rebel = 1   -- 明反贼 <= 此数 视为人少,转防内(可调)

-- 主公保留实力:是否应跳过对该目标的主动攻击(杀 / 单体攻击锦囊)。
function sgs.lordSkipAttackTarget(self,target)
    if not isLord(self.player) then return false end
    local rebels = 0
    for _,p in sgs.qlist(self.room:getAlivePlayers())do
        if p~=self.player and sgs.ai_role[p:objectName()]=="rebel" then rebels = rebels+1 end
    end
    if rebels==0 then return false end          -- 无明反贼:不接管(开局保守另有逻辑)
    local role = sgs.ai_role[target:objectName()]
    if rebels<=sgs.lord_few_rebel then           -- 人少:反贼 + 疑似内奸 都打(防内)
        return role~="rebel" and role~="renegade"
    end
    return role~="rebel"                          -- 人多:只打反贼
end

-- 主公保留实力:武器/-1马 是否留手(true=留手不装)。装上后能够到某个明反贼才装。
function sgs.lordHoldOffEquip(self,card)
    if not isLord(self.player) then return false end
    local isWeapon  = card:isKindOf("Weapon")
    local isOffHorse= card:isKindOf("OffensiveHorse")
    if not (isWeapon or isOffHorse) then return false end   -- 防具/+1马/宝物 不归此管
    local reach = isWeapon and (sgs.weapon_range[card:getClassName()] or self.player:getAttackRange())
                            or  self.player:getAttackRange()+1   -- -1马 ≈ 攻击距离+1
    for _,p in sgs.qlist(self.room:getAlivePlayers())do
        if p~=self.player and sgs.ai_role[p:objectName()]=="rebel"
        and self.player:distanceTo(p)<=reach then
            return false   -- 装上去够得到明反贼 -> 不留手,装
        end
    end
    return true            -- 够不到任何明反贼 -> 留手
end
```

### A. 出杀目标 —— `standard_cards-ai.lua` `useCardSlash` 敌人循环(466)

```lua
for _,enemy in ipairs(self.enemies)do
    if sgs.lordSkipAttackTarget(self,enemy) then        -- 新增:保留实力,跳过非白名单目标
    elseif self:isGoodTarget(enemy,self.enemies,use.card or card) then
        ...原逻辑...
    end
end
```

效果:有明反贼时主公只把杀招呼给白名单目标;反贼够得着→砍它,够不着→`slashNoTarget`
失败→本回合不出杀(保留)。友军杀(苦肉,460/476)不动 —— 那是有意为之、非误伤。

### B. 单体攻击锦囊

- **决斗** `useCardDuel`(1600、1629 两个目标循环):各加一句
  `if sgs.lordSkipAttackTarget(self,enemy) then continue end`。
- **借刀杀人** `useCardCollateral`:只约束**受害者**(被借刀砍的人)。在挑 `final_enemy`
  的敌人循环(2091-2104)条件里加 `and not sgs.lordSkipAttackTarget(self,enemy2)`。
  借刀的「持械人(from)选择」「友军受害者(苦肉式,2105-2119)」不动 —— 前者是
  缴械逻辑、后者是有意收益。无合法受害者→不借刀→保留。

### C. 武器/-1马留手 —— `smart-ai.lua` `useEquipCard`(6360)

在 needKongcheng/loseEquip 特例(6364)之后、类型分支(6365)之前加:

```lua
if sgs.lordHoldOffEquip(self,card) then return end   -- 主公保留实力:武器/-1马 留手,除非装上够得到明反贼
```

防具/+1马/宝物不受影响(`lordHoldOffEquip` 对它们返回 false),照常评估装备。

## 五、不改动(明确边界)

- **AOE 锦囊**(南蛮/万箭):必然波及全场不明身份,无「只打反贼」可言,走现有
  `getAoeValue` 友伤权衡,本稿不碰。
- **防具 / +1马 / 宝物**:照常用(净增益/防御)。
- **友军杀 / 友军借刀受害者**:苦肉式有意收益,保留。
- **反贼 / 忠臣 / 内奸 三家**:`isLord(self.player)` 守门,路径一字不改。

## 六、副作用与验收

- 全部以 `isLord(self.player)` 为前提,非主公的 `useCardSlash/Duel/Collateral/Equip`
  行为不变 → selfplay(主要是非主公视角的对局流程)回归风险极低。
- 验收:`scripts/run-selfplay-test.ps1`(3 局全 AI)跑通 + 断点视角面板观察主公
  在「有明反贼够不着」时是否保留、武器/-1马是否留手。

## 七、开放参数(实战手感再调)

- `sgs.lord_few_rebel`(默认 1):人少转防内的明反贼阈值。
- 「人少」是否也该考虑存活总人数,而非只看明反贼数(当前只看明反贼数,用户选定)。
- 借刀是否纳入(当前纳入,只约束受害者);若实战发现削弱了缴械价值再撤。

## 八、附:别让主公被「自己人/环境牌」弄死(残局保护)

> 代码当前落在 **luaai-dbg** worktree(便于用断点面板验证),将来随调试器并回 doom。
> 起因:一局 10 人里反贼全灭后,内奸自己打出【闪电】绕场飘到主公头上劈死主公 ——
> 主公一死即判反贼方胜(反贼全灭也算),内奸反而把胜利白送出去。

**统一判定**(`smart-ai.lua`,紧挨 `isLord` 定义):

```lua
-- 主公此刻死亡是否 = 「我输」:忠臣/主公恒真;反贼盼主死则假;
-- 内奸 = 主死=反贼胜=我输,除非此刻只剩主公+我(那样主死=我赢)。
function sgs.wouldLoseIfLordDies(self) ... end
```

挂三处:

- **闪电** `standard_cards-ai.lua` `willUseLightning` 开头:`wouldLoseIfLordDies` 且
  主公血 ≤ 3(闪电固定 3 雷伤、可能致死)→ 直接不打。
- **AOE** `smart-ai.lua` `getAoeValue` 友/敌分类之后:目标是主公且 `wouldLoseIfLordDies`
  且主公血 ≤ 1(AOE 致死)且救不了/无不屈 → `good=good-3000`,盖过对「敌方主公」的
  击杀加成。补「内奸不把主公算友军」时仍轰死主公的缝(原保护只在主公是友军时生效)。
- **求桃** `smart-ai.lua` `askForSinglePeach`:濒死者是主公且 `wouldLoseIfLordDies`
  且我有桃 → 强制救,覆盖「内奸不把主公算友军→走救敌人分支不救」的缝。

**blast radius**:三处皆全角色共用的出牌/救人核心,影响每一局(尤其内奸/忠臣残局)。
selfplay 3 局已跑通;后续用断点面板复看残局确认主公不再被自己人/环境牌送走。
