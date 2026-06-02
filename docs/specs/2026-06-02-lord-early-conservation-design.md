# 主公开局保留实力 + 明确威胁先手压制(座位/距离/爆发)设计稿

**目标:** 主公在「敌我未明」的开局**默认保守** —— 不再造假想敌去攻击随机中立角色,保留实力(装防具、放正收益 AOE、按价值偷拆即可);**但**当场上出现「明确威胁」(够得着主公的爆发将、或手牌多的下家)时,**先手压制**掉它 —— 且压谁要看座位次序(越靠前/下家方向越优先)、与自己的物理距离(越近越优先)、对方爆发能力(分档加权)。

**适用范围:** 仅主公(`role=="lord"`)。其它身份、其它模式(1v1/3v3/国战无主公)一律保持现状不动 —— 这条隔离是为了把对 selfplay / NN 训练数据分布的影响面压到最小。

**改动形态:** 纯 Lua,集中在 `lua/ai/smart-ai.lua` **一处兜底调用点** + 两个新增辅助(一张**可调权重的爆发技能表**、一个打分函数)。**不碰全局 `getValue` / `getDefense` / `getDefenseSlash`**。

---

## 一、问题:主公开局为什么乱打

### 现状代码

`SmartAI:updatePlayers`(`smart-ai.lua:1445`)每次决策前重建 `self.friends` / `self.enemies` / `neutrality`。常规对局(`RolePredictable=false`)走 else 分支,末尾有一段「兜底」:

```lua
-- smart-ai.lua:1503-1507(else 分支)
if #self.enemies<#neutrality
and #self.toUse<3 and self:getOverflow()>0 then
    table.sort(neutrality,sgs.ai_compare_funcs.chaofeng)   -- 按 getDefense 升序
    table.insert(self.enemies,neutrality[#neutrality])     -- 取防御值最高的那个塞进 enemies
end
```

含义:当「已识别敌人数 < 中立数」且「这回合还没怎么出牌」且「手牌溢出(超过手牌上限)」时,**人为造一个假想敌**塞进 `self.enemies`。单体攻击(杀/决斗/火攻)的目标全部来自 `self.enemies`,全场中立、`self.enemies` 本应为空时,正是这段硬塞了目标,主公才会开局拿杀点一个随机中立。

`getDefense`(`smart-ai.lua:300`)人性化分支在 `405` 行带了一个座位项 `defense+(aliveCount-(seat差)%aliveCount)/4`,让主公下家方向防御值更高,所以兜底取「防御最高」其实已经偏向下家 —— 但权重只除以 4(约 1 点血),容易被盖过,也完全没有「距离 / 爆发」维度(`sgs.ai_chaofeng` 是空表、没人消费,指望不上)。

### 三个毛病

1. **开局即耗牌**:那段兜底假想敌是主公开局乱点中立的根源。AOE 和偷拆**不依赖**它(见「副作用核对」),所以问题根源就是这一处注入。
2. **座位权重偏弱**:`/4` 太轻,偶尔不是打下家而是打了末位(主公上家)忠臣 —— 正是「一上来被末位忠臣搞残」。
3. **没有距离 / 爆发维度**:身边能连续高输出的爆发将(黄盖/张飞)威胁理应更高,现在毫无体现。

---

## 二、设计

把「是否造假想敌」「造哪个」两件事都收敛到上面那一处兜底调用点,只对主公改写。这样「保守」与「威胁排序」天然一致,改动面只有一处。

### 主公兜底逻辑改写(默认保守 + 明确威胁先手压制)

对主公,在 `#self.enemies==0`(真正敌我未明)且手牌溢出的兜底场景:

1. 遍历所有中立,凡满足**「明确威胁」闸门**(任一即可)的,算候选:
   - **爆发将且够得着主公**:该角色带 `sgs.aggressive_skill`(下见可调表)里的技能,且 `target:inMyAttackRange(lord)` 为真(下回合能直接打到主公);**或**
   - **下家压力**:该角色是主公**下家**(座位步数 `step==1`,最快行动)且手牌数 ≥ 主公手牌上限(下回合能连续输出)。
2. 候选里用打分函数 `sgs.getLordThreat` 取**威胁最高**的那个,注入 `self.enemies` → 先手压制它。
3. **没有任何候选 → 什么都不注入 → 保留实力。** 这是「默认保守」:平时不打中立,只在出现明确威胁时才出手。

> **这是「默认保守」,不是「绝对保守」** —— 身边真有够得着的张飞/黄盖,或下家攥一手牌,主公会先手处理;否则一律龟着装备/AOE/按价值偷拆。

只要场上出现哪怕一个已识别敌人(`#self.enemies>0`),整段逻辑失效、恢复常规进攻 —— `#self.enemies==0` 自限,身份一旦明朗主公就正常打。

### 打分函数 `sgs.getLordThreat`(座位 / 距离 / 爆发)

量化三维,权重均为可调常量,用来在多个明确威胁候选里挑最该压的那个:

```lua
-- 伪代码;W_SEAT / W_NEAR / W_BURST 为文件顶部可调常量
function sgs.getLordThreat(self, target)
    local lord = self.player
    local n    = lord:aliveCount()
    local step = (target:getSeat() - lord:getSeat()) % n   -- 1=下家(最快行动) … n-1=上家(末位)
    if step == 0 then return 0 end
    local seat = (n - step) / (n - 1)                       -- 下家≈1,末位≈~0:越靠前越高
    local dist = math.max(target:distanceTo(lord), 1)
    local near = 1 / dist                                   -- 离主公越近越高
    -- 爆发:取该将所带爆发技能里的最高档权重
    local burst = 0
    for sk,w in pairs(sgs.aggressive_skill) do
        if target:hasSkill(sk) and w>burst then burst = w end
    end
    burst = burst * (1 + target:getHandcardNum() * 0.15)    -- 手牌越多越能连发,放大爆发
    local power = target:getHp() + target:getHandcardNum()*0.5   -- 基础战力
    return power * (1 + W_SEAT*seat + W_NEAR*near + W_BURST*burst)
end
```

座位维度比全局 `getDefense` 的 `/4` 权重明显更高,正是你要的「调高座位权重」,但**只作用于主公这一处先手判断,不动全局 `getDefense`**。

### 可调权重的爆发技能表 `sgs.aggressive_skill`

按你的要求改成**分档可调的表**(技能 → 权重),放在 `smart-ai.lua` 现有技能清单区(`107~146` 那一片)。同档共用一个常量,调实战手感时改常量值、或把某技能挪到别的档即可:

```lua
-- 爆发威胁分档(数值可调;同档共用一个常量)
local BURST_T1 = 1.0   -- 一档:咆哮、奇袭
local BURST_T2 = 1.5   -- 二档(稍高):黄月英(集智)、双雄 这类补牌多→出杀次数多
local BURST_T3 = 2.0   -- 三档(最高):铁骑、猎弓、无双、苦肉 这类锁定/无视防御/换血连杀

sgs.aggressive_skill = {
    -- 一档 咆哮系 / 奇袭                         (张飞:无限出杀;甘宁奇袭:黑牌当拆破防)
    paoxiao = BURST_T1, tenyearpaoxiao = BURST_T1, olpaoxiao = BURST_T1,
    qixi = BURST_T1,    -- 奇袭(注意是 qixi=甘宁,不是 qianxi=潜袭)

    -- 二档 补牌→连续出杀
    jizhi = BURST_T2,        -- 黄月英 集智
    shuangxiong = BURST_T2,  -- 双雄

    -- 三档 锁定 / 无视防御 / 换血连杀
    tieji = BURST_T3,        -- 铁骑
    liegong = BURST_T3,      -- 猎弓/烈弓(ID 待核对)
    wushuang = BURST_T3,     -- 无双
    kurou = BURST_T3, tenyearkurou = BURST_T3,  -- 苦肉(黄盖:换血连杀,你最早举的例子)
}
```

**已按你的话剔除 `wusheng`(武圣)、`longdan`(龙胆)、`mashu`(马术)—— 不算爆发。**

几个需要你/实现时确认的点:
- **`无双` 的归档**:你一句话里既说「黄月英、双雄、无双稍微高点」又说「铁骑、猎弓、无双同一权重」。我按后者把 `无双` 放进**三档**(它强制双闪、爆发性强,跟铁骑/猎弓同性质)。要挪回二档改一行即可。
- **技能内部 ID 已核对**:奇袭 = `qixi`(甘宁;最初误填的 `qianxi` 其实是潜袭,已纠正)、猎弓 = `liegong`(黄忠)、苦肉含 `kurou`/`tenyearkurou`,均已确认存在。填错 ID 只贡献 0 权重,不影响其它 AI、不会崩。
- 这是初版,你是高玩,清单和档位值大概率要按实战增删调整。

---

## 三、副作用核对(为什么安全)

- **AOE 不会因为没了假想敌就不放**:`getAoeValue`(`smart-ai.lua:4576`)目标全是中立时,命中收益判定 `isEffective_F+isEffective_E<1` 直接返回约 0;AOE 使用本就闸在 `getAoeValue>0`。全场中立时 AOE 本来就休眠,**只在出现敌人、收益转正后才放** —— 与「有正收益才放」一致。
- **控制牌本就按价值、不依赖 enemies**:`useCardSnatch`(`standard_cards-ai.lua:1798`)遍历**所有**其他玩家按价值挑目标(偷桃/酒、危险装备、判定区牌),不要求是 enemy。「只对高价值中立放行」基本是现有行为,不破坏。
- **装备/回血**:走各自价值判断,与 enemies 名单无关,照常。

→ 单体攻击是唯一真正依赖那段兜底假想敌的路径;改写它,正好且只把「乱点中立」这一件事接管。

---

## 四、落地点

| 文件 | 位置 | 改动 |
|---|---|---|
| `lua/ai/smart-ai.lua` | `107~146` 技能清单区 | 新增可调权重表 `sgs.aggressive_skill` + 三个档位常量 |
| `lua/ai/smart-ai.lua` | `getDefense` 函数附近合适处 | 新增 `sgs.getLordThreat(self,target)` + `W_SEAT/W_NEAR/W_BURST` 常量 |
| `lua/ai/smart-ai.lua` | `1503-1507` 兜底块 | 对 `isLord(self.player) and #self.enemies==0` 改写为「明确威胁闸门 + getLordThreat 取最高 / 否则不注入」;其余分支保持原样 |

兜底块改写示意:

```lua
if #self.enemies<#neutrality
and #self.toUse<3 and self:getOverflow()>0 then
    if isLord(self.player) and #self.enemies==0 then
        -- 主公敌我未明:默认保守,仅明确威胁才先手压制
        local pick, best = nil, -1
        for _,p in ipairs(neutrality) do
            if isClearThreatToLord(self, p) then      -- 上面两条 boolean 闸门
                local s = sgs.getLordThreat(self, p)
                if s>best then best, pick = s, p end
            end
        end
        if pick then table.insert(self.enemies, pick) end   -- 无候选 → 不注入 → 保留实力
    else
        table.sort(neutrality,sgs.ai_compare_funcs.chaofeng)
        table.insert(self.enemies,neutrality[#neutrality])
    end
end
```

`isClearThreatToLord` 与 `getLordThreat` 都是新增辅助,只在此处被调用。

---

## 五、待你拍板/实现时确认

1. **「明确威胁」闸门的两条**:(a) 爆发将 + 够得着主公(`inMyAttackRange`);(b) 下家 + 手牌 ≥ 主公手牌上限。够不够、要不要加/减条件?
2. **`无双` 归到三档**(跟铁骑/猎弓同权重)—— 我的判断,可一行挪回二档。
3. **档位默认值 `T1=1.0 / T2=1.5 / T3=2.0` 与 `W_SEAT / W_NEAR / W_BURST`** —— 先给默认,靠断点视角面板实测主公的目标顺序再调。
4. **技能 ID 已核对落定**(奇袭=`qixi`、猎弓=`liegong`、苦肉=`kurou`/`tenyearkurou` 等均确认存在)。

---

## 六、验收方式

不写单测(AI/玩法类按 `feedback_minimal_tests` 走数据/实战验收):

- **断点视角面板**:主公回合开始打断点,直接看 `self.enemies` 是否为空(无威胁→保守生效)、或注入了哪个中立(威胁排序对不对:下家/近身/爆发将在前)。最直观。
- **实战观察**:开几局看主公开局是否还乱点中立、是否会先手处理身边爆发将/下家、是否优先压前位而非末位。
- **selfplay 回归**:`scripts/run-selfplay-test.ps1`(需先 `build.ps1 -Deploy`)跑通,确认没把对局跑崩。

部署:纯 Lua,`scripts/build.ps1 -Deploy` 即可,无需重编 C++。
