#ifndef _SP_H
#define _SP_H

//#include "package.h"
//#include "card.h"
#include "standard.h"
#include "wind.h"

class SPPackage : public Package
{
    Q_OBJECT

public:
    SPPackage();
};

class MiscellaneousPackage : public Package
{
    Q_OBJECT

public:
    MiscellaneousPackage();
};

class SPCardPackage : public Package
{
    Q_OBJECT

public:
    SPCardPackage();
};

class HegemonySPPackage : public Package
{
    Q_OBJECT

public:
    HegemonySPPackage();
};

class XhccTjPackage : public Package
{
    Q_OBJECT

public:
    XhccTjPackage();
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

class SecondYujueCard : public YujueCard
{
    Q_OBJECT

public:
    Q_INVOKABLE SecondYujueCard();
};

class XhccSbPackage : public Package
{
    Q_OBJECT

public:
    XhccSbPackage();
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

class FenglveCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE FenglveCard();
    void onUse(Room *, CardUseStruct &) const;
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

class OLLianjiCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE OLLianjiCard();
    void onEffect(CardEffectStruct &effect) const;
};

class XhccTzPackage : public Package
{
    Q_OBJECT

public:
    XhccTzPackage();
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

class BeizhuCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE BeizhuCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(CardEffectStruct &effect) const;
};

class OLLuanzhanCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE OLLuanzhanCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onUse(Room *room, CardUseStruct &card_use) const;
};

class XhccNsPackage : public Package
{
    Q_OBJECT

public:
    XhccNsPackage();
};

class SecondMansiCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE SecondMansiCard();
    void onUse(Room *room, CardUseStruct &card_use) const;
};





class SPMoonSpear : public Weapon
{
    Q_OBJECT

public:
    Q_INVOKABLE SPMoonSpear(Card::Suit suit = Diamond, int number = 12);
};

class MoonSpear : public Weapon
{
    Q_OBJECT

public:
    Q_INVOKABLE MoonSpear(Card::Suit suit = Diamond, int number = 12);
};

class Yongsi : public TriggerSkill
{
public:
    Yongsi();
    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *yuanshu, QVariant &data) const;

protected:
    virtual int getKingdoms(ServerPlayer *yuanshu) const;
};

class WeidiDialog : public QDialog
{
    Q_OBJECT

public:
    static WeidiDialog *getInstance();

public slots:
    void popup();
    void selectSkill(QAbstractButton *button);

private:
    explicit WeidiDialog();

    QAbstractButton *createSkillButton(const QString &skill_name);
    QButtonGroup *group;
    QVBoxLayout *button_layout;

signals:
    void onButtonClick();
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

class XuejiCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE XuejiCard();

    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const;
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

class QiangwuCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE QiangwuCard();

    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const;
};

class YinbingCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE YinbingCard();

    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const;
};

class XiemuCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE XiemuCard();

    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const;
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

class OLXingwuCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE OLXingwuCard();
    void onEffect(CardEffectStruct &effect) const;
};

class TenyearXingwuCard : public OLXingwuCard
{
    Q_OBJECT

public:
    Q_INVOKABLE TenyearXingwuCard();
};

class ZhoufuCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE ZhoufuCard();

    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const;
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

class XintanCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE XintanCard();

    bool targetFilter(const QList<const Player *> &targets, const Player *, const Player *) const;
    void onEffect(CardEffectStruct &effect) const;
};

class MeibuFilter : public FilterSkill
{
public:
    MeibuFilter(const QString &skill_name);

    bool viewFilter(const Card *to_select) const;

    const Card *viewAs(const Card *originalCard) const;

private:
    QString n;
};

class XionghuoCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE XionghuoCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(CardEffectStruct &effect) const;
};

class LianzhuCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE LianzhuCard(QString lianzhu = "lianzhu");
    void onEffect(CardEffectStruct &effect) const;
private:
    QString lianzhu;
};

class TenyearLianzhuCard : public LianzhuCard
{
    Q_OBJECT
public:
    Q_INVOKABLE TenyearLianzhuCard();
};

class SpCanshiCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE SpCanshiCard();
    bool targetFilter(const QList<const Player *> &, const Player *to_select, const Player *Self) const;
    void onUse(Room *room, CardUseStruct &card_use) const;
};

class FanghunCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE FanghunCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    bool targetsFeasible(const QList<const Player *> &targets, const Player *Self) const;
    const Card *validate(CardUseStruct &card_use) const;
    const Card *validateInResponse(ServerPlayer *player) const;
};

class OLFanghunCard : public FanghunCard
{
    Q_OBJECT

public:
    Q_INVOKABLE OLFanghunCard();
};

class MobileFanghunCard : public FanghunCard
{
    Q_OBJECT

public:
    Q_INVOKABLE MobileFanghunCard();
};

class TenyearFanghunCard : public FanghunCard
{
    Q_OBJECT

public:
    Q_INVOKABLE TenyearFanghunCard();
};

class MobileXushenCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE MobileXushenCard();
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const;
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

class ShanjiaCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE ShanjiaCard(QString shanjia = "shanjia");
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onUse(Room *room, CardUseStruct &card_use) const;
private:
    QString shanjia;
};

class OLShanjiaCard : public ShanjiaCard
{
    Q_OBJECT
public:
    Q_INVOKABLE OLShanjiaCard();
};

class YingshiCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE YingshiCard();
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const;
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

#endif
