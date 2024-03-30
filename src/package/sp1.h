#ifndef SP1_H
#define SP1_H

//#include "package.h"
//#include "card.h"
//#include "standard.h"
#include "wind.h"

class SP1Package : public Package
{
    Q_OBJECT

public:
    SP1Package();
};







class BusuanCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE BusuanCard();
    void onEffect(CardEffectStruct &effect) const;
};











class ShanxiCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE ShanxiCard();
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const;
};









#endif
