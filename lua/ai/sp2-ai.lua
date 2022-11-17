--问计
sgs.ai_skill_playerchosen.wenji = function(self, targets)
	targets = sgs.QList2Table(targets)
	self:sort(targets, "handcard")
	for _,p in ipairs(targets) do
		if self:isEnemy(p) and not self:doNotDiscard(p, "he") then
			return p
		end
	end
	targets = sgs.reverse(targets)
	for _,p in ipairs(targets) do
		if self:isFriend(p) and self:doNotDiscard(p, "he") then
			return p
		end
	end
	for _,p in ipairs(targets) do
		if self:isFriend(p) and p:hasSkills(sgs.lose_equip_skill) and (p:getEquips():length() > 1 or p:getPile("wooden_ox"):isEmpty()) then
			return p
		end
	end
	for _,p in ipairs(targets) do
		if self:isFriend(p) and self:getOverflow(p) > 0 then
			return p
		end
	end
	return nil
end

sgs.ai_playerchosen_intention.wenji = function(self, from, to)
	if sgs.turncount <= 1 then
		sgs.updateIntention(from, to, 80)
	end
end

sgs.ai_skill_cardask["wenji-give"] = function(self, data, pattern, target, target2)
	local from = data:toPlayer()
	if self:needToThrowArmor() then return "$" .. self.player:getArmor():getEffectiveId() end
	if self.player:hasSkills(sgs.lose_equip_skill) then
		local id = self:disEquip(true)
		if id then return "$" .. id end
	end
	local cards = sgs.QList2Table(self.player:getCards("he"))
	
	if self:isFriend(from) then
		local enemies = sgs.SPlayerList()
		for _,p in ipairs(self:getEnemies(from)) do
			enemies:append(p)
		end
		
		self:sortByUseValue(cards)
		for _,c in ipairs(cards) do
			if c:isDamageCard() and not c:isKindOf("Lightning") and from:canUse(c, enemies) then
				return "$" .. c:getEffectiveId()
			end
		end
		for _,c in ipairs(cards) do
			if from:canUse(c, enemies) then
				return "$" .. c:getEffectiveId()
			end
		end
		if self.player:hasSkills(sgs.lose_equip_skill) then
			local id = self:disEquip(true)
			if id then return "$" .. id end
		end
		for _,c in ipairs(cards) do
			if from:canUse(c) then
				return "$" .. c:getEffectiveId()
			end
		end
		return "$" .. cards[1]:getEffectiveId()
	else
		self:sortByUseValue(cards, true)
		for _,c in ipairs(cards) do
			if c:isKindOf("Peach") or (c:isDamageCard() and not c:isKindOf("Lightning")) then continue end
			if not from:canUse(c) then
				return "$" .. c:getEffectiveId()
			end
		end
		for _,c in ipairs(cards) do
			if c:isKindOf("Peach") or (c:isDamageCard() and not c:isKindOf("Lightning")) then continue end
			return "$" .. c:getEffectiveId()
		end
		return "$" .. cards[1]:getEffectiveId()
	end
	return "."
end

--屯江
sgs.ai_skill_invoke.tunjiang = function(self, data)
	return self:canDraw()
end

--掠命
local lveming_skill = {}
lveming_skill.name = "lveming"
table.insert(sgs.ai_skills, lveming_skill)
lveming_skill.getTurnUseCard = function(self, inclusive)
	if not self.player:hasUsed("LvemingCard") then
		return sgs.Card_Parse("@LvemingCard=.")
	end
end

sgs.ai_skill_use_func.LvemingCard = function(card, use, self)
	self:updatePlayers()
	self:sort(self.friends_noself, "defense")
	for _, friend in ipairs(self.friends_noself) do
		if friend:getEquips():length() < self.player:getEquips():length() then
			if ((friend:isNude() and not friend:isAllNude() and not friend:containsTrick("YanxiaoCard")) or
				(friend:isKongcheng() and friend:getJudgingArea():isEmpty() and self:needToThrowArmor(friend) and friend:getEquips():length() == 1) or
				(friend:getJudgingArea():isEmpty() and friend:getEquips():isEmpty() and self:needToThrowLastHandcard(friend))) then
				use.card = card
				if use.to then use.to:append(friend) return end
			end
		end
	end
	self:sort(self.enemies, "defense")
	self.enemies = sgs.reverse(self.enemies)
	for _, enemy in ipairs(self.enemies) do
		if enemy:getEquips():length() < self.player:getEquips():length() and not enemy:isNude() and not self:doNotDiscard(enemy, "he") then
			use.card = card
			if use.to then use.to:append(enemy) return end
		end
	end
	for _, enemy in ipairs(self.enemies) do
		if enemy:getEquips():length() < self.player:getEquips():length() and enemy:isNude() then
			use.card = card
			if use.to then use.to:append(enemy) return end
		end
	end
end

sgs.ai_use_priority.LvemingCard = 7
sgs.ai_use_value.LvemingCard = 7

sgs.ai_card_intention.LvemingCard = function(self, card, from, tos)
	local to = tos[1]
	if ((to:isNude() and not to:isAllNude() and not to:containsTrick("YanxiaoCard")) or
		(to:isKongcheng() and to:getJudgingArea():isEmpty() and self:needToThrowArmor(to) and to:getEquips():length() == 1) or
		(to:getJudgingArea():isEmpty() and to:getEquips():isEmpty() and self:needToThrowLastHandcard(to))) then
		sgs.updateIntention(from, to, -80)
	else
		sgs.updateIntention(from, to, 80)
	end
end

sgs.ai_skill_choice.lveming = function(self, choices, data)
	local items = choices:split("+")
	for _, p in sgs.qlist(self.room:getAlivePlayers()) do
		if p:hasSkill("zhenyi") and p:getMark("@flziwei") > 0 and self:isEnemy(p) then
			local zhenyi_items = {}
			for _, item in ipairs(items) do
				if tonumber(item) ~= 5 then
					table.insert(zhenyi_items, item)
				end
			end
			return zhenyi_items[math.random(1,#zhenyi_items)]
		end
	end
	return items[math.random(1,#items)]
end

--屯军
function getTunjunEquipNum(player)
	local num = 0
	for i = 0, 4 do
		if player:hasEquipArea(i) and not player:getEquip(i) then
			num = num + 1
		end
	end
	return num
end

local compareByEquipNum = function(a, b)
	return getTunjunEquipNum(a) > getTunjunEquipNum(b)
end

local tunjun_skill = {}
tunjun_skill.name = "tunjun"
table.insert(sgs.ai_skills, tunjun_skill)
tunjun_skill.getTurnUseCard = function(self, inclusive)
	if self.player:getMark("@tunjunMark") <= 0 then return end
	local friends = {}
	for _, p in ipairs(self.friends) do
		if p:hasEquipArea() then
			table.insert(friends, p)
		end
	end
	if #friends == 0 then return end
	table.sort(friends, compareByEquipNum)
	
	self.tunjun_target = nil
	for _, p in ipairs(friends) do
		if self:isWeak(p) and ((p:hasEquipArea(1) and not p:getEquip(1)) or (p:hasEquipArea(2) and not p:getEquip(2))) then
			self.tunjun_target = p
			return sgs.Card_Parse("@TunjunCard=.")
		end
	end
	
	if self.player:getMark("&lveming") >= getTunjunEquipNum(friends[1]) then
		return sgs.Card_Parse("@TunjunCard=.")
	end
	if self.player:getMark("&lveming") > 2 then
		return sgs.Card_Parse("@TunjunCard=.")
	end
end

sgs.ai_skill_use_func.TunjunCard = function(card, use, self)
	if self.tunjun_target then
		use.card = card
		if use.to then use.to:append(self.tunjun_target) return end
	end
	
	self:updatePlayers()
	local friends = {}
	for _, p in ipairs(self.friends) do
		if p:hasEquipArea() then
			table.insert(friends, p)
		end
	end
	table.sort(friends, compareByEquipNum)
	for _, friend in ipairs(friends) do
		if getTunjunEquipNum(friend) >= self.player:getMark("&lveming") then
			use.card = card
			if use.to then use.to:append(friend) return end
		end
	end
	for _, friend in ipairs(friends) do
		if friend:hasSkills(sgs.lose_equip_skill) and not friend:getEquips():isEmpty() then
			use.card = card
			if use.to then use.to:append(friend) return end
		end
	end
	for _, friend in ipairs(friends) do
		if friend:hasSkills(sgs.lose_equip_skill) then
			use.card = card
			if use.to then use.to:append(friend) return end
		end
	end
	for _, friend in ipairs(friends) do
		use.card = card
		if use.to then use.to:append(friend) return end
	end
end

sgs.ai_use_priority.TunjunCard = sgs.ai_use_priority.LvemingCard - 0.1
sgs.ai_use_value.TunjunCard = 7
sgs.ai_card_intention.TunjunCard = -80

--散文
sgs.ai_skill_invoke.sanwen = function(self, data)
	local ids = data:toIntList()
	for _,id in sgs.qlist(ids) do
		if sgs.Sanguosha:getCard(id):isKindOf("Peach") and self:isWeak(self.friends) then
			return false
		end
	end
	return true
end

--七哀
sgs.ai_skill_invoke.qiai = true

sgs.ai_skill_cardask["qiai-give"] = function(self, data, pattern, target, target2)
	local player = data:toPlayer()
	local cards = sgs.QList2Table(self.player:getCards("he"))
	self:sortByKeepValue(cards)
	if self:isFriend(player) then
		for _, c in ipairs(cards) do
			if isCard("Peach", c, player) or isCard("Analeptic", c, player) then
				return "$" .. c:getEffectiveId()
			end
		end
	else
		for _, c in ipairs(cards) do
			if isCard("Peach", c, player) or isCard("Analeptic", c, player) then continue end
			return "$" .. c:getEffectiveId()
		end
	end
	return "$" .. cards[1]:getEffectiveId()
end

--登楼
sgs.ai_skill_invoke.denglou = true

sgs.ai_skill_use["@@denglou!"] = function(self, prompt, method)
	local ids = self.player:property("denglou_ids"):toString():split("+")
	local cards = {}
	for _,id in ipairs(ids) do
		table.insert(cards, sgs.Sanguosha:getCard(tonumber(id)))
	end
	
	self:sortByDynamicUsePriority(cards)
	if cards[1]:targetFixed() and self.player:canUse(cards[1]) then
		return "@DenglouCard=" .. cards[1]:getEffectiveId()
	elseif not cards[1]:targetFixed() then
		local dummy_use = { isDummy = true, to = sgs.SPlayerList(), current_targets = {} }
		self:useCardByClassName(cards[1], dummy_use)
		if dummy_use.card and dummy_use.to:length() > 0 then
			local tos = {}
			for _,p in sgs.qlist(dummy_use.to) do
				table.insert(tos, p:objectName())
			end
			return "@DenglouCard=" .. cards[1]:getEffectiveId() .. "->" .. table.concat(tos, "+")
		end
	end
	return "."
end

--备战
sgs.ai_skill_playerchosen.beizhan = function(self, targets)
	local friends = {}
	for _,p in ipairs(self.friends) do
		if self:canDraw(p) and math.min(5, p:getMaxHp()) - p:getHandcardNum() > 0 then table.insert(friends, p) end
	end
	if #friends > 0 then
		local beizhansort = function(a, b)
			local c1 = math.max(0, math.min(5, a:getMaxHp()) - a:getHandcardNum())
			local c2 = math.max(0, math.min(5, b:getMaxHp()) - b:getHandcardNum())
			return c1 > c2
		end
		table.sort(friends, beizhansort)
		return friends[1]
	end
	for _, p in ipairs(self.enemies) do
		if math.min(5, p:getMaxHp()) - p:getHandcardNum() <= 0 or hasManjuanEffect(p) then
			return p
		end
	end
	for _, p in ipairs(self.enemies) do
		if self:needKongcheng(p, true) and math.min(5, p:getMaxHp()) - p:getHandcardNum() <= 1 and self:getEnemyNumBySeat(self.player, p, p) > 0 then
			return p
		end
	end
	return nil
end

--守邺
sgs.ai_skill_invoke.mobileshouye = function(self, data)
	local use = self.player:getTag("mobileshouyeForAI"):toCardUse()
	if not use then return false end
	if self:isFriend(use.from) then return false end
	if use.card:isKindOf("GlobalEffect") or use.card:isKindOf("Peach") or use.card:isKindOf("ExNihilo") or use.card:isKindOf("Analeptic") then return false end
	return true
end

sgs.ai_skill_choice.mobileshouye = function(self, choices, data)
	choices = choices:split("+")
	return choices[math.random(1, #choices)]
end

--烈直
sgs.ai_skill_use["@@mobileliezhi"] = function(self, prompt)
	local targets = self:findPlayerToDiscard("hej", false, true, nil, true)
	if #targets > 0 then
		local tos = {}
		for i = 1, math.min(2, #targets) do
			table.insert(tos, targets[i]:objectName())
		end
		return "@MobileLiezhiCard=.->" .. table.concat(tos, "+")
	end
	return "."
end

--悍勇
sgs.ai_skill_invoke.hanyong = function(self, data)
	local use = data:toCardUse()
	local earnings = 0
	local need = nil
	if use.card:isKindOf("SavageAssault") then need = "Slash"
	elseif use.card:isKindOf("ArcheryAttack") then need = "Jink" end
	if not need then return false end
	
	for _, enemy in ipairs(self.enemies) do
		if self:hasTrickEffective(use.card, enemy, from) and not enemy:hasArmorEffect("vine") and self:damageIsEffective(enemy, sgs.DamageStruct_Normal, self.player) and
			getCardsNum(need, enemy, self.player) == 0 then
			earnings = earnings + 1
			if self:isWeak(enemy) then
				earnings = earnings + 1
			end
			if self:hasEightDiagramEffect(enemy) and need == "Jink" then
				earnings = earnings - 1
			end
		end
	end
	for _, friend in ipairs(self.friends_noself) do
		if not friend:hasArmorEffect("vine") and self:hasTrickEffective(use.card, friend, from) and self:damageIsEffective(friend, sgs.DamageStruct_Normal, self.player) and
			getCardsNum(need, friend, self.player) == 0 then
			earnings = earnings - 1
			if self:isWeak(friend) then
				earnings = earnings - 1
			end
			if self:hasEightDiagramEffect(friend) and need == "Jink" then
				earnings = earnings + 1
			end
		else
			earnings = earnings + 1
		end
	end
	return earnings >= 0
end

--狼袭
sgs.ai_skill_playerchosen.langxi = function(self, targets)
	local tos = self:findPlayerToDamage(2, self.player, DamageStruct_Normal, targets, false, 0, true)
	if #tos > 0 then
		for _, p in ipairs(tos) do
			if self:cantDamageMore(self.player, p) then continue end
			return p
		end
		return tos[1]
	end
	return nil
end

--亦算

--兴乱

--贪狈

--伺盗

--荐杰

--荐杰火计

--荐杰连环

--荐杰业炎

--称好

--焚心

--袭营

--乱战

--内伐

--锋略

--谋识

--击虚

--戡难

--集军

--方统

--奋钺

--截刀

--虚猲

--利熏

--馈珠

--义襄

--揖让

--评才

--持节

--外使

--忍涉

--血卫

--执义

--第二版执义

--急盟

--率言

--托孤

--擅专

--第二版托孤

--诤荐

--告援

--让节

--义争

--知略

--威风

--治严

--锦帆

--射却

--图射

--立牧

--奋音

--力激

--决死

--间书

--拥嫡

--第二版拥嫡

--雪恨

--武继

--应援

--手杀应援

--鸩毒

--戚乱

--励战

--伪溃

--影箭

--募兵

--资取

--调令

--谋诛

--备诛

--承诏

--咒缚

--流矢

--同疾

--败移

--景略

--擅立

--弘仪

--劝封

--度断

--共损

--周旋



