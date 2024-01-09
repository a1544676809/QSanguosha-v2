#ifndef _GOD_H
#define _GOD_H

//#include "package.h"
//#include "card.h"
#include "skill.h"

class GodPackage : public Package
{
    Q_OBJECT

public:
    GodPackage();
};

class HulaoPassPackage : public Package
{
    Q_OBJECT

public:
    HulaoPassPackage();
};



class JiwuCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE JiwuCard();
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const;
};

class PingxiangCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE PingxiangCard();
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const;
};

class ShouliCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE ShouliCard();
    bool targetFixed() const;
    bool targetsFeasible(const QList<const Player *> &targets, const Player *Self) const;
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    const Card *validate(CardUseStruct &card_use) const;
    const Card *validateInResponse(ServerPlayer *player) const;
    void addMark(ServerPlayer *player1, ServerPlayer *player2) const;
};

class ShencaiCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE ShencaiCard();
    void onEffect(CardEffectStruct &effect) const;
};

class TuoyuCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE TuoyuCard();
    void onUse(Room *, CardUseStruct &) const;
};

#endif

