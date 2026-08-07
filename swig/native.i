%{
 
#include "settings.h"
#include <QStandardPaths>

#include "addon-manager.h"
#include "vfs.h"

%}
 
%native(GetFileNames) int GetFileNames(lua_State *lua);
%native(GetAppDataPath) int GetAppDataPath(lua_State *lua);
%native(Print) int Print(lua_State *lua);
%native(AddTranslationEntry) int AddTranslationEntry(lua_State *lua);
%native(GetConfig) int GetConfig(lua_State *lua);
%native(SetConfig) int SetConfig(lua_State *lua);
%native(GetCurrentAIDelay) int GetCurrentAIDelay(lua_State *lua);
%native(GetProperty) int GetProperty(lua_State *lua);
%native(Alert) int Alert(lua_State *lua);
%native(GetAddonRoots) int GetAddonRoots(lua_State *lua);
%native(GetAddonCount) int GetAddonCount(lua_State *lua);
%native(GetAddonInfo) int GetAddonInfo(lua_State *lua);

%{

static int GetFileNames(lua_State *lua)
{
	const char *dirname = luaL_checkstring(lua, 1);
	// 经 VFS 枚举:addon 资源根与内置目录合并
	const QStringList filenames = VFS::instance()->fileNames(QString::fromUtf8(dirname));

	lua_createtable(lua, filenames.length(), 0);

	for (int i = 0; i < filenames.length(); i++) {
		lua_pushstring(lua, filenames.at(i).toLatin1());
		lua_rawseti(lua, -2, i + 1);
	}

	return 1;
}

static int GetAppDataPath(lua_State *lua)
{
	// 移动端返回可写数据目录(AppDataLocation);桌面端无需求返回 nil。
	// 用于 iOS 额外加载用户可访问的扩展目录(AppDataLocation/extensions)。
	QString path;
#if defined(ANDROID) || defined(QSAN_IOS)
	path = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
#endif
	if (path.isEmpty())
		lua_pushnil(lua);
	else
		lua_pushstring(lua, path.toUtf8().constData());
	return 1;
}

static int Print(lua_State *lua)
{
	const char *msg = luaL_checkstring(lua, 1);
	qDebug("%s", msg);

	return 0;
}

static int AddTranslationEntry(lua_State *lua)
{
	const char *key = luaL_checkstring(lua, 1);
	const char *value = luaL_checkstring(lua, 2);

	Sanguosha->addTranslationEntry(key, value);

	return 0;
}

static int GetConfig(lua_State *lua)
{
	const char *key = luaL_checkstring(lua, 1);
	int type = lua_type(lua, 2);
	switch (type) {
	case LUA_TNUMBER: {
		int n = (int)luaL_checkinteger(lua, 2);
		lua_pushinteger(lua, Config.value(key, n).toInt());
		break;
	}
	case LUA_TBOOLEAN: {
		bool b = lua_toboolean(lua, 2);
		lua_pushboolean(lua, Config.value(key, b).toBool());
		break;
	}
	case LUA_TSTRING: {
		const char *str = luaL_checkstring(lua, 2);
		QString qstr = Config.value(key, str).toString();
		lua_pushstring(lua, qstr.toUtf8().constData());
		break;
	}
	default:
		luaL_error(lua, "The second argument of %s should be a number, boolean or a string", __FUNCTION__);
	}

	return 1;
}

static int SetConfig(lua_State *lua)
{
	const char *key = luaL_checkstring(lua, 1);
	int type = lua_type(lua, 2);

	switch (type) {
	case LUA_TNUMBER: {
		int n = (int)luaL_checkinteger(lua, 2);
		Config.setValue(key, n);

		break;
	}
	case LUA_TBOOLEAN: {
		bool b = lua_toboolean(lua, 2);
		Config.setValue(key, b);

		break;
	}
	case LUA_TSTRING: {
		const char *str = luaL_checkstring(lua, 2);
		Config.setValue(key, str);

		break;
	}
	default:
		luaL_error(lua, "The second argument of %s should be a number, boolean or a string", __FUNCTION__);
	}

	return 0;
}

static int GetCurrentAIDelay(lua_State *lua)
{
	lua_pushinteger(lua, Config.AIDelay);
	return 1;
}

static int GetProperty(lua_State *lua)
{
	void *udata;
	int result = SWIG_ConvertPtr(lua, 1, &udata, SWIGTYPE_p_QObject, 0);
	luaL_argcheck(lua, SWIG_IsOK(result), 1, "QObject *");

	QObject *obj = static_cast<QObject *>(udata);
	const char *property_name = luaL_checkstring(lua, 2);
	QVariant value = obj->property(property_name);

	// userType() 在 Qt5/Qt6 都返回 QMetaType id;Qt6 里 type() 被弃用,统一改 userType()。
	switch (value.userType()) {
	case QMetaType::Int: {
		lua_pushinteger(lua, value.toInt());
		break;
	}
	case QMetaType::Bool: {
		lua_pushboolean(lua, value.toBool());
		break;
	}
	case QMetaType::QString: {
		lua_pushstring(lua, value.toString().toUtf8().constData());
		break;
	}
	default: {
		lua_pushnil(lua);
		break;
	}
	}

	return 1;
}

static int Alert(lua_State *lua)
{
	const char *msg = luaL_checkstring(lua, 1);

	qWarning("Lua warning: %s", msg);

	return 0;
}

// addon 加载:返回各 addon 解压根的绝对路径,**高优先级在前**。
// lua 侧按此顺序前置注入 package.path,保证 addon 覆盖内置的解析顺序
// 与 VFS::resolve 的查找顺序一致(名字靠后的 addon 最优先)。
static int GetAddonRoots(lua_State *lua)
{
	const QList<AddonInfo> addons = AddonManager::instance()->addons();
	QStringList roots;
	for (int i = addons.size() - 1; i >= 0; --i) {
		if (addons.at(i).valid)
			roots << addons.at(i).root;
	}

	lua_createtable(lua, roots.length(), 0);
	for (int i = 0; i < roots.length(); i++) {
		lua_pushstring(lua, roots.at(i).toUtf8().constData());
		lua_rawseti(lua, -2, i + 1);
	}

	return 1;
}

// addon 管理 UI:返回 addon 数量
static int GetAddonCount(lua_State *lua)
{
	lua_pushinteger(lua, AddonManager::instance()->addons().size());
	return 1;
}

// addon 管理 UI:GetAddonInfo(idx) 返回 {id=, name=, version=, author=, description=, valid=}
static int GetAddonInfo(lua_State *lua)
{
	const int idx = (int)luaL_checkinteger(lua, 1);
	const QList<AddonInfo> addons = AddonManager::instance()->addons();
	if (idx < 1 || idx > addons.size()) {
		lua_pushnil(lua);
		return 1;
	}
	const AddonInfo &info = addons.at(idx - 1);

	lua_newtable(lua);
	lua_pushstring(lua, info.id.toUtf8().constData());
	lua_setfield(lua, -2, "id");
	lua_pushstring(lua, info.name.toUtf8().constData());
	lua_setfield(lua, -2, "name");
	lua_pushstring(lua, info.version.toUtf8().constData());
	lua_setfield(lua, -2, "version");
	lua_pushstring(lua, info.author.toUtf8().constData());
	lua_setfield(lua, -2, "author");
	lua_pushstring(lua, info.description.toUtf8().constData());
	lua_setfield(lua, -2, "description");
	lua_pushboolean(lua, info.valid);
	lua_setfield(lua, -2, "valid");
	return 1;
}

%}