#ifndef OL_PACKAGE_H
#define OL_PACKAGE_H

#include "sp.h"
#include "wind.h"

class OLPackage : public Package
{
    Q_OBJECT

public:
    OLPackage();
};

class QingyiCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE QingyiCard();

    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const;
};

class SanyaoCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE SanyaoCard();

    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(CardEffectStruct &effect) const;
};

class JieyueCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE JieyueCard();

    void onEffect(CardEffectStruct &effect) const;
};

class ShuliangCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE ShuliangCard();
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const;

};

class ZhanyiViewAsBasicCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE ZhanyiViewAsBasicCard();

    bool targetFixed() const;
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    bool targetsFeasible(const QList<const Player *> &targets, const Player *Self) const;

    const Card *validate(CardUseStruct &cardUse) const;
    const Card *validateInResponse(ServerPlayer *user) const;
};

class ZhanyiCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE ZhanyiCard();

    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const;
};

class OlMumuCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE OlMumuCard();

    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(CardEffectStruct &effect) const;
};

class OlMumu2Card : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE OlMumu2Card();

    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(CardEffectStruct &effect) const;
};

class OlRendeCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE OlRendeCard();
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const;
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
};

class OlQingjianCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE OlQingjianCard();
    void onUse(Room *room, CardUseStruct &card_use) const;
};

class OlAnxuCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE OlAnxuCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    bool targetsFeasible(const QList<const Player *> &targets, const Player *Self) const;
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const;
};

class OLFenxunCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE OLFenxunCard();
    void onEffect(CardEffectStruct &effect) const;
};




class OLSpPackage : public Package
{
    Q_OBJECT

public:
    OLSpPackage();
};

class JiqiaoCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE JiqiaoCard();
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const;
};

class GusheCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE GusheCard(QString skill_name = "gushe");
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    int pindian(ServerPlayer *from, ServerPlayer *target, const Card *card1, const Card *card2) const;
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const;
private:
    QString skill_name;
};

class GuolunCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE GuolunCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(CardEffectStruct &effect) const;
};

class MubingCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE MubingCard();
    void onUse(Room *, CardUseStruct &) const;
};

class ZiquCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE ZiquCard();
    void onUse(Room *, CardUseStruct &) const;
};

class ManwangCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE ManwangCard();
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const;
};

class JuesiCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE JuesiCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(CardEffectStruct &effect) const;
};

class JianshuCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE JianshuCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    bool targetsFeasible(const QList<const Player *> &targets, const Player *) const;
    void onUse(Room *room, CardUseStruct &card_use) const;
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const;
};

class LizhanCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE LizhanCard();
    bool targetFilter(const QList<const Player *> &, const Player *to_select, const Player *) const;
    void use(Room *room, ServerPlayer *, QList<ServerPlayer *> &targets) const;
};

class WeikuiCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE WeikuiCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(CardEffectStruct &effect) const;
};

class LihunCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE LihunCard();

    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(CardEffectStruct &effect) const;
};










class OLQifuPackage : public Package
{
    Q_OBJECT

public:
    OLQifuPackage();
};

class OLXhccPackage : public Package
{
    Q_OBJECT

public:
    OLXhccPackage();
};

class LiluCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE LiluCard();
    void onUse(Room *room, CardUseStruct &card_use) const;
};

class YujueCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE YujueCard(QString zhihu = "zhihu");
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const;
private:
    QString zhihu;
};

class QujiCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE QujiCard();

    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *) const;
    bool targetsFeasible(const QList<const Player *> &targets, const Player *) const;
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const;
    void onEffect(CardEffectStruct &effect) const;
};

class DingpanCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE DingpanCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *) const;
    void onEffect(CardEffectStruct &effect) const;
};

class DenglouCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE DenglouCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onUse(Room *room, CardUseStruct &card_use) const;
};

class ZengdaoCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE ZengdaoCard();
    void onEffect(CardEffectStruct &effect) const;
};

class ZengdaoRemoveCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE ZengdaoRemoveCard();
    void onUse(Room *room, CardUseStruct &) const;
};

class FenglveCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE FenglveCard();
    void onUse(Room *, CardUseStruct &) const;
};

class MoushiCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE MoushiCard();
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

class TunanCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE TunanCard();
    void onEffect(CardEffectStruct &effect) const;
};

class QuxiCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE QuxiCard();
    bool targetsFeasible(const QList<const Player *> &targets, const Player *) const;
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onUse(Room *room, CardUseStruct &card_use) const;
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const;
};

class YinjuCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE YinjuCard();
    void onEffect(CardEffectStruct &effect) const;
};

class JinChongxinCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE JinChongxinCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(CardEffectStruct &effect) const;
};

class ZaowangCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE ZaowangCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *, const Player *) const;
    void onEffect(CardEffectStruct &effect) const;
};

class JijieCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE JijieCard();
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const;
};

class JinJianheCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE JinJianheCard();

    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *) const;
    void onEffect(CardEffectStruct &effect) const;
};

class ShefuCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE ShefuCard();
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const;
};

class ShefuDialog : public GuhuoDialog
{
    Q_OBJECT

public:
    static ShefuDialog *getInstance(const QString &object);

protected:
    explicit ShefuDialog(const QString &object);
    bool isButtonEnabled(const QString &button_name) const;
};

class BifaCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE BifaCard();

    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const;
};

class SongciCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE SongciCard();

    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(CardEffectStruct &effect) const;
};

class OLLianjiCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE OLLianjiCard();
    void onEffect(CardEffectStruct &effect) const;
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

class JuguanDialog : public QDialog
{
    Q_OBJECT

public:
    static JuguanDialog *getInstance(const QString &object, const QString &card_names);

public slots:
    void popup();
    void selectCard(QAbstractButton *button);

private:
    explicit JuguanDialog(const QString &object, const QString &card_names);

    virtual bool MarkJudge(const QString &button_name) const;
    virtual bool isButtonEnabled(const QString &button_name) const;
    QAbstractButton *createButton(const Card *card);
    QHash<QString, const Card *> map;
    QButtonGroup *group;
    QVBoxLayout *button_layout;
    QString cards;

signals:
    void onButtonClick();
};

class JuguanCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE JuguanCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onUse(Room *room, CardUseStruct &card_use) const;
};

class CixiaoCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE CixiaoCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *) const;
    bool targetsFeasible(const QList<const Player *> &targets, const Player *) const;
    void onUse(Room *room, CardUseStruct &card_use) const;
    void use(Room *, ServerPlayer *, QList<ServerPlayer *> &targets) const;
};

class OLLuanzhanCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE OLLuanzhanCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onUse(Room *room, CardUseStruct &card_use) const;
};


class SecondMansiCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE SecondMansiCard();
    void onUse(Room *room, CardUseStruct &card_use) const;
};

class BushiCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE BushiCard();
    void onUse(Room *room, CardUseStruct &) const;
};

class MidaoCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE MidaoCard();

    void onUse(Room *, CardUseStruct &) const;
};

class SpCanshiCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE SpCanshiCard();
    bool targetFilter(const QList<const Player *> &, const Player *to_select, const Player *Self) const;
    void onUse(Room *room, CardUseStruct &card_use) const;
};

class ShoufuCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE ShoufuCard();
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const;
};

class ShoufuPutCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE ShoufuPutCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *) const;
    void onUse(Room *, CardUseStruct &card_use) const;
};

class GuanxuCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE GuanxuCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(CardEffectStruct &effect) const;
};

class GuanxuChooseCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE GuanxuChooseCard();
    void onUse(Room *, CardUseStruct &) const;
};

class GuanxuDiscardCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE GuanxuDiscardCard();
    void onUse(Room *, CardUseStruct &) const;
};

class NewZhoufuCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE NewZhoufuCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void use(Room *, ServerPlayer *, QList<ServerPlayer *> &targets) const;
};

class TenyearZhoufuCard : public NewZhoufuCard
{
    Q_OBJECT

public:
    Q_INVOKABLE TenyearZhoufuCard();
};

class JianjieCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE JianjieCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *) const;
    bool targetsFeasible(const QList<const Player *> &targets, const Player *) const;
    void onUse(Room *room, CardUseStruct &card_use) const;
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const;
};

class JianjieHuojiCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE JianjieHuojiCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onUse(Room *room, CardUseStruct &card_use) const;
};

class JianjieLianhuanCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE JianjieLianhuanCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    bool targetsFeasible(const QList<const Player *> &targets, const Player *Self) const;
    void onUse(Room *room, CardUseStruct &card_use) const;
};

class JianjieYeyanCard : public SkillCard
{
    Q_OBJECT

public:
    void damage(ServerPlayer *shenzhouyu, ServerPlayer *target, int point) const;
};

class GreatJianjieYeyanCard : public JianjieYeyanCard
{
    Q_OBJECT

public:
    Q_INVOKABLE GreatJianjieYeyanCard();

    bool targetFilter(const QList<const Player *> &targets,const Player *to_select, const Player *Self) const;
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select,const Player *Self, int &maxVotes) const;
    bool targetsFeasible(const QList<const Player *> &targets, const Player *Self) const;
    void onUse(Room *room, CardUseStruct &card_use) const;
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const;
};

class SmallJianjieYeyanCard : public JianjieYeyanCard
{
    Q_OBJECT

public:
    Q_INVOKABLE SmallJianjieYeyanCard();
    bool targetsFeasible(const QList<const Player *> &targets, const Player *Self) const;
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const;
    void onEffect(CardEffectStruct &effect) const;
};

class YinbingCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE YinbingCard();

    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const;
};

class DuanfaCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE DuanfaCard();
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const;
};

class LiushiCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE LiushiCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(CardEffectStruct &effect) const;
};

class LiehouCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE LiehouCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(CardEffectStruct &effect) const;
};

class XiaosiCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE XiaosiCard();

    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(CardEffectStruct &effect) const;
};

class XiaosiUseCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE XiaosiUseCard();

    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    bool targetsFeasible(const QList<const Player *> &targets, const Player *Self) const;
    void onUse(Room *room, CardUseStruct &card_use) const;
};

class AocaiCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE AocaiCard();

    bool targetFixed() const;
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    bool targetsFeasible(const QList<const Player *> &targets, const Player *Self) const;

    const Card *validateInResponse(ServerPlayer *user) const;
    const Card *validate(CardUseStruct &cardUse) const;
};

class DuwuCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE DuwuCard();

    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(CardEffectStruct &effect) const;
};

class YuanhuCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE YuanhuCard();

    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onUse(Room *room, CardUseStruct &card_use) const;
    void onEffect(CardEffectStruct &effect) const;
};

class JianjiCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE JianjiCard();
    void onEffect(CardEffectStruct &effect) const;
};

class ZiyuanCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE ZiyuanCard();
    void onEffect(CardEffectStruct &effect) const;
};

class XingguCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE XingguCard();

    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(CardEffectStruct &effect) const;
};

class NeifaCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE NeifaCard();
    bool targetsFeasible(const QList<const Player *> &targets, const Player *) const;
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *) const;
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const;
};

class YoulongCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE YoulongCard();
    //bool targetFixed() const;
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    bool targetsFeasible(const QList<const Player *> &targets, const Player *Self) const;
    const Card *validate(CardUseStruct &card_use) const;
    const Card *validateInResponse(ServerPlayer *source) const;
};

class YoulongDialog : public GuhuoDialog
{
    Q_OBJECT

public:
    static YoulongDialog *getInstance(const QString &object);

protected:
    explicit YoulongDialog(const QString &object);
    bool isButtonEnabled(const QString &button_name) const;
};

class JinzhiCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE JinzhiCard(QString skill_name = "jinzhi");
    bool targetFixed() const;
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    bool targetsFeasible(const QList<const Player *> &targets, const Player *Self) const;
    const Card *validate(CardUseStruct &card_use) const;
    const Card *validateInResponse(ServerPlayer *source) const;
private:
    QString skill_name;
};

class SecondJinzhiCard : public JinzhiCard
{
    Q_OBJECT

public:
    Q_INVOKABLE SecondJinzhiCard();
};

class XionghuoCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE XionghuoCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(CardEffectStruct &effect) const;
};

class OLZhennanCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE OLZhennanCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    bool targetsFeasible(const QList<const Player *> &targets, const Player *Self) const;
    void onUse(Room *room, CardUseStruct &card_use) const;
};










#endif