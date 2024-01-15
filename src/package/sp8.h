#ifndef SP8_H
#define SP8_H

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

class TenyearXdQifuPackage : public Package
{
    Q_OBJECT

public:
    TenyearXdQifuPackage();
};

class TenyearXdYinyuPackage : public Package
{
    Q_OBJECT

public:
    TenyearXdYinyuPackage();
};

class ZhukouCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE ZhukouCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    bool targetsFeasible(const QList<const Player *> &targets, const Player *) const;
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const;
    void onEffect(CardEffectStruct &effect) const;
};












#endif