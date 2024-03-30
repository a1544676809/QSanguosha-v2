#ifndef Tenyear_H
#define Tenyear_H

//#include "standard.h"
#include "ol.h"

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

class QianlongCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE QianlongCard();
    void onUse(Room *, CardUseStruct &) const;
};

class TenyearNewShichouCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE TenyearNewShichouCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void use(Room *room, ServerPlayer *, QList<ServerPlayer *> &targets) const;
};

class ZunweiCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE ZunweiCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(CardEffectStruct &effect) const;
};

class BazhanCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE BazhanCard(QString bazhan = "bazhan");
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void BazhanEffect(ServerPlayer *from, ServerPlayer *to) const;
    void onEffect(CardEffectStruct &effect) const;
private:
    QString bazhan;
};

class SecondBazhanCard : public BazhanCard
{
    Q_OBJECT
public:
    Q_INVOKABLE SecondBazhanCard();
};

class XingzuoCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE XingzuoCard();
    void onUse(Room *, CardUseStruct &) const;
};

class MiaoxianCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE MiaoxianCard();
    bool targetFixed() const;
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    bool targetsFeasible(const QList<const Player *> &targets, const Player *Self) const;
    const Card *validate(CardUseStruct &card_use) const;
    const Card *validateInResponse(ServerPlayer *source) const;
};

class YuqiCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE YuqiCard();
    void onUse(Room *, CardUseStruct &) const;
};

class JiqiaosyCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE JiqiaosyCard();
    void onUse(Room *, CardUseStruct &) const;
};

class BaoshuCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE BaoshuCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *, const Player *Self) const;
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const;
    void onEffect(CardEffectStruct &effect) const;
};

class XiaowuCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE XiaowuCard();
    void onUse(Room *room, CardUseStruct &use) const;
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const;
};

class ShawuCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE ShawuCard();
    void use(Room *, ServerPlayer *, QList<ServerPlayer *> &) const;
};

class TenyearGusheCard : public GusheCard
{
    Q_OBJECT

public:
    Q_INVOKABLE TenyearGusheCard();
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

class JijiaoCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE JijiaoCard();

    bool targetFilter(const QList<const Player *> &targets, const Player *, const Player *) const;
    void onEffect(CardEffectStruct &effect) const;
};


class TenyearZzPackage : public Package
{
    Q_OBJECT

public:
    TenyearZzPackage();
};

class LvemingCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE LvemingCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(CardEffectStruct &effect) const;
};

class TunjunCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE TunjunCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *, const Player *) const;
    QList<int> removeList(QList<int> equips, QList<int> ids) const;
    void onEffect(CardEffectStruct &effect) const;
};

class TanbeiCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE TanbeiCard();
    void onEffect(CardEffectStruct &effect) const;
};

class SidaoCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE SidaoCard();
    void onUse(Room *, CardUseStruct &) const;
};

class HeqiaCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE HeqiaCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(CardEffectStruct &effect) const;
};

class HeqiaUseCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE HeqiaUseCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    bool targetsFeasible(const QList<const Player *> &targets, const Player *Self) const;
    void onUse(Room *room, CardUseStruct &card_use) const;
};

class TuoxianCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE TuoxianCard();
    void onUse(Room *room, CardUseStruct &use) const;
};

class LibangCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE LibangCard();

    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    bool targetsFeasible(const QList<const Player *> &targets, const Player *) const;
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const;
};

class CuichuanCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE CuichuanCard();

    bool targetFilter(const QList<const Player *> &targets, const Player *, const Player *) const;
    void onEffect(CardEffectStruct &effect) const;
};

class TenyearBingjiCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE TenyearBingjiCard();
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const;
};

class ShilieCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE ShilieCard();
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const;
};

class ShilieGetCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE ShilieGetCard();
    void onUse(Room *, CardUseStruct &) const;
};

class YijiaoCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE YijiaoCard();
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

class SpMouzhuCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE SpMouzhuCard();
    bool targetFilter(const QList<const Player *> &, const Player *to_select, const Player *Self) const;
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const;
    void onEffect(CardEffectStruct &effect) const;
};

class JijieCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE JijieCard();
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const;
};

class SongshuCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE SongshuCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(CardEffectStruct &effect) const;
};

class SpKuizhuCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE SpKuizhuCard();
    void onUse(Room *, CardUseStruct &) const;
};

class TunanCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE TunanCard();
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

class FuhaiCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE FuhaiCard();
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const;
};










#endif