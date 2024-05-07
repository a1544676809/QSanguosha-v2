%{

#include "ai.h"

%}

class AI: public QObject {
public:
    AI(ServerPlayer *player);

    enum Relation { Friend, Enemy, Neutrality };
    Relation relationTo(const ServerPlayer *other) const;
    bool isFriend(const ServerPlayer *other) const;
    bool isEnemy(const ServerPlayer *other) const;

    QList<ServerPlayer *> getEnemies() const;
    QList<ServerPlayer *> getFriends() const;

    virtual void activate(CardUseStruct &card_use) = 0;
    virtual Card::Suit askForSuit(const QString&) = 0;
    virtual QString askForKingdom() = 0;
    virtual bool askForSkillInvoke(const char *skill_name, const QVariant &data) = 0;
    virtual QString askForChoice(const char *skill_name, const char *choices, const QVariant &data) = 0;
    virtual QList<int> askForDiscard(const char *reason, int discard_num, int min_num, bool optional, bool include_equip, const char *pattern = ".") = 0;
    virtual const Card *askForNullification(const Card *trick, ServerPlayer *from, ServerPlayer *to, bool positive) = 0;
    virtual int askForCardChosen(ServerPlayer *who, const char *flags, const char *reason, Card::HandlingMethod method) = 0;
    virtual const Card *askForCard(const char *pattern, const char *prompt, const QVariant &data, const Card::HandlingMethod method) = 0;
    virtual QString askForUseCard(const char *pattern, const char *prompt, const Card::HandlingMethod method) = 0;
    virtual int askForAG(const QList<int> &card_ids, bool refusable, const char *reason) = 0;
    virtual const Card *askForCardShow(ServerPlayer *requestor, const char *reason) = 0;
    virtual const Card *askForPindian(ServerPlayer *requestor, const char *reason) = 0;
    virtual ServerPlayer *askForPlayerChosen(const QList<ServerPlayer *> &targets, const char *reason) = 0;
    virtual QList<ServerPlayer *> askForPlayersChosen(const QList<ServerPlayer *> &targets, const char *reason, int max_num, int min_num) = 0;
    virtual const Card *askForSinglePeach(ServerPlayer *dying) = 0;
};

class TrustAI: public AI {
public:
    TrustAI(ServerPlayer *player);

    virtual void activate(CardUseStruct &card_use);
    virtual Card::Suit askForSuit(const QString&);
    virtual QString askForKingdom();
    virtual bool askForSkillInvoke(const char *skill_name, const QVariant &data);
    virtual QString askForChoice(const char *skill_name, const char *choices, const QVariant &data);
    virtual QList<int> askForDiscard(const char *reason, int discard_num, int min_num, bool optional, bool include_equip, const char *pattern = ".");
    virtual const Card *askForNullification(const Card *trick, ServerPlayer *from, ServerPlayer *to, bool positive);
    virtual int askForCardChosen(ServerPlayer *who, const char *flags, const char *reason, Card::HandlingMethod method);
    virtual const Card *askForCard(const char *pattern, const char *prompt, const QVariant &data, const Card::HandlingMethod method);
    virtual QString askForUseCard(const char *pattern, const char *prompt, const Card::HandlingMethod method);
    virtual int askForAG(const QList<int> &card_ids, bool refusable, const char *reason);
    virtual const Card *askForCardShow(ServerPlayer *requestor, const char *reason);
    virtual const Card *askForPindian(ServerPlayer *requestor, const char *reason);
    virtual ServerPlayer *askForPlayerChosen(const QList<ServerPlayer *> &targets, const char *reason);
    virtual QList<ServerPlayer *> askForPlayersChosen(const QList<ServerPlayer *> &targets, const char *reason, int max_num, int min_num);
    virtual const Card *askForSinglePeach(ServerPlayer *dying);

    virtual bool useCard(const Card *card);
};

class LuaAI: public TrustAI {
public:
    LuaAI(ServerPlayer *player);

    virtual const Card *askForCardShow(ServerPlayer *requestor, const char *reason);
    virtual bool askForSkillInvoke(const char *skill_name, const QVariant &data);
    virtual void activate(CardUseStruct &card_use);
    virtual QList<int> askForDiscard(const char *reason, int discard_num, int min_num, bool optional, bool include_equip, const char *pattern = ".");
    virtual QString askForChoice(const char *skill_name, const char *choices, const QVariant &data);
    virtual int askForCardChosen(ServerPlayer *who, const char *flags, const char *reason, Card::HandlingMethod method);
    virtual ServerPlayer *askForPlayerChosen(const QList<ServerPlayer *> &targets, const char *reason);
    virtual QList<ServerPlayer *> askForPlayersChosen(const QList<ServerPlayer *> &targets, const char *reason, int max_num, int min_num);
    virtual const Card *askForCard(const char *pattern, const char *prompt, const QVariant &data, const Card::HandlingMethod method);
    virtual int askForAG(const QList<int> &card_ids, bool refusable, const char *reason);
    virtual const Card *askForSinglePeach(ServerPlayer *dying);
    virtual const Card *askForPindian(ServerPlayer *requestor, const char *reanson);
    virtual Card::Suit askForSuit(const QString&);

    LuaFunction callback;
};

// for some AI use
/*class Shit:public BasicCard{
public:
    Shit(Card::Suit suit, int number);
    virtual QString getSubtype() const;
    virtual void onMove(const CardMoveStruct &move) const;

    static bool HasShit(const Card *card);
};*/

%{

bool LuaAI::askForSkillInvoke(const QString &skill_name, const QVariant &data)
{
    if (callback == 0)
        return TrustAI::askForSkillInvoke(skill_name, data);

    lua_State *lua = room->getLuaState();

    pushCallback(lua, __FUNCTION__);
    lua_pushstring(lua, skill_name.toLatin1());
    SWIG_NewPointerObj(lua, &data, SWIGTYPE_p_QVariant, 0);

    int error = lua_pcall(lua, 3, 1, 0);
    if (error) {
        const char *error_msg = lua_tostring(lua, -1);
        lua_pop(lua, 1);
        room->output(error_msg);
    } else {
        bool invoke = lua_toboolean(lua, -1);
        lua_pop(lua, 1);
        return invoke;
    }

    return false;
}

QString LuaAI::askForChoice(const QString &skill_name, const QString &choices, const QVariant &data)
{
    if (callback == 0)
        return TrustAI::askForChoice(skill_name, choices, data);

    lua_State *lua = room->getLuaState();
    pushCallback(lua, __FUNCTION__);
    lua_pushstring(lua, skill_name.toLatin1());
    lua_pushstring(lua, choices.toLatin1());
    SWIG_NewPointerObj(lua, &data, SWIGTYPE_p_QVariant, 0);
    int error = lua_pcall(lua, 4, 1, 0);
    const char *result = lua_tostring(lua, -1);
    lua_pop(lua, 1);
    if (error) {
        room->output(result);
        return TrustAI::askForChoice(skill_name, choices, data);
    }
    return result;
}

void LuaAI::activate(CardUseStruct &card_use)
{
    Q_ASSERT(callback);

    lua_State *lua = room->getLuaState();

    pushCallback(lua, __FUNCTION__);
    SWIG_NewPointerObj(lua, &card_use, SWIGTYPE_p_CardUseStruct, 0);

    int error = lua_pcall(lua, 2, 0, 0);
    if (error) {
        const char *error_msg = lua_tostring(lua, -1);
        lua_pop(lua, 1);
        room->output(error_msg);

        TrustAI::activate(card_use);
    }
}

AI *Room::cloneAI(ServerPlayer *player)
{
    if (lua == NULL)
        return new TrustAI(player);

    if (!Config.EnableAI)
        return new TrustAI(player);

    lua_getglobal(lua, "CloneAI");

    SWIG_NewPointerObj(lua, player, SWIGTYPE_p_ServerPlayer, 0);

    int error = lua_pcall(lua, 1, 1, 0);
    if (error) {
        const char *error_msg = lua_tostring(lua, -1);
        lua_pop(lua, 1);
        output(error_msg);
    } else {
        void *ai_ptr;
        int result = SWIG_ConvertPtr(lua, -1, &ai_ptr, SWIGTYPE_p_AI, 0);
        lua_pop(lua, 1);
        if (SWIG_IsOK(result)) {
            AI *ai = static_cast<AI *>(ai_ptr);
            return ai;
        }
    }

    return new TrustAI(player);
}

ServerPlayer *LuaAI::askForYiji(const QList<int> &cards, const QString &reason, int &card_id)
{
    if (callback == 0)
        return TrustAI::askForYiji(cards, reason, card_id);

    lua_State *lua = room->getLuaState();

    pushCallback(lua, __FUNCTION__);
    lua_createtable(lua, cards.length(), 0);
    lua_pushstring(lua, reason.toLatin1());

    for (int i = 0; i < cards.length(); i++) {
        int elem = cards.at(i);
        lua_pushnumber(lua, elem);
        lua_rawseti(lua, -3, i + 1);
    }

    int error = lua_pcall(lua, 3, 2, 0);
    if (error) {
        const char *error_msg = lua_tostring(lua, -1);
        lua_pop(lua, 1);
        room->output(error_msg);
        return NULL;
    }

    void *player_ptr;
    int result = SWIG_ConvertPtr(lua, -2, &player_ptr, SWIGTYPE_p_ServerPlayer, 0);
    int number = lua_tonumber(lua, -1);
    lua_pop(lua, 2);

    if (SWIG_IsOK(result)) {
        card_id = number;
        return static_cast<ServerPlayer *>(player_ptr);
    }

    return NULL;
}

void LuaAI::filterEvent(TriggerEvent event, ServerPlayer *player, const QVariant &data)
{
    if (callback == 0)
        return;

    lua_State *lua = room->getLuaState();

    pushCallback(lua, __FUNCTION__);
    lua_pushinteger(lua, event);
    SWIG_NewPointerObj(lua, player, SWIGTYPE_p_ServerPlayer, 0);
    SWIG_NewPointerObj(lua, &data, SWIGTYPE_p_QVariant, 0);

    int error = lua_pcall(lua, 4, 0, 0);
    if (error) {
        const char *error_msg = lua_tostring(lua, -1);
        lua_pop(lua, 1);
        room->output(error_msg);
    }
}

const Card *LuaAI::askForCard(const QString &pattern, const QString &prompt, const QVariant &data, const Card::HandlingMethod method)
{
    lua_State *lua = room->getLuaState();

    pushCallback(lua, __FUNCTION__);
    lua_pushstring(lua, pattern.toLatin1());
    lua_pushstring(lua, prompt.toLatin1());
    SWIG_NewPointerObj(lua, &data, SWIGTYPE_p_QVariant, 0);
    lua_pushinteger(lua, (int)method);

    int error = lua_pcall(lua, 5, 1, 0);
    const QString &result = lua_tostring(lua, -1);
    lua_pop(lua, 1);
    if (error) {
        room->output(result);
        return TrustAI::askForCard(pattern, prompt, data, method);
    }

    if (result.isEmpty())
        return TrustAI::askForCard(pattern, prompt, data, method);
	room->setTag("AiResult",result);
    return Card::Parse(result);
}

int LuaAI::askForCardChosen(ServerPlayer *who, const QString &flags, const QString &reason, Card::HandlingMethod method)
{
    lua_State *lua = room->getLuaState();

    pushCallback(lua, __FUNCTION__);
    SWIG_NewPointerObj(lua, who, SWIGTYPE_p_ServerPlayer, 0);
    lua_pushstring(lua, flags.toLatin1());
    lua_pushstring(lua, reason.toLatin1());
    lua_pushinteger(lua, (int)method);

    int error = lua_pcall(lua, 5, 1, 0);
    if (error) {
        const char *error_msg = lua_tostring(lua, -1);
        lua_pop(lua, 1);
        room->output(error_msg);

        return TrustAI::askForCardChosen(who, flags, reason, method);
    }

    if (lua_isnumber(lua, -1)) {
        int result = lua_tointeger(lua, -1);
        lua_pop(lua, 1);
        return result;
    }

    room->output(QString("The result of function %1 should be an integer!").arg(__FUNCTION__));
    lua_pop(lua, 1);
    return TrustAI::askForCardChosen(who, flags, reason, method);
}

ServerPlayer *LuaAI::askForPlayerChosen(const QList<ServerPlayer *> &targets, const QString &reason)
{
    lua_State *lua = room->getLuaState();

    pushCallback(lua, __FUNCTION__);
    SWIG_NewPointerObj(lua, &targets, SWIGTYPE_p_QListT_ServerPlayer_p_t, 0);
    lua_pushstring(lua, reason.toLatin1());

    int error = lua_pcall(lua, 3, 1, 0);
    if (error) {
        const char *error_msg = lua_tostring(lua, -1);
        lua_pop(lua, 1);
        room->output(error_msg);
        return TrustAI::askForPlayerChosen(targets, reason);
    }

    void *player_ptr;
    int result = SWIG_ConvertPtr(lua, -1, &player_ptr, SWIGTYPE_p_ServerPlayer, 0);
    lua_pop(lua, 1);
    if (SWIG_IsOK(result))
        return static_cast<ServerPlayer *>(player_ptr);
    return TrustAI::askForPlayerChosen(targets, reason);
}

QList<ServerPlayer *> LuaAI::askForPlayersChosen(const QList<ServerPlayer *> &targets, const QString &reason, int max_num, int min_num)
{
    lua_State *lua = room->getLuaState();

    pushCallback(lua, __FUNCTION__);
    SWIG_NewPointerObj(lua, &targets, SWIGTYPE_p_QListT_ServerPlayer_p_t, 0);
    lua_pushstring(lua, reason.toLatin1());
    lua_pushnumber(lua, max_num);
    lua_pushnumber(lua, min_num);

    int error = lua_pcall(lua, 5, 1, 0);
    if (error) {
        const char *error_msg = lua_tostring(lua, -1);
        lua_pop(lua, 1);
        room->output(error_msg);

        return TrustAI::askForPlayersChosen(targets, reason, max_num, min_num);
    }

    QList<ServerPlayer *> return_result;

    if (!lua_istable(lua, -1)) {
        lua_pop(lua, 1);
        //room->output(QString("The result of function %1 should all a table!").arg(__FUNCTION__));
        return TrustAI::askForPlayersChosen(targets, reason, max_num, min_num);
    }

    size_t len = lua_rawlen(lua, -1);
    size_t i;
    int fails = 0;
    for (i = 0; i < len; i++) {
        lua_rawgeti(lua, -1, i + 1);
        void *player_ptr;
        int result = SWIG_ConvertPtr(lua, -1, &player_ptr, SWIGTYPE_p_ServerPlayer, 0);
        lua_pop(lua, 1);
        if (SWIG_IsOK(result))
            return_result << static_cast<ServerPlayer *>(player_ptr);
        else
            ++fails;
    }

    lua_pop(lua, 1);

    if (fails > 0) {
        //room->output(QString("The result of function %1 should all be ServerPlayers!").arg(__FUNCTION__));
        return TrustAI::askForPlayersChosen(targets, reason, max_num, min_num);
    }
    return return_result;
}

const Card *LuaAI::askForNullification(const Card *trick, ServerPlayer *from, ServerPlayer *to, bool positive)
{
    lua_State *lua = room->getLuaState();

    pushCallback(lua, __FUNCTION__);
    SWIG_NewPointerObj(lua, trick, SWIGTYPE_p_Card, 0);
    SWIG_NewPointerObj(lua, from, SWIGTYPE_p_ServerPlayer, 0);
    SWIG_NewPointerObj(lua, to, SWIGTYPE_p_ServerPlayer, 0);
    lua_pushboolean(lua, positive);

    int error = lua_pcall(lua, 5, 1, 0);
    if (error) {
        const char *error_msg = lua_tostring(lua, -1);
        lua_pop(lua, 1);
        room->output(error_msg);

        return TrustAI::askForNullification(trick, from, to, positive);
    }

    void *card_ptr;
    int result = SWIG_ConvertPtr(lua, -1, &card_ptr, SWIGTYPE_p_Card, 0);
    lua_pop(lua, 1);
    if (SWIG_IsOK(result))
        return static_cast<const Card *>(card_ptr);
    else
        return TrustAI::askForNullification(trick, from, to, positive);
}

const Card *LuaAI::askForCardShow(ServerPlayer *requestor, const QString &reason)
{
    lua_State *lua = room->getLuaState();

    pushCallback(lua, __FUNCTION__);
    SWIG_NewPointerObj(lua, requestor, SWIGTYPE_p_ServerPlayer, 0);
    lua_pushstring(lua, reason.toLatin1());

    int error = lua_pcall(lua, 3, 1, 0);
    if (error) {
        const char *error_msg = lua_tostring(lua, -1);
        lua_pop(lua, 1);
        room->output(error_msg);

        return TrustAI::askForCardShow(requestor, reason);
    }
    void *card_ptr;
    int result = SWIG_ConvertPtr(lua, -1, &card_ptr, SWIGTYPE_p_Card, 0);
    lua_pop(lua, 1);
    if (SWIG_IsOK(result))
        return static_cast<const Card *>(card_ptr);
    else
        return TrustAI::askForCardShow(requestor, reason);
}

const Card *LuaAI::askForSinglePeach(ServerPlayer *dying)
{
    lua_State *lua = room->getLuaState();

    pushCallback(lua, __FUNCTION__);
    SWIG_NewPointerObj(lua, dying, SWIGTYPE_p_ServerPlayer, 0);

    int error = lua_pcall(lua, 2, 1, 0);
    if (error) {
        const char *error_msg = lua_tostring(lua, -1);
        lua_pop(lua, 1);
        room->output(error_msg);

        return TrustAI::askForSinglePeach(dying);
    }
    const char *result = lua_tostring(lua, -1);
    lua_pop(lua, 1);
    if (result == NULL)
        return TrustAI::askForSinglePeach(dying);

    return Card::Parse(result);
}

const Card *LuaAI::askForPindian(ServerPlayer *requestor, const QString &reason)
{
    lua_State *lua = room->getLuaState();

    pushCallback(lua, __FUNCTION__);
    SWIG_NewPointerObj(lua, requestor, SWIGTYPE_p_ServerPlayer, 0);
    lua_pushstring(lua, reason.toLatin1());

    int error = lua_pcall(lua, 3, 1, 0);
    if (error) {
        const char *error_msg = lua_tostring(lua, -1);
        lua_pop(lua, 1);
        room->output(error_msg);

        return TrustAI::askForPindian(requestor, reason);
    }

    void *card_ptr;
    int result = SWIG_ConvertPtr(lua, -1, &card_ptr, SWIGTYPE_p_Card, 0);
    lua_pop(lua, 1);
    if (SWIG_IsOK(result))
        return static_cast<const Card *>(card_ptr);
    else
        return TrustAI::askForPindian(requestor, reason);
}

Card::Suit LuaAI::askForSuit(const QString &reason)
{
    lua_State *lua = room->getLuaState();

    pushCallback(lua, __FUNCTION__);
    lua_pushstring(lua, reason.toLatin1());
    int error = lua_pcall(lua, 2, 1, 0);
    if (error) {
        const char *error_msg = lua_tostring(lua, -1);
        lua_pop(lua, 1);
        room->output(error_msg);

        return TrustAI::askForSuit(reason);
    }

    if (lua_isnumber(lua, -1)) {
        Card::Suit result = (Card::Suit)lua_tointeger(lua, -1);
        lua_pop(lua, 1);
        return result;
    }

    return TrustAI::askForSuit(reason);
}

%}
