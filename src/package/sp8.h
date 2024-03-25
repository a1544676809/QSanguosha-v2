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

class TenyearXdPackage : public Package
{
    Q_OBJECT

public:
    TenyearXdPackage();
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

class PingxiangCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE PingxiangCard();
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const;
};

class ShouliCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE ShouliCard();
    bool targetFixed() const;
    bool targetsFeasible(const QList<const Player *> &targets, const Player *Self) const;
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    const Card *validate(CardUseStruct &card_use) const;
    const Card *validateInResponse(ServerPlayer *player) const;
    void addMark(ServerPlayer *player1, ServerPlayer *player2) const;
};

class ShencaiCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE ShencaiCard();
    void onEffect(CardEffectStruct &effect) const;
};

class TuoyuCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE TuoyuCard();
    void onUse(Room *, CardUseStruct &) const;
};

class FenyueCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE FenyueCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(CardEffectStruct &effect) const;
};

class LijiCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE LijiCard();
    void onEffect(CardEffectStruct &effect) const;
};






#endif