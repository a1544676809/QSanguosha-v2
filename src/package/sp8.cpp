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
        if (!use.card->isNDTrick()) return false;
        if (use.to.length() <= 1) return false;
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
        if (triggerEvent == PreCardUsed)
            return 5;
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




TenyearXdQifuPackage::TenyearXdQifuPackage()
    : Package("TenyearXdQifu")
{
    General *tenyear_baosanniang = new General(this, "tenyear_baosanniang", "shu", 3, false);
    tenyear_baosanniang->addSkill("wuniang");
    tenyear_baosanniang->addSkill(new TenyearXushen);
    tenyear_baosanniang->addRelateSkill("tenyearzhennan");

    General *second_tenyear_baosanniang = new General(this, "second_tenyear_baosanniang", "shu", 3, false);
    second_tenyear_baosanniang->addSkill(new SecondWuniang);
    second_tenyear_baosanniang->addSkill(new SecondXushen);
    second_tenyear_baosanniang->addRelateSkill("secondzhennan");
	skills << new TenyearZhennan << new SecondZhennan;

    General *tenyear_zhaoxiang = new General(this, "tenyear_zhaoxiang", "shu", 4, false);
    tenyear_zhaoxiang->addSkill("tenyearfanghun");
    tenyear_zhaoxiang->addSkill(new TenyearFuhan);

    General *tenyear_guansuo = new General(this, "tenyear_guansuo", "shu", 4);
    tenyear_guansuo->addSkill("xiefang");
    tenyear_guansuo->addSkill(new TenyearZhengnan);

    General *tenyear_zhangqiying = new General(this, "tenyear_zhangqiying", "qun", 3, false);
    tenyear_zhangqiying->addSkill("falu");
    tenyear_zhangqiying->addSkill(new TenyearZhenyi);
    tenyear_zhangqiying->addSkill("dianhua");


}

ADD_PACKAGE(TenyearXdQifu)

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



TenyearXdYinyuPackage::TenyearXdYinyuPackage()
    : Package("TenyearXdYinyu")
{

    General *zhouyi = new General(this, "zhouyi", "wu", 3, false);
    zhouyi->addSkill(new Zhukou);
    zhouyi->addSkill(new ZhukouDamage);
    zhouyi->addSkill(new Mengqing);
    zhouyi->addRelateSkill("yuyun");
    related_skills.insertMulti("zhukou", "#zhukou");
    zhouyi->addSkill("#jingce-record");
    related_skills.insertMulti("zhukou", "#jingce-record");
    addMetaObject<ZhukouCard>();
	skills << new Yuyun << new YuyunTargetMod;

}

ADD_PACKAGE(TenyearXdYinyu)
