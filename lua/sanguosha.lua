-- This is the start script of QSanguosha

package.path = package.path .. ";./lua/lib/?.lua"

-- Lua 5.4 兼容 shim:5.2 的 math.random 对浮点参数会隐式 floor,5.3+ 要求整数。
-- modded AI 代码里大量 `math.random(0.3, 0.5)` 这种写法(其实从来就是 bug,5.2
-- 等于 random(0,0)=0),为了不改 7000+ 行 AI,恢复 5.2 隐式 floor 行为。
do
	local _random = math.random
	function math.random(a, b)
		if b then
			return _random(math.floor(a), math.floor(b))
		elseif a then
			return _random(math.floor(a))
		else
			return _random()
		end
	end
end

dofile "lua/utilities.lua"
dofile "lua/sgs_ex.lua"
dofile "lua/lib/dbg.lua"  -- sgs.dbg 调试埋点;详见 .claude/skills/qsanguosha-debug-log

local package_names = {}
-- addon(资源包)扩展:把各 addon 解压根优先注入 package.path(高优先在前),
-- 与 VFS::resolve 的查找顺序一致(名字靠后的 addon 优先,内置兜底)。
-- GetFileNames("extensions") 经 VFS 枚举,已包含 addon 的扩展文件。
for _, root in ipairs(sgs.GetAddonRoots()) do
	package.path = root .. "/?.lua;" .. package.path
end

local function register_lua_package(loaded)
	if sgs.GetConfig("DisableLua", false) then return end
	if type(loaded) == "table" then -- need to consider the compatibility of 'module'
		if loaded.hidden==true then return end
		if #loaded > 0 then
			for _, extension in ipairs(loaded) do
				if extension:inherits("Package") then
					table.insert(package_names, extension:objectName())
					sgs.Sanguosha:addPackage(extension)
				end
			end
		else
			table.insert(package_names, loaded.extension:objectName())
			sgs.Sanguosha:addPackage(loaded.extension)
		end
	elseif type(loaded) == "userdata" and loaded:inherits("Package") then
		table.insert(package_names, loaded:objectName())
		sgs.Sanguosha:addPackage(loaded)
	end
end

-- 记录内置扩展文件名,可写目录里同名文件跳过,避免重复定义
local loaded_scripts = {}

for _, script in ipairs(sgs.GetFileNames("extensions")) do
	if script:match(".+%.lua$") then
		loaded_scripts[script] = true
		register_lua_package(require("extensions."..script:sub(script:find("%w+"))))
	end
end

-- 移动端额外加载用户可访问目录(AppDataLocation/extensions)下的自定义扩展:
-- iOS 打包后 .app 只读,用户把武将 lua 放进该可写目录即可生效,无需重新打包。
local appdata = sgs.GetAppDataPath()
if appdata and appdata ~= "" then
	local ext_dir = appdata .. "/extensions"
	for _, script in ipairs(sgs.GetFileNames(ext_dir)) do
		if script:match(".+%.lua$") and not loaded_scripts[script] then
			local ok, loaded = pcall(dofile, ext_dir .. "/" .. script)
			if ok then register_lua_package(loaded) end
		end
	end
end

sgs.SetConfig("LuaPackages", table.concat(package_names, "+"))

local skillList = sgs.SkillList()
local function bossModeExpMult(level)
	return math.floor(math.log(level) / math.log(2)) + 1
end
BossModeExperience = sgs.CreateTriggerSkill {
	name = "#bossModeExperience",
	events = {sgs.PreCardUsed, sgs.CardResponded, sgs.CardsMoveOneTime, sgs.HpChanged, sgs.GameOverJudge},
	global = true,
	--priority = 15,
	can_trigger = function(self, target)
		return target and target:getRoom():getMode() == "04_boss"
		and sgs.GetConfig("BossModeExp", false)
	end,
	on_trigger = function(self, triggerEvent, player, data, room)
		if triggerEvent == sgs.PreCardUsed or triggerEvent == sgs.CardResponded then
			if player:isLord() then return false end
			local card
			if triggerEvent == sgs.PreCardUsed then
				card = data:toCardUse().card
			else
				card = data:toCardResponse().m_card
			end
			local x = bossModeExpMult(room:getTag("BossModeLevel"):toInt() + 1)
			if card:getTypeId() == sgs.Card_TypeBasic then
				room:addPlayerMark(player, "@bossExp", x)
			elseif card:getTypeId() == sgs.Card_TypeTrick then
				room:addPlayerMark(player, "@bossExp", 3 * x)
			elseif card:getTypeId() == sgs.Card_TypeEquip then
				room:addPlayerMark(player, "@bossExp", 2 * x)
			end
		elseif triggerEvent == sgs.CardsMoveOneTime then
			if player:isLord() then return false end
			local move = data:toMoveOneTime()
			if (move.to_place ~= sgs.Player_PlaceHand and move.to_place ~= sgs.Player_PlaceEquip)
			or move.from == move.to or player:objectName() ~= move.to:objectName()
			or room:getTag("FirstRound"):toBool() then return false end
			local x = bossModeExpMult(room:getTag("BossModeLevel"):toInt() + 1)
			room:addPlayerMark(player, "@bossExp", move.card_ids:length() * x)
		elseif triggerEvent == sgs.HpChanged then
			if player:isLord() then return false end
			local x = bossModeExpMult(room:getTag("BossModeLevel"):toInt() + 1)
			local damage = data:toDamage()
			if damage.to then
				room:addPlayerMark(damage.to, "@bossExp", damage.damage * 2 * x)
				if damage.from and not damage.from:isLord() then
					room:addPlayerMark(damage.from, "@bossExp", damage.damage * 5 * x)
				end
			else
				local lose = data:toHpLost()
				if lose.to then
					room:addPlayerMark(lose.to, "@bossExp", lose.lose * x)
				end
			end
		elseif triggerEvent == sgs.GameOverJudge then
			local death = data:toDeath()
			if death.who:isLord() then
				local x = bossModeExpMult(room:getTag("BossModeLevel"):toInt() + 1)
				for _, p in sgs.qlist(room:getOtherPlayers(death.who)) do
					room:addPlayerMark(p, "@bossExp", 10 * x)
				end
				local damage = death.damage
				if damage and damage.from and damage.from:isAlive() then
					room:addPlayerMark(damage.from, "@bossExp", 5 * x)
				end
			else
				room:removePlayerMark(death.who, "@bossExp", 100)
			end
		end
		return false
	end
}
skillList:append(BossModeExperience)
BossModeMaxCards = sgs.CreateMaxCardsSkill {
	name = "#bossMaxCards",
	fixed_func = function(self, target)
		if target:isLord() and target:getMark("BossMode_Boss") == 1
		and target:getGeneralName():startsWith("sujiang")
		then return 20 end
		return -1
	end
}
skillList:append(BossModeMaxCards)
sgs.Sanguosha:addSkills(skillList)

function load_translation(file)
	local t = dofile(file)
	if type(t) ~= "table" then
		error(("file %s is should return a table!"):format(file))
	end
	sgs.LoadTranslationTable(t)
end
local lang = sgs.GetConfig("Language", "zh_CN")
-- 语言数据(武将/卡牌/技能名等)始终用 zh_CN:即使 UI 切到 en(.qm 控制控件文字),
-- 也没有 lang/en 数据目录,空表会导致武将池被过滤为空(选将崩溃)。UI 语言与
-- 数据语言解耦:数据固定中文,界面文字由 Qt 翻译决定。
for _, dir in ipairs({"", "Audio", "Package"}) do
	local lang_dir = "lang/zh_CN/" .. dir
	for _, file in ipairs(sgs.GetFileNames(lang_dir)) do
		load_translation(("%s/%s"):format(lang_dir, file))
	end
end