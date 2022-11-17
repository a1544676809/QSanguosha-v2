sgs.weapon_range.SPMoonSpear = 3

sgs.ai_skill_playerchosen.sp_moonspear = function(self, targets)
	targets = sgs.QList2Table(targets)
	self:sort(targets, "defense")
	for _, target in ipairs(targets) do
		if self:isEnemy(target) and self:damageIsEffective(target) and sgs.isGoodTarget(target, targets, self) then
			return target
		end
	end
	return nil
end

sgs.ai_playerchosen_intention.sp_moonspear = 80

function sgs.ai_slash_prohibit.weidi(self, from, to, card)
	local lord = self.room:getLord()
	if not lord then return false end
	if to:isLord() then return false end
	for _, askill in sgs.qlist(lord:getVisibleSkillList(true)) do
		if askill:objectName() ~= "weidi" and askill:isLordSkill() then
			local filter = sgs.ai_slash_prohibit[askill:objectName()]
			if type(filter) == "function" and filter(self, from, to, card) then return true end
		end
	end
end

sgs.ai_skill_use["@jijiang"] = function(self, prompt)
	if self.player:hasFlag("Global_JijiangFailed") then return "." end
	local card = sgs.Card_Parse("@JijiangCard=.")
	local dummy_use = { isDummy = true }
	self:useSkillCard(card, dummy_use)
	if dummy_use.card then
		local jijiang = {}
		if sgs.jijiangtarget then
			for _, p in ipairs(sgs.jijiangtarget) do
				table.insert(jijiang, p:objectName())
			end
			return "@JijiangCard=.->" .. table.concat(jijiang, "+")
		end
	end
	return "."
end

--[[
	技能：庸肆（弃牌部分）
	备注：为了解决场上有古锭刀时弃白银狮子的问题而重写此弃牌方案。
]]--
sgs.ai_skill_discard.yongsi = function(self, discard_num, min_num, optional, include_equip)
	if optional then
		return {}
	end
	local flag = "h"
	local equips = self.player:getEquips()
	if include_equip and not (equips:isEmpty() or self.player:isJilei(equips:first())) then flag = flag .. "e" end
	local cards = self.player:getCards(flag)
	local to_discard = {}
	cards = sgs.QList2Table(cards)
	local aux_func = function(card)
		local place = self.room:getCardPlace(card:getEffectiveId())
		if place == sgs.Player_PlaceEquip then
			if card:isKindOf("SilverLion") then
				local players = self.room:getOtherPlayers(self.player)
				for _,p in sgs.qlist(players) do
					local blade = p:getWeapon()
					if blade and blade:isKindOf("GudingBlade") then
						if p:inMyAttackRange(self.player) then
							if self:isEnemy(p, self.player) then
								return 6
							end
						else
							break --因为只有一把古锭刀，检测到有人装备了，其他人就不会再装备了，此时可跳出检测。
						end
					end
				end
				if self.player:isWounded() then
					return -2
				end
			elseif card:isKindOf("Weapon") and self.player:getHandcardNum() < discard_num + 2 and not self:needKongcheng() then return 0
			elseif card:isKindOf("OffensiveHorse") and self.player:getHandcardNum() < discard_num + 2 and not self:needKongcheng() then return 0
			elseif card:isKindOf("OffensiveHorse") then return 1
			elseif card:isKindOf("Weapon") then return 2
			elseif card:isKindOf("DefensiveHorse") then return 3
			elseif self:hasSkills("bazhen|yizhong") and card:isKindOf("Armor") then return 0
			elseif card:isKindOf("Armor") then
				return 4
			end
		elseif self:hasSkills(sgs.lose_equip_skill) then
			return 5
		else
			return 0
		end
		return 0
	end
	local compare_func = function(a, b)
		if aux_func(a) ~= aux_func(b) then return aux_func(a) < aux_func(b) end
		return self:getKeepValue(a) < self:getKeepValue(b)
	end

	table.sort(cards, compare_func)
	local least = min_num
	if discard_num - min_num > 1 then
		least = discard_num -1
	end
	for _, card in ipairs(cards) do
		if not self.player:isJilei(card) then
			table.insert(to_discard, card:getId())
		end
		if (self.player:hasSkill("qinyin") and #to_discard >= least) or #to_discard >= discard_num then
			break
		end
	end
	return to_discard
end

sgs.ai_skill_invoke.danlao = function(self, data)
	local effect = data:toCardUse()
	local current = self.room:getCurrent()
	if effect.card:isKindOf("GodSalvation") and self.player:isWounded() or effect.card:isKindOf("ExNihilo") then
		return false
	elseif effect.card:isKindOf("AmazingGrace") and
		(self.player:getSeat() - current:getSeat()) % (global_room:alivePlayerCount()) < global_room:alivePlayerCount()/2 then
		return false
	else
		return true
	end
end

sgs.ai_skill_invoke.jilei = function(self, data)
	local damage = data:toDamage()
	if not damage then return false end
	self.jilei_source = damage.from
	return self:isEnemy(damage.from)
end

sgs.ai_skill_choice.jilei = function(self, choices)
	local tmptrick = sgs.Sanguosha:cloneCard("ex_nihilo")
	if (self:hasCrossbowEffect(self.jilei_source) and self.jilei_source:inMyAttackRange(self.player))
		or self.jilei_source:isCardLimited(tmptrick, sgs.Card_MethodUse, true) then
		return "BasicCard"
	else
		return "TrickCard"
	end
end

local function yuanhu_validate(self, equip_type, is_handcard)
	local is_SilverLion = false
	if equip_type == "SilverLion" then
		equip_type = "Armor"
		is_SilverLion = true
	end
	local targets
	if is_handcard then targets = self.friends else targets = self.friends_noself end
	if equip_type ~= "Weapon" then
		if equip_type == "DefensiveHorse" or equip_type == "OffensiveHorse" then self:sort(targets, "hp") end
		if equip_type == "Armor" then self:sort(targets, "handcard") end
		if is_SilverLion then
			for _, enemy in ipairs(self.enemies) do
				if enemy:hasSkill("kongcheng") and enemy:isKongcheng() then
					local seat_diff = enemy:getSeat() - self.player:getSeat()
					local alive_count = self.room:alivePlayerCount()
					if seat_diff < 0 then seat_diff = seat_diff + alive_count end
					if seat_diff > alive_count / 2.5 + 1 then return enemy  end
				end
			end
			for _, enemy in ipairs(self.enemies) do
				if self:hasSkills("bazhen|yizhong", enemy) then
					return enemy
				end
			end
		end
		for _, friend in ipairs(targets) do
			local has_equip = false
			for _, equip in sgs.qlist(friend:getEquips()) do
				if equip:isKindOf(equip_type) then
					has_equip = true
					break
				end
			end
			if not has_equip then
				if equip_type == "Armor" then
					if not self:needKongcheng(friend, true) and not self:hasSkills("bazhen|yizhong", friend) then return friend end
				else
					if friend:isWounded() and not (friend:hasSkill("longhun") and friend:getCardCount(true) >= 3) then return friend end
				end
			end
		end
	else
		for _, friend in ipairs(targets) do
			local has_equip = false
			for _, equip in sgs.qlist(friend:getEquips()) do
				if equip:isKindOf(equip_type) then
					has_equip = true
					break
				end
			end
			if not has_equip then
				for _, aplayer in sgs.qlist(self.room:getAllPlayers()) do
					if friend:distanceTo(aplayer) == 1 then
						if self:isFriend(aplayer) and not aplayer:containsTrick("YanxiaoCard")
							and (aplayer:containsTrick("indulgence") or aplayer:containsTrick("supply_shortage")
								or (aplayer:containsTrick("lightning") and self:hasWizard(self.enemies))) then
							aplayer:setFlags("AI_YuanhuToChoose")
							return friend
						end
					end
				end
				self:sort(self.enemies, "defense")
				for _, enemy in ipairs(self.enemies) do
					if friend:distanceTo(enemy) == 1 and self.player:canDiscard(enemy, "he") then
						enemy:setFlags("AI_YuanhuToChoose")
						return friend
					end
				end
			end
		end
	end
	return nil
end

sgs.ai_skill_use["@@yuanhu"] = function(self, prompt)
	local cards = self.player:getHandcards()
	cards = sgs.QList2Table(cards)
	self:sortByKeepValue(cards)
	if self.player:hasArmorEffect("silver_lion") then
		local player = yuanhu_validate(self, "SilverLion", false)
		if player then return "@YuanhuCard=" .. self.player:getArmor():getEffectiveId() .. "->" .. player:objectName() end
	end
	if self.player:getOffensiveHorse() then
		local player = yuanhu_validate(self, "OffensiveHorse", false)
		if player then return "@YuanhuCard=" .. self.player:getOffensiveHorse():getEffectiveId() .. "->" .. player:objectName() end
	end
	if self.player:getWeapon() then
		local player = yuanhu_validate(self, "Weapon", false)
		if player then return "@YuanhuCard=" .. self.player:getWeapon():getEffectiveId() .. "->" .. player:objectName() end
	end
	if self.player:getArmor() and self.player:getLostHp() <= 1 and self.player:getHandcardNum() >= 3 then
		local player = yuanhu_validate(self, "Armor", false)
		if player then return "@YuanhuCard=" .. self.player:getArmor():getEffectiveId() .. "->" .. player:objectName() end
	end
	for _, card in ipairs(cards) do
		if card:isKindOf("DefensiveHorse") then
			local player = yuanhu_validate(self, "DefensiveHorse", true)
			if player then return "@YuanhuCard=" .. card:getEffectiveId() .. "->" .. player:objectName() end
		end
	end
	for _, card in ipairs(cards) do
		if card:isKindOf("OffensiveHorse") then
			local player = yuanhu_validate(self, "OffensiveHorse", true)
			if player then return "@YuanhuCard=" .. card:getEffectiveId() .. "->" .. player:objectName() end
		end
	end
	for _, card in ipairs(cards) do
		if card:isKindOf("Weapon") then
			local player = yuanhu_validate(self, "Weapon", true)
			if player then return "@YuanhuCard=" .. card:getEffectiveId() .. "->" .. player:objectName() end
		end
	end
	for _, card in ipairs(cards) do
		if card:isKindOf("SilverLion") then
			local player = yuanhu_validate(self, "SilverLion", true)
			if player then return "@YuanhuCard=" .. card:getEffectiveId() .. "->" .. player:objectName() end
		end
		if card:isKindOf("Armor") and yuanhu_validate(self, "Armor", true) then
			local player = yuanhu_validate(self, "Armor", true)
			if player then return "@YuanhuCard=" .. card:getEffectiveId() .. "->" .. player:objectName() end
		end
	end
end

sgs.ai_skill_playerchosen.yuanhu = function(self, targets)
	targets = sgs.QList2Table(targets)
	for _, p in ipairs(targets) do
		if p:hasFlag("AI_YuanhuToChoose") then
			p:setFlags("-AI_YuanhuToChoose")
			return p
		end
	end
	return targets[1]
end

sgs.ai_card_intention.YuanhuCard = function(self, card, from, to)
	if to[1]:hasSkill("bazhen") or to[1]:hasSkill("yizhong") or (to[1]:hasSkill("kongcheng") and to[1]:isKongcheng()) then
		if sgs.Sanguosha:getCard(card:getEffectiveId()):isKindOf("SilverLion") then
			sgs.updateIntention(from, to[1], 10)
			return
		end
	end
	sgs.updateIntention(from, to[1], -50)
end

sgs.ai_cardneed.yuanhu = sgs.ai_cardneed.equip

sgs.yuanhu_keep_value = {
	Peach = 6,
	Jink = 5.1,
	Weapon = 4.7,
	Armor = 4.8,
	Horse = 4.9
}

sgs.ai_cardneed.xueji = function(to, card)
	return to:getHandcardNum() < 3 and card:isRed()
end

local xueji_skill = {}
xueji_skill.name = "xueji"
table.insert(sgs.ai_skills, xueji_skill)
xueji_skill.getTurnUseCard = function(self)
	if self.player:hasUsed("XuejiCard") then return end
	if not self.player:isWounded() then return end

	local card
	local cards = self.player:getCards("he")
	cards = sgs.QList2Table(cards)
	self:sortByUseValue(cards, true)

	for _, acard in ipairs(cards) do
		if acard:isRed() then
			card = acard
			break
		end
	end
	if card then
		card = sgs.Card_Parse("@XuejiCard=" .. card:getEffectiveId())
		return card
	end

	return nil
end

local function can_be_selected_as_target_xueji(self, card, who)
	-- validation of rule
	if self.player:getWeapon() and self.player:getWeapon():getEffectiveId() == card:getEffectiveId() then
		if self.player:distanceTo(who, sgs.weapon_range[self.player:getWeapon():getClassName()] - self.player:getAttackRange(false)) > self.player:getAttackRange() then return false end
	elseif self.player:getOffensiveHorse() and self.player:getOffensiveHorse():getEffectiveId() == card:getEffectiveId() then
		if self.player:distanceTo(who, 1) > self.player:getAttackRange() then return false end
	elseif self.player:distanceTo(who) > self.player:getAttackRange() then
		return false
	end
	-- validation of strategy
	if self:isEnemy(who) and self:damageIsEffective(who) and not self:cantbeHurt(who) and not self:getDamagedEffects(who) and not self:needToLoseHp(who) then
		if not self.player:hasSkill("jueqing") then
			if who:hasSkill("guixin") and (self.room:getAliveCount() >= 4 or not who:faceUp()) and not who:hasSkill("manjuan") then return false end
			if (who:hasSkill("ganglie") or who:hasSkill("neoganglie")) and (self.player:getHp() == 1 and self.player:getHandcardNum() <= 2) then return false end
			if who:hasSkill("jieming") then
				for _, enemy in ipairs(self.enemies) do
					if enemy:getHandcardNum() <= enemy:getMaxHp() - 2 and not enemy:hasSkill("manjuan") then return false end
				end
			end
			if who:hasSkill("fangzhu") then
				for _, enemy in ipairs(self.enemies) do
					if not enemy:faceUp() then return false end
				end
			end
			if who:hasSkill("yiji") then
				local huatuo = self.room:findPlayerBySkillName("jijiu")
				if huatuo and self:isEnemy(huatuo) and huatuo:getHandcardNum() >= 3 then
					return false
				end
			end
		end
		return true
	elseif self:isFriend(who) then
		if who:hasSkill("yiji") and not self.player:hasSkill("jueqing") then
			local huatuo = self.room:findPlayerBySkillName("jijiu")
			if (huatuo and self:isFriend(huatuo) and huatuo:getHandcardNum() >= 3 and huatuo ~= self.player)
				or (who:getLostHp() == 0 and who:getMaxHp() >= 3) then
				return true
			end
		end
		if who:hasSkill("hunzi") and who:getMark("hunzi") == 0
		  and who:objectName() == self.player:getNextAlive():objectName() and who:getHp() == 2 then
			return true
		end
		if self:cantbeHurt(who) and not self:damageIsEffective(who) and not (who:hasSkill("manjuan") and who:getPhase() == sgs.Player_NotActive)
		  and not (who:hasSkill("kongcheng") and who:isKongcheng()) then
			return true
		end
		return false
	end
	return false
end

sgs.ai_skill_use_func.XuejiCard = function(card, use, self)
	if self.player:getLostHp() == 0 or self.player:hasUsed("XuejiCard") then return end
	self:sort(self.enemies)
	local to_use = false
	for _, enemy in ipairs(self.enemies) do
		if can_be_selected_as_target_xueji(self, card, enemy) then
			to_use = true
			break
		end
	end
	if not to_use then
		for _, friend in ipairs(self.friends_noself) do
			if can_be_selected_as_target_xueji(self, card, friend) then
				to_use = true
				break
			end
		end
	end
	if to_use then
		use.card = card
		if use.to then
			for _, enemy in ipairs(self.enemies) do
				if can_be_selected_as_target_xueji(self, card, enemy) then
					use.to:append(enemy)
					if use.to:length() == self.player:getLostHp() then return end
				end
			end
			for _, friend in ipairs(self.friends_noself) do
				if can_be_selected_as_target_xueji(self, card, friend) then
					use.to:append(friend)
					if use.to:length() == self.player:getLostHp() then return end
				end
			end
			assert(use.to:length() > 0)
		end
	end
end

sgs.ai_card_intention.XuejiCard = function(self, card, from, tos)
	local room = from:getRoom()
	local huatuo = room:findPlayerBySkillName("jijiu")
	for _,to in ipairs(tos) do
		local intention = 60
		if to:hasSkill("yiji") and not from:hasSkill("jueqing") then
			if (huatuo and self:isFriend(huatuo) and huatuo:getHandcardNum() >= 3 and huatuo:objectName() ~= from:objectName()) then
				intention = -30
			end
			if to:getLostHp() == 0 and to:getMaxHp() >= 3 then
				intention = -10
			end
		end
		if to:hasSkill("hunzi") and to:getMark("hunzi") == 0 then
			if to:objectName() == from:getNextAlive():objectName() and to:getHp() == 2 then
				intention = -20
			end
		end
		if self:cantbeHurt(to) and not self:damageIsEffective(to) then intention = -20 end
		sgs.updateIntention(from, to, intention)
	end
end

sgs.ai_use_value.XuejiCard = 3
sgs.ai_use_priority.XuejiCard = 2.35

sgs.ai_skill_use["@@bifa"] = function(self, prompt)
	local cards = self.player:getHandcards()
	cards = sgs.QList2Table(cards)
	self:sortByKeepValue(cards)
	self:sort(self.enemies, "hp")
	if #self.enemies < 0 then return "." end
	for _, enemy in ipairs(self.enemies) do
	if enemy:getPile("bifa"):length() > 0 then continue end
		if not (self:needToLoseHp(enemy) and not self:hasSkills(sgs.masochism_skill, enemy)) then
			for _, c in ipairs(cards) do
				if c:isKindOf("EquipCard") then return "@BifaCard=" .. c:getEffectiveId() .. "->" .. enemy:objectName() end
			end
			for _, c in ipairs(cards) do
				if c:isKindOf("TrickCard") and not (c:isKindOf("Nullification") and self:getCardsNum("Nullification") == 1) then
					return "@BifaCard=" .. c:getEffectiveId() .. "->" .. enemy:objectName()
				end
			end
			for _, c in ipairs(cards) do
				if c:isKindOf("Slash") then
					return "@BifaCard=" .. c:getEffectiveId() .. "->" .. enemy:objectName()
				end
			end
		end
	end
end

sgs.ai_skill_cardask["@bifa-give"] = function(self, data)
	local card_type = data:toString()
	local cards = self.player:getHandcards()
	cards = sgs.QList2Table(cards)
	if self:needToLoseHp() and not self:hasSkills(sgs.masochism_skill) then return "." end
	self:sortByUseValue(cards)
	for _, c in ipairs(cards) do
		if c:isKindOf(card_type) and not isCard("Peach", c, self.player) and not isCard("ExNihilo", c, self.player) then
			return "$" .. c:getEffectiveId()
		end
	end
	return "."
end

sgs.ai_card_intention.BifaCard = 30

sgs.bifa_keep_value = {
	Peach = 6,
	Jink = 5.1,
	Nullification = 5,
	EquipCard = 4.9,
	TrickCard = 4.8
}

local songci_skill = {}
songci_skill.name = "songci"
table.insert(sgs.ai_skills, songci_skill)
songci_skill.getTurnUseCard = function(self)
	return sgs.Card_Parse("@SongciCard=.")
end

sgs.ai_skill_use_func.SongciCard = function(card,use,self)
	self:sort(self.friends, "handcard")
	for _, friend in ipairs(self.friends) do
		if friend:getMark("songci" .. self.player:objectName()) == 0 and friend:getHandcardNum() < friend:getHp() and not (friend:hasSkill("manjuan") and self.room:getCurrent() ~= friend) then
			if not (friend:hasSkill("kongcheng") and friend:isKongcheng()) then
				use.card = sgs.Card_Parse("@SongciCard=.")
				if use.to then use.to:append(friend) end
				return
			end
		end
	end

	self:sort(self.enemies, "handcard")
	self.enemies = sgs.reverse(self.enemies)
	for _, enemy in ipairs(self.enemies) do
		if enemy:getMark("songci" .. self.player:objectName()) == 0 and enemy:getHandcardNum() > enemy:getHp() and not enemy:isNude()
			and not self:doNotDiscard(enemy, "nil", false, 2) then
			use.card = sgs.Card_Parse("@SongciCard=.")
			if use.to then use.to:append(enemy) end
			return
		end
	end
end

sgs.ai_use_value.SongciCard = 3
sgs.ai_use_priority.SongciCard = 3

sgs.ai_card_intention.SongciCard = function(self, card, from, to)
	sgs.updateIntention(from, to[1], to[1]:getHandcardNum() > to[1]:getHp() and 80 or -80)
end

sgs.ai_skill_cardask["@xingwu"] = function(self, data)
	local cards = sgs.QList2Table(self.player:getHandcards())
	if #cards <= 1 and self.player:getPile("xingwu"):length() == 1 then return "." end

	local good_enemies = {}
	for _, enemy in ipairs(self.enemies) do
		if enemy:isMale() and ((self:damageIsEffective(enemy) and not self:cantbeHurt(enemy, self.player, 2))
								or (not self:damageIsEffective(enemy) and not enemy:getEquips():isEmpty()
									and not (enemy:getEquips():length() == 1 and enemy:getArmor() and self:needToThrowArmor(enemy)))) then
			table.insert(good_enemies, enemy)
		end
	end
	if #good_enemies == 0 and (not self.player:getPile("xingwu"):isEmpty() or not self.player:hasSkill("luoyan")) then return "." end

	local red_avail, black_avail
	local n = self.player:getMark("xingwu")
	if bit32.band(n, 2) == 0 then red_avail = true end
	if bit32.band(n, 1) == 0 then black_avail = true end

	self:sortByKeepValue(cards)
	local xwcard = nil
	local heart = 0
	local to_save = 0
	for _, card in ipairs(cards) do
		if self.player:hasSkill("tianxiang") and card:getSuit() == sgs.Card_Heart and heart < math.min(self.player:getHp(), 2) then
			heart = heart + 1
		elseif isCard("Jink", card, self.player) then
			if self.player:hasSkill("liuli") and self.room:alivePlayerCount() > 2 then
				for _, p in sgs.qlist(self.room:getOtherPlayers(self.player)) do
					if self:canLiuli(self.player, p) then
						xwcard = card
						break
					end
				end
			end
			if not xwcard and self:getCardsNum("Jink") >= 2 then
				xwcard = card
			end
		elseif to_save > self.player:getMaxCards()
				or (not isCard("Peach", card, self.player) and not (self:isWeak() and isCard("Analeptic", card, self.player))) then
			xwcard = card
		else
			to_save = to_save + 1
		end
		if xwcard then
			if (red_avail and xwcard:isRed()) or (black_avail and xwcard:isBlack()) then
				break
			else
				xwcard = nil
				to_save = to_save + 1
			end
		end
	end
	if xwcard then return "$" .. xwcard:getEffectiveId() else return "." end
end

sgs.ai_skill_playerchosen.xingwu = function(self, targets)
	local good_enemies = {}
	for _, enemy in ipairs(self.enemies) do
		if enemy:isMale() then
			table.insert(good_enemies, enemy)
		end
	end
	if #good_enemies == 0 then return targets:first() end

	local getCmpValue = function(enemy)
		local value = 0
		if self:damageIsEffective(enemy) then
			local dmg = enemy:hasArmorEffect("silver_lion") and 1 or 2
			if enemy:getHp() <= dmg then value = 5 else value = value + enemy:getHp() / (enemy:getHp() - dmg) end
			if not sgs.isGoodTarget(enemy, self.enemies, self) then value = value - 2 end
			if self:cantbeHurt(enemy, self.player, dmg) then value = value - 5 end
			if enemy:isLord() then value = value + 2 end
			if enemy:hasArmorEffect("silver_lion") then value = value - 1.5 end
			if self:hasSkills(sgs.exclusive_skill, enemy) then value = value - 1 end
			if self:hasSkills(sgs.masochism_skill, enemy) then value = value - 0.5 end
		end
		if not enemy:getEquips():isEmpty() then
			local len = enemy:getEquips():length()
			if enemy:hasSkills(sgs.lose_equip_skill) then value = value - 0.6 * len end
			if enemy:getArmor() and self:needToThrowArmor() then value = value - 1.5 end
			if enemy:hasArmorEffect("silver_lion") then value = value - 0.5 end

			if enemy:getWeapon() then value = value + 0.8 end
			if enemy:getArmor() then value = value + 1 end
			if enemy:getDefensiveHorse() then value = value + 0.9 end
			if enemy:getOffensiveHorse() then value = value + 0.7 end
			if self:getDangerousCard(enemy) then value = value + 0.3 end
			if self:getValuableCard(enemy) then value = value + 0.15 end
		end
		return value
	end

	local cmp = function(a, b)
		return getCmpValue(a) > getCmpValue(b)
	end
	table.sort(good_enemies, cmp)
	return good_enemies[1]
end

sgs.ai_playerchosen_intention.xingwu = 80

sgs.ai_skill_cardask["@yanyu-discard"] = function(self, data)
	if self.player:getHandcardNum() < 3 and self.player:getPhase() ~= sgs.Player_Play then
		if self:needToThrowArmor() then return "$" .. self.player:getArmor():getEffectiveId()
		elseif self:needKongcheng(self.player, true) and self.player:getHandcardNum() == 1 then return "$" .. self.player:handCards():first()
		else return "." end
	end
	local current = self.room:getCurrent()
	local cards = sgs.QList2Table(self.player:getHandcards())
	self:sortByKeepValue(cards)
	if current:objectName() == self.player:objectName() then
		local ex_nihilo, savage_assault, archery_attack
		for _, card in ipairs(cards) do
			if card:isKindOf("ExNihilo") then ex_nihilo = card
			elseif card:isKindOf("SavageAssault") and not current:hasSkills("noswuyan|wuyan") then savage_assault = card
			elseif card:isKindOf("ArcheryAttack") and not current:hasSkills("noswuyan|wuyan") then archery_attack = card
			end
		end
		if savage_assault and self:getAoeValue(savage_assault) <= 0 then savage_assault = nil end
		if archery_attack and self:getAoeValue(archery_attack) <= 0 then archery_attack = nil end
		local aoe = archery_attack or savage_assault
		if ex_nihilo then
			for _, card in ipairs(cards) do
				if card:getTypeId() == sgs.Card_TypeTrick and not card:isKindOf("ExNihilo") and card:getEffectiveId() ~= ex_nihilo:getEffectiveId() then
					return "$" .. card:getEffectiveId()
				end
			end
		end
		if self.player:isWounded() then
			local peach
			for _, card in ipairs(cards) do
				if card:isKindOf("Peach") then
					peach = card
					break
				end
			end
			local dummy_use = { isDummy = true }
			self:useCardPeach(peach, dummy_use)
			if dummy_use.card and dummy_use.card:isKindOf("Peach") then
				for _, card in ipairs(cards) do
					if card:getTypeId() == sgs.Card_TypeBasic and card:getEffectiveId() ~= peach:getEffectiveId() then
						return "$" .. card:getEffectiveId()
					end
				end
			end
		end
		if aoe then
			for _, card in ipairs(cards) do
				if card:getTypeId() == sgs.Card_TypeTrick and card:getEffectiveId() ~= aoe:getEffectiveId() then
					return "$" .. card:getEffectiveId()
				end
			end
		end
		if self:getCardsNum("Slash") > 1 then
			for _, card in ipairs(cards) do
				if card:objectName() == "slash" then
					return "$" .. card:getEffectiveId()
				end
			end
		end
	else
		local throw_trick
		local aoe_type
		if getCardsNum("ArcheryAttack", current, self.player) >= 1 and not current:hasSkills("noswuyan|wuyan") then aoe_type = "archery_attack" end
		if getCardsNum("SavageAssault", current, self.player) >= 1 and not current:hasSkills("noswuyan|wuyan") then aoe_type = "savage_assault" end
		if aoe_type then
			local aoe = sgs.Sanguosha:cloneCard(aoe_type)
			if self:getAoeValue(aoe, current) > 0 then throw_trick = true end
		end
		if getCardsNum("ExNihilo", current, self.player) > 0 then throw_trick = true end
		if throw_trick then
			for _, card in ipairs(cards) do
				if card:getTypeId() == sgs.Card_TypeTrick and not isCard("ExNihilo", card, self.player) then
					return "$" .. card:getEffectiveId()
				end
			end
		end
		if self:getCardsNum("Slash") > 1 then
			for _, card in ipairs(cards) do
				if card:objectName() == "slash" then
					return "$" .. card:getEffectiveId()
				end
			end
		end
		if self:getCardsNum("Jink") > 1 then
			for _, card in ipairs(cards) do
				if card:isKindOf("Jink") then
					return "$" .. card:getEffectiveId()
				end
			end
		end
		if self.player:getHp() >= 3 and (self.player:getHandcardNum() > 3 or self:getCardsNum("Peach") > 0) then
			for _, card in ipairs(cards) do
				if card:isKindOf("Slash") then
					return "$" .. card:getEffectiveId()
				end
			end
		end
		if getCardsNum("TrickCard", current, self.player) - getCardsNum("Nullification", current, self.player) > 0 then
			for _, card in ipairs(cards) do
				if card:getTypeId() == sgs.Card_TypeTrick and not isCard("ExNihilo", card, self.player) then
					return "$" .. card:getEffectiveId()
				end
			end
		end
	end
	if self:needToThrowArmor() then return "$" .. self.player:getArmor():getEffectiveId() else return "." end
end

sgs.ai_skill_askforag.yanyu = function(self, card_ids)
	local cards = {}
	for _, id in ipairs(card_ids) do
		table.insert(cards, sgs.Sanguosha:getEngineCard(id))
	end
	self.yanyu_need_player = nil
	local card, player = self:getCardNeedPlayer(cards, true)
	if card and player then
		self.yanyu_need_player = player
		return card:getEffectiveId()
	end
	return -1
end

sgs.ai_skill_playerchosen.yanyu = function(self, targets)
	local only_id = self.player:getMark("YanyuOnlyId") - 1
	if only_id < 0 then
		assert(self.yanyu_need_player ~= nil)
		return self.yanyu_need_player
	else
		local card = sgs.Sanguosha:getEngineCard(only_id)
		if card:getTypeId() == sgs.Card_TypeTrick and not card:isKindOf("Nullification") then
			return self.player
		end
		local cards = { card }
		local c, player = self:getCardNeedPlayer(cards, true)
		return player
	end
end

sgs.ai_playerchosen_intention.yanyu = function(self, from, to)
	if hasManjuanEffect(to) then return end
	local intention = -60
	if self:needKongcheng(to, true) then intention = 10 end
	sgs.updateIntention(from, to, intention)
end

sgs.ai_skill_invoke.xiaode = function(self, data)
	local round = self:playerGetRound(self.player)
	local xiaode_skill = sgs.ai_skill_choice.huashen(self, table.concat(data:toStringList(), "+"), nil, math.random(1 - round, 7 - round))
	if xiaode_skill then
		sgs.xiaode_choice = xiaode_skill
		return true
	else
		sgs.xiaode_choice = nil
		return false
	end
end

sgs.ai_skill_choice.xiaode = function(self, choices)
	return sgs.xiaode_choice
end

function sgs.ai_cardsview_valuable.aocai(self, class_name, player)
	if player:hasFlag("Global_AocaiFailed") or player:getPhase() ~= sgs.Player_NotActive then return end
	if class_name == "Slash" and sgs.Sanguosha:getCurrentCardUseReason() == sgs.CardUseStruct_CARD_USE_REASON_RESPONSE_USE then
		return "@AocaiCard=.:slash"
	elseif (class_name == "Peach" and player:getMark("Global_PreventPeach") == 0) or class_name == "Analeptic" then
		local dying = self.room:getCurrentDyingPlayer()
		if dying and dying:objectName() == player:objectName() then
			local user_string = "peach+analeptic"
			if player:getMark("Global_PreventPeach") > 0 then user_string = "analeptic" end
			return "@AocaiCard=.:" .. user_string
		else
			local user_string
			if class_name == "Analeptic" then user_string = "analeptic" else user_string = "peach" end
			return "@AocaiCard=.:" .. user_string
		end
	end
end

sgs.ai_skill_invoke.aocai = function(self, data)
	local asked = data:toStringList()
	local pattern = asked[1]
	local prompt = asked[2]
	return self:askForCard(pattern, prompt, 1) ~= "."
end

sgs.ai_skill_askforag.aocai = function(self, card_ids)
	local card = sgs.Sanguosha:getCard(card_ids[1])
	if card:isKindOf("Jink") and self.player:hasFlag("dahe") then
		for _, id in ipairs(card_ids) do
			if sgs.Sanguosha:getCard(id):getSuit() == sgs.Card_Heart then return id end
		end
		return -1
	end
	return card_ids[1]
end

function SmartAI:getSaveNum(isFriend)
	local num = 0
	for _, player in sgs.qlist(self.room:getAllPlayers()) do
		if (isFriend and self:isFriend(player)) or (not isFriend and self:isEnemy(player)) then
			if not self.player:hasSkill("wansha") or player:objectName() == self.player:objectName() then
				if player:hasSkill("jijiu") then
					num = num + self:getSuitNum("heart", true, player)
					num = num + self:getSuitNum("diamond", true, player)
					num = num + player:getHandcardNum() * 0.4
				end
				if player:hasSkill("nosjiefan") and getCardsNum("Slash", player, self.player) > 0 then
					if self:isFriend(player) or self:getCardsNum("Jink") == 0 then num = num + getCardsNum("Slash", player, self.player) end
				end
				num = num + getCardsNum("Peach", player, self.player)
			end
			if player:hasSkill("buyi") and not player:isKongcheng() then num = num + 0.3 end
			if player:hasSkill("chunlao") and not player:getPile("wine"):isEmpty() then num = num + player:getPile("wine"):length() end
			if player:hasSkill("jiuzhu") and player:getHp() > 1 and not player:isNude() then
				num = num + 0.9 * math.max(0, math.min(player:getHp() - 1, player:getCardCount(true)))
			end
			if player:hasSkill("renxin") and player:objectName() ~= self.player:objectName() and not player:isKongcheng() then num = num + 1 end
		end
	end
	return num
end

local duwu_skill = {}
duwu_skill.name = "duwu"
table.insert(sgs.ai_skills, duwu_skill)
duwu_skill.getTurnUseCard = function(self, inclusive)
	if self.player:hasFlag("DuwuEnterDying") or #self.enemies == 0 then return end
	return sgs.Card_Parse("@DuwuCard=.")
end

sgs.ai_skill_use_func.DuwuCard = function(card, use, self)
	local cmp = function(a, b)
		if a:getHp() < b:getHp() then
			if a:getHp() == 1 and b:getHp() == 2 then return false else return true end
		end
		return false
	end
	local enemies = {}
	for _, enemy in ipairs(self.enemies) do
		if self:canAttack(enemy, self.player) and self.player:inMyAttackRange(enemy) then table.insert(enemies, enemy) end
	end
	if #enemies == 0 then return end
	table.sort(enemies, cmp)
	if enemies[1]:getHp() <= 0 then
		use.card = sgs.Card_Parse("@DuwuCard=.")
		if use.to then use.to:append(enemies[1]) end
		return
	end

	-- find cards
	local card_ids = {}
	if self:needToThrowArmor() then table.insert(card_ids, self.player:getArmor():getEffectiveId()) end

	local zcards = self.player:getHandcards()
	local use_slash, keep_jink, keep_analeptic = false, false, false
	for _, zcard in sgs.qlist(zcards) do
		if not isCard("Peach", zcard, self.player) and not isCard("ExNihilo", zcard, self.player) then
			local shouldUse = true
			if zcard:getTypeId() == sgs.Card_TypeTrick then
				local dummy_use = { isDummy = true }
				self:useTrickCard(zcard, dummy_use)
				if dummy_use.card then shouldUse = false end
			end
			if zcard:getTypeId() == sgs.Card_TypeEquip and not self.player:hasEquip(zcard) then
				local dummy_use = { isDummy = true }
				self:useEquipCard(zcard, dummy_use)
				if dummy_use.card then shouldUse = false end
			end
			if isCard("Jink", zcard, self.player) and not keep_jink then
				keep_jink = true
				shouldUse = false
			end
			if self.player:getHp() == 1 and isCard("Analeptic", zcard, self.player) and not keep_analeptic then
				keep_analeptic = true
				shouldUse = false
			end
			if shouldUse then table.insert(card_ids, zcard:getId()) end
		end
	end
	local hc_num = #card_ids
	local eq_num = 0
	if self.player:getOffensiveHorse() then
		table.insert(card_ids, self.player:getOffensiveHorse():getEffectiveId())
		eq_num = eq_num + 1
	end
	if self.player:getWeapon() and self:evaluateWeapon(self.player:getWeapon()) < 5 then
		table.insert(card_ids, self.player:getWeapon():getEffectiveId())
		eq_num = eq_num + 2
	end

	local function getRangefix(index)
		if index <= hc_num then return 0
		elseif index == hc_num + 1 then
			if eq_num == 2 then
				return sgs.weapon_range[self.player:getWeapon():getClassName()] - self.player:getAttackRange(false)
			else
				return 1
			end
		elseif index == hc_num + 2 then
			return sgs.weapon_range[self.player:getWeapon():getClassName()]
		end
	end

	for _, enemy in ipairs(enemies) do
		if enemy:getHp() > #card_ids then continue end
		if enemy:getHp() <= 0 then
			use.card = sgs.Card_Parse("@DuwuCard=.")
			if use.to then use.to:append(enemy) end
			return
		elseif enemy:getHp() > 1 then
			local hp_ids = {}
			if self.player:distanceTo(enemy, getRangefix(enemy:getHp())) <= self.player:getAttackRange() then
				for _, id in ipairs(card_ids) do
					table.insert(hp_ids, id)
					if #hp_ids == enemy:getHp() then break end
				end
				use.card = sgs.Card_Parse("@DuwuCard=" .. table.concat(hp_ids, "+"))
				if use.to then use.to:append(enemy) end
				return
			end
		else
			if not self:isWeak() or self:getSaveNum(true) >= 1 then
				if self.player:distanceTo(enemy, getRangefix(1)) <= self.player:getAttackRange() then
					use.card = sgs.Card_Parse("@DuwuCard=" .. card_ids[1])
					if use.to then use.to:append(enemy) end
					return
				end
			end
		end
	end
end

sgs.ai_use_priority.DuwuCard = 0.6
sgs.ai_use_value.DuwuCard = 2.45
sgs.dynamic_value.damage_card.DuwuCard = true
sgs.ai_card_intention.DuwuCard = 80

function getNextJudgeReason(self, player)
	if self:playerGetRound(player) > 2 then
		if player:hasSkills("ganglie|vsganglie") then return end
		local caiwenji = self.room:findPlayerBySkillName("beige")
		if caiwenji and caiwenji:canDiscard(caiwenji, "he") and self:isFriend(caiwenji, player) then return end
		if player:hasArmorEffect("eight_diagram") or player:hasSkill("bazhen") then
			if self:playerGetRound(player) > 3 and self:isEnemy(player) then return "EightDiagram"
			else return end
		end
	end
	if self:isFriend(player) and player:hasSkill("luoshen") then return "luoshen" end
	if not player:getJudgingArea():isEmpty() and not player:containsTrick("YanxiaoCard") then
		return player:getJudgingArea():last():objectName()
	end
	if player:hasSkill("qianxi") then return "qianxi" end
	if player:hasSkill("nosmiji") and player:getLostHp() > 0 then return "nosmiji" end
	if player:hasSkill("tuntian") then return "tuntian" end
	if player:hasSkill("tieji") then return "tieji" end
	if player:hasSkill("nosqianxi") then return "nosqianxi" end
	if player:hasSkill("caizhaoji_hujia") then return "caizhaoji_hujia" end
end

local zhoufu_skill = {}
zhoufu_skill.name = "zhoufu"
table.insert(sgs.ai_skills, zhoufu_skill)
zhoufu_skill.getTurnUseCard = function(self)
	if self.player:hasUsed("ZhoufuCard") or self.player:isKongcheng() then return end
	return sgs.Card_Parse("@ZhoufuCard=.")
end

sgs.ai_skill_use_func.ZhoufuCard = function(card, use, self)
	local cards = {}
	for _, card in sgs.qlist(self.player:getHandcards()) do
		table.insert(cards, sgs.Sanguosha:getEngineCard(card:getEffectiveId()))
	end
	self:sortByKeepValue(cards)
	self:sort(self.friends_noself)
	local zhenji
	for _, friend in ipairs(self.friends_noself) do
		if friend:getPile("incantation"):length() > 0 then continue end
		local reason = getNextJudgeReason(self, friend)
		if reason then
			if reason == "luoshen" then
				zhenji = friend
			elseif reason == "indulgence" then
				for _, card in ipairs(cards) do
					if card:getSuit() == sgs.Card_Heart or (friend:hasSkill("hongyan") and card:getSuit() == sgs.Card_Spade)
						and (friend:hasSkill("tiandu") or not self:isValuableCard(card)) then
						use.card = sgs.Card_Parse("@ZhoufuCard=" .. card:getEffectiveId())
						if use.to then use.to:append(friend) end
						return
					end
				end
			elseif reason == "supply_shortage" then
				for _, card in ipairs(cards) do
					if card:getSuit() == sgs.Card_Club and (friend:hasSkill("tiandu") or not self:isValuableCard(card)) then
						use.card = sgs.Card_Parse("@ZhoufuCard=" .. card:getEffectiveId())
						if use.to then use.to:append(friend) end
						return
					end
				end
			elseif reason == "lightning" and not friend:hasSkills("hongyan|wuyan") then
				for _, card in ipairs(cards) do
					if (card:getSuit() ~= sgs.Card_Spade or card:getNumber() == 1 or card:getNumber() > 9)
						and (friend:hasSkill("tiandu") or not self:isValuableCard(card)) then
						use.card = sgs.Card_Parse("@ZhoufuCard=" .. card:getEffectiveId())
						if use.to then use.to:append(friend) end
						return
					end
				end
			elseif reason == "nosmiji" then
				for _, card in ipairs(cards) do
					if card:getSuit() == sgs.Card_Club or (card:getSuit() == sgs.Card_Spade and not friend:hasSkill("hongyan")) then
						use.card = sgs.Card_Parse("@ZhoufuCard=" .. card:getEffectiveId())
						if use.to then use.to:append(friend) end
						return
					end
				end
			elseif reason == "nosqianxi" or reason == "tuntian" then
				for _, card in ipairs(cards) do
					if (card:getSuit() ~= sgs.Card_Heart and not (card:getSuit() == sgs.Card_Spade and friend:hasSkill("hongyan")))
						and (friend:hasSkill("tiandu") or not self:isValuableCard(card)) then
						use.card = sgs.Card_Parse("@ZhoufuCard=" .. card:getEffectiveId())
						if use.to then use.to:append(friend) end
						return
					end
				end
			elseif reason == "tieji" or reason == "caizhaoji_hujia" then
				for _, card in ipairs(cards) do
					if (card:isRed() or card:getSuit() == sgs.Card_Spade and friend:hasSkill("hongyan"))
						and (friend:hasSkill("tiandu") or not self:isValuableCard(card)) then
						use.card = sgs.Card_Parse("@ZhoufuCard=" .. card:getEffectiveId())
						if use.to then use.to:append(friend) end
						return
					end
				end
			end
		end
	end
	if zhenji then
		for _, card in ipairs(cards) do
			if card:isBlack() and not (zhenji:hasSkill("hongyan") and card:getSuit() == sgs.Card_Spade) then
				use.card = sgs.Card_Parse("@ZhoufuCard=" .. card:getEffectiveId())
				if use.to then use.to:append(zhenji) end
				return
			end
		end
	end
	self:sort(self.enemies)
	for _, enemy in ipairs(self.enemies) do
		if enemy:getPile("incantation"):length() > 0 then continue end
		local reason = getNextJudgeReason(self, enemy)
		if not enemy:hasSkill("tiandu") and reason then
			if reason == "indulgence" then
				for _, card in ipairs(cards) do
					if not (card:getSuit() == sgs.Card_Heart or (enemy:hasSkill("hongyan") and card:getSuit() == sgs.Card_Spade))
						and not self:isValuableCard(card) then
						use.card = sgs.Card_Parse("@ZhoufuCard=" .. card:getEffectiveId())
						if use.to then use.to:append(enemy) end
						return
					end
				end
			elseif reason == "supply_shortage" then
				for _, card in ipairs(cards) do
					if card:getSuit() ~= sgs.Card_Club and not self:isValuableCard(card) then
						use.card = sgs.Card_Parse("@ZhoufuCard=" .. card:getEffectiveId())
						if use.to then use.to:append(enemy) end
						return
					end
				end
			elseif reason == "lightning" and not enemy:hasSkills("hongyan|wuyan") then
				for _, card in ipairs(cards) do
					if card:getSuit() == sgs.Card_Spade and card:getNumber() >= 2 and card:getNumber() <= 9 then
						use.card = sgs.Card_Parse("@ZhoufuCard=" .. card:getEffectiveId())
						if use.to then use.to:append(enemy) end
						return
					end
				end
			elseif reason == "nosmiji" then
				for _, card in ipairs(cards) do
					if card:isRed() or card:getSuit() == sgs.Card_Spade and enemy:hasSkill("hongyan") then
						use.card = sgs.Card_Parse("@ZhoufuCard=" .. card:getEffectiveId())
						if use.to then use.to:append(enemy) end
						return
					end
				end
			elseif reason == "nosqianxi" or reason == "tuntian" then
				for _, card in ipairs(cards) do
					if (card:getSuit() == sgs.Card_Heart or card:getSuit() == sgs.Card_Spade and enemy:hasSkill("hongyan"))
						and not self:isValuableCard(card) then
						use.card = sgs.Card_Parse("@ZhoufuCard=" .. card:getEffectiveId())
						if use.to then use.to:append(enemy) end
						return
					end
				end
			elseif reason == "tieji" or reason == "caizhaoji_hujia" then
				for _, card in ipairs(cards) do
					if (card:getSuit() == sgs.Card_Club or (card:getSuit() == sgs.Card_Spade and not enemy:hasSkill("hongyan")))
						and not self:isValuableCard(card) then
						use.card = sgs.Card_Parse("@ZhoufuCard=" .. card:getEffectiveId())
						if use.to then use.to:append(enemy) end
						return
					end
				end
			end
		end
	end

	local has_indulgence, has_supplyshortage
	local friend
	for _, p in ipairs(self.friends) do
		if getKnownCard(p, self.player, "Indulgence", true, "he") > 0 then
			has_indulgence = true
			friend = p
			break
		end
		if getKnownCard(p, self.player, "SupplySortage", true, "he") > 0 then
			has_supplyshortage = true
			friend = p
			break
		end
	end
	if has_indulgence then
		local indulgence = sgs.Sanguosha:cloneCard("indulgence")
		for _, enemy in ipairs(self.enemies) do
			if enemy:getPile("incantation"):length() > 0 then continue end
			if self:hasTrickEffective(indulgence, enemy, friend) and self:playerGetRound(friend) < self:playerGetRound(enemy) and not self:willSkipPlayPhase(enemy) then
				for _, card in ipairs(cards) do
					if not (card:getSuit() == sgs.Card_Heart or (enemy:hasSkill("hongyan") and card:getSuit() == sgs.Card_Spade))
						and not self:isValuableCard(card) then
						use.card = sgs.Card_Parse("@ZhoufuCard=" .. card:getEffectiveId())
						if use.to then use.to:append(enemy) end
						return
					end
				end
			end
		end
	elseif has_supplyshortage then
		local supplyshortage = sgs.Sanguosha:cloneCard("supply_shortage")
		local distance = self:getDistanceLimit(supplyshortage, friend)
		for _, enemy in ipairs(self.enemies) do
			if enemy:getPile("incantation"):length() > 0 then continue end
			if self:hasTrickEffective(supplyshortage, enemy, friend) and self:playerGetRound(friend) < self:playerGetRound(enemy)
				and not self:willSkipDrawPhase(enemy) and friend:distanceTo(enemy) <= distance then
				for _, card in ipairs(cards) do
					if card:getSuit() ~= sgs.Card_Club and not self:isValuableCard(card) then
						use.card = sgs.Card_Parse("@ZhoufuCard=" .. card:getEffectiveId())
						if use.to then use.to:append(enemy) end
						return
					end
				end
			end
		end
	end

	for _, target in sgs.qlist(self.room:getOtherPlayers(self.player)) do
		if target:getPile("incantation"):length() > 0 then continue end
		if self:hasEightDiagramEffect(target) then
			for _, card in ipairs(cards) do
				if (card:isRed() and self:isFriend(target)) or (card:isBlack() and self:isEnemy(target)) and not self:isValuableCard(card) then
					use.card = sgs.Card_Parse("@ZhoufuCard=" .. card:getEffectiveId())
					if use.to then use.to:append(target) end
					return
				end
			end
		end
	end

	if self:getOverflow() > 0 then
		for _, target in sgs.qlist(self.room:getOtherPlayers(self.player)) do
		if target:getPile("incantation"):length() > 0 then continue end
			for _, card in ipairs(cards) do
				if not self:isValuableCard(card) and math.random() > 0.5 then
					use.card = sgs.Card_Parse("@ZhoufuCard=" .. card:getEffectiveId())
					if use.to then use.to:append(target) end
					return
				end
			end
		end
	end

end

sgs.ai_card_intention.ZhoufuCard = 0
sgs.ai_use_value.ZhoufuCard = 2
sgs.ai_use_priority.ZhoufuCard = sgs.ai_use_priority.Indulgence - 0.1

local function getKangkaiCard(self, target, data)
	local use = data:toCardUse()
	local weapon, armor, def_horse, off_horse = {}, {}, {}, {}
	for _, card in sgs.qlist(self.player:getHandcards()) do
		if card:isKindOf("Weapon") then table.insert(weapon, card)
		elseif card:isKindOf("Armor") then table.insert(armor, card)
		elseif card:isKindOf("DefensiveHorse") then table.insert(def_horse, card)
		elseif card:isKindOf("OffensiveHorse") then table.insert(off_horse, card)
		end
	end
	if #armor > 0 then
		for _, card in ipairs(armor) do
			if ((not target:getArmor() and not target:hasSkills("bazhen|yizhong"))
				or (target:getArmor() and self:evaluateArmor(card, target) >= self:evaluateArmor(target:getArmor(), target)))
				and not (card:isKindOf("Vine") and use.card:isKindOf("FireSlash") and self:slashIsEffective(use.card, target, use.from)) then
				return card:getEffectiveId()
			end
		end
	end
	if self:needToThrowArmor()
		and ((not target:getArmor() and not target:hasSkills("bazhen|yizhong"))
			or (target:getArmor() and self:evaluateArmor(self.player:getArmor(), target) >= self:evaluateArmor(target:getArmor(), target)))
		and not (self.player:getArmor():isKindOf("Vine") and use.card:isKindOf("FireSlash") and self:slashIsEffective(use.card, target, use.from)) then
		return self.player:getArmor():getEffectiveId()
	end
	if #def_horse > 0 then return def_horse[1]:getEffectiveId() end
	if #weapon > 0 then
		for _, card in ipairs(weapon) do
			if not target:getWeapon()
				or (self:evaluateArmor(card, target) >= self:evaluateArmor(target:getWeapon(), target)) then
				return card:getEffectiveId()
			end
		end
	end
	if self.player:getWeapon() and self:evaluateWeapon(self.player:getWeapon()) < 5
		and (not target:getArmor()
			or (self:evaluateArmor(self.player:getWeapon(), target) >= self:evaluateArmor(target:getWeapon(), target))) then
		return self.player:getWeapon():getEffectiveId()
	end
	if #off_horse > 0 then return off_horse[1]:getEffectiveId() end
	if self.player:getOffensiveHorse()
		and ((self.player:getWeapon() and not self.player:getWeapon():isKindOf("Crossbow")) or self.player:hasSkills("mashu|tuntian")) then
		return self.player:getOffensiveHorse():getEffectiveId()
	end
end

sgs.ai_skill_invoke.kangkai = function(self, data)
	self.kangkai_give_id = nil
	if hasManjuanEffect(self.player) then return false end
	local target = data:toPlayer()
	if not target then return false end
	if target:objectName() == self.player:objectName() then
		return true
	elseif not self:isFriend(target) then
		return hasManjuanEffect(target)
	else
		local id = getKangkaiCard(self, target, self.player:getTag("KangkaiSlash"))
		if id then return true else return not self:needKongcheng(target, true) end
	end
end

sgs.ai_skill_cardask["@kangkai_give"] = function(self, data, pattern, target)
	if self:isFriend(target) then
		local id = getKangkaiCard(self, target, data)
		if id then return "$" .. id end
		if self:getCardsNum("Jink") > 1 then
			for _, card in sgs.qlist(self.player:getHandcards()) do
				if isCard("Jink", card, target) then return "$" .. card:getEffectiveId() end
			end
		end
		for _, card in sgs.qlist(self.player:getHandcards()) do
			if not self:isValuableCard(card) then return "$" .. card:getEffectiveId() end
		end
	else
		local to_discard = self:askForDiscard("dummyreason", 1, 1, false, true)
		if #to_discard > 0 then return "$" .. to_discard[1] end
	end
end

sgs.ai_skill_invoke.kangkai_use = function(self, data)
	local use = self.player:getTag("KangkaiSlash"):toCardUse()
	local card = self.player:getTag("KangkaiCard"):toCard()
	if not use.card or not card then return false end
	if card:isKindOf("Vine") and use.card:isKindOf("FireSlash") and self:slashIsEffective(use.card, self.player, use.from) then return false end
	if ((card:isKindOf("DefensiveHorse") and self.player:getDefensiveHorse())
		or (card:isKindOf("OffensiveHorse") and (self.player:getOffensiveHorse() or (self.player:hasSkill("drmashu") and self.player:getDefensiveHorse()))))
		and not self.player:hasSkills(sgs.lose_equip_skill) then
		return false
	end
	if card:isKindOf("Armor")
		and ((self.player:hasSkills("bazhen|yizhong") and not self.player:getArmor())
			or (self.player:getArmor() and self:evaluateArmor(card) < self:evaluateArmor(self.player:getArmor()))) then return false end
	if card:isKindOf("Weanpon") and (self.player:getWeapon() and self:evaluateArmor(card) < self:evaluateArmor(self.player:getWeapon())) then return false end
	return true
end

sgs.ai_skill_use["@@qingyi"] = function(self, prompt)
	local card_str = sgs.ai_skill_use["@@shensu1"](self, "@shensu1")
	return string.gsub(card_str, "ShensuCard", "QingyiCard")
end

--星彩

sgs.ai_skill_invoke.shenxian = sgs.ai_skill_invoke.luoying

local qiangwu_skill = {}
qiangwu_skill.name = "qiangwu"
table.insert(sgs.ai_skills, qiangwu_skill)
qiangwu_skill.getTurnUseCard = function(self)
	if self.player:hasUsed("QiangwuCard") then return end
	return sgs.Card_Parse("@QiangwuCard=.")
end

sgs.ai_skill_use_func.QiangwuCard = function(card, use, self)
	if self.player:hasUsed("QiangwuCard") then return end
	use.card = card
end

sgs.ai_use_value.QiangwuCard = 3
sgs.ai_use_priority.QiangwuCard = 11

--祖茂
sgs.ai_skill_use["@@yinbing"] = function(self, prompt)
	--手牌
	local otherNum = self.player:getHandcardNum() - self:getCardsNum("BasicCard")
	if otherNum == 0 then return "." end

	local slashNum = self:getCardsNum("Slash")
	local jinkNum = self:getCardsNum("Jink")
	local enemyNum = #self.enemies
	local friendNum = #self.friends

	local value = 0
	if otherNum > 1 then value = value + 0.3 end
	for _,card in sgs.qlist(self.player:getHandcards()) do
		if card:isKindOf("EquipCard") then value = value + 1 end
	end
	if otherNum == 1 and self:getCardsNum("Nullification") == 1 then value = value - 0.2 end

	--已有引兵
	if self.player:getPile("yinbing"):length() > 0 then value = value + 0.2 end

	--双将【空城】
	if self:needKongcheng() and self.player:getHandcardNum() == 1 then value = value + 3 end

	if enemyNum == 1 then value = value + 0.7 end
	if friendNum - enemyNum > 0 then value = value + 0.2 else value = value - 0.3 end
	local slash = sgs.Sanguosha:cloneCard("slash")
	--关于 【杀】和【决斗】
	if slashNum == 0 then value = value - 0.1 end
	if jinkNum == 0 then value = value - 0.5 end
	if jinkNum == 1 then value = value + 0.2 end
	if jinkNum > 1 then value = value + 0.5 end
	if self.player:getArmor() and self.player:getArmor():isKindOf("EightDiagram") then value = value + 0.4 end
	for _,enemy in ipairs(self.enemies) do
		if enemy:canSlash(self.player, slash) and self:slashIsEffective(slash, self.player, enemy) and (enemy:inMyAttackRange(self.player) or enemy:hasSkills("zhuhai|shensu")) then
			if ((enemy:getWeapon() and enemy:getWeapon():isKindOf("Crossbow")) or enemy:hasSkills("paoxiao|tianyi|xianzhen|jiangchi|fuhun|gongqi|longyin|qiangwu")) and enemy:getHandcardNum() > 1 then
				value = value - 0.2
			end
			if enemy:hasSkills("tieqi|wushuang|yijue|liegong|mengjin|qianxi") then
				value = value - 0.2
			end
			value = value - 0.2
		end
		if enemy:hasSkills("lijian|shuangxiong|mingce|mizhao") then
			value = value - 0.2
		end
	end
	--肉盾
	local yuanshu = self.room:findPlayerBySkillName("tongji")
	if yuanshu and yuanshu:getHandcardNum() > yuanshu:getHp() then value = value + 0.4 end
	for _,friend in ipairs(self.friends) do
		if friend:hasSkills("fangquan|zhenwei|kangkai") then value = value + 0.4 end
	end

	if value < 0 then return "." end

	local card_ids = {}
	local nulId
	for _,card in sgs.qlist(self.player:getHandcards()) do
		if not card:isKindOf("BasicCard") then
			if card:isKindOf("Nullification") then
				nulId = card:getEffectiveId()
			else
				table.insert(card_ids, card:getEffectiveId())
			end
		end
	end
	if nulId and #card_ids == 0 then
		table.insert(card_ids, nulId)
	end
	return "@YinbingCard=" .. table.concat(card_ids, "+") .. "->."
end

sgs.yinbing_keep_value = {
	EquipCard = 5,
	TrickCard = 4
}

sgs.ai_skill_invoke.juedi = function(self, data)
	for _, friend in ipairs(self.friends_noself) do
		if friend:getLostHp() > 0 then return true end
	end
	if self:isWeak() then return true end
	return false
end

sgs.ai_skill_playerchosen.juedi  = function(self, targets)
	targets = sgs.QList2Table(targets)
	self:sort(targets, "defense")
	for _,p in ipairs(targets) do
		if self:isFriend(p) then return p end
	end
	return
end

sgs.ai_skill_invoke.meibu = function (self, data)
	local target = self.room:getCurrent()
	if self:isFriend(target) then
		--锦囊不如杀重要的情况
		local trick = sgs.Sanguosha:cloneCard("nullification")
		if target:hasSkill("wumou") or target:isJilei(trick) then return true end
		local slash = sgs.Sanguosha:cloneCard("Slash")
		dummy_use = {isDummy = true, from = target, to = sgs.SPlayerList()}
		self:useBasicCard(slash, dummy_use)
		if target:getWeapon() and target:getWeapon():isKindOf("Crossbow") and not dummy_use.to:isEmpty() then return true end
		if target:hasSkills("paoxiao|tianyi|xianzhen|jiangchi|fuhun|qiangwu") and not self:isWeak(target) and not dummy_use.to:isEmpty() then return true end
	else
		local slash2 = sgs.Sanguosha:cloneCard("Slash")
		if target:isJilei(slash2) then return true end
		if target:getWeapon() and target:getWeapon():isKindOf("blade") then return false end
		if target:hasSkills("paoxiao|tianyi|xianzhen|jiangchi|fuhun|qiangwu") or (target:getWeapon() and target:getWeapon():isKindOf("Crossbow")) then return false end
		if target:hasSkills("wumou|gongqi") then return false end
		if target:hasSkills("guose|qixi|duanliang|luanji") and target:getHandcardNum() > 1 then return true end
		if target:hasSkills("shuangxiong") and not self:isWeak(target) then return true end
		if not self:slashIsEffective(slash2, self.player, target) and not self:isWeak() then return true end
		if self.player:getArmor() and self.player:getArmor():isKindOf("Vine") and not self:isWeak() then return true end
		if self.player:getArmor() and not self:isWeak() and self:getCardsNum("Jink") > 0 then return true end
	end
	return false
end

sgs.ai_skill_choice.mumu = function(self, choices)
	local armorPlayersF = {}
	local weaponPlayersE = {}
	local armorPlayersE = {}

	for _,p in ipairs(self.friends_noself) do
		if p:getArmor() and p:objectName() ~= self.player:objectName() then
			table.insert(armorPlayersF, p)
		end
	end
	for _,p in ipairs(self.enemies) do
		if p:getWeapon() and self.player:canDiscard(p, p:getWeapon():getEffectiveId()) then
			table.insert(weaponPlayersE, p)
		end
		if p:getArmor() and p:objectName() ~= self.player:objectName() then
			table.insert(armorPlayersE, p)
		end
	end

	self.player:setFlags("mumu_armor")
	if #armorPlayersF > 0 then
		for _,friend in ipairs(armorPlayersF) do
			if (friend:getArmor():isKindOf("Vine") and not self.player:getArmor() and not friend:hasSkills("kongcheng|zhiji")) or (friend:getArmor():isKindOf("SilverLion") and friend:getLostHp() > 0) then
				return "armor"
			end
		end
	end

	if #armorPlayersE > 0 then
		if not self.player:getArmor() then return "armor" end
		if self.player:getArmor() and self.player:getArmor():isKindOf("SilverLion") and self.player:getLostHp() > 0 then return "armor" end
		for _,enemy in ipairs(armorPlayersE) do
			if enemy:getArmor():isKindOf("Vine") or self:isWeak(enemy) then
				return "armor"
			end
		end
	end

	self.player:setFlags("-mumu_armor")
	if #weaponPlayersE > 0 then
		return "weapon"
	end
	self.player:setFlags("mumu_armor")
	if #armorPlayersE > 0 then
		for _,enemy in ipairs(armorPlayersE) do
			if not enemy:getArmor():isKindOf("SilverLion") and enemy:getLostHp() > 0 then
				return "armor"
			end
		end
	end
	self.player:setFlags("-mumu_armor")
	return "cancel"
end

sgs.ai_skill_playerchosen.mumu = function(self, targets)
	if self.player:hasFlag("mumu_armor") then
		for _,target in sgs.qlist(targets) do
			if self:isFriend(target) and target:getArmor():isKindOf("SilverLion") and target:getLostHp() > 0 then return target end
			if self:isEnemy(target) and target:getArmor():isKindOf("SilverLion") and target:getLostHp() == 0 then return target end
		end
		for _,target in sgs.qlist(targets) do
			if self:isEnemy(target) and (self:isWeak(target) or target:getArmor():isKindOf("Vine")) then return target end
		end
		for _,target in sgs.qlist(targets) do
			if self:isEnemy(target) then return target end
		end
	else
		for _,target in sgs.qlist(targets) do
			if self:isEnemy(target) and target:hasSkills("liegong|qiangxi|jijiu|guidao|anjian") then return target end
		end
		for _,target in sgs.qlist(targets) do
			if self:isEnemy(target) then return target end
		end
	end
	return targets:at(0)
end

--马良
local xiemu_skill = {}
xiemu_skill.name = "xiemu"
table.insert(sgs.ai_skills, xiemu_skill)
xiemu_skill.getTurnUseCard = function(self)
	if self.player:hasUsed("XiemuCard") then return end
	if self:getCardsNum("Slash") == 0 then return end

	local kingdomDistribute = {}
	kingdomDistribute["wei"] = 0;
	kingdomDistribute["shu"] = 0;
	kingdomDistribute["wu"] = 0;
	kingdomDistribute["qun"] = 0;
	for _,p in sgs.qlist(self.room:getAlivePlayers()) do
		if kingdomDistribute[p:getKingdom()] and self:isEnemy(p) and p:inMyAttackRange(self.player)
			then kingdomDistribute[p:getKingdom()] = kingdomDistribute[p:getKingdom()] + 1
			else kingdomDistribute[p:getKingdom()] = kingdomDistribute[p:getKingdom()] + 0.2 end
		if p:hasSkill("luanji") and p:getHandcardNum() > 2 then kingdomDistribute["qun"] = kingdomDistribute["qun"] + 3 end
		if p:hasSkill("qixi") and self:isEnemy(p) and p:getHandcardNum() > 2 then kingdomDistribute["wu"] = kingdomDistribute["wu"] + 2 end
		if p:hasSkill("zaoxian") and self:isEnemy(p) and p:getPile("field"):length() > 1 then kingdomDistribute["wei"] = kingdomDistribute["wei"] + 2 end
	end
	maxK = "wei"
	if kingdomDistribute["shu"] > kingdomDistribute[maxK] then maxK = "shu" end
	if kingdomDistribute["wu"] > kingdomDistribute[maxK] then maxK = "wu" end
	if kingdomDistribute["qun"] > kingdomDistribute[maxK] then maxK = "qun" end
	if kingdomDistribute[maxK] + self:getCardsNum("Slash") < 4 then return end
	local newData = sgs.QVariant(maxK)
	self.room:setTag("xiemu_choice", newData)
	local subcard
	for _,c in sgs.qlist(self.player:getHandcards()) do
		if c:isKindOf("Slash") then subcard = c end
	end
	if not subcard then return end
	return sgs.Card_Parse("@XiemuCard=" .. subcard:getEffectiveId())
end

sgs.ai_skill_use_func.XiemuCard = function(card, use, self)
	if self.player:hasUsed("XiemuCard") then return end
	use.card = card
end

sgs.ai_skill_choice.xiemu = function(self, choices)
	local choice = self.room:getTag("xiemu_choice"):toString()
	self.room:setTag("xiemu_choice", sgs.QVariant())
	return choice
end

sgs.ai_use_value.XiemuCard = 5
sgs.ai_use_priority.XiemuCard = 10

sgs.ai_skill_invoke.naman = function(self, data)
	if self:needKongcheng(self.player, true) and self.player:getHandcardNum() == 0 then return false end
	return true
end

--chengyi

--黄巾雷使
sgs.ai_view_as.fulu = function(card, player, card_place)
	local suit = card:getSuitString()
	local number = card:getNumberString()
	local card_id = card:getEffectiveId()
	if card_place ~= sgs.Player_PlaceSpecial and card:getClassName() == "Slash" and not card:hasFlag("using") then
		return ("thunder_slash:fulu[%s:%s]=%d"):format(suit, number, card_id)
	end
end

sgs.ai_skill_invoke.fulu = function(self, data)
	local use = data:toCardUse()
	for _, player in sgs.qlist(use.to) do
		if self:isEnemy(player) and self:damageIsEffective(player, sgs.DamageStruct_Thunder) and sgs.isGoodTarget(player, self.enemies, self) then
			return true
		end
	end
	return false
end

local fulu_skill = {}
fulu_skill.name = "fulu"
table.insert(sgs.ai_skills, fulu_skill)
fulu_skill.getTurnUseCard = function(self, inclusive)
	local cards = self.player:getCards("h")
	cards = sgs.QList2Table(cards)

	local slash
	self:sortByUseValue(cards, true)
	for _, card in ipairs(cards) do
		if card:getClassName() == "Slash" then
			slash = card
			break
		end
	end

	if not slash then return nil end
	local dummy_use = { to = sgs.SPlayerList(), isDummy = true }
	self:useCardThunderSlash(slash, dummy_use)
	if dummy_use.card and dummy_use.to:length() > 0 then
		local use = sgs.CardUseStruct()
		use.from = self.player
		use.to = dummy_use.to
		use.card = slash
		local data = sgs.QVariant()
		data:setValue(use)
		if not sgs.ai_skill_invoke.fulu(self, data) then return nil end
	else return nil end

	if slash then
		local suit = slash:getSuitString()
		local number = slash:getNumberString()
		local card_id = slash:getEffectiveId()
		local card_str = ("thunder_slash:fulu[%s:%s]=%d"):format(suit, number, card_id)
		local mySlash = sgs.Card_Parse(card_str)

		assert(mySlash)
		return mySlash
	end
end

sgs.ai_skill_invoke.zhuji = function(self, data)
	local damage = data:toDamage()
	if self:isFriend(damage.from) and not self:isFriend(damage.to) then return true end
	return false
end

--文聘
sgs.ai_skill_cardask["@sp_zhenwei"] = function(self, data)
	local use = data:toCardUse()
	if use.to:length() ~= 1 or not use.from or not use.card then return "." end
	if not self:isFriend(use.to:at(0)) or self:isFriend(use.from) then return "." end
	if use.to:at(0):hasSkills("liuli|tianxiang") and use.card:isKindOf("Slash") and use.to:at(0):getHandcardNum() > 1 then return "." end
	if use.card:isKindOf("Slash") and not self:slashIsEffective(use.card, use.to:at(0), use.from) then return "." end
	if use.to:at(0):hasSkills(sgs.masochism_skill) and not self:isWeak(use.to:at(0)) then return "." end
	if self.player:getHandcardNum() + self.player:getEquips():length() < 2 and not self:isWeak(use.to:at(0)) then return "." end
	local to_discard = self:askForDiscard("sp_zhenwei", 1, 1, false, true)
	if #to_discard > 0 then
		if not (use.card:isKindOf("Slash") and  self:isWeak(use.to:at(0))) and sgs.Sanguosha:getCard(to_discard[1]):isKindOf("Peach") then return "." end
		return "$" .. to_discard[1]
	else
		return "."
	end
end

sgs.ai_skill_choice.spzhenwei = function(self, choices, data)
	local use = data:toCardUse()
	if self:isWeak() or self.player:getHandcardNum() < 2 then return "null" end
	if use.card:isKindOf("TrickCard") and use.from:hasSkill("jizhi") then return "draw" end
	if use.card:isKindOf("Slash") and (use.from:hasSkills("paoxiao|tianyi|xianzhen|jiangchi|fuhun|qiangwu")
		or (use.from:getWeapon() and use.from:getWeapon():isKindOf("Crossbow"))) and self:getCardsNum("Jink") == 0 then return "null" end
	if use.card:isKindOf("SupplyShortage") then return "null" end
	if use.card:isKindOf("Slash") and self:getCardsNum("Jink") == 0 and self.player:getLostHp() > 0 then return "null" end
	if use.card:isKindOf("Indulgence") and self.player:getHandcardNum() + 1 > self.player:getHp() then return "null" end
	if use.card:isKindOf("Slash") and use.from:hasSkills("tieqi|wushuang|yijue|liegong|mengjin|qianxi") and not (use.from:getWeapon() and use.from:getWeapon():isKindOf("Crossbow")) then return "null" end
	return "draw"
end

--司马朗
local quji_skill = {}
quji_skill.name = "quji"
table.insert(sgs.ai_skills, quji_skill)
quji_skill.getTurnUseCard = function(self)
	if self.player:getHandcardNum() < self.player:getLostHp() then return nil end
	if self.player:usedTimes("QujiCard") > 0 then return nil end
	if self.player:getLostHp() == 0 then return end

	local cards = self.player:getHandcards()
	cards = sgs.QList2Table(cards)

	local arr1, arr2 = self:getWoundedFriend(false, true)
	if #arr1 + #arr2 < self.player:getLostHp() then return end

	local compare_func = function(a, b)
		local v1 = self:getKeepValue(a) + ( a:isBlack() and 50 or 0 ) + ( a:isKindOf("Peach") and 50 or 0 )
		local v2 = self:getKeepValue(b) + ( b:isBlack() and 50 or 0 ) + ( b:isKindOf("Peach") and 50 or 0 )
		return v1 < v2
	end
	table.sort(cards, compare_func)

	if cards[1]:isBlack() and self.player:getLostHp() > 0 then return end
	if self.player:getLostHp() == 2 and (cards[1]:isBlack() or cards[2]:isBlack()) then return end

	local card_str = "@QujiCard="..cards[1]:getId()
	local left = self.player:getLostHp() - 1
	while left > 0 do
		card_str = card_str.."+"..cards[self.player:getLostHp() + 1 - left]:getId()
		left = left - 1
	end

	return sgs.Card_Parse(card_str)
end

sgs.ai_skill_use_func.QujiCard = function(card, use, self)
	local arr1, arr2 = self:getWoundedFriend(false, true)
	local target = nil
	local num = self.player:getLostHp()
	for num = 1, self.player:getLostHp() do
		if #arr1 > num - 1 and (self:isWeak(arr1[num]) or self:getOverflow() >= 1) and arr1[num]:getHp() < getBestHp(arr1[num]) then target = arr1[num] end
		if target then
			if use.to then use.to:append(target) end
		else
			break
		end
	end

	if num < self.player:getLostHp() then
		if #arr2 > 0 then
			for _, friend in ipairs(arr2) do
				if not friend:hasSkills("hunzi|longhun") then
					if use.to then
						use.to:append(friend)
						num = num + 1
						if num == self.player:getLostHp() then break end
					end
				end
			end
		end
	end
	use.card = card
	return
end

sgs.ai_use_priority.QujiCard = 4.2
sgs.ai_card_intention.QujiCard = -100
sgs.dynamic_value.benefit.QujiCard = true

sgs.quji_suit_value = {
	heart = 6,
	diamond = 6
}

sgs.ai_cardneed.quji = function(to, card)
	return card:isRed()
end

sgs.ai_skill_invoke.junbing = function(self, data)
	local simalang = self.room:findPlayerBySkillName("junbing")
	if self:isFriend(simalang) then return true end
	return false
end

--孙皓
sgs.ai_skill_invoke.canshi = function(self, data)
	local n = 0
	for _, p in sgs.qlist(self.room:getAlivePlayers()) do
		if p:isWounded() or (self.player:hasSkill("guiming") and self.player:isLord() and p:getKingdom() == "wu" and self.player:objectName() ~= p:objectName()) then n = n + 1 end
	end
	if n <= 2 then return false end
	if n == 3 and (not self:isWeak() or self:willSkipPlayPhase()) then return true end
	if n > 3 then return true end
	return false
end

sgs.ai_card_intention.QingyiCard = sgs.ai_card_intention.Slash

--OL专属--

--李丰
--屯储
--player->askForSkillInvoke("tunchu")
sgs.ai_skill_invoke["tunchu"] = function(self, data)
	if #self.enemies == 0 then
		return true
	end
	local callback = sgs.ai_skill_choice.jiangchi
	local choice = callback(self, "jiang+chi+cancel")
	if choice == "jiang" then
		return true
	end
	for _, friend in ipairs(self.friends_noself) do
		if (friend:getHandcardNum() < 2 or (friend:hasSkill("rende") and friend:getHandcardNum() < 3)) and choice == "cancel" then
		return true
		end
	end
	return false
end
--room->askForExchange(player, "tunchu", 1, 1, false, "@tunchu-put")
--输粮
--room->askForUseCard(p, "@@shuliang", "@shuliang", -1, Card::MethodNone)
sgs.ai_skill_use["@@shuliang"] = function(self, prompt, method)
	local target = self.room:getCurrent()
	if target and self:isFriend(target) then
		return "@ShuliangCard=" .. self.player:getPile("food"):first()
	end
	return "."
end

--朱灵
--战意
--ZhanyiCard:Play
--ZhanyiViewAsBasicCard:Response
--ZhanyiViewAsBasicCard:Play
--room->askForDiscard(p, "zhanyi_equip", 2, 2, false, true, "@zhanyiequip_discard")
--room->askForChoice(zhuling, "zhanyi_slash", guhuo_list.join("+"))
--room->askForChoice(zhuling, "zhanyi_saveself", guhuo_list.join("+"))

local zhanyi_skill = {}
zhanyi_skill.name = "zhanyi"
table.insert(sgs.ai_skills, zhanyi_skill)
zhanyi_skill.getTurnUseCard = function(self)

	if not self.player:hasUsed("ZhanyiCard") then
		return sgs.Card_Parse("@ZhanyiCard=.")
	end

	if self.player:getMark("ViewAsSkill_zhanyiEffect") > 0 then
		local use_basic = self:ZhanyiUseBasic()
		local cards = self.player:getCards("h")
		cards=sgs.QList2Table(cards)
		self:sortByUseValue(cards, true)
		local BasicCards = {}
		for _, card in ipairs(cards) do
			if card:isKindOf("BasicCard") then
				table.insert(BasicCards, card)
			end
		end
		if use_basic and #BasicCards > 0 then
			return sgs.Card_Parse("@ZhanyiViewAsBasicCard=" .. BasicCards[1]:getId() .. ":"..use_basic)
		end
	end
end

sgs.ai_skill_use_func.ZhanyiCard = function(card, use, self)
	local to_discard
	local cards = self.player:getCards("h")
	cards=sgs.QList2Table(cards)
	self:sortByUseValue(cards, true)

	local TrickCards = {}
	for _, card in ipairs(cards) do
		if card:isKindOf("Disaster") or card:isKindOf("GodSalvation") or card:isKindOf("AmazingGrace") or self:getCardsNum("TrickCard") > 1 then
			table.insert(TrickCards, card)
		end
	end
	if #TrickCards > 0 and (self.player:getHp() > 2 or self:getCardsNum("Peach") > 0 ) and self.player:getHp() > 1 then
		to_discard = TrickCards[1]
	end

	local EquipCards = {}
	if self:needToThrowArmor() and self.player:getArmor() then table.insert(EquipCards,self.player:getArmor()) end
	for _, card in ipairs(cards) do
		if card:isKindOf("EquipCard") then
			table.insert(EquipCards, card)
		end
	end
	if not self:isWeak() and self.player:getDefensiveHorse() then table.insert(EquipCards,self.player:getDefensiveHorse()) end
	if self.player:hasTreasure("wooden_ox") and self.player:getPile("wooden_ox"):length() == 0 then table.insert(EquipCards,self.player:getTreasure()) end
	self:sort(self.enemies, "defense")
	if self:getCardsNum("Slash") > 0 and
	((self.player:getHp() > 2 or self:getCardsNum("Peach") > 0 ) and self.player:getHp() > 1) then
		for _, enemy in ipairs(self.enemies) do
			if (self:isWeak(enemy)) or (enemy:getCardCount(true) <= 4 and enemy:getCardCount(true) >=1)
				and self.player:canSlash(enemy) and self:slashIsEffective(sgs.Sanguosha:cloneCard("slash"), enemy, self.player)
				and self.player:inMyAttackRange(enemy) and not self:needToThrowArmor(enemy) then
				to_discard = EquipCards[1]
				break
			end
		end
	end

	local BasicCards = {}
	for _, card in ipairs(cards) do
		if card:isKindOf("BasicCard") then
			table.insert(BasicCards, card)
		end
	end
	local use_basic = self:ZhanyiUseBasic()
	if (use_basic == "peach" and self.player:getHp() > 1 and #BasicCards > 3)
	--or (use_basic == "analeptic" and self.player:getHp() > 1 and #BasicCards > 2)
	or (use_basic == "slash" and self.player:getHp() > 1 and #BasicCards > 1)
	then
		to_discard = BasicCards[1]
	end

	if to_discard then
		use.card = sgs.Card_Parse("@ZhanyiCard=" .. to_discard:getEffectiveId())
		return
	end
end

sgs.ai_use_priority.ZhanyiCard = 10

sgs.ai_skill_use_func.ZhanyiViewAsBasicCard=function(card,use,self)
	local userstring=card:toString()
	userstring=(userstring:split(":"))[3]
	local zhanyicard=sgs.Sanguosha:cloneCard(userstring, card:getSuit(), card:getNumber())
	zhanyicard:setSkillName("zhanyi")
	if zhanyicard:getTypeId() == sgs.Card_TypeBasic then
		if not use.isDummy and use.card and zhanyicard:isKindOf("Slash") and (not use.to or use.to:isEmpty()) then return end
		self:useBasicCard(zhanyicard, use)
	end
	if not use.card then return end
	use.card=card
end

sgs.ai_use_priority.ZhanyiViewAsBasicCard = 8

function SmartAI:ZhanyiUseBasic()
	local has_slash = false
	local has_peach = false
	--local has_analeptic = false

	local cards = self.player:getCards("h")
	cards=sgs.QList2Table(cards)
	self:sortByUseValue(cards, true)
	local BasicCards = {}
	for _, card in ipairs(cards) do
		if card:isKindOf("BasicCard") then
			table.insert(BasicCards, card)
			if card:isKindOf("Slash") then has_slash = true end
			if card:isKindOf("Peach") then has_peach = true end
			--if card:isKindOf("Analeptic") then has_analeptic = true end
		end
	end

	if #BasicCards <= 1 then return nil end

	local ban = table.concat(sgs.Sanguosha:getBanPackages(), "|")
	self:sort(self.enemies, "defense")
	for _, enemy in ipairs(self.enemies) do
		if (self:isWeak(enemy))
		and self.player:canSlash(enemy) and self:slashIsEffective(sgs.Sanguosha:cloneCard("slash"), enemy, self.player)
		and self.player:inMyAttackRange(enemy) then
			--if not has_analeptic and not ban:match("maneuvering") and self.player:getMark("drank") == 0
				--and getKnownCard(enemy, self.player, "Jink") == 0 and #BasicCards > 2 then return "analeptic" end
			if not has_slash then return "slash" end
		end
	end

	if self:isWeak() and not has_peach then return "peach" end

return nil
end

sgs.ai_skill_choice.zhanyi_saveself = function(self, choices)
	if self:getCard("Peach") or not self:getCard("Analeptic") then return "peach" else return "analeptic" end
end

sgs.ai_skill_choice.zhanyi_slash = function(self, choices)
	return "slash"
end

--马谡
--散谣
--SanyaoCard:Play
local sanyao_skill = {
	name = "sanyao",
	getTurnUseCard = function(self, inclusive)
		if self.player:hasUsed("SanyaoCard") then
			return nil
		elseif self.player:canDiscard(self.player, "he") then
			return sgs.Card_Parse("@SanyaoCard=.")
		end
	end,
}
table.insert(sgs.ai_skills, sanyao_skill)
sgs.ai_skill_use_func["SanyaoCard"] = function(card, use, self)
	local alives = self.room:getAlivePlayers()
	local max_hp = -1000
	for _,p in sgs.qlist(alives) do
		local hp = p:getHp()
		if hp > max_hp then
			max_hp = hp
		end
	end
	local friends, enemies = {}, {}
	for _,p in sgs.qlist(alives) do
		if p:getHp() == max_hp then
			if self:isFriend(p) then
				table.insert(friends, p)
			elseif self:isEnemy(p) then
				table.insert(enemies, p)
			end
		end
	end
	local target = nil
	if #enemies > 0 then
		self:sort(enemies, "hp")
		for _,enemy in ipairs(enemies) do
			if self:damageIsEffective(enemy, sgs.DamageStruct_Normal, self.player) then
				if self:cantbeHurt(enemy, self.player) then
				elseif self:needToLoseHp(enemy, self.player, false) then
				elseif self:getDamagedEffects(enemy, self.player, false) then
				else
					target = enemy
					break
				end
			end
		end
	end
	if #friends > 0 and not target then
		self:sort(friends, "hp")
		friends = sgs.reverse(friends)
		for _,friend in ipairs(friends) do
			if self:damageIsEffective(friend, sgs.DamageStruct_Normal, self.player) then
				if self:needToLoseHp(friend, self.player, false) then
				elseif friend:getCards("j"):length() > 0 and self.player:hasSkill("zhiman") then
				elseif self:needToThrowArmor(friend) and self.player:hasSkill("zhiman") then
					target = friend
					break
				end
			end
		end
	end
	if target then
		local cost = self:askForDiscard("dummy", 1, 1, false, true)
		if #cost == 1 then
			local card_str = "@SanyaoCard="..cost[1]
			local acard = sgs.Card_Parse(card_str)
			use.card = acard
			if use.to then
				use.to:append(target)
			end
		end
	end
end
sgs.ai_use_value["SanyaoCard"] = 1.75
sgs.ai_card_intention["SanyaoCard"] = function(self, card, from, tos)
	local target = tos[1]
	if getBestHp(target) > target:getHp() then
		return
	elseif self:needToLoseHp(target, from, false) then
		return
	elseif self:getDamagedEffects(target, from, false) then
		return
	end
	sgs.updateIntention(from, target, 30)
end
--制蛮
--player->askForSkillInvoke(this, data)
sgs.ai_skill_invoke["zhiman"] = sgs.ai_skill_invoke["yishi"]
--room->askForCardChosen(player, damage.to, "ej", objectName())

--于禁
--节钺
--room->askForExchange(effect.to, "jieyue", 1, 1, true, QString("@jieyue_put:%1").arg(effect.from->objectName()), true)
sgs.ai_skill_discard["jieyue"] = function(self, discard_num, min_num, optional, include_equip)
	local source = self.room:getCurrent()
	if source and self:isEnemy(source) then
		return {}
	end
	return self:askForDiscard("dummy", discard_num, min_num, false, include_equip)
end
--room->askForCardChosen(effect.from, effect.to, "he", objectName(), false, Card::MethodDiscard)
--room->askForUseCard(player, "@@jieyue", "@jieyue", -1, Card::MethodDiscard, false)
sgs.ai_skill_use["@@jieyue"] = function(self, prompt, method)
	if self.player:isKongcheng() then
		return "."
	elseif #self.enemies == 0 then
		return "."
	end
	local handcards = self.player:getHandcards()
	handcards = sgs.QList2Table(handcards)
	self:sortByKeepValue(handcards)
	local to_use = nil
	local isWeak = self:isWeak()
	local isDanger = isWeak and ( self.player:getHp() + self:getAllPeachNum() <= 1 )
	for _,card in ipairs(handcards) do
		if self.player:isJilei(card) then
		elseif card:isKindOf("Peach") or card:isKindOf("ExNihilo") then
		elseif isDanger and card:isKindOf("Analeptic") then
		elseif isWeak and card:isKindOf("Jink") then
		else
			to_use = card
			break
		end
	end
	if not to_use then
		return "."
	end
	if #self.friends_noself > 0 then
		local has_black, has_red = false, false
		local need_null, need_jink = false, false
		for _,card in ipairs(handcards) do
			if card:getEffectiveId() ~= to_use:getEffectiveId() then
				if card:isRed() then
					has_red = true
					break
				end
			end
		end
		for _,card in ipairs(handcards) do
			if card:getEffectiveId() ~= to_use:getEffectiveId() then
				if card:isBlack() then
					has_black = true
					break
				end
			end
		end
		if has_black then
			local f_num = self:getCardsNum("Nullification", "he", true)
			local e_num = 0
			for _,friend in ipairs(self.friends_noself) do
				f_num = f_num + getCardsNum("Nullification", friend, self.player)
			end
			for _,enemy in ipairs(self.enemies) do
				e_num = e_num + getCardsNum("Nullification", enemy, self.player)
			end
			if f_num < e_num then
				need_null = true
			end
		end
		if has_red and not need_null then
			if self:getCardsNum("Jink", "he", false) == 0 then
				need_jink = true
			else
				for _,friend in ipairs(self.friends_noself) do
					if getCardsNum("Jink", friend, self.player) == 0 then
						if friend:hasLordSkill("hujia") and self.player:getKingdom() == "wei" then
							need_jink = true
							break
						elseif friend:hasSkill("lianli") and self.player:isMale() then
							need_jink = true
							break
						end
					end
				end
			end
		end
		if need_jink or need_null then
			self:sort(self.friends_noself, "defense")
			self.friends_noself = sgs.reverse(self.friends_noself)
			for _,friend in ipairs(self.friends_noself) do
				if not friend:isNude() then
					local card_str = "@JieyueCard="..to_use:getEffectiveId().."->"..friend:objectName()
					return card_str
				end
			end
		end
	end
	local target = self:findPlayerToDiscard("he", false, true)
	if target then
		local card_str = "@JieyueCard="..to_use:getEffectiveId().."->"..target:objectName()
		return card_str
	end
	local targets = self:findPlayerToDiscard("he", false, false, nil, true)
	for _,friend in ipairs(targets) do
		if not self:isEnemy(friend) then
			local card_str = "@JieyueCard="..to_use:getEffectiveId().."->"..friend:objectName()
			return card_str
		end
	end
	return "."
end
--jieyue:Response
sgs.ai_view_as["jieyue"] = function(card, player, card_place, class_name)
	if not player:getPile("jieyue_pile"):isEmpty() then
		if card_place == sgs.Player_PlaceHand then
			local suit = card:getSuitString()
			local point = card:getNumber()
			local id = card:getEffectiveId()
			if class_name == "Jink" and card:isRed() then
				return string.format("jink:jieyue[%s:%d]=%d", suit, point, id)
			elseif class_name == "Nullification" and card:isBlack() then
				return string.format("nullification:jieyue[%s:%d]=%d", suit, point, id)
			end
		end
	end
end

--刘表
--自守
--player->askForSkillInvoke(this)
sgs.ai_skill_invoke["olzishou"] = sgs.ai_skill_invoke["zishou"]

sgs.ai_skill_invoke.cv_sunshangxiang = function(self, data)
	local lord = self.room:getLord()
	if lord and lord:hasLordSkill("shichou") then
		return self:isFriend(lord)
	end
	return lord:getKingdom() == "shu"
end



sgs.ai_skill_invoke.cv_caiwenji = function(self, data)
	local lord = self.room:getLord()
	if lord and lord:hasLordSkill("xueyi") then
		return not self:isFriend(lord)
	end
	return lord:getKingdom() == "wei"
end



sgs.ai_skill_invoke.cv_machao = function(self, data)
	local lord = self.room:getLord()
	if lord and lord:hasLordSkill("xueyi") and self:isFriend(lord) then
		sgs.ai_skill_choice.cv_machao = "sp_machao"
		return true
	end
	if lord and lord:hasLordSkill("shichou") and not self:isFriend(lord) then
		sgs.ai_skill_choice.cv_machao = "sp_machao"
		return true
	end
	if lord and lord:getKingdom() == "qun" and not lord:hasLordSkill("xueyi") then
		sgs.ai_skill_choice.cv_machao = "sp_machao"
		return true
	end
	if math.random(0, 2) == 0 then
		sgs.ai_skill_choice.cv_machao = "tw_machao"
		return true
	end
end



sgs.ai_skill_invoke.cv_diaochan = function(self, data)
	if math.random(0, 2) == 0 then return false
	elseif math.random(0, 3) == 0 then sgs.ai_skill_choice.cv_diaochan = "tw_diaochan" return true
	elseif math.random(0, 3) == 0 then sgs.ai_skill_choice.cv_diaochan = "heg_diaochan" return true
	else sgs.ai_skill_choice.cv_diaochan = "sp_diaochan" return true end
end



sgs.ai_skill_invoke.cv_pangde = sgs.ai_skill_invoke.cv_caiwenji
sgs.ai_skill_invoke.cv_jiaxu = sgs.ai_skill_invoke.cv_caiwenji

sgs.ai_skill_invoke.cv_yuanshu = function(self, data)
	return math.random(0, 2) == 0
end

sgs.ai_skill_invoke.cv_zhaoyun = sgs.ai_skill_invoke.cv_yuanshu
sgs.ai_skill_invoke.cv_ganning = sgs.ai_skill_invoke.cv_yuanshu
sgs.ai_skill_invoke.cv_shenlvbu = sgs.ai_skill_invoke.cv_yuanshu

sgs.ai_skill_invoke.cv_daqiao = function(self, data)
	if math.random(0, 3) >= 1 then return false
	elseif math.random(0, 4) == 0 then sgs.ai_skill_choice.cv_daqiao = "tw_daqiao" return true
	else sgs.ai_skill_choice.cv_daqiao = "wz_daqiao" return true end
end

sgs.ai_skill_invoke.cv_xiaoqiao = function(self, data)
	if math.random(0, 3) >= 1 then return false
	elseif math.random(0, 4) == 0 then sgs.ai_skill_choice.cv_xiaoqiao = "wz_xiaoqiao" return true
	else sgs.ai_skill_choice.cv_xiaoqiao = "heg_xiaoqiao" return true end
end

sgs.ai_skill_invoke.cv_zhouyu = function(self, data)
	if math.random(0, 3) >= 1 then return false
	elseif math.random(0, 4) == 0 then sgs.ai_skill_choice.cv_zhouyu = "heg_zhouyu" return true
	else sgs.ai_skill_choice.cv_zhouyu = "sp_heg_zhouyu" return true end
end

sgs.ai_skill_invoke.cv_zhenji = function(self, data)
	if math.random(0, 3) >= 2 then return false
	elseif math.random(0, 4) == 0 then sgs.ai_skill_choice.cv_zhenji = "sp_zhenji" return true
	elseif math.random(0, 4) == 0 then sgs.ai_skill_choice.cv_zhenji = "tw_zhenji" return true
	else sgs.ai_skill_choice.cv_zhenji = "heg_zhenji" return true end
end

sgs.ai_skill_invoke.cv_lvbu = function(self, data)
	if math.random(0, 3) >= 1 then return false
	elseif math.random(0, 4) == 0 then sgs.ai_skill_choice.cv_lvbu = "tw_lvbu" return true
	else sgs.ai_skill_choice.cv_lvbu = "heg_lvbu" return true end
end

sgs.ai_skill_invoke.cv_zhangliao = sgs.ai_skill_invoke.cv_yuanshu
sgs.ai_skill_invoke.cv_luxun = sgs.ai_skill_invoke.cv_yuanshu

sgs.ai_skill_invoke.cv_huanggai = function(self, data)
	return math.random(0, 4) == 0
end

sgs.ai_skill_invoke.cv_guojia = sgs.ai_skill_invoke.cv_huanggai
sgs.ai_skill_invoke.cv_zhugeke = sgs.ai_skill_invoke.cv_huanggai
sgs.ai_skill_invoke.cv_yuejin = sgs.ai_skill_invoke.cv_huanggai
sgs.ai_skill_invoke.cv_madai = false --@todo: update after adding the avatars

sgs.ai_skill_invoke.cv_zhugejin = function(self, data)
	return math.random(0, 4) > 1
end

sgs.ai_skill_invoke.conqueror= function(self, data)
	local target = data:toPlayer()
	if self:isFriend(target) and not self:needToThrowArmor(target) then
	return false end
return true
end

sgs.ai_skill_choice.conqueror = function(self, choices, data)
	local target = data:toPlayer()
	if (self:isFriend(target) and not self:needToThrowArmor(target)) or (self:isEnemy(target) and target:getEquips():length() == 0) then
	return "EquipCard" end
	local choice = {}
	table.insert(choice, "EquipCard")
	table.insert(choice, "TrickCard")
	table.insert(choice, "BasicCard")
	if (self:isEnemy(target) and not self:needToThrowArmor(target)) or (self:isFriend(target) and target:getEquips():length() == 0) then
		table.removeOne(choice, "EquipCard")
		if #choice == 1 then return choice[1] end
	end
	if (self:isEnemy(target) and target:getHandcardNum() < 2) then
		table.removeOne(choice, "BasicCard")
		if #choice == 1 then return choice[1] end
	end
	if (self:isEnemy(target) and target:getHandcardNum() > 3) then
		table.removeOne(choice, "TrickCard")
		if #choice == 1 then return choice[1] end
	end
	return choice[math.random(1, #choice)]
end

sgs.ai_skill_cardask["@conqueror"] = function(self, data)
	local has_card
	local cards = sgs.QList2Table(self.player:getCards("he"))
	self:sortByUseValue(cards, true)
	for _,cd in ipairs(cards) do
		if self:getArmor("SilverLion") and card:isKindOf("SilverLion") then
			has_card = cd
			break
		end
		if not cd:isKindOf("Peach") and not card:isKindOf("Analeptic") and not (self:getArmor() and cd:objectName() == self.player:getArmor():objectName()) then
			has_card = cd
			break
		end
	end
	if has_card then
		return "$" .. has_card:getEffectiveId()
	else
		return ".."
	end
end

sgs.ai_skill_playerchosen.fentian = function(self, targets)
	self:sort(self.enemies,"defense")
	for _, enemy in ipairs(self.enemies) do
		if (not self:doNotDiscard(enemy) or self:getDangerousCard(enemy) or self:getValuableCard(enemy)) and not enemy:isNude() and self.player:inMyAttackRange(enemy) then
			return enemy
		end
	end
	for _, friend in ipairs(self.friends) do
		if(self:hasSkills(sgs.lose_equip_skill, friend) and not friend:getEquips():isEmpty())
		or (self:needToThrowArmor(friend) and friend:getArmor()) or self:doNotDiscard(friend) and self.player:inMyAttackRange(friend) then
			return friend
		end
	end
	for _, enemy in ipairs(self.enemies) do
		if not enemy:isNude() and self.player:inMyAttackRange(enemy) then
			return enemy
		end
	end
	for _, friend in ipairs(self.friends) do
		if not friend:isNude() and self.player:inMyAttackRange(friend) then
			return friend
		end
	end
end

sgs.ai_playerchosen_intention.fentian = 20

local getXintanCard = function(pile)
	if #pile > 1 then return pile[1], pile[2] end
	return nil
end

local xintan_skill = {}
xintan_skill.name = "xintan"
table.insert(sgs.ai_skills, xintan_skill)
xintan_skill.getTurnUseCard=function(self)
	if self.player:hasUsed("XintanCard") then return end
	if self.player:getPile("burn"):length() <= 1 then return end
	local ints = sgs.QList2Table(self.player:getPile("burn"))
	local a, b = getXintanCard(ints)
	if a and b then
		return sgs.Card_Parse("@XintanCard=" .. tostring(a) .. "+" .. tostring(b))
	end
end

sgs.ai_skill_use_func.XintanCard = function(card, use, self)
	local target
	self:sort(self.enemies, "hp")
	for _, enemy in ipairs(self.enemies) do
		if not self:needToLoseHp(enemy, self.player) and ((self:isWeak(enemy) or enemy:getHp() == 1) or self.player:getPile("burn"):length() > 3)  then
			target = enemy
		end
	end
	if not target then
		for _, friend in ipairs(self.friends) do
			if not self:needToLoseHp(friend, self.player) then
				target = friend
			end
		end
	end
	if target then
		use.card = card
		if use.to then use.to:append(target) end
		return
	end
end

sgs.ai_use_priority.XintanCard = 7
sgs.ai_use_value.XintanCard = 3
sgs.ai_card_intention.XintanCard = 80

sgs.ai_skill_use["@@shefu"] = function(self, data)
	local record
	for _, friend in ipairs(self.friends) do
		if self:isWeak(friend) then
			for _, enemy in ipairs(self.enemies) do
				if enemy:inMyAttackRange(friend) then
					if self.player:getMark("Shefu_slash") == 0 then
						record = "slash"
					end
				end
			end
		end
	end
	if not record then
		for _, enemy in ipairs(self.enemies) do
			if self:isWeak(enemy) then
				for _, friend in ipairs(self.friends) do
					if friend:inMyAttackRange(enemy) then
						if self.player:getMark("Shefu_peach") == 0 then
							record = "peach"
						elseif self.player:getMark("Shefu_jink") == 0 then
							record = "jink"
						end
					end
				end
			end
		end
	end
	if not record then
		for _, enemy in ipairs(self.enemies) do
			if enemy:getHp() == 1 then
				if self.player:getMark("Shefu_peach") == 0 then
					record = "peach"
				end
			end
		end
	end
	if not record then
		for _, enemy in ipairs(self.enemies) do
			if getKnownCard(enemy, self.player, "ArcheryAttack", false) > 0 or (enemy:hasSkill("luanji") and enemy:getHandcardNum() > 3)
			and self.player:getMark("Shefu_archery_attack") == 0 then
				record = "archery_attack"
			elseif getKnownCard(enemy, self.player, "SavageAssault", false) > 0
			and self.player:getMark("Shefu_savage_assault") == 0 then
				record = "savage_assault"
			elseif getKnownCard(enemy, self.player, "Indulgence", false) > 0 or (enemy:hasSkills("guose|nosguose") and enemy:getHandcardNum() > 2)
			and self.player:getMark("Shefu_indulgence") == 0 then
				record = "indulgence"
			end
		end
	end
	for _, player in sgs.qlist(self.room:getAlivePlayers()) do
		if player:containsTrick("lightning") and self:hasWizard(self.enemies) then
			if self.player:getMark("Shefu_lightning") == 0 then
				record = "lightning"
			end
		end
	end
	if not record then
		if self.player:getMark("Shefu_slash") == 0 then
			record = "slash"
		elseif self.player:getMark("Shefu_peach") == 0 then
			record = "peach"
		end
	end

	local cards = sgs.QList2Table(self.player:getHandcards())
	local use_card
	self:sortByKeepValue(cards)
	for _,card in ipairs(cards) do
		if not card:isKindOf("Peach") and not (self:isWeak() and card:isKindOf("Jink"))then
			use_card = card
		end
	end
	if record and use_card then
		return "@ShefuCard="..use_card:getEffectiveId()..":"..record
	end
end

sgs.ai_skill_invoke.shefu_cancel = function(self)
	local data = self.room:getTag("ShefuData")
	local use = data:toCardUse()
	local from = use.from
	local to = use.to:first()
	if from and self:isEnemy(from) then
		if (use.card:isKindOf("Jink") and self:isWeak(from))
		or (use.card:isKindOf("Peach") and self:isWeak(from))
		or use.card:isKindOf("Indulgence")
		or use.card:isKindOf("ArcheryAttack") or use.card:isKindOf("SavageAssault") then
			return true
		end
	end
	if to and self:isFriend(to) then
		if (use.card:isKindOf("Slash") and self:isWeak(to))
		or use.card:isKindOf("Lightning") then
			return true
		end
	end
return false
end

sgs.ai_skill_invoke.benyu = function(self, data)
	return true
end

sgs.ai_skill_cardask["@@benyu"] = function(self, data)
	local damage = self.room:getTag("CurrentDamageStruct"):toDamage()
	if not damage.from or self.player:isKongcheng() or not self:isEnemy(damage.from) then return "." end

	local needcard_num = damage.from:getHandcardNum() + 1
	local cards = self.player:getCards("he")
	local to_discard = {}
	cards = sgs.QList2Table(cards)
	self:sortByKeepValue(cards)
	for _, card in ipairs(cards) do
		if not card:isKindOf("Peach") or damage.from:getHp() == 1 then
			table.insert(to_discard, card:getEffectiveId())
			if #to_discard == needcard_num then break end
		end
	end

	if #to_discard == needcard_num then
		return "$" .. table.concat(to_discard, "+")
	end

return "."
end

--征南
sgs.ai_skill_invoke.zhengnan = function(self, data)
	if self.player:hasSkill("wusheng", true) and self.player:hasSkill("dangxian", true) and self.player:hasSkill("zhiman", true) then
		return self:canDraw(self.player)
	end
	return true
end

function zhengnanSkill(self, choices)
	local skills = choices:split("+")
	if self.player:containsTrick("indulgence") then
		if table.contains(skills, "dangxian") then
			return "dangxian"
		end
	end
	if table.contains(skills, "wusheng") then
		return "wusheng"
	end
	if table.contains(skills, "dangxian") then
		return "dangxian"
	end
	if table.contains(skills, "zhiman") then
		return "zhiman"
	end
	return nil
end

sgs.ai_skill_choice.zhengnan = function(self, choices, data)
	if self:canDraw(self.player) then
		if self:isWeak() or self.player:getOverflow() <= -3 then
			return "draw"
		end
	end
	local skill = zhengnanSkill(self, choices)
	if skill then return skill end
	return "draw"
end

---OL征南
sgs.ai_skill_invoke.olzhengnan = function(self, data)
	return self:canDraw(self.player)
end

sgs.ai_skill_choice.olzhengnan = function(self, choices, data)
	local skill = zhengnanSkill(self, choices)
	if skill then return skill end
	return choices:split("+")[1]
end

--十周年征南
sgs.ai_skill_invoke.tenyearzhengnan = function(self, data)
	return self:isWeak() or self:canDraw(self.player)
end

sgs.ai_skill_choice.tenyearzhengnan = function(self, choices, data)
	local skill = zhengnanSkill(self, choices)
	if skill then return skill end
	return choices:split("+")[1]
end

--芳魂
local fanghun_skill = {}
fanghun_skill.name = "fanghun"
table.insert(sgs.ai_skills, fanghun_skill)
fanghun_skill.getTurnUseCard = function(self, inclusive)
	if self.player:getMark("&meiying") <= 0 or not sgs.Slash_IsAvailable(self.player) then return end
	local handcards = sgs.QList2Table(self.player:getCards("h"))
	
	for _, id in sgs.qlist(self.player:getHandPile()) do
		table.insert(handcards, sgs.Sanguosha:getCard(id))
	end
	self:sortByUseValue(handcards, true)
	
	for _,c in ipairs(handcards) do
		if c:isKindOf("Jink") then
			return sgs.Card_Parse("@FanghunCard=" .. c:getEffectiveId() .. ":" .. "slash")
		end
	end
end

sgs.ai_skill_use_func.FanghunCard = function(card, use, self)
	if self:getCardsNum("Slash") > 0 then return end
	if self.player:getHandcardNum() > self.player:getMaxCards() and not self:canSlashWithoutCrossbow() then return end
	local userstring = card:toString()
	userstring = (userstring:split(":"))[3]
	local fanghuncard = sgs.Sanguosha:cloneCard(userstring, card:getSuit(), card:getNumber())
	fanghuncard:setSkillName("longdan")
	self:useBasicCard(fanghuncard, use)
	if not use.card then return end
	use.card = card
end

sgs.ai_cardsview_valuable.fanghun = function(self, class_name, player)
	if player:getMark("&meiying") <= 0 then return end
	local handcards = sgs.QList2Table(self.player:getCards("h"))
	
	for _, id in sgs.qlist(self.player:getHandPile()) do
		table.insert(handcards, sgs.Sanguosha:getCard(id))
	end
	self:sortByUseValue(handcards, true)
	
	local slash_card = nil
	local jink_card = nil
	for _,c in ipairs(handcards) do
		if c:isKindOf("Jink") then
			jink_card = c
		elseif c:isKindOf("Slash") then
			slash_card = c
		end
	end
	if sgs.Sanguosha:getCurrentCardUseReason() == sgs.CardUseStruct_CARD_USE_REASON_RESPONSE_USE or
		sgs.Sanguosha:getCurrentCardUseReason() == sgs.CardUseStruct_CARD_USE_REASON_RESPONSE then
		if class_name == "Slash" and jink_card ~= nil then
			return ("@FanghunCard=" .. jink_card:getEffectiveId() .. ":" .. "slash")
		elseif class_name == "Jink" and slash_card ~= nil then
			return ("@FanghunCard=" .. slash_card:getEffectiveId() .. ":" .. "jink")
		end
	end
end

sgs.ai_use_priority.FanghunCard = 7
sgs.ai_use_value.FanghunCard = 7

--扶汉
sgs.ai_skill_invoke.fuhan = function(self, data)
	local meiying = self.player:getMark("meiying") + self.player:getMark("&meiying")
	if self.player:getLostHp() > 0 then
		return meiying > self.player:getHp() and self.player:isLowestHpPlayer() and self:getCardsNum("Peach") == 0 and self:isWeak()
	else
		return meiying > self.player:getMaxHp() and self.player:getMark("&meiying") < 2
	end
	return false
end

--OL芳魂
local olfanghun_skill = {}
olfanghun_skill.name = "olfanghun"
table.insert(sgs.ai_skills, olfanghun_skill)
olfanghun_skill.getTurnUseCard = function(self, inclusive)
	--[[local card_str = fanghun_skill.getTurnUseCard(self, inclusive)
	if not card_str then return end
	return string.gsub(card_str, "FanghunCard", "OLFanghunCard")]]
	if self.player:getMark("&meiying") <= 0 or not sgs.Slash_IsAvailable(self.player) then return end
	local handcards = sgs.QList2Table(self.player:getCards("h"))
	
	for _, id in sgs.qlist(self.player:getHandPile()) do
		table.insert(handcards, sgs.Sanguosha:getCard(id))
	end
	self:sortByUseValue(handcards, true)
	
	for _,c in ipairs(handcards) do
		if c:isKindOf("Jink") then
			return sgs.Card_Parse("@OLFanghunCard=" .. c:getEffectiveId() .. ":" .. "slash")
		end
	end
end

sgs.ai_skill_use_func.OLFanghunCard = function(card, use, self)
	return sgs.ai_skill_use_func.FanghunCard(card, use, self)
end

sgs.ai_cardsview_valuable.olfanghun = function(self, class_name, player)
	local card_str = sgs.ai_cardsview_valuable.fanghun(self, class_name, player)
	if not card_str then return end
	return string.gsub(card_str, "FanghunCard", "OLFanghunCard")
end

sgs.ai_use_priority.OLFanghunCard = sgs.ai_use_priority.FanghunCard
sgs.ai_use_value.OLFanghunCard = sgs.ai_use_priority.FanghunCard

--OL扶汉
sgs.ai_skill_invoke.olfuhan = function(self, data)
	local meiying = self.player:getMark("meiying") + self.player:getMark("&meiying")
	meiying = math.max(2, meiying)
	meiying = math.min(8, meiying)
	if self.player:getLostHp() > 0 then
		return meiying > self.player:getHp() and self:getCardsNum("Peach") == 0 and self:isWeak()
	else
		return meiying > self.player:getMaxHp() and self.player:getMark("&meiying") < 2
	end
	return false
end

--手杀芳魂
local mobilefanghun_skill = {}
mobilefanghun_skill.name = "mobilefanghun"
table.insert(sgs.ai_skills, mobilefanghun_skill)
mobilefanghun_skill.getTurnUseCard = function(self, inclusive)
	if self.player:getMark("&meiying") <= 0 or not sgs.Slash_IsAvailable(self.player) then return end
	local handcards = sgs.QList2Table(self.player:getCards("h"))
	
	for _, id in sgs.qlist(self.player:getHandPile()) do
		table.insert(handcards, sgs.Sanguosha:getCard(id))
	end
	self:sortByUseValue(handcards, true)
	
	for _,c in ipairs(handcards) do
		if c:isKindOf("Jink") then
			return sgs.Card_Parse("@MobileFanghunCard=" .. c:getEffectiveId() .. ":" .. "slash")
		end
	end
end

sgs.ai_skill_use_func.MobileFanghunCard = function(card, use, self)
	return sgs.ai_skill_use_func.FanghunCard(card, use, self)
end

sgs.ai_cardsview_valuable.mobilefanghun = function(self, class_name, player)
	local card_str = sgs.ai_cardsview_valuable.fanghun(self, class_name, player)
	if not card_str then return end
	return string.gsub(card_str, "FanghunCard", "MobileFanghunCard")
end

sgs.ai_use_priority.MobileFanghunCard = sgs.ai_use_priority.FanghunCard
sgs.ai_use_value.MobileFanghunCard = sgs.ai_use_priority.FanghunCard

--手杀扶汉
sgs.ai_skill_invoke.mobilefuhan = function(self, data)
	local meiying = self.player:getMark("meiying") + self.player:getMark("&meiying")
	meiying = math.min(meiying, self.room:getAllPlayers(true):length())
	if self.player:getLostHp() > 0 then
		return meiying > self.player:getHp() and self.player:isLowestHpPlayer() and self:getCardsNum("Peach") == 0 and self:isWeak()
	else
		return meiying > self.player:getMaxHp() and self.player:getMark("&meiying") < 2
	end
	return false
end

--武娘
sgs.ai_skill_playerchosen.wuniang = function(self, targets)
	local enemy, friend = 0, 0
	for _,p in sgs.qlist(self.room:getAllPlayers()) do
		if string.find(p:getGeneralName(), "guansuo") or string.find(p:getGeneral2Name(), "guansuo") then
			if self:isFriend(p) then
				friend = friend + 1
			elseif self:isEnemy(p) then
				enemy = enemy + 1
			end
		end
	end
	if enemy > friend then return nil end
	return self:findPlayerToDiscard("he", false, false, targets)
end

--许身
sgs.ai_skill_invoke.xushen = function(self, data)
	local player = data:toPlayer()
	if self:isEnemy(player) and player:hasSkill("zhennan", true) and player:getLostHp() <= 0 then return true end
	if self:isEnemy(player) then return false end
	return player:getLostHp() > 0 or player:getMaxHp() <= 1
end

--镇南
sgs.ai_skill_playerchosen.shuyong = function(self, targets)
	return self:findPlayerToDamage(3, self.player, sgs.DamageStruct_Normal, targets)
end

--姝勇
sgs.ai_skill_playerchosen.wuniang = function(self, targets)
	return self:findPlayerToDiscard("hej", false, false, targets)
end

--手杀许身
local mobilexushen_skill = {}
mobilexushen_skill.name = "mobilexushen"
table.insert(sgs.ai_skills, mobilexushen_skill)
mobilexushen_skill.getTurnUseCard = function(self, inclusive)
	if self.player:getMark("@mobilexushenMark") <= 0 then return end
	local male = 0
	for _,p in sgs.qlist(self.room:getAlivePlayers()) do
		if p:isMale() then male = male + 1 end
	end
	if male == 0 or self.player:getHp() > male or male > self:getCardsNum("Peach") + self:getCardsNum("Analeptic") then return end
	return sgs.Card_Parse("@MobileXushenCard=.")
end

sgs.ai_skill_use_func.MobileXushenCard = function(card, use, self)
	use.card = card
end

sgs.ai_skill_invoke.mobilexushen = function(self, data)
	local saver = data:toString():split(":")[2]
	if saver then
		saver = self.room:findPlayerByObjectName(saver)
	end
	if not saver or saver:isDead() then return false end
	return self:isFriend(saver)
end

sgs.ai_use_priority.MobileXushenCard = 7
sgs.ai_use_value.MobileXushenCard = 7
sgs.ai_card_intention.MobileXushenCard = 50

--手杀镇南
sgs.ai_skill_cardask["@mobolezhennan-discard"] = function(self, data)
	local use = data:toCardUse()
	if not self:isEnemy(use.from) then return "." end
	local to_discard = self:askForDiscard("dummy", 1, 1, false, true)
	if #to_discard > 0 then return "$" .. to_discard[1] else return "." end
end

--十周年许身
sgs.ai_skill_invoke.tenyearxushen = function(self, data)
	local saver = data:toPlayer()
	return self:isFriend(saver)
end

sgs.ai_skill_invoke.tenyearxushenChange = true

--十周年镇南
sgs.ai_skill_playerchosen.tenyearzhennan = function(self, targets)
	return self:findPlayerToDamage(1, self.player, sgs.DamageStruct_Normal, targets)
end

--十周年第二版武娘
sgs.ai_skill_playerchosen.wuniang = function(self, targets)
	if not self.player:getTag("secondxushen_used"):toBool() then return self:findPlayerToDiscard("he", false, false, targets) end
	local enemy, friend = 0, 0
	for _,p in sgs.qlist(self.room:getAllPlayers()) do
		if string.find(p:getGeneralName(), "guansuo") or string.find(p:getGeneral2Name(), "guansuo") then
			if self:isFriend(p) then
				friend = friend + 1
			elseif self:isEnemy(p) then
				enemy = enemy + 1
			end
		end
	end
	if enemy > friend then return nil end
	return self:findPlayerToDiscard("he", false, false, targets)
end

--十周年第二版许身
sgs.ai_skill_invoke.secondxushen = true

sgs.ai_skill_playerchosen.secondxushen = function(self, targets)
	targets = sgs.QList2Table(targets)
	self:sort(targets, "handcard")
	for _,p in ipairs(targets) do
		if self:isFriend(p) and self:canDraw(p) then return p end
	end
	return nil
end

--十周年第二版镇南
sgs.ai_skill_playerchosen.secondzhennan = function(self, targets)
	return self:findPlayerToDamage(1, self.player, sgs.DamageStruct_Normal, targets)
end

--凶镬
local xionghuo_skill = {}
xionghuo_skill.name = "xionghuo"
table.insert(sgs.ai_skills, xionghuo_skill)
xionghuo_skill.getTurnUseCard = function(self, inclusive)
	if self.player:getMark("&brutal") > 0 then
		return sgs.Card_Parse("@XionghuoCard=.")
	end
end

sgs.ai_skill_use_func.XionghuoCard = function(card, use, self)
	self:updatePlayers()
	self:sort(self.enemies, "hp")
	local handcards = sgs.QList2Table(self.player:getCards("h"))
	self:sortByUseValue(handcards, true)
	for _,c in ipairs(handcards) do
		if c:targetFixed() then
			if c:isKindOf("SavageAssault") then
				if self:getAoeValue(c) > 0 then
					if self.room:findPlayerBySkillName("huoshou") then return end
					for _, enemy in ipairs(self.enemies) do
                                                if enemy:getMark("&brutal") == 0 and not self:getCardId("Slash", enemy) and self:aoeIsEffective(c, enemy, self.player) and not self:cantDamageMore(self.player, enemy) then
							use.card = card
							if use.to then use.to:append(enemy) end
							return
						end
					end
				end
			end
			if c:isKindOf("ArcheryAttack") then
				if self:getAoeValue(c) > 0 then
					for _, enemy in ipairs(self.enemies) do
                                                if enemy:getMark("&brutal") == 0 and not self:getCardId("Jink", enemy) and self:aoeIsEffective(c, enemy, self.player) and not self:cantDamageMore(self.player, enemy) then
							use.card = card
							if use.to then use.to:append(enemy) end
							return
						end
					end
				end
			end
		else
			if c:isKindOf("Slash") and c:isAvailable(self.player) then
				local dummyuse = { isDummy = true, to = sgs.SPlayerList() }
				self:useBasicCard(c, dummyuse)
				if not dummyuse.to:isEmpty() then
					for _, p in sgs.qlist(dummyuse.to) do
                                                if p:getMark("&brutal") == 0 and not self:getCardId("Jink", p) and not self:cantDamageMore(self.player, p) then
							use.card = card
							if use.to then use.to:append(p) end
							return
						end
					end
				end
			end
			if c:isKindOf("TrickCard") then
				if (c:isKindOf("FireAttack") and self.player:getHandcardNum() > 2) or c:isKindOf("Duel") then
					local dummyuse = { isDummy = true, to = sgs.SPlayerList() }
					self:useTrickCard(c, dummyuse)
					if not dummyuse.to:isEmpty() then
						for _, p in sgs.qlist(dummyuse.to) do
                            if p:getMark("&brutal") == 0 and not self:cantDamageMore(self.player, p) then
								use.card = card
								if use.to then use.to:append(p) end
								return
							end
						end
					end
				end
			end
		end
	end
end

sgs.ai_use_priority.XionghuoCard = 7
sgs.ai_use_value.XionghuoCard = 7
sgs.ai_card_intention.XionghuoCard = 50

--凌人
sgs.ai_skill_playerchosen.lingren = function(self, targets)
	local targets = sgs.QList2Table(targets)
	self:sort(targets, "handcard")
	for _,p in ipairs(targets) do
		if self:isEnemy(p) then
			return p
		end
	end
	return nil
end

sgs.ai_skill_choice.lingren = function(self, choices, data)  --就写个全作弊ai吧
	local target = data:toPlayer()
	local guess = choices:split("+")
	if target:isKongcheng() then return guess[2] end
	
	local name = "BasicCard"
	if guess[1] == "hasbasic" then
	elseif guess[1] == "hastrick" then
		name = "TrickCard"
	else
		name = "EquipCard"
	end
	
	for _,c in sgs.qlist(target:getCards("h")) do
		if c:isKindOf(name) then
			return guess[1]
		end
	end
	return guess[math.random(1, #guess)]
end

--缮甲
sgs.ai_skill_invoke.shanjia = true

sgs.ai_skill_discard.shanjia = function(self, discard_num, min_num, optional, include_equip)
	local cards = self.player:getCards("he")
	cards = sgs.QList2Table(cards)
	self:sortByKeepValue(cards)
	local dis = {}
	for i = 1, math.min(min_num, #cards) do
		table.insert(dis, cards[i]:getEffectiveId())
	end
	return dis
end

sgs.ai_skill_use["@@shanjia"] = function(self, prompt, method)
	self:updatePlayers()
	self:sort(self.enemies, "defense")
	local slash = sgs.Sanguosha:cloneCard("slash", sgs.Card_NoSuit, 0)
	slash:setSkillName("_shanjia")
	slash:deleteLater()
	local dummyuse = { isDummy = true, to = sgs.SPlayerList() }
	self:useBasicCard(slash, dummyuse)
	local targets = {}
	if not dummyuse.to:isEmpty() then
		for _, p in sgs.qlist(dummyuse.to) do
			table.insert(targets, p:objectName())
		end
	end
	if #targets > 0 then
		return "@ShanjiaCard=.->" .. table.concat(targets)
	end
	return "."
end

sgs.shanjia_keep_value = {
    Peach = 6,
    Jink = 5.1,
    EquipCard = 4.7,
}

--真仪
sgs.ai_skill_invoke.zhenyi = function(self, data)
	local str = data:toString()
	if string.find(str, "flyuqing") then
		local damage = self.player:getTag("flyuqing"):toDamage()
		if damage.from and damage.from:objectName() == self.player:objectName() then
                        if damage.to and self:isEnemy(damage.to) and not self:cantDamageMore(self.player, damage.to) then
				if damage.nature and not self:damageIsEffective(damage.to, damage.nature, damage.from) then return false end
				if damage.card and not self:hasTrickEffective(damage.card, damage.to, damage.from) then return false end
				if not self:isGoodChainTarget(damage.to, damage.from, damage.nature, damage.damage + 1, damage.card) then return false end
				return true
			end
		end
	elseif string.find(str, "flziwei") then
		local judge = self.player:getTag("flziwei"):toJudge()
		local suit = judge.card:getSuit()
		if (self:isFriend(judge.who) and judge:isGood(judge.card)) or (self:isEnemy(judge.who) and not judge:isGood(judge.card)) then return false end
		
		local new_card = sgs.Sanguosha:getWrappedCard(judge.card:getId())
		new_card:setSkillName("zhenyi")
		new_card:setNumber(5)
		new_card:setModified(true)
		new_card:setSuit(sgs.Card_Spade)
		new_card:deleteLater()
		if suit ~= sgs.Card_Spade and (self:isFriend(judge.who) and judge:isGood(new_card)) or (self:isEnemy(judge.who) and not judge:isGood(new_card)) then
			sgs.ai_skill_choice.zhenyi = "spade"
			return true
		end
		
		new_card:setSuit(sgs.Card_Heart)
		if suit ~= sgs.Card_Heart and  (self:isFriend(judge.who) and judge:isGood(new_card)) or (self:isEnemy(judge.who) and not judge:isGood(new_card)) then
			sgs.ai_skill_choice.zhenyi = "heart"
			return true
		end
	elseif string.find(str, "flgouchen") then
		return self:canDraw(self.player)
	end
	return false
end

sgs.ai_view_as.zhenyi = function(card, player, card_place)
	for _,c in sgs.qlist(player:getCards("h")) do
		if c:isKindOf("Peach") and player:canUse(c) then return nil end
		if c:isKindOf("Analeptic") and player:canUse(c) then return nil end
	end
	local suit = card:getSuitString()
	local number = card:getNumberString()
	local card_id = card:getEffectiveId()
	if card_place == sgs.Player_PlaceHand or player:getHandPile():contains(card_id) and player:getMark("Global_PreventPeach") == 0 then
		return ("peach:zhenyi[%s:%s]=%d"):format(suit, number, card_id)
	end
end

--点化
sgs.ai_skill_invoke.dianhua = true

--先辅
function getXianfuTarget(self, targets, RolePredictable)
	if not RolePredictable then
		for _, p in sgs.qlist(targets) do
			if p:hasSkill("shibei") then return p end
		end
		for _, p in sgs.qlist(targets) do
			if p:hasSkills(sgs.recover_skill) then return p end
		end
	else
		for _, p in sgs.qlist(targets) do
			if self.player:isYourFriend(p) and p:hasSkill("shibei") then return p end
		end
		for _, p in sgs.qlist(targets) do
			if self.player:isYourFriend(p) and p:hasSkills(sgs.recover_skill) then return p end
		end
	end
	return nil
end

sgs.ai_skill_playerchosen.xianfu = function(self, targets)
	if self.player:getRole() == "loyalist" and self.room:getLord() then
		return self.room:getLord()
	end
	
	if self.player:getRole() == "rebel" then
		local new_targets = sgs.SPlayerList()
		for _,p in sgs.qlist(targets) do
			if p:isLord() then continue end
			new_targets:append(p)
		end
		if not new_targets:isEmpty() then
			local target = getXianfuTarget(self, new_targets, sgs.isRolePredictable())
			if target then return target end
			return new_targets:at(math.random(0, new_targets:length() -1 ))
		end
	end
	
	local target = getXianfuTarget(self, targets, sgs.isRolePredictable())
	if target then return target end
	
	return targets:at(math.random(0, targets:length() -1 ))
end

--筹策
sgs.ai_skill_invoke.chouce = true

sgs.ai_skill_playerchosen.chouce = function(self, targets)
	local target = self:findPlayerToDiscard("hej", true, true, targets)
	if target then return target end
	for _, enemy in ipairs(self.enemies) do
		if (not self:doNotDiscard(enemy) or self:getDangerousCard(enemy) or self:getValuableCard(enemy)) and self.player:canDiscard(enemy, "he") then
			return enemy
		end
	end
	for _, friend in ipairs(self.friends) do
		if (self:needToThrowArmor(friend) and friend:getArmor()) or (self:hasSkills(sgs.lose_equip_skill, friend) and self.player:canDiscard(friend, "e")) or
		self:doNotDiscard(friend) then
			return friend
		end
	end
	for _, p in sgs.qlist(self.room:getAlivePlayers()) do
		if not self:isFriend(p) then
			return p
		end
	end
	if self.player:canDiscard(self.player, "hej") then return self.player end
	return targets:at(math.random(0, targets:length() - 1))
end

sgs.ai_skill_playerchosen.chouce_draw = function(self, targets)
	local xianfu = self.player:getTag("XianfuTarget"):toPlayer()
	if xianfu and xianfu:isAlive() and self:isFriend(xianfu) and self:canDraw(xianfu) then return xianfu end
	local target = self:findPlayerToDraw(true, 1)
	if target then return target end
	if self:isWeak() then return self.player end
	self:sort(self.friends_noself, "handcard")
	for _, friend in ipairs(self.friends_noself) do
		if friend:hasSkills(sgs.cardneed_skill) and self:canDraw(friend) then
			return friend
		end
	end
	for _, friend in ipairs(self.friends_noself) do
		if self:canDraw(friend) then
			return friend
		end
	end
	return self.player
end

sgs.ai_playerchosen_intention.chouce_draw = function(self, from, to)
	if from:objectName() ~= to:objectName() then
		sgs.updateIntention(from, to, -50)
	end
end

--谦雅
sgs.ai_skill_askforyiji.qianya = function(self, card_ids)
	return sgs.ai_skill_askforyiji.nosyiji(self, card_ids)
end

--说盟
sgs.ai_skill_playerchosen.shuomeng = function(self, targets)
	self:updatePlayers()
	local card = self.player:getCards("h"):first()
	if self.player:getHandcardNum() == 1 and self.player:getEquips():isEmpty() and (self.player:hasSkill("kongcheng") or
		(not card:isKindOf("Jink") and not card:isKindOf("Peach") and not card:isKindOf("Analeptic"))) then
		self:sort(self.enemies, "handcard")
		for _,p in ipairs(self.enemies) do
			if not self:doNotDiscard(p, "h", true) and targets:contains(p) then
				return p
			end
		end
		self:sort(self.friends_noself, "handcard")
		for _,p in ipairs(self.friends_noself) do
			if self:doNotDiscard(p, "h", true) and targets:contains(p) and p:getOverflow() > 0 then
				return p
			end
		end
	end
	
	if self:getMaxCard():getNumber() < 6 then return nil end
	self:sort(self.enemies, "handcard")
	for _,p in ipairs(self.enemies) do
		if not self:doNotDiscard(p, "h", true) and targets:contains(p) then
			return p
		end
	end
	return nil
end

--推锋
sgs.ai_skill_cardask["tuifeng-put"] = function(self, data)
	local to_discard = self:askForDiscard("dummy", 1, 1, false, true)
	if #to_discard > 0 then return "$" .. to_discard[1] else return "." end
end

--安东
sgs.ai_skill_invoke.andong = true

sgs.ai_skill_choice.andong = function(self, choices, data)
	local damage = data:toDamage()
	if self:isFriend(damage.to) then return "prevent" end
	local heart = 0
	for _,c in sgs.qlist(self.player:getCards("h")) do
		if c:getSuit() == sgs.Card_Heart then
			heart = heart + 1
			if c:isKindOf("Peach") or c:isKindOf("ExNihilo") then
				heart = heart + 1
			elseif c:isDamageCard() then
				heart = heart + 0.5
			end
		end
	end
	if heart <= 2 * damage.damage then return "get" end
	return "prevent"
end

--应势
sgs.ai_skill_playerchosen.yingshi = function(self, targets)
	self:updatePlayers()
	if #self.enemies == 0 then return nil end
	for _,c in sgs.qlist(self.player:getCards("he")) do
		if c:isKindOf("Peach") and self:isWeak(self.friends) then return nil end
	end
	self:sort(self.enemies, "defense")
	return self.enemies[1]
end

sgs.ai_playerchosen_intention.yingshi = 20

sgs.ai_skill_use["@@yingshi"] = function(self, prompt, method)
	local name = prompt:split(":")[2]
	local to = self.room:findPlayerByObjectName(name)
	if not to or to:isDead() or to:getPile("yschou"):isEmpty() then return "." end
	local cards = {}
	for _,id in sgs.qlist(to:getPile("yschou")) do
		table.insert(cards, sgs.Sanguosha:getCard(id))
	end
	self:sortByUseValue(cards)
	return "@YingshiCard=" .. cards[1]:getEffectiveId()
end

--赠刀
local zengdao_skill = {}
zengdao_skill.name = "zengdao"
table.insert(sgs.ai_skills, zengdao_skill)
zengdao_skill.getTurnUseCard = function(self, inclusive)
	if self.player:getMark("@zengdaoMark") > 0 and #self.friends_noself > 0 then
		return sgs.Card_Parse("@ZengdaoCard=.")
	end
end

sgs.ai_skill_use_func.ZengdaoCard = function(card, use, self)
	local cards = {}
	for _,c in sgs.qlist(self.player:getEquips()) do
		if not c:isKindOf("WoodenOx") or self.player:getPile("wooden_ox"):isEmpty() then
			table.insert(cards, c:getEffectiveId())
		end
	end
	if #cards <= 0 then return end
	self:sort(self.friends_noself, "defense")
	for _,p in ipairs(self.friends_noself) do
		if p:hasSkills(sgs.hit_skill) then
			use.card = sgs.Card_Parse("@ZengdaoCard=" .. table.concat(cards, "+"))
			if use.to then
				use.to:append(p)
				return
			end
		end
	end
	use.card = sgs.Card_Parse("@ZengdaoCard=" .. table.concat(cards, "+"))
	if use.to then
		use.to:append(self.friends_noself[1])
		return
	end
end

sgs.ai_use_priority.ZengdaoCard = 0.5
sgs.ai_use_value.ZengdaoCard = 0.5
sgs.ai_card_intention.ZengdaoCard = -50

sgs.ai_skill_use["@@zengdao!"] = function(self, prompt, method)
	local id = self.player:getPile("zengdao"):first()
	return "@ZengdaoRemoveCard=" .. id
end

--鼓舌
local gushe_skill={}
gushe_skill.name="gushe"
table.insert(sgs.ai_skills,gushe_skill)
gushe_skill.getTurnUseCard=function(self,inclusive)
	if self.player:hasUsed("GusheCard") then return end
	if self:getMaxCard():getNumber() <= 6 and self.player:getMark("&raoshe") >= 6 then return end
	for _, enemy in ipairs(self.enemies) do
		if self.player:canPindian(enemy) then
			return sgs.Card_Parse("@GusheCard=.")
		end
	end
end

sgs.ai_skill_use_func.GusheCard = function(card, use, self)
	self:sort(self.enemies, "handcard")
	local tos = sgs.SPlayerList()
	for _, enemy in ipairs(self.enemies) do
		if self.player:canPindian(enemy) and not self:doNotDiscard(enemy, "e") then
			if tos:length() < 3 then
				tos:append(enemy)
			end
		end
	end
	if tos:isEmpty() then return end
	use.card = card
	if use.to then use.to = tos end
end

sgs.ai_use_value.GusheCard = sgs.ai_use_value.ExNihilo - 0.1
sgs.ai_use_priority.GusheCard = sgs.ai_use_priority.ExNihilo - 0.1
sgs.ai_card_intention.GusheCard = 80

sgs.ai_skill_discard.gushe = function(self, discard_num, min_num, optional, include_equip)
	local source = self.player:getTag("GusheDiscard"):toPlayer()
	if not source then return {} end
	if self:isFriend(source) then return {} end
	local to_discard = self:askForDiscard("dummy", 1, 1, false, true)
	if #to_discard > 0 then return {to_discard[1]} end
	return {}
end

--激词
sgs.ai_skill_invoke.jici = function(self,data)
	return true
end

--清忠
sgs.ai_skill_invoke.qingzhong = function(self, data)
	local num = self.room:getOtherPlayers(self.player):first():getHandcardNum()
	for _,p in sgs.qlist(self.room:getOtherPlayers(self.player)) do
		num = math.min(num, p:getHandcardNum())
	end
	local use = 0
	for _,c in sgs.qlist(self.player:getCards("h")) do
		if not self.player:canUse(c) then continue end
		use = use + 1
	end
	return self.player:getHandcardNum() + 2 - use <= num
end

sgs.ai_skill_playerchosen.qingzhong = function(self, targets)
	local selfhand, targethand = self.player:getHandcardNum(), targets:first():getHandcardNum()
	targets = sgs.QList2Table(targets)
	self:sort(targets, "defense")
	for _,p in ipairs(targets) do
		if (selfhand > targethand and self:isFriend(p)) or (selfhand < targethand and not self:isFriend(p)) then
			return p
		end
	end
	
	local value = self:getCardsNum("Peach") > 0 or self:getCardsNum("ExNihilo") > 0
	for _,p in ipairs(targets) do
		if (value and self:isFriend(p)) or (not value and not self:isFriend(p)) then
			return p
		end
	end
	return targets[math.random(1, #targets)]
end

--卫境
local weijing_skill = {}
weijing_skill.name = "weijing"
table.insert(sgs.ai_skills, weijing_skill)
weijing_skill.getTurnUseCard = function(self, inclusive)
	if sgs.Slash_IsAvailable(self.player) and self.player:getMark("weijing_lun") == 0 then
		local card_str = string.format("slash:weijing[%s:%s]=.", "no_suit", 0)
		local slash = sgs.Card_Parse(card_str)
		assert(slash)
		return slash
	end
end

sgs.ai_cardsview_valuable.weijing = function(self, class_name, player)
	if player:getMark("weijing_lun") > 0 or sgs.Sanguosha:getCurrentCardUseReason() == sgs.CardUseStruct_CARD_USE_REASON_RESPONSE then return end
	if class_name == "Slash" then
		return string.format("slash:weijing[%s:%s]=.", "no_suit", 0)
	elseif class_name == "Jink" then
		return string.format("jink:weijing[%s:%s]=.", "no_suit", 0)
	end
end

--膂力
sgs.ai_skill_invoke.lvli = function(self, data)
	if self.player:getHp() > self.player:getHandcardNum() and self:canDraw(self.player) then return true end
	if self.player:getHp() < self.player:getHandcardNum() and self.player:getLostHp() > 0 then return true end
	return false
end

--清剿
sgs.ai_skill_invoke.qingjiao = function(self, data)
	if self.player:hasWeapon("cross_bow") or self.player:hasWeapon("vscrossbow") or self.player:canSlashWithoutCrossbow() or self:getCardsNum("Crossbow") > 0 or
		self:getCardsNum("VSCrossbow") > 0 then
		for _, enemy in ipairs(self.enemies) do
			if self.player:canSlash(enemy, true) and not self:slashProhibit(slash, enemy)
				and (self:getCardsNum("Slash") - enemy:getHp() >= 1 or self:getCardsNum("Slash") >= 3) then
				return false
			end
		end
	end
	local damage_cards_num = 0
	for _,c in sgs.qlist(self.player:getCards("h")) do
		if c:isDamageCard() and not c:isKindOf("DelayedTrick") and not c:isKindOf("Slash") then
			damage_cards_num = damage_cards_num + 1
		end
	end
	local valuable_cards_num = self:getCardsNum("Duel") + self:getCardsNum("SavageAssault") + self:getCardsNum("ArcheryAttack")
							 + self:getCardsNum("Snatch") + self:getCardsNum("Dismantlement")
	if self.player:getCards("h"):length() >= 7 then
		return not (damage_cards_num >= 2 or self.player:getLostHp() >= self:getCardsNum("Peach") or valuable_cards_num >= 3)
	end
	return true
end

--伪诚
sgs.ai_skill_invoke.weicheng = function(self, data)
	return self:canDraw(self.player)
end

--盗书
local daoshu_skill= {}
daoshu_skill.name = "daoshu"
table.insert(sgs.ai_skills, daoshu_skill)
daoshu_skill.getTurnUseCard = function(self, inclusive)
	if self.player:hasUsed("DaoshuCard") then return end
	if #self.enemies == 0 then return end
	return sgs.Card_Parse("@DaoshuCard=.")
end

sgs.ai_skill_use_func.DaoshuCard = function(card, use, self)
	use.card = card
	self:sort(self.enemies, "handcard")
	for _, enemy in ipairs(self.enemies) do
		if not enemy:isKongcheng() and not self:doNotDiscard(enemy, "h") then 
			if use.to then
				use.to:append(enemy)
				return
			end
		end
	end
end

sgs.ai_skill_cardask["daoshu-give"] = function(self, data)
	local list = data:toStringList()
	local to = self.room:findPlayerByObjectName(list[1])
	local suitstring = list[2]
	if not to or to:isDead() then return "." end
	local cards = {}
	for _,c in sgs.qlist(self.player:getCards("h")) do
		if c:getSuitString() == suitstring then continue end
		table.insert(cards, c)
	end
	if #cards == 0 then return "." end
	self:sortByUseValue(cards, true)
	return "$" .. cards[1]:getEffectiveId()
end

sgs.ai_use_value.DaoshuCard = 8
sgs.ai_use_priority.DaoshuCard = 5.3

--持节

--引裾

--谦冲
sgs.ai_skill_choice.qianchong = function(self, choices, data)
	if self:getCardsNum("Slash") < 2 or self.player:hasWeapon("cross_bow") or self.player:hasWeapon("vscrossbow") or self.player:canSlashWithoutCrossbow() or
		self:getCardsNum("Crossbow") > 0 or self:getCardsNum("VSCrossbow") > 0 then
		local choose_trick = true
		for _,enemy in ipairs(self.enemies) do
			if self.player:canSlash(enemy, true) and not self:slashProhibit(slash, enemy) then
				choose_trick = false
				break
			end
		end
		if choose_trick then
			for _,c in sgs.qlist(self.player:getCards("h")) do
				if c:isKindOf("Snatch") or c:isKindOf("SupplyShortage") then  --需要判断本来是不是就是无距离限制，待补充
					return "trick"
				end
			end
		end
	end
	return "basic"
end

--尚俭
sgs.ai_skill_invoke.shangjian = function(self, data)
	return self:canDraw(self.player)
end

--怠攻
sgs.ai_skill_invoke.daigong = function(self, data)
	local from = data:toPlayer()
	if not from or from:isDead() then return false end
	if not self:isFriend(from) and from:getArmor() and self:needToThrowArmor(from) and (not self:isWeak() or self:getCardsNum("Peach") > 0) then
		for _,c in sgs.qlist(self.player:getCards("h")) do
			if c:getSuit() == from:getArmor():getSuit() then
				return true
			end
		end
		return false
	end
	return true
end

sgs.ai_skill_cardask["daigong-give"] = function(self, data)
	local list = data:toStringList()
	local to = self.room:findPlayerByObjectName(list[1])
	local suitstring = list[2]
	if not to or to:isDead() or self:isFriend(to) then return "." end
	local cards = {}
	for _,c in sgs.qlist(self.player:getCards("he")) do
		if not string.find(suitstring, c:getSuitString()) then continue end
		table.insert(cards, c)
	end
	if #cards == 0 then return "." end
	self:sortByUseValue(cards, true)
	return "$" .. cards[1]:getEffectiveId()
end

--昭心
local spzhaoxin_skill = {}
spzhaoxin_skill.name = "spzhaoxin"
table.insert(sgs.ai_skills, spzhaoxin_skill)
spzhaoxin_skill.getTurnUseCard = function(self, inclusive)
	if not self.player:isNude() and not self.player:hasUsed("SpZhaoxinCard") and self.player:getPile("zxwang"):length() < 3 then
		return sgs.Card_Parse("@SpZhaoxinCard=.")
	end
end

sgs.ai_skill_use_func.SpZhaoxinCard = function(card, use, self)
	local unpreferedCards = {}
	local cards = sgs.QList2Table(self.player:getHandcards())

	if self.player:getHp() < 3 then
		local zcards = self.player:getCards("he")
		local use_slash, keep_jink, keep_analeptic, keep_weapon = false, false, false
		local keep_slash = self.player:getTag("JilveWansha"):toBool()
		for _, zcard in sgs.qlist(zcards) do
			if not isCard("Peach", zcard, self.player) and not isCard("ExNihilo", zcard, self.player) then
				local shouldUse = true
				if isCard("Slash", zcard, self.player) and not use_slash then
					local dummy_use = { isDummy = true , to = sgs.SPlayerList()}
					self:useBasicCard(zcard, dummy_use)
					if dummy_use.card then
						if keep_slash then shouldUse = false end
						if dummy_use.to then
							for _, p in sgs.qlist(dummy_use.to) do
								if p:getHp() <= 1 then
									shouldUse = false
									if self.player:distanceTo(p) > 1 then keep_weapon = self.player:getWeapon() end
									break
								end
							end
							if dummy_use.to:length() > 1 then shouldUse = false end
						end
						if not self:isWeak() then shouldUse = false end
						if not shouldUse then use_slash = true end
					end
				end
				if zcard:getTypeId() == sgs.Card_TypeTrick then
					local dummy_use = { isDummy = true }
					self:useTrickCard(zcard, dummy_use)
					if dummy_use.card then shouldUse = false end
				end
				if zcard:getTypeId() == sgs.Card_TypeEquip and not self.player:hasEquip(zcard) then
					local dummy_use = { isDummy = true }
					self:useEquipCard(zcard, dummy_use)
					if dummy_use.card then shouldUse = false end
					if keep_weapon and zcard:getEffectiveId() == keep_weapon:getEffectiveId() then shouldUse = false end
				end
				if self.player:hasEquip(zcard) and zcard:isKindOf("Armor") and not self:needToThrowArmor() then shouldUse = false end
				if self.player:hasEquip(zcard) and zcard:isKindOf("DefensiveHorse") and not self:needToThrowArmor() then shouldUse = false end
				if self.player:hasEquip(zcard) and zcard:isKindOf("WoodenOx") and self.player:getPile("wooden_ox"):length() > 1 then shouldUse = false end
				if isCard("Jink", zcard, self.player) and not keep_jink then
					keep_jink = true
					shouldUse = false
				end
				if self.player:getHp() == 1 and isCard("Analeptic", zcard, self.player) and not keep_analeptic then
					keep_analeptic = true
					shouldUse = false
				end
				if shouldUse then table.insert(unpreferedCards, zcard:getId()) end
			end
		end
	end

	if #unpreferedCards == 0 then
		local use_slash_num = 0
		self:sortByKeepValue(cards)
		for _, card in ipairs(cards) do
			if card:isKindOf("Slash") then
				local will_use = false
				if use_slash_num <= sgs.Sanguosha:correctCardTarget(sgs.TargetModSkill_Residue, self.player, card) then
					local dummy_use = { isDummy = true }
					self:useBasicCard(card, dummy_use)
					if dummy_use.card then
						will_use = true
						use_slash_num = use_slash_num + 1
					end
				end
				if not will_use then table.insert(unpreferedCards, card:getId()) end
			end
		end

		local num = self:getCardsNum("Jink") - 1
		if self.player:getArmor() then num = num + 1 end
		if num > 0 then
			for _, card in ipairs(cards) do
				if card:isKindOf("Jink") and num > 0 then
					table.insert(unpreferedCards, card:getId())
					num = num - 1
				end
			end
		end
		for _, card in ipairs(cards) do
			if (card:isKindOf("Weapon") and self.player:getHandcardNum() < 3) or card:isKindOf("OffensiveHorse")
				or self:getSameEquip(card, self.player) or card:isKindOf("AmazingGrace") then
				table.insert(unpreferedCards, card:getId())
			elseif card:getTypeId() == sgs.Card_TypeTrick then
				local dummy_use = { isDummy = true }
				self:useTrickCard(card, dummy_use)
				if not dummy_use.card then table.insert(unpreferedCards, card:getId()) end
			end
		end

		if self.player:getWeapon() and self.player:getHandcardNum() < 3 then
			table.insert(unpreferedCards, self.player:getWeapon():getId())
		end

		if self:needToThrowArmor() then
			table.insert(unpreferedCards, self.player:getArmor():getId())
		end

		if self.player:getOffensiveHorse() and self.player:getWeapon() then
			table.insert(unpreferedCards, self.player:getOffensiveHorse():getId())
		end
	end

	for index = #unpreferedCards, 1, -1 do
		if sgs.Sanguosha:getCard(unpreferedCards[index]):isKindOf("WoodenOx") and self.player:getPile("wooden_ox"):length() > 1 then
			table.removeOne(unpreferedCards, unpreferedCards[index])
		end
	end

	local use_cards = {}
	for index = #unpreferedCards, 3 - self.player:getPile("zxwang"):length(), -1 do
		table.insert(use_cards, unpreferedCards[index])
	end

	if #use_cards > 0 then
		use.card = sgs.Card_Parse("@SpZhaoxinCard=" .. table.concat(use_cards, "+"))
		return
	end
end

sgs.ai_use_priority.SpZhaoxinCard = 9
sgs.ai_use_value.SpZhaoxinCard = 2.61

sgs.ai_skill_use["@@spzhaoxin"] = function(self, prompt, method)
	local name = prompt:split(":")[2]
	local current = self.room:findPlayerByObjectName(name)
	if not current or current:isDead() or not self:isFriend(current) then return "." end
	local wang = {}
	for _,id in sgs.qlist(self.player:getPile("zxwang")) do
		table.insert(wang, sgs.Sanguosha:getCard(id))
	end
	self:sortByUseValue(wang)
	return "@SpZhaoxinChooseCard=" .. wang[1]:getEffectiveId()
end

sgs.ai_skill_invoke.spzhaoxin = function(self, data)
	local str = data:toString()
	str = str:split(":")
	if str[1] == "spzhaoxin_get" then
		local name = str[#str]
		local player = self.room:findPlayerByObjectName(name)
		if player and player:isAlive() and self:isFriend(player) then return true end
		if not self:isFriend(player) and self:needToLoseHp(self.player, player) then return true end
		
		local id = str[2]
		if not id or tonumber(id) < 0 then return false end
		local card = sgs.Sanguosha:getCard(id)
		if card:isKindOf("Peach") or card:isKindOf("Analeptic") or (not self:isWeak() and card:isKindOf("ExNihilo")) then return true end
		return false
	elseif str[1] == "spzhaoxin_damage" then
		local name = str[2]
		local player = self.room:findPlayerByObjectName(name)
		if not player or player:isDead() then return false end
		if not self:isFriend(player) and self:needToLoseHp(player, self.player) then return false end
		if self:isFriend(player) and not self:needToLoseHp(player, self.player) then return false end
		return true
	end
	return false
end

--忠佐
sgs.ai_skill_playerchosen.zhongzuo = function(self, targets)
	self:updatePlayers()
	self:sort(self.friends_noself, "defense")
	self.friends_noself = sgs.reverse(self.friends_noself)
	for _, friend in ipairs(self.friends_noself) do
		if not self:canDraw(friend) then continue end
		if (friend:getHandcardNum() + (friend:isWounded() and -2 or 1)) < (self.player:getHandcardNum() + (self.player:isWounded() and -2 or 0)) then
			return friend
		end
	end
	if self:canDraw(self.player) then return self.player end
	return nil
end

--挽澜
sgs.ai_skill_invoke.wanlan = function(self, data)
	local who = data:toPlayer()
	local current = self.room:getCurrent()
	if not current or current:isDead() or current:getPhase() == sgs.Player_NotActive then return self:isFriend(who) end
	if not self:isFriend(who) then return false end
	if self.player:getHandcardNum() > ((self:isEnemy(current) and self:isWeak(current)) and 6 or 4)
		or self:getCardsNum("Peach") > ((self:isEnemy(current) and self:isWeak(current)) and 1 or 0) then return false end
	return true
end

--通渠
sgs.ai_skill_playerchosen.tongqu = function(self, targets)
	if self:isWeak() then return nil end
	local friends = {}
	for _,p in sgs.qlist(targets) do
		if self:isFriend(p) then
			table.insert(friends, p)
		end
	end
	if #friends <= 0 then return nil end
	self:sort(friends, "handcard")
	return friends[1]
end

sgs.ai_skill_use["@@tongqu!"] = function(self, prompt, method)
	local friends = {}
	for _,p in sgs.qlist(self.room:getOtherPlayers(self.player)) do
		if self:isFriend(p) then
			table.insert(friends, p)
		end
	end
	local cards = sgs.QList2Table(self.player:getCards("he"))
	if #friends > 0 then
		self:sort(friends, "handcard")
		if self:needToThrowArmor() then return "@TongquCard=" .. self.player:getArmor():getEffectiveId() .. "->" .. friends[1]:objectName() end
		self:sortByUseValue(cards, true)
		return "@TongquCard=" .. cards[1]:getEffectiveId() .. "->" .. friends[1]:objectName()
	end
	self:sortByKeepValue(cards)
	return "@TongquCard=" .. cards[1]:getEffectiveId()
end

--新挽澜
sgs.ai_skill_invoke.newwanlan = function(self, data)
	local who = data:toPlayer()
	return self:isFriend(who) and not hasBuquEffect(who)
end

--推演
sgs.ai_skill_invoke.tuiyan = true

--卜算
local busuan_skill = {}
busuan_skill.name = "busuan"
table.insert(sgs.ai_skills, busuan_skill)
busuan_skill.getTurnUseCard = function(self, inclusive)
	if self.player:hasUsed("BusuanCard") then return end
	self.busuan_target = nil
	if #self.friends_noself > 0 then
		self:sort(self.friends_noself, "hp")
		for _, friend in ipairs(self.friends_noself) do
			if self:isWeak(friend) and friend:getLostHp() > 0 then
				self.busuan_target = friend
				return sgs.Card_Parse("@BusuanCard=.")
			end
		end
	end
	if #self.enemies > 0 then
		self:sort(self.enemies, "defense")
		self.busuan_target = self.enemies[1]
		return sgs.Card_Parse("@BusuanCard=.")
	end
	return
end

sgs.ai_skill_use_func.BusuanCard = function(card, use, self)
	if not self.busuan_target then return end
	use.card = card
	if use.to then use.to:append(self.busuan_target) end
end

sgs.ai_skill_askforag.busuan = function(self, card_ids)
	if not self.busuan_target then return card_ids[1] end
	local cards = {}
	for _,id in ipairs(card_ids) do
		table.insert(cards, sgs.Sanguosha:getEngineCard(id))
	end
	self:sortByUseValue(cards, not self:isFriend(self.busuan_target))
	
	if self:isWeak(self.busuan_target) and self.busuan_target:getLostHp() > 0 and self:isFriend(self.busuan_target) then
		for _,c in ipairs(cards) do
			if c:isKindOf("Peach") then
				return c:getEffectiveId()
			end
		end
	end
	return cards[1]:getEffectiveId()
end

--命戒
sgs.ai_skill_invoke.mingjie = function(self, data)  --就写个全作弊ai吧
	if self.room:getDrawPile():isEmpty() then return false end
	local card = sgs.Sanguosha:getCard(self.room:getDrawPile():first())
	if card:isRed() or (self.player:hasSkills("hongyan|olhongyan") and card:getSuit() == sgs.Card_Spade) then return self:canDraw() end
	return false
end

--遣信
local spqianxin_skill = {}
spqianxin_skill.name = "spqianxin"
table.insert(sgs.ai_skills, spqianxin_skill)
spqianxin_skill.getTurnUseCard = function(self, inclusive)
	if self.room:getDrawPile():length() < self.room:alivePlayerCount() then return end
	if self.player:getMark("spqianxin_disabled") == 0 and #self.enemies > 0 and not self.player:isKongcheng() then
		return sgs.Card_Parse("@SpQianxinCard=.")
	end
end

sgs.ai_skill_use_func.SpQianxinCard = function(card, use, self)
	self:updatePlayers()
	self:sort(self.enemies, "defense")
	self.enemies = sgs.reverse(self.enemies)
	
	local handcards = sgs.QList2Table(self.player:getCards("h"))
	local use_card = {}
	self:sortByUseValue(handcards, true)
	for _,c in ipairs(handcards) do
		if (c:isKindOf("Jink") and self:getCardsNum("Jink") > 1) or c:isKindOf("Lightning") or c:isKindOf("AmazingGrace") or c:isKindOf("GodSalvation") then
			table.insert(use_card, c:getEffectiveId())
		end
	end
	if #use_card == 0 then return end
	use.card = sgs.Card_Parse("@SpQianxinCard=" .. use_card[1])
	if use.to then use.to:append(self.enemies[1]) end
end

sgs.ai_use_priority.SpQianxinCard = 3
sgs.ai_use_value.SpQianxinCard = 3
sgs.ai_card_intention.SpQianxinCard = 50

sgs.ai_skill_choice.spqianxin = function(self, choices, data)
	local items = choices:split("+")
	local target = data:toPlayer()
	if target then
		if self:isFriend(target) or not self:canDraw(target) then
			return "draw"
		else
			if self.player:getMaxCards() - self.player:getHandcardNum() >= 2 then
				return "maxcards"
			end
		end
	end
	return items[1]
end

--镇行
sgs.ai_skill_invoke.zhenxing = function(self, data)
	return self:canDraw()
end

sgs.ai_skill_choice.zhenxing = function(self, choices)
	return "3"
end

--手杀遣信
local mobilespqianxin_skill = {}
mobilespqianxin_skill.name = "mobilespqianxin"
table.insert(sgs.ai_skills, mobilespqianxin_skill)
mobilespqianxin_skill.getTurnUseCard = function(self, inclusive)
	if not self.player:isKongcheng() and not self.player:hasUsed("MobileSpQianxinCard") then
		return sgs.Card_Parse("@MobileSpQianxinCard=.")
	end
end

sgs.ai_skill_use_func.MobileSpQianxinCard = function(card, use, self)
	local handcards = sgs.QList2Table(self.player:getCards("h"))
	self:sortByKeepValue(handcards)
	local cards = {}
	local maxnum = math.min(2, self.room:getOtherPlayers(self.player):length())
	for _, c in ipairs(handcards) do
		if not (c:isKindOf("Peach") or c:isKindOf("Nullification") or (c:isKindOf("Analeptic") and #self.friends_noself < #self.enemies)) then
			table.insert(cards, c:getEffectiveId())
		end
		if #cards >= maxnum then break end
	end
	if #cards == 0 then return end
	use.card = sgs.Card_Parse("@MobileSpQianxinCard=" .. table.concat(cards, "+"))
end

sgs.ai_use_priority.MobileSpQianxinCard = 3
sgs.ai_use_value.MobileSpQianxinCard = 3
sgs.ai_card_intention.MobileSpQianxinCard = 50

sgs.ai_skill_choice.mobilespqianxin = function(self, choices, data)
	local items = choices:split("+")
	local target = data:toPlayer()
	if target then
		if self:isFriend(target) or not self:canDraw(target) then
			return "draw"
		else
			local fixed = math.max(self.player:getMaxCards() - 2, 0)
			if ((fixed > 0 and self:isEnemy(target)) and self.player:getHandcardNum() - fixed <= 3 or self.player:getHandcardNum() - fixed <= 1)
				and not self:isWeak() then
				return "maxcards"
			end
		end
	end
	return items[1]
end

--手杀镇行
sgs.ai_skill_invoke.mobilezhenxing = function(self, data)
	return self:canDraw()
end

--机捷
local jijie_skill = {}
jijie_skill.name = "jijie"
table.insert(sgs.ai_skills, jijie_skill)
jijie_skill.getTurnUseCard = function(self, inclusive)
	if not self.player:hasUsed("JijieCard") then
		return sgs.Card_Parse("@JijieCard=.")
	end
end

sgs.ai_skill_use_func.JijieCard = function(card, use, self)
	use.card = card
end

sgs.ai_skill_askforyiji.jijie = function(self, card_ids)
	return sgs.ai_skill_askforyiji.nosyiji(self, card_ids)
end

sgs.ai_use_priority.JijieCard = 7
sgs.ai_use_value.JijieCard = 7

--急援
sgs.ai_skill_invoke.jiyuan = function(self, data)
	local current_dying_player = self.room:getCurrentDyingPlayer()
	local to = data:toPlayer()
	if current_dying_player then
		if self:isFriend(current_dying_player) and self:canDraw(current_dying_player) then
			return true
		end
	end
	if to then
		if self:isFriend(to) and self:canDraw(to) then
			return true
		end
	end
	return false
end

sgs.ai_choicemade_filter.skillInvoke.jiyuan = function(self, player, promptlist)
	local current_dying_player = self.room:getCurrentDyingPlayer()
	if current_dying_player then
		if promptlist[#promptlist] == "yes" then
			sgs.updateIntention(player, current_dying_player, -80)
		else
			sgs.updateIntention(player, current_dying_player, 80)
		end
	end
end

--资援

--秉正
sgs.ai_skill_playerchosen.bingzheng = function(self, targets)
	local targets = sgs.QList2Table(targets)
	self:sort(targets, "handcard")
	local tag = sgs.QVariant()
	for _, p in ipairs(targets) do
		if self:isFriend(p) then
			if p:getHandcardNum() + 1 == p:getHp() and self:canDraw(p) then
				sgs.ai_skill_choice.bingzheng = "draw"
				tag:setValue(p)
				self.player:setTag("bingzheng_forAI", tag)
				return p
			end
		elseif self:isEnemy(p) and p:getHandcardNum() > 0 and not self:doNotDiscard(p, "h") then
			if p:getHandcardNum() - 1 == p:getHp() then
				sgs.ai_skill_choice.bingzheng = "discard"
				tag:setValue(p)
				self.player:setTag("bingzheng_forAI", tag)
				return p
			end
		end
	end
	for _, p in ipairs(targets) do
		if self:isEnemy(p) and p:getHandcardNum() > 0 and not self:doNotDiscard(p, "h") then
			sgs.ai_skill_choice.bingzheng = "discard"
			tag:setValue(p)
			self.player:setTag("bingzheng_forAI", tag)
			return p
		elseif self:isFriend(p) and self:canDraw(p) then
			sgs.ai_skill_choice.bingzheng = "draw"
			tag:setValue(p)
			self.player:setTag("bingzheng_forAI", tag)
			return p
		end
	end
	return nil
end

sgs.ai_choicemade_filter.skillChoice.bingzheng = function(self, player, promptlist)
	local choice = promptlist[#promptlist]
	local target = player:getTag("bingzheng_forAI"):toPlayer()
	self.player:removeTag("bingzheng_forAI")
	if target then
		if choice == "discard" then
			sgs.updateIntention(player, target, 80)
		elseif choice == "draw" then
			sgs.updateIntention(player, target, -80)
		end
	end
end

sgs.ai_skill_askforyiji.bingzheng = function(self, card_ids)
	return sgs.ai_skill_askforyiji.nosyiji(self, card_ids)
end

--舍宴
sgs.ai_skill_choice.sheyan = function(self, choices, data)
	local use = data:toCardUse()
	choices = choices:split("+")
	self.sheyan_extra_target = nil
	self.sheyan_remove_target = nil
	local players = sgs.PlayerList()
	
	if use.card:isKindOf("Collateral") then
		if table.contains(choices, "add") then
			local dummy_use = { isDummy = true, to = sgs.SPlayerList(), current_targets = {} }
			for _, p in sgs.qlist(use.to) do
				table.insert(dummy_use.current_targets, p:objectName())
			end
			self:useCardCollateral(use.card, dummy_use)
			if dummy_use.card and dummy_use.to:length() == 2 then
				local first = dummy_use.to:at(0):objectName()
				local second = dummy_use.to:at(1):objectName()
				self.sheyan_collateral = { first, second }
				return "add"
			else
				self.sheyan_collateral = nil
			end
		elseif table.contains(choices, "remove") then
			self.sheyan_remove_target = self.player
			return "remove"
		end
	elseif use.card:isKindOf("ExNihilo") then
		if table.contains(choices, "add") then
			self:sort(self.friends_noself, "defense")
			for _,friend in ipairs(self.friends_noself) do
				if use.to:contains(friend) or self.room:isProhibited(use.from, friend, use.card) or not self:canDraw(friend) or
					not self:hasTrickEffective(use.card, friend, use.from) then continue end
				self.sheyan_extra_target = friend
				return "add"
			end
		end
	elseif use.card:isKindOf("GodSalvation") then
		if table.contains(choices, "remove") then
			self:sort(self.enemies, "hp")
			for _, enemy in ipairs(self.enemies) do
				if use.to:contains(enemy) and enemy:isWounded() and self:hasTrickEffective(use.card, enemy, use.from) then
					self.sheyan_remove_target = enemy
					return "remove"
				end
			end
		end
	elseif use.card:isKindOf("AmazingGrace") then
		if table.contains(choices, "remove") then
			self:sort(self.enemies)
			for _, enemy in ipairs(self.enemies) do
				if use.to:contains(enemy) and self:hasTrickEffective(use.card, enemy, use.from) and not hasManjuanEffect(enemy)
					and not self:needKongcheng(enemy, true) then
					self.sheyan_remove_target = enemy
					return "remove"
				end
			end
		end
	elseif use.card:isKindOf("SavageAssault") or use.card:isKindOf("ArcheryAttack") then
		if table.contains(choices, "remove") then
			self:sort(self.friends)
			local lord = self.room:getLord()
			if lord and use.to:contains(lord) and lord:objectName() ~= self.player:objectName() and self:isFriend(lord) and self:isWeak(lord) and
				self:hasTrickEffective(use.card, lord, use.from) then
				self.sheyan_remove_target = lord
				return "remove"
			end
			for _, friend in ipairs(self.friends) do
				if use.to:contains(friend) and self:hasTrickEffective(use.card, friend, use.from) then
					self.sheyan_remove_target = friend
					return "remove"
				end
			end
		end
	elseif use.card:isKindOf("Snatch") or use.card:isKindOf("Dismantlement") then
		self:sort(self.friends_noself, "defense")
		self:sort(self.enemies, "defense")
		if table.contains(choices, "add") then
			if self:isFriend(use.from) then
				for _, friend in ipairs(self.friends_noself) do
					if use.to:contains(friend) or not self:hasTrickEffective(use.card, friend, use.from) or self.room:isProhibited(use.from, friend, use.card) then continue end
					if friend:getJudgingArea():isEmpty() or friend:containsTrick("YanxiaoCard") or not self:needToThrowArmor(friend) or
						(use.card:isKindOf("Dismantlement") and not use.from:canDiscard(friend, friend:getArmor():getEffectiveId())) then continue end
					if not use.card:targetFilter(players, friend, use.from) then continue end
					self.sheyan_extra_target = friend
					return "add"
				end
				for _, enemy in ipairs(self.enemies) do
					if use.to:contains(enemy) or not self:hasTrickEffective(use.card, enemy, use.from) or self.room:isProhibited(use.from, enemy, use.card) then continue end
					if not use.card:targetFilter(players, enemy, use.from) or self:doNotDiscard(enemy, "he") then continue end
					self.sheyan_extra_target = enemy
					return "add"
				end
			else
				for _, friend in ipairs(self.friends_noself) do
					if use.to:contains(friend) or not self:hasTrickEffective(use.card, friend, use.from) or self.room:isProhibited(use.from, friend, use.card) then continue end
					if not use.card:targetFilter(players, friend, use.from) then continue end
					if use.card:isKindOf("Snatch") and not friend:isNude() then continue end
					if use.card:isKindOf("Dismantlement") then
						local candis = false
						for _,c in sgs.qlist(friend:getCards("he")) do
							if c:isKindOf("Armor") then continue end
							if use.from:canDiscard(friend, c:getEffectiveId()) then
								candis = true
								break
							end
						end
						if candis then continue end
					end
					if not friend:getJudgingArea():isEmpty() and not friend:containsTrick("YanxiaoCard") then
						self.sheyan_extra_target = friend
						return "add"
					elseif self:needToThrowArmor(friend) and (not use.card:isKindOf("Dismantlement") or use.from:canDiscard(friend, friend:getArmor():getEffectiveId())) then
						self.sheyan_extra_target = friend
						return "add"
					end
				end
				for _, enemy in ipairs(self.enemies) do
					if use.to:contains(enemy) or not self:hasTrickEffective(use.card, enemy, use.from) then continue end
					if not use.card:targetFilter(players, enemy, use.from) or self:doNotDiscard(enemy, "he") then continue end
					self.sheyan_extra_target = enemy
					return "add"
				end
			end
		elseif table.contains(choices, "remove") then
			if not self:isFriend(use.from) then
				for _, enemy in ipairs(self.enemies) do
					if not use.to:contains(enemy) or not self:hasTrickEffective(use.card, enemy, use.from) then continue end
					if not self:doNotDiscard(enemy, "he") or not enemy:getJudgingArea():isEmpty() then continue end
					self.sheyan_remove_target = enemy
					return "remove"
				end
				for _, friend in ipairs(self.friends_noself) do
					if not use.to:contains(enemy) or not self:hasTrickEffective(use.card, enemy, use.from) then continue end
					if friend:isNude() and friend:containsTrick("YanxiaoCard") then
						self.sheyan_remove_target = friend
						return "remove"
					end
				end
			end
			for _, friend in ipairs(self.friends_noself) do
				if not use.to:contains(friend) or not self:hasTrickEffective(use.card, friend, use.from) then continue end
				if friend:isNude() or self:doNotDiscard(friend, "he") then continue end
				self.sheyan_remove_target = friend
				return "remove"
			end
		end
	elseif use.card:isKindOf("FireAttack") then
		if table.contains(choices, "add") then
			self:sort(self.enemies, "hp")
			for _, enemy in ipairs(self.enemies) do
				if use.to:contains(enemy) or not self:hasTrickEffective(use.card, enemy, use.from) or self.room:isProhibited(use.from, enemy, use.card) then continue end
				if not use.card:targetFilter(players, enemy, use.from) or not self:damageIsEffective(enemy, sgs.DamageStruct_Fire, use.from) then continue end
				self.sheyan_extra_target = enemy
				return "add"
			end
			for _, enemy in ipairs(self.enemies) do
				if use.to:contains(enemy) or not self:hasTrickEffective(use.card, enemy, use.from) or self.room:isProhibited(use.from, enemy, use.card) then continue end
				if not use.card:targetFilter(players, enemy, use.from) then continue end
				self.sheyan_extra_target = enemy
				return "add"
			end
		end
	elseif use.card:isKindOf("IronChain") then
		if table.contains(choices, "remove") then
			local tos = sgs.QList2Table(use.to)
			self:sort(tos, "defense")
			for _,p in ipairs(tos) do
				if not self:hasTrickEffective(use.card, p, use.from) then continue end
				if self:isFriend(p) and not p:isChained() and not p:hasSkill("qianjie") then
					self.sheyan_remove_target = p
					return "remove"
				elseif self:isEnemy(p) and p:isChained() and not p:hasSkill("jieying") then
					self.sheyan_remove_target = p
					return "remove"
				end
			end
		elseif table.contains(choices, "add") then
			self:sort(self.friends_noself, "defense")
			for _,friend in ipairs(self.friends_noself) do
				if use.to:contains(friend) or not self:hasTrickEffective(use.card, friend, use.from) or self.room:isProhibited(use.from, friend, use.card) then continue end
				if friend:isChained() and not enemy:hasSkill("jieying") then
					self.sheyan_extra_target = friend
					return "add"
				end
			end
			self:sort(self.enemies, "defense")
			for _,enemy in ipairs(self.enemies) do
				if use.to:contains(enemy) or not self:hasTrickEffective(use.card, enemy, use.from) or self.room:isProhibited(use.from, enemy, use.card) then continue end
				if not enemy:isChained() and not enemy:hasSkill("qianjie") then
					self.sheyan_extra_target = enemy
					return "add"
				end
			end
		end
	elseif use.card:isKindOf("Duel") then
		if table.contains(choices, "add") then
			self:sort(self.enemies, "hp")
			for _,enemy in ipairs(self.enemies) do
				if use.to:contains(enemy) or not self:hasTrickEffective(use.card, enemy, use.from) or self.room:isProhibited(use.from, enemy, use.card) then continue end
				if not use.card:targetFilter(players, enemy, use.from) then continue end
				self.sheyan_extra_target = enemy
				return "add"
			end
		end
	else
		
	end
	return "cancel"
end

sgs.ai_skill_playerchosen.sheyan = function(self, targets)
	if not self.sheyan_extra_target and not self.sheyan_remove_target then self.room:writeToConsole("sheyan player chosen error!!") end
	return self.sheyan_extra_target or self.sheyan_remove_target
end

sgs.ai_skill_use["@@sheyan!"] = function(self, prompt) -- extra target for Collateral
	if not self.sheyan_collateral then self.room:writeToConsole("sheyan player chosen error!!") end
	return "@ExtraCollateralCard=.->" .. self.sheyan_collateral[1] .. "+" .. self.sheyan_collateral[2]
end

--抚蛮
local fuman_skill = {}
fuman_skill.name = "fuman"
table.insert(sgs.ai_skills, fuman_skill)
fuman_skill.getTurnUseCard = function(self, inclusive)
	if #self.friends_noself > 0 then
		return sgs.Card_Parse("@FumanCard=.")
	end
end

sgs.ai_skill_use_func.FumanCard = function(card, use, self)
	local handcards = self.player:getHandcards()
    local slashs = {}
    for _,c in sgs.qlist(handcards) do
        if c:isKindOf("Slash") then
			table.insert(slashs, c)
        end
    end
    if #slashs == 0 then return end
    self:sortByUseValue(slashs)
	
    self:sort(self.friends_noself, "handcard")
	for _,p in ipairs(self.friends_noself) do
        if p:getMark("fuman_target-PlayClear") == 0 and not self:needKongcheng(p, true) and not self:willSkipPlayPhase(p) and not hasManjuanEffect(p) then
			use.card = sgs.Card_Parse("@FumanCard=" .. slashs[1]:getEffectiveId())
			if use.to then
				use.to:append(p)
				return
			end
        end
    end
end

sgs.ai_use_priority.FumanCard = sgs.ai_use_priority.Slash - 0.1
sgs.ai_use_value.FumanCard = 4
 
sgs.ai_card_intention.FumanCard = function(self,card, from, tos)
    local to = tos[1]
    local intention = -70
    if hasManjuanEffect(to) then
        intention = 0
    elseif self:needKongcheng(to, true) then
        intention = 0
    end
    sgs.updateIntention(from, to, intention)
end

--图南
local tunan_skill = {}
tunan_skill.name = "tunan"
table.insert(sgs.ai_skills, tunan_skill)
tunan_skill.getTurnUseCard = function(self, inclusive)
	if not self.player:hasUsed("TunanCard") then
		return sgs.Card_Parse("@TunanCard=.")
	end
end

sgs.ai_skill_use_func.TunanCard = function(card, use, self)
	self:updatePlayers()
	self:sort(self.friends_noself, "defense")
	self:sort(self.enemies, "defense")
	local targets = {}
	local slash = sgs.Sanguosha:cloneCard("slash")
	slash:deleteLater()
	for i = #self.friends_noself, 1, -1 do
		for _,enemy in ipairs(self.enemies) do
			if self.friends_noself[i]:canSlash(enemy, slash, true) and self:slashIsEffective(slash, enemy) and sgs.isGoodTarget(enemy, self.enemies, self) then
				use.card = card
				if use.to then
					use.to:append(self.friends_noself[i])
					return
				end
			end
		end
	end
	use.card = card
	if use.to then
		use.to:append(self.friends_noself[#self.friends_noself])
	end
end

sgs.ai_use_priority.TunanCard = 3
sgs.ai_use_value.TunanCard = 3
sgs.ai_card_intention.TunanCard = -80

sgs.ai_skill_choice.tunan = function(self, choices, data)
	self:updatePlayers()
	self:sort(self.enemies, "defense")
	local card = data:toCard()
	if card:targetFixed() then
		if card:isKindOf("Armor") or card:isKindOf("DefensiveHorse") then
			local equip_index = card:getRealCard():toEquipCard():location()
			if self.player:getEquip(equip_index) == nil then
				return "use"
			end
		end
		if card:isKindOf("AOE") then
			if self:getAoeValue(card) > 0 then
				return "use"
			end
		end
		if card:isKindOf("Peach") and self.player:getLostHp() > 0 then
			return "use"
		end
		if card:isKindOf("ExNihilo") and self:hasTrickEffective(card, self.player, self.player) then
			return "use"
		end
	else
		local dummyuse = { isDummy = true, to = sgs.SPlayerList() }
		self:useCardByClassName(card, dummyuse)
		if not dummyuse.to:isEmpty() then
			return "use"
		end
	end

	local slash = sgs.Sanguosha:cloneCard("slash")
	slash:addSubcard(card)
	slash:setSkillName("_tunan")
	slash:deleteLater()
	local dummy_use = { isDummy = true, to = sgs.SPlayerList(), current_targets = {} }
	self:useCardSlash(slash, dummy_use)
	if dummy_use.card and dummy_use.to:length() > 0 then
		return "slash"
	end
	return "use"
end

sgs.ai_skill_use["@@tunan1!"] = function(self, prompt)
	local id = self.player:getMark("tunan_id-PlayClear") - 1
	if id < 0 then return "." end
	local card = sgs.Sanguosha:getEngineCard(id)
	if card:targetFixed() then
		return card:toString()
	else
		local targets = {}
		if card:isKindOf("Slash") then
			local dummy_use = { isDummy = true, to = sgs.SPlayerList(), current_targets = {} }
			self:useCardSlash(card, dummy_use)
			if dummy_use.card and dummy_use.to:length() > 0 then
				for _,p in sgs.qlist(dummy_use.to) do
					table.insert(targets, p:objectName())
				end
				return card:toString() .. "->" .. table.concat(targets, "+")
			end
		end
		local dummy_use = { isDummy = true, to = sgs.SPlayerList() }
		self:useCardByClassName(card, dummy_use)
		if dummy_use.card and not dummy_use.to:isEmpty() then
			for _, p in sgs.qlist(dummy_use.to) do
				table.insert(targets, p:objectName())
			end
			if #targets > 0 then
				return card:toString() .. "->" .. table.concat(targets, "+")
			end
		end
	end
	return "."
end

sgs.ai_skill_use["@@tunan2!"] = function(self, prompt)
	local id = self.player:getMark("tunan_id-PlayClear") - 1
	if id < 0 then return "." end
	local slash = sgs.Sanguosha:cloneCard("slash")
	slash:addSubcard(id)
	slash:setSkillName("_tunan")
	slash:deleteLater()
	local dummy_use = { isDummy = true, to = sgs.SPlayerList(), current_targets = {} }
	self:useCardSlash(slash, dummy_use)
	if dummy_use.card and dummy_use.to:length() > 0 then
		local targets = {}
		for _,p in sgs.qlist(dummy_use.to) do
			table.insert(targets, p:objectName())
		end
		return slash:toString() .. "->" .. table.concat(targets, "+")
	end
	return "."
end

--闭境
sgs.ai_skill_cardask["bijing-invoke"] = function(self, data)
	local cards = {}
	for _,c in sgs.qlist(self.player:getCards("h")) do
		if c:isKindOf("Jink") then
			table.insert(cards, c)
		end
	end
	if #cards > 0 then
		self:sortByKeepValue(cards)
		return "$" .. cards[1]:getEffectiveId()
	end
	
	for _,c in sgs.qlist(self.player:getCards("h")) do
		if c:isKindOf("Slash") then
			table.insert(cards, c)
		end
	end
	if #cards > 0 then
		self:sortByKeepValue(cards)
		return "$" .. cards[1]:getEffectiveId()
	end
	
	return "."
end

--点虎
function getDianhuTarget(self, targets, RolePredictable)
	if not RolePredictable then
		for _, p in sgs.qlist(targets) do
			if p:hasSkill("shibei") then return p end
		end
		for _, p in sgs.qlist(targets) do
			if p:hasSkills(sgs.recover_skill) then return p end
		end
	else
		for _, p in sgs.qlist(targets) do
			if not self.player:isYourFriend(p) and p:hasSkill("shibei") then return p end
		end
		for _, p in sgs.qlist(targets) do
			if not self.player:isYourFriend(p) and p:hasSkills(sgs.recover_skill) then return p end
		end
	end
	return nil
end

sgs.ai_skill_playerchosen.dianhu = function(self, targets)
	if self.player:getRole() == "rebel" and self.room:getLord() then
		return self.room:getLord()
	end
	local target = getDianhuTarget(self, targets, sgs.isRolePredictable())
	if target then return target end
	for _,p in sgs.qlist(targets) do
		if self:isEnemy(p) then
			return p
		end
	end
	if self.player:getRole() == "loyalist" and self.room:getLord() then
		local new_targets = sgs.SPlayerList()
		for _,p in sgs.qlist(targets) do
			if p:isLord() then continue end
			new_targets:append(p)
		end
		if not new_targets:isEmpty() then return new_targets:at(math.random(0, new_targets:length() - 1)) end
	end
	return targets:at(math.random(0, targets:length() - 1))
end

--谏计
local jianji_skill = {}
jianji_skill.name = "jianji"
table.insert(sgs.ai_skills, jianji_skill)
jianji_skill.getTurnUseCard = function(self, inclusive)
	if not self.player:hasUsed("JianjiCard") and #self.friends_noself > 0 then
		return sgs.Card_Parse("@JianjiCard=.")
	end
end

sgs.ai_skill_use_func.JianjiCard = function(card, use, self)
	self:updatePlayers()
	self:sort(self.friends_noself, "handcard")
	for _, friend in ipairs(self.friends_noself) do
		if self:canDraw(friend) then
			use.card = card
			if use.to then use.to:append(friend) return end
		end
	end
	for _, friend in ipairs(self.friends_noself) do
		if not hasManjuanEffect(friend) then
			use.card = card
			if use.to then use.to:append(friend) return end
		end
	end
	for _, friend in ipairs(self.friends_noself) do
		if not hasManjuanEffect(friend, true) then
			use.card = card
			if use.to then use.to:append(friend) return end
		end
	end
end

sgs.ai_use_priority.JianjiCard = 7
sgs.ai_use_value.JianjiCard = 7
sgs.ai_card_intention.JianjiCard = -20

sgs.ai_skill_use["@@jianji"] = function(self, prompt)
	local id = self.player:getMark("jianji_id-PlayClear") - 1
	if id < 0 then return "." end
	local card = sgs.Sanguosha:getEngineCard(id)
	if card:targetFixed() then
		if card:isKindOf("Peach") then
			if self:isWeak() then
				return card:toString()
			end
			if self:isWeak(self.friends_noself) then
				return "."
			end
			return card:toString()
		end
		if card:isKindOf("EquipCard") then
			local equip_index = card:getRealCard():toEquipCard():location()
			if self.player:getEquip(equip_index) == nil then
				return card:toString()
			end
		end
		if card:isKindOf("AOE") then
			if self:getAoeValue(card) > 0 then
				return card:toString()
			end
		end
		if card:isKindOf("Analeptic") then
			return "."
		end
		if card:isKindOf("ExNihilo") then
			return card:toString()
		end
	else
		local dummy_use = { isDummy = true, to = sgs.SPlayerList() }
		self:useCardByClassName(card, dummy_use)
		if dummy_use.card and not dummy_use.to:isEmpty() then
			local targets = {}
			for _, p in sgs.qlist(dummy_use.to) do
				table.insert(targets, p:objectName())
			end
			if #targets > 0 then
				return card:toString() .. "->" .. table.concat(targets, "+")
			end
		end
	end
	return "."
end

--蒺藜
sgs.ai_skill_invoke.jili = true

--翊赞
local yizan_skill = {}
yizan_skill.name = "yizan"
table.insert(sgs.ai_skills, yizan_skill)
yizan_skill.getTurnUseCard = function(self, inclusive)
	local basic, notbasic = {}, {}
	for _,c in sgs.qlist(self.player:getCards("he")) do
		if c:isKindOf("BasicCard") then
			table.insert(basic, c)
		else
			if c:isKindOf("SkillCard") then continue end
			table.insert(notbasic, c)
		end
	end
	for _,id in sgs.qlist(self.player:getHandPile()) do
		local c = sgs.Sanguosha:getCard(id)
		if c:isKindOf("BasicCard") then
			table.insert(basic, c)
		else
			if c:isKindOf("SkillCard") then continue end
			table.insert(notbasic, c)
		end
	end
	local name = self:ZhanyiUseBasic()
	if name and #basic > 0 then
		local use_cards = {}
		self:sortByUseValue(basic, true)
		table.insert(use_cards, basic[1]:getEffectiveId())
		if self.player:property("yizan_level"):toInt() <= 0 then
			if #notbasic <= 0 and #basic <= 1 then return end
			if self:needToThrowArmor() and self.player:getArmor() then
				table.insert(use_cards, self.player:getArmor():getEffectiveId())
			elseif #notbasic > 0 then
				self:sortByUseValue(notbasic, true)
				table.insert(use_cards, notbasic[1]:getEffectiveId())
			else
				table.insert(use_cards, basic[2]:getEffectiveId())
			end
		end
		return sgs.Card_Parse("@YizanCard=" .. table.concat(use_cards, "+") .. ":" .. name)
	end
end

sgs.ai_skill_use_func.YizanCard = function(card, use, self)
	local userstring = card:toString()
	userstring = userstring:split(":")[3]
	local yizancard = sgs.Sanguosha:cloneCard(userstring, card:getSuit(), card:getNumber())
	yizancard:setSkillName("yizan")
	if yizancard:getTypeId() == sgs.Card_TypeBasic then
		if not use.isDummy and use.card and yizancard:isKindOf("Slash") and (not use.to or use.to:isEmpty()) then return end
		self:useBasicCard(yizancard, use)
	end
	if not use.card then return end
	use.card = card
end

sgs.ai_use_priority.YizanCard = 3
sgs.ai_use_value.YizanCard = 3

sgs.ai_cardsview_valuable.yizan = function(self, class_name, player)
	local classname2objectname = {
		["Slash"] = "slash", ["Jink"] = "jink",
		["Peach"] = "peach", ["Analeptic"] = "analeptic",
		["FireSlash"] = "fire_slash", ["ThunderSlash"] = "thunder_slash"
	}
	local name = classname2objectname[class_name]
	if not name then return end
	
	local basic, notbasic = {}, {}
	for _,c in sgs.qlist(player:getCards("he")) do
		if c:isKindOf("BasicCard") then
			table.insert(basic, c)
		else
			table.insert(notbasic, c)
		end
	end
	for _,id in sgs.qlist(player:getHandPile()) do
		local c = sgs.Sanguosha:getCard(id)
		if c:isKindOf("BasicCard") then
			table.insert(basic, c)
		else
			table.insert(notbasic, c)
		end
	end
	
	if #basic <= 0 then return end
	local level = player:property("yizan_level"):toInt()
	if (#notbasic <= 0 and #basic <= 1) and level <= 0 then return end
	
	for _,c in ipairs(basic) do
		if c:isKindOf(class_name) then return end
	end
	
	if class_name == "Peach" and player:getMark("Global_PreventPeach") > 0 then return end
	
	local use_cards = {}
	self:sortByUseValue(basic, true)
	table.insert(use_cards, basic[1]:getEffectiveId())
	if level <= 0 then
		if self:needToThrowArmor() and player:getArmor() then
			table.insert(use_cards, player:getArmor():getEffectiveId())
		elseif #notbasic > 0 then
			self:sortByUseValue(notbasic, true)
			table.insert(use_cards, notbasic[1]:getEffectiveId())
		elseif #basic >= 2 then
			table.insert(use_cards, basic[2]:getEffectiveId())
		else
			return
		end
	end
	return ("@YizanCard=" .. table.concat(use_cards, "+") .. ":" .. name)
end

sgs.ai_skill_choice.yizan_saveself = function(self, choices)
	if self:getCard("Peach") or not self:getCard("Analeptic") then return "peach" else return "analeptic" end
end

sgs.ai_skill_choice.yizan_slash = function(self, choices)
	return "slash"
end

sgs.ai_cardneed.yizan = function(to, card, self)
	if to:property("yizan_level"):toInt() <= 0 then return false end
	return card:isKindOf("BasicCard")
end

--武缘
local wuyuan_skill = {}
wuyuan_skill.name = "wuyuan"
table.insert(sgs.ai_skills, wuyuan_skill)
wuyuan_skill.getTurnUseCard = function(self, inclusive)
	if self.player:hasUsed("WuyuanCard") or #self.friends_noself == 0 then return false end
	return sgs.Card_Parse("@WuyuanCard=.")
end

sgs.ai_skill_use_func.WuyuanCard = function(card, use, self)
	local red_tf_slash, red_slash, tf_slash, slash = {}, {}, {}, {}
	for _,c in sgs.qlist(self.player:getCards("h")) do
		if c:isKindOf("Slash") then
			table.insert(slash, c)
			if c:isRed() and c:objectName() ~= "slash" then
				table.insert(red_tf_slash, c)
			end
			if c:isRed() then
				table.insert(red_slash, c)
			end
			if c:objectName() ~= "slash" then
				table.insert(tf_slash, c)
			end
		end
	end
	if #slash <= 0 then return end
	
	if self:isWeak(self.friends_noself) then
		self:sort(self.friends_noself, "hp")
		local target
		for _,p in ipairs(self.friends_noself) do
			if not self:isWeak(p) or p:getLostHp() <= 0 then continue end
			target = p
			break
		end
		if target then
			local id
			if #red_tf_slash > 0 then
				self:sortByUseValue(red_tf_slash)
				id = red_tf_slash[1]:getEffectiveId()
			end
			if #red_slash > 0 then
				self:sortByUseValue(red_slash)
				id = red_tf_slash[1]:getEffectiveId()
			end
			use.card = sgs.Card_Parse("@WuyuanCard=" .. id)
			if use.to then use.to:append(target) return end
		end
	end
	
	if #red_tf_slash > 0 then
		self:sortByUseValue(red_tf_slash)
		self:sort(self.friends_noself, "defense")
		for _,p in ipairs(self.friends_noself) do
			if self:canDraw(p) and p:getLostHp() > 0 then
				use.card = sgs.Card_Parse("@WuyuanCard=" .. red_tf_slash[1]:getEffectiveId())
				if use.to then use.to:append(p) return end
			end
		end
	end
	
	if #tf_slash > 0 then
		self:sortByUseValue(tf_slash)
		local friend = self:findPlayerToDraw(false, 2)
		if friend then
			use.card = sgs.Card_Parse("@WuyuanCard=" .. tf_slash[1]:getEffectiveId())
			if use.to then use.to:append(friend) return end
		end
	end
	
	if #red_tf_slash > 0 then
		self:sortByUseValue(red_tf_slash)
		local friend = self:findPlayerToDraw(false, 2)
		if friend then
			use.card = sgs.Card_Parse("@WuyuanCard=" .. red_tf_slash[1]:getEffectiveId())
			if use.to then use.to:append(friend) return end
		end
	end
	
	if #slash > 0 then
		self:sortByUseValue(slash)
		local num = 1
		if slash[1]:objectName() ~= "slash" then
			num	= 2
		end
		local friend = self:findPlayerToDraw(false, num)
		if friend then
			use.card = sgs.Card_Parse("@WuyuanCard=" .. slash[1]:getEffectiveId())
			if use.to then use.to:append(friend) return end
		end
	end
	
	if #slash > 0 then
		self:sortByUseValue(slash)
		self:sort(self.friends_noself, "defense")
		for _,p in ipairs(self.friends_noself) do
			if self:canDraw(p) then
				use.card = sgs.Card_Parse("@WuyuanCard=" .. slash[1]:getEffectiveId())
				if use.to then use.to:append(p) return end
			end
		end
	end
end

sgs.ai_use_value.WuyuanCard = 5.9
sgs.ai_use_priority.WuyuanCard = 4
sgs.ai_card_intention.WuyuanCard = -70

sgs.ai_cardneed.wuyuan = function(to, card, self)
	return card:isKindOf("Slash")
end

--誉虚
sgs.ai_skill_invoke.yuxu = true

sgs.ai_skill_discard.yuxu = function(self, discard_num, min_num, optional, include_equip)
	return self:askForDiscard("dummyreason", 1, 1, false, true)
end

--实荐
sgs.ai_skill_cardask["@shijian-discard"] = function(self, data)
	local player = data:toPlayer()
	if not self:isFriend(player) then
		if player:getHandcardNum() <= 2 and self:isWeak() and self.player:getArmor() and self.player:hasArmorEffect("silver_lion") and self.player:getLostHp() > 0 then
			return "$" .. self.player:getArmor():getEffectiveId()
		end
		return "."
	end
	if player:hasSkill("yuxu", true) then
		if self:isWeak() and self.player:getArmor() and self.player:hasArmorEffect("silver_lion") and self.player:getLostHp() > 0 then
			return "$" .. self.player:getArmor():getEffectiveId()
		end
		return "."
	end
	
	if player:getHandcardNum() <= 2 then return "." end
	local cards = sgs.QList2Table(self.player:getCards("he"))
	self:sortByKeepValue(cards)
	return "$" .. cards[1]:getEffectiveId()
end

--蛮嗣
sgs.ai_skill_invoke.mansi = function(self, data)
	return self:canDraw()
end

--薮影
sgs.ai_skill_cardask["souying-invoke"] = function(self, data)
	local damage = data:toDamage()
	local cards = sgs.QList2Table(self.player:getCards("h"))
	self:sortByKeepValue(cards)
	if damage.from:objectName() == self.player:objectName() then
		local male = damage.to
		if self:isFriend(male) then return "." end
		local n = 0
		if self:isEnemy(male) and damage.nature ~= sgs.DamageStruct_Normal and male:isChained() then
			for _,p in sgs.qlist(self.room:getAllPlayers()) do
				if not p:isChained() then continue end
				if p:getHp() > damage.damage or hasBuquEffect(p) or self:cantDamageMore(damage.from, p) or canNiepan(p) or
					not self:damageIsEffective(p, damage.nature, damage.from) then continue end
				if self:isFriend(p) then
					n = n + 1
					if p:isLord() then
						n = n + 10
					end
				elseif self:isEnemy(p) then  --判断天香 待补充
					n = n - 1
					if p:isLord() then
						n = n - 10
					end
				end
			end
		end
		if n > 0 then return "." end
		return "$" .. cards[1]:getEffectiveId()
	else
		local male = damage.from
		if self:isFriend(male) and damage.nature ~= sgs.DamageStruct_Normal and self.player:isChained() then 
			for _,p in sgs.qlist(self.room:getAllPlayers()) do
				if not p:isChained() or not self:damageIsEffective(p, damage.nature, damage.from) then continue end
				if self:isFriend(p) then
					n = n + 1
					if p:isLord() then
						n = n + 10
					end
				elseif self:isEnemy(p) then  --判断天香 待补充
					n = n - 1
					if p:isLord() then
						n = n - 10
					end
				end
			end
			if n > 0 then return "." end
			return "$" .. cards[1]:getEffectiveId()
		else
			return "$" .. cards[1]:getEffectiveId()
		end
	end
end

--战缘
sgs.ai_skill_playerchosen.zhanyuan = function(self, targets)
	local friends = {}
	for _,p in sgs.qlist(targets) do
		if self:isFriend(p) and p:objectName() ~= self.player:objectName() then
			table.insert(friends, p)
		end
	end
	if #friends > 0 then
		self:sort(friends)
		return friends[#friends]
	end
	
	if targets:contains(self.player) then return self.player end
	return nil
end

--系力
sgs.ai_skill_cardask["xili-invoke"] = function(self, data)
	local use = data:toCardUse()
	local n, enemy_effective, friend_effective = 0, 0, 0
	local cards = sgs.QList2Table(self.player:getCards("h"))
	self:sortByKeepValue(cards)
	local lord = self.room:getLord()
	if lord and self:isFriend(lord) and use.to:contains(lord) then return "." end
	if lord and self:isEnemy(lord) and use.to:contains(lord) and not self:cantDamageMore(use.from, lord) then
		if not self:slashIsEffective(use.card, lord, use.from) or (lord:hasArmorEffect("eight_diagram") and not self:isWeak(lord)) or
			getKnownCard(lord, self.player, "Jink", true, "hej") > 0 then return "." end
		return "$" .. cards[1]:getEffectiveId()
	end
	
	for _,p in sgs.qlist(use.to) do
		if self:slashIsEffective(use.card, p, use.from) or self:cantDamageMore(use.from, p) then
			if self:isFriend(p) then
				friend_effective = friend_effective + 1
			elseif self:isEnemy(p) then
				enemy_effective = enemy_effective + 1
			end
		end
		if p:hasArmorEffect("eight_diagram") then
			if self:isFriend(p) then
				n = n + 1
			elseif self:isEnemy(p) then
				n = n - 1
			end
		end
		if getKnownCard(p, self.player, "Jink", true, "hej") > 0 then
			if self:isFriend(p) then
				n = n + 1
			elseif self:isEnemy(p) then
				n = n - 1
			end
		end
	end
	if friend_effective >= enemy_effective or n > 0 then return "." end
	return "$" .. cards[1]:getEffectiveId()
end

--第二版蛮嗣
local secondmansi_skill = {}
secondmansi_skill.name = "secondmansi"
table.insert(sgs.ai_skills, secondmansi_skill)
secondmansi_skill.getTurnUseCard = function(self)
	if self.player:isKongcheng() or self.player:hasUsed("SecondMansiCard") then return end
	local savage_assault = sgs.Sanguosha:cloneCard("savage_assault")
	savage_assault:addSubcards(self.player:getHandcards())
	savage_assault:setSkillName("secondmansi")
	savage_assault:deleteLater()
	if not savage_assault:isAvailable(self.player) or self:getAoeValue(savage_assault) <= 0 then return end
	local handcards = sgs.QList2Table(self.player:handCards())
	return sgs.Card_Parse("@SecondMansiCard=" .. table.concat(handcards, "+") .. ":" .. "savage_assault")
end

sgs.ai_skill_use_func.SecondMansiCard = function(card, use, self)
	local userstring = card:toString()
	userstring = (userstring:split(":"))[3]
	local sa = sgs.Sanguosha:cloneCard(userstring, card:getSuit(), card:getNumber())
	sa:setSkillName("secondmansi")
	self:useTrickCard(sa, use)
	if use.card then
		for _, acard in sgs.qlist(self.player:getHandcards()) do
			if isCard("Peach", acard, self.player) and self.player:getHandcardNum() > 1 and self.player:isWounded()
				and not self:needToLoseHp(self.player) then
					use.card = acard
					return
			end
		end
		use.card = card
	end
end

sgs.ai_use_priority.SecondMansiCard = 1.5

--第二版薮影
sgs.ai_skill_cardask["@secondsouying-dis"] = function(self, data)
	local use = data:toCardUse()
	if self:isWeak() and self.player:getArmor() and self.player:hasArmorEffect("silver_lion") and self.player:getLostHp() > 0 then
		return "$" .. self.player:getArmor():getEffectiveId()
	end
	local cards = sgs.QList2Table(self.player:getCards("he"))
	self:sortByUseValue(cards)
	if self:getUseValue(cards[#cards]) > self:getUseValue(use.card) then
		return "$" .. cards[#cards]:getEffectiveId()
	end
	return "."
end

sgs.ai_skill_cardask["@secondsouying-dis2"] = function(self, data)
	local use = data:toCardUse()
	if self:isWeak() and self.player:getArmor() and self.player:hasArmorEffect("silver_lion") and self.player:getLostHp() > 0 then
		return "$" .. self.player:getArmor():getEffectiveId()
	end
	local cards = sgs.QList2Table(self.player:getCards("he"))
	self:sortByKeepValue(cards)
	if use.card:isKindOf("Slash") then
		if not self:slashIsEffective(use.card, self.player, use.from) then return "." end
	elseif use.card:isKindOf("TrickCard") then
		if not self:hasTrickEffective(use.card, self.player, use.from) then return "." end
		if self:isFriend(use.from) then return "." end
	end
	return "$" .. cards[1]:getEffectiveId()
end

--第二版战缘
sgs.ai_skill_playerchosen.secondzhanyuan = function(self, targets)
	local friends = {}
	for _,p in sgs.qlist(targets) do
		if self:isFriend(p) and p:objectName() ~= self.player:objectName() then
			table.insert(friends, p)
		end
	end
	if #friends > 0 then
		self:sort(friends)
		return friends[#friends]
	end
	return nil
end

--第二版系力
sgs.ai_skill_cardask["@secondxili-dis"] = function(self, data)
	local damage = data:toDamage()
	local cards = sgs.QList2Table(self.player:getCards("he"))
	self:sortByKeepValue(cards)
	if self:isFriend(damage.from) and not self:isFriend(damage.to) then
		if self:isWeak() and self.player:getArmor() and self.player:hasArmorEffect("silver_lion") and self.player:getLostHp() > 0 then
			return "$" .. self.player:getArmor():getEffectiveId()
		end
		if self:cantDamageMore(damage.from, damage.to) then return "." end
		return "$" .. cards[1]:getEffectiveId()
	elseif self:isEnemy(damage.from) and self:isEnemy(damage.to) then
		if self:isWeak() and self.player:getArmor() and self.player:hasArmorEffect("silver_lion") and self.player:getLostHp() > 0 then
			return "$" .. self.player:getArmor():getEffectiveId()
		end
		if self:cantDamageMore(damage.from, damage.to) then return "." end
		return "$" .. cards[1]:getEffectiveId()
	else
		if self:cantDamageMore(damage.from, damage.to) then
			if self:isWeak() and self.player:getArmor() and self.player:hasArmorEffect("silver_lion") and self.player:getLostHp() > 0 then
				return "$" .. self.player:getArmor():getEffectiveId()
			end
		end
	end
	return "."
end

--弘德
sgs.ai_skill_playerchosen.hongde = function(self, targets)
	return self:findPlayerToDraw(false, 1)
end

--定叛
local dingpan_skill = {}
dingpan_skill.name = "dingpan"
table.insert(sgs.ai_skills, dingpan_skill)
dingpan_skill.getTurnUseCard = function(self)
	local rebel = 0
	for _,p in sgs.qlist(self.room:getAlivePlayers()) do
		if p:getRole() == "rebel" then
			rebel = rebel + 1
		end
	end
    if self.player:usedTimes("DingpanCard") >= rebel then return end
	return sgs.Card_Parse("@DingpanCard=.")
end

sgs.ai_skill_use_func.DingpanCard = function(card, use, self)
	local friends, enemies = {}, {}
	for _, player in sgs.qlist(self.room:getPlayers()) do
        if not player:getEquips():isEmpty() then
            if self:isFriend(player) and self:canDraw(player) then
                table.insert(friends, player)
            elseif self:isEnemy(player) and not self:doNotDiscard(player, "e") 
                and not player:hasArmorEffect("silver_lion") and
                not self:getDamagedEffects(player) and not self:needToLoseHp(player) then
                table.insert(enemies, player)
            end
        end
    end
	if #friends == 0 and #enemies == 0 then return end
	
	if self:needToThrowArmor() then
		use.card = card
		if use.to then use.to:append(self.player) return end
	end
	
	self:sort(friends)
	self:sort(enemies)
	
	for _, friend in ipairs(friends) do
		if self:needToThrowArmor(friend) then
			use.card = card
			if use.to then use.to:append(friend) return end
		end
	end
	
	for _, enemy in ipairs(enemies) do
		if self:needKongcheng(enemy, true) then
			use.card = card
			if use.to then use.to:append(enemy) return end
		end
	end
	
	for _, enemy in ipairs(enemies) do
		if enemy:containsTrick("indulgence") and not enemy:containsTrick("YanxiaoCard") then
			use.card = card
			if use.to then use.to:append(enemy) return end
        end
	end
	
	for i = #friends, 1, -1 do
		local friend = friends[i]
		if not self:isWeak(friend) and (friend:hasSkills(sgs.lose_equip_skill) or hasTuntianEffect(friend, true)) then
			use.card = card
			if use.to then use.to:append(friend) return end
		end
	end
	
	for i = #friends, 1, -1 do
		local friend = friends[i]
		if not self:isWeak(friend) and (friend:hasSkills(sgs.lose_equip_skill) or hasTuntianEffect(friend)) then
			use.card = card
			if use.to then use.to:append(friend) return end
		end
	end
	
	if #enemies == 0 then return end
	use.card = card
	if use.to then use.to:append(enemies[1]) return end
end

sgs.ai_use_priority.DingpanCard = sgs.ai_use_priority.Slash + 0.1

sgs.ai_skill_choice.dingpan = function(self, choices, data) 
	if (self.player:hasArmorEffect("silver_lion") and self.player:getArmor()) or self:getDamagedEffects() or self:needToLoseHp() then 
        return "get" 
    end
    return "discard"
end

--闪袭
getShanxiTarget = function(self, targets)
	targets = targets or self.room:getOtherPlayers(self.player)
	local friends, enemies = {}, {}
	for _,p in sgs.qlist(targets) do
		if not self.player:canDiscard(p, "he") then continue end
		if self.player:inMyAttackRange(p) then
			if self:isFriend(p) then
				table.insert(friends, p)
			elseif self:isEnemy(p) and not self:doNotDiscard(p, "he") then
				table.insert(enemies, p)
			end
		end
    end
	if #friends == 0 and #enemies == 0 then return nil end
	self:sort(enemies, "defense")
	self:sort(friends, "defense")
	
	for _, enemy in ipairs(enemies) do
		if self:getDangerousCard(enemy) then
			return enemy
        end
    end
	
	for _, friend in ipairs(friends) do
		if self:needToThrowArmor(friend) then
			return friend
		end
	end
	
	for _, friend in ipairs(friends) do
		if friend:hasSkill("kongcheng") and friend:getHandcardNum() == 1 and self:getEnemyNumBySeat(self.player, friend) > 0 and friend:getHp() <= 2 then
			return friend
		end
	end
	
	for _, friend in ipairs(friends) do
		if (friend:hasSkill("zhiji") and friend:getMark("zhiji") == 0) or (friend:hasSkill("mobilezhiji") and friend:getMark("mobilezhiji") == 0) and
			friend:getHandcardNum() == 1 and (self:getEnemyNumBySeat(self.player, friend) == 0 or (not self:isWeak(friend) and self:getEnemyNumBySeat(self.player, friend) <= 2)) then
			return friend
		end
	end
	
	for _, enemy in ipairs(enemies) do
		if self:getValuableCard(enemy) and not self:doNotDiscard(enemy, "e") then
			return enemy
        end
	end
	
	for _, enemy in ipairs(enemies) do
		local cards = sgs.QList2Table(enemy:getHandcards())
		local flag = string.format("%s_%s_%s", "visible", self.player:objectName(), enemy:objectName())
		if #cards <= 2 and not self:doNotDiscard(enemy, "h") then
			for _, cc in ipairs(cards) do
				if (cc:hasFlag("visible") or cc:hasFlag(flag)) and (cc:isKindOf("Peach") or cc:isKindOf("Analeptic") or cc:isKindOf("ExNihilo")) then
					return enemy
				end
            end
        end
	end
	
	for _, enemy in ipairs(enemies) do
		if not self:doNotDiscard(enemy, "e") and self.player:canDiscard(enemy, "e") then
			return enemy
		end
	end
	
	self:sort(enemies, "handcard")
	for _, enemy in ipairs(enemies) do
       if not self:doNotDiscard(enemy, "h") and self.player:canDiscard(enemy, "h") then
			return enemy
		end
	end
	
	return nil
end

local shanxi_skill = {}
shanxi_skill.name = "shanxi"
table.insert(sgs.ai_skills, shanxi_skill)
shanxi_skill.getTurnUseCard = function(self)
    if self.player:hasUsed("ShanxiCard") then return end
	return sgs.Card_Parse("@ShanxiCard=.")
end

sgs.ai_skill_use_func.ShanxiCard = function(card, use, self)
	local handcards = self.player:getHandcards()
    local cards = {}
    for _,c in sgs.qlist(handcards) do
        if c:isKindOf("BasicCard") and c:isRed() and not c:isKindOf("Peach") then
            if self.player:canDiscard(self.player, c:getEffectiveId()) then
                table.insert(cards, c)
            end
        end
    end
    if #cards == 0 then return end
    self:sortByKeepValue(cards)
	
	if self:getOverflow() > 0 then
		local no_one_inMyAttackRange = true
		for _,p in sgs.qlist(self.room:getOtherPlayers(self.player)) do
			if not self.player:canDiscard(p, "he") then continue end
			if self.player:inMyAttackRange(p) then
				no_one_inMyAttackRange = false
				break
			end
		end
		if no_one_inMyAttackRange then
			for _,p in ipairs(self.friends_noself) do
				if (p:hasSkill("shenxian") and p:getPhase() == sgs.Player_NotActive) or (p:hasSkill("olshenxian") and p:getPhase() == sgs.Player_NotActive and p:getMark("olshenxian") == 0) then
					use.card = sgs.Card_Parse("@ShanxiCard=" .. cards[1]:getEffectiveId())
					return
				end
			end
		end
	end
	
	self.shanxi_target = getShanxiTarget(self)
	if not self.shanxi_target then return end
	use.card = sgs.Card_Parse("@ShanxiCard=" .. cards[1]:getEffectiveId())
end

sgs.ai_skill_playerchosen.shanxi = function(self, targets)
	if not self.shanxi_target or not targets:contains(self.shanxi_target) then
		local target = getShanxiTarget(self, targets)
		if target then return target end
		local enemies = {}
		for _, p in sgs.qlist(targets) do
			if not self:isFriend(p) then
				table.insert(enemies, p)
			end
		end
		self:sort(enemies)
		for _,p in ipairs(enemies) do
			if not self:doNotDiscard(p, "he") then
				return p
			end
		end
		if #enemies > 0 then return enemies[1] end
		return targets:at(math.random(0, targets:length() - 1))
	end
	return self.shanxi_target
end

sgs.ai_use_priority.ShanxiCard = sgs.ai_use_priority.Slash + 0.1

--下书
sgs.ai_skill_playerchosen.xiashu = function(self, targets)
	self:updatePlayers()
	self:sort(self.enemies, "handcard")
	self:sort(self.friends_noself, "defense")
	self.xiashu_target = nil
	if (self.player:getHandcardNum() < 3 and self:getCardsNum("Peach") == 0 and self:getCardsNum("Jink") == 0 and self:getCardsNum("Analeptic") == 0) or
		(self.player:getHandcardNum() <= 1 and self:getCardsNum("Peach") == 0 and self:getCardsNum("Analeptic") == 0) then
		local max_card_num = 0
		for _,enemy in ipairs(self.enemies) do
			max_card_num = math.max(max_card_num, enemy:getHandcardNum())
		end
		for _,enemy in ipairs(self.enemies) do
			if enemy:getHandcardNum() == max_card_num and enemy:getHandcardNum() > 0 then
				self.xiashu_target = enemy
				return enemy
			end
		end
	else
		for _,friend in ipairs(self.friends_noself) do
			if not hasManjuanEffect(friend) and not self:needKongcheng(friend, true) then
				self.xiashu_target = friend
				return friend
			end
		end
	end
	return nil
end

sgs.ai_skill_discard.xiashu = function(self, discard_num, min_num, optional, include_equip)
	local cards = sgs.QList2Table(self.player:getCards("h"))
	self:sortByCardNeed(cards, true)
	local to_discard = {}
	local half_all_card_num = math.max(1, math.floor(self.player:getHandcardNum() / 2))
	for i = 1, half_all_card_num, 1 do
		table.insert(to_discard, cards[i]:getEffectiveId())
	end
	return to_discard
end

sgs.ai_skill_choice.xiashu = function(self, choices, data)
	local items = choices:split("+")
	if not self.xiashu_target then
		local items = choices:split("+")
		return items[math.random(1, #items)]
	end
	local ids = data:toIntList()
	local show_need, notshow_need = 0, 0
	for _,id in sgs.qlist(ids) do
		show_need = show_need + self:cardNeed(sgs.Sanguosha:getCard(id))
	end
	local flag = string.format("%s_%s_%s", "visible", self.player:objectName(), self.xiashu_target:objectName())
	for _,c in sgs.qlist(self.xiashu_target:getHandcards()) do
		if ids:contains(c:getEffectiveId()) then continue end
		if c:hasFlag("visible") or c:hasFlag(flag) then
			notshow_need = notshow_need + self:cardNeed(c)
		else
			notshow_need = notshow_need + 0.5
		end
	end
	if show_need > notshow_need then return "getshow" end
	if show_need <= notshow_need then return "getnotshow" end
	return items[math.random(1, #items)]
end

--宽释
sgs.ai_skill_playerchosen.kuanshi = function(self, targets)
	self:updatePlayers()
	self:sort(self.friends, "defense")
	for _,friend in ipairs(self.friends) do
		return friend
	end
	return nil
end

--过论
local guolun_skill = {}
guolun_skill.name = "guolun"
table.insert(sgs.ai_skills, guolun_skill)
guolun_skill.getTurnUseCard = function(self, inclusive)
	if not self.player:hasUsed("GuolunCard") then
		return sgs.Card_Parse("@GuolunCard=.")
	end
end

sgs.ai_skill_use_func.GuolunCard = function(card, use, self)
	self:updatePlayers()
	self:sort(self.friends_noself, "handcard")
	self:sort(self.enemies, "handcard")
	self.guolun_target = nil

	for _, friend in ipairs(self.friends_noself) do
		if friend:getHandcardNum() > 0 and not hasManjuanEffect(friend) then
			use.card = card
			if use.to then
				self.guolun_target = friend
				use.to:append(friend)
				return
			end
		end
	end
	for _, enemy in ipairs(self.enemies) do
		if enemy:getHandcardNum() > 0 then
			use.card = card
			if use.to then
				self.guolun_target = enemy
				use.to:append(enemy)
				return
			end
		end
	end
end

sgs.ai_use_priority.GuolunCard = 7
sgs.ai_use_value.GuolunCard = 7

sgs.ai_skill_cardask["guolun-show"] = function(self, data)
	local id = data:toInt()
	if not id or id < 0 or not self.guolun_target then return "." end
	local card = sgs.Sanguosha:getCard(id)
	if self:isFriend(self.guolun_target) then
		local cards = sgs.QList2Table(self.player:getCards("he"))
		self:sortByUseValue(cards, true)
		if #cards > 0 then return "$" .. cards[1]:getEffectiveId() end
	else
		local num = card:getNumber()
		local canshow = {}
		for _,c in sgs.qlist(self.player:getCards("he")) do
			if c:getNumber() < num then
				table.insert(canshow, c)
			end
		end
		if #canshow > 0 then
			self:sortByUseValue(canshow, true)
			return "$" .. canshow[1]:getEffectiveId()
		end
	end
	return "."
end

--送丧
sgs.ai_skill_invoke.songsang = true

--弼政
sgs.ai_skill_playerchosen.bizheng = function(self, targets)
	local friends = {}
	for _,p in ipairs(self.friends_noself) do
		if self:canDraw(p) and p:getHandcardNum() + 2 <= p:getMaxHp() then
			table.insert(friends, p)
		end
	end
	if #friends > 0 then
		self:sort(friends)
		return friends[1]
	end
	for _,p in ipairs(self.friends_noself) do
		if self:canDraw(p) then
			table.insert(friends, p)
		end
	end
	if #friends > 0 then
		self:sort(friends)
		return friends[1]
	end
	return nil
end

sgs.ai_skill_discard.bizheng = function(self, discard_num, min_num, optional, include_equip)
	return self:askForDiscard("dummyreason", 2, 2, false, true)
end

--佚典
sgs.ai_skill_use["@@yidian"] = function(self, prompt) -- extra target for Collateral
	local dummy_use = { isDummy = true, to = sgs.SPlayerList(), current_targets = {} }
	local tos = self.player:property("extra_collateral_current_targets"):toString():split("+")
	local card_str = self.player:property("extra_collateral"):toString()
	local card = sgs.Card_Parse(card_str)
	for _,name in ipairs(tos) do
		table.insert(dummy_use.current_targets, name)
	end
	self:useCardCollateral(card, dummy_use)
	if dummy_use.card and dummy_use.to:length() == 2 then
		return "@ExtraCollateralCard=.->" .. dummy_use.to:first():objectName() .. "+" .. dummy_use.to:last():objectName()
	end
	return "."
end

sgs.ai_skill_playerchosen.yidian = function(self, targets)
	local use = self.player:getTag("YidianData"):toCardUse()
	local dummy_use = { isDummy = true, to = sgs.SPlayerList(), current_targets = {} }
	for _,p in sgs.qlist(use.to) do
		table.insert(dummy_use.current_targets, p:objectName())
	end
	self:useCardByClassName(use.card, dummy_use)
	if dummy_use.card and dummy_use.to:length() > 0 then
		return dummy_use.to:first()
	end
	return nil
end

--联翩
sgs.ai_skill_invoke.lianpian = function(self, data)
	return self:canDraw()
end

sgs.ai_skill_playerchosen.lianpian = function(self, targets)
	targets = sgs.QList2Table(targets)
	self:sort(targets, "defense")
	for _,p in ipairs(targets) do
		if self:isFriend(p) and not self:needKongcheng(p, true) and not hasManjuanEffect(p) then
			return p
		end
	end
	for _,p in ipairs(targets) do
		if self:isFriend(p) and not self:needKongcheng(p, true) and not hasManjuanEffect(p, true) then
			return p
		end
	end
end

sgs.ai_playerchosen_intention.lianpian = -50

--观潮
sgs.ai_skill_invoke.guanchao = true

sgs.ai_skill_choice.guanchao = function(self, choices, data)
	local items = choices:split("+")
	local choice = items[math.random(1, #items)]
	if self.player:isKongcheng() then return choice end
	local handcards = sgs.QList2Table(self.player:getCards("h"))
	self:sortByDynamicUsePriority(handcards)
	if handcards[1]:getNumber() < handcards[2]:getNumber() then
		return "up"
	elseif handcards[1]:getNumber() > handcards[2]:getNumber() then
		return "down"
	end
	return choice
end

--逊贤
sgs.ai_skill_playerchosen.xunxian = function(self, targets)
	local targets = sgs.QList2Table(targets)
	self:sort(targets, "defense")
	for _,p in ipairs(targets) do
		if self:isFriend(p) and not self:needKongcheng(p, true) and not hasManjuanEffect(p) then
			return p
		end
	end
	for _,p in ipairs(targets) do
		if self:isFriend(p) and not self:needKongcheng(p, true) and not hasManjuanEffect(p, true) then
			return p
		end
	end
	return nil
end

sgs.ai_playerchosen_intention.xunxian = -50

--诱敌
sgs.ai_skill_playerchosen.spyoudi = function(self, targets)
	local num = 0
	for _,c in sgs.qlist(self.player:getCards("h")) do
		if c:isKindOf("Peach") or c:isKindOf("Slash") or c:isKindOf("ExNihilo") then
			num = num + 1
		end
	end
	if num > self.player:getHandcardNum() / 2 then return nil end
	if self:getCardsNum("Jink") == 1 and self:isWeak() and self.player:getHandcardNum() < 3 then return nil end
	local targets = sgs.QList2Table(targets)
	self:sort(targets, "defense")
	for _,p in ipairs(targets) do
		if self:isEnemy(p) and not p:isNude() and not self:doNotDiscard(p, "he") then
			return p
		end
	end
	return nil
end

sgs.ai_playerchosen_intention.spyoudi = 20

--断发
local duanfa_skill = {}
duanfa_skill.name = "duanfa"
table.insert(sgs.ai_skills, duanfa_skill)
duanfa_skill.getTurnUseCard = function(self, inclusive)
	if self.player:getMark("duanfa_num-PlayClear") < self.player:getMaxHp() then
		return sgs.Card_Parse("@DuanfaCard=.")
	end
end

sgs.ai_skill_use_func.DuanfaCard = function(card, use, self)
	if self:needToThrowArmor() and self.player:getArmor() and self.player:canDiscard(self.player, self.player:getArmor():getEffectiveId()) and
		self.player:getArmor():isBlack() then
		use.card = sgs.Card_Parse("@DuanfaCard=" .. self.player:getArmor():getEffectiveId())
	end
	local cards = sgs.QList2Table(self.player:getCards("he"))
	self:sortByKeepValue(cards)
	if self.player:hasSkills("youdi|spyoudi") then
		for _,c in ipairs(cards) do
			if c:isKindOf("Slash") and c:isBlack() then
				use.card = sgs.Card_Parse("@DuanfaCard=" .. c:getEffectiveId())
			end
		end
	end
	for _,c in ipairs(cards) do
		if c:isBlack() and not (c:isKindOf("Lightning") and self:willUseLightning(c)) then
			use.card = sgs.Card_Parse("@DuanfaCard=" .. c:getEffectiveId())
		end
	end
end

sgs.ai_use_priority.DuanfaCard = 0
sgs.ai_use_value.DuanfaCard = 2.61

--勤国
sgs.ai_skill_use["@@qinguo"] = function(self, prompt, method)
	local slash = sgs.Sanguosha:cloneCard("slash")
    slash:setSkillName("qinguo")
    slash:deleteLater()
	local dummy_use = { isDummy = true, to = sgs.SPlayerList(), current_targets = {} }
	self:useCardSlash(slash, dummy_use)
	if dummy_use.card and dummy_use.to:length() > 0 then
		local tos = {}
		for _,p in sgs.qlist(dummy_use.to) do
			table.insert(tos, p:objectName())
		end
		return "@QinguoCard=.->" .. table.concat(tos, "+")
	end
	return "."
end

--札符
local zhafu_skill = {}
zhafu_skill.name = "zhafu"
table.insert(sgs.ai_skills, zhafu_skill)
zhafu_skill.getTurnUseCard = function(self, inclusive)
	if self.player:getMark("@zhafuMark") > 0 and #self.enemies > 0 then
		return sgs.Card_Parse("@ZhafuCard=.")
	end
end

sgs.ai_skill_use_func.ZhafuCard = function(card, use, self)
	self:sort(self.enemies, "handcard")
	use.card = card
	if use.to then
		use.to:append(self.enemies[#self.enemies])
	end
end

sgs.ai_skill_cardask["zhafu-keep"] = function(self, data)
	local cards = sgs.QList2Table(self.player:getCards("h"))
	self:sortByKeepValue(cards)
	return "$" .. cards[#cards]:getEffectiveId()
end

--颂蜀
local songshu_skill = {}
songshu_skill.name = "songshu"
table.insert(sgs.ai_skills, songshu_skill)
songshu_skill.getTurnUseCard = function(self, inclusive)
	if self:needBear() then return end
	if not self.player:hasUsed("SongshuCard") then
		return sgs.Card_Parse("@SongshuCard=.")
	end
end

sgs.ai_skill_use_func.SongshuCard = function(card, use, self)
	self:sort(self.friends_noself, "handcard")
	self:sort(self.enemies, "handcard")
	local cards = sgs.CardList()
	local peach = 0
	for _, c in sgs.qlist(self.player:getHandcards()) do
		if isCard("Peach", c, self.player) and peach < 2 then
			peach = peach + 1
		else
			cards:append(c)
		end
	end
	local min_card = self:getMinCard(self.player, cards)
	local max_card = self:getMaxCard(self.player, cards)
	
	if min_card then
		local min_point = min_card:getNumber()
		if min_point < 7 then
			for _,p in ipairs(self.friends_noself) do
				if p:hasSkill("kongcheng") and p:getHandcardNum() == 1 then continue end
				if not self:canDraw(p) or not self.player:canPindian(p) then continue end
				use.card = sgs.Card_Parse("@SongshuCard=.")
				self.songshu_card = min_card
				if use.to then use.to:append(p) return end
			end
		end
	end
	
	if max_card then
		local max_point = max_card:getNumber()
		if max_point >= 7 then
			for _,p in ipairs(self.enemies) do
				if p:hasSkill("kongcheng") and p:getHandcardNum() == 1 then continue end
				if self:doNotDiscard(p, "h") or not self.player:canPindian(p) then continue end
				use.card = sgs.Card_Parse("@SongshuCard=.")
				self.songshu_card = max_card
				if use.to then use.to:append(p) return end
			end
			
			for _,p in ipairs(self.friends_noself) do
				if not (p:hasSkill("kongcheng") and p:getHandcardNum() == 1) then continue end
				if not self.player:canPindian(p) then continue end
				use.card = sgs.Card_Parse("@SongshuCard=.")
				self.songshu_card = max_card
				if use.to then use.to:append(p) return end
			end
		end
	end
end

sgs.ai_use_priority.SongshuCard = 0

function sgs.ai_skill_pindian.songshu(minusecard, self, requestor)
	if requestor:getHandcardNum() == 1 then
		local cards = sgs.QList2Table(self.player:getHandcards())
		self:sortByKeepValue(cards)
		return cards[1]
	end
	return self:isFriend(requestor) and self:getMaxCard() or ( self:getMinCard():getNumber() > 6 and  minusecard or self:getMinCard() )
end

--思辩
sgs.ai_skill_invoke.sibian = true

sgs.ai_skill_playerchosen.sibian = function(self, targets)
	local friends = {}
	for _,p in sgs.qlist(targets) do
		if self:isFriend(p) and self:canDraw(p) then
			table.insert(players, p)
		end
	end
	if #friends > 0 then
		self:sort(friends, "defense")
		return friends[1]
	end
	return nil
end

--表召
sgs.ai_skill_cardask["biaozhao-put"] = function(self, data)
	if self.player:getArmor() and self:needToThrowArmor() then
		return "$" .. self.player:getArmor():getEffectiveId()
	end
	local cards = {}
	for _,c in sgs.qlist(self.player:getCards("he")) do
		if c:isKindOf("Peach") or c:isKindOf("ExNihilo") or (c:isKindOf("Jink") and (self:isWeak() or self:getCardsNum("Jink") == 1)) or
		(self:isWeak() and c:isKindOf("Analeptic")) or (self.player:getArmor() and c:getEffectiveId() == self.player:getArmor():getEffectiveId() and not self:needToThrowArmor()) or
			(c:isKindOf("WoodenOx") and not self.player:getPile("wooden_ox"):isEmpty())	then continue end
		table.insert(cards, c)
	end
	if #cards > 0 then
		self:sortByKeepValue(cards)
		return "$" .. cards[1]:getEffectiveId()
	end
	return "."
end

sgs.ai_skill_playerchosen.biaozhao = function(self, targets)
	local num = self.player:getHandcardNum()
	for _, p in sgs.qlist(self.room:getOtherPlayers(self.player)) do
		num = math.max(num, p:getHandcardNum())
	end
	num = math.max(num, 5)
	
	local weak = {}
	for _,p in ipairs(self.friends) do
		if hasManjuanEffect(p) and not self:needKongcheng(p, true) and p:getHp() <= 1 and self:isWeak(p) then
			table.insert(weak, p)
		end
	end
	if #weak > 0 then
		self:sort(weak)
		return weak[1]
	end
	
	function biaozhaosort(a, b)
		local c1 = a:getLostHp() + math.max(num - a:getHandcardNum(), 0) / 2
		local c2 = b:getLostHp() + math.max(num - b:getHandcardNum(), 0) / 2
		if c1 == c2 then
			return math.max(num - a:getHandcardNum(), 0) > math.max(num - b:getHandcardNum(), 0)
		end
		return c1 > c2
	end
	
	local friends = {}
	for _,p in ipairs(self.friends) do
		if self:canDraw(p) then
			table.insert(friends, p)
		end
	end
	if #friends > 0 then
		table.sort(friends, biaozhaosort)
		return friends[1]
	end
	table.sort(self.friends, biaozhaosort)
	return self.friends[1]
end

--业仇
sgs.ai_skill_playerchosen.yechou = function(self, targets)
	local targets = sgs.QList2Table(targets)
	self:sort(targets, "hp")
	for _,p in ipairs(targets) do
		if self:isEnemy(p) and not hasBuquEffect(p) then
			return p
		end
	end
	for _,p in ipairs(targets) do
		if self:isEnemy(p) then
			return p
		end
	end
	return nil
end

--观微
sgs.ai_skill_cardask["guanwei-invoke"] = function(self, data, pattern, target, target2)
	local player = data:toPlayer()
	if not player or not self:isFriend(player) then return "." end
	if self:needToThrowArmor() and self.player:canDiscard(self.player, self.player:getArmor():getEffectiveId()) then
		return "$" .. self.player:getArmor():getEffectiveId()
	end
	if self.player:getHandcardNum() < 2 and not self.player:hasSkill("kongcheng") then return "." end
	local cards = sgs.QList2Table(self.player:getCards("he"))
	self:sortByKeepValue(cards)
	for _,c in ipairs(cards) do
		if not c:isKindOf("Peach") then
			return "$" .. c:getEffectiveId()
		end
	end
	return "."
end

--浮海

--[[sgs.ai_cardshow.fuhai = function(self, requestor)
	local id = self.player:getTag("FuhaiID"):toInt() - 1
	if id < 0 then return self.player:getRandomHandCard() end
	if self.player:objectName() == requestor:objectName() then
		local now = self.player:getTag("FuhaiNow"):toPlayer()
		if not now then return self.player:getRandomHandCard() end
		local next_p = now:getNextAlive()
		local last_p = now:getNextAlive(self.room:alivePlayerCount() - 1)
		
	
	else
		if self:isFriend(requestor) then
		
		
		else
		
		end
	end
end]]

--手杀浮海
local mobilefuhai_skill = {}
mobilefuhai_skill.name = "mobilefuhai"
table.insert(sgs.ai_skills, mobilefuhai_skill)
mobilefuhai_skill.getTurnUseCard = function(self, inclusive)
	if not self.player:hasUsed("MobileFuhaiCard") then
		return sgs.Card_Parse("@MobileFuhaiCard=.")
	end
end

sgs.ai_skill_use_func.MobileFuhaiCard = function(card, use, self)
	use.card = card
end

sgs.ai_use_priority.MobileFuhaiCard = 7
sgs.ai_use_value.MobileFuhaiCard = 7

sgs.ai_skill_choice.mobilefuhai = function(self, choices, data)
	choices = choices:split("+")
	return choices[math.random(1, #choices)]
end

--连诛
local lianzhu_skill = {}
lianzhu_skill.name = "lianzhu"
table.insert(sgs.ai_skills, lianzhu_skill)
lianzhu_skill.getTurnUseCard = function(self, inclusive)
	if not self.player:hasUsed("LianzhuCard") and not self.player:isNude() then
		return sgs.Card_Parse("@LianzhuCard=.")
	end
end

sgs.ai_skill_use_func.LianzhuCard = function(card, use, self)
	self:sort(self.friends_noself)
	self:sort(self.enemies, "handcard")
	if self:needToThrowArmor() then
		if not self.player:getArmor():isBlack() or not self.player:hasSkill("xiahui") then
			for _, p in ipairs(self.friends_noself) do
				if self:needKongcheng(p, true) or hasManjuanEffect(p) then continue end
				use.card = sgs.Card_Parse("@LianzhuCard=" .. self.player:getArmor():getEffectiveId())
				if use.to then use.to:append(p) return end
			end
			for _, p in ipairs(self.friends_noself) do
				if self:needKongcheng(p, true) then continue end
				use.card = sgs.Card_Parse("@LianzhuCard=" .. self.player:getArmor():getEffectiveId())
				if use.to then use.to:append(p) return end
			end
			for _,p in ipairs(self.enemies) do
				if self:needKongcheng(p, true) or hasManjuanEffect(p) then
					use.card = sgs.Card_Parse("@LianzhuCard=" .. self.player:getArmor():getEffectiveId())
					if use.to then use.to:append(p) return end
				end
			end
		else
			for _,p in ipairs(self.enemies) do
				if self:needKongcheng(p, true) or hasManjuanEffect(p) then
					use.card = sgs.Card_Parse("@LianzhuCard=" .. self.player:getArmor():getEffectiveId())
					if use.to then use.to:append(p) return end
				end
			end
			for _, p in ipairs(self.friends_noself) do
				if self:needKongcheng(p, true) or hasManjuanEffect(p, true) then continue end
				use.card = sgs.Card_Parse("@LianzhuCard=" .. self.player:getArmor():getEffectiveId())
				if use.to then use.to:append(p) return end
			end
		end
	end
	local black, notblack = {}, {}
	local cards = sgs.QList2Table(self.player:getCards("he"))
	self:sortByUseValue(cards, true)
	for _,c in ipairs(cards) do
		if c:isBlack() then
			if not c:isKindOf("Analeptic") and not (c:isKindOf("TrickCard") and not c:isKindOf("Lightning")) then
				table.insert(black, c)
			end
		else
			table.insert(notblack, c)
		end
	end
	if self.player:hasSkill("xiahui") then
		if #black > 0 then
			for _,p in ipairs(self.enemies) do
				if self:needKongcheng(p, true) and not hasManjuanEffect(p, true) then
					use.card = sgs.Card_Parse("@LianzhuCard=" .. black[1]:getEffectiveId())
					if use.to then use.to:append(p) return end
				end
			end
			for _,p in ipairs(self.enemies) do
				if not hasManjuanEffect(p, true) then
					use.card = sgs.Card_Parse("@LianzhuCard=" .. black[1]:getEffectiveId())
					if use.to then use.to:append(p) return end
				end
			end
		end
		if #notblack > 0 and self:getOverflow() > 0 then
			for _, p in ipairs(self.friends_noself) do
				if self:needKongcheng(p, true) or hasManjuanEffect(p) then continue end
				use.card = sgs.Card_Parse("@LianzhuCard=" .. notblack[1]:getEffectiveId())
				if use.to then use.to:append(p) return end
			end
			for _, p in ipairs(self.friends_noself) do
				if self:needKongcheng(p, true) then continue end
				use.card = sgs.Card_Parse("@LianzhuCard=" .. notblack[1]:getEffectiveId())
				if use.to then use.to:append(p) return end
			end
		end
	end
	if #black > 0 then
		for _, p in ipairs(self.friends_noself) do
			if self:needKongcheng(p, true) or hasManjuanEffect(p) then continue end
			use.card = sgs.Card_Parse("@LianzhuCard=" .. black[1]:getEffectiveId())
			if use.to then use.to:append(p) return end
		end
		for _, p in ipairs(self.friends_noself) do
			if self:needKongcheng(p, true) then continue end
			use.card = sgs.Card_Parse("@LianzhuCard=" .. black[1]:getEffectiveId())
			if use.to then use.to:append(p) return end
		end
		for _,p in ipairs(self.enemies) do
			if self:needKongcheng(p, true) and not hasManjuanEffect(p, true) then
				use.card = sgs.Card_Parse("@LianzhuCard=" .. black[1]:getEffectiveId())
				if use.to then use.to:append(p) return end
			end
		end
		for _,p in ipairs(self.enemies) do
			if self:needKongcheng(p, true) or hasManjuanEffect(p, true) then
				use.card = sgs.Card_Parse("@LianzhuCard=" .. black[1]:getEffectiveId())
				if use.to then use.to:append(p) return end
			end
		end
	end
	if self:getOverflow() > 0 then
		sgs.ai_use_priority.LianzhuCard = 0
		for _, p in ipairs(self.friends_noself) do
			if self:needKongcheng(p, true) or hasManjuanEffect(p) then continue end
			use.card = sgs.Card_Parse("@LianzhuCard=" .. cards[1]:getEffectiveId())
			if use.to then use.to:append(p) return end
		end
		for _, p in ipairs(self.friends_noself) do
			if self:needKongcheng(p, true) then continue end
			use.card = sgs.Card_Parse("@LianzhuCard=" .. cards[1]:getEffectiveId())
			if use.to then use.to:append(p) return end
		end
	end
end

sgs.ai_use_priority.LianzhuCard = 7
sgs.ai_use_value.LianzhuCard = 7

sgs.ai_card_intention.LianzhuCard = function(self, card, from, tos)
	if from:hasSkill("xiahui") then
		if card:isBlack() then
			for _, to in ipairs(tos) do
				if hasManjuanEffect(to, true) then continue end
				sgs.updateIntention(from, to, 80)
			end
		else
			for _, to in ipairs(tos) do
				if self:needKongcheng(to, true) then
					sgs.updateIntention(from, to, 80)
				else
					sgs.updateIntention(from, to, -80)
				end
			end
		end
	else
		for _, to in ipairs(tos) do
			if self:needKongcheng(to, true) then
				sgs.updateIntention(from, to, 80)
			else
				sgs.updateIntention(from, to, -80)
			end
		end
	end
end

sgs.ai_skill_discard.lianzhu = function(self, discard_num, min_num, optional, include_equip)
	local from = self.player:getTag("LianzhuFrom"):toPlayer()
	if not from or from:isDead() or self:isFriend(from) then return {} end
	local num = 0
	for _, c in sgs.qlist(self.player:getCards("he")) do
		if self.player:canDiscard(self.player, c:getEffectiveId()) then
			num = num + 1
		end
	end
	if num < 2 then return {} end
	return self:askForDiscard("dummyreason", 2, 2, false, true)
end

--纵傀
sgs.ai_skill_playerchosen.zongkui = function(self, targets)
	if self.room:getLord() and self.player:getRole() == "rebel" and targets:contains(self.room:getLord()) then
		return self.room:getLord()
	end
	targets = sgs.QList2Table(targets)
	self:sort(targets, "defense")
	return targets[1]
end

--蚕食
sgs.ai_skill_invoke.spcanshi = function(self, data)
	local use = self.player:getTag("SPCanshi"):toCardUse()
	if not use then return false end
	if use.from and self:isFriend(use.from) then return false end
	if use.card:isKindOf("ExNihilo") or use.card:isKindOf("Peach") or use.card:isKindOf("Analeptic") or use.card:isKindOf("EquipCard") or use.card:isKindOf("Nullification") or
		(use.card:isKindOf("Slash") and (self:getCardsNum("Jink") > 0) or not self:slashIsEffective(use.card, self.player, use.from)) or
		(use.card:isKindOf("FireAttack") and use.from:getHandcardNum() < 4) or (use.card:isKindOf("TrickCard") and not self:hasTrickEffective(use.card, self.player, use.from)) then
		return false
	end
	return true
end

sgs.ai_skill_use["@@spcanshi"] = function(self, prompt, method)
	local use = self.player:getTag("SPCanshiForAI"):toCardUse()
	if not use then return "." end
	
	local tos = {}
	if use.card:targetFixed() then
		if use.card:isKindOf("Analeptic") then return "." end
		if use.card:isKindOf("Peach") then
			for _, p in ipairs(self.friends_noself) do
				if p:getLostHp() > 0 and p:getMark("&kui") > 0 then
					table.insert(tos, p:objectName())
				end
			end
			if #tos > 0 then
				return "@SpCanshiCard=.->" .. table.concat(tos, "+")
			end
		elseif use.card:isKindOf("ExNihilo") then
			for _, p in ipairs(self.friends_noself) do
				if self:canDraw(p) and p:getMark("&kui") > 0 then
					table.insert(tos, p:objectName())
				end
			end
			if #tos > 0 then
				return "@SpCanshiCard=.->" .. table.concat(tos, "+")
			end
		end
		return "."
	end
	
	self.room:setCardFlag(use.card, "spcanshi_distance")
	local dummy_use = { isDummy = true, to = sgs.SPlayerList(), current_targets = {} }
	for _,p in sgs.qlist(self.room:getAlivePlayers()) do
		if p:getMark("&kui") <= 0 or use.to:contains(p) then
			table.insert(dummy_use.current_targets, p:objectName())
		end
	end
	self:useCardByClassName(use.card, dummy_use)
	self.room:setCardFlag(use.card, "-spcanshi_distance")
	if dummy_use.card and dummy_use.to:length() > 0 then
		for _,p in sgs.qlist(dummy_use.to) do
			table.insert(tos, p:objectName())
		end
		return "@SpCanshiCard=.->" .. table.concat(tos, "+")
	end
	return "."
end