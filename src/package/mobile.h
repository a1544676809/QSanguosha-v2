#ifndef mobile_PACKAGE_H
#define mobile_PACKAGE_H

#include "package.h"
#include "card.h"

class mobilePackage : public Package
{
    Q_OBJECT

public:
    mobilePackage();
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

class PingcaiCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE PingcaiCard();
    bool isOK(Room *room, const QString &name) const;
    bool shuijingJudge(Room *room) const;
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const;
};

class BaiyiCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE BaiyiCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    bool targetsFeasible(const QList<const Player *> &targets, const Player *) const;
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const;
};

class JinglveCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE JinglveCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(CardEffectStruct &effect) const;
};

class mobileStarPackage : public Package
{
    Q_OBJECT

public:
    mobileStarPackage();
};

class XingZhilveCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE XingZhilveCard();
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const;
};

class XingZhilveSlashCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE XingZhilveSlashCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onUse(Room *room, CardUseStruct &card_use) const;
};

class XingZhiyanCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE XingZhiyanCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    bool targetsFeasible(const QList<const Player *> &targets, const Player *Self) const;
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const;
};

class XingJinfanCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE XingJinfanCard();
    void use(Room *, ServerPlayer *source, QList<ServerPlayer *> &) const;
};

class mobileSpPackage : public Package
{
    Q_OBJECT

public:
    mobileSpPackage();
};

class ZhoufuCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE ZhoufuCard();

    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const;
};

class XuejiCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE XuejiCard();

    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const;
};

class MobileShanxiCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE MobileShanxiCard();
    void onEffect(CardEffectStruct &effect) const;
};

class LuanzhanCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE LuanzhanCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onUse(Room *room, CardUseStruct &card_use) const;
};

class QiangwuCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE QiangwuCard();

    void use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const;
};

class FumanCard : public SkillCard
{
    Q_OBJECT
public:
    Q_INVOKABLE FumanCard();
    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(CardEffectStruct &effect) const;
};









#endif