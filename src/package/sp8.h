#ifndef SP8_H
#define SP8_H

//#include "package.h"
//#include "card.h"
#include "standard.h"

class SP8Package : public Package
{
    Q_OBJECT

public:
    SP8Package();
};

class ZhizheCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE ZhizheCard();
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const;
};

#endif
