#ifndef MOBILEMOUZHI_H
#define MOBILEMOUZHI_H

#include "package.h"
#include "card.h"
//#include "skill.h"

class MobileMouZhiPackage : public Package
{
    Q_OBJECT

public:
    MobileMouZhiPackage();
};

class MobileMouZhihengCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE MobileMouZhihengCard();
    void onUse(Room *room, CardUseStruct &card_use) const;
    void use(Room *, ServerPlayer *source, QList<ServerPlayer *> &) const;
};


class MobileMouShiPackage : public Package
{
    Q_OBJECT

public:
    MobileMouShiPackage();
};

class MobileMouDuanliangCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE MobileMouDuanliangCard();
    void onEffect(CardEffectStruct &effect) const;
};

class MobileMouShipoCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE MobileMouShipoCard();
    void onUse(Room *room, CardUseStruct &use) const;
};


class MobileMouYuPackage : public Package
{
    Q_OBJECT

public:
    MobileMouYuPackage();
};

class MobileMouKejiCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE MobileMouKejiCard();
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const;
};


class MobileMouNengPackage : public Package
{
    Q_OBJECT

public:
    MobileMouNengPackage();
};

class MobileMouYangweiCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE MobileMouYangweiCard();
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const;
};

class MobileMouTongPackage : public Package
{
    Q_OBJECT

public:
    MobileMouTongPackage();
};

class MobileMouGangLieCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE MobileMouGangLieCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(CardEffectStruct &effect) const;
};

class MobileMouLeijiCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE MobileMouLeijiCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(CardEffectStruct &effect) const;
};

class MobileMouXingshangCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE MobileMouXingshangCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(CardEffectStruct &effect) const;
};

class MobileMouFangzhuCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE MobileMouFangzhuCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(CardEffectStruct &effect) const;
};

class MobileMouSongweiCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE MobileMouSongweiCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(CardEffectStruct &effect) const;
};









#endif