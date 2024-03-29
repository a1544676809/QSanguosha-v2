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

class ZhafuCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE ZhafuCard();
    void onEffect(CardEffectStruct &effect) const;
};

class TianjiangCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE TianjiangCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(CardEffectStruct &effect) const;
};

class ZhurenCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE ZhurenCard();
    void ZhurenGetSlash(ServerPlayer *source) const;
    void use(Room *, ServerPlayer *source, QList<ServerPlayer *> &) const;
};

class XiangmianCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE XiangmianCard();

    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(CardEffectStruct &effect) const;
};

class TenyearLianjiCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE TenyearLianjiCard();
    void onEffect(CardEffectStruct &effect) const;
};

class DaoshuCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE DaoshuCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *) const;
    void onEffect(CardEffectStruct &effect) const;
};

class SushouCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE SushouCard();
    void onUse(Room *, CardUseStruct &) const;
};

class JianjiYHCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE JianjiYHCard();

    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const;
};

class TenyearAocaiCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE TenyearAocaiCard();
    bool targetFixed() const;
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    bool targetsFeasible(const QList<const Player *> &targets, const Player *Self) const;
    const Card *validateInResponse(ServerPlayer *user) const;
    const Card *validate(CardUseStruct &cardUse) const;
};

class TenyearDuwuCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE TenyearDuwuCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(CardEffectStruct &effect) const;
};

class TenyearSongciCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE TenyearSongciCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *) const;
    void onEffect(CardEffectStruct &effect) const;
};

class KaijiCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE KaijiCard();
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const;
};

class JingzaoCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE JingzaoCard();

    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(CardEffectStruct &effect) const;
    void getCards(ServerPlayer *player, QList<int> card_ids) const;
};

class TenyearZhaohanCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE TenyearZhaohanCard();

    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onUse(Room *room, CardUseStruct &card_use) const;
};

class TenyearJueCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE TenyearJueCard();

    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onUse(Room *room, CardUseStruct &card_use) const;
};

class TenyearZhongjianCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE TenyearZhongjianCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(CardEffectStruct &effect) const;
};

class AnzhiCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE AnzhiCard();
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const;
};

class TenyearLingyinCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE TenyearLingyinCard();
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const;
};

class CaizhuangCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE CaizhuangCard();

    int getSuitsNum(ServerPlayer *source) const;
    void use(Room *, ServerPlayer *source, QList<ServerPlayer *> &) const;
};





















#endif