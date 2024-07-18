#ifndef _BOSS_H
#define _BOSS_H

#include "package.h"
#include "skill.h"
//#include "standard.h"
//#include "maneuvering.h"

class BossModePackage : public Package
{
    Q_OBJECT

public:
    BossModePackage();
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