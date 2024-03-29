#include "sp8.h"
#include "settings.h"
//#include "skill.h"
//#include "standard.h"
//#include "client.h"
#include "clientplayer.h"
#include "clientstruct.h"
#include "engine.h"
#include "maneuvering.h"
#include "wrapped-card.h"
#include "room.h"
#include "roomthread.h"
#include "json.h"
#include "wind.h"

class MYJincui : public TriggerSkill
{
public:
    MYJincui() : TriggerSkill("myjincui")
    {
        events << GameStart << EventPhaseStart;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (event == GameStart) {
            if (player->getHandcardNum() >= 7) return false;
            room->sendCompulsoryTriggerLog(player, this);
            player->drawCards(7 - player->getHandcardNum(), objectName());
        } else {
            if (player->getPhase() != Player::Start) return false;
            int seven = 0, maxhp = player->getMaxHp();
            QList<int> drawpile = room->getDrawPile();
            foreach (int id, drawpile) {
                if (room->getCard(id)->getNumber() == 7)
                    seven++;
                if (seven >= maxhp)
                    break;
            }
            seven = qMax(1, seven);

            LogMessage log;
            log.type = "#MYJincuiHp";
            log.from = player;
            log.arg = objectName();
            log.arg2 = QString::number(seven);
            room->sendLog(log);
            room->notifySkillInvoked(player, objectName());
            player->peiyin(this);

            room->setPlayerProperty(player, "hp", seven);

            int hp = player->getHp();
            if (hp <= 0) return false;

            QList<int> guanxing = room->getNCards(hp);

            log.type = "$ViewDrawPile";
            log.card_str = ListI2S(guanxing).join("+");
            room->sendLog(log, player);

            room->askForGuanxing(player, guanxing);
        }
        return false;
    }
};

class Qingshi : public TriggerSkill
{
public:
    Qingshi() : TriggerSkill("qingshi")
    {
        events << CardUsed << CardResponded;
        waked_skills = "#qingshi";
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->getPhase() != Player::Play || player->getMark("qingshiWuxiao-Clear") > 0) return false;

        QList<ServerPlayer *> targets;
        const Card *c = NULL;

        if (event == CardUsed) {
            CardUseStruct use = data.value<CardUseStruct>();
            c = use.card;
            targets = use.to;
        } else {
            CardResponseStruct res = data.value<CardResponseStruct>();
            if (!res.m_isUse) return false;
            c = res.m_card;
        }
        if (!c || c->isKindOf("SkillCard")) return false;

        QString name = c->objectName();
        if (c->isKindOf("Slash"))
            name = "slash";
        if (player->getMark("qingshiUsed_" + name + "-Clear") > 0) return false;

        QList<const Card *> handcards = player->getHandcards();
        bool same = false;
        foreach (const Card *card, handcards) {
            if (card->sameNameWith(c)) {
                same = true;
                break;
            }
        }
        if (!same) return false;

        QStringList choices;
        if (!targets.isEmpty())
            choices << "damage=" + c->objectName();
        choices << "draw";
        if (player->getHp() > 0)
            choices << "selfdraw";
        choices << "cancel";

        QString choice = room->askForChoice(player, objectName(), choices.join("+"), data);
        if (choice == "cancel") return false;

        LogMessage log;
        log.type = "#InvokeSkill";
        log.from = player;
        log.arg = objectName();
        room->sendLog(log);
        room->notifySkillInvoked(player, objectName());
        player->peiyin(this);
        room->addPlayerMark(player, "qingshiUsed_" + name + "-Clear");

        if (choice.startsWith("damage")) {
            ServerPlayer *t = room->askForPlayerChosen(player, targets, objectName(), "@qingshi-damage");
            room->doAnimate(1, player->objectName(), t->objectName());
            log.type = "#QingshiDamage";
            log.to << t;
            log.arg = c->objectName();
            room->sendLog(log);
            room->setCardFlag(c, "QingshiDamage_" + t->objectName());
        } else if (choice == "draw") {
            targets = room->askForPlayersChosen(player, room->getOtherPlayers(player), objectName(), 1, 9999, "@qingshi-draw");
            foreach (ServerPlayer *p, targets)
                room->doAnimate(1, player->objectName(), p->objectName());
            room->drawCards(targets, 1, objectName());
        } else {
            player->drawCards(3, objectName());
            room->setPlayerMark(player, "qingshiWuxiao-Clear", 1);
        }
        return false;
    }
};

class QingshiDamage : public TriggerSkill
{
public:
    QingshiDamage() : TriggerSkill("#qingshi")
    {
        events << ConfirmDamage;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent, Room *, ServerPlayer *, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (!damage.card || !damage.to || !damage.card->hasFlag("QingshiDamage_" + damage.to->objectName())) return false;
        damage.damage++;
        data = QVariant::fromValue(damage);
        return false;
    }
};

ZhizheCard::ZhizheCard()
{
    will_throw = false;
    target_fixed = true;
    handling_method = Card::MethodNone;
}

void ZhizheCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    room->removePlayerMark(source, "@zhizheMark");
    room->doSuperLightbox(source, "zhizhe");

    const Card *c = Sanguosha->getEngineCard(subcards.first());
    int id = -1;

    if (c->isKindOf("Suijiyingbian"))
        id = source->getDerivativeCard("_zhizhe_suijiyingbian", Player::PlaceTable);
    else if (c->isKindOf("BasicCard"))
        id = source->getDerivativeCard("_zhizhe_basic", Player::PlaceTable);
    else if (c->isKindOf("TrickCard") && !c->isKindOf("Suijiyingbian"))
        id = source->getDerivativeCard("_zhizhe_trick", Player::PlaceTable);
    else if (c->isKindOf("Weapon"))
        id = source->getDerivativeCard("_zhizhe_weapon", Player::PlaceTable);
    else if (c->isKindOf("Armor"))
        id = source->getDerivativeCard("_zhizhe_armor", Player::PlaceTable);
    else if (c->isKindOf("DefensiveHorse"))
        id = source->getDerivativeCard("_zhizhe_defensivehorse", Player::PlaceTable);
    else if (c->isKindOf("OffensiveHorse"))
        id = source->getDerivativeCard("_zhizhe_offensivehorse", Player::PlaceTable);
    else if (c->isKindOf("Treasure"))
        id = source->getDerivativeCard("_zhizhe_treasure", Player::PlaceTable);
    if (id < 0) return;

    QVariantList zhizhes = source->tag["ZhizheIds"].toList();
    if (!zhizhes.contains(QVariant(id))) {
        zhizhes << id;
        source->tag["ZhizheIds"] = zhizhes;
    }

    QStringList info;
    info << c->objectName() << c->getSuitString() << QString::number(c->getNumber());
    room->setTag("ZhizheFilter_" + QString::number(id), info.join("+"));

    foreach (ServerPlayer *p, room->getAllPlayers(true))
        room->acquireSkill(p, "#zhizhe");

    CardMoveReason reason(CardMoveReason::S_REASON_EXCLUSIVE, source->objectName());
    CardsMoveStruct move(id, NULL, source, Player::PlaceTable, Player::PlaceHand, reason);
    room->moveCardsAtomic(move, true);
}

class ZhizheVS : public OneCardViewAsSkill
{
public:
    ZhizheVS() : OneCardViewAsSkill("zhizhe")
    {
    }

    bool viewFilter(const Card *to_select) const
    {
        const Card *c = Sanguosha->getEngineCard(to_select->getEffectiveId());
        return !to_select->isEquipped() && !c->isKindOf("Suijiyingbian");
    }

    const Card *viewAs(const Card *originalCard) const
    {
        ZhizheCard *c = new ZhizheCard;
        c->addSubcard(originalCard);
        return c;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->isKongcheng() && player->getMark("@zhizheMark") > 0;
    }
};

class Zhizhe : public TriggerSkill
{
public:
    Zhizhe() : TriggerSkill("zhizhe")
    {
        events << CardsMoveOneTime;
        view_as_skill = new ZhizheVS;
        frequency = Limited;
        limit_mark = "@zhizheMark";
        waked_skills = "#zhizhe-revived,#zhizhe-limit";
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        QList<int> zhizhes = ListV2I(player->tag["ZhizheIds"].toList());
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (move.to_place != Player::DiscardPile) return false;
        if (move.reason.m_reason != CardMoveReason::S_REASON_USE && move.reason.m_reason != CardMoveReason::S_REASON_LETUSE &&
                move.reason.m_reason != CardMoveReason::S_REASON_RESPONSE) return false;
        if (move.from != player && move.reason.m_playerId != player->objectName()) return false;

        foreach (int id, move.card_ids) {
            if (player->isDead()) break;
            if (!zhizhes.contains(id) || Sanguosha->getEngineCard(id)->getSubtype() != "zhizhe_card") continue;
            const Card *c = room->getCard(id);
            if (!room->CardInPlace(c, Player::DiscardPile)) continue;
            room->sendCompulsoryTriggerLog(player, this);
            player->obtainCard(c);

            room->setPlayerMark(player, "zhizheLimit_" + QString::number(id) + "_-Clear", 1);
            //room->setPlayerCardLimitation(player, "use,response", QString::number(id), true); 别人的回合使用或打出这张牌，要到自己回合结束才清除limit
        }
        return false;
    }
};

class ZhizheRevived : public TriggerSkill
{
public:
    ZhizheRevived() : TriggerSkill("#zhizhe-revived")
    {
        events << Revived;
        frequency = Limited;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        room->acquireSkill(player, "#zhizhe");
        return false;
    }
};

class ZhizheLimit : public CardLimitSkill
{
public:
    ZhizheLimit() : CardLimitSkill("#zhizhe-limit")
    {
        frequency = Limited;
    }

    QString limitIds(const Player *target, bool need_break) const
    {
        QStringList limits;
        foreach (QString mark, target->getMarkNames()) {
            if (!mark.startsWith("zhizheLimit_") || !mark.endsWith("-Clear") || target->getMark(mark) <= 0) continue;
            QStringList marks = mark.split("_");
            if (marks.length() != 3) continue;
            limits << marks.at(1);
            if (need_break) break;
        }
        return limits.join(",");
    }

    QString limitList(const Player *) const
    {
        return "use,response";
    }

    QString limitPattern(const Player *target) const
    {
        QString limit = limitIds(target, false);
        if (!limit.isEmpty()) return limit;
        return QString();
    }
};

class ZhizheFilter : public FilterSkill
{
public:
    ZhizheFilter() : FilterSkill("#zhizhe")
    {
    }

    bool viewFilter(const Card *to_select) const
    {
        Room *room = Sanguosha->currentRoom();
        int id = to_select->getEffectiveId();
        if (room->getCardPlace(id) != Player::PlaceHand && room->getCardPlace(id) != Player::PlaceEquip) return false;
        QString info = room->getTag("ZhizheFilter_" + QString::number(id)).toString();
        if (info.isEmpty() || info.split("+").length() != 3) return false;
        ServerPlayer *p = room->getCardOwner(id);
        if (!p) return false;
        return true;
    }

    const Card *viewAs(const Card *originalCard) const
    {
        Room *room = Sanguosha->currentRoom();
        int id = originalCard->getEffectiveId();
        if (room->getCardPlace(id) != Player::PlaceHand && room->getCardPlace(id) != Player::PlaceEquip) return originalCard;
        QString info = room->getTag("ZhizheFilter_" + QString::number(id)).toString();
        if (info.isEmpty() || info.split("+").length() != 3) return originalCard;
        ServerPlayer *p = room->getCardOwner(id);
        if (!p) return originalCard;

        QStringList infos = info.split("+");
        QString name = infos.first();

        const Horse *horse = Sanguosha->findChild<const Horse *>(name);
        if (horse) {
            if (horse->isKindOf("OffensiveHorse")) {
                OffensiveHorse *c = new OffensiveHorse(getSuit(infos.at(1)), infos.last().toInt());
                c->setSkillName("zhizhe");
                c->setObjectName(name);
                WrappedCard *card = Sanguosha->getWrappedCard(originalCard->getId());
                card->takeOver(c);
                return card;
            } else if (horse->isKindOf("DefensiveHorse")) {
                DefensiveHorse *c = new DefensiveHorse(getSuit(infos.at(1)), infos.last().toInt());
                c->setSkillName("zhizhe");
                c->setObjectName(name);
                WrappedCard *card = Sanguosha->getWrappedCard(originalCard->getId());
                card->takeOver(c);
                return card;
            }
        } else {
            Card *c = Sanguosha->cloneCard(name, getSuit(infos.at(1)), infos.last().toInt());
            if (!c) return originalCard;
            c->setSkillName("zhizhe");
            WrappedCard *card = Sanguosha->getWrappedCard(originalCard->getId());
            card->takeOver(c);
            return card;
        }

        return originalCard;
    }

    Card::Suit getSuit(const QString &str) const
    {
        if (str == "spade")
            return Card::Spade;
        if (str == "heart")
            return Card::Heart;
        if (str == "diamond")
            return Card::Diamond;
        if (str == "club")
            return Card::Club;
        if (str == "no_suit_black")
            return Card::NoSuitBlack;
        if (str == "no_suit_red")
            return Card::NoSuitRed;
        return Card::NoSuit;
    }
};

SP8Package::SP8Package()
    : Package("sp8")
{
    General *wumiao_zhugeliang = new General(this, "wumiao_zhugeliang", "shu", 7);
    wumiao_zhugeliang->setStartHp(4);
    wumiao_zhugeliang->addSkill(new MYJincui);
    wumiao_zhugeliang->addSkill(new Qingshi);
    wumiao_zhugeliang->addSkill(new QingshiDamage);
    wumiao_zhugeliang->addSkill(new Zhizhe);
    wumiao_zhugeliang->addSkill(new ZhizheRevived);
    wumiao_zhugeliang->addSkill(new ZhizheLimit);

    addMetaObject<ZhizheCard>();

    skills << new ZhizheFilter;
}

ADD_PACKAGE(SP8)

class TenyearXushen : public TriggerSkill
{
public:
    TenyearXushen() : TriggerSkill("tenyearxushen")
    {
        events << QuitDying;
        frequency = Limited;
        limit_mark = "@tenyearxushenMark";
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (player->getMark("@tenyearxushenMark") <= 0) return false;
        ServerPlayer *saver = player->getSaver();
        if (!saver || saver == player) return false;
        bool guansuo = false;
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->getGeneralName().contains("guansuo") || p->getGeneral2Name().contains("guansuo")) {
                guansuo = true;
                break;
            }
        }
        if (guansuo) return false;

        if (!player->askForSkillInvoke(objectName(), QVariant::fromValue(saver))) return false;
        room->broadcastSkillInvoke(objectName());
        room->doSuperLightbox(player, "tenyearxushen");
        room->removePlayerMark(player, "@tenyearxushenMark");
        if (saver->askForSkillInvoke("tenyearxushenChange", "guansuo"))
            room->changeHero(saver, "tenyear_guansuo", false, false);
        saver->drawCards(3, objectName());
        room->recover(player, RecoverStruct("tenyearxushen", player));
        if (!player->hasSkill("tenyearzhennan", true))
            room->handleAcquireDetachSkills(player, "tenyearzhennan");
        return false;
    }
};

class TenyearZhennan : public TriggerSkill
{
public:
    TenyearZhennan() : TriggerSkill("tenyearzhennan")
    {
        events << TargetConfirmed;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("TrickCard") || !use.to.contains(player)) return false;
        if (use.to.length() <= 1) return false;
        ServerPlayer *target = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@tenyearzhennan-invoke", true, true);
        if (!target) return false;
        room->broadcastSkillInvoke(objectName());
        room->damage(DamageStruct(objectName(), player, target));
        return false;
    }
};

class SecondWuniang : public TriggerSkill
{
public:
    SecondWuniang() : TriggerSkill("secondwuniang")
    {
        events << CardUsed << CardResponded;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        const Card *card;
        if (triggerEvent == CardUsed) card = data.value<CardUseStruct>().card;
        else card = data.value<CardResponseStruct>().m_card;
        if (!card || !card->isKindOf("Slash")) return false;
        QList<ServerPlayer *> players;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (!p->isNude())
                players << p;
        }
        if (players.isEmpty()) return false;
        ServerPlayer *target = room->askForPlayerChosen(player, players, objectName(), "@wuniang-invoke", true, true);
        if (!target) return false;
        room->broadcastSkillInvoke(objectName());
        if (target->isNude()) return false;
        int id = room->askForCardChosen(player, target, "he", objectName());
        room->obtainCard(player, id, false);
        if (target->isAlive()) target->drawCards(1, objectName());
        if (!player->tag["secondxushen_used"].toBool()) return false;
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->getGeneralName().contains("guansuo") || p->getGeneral2Name().contains("guansuo"))
                p->drawCards(1, objectName());
        }
        return false;
    }
};

class SecondXushen : public TriggerSkill
{
public:
    SecondXushen() : TriggerSkill("secondxushen")
    {
        events << Dying;
        frequency = Limited;
        limit_mark = "@secondxushenMark";
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DyingStruct dying = data.value<DyingStruct>();
        if (player != dying.who || player->getMark("@secondxushenMark") <= 0) return false;
        if (!player->askForSkillInvoke(this)) return false;
        player->tag["secondxushen_used"] = true;
        room->broadcastSkillInvoke(objectName());
        room->doSuperLightbox(player, "secondxushen");
        room->removePlayerMark(player, "@secondxushenMark");
        room->recover(player, RecoverStruct("secondxushen", player));
        if (player->isDead()) return false;
        room->acquireSkill(player, "secondzhennan");
        if (player->isDead()) return false;
        bool guansuo = false;
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->getGeneralName().contains("guansuo") || p->getGeneral2Name().contains("guansuo")) {
                guansuo = true;
                break;
            }
        }
        if (guansuo) return false;
        ServerPlayer *target = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@secondxushen-invoke", true);
        if (!target) return false;
        room->doAnimate(1, player->objectName(), target->objectName());
        if (target->askForSkillInvoke("tenyearxushenChange", "guansuo"))
            room->changeHero(target, "tenyear_guansuo", false, false);
        target->drawCards(3, objectName());
        return false;
    }
};

class SecondZhennan : public TriggerSkill
{
public:
    SecondZhennan() : TriggerSkill("secondzhennan")
    {
        events << TargetSpecified;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isNDTrick()||use.to.length() <= 1) return false;
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->isDead() || !p->hasSkill(this)) continue;
            ServerPlayer *target = room->askForPlayerChosen(p, room->getOtherPlayers(p), objectName(), "@tenyearzhennan-invoke", true, true);
            if (!target) return false;
            room->broadcastSkillInvoke(objectName());
            room->damage(DamageStruct(objectName(), p, target));
        }
        return false;
    }
};

class TenyearFuhan : public PhaseChangeSkill
{
public:
    TenyearFuhan() : PhaseChangeSkill("tenyearfuhan")
    {
        frequency = Limited;
        limit_mark = "@tenyearfuhanMark";
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::RoundStart || player->getMark("@tenyearfuhanMark") <= 0 ||
                player->getMark("&meiying") <= 0) return false;
        if (!player->askForSkillInvoke(this)) return false;
        room->broadcastSkillInvoke(objectName());
        room->doSuperLightbox(player, "tenyearfuhan");
        room->removePlayerMark(player, "@tenyearfuhanMark");
        int mark = player->getMark("&meiying");
        player->loseAllMarks("&meiying");
        player->drawCards(mark, objectName());

        if (!player->askForSkillInvoke("tenyearfuhan", QString("getskill"), false)) {
            if (!player->isLowestHpPlayer()) return false;
            room->recover(player, RecoverStruct("tenyearfuhan", player));
            return false;
        }

        QStringList all_shus = Sanguosha->getLimitedGeneralNames("shu");
        foreach (QString shu, all_shus) {
            const General *g = Sanguosha->getGeneral(shu);
            if (!g || g->getVisibleSkillList().isEmpty())
                all_shus.removeOne(shu);
        }
        if (all_shus.isEmpty()) return false;

        int n = room->alivePlayerCount();
        n = qMax(n, 4);
        QStringList shus;
        for (int i = 1; i <= n; i++) {
            if (all_shus.isEmpty()) break;
            QString name = all_shus.at((qrand() % all_shus.length()));
            shus << name;
            all_shus.removeOne(name);
        }
        if (shus.isEmpty()) return false;

        for (int i = 1; i <= 2; i++) {
            if (shus.isEmpty() || player->isDead()) break;

            QString shu_general = room->askForGeneral(player, shus);
            const General *g = Sanguosha->getGeneral(shu_general);
            if (!g) {
                shus.removeOne(shu_general);
                continue;
            }
            QList<const Skill *> sks = g->getVisibleSkillList();
            if (sks.isEmpty()) {
                shus.removeOne(shu_general);
                continue;
            }
            QStringList sk_names;
            foreach (const Skill *sk, sks) {
                if (sk_names.contains(sk->objectName()) || player->hasSkill(sk, true)) continue;
                if (sk->isLimitedSkill() || sk->isLordSkill() || sk->getFrequency() == Skill::Wake) continue;
                sk_names << sk->objectName();
            }
            if (sk_names.isEmpty()) {
                shus.removeOne(shu_general);
                continue;
            }
            QString sk = room->askForChoice(player, objectName(), sk_names.join("+"));
            sk_names.removeOne(sk);
            if (sk_names.isEmpty())
                shus.removeOne(shu_general);

            room->acquireSkill(player, sk);
            if (i == 1) {
                if (!player->askForSkillInvoke("tenyearfuhan", QString("continue"), false))
                    break;
            }
        }

        if (!player->isLowestHpPlayer()) return false;
        room->recover(player, RecoverStruct("tenyearfuhan", player));
        return false;
    }
};

class TenyearZhengnan : public TriggerSkill
{
public:
    TenyearZhengnan() : TriggerSkill("tenyearzhengnan")
    {
        events << Dying;
        frequency = Frequent;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *guansuo, QVariant &data) const
    {
        DyingStruct dying = data.value<DyingStruct>();
        QStringList names = guansuo->property("tenyearzhengnan_names").toStringList();
        if (names.contains(dying.who->objectName())) return false;
        if (!guansuo->askForSkillInvoke(this)) return false;
        room->broadcastSkillInvoke(objectName());
        names << dying.who->objectName();
        room->setPlayerProperty(guansuo, "tenyearzhengnan_names", names);
        room->recover(guansuo, RecoverStruct("tenyearzhengnan", guansuo));
        guansuo->drawCards(1, objectName());
        QStringList choices;
        if (!guansuo->hasSkill("tenyearwusheng", true)) choices << "wusheng";
        if (!guansuo->hasSkill("tenyeardangxian", true)) choices << "dangxian";
        if (!guansuo->hasSkill("tenyearzhiman", true)) choices << "zhiman";
        if (choices.isEmpty())
            guansuo->drawCards(3, objectName());
        else {
            QString choice = room->askForChoice(guansuo, "tenyearzhengnan", choices.join("+"), QVariant());
            if (!guansuo->hasSkill("tenyear" + choice, true))
                room->handleAcquireDetachSkills(guansuo, "tenyear" + choice);
        }
        return false;
    }
};

class TenyearZhenyiVS : public OneCardViewAsSkill
{
public:
    TenyearZhenyiVS() : OneCardViewAsSkill("tenyearzhenyi")
    {
        filter_pattern = ".|.|.|hand";
        response_or_use = true;
    }

    bool isEnabledAtPlay(const Player *) const
    {
        return false;
    }

    bool isEnabledAtResponse(const Player *player, const QString &pattern) const
    {
        return pattern.contains("peach") && !player->hasFlag("Global_PreventPeach")
			&& player->getMark("@flhoutu") > 0 && !player->hasFlag("CurrentPlayer");
    }

    const Card *viewAs(const Card *originalCard) const
    {
        Peach *peach = new Peach(originalCard->getSuit(), originalCard->getNumber());
        peach->addSubcard(originalCard->getId());
        peach->setSkillName(objectName());
        return peach;
    }
};

class TenyearZhenyi : public TriggerSkill
{
public:
    TenyearZhenyi() : TriggerSkill("tenyearzhenyi")
    {
        events << AskForRetrial << DamageCaused << Damaged << PreCardUsed;
        view_as_skill = new TenyearZhenyiVS;
    }

    int getPriority(TriggerEvent triggerEvent) const
    {
        if (triggerEvent == PreCardUsed) return 5;
        return TriggerSkill::getPriority(triggerEvent);
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == DamageCaused) {
            if (player->getMark("@flyuqing") > 0) {
                player->tag["flyuqing_tenyear"] = data;
                DamageStruct damage = data.value<DamageStruct>();
                bool invoke = player->askForSkillInvoke(this, QString("flyuqing:%1").arg(damage.to->objectName()));
                player->tag.remove("flyuqing_tenyear");
                if (!invoke) return false;
                room->broadcastSkillInvoke(objectName());
                player->loseMark("@flyuqing");
                ++damage.damage;
                data = QVariant::fromValue(damage);
            }
        } else if (event == AskForRetrial) {
            JudgeStruct *judge = data.value<JudgeStruct *>();
            if (player->getMark("@flziwei") > 0) {
                player->tag["flziwei_tenyear"] = data;
                bool invoke = player->askForSkillInvoke("tenyearzhenyi", QString("flziwei:%1").arg(judge->who->objectName()));
                player->tag.remove("flziwei_tenyear");
                if (!invoke) return false;
                room->broadcastSkillInvoke(objectName());
                player->loseMark("@flziwei");
                QString choice = room->askForChoice(player, "zhenyi", "spade+heart", data);

                WrappedCard *new_card = Sanguosha->getWrappedCard(judge->card->getId());
                new_card->setSkillName("tenyearzhenyi");
                new_card->setNumber(5);
                new_card->setModified(true);
                new_card->deleteLater();

                if (choice == "spade")
                    new_card->setSuit(Card::Spade);
                else
                    new_card->setSuit(Card::Heart);

                LogMessage log;
                log.type = "#ZhenyiRetrial";
                log.from = player;
                log.to << judge->who;
                log.arg2 = QString::number(5);
                log.arg = new_card->getSuitString();
                room->sendLog(log);
                room->broadcastUpdateCard(room->getAllPlayers(true), judge->card->getId(), new_card);
                judge->updateResult();
            }
        } else if (event == PreCardUsed) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->getSkillName() != objectName()) return false;
            player->loseMark("@flhoutu");
        } else {
            DamageStruct damage = data.value<DamageStruct>();
            if (damage.nature == DamageStruct::Normal) return false;
            if (player->getMark("@flgouchen") <= 0 || !player->askForSkillInvoke("zhenyi", QString("flgouchen"))) return false;
            room->broadcastSkillInvoke(objectName());
            player->loseMark("@flgouchen");

            QList<int> basic, equip, trick;
            foreach (int id, room->getDrawPile()) {
                const Card *c = room->getCard(id);
                if (c->isKindOf("BasicCard"))
                    basic << id;
                else if (c->isKindOf("EquipCard"))
                    equip << id;
                else if (c->isKindOf("TrickCard"))
                    trick << id;
            }

            DummyCard *dummy = new DummyCard;
            if (!basic.isEmpty())
                dummy->addSubcard(basic.at(qrand() % basic.length()));
            if (!equip.isEmpty())
                dummy->addSubcard(equip.at(qrand() % equip.length()));
            if (!trick.isEmpty())
                dummy->addSubcard(trick.at(qrand() % trick.length()));

            if (dummy->subcardsLength() > 0)
                room->obtainCard(player, dummy, false);
            delete dummy;
        }
        return false;
    }
};

ZhukouCard::ZhukouCard()
{
}

bool ZhukouCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.length() < 2 && to_select != Self;
}

bool ZhukouCard::targetsFeasible(const QList<const Player *> &targets, const Player *) const
{
    return targets.length() == 2;
}

void ZhukouCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const
{
    foreach (ServerPlayer *target, targets) {
        if (target->isAlive())
            room->cardEffect(this, source, target);
    }
}

void ZhukouCard::onEffect(CardEffectStruct &effect) const
{
    Room *room = effect.to->getRoom();
    room->damage(DamageStruct("zhukou", effect.from->isAlive() ? effect.from : NULL, effect.to, 1));
}

class ZhukouVS : public ZeroCardViewAsSkill
{
public:
    ZhukouVS() : ZeroCardViewAsSkill("zhukou")
    {
        response_pattern = "@@zhukou";
    }

    const Card *viewAs() const
    {
        return new ZhukouCard;
    }
};

class Zhukou : public PhaseChangeSkill
{
public:
    Zhukou() : PhaseChangeSkill("zhukou")
    {
        view_as_skill = new ZhukouVS;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Finish || player->getMark("damage_point_round") > 0) return false;
        if (room->alivePlayerCount() < 3) return false;
        room->askForUseCard(player, "@@zhukou", "@zhukou");
        return false;
    }
};

class ZhukouDamage : public TriggerSkill
{
public:
    ZhukouDamage() : TriggerSkill("#zhukou")
    {
        events << Damage;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (!room->hasCurrent() || !player->hasSkill("zhukou")) return false;
        ServerPlayer *current = room->getCurrent();
        if (current->getPhase() != Player::Play) return false;
        bool first = player->getMark("zhukou-PlayClear") == 0;
        room->addPlayerMark(player, "zhukou-PlayClear");
        if (!first) return false;
        int used = player->getMark("jingce");
        if (!player->askForSkillInvoke("zhukou", "zhukou_draw:" + QString::number(used))) return false;
        room->broadcastSkillInvoke("zhukou");
        player->drawCards(used, "zhukou");
        return false;
    }
};

class Mengqing : public PhaseChangeSkill
{
public:
    Mengqing() : PhaseChangeSkill("mengqing")
    {
        frequency = Wake;
        waked_skills = "yuyun";
    }

    bool canWake(TriggerEvent, ServerPlayer *player, QVariant &, Room *room) const
    {
        if (player->getPhase() != Player::Start || player->getMark("mengqing") > 0) return false;
        if (player->canWake("mengqing")) return true;
        int wounded = 0;
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            if (p->isWounded())
                wounded++;
        }
        return wounded > player->getHp();
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        room->sendCompulsoryTriggerLog(player, this);
        room->doSuperLightbox(player, "mengqing");
        room->setPlayerMark(player, "mengqing", 1);
        if (room->changeMaxHpForAwakenSkill(player, 3, objectName())) {
            int recover = qMin(3, player->getMaxHp() - player->getHp());
            room->recover(player, RecoverStruct(player, NULL, recover, "mengqing"));
            if (player->isDead()) return false;
            room->handleAcquireDetachSkills(player, "-zhukou|yuyun");
        }
        return false;
    }
};

class Yuyun : public PhaseChangeSkill
{
public:
    Yuyun() : PhaseChangeSkill("yuyun")
    {
        frequency = Compulsory;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Play) return false;
        QString choice = room->askForChoice(player, objectName(), "hp+maxhp");
        if (choice == "hp")
            room->loseHp(HpLostStruct(player, 1, objectName(), player));
        else if (choice == "maxhp" && player->getMaxHp() > 1)
            room->loseMaxHp(player, 1, objectName());

        if (player->isDead()) return false;

        int max = player->getLostHp() + 1;
        QStringList chosen, has_chosen;

        for (int i = 1; i <= max; i++) {
            if (player->isDead()) return false;
            QStringList choices;
            if (!chosen.contains("draw"))
                choices << "draw";
            if (!chosen.contains("damage"))
                choices << "damage";
            if (!chosen.contains("maxcard"))
                choices << "maxcard";

            if (!chosen.contains("obtain")) {
                foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                    if (!p->isAllNude()) {
                        choices << "obtain";
                        break;
                    }
                }
            }

            if (!chosen.contains("drawmaxhp"))
                choices << "drawmaxhp";

            if (i > 1)
                choices << "cancel";

            choice = room->askForChoice(player, objectName(), choices.join("+"), QVariant(), has_chosen.join("+"));
            if (choice == "cancel") break;
            chosen.append(choice);
            has_chosen.append(choice);
        }

        foreach (QString cho, chosen) {
            if (player->isDead()) return false;
            if (cho == "draw")
                player->drawCards(2, objectName());
            else if (cho == "damage") {
                ServerPlayer *t = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@yuyun-damage");
                room->doAnimate(1, player->objectName(), t->objectName());
                room->damage(DamageStruct("yuyun", player, t));
                room->addPlayerMark(player, "yuyun_from-Clear");
                room->addPlayerMark(t, "yuyun_to-Clear");
            } else if (cho == "maxcard")
                room->addMaxCards(player, 999999);
            else if (cho == "obtain") {
                QList<ServerPlayer *> targets;
                foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                    if (!p->isAllNude())
                        targets << p;
                }
                if (targets.isEmpty()) continue;
                ServerPlayer *t = room->askForPlayerChosen(player, targets, "yuyun_obtain", "@yuyun-obtain");
                room->doAnimate(1, player->objectName(), t->objectName());
                int id = room->askForCardChosen(player, t, "hej", objectName());
                room->obtainCard(player, id, false);
            } else if (cho == "drawmaxhp") {
                ServerPlayer *t = room->askForPlayerChosen(player, room->getOtherPlayers(player), "yuyun_drawmaxhp", "@yuyun-drawmaxhp");
                room->doAnimate(1, player->objectName(), t->objectName());
                int num = qMin(5, t->getMaxHp() - t->getHandcardNum());
                if (num > 0)
                    t->drawCards(num, objectName());
            }
        }
        return false;
    }
};

class YuyunTargetMod : public TargetModSkill
{
public:
    YuyunTargetMod() : TargetModSkill("#yuyun-target")
    {
    }

    int getResidueNum(const Player *from, const Card *, const Player *to) const
    {
        if (from->getMark("yuyun_from-Clear") > 0 && to && to->getMark("yuyun_to-Clear") > 0)
            return 1000;
        else
            return 0;
    }

    int getDistanceLimit(const Player *from, const Card *, const Player *to) const
    {
        if (from->getMark("yuyun_from-Clear") > 0 && to && to->getMark("yuyun_to-Clear") > 0)
            return 1000;
        else
            return 0;
    }
};

class Tianren : public TriggerSkill
{
public:
    Tianren() : TriggerSkill("tianren")
    {
        events << CardsMoveOneTime << MarkChanged << MaxHpChanged;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == CardsMoveOneTime) {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.to_place != Player::DiscardPile) return false;
            if (move.reason.m_reason == CardMoveReason::S_REASON_USE || move.reason.m_reason == CardMoveReason::S_REASON_LETUSE) return false;
            int n = 0;
            foreach (int id, move.card_ids) {
                const Card *c = room->getCard(id);
                if (c->isKindOf("BasicCard") || c->isNDTrick())
                    n++;
            }
            if (n <= 0) return false;
            room->sendCompulsoryTriggerLog(player, this);
            player->gainMark("&tianren", n);
        } else {
            if (triggerEvent == MarkChanged) {
                MarkStruct mark = data.value<MarkStruct>();
                if (mark.name != "&tianren" || mark.gain < 1) return false;
            }
            int n = player->getMark("&tianren"), max = player->getMaxHp();
			while (n >= max) {
				room->sendCompulsoryTriggerLog(player, this);
				player->loseMark("&tianren", max);
				room->gainMaxHp(player, 1, objectName());
				player->drawCards(2, objectName());
				n = player->getMark("&tianren");
				max = player->getMaxHp();
			}
        }
        return false;
    }
};

class Jiufa : public TriggerSkill
{
public:
    Jiufa() : TriggerSkill("jiufa")
    {
        events << CardFinished << PostCardResponded;
        frequency = Frequent;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        const Card *card = NULL;
        if (triggerEvent == CardFinished)
            card = data.value<CardUseStruct>().card;
        else
            card = data.value<CardResponseStruct>().m_card;

        if (!card || card->isKindOf("SkillCard")) return false;
        QString name = card->objectName();
        if (card->isKindOf("Slash"))
            name = "slash";

        QString record = player->property("SkillDescriptionRecord_jiufa").toString();
        QStringList records;
        if (!record.isEmpty())
            records = record.split("+");
        if (records.contains(name)) return false;
        records << name;
        room->setPlayerProperty(player, "SkillDescriptionRecord_jiufa", records.join("+"));
        room->changeTranslation(player, objectName(), 1);

        if (records.length() < 9 || !player->askForSkillInvoke(this)) return false;
        player->peiyin(this);
        room->setPlayerProperty(player, "SkillDescriptionRecord_jiufa", QString());
        room->changeTranslation(player, objectName(), 2);

        QList<int> liangchu = room->showDrawPile(player, 9, objectName()), chongfu;

        foreach (int id, liangchu) {
            int num = room->getCard(id)->getNumber();
            foreach (int id2, liangchu) {
                if (id2 == id) continue;
                int num2 = room->getCard(id2)->getNumber();
                if (num != num2) continue;
                chongfu << id;
                break;
            }
        }
        if (chongfu.isEmpty()) {
            DummyCard *dummy = new DummyCard(liangchu);
            dummy->deleteLater();
            CardMoveReason reason(CardMoveReason::S_REASON_NATURAL_ENTER, player->objectName(), objectName(), QString());
            room->throwCard(dummy, reason, NULL);
        } else {
            DummyCard *get = new DummyCard();
            DummyCard *throww = new DummyCard();
            get->deleteLater();
            throww->deleteLater();

            while (!chongfu.isEmpty()) {
                if (player->isDead()) break;
                room->fillAG(chongfu, player);   //偷懒用AG，而且九张牌移进手里，牌太多操作也麻烦
                int id = room->askForAG(player, chongfu, false, objectName());
                room->clearAG(player);

                get->addSubcard(id);
                chongfu.removeOne(id);

                int num = room->getCard(id)->getNumber();
                foreach (int id2, chongfu) {
                    int num2 = room->getCard(id2)->getNumber();
                    if (num == num2)
                        chongfu.removeOne(id2);
                }
            }

            QList<int> subcards1 = get->getSubcards();
            foreach (int id, liangchu) {
                if (subcards1.contains(id)) continue;
                throww->addSubcard(id);
            }

            if (get->subcardsLength() > 0)
                room->obtainCard(player, get);
            if (throww->subcardsLength() > 0) {
                CardMoveReason reason(CardMoveReason::S_REASON_NATURAL_ENTER, player->objectName(), objectName(), QString());
                room->throwCard(throww, reason, NULL);
            }
        }
        return false;
    }
};

PingxiangCard::PingxiangCard()
{
    target_fixed = true;
}

void PingxiangCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    room->removePlayerMark(source, "@pingxiangMark");
    room->doSuperLightbox(source, "pingxiang");

    room->loseMaxHp(source, 9, "pingxiang");
    if (source->isDead()) return;

    for (int i = 0; i < 9; i++) {
        if (source->isDead()) break;
        if (!room->askForUseCard(source, "@@pingxiang", "@pingxiang:" + QString::number(i + 1))) break;
    }

    if (source->isDead()) return;

    room->detachSkillFromPlayer(source, "jiufa");
    room->setPlayerMark(source, "&pingxiangmax", 1);
}

class Pingxiang : public ZeroCardViewAsSkill
{
public:
    Pingxiang() : ZeroCardViewAsSkill("pingxiang")
    {
        frequency = Limited;
        limit_mark = "@pingxiangMark";
        response_pattern = "@@pingxiang";
    }

    const Card *viewAs() const
    {
        QString pattern = Sanguosha->getCurrentCardUsePattern();
        if (pattern == "@@pingxiang") {
            FireSlash *f = new FireSlash(Card::NoSuit, 0);
            f->setSkillName("_pingxiang");
            return f;
        }
        return new PingxiangCard;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getMark("@pingxiangMark") > 0 && player->getMaxHp() > 9;
    }
};

class PingxiangMaxCards : public MaxCardsSkill
{
public:
    PingxiangMaxCards() : MaxCardsSkill("#pingxiang")
    {
        frequency = Limited;
    }

    int getFixed(const Player *target) const
    {
        if (target->getMark("&pingxiangmax") > 0)
            return target->getMaxHp();
        else
            return -1;
    }
};

ShouliCard::ShouliCard()
{
    will_throw = false;
    handling_method = Card::MethodNone;
}

bool ShouliCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
        if (!user_string.isEmpty()) {
            Card *card = Sanguosha->cloneCard(user_string.split("+").first());
            if (card) {
                card->deleteLater();
                card->addSubcards(subcards);
                card->setSkillName("shouli");
            }
            return card && card->targetFilter(targets, to_select, Self);
        }
    } else if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE)
        return false;

    Slash *slash = new Slash(Card::SuitToBeDecided, -1);
    slash->setSkillName("shouli");
    slash->addSubcards(subcards);
    slash->deleteLater();
    return slash->targetFilter(targets, to_select, Self);
}

bool ShouliCard::targetFixed() const
{
    if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
        if (!user_string.isEmpty()) {
            Card *card = Sanguosha->cloneCard(user_string.split("+").first());
            if (card) {
                card->deleteLater();
                card->addSubcards(subcards);
                card->setSkillName("shouli");
            }
            return card && card->targetFixed();
        }
    } else if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE)
        return true;

    Slash *slash = new Slash(Card::SuitToBeDecided, -1);
    slash->setSkillName("shouli");
    slash->addSubcards(subcards);
    slash->deleteLater();
    return slash->targetFixed();
}

bool ShouliCard::targetsFeasible(const QList<const Player *> &targets, const Player *Self) const
{
    if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
        if (!user_string.isEmpty()) {
            Card * card = Sanguosha->cloneCard(user_string.split("+").first());
            if (card) {
                card->deleteLater();
                card->addSubcards(subcards);
                card->setSkillName("shouli");
            }
            return card && card->targetsFeasible(targets, Self);
        }
    } else if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE)
        return true;

    Slash *slash = new Slash(Card::SuitToBeDecided, -1);
    slash->setSkillName("shouli");
    slash->addSubcards(subcards);
    slash->deleteLater();
    return slash->targetsFeasible(targets, Self);
}

void ShouliCard::addMark(ServerPlayer *player1, ServerPlayer *player2) const
{
    QList<ServerPlayer *> players;
    players << player1;
    if (player2 != player1)
        players << player2;
    Room *room = player1->getRoom();
    room->sortByActionOrder(players);
    foreach (ServerPlayer *p, players) {
        if (p->isDead()) continue;
        room->addPlayerMark(p, "&shouli_debuff-Clear");
    }
}

const Card *ShouliCard::validate(CardUseStruct &card_use) const
{
    Room *room = card_use.from->getRoom();
    ServerPlayer *owner = room->getCardOwner(subcards.first());

    if (user_string.contains("jink") || user_string.contains("Jink")) {
        Jink *jink = new Jink(Card::SuitToBeDecided, -1);
        jink->setSkillName("shouli");
        jink->addSubcards(subcards);
		if (card_use.from->isLocked(jink)) return NULL;

        if (room->hasCurrent() && owner) {
            addMark(card_use.from, owner);
            room->addPlayerMark(owner, "@skill_invalidity");
            foreach(ServerPlayer *p, room->getAllPlayers())
                room->filterCards(p, p->getCards("he"), true);
            JsonArray args;
            args << QSanProtocol::S_GAME_EVENT_UPDATE_SKILL;
            room->doBroadcastNotify(QSanProtocol::S_COMMAND_LOG_EVENT, args);
        }
		jink->deleteLater();
        return jink;
    }else{
        Slash *slash = new Slash(Card::SuitToBeDecided, -1);
        slash->setSkillName("shouli");
        slash->addSubcards(subcards);
        if (card_use.from->isLocked(slash)) return NULL;

        if (room->hasCurrent() && owner) {
            addMark(card_use.from, owner);
            room->addPlayerMark(owner, "@skill_invalidity");
            foreach(ServerPlayer *p, room->getAllPlayers())
                room->filterCards(p, p->getCards("he"), true);
            JsonArray args;
            args << QSanProtocol::S_GAME_EVENT_UPDATE_SKILL;
            room->doBroadcastNotify(QSanProtocol::S_COMMAND_LOG_EVENT, args);
        }
		room->setCardFlag(slash, "RemoveFromHistory");
		slash->deleteLater();
        return slash;
	}
    return NULL;
}

const Card *ShouliCard::validateInResponse(ServerPlayer *player) const
{
    Room *room = player->getRoom();
    ServerPlayer *owner = room->getCardOwner(subcards.first());

    if (user_string.contains("slash") || user_string.contains("Slash")) {
        Slash *slash = new Slash(Card::SuitToBeDecided, -1);
        slash->setSkillName("shouli");
        slash->addSubcards(subcards);
        if (player->isCardLimited(slash, Card::MethodResponse)) return NULL;

        if (room->hasCurrent() && owner) {
            addMark(player, owner);
            room->addPlayerMark(owner, "@skill_invalidity");
            foreach(ServerPlayer *p, room->getAllPlayers())
                room->filterCards(p, p->getCards("he"), true);
            JsonArray args;
            args << QSanProtocol::S_GAME_EVENT_UPDATE_SKILL;
            room->doBroadcastNotify(QSanProtocol::S_COMMAND_LOG_EVENT, args);
        }
		slash->deleteLater();
        return slash;
    } else if (user_string.contains("jink") || user_string.contains("Jink")) {
        Jink *jink = new Jink(Card::SuitToBeDecided, -1);
        jink->setSkillName("shouli");
        jink->addSubcards(subcards);
        Card::HandlingMethod method = Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE ?
                    Card::MethodResponse : Card::MethodUse;
        if (player->isCardLimited(jink, method)) return NULL;

        if (room->hasCurrent() && owner) {
            addMark(player, owner);
            room->addPlayerMark(owner, "@skill_invalidity");
            foreach(ServerPlayer *p, room->getAllPlayers())
                room->filterCards(p, p->getCards("he"), true);
            JsonArray args;
            args << QSanProtocol::S_GAME_EVENT_UPDATE_SKILL;
            room->doBroadcastNotify(QSanProtocol::S_COMMAND_LOG_EVENT, args);
        }
		jink->deleteLater();
        return jink;
    }
    return NULL;
}

class ShouliVS : public OneCardViewAsSkill
{
public:
    ShouliVS() : OneCardViewAsSkill("shouli")
    {
        expand_pile = "/Horse/shouli";
    }

    bool viewFilter(const Card *to_select) const
    {
        if (Self->getHandcards().contains(to_select)) return false;

        if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_PLAY){
            if (!to_select->isKindOf("OffensiveHorse")) return false;
            Slash *slash = new Slash(Card::SuitToBeDecided, -1);
            slash->setSkillName("shouli");
            slash->addSubcard(to_select);
            slash->deleteLater();
            return !Self->isLocked(slash);
        } else {
            QString pattern = Sanguosha->currentRoomState()->getCurrentCardUsePattern();

            if (pattern.contains("slash") || pattern.contains("Slash")) {
                if (!to_select->isKindOf("OffensiveHorse")) return false;
                Slash *slash = new Slash(Card::SuitToBeDecided, -1);
                slash->setSkillName("shouli");
                slash->addSubcard(to_select);
                slash->deleteLater();
                return !Self->isCardLimited(slash, Card::MethodResponse);
            } else if (pattern.contains("jink") || pattern.contains("Jink")) {
                if (!to_select->isKindOf("DefensiveHorse")) return false;
                Card::HandlingMethod method = Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE ?
                            Card::MethodResponse : Card::MethodUse;
                Jink *jink = new Jink(Card::SuitToBeDecided, -1);
                jink->setSkillName("shouli");
                jink->addSubcard(to_select);
                jink->deleteLater();
                return !Self->isCardLimited(jink, method);
            }
        }
        return false;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return Slash::IsAvailable(player);
    }

    bool isEnabledAtResponse(const Player *, const QString &pattern) const
    {
        return pattern.contains("jink") || pattern.contains("Jink") || pattern.contains("slash") || pattern.contains("Slash");
    }

    const Card *viewAs(const Card *card) const
    {
        ShouliCard *c = new ShouliCard();
        c->addSubcard(card);

        if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_PLAY)
            return c;

        QString pattern = Sanguosha->currentRoomState()->getCurrentCardUsePattern();
        c->setUserString(pattern);
        return c;
    }
};

class Shouli : public GameStartSkill
{
public:
    Shouli() : GameStartSkill("shouli")
    {
        frequency = Compulsory;
        view_as_skill = new ShouliVS;
    }

    void onGameStart(ServerPlayer *player) const
    {
        Room *room = player->getRoom();

        QList<const Card *> horses;
        foreach (int id, room->getDrawPile()) {
            const Card *c = room->getCard(id);
            if (c->isKindOf("Horse"))
                horses << c;
        }
		room->sendCompulsoryTriggerLog(player, this);

        QList<ServerPlayer *> players;
		ServerPlayer *p = player->getNextAlive();
		while (p!=player){
			players << p;
			p = p->getNextAlive();
		}
        players << player;

        foreach (ServerPlayer *to, players) {
            if(to->isDead()) continue;
			QList<const Card *> can_uses;
            foreach (const Card *c, horses) {
                if (to->canUse(c, to))
                    can_uses << c;
            }
            if (can_uses.isEmpty()) continue;

            const Card *c = can_uses.at(qrand() % can_uses.length());
            room->useCard(CardUseStruct(c, to, to));
            horses.removeOne(c);
        }
    }
};

class ShouliBuff : public TriggerSkill
{
public:
    ShouliBuff() : TriggerSkill("#shouli")
    {
        events << ConfirmDamage << EventPhaseChanging << Death;
        frequency =  Compulsory;
    }
    int getPriority(TriggerEvent event) const
    {
        if(event==ConfirmDamage)
			return TriggerSkill::getPriority(event);
		return 5;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if(event==ConfirmDamage){
			if (!room->hasCurrent()) return false;
			DamageStruct damage = data.value<DamageStruct>();
			int mark = damage.to->getMark("&shouli_debuff-Clear");
			if (mark > 0) {
				damage.damage += mark;
				damage.nature = DamageStruct::Thunder;
	
				LogMessage log;
				log.type = "#ZhenguEffect";
				log.from = damage.to;
				log.arg = "shouli";
				room->sendLog(log);
	
				data = QVariant::fromValue(damage);
			}
		}else{
			if (event == EventPhaseChanging) {
				PhaseChangeStruct change = data.value<PhaseChangeStruct>();
				if (change.to != Player::NotActive) return false;
			} else if (event == Death) {
				DeathStruct death = data.value<DeathStruct>();
				if (death.who != player || player != room->getCurrent())
					return false;
			}
			foreach (ServerPlayer *p, room->getAllPlayers(true)) {
				int mark = p->getMark("&shouli_debuff-Clear");
				if (mark<1) continue;
				room->removePlayerMark(p, "@skill_invalidity", mark);
				room->setPlayerMark(p, "&shouli_debuff-Clear", 0);
	
				foreach(ServerPlayer *p2, room->getAllPlayers())
					room->filterCards(p2, p2->getCards("he"), false);
				JsonArray args;
				args << QSanProtocol::S_GAME_EVENT_UPDATE_SKILL;
				room->doBroadcastNotify(QSanProtocol::S_COMMAND_LOG_EVENT, args);
			}
		}
        return false;
    }
};

class Hengwu : public TriggerSkill
{
public:
    Hengwu() : TriggerSkill("hengwu")
    {
        events << CardUsed << CardResponded;
        frequency = Frequent;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        const Card *c = NULL;
        if (event == CardUsed) c = data.value<CardUseStruct>().card;
        else c = data.value<CardResponseStruct>().m_card;
        if (!c || c->isKindOf("SkillCard")) return false;

        foreach (const Card *card, player->getHandcards()) {
            if (card->getSuit() == c->getSuit()) {
                return false;
            }
        }

        int num = 0;
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            foreach (const Card *card, p->getEquips()) {
                if (card->getSuit() == c->getSuit())
                    num++;
            }
        }
        if (num == 0) return false;

        if (!player->askForSkillInvoke(this, "draw:" + QString::number(num))) return false;
        player->peiyin(this);
        player->drawCards(num, objectName());
        return false;
    }
};

ShencaiCard::ShencaiCard()
{
}

void ShencaiCard::onEffect(CardEffectStruct &effect) const
{
    ServerPlayer *from = effect.from, *to = effect.to;
    Room *room = from->getRoom();

    JudgeStruct judge;
    judge.who = to;
    judge.reason = "shencai";
    judge.play_animation = false;
    judge.pattern = ".";
    room->judge(judge);

    if (room->CardInPlace(judge.card, Player::DiscardPile))
        room->obtainCard(from, judge.card);

    QStringList marks;
    if (judge.pattern.contains("tili"))
        marks << "&szfscchi";
    if (judge.pattern.contains("wuqi"))
        marks << "&szfsczhang";
    if (judge.pattern.contains("dachu"))
        marks << "&szfsctu";
    if (judge.pattern.contains("juli"))
        marks << "&szfscliu";

    if (!marks.isEmpty()) {
        room->setPlayerMark(to, "&szfscchi", 0);
        room->setPlayerMark(to, "&szfsczhang", 0);
        room->setPlayerMark(to, "&szfsctu", 0);
        room->setPlayerMark(to, "&szfscliu", 0);
        foreach (QString mark, marks)
            to->gainMark(mark);
    } else {
        to->gainMark("&szfscsi");
        if (to->isAllNude()) return;
        int id = room->askForCardChosen(from, to, "hej", "shencai");
        room->obtainCard(from, id, false);
    }
}

class ShencaiVS : public ZeroCardViewAsSkill
{
public:
    ShencaiVS() : ZeroCardViewAsSkill("shencai")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        if (player->getMark("SkillDescriptionArg1_shencai") <= 0)
            return !player->hasUsed("ShencaiCard");
        else
            return player->usedTimes("ShencaiCard") < player->getMark("SkillDescriptionArg1_shencai");
    }

    const Card *viewAs() const
    {
        return new ShencaiCard;
    }
};

class Shencai : public TriggerSkill
{
public:
    Shencai() : TriggerSkill("shencai")
    {
        events << Damaged << CardEffected << CardsMoveOneTime << EventPhaseStart << FinishJudge << EventPhaseChanging;
        view_as_skill = new ShencaiVS;
        waked_skills = "#shencai";
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    void sendLog(ServerPlayer *player, const QString &mark) const
    {
        LogMessage log;
        log.type = "#ShencaiEffect";
        log.from = player;
        log.arg = mark;
        player->getRoom()->sendLog(log);
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == FinishJudge) {
            JudgeStruct *judge = data.value<JudgeStruct *>();
            if (judge->reason != objectName()) return false;
            QStringList patterns;
            QString trans = Sanguosha->translate(":" + judge->card->objectName());
            if (trans.contains("体力"))
                patterns << "tili";
            if (trans.contains("武器"))
                patterns << "wuqi";
            if (trans.contains("打出"))
                patterns << "dachu";
            if (trans.contains("距离"))
                patterns << "juli";
            judge->pattern = patterns.join("+");
        } else if (event == Damaged) {
            DamageStruct damage = data.value<DamageStruct>();
            for (int i = 0; i < player->getMark("&szfscchi"); i++) {
                if (player->isDead()) break;
                sendLog(player, "szfscchi");
                room->loseHp(HpLostStruct(player, damage.damage, objectName(), player));
            }
        } else if (event == CardEffected) {
            CardEffectStruct effect = data.value<CardEffectStruct>();
            if (player->getMark("&szfsczhang") <= 0 || !effect.card->isKindOf("Slash")) return false;
            sendLog(player, "szfsczhang");
            effect.no_respond = true;
            data = QVariant::fromValue(effect);
        } else if (event == EventPhaseStart) {
            if (player->getPhase() != Player::Finish) return false;
            for (int i = 0; i < player->getMark("&szfscliu"); i++) {
                if (player->isDead()) break;
                sendLog(player, "szfscliu");
                player->turnOver();
            }
        } else if (event == CardsMoveOneTime) {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (!move.from || move.from != player || !move.from_places.contains(Player::PlaceHand) || move.reason.m_skillName == objectName()) return false;
            ServerPlayer *from = (ServerPlayer *)move.from;
            for (int i = 0; i < from->getMark("&szfsctu"); i++) {
                if (from->isDead()) break;

                QList<int> discards;
                foreach (int id, from->handCards()) {
                    if (from->canDiscard(from, id))
                        discards << id;
                }
                if (discards.isEmpty()) break;

                sendLog(player, "szfsctu");

                int id = discards.at(qrand() % discards.length());
                CardMoveReason reason(CardMoveReason::S_REASON_THROW, from->objectName(), objectName(), QString());
                room->throwCard(Sanguosha->getCard(id), reason, from);
            }
        } else if (event == EventPhaseChanging) {
            if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
            if (player->getMark("&szfscsi") <= room->alivePlayerCount()) return false;
            sendLog(player, "szfscsi");
            room->killPlayer(player);
        }
        return false;
    }
};

class ShencaiKeep : public MaxCardsSkill
{
public:
    ShencaiKeep() : MaxCardsSkill("#shencai")
    {
        frequency = NotFrequent;
    }

    int getExtra(const Player *target) const
    {
        return -target->getMark("&szfscsi");
    }
};

class Xunshi : public FilterSkill
{
public:
    Xunshi() : FilterSkill("xunshi")
    {
        waked_skills = "#xunshi-target,#xunshi";
    }

    bool viewFilter(const Card *to_select) const
    {
        Player::Place place = Sanguosha->currentRoom()->getCardPlace(to_select->getId());
        return place == Player::PlaceHand && to_select->isKindOf("TrickCard")
		&& !to_select->isKindOf("SingleTargetTrick") && !to_select->isKindOf("DelayedTrick");
    }

    const Card *viewAs(const Card *originalCard) const
    {
        Slash *slash = new Slash(Card::NoSuit, originalCard->getNumber());
        slash->setSkillName(objectName());
        WrappedCard *card = Sanguosha->getWrappedCard(originalCard->getId());
        card->takeOver(slash);
        return card;
    }
};

class XunshiTarget : public TargetModSkill
{
public:
    XunshiTarget() : TargetModSkill("#xunshi-target")
    {
        frequency = NotFrequent;
    }

    int getResidueNum(const Player *from, const Card *card, const Player *) const
    {
        if (from->hasSkill("xunshi") && card->getSuit()>5)
            return 1000;
        return 0;
    }

    int getDistanceLimit(const Player *from, const Card *card, const Player *) const
    {
        if (from->hasSkill("xunshi") && card->getSuit()>5)
            return 1000;
        return 0;
    }
};

class XunshiTrigger : public TriggerSkill
{
public:
    XunshiTrigger() : TriggerSkill("#xunshi")
    {
        events << CardFinished << PreCardUsed;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.card->isKindOf("SkillCard")) return false;

        if (event == CardFinished) {
			if (!player->hasFlag("xunshi"+use.card->toString())) return false;
			player->setFlags("-xunshi"+use.card->toString());
            int mark = player->getMark("SkillDescriptionArg1_shencai");
            if (mark >= 5) return false;
            LogMessage log;
            log.type = "#XunshiAdd";
            log.from = player;
            log.arg = "xunshi";
            log.arg2 = "shencai";
            room->sendLog(log);
            room->addPlayerMark(player, "SkillDescriptionArg1_shencai", mark <= 0 ? 2 : 1);
			mark = player->getMark("SkillDescriptionArg1_shencai");
			player->setSkillDescriptionSwap("shencai", "arg1", QString::number(mark));
            room->changeTranslation(player, "shencai");
        } else {
			if (use.card->getSuit()<6) return false;
            if (use.m_addHistory) {
                use.m_addHistory = false;
                data = QVariant::fromValue(use);
                room->addPlayerHistory(player, use.card->getClassName(), -1);
            }
			player->setFlags("xunshi"+use.card->toString());
            QList<ServerPlayer *> targets = room->getCardTargets(player, use.card, use.to);
            if (targets.isEmpty()) return false;
            QList<ServerPlayer *> adds = room->askForPlayersChosen(player, targets, objectName(), 0, 999, "@xunshi-add:" + use.card->objectName());
            if (adds.isEmpty()) return false;
            room->sortByActionOrder(adds);
            use.to << adds;
            room->sortByActionOrder(use.to);
            data = QVariant::fromValue(use);

            LogMessage log;
            log.type = "#QiaoshuiAdd";
            log.from = player;
            log.to = adds;
            log.card_str = use.card->toString();
            log.arg = "xunshi";
            room->sendLog(log);
            foreach(ServerPlayer *p, adds)
                room->doAnimate(1, player->objectName(), p->objectName());
        }
        return false;
    }
};

TuoyuCard::TuoyuCard()
{
    mute = true;
    target_fixed = true;
    will_throw = false;
    handling_method = Card::MethodNone;
}

void TuoyuCard::onUse(Room *, CardUseStruct &) const
{
}

class TuoyuVS : public ViewAsSkill
{
public:
    TuoyuVS() : ViewAsSkill("tuoyu")
    {
    }

    bool viewFilter(const QList<const Card *> &, const Card *to_select) const
    {
        return !to_select->isEquipped() && !to_select->hasTip("sdatyfengtian") &&
                !to_select->hasTip("sdatyqingqu") && !to_select->hasTip("sdatyjunshan");
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (cards.isEmpty()) return NULL;
        TuoyuCard *c = new TuoyuCard;
        c->addSubcards(cards);
        return c;
    }

    bool isEnabledAtPlay(const Player *) const
    {
        return false;
    }

    bool isEnabledAtResponse(const Player *, const QString &pattern) const
    {
        return pattern.startsWith("@@tuoyu");
    }
};

class Tuoyu : public TriggerSkill
{
public:
    Tuoyu() : TriggerSkill("tuoyu")
    {
        events << EventPhaseStart << EventPhaseEnd << PreCardUsed;
        view_as_skill = new TuoyuVS;
        waked_skills = "#tuoyu,#tuoyu-target";
    }

    static QStringList getTuoyuAreas(ServerPlayer *player)
    {
        QStringList areas;
        foreach (QString mark, player->getMarkNames()) {
            if (!mark.startsWith("&") || !mark.endsWith("+#tuoyu") || player->getMark(mark) <= 0) continue;
            QString new_mark = mark.mid(1);  //把&去掉，不然会not contains
            QStringList marks = new_mark.split("+");
            if (marks.contains("sdatyfengtian"))
                areas << "sdatyfengtian";
            if (marks.contains("sdatyqingqu"))
                areas << "sdatyqingqu";
            if (marks.contains("sdatyjunshan"))
                areas << "sdatyjunshan";
            return areas;
        }
        return QStringList();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == PreCardUsed) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->isKindOf("SkillCard") || !use.m_isHandcard) return false;
            if (use.card->isVirtualCard() || !use.card->getSkillName().isEmpty()) {
                if (use.card->subcardsLength() != 1)
                    return false;
            }
            if (use.card->hasTip("sdatyfengtian"))
                room->setCardFlag(use.card, "sdatyfengtian");
            if (use.card->hasTip("sdatyqingqu"))
                room->setCardFlag(use.card, "sdatyqingqu");
            if (use.card->hasTip("sdatyjunshan"))
                room->setCardFlag(use.card, "sdatyjunshan");
        } else {
            if (player->getPhase() != Player::Play || player->isKongcheng()) return false;
            QStringList areas = getTuoyuAreas(player);
            if (areas.isEmpty()) return false;

            room->sendCompulsoryTriggerLog(player, this);

            QList<int> hands = player->handCards();
            foreach (int id, hands) {
                room->setCardTip(id, "-sdatyfengtian");
                room->setCardTip(id, "-sdatyqingqu");
                room->setCardTip(id, "-sdatyjunshan");
            }

            int length = areas.length();

            if (length == 1) {
                QString area = areas.first();
                foreach (int id, hands)
                    room->setCardTip(id, area);
            } else if (length == 2) {
                QString area1 = areas.first(), area2 = areas.last();
                QString prompt = "@tuoyu1";

                if (area1 == "sdatyqingqu")
                    prompt = "@tuoyu2";
                else if (area1 == "sdatyjunshan")
                    prompt = "@tuoyu3";

                const Card *c = room->askForCard(player, "@" + prompt, prompt, data, Card::MethodNone);
                if (c) {
                    QList<int> subcards = c->getSubcards();
                    foreach (int id, subcards)
                        room->setCardTip(id, area1);
                    foreach (int id, hands) {
                        if (subcards.contains(id)) continue;
                        room->setCardTip(id, area2);
                    }
                } else {
                    foreach (int id, hands)
                        room->setCardTip(id, area2);
                }
            } else {
                for (int i = 0; i < 2; i++) {
                    if (hands.isEmpty() || player->isDead()) break;

                    QString prompt = "@tuoyu" + QString::number(i + 1), area = areas.at(i);
                    const Card *c = room->askForCard(player, "@" + prompt, prompt, data, Card::MethodNone);

                    if (c) {
                        QList<int> subcards = c->getSubcards();
                        foreach (int id, subcards) {
                            hands.removeOne(id);
                            room->setCardTip(id, area);
                        }
                    }
                }

                if (!hands.isEmpty()) {
                    foreach (int id, hands)
                        room->setCardTip(id, "sdatyjunshan");
                }
            }
        }
        return false;
    }
};

class TuoyuEffect : public TriggerSkill
{
public:
    TuoyuEffect() : TriggerSkill("#tuoyu")
    {
        events << EventLoseSkill << PreHpRecover << ConfirmDamage << CardUsed;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventLoseSkill) {
            if (data.toString() != "tuoyu") return false;
            QList<int> hands = player->handCards();
            foreach (int id, hands) {
                room->setCardTip(id, "-sdatyfengtian");
                room->setCardTip(id, "-sdatyqingqu");
                room->setCardTip(id, "-sdatyjunshan");
            }
            foreach (QString mark, player->getMarkNames()) {
                if (!mark.endsWith("+#tuoyu") || player->getMark(mark) <= 0) continue;
                room->setPlayerMark(player, mark, 0);
            }
        } else if (event == PreHpRecover) {
            RecoverStruct rec = data.value<RecoverStruct>();
            if (!rec.who || !rec.card) return false;
            if (!rec.card->hasTip("sdatyfengtian") && !rec.card->hasFlag("sdatyfengtian")) return false;

            if (player->getMaxHp() - player->getHp() > rec.recover) {
                rec.recover++;

                LogMessage log;
                log.type = "#TuoyuRecover";
                log.arg = "sdatyfengtian";
                log.arg2 = rec.card->objectName();
                room->sendLog(log);
                room->notifySkillInvoked(rec.who, "tuoyu");
                rec.who->peiyin("tuoyu");
                data = QVariant::fromValue(rec);
            }
        } else if (event == ConfirmDamage) {
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.card) return false;
            if (!damage.card->hasTip("sdatyfengtian") && !damage.card->hasFlag("sdatyfengtian")) return false;

            damage.damage++;

            LogMessage log;
            log.type = "#TuoyuDamage";
            log.arg = "sdatyfengtian";
            log.arg2 = damage.card->objectName();
            room->sendLog(log);
            if (damage.from) {
                room->notifySkillInvoked(damage.from, "tuoyu");
                damage.from->peiyin("tuoyu");
            }
            data = QVariant::fromValue(damage);
        } else if (event == CardUsed) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card || use.card->isKindOf("SkillCard")) return false;

            if (use.card->hasTip("sdatyqingqu") || use.card->hasFlag("sdatyqingqu")) {
                if (use.m_addHistory) {
                    LogMessage log;
                    log.type = "#TuoyuQingqu";
                    log.arg = "sdatyqingqu";
                    log.arg2 = use.card->objectName();
                    room->sendLog(log);
                    room->notifySkillInvoked(player, "tuoyu");
                    player->peiyin("tuoyu");

                    use.m_addHistory = false;
                    room->addPlayerHistory(player, use.card->getClassName(), -1);
                    data = QVariant::fromValue(use);
                }
            }

            if (use.card->hasTip("sdatyjunshan") || use.card->hasFlag("sdatyjunshan")) {
                LogMessage log;
                log.type = "#TuoyuJunshan";
                log.arg = "sdatyjunshan";
                log.arg2 = use.card->objectName();
                room->sendLog(log);
                room->notifySkillInvoked(player, "tuoyu");
                player->peiyin("tuoyu");

                use.no_respond_list << "_ALL_TARGETS";
                data = QVariant::fromValue(use);
            }
        }
        return false;
    }
};

class TuoyuTargetMod : public TargetModSkill
{
public:
    TuoyuTargetMod() : TargetModSkill("#tuoyu-target")
    {
        pattern = "^SkillCard";
    }

    int getResidueNum(const Player *, const Card *card, const Player *) const
    {
        if (card->hasTip("sdatyqingqu") || card->hasFlag("sdatyqingqu"))
            return 1000;
        else
            return 0;
    }

    int getDistanceLimit(const Player *, const Card *card, const Player *) const
    {
        if (card->hasTip("sdatyqingqu") || card->hasFlag("sdatyqingqu"))
            return 1000;
        else
            return 0;
    }
};

class Xianjin : public TriggerSkill
{
public:
    Xianjin() : TriggerSkill("xianjin")
    {
        events << Damage << Damaged;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &) const
    {
        QStringList areas = Tuoyu::getTuoyuAreas(player);

        QString mark = "&xianjin_damage";
        if (event == Damaged)
            mark = "&xianjin_damaged";
        room->addPlayerMark(player, mark);

        if (player->getMark(mark) >= 2) {
            room->removePlayerMark(player, mark, 2);
            room->sendCompulsoryTriggerLog(player, this);

            if (areas.length() < 3) {
                QStringList choices;
                if (!areas.contains("sdatyfengtian"))
                    choices << "sdatyfengtian";
                if (!areas.contains("sdatyqingqu"))
                    choices << "sdatyqingqu";
                if (!areas.contains("sdatyjunshan"))
                    choices << "sdatyjunshan";
                if (choices.isEmpty()) return false;

                QString choice = room->askForChoice(player, objectName(), choices.join("+"));
                LogMessage log;
                log.type = "#FumianFirstChoice";
                log.from = player;
                log.arg = "xianjin:" + choice;
                room->sendLog(log);

                areas << choice;

                mark = "&" + areas.join("+") + "+#tuoyu";

                foreach (QString mark, player->getMarkNames()) {
                    if (mark.endsWith("+#tuoyu"))
						room->setPlayerMark(player, mark, 0);
                }
                room->setPlayerMark(player, mark, 1);
            }

            int draw = Tuoyu::getTuoyuAreas(player).length(), hand = player->getHandcardNum();

            foreach (ServerPlayer *p, room->getOtherPlayers(player))
                hand = qMax(hand, p->getHandcardNum());
            if (hand == player->getHandcardNum())
                draw = 1;

            player->drawCards(draw, objectName());
        }
        return false;
    }
};

class Qijing : public PhaseChangeSkill
{
public:
    Qijing() : PhaseChangeSkill("qijing")
    {
        frequency = Wake;
        waked_skills = "cuixin";
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool canWake(TriggerEvent, ServerPlayer *player, QVariant &, Room *) const
    {
        return player->getPhase() == Player::NotActive;
    }

    bool onPhaseChange(ServerPlayer *, Room *room) const
    {
        QList<ServerPlayer *> players = room->getAllPlayers();
        foreach (ServerPlayer *p, players) {
            if (p->isDead() || p->getMark(objectName()) > 0) continue;
            if (p->canWake(objectName()) || Tuoyu::getTuoyuAreas(p).length() >= 3) {
                room->sendCompulsoryTriggerLog(p, this);
                room->doSuperLightbox(p, objectName());
                room->setPlayerMark(p, objectName(), 1);

                if (room->changeMaxHpForAwakenSkill(p, -1, objectName())) {
                    ServerPlayer *t = room->askForPlayerChosen(p, room->getOtherPlayers(p), objectName(), "@qijing-move");
                    room->doAnimate(1, p->objectName(), t->objectName());
                    room->getThread()->delay();

                    QList<ServerPlayer *> copy = room->getAllPlayers();
                    if (t != copy.first()) {
                        foreach (ServerPlayer *player, copy) {
                            room->swapSeat(p, player);
                            if (player == t)
                                break;
                        }
                    }

                    room->acquireSkill(p, "cuixin");
                    p->gainAnExtraTurn();
                }
            }
        }
        return false;
    }
};

class Cuixin : public TriggerSkill
{
public:
    Cuixin() : TriggerSkill("cuixin")
    {
        events << CardFinished;
        waked_skills = "#cuixin";
    }

    ServerPlayer *getAdjacentPlayer(ServerPlayer *player, bool next) const
    {
        int seat = player->getSeat(), alive_length = player->aliveCount();
        Room *room = player->getRoom();
        if (next) {
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (p->getSeat() == seat + 1 || (alive_length == seat && p->getSeat() == 1))
                    return p;
            }
        } else {
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (p->getSeat() == seat - 1 || (seat == 1 && p->getSeat() == alive_length))
                    return p;
            }
        }
        return NULL;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card || use.card->getSkillName() == objectName()) return false;

        if (use.card->isKindOf("BasicCard") || use.card->isNDTrick()) {
            ServerPlayer *last = getAdjacentPlayer(player, false), *next = getAdjacentPlayer(player, true);

            Card *card = Sanguosha->cloneCard(use.card->objectName(), Card::NoSuit, 0);
            card->setSkillName(objectName());
            card->deleteLater();
            if (player->isLocked(card) || !card->isAvailable(player)) return false;

            foreach (ServerPlayer *p, use.to) {
                if (player->isDead()) break;

                ServerPlayer *adjacent = NULL;
                QString prompt = "xiajia:" + card->objectName();
                if (p == last)
                    adjacent = next;
                else if (p == next) {
                    adjacent = last;
                    prompt = "shangjia:" + card->objectName();
                }
                if (!adjacent || adjacent->isDead()) continue;

                if (room->isProhibited(player, adjacent, card)) continue;

                bool can_invoke = false;

                if (card->targetFixed()) {
                    if (!card->isKindOf("Peach") || p->isWounded())
                        can_invoke = true;
                } else {
                    if (card->targetFilter(QList<const Player *>(), adjacent, player))
                        can_invoke = true;
                }
                if (!can_invoke) continue;

                if (!player->askForSkillInvoke(this, prompt, false)) continue;
                room->useCard(CardUseStruct(card, player, adjacent));
            }
        }
        return false;
    }
};

class CuixinTargetMod : public TargetModSkill
{
public:
    CuixinTargetMod() : TargetModSkill("#cuixin")
    {
        frequency = NotFrequent;
        pattern = "Slash,TrickCard+^DelayedTrick";
    }

    int getResidueNum(const Player *, const Card *card, const Player *) const
    {
        if (card->getSkillName() == "cuixin" || (card->isKindOf("Slash") && card->hasFlag("cuixin_used_slash")))
            return 1000;
        else
            return 0;
    }

    int getDistanceLimit(const Player *, const Card *card, const Player *) const
    {
        if (card->getSkillName() == "cuixin" || (card->isKindOf("Slash") && card->hasFlag("cuixin_used_slash")))
            return 1000;
        else
            return 0;
    }
};

class Juanjia : public GameStartSkill
{
public:
    Juanjia() : GameStartSkill("juanjia")
    {
        frequency = Compulsory;
    }

    void onGameStart(ServerPlayer *player) const{
        Room *room = player->getRoom();

		room->sendCompulsoryTriggerLog(player, this);
		player->throwEquipArea(1);
		player->addEquipArea(0);

    }
};

class TenyearRanshang : public TriggerSkill
{
public:
    TenyearRanshang() : TriggerSkill("tenyearranshang")
    {
        events << EventPhaseStart << Damaged;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == Damaged) {
            DamageStruct damage = data.value<DamageStruct>();
            if (damage.nature != DamageStruct::Fire) return false;
            room->sendCompulsoryTriggerLog(player, objectName(), true, true);
            player->gainMark("&rsran", damage.damage);
        } else {
            if (player->getPhase() != Player::Finish) return false;
            int mark = player->getMark("&rsran");
            if (mark <= 0) return false;
            room->sendCompulsoryTriggerLog(player, objectName(), true, true);
            room->loseHp(HpLostStruct(player, mark, objectName(), player));
            if (player->isDead()) return false;
            //int lose = qMin(2, player->getMaxHp());
            //if (lose <= 0) return false;
            if (mark <= 2) return false;
            room->loseMaxHp(player, 2, "tenyearranshang");
            if (player->isDead()) return false;
            player->drawCards(2, objectName());
        }
        return false;
    }
};

class TenyearHanyong : public TriggerSkill
{
public:
    TenyearHanyong() : TriggerSkill("tenyearhanyong")
    {
        events << CardUsed << DamageCaused;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == CardUsed) {
            if (!player->hasSkill(this)) return false;
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card->isKindOf("ArcheryAttack") && !use.card->isKindOf("SavageAssault") &&
                    !(use.card->objectName() == "slash" && use.card->getSuit() == Card::Spade)) return false;
            if (!player->isWounded()) return false;
            if (!player->askForSkillInvoke(this, data)) return false;
            room->broadcastSkillInvoke(objectName());
            room->setCardFlag(use.card, "tenyearhanyong");
            if (player->getHp() <= room->getTag("TurnLengthCount").toInt()) return false;
            player->gainMark("&rsran");
        } else {
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.card || !damage.card->hasFlag(objectName()) || damage.to->isDead()) return false;
            ++damage.damage;
            data = QVariant::fromValue(damage);
        }
        return false;
   }
};

class Lvli : public TriggerSkill
{
public:
    Lvli() : TriggerSkill("lvli")
    {
        events << Damage << Damaged;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &) const
    {
        ServerPlayer *current = room->getCurrent();
        if (!current || current->getPhase() == Player::NotActive) return false;
        int marks = player->getMark("lvli-Clear");
        int choujue = player->getMark("choujue");

        int max = 1;
        if (choujue > 0 && current == player)
            max = 2;
        if (marks >= max) return false;

        if (event == Damaged) {
            if (player->getMark("beishui") <= 0)
                return false;
        }

        if ((player->getHandcardNum() < player->getHp()) || (player->getHandcardNum() > player->getHp() && player->getLostHp() > 0)) {
            if (!player->askForSkillInvoke(this)) return false;
            room->broadcastSkillInvoke(objectName());
            room->addPlayerMark(player, "lvli-Clear");
            if (player->getHandcardNum() < player->getHp()) {
                int draw = player->getHp() - player->getHandcardNum();
                if (draw <= 0) return false;
                player->drawCards(draw, objectName());
            } else if (player->getHandcardNum() > player->getHp() && player->getLostHp() > 0) {
                int recover = player->getHandcardNum() - player->getHp();
                recover = qMin(recover, player->getMaxHp() - player->getHp());
                if (recover <= 0) return false;
                room->recover(player, RecoverStruct(player, NULL, recover, "lvli"));
            }
        }
        return false;
    }
};

class Choujue : public TriggerSkill
{
public:
    Choujue() : TriggerSkill("choujue")
    {
        events << EventPhaseChanging;
        frequency = Wake;
        waked_skills = "beishui";
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool canWake(TriggerEvent, ServerPlayer *, QVariant &data, Room *) const
    {
        PhaseChangeStruct change = data.value<PhaseChangeStruct>();
        if (change.to != Player::NotActive)
            return false;
        return true;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &) const
    {
        foreach (ServerPlayer *p, room->findPlayersBySkillName(objectName())) {
            if (p->isDead() || p->getMark(objectName()) > 0 || !p->hasSkill(this)) continue;
            if (p->canWake("choujue") || qAbs(p->getHandcardNum() - p->getHp()) >= 3) {
                room->sendCompulsoryTriggerLog(p, objectName(), true, true);
                room->doSuperLightbox(p, "choujue");
                room->setPlayerMark(p, "choujue", 1);
                if (room->changeMaxHpForAwakenSkill(p, -1, objectName())) {
                    if (!p->hasSkill("beishui", true))
                        room->acquireSkill(p, "beishui");
                    if (p->hasSkill("lvli"), true) {
                        LogMessage log;
                        log.type = "#JiexunChange";
                        log.from = p;
                        log.arg = "lvli";
                        room->sendLog(log);
                    }
                    QString translate;
                    if (p->getMark("beishui") > 0)
                         translate = Sanguosha->translate(":lvli4");
                    else
                        translate = Sanguosha->translate(":lvli2");
                    Sanguosha->addTranslationEntry(":lvli", translate.toStdString().c_str());
                    room->doNotify(p, QSanProtocol::S_COMMAND_UPDATE_SKILL, QVariant("lvli"));
                }
            }
        }
        return false;
    }
};

class Beishui : public PhaseChangeSkill
{
public:
    Beishui() : PhaseChangeSkill("beishui")
    {
        frequency = Wake;
        waked_skills = "qingjiao";
    }

    bool canWake(TriggerEvent, ServerPlayer *player, QVariant &, Room *) const
    {
        if (player->getPhase() != Player::Start) return false;
        if (player->getMark(objectName()) > 0) return false;
        if (player->canWake(objectName())) return true;
        if (player->getHandcardNum() >= 2 && player->getHp() >= 2) return false;
        return true;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        room->sendCompulsoryTriggerLog(player, this);
        room->doSuperLightbox(player, "beishui");
        room->setPlayerMark(player, "beishui", 1);
        if (room->changeMaxHpForAwakenSkill(player, -1, objectName())) {
            room->acquireSkill(player, "qingjiao");
            if (player->hasSkill("lvli"), true) {
                LogMessage log;
                log.type = "#JiexunChange";
                log.from = player;
                log.arg = "lvli";
                room->sendLog(log);
            }
            QString translate;
            if (player->getMark("choujue") > 0)
                 translate = Sanguosha->translate(":lvli4");
            else
                translate = Sanguosha->translate(":lvli3");
            Sanguosha->addTranslationEntry(":lvli", translate.toStdString().c_str());
            room->doNotify(player, QSanProtocol::S_COMMAND_UPDATE_SKILL, QVariant("lvli"));
        }
        return false;
    }
};

class Qingjiao : public PhaseChangeSkill
{
public:
    Qingjiao() : PhaseChangeSkill("qingjiao")
    {
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() == Player::Play && player->hasSkill(this)) {
            if (!player->canDiscard(player, "h")) return false;
            if (!player->askForSkillInvoke(this)) return false;
            room->broadcastSkillInvoke(objectName());
            room->addPlayerMark(player, "qingjiao-Clear");
            player->throwAllHandCards();

            QList<int> ids = room->getDrawPile() + room->getDiscardPile();
            if (ids.isEmpty()) return false;

            QStringList names;
            foreach (int id, ids) {
                const Card *card = Sanguosha->getCard(id);
                QString name = card->objectName();
                if (card->isKindOf("Weapon"))
                    name = "Weapon";
                else if (card->isKindOf("Armor"))
                    name = "Armor";
                else if (card->isKindOf("DefensiveHorse"))
                    name = "DefensiveHorse";
                else if (card->isKindOf("OffensiveHorse"))
                    name = "OffensiveHorse";
                else if (card->isKindOf("Treasure"))
                    name = "Treasure";
                if (!names.contains(name))
                    names << name;
            }
            if (names.isEmpty()) return false;

            QStringList eight_names;
            int length = names.length();
            length = qMin(length, 8);
            for (int i = 0; i < length; i++) {
                int n = qrand() % names.length();
                QString str = names.at(n);
                names.removeOne(str);
                eight_names << str;
                if (names.isEmpty()) break;
            }
            if (eight_names.isEmpty()) return false;

            QList<int> get;
            foreach (QString name, eight_names) {
                QList<int> name_ids;
                foreach (int id, ids) {
                    const Card *card = Sanguosha->getCard(id);
                    const char *ch = name.toStdString().c_str();
                    if ((name == "Weapon" || name == "Armor" || name == "DefensiveHorse" || name == "OffensiveHorse" || name == "Treasure")
                            && card->isKindOf(ch))
                        name_ids << id;
                    else if ((name != "Weapon" && name != "Armor" && name != "DefensiveHorse" && name != "OffensiveHorse" && name != "Treasure") &&
                             name == card->objectName())
                        name_ids << id;
                }
                if (name_ids.isEmpty()) continue;
                get << name_ids.at(qrand() % name_ids.length());
            }
            if (get.isEmpty()) return false;
            DummyCard *dummy = new DummyCard(get);
            room->obtainCard(player, dummy, true);
            delete dummy;
        } else if (player->getPhase() == Player::Finish) {
            if (player->getMark("qingjiao-Clear") <= 0) return false;
            if (player->isNude()) return false;
            room->sendCompulsoryTriggerLog(player, objectName(), true, true);
            room->setPlayerMark(player, "qingjiao-Clear", 0);
            player->throwAllHandCardsAndEquips();
        }
        return false;
    }
};

class TenyearBaobian : public TriggerSkill
{
public:
    TenyearBaobian() : TriggerSkill("tenyearbaobian")
    {
        events << Damaged;
        frequency = Compulsory;
        waked_skills = "tiaoxin,tenyearpaoxiao,tenyearshensu";
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        foreach (QString sk, waked_skills.split(",")) {
            if (!player->hasSkill(sk, true)) {
                room->sendCompulsoryTriggerLog(player, this);
                room->acquireSkill(player, sk);
                break;
            }
        }
        return false;
    }
};

FenyueCard::FenyueCard()
{
}

bool FenyueCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return Self->canPindian(to_select) && targets.isEmpty();
}

void FenyueCard::onEffect(CardEffectStruct &effect) const
{
    if (!effect.from->canPindian(effect.to, false)) return;
    PindianStruct *pindian = effect.from->PinDian(effect.to, "fenyue");
    if (!pindian) return;
    if (pindian->from_number <= pindian->to_number) return;

    int num = pindian->from_card->getNumber();
    Room *room = effect.from->getRoom();

    if (num <= 5) {
        if (!effect.to->isNude()) {
            int card_id = room->askForCardChosen(effect.from, effect.to, "he", "fenyue");
            CardMoveReason reason(CardMoveReason::S_REASON_EXTRACTION, effect.from->objectName());
            room->obtainCard(effect.from, Sanguosha->getCard(card_id), reason, room->getCardPlace(card_id) != Player::PlaceHand);
        }
    }

    if (num <= 9) {
        QList<int> slashs;
        foreach (int id, room->getDrawPile()) {
            if (Sanguosha->getCard(id)->isKindOf("Slash"))
               slashs << id;
        }
        if (!slashs.isEmpty()) {
            int id = slashs.at(qrand() % slashs.length());
            effect.from->obtainCard(Sanguosha->getCard(id), true);
        }
    }

    if (num <= 13) {
        ThunderSlash *thunder_slash = new ThunderSlash(Card::NoSuit, 0);
        thunder_slash->setSkillName("_fenyue");
        thunder_slash->deleteLater();
        if (effect.from->canSlash(effect.to, thunder_slash, false))
            room->useCard(CardUseStruct(thunder_slash, effect.from, effect.to), false);
    }
}

class FenyueVS : public ZeroCardViewAsSkill
{
public:
    FenyueVS() : ZeroCardViewAsSkill("fenyue")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        if (!player->canPindian()) return false;
        return player->usedTimes("FenyueCard") < player->getMark("fenyue-PlayClear");
    }

    const Card *viewAs() const
    {
        return new FenyueCard;
    }
};

class Fenyue : public TriggerSkill
{
public:
    Fenyue() : TriggerSkill("fenyue")
    {
        events << EventPhaseStart << CardFinished << EventAcquireSkill << Death;
        view_as_skill = new FenyueVS;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (player->getPhase() != Player::Play) return false;
		int n = 0;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (!player->isYourFriend(p)) n++;
        }
		room->setPlayerMark(player, "fenyue-PlayClear", n);
        return false;
    }
};

class FenyueRevived : public TriggerSkill
{
public:
    FenyueRevived() : TriggerSkill("#fenyue-revived")
    {
        events << Revived;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &) const
    {
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            if (!p->hasSkill("fenyue") || p->getPhase() != Player::Play) return false;
            int n = 0;
            foreach (ServerPlayer *q, room->getOtherPlayers(p)) {
                if (!p->isYourFriend(q)) n++;
            }
            room->setPlayerMark(p, "fenyue-PlayClear", n);
        }
        return false;
    }
};

class Zhuilie : public TriggerSkill
{
public:
    Zhuilie() : TriggerSkill("zhuilie")
    {
        events << TargetSpecified << ConfirmDamage;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == TargetSpecified) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card->isKindOf("Slash")) return false;
            foreach (ServerPlayer *p, use.to) {
                if (!player->inMyAttackRange(p)) {
                    room->sendCompulsoryTriggerLog(player, objectName(), true, true);
                    if (use.m_addHistory)
                        room->addPlayerHistory(player, use.card->getClassName(), -1);
                    JudgeStruct judge;
                    judge.reason = objectName();
                    judge.who = player;
                    judge.pattern = "Weapon,OffensiveHorse,DefensiveHorse";
                    judge.good = true;
                    room->judge(judge);

                    if (judge.isGood())
                        room->setCardFlag(use.card, "zhuilie_" + p->objectName());
                    else
                        room->loseHp(HpLostStruct(player, 1, objectName(), player));
                }
            }
        } else {
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.card || !damage.card->isKindOf("Slash") || damage.to->isDead()) return false;
            if (!damage.card->hasFlag("zhuilie_" + damage.to->objectName())) return false;
            room->setCardFlag(damage.card, "-zhuilie_" + damage.to->objectName());
            LogMessage log;
            log.type = damage.to->getHp() > 0 ? "#ZhuilieDamage" : "#ZhuiliePrevent";
            log.from = player;
            log.to << damage.to;
            log.arg = objectName();
            log.arg2 = QString::number(qMax(0, damage.to->getHp()));
            room->sendLog(log);
            if (damage.to->getHp() > 0) {
                damage.damage = damage.to->getHp();
                data = QVariant::fromValue(damage);
            } else
                return true;
            return false;
        }
        return false;
    }
};

class ZhuilieSlash : public TargetModSkill
{
public:
    ZhuilieSlash() : TargetModSkill("#zhuilie-slash")
    {
    }

    int getDistanceLimit(const Player *from, const Card *, const Player *) const
    {
        if (from->hasSkill("zhuilie"))
            return 1000;
        else
            return 0;
    }
};

class TenyearFenyin : public TriggerSkill
{
public:
    TenyearFenyin() : TriggerSkill("tenyearfenyin")
    {
        events << CardsMoveOneTime;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (move.to_place != Player::DiscardPile||!player->hasFlag("CurrentPlayer")) return false;

        QString mark = QString();
        foreach (QString m, player->getMarkNames()) {
            if (m.startsWith("&tenyearfenyin") && player->getMark(m) > 0) {
                mark = m;
                break;
            }
        }
        foreach (int id, move.card_ids) {
            const Card *c = Sanguosha->getCard(id);
            if (mark == QString() || !mark.contains(c->getSuitString() + "_char")) {
                int index = qrand() % 2 + 1;
                if (!player->getGeneralName().contains("liuzan") && !player->getGeneral2Name().contains("liuzan") &&
                        (player->getGeneralName().contains("wufan") || player->getGeneral2Name().contains("wufan")))
                    index += 2;

                room->sendCompulsoryTriggerLog(player, objectName(), true, true, index);

                if (mark != QString()) {
                    room->setPlayerMark(player, mark, 0);
                    QString len = "-Clear";
                    int length = len.length();
                    mark.chop(length);
                } else
                    mark = "&tenyearfenyin";

                mark = mark + "+" + c->getSuitString() + "_char-Clear";
                room->addPlayerMark(player, mark);
                player->drawCards(1, objectName());
            }
        }
        return false;
    }
};

LijiCard::LijiCard()
{
}

void LijiCard::onEffect(CardEffectStruct &effect) const
{
    effect.from->getRoom()->damage(DamageStruct("liji", effect.from, effect.to));
}

class LijiVS : public OneCardViewAsSkill
{
public:
    LijiVS() : OneCardViewAsSkill("liji")
    {
        filter_pattern = ".";
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        int alive = player->getMark("liji_alive_num-Clear");
        if (alive <= 0) return false;
        int n = floor(player->getMark("&liji-Clear") / alive);
        return player->usedTimes("LijiCard") < n;
    }

    const Card *viewAs(const Card *originalcard) const
    {
        LijiCard *c = new LijiCard;
        c->addSubcard(originalcard->getId());
        return c;
    }
};

class Liji : public TriggerSkill
{
public:
    Liji() : TriggerSkill("liji")
    {
        events << CardsMoveOneTime << EventPhaseStart;
        view_as_skill = new LijiVS;
    }

    int getPriority(TriggerEvent event) const
    {
        if (event == EventPhaseStart)
            return 5;
        else
            return TriggerSkill::getPriority(event);
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() != Player::RoundStart) return false;
            int alive = 8;
            if (room->alivePlayerCount() < 5)
                alive = 4;
            room->setPlayerMark(player, "liji_alive_num-Clear", alive);
        } else {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.to || move.to_place != Player::DiscardPile||!player->hasFlag("CurrentPlayer")) return false;
            room->addPlayerMark(player, "&liji-Clear", move.card_ids.length());
        }
        return false;
     }
};

class TenyearJinggongVS : public OneCardViewAsSkill
{
public:
    TenyearJinggongVS() : OneCardViewAsSkill("tenyearjinggong")
    {
        response_or_use = true;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return Slash::IsAvailable(player);
    }

    bool isEnabledAtResponse(const Player *, const QString &pattern) const
    {
        if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE)
            return false;
        return (pattern.contains("slash") || pattern.contains("Slash"));
    }

    bool viewFilter(const Card *to_select) const
    {
        if (to_select->getTypeId() != Card::TypeEquip) return false;
        Slash *slash = new Slash(Card::SuitToBeDecided, -1);
        slash->addSubcard(to_select);
        slash->deleteLater();
        return slash->isAvailable(Self);
    }

    const Card *viewAs(const Card *originalCard) const
    {
        Slash *slash = new Slash(originalCard->getSuit(), originalCard->getNumber());
        slash->addSubcard(originalCard);
        slash->setSkillName(objectName());
        return slash;
    }
};

class TenyearJinggong : public TriggerSkill
{
public:
    TenyearJinggong() : TriggerSkill("tenyearjinggong")
    {
        events << ConfirmDamage;
        view_as_skill = new TenyearJinggongVS;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (!damage.card || !damage.card->isKindOf("Slash")) return false;
        if (damage.card->getSkillName() == objectName() || damage.card->hasFlag("tenyearjinggong_used_slash")) {
            if (!damage.to || damage.to->isDead()) return false;
            int distance = player->distanceTo(damage.to);
            distance = qMin(5, distance);
            LogMessage log;
            log.type = "#TenyearJinggongDamage";
            log.from = player;
            log.to << damage.to;
            log.arg = objectName();
            log.arg2 = QString::number(damage.damage);
            log.arg3 = QString::number(distance);
            room->sendLog(log);
            room->notifySkillInvoked(player, objectName());
            player->peiyin(this);
            if (distance <= 0) return true;
            damage.damage = distance;
            data = QVariant::fromValue(damage);
        }
        return false;
    }
};

class TenyearJinggongTargetMod : public TargetModSkill
{
public:
    TenyearJinggongTargetMod() : TargetModSkill("#tenyearjinggong")
    {
        frequency = NotFrequent;
    }

    int getDistanceLimit(const Player *, const Card *card, const Player *) const
    {
        if (card->getSkillName() == "tenyearjinggong" || card->hasFlag("tenyearjinggong_used_slash"))
            return 1000;
        return 0;
    }
};

class TenyearXiaojun : public TriggerSkill
{
public:
    TenyearXiaojun() : TriggerSkill("tenyearxiaojun")
    {
        events << TargetSpecified;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card || use.card->isKindOf("SkillCard") || use.to.length() != 1) return false;
        ServerPlayer *to = use.to.first();
        if (to == player) return false;
        if (!player->canDiscard(to, "h")) return false;
        int dis = to->getHandcardNum() / 2;
        if (dis <= 0 || !player->askForSkillInvoke(this, QString("tenyearxiaojun:%1::%2").arg(to->objectName()).arg(dis))) return false;
        player->peiyin(this);

        QList<int> cards;

        for (int i = 0; i < dis; ++i) {
            if (to->getCardCount()<=i) break;
            int id = room->askForCardChosen(player, to, "h", objectName(), false, Card::MethodDiscard, cards);
			if(id<0) break;
            cards << id;
        }
        if (cards.isEmpty()) return false;
        DummyCard dummy(cards);
        room->throwCard(&dummy, to, player);

        bool same = false;
        foreach (int id, cards) {
            if (Sanguosha->getCard(id)->getSuit() == use.card->getSuit()) {
                same = true;
                break;
            }
        }
        if (!same || player->isKongcheng()) return false;
        dis = player->getHandcardNum() / 2;
        if (dis <= 0) return false;
        room->askForDiscard(player, objectName(), dis, dis);
        return false;
    }
};

class TenyearYingbing : public TriggerSkill
{
public:
    TenyearYingbing() : TriggerSkill("tenyearyingbing")
    {
        events << TargetSpecified;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!room->hasCurrent()) return false;
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.card->isKindOf("SkillCard")) return false;
        foreach (ServerPlayer *p, use.to) {
            if (p->getPile("incantation").isEmpty()) continue;
            if (player->getMark("tenyearyingbing_" + p->objectName() + "-Clear") > 0) continue;
            room->addPlayerMark(player, "tenyearyingbing_" + p->objectName() + "-Clear");
            room->sendCompulsoryTriggerLog(player, this);
            player->drawCards(2, objectName());
        }
        return false;
    }
};

class Lianhua : public PhaseChangeSkill
{
public:
    Lianhua() : PhaseChangeSkill("lianhua")
    {
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() == Player::Play) {
            room->setPlayerMark(player, "danxue_red", 0);
            room->setPlayerMark(player, "danxue_black", 0);
            player->loseAllMarks("&danxue");
        } else if (player->getPhase() == Player::Start) {
            int red = player->getMark("danxue_red");
            int black = player->getMark("danxue_black");
            if (red + black <= 3) {
                room->acquireOneTurnSkills(player, "lianhua", "yingzi");
                LianhuaCard(player, "peach");
            } else {
                if (red > black) {
                    room->acquireOneTurnSkills(player, "lianhua", "tenyearguanxing");
                    LianhuaCard(player, "ex_nihilo");
                } else if (black > red) {
                    room->acquireOneTurnSkills(player, "lianhua", "zhiyan");
                    LianhuaCard(player, "snatch");
                } else if (black == red) {
                    room->acquireOneTurnSkills(player, "lianhua", "gongxin");
                    QList<int> slash, duel, get;
                    foreach (int id, room->getDiscardPile() + room->getDrawPile()) {
                        const Card *card = Sanguosha->getCard(id);
                        if (card->isKindOf("Slash"))
                            slash << id;
                        else if (card->objectName() == "duel")
                            duel << id;
                    }
                    if (!slash.isEmpty())
                        get << slash.at(qrand() % slash.length());
                    if (!duel.isEmpty())
                        get << duel.at(qrand() % duel.length());
                    if (get.isEmpty()) return false;
                    DummyCard *dummy = new DummyCard(get);
                    room->obtainCard(player, dummy, true);
                    delete dummy;
                }
            }
        }
        return false;
    }

private:
    void LianhuaCard(ServerPlayer *player, const QString &name) const
    {
        QList<int> ids;
        Room *room = player->getRoom();
        foreach (int id, room->getDiscardPile() + room->getDrawPile()) {
            if (Sanguosha->getCard(id)->objectName() == name)
                ids << id;
        }
        if (ids.isEmpty()) return;
        int id = ids.at(qrand() % ids.length());
        room->obtainCard(player, id, true);
    }
};

class LianhuaEffect : public TriggerSkill
{
public:
    LianhuaEffect() : TriggerSkill("#lianhua-effect")
    {
        events << Damaged << EventLoseSkill;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == Damaged) {
            DamageStruct damage = data.value<DamageStruct>();
            foreach (ServerPlayer *p, room->getOtherPlayers(damage.to)) {
                if (damage.to->isDead()) return false;
                if (p->isDead() || !p->hasSkill("lianhua") || p->hasFlag("CurrentPlayer")) continue;
                room->sendCompulsoryTriggerLog(p, "lianhua", true, true);
                if (damage.to->isYourFriend(p))
                    room->addPlayerMark(p, "danxue_red");
                else
                    room->addPlayerMark(p, "danxue_black");
                p->gainMark("&danxue");
            }
        } else {
            if (data.toString() != "lianhua") return false;
            room->setPlayerMark(player, "danxue_red", 0);
            room->setPlayerMark(player, "danxue_black", 0);
            room->setPlayerMark(player, "&danxue", 0);
        }
        return false;
    }
};

ZhafuCard::ZhafuCard()
{
}

void ZhafuCard::onEffect(CardEffectStruct &effect) const
{
    Room *room = effect.from->getRoom();
    room->doSuperLightbox(effect.from, "zhafu");
    room->removePlayerMark(effect.from, "@zhafuMark");

    QStringList names = effect.to->property("zhafu_from").toStringList();
    if (names.contains(effect.from->objectName())) return;
    names << effect.from->objectName();
    room->setPlayerProperty(effect.to, "zhafu_from", names);
}

class ZhafuVS : public ZeroCardViewAsSkill
{
public:
    ZhafuVS() : ZeroCardViewAsSkill("zhafu")
    {
        frequency = Limited;
        limit_mark = "@zhafuMark";
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getMark("@zhafuMark") > 0;
    }

    const Card *viewAs() const
    {
        return new ZhafuCard;
    }
};

class Zhafu : public PhaseChangeSkill
{
public:
    Zhafu() : PhaseChangeSkill("zhafu")
    {
        frequency = Limited;
        limit_mark = "@zhafuMark";
        view_as_skill = new ZhafuVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Discard) return false;
        QStringList names = player->property("zhafu_from").toStringList();
        if (names.isEmpty()) return false;
        room->setPlayerProperty(player, "zhafu_from", QStringList());

        LogMessage log;
        log.type = (player->getHandcardNum() > 1) ? "#ZhafuEffect" : (!player->isKongcheng() ? "#ZhafuOne" : "#ZhafuZero");
        log.from = player;
        log.arg = objectName();
        room->sendLog(log);
        if (player->getHandcardNum() <= 1) return false;

        QList<ServerPlayer *> players;
        foreach (QString name, names) {
            ServerPlayer *from = room->findPlayerByObjectName(name);
            if (from && from->isAlive())
                players << from;
        }
        if (players.isEmpty()) return false;
        room->sortByActionOrder(players);

        foreach (ServerPlayer *p, players) {
            if (p->isDead()||player->getHandcardNum()<=1) continue;
            int id = -1;
            const Card *card = room->askForCard(player, ".!", "zhafu-keep:" + p->objectName(), QVariant::fromValue(p), Card::MethodNone, p);
            if (card) id = card->getEffectiveId();
            else id = player->getRandomHandCardId();
            DummyCard *dummy = new DummyCard;
            foreach (int hid, player->handCards()) {
                if (hid != id) dummy->addSubcard(hid);
            }
            if (dummy->subcardsLength() > 0) {
                CardMoveReason reason(CardMoveReason::S_REASON_GIVE, player->objectName(), p->objectName(), objectName());
                room->obtainCard(p, dummy, reason, false);
            }
            delete dummy;
        }
        return false;
    }
};


TianjiangCard::TianjiangCard()
{
    will_throw = false;
    handling_method = Card::MethodNone;
}

bool TianjiangCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    const Card *card = Sanguosha->getCard(subcards.first());
    const EquipCard *equip = qobject_cast<const EquipCard *>(card->getRealCard());
    if (!equip) return false;
    int equip_index = static_cast<int>(equip->location());
    return targets.isEmpty() && to_select != Self && to_select->hasEquipArea(equip_index);
}

void TianjiangCard::onEffect(CardEffectStruct &effect) const
{
    const Card *card = Sanguosha->getCard(subcards.first());
    const EquipCard *equip = qobject_cast<const EquipCard *>(card->getRealCard());
    if (!equip) return;
    int equip_index = static_cast<int>(equip->location());
    if (!effect.to->hasEquipArea(equip_index)) return;

    Room *room = effect.from->getRoom();
    QList<CardsMoveStruct> exchangeMove;
    CardsMoveStruct move1(subcards, effect.to, Player::PlaceEquip, CardMoveReason(CardMoveReason::S_REASON_PUT, effect.from->objectName(),
                          "tianjiang", QString()));
    exchangeMove.push_back(move1);

    if (effect.to->getEquip(equip_index)) {
        CardsMoveStruct move2(effect.to->getEquip(equip_index)->getEffectiveId(), NULL, Player::DiscardPile,
            CardMoveReason(CardMoveReason::S_REASON_CHANGE_EQUIP, effect.to->objectName()));
        exchangeMove.push_back(move2);
    }
    room->moveCardsAtomic(exchangeMove, true);

    if (!effect.from->isAlive()) return;
    QString name = card->objectName();
    if (name == "_hongduanqiang" || name == "_liecuidao" || name == "_shuibojian" || name == "_hunduwanbi" || name == "_tianleiren")
        effect.from->drawCards(2, "tianjiang");
}

class TianjiangVS : public OneCardViewAsSkill
{
public:
    TianjiangVS() :OneCardViewAsSkill("tianjiang")
    {
        filter_pattern = "EquipCard|.|.|equipped";
    }

    const Card *viewAs(const Card *originalCard) const
    {
        TianjiangCard *c = new TianjiangCard();
        c->addSubcard(originalCard);
        return c;
    }
};

class Tianjiang : public GameStartSkill
{
public:
    Tianjiang() : GameStartSkill("tianjiang")
    {
        view_as_skill = new TianjiangVS;
    }

    void onGameStart(ServerPlayer *player) const
    {
        QList<const EquipCard *> equips;
        Room *room = player->getRoom();

        foreach (int id, room->getDrawPile()) {
            const Card *card = Sanguosha->getCard(id);
            if (!card->isKindOf("EquipCard")) continue;
            const EquipCard *equip = qobject_cast<const EquipCard *>(card->getRealCard());
            int equip_index = static_cast<int>(equip->location());
            if (!player->hasEquipArea(equip_index) || player->getEquip(equip_index)) continue;
            equips << equip;
        }
        if (equips.isEmpty()) return;

        QList<int> get_equips;
        const EquipCard *equip1 = equips.at(qrand() % equips.length());
        get_equips << equip1->getEffectiveId();

        int index = static_cast<int>(equip1->location());
        foreach (const EquipCard *equip, equips) {
            if (static_cast<int>(equip->location()) == index)
                equips.removeOne(equip);
        }
        if (!equips.isEmpty()) {
            const EquipCard *equip2 = equips.at(qrand() % equips.length());
            get_equips << equip2->getEffectiveId();
        }

        if (get_equips.isEmpty()) return;
        room->sendCompulsoryTriggerLog(player, objectName(), true, true);
        CardMoveReason reason(CardMoveReason::S_REASON_PUT, player->objectName(), objectName(), QString());
        CardsMoveStruct move(get_equips, NULL, player, Player::DrawPile, Player::PlaceEquip, reason);
        room->moveCardsAtomic(move, true);
    }
};

ZhurenCard::ZhurenCard()
{
    target_fixed = true;
    handling_method = Card::MethodDiscard;
}

void ZhurenCard::ZhurenGetSlash(ServerPlayer *source) const
{
    QList<int> slashs;
    Room *room = source->getRoom();
    foreach (int id, room->getDrawPile()) {
        if (!Sanguosha->getCard(id)->isKindOf("Slash")) continue;
        slashs << id;
    }
    if (slashs.isEmpty()) return;
    int id = slashs.at(qrand() % slashs.length());
    room->obtainCard(source, id);
}

void ZhurenCard::use(Room *, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    const Card *card = Sanguosha->getCard(subcards.first());
    int number = card->getNumber();
    if (card->isKindOf("Lightning"))
        number = 13;
    int max_number = 85;
    if (number >= 5 && number <= 8)
        max_number = 90;
    else if (number >= 9 && number <= 12)
        max_number = 95;
    else if (number > 12)
        max_number = 100;

    int probability = qrand() % 100 + 1;
    if (probability > max_number)
        ZhurenGetSlash(source);
    else {
        QString name = "_hongduanqiang";
        if (card->isKindOf("Lightning"))
            name = "_tianleiren";
        else {
            if (card->getSuit() == Card::Club)
                name = "_shuibojian";
            else if (card->getSuit() == Card::Diamond)
                name = "_liecuidao";
            else if (card->getSuit() == Card::Spade)
                name = "_hunduwanbi";
        }

        int id = source->getDerivativeCard(name, Player::PlaceHand);
        if (id < 0)
            ZhurenGetSlash(source);
    }
}

class Zhuren : public OneCardViewAsSkill
{
public:
    Zhuren() :OneCardViewAsSkill("zhuren")
    {
        filter_pattern = ".|.|.|hand!";
        waked_skills = "_hongduanqiang,_tianleiren,_shuibojian,_liecuidao,_hunduwanbi";
    }

    const Card *viewAs(const Card *originalCard) const
    {
        ZhurenCard *c = new ZhurenCard();
        c->addSubcard(originalCard);
        return c;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("ZhurenCard");
    }
};

class Tianyun : public PhaseChangeSkill
{
public:
    Tianyun() : PhaseChangeSkill("tianyun")
    {
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive() && target->getPhase() == Player::RoundStart;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        int seat = player->getPlayerSeat(), turn = room->getTag("TurnLengthCount").toInt();
        if (seat != turn) return false;
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->isDead() || !p->hasSkill(this)) continue;

            QList<int> suits;
            foreach (const Card *c, p->getCards("h")) {
                int suit = (int)c->getSuit();
                if (suits.contains(suit)) continue;
                suits << suit;
            }
            int num = qMax(suits.length(), 1);

            if (!p->askForSkillInvoke(this, "tianyun:" + QString::number(num))) continue;
            p->peiyin(this);

            QList<int> ids = room->getNCards(num, false);
            QList<int> puts = room->askForGuanxing(p, ids);
            if (!puts.isEmpty() || p->isDead()) continue;

            ServerPlayer *t = room->askForPlayerChosen(p, room->getAlivePlayers(), objectName(), "@tianyun-draw:" + QString::number(num), true);
            if (!t) continue;
            room->doAnimate(1, p->objectName(), t->objectName());
            t->drawCards(num, objectName());
            room->loseHp(HpLostStruct(p, 1, objectName(), p));
        }
        return false;
    }
};

class TianyunInitial : public TriggerSkill
{
public:
    TianyunInitial() : TriggerSkill("#tianyun")
    {
        events  << AfterDrawNCards;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DrawStruct draw = data.value<DrawStruct>();
		if(draw.reason!="InitialHandCards") return false;
		QStringList suits;
        foreach (const Card *c, player->getCards("h"))
            suits << c->getSuitString();
        QList<const Card *> cards;
        foreach (int id, room->getDrawPile()) {
            const Card *c = Sanguosha->getCard(id);
            if (suits.contains(c->getSuitString())) continue;
            cards << c;
        }
        DummyCard *dummy = new DummyCard();
        dummy->deleteLater();
        while (cards.length()>0) {
            const Card *card = cards.at(qrand() % cards.length());
            dummy->addSubcard(card);
            foreach (const Card *c, cards) {
                if (c->getSuit() == card->getSuit())
                    cards.removeOne(c);
            }
        }
        if (dummy->subcardsLength() > 0) {
            room->sendCompulsoryTriggerLog(player, "tianyun", true, true);
            room->obtainCard(player, dummy, false);
        }
        return false;
    }
};

class Yuyan : public TriggerSkill
{
public:
    Yuyan() : TriggerSkill("yuyan")
    {
        events  << RoundStart << EventPhaseChanging;
        waked_skills = "tenyearfenyin";
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == RoundStart) {

            ServerPlayer *t = room->askForPlayerChosen(player, room->getAlivePlayers(), objectName(), "@yuyan-target", false);

            LogMessage log;
            log.type = "#ChoosePlayerWithSkill";
            log.from = player;
            log.to << t;
            log.arg = objectName();
            room->sendLog(log, player);

            log.type = "#InvokeSkill";
            room->sendLog(log, room->getOtherPlayers(player, true));

            room->doAnimate(1, player->objectName(), t->objectName(), QList<ServerPlayer *>() << player);

            room->notifySkillInvoked(player, objectName());
            player->peiyin(this);

            room->setPlayerMark(t, "&yuyan+#" + player->objectName() + "_lun", 1, QList<ServerPlayer *>() << player);
            room->setPlayerMark(t, "yuyan_hide_" + player->objectName() + "_lun", 1);
        } else {
            //if (player->isDead()) return false;
            if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
            if (!player->tag["YuyanFenyin"].toBool()) return false;
            player->tag.remove("YuyanFenyin");
            room->handleAcquireDetachSkills(player, "-tenyearfenyin");
        }
        return false;
    }
};

class YuyanEffect : public TriggerSkill
{
public:
    YuyanEffect() : TriggerSkill("#yuyan")
    {
        events  << EnterDying << RoundStart << Damage;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    int getPriority(TriggerEvent event) const
    {
        if (event == EnterDying)
            return 0;
		else if (event == RoundStart)
            return 5;
        return 2;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (event == EnterDying) {
            if (room->getTag("YuyanFirstDying").toBool()) return false;
            room->setTag("YuyanFirstDying", true);
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (player->getMark("&yuyan+#" + p->objectName() + "_lun") <= 0) continue;
                if (player->getMark("yuyan_hide_" + p->objectName() + "_lun") > 0) {
                    room->setPlayerMark(player, "yuyan_hide_" + p->objectName() + "_lun", 0);
                    room->setPlayerMark(player, "&yuyan+#" + p->objectName() + "_lun", 0);
                    room->setPlayerMark(player, "&yuyan+#" + p->objectName() + "_lun", 1);
                }
                if (p->isAlive()) {
                    room->sendCompulsoryTriggerLog(p, "yuyan", true, true);
                    if (!p->hasSkill("tenyearfenyin", true)) {
                        p->tag["YuyanFenyin"] = true;
                        room->handleAcquireDetachSkills(p, "tenyearfenyin");
                    }
                }
            }
        }else if (event == Damage) {
            if (room->getTag("YuyanFirstDamage").toBool()) return false;
            room->setTag("YuyanFirstDamage", true);
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (player->getMark("&yuyan+#" + p->objectName() + "_lun") <= 0) continue;
                if (player->getMark("yuyan_hide_" + p->objectName() + "_lun") > 0) {
                    room->setPlayerMark(player, "yuyan_hide_" + p->objectName() + "_lun", 0);
                    room->setPlayerMark(player, "&yuyan+#" + p->objectName() + "_lun", 0);
                    room->setPlayerMark(player, "&yuyan+#" + p->objectName() + "_lun", 1);
                }
                if (p->isAlive()) {
                    room->sendCompulsoryTriggerLog(p, "yuyan", true, true);
                    p->drawCards(2, "yuyan");
                }
            }
        } else{
            room->removeTag("YuyanFirstDying");
            room->removeTag("YuyanFirstDamage");
		}
        return false;
    }
};

class FanyinVS : public ZeroCardViewAsSkill
{
public:
    FanyinVS() : ZeroCardViewAsSkill("fanyin")
    {
        response_pattern = "@@fanyin";
    }

    const Card *viewAs() const
    {
        int id = Self->getMark("fanyin_id");
        const Card *c = Sanguosha->getCard(id);
        c->setFlags("fanyin_use_card");
        return c;
    }
};

class Fanyin : public PhaseChangeSkill
{
public:
    Fanyin() : PhaseChangeSkill("fanyin")
    {
        view_as_skill = new FanyinVS;
        waked_skills = "#fanyin,#fanyin-target";
    }

    int getCardId(Room *room, int number) const
    {
        int id = -1;
        QList<int> ids, pile = room->getDrawPile();
        if (pile.isEmpty()) return id;

        if (number >= 0) {
            foreach (int id, pile) {
                if (Sanguosha->getCard(id)->getNumber() == number)
                    ids << id;
            }
            if (!ids.isEmpty())
                id = ids.at(qrand() % ids.length());
        } else {
            int min = Sanguosha->getCard(pile.first())->getNumber();
            foreach (int id, pile) {
                int num = Sanguosha->getCard(id)->getNumber();
                if (num < min)
                    min = num;
            }
            foreach (int id, pile) {
                if (Sanguosha->getCard(id)->getNumber() == min)
                    ids << id;
            }
            if (!ids.isEmpty())
                id = ids.at(qrand() % ids.length());
        }
        return id;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Play) return false;
        if (room->getDrawPile().isEmpty()) return false;
        if (!player->askForSkillInvoke(this)) return false;
        player->peiyin(this);

        int number = -1;
        while(player->isAlive()) {
            int id = getCardId(room, number);
            if (id < 0) break;
            const Card *card = Sanguosha->getCard(id);
            number = 2 * card->getNumber();
            CardsMoveStruct move(id, NULL, Player::PlaceTable,
                CardMoveReason(CardMoveReason::S_REASON_TURNOVER, player->objectName(), objectName(), ""));
            room->moveCardsAtomic(move, true);

            room->setPlayerMark(player, "fanyin_id", id);
            try {
                if (card->targetFixed()) {
                    if (!player->canUse(card, player, true)
						|| !player->askForSkillInvoke("fanyin_targetfixed", "fanyin_targetfixed:" + card->objectName(), false)) {
                        room->addPlayerMark(player, "&fanyin_buff-Clear");
                        DummyCard *dummy = new DummyCard();
                        dummy->addSubcard(id);
                        CardMoveReason reason(CardMoveReason::S_REASON_NATURAL_ENTER, player->objectName(), objectName(), QString());
                        room->throwCard(dummy, reason, NULL);
                        delete dummy;
                    } else
                        room->useCard(CardUseStruct(card, player, player));
                } else {
                    if (!room->askForUseCard(player, "@@fanyin", "@fanyin:" + card->objectName(), -1, Card::MethodUse, !card->isKindOf("Slash"))) {
                        room->addPlayerMark(player, "&fanyin_buff-Clear");
                        DummyCard *dummy = new DummyCard();
                        dummy->addSubcard(id);
                        CardMoveReason reason(CardMoveReason::S_REASON_NATURAL_ENTER, player->objectName(), objectName(), QString());
                        room->throwCard(dummy, reason, NULL);
                        delete dummy;
                    }
                }
            }catch (TriggerEvent triggerEvent) {
                if (triggerEvent == TurnBroken || triggerEvent == StageChange) {
                    DummyCard *dummy = new DummyCard();
                    dummy->addSubcard(id);
                    CardMoveReason reason(CardMoveReason::S_REASON_NATURAL_ENTER, player->objectName(), objectName(), QString());
                    room->throwCard(dummy, reason, NULL);
                    delete dummy;
                }
                throw triggerEvent;
            }

            room->getThread()->delay();
        }
        return false;
    }
};

class FanyinEffect : public TriggerSkill
{
public:
    FanyinEffect() : TriggerSkill("#fanyin")
    {
        events << PreCardUsed;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->getMark("&fanyin_buff-Clear") > 0;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.card->isKindOf("BasicCard") || (use.card->isNDTrick() && !use.card->isKindOf("Nullification"))) {
            int mark = player->getMark("&fanyin_buff-Clear");
            room->setPlayerMark(player, "&fanyin_buff-Clear", 0);
            if (mark <= 0) return false;
            QList<ServerPlayer *> targets = room->getCardTargets(player, use.card, use.to);
            if (targets.isEmpty()) return false;
            player->tag["fanyinData"] = data;
            LogMessage log;
            log.to = room->askForPlayersChosen(player, targets, "fanyin", 0,
				mark, QString("@fanyin-extra:%1::%2").arg(use.card->objectName()).arg(mark), true);
            player->tag.remove("fanyinData");
            if (log.to.isEmpty()) return false;
            log.type = "#QiaoshuiAdd";
            log.from = player;
            log.card_str = use.card->toString();
            log.arg = "fanyin";
            room->sendLog(log);
            use.to.append(log.to);
            room->sortByActionOrder(use.to);
            data = QVariant::fromValue(use);
        }
        return false;
    }
};

class FanyinTargetMod : public TargetModSkill
{
public:
    FanyinTargetMod() : TargetModSkill("#fanyin-target")
    {
        frequency = NotFrequent;
        pattern = "^SkillCard";
    }

    int getDistanceLimit(const Player *, const Card *card, const Player *) const
    {
        if (card->hasFlag("fanyin_use_card"))
            return 1000;
        return 0;
    }
};

class Peiqi : public MasochismSkill
{
public:
    Peiqi() : MasochismSkill("peiqi")
    {
    }

    void onDamaged(ServerPlayer *player, const DamageStruct &) const
    {
        Room *room = player->getRoom();
        if (!room->canMoveField() || !player->askForSkillInvoke(this)) return;
        player->peiyin(this);
        room->moveField(player, objectName());

        foreach (ServerPlayer *p, room->getAllPlayers()) {
            foreach (ServerPlayer *pp, room->getOtherPlayers(p)) {
                if (!p->inMyAttackRange(pp) || !pp->inMyAttackRange(p))
                    return;
            }
        }
        room->moveField(player, objectName(), true);
    }
};

class Wumei : public TriggerSkill
{
public:
    Wumei() : TriggerSkill("wumei")
    {
        events << EventPhaseChanging << EventPhaseStart << TurnStarted;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseChanging) {
            if (data.value<PhaseChangeStruct>().to == Player::NotActive) {
                if (!room->getTag("WumeiExtraTurn_" + player->objectName()).toBool()) return false;
                room->removeTag("WumeiExtraTurn_" + player->objectName());

                foreach (ServerPlayer *p, room->getAllPlayers()) {
                    int hp = p->getMark("wumeiHP-Clear");
                    hp = qMin(p->getMaxHp(), hp);
                    room->setPlayerProperty(p, "hp", hp);
                }
            }
        } else if (event == EventPhaseStart) {
            if (!room->getTag("WumeiExtraTurn_" + player->objectName()).toBool()) return false;
            if (player->getPhase() != Player::RoundStart) return false;
            foreach (ServerPlayer *p, room->getAllPlayers())
                room->setPlayerMark(p, "wumeiHP-Clear", p->getHp());
        } else if (event == TurnStarted) {
            //尝试过载change.to == Player::RoundStart时询问技能，结果兵和乐出了bug：如果对自己用，两个回合对应的阶段都跳过了
            if (player->isDead() || !player->hasSkill(this) || player->getMark("wumeiUsed_lun") > 0) return false;
            ServerPlayer *t = room->askForPlayerChosen(player, room->getAllPlayers(), objectName(), "@wumei-target", true, true);
            if (!t) return false;
            player->peiyin(this);
            room->addPlayerMark(player, "wumeiUsed_lun");
            room->setTag("WumeiExtraTurn_" + t->objectName(), true);
            t->gainAnExtraTurn();
        }
        return false;
    }
};

class Zhanmeng : public TriggerSkill
{
public:
    Zhanmeng() : TriggerSkill("zhanmeng")
    {
        events << CardUsed << CardResponded;
        waked_skills = "#zhanmeng";
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!room->hasCurrent()) return false;

        const Card *c = NULL;
        if (event == CardUsed)
            c = data.value<CardUseStruct>().card;
        else {
            CardResponseStruct res = data.value<CardResponseStruct>();
            if (!res.m_isUse) return false;
            c = res.m_card;
        }
        if (!c || c->isKindOf("SkillCard")) return false;

        int last_turn = room->getTag("Global_AllTurnsNum").toInt() - 1;
        QString turn = QString::number(last_turn), name = c->objectName();
        QStringList used_names = room->getTag("ZhanmengRecord_" + turn).toStringList(), choices;
        if (c->isKindOf("Slash"))
            name = "slash";

        if (!used_names.contains(name) && last_turn > 0 && player->getMark("zhanmeng_last-Clear") <= 0)
            choices << "last";

        if (player->getMark("zhanmeng_next-Clear") <= 0)
            choices << "next";

        if (player->getMark("zhanmeng_discard-Clear") <= 0) {
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (p->isNude()) continue;
                choices << "discard";
                break;
            }
        }

        if (choices.isEmpty()) return false;
        choices << "cancel";

        QString choice = room->askForChoice(player, objectName(), choices.join("+"), data);
        if (choice == "cancel") return false;
        room->addPlayerMark(player, "zhanmeng_" + choice + "-Clear");

        LogMessage log;
        log.type = "#InvokeSkill";
        log.from = player;
        log.arg = objectName();
        room->sendLog(log);
        room->notifySkillInvoked(player, objectName());
        player->peiyin(this);

        if (choice == "last") {
			QList<int> card_ids;
            foreach (int id, room->getDrawPile()) {
                const Card *c = Sanguosha->getCard(id);
                if (!(c->isDamageCard() && !c->isKindOf("DelayedTrick")))
                    card_ids << id;
            }
            if (card_ids.isEmpty()) return false;
            int id = card_ids.at(qrand() % card_ids.length());
            room->obtainCard(player, id, true);
        } else if (choice == "next") {
            QString now_turn = QString::number(last_turn + 1);
            room->addPlayerMark(player, "&zhanmeng_record+" + name + "+#" + now_turn);
        } else {
            QList<ServerPlayer *> targets;
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (p->isNude()) continue;
                targets << p;
            }
            if (targets.isEmpty()) return false;

            ServerPlayer *t = room->askForPlayerChosen(player, targets, objectName(), "@zhanmeng-target");
            room->doAnimate(1, player->objectName(), t->objectName());
            const Card *discard = room->askForDiscard(t, objectName(), 2, 2, false, true, "@zhanmeng-discard");
            if (!discard) return false;

            int number = 0;
            foreach (int id, discard->getSubcards())
                number += Sanguosha->getCard(id)->getNumber();
            if (number <= 10) return false;
            room->damage(DamageStruct(objectName(), player, t, 1, DamageStruct::Fire));
        }
        return false;
    }
};

class ZhanmengEffect : public TriggerSkill
{
public:
    ZhanmengEffect() : TriggerSkill("#zhanmeng")
    {
        events << CardFinished << EventPhaseChanging << PreCardUsed << PreCardResponded;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *, QVariant &data) const
    {
        if (event == CardFinished) {
            if (!room->hasCurrent()) return false;
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->isKindOf("SkillCard")) return false;
			int last_turn = room->getTag("Global_AllTurnsNum").toInt() - 1;
			QString turn = QString::number(last_turn), name = use.card->objectName();
            if (use.card->isKindOf("Slash")) name = "slash";
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                int mark = p->getMark("&zhanmeng_record+" + name + "+#" + turn);
                if (mark <= 0) continue;
                room->setPlayerMark(p, "&zhanmeng_record+" + name + "+#" + turn, 0);
                for (int i = 0; i < mark; i++) {
                    if (p->isDead()) break;
                    room->sendCompulsoryTriggerLog(p, "zhanmeng", true, true);

                    QList<int> card_ids;
                    foreach (int id, room->getDrawPile()) {
                        const Card *c = Sanguosha->getCard(id);
                        if (c->isDamageCard() && !c->isKindOf("DelayedTrick"))
                            card_ids << id;
                    }
                    if (card_ids.isEmpty()) continue;
                    int id = card_ids.at(qrand() % card_ids.length());
                    room->obtainCard(p, id, true);
                }
            }
        }else if (event == EventPhaseChanging) {
            if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
			int last_turn = room->getTag("Global_AllTurnsNum").toInt() - 1;
			QString turn = QString::number(last_turn);
            foreach (ServerPlayer *p, room->getAllPlayers(true)) {
                foreach (QString mark, p->getMarkNames()) {
                    if (!mark.startsWith("&zhanmeng_record+") || !mark.endsWith(turn)) continue;
                    room->setPlayerMark(p, mark, 0);
                }
            }
        }else{
			if (!room->hasCurrent()) return false;
			const Card *c = NULL;
			if (event == PreCardUsed)
				c = data.value<CardUseStruct>().card;
			else {
				CardResponseStruct res = data.value<CardResponseStruct>();
				if (!res.m_isUse) return false;
				c = res.m_card;
			}
			if (!c || c->isKindOf("SkillCard")) return false;
	
			QString turn = QString::number(room->getTag("Global_AllTurnsNum").toInt()), name = c->objectName();
			QStringList used_names = room->getTag("ZhanmengRecord_" + turn).toStringList();
			if (c->isKindOf("Slash")) name = "slash";
			if (used_names.contains(name)) return false;
			used_names << name;
			room->setTag("ZhanmengRecord_" + turn, used_names);
		}
        return false;
    }
};

XiangmianCard::XiangmianCard()
{
}

bool XiangmianCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && to_select != Self && to_select->getMark("xiangmianTarget-Keep") <= 0;
}

void XiangmianCard::onEffect(CardEffectStruct &effect) const
{
    ServerPlayer *from = effect.from, *to = effect.to;
    Room *room = from->getRoom();
    room->addPlayerMark(to, "xiangmianTarget-Keep");

    JudgeStruct judge;
    judge.who = to;
    judge.reason = "xiangmian";
    judge.play_animation = false;
    judge.pattern = ".";
    room->judge(judge);

    if (to->isDead()) return;

    QStringList patterns = judge.pattern.split("|");
    QString mark = QString("&xiangmianDebuff+%1+%2").arg(patterns[1] + "_char").arg(patterns[2]);
    room->addPlayerMark(to, mark);
}

class XiangmianVS : public ZeroCardViewAsSkill
{
public:
    XiangmianVS() : ZeroCardViewAsSkill("xiangmian")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("XiangmianCard");
    }

    const Card *viewAs() const
    {
        return new XiangmianCard;
    }
};

class Xiangmian : public TriggerSkill
{
public:
    Xiangmian() : TriggerSkill("xiangmian")
    {
        events << FinishJudge << CardFinished;
        view_as_skill = new XiangmianVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == FinishJudge) {
            JudgeStruct *judge = data.value<JudgeStruct *>();
            if (judge->reason != objectName()) return false;
            judge->pattern = QString(".|%1|%2").arg(judge->card->getSuitString()).arg(judge->card->getNumber());
        } else {
            if (player->isDead()) return false;
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card || use.card->isKindOf("SkillCard")) return false;
            room->addPlayerMark(player, "xiangmian_times");

            QString suit_str = use.card->getSuitString() + "_char", number_str = QString::number(player->getMark("xiangmian_times"));
            foreach (QString mark, player->getMarkNames()) {
                if (player->isDead()) break;
                if (!mark.startsWith("&xiangmianDebuff+") || player->getMark(mark) <= 0) continue;
                QStringList marks = mark.split("+");
                if (marks.length() != 3) continue;
                if (marks[1] != suit_str && marks.last() != number_str) continue;

                int num = player->getMark(mark);
                room->setPlayerMark(player, mark, 0);

                for (int i = 0; i < num; i++) {
                    if (player->isDead() || player->getHp() <= 0) break;
                    LogMessage log;
                    log.type = "#ZhenguEffect";
                    log.from = player;
                    log.arg = objectName();
                    room->sendLog(log);
                    room->loseHp(HpLostStruct(player, player->getHp(), objectName(), player));
                }
            }
        }
        return false;
    }
};

class Tianji : public TriggerSkill
{
public:
    Tianji() : TriggerSkill("tianji")
    {
        events << CardsMoveOneTime;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (move.to_place != Player::DiscardPile) return false;
        if (move.reason.m_reason != CardMoveReason::S_REASON_JUDGEDONE) return false;
        CardUseStruct use = move.reason.m_useStruct;
        if (!use.card) return false;

        QList<int> type_ids, suit_ids, number_ids;

        foreach (int id, room->getDrawPile()) {
            const Card *c = Sanguosha->getCard(id);
            if (c->getTypeId() == use.card->getTypeId())
                type_ids << id;
            if (c->getSuit() == use.card->getSuit())
                suit_ids << id;
            if (c->getNumber() == use.card->getNumber())
                number_ids << id;
        }

        room->sendCompulsoryTriggerLog(player, this);

        DummyCard *dummy = new DummyCard;
        dummy->deleteLater();

        if (!type_ids.isEmpty()) {
            int id = type_ids.at(qrand() % type_ids.length());
            dummy->addSubcard(id);
			suit_ids.removeOne(id);
			number_ids.removeOne(id);
        }
        if (!suit_ids.isEmpty()) {
            int id = suit_ids.at(qrand() % suit_ids.length());
            dummy->addSubcard(id);
			number_ids.removeOne(id);
        }
        if (!number_ids.isEmpty()) {
            int id = number_ids.at(qrand() % number_ids.length());
            dummy->addSubcard(id);
        }
        if (dummy->subcardsLength() > 0)
            room->obtainCard(player, dummy);
        return false;
    }
};

class Cansi : public PhaseChangeSkill
{
public:
    Cansi() : PhaseChangeSkill("cansi")
    {
        waked_skills = "#cansi";
        frequency = Compulsory;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Start) return false;
        ServerPlayer *t = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@cansi-target", false, true);
        player->peiyin(this);
        QList<ServerPlayer *> players;
        players << player << t;
        room->sortByActionOrder(players);
        foreach (ServerPlayer *p, players) {
            if (p->isDead()) continue;
            room->recover(p, RecoverStruct(objectName(), player));
        }

        if (player->isDead() || t->isDead()) return false;

        Slash *slash = new Slash(Card::NoSuit, 0);
        slash->setSkillName("_cansi");
        slash->deleteLater();
        room->setCardFlag(slash, "YUANBEN");
        room->setCardFlag(slash, "cansiTarget_" + t->objectName());
        room->setCardFlag(slash, "cansiUser_" + player->objectName());
        if (player->canSlash(t, slash, false))
            room->useCard(CardUseStruct(slash, player, t));

        if (player->isDead() || t->isDead()) return false;

        Duel *duel = new Duel(Card::NoSuit, 0);
        duel->setSkillName("_cansi");
        duel->deleteLater();
        room->setCardFlag(duel, "YUANBEN");
        room->setCardFlag(duel, "cansiTarget_" + t->objectName());
        room->setCardFlag(duel, "cansiUser_" + player->objectName());
        if (player->canUse(duel, t, true))
            room->useCard(CardUseStruct(duel, player, t));

        if (player->isDead() || t->isDead()) return false;

        FireAttack *fa = new FireAttack(Card::NoSuit, 0);
        fa->setSkillName("_cansi");
        fa->deleteLater();
        room->setCardFlag(fa, "YUANBEN");
        room->setCardFlag(fa, "cansiTarget_" + t->objectName());
        room->setCardFlag(fa, "cansiUser_" + player->objectName());
        if (player->canUse(fa, t, true))
            room->useCard(CardUseStruct(fa, player, t));
        return false;
    }
};

class CansiDraw : public MasochismSkill
{
public:
    CansiDraw() : MasochismSkill("#cansi")
    {
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    void onDamaged(ServerPlayer *player, const DamageStruct &damage) const
    {
        if (!damage.card || !damage.card->hasFlag("cansiTarget_" + player->objectName())) return;
        if (damage.card->getSkillName() != "cansi" && !damage.card->hasFlag("cansi_used_slash")) return;
		QString name;
		foreach (QString flag, damage.card->getFlags()) {
			if (!flag.startsWith("cansiUser_")) continue;
			QStringList flags = flag.split("_");
			if (flags.length() != 2) continue;
			name = flags.last();
			break;
		}
		if (name.isEmpty()) return;
		Room *room = player->getRoom();
		ServerPlayer *p = room->findChild<ServerPlayer *>(name);
		if (!p || p->isDead() || !p->hasSkill("cansi")) return;
		room->sendCompulsoryTriggerLog(p, "cansi", true, true);
		p->drawCards(2 * damage.damage, "cansi");
    }
};

class Fozong : public PhaseChangeSkill
{
public:
    Fozong() : PhaseChangeSkill("fozong")
    {
        frequency = Compulsory;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Play) return false;
        int put = player->getHandcardNum() - 7;
        if (put <= 0) return false;

        room->sendCompulsoryTriggerLog(player, this);

        const Card *c = room->askForExchange(player, objectName(), put, put, false, "@fozong-put:" + QString::number(put));
        player->addToPile(objectName(), c);

        QList<int> pile = player->getPile(objectName());
        if (pile.length() < 7) return false;

        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (pile.isEmpty()) break;
            if (p->isDead()) continue;
            room->fillAG(pile, p);
            p->tag["FozongTarget"] = QVariant::fromValue(player);
            int id = room->askForAG(p, pile, true, objectName(), "@fozong-ag:" + player->objectName());
            p->tag.remove("FozongTarget");
            room->clearAG(p);
            if (id < 0)
                room->loseHp(HpLostStruct(player, 1, objectName(), p));
            else {
                pile.removeOne(id);
                room->obtainCard(p, id);
                room->recover(player, RecoverStruct(objectName(), p));
            }
        }
        return false;
    }
};

TenyearLianjiCard::TenyearLianjiCard()
{
}

void TenyearLianjiCard::onEffect(CardEffectStruct &effect) const
{
    if (!effect.to->hasWeaponArea()) return;
    Room *room = effect.from->getRoom();
    QList<const Card *> weapons;
    foreach (int id, room->getDrawPile()) {
        const Card *card = Sanguosha->getCard(id);
        if (!card->isKindOf("Weapon")) continue;
        if (!effect.to->canUse(card)) continue;
        weapons << card;
    }
    if (weapons.isEmpty()) return;

    const Card *weapon = weapons.at(qrand() % weapons.length());
    room->useCard(CardUseStruct(weapon, effect.to, effect.to));

    if (effect.to->isDead()) return;

    effect.to->tag["tenyearlianji_weapon"] = QVariant::fromValue(weapon); //FOR AI
    CardUseStruct use = room->askForUseSlashToStruct(effect.to, room->getOtherPlayers(effect.from),
                                                     "@tenyearlianji-slash:" + effect.from->objectName());
    effect.to->tag.remove("tenyearlianji_weapon");

    if (use.card) {
        room->addPlayerMark(effect.from, "tenyearlianji_choice_1");
        if (effect.to->isDead() || !effect.to->hasCard(weapon)) return;
        QList<ServerPlayer *> tos;
        foreach (ServerPlayer *p, use.to) {
            if (!room->getAlivePlayers().contains(p)) continue;
            tos << p;
        }
        if (tos.isEmpty()) return;
        ServerPlayer *to = room->askForPlayerChosen(effect.to, tos, "tenyearlianji", "@tenyearlianji-give:" + weapon->objectName());
        room->giveCard(effect.to, to, weapon, "tenyearlianji", true);
    } else {
        room->addPlayerMark(effect.from, "tenyearlianji_choice_2");
        if (effect.from->isDead() || effect.to->isDead()) return;
        Card *slash = Sanguosha->cloneCard("slash");
        slash->setSkillName("_tenyearlianji");
        slash->deleteLater();
        if (effect.from->canUse(slash, effect.to))
            room->useCard(CardUseStruct(slash, effect.from, effect.to));
        if (effect.to->isAlive() && effect.to->hasCard(weapon) && effect.from->isAlive())
            room->giveCard(effect.to, effect.from, weapon, "tenyearlianji", true);
    }
}

class TenyearLianji : public OneCardViewAsSkill
{
public:
    TenyearLianji() : OneCardViewAsSkill("tenyearlianji")
    {
        filter_pattern = ".|.|.|hand!";
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("TenyearLianjiCard");
    }

    const Card *viewAs(const Card *originalcard) const
    {
        TenyearLianjiCard *card = new TenyearLianjiCard;
        card->addSubcard(originalcard);
        return card;
    }
};

class TenyearMoucheng : public PhaseChangeSkill
{
public:
    TenyearMoucheng() : PhaseChangeSkill("tenyearmoucheng")
    {
        frequency = Wake;
        waked_skills = "tenyearjingong";
    }

    bool canWake(TriggerEvent, ServerPlayer *player, QVariant &, Room *) const
    {
        if (player->getPhase() != Player::Start || player->getMark(objectName()) > 0) return false;
        if (player->canWake(objectName())) return true;
        return player->getMark("tenyearlianji_choice_1") >0 && player->getMark("tenyearlianji_choice_2") > 0;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        room->sendCompulsoryTriggerLog(player, objectName(), true, true);
        room->doSuperLightbox(player, "tenyearmoucheng");
        room->setPlayerMark(player, "tenyearmoucheng", 1);

        if (room->changeMaxHpForAwakenSkill(player, 0, objectName()))
            room->handleAcquireDetachSkills(player, "-tenyearlianji|tenyearjingong");
        return false;
    }
};

class Weicheng : public TriggerSkill
{
public:
    Weicheng() : TriggerSkill("weicheng")
    {
        events << CardsMoveOneTime;
        frequency = Frequent;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (!move.from || move.from != player || !move.to || move.to == player || player->isDead()) return false;
        if (!move.from_places.contains(Player::PlaceHand) || move.to_place != Player::PlaceHand) return false;
        if (player->getHandcardNum() >= player->getHp()) return false;
        if (!player->askForSkillInvoke(this)) return false;
        room->broadcastSkillInvoke(objectName());
        player->drawCards(1, objectName());
        return false;
    }
};

DaoshuCard::DaoshuCard()
{
}

bool DaoshuCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *) const
{
    return targets.isEmpty() && !to_select->isKongcheng();
}

void DaoshuCard::onEffect(CardEffectStruct &effect) const
{
    Room *room = effect.from->getRoom();
    Card::Suit suit = room->askForSuit(effect.from, "daoshu");

    LogMessage log;
    log.type = "#ChooseSuit";
    log.from = effect.from;
    log.arg = Card::Suit2String(suit);
    room->sendLog(log);

    if (effect.to->isKongcheng()) return;
    int id = room->askForCardChosen(effect.from, effect.to, "h", "daoshu");
    CardMoveReason reason(CardMoveReason::S_REASON_EXTRACTION, effect.from->objectName());
    const Card *card = Sanguosha->getCard(id);
    room->obtainCard(effect.from, card, reason, true);

    if (effect.from->isDead() || effect.to->isDead()) return;
    if (card->getSuit() == suit) {
        room->damage(DamageStruct("daoshu", effect.from, effect.to));
        int times = effect.from->usedTimes("DaoshuCard");
        if (times > 0)
            room->addPlayerHistory(effect.from, "DaoshuCard", -times);
    } else {
        QList<const Card *> cards;
        foreach (const Card *c, effect.from->getCards("h")) {
            if (c->getSuit() != card->getSuit()) {
                cards << c;
            }
        }
        if (cards.isEmpty())
            room->showAllCards(effect.from);
        else {
            QStringList data;
            data << effect.to->objectName() << card->getSuitString();
            const Card *give = room->askForCard(effect.from, ".|^" + card->getSuitString() + "|.|hand!", "daoshu-give:" + effect.to->objectName(),
                                                data, Card::MethodNone);

            if (!give)
                give = cards.at(qrand() % cards.length());

            CardMoveReason reason(CardMoveReason::S_REASON_GIVE, effect.from->objectName(), effect.to->objectName(), "daoshu", QString());
            room->obtainCard(effect.to, give, reason, true);
        }
    }
}

class Daoshu : public ZeroCardViewAsSkill
{
public:
    Daoshu() : ZeroCardViewAsSkill("daoshu")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("DaoshuCard");
    }

    const Card *viewAs() const
    {
        DaoshuCard *card = new DaoshuCard;
        return card;
    }
};

class Zhongjie : public TriggerSkill
{
public:
    Zhongjie() : TriggerSkill("zhongjie")
    {
        events << Dying;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DyingStruct dying = data.value<DyingStruct>();
        if (!dying.who || !dying.hplost) return false;
        if (player->getMark("zhongjie_used_lun") > 0) return false;
        if (!player->askForSkillInvoke(this, dying.who)) return false;
        player->peiyin(this);
        room->addPlayerMark(player, "zhongjie_used_lun");
        room->recover(dying.who, RecoverStruct("zhongjie", player));
        dying.who->drawCards(1, objectName());
        return false;
    }
};

SushouCard::SushouCard()
{
    will_throw = false;
    handling_method = Card::MethodNone;
    target_fixed = true;
}

void SushouCard::onUse(Room *, CardUseStruct &) const
{
}

class SushouVS : public ViewAsSkill
{
public:
    SushouVS() : ViewAsSkill("sushou")
    {
        response_pattern = "@@sushou";
        expand_pile = "#sushou";
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        if (selected.length() < 2 * Self->getPile("#sushou").length() && selected.length() < 2 * Self->getLostHp())
            return !to_select->isEquipped();
        return false;
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        int hand = 0, pile = 0;
        foreach (const Card *card, cards) {
            if (Self->getHandcards().contains(card))
                hand++;
            else if (Self->getPile("#sushou").contains(card->getEffectiveId()))
                pile++;
        }

        if (hand == pile && hand <= Self->getLostHp()) {
            SushouCard *c = new SushouCard;
            c->addSubcards(cards);
            return c;
        }
        return NULL;
    }
};

class Sushou : public PhaseChangeSkill
{
public:
    Sushou() : PhaseChangeSkill("sushou")
    {
        view_as_skill = new SushouVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive() && target->getPhase() == Player::Play;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            int hand = player->getHandcardNum();
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (p->getHandcardNum() >= hand)
                    return false;
            }

            if (p->isDead() || !p->hasSkill(this)) continue;
            if (!p->askForSkillInvoke(this, player)) continue;
            p->peiyin(this);

            room->loseHp(HpLostStruct(p, 1, objectName(), p));
            p->drawCards(p->getLostHp(), objectName());

            if (p->isDead() || p->hasFlag("CurrentPlayer")) continue;

            ServerPlayer *current = room->getCurrent();
            if (!current || current->isDead()) continue;
            hand = current->getHandcardNum() / 2;
            if (hand <= 0) continue;

            QList<int> cards;
            for (int i = 0; i < hand; ++i) {
				int id = room->askForCardChosen(p, current, "h", objectName(), false, Card::MethodNone, cards);
				if(id<0) break;
                cards << id;
            }

            hand = cards.length();

            LogMessage log;
            log.type = "$SushouWatch";
            log.from = p;
            log.to << current;
            log.arg = QString::number(hand);
            log.card_str = ListI2S(cards).join("+");
            room->sendLog(log, p);

            log.type = "#SushouWatch";
            room->sendLog(log, room->getOtherPlayers(p, true));

            hand = qMin(hand, p->getLostHp());
            room->notifyMoveToPile(p, cards, objectName(), Player::PlaceHand, true);
            const Card *c = room->askForUseCard(p, "@@sushou", "@sushou:" + QString::number(hand));
            room->notifyMoveToPile(p, cards, objectName(), Player::PlaceHand, false);
            if (!c || c->subcardsLength() <= 0) continue;

            QList<int> other, self;
            foreach (int id, c->getSubcards()) {
                if (cards.contains(id))
                    other << id;
                else
                    self << id;
            }

            foreach (ServerPlayer *q, room->getAlivePlayers()) {
                if (q != p && q != current) {
                    JsonArray arr;
                    arr << p->objectName() << current->objectName();
                    room->doNotify(q, QSanProtocol::S_COMMAND_EXCHANGE_KNOWN_CARDS, arr);
                }
            }
            QList<CardsMoveStruct> exchangeMove;
            CardsMoveStruct move1(self, p, current, Player::PlaceHand, Player::PlaceHand,
                CardMoveReason(CardMoveReason::S_REASON_SWAP, p->objectName(), current->objectName(), objectName(), QString()));
            CardsMoveStruct move2(other, current, p, Player::PlaceHand, Player::PlaceHand,
                CardMoveReason(CardMoveReason::S_REASON_SWAP, current->objectName(), p->objectName(), objectName(), QString()));
            exchangeMove.push_back(move1);
            exchangeMove.push_back(move2);
            room->moveCardsAtomic(exchangeMove, false);

            LogMessage log2;
            log2.type = "#SushouExchange";
            log2.from = p;
            log2.to << current;
            log2.arg = QString::number(self.length());
            room->sendLog(log2);
        }
        return false;
    }
};

class TenyearPoyuan : public TriggerSkill
{
public:
    TenyearPoyuan() : TriggerSkill("tenyearpoyuan")
    {
        events << GameStart << EventPhaseStart;
        waked_skills = "_tenyearpiliche,#tenyearpoyuan-fake-move";
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart && player->getPhase() != Player::RoundStart) return false;

        if (!player->getTreasure() || player->getTreasure()->objectName() != "_tenyearpiliche") {
            if (!player->canDiscard(player, "he") || !room->askForCard(player, "..", "@tenyearpoyuan-discard", data, objectName())) return false;
            player->peiyin(this);

            int id = player->getDerivativeCard("_tenyearpiliche", Player::PlaceHand);
            if (id < 0 || player->isDead()) return false;

            QList<CardsMoveStruct> exchangeMove;
            CardsMoveStruct move1(id, player, Player::PlaceEquip,
                CardMoveReason(CardMoveReason::S_REASON_PUT, player->objectName()));
            exchangeMove.push_back(move1);
            if (player->getTreasure()) {
                CardsMoveStruct move2(player->getTreasure()->getEffectiveId(), NULL, Player::DiscardPile,
                    CardMoveReason(CardMoveReason::S_REASON_CHANGE_EQUIP, player->objectName()));
                exchangeMove.push_back(move2);
            }
            if (exchangeMove.isEmpty()) return false;
            room->moveCardsAtomic(exchangeMove, true);
        } else {
            QList<ServerPlayer *> targets;
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (player->canDiscard(p, "e"))
                    targets << p;
            }
            if (targets.isEmpty()) return false;

            ServerPlayer *t = room->askForPlayerChosen(player, targets, objectName(), "@tenyearpoyuan-invoke", true, true);
            if (!t) return false;
            player->peiyin(this);

            QList<int> cards;
            for (int i = 0; i < 2; ++i) {
                if (t->getEquips().length()<=i) break;
                int id = room->askForCardChosen(player, t, "e", objectName(), false, Card::MethodDiscard, cards);
				if(id<0) break;
                cards << id;
            }
            DummyCard dummy(cards);
            room->throwCard(&dummy, t, player);
        }
        return false;
    }
};

class TenyearHuaceVS : public OneCardViewAsSkill
{
public:
    TenyearHuaceVS() : OneCardViewAsSkill("tenyearhuace")
    {
        response_or_use = true;
    }

    bool viewFilter(const Card *to_select) const
    {
        if (to_select->isEquipped()) return false;
        const Card *c = Self->tag.value("tenyearhuace").value<const Card *>();
        if (c) {
            Card *dc = Sanguosha->cloneCard(c);
            if (dc) {
                dc->addSubcard(to_select);
                dc->setCanRecast(false);
                dc->deleteLater();
                return dc->isAvailable(Self);
            }
        }
        return false;
    }

    const Card *viewAs(const Card *card) const
    {
        const Card *c = Self->tag.value("tenyearhuace").value<const Card *>();
        if (c) {
            Card *dc = Sanguosha->cloneCard(c->objectName());
            dc->setSkillName(objectName());
            dc->addSubcard(card);
            return dc;
        }
        return NULL;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("TenyearHuaceCard");
    }
};

class TenyearHuace : public TriggerSkill
{
public:
    TenyearHuace() : TriggerSkill("tenyearhuace")
    {
        events << RoundStart << PreCardUsed;
        view_as_skill = new TenyearHuaceVS;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    QDialog *getDialog() const
    {
        return GuhuoDialog::getInstance("tenyearhuace", false);
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == RoundStart) {
            foreach (QString mark, player->getMarkNames()) {
                if (!mark.startsWith("tenyearhuace_guhuo_remove_")) continue;
                room->setPlayerMark(player, mark, 0);
            }
            QString str = player->tag["TenyearHuaceRecord"].toString();
            if (str.isEmpty()) return false;

            QStringList strlist = str.split("+");
            player->tag.remove("TenyearHuaceRecord");

            foreach (QString name, strlist)
                room->addPlayerMark(player, "tenyearhuace_guhuo_remove_" + name);
        } else {
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card->isNDTrick()) return false;
            QString name = use.card->objectName();
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                QString str = p->tag["TenyearHuaceRecord"].toString();
                QStringList strlist;
                if (!str.isEmpty())
                    strlist = str.split("+");
                if (strlist.contains(name)) continue;
                strlist << name;
                p->tag["TenyearHuaceRecord"] = strlist.join("+");
            }
        }
        return false;
    }
};

JianjiYHCard::JianjiYHCard()
{
}

bool JianjiYHCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    if (targets.length() >= Self->getAttackRange()) return false;
    if (targets.isEmpty()) return true;
    foreach (const Player *p, targets) {
        if (p->isAdjacentTo(to_select))
            return true;
    }
    return false;
}

void JianjiYHCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const
{
    foreach (ServerPlayer *p, targets) {
        if (p->isDead() || p->isNude()) continue;
        room->askForDiscard(p, "jianjiyh", 1, 1, false, true);
    }
    if (source->isDead() || targets.length() == 1) return;

    int hand = targets.first()->getHandcardNum();
    QList<ServerPlayer *> maxcards;
    foreach (ServerPlayer *p, targets)
        hand = qMax(hand, p->getHandcardNum());
    foreach (ServerPlayer *p, targets) {
        if (p->getHandcardNum() == hand)
            maxcards << p;
    }
    if (maxcards.isEmpty()) return;

    ServerPlayer *maxcard = room->askForPlayerChosen(source, maxcards, "jianjiyh", "@jianjiyh-target");
    LogMessage log;
    log.type = "#JianjiYHSlash";
    log.from = maxcard;
    room->sendLog(log);

    Slash *slash = new Slash(Card::NoSuit, 0);
    slash->setSkillName("_jianjiyh");
    slash->deleteLater();
    bool ask = false;
    foreach (ServerPlayer *p, targets) {
        if (p == maxcard || p->isDead()) continue;
        if (!maxcard->canSlash(p, slash, false)) continue;
        ask = true;
        break;
    }
    if (!ask) return;

    try {
        room->setPlayerFlag(maxcard, "slashTargetFix");
        foreach (ServerPlayer *p, targets) {
            room->setPlayerFlag(p, "SlashAssignee");
            room->setPlayerFlag(p, "jianjiyhTarget");
        }
        room->askForUseCard(maxcard, "@@jianjiyh", "@jianjiyh");
        room->setPlayerFlag(maxcard, "-slashTargetFix");
        foreach (ServerPlayer *p, targets) {
            room->setPlayerFlag(p, "-jianjiyhTarget");
            room->setPlayerFlag(p, "-SlashAssignee");
        }
    }catch (TriggerEvent triggerEvent) {
        if (triggerEvent == TurnBroken || triggerEvent == StageChange) {
            foreach (ServerPlayer *p, targets)
                room->setPlayerFlag(p, "-jianjiyhTarget");
        }
    }
}

class JianjiYH : public ZeroCardViewAsSkill
{
public:
    JianjiYH() : ZeroCardViewAsSkill("jianjiyh")
    {
        waked_skills = "#jianjiyh";
        response_pattern = "@@jianjiyh";
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("JianjiYHCard");
    }

    const Card *viewAs() const
    {
        if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_PLAY)
            return new JianjiYHCard;
        else {
            QString pattern = Sanguosha->currentRoomState()->getCurrentCardUsePattern();
            if (pattern == "@@jianjiyh") {
                Slash *slash = new Slash(Card::NoSuit, 0);
                slash->setSkillName("_jianjiyh");
                return slash;
            }
        }
        return NULL;
    }
};

class JianjiYHTargetMod : public TargetModSkill
{
public:
    JianjiYHTargetMod() : TargetModSkill("#jianjiyh")
    {
        frequency = NotFrequent;
    }

    int getDistanceLimit(const Player *, const Card *card, const Player *to) const
    {
        if (card->getSkillName() == "jianjiyh" && to && to->hasFlag("jianjiyhTarget"))
            return 1000;
        return 0;
    }
};

class Yuanmo : public TriggerSkill
{
public:
    Yuanmo() : TriggerSkill("yuanmo")
    {
        events << EventPhaseStart << Damaged;
        waked_skills = "#yuanmo";
    }

    void changeMark(ServerPlayer *player, bool add) const
    {
        Room *room = player->getRoom();
        int jia = player->getMark("&yuanmo_add"), jian = player->getMark("&yuanmo_reduce");
        if (add) {
            if (jian > 0)
                room->removePlayerMark(player, "&yuanmo_reduce");
            else
                room->addPlayerMark(player, "&yuanmo_add");
        } else {
            if (jia > 0)
                room->removePlayerMark(player, "&yuanmo_add");
            else
                room->addPlayerMark(player, "&yuanmo_reduce");
        }
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (event == Damaged || (event == EventPhaseStart && player->getPhase() == Player::Start)) {
            QString choice = room->askForChoice(player, objectName(), "add+reduce+cancel");
            if (choice == "cancel") return false;

            LogMessage log;
            log.type = "#YuanmoInvoke";
            log.from = player;
            log.arg = objectName();
            log.arg2 = "yuanmo:" + choice;
            room->sendLog(log);
            room->notifySkillInvoked(player, objectName());
            player->peiyin(this);

            if (choice == "reduce") {
                changeMark(player, false);
                player->drawCards(2, objectName());
            } else {
                QList<ServerPlayer *> targets, targets2;
                foreach (ServerPlayer *p, room->getAllPlayers()) {
                    if (player->inMyAttackRange(p))
                        targets << p;
                }
                changeMark(player, true);
                foreach (ServerPlayer *p, room->getAllPlayers()) {
                    if (player->inMyAttackRange(p) && !targets.contains(p) && !p->isNude())
                        targets2 << p;
                }
                if (targets2.isEmpty()) return false;
                targets = room->askForPlayersChosen(player, targets2, objectName(), 0, targets2.length(), "@yuanmo-obtain");
                foreach (ServerPlayer *p, targets) {
                    if (player->isDead()) break;
                    if (p->isNude()) continue;
                    int id = room->askForCardChosen(player, p, "he", objectName());
                    room->obtainCard(player, id, false);
                }
            }
        } else if (event == EventPhaseStart && player->getPhase() == Player::Finish) {
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (player->inMyAttackRange(p))
                    return false;
            }
            if (!player->askForSkillInvoke(this, "yuanmo")) return false;
            player->peiyin(this);
            changeMark(player, true);
        }
        return false;
    }
};

class YuanmoRange : public AttackRangeSkill
{
public:
    YuanmoRange() : AttackRangeSkill("#yuanmo")
    {
        frequency = NotFrequent;
    }

    int getExtra(const Player *target, bool) const
    {
        return target->getMark("&yuanmo_add") - target->getMark("&yuanmo_reduce");
    }
};

class TenyearAocaiViewAsSkill : public ZeroCardViewAsSkill
{
public:
    TenyearAocaiViewAsSkill() : ZeroCardViewAsSkill("tenyearaocai")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
		return !player->hasFlag("CurrentPlayer");
    }

    bool isEnabledAtResponse(const Player *player, const QString &pattern) const
    {
        if (player->hasFlag("CurrentPlayer") || player->hasFlag("Global_TenyearAocaiFailed")) return false;/*
        if (pattern.contains("slash") || pattern.contains("Slash"))
            return Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE;
        else if (pattern == "peach")
            return player->getMark("Global_PreventPeach") == 0;
        else if (pattern.contains("analeptic"))
            return true;*/
		if (pattern=="@@tenyearaocai") return true;
		foreach (QString cn, pattern.split("+")) {
			Card *c = Sanguosha->cloneCard(cn);
			if (c){
				c->deleteLater();
				if (c->getTypeId()==1)
					return true;
			}
		}
        return false;
    }

    const Card *viewAs() const
    {
        QString pattern = Sanguosha->currentRoomState()->getCurrentCardUsePattern();
		if (pattern=="@@tenyearaocai"){
			int id = Self->getMark("aocaiId");
			return Sanguosha->getCard(id);
		}
        TenyearAocaiCard *aocai_card = new TenyearAocaiCard;
        aocai_card->setUserString(pattern);
        return aocai_card;
    }
};

class TenyearAocai : public TriggerSkill
{
public:
    TenyearAocai() : TriggerSkill("tenyearaocai")
    {
        //events << CardAsked;
        events << CardUsed;
        view_as_skill = new TenyearAocaiViewAsSkill;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == CardUsed) {
            foreach (ServerPlayer *p, room->getPlayers()) {
				room->setPlayerFlag(p, "-Global_TenyearAocaiFailed");
			}
			return false;
        }
        QString pattern = data.toStringList().first();
        if (player!=room->getCurrent()
            && (pattern.contains("slash") || pattern.contains("Slash") || pattern == "jink")
            && room->askForSkillInvoke(player, objectName(), data)) {
            int num = 2;
            if (player->isKongcheng())
                num = 4;
            QList<int> ids = room->getNCards(num, false);
            QList<int> enabled, disabled;
            foreach (int id, ids) {
                if (Sanguosha->getCard(id)->objectName().contains(pattern))
                    enabled << id;
                else
                    disabled << id;
            }
            int id = TenyearAocai::view(room, player, ids, enabled, disabled);
            if (id != -1) {
                const Card *card = Sanguosha->getCard(id);
                room->provide(card);
                return true;
            }
        }
        return false;
    }

    static int view(Room *room, ServerPlayer *player, QList<int> &ids, QList<int> &enabled, QList<int> &disabled)
    {
        int result = -1, index = -1;
        LogMessage log;
        log.type = "$ViewDrawPile";
        log.from = player;
        log.card_str = ListI2S(ids).join("+");
        room->sendLog(log, player);

        room->broadcastSkillInvoke("tenyearaocai");
        room->notifySkillInvoked(player, "tenyearaocai");
        if (enabled.isEmpty()) {
            JsonArray arg;
            arg << "." << false << JsonUtils::toJsonArray(ids);
            room->doNotify(player, QSanProtocol::S_COMMAND_SHOW_ALL_CARDS, arg);
        } else {
            room->fillAG(ids, player, disabled);
            int id = room->askForAG(player, enabled, true, "tenyearaocai");
            if (id != -1) {
                index = ids.indexOf(id);
                ids.removeOne(id);
                result = id;
            }
            room->clearAG(player);
        }

		room->returnToTopDrawPile(ids);
        if (result == -1)
            room->setPlayerFlag(player, "Global_TenyearAocaiFailed");
        else {
            LogMessage log;
            log.type = "#AocaiUse";
            log.from = player;
            log.arg = "tenyearaocai";
            log.arg2 = QString::number(index + 1);
            room->sendLog(log);
        }
        return result;
    }
};

TenyearAocaiCard::TenyearAocaiCard()
{
}

bool TenyearAocaiCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    const Card *card = NULL;
    if (!user_string.isEmpty()){
        card = Sanguosha->cloneCard(user_string.split("+").first());
	}
    return card && card->targetFilter(targets, to_select, Self) && !Self->isProhibited(to_select, card, targets);
}

bool TenyearAocaiCard::targetFixed() const
{
    if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE)
        return true;

    const Card *card = NULL;
    if (!user_string.isEmpty()){
        card = Sanguosha->cloneCard(user_string.split("+").first());
	}
    return card && card->targetFixed();
}

bool TenyearAocaiCard::targetsFeasible(const QList<const Player *> &targets, const Player *Self) const
{
    const Card *card = NULL;
    if (user_string.isEmpty())
		return true;
	else
        card = Sanguosha->cloneCard(user_string.split("+").first());
    return card && card->targetsFeasible(targets, Self);
}

const Card *TenyearAocaiCard::validateInResponse(ServerPlayer *user) const
{
    Room *room = user->getRoom();
    int num = 2;
    if (user->isKongcheng())
        num = 4;
    QList<int> ids = room->getNCards(num, false);
    QStringList names = user_string.split("+");
    //if (names.contains("slash")) names << "fire_slash" << "thunder_slash";

    QList<int> enabled, disabled;
    foreach (int id, ids) {
        const Card*c = Sanguosha->getCard(id);
		if (user->isCardLimited(c,Card::MethodResponse)){
			disabled << id;
			continue;
		}
		foreach (QString cn, names) {
			if (c->objectName().endsWith(cn)){
				enabled << id;
				break;
			}
		}
		if (enabled.contains(id)) continue;
		disabled << id;
    }

    LogMessage log;
    log.type = "#InvokeSkill";
    log.from = user;
    log.arg = "tenyearaocai";
    room->sendLog(log);

    int id = TenyearAocai::view(room, user, ids, enabled, disabled);
    return Sanguosha->getCard(id);
}

const Card *TenyearAocaiCard::validate(CardUseStruct &cardUse) const
{
    cardUse.m_isOwnerUse = false;
    Room *room = cardUse.from->getRoom();
    int num = 2;
    if (cardUse.from->isKongcheng())
        num = 4;
    QList<int> ids = room->getNCards(num, false);
    QStringList names = user_string.split("+");
    //if (names.contains("slash")) names << "fire_slash" << "thunder_slash";

    QList<int> enabled, disabled;
    foreach (int id, ids) {
        const Card*c = Sanguosha->getCard(id);
		if (cardUse.from->isLocked(c)){
			disabled << id;
			continue;
		}
		foreach (QString cn, names) {
			if (user_string.isEmpty()){
				if (c->getTypeId()==1&&c->isAvailable(cardUse.from)){
					enabled << id;
					break;
				}
			}else if (c->objectName().endsWith(cn)){
				enabled << id;
				break;
			}
		}
		if (enabled.contains(id)) continue;
		disabled << id;
    }

    LogMessage log;
    log.type = "#InvokeSkill";
    log.from = cardUse.from;
    log.arg = "tenyearaocai";
    room->sendLog(log);

    int id = TenyearAocai::view(room, cardUse.from, ids, enabled, disabled);
	if (user_string.isEmpty()&&id>=0){
		room->setPlayerMark(cardUse.from,"aocaiId",id);
		room->askForUseCard(cardUse.from,"@@tenyearaocai","aocai0:"+Sanguosha->getCard(id)->objectName());
		return NULL;
	}
    return Sanguosha->getCard(id);
}

TenyearDuwuCard::TenyearDuwuCard()
{
    mute = true;
}

bool TenyearDuwuCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && qMax(0, to_select->getHp()) == subcardsLength() && Self->inMyAttackRange(to_select, subcards);
}

void TenyearDuwuCard::onEffect(CardEffectStruct &effect) const
{
    Room *room = effect.to->getRoom();

    if (subcards.length() <= 1)
        room->broadcastSkillInvoke("tenyearduwu", 2);
    else
        room->broadcastSkillInvoke("tenyearduwu", 1);

    room->damage(DamageStruct("tenyearduwu", effect.from, effect.to));
}

class TenyearDuwuViewAsSkill : public ViewAsSkill
{
public:
    TenyearDuwuViewAsSkill() : ViewAsSkill("tenyearduwu")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->canDiscard(player, "he") && !player->hasFlag("TenyearDuwuEnterDying");
    }

    bool viewFilter(const QList<const Card *> &, const Card *to_select) const
    {
        return !Self->isJilei(to_select);
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        TenyearDuwuCard *duwu = new TenyearDuwuCard;
        if (!cards.isEmpty())
            duwu->addSubcards(cards);
        return duwu;
    }
};

class TenyearDuwu : public TriggerSkill
{
public:
    TenyearDuwu() : TriggerSkill("tenyearduwu")
    {
        events << QuitDying;
        view_as_skill = new TenyearDuwuViewAsSkill;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        DyingStruct dying = data.value<DyingStruct>();
        if (dying.damage && dying.damage->getReason() == "tenyearduwu" && !dying.damage->chain && !dying.damage->transfer) {
            ServerPlayer *from = dying.damage->from;
            if (from && from->isAlive()) {
                room->setPlayerFlag(from, "TenyearDuwuEnterDying");
                room->loseHp(HpLostStruct(from, 1, objectName(), from));
            }
        }
        return false;
    }
};

TenyearSongciCard::TenyearSongciCard()
{
    mute = true;
}

bool TenyearSongciCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && to_select->getMark("tenyearsongci" + Self->objectName()) == 0;
}

void TenyearSongciCard::onEffect(CardEffectStruct &effect) const
{
    int handcard_num = effect.to->getHandcardNum();
    int hp = effect.to->getHp();
    Room *room = effect.from->getRoom();
    room->setPlayerMark(effect.to, "@songci", 1);
    room->addPlayerMark(effect.to, "tenyearsongci" + effect.from->objectName());
    if (handcard_num > hp) {
        room->broadcastSkillInvoke("tenyearsongci", 2);
        room->askForDiscard(effect.to, "tenyearsongci", 2, 2, false, true);
    } else if (handcard_num <= hp) {
        room->broadcastSkillInvoke("tenyearsongci", 1);
        effect.to->drawCards(2, "tenyearsongci");
    }
}

class TenyearSongciViewAsSkill : public ZeroCardViewAsSkill
{
public:
    TenyearSongciViewAsSkill() : ZeroCardViewAsSkill("tenyearsongci")
    {
    }

    const Card *viewAs() const
    {
        return new TenyearSongciCard;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        if (player->getMark("tenyearsongci" + player->objectName()) == 0) return true;
        foreach(const Player *sib, player->getAliveSiblings())
            if (sib->getMark("tenyearsongci" + player->objectName()) == 0)
                return true;
        return false;
    }
};

class TenyearSongci : public TriggerSkill
{
public:
    TenyearSongci() : TriggerSkill("tenyearsongci")
    {
        events << CardUsed;
        view_as_skill = new TenyearSongciViewAsSkill;
    }


    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!data.value<CardUseStruct>().card->isKindOf("BifaCard")) return false;
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            if (p->getMark("tenyearsongci" + player->objectName()) <= 0)
                return false;
        }

        room->sendCompulsoryTriggerLog(player, objectName(), true, true);
        player->drawCards(1, objectName());
        return false;
    }
};

class TenyearDanlao : public TriggerSkill
{
public:
    TenyearDanlao() : TriggerSkill("tenyeardanlao")
    {
        events << TargetConfirmed;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.to.length() <= 1 || !use.to.contains(player)
            || (!use.card->isKindOf("TrickCard") && !use.card->isKindOf("Slash"))
            || !room->askForSkillInvoke(player, objectName(), data))
            return false;

        room->broadcastSkillInvoke(objectName());
        player->setFlags("-TenyearDanlaoTarget");
        player->setFlags("TenyearDanlaoTarget");
        player->drawCards(1, objectName());
        if (player->isAlive() && player->hasFlag("TenyearDanlaoTarget")) {
            player->setFlags("-TenyearDanlaoTarget");
            use.nullified_list << player->objectName();
            data = QVariant::fromValue(use);
        }
        return false;
    }
};

class TenyearJilei : public TriggerSkill
{
public:
    TenyearJilei() : TriggerSkill("tenyearjilei")
    {
        events << Damaged;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *yangxiu, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (!damage.from || damage.from->isDead()) return false;

        if (room->askForSkillInvoke(yangxiu, objectName(), data)) {
            QString choice = room->askForChoice(yangxiu, objectName(), "BasicCard+EquipCard+TrickCard");
            room->broadcastSkillInvoke(objectName());

            LogMessage log;
            log.type = "#Jilei";
            log.from = damage.from;
            log.arg = choice;
            room->sendLog(log);

            QStringList jilei_list = damage.from->tag[objectName()].toStringList();
            if (jilei_list.contains(choice)) return false;
            jilei_list.append(choice);
            damage.from->tag[objectName()] = QVariant::fromValue(jilei_list);
            QString _type = choice + "|.|.|hand"; // Handcards only
            room->setPlayerCardLimitation(damage.from, "use,response,discard", _type, false);

            if (damage.from->getMark("&tenyearjilei+" + choice) == 0)
                room->setPlayerMark(damage.from, "&tenyearjilei+" + choice, 1);
        }
        return false;
    }
};

class TenyearJileiClear : public TriggerSkill
{
public:
    TenyearJileiClear() : TriggerSkill("#tenyearjilei-clear")
    {
        events << EventPhaseChanging << Death;
    }

    int getPriority(TriggerEvent) const
    {
        return 5;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *target, QVariant &data) const
    {
        if (triggerEvent == EventPhaseChanging) {
            PhaseChangeStruct change = data.value<PhaseChangeStruct>();
            if (change.to != Player::RoundStart) return false;
        } else if (triggerEvent == Death) {
            DeathStruct death = data.value<DeathStruct>();
            if (death.who != target) return false;
        }
        QStringList jilei_list = target->tag["tenyearjilei"].toStringList();
        if (!jilei_list.isEmpty()) {
            LogMessage log;
            log.type = "#JileiClear";
            log.from = target;
            room->sendLog(log);

            foreach (QString jilei_type, jilei_list) {
                room->removePlayerCardLimitation(target, "use,response,discard", jilei_type + "|.|.|hand$0");
                room->setPlayerMark(target, "&tenyearjilei+" + jilei_type, 0);
            }
            target->tag.remove("tenyearjilei");
        }
        return false;
    }
};

class Jinjian : public TriggerSkill
{
public:
    Jinjian() : TriggerSkill("jinjian")
    {
        events << DamageCaused << DamageInflicted;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (player->getMark("&jinjianadd-Clear") > 0 || player->getMark("&jinjianreduce-Clear") > 0) {
            if (!damage.tips.contains("jinjian_invoke"))  //处理对自己造成伤害的问题，可以先+1再-1
                return false;
        }

        int change = 1;
        QString mark = "&jinjianreduce-Clear";
        bool invoke = true;
        player->tag["JinjianDamage"] = data;

        if (event == DamageCaused)
            invoke = player->askForSkillInvoke(this, "add");
        else {
            invoke = player->askForSkillInvoke(this, "reduce");
            change = -1;
            mark = "&jinjianadd-Clear";
        }

        player->tag.remove("JinjianDamage");

        if (!invoke) return false;
        player->peiyin(this);

        damage.tips << "jinjian_invoke";
        damage.damage += change;
        data = QVariant::fromValue(damage);

        if (room->hasCurrent())
            room->addPlayerMark(player, mark);

        if (damage.damage <= 0)
            return true;
        return false;
    }
};

class JinjianEffect : public TriggerSkill
{
public:
    JinjianEffect() : TriggerSkill("#jinjian")
    {
        events << DamageCaused << DamageInflicted;
    }

    int getPriority(TriggerEvent) const
    {
        return 0;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!room->hasCurrent()) return false;

        DamageStruct damage = data.value<DamageStruct>();
        if (damage.tips.contains("jinjian_invoke")) {
            //damage.tips.removeOne("jinjian_invoke");
            //data = QVariant::fromValue(damage);
            return false;
        }
        int d = damage.damage;

        if (event == DamageInflicted) {
            int mark = player->getMark("&jinjianadd-Clear");
            if (mark <= 0) return false;
            room->setPlayerMark(player, "&jinjianadd-Clear", 0);

            damage.damage += mark;
            data = QVariant::fromValue(damage);

            LogMessage log;
            log.type = "#JinjianDamage";
            log.from = player;
            log.arg = "jinjian";
            log.arg2 = QString::number(d);
            log.arg3 = QString::number(damage.damage);
            room->sendLog(log);
            room->notifySkillInvoked(player, "jinjian");
            player->peiyin("jinjian");
        } else {
            int mark = player->getMark("&jinjianreduce-Clear");
            if (mark <= 0) return false;
            room->setPlayerMark(player, "&jinjianreduce-Clear", 0);

            damage.damage -= mark;
            data = QVariant::fromValue(damage);

            room->notifySkillInvoked(player, "jinjian");
            player->peiyin("jinjian");

            LogMessage log;
            log.type = "#JinjianDamage";
            log.from = player;
            log.arg = "jinjian";
            log.arg2 = QString::number(d);

            if (damage.damage <= 0) {
                log.type = "#JinjianPreventDamage";
                room->sendLog(log);
                return true;
            }

            log.arg3 = QString::number(damage.damage);
            room->sendLog(log);
        }
        return false;
    }
};

class Renzheng : public TriggerSkill
{
public:
    Renzheng() : TriggerSkill("renzheng")
    {
        events << DamageComplete;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();

        int start_damage = 0;
        foreach (QString tip, damage.tips) {
            if (!tip.startsWith("STARTDAMAGE:")) continue;
            QStringList tips = tip.split(":");
            if (tips.length() != 2) continue;
            start_damage = tips.last().toInt();
            if (start_damage >= 0)
                break;
        }

        if (damage.prevented || damage.damage <= 0 || damage.damage < start_damage) {
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (p->isDead() || !p->hasSkill(this)) continue;
                room->sendCompulsoryTriggerLog(p, this);
                p->drawCards(2, objectName());
            }
        }
        return false;
    }
};

KaijiCard::KaijiCard()
{
    mute = true;
    target_fixed = true;
}

void KaijiCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    int n = source->getChangeSkillState("kaiji");
    if (n <= 1) {
        source->drawCards(source->getMaxHp(), "kaiji");
        room->setChangeSkillState(source, "kaiji", 2);
    } else
        room->setChangeSkillState(source, "kaiji", 1);
}

class Kaiji : public ViewAsSkill
{
public:
    Kaiji() : ViewAsSkill("kaiji")
    {
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        int n = Self->getChangeSkillState("kaiji");
        if (n <= 1) return false;
        return !Self->isJilei(to_select) && selected.length() < qMax(1, Self->getMaxHp());
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        int n = Self->getChangeSkillState("kaiji");
        if (cards.isEmpty() && n > 1) return NULL;

        KaijiCard *c = new KaijiCard;
        if (!cards.isEmpty())
            c->addSubcards(cards);
        return c;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("KaijiCard");
    }
};

class Pingxi : public PhaseChangeSkill
{
public:
    Pingxi() : PhaseChangeSkill("pingxi")
    {
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Finish) return false;
        int mark = player->getMark("pingxi_discard-Clear");
        if (mark <= 0) return false;
        QList<ServerPlayer *> targets = room->askForPlayersChosen(player, room->getOtherPlayers(player), objectName(), 0, mark,
                                "@pingxi-targets:" + QString::number(mark), true);
        if (targets.isEmpty()) return false;
        player->peiyin("pingxi");

        foreach (ServerPlayer *p, targets) {
            if (player->isDead()) return false;
            if (p->isDead() || !player->canDiscard(p, "he")) continue;
            int id = room->askForCardChosen(player, p, "he", objectName(), false, Card::MethodDiscard);
            room->throwCard(id, p, player);
        }

        Slash *slash = new Slash(Card::NoSuit, 0);
        slash->deleteLater();
        slash->setSkillName("_pingxi");

        foreach (ServerPlayer *p, targets) {
            if (player->isDead()) return false;
            if (p->isDead() || !player->canSlash(p, slash, false)) continue;
            room->useCard(CardUseStruct(slash, player, p));
        }
        return false;
    }
};

class PingxiDiscard : public TriggerSkill
{
public:
    PingxiDiscard() : TriggerSkill("#pingxi_discard")
    {
        events << CardsMoveOneTime;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
		if ((move.reason.m_reason & CardMoveReason::S_MASK_BASIC_REASON) == CardMoveReason::S_REASON_DISCARD) {
			if (room->hasCurrent() && move.to_place == Player::DiscardPile)
				room->addPlayerMark(player, "pingxi_discard-Clear", move.card_ids.length());
		}
        return false;
    }
};

JingzaoCard::JingzaoCard()
{
}

bool JingzaoCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && to_select != Self && to_select->getMark("jingzao_target-PlayClear") <= 0;
}

void JingzaoCard::getCards(ServerPlayer *player, QList<int> card_ids) const
{
    Room *room = player->getRoom();
    QList<int> ids = card_ids, dummy_ids;

    while (!card_ids.isEmpty()) {
        int id = card_ids.at(qrand() % card_ids.length());
        dummy_ids << id;
        card_ids.removeOne(id);

        const Card *c = Sanguosha->getCard(id);
        foreach (int id, card_ids) {
            if (Sanguosha->getCard(id)->sameNameWith(c))
                card_ids.removeOne(id);
        }
    }
    if (!dummy_ids.isEmpty()) {
        DummyCard *dummy = new DummyCard(dummy_ids);
        room->obtainCard(player, dummy);
        delete dummy;
    }

    if (room->hasCurrent())
        room->addPlayerMark(player, "jingzao_wuxiao-Clear");

    DummyCard *to_throw = new DummyCard;
    foreach (int id, ids) {
        if (dummy_ids.contains(id)) continue;
        to_throw->addSubcard(id);
    }
    if (to_throw->subcardsLength() > 0) {
        CardMoveReason reason(CardMoveReason::S_REASON_NATURAL_ENTER, player->objectName(), "jingzao", QString());
        room->throwCard(to_throw, reason, NULL);
    }
    delete to_throw;
}

void JingzaoCard::onEffect(CardEffectStruct &effect) const
{
    ServerPlayer *from = effect.from, *to = effect.to;

    Room *room = from->getRoom();
    room->addPlayerMark(to, "jingzao_target-PlayClear");

    int num = qMax(3, 3 + from->getMark("&jingzao_show-Clear"));
    QList<int> shows = room->showDrawPile(from, num, "jingzao");
    if (shows.isEmpty()) return;

    QStringList patterns;
    foreach (int id, shows) {
        QString classname = Sanguosha->getCard(id)->getClassName();
        if (!classname.isEmpty() && !patterns.contains(classname))
            patterns << classname;
    }
    if (patterns.isEmpty()) {
        getCards(from, shows);
        return;
    }

    to->tag["JingzaoPatternForAI"] = patterns;
    if (to->isAlive() && room->askForDiscard(to, "jingzao", 1, 1, true, true, "@jingzao-discard", patterns.join(","))) {
        if (room->hasCurrent())
            room->addPlayerMark(from, "&jingzao_show-Clear");

        DummyCard *dummy = new DummyCard(shows);
        CardMoveReason reason(CardMoveReason::S_REASON_NATURAL_ENTER, from->objectName(), "jingzao", QString());
        room->throwCard(dummy, reason, NULL);
        delete dummy;
    } else
        getCards(from, shows);
}

class Jingzao : public ZeroCardViewAsSkill
{
public:
    Jingzao() : ZeroCardViewAsSkill("jingzao")
    {
    }

    const Card *viewAs() const
    {
        return new JingzaoCard;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getMark("jingzao_wuxiao-Clear") <= 0;
    }
};

class Enyu : public TriggerSkill
{
public:
    Enyu() : TriggerSkill("enyu")
    {
        events << TargetConfirmed;
        frequency = Compulsory;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.to.contains(player)) return false;

        if (use.card->isKindOf("BasicCard") || use.card->isNDTrick()) {
            QString name = use.card->objectName();
            if (use.card->isKindOf("Slash"))
                name = "slash";

            if (player->getMark("enyu_target_" + name + "-Clear") > 0) {
                if (use.from != player && player->hasSkill(this)) {
                    room->sendCompulsoryTriggerLog(player, this);
                    use.nullified_list << player->objectName();
                    data = QVariant::fromValue(use);
                }
            } else
                room->setPlayerMark(player, "enyu_target_" + name + "-Clear", 1);
        }
        return false;
    }
};

TenyearZhaohanCard::TenyearZhaohanCard()
{
    will_throw = false;
    mute = true;
    handling_method = Card::MethodNone;
}

bool TenyearZhaohanCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && to_select->isKongcheng() && to_select != Self;
}

void TenyearZhaohanCard::onUse(Room *room, CardUseStruct &card_use) const
{
    room->giveCard(card_use.from, card_use.to.first(), this, "tenyearzhaohan");
}

class TenyearZhaohanVS : public ViewAsSkill
{
public:
    TenyearZhaohanVS() : ViewAsSkill("tenyearzhaohan")
    {
        response_pattern = "@@tenyearzhaohan!";
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        return selected.length() < 2 && !to_select->isEquipped();
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (cards.length() != 2) return NULL;

        TenyearZhaohanCard *c = new TenyearZhaohanCard;
        c->addSubcards(cards);
        return c;
    }
};

class TenyearZhaohan : public TriggerSkill
{
public:
    TenyearZhaohan() : TriggerSkill("tenyearzhaohan")
    {
        events << AfterDrawNCards << DrawNCards;
        view_as_skill = new TenyearZhaohanVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DrawStruct draw = data.value<DrawStruct>();
		if (draw.reason!="draw_phase") return false;
		if (event == AfterDrawNCards) {
            if (!player->hasFlag("tenyearzhaohan")) return false;
            player->setFlags("-tenyearzhaohan");
            if (player->getHandcardNum() < 2) return false;

            QStringList choices;
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (p->isKongcheng()) {
                    choices << "give";
                    break;
                }
            }

            int can_dis = 0;
            foreach (int id, player->handCards()) {
                if (player->canDiscard(player, id))
                    can_dis++;
                if (can_dis >= 2)
                    break;
            }
            if (can_dis >= 2)
                choices << "discard";

            QString choice = room->askForChoice(player, objectName(), choices.join("+"));
            if (choice == "give") {
                if (!room->askForUseCard(player, "@@tenyearzhaohan!", "@tenyearzhaohan", -1, Card::MethodNone)) {
                    QList<int> give, hands = player->handCards();
                    int id = hands.at(qrand() % hands.length());
                    hands.removeOne(id);
                    give << id;
                    if (!hands.isEmpty()) {
                        id = hands.at(qrand() % hands.length());
                        give << id;
                    }
                    if (!give.isEmpty()) {
                        QList<ServerPlayer *> targets = room->getOtherPlayers(player);
                        ServerPlayer *t = targets.at(qrand() % targets.length());
                        room->giveCard(player, t, give, objectName());
                    }
                }
            } else
                room->askForDiscard(player, objectName(), 2, 2);
        } else {
            if (!TriggerSkill::triggerable(player)) return false;
            if (!player->askForSkillInvoke(this)) return false;
            player->peiyin(this);
            player->setFlags("tenyearzhaohan");
            draw.num += 2;
			data = QVariant::fromValue(draw);
        }
        return false;
    }
};

class TenyearJinjie : public TriggerSkill
{
public:
    TenyearJinjie() : TriggerSkill("tenyearjinjie")
    {
        events << Dying;
        waked_skills = "#tenyearjinjie";
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DyingStruct dy = data.value<DyingStruct>();
        ServerPlayer *who = dy.who;
        if (player->getMark("tenyearjinjieTurn_lun") > 0) {
            if (!player->askForSkillInvoke(this, "draw:" + who->objectName())) return false;
            player->peiyin(this);
            room->addPlayerMark(player, "&tenyearjinjieUsed_lun");
            who->drawCards(1, objectName());
        } else {
            int mark = player->getMark("&tenyearjinjieUsed_lun");
            if (mark <= 0) {
                if (!player->askForSkillInvoke(this, "recover:" + who->objectName())) return false;
                player->peiyin(this);
                room->addPlayerMark(player, "&tenyearjinjieUsed_lun");
                room->recover(who, RecoverStruct(objectName(), player));
            } else {
                if (player->getHandcardNum() < mark) return false;
                if (!room->askForDiscard(player, objectName(), mark, mark, true, false,
                         QString("@tenyearjinjie-discard:%1:%2").arg(who->objectName()).arg(mark), ".", objectName())) return false;
                room->addPlayerMark(player, "&tenyearjinjieUsed_lun");
                room->recover(who, RecoverStruct(objectName(), player));
            }
        }
        return false;
    }
};

class TenyearJinjieTurn : public TriggerSkill
{
public:
    TenyearJinjieTurn() : TriggerSkill("#tenyearjinjie")
    {
        events << EventPhaseStart;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    int getPriority(TriggerEvent) const
    {
        return 5;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (player->getPhase() != Player::RoundStart) return false;
        room->addPlayerMark(player, "tenyearjinjieTurn_lun");
        return false;
    }
};

TenyearJueCard::TenyearJueCard()
{
}

bool TenyearJueCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    Slash *slash = new Slash(Card::NoSuit, 0);
    slash->setSkillName("tenyearjue");
    slash->deleteLater();
    return to_select->getMaxHp() == to_select->getHp() && slash->targetFilter(targets, to_select, Self);
}

void TenyearJueCard::onUse(Room *room, CardUseStruct &card_use) const
{
    Slash *slash = new Slash(Card::NoSuit, 0);
    slash->setSkillName("tenyearjue");
    slash->deleteLater();
    room->useCard(CardUseStruct(slash, card_use.from, card_use.to));
}

class TenyearJueVS : public ZeroCardViewAsSkill
{
public:
    TenyearJueVS() : ZeroCardViewAsSkill("tenyearjue")
    {
        response_pattern = "@@tenyearjue";
    }

    const Card *viewAs() const
    {
        return new TenyearJueCard;
    }
};

class TenyearJue : public PhaseChangeSkill
{
public:
    TenyearJue() : PhaseChangeSkill("tenyearjue")
    {
        view_as_skill = new TenyearJueVS;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Start) return false;
        Slash *slash = new Slash(Card::NoSuit, 0);
        slash->setSkillName("tenyearjue");
        slash->deleteLater();
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (player->canSlash(p, slash) && p->getMaxHp() == p->getHp()) {
                room->askForUseCard(player, "@@tenyearjue", "@tenyearjue");
                return false;
            }
        }
        return false;
    }
};

class TenyearYuhua :public TriggerSkill
{
public:
    TenyearYuhua() : TriggerSkill("tenyearyuhua")
    {
        events << EventPhaseProceeding << EventPhaseStart;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (event == EventPhaseProceeding) {
            if (player->getPhase()!=Player::Discard||player->isKongcheng()) return false;
            room->sendCompulsoryTriggerLog(player, this);
            foreach (const Card*c, player->getHandcards()) {
                if (!c->isKindOf("BasicCard"))
					room->ignoreCards(player, c);
            }
        } else {
            if (player->getPhase() != Player::Finish || player->getHandcardNum() <= player->getMaxHp()) return false;
            room->sendCompulsoryTriggerLog(player, this);
            QList<int> ids = room->getNCards(1, false);
            room->askForGuanxing(player, ids, Room::GuanxingBothSides);
        }
        return false;
    }
};

class TenyearQirang : public TriggerSkill
{
public:
    TenyearQirang() : TriggerSkill("tenyearqirang")
    {
        events << CardUsed;
        frequency = Frequent;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!data.value<CardUseStruct>().card->isKindOf("EquipCard")) return false;
        if (!player->askForSkillInvoke(this, data)) return false;
        room->broadcastSkillInvoke(this);

        QList<int> trickIds;
        foreach(int id, room->getDrawPile()) {
            if (Sanguosha->getCard(id)->isKindOf("TrickCard"))
                trickIds.append(id);
        }

        if (trickIds.isEmpty()) {
            LogMessage msg;
            msg.type = "#olqirang-failed";
            room->sendLog(msg);
            return false;
        }
        int trick_id = trickIds.at(qrand() % trickIds.length());
        if (trick_id >= 0) {
            room->obtainCard(player, trick_id, true);
            if (player->isAlive() && Sanguosha->getCard(trick_id)->isNDTrick()) {
                QVariantList ids = player->tag["tenyearqirang_tricks"].toList();
                ids << trick_id;
                player->tag["tenyearqirang_tricks"] = ids;
            }
        }
        return false;
    }
};

class TenyearQirangEffect : public TriggerSkill
{
public:
    TenyearQirangEffect() : TriggerSkill("#tenyearqirang")
    {
        events << EventPhaseChanging << TargetSpecifying;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && !target->tag["tenyearqirang_tricks"].toList().isEmpty();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseChanging) {
            if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
            player->tag.remove("tenyearqirang_tricks");
        } else {
            if (player->isDead()) return false;
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.to.length() != 1 || !use.card->isNDTrick() || use.card->isVirtualCard() || !use.card->getSkillName().isEmpty()) return false;
            int id = use.card->getEffectiveId();
            QVariantList ids = player->tag["tenyearqirang_tricks"].toList();
            if (!ids.contains(id)) return false;
            QList<ServerPlayer *> targets = room->getCardTargets(player, use.card, use.to);
            if (targets.isEmpty()) return false;
            ServerPlayer *target = room->askForPlayerChosen(player, targets, "tenyearqirang", "@tenyearqirang-target:" + use.card->objectName(), true);
            if (!target) return false;
            room->broadcastSkillInvoke("tenyearqirang");
            room->doAnimate(1, player->objectName(), target->objectName());
            LogMessage log;
            log.type = "#QiaoshuiAdd";
            log.from = player;
            log.to << target;
            log.card_str = use.card->toString();
            log.arg = "tenyearqirang";
            room->sendLog(log);
            use.to << target;
            room->sortByActionOrder(use.to);
            data = QVariant::fromValue(use);
        }
        return false;
    }
};

class SpManyi : public TriggerSkill
{
public:
    SpManyi() : TriggerSkill("spmanyi")
    {
        events << CardEffected;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardEffectStruct effect = data.value<CardEffectStruct>();
        if (effect.card->isKindOf("SavageAssault")) {
            room->broadcastSkillInvoke(objectName());
            room->notifySkillInvoked(player, objectName());
            LogMessage log;
            log.type = "#SkillNullify";
            log.from = player;
            log.arg = objectName();
            log.arg2 = "savage_assault";
            room->sendLog(log);
            return true;
        }
        return false;
    }
};

class Mansi : public TriggerSkill
{
public:
    Mansi() : TriggerSkill("mansi")
    {
        events << CardFinished << DamageDone;
        frequency = Frequent;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *, QVariant &data) const
    {
        if (event == CardFinished) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card->isKindOf("SavageAssault")) return false;
            QStringList names = room->getTag("MansiDamage" + use.card->toString()).toStringList();
            room->removeTag("MansiDamage" + use.card->toString());
            if (names.isEmpty()) return false;
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (p->isDead() || !p->hasSkill(this)) continue;
                if (!p->askForSkillInvoke(objectName())) continue;
                room->broadcastSkillInvoke(objectName());
                p->drawCards(names.length(), objectName());
            }
        } else {
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.card || !damage.card->isKindOf("SavageAssault")) return false;
            //QStringList names = damage.card->tag["MansiDamage"].toStringList();
            QStringList names = room->getTag("MansiDamage" + damage.card->toString()).toStringList();
            if (names.contains(damage.to->objectName())) return false;
            names << damage.to->objectName();
            //damage.card->tag["MansiDamage"] = names;
            room->setTag("MansiDamage" + damage.card->toString(), names);
        }
        return false;
    }
};

class Souying : public TriggerSkill
{
public:
    Souying() : TriggerSkill("souying")
    {
        events << DamageCaused;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        ServerPlayer *from = damage.from;
        ServerPlayer *to = damage.to;
        if (!from || !to || from->isDead() || to->isDead()) return false;
        room->addPlayerMark(from, "souying_damage_ " + to->objectName() + "-Clear");
        QList<ServerPlayer *> players;
        if (from->hasSkill(this) && to->isMale() && from->getMark("souying_damage_ " + to->objectName() + "-Clear") == 2)
            players << from;
        if (from->isMale() && to->hasSkill(this) && from->getMark("souying_damage_ " + to->objectName() + "-Clear") == 2 && !players.contains(to))
            players << to;
        if (players.isEmpty()) return false;
        room->sortByActionOrder(players);

        foreach (ServerPlayer *p, players) {
            if (p->isDead() || !p->hasSkill(this)) continue;
            if (!p->canDiscard(p, "h") || p->getMark("souying_used-Clear") > 0) continue;
            if (!room->askForCard(p, ".", "souying-invoke:" + to->objectName(), data, objectName())) continue;
            room->broadcastSkillInvoke(objectName());
            room->addPlayerMark(p, "souying_used-Clear");
            if (p == from) {
                LogMessage log;
                log.type = "#SouyingAdd";
                log.from = from;
                log.to << to;
                log.arg = QString::number(damage.damage);
                log.arg2 = QString::number(++damage.damage);
                room->sendLog(log);
            } else if (p == to) {
                LogMessage log;
                log.type = (damage.damage > 1) ? "#SouyingReduce" : "#SouyingPrevent";
                log.from = from;
                log.to << to;
                log.arg = QString::number(damage.damage);
                log.arg2 = QString::number(--damage.damage);
                room->sendLog(log);
                if (damage.damage <= 0)
                    return true;
            }
        }
        data = QVariant::fromValue(damage);
        return false;
    }
};

class Zhanyuan : public PhaseChangeSkill
{
public:
    Zhanyuan() : PhaseChangeSkill("zhanyuan")
    {
        frequency = Wake;
        waked_skills = "xili";
    }

    bool canWake(TriggerEvent, ServerPlayer *player, QVariant &, Room *room) const
    {
        if (player->getPhase() != Player::Start || player->getMark(objectName()) > 0) return false;
        if (player->canWake(objectName())) return true;
        int mark = player->getMark("&zhanyuan_num") + player->getMark("zhanyuan_num");
        if (mark <= 7) return false;
        LogMessage log;
        log.type = "#ZhanyuanWake";
        log.from = player;
        log.arg = objectName();
        log.arg2 = QString::number(mark);
        room->sendLog(log);
        return true;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        room->notifySkillInvoked(player, objectName());
        room->broadcastSkillInvoke(objectName());
        room->doSuperLightbox(player, objectName());
        room->addPlayerMark(player, objectName());
        if (room->changeMaxHpForAwakenSkill(player, 1, objectName())) {
            QList<ServerPlayer *> males;
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (p->isMale())
                    males << p;
            }
            if (males.isEmpty()) return false;
            ServerPlayer *male = room->askForPlayerChosen(player, males, objectName(), "@zhanyuan-invoke", true);
            if (!male) return false;
            room->doAnimate(1, player->objectName(), male->objectName());
            QList<ServerPlayer *> players;
            players << player;
            if (!players.contains(male))
                players << male;
            if (players.isEmpty()) return false;
            room->sortByActionOrder(players);
            foreach (ServerPlayer *p, players) {
                if (p->hasSkill("xili", true)) continue;
                room->handleAcquireDetachSkills(p, "xili");
            }
            if (player->hasSkill("mansi", true))
                room->handleAcquireDetachSkills(player, "-mansi");
        }
        return false;
    }
};

class ZhanyuanRecord : public TriggerSkill
{
public:
    ZhanyuanRecord(const QString &zhanyuan) : TriggerSkill("#" + zhanyuan), zhanyuan(zhanyuan)
    {
        events << CardsMoveOneTime;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        QString mansi = "mansi";
        if (zhanyuan == "secondzhanyuan") mansi = "secondmansi";
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (move.to == player && move.to_place == Player::PlaceHand && move.reason.m_skillName == mansi) {
            if (player->hasSkill(zhanyuan, true))
                room->addPlayerMark(player, "&" + zhanyuan + "_num", move.card_ids.length());
            else
                room->addPlayerMark(player, zhanyuan + "_num", move.card_ids.length());
        }
        return false;
    }
private:
    QString zhanyuan;
};

class Xili : public TriggerSkill
{
public:
    Xili() : TriggerSkill("xili")
    {
        events << TargetSpecified << DamageCaused << CardFinished;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *, QVariant &data) const
    {
        if (event == TargetSpecified) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.from->isDead() || !use.from->hasSkill(this, true) || !use.from->hasFlag("CurrentPlayer") || !use.card->isKindOf("Slash")) return false;
            foreach (ServerPlayer *p, room->getOtherPlayers(use.from)) {
                if (p->isDead() || !p->hasSkill(this, true) || !p->canDiscard(p, "h") || p->hasFlag("CurrentPlayer")) continue;
                if (!room->askForCard(p, ".", "xili-invoke", data, objectName())) continue;
                room->broadcastSkillInvoke(objectName());
                //int n = use.card->tag["XiliDamage"].toInt();
                //use.card->tag["XiliDamage"] = n + 1;
                int n = room->getTag("XiliDamage" + use.card->toString()).toInt();
                room->setTag("XiliDamage" + use.card->toString(), n + 1);
            }
        } else if (event == CardFinished) {
              CardUseStruct use = data.value<CardUseStruct>();
              if (use.card->isKindOf("SkillCard")) return false;
              //use.card->removeTag("XiliDamage");
              room->removeTag("XiliDamage" + use.card->toString());
        } else {
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.card || !damage.card->isKindOf("Slash") || damage.to->isDead()) return false;
            //int n = damage.card->tag["XiliDamage"].toInt(); //ai����ʱ�޷���ȡ���tag
            int n = room->getTag("XiliDamage" + damage.card->toString()).toInt();
            if (n <= 0) return false;
            damage.damage += n;
            data = QVariant::fromValue(damage);
        }
        return false;
    }
};

TenyearZhongjianCard::TenyearZhongjianCard()
{
}

bool TenyearZhongjianCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    if (Self->getMark("tenyearzhongjian-PlayClear") > 0)
        return targets.isEmpty() && to_select->getMark("tenyearzhongjian-PlayClear") <= 0;
    return targets.isEmpty();
}

void TenyearZhongjianCard::onEffect(CardEffectStruct &effect) const
{
    Room *room = effect.from->getRoom();
    room->addPlayerMark(effect.to, "tenyearzhongjian-PlayClear");
    QString choice = room->askForChoice(effect.from, "tenyearzhongjian", "draw+discard", QVariant::fromValue(effect.to));

    QStringList names = effect.from->property("tenyearzhongjian_targets").toStringList();
    //if (names.contains(effect.to->objectName())) return;
    names << effect.to->objectName();
    room->setPlayerProperty(effect.from, "tenyearzhongjian_targets", names);
    QStringList choices = effect.from->tag["tenyearzhongjian_choices" + effect.to->objectName()].toStringList();
    //if (choices.contains(choice)) return;
    choices << choice;
    effect.from->tag["tenyearzhongjian_choices" + effect.to->objectName()] = choices;

    room->addPlayerMark(effect.to, "&tenyearzhongjian+" + choice);
}

class TenyearZhongjianVS : public ZeroCardViewAsSkill
{
public:
    TenyearZhongjianVS() : ZeroCardViewAsSkill("tenyearzhongjian")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->usedTimes("TenyearZhongjianCard") < 1 + player->getMark("tenyearcaishi_extra-PlayClear");
    }

    const Card *viewAs() const
    {
        return new TenyearZhongjianCard;
    }
};

class TenyearZhongjian : public TriggerSkill
{
public:
    TenyearZhongjian() : TriggerSkill("tenyearzhongjian")
    {
        events << EventPhaseStart << Damage << Damaged << Death;
        view_as_skill = new TenyearZhongjianVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() != Player::RoundStart) return false;
            QStringList names = player->property("tenyearzhongjian_targets").toStringList();
            if (names.isEmpty()) return false;
            room->setPlayerProperty(player, "tenyearzhongjian_targets", QStringList());
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (!names.contains(p->objectName())) continue;
                QStringList choices = player->tag["tenyearzhongjian_choices" + p->objectName()].toStringList();
                player->tag.remove("tenyearzhongjian_choices" + p->objectName());
                foreach (QString choice, choices)
                    room->removePlayerMark(p, "&tenyearzhongjian+" + choice);
            }
        } else if (event == Death) {
            if (!data.value<DeathStruct>().who->hasSkill(this, true)) return false;
            QStringList names = player->property("tenyearzhongjian_targets").toStringList();
            if (names.isEmpty()) return false;
            room->setPlayerProperty(player, "tenyearzhongjian_targets", QStringList());
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (!names.contains(p->objectName())) continue;
                QStringList choices = player->tag["tenyearzhongjian_choices" + p->objectName()].toStringList();
                player->tag.remove("tenyearzhongjian_choices" + p->objectName());
                foreach (QString choice, choices)
                    room->removePlayerMark(p, "&tenyearzhongjian+" + choice);
            }
        } else if (event == Damage) {
            if (player->isDead() || player->getMark("&tenyearzhongjian+discard") <= 0) return false;
            QList<ServerPlayer *> xinxianyings;
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                QStringList names = p->property("tenyearzhongjian_targets").toStringList();
                if (names.isEmpty()) continue;
                xinxianyings << p;
                QStringList choices = p->tag["tenyearzhongjian_choices" + player->objectName()].toStringList();
                choices.removeAll("discard");
                if (choices.isEmpty()) {
                    room->setPlayerProperty(p, "tenyearzhongjian_targets", QStringList());
                    p->tag.remove("tenyearzhongjian_choices" + player->objectName());
                    continue;
                }
                p->tag["tenyearzhongjian_choices" + player->objectName()] = choices;
            }
            int n = player->getMark("&tenyearzhongjian+discard");
            room->setPlayerMark(player, "&tenyearzhongjian+discard", 0);
            if (!player->canDiscard(player, "he")) return false;
            LogMessage log;
            log.type = "#ZhenguEffect";
            log.from = player;
            log.arg = objectName();
            room->sendLog(log);
            room->askForDiscard(player, objectName(), 2 * n, 2 * n, false, true);
            if (xinxianyings.isEmpty()) return false;
            room->sortByActionOrder(xinxianyings);
            room->drawCards(xinxianyings, 1, objectName());
        } else if (event == Damaged) {
            if (player->isDead() || player->getMark("&tenyearzhongjian+draw") <= 0) return false;
            QList<ServerPlayer *> xinxianyings;
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                QStringList names = p->property("tenyearzhongjian_targets").toStringList();
                if (names.isEmpty()) continue;
                xinxianyings << p;
                QStringList choices = p->tag["tenyearzhongjian_choices" + player->objectName()].toStringList();
                choices.removeAll("draw");
                if (choices.isEmpty()) {
                    room->setPlayerProperty(p, "tenyearzhongjian_targets", QStringList());
                    p->tag.remove("tenyearzhongjian_choices" + player->objectName());
                    continue;
                }
                p->tag["tenyearzhongjian_choices" + player->objectName()] = choices;
            }
            int n = player->getMark("&tenyearzhongjian+draw");
            room->setPlayerMark(player, "&tenyearzhongjian+draw", 0);
            LogMessage log;
            log.type = "#ZhenguEffect";
            log.from = player;
            log.arg = objectName();
            room->sendLog(log);
            player->drawCards(2 * n, objectName());
            if (xinxianyings.isEmpty()) return false;
            room->sortByActionOrder(xinxianyings);
            room->drawCards(xinxianyings, 1, objectName());
        }
        return false;
    }
};

class TenyearCaishi : public TriggerSkill
{
public:
    TenyearCaishi() : TriggerSkill("tenyearcaishi")
    {
        events << EventPhaseEnd << CardsMoveOneTime;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->getPhase() != Player::Draw) return false;
        if (event == EventPhaseEnd) {
            QVariantList vids = player->tag["Tenyearcaishi_ids"].toList();
            if (vids.isEmpty()) return false;

            QList<int> ids = ListV2I(vids);
            player->tag.remove("Tenyearcaishi_ids");
            bool same = true;
            Card::Suit suit = Sanguosha->getCard(ids.first())->getSuit();
            foreach (int id, ids) {
                if (Sanguosha->getCard(id)->getSuit() != suit) {
                    same = false;
                    break;
                }
            }

            if (same) {
                room->addPlayerMark(player, "tenyearcaishi_extra-PlayClear");
                if (!player->hasSkill("tenyearzhongjian", true)) return false;
                LogMessage log;
                log.type = "#TenyearCaishiSame";
                log.from = player;
                log.arg = objectName();
                log.arg2 = "tenyearzhongjian";
                room->sendLog(log);
                room->notifySkillInvoked(player, objectName());
                room->broadcastSkillInvoke(objectName());
            } else {
                if (player->getLostHp() <= 0) return false;
                if (!player->askForSkillInvoke(this, "tenyearcaishi")) return false;
                room->broadcastSkillInvoke(objectName());
                room->recover(player, RecoverStruct("tenyearcaishi", player));
                room->addPlayerMark(player, "tenyearcaishi_pro-Clear");
            }
        } else {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
			if(move.to == player && move.to_place == Player::PlaceHand && move.from_places.contains(Player::DrawPile)){
				QVariantList vids = player->tag["Tenyearcaishi_ids"].toList();
				for (int i = 0; i < move.card_ids.length(); i++) {
					if (move.from_places.at(i) == Player::DrawPile && !vids.contains(move.card_ids.at(i)))
						vids << move.card_ids.at(i);
				}
				player->tag["Tenyearcaishi_ids"] = vids;
			}
        }
        return false;
    }
};

class TenyearCaishiPro : public ProhibitSkill
{
public:
    TenyearCaishiPro() : ProhibitSkill("#tenyearcaishi-pro")
    {
    }

    bool isProhibited(const Player *from, const Player *to, const Card *card, const QList<const Player *> &) const
    {
        return from == to && from->getMark("tenyearcaishi_pro-Clear") > 0 && !card->isKindOf("SkillCard");
    }
};

class Xialei : public TriggerSkill
{
public:
    Xialei() : TriggerSkill("xialei")
    {
        events << CardsMoveOneTime;
        frequency = Frequent;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (move.from != player || move.to_place != Player::DiscardPile) return false;

        int watch = 3 - player->getMark("&xialei_watch-Clear");
        if (watch <= 0) return false;

        bool red = false;
        for (int i = 0; i < move.card_ids.length(); i++) {
            int id = move.card_ids.at(i);
            if (!Sanguosha->getCard(id)->isRed()) continue;

            if (move.reason.m_reason == CardMoveReason::S_REASON_USE || move.reason.m_reason == CardMoveReason::S_REASON_LETUSE) {
                if (move.from_places.at(i) != Player::PlaceTable)
                    continue;
            } else {
                if (move.from_places.at(i) != Player::PlaceHand && move.from_places.at(i) != Player::PlaceEquip)
                    continue;
            }

            red = true;
            break;
        }
        if (!red) return false;

        if (!player->askForSkillInvoke(this)) return false;
        player->peiyin(this);

        QList<int> watch_cards = room->getNCards(watch, false);
        //room->returnToTopDrawPile(watch_cards);

        try {
            LogMessage log;
            log.type = "$ViewDrawPile";
            log.from = player;
            log.card_str = ListI2S(watch_cards).join("+");
            room->sendLog(log, player);

            log.type = "#ViewDrawPile";
            log.arg = QString::number(watch_cards.length());
            room->sendLog(log, room->getOtherPlayers(player, true));

            room->fillAG(watch_cards, player);
            int id = room->askForAG(player, watch_cards, false, objectName());
            room->clearAG(player);
            room->obtainCard(player, id, false);

            watch_cards.removeOne(id);
            if (watch_cards.isEmpty()) {
                if (room->hasCurrent())
                    room->addPlayerMark(player, "&xialei_watch-Clear");
                return false;
            }

            if (player->isDead()) {
                room->returnToTopDrawPile(watch_cards);
            } else {
                room->fillAG(watch_cards, player);
                bool put = player->askForSkillInvoke("xialei_put", "xialei_put");
                room->clearAG(player);

                if (put) {
                    LogMessage mes;
                    mes.type = "$XialeiPut";
                    mes.from = player;
                    mes.card_str = ListI2S(watch_cards).join("+");
                    room->sendLog(mes, player);

                    mes.type = "#XialeiPut";
                    mes.arg = QString::number(watch_cards.length());
                    room->sendLog(mes, room->getOtherPlayers(player, true));

                    room->returnToEndDrawPile(watch_cards);
                    if (room->hasCurrent())
                        room->addPlayerMark(player, "&xialei_watch-Clear");
                } else {
                    room->returnToTopDrawPile(watch_cards);
                    if (room->hasCurrent())
                        room->addPlayerMark(player, "&xialei_watch-Clear");
                }
            }
        }
        catch (TriggerEvent triggerEvent) {
            if (triggerEvent == TurnBroken || triggerEvent == StageChange) {
                if (!watch_cards.isEmpty())
                    room->returnToTopDrawPile(watch_cards);
            }
        }
        return false;
    }
};

AnzhiCard::AnzhiCard()
{
    target_fixed = true;
}

void AnzhiCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    JudgeStruct judge;
    judge.pattern = ".";
    judge.play_animation = false;
    judge.reason = "anzhi";
    judge.who = source;
    room->judge(judge);

    if (source->isDead()) return;

    if (judge.card->getColorString() == "red")
        room->setPlayerMark(source, "&xialei_watch-Clear", 0);
    else if (judge.card->getColorString() == "black") {
        QList<int> discardpile = room->getDiscardPile(), ids;
        foreach (int id, ListV2I(room->getTag("AnzhiRecord").toList())) {
            if (discardpile.contains(id))
                ids << id;
        }
        if (ids.isEmpty()) return;

        QList<ServerPlayer *> targets = room->getAllPlayers();
		ServerPlayer *p = room->getCurrent();
        if (p) targets.removeOne(p);

        ServerPlayer *t = room->askForPlayerChosen(source, targets, "anzhi", "@anzhi-target", true);
        if (!t) return;

        DummyCard *dummy = new DummyCard();
        for (int i = 0; i < 2; i++) {
            if (ids.isEmpty() || source->isDead()) break;
            room->fillAG(ids, source);
            int id = room->askForAG(source, ids, false, "anzhi", QString("@anzhi-get:%1:%2").arg(t->objectName()).arg(i + 1));
            room->clearAG(source);
            ids.removeOne(id);
            dummy->addSubcard(id);
        }
        if (dummy->subcardsLength() > 0 && t->isAlive())
            room->obtainCard(t, dummy);
        delete dummy;

        if (room->hasCurrent() && source->isAlive())
            room->addPlayerMark(source, "anzhi_wuxiao-Clear");
    }
}

class AnzhiVS : public ZeroCardViewAsSkill
{
public:
    AnzhiVS() : ZeroCardViewAsSkill("anzhi")
    {
    }

    const Card *viewAs() const
    {
        return new AnzhiCard;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getMark("anzhi_wuxiao-Clear") <= 0;
    }
};

class Anzhi : public TriggerSkill
{
public:
    Anzhi() : TriggerSkill("anzhi")
    {
        events << Damaged;
        view_as_skill = new AnzhiVS;
        waked_skills = "#anzhi";
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (event == Damaged) {
            if (!player->askForSkillInvoke(this)) return false;
            player->peiyin(this);
            AnzhiCard *c = new AnzhiCard;
            QList<ServerPlayer *> targets;
            c->use(room, player, targets);
            delete c;
        }
        return false;
    }
};

class AnzhiRecord : public TriggerSkill
{
public:
    AnzhiRecord() : TriggerSkill("#anzhi")
    {
        events << CardsMoveOneTime << EventPhaseChanging;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    int getPriority(TriggerEvent triggerEvent) const
    {
        if (triggerEvent == EventPhaseChanging)
            return 0;
        return TriggerSkill::getPriority(triggerEvent);
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *, QVariant &data) const
    {
        if (event == CardsMoveOneTime) {
            if (!room->hasCurrent()) return false;
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.to_place != Player::DiscardPile) return false;
            QVariantList records = room->getTag("AnzhiRecord").toList();
            foreach (int id, move.card_ids) {
                if (records.contains(QVariant(id))) continue;
                records << id;
            }
            room->setTag("AnzhiRecord", records);
        } else {
            if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
            room->removeTag("AnzhiRecord");
        }
        return false;
    }
};

class TenyearWangyuan : public TriggerSkill
{
public:
    TenyearWangyuan() : TriggerSkill("tenyearwangyuan")
    {
        events << CardsMoveOneTime;
        frequency = Frequent;
    }

    static void addWang(ServerPlayer *player)
    {
        if (player->isDead()) return;
        Room *room = player->getRoom();
        QStringList names;
        QList<int> pile = player->getPile("tyrjwywang"), drawpile = room->getDrawPile(), ids;
        foreach (int id, pile) {
            const Card *c = Sanguosha->getCard(id);
            QString name = c->objectName();
            if (c->isKindOf("Slash"))
                name = "slash";
            if (!names.contains(name))
                names << name;
        }
        foreach (int id, drawpile) {
            const Card *c = Sanguosha->getCard(id);
            if (!c->isKindOf("BasicCard") && !c->isKindOf("TrickCard")) continue;
            QString name = c->objectName();
            if (c->isKindOf("Slash"))
                name = "slash";
            if (names.contains(name)) continue;
            ids << id;
        }
        if (ids.isEmpty()) return;
        int id = ids.at(qrand() % ids.length());
        player->addToPile("tyrjwywang", id);
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (move.from != player || player->hasFlag("CurrentPlayer")) return false;
        if (!move.from_places.contains(Player::PlaceHand) && !move.from_places.contains(Player::PlaceEquip)) return false;
        if (player->getPile("tyrjwywang").length() > Sanguosha->getPlayerCount(room->getMode())) return false;
        if (!player->askForSkillInvoke(this)) return false;
        player->peiyin(this);
        addWang(player);
        return false;
    }
};

class TenyearLiying : public TriggerSkill
{
public:
    TenyearLiying() : TriggerSkill("tenyearliying")
    {
        events << CardsMoveOneTime;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (room->getTag("FirstRound").toBool()) return false;
        if (!room->hasCurrent() || player->getPhase() == Player::Draw || player->getMark("tenyearliyingUsed-Clear") > 0) return false;
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (move.to != player || move.to_place != Player::PlaceHand) return false;

        QList<int> move_ids = move.card_ids, ids;
        foreach (int id, move_ids) {
            if (!player->hasCard(id)) continue;
            ids << id;
        }
        if (ids.isEmpty()) return false;

        room->fillAG(ids, player);
        ServerPlayer *t = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@tenyearliying-give", true, true);
        room->clearAG(player);
        if (!t) return false;
        room->addPlayerMark(player, "tenyearliyingUsed-Clear");
        player->peiyin(this);

        room->giveCard(player, t, ids, objectName());
        player->drawCards(1, objectName());

        if (player->getPhase() == Player::NotActive) return false;
        if (player->getPile("tyrjwywang").length() > Sanguosha->getPlayerCount(room->getMode())) return false;
        TenyearWangyuan::addWang(player);
        return false;
    }
};

TenyearLingyinCard::TenyearLingyinCard()
{
    will_throw = false;
    target_fixed = true;
    handling_method = Card::MethodNone;
}

void TenyearLingyinCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    LogMessage log;
    log.type = "$KuangbiGet";
    log.from = source;
    log.arg = "tyrjwywang";
    log.card_str = ListI2S(subcards).join("+");
    room->sendLog(log);
    room->obtainCard(source, this, true);

    QList<int> pile = source->getPile("tyrjwywang");
    if (pile.isEmpty()) return;
    Card::Color color = Sanguosha->getCard(pile.first())->getColor();
    foreach (int id, pile) {
        if (Sanguosha->getCard(id)->getColor() != color)
            return;
    }
    room->addPlayerMark(source, "&tenyearlingyinBuff-Clear");
    room->setPlayerMark(source, "ViewAsSkill_tenyearlingyinEffect", 1);
}

class TenyearLingyinVS : public ViewAsSkill
{
public:
    TenyearLingyinVS() : ViewAsSkill("tenyearlingyin")
    {
        expand_pile = "tyrjwywang";
        response_or_use = true;
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_PLAY) {
            if (!selected.isEmpty() || Self->getPile("tyrjwywang").contains(to_select->getEffectiveId())) return false;
            if (!to_select->isKindOf("Armor") && !to_select->isKindOf("Weapon")) return false;
            Duel *duel = new Duel(Card::SuitToBeDecided, -1);
            duel->setSkillName(objectName());
            duel->addSubcard(to_select);
            duel->deleteLater();
            return duel->isAvailable(Self);
        } else {
            QString pattern = Sanguosha->currentRoomState()->getCurrentCardUsePattern();
            if (pattern == "@@tenyearlingyin") {
                int lun = Self->getMark("tenyearlingyin_lun-PalyClear");
                return Self->getPile("tyrjwywang").contains(to_select->getEffectiveId()) && selected.length() < lun;
            }
        }
        return false;
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (cards.isEmpty()) return NULL;

        if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_PLAY) {
            Duel *duel = new Duel(Card::SuitToBeDecided, -1);
            duel->setSkillName(objectName());
            duel->addSubcards(cards);
            return duel;
        } else {
            QString pattern = Sanguosha->currentRoomState()->getCurrentCardUsePattern();
            if (pattern == "@@tenyearlingyin") {
                TenyearLingyinCard *c = new TenyearLingyinCard;
                c->addSubcards(cards);
                return c;
            }
        }
        return NULL;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getMark("&tenyearlingyinBuff-Clear") > 0;
    }

    bool isEnabledAtResponse(const Player *, const QString &pattern) const
    {
        return pattern == "@@tenyearlingyin";
    }
};

class TenyearLingyin : public PhaseChangeSkill
{
public:
    TenyearLingyin() : PhaseChangeSkill("tenyearlingyin")
    {
        view_as_skill = new TenyearLingyinVS;
        waked_skills = "#tenyearlingyin";
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPile("tyrjwywang").isEmpty() || player->getPhase() != Player::Play) return false;
        int lun = room->getTag("TurnLengthCount").toInt();
        if (lun <= 0) return false;
        room->setPlayerMark(player, "tenyearlingyin_lun-PalyClear", lun);
        room->askForUseCard(player, "@@tenyearlingyin", "@tenyearlingyin:" + QString::number(lun), -1, Card::MethodNone);
        return false;
    }
};

class TenyearLingyinEffect : public TriggerSkill
{
public:
    TenyearLingyinEffect() : TriggerSkill("#tenyearlingyin")
    {
        events << ConfirmDamage << EventPhaseChanging;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == ConfirmDamage) {
            DamageStruct damage = data.value<DamageStruct>();
            if (player == damage.to) return false;
            int mark = player->getMark("&tenyearlingyinBuff-Clear");
            if (mark <= 0) return false;

            damage.damage += mark;
            data = QVariant::fromValue(damage);

            LogMessage log;
            log.type = "#XionghuoDamage";
            log.from = player;
            log.arg = "tenyearlingyin";
            log.to << damage.to;
            log.arg2 = QString::number(damage.damage);
            room->sendLog(log);
            room->notifySkillInvoked(player, "tenyearlingyin");
            player->peiyin("tenyearlingyin");
        } else {
            if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
            room->setPlayerMark(player, "ViewAsSkill_tenyearlingyinEffect", 0);
        }
        return false;
    }
};

CaizhuangCard::CaizhuangCard()
{
    target_fixed = true;
}

int CaizhuangCard::getSuitsNum(ServerPlayer *source) const
{
    QList<Card::Suit> suits;
    foreach (const Card *c, source->getHandcards()) {
        Card::Suit suit = c->getSuit();
        if (suits.contains(suit)) continue;
        suits << suit;
    }
    return suits.length();
}

void CaizhuangCard::use(Room *, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    QList<Card::Suit> suits;
    foreach (int id, subcards) {
        Card::Suit suit = Sanguosha->getCard(id)->getSuit();
        if (suits.contains(suit)) continue;
        suits << suit;
    }
    while (getSuitsNum(source) < suits.length()) {
        if (source->isDead()) break;
        source->drawCards(1, "caizhuang");
    }
}

class Caizhuang : public ViewAsSkill
{
public:
    Caizhuang() : ViewAsSkill("caizhuang")
    {
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        if (Self->isJilei(to_select)) return false;
        foreach (const Card *c, selected) {
            if (to_select->getSuit() == c->getSuit())
                return false;
        }
        return true;
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (cards.isEmpty()) return NULL;
        CaizhuangCard *c = new CaizhuangCard;
        c->addSubcards(cards);
        return c;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("CaizhuangCard");
    }
};

class Huayi : public PhaseChangeSkill
{
public:
    Huayi() : PhaseChangeSkill("huayi")
    {
        frequency = Frequent;
        waked_skills = "#huayi";
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Finish) return false;
        if (!player->askForSkillInvoke(this)) return false;
        player->peiyin(this);

        JudgeStruct judge;
        judge.pattern = ".";
        judge.reason = objectName();
        judge.who = player;
        judge.play_animation = false;
        room->judge(judge);

        QString phase = QString::number((int)Player::RoundStart);
        if (judge.card->isBlack())
            room->addPlayerMark(player, "&huayi+black-Self" + phase + "Clear");
        else if (judge.card->isRed())
            room->addPlayerMark(player, "&huayi+red-Self" + phase + "Clear");
        return false;
    }
};

class HuayiEffect : public TriggerSkill
{
public:
    HuayiEffect() : TriggerSkill("#huayi")
    {
        events << EventPhaseChanging << Damaged;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        QString phase = QString::number((int)Player::RoundStart);
        if (event == EventPhaseChanging) {
            if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (p->isDead()) continue;
                int mark = p->getMark("&huayi+red-Self" + phase + "Clear");
                for (int i = 0; i < mark; i++) {
                    if (p->isDead()) break;
                    room->sendCompulsoryTriggerLog(p, "huayi", true, true);
                    p->drawCards(1, "huayi");
                }
            }
        } else {
            if (player->isDead()) return false;
            int mark = player->getMark("&huayi+black-Self" + phase + "Clear");
            for (int i = 0; i < mark; i++) {
                if (player->isDead()) break;
                room->sendCompulsoryTriggerLog(player, "huayi", true, true);
                player->drawCards(2, "huayi");
            }
        }
        return false;
    }
};






TenyearXdPackage::TenyearXdPackage()
    : Package("TenyearXd")
{
    General *tenyear_baosanniang = new General(this, "tenyear_baosanniang*qifu", "shu", 3, false);
    tenyear_baosanniang->addSkill("wuniang");
    tenyear_baosanniang->addSkill(new TenyearXushen);
    tenyear_baosanniang->addRelateSkill("tenyearzhennan");

    General *second_tenyear_baosanniang = new General(this, "second_tenyear_baosanniang*qifu", "shu", 3, false);
    second_tenyear_baosanniang->addSkill(new SecondWuniang);
    second_tenyear_baosanniang->addSkill(new SecondXushen);
    second_tenyear_baosanniang->addRelateSkill("secondzhennan");
	skills << new TenyearZhennan << new SecondZhennan;

    General *tenyear_zhaoxiang = new General(this, "tenyear_zhaoxiang*qifu", "shu", 4, false);
    tenyear_zhaoxiang->addSkill("tenyearfanghun");
    tenyear_zhaoxiang->addSkill(new TenyearFuhan);

    General *tenyear_guansuo = new General(this, "tenyear_guansuo*qifu", "shu", 4);
    tenyear_guansuo->addSkill("xiefang");
    tenyear_guansuo->addSkill(new TenyearZhengnan);

    General *tenyear_zhangqiying = new General(this, "tenyear_zhangqiying*qifu", "qun", 3, false);
    tenyear_zhangqiying->addSkill("falu");
    tenyear_zhangqiying->addSkill(new TenyearZhenyi);
    tenyear_zhangqiying->addSkill("dianhua");

    General *zhouyi = new General(this, "zhouyi*xd_yinyu", "wu", 3, false);
    zhouyi->addSkill(new Zhukou);
    zhouyi->addSkill(new ZhukouDamage);
    zhouyi->addSkill(new Mengqing);
    zhouyi->addRelateSkill("yuyun");
    related_skills.insertMulti("zhukou", "#zhukou");
    zhouyi->addSkill("#jingce-record");
    related_skills.insertMulti("zhukou", "#jingce-record");
    addMetaObject<ZhukouCard>();
	skills << new Yuyun << new YuyunTargetMod;

    General *shenjiangwei = new General(this, "shenjiangwei*xd_shenwu", "god");
    shenjiangwei->addSkill(new Tianren);
    shenjiangwei->addSkill(new Jiufa);
    shenjiangwei->addSkill(new Pingxiang);
    shenjiangwei->addSkill(new PingxiangMaxCards);
    related_skills.insertMulti("pingxiang", "#pingxiang");
    addMetaObject<PingxiangCard>();

    General *shenmachao = new General(this, "shenmachao*xd_shenwu", "god");
    shenmachao->addSkill(new Shouli);
    shenmachao->addSkill(new ShouliBuff);
    shenmachao->addSkill(new Hengwu);
    related_skills.insertMulti("shouli", "#shouli");
    addMetaObject<ShouliCard>();

    General *shenzhangfei = new General(this, "shenzhangfei*xd_shenwu", "god");
    shenzhangfei->addSkill(new Shencai);
    shenzhangfei->addSkill(new ShencaiKeep);
    shenzhangfei->addSkill(new Xunshi);
    shenzhangfei->addSkill(new XunshiTarget);
    shenzhangfei->addSkill(new XunshiTrigger);
    addMetaObject<ShencaiCard>();

    General *shendengai = new General(this, "shendengai*xd_shenwu", "god");
    shendengai->addSkill(new Tuoyu);
    shendengai->addSkill(new TuoyuEffect);
    shendengai->addSkill(new TuoyuTargetMod);
    shendengai->addSkill(new Xianjin);
    shendengai->addSkill(new Qijing);
    addMetaObject<TuoyuCard>();
	skills << new Cuixin << new CuixinTargetMod;


    General *tenyear_wutugu = new General(this, "tenyear_wutugu", "qun", 15);
    tenyear_wutugu->addSkill(new TenyearRanshang);
    tenyear_wutugu->addSkill(new TenyearHanyong);

    General *wenyang = new General(this, "wenyang", "wei", 5);
    wenyang->addSkill(new Lvli);
    wenyang->addSkill(new Choujue);
    wenyang->addRelateSkill("beishui");
    wenyang->addRelateSkill("qingjiao");
	skills << new Beishui << new Qingjiao;

    General *tenyear_xiahouba = new General(this, "tenyear_xiahouba", "shu");
    tenyear_xiahouba->addSkill(new TenyearBaobian);
    tenyear_xiahouba->addRelateSkill("tiaoxin");
    tenyear_xiahouba->addRelateSkill("tenyearpaoxiao");
    tenyear_xiahouba->addRelateSkill("tenyearshensu");

    General *huangfusong = new General(this, "huangfusong", "qun", 4);
    huangfusong->addSkill(new Fenyue);
    huangfusong->addSkill(new FenyueRevived);
    related_skills.insertMulti("fenyue", "#fenyue-revived");
    addMetaObject<FenyueCard>();

    General *wangshuang = new General(this, "wangshuang*xh_tianzhu", "wei", 8);
    wangshuang->addSkill(new Zhuilie);
    wangshuang->addSkill(new ZhuilieSlash);
    related_skills.insertMulti("zhuilie", "#zhuilie-slash");

    General *tenyear_liuzan = new General(this, "tenyear_liuzan", "wu", 4);
    tenyear_liuzan->addSkill(new TenyearFenyin);
    tenyear_liuzan->addSkill(new Liji);
    addMetaObject<LijiCard>();

    General *tenyear_huangzu = new General(this, "tenyear_huangzu", "qun", 4);
    tenyear_huangzu->addSkill(new TenyearJinggong);
    tenyear_huangzu->addSkill(new TenyearJinggongTargetMod);
    tenyear_huangzu->addSkill(new TenyearXiaojun);
    tenyear_huangzu->addSkill(new FakeMoveSkill("tenyearxiaojun"));
    related_skills.insertMulti("tenyearjinggong", "#tenyearjinggong");
    related_skills.insertMulti("tenyearxiaojun", "#tenyearxiaojun-fake-move");


    General *tenyear_zhangbao = new General(this, "tenyear_zhangbao", "qun", 3);
    tenyear_zhangbao->addSkill("tenyearzhoufu");
    tenyear_zhangbao->addSkill(new TenyearYingbing);

    General *gexuan = new General(this, "gexuan", "wu", 3);
    gexuan->addSkill(new Lianhua);
    gexuan->addSkill(new LianhuaEffect);
    gexuan->addSkill(new Zhafu);
    related_skills.insertMulti("lianhua", "#lianhua-effect");
    addMetaObject<ZhafuCard>();

    General *tenyear_guanlu = new General(this, "tenyear_guanlu", "wei", 3);
    tenyear_guanlu->addSkill("tenyeartuiyan");
    tenyear_guanlu->addSkill("busuan");
    tenyear_guanlu->addSkill("tenyearmingjie");

    General *puyuan = new General(this, "puyuan", "shu", 4);
    puyuan->addSkill(new Tianjiang);
    puyuan->addSkill(new Zhuren);
    addMetaObject<TianjiangCard>();
    addMetaObject<ZhurenCard>();

    General *wufan = new General(this, "wufan", "wu", 4);
    wufan->addSkill(new Tianyun);
    wufan->addSkill(new TianyunInitial);
    wufan->addSkill(new Yuyan);
    wufan->addSkill(new YuyanEffect);
    related_skills.insertMulti("tianyun", "#tianyun");
    related_skills.insertMulti("yuyan", "#yuyan");

    General *dukui = new General(this, "dukui", "wei", 3);
    dukui->addSkill(new Fanyin);
    dukui->addSkill(new FanyinEffect);
    dukui->addSkill(new FanyinTargetMod);
    dukui->addSkill(new Peiqi);

    General *tenyearzhouxuan = new General(this, "tenyearzhouxuan", "wei", 3);
    tenyearzhouxuan->addSkill(new Wumei);
    tenyearzhouxuan->addSkill(new Zhanmeng);
    tenyearzhouxuan->addSkill(new ZhanmengEffect);

    General *zhujianping = new General(this, "zhujianping", "qun", 3);
    zhujianping->addSkill(new Xiangmian);
    zhujianping->addSkill(new Tianji);
    addMetaObject<XiangmianCard>();

    General *zerong = new General(this, "zerong", "qun", 4);
    zerong->addSkill(new Cansi);
    zerong->addSkill(new CansiDraw);
    zerong->addSkill(new Fozong);


    General *tenyear_wangyun = new General(this, "tenyear_wangyun", "qun", 4);
    tenyear_wangyun->addSkill(new TenyearLianji);
    tenyear_wangyun->addSkill(new TenyearMoucheng);
    tenyear_wangyun->addRelateSkill("tenyearjingong");
    addMetaObject<TenyearLianjiCard>();

    General *jianggan = new General(this, "jianggan*xh_sibi", "wei", 3);
    jianggan->addSkill(new Weicheng);
    jianggan->addSkill(new Daoshu);
    addMetaObject<DaoshuCard>();

    General *zhaoang = new General(this, "zhaoang", "wei", 4);
    zhaoang->setStartHp(3);
    zhaoang->addSkill(new Zhongjie);
    zhaoang->addSkill(new Sushou);
    zhaoang->addSkill(new FakeMoveSkill("sushou"));
    related_skills.insertMulti("sushou", "#sushou-fake-move");
    addMetaObject<SushouCard>();

    General *tenyear_liuye = new General(this, "tenyear_liuye", "wei", 3);
    tenyear_liuye->addSkill(new TenyearPoyuan);
    tenyear_liuye->addSkill(new FakeMoveSkill("tenyearpoyuan"));
    tenyear_liuye->addSkill(new TenyearHuace);
    related_skills.insertMulti("tenyearpoyuan", "#tenyearpoyuan-fake-move");

    General *yanghong = new General(this, "yanghong", "qun", 3);
    yanghong->addSkill(new JianjiYH);
    yanghong->addSkill(new JianjiYHTargetMod);
    yanghong->addSkill(new Yuanmo);
    yanghong->addSkill(new YuanmoRange);
    addMetaObject<JianjiYHCard>();


    General *tenyear_zhugeke = new General(this, "tenyear_zhugeke", "wu", 3);
    tenyear_zhugeke->addSkill(new TenyearAocai);
    tenyear_zhugeke->addSkill(new TenyearDuwu);
    addMetaObject<TenyearAocaiCard>();
    addMetaObject<TenyearDuwuCard>();

    General *tenyear_chenlin = new General(this, "tenyear_chenlin", "wei", 3);
    tenyear_chenlin->addSkill("bifa");
    tenyear_chenlin->addSkill(new TenyearSongci);
    addMetaObject<TenyearSongciCard>();

    General *tenyear_yangxiu = new General(this, "tenyear_yangxiu", "wei", 3);
    tenyear_yangxiu->addSkill(new TenyearDanlao);
    tenyear_yangxiu->addSkill(new TenyearJilei);
    tenyear_yangxiu->addSkill(new TenyearJileiClear);
    related_skills.insertMulti("tenyearjilei", "#tenyearjilei-clear");

    General *luotong = new General(this, "luotong", "wu", 3);
    luotong->addSkill(new Jinjian);
    luotong->addSkill(new JinjianEffect);
    luotong->addSkill(new Renzheng);
    related_skills.insertMulti("jinjian", "#jinjian");

    General *wangchang = new General(this, "wangchang", "wei", 3);
    wangchang->addSkill(new Kaiji);
    wangchang->addSkill(new Pingxi);
    wangchang->addSkill(new PingxiDiscard);
    related_skills.insertMulti("pingxi", "#pingxi_discard");
    addMetaObject<KaijiCard>();

    General *chengbing = new General(this, "chengbing", "wu", 3);
    chengbing->addSkill(new Jingzao);
    chengbing->addSkill(new Enyu);
    addMetaObject<JingzaoCard>();

    General *tenyear_yangbiao = new General(this, "tenyear_yangbiao", "qun", 3);
    tenyear_yangbiao->addSkill(new TenyearZhaohan);
    tenyear_yangbiao->addSkill(new TenyearJinjie);
    tenyear_yangbiao->addSkill(new TenyearJinjieTurn);
    tenyear_yangbiao->addSkill(new TenyearJue);
    addMetaObject<TenyearZhaohanCard>();
    addMetaObject<TenyearJueCard>();


    General *tenyear_zhugeguo = new General(this, "tenyear_zhugeguo", "shu", 3, false);
    tenyear_zhugeguo->addSkill(new TenyearYuhua);
    tenyear_zhugeguo->addSkill(new TenyearQirang);
    tenyear_zhugeguo->addSkill(new TenyearQirangEffect);
    related_skills.insertMulti("tenyearqirang", "#tenyearqirang");

    General *huaman = new General(this, "huaman", "shu", 3, false);
    huaman->addSkill(new SpManyi);
    huaman->addSkill(new Mansi);
    huaman->addSkill(new Souying);
    huaman->addSkill(new Zhanyuan);
    huaman->addSkill(new ZhanyuanRecord("zhanyuan"));
    huaman->addRelateSkill("xili");
    related_skills.insertMulti("zhanyuan", "#zhanyuan");
	skills << new Xili << new ZhanyuanRecord("secondzhanyuan");

    General *tenyear_xinxianying = new General(this, "tenyear_xinxianying", "wei", 3, false);
    tenyear_xinxianying->addSkill(new TenyearZhongjian);
    tenyear_xinxianying->addSkill(new TenyearCaishi);
    tenyear_xinxianying->addSkill(new TenyearCaishiPro);
    related_skills.insertMulti("tenyearcaishi", "#tenyearcaishi-pro");
    addMetaObject<TenyearZhongjianCard>();

    General *xuelingyun = new General(this, "xuelingyun", "wei", 3, false);
    xuelingyun->addSkill(new Xialei);
    xuelingyun->addSkill(new Anzhi);
    xuelingyun->addSkill(new AnzhiRecord);
    addMetaObject<AnzhiCard>();

    General *tenyear_ruiji = new General(this, "tenyear_ruiji", "wu", 4, false);
    tenyear_ruiji->addSkill(new TenyearWangyuan);
    tenyear_ruiji->addSkill(new TenyearLiying);
    tenyear_ruiji->addSkill(new TenyearLingyin);
    tenyear_ruiji->addSkill(new TenyearLingyinEffect);
    addMetaObject<TenyearLingyinCard>();

    General *duanqiaoxiao = new General(this, "duanqiaoxiao", "wei", 3, false);
    duanqiaoxiao->addSkill(new Caizhuang);
    duanqiaoxiao->addSkill(new Huayi);
    duanqiaoxiao->addSkill(new HuayiEffect);
    addMetaObject<CaizhuangCard>();

















}

ADD_PACKAGE(TenyearXd)