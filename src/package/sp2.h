#ifndef SP2_H
#define SP2_H

#include "package.h"
#include "card.h"
//#include "skill.h"
//#include "standard.h"
//#include "wind.h"

class SP2Package : public Package
{
    Q_OBJECT

public:
    SP2Package();
};



class MobileLiezhiCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE MobileLiezhiCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(CardEffectStruct &effect) const;
};






class TenyearFenglveCard :public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE TenyearFenglveCard();

    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(CardEffectStruct &effect) const;
};

class TenyearFenglveGiveCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE TenyearFenglveGiveCard();
    void onUse(Room *, CardUseStruct &) const;
};

class JixuCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE JixuCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const;
};

class KannanCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE KannanCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(CardEffectStruct &effect) const;
};

class FangtongCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE FangtongCard();
    void onUse(Room *, CardUseStruct &) const;
};


class SpKuizhuCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE SpKuizhuCard();
    void onUse(Room *, CardUseStruct &) const;
};


class WaishiCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE WaishiCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(CardEffectStruct &effect) const;
};

class GaoyuanCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE GaoyuanCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(CardEffectStruct &effect) const;
};

class YizhengCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE YizhengCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(CardEffectStruct &effect) const;
};




class LimuCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE LimuCard();
    void onUse(Room *room, CardUseStruct &card_use) const;
};


class TenyearNewShichouCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE TenyearNewShichouCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void use(Room *room, ServerPlayer *, QList<ServerPlayer *> &targets) const;
};


class NewxuehenCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE NewxuehenCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *, const Player *Self) const;
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const;
};




class SpMouzhuCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE SpMouzhuCard();
    bool targetFilter(const QList<const Player *> &, const Player *to_select, const Player *Self) const;
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const;
    void onEffect(CardEffectStruct &effect) const;
};

class BeizhuCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE BeizhuCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(CardEffectStruct &effect) const;
};

class XuezhaoCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE XuezhaoCard(const QString &xuezhao = "xuezhao");
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const;
private:
    QString xuezhao;
};

class SecondXuezhaoCard : public XuezhaoCard
{
    Q_OBJECT

public:
    Q_INVOKABLE SecondXuezhaoCard();
};



class MobileTongjiCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE MobileTongjiCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onUse(Room *room, CardUseStruct &card_use) const;
    void onEffect(CardEffectStruct &effect) const;
};


class HongyiCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE HongyiCard();
    void onEffect(CardEffectStruct &effect) const;
};

class SecondHongyiCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE SecondHongyiCard();
    void onEffect(CardEffectStruct &effect) const;
};

#endif
