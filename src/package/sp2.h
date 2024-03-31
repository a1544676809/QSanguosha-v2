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














class WaishiCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE WaishiCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(CardEffectStruct &effect) const;
};










class NewxuehenCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE NewxuehenCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *, const Player *Self) const;
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const;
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



#endif
