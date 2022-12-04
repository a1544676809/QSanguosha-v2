#ifndef SP6_H
#define SP6_H

#include "package.h"
#include "card.h"
#include "standard.h"

class SP6Package : public Package
{
    Q_OBJECT

public:
    SP6Package();
};

class QianlongCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE QianlongCard();
    void onUse(Room *room, const CardUseStruct &use) const;
};

class XiaowuCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE XiaowuCard();
    void onUse(Room *room, const CardUseStruct &use) const;
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const;
};

class ShawuCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE ShawuCard();
    void use(Room *, ServerPlayer *, QList<ServerPlayer *> &) const;
};

class FupingCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE FupingCard();
    bool targetFixed() const;
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    bool targetsFeasible(const QList<const Player *> &targets, const Player *Self) const;
    const Card *validate(CardUseStruct &card_use) const;
    const Card *validateInResponse(ServerPlayer *source) const;
};

class WeilieCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE WeilieCard();
    void onUse(Room *room, const CardUseStruct &use) const;
    bool targetFilter(const QList<const Player *> &targets, const Player *, const Player *) const;
    void onEffect(const CardEffectStruct &effect) const;
};

class TuoxianCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE TuoxianCard();
    void onUse(Room *room, const CardUseStruct &use) const;
};

class SushouCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE SushouCard();
    void onUse(Room *, const CardUseStruct &) const;
};

class SuizhengCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE SuizhengCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onUse(Room *room, const CardUseStruct &use) const;
};

class KaijiCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE KaijiCard();
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const;
};

class XunjiCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE XunjiCard();
    void onEffect(const CardEffectStruct &effect) const;
};

#endif
