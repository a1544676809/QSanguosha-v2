#ifndef SP5_H
#define SP5_H

//#include "package.h"
//#include "card.h"
#include "standard.h"

class SP5Package : public Package
{
    Q_OBJECT

public:
    SP5Package();
};

class ZhouxuanzCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE ZhouxuanzCard();
    void onUse(Room *, CardUseStruct &) const;
};

















#endif
