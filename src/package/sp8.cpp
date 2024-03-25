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
                if (Sanguosha->getCard(id)->getNumber() == 7)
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
            log.card_str = IntList2StringList(guanxing).join("+");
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
        QList<int> zhizhes = VariantList2IntList(player->tag["ZhizheIds"].toList());
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (move.to_place != Player::DiscardPile) return false;
        if (move.reason.m_reason != CardMoveReason::S_REASON_USE && move.reason.m_reason != CardMoveReason::S_REASON_LETUSE &&
                move.reason.m_reason != CardMoveReason::S_REASON_RESPONSE) return false;
        if (move.from != player && move.reason.m_playerId != player->objectName()) return false;

        foreach (int id, move.card_ids) {
            if (player->isDead()) break;
            if (!zhizhes.contains(id) || Sanguosha->getEngineCard(id)->getSubtype() != "zhizhe_card") continue;
            const Card *c = Sanguosha->getCard(id);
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
                const Card *c = Sanguosha->getCard(id);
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
                const Card *c = Sanguosha->getCard(id);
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
            int num = Sanguosha->getCard(id)->getNumber();
            foreach (int id2, liangchu) {
                if (id2 == id) continue;
                int num2 = Sanguosha->getCard(id2)->getNumber();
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

                int num = Sanguosha->getCard(id)->getNumber();
                foreach (int id2, chongfu) {
                    int num2 = Sanguosha->getCard(id2)->getNumber();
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
    ServerPlayer *from = card_use.from;
    Room *room = from->getRoom();
    ServerPlayer *owner = room->getCardOwner(subcards.first());

    if (user_string.contains("jink") || user_string.contains("Jink")) {
        Jink *jink = new Jink(Card::SuitToBeDecided, -1);
        jink->setSkillName("shouli");
        jink->addSubcards(subcards);
		if (from->isLocked(jink)) return NULL;

        if (room->hasCurrent() && owner) {
            addMark(from, owner);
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
        if (from->isLocked(slash)) return NULL;

        if (room->hasCurrent() && owner) {
            addMark(from, owner);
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
            const Card *c = Sanguosha->getCard(id);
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

        foreach (ServerPlayer *p, players) {
            if(p->isDead()) continue;
			QList<const Card *> can_uses;
            foreach (const Card *c, horses) {
                if (p->canUse(c, p, true))
                    can_uses << c;
            }
            if (can_uses.isEmpty()) continue;

            const Card *c = can_uses.at(qrand() % can_uses.length());
            horses.removeOne(c);
            room->useCard(CardUseStruct(c, p, p));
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
				if (mark == 0) continue;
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
        if (event == CardUsed)
            c = data.value<CardUseStruct>().card;
        else
            c = data.value<CardResponseStruct>().m_card;
        if (!c || c->isKindOf("SkillCard")) return false;

        bool invoke = true;
        Card::Suit suit = c->getSuit();
        foreach (const Card *card, player->getHandcards()) {
            if (card->getSuit() == suit) {
                invoke = false;
                break;
            }
        }
        if (!invoke) return false;

        int num = 0;
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            foreach (const Card *card, p->getEquips()) {
                if (card->getSuit() == suit)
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















}

ADD_PACKAGE(TenyearXd)