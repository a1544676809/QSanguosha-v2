#ifndef _ENGINE_H
#define _ENGINE_H

#include "card.h"
#include "skill.h"
//#include "structs.h"
#include "util.h"

class AI;
class Scenario;
class LuaBasicCard;
class LuaTrickCard;
class LuaWeapon;
class LuaArmor;
class LuaOffensiveHorse;
class LuaDefensiveHorse;
class LuaTreasure;
class CardPattern;
class RoomState;

struct lua_State;

class Engine : public QObject
{
    Q_OBJECT

public:
	Engine(bool isManualMode = false);
    ~Engine();

    void addTranslationEntry(const char *key, const char *value);
    QString translate(const QString &to_translate) const;
    QString initialTranslate(const QString &to_translate) const;
    lua_State *getLuaState() const;
    void addModes(const char *key, const char *value, const QString &roles = "");

    int getMiniSceneCounts();

    void addPackage(Package *package);
    void addBanPackage(const QString &package_name);
    QList<const Package *> getPackages() const;
    Package *getPackage(const QString &package_name);
    void setPackage(Package *package);
    QStringList getBanPackages() const;
    QStringList getZhinangCards() const;
    void setZhinangCard(const QString &flag);
    Card *cloneCard(const Card *card) const;
    Card *cloneCard(const QString &name, Card::Suit suit = Card::NoSuit, int number = 0, const QStringList &flags = QStringList()) const;
    SkillCard *cloneSkillCard(const QString &name) const;
    QString getVersionNumber() const;
    QString getVersion() const;
    QString getVersionName() const;
    QString getMODName() const;
    QStringList getExtensions() const;
    QStringList getKingdoms() const;
    QColor getKingdomColor(const QString &kingdom) const;
    QMap<QString, QColor> getSkillTypeColorMap() const;
    QStringList getChattingEasyTexts() const;
    QString getSetupString() const;

    QMap<QString, QString> getAvailableModes() const;
    QString getModeName(const QString &mode) const;
    int getPlayerCount(const QString &mode) const;
    QString getRoles(const QString &mode) const;
    QStringList getRoleList(const QString &mode) const;
    int getRoleIndex() const;

    const CardPattern *getPattern(const QString &name) const;
    bool matchExpPattern(const QString &pattern, const Player *player, const Card *card) const;
    Card::HandlingMethod getCardHandlingMethod(const QString &method_name) const;
    QList<const Skill *> getRelatedSkills(const QString &skill_name) const;
    const Skill *getMainSkill(const QString &skill_name) const;

    QStringList getModScenarioNames() const;
    void addScenario(Scenario *scenario);
    const Scenario *getScenario(const QString &name) const;
    void addPackage(const QString &name);

    const General *getGeneral(const QString &name) const;
    int getGeneralCount(bool include_banned = false, const QString &kingdom = QString()) const;
    const Skill *getSkill(const QString &skill_name) const;
    const Skill *getSkill(const EquipCard *card) const;
    QStringList getSkillNames() const;
    Skill *getRealSkill(const QString &skill_name);
    const TriggerSkill *getTriggerSkill(const QString &skill_name) const;
    const ViewAsSkill *getViewAsSkill(const QString &skill_name) const;
    const ViewAsEquipSkill *getViewAsEquipSkill(const QString &skill_name) const;
    const CardLimitSkill *getCardLimitSkill(const QString &skill_name) const;
    QList<const DistanceSkill *> getDistanceSkills() const;
    QList<const MaxCardsSkill *> getMaxCardsSkills() const;
    QList<const TargetModSkill *> getTargetModSkills() const;
    QList<const InvaliditySkill *> getInvaliditySkills() const;
    QList<const TriggerSkill *> getGlobalTriggerSkills() const;
    QList<const AttackRangeSkill *> getAttackRangeSkills() const;
    QList<const ViewAsEquipSkill *> getViewAsEquipSkills() const;
    QList<const CardLimitSkill *> getCardLimitSkills() const;
    void addSkills(const QList<const Skill *> &skills);

    int getCardCount() const;
    const Card *getEngineCard(int cardId) const;
    // @todo: consider making this const Card *
    Card *getCard(int cardId, bool need_Q_ASSERT = true);
    WrappedCard *getWrappedCard(int cardId);
    void setSkillDescriptionHash(QString key, QString value);
	QHash<QString, QString> getSkillDescriptionHash();

    QStringList getLords(bool contain_banned = false) const;
    QStringList getRandomLords() const;
    QStringList getRandomGenerals(int count, const QSet<QString> &ban_set = QSet<QString>(), const QString &kingdom = QString()) const;
    QList<int> getRandomCards(bool derivative = false) const;
    QString getRandomGeneralName() const;
    QStringList getLimitedGeneralNames(const QString &kingdom = QString() , bool available = true) const;
    QStringList getSlashNames() const;
    bool hasCard(const QString &name) const;
    inline QList<const General *> getAllGenerals() const
    {
        return findChildren<const General *>();
    }

    void playSystemAudioEffect(const QString &name, bool superpose = true) const;
    void playAudioEffect(const QString &filename, bool superpose = true) const;
    void setAudioType(const QString &general_name, const QString &filename, const QString &types);
    int revisesAudioType(const QString &general_name, const QString &filename, int type) const;
    void playSkillAudioEffect(const QString &skill_name, int index, bool superpose = true) const;

    const ProhibitSkill *isProhibited(const Player *from, const Player *to, const Card *card, const QList<const Player *> &others = QList<const Player *>()) const;
    const ProhibitPindianSkill *isPindianProhibited(const Player *from, const Player *to) const;
    const CardLimitSkill *isCardLimited(const Player *player, const Card *card, Card::HandlingMethod method, bool isHandcard = false) const;
    int correctDistance(const Player *from, const Player *to, bool fixed = false) const;
    int correctMaxCards(const Player *target, bool fixed = false) const;
    int correctCardTarget(const TargetModSkill::ModType type, const Player *from, const Card *card, const Player *to = NULL) const;
    bool correctSkillValidity(const Player *player, const Skill *skill) const;
    int correctAttackRange(const Player *target, bool include_weapon = true, bool fixed = false) const;

    void registerRoom(QObject *room);
    void unregisterRoom();
    QObject *currentRoomObject();
    Room *currentRoom();
    RoomState *currentRoomState();

    QString getCurrentCardUsePattern();
    CardUseStruct::CardUseReason getCurrentCardUseReason();

    QString findConvertFrom(const QString &general_name) const;
    bool isGeneralHidden(const QString &general_name) const;

    QString removeNumberInQString(const QString &str) const;

private:
    void _loadMiniScenarios();
    void _loadModScenarios();
    void godLottery(QStringList &) const;
	void godLottery(QSet<QString> &) const;

    QMutex m_mutex;
    QHash<QString, QString> translations;
    QHash<QString, QString> engine_translations;
    QHash<QString, const General *> generals;
    QHash<QString, const General *> available_generals;
    QHash<QString, const QMetaObject *> metaobjects;
    QHash<QString, QString> className2objectName;
    QHash<QString, const Skill *> skills;
    QHash<QThread *, QObject *> m_rooms;
    QMap<QString, QString> modes;
    QMap<QString, QString> mode_roles;
    QMultiMap<QString, QString> related_skills;
    mutable QMap<QString, const CardPattern *> patterns;
    QHash<QString, QHash<QString, QString> > audio_type;

    // special skills
    QList<const ProhibitSkill *> prohibit_skills;
    QList<const ProhibitPindianSkill *> prohibitpindian_skills;
    QList<const DistanceSkill *> distance_skills;
    QList<const MaxCardsSkill *> maxcards_skills;
    QList<const TargetModSkill *> targetmod_skills;
    QList<const InvaliditySkill *> invalidity_skills;
    QList<const TriggerSkill *> global_trigger_skills;
    QList<const AttackRangeSkill *> attack_range_skills;
    QList<const ViewAsEquipSkill *> view_as_equip_skills;
    QList<const CardLimitSkill *> card_limit_skills;

    QList<Card *> cards;
    QStringList lord_list;
    QSet<QString> ban_package;
    QHash<QString, Scenario *> m_scenarios;
    QHash<QString, Scenario *> m_miniScenes;
    Scenario *m_customScene;

    lua_State *lua;

    QHash<QString, QString> luaBasicCard_className2objectName;
    QHash<QString, const LuaBasicCard *> luaBasicCards;
    QHash<QString, QString> luaTrickCard_className2objectName;
    QHash<QString, const LuaTrickCard *> luaTrickCards;
    QHash<QString, QString> luaWeapon_className2objectName;
    QHash<QString, const LuaWeapon*> luaWeapons;
    QHash<QString, QString> luaArmor_className2objectName;
    QHash<QString, const LuaArmor *> luaArmors;
    QHash<QString, const LuaOffensiveHorse*> LuaOffensiveHorses;
    QHash<QString, QString> LuaOffensiveHorse_className2objectName;
    QHash<QString, const LuaDefensiveHorse*> LuaDefensiveHorses;
    QHash<QString, QString> LuaDefensiveHorse_className2objectName;
    QHash<QString, QString> luaTreasure_className2objectName;
    QHash<QString, const LuaTreasure *> luaTreasures;

    QMultiMap<QString, QString> sp_convert_pairs;
    QStringList extra_hidden_generals;
    QStringList removed_hidden_generals;
    QStringList extra_default_lords;
    QStringList removed_default_lords;
    QStringList ZhinangCards;
    QHash<QString, QString> description_hash;

#ifdef LOGNETWORK
signals:
	void logNetworkMessage(QString);
public slots:
	void handleNetworkMessage(QString);
private:
	QFile logFile;
#endif // LOGNETWORK

};

static inline QVariant GetConfigFromLuaState(lua_State *L, const char *key)
{
    return GetValueFromLuaState(L, "config", key);
}

extern Engine *Sanguosha;

#endif

