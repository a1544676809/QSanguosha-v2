#ifndef SP7_H
#define SP7_H

#include "package.h"
#include "card.h"
//#include "standard.h"

class SP7Package : public Package
{
    Q_OBJECT

public:
    SP7Package();
};







class TenyearGueCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE TenyearGueCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    bool targetsFeasible(const QList<const Player *> &targets, const Player *Self) const;
    const Card *validate(CardUseStruct &cardUse) const;
    const Card *validateInResponse(ServerPlayer *user) const;
};







class QiangzhiZHCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE QiangzhiZHCard();

    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(CardEffectStruct &effect) const;
};


class KanjiCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE KanjiCard();

    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const;
};

#endif