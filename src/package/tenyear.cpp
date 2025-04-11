#include "tenyear.h"
//#include "settings.h"
//#include "skill.h"
//#include "standard.h"
#include "yjcm2013.h"
#include "clientplayer.h"
//#include "clientstruct.h"
#include "engine.h"
#include "maneuvering.h"
#include "wrapped-card.h"
#include "room.h"
#include "roomthread.h"
//#include "json.h"
#include "wind.h"
#include "mobile.h"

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
            foreach (int id, room->getDrawPile()) {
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
        if (c->isKindOf("Slash")) name = "slash";
        if (player->getMark("qingshiUsed_" + name + "-Clear") > 0) return false;

        bool same = false;
        foreach (const Card *card, player->getHandcards()) {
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
        if (!damage.card || !damage.card->hasFlag("QingshiDamage_" + damage.to->objectName())) return false;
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
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (move.to_place != Player::DiscardPile) return false;
        if (move.reason.m_reason != CardMoveReason::S_REASON_USE && move.reason.m_reason != CardMoveReason::S_REASON_LETUSE
			&& move.reason.m_reason != CardMoveReason::S_REASON_RESPONSE) return false;
        if (move.from != player && move.reason.m_playerId != player->objectName()) return false;
        QList<int> zhizhes = ListV2I(player->tag["ZhizheIds"].toList());

        foreach (int id, move.card_ids) {
            if (!zhizhes.contains(id)) continue;
            const Card *c = Sanguosha->getCard(id);
            if (!room->CardInPlace(c, Player::DiscardPile)) continue;
            room->sendCompulsoryTriggerLog(player, this);
            player->obtainCard(c);
            room->setPlayerMark(player, "zhizheLimit_" + QString::number(id) + "_-Clear", 1);
            if (player->isDead()) break;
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
        return limitIds(target, false);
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
        int id = to_select->getEffectiveId();
        if (Sanguosha->getCardPlace(id) != Player::PlaceHand && Sanguosha->getCardPlace(id) != Player::PlaceEquip) return false;
        QString info = Sanguosha->currentRoom()->getTag("ZhizheFilter_" + QString::number(id)).toString();
        return info.split("+").length()>2;
    }

    const Card *viewAs(const Card *originalCard) const
    {
        QString info = Sanguosha->currentRoom()->getTag("ZhizheFilter_" + originalCard->toString()).toString();
        QStringList infos = info.split("+");
		Card *c = Sanguosha->cloneCard(infos[0], getSuit(infos[1]), infos[2].toInt());
		if (!c) return originalCard;
		if(infos.length()==3) info = "zhizhe";
		else info = infos[3];
		c->setSkillName(info);
		WrappedCard *card = Sanguosha->getWrappedCard(originalCard->getEffectiveId());
		card->takeOver(c);
		return card;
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
		waked_skills = "tenyearwusheng,tenyeardangxian,tenyearzhiman";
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
        if (!guansuo->hasSkill("tenyearwusheng", true)) choices << "tenyearwusheng";
        if (!guansuo->hasSkill("tenyeardangxian", true)) choices << "tenyeardangxian";
        if (!guansuo->hasSkill("tenyearzhiman", true)) choices << "tenyearzhiman";
        if (choices.isEmpty())
            guansuo->drawCards(3, objectName());
        else {
            QString choice = room->askForChoice(guansuo, "tenyearzhengnan", choices.join("+"), QVariant());
            if (!guansuo->hasSkill(choice, true))
                room->handleAcquireDetachSkills(guansuo, choice);
			if(choice=="tenyeardangxian"){
				room->addPlayerMark(guansuo, "tenyeardangxian");
				room->changeTranslation(guansuo, "tenyeardangxian", 2);
			}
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
                //new_card->deleteLater();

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
            if (use.card->getSkillNames().contains(objectName()))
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

    bool triggerable(const ServerPlayer *player) const
    {
        return player && player->isAlive()&&player->getPhase() == Player::Start
		&& player->getMark(objectName())<1 && player->hasSkill(this);
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        int wounded = 0;
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            if (p->isWounded())
                wounded++;
        }
		if(wounded <= player->getHp()&&!player->canWake("mengqing"))
			return false;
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
    YuyunTargetMod() : TargetModSkill("#yuyun")
    {
    }

    int getResidueNum(const Player *from, const Card *, const Player *to) const
    {
        if (from->getMark("yuyun_from-Clear") > 0 && to && to->getMark("yuyun_to-Clear") > 0)
            return 1000;
        return 0;
    }

    int getDistanceLimit(const Player *from, const Card *, const Player *to) const
    {
        if (from->getMark("yuyun_from-Clear") > 0 && to && to->getMark("yuyun_to-Clear") > 0)
            return 1000;
        if (from->getMark("tyzhanjue1-PlayClear") > 0)
            return 1000;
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

        QStringList records, _records;
        QString record = player->property("SkillDescriptionRecord_jiufa").toString();
        if (!record.isEmpty()) records = record.split("+");
        if (records.contains(name)) return false;
        records << name;
        foreach (QString str, records)
			_records << str << "|";
        room->setPlayerProperty(player, "SkillDescriptionRecord_jiufa", records.join("+"));
		player->setSkillDescriptionSwap(objectName(),"%arg11",_records.join("+"));
        room->changeTranslation(player, objectName(), 1);

        if (records.length() < 9 || !player->askForSkillInvoke(this)) return false;
        player->peiyin(this);
        room->setPlayerProperty(player, "SkillDescriptionRecord_jiufa", "");
		player->setSkillDescriptionSwap(objectName(),"%arg11","");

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
            CardMoveReason reason(CardMoveReason::S_REASON_NATURAL_ENTER, player->objectName(), objectName(), "");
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
                CardMoveReason reason(CardMoveReason::S_REASON_NATURAL_ENTER, player->objectName(), objectName(), "");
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
		card_use.m_addHistory = false;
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

        foreach (ServerPlayer *to, players) {
            if(to->isDead()) continue;
			QList<const Card *> can_uses;
            foreach (const Card *c, horses) {
                if (to->canUse(c, to))
                    can_uses << c;
            }
            if (can_uses.isEmpty()) continue;

            const Card *c = can_uses.at(qrand() % can_uses.length());
            room->useCard(CardUseStruct(c, to));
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
	QString trans = Sanguosha->translate(":" + judge.card->objectName());
	if (trans.contains("体力"))
        marks << "&szfscchi";
	if (trans.contains("武器"))
        marks << "&szfsczhang";
	if (trans.contains("打出"))
        marks << "&szfsctu";
	if (trans.contains("距离"))
        marks << "&szfscliu";

    if (marks.isEmpty()) {
        to->gainMark("&szfscsi");
        if (to->isAllNude()) return;
        int id = room->askForCardChosen(from, to, "hej", "shencai");
        room->obtainCard(from, id, false);
    } else {
        room->setPlayerMark(to, "&szfscchi", 0);
        room->setPlayerMark(to, "&szfsczhang", 0);
        room->setPlayerMark(to, "&szfsctu", 0);
        room->setPlayerMark(to, "&szfscliu", 0);
        foreach (QString mark, marks)
            to->gainMark(mark);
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
        events << Damaged << CardEffected << CardsMoveOneTime << EventPhaseStart << EventPhaseChanging;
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
        if (event == Damaged) {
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
                CardMoveReason reason(CardMoveReason::S_REASON_THROW, from->objectName(), objectName(), "");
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
        return to_select->isKindOf("TrickCard")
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
        if (card->getSuit()>5&&from->hasSkill("xunshi"))
            return 1000;
        return 0;
    }

    int getDistanceLimit(const Player *from, const Card *card, const Player *) const
    {
        if (card->getSuit()>5&&from->hasSkill("xunshi"))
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
			player->setSkillDescriptionSwap("shencai", "%arg1", QString::number(mark));
            room->changeTranslation(player, "shencai");
        } else {
			if (use.card->getSuit()<6) return false;
			player->setFlags("xunshi"+use.card->toString());
            LogMessage log;
            log.to = room->getCardTargets(player, use.card, use.to);
            log.to = room->askForPlayersChosen(player, log.to, objectName(), 0, 9, "@xunshi-add:" + use.card->objectName());
            if (log.to.isEmpty()) return false;

            log.type = "#QiaoshuiAdd";
            log.from = player;
            log.card_str = use.card->toString();
            log.arg = "xunshi";
            room->sendLog(log);
            use.to << log.to;
            room->sortByActionOrder(use.to);
            data = QVariant::fromValue(use);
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
            if (mark.contains("sdatyfengtian"))
                areas << "sdatyfengtian";
            if (mark.contains("sdatyqingqu"))
                areas << "sdatyqingqu";
            if (mark.contains("sdatyjunshan"))
                areas << "sdatyjunshan";
            break;
        }
        return areas;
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
				LogMessage log;
				log.type = "#TuoyuQingqu";
				log.arg = "sdatyqingqu";
				log.arg2 = use.card->objectName();
				room->sendLog(log);
				room->notifySkillInvoked(player, "tuoyu");
				player->peiyin("tuoyu");
				use.m_addHistory = false;
				data = QVariant::fromValue(use);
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
        return 0;
    }

    int getDistanceLimit(const Player *, const Card *card, const Player *) const
    {
        if (card->hasTip("sdatyqingqu") || card->hasFlag("sdatyqingqu"))
            return 1000;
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
        return target&&target->isAlive()
		&&target->getPhase() == Player::NotActive;
    }

    bool onPhaseChange(ServerPlayer *, Room *room) const
    {
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->isDead() || p->getMark(objectName()) > 0||!p->hasSkill(objectName())) continue;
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
        if (use.card->getSkillNames().contains(objectName())) return false;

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
        return 0;
    }

    int getDistanceLimit(const Player *, const Card *card, const Player *) const
    {
        if (card->getSkillName() == "cuixin" || (card->isKindOf("Slash") && card->hasFlag("cuixin_used_slash")))
            return 1000;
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
        return target&&target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        PhaseChangeStruct change = data.value<PhaseChangeStruct>();
        if (change.to != Player::NotActive) return false;
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->isDead() || p->getMark(objectName()) > 0 || !p->hasSkill(this)) continue;
            if (p->canWake("choujue") || qAbs(p->getHandcardNum() - p->getHp()) >= 3) {
                room->sendCompulsoryTriggerLog(p, this);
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

    bool triggerable(const ServerPlayer *player) const
    {
        return player && player->isAlive()&&player->getPhase() == Player::Start
		&& player->getMark(objectName())<1 && player->hasSkill(this);
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getHandcardNum()>=2&&player->getHp()>=2&&!player->canWake(objectName()))
			return false;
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
                    use.m_addHistory = false;
					data = QVariant::fromValue(use);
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

        QString mark = "";
        foreach (QString m, player->getMarkNames()) {
            if (m.startsWith("&tenyearfenyin") && player->getMark(m) > 0) {
                mark = m;
                break;
            }
        }
        foreach (int id, move.card_ids) {
            const Card *c = Sanguosha->getCard(id);
            if (mark == "" || !mark.contains(c->getSuitString() + "_char")) {
                int index = qrand() % 2 + 1;
                if (!player->getGeneralName().contains("liuzan") && !player->getGeneral2Name().contains("liuzan") &&
                        (player->getGeneralName().contains("wufan") || player->getGeneral2Name().contains("wufan")))
                    index += 2;

                room->sendCompulsoryTriggerLog(player, objectName(), true, true, index);

                if (mark != "") {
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
        if (damage.card->getSkillNames().contains(objectName()) || damage.card->hasFlag("tenyearjinggong_used_slash")) {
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
        room->throwCard(&dummy, objectName(), to, player);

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
    return targets.isEmpty() && to_select != Self && to_select->hasEquipArea(equip->location());
}

void TianjiangCard::onEffect(CardEffectStruct &effect) const
{
    const Card *card = Sanguosha->getCard(subcards.first());
    const EquipCard *equip = qobject_cast<const EquipCard *>(card->getRealCard());
    if (!equip) return;

    if (!effect.to->hasEquipArea(equip->location())) return;

    QList<CardsMoveStruct> exchangeMove;
    CardsMoveStruct move1(subcards.first(), effect.to, Player::PlaceEquip, CardMoveReason(CardMoveReason::S_REASON_PUT, effect.from->objectName(),
                          effect.to->objectName(), "tianjiang", ""));
    exchangeMove.append(move1);

    if (effect.to->getEquip(equip->location())) {
        CardsMoveStruct move2(effect.to->getEquip(equip->location())->getEffectiveId(), NULL, Player::DiscardPile,
            CardMoveReason(CardMoveReason::S_REASON_CHANGE_EQUIP, effect.to->objectName()));
        exchangeMove.append(move2);
    }
    Room *room = effect.from->getRoom();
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
        CardMoveReason reason(CardMoveReason::S_REASON_PUT, player->objectName(), objectName(), "");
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
        events  << EnterDying << RoundStart << Damage << EventPhaseChanging;
        waked_skills = "tenyearfenyin";
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EnterDying) {
            if (room->getTag("YuyanFirstDying").toBool()) return false;
            room->setTag("YuyanFirstDying", true);
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (player->getMark("&yuyan+#" + p->objectName() + "_lun") <= 0) continue;
                if (p->isAlive()) {
                    room->sendCompulsoryTriggerLog(p, "yuyan");
                    if (!p->hasSkill("tenyearfenyin", true)) {
                        p->addMark("YuyanFenyin-SelfClear");
                        room->handleAcquireDetachSkills(p, "tenyearfenyin");
                    }
                }
            }
        }else if (event == Damage) {
            if (room->getTag("YuyanFirstDamage").toBool()) return false;
            room->setTag("YuyanFirstDamage", true);
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (player->getMark("&yuyan+#" + p->objectName() + "_lun") <= 0) continue;
                if (p->isAlive()) {
                    room->sendCompulsoryTriggerLog(p, "yuyan");
                    p->drawCards(2, "yuyan");
                }
            }
        } else if(event == RoundStart){
            room->removeTag("YuyanFirstDying");
            room->removeTag("YuyanFirstDamage");
			if(player->isAlive()&&player->hasSkill(this)){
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
	
				player->peiyin(this);
				room->notifySkillInvoked(player, objectName());
	
				room->setPlayerMark(t, "&yuyan+#" + player->objectName() + "_lun", 1, QList<ServerPlayer *>() << player);
			}
        } else {
            if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
            if (player->getMark("YuyanFenyin-SelfClear")<1) return false;
            room->handleAcquireDetachSkills(player, "-tenyearfenyin");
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
                        CardMoveReason reason(CardMoveReason::S_REASON_NATURAL_ENTER, player->objectName(), objectName(), "");
                        room->throwCard(dummy, reason, NULL);
                        delete dummy;
                    } else
                        room->useCard(CardUseStruct(card, player));
                } else {
                    if (!room->askForUseCard(player, "@@fanyin", "@fanyin:" + card->objectName(), -1, Card::MethodUse, !card->isKindOf("Slash"))) {
                        room->addPlayerMark(player, "&fanyin_buff-Clear");
                        DummyCard *dummy = new DummyCard();
                        dummy->addSubcard(id);
                        CardMoveReason reason(CardMoveReason::S_REASON_NATURAL_ENTER, player->objectName(), objectName(), "");
                        room->throwCard(dummy, reason, NULL);
                        delete dummy;
                    }
                }
            }catch (TriggerEvent triggerEvent) {
                if (triggerEvent == TurnBroken || triggerEvent == StageChange) {
                    DummyCard *dummy = new DummyCard();
                    dummy->addSubcard(id);
                    CardMoveReason reason(CardMoveReason::S_REASON_NATURAL_ENTER, player->objectName(), objectName(), "");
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
        if (!damage.card->getSkillNames().contains("cansi") && !damage.card->hasFlag("cansi_used_slash")) return;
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
    room->useCard(CardUseStruct(weapon, effect.to));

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

    bool triggerable(const ServerPlayer *player) const
    {
        return player && player->isAlive()&&player->getPhase() == Player::Start
		&& player->getMark(objectName())<1 && player->hasSkill(this);
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
		if(player->getMark("tenyearlianji_choice_1") >0 && player->getMark("tenyearlianji_choice_2") > 0){}
		else if(!player->canWake(objectName())) return false;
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
            if (c->getSuit() != card->getSuit())
                cards << c;
        }
        if (cards.isEmpty())
            room->showAllCards(effect.from);
        else {
            QStringList data;
            data << effect.to->objectName() << card->getSuitString();
            const Card *give = room->askForCard(effect.from, ".|^" + card->getSuitString() + "|.|hand!",
				"daoshu-give:" + effect.to->objectName(), data, Card::MethodNone);

            if (!give) give = cards.at(qrand() % cards.length());
            CardMoveReason reason(CardMoveReason::S_REASON_GIVE, effect.from->objectName(), effect.to->objectName(), "daoshu", "");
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
            QList<CardsMoveStruct> exchangeMove;
            CardsMoveStruct move1(self, p, current, Player::PlaceHand, Player::PlaceHand,
                CardMoveReason(CardMoveReason::S_REASON_SWAP, p->objectName(), current->objectName(), objectName(), ""));
            CardsMoveStruct move2(other, current, p, Player::PlaceHand, Player::PlaceHand,
                CardMoveReason(CardMoveReason::S_REASON_SWAP, current->objectName(), p->objectName(), objectName(), ""));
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
        waked_skills = "_tenyearpiliche";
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
            room->throwCard(&dummy, objectName(), t, player);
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
            dc->setFlags(objectName());
            dc->addSubcard(card);
            return dc;
        }
        return NULL;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getMark("tenyearhuaceUse-PlayClear")<1;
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
                if (!str.isEmpty()) strlist = str.split("+");
                if (strlist.contains(name)) continue;
                strlist << name;
                p->tag["TenyearHuaceRecord"] = strlist.join("+");
            }
            if (use.card->getSkillNames().contains(objectName())||use.card->hasFlag(objectName()))
                room->addPlayerMark(player, "tenyearhuaceUse-PlayClear");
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
    Card *card = Sanguosha->cloneCard(user_string.split("+").first());
    if (card) card->deleteLater();
    return card && card->targetFilter(targets, to_select, Self);
}

bool TenyearAocaiCard::targetFixed() const
{
    if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE)
        return true;

    Card *card = Sanguosha->cloneCard(user_string.split("+").first());
    if (card) card->deleteLater();
    return card && card->targetFixed();
}

bool TenyearAocaiCard::targetsFeasible(const QList<const Player *> &targets, const Player *Self) const
{
    Card *card = Sanguosha->cloneCard(user_string.split("+").first());
    if (card) card->deleteLater();
	else return true;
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
            if (start_damage >= 0) break;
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
        room->broadcastSkillInvoke("kaiji",1);
		source->drawCards(source->getMaxHp(), "kaiji");
        room->setChangeSkillState(source, "kaiji", 2);
    } else{
        room->broadcastSkillInvoke("kaiji",2);
        room->setChangeSkillState(source, "kaiji", 1);
	}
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
            room->throwCard(id, objectName(), p, player);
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
        CardMoveReason reason(CardMoveReason::S_REASON_NATURAL_ENTER, player->objectName(), "jingzao", "");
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
        CardMoveReason reason(CardMoveReason::S_REASON_NATURAL_ENTER, from->objectName(), "jingzao", "");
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

    bool triggerable(const ServerPlayer *player) const
    {
        return player && player->isAlive()&&player->getPhase() == Player::Start
		&& player->getMark(objectName())<1 && player->hasSkill(this);
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        int mark = player->getMark("&zhanyuan_num") + player->getMark("zhanyuan_num");
        if (mark > 7){
			LogMessage log;
			log.type = "#ZhanyuanWake";
			log.from = player;
			log.arg = objectName();
			log.arg2 = QString::number(mark);
			room->sendLog(log);
		}else if(!player->canWake(objectName()))
			return false;
        room->broadcastSkillInvoke(objectName());
        room->notifySkillInvoked(player, objectName());
        room->doSuperLightbox(player, objectName());
        room->addPlayerMark(player, objectName());
        room->setPlayerMark(player, "&zhanyuan_num",0);
        if (room->changeMaxHpForAwakenSkill(player, 1, objectName())) {
            QList<ServerPlayer *> males;
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (p->isMale())
                    males << p;
            }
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

        QList<ServerPlayer *> targets = room->getAlivePlayers();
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

class Tenyearbiluan : public DistanceSkill
{
public:
    Tenyearbiluan() : DistanceSkill("tenyearbiluan")
    {
        frequency = NotFrequent;
    }

    int getCorrect(const Player *, const Player *to) const
    {
        int n = to->property("tenyearbiluan_distance").toInt();
		if (n>0&&to->hasSkill(this))
            return n;
        return 0;
    }
};

class TenyearbiluanTrigger : public PhaseChangeSkill
{
public:
    TenyearbiluanTrigger() : PhaseChangeSkill("#tenyearbiluan-trigger")
    {
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (!player->hasSkill("tenyearbiluan") || player->getPhase() != Player::Finish || !player->canDiscard(player, "he")) return false;
        bool can_invoke = false;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->distanceTo(player) == 1) {
                can_invoke = true;
                break;
            }
        }
        if (!can_invoke) return false;
        if (!room->askForCard(player, "..", "@tenyearbiluan-discard", QVariant(), "tenyearbiluan")) return false;
        room->broadcastSkillInvoke("tenyearbiluan");
        //int distance = qMin(4, room->alivePlayerCount());
        //room->addDistance(player, distance, false, false);
        int distance = player->property("tenyearbiluan_distance").toInt();
        distance += qMin(4, room->alivePlayerCount());
        room->setPlayerProperty(player, "tenyearbiluan_distance", distance);
        return false;
    }
};

class TenyearLixia : public DistanceSkill
{
public:
    TenyearLixia() : DistanceSkill("tenyearlixia")
    {
    }

    int getCorrect(const Player *, const Player *to) const
    {
        int n = to->property("tenyearlixia_distance").toInt();
		if (n>0&&to->hasSkill(this))
            return -n;
        return 0;
    }
};

class TenyearLixiaTrigger : public PhaseChangeSkill
{
public:
    TenyearLixiaTrigger() : PhaseChangeSkill("#tenyearlixia-trigger")
    {
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive() && target->getPhase() == Player::Finish;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->isAlive() && p->hasSkill("tenyearlixia")) {
                if (player->inMyAttackRange(p)) continue;
                room->sendCompulsoryTriggerLog(p, "tenyearlixia", true, true);
                QString choice = room->askForChoice(p, "tenyearlixia", "self+other", QVariant::fromValue(player));
                if (choice == "self")
                    p->drawCards(1, "tenyearlixia");
                else
                    player->drawCards(2, "tenyearlixia");
                int distance = p->property("tenyearlixia_distance").toInt();
                distance++;
                room->setPlayerProperty(p, "tenyearlixia_distance", distance);
            }
        }
        return false;
    }
};

class TenyearCanshi : public TriggerSkill
{
public:
    TenyearCanshi() : TriggerSkill("tenyearcanshi")
    {
        events << DrawNCards << CardUsed;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == DrawNCards) {
			DrawStruct draw = data.value<DrawStruct>();
            if (draw.reason=="draw_phase") {
                int n = 0;
                foreach (ServerPlayer *p, room->getAllPlayers()) {
                    if (p->isWounded())
                        ++n;
                }
                if (n>0&&player->askForSkillInvoke(this)) {
                    room->broadcastSkillInvoke(objectName());
                    player->setFlags(objectName());
					draw.num += n;
                    data = QVariant::fromValue(draw);
                }
            }
        } else {
            if (player->hasFlag(objectName())) {
                const Card *card = data.value<CardUseStruct>().card;
                if (card && (card->isKindOf("Slash") || card->isNDTrick()) && player->canDiscard(player, "he")) {
                    room->sendCompulsoryTriggerLog(player, objectName());
                    room->askForDiscard(player, objectName(), 1, 1, false, true, "@tenyearcanshi-discard");
                }
            }
        }
        return false;
    }
};

class TenyearChouhai : public TriggerSkill
{
public:
    TenyearChouhai() : TriggerSkill("tenyearchouhai")
    {
        events << DamageInflicted;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (!damage.card || !damage.card->isKindOf("Slash")) return false;
        if (player->isKongcheng()) {
            room->sendCompulsoryTriggerLog(player, objectName(), true, true);

            ++damage.damage;
            data = QVariant::fromValue(damage);
        }
        return false;
    }
};

class Shiyuan : public TriggerSkill
{
public:
    Shiyuan() : TriggerSkill("shiyuan")
    {
        events << TargetConfirmed;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        ServerPlayer *p = room->getCurrent();
		if (p==NULL) return false;
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.card->isKindOf("SkillCard")) return false;
        if (!use.from || use.from->isDead() || use.from == player || !use.to.contains(player)) return false;
        int n = 1;
        if (p->getKingdom() == "qun" && player->hasLordSkill("yuwei"))
            n++;

        int from_hp = use.from->getHp();
        int player_hp = player->getHp();
        int draw_num = 3;

        if (from_hp > player_hp) {
            if (player->getMark("shiyuan_dayu-Clear") >= n) return false;
            room->addPlayerMark(player, "shiyuan_dayu-Clear");
        } else if (from_hp == player_hp) {
            if (player->getMark("shiyuan_dengyu-Clear") >= n) return false;
            room->addPlayerMark(player, "shiyuan_dengyu-Clear");
            draw_num = 2;
        } else {
            if (player->getMark("shiyuan_xiaoyu-Clear") >= n) return false;
            room->addPlayerMark(player, "shiyuan_xiaoyu-Clear");
            draw_num = 1;
        }

        room->sendCompulsoryTriggerLog(player, objectName(), true, true);
        player->drawCards(draw_num, objectName());
        return false;
    }
};

class SpDushi : public TriggerSkill
{
public:
    SpDushi() : TriggerSkill("spdushi")
    {
        events << Death << EnterDying << QuitDying;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EnterDying) {
			DyingStruct dying = data.value<DyingStruct>();
			if(dying.who==player&&player->hasSkill(this)){
				room->sendCompulsoryTriggerLog(player, this);
				foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
					room->addPlayerMark(p, "Global_PreventPeach");
					p->addMark("spdushi");
				}
			}
        } else if (event == QuitDying) {
            DyingStruct dying = data.value<DyingStruct>();
			foreach (ServerPlayer *p, room->getOtherPlayers(dying.who)) {
                if(p->getMark("spdushi")>0){
					p->removeMark("spdushi");
					room->removePlayerMark(p, "Global_PreventPeach");
				}
			}
        }else{
			DeathStruct death = data.value<DeathStruct>();
			if (death.who != player || !player->hasSkill(this)) return false;
			foreach (ServerPlayer *p, room->getOtherPlayers(death.who)) {
                if(p->getMark("spdushi")>0){
					p->removeMark("spdushi");
					room->removePlayerMark(p, "Global_PreventPeach");
				}
			}
			room->sendCompulsoryTriggerLog(player, this);
			ServerPlayer *target = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@spdushi-invoke", false, true);
			room->handleAcquireDetachSkills(target, "spdushi");
		}
        return false;
    }
};

class SpDushiPro : public ProhibitSkill
{
public:
    SpDushiPro() : ProhibitSkill("#spdushi-pro")
    {
    }

    bool isProhibited(const Player *from, const Player *to, const Card *card, const QList<const Player *> &) const
    {
        return from != to && card->isKindOf("Peach") && to->hasFlag("Global_Dying") && to->hasSkill("spdushi");
    }
};

QianlongCard::QianlongCard()
{
    mute = true;
    handling_method = Card::MethodNone;
    will_throw = false;
    target_fixed = true;
}

void QianlongCard::onUse(Room *, CardUseStruct &) const
{
}

class QianlongVS : public ViewAsSkill
{
public:
    QianlongVS() : ViewAsSkill("qianlong")
    {
        expand_pile = "#qianlong";
        response_pattern = "@@qianlong";
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        int losehp = Self->getLostHp();
        return selected.length() < losehp && Self->getPile("#qianlong").contains(to_select->getEffectiveId());
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (cards.isEmpty()) return NULL;

        QianlongCard *c = new QianlongCard;
        c->addSubcards(cards);
        return c;
    }
};

class Qianlong : public MasochismSkill
{
public:
    Qianlong() : MasochismSkill("qianlong")
    {
        view_as_skill = new QianlongVS;
    }

    void onDamaged(ServerPlayer *player, const DamageStruct &) const
    {
        if (!player->askForSkillInvoke(this)) return;
        player->peiyin(this);

        Room *room = player->getRoom();
        //QList<int> shows = room->showDrawPile(player, 3, objectName(), false);
        //这个函数会把牌return回牌堆，和下面的guanxing连用，会让牌在牌堆顶和牌堆底各有一张，从而卡住牌
        QList<int> shows = room->getNCards(3, false);

        LogMessage log;
        log.type = "$TurnOver";
        log.from = player;
        log.card_str = ListI2S(shows).join("+");
        room->sendLog(log);

        room->fillAG(shows);

        int losehp = player->getLostHp();
        if (losehp>0) {
			room->notifyMoveToPile(player, shows, objectName(), Player::DrawPile, true);
			const Card *c = room->askForUseCard(player, "@@qianlong", "@qianlong:" + QString::number(losehp));
			room->notifyMoveToPile(player, shows, objectName(), Player::DrawPile, false);
	
			if (c) {
				room->obtainCard(player, c, true);
				foreach (int id, c->getSubcards())
					shows.removeOne(id);
			}
        }
        room->clearAG();
		if(!shows.isEmpty()){
			if(player->isAlive())
				room->askForGuanxing(player, shows, Room::GuanxingDownOnly);
			else
				room->returnToTopDrawPile(shows);
		}
    }
};

class Fensi : public PhaseChangeSkill
{
public:
    Fensi() : PhaseChangeSkill("fensi")
    {
        frequency = Compulsory;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Start) return false;

        QList<ServerPlayer *> targets;
        int hp = player->getHp();
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            if (p->getHp() >= hp)
                targets << p;
        }
        if (targets.isEmpty()) return false;

        ServerPlayer *t = room->askForPlayerChosen(player, targets, objectName(), "@fensi-damage", false, true);
        player->peiyin(this);
        room->damage(DamageStruct(objectName(), player, t));

        if (t->isAlive() && player->isAlive() && t != player) {
            Slash *slash = new Slash(Card::NoSuit, 0);
            slash->deleteLater();
            room->setCardFlag(slash, "YUANBEN");
            slash->setSkillName("_fensi");
            if (t->canSlash(player, slash, false))
                room->useCard(CardUseStruct(slash, t, player), true);
        }
        return false;
    }
};

class JuetaoVS : public ZeroCardViewAsSkill
{
public:
    JuetaoVS() : ZeroCardViewAsSkill("juetao")
    {
        response_pattern = "@@juetao!";
    }

    const Card *viewAs() const
    {
        return Sanguosha->getCard(Self->getMark("juetao_card_id"));
    }
};

class Juetao : public PhaseChangeSkill
{
public:
    Juetao() : PhaseChangeSkill("juetao")
    {
        frequency = Limited;
        limit_mark = "@juetaoMark";
        view_as_skill = new JuetaoVS;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Play || player->getMark("@juetaoMark") <= 0
		|| player->getHp() != 1 || room->getDrawPile().isEmpty()) return false;

        ServerPlayer *t = room->askForPlayerChosen(player, room->getAlivePlayers(), objectName(), "@juetao-use", true, true);
        if (!t) return false;
        player->peiyin(this);

        room->doSuperLightbox(player, objectName());
        room->removePlayerMark(player, "@juetaoMark");

        room->setPlayerMark(player, "juetao_buff-PalyClear", 1);
        room->setPlayerMark(t, "juetao_buff-PalyClear", 1);

		try {
            while (player->isAlive()) {
                QList<int> drawpile = room->getDrawPile();
                if (drawpile.isEmpty()) break;

                int id = drawpile.last();
                QList<int> list;
                list << id;
                room->fillAG(list, player);

                const Card *card = Sanguosha->getCard(id);
                room->setCardFlag(card, "juetao_card");

				room->getThread()->delay();
                if (!player->canUse(card)) {
                    room->clearAG(player);
                    break;
                }

                if (card->targetFixed()) {
                    room->clearAG(player);
                    room->useCard(CardUseStruct(card, player));
                } else {
                    room->setPlayerMark(player, "juetao_card_id", id);
                    if (room->askForUseCard(player, "@@juetao!", "@juetao:" + card->objectName(), -1, Card::MethodUse, false))
						room->clearAG(player);
                    else{
						room->clearAG(player);
                        QList<ServerPlayer *> players = player->getRandomTargets(card);
						room->setCardFlag(card, "-juetao_card");
                        if (players.isEmpty()) break;
                        room->useCard(CardUseStruct(card, player, players));
					}
                }
                room->setCardFlag(card, "-juetao_card");
            }
        }
        catch (TriggerEvent triggerEvent) {
            if (triggerEvent == TurnBroken || triggerEvent == StageChange) {
                room->setPlayerMark(player, "juetao_buff-PalyClear", 0);
                room->setPlayerMark(t, "juetao_buff-PalyClear", 0);
            }
            throw triggerEvent;
        }
        room->setPlayerMark(player, "juetao_buff-PalyClear", 0);
        room->setPlayerMark(t, "juetao_buff-PalyClear", 0);
        return false;
    }
};

class JuetaoPro : public ProhibitSkill
{
public:
    JuetaoPro() : ProhibitSkill("#juetao")
    {
    }

    bool isProhibited(const Player *, const Player *to, const Card *card, const QList<const Player *> &) const
    {
        return card->hasFlag("juetao_card") && to->getMark("juetao_buff-PalyClear")<1;
    }
};

class Zhushi : public TriggerSkill
{
public:
    Zhushi() : TriggerSkill("zhushi$")
    {
        events << HpRecover;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive() && target->getKingdom() == "wei";
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (!room->hasCurrent() || player != room->getCurrent()) return false;
        QList<ServerPlayer *> caomaos;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (!p->hasLordSkill(this)||p->getMark("zhushi_used_" + player->objectName() + "-Clear") > 0) continue;
            caomaos << p;
        }

        QList<ServerPlayer *> drawers = room->askForPlayersChosen(player, caomaos, objectName(), 0, 999, "@zhushi-draw", false, false);
        if (drawers.isEmpty()) return false;

        foreach (ServerPlayer *p, drawers) {
            QString name = objectName();
            if (p->isWeidi())
                name = "weidi";
            LogMessage log;
            log.type = "#InvokeOthersSkill";
            log.from = player;
            log.arg = name;
            log.to << p;
            room->sendLog(log);
            room->notifySkillInvoked(p, name);
            p->peiyin(name);
            room->doAnimate(1, player->objectName(), p->objectName());
            room->addPlayerMark(p, "zhushi_used_" + player->objectName() + "-Clear");
        }
        room->drawCards(drawers, 1, objectName());
        return false;
    }
};

class TenyearSuifu : public PhaseChangeSkill
{
public:
    TenyearSuifu() : PhaseChangeSkill("tenyearsuifu")
    {
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Finish) return false;

        ServerPlayer *current = room->getCurrent();
        if (!current) return false;

        int one_damage = 0;
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            if (p->getPlayerSeat() == 1) {
				one_damage = p->getMark("tenyearsuifu_damage-Clear");
                break;
            }
        }

        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (current->isKongcheng()) break;
            if (p->isDead() || !p->hasSkill(this)) continue;
            if (one_damage+p->getMark("tenyearsuifu_damage-Clear") >= 2) {
                if (!p->askForSkillInvoke(this, current)) continue;
                p->peiyin(this);

                DummyCard *handcards = current->wholeHandCards();
                CardMoveReason reason(CardMoveReason::S_REASON_PUT, current->objectName(), objectName(), "");
                room->moveCardTo(handcards, NULL, Player::DrawPile, reason);
                handcards->deleteLater();

                if (p->isDead()) continue;

                AmazingGrace *am = new AmazingGrace(Card::NoSuit, 0);
                am->setSkillName("_tenyearsuifu");
                am->deleteLater();
                if (am->isAvailable(p))
					room->useCard(CardUseStruct(am, p));
            }
        }
        return false;
    }
};

class TenyearSuifuRecord : public TriggerSkill
{
public:
    TenyearSuifuRecord() : TriggerSkill("#tenyearsuifu")
    {
        events << DamageDone;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!room->hasCurrent()) return false;
        int d = data.value<DamageStruct>().damage;
        room->addPlayerMark(player, "tenyearsuifu_damage-Clear", d);
        return false;
    }
};

class TenyearPijing : public PhaseChangeSkill
{
public:
    TenyearPijing() : PhaseChangeSkill("tenyearpijing")
    {
        waked_skills = "tenyearzimu";
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Finish) return false;
		QList<ServerPlayer *> targets = room->askForPlayersChosen(player, room->getAlivePlayers(), objectName(), 0, 999, "@tenyearpijing-target", true);
        if (targets.isEmpty()) return false;
		player->peiyin(this);
        QStringList names = player->tag["TenyearPijingTargets"].toStringList();
        foreach (ServerPlayer *p, room->getAllPlayers()){
            if(names.contains(p->objectName()))
				room->handleAcquireDetachSkills(p, "-tenyearzimu");
		}
        if (!targets.contains(player)) {
            targets << player;
            room->sortByActionOrder(targets);
        }
        names.clear();
        foreach (ServerPlayer *p, targets) {
            if (p->isDead() || p->hasSkill("tenyearzimu", true)) continue;
            room->handleAcquireDetachSkills(p, "tenyearzimu");
            names << p->objectName();
        }
        player->tag["TenyearPijingTargets"] = names;
        return false;
    }
};

class TenyearZimu : public MasochismSkill
{
public:
    TenyearZimu() : MasochismSkill("tenyearzimu")
    {
        frequency = Compulsory;
    }

    void onDamaged(ServerPlayer *player, const DamageStruct &) const
    {
        Room *room = player->getRoom();
        room->sendCompulsoryTriggerLog(player, this);
        QList<ServerPlayer *> players = room->findPlayersBySkillName(objectName());
        players.removeOne(player);
        room->sortByActionOrder(players);
        room->drawCards(players, 1, objectName());
        room->handleAcquireDetachSkills(player, "-tenyearzimu");
    }
};

TenyearNewShichouCard::TenyearNewShichouCard()
{
}

bool TenyearNewShichouCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.length() < Self->getLostHp() && to_select->hasFlag("tenyearnewshichou_canchoose");
}

void TenyearNewShichouCard::use(Room *room, ServerPlayer *, QList<ServerPlayer *> &targets) const
{
    foreach (ServerPlayer *p, targets)
        room->setPlayerFlag(p, "tenyearnewshichou_extra_target");
}

class TenyearNewShichouVS : public ZeroCardViewAsSkill
{
public:
    TenyearNewShichouVS() : ZeroCardViewAsSkill("tenyearnewshichou")
    {
        response_pattern = "@@tenyearnewshichou";
    }

    const Card *viewAs() const
    {
        return new TenyearNewShichouCard;
    }
};

class TenyearNewShichou : public TriggerSkill
{
public:
    TenyearNewShichou() : TriggerSkill("tenyearnewshichou")
    {
        events << CardUsed << CardFinished;
        view_as_skill = new TenyearNewShichouVS;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == CardUsed) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card->isKindOf("Slash") || player->getLostHp() <= 0) return false;
            bool can_invoke = false;
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (use.to.contains(p) || !use.card->targetFilter(QList<const Player *>(), p, player)) continue;
                room->setPlayerFlag(p, "tenyearnewshichou_canchoose");
                can_invoke = true;
            }
            if (!can_invoke) return false;

            player->tag["tenyearnewshichou_data"] = data;
            if (room->askForUseCard(player, "@@tenyearnewshichou", "@tenyearnewshichou:" + use.card->objectName())) {
				foreach (ServerPlayer *p, room->getAlivePlayers()) {
					if (p->hasFlag("tenyearnewshichou_extra_target")) {
						room->setPlayerFlag(p, "-tenyearnewshichou_extra_target");
						use.to.append(p);
					}
				}
				room->setCardFlag(use.card, "tenyearnewshichou_effect");
				room->sortByActionOrder(use.to);
				data = QVariant::fromValue(use);
            }
			foreach (ServerPlayer *p, room->getAlivePlayers()) 
				room->setPlayerFlag(p, "-tenyearnewshichou_canchoose");
        } else {
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card->hasFlag("tenyearnewshichou_effect")
				|| use.card->hasFlag("DamageDone")) return false;
            if (!room->CardInPlace(use.card, Player::DiscardPile)) return false;
            room->obtainCard(player, use.card);
        }
        return false;
    }
};

class Pianchong : public DrawCardsSkill
{
public:
    Pianchong() : DrawCardsSkill("pianchong")
    {
        frequency = Frequent;
    }

    int getDrawNum(ServerPlayer *player, int n) const
    {
        Room *room = player->getRoom();
        if (room->askForSkillInvoke(player, objectName())) {
            room->broadcastSkillInvoke("pianchong");
            QList<int> red, black;
            foreach (int id, room->getDrawPile()) {
                if (Sanguosha->getCard(id)->isBlack())
                    black << id;
                else if (Sanguosha->getCard(id)->isRed())
                    red << id;
            }
            DummyCard *dummy = new DummyCard;
            if (!red.isEmpty())
                dummy->addSubcard(red.at(qrand() % red.length()));
            if (!black.isEmpty())
                dummy->addSubcard(black.at(qrand() % black.length()));
            if (dummy->subcardsLength() > 0)
                room->obtainCard(player, dummy);
            delete dummy;
            QString choice = room->askForChoice(player, objectName(), "red+black");
            if (choice == "red")
                room->addPlayerMark(player, "&pianchong+red");
            else
                room->addPlayerMark(player, "&pianchong+black");
            return -n;
        }
		return n;
    }
};

class PianchongEffect : public TriggerSkill
{
public:
    PianchongEffect() : TriggerSkill("#pianchong-effect")
    {
        events << CardsMoveOneTime << EventPhaseStart;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() == Player::RoundStart) {
                room->setPlayerMark(player, "&pianchong+red", 0);
                room->setPlayerMark(player, "&pianchong+black", 0);
            }
        } else {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (player != move.from) return false;
            if (!move.from_places.contains(Player::PlaceHand) && !move.from_places.contains(Player::PlaceEquip)) return false;
            QList<int> red, black;
            foreach (int id, room->getDrawPile()) {
                if (Sanguosha->getCard(id)->isBlack())
                    black << id;
                else if (Sanguosha->getCard(id)->isRed())
                    red << id;
            }
            DummyCard *dummy = new DummyCard;
            for (int i = 0; i < move.card_ids.length(); i++) {
                if (move.from_places.at(i) == Player::PlaceHand || move.from_places.at(i) == Player::PlaceEquip) {
                    const Card *card = Sanguosha->getCard(move.card_ids.at(i));
                    if (card->isRed()) {
                        int mark = move.from->getMark("&pianchong+red");
                        for (int j = 0; j < mark; j++) {
                            if (black.isEmpty()) break;
                            int id = black.at(qrand() % black.length());
                            black.removeOne(id);
                            dummy->addSubcard(id);
                        }
                    } else if (card->isBlack()) {
                        int mark = move.from->getMark("&pianchong+black");
                        for (int j = 0; j < mark; j++) {
                            if (red.isEmpty()) break;
                            int id = red.at(qrand() % red.length());
                            red.removeOne(id);
                            dummy->addSubcard(id);
                        }
                    }
                }
            }
            if (dummy->subcardsLength() > 0)
                room->obtainCard(player, dummy);
            delete dummy;
        }
        return false;
    }
};

ZunweiCard::ZunweiCard()
{
}

bool ZunweiCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    QList<const Player *> all;
    foreach (const Player *p, Self->getAliveSiblings()) {
        if (!Self->property("zunwei_draw").toBool() && p->getHandcardNum() > Self->getHandcardNum())
            all << p;
        else if (!Self->property("zunwei_equip").toBool() && p->getEquips().length() > Self->getEquips().length() && Self->hasEquipArea())
            all << p;
        else if (!Self->property("zunwei_recover").toBool() && p->getHp() > Self->getHp() && Self->getLostHp() > 0)
            all << p;
    }
    return targets.isEmpty() && all.contains(to_select);
}

void ZunweiCard::onEffect(CardEffectStruct &effect) const
{
    QStringList choices;
    if (!effect.from->property("zunwei_draw").toBool() && effect.to->getHandcardNum() > effect.from->getHandcardNum())
        choices << "draw";
    if (!effect.from->property("zunwei_equip").toBool() && effect.to->getEquips().length() > effect.from->getEquips().length() && effect.from->hasEquipArea())
        choices << "equip";
    if (!effect.from->property("zunwei_recover").toBool() && effect.to->getHp() > effect.from->getHp() && effect.from->getLostHp() > 0)
        choices << "recover";
    if (choices.isEmpty()) return;

    Room *room = effect.from->getRoom();
    QString choice = room->askForChoice(effect.from, "zunwei", choices.join("+"), QVariant::fromValue(effect.to));
    if (choice == "draw") {
        room->setPlayerProperty(effect.from, "zunwei_draw", true);
        int num = effect.to->getHandcardNum() - effect.from->getHandcardNum();
        num = qMin(num, 5);
        effect.from->drawCards(num, "zunwei");
    } else if (choice == "recover") {
        room->setPlayerProperty(effect.from, "zunwei_recover", true);
        int recover = effect.to->getHp() - effect.from->getHp();
        recover = qMin(recover, effect.from->getMaxHp() - effect.from->getHp());
        room->recover(effect.from, RecoverStruct(effect.from, NULL, recover, "zunwei"));
    } else {
       room->setPlayerProperty(effect.from, "zunwei_equip", true);
        QList<const Card *> equips;
        foreach (int id, room->getDrawPile()) {
            const Card *card = Sanguosha->getCard(id);
            if (card->isKindOf("EquipCard") && effect.from->canUse(card))
                equips << card;
        }
        if (equips.isEmpty()) return;
        while (effect.to->getEquips().length() > effect.from->getEquips().length()) {
            if (effect.from->isDead()||equips.isEmpty()) break;
            const Card *equip = equips.at(qrand() % equips.length());
            equips.removeOne(equip);
            if (effect.from->canUse(equip))
                room->useCard(CardUseStruct(equip, effect.from));
        }
    }
}

class Zunwei : public ZeroCardViewAsSkill
{
public:
    Zunwei() : ZeroCardViewAsSkill("zunwei")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        if (player->hasUsed("ZunweiCard")) return false;
        return !player->property("zunwei_draw").toBool() || (!player->property("zunwei_recover").toBool() && player->getLostHp() > 0)
			|| (!player->property("zunwei_equip").toBool() && player->hasEquipArea());
    }

    const Card *viewAs() const
    {
        return new ZunweiCard;
    }
};

BazhanCard::BazhanCard(QString bazhan) : bazhan(bazhan)
{
    will_throw = false;
    handling_method = Card::MethodNone;
}

bool BazhanCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    int n = Self->getChangeSkillState(bazhan);
    if (n == 1)
        return targets.isEmpty() && to_select != Self;
    else if (n == 2)
        return targets.isEmpty() && to_select != Self && !to_select->isKongcheng();
    return false;
}

void BazhanCard::BazhanEffect(ServerPlayer *from, ServerPlayer *to) const
{
    if (from->isDead() || to->isDead()) return;
    QStringList choices;
    if (to->getLostHp() > 0)
        choices << "bazhan_recover=" + to->objectName();
    choices << "bazhan_reset=" + to->objectName() << "cancel";
    Room *room = from->getRoom();
    QString choice = room->askForChoice(from, bazhan, choices.join("+"), QVariant::fromValue(to));
    if (choice == "cancel") return;
    if (choice.contains("recover"))
        room->recover(to, RecoverStruct(bazhan, from));
    else {
        if (to->isChained())
            room->setPlayerChained(to);

        if (!to->faceUp())
            to->turnOver();
    }
}

void BazhanCard::onEffect(CardEffectStruct &effect) const
{
    ServerPlayer *from= effect.from;
    ServerPlayer *to = effect.to;
    Room *room = from->getRoom();
    int n = from->getChangeSkillState(bazhan);
    bool caneffect = false;

    if (n == 1) {
        room->setChangeSkillState(from, bazhan, 2);
        room->giveCard(from, to, subcards, bazhan);
        foreach (int id, subcards) {
            const Card *card = Sanguosha->getCard(id);
            if (card->isKindOf("Analeptic") || card->getSuit() == Card::Heart) {
                caneffect = true;
                break;
            }
        }
        if (caneffect)
            BazhanEffect(from, to);
    } else if (n == 2) {
        room->setChangeSkillState(from, bazhan, 1);
        if (to->isKongcheng()) return;

        int num = 1;
        if (bazhan == "secondbazhan") {
            QStringList choices;
            choices << "1";
            if (to->getHandcardNum() >= 2)
                choices << "2";
            num = room->askForChoice(from, bazhan, choices.join("+"), QVariant::fromValue(to)).toInt();
        };
        QList<int> cards;
        if (bazhan == "bazhan")
            cards << room->askForCardChosen(from, to, "h", bazhan);
        else if (bazhan == "secondbazhan") {

            for (int i = 0; i < num; i++) {
                if(to->getHandcardNum()<=i) break;
				int id = room->askForCardChosen(from, to, "h", bazhan, false, Card::MethodNone, cards);
				if(id<0) break;
                cards << id;
            }
        }

        if (cards.isEmpty()) return;

        DummyCard dummy(cards);
        room->obtainCard(from, &dummy);

        foreach (int id, cards) {
            const Card *card = Sanguosha->getCard(id);
            if (card->isKindOf("Analeptic") || card->getSuit() == Card::Heart) {
                caneffect = true;
                break;
            }
        }
        if (caneffect)
            BazhanEffect(from, from);
    }
}

SecondBazhanCard::SecondBazhanCard() : BazhanCard("secondbazhan")
{
    will_throw = false;
    handling_method = Card::MethodNone;
}

class Bazhan : public ViewAsSkill
{
public:
    Bazhan(const QString &bazhan) : ViewAsSkill(bazhan), bazhan(bazhan)
    {
        change_skill = true;
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        int n = Self->getChangeSkillState(bazhan);
        int num = 1;
        if (bazhan == "secondbazhan") num = 2;
        if (n == 1)
            return selected.length() < num && !to_select->isEquipped();
        return false;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        if (bazhan == "bazhan")
            return !player->hasUsed("BazhanCard");
        else if (bazhan == "secondbazhan")
            return !player->hasUsed("SecondBazhanCard");
        return false;
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        int n = Self->getChangeSkillState(bazhan);
        if (n != 1 && n != 2) return NULL;
        if (n == 2 && cards.length() != 0) return NULL;
        if (n == 1) {
            if (bazhan == "bazhan") {
                if (cards.length() != 1)
                    return NULL;
            } else if (bazhan == "secondbazhan") {
                if (cards.isEmpty() || cards.length() > 2)
                    return NULL;
            }
        }

        if (bazhan == "bazhan") {
            BazhanCard *card = new BazhanCard;
            if (n == 1)
                card->addSubcards(cards);
            return card;
        } else if (bazhan == "secondbazhan") {
            SecondBazhanCard *card = new SecondBazhanCard;
            if (n == 1)
                card->addSubcards(cards);
            return card;
        }
        return NULL;
    }
private:
    QString bazhan;
};

class Jiaoying : public TriggerSkill
{
public:
    Jiaoying(const QString &jiaoying) : TriggerSkill(jiaoying), jiaoying(jiaoying)
    {
        events << EventPhaseChanging << CardUsed << CardResponded;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseChanging) {
            if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
            QString property = jiaoying + "_targets";
            foreach (ServerPlayer *fanyufeng, room->getAllPlayers()) {
                QStringList names = fanyufeng->property(property.toStdString().c_str()).toStringList();
                room->setPlayerProperty(fanyufeng, property.toStdString().c_str(), QStringList());
                if (fanyufeng->isDead() || !fanyufeng->hasSkill(this)) continue;

                QList<ServerPlayer *> targets;
                foreach (QString name, names) {
                    ServerPlayer *target = room->findChild<ServerPlayer *>(name);
                    if (!target || target->isDead() || targets.contains(target)) continue;
                    targets << target;
                }
                if (targets.isEmpty()) continue;
                room->sortByActionOrder(targets);

                foreach (ServerPlayer *p, targets) {
                    if (p->getMark(jiaoying + "_card-Clear") > 0) continue;
                    ServerPlayer *drawer = room->askForPlayerChosen(fanyufeng, room->getAlivePlayers(), objectName(), "@" + jiaoying  + "-invoke", false, true);
                    room->broadcastSkillInvoke(objectName());
                    int num = qMin(5, drawer->getMaxHp()) - drawer->getHandcardNum();
                    if (jiaoying == "secondjiaoying") num = 5 - drawer->getHandcardNum();
                    if (num > 0)
                        drawer->drawCards(num, objectName());
                }
            }
            foreach (ServerPlayer *p, room->getAllPlayers(true)) {
                QString property = jiaoying + "_colors";
                QStringList colors = p->property(property.toStdString().c_str()).toStringList();
                room->setPlayerProperty(p, property.toStdString().c_str(), QStringList());
                if (colors.isEmpty()) continue;
                foreach (QString color, colors)
                    room->removePlayerCardLimitation(p, "use,response", ".|" + color + "|.|.$1");
            }
        } else {
            if (!room->hasCurrent()) return false;
            const Card *card = NULL;
            if (event == CardUsed)
                card = data.value<CardUseStruct>().card;
            else
                card = data.value<CardResponseStruct>().m_card;
            if (!card || card->isKindOf("SkillCard")) return false;
            if (player->getMark(jiaoying + "_effect-Clear") <= 0) return false;
            room->addPlayerMark(player, jiaoying + "_card-Clear");
        }
        return false;
    }
private:
    QString jiaoying;
};

class JiaoyingMove : public TriggerSkill
{
public:
    JiaoyingMove(const QString &jiaoying) : TriggerSkill("#" + jiaoying + "-move"), jiaoying(jiaoying)
    {
        events << CardsMoveOneTime;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (!move.to || !move.from || move.from != player || move.to == player || !move.from_places.contains(Player::PlaceHand) ||
                move.to_place != Player::PlaceHand) return false;

        room->sendCompulsoryTriggerLog(player, jiaoying, true, true);

        QString property_t = jiaoying + "_targets", property_c = jiaoying + "_colors";
        QStringList names = player->property(property_t.toStdString().c_str()).toStringList();
        if (!names.contains(move.to->objectName())) {
            names << move.to->objectName();
            room->setPlayerProperty(player, property_t.toStdString().c_str(), names);
            room->addPlayerMark((ServerPlayer *)move.to, jiaoying + "_effect-Clear");
        }

        for (int i = 0; i < move.card_ids.length(); i++) {
            const Card *card = Sanguosha->getCard(move.card_ids.at(i));
            QString color;
            if (card->isRed())
                color = "red";
            else if (card->isBlack())
                color = "black";
            else
                continue;
            QStringList colors = move.to->property(property_c.toStdString().c_str()).toStringList();
            if (colors.contains(color)) continue;
            colors << color;
            room->setPlayerProperty((ServerPlayer *)move.to, property_c.toStdString().c_str(), colors);
            room->setPlayerCardLimitation((ServerPlayer *)move.to, "use,response", ".|" + color + "|.|.", true);
        }
        return false;
    }
private:
    QString jiaoying;
};

XingzuoCard::XingzuoCard()
{
    target_fixed = true;
    will_throw = false;
    mute = true;
    handling_method = Card::MethodNone;
}

void XingzuoCard::onUse(Room *, CardUseStruct &) const
{
}

class XingzuoVS : public ViewAsSkill
{
public:
    XingzuoVS() : ViewAsSkill("xingzuo")
    {
        expand_pile = "#xingzuo";
        response_pattern = "@@xingzuo";
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        if (selected.length() < 2 * Self->getPile("#xingzuo").length())
            return !to_select->isEquipped();

        return false;
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        int hand = 0;
        int pile = 0;
        foreach (const Card *card, cards) {
            if (Self->getHandcards().contains(card))
                hand++;
            else if (Self->getPile("#xingzuo").contains(card->getEffectiveId()))
                pile++;
        }

        if (hand == pile && hand > 0) {
            XingzuoCard *c = new XingzuoCard;
            c->addSubcards(cards);
            return c;
        }
        return NULL;
    }

    bool isEnabledAtPlay(const Player *) const
    {
        return false;
    }
};

class Xingzuo : public PhaseChangeSkill
{
public:
    Xingzuo() : PhaseChangeSkill("xingzuo")
    {
        view_as_skill = new XingzuoVS;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Play) return false;
        if (!player->askForSkillInvoke(this)) return false;
        room->broadcastSkillInvoke(objectName());

        QList<int> views = room->getNCards(3, false, false);
        room->returnToEndDrawPile(views);

        LogMessage log;
        log.type = "$ViewEndDrawPile";
        log.from = player;
        log.arg = QString::number(3);
        log.card_str = ListI2S(views).join("+");
        room->sendLog(log, player);

        room->notifyMoveToPile(player, views, objectName(), Player::DrawPile, true);
        const Card *card = room->askForUseCard(player, "@@xingzuo", "@xingzuo", -1, Card::MethodNone);
        room->notifyMoveToPile(player, views, objectName(), Player::DrawPile, false);
		if(card){
			QList<int> get, hand;
			room->addPlayerMark(player, "xingzuo-Clear");
			foreach (int id, card->getSubcards()) {
				if (views.contains(id)) get << id;
				else hand << id;
			}
			if (!hand.isEmpty())
				room->moveCardsToEndOfDrawpile(player, hand, objectName(), false, true);
			if (!get.isEmpty() && player->isAlive()) {
				DummyCard gett(get);
				room->obtainCard(player, &gett, false);
			};
		}
        return false;
    }
};

class XingzuoFinish : public PhaseChangeSkill
{
public:
    XingzuoFinish() : PhaseChangeSkill("#xingzuo-finish")
    {
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive() && target->getMark("xingzuo-Clear") > 0 && target->getPhase() == Player::Finish;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        int mark = player->getMark("xingzuo-Clear");
        for (int i = 0; i < mark; i++) {
            if (player->isDead()) return false;

            QList<ServerPlayer *> targets;
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (p->isKongcheng()) continue;
                targets << p;
            }
            ServerPlayer *target = room->askForPlayerChosen(player, targets, "xingzuo", "@xingzuo-invoke", true, true);
            if (!target) return false;
            room->broadcastSkillInvoke("xingzuo");

            QList<int> hands, cards = target->handCards();
            for (int i = 0; i < target->getHandcardNum(); i++) {
                if (cards.isEmpty()) break;
                int id = cards.at(qrand() % cards.length());
                cards.removeOne(id);
                hands << id;
            }

            if (hands.isEmpty()) continue;

            cards = room->getNCards(3, false, false);
            room->returnToEndDrawPile(cards);
            room->moveCardsToEndOfDrawpile(target, hands, "xingzuo");
            if (target->isAlive()) {
                DummyCard gett(cards);
                room->obtainCard(target, &gett, false);
            }
            if (hands.length() > 3 && player->isAlive())
                room->loseHp(HpLostStruct(player, 1, "xingzuo", player));
        }
        return false;
    }
};

MiaoxianCard::MiaoxianCard()
{
    handling_method = Card::MethodUse;
}

bool MiaoxianCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
        Card *card = Sanguosha->cloneCard(user_string.split("+").first());
        if (card) card->deleteLater();
        return card && card->targetFilter(targets, to_select, Self);
    }

    const Card *_card = Self->tag.value("miaoxian").value<const Card *>();
    if (_card == NULL) return false;

    Card *card = Sanguosha->cloneCard(_card);
    card->setCanRecast(false);
    card->deleteLater();
    return card->targetFilter(targets, to_select, Self);
}

bool MiaoxianCard::targetFixed() const
{
    if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
        Card *card = Sanguosha->cloneCard(user_string.split("+").first());
        if (card) card->deleteLater();
        return card && card->targetFixed();
    }

    const Card *_card = Self->tag.value("miaoxian").value<const Card *>();
    if (_card == NULL) return false;

    Card *card = Sanguosha->cloneCard(_card);
    card->setCanRecast(false);
    card->deleteLater();
    return card->targetFixed();
}

bool MiaoxianCard::targetsFeasible(const QList<const Player *> &targets, const Player *Self) const
{
    if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
        Card *card = Sanguosha->cloneCard(user_string.split("+").first());
        if (card) card->deleteLater();
        return card && card->targetsFeasible(targets, Self);
    }

    const Card *_card = Self->tag.value("miaoxian").value<const Card *>();
    if (_card == NULL) return false;

    Card *card = Sanguosha->cloneCard(_card);
    card->setCanRecast(false);
    card->deleteLater();
    return card->targetsFeasible(targets, Self);
}

const Card *MiaoxianCard::validate(CardUseStruct &card_use) const
{
    card_use.from->getRoom()->addPlayerMark(card_use.from, "miaoxian-Clear");
    Card *use_card = Sanguosha->cloneCard(user_string);
    use_card->setSkillName("miaoxian");
    use_card->addSubcards(subcards);
    return use_card;
}

const Card *MiaoxianCard::validateInResponse(ServerPlayer *source) const
{
    source->getRoom()->addPlayerMark(source, "miaoxian-Clear");
    Card *use_card = Sanguosha->cloneCard(user_string);
    use_card->setSkillName("miaoxian");
    use_card->addSubcards(subcards);
	use_card->deleteLater();
    return use_card;
}

class MiaoxianVS : public OneCardViewAsSkill
{
public:
    MiaoxianVS() : OneCardViewAsSkill("miaoxian")
    {
        filter_pattern = ".|black|.|hand";
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        if (player->getMark("miaoxian-Clear") > 0) return false;
        int black = 0;
        foreach (const Player *p, player->getAliveSiblings(true)) {
            if (p->hasFlag("CurrentPlayer")) {
                black = 1;
                break;
            }
        }
        if (black!=1) return false;
        foreach (const Card *card, player->getHandcards()) {
            if (card->isBlack()) black++;
        }
        return black == 2;
    }

    bool isEnabledAtResponse(const Player *player, const QString &pattern) const
    {
        if (player->getMark("miaoxian-Clear") > 0) return false;
        int black = 0;
        QList<const Player *> players = player->getAliveSiblings();
        players.append(player);
        foreach (const Player *p, players) {
            if (p->hasFlag("CurrentPlayer")) {
                black = 1;
                break;
            }
        }
        if (black!=1) return false;
        foreach (QString srt, pattern.split("+")) {
			Card *c = Sanguosha->cloneCard(srt);
            if (!c) continue;
			c->deleteLater();
			if(c->isNDTrick()){
				black = 2;
				break;
			}
        }
        if (black!=2) return false;
        foreach (const Card *card, player->getHandcards()) {
            if (card->isBlack()) black++;
        }
        return black == 3;
    }

    const Card *viewAs(const Card *originalCard) const
    {
        if (Sanguosha->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
            MiaoxianCard *card = new MiaoxianCard;
            card->setUserString(Sanguosha->getCurrentCardUsePattern());
            card->addSubcard(originalCard);
            return card;
        }

        const Card *c = Self->tag.value("miaoxian").value<const Card *>();
        if (c && c->isAvailable(Self)) {
            MiaoxianCard *card = new MiaoxianCard;
            card->setUserString(c->objectName());
            card->addSubcard(originalCard);
            return card;
        }
        return NULL;
    }
};

class Miaoxian : public TriggerSkill
{
public:
    Miaoxian() : TriggerSkill("miaoxian")
    {
        events << CardUsed << CardResponded;
        view_as_skill = new MiaoxianVS;
    }

    QDialog *getDialog() const
    {
        return GuhuoDialog::getInstance("miaoxian", false);
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        const Card *card = NULL;
        if (event == CardUsed)
            card = data.value<CardUseStruct>().card;
        else {
            CardResponseStruct res = data.value<CardResponseStruct>();
            if (!res.m_isUse) return false;
            card = res.m_card;
        }
        if (!card || card->isKindOf("SkillCard") || !card->isRed()) return false;

        bool red = false;
        foreach (const Card *c, player->getHandcards()) {
            if (!c->isRed()) continue;
            red = true;
            break;
        }
        if (red) return false;
        room->sendCompulsoryTriggerLog(player, objectName(), true, true);
        player->drawCards(1, objectName());
        return false;
    }
};

class Youyan : public TriggerSkill
{
public:
    Youyan() : TriggerSkill("youyan")
    {
        events << CardsMoveOneTime;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->getPhase() != Player::Play && player->getPhase() != Player::Discard) return false;
        QString phase = QString::number(int(player->getPhase()));
        if (player->getMark("youyan-" + phase + "Clear") > 0) return false;

        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if ((move.reason.m_reason & CardMoveReason::S_MASK_BASIC_REASON) == CardMoveReason::S_REASON_DISCARD) {
            if (move.from != player || !(move.from_places.contains(Player::PlaceHand) || move.from_places.contains(Player::PlaceEquip)))
                return false;
            if (move.to_place != Player::DiscardPile) return false;

            QList<Card::Suit> suits;
            for (int i = 0; i < move.card_ids.length(); i++) {
                if (move.from_places.at(i) == Player::PlaceHand || move.from_places.at(i) == Player::PlaceEquip) {
                    const Card *card = Sanguosha->getCard(move.card_ids.at(i));
                    if (!suits.contains(card->getSuit()))
                        suits << card->getSuit();
                }
            }
            if (suits.length() >= 4) return false;

            if (!player->askForSkillInvoke(this, data)) return false;
            room->broadcastSkillInvoke(this);
            room->addPlayerMark(player, "youyan-" + phase + "Clear");

            QList<const Card *> cards;
            foreach (int id, room->getDrawPile()) {
                const Card *card = Sanguosha->getCard(id);
                if (suits.contains(card->getSuit())) continue;
                cards << card;
            }
            if (cards.isEmpty()) return false;

            DummyCard *dummy = new DummyCard;
            dummy->deleteLater();

            while (!cards.empty()) {
                const Card *card = cards.first();
                Card::Suit suit = card->getSuit();
                QList<const Card *> new_cards;
                foreach (const Card *c, cards) {
                    if (c->getSuit() != suit) continue;
                    new_cards << c;
                    cards.removeOne(c);
                }
                const Card *cd = new_cards.at(qrand() % new_cards.length());
                dummy->addSubcard(cd);
            }

            if (dummy->subcardsLength() == 0) return false;
            room->obtainCard(player, dummy, true);
        }
        return false;
    }
};

class Zhuihuan : public PhaseChangeSkill
{
public:
    Zhuihuan() : PhaseChangeSkill("zhuihuan")
    {
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Finish) return false;
        ServerPlayer *target = room->askForPlayerChosen(player, room->getAlivePlayers(), objectName(), "", true, true);
        if (!target) return false;
        room->broadcastSkillInvoke(this);
        room->addPlayerMark(target, "&zhuihuan");
        return false;
    }
};

class ZhuihuanEffect : public TriggerSkill
{
public:
    ZhuihuanEffect() : TriggerSkill("#zhuihuan")
    {
        events << DamageDone << EventPhaseStart << Death;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == DamageDone) {
            DamageStruct damage = data.value<DamageStruct>();
            if (damage.to->isDead() || damage.to->getMark("&zhuihuan") <= 0 || !damage.from) return false;
            QStringList names = damage.to->tag["zhuihuan_damage_from"].toStringList();
            if (names.contains(damage.from->objectName())) return false;
            names << damage.from->objectName();
            damage.to->tag["zhuihuan_damage_from"] = names;
        } else if (event == EventPhaseStart) {
            if (player->isDead() || player->getPhase() != Player::Start) return false;
            room->setPlayerMark(player, "&zhuihuan", 0);
            QStringList names = player->tag["zhuihuan_damage_from"].toStringList();
            player->tag.remove("zhuihuan_damage_from");

            bool effect = false;

            foreach (QString name, names) {
                ServerPlayer *p = room->findChild<ServerPlayer *>(name);
                if (!p || p->isDead()) continue;

                if (!effect) {
                    effect = true;
                    LogMessage log;
                    log.type = "#ZhenguEffect";
                    log.arg = "zhuihuan";
                    log.from = player;
                    room->sendLog(log);
                    room->broadcastSkillInvoke("zhuihuan");
                }

                if (p->getHp() > player->getHp())
                    room->damage(DamageStruct("zhuihuan", player, p, 2));
                else {
                    DummyCard *dummy = new DummyCard();
                    dummy->deleteLater();

                    QList<int> discards;
                    foreach (int id, p->handCards()) {
                        if (p->canDiscard(p, id))
                            discards << id;
                    }
                    for (int i = 0; i < 2; i++) {
                        if (discards.isEmpty()) break;
                        int id = discards.at(qrand() % discards.length());
                        discards.removeOne(id);
                        dummy->addSubcard(id);
                    }
                    if (dummy->subcardsLength() == 0) {
                        LogMessage log;
                        log.type = "#ZhuihuanCantDiscard";
                        log.from = p;
                        room->sendLog(log);
                    } else
                        room->throwCard(dummy, "zhuihuan", p);
                }
            }
        } else if (event == Death) {
            DeathStruct death = data.value<DeathStruct>();
            if (death.who != player) return false;
            death.who->tag.remove("zhuihuan_damage_from");
        }
        return false;
    }
};

YuqiCard::YuqiCard()
{
    target_fixed = true;
    will_throw = false;
    handling_method = Card::MethodNone;
}

void YuqiCard::onUse(Room *, CardUseStruct &) const
{
}

class YuqiVS : public ViewAsSkill
{
public:
    YuqiVS() : ViewAsSkill("yuqi")
    {
        expand_pile = "#yuqi";
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        if (!Self->getPile("#yuqi").contains(to_select->getEffectiveId())) return false;
        int num = Self->getMark("yuqi_help");
        return selected.length() < num;
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (cards.isEmpty()) return NULL;

        int num = Self->getMark("yuqi_help");
        if (cards.length() > num) return NULL;

        YuqiCard *c = new YuqiCard;
        c->addSubcards(cards);
        return c;
    }

    bool isEnabledAtPlay(const Player *) const
    {
        return false;
    }

    bool isEnabledAtResponse(const Player *, const QString &pattern) const
    {
        return pattern.startsWith("@@yuqi");
    }
};

class Yuqi : public MasochismSkill
{
public:
    Yuqi() : MasochismSkill("yuqi")
    {
        view_as_skill = new YuqiVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    void onDamaged(ServerPlayer *player, const DamageStruct &) const
    {
        Room *room = player->getRoom();
        if (!room->hasCurrent()) return;
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (player->isDead()) return;
            if (p->isDead() || !p->hasSkill(this) || p->getMark("yuqi-Clear") >= 2) continue;

            int juli = p->getMark("SkillDescriptionArg1_yuqi");
            juli = qMax(0, juli);
            if (p->distanceTo(player) > juli) continue;

            if (!p->askForSkillInvoke(this, player)) continue;
            room->broadcastSkillInvoke(this);

            room->addPlayerMark(p, "yuqi-Clear");

            int guankan = p->getMark("SkillDescriptionArg2_yuqi");
            guankan = guankan == 0 ? 3 : guankan;
            guankan = qMin(guankan, 5);
            guankan = qMax(3, guankan);

            int jiaogei = p->getMark("SkillDescriptionArg3_yuqi");
            jiaogei = jiaogei == 0 ? 1 : jiaogei;
            jiaogei = qMin(jiaogei, 5);
            jiaogei = qMax(1, jiaogei);

            //QList<int> views = room->showDrawPile(p, guankan, objectName(), false);
            QList<int> views = room->getNCards(guankan, false);
            LogMessage log;
            log.type = "$TurnOver";
            log.from = player;
            log.card_str = ListI2S(views).join("+");
            room->sendLog(log, p);
            room->returnToTopDrawPile(views);

            room->notifyMoveToPile(p, views, objectName(), Player::DrawPile, true);
            room->setPlayerMark(p, "yuqi_help", jiaogei);
            const Card *card = room->askForUseCard(p, "@@yuqi1", "@yuqi1:" + player->objectName() + "::" + QString::number(jiaogei), 1, Card::MethodNone);
            room->setPlayerMark(p, "yuqi_help", 0);
            room->notifyMoveToPile(p, views, objectName(), Player::DrawPile, false);

            QList<int> gives;
            if (card)
                gives = card->getSubcards();

            if (!gives.isEmpty()) {
                foreach (int id, gives)
                    views.removeOne(id);
                room->giveCard(p, player, gives, objectName());
            }

            if (p->isDead() || views.isEmpty()) continue;

            int huode = p->getMark("SkillDescriptionArg4_yuqi");
            huode = huode == 0 ? 1 : huode;
            huode = qMin(huode, 5);
            huode = qMax(1, huode);

            room->notifyMoveToPile(p, views, objectName(), Player::DrawPile, true);
            room->setPlayerMark(p, "yuqi_help", huode);
            const Card *card2 = room->askForUseCard(p, "@@yuqi2", "@yuqi2:" + QString::number(huode), 2, Card::MethodNone);
            room->setPlayerMark(p, "yuqi_help", 0);
            room->notifyMoveToPile(p, views, objectName(), Player::DrawPile, false);

            if (!card2) continue;
            room->obtainCard(p, card2, false);
        }
    }
};

class Shanshen : public TriggerSkill
{
public:
    Shanshen() : TriggerSkill("shanshen")
    {
        events << Death;
        frequency = Frequent;
    }

    static QStringList YuqiAddNumChoices(ServerPlayer *p, int num)
    {
        QStringList choices;

        int juli = qMin(p->getMark("SkillDescriptionArg1_yuqi"), 5);
        juli = qMax(0, juli);

        int guankan = p->getMark("SkillDescriptionArg2_yuqi");
        guankan = guankan == 0 ? 3 : guankan;
        guankan = qMin(guankan, 5);
        guankan = qMax(3, guankan);

        int jiaogei = p->getMark("SkillDescriptionArg3_yuqi");
        jiaogei = jiaogei == 0 ? 1 : jiaogei;
        jiaogei = qMin(jiaogei, 5);
        jiaogei = qMax(1, jiaogei);

        int huode = p->getMark("SkillDescriptionArg4_yuqi");
        huode = huode == 0 ? 1 : huode;
        huode = qMin(huode, 5);
        huode = qMax(1, huode);

        if (juli < 5) {
            juli += num;
            juli = qMin(5, juli);
            choices << "juli=" + QString::number(juli);
        }
        if (guankan < 5) {
            guankan += num;
            guankan = qMin(5, guankan);
            choices << "guankan=" + QString::number(guankan);
        }
        if (jiaogei < 5) {
            jiaogei += num;
            jiaogei = qMin(5, jiaogei);
            choices << "jiaogei=" + QString::number(jiaogei);
        }
        if (huode < 5) {
            huode += num;
            huode = qMin(5, huode);
            choices << "huode=" + QString::number(huode);
        }

        return choices;
    }

    static void YuqiAddNum(ServerPlayer *p, int num, const QString &skill)
    {
        Room *room = p->getRoom();

        QStringList choices = YuqiAddNumChoices(p, num);
        if (choices.isEmpty()) return;

        QString choice = room->askForChoice(p, skill, choices.join("+"));

        int number = 1, least = 0;
        if (choice.startsWith("guankan")) {
            least = 3;
            number = 2;
        } else if (choice.startsWith("jiaogei")) {
            least = 1;
            number = 3;
        } else if (choice.startsWith("huode")) {
            least = 1;
            number = 4;
        }
		p->setSkillDescriptionSwap("yuqi","%arg1",QString::number(p->getMark("SkillDescriptionArg1_yuqi")));

        if (p->getMark("SkillDescriptionArg2_yuqi") < 1){
            room->setPlayerMark(p, "SkillDescriptionArg2_yuqi", 3);
			p->setSkillDescriptionSwap("yuqi","%arg2","3");
		}
        if (p->getMark("SkillDescriptionArg3_yuqi") < 1){
            room->setPlayerMark(p, "SkillDescriptionArg3_yuqi", 1);
			p->setSkillDescriptionSwap("yuqi","%arg3","1");
		}
        if (p->getMark("SkillDescriptionArg4_yuqi") < 1){
            room->setPlayerMark(p, "SkillDescriptionArg4_yuqi", 1);
			p->setSkillDescriptionSwap("yuqi","%arg4","1");
		}

        QString mark_name = "SkillDescriptionArg" + QString::number(number) + "_yuqi";
        int mark = p->getMark(mark_name);
        mark = qMax(mark, least);
        mark += num;
        mark = qMin(5, mark);
        room->setPlayerMark(p, mark_name, mark);
		p->setSkillDescriptionSwap("yuqi","%arg"+QString::number(number),QString::number(mark));

        room->changeTranslation(p, "yuqi", 2);
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DeathStruct death = data.value<DeathStruct>();
        if (!death.who || death.who == player || YuqiAddNumChoices(player, 2).isEmpty() || !player->askForSkillInvoke(this)) return false;
        room->broadcastSkillInvoke(this);

        YuqiAddNum(player, 2, objectName());

        if (player->isAlive() && !player->tag["kuimang_damage_" + death.who->objectName()].toBool())
            room->recover(player, RecoverStruct("shanshen", player));
        return false;
    }
};

class Xianjing : public PhaseChangeSkill
{
public:
    Xianjing() : PhaseChangeSkill("xianjing")
    {
        frequency = Frequent;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Start || Shanshen::YuqiAddNumChoices(player, 1).isEmpty() || !player->askForSkillInvoke(this)) return false;
        room->broadcastSkillInvoke(this);
        Shanshen::YuqiAddNum(player, 1, objectName());
        if (player->getLostHp() > 0) return false;
        Shanshen::YuqiAddNum(player, 1, objectName());
        return false;
    }
};

JiqiaosyCard::JiqiaosyCard()
{
    will_throw = false;
    target_fixed = true;
    m_skillName = "jiqiaosy";
    mute = true;
}

void JiqiaosyCard::onUse(Room *, CardUseStruct &) const
{
}

class JiqiaosyVS : public OneCardViewAsSkill
{
public:
    JiqiaosyVS() : OneCardViewAsSkill("jiqiaosy")
    {
        expand_pile = "jiqiaosy";
        filter_pattern = ".|.|.|jiqiaosy";
        response_pattern = "@@jiqiaosy!";
    }

    const Card *viewAs(const Card *originalCard) const
    {
        JiqiaosyCard *card = new JiqiaosyCard();
        card->addSubcard(originalCard);
        return card;
    }
};

class Jiqiaosy : public TriggerSkill
{
public:
    Jiqiaosy() : TriggerSkill("jiqiaosy")
    {
        events << EventPhaseStart << CardFinished;
        view_as_skill = new JiqiaosyVS;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() != Player::Play) return false;
            int maxhp = player->getMaxHp();
            if (maxhp <= 0 || !player->askForSkillInvoke(this, "jiqiaosy:" + QString::number(maxhp))) return false;
            room->broadcastSkillInvoke(this);
            player->addToPile(objectName(), room->getNCards(maxhp));
        } else {
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->isKindOf("SkillCard")) return false;
            QList<int> jiqiaosy = player->getPile(objectName());
            if (jiqiaosy.isEmpty()) return false;

            room->sendCompulsoryTriggerLog(player, this);

            int id = -1;
            if (jiqiaosy.length() == 1)
                id = jiqiaosy.first();
            else {
                const Card *card = room->askForUseCard(player, "@@jiqiaosy!", "@jiqiaosy", -1, Card::MethodNone);
                if (card) id = card->getSubcards().first();
                else id = jiqiaosy.at(qrand() % jiqiaosy.length());
            }
            if (id < 0) return false;

            LogMessage log;
            log.type = "$KuangbiGet";
            log.from = player;
            log.arg = "jiqiaosy";
            log.card_str = QString::number(id);
            room->sendLog(log);
            room->obtainCard(player, id);

            if (player->isDead()) return false;

            int red = 0, black = 0;
            foreach (int id, player->getPile(objectName())) {
                const Card *card = Sanguosha->getCard(id);
                if (card->isRed())
                    red++;
                else if (card->isBlack())
                    black++;
            }

            if (red == black)
                room->recover(player, RecoverStruct(objectName(), player));
            else
                room->loseHp(HpLostStruct(player, 1, objectName(), player));
        }
        return false;
    }
};

class JiqiaosyEnter : public TriggerSkill
{
public:
    JiqiaosyEnter() : TriggerSkill("#jiqiaosy")
    {
        events << EventPhaseEnd;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && !target->getPile("jiqiaosy").isEmpty() && target->getPhase() == Player::Play;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        room->sendCompulsoryTriggerLog(player, "jiqiaosy", true, true);
        player->clearOnePrivatePile("jiqiaosy");
        return false;
    }
};

class Xiongyisy : public TriggerSkill
{
public:
    Xiongyisy() : TriggerSkill("xiongyisy")
    {
        events << AskForPeaches;
        frequency = Limited;
        limit_mark = "@xiongyisyMark";
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DyingStruct dy = data.value<DyingStruct>();
        if (dy.who != player) return false;
        if (player->getMark("@xiongyisyMark") <= 0) return false;
        if (!player->askForSkillInvoke(this, data)) return false;

        player->peiyin(this);
        room->doSuperLightbox(player, "xiongyisy");
        room->removePlayerMark(player, "@xiongyisyMark");

        bool xushi = false;
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            if (Sanguosha->translate(p->getGeneralName()).contains("徐氏") ||
                    (p->getGeneral2() && Sanguosha->translate(p->getGeneral2Name()).contains("徐氏"))) {
                xushi = true;
                break;
            }
        }

        int n = -1;
        if (!xushi) {
            n = qMin(3, player->getMaxHp()) - player->getHp();
            if (n > 0)
                room->recover(player, RecoverStruct(player, NULL, n, objectName()));
            room->setPlayerProperty(player, "ChangeHeroMaxHp", player->getMaxHp() + 1);
            room->changeHero(player, "xushi", false, false);
            if (player->getPile("jiqiaosy").isEmpty()) return false;
            player->clearOnePrivatePile("jiqiaosy");
        } else {
            n = qMin(1, player->getMaxHp()) - player->getHp();
            if (n > 0)
                room->recover(player, RecoverStruct(player, NULL, n, objectName()));
            room->acquireSkill(player, "hunzi");
        }
        return false;
    }
};

class Tiqi : public TriggerSkill
{
public:
    Tiqi() : TriggerSkill("tiqi")
    {
        events  << EventPhaseChanging;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (data.value<PhaseChangeStruct>().to != Player::Play || player->isSkipped(Player::Play)) return false;
        int mark = player->getMark("tiqi_record-Clear");
        mark = qAbs(2 - mark);
        if (mark == 0) return false;

        QString _mark = QString::number(mark);
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->isDead() || !p->hasSkill(this)) continue;
            if (!p->askForSkillInvoke(this, "tiqi:" + _mark)) continue;
            p->drawCards(mark, objectName());
            if (player->isAlive() && p->isAlive()) {
                QStringList choices;
                choices << "zeng=" + player->objectName() + "=" + _mark << "jian=" + player->objectName() + "=" + _mark << "cancel";
                QString choice = room->askForChoice(p, objectName(), choices.join("+"), QVariant::fromValue(player));
                if (choice == "cancel") continue;

                LogMessage log;
                log.type = "#TiqiMaxCards" + choice.split("=").first();
                log.from = p;
                log.to << player;
                log.arg = _mark;
                room->sendLog(log);

                int num = mark;
                if (choice.startsWith("jian"))
                    num = -num;
                room->addMaxCards(player, num);
            }
        }
        return false;
    }
};

class TiqiRecord : public TriggerSkill
{
public:
    TiqiRecord() : TriggerSkill("#tiqi")
    {
        events  << EventPhaseStart << CardsMoveOneTime;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() != Player::Draw) return false;
            room->setPlayerMark(player, "tiqi_record-Clear", 0);
        } else {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.to != player || player->getPhase() != Player::Draw) return false;
            if (move.reason.m_reason != CardMoveReason::S_REASON_DRAW) return false;
            int num = 0;
            for (int i = 0; i < move.card_ids.length(); i++) {
                if (move.from_places.at(i) == Player::DrawPile)
                    num++;
            }
            room->addPlayerMark(player, "tiqi_record-Clear", num);
        }
        return false;
    }
};

BaoshuCard::BaoshuCard()
{
}

bool BaoshuCard::targetFilter(const QList<const Player *> &targets, const Player *, const Player *Self) const
{
    return targets.length() < Self->getMaxHp();
}

void BaoshuCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const
{
    int y = targets.length();
    room->setCardFlag(this, "baoshu_num_y_" + QString::number(y));
    foreach (ServerPlayer *p, targets) {
        if (p->isAlive())
            room->cardEffect(this, source, p);
    }
}

void BaoshuCard::onEffect(CardEffectStruct &effect) const
{
    int y = 0;
    foreach (QString flag, getFlags()) {
        if (!flag.startsWith("baoshu_num_y_")) continue;
        QStringList flags = flag.split("_");
        if (flags.length() != 4) continue;
        y = flags.last().toInt();
        break;
    }
    y = qMax(y, 1);
    int num = effect.from->getMaxHp() - y + 1;
    num = qMax(1, num);
    effect.to->getRoom()->addPlayerMark(effect.to, "&fybsshu", num);
}

class BaoshuVS : public ZeroCardViewAsSkill
{
public:
    BaoshuVS() : ZeroCardViewAsSkill("baoshu")
    {
        response_pattern = "@@baoshu";
    }

    const Card *viewAs() const
    {
        return new BaoshuCard;
    }
};

class Baoshu : public PhaseChangeSkill
{
public:
    Baoshu() : PhaseChangeSkill("baoshu")
    {
        view_as_skill = new BaoshuVS;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Start) return false;
        if (player->getMaxHp() <= 0) return false;
        room->askForUseCard(player, "@@baoshu", "@baoshu", -1, Card::MethodNone);
        return false;
    }
};

class BaoshuDraw : public TriggerSkill
{
public:
    BaoshuDraw() : TriggerSkill("#baoshu")
    {
        events  << DrawNCards << AfterDrawNCards;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->getMark("&fybsshu") > 0;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DrawStruct draw = data.value<DrawStruct>();
		if(draw.reason!="draw_phase") return false;
		if (event == DrawNCards) {
            LogMessage log;
            log.type = "#ZhenguEffect";
            log.from = player;
            log.arg = "baoshu";
            room->sendLog(log);
			draw.num += player->getMark("&fybsshu");
            data = QVariant::fromValue(draw);
        } else
            player->loseAllMarks("&fybsshu");
        return false;
    }
};

XiaowuCard::XiaowuCard()
{
    target_fixed = true;
    //mute = true;
}

void XiaowuCard::onUse(Room *room, CardUseStruct &use) const
{
    ServerPlayer *source = use.from;

    QStringList choices;
    ServerPlayer *next = source->getNextAlive(), *last = source->getNextAlive(room->alivePlayerCount() - 1), *start, *end;
    choices << "shangjia";
    if (next != last)
        choices << "xiajia";
    QString choice = room->askForChoice(source, "xiaowu", choices.join("+"));
    start = choice == "shangjia" ? last : next;
    end = room->askForPlayerChosen(source, room->getOtherPlayers(start), "xiaowu", "@xiaowu-end", false, false);

    QList<ServerPlayer *> players;
    players << start;
    while (start != end) {
        ServerPlayer *next = start->getNextAlive();
        players << next;
        start = next;
    }
    if (players.isEmpty()) return;
    //room->sortByActionOrder(players);

    RoomThread *thread = room->getThread();

    use.to = players;
    QVariant data = QVariant::fromValue(use);

    thread->trigger(PreCardUsed, room, source, data);
    use = data.value<CardUseStruct>();

    //source->peiyin("xiaowu");

    LogMessage log;
    log.from = source;
    log.to << use.to;
    log.type = "#UseCard";
    log.card_str = toString();
    room->sendLog(log);

    thread->trigger(CardUsed, room, use.from, data);
    use = data.value<CardUseStruct>();
    thread->trigger(CardFinished, room, use.from, data);
}

void XiaowuCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const
{
    int you = 0, self = 0;
    QStringList choices;
    choices << "draw=" + source->objectName() << "selfdraw";
    QList<ServerPlayer *> players;

    foreach (ServerPlayer *p, targets) {
        if (p->isDead()) continue;
        if (source->isDead()) {
            choices.clear();
            choices << "selfdraw";
        }
        QStringList tips;
        tips << "tip=" + source->objectName() + "=" + QString::number(you) + "=" + QString::number(self);

        QString choice = room->askForChoice(p, "xiaowu", choices.join("+"), QVariant::fromValue(source), tips.join("+"));
        if (choice == "selfdraw") {
            p->drawCards(1, "xiaowu");
            self++;
            players << p;
        } else {
            source->drawCards(1, "xiaowu");
            you++;
        }
    }
    if (source->isDead() || you == self) return;

    if (you > self)
        source->gainMark("&lyexwsha");
    else {
        foreach (ServerPlayer *p, players)
            room->damage(DamageStruct("xiaowu", source, p));
    }
}

class Xiaowu : public ZeroCardViewAsSkill
{
public:
    Xiaowu() : ZeroCardViewAsSkill("xiaowu")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("XiaowuCard");
    }

    const Card *viewAs() const
    {
        return new XiaowuCard;
    }
};

class Huaping : public TriggerSkill
{
public:
    Huaping() : TriggerSkill("huaping")
    {
        events << Death;
        frequency = Limited;
        limit_mark = "@huapingMark";
        waked_skills = "shawu";
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->hasSkill(this) && target->getMark("@huapingMark") > 0;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DeathStruct death = data.value<DeathStruct>();
        if (!death.who) return false;

        if (death.who != player) {
            if (!player->askForSkillInvoke(this, death.who)) return false;
            player->peiyin(this);
            room->doSuperLightbox(player, "huaping");
            room->removePlayerMark(player, "@huapingMark");

            QStringList skills;
            foreach (const Skill *sk, death.who->getVisibleSkillList()) {
                if (!player->hasSkill(sk, true) && !sk->inherits("SPConvertSkill") && !sk->isAttachedLordSkill() &&
                        !skills.contains(sk->objectName()))
                    skills << sk->objectName();
            }
            room->handleAcquireDetachSkills(player, skills);
            room->detachSkillFromPlayer(player, "xiaowu");
            int mark = player->getMark("&lyexwsha");
            if (mark > 0) {
                player->loseAllMarks("&lyexwsha");
                player->drawCards(mark, objectName());
            }
        } else {
            if (player->tag["HuapingInvoke"].toBool()) return false;
            ServerPlayer *t = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@huaping-target", true, true);
            if (!t) return false;
            player->peiyin(this);
            room->doSuperLightbox(player, "huaping");
            room->removePlayerMark(player, "@huapingMark");
            room->acquireSkill(t, "shawu");
            int mark = player->getMark("&lyexwsha");
            if (mark > 0)
                t->gainMark("&lyexwsha", mark);
        }
        return false;
    }
};

class HuapingInvoke : public TriggerSkill
{
public:
    HuapingInvoke() : TriggerSkill("#huaping")
    {
        events << ChoiceMade;
        frequency = Limited;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent, Room *, ServerPlayer *player, QVariant &data) const
    {
        if (data.toString().isEmpty()) return false;
        QStringList invoke = data.toString().split(":");
        if (invoke[1] == "skillInvoke") {
            if (invoke[2] == "huaping" && invoke.last() == "yes")
                player->tag["HuapingInvoke"] = true;
        } else if (invoke[1] == "playerChosen") {
            if (invoke[2] == "huaping")
                player->tag["HuapingInvoke"] = true;
        }
        return false;
    }
};

ShawuCard::ShawuCard()
{
    target_fixed = true;
}

void ShawuCard::use(Room *, ServerPlayer *, QList<ServerPlayer *> &) const
{
}

class ShawuVS : public ViewAsSkill
{
public:
    ShawuVS() : ViewAsSkill("shawu")
    {
        response_pattern = "@@shawu";
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        if (to_select->isEquipped()) return false;
        return selected.length() < 2 && !Self->isJilei(to_select);
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (Self->getMark("&lyexwsha") <= 0 && cards.isEmpty()) return NULL;
        if (cards.isEmpty())
            return new ShawuCard;

        if (cards.length() != 2) return NULL;
        ShawuCard *card = new ShawuCard;
        card->addSubcards(cards);
        return card;
    }
};

class Shawu : public TriggerSkill
{
public:
    Shawu() : TriggerSkill("shawu")
    {
        events << TargetSpecified;
        view_as_skill = new ShawuVS;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("Slash")) return false;

        foreach (ServerPlayer *p, use.to) {
            if (player->isDead()) return false;
            if (player->getHandcardNum() < 2 && player->getMark("&lyexwsha") <= 0) return false;
            if (p->isDead()) continue;

            player->tag["ShawuTarget"] = QVariant::fromValue(p);
            const Card *c = room->askForUseCard(player, "@@shawu", "@shawu:" + p->objectName());
            player->tag.remove("ShawuTarget");

            if (!c) continue;

            if (c->subcardsLength() == 0)
                player->loseMark("&lyexwsha");
            room->damage(DamageStruct(objectName(), player->isAlive() ? player : NULL, p));
            if (c->subcardsLength() == 0)
                player->drawCards(2, objectName());
        }
        return false;
    }
};

class Caiyi : public PhaseChangeSkill
{
public:
    Caiyi() : PhaseChangeSkill("caiyi")
    {
        change_skill = true;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Finish) return false;
        int n = player->getChangeSkillState(objectName());

        if (n == 1) {
            QString remove = player->property("SkillDescriptionRecord_caiyi").toString();
            QStringList removes;
            if (!remove.isEmpty()) removes = remove.split("+");
            if (removes.length() > 3) return false;

            ServerPlayer *t = room->askForPlayerChosen(player, room->getAlivePlayers(), objectName(), "@caiyi-target", true, true);
            if (!t) return false;
            player->peiyin(this);

            int n = 4 - removes.length();
            QString num = QString::number(n);

            QStringList all_choices, choices, removes_copy = removes;
            all_choices << "recover" << "draw" << "fuyuan" << "random1";
            foreach (QString cho, all_choices) {
                if (removes.contains("caiyi_" + cho)) continue;
                if (cho == "recover" && !t->isWounded()) continue;
                if (cho == "random1" && removes.isEmpty()) continue;
                choices << cho + "=" + num;
            }
            if (choices.isEmpty()) {
                room->setChangeSkillState(player, objectName(), 2);
                return false;
            }

            QString choice = room->askForChoice(t, objectName(), choices.join("+"));
            QString choice_copy = choice.split("=").first();

            if (choice.startsWith("random1")) {
                if (!t->isWounded())
                    removes_copy.removeOne("caiyi_recover");
                if (removes_copy.isEmpty())
                    choice = "";
                else
                    choice = removes_copy.at(qrand() % removes_copy.length());
            }

            if (choice.startsWith("recover"))
                room->recover(t, RecoverStruct(player, NULL, qMin(n, t->getMaxHp() - t->getHp()), "caiyi"));
            else if (choice.startsWith("draw"))
                t->drawCards(n, objectName());
            else if (choice.startsWith("fuyuan")) {
                room->setPlayerChained(t, false);
                if (!t->faceUp())
                    t->turnOver();
            }

            removes << "caiyi_" + choice_copy;
            room->setPlayerProperty(player, "SkillDescriptionRecord_caiyi", removes.join("+"));
			all_choices.clear();
            foreach (QString cho, removes) {
				all_choices << cho << "|";
			}
			player->setSkillDescriptionSwap(objectName(),"%arg11",all_choices.join("+"));
            room->setChangeSkillState(player, objectName(), 2);
        } else {
            QString remove = player->property("SkillDescriptionChoiceRecord1_caiyi").toString();
            QStringList removes;
            if (!remove.isEmpty())
                removes = remove.split("+");
            if (removes.length() > 3) return false;

            ServerPlayer *t = room->askForPlayerChosen(player, room->getAlivePlayers(), objectName(), "@caiyi-target", true, true);
            if (!t) return false;
            player->peiyin(this);

            int n = 4 - removes.length();
            QString num = QString::number(n);

            QStringList all_choices, choices, removes_copy = removes;
            all_choices << "damage" << "discard" << "turn" << "random2";
            foreach (QString cho, all_choices) {
                if (removes.contains(cho)) continue;
                if (cho == "discard" && !t->canDiscard(t, "he")) continue;
                if (cho == "random2" && removes.isEmpty()) continue;
                choices << cho + "=" + num;
            }
            if (choices.isEmpty()) {
                room->setChangeSkillState(player, objectName(), 1);
                return false;
            }

            QString choice = room->askForChoice(t, objectName(), choices.join("+"));
            QString choice_copy = choice.split("=").first();

            if (choice.startsWith("random2")) {
                if (!t->canDiscard(t, "he"))
                    removes_copy.removeOne("discard");
                if (removes_copy.isEmpty())
                    choice = "";
                else
                    choice = removes_copy.at(qrand() % removes_copy.length());
            }

            if (choice.startsWith("damage"))
                room->damage(DamageStruct(objectName(), NULL, t, n));
            else if (choice.startsWith("discard"))
                room->askForDiscard(t, objectName(), n, n, false, true);
            else if (choice.startsWith("turn")) {
                t->turnOver();
                room->setPlayerChained(t, true);
            }

            removes << choice_copy;
            room->setPlayerProperty(player, "SkillDescriptionChoiceRecord1_caiyi", removes.join("+"));
			all_choices.clear();
            foreach (QString cho, removes) {
				all_choices << cho << "|";
			}
			player->setSkillDescriptionSwap(objectName(),"%arg21",all_choices.join("+"));
            room->setChangeSkillState(player, objectName(), 1);
        }
        return false;
    }
};

class Guili : public PhaseChangeSkill
{
public:
    Guili() : PhaseChangeSkill("guili")
    {
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
		if(player->getPhase() == Player::RoundStart){
			player->addMark("guiliRound-Keep");
			if(player->getMark("guiliRound-Keep")==1&&player->hasSkill(this)){
				ServerPlayer *t = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@guili-target", false, true);
				player->peiyin(this);
				room->addPlayerMark(t, "&guili_target+#" + player->objectName());
			}
		}else if(player->getPhase()==Player::NotActive&&player->getMark("guili_first_turn_lun")<1){
			room->addPlayerMark(player, "guili_first_turn_lun");
			if (player->getMark("damage_point_round") > 0) return false;
			foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
				for (int i = 0; i < player->getMark("&guili_target+#" + p->objectName()); i++){
					if (p->isDead()||!p->hasSkill(this,true)) continue;
					room->sendCompulsoryTriggerLog(p, objectName());
					p->gainAnExtraTurn();
				}
			}
		}
        return false;
    }
};

TenyearGusheCard::TenyearGusheCard() : GusheCard("tenyeargushe")
{
}

class TenyearGusheVS : public ZeroCardViewAsSkill
{
public:
    TenyearGusheVS() : ZeroCardViewAsSkill("tenyeargushe")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getMark("tenyeargushe_pindian_win-Clear") < 7 - player->getMark("&raoshe") && player->canPindian();
    }

    const Card *viewAs() const
    {
        return new TenyearGusheCard;
    }
};

class TenyearGushe : public TriggerSkill
{
public:
    TenyearGushe() : TriggerSkill("tenyeargushe")
    {
        events << MarkChanged << Pindian;
        view_as_skill = new TenyearGusheVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == MarkChanged) {
            MarkStruct mark = data.value<MarkStruct>();
            if (mark.name == "&raoshe" && player->getMark("&raoshe") >= 7 && player->hasSkill(this))
                room->killPlayer(player);
        } else {
            PindianStruct *pindian = data.value<PindianStruct *>();
            if ((pindian->from == player && pindian->from_number > pindian->to_number)
				|| (pindian->to == player && pindian->to_number > pindian->from_number))
                room->addPlayerMark(player, "tenyeargushe_pindian_win-Clear");
        }
        return false;
    }
};

class TenyearJici : public TriggerSkill
{
public:
    TenyearJici() : TriggerSkill("tenyearjici")
    {
        events << PindianVerifying << Death;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == PindianVerifying) {
            PindianStruct *pindian = data.value<PindianStruct *>();
            QList<ServerPlayer *> pindian_players;
            pindian_players << pindian->from << pindian->to;
            room->sortByActionOrder(pindian_players);

            foreach (ServerPlayer *p, pindian_players) {
                if (p && p->isAlive() && p->hasSkill(this)) {
                    int n = p->getMark("&raoshe");
                    int number = (p == pindian->from) ? pindian->from_number : pindian->to_number;
                    if (number <= n) {
                        int num = 0;
                        if (p == pindian->from) {
                            pindian->from_number = qMin(13, pindian->from_number + n);
                            num = pindian->from_number;
                        } else {
                            pindian->to_number = qMin(13, pindian->to_number + n);
                            num = pindian->to_number;
                        }

                        LogMessage log;
                        log.type = "#TenyearJiciUp";
                        log.from = p;
                        log.arg = objectName();
                        log.arg2 = QString::number(num);
                        room->sendLog(log);
                        room->notifySkillInvoked(p, objectName());
                        room->broadcastSkillInvoke(objectName());

                        data = QVariant::fromValue(pindian);

                        QList<int> pindian_ids;
                        if (pindian->from_number >= pindian->to_number) {
                            if (room->CardInTable(pindian->from_card))
                                pindian_ids << pindian->from_card->getEffectiveId();
                            if (!pindian_ids.contains(pindian->to_card->getEffectiveId()) && room->CardInTable(pindian->to_card) &&
                                    pindian->from_number == pindian->to_number)
                                pindian_ids << pindian->to_card->getEffectiveId();
                        } else {
                            if (room->CardInTable(pindian->to_card))
                                pindian_ids << pindian->to_card->getEffectiveId();
                        }
                        if (pindian_ids.isEmpty()) continue;
                        DummyCard dummy(pindian_ids);
                        room->obtainCard(p, &dummy);
                    }
                }
            }
        } else {
            DeathStruct death = data.value<DeathStruct>();
            if (!death.who->hasSkill(this) || player != death.who) return false;
            if (!death.damage || !death.damage->from || death.damage->from->isDead()) return false;
            room->sendCompulsoryTriggerLog(death.who, objectName(), true, true);
            int mark = 7 - death.who->getMark("&raoshe");
            if (mark > 0 && death.damage->from->canDiscard(death.damage->from, "he"))
                room->askForDiscard(death.damage->from, objectName(), mark, mark, false, true);
            if (death.damage->from->isAlive())
                room->loseHp(HpLostStruct(death.damage->from, 1, objectName(), death.who));
        }
        return false;
    }
};

class Lianzhi : public TriggerSkill
{
public:
    Lianzhi() : TriggerSkill("lianzhi")
    {
        events << Dying << GameStart << Death;
        waked_skills = "shouze";
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if(event==Dying){
			if (!room->hasCurrent()) return false;
			DyingStruct dying = data.value<DyingStruct>();
			if (dying.who != player || player->getMark("lianzhi_invoked-Clear") > 0) return false;
	
			foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
				if (p->isDead() || p->getMark("&lianzhi+#" + player->objectName()) <= 0) continue;
	
				room->sendCompulsoryTriggerLog(player, this);
				room->addPlayerMark(player, "lianzhi_invoked-Clear");
	
				room->recover(player, RecoverStruct(objectName(), player));
				QList<ServerPlayer *> drawers;
				drawers << player << p;
				room->sortByActionOrder(drawers);
				room->drawCards(drawers, 1, objectName());
	
				break;
			}
		}else if(event==GameStart){
			ServerPlayer *target = room->askForPlayerChosen(player, room->getOtherPlayers(player), "lianzhi", "@lianzhi-choose", false);
	
			room->notifySkillInvoked(player, "lianzhi");
			player->peiyin(this);
	
			LogMessage log;
			log.from = player;
			log.to << target;
			log.arg = "lianzhi";
			log.type = "#ChoosePlayerWithSkill";
			room->sendLog(log, player);
	
			log.type = "#InvokeSkill";
			room->sendLog(log, room->getOtherPlayers(player, true));
	
			room->doAnimate(1, player->objectName(), target->objectName(), QList<ServerPlayer *>() << player);
	
			room->addPlayerMark(target, "&lianzhi+#" + player->objectName(), 1, QList<ServerPlayer *>() << player);
		}else{
			DeathStruct death = data.value<DeathStruct>();
			if (death.who->getMark("&lianzhi+#" + player->objectName()) <= 0) return false;
	
			ServerPlayer *t = room->askForPlayerChosen(player, room->getOtherPlayers(player), "lianzhi_shouze", "@lianzhi-shouze", true);
			if (!t) return false;
	
			LogMessage log;
			log.from = player;
			log.to << t;
			log.arg = "lianzhi";
			log.type = "#ChoosePlayerWithSkill";
			room->sendLog(log);
			room->notifySkillInvoked(player, "lianzhi");
			player->peiyin("lianzhi");
	
			room->doAnimate(1, player->objectName(), t->objectName());
	
			QList<ServerPlayer *> targets;
			targets << player << t;
			room->sortByActionOrder(targets);
	
			room->handleAcquireDetachSkills(targets.first(), "shouze");
			room->handleAcquireDetachSkills(targets.last(), "shouze");
	
			int mark = qMax(1, player->getMark("&dgrlzjiao"));
			t->gainMark("&dgrlzjiao", mark);
		}
        return false;
    }
};

class Lingfang : public TriggerSkill
{
public:
    Lingfang() : TriggerSkill("lingfang")
    {
        events << CardFinished << CardOnEffect;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *, QVariant &data) const
    {
		if (event==CardOnEffect){
			CardEffectStruct effect = data.value<CardEffectStruct>();
			room->addPlayerMark(effect.to, "lingfangTo"+effect.card->toString());
			return false;
		}
		CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isBlack() || use.card->isKindOf("SkillCard")) return false;
        foreach (ServerPlayer *player, room->getAllPlayers()) {
            if (player->isDead() || !player->hasSkill(this)) continue;

            if (player == use.from) {
                foreach (ServerPlayer *p, use.to) {
                    if (p == use.from || use.nullified_list.contains(p->objectName())
						|| p->getMark("lingfangTo"+use.card->toString())<1) continue;
                    room->sendCompulsoryTriggerLog(player, this);
                    player->gainMark("&dgrlzjiao");
                    break;
                }
                foreach (ServerPlayer *p, use.to)
					room->setPlayerMark(p, "lingfangTo"+use.card->toString(),0);
            } else if (use.to.contains(player)) {
                if (player->getMark("lingfangTo"+use.card->toString())<1) continue;
				room->setPlayerMark(player, "lingfangTo"+use.card->toString(),0);
                if (use.nullified_list.contains(player->objectName())) continue;
                room->sendCompulsoryTriggerLog(player, this);
                player->gainMark("&dgrlzjiao");
            }
        }
        return false;
    }
};

FengyingCard::FengyingCard()
{
    mute = true;
    will_throw = false;
    handling_method = Card::MethodNone;
}

bool FengyingCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
        Card *card = NULL;
        if (!user_string.isEmpty())
            card = Sanguosha->cloneCard(user_string.split("+").first());
        if (card) {
            card->addSubcards(subcards);
            card->setSkillName("fengying");
        }
        return card && card->targetFilter(targets, to_select, Self);
    } else if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE) {
        return false;
    }

    const Card *_card = Self->tag.value("fengying").value<const Card *>();
    if (_card == NULL)
        return false;

    Card *card = Sanguosha->cloneCard(_card);
    card->setCanRecast(false);
    card->deleteLater();
    card->addSubcards(subcards);
    card->setSkillName("fengying");
    return card && card->targetFilter(targets, to_select, Self);
}

bool FengyingCard::targetFixed() const
{
    if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
        Card *card = Sanguosha->cloneCard(user_string.split("+").first());
        if (card) {
            card->addSubcards(subcards);
            card->setSkillName("fengying");
			card->deleteLater();
        }
        return card && card->targetFixed();
    } else if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE) {
        return true;
    }

    const Card *_card = Self->tag.value("fengying").value<const Card *>();
    if (_card == NULL)
        return false;

    Card *card = Sanguosha->cloneCard(_card);
    card->setCanRecast(false);
    card->deleteLater();
    card->addSubcards(subcards);
    card->setSkillName("fengying");
    return card->targetFixed();
}

bool FengyingCard::targetsFeasible(const QList<const Player *> &targets, const Player *Self) const
{
    if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
        Card *card = Sanguosha->cloneCard(user_string.split("+").first());
        if (card) {
            card->addSubcards(subcards);
            card->setSkillName("fengying");
			card->deleteLater();
        }
        return card && card->targetsFeasible(targets, Self);
    } else if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE) {
        return true;
    }

    const Card *_card = Self->tag.value("fengying").value<const Card *>();
    if (_card == NULL)
        return false;

    Card *card = Sanguosha->cloneCard(_card);
    card->setCanRecast(false);
    card->addSubcards(subcards);
    card->setSkillName("fengying");
    card->deleteLater();
    return card->targetsFeasible(targets, Self);
}

const Card *FengyingCard::validate(CardUseStruct &card_use) const
{
    ServerPlayer *player = card_use.from;
    if (Sanguosha->getCard(subcards.first())->getNumber() > player->getMark("&dgrlzjiao")) return NULL;

    QString record = player->property("SkillDescriptionRecord_fengying").toString();
    if (record.isEmpty()) return NULL;
    QStringList records = record.split("+");

    Room *room = player->getRoom();
    QString to_yizan = user_string;
    if (room->hasCurrent())
        room->addPlayerMark(player, "fengyingUsed-Clear");

    if ((user_string.contains("slash") || user_string.contains("Slash")) &&
            Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
        QStringList guhuo_list;
        foreach (QString name, records) {
            Card *c = Sanguosha->cloneCard(name);
            if (c && c->isKindOf("Slash") && !guhuo_list.contains(name))
                guhuo_list << name;
            if (c)
                delete c;
        }
        if (guhuo_list.isEmpty()) return NULL;
        to_yizan = room->askForChoice(player, "fengying_slash", guhuo_list.join("+"));
    }

    if (to_yizan == "normal_slash")
        to_yizan = "slash";

    Card *use_card = Sanguosha->cloneCard(to_yizan);
    use_card->setSkillName("fengying");
    use_card->addSubcards(getSubcards());
	use_card->deleteLater();
    return use_card;
}

const Card *FengyingCard::validateInResponse(ServerPlayer *player) const
{
    if (Sanguosha->getCard(subcards.first())->getNumber() > player->getMark("&dgrlzjiao")) return NULL;

    QString record = player->property("SkillDescriptionRecord_fengying").toString();
    if (record.isEmpty()) return NULL;
    QStringList records = record.split("+");

    Room *room = player->getRoom();
    QString to_yizan;
    if (room->hasCurrent())
        room->addPlayerMark(player, "fengyingUsed-Clear");

    if (user_string == "peach+analeptic") {
        QStringList guhuo_list;
        foreach (QString name, records) {
            Card *c = Sanguosha->cloneCard(name);
            if (!c) continue;
            if (c->isKindOf("Peach") && !guhuo_list.contains(name))
                guhuo_list << name;
            else if (c->isKindOf("Analeptic") && !guhuo_list.contains(name))
                guhuo_list << name;
            delete c;
        }
        if (guhuo_list.isEmpty()) return NULL;
        to_yizan = room->askForChoice(player, "fengying_saveself", guhuo_list.join("+"));
    } else if (user_string.contains("slash") || user_string.contains("Slash")) {
        QStringList guhuo_list;
        foreach (QString name, records) {
            Card *c = Sanguosha->cloneCard(name);
            if (c && c->isKindOf("Slash") && !guhuo_list.contains(name))
                guhuo_list << name;
            if (c)
                delete c;
        }
        if (guhuo_list.isEmpty()) return NULL;
        to_yizan = room->askForChoice(player, "fengying_slash", guhuo_list.join("+"));
    } else
        to_yizan = user_string;

    if (to_yizan == "normal_slash")
        to_yizan = "slash";

    Card *use_card = Sanguosha->cloneCard(to_yizan);
    use_card->setSkillName("fengying");
    use_card->addSubcards(getSubcards());
	use_card->deleteLater();
    return use_card;
}

class FengyingVS : public OneCardViewAsSkill
{
public:
    FengyingVS() : OneCardViewAsSkill("fengying")
    {
        response_or_use = true;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        if (player->getMark("fengyingUsed-Clear") > 0||player->getMark("&dgrlzjiao")<1) return false;
        QString record = player->property("SkillDescriptionRecord_fengying").toString();
        return !record.isEmpty();
    }

    bool isEnabledAtResponse(const Player *player, const QString &pattern) const
    {
        if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE)
            return false;
        if (player->getMark("fengyingUsed-Clear") > 0||player->getMark("&dgrlzjiao")<1) return false;

        if (pattern.startsWith(".") || pattern.startsWith("@")) return false;
        if (pattern == "peach" && player->getMark("Global_PreventPeach") > 0) return false;
        QString record = player->property("SkillDescriptionRecord_fengying").toString();
        if (record.isEmpty()) return false;
        bool current = false;
		foreach (const Player *p, player->getAliveSiblings(true)) {
            if (p->getPhase() != Player::NotActive) {
                current = true;
                break;
            }
        }
        if (!current) return false;

        QStringList records = record.split("+");

        foreach (QString pat, pattern.split("+")) {
            foreach (QString name, pat.split(",")) {
                if (records.contains(name.toLower()))
                    return true;
            }
        }
        return false;
    }

    bool isEnabledAtNullification(const ServerPlayer *player) const
    {
        if (player->getMark("fengyingUsed-Clear") > 0) return false;
        QString record = player->property("SkillDescriptionRecord_fengying").toString();
        if (record.isEmpty()) return false;
        QStringList records = record.split("+");

        foreach (QString name, records) {
            Card *c = Sanguosha->cloneCard(name);
            if (!c) continue;
            c->deleteLater();
            if (c->isKindOf("Nullification"))
                return true;
        }
        return false;
    }

    bool viewFilter(const Card *to_select) const
    {
        if (to_select->isEquipped()) return false;
        return to_select->getNumber() <= Self->getMark("&dgrlzjiao");
    }

    const Card *viewAs(const Card *originalCard) const
    {
        if (Sanguosha->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE
            || Sanguosha->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
            FengyingCard *card = new FengyingCard;
            card->setUserString(Sanguosha->getCurrentCardUsePattern());
            card->addSubcard(originalCard);
            return card;
        }

        const Card *c = Self->tag.value("fengying").value<const Card *>();
        if (c && c->isAvailable(Self)) {
            FengyingCard *card = new FengyingCard;
            card->setUserString(c->objectName());
            card->addSubcard(originalCard);
            return card;
        }
        return NULL;
    }
};

class Fengying : public PhaseChangeSkill
{
public:
    Fengying() : PhaseChangeSkill("fengying")
    {
        view_as_skill = new FengyingVS;
    }

    QDialog *getDialog() const
    {
        return GuhuoDialog::getInstance(objectName(),true,true,true,false,false,true);
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->getPhase() == Player::RoundStart;
    }

    bool onPhaseChange(ServerPlayer *, Room *room) const
    {
        QStringList names;
        foreach (int id, room->getDiscardPile()) {
            const Card *c = Sanguosha->getCard(id);
            if (!c->isBlack() || names.contains(c->objectName())) continue;
            if (c->isKindOf("BasicCard") || c->isNDTrick())
                names << c->objectName();
        }
        if (names.isEmpty()) return false;

        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->isDead() || !p->hasSkill(this)) continue;

            LogMessage log;
            log.type = "#FengyingRecord";
            log.from = p;
            log.arg = objectName();
            room->sendLog(log);
            room->notifySkillInvoked(p, objectName());
            //p->peiyin(this);女BB机~~~
			QStringList _names;
			foreach (QString str, names)
				_names << str << "|";
            room->setPlayerProperty(p, "SkillDescriptionRecord_fengying", names.join("+"));
			p->setSkillDescriptionSwap(objectName(),"%arg11",_names.join("+"));
            room->changeTranslation(p, objectName(), 1);
        }
        return false;
    }
};

class Shouze : public PhaseChangeSkill
{
public:
    Shouze() : PhaseChangeSkill("shouze")
    {
        frequency = Compulsory;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Finish) return false;
        if (player->getMark("&dgrlzjiao") <= 0) return false;

        room->sendCompulsoryTriggerLog(player, this);
        player->loseMark("&dgrlzjiao");

        QList<int> discardpile = room->getDiscardPile(), blacks;
        foreach (int id, discardpile) {
            if (Sanguosha->getCard(id)->isBlack())
                blacks << id;
        }
        if (!blacks.isEmpty()) {
            int id = blacks.at(qrand() % blacks.length());
            room->obtainCard(player, id);
        }

        room->loseHp(HpLostStruct(player, 1, objectName(), player));
        return false;
    }
};

class TenyearLuochong : public TriggerSkill
{
public:
    TenyearLuochong() : TriggerSkill("tenyearluochong")
    {
        events << RoundStart;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        int all_num = 4 - player->getMark("&tenyearluochong_debuff");
        if (all_num <= 0) return false;

        bool three = false, invoke = false;
        QList<ServerPlayer *> chosen;

        while (all_num > 0) {
            if (player->isDead()) break;

            QList<ServerPlayer *> targets;
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (player->canDiscard(p, "hej") && !chosen.contains(p))
                    targets << p;
            }
            if (targets.isEmpty()) break;
            ServerPlayer *t = room->askForPlayerChosen(player, targets, objectName(),
				"@tenyearluochong-invoke:" + QString::number(all_num), true);
            if (!t) break;
            chosen << t;

            if (!invoke) {
                invoke = true;
                LogMessage log;
                log.type = "#InvokeSkill";
                log.from = player;
                log.arg = objectName();
                room->sendLog(log);
                room->notifySkillInvoked(player, objectName());
                player->peiyin(this);
            }

            room->doAnimate(1, player->objectName(), t->objectName());

            QList<int> cards;
            for (int i = 0; i < all_num; ++i) {
                if (t->getCardCount(true, true)<=i) break;
                int id = room->askForCardChosen(player, t, "hej", objectName(), false, Card::MethodDiscard, cards, i != 0);
                if (id < 0) break;
                cards << id;
            }

            if (!cards.isEmpty()) {
                if (cards.length() > 2)
                    three = true;
                all_num -= cards.length();
                room->throwCard(cards, objectName(), t, player);
            }
        }

        if (three && player->isAlive())
            room->addPlayerMark(player, "&tenyearluochong_debuff");
        return false;
    }
};

class TenyearAichen : public TriggerSkill
{
public:
    TenyearAichen() : TriggerSkill("tenyearaichen")
    {
        events << CardsMoveOneTime << EventPhaseChanging;
        frequency = Compulsory;
        waked_skills = "#tenyearaichen";
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        int num = room->getDrawPile().length();
        if (event == CardsMoveOneTime) {
            if (num <= 80) return false;
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.reason.m_skillName != "tenyearluochong" || move.from != player || move.reason.m_playerId != player->objectName()) return false;
            if ((move.reason.m_reason & CardMoveReason::S_MASK_BASIC_REASON) == CardMoveReason::S_REASON_DISCARD) {
                for (int i = 0; i < move.card_ids.length(); i++) {
                    Player::Place place = move.from_places.at(i);
                    if (place == Player::PlaceHand || place == Player::PlaceEquip || place == Player::PlaceDelayedTrick) {
                        room->sendCompulsoryTriggerLog(player, this);
                        player->drawCards(2, objectName());
                        return false;
                    }
                }
            }
        } else {
            if (num <= 40) return false;
            if (player->isSkipped(Player::Discard)) return false;
            if (data.value<PhaseChangeStruct>().to != Player::Discard) return false;
            room->sendCompulsoryTriggerLog(player, this);
            player->skip(Player::Discard);
        }
        return false;
    }
};

class TenyearAichenSpade : public TriggerSkill
{
public:
    TenyearAichenSpade() : TriggerSkill("#tenyearaichen")
    {
        events << CardUsed;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        if (room->getDrawPile().length() >= 40) return false;
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card || use.card->isKindOf("SkillCard") || use.card->getSuit() != Card::Spade) return false;
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->isDead() || !p->hasSkill("tenyearaichen")) continue;
            LogMessage log;
            log.from = p;
            log.arg = "tenyearaichen";
            log.type = "#TenyearAichen";
            log.arg2 = use.card->objectName();
            room->sendLog(log);
            room->notifySkillInvoked(p, "tenyearaichen");
            p->peiyin("tenyearaichen");
            use.no_respond_list << p->objectName();
            data = QVariant::fromValue(use);
        }
        return false;
    }
};

class Huizhi : public TriggerSkill
{
public:
    Huizhi() : TriggerSkill("huizhi")
    {
        events << EventPhaseEnd;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (player->getPhase() != Player::Draw || player->isKongcheng()) return false;
        if (!room->askForDiscard(player, objectName(), 99999, 1, true, false, "@huizhi-discard", ".|.|.|hand", objectName())) return false;

        int hand = player->getHandcardNum();
        foreach (ServerPlayer *p, room->getOtherPlayers(player))
            hand = qMax(hand, p->getHandcardNum());
        hand -= player->getHandcardNum();
        hand = qMax(hand, 1);
        hand = qMin(hand, 5);

        player->drawCards(hand, objectName());
        return false;
    }
};

JijiaoCard::JijiaoCard()
{
}

bool JijiaoCard::targetFilter(const QList<const Player *> &targets, const Player *, const Player *) const
{
    return targets.isEmpty();
}

void JijiaoCard::onEffect(CardEffectStruct &effect) const
{
    ServerPlayer *from = effect.from, *to = effect.to;
    Room *room = from->getRoom();

    room->removePlayerMark(from, "@jijiaoMark");
    room->doSuperLightbox(from, "jijiao");

    QList<int> dis = room->getDiscardPile(), tricks = ListV2I(from->tag["JijiaoRecord"].toList()), give;
    foreach (int id, tricks) {
        if (dis.contains(id))
            give << id;
    }
    if (give.isEmpty()) return;

    room->giveCard(from, to, give, "jijiao", true);

    QVariantList _tricks = room->getTag("JijiaoRecord").toList();
    foreach (int id, give) {
        if (room->getCardPlace(id) == Player::PlaceHand) {
            _tricks << id;
            room->setCardTip(id, "jijiao");
        }
    }
    room->setTag("JijiaoRecord", _tricks);
}

class JijiaoVS : public ZeroCardViewAsSkill
{
public:
    JijiaoVS() : ZeroCardViewAsSkill("jijiao")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getMark("@jijiaoMark") > 0;
    }

    const Card *viewAs() const
    {
        return new JijiaoCard;
    }
};

class Jijiao : public TriggerSkill
{
public:
    Jijiao() : TriggerSkill("jijiao")
    {
        events << TrickCardCanceling << EventPhaseChanging << Death << SwappedPile;
        frequency = Limited;
        limit_mark = "@jijiaoMark";
        view_as_skill = new JijiaoVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *, QVariant &data) const
    {
        if (event == TrickCardCanceling) {
            CardEffectStruct effect = data.value<CardEffectStruct>();
            return effect.card->hasFlag("jijiaoTrick");
        } else if (event == EventPhaseChanging) {
            if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
            if (!room->getTag("JijiaoMark").toBool()) return false;
            room->removeTag("JijiaoMark");
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (p->isDead() || !p->hasSkill(this) || p->getMark("@jijiaoMark") > 0) continue;
                LogMessage log;
                log.type = "#JijiaoMark";
                log.arg = "jijiao";
                log.from = p;
                room->sendLog(log);
                room->notifySkillInvoked(p, objectName());
                p->peiyin(this);
                room->setPlayerMark(p, "@jijiaoMark", 1);
            }
        } else if (event == SwappedPile) {
            if (!room->hasCurrent()) return false;
            room->setTag("JijiaoMark", true);
        } else {
            if (!room->hasCurrent()) return false;
            DeathStruct death = data.value<DeathStruct>();
            if (!death.who) return false;
            room->setTag("JijiaoMark", true);
        }
        return false;
    }
};

class JijiaoRecord : public TriggerSkill
{
public:
    JijiaoRecord() : TriggerSkill("#jijiao")
    {
        events << PreCardUsed << CardsMoveOneTime;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        QVariantList tricks = player->tag["JijiaoRecord"].toList();
        QVariantList _tricks = room->getTag("JijiaoRecord").toList();

        if (event == PreCardUsed) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->isVirtualCard() || !use.card->getSkillName().isEmpty() || !use.card->isNDTrick()) return false;
            int id = use.card->getEffectiveId();
            if (!tricks.contains(QVariant(id))) {
                tricks << id;
                player->tag["JijiaoRecord"] = tricks;
            }
            if (_tricks.contains(QVariant(id))) {
                room->setCardFlag(id, "jijiaoTrick");
                LogMessage log;
                log.type = "#JijiaoEffect";
                log.arg = "jijiao";
                log.arg2 = use.card->objectName();
                room->sendLog(log);
            }
        } else {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.from != player || !move.from_places.contains(Player::PlaceHand)) return false;
            if ((move.reason.m_reason & CardMoveReason::S_MASK_BASIC_REASON) == CardMoveReason::S_REASON_DISCARD) {
                for (int i = 0; i < move.card_ids.length(); i++) {
                    if (move.from_places.at(i) != Player::PlaceHand) continue;
                    int id = move.card_ids.at(i);
                    if (!Sanguosha->getCard(id)->isNDTrick()) continue;
                    if (tricks.contains(QVariant(id))) continue;
                    tricks << id;
                }
                player->tag["JijiaoRecord"] = tricks;
            }

            for (int i = 0; i < move.card_ids.length(); i++) {
                if (move.from_places.at(i) != Player::PlaceHand) continue;
                int id = move.card_ids.at(i);
                if (!_tricks.contains(QVariant(id))) continue;
                _tricks.removeOne(id);
            }
            room->setTag("JijiaoRecord", _tricks);
        }
        return false;
    }
};

FengyanCard::FengyanCard()
{
}

bool FengyanCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    if (user_string == "hp")
        return targets.isEmpty() && to_select != Self && to_select->getHp() <= Self->getHp() && !to_select->isKongcheng();
    else {
        Slash *slash = new Slash(Card::NoSuit, 0);
        slash->setSkillName("_fengyan");
        slash->deleteLater();
        return targets.isEmpty() && to_select != Self && to_select->getHandcardNum() <= Self->getHandcardNum()
		&& !Self->isProhibited(to_select, slash);
    }
    return false;
}

void FengyanCard::onEffect(CardEffectStruct &effect) const
{
    ServerPlayer *from = effect.from, *to = effect.to;
    Room *room = from->getRoom();
    room->addPlayerMark(from, "fengyan_tiansuan_remove_" + user_string + "-PlayClear");

    if (user_string == "hp") {
        if (to->isKongcheng()) return;
        const Card *c = room->askForExchange(to, "fengyan", 1, 1, false, "@fengyan-give");
        room->giveCard(to, from, c, "fengyan");
    } else {
        Slash *slash = new Slash(Card::NoSuit, 0);
        slash->setSkillName("_fengyan");
        slash->setFlags("YUANBEN");
        slash->deleteLater();
        if (from->canSlash(to, slash, false))
			room->useCard(CardUseStruct(slash, from, to));
    }
}

class Fengyan : public ZeroCardViewAsSkill
{
public:
    Fengyan() : ZeroCardViewAsSkill("fengyan")
    {
    }

    QDialog *getDialog() const
    {
        return TiansuanDialog::getInstance("fengyan", "hp,hand");
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getMark("fengyan_tiansuan_remove_hp-PlayClear") <= 0
			|| player->getMark("fengyan_tiansuan_remove_hand-PlayClear") <= 0;
    }

    const Card *viewAs() const
    {
        FengyanCard *c = new FengyanCard;
        c->setUserString(Self->tag["fengyan"].toString());
        return c;
    }
};

class Tuiyan : public PhaseChangeSkill
{
public:
    Tuiyan(const QString &tuiyan) : PhaseChangeSkill(tuiyan), tuiyan(tuiyan)
    {
        frequency = Frequent;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
       if (player->getPhase() != Player::Play) return false;
       if (!player->askForSkillInvoke(this)) return false;
       room->broadcastSkillInvoke(objectName());

       int n = 2;
       if (objectName() == "tenyeartuiyan")
           n = 3;

       QList<int> ids = room->getNCards(n, false);
       room->returnToTopDrawPile(ids);
       LogMessage log;
       log.type = "$ViewDrawPile";
       log.from = player;
       log.arg = QString::number(n);
       log.card_str = ListI2S(ids).join("+");
       room->sendLog(log, player);

       log.type = "#ViewDrawPile";
       room->sendLog(log, room->getOtherPlayers(player, true));

       room->fillAG(ids, player);
       room->askForAG(player, ids, true, objectName());
       room->clearAG(player);
       return false;
    }
private:
    QString tuiyan;
};

BusuanCard::BusuanCard()
{
}

void BusuanCard::onEffect(CardEffectStruct &effect) const
{
    Room *room = effect.from->getRoom();
    QStringList alllist;
    QList<int> ids;
    foreach(int id, Sanguosha->getRandomCards()) {
        const Card *c = Sanguosha->getEngineCard(id);
        if (c->isKindOf("EquipCard")) continue;
        if (alllist.contains(c->objectName())) continue;
        alllist << c->objectName();
        ids << id;
    }
    if (ids.isEmpty()) return;
    room->fillAG(ids, effect.from);
    int id = -1, id2 = -1;
    id = room->askForAG(effect.from, ids, false, "busuan");
    room->clearAG(effect.from);
    ids.removeOne(id);

    const Card *first_card = Sanguosha->getEngineCard(id);
    if (first_card->isKindOf("Slash")) {
        foreach (int id, ids) {
            if (Sanguosha->getEngineCard(id)->isKindOf("Slash"))
                ids.removeOne(id);
        }
    }

    if (!ids.isEmpty()) {
        room->fillAG(ids, effect.from);
        id2 = room->askForAG(effect.from, ids, false, "busuan");
        room->clearAG(effect.from);
    }

    QStringList list;
    QString name = first_card->objectName();
    list << name;
    QString name2 = "";
    if (id2 >= 0) {
        name2 = Sanguosha->getEngineCard(id2)->objectName();
        list << name2;
    }
    LogMessage log;
    log.type = id2 >= 0 ? "#Busuantwo" : "#Busuanone";
    log.from = effect.from;
    log.arg = name;
    log.arg2 = name2;
    room->sendLog(log);

    if (list.isEmpty()) return;
    room->setPlayerProperty(effect.to, "busuan_names", list);
}

class BusuanVS : public ZeroCardViewAsSkill
{
public:
    BusuanVS() : ZeroCardViewAsSkill("busuan")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("BusuanCard");
    }

    const Card *viewAs() const
    {
        return new BusuanCard;
    }
};

class Busuan : public DrawCardsSkill
{
public:
    Busuan() : DrawCardsSkill("busuan")
    {
        view_as_skill = new BusuanVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    int getPriority(TriggerEvent) const
    {
        return 0;
    }

    int getDrawNum(ServerPlayer *player, int n) const
    {
        QStringList list = player->property("busuan_names").toStringList();
        if (list.isEmpty()) return n;

        Room *room = player->getRoom();
        room->setPlayerProperty(player, "busuan_names", QStringList());
        LogMessage log;
        log.type = "#BusuanEffect";
        log.from = player;
        log.arg = objectName();
        room->sendLog(log);

        DummyCard *dummy = new DummyCard();
        QList<int> all = room->getDrawPile() + room->getDiscardPile();
        foreach (QString str, list) {
            QList<int> ids;
            foreach (int id, all) {
                if (Sanguosha->getCard(id)->objectName() == str)
                    ids << id;
            }
            if (ids.isEmpty()) continue;
            int id = ids.at(qrand() % ids.length());
            dummy->addSubcard(id);
        }

        if (dummy->subcardsLength() > 0) {
            room->obtainCard(player, dummy, true);
        }
        delete dummy;
        return 0;
    }
};

class Mingjie : public TriggerSkill
{
public:
    Mingjie(const QString &mingjie) : TriggerSkill(mingjie), mingjie(mingjie)
    {
        events << EventPhaseStart << CardsMoveOneTime;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() != Player::Finish) return false;
            while (player->isAlive()) {
                if (player->isDead()) break;
                if (player->getMark(mingjie + "-Clear") > 0) break;
                if (player->getMark(mingjie + "_num-Clear") > 2) break;
                if (!player->askForSkillInvoke(this)) return false;
                room->broadcastSkillInvoke(objectName());
                player->drawCards(1, objectName(), true, true);
            }
        } else {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.reason.m_skillName == objectName() && move.to && move.to == player) {
                if (move.card_ids.length() <= 0) return false;
                room->addPlayerMark(player, mingjie + "_num-Clear", move.card_ids.length());
                foreach (int id, move.card_ids) {
                    if (!Sanguosha->getCard(id)->isBlack()) continue;
                    room->addPlayerMark(player, mingjie + "-Clear");
                    if (mingjie == "mingjie" || (mingjie == "tenyearmingjie" && player->getHp() > 1))
                        room->loseHp(HpLostStruct(player, 1, objectName(), player));
                    break;
                }
            }
        }
        return false;
    }
private:
    QString mingjie;
};

class Qizhou : public TriggerSkill
{
public:
    Qizhou(const QString &skill_name) : TriggerSkill(skill_name), skill_name(skill_name)
    {
        events << CardsMoveOneTime << EventAcquireSkill;
        frequency = Compulsory;
		waked_skills = "mashu,yingzi";
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        bool flag = false;
        if (event == CardsMoveOneTime) {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.from && move.from == player && move.from_places.contains(Player::PlaceEquip))
                flag = true;
            if (move.to && move.to == player && move.to_place == Player::PlaceEquip)
                flag = true;
        } else {
            if (data.toString() == objectName())
                flag = true;
        }

        if (flag) {
            int n = QizhouNum(player);
			QStringList get_or_lose, skills = player->tag[skill_name + "_skills"].toStringList();
            if (n >= 1 && !player->hasSkill("mashu", true) && !skills.contains("mashu")) {
                skills << "mashu";
                player->tag[skill_name + "_skills"] = skills;
                get_or_lose << "mashu";
            }
            if (n < 1 && player->hasSkill("mashu", true) && skills.contains("mashu")) {
                skills.removeOne("mashu");
                player->tag[skill_name + "_skills"] = skills;
                get_or_lose << "-mashu";
            }
            if (n >= 2 && !player->hasSkill("yingzi", true) && !skills.contains("yingzi")) {
                skills << "yingzi";
                player->tag[skill_name + "_skills"] = skills;
                get_or_lose << "yingzi";
            }
            if (n < 2 && player->hasSkill("yingzi", true) && skills.contains("yingzi")) {
                skills.removeOne("yingzi");
                player->tag[skill_name + "_skills"] = skills;
                get_or_lose << "-yingzi";
            }
            QString duanbing = "duanbing";
            if (skill_name == "olqizhou") duanbing = "olduanbing";
            if (n >= 3 && !player->hasSkill(duanbing, true) && !skills.contains(duanbing)) {
                skills << duanbing;
                player->tag[skill_name + "_skills"] = skills;
                get_or_lose << duanbing;
            }
            if (n < 3 && player->hasSkill(duanbing, true) && skills.contains(duanbing)) {
                skills.removeOne(duanbing);
                player->tag[skill_name + "_skills"] = skills;
                get_or_lose << "-" + duanbing;
            }
            if (n >= 4 && !player->hasSkill("fenwei", true) && !skills.contains("fenwei")) {
                skills << "fenwei";
                player->tag[skill_name + "_skills"] = skills;
                int x = player->property("qizhou_fenwei_got").toInt();
                room->setPlayerProperty(player, "qizhou_fenwei_got", x + 1);
                get_or_lose << "fenwei";
            }
            if (n < 4 && player->hasSkill("fenwei", true) && skills.contains("fenwei")) {
                skills.removeOne("fenwei");
                player->tag[skill_name + "_skills"] = skills;
                get_or_lose << "-fenwei";
            }
            if (!get_or_lose.isEmpty()) {
                room->sendCompulsoryTriggerLog(player, objectName(), true, true);
                bool flag = true;
                if (player->property("qizhou_fenwei_got").toInt() > 1)
                    flag = false;
                room->handleAcquireDetachSkills(player, get_or_lose, false, flag);
            }
        }
        return false;
    }

    static int QizhouNum(ServerPlayer *player)
    {
        QStringList suits;
        foreach (const Card *c, player->getEquips()) {
            if (!suits.contains(c->getSuitString()))
                suits << c->getSuitString();
        }
        return suits.length();
    }

private:
    QString skill_name;
};

class QizhouLose : public TriggerSkill
{
public:
    QizhouLose(const QString &skill_name) : TriggerSkill("#" + skill_name + "-lose"), skill_name(skill_name)
    {
        events << EventLoseSkill;
        frequency = Compulsory;
    }
    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (data.toString() != skill_name) return false;
        QStringList new_list, skills = player->tag[skill_name + "_skills"].toStringList();
        player->tag.remove(skill_name + "_skills");
        foreach (QString str, skills) {
            if (player->hasSkill(str, true))
                new_list << "-" + str;
        }
        if (new_list.isEmpty()) return false;
        room->handleAcquireDetachSkills(player, new_list);
        return false;
    }
private:
    QString skill_name;
};

ShanxiCard::ShanxiCard()
{
    target_fixed = true;
}

void ShanxiCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    if (source->isDead()) return;
    QList<ServerPlayer *> players;
    foreach (ServerPlayer *p, room->getOtherPlayers(source)) {
        if (source->inMyAttackRange(p) && source->canDiscard(p, "he"))
            players << p;
    }
    if (players.isEmpty()) return;

    ServerPlayer *target = room->askForPlayerChosen(source, players, "shanxi", "@shanxi-choose");
    room->doAnimate(1, source->objectName(), target->objectName());
    int card_id = room->askForCardChosen(source, target, "he", "shanxi", false, Card::MethodDiscard);
    room->throwCard(card_id, "shanxi", target, source);

    ServerPlayer *watcher, *watched;
    if (Sanguosha->getCard(card_id)->isKindOf("Jink")) {
        watcher = source;
        watched = target;
    } else {
        watcher = target;
        watched = source;
    }
    if (!watcher || !watched || watcher->isDead() || watched->isDead()) return;
    if (watched->isKongcheng()) return;
    room->doGongxin(watcher, watched, QList<int>(), "shanxi");
}

class Shanxi : public OneCardViewAsSkill
{
public:
    Shanxi() : OneCardViewAsSkill("shanxi")
    {
        filter_pattern = "BasicCard|red";
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("ShanxiCard");
    }

    const Card *viewAs(const Card *originalCard) const
    {
        ShanxiCard *card = new ShanxiCard;
        card->addSubcard(originalCard);
        return card;
    }
};

class Fudao : public TriggerSkill
{
public:
    Fudao() : TriggerSkill("fudao")
    {
        events << GameStart << TargetSpecified << Death << ConfirmDamage;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == GameStart&&player->hasSkill(this)) {
            ServerPlayer *to = room->askForPlayerChosen(player,room->getOtherPlayers(player),objectName(),"",false,true);
            if (to) room->setPlayerMark(to,"&fudao+#"+player->objectName(),1);
        } else if (event == TargetSpecified){
			CardUseStruct use = data.value<CardUseStruct>();
			if (use.card->getTypeId()<1) return false;
			foreach (ServerPlayer *p, use.to) {
				if(p->hasSkill(this)){
					if(use.from->getMark("&fudao+#"+p->objectName())>0&&use.from->getMark(p->objectName()+"fudao-Clear")<1){
						room->addPlayerMark(use.from,p->objectName()+"fudao-Clear");
						use.from->drawCards(2,objectName());
						p->drawCards(2,objectName());
					}
					if(use.card->isBlack()&&use.from->getMark("&fdjuelie+#"+p->objectName())>0)
						room->setPlayerCardLimitation(use.from,"use","..",true);
				}
				if(p->getMark("&fudao+#"+use.from->objectName())>0&&use.from->hasSkill(this)
					&&p->getMark(use.from->objectName()+"fudao-Clear")<1){
					room->addPlayerMark(p,use.from->objectName()+"fudao-Clear");
					p->drawCards(2,objectName());
					use.from->drawCards(2,objectName());
				}
			}
        } else if (event == Death){
            DeathStruct death = data.value<DeathStruct>();
			if(death.damage&&death.damage->from==player){
				foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
					if(death.who->hasSkill(this)&&p->getMark("&fudao+#"+death.who->objectName())>0)
						player->gainMark("&fdjuelie+#"+p->objectName());
					if(death.who->getMark("&fudao+#"+p->objectName())>0&&p->hasSkill(this))
						player->gainMark("&fdjuelie+#"+p->objectName());
				}
			}
        } else if (event == ConfirmDamage){
            DamageStruct damage = data.value<DamageStruct>();
			if(damage.from&&damage.to->getMark("&fdjuelie+#"+damage.from->objectName())>0){
				damage.damage++;
				data.setValue(damage);
			}
        }
        return false;
    }
};

class Jingyu : public TriggerSkill
{
public:
    Jingyu() : TriggerSkill("jingyu")
    {
        events << ChoiceMade;// << CardUsed << CardResponded;
        frequency = Compulsory;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == ChoiceMade) {
			QString srt = data.toString();
			if (srt.isEmpty()) return false;
			QStringList srts = srt.split(":");
			if (srts.length()<2||!player->hasSkill(srts[1],true)) return false;
			if (player->hasEquipSkill(srts[1])) return false;
			if(srts[0]=="notifyInvoked"){
				foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
					if(p->hasSkill(this)&&p->getMark(srts[1]+"jingyuUse-Clear")<1){
						p->addMark(srts[1]+"jingyuUse-Clear");
						room->sendCompulsoryTriggerLog(p, this);
						p->drawCards(1,objectName());
					}
				}
			}
        } else{
			const Card *card = NULL;
			if (event == CardUsed) card = data.value<CardUseStruct>().card;
			else card = data.value<CardResponseStruct>().m_card;
			if (!card) return false;
			foreach (QString sk, card->getSkillNames()) {
				if (sk.isEmpty()||!player->hasSkill(sk,true)||player->hasEquipSkill(sk)) continue;
				foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
					if(p->hasSkill(this)&&p->getMark(sk+"jingyuUse-Clear")<1){
						p->addMark(sk+"jingyuUse-Clear");
						room->sendCompulsoryTriggerLog(p, this);
						p->drawCards(1,objectName());
					}
				}
			}
        }
        return false;
    }
};

LvxinCard::LvxinCard()
{
    will_throw = false;
    handling_method = Card::MethodNone;
}

bool LvxinCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && to_select != Self;
}

void LvxinCard::onEffect(CardEffectStruct &effect) const
{
    ServerPlayer *from = effect.from, *to = effect.to;
    Room *room = from->getRoom();
	room->giveCard(from,to,this,"lvxin");
	int x = room->getTag("TurnLengthCount").toInt();
	if(x>5) x = 5;
	QString n = QString::number(x);
	QString choices = "lvxin1="+n+"+lvxin2="+n;
	choices = room->askForChoice(from,"lvxin",choices,QVariant::fromValue(effect));
	n = Sanguosha->getCard(getEffectiveId())->objectName();
	if(choices.startsWith("lvxin1")){
		foreach (int id, to->drawCardsList(x,"lvxin")) {
			if(Sanguosha->getCard(id)->sameNameWith(n)){
				room->setPlayerMark(to,"&lvxin_huifu+#"+from->objectName(),1);
				break;
			}
		}
	}else{
		QList<int> ids = to->handCards();
        qShuffle(ids);
        DummyCard *dummy = new DummyCard();
		foreach (int id, ids) {
			if(dummy->subcardsLength()<x&&to->canDiscard(to,id))
				dummy->addSubcard(id);
		}
		if(dummy->subcardsLength()>0){
			room->throwCard(dummy,"lvxin",to);
			foreach (int id, dummy->getSubcards()) {
				if(Sanguosha->getCard(id)->sameNameWith(n)){
					room->setPlayerMark(to,"&lvxin_shiqu+#"+from->objectName(),1);
					break;
				}
			}
		}
        delete dummy;
	}
}

class Lvxinvs : public OneCardViewAsSkill
{
public:
    Lvxinvs() : OneCardViewAsSkill("lvxin")
    {
        filter_pattern = ".";
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("LvxinCard");
    }

    const Card *viewAs(const Card *originalCard) const
    {
        LvxinCard *card = new LvxinCard;
        card->addSubcard(originalCard);
        return card;
    }
};

class Lvxin : public TriggerSkill
{
public:
    Lvxin() : TriggerSkill("lvxin")
    {
        events << ChoiceMade;// << CardUsed << CardResponded;
        view_as_skill = new Lvxinvs;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == ChoiceMade) {
			QString srt = data.toString();
			if (srt.isEmpty()) return false;
			QStringList srts = srt.split(":");
			if (srts.length()<2||!player->hasSkill(srts[1],true)) return false;
			if(srts[0]!="notifyInvoked") return false;
			if (player->hasEquipSkill(srts[1])) return false;
			foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
				if(player->getMark("&lvxin_shiqu+#"+p->objectName())>0){
					room->setPlayerMark(player,"&lvxin_shiqu+#"+p->objectName(),0);
					room->loseHp(player,1,true,p,objectName());
				}
				if(player->getMark("&lvxin_huifu+#"+p->objectName())>0){
					room->setPlayerMark(player,"&lvxin_huifu+#"+p->objectName(),0);
					room->recover(player,RecoverStruct(objectName(),p));
				}
			}
        } else{
			const Card *card = NULL;
			if (event == CardUsed) card = data.value<CardUseStruct>().card;
			else card = data.value<CardResponseStruct>().m_card;
			if (!card) return false;
			foreach (QString sk, card->getSkillNames()) {
				if (sk.isEmpty()||!player->hasSkill(sk,true)) continue;
				if (player->hasEquipSkill(sk)) continue;
				foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
					if(player->getMark("&lvxin_shiqu+#"+p->objectName())>0){
						room->setPlayerMark(player,"&lvxin_shiqu+#"+p->objectName(),0);
						room->loseHp(player,1,true,p,objectName());
					}
					if(player->getMark("&lvxin_huifu+#"+p->objectName())>0){
						room->setPlayerMark(player,"&lvxin_huifu+#"+p->objectName(),0);
						room->recover(player,RecoverStruct(objectName(),p));
					}
				}
			}
        }
        return false;
    }
};

HuandaoCard::HuandaoCard()
{
    will_throw = false;
    handling_method = Card::MethodNone;
}

bool HuandaoCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && to_select != Self;
}

void HuandaoCard::onEffect(CardEffectStruct &effect) const
{
    ServerPlayer *from = effect.from, *to = effect.to;
    Room *room = from->getRoom();
    room->removePlayerMark(from, "@huandaoMark");
    room->doSuperLightbox(from, "huandao");
	if (!to->faceUp()) to->turnOver();
	room->setPlayerChained(to, false);
	QStringList generals, sks, lgn = Sanguosha->getLimitedGeneralNames();
    QHash<QString, QStringList> lgns;
	foreach (QString gn, lgn) {
		foreach (QString gn2, lgn) {
			if(gn2.endsWith(gn))
				lgns[gn] << gn2;
		}
	}
	QString general = to->getGeneralName();
    foreach (QString key, lgns.keys()){
		if (lgns[key].length()>1&&lgns[key].contains(general)){
			generals << lgns[key];
			generals.removeOne(general);
		}
	}
	general = to->getGeneral2Name();
	if(!general.isEmpty()){
		foreach (QString key, lgns.keys()){
			if (lgns[key].length()>1&&lgns[key].contains(general)){
				generals << lgns[key];
				generals.removeOne(general);
			}
		}
	}
	foreach (QString gn, generals) {
		const General*gt = Sanguosha->getGeneral(gn);
        if (!gt) continue;
        foreach (const Skill *skill, gt->getVisibleSkillList()) {
            if (sks.contains(skill->objectName())) continue;
            sks << skill->objectName();
        }
	}
	if(sks.isEmpty()) return;
	sks << "cancel";
	general = room->askForChoice(to,"huandao_acquire",sks.join("+"));
	if(general=="cancel") return;
	generals.clear();
	generals << general;
	sks.clear();
	foreach (const Skill *skill, to->getVisibleSkillList()) {
		if (sks.contains(skill->objectName())) continue;
		sks << skill->objectName();
	}
	if(sks.length()>0){
		general = room->askForChoice(to,"huandao_detach",sks.join("+"));
		generals << "-"+general;
	}
	room->handleAcquireDetachSkills(to,generals);
}

class Huandao : public ZeroCardViewAsSkill
{
public:
    Huandao() : ZeroCardViewAsSkill("huandao")
    {
        frequency = Limited;
        limit_mark = "@huandaoMark";
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getMark("@huandaoMark")>0;
    }

    const Card *viewAs() const
    {
        return new HuandaoCard;
    }
};

class Lieqiong : public TriggerSkill
{
public:
    Lieqiong() : TriggerSkill("lieqiong")
    {
        events << CardUsed << DamageForseen << Damage;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == CardUsed){
			CardUseStruct use = data.value<CardUseStruct>();
			if (use.card->getTypeId()<1||player->getMark("&lqjishang+:+lq_zhongshu-SelfClear")<1) return false;
			room->sendCompulsoryTriggerLog(player,objectName());
			use.nullified_list << "_ALL_TARGETS";
			data.setValue(use);
        } else if (event == DamageForseen){
            DamageStruct damage = data.value<DamageStruct>();
			if(player->getMark("&lqjishang+:+lq_diji-SelfClear")>0){
				room->sendCompulsoryTriggerLog(player,objectName());
				player->damageRevises(data,1);
				room->setPlayerMark(player,"&lqjishang+:+lq_diji-SelfClear",0);
			}
        } else if (event == Damage){
            DamageStruct damage = data.value<DamageStruct>();
			if(damage.to!=player&&damage.to->isAlive()&&player->hasSkill(this)
				&&player->askForSkillInvoke(this,damage.to)){
				player->peiyin(this);
				QStringList choices;
				if(damage.to->canDiscard(damage.to,"h"))
					choices << "lq_lifeng";
				choices << "lq_diji" << "lq_zhongshu" << "lq_qihai";
				if(damage.to->getMark("lieqiongDamage-Clear")>0)
					choices << "lq_tianchong";
				QString choice = room->askForChoice(player,objectName(),choices.join("+"),data);
				if(choice=="lq_lifeng"){
					QList<int>ids = damage.to->handCards();
					qShuffle(ids);
					Card*dc = dummyCard();
					foreach (int id, ids) {
						if(damage.to->canDiscard(damage.to,id))
							dc->addSubcard(id);
						if(dc->subcardsLength()>=ids.length()/2) break;
					}
					room->throwCard(dc,objectName(),damage.to);
				}else if(choice=="lq_tianchong"){
					room->loseHp(damage.to,damage.to->getHp(),true,damage.to,objectName());
					if(damage.to->isDead())
						room->gainMaxHp(player,1,objectName());
				}else{
					room->setPlayerMark(damage.to,"&lqjishang+:+"+choice+"-SelfClear",1);
					if(choice=="lq_qihai")
						room->setPlayerCardLimitation(damage.to,"use,response",".|heart",true);
				}
				damage.to->addMark("lieqiongDamage-Clear");
			}
        }
        return false;
    }
};

class TyZhanjue : public TriggerSkill
{
public:
    TyZhanjue() : TriggerSkill("tyzhanjue")
    {
        events << CardUsed << EventPhaseStart << Damage;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive() && target->getPhase()==Player::Play;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == CardUsed){
			CardUseStruct use = data.value<CardUseStruct>();
			if (!use.card->isKindOf("Slash")||player->getMark("tyzhanjue1-PlayClear")<1) return false;
			room->sendCompulsoryTriggerLog(player,objectName());
			room->setPlayerMark(player,"tyzhanjue1-PlayClear",0);
			use.no_respond_list << "_ALL_TARGETS";
			data.setValue(use);
        } else if (event == EventPhaseStart){
			if(player->hasSkill(this)&&player->askForSkillInvoke(this)){
				player->peiyin(this);
				if(player->getLostHp()>0&&room->askForChoice(player,objectName(),"tyzhanjue1+tyzhanjue2")=="tyzhanjue2"){
					player->addMark("tyzhanjue2-PlayClear");
					player->drawCards(player->getLostHp(),objectName());
				}else{
					room->addPlayerMark(player,"tyzhanjue1-PlayClear");
					player->drawCards(player->getHp(),objectName());
				}
			}
        } else if (event == Damage){
			if(player->getMark("tyzhanjue2-PlayClear")>0){
				room->sendCompulsoryTriggerLog(player,objectName());
				player->setMark("tyzhanjue2-PlayClear",0);
				DamageStruct damage = data.value<DamageStruct>();
				room->recover(player,RecoverStruct(objectName(),player,damage.damage));
			}
        }
        return false;
    }
};

class Luansuo : public TriggerSkill
{
public:
    Luansuo() : TriggerSkill("luansuo")
    {
        events << EventPhaseStart << CardsMoveOneTime;
        frequency = Compulsory;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
			if(player->getPhase() == Player::RoundStart&&player->hasSkill(this)){
				room->sendCompulsoryTriggerLog(player,this);
				foreach (ServerPlayer *p, room->getAlivePlayers()) {
					room->setPlayerCardLimitation(p,"discard",".|.|.|hand",true);
					foreach (const Card*c, p->getHandcards()) {
						Card*dc = Sanguosha->cloneCard("iron_chain",c->getSuit(),c->getNumber());
						dc->setSkillName(objectName());
						WrappedCard *card = Sanguosha->getWrappedCard(c->getId());
						card->takeOver(dc);
						room->notifyUpdateCard(p, c->getId(), card);
					}
				}
			}else if(player->getPhase() == Player::NotActive){
				foreach (ServerPlayer *p, room->getAlivePlayers()) {
					room->removePlayerCardLimitation(p,"discard",".|.|.|hand$1");
					QList<const Card*>hs;
					foreach (const Card*h, p->getHandcards()) {
						if(h->getSkillName()==objectName())
							hs << h;
					}
					room->filterCards(p,hs,true);
				}
			}
        } else {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.to_place==Player::DiscardPile && player->hasFlag("CurrentPlayer")&&player->hasSkill(this,true)) {
                foreach (int id, move.card_ids) {
                    const Card*c = Sanguosha->getCard(id);
					if(player->getMark(c->getSuitString()+"luansuoSuit-Clear")<1){
						player->addMark(c->getSuitString()+"luansuoSuit-Clear");
						foreach (ServerPlayer *p, room->getAlivePlayers()) {
							QList<const Card*>hs;
							foreach (const Card*h, p->getHandcards()) {
								if(h->getSkillName()==objectName()&&h->getSuit()==c->getSuit())
									hs << h;
							}
							room->filterCards(p,hs,true);
						}
					}
                }
            }
        }
        return false;
    }
};

class Fengliao : public TriggerSkill
{
public:
    Fengliao() : TriggerSkill("fengliao")
    {
        events << TargetSpecified;
        frequency = Compulsory;
		change_skill = true;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == TargetSpecified){
			CardUseStruct use = data.value<CardUseStruct>();
			if (use.card->getTypeId()<1||use.to.length()!=1) return false;
			room->sendCompulsoryTriggerLog(player,this);
			if(player->getChangeSkillState(objectName())==1){
				room->setChangeSkillState(player, objectName(), 2);
				use.to.last()->drawCards(1,objectName());
			}else{
				room->setChangeSkillState(player, objectName(), 1);
				room->damage(DamageStruct(objectName(),player,use.to.last(),1,DamageStruct::Fire));
			}
        }
        return false;
    }
};

class Kunyu : public TriggerSkill
{
public:
    Kunyu() : TriggerSkill("kunyu")
    {
        events << AskForPeachesDone << MaxHpChange << DrawNCards;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == AskForPeachesDone){
			DyingStruct dy = data.value<DyingStruct>();
			if (dy.who!=player||player->getHp()>0) return false;
			foreach (int id, room->getDrawPile()) {
				const Card*c = Sanguosha->getCard(id);
				if(c->isDamageCard()){
					if(c->objectName().startsWith("fire_")||c->objectName().startsWith("huo")){
						room->sendCompulsoryTriggerLog(player,this);
						room->breakCard(c,player);
						room->recover(player,RecoverStruct(objectName(),player,1-player->getHp()));
						break;
					}
				}
			}
        }else if(event == MaxHpChange){
			MaxHpStruct maxhp = data.value<MaxHpStruct>();
			room->sendCompulsoryTriggerLog(player,this);
			if(player->getMaxHp()==1){
				return true;
			}else{
				maxhp.change = 1-player->getMaxHp();
				data.setValue(maxhp);
			}
		}else{
			DrawStruct draw = data.value<DrawStruct>();
			if(draw.reason!="InitialHandCards") return false;
			if(player->getMaxHp()!=1)
				room->setPlayerProperty(player,"maxhp",1);
		}
        return false;
    }
};

class Chaozhen : public TriggerSkill
{
public:
    Chaozhen() : TriggerSkill("chaozhen")
    {
        events << Dying << EventPhaseStart;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == Dying){
			DyingStruct dy = data.value<DyingStruct>();
			if (dy.who!=player) return false;
        }else if(player->getPhase()!=Player::Start)
			return false;
		if(player->getMark("chaozhenBan-Clear")<1&&player->askForSkillInvoke(this)){
			player->peiyin(this);
			QList<const Card*>cs = player->getCards("ej");
			foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
				cs << p->getCards("ej");
			}
			qShuffle(cs);
			const Card*nc = cs.last();
			foreach (const Card*c, cs) {
				if(c->getNumber()<nc->getNumber())
					nc = c;
			}
			foreach (int id, room->getDrawPile()) {
				const Card*c = Sanguosha->getCard(id);
				if(nc==NULL||c->getNumber()<nc->getNumber())
					nc = c;
			}
			player->obtainCard(nc);
			if(nc->getNumber()==1){
				room->recover(player,RecoverStruct(objectName(),player));
				player->addMark("chaozhenBan-Clear");
			}else
				room->loseMaxHp(player,1,objectName());
		}
        return false;
    }
};

class Lianjie : public TriggerSkill
{
public:
    Lianjie() : TriggerSkill("lianjie")
    {
        events << TargetSpecified;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == TargetSpecified){
			CardUseStruct use = data.value<CardUseStruct>();
			if (use.card->getTypeId()<1||!use.m_isHandcard||player->isKongcheng()) return false;
			foreach (const Card*c, player->getHandcards()) {
				if(c->getNumber()>use.card->getNumber())
					return false;
			}
			if(player->getMark(use.card->getNumberString()+"lianjieNumber-Clear")<1
			&&player->getHandcardNum()<player->getMaxHp()&&player->askForSkillInvoke(this,data)){
				player->peiyin(this);
				player->addMark(use.card->getNumberString()+"lianjieNumber-Clear");
				foreach (int id, player->drawCardsList(player->getMaxHp()-player->getHandcardNum(),objectName())) {
					if(player->handCards().contains(id)){
						room->setCardTip(id,"lianjie-Clear");
					}
				}
			}
        }
        return false;
    }
};

JiangxianCard::JiangxianCard()
{
    target_fixed = true;
}

void JiangxianCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
	if(room->askForChoice(source,"jiangxian","jiangxian1+jiangxian2")=="jiangxian1"){
		room->detachSkillFromPlayer(source,"chaozhen");
		int n = 5-source->getMaxHp();
		if(n>0){
			room->gainMaxHp(source,n,"jiangxian");
		}
		n = 5-source->getMaxCards();
		if(n>0){
			room->addMaxCards(source,n,false);
		}
	}else{
		source->addMark("jiangxian2-Clear");
	}
}

class JiangxianVs : public ZeroCardViewAsSkill
{
public:
    JiangxianVs() : ZeroCardViewAsSkill("jiangxian")
    {
        frequency = Limited;
        limit_mark = "@jiangxian";
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getMark("@jiangxian")>0;
    }

    const Card *viewAs() const
    {
        return new JiangxianCard;
    }
};

class Jiangxian : public TriggerSkill
{
public:
    Jiangxian() : TriggerSkill("jiangxian")
    {
        events << EventPhaseChanging << DamageCaused << PreCardUsed << DamageDone;
		view_as_skill = new JiangxianVs;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == PreCardUsed){
			CardUseStruct use = data.value<CardUseStruct>();
			if (use.card->hasTip("lianjie"))
				room->setCardFlag(use.card,"jiangxianDamage");
        } else if (event == EventPhaseChanging){
            PhaseChangeStruct change = data.value<PhaseChangeStruct>();
            if (change.to==Player::NotActive&&player->getMark("jiangxian2-Clear")>0){
				room->detachSkillFromPlayer(player,"lianjie");
			}
        } else if (event == DamageCaused){
			DamageStruct damage = data.value<DamageStruct>();
			if(damage.card&&damage.card->hasFlag("jiangxianDamage")){
				int n = player->getMark("jiangxianDamage-Clear");
				if(n>0){
					room->sendCompulsoryTriggerLog(player,objectName());
					player->damageRevises(data,qMin(5,n));
				}
			}
        }else{
			DamageStruct damage = data.value<DamageStruct>();
			if(damage.from) damage.from->addMark("jiangxianDamage-Clear");
		}
        return false;
    }
};

class Yitong : public TriggerSkill
{
public:
    Yitong() : TriggerSkill("yitong")
    {
        events << GameStart << CardsMoveOneTime;
        frequency = Compulsory;
    }
    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == GameStart) {
			room->sendCompulsoryTriggerLog(player,this);
			QString suit = Card::Suit2String(room->askForSuit(player,objectName()));
			room->setPlayerMark(player,"&yitong+:+"+suit,1);
			room->setPlayerProperty(player,"yitongSuit",suit);
        } else {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.to_place==Player::DiscardPile&&move.reason.m_reason==CardMoveReason::S_REASON_USE&&player->getMark("yitongUse-Clear")<1) {
                foreach (int id, move.card_ids) {
                    const Card*c = Sanguosha->getCard(id);
					if(c->getSuitString()==player->property("yitongSuit").toString()){
						room->sendCompulsoryTriggerLog(player,this);
						player->addMark("yitongUse-Clear");
						QList<int> ids = room->getDrawPile();
						ids << room->getDiscardPile();
						qShuffle(ids);
						QStringList suits;
						suits << c->getSuitString();
						Card*sc = dummyCard();
						foreach (int did, ids) {
							const Card*dc = Sanguosha->getCard(did);
							if(suits.contains(dc->getSuitString())) continue;
							suits.append(dc->getSuitString());
							sc->addSubcard(did);
						}
						player->obtainCard(sc);
						break;
					}
                }
            }
        }
        return false;
    }
};

class Beixiang : public OneCardViewAsSkill
{
public:
    Beixiang() : OneCardViewAsSkill("beixiang")
    {
    }
    bool viewFilter(const Card *to_select) const
    {
        if(Sanguosha->getCurrentCardUsePattern().contains("peach"))
			return to_select->isKindOf("Analeptic")||Self->property("yitongSuit").toString()==to_select->getSuitString();
		return Self->property("yitongSuit").toString()==to_select->getSuitString();
    }
    bool isEnabledAtResponse(const Player *player, const QString &pattern) const
    {
		return pattern.contains("peach")&&player->getCardCount()>0;
	}

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getCardCount()>0;
    }

    const Card *viewAs(const Card *oc) const
    {
        if(Sanguosha->getCurrentCardUsePattern().contains("peach")&&oc->getSuitString()!=Self->property("yitongSuit").toString())
			return oc;
        Card *card = Sanguosha->cloneCard("analeptic");
		card->setSkillName("beixiang");
        card->addSubcard(oc);
        return card;
    }
};









TenyearXdPackage::TenyearXdPackage()
    : Package("tenyear_xd")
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
    related_skills.insertMulti("yuyun", "#yuyun");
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

    General *shenhuatuo = new General(this, "shenhuatuo*xd_shenwu", "god", 3);
    shenhuatuo->addSkill(new Jingyu);
    shenhuatuo->addSkill(new Lvxin);
    shenhuatuo->addSkill(new Huandao);
    addMetaObject<LvxinCard>();
    addMetaObject<HuandaoCard>();

    General *shenhuangzhong = new General(this, "shenhuangzhong*xd_shenwu", "god", 4);
    shenhuangzhong->addSkill(new Lieqiong);
    shenhuangzhong->addSkill(new TyZhanjue);

    General *shenpangtong = new General(this, "shenpangtong*xd_shenwu", "god", 1);
    shenpangtong->addSkill(new Luansuo);
    shenpangtong->addSkill(new Fengliao);
    shenpangtong->addSkill(new Kunyu);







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
    related_skills.insertMulti("tenyearjinggong", "#tenyearjinggong");


    General *tenyear_zhangbao = new General(this, "tenyear_zhangbao", "qun", 3);
    tenyear_zhangbao->addSkill("tenyearzhoufu");
    tenyear_zhangbao->addSkill(new TenyearYingbing);

    General *gexuan = new General(this, "gexuan", "wu", 3);
    gexuan->addSkill(new Lianhua);
    gexuan->addSkill(new LianhuaEffect);
    gexuan->addSkill(new Zhafu);
    related_skills.insertMulti("lianhua", "#lianhua-effect");
    addMetaObject<ZhafuCard>();

    General *guanlu = new General(this, "guanlu", "wei", 3);
    guanlu->addSkill(new Tuiyan("tuiyan"));
    guanlu->addSkill(new Busuan);
    guanlu->addSkill(new Mingjie("mingjie"));

    General *tenyear_guanlu = new General(this, "tenyear_guanlu", "wei", 3);
    tenyear_guanlu->addSkill(new Tuiyan("tenyeartuiyan"));
    tenyear_guanlu->addSkill("busuan");
    tenyear_guanlu->addSkill(new Mingjie("tenyearmingjie"));
    addMetaObject<BusuanCard>();

    General *puyuan = new General(this, "puyuan", "shu", 4);
    puyuan->addSkill(new Tianjiang);
    puyuan->addSkill(new Zhuren);
    addMetaObject<TianjiangCard>();
    addMetaObject<ZhurenCard>();

    General *wufan = new General(this, "wufan", "wu", 4);
    wufan->addSkill(new Tianyun);
    wufan->addSkill(new TianyunInitial);
    wufan->addSkill(new Yuyan);
    related_skills.insertMulti("tianyun", "#tianyun");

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


    General *heqi = new General(this, "heqi", "wu", 4);
    heqi->addSkill(new Qizhou("qizhou"));
    heqi->addSkill(new QizhouLose("qizhou"));
    heqi->addSkill(new Shanxi);
    heqi->addRelateSkill("duanbing");
    heqi->addRelateSkill("fenwei");
    related_skills.insertMulti("qizhou", "#qizhou-lose");
    related_skills.insertMulti("olqizhou", "#olqizhou-lose");
	skills << new Qizhou("olqizhou") << new QizhouLose("olqizhou");
    addMetaObject<ShanxiCard>();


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
    addMetaObject<SushouCard>();

    General *tenyear_liuye = new General(this, "tenyear_liuye", "wei", 3);
    tenyear_liuye->addSkill(new TenyearPoyuan);
    tenyear_liuye->addSkill(new TenyearHuace);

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


    General *tenyear_shixie = new General(this, "tenyear_shixie", "qun", 3);
    tenyear_shixie->addSkill(new Tenyearbiluan);
    tenyear_shixie->addSkill(new TenyearbiluanTrigger);
    tenyear_shixie->addSkill(new TenyearLixia);
    tenyear_shixie->addSkill(new TenyearLixiaTrigger);
    related_skills.insertMulti("tenyearbiluan", "#tenyearbiluan-trigger");
    related_skills.insertMulti("tenyearlixia", "#tenyearlixia-trigger");

    General *tenyear_sunhao = new General(this, "tenyear_sunhao$", "wu", 5);
    tenyear_sunhao->addSkill(new TenyearCanshi);
    tenyear_sunhao->addSkill(new TenyearChouhai);
    tenyear_sunhao->addSkill("guiming");

    General *liubian = new General(this, "liubian$*xh_tianji", "qun", 3);
    liubian->addSkill(new Shiyuan);
    liubian->addSkill(new SpDushi);
    liubian->addSkill(new SpDushiPro);
    liubian->addSkill(new Skill("yuwei$", Skill::Compulsory));
    related_skills.insertMulti("spdushi", "#spdushi-pro");

    General *caomao = new General(this, "caomao$", "wei", 4);
    caomao->setStartHp(3);
    caomao->addSkill(new Qianlong);
    caomao->addSkill(new Fensi);
    caomao->addSkill(new Juetao);
    caomao->addSkill(new JuetaoPro);
    caomao->addSkill(new Zhushi);
    related_skills.insertMulti("juetao", "#juetao");
    addMetaObject<QianlongCard>();

    General *tenyear_liuyu = new General(this, "tenyear_liuyu", "qun", 3);
    tenyear_liuyu->addSkill(new TenyearSuifu);
    tenyear_liuyu->addSkill(new TenyearSuifuRecord);
    tenyear_liuyu->addSkill(new TenyearPijing);
    related_skills.insertMulti("tenyearsuifu", "#tenyearsuifu");
    skills << new TenyearZimu;

    General *dingshangwan = new General(this, "dingshangwan", "wei", 3, false);
    dingshangwan->addSkill(new Fengyan);
    addMetaObject<FengyanCard>();
    dingshangwan->addSkill(new Fudao);


    General *tenyear_erqiao = new General(this, "tenyear_erqiao", "wu", 3, false);
    tenyear_erqiao->addSkill("tenyearxingwu");
    tenyear_erqiao->addSkill("olluoyan");

    General *tenyear_new_spmachao = new General(this, "tenyear_new_spmachao", "qun", 4);
    tenyear_new_spmachao->addSkill("newzhuiji");
    tenyear_new_spmachao->addSkill(new TenyearNewShichou);
    addMetaObject<TenyearNewShichouCard>();


    General *guozhao = new General(this, "guozhao", "wei", 3, false);
    guozhao->addSkill(new Pianchong);
    guozhao->addSkill(new PianchongEffect);
    guozhao->addSkill(new Zunwei);
    related_skills.insertMulti("pianchong", "#pianchong-effect");
    addMetaObject<ZunweiCard>();


    General *fanyufeng = new General(this, "fanyufeng", "qun", 3, false);
    fanyufeng->addSkill(new Bazhan("bazhan"));
    fanyufeng->addSkill(new Jiaoying("jiaoying"));
    fanyufeng->addSkill(new JiaoyingMove("jiaoying"));
    related_skills.insertMulti("jiaoying", "#jiaoying-move");

    General *second_fanyufeng = new General(this, "second_fanyufeng", "qun", 3, false);
    second_fanyufeng->addSkill(new Bazhan("secondbazhan"));
    second_fanyufeng->addSkill(new Jiaoying("secondjiaoying"));
    second_fanyufeng->addSkill(new JiaoyingMove("secondjiaoying"));
    related_skills.insertMulti("secondjiaoying", "#secondjiaoying-move");
    addMetaObject<BazhanCard>();
    addMetaObject<SecondBazhanCard>();

    General *ruanyu = new General(this, "ruanyu", "wei", 3);
    ruanyu->addSkill(new Xingzuo);
    ruanyu->addSkill(new XingzuoFinish);
    ruanyu->addSkill(new Miaoxian);
    related_skills.insertMulti("xingzuo", "#xingzuo-finish");
    addMetaObject<XingzuoCard>();
    addMetaObject<MiaoxianCard>();

    General *yangwan = new General(this, "yangwan*xh_nvshi", "shu", 3, false);
    yangwan->addSkill(new Youyan);
    yangwan->addSkill(new Zhuihuan);
    yangwan->addSkill(new ZhuihuanEffect);
    related_skills.insertMulti("zhuihuan", "#zhuihuan");


    General *caojinyu = new General(this, "caojinyu", "wei", 3, false);
    caojinyu->addSkill(new Yuqi);
    caojinyu->addSkill(new Shanshen);
    caojinyu->addSkill(new Xianjing);
    caojinyu->addSkill("#kuimang-record");
    related_skills.insertMulti("shanshen", "#kuimang-record");
    addMetaObject<YuqiCard>();

    General *sunyi = new General(this, "sunyi", "wu", 5);
    sunyi->addSkill(new Jiqiaosy);
    sunyi->addSkill(new JiqiaosyEnter);
    sunyi->addSkill(new Xiongyisy);
    related_skills.insertMulti("jiqiaosy", "#jiqiaosy");
    addMetaObject<JiqiaosyCard>();

    General *fengyu = new General(this, "fengyu", "qun", 3, false);
    fengyu->addSkill(new Tiqi);
    fengyu->addSkill(new TiqiRecord);
    fengyu->addSkill(new Baoshu);
    fengyu->addSkill(new BaoshuDraw);
    related_skills.insertMulti("tiqi", "#tiqi");
    related_skills.insertMulti("baoshu", "#baoshu");
    addMetaObject<BaoshuCard>();

    General *laiyinger = new General(this, "laiyinger", "qun", 3, false);
    laiyinger->addSkill(new Xiaowu);
    laiyinger->addSkill(new Huaping);
    laiyinger->addSkill(new HuapingInvoke);
    related_skills.insertMulti("huaping", "#huaping");
    addMetaObject<XiaowuCard>();
    addMetaObject<ShawuCard>();
    skills << new Shawu;

    General *caohua = new General(this, "caohua", "wei", 3, false);
    caohua->addSkill(new Caiyi);
    caohua->addSkill(new Guili);


    General *tenyear_wanglang = new General(this, "tenyear_wanglang", "wei", 3);
    tenyear_wanglang->addSkill(new TenyearGushe);
    tenyear_wanglang->addSkill(new TenyearJici);
    addMetaObject<TenyearGusheCard>();


    General *dongguiren = new General(this, "dongguiren", "qun", 3, false);
    dongguiren->addSkill(new Lianzhi);
    dongguiren->addSkill(new Lingfang);
    dongguiren->addSkill(new Fengying);
    addMetaObject<FengyingCard>();
    skills << new Shouze;

    General *tenyear_tengfanglan = new General(this, "tenyear_tengfanglan", "wu", 3, false);
    tenyear_tengfanglan->addSkill(new TenyearLuochong);
    tenyear_tengfanglan->addSkill(new TenyearAichen);
    tenyear_tengfanglan->addSkill(new TenyearAichenSpade);

    General *zhangjinyun = new General(this, "zhangjinyun", "shu", 3, false);
    zhangjinyun->addSkill(new Huizhi);
    zhangjinyun->addSkill(new Jijiao);
    zhangjinyun->addSkill(new JijiaoRecord);
    addMetaObject<JijiaoCard>();

    General *ty_pangfengyi = new General(this, "ty_pangfengyi", "shu", 3, false);
    ty_pangfengyi->addSkill(new Yitong);
    ty_pangfengyi->addSkill(new Beixiang);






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

    General *wumiao_huangfusong = new General(this, "wumiao_huangfusong", "qun");
    wumiao_huangfusong->addSkill(new Chaozhen);
    wumiao_huangfusong->addSkill(new Lianjie);
    wumiao_huangfusong->addSkill(new Jiangxian);
    addMetaObject<JiangxianCard>();









}

ADD_PACKAGE(TenyearXd)


class Langxi : public PhaseChangeSkill
{
public:
    Langxi() : PhaseChangeSkill("langxi")
    {
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Start) return false;
        QList<ServerPlayer *> targets;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->getHp() <= player->getHp())
                targets << p;
        }
        if (targets.isEmpty()) return false;
        ServerPlayer *target = room->askForPlayerChosen(player, targets, objectName(), "@langxi-invoke", true, true);
        if (!target) return false;
        room->broadcastSkillInvoke(objectName());
        int n = qrand() % 3;
        if (n == 0) {
            LogMessage log;
            log.type = "#Damage";
            log.from = player;
            log.to << target;
            log.arg = QString::number(n);
            log.arg2 = "normal_nature";
            room->sendLog(log);
            return false;
        }
        room->damage(DamageStruct(objectName(), player, target, n));
        return false;
    }
};

class Yisuan : public TriggerSkill
{
public:
    Yisuan() : TriggerSkill("yisuan")
    {
        events << CardsMoveOneTime;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->getPhase() != Player::Play || player->getMark("yisuan-PlayClear") > 0) return false;
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (move.to_place != Player::DiscardPile || move.from != player) return false;
        if (move.from_places.contains(Player::PlaceTable)
			&& (move.reason.m_reason == CardMoveReason::S_REASON_USE || move.reason.m_reason == CardMoveReason::S_REASON_LETUSE)) {
            const Card *card = move.reason.m_extraData.value<const Card *>();
            if (!card || !card->isKindOf("TrickCard")) return false;
            player->tag["yisuanForAI"] = QVariant::fromValue(card);
            if (!player->askForSkillInvoke(this, QString("yisuan_invoke:%1").arg(card->objectName()))) return false;
            room->broadcastSkillInvoke(objectName());
            room->addPlayerMark(player, "yisuan-PlayClear");
            room->loseMaxHp(player, 1, "yisuan");
            if (player->isDead()) return false;
            room->obtainCard(player, card, true);
        }
        return false;
    }
};

TanbeiCard::TanbeiCard()
{
}

void TanbeiCard::onEffect(CardEffectStruct &effect) const
{
    if (effect.to->isDead()) return;
    Room *room = effect.from->getRoom();
    QStringList choices;
    if (!effect.to->isAllNude())
        choices << "get";
    choices << "nolimit";

    QString choice = room->askForChoice(effect.to, "tanbei", choices.join("+"), QVariant::fromValue(effect.from));
    if (choice == "get") {
        const Card *c = effect.to->getCards("hej").at(qrand() % effect.to->getCards("hej").length());
        CardMoveReason reason(CardMoveReason::S_REASON_EXTRACTION, effect.from->objectName());
        room->obtainCard(effect.from, c, reason, room->getCardPlace(c->getEffectiveId()) != Player::PlaceHand);
        room->addPlayerMark(effect.from, "tanbei_pro_from-Clear");
        room->addPlayerMark(effect.to, "tanbei_pro_to-Clear");
    } else {
        room->addPlayerMark(effect.from, "tanbei_from-Clear");
        room->addPlayerMark(effect.to, "tanbei_to-Clear");
    }
}

class Tanbei : public ZeroCardViewAsSkill
{
public:
    Tanbei() : ZeroCardViewAsSkill("tanbei")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("TanbeiCard");
    }

    const Card *viewAs() const
    {
        return new TanbeiCard;
    }
};

class TanbeiTargetMod : public TargetModSkill
{
public:
    TanbeiTargetMod() : TargetModSkill("#tanbei-target")
    {
        frequency = NotFrequent;
        pattern = ".";
    }

    int getResidueNum(const Player *from, const Card *card, const Player *to) const
    {
        if (from->getMark("tanbei_from-Clear") > 0 && to && to->getMark("tanbei_to-Clear") > 0)
            return 1000;
		if(card->hasTip("lianjie"))
            return 1000;
        return 0;
    }

    int getDistanceLimit(const Player *from, const Card *card, const Player *to) const
    {
        if (from->getMark("tanbei_from-Clear") > 0 && to && to->getMark("tanbei_to-Clear") > 0)
            return 1000;
		if(card->hasTip("lianjie"))
            return 1000;
        return 0;
    }
};

class TanbeiPro : public ProhibitSkill
{
public:
    TanbeiPro() : ProhibitSkill("#tanbei-pro")
    {
    }

    bool isProhibited(const Player *from, const Player *to, const Card *card, const QList<const Player *> &) const
    {
        return from->getMark("tanbei_pro_from-Clear") > 0 && to->getMark("tanbei_pro_to-Clear") > 0 && !card->isKindOf("SkillCard");
    }
};

SidaoCard::SidaoCard()
{
    mute = true;
    target_fixed = true;
    will_throw = false;
    handling_method = Card::MethodUse;
}

void SidaoCard::onUse(Room *, CardUseStruct &) const
{
}

class SidaoVS : public OneCardViewAsSkill
{
public:
    SidaoVS() : OneCardViewAsSkill("sidao")
    {
        response_pattern = "@@sidao";
        response_or_use = true;
    }

    bool viewFilter(const Card *to_select) const
    {
        if (to_select->isEquipped()) return false;
        QString name = Self->property("sidao_target").toString();
        const Player *to = NULL;
        foreach (const Player *p, Self->getAliveSiblings()) {
            if (p->objectName() == name) {
                to = p;
                break;
            }
        }
        if (!to) return false;
        Snatch *snatch = new Snatch(to_select->getSuit(), to_select->getNumber());
        snatch->setSkillName("sidao");
        snatch->addSubcard(to_select);
        snatch->deleteLater();
        return snatch->targetFilter(QList<const Player *>(), to, Self) && !Self->isLocked(snatch);
    }

    const Card *viewAs(const Card *originalcard) const
    {
        SidaoCard *c = new SidaoCard;
        c->addSubcard(originalcard);
        return c;
    }
};

class Sidao : public TriggerSkill
{
public:
    Sidao() : TriggerSkill("sidao")
    {
        events << CardFinished;
        view_as_skill = new SidaoVS;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.from->isDead() || use.card->isKindOf("SkillCard")) return false;
        foreach (ServerPlayer *p, use.to) {
            if (p == use.from || p->isDead()) continue;
            room->addPlayerMark(p, "sidao_" + use.from->objectName() + "-PlayClear");
            if (!p->isAllNude() && p->getMark("sidao_" + use.from->objectName() + "-PlayClear") == 2 && use.from->hasSkill(this)
				&& use.from->getMark("sidao-PlayClear") <= 0) {
                room->setPlayerProperty(use.from, "sidao_target", p->objectName());
                const Card *c = room->askForUseCard(use.from, "@@sidao", "@sidao:" + p->objectName());
                if (!c) {
                    room->setPlayerProperty(use.from, "sidao_target", "");
                    continue;
                }
                room->setPlayerProperty(use.from, "sidao_target", "");
                room->addPlayerMark(use.from, "sidao-PlayClear");
                c = Sanguosha->getCard(c->getSubcards().first());
                Snatch *snatch = new Snatch(c->getSuit(), c->getNumber());
                snatch->setSkillName("sidao");
                snatch->addSubcard(c);
                snatch->deleteLater();
                room->useCard(CardUseStruct(snatch, use.from, p), true);
            }
        }
        return false;
    }
};

class SidaoTargetMod : public TargetModSkill
{
public:
    SidaoTargetMod() : TargetModSkill("#sidao-target")
    {
        frequency = NotFrequent;
        pattern = "Snatch";
    }

    int getDistanceLimit(const Player *, const Card *card, const Player *) const
    {
        if (card->getSkillName() == "sidao")
            return 1000;
        return 0;
    }
};

class Lulve : public PhaseChangeSkill
{
public:
    Lulve() : PhaseChangeSkill("lulve")
    {
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Play) return false;
        int num = player->getHandcardNum();
        QList<ServerPlayer *> targets;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->isKongcheng() || p->getHandcardNum() >= num) continue;
            targets << p;
        }
        if (targets.isEmpty()) return false;

        ServerPlayer *target = room->askForPlayerChosen(player, targets, objectName(), "@lulve-invoke", true, true);
        if (!target) return false;
        room->broadcastSkillInvoke(this);

        if (target->isDead()) return false;
        QStringList choices;
        if (!target->isKongcheng())
            choices << "give=" + player->objectName();
        choices << "fanmian=" + player->objectName();

        QString choice = room->askForChoice(target, objectName(), choices.join("+"), QVariant::fromValue(player));

        if (choice.startsWith("give")) {
            room->giveCard(target, player, target->handCards(), objectName(), false);
            if (player->isAlive())
                player->turnOver();
        } else {
            target->turnOver();
            if (target->isDead() || player->isDead()) return false;
            Slash *slash = new Slash(Card::NoSuit, 0);
            slash->setSkillName("_lulve");
            slash->deleteLater();
            if (!target->canSlash(player, slash, false)) return false;
            room->setCardFlag(slash, "YUANBEN");
            room->useCard(CardUseStruct(slash, target, player));
        }
        return false;
    }
};

class Zhuixi : public TriggerSkill
{
public:
    Zhuixi() : TriggerSkill("zhuixi")
    {
        events << DamageCaused;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (damage.to->isDead()) return false;

        bool from = damage.from->faceUp();
        bool to = damage.to->faceUp();
        if (from == to) return false;

        QList<ServerPlayer *> players;
        if (damage.from->hasSkill(this))
            players << damage.from;
        if (damage.to->hasSkill(this))
            players << damage.to;
        room->sortByActionOrder(players);

        foreach (ServerPlayer *p, players) {
            room->sendCompulsoryTriggerLog(p, this);
            ++damage.damage;
        }
        data = QVariant::fromValue(damage);
        return false;
    }
};

class XiaoxiNF : public PhaseChangeSkill
{
public:
    XiaoxiNF() : PhaseChangeSkill("xiaoxinf")
    {
        frequency = Compulsory;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Play || player->getMaxHp() <= 1) return false;

        room->sendCompulsoryTriggerLog(player, this);

        QStringList choices;
        choices << "lose=1";
        if (player->getMaxHp() > 1)
            choices << "lose=2";
        QString choice = room->askForChoice(player, objectName(), choices.join("+"));

        int num = choice.split("=").last().toInt();
        if (num <= 0) return false;
        room->loseMaxHp(player, num, objectName());
        if (player->isDead()) return false;

        choices.clear();

        Slash *slash = new Slash(Card::NoSuit, 0);
        slash->setSkillName("_xiaoxinf");
        slash->deleteLater();

        bool obtain = false, _slash = false;

        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            if (!player->inMyAttackRange(p)) continue;
            if (!p->isNude() && !obtain)
                obtain = true;
            if (player->canSlash(p, slash, true) && !_slash)
                _slash = true;
            if (obtain && _slash) break;
        }

        if (obtain)
            choices << "obtain=" + QString::number(num);
        if (_slash)
            choices << "slash=" + QString::number(num);
        if (choices.isEmpty()) return false;

        choice = room->askForChoice(player, objectName(), choices.join("+"));

        QList<ServerPlayer *> targets;
        if (choice.startsWith("obtain")) {
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (!player->inMyAttackRange(p) || p->isNude()) continue;
                targets << p;
            }
            if (targets.isEmpty()) return false;

            ServerPlayer *t = room->askForPlayerChosen(player, targets, objectName(), "@xiaoxinf-obtain");

            QList<int> cards;

            for (int i = 0; i < num; ++i) {
                if (t->getCardCount()<=i) break;
                int id = room->askForCardChosen(player, t, "he", objectName(), false, Card::MethodNone, cards);
				if(id<0) break;
                cards << id;
            }

            if (cards.isEmpty()) return false;
            DummyCard dummy(cards);
            room->obtainCard(player, &dummy, false);
        } else {
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (!player->inMyAttackRange(p) || !player->canSlash(p, slash, true)) continue;
                targets << p;
            }
            if (targets.isEmpty()) return false;

            ServerPlayer *t = room->askForPlayerChosen(player, targets, "xiaoxinf_slash", "@xiaoxinf-slash");

            for (int i = 0; i < num; ++i) {
                if (player->isDead() || t->isDead() || !player->canSlash(t, slash, true)) break;
                room->useCard(CardUseStruct(slash, player, t));
            }
        }
        return false;
    }
};

class Xiongrao : public PhaseChangeSkill
{
public:
    Xiongrao() : PhaseChangeSkill("xiongrao")
    {
        frequency = Limited;
        limit_mark = "@xiongraoMark";
        waked_skills = "#xiongrao,#xiongrao-invalidity";
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Start || player->getMark("@xiongraoMark") <= 0) return false;
        if (!player->askForSkillInvoke(this)) return false;
        player->peiyin(this);
        room->doSuperLightbox(player, "xiongrao");
        room->removePlayerMark(player, "@xiongraoMark");

        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            room->addPlayerMark(p, "xiongrao_debuff");
            foreach(ServerPlayer *pl, room->getAllPlayers())
                room->filterCards(pl, pl->getCards("he"), true);
            JsonArray args;
            args << QSanProtocol::S_GAME_EVENT_UPDATE_SKILL;
            room->doBroadcastNotify(QSanProtocol::S_COMMAND_LOG_EVENT, args);
        }

        int num = 7 - player->getMaxHp();
        if (num > 0) {
            room->gainMaxHp(player, num, objectName());
            player->drawCards(num, objectName());
        }
        return false;
    }
};

class XiongraoClear : public TriggerSkill
{
public:
    XiongraoClear() : TriggerSkill("#xiongrao")
    {
        events << EventPhaseChanging << Death;
        frequency = Limited;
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
            if (change.to != Player::NotActive)
                return false;
        } else if (triggerEvent == Death) {
            DeathStruct death = data.value<DeathStruct>();
            if (death.who != target || target != room->getCurrent())
                return false;
        }
        foreach (ServerPlayer *player, room->getAllPlayers(true)) {
            if (player->getMark("xiongrao_debuff") == 0) continue;
            room->setPlayerMark(player, "xiongrao_debuff", 0);

            foreach(ServerPlayer *p, room->getAllPlayers())
                room->filterCards(p, p->getCards("he"), false);
            JsonArray args;
            args << QSanProtocol::S_GAME_EVENT_UPDATE_SKILL;
            room->doBroadcastNotify(QSanProtocol::S_COMMAND_LOG_EVENT, args);
        }
        return false;
    }
};

class XiongraoInvalidity : public InvaliditySkill
{
public:
    XiongraoInvalidity() : InvaliditySkill("#xiongrao-invalidity")
    {
        frequency = Limited;
    }

    bool isSkillValid(const Player *player, const Skill *skill) const
    {
        return player->getMark("xiongrao_debuff")<1 || skill->getFrequency(player) == Skill::Compulsory
			|| skill->getFrequency(player) == Skill::Wake || skill->isLimitedSkill() || skill->isAttachedLordSkill();
    }
};

class Langmie : public TriggerSkill
{
public:
    Langmie() : TriggerSkill("langmie")
    {
        events << EventPhaseEnd << EventPhaseStart;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseEnd) {
            if (player->getPhase() != Player::Play) return false;
            bool can_trigger = false;
            for (int i = 0; i < S_CARD_TYPE_LENGTH; i++) {
                if (i == 0) continue;
                if (player->getMark("langmie_" + QString::number(i) + "-PlayClear") >= 2) {
                    can_trigger = true;
                    break;
                }
            }
            if (!can_trigger) return false;
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (p->isDead() || !p->hasSkill(this)) continue;
                if (!p->askForSkillInvoke(this, "draw")) continue;
                room->broadcastSkillInvoke(this);
                p->drawCards(1, objectName());
            }
        } else {
            if (player->getPhase() != Player::Finish) return false;
            if (player->getMark("damage_point_round") < 2) return false;
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (player->isDead()) return false;
                if (p->isDead() || !p->hasSkill(this) || !p->canDiscard(p, "he")) continue;
                if (!room->askForCard(p, "..", "@langmie-dis:" + player->objectName(), data, objectName())) continue;
                room->broadcastSkillInvoke(this);
                room->damage(DamageStruct("langmie", p, player));
            }
        }
        return false;
    }
};

class SecondLangmie : public PhaseChangeSkill
{
public:
    SecondLangmie() : PhaseChangeSkill("secondlangmie")
    {
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->getPhase() == Player::Finish;
    }

    QStringList Choices(ServerPlayer *player) const
    {
        QStringList choices;
        for (int i = 1; i < S_CARD_TYPE_LENGTH; i++) {
            if (player->getMark("secondlangmie_" + QString::number(i) + "-Clear") >= 2) {
                choices << "draw";
                break;
            }
        }
        if (player->getMark("damage_point_round") >= 2)
            choices << "damage=" + player->objectName();
        return choices;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->isDead() || !p->hasSkill(this) || !p->canDiscard(p, "he")) continue;
            QStringList choices = Choices(player);
            if (choices.isEmpty()) continue;
			QString prompt = "@secondlangmie:";
            if (choices.length() == 1) {
                if (choices.first() == "draw")
                    prompt = "@secondlangmie-draw:";
                else
                    prompt = "@secondlangmie-damage:";
            }
			if (room->askForCard(p, "..", prompt + player->objectName(), QVariant::fromValue(player), objectName())){
				room->broadcastSkillInvoke(this);
                QString choice = room->askForChoice(p, objectName(), choices.join("+"), QVariant::fromValue(player));
                if (choice == "draw")
                    p->drawCards(2, objectName());
                else
                    room->damage(DamageStruct(objectName(), p, player));
            }
        }
        return false;
    }
};

class Kangge : public TriggerSkill
{
public:
    Kangge() : TriggerSkill("kangge")
    {
        events << EventPhaseStart << TurnStart << CardsMoveOneTime << Dying << Death;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == TurnStart) {
            if (!player->faceUp()) return false;
            if (player->getMark("kanggeRound-Keep") >= 2) return false;
            room->addPlayerMark(player, "kanggeRound-Keep");
        } else if (event == EventPhaseStart) {
            if (player->getMark("kanggeRound-Keep") != 1 || player->getPhase() != Player::RoundStart) return false;
            ServerPlayer *target = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@kangge-target", false, true);
            room->broadcastSkillInvoke(this);
            room->setPlayerMark(target, "&kangge+#" + player->objectName(), 1);
        } else if (event == Dying) {
            if (player->getMark("kangge_lun") > 0) return false;
            DyingStruct dying = data.value<DyingStruct>();
            if (dying.who->getMark("&kangge+#" + player->objectName()) <= 0) return false;
            if (!player->askForSkillInvoke(this, dying.who)) return false;
            room->broadcastSkillInvoke(this);
            room->addPlayerMark(player, "kangge_lun");
            int recover_num = qMin(1 - dying.who->getHp(), dying.who->getMaxHp() - dying.who->getHp());
            room->recover(dying.who, RecoverStruct(player, NULL, recover_num, "kangge"));
        } else if (event == Death) {
            DeathStruct death = data.value<DeathStruct>();
            if (death.who->getMark("&kangge+#" + player->objectName()) <= 0) return false;
            room->sendCompulsoryTriggerLog(player, this);
            player->throwAllHandCardsAndEquips();
            room->loseHp(HpLostStruct(player, 1, objectName(), player));
        } else {
            if (!room->hasCurrent() || player->getMark("kangge-Clear") > 0) return false;
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (!move.to || move.to->getMark("&kangge+#" + player->objectName()) <= 0 || move.to->hasFlag("CurrentPlayer")) return false;
            if (!move.from_places.contains(Player::DrawPile) || move.reason.m_reason != CardMoveReason::S_REASON_DRAW) return false;
            int num = 0;
            for (int i = 0; i < move.card_ids.length(); i++) {
                if (move.from_places.at(i) == Player::DrawPile)
                    num++;
            }
            num = qMin(num, 3);
            if (num <= 0) return false;
            room->sendCompulsoryTriggerLog(player, this);
            room->addPlayerMark(player, "kangge-Clear");
            player->drawCards(num, objectName());
        }
        return false;
    }
};

class Jielie : public TriggerSkill
{
public:
    Jielie() : TriggerSkill("jielie")
    {
        events << DamageInflicted;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (!damage.from || damage.from == player || damage.from->getMark("&kangge+#" + player->objectName()) > 0) return false;
        if (damage.damage <= 0) return false;
        player->tag["jielie_damage_data"] = data;
        bool invoke = player->askForSkillInvoke(this, "jielie:" + QString::number(damage.damage));
        player->tag.remove("jielie_damage_data");
        if (!invoke) return false;
        room->broadcastSkillInvoke(this);
        Card::Suit suit = room->askForSuit(player, objectName());
        LogMessage log;
        log.type = "#ChooseSuit";
        log.from = player;
        log.arg = Card::Suit2String(suit);
        room->sendLog(log);
        room->loseHp(HpLostStruct(player, damage.damage, objectName(), player));
        if (player->isDead()) return true;
        QList<int> list, get;
        foreach (int id, room->getDiscardPile()) {
            const Card *card = Sanguosha->getCard(id);
            if (card->getSuit() != suit) continue;
            list << id;
        }
        for (int i = 0; i < damage.damage; i++) {
            if (list.isEmpty()) break;
            int id = list.at(qrand() % list.length());
            list.removeOne(id);
            get << id;
        }
        if (get.isEmpty()) return true;
        DummyCard _get(get);
        room->obtainCard(player, &_get);
        return true;
    }
};

HeqiaCard::HeqiaCard()
{
    will_throw = false;
    handling_method = Card::MethodNone;
}

bool HeqiaCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    if (!targets.isEmpty() || to_select == Self) return false;
    if (subcards.isEmpty())
        return !to_select->isKongcheng();
    return true;
}

void HeqiaCard::onEffect(CardEffectStruct &effect) const
{
    ServerPlayer *from = effect.from, *to = effect.to, *geter = NULL;
    Room *room = from->getRoom();

    int num = subcardsLength();

    if (subcards.isEmpty()) {
        if (to->isNude()) return;
        const Card *card = room->askForExchange(to, "heqia", 99999, 1, true, "@heqia-give:" + from->objectName());
        geter = from;
        num = card->subcardsLength();
        room->giveCard(to, from, card, "heqia");
    } else {
        geter = to;
        room->giveCard(from, to, this, "heqia");
    }
    if (!geter || geter->isDead() || geter->isKongcheng() || num <= 0) return;

    QList<int> cards = room->getAvailableCardList(geter, "basic", "heqia");
    room->fillAG(cards, geter);
    int id = room->askForAG(geter, cards, true, "heqia");
    room->clearAG(geter);
    if (id < 0) return;

    const Card *card = Sanguosha->getEngineCard(id);
    QString name = card->objectName();

    int extra = qMax(num - 1, 0);
    if (card->targetFixed())
        num = num - 1;

    room->setPlayerMark(geter, "heqia_get_card", num);
    room->setPlayerProperty(geter, "heqia_card_name", name);
    QString prompt = "@heqia2:" + name + "::" + QString::number(extra);
    room->askForUseCard(geter, "@@heqia2", prompt, 2, Card::MethodUse, false);
    room->setPlayerMark(geter, "heqia_get_card", 0);
}

HeqiaUseCard::HeqiaUseCard()
{
    will_throw = false;
    handling_method = Card::MethodUse;
    m_skillName = "heqia";
    mute = true;
}

bool HeqiaUseCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    QString name = Self->property("heqia_card_name").toString();
    if (name.isEmpty()) return false;
    Card *card = Sanguosha->cloneCard(name);
    card->setSkillName("_heqia");
    card->addSubcard(this);
    card->deleteLater();
    int mark = Self->getMark("heqia_get_card");
    if (mark <= 0 && card->targetFixed())
        return to_select == Self && !Self->isProhibited(Self, card);
    return targets.length() < mark
		&& card->targetFilter(targets, to_select, Self);
}

bool HeqiaUseCard::targetsFeasible(const QList<const Player *> &targets, const Player *Self) const
{
    QString name = Self->property("heqia_card_name").toString();
    if (name.isEmpty()) return false;
    Card *card = Sanguosha->cloneCard(name);
    card->setSkillName("_heqia");
    card->addSubcard(this);
    card->deleteLater();
    return card->targetFixed()||!targets.isEmpty();
}

void HeqiaUseCard::onUse(Room *room, CardUseStruct &use) const
{
    QString name = use.from->property("heqia_card_name").toString();
    if (name.isEmpty()) return;
    Card *card = Sanguosha->cloneCard(name);
    card->setSkillName("_heqia");
    card->addSubcard(this);
    card->deleteLater();
	use.card = card;
	if(card->targetFixed()&&!use.to.contains(use.from))
		use.to.append(use.from);
    if (card->isAvailable(use.from))
		room->useCard(use, false);
}

class HeqiaVS : public ViewAsSkill
{
public:
    HeqiaVS() : ViewAsSkill("heqia")
    {
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        if (Sanguosha->getCurrentCardUsePattern().endsWith("1"))
            return true;

        QString name = Self->property("heqia_card_name").toString();
        if (name.isEmpty()) return false;
        Card *card = Sanguosha->cloneCard(name);
        card->addSubcard(to_select);
        card->setSkillName("_heqia");
        card->deleteLater();
        return selected.isEmpty() && card->isAvailable(Self);
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (Sanguosha->getCurrentCardUsePattern().endsWith("1")) {
            HeqiaCard *c = new HeqiaCard;
            if (!cards.isEmpty())
                c->addSubcards(cards);
            return c;
        } else {
            if (cards.isEmpty()) return NULL;
            HeqiaUseCard *c = new HeqiaUseCard;
            c->addSubcards(cards);
            return c;
        }
        return NULL;
    }

    bool isEnabledAtPlay(const Player *) const
    {
        return false;
    }

    bool isEnabledAtResponse(const Player *, const QString &pattern) const
    {
        return pattern.startsWith("@@heqia");
    }
};

class Heqia : public PhaseChangeSkill
{
public:
    Heqia() : PhaseChangeSkill("heqia")
    {
        view_as_skill = new HeqiaVS;
    }

    /*QDialog *getDialog() const
    {
        //if (Sanguosha->getCurrentCardUsePattern() == "@@heqia1") return NULL;
        return GuhuoDialog::getInstance("heqia", true, false, false);
    }*/

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Play) return false;
        room->askForUseCard(player, "@@heqia1", "@heqia1", 1, Card::MethodNone);
        return false;
    }
};

class HeqiaTargetMod : public TargetModSkill
{
public:
    HeqiaTargetMod() : TargetModSkill("#heqia")
    {
        frequency = NotFrequent;
        pattern = "^SkillCard";
    }

    int getDistanceLimit(const Player *, const Card *card, const Player *) const
    {
        if (card->getSkillName() == "heqia")
            return 1000;
        return 0;
    }

    int getExtraTargetNum(const Player *from, const Card *card) const
    {
        if (card->getSkillName() == "heqia"){
			int mark = from->getMark("heqia_get_card");
            return qMax(0, mark--);
		}
        return 0;
    }
};

class Yinyi : public TriggerSkill
{
public:
    Yinyi() : TriggerSkill("yinyi")
    {
        events << DamageInflicted;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!room->hasCurrent() || player->getMark("yinyi-Clear") > 0) return false;
        DamageStruct damage = data.value<DamageStruct>();
        if (!damage.from || damage.from == player || damage.nature != DamageStruct::Normal) return false;
        if (damage.from->getHandcardNum() == player->getHandcardNum()
			|| damage.from->getHp() == player->getHp()) return false;

        room->addPlayerMark(player, "yinyi-Clear");
        LogMessage log;
        log.type = "#RenshiPrevent";
        log.from = player;
        log.arg = objectName();
        log.to << damage.from;
        log.arg2 = QString::number(damage.damage);
        room->sendLog(log);
        room->notifySkillInvoked(player, objectName());
        room->broadcastSkillInvoke(this);
        return true;
    }
};

class Tianze : public TriggerSkill
{
public:
    Tianze() : TriggerSkill("tianze")
    {
        events << FinishJudge << CardFinished;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == FinishJudge) {
            JudgeStruct *judge = data.value<JudgeStruct *>();
            if (!judge->card->isBlack()) return false;
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (p->isDead() || !p->hasSkill(this)) continue;
                room->sendCompulsoryTriggerLog(p, this);
                p->drawCards(1, objectName());
            }
        } else {
            if (player->getPhase() != Player::Play) return false;
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card->isBlack() || use.card->isKindOf("SkillCard") || !use.m_isHandcard) return false;
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (player->isDead()) return false;
                if (p->isDead() || !p->hasSkill(this) || p->getMark("tianze-Clear") > 0) continue;
                if (!p->canDiscard(p, "he")) continue;
                const Card *card = room->askForCard(p, ".|black", "@tianze-discard:" + player->objectName(), data, objectName());
                if (!card) continue;
				p->peiyin(this);
                room->addPlayerMark(p, "tianze-Clear");
                room->damage(DamageStruct("tianze", p, player));
            }
        }
        return false;
    }
};

class Difa : public TriggerSkill
{
public:
    Difa() : TriggerSkill("difa")
    {
        events << CardsMoveOneTime;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!player->hasFlag("CurrentPlayer") || player->getMark("difa-Clear") > 0) return false;
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (move.to != player || !move.from_places.contains(Player::DrawPile) || move.to_place != Player::PlaceHand) return false;

        QStringList ids;
        for (int i = 0; i < move.card_ids.length(); i++) {
            int id = move.card_ids.at(i);
            if (player->handCards().contains(id) && player->canDiscard(player, id)) {
                if (move.from_places.at(i) == Player::DrawPile && Sanguosha->getCard(id)->isRed())
                    ids << QString::number(id);
            }
        }
        if (ids.isEmpty()) return false;

		if(room->askForCard(player, ids.join(","), "@difa", data, objectName())){
			player->peiyin(this);
			room->addPlayerMark(player, "difa-Clear");
			QList<int> tricks;
			foreach (int id, room->getDrawPile() + room->getDiscardPile()) {
				if (Sanguosha->getCard(id)->isKindOf("TrickCard"))
					tricks << id;
			}
			if (tricks.isEmpty()) return false;
			room->fillAG(tricks, player);
			int trick = room->askForAG(player, tricks, false, "difa");
			room->clearAG(player);
			room->obtainCard(player, trick, true);
		}
        return false;
    }
};

class Chaofeng : public TriggerSkill
{
public:
    Chaofeng(const QString &chaofeng) : TriggerSkill(chaofeng), chaofeng(chaofeng)
    {
        events << DamageCaused;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->getPhase() != Player::Play || player->getMark(chaofeng + "_used-PlayClear") > 0) return false;
        if (!player->canDiscard(player, "h")) return false;
        const Card *card = room->askForCard(player, ".|.|.|hand", "@" + chaofeng + "-discard", data, objectName());
        if (!card) return false;
        room->broadcastSkillInvoke(this);
        room->addPlayerMark(player, chaofeng + "_used-PlayClear");

        int x = 1;
        DamageStruct damage = data.value<DamageStruct>();

        if (!damage.card) {
            player->drawCards(x, objectName());
            return false;
        }

        if (chaofeng == "chaofeng") {
            if (damage.card->getSuit() == card->getSuit())
                x++;
            player->drawCards(x, objectName());
            if (damage.card->getNumber() == card->getNumber()) {
                damage.damage++;
                data = QVariant::fromValue(damage);
            }
        } else if (chaofeng == "secondchaofeng") {
            if (damage.card->sameColorWith(card))
                x++;
            player->drawCards(x, objectName());
            if (damage.card->getTypeId() == card->getTypeId()) {
                damage.damage++;
                data = QVariant::fromValue(damage);
            }

        }
        return false;
    }
private:
    QString chaofeng;
};

class Chuanshu : public PhaseChangeSkill
{
public:
    Chuanshu(const QString &chuanshu) : PhaseChangeSkill(chuanshu), chuanshu(chuanshu)
    {
        frequency = Limited;
        limit_mark = "@" + chuanshu + "Mark";
        waked_skills = "longdan,congjian,chuanyun";
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Start || player->getMark(limit_mark) <= 0) return false;
        if (chuanshu == "chuanshu" && !player->isLowestHpPlayer()) return false;
        if (chuanshu == "secondchuanshu" && !player->isWounded()) return false;

        ServerPlayer *t = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@chuanshu-invoke", true, true);
        if (!t) return false;

        room->broadcastSkillInvoke(this);
        room->removePlayerMark(player, limit_mark);
        room->doSuperLightbox(player, chuanshu);

        room->acquireSkill(t, chuanshu == "chuanshu" ? "chaofeng" : "secondchaofeng");
        if (chuanshu == "chuanshu")
            room->loseMaxHp(player, 1, objectName());
        room->handleAcquireDetachSkills(player, "longdan|congjian|chuanyun");
        return false;
    }
private:
    QString chuanshu;
};

class ChuanshuDeath : public TriggerSkill
{
public:
    ChuanshuDeath(const QString &chuanshu) : TriggerSkill("#" + chuanshu), chuanshu(chuanshu)
    {
        events << Death;
        frequency = Limited;
        limit_mark = "@" + chuanshu + "Mark";
        waked_skills = "longdan,congjian,chuanyun";
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->hasSkill(chuanshu) && target->getMark(limit_mark) > 0;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DeathStruct death = data.value<DeathStruct>();
        if (death.who != player) return false;
        ServerPlayer *t = room->askForPlayerChosen(player, room->getOtherPlayers(player), chuanshu, "@chuanshu-invoke", true, true);
        if (!t) return false;

        room->broadcastSkillInvoke(chuanshu);
        room->removePlayerMark(player, limit_mark);
        room->doSuperLightbox(player, chuanshu);

        room->acquireSkill(t, chuanshu == "chuanshu" ? "chaofeng" : "secondchaofeng");
        if (chuanshu == "chuanshu")
            room->loseMaxHp(player, 1, chuanshu);
        room->handleAcquireDetachSkills(player, "longdan|congjian|chuanyun");
        return false;
    }
private:
    QString chuanshu;
};

class Chuanyun : public TriggerSkill
{
public:
    Chuanyun() : TriggerSkill("chuanyun")
    {
        events << TargetSpecified;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("Slash")) return false;
        foreach (ServerPlayer *p, use.to.toSet()) {
            if (player->isDead()) return false;
            if (!p->canDiscard(p, "e")) continue;
            if (!player->askForSkillInvoke(this, p)) continue;
            room->broadcastSkillInvoke(this);

            QList<int> equips = p->getEquipsId();
            foreach (int id, equips) {
                if (!p->canDiscard(p, id))
                    equips.removeOne(id);
            }
            if (equips.isEmpty()) continue;

            int equip = equips.at(qrand() % equips.length());
            room->throwCard(equip, objectName(), p);
        }
        return false;
    }
};

class Chongyi : public TriggerSkill
{
public:
    Chongyi() : TriggerSkill("chongyi")
    {
        events << CardUsed << EventPhaseEnd;
        waked_skills = "#chongyi";
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive() && target->getPhase() == Player::Play;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == CardUsed) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->getTypeId()<1) return false;
			player->addMark("chongyi-PlayClear");
			player->tag["chongyiCard"] = QVariant::fromValue(use.card);
            if (!use.card->isKindOf("Slash")||player->getMark("chongyi-PlayClear")>1) return false;

            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (p->isDead() || !p->hasSkill(this)) continue;
                if (!p->askForSkillInvoke(this, "slash:" + player->objectName())) continue;
                p->peiyin(this);
                player->drawCards(2, objectName());
                room->addPlayerMark(player, "chongyiSlash-PlayClear");
            }
        } else {
            const Card *c = player->tag["chongyiCard"].value<const Card*>();
			if (!c||!c->isKindOf("Slash")) return false;
			player->tag.remove("chongyiCard");

            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (p->isDead() || !p->hasSkill(this)) continue;
                if (!p->askForSkillInvoke(this, "maxcards:" + player->objectName())) continue;
                p->peiyin(this);
                room->addMaxCards(player, 1);
            }
        }
        return false;
    }
};

class ChongyiTargetMod : public TargetModSkill
{
public:
    ChongyiTargetMod() : TargetModSkill("#chongyi")
    {
        frequency = NotFrequent;
    }

    int getResidueNum(const Player *from, const Card *, const Player *) const
    {
        if (from->getPhase() == Player::Play)
            return from->getMark("chongyiSlash-PlayClear");
        return 0;
    }
};

class Dunxi : public TriggerSkill
{
public:
    Dunxi() : TriggerSkill("dunxi")
    {
        events << CardFinished;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isDamageCard() || use.card->isKindOf("SkillCard") || use.card->isKindOf("DelayedTrick")) return false;
        QList<ServerPlayer *> targets = use.to;
        foreach (ServerPlayer *p, targets) {
            if (p->isDead() || p == player)
                targets.removeOne(p);
        }
        ServerPlayer *t = room->askForPlayerChosen(player, targets, objectName(), "@dunxi-target", true, true);
        if (!t) return false;
        player->peiyin(this);
        t->gainMark("&bxdxdun");
        return false;
    }
};

class DunxiEffect : public TriggerSkill
{
public:
    DunxiEffect() : TriggerSkill("#dunxi")
    {
        events << TargetSpecifying;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->getMark("&bxdxdun") > 0;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("BasicCard") && !use.card->isKindOf("TrickCard")) return false;
        if (use.to.length() != 1) return false;

        player->loseMark("&bxdxdun");

        LogMessage log;
        log.arg = "dunxi";
        log.arg2 = use.card->objectName();
        log.from = player;

        QList<ServerPlayer *> targets = room->getCardTargets(player, use.card);

        if (targets.isEmpty()) {
            log.type = "#DunxiNoTarget";
            room->sendLog(log);
            use.to.clear();
            data = QVariant::fromValue(use);
            return false;
        }

        ServerPlayer *old = use.to.first();
        ServerPlayer *neww = targets.at(qrand() % targets.length());
        room->doAnimate(1, player->objectName(), neww->objectName());

        log.type = "#DunxiTarget";
        log.to << neww;
        room->sendLog(log);
        use.to.clear();
        use.to << neww;
        data = QVariant::fromValue(use);

        if (use.card->isKindOf("Collateral")) {/*
            QList<ServerPlayer *> victims;
            foreach (ServerPlayer *p, room->getOtherPlayers(neww)) {
                if (neww->canSlash(p))
                    victims << p;
            }
            ServerPlayer *victim = victims.at(qrand() % victims.length());

            log.type = "#DunxiTarget2";
            log.arg = use.card->objectName();
            log.arg2 = "slash";
            log.to.clear();
            log.to << victim;
            room->sendLog(log);

            room->doAnimate(1, neww->objectName(), victim->objectName());
            neww->tag["collateralVictim"] = QVariant::fromValue((victim));*/
			neww->tag["collateralVictim"] = old->tag["collateralVictim"];
        }

        if (old == neww) {
            player->loseAllMarks("&bxdxdun");
            room->loseHp(HpLostStruct(player, 1, "dunxi", player));
            player->endPlayPhase();
        }
        return false;
    }
};

class Piaoping : public TriggerSkill
{
public:
    Piaoping() : TriggerSkill("piaoping")
    {
        events << CardUsed << CardResponded;
        frequency = Compulsory;
        change_skill = true;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!room->hasCurrent() || player->getMark("piaoping_wuxiao-Clear") > 0) return false;

        const Card *card = NULL;
        if (event == CardUsed)
            card = data.value<CardUseStruct>().card;
        else {
            CardResponseStruct res = data.value<CardResponseStruct>();
            if (!res.m_isUse) return false;
            card = res.m_card;
        }

        if (!card || card->isKindOf("SkillCard")) return false;

        room->sendCompulsoryTriggerLog(player, this);
        room->addPlayerMark(player, "&piaoping_trigger-Clear");

        int x = player->getMark("&piaoping_trigger-Clear");
        x = qMin(x, player->getHp());
        if (x <= 0) return false;

        int n = player->getChangeSkillState(objectName());
        if (n <= 1) {
            room->setChangeSkillState(player, objectName(), 2);
            player->drawCards(x, objectName());
        } else if (n >= 2) {
            room->setChangeSkillState(player, objectName(), 1);
            room->askForDiscard(player, objectName(), x, x, false, true);
        }
        return false;
    }
};

TuoxianCard::TuoxianCard()
{
    mute = true;
    target_fixed = true;
}

void TuoxianCard::onUse(Room *room, CardUseStruct &use) const
{
    CardMoveReason reason(CardMoveReason::S_REASON_THROW, use.from->objectName(), "tuoxian", "");
    room->throwCard(this, reason, use.from);
}

class TuoxianVS : public ViewAsSkill
{
public:
    TuoxianVS() : ViewAsSkill("tuoxian")
    {
        expand_pile = "#tuoxian";
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        return !Self->isJilei(to_select) && selected.length() < Self->getMark("tuoxian_discard");
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (cards.length() != Self->getMark("tuoxian_discard")) return NULL;
        TuoxianCard *c = new TuoxianCard;
        c->addSubcards(cards);
        return c;
    }

    bool isEnabledAtPlay(const Player *) const
    {
        return false;
    }

    bool isEnabledAtResponse(const Player *, const QString &pattern) const
    {
        return pattern == "@@tuoxian";
    }
};

class Tuoxian : public TriggerSkill
{
public:
    Tuoxian() : TriggerSkill("tuoxian")
    {
        events << BeforeCardsMove;
        view_as_skill = new TuoxianVS;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->getMark("&tuoxian_num") <= 0) return false;
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if ((move.reason.m_reason & CardMoveReason::S_MASK_BASIC_REASON) == CardMoveReason::S_REASON_DISCARD) {
            if (move.reason.m_skillName != "piaoping") return false;

            room->fillAG(move.card_ids, player);
            ServerPlayer *t = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@tuoxian-target", true, true);
            room->clearAG(player);
            if (!t) return false;
            player->peiyin(this);

            room->removePlayerMark(player, "&tuoxian_num");
            int x = move.card_ids.length();
            room->giveCard(player, t, move.card_ids, objectName());
            move.card_ids.clear();
            data = QVariant::fromValue(move);

            if (t->isDead()) return false;

            QList<int> judge_ids = t->getJudgingAreaID();

            try {
                room->setPlayerMark(t, "tuoxian_discard", x);
                if (!judge_ids.isEmpty())
                    room->notifyMoveToPile(t, judge_ids, objectName(), Player::PlaceDelayedTrick, true);
                const Card *c = room->askForUseCard(t, "@@tuoxian", QString("@tuoxian:%1::%2").arg(player->objectName()).arg(x),
                                -1, Card::MethodDiscard);
                if (!judge_ids.isEmpty())
                    room->notifyMoveToPile(t, judge_ids, objectName(), Player::PlaceDelayedTrick, false);

                if (!c) {
                    LogMessage log;
                    log.type = "#TuoxianWuxiao";
                    log.from = player;
                    log.arg = "piaoping";
                    room->sendLog(log);
                    if (room->hasCurrent())
                        room->addPlayerMark(player, "piaoping_wuxiao-Clear");
                }
            } catch (TriggerEvent triggerEvent) {
                if (triggerEvent == TurnBroken || triggerEvent == StageChange) {
                    if (!judge_ids.isEmpty())
                        room->notifyMoveToPile(t, judge_ids, objectName(), Player::PlaceDelayedTrick, false);
                }
                throw triggerEvent;
            }
        }
        return false;
    }
};

class Zhuili : public TriggerSkill
{
public:
    Zhuili() : TriggerSkill("zhuili")
    {
        events << TargetConfirming;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isBlack() || use.card->isKindOf("SkillCard") || use.from == player || !use.from || !use.to.contains(player)
			|| !player->hasSkill("piaoping", true) || player->getMark("zhuili_wuxiao-Clear") > 0) return false;
        int x = player->getChangeSkillState("piaoping");
		player->peiyin(this);
        room->notifySkillInvoked(player, objectName());
		LogMessage log;
		log.from = player;
		log.arg = objectName();
        if (x <= 1) {
            room->addPlayerMark(player, "&tuoxian_num");
            if (room->hasCurrent()) {
                log.type = "#ZhuiliOne";
                log.arg2 = "tuoxian";
                room->sendLog(log);
                room->addPlayerMark(player, "zhuili_wuxiao-Clear");
            }
        } else {
            log.type = "#ZhuiliTwo";
            log.arg2 = "piaoping";
            room->sendLog(log);
            room->setChangeSkillState(player, "piaoping", 1);
        }
        return false;
    }
};

LibangCard::LibangCard()
{
}

bool LibangCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.length() < 2 && !to_select->isNude() && to_select != Self;
}

bool LibangCard::targetsFeasible(const QList<const Player *> &targets, const Player *) const
{
    return targets.length() == 2;
}

void LibangCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const
{
    QList<const Card *> gets;
    foreach (ServerPlayer *p, targets) {
        if (source->isDead()) return;
        if (p->isNude()) continue;
        int id = room->askForCardChosen(source, p, "he", "libang");
        room->obtainCard(source, id, false);

        gets << Sanguosha->getCard(id);

        if (source->isAlive() && source->hasCard(id))
            room->showCard(source, id);
    }

    if (source->isDead()) return;

    JudgeStruct judge;
    judge.pattern = ".";
    judge.reason = "libang";
    judge.who = source;
    judge.play_animation = false;
    room->judge(judge);

    if (source->isDead()) return;

    int same = 0;
    foreach (const Card *c, gets) {
        if (c->getColorString() == judge.card->getColorString())
            same++;
    }

    if (same == 0) {
        if (source->getCardCount() < 2) {
            room->loseHp(HpLostStruct(source, 1, "libang", source));
            return;
        }

        QList<ServerPlayer *> new_targets;
        foreach (ServerPlayer *p, targets) {
            if (p->isAlive())
                new_targets << p;
        }
        if (new_targets.isEmpty()) {
            room->loseHp(HpLostStruct(source, 1, "libang", source));
            return;
        }

        int n = 0;
        ServerPlayer *to;
        QList<int> card_ids = source->handCards() + source->getEquipsId(), give;
        while (n < 2) {
            if (card_ids.isEmpty()) break;
            CardsMoveStruct move = room->askForYijiStruct(source, card_ids, "libang", false, false,
				n == 0, 2 - n, new_targets, CardMoveReason(), "@libang-give", false, false);
            if (move.card_ids.isEmpty() || !move.to)
                break;
            n+= move.card_ids.length();
            new_targets.clear();
            to = (ServerPlayer *)move.to;
            new_targets << to;
            foreach (int id, move.card_ids) {
                card_ids.removeOne(id);
                give << id;
            }
        }
        if (n < 2)
            room->loseHp(HpLostStruct(source, 1, "libang", source));
        else
            room->giveCard(source, to, give, "libang");
    } else {
        if (room->getCardPlace(judge.card->getEffectiveId()) == Player::DiscardPile)
            source->obtainCard(judge.card);
        if (source->isDead()) return;

        Slash *slash = new Slash(Card::NoSuit, 0);
        slash->setSkillName("_libang");
        slash->deleteLater();

        QList<ServerPlayer *> new_targets;
        foreach (ServerPlayer *p, targets) {
            if (p->isAlive() && source->canSlash(p, slash, false))
                new_targets << p;
        }
        if (new_targets.isEmpty()) return;
		room->setPlayerFlag(source, "slashTargetFix");
		foreach (ServerPlayer *p, targets)
			room->setPlayerFlag(p, "SlashAssignee");
		if (!room->askForUseCard(source, "@@libang!", "@libang")) {
			room->setPlayerFlag(source, "-slashTargetFix");
			foreach (ServerPlayer *p, targets)
				room->setPlayerFlag(p, "-SlashAssignee");
			ServerPlayer *to = new_targets.at(qrand() % new_targets.length());
			room->useCard(CardUseStruct(slash, source, to), true);
		}
    }
}

class Libang : public ViewAsSkill
{
public:
    Libang() : ViewAsSkill("libang")
    {
        response_pattern = "@@libang!";
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_PLAY)
            return selected.length() < 1 && !Self->isJilei(to_select);
        return false;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("LibangCard");
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_PLAY) {
            if (cards.isEmpty()) return NULL;
            LibangCard *c = new LibangCard;
            c->addSubcards(cards);
            return c;
        } else {
            QString pattern = Sanguosha->currentRoomState()->getCurrentCardUsePattern();
            if (pattern == "@@libang!") {
                Slash *slash = new Slash(Card::NoSuit, 0);
                slash->setSkillName("_libang");
                return slash;
            }
        }
        return NULL;
    }
};

class Wujie : public TriggerSkill
{
public:
    Wujie() : TriggerSkill("wujie")
    {
        events << CardUsed << BuryVictim;
        frequency = Compulsory;
        waked_skills = "#wujie";
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target&&target->hasSkill(this);
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if(event==BuryVictim){
			room->sendCompulsoryTriggerLog(player, this);
			player->setMark("wujieNoRewardAndPunish-Keep", 1);
			DeathStruct death = data.value<DeathStruct>();
			ServerPlayer *killer = death.damage ? death.damage->from : NULL;
			if(killer){
				LogMessage log;
				log.type = "#WujieNoRewardAndPunish";
				log.from = player;
				log.to << killer;
				log.arg = "wujie";
				room->sendLog(log);
			}
		}else{
			CardUseStruct use = data.value<CardUseStruct>();
			if (use.card->isKindOf("SkillCard") || use.card->isRed() || use.card->isBlack()) return false;
			LogMessage log;
			log.type = "#WujieNoSuit";
			log.from = player;
			log.arg = objectName();
			log.arg2 = use.card->objectName();
			room->sendLog(log);
			room->notifySkillInvoked(player, objectName());
			player->peiyin(this);
			use.m_addHistory = false;
			data = QVariant::fromValue(use);
		}
        return false;
    }
};

class WujieTargetMod : public TargetModSkill
{
public:
    WujieTargetMod() : TargetModSkill("#wujie")
    {
        pattern = "^SkillCard";
    }

    int getResidueNum(const Player *from, const Card *card, const Player *) const
    {
        if (from->hasSkill("wujie") && !card->isBlack() && !card->isRed())
            return 1;
        return 0;
    }

    int getDistanceLimit(const Player *from, const Card *card, const Player *) const
    {
        if (from->hasSkill("wujie") && !card->isBlack() && !card->isRed())
            return 1000;
        return 0;
    }
};

class Tingxian : public TriggerSkill
{
public:
    Tingxian() : TriggerSkill("tingxian")
    {
        events << TargetSpecified;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!room->hasCurrent() || player->getMark("tingxian_used-Clear") > 0) return false;

        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("Slash") || use.to.isEmpty()) return false;

        int num = player->getEquips().length();
        if (num <= 0) return false;

        if (!player->askForSkillInvoke(this, "tingxian:" + QString::number((num)))) return false;
        player->peiyin(this);
        room->addPlayerMark(player, "tingxian_used-Clear");

        num = player->getEquips().length();
        player->drawCards(num, objectName());
        if (player->isDead() || num <= 0) return false;

        LogMessage log;
        log.to = room->askForPlayersChosen(player, use.to, objectName(), 0, num, "@tingxian-target:" + QString::number(num));
        if (log.to.isEmpty()) return false;

        log.from = player;
        log.type = "#TingxianWuxiao";
        room->sendLog(log);

        foreach (ServerPlayer *p, log.to) {
            room->doAnimate(1, player->objectName(), p->objectName());
            use.nullified_list << p->objectName();
            data = QVariant::fromValue(use);
        }
        return false;
    }
};

class Benshi : public TriggerSkill
{
public:
    Benshi() : TriggerSkill("benshi")
    {
        events << CardUsed;
        frequency = Compulsory;
        waked_skills = "#benshi";
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("Slash")) return false;

        LogMessage log;
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (use.to.contains(p) || !player->inMyAttackRange(p) || !player->canSlash(p,use.card)) continue;
            room->doAnimate(1, player->objectName(), p->objectName());
            log.to << p;
        }
        if (log.to.isEmpty()) return false;

        log.type = "#BenshiExtra";
        log.from = player;
        log.arg = objectName();
        room->sendLog(log);
        room->notifySkillInvoked(player, objectName());
        player->peiyin(this);
		use.to << log.to;
		room->sortByActionOrder(use.to);
		data = QVariant::fromValue(use);
        return false;
    }
};

class BenshiRange : public AttackRangeSkill
{
public:
    BenshiRange() : AttackRangeSkill("#benshi")
    {
    }

    int getExtra(const Player *target, bool) const
    {
        if (target->hasSkill("benshi"))
            return 1;
        return 0;
    }
};

CuichuanCard::CuichuanCard()
{
}

bool CuichuanCard::targetFilter(const QList<const Player *> &targets, const Player *, const Player *) const
{
    return targets.isEmpty();
}

void CuichuanCard::onEffect(CardEffectStruct &effect) const
{
    ServerPlayer *from = effect.from, *to = effect.to;
    Room *room = from->getRoom();

    QList<int> drawpile = room->getDrawPile();
    QList<const Card *> equips;
    foreach (int id, drawpile) {
        const Card *c = Sanguosha->getCard(id);
        if (!c->isKindOf("EquipCard")) continue;
        const EquipCard *equip = qobject_cast<const EquipCard *>(c->getRealCard());
        if (!equip) continue;
        if (to->getEquip(equip->location()) || !to->hasEquipArea(equip->location())) continue;
        equips << c;
    }

    try {
        if (!equips.isEmpty()) {
            const Card *equip = equips.at(qrand() % equips.length());

            LogMessage log;
            log.type = "$ZhijianEquip";
            log.from = to;
            log.card_str = equip->toString();
            room->sendLog(log);

            room->moveCardTo(equip, NULL, to, Player::PlaceEquip,
                  CardMoveReason(CardMoveReason::S_REASON_PUT, from->objectName(), "cuichuan", ""));
        }

        from->drawCards(to->getEquips().length(), "cuichuan");
    }
    catch (TriggerEvent triggerEvent) {
        if (triggerEvent == TurnBroken || triggerEvent == StageChange)
            room->setPlayerMark(to, "cuichuan_equip_4-PlayClear", 0);
        throw triggerEvent;
    }

    if (to->getMark("cuichuan_equip_4-PlayClear") <= 0) return;
    room->setPlayerMark(to, "cuichuan_equip_4-PlayClear", 0);

    room->handleAcquireDetachSkills(from, "-cuichuan|zuojian");
    if (to->isAlive() && room->hasCurrent())
        room->addPlayerMark(to, "&cuichuan_extra_turn");
}

class CuichuanVS : public OneCardViewAsSkill
{
public:
    CuichuanVS() : OneCardViewAsSkill("cuichuan")
    {
    }

    bool viewFilter(const Card *to_select) const
    {
        return !to_select->isEquipped() && !Self->isJilei(to_select);
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("CuichuanCard");
    }

    const Card *viewAs(const Card *originalCard) const
    {
        CuichuanCard *c = new CuichuanCard;
        c->addSubcard(originalCard);
        return c;
    }
};

class Cuichuan : public TriggerSkill
{
public:
    Cuichuan() : TriggerSkill("cuichuan")
    {
        events << CardsMoveOneTime << BeforeCardsMove << EventPhaseStart;
        view_as_skill = new CuichuanVS;
        waked_skills = "zuojian";
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    int getPriority(TriggerEvent triggerEvent) const
    {
        if (triggerEvent == CardsMoveOneTime)
            return 5;
        else if (triggerEvent == BeforeCardsMove)
            return 0;
        return TriggerSkill::getPriority(triggerEvent);
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() != Player::NotActive) return false;
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                while (p->isAlive()) {
                    if (p->getMark("&cuichuan_extra_turn") <= 0) break;
                    room->removePlayerMark(p, "&cuichuan_extra_turn");
                    p->gainAnExtraTurn();
                }
            }
        } else {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (!move.to || move.to_place != Player::PlaceEquip) return false;
            CardMoveReason reason = move.reason;
            if (reason.m_skillName != objectName() || reason.m_playerId != player->objectName()) return false;

            ServerPlayer *to = (ServerPlayer *)move.to;

            if (event == BeforeCardsMove) {
                if (to->getEquips().length() >= 4) return false;
                room->setPlayerMark(to, "cuichuan_ok-PlayClear", 1);
            } else {
                if (to->getMark("cuichuan_ok-PlayClear") <= 0) return false;
                room->setPlayerMark(to, "cuichuan_ok-PlayClear", 0);
                if (to->getEquips().length() >= 4)
                    room->addPlayerMark(to, "cuichuan_equip_4-PlayClear");
            }
        }
        return false;
    }
};

class Zhengxu : public TriggerSkill
{
public:
    Zhengxu() : TriggerSkill("zhengxu")
    {
        events << CardsMoveOneTime << DamageInflicted << Damaged;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!room->hasCurrent()) return false;

        if (event == CardsMoveOneTime) {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.from != player) return false;
            if (!move.from_places.contains(Player::PlaceHand) && !move.from_places.contains(Player::PlaceEquip)) return false;

            if (player->getMark("zhengxu_move-Clear") <= 0 && player->hasSkill(this)) {
                room->setPlayerMark(player, "zhengxu_move-Clear", 1);
                room->addPlayerMark(player, "&zhengxu_damage-Clear");
            }

            int mark = player->getMark("&zhengxu_draw-Clear");
            room->setPlayerMark(player, "&zhengxu_draw-Clear", 0);

            int draw = 0;
            for (int i = 0; i < move.card_ids.length(); i++) {
                if (move.from_places.at(i) == Player::PlaceHand || move.from_places.at(i) == Player::PlaceEquip)
                    draw++;
            }
            if (draw <= 0) return false;

            for (int i = 0; i < mark; i++) {
                if (!player->askForSkillInvoke(this, "draw:" + QString::number(draw))) break;
                player->peiyin(this);
                player->drawCards(draw, objectName());
            }
        } else if (event == Damaged) {
            if (player->getMark("zhengxu_damaged-Clear") <= 0 && player->hasSkill(this)) {
                room->setPlayerMark(player, "zhengxu_damaged-Clear", 1);
                room->addPlayerMark(player, "&zhengxu_draw-Clear");
            }
        } else {
            int mark = player->getMark("&zhengxu_damage-Clear");
            room->setPlayerMark(player, "&zhengxu_damage-Clear", 0);
            if (mark <= 0) return false;

            DamageStruct damage = data.value<DamageStruct>();
            if (!player->askForSkillInvoke(this, "damage:" + QString::number(damage.damage))) return false;
            player->peiyin(this);

            LogMessage log;
            log.from = player;
            log.arg = QString::number(damage.damage);
            log.type = damage.from ? "#ZhengxuPrevent" : "#ZhengxuPrevent2";
            if (damage.from)
                log.to << damage.from;
            room->sendLog(log);
            return true;
        }
        return false;
    }
};

class Zuojian : public TriggerSkill
{
public:
    Zuojian() : TriggerSkill("zuojian")
    {
        events << EventPhaseEnd << CardUsed << CardResponded;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive()
		&& target->getPhase() == Player::Play;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if(event==EventPhaseEnd){
			if (player->getMark("zuojian_num-PlayClear") < player->getHp() || !player->hasSkill(this)) return false;
			QStringList choices;
			int equip_num = player->getEquips().length();
	
			foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
				int p_num = p->getEquips().length();
				if (p_num > equip_num && !choices.contains("draw"))
					choices << "draw";
				else if (p_num < equip_num && player->canDiscard(p, "h") && !choices.contains("discard"))
					choices << "discard";
				if (choices.contains("draw") && choices.contains("discard"))
					break;
			}
			if (choices.isEmpty()) return false;
			choices << "cancel";
	
			QString choice = room->askForChoice(player, objectName(), choices.join("+"));
			if (choice == "cancel") return false;
	
			LogMessage log;
			log.from = player;
			log.type = "#InvokeSkill";
			log.arg = objectName();
			room->sendLog(log);
			player->peiyin(this);
			room->notifySkillInvoked(player, objectName());
	
			equip_num = player->getEquips().length();
			if (choice == "draw") {
				foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
					if (p->getEquips().length() > equip_num)
						p->drawCards(1, objectName());
				}
			} else {
				foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
					if (p->getEquips().length() < equip_num && player->canDiscard(p, "h")) {
						int id = room->askForCardChosen(player, p, "h", objectName(), false, Card::MethodDiscard);
						room->throwCard(id, objectName(), p, player);
					}
				}
			}
		}else{
            const Card *c = NULL;
            if (event == CardUsed)
                c = data.value<CardUseStruct>().card;
            else if(data.value<CardResponseStruct>().m_isUse)
                c = data.value<CardResponseStruct>().m_card;
            if (c && c->getTypeId()>0)
				player->addMark("zuojian_num-PlayClear");
		}
        return false;
    }
};

class Douzhen : public TriggerSkill
{
public:
    Douzhen() : TriggerSkill("douzhen")
    {
        events << EventPhaseStart << CardsMoveOneTime << EventPhaseChanging << CardUsed << CardResponded
               << EventAcquireSkill << EventLoseSkill;
        change_skill = true;
        frequency = Compulsory;
        waked_skills = "#douzhen-target";
    }

    int getPriority(TriggerEvent triggerEvent) const
    {
        if (triggerEvent == CardsMoveOneTime || triggerEvent == EventPhaseStart)
            return 6;
        return TriggerSkill::getPriority(triggerEvent);
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() != Player::RoundStart || !player->hasSkill(this)) return false;
            int n = player->getChangeSkillState("douzhen");
            foreach (int id, player->handCards()) {
                const Card *c = Sanguosha->getEngineCard(id);
                if (!c->isKindOf("BasicCard")) continue;
                if (c->isBlack() && n <= 1) {
                    Duel *duel = new Duel(c->getSuit(), c->getNumber());
                    duel->setSkillName("douzhen");
                    WrappedCard *card = Sanguosha->getWrappedCard(c->getId());
                    card->takeOver(duel);
                    room->notifyUpdateCard(player, id, card);
                } else if (c->isRed() && n >= 2) {
                    Slash *slash = new Slash(c->getSuit(), c->getNumber());
                    slash->setSkillName("douzhen");
                    WrappedCard *card = Sanguosha->getWrappedCard(c->getId());
                    card->takeOver(slash);
                    room->notifyUpdateCard(player, id, card);
                }
            }
        } else if (event == EventPhaseChanging) {
            PhaseChangeStruct change = data.value<PhaseChangeStruct>();
            if (change.to != Player::NotActive) return false;
            room->filterCards(player, player->getCards("he"), true);
        } else if (event == CardsMoveOneTime) {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.to == player && move.to_place == Player::PlaceHand && player->hasSkill(this)
				&& player->hasFlag("CurrentPlayer")) {
                int n = player->getChangeSkillState("douzhen");
                foreach (int id, player->handCards()) {
                    const Card *c = Sanguosha->getEngineCard(id);
                    if (!c->isKindOf("BasicCard")) continue;
                    if (c->isBlack() && n <= 1) {
                        Duel *duel = new Duel(c->getSuit(), c->getNumber());
                        duel->setSkillName("douzhen");
                        WrappedCard *card = Sanguosha->getWrappedCard(c->getId());
                        card->takeOver(duel);
                        room->notifyUpdateCard(player, id, card);
                    } else if (c->isRed() && n >= 2) {
                        Slash *slash = new Slash(c->getSuit(), c->getNumber());
                        slash->setSkillName("douzhen");
                        WrappedCard *card = Sanguosha->getWrappedCard(c->getId());
                        card->takeOver(slash);
                        room->notifyUpdateCard(player, id, card);
                    }
                }
            }
        } else if (event == EventAcquireSkill) {
            if (data.toString() != objectName() || !player->hasSkill(this) || player->getPhase() == Player::NotActive) return false;
            int n = player->getChangeSkillState("douzhen");
            foreach (int id, player->handCards()) {
                const Card *c = Sanguosha->getEngineCard(id);
                if (!c->isKindOf("BasicCard")) continue;
                if (c->isBlack() && n <= 1) {
                    Duel *duel = new Duel(c->getSuit(), c->getNumber());
                    duel->setSkillName("douzhen");
                    WrappedCard *card = Sanguosha->getWrappedCard(c->getId());
                    card->takeOver(duel);
                    room->notifyUpdateCard(player, id, card);
                } else if (c->isRed() && n >= 2) {
                    Slash *slash = new Slash(c->getSuit(), c->getNumber());
                    slash->setSkillName("douzhen");
                    WrappedCard *card = Sanguosha->getWrappedCard(c->getId());
                    card->takeOver(slash);
                    room->notifyUpdateCard(player, id, card);
                }
            }
        } else if (event == EventLoseSkill) {
            if (data.toString() != objectName() || player->hasSkill(this)) return false;
            room->filterCards(player, player->getCards("he"), true);
        } else {
            if (!player->hasFlag("CurrentPlayer")) return false;

            const Card *c = NULL;
            if (event == CardUsed)
                c = data.value<CardUseStruct>().card;
            else
                c = data.value<CardResponseStruct>().m_card;
            if (!c || c->isKindOf("SkillCard")) return false;

            if (c->isKindOf("Duel") && c->getSkillNames().contains(objectName()) && event == CardUsed) {
                room->setChangeSkillState(player, objectName(), 2);
                foreach (int id, player->handCards()) {
                    const Card *c = Sanguosha->getEngineCard(id);
                    if (!c->isKindOf("BasicCard")) continue;
                    if (c->isRed()) {
                        Slash *slash = new Slash(c->getSuit(), c->getNumber());
                        slash->setSkillName("douzhen");
                        WrappedCard *card = Sanguosha->getWrappedCard(id);
                        card->takeOver(slash);
                        room->notifyUpdateCard(player, id, card);
                    } else if (c->isBlack()) {
                        QList<const Card *> cards;
                        cards << c;
                        room->filterCards(player, cards, true);
                    }
                }
                foreach (ServerPlayer *p, data.value<CardUseStruct>().to) {
                    if (player->isDead()) return false;
                    if (p->isNude()) continue;
                    int id = room->askForCardChosen(player, p, "he", objectName());
                    room->obtainCard(player, id, false);
                }
            } else if (c->isKindOf("Slash") && (c->getSkillNames().contains(objectName()) || c->hasFlag("douzhen_used_slash"))) {
                room->setChangeSkillState(player, objectName(), 1);

                if (event == CardUsed) {
                    CardUseStruct use = data.value<CardUseStruct>();
					use.m_addHistory = false;
					data = QVariant::fromValue(use);
                }

                foreach (int id, player->handCards()) {
                    const Card *c = Sanguosha->getEngineCard(id);
                    if (!c->isKindOf("BasicCard")) continue;
                    if (c->isBlack()) {
                        Duel *duel = new Duel(c->getSuit(), c->getNumber());
                        duel->setSkillName("douzhen");
                        WrappedCard *card = Sanguosha->getWrappedCard(id);
                        card->takeOver(duel);
                        room->notifyUpdateCard(player, id, card);
                    } else if (c->isRed()) {
                        QList<const Card *> cards;
                        cards << c;
                        room->filterCards(player, cards, true);
                    }
                }
            }
        }
        return false;
    }
};

class DouzhenTargetMod : public TargetModSkill
{
public:
    DouzhenTargetMod() : TargetModSkill("#douzhen-target")
    {
        change_skill = true;
    }

    int getResidueNum(const Player *, const Card *c, const Player *) const
    {
        if (c->getSkillName() == "douzhen" || c->hasFlag("douzhen_used_slash"))
            return 1000;
        return 0;
    }
};

class TenyearFuning : public TriggerSkill
{
public:
    TenyearFuning() : TriggerSkill("tenyearfuning")
    {
        events << CardUsed << CardResponded;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        const Card *c = NULL;
        if (event == CardUsed)
            c = data.value<CardUseStruct>().card;
        else {
            CardResponseStruct res = data.value<CardResponseStruct>();
            if (!res.m_isUse) return false;
            c = res.m_card;
        }
        if (!c || c->isKindOf("SkillCard")) return false;

        int mark = player->getMark("&tenyearfuningUsed-Clear") + 1;
        if (!player->askForSkillInvoke(this, "tenyearfuning:" + QString::number(mark))) return false;
        player->peiyin(this);

        player->drawCards(2, objectName());
        room->addPlayerMark(player, "&tenyearfuningUsed-Clear");
        //if (!player->canDiscard(player, "he")) return false;
        if (player->isNude()) return false;
        mark = player->getMark("&tenyearfuningUsed-Clear");
        room->askForDiscard(player, objectName(), mark, mark, false, true);
        return false;
    }
};

TenyearBingjiCard::TenyearBingjiCard()
{
    target_fixed = true;
}

void TenyearBingjiCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    if (source->isKongcheng()) return;

    QString suit = source->getHandcards().first()->getSuitString();
    QString _char = suit + "_char";

    room->showAllCards(source);
    room->addPlayerMark(source, QString("tenyearbingji_%1-PlayClear").arg(suit));

    QStringList suits;
    foreach (QString mark, source->getMarkNames()) {
        if (!mark.startsWith("&tenyearbingjiSuit") || !mark.endsWith("-PlayClear") || source->getMark(mark) <= 0) continue;
        suits = mark.split("+");
        suits.removeOne("&tenyearbingjiSuit");
        room->setPlayerMark(source, mark, 0);
        break;
    }
    if (!suits.contains(_char))
        suits << _char;
    _char = suits.join("+");
    room->setPlayerMark(source, "&tenyearbingjiSuit+" + _char + "-PlayClear", 1);

    bool _slash = false, _peach = false;
    Slash *slash = new Slash(Card::NoSuit, 0);
    slash->setSkillName("_tenyearbingji");
    slash->deleteLater();
    Peach *peach = new Peach(Card::NoSuit, 0);
    peach->setSkillName("_tenyearbingji");
    peach->deleteLater();

    foreach (ServerPlayer *p, room->getOtherPlayers(source)) {
        if (!source->isLocked(slash) && source->canSlash(p, slash))
            _slash = true;
        if (!source->isLocked(peach) && p->isWounded() && !source->isProhibited(p, peach))
            _peach = true;
        if (_peach && _slash)
            break;
    }

    QStringList choices;
    if (_slash) choices << "slash";
    if (_peach) choices << "peach";
    if (choices.isEmpty()) return;

    QString choice = room->askForChoice(source, "tenyearbingji", choices.join("+"));

    QList<ServerPlayer *> targets;

    if (choice == "slash") {
        if (source->isLocked(slash)) return;
        foreach (ServerPlayer *p, room->getOtherPlayers(source)) {
            if (source->canSlash(p, slash))
                targets << p;
        }
        if (targets.isEmpty()) return;
        if (room->askForUseCard(source, "@@tenyearbingji!", "@tenyearbingji:slash")) return;
        ServerPlayer *t = targets.at(qrand() % targets.length());
        room->useCard(CardUseStruct(slash, source, t));
    } else {
        if (source->isLocked(peach)) return;
        foreach (ServerPlayer *p, room->getOtherPlayers(source)) {
            if (p->isWounded() && !source->isProhibited(p, peach))
                targets << p;
        }
        if (targets.isEmpty()) return;
        ServerPlayer *t = room->askForPlayerChosen(source, targets, "tenyearbingji", "@tenyearbingji:peach");
        room->useCard(CardUseStruct(peach, source, t));
    }
}

class TenyearBingji : public ZeroCardViewAsSkill
{
public:
    TenyearBingji() : ZeroCardViewAsSkill("tenyearbingji")
    {
        response_pattern = "@@tenyearbingji!";
    }

    const Card *viewAs() const
    {
        if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_PLAY)
            return new TenyearBingjiCard;

        Slash *slash = new Slash(Card::NoSuit, 0);
        slash->setSkillName("_tenyearbingji");
        return slash;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        if (player->isKongcheng()) return false;
        QString suit = player->getHandcards().first()->getSuitString();
        if (player->getMark(QString("tenyearbingji_%1-PlayClear").arg(suit)) > 0) return false;
        foreach (const Card *c, player->getHandcards()) {
            if (c->getSuitString() != suit)
                return false;
        }
        return true;
    }
};

class Ruizhan : public PhaseChangeSkill
{
public:
    Ruizhan() : PhaseChangeSkill("ruizhan")
    {
        waked_skills = "#ruizhan";
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive() && target->getPhase() == Player::Start;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (player->isDead()) return false;
            if (p->isDead() || !p->hasSkill(this) || !p->canPindian(player) || p->getHandcardNum() > p->getHp()) continue;
            if (!p->askForSkillInvoke(this, player)) continue;
            p->peiyin(this);

            PindianStruct *pindian = p->PinDian(player, objectName());
            if (!pindian) continue;

            bool success = pindian->success, has_slash = pindian->from_card->isKindOf("Slash") || pindian->to_card->isKindOf("Slash");
            if (success || has_slash) {
                Slash *slash = new Slash(Card::NoSuit, 0);
                slash->deleteLater();
                slash->setSkillName("_ruizhan");
                if (!p->canSlash(player, slash, false)) continue;
                if (success && has_slash)
                    room->setCardFlag(slash, QString("ruizhan_%1_%2").arg(player->objectName()).arg(p->objectName()));
                room->useCard(CardUseStruct(slash, p, player));
            }
        }
        return false;
    }
};

class RuizhanSlash : public TriggerSkill
{
public:
    RuizhanSlash() : TriggerSkill("#ruizhan")
    {
        events << Damage;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (!damage.card||!damage.card->isKindOf("Slash")) return false;

        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->isDead()) continue;
            foreach (ServerPlayer *q, room->getAllPlayers()) {
                if (q->isDead() || q->isNude()) continue;
                if (!damage.card->hasFlag(QString("ruizhan_%1_%2").arg(q->objectName()).arg(p->objectName()))) continue;
                int card_id = room->askForCardChosen(p, q, "he", "ruizhan");
                CardMoveReason reason(CardMoveReason::S_REASON_EXTRACTION, p->objectName());
                room->obtainCard(p, Sanguosha->getCard(card_id), reason, room->getCardPlace(card_id) != Player::PlaceHand);
            }
        }
        return false;
    }
};

ShilieCard::ShilieCard()
{
    target_fixed = true;
}

void ShilieCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    QStringList choices;
    if (source->isWounded())
        choices << "recover";
    choices << "lose";
    QString choice = room->askForChoice(source, "shilie", choices.join("+"));
    if (choice == "recover") {
        room->recover(source, RecoverStruct("shilie", source));
        if (source->isAlive() && !source->isNude()) {
            const Card * c = room->askForExchange(source, "shilie", 2, 2, true, "@shilie-put");
            source->addToPile("shilie", c);

            DummyCard *dummy = new DummyCard();
            QList<int> pile = source->getPile("shilie");
            while (pile.length() > room->alivePlayerCount()) {
                int id = pile.takeFirst();
                dummy->addSubcard(id);
            }
            if (dummy->subcardsLength() > 0) {
                CardMoveReason reason(CardMoveReason::S_REASON_NATURAL_ENTER, source->objectName(), "shilie", "");
                room->throwCard(dummy, reason, NULL);
            }
            delete dummy;
        }
    } else {
        room->loseHp(HpLostStruct(source, 1, "shilie", source));
        QList<int> pile = source->getPile("shilie");
        if (source->isAlive() && !pile.isEmpty()) {
            QList<int> get;
            if (pile.length() <= 2)
                get = pile;
            else {
                const Card *c = room->askForUseCard(source, "@@shilie!", "@shilie", -1, Card::MethodNone);
                if (c)
                    get = c->getSubcards();
                else {
                    int id = pile.at(qrand() % pile.length());
                    get << id;
                    pile.removeOne(id);
                    int id2 = pile.at(qrand() % pile.length());
                    get << id2;
                }
            }
            if (get.isEmpty()) return;

            LogMessage log;
            log.type = "$KuangbiGet";
            log.from = source;
            log.arg = "shilie";
            log.card_str = ListI2S(get).join("+");
            room->sendLog(log);

            DummyCard shilie(get);
            room->obtainCard(source, &shilie);
        }
    }
}

ShilieGetCard::ShilieGetCard()
{
    will_throw = false;
    target_fixed = true;
    handling_method = Card::MethodNone;
    mute = true;
    m_skillName = "shilie";
}

void ShilieGetCard::onUse(Room *, CardUseStruct &) const
{
}

class ShilieVS : public ViewAsSkill
{
public:
    ShilieVS() : ViewAsSkill("shilie")
    {
        expand_pile = "shilie";
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_PLAY)
            return false;
        return selected.length() < 2 && Self->getPile("shilie").contains(to_select->getEffectiveId());
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_PLAY) {
            if (!cards.isEmpty()) return NULL;
            return new ShilieCard;
        }

        if (cards.length() != 2) return NULL;

        ShilieGetCard *c = new ShilieGetCard;
        c->addSubcards(cards);
        return c;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("ShilieCard");
    }

    bool isEnabledAtResponse(const Player *, const QString &pattern) const
    {
        return pattern == "@@shilie!";
    }
};

class Shilie : public TriggerSkill
{
public:
    Shilie() : TriggerSkill("shilie")
    {
        events << Death;
        view_as_skill = new ShilieVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->hasSkill(this) && !target->getPile("shilie").isEmpty();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DeathStruct death = data.value<DeathStruct>();
        if (death.who != player) return false;
        QList<ServerPlayer *> targets = room->getOtherPlayers(player);
        if (death.damage && death.damage->from && targets.contains(death.damage->from))
            targets.removeOne(death.damage->from);
        if (targets.isEmpty()) return false;
        ServerPlayer *t = room->askForPlayerChosen(player, targets, objectName(), "@shilie-give", true, true);
        if (!t) return false;
        player->peiyin(this);
        room->giveCard(player, t, player->getPile("shilie"), objectName(), true);
        return false;
    }
};

YijiaoCard::YijiaoCard()
{
}

void YijiaoCard::onEffect(CardEffectStruct &effect) const
{
    ServerPlayer *from = effect.from, *to = effect.to;
    Room *room = from->getRoom();
    QString choice = room->askForChoice(from, "yijiao", "1+2+3+4", QVariant::fromValue(to));
    int mark = 10 * choice.toInt();
    to->gainMark("&lcwyjyi", mark);
}

class YijiaoVS : public ZeroCardViewAsSkill
{
public:
    YijiaoVS() : ZeroCardViewAsSkill("yijiao")
    {
    }

    const Card *viewAs() const
    {
        return new YijiaoCard;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("YijiaoCard");
    }
};

class Yijiao : public TriggerSkill
{
public:
    Yijiao() : TriggerSkill("yijiao")
    {
        events  << PreCardUsed << PreCardResponded << EventPhaseChanging << EventPhaseStart;
        view_as_skill = new YijiaoVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseChanging) {
            if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
            player->loseAllMarks("&lcwyjyi");
        } else if (event == EventPhaseStart) {
            if (player->getPhase() == Player::Finish) {
                int yi = player->getMark("&lcwyjyi"), num = player->getMark("&yijiao_num-Clear"),
                        licaiwei = room->findPlayersBySkillName(objectName()).length();
                if (yi <=0) return false;
                if (num > yi) {
                    foreach (ServerPlayer *p, room->getAllPlayers()) {
                        if (p->isDead() || !p->hasSkill(this)) continue;
                        room->sendCompulsoryTriggerLog(p, this);
                        p->drawCards(2, objectName());
                    }
                } else if (num < yi) {
                    if (player->isDead()) return false;
                    LogMessage log;
                    log.from = player;
                    log.type = "#ZhenguEffect";
                    log.arg = objectName();
                    room->sendLog(log);
                    for (int i = 0; i < licaiwei; i++) {
                        if (player->isDead() || !player->canDiscard(player, "h")) break;
                        QList<int> ids;
                        foreach (int id, player->handCards()) {
                            if (player->canDiscard(player, id))
                                ids << id;
                        }
                        if (ids.isEmpty()) break;
                        int id = ids.at(qrand() % ids.length());
                        room->throwCard(id, objectName(), player);
                    }
                } else
                    room->addPlayerMark(player, "yijiao_extra_turn", licaiwei);
            } else if (player->getPhase() == Player::NotActive) {
                if (player->getMark("yijiao_extra_turn") <= 0) return false;
                LogMessage log;
                log.from = player;
                log.type = "#ZhenguEffect";
                log.arg = objectName();
                room->sendLog(log);
                room->removePlayerMark(player, "yijiao_extra_turn");
                if (player->isAlive())
                    player->gainAnExtraTurn();
            }
        } else {
            if (!room->hasCurrent() || player->isDead() || player->getMark("&lcwyjyi") <= 0) return false;
            const Card *card = NULL;
            if (event == PreCardUsed)
                card = data.value<CardUseStruct>().card;
            else {
                CardResponseStruct res = data.value<CardResponseStruct>();
                if (!res.m_isUse) return false;
                card = res.m_card;
            }
            if (!card || card->isKindOf("SkillCard")) return false;
            int number = card->getNumber();
            if (number == 0) return false;
            room->addPlayerMark(player, "&yijiao_num-Clear", number);
        }
        return false;
    }
};

class Qibie : public TriggerSkill
{
public:
    Qibie() : TriggerSkill("qibie")
    {
        events << Death;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DeathStruct death = data.value<DeathStruct>();
        if (death.who == player || !player->canDiscard(player, "h")) return false;
        if (!player->askForSkillInvoke(this)) return false;
        player->peiyin(this);

        QList<int> hands = player->handCards();
        DummyCard *dummy = new DummyCard();
        dummy->deleteLater();

        foreach(int id, hands) {
            if (player->canDiscard(player, id))
                dummy->addSubcard(id);
        }

        int length = dummy->subcardsLength();
        if (length > 0) {
            CardMoveReason reason(CardMoveReason::S_REASON_THROW, player->objectName(), objectName(), "");
            room->throwCard(dummy, reason, player);
            if (player->isDead()) return false;
            room->recover(player, RecoverStruct(objectName(), player));
            player->drawCards(++length, objectName());
        }
        return false;
    }
};

class FengshiMF : public TriggerSkill
{
public:
    FengshiMF() : TriggerSkill("fengshimf")
    {
        events << TargetSpecified << TargetConfirmed;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.to.length() != 1) return false;
        if (!use.card->isKindOf("BasicCard") && !use.card->isKindOf("TrickCard")) return false;
        if (event == TargetSpecified) {
            foreach (ServerPlayer *p, use.to) {
                if (player->isDead()) return false;
                if (p->isDead()) continue;
                if (p->getHandcardNum() < player->getHandcardNum()) {
                    if (!player->canDiscard(player, "he") || !player->canDiscard(p, "he")) continue;
                    if (!player->askForSkillInvoke(this, p)) continue;
                    room->broadcastSkillInvoke(this);
                    if (player->canDiscard(player, "he")) {
                        int id = room->askForCardChosen(player, player, "he", objectName(), false, Card::MethodDiscard);
                        room->throwCard(id, objectName(), player);
                    }
                    if (player->canDiscard(p, "he")) {
                        int id = room->askForCardChosen(player, p, "he", objectName(), false, Card::MethodDiscard);
                        room->throwCard(id, objectName(), p, player);
                    }
                    int num = room->getTag("FengshiMFDamage_" + use.card->toString()).toInt();
                    num++;
                    room->setTag("FengshiMFDamage_" + use.card->toString(), num);
                }
            }
        } else if (event == TargetConfirmed && use.to.contains(player)) {
            if (use.from && use.from->isAlive() && use.from->getHandcardNum() > player->getHandcardNum()) {
                if (!player->canDiscard(player, "he") || !player->canDiscard(use.from, "he")) return false;
                if (!use.from->askForSkillInvoke("fengshimf_other", player, false)) return false;

                LogMessage log;
                log.type = "#InvokeOthersSkill";
                log.from = use.from;
                log.to << player;
                log.arg = objectName();
                room->sendLog(log);
                room->notifySkillInvoked(player, objectName());
                room->broadcastSkillInvoke(this);

                if (player->canDiscard(player, "he")) {
                    int id = room->askForCardChosen(player, player, "he", objectName(), false, Card::MethodDiscard);
                    room->throwCard(id, objectName(), player);
                }
                if (player->canDiscard(use.from, "he")) {
                    int id = room->askForCardChosen(player, use.from, "he", objectName(), false, Card::MethodDiscard);
                    room->throwCard(id, objectName(), use.from, player);
                }
                int num = room->getTag("FengshiMFDamage_" + use.card->toString()).toInt();
                num++;
                room->setTag("FengshiMFDamage_" + use.card->toString(), num);
            }
        }
        return false;
    }
};

class FengshiMFDamage : public TriggerSkill
{
public:
    FengshiMFDamage() : TriggerSkill("#fengshimf")
    {
        events << DamageCaused << CardFinished;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *, QVariant &data) const
    {
        if (event == DamageCaused) {
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.card) return false;
            int num = room->getTag("FengshiMFDamage_" + damage.card->toString()).toInt();
            damage.damage += num;
            data = QVariant::fromValue(damage);
        } else {
            CardUseStruct use = data.value<CardUseStruct>();
            room->removeTag("FengshiMFDamage_" + use.card->toString());
        }
        return false;
    }
};

SpCuoruiCard::SpCuoruiCard()
{
}

bool SpCuoruiCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return !to_select->isKongcheng() && to_select != Self && targets.length() < Self->getHp();
}

void SpCuoruiCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const
{
    foreach (ServerPlayer *p, targets) {
        if (source->isDead()) return;
        if (p->isAlive() && !p->isKongcheng())
            room->cardEffect(this, source, p);
    }
}

void SpCuoruiCard::onEffect(CardEffectStruct &effect) const
{
    Room *room = effect.from->getRoom();
    int id = room->askForCardChosen(effect.from, effect.to, "h", "spcuorui");
    CardMoveReason reason(CardMoveReason::S_REASON_EXTRACTION, effect.from->objectName());
    room->obtainCard(effect.from, Sanguosha->getCard(id), reason, false);
}

class SpCuoruiVS : public ZeroCardViewAsSkill
{
public:
    SpCuoruiVS() : ZeroCardViewAsSkill("spcuorui")
    {
        response_pattern = "@@spcuorui";
    }

    const Card *viewAs() const
    {
        return new SpCuoruiCard;
    }
};

class SpCuorui : public PhaseChangeSkill
{
public:
    SpCuorui() : PhaseChangeSkill("spcuorui")
    {
        view_as_skill = new SpCuoruiVS;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::RoundStart || player->getHp() < 1 || player->getMark("spcuorui_round-Keep") != 1) return false;
        room->askForUseCard(player, "@@spcuorui", "@spcuorui");
        return false;
    }
};

class SpCuoruiRecord : public PhaseChangeSkill
{
public:
    SpCuoruiRecord() : PhaseChangeSkill("#spcuorui")
    {
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    int getPriority(TriggerEvent) const
    {
        return 5;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::RoundStart) return false;
        room->addPlayerMark(player, "spcuorui_round-Keep");
        return false;
    }
};

class SpLiewei : public TriggerSkill
{
public:
    SpLiewei() : TriggerSkill("spliewei")
    {
        events << Dying;
        frequency = Frequent;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DyingStruct dying = data.value<DyingStruct>();
        if (!dying.damage || !dying.damage->from || dying.damage->from != player || dying.who == player) return false;
        if (!room->hasCurrent()) return false;
        if (player->getMark("spliewei-Clear") >= player->getHp()) return false;
        if (!player->askForSkillInvoke(this)) return false;
        room->addPlayerMark(player, "spliewei-Clear");
        room->broadcastSkillInvoke(objectName());
        player->drawCards(1, objectName());
        return false;
    }
};

SecondSpCuoruiCard::SecondSpCuoruiCard()
{
}

bool SecondSpCuoruiCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return !to_select->isKongcheng() && to_select != Self && targets.length() < Self->getHp();
}

void SecondSpCuoruiCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const
{
    room->doSuperLightbox(source, "secondspcuorui");
    room->removePlayerMark(source, "@secondspcuoruiMark");
    foreach (ServerPlayer *p, targets) {
        if (source->isDead()) return;
        if (p->isAlive() && !p->isKongcheng())
            room->cardEffect(this, source, p);
    }
}

void SecondSpCuoruiCard::onEffect(CardEffectStruct &effect) const
{
    Room *room = effect.from->getRoom();
    int id = room->askForCardChosen(effect.from, effect.to, "h", "secondspcuorui");
    CardMoveReason reason(CardMoveReason::S_REASON_EXTRACTION, effect.from->objectName());
    room->obtainCard(effect.from, Sanguosha->getCard(id), reason, false);
}

class SecondSpCuorui : public ZeroCardViewAsSkill
{
public:
    SecondSpCuorui() : ZeroCardViewAsSkill("secondspcuorui")
    {
        frequency = Limited;
        limit_mark = "@secondspcuoruiMark";
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getMark("@secondspcuoruiMark") > 0 && player->getHp() > 0;
    }

    const Card *viewAs() const
    {
        return new SecondSpCuoruiCard;
    }
};

class SecondSpLiewei : public TriggerSkill
{
public:
    SecondSpLiewei() : TriggerSkill("secondspliewei")
    {
        events << Dying;
        frequency = Frequent;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (!player->hasFlag("CurrentPlayer")||!player->askForSkillInvoke(this)) return false;
        room->broadcastSkillInvoke(objectName());
        player->drawCards(1, objectName());
        return false;
    }
};

class Jingjian : public TriggerSkill
{
public:
    Jingjian() : TriggerSkill("jingjian")
    {
        events << Damage << Damaged;
        waked_skills = "#jingjian";
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        room->sendCompulsoryTriggerLog(player, this);
        player->gainMark("&msjjjin");
        if (damage.from && damage.from->isAlive() && player->canPindian(damage.from)) {
            if (player->askForSkillInvoke(this, "jingjian:" + damage.from->objectName()) && player->pindian(damage.from, objectName()))
                room->recover(player, RecoverStruct("jingjian", player));
        }
        return false;
    }
};

class JingjianAttackRange : public AttackRangeSkill
{
public:
    JingjianAttackRange() : AttackRangeSkill("#jingjian")
    {
        frequency = NotFrequent;
    }

    int getExtra(const Player *target, bool) const
    {
        if (target->hasSkill("jingjian"))
            return target->getMark("&msjjjin");
        return 0;
    }
};

class Shizhao : public TriggerSkill
{
public:
    Shizhao() : TriggerSkill("shizhao")
    {
        events << CardsMoveOneTime;
        frequency = Compulsory;
        waked_skills = "#shizhao";
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!room->hasCurrent() || player->hasFlag("CurrentPlayer") || player->getMark("shizhao-Clear") > 0) return false;
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (move.from == player && move.from_places.contains(Player::PlaceHand) && move.is_last_handcard) {
            room->sendCompulsoryTriggerLog(player, this);
            room->addPlayerMark(player, "shizhao-Clear");
            if (player->getMark("&msjjjin") > 0) {
                player->loseMark("&msjjjin");
                player->drawCards(2, objectName());
            } else
                room->addPlayerMark(player, "&shizhao_debuff-Clear");
        }
        return false;
    }
};

class ShizhaoDamage : public TriggerSkill
{
public:
    ShizhaoDamage() : TriggerSkill("#shizhao")
    {
        events << DamageInflicted;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->getMark("&shizhao_debuff-Clear") > 0;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        int mark = player->getMark("&shizhao_debuff-Clear");
        room->setPlayerMark(player, "&shizhao_debuff-Clear", 0);

        LogMessage log;
        log.from = player;
        log.type = "#YHHankaiDamaged";
        log.arg = "shizhao";
        log.arg2 = QString::number(damage.damage);
        log.arg3 = QString::number(damage.damage += mark);
        room->sendLog(log);
        room->notifySkillInvoked(player, "shizhao");
        player->peiyin("shizhao");
        data = QVariant::fromValue(damage);
        return false;
    }
};

class Diting : public PhaseChangeSkill
{
public:
    Diting() : PhaseChangeSkill("diting")
    {
        waked_skills = "#diting";
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive() && target->getPhase() == Player::Play;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (player->isDead()) return false;
            if (p->isDead() || !p->hasSkill(this) || !player->inMyAttackRange(p)) continue;
            int hp = qMin(p->getHp(), player->getHandcardNum());
            if (hp <= 0 || !p->askForSkillInvoke(this, player)) continue;
			player->peiyin("diting");

            QList<int> cards;

            for (int i = 0; i < hp; ++i) {
                if (player->getHandcardNum()<=i) break;
                int id = room->askForCardChosen(p, player, "h", objectName(), false, Card::MethodNone, cards);
				if(id<0) break;
                cards << id;
            }

            if (cards.isEmpty()) continue;

            room->showCard(player, cards, p, false);
            room->fillAG(cards, p);
            int id = room->askForAG(p, cards, false, objectName());
            room->clearAG(p);

            room->addPlayerMark(player, QString("diting_show_%1_%2-PlayClear").arg(id).arg(p->objectName()));
        }
        return false;
    }
};

class DitingEffect : public TriggerSkill
{
public:
    DitingEffect() : TriggerSkill("#diting")
    {
        events << EventPhaseEnd << TargetSpecified;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->getPhase() == Player::Play;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == TargetSpecified) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->isKindOf("SkillCard")) return false;
            int id = use.card->getEffectiveId();
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                QString mark = QString("diting_show_%1_%2-PlayClear").arg(id).arg(p->objectName());
                int num = player->getMark(mark);
                room->setPlayerMark(player, mark, 0);
                if (p->isDead()) continue;
                if (num > 0) {
                    if (use.to.contains(p)) {
                        room->sendCompulsoryTriggerLog(p, "diting", true);
                        use.nullified_list << p->objectName();
                        data = QVariant::fromValue(use);
                    } else {
                        for (int i = 0; i < num; i++) {
                            if (p->isDead()) break;
                            room->sendCompulsoryTriggerLog(p, "diting", true);
                            p->drawCards(2, "diting");
                        }
                    }

                }
            }
        } else {
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                DummyCard *dummy = new DummyCard;
                dummy->deleteLater();

                foreach (int id, player->handCards()) {
                    QString mark = QString("diting_show_%1_%2-PlayClear").arg(id).arg(p->objectName());
                    int num = player->getMark(mark);
                    if (num > 0) dummy->addSubcard(id);
                    room->setPlayerMark(player, mark, 0);
                }

                if (p->isAlive() && dummy->subcardsLength() > 0) {
                    room->sendCompulsoryTriggerLog(p, "diting", true, true);
                    room->obtainCard(p, dummy, false);
                }
            }
        }
        return false;
    }
};

class Bihuof : public TriggerSkill
{
public:
    Bihuof() : TriggerSkill("bihuof")
    {
        events << Damage << Damaged;
        waked_skills = "#bihuof";
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (damage.from == damage.to || !damage.to || !damage.from) return false;

        QString prompt = "@bihuof-jia", reason = objectName();

        if (event == Damage)
            prompt = "@bihuof-jian", reason = "bihuof2";

        ServerPlayer *t = room->askForPlayerChosen(player, room->getAlivePlayers(), reason, prompt, true, true);
        if (!t) return false;
        player->peiyin(this);

        int turn = t->getMark("Global_TurnCount2") + 1;
        QString mark = "&bihuofjia+#" + QString::number(turn) +"-SelfClear";
        if (event == Damage)
            mark = "&bihuofjian+#" + QString::number(turn) +"-SelfClear";

        room->addPlayerMark(t, mark);
        return false;
    }
};

class BihuofDraw : public DrawCardsSkill
{
public:
    BihuofDraw() : DrawCardsSkill("#bihuof")
    {
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    int getDrawNum(ServerPlayer *player, int n) const
    {
        QString turn = QString::number(player->getMark("Global_TurnCount2"));
        int jia = player->getMark("&bihuofjia+#" + turn + "-SelfClear"), jian = player->getMark("&bihuofjian+#" + turn + "-SelfClear");
        int draw = n + jia - jian;
        Room *room = player->getRoom();
        //room->setPlayerMark(player, "&bihuofjia+#" + QString::number(turn) +"-SelfClear", 0);   //是下回合摸牌阶段摸牌数受影响，不是下一个摸牌阶段摸牌数
        //room->setPlayerMark(player, "&bihuofjian+#" + QString::number(turn) +"-SelfClear", 0);
        if (jia > 0 || jian > 0) {
            LogMessage log;
            log.type = "#BihuofDraw";
            log.from = player;
            log.arg = "bihuof";
            log.arg2 = QString::number(draw); //qMax(0, draw)
            room->sendLog(log);
        }
        return draw;
    }
};

class YangzhongVS : public ViewAsSkill
{
public:
    YangzhongVS() : ViewAsSkill("yangzhong")
    {
        response_pattern = "@@yangzhong";
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        return selected.length() < 2 && !Self->isJilei(to_select);
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (cards.length() != 2)
            return NULL;

        DummyCard *card = new DummyCard;
        card->setSkillName(objectName());
        card->addSubcards(cards);
        return card;
    }
};

class Yangzhong : public TriggerSkill
{
public:
    Yangzhong() : TriggerSkill("yangzhong")
    {
        events << Damage << Damaged;
        view_as_skill = new YangzhongVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (!damage.from || damage.from->isDead() || damage.to->isDead()) return false;
        if ((event == Damage && damage.from->hasSkill(this)) || (event == Damaged && damage.to->hasSkill(this))) {
            if (!damage.from->canDiscard(damage.from, "he") || damage.from->getCardCount() < 2) return false;
            if (!room->askForCard(damage.from, "@@yangzhong", "@yangzhong:" + damage.to->objectName(), data, objectName())) return false;
            room->broadcastSkillInvoke(objectName());
            if (damage.to->isAlive())
                room->loseHp(HpLostStruct(damage.to, 1, objectName(), event == Damage ? damage.from : damage.to));
        }
        return false;
    }
};

class Huangkong : public TriggerSkill
{
public:
    Huangkong() : TriggerSkill("huangkong")
    {
        events << TargetConfirmed;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->hasFlag("CurrentPlayer") || !player->isKongcheng()) return false;
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.to.contains(player)) return false;
        if (use.card->isKindOf("Slash") || use.card->isNDTrick()) {
            room->sendCompulsoryTriggerLog(player, this);
            player->drawCards(2, objectName());
        }
        return false;
    }
};

SpMouzhuCard::SpMouzhuCard()
{
}

bool SpMouzhuCard::targetFilter(const QList<const Player *> &, const Player *to_select, const Player *Self) const
{
    if (to_select == Self) return false;
    QString choice = Self->tag["spmouzhu"].toString();
    if (choice == "distance")
        return Self->distanceTo(to_select) == 1;
    else
        return to_select->getHp() == Self->getHp();
    return false;
}

void SpMouzhuCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const
{
    foreach (ServerPlayer *p, targets) {
        if (source->isDead()) return;
        if (p->isDead() || p->isKongcheng()) continue;
        room->cardEffect(this, source, p);
    }
}

void SpMouzhuCard::onEffect(CardEffectStruct &effect) const
{
    ServerPlayer *source = effect.from, *p = effect.to;
    Room *room = source->getRoom();

    const Card *c = room->askForExchange(p, "spmouzhu", 1, 1, false, "@spmouzhu-give:" + source->objectName());
    CardMoveReason reason(CardMoveReason::S_REASON_GIVE, p->objectName(), source->objectName(), "spmouzhu", "");
    room->obtainCard(source, c, reason, false);
    if (p->isDead() || source->isDead() || p->getHandcardNum() >= source->getHandcardNum()) return;

    Slash *slash = new Slash(Card::NoSuit, 0);
    Duel *duel = new Duel(Card::NoSuit, 0);
    slash->setSkillName("_spmouzhu");
    duel->setSkillName("_spmouzhu");
    slash->deleteLater();
    duel->deleteLater();

    QStringList choices;
    if (!p->isCardLimited(slash, Card::MethodUse) && p->canSlash(source, slash, false))
        choices << "slash";
    if (!p->isCardLimited(duel, Card::MethodUse) && !p->isProhibited(source, duel))
        choices << "duel";
    if (choices.isEmpty()) return;

    QString choice = room->askForChoice(p, "spmouzhu", choices.join("+"));
    if (choice == "slash")
        room->useCard(CardUseStruct(slash, p, source));
    else
        room->useCard(CardUseStruct(duel, p, source));
}

class SpMouzhu : public ZeroCardViewAsSkill
{
public:
    SpMouzhu() : ZeroCardViewAsSkill("spmouzhu")
    {
    }

    const Card *viewAs() const
    {
        return new SpMouzhuCard;
    }

    QDialog *getDialog() const
    {
        return TiansuanDialog::getInstance("spmouzhu", "distance,hp");
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("SpMouzhuCard");
    }
};

class SpYanhuo : public TriggerSkill
{
public:
    SpYanhuo() : TriggerSkill("spyanhuo")
    {
        events << Death << ConfirmDamage;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == Death) {
            DeathStruct death = data.value<DeathStruct>();
            if (death.who != player || !player->hasSkill(this)) return false;
            if (!player->askForSkillInvoke(this)) return false;
            player->peiyin(this);
            int num = room->getTag("SpYanhuoSlashDamage").toInt();
            room->setTag("SpYanhuoSlashDamage", ++num);
            room->addPlayerMark(player, "&spyanhuo-Keep");
        } else {
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.card || !damage.card->isKindOf("Slash")) return false;
            int num = room->getTag("SpYanhuoSlashDamage").toInt();
            if (num <= 0) return false;

            LogMessage log;
            log.type = "#SPYanhuoDamage";
            log.from = player;
            log.arg = objectName();
            log.arg2 = QString::number(num);
            room->sendLog(log);

            damage.damage += num;
            data = QVariant::fromValue(damage);
        }
        return false;
    }
};

JijieCard::JijieCard()
{
    target_fixed = true;
}

void JijieCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    QList<int> ids = room->getNCards(1, false, false);
    room->returnToEndDrawPile(ids);

    QList<ServerPlayer *> _source;
    _source.append(source);
    CardsMoveStruct move(ids, NULL, source, Player::PlaceTable, Player::PlaceHand,
        CardMoveReason(CardMoveReason::S_REASON_PREVIEW, source->objectName(), "jijie", ""));
    QList<CardsMoveStruct> moves;
    moves.append(move);
    room->notifyMoveCards(true, moves, false, _source);
    room->notifyMoveCards(false, moves, false, _source);

    QList<int> jijie_ids = ids;
    CardsMoveStruct jijie_move = room->askForYijiStruct(source, jijie_ids, "jijie", true, false, true, -1, room->getAlivePlayers(),
                                                        CardMoveReason(), "", false, false);

    CardsMoveStruct move2(ids, source, NULL, Player::PlaceHand, Player::PlaceTable,
                         CardMoveReason(CardMoveReason::S_REASON_PREVIEW, source->objectName(), "jijie", ""));
    moves.clear();
    moves.append(move2);
    room->notifyMoveCards(true, moves, false, _source);
    room->notifyMoveCards(false, moves, false, _source);

    ServerPlayer *target = jijie_move.to != NULL ? (ServerPlayer *)jijie_move.to : NULL;
    if (!target)
        target = source;

    CardMoveReason reason(CardMoveReason::S_REASON_PREVIEWGIVE, source->objectName(), "jijie", "");
    room->obtainCard(target, Sanguosha->getCard(ids.first()), reason, false);
}

class Jijie : public ZeroCardViewAsSkill
{
public:
    Jijie() : ZeroCardViewAsSkill("jijie")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("JijieCard");
    }

    const Card *viewAs() const
    {
        return new JijieCard;
    }
};

class Jiyuan : public TriggerSkill
{
public:
    Jiyuan() : TriggerSkill("jiyuan")
    {
        events << Dying << CardsMoveOneTime;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == Dying) {
            DyingStruct dying = data.value<DyingStruct>();
            if (!dying.who || dying.who->isDead()) return false;
            if (!player->askForSkillInvoke(this, QVariant::fromValue(dying.who))) return false;
            room->broadcastSkillInvoke(objectName());
            dying.who->drawCards(1, objectName());
        } else {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.from != player && move.reason.m_playerId != player->objectName()) return false;
            if ((move.to && move.to == player) || !move.to || move.to->isDead()) return false;
            if (move.reason.m_reason != CardMoveReason::S_REASON_GIVE && move.reason.m_reason != CardMoveReason::S_REASON_PREVIEWGIVE) return false;
            if (move.to_place != Player::PlaceHand) return false;
            ServerPlayer *to = room->findPlayerByObjectName(move.to->objectName());
            if (!to || to->isDead()) return false;
            if (!player->askForSkillInvoke(this, QVariant::fromValue(to))) return false;
            room->broadcastSkillInvoke(objectName());
            to->drawCards(1, objectName());
        }
        return false;
    }
};

SongshuCard::SongshuCard()
{
}

bool SongshuCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && Self->canPindian(to_select);
}

void SongshuCard::onEffect(CardEffectStruct &effect) const
{
    if (!effect.from->canPindian(effect.to, false)) return;
    Room *room = effect.from->getRoom();
    bool pindian = effect.from->pindian(effect.to, "songshu");
    if (pindian) {
        int n = effect.from->usedTimes("SongshuCard");
        room->addPlayerHistory(effect.from, "SongshuCard", -n);
    } else {
        QList<ServerPlayer *> drawers;
        drawers << effect.from << effect.to;
        room->sortByActionOrder(drawers);
        room->drawCards(drawers, 2, "songshu");
    }
}

class Songshu : public ZeroCardViewAsSkill
{
public:
    Songshu() : ZeroCardViewAsSkill("songshu")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("SongshuCard") && player->canPindian();
    }

    const Card *viewAs() const
    {
        return new SongshuCard;
    }
};

class Sibian : public PhaseChangeSkill
{
public:
    Sibian() : PhaseChangeSkill("sibian")
    {
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Draw) return false;
        if (!player->askForSkillInvoke(this)) return false;
        player->peiyin(this);

        QList<int> show = room->showDrawPile(player, 4, objectName());

        int max = Sanguosha->getCard(show.first())->getNumber();
        int min = Sanguosha->getCard(show.first())->getNumber();
        foreach (int id, show) {
            int num = Sanguosha->getCard(id)->getNumber();
            if (num > max)
                max = num;
            if (num < min)
                min = num;
        }
        DummyCard *dummy = new DummyCard;
        foreach (int id, show) {
            int num = Sanguosha->getCard(id)->getNumber();
            if (num == min || num == max) {
                dummy->addSubcard(id);
                show.removeOne(id);
            }
        }
        int length = dummy->subcardsLength();
        if (length > 0)
            room->obtainCard(player, dummy, true);
        delete dummy;

        DummyCard *dum = new DummyCard;
        dum->deleteLater();
        foreach (int id, show) {
            if (room->getCardPlace(id) == Player::PlaceTable)
                dum->addSubcard(id);
        }
        if (dum->subcardsLength() <= 0) return false;

        int hand = player->getHandcardNum();
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->getHandcardNum() < hand)
                hand = p->getHandcardNum();
        }
        QList<ServerPlayer *> targets;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->getHandcardNum() == hand)
                targets << p;
        }

        if (!targets.isEmpty()) {
            room->fillAG(dum->getSubcards(), player);
            ServerPlayer *target = room->askForPlayerChosen(player, targets, objectName(), "@sibian-give", true, true);
            room->clearAG(player);

            if (target)
                room->giveCard(player, target, dum, objectName(), true);
            else {
                CardMoveReason reason(CardMoveReason::S_REASON_NATURAL_ENTER, player->objectName(), "sibian", "");
                room->throwCard(dum, reason, NULL);
            }
        } else {
            CardMoveReason reason(CardMoveReason::S_REASON_NATURAL_ENTER, player->objectName(), "sibian", "");
            room->throwCard(dum, reason, NULL);
        }
        return true;
    }
};

class Lixun : public TriggerSkill
{
public:
    Lixun() :TriggerSkill("lixun")
    {
        events << DamageInflicted << EventPhaseStart;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == DamageInflicted) {
            DamageStruct damage = data.value<DamageStruct>();
            room->sendCompulsoryTriggerLog(player, objectName(), true, true);
            player->gainMark("&lxzhu", damage.damage);
            return true;
        } else {
            if (player->getPhase() != Player::Play) return false;
            room->sendCompulsoryTriggerLog(player, objectName(), true, true);
            JudgeStruct judge;
            judge.pattern = ".";
            judge.play_animation = false;
            judge.who = player;
            judge.reason = objectName();
            room->judge(judge);

            int zhu = player->getMark("&lxzhu");
            if (judge.card->getNumber() >= zhu) return false;

            const Card *card = room->askForDiscard(player, objectName(), zhu, zhu);
			if(card) zhu -= card->subcardsLength();
            if (zhu <= 0) return false;
            room->loseHp(HpLostStruct(player, zhu, objectName(), player));
        }
        return false;
    }
};

SpKuizhuCard::SpKuizhuCard()
{
    mute = true;
    target_fixed = true;
    will_throw = false;
    handling_method = Card::MethodNone;
}

void SpKuizhuCard::onUse(Room *, CardUseStruct &) const
{
}

class SpKuizhuVS : public ViewAsSkill
{
public:
    SpKuizhuVS() : ViewAsSkill("spkuizhu")
    {
        expand_pile = "#spkuizhu";
    }

    bool viewFilter(const QList<const Card *> &, const Card *to_select) const
    {
        return !to_select->isEquipped() && !Self->isJilei(to_select);
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (cards.isEmpty())
            return NULL;

        int hand = 0, pile = 0;
        foreach (const Card *card, cards) {
            if (Self->getHandcards().contains(card))
                hand++;
            else if (Self->getPile("#spkuizhu").contains(card->getEffectiveId()))
                pile++;
        }

        if (hand == pile) {
            SpKuizhuCard *c = new SpKuizhuCard;
            c->addSubcards(cards);
            return c;
        }
        return NULL;
    }

    bool isEnabledAtPlay(const Player *) const
    {
        return false;
    }

    bool isEnabledAtResponse(const Player *, const QString &pattern) const
    {
        return pattern == "@@spkuizhu";
    }
};

class SpKuizhu : public TriggerSkill
{
public:
    SpKuizhu() :TriggerSkill("spkuizhu")
    {
        events << EventPhaseEnd;
        view_as_skill = new SpKuizhuVS;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (player->getPhase() != Player::Play) return false;

        int hp = player->getNextAlive()->getHp();
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->getHp() > hp)
                hp = p->getHp();
        }

        QList<ServerPlayer *> players;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->getHp() == hp)
                players << p;
        }
        if (players.isEmpty()) return false;

        ServerPlayer *target = room->askForPlayerChosen(player, players, objectName(), "@spkuizhu-invoke", true, true);
        if (!target) return false;
        room->broadcastSkillInvoke(objectName());

        int hand = player->getHandcardNum();
        int num = qMin(5 - hand, target->getHandcardNum() - hand);
        if (num > 0)
            player->drawCards(num, objectName());

        if (player->isKongcheng()) return false;

        LogMessage log;
        log.type = "$ViewAllCards";
        log.from = target;
        log.to << player;
        log.card_str = ListI2S(player->handCards()).join("+");
        room->sendLog(log, target);

        if (!target->canDiscard(target, "h")) return false;
        room->notifyMoveToPile(target, player->handCards(), objectName(), Player::PlaceHand, true);

        const Card *c = room->askForUseCard(target, "@@spkuizhu", "@spkuizhu:" + player->objectName());

        room->notifyMoveToPile(target, player->handCards(), objectName(), Player::PlaceHand, false);

        if (c) {
            QList<int> ids1, ids2;
            foreach (int id, c->getSubcards()) {
                if (target->handCards().contains(id))
                    ids1 << id;
                else if (player->handCards().contains(id))
                    ids2 << id;
            }
            CardMoveReason reason1(CardMoveReason::S_REASON_THROW, target->objectName());
            CardsMoveStruct move1(ids1, target, NULL, Player::PlaceHand, Player::DiscardPile, reason1);
            CardMoveReason reason2(CardMoveReason::S_REASON_EXTRACTION, target->objectName());
            CardsMoveStruct move2(ids2, player, target, Player::PlaceHand, Player::PlaceHand, reason2);
            QList<CardsMoveStruct> moves;
            moves << move1 << move2;

            LogMessage log;
            log.type = "$DiscardCard";
            log.from = target;
            log.card_str = ListI2S(ids1).join("+");
            room->sendLog(log);

            room->moveCardsAtomic(moves, false);

            if (ids2.length() < 2) return false;

            QStringList choices;
            if (player->getMark("&lxzhu") > 0)
                choices << "mark";
            if (target->isAlive()) {
                foreach (ServerPlayer *p, room->getOtherPlayers(target)) {
                    if (target->inMyAttackRange(p)) {
                        choices << "damage";
                        break;
                    }
                }
            }
            if (choices.isEmpty()) return false;

            QString choice = room->askForChoice(player, objectName(), choices.join("+"), QVariant::fromValue(target));
            if (choice == "mark" && player->getMark("&lxzhu") > 0)
                player->loseMark("&lxzhu");
            else if (choice == "damage" && target->isAlive()) {
                QList<ServerPlayer *> attack;
                foreach (ServerPlayer *p, room->getOtherPlayers(target)) {
                    if (target->inMyAttackRange(p))
                        attack << p;
                }
                if (attack.isEmpty()) return false;
                ServerPlayer *to = room->askForPlayerChosen(target, attack, objectName(), "@spkuizhu-damage");
                room->doAnimate(1, target->objectName(), to->objectName());
                room->damage(DamageStruct(objectName(), target, to));
            }
        }
        return false;
    }
};

class Jili : public TriggerSkill
{
public:
    Jili() : TriggerSkill("jili")
    {
        events << CardUsed << CardResponded;
        frequency = Frequent;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        const Card *card = NULL;
        if (event == CardUsed)
            card = data.value<CardUseStruct>().card;
        else
            card = data.value<CardResponseStruct>().m_card;
        if (card == NULL || card->isKindOf("SkillCard")) return false;

        room->addPlayerMark(player, "jili-Clear");
        int attackrange = player->getAttackRange();
        if (player->getMark("jili-Clear") == attackrange && player->hasSkill(this) && player->askForSkillInvoke(this, data)) {
            room->broadcastSkillInvoke(objectName());
            player->drawCards(attackrange, objectName());
        }
        return false;
    }
};

class Jiedao : public TriggerSkill
{
public:
    Jiedao() :TriggerSkill("jiedao")
    {
        events << DamageCaused << DamageComplete;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (event == DamageCaused) {
            if (player->getMark("jiedao-Clear") > 0 || !room->hasCurrent() || !player->hasSkill(this) || player->getLostHp() <= 0) return false;
            if (damage.to->isDead() || !player->askForSkillInvoke(this, damage.to)) return false;
            room->broadcastSkillInvoke(objectName());
            room->addPlayerMark(player, "jiedao-Clear");

            QStringList choices;
            for (int i = 1; i <= player->getLostHp(); i++) {
                choices << QString::number(i);
            }
            QString choice = room->askForChoice(player, "jiedao", choices.join("+"), data);
            int n = choice.toInt();
            LogMessage log;
            log.type = "#JiedaoDamage";
            log.from = player;
            log.arg = choice;
            room->sendLog(log);

            damage.damage += n;
            damage.tips << "jiedao_addDamage:" + choice + ":" + player->objectName();
            data = QVariant::fromValue(damage);
        } else {
            if (player->isDead()) return false;

            int n = 0;
            ServerPlayer *from = NULL;

            foreach (QString tip, damage.tips) {
                if (!tip.startsWith("jiedao_addDamage:")) continue;
                QStringList tips = tip.split(":");
                if (tips.length() != 3) continue;
                n = tips.at(1).toInt();
                from = room->findChild<ServerPlayer *>(tips.last());
                break;
            }

            if (n <= 0 || !from || from->isDead()) return false;
            room->askForDiscard(from, objectName(), n, n, false, true);
        }
        return false;
    }
};

SpQianxinCard::SpQianxinCard()
{
    will_throw = false;
    handling_method = Card::MethodNone;
}

bool SpQianxinCard::targetFilter(const QList<const Player *> &targets, const Player *, const Player *) const
{
    return targets.isEmpty();
}

void SpQianxinCard::onEffect(CardEffectStruct &effect) const
{
    Room *room = effect.from->getRoom();
    int length = room->getDrawPile().length();
    int alive = room->alivePlayerCount();
    if (alive > length)
        room->swapPile();

    QVariantList list = room->getTag("spqianxin_xin").toList();
    foreach (int id, getSubcards()) {
        if (!list.contains(QVariant(id)))
            list << id;
    }
    room->setTag("spqianxin_xin", QVariant::fromValue(list));
    room->addPlayerMark(effect.to, "spspqianxin_target" + effect.from->objectName());
    foreach (ServerPlayer *p, room->getAllPlayers(true))
        room->addPlayerMark(p, "spqianxin_disabled");

    if (room->getDrawPile().length() <= alive)
        room->moveCardsToEndOfDrawpile(effect.from, getSubcards(), "spqianxin");
    else {
        QStringList choices;
        int n = 1;
        int len = room->getDrawPile().length();
        while (n * alive <= len) {
            choices << QString::number(n * alive);
            n++;
        }
        if (choices.isEmpty()) return;
        QString choice = room->askForChoice(effect.from, "spqianxin", choices.join("+"));
        room->moveCardsInToDrawpile(effect.from, this, "spqianxin", choice.toInt());
    }
}

class SpQianxinVS : public ViewAsSkill
{
public:
    SpQianxinVS() : ViewAsSkill("spqianxin")
    {
    }

    bool viewFilter(const QList<const Card *> &, const Card *to_select) const
    {
        return !to_select->isEquipped();
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("SpQianxinCard") && player->getMark("spqianxin_disabled") == 0;
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (cards.isEmpty())
            return NULL;

        SpQianxinCard *card = new SpQianxinCard;
        card->addSubcards(cards);
        return card;
    }
};

class SpQianxin : public TriggerSkill
{
public:
    SpQianxin() : TriggerSkill("spqianxin")
    {
        events << EventPhaseStart << CardsMoveOneTime << EventPhaseChanging;
        view_as_skill = new SpQianxinVS;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    int getPriority(TriggerEvent event) const
    {
        if (event == EventPhaseChanging)
            return 0;
        else
            return TriggerSkill::getPriority(event);
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() != Player::Discard) return false;
            if (player->getMark("spqianxin-Clear") <= 0) return false;
            room->setPlayerMark(player, "spqianxin-Clear", 0);
            foreach (ServerPlayer *p, room->findPlayersBySkillName(objectName())) {
                if (player->isDead()) return false;
                if (p->isDead() || !p->hasSkill(this)) continue;
                if (player->getMark("spspqianxin_target" + p->objectName()) <= 0) continue;
                if (room->getTag("spqianxin_xin").toList().isEmpty())
                    room->setPlayerMark(player, "spspqianxin_target" + p->objectName(), 0);
                QStringList choices;
                choices << "draw";
                if (player->getMaxCards() > 0)
                    choices << "maxcards";
                if (choices.isEmpty()) continue;
                room->sendCompulsoryTriggerLog(p, objectName(), true, true);
                QString choice = room->askForChoice(player, objectName(), choices.join("+"), QVariant::fromValue(p));

                LogMessage log;
                log.type = "#FumianFirstChoice";
                log.from = player;
                log.arg = "spqianxin:" + choice;
                room->sendLog(log);

                if ( choice == "draw") {
                    if (p->getHandcardNum() < 4)
                        p->drawCards(4 - p->getHandcardNum(), objectName());
                } else
                    room->addMaxCards(player, -2);
            }
        } else if (event == CardsMoveOneTime) {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (!move.from && move.from_places.contains(Player::DrawPile)) {
                QVariantList list = room->getTag("spqianxin_xin").toList();
                QList<int> ids = ListV2I(list);
                foreach (int id, move.card_ids) {
                    if (ids.contains(id)) {
                        ids.removeOne(id);
                        if (move.to && move.to->isAlive() && move.to_place == Player::PlaceHand) {
                            QVariantList get = room->getTag("spqianxin_xin_get").toList();
                            if (!get.contains(QVariant(id))) {
                                get << id;
                            }
                            room->setTag("spqianxin_xin_get", QVariant::fromValue(get));
                            ServerPlayer *to = room->findPlayerByObjectName(move.to->objectName());
                            if (to && !to->isDead())
                                room->addPlayerMark(to, "spqianxin-Clear");
                        }
                    }
                }
                QVariantList new_list = ListI2V(ids);
                room->setTag("spqianxin_xin", QVariant::fromValue(new_list));
                if (ids.isEmpty()) {
                    room->removeTag("spqianxin_xin");
                    foreach (ServerPlayer *p, room->getAllPlayers(true))
                        room->setPlayerMark(p, "spqianxin_disabled", 0);
                }
            }
            if (move.from && move.from->isAlive() && move.from_places.contains(Player::PlaceHand)) {
                QVariantList get = room->getTag("spqianxin_xin_get").toList();
                QList<int> ids = ListV2I(get);
                ServerPlayer *from = room->findPlayerByObjectName(move.from->objectName());
                if (!from || from->isDead()) return false;
                foreach (int id, move.card_ids) {
                    if (ids.contains(id)) {
                        ids.removeOne(id);
                        room->removePlayerMark(from, "spqianxin-Clear");
                    }
                }
                QVariantList new_list = ListI2V(ids);
                room->setTag("spqianxin_xin_get", QVariant::fromValue(new_list));
            }
        } else if (event == EventPhaseChanging){
            PhaseChangeStruct change = data.value<PhaseChangeStruct>();
            if (change.to != Player::NotActive) return false;
            room->removeTag("spqianxin_xin_get");
        }
        return false;
    }
};

class Zhenxing : public TriggerSkill
{
public:
    Zhenxing() : TriggerSkill("zhenxing")
    {
        events << EventPhaseStart << Damaged;
        frequency = Frequent;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() != Player::Finish) return false;
        }
        if (!player->askForSkillInvoke(this)) return false;
        room->broadcastSkillInvoke(objectName());

        QStringList choices;
        choices << "1" << "2" << "3";
        QString choice = room->askForChoice(player, objectName(), choices.join("+"), data);
        QList<int> views = room->getNCards(choice.toInt(), false);
        room->returnToTopDrawPile(views);

        LogMessage log;
        log.type = "$ViewDrawPile";
        log.from = player;
        log.arg = choice;
        log.card_str = ListI2S(views).join("+");
        room->sendLog(log, player);
        log.type = "#ViewDrawPile";
        room->sendLog(log, room->getOtherPlayers(player, true));

        QStringList suits, duplication;
        foreach (int id, views) {
            QString suit = Sanguosha->getCard(id)->getSuitString();
            if (!suits.contains(suit))
                suits << suit;
            else
                duplication << suit;
        }

        QList<int> enabled, disabled;
        foreach (int id, views) {
            if (duplication.contains(Sanguosha->getCard(id)->getSuitString()))
                disabled << id;
            else
                enabled << id;
        }

        if (enabled.isEmpty()) {
            room->fillAG(views, player);
            room->askForAG(player, views, true, objectName());
            room->clearAG(player);
            return false;
        }
        room->fillAG(views, player, disabled);
        if (!player->getAI() && enabled.length() == 1)
            room->getThread()->delay(1000);
        int id = room->askForAG(player, enabled, false, objectName());
        room->clearAG(player);
        room->obtainCard(player, id, false);
        return false;
    }
};

FuhaiCard::FuhaiCard()
{
    target_fixed = true;
    will_throw = false;
    handling_method = Card::MethodNone;
}

void FuhaiCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    int sid = getSubcards().first();
    int tid = -1;
    ServerPlayer *now = source;
    int times = 0;

    while (!source->isKongcheng()) {
        if (source->isDead() || source->getMark("fuhai_disable-PlayClear") > 0) return;

        QStringList choices;
        ServerPlayer *next = now->getNextAlive();
        ServerPlayer *last = now->getNextAlive(room->alivePlayerCount() - 1);

        if (last->isAlive() && !last->isKongcheng() && last->getMark("fuhai-PlayClear") <= 0 && last != source)
            choices << "last";
        if (next != last && next->isAlive() && !next->isKongcheng() && next->getMark("fuhai-PlayClear") <= 0 && next != source)
            choices << "next";
        if (choices.isEmpty()) return;

        if (sid < 0) {
            source->tag["FuhaiNow"] = QVariant::fromValue(now);
            sid = room->askForCardShow(source, source, "fuhai")->getEffectiveId();
            source->tag.remove("FuhaiNow");
            if (sid < 0) return;
        }
        room->showCard(source, sid);

        QString  choice = room->askForChoice(source, "fuhai", choices.join("+"), QVariant::fromValue(now));
        if (choice == "last")
            now = last;
        else
            now = next;
        room->addPlayerMark(now, "fuhai-PlayClear");
        times++;

        if (now->isDead() || now->isKongcheng()) return;
        room->doAnimate(1, source->objectName(), now->objectName());
        now->tag["FuhaiID"] = sid + 1;
        tid = room->askForCardShow(now, source, "fuhai")->getEffectiveId();
        now->tag.remove("FuhaiID");
        if (tid < 0) return;
        room->showCard(now, tid);

        int snum = Sanguosha->getCard(sid)->getNumber();
        int tnum = Sanguosha->getCard(tid)->getNumber();
        if (snum >= tnum) {
            room->throwCard(sid, "fuhai", source);
        } else {
            room->throwCard(tid, "fuhai", now);
            QList<ServerPlayer *> players;
            players << source << now;
            room->sortByActionOrder(players);
            room->drawCards(players, times, "fuhai");
            room->addPlayerMark(source, "fuhai_disable-PlayClear");
        }
        sid = -1;
    }
}

class Fuhai : public OneCardViewAsSkill
{
public:
    Fuhai() : OneCardViewAsSkill("fuhai")
    {
        filter_pattern = ".|.|.|hand";
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        if (player->getMark("fuhai_disable-PlayClear") > 0) return false;
        foreach (const Player *p, player->getAliveSiblings()) {
            if (p->getMark("fuhai-PlayClear") <= 0)
                return true;
        }
        return false;
    }

    const Card *viewAs(const Card *originalCard) const
    {
        FuhaiCard *c = new FuhaiCard;
        c->addSubcard(originalCard);
        return c;
    }
};

class JingongViewAsSkill : public OneCardViewAsSkill
{
public:
    JingongViewAsSkill(const QString &name) : OneCardViewAsSkill(name), name(name)
    {
        response_or_use = true;
        filter_pattern = "EquipCard,Slash";
    }

    const Card *viewAs(const Card *originalCard) const
    {
        const Card *c = Self->tag.value(name).value<const Card *>();
        if (!c || !c->isAvailable(Self) || Self->isCardLimited(c, Card::MethodUse)) return NULL;
        Card *card = Sanguosha->cloneCard(c->objectName());
        card->setCanRecast(false);
        card->addSubcard(originalCard);
        card->setSkillName(name);
        return card;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getMark(name + "-PlayClear") <= 0;
    }

private:
    QString name;
};

class JingongSkill : public TriggerSkill
{
public:
    JingongSkill(const QString &name) : TriggerSkill(name), name(name)
    {
        events << EventPhaseStart << EventAcquireSkill << PreCardUsed;
        view_as_skill = new JingongViewAsSkill(name);
    }

    int getPriority(TriggerEvent event) const
    {
        if (event == PreCardUsed)
            return 5;
        return TriggerSkill::getPriority(event);
    }

    QDialog *getDialog() const
    {
        return GuhuoDialog::getInstance(name, false, true, true, false, true);
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() == Player::Finish) {
                if (name != "jingong") return false;
                if (player->getMark("damage_point_round") > 0) return false;
                int mark = player->getMark(name + "_used-Clear");
                if (mark <= 0) return false;
                for (int i = 0; i < mark; i++) {
                    if (player->isDead()) break;

                    LogMessage log;
                    log.type = "#ZhenguEffect";
                    log.from = player;
                    log.arg = objectName();
                    room->sendLog(log);

                    room->loseHp(HpLostStruct(player, 1, objectName(), player));
                }
            }
            if (!player->hasSkill(this, true)) return false;
            if (player->getPhase() != Player::Play)
                return false;
        } else if (event == EventAcquireSkill) {
            if (data.toString() != name)
                return false;
        } else if (event == PreCardUsed) {
            if (!player->hasSkill(this, true)) return false;
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->isNDTrick() && use.card->getSkillNames().contains(name)) {
                room->addPlayerMark(player, name + "-PlayClear");
                room->addPlayerMark(player, name + "_used-Clear");
                return false;
            }
        }
        QStringList card_names, tricks;
        foreach (const TrickCard *card, Sanguosha->findChildren<const TrickCard *>()) {
            QString name = card->objectName();
            if (name.startsWith("_")) continue;
            if (!Sanguosha->getBanPackages().contains(card->getPackage()) && card->isNDTrick()
                && !tricks.contains(card->objectName()) && !card->isKindOf("Nullification"))
                tricks << name;
        }
        qShuffle(tricks);
        foreach (QString name, tricks) {
            card_names.append(name);
            if (card_names.length() >= 2) break;
        }
        int n = qrand() % 2;
        if (n == 0) card_names << "__meirenji";
        else card_names << "__xiaolicangdao";
        QString property_name = name + "_tricks";
        room->setPlayerProperty(player, property_name.toStdString().c_str(), card_names.join("+"));
        return false;
    }

private:
    QString name;
};

class Ruijun : public TriggerSkill
{
public:
    Ruijun() :TriggerSkill("ruijun")
    {
        events << TargetSpecified << ConfirmDamage << Damage << EventPhaseChanging;
    }
    bool triggerable(const ServerPlayer *player) const
    {
        return player&&player->isAlive();
    }
    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if(event == TargetSpecified){
			CardUseStruct use = data.value<CardUseStruct>();
			if(use.card->getTypeId()>0&&player->getPhase()==Player::Play&&player->getMark("ruijunUse-PlayClear")<1){
				use.to.removeOne(player);
				if(use.to.length()>0){
					player->addMark("ruijunUse-PlayClear");
					if(player->hasSkill(this)){
						ServerPlayer *tp = room->askForPlayerChosen(player,use.to,objectName(),"ruijun0",true,true);
						if(tp){
							player->peiyin(this);
							player->drawCards(player->getLostHp()+1,objectName());
							QStringList tps = player->property("BanAttackRange").toString().split("+");
							foreach (ServerPlayer *p, room->getAlivePlayers()){
								if(p!=tp) tps << tp->objectName();
							}
							room->insertAttackRangePair(player,tp);
							room->setPlayerProperty(player,"BanAttackRange",tps.join("+"));
							room->addPlayerMark(tp,"&ruijun+#"+player->objectName()+"-PlayClear");
						}
					}
				}
			}
		}else if(event == ConfirmDamage){
			DamageStruct damage = data.value<DamageStruct>();
			int n = player->getMark(damage.to->objectName()+"ruijundamage-PlayClear");
			if(n>0){
				damage.damage = qMin(5,n+1);
				data.setValue(damage);
			}
		}else if(event == EventPhaseChanging){
			if (data.value<PhaseChangeStruct>().to != Player::Play) return false;
			foreach (ServerPlayer *p, room->getAlivePlayers()){
				if(p->getMark("&ruijun+#"+player->objectName()+"-PlayClear")>0){
					room->removeAttackRangePair(player,p);
					QStringList tps = player->property("BanAttackRange").toString().split("+");
					foreach (ServerPlayer *tp, room->getAlivePlayers()){
						if(p!=tp) tps.removeOne(tp->objectName());
					}
					room->setPlayerProperty(player,"BanAttackRange",tps.join("+"));
				}
			}
		}else if(event == Damage){
			DamageStruct damage = data.value<DamageStruct>();
			if(damage.to->getMark("&ruijun+#"+player->objectName()+"-PlayClear")>0)
				room->setPlayerMark(player,damage.to->objectName()+"ruijundamage-PlayClear",damage.damage);
		}
        return false;
    }
};

class Gangyi : public TriggerSkill
{
public:
    Gangyi() :TriggerSkill("gangyi")
    {
        events << PreHpRecover << Damage;
        frequency = Compulsory;
    }
    bool triggerable(const ServerPlayer *player) const
    {
        return player&&player->isAlive();
    }
    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if(event == PreHpRecover){
			RecoverStruct rec = data.value<RecoverStruct>();
			if(rec.card&&(rec.card->isKindOf("Peach")||rec.card->isKindOf("Analeptic"))
				&&player->hasFlag("Global_Dying")&&player->hasSkill(this)){
				room->sendCompulsoryTriggerLog(player,this);
				rec.recover++;
				data.setValue(rec);
			}
		}else if(event == Damage){
			if(player->hasFlag("CurrentPlayer"))
				room->addPlayerMark(player,"gangyiCanPeach-Clear");
		}
        return false;
    }
};

class GangyiLimit : public CardLimitSkill
{
public:
    GangyiLimit() : CardLimitSkill("#GangyiLimit")
    {
    }

    QString limitList(const Player *) const
    {
        return "use";
    }

    QString limitPattern(const Player *target) const
    {
        if (target->hasFlag("CurrentPlayer")&&target->getMark("gangyiCanPeach-Clear")<1&&target->hasSkill("gangyi"))
            return "Peach";
        return "";
    }
};

class TyZhiji : public TriggerSkill
{
public:
    TyZhiji() :TriggerSkill("tyzhiji")
    {
        events << EventPhaseStart << CardUsed;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }
    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
			if(player->getPhase()==Player::Start&&player->hasSkill(this)&&player->canDiscard(player,"h")){
				const Card*dc = room->askForDiscard(player,objectName(),99,99,true,false,"tyzhiji0:",".",objectName());
				if(dc){
					player->peiyin(this);
					int n = dc->subcardsLength();
					int x = 5-player->getHandcardNum();
					if(x>0) player->drawCards(x,objectName());
					if(n>x){
						x = n-x;
						QList<ServerPlayer *>tps = room->askForPlayersChosen(player,room->getOtherPlayers(player),objectName(),0,x,QString("tyzhiji0:%1").arg(x));
						if(tps.length()>0){
							foreach (ServerPlayer *p, tps) {
								room->doAnimate(1,player->objectName(),p->objectName());
							}
							foreach (ServerPlayer *p, tps)
								room->damage(DamageStruct(objectName(),player,p));
						}
					}else if(n==x){
						room->addPlayerMark(player,"&tyzhiji-Clear");
					}else{
						room->addMaxCards(player,2,true);
					}
				}
			}
        }else{
            CardUseStruct use = data.value<CardUseStruct>();
			if(use.card->getTypeId()>0&&player->getMark("&tyzhiji-Clear")>0){
				room->sendCompulsoryTriggerLog(player,objectName());
				use.no_respond_list << "_ALL_TARGETS";
				data.setValue(use);
			}
		}
        return false;
    }
};

class Anji : public TriggerSkill
{
public:
    Anji() :TriggerSkill("anji")
    {
        events << CardUsed;
        frequency = Compulsory;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }
    bool trigger(TriggerEvent event, Room *room, ServerPlayer *, QVariant &data) const
    {
        if (event == CardUsed) {
            CardUseStruct use = data.value<CardUseStruct>();
			if(use.card->getTypeId()>0){
				foreach (ServerPlayer *p, room->getAllPlayers()){
					p->addMark(use.card->getSuitString()+"anjiSuit_lun");
					if(p->hasSkill(this)){
						int n = p->getMark(use.card->getSuitString()+"anjiSuit_lun");
						foreach (QString m, p->getMarkNames()){
							if(m.contains("anjiSuit_lun")&&p->getMark(m)>0){
								if(m.contains(use.card->getSuitString())) continue;
								if(p->getMark(m)<n) return false;
							}
						}
						room->sendCompulsoryTriggerLog(p,this);
						p->drawCards(1,objectName());
					}
				}
			}
		}
        return false;
    }
};

ZhongyanCard::ZhongyanCard()
{
	will_throw = false;
    handling_method = Card::MethodNone;
}

bool ZhongyanCard::targetFixed() const
{
    return Sanguosha->getCurrentCardUsePattern()=="@@zhongyan!";
}

bool ZhongyanCard::targetFilter(const QList<const Player *> &targets, const Player *, const Player *) const
{
	return targets.isEmpty();
}

void ZhongyanCard::onUse(Room *room, CardUseStruct &use) const
{
	if(Sanguosha->getCurrentCardUsePattern()!="@@zhongyan")
		SkillCard::onUse(room,use);
	else{
		QList<CardsMoveStruct>moves;
		foreach (int id, subcards){
			if(use.from->handCards().contains(id)){
				CardsMoveStruct move(id, NULL, Player::DrawPile,CardMoveReason(CardMoveReason::S_REASON_RECYCLE, use.from->objectName()));
				moves << move;
			}else{
				CardsMoveStruct move(id, use.from, Player::PlaceHand,CardMoveReason(CardMoveReason::S_REASON_GOTBACK, use.from->objectName()));
				moves << move;
			}
		}
		room->moveCardsAtomic(moves, false);
	}
}

void ZhongyanCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const
{
	foreach (ServerPlayer *p, targets){
		QList<int>ids = room->showDrawPile(source,3,"zhongyan",false);
		if(p->getHandcardNum()>0){
			room->notifyMoveToPile(p,ids,"zhongyan");
			const Card*c = room->askForUseCard(p,"@@zhongyan!","zhongyan0");
			if(c){
				foreach (int id, c->getSubcards()){
					if(ids.contains(id))
						ids.removeOne(id);
					else
						ids.append(id);
				}
				foreach (int id, ids){
					c = Sanguosha->getCard(id);
					if(c->getColor()!=Sanguosha->getCard(ids.last())->getColor()){
						ids.clear();
						break;
					}
				}
				if(ids.length()>0&&p->isAlive()){
					QList<ServerPlayer *> tps;
					foreach (ServerPlayer *tp, room->getAlivePlayers()){
						if(tp->getCards("ej").length()>0) tps << tp;
					}
					ServerPlayer *tp = room->askForPlayerChosen(p,tps,"zhongyan","zhongyan3",true);
					if(tp){
						room->doAnimate(1,p->objectName(),tp->objectName());
						int id = room->askForCardChosen(p,tp,"ej","zhongyan");
						if(id>-1) room->obtainCard(p,id);
					}else
						room->recover(p,RecoverStruct("zhongyan",source));
					if(p!=source&&source->isAlive()){
						if(tp)
							room->recover(source,RecoverStruct("zhongyan",source));
						else{
							tp = room->askForPlayerChosen(source,tps,"zhongyan","zhongyan3");
							if(tp){
								room->doAnimate(1,source->objectName(),tp->objectName());
								int id = room->askForCardChosen(source,tp,"ej","zhongyan");
								if(id>-1) room->obtainCard(source,id);
							}
						}
					}
				}
			}
		}
	}
}

class Zhongyan : public ViewAsSkill
{
public:
    Zhongyan() : ViewAsSkill("zhongyan")
    {
		expand_pile = "#zhongyan";
    }

    bool viewFilter(const QList<const Card *> &cards, const Card *to_select) const
    {
		if(Sanguosha->getCurrentCardUsePattern()!="@@zhongyan!"||to_select->isEquipped())
			return false;
		if(cards.isEmpty())
			return true;
		if(cards.length()==1)
			return Self->getPileName(to_select->getId())!=Self->getPileName(cards.last()->getId());
		return false;
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
		if(Sanguosha->getCurrentCardUsePattern()!="@@zhongyan1")
			return new ZhongyanCard();
		if (cards.length()>1){
			Card*c = new ZhongyanCard();
			c->addSubcards(cards);
			return c;
		}
        return NULL;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->usedTimes("ZhongyanCard")<1;
    }

    bool isEnabledAtResponse(const Player *, const QString &pattern) const
    {
        return pattern.contains("@@zhongyan");
    }
};

class Jinglun : public TriggerSkill
{
public:
    Jinglun() :TriggerSkill("jinglun")
    {
        events << Damage;
    }
    bool triggerable(const ServerPlayer *player) const
    {
        return player&&player->isAlive();
    }
    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &) const
    {
        if(event == Damage){
			foreach (ServerPlayer *p, room->getAllPlayers()){
				if(p->hasSkill(this)&&p->distanceTo(player)<2&&p->askForSkillInvoke(this,player)){
					p->peiyin(this);
					player->drawCards(player->getEquips().length(),objectName());
					room->useCard(CardUseStruct(new ZhongyanCard(),p,player));
				}
			}
		}
        return false;
    }
};

SayingCard::SayingCard()
{
    will_throw = false;
    handling_method = Card::MethodNone;
}

bool SayingCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    if (Sanguosha->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE)
        return false;
    Card *card = Sanguosha->cloneCard(user_string.split("+").last());
    card->deleteLater();
    return card->targetFilter(targets, to_select, Self);
}

bool SayingCard::targetFixed() const
{
    if (Sanguosha->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE)
        return true;
    Card *card = Sanguosha->cloneCard(user_string.split("+").last());
    card->deleteLater();
    return card->targetFixed();
}

bool SayingCard::targetsFeasible(const QList<const Player *> &targets, const Player *Self) const
{
    if (Sanguosha->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE)
        return true;
    Card *card = Sanguosha->cloneCard(user_string.split("+").last());
    card->deleteLater();
    return card->targetsFeasible(targets, Self);
}

const Card *SayingCard::validate(CardUseStruct &use) const
{
	QStringList choices = user_string.split("+");
	foreach (QString cn, choices){
		if(use.from->getMark("saying_juguan_remove_"+cn+"_lun")>0)
			choices.removeOne(cn);
	}
	if(choices.isEmpty()) return NULL;
    Room *room = use.from->getRoom();
	QString pattern = room->askForChoice(use.from,"saying",choices.join("+"));
	room->addPlayerMark(use.from,"saying_juguan_remove_"+pattern+"_lun");
	if(pattern.contains("peach")||pattern.contains("analeptic")) use.from->obtainCard(this);
	else room->useCard(CardUseStruct(Sanguosha->getCard(getEffectiveId()),use.from));
    Card *c = Sanguosha->cloneCard(pattern);
    c->setSkillName("saying");
	c->deleteLater();
    return c;
}

const Card *SayingCard::validateInResponse(ServerPlayer *source) const
{
	QStringList choices = user_string.split("+");
	foreach (QString cn, choices){
		if(source->getMark("saying_juguan_remove_"+cn+"_lun")>0)
			choices.removeOne(cn);
	}
	if(choices.isEmpty()) return NULL;
    Room *room = source->getRoom();
	QString pattern = room->askForChoice(source,"saying",choices.join("+"));
	room->addPlayerMark(source,"saying_juguan_remove_"+pattern+"_lun");
	if(pattern.contains("peach")||pattern.contains("analeptic")) source->obtainCard(this);
	else room->useCard(CardUseStruct(Sanguosha->getCard(getEffectiveId()),source));
    Card *c = Sanguosha->cloneCard(pattern);
    c->setSkillName("saying");
	c->deleteLater();
    return c;
}

class Saying : public OneCardViewAsSkill
{
public:
    Saying() : OneCardViewAsSkill("saying")
    {
        response_or_use = true;
    }

    QDialog *getDialog() const
    {
        return JuguanDialog::getInstance("saying", "slash,peach,analeptic");
    }

    bool viewFilter(const Card *to_select) const
    {
        QString pattern = Sanguosha->getCurrentCardUsePattern();
		if(pattern.isEmpty()){
			const Card *c = Self->tag.value("saying").value<const Card *>();
			if (c) pattern =  c->objectName();
		}
		if(pattern.contains("peach")||pattern.contains("analeptic")) return to_select->isEquipped();
		return !to_select->isEquipped()&&to_select->isKindOf("EquipCard")&&to_select->isAvailable(Self);
    }

    bool isEnabledAtResponse(const Player *player, const QString &pattern) const
    {
        if(Sanguosha->getCurrentCardUseReason()!=CardUseStruct::CARD_USE_REASON_RESPONSE_USE||player->getCardCount()<1)
			return false;
		if(pattern.contains("peach")){
			return player->getMark("saying_juguan_remove_peach_lun")<1&&player->hasEquip();
		}else if(pattern.contains("analeptic")){
			return player->getMark("saying_juguan_remove_analeptic_lun")<1&&player->hasEquip();
		}else if(pattern.contains("slash")){
			return player->getMark("saying_juguan_remove_slash_lun")<1&&player->getHandcardNum()>0;
		}else if(pattern.contains("jink")){
			return player->getMark("saying_juguan_remove_jink_lun")<1&&player->getHandcardNum()>0;
		}
		return false;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getCardCount()>0;
    }

    const Card *viewAs(const Card *originalCard) const
    {
        if (Sanguosha->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
            SayingCard *card = new SayingCard;
            card->setUserString(Sanguosha->getCurrentCardUsePattern());
            card->addSubcard(originalCard);
            return card;
        }

        const Card *c = Self->tag.value("saying").value<const Card *>();
        if (c) {
            SayingCard *card = new SayingCard;
            card->setUserString(c->objectName());
            card->addSubcard(originalCard);
            return card;
        }
		return NULL;
    }
};

JiaohaoCard::JiaohaoCard()
{
}

bool JiaohaoCard::targetFilter(const QList<const Player *> &targets, const Player *to, const Player *Self) const
{
    return targets.isEmpty()&&Self!=to
	&&Self->getEquips().length()>=to->getEquips().length()&&Self->canPindian(to);
}

void JiaohaoCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const
{
	foreach (ServerPlayer *p, targets) {
		if(source->canPindian(p)){
			PindianStruct *pd = source->PinDian(p,"jiaohao");
			if(pd->success){
				if(source->isAlive()&&source->askForSkillInvoke("jiaohao",source)){
					if(room->askForUseCard(source,"Slash","jiaohao0:"))
						continue;
					Card*dc = dummyCard();
					if(!room->getCardOwner(pd->from_card->getEffectiveId()))
						dc->addSubcard(pd->from_card);
					if(!room->getCardOwner(pd->to_card->getEffectiveId()))
						dc->addSubcard(pd->to_card);
					source->obtainCard(dc);
				}
			}else if(pd->to_number>pd->from_number){
				if(source->isAlive()&&p->isAlive()&&source->askForSkillInvoke("jiaohao",p)){
					if(room->askForUseCard(p,"Slash","jiaohao0:"))
						continue;
					Card*dc = dummyCard();
					if(!room->getCardOwner(pd->from_card->getEffectiveId()))
						dc->addSubcard(pd->from_card);
					if(!room->getCardOwner(pd->to_card->getEffectiveId()))
						dc->addSubcard(pd->to_card);
					p->obtainCard(dc);
				}
			}
		}
	}
}

class Jiaohao : public ZeroCardViewAsSkill
{
public:
    Jiaohao() : ZeroCardViewAsSkill("jiaohao")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
		return player->usedTimes("JiaohaoCard")<1&&player->canPindian();
    }

    const Card *viewAs() const
    {
        return new JiaohaoCard;
    }
};

ShimouCard::ShimouCard()
{
    handling_method = Card::MethodUse;
}

bool ShimouCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    if (Sanguosha->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE)
        return false;
	QStringList pnts = Self->property("shimouPN").toString().split(":");
    Card *card = Sanguosha->cloneCard(pnts.last());
    card->setSkillName("shimou");
    card->deleteLater();
	foreach (const Player *p, Self->getAliveSiblings(true)){
		if(pnts[1]==p->objectName())
			return card->targetFilter(targets, to_select, p);
	}
    return card->targetFilter(targets, to_select, Self);
}

bool ShimouCard::targetFixed() const
{
    if (user_string.isEmpty()||!Self)
        return true;
	QStringList pnts = Self->property("shimouPN").toString().split(":");
    Card *card = Sanguosha->cloneCard(pnts.last());
    card->setSkillName("shimou");
    card->deleteLater();
    return card->targetFixed();
}

bool ShimouCard::targetsFeasible(const QList<const Player *> &targets, const Player *Self) const
{
    if (Sanguosha->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE)
        return true;
	QStringList pnts = Self->property("shimouPN").toString().split(":");
    Card *card = Sanguosha->cloneCard(pnts.last());
    card->setSkillName("shimou");
    card->deleteLater();
	foreach (const Player *p, Self->getAliveSiblings(true)){
		if(pnts[1]==p->objectName())
			return card->targetsFeasible(targets, p);
	}
    return card->targetsFeasible(targets, Self);
}

void ShimouCard::onUse(Room *room, CardUseStruct &use) const
{
    if (user_string.isEmpty()){
		int n = use.from->getChangeSkillState("shimou");
		if(n==1){
			int x = 998;
			foreach (ServerPlayer *p, room->getAlivePlayers()){
				if(p->getHandcardNum()<x) x = p->getHandcardNum();
			}
			foreach (ServerPlayer *p, room->getAlivePlayers()){
				if(p->getHandcardNum()<=x) use.to << p;
			}
			room->setChangeSkillState(use.from, "shimou", 2);
		}else{
			int x = 0;
			foreach (ServerPlayer *p, room->getAlivePlayers()){
				if(p->getHandcardNum()>x) x = p->getHandcardNum();
			}
			foreach (ServerPlayer *p, room->getAlivePlayers()){
				if(p->getHandcardNum()>=x) use.to << p;
			}
			room->setChangeSkillState(use.from, "shimou", 1);
		}
		SkillCard::onUse(room,use);
	}else{
		QStringList pnts = use.from->property("shimouPN").toStringList();
		foreach (ServerPlayer *p, room->getAlivePlayers()){
			if(pnts[1]==p->objectName()) use.from = p;
		}
		Card *card = Sanguosha->cloneCard(pnts.last());
		card->setSkillName("shimou");
		card->deleteLater();
		use.card = card;
		card->onUse(room,use);
		if(use.from->getMark("shimouBf")==2)
			card->use(room,use.from,use.to);
	}
}

void ShimouCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const
{
	foreach (ServerPlayer *p, targets){
		int n = p->getMaxHp()-p->getHandcardNum();
		if(n>0){
			p->drawCards(qMin(n,5),"shimou");
			room->setPlayerMark(p,"shimouBf",1);
		}else if(n<0){
			room->askForDiscard(p,"shimou",-n,-n);
			room->setPlayerMark(p,"shimouBf",2);
		}
		if(source->isAlive()&&p->isAlive()){
			QList<int>ids = room->getAvailableCardList(p,"trick","shimou",NULL,true);
			if(ids.length()>0){
				room->fillAG(ids,source);
				n = room->askForAG(source,ids,ids.length()<2,"shimou","shimou0");
				room->clearAG(source);
				QString pnt = "shimou1:"+p->objectName()+":"+Sanguosha->getEngineCard(n)->objectName();
				room->setPlayerProperty(source,"shimouPN",pnt);
				room->askForUseCard(source,"@@shimou!",pnt);
			}
		}
		room->setPlayerMark(p,"shimouBf",0);
	}
}

class ShimouVs : public ZeroCardViewAsSkill
{
public:
    ShimouVs() : ZeroCardViewAsSkill("shimou")
    {
		change_skill = true;
		response_pattern = "@@shimou!";
    }

    bool isEnabledAtPlay(const Player *player) const
    {
		return player->usedTimes("ShimouCard")<1;
    }

    const Card *viewAs() const
    {
        ShimouCard *sc = new ShimouCard;
		sc->setUserString(Sanguosha->getCurrentCardUsePattern());
		return sc;
    }
};

class Shimou : public TriggerSkill
{
public:
    Shimou() :TriggerSkill("shimou")
    {
        events << GameStart;
		change_skill = true;
		view_as_skill = new ShimouVs;
    }
    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &) const
    {
        if(event == GameStart){
			if(room->askForChoice(player,objectName(),"1+2")=="2"){
				room->setChangeSkillState(player,objectName(),2);
			}
		}
        return false;
    }
};

class Bizuo : public TriggerSkill
{
public:
    Bizuo() :TriggerSkill("bizuo")
    {
        events << EventPhaseStart << CardsMoveOneTime;
        frequency = Limited;
        limit_mark = "@bizuo";
    }
    bool triggerable(const ServerPlayer *player) const
    {
        return player!=NULL;
    }
    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if(event == EventPhaseStart){
			if (player->getPhase() != Player::NotActive) return false;
			foreach (ServerPlayer *p, room->getAlivePlayers()){
				room->removePlayerMark(p,"@skill_invalidity");
			}
			foreach (ServerPlayer *p, room->getAllPlayers()){
				if(p->getMark("bizuoTo"+player->objectName())>0){
					QList<int> ids = ListV2I(p->tag["bizuoIds"].toList());
					foreach (int id, ids){
						if(room->getCardOwner(id))
							ids.removeOne(id);
					}
					if(ids.length()>0){
						p->assignmentCards(ids,"bizuo|bizuo0",room->getAlivePlayers(),ids.length(),ids.length());
					}
				}
				p->tag.remove("bizuoIds");
			}
			if (player->isDead()) return false;
			foreach (ServerPlayer *p, room->getAlivePlayers()){
				if(p->getHp()<room->getAlivePlayers().first()->getHp())
					return false;
			}
			foreach (ServerPlayer *p, room->getAllPlayers()){
				if(p->getMark("@bizuo")>0&&p->hasSkill(this)){
					ServerPlayer *tp = room->askForPlayerChosen(p,room->getAlivePlayers(),objectName(),"bizuo0",true,true);
					if(tp){
						p->peiyin(this);
						room->removePlayerMark(p, "@bizuo");
						room->doSuperLightbox(p, objectName());
						p->addMark("bizuoTo"+tp->objectName());
						foreach (ServerPlayer *q, room->getAlivePlayers()){
							if(q==p||q==tp) continue;
							room->addPlayerMark(q,"@skill_invalidity");
						}
						tp->gainAnExtraTurn();
					}
				}
			}
		}else if(event == CardsMoveOneTime){
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
			if(move.to_place==Player::DiscardPile&&(move.reason.m_reason & CardMoveReason::S_MASK_BASIC_REASON) != CardMoveReason::S_REASON_DISCARD){
				QVariantList ids = player->tag["bizuoIds"].toList();
				foreach (int id, move.card_ids){
					ids << id;
				}
				player->tag["bizuoIds"] = ids;
			}
		}
        return false;
    }
};

class Lieji : public TriggerSkill
{
public:
    Lieji() :TriggerSkill("lieji")
    {
        events << CardFinished << ConfirmDamage;
    }
    bool triggerable(const ServerPlayer *player) const
    {
        return player&&player->isAlive();
    }
    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if(event == CardFinished){
			CardUseStruct use = data.value<CardUseStruct>();
			player->setMark(use.card->toString()+"liejiDamage-Clear",0);
			if(use.card->isKindOf("TrickCard")&&player->hasSkill(this)&&player->askForSkillInvoke(this,data)){
				player->peiyin(this);
				foreach (const Card *h, player->getHandcards()){
					if(h->isDamageCard()){
						player->addMark(h->toString()+"liejiDamage-Clear");
						room->setCardFlag(h,"liejiDamage");
					}
				}
			}
		}else{
			DamageStruct damage = data.value<DamageStruct>();
			if(damage.card&&damage.card->hasFlag("liejiDamage")){
				int n = player->getMark(damage.card->toString()+"liejiDamage-Clear");
				if(n>0) player->damageRevises(data,n);
			}
		}
        return false;
    }
};

QuzhouCard::QuzhouCard()
{
	target_fixed = true;
}

void QuzhouCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
	QList<int>ids = room->getNCards(1);
	Card*dc = dummyCard();
	while(source->isAlive()){
		CardsMoveStruct move(ids,NULL,Player::PlaceTable,CardMoveReason(CardMoveReason::S_REASON_TURNOVER,source->objectName(), "quzhou", ""));
		room->moveCardsAtomic(move, true);
		const Card*c = Sanguosha->getCard(ids.last());
		if(c->isKindOf("Slash")){
			room->notifyMoveToPile(source,ids,"quzhou");
			c = room->askForUseCard(source,"@@quzhou","quzhou0");
			room->notifyMoveToPile(source,ids,"quzhou",Player::PlaceTable,false);
			if(!c) dc->addSubcards(ids);
			room->throwCard(dc,"quzhou",NULL);
			break;
		}else{
			dc->addSubcards(ids);
			if(source->isDead()){
				room->throwCard(dc,"quzhou",NULL);
				break;
			}
			if(dc->subcardsLength()<room->getPlayers().length()&&room->askForChoice(source,"quzhou","quzhou1+quzhou2")=="quzhou1"){
				ids = room->getNCards(1);
			}else{
				source->obtainCard(dc);
				break;
			}
		}
	}
}

class Quzhou : public ViewAsSkill
{
public:
    Quzhou() : ViewAsSkill("quzhou")
    {
		expand_pile = "#quzhou";
    }

    bool viewFilter(const QList<const Card *> &cards, const Card *to_select) const
    {
		return cards.isEmpty()&&Self->getPileName(to_select->getId()).contains("quzhou");
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
		if (cards.isEmpty()){
			if(Sanguosha->getCurrentCardUsePattern().isEmpty())
				return new QuzhouCard();
			return NULL;
		}
        return cards.first();
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->usedTimes("QuzhouCard")<1;
    }

    bool isEnabledAtResponse(const Player *, const QString &pattern) const
    {
        return pattern.contains("@@quzhou");
    }
};

class Baojia : public TriggerSkill
{
public:
    Baojia() :TriggerSkill("baojia")
    {
        events << CardFinished << GameStart << DamageInflicted;
    }
    bool triggerable(const ServerPlayer *player) const
    {
        return player!=NULL;
    }
    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if(event == CardFinished){
			CardUseStruct use = data.value<CardUseStruct>();
			if(use.card->hasFlag("baojiaDamage")){
				foreach (ServerPlayer *p, room->getAllPlayers()){
					if(use.card->hasFlag("baojiaUse"+p->objectName())&&room->getCardOwner(use.card->getEffectiveId())==NULL)
						p->obtainCard(use.card);
				}
			}
		}else if(event == DamageInflicted){
			DamageStruct damage = data.value<DamageStruct>();
			if(damage.card&&damage.card->getTypeId()>0&&player->getMark("baojiaDamage-Clear")<1){
				player->addMark("baojiaDamage-Clear");
				foreach (ServerPlayer *p, room->getOtherPlayers(player)){
					if(player->getMark("&baojia+#"+p->objectName())>0&&p->hasSkill(this)){
						room->sendCompulsoryTriggerLog(p,this);
						room->setCardFlag(damage.card,"baojiaDamage");
						room->setCardFlag(damage.card,"baojiaUse"+p->objectName());
						return player->damageRevises(data,-damage.damage);
					}
				}
			}
		}else{
			if(player->isAlive()&&player->hasSkill(this)){
				ServerPlayer *tp = room->askForPlayerChosen(player,room->getOtherPlayers(player),objectName(),"baojia0",false,true);
				if(tp){
					player->peiyin(this);
					room->setPlayerMark(tp,"&baojia+#"+player->objectName(),1);
				}
			}
		}
        return false;
    }
};

DouweiCard::DouweiCard()
{
}

bool DouweiCard::targetFilter(const QList<const Player *> &, const Player *to_select, const Player *Self) const
{
    if(to_select->inMyAttackRange(Self)){
		const Card*c = Sanguosha->getCard(getEffectiveId());
		Card*dc = Sanguosha->cloneCard(c->objectName());
		dc->setSkillName("douwei");
		dc->deleteLater();
		return !Self->isProhibited(to_select,dc);
	}
	return false;
}

void DouweiCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const
{
	const Card*c = Sanguosha->getCard(getEffectiveId());
	Card*dc = Sanguosha->cloneCard(c->objectName());
	dc->setSkillName("_douwei");
	room->useCard(CardUseStruct(dc,source,targets));
	dc->deleteLater();
}

class DouweiVs : public OneCardViewAsSkill
{
public:
    DouweiVs() : OneCardViewAsSkill("douwei")
    {
    }
    bool viewFilter(const Card *to_select) const
    {
        return to_select->isDamageCard() && !Self->isJilei(to_select);
    }
    const Card *viewAs(const Card *originalCard) const
    {
        Card *c = new DouweiCard;
        c->addSubcard(originalCard);
        return c;
    }
    bool isEnabledAtPlay(const Player *player) const
    {
		return player->getMark("douweiBan-Clear")<1&&player->canDiscard(player,"h");
    }
};

class Douwei : public TriggerSkill
{
public:
    Douwei() :TriggerSkill("douwei")
    {
        events << Dying;
        view_as_skill = new DouweiVs;
    }
    bool triggerable(const ServerPlayer *player) const
    {
        return player&&player->isAlive();
    }
    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if(event == Dying){
			DyingStruct dying = data.value<DyingStruct>();
			if(dying.damage&&dying.damage->card&&dying.damage->card->getSkillNames().contains(objectName())){
				if(player->hasSkill(this,true)){
					room->recover(player,RecoverStruct(objectName(),player));
					room->addPlayerMark(player,"douweiBan-Clear");
				}
			}
		}
        return false;
    }
};

class Yingjia : public TriggerSkill
{
public:
    Yingjia() :TriggerSkill("yingjia")
    {
        events << CardFinished << EventPhaseChanging;
    }
    bool triggerable(const ServerPlayer *player) const
    {
        return player!=NULL;
    }
    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if(event == CardFinished){
			CardUseStruct use = data.value<CardUseStruct>();
			if(use.card->getTypeId()>0&&player->isAlive()&&player->hasSkill(this)){
				bool has = true;
				foreach (ServerPlayer *p, use.to){
					if(p->isAlive()&&player->distanceTo(p)>1){
						if(has){
							room->sendCompulsoryTriggerLog(player,this);
							has = false;
						}
						player->addMark(p->objectName()+"yingjiaBf-Clear");
						room->setFixedDistance(player,p,1);
						foreach (ServerPlayer *q, room->getAlivePlayers()){
							if(player->distanceTo(q)>1) has = true;
						}
						if(!has){
							ServerPlayer *tp = room->askForPlayerChosen(player,room->getOtherPlayers(player),objectName(),"yingjia0",true);
							if(tp){
								room->doAnimate(1,player->objectName(),tp->objectName());
								Card*dc = dummyCard(tp->handCards());
								room->obtainCard(player,dc,false);
								if(player->isDead()||tp->isDead()||dc->subcardsLength()<1) continue;
								const Card*sc = room->askForExchange(player,objectName(),dc->subcardsLength(),dc->subcardsLength(),true,"yingjia1:"+tp->objectName());
								if(sc) tp->obtainCard(sc,false);
							}
						}
					}
				}
			}
		}else{
			if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
			foreach (ServerPlayer *p, room->getAlivePlayers()){
				foreach (ServerPlayer *q, room->getAlivePlayers()){
					if(p->getMark(q->objectName()+"yingjiaBf-Clear")>0)
						room->removeFixedDistance(p,q,1);
				}
			}
		}
        return false;
    }
};

XianjuCard::XianjuCard()
{
    target_fixed = true;
}

void XianjuCard::onUse(Room *room, CardUseStruct &use) const
{
	foreach (ServerPlayer *p, room->getAlivePlayers()){
		if(use.from->inMyAttackRange(p)) use.to << p;
	}
}

void XianjuCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const
{
	foreach (ServerPlayer *p, targets){
		if(p->isKongcheng()||source->isDead()) continue;
		int id = room->askForCardChosen(source,p,"h","xianju");
		if(id>=0) room->obtainCard(source,id,false);
	}
	source->addMark("xianjuUse-PlayClear");
}

class XianjuVs : public ZeroCardViewAsSkill
{
public:
    XianjuVs() : ZeroCardViewAsSkill("xianju")
    {
		response_pattern = "@@xianju!";
    }

    bool isEnabledAtPlay(const Player *player) const
    {
		return player->usedTimes("XianjuCard")<1;
    }

    const Card *viewAs() const
    {
        XianjuCard *sc = new XianjuCard;
		sc->setUserString(Sanguosha->getCurrentCardUsePattern());
		return sc;
    }
};

class Xianju : public TriggerSkill
{
public:
    Xianju() :TriggerSkill("xianju")
    {
        events << EventPhaseEnd;
		view_as_skill = new XianjuVs;
    }
    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &) const
    {
        if(event == EventPhaseEnd){
			if(player->getPhase()==Player::Play&&player->getMark("xianjuUse-PlayClear")>0){
				room->sendCompulsoryTriggerLog(player,objectName());
				int n = 0;
				foreach (ServerPlayer *p, room->getAlivePlayers()){
					if(!player->inMyAttackRange(p)) n++;
				}
				room->askForDiscard(player,objectName(),n,n,false,true);
			}
		}
        return false;
    }
};









TenyearZzPackage::TenyearZzPackage()
    : Package("tenyear_zz")
{

    General *lijue = new General(this, "lijue*xh_tianzhu", "qun", 6, true, false, false, 4);
    lijue->addSkill(new Langxi);
    lijue->addSkill(new Yisuan);

    General *guosi = new General(this, "guosi*xh_tianzhu", "qun", 4);
    guosi->addSkill(new Tanbei);
    guosi->addSkill(new TanbeiTargetMod);
    guosi->addSkill(new TanbeiPro);
    guosi->addSkill(new Sidao);
    guosi->addSkill(new SidaoTargetMod);
    related_skills.insertMulti("tanbei", "#tanbei-target");
    related_skills.insertMulti("tanbei", "#tanbei-pro");
    related_skills.insertMulti("sidao", "#sidao-target");
    addMetaObject<TanbeiCard>();
    addMetaObject<SidaoCard>();

    General *tenyear_fanchou = new General(this, "tenyear_fanchou", "qun", 4);
    tenyear_fanchou->addSkill("tenyearxingluan");

    General *liangxing = new General(this, "liangxing*xh_tianzhu", "qun", 4);
    liangxing->addSkill(new Lulve);
    liangxing->addSkill(new Zhuixi);

    General *tangji = new General(this, "tangji*xh_tianji", "qun", 3, false);
    tangji->addSkill(new Kangge);
    tangji->addSkill(new Jielie);

    General *duanwei = new General(this, "duanwei", "qun", 4);
    duanwei->addSkill(new Langmie);
    duanwei->addSkill("#dingpinbf");
    related_skills.insertMulti("langmie", "#dingpinbf");

    General *second_duanwei = new General(this, "second_duanwei", "qun", 4);
    second_duanwei->addSkill(new SecondLangmie);
    second_duanwei->addSkill("#dingpinbf");
    related_skills.insertMulti("secondlangmie", "#dingpinbf");

    General *niufu = new General(this, "niufu", "qun", 7);
    niufu->setStartHp(4);
    niufu->addSkill(new XiaoxiNF);
    niufu->addSkill(new Xiongrao);
    niufu->addSkill(new XiongraoClear);
    niufu->addSkill(new XiongraoInvalidity);


    General *weiwenzhugezhi = new General(this, "weiwenzhugezhi", "wu", 4);
    weiwenzhugezhi->addSkill(new Fuhai);
    addMetaObject<FuhaiCard>();

    General *zhanggong = new General(this, "zhanggong", "wei", 3);
    zhanggong->addSkill(new SpQianxin);
    zhanggong->addSkill(new Zhenxing);
    addMetaObject<SpQianxinCard>();

    General *mangyachang = new General(this, "mangyachang", "qun", 4);
    mangyachang->addSkill(new Jiedao);

    General *shamoke = new General(this, "shamoke*xh_tianzhu", "shu", 4);
    shamoke->addSkill(new Jili);

    General *lisu = new General(this, "lisu", "qun", 2);
    lisu->addSkill(new Lixun);
    lisu->addSkill(new SpKuizhu);
    addMetaObject<SpKuizhuCard>();

    General *zhangwen = new General(this, "zhangwen", "wu", 3);
    zhangwen->addSkill(new Songshu);
    zhangwen->addSkill(new Sibian);
    addMetaObject<SongshuCard>();

    General *sp_yiji = new General(this, "sp_yiji*xh_sibi", "shu", 3);
    sp_yiji->addSkill(new Jijie);
    sp_yiji->addSkill(new Jiyuan);
    addMetaObject<JijieCard>();


    General *sp_hejin = new General(this, "sp_hejin", "qun", 4);
    sp_hejin->addSkill(new SpMouzhu);
    sp_hejin->addSkill(new SpYanhuo);
    addMetaObject<SpMouzhuCard>();

    General *tenyear_zhangrang = new General(this, "tenyear_zhangrang", "qun", 3);
    tenyear_zhangrang->addSkill("tenyeartaoluan");

    General *zhaozhong = new General(this, "zhaozhong", "qun", 6);
    zhaozhong->addSkill(new Yangzhong);
    zhaozhong->addSkill(new Huangkong);

    General *fengfang = new General(this, "fengfang", "qun", 3);
    fengfang->addSkill(new Diting);
    fengfang->addSkill(new DitingEffect);
    fengfang->addSkill(new Bihuof);
    fengfang->addSkill(new BihuofDraw);

    General *mushun = new General(this, "mushun", "qun", 4);
    mushun->addSkill(new Jingjian);
    mushun->addSkill(new JingjianAttackRange);
    mushun->addSkill(new Shizhao);
    mushun->addSkill(new ShizhaoDamage);


    General *sp_niujin = new General(this, "sp_niujin", "wei", 4);
    sp_niujin->addSkill(new SpCuorui);
    sp_niujin->addSkill(new SpCuoruiRecord);
    sp_niujin->addSkill(new SpLiewei);
    related_skills.insertMulti("spcuorui", "#spcuorui");

    General *second_sp_niujin = new General(this, "second_sp_niujin", "wei", 4);
    second_sp_niujin->addSkill(new SecondSpCuorui);
    second_sp_niujin->addSkill(new SecondSpLiewei);
    addMetaObject<SpCuoruiCard>();
    addMetaObject<SecondSpCuoruiCard>();

    General *mifangfushiren = new General(this, "mifangfushiren", "shu", 4);
    mifangfushiren->addSkill(new FengshiMF);
    mifangfushiren->addSkill(new FengshiMFDamage);
    related_skills.insertMulti("fengshimf", "#fengshimf");

    General *licaiwei = new General(this, "licaiwei", "qun", 3, false);
    licaiwei->addSkill(new Yijiao);
    licaiwei->addSkill(new Qibie);
    addMetaObject<YijiaoCard>();

    General *wangwei = new General(this, "wangwei", "qun", 4);
    wangwei->addSkill(new Ruizhan);
    wangwei->addSkill(new RuizhanSlash);
    wangwei->addSkill(new Shilie);
    addMetaObject<ShilieCard>();
    addMetaObject<ShilieGetCard>();

    General *tenyear_zhaoyanw = new General(this, "tenyear_zhaoyanw", "wei", 3);
    tenyear_zhaoyanw->addSkill(new TenyearFuning);
    tenyear_zhaoyanw->addSkill(new TenyearBingji);
    addMetaObject<TenyearBingjiCard>();

    General *liyixiejing = new General(this, "liyixiejing", "wu", 4);
    liyixiejing->addSkill(new Douzhen);
    liyixiejing->addSkill(new DouzhenTargetMod);

    General *shiyi = new General(this, "shiyi", "wu", 3);
    shiyi->addSkill(new Cuichuan);
    shiyi->addSkill(new Zhengxu);
    addMetaObject<CuichuanCard>();
    skills << new Zuojian;

    General *sunlang = new General(this, "sunlang", "shu", 4);
    sunlang->addSkill(new Tingxian);
    sunlang->addSkill(new Benshi);
    sunlang->addSkill(new BenshiRange);

    General *mengda = new General(this, "mengda", "wei", 4);
    mengda->addSkill(new Libang);
    mengda->addSkill(new Wujie);
    mengda->addSkill(new WujieTargetMod);
    addMetaObject<LibangCard>();


    General *qinyilu = new General(this, "qinyilu", "qun", 3);
    qinyilu->addSkill(new Piaoping);
    qinyilu->addSkill(new Tuoxian);
    qinyilu->addSkill(new Zhuili);
    addMetaObject<TuoxianCard>();

    General *bianxi = new General(this, "bianxi", "wei", 4);
    bianxi->addSkill(new Dunxi);
    bianxi->addSkill(new DunxiEffect);
    related_skills.insertMulti("dunxi", "#dunxi");

    General *huban = new General(this, "huban", "wei", 4);
    huban->addSkill(new Chongyi);
    huban->addSkill(new ChongyiTargetMod);

    General *tenyear_hujinding = new General(this, "tenyear_hujinding", "shu", 6, false, false, false, 3);
    tenyear_hujinding->addSkill("tenyeardeshi");
    tenyear_hujinding->addSkill("tenyearwuyuan");
    tenyear_hujinding->addSkill("huaizi");


    General *sp_tongyuan = new General(this, "sp_tongyuan", "qun", 4);
    sp_tongyuan->addSkill(new Chaofeng("chaofeng"));
    sp_tongyuan->addSkill(new Chuanshu("chuanshu"));
    sp_tongyuan->addSkill(new ChuanshuDeath("chuanshu"));
    related_skills.insertMulti("chuanshu", "#chuanshu");
    skills << new JingongSkill("jingong") << new JingongSkill("tenyearjingong")
	<< new Chuanyun;

    General *second_sp_tongyuan = new General(this, "second_sp_tongyuan", "qun", 4);
    second_sp_tongyuan->addSkill(new Chaofeng("secondchaofeng"));
    second_sp_tongyuan->addSkill(new Chuanshu("secondchuanshu"));
    second_sp_tongyuan->addSkill(new ChuanshuDeath("secondchuanshu"));
    related_skills.insertMulti("secondchuanshu", "#secondchuanshu");

    General *zhangning = new General(this, "zhangning", "qun", 3, false);
    zhangning->addSkill(new Tianze);
    zhangning->addSkill(new Difa);

    General *tenyear_pangdegong = new General(this, "tenyear_pangdegong", "qun", 3);
    tenyear_pangdegong->addSkill(new Heqia);
    tenyear_pangdegong->addSkill(new HeqiaTargetMod);
    tenyear_pangdegong->addSkill(new Yinyi);
    related_skills.insertMulti("heqia", "#heqia");
    addMetaObject<HeqiaCard>();
    addMetaObject<HeqiaUseCard>();


}
ADD_PACKAGE(TenyearZz)

TenyearXhPackage::TenyearXhPackage()
    : Package("tenyear_xh")
{
    General *tyxing_sunjian = new General(this, "tyxing_sunjian", "wu", 5,true,false,false,4);
    tyxing_sunjian->addSkill(new Ruijun);
    tyxing_sunjian->addSkill(new Gangyi);
    tyxing_sunjian->addSkill(new GangyiLimit);

    General *tyxing_fazheng = new General(this, "tyxing_fazheng", "shu", 3);
    tyxing_fazheng->addSkill(new TyZhiji);
    tyxing_fazheng->addSkill(new Anji);

    General *tyxing_zhangzhao = new General(this, "tyxing_zhangzhao", "wu", 3);
    tyxing_zhangzhao->addSkill(new Zhongyan);
    tyxing_zhangzhao->addSkill(new Jinglun);
    addMetaObject<ZhongyanCard>();

    General *tyxing_sunshangxiang = new General(this, "tyxing_sunshangxiang", "wu", 4,false);
    tyxing_sunshangxiang->addSkill(new Saying);
    tyxing_sunshangxiang->addSkill(new Jiaohao);
    addMetaObject<SayingCard>();
    addMetaObject<JiaohaoCard>();

    General *tyxing_xunyu = new General(this, "tyxing_xunyu", "wei", 3);
    tyxing_xunyu->addSkill(new Shimou);
    tyxing_xunyu->addSkill(new Bizuo);
    addMetaObject<ShimouCard>();


}
ADD_PACKAGE(TenyearXh)


TenyearMouPackage::TenyearMouPackage()
    : Package("tenyear_mou")
{

    General *tymou_huanggai = new General(this, "tymou_huanggai", "wu", 4);
    tymou_huanggai->addSkill(new Lieji);
    tymou_huanggai->addSkill(new Quzhou);
    addMetaObject<QuzhouCard>();

    General *tymou_dongcheng = new General(this, "tymou_dongcheng", "qun", 4);
    tymou_dongcheng->addSkill(new Baojia);
    tymou_dongcheng->addSkill(new Douwei);
    addMetaObject<DouweiCard>();

    General *tymou_caohong = new General(this, "tymou_caohong", "wei", 4);
    tymou_caohong->addSkill(new Yingjia);
    tymou_caohong->addSkill(new Xianju);
    addMetaObject<XianjuCard>();










}
ADD_PACKAGE(TenyearMou)