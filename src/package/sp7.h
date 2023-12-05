#ifndef SP7_H
#define SP7_H

#include "package.h"
#include "card.h"
//#include "standard.h"

class SP7Package : public Package
{
    Q_OBJECT

public:
    SP7Package();
};

class XiaosiCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE XiaosiCard();

    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(const CardEffectStruct &effect) const;
};

class XiaosiUseCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE XiaosiUseCard();

    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    bool targetsFeasible(const QList<const Player *> &targets, const Player *Self) const;
    void onUse(Room *room, const CardUseStruct &card_use) const;
};

class CuichuanCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE CuichuanCard();

    bool targetFilter(const QList<const Player *> &targets, const Player *, const Player *) const;
    void onEffect(const CardEffectStruct &effect) const;
};

class FengyingCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE FengyingCard();

    bool targetFixed() const;
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    bool targetsFeasible(const QList<const Player *> &targets, const Player *Self) const;
    const Card *validate(CardUseStruct &card_use) const;
    const Card *validateInResponse(ServerPlayer *user) const;
};

class JingzaoCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE JingzaoCard();

    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(const CardEffectStruct &effect) const;
    void getCards(ServerPlayer *player, QList<int> card_ids) const;
};

class AnzhiCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE AnzhiCard();
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const;
};

class TenyearZhaohanCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE TenyearZhaohanCard();

    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onUse(Room *room, const CardUseStruct &card_use) const;
};

class TenyearJueCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE TenyearJueCard();

    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onUse(Room *room, const CardUseStruct &card_use) const;
};

class XiangmianCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE XiangmianCard();

    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(const CardEffectStruct &effect) const;
};

class TenyearGueCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE TenyearGueCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    bool targetsFeasible(const QList<const Player *> &targets, const Player *Self) const;
    const Card *validate(CardUseStruct &cardUse) const;
    const Card *validateInResponse(ServerPlayer *user) const;
};

class JinJianheCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE JinJianheCard();

    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *) const;
    void onEffect(const CardEffectStruct &effect) const;
};

class TenyearLingyinCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE TenyearLingyinCard();
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const;
};

class JianjiYHCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE JianjiYHCard();

    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const;
};

class JijiaoCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE JijiaoCard();

    bool targetFilter(const QList<const Player *> &targets, const Player *, const Player *) const;
    void onEffect(const CardEffectStruct &effect) const;
};

class CaizhuangCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE CaizhuangCard();

    int getSuitsNum(ServerPlayer *source) const;
    void use(Room *, ServerPlayer *source, QList<ServerPlayer *> &) const;
};

class LibangCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE LibangCard();

    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    bool targetsFeasible(const QList<const Player *> &targets, const Player *) const;
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const;
    //void onEffect(const CardEffectStruct &effect) const;
};

class QiangzhiZHCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE QiangzhiZHCard();

    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(const CardEffectStruct &effect) const;
};

class XingguCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE XingguCard();

    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(const CardEffectStruct &effect) const;
};

class KanjiCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE KanjiCard();

    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const;
};

#endif
