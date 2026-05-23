#ifndef _SKILL_H
#define _SKILL_H

#include "structs.h"
#include "scenario.h"

// 纯数据,无任何 Qt GUI 依赖。引擎技能携带它描述「需要哪种对话框」,
// UI 层的 SkillDialogRegistry 据此造真正的对话框。
struct SkillDialogInfo
{
    QString type;   // "" = 无对话框;"guhuo"/"juguan"/"tiansuan" 等(见 registry)
    QString param;  // guhuo: flag 字符串;juguan/tiansuan: 逗号分隔列表;其余: 空
};

class Skill : public QObject
{
    Q_OBJECT
    Q_ENUMS(Frequency)

public:
    enum Frequency
    {
        Frequent,
        NotFrequent,
        Compulsory,
        Limited,
        Wake,
        //Change,
        NotCompulsory
    };

    explicit Skill(const QString &name, Frequency frequent = NotFrequent);
    bool isLordSkill() const;
    bool isAttachedLordSkill() const;
    bool isChangeSkill() const;
    bool isLimitedSkill() const;
    bool isHideSkill() const;
    bool isShiMingSkill() const;
    virtual bool shouldBeVisible(const Player *Self) const; // usually for attached skill
    QString getDescription(const Player *target = nullptr) const;
    QString getNotice(int index) const;
    bool isVisible() const;

    virtual int getEffectIndex(const ServerPlayer *player, const Card *card) const;
    const SkillDialogInfo &dialogInfo() const;

    void initMediaSource();
    void playAudioEffect(int index = -1, bool superpose = true) const;
    virtual Frequency getFrequency(const Player *target = nullptr) const;
    QString getLimitMark() const;
    QString getWakedSkills() const;
    QStringList getSources() const;

protected:
    void setDialogInfo(const QString &type, const QString &param = QString());

    Frequency frequency = NotFrequent;
    QString limit_mark;
    bool attached_lord_skill = false;
    bool change_skill = false;
    bool limited_skill = false;
    bool hide_skill = false;
    bool shiming_skill = false;
    QString waked_skills;
    SkillDialogInfo m_dialogInfo;

private:
    bool lord_skill = false;
    QStringList sources;
};

class ViewAsSkill : public Skill
{
    Q_OBJECT

public:
    ViewAsSkill(const QString &name);

    virtual bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const = 0;
    virtual const Card *viewAs(const QList<const Card *> &cards) const = 0;

    bool isAvailable(const Player *invoker, CardUseStruct::CardUseReason reason, const QString &pattern) const;
    virtual bool isEnabledAtPlay(const Player *player) const;
    virtual bool isEnabledAtResponse(const Player *player, const QString &pattern) const;
    virtual bool isEnabledAtNullification(const ServerPlayer *player) const;
    static const ViewAsSkill *parseViewAsSkill(const Skill *skill);

    inline virtual bool isResponseOrUse() const
    {
        return response_or_use;
    }
    inline QString getExpandPile() const
    {
        return expand_pile;
    }

protected:
    QString response_pattern;
    bool response_or_use = false;
    QString expand_pile;
};

class ZeroCardViewAsSkill : public ViewAsSkill
{
    Q_OBJECT

public:
    ZeroCardViewAsSkill(const QString &name);

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const;
    const Card *viewAs(const QList<const Card *> &cards) const;
    virtual const Card *viewAs() const = 0;
};

class OneCardViewAsSkill : public ViewAsSkill
{
    Q_OBJECT

public:
    OneCardViewAsSkill(const QString &name);

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const;
    const Card *viewAs(const QList<const Card *> &cards) const;

    virtual bool viewFilter(const Card *to_select) const;
    virtual const Card *viewAs(const Card *originalCard) const = 0;

protected:
    QString filter_pattern;
};

class FilterSkill : public OneCardViewAsSkill
{
    Q_OBJECT

public:
    FilterSkill(const QString &name);
};

class TriggerSkill : public Skill
{
    Q_OBJECT

public:
    TriggerSkill(const QString &name);
    const ViewAsSkill *getViewAsSkill() const;
    QList<TriggerEvent> getTriggerEvents() const;

    virtual int getPriority(TriggerEvent event) const;
    virtual bool triggerable(ServerPlayer *target, Room *room, TriggerEvent event, ServerPlayer *owner, QVariant data) const;
    virtual bool triggerable(const ServerPlayer *target, Room *room, TriggerEvent event) const;
    virtual bool triggerable(const ServerPlayer *target) const;
    virtual bool canWake(TriggerEvent event, ServerPlayer *player,QVariant data, Room *room) const;
    virtual bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data, ServerPlayer *owner) const;
    virtual bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const = 0;
    virtual bool hasEvent(TriggerEvent event) const;
    virtual bool hasCan(ServerPlayer *target, ServerPlayer *owner) const;

    inline double getDynamicPriority() const
    {
        return dynamic_priority;
    }
    inline void setDynamicPriority(double value)
    {
        dynamic_priority = value;
    }

    inline bool isGlobal() const
    {
        return global;
    }

protected:
    const ViewAsSkill *view_as_skill = nullptr;
    QList<TriggerEvent> events;
    bool global = false;

private:
    mutable double dynamic_priority = 0.0;
};

class ScenarioRule : public TriggerSkill
{
    Q_OBJECT

public:
    ScenarioRule(Scenario *scenario);

    virtual int getPriority(TriggerEvent triggerEvent) const;
    virtual bool triggerable(const ServerPlayer *target) const;
};

class MasochismSkill : public TriggerSkill
{
    Q_OBJECT

public:
    MasochismSkill(const QString &name);

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const;
    virtual void onDamaged(ServerPlayer *target, const DamageStruct &damage) const = 0;
};

class PhaseChangeSkill : public TriggerSkill
{
    Q_OBJECT

public:
    PhaseChangeSkill(const QString &name);

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const;
    virtual bool onPhaseChange(ServerPlayer *player, Room *room) const = 0;
};

class DrawCardsSkill : public TriggerSkill
{
    Q_OBJECT

public:
    DrawCardsSkill(const QString &name, bool is_initial = false);

    virtual bool triggerable(ServerPlayer *target, Room *room, TriggerEvent event, ServerPlayer *owner, QVariant data) const;
    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const;
    virtual int getDrawNum(ServerPlayer *player, int n) const = 0;

protected:
    bool is_initial = false;
};

class GameStartSkill : public TriggerSkill
{
    Q_OBJECT

public:
    GameStartSkill(const QString &name);

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const;
    virtual void onGameStart(ServerPlayer *player) const = 0;
};

class RetrialSkill : public TriggerSkill
{
    Q_OBJECT
        
public:
    RetrialSkill(const QString &name, bool exchange = false);

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const;
    virtual const Card *onRetrial(ServerPlayer *player, JudgeStruct *judge) const = 0;

private:
    bool exchange = false;
};

class SPConvertSkill : public GameStartSkill
{
    Q_OBJECT

public:
    SPConvertSkill(const QString &from, const QString &to);

    bool triggerable(const ServerPlayer *target) const;
    void onGameStart(ServerPlayer *player) const;

private:
    QString from, to;
    QStringList to_list;
};

class ProhibitSkill : public Skill
{
    Q_OBJECT

public:
    ProhibitSkill(const QString &name);

    virtual bool isProhibited(const Player *from, const Player *to, const Card *card, const QList<const Player *> &others = QList<const Player *>()) const = 0;
};

class ProhibitPindianSkill : public Skill
{
    Q_OBJECT

public:
    ProhibitPindianSkill(const QString &name);

    virtual bool isPindianProhibited(const Player *from, const Player *to) const = 0;
};

class DistanceSkill : public Skill
{
    Q_OBJECT

public:
    DistanceSkill(const QString &name);

    virtual int getCorrect(const Player *from, const Player *to) const;
    virtual int getFixed(const Player *from, const Player *to) const;
};

class MaxCardsSkill : public Skill
{
    Q_OBJECT

public:
    MaxCardsSkill(const QString &name);

    virtual int getExtra(const Player *target) const;
    virtual int getFixed(const Player *target) const;
};

class TargetModSkill : public Skill
{
    Q_OBJECT
        Q_ENUMS(ModType)

public:
    enum ModType
    {
        Residue,
        DistanceLimit,
        ExtraTarget
    };

    TargetModSkill(const QString &name);
    virtual QString getPattern() const;

    virtual int getResidueNum(const Player *from, const Card *card, const Player *to) const;
    virtual int getDistanceLimit(const Player *from, const Card *card, const Player *to) const;
    virtual int getExtraTargetNum(const Player *from, const Card *card) const;

protected:
    QString pattern;
};

class SlashNoDistanceLimitSkill : public TargetModSkill
{
    Q_OBJECT

public:
    SlashNoDistanceLimitSkill(const QString &skill_name);

    int getDistanceLimit(const Player *from, const Card *card, const Player *to) const;

protected:
    QString name;
};

class InvaliditySkill : public Skill
{
    Q_OBJECT

public:
    InvaliditySkill(const QString &skill_name);

    virtual bool isSkillValid(const Player *player, const Skill *skill) const = 0;
};

class AttackRangeSkill : public Skill
{
    Q_OBJECT

public:
    AttackRangeSkill(const QString &name);

    virtual int getExtra(const Player *target, bool include_weapon) const;
    virtual int getFixed(const Player *target, bool include_weapon) const;
    //virtual bool inRange(const Player *from, const Player *to) const;
};

class ViewAsEquipSkill : public Skill
{
    Q_OBJECT

public:
    ViewAsEquipSkill(const QString &name);

    virtual QString viewAsEquip(const Player *target) const;
};

class CardLimitSkill : public Skill
{
    Q_OBJECT

public:
    CardLimitSkill(const QString &name);

    virtual QString limitList(const Player *target) const;
    virtual QString limitPattern(const Player *target) const;
    virtual QString limitList(const Player *target, const Card *card) const;
    virtual QString limitPattern(const Player *target, const Card *card) const;
};

class DetachEffectSkill : public TriggerSkill
{
    Q_OBJECT

public:
    DetachEffectSkill(const QString &skillname, const QString &pilename = "");

    bool triggerable(const ServerPlayer *target) const;
    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const;
    virtual void onSkillDetached(Room *room, ServerPlayer *player) const;

private:
    QString name, pile_name;
};

class WeaponSkill : public TriggerSkill
{
    Q_OBJECT

public:
    WeaponSkill(const QString &name);

    virtual bool triggerable(const ServerPlayer *target) const;
};

class ArmorSkill : public TriggerSkill
{
    Q_OBJECT

public:
    ArmorSkill(const QString &name);

    virtual bool triggerable(const ServerPlayer *target) const;
};

class TreasureSkill : public TriggerSkill
{
    Q_OBJECT

public:
    TreasureSkill(const QString &name);

    virtual bool triggerable(const ServerPlayer *target) const;
};

class MarkAssignSkill : public GameStartSkill
{
    Q_OBJECT

public:
    MarkAssignSkill(const QString &mark, int n);

    void onGameStart(ServerPlayer *player) const;

private:
    QString mark_name;
    int n = 1;
};

// 同 player.h 的 qHash(Player*) SFINAE 模板:QHash/QSet<const Skill*> 系列
// 容器默认按指针地址哈希,跨进程 iter order 发散。技能 objectName 在 Engine
// 注册即定型、跨进程稳定,改走 name hash。SFINAE 模板覆盖所有 Skill 派生类
// (TriggerSkill/ViewAsSkill/MasochismSkill/PhaseChangeSkill/...),非模板版本
// 对派生类指针 ADL 选不中(Qt 内置模板完美匹配赢,见 player.h 注释)。
template <typename T>
    requires std::is_base_of_v<Skill, T>
inline size_t qHash(const T *s, size_t seed = 0) noexcept
{
    return s ? qHash(s->objectName(), seed) : seed;
}

#endif
