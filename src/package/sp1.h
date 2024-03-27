#ifndef SP1_H
#define SP1_H

//#include "package.h"
//#include "card.h"
#include "standard.h"
#include "wind.h"
#include "ol.h"

class SP1Package : public Package
{
    Q_OBJECT

public:
    SP1Package();
};


class TenyearGusheCard : public GusheCard
{
    Q_OBJECT

public:
    Q_INVOKABLE TenyearGusheCard();
};





class BusuanCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE BusuanCard();
    void onEffect(CardEffectStruct &effect) const;
};

class SpQianxinCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE SpQianxinCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *, const Player *) const;
    void onEffect(CardEffectStruct &effect) const;
};










class ShanxiCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE ShanxiCard();
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const;
};





class ZhafuCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE ZhafuCard();
    void onEffect(CardEffectStruct &effect) const;
};

class SongshuCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE SongshuCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(CardEffectStruct &effect) const;
};


class MobileFuhaiCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE MobileFuhaiCard();
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const;
};

#endif
