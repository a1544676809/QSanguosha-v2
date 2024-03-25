#include "mobile.h"
//#include "sp.h"
//#include "client.h"
//#include "general.h"
//#include "skill.h"
//#include "standard-generals.h"
#include "engine.h"
//#include "maneuvering.h"
//#include "json.h"
//#include "settings.h"
#include "clientplayer.h"
#include "yjcm2013.h"
#include "wrapped-card.h"
#include "room.h"
#include "roomthread.h"

class YingjianVS : public ZeroCardViewAsSkill
{
public:
    YingjianVS() : ZeroCardViewAsSkill("yingjian")
    {
        response_pattern = "@@yingjian";
    }

    const Card *viewAs() const
    {
        Card *slash = Sanguosha->cloneCard("slash");
        slash->setSkillName("yingjian");
        return slash;
    }
};

class Yingjian : public PhaseChangeSkill
{
public:
    Yingjian() : PhaseChangeSkill("yingjian")
    {
        view_as_skill = new YingjianVS;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Start) return false;
        Card *slash = Sanguosha->cloneCard("slash");
        slash->setSkillName("yingjian");
        slash->deleteLater();

        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (player->canSlash(p, slash, false)) {
                room->askForUseCard(player, "@@yingjian", "@yingjian");
                return false;
            }
        }
        return false;
    }
};

class Fenyin : public TriggerSkill
{
public:
    Fenyin() : TriggerSkill("fenyin")
    {
        events << CardUsed;
        frequency = Frequent;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
		if(!player->hasFlag("CurrentPlayer")) return false;
		CardUseStruct use = data.value<CardUseStruct>();
        if (use.card->isKindOf("SkillCard"))
            return false;

        int n = player->getMark("fenyinColor-Clear");
		room->setPlayerMark(player,"fenyinColor-Clear",static_cast<int>(use.card->getColor())+1);
		if (n>0){
            Card::Color old_color = static_cast<Card::Color>(n-1);
			if(old_color!=use.card->getColor()&&player->askForSkillInvoke(this, data)){
                room->broadcastSkillInvoke(objectName());
                player->drawCards(1,objectName());
			}
		}
		return false;
    }
};

ShanjiaCard::ShanjiaCard(QString shanjia) : shanjia(shanjia)
{
    mute = true;
}

bool ShanjiaCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
	Card *slash = Sanguosha->cloneCard("slash");
    slash->setSkillName("_" + shanjia);
    slash->deleteLater();
    return slash->targetFilter(targets, to_select, Self);
}

void ShanjiaCard::onUse(Room *room, CardUseStruct &card_use) const
{
	Card *slash = Sanguosha->cloneCard("slash");
    slash->setSkillName("_" + shanjia);
    slash->deleteLater();

    room->useCard(CardUseStruct(slash, card_use.from, card_use.to), false);
}

OLShanjiaCard::OLShanjiaCard() : ShanjiaCard("olshanjia")
{
    mute = true;
}

class ShanjiaViewAsSkill : public ZeroCardViewAsSkill
{
public:
    ShanjiaViewAsSkill(const QString &shanjia) : ZeroCardViewAsSkill(shanjia), shanjia(shanjia)
    {
        response_pattern = "@@" + shanjia;
    }

    bool isEnabledAtPlay(const Player *) const
    {
        return false;
    }

    const Card *viewAs() const
    {
        if (shanjia == "shanjia")
            return new ShanjiaCard;
        else if (shanjia == "olshanjia")
            return new OLShanjiaCard;
        return NULL;
    }

private:
    QString shanjia;
};

class Shanjia : public PhaseChangeSkill
{
public:
    Shanjia(const QString &shanjia) : PhaseChangeSkill(shanjia), shanjia(shanjia)
    {
        view_as_skill = new ShanjiaViewAsSkill(shanjia);
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Play) return false;
        if (!player->askForSkillInvoke(objectName())) return false;
        room->broadcastSkillInvoke(objectName());
        player->drawCards(3, objectName());

        int n = 3 - player->getMark("&" + shanjia) - player->getMark(shanjia + "Mark");
        bool flag = true;
        if (n > 0) {
            const Card *card = room->askForDiscard(player, objectName(), n, n , false, true, shanjia + "-discard:" + QString::number(n));
            foreach(int id, card->getSubcards()) {
                const Card *c = Sanguosha->getCard(id);
                if (c->isKindOf("BasicCard") || c->isKindOf("TrickCard")) {
                    flag = false;
                    break;
                }
            }
        }

        if (flag) {
			Card *slash = Sanguosha->cloneCard("slash");
            slash->setSkillName("_" + shanjia);
			slash->deleteLater();

            foreach(ServerPlayer *p, room->getAlivePlayers()) {
                if (player->canSlash(p, slash, shanjia=="shanjia"?true:false)) {
                    room->askForUseCard(player, "@@" + shanjia, "@" + shanjia);
                    break;
                }
            }
        }
        return false;
    }

private:
    QString shanjia;
};

class ShanjiaRecord : public TriggerSkill
{
public:
    ShanjiaRecord() : TriggerSkill("#shanjia-record")
    {
        events << CardsMoveOneTime;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (move.from != player) return false;
        int n = 0, m = 0;
        for (int i = 0; i < move.card_ids.length(); i++) {
            if (move.from_places[i] == Player::PlaceEquip)
                n++;
            if (Sanguosha->getCard(move.card_ids.at(i))->isKindOf("EquipCard") && move.reason.m_reason != CardMoveReason::S_REASON_USE &&
                    (move.from_places[i] == Player::PlaceEquip || move.from_places[i] == Player::PlaceHand))
                m++;
        }
        n = qMin(n, 3 - player->getMark("&shanjia") - player->getMark("shanjiaMark"));
        m = qMin(m, 3 - player->getMark("&olshanjia") - player->getMark("olshanjiaMark"));
        if (n > 0) {
            if (player->hasSkill("shanjia", true))
                room->addPlayerMark(player, "&shanjia", n);
            else
                room->addPlayerMark(player, "shanjiaMark", n);
        }
        if (m > 0) {
            if (player->hasSkill("olshanjia", true))
                room->addPlayerMark(player, "&olshanjia", m);
            else
                room->addPlayerMark(player, "olshanjiaMark", m);
        }
        return false;
    }
};

PingcaiCard::PingcaiCard()
{
    target_fixed = true;
    mute = true;
}

bool PingcaiCard::isOK(Room *room, const QString &name) const
{
    foreach (ServerPlayer *p, room->getAlivePlayers()) {
        if (Sanguosha->translate(p->getGeneralName()).contains(name))
            return true;
        if (p->getGeneral2() && Sanguosha->translate(p->getGeneral2Name()).contains(name))
            return true;
    }
    return false;
}

bool PingcaiCard::shuijingJudge(Room *room) const
{
    if (isOK(room, "Ë¾Âí»Õ") && room->canMoveField("e"))
        return true;
    else {
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            if (p->getArmor()){
				foreach (ServerPlayer *p2, room->getOtherPlayers(p)) {
					if (!p2->getArmor() && p2->hasEquipArea(1))
						return true;
				}
			}
        }
    }
    return false;
}

void PingcaiCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    room->broadcastSkillInvoke("pingcai", 1);
    QString choices = "pcwolong+pcfengchu+pcxuanjian";
    if (shuijingJudge(room))
        choices = "pcwolong+pcfengchu+pcshuijing+pcxuanjian";
    QString choice = room->askForChoice(source, "pingcai", choices);
    LogMessage log;
    log.type = "#FumianFirstChoice";
    log.from = source;
    log.arg = choice;
    room->sendLog(log);
    if (source->isDead()) return;

    QList<ServerPlayer *> targets, tos;
    if (choice == "pcwolong") {
		int n = 1;
        if (isOK(room, "ÎÔÁúÖî¸ðÁÁ")) n++;
		tos = room->askForPlayersChosen(source,room->getAlivePlayers(),"pcwolong",0,n,"pcwolong0:"+QString::number(n));
        room->broadcastSkillInvoke("pingcai", 2);
		foreach (ServerPlayer *p, tos)
			room->doAnimate(1, source->objectName(), p->objectName());
		foreach (ServerPlayer *p, tos)
			room->damage(DamageStruct("pingcai", source, p, 1, DamageStruct::Fire));
    } else if (choice == "pcfengchu") {
        int n = 3;
        if (isOK(room, "ÅÓÍ³")) n++;
		tos = room->askForPlayersChosen(source,room->getAlivePlayers(),"pcfengchu",0,n,"pcfengchu0:"+QString::number(n));
        room->broadcastSkillInvoke("pingcai", 3);
		foreach (ServerPlayer *p, tos)
			room->doAnimate(1, source->objectName(), p->objectName());
		foreach (ServerPlayer *p, tos) {
			if (p->isChained()) continue;
			room->setPlayerChained(p);
		}
    } else if (choice == "pcshuijing") {
        if (isOK(room, "Ë¾Âí»Õ"))
            room->moveField(source, "pingcai", false, "e");
        else {
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (p->getArmor())
					targets << p;
            }
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (!p->getArmor() && p->hasEquipArea(1))
                    tos << p;
            }
            if (targets.isEmpty() || tos.isEmpty()) return;
            ServerPlayer *from = room->askForPlayerChosen(source, targets, "pingcai_shuijing_from", "@pingcai-shuijing");
            const Card *armor = from->getArmor();
            if (!armor) return;
            ServerPlayer *to = room->askForPlayerChosen(source, tos, "pingcai_shuijing_to", "@movefield-to:" + armor->objectName());
            if (!to->hasEquipArea(1) || to->getArmor()) return;
            room->moveCardTo(armor, to, Player::PlaceEquip, true);
        }
        room->broadcastSkillInvoke("pingcai", 4);
    } else {
        ServerPlayer *target = room->askForPlayerChosen(source, room->getAlivePlayers(), "pcxuanjian", "@pingcai-xuanjian");
        room->doAnimate(1, source->objectName(), target->objectName());
        room->broadcastSkillInvoke("pingcai", 5);
        target->drawCards(1, "pingcai");
        room->recover(target, RecoverStruct("pingcai", source));
        if (isOK(room, "ÐìÊü"))
            source->drawCards(1, "pingcai");
    }
}

class Pingcai : public ZeroCardViewAsSkill
{
public:
    Pingcai() : ZeroCardViewAsSkill("pingcai")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("PingcaiCard");
    }

    bool isEnabledAtResponse(const Player *, const QString &pattern) const
    {
        return pattern.startsWith("@@pingcai");
    }

    const Card *viewAs() const
    {
        return new PingcaiCard;
    }
};

class Yinshiy : public TriggerSkill
{
public:
    Yinshiy() : TriggerSkill("yinshiy")
    {
        events << EventPhaseChanging;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        Player::Phase phase = data.value<PhaseChangeStruct>().to;
        if (phase != Player::Start && phase != Player::Judge && phase != Player::Finish) return false;
        if (player->isSkipped(phase)) return false;
        room->sendCompulsoryTriggerLog(player, objectName(), true, true);
        player->skip(phase);
        return false;
    }
};

class YinshiyPro : public ProhibitSkill
{
public:
    YinshiyPro() : ProhibitSkill("#yinshiy-pro")
    {
    }

    bool isProhibited(const Player *, const Player *to, const Card *card, const QList<const Player *> &) const
    {
        return to->hasSkill("yinshiy") && card->isKindOf("DelayedTrick");
    }
};

BaiyiCard::BaiyiCard()
{
}

bool BaiyiCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return to_select != Self && targets.length() < 2;
}

bool BaiyiCard::targetsFeasible(const QList<const Player *> &targets, const Player *) const
{
    return targets.length() == 2;
}

void BaiyiCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const
{
    source->tag["BaiyiUsed"] = true;
    room->doSuperLightbox(source, "baiyi");
    room->removePlayerMark(source, "@baiyiMark");
    if (targets.first()->isDead() || targets.last()->isDead()) return;
    room->swapSeat(targets.first(), targets.last());
}

class Baiyi : public ZeroCardViewAsSkill
{
public:
    Baiyi() : ZeroCardViewAsSkill("baiyi")
    {
        limit_mark = "@baiyiMark";
        frequency = Limited;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getMark("@baiyiMark") > 0 && player->isWounded();
    }

    const Card *viewAs() const
    {
        return new BaiyiCard;
    }
};

JinglveCard::JinglveCard()
{
}

bool JinglveCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && !to_select->isKongcheng() && to_select != Self;
}

void JinglveCard::onEffect(CardEffectStruct &effect) const
{
    QStringList names = effect.from->tag["Jinglve_targets"].toStringList();
    if (!names.contains(effect.to->objectName())) {
        names << effect.to->objectName();
        effect.from->tag["Jinglve_targets"] = names;
    }
    if (effect.to->isDead() || effect.to->isKongcheng() || effect.from->isDead()) return;
    Room *room = effect.from->getRoom();
    int id = room->doGongxin(effect.from, effect.to, effect.to->handCards(), "jinglve");
    if (id < 0) return;

    LogMessage log;
    log.type = "$JinglveMark";
    log.from = effect.from;
    log.to << effect.to;
    log.card_str = QString::number(id);
    room->sendLog(log, effect.from);

    const Card *card = Sanguosha->getEngineCard(id);
    QString mark = "&jinglve+:+" + card->objectName() + "+" + card->getSuitString() + "_char" + "+" + card->getNumberString();
    room->addPlayerMark(effect.to, mark, 1, QList<ServerPlayer *>() << effect.from);

    QVariantList sishi = effect.to->tag["Sishi" + effect.from->objectName()].toList();
    if (!sishi.contains(id)) {
        sishi << id;
        effect.to->tag["Sishi" + effect.from->objectName()] = sishi;
    }
}

class JinglveVS : public ZeroCardViewAsSkill
{
public:
    JinglveVS() : ZeroCardViewAsSkill("jinglve")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("JinglveCard");
    }

    const Card *viewAs() const
    {
        return new JinglveCard;
    }
};

class Jinglve : public TriggerSkill
{
public:
    Jinglve() : TriggerSkill("jinglve")
    {
        events << CardUsed << CardsMoveOneTime << EventPhaseChanging << Death;
        view_as_skill = new JinglveVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
		if (event == CardUsed) {
            if (player->isDead()) return false;
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->isKindOf("SkillCard")) return false;
            QList<int> subcards;
            if (use.card->isVirtualCard())
                subcards = use.card->getSubcards();
            else
                subcards << use.card->getEffectiveId();
            if (subcards.isEmpty()) return false;

            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (p->isAlive() && p->hasSkill(this)) {
                    QVariantList sishi = player->tag["Sishi" + p->objectName()].toList();
                    if (sishi.isEmpty()) continue;
                    foreach (int id, subcards) {
                        if (sishi.contains(QVariant(id))) {
                            sishi.removeOne(id);
                            player->tag["Sishi" + p->objectName()] = sishi;
                            SishiRemoveMark(id, player);
							LogMessage log;
							log.type = "#JinglveUse";
							log.from = p;
							log.to << player;
							log.arg = objectName();
							log.arg2 = use.card->objectName();
							log.card_str = QString::number(id);
							room->sendLog(log);
							room->notifySkillInvoked(p, objectName());
							room->broadcastSkillInvoke(objectName());
							use.nullified_list <<"_ALL_TARGETS";
							data = QVariant::fromValue(use);
                        }
                    }
                }
            }
        } else if (event == Death) {
            ServerPlayer *who = data.value<DeathStruct>().who;
            if (who != player) return false;
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                who->tag.remove("Sishi" + p->objectName());
                p->tag.remove("Sishi" + who->objectName());
            }
        } else if (event == EventPhaseChanging) {
            PhaseChangeStruct change = data.value<PhaseChangeStruct>();
            if (change.to != Player::NotActive) return false;
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (player->isDead()) return false;
                if (p->isAlive() && p->hasSkill(this)) {
                    QVariantList sishi = player->tag["Sishi" + p->objectName()].toList();
                    if (sishi.isEmpty()) continue;
                    QList<int> sishi_ids = VariantList2IntList(sishi);
                    DummyCard *dummy = new DummyCard;
                    dummy->deleteLater();
                    foreach (const Card *c, player->getCards("hej")) {
                        if (sishi_ids.contains(c->getEffectiveId()))
                            dummy->addSubcard(c);
                    }
                    if (dummy->subcardsLength() <= 0) continue;
                    room->sendCompulsoryTriggerLog(p, objectName(), true);
                    p->obtainCard(dummy, false);
                }
            }
        } else if (event == CardsMoveOneTime) {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.from == player
            && (move.from_places.contains(Player::PlaceEquip) || move.from_places.contains(Player::PlaceHand) || move.from_places.contains(Player::PlaceJudge))) {
                if (move.to == player
                && (move.to_place == Player::PlaceEquip || move.to_place == Player::PlaceHand || move.to_place == Player::PlaceJudge)) return false;
                if (move.reason.m_reason == CardMoveReason::S_REASON_USE || move.reason.m_reason == CardMoveReason::S_REASON_LETUSE) {
                    if (move.to_place == Player::PlaceTable)
                        return false;
                }
                foreach (int id, move.card_ids) {
                    foreach (ServerPlayer *p, room->getAllPlayers()) {
                        QVariantList sishi = player->tag["Sishi" + p->objectName()].toList();
                        if (sishi.isEmpty() || !sishi.contains(id)) continue;
                        sishi.removeOne(id);
                        player->tag["Sishi" + p->objectName()] = sishi;
                        SishiRemoveMark(id, player);

                        if (move.to_place == Player::DiscardPile) {
                            if (move.reason.m_reason != CardMoveReason::S_REASON_USE && move.reason.m_reason != CardMoveReason::S_REASON_LETUSE) {
                                if (room->getCardPlace(id) == Player::DiscardPile) {
                                    room->sendCompulsoryTriggerLog(p, objectName(), true, true);
                                    room->obtainCard(p, id, true);
                                }
                            }
                        }
                    }
                }
            }
        }
        return false;
    }

    void SishiRemoveMark(int id, ServerPlayer *owner) const
    {
        const Card *card = Sanguosha->getEngineCard(id);
        QString mark = "&jinglve+:+" + card->objectName() + "+" + card->getSuitString() + "_char" + "+" + card->getNumberString();
        owner->getRoom()->removePlayerMark(owner, mark);
    }
};

class Shanli : public PhaseChangeSkill
{
public:
    Shanli() : PhaseChangeSkill("shanli")
    {
        frequency = Wake;
    }

    bool canWake(TriggerEvent, ServerPlayer *player, QVariant &, Room *) const
    {
        if (player->getPhase() != Player::RoundStart || player->getMark(objectName()) > 0) return false;
        if (player->canWake(objectName())) return true;
        if (!player->tag["BaiyiUsed"].toBool() || player->tag["Jinglve_targets"].toStringList().length() < 2) return false;
        return true;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        room->sendCompulsoryTriggerLog(player, this);
        room->doSuperLightbox(player, objectName());
        room->addPlayerMark(player, objectName());

        if (room->changeMaxHpForAwakenSkill(player, -1, objectName())) {
            if (player->isDead()) return false;
            ServerPlayer *target = room->askForPlayerChosen(player, room->getAlivePlayers(), objectName(), "@shanli-invoke");
            room->doAnimate(1, player->objectName(), target->objectName());
            QStringList lords = Sanguosha->getLords();
            QStringList all_lord_skills;
            foreach (QString lord, lords) {
                const General *general = Sanguosha->getGeneral(lord);
                QList<const Skill *> skills = general->findChildren<const Skill *>();
                foreach (const Skill *skill, skills) {
                    if (skill->isLordSkill() && skill->isVisible() && !all_lord_skills.contains(skill->objectName()))
                        all_lord_skills << skill->objectName();
                }
            }

            QStringList lord_skills;
            for (int i = 1; i <= 3; i++) {
                if (all_lord_skills.isEmpty()) break;
                QString lordskill = all_lord_skills.at(qrand() % all_lord_skills.length());
                all_lord_skills.removeOne(lordskill);
                lord_skills << lordskill;
            }
            if (lord_skills.isEmpty()) return false;

            QString skill = room->askForChoice(player, objectName(), lord_skills.join("+"), QVariant::fromValue(target));
            if (target->hasLordSkill(skill, true)) return false;
            room->acquireSkill(target, skill);
        }
        return false;
    }
};


mobilePackage::mobilePackage()
    : Package("mobile")
{
    General *mobile_sunru = new General(this, "mobile_sunru", "wu", 3, false);
    mobile_sunru->addSkill(new Yingjian);
    mobile_sunru->addSkill(new SlashNoDistanceLimitSkill("yingjian"));
    mobile_sunru->addSkill("shixin");
    related_skills.insertMulti("yingjian", "#yingjian-slash-ndl");

    General *liuzan = new General(this, "liuzan", "wu");
    liuzan->addSkill(new Fenyin);

    General *caochun = new General(this, "caochun", "wei", 4);
    caochun->addSkill(new Shanjia("shanjia"));
    caochun->addSkill(new ShanjiaRecord);
    related_skills.insertMulti("shanjia", "#shanjia-record");

    related_skills.insertMulti("olshanjia", "#shanjia-record");
    related_skills.insertMulti("olshanjia", "#olshanjia-slash-ndl");
	skills << new Shanjia("olshanjia") << new SlashNoDistanceLimitSkill("olshanjia");
    addMetaObject<ShanjiaCard>();
    addMetaObject<OLShanjiaCard>();

    General *pangdegong = new General(this, "pangdegong", "qun", 3);
    pangdegong->addSkill(new Pingcai);
    pangdegong->addSkill(new Yinshiy);
    pangdegong->addSkill(new YinshiyPro);
    related_skills.insertMulti("yinshiy", "#yinshiy-pro");
    addMetaObject<PingcaiCard>();

    General *simashi = new General(this, "simashi", "wei", 4);
    simashi->addSkill(new Jinglve);
    simashi->addSkill(new Baiyi);
    simashi->addSkill(new Shanli);
    addMetaObject<BaiyiCard>();
    addMetaObject<JinglveCard>();









}
ADD_PACKAGE(mobile)

class XingWeifeng : public TriggerSkill
{
public:
    XingWeifeng() : TriggerSkill("xingweifeng")
    {
        events << CardFinished << EventPhaseStart << DamageInflicted << Death;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == CardFinished) {
            if (player->isDead() || !player->hasSkill(this) || player->getPhase() != Player::Play) return false;
            if (player->getMark("xingweifeng-PlayClear") > 0) return false;
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card->isKindOf("Slash") && !use.card->isKindOf("FireAttack") && !use.card->isKindOf("Duel") &&
                    !use.card->isKindOf("ArcheryAttack") && !use.card->isKindOf("SavageAssault")) return false;
            QList<ServerPlayer *> targets;
            foreach (ServerPlayer *p, use.to) {
                if (hasJuMark(p) || p == player) continue;
                targets << p;
            }
            if (targets.isEmpty()) return false;

            room->addPlayerMark(player, "xingweifeng-PlayClear");
            ServerPlayer *target = room->askForPlayerChosen(player, targets, objectName(), "@xingweifeng-invoke", false, true);
            room->broadcastSkillInvoke(objectName());
            QString name = use.card->objectName();
            if (use.card->isKindOf("Slash"))
                name = "slash";
            target->gainMark("&xingju+[+" + name + "+]");
        } else if (event == DamageInflicted) {
            if (player->isDead() || !hasJuMark(player)) return false;
            DamageStruct damage = data.value<DamageStruct>();
            const Card *card = damage.card;
            if (!card) return false;
            if (!card->isKindOf("Slash") && !card->isKindOf("FireAttack") && !card->isKindOf("Duel") &&
                    !card->isKindOf("ArcheryAttack") && !card->isKindOf("SavageAssault")) return false;

            QString name = card->objectName();
            if (card->isKindOf("Slash"))
                name = "slash";

            foreach (QString mark, player->getMarkNames()) {
                if (mark.startsWith("&xingju") && player->getMark(mark) > 0) {
                    QStringList m = mark.split("+");
                    QString mm = m.at(2);

                    player->loseAllMarks(mark);

                    int n = damage.damage;
                    int x = damage.damage;
                    if (mm == name) {
                        foreach (ServerPlayer *p, room->getAllPlayers()) {
                            if (p->isDead() || !p->hasSkill(this)) continue;
                            room->sendCompulsoryTriggerLog(p, objectName(), true, true);
                            n++;
                        }
                        if (x == n) continue;
                        LogMessage log;
                        log.type = "#XingWeifeng";
                        log.from = player;
                        log.arg = QString::number(x);
                        log.arg2 = QString::number(n);
                        room->sendLog(log);

                        damage.damage = n;
                        data = QVariant::fromValue(damage);
                    } else {
                        foreach (ServerPlayer *p, room->getAllPlayers()) {
                            if (p->isDead() || !p->hasSkill(this) || player->isKongcheng()) continue;
                            room->sendCompulsoryTriggerLog(p, objectName(), true, true);

                            int id = room->askForCardChosen(p, player, "he", objectName(), false);
                            CardMoveReason reason(CardMoveReason::S_REASON_EXTRACTION, p->objectName());
                            room->obtainCard(p, Sanguosha->getCard(id), reason, room->getCardPlace(id) != Player::PlaceHand);
                        }
                    }
                }
            }
        } else {
            if (event == EventPhaseStart) {
                if (player->isDead() || !player->hasSkill(this)) return false;
                if (player->getPhase() != Player::Start) return false;
            } else if (event == Death) {
                ServerPlayer *who = data.value<DeathStruct>().who;
                if (who != player || !who->hasSkill(this)) return false;
            }

            bool flag = false;
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (hasJuMark(p)) {
                    flag = true;
                    break;
                }
            }
            if (!flag) return false;

            room->sendCompulsoryTriggerLog(player, objectName(), true, true);

            foreach (ServerPlayer *p, room->getAllPlayers()) {
                foreach (QString mark, p->getMarkNames()) {
                    if (mark.startsWith("&xingju") && p->getMark(mark) > 0)
                        p->loseAllMarks(mark);
                }
            }
        }
        return false;
    }
private:
    bool hasJuMark(ServerPlayer *player) const
    {
        foreach (QString mark, player->getMarkNames()) {
            if (mark.startsWith("&xingju") && player->getMark(mark) > 0)
                return true;
        }
        return false;
    }
};

XingZhilveSlashCard::XingZhilveSlashCard()
{
    mute = true;
    m_skillName = "xingzhilve";
}

bool XingZhilveSlashCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
	Card *slash = Sanguosha->cloneCard("slash");
    slash->setSkillName("_xingzhilve");
    slash->deleteLater();
    return slash->targetFilter(targets, to_select, Self);
}

void XingZhilveSlashCard::onUse(Room *room, CardUseStruct &card_use) const
{
    if (card_use.from->isDead()) return;
	Card *slash = Sanguosha->cloneCard("slash");
    slash->setSkillName("_xingzhilve");
    slash->deleteLater();
    room->useCard(CardUseStruct(slash, card_use.from, card_use.to), false);
}

XingZhilveCard::XingZhilveCard()
{
    target_fixed = true;
}

void XingZhilveCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    room->loseHp(HpLostStruct(source, 1, "xingzhilve", source));
    if (source->isDead()) return;
    room->addMaxCards(source, 1);

    QStringList choices;
    if (room->canMoveField())
        choices << "move";
    choices << "draw";

    if (room->askForChoice(source, "xingzhilve", choices.join("+")) == "move")
        room->moveField(source, "xingzhilve");
    else {
        source->drawCards(1, "xingzhilve");
        if (source->isDead()) return;

		Card *slash = Sanguosha->cloneCard("slash");
        slash->setSkillName("_xingzhilve");
        slash->deleteLater();

        QList<ServerPlayer *> targets;
        foreach (ServerPlayer *p, room->getOtherPlayers(source)) {
            if (source->canSlash(p, slash, false))
                targets << p;
        }
        if (targets.isEmpty()) return;
        if (!room->askForUseCard(source, "@@xingzhilve!", "@xingzhilve")) {
            ServerPlayer *target = targets.at(qrand() % targets.length());
            room->useCard(CardUseStruct(slash, source, target), false);
        }
    }
}

class XingZhilve : public ZeroCardViewAsSkill
{
public:
    XingZhilve() : ZeroCardViewAsSkill("xingzhilve")
    {
        response_pattern = "@@xingzhilve!";
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("XingZhilveCard");
    }

    const Card *viewAs() const
    {
        if (Sanguosha->currentRoomState()->getCurrentCardUsePattern() == "@@xingzhilve!")
            return new XingZhilveSlashCard;
        return new XingZhilveCard;
    }
};

XingZhiyanCard::XingZhiyanCard()
{
    handling_method = Card::MethodNone;
    will_throw = false;
}

bool XingZhiyanCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    if(getSubcards().isEmpty()) return false;
	return targets.isEmpty() && to_select != Self;
}

bool XingZhiyanCard::targetsFeasible(const QList<const Player *> &targets, const Player *) const
{
    return !targets.isEmpty()||getSubcards().isEmpty();
}

void XingZhiyanCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &tos) const
{
    if(getSubcards().isEmpty()){
		if (source->isDead()) return;
		room->addPlayerMark(source, "xingzhiyan_draw-PlayClear");
		int draw = source->getMaxHp()-source->getHandcardNum();
		if (draw <= 0) return;
		source->drawCards(draw, "xingzhiyan");
	}else{
		room->addPlayerMark(source, "xingzhiyan_give-PlayClear");
		CardMoveReason reason(CardMoveReason::S_REASON_GIVE, source->objectName(), tos.first()->objectName(), "xingzhiyan", QString());
		room->obtainCard(tos.first(), this, reason, false);
	}
}

class XingZhiyan : public ViewAsSkill
{
public:
    XingZhiyan() : ViewAsSkill("xingzhiyan")
    {
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        if (Self->getMark("xingzhiyan_give-PlayClear")<1)
            return selected.length()<(Self->getHandcardNum()-Self->getHp())&&!to_select->isEquipped();
        return false;
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
		if(cards.isEmpty()){
			if(Self->getMark("xingzhiyan_draw-PlayClear")<1&&Self->getMaxHp()>Self->getHandcardNum())
				return new XingZhiyanCard;
		}else{
			if(cards.length()==Self->getHandcardNum()-Self->getHp()&&Self->getMark("xingzhiyan_give-PlayClear")<1){
				XingZhiyanCard *c = new XingZhiyanCard;
				c->addSubcards(cards);
				return c;
			}
		}
		return NULL;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return (player->getMark("xingzhiyan_draw-PlayClear")<1&&player->getMaxHp()>player->getHandcardNum())
		||(player->getMark("xingzhiyan_give-PlayClear")<1&&player->getHandcardNum()>player->getHp());
    }
};

class XingZhiyanPro : public ProhibitSkill
{
public:
    XingZhiyanPro() : ProhibitSkill("#xingzhiyan-pro")
    {
    }

    bool isProhibited(const Player *from, const Player *to, const Card *card, const QList<const Player *> &) const
    {
        return from->getMark("xingzhiyan_draw-PlayClear") > 0 && from != to && !card->isKindOf("SkillCard");
    }
};

XingJinfanCard::XingJinfanCard()
{
    will_throw = false;
    target_fixed = true;
    handling_method = Card::MethodNone;
}

void XingJinfanCard::use(Room *, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    source->addToPile("&xingling", this);
}

class XingJinfanVS : public ViewAsSkill
{
public:
    XingJinfanVS(const QString &xingjinfan_skill) : ViewAsSkill(xingjinfan_skill), xingjinfan_skill(xingjinfan_skill)
    {
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        QStringList suits;
        foreach (int id, Self->getPile("&xingling"))
            suits << Sanguosha->getCard(id)->getSuitString();
        foreach (const Card *c, selected)
            suits << c->getSuitString();
        return !to_select->isEquipped() && !suits.contains(to_select->getSuitString());
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (cards.isEmpty()) return NULL;

        XingJinfanCard *c = new XingJinfanCard;
        c->addSubcards(cards);
        return c;
    }

    bool isEnabledAtPlay(const Player *) const
    {
        return false;
    }

    bool isEnabledAtResponse(const Player *, const QString &pattern) const
    {
        return pattern == "@@" + xingjinfan_skill;
    }

private:
    QString xingjinfan_skill;
};

class XingJinfan : public TriggerSkill
{
public:
    XingJinfan() : TriggerSkill("xingjinfan")
    {
        events << EventPhaseStart << CardsMoveOneTime;
        view_as_skill = new XingJinfanVS("xingjinfan");
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() != Player::Discard || player->isKongcheng()) return false;
            room->askForUseCard(player, "@@xingjinfan", "@xingjinfan");
        } else {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.from == player && move.from_pile_names.contains("&xingling")) {
                for (int i = 0; i < move.card_ids.length(); i++) {
                    if (move.from_pile_names.at(i) == "&xingling") {
                        QList<int> list;
                        foreach (int id, room->getDrawPile()) {
                            if (Sanguosha->getCard(id)->getSuit() == Sanguosha->getCard(move.card_ids.at(i))->getSuit())
                                list << id;
                        }
                        if (list.isEmpty()) continue;
                        room->sendCompulsoryTriggerLog(player, objectName(), true, true);
                        int id = list.at(qrand() % list.length());
                        room->obtainCard(player, id, true);
                    }
                }
            }
        }
        return false;
    }
};

class XingJinfanLose : public TriggerSkill
{
public:
    XingJinfanLose(const QString &xingjinfan_skill) : TriggerSkill("#" + xingjinfan_skill +"-lose"), xingjinfan_skill(xingjinfan_skill)
    {
        events << EventLoseSkill;
    }

    bool trigger(TriggerEvent, Room *, ServerPlayer *player, QVariant &data) const
    {
        if (data.toString() != xingjinfan_skill) return false;
        if (player->getPile("&xingling").isEmpty()) return  false;
        player->clearOnePrivatePile("&xingling");
        return false;
    }

private:
    QString xingjinfan_skill;
};

class XingSheque : public TriggerSkill
{
public:
    XingSheque() : TriggerSkill("xingsheque")
    {
        events << PreChangeSlash << EventPhaseProceeding;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if(event==PreChangeSlash){
			CardUseStruct use = data.value<CardUseStruct>();
			if (player->hasFlag("XingshequeSlash")&&use.card->hasFlag("SlashIgnoreArmor")) {
				room->broadcastSkillInvoke("xingsheque");
				room->notifySkillInvoked(player, "xingsheque");
	
				LogMessage log;
				log.type = "#InvokeSkill";
				log.from = player;
				log.arg = "xingsheque";
				room->sendLog(log);
	
				player->setFlags("-XingshequeSlash");
			}
		}else if(player->getPhase()==Player::Start){
			foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
				if (player->isDead() || player->getEquips().isEmpty()) break;
				if (p->isDead() || !p->hasSkill(this)) continue;
				if (!p->canSlash(player, NULL, false)) continue;
				p->setFlags("XingshequeSlash");
				room->askForUseSlashTo(p,player,"@xingsheque:"+player->objectName(),false,false,false,NULL,NULL,"SlashIgnoreArmor");
				p->setFlags("-XingshequeSlash");
			}
		}
        return false;
    }
};

class SecondXingJinfan : public TriggerSkill
{
public:
    SecondXingJinfan() : TriggerSkill("secondxingjinfan")
    {
        events << EventPhaseStart << CardsMoveOneTime;
        view_as_skill = new XingJinfanVS("secondxingjinfan");
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() == Player::Discard && !player->isKongcheng())
                room->askForUseCard(player, "@@secondxingjinfan", "@xingjinfan");
            else if (player->getPhase() == Player::RoundStart && !player->getPile("&xingling").isEmpty()) {
                room->sendCompulsoryTriggerLog(player, objectName(), true, true);
                LogMessage log;
                log.type = "$KuangbiGet";
                log.from = player;
                log.arg = "&xingling";
                log.card_str = IntList2StringList(player->getPile("&xingling")).join("+");
                room->sendLog(log);
                DummyCard ling(player->getPile("&xingling"));
                room->obtainCard(player, &ling, true);
            }
        } else {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.from == player && move.from_pile_names.contains("&xingling") && !move.from->hasFlag("CurrentPlayer")) {
                for (int i = 0; i < move.card_ids.length(); i++) {
                    if (move.from_pile_names.at(i) == "&xingling") {
                        QList<int> list;
                        foreach (int id, room->getDrawPile()) {
                            if (Sanguosha->getCard(id)->getSuit() == Sanguosha->getCard(move.card_ids.at(i))->getSuit())
                                list << id;
                        }
                        if (list.isEmpty()) continue;
                        room->sendCompulsoryTriggerLog(player, objectName(), true, true);
                        int id = list.at(qrand() % list.length());
                        room->obtainCard(player, id, true);
                    }
                }
            }
        }
        return false;
    }
};



mobileStarPackage::mobileStarPackage()
    : Package("mobileStar")
{
    General *xingzhangliao = new General(this, "xingzhangliao", "qun", 4);
    xingzhangliao->addSkill(new XingWeifeng);

    General *xingzhanghe = new General(this, "xingzhanghe", "qun", 4);
    xingzhanghe->addSkill(new XingZhilve);
    xingzhanghe->addSkill(new SlashNoDistanceLimitSkill("xingzhilve"));
    related_skills.insertMulti("xingzhilve", "#xingzhilve-slash-ndl");
    addMetaObject<XingZhilveCard>();
    addMetaObject<XingZhilveSlashCard>();

    General *xingxuhuang = new General(this, "xingxuhuang", "qun", 4);
    xingxuhuang->addSkill(new XingZhiyan);
    xingxuhuang->addSkill(new XingZhiyanPro);
    related_skills.insertMulti("xingzhiyan", "#xingzhiyan-pro");
    addMetaObject<XingZhiyanCard>();

    General *xingganning = new General(this, "xingganning", "qun", 4);
    xingganning->addSkill(new XingJinfan);
    xingganning->addSkill(new XingJinfanLose("xingjinfan"));
    xingganning->addSkill(new XingSheque);
    related_skills.insertMulti("xingjinfan", "#xingjinfan-lose");
    addMetaObject<XingJinfanCard>();

    General *second_xingganning = new General(this, "second_xingganning", "qun", 4);
    second_xingganning->addSkill(new SecondXingJinfan);
    second_xingganning->addSkill(new XingJinfanLose("secondxingjinfan"));
    second_xingganning->addSkill("xingsheque");
    related_skills.insertMulti("secondxingjinfan", "#secondxingjinfan-lose");









}
ADD_PACKAGE(mobileStar)

class Gongao : public TriggerSkill
{
public:
    Gongao() : TriggerSkill("gongao")
    {
        events << Death;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        room->broadcastSkillInvoke(objectName());
        room->sendCompulsoryTriggerLog(player, objectName());
        room->gainMaxHp(player, 1, objectName());
        room->recover(player, RecoverStruct("gongao", player));
        return false;
    }
};

class Juyi : public PhaseChangeSkill
{
public:
    Juyi() : PhaseChangeSkill("juyi")
    {
        frequency = Wake;
        waked_skills = "benghuai,weizhong";
    }

    bool canWake(TriggerEvent, ServerPlayer *player, QVariant &, Room *room) const
    {
        if (player->getPhase() != Player::Start || player->getMark(objectName()) > 0) return false;
        if (player->canWake(objectName())) return true;
        if (player->isWounded() && player->getMaxHp() > player->aliveCount()) {
            LogMessage log;
            log.type = "#JuyiWake";
            log.from = player;
            log.arg = QString::number(player->getMaxHp());
            log.arg2 = QString::number(player->aliveCount());
            log.arg3 = objectName();
            room->sendLog(log);
            return true;
        }
        return false;
    }

    bool onPhaseChange(ServerPlayer *zhugedan, Room *room) const
    {
        zhugedan->peiyin(objectName());
        room->notifySkillInvoked(zhugedan, objectName());
        room->doSuperLightbox(zhugedan, "juyi");

        room->setPlayerMark(zhugedan, "juyi", 1);
        if (room->changeMaxHpForAwakenSkill(zhugedan, 0, objectName())) {
            int diff = zhugedan->getHandcardNum() - zhugedan->getMaxHp();
            if (diff < 0)
                room->drawCards(zhugedan, -diff, objectName());
            if (zhugedan->getMark("juyi") == 1)
                room->handleAcquireDetachSkills(zhugedan, "benghuai|weizhong");
        }

        return false;
    }
};

class Weizhong : public TriggerSkill
{
public:
    Weizhong() : TriggerSkill("weizhong")
    {
        events << MaxHpChanged;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        room->broadcastSkillInvoke(objectName());
        room->sendCompulsoryTriggerLog(player, objectName());

        player->drawCards(1, objectName());
        return false;
    }
};

ZhoufuCard::ZhoufuCard()
{
    will_throw = false;
    handling_method = Card::MethodNone;
}

bool ZhoufuCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && to_select != Self && to_select->getPile("incantation").isEmpty();
}

void ZhoufuCard::use(Room *, ServerPlayer *source, QList<ServerPlayer *> &targets) const
{
    ServerPlayer *target = targets.first();
    target->tag["ZhoufuSource" + QString::number(getEffectiveId())] = QVariant::fromValue(source);
    target->addToPile("incantation", this);
}

class ZhoufuViewAsSkill : public OneCardViewAsSkill
{
public:
    ZhoufuViewAsSkill() : OneCardViewAsSkill("zhoufu")
    {
        filter_pattern = ".|.|.|hand";
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("ZhoufuCard");
    }

    const Card *viewAs(const Card *originalcard) const
    {
        Card *card = new ZhoufuCard;
        card->addSubcard(originalcard);
        return card;
    }
};

class Zhoufu : public TriggerSkill
{
public:
    Zhoufu() : TriggerSkill("zhoufu")
    {
        events << StartJudge << EventPhaseChanging;
        view_as_skill = new ZhoufuViewAsSkill;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->getPile("incantation").length() > 0;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == StartJudge) {
            int card_id = player->getPile("incantation").first();

            JudgeStruct *judge = data.value<JudgeStruct *>();
            judge->card = Sanguosha->getCard(card_id);

            LogMessage log;
            log.type = "$ZhoufuJudge";
            log.from = player;
            log.arg = objectName();
            log.card_str = QString::number(judge->card->getEffectiveId());
            room->sendLog(log);

            room->moveCardTo(judge->card, NULL, judge->who, Player::PlaceJudge,
                CardMoveReason(CardMoveReason::S_REASON_JUDGE,
                judge->who->objectName(),
                QString(), QString(), judge->reason), true);
            judge->updateResult();
            room->setTag("SkipGameRule", true);
        } else {
            PhaseChangeStruct change = data.value<PhaseChangeStruct>();
            if (change.to == Player::NotActive) {
                int id = player->getPile("incantation").first();
                ServerPlayer *zhangbao = player->tag["ZhoufuSource" + QString::number(id)].value<ServerPlayer *>();
                if (zhangbao && zhangbao->isAlive())
                    zhangbao->obtainCard(Sanguosha->getCard(id));
            }
        }
        return false;
    }
};

class Yingbing : public TriggerSkill
{
public:
    Yingbing() : TriggerSkill("yingbing")
    {
        events << StartJudge;
        frequency = Frequent;
    }

    int getPriority(TriggerEvent) const
    {
        return -1;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        JudgeStruct *judge = data.value<JudgeStruct *>();
        int id = judge->card->getEffectiveId();
        ServerPlayer *zhangbao = player->tag["ZhoufuSource" + QString::number(id)].value<ServerPlayer *>();
        if (zhangbao && TriggerSkill::triggerable(zhangbao)
            && zhangbao->askForSkillInvoke(this, data)) {
            room->broadcastSkillInvoke(objectName());
            zhangbao->drawCards(2, "yingbing");
        }
        return false;
    }
};

XuejiCard::XuejiCard()
{
}

bool XuejiCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return Self->inMyAttackRange(to_select, subcards) && targets.length() < Self->getLostHp() && to_select != Self;
}

void XuejiCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const
{
    DamageStruct damage;
    damage.from = source;
    damage.reason = "xueji";

    foreach (ServerPlayer *p, targets) {
        damage.to = p;
        room->damage(damage);
    }
    foreach (ServerPlayer *p, targets) {
        if (p->isAlive())
            p->drawCards(1, "xueji");
    }
}

class Xueji : public OneCardViewAsSkill
{
public:
    Xueji() : OneCardViewAsSkill("xueji")
    {
        filter_pattern = ".|red!";
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getLostHp() > 0 && player->canDiscard(player, "he") && !player->hasUsed("XuejiCard");
    }

    const Card *viewAs(const Card *originalcard) const
    {
        XuejiCard *first = new XuejiCard;
        first->addSubcard(originalcard->getId());
        first->setSkillName(objectName());
        return first;
    }
};

class Huxiao : public TargetModSkill
{
public:
    Huxiao() : TargetModSkill("huxiao")
    {
    }

    int getResidueNum(const Player *from, const Card *, const Player *) const
    {
        if (from->hasSkill(this))
            return from->getMark("huxiao-PlayClear");
        return 0;
    }
};

class HuxiaoCount : public TriggerSkill
{
public:
    HuxiaoCount() : TriggerSkill("#huxiao-count")
    {
        events << CardOffset;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == CardOffset) {
            CardEffectStruct effect = data.value<CardEffectStruct>();
            if (player->getPhase() == Player::Play&&effect.card->isKindOf("Slash"))
                room->addPlayerMark(player, "huxiao-PlayClear");
        }
        return false;
    }
};

class Wuji : public PhaseChangeSkill
{
public:
    Wuji() : PhaseChangeSkill("wuji")
    {
        frequency = Wake;
    }

    bool canWake(TriggerEvent, ServerPlayer *player, QVariant &, Room *room) const
    {
        if (player->getPhase() != Player::Finish || player->getMark(objectName()) > 0) return false;
        if (player->canWake(objectName())) return true;
        if (player->getMark("damage_point_round") >= 3) {
            LogMessage log;
            log.type = "#WujiWake";
            log.from = player;
            log.arg = QString::number(player->getMark("damage_point_round"));
            log.arg2 = objectName();
            room->sendLog(log);
            return true;
        }
        return false;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        room->notifySkillInvoked(player, objectName());
        room->broadcastSkillInvoke(objectName());
        room->doSuperLightbox(player, "wuji");

        room->setPlayerMark(player, "wuji", 1);
        if (room->changeMaxHpForAwakenSkill(player, 1, objectName())) {
            room->recover(player, RecoverStruct("wuji", player));
            if (player->getMark("wuji") == 1)
                room->detachSkillFromPlayer(player, "huxiao");
        }

        return false;
    }
};

class XingwuRecord : public TriggerSkill
{
public:
    XingwuRecord() : TriggerSkill("#xingwu")
    {
        events << PreCardUsed;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent triggerEvent, Room *, ServerPlayer *player, QVariant &data) const
    {
        const Card *card = NULL;
        if (triggerEvent == PreCardUsed)
            card = data.value<CardUseStruct>().card;
        
        if (card && card->getTypeId() != Card::TypeSkill && card->getHandlingMethod() == Card::MethodUse) {
            int n = player->getMark("xingwu");
            if (card->isBlack())
                n |= 1;
            else if (card->isRed())
                n |= 2;
            player->setMark("xingwu", n);
        }
        return false;
    }
};

class Xingwu : public TriggerSkill
{
public:
    Xingwu() : TriggerSkill("xingwu")
    {
        events << EventPhaseStart << CardsMoveOneTime;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == EventPhaseStart) {
            if (player->getPhase() == Player::Discard) {
                int n = player->getMark(objectName());
                bool red_avail = ((n & 2) == 0), black_avail = ((n & 1) == 0);
                if (player->isKongcheng() || (!red_avail && !black_avail))
                    return false;
                QString pattern = ".|.|.|hand";
                if (red_avail != black_avail)
                    pattern = QString(".|%1|.|hand").arg(red_avail ? "red" : "black");
                const Card *card = room->askForCard(player, pattern, "@xingwu", QVariant(), Card::MethodNone);
                if (card) {
                    room->notifySkillInvoked(player, objectName());
                    room->broadcastSkillInvoke(objectName(), 1);

                    LogMessage log;
                    log.type = "#InvokeSkill";
                    log.from = player;
                    log.arg = objectName();
                    room->sendLog(log);

                    player->addToPile(objectName(), card);
                }
            } else if (player->getPhase() == Player::RoundStart) {
                player->setMark(objectName(), 0);
            }
        } else if (triggerEvent == CardsMoveOneTime) {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.to == player && move.to_place == Player::PlaceSpecial && player->getPile(objectName()).length() >= 3) {
                player->clearOnePrivatePile(objectName());
                QList<ServerPlayer *> males;
                foreach (ServerPlayer *p, room->getAlivePlayers()) {
                    if (p->isMale())
                        males << p;
                }
                if (males.isEmpty()) return false;

                ServerPlayer *target = room->askForPlayerChosen(player, males, objectName(), "@xingwu-choose");
                room->broadcastSkillInvoke(objectName(), 2);
                room->damage(DamageStruct(objectName(), player, target, 2));

                if (!player->isAlive()) return false;
                QList<const Card *> equips = target->getEquips();
                if (!equips.isEmpty()) {
                    DummyCard *dummy = new DummyCard;
                    foreach (const Card *equip, equips) {
                        if (player->canDiscard(target, equip->getEffectiveId()))
                            dummy->addSubcard(equip);
                    }
                    if (dummy->subcardsLength() > 0)
                        room->throwCard(dummy, target, player);
                    delete dummy;
                }
            }
        }
        return false;
    }
};

class Luoyan : public TriggerSkill
{
public:
    Luoyan(const QString &luoyan) : TriggerSkill(luoyan), luoyan(luoyan)
    {
        events << CardsMoveOneTime << EventAcquireSkill << EventLoseSkill;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == EventLoseSkill && data.toString() == objectName()) {
            player->setMark(luoyan + "_help", 0);
            room->sendCompulsoryTriggerLog(player, objectName(), true, true);
            QString skills = "-tianxiang|-liuli";
            if (luoyan == "olluoyan")
                skills = "-oltianxiang|-liuli";

            room->handleAcquireDetachSkills(player, skills, true);
        } else if (triggerEvent == EventAcquireSkill && data.toString() == objectName()) {
            if (!player->getPile("xingwu").isEmpty()) {
                player->setMark(luoyan + "_help", 1);
                room->sendCompulsoryTriggerLog(player, objectName(), true, true);

                QString skills = "tianxiang|liuli";
                if (luoyan == "olluoyan")
                    skills = "oltianxiang|liuli";

                room->handleAcquireDetachSkills(player, skills);
            }
        } else if (triggerEvent == CardsMoveOneTime && player->isAlive() && player->hasSkill(this, true)) {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.to == player && move.to_place == Player::PlaceSpecial && move.to_pile_name == "xingwu") {
                if (!player->getPile("xingwu").isEmpty() && player->getMark(luoyan + "_help") <= 0) {
                    player->setMark(luoyan + "_help", 1);
                    room->sendCompulsoryTriggerLog(player, objectName(), true, true);

                    QString skills = "tianxiang|liuli";
                    if (luoyan == "olluoyan")
                        skills = "oltianxiang|liuli";

                    room->handleAcquireDetachSkills(player, skills);
                }
            } else if (move.from == player && move.from_places.contains(Player::PlaceSpecial)
                && move.from_pile_names.contains("xingwu")) {
                if (player->getPile("xingwu").isEmpty() && player->getMark(luoyan + "_help") > 0) {
                    player->setMark(luoyan + "_help", 0);
                    room->sendCompulsoryTriggerLog(player, objectName(), true, true);

                    QString skills = "-tianxiang|-liuli";
                    if (luoyan == "olluoyan")
                        skills = "-oltianxiang|-liuli";

                    room->handleAcquireDetachSkills(player, skills, true);
                }
            }
        }
        return false;
    }

private:
    QString luoyan;
};

class MobileQizhou : public TriggerSkill
{
public:
    MobileQizhou() : TriggerSkill("mobileqizhou")
    {
        events << CardsMoveOneTime << EventAcquireSkill;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        bool flag = false;
        if (event == CardsMoveOneTime) {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.from == player && move.from_places.contains(Player::PlaceEquip))
                flag = true;
            if (move.to == player && move.to_place == Player::PlaceEquip)
                flag = true;
        } else {
            if (data.toString() == objectName())
                flag = true;
        }

        if (flag) {
            int n = QizhouNum(player);
			QStringList get_or_lose, skills = player->property("mobileqizhou_skills").toStringList();
            if (QizhouNum(player) >= 1 && !player->hasSkill("nosyingzi", true) && !skills.contains("nosyingzi")) {
                skills << "nosyingzi";
                room->setPlayerProperty(player, "mobileqizhou_skills", skills);
                get_or_lose << "nosyingzi";
            }
            if (n < 1 && player->hasSkill("nosyingzi", true) && skills.contains("nosyingzi")) {
                skills.removeOne("nosyingzi");
                room->setPlayerProperty(player, "mobileqizhou_skills", skills);
                get_or_lose << "-nosyingzi";
            }
            if (n >= 2 && !player->hasSkill("qixi", true) && !skills.contains("qixi")) {
                skills << "qixi";
                room->setPlayerProperty(player, "mobileqizhou_skills", skills);
                get_or_lose << "qixi";
            }
            if (n < 2 && player->hasSkill("qixi", true) && skills.contains("qixi")) {
                skills.removeOne("qixi");
                room->setPlayerProperty(player, "mobileqizhou_skills", skills);
                get_or_lose << "-qixi";
            }
            if (n >= 3 && !player->hasSkill("xuanfeng", true) && !skills.contains("xuanfeng")) {
                skills << "xuanfeng";
                room->setPlayerProperty(player, "mobileqizhou_skills", skills);
                get_or_lose << "xuanfeng";
            }
            if (n < 3 && player->hasSkill("xuanfeng", true) && skills.contains("xuanfeng")) {
                skills.removeOne("xuanfeng");
                room->setPlayerProperty(player, "mobileqizhou_skills", skills);
                get_or_lose << "-xuanfeng";
            }
            if (!get_or_lose.isEmpty()) {
                room->sendCompulsoryTriggerLog(player, objectName(), true, true);
                room->handleAcquireDetachSkills(player, get_or_lose);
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
};

class MobileQizhouLose : public TriggerSkill
{
public:
    MobileQizhouLose() : TriggerSkill("#mobileqizhou-lose")
    {
        events << EventLoseSkill;
        frequency = Compulsory;
    }
    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (data.toString() != "mobileqizhou") return false;
        QStringList new_list, skills = player->property("mobileqizhou_skills").toStringList();
        room->setPlayerProperty(player, "mobileqizhou_skills", QStringList());
        foreach (QString str, skills) {
            if (player->hasSkill(str, true))
                new_list << "-" + str;
        }
        if (new_list.isEmpty()) return false;
        room->handleAcquireDetachSkills(player, new_list);
        return false;
    }
};

MobileShanxiCard::MobileShanxiCard()
{
    handling_method = Card::MethodDiscard;
}

void MobileShanxiCard::onEffect(CardEffectStruct &effect) const
{
    int n = qMin(effect.to->getCards("he").length(), effect.from->getHp());
    if (n > 0) {
        Room *room = effect.from->getRoom();

        QList<int> cards;

        for (int i = 0; i < n; ++i) {
			if(effect.to->getCardCount()<=i) break;
            int id = room->askForCardChosen(effect.from, effect.to, "he", "mobileshanxi", false, Card::MethodNone, cards, i>0);
            if(id<0) break;
			cards << id;
        }

        DummyCard dummy(cards);
        effect.to->addToPile("mobileshanxi", &dummy, false);

        // for record
        if (!effect.to->tag.contains("mobileshanxi") || !effect.to->tag.value("mobileshanxi").canConvert(QVariant::Map))
            effect.to->tag["mobileshanxi"] = QVariantMap();

        QVariantMap vm = effect.to->tag["mobileshanxi"].toMap();
        foreach (int id, cards)
            vm[QString::number(id)] = effect.from->objectName();

        effect.to->tag["mobileshanxi"] = vm;
    }
}

class MobileShanxiVS :public OneCardViewAsSkill
{
public:
    MobileShanxiVS() :OneCardViewAsSkill("mobileshanxi")
    {
        filter_pattern = "BasicCard|red!";
        response_pattern = "@@mobileshanxi";
    }

    const Card *viewAs(const Card *originalCard) const
    {
        MobileShanxiCard *card = new MobileShanxiCard;
        card->addSubcard(originalCard);
        return card;
    }
};

class MobileShanxi : public PhaseChangeSkill
{
public:
    MobileShanxi() : PhaseChangeSkill("mobileshanxi")
    {
        view_as_skill = new MobileShanxiVS;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Play || !player->canDiscard(player, "h")) return false;
        room->askForUseCard(player, "@@mobileshanxi", "@mobileshanxi", -1, Card::MethodDiscard);
        return false;
    }
};

class MobileShanxiGet : public TriggerSkill
{
public:
    MobileShanxiGet() : TriggerSkill("#mobileshanxi-get")
    {
        events << EventPhaseChanging << Death;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == EventPhaseChanging) {
            if (data.value<PhaseChangeStruct>().to != Player::NotActive)
                return false;
        } else if (triggerEvent == Death) {
            DeathStruct death = data.value<DeathStruct>();
            if (death.who != player)
                return false;
        }

        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->tag.contains("mobileshanxi")) {
                QVariantMap vm = p->tag.value("mobileshanxi", QVariantMap()).toMap();
                if (vm.values().contains(player->objectName())) {
                    QList<int> to_obtain;
                    foreach (const QString &key, vm.keys()) {
                        if (vm.value(key) == player->objectName())
                            to_obtain << key.toInt();
                    }

                    DummyCard dummy(to_obtain);
                    room->obtainCard(p, &dummy, false);

                    foreach (int id, to_obtain)
                        vm.remove(QString::number(id));

                    p->tag["mobileshanxi"] = vm;
                }
            }
        }
        return false;
    }
};

LuanzhanCard::LuanzhanCard()
{
    mute = true;
}

bool LuanzhanCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    int n = Self->getMark("luanzhan_target_num-Clear");
    return targets.length() < n && to_select->hasFlag("luanzhan_canchoose");
}

void LuanzhanCard::onUse(Room *room, CardUseStruct &card_use) const
{
    foreach (ServerPlayer *p, card_use.to)
        room->setPlayerFlag(p, "luanzhan_extratarget");
}

class LuanzhanVS : public ZeroCardViewAsSkill
{
public:
    LuanzhanVS() : ZeroCardViewAsSkill("luanzhan")
    {
    }

    bool isEnabledAtPlay(const Player *) const
    {
        return false;
    }

    bool isEnabledAtResponse(const Player *, const QString &pattern) const
    {
        return pattern.contains("@@luanzhan");
    }

    const Card *viewAs() const
    {
        QString pattern = Sanguosha->currentRoomState()->getCurrentCardUsePattern();
        if (pattern=="@@luanzhan1")
            return new ExtraCollateralCard;
        return new LuanzhanCard;
    }
};

class Luanzhan : public TriggerSkill
{
public:
    Luanzhan() : TriggerSkill("luanzhan")
    {
        events << TargetSpecified << CardUsed;
        view_as_skill = new LuanzhanVS;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (event == CardUsed) {
            int n = player->getMark("&luanzhanMark") + player->getMark("luanzhanMark");
            if (use.to.length()>=n) return false;
            if (!(use.card->isBlack() && use.card->isNDTrick())) return false;
			if(use.card->targetFixed()){
                bool canextra = false;
                foreach (ServerPlayer *p, room->getAlivePlayers()) {
                    if (use.to.contains(p) || player->isProhibited(p, use.card)) continue;
                    room->setPlayerFlag(p, "luanzhan_canchoose");
                    canextra = true;
                }
                if (!canextra) return false;
                player->tag["luanzhanData"] = data;
                room->setPlayerMark(player, "luanzhan_target_num-Clear", n);
                if (!room->askForUseCard(player, "@@luanzhan", QString("@luanzhan:%1::%2").arg(use.card->objectName()).arg(n)))
                    return false;
                LogMessage log;
                foreach(ServerPlayer *p, room->getAlivePlayers()) {
                    room->setPlayerFlag(p, "-luanzhan_canchoose");
                    if (p->hasFlag("luanzhan_extratarget")) {
                        room->setPlayerFlag(p,"-luanzhan_extratarget");
                        use.to.append(p);
                        log.to << p;
						room->doAnimate(QSanProtocol::S_ANIMATE_INDICATE, player->objectName(), p->objectName());
                    }
                }
                if (log.to.isEmpty()) return false;
                log.type = "#QiaoshuiAdd";
                log.from = player;
                log.card_str = use.card->toString();
                log.arg = "luanzhan";
                room->sendLog(log);
                room->sortByActionOrder(use.to);
                data = QVariant::fromValue(use);
			}
        } else {
            if (!use.card->isKindOf("Slash") && !(use.card->isBlack() && use.card->isNDTrick())) return false;
            int n = player->getMark("&luanzhanMark") + player->getMark("luanzhanMark");
            if (use.to.length() < n) {
                room->setPlayerMark(player, "&luanzhanMark", 0);
                room->setPlayerMark(player, "luanzhanMark", 0);
            }
        }
        return false;
    }
};

class LuanzhanTargetMod : public TargetModSkill
{
public:
    LuanzhanTargetMod() : TargetModSkill("#luanzhan-target")
    {
        frequency = NotFrequent;
        pattern = ".";
    }

    int getExtraTargetNum(const Player *from, const Card *card) const
    {
        if (from->hasSkill("luanzhan") && (card->isKindOf("Slash") || (card->isBlack() && card->isNDTrick())))
            return from->getMark("&luanzhanMark") + from->getMark("luanzhanMark");
        return 0;
    }
};

class LuanzhanMark : public TriggerSkill
{
public:
    LuanzhanMark() : TriggerSkill("#luanzhan-mark")
    {
        events << PreDamageDone;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (damage.from && damage.from->isAlive()) {
            if (damage.from->hasSkill("luanzhan", true) || damage.from->hasSkill("olluanzhan", true))
                room->addPlayerMark(damage.from, "&luanzhanMark");
            else
                room->addPlayerMark(damage.from, "luanzhanMark");
        }
        if (damage.to && damage.to->isAlive()) {
            if (damage.to->hasSkill("olluanzhan", true))
                room->addPlayerMark(damage.to, "&luanzhanMark");
            else
                room->addPlayerMark(damage.to, "olluanzhanMark");
        }
        return false;
    }
};

class Shenxian : public TriggerSkill
{
public:
    Shenxian() : TriggerSkill("shenxian")
    {
        events << CardsMoveOneTime;
        frequency = Frequent;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (!player->hasFlag("CurrentPlayer")&&(move.from_places.contains(Player::PlaceHand)||move.from_places.contains(Player::PlaceEquip))
            &&move.from!=player&&move.from->isAlive()&&(move.reason.m_reason&CardMoveReason::S_MASK_BASIC_REASON)==CardMoveReason::S_REASON_DISCARD) {
            foreach (int id, move.card_ids) {
                if (Sanguosha->getCard(id)->getTypeId() == Card::TypeBasic) {
                    if (room->askForSkillInvoke(player, objectName(), data)) {
                        room->broadcastSkillInvoke(objectName());
                        player->drawCards(1, "shenxian");
                    }
                    break;
                }
            }
        }
        return false;
    }
};

QiangwuCard::QiangwuCard()
{
    target_fixed = true;
}

void QiangwuCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    JudgeStruct judge;
    judge.pattern = ".";
    judge.who = source;
    judge.reason = "qiangwu";
    judge.play_animation = false;
    room->judge(judge);

    room->setPlayerMark(source, "qiangwu-Clear", judge.card->getNumber());
}

class QiangwuViewAsSkill : public ZeroCardViewAsSkill
{
public:
    QiangwuViewAsSkill() : ZeroCardViewAsSkill("qiangwu")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("QiangwuCard");
    }

    const Card *viewAs() const
    {
        return new QiangwuCard;
    }
};

class Qiangwu : public TriggerSkill
{
public:
    Qiangwu() : TriggerSkill("qiangwu")
    {
        events << PreCardUsed;
        view_as_skill = new QiangwuViewAsSkill;
    }
    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == PreCardUsed) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->isKindOf("Slash") && player->getMark("qiangwu-Clear") > 0
                && use.card->getNumber() > player->getMark("qiangwu-Clear")) {
                if (use.m_addHistory) {
                    room->addPlayerHistory(player, use.card->getClassName(), -1);
                    use.m_addHistory = false;
                    data = QVariant::fromValue(use);
                }
            }
        }
        return false;
    }
};

class QiangwuTargetMod : public TargetModSkill
{
public:
    QiangwuTargetMod() : TargetModSkill("#qiangwu-target")
    {
    }

    int getDistanceLimit(const Player *from, const Card *card, const Player *) const
    {
        if (card->getNumber()<from->getMark("qiangwu-Clear"))
            return 1000;
        return 0;
    }

    int getResidueNum(const Player *from, const Card *card, const Player *) const
    {
        if (from->getMark("qiangwu-Clear")>0&&(card->getNumber()>from->getMark("qiangwu-Clear")||card->hasFlag("Global_SlashAvailabilityChecker")))
            return 1000;
        return 0;
    }
};

class NewFengpo : public TriggerSkill
{
public:
    NewFengpo() : TriggerSkill("newfengpo")
    {
        events << TargetSpecified;
        frequency = Frequent;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (player->getMark("newfengpo-Clear") > 1) return false;
        if (use.to.length() != 1) return false;
        if (use.card->isKindOf("Slash") || use.card->isKindOf("Duel")) {
            if (!player->askForSkillInvoke(this, data)) return false;
            room->broadcastSkillInvoke(objectName());

            int n = 0;
            foreach (const Card *card, use.to.first()->getHandcards()) {
                if (card->getSuit() == Card::Diamond)
                    ++n;
            }

            QString choice = room->askForChoice(player, objectName(), "drawCards+addDamage", data);
            if (choice == "drawCards") {
                if (n > 0)
                    player->drawCards(n, objectName());
            } else
                room->setTag("newfengpoaddDamage_" + use.card->toString(), n);
        }
        return false;
    }
};

class NewFengpoEffect : public TriggerSkill
{
public:
    NewFengpoEffect() : TriggerSkill("#newfengpo-effect")
    {
        events << DamageCaused << CardFinished << PreCardUsed;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == DamageCaused) {
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.card) return false;
            int n = room->getTag("newfengpoaddDamage_"+damage.card->toString()).toInt();
            if (n <= 0) return false;
            damage.damage += n;
            data = QVariant::fromValue(damage);
        }else if (event == PreCardUsed) {
			if (!player->hasFlag("CurrentPlayer")) return false;
			CardUseStruct use = data.value<CardUseStruct>();
			if (use.card->isKindOf("Slash") || use.card->isKindOf("Duel"))
				room->addPlayerMark(player, "newfengpo-Clear");
        } else {
            CardUseStruct use = data.value<CardUseStruct>();
            room->removeTag("newfengpoaddDamage_" + use.card->toString());
        }
        return false;
    }
};

FumanCard::FumanCard()
{
    will_throw = false;
    handling_method = Card::MethodNone;
}

bool FumanCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && to_select != Self && to_select->getMark("fuman_target-PlayClear") <= 0;
}

void FumanCard::onEffect(CardEffectStruct &effect) const
{
    Room *room = effect.from->getRoom();
    room->addPlayerMark(effect.to, "fuman_target-PlayClear");
    CardMoveReason reason(CardMoveReason::S_REASON_GIVE, effect.from->objectName(), effect.to->objectName(), "fuman", QString());
    room->obtainCard(effect.to, this, reason, true);
    room->addPlayerMark(effect.to, "fuman_" + QString::number(getSubcards().first()) + effect.from->objectName());
}

class FumanVS : public OneCardViewAsSkill
{
public:
    FumanVS() : OneCardViewAsSkill("fuman")
    {
        filter_pattern = "Slash";
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        foreach (const Player *p, player->getAliveSiblings()) {
            if (p->getMark("fuman_target-PlayClear") <= 0)
                return true;
        }
        return false;
    }

    const Card *viewAs(const Card *originalCard) const
    {
        FumanCard *c = new FumanCard();
        c->addSubcard(originalCard);
        return c;
    }
};

class Fuman : public TriggerSkill
{
public:
    Fuman() : TriggerSkill("fuman")
    {
        events << CardUsed << EventPhaseChanging;
        view_as_skill = new FumanVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseChanging) {
            PhaseChangeStruct change = data.value<PhaseChangeStruct>();
            if (change.to != Player::NotActive) return false;
            foreach (QString mark, player->getMarkNames()) {
                if (mark.startsWith("fuman_") && player->getMark(mark) > 0)
                    room->setPlayerMark(player, mark ,0);
            }
        } else {
            const Card *card = data.value<CardUseStruct>().card;;
            
            if (card->isKindOf("SkillCard")) return false;

            QList<int> ids;
            if (card->isVirtualCard())
                ids = card->getSubcards();
            else
                ids << card->getEffectiveId();
            if (ids.isEmpty()) return false;

            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (!p->hasSkill(this) || p->isDead()) continue;
                foreach (int id, ids) {
                    if (player->getMark("fuman_" + QString::number(id) + p->objectName()) > 0) {
                        room->setPlayerMark(player, "fuman_" + QString::number(id) + p->objectName(), 0);
                        room->sendCompulsoryTriggerLog(p, objectName(), true, true);
                        p->drawCards(1, objectName());
                    }
                }
            }
        }
        return false;
    }
};











mobileSpPackage::mobileSpPackage()
    : Package("mobileSp")
{
    General *zhugedan = new General(this, "zhugedan", "wei", 4); // SP 032
    zhugedan->addSkill(new Gongao);
    zhugedan->addSkill(new Juyi);
	skills << new Weizhong;
	
    General *sp_dingfeng = new General(this, "sp_dingfeng*xh_huben", "wu", 4, true); // SP 031
    sp_dingfeng->addSkill("duanbing");
    sp_dingfeng->addSkill("fenxun");
	
    General *fuwan = new General(this, "fuwan", "qun", 4);
    fuwan->addSkill("moukui");
	
    General *sp_hetaihou = new General(this, "sp_hetaihou*xh_tianji", "qun", 3, false); // SP 033
    sp_hetaihou->addSkill("zhendu");
    sp_hetaihou->addSkill("qiluan");
	
    General *zhangbao = new General(this, "zhangbao", "qun", 3); // SP 025
    zhangbao->addSkill(new Zhoufu);
    zhangbao->addSkill(new Yingbing);
    addMetaObject<ZhoufuCard>();
	
	
    General *guanyinping = new General(this, "guanyinping", "shu", 3, false); // SP 014
    guanyinping->addSkill(new Xueji);
    guanyinping->addSkill(new Huxiao);
    guanyinping->addSkill(new HuxiaoCount);
    guanyinping->addSkill(new Wuji);
    related_skills.insertMulti("huxiao", "#huxiao-count");
    addMetaObject<XuejiCard>();

    General *erqiao = new General(this, "erqiao", "wu", 3, false); // SP 021
    erqiao->addSkill(new Xingwu);
    erqiao->addSkill(new XingwuRecord);
    erqiao->addSkill(new Luoyan("luoyan"));
    related_skills.insertMulti("xingwu", "#xingwu");
	skills << new Luoyan("olluoyan");


    General *mobile_heqi = new General(this, "mobile_heqi", "wu", 4);
    mobile_heqi->addSkill(new MobileQizhou);
    mobile_heqi->addSkill(new MobileQizhouLose);
    mobile_heqi->addSkill(new MobileShanxi);
    mobile_heqi->addSkill(new MobileShanxiGet);
    mobile_heqi->addSkill(new FakeMoveSkill("mobileshanxi"));
    mobile_heqi->addRelateSkill("nosyingzi");
    related_skills.insertMulti("mobileqizhou", "#mobileqizhou-lose");
    related_skills.insertMulti("mobileshanxi", "#mobileshanxi-get");
    related_skills.insertMulti("mobileshanxi", "#mobileshanxi-fake-move");
    addMetaObject<MobileShanxiCard>();

    General *tadun = new General(this, "tadun", "qun", 4);
    tadun->addSkill(new Luanzhan);
    tadun->addSkill(new LuanzhanTargetMod);
    tadun->addSkill(new LuanzhanMark);
    related_skills.insertMulti("luanzhan", "#luanzhan-target");
    related_skills.insertMulti("luanzhan", "#luanzhan-mark");
    addMetaObject<LuanzhanCard>();


    General *xingcai = new General(this, "xingcai", "shu", 3, false); // SP 028
    xingcai->addSkill(new Shenxian);
    xingcai->addSkill(new Qiangwu);
    xingcai->addSkill(new QiangwuTargetMod);
    related_skills.insertMulti("qiangwu", "#qiangwu-target");
    addMetaObject<QiangwuCard>();

    General *new_mayunlu = new General(this, "new_mayunlu*xh_nvshi", "shu", 4, false);
    new_mayunlu->addSkill(new NewFengpo);
    new_mayunlu->addSkill(new NewFengpoEffect);
    new_mayunlu->addSkill("mashu");
    related_skills.insertMulti("newfengpo", "#newfengpo-effect");

    General *mazhong = new General(this, "mazhong", "shu", 4);
    mazhong->addSkill(new Fuman);
    addMetaObject<FumanCard>();








	
	
}
ADD_PACKAGE(mobileSp)

