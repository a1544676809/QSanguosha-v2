-- 临时调试埋点。配合 src/util/dbg.h 的 QSG_DBG 一起用,所有埋点写到部署目录
-- record/debug-<game-id>.log。配合 scripts/build.ps1 -Tail 实时跟日志。
-- 详见 .claude/skills/qsanguosha-debug-log。
--
-- 用法:
--   sgs.dbg("reveal", "%s round start, hidden=%s", who, generals)
--   sgs.dbg("reveal", "no-fmt message also works")
--
-- 这是**临时**工具,埋点用完应当 git checkout 还原。

local _file = nil
local _path = nil

local function _now()
	-- os.date 没有毫秒;够用了。
	return os.date("%H:%M:%S")
end

local function _open()
	if _file then return _file end
	local stamp = os.date("%Y%m%d-%H%M%S")
	_path = "record/debug-"..stamp..".log"
	-- 部署目录 cwd 下;不存在 record 目录就算了,C++ 端会建,先靠它。
	local f = io.open(_path, "a")
	if not f then return nil end
	_file = f
	return f
end

function sgs.dbg(category, fmt, ...)
	local msg
	if select("#", ...) > 0 then
		local ok, formatted = pcall(string.format, fmt, ...)
		msg = ok and formatted or tostring(fmt)
	else
		msg = tostring(fmt or "")
	end
	local line = string.format("[%s][%s] %s\n", _now(), tostring(category or "?"), msg)
	local f = _open()
	if f then
		f:write(line)
		f:flush()
	end
end
