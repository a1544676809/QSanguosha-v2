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





#endif

