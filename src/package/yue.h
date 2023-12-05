#ifndef YUE_H
#define YUE_H

#include "package.h"
#include "card.h"
//#include "skill.h"

class YuePackage : public Package
{
    Q_OBJECT

public:
    YuePackage();
};

class JinXuanbeiCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE JinXuanbeiCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(const CardEffectStruct &effect) const;
};

class JinXianwanCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE JinXianwanCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    bool targetsFeasible(const QList<const Player *> &targets, const Player *Self) const;
    const Card *validate(CardUseStruct &cardUse) const;
    const Card *validateInResponse(ServerPlayer *user) const;
};

#endif
