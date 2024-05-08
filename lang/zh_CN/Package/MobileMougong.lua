-- translation for MobileMouZhi Package

return {
	["mobilemouzhi"] = "谋攻篇·知",
	["mobilemouneng"] = "谋攻篇·能",
	["mobilemouyu"] = "谋攻篇·虞",
	["mobilemoushi"] = "谋攻篇·识",
	["mobilemoutong"] = "谋攻篇·同",

	["mobilemou_sunquan"] = "谋孙权",
	["#mobilemou_sunquan"] = "江东大帝",
	["illustrator:mobilemou_sunquan"] = "",
	["mobilemouzhiheng"] = "制衡",
	[":mobilemouzhiheng"] = "出牌阶段限一次，你可以弃置任意张牌，然后摸等量的牌。若你弃置了所有手牌，额外摸X+1张牌（X为你的“业”标记数），然后弃置一枚“业”标记。",
	["mobilemoutongye"] = "统业",
	[":mobilemoutongye"] = "锁定技，结束阶段开始时，你猜测下个准备阶段开始时，场上装备牌总数与此时相比是否改变。若你猜对，你获得一枚“业”标记，否则你弃置一枚“业”标记。" ..
							"你至多拥有两枚“业”标记",
	["mobilemoutongye:gaibian"] = "装备区内牌数会改变",
	["mobilemoutongye:bubian"] = "装备区内牌数不变",
	["mobilemoutongyegaibian"] = "统业:改变",
	["mobilemoutongyebubian"] = "统业:不变",
	["mobilemouye"] = "业",
	["mobilemoujiuyuan"] = "救援",
	[":mobilemoujiuyuan"] = "主公技，锁定技，其他吴势力角色使用【桃】时，你摸一张牌。其他吴势力角色对你使用【桃】回复的体力+1。",
	
	
	["mobilemou_huangzhong"] = "谋黄忠",
	["#mobilemou_huangzhong"] = "没金铩羽",
	["illustrator:mobilemou_huangzhong"] = "",
	["mobilemouliegong"] = "烈弓",
	[":mobilemouliegong"] = "你使用【杀】可以选择距离不大于此【杀】点数的角色为目标。你使用牌时或成为其他角色使用的牌的目标后，若此牌有花色且花色未被“烈弓”记录，记录此花色。" ..
							"当你使用【杀】指定唯一目标后，你可以展示牌堆顶的X张牌（X为你记录的花色数-1），然后此【杀】伤害+Y（Y为展示牌中被记录的花色），" ..
							"且其不能使用被记录花色的【闪】响应此【杀】。若如此做，此【杀】结算完时，清除“烈弓”的记录。",

	["mobilemou_lvmeng"] = "谋吕蒙",
	["#mobilemou_lvmeng"] = "苍海一笠",
	["illustrator:mobilemou_lvmeng"] = "",
	["mobilemoukeji"] = "克己",
	[":mobilemoukeji"] = "<font color=\"green\"><b>出牌阶段各限一次（“渡江”发动后，改为出牌阶段限一次），</b></font>你可以选择一项：" ..
						"1.弃置一张手牌，获得1点护甲；2.失去1点体力，获得2点护甲。你的手牌上限+X（X为你的护甲值）。若你不处于濒死状态，你不能使用【桃】。" ..
						"\n◆<font color=\"red\"><b>护甲上限为5</b></font>",
	["mobilemoudujiang"] = "渡江",
	[":mobilemoudujiang"] = "觉醒技，准备阶段开始时，若你拥有至少3点护甲，你获得“夺荆”。",
	["#MobileMouDujiang"] = "%from 有 %arg 点护甲，触发“%arg2”觉醒",
	["mobilemouduojing"] = "夺荆",
	[":mobilemouduojing"] = "你使用【杀】指定一名其他角色为目标时，你可以失去1点护甲，令此【杀】无视其防具，然后获得其一张手牌，且此回合可以额外使用一张【杀】。",
	
	["mobilemou_yujin"] = "谋于禁",
	["#mobilemou_yujin"] = "威严毅重",
	["illustrator:mobilemou_yujin"] = "",
	["mobilemouxiayuan"] = "狭援",
	[":mobilemouxiayuan"] = "每轮限一次，其他角色受到伤害后，若此伤害令其失去了全部护甲，你可以弃置两张手牌，令其获得此伤害失去的护甲。\n◆<font color=\"red\"><b>护甲上限为5</b></font>",
	["@mobilemouxiayuan"] = "你可以弃置两张手牌，令%src获得%arg点护甲",
	["mobilemoujieyue"] = "节钺",
	[":mobilemoujieyue"] = "结束阶段开始时，你可以令一名其他角色获得1点护甲，然后其摸两张牌并交给你两张牌。\n◆<font color=\"red\"><b>护甲上限为5</b></font>",
	["@mobilemoujieyue-invoke"] = "你可以令一名其他角色获得1点护甲，然后其摸两张牌并交给你两张牌",
	["@mobilemoujieyue-give"] = "请交给%src两张牌",
	
	["mobilemou_xuhuang"] = "谋徐晃",
	["#mobilemou_xuhuang"] = "泾行截辎",
	["illustrator:mobilemou_xuhuang"] = "",
	["mobilemouduanliang"] = "断粮",
	[":mobilemouduanliang"] = "<font color=\"green\"><b>出牌阶段限两次，</b></font>你可以与一名其他角色进行“谋弈”。\
		围城断粮：你将牌堆顶的一张牌当无距离限制的【兵粮寸断】对其使用。若其判定区内已有【兵粮寸断】，改为获得其一张牌。\
		擂鼓进军：你视为对其使用一张【决斗】。",
	["mobilemouduanliang:weicheng"] = "围城断粮：你将牌堆顶的一张牌当无距离限制的【兵粮寸断】对%src使用。若其判定区内已有【兵粮寸断】，改为获得其一张牌",
	["mobilemouduanliang:leigu"] = "擂鼓进军：你视为对%src使用一张【决斗】。",
	["mobilemouduanliang:weicheng2"] = "阻止 围城断粮：%src将牌堆顶的一张牌当无距离限制的【兵粮寸断】对你使用。若你判定区内已有【兵粮寸断】，改为获得你一张牌",
	["mobilemouduanliang:leigu2"] = "阻止 擂鼓进军：%src视为对你使用一张【决斗】。",
	["mobilemoushipo"] = "势迫",
	[":mobilemoushipo"] = "结束阶段开始时，你可以令一名体力值小于你的角色或所有判定区内有【兵粮寸断】的其他角色选择一项：交给你一张手牌；或受到1点伤害。" ..
							"若你以此法获得了牌，你可以将其中任意张牌交给一名其他角色。",
	["@mobilemoushipo-give"] = "请交给%src一张手牌，否则受到1点伤害",
	["mobilemoushipo:hp"] = "对一名体力值小于你的角色发动“势迫”",
	["mobilemoushipo:judge"] = "对所有判定区内有【兵粮寸断】的其他角色发动“势迫”",
	["@mobilemoushipo-target"] = "请选择一名体力值小于你的角色",
	["@mobilemoushipo"] = "你可以将其中任意张牌交给一名其他角色",
	["#MobileMouShipoInvoke"] = "%from 发动了“%arg”，目标是 %to",
	
	["mobilemou_machao"] = "谋马超",
	["#mobilemou_machao"] = "组戎负勇",
	["illustrator:mobilemou_machao"] = "",
	["mobilemoutieqi"] = "铁骑",
	[":mobilemoutieqi"] = "你使用【杀】指定其他角色为目标时，你可令其本回合内非锁定技无效、不能使用【闪】响应此【杀】，然后你与其进行“谋弈”。\
		直取敌营：你获得其一张牌。\
		扰阵疲敌：你摸两张牌。",
	["mobilemoutieqi:zhiqu"] = "直取敌营：你获得%src一张牌。",
	["mobilemoutieqi:raozhen"] = "扰阵疲敌：你摸两张牌。",
	["mobilemoutieqi:zhiqu2"] = "阻止 直取敌营：%src获得你一张牌。",
	["mobilemoutieqi:raozhen2"] = "阻止 扰阵疲敌：%src摸两张牌。",

	["mobilemou_huaxiong"] = "谋华雄",
	["#mobilemou_huaxiong"] = "跋扈雄狮",
	["illustrator:mobilemou_huaxiong"] = "",
	["mobilemouyangwei"] = "扬威",
	[":mobilemouyangwei"] = "出牌阶段限一次，你可以摸两张牌并获得以下效果直到此阶段结束：你可以额外使用一张【杀】、使用【杀】无距离限制且无视防具，然后你不能发动此技能直到下回合结束阶段开始时。",

	["mobilemou_xiahoudun"] = "谋夏侯惇",
	["#mobilemou_xiahoudun"] = "独目的罗刹",
	["illustrator:mobilemou_xiahoudun"] = "",
	["mobilemouganglie"] = "刚烈",--一军之帅，岂惧暗箭之伤。/宁陨沙场，不容折悔。
	[":mobilemouganglie"] = "出牌阶段，你可以对一名对你造成过伤害的角色造成2点伤害（每名角色限一次）。",
	["mobilemouqingjian"] = "清俭",--如今乱世，还是当以俭治军。/浮奢之举，非是正道。
	[":mobilemouqingjian"] = "当一张牌不因使用而置入弃牌堆时，若你武将牌上的“清俭”牌的数量不大于X（X为你的体力值-1且至少为1），你将此牌置于你的武将牌上，称为“清俭”（出牌阶段结束时，你将“清俭”牌分配给任意角色）。",
	["mobilemouqingjian0"] = "清俭：请将这些牌分配给任意角色",
	--急攻盲进，实是有愧丞相……
	
}
