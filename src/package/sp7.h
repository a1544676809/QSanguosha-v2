#ifndef SP7_H
#define SP7_H

#include "package.h"
#include "card.h"
#include "standard.h"

class SP7Package : public Package
{
    Q_OBJECT

public:
    SP7Package();
};

class XiaosiCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE XiaosiCard();

    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(const CardEffectStruct &effect) const;
};

class XiaosiUseCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE XiaosiUseCard();

    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    bool targetsFeasible(const QList<const Player *> &targets, const Player *Self) const;
    void onUse(Room *room, const CardUseStruct &card_use) const;
};

class CuichuanCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE CuichuanCard();

    bool targetFilter(const QList<const Player *> &targets, const Player *, const Player *) const;
    void onEffect(const CardEffectStruct &effect) const;
};

#endif
