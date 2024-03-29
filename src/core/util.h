#ifndef _UTIL_H
#define _UTIL_H

struct lua_State;
class QVariant;

template<typename T>
void qShuffle(QList<T> &list)
{
    int i, n = list.length();
    for (i = 0; i < n; i++) {
        int r = qrand() % (n - i) + i;
        list.swap(i, r);
    }
}

// lua interpreter related
lua_State *CreateLuaState();
bool DoLuaScript(lua_State *L, const char *script);

QVariant GetValueFromLuaState(lua_State *L, const char *table_name, const char *key);

QStringList ListI2S(const QList<int> &intlist);
QList<int> ListS2I(const QStringList &stringlist);
QVariantList ListI2V(const QList<int> &intlist);
QList<int> ListV2I(const QVariantList &variantlist);

bool isNormalGameMode(const QString &mode);

static const int S_EQUIP_AREA_LENGTH = 5;
static const int S_CARD_TYPE_LENGTH = 4;

#endif

