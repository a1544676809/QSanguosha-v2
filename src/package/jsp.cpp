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
//#include "util.h"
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
    if (isOK(room, "˾����") && room->canMoveField("e"))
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
        if (isOK(room, "����������")) n++;
		tos = room->askForPlayersChosen(source,room->getAlivePlayers(),"pcwolong",0,n,"pcwolong0:"+QString::number(n));
        room->broadcastSkillInvoke("pingcai", 2);
		foreach (ServerPlayer *p, tos)
			room->doAnimate(1, source->objectName(), p->objectName());
		foreach (ServerPlayer *p, tos)
			room->damage(DamageStruct("pingcai", source, p, 1, DamageStruct::Fire));
    } else if (choice == "pcfengchu") {
        int n = 3;
        if (isOK(room, "��ͳ")) n++;
		tos = room->askForPlayersChosen(source,room->getAlivePlayers(),"pcfengchu",0,n,"pcfengchu0:"+QString::number(n));
        room->broadcastSkillInvoke("pingcai", 3);
		foreach (ServerPlayer *p, tos)
			room->doAnimate(1, source->objectName(), p->objectName());
		foreach (ServerPlayer *p, tos) {
			if (p->isChained()) continue;
			room->setPlayerChained(p);
		}
    } else if (choice == "pcshuijing") {
        if (isOK(room, "˾����"))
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
        if (isOK(room, "����"))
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
                    QList<int> sishi_ids = VariantList2IntList(sishi);
                    QList<int> sishi_subcards;
                    foreach (int id, subcards) {
                        if (sishi_ids.contains(id)) {
                            sishi_subcards << id;
                            sishi.removeOne(id);
                            player->tag["Sishi" + p->objectName()] = sishi;
                            SishiRemoveMark(id, player);
                        }
                    }
                    if (sishi_subcards.isEmpty()) continue;
                    LogMessage log;
                    log.type = "#JinglveUse";
                    log.from = p;
                    log.to << player;
                    log.arg = objectName();
                    log.arg2 = use.card->objectName();
                    log.card_str = IntList2StringList(sishi_subcards).join("+");
                    room->sendLog(log);
                    room->notifySkillInvoked(p, objectName());
                    room->broadcastSkillInvoke(objectName());
					use.nullified_list <<"_ALL_TARGETS";
					data = QVariant::fromValue(use);
                    return true;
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
            if (move.from && move.from == player
            && (move.from_places.contains(Player::PlaceEquip) || move.from_places.contains(Player::PlaceHand) || move.from_places.contains(Player::PlaceJudge))) {
                if (move.to && move.to == player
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
