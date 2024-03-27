#ifndef SP4_H
#define SP4_H

//#include "package.h"
//#include "card.h"
#include "standard.h"

class SP4Package : public Package
{
    Q_OBJECT

public:
    SP4Package();
};

class Meirenji :public SingleTargetTrick
{
    Q_OBJECT

public:
    Q_INVOKABLE Meirenji(Card::Suit suit, int number);

    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(CardEffectStruct &effect) const;
};

class Xiaolicangdao :public SingleTargetTrick
{
    Q_OBJECT

public:
    Q_INVOKABLE Xiaolicangdao(Card::Suit suit, int number);

    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(CardEffectStruct &effect) const;
};



class MobileLianjiCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE MobileLianjiCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    bool targetsFeasible(const QList<const Player *> &targets, const Player *) const;
    void onUse(Room *room, CardUseStruct &card_use) const;
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const;
};



class TenyearJiezhenCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE TenyearJiezhenCard();
    void onEffect(CardEffectStruct &effect) const;
};

class SpCuoruiCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE SpCuoruiCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const;
    void onEffect(CardEffectStruct &effect) const;
};

class SecondSpCuoruiCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE SecondSpCuoruiCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const;
    void onEffect(CardEffectStruct &effect) const;
};




class TenyearShuheCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE TenyearShuheCard();
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const;
};

class TenyearHuoshuiCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE TenyearHuoshuiCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *, const Player *Self) const;
    void onEffect(CardEffectStruct &effect) const;
};

class TenyearQingchengCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE TenyearQingchengCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(CardEffectStruct &effect) const;
};

class CuijianCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE CuijianCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *) const;
    void onEffect(CardEffectStruct &effect) const;
};

class SecondCuijianCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE SecondCuijianCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *) const;
    void onEffect(CardEffectStruct &effect) const;
};

class QingtanCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE QingtanCard();
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const;
};


class DifaCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE DifaCard();
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const;
};

class ZhuningCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE ZhuningCard();
    void onEffect(CardEffectStruct &effect) const;
};

#endif
