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
#include "ol.h"
#include "wind.h"
#include "mobile.h"

class Choutao : public TriggerSkill
{
public:
    Choutao() : TriggerSkill("choutao")
    {
        events << TargetSpecified << TargetConfirmed;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("Slash")) return false;
        if (event == TargetConfirmed) {
            if (!use.to.contains(player))
                return false;
        }
        if (!use.from || !player->canDiscard(use.from, "he")) return false;
        if (!player->askForSkillInvoke(this, use.from)) return false;
        player->peiyin(this);

        int id = room->askForCardChosen(player, use.from, "he", objectName(), false, Card::MethodNone);
        room->throwCard(id, objectName(), use.from, player);

        foreach (ServerPlayer *p, use.to)
            use.no_offset_list << p->objectName();
        if (use.from == player)
            use.m_addHistory = false;
        data = QVariant::fromValue(use);
        return false;
    }
};

class Xiangshu : public PhaseChangeSkill
{
public:
    Xiangshu() : PhaseChangeSkill("xiangshu")
    {
        frequency = Limited;
        limit_mark = "@xiangshuMark";
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Finish || player->getMark("@xiangshuMark") <= 0) return false;
        int mark = player->getMark("damage_point_round");
        if (mark <= 0) return false;
        QList<ServerPlayer *> players;
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->isWounded())
                players << p;
        }
        if (players.isEmpty()) return false;
        mark = qMin(mark, 5);
        ServerPlayer *t = room->askForPlayerChosen(player, players, objectName(), "@xiangshu-target:" + QString::number(mark), true, true);
        if (!t) return false;
        player->peiyin(this);
        room->doSuperLightbox(player, "xiangshu");
        room->removePlayerMark(player, "@xiangshuMark");
        room->recover(t, RecoverStruct(player, NULL, qMin(mark, t->getMaxHp() - t->getHp()), "xiangshu"));
        t->drawCards(mark, objectName());
        return false;
    }
};

class TenyearZhanyi : public PhaseChangeSkill
{
public:
    TenyearZhanyi() : PhaseChangeSkill("tenyearzhanyi")
    {
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Play) return false;

        QStringList choices;
        foreach (const Card *c, player->getCards("he")) {
            int id = c->getEffectiveId();
            if (c->isKindOf("BasicCard") && player->canDiscard(player, id) && !choices.contains("basic"))
                choices << "basic";
            else if (c->isKindOf("TrickCard") && player->canDiscard(player, id) && !choices.contains("trick"))
                choices << "trick";
            else if (c->isKindOf("EquipCard") && player->canDiscard(player, id) && !choices.contains("equip"))
                choices << "equip";
        }
        if (choices.isEmpty()) return false;
        choices << "cancel";

        QString choice = room->askForChoice(player, objectName(), choices.join("+"));
        if (choice == "cancel") return false;

        QStringList choice_list, pattern_list;
        choice_list << "basic" << "trick" << "equip";
        pattern_list << "BasicCard" << "TrickCard" << "EquipCard";

        QString pattern = pattern_list.at(choice_list.indexOf(choice));

        foreach (QString cho, choice_list) {
            if (cho == choice) continue;
            room->addPlayerMark(player, "tenyearzhanyi_" + cho + "-Clear");
        }

        DummyCard *dummy = new DummyCard();
        dummy->deleteLater();
        foreach (const Card *c, player->getCards("he")) {
            int id = c->getEffectiveId();
            if (c->isKindOf(pattern.toStdString().c_str()) && player->canDiscard(player, id))
                dummy->addSubcard(id);
        }
        if (dummy->subcardsLength() > 0) {
            LogMessage log;
            log.type = "#InvokeSkill";
            log.from = player;
            log.arg = objectName();
            room->sendLog(log);
            room->notifySkillInvoked(player, objectName());
            player->peiyin(this);

            room->throwCard(dummy, objectName(), player);
        }
        return false;
    }
};

class TenyearZhanyiEffect : public TriggerSkill
{
public:
    TenyearZhanyiEffect() : TriggerSkill("#tenyearzhanyi")
    {
        events << ConfirmDamage << PreHpRecover << CardUsed << EventPhaseProceeding;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        int basic = player->getMark("tenyearzhanyi_basic-Clear");
        int trick = player->getMark("tenyearzhanyi_trick-Clear");
        int equip = player->getMark("tenyearzhanyi_equip-Clear");

        if (event == CardUsed) {
            if (player->isDead()) return false;
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->isKindOf("TrickCard") && trick > 0) {
                room->sendCompulsoryTriggerLog(player, "tenyearzhanyi", true, true);
                player->drawCards(trick, "tenyearzhanyi");
            } else if (use.card->isKindOf("EquipCard") && equip > 0) {
                for (int i = 0; i < equip; i++) {
                    if (player->isDead()) return false;
                    QList<ServerPlayer *> targets;
                    foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                        if (player->canDiscard(p, "he"))
                            targets << p;
                    }
                    if (targets.isEmpty()) return false;
                    ServerPlayer *t = room->askForPlayerChosen(player, targets, "tenyearzhanyi", "@tenyearzhanyi-discard", true, true);
                    if (!t) break;
                    player->peiyin("tenyearzhanyi");
                    int id = room->askForCardChosen(player, t, "he", "tenyearzhanyi", false, Card::MethodDiscard);
                    room->throwCard(id, "tenyearzhanyi", t, player);
                }
            }
        } else if (event == EventPhaseProceeding) {
            if (player->isDead() || player->getPhase() != Player::Discard || trick <= 0) return false;
            foreach (const Card *c, player->getCards("h")) {
                if (c->isKindOf("TrickCard"))
                    room->ignoreCards(player, c);
            }
        } else if (event == ConfirmDamage) {
            if (basic <= 0) return false;
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.card || !damage.card->isKindOf("BasicCard")) return false;
            damage.damage += basic;
            LogMessage log;
            log.type = "#NewlonghunDamage";
            log.from = player;
            log.to << damage.to;
            log.arg = "tenyearzhanyi";
            log.arg2 = QString::number(damage.damage);
            room->sendLog(log);
            room->notifySkillInvoked(player, "tenyearzhanyi");
            player->peiyin("tenyearzhanyi");
            data = QVariant::fromValue(damage);
        } else if (event == PreHpRecover) {
            RecoverStruct recover = data.value<RecoverStruct>();
            if (!recover.card || !recover.card->isKindOf("BasicCard") || !recover.who) return false;
            basic = recover.who->getMark("tenyearzhanyi_basic-Clear");
            if (basic <= 0) return false;
            int old = recover.recover;
            recover.recover += basic;
            int now = qMin(recover.recover, player->getMaxHp() - player->getHp());
            if (now <= 0)
                return true;
            if (now > old) {
                LogMessage log;
                log.type = "#NewlonghunRecover";
                log.from = recover.who;
                log.to << player;
                log.arg = "tenyearzhanyi";
                log.arg2 = QString::number(now);
                room->sendLog(log);
                room->notifySkillInvoked(recover.who, "tenyearzhanyi");
                recover.who->peiyin("tenyearzhanyi");
            }
            recover.recover = now;
            data = QVariant::fromValue(recover);
        }
        return false;
    }
};

class TenyearZhanyiTarget : public TargetModSkill
{
public:
    TenyearZhanyiTarget() : TargetModSkill("#tenyearzhanyi-mod")
    {
        pattern = "BasicCard";
    }

    int getDistanceLimit(const Player *from, const Card *, const Player *) const
    {
        if (from->getMark("tenyearzhanyi_basic-Clear") > 0)
            return 1000;
        return 0;
    }
};

ChanniCard::ChanniCard()
{
    will_throw = false;
    handling_method = Card::MethodNone;
}

void ChanniCard::onEffect(CardEffectStruct &effect) const
{
    ServerPlayer *from = effect.from, *to = effect.to;
    Room *room = from->getRoom();
    room->giveCard(from, to, this, "channi");
    if (to->isDead() || (to->isKongcheng() && to->getHandPile().isEmpty())) return;

    int length = subcardsLength();
    room->setPlayerMark(to, "channi_mark-Clear", length);
    room->setPlayerProperty(to, "ChanniSkillFrom", from->objectName());
    room->askForUseCard(to, "@@channi", "@channi:" + QString::number(length));
}

class ChanniVS : public ViewAsSkill
{
public:
    ChanniVS() : ViewAsSkill("channi")
    {
        response_or_use = true;
        response_pattern = "@@channi";
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        if (Sanguosha->getCurrentCardUsePattern() == "@@channi") {
            if (to_select->isEquipped() || selected.length() >= Self->getMark("channi_mark-Clear")) return false;
            Duel *duel = new Duel(Card::SuitToBeDecided, -1);
            duel->setSkillName("_channi");
            duel->addSubcards(selected);
            duel->addSubcard(to_select);
            return !Self->isLocked(duel);
        }
        return Self->getHandcards().contains(to_select);
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (cards.isEmpty()) return NULL;

        if (Sanguosha->getCurrentCardUsePattern() == "@@channi") {
            Duel *duel = new Duel(Card::SuitToBeDecided, -1);
            duel->setSkillName("_channi");
            duel->addSubcards(cards);
            return duel;
        }

        ChanniCard *c = new ChanniCard;
        c->addSubcards(cards);
        return c;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("ChanniCard");
    }
};

class Channi : public TriggerSkill
{
public:
    Channi() : TriggerSkill("channi")
    {
        events  << Damage << Damaged << PreCardUsed;
        view_as_skill = new ChanniVS;
    }

    int getPriority(TriggerEvent triggerEvent) const
    {
        if (triggerEvent == PreCardUsed)
            return 5;
        return TriggerSkill::getPriority(triggerEvent);
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == PreCardUsed) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card || !use.card->isKindOf("Duel") || !use.card->getSkillNames().contains(objectName())) return false;
            QString name = player->property("ChanniSkillFrom").toString();
            if (name.isEmpty()) return false;
            room->setPlayerProperty(player, "ChanniSkillFrom", "");
            room->setCardFlag(use.card, "channi_use_from_" + player->objectName());
            room->setCardFlag(use.card, "channi_from_" + name);
        } else {
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.card || !damage.card->isKindOf("Duel") || !damage.card->getSkillNames().contains(objectName())) return false;
            if (!damage.card->hasFlag("channi_use_from_" + player->objectName())) return false;

            if (event == Damage) {
                if (player->isDead()) return false;
                int num = damage.card->subcardsLength();
                player->drawCards(num, objectName());
            } else {
                foreach (ServerPlayer *p, room->getAllPlayers()) {
                    if (p->isDead() || !damage.card->hasFlag("channi_from_" + p->objectName())) continue;
                    p->throwAllHandCards();
                }
            }
        }
        return false;
    }
};

class Nifu : public TriggerSkill
{
public:
    Nifu() : TriggerSkill("nifu")
    {
        events  << EventPhaseChanging;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->isDead() || !p->hasSkill(this)) continue;
            int num = p->getHandcardNum() - 3;
            if (num < 0) {
                room->sendCompulsoryTriggerLog(p, this, 2);
                p->drawCards(-num, objectName());
            } else if (num > 0 && p->canDiscard(p, "h")) {
                room->sendCompulsoryTriggerLog(p, this, 1);
                room->askForDiscard(p, objectName(), num, num);
            }
        }
        return false;
    }
};

XiongmangCard::XiongmangCard()
{
    mute = true;
}

bool XiongmangCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    const Card *slash = Card::Parse(Self->property("xiongmang").toString());
    return slash && !to_select->hasFlag("xiongmang_target") && targets.length() < slash->subcardsLength() - 1
		&& Self->canSlash(to_select, slash);
}

void XiongmangCard::onUse(Room *room, CardUseStruct &use) const
{
    foreach (ServerPlayer *p, use.to)
        room->setPlayerFlag(p, "xiongmang_add_target");
}

class XiongmangVS : public ViewAsSkill
{
public:
    XiongmangVS() : ViewAsSkill("xiongmang")
    {
        response_or_use = true;
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        if (Sanguosha->getCurrentCardUsePattern() == "@@xiongmang") return false;
        if (to_select->isEquipped()) return false;
        Slash *slash = new Slash(Card::SuitToBeDecided, -1);
        slash->setSkillName(objectName());
        slash->deleteLater();
        foreach (const Card *c, selected) {
            if (c->getSuit() == to_select->getSuit()) return false;
            slash->addSubcard(c);
        }
        slash->addSubcard(to_select);
        return !Self->isLocked(to_select, true);
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_PLAY) {
            if (cards.isEmpty()) return NULL;
            Card *slash = new Slash(Card::SuitToBeDecided, -1);
            slash->setSkillName(objectName());
            slash->setFlags(objectName());
            slash->addSubcards(cards);
            return slash;
        } else if (Sanguosha->getCurrentCardUsePattern() == "@@xiongmang") {
            if (!cards.isEmpty()) return NULL;
            return new XiongmangCard;
        }

        return NULL;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return Slash::IsAvailable(player);
    }

    bool isEnabledAtResponse(const Player *, const QString &pattern) const
    {
        return pattern.contains("slash") || pattern.contains("Slash") || pattern == "@@xiongmang";
    }
};

class Xiongmang : public TriggerSkill
{
public:
    Xiongmang() : TriggerSkill("xiongmang")
    {
        events << PreChangeSlash << CardFinished;
        view_as_skill = new XiongmangVS;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("Slash")) return false;
        if (!use.card->getSkillNames().contains(objectName()) && !use.card->hasFlag(objectName())) return false;
		if(event==CardFinished){
            if (use.card->hasFlag("DamageDone")) return false;
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (p->isAlive() && use.card->hasFlag("xiongmang_" + p->objectName()) && p->getMaxHp() > 1) {
                    room->sendCompulsoryTriggerLog(p, "xiongmang", true, true);
                    room->loseMaxHp(p, 1, "xiongmang");
                }
            }
		}else{
			room->setCardFlag(use.card, "xiongmang_" + player->objectName());
			int n = use.card->subcardsLength() - 1;
			if (n <= 0) return false;
			foreach (ServerPlayer *p, use.to)
				room->setPlayerFlag(p, "xiongmang_target");
			room->setPlayerProperty(player, "xiongmang", use.card->toString());
			const Card *c = room->askForUseCard(player, "@@xiongmang", "@xiongmang:" + QString::number(n), -1, Card::MethodNone);
			foreach (ServerPlayer *p, use.to)
				room->setPlayerFlag(p, "-xiongmang_target");
			if (!c) return false;
			foreach (ServerPlayer *p, room->getAllPlayers()) {
				if (p->hasFlag("xiongmang_add_target")) {
					room->setPlayerFlag(p, "-xiongmang_add_target");
					use.to << p;
				}
			}
			room->sortByActionOrder(use.to);
			data = QVariant::fromValue(use);
		}
        return false;
    }
};

TenyearHuoshuiCard::TenyearHuoshuiCard()
{
}

bool TenyearHuoshuiCard::targetFilter(const QList<const Player *> &targets, const Player *, const Player *Self) const
{
    int lose = qMax(1, Self->getLostHp());
    return targets.length() < lose;
}

void TenyearHuoshuiCard::onEffect(CardEffectStruct &effect) const
{
    Room *room = effect.from->getRoom();
    effect.to->addMark("tenyearhuoshui");
    room->addPlayerMark(effect.to, "@skill_invalidity");

    foreach(ServerPlayer *p, room->getAllPlayers())
        room->filterCards(p, p->getCards("he"), true);
    JsonArray args;
    args << QSanProtocol::S_GAME_EVENT_UPDATE_SKILL;
    room->doBroadcastNotify(QSanProtocol::S_COMMAND_LOG_EVENT, args);
}

class TenyearHuoshuiVS : public ZeroCardViewAsSkill
{
public:
    TenyearHuoshuiVS() : ZeroCardViewAsSkill("tenyearhuoshui")
    {
        response_pattern = "@@tenyearhuoshui";
    }

    const Card *viewAs() const
    {
        return new TenyearHuoshuiCard;
    }
};

class TenyearHuoshui : public PhaseChangeSkill
{
public:
    TenyearHuoshui() : PhaseChangeSkill("tenyearhuoshui")
    {
        view_as_skill = new TenyearHuoshuiVS;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Start) return false;
        int lose = qMax(1, player->getLostHp());
        room->askForUseCard(player, "@@tenyearhuoshui", "@tenyearhuoshui:" + QString::number(lose));
        return false;
    }
};

class TenyearHuoshuiClear : public TriggerSkill
{
public:
    TenyearHuoshuiClear() : TriggerSkill("#tenyearhuoshui-clear")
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
            if (change.to != Player::NotActive)
                return false;
        } else if (triggerEvent == Death) {
            DeathStruct death = data.value<DeathStruct>();
            if (death.who != target || target != room->getCurrent())
                return false;
        }
        foreach (ServerPlayer *player, room->getAllPlayers(true)) {
            int n = player->getMark("tenyearhuoshui");
			if (n<1) continue;
            player->setMark("tenyearhuoshui", 0);
            room->removePlayerMark(player, "@skill_invalidity", n);

            foreach(ServerPlayer *p, room->getAllPlayers())
                room->filterCards(p, p->getCards("he"), false);
            JsonArray args;
            args << QSanProtocol::S_GAME_EVENT_UPDATE_SKILL;
            room->doBroadcastNotify(QSanProtocol::S_COMMAND_LOG_EVENT, args);
        }
        return false;
    }
};

TenyearQingchengCard::TenyearQingchengCard()
{
}

bool TenyearQingchengCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && to_select != Self && to_select->isMale() && to_select->getHandcardNum() <= Self->getHandcardNum();
}

void TenyearQingchengCard::onEffect(CardEffectStruct &effect) const
{
    Room *room = effect.from->getRoom();
    ServerPlayer *a = effect.from;
    ServerPlayer *b = effect.to;

    int n1 = a->getHandcardNum();
    int n2 = b->getHandcardNum();

        QList<CardsMoveStruct> exchangeMove;
        CardsMoveStruct move1(a->handCards(), b, Player::PlaceHand,
            CardMoveReason(CardMoveReason::S_REASON_SWAP, a->objectName(), b->objectName(), "tenyearqingcheng", ""));
        CardsMoveStruct move2(b->handCards(), a, Player::PlaceHand,
            CardMoveReason(CardMoveReason::S_REASON_SWAP, b->objectName(), a->objectName(), "tenyearqingcheng", ""));
        exchangeMove.push_back(move1);
        exchangeMove.push_back(move2);
        room->moveCardsAtomic(exchangeMove, false);

        LogMessage log;
        log.type = "#Dimeng";
        log.from = a;
        log.to << b;
        log.arg = QString::number(n1);
        log.arg2 = QString::number(n2);
        room->sendLog(log);
        room->getThread()->delay();

}

class TenyearQingcheng : public ZeroCardViewAsSkill
{
public:
    TenyearQingcheng() : ZeroCardViewAsSkill("tenyearqingcheng")
    {
    }

    const Card *viewAs() const
    {
        return new TenyearQingchengCard;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("TenyearQingchengCard");
    }
};

class TenyearDaoji : public TriggerSkill
{
public:
    TenyearDaoji() : TriggerSkill("tenyeardaoji")
    {
        events << CardUsed;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("Weapon")) return false;
        room->addPlayerMark(player, "tenyeardaoji-Keep");
        if (player->getMark("tenyeardaoji-Keep") != 1) return false;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->isDead() || !p->hasSkill(this) || !p->askForSkillInvoke(this, player)) continue;
            room->broadcastSkillInvoke(this);
            QStringList choices;
            if (room->CardInTable(use.card))
                choices << "obtain=" + use.card->objectName();
            choices << "limit=" + player->objectName();
            if (room->askForChoice(p, objectName(), choices.join("+"), data).startsWith("obtain"))
                room->obtainCard(p, use.card);
            else {
                if (player->isDead()) continue;
                room->addPlayerMark(player, "tenyeardaoji_limit-Clear");
            }
        }
        return false;
    }
};

class TenyearDaojiLimit : public CardLimitSkill
{
public:
    TenyearDaojiLimit() : CardLimitSkill("#tenyeardaoji-limit")
    {
    }

    QString limitList(const Player *) const
    {
        return "use,response";
    }

    QString limitPattern(const Player *target) const
    {
        if (target->getMark("tenyeardaoji_limit-Clear") > 0)
            return "Slash";
        return "";
    }
};

class Fuzhong : public TriggerSkill
{
public:
    Fuzhong() : TriggerSkill("fuzhong")
    {
        events << CardsMoveOneTime << DrawNCards << EventPhaseStart;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == CardsMoveOneTime) {
            if (room->getTag("FirstRound").toBool()) return false;
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.to != player || player->hasFlag("CurrentPlayer") || move.to_place != Player::PlaceHand) return false;
            room->sendCompulsoryTriggerLog(player, this);
            player->gainMark("&fzzhong");
        } else if (event == DrawNCards) {
            DrawStruct draw = data.value<DrawStruct>();
			if (draw.reason!="draw_phase"||player->getMark("&fzzhong") < 1) return false;
            LogMessage log;
            log.type = "#ZhenguEffect";
            log.from = player;
            log.arg = "fuzhong";
            room->sendLog(log);
            room->notifySkillInvoked(player, "fuzhong");
            room->broadcastSkillInvoke("fuzhong");
			draw.num++;
			data = QVariant::fromValue(draw);
        } else {
            if (player->getPhase()!=Player::Finish||player->getMark("&fzzhong") < 4) return false;
            ServerPlayer *to = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@fuzhong-damage", false, true);
            room->broadcastSkillInvoke(this);
            room->damage(DamageStruct("fuzhong", player, to));
            player->loseMark("&fzzhong", 4);
        }
        return false;
    }
};

class FuzhongMax : public MaxCardsSkill
{
public:
    FuzhongMax() : MaxCardsSkill("#fuzhong-max")
    {
    }

    int getExtra(const Player *target) const
    {
        if (target->getMark("&fzzhong") >= 3&&target->hasSkill("fuzhong"))
            return 3;
        return 0;
    }
};

class FuzhongDistance : public DistanceSkill
{
public:
    FuzhongDistance() : DistanceSkill("#fuzhong-distance")
    {
    }

    int getCorrect(const Player *from, const Player *) const
    {
        if (from->getMark("&fzzhong")>=2&&from->hasSkill("fuzhong"))
            return -2;
        return 0;
    }
};

XuezhaoCard::XuezhaoCard(const QString &xuezhao) : xuezhao(xuezhao)
{
}

bool XuezhaoCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    if (xuezhao == "xuezhao")
        return targets.length() < Self->getHp() && to_select != Self;
    else if (xuezhao == "secondxuezhao")
        return targets.length() < Self->getMaxHp() && to_select != Self;
    return false;
}

void XuezhaoCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const
{
    QVariant data = QVariant::fromValue(source);
    foreach (ServerPlayer *p, targets) {
        if (source->isDead()) return;
        if (p->isDead()) continue;
        const Card *card = room->askForCard(p, "..", "@" + xuezhao + "-give:" + source->objectName(), data, Card::MethodNone);
        if (card) {
            room->giveCard(p, source, card, xuezhao);
            p->drawCards(1, xuezhao);
            if (source->isAlive())
                room->addSlashCishu(source, 1);
        } else
            room->addPlayerMark(p, xuezhao + "_no_respond" + source->objectName() + "-Clear");
    }
}

SecondXuezhaoCard::SecondXuezhaoCard() : XuezhaoCard("secondxuezhao")
{
}

class XuezhaoVS : public OneCardViewAsSkill
{
public:
    XuezhaoVS(const QString &xuezhao) : OneCardViewAsSkill(xuezhao), xuezhao(xuezhao)
    {
        filter_pattern = ".|.|.|hand!";
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        QString classname = "XuezhaoCard";
        if (xuezhao == "secondxuezhao")
            classname = "SecondXuezhaoCard";
        return !player->hasUsed(classname);
    }

    const Card *viewAs(const Card *originalcard) const
    {
        if (xuezhao == "xuezhao") {
            XuezhaoCard *card = new XuezhaoCard;
            card->addSubcard(originalcard);
            return card;
        } else if (xuezhao == "secondxuezhao") {
            SecondXuezhaoCard *card = new SecondXuezhaoCard;
            card->addSubcard(originalcard);
            return card;
        }
        return NULL;
    }
private:
    QString xuezhao;
};

class Xuezhao : public TriggerSkill
{
public:
    Xuezhao(const QString &xuezhao) : TriggerSkill(xuezhao), xuezhao(xuezhao)
    {
        events << TargetSpecified;
        view_as_skill = new XuezhaoVS(xuezhao);
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.from || use.card->isKindOf("SkillCard")) return false;
        QList<ServerPlayer *> no_responds;
        foreach (ServerPlayer *p, use.to) {
            if (p->getMark(xuezhao + "_no_respond" + use.from->objectName() + "-Clear") > 0) {
                no_responds << p;
                use.no_respond_list << p->objectName();
            }
        }
        if (no_responds.isEmpty()) return false;
        LogMessage log;
        log.type = "#FuqiNoResponse";
        log.from = use.from;
        log.arg = objectName();
        log.card_str = use.card->toString();
        log.to = no_responds;
        room->sendLog(log);
        room->notifySkillInvoked(use.from, objectName());
        room->broadcastSkillInvoke(objectName());
        data = QVariant::fromValue(use);
        return false;
    }
private:
    QString xuezhao;
};

class Koulve : public TriggerSkill
{
public:
    Koulve(const QString &koulve) : TriggerSkill(koulve), koulve(koulve)
    {
        events << Damage;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->getPhase() != Player::Play) return false;
        DamageStruct damage = data.value<DamageStruct>();
        if (damage.to->isDead() || damage.to == player || damage.to->isKongcheng() || !player->askForSkillInvoke(this, damage.to)) return false;
        room->broadcastSkillInvoke(this);

        int num = 1;
        if (koulve == "secondkoulve")
            num = damage.to->getLostHp();
        if (num <= 0) return false;

        DummyCard *dummy = new DummyCard();
        for (int i = 0; i < num; i++) {
            if (player->isDead() || damage.to->getHandcardNum()<=i) break;
            int id = room->askForCardChosen(player, damage.to, "h", objectName(), false, Card::MethodNone, dummy->getSubcards());
			if(id<0) break;
            dummy->addSubcard(id);
            room->showCard(damage.to, id);
        }

        dummy->deleteLater();
        bool red = false;

        foreach (int id, dummy->getSubcards()) {
            const Card *card = Sanguosha->getCard(id);
            if (card->isKindOf("Slash") || (card->isNDTrick() && card->isDamageCard()))
                dummy->addSubcard(card);
            if (card->isRed())
                red = true;
        }

        if (dummy->subcardsLength() > 0)
            room->obtainCard(player, dummy);
        if (red) {
            if (player->isWounded())
                room->loseMaxHp(player, 1, objectName());
            else
                room->loseHp(HpLostStruct(player, 1, objectName(), player));
            player->drawCards(2, objectName());
        }

        return false;
    }
private:
    QString koulve;
};

class Suirenq : public TriggerSkill
{
public:
    Suirenq() : TriggerSkill("suirenq")
    {
        events << Death;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->hasSkill(this);
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DeathStruct death = data.value<DeathStruct>();
        if (death.who != player)
            return false;

        QList<int> ids;
        foreach (const Card *card, player->getHandcards()) {
            if (card->isKindOf("Slash") || (card->isNDTrick() && card->isDamageCard()))
                ids << card->getEffectiveId();
        }
        if (ids.isEmpty()) return false;

        ServerPlayer *to = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@suirenq-invoke", true, true);
        if (!to) return false;
        room->broadcastSkillInvoke(this);
        room->giveCard(player, to, ids, objectName(), true);

        return false;
    }
};

class Mouni : public PhaseChangeSkill
{
public:
    Mouni(const QString &mouni) : PhaseChangeSkill(mouni), mouni(mouni)
    {
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Start) return false;

        QList<const Card *> slashs;
        foreach (const Card *c, player->getHandcards()) {
            if (c->isKindOf("Slash"))
                slashs << c;
        }
        if (slashs.isEmpty()) return false;

        QList<ServerPlayer *> targets;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (player->canSlash(p, NULL, false))
                targets << p;
        }
        if (targets.isEmpty()) return false;

        ServerPlayer * target = room->askForPlayerChosen(player, targets, objectName(), "@" + mouni + "-invoke", true, true);
        if (!target) return false;
        room->broadcastSkillInvoke(objectName());

        try {
            int use_time = 0;
            while (!slashs.isEmpty()) {
                if (player->isDead() || target->hasFlag(mouni + "_dying")) break;
                foreach (const Card *c, slashs) {
                    if (!c->isKindOf("Slash") || !player->canSlash(target, c, false)) continue;
                    use_time++;
                    room->setPlayerMark(player, mouni + "-Clear", 1);
                    room->setCardFlag(c, mouni + "_used_slash");
                    room->useCard(CardUseStruct(c, player, target));
                    break;
                }

                slashs.clear();
                foreach (const Card *c, player->getHandcards()) {
                    if (c->isKindOf("Slash") && player->canSlash(target, c, false))
                        slashs << c;
                }
                room->getThread()->delay();
            }
            target->setFlags("-" + mouni + "_dying");

            int damage = room->getTag(mouni + "_damage_slashs").toInt();
            room->removeTag(mouni + "_damage_slashs");
            if (player->isAlive()) {
                if (damage < use_time) {
                    if (!player->isSkipped(Player::Play))
                        player->skip(Player::Play);
                    if (mouni == "secondmouni" && !player->isSkipped(Player::Discard))
                        player->skip(Player::Discard);
                }
            }
        }
        catch (TriggerEvent triggerEvent) {
            if (triggerEvent == TurnBroken || triggerEvent == StageChange) {
                target->setFlags("-" + mouni + "_dying");
                room->removeTag(mouni + "_damage_slashs");
            }
            throw triggerEvent;
        }

        return false;
    }
private:
    QString mouni;
};

class MouniDying : public TriggerSkill
{
public:
    MouniDying(const QString &mouni) : TriggerSkill("#" + mouni + "-dying"), mouni(mouni)
    {
        events << EnterDying << DamageDone;
    }

    int getPriority(TriggerEvent) const
    {
        return 5;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EnterDying) {
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (p->getMark(mouni + "-Clear") <= 0) continue;
                player->setFlags(mouni + "_dying");
                break;
            }
        } else {
            DamageStruct d = data.value<DamageStruct>();
            if (!d.card || !d.card->hasFlag(mouni + "_used_slash")) return false;
            room->setCardFlag(d.card, "-" + mouni + "_used_slash");
            int damage = room->getTag(mouni + "_damage_slashs").toInt();
            damage++;
            room->setTag(mouni + "_damage_slashs", damage);
        }
        return false;
    }
private:
    QString mouni;
};

class Zongfan : public TriggerSkill
{
public:
    Zongfan() : TriggerSkill("zongfan")
    {
        events << EventPhaseChanging << EventPhaseSkipped;
        frequency = Wake;
        waked_skills = "zhangu";
    }

    bool triggerable(const ServerPlayer *player) const
    {
        return player&&player->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event==EventPhaseSkipped){
            if (player->getPhase() != Player::Play) return false;
            player->addMark("zongfanSkipPlay-Clear");
			return false;
		}
		if (data.value<PhaseChangeStruct>().to != Player::NotActive
			||player->getMark("zongfan")>0||!player->hasSkill(this))
			return false;
		if(player->getMark("mouni-Clear")<1&&player->getMark("zongfanSkipPlay-Clear")>0
			&&!player->canWake(objectName()))
			return false;
        room->sendCompulsoryTriggerLog(player, objectName(), true, true);
        room->doSuperLightbox(player, "zongfan");
        room->setPlayerMark(player, "zongfan", 1);

        QList<int> ids = player->handCards();
        int n = room->askForyiji(player, ids, objectName()).length();
        if (player->isDead()) return false;

        n = qMin(n, 5);
        if (room->changeMaxHpForAwakenSkill(player, n, objectName())) {
            room->recover(player, RecoverStruct(player, NULL, qMin(n, player->getMaxHp() - player->getHp()), "zongfan"));
            if (player->isDead()) return false;
            room->handleAcquireDetachSkills(player, "-mouni|zhangu");
        }
        return false;
    }
};

class Zhangu : public PhaseChangeSkill
{
public:
    Zhangu() : PhaseChangeSkill("zhangu")
    {
        frequency = Compulsory;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::RoundStart) return false;
        if (player->getMaxHp() <= 1) return false;
        if (!player->isKongcheng() && !player->getEquips().isEmpty()) return false;

        room->sendCompulsoryTriggerLog(player, objectName(), true, true);
        room->loseMaxHp(player, 1, objectName());
        if (player->isDead()) return false;

        QList<int> basics, tricks, equips;
        foreach (int id, room->getDrawPile()) {
            const Card *c = Sanguosha->getCard(id);
            if (c->isKindOf("BasicCard"))
                basics << id;
            else if (c->isKindOf("TrickCard"))
                tricks << id;
            else if (c->isKindOf("EquipCard"))
                equips << id;
        }
        DummyCard *dummy = new DummyCard;
        dummy->deleteLater();
        if (!basics.isEmpty()) {
            int basic = basics.at(qrand() % basics.length());
            dummy->addSubcard(basic);
        }
        if (!tricks.isEmpty()) {
            int trick = tricks.at(qrand() % tricks.length());
            dummy->addSubcard(trick);
        }
        if (!equips.isEmpty()) {
            int equip = equips.at(qrand() % equips.length());
            dummy->addSubcard(equip);
        }
        if (dummy->subcardsLength() <= 0) return false;
        room->obtainCard(player, dummy, true);
        return false;
    }
};

class TenyearYixiang : public TriggerSkill
{
public:
    TenyearYixiang() : TriggerSkill("tenyearyixiang")
    {
        events << PreCardUsed << PreCardResponded << DamageCaused << CardUsed;
        frequency = Compulsory;
    }

    int getPriority(TriggerEvent triggerEvent) const
    {
        if (triggerEvent == PreCardUsed || triggerEvent == PreCardResponded)
            return 5;
        return TriggerSkill::getPriority(triggerEvent);
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == DamageCaused) {
            DamageStruct damage = data.value<DamageStruct>();
            if (damage.card && damage.card->hasFlag("tenyearyixiang_first_card") && damage.to->isAlive() && damage.to->hasSkill(this)) {
                if (damage.to->getPhase() == Player::Play) return false;
                room->sendCompulsoryTriggerLog(damage.to, this);
                damage.damage -= 1;
                data = QVariant::fromValue(damage);
                return damage.damage <= 0;
            }
        } else if (event == CardUsed) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card->isBlack() || !use.card->hasFlag("tenyearyixiang_second_card")) return false;
			foreach (ServerPlayer *p, use.to) {
				if(use.from!=p&&p->hasSkill(this)){
					use.nullified_list << p->objectName();
					room->sendCompulsoryTriggerLog(p, this);
				}
			}
			foreach (ServerPlayer *p, room->getOtherPlayers(use.from)) {
				if(p->hasSkill(this))
					use.nullified_list << p->objectName();
			}
			data.setValue(use);
        } else {
            if (player->getPhase() != Player::Play) return false;
            const Card *card = NULL;
            if (event == PreCardUsed)
                card = data.value<CardUseStruct>().card;
            else {
                CardResponseStruct res = data.value<CardResponseStruct>();
                if (!res.m_isUse) return false;
                card = res.m_card;
            }
            if (!card || card->isKindOf("SkillCard")) return false;
            room->addPlayerMark(player, "tenyearyixiang_num-PlayClear");
            int mark = player->getMark("tenyearyixiang_num-PlayClear");
            if (mark == 1)
                room->setCardFlag(card, "tenyearyixiang_first_card");
            else if (mark == 2)
                room->setCardFlag(card, "tenyearyixiang_second_card");
        }
        return false;
    }
};

class TenyearYirang : public PhaseChangeSkill
{
public:
    TenyearYirang(const QString &tenyearyirang) : PhaseChangeSkill(tenyearyirang), tenyearyirang(tenyearyirang)
    {
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Play) return false;
        DummyCard *dummy = new DummyCard();
        foreach (const Card *c, player->getCards("he")) {
            if (!c->isKindOf("BasicCard"))
                dummy->addSubcard(c);
        }
        if (dummy->subcardsLength() > 0) {
            QList<ServerPlayer *> players;
            foreach(ServerPlayer *p, room->getOtherPlayers(player)) {
                if (p->getMaxHp() > player->getMaxHp() || tenyearyirang == "secondtenyearyirang")
                    players << p;
            }
            if (!players.isEmpty()) {
                ServerPlayer *target = room->askForPlayerChosen(player, players, objectName(), "@yirang-invoke", true, true);
                if (target) {
                    room->broadcastSkillInvoke(objectName());
                    CardMoveReason reason(CardMoveReason::S_REASON_GIVE, player->objectName(), target->objectName(), "yirang", "");
                    room->obtainCard(target, dummy, reason, false);

                    if (target->getMaxHp() > player->getMaxHp())
                        room->gainMaxHp(player, target->getMaxHp() - player->getMaxHp(), objectName());
                    else if (target->getMaxHp() < player->getMaxHp() && tenyearyirang == "tenyearyirang")
                        room->loseMaxHp(player, player->getMaxHp() - target->getMaxHp(), objectName());

                    int n = qMin(dummy->subcardsLength(), player->getMaxHp() - player->getHp());
                    if (n > 0)
                        room->recover(player, RecoverStruct(player, NULL, n, tenyearyirang));
                }
            }
        }
        delete dummy;
        return false;
    }
private:
    QString tenyearyirang;
};

MinsiCard::MinsiCard()
{
    target_fixed = true;
}

void MinsiCard::use(Room *, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    source->drawCards(2 * subcardsLength(), "minsi");
}

class MinsiVS : public ViewAsSkill
{
public:
    MinsiVS() : ViewAsSkill("minsi")
    {
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        if (Self->isJilei(to_select)) return false;
        int num = 0;
        foreach (const Card *card, selected)
            num += card->getNumber();
        return num + to_select->getNumber() <= 13;
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        int num = 0;
        foreach (const Card *card, cards)
            num += card->getNumber();
        if (num != 13) return NULL;

        MinsiCard *c = new MinsiCard;
        c->addSubcards(cards);
        return c;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("MinsiCard");
    }
};

class Minsi : public TriggerSkill
{
public:
    Minsi() : TriggerSkill("minsi")
    {
        events << CardsMoveOneTime << EventPhaseChanging << EventPhaseProceeding;
        view_as_skill = new MinsiVS;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if(event==CardsMoveOneTime){
			if (!player->hasSkill(this)) return false;
			CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
			if (move.reason.m_skillName != objectName() || move.to != player || move.to_place != Player::PlaceHand) return false;
			QVariantList minsi_black = player->property("minsi_black").toList();
			QVariantList minsi_red = player->tag["minsi_red"].toList();
			QList<int> hands = player->handCards();
			foreach (int id, move.card_ids) {
				if (!hands.contains(id)) continue;
				room->setCardTip(id, objectName());
				const Card *card = Sanguosha->getCard(id);
				if (card->isRed()) {
					if (minsi_red.contains(id)) continue;
					minsi_red << id;
				} else if (card->isBlack()) {
					if (minsi_black.contains(id)) continue;
					minsi_black << id;
				}
			}
			room->setPlayerProperty(player, "minsi_black", minsi_black);
			player->tag["minsi_red"] = minsi_red;
		}else if(event==EventPhaseChanging){
            if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
            player->tag.remove("minsi_red");
            room->setPlayerProperty(player, "minsi_black", QVariantList());
            foreach (int id, player->handCards() + player->getEquipsId())
                room->setCardTip(id, "-minsi");
		}else{
            if (player->getPhase() != Player::Discard) return false;
            QVariantList minsi_red = player->tag["minsi_red"].toList();
            if (minsi_red.isEmpty()) return false;
            room->ignoreCards(player, ListV2I(minsi_red));
		}
        return false;
    }
};

class MinsiTargetMod : public TargetModSkill
{
public:
    MinsiTargetMod() : TargetModSkill("#minsi-target")
    {
        frequency = NotFrequent;
        pattern = "^SkillCard";
    }

    int getDistanceLimit(const Player *from, const Card *card, const Player *) const
    {
        QVariantList minsi_black = from->property("minsi_black").toList();
        if (card->isBlack()&&minsi_black.contains(card->getEffectiveId())
			&&(!card->isVirtualCard() || card->subcardsLength() == 1))
            return 1000;
        return 0;
    }
};

JijingCard::JijingCard()
{
    target_fixed = true;
}

void JijingCard::onUse(Room *, CardUseStruct &) const
{
}

class JijingVS : public ViewAsSkill
{
public:
    JijingVS() : ViewAsSkill("jijing")
    {
        response_pattern = "@@jijing";
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        if (Self->isJilei(to_select)) return false;
        int judge_num = Self->property("jijing_judge").toInt();
        if (judge_num <= 0) return false;
        int num = 0;
        foreach (const Card *card, selected)
            num += card->getNumber();
        return num + to_select->getNumber() <= judge_num;
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        int judge_num = Self->property("jijing_judge").toInt();
        if (judge_num <= 0) return NULL;
        int num = 0;
        foreach (const Card *card, cards)
            num += card->getNumber();
        if (num != judge_num) return NULL;

        JijingCard *card = new JijingCard;
        card->addSubcards(cards);
        return card;
    }
};

class Jijing : public MasochismSkill
{
public:
    Jijing() : MasochismSkill("jijing")
    {
        view_as_skill = new JijingVS;
    }

    void onDamaged(ServerPlayer *player, const DamageStruct &) const
    {
        if (!player->askForSkillInvoke(this)) return;
        Room *room = player->getRoom();
        room->broadcastSkillInvoke(objectName());

        JudgeStruct judge;
        judge.reason = objectName();
        judge.who = player;
        judge.pattern = ".";
        judge.play_animation = false;
        room->judge(judge);

        int number = judge.card->getNumber();

        if (number <= 0) {
            room->recover(player, RecoverStruct("jijing", player));
            return;
        }

        room->setPlayerProperty(player, "jijing_judge", number);
        const Card *card = room->askForUseCard(player, "@@jijing", "@jijing:" + QString::number(number), -1, Card::MethodDiscard);
        if (!card) return;
        CardMoveReason reason(CardMoveReason::S_REASON_THROW, player->objectName(), "jijing", "");
        room->throwCard(card, reason, player);
        room->recover(player, RecoverStruct("jijing", player));
    }
};

class Zhuide : public TriggerSkill
{
public:
    Zhuide() : TriggerSkill("zhuide")
    {
        events << Death;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->hasSkill(this);
    }

    int getDraw(const QString &name, Room *room) const
    {
        QList<int> ids;
        foreach (int id, room->getDrawPile()) {
            const Card *card = Sanguosha->getCard(id);
            if ((name == "slash" && card->isKindOf("Slash")) || card->objectName() == name)
                ids << id;
        }
        if (ids.isEmpty()) return -1;
        return ids.at(qrand() % ids.length());
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DeathStruct death = data.value<DeathStruct>();
        if (death.who != player)
            return false;

        ServerPlayer *target = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@zhuide-invoke", true, true);
        if (!target) return false;
        room->broadcastSkillInvoke(objectName());

        QStringList names;
        foreach (int id, room->getDrawPile()) {
            const Card *card = Sanguosha->getCard(id);
            if (!card->isKindOf("BasicCard")) continue;
            QString name = card->objectName();
            if (card->isKindOf("Slash"))
                name = "slash";
            if (names.contains(name)) continue;
            names << name;
        }
        if (names.isEmpty()) return false;

        QList<int> draw_ids, four;
        foreach (QString name, names) {
            int id = getDraw(name, room);
            if (id <0) continue;
            draw_ids << id;
        }
        if (draw_ids.isEmpty()) return false;

        int num = qMin(4, draw_ids.length());
        for (int i = 0; i < num; i++) {
            int id = draw_ids.at(qrand() % draw_ids.length());
            four << id;
            draw_ids.removeOne(id);
        }

        CardsMoveStruct move;
        move.card_ids = four;
        move.from = NULL;
        move.to = target;
        move.to_place = Player::PlaceHand;
        move.reason = CardMoveReason(CardMoveReason::S_REASON_DRAW, target->objectName(), objectName(), "");
        room->moveCardsAtomic(move, true);

        return false;
    }
};

CixiaoCard::CixiaoCard()
{
    mute = true;
}

bool CixiaoCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *) const
{
    if (targets.length() > 1) return false;
    if (targets.isEmpty())
        return to_select->getMark("&cxyizi") > 0;
    return true;
}

bool CixiaoCard::targetsFeasible(const QList<const Player *> &targets, const Player *) const
{
    return targets.length() == 2;
}

void CixiaoCard::onUse(Room *room, CardUseStruct &card_use) const
{
    QVariant data = QVariant::fromValue(card_use);
	room->setTag("CixiaoCard",data);
    SkillCard::onUse(room,card_use);
}

void CixiaoCard::use(Room *room, ServerPlayer *, QList<ServerPlayer *> &) const
{
    CardUseStruct use = room->getTag("CixiaoCard").value<CardUseStruct>();
	ServerPlayer *first = use.to.at(0);
    if (first->isDead() || first->getMark("&cxyizi") <= 0) return;
    ServerPlayer *second = use.to.at(1);
    if (second->isDead()) return;

    first->loseMark("&cxyizi");
    second->gainMark("&cxyizi");
}

class CixiaoVS : public OneCardViewAsSkill
{
public:
    CixiaoVS() : OneCardViewAsSkill("cixiao")
    {
        filter_pattern = ".!";
        response_pattern = "@@cixiao";
    }

    const Card *viewAs(const Card *card) const
    {
        CixiaoCard *c = new CixiaoCard;
        c->addSubcard(card);
        return c;
    }
};

class Cixiao : public PhaseChangeSkill
{
public:
    Cixiao() : PhaseChangeSkill("cixiao")
    {
        view_as_skill = new CixiaoVS;
		waked_skills = "panshi,#cixiao-skill";
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Start) return false;
        bool yizi = false;
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            if (p->getMark("&cxyizi") <= 0) continue;
            yizi = true;
            break;
        }
        if (yizi && player->canDiscard(player, "he"))
            room->askForUseCard(player, "@@cixiao", "@cixiao", -1, Card::MethodDiscard);
        else if (!yizi) {
            ServerPlayer *target = room->askForPlayerChosen(player, room->getOtherPlayers(player), "cixiao", "@cixiao-give", true, true);
            if (!target) return false;
            room->broadcastSkillInvoke(objectName());
            target->gainMark("&cxyizi");
        }
        return false;
    }
};

class CixiaoSkill : public TriggerSkill
{
public:
    CixiaoSkill() : TriggerSkill("#cixiao-skill")
    {
        events << MarkChanged;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        MarkStruct mark = data.value<MarkStruct>();
        if (mark.name != "&cxyizi") return false;
        if (player->getMark("&cxyizi") <= 0)
            room->detachSkillFromPlayer(player, "panshi");
        else
            room->acquireSkill(player, "panshi");
        return false;
    }
};

class Xianshuai : public TriggerSkill
{
public:
    Xianshuai() : TriggerSkill("xianshuai")
    {
        events << Damage;
        frequency = Compulsory;
		waked_skills = "#xianshuai";
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        if (room->getTag("XianshuaiFirstDamage").toInt() > 1) return false;
        DamageStruct damage = data.value<DamageStruct>();
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->isDead() || !p->hasSkill(this)) continue;
            room->sendCompulsoryTriggerLog(p, objectName(), true, true);
            p->drawCards(1, objectName());
            if (damage.from && p->isAlive() && p == damage.from && damage.to->isAlive())
                room->damage(DamageStruct("xianshuai", p, damage.to));
        }
        return false;
    }
};

class XianshuaiRecord : public TriggerSkill
{
public:
    XianshuaiRecord() : TriggerSkill("#xianshuai")
    {
        events << Damage << RoundStart;
        frequency = Compulsory;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    int getPriority(TriggerEvent) const
    {
        return 5;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *, QVariant &) const
    {
        if (event == Damage) {
            int d = room->getTag("XianshuaiFirstDamage").toInt();
            room->setTag("XianshuaiFirstDamage", d + 1);
        } else
            room->removeTag("XianshuaiFirstDamage");
        return false;
    }
};

class Panshi : public TriggerSkill
{
public:
    Panshi() : TriggerSkill("panshi")
    {
        events << EventPhaseStart << DamageCaused << Damage;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() != Player::Start) return false;
            if (player->isKongcheng()) return false;
            //QList<ServerPlayer *> dingyuans = room->findPlayersBySkillName("cixiao");
            QList<ServerPlayer *> dingyuans;
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (p->hasSkill("cixiao", true) && p != player) {
                    dingyuans << p;
                    room->setPlayerFlag(p, "dingyuan");
                }
            }
            if (dingyuans.isEmpty()) return false;
            room->sendCompulsoryTriggerLog(player, objectName(), true, true);

            try {
                while (!player->isKongcheng()) {
                    if (player->isDead()) break;
                    QList<int> cards = player->handCards();
                    ServerPlayer *dingyuan = room->askForYiji(player, cards, objectName(), false, false, false, 1,
                                            dingyuans, CardMoveReason(), "@panshi-give", false);
                    if (!dingyuan) {
                        dingyuan = dingyuans.at(qrand() % dingyuans.length());
                        const Card *card = player->getRandomHandCard();
                        CardMoveReason reason(CardMoveReason::S_REASON_GIVE, player->objectName(), dingyuan->objectName(), "panshi", "");
                        room->obtainCard(dingyuan, card, reason, false);
                    }
                    dingyuans.removeOne(dingyuan);
                    room->setPlayerFlag(dingyuan, "-dingyuan");
                    foreach (ServerPlayer *p, dingyuans) {
                        if (!p->hasSkill("cixiao", true)) {
                            dingyuans.removeOne(p);
                            room->setPlayerFlag(p, "-dingyuan");
                        }
                    }

                    if (dingyuans.isEmpty()) break;
                }
            }
            catch (TriggerEvent triggerEvent) {
                if (triggerEvent == TurnBroken || triggerEvent == StageChange) {
                    foreach (ServerPlayer *p, room->getAlivePlayers()) {
                        if (p->hasFlag("dingyuan"))
                            room->setPlayerFlag(p, "-dingyuan");
                    }
                }
                throw triggerEvent;
            }

            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (p->hasFlag("dingyuan"))
                    room->setPlayerFlag(p, "-dingyuan");
            }
        } else {
            if (player->getPhase() != Player::Play) return false;
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.card || !damage.card->isKindOf("Slash")) return false;
            if (!damage.to->hasSkill("cixiao", true)) return false;
            if (event == DamageCaused) {
                if (damage.to->isDead()) return false;
                LogMessage log;
                log.type = "#PanshiDamage";
                log.from = player;
                log.to << damage.to;
                log.arg = objectName();
                log.arg2 = QString::number(++damage.damage);
                room->sendLog(log);
                room->notifySkillInvoked(player, objectName());
                room->broadcastSkillInvoke(objectName());
                data = QVariant::fromValue(damage);
            } else {
                player->endPlayPhase();
            }
        }
        return false;
    }
};

JieyinghCard::JieyinghCard()
{
    mute = true;
}

bool JieyinghCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.length() < Self->getMark("&jieyingh-SelfClear") && to_select->hasFlag("jieyingh_canchoose");
}

void JieyinghCard::onUse(Room *room, CardUseStruct &card_use) const
{
    foreach (ServerPlayer *p, card_use.to)
        room->setPlayerFlag(p, "jieyingh_extratarget");
}

class JieyinghVS : public ZeroCardViewAsSkill
{
public:
    JieyinghVS() : ZeroCardViewAsSkill("jieyingh")
    {
    }

    bool isEnabledAtPlay(const Player *) const
    {
        return false;
    }

    bool isEnabledAtResponse(const Player *, const QString &pattern) const
    {
        return pattern.contains("@@jieyingh");
    }

    const Card *viewAs() const
    {
        QString pattern = Sanguosha->currentRoomState()->getCurrentCardUsePattern();
        if (pattern=="@@jieyingh1")
            return new ExtraCollateralCard;
        return new JieyinghCard;
    }
};

class Jieyingh : public TriggerSkill
{
public:
    Jieyingh() : TriggerSkill("jieyingh")
    {
        events << PreCardUsed << Damage << EventPhaseStart;
        view_as_skill = new JieyinghVS;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == Damage) {
            if (player->getMark("&jieyingh-SelfClear") <= 0 || !player->hasFlag("CurrentPlayer")) return false;
            LogMessage log;
            log.type = "#JieyinghEffect";
            log.from = player;
            log.arg = objectName();
            room->sendLog(log);
            room->setPlayerCardLimitation(player, "use", ".", true);
        } else if (event == EventPhaseStart) {
			if (player->getPhase() != Player::Finish || !player->hasSkill(this)) return false;
			ServerPlayer *target = room->askForPlayerChosen(player, room->getOtherPlayers(player), "jieyingh", "@jieyingh-invoke", true, true);
			if (!target) return false;
			room->broadcastSkillInvoke("jieyingh");
			room->addPlayerMark(target, "&jieyingh-SelfClear");
        } else {
            if (player->getMark("&jieyingh-SelfClear") <= 0) return false;
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.to.isEmpty()||!player->hasFlag("CurrentPlayer")) return false;
            if (!use.card->isKindOf("Slash") && !use.card->isNDTrick()) return false;

            if (use.card->isKindOf("Collateral")) {
                for (int i = 1; i <= player->getMark("&jieyingh-SelfClear"); i++) {
                    bool canextra = false;
                    foreach (ServerPlayer *p, room->getAlivePlayers()) {
                        if (use.to.contains(p)) continue;
                        if (player->canUse(use.card, p)) {
                            canextra = true;
                            break;
                        }
                    }
                    if (!canextra) break;
					QStringList tos;
					tos << use.card->toString();
					foreach (ServerPlayer *t, use.to)
						tos << t->objectName();
					tos << objectName();
					room->setPlayerProperty(player, "extra_collateral", tos.join("+"));
                    room->askForUseCard(player, "@@jieyingh1", "@jieyingh:" + use.card->objectName());
					ServerPlayer *p = player->tag["ExtraCollateralTarget"].value<ServerPlayer *>();
					player->tag.remove("ExtraCollateralTarget");
					if (p) {
						use.to.append(p);
						room->sortByActionOrder(use.to);
						data = QVariant::fromValue(use);
					}
                }
            } else {
                bool canextra = false;
                foreach (ServerPlayer *p, room->getAlivePlayers()) {
                    if (use.to.contains(p)) continue;
                    if (player->canUse(use.card,p)) {
                        room->setPlayerFlag(p, "jieyingh_canchoose");
                        canextra = true;
                    }
                }
                if (!canextra) return false;
                player->tag["jieyinghData"] = data;
                if (!room->askForUseCard(player, "@@jieyingh", "@jieyingh:" + use.card->objectName())) return false;
                LogMessage log;
                foreach(ServerPlayer *p, room->getAlivePlayers()) {
                    room->setPlayerFlag(p, "-jieyingh_canchoose");
                    if (p->hasFlag("jieyingh_extratarget")) {
                        room->setPlayerFlag(p,"-jieyingh_extratarget");
                        log.to << p;
                    }
                }
                if (log.to.isEmpty()) return false;
				use.to << log.to;
                log.type = "#QiaoshuiAdd";
                log.from = player;
                log.card_str = use.card->toString();
                log.arg = "jieyingh";
                room->sendLog(log);
                room->sortByActionOrder(use.to);
                data = QVariant::fromValue(use);
            }
        }
        return false;
    }
};

class JieyinghTargetMod : public TargetModSkill
{
public:
    JieyinghTargetMod() : TargetModSkill("#jieyingh")
    {
        frequency = NotFrequent;
        pattern = ".";
    }
    int getDistanceLimit(const Player *from, const Card *card, const Player *) const
    {
        if (from->getMark("&jieyingh-SelfClear")>0&&from->hasFlag("CurrentPlayer")
			&&(card->isKindOf("Slash")||card->isNDTrick()))
            return 1000;
        return 0;
    }
};

class Weipo : public TriggerSkill
{
public:
    Weipo() : TriggerSkill("weipo")
    {
        events << CardFinished << TargetSpecified << EventPhaseStart;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() != Player::RoundStart) return false;
            player->tag["Weipo_Wuxiao"] = false;
        } else if (event == TargetSpecified) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card->isKindOf("Slash") && !use.card->isNDTrick()) return false;
            foreach (ServerPlayer *p, use.to) {
                if (p == use.from) continue;
                if (p->isDead() || !p->hasSkill(this) || p->tag["Weipo_Wuxiao"].toBool()) continue;
                if (p->getHandcardNum() >= p->getMaxHp()) continue;
                room->sendCompulsoryTriggerLog(p, objectName(), true, true);
                p->drawCards(p->getMaxHp() - p->getHandcardNum(), objectName());
                p->tag["weipo_" + use.card->toString()] = p->getHandcardNum() + 1;
            }
        } else {
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card->isKindOf("Slash") && !use.card->isNDTrick()) return false;
            foreach (ServerPlayer *p, room->getAllPlayers(true)) {
                int n = p->tag["weipo_" + use.card->toString()].toInt() - 1;
                if (n >= 0) {
                    p->tag.remove("weipo_" + use.card->toString());
                    if (p->isDead() || p->getHandcardNum() >= n) continue;
                    p->tag["Weipo_Wuxiao"] = true;
                    if (use.from->isAlive() && !p->isKongcheng()) {
                        const Card *c = room->askForExchange(p, "weipo", 1, 1, false, "@weipo-give:" + use.from->objectName());
                        CardMoveReason reason(CardMoveReason::S_REASON_GIVE, p->objectName(), use.from->objectName(), "weipo", "");
                        room->obtainCard(use.from, c, reason, false);
                    }
                }
            }
        }
        return false;
    }
};

class TenyearFuqi : public TriggerSkill
{
public:
    TenyearFuqi() : TriggerSkill("tenyearfuqi")
    {
        events << CardUsed;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("Slash") && !use.card->isNDTrick()) return false;

        LogMessage log;
        foreach (ServerPlayer *p, room->getOtherPlayers(use.from)) {
            if (use.from->distanceTo(p) != 1) continue;
            use.no_respond_list << p->objectName();
            log.to << p;
        }
        if (log.to.isEmpty()) return false;

        log.type = "#FuqiNoResponse";
        log.from = use.from;
        log.arg = objectName();
        log.card_str = use.card->toString();
        room->sendLog(log);
        room->notifySkillInvoked(use.from, objectName());
        room->broadcastSkillInvoke(objectName());

        data = QVariant::fromValue(use);
        return false;
    }
};

PingjianDialog *PingjianDialog::getInstance()
{
    static PingjianDialog *instance;
    if (instance == NULL)
        instance = new PingjianDialog();

    return instance;
}

PingjianDialog::PingjianDialog()
{
    setObjectName("pingjian");
    setWindowTitle(Sanguosha->translate("pingjian"));
    group = new QButtonGroup(this);

    button_layout = new QVBoxLayout;
    setLayout(button_layout);
    connect(group, SIGNAL(buttonClicked(QAbstractButton *)), this, SLOT(selectSkill(QAbstractButton *)));
}

void PingjianDialog::popup()
{
    Self->tag.remove(objectName());
    foreach (QAbstractButton *button, group->buttons()) {
        button_layout->removeWidget(button);
        group->removeButton(button);
        delete button;
    }

    QStringList ava_generals, pingjian_skills = Self->property("pingjian_has_used_skills").toStringList();
    foreach (QString general_name, Sanguosha->getLimitedGeneralNames()) {
        if (ava_generals.contains(general_name)) continue;
        const General *general = Sanguosha->getGeneral(general_name);
        if (!general) continue;
        foreach (const Skill *skill, general->getVisibleSkillList()) {
            if (skill->objectName() == "pingjian") continue;
            if (pingjian_skills.contains(skill->objectName())) continue;
            QString translation = skill->getDescription();
			if(translation.contains("出牌阶段限一次，") || translation.contains("阶段技，")){
				const ViewAsSkill *vs = Sanguosha->getViewAsSkill(skill->objectName());
				if (vs && vs->isEnabledAtPlay(Self)){
					ava_generals << general_name;
					break;
				}
			}
        }
    }

    QStringList generals;
    for (int i = 1; i <= 3; i++) {
        if (ava_generals.isEmpty()) break;
        QString general = ava_generals.at(qrand() % ava_generals.length());
        ava_generals.removeOne(general);
        generals << general;
    }
    if (generals.isEmpty()) return;

    foreach (QString general, generals) {
        bool has_general_button = false;

        foreach (const Skill *skill, Sanguosha->getGeneral(general)->getVisibleSkillList()) {
            if (skill->objectName() == "pingjian" || pingjian_skills.contains(skill->objectName())) continue;

            const ViewAsSkill *vs = Sanguosha->getViewAsSkill(skill->objectName());
            if (!vs || !vs->isEnabledAtPlay(Self)) continue;

            QString translation = skill->getDescription();
			if(translation.contains("出牌阶段限一次，") || translation.contains("阶段技，")){
				if (!has_general_button) {
					has_general_button = true;
					QAbstractButton *button = createSkillButton(general);
					button->setEnabled(false);
					button_layout->addWidget(button);
				}

				QAbstractButton *button = createSkillButton(skill->objectName());
				button->setEnabled(true);
				button_layout->addWidget(button);
			}

        }
    }

    exec();
}

void PingjianDialog::selectSkill(QAbstractButton *button)
{
    Self->tag[objectName()] = button->objectName();
    emit onButtonClick();
    accept();
}

QAbstractButton *PingjianDialog::createSkillButton(const QString &skill_name)
{
    const Skill *skill = Sanguosha->getSkill(skill_name);
    if (!skill) {
        if (!Sanguosha->getGeneral(skill_name)) return NULL;
    }

    QCommandLinkButton *button = new QCommandLinkButton(Sanguosha->translate(skill_name));
    button->setObjectName(skill_name);
    if (skill)
        button->setToolTip(skill->getDescription());

    group->addButton(button);
    return button;
}

PingjianCard::PingjianCard()
{
    will_throw = false;
    handling_method = Card::MethodNone;
}

/*bool PingjianCard::targetFixed() const
{
    QString skill_name = Self->tag["pingjian"].toString();
    if (skill_name.isEmpty()) return false;

    const ViewAsSkill *vs_skill = Sanguosha->getViewAsSkill(skill_name);
    if (vs_skill) {
        QList<const Card *> cards;
        foreach (int id, subcards)
            cards << Sanguosha->getCard(id);
        const Card *card = vs_skill->viewAs(cards);
        return card && card->targetFixed();
    }
    return false;
}*/

bool PingjianCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    QString skill_name = Self->tag["pingjian"].toString();
    if (skill_name.isEmpty()) return false;

    const ViewAsSkill *vs_skill = Sanguosha->getViewAsSkill(skill_name);
    if (vs_skill) {
        QList<const Card *> cards;
        foreach (int id, subcards)
            cards << Sanguosha->getCard(id);
        const Card *card = vs_skill->viewAs(cards);
        return card && card->targetFilter(targets, to_select, Self);
    }
    return false;
}

bool PingjianCard::targetsFeasible(const QList<const Player *> &targets, const Player *Self) const
{
    QString skill_name = Self->tag["pingjian"].toString();
    if (skill_name.isEmpty()) return false;

    const ViewAsSkill *vs_skill = Sanguosha->getViewAsSkill(skill_name);
    if (vs_skill) {
        QList<const Card *> cards;
        foreach (int id, subcards)
            cards << Sanguosha->getCard(id);
        const Card *card = vs_skill->viewAs(cards);
        return card && card->targetsFeasible(targets, Self);
    }
    return false;
}

void PingjianCard::onUse(Room *room, CardUseStruct &card_use) const
{
    QString skill_name = getUserString();
    if (skill_name.isEmpty()) return;

    QStringList skills = card_use.from->property("pingjian_has_used_skills").toStringList();
    skills << skill_name;
    room->setPlayerProperty(card_use.from, "pingjian_has_used_skills", skills);

    const ViewAsSkill *vs_skill = Sanguosha->getViewAsSkill(skill_name);
    if (vs_skill) {
        QList<const Card *> cards;
        foreach (int id, subcards)
            cards << Sanguosha->getCard(id);
		ClientPlayer *sp = Self;
		Self = (ClientPlayer *)card_use.from;
        const Card *card = vs_skill->viewAs(cards);
		Self = sp;
        if (card) {
            const Skill *skill = Sanguosha->getSkill(skill_name);
            if (skill) {
                if (skill->inherits("TriggerSkill")) {
                    const TriggerSkill *trigger_skill = qobject_cast<const TriggerSkill *>(skill);
                    room->getThread()->addTriggerSkill(trigger_skill);
                }
                foreach (const Skill *related_skill, Sanguosha->getRelatedSkills(skill_name)) {
                    if (!related_skill->isVisible() && related_skill->inherits("TriggerSkill")) {
                        const TriggerSkill *trigger_skill = qobject_cast<const TriggerSkill *>(related_skill);
                        room->getThread()->addTriggerSkill(trigger_skill);
                    }
                }
            }

            LogMessage log;
            log.from = card_use.from;
            log.type = "#InvokeSkill";
            log.arg = "pingjian";
            room->sendLog(log);
            room->notifySkillInvoked(card_use.from, "pingjian");
            room->broadcastSkillInvoke("pingjian");

            room->addPlayerHistory(card_use.from, card->getClassName());

            CardUseStruct new_card_use;
            new_card_use.card = card;
            new_card_use.from = card_use.from;
            new_card_use.to = card_use.to;

            if (!card->isMute())
                room->broadcastSkillInvoke(skill_name);
            card->onUse(room, new_card_use);
        }
    }
}

class PingjianVS : public ViewAsSkill
{
public:
    PingjianVS() : ViewAsSkill("pingjian")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("PingjianCard");
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        QString skill_name = Self->tag["pingjian"].toString();
        if (skill_name.isEmpty()) return false;
        const ViewAsSkill *vs_skill = Sanguosha->getViewAsSkill(skill_name);
        if (vs_skill) return vs_skill->viewFilter(selected, to_select);
        return false;
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        QString skill_name = Self->tag["pingjian"].toString();
        if (skill_name.isEmpty()) return NULL;
        const ViewAsSkill *vs_skill = Sanguosha->getViewAsSkill(skill_name);
        if (vs_skill) {
            const Card *card = vs_skill->viewAs(cards);
            if (card) {
                PingjianCard *pj = new PingjianCard;
                pj->addSubcards(cards);
                pj->setUserString(skill_name);
                return pj;
            }
        }
        return NULL;
    }
};

class Pingjian : public TriggerSkill
{
public:
    Pingjian() : TriggerSkill("pingjian")
    {
        events << Damaged << EventPhaseStart;
        view_as_skill = new PingjianVS;
    }

    QDialog *getDialog() const
    {
        return PingjianDialog::getInstance();
    }

    void getpingjianskill(ServerPlayer *source, const QString &str, const QString &strr, TriggerEvent event, QVariant &data) const
    {
        Room *room = source->getRoom();
        QStringList ava_generals, pingjian_skills = source->property("pingjian_has_used_skills").toStringList();
        foreach (QString general_name, Sanguosha->getLimitedGeneralNames()) {
            if (ava_generals.contains(general_name)) continue;
            const General *general = Sanguosha->getGeneral(general_name);
            foreach (const Skill *skill, general->getVisibleSkillList()) {
                if (skill->objectName() == "pingjian") continue;
                if (pingjian_skills.contains(skill->objectName())) continue;

                if (!skill->inherits("TriggerSkill")) continue;
                const TriggerSkill *triggerskill = Sanguosha->getTriggerSkill(skill->objectName());
                if (!triggerskill) continue;
                bool has_event = false;
                if (triggerskill->hasEvent(event))
                    has_event = true;
                else {
                    foreach (const Skill *related_sk, Sanguosha->getRelatedSkills(skill->objectName())) {
                        if (!related_sk || !related_sk->inherits("TriggerSkill")) continue;
                        const TriggerSkill *related_trigger = Sanguosha->getTriggerSkill(related_sk->objectName());
                        if (!related_trigger || !related_trigger->hasEvent(event)) continue;
                        has_event = true;
                    }
                }
                if (!has_event) continue;

                QString translation = skill->getDescription();
                if (!translation.contains(str) && !strr.isEmpty() && !translation.contains(strr)) continue;
                if (str == "结束阶段" && (translation.contains("的结束阶段") || translation.contains("结束阶段结束"))) continue;
                ava_generals << general_name;
				break;
            }
        }

        QStringList generals;
        for (int i = 1; i <= 3; i++) {
            if (ava_generals.isEmpty()) break;
            QString general = ava_generals.at(qrand() % ava_generals.length());
            ava_generals.removeOne(general);
            generals << general;
        }
        if (generals.isEmpty()) return;

        QString general = room->askForGeneral(source, generals);

        QStringList skills;
        foreach (const Skill *skill, Sanguosha->getGeneral(general)->getVisibleSkillList()) {
            if (skill->objectName() == "pingjian") continue;
            if (pingjian_skills.contains(skill->objectName())) continue;

            if (!skill->inherits("TriggerSkill")) continue;
            const TriggerSkill *triggerskill = Sanguosha->getTriggerSkill(skill->objectName());
            if (!triggerskill) continue;
            bool has_event = false;
            if (triggerskill->hasEvent(event))
                has_event = true;
            else {
                foreach (const Skill *related_sk, Sanguosha->getRelatedSkills(skill->objectName())) {
                    if (!related_sk || !related_sk->inherits("TriggerSkill")) continue;
                    const TriggerSkill *related_trigger = Sanguosha->getTriggerSkill(related_sk->objectName());
                    if (!related_trigger || !related_trigger->hasEvent(event)) continue;
                    has_event = true;
                }
            }
            if (!has_event) continue;

            QString translation = skill->getDescription();
            if (!translation.contains(str) && !strr.isEmpty() && !translation.contains(strr)) continue;
            if (str == "结束阶段" && (translation.contains("的结束阶段") || translation.contains("结束阶段结束"))) continue;
            skills << skill->objectName();
        }
        if (skills.isEmpty()) return;

        QString skill_name = room->askForChoice(source, "pingjian", skills.join("+"));
        pingjian_skills << skill_name;
        room->setPlayerProperty(source, "pingjian_has_used_skills", pingjian_skills);

        const TriggerSkill *triggerskill = Sanguosha->getTriggerSkill(skill_name);
        if (!triggerskill) return;
        bool has_event = false;
        if (triggerskill->getTriggerEvents().contains(event))
            has_event = true;
        else {
            foreach (const Skill *related_sk, Sanguosha->getRelatedSkills(skill_name)) {
                if (!related_sk || !related_sk->inherits("TriggerSkill")) continue;
                const TriggerSkill *related_trigger = Sanguosha->getTriggerSkill(related_sk->objectName());
                if (!related_trigger || !related_trigger->hasEvent(event)) continue;
                has_event = true;
                triggerskill = related_trigger;
                break;
            }
        }
        room->setPlayerProperty(source, "pingjian_triggerskill", skill_name);
        if (!has_event || !triggerskill->triggerable(source)) {
            room->setPlayerProperty(source, "pingjian_triggerskill", "");
            return;
        }

        if (triggerskill->getFrequency(source) == Skill::Wake) {
            if (!triggerskill->triggerable(source)) {
                room->setPlayerProperty(source, "pingjian_triggerskill", "");
                return;
            }
        }

        room->getThread()->addTriggerSkill(triggerskill);
        try {
            triggerskill->trigger(event, room, source, data);
        }catch (TriggerEvent triggerEvent) {
            if (triggerEvent == TurnBroken || triggerEvent == StageChange)
                room->setPlayerProperty(source, "pingjian_triggerskill", "");
            throw triggerEvent;
        }
        room->setPlayerProperty(source, "pingjian_triggerskill", "");
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == Damaged) {
            if (!player->askForSkillInvoke(this)) return false;
            room->broadcastSkillInvoke(objectName());
            getpingjianskill(player, "你受到伤害后", "你受到1点伤害后", event, data);
        } else if (event == EventPhaseStart) {
            if (player->getPhase() != Player::Finish) return false;
            if (!player->askForSkillInvoke(this)) return false;
            room->broadcastSkillInvoke(objectName());
            getpingjianskill(player, "结束阶段", "结束阶段开始", event, data);
        }
        return false;
    }
};

SecondYujueCard::SecondYujueCard() : YujueCard("secondzhihu")
{
    target_fixed = true;
}

class SecondYujueVS : public ZeroCardViewAsSkill
{
public:
    SecondYujueVS() : ZeroCardViewAsSkill("secondyujue")
    {
    }

    const Card *viewAs() const
    {
        return new SecondYujueCard;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->hasEquipArea() && !player->hasUsed("SecondYujueCard");
    }
};

class SecondYujue : public PhaseChangeSkill
{
public:
    SecondYujue() : PhaseChangeSkill("secondyujue")
    {
        view_as_skill = new SecondYujueVS;
		waked_skills = "secondzhihu";
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::RoundStart) return false;
        QStringList names = player->tag["secondzhihu_names"].toStringList();
        if (names.isEmpty()) return false;
        player->tag.remove("secondzhihu_names");
        QList<ServerPlayer *> targets;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (!names.contains(p->objectName())) continue;
            if (!p->hasSkill("secondzhihu", true)) continue;
            targets << p;
        }
        if (targets.isEmpty()) return false;
        room->sortByActionOrder(targets);
        foreach (ServerPlayer *p, targets) {
            if (p->isDead() || !p->hasSkill("secondzhihu", true)) continue;
            room->detachSkillFromPlayer(p, "secondzhihu");
        }
        return false;
    }
};

class Zhihu : public TriggerSkill
{
public:
    Zhihu() : TriggerSkill("zhihu")
    {
        events << Damage;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!room->hasCurrent()) return false;
        if (player->getMark("zhihu-Clear") >= 2) return false;
        DamageStruct damage = data.value<DamageStruct>();
        if (damage.from == damage.to) return false;
        room->sendCompulsoryTriggerLog(player, objectName(), true, true);
        room->addPlayerMark(player, "zhihu-Clear");
        player->drawCards(2, objectName());
        return false;
    }
};

class SecondZhihu : public TriggerSkill
{
public:
    SecondZhihu() : TriggerSkill("secondzhihu")
    {
        events << Damage;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!room->hasCurrent()) return false;
        if (player->getMark("secondzhihu-Clear") >= 3) return false;
        DamageStruct damage = data.value<DamageStruct>();
        if (damage.from == damage.to) return false;
        room->sendCompulsoryTriggerLog(player, objectName(), true, true);
        room->addPlayerMark(player, "secondzhihu-Clear");
        player->drawCards(1, objectName());
        return false;
    }
};

class Gongjian : public TriggerSkill
{
public:
    Gongjian() : TriggerSkill("gongjian")
    {
        events << TargetSpecified << CardFinished;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("Slash")) return false;
		if(event==CardFinished){
			QStringList names;
			foreach (ServerPlayer *p, use.to) {
				if (names.contains(p->objectName())) continue;
				names << p->objectName();
			}
			room->setTag("gongjian_slash_targets", names);
			return false;
		}
        QStringList names = room->getTag("gongjian_slash_targets").toStringList();

        bool same = false;
        foreach (ServerPlayer *p, use.to) {
            if (!names.contains(p->objectName())) continue;
            same = true;
            break;
        }
        if (!same) return false;

        foreach (ServerPlayer *player, room->getAllPlayers()) {
            if (player->isDead() || !player->hasSkill(this)) continue;
            foreach (ServerPlayer *p, use.to) {
                if (player->isDead() || player->getMark("gongjian-Clear") > 0) return false;
                if (p->isDead() || !player->canDiscard(p, "he")) continue;
                player->tag["gongjianData"] = data;
                bool invoke = player->askForSkillInvoke(this, p);
                player->tag.remove("gongjianData");
                if (!invoke) continue;
                player->peiyin(this);
                room->addPlayerMark(player, "gongjian-Clear");
				QList<int> cards;

                for (int i = 0; i < 2; ++i) {
                    if (p->getCardCount()<=i) break;
                    int id = room->askForCardChosen(player, p, "he", objectName(), false, Card::MethodDiscard, cards, i > 0);
                    if (id < 0) break;
                    cards << id;
                }

                if (!cards.isEmpty()) {
                    DummyCard dummy(cards);
                    room->throwCard(&dummy, objectName(), p, player);
                    DummyCard *slash = new DummyCard;
                    slash->deleteLater();
                    foreach (int id, cards) {
                        if (!Sanguosha->getCard(id)->isKindOf("Slash")) continue;
                        slash->addSubcard(id);
                    }
                    if (slash->subcardsLength() <= 0) continue;
                    room->obtainCard(player, slash, true);
                }
            }
        }
        return false;
    }
};

class Kuimang : public TriggerSkill
{
public:
    Kuimang() : TriggerSkill("kuimang")
    {
        events << Death;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DeathStruct death = data.value<DeathStruct>();
        if (!player->tag["kuimang_damage_"+death.who->objectName()].toBool()) return false;
        room->sendCompulsoryTriggerLog(player, objectName(), true, true);
        player->drawCards(2, objectName());
        return false;
    }
};

class KuimangRecord : public TriggerSkill
{
public:
    KuimangRecord() : TriggerSkill("#kuimang-record")
    {
        events << DamageDone;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *, ServerPlayer *, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (damage.from) damage.from->tag["kuimang_damage_"+damage.to->objectName()] = true;
        return false;
    }
};

SpNiluanCard::SpNiluanCard()
{
    mute = true;
    will_throw = false;
    handling_method = Card::MethodUse;
}

bool SpNiluanCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    const Card *card = Sanguosha->getCard(getSubcards().first());
    Slash *slash = new Slash(card->getSuit(), card->getNumber());
    slash->addSubcard(card);
    slash->setSkillName("spniluan");
    slash->deleteLater();
    return !Self->isLocked(slash) && slash->targetFilter(targets, to_select, Self);
}

void SpNiluanCard::onUse(Room *room, CardUseStruct &card_use) const
{
    Slash *slash = new Slash(getSuit(), getNumber());
    slash->addSubcard(this);
    slash->setSkillName("spniluan");
    room->setCardFlag(slash, "spniluan_slash");
    slash->deleteLater();
    room->useCard(CardUseStruct(slash, card_use.from, card_use.to), true);
}

class SpNiluanVS : public OneCardViewAsSkill
{
public:
    SpNiluanVS() : OneCardViewAsSkill("spniluan")
    {
        filter_pattern = ".|black";
        response_or_use = true;
    }

    const Card *viewAs(const Card *card) const
    {
        SpNiluanCard *c = new SpNiluanCard;
        c->addSubcard(card);
        return c;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return Slash::IsAvailable(player);
    }
};

class SpNiluan : public TriggerSkill
{
public:
    SpNiluan() : TriggerSkill("spniluan")
    {
        events << CardFinished;
        view_as_skill = new SpNiluanVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *, ServerPlayer *, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
		if (!use.card->getSkillNames().contains(objectName()) && !use.card->hasFlag("spniluan_slash")) return false;
		if (use.card->hasFlag("DamageDone")) return false;
		use.m_addHistory = false;
		data = QVariant::fromValue(use);
        return false;
    }
};

WeiwuCard::WeiwuCard()
{
    mute = true;
    will_throw = false;
    handling_method = Card::MethodUse;
}

bool WeiwuCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    const Card *card = Sanguosha->getCard(getSubcards().first());
    Snatch *snatch = new Snatch(card->getSuit(), card->getNumber());
    snatch->addSubcard(card);
    snatch->setSkillName("weiwu");
    snatch->deleteLater();
    return !Self->isLocked(snatch) && snatch->targetFilter(targets, to_select, Self)
		&& to_select->getHandcardNum() >= Self->getHandcardNum();
}

void WeiwuCard::onUse(Room *room, CardUseStruct &card_use) const
{
    Snatch *snatch = new Snatch(getSuit(), getNumber());
    snatch->setSkillName("weiwu");
    snatch->addSubcard(this);
    snatch->deleteLater();
	card_use.card = snatch;
    room->useCard(card_use, true);
}

class Weiwu : public OneCardViewAsSkill
{
public:
    Weiwu() : OneCardViewAsSkill("weiwu")
    {
        filter_pattern = ".|red";
        response_or_use = true;
    }

    const Card *viewAs(const Card *card) const
    {
        WeiwuCard *c = new WeiwuCard;
        c->addSubcard(card);
        return c;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        Snatch *snatch = new Snatch(Card::NoSuit, 0);
        snatch->setSkillName("weiwu");
        snatch->deleteLater();
        return !player->hasUsed("WeiwuCard") && !player->isLocked(snatch);
    }
};



TenyearLzPackage::TenyearLzPackage()
    : Package("tenyear_lz")
{




    General *sp_hansui = new General(this, "sp_hansui", "qun", 4);
    sp_hansui->addSkill(new SpNiluan);
    sp_hansui->addSkill(new Weiwu);
    addMetaObject<SpNiluanCard>();
    addMetaObject<WeiwuCard>();

    General *zhujun = new General(this, "zhujun", "qun", 4);
    zhujun->addSkill(new Gongjian);
    zhujun->addSkill(new Kuimang);
    zhujun->addSkill(new KuimangRecord);
    related_skills.insertMulti("kuimang", "#kuimang-record");

    General *second_liuhong = new General(this, "second_liuhong", "qun", 4);
    second_liuhong->addSkill(new SecondYujue);
    second_liuhong->addSkill("tuxing");
    addMetaObject<SecondYujueCard>();
	skills << new Zhihu << new SecondZhihu;

    General *xushao = new General(this, "xushao", "qun", 4);
    xushao->addSkill(new Pingjian);
    addMetaObject<PingjianCard>();


    General *tenyear_quyi = new General(this, "tenyear_quyi", "qun", 4);
    tenyear_quyi->addSkill(new TenyearFuqi);
    tenyear_quyi->addSkill("jiaozi");

    General *hanfu = new General(this, "hanfu", "qun", 4);
    hanfu->addSkill(new Jieyingh);
    hanfu->addSkill(new JieyinghTargetMod);
    hanfu->addSkill(new Weipo);
    related_skills.insertMulti("jieyingh", "#jieyingh");
    addMetaObject<JieyinghCard>();

    General *tenyear_dingyuan = new General(this, "tenyear_dingyuan*xh_tianzhu", "qun", 4);
    tenyear_dingyuan->addSkill(new Cixiao);
    tenyear_dingyuan->addSkill(new CixiaoSkill);
    tenyear_dingyuan->addSkill(new Xianshuai);
    tenyear_dingyuan->addSkill(new XianshuaiRecord);
    addMetaObject<CixiaoCard>();
	skills << new Panshi;

    General *wangrong = new General(this, "wangrong", "qun", 3, false);
    wangrong->addSkill(new Minsi);
    wangrong->addSkill(new MinsiTargetMod);
    wangrong->addSkill(new Jijing);
    wangrong->addSkill(new Zhuide);
    related_skills.insertMulti("minsi", "#minsi-target");
    addMetaObject<MinsiCard>();
    addMetaObject<JijingCard>();


    General *tenyear_taoqian = new General(this, "tenyear_taoqian", "qun", 3);
    tenyear_taoqian->addSkill("zhaohuo");
    tenyear_taoqian->addSkill(new TenyearYixiang);
    tenyear_taoqian->addSkill(new TenyearYirang("tenyearyirang"));

    General *second_tenyear_taoqian = new General(this, "second_tenyear_taoqian", "qun", 3);
    second_tenyear_taoqian->addSkill("zhaohuo");
    second_tenyear_taoqian->addSkill("tenyearyixiang");
    second_tenyear_taoqian->addSkill(new TenyearYirang("secondtenyearyirang"));

    General *second_caosong = new General(this, "second_caosong", "wei", 4);
    second_caosong->addSkill("lilu");
    second_caosong->addSkill("yizhengc");

    General *zhangmiao = new General(this, "zhangmiao", "qun", 4);
    zhangmiao->addSkill(new Mouni("mouni"));
    zhangmiao->addSkill(new MouniDying("mouni"));
    zhangmiao->addSkill(new Zongfan);
    zhangmiao->addRelateSkill("zhangu");
    related_skills.insertMulti("mouni", "#mouni-dying");

    General *second_zhangmiao = new General(this, "second_zhangmiao", "qun", 4);
    second_zhangmiao->addSkill(new Mouni("secondmouni"));
    second_zhangmiao->addSkill(new MouniDying("secondmouni"));
    second_zhangmiao->addSkill("zongfan");
    second_zhangmiao->addRelateSkill("zhangu");
    related_skills.insertMulti("secondmouni", "#secondmouni-dying");
	skills << new Zhangu;

    General *qiuliju = new General(this, "qiuliju", "qun", 6);
    qiuliju->setStartHp(4);
    qiuliju->addSkill(new Koulve("koulve"));
    qiuliju->addSkill(new Suirenq);

    General *second_qiuliju = new General(this, "second_qiuliju", "qun", 6);
    second_qiuliju->setStartHp(4);
    second_qiuliju->addSkill(new Koulve("secondkoulve"));
    second_qiuliju->addSkill("suirenq");


    General *tenyear_dongcheng = new General(this, "tenyear_dongcheng", "qun", 4);
    tenyear_dongcheng->addSkill(new Xuezhao("xuezhao"));
    addMetaObject<XuezhaoCard>();

    General *second_tenyear_dongcheng = new General(this, "second_tenyear_dongcheng", "qun", 4);
    second_tenyear_dongcheng->addSkill(new Xuezhao("secondxuezhao"));
    addMetaObject<SecondXuezhaoCard>();

    General *tenyear_hucheer = new General(this, "tenyear_hucheer", "qun", 4);
    tenyear_hucheer->addSkill(new TenyearDaoji);
    tenyear_hucheer->addSkill(new TenyearDaojiLimit);
    tenyear_hucheer->addSkill(new Fuzhong);
    tenyear_hucheer->addSkill(new FuzhongMax);
    tenyear_hucheer->addSkill(new FuzhongDistance);
    related_skills.insertMulti("tenyeardaoji", "#tenyeardaoji-limit");
    related_skills.insertMulti("fuzhong", "#fuzhong-max");
    related_skills.insertMulti("fuzhong", "#tenyeardaoji-distance");

    General *tenyear_zoushi = new General(this, "tenyear_zoushi", "qun", 3, false);
    tenyear_zoushi->addSkill(new TenyearHuoshui);
    tenyear_zoushi->addSkill(new TenyearHuoshuiClear);
    tenyear_zoushi->addSkill(new TenyearQingcheng);
    related_skills.insertMulti("tenyearhuoshui", "#tenyearhuoshui-clear");
    addMetaObject<TenyearHuoshuiCard>();
    addMetaObject<TenyearQingchengCard>();


    General *haomeng = new General(this, "haomeng", "qun", 7);
    haomeng->addSkill(new Xiongmang);
    addMetaObject<XiongmangCard>();

    General *yanfuren = new General(this, "yanfuren", "qun", 3, false);
    yanfuren->addSkill(new Channi);
    yanfuren->addSkill(new Nifu);
    addMetaObject<ChanniCard>();

    General *tenyear_zhuling = new General(this, "tenyear_zhuling", "wei", 4);
    tenyear_zhuling->addSkill(new TenyearZhanyi);
    tenyear_zhuling->addSkill(new TenyearZhanyiEffect);
    tenyear_zhuling->addSkill(new TenyearZhanyiTarget);
    related_skills.insertMulti("tenyearzhanyi", "#tenyearzhanyi");
    related_skills.insertMulti("tenyearzhanyi", "#tenyearzhanyi-mod");

    General *yanrou = new General(this, "yanrou*xh_huben", "wei", 4);
    yanrou->addSkill(new Choutao);
    yanrou->addSkill(new Xiangshu);

}
ADD_PACKAGE(TenyearLz)

class Zhenze : public PhaseChangeSkill
{
public:
    Zhenze() : PhaseChangeSkill("zhenze")
    {
    }

    int zhenzeJudge(ServerPlayer *player) const
    {
        int hand = player->getHandcardNum(), hp = player->getHp();
        if (hand > hp)
            return 1;
        if (hand == hp)
            return 0;
        return -1;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Discard) return false;

        int zhenze = zhenzeJudge(player);
        QStringList choices;
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (zhenzeJudge(p) != zhenze && !choices.contains("lose"))
                choices << "lose";
            else if (zhenzeJudge(p) == zhenze && !choices.contains("recover")) {
                if (p->isWounded())
                    choices << "recover";
            }
        }
        if (choices.isEmpty()) return false;
        choices << "cancel";

        QString choice = room->askForChoice(player, objectName(), choices.join("+"));
        if (choice == "cancel") return false;

        LogMessage log;
        log.type = "#InvokeSkill";
        log.from = player;
        log.arg = objectName();
        room->sendLog(log);
        room->notifySkillInvoked(player, objectName());
        player->peiyin(this);

        zhenze = zhenzeJudge(player);
        if (choice == "lose") {
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (zhenzeJudge(p) != zhenze && p->isAlive())
                    room->loseHp(HpLostStruct(p, 1, objectName(), player));
            }
        } else {
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (zhenzeJudge(p) == zhenze && p->isAlive())
                    room->recover(p, RecoverStruct("zhenze", player));
            }
        }

        return false;
    }
};

AnliaoCard::AnliaoCard()
{
}

bool AnliaoCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    if (!targets.isEmpty() || to_select->isNude()) return false;
    if (to_select != Self)
        return true;
    else {
        bool can_recast_self = false;
        foreach (const Card *c, Self->getHandcards() + Self->getEquips()) {
            if (!Self->isCardLimited(c, Card::MethodRecast)) {
                can_recast_self = true;
                break;
            }
        }
        return can_recast_self;
    }
}

void AnliaoCard::onEffect(CardEffectStruct &effect) const
{
    ServerPlayer *from = effect.from, *to = effect.to;
    if (to->isNude()) return;

    Room *room = from->getRoom();

    if (from == to) {
        bool can_recast_self = false;
        foreach (const Card *c, from->getHandcards() + from->getEquips()) {
            if (!from->isCardLimited(c, Card::MethodRecast)) {
                can_recast_self = true;
                break;
            }
        }
        if (!can_recast_self) return;
    }

    int id = room->askForCardChosen(from, to, "he", "anliao", false, Card::MethodRecast);
    if (id < 0) return;

    CardMoveReason reason(CardMoveReason::S_REASON_RECAST, to->objectName(), "anliao", "");
    room->moveCardTo(Sanguosha->getCard(id), to, NULL, Player::DiscardPile, reason);
    //from->broadcastSkillInvoke("@recast");

    LogMessage log;
    log.type = "#UseCard_Recast";
    log.from = to;
    log.card_str = QString::number(id);
    room->sendLog(log);

    to->drawCards(1, "recast");
}

class Anliao : public ZeroCardViewAsSkill
{
public:
    Anliao() : ZeroCardViewAsSkill("anliao")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        int qun = 0;
        if (player->getKingdom() == "qun")
            qun++;
        foreach (const Player *p, player->getAliveSiblings()) {
            if (p->getKingdom() == "qun")
                qun++;
        }
        return player->usedTimes("AnliaoCard") < qun;
    }

    const Card *viewAs() const
    {
        return new AnliaoCard;
    }
};

class XiangshuZK : public PhaseChangeSkill
{
public:
    XiangshuZK() : PhaseChangeSkill("xiangshuzk")
    {
        waked_skills = "#xiangshuzk";
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive() && target->getPhase() == Player::Play;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (player->isDead()) break;
            if (p->isDead() || !p->hasSkill(this)) continue;
            QString choice = room->askForChoice(p, objectName(), "0+1+2+3+4+5+cancel", QVariant::fromValue(player));
            if (choice == "cancel") continue;

            LogMessage log;
            log.type = "#InvokeSkill";
            log.from = p;
            log.arg = objectName();
            room->sendLog(log);
            room->notifySkillInvoked(p, objectName());
            p->peiyin(this);

            if (!p->isKongcheng() && room->askForDiscard(p, objectName(), 1, 1, true, false, "@xiangshuzk-card:" + choice))
                room->addPlayerMark(player, "&xiangshuzk+#" + p->objectName() + "+" + choice + "-PlayClear", 1, QList<ServerPlayer *>() << p);
            else
                room->addPlayerMark(player, "&xiangshuzk+#" + p->objectName() + "+" + choice + "-PlayClear");
        }
        return false;
    }
};

class XiangshuZKEffect : public TriggerSkill
{
public:
    XiangshuZKEffect() : TriggerSkill("#xiangshuzk")
    {
        events << EventPhaseEnd;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive() && target->getPhase() == Player::Play;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (player->isDead()) break;
            if (p->isDead()) continue;
            QList<int> numbers;
            foreach (QString mark, player->getMarkNames()) {
                if (player->getMark(mark)<1||!mark.startsWith("&xiangshuzk+#"+p->objectName())) continue;
                QStringList marks1 = mark.split("-");
                if (marks1.length() != 2) continue;
                QStringList marks2 = marks1.first().split("+");
                if (marks2.length() != 3) continue;
                bool ok;
                int num = marks2.last().toInt(&ok);
                if (ok) numbers << num;
            }
            int hand = player->getHandcardNum();
            foreach (int num, numbers) {
                if (p->isDead() || player->isDead()) break;
                if (qAbs(hand - num) <= 1) {
                    room->sendCompulsoryTriggerLog(p, "xiangshuzk", true, true);
					if(!player->isNude()){
						int id = room->askForCardChosen(p, player, "he", "xiangshuzk");
						room->obtainCard(p, id);
					}
					if (hand == num && p->isAlive() && player->isAlive())
						room->damage(DamageStruct("xiangshuzk", p, player));
                }
            }
        }
        return false;
    }
};

class Juying : public TriggerSkill
{
public:
    Juying() : TriggerSkill("juying")
    {
        events << EventPhaseEnd;
        waked_skills = "#juying,#juying-target";
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->getPhase() != Player::Play) return false;
		int times = player->getMark("JuyingUsedSlashTimes-PlayClear");
		Slash *slash = new Slash(Card::NoSuit, 0);
		slash->deleteLater();
		if (times >= 1 + Sanguosha->correctCardTarget(TargetModSkill::Residue, player, slash)) return false;
		QStringList choices, chosen;
		choices << "cishu" << "maxcards" << "draw" << "cancel";
		while (player->isAlive()) {
			QString choice = room->askForChoice(player, objectName(), choices.join("+"), data, chosen.join("+"));
			if (choice == "cancel") break;
			choices.removeOne(choice);
			chosen << choice;
			LogMessage log;
			log.from = player;
			if (chosen.length()<2) {
				log.type = "#InvokeSkill";
				log.arg = objectName();
				room->sendLog(log);
				room->notifySkillInvoked(player, objectName());
				player->peiyin(this);
			}
			log.type = "#FumianFirstChoice";
			log.arg = "juying:" + choice.split("=").first();
			room->sendLog(log);
			if (choice == "cishu") {
				int turn = player->getMark("Global_TurnCount2") + 1;
				room->addPlayerMark(player, "&juying_cishu+#" + QString::number(turn));
			} else if (choice == "maxcards")
				room->addMaxCards(player, 2);
			else
				player->drawCards(3, objectName());
		}
		int length = chosen.length(), cha = qAbs(player->getHp() - chosen.length());
		if (player->isDead() || length <= player->getHp() || player->isNude() || player->getCardCount() < cha) return false;
		room->askForDiscard(player, objectName(), cha, cha, false, true);
        return false;
    }
};

class JuyingClear : public TriggerSkill
{
public:
    JuyingClear() : TriggerSkill("#juying")
    {
        events << EventPhaseChanging << PreCardUsed;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if(event==PreCardUsed){
			if (player->getPhase() != Player::Play) return false;
            CardUseStruct use = data.value<CardUseStruct>();
			if(use.card->isKindOf("Slash"))
				player->addMark("JuyingUsedSlashTimes-PlayClear");
		}else{
			if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
			int turn = player->getMark("Global_TurnCount2");
			room->setPlayerMark(player, "&juying_cishu+#" + QString::number(turn), 0);
		}
        return false;
    }
};

class JuyingTargetMod : public TargetModSkill
{
public:
    JuyingTargetMod() : TargetModSkill("#juying-target")
    {
        frequency = NotFrequent;
    }

    int getResidueNum(const Player *from, const Card *, const Player *) const
    {
        return from->getMark("&juying_cishu+#" + QString::number(from->getMark("Global_TurnCount2")));
    }
};

class Suoliang : public TriggerSkill
{
public:
    Suoliang() : TriggerSkill("suoliang")
    {
        events << Damage;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (damage.to == player || damage.to->isNude() || !room->hasCurrent() || player->getMark("suoliangUsed-Clear") > 0) return false;
        int maxhp = qMin(damage.to->getMaxHp(), 5);
        if (maxhp <= 0) return false;

        if (!player->askForSkillInvoke(this, damage.to)) return false;
        player->peiyin(this);
        room->addPlayerMark(player, "suoliangUsed-Clear");

        QList<int> cards;
        for (int i = 0; i < maxhp; ++i) {
            if (damage.to->getCardCount()<=i) break;
            int id = room->askForCardChosen(player, damage.to, "he", objectName(), false, Card::MethodNone, cards, i > 0);
            if (id < 0) break;
            cards << id;
        }
        room->showCard(damage.to, cards);

        QList<int> gets;
        foreach (int id, cards) {
            Card::Suit suit = Sanguosha->getCard(id)->getSuit();
            if (suit == Card::Heart || suit == Card::Club)
                gets << id;
        }
        if (gets.isEmpty()) {
            foreach (int id, cards) {
                if (player->canDiscard(damage.to, id))
                    gets << id;
            }
            if (!gets.isEmpty()) {
                DummyCard dummy(gets);
                room->throwCard(&dummy, objectName(), damage.to, player);
            }
        } else {
            DummyCard dummy(gets);
            CardMoveReason reason(CardMoveReason::S_REASON_EXTRACTION, player->objectName());
            room->obtainCard(player, &dummy, reason);
        }
        return false;
    }
};

class Qinbao : public TriggerSkill
{
public:
    Qinbao() : TriggerSkill("qinbao")
    {
        events << CardUsed;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.card->isKindOf("Slash") || use.card->isNDTrick()) {
            LogMessage log;
            int hand = player->getHandcardNum();
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (p->getHandcardNum() < hand) continue;
                use.no_respond_list << p->objectName();
                log.to << p;
            }
            if (log.to.isEmpty()) return false;

            log.type = "#FuqiNoResponse";
            log.from = player;
            log.arg = objectName();
            log.card_str = use.card->toString();
            room->sendLog(log);
            room->notifySkillInvoked(player, objectName());
            player->peiyin(this);
            data = QVariant::fromValue(use);
        }
        return false;
    }
};

KanjiCard::KanjiCard()
{
    target_fixed = true;
}

void KanjiCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    if (source->isKongcheng()) return;
    room->showAllCards(source);
    QList<Card::Suit> suits;
    foreach (const Card *c, source->getHandcards()) {
        Card::Suit suit = c->getSuit();
        if (suits.contains(suit))
            return;
        suits << suit;
    }
    source->drawCards(2, "kanji");
}

class KanjiVS : public ZeroCardViewAsSkill
{
public:
    KanjiVS() : ZeroCardViewAsSkill("kanji")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->isKongcheng() && player->usedTimes("KanjiCard") < 2;
    }

    const Card *viewAs() const
    {
        return new KanjiCard;
    }
};

class Kanji : public TriggerSkill
{
public:
    Kanji() : TriggerSkill("kanji")
    {
        events << CardsMoveOneTime << EventPhaseChanging;
        view_as_skill = new KanjiVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == CardsMoveOneTime) {
            if (!room->hasCurrent()) return false;
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.to != player || move.to_place != Player::PlaceHand || move.reason.m_reason != CardMoveReason::S_REASON_DRAW ||
                    move.reason.m_skillName != objectName() || !move.from_places.contains(Player::DrawPile)) return false;
            QList<int> hands = player->handCards(), ids = move.card_ids;
            QList<Card::Suit> suits, old_suits;
            foreach (int id, hands) {
                Card::Suit suit = Sanguosha->getCard(id)->getSuit();
                if (!suits.contains(suit))
                    suits << suit;
                if (ids.contains(id)) continue;
                if (old_suits.contains(suit)) continue;
                old_suits << suit;
            }
            if (suits.length() >= 4 && old_suits.length() < 4)
                room->setPlayerMark(player, "&kanji_skip-Clear", 1);
        } else {
            if (data.value<PhaseChangeStruct>().to != Player::Discard) return false;
            if (player->getMark("&kanji_skip-Clear") <= 0) return false;
            if (player->isSkipped(Player::Discard)) return false;
            room->sendCompulsoryTriggerLog(player, this);
            player->skip(Player::Discard);
        }
        return false;
    }
};

TenyearGueCard::TenyearGueCard()
{
}

bool TenyearGueCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
        Card *c = Sanguosha->cloneCard(user_string.split("+").first());
		if (c) {
			c->setSkillName("tenyeargue");
			c->deleteLater();
			if (c->targetFixed())
				return c->isAvailable(Self);
		}
		return c && c->targetFilter(targets, to_select, Self);
    }

    Slash *slash = new Slash(Card::NoSuit, 0);
    slash->deleteLater();
    slash->setSkillName("tenyeargue");
    return slash && slash->targetFilter(targets, to_select, Self);
}

bool TenyearGueCard::targetsFeasible(const QList<const Player *> &targets, const Player *Self) const
{
    if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
        Card *c = Sanguosha->cloneCard(user_string.split("+").first());
		if (c) {
			c->setSkillName("tenyeargue");
			c->deleteLater();
		}
		return c && c->targetsFeasible(targets, Self);
    }

    Slash *slash = new Slash(Card::NoSuit, 0);
    slash->deleteLater();
    slash->setSkillName("tenyeargue");
    return slash && slash->targetsFeasible(targets, Self);
}

const Card *TenyearGueCard::validate(CardUseStruct &cardUse) const
{
    Room *room = cardUse.from->getRoom();
    if (room->hasCurrent())
        room->addPlayerMark(cardUse.from, "tenyeargue_used-Clear");

    if (cardUse.from->isKongcheng()) return NULL;

    QString str = user_string;
    if ((user_string.contains("Slash") || user_string.contains("slash"))
		&& Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
        QStringList slashs = Sanguosha->getSlashNames();
        if (slashs.isEmpty()) slashs << "slash";
        str = room->askForChoice(cardUse.from, "tenyeargue_slash", slashs.join("+"));
    }

    room->showAllCards(cardUse.from);
    int num = 0;
    foreach (const Card *c, cardUse.from->getHandcards()) {
        if (c->isKindOf("Slash") || c->isKindOf("Jink")) {
            num++;
            if (num > 1)
                return NULL;
        }
    }

    Card *c = Sanguosha->cloneCard(str);
    if (!c) return NULL;
    c->setSkillName("tenyeargue");
	c->deleteLater();
    if (cardUse.from->isLocked(c)) return NULL;
    return c;
}

const Card *TenyearGueCard::validateInResponse(ServerPlayer *user) const
{
    Room *room = user->getRoom();
    if (room->hasCurrent())
        room->addPlayerMark(user, "tenyeargue_used-Clear");

    if (user->isKongcheng()) return NULL;

    QString str = user_string;
    if (user_string.contains("Slash") || user_string.contains("slash")) {
        QStringList slashs = Sanguosha->getSlashNames();
        if (slashs.isEmpty()) slashs << "slash";
        str = room->askForChoice(user, "tenyeargue_slash", slashs.join("+"));
    } else if (user_string.contains("Jink") || user_string.contains("jink"))
        str = "jink";

    room->showAllCards(user);
    int num = 0;
    foreach (const Card *c, user->getHandcards()) {
        if (c->isKindOf("Slash") || c->isKindOf("Jink")) {
            num++;
            if (num > 1)
                return NULL;
        }
    }

    Card *c = Sanguosha->cloneCard(str);
    if (!c) return NULL;
    c->setSkillName("tenyeargue");
	c->deleteLater();

    if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE) {
        if (user->isCardLimited(c, Card::MethodResponse))
            return NULL;
    } else {
        if (user->isLocked(c))
            return NULL;
    }
    return c;
}

class TenyearGue : public ZeroCardViewAsSkill
{
public:
    TenyearGue() : ZeroCardViewAsSkill("tenyeargue")
    {
    }

    QDialog *getDialog() const
    {
        return GuhuoDialog::getInstance("tenyeargue", true, false);
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        foreach (const Player *p, player->getAliveSiblings()) {
            if (p->hasFlag("CurrentPlayer")) {
                return !player->isKongcheng() && Slash::IsAvailable(player)
				&& player->getMark("tenyeargue_used-Clear") <= 0;
            }
        }
        return false;
    }

    bool isEnabledAtResponse(const Player *player, const QString &pattern) const
    {
		foreach (const Player *p, player->getAliveSiblings()) {
            if (p->hasFlag("CurrentPlayer")) {
                return !player->isKongcheng() && player->getMark("tenyeargue_used-Clear") <= 0
				&& ((pattern.contains("Jink") || pattern.contains("jink")) || pattern.contains("Slash") || pattern.contains("slash"));
            }
        }
        return false;
    }

    const Card *viewAs() const
    {
        if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE
			||Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
            TenyearGueCard *c = new TenyearGueCard;
            c->setUserString(Sanguosha->currentRoomState()->getCurrentCardUsePattern());
            return c;
        }

        const Card *c = Self->tag.value("tenyeargue").value<const Card *>();
        if (c&&c->isAvailable(Self)) {
			TenyearGueCard *cc = new TenyearGueCard;
			cc->setUserString(c->objectName());
			return cc;
        }
        return NULL;
    }
};

class TenyearSigong : public TriggerSkill
{
public:
    TenyearSigong() : TriggerSkill("tenyearsigong")
    {
        events << EventPhaseChanging << DamageDone << CardEffected << ConfirmDamage;
        waked_skills = "#tenyearsigong";
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseChanging){
            if (player->isDead() || player->getMark("tenyearsigong_xiangying-Clear") <= 0) return false;
            if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;

            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (player->isDead()) return false;
                if (p->isDead() || !p->hasSkill(this) || p->getMark("tenyearsigongWuxiao_lun") > 0) continue;

                int x = 0;
                if (p->getHandcardNum() > 1) {
                    int num = p->getHandcardNum() - 1;
                    const Card *c = room->askForDiscard(p, objectName(), num, num, true, false,
                                QString("@tenyearsigong-discard:%1:%2").arg(player->objectName()).arg(num), ".", objectName());
                    if (!c) continue;
                    x = c->subcardsLength();
                } else {
                    if (!p->askForSkillInvoke(this, player)) continue;
                    p->drawCards(1 - p->getHandcardNum());
                    x = 1;
                }
                if (x == 0) continue;

                Slash *slash = new Slash(Card::NoSuit, 0);
                slash->setSkillName("_tenyearsigong");
                slash->deleteLater();
                room->setCardFlag(slash, "tenyearsigong_useFrom_" + p->objectName());
                room->setCardFlag(slash, "tenyearsigong_used_slash");
                if (x != 1)
                    room->setCardFlag(slash, "tenyearsigong_jinkNum_" + QString::number(x));
                if (p->canSlash(player, slash, false))
                    room->useCard(CardUseStruct(slash, p, player));
            }
        } else if (event == DamageDone){
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.card || !damage.card->isKindOf("Slash")) return false;
            if (damage.card->getSkillNames().contains(objectName()) || damage.card->hasFlag("tenyearsigong_used_slash")) {
                foreach (QString flag, damage.card->getFlags()) {
                    if (!flag.startsWith("tenyearsigong_useFrom_")) continue;
                    QStringList flags = flag.split("_");
                    if (flags.length() != 3) continue;
					ServerPlayer *from = room->findChild<ServerPlayer *>(flags.last());
					if (from && from->isAlive())
						room->setPlayerMark(from, "tenyearsigongWuxiao_lun", 1);
                    break;
                }
            }
        } else if (event == ConfirmDamage) {
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.card || !damage.card->isKindOf("Slash")) return false;
            if (damage.card->getSkillNames().contains(objectName()) || damage.card->hasFlag("tenyearsigong_used_slash")) {
                damage.damage++;
                data = QVariant::fromValue(damage);
            }
        } else if (event == CardEffected) {
            CardEffectStruct effect = data.value<CardEffectStruct>();
            if (!effect.card->isKindOf("Slash")) return false;
            foreach (QString flag, effect.card->getFlags()) {
                if (!flag.startsWith("tenyearsigong_jinkNum_")) continue;
                QStringList flags = flag.split("_");
                if (flags.length() != 3) continue;
				bool ok;
				int x = flags.last().toInt(&ok);
				if (ok) {
					effect.offset_num = x;
					data = QVariant::fromValue(effect);
				}
                break;
            }
        }
        return false;
    }
};

class TenyearSigongRecord : public TriggerSkill
{
public:
    TenyearSigongRecord() : TriggerSkill("#tenyearsigong")
    {
        events << PreCardUsed << PreCardResponded;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    int getPriority(TriggerEvent) const
    {
        return 5;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *, QVariant &data) const
    {
        ServerPlayer *current = room->getCurrent();
        if (!current) return false;

        ServerPlayer *who = NULL;
        const Card *c = NULL;

        if (event == CardUsed) {
            CardUseStruct use = data.value<CardUseStruct>();
            who = use.who;
            c = use.whocard;
        } else {
            CardResponseStruct res = data.value<CardResponseStruct>();
            if (res.m_isRetrial) return false;  //不加改判会崩，不知为啥
            who = res.m_who;
            c = res.m_toCard;
        }

        if (!who || !c || current != who || room->getCardUser(c) != who || c->isKindOf("SkillCard")) return false;
        room->setPlayerMark(who, "tenyearsigong_xiangying-Clear", 1);
        return false;
    }
};

class TenyearXuewei : public PhaseChangeSkill
{
public:
    TenyearXuewei() : PhaseChangeSkill("tenyearxuewei")
    {
        waked_skills = "#tenyearxuewei";
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Finish) return false;
        QList<ServerPlayer *> targets;
        int hp = player->getHp();
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->getHp() <= hp)
                targets << p;
        }
        if (targets.isEmpty()) return false;
        ServerPlayer *t = room->askForPlayerChosen(player, targets, objectName(), "@tenyearxuewei-invoke", true, true);
        if (!t) return false;
        player->peiyin(this);
        room->addPlayerMark(t, "&tenyearxuewei_buff+#" + player->objectName());
        return false;
    }

};

class TenyearXueweiEffect : public TriggerSkill
{
public:
    TenyearXueweiEffect() : TriggerSkill("#tenyearxuewei")
    {
        events << EventPhaseStart << DamageInflicted;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() != Player::RoundStart) return false;
            foreach (ServerPlayer *p, room->getAllPlayers())
                room->setPlayerMark(p, "&tenyearxuewei_buff+#" + player->objectName(), 0);
        } else {
            if (player->isDead()) return false;
            DamageStruct damage = data.value<DamageStruct>();
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (player->getMark("&tenyearxuewei_buff+#" + p->objectName()) <= 0) continue;
                room->sendCompulsoryTriggerLog(p, "tenyearxuewei", true, true);

                LogMessage log;
                log.from = player;
                log.type = damage.from ? "#ZhengxuPrevent" : "#ZhengxuPrevent2";
                log.arg = QString::number(damage.damage);
                if (damage.from)
                    log.to << damage.from;
                room->sendLog(log);

                room->loseHp(HpLostStruct(p, 1, "tenyearxuewei", p));

                QList<ServerPlayer *> targets;
                targets << player << p;
                room->sortByActionOrder(targets);
                room->drawCards(targets, 1, "tenyearxuewei");
                return true;
            }
        }
        return false;
    }
};

class TenyearYuguan : public TriggerSkill
{
public:
    TenyearYuguan() : TriggerSkill("tenyearyuguan")
    {
        events << EventPhaseChanging;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool isMostHpLostPlayer(ServerPlayer *player) const
    {
        Room *room = player->getRoom();
        int lost = player->getLostHp();
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->getLostHp() > lost)
                return false;
        }
        return true;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->isDead() || !p->hasSkill(this) || p->getLostHp() <= 0 || !isMostHpLostPlayer(p) || p->getMaxHp() <= 0) continue;
            if (!p->askForSkillInvoke(this)) continue;
            p->peiyin(this);
            room->loseMaxHp(p, 1, objectName());
            if (p->isDead()) continue;

            int lost = p->getLostHp();
            if (lost <= 0 || room->alivePlayerCount() < lost) continue;

            QList<ServerPlayer *> targets;
            if (room->alivePlayerCount() == lost)
                targets = room->getAllPlayers();
            else
                targets = room->askForPlayersChosen(p, room->getAllPlayers(), objectName(), -1, lost, "@tenyearyuguan-target:" + QString::number(lost));
            if (targets.isEmpty()) continue;

            foreach (ServerPlayer *t, targets)
                room->doAnimate(1, p->objectName(), t->objectName());
            foreach (ServerPlayer *t, targets)
                t->drawCards(t->getMaxHp() - t->getHandcardNum(), objectName());
        }
        return false;
    }
};

TenyearQuanjianCard::TenyearQuanjianCard()
{
    mute = true;
}

bool TenyearQuanjianCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    QString choice = Self->tag["tenyearquanjian"].toString();
    if (choice == "card")
        return targets.isEmpty() && to_select != Self;
    else {
        if (targets.isEmpty())
            return to_select != Self;
        else if (targets.length() == 1)
            return targets.first()->inMyAttackRange(to_select);
    }
    return false;
}

bool TenyearQuanjianCard::targetsFeasible(const QList<const Player *> &targets, const Player *Self) const
{
    QString choice = Self->tag["tenyearquanjian"].toString();
    if (choice == "card")
        return targets.length() == 1 && targets.first() != Self;
    else
        return targets.length() == 2;
    return false;
}

void TenyearQuanjianCard::onUse(Room *room, CardUseStruct &use) const
{
    QVariant data = QVariant::fromValue(use);
	room->setTag("TenyearQuanjianCard",data);
	SkillCard::onUse(room,use);
}

void TenyearQuanjianCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    QString choice = user_string;
    room->addPlayerMark(source, "tenyearquanjian_tiansuan_remove_" + choice + "-PlayClear");
    CardUseStruct use = room->getTag("TenyearQuanjianCard").value<CardUseStruct>();
    ServerPlayer *first = use.to.first();

    if (choice == "card") {
		source->peiyin("tenyearquanjian",2);
        int hand = first->getHandcardNum(), max = first->getMaxCards();
        if (hand > max) {
            if (room->askForDiscard(first, "tenyearquanjian", hand - max, hand - max, true, false, "@tenyearquanjian-discard:" + QString::number(hand - max)))
                room->addPlayerMark(first, "tenyearquanjianLimit-Clear");
            else
                room->addPlayerMark(first, "&tenyearquanjian_debuff-Clear");
        } else {
            max = qMin(max, 5);
            if (hand < max) {
                if (first->askForSkillInvoke("tenyearquanjian", "draw:" + QString::number(max - hand), false)) {
                    first->drawCards(max - hand, "tenyearquanjian");
                    room->addPlayerMark(first, "tenyearquanjianLimit-Clear");
                } else
                    room->addPlayerMark(first, "&tenyearquanjian_debuff-Clear");
            } else {
                if (first->askForSkillInvoke("tenyearquanjian", "limit", false))
                    room->addPlayerMark(first, "tenyearquanjianLimit-Clear");
                else
                    room->addPlayerMark(first, "&tenyearquanjian_debuff-Clear");
            }
        }
    } else if (choice == "damage") {
        ServerPlayer *last = use.to.last();
		source->peiyin("tenyearquanjian",1);
        if (first->askForSkillInvoke("tenyearquanjian", "dodamage:" + last->objectName(), false))
            room->damage(DamageStruct("tenyearquanjian", first, last));
        else
            room->addPlayerMark(first, "&tenyearquanjian_debuff-Clear");
    }
}

class TenyearQuanjianVS : public ZeroCardViewAsSkill
{
public:
    TenyearQuanjianVS() : ZeroCardViewAsSkill("tenyearquanjian")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getMark("tenyearquanjian_tiansuan_remove_damage-PlayClear") <= 0
			|| player->getMark("tenyearquanjian_tiansuan_remove_card-PlayClear") <= 0;
    }

    const Card *viewAs() const
    {
        QString choice = Self->tag["tenyearquanjian"].toString();
        TenyearQuanjianCard *c = new TenyearQuanjianCard;
        c->setUserString(choice);
        return c;
    }
};

class TenyearQuanjian : public TriggerSkill
{
public:
    TenyearQuanjian() : TriggerSkill("tenyearquanjian")
    {
        events << DamageInflicted;
        view_as_skill = new TenyearQuanjianVS;
        waked_skills = "#tenyearquanjian-limit";
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive() && target->getMark("&tenyearquanjian_debuff-Clear") > 0;
    }

    QDialog *getDialog() const
    {
        return TiansuanDialog::getInstance("tenyearquanjian", "damage,card");
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        int mark = player->getMark("&tenyearquanjian_debuff-Clear");
        room->setPlayerMark(player, "&tenyearquanjian_debuff-Clear", 0);

        LogMessage log;
        log.type = "#YHHankaiDamaged";
        log.from = player;
        log.arg = objectName();
        log.arg2 = QString::number(damage.damage);
        log.arg3 = QString::number(damage.damage += mark);
        room->sendLog(log);

        data = QVariant::fromValue(damage);
        return false;
    }
};

class TenyearQuanjianLimit : public CardLimitSkill
{
public:
    TenyearQuanjianLimit() : CardLimitSkill("#tenyearquanjian-limit")
    {
    }

    QString limitList(const Player *) const
    {
        return "use";
    }

    QString limitPattern(const Player *target) const
    {
        if (target->getMark("tenyearquanjianLimit-Clear") > 0)
            return ".|.|.|hand";
		return "";
    }
};

class TenyearTujue : public TriggerSkill
{
public:
    TenyearTujue() : TriggerSkill("tenyeartujue")
    {
        events << Dying;
        frequency = Limited;
        limit_mark = "@tenyeartujueMark";
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DyingStruct dying = data.value<DyingStruct>();
        if (dying.who != player || player->isNude()) return false;
        if (player->getMark("@tenyeartujueMark") <= 0) return false;

        ServerPlayer *t = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@tenyeartujue-give", true, true);
        if (!t) return false;

        player->peiyin(this);
        room->removePlayerMark(player, "@tenyeartujueMark");
        room->doSuperLightbox(player, "tenyeartujue");

        QList<int> give = player->handCards() + player->getEquipsId();
        room->giveCard(player, t, give, objectName());

        room->recover(player, RecoverStruct(player, NULL, qMin(give.length(), player->getMaxHp()) - player->getHp(), "tenyeartujue"));
        player->drawCards(give.length(), objectName());
        return false;
    }
};

class Zhubi : public TriggerSkill
{
public:
    Zhubi() : TriggerSkill("zhubi")
    {
        events << CardsMoveOneTime;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (move.to_place != Player::DiscardPile) return false;
        if ((move.reason.m_reason & CardMoveReason::S_MASK_BASIC_REASON) == CardMoveReason::S_REASON_DISCARD) {
            foreach (int id, move.card_ids) {
                if (Sanguosha->getCard(id)->getSuit() == Card::Diamond) {
                    if (!player->askForSkillInvoke(this)) return false;
                    player->peiyin(this);

                    int ex = -1;
                    QList<int> ids;
                    foreach (int id, room->getDrawPile()) {
                        if (Sanguosha->getCard(id)->isKindOf("ExNihilo"))
                            ids << id;
                    }
                    if (!ids.isEmpty())
                        ex = ids.at(qrand() % ids.length());

                    if (ex > 0) {
                        int n = 1;
                        foreach (int id, room->getDrawPile()) {
                            if (id == ex) break;
                            n++;
                        }
                        QList<int> ncards, exs;
                        if (n > 1)
                            ncards = room->getNCards(n - 1, false);
                        exs = room->getNCards(1, false);
                        if (!ncards.isEmpty())
                            room->returnToTopDrawPile(ncards);
                        room->returnToTopDrawPile(exs);

                        LogMessage log;
                        log.type = "$YinshicaiPut";
                        log.from = player;
                        log.card_str = QString::number(ex);
                        room->sendLog(log);
                        return false;
                    }

                    ids.clear();
                    foreach (int id, room->getDiscardPile()) {
                        if (Sanguosha->getCard(id)->isKindOf("ExNihilo"))
                            ids << id;
                    }
                    if (!ids.isEmpty())
                        ex = ids.at(qrand() % ids.length());
                    else {
                        LogMessage log;
                        log.type = "#ZhubiNoExNihilo";
                        log.arg = "ex_nihilo";
                        room->sendLog(log);
                        return false;
                    }

                    if (ex > 0) {
                        LogMessage log;
                        log.type = "$YinshicaiPut";
                        log.from = player;
                        log.card_str = QString::number(ex);
                        room->sendLog(log);

                        CardMoveReason reason(CardMoveReason::S_REASON_PUT, player->objectName(), objectName(), "");
                        room->moveCardTo(Sanguosha->getCard(ex), NULL, Player::DrawPile, reason, true);
                    }
                    return false;
                }
            }
        }
        return false;
    }
};

class Liuzhuan : public ProhibitSkill
{
public:
    Liuzhuan() : ProhibitSkill("liuzhuan")
    {
    }

    bool isProhibited(const Player *from, const Player *to, const Card *card, const QList<const Player *> &) const
    {
		if (from!=to&&!card->isKindOf("SkillCard")&&from->hasFlag("CurrentPlayer")&&to->hasSkill(this)){
			QList<int> subcards;
			if (card->isVirtualCard()) subcards = card->getSubcards();
			else subcards << card->getEffectiveId();
			foreach (int id, subcards) {
				if (from->getMark(QString::number(id)+"liuzhuan-Clear")>0)
					return true;
			}
		}
        return false;
    }
};

class Liuzhuanbf : public TriggerSkill
{
public:
    Liuzhuanbf() : TriggerSkill("#liuzhuan")
    {
        events << CardsMoveOneTime;
    }
    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
		CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();

		if (!room->getTag("FirstRound").toBool()&&move.to_place==Player::PlaceHand&&move.to!=player
			&&move.to->hasFlag("CurrentPlayer")&&move.to->getPhase()!=Player::Draw) {
			foreach (int id, move.card_ids) {
				room->setCardTip(id, "liuzhuan-Clear");
				room->addPlayerMark((ServerPlayer *)move.to, QString::number(id)+"liuzhuan-Clear");
			}
		}
		if(move.to_place == Player::DiscardPile && move.from != player){
			DummyCard *dummy = new DummyCard();
			dummy->deleteLater();
			ServerPlayer *cp = room->getCurrent();
			foreach (int id, move.card_ids){
				if (cp->getMark(QString::number(id)+"liuzhuan-Clear")>0 && room->getCardPlace(id) == Player::DiscardPile){
					dummy->addSubcard(id);
					room->setPlayerMark(cp, QString::number(id)+"liuzhuan-Clear",0);
				}
			}
			if (dummy->subcardsLength()<1||cp==player||!player->hasSkill("liuzhuan")) return false;
			room->sendCompulsoryTriggerLog(player, "liuzhuan");
			room->obtainCard(player, dummy);
		}
        return false;
    }
};

class TenyearDeshao : public TriggerSkill
{
public:
    TenyearDeshao() : TriggerSkill("tenyeardeshao")
    {
        events << TargetConfirmed;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!room->hasCurrent()) return false;
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card || use.card->isKindOf("SkillCard") || !use.card->isBlack() || !use.to.contains(player)) return false;
        if (!use.from || use.from == player) return false;
        if (player->getMark("tenyeardeshao_used-Clear") >= 2 || !player->askForSkillInvoke(this, use.from)) return false;
        room->addPlayerMark(player, "tenyeardeshao_used-Clear");
        player->peiyin(this);
        player->drawCards(1, objectName());
        if (player->isAlive() && use.from->isAlive() && player->canDiscard(use.from, "he") && use.from->getHandcardNum() >= player->getHandcardNum()) {
            int id = room->askForCardChosen(player, use.from, "he", objectName(), false, Card::MethodDiscard);
            room->throwCard(id, objectName(), use.from, player);
        }
        return false;
    }
};

class TenyearMingfa : public TriggerSkill
{
public:
    TenyearMingfa() : TriggerSkill("tenyearmingfa")
    {
        events << CardFinished;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->getPhase() != Player::Play || player->getMark("tenyearmingfa_used-PlayClear") > 0) return false;
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.card->isVirtualCard(true)) return false;
        if (!use.card->isKindOf("Slash") && !use.card->isNDTrick()) return false;
        if (!room->CardInPlace(use.card, Player::DiscardPile)) return false;
        if (!player->getPile("tenyearmingfa").isEmpty()) return false;
        if (!player->askForSkillInvoke(this, "tenyearmingfa:" + use.card->objectName())) return false;
        player->peiyin(this);

        room->addPlayerMark(player, "tenyearmingfa_used-PlayClear");
        player->addToPile(objectName(), use.card);

        ServerPlayer *t = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@tenyearmingfa-target");
        room->addPlayerMark(player, "tenyearmingfa_used-PlayClear");
        room->doAnimate(1, player->objectName(), t->objectName());

        foreach (ServerPlayer *p, room->getOtherPlayers(player))
            room->setPlayerMark(p, "&tenyearmingfa+#" + player->objectName(), 0);
        room->setPlayerMark(t, "&tenyearmingfa+#" + player->objectName(), 1);

        player->tag["TenyearMingfaTarget"] = t->objectName();
        return false;
    }
};

class TenyearMingfaEffect : public TriggerSkill
{
public:
    TenyearMingfaEffect() : TriggerSkill("#tenyearmingfa")
    {
        events << EventPhaseChanging << Death;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if(event==Death){
			DeathStruct death = data.value<DeathStruct>();
			if (death.who != player) return false;
			foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
				if (p->tag["TenyearMingfaTarget"].toString() != player->objectName()) continue;
				p->tag.remove("TenyearMingfaTarget");
				QList<int> mingfa = p->getPile("tenyearmingfa");
				if (mingfa.isEmpty()) continue;
				room->sendCompulsoryTriggerLog(p, "tenyearmingfa", true, true);
				DummyCard *dummy = new DummyCard(mingfa);
				CardMoveReason reason(CardMoveReason::S_REASON_NATURAL_ENTER, p->objectName(), "tenyearmingfa", "");
				room->throwCard(dummy, reason, NULL);
				delete dummy;
			}
			return false;
		}
		if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            room->setPlayerMark(player, "&tenyearmingfa+#" + p->objectName(), 0);
            if (p->tag["TenyearMingfaTarget"].toString() != player->objectName()) continue;
            p->tag.remove("TenyearMingfaTarget");
            QList<int> mingfa = p->getPile("tenyearmingfa");
            if (mingfa.isEmpty()) continue;
            room->sendCompulsoryTriggerLog(p, "tenyearmingfa", true, true);

            const Card *card = Sanguosha->getCard(mingfa.first());
            Card *c = Sanguosha->cloneCard(card->objectName());
            c->setSkillName("_tenyearmingfa");
            c->deleteLater();
            int hand = player->getHandcardNum();
            hand = qMin(hand, 5);
            hand = qMax(hand, 1);
            for (int i = 0; i < hand; i++) {
                if (p->isDead() || player->isDead() || !p->canUse(c, player, true)) break;
                room->useCard(CardUseStruct(c, p, player));
            }
            mingfa = p->getPile("tenyearmingfa");
            if (mingfa.isEmpty()) continue;
            DummyCard *dummy = new DummyCard(mingfa);
            CardMoveReason reason(CardMoveReason::S_REASON_NATURAL_ENTER, p->objectName(), "tenyearmingfa", "");
            room->throwCard(dummy, reason, NULL);
            delete dummy;
        }
        return false;
    }
};

class Kuangcai : public PhaseChangeSkill
{
public:
    Kuangcai() : PhaseChangeSkill("kuangcai")
    {
        frequency = Compulsory;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        int damage = player->getMark("damage_point_round"), used = player->getMark("tenyearjingce-Clear");
        if (player->getPhase() == Player::Discard) {
            LogMessage log;
            log.type = "#KuangcaiMaxCards";
            log.from = player;
            log.arg = objectName();
            if (used <= 0) {
                log.arg2 = "kuangcaiadd";
                room->sendLog(log);
                room->notifySkillInvoked(player, objectName());
                player->peiyin(this);
                room->addMaxCards(player, 1, false);
            } else {
                if (damage <= 0) {
                    log.arg2 = "kuangcaireduce";
                    room->sendLog(log);
                    room->notifySkillInvoked(player, objectName());
                    player->peiyin(this);
                    room->addMaxCards(player, -1, false);
                }
            }
        } else if (player->getPhase() == Player::Finish) {
            if (damage > 0) {
                room->sendCompulsoryTriggerLog(player, this);
                damage = qMin(5, damage);
                player->drawCards(damage, objectName());
            }
        }
        return false;
    }
};

class KuangcaiTarget : public TargetModSkill
{
public:
    KuangcaiTarget() : TargetModSkill("#kuangcai")
    {
        pattern = "^SkillCard";
    }

    int getDistanceLimit(const Player *from, const Card *, const Player *) const
    {
        if (from->hasFlag("CurrentPlayer")&&from->hasSkill("kuangcai"))
            return 1000;
        return 0;
    }

    int getResidueNum(const Player *from, const Card *, const Player *) const
    {
        if (from->hasFlag("CurrentPlayer")&&from->hasSkill("kuangcai"))
            return 1000;
        return 0;
    }
};

class Shejian : public TriggerSkill
{
public:
    Shejian() : TriggerSkill("shejian")
    {
        events  << TargetConfirmed;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.card->isKindOf("SkillCard") || !use.from || use.from == player || player->getMark("shejian-Clear") > 2 || !use.to.contains(player)
		|| player->hasFlag("Global_Dying") || !player->canDiscard(player, "h") || player->getHandcardNum() < 2) return false;
        const Card *card = room->askForDiscard(player, objectName(), 99999, 2, true, false, "@shejian:" + use.from->objectName(), ".", objectName());
        if (!card) return false;
        player->peiyin(this);
        room->addPlayerMark(player, "shejian-Clear");
        int num = card->subcardsLength();
        QStringList choices;
        if (player->canDiscard(use.from, "he"))
            choices << "discard=" + use.from->objectName() + "=" + QString::number(num);
        choices << "damage=" + use.from->objectName();
        QString choice = room->askForChoice(player, objectName(), choices.join("+"), data);
        if (choice.startsWith("damage"))
            room->damage(DamageStruct(objectName(), player, use.from));
        else {
            QList<int> cards;
            for (int i = 0; i < num; ++i) {
                if (use.from->getCardCount()<=i) break;
                int id = room->askForCardChosen(player, use.from, "he", objectName(), false, Card::MethodDiscard, cards);
				if(id<0) break;
                cards << id;
            }
            if (!cards.isEmpty()) {
                DummyCard dummy(cards);
                room->throwCard(&dummy, objectName(), use.from, player);
            }
        }
        return false;
    }
};

class Yusui : public TriggerSkill
{
public:
    Yusui() : TriggerSkill("yusui")
    {
        events << TargetConfirmed;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.from || use.from == player || !use.to.contains(player) || !use.card->isBlack() || player->getMark("yusui-Clear") > 0) return false;

        if (!player->askForSkillInvoke(this, use.from)) return false;
        player->peiyin(this);
        room->loseHp(HpLostStruct(player, 1, objectName(), player));

        if (player->isDead()) return false;

        int handf = use.from->getHandcardNum(), hand = player->getHandcardNum();
        int hpf = use.from->getHp(), hp = player->getHp();
        QStringList choices;
        if (handf > hand)
            choices << "discard=" + use.from->objectName() + "=" + QString::number(hand);
        if (hpf > hp)
            choices << "hp=" + use.from->objectName() + "=" + QString::number(hp);
        if (choices.isEmpty()) return false;

        QString choice = room->askForChoice(player, objectName(), choices.join("+"), QVariant::fromValue(use.from));
        room->addPlayerMark(player, "yusui-Clear");

        if (choice.startsWith("discard")) {
            int dis = use.from->getHandcardNum() - player->getHandcardNum();
            if (dis > 0) room->askForDiscard(use.from, objectName(), dis, dis);
        } else if (choice.startsWith("hp")) {
            int lose = use.from->getHp() - player->getHp();
            if (lose > 0) room->loseHp(HpLostStruct(use.from, lose, objectName(), player));
        }
        return false;
    }
};

BoyanCard::BoyanCard()
{
}

void BoyanCard::onEffect(CardEffectStruct &effect) const
{
    ServerPlayer *from = effect.from, *to = effect.to;
    Room *room = from->getRoom();

    int draw = qMin(5, to->getMaxHp()) - to->getHandcardNum();
    if (draw > 0) to->drawCards(draw, "boyan");
    room->addPlayerMark(to, "boyan-Clear");
}

class Boyan : public ZeroCardViewAsSkill
{
public:
    Boyan() :ZeroCardViewAsSkill("boyan")
    {
    }

    const Card *viewAs() const
    {
        return new BoyanCard;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("BoyanCard");
    }
};

class BoyanLimit : public CardLimitSkill
{
public:
    BoyanLimit() : CardLimitSkill("#boyan-limit")
    {
        frequency = NotFrequent;
    }

    QString limitList(const Player *) const
    {
        return "use,response";
    }

    QString limitPattern(const Player *target) const
    {
        if (target->getMark("boyan-Clear") > 0)
            return ".|.|.|hand";
        return "";
    }
};

JianliangCard::JianliangCard()
{
}

bool JianliangCard::targetFilter(const QList<const Player *> &targets, const Player *, const Player *) const
{
    return targets.length() < 2;
}

void JianliangCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const
{
    foreach (ServerPlayer *p, targets) {
        if (p->isAlive()) {
            room->cardEffect(this, source, p);
        }
    }
}

void JianliangCard::onEffect(CardEffectStruct &effect) const
{
    effect.to->drawCards(1, "jianliang");
}

class JianliangVS : public ZeroCardViewAsSkill
{
public:
    JianliangVS() :ZeroCardViewAsSkill("jianliang")
    {
        response_pattern = "@@jianliang";
    }

    const Card *viewAs() const
    {
        return new JianliangCard;
    }
};

class Jianliang : public PhaseChangeSkill
{
public:
    Jianliang() : PhaseChangeSkill("jianliang")
    {
        view_as_skill = new JianliangVS;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
       if (player->getPhase() != Player::Draw) return false;
       int hand = player->getHandcardNum();
       foreach (ServerPlayer *p, room->getAlivePlayers()) {
           if (p->getHandcardNum() > hand) {
               room->askForUseCard(player, "@@jianliang", "@jianliang", -1, Card::MethodNone);
               break;
           }
       }
       return false;
    }
};

WeimengCard::WeimengCard()
{
}

bool WeimengCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && to_select != Self && !to_select->isKongcheng();
}

void WeimengCard::onEffect(CardEffectStruct &effect) const
{
    ServerPlayer *from = effect.from, *to = effect.to;
    if (to->isKongcheng() || from->getHp() <= 0) return;

    Room *room = from->getRoom();
    QList<int> gets;

    for (int i = 0; i < from->getHp(); i++) {
        if (to->getHandcardNum()<=i) break;
        int id = room->askForCardChosen(from, to, "h", "weimeng", false, Card::MethodNone, gets, i > 0);
        if (id < 0) break;
        gets << id;
    }

    DummyCard dummy(gets);
    CardMoveReason reason(CardMoveReason::S_REASON_EXTRACTION, from->objectName());
    room->obtainCard(from, &dummy, reason, false);

    if (from->isNude() || from->isDead() || to->isDead()) return;

    int all_get = 0, get = gets.length(), all_give = 0;
    foreach (int id, gets)
        all_get += Sanguosha->getCard(id)->getNumber();

    QString prompt = "@weimeng:" + to->objectName() + ":" + QString::number(get) + ":" + QString::number(all_get);
    const Card *ex = room->askForExchange(from, "weimeng", get, get, true, prompt);
    room->giveCard(from, to, ex, "weimeng");
    foreach (int id, ex->getSubcards())
        all_give += Sanguosha->getCard(id)->getNumber();

    if (all_give > all_get)
        from->drawCards(1, "weimeng");
    else if (all_give < all_get) {
        if (from->isDead() || to->isDead() || !from->canDiscard(to, "hej")) return;
        int id = room->askForCardChosen(from, to, "hej", "weimeng", false, Card::MethodDiscard);
        room->throwCard(id, "weimeng", to, from);
    }
}

class Weimeng : public ZeroCardViewAsSkill
{
public:
    Weimeng() :ZeroCardViewAsSkill("weimeng")
    {
    }

    const Card *viewAs() const
    {
        return new WeimengCard;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getHp() > 0 && !player->hasUsed("WeimengCard");
    }
};

TenyearFenglveCard::TenyearFenglveCard()
{
}

bool TenyearFenglveCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && Self->canPindian(to_select);
}

void TenyearFenglveCard::onEffect(CardEffectStruct &effect) const
{
    ServerPlayer *source = effect.from, *target = effect.to;
    if (!source->canPindian(target, false)) return;

    PindianStruct *pindian = source->PinDian(target, "fenglve");
    if (!pindian) return;

    Room *room = source->getRoom();
    if (pindian->success) {
        if (target->isDead() || target->isAllNude()) return;
        if (target->getCardCount(true, true) <= 2) {
            DummyCard *dummy = new DummyCard(target->getJudgingAreaID() + target->handCards() + target->getEquipsId());
            dummy->deleteLater();
            room->giveCard(target, source, dummy, "tenyearfenglve");
        } else {
            QList<int> judge_ids = target->getJudgingAreaID();

            if (!judge_ids.isEmpty())
                room->notifyMoveToPile(target, judge_ids, "tenyearfenglve", Player::PlaceDelayedTrick, true);

            const Card *c = room->askForUseCard(target, "@@tenyearfenglve!", "@tenyearfenglve:" + source->objectName());

            if (!judge_ids.isEmpty())
                room->notifyMoveToPile(target, judge_ids, "tenyearfenglve", Player::PlaceDelayedTrick, false);

            DummyCard *dummy = new DummyCard;
            dummy->deleteLater();

            if (!c) {
                QList<int> ids = target->getJudgingAreaID() + target->handCards() + target->getEquipsId();
                for (int i = 0; i < 2; i++) {
                    int id = ids.at(qrand() % ids.length());
                    ids.removeOne(id);
                    dummy->addSubcard(id);
                }
            } else
                dummy->addSubcards(c->getSubcards());

            if (dummy->subcardsLength() > 0)
               room->giveCard(target, source, dummy, "tenyearfenglve");
        }
    } else if (pindian->from_number == pindian->to_number) {
        LogMessage log;
        log.type = "#TenyearFenglvePingju";
        log.from = source;
        log.to << target;
        log.arg = "tenyearfenglve";
        room->sendLog(log);
        int used = source->usedTimes("TenyearFenglveCard");
        if (used == 0) return;
        room->addPlayerHistory(source, "TenyearFenglveCard", -used);
    } else {
        if (target->isAlive() && room->CardInPlace(pindian->from_card, Player::DiscardPile))
            room->obtainCard(target, pindian->from_card);
    }
}

TenyearFenglveGiveCard::TenyearFenglveGiveCard()
{
    handling_method = Card::MethodNone;
    mute = true;
    will_throw = false;
    target_fixed = true;
}

void TenyearFenglveGiveCard::onUse(Room *, CardUseStruct &) const
{
}

class TenyearFenglve : public ViewAsSkill
{
public:
    TenyearFenglve() : ViewAsSkill("tenyearfenglve")
    {
        expand_pile = "#tenyearfenglve";
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *) const
    {
        if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_PLAY) {
            return false;
        } else {
            QString pattern = Sanguosha->currentRoomState()->getCurrentCardUsePattern();
            if (pattern == "@@tenyearfenglve!")
                return selected.length() < 2;
        }
        return false;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("TenyearFenglveCard") && player->canPindian();
    }

    bool isEnabledAtResponse(const Player *, const QString &pattern) const
    {
        return pattern == "@@tenyearfenglve!";
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_PLAY) {
            if (!cards.isEmpty()) return NULL;
            return new TenyearFenglveCard;
        } else {
            if (cards.length() != 2) return NULL;
            QString pattern = Sanguosha->currentRoomState()->getCurrentCardUsePattern();
            if (pattern == "@@tenyearfenglve!") {
                TenyearFenglveGiveCard *c = new TenyearFenglveGiveCard;
                c->addSubcards(cards);
                return c;
            }
        }
        return NULL;
    }
};

class Anyong : public TriggerSkill
{
public:
    Anyong() :TriggerSkill("anyong")
    {
        events << Damage << EventPhaseChanging;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    int getPriority(TriggerEvent triggerEvent) const
    {
        if (triggerEvent == EventPhaseChanging)
            return 0;
        return TriggerSkill::getPriority(triggerEvent);
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *, QVariant &data) const
    {
        if (event == Damage) {
            DamageStruct damage = data.value<DamageStruct>();
            if (damage.from->getMark("anyong_damage-Keep") != 1 || !damage.from->hasFlag("CurrentPlayer")) return false;
            if (damage.damage != 1) return false;
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (damage.to->isDead()) return false;
                if (p->isDead() || !p->hasSkill(this) || !p->canDiscard(p, "he")) continue;
                if (!room->askForCard(p, "..", "@anyong-discard:" + damage.to->objectName(), data, objectName())) continue;
                room->broadcastSkillInvoke(this);
                room->damage(DamageStruct(objectName(), p, damage.to));
            }
        } else {
            if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
            foreach (ServerPlayer *p, room->getAllPlayers(true))
                room->setPlayerMark(p, "anyong_damage-Keep", 0);
        }
        return false;
    }
};

class AnyongRecord : public TriggerSkill
{
public:
    AnyongRecord() :TriggerSkill("#anyong")
    {
        events << Damage;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    int getPriority(TriggerEvent) const
    {
        return 5;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (!damage.from || damage.from->getPhase() == Player::NotActive) return false;
        room->addPlayerMark(damage.from, "anyong_damage-Keep");
        return false;
    }
};

class Wanggui : public TriggerSkill
{
public:
    Wanggui() : TriggerSkill("wanggui")
    {
        events << Damage << Damaged;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (event == Damage) {
            if (!room->hasCurrent() || player->getMark("wanggui-Clear") > 0) return false;
            QList<ServerPlayer *> targets;
            QString kingdom = player->getKingdom();
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (p->getKingdom() != kingdom)
                    targets << p;
            }
            if (targets.isEmpty()) return false;
            ServerPlayer *target = room->askForPlayerChosen(player, targets, objectName(), "@wanggui-damage", true, true);
            if (!target) return false;
            room->broadcastSkillInvoke(this, 1);
            room->addPlayerMark(player, "wanggui-Clear");
            room->damage(DamageStruct("wanggui", player, target));
        } else {
            QList<ServerPlayer *> targets;
            QString kingdom = player->getKingdom();
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (p->getKingdom() == kingdom)
                    targets << p;
            }
            if (targets.isEmpty()) return false;
            ServerPlayer *target = room->askForPlayerChosen(player, targets, objectName(), "@wanggui-draw", true, true);
            if (!target) return false;
            room->broadcastSkillInvoke(this, 2);
            target->drawCards(1, objectName());
            if (target != player)
                player->drawCards(1, objectName());
        }
        return false;
    }
};

class Xibing : public TriggerSkill
{
public:
    Xibing() : TriggerSkill("xibing")
    {
        events << TargetSpecified;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive() && target->getPhase() == Player::Play && target->getRoom()->hasCurrent();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isBlack() || use.to.length() != 1) return false;
        if (use.card->isKindOf("Slash") || use.card->isNDTrick()) {
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (player->isDead()) break;
                if (p->isDead() || !p->hasSkill(this) || p->getMark("xibing-Clear") > 0 || !p->askForSkillInvoke(this, player)) continue;
                room->broadcastSkillInvoke(this);
                room->addPlayerMark(p, "xibing-Clear");
                int draw_num = player->getHp() - player->getHandcardNum();
                if (draw_num <= 0) continue;
                player->drawCards(draw_num, objectName());
                room->setPlayerCardLimitation(player, "use", ".", true);
            }
        }
        return false;
    }
};

class Zhente : public TriggerSkill
{
public:
    Zhente() : TriggerSkill("zhente")
    {
        events << TargetConfirmed;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!room->hasCurrent() || player->getMark("zhente-Clear") > 0) return false;
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("BasicCard") && !use.card->isNDTrick()) return false;
        if (!use.to.contains(player) || (!use.card->isRed() && !use.card->isBlack()) || !use.from || use.from->isDead() || use.from == player) return false;

        player->tag["zhente_data"] = data;
        bool invoke = player->askForSkillInvoke(this, use.from);

        if (!invoke) return false;
        room->addPlayerMark(player, "zhente-Clear");
        room->broadcastSkillInvoke(objectName());

        QStringList choices;
        if (use.card->isRed()) choices << "color=red";
        else choices << "color=black";
        choices << "wuxiao=" + player->objectName();
        use.from->tag["zhente_usefrom_data"] = data;
        QString choice = room->askForChoice(use.from, objectName(), choices.join("+"), QVariant::fromValue(player));

        if (choice.startsWith("color")) {
            QString pattern = use.card->isRed() ? ".|red|.|." : ".|black|.|.";
            room->setPlayerCardLimitation(use.from, "use", pattern, true);
        } else {
            use.nullified_list << player->objectName();
            data = QVariant::fromValue(use);
        }
        return false;
    }
};

class Zhiwei : public TriggerSkill
{
public:
    Zhiwei() : TriggerSkill("zhiwei")
    {
        events << GameStart << EventPhaseEnd << EventPhaseStart << CardsMoveOneTime;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == GameStart) {
            ServerPlayer *target = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@zhiwei-invoke", false, true);
            room->broadcastSkillInvoke(objectName());
            room->setPlayerMark(target, "&zhiwei+#" + player->objectName(), 1);
        } else if (event == EventPhaseStart) {
            if (player->getPhase() != Player::RoundStart) return false;
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (p->getMark("&zhiwei+#" + player->objectName()) > 0)
                    return false;
            }
            ServerPlayer *target = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@zhiwei-invoke2", true, true);
            if (!target) return false;
            room->broadcastSkillInvoke(objectName());
            room->setPlayerMark(target, "&zhiwei+#" + player->objectName(), 1);
        } else if (event == CardsMoveOneTime) {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.from != player || player->getPhase() != Player::Discard) return false;
            if ((move.reason.m_reason & CardMoveReason::S_MASK_BASIC_REASON) == CardMoveReason::S_REASON_DISCARD) {
                QVariantList discard = player->tag["ZhiweiDiscard"].toList();
                foreach (int id, move.card_ids) {
                    if (discard.contains(QVariant(id))) continue;
                    discard << id;
                }
                player->tag["ZhiweiDiscard"] = discard;
            }
        } else {
            if (player->getPhase() != Player::Discard) return false;
            QList<int> list;
            foreach (QVariant id, player->tag["ZhiweiDiscard"].toList()) {
                int _id = id.toInt();
                if (!list.contains(_id) && room->getCardPlace(_id) == Player::DiscardPile)
                    list << _id;
            }
            player->tag.remove("ZhiweiDiscard");
            if (list.isEmpty()) return false;
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (p->getMark("&zhiwei+#" + player->objectName()) <= 0) continue;
                room->sendCompulsoryTriggerLog(player, objectName(), true, true);
                DummyCard get(list);
                room->obtainCard(p, &get, true);
                break;
            }
        }
        return false;
    }
};

class ZhiweiEffect : public TriggerSkill
{
public:
    ZhiweiEffect() : TriggerSkill("#zhiwei")
    {
        events << Damage << Damaged;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (event == Damage) {
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (player->getMark("&zhiwei+#" + p->objectName()) <= 0 || p->isDead() || !p->hasSkill("zhiwei")) continue;
                room->sendCompulsoryTriggerLog(p, "zhiwei", true, true);
                p->drawCards(1, "zhiwei");
            }
        } else {
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (player->getMark("&zhiwei+#" + p->objectName()) <= 0 || p->isDead() || !p->hasSkill("zhiwei")) continue;

                QList<int> can_discard;
                foreach (int id, p->handCards()) {
                    if (!p->canDiscard(p, id)) continue;
                    can_discard << id;
                }
                if (can_discard.isEmpty()) continue;

                room->sendCompulsoryTriggerLog(p, "zhiwei", true, true);
                int id = can_discard.at(qrand() % can_discard.length());
                room->throwCard(id, "zhiwei", p);
            }
        }
        return false;
    }
};

QiangzhiZHCard::QiangzhiZHCard()
{
}

bool QiangzhiZHCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    if (!targets.isEmpty() || to_select == Self) return false;
    if (3 - subcardsLength() <= 0) return true;
    int can_dis = 0;
    foreach (int id, to_select->getEquipsId()) {
        if (Self->canDiscard(to_select, id))
            can_dis++;
    }
    can_dis += to_select->getHandcardNum();
    return can_dis >= 3 - subcardsLength() && Self->canDiscard(to_select, "he");
}

void QiangzhiZHCard::onEffect(CardEffectStruct &effect) const
{
    ServerPlayer *from = effect.from, *to = effect.to;
    Room *room = from->getRoom();

    int dis_num = 3 - subcardsLength();
    if (dis_num <= 0) {
        room->damage(DamageStruct("qiangzhizh", from, to));
        return;
    }

    QList<int> cards;
    for (int i = 0; i < dis_num; ++i) {
        if (from->getCardCount()<=i) break;
        int id = room->askForCardChosen(from, to, "he", "qiangzhizh", false, Card::MethodDiscard, cards);
		if(id<0) break;
        cards << id;
    }
    room->throwCard(cards, "qiangzhizh", to, from);

    if (cards.length() >= 3)
        room->damage(DamageStruct("qiangzhizh", to, from));
}

class QiangzhiZH : public ViewAsSkill
{
public:
    QiangzhiZH() : ViewAsSkill("qiangzhizh")
    {
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        return selected.length() < 3 && !Self->isJilei(to_select);
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        QiangzhiZHCard *c = new QiangzhiZHCard;
        c->addSubcards(cards);
        return c;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("QiangzhiZHCard");
    }
};

class Pitian : public TriggerSkill
{
public:
    Pitian() : TriggerSkill("pitian")
    {
        events << CardsMoveOneTime << Damaged << EventPhaseStart;
        waked_skills = "#pitian";
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() != Player::Finish) return false;
            if (player->getHandcardNum() >= player->getMaxCards()) return false;
            if (!player->askForSkillInvoke(this)) return false;
            player->peiyin(this);
            player->drawCards(qMin(5, player->getMaxCards() - player->getHandcardNum()), objectName());
            room->setPlayerMark(player, "&pitian_add", 0);
        } else {
            if (event == CardsMoveOneTime) {
                CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
                if (move.from != player) return false;
                if (!move.from_places.contains(Player::PlaceHand) && !move.from_places.contains(Player::PlaceEquip)) return false;
                if ((move.reason.m_reason & CardMoveReason::S_MASK_BASIC_REASON) != CardMoveReason::S_REASON_DISCARD) return false;
            }
            LogMessage log;
            log.type = "#PitianMaxCards";
            log.from = player;
            log.arg = objectName();
            room->sendLog(log);
            room->notifySkillInvoked(player, objectName());
            player->peiyin(this);
            room->addPlayerMark(player, "&pitian_add");
        }
        return false;
    }
};

class PitianKeep : public MaxCardsSkill
{
public:
    PitianKeep() : MaxCardsSkill("#pitian")
    {
        frequency = NotFrequent;
    }

    int getExtra(const Player *target) const
    {
        return target->getMark("&pitian_add");
    }
};

XunliPutCard::XunliPutCard()
{
    mute = true;
    m_skillName = "xunli";
    target_fixed = true;
    will_throw = false;
    handling_method = Card::MethodNone;
}

void XunliPutCard::onUse(Room *, CardUseStruct &) const
{
}

XunliCard::XunliCard()
{
    target_fixed = true;
    will_throw = false;
    handling_method = Card::MethodNone;
}

void XunliCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    QList<int> pile = source->getPile("jpxlli");
    QList<int> to_handcard;
    QList<int> to_pile;
    foreach (int id, subcards) {
        if (pile.contains(id))
            to_handcard << id;
        else
            to_pile << id;
    }

    if (to_handcard.length() != to_pile.length()) return;

    source->addToPile("jpxlli", to_pile);

	if (source->isDead()) return;

    DummyCard to_handcard_x(to_handcard);
    CardMoveReason reason(CardMoveReason::S_REASON_EXCHANGE_FROM_PILE, source->objectName());
    room->obtainCard(source, &to_handcard_x, reason);
}

class XunliVS : public ViewAsSkill
{
public:
    XunliVS() : ViewAsSkill("xunli")
    {
        expand_pile = "jpxlli,#xunli";
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        QString pattern = Sanguosha->getCurrentCardUsePattern();
        if (pattern == "@@xunli2!") {
            int put = 9 - Self->getPile("jpxlli").length();
            return Self->getPile("#xunli").contains(to_select->getEffectiveId()) && selected.length() < put;
        } else if (pattern == "@@xunli1") {
            if (to_select->isEquipped()) return false;
            if (selected.length() >= 2 * Self->getPile("jpxlli").length()) return false;
            if (Self->getHandcards().contains(to_select) && to_select->isBlack()) return true;
            if (Self->getPile("jpxlli").contains(to_select->getEffectiveId())) return true;
            return false;
        }
        return false;
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (cards.isEmpty()) return NULL;

        QString pattern = Sanguosha->getCurrentCardUsePattern();
        if (pattern == "@@xunli2!") {
            XunliPutCard *c = new XunliPutCard;
            c->addSubcards(cards);
            return c;
        } else if (pattern == "@@xunli1") {
            int hand = 0;
            int pile = 0;
            foreach (const Card *card, cards) {
                if (Self->getHandcards().contains(card))
                    hand++;
                else if (Self->getPile("jpxlli").contains(card->getEffectiveId()))
                    pile++;
            }

            if (hand == pile) {
                XunliCard *c = new XunliCard;
                c->addSubcards(cards);
                return c;
            }
        }
        return NULL;
    }

    bool isEnabledAtPlay(const Player *) const
    {
        return false;
    }

    bool isEnabledAtResponse(const Player *, const QString &pattern) const
    {
        return pattern.startsWith("@@xunli");
    }
};

class Xunli : public TriggerSkill
{
public:
    Xunli() : TriggerSkill("xunli")
    {
        events << CardsMoveOneTime << EventPhaseStart;
        view_as_skill = new XunliVS;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == CardsMoveOneTime) {
            int put = 9 - player->getPile("jpxlli").length();
            if (put <= 0) return false;

            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if ((move.reason.m_reason & CardMoveReason::S_MASK_BASIC_REASON) == CardMoveReason::S_REASON_DISCARD) {
                QList<int> blacks;
                foreach (int id, move.card_ids) {
                    if (room->getCardPlace(id) != Player::DiscardPile) continue;
                    if (!Sanguosha->getCard(id)->isBlack()) continue;
                    blacks << id;
                }
                if (blacks.isEmpty()) return false;
                room->sendCompulsoryTriggerLog(player, this);

                if (blacks.length() <= put)
                    player->addToPile("jpxlli", blacks);
                else {
                    room->notifyMoveToPile(player, blacks, objectName(), Player::DiscardPile, true);
                    const Card *card = room->askForUseCard(player, "@@xunli2!", "@xunli2:" + QString::number(put), 2, Card::MethodNone);
                    room->notifyMoveToPile(player, blacks, objectName(), Player::DiscardPile, false);
                    if (card)
                       player->addToPile("jpxlli", card);
                    else {
                        QList<int> puts;
                        for (int i = 0; i < put; i++) {
                            if (blacks.isEmpty()) break;
                            int id = blacks.at(qrand() % blacks.length());
                            blacks.removeOne(id);
                            puts << id;
                        }
                        if (!puts.isEmpty())
                            player->addToPile("jpxlli", puts);
                    }
                }
            }
        } else {
            if (player->getPhase() != Player::Play || player->getPile("jpxlli").isEmpty() || player->isKongcheng()) return false;
            room->askForUseCard(player, "@@xunli1", "@xunli1", 1, Card::MethodNone);
        }
        return false;
    }
};

ZhishiCard::ZhishiCard()
{
    will_throw = false;
    target_fixed = true;
    handling_method = Card::MethodNone;
}

void ZhishiCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    CardMoveReason reason(CardMoveReason::S_REASON_REMOVE_FROM_PILE, source->objectName(), "zhishi", "");
    room->throwCard(this, reason, NULL);
}

class ZhishiVS : public ViewAsSkill
{
public:
    ZhishiVS() : ViewAsSkill("zhishi")
    {
        expand_pile = "jpxlli";
    }

    bool viewFilter(const QList<const Card *> &, const Card *to_select) const
    {
        return Self->getPile("jpxlli").contains(to_select->getEffectiveId());
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (cards.isEmpty()) return NULL;

        ZhishiCard *c = new ZhishiCard;
        c->addSubcards(cards);
        return c;
    }

    bool isEnabledAtPlay(const Player *) const
    {
        return false;
    }

    bool isEnabledAtResponse(const Player *, const QString &pattern) const
    {
        return pattern == "@@zhishi";
    }
};

class Zhishi : public TriggerSkill
{
public:
    Zhishi() : TriggerSkill("zhishi")
    {
        events << TargetConfirmed << Dying;
        view_as_skill = new ZhishiVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && !target->getPile("jpxlli").isEmpty();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == TargetConfirmed) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card->isKindOf("Slash")) return false;
            foreach (ServerPlayer *to, use.to) {
                if (player->isDead() || player->getPile("jpxlli").isEmpty()) break;
                if (to->isDead() || to->getMark("&zhishi+#" + player->objectName()) <= 0) continue;
                player->tag["ZhishiTarget"] = QVariant::fromValue(to);
                const Card *card = room->askForUseCard(player, "@@zhishi", "@zhishi:" + to->objectName(), -1, Card::MethodNone);
                player->tag.remove("ZhishiTarget");
                if (!card) continue;
                to->drawCards(card->subcardsLength(), objectName());
            }
        } else {
            DyingStruct dying = data.value<DyingStruct>();
            if (dying.who->isDead() || dying.who->getMark("&zhishi+#" + player->objectName()) <= 0) return false;
            player->tag["ZhishiTarget"] = QVariant::fromValue(dying.who);
            const Card *card = room->askForUseCard(player, "@@zhishi", "@zhishi:" + dying.who->objectName(), -1, Card::MethodNone);
            player->tag.remove("ZhishiTarget");
            if (!card) return false;
            dying.who->drawCards(card->subcardsLength(), objectName());
        }
        return false;
    }
};

class ZhishiChoose : public PhaseChangeSkill
{
public:
    ZhishiChoose() : PhaseChangeSkill("#zhishi")
    {
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
		if(player->getPhase() == Player::Finish&&player->hasSkill("zhishi")){
			ServerPlayer *t = room->askForPlayerChosen(player, room->getAlivePlayers(), "zhishi", "@zhishi-invoke", true, true);
			if (t){
				player->peiyin("zhishi");
				room->setPlayerMark(t, "&zhishi+#" + player->objectName(), 1);
			}
		}else if(player->getPhase() == Player::RoundStart){
			foreach (ServerPlayer *p, room->getAllPlayers())
				room->setPlayerMark(p, "&zhishi+#" + player->objectName(), 0);
		}
        return false;
    }
};

LieyiCard::LieyiCard()
{
}

void LieyiCard::onEffect(CardEffectStruct &effect) const
{
    ServerPlayer *from = effect.from, *to = effect.to;
    Room *room = from->getRoom();
    QList<int> lis = from->getPile("jpxlli");

    try {
        while (!lis.isEmpty()) {
            if (from->isDead() || to->isDead()) break;

            QList<int> uses;
            foreach (int id, lis) {
                const Card *c = Sanguosha->getCard(id);
                if (c->targetFixed()) continue;
                room->setCardFlag(c, "lieyi_use_card");
                if (from->canUse(c, to))
                    uses << id;
                room->setCardFlag(c, "-lieyi_use_card");
            }
            if (uses.isEmpty()) break;

            room->fillAG(uses, from);
            int id = room->askForAG(from, uses, false, "lieyi", "@lieyi-use:" + to->objectName());
            room->clearAG(from);
            lis.removeOne(id);

            room->setCardFlag(id, "lieyi_use_card");
            room->setCardFlag(id, "Global_SlashAvailabilityChecker");
            room->useCard(CardUseStruct(Sanguosha->getCard(id), from, to));
        }

        if (!lis.isEmpty()) {
            DummyCard dis(lis);
            CardMoveReason reason(CardMoveReason::S_REASON_REMOVE_FROM_PILE, from->objectName(), "lieyi", "");
            room->throwCard(&dis, reason, NULL);
        }

        if (to->getMark("lieyi_dying-Keep") > 0) {
            room->setPlayerMark(to, "lieyi_dying-Keep", 0);
            return;
        }
        room->loseHp(HpLostStruct(from, 1, "lieyi", from));
    }catch (TriggerEvent triggerEvent) {
        if (triggerEvent == TurnBroken || triggerEvent == StageChange)
            room->setPlayerMark(to, "lieyi_dying-Keep", 0);
        throw triggerEvent;
    }
}

class LieyiVS : public ZeroCardViewAsSkill
{
public:
    LieyiVS() : ZeroCardViewAsSkill("lieyi")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("LieyiCard") && !player->getPile("jpxlli").isEmpty();
    }

    const Card *viewAs() const
    {
        return new LieyiCard;
    }
};

class Lieyi : public TriggerSkill
{
public:
    Lieyi() : TriggerSkill("lieyi")
    {
        events << Dying;
        view_as_skill = new LieyiVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    int getPriority(TriggerEvent) const
    {
        return 5;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        DyingStruct dying = data.value<DyingStruct>();
        ServerPlayer *dy = dying.who;
        if (!dy || dy->isDead() || !dying.damage || !dying.damage->card) return false;
        if (!dying.damage->card->hasFlag("lieyi_use_card")) return false;
        room->addPlayerMark(dy, "lieyi_dying-Keep");
        return false;
    }
};

class LieyiTarget : public TargetModSkill
{
public:
    LieyiTarget() : TargetModSkill("#lieyi")
    {
        frequency = NotFrequent;
    }

    int getResidueNum(const Player *, const Card *card, const Player *) const
    {
        if (card->hasFlag("lieyi_use_card"))
            return 1000;
        return 0;
    }

    int getDistanceLimit(const Player *, const Card *card, const Player *) const
    {
        if (card->hasFlag("lieyi_use_card"))
            return 1000;
        return 0;
    }
};

class Chongwang : public TriggerSkill
{
public:
    Chongwang() : TriggerSkill("chongwang")
    {
        events << CardUsed;
        waked_skills = "#chongwang";
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == CardUsed) {
			CardUseStruct use = data.value<CardUseStruct>();
            if ((!use.card->isKindOf("BasicCard") && !use.card->isNDTrick())) return false;
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (p->isDead() || !p->hasSkill(this)) continue;
                ServerPlayer *last = room->getTag("ChongwangLastUser").value<ServerPlayer *>();
                if (last != p) continue;

                QStringList choices;
                if (room->CardInTable(use.card) && player->isAlive())
                    choices << QString("get=%1=%2").arg(player->objectName()).arg(use.card->objectName());
                choices << QString("wuxiao=%1=%2").arg(player->objectName()).arg(use.card->objectName());
                choices << "cancel";

                QString choice = room->askForChoice(p, objectName(), choices.join("+"), data);
                if (choice == "cancel") continue;

                LogMessage log;
                log.type = "#InvokeSkill";
                log.from = p;
                log.arg = objectName();
                room->sendLog(log);
                room->notifySkillInvoked(p, objectName());
                p->peiyin(this);

                if (choice.startsWith("get"))
                    room->obtainCard(player, use.card);
                else {
                    room->setPlayerFlag(player, "chongwang");
					use.nullified_list << "_ALL_TARGETS";
					data =  QVariant::fromValue(use);
                }
            }
        }
        return false;
    }
};

class ChongwangRecord : public TriggerSkill
{
public:
    ChongwangRecord() : TriggerSkill("#chongwang")
    {
        events << CardFinished;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.card->isKindOf("SkillCard")) return false;
        room->setTag("ChongwangLastUser", QVariant::fromValue(player));
        return false;
    }
};

class Huagui : public PhaseChangeSkill
{
public:
    Huagui() : PhaseChangeSkill("huagui")
    {
    }

    static bool CompareByNumber(int x, int y)
    {
        return x > y;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Play) return false;

        QList<ServerPlayer *> targets;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (!p->isNude())
                targets << p;
        }
        if (targets.isEmpty()) return false;

        int lord = 0, rebel = 0, renegade = 0, other = 0;
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            if (p->getRole() == "lord" || p->getRole() == "loyalist")
                lord++;
            else if (p->getRole() == "rebel")
                rebel++;
            else if (p->getRole() == "renegade")
                renegade++;
            else
                other++;
        }

        QList<int> zhenyings;
        zhenyings << lord << rebel << renegade << other;
        qSort(zhenyings.begin(), zhenyings.end(), CompareByNumber);
        int num = zhenyings.first();
        if (num <= 0) return false;

        LogMessage log;
        log.to = room->askForPlayersChosen(player, targets, objectName(), 0, num, "@huagui-invoke:" + QString::number(num));
        if (log.to.isEmpty()) return false;

        room->notifySkillInvoked(player, objectName());
        player->peiyin(this);

        log.type = "#ChoosePlayerWithSkill";
        log.from = player;
        log.arg = objectName();
        room->sendLog(log, player);

        log.type = "#InvokeSkill";
        room->sendLog(log, room->getOtherPlayers(player, true));
		targets.clear();
		targets << player;

        foreach (ServerPlayer *p, log.to)
            room->doAnimate(1, player->objectName(), p->objectName(), targets);

        QHash<ServerPlayer *, int> hash;
        QHash<ServerPlayer *, bool> hash2;
        foreach (ServerPlayer *p, log.to) {
            if (p->isDead() || p->isNude()) continue;
            QStringList choices;
            if (player->isAlive())
                choices << "give=" + player->objectName();
            choices << "show";
			p->setFlags("ignoreFocus");
            QString choice = room->askForChoice(p, objectName(), choices.join("+"), QVariant::fromValue(player));
			p->setFlags("ignoreFocus");
            const Card *c = room->askForExchange(p, objectName(), 1, 1, true, "@huagui-card");
            hash[p] = c->getEffectiveId();
            hash2[p] = choice.startsWith("give");
        }

        bool all_show = true;

        foreach (ServerPlayer *p, log.to) {
            if (p->isDead() || p->isNude()) continue;
            int id = hash[p];
            if (id < 0) continue;

            if (hash2[p]){
                all_show = false;
				if(player->isAlive())
					room->giveCard(p, player, Sanguosha->getCard(id), objectName());
			}else
                room->showCard(p, id);
        }

        if (all_show) {
            foreach (ServerPlayer *p, log.to) {
                if (player->isDead()) break;
                if (p->isDead() || p->isNude()) continue;
                int id = hash[p];
                if (id < 0) continue;
                CardMoveReason reason(CardMoveReason::S_REASON_EXTRACTION, player->objectName());
                room->obtainCard(player, Sanguosha->getCard(id), reason);
            }
        }
        return false;
    }
};

MiduCard::MiduCard()
{
    target_fixed = true;
}

void MiduCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    QStringList choices;
    if (source->hasEquipArea())
        choices << "throw";
    for (int i = 0; i < S_EQUIP_AREA_LENGTH; i++) {
        if (!source->hasEquipArea(i)) {
            choices << "obtain";
            break;
        }
    }
    QString choice = room->askForChoice(source, "midu", choices.join("+"));
    choices.clear();
    if (choice == "throw") {
        QStringList chosen;
        for (int i = 0; i < S_EQUIP_AREA_LENGTH; i++) {
            if (source->hasEquipArea(i))
                choices << QString::number(i);
        }
        if (choices.isEmpty()) return;

        while (choices.first() != "cancel") {
            choice = room->askForChoice(source, "midu", choices.join("+"), QVariant(), chosen.join("+"));
            if (choice == "cancel") break;
            choices.removeOne(choice);
            chosen << choice;
            if (!choices.contains("cancel"))
                choices << "cancel";
        }

        source->throwEquipArea(ListS2I(chosen));
        if (source->isDead()) return;

        ServerPlayer *t = room->askForPlayerChosen(source, room->getAlivePlayers(), "midu", "@midu-draw:" + QString::number(chosen.length()));
        room->doAnimate(1, source->objectName(), t->objectName());
        t->drawCards(chosen.length(), "midu");
    } else {
        for (int i = 0; i < S_EQUIP_AREA_LENGTH; i++) {
            if (!source->hasEquipArea(i))
                choices << QString::number(i + 10);
        }
        if (choices.isEmpty()) return;

        choice = room->askForChoice(source, "midu", choices.join("+"));
        int area = choice.toInt() - 10;
        source->obtainEquipArea(area);
        room->acquireNextTurnSkills(source, "midu", "huomo");
    }
}

class Midu : public ZeroCardViewAsSkill
{
public:
    Midu() : ZeroCardViewAsSkill("midu")
    {
		waked_skills = "huomo";
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("MiduCard");
    }

    const Card *viewAs() const
    {
        return new MiduCard;
    }
};

class Xianwang : public DistanceSkill
{
public:
    Xianwang() : DistanceSkill("xianwang")
    {
    }

    int getCorrect(const Player *, const Player *to) const
    {
        if (to->hasSkill(this)) {
            int add = 0, lose = 0;
            for (int i = 0; i < S_EQUIP_AREA_LENGTH; i++) {
                if (!to->hasEquipArea(i))
                    lose++;
            }
            if (lose > 0)
                add++;
            if (lose > 2)
                add++;
            return add;
        }
		return 0;
    }
};

TenyearJiezhenCard::TenyearJiezhenCard()
{
}

void TenyearJiezhenCard::onEffect(CardEffectStruct &effect) const
{
    ServerPlayer *from = effect.from, *to = effect.to;
    Room *room = from->getRoom();

    QStringList detachList;
    foreach (const Skill *skill, to->getVisibleSkillList()) {
        if (!skill->inherits("SPConvertSkill") && !skill->isAttachedLordSkill() && skill->getFrequency(to) != Skill::Compulsory
			&& !skill->isLimitedSkill() && skill->getFrequency(to) != Skill::Wake && !skill->isLordSkill())
            detachList.append("-" + skill->objectName());
    }
    if (!detachList.isEmpty()) {
        to->tag["TenyearJiezhenSkills_" + from->objectName()] = detachList;
        room->handleAcquireDetachSkills(to, detachList);
    }
    room->acquireSkill(to, "bazhen");
}

class TenyearJiezhenVS : public ZeroCardViewAsSkill
{
public:
    TenyearJiezhenVS() : ZeroCardViewAsSkill("tenyearjiezhen")
    {
    }

    const Card *viewAs() const
    {
        return new TenyearJiezhenCard;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("TenyearJiezhenCard");
    }
};

class TenyearJiezhen : public TriggerSkill
{
public:
    TenyearJiezhen() : TriggerSkill("tenyearjiezhen")
    {
        events << EventPhaseStart << StartJudge;
        view_as_skill = new TenyearJiezhenVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() != Player::RoundStart) return false;
			foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
				QStringList detachList = p->tag["TenyearJiezhenSkills_" + player->objectName()].toStringList();
				if (detachList.isEmpty()) continue;
				room->sendCompulsoryTriggerLog(player, this);
				p->tag.remove("TenyearJiezhenSkills_" + player->objectName());
				QStringList skills;
				skills << "-bazhen";
				foreach (QString sk, detachList)
					skills << sk.mid(1);
				room->handleAcquireDetachSkills(p, skills);
				if (!p->isAllNude() && player->isAlive()) {
					int id = room->askForCardChosen(player, p, "hej", objectName());
					room->obtainCard(player, id, false);
				}
			}
        } else {
            JudgeStruct *judge = data.value<JudgeStruct *>();
            if (judge->reason != "eight_diagram") return false;
			foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
				QStringList detachList = player->tag["TenyearJiezhenSkills_" + p->objectName()].toStringList();
				if (detachList.isEmpty()) continue;
				room->sendCompulsoryTriggerLog(p, this);
				player->tag.remove("TenyearJiezhenSkills_" + p->objectName());
				QStringList skills;
				skills << "-bazhen";
				foreach (QString sk, detachList)
					skills << sk.mid(1);
				room->handleAcquireDetachSkills(player, skills);
				if (!player->isAllNude() && p->isAlive()) {
					int id = room->askForCardChosen(p, player, "hej", objectName());
					room->obtainCard(p, id, false);
				}
			}
        }
        return false;
    }
};

class TenyearZecai : public TriggerSkill
{
public:
    TenyearZecai() : TriggerSkill("tenyearzecai")
    {
        events << RoundEnd;
        frequency = Limited;
        limit_mark = "@tenyearzecaiMark";
        waked_skills = "nosjizhi";
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (player->getMark("@tenyearzecaiMark") <= 0) return false;

        int mark = 0;
        QList<ServerPlayer *> mosts;
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            int mark_p = p->getMark("tenyearzecai_trick_lun");
            if (mark_p > mark) mark = mark_p;
        }
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            if (p->getMark("tenyearzecai_trick_lun") == mark)
                mosts << p;
        }
        ServerPlayer *most = mosts.length() == 1 ? mosts.first() : NULL;
        if (most == player) most = NULL;
        QString prompt = most ? "@tenyearzecai-target1:" + most->objectName() + "::" + QString::number(most->getPlayerSeat()) : "@tenyearzecai-target2";

        ServerPlayer *t = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), prompt, true, true);
        if (!t) return false;
        player->peiyin(this);

        room->doSuperLightbox(player, "tenyearzecai");
        room->removePlayerMark(player, "@tenyearzecaiMark");

        if (!t->hasSkill("nosjizhi", true)) {
            t->tag["TenyearZecaiJizhi_" + player->objectName()] = true;
            room->acquireSkill(t, "nosjizhi");
        }
        if (most == t)
            t->gainAnExtraTurn();
        return false;
    }
};

class TenyearZecaiLose : public TriggerSkill
{
public:
    TenyearZecaiLose() : TriggerSkill("#tenyearzecai")
    {
        events << RoundEnd << PreCardUsed;
    }

    int getPriority(TriggerEvent triggerEvent) const
    {
        return TriggerSkill::getPriority(triggerEvent) + 1;
    }

    bool triggerable(const ServerPlayer *player) const
    {
        return player != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if(event==PreCardUsed){
			CardUseStruct use = data.value<CardUseStruct>();
			if (!use.card->isKindOf("TrickCard")) return false;
			room->addPlayerMark(player, "tenyearzecai_trick_lun");
		}else{
			foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
				if (!p->tag["TenyearZecaiJizhi_" + player->objectName()].toBool()) continue;
				p->tag.remove("TenyearZecaiJizhi_" + player->objectName());
				room->detachSkillFromPlayer(p, "nosjizhi");
			}
		}
        return false;
    }
};

class TenyearYinshi : public TriggerSkill
{
public:
    TenyearYinshi() : TriggerSkill("tenyearyinshi")
    {
        events << DamageInflicted << FinishJudge;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if(event==DamageInflicted){
			if (!room->hasCurrent()) return false;
			DamageStruct damage = data.value<DamageStruct>();
			if (!damage.card || (!damage.card->isRed() && !damage.card->isBlack())) {
				room->addPlayerMark(player, "tenyearyinshi_damage-Clear");
				if (player->getMark("tenyearyinshi_damage-Clear") != 1 || !player->hasSkill(this)) return false;
				room->sendCompulsoryTriggerLog(player, "tenyearyinshi", true, true);
				return true;
			}
		}else{
			JudgeStruct *judge = data.value<JudgeStruct *>();
			if (judge->reason != "eight_diagram") return false;
			int id = judge->card->getEffectiveId();
			foreach (ServerPlayer *p, room->getAllPlayers()) {
				if (p->isDead() || !p->hasSkill(this)) continue;
				if (room->getCardPlace(id) != Player::PlaceJudge) continue;
				room->sendCompulsoryTriggerLog(p, this);
				room->obtainCard(p, id);
			}
		}
        return false;
    }
};

DunshiCard::DunshiCard()
{
    mute = true;
}

bool DunshiCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
	Card *card = Sanguosha->cloneCard(user_string.split("+").first());
	if (card){
		card->deleteLater();
		return card->targetFilter(targets, to_select, Self);
	}

    const Card *dc = Self->tag.value("dunshi").value<const Card *>();
    return dc && dc->targetFilter(targets, to_select, Self);
}

bool DunshiCard::targetFixed() const
{
    if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE)
        return true;
	Card *card = Sanguosha->cloneCard(user_string.split("+").first());
	if (card){
		card->deleteLater();
		return card->targetFixed();
	}

    const Card *dc = Self->tag.value("dunshi").value<const Card *>();
    return !dc || dc->targetFixed();
}

bool DunshiCard::targetsFeasible(const QList<const Player *> &targets, const Player *Self) const
{
    if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
        Card *card = Sanguosha->cloneCard(user_string.split("+").first());
        if (card) card->deleteLater();
        return card && card->targetsFeasible(targets, Self);
    } else if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE) {
        return true;
    }

    const Card *card = Self->tag.value("dunshi").value<const Card *>();
    return card && card->targetsFeasible(targets, Self);
}

const Card *DunshiCard::validate(CardUseStruct &card_use) const
{
    ServerPlayer *player = card_use.from;
    Room *room = player->getRoom();

    room->addPlayerMark(player, "dunshi_used-Clear");

    QString to_dunshi = user_string;
    if ((user_string.contains("slash") || user_string.contains("Slash")) && Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
        if (player->getMark("dunshi_used_slash") > 0) return NULL;
        to_dunshi = "slash";
    }

    Card *use_card = Sanguosha->cloneCard(to_dunshi);
    use_card->setSkillName("dunshi");
	use_card->deleteLater();
    QStringList cards;
    cards << "slash" << "jink" << "peach" << "analeptic";
    room->setPlayerMark(player, "dunshi_card-Clear", cards.indexOf(to_dunshi) + 1);
    return use_card;
}

const Card *DunshiCard::validateInResponse(ServerPlayer *player) const
{
    Room *room = player->getRoom();

    room->addPlayerMark(player, "dunshi_used-Clear");

    QString to_dunshi;
    if (user_string == "peach+analeptic") {
        QStringList guhuo_list;
        if (player->getMark("dunshi_used_peach") <= 0)
            guhuo_list << "peach";
        if (Sanguosha->hasCard("analeptic") && player->getMark("dunshi_used_analeptic") <= 0)
            guhuo_list << "analeptic";
        if (guhuo_list.isEmpty()) return NULL;
        to_dunshi = room->askForChoice(player, "dunshi_saveself", guhuo_list.join("+"));
    } else if (user_string.contains("slash") || user_string.contains("Slash")) {
        if (player->getMark("dunshi_used_slash") > 0) return NULL;
        to_dunshi = "slash";
    } else {
        if (player->getMark("dunshi_used_" + user_string) > 0) return NULL;
        to_dunshi = user_string;
    }

    Card *use_card = Sanguosha->cloneCard(to_dunshi);
    use_card->setSkillName("dunshi");
	use_card->deleteLater();
    QStringList cards;
    cards << "slash" << "jink" << "peach" << "analeptic";
    room->setPlayerMark(player, "dunshi_card-Clear", cards.indexOf(to_dunshi) + 1);
    return use_card;
}

class DunshiVS : public ZeroCardViewAsSkill
{
public:
    DunshiVS() : ZeroCardViewAsSkill("dunshi")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        if (player->getMark("dunshi_used-Clear") > 0) return false;
        return player->getMark("dunshi_used_slash") <= 0 || player->getMark("dunshi_used_peach") <= 0
			|| player->getMark("dunshi_used_analeptic") <= 0;
    }

    bool isEnabledAtResponse(const Player *player, const QString &pattern) const
    {
        if (pattern.contains("slash") || pattern.contains("Slash") || pattern.contains("Jink") || pattern.contains("jink") ||
			pattern.contains("peach") || pattern.contains("analeptic")) {
            if (player->getMark("dunshi_used-Clear") > 0) return false;
            if (pattern.startsWith(".") || pattern.startsWith("@")) return false;
            if (pattern == "peach" && player->getMark("Global_PreventPeach") > 0) return false;
            for (int i = 0; i < pattern.length(); i++) {
                QChar ch = pattern[i];
                if (ch.isUpper() || ch.isDigit()) return false; // This is an extremely dirty hack!! For we need to prevent patterns like 'BasicCard'
            }

            bool ok = false;
            foreach (QString pa, pattern.split("+")) {
                if (!pa.contains("slash") && !pa.contains("Slash") && !pa.contains("Jink") && !pa.contains("jink") &&
                        !pa.contains("peach") && !pa.contains("analeptic")) continue;
                QString name = pa;
                if (pa.contains("slash") || pa.contains("Slash"))
                    name = "slash";
                else if (pa.contains("jink") || pa.contains("Jink"))
                    name = "jink";

                if (player->getMark("dunshi_used_" + pa) <= 0) {
                    ok = true;
                    break;
                }
            }

            return ok;
        }
        return false;
    }

    const Card *viewAs() const
    {
        if (Sanguosha->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE
            || Sanguosha->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
            DunshiCard *card = new DunshiCard;
            card->setUserString(Sanguosha->getCurrentCardUsePattern());
            return card;
        }

        const Card *c = Self->tag.value("dunshi").value<const Card *>();
        if (c && c->isAvailable(Self)) {
            DunshiCard *card = new DunshiCard;
            card->setUserString(c->objectName());
            return card;
        }
        return NULL;
    }
};

class Dunshi : public TriggerSkill
{
public:
    Dunshi() : TriggerSkill("dunshi")
    {
        events << DamageCaused;
        view_as_skill = new DunshiVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    QDialog *getDialog() const
    {
        return GuhuoDialog::getInstance("dunshi", true, false);
    }

    QStringList getSkills(ServerPlayer *player) const
    {
        QStringList skills, choices;
        foreach (QString name, Sanguosha->getLimitedGeneralNames()) {
            const General *general = Sanguosha->getGeneral(name);
            if (!general) continue;
            foreach (const Skill *sk, general->getVisibleSkillList()) {
                if (skills.contains(sk->objectName())||player->hasSkill(sk, true)) continue;
                QString sk_name = Sanguosha->translate(sk->objectName());
                if (!sk_name.contains("仁") && !sk_name.contains("义") && !sk_name.contains("礼") && !sk_name.contains("智")
					&& !sk_name.contains("信")) continue;
                skills << sk->objectName();
            }
        }
        for (int i = 0; i < 3; i++) {
            if (skills.isEmpty()) break;
            QString choice = skills.at(qrand() % skills.length());
            skills.removeOne(choice);
            choices << choice;
        }
        return choices;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        ServerPlayer *current = room->getCurrent();
        if (player != current) return false;
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            int mark = p->getMark("dunshi_card-Clear");
            if (mark <= 0) continue;
            room->setPlayerMark(p, "dunshi_card-Clear", 0);
            room->sendCompulsoryTriggerLog(p, this);
            QStringList cards;
            cards << "slash" << "jink" << "peach" << "analeptic";
            QString card = cards[mark - 1];
            bool prevent = false, draw_card = false, delete_card = false;
            for (int i = 0; i < 2; i++) {
                if (p->isDead()) break;
                QStringList choices;
                if (!prevent) choices << "skill=" + player->objectName();
                if (!draw_card) choices << "draw=" + QString::number(p->getMark("SkillDescriptionArg1_dunshi"));
                if (!delete_card) choices << "delete=" + card;
                QString choice = room->askForChoice(p, objectName(), choices.join("+"), data);
                if (choice.startsWith("skill")) {
                    prevent = true;
                    if (player->isAlive()) {
                        QStringList skills = getSkills(player);
                        if (skills.isEmpty()) continue;
                        QString sk = room->askForChoice(p, "dunshi_chooseskill", skills.join("+"), QVariant::fromValue(player));
                        room->acquireSkill(player, sk);
                    }
                } else if (choice.startsWith("draw")) {
                    draw_card = true;
                    int draw = p->getMark("SkillDescriptionArg1_dunshi");
                    room->loseMaxHp(p, 1, objectName());
                    p->drawCards(draw, objectName());
                } else {
                    delete_card = true;
                    room->addPlayerMark(p, "SkillDescriptionArg1_dunshi");
                    room->addPlayerMark(p, "dunshi_used_" + card);
                    choices = p->property("SkillDescriptionRecord_dunshi").toStringList();
                    if (!choices.contains(card)) {
                        LogMessage log;
                        log.type = "#DunshiDelete";
                        log.from = p;
                        log.arg = objectName();
                        log.arg2 = card;
                        room->sendLog(log);
                        choices << card;
                        room->setPlayerProperty(p, "SkillDescriptionRecord_dunshi", choices);
                    }
					QStringList choices2;
					foreach (QString src, choices)
						choices2 << src << "|";
					p->setSkillDescriptionSwap(objectName(),"%arg22",choices2.join("+"));
					p->setSkillDescriptionSwap(objectName(),"%arg1",QString::number(choices.length()));
                    room->changeTranslation(p, objectName(), 1);
                }
            }
            return prevent;
        }
        return false;
    }
};

class Aishou : public TriggerSkill
{
public:
    Aishou() : TriggerSkill("aishou")
    {
        events << EventPhaseStart << CardsMoveOneTime << BeforeCardsMove;
        frequency = Frequent;
    }

    int getPriority(TriggerEvent triggerEvent) const
    {
        if (triggerEvent == BeforeCardsMove)
            return 0;
        return TriggerSkill::getPriority(triggerEvent);
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() == Player::Finish) {
                if (player->getMaxHp() <= 0 || !player->askForSkillInvoke(this)) return false;
                player->peiyin(this);
                QList<int> draw = room->drawCardsList(player, player->getMaxHp(), objectName());
                QList<int> hand = player->handCards();
                foreach (int id, draw) {
                    if (!hand.contains(id)) continue;
                    room->setCardTip(id, "qrasai");
                }
            } else if (player->getPhase() == Player::Start) {
                DummyCard *dummy = new DummyCard;
                foreach (int id, player->handCards()) {
                    const Card *c = Sanguosha->getCard(id);
                    if (!c->hasTip("qrasai")) continue;
                    room->setCardTip(id, "-qrasai");
                    if (player->canDiscard(player, id))
                        dummy->addSubcard(id);
                }
                if (dummy->subcardsLength() > 0) {  //有隘但是不能弃置，应该展示，这里偷懒
                    room->sendCompulsoryTriggerLog(player, this);
                    room->throwCard(dummy, objectName(), player);
                    if (dummy->subcardsLength() > player->getHp() && player->getMaxHp() < 8)
                        room->gainMaxHp(player, 1, objectName());
                }
                delete dummy;
            }
        } else if (event == BeforeCardsMove) {
            if (player->hasFlag("CurrentPlayer")) return false;
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.from == player && move.from_places.contains(Player::PlaceHand)) {
                QList<int> ids = move.card_ids;
                bool lose_ai = false;
                foreach (int id, ids) {
                    const Card *c = Sanguosha->getCard(id);
                    if (!c->hasTip("qrasai")) continue;
                    lose_ai = true;
                    break;
                }
                if (!lose_ai) return false;

                foreach (int id, player->handCards()) {
                    if (ids.contains(id)) continue;
                    const Card *c = Sanguosha->getCard(id);
                    if (c->hasTip("qrasai"))
                        return false;
                }
                player->setFlags("aishouLast");
            }
        } else {
            if (!player->hasFlag("aishouLast")) return false;
            player->setFlags("-aishouLast");
            //if (player->getMaxHp() <= 0) return false;
            room->sendCompulsoryTriggerLog(player, this);
            room->loseMaxHp(player, 1, objectName());
        }
        return false;
    }
};

class SaoweiVS :public OneCardViewAsSkill
{
public:
    SaoweiVS() :OneCardViewAsSkill("saowei")
    {
        response_pattern = "@@saowei";
    }

    bool viewFilter(const Card *to_select) const
    {
        Slash *slash = new Slash(Card::SuitToBeDecided, -1);
        slash->addSubcard(to_select);
        slash->setSkillName("saowei");
        slash->deleteLater();
        return to_select->hasTip("qrasai") && slash->isAvailable(Self);
    }

    const Card *viewAs(const Card *originalCard) const
    {
        Slash *slash = new Slash(Card::SuitToBeDecided, -1);
        slash->addSubcard(originalCard);
        slash->setSkillName("saowei");
        return slash;
    }
};

class Saowei : public TriggerSkill
{
public:
    Saowei() : TriggerSkill("saowei")
    {
        events << CardFinished;
        view_as_skill = new SaoweiVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool hasAi(ServerPlayer *player) const
    {
        foreach (const Card *c, player->getHandcards()) {
            if (c->hasTip("qrasai"))
                return true;
        }
        return false;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("Slash") || use.to.isEmpty()) return false;
        QList<ServerPlayer *> tos = use.to;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->isDead() || !p->hasSkill(this) || !hasAi(p)) continue;

            bool saowei = false;
            foreach (ServerPlayer *to, tos) {
                if (to->isAlive() && to != p && p->inMyAttackRange(to)) {
                    saowei = true;
                    break;
                }
            }
            if (!saowei) continue;

            room->setPlayerFlag(p, "slashTargetFix");
            foreach (ServerPlayer *to, tos)
                room->setPlayerFlag(to, "SlashAssignee");

            if (!room->askForUseCard(p, "@@saowei", "@saowei")) {
                room->setPlayerFlag(p, "-slashTargetFix");
                foreach (ServerPlayer *to, tos)
                    room->setPlayerFlag(to, "-SlashAssignee");
            }
        }
        return false;
    }
};

class Cuijin : public TriggerSkill
{
public:
    Cuijin() : TriggerSkill("cuijin")
    {
        events << CardUsed << ConfirmDamage << CardFinished;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == CardUsed) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card->isKindOf("Slash")) return false;

            int add = 0;
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (p->isDead() || !p->hasSkill(this) || p->isNude()) continue;
                if (p != player && !p->inMyAttackRange(player)) continue;
                if (!room->askForCard(p, "..", "@cuijin-discard:" + player->objectName(), data, objectName())) continue;
                p->peiyin(this);
                add++;
                room->setCardFlag(use.card, "cuijin_invoker_" + p->objectName());
            }
            if (add <= 0) return false;
            room->setCardFlag(use.card, "cuijinAddDamage_" + QString::number(add));
        } else if (event == ConfirmDamage) {
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.card || !damage.card->isKindOf("Slash")) return false;

            foreach (QString flag, damage.card->getFlags()) {
                if (!flag.startsWith("cuijinAddDamage_")) continue;
                QStringList flags = flag.split("_");
                if (flags.length() != 2) continue;
                damage.damage += flags.last().toInt();
				data = QVariant::fromValue(damage);
            }
        } else {
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card->isKindOf("Slash") || use.card->hasFlag("DamageDone")) return false;

            foreach (QString flag, use.card->getFlags()) {
                if (!flag.startsWith("cuijin_invoker_")) continue;
                QStringList flags = flag.split("_");
                ServerPlayer *p = room->findChild<ServerPlayer *>(flags.last());
                if (p && p->isAlive()){
					room->sendCompulsoryTriggerLog(p, objectName());
					p->drawCards(1, objectName());
					if (use.from->isAlive())
						room->damage(DamageStruct(objectName(), p, use.from));
				}
            }
        }
        return false;
    }
};

class Suizheng : public TriggerSkill
{
public:
    Suizheng() : TriggerSkill("suizheng")
    {
        events << EventPhaseEnd << EventPhaseStart << DamageDone;
        waked_skills = "#suizheng";  //在这里添加关联的隐藏技就行了
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if(event==EventPhaseStart){
			if (player->getPhase() != Player::Finish || !player->hasSkill(this)) return false;
			ServerPlayer *t = room->askForPlayerChosen(player, room->getAlivePlayers(), "suizheng", "@suizheng-target", true, true);
			if (t){
				player->peiyin("suizheng");
				room->addPlayerMark(t, "&suizheng_buff+#" + player->objectName());
			}
		}else if(event==DamageDone){
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.from || damage.from->getPhase() != Player::Play) return false;
            room->addPlayerMark(player, damage.from->objectName()+"suizheng_record-PalyClear");
		}else{
			if (player->getPhase() != Player::Play) return false;
			foreach (ServerPlayer *p, room->getAllPlayers()) {
				int mark = player->getMark("&suizheng_buff+#" + p->objectName());
				if (mark <= 0) continue;
				room->setPlayerMark(player, "&suizheng_buff+#" + p->objectName(), 0);
				Slash *slash = new Slash(Card::NoSuit, 0);
				slash->setSkillName(objectName());
				slash->deleteLater();
				for (int i = 0; i < mark; i++) {
					if (p->isDead() || p->isLocked(slash)) break;
					QList<ServerPlayer *> targets;
					foreach (ServerPlayer *q, room->getOtherPlayers(p)) {
						if (q->getMark(player->objectName()+"suizheng_record-PalyClear")<1||!p->canSlash(q, slash, false)) continue;
						targets << q;
					}

					ServerPlayer *to = room->askForPlayerChosen(p, targets, "suizheng1", "@suizheng", true);
					if (!to) break;
					room->useCard(CardUseStruct(slash, p, to));
				}
			}
		}
        return false;
    }
};

class SuizhengTargetMod : public TargetModSkill
{
public:
    SuizhengTargetMod() : TargetModSkill("#suizheng")
    {
        frequency = NotFrequent;
    }

    int getSuiZhengMark(const Player *from, bool stop) const
    {
        int num = 0;
        foreach (QString mark, from->getMarkNames()) {
            if (!mark.startsWith("&suizheng_buff+#") || from->getMark(mark) < 0) continue;
            if (stop) return 1;
            num++;
        }
        return num;
    }

    int getResidueNum(const Player *from, const Card *, const Player *) const
    {
        if (from->getPhase() == Player::Play)
            return getSuiZhengMark(from, false);
        if (from->getMark("&dufeng")>1)
            return from->getMark("&dufeng")-1;
        return 0;
    }

    int getDistanceLimit(const Player *from, const Card *, const Player *) const
    {
        if (getSuiZhengMark(from, true) > 0)
            return 1000;
        return 0;
    }
};

class Bingjie : public PhaseChangeSkill
{
public:
    Bingjie() : PhaseChangeSkill("bingjie")
    {
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Play) return false;
        if (!player->askForSkillInvoke(this)) return false;
        player->peiyin(this);
        room->loseMaxHp(player, 1, objectName());
        if (player->isAlive())
            room->addPlayerMark(player, "&bingjie-Clear");
        return false;
    }
};

class BingjieEffect : public TriggerSkill
{
public:
    BingjieEffect() : TriggerSkill("#bingjie")
    {
        events  << TargetSpecified;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->getMark("&bingjie-Clear") > 0;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("Slash") && !use.card->isNDTrick()) return false;
        int mark = player->getMark("&bingjie-Clear");
        foreach (ServerPlayer *p, use.to) {
            if (p == player) continue;
            for (int i = 0; i < mark; i++) {
                if (p->isDead() || !p->canDiscard(p, "he")) continue;

                LogMessage log;
                log.type = "#ZhenguEffect";
                log.from = player;
                log.arg = "bingjie";
                room->sendLog(log);
                room->notifySkillInvoked(player, "bingjie");
                player->peiyin("bingjie");

                room->askForDiscard(p, "bingjie", 1, 1, false, true);
            }
        }
        return false;
    }
};

class Zhengding : public TriggerSkill
{
public:
    Zhengding() : TriggerSkill("zhengding")
    {
        events  << CardUsed << CardResponded;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->hasFlag("CurrentPlayer")) return false;

        const Card *my_card = NULL, *card = NULL;
        if (event == CardUsed) {
            CardUseStruct use = data.value<CardUseStruct>();
            my_card = use.card;
            card = use.whocard;
        } else {
            CardResponseStruct res = data.value<CardResponseStruct>();
            if (res.m_isRetrial) return false;
            my_card = res.m_card;
            card = res.m_toCard;
        }

        if (!card || !my_card || card->isKindOf("SkillCard") || my_card->isKindOf("SkillCard") || !card->sameColorWith(my_card)) return false;

        ServerPlayer *from = room->getCardUser(card);
        if (!from || from == player) return false;

        room->sendCompulsoryTriggerLog(player, this);
        room->gainMaxHp(player, 1, objectName());
        return false;
    }
};

class Haochong : public TriggerSkill
{
public:
    Haochong() : TriggerSkill("haochong")
    {
        events << CardFinished;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.card->isKindOf("SkillCard")) return false;
        int hand = player->getHandcardNum(), max = player->getMaxCards();
        if (hand < max) {
            if (!player->askForSkillInvoke(this, QString("haochong:%1").arg(max - hand))) return false;
            player->peiyin(this);
            hand = player->getHandcardNum();
            max = player->getMaxCards();
            player->drawCards(qMin(5, max - hand), objectName());
            room->addMaxCards(player, -1, false);
        } else if (hand > max) {
            if (!room->askForDiscard(player, objectName(), hand - max, hand - max, true, false,
                            QString("@haochong-discard:%1").arg(hand - max), ".", objectName())) return false;
            player->peiyin(this);
            room->addMaxCards(player, 1, false);
        }
        return false;
    }
};

class Jinjin : public TriggerSkill
{
public:
    Jinjin() : TriggerSkill("jinjin")
    {
        events << Damage << Damaged;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!room->hasCurrent() || player->getMark("jinjinUsed-Clear") > 0) return false;

        int max = player->getMaxCards(), hp = player->getHp(), change = 0;
        if (!player->askForSkillInvoke(this, QString("jinjin:%1:%2").arg(max).arg(hp))) return false;
        player->peiyin(this);
        room->addPlayerMark(player, "jinjinUsed-Clear");

        max = player->getMaxCards(), hp = player->getHp();
        room->addMaxCards(player, hp - max, false);
        change = qAbs(hp - max);
        change = qMax(change, 1);

        DamageStruct damage = data.value<DamageStruct>();
        if (!damage.from || damage.from->isDead()) return false;

        if (damage.from->isNude()) {
            player->drawCards(change, objectName());
            return false;
        }

        int discard = 0;
        damage.from->tag["JinjinData"] = data;
        const Card *c = room->askForDiscard(damage.from, objectName(), change, 1, true, true, QString("@jinjin-discard:%1").arg(change));
        damage.from->tag.remove("JinjinData");
        if (c) discard = c->subcardsLength();
        player->drawCards(change - discard, objectName());
        return false;
    }
};

class Xieshou : public MasochismSkill
{
public:
    Xieshou() : MasochismSkill("xieshou")
    {
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    void onDamaged(ServerPlayer *player, const DamageStruct &) const
    {
        Room *room = player->getRoom();
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (player->isDead()) return;
            if (p->isDead() || !p->hasSkill(this) || p->distanceTo(player) > 2 || p->getMark("xieshouUsed-Clear") > 0) continue;
            if (!p->askForSkillInvoke(this, player)) continue;
            p->peiyin(this);
            room->addPlayerMark(p, "xieshouUsed-Clear");
            room->addMaxCards(p, -1, false);

            QStringList choices;
            if (player->isWounded())
                choices << "recover";
            choices << "fuyuan";

            QString choice = room->askForChoice(player, objectName(), choices.join("+"));
            if (choice == "recover")
                room->recover(player, RecoverStruct("xieshou", p));
            else {
                room->setPlayerChained(player, false);
                if (!player->faceUp())
                    player->turnOver();
                player->drawCards(2, objectName());
            }
        }
    }
};

class Qingyan : public TriggerSkill
{
public:
    Qingyan() : TriggerSkill("qingyan")
    {
        events << TargetConfirmed;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!room->hasCurrent()) return false;
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isBlack() || use.card->isKindOf("SkillCard")) return false;
        if (!use.from || use.from == player || !use.to.contains(player)) return false;
        if (player->getMark("qingyanUsed-Clear") > 2) return false;

        int hand = player->getHandcardNum(), hp = player->getHp();
        if (hand < hp) {
            int num = player->getMaxHp() - hand;
            if (num <= 0) return false;
            if (!player->askForSkillInvoke(this, "qingyan:" + QString::number(num))) return false;
            player->peiyin(this);
            room->addPlayerMark(player, "qingyanUsed-Clear");
            player->drawCards(player->getMaxHp() - player->getHandcardNum(), objectName());
        } else {
            if (!player->canDiscard(player, "h")) return false;
            if (!room->askForCard(player, ".|.|.|hand", "@qingyan", data, objectName())) return false;
            player->peiyin(this);
            room->addPlayerMark(player, "qingyanUsed-Clear");
            room->addMaxCards(player, 1, false);
        }
        return false;
    }
};

class Qizi : public TriggerSkill
{
public:
    Qizi() : TriggerSkill("qizi")
    {
        events << AskForPeaches;
        frequency = Compulsory;
    }
    int getPriority(TriggerEvent) const
    {
        return 1;
    }

    bool trigger(TriggerEvent , Room *room, ServerPlayer *player, QVariant &data) const
    {
		DyingStruct dying = data.value<DyingStruct>();
		if (player->distanceTo(dying.who) > 2) {
			room->sendCompulsoryTriggerLog(player, this);
			return true;
		}
        return false;
    }
};

class Yingtu : public TriggerSkill
{
public:
    Yingtu() : TriggerSkill("yingtu")
    {
        events << CardsMoveOneTime;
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
        if (room->getTag("FirstRound").toBool() || !room->hasCurrent() || player->getMark("yingtuUsed-Clear") > 0) return false;
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (move.to_place != Player::PlaceHand) return false;
        if (!move.to->isAdjacentTo(player) || move.to->getPhase() == Player::Draw || move.to->isNude()) return false;

        ServerPlayer *to = (ServerPlayer *)move.to;
        if (!player->askForSkillInvoke(this, to)) return false;
        player->peiyin(this);
        room->addPlayerMark(player, "yingtuUsed-Clear");

        int id = room->askForCardChosen(player, to, "he", objectName());
        CardMoveReason reason(CardMoveReason::S_REASON_EXTRACTION, player->objectName());
        room->obtainCard(player, Sanguosha->getCard(id), reason, room->getCardPlace(id) != Player::PlaceHand);

        if (player->isDead() || player->isNude()) return false;

        ServerPlayer *adjacent = NULL, *last = getAdjacentPlayer(player, false), *next = getAdjacentPlayer(player, true);
        if (to == last) adjacent = next;
        else if (to == next) adjacent = last;
        if (!adjacent || adjacent->isDead()) return false;

        player->tag["YingtuAdjacentPlayer"] = QVariant::fromValue(adjacent);
        const Card *c = room->askForExchange(player, objectName(), 1, 1, true, "@yingtu-give:" + adjacent->objectName());
        room->giveCard(player, adjacent, c, objectName());
        c = Sanguosha->getCard(c->getEffectiveId());

        if (c->isKindOf("EquipCard") && adjacent->handCards().contains(c->getEffectiveId()) && adjacent->canUse(c, adjacent, true))
            room->useCard(CardUseStruct(c, adjacent));

        return false;
    }
};

class Congshi : public TriggerSkill
{
public:
    Congshi() : TriggerSkill("congshi")
    {
        events << CardFinished;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("EquipCard")) return false;
        int length = player->getEquips().length();

        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->getEquips().length() > length)
                return false;
        }

        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->isDead() || !p->hasSkill(this)) continue;
            room->sendCompulsoryTriggerLog(p, this);
            p->drawCards(1, objectName());
        }
        return false;
    }
};

class Yingyu : public PhaseChangeSkill
{
public:
    Yingyu() : PhaseChangeSkill("yingyu")
    {
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() == Player::Start || (player->getPhase() == Player::Finish && player->getMark(objectName()) > 0)) {
            QList<ServerPlayer *> players;
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (p->isKongcheng()) continue;
                players << p;
            }
            if (players.length() < 2) return false;

            QList<ServerPlayer *> targets = room->askForPlayersChosen(player, players, objectName(), -1, 2, "@yingyu-invoke", true);
            if (targets.length() != 2) return false;
            player->peiyin(this);

            QHash<ServerPlayer *, const Card *> hash;
            foreach (ServerPlayer *p, targets) {
                if (player->isDead()) return false;
                if (p->isDead() || p->isKongcheng()) return false;
                int id = room->askForCardChosen(player, p, "h", objectName());
                room->showCard(p, id);
                hash[p] = Sanguosha->getCard(id);
            }

            if (player->isDead()) return false;
            ServerPlayer *t = room->askForPlayerChosen(player, targets, objectName(), "@yingyu-target");
            targets.removeOne(t);
            const Card *c = hash[targets.first()];
            if (!c) return false;
            room->obtainCard(t, c);
        }
        return false;
    }
};

YongbiCard::YongbiCard()
{
    will_throw = false;
    handling_method = Card::MethodNone;
}

bool YongbiCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && to_select->isMale() && to_select != Self;
}

void YongbiCard::onEffect(CardEffectStruct &effect) const
{
    ServerPlayer *from = effect.from, *to = effect.to;
    Room *room = from->getRoom();

    room->doSuperLightbox(from, "yongbi");
    room->removePlayerMark(from, "@yongbiMark");

    if (from->isKongcheng()) return;

    QList<Card::Suit> suits;
    foreach (const Card *c, from->getHandcards()) {
        Card::Suit suit = c->getSuit();
        if (suits.contains(suit)) continue;
        suits << suit;
    }

    DummyCard *handcards = from->wholeHandCards();
    room->giveCard(from, to, handcards, "yongbi");
    delete handcards;

    room->addPlayerMark(from, "yingyu");

    QList<ServerPlayer *> targets;
    targets << from << to;
    room->sortByActionOrder(targets);

    if (suits.length() >= 3) {
        foreach (ServerPlayer *p, targets) {
            if (p->isDead()) continue;
            room->addPlayerMark(p, "&yongbi_buff2");
        }
    } else if (suits.length() >= 2) {
        foreach (ServerPlayer *p, targets) {
            if (p->isDead()) continue;
            room->addPlayerMark(p, "&yongbi_buff1");
        }
    }
}

class YongbiVS : public ZeroCardViewAsSkill
{
public:
    YongbiVS() : ZeroCardViewAsSkill("yongbi")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->isKongcheng() && player->getMark("@yongbiMark") > 0;
    }

    const Card *viewAs() const
    {
        return new YongbiCard;
    }
};

class Yongbi : public TriggerSkill
{
public:
    Yongbi() : TriggerSkill("yongbi")
    {
        events << DamageInflicted;
        view_as_skill = new YongbiVS;
        frequency = Limited;
        limit_mark = "@yongbiMark";
        waked_skills = "#yongbi";
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive() && target->getMark("&yongbi_buff2") > 0;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (damage.damage <= 1) return false;
        int mark = player->getMark("&yongbi_buff2");

        LogMessage log;
        log.type = "#YongbiBuff";
        log.from = player;
        log.arg = objectName();
        log.arg2 = QString::number(mark);
        room->sendLog(log);

        damage.damage -= mark;
        data = QVariant::fromValue(damage);
        if (damage.damage <= 0)
            return true;
        return false;
    }
};

class YongbiKeep : public MaxCardsSkill
{
public:
    YongbiKeep() : MaxCardsSkill("#yongbi")
    {
        frequency = Limited;
    }

    int getExtra(const Player *target) const
    {
        return target->getMark("&yongbi_buff1") * 2 + target->getMark("&yongbi_buff2") * 2;
    }
};

TenyearShuheCard::TenyearShuheCard()
{
    will_throw = false;
    target_fixed = true;
    handling_method = Card::MethodNone;
}

void TenyearShuheCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    room->showCard(source, subcards);
    int number = Sanguosha->getCard(subcards.first())->getNumber();

    QList<CardsMoveStruct> moves;
    foreach(ServerPlayer *p, room->getAllPlayers(source)) {
        foreach (const Card *c, p->getCards("ej")) {
            if (c->getNumber() == number) {
                CardsMoveStruct move(c->getEffectiveId(), source, Player::PlaceHand,
                    CardMoveReason(CardMoveReason::S_REASON_EXTRACTION, source->objectName()));
                moves << move;
            }
        }
    }

    if (!moves.isEmpty())
        room->moveCardsAtomic(moves, true);
    else {
        room->fillAG(subcards, source);
        ServerPlayer *t = room->askForPlayerChosen(source, room->getOtherPlayers(source), "tenyearshuhe", "@tenyearshuhe-give");
        room->clearAG(source);
        room->giveCard(source, t, this, "tenyearshuhe", true);
        if (source->isAlive() && source->getMark("&tenyearliehou_buff") < 5) {
            if (source->getMark("&tenyearliehou_buff") == 0)
                room->addPlayerMark(source, "&tenyearliehou_buff", 2);
            else
                room->addPlayerMark(source, "&tenyearliehou_buff");
			source->setSkillDescriptionSwap("tenyearliehou","%arg1",QString::number(source->getMark("&tenyearliehou_buff")));
            room->changeTranslation(source, "tenyearliehou", 1);
        }
    }
}

class TenyearShuhe : public OneCardViewAsSkill
{
public:
    TenyearShuhe() : OneCardViewAsSkill("tenyearshuhe")
    {
       filter_pattern = ".|.|.|hand";
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("TenyearShuheCard");
    }

    const Card *viewAs(const Card *originalCard) const
    {
        TenyearShuheCard *card = new TenyearShuheCard;
        card->addSubcard(originalCard);
        return card;
    }
};

class TenyearLiehou : public TriggerSkill
{
public:
    TenyearLiehou() : TriggerSkill("tenyearliehou")
    {
        events << DrawNCards << AfterDrawNCards;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DrawStruct draw = data.value<DrawStruct>();
		if(draw.reason!="draw_phase") return false;
		if(event==DrawNCards){
			if(!player->hasSkill(this)) return false;
			room->sendCompulsoryTriggerLog(player, this);
			int extra = qMax(1, player->getMark("&tenyearliehou_buff"));
			room->setPlayerMark(player, "tenyearliehou", extra);
			draw.num += extra;
			data.setValue(draw);
		}else{
			int extra = player->getMark("tenyearliehou");
			if(extra<1) return false;
			if (room->askForDiscard(player, "tenyearliehou", extra, extra, true, true, "@tenyearliehou-discard:" + QString::number(extra))) return false;
			room->loseHp(HpLostStruct(player, 1, "tenyearliehou", player));
		}
        return false;
    }
};

class Lianzhou : public PhaseChangeSkill
{
public:
    Lianzhou() : PhaseChangeSkill("lianzhou")
    {
        frequency = Compulsory;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Start) return false;
        room->sendCompulsoryTriggerLog(player, this);
        room->setPlayerChained(player, true);

        int hp = player->getHp();
        QList<ServerPlayer *> players;
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->getHp() == hp)
                players << p;
        }
        if (players.isEmpty()) return false;

        QList<ServerPlayer *> targets = room->askForPlayersChosen(player, players, objectName(), 0, 9999, "@lianzhou-target");
        if (targets.isEmpty()) return false;

        foreach (ServerPlayer *p, targets)
            room->doAnimate(1, player->objectName(), p->objectName());
        foreach (ServerPlayer *p, targets) {
            if (p->isDead()) continue;
            room->setPlayerChained(p, true);
        }
        return false;
    }
};

class Jinglan : public TriggerSkill
{
public:
    Jinglan() : TriggerSkill("jinglan")
    {
        events << Damage;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        int hp = player->getHp(), hand = player->getHandcardNum();
        if (hand > hp) {
            if (!player->canDiscard(player, "h")) return false;
            room->sendCompulsoryTriggerLog(player, this);
            room->askForDiscard(player, objectName(), 3, 3);
        } else if (hand == hp) {
            if (!player->canDiscard(player, "h")) return false;
            room->sendCompulsoryTriggerLog(player, this);
            room->askForDiscard(player, objectName(), 1, 1);
            room->recover(player, RecoverStruct("jinglan", player));
        } else {
            room->sendCompulsoryTriggerLog(player, this);
            room->damage(DamageStruct(objectName(), NULL, player, 1, DamageStruct::Fire));
            player->drawCards(4, objectName());
        }
        return false;
    }
};

class TenyearXizhen : public PhaseChangeSkill
{
public:
    TenyearXizhen() : PhaseChangeSkill("tenyearxizhen")
    {
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Play) return false;
        ServerPlayer *t = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@tenyearxizhen-target", true, true);
        if (!t) return false;
        player->peiyin(this);

        QStringList choices;

        Slash *slash = new Slash(Card::NoSuit, 0);
        slash->setSkillName("_tenyearxizhen");
        slash->deleteLater();
        if (player->canSlash(t, slash, false))
            choices << "slash=" + t->objectName();
        Duel *duel = new Duel(Card::NoSuit, 0);
        duel->setSkillName("_tenyearxizhen");
        duel->deleteLater();
        if (player->canUse(duel, t, true))
            choices << "duel=" + t->objectName();

        if (choices.isEmpty()) return false;

        QString choice = room->askForChoice(player, objectName(), choices.join("+"), QVariant::fromValue(t));

        QString name = choice.split("=").first();
        Card *c = Sanguosha->cloneCard(name);
        c->deleteLater();
        c->setSkillName("_tenyearxizhen");
        room->useCard(CardUseStruct(c, player, t));

        if (player->isAlive()) {
            room->addPlayerMark(player, "tenyearxizhen_from-PlayClear");
            QStringList target_names = player->tag["TenyearXizhenTargets"].toStringList();
            target_names << t->objectName();
            player->tag["TenyearXizhenTargets"] = target_names;
        }
        return false;
    }
};

class TenyearXizhenEffect : public TriggerSkill
{
public:
    TenyearXizhenEffect() : TriggerSkill("#tenyearxizhen")
    {
        events << CardUsed << CardResponded << EventPhaseEnd;
    }

    int getPriority(TriggerEvent triggerEvent) const
    {
        if (triggerEvent == EventPhaseEnd)
            return 0;
        return TriggerSkill::getPriority(triggerEvent);
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseEnd) {
            if (player->getPhase() != Player::Play) return false;
            player->tag.remove("TenyearXizhenTargets");
        } else {
            const Card *card = NULL, *tocard = NULL;
            ServerPlayer *who;
            if (event == CardUsed) {
                CardUseStruct use = data.value<CardUseStruct>();
                card = use.card;
                tocard = use.whocard;
                who = use.who;
            } else {
                CardResponseStruct res = data.value<CardResponseStruct>();
                if (res.m_isRetrial) return false;  //不加改判会崩，不知为啥
                card = res.m_card;
                tocard = res.m_toCard;
                who = res.m_who;
            }
            if (card == NULL || tocard == NULL || card->isKindOf("SkillCard") || tocard->isKindOf("SkillCard")) return false;
            if (!who || who->isDead() || who->getMark("tenyearxizhen_from-PlayClear") <= 0) return false;

            QStringList target_names = who->tag["TenyearXizhenTargets"].toStringList();
            QList<ServerPlayer *> targets;
            foreach (QString name, target_names) {
                ServerPlayer *p = room->findChild<ServerPlayer *>(name);
                if (!p) continue;
                targets << p;
            }
            if (targets.isEmpty()) return false;
            room->sortByActionOrder(targets);
            foreach (ServerPlayer *p, targets) {
                //if (who->isDead()) return false;
                room->sendCompulsoryTriggerLog(who, "tenyearxizhen", true, true);
                int num = 1;
                if (p->isAlive() && p->getHp() == p->getMaxHp())
                    num = 2;
                who->drawCards(num, "tenyearxizhen");
                room->recover(p, RecoverStruct("tenyearxizhen", who));
            }
        }
        return false;
    }
};

class Wangzu : public TriggerSkill
{
public:
    Wangzu() : TriggerSkill("wangzu")
    {
        events << DamageInflicted;
    }

    int getFriends(ServerPlayer *player) const
    {
        Room *room = player->getRoom();
        int fri = 0;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->isYourFriend(player))
                fri++;
        }
        return fri;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!room->hasCurrent() || player->getMark("wangzuUsed-Clear") > 0 || !player->canDiscard(player, "h")) return false;
        DamageStruct damage = data.value<DamageStruct>();
        if (!damage.from || damage.from == player) return false;

        bool most = true;
        int fri = getFriends(player);
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (getFriends(p) > fri) {
                most = false;
                break;
            }
        }

        bool invoke = false;
        QString number = QString::number(damage.damage);
        player->tag["WangzuDamage"] = data;

        if (most)
            invoke = room->askForCard(player, ".|.|.|hand", "@wangzu-discard:" + number, data, objectName());
        else
            invoke = player->askForSkillInvoke(this, "wangzu:" + number);

        player->tag.remove("WangzuDamage");
        if (!invoke) return false;

        room->addPlayerMark(player, "wangzuUsed-Clear");
        player->peiyin(this);

        if (!most) {
            QList<int> ids;
            foreach (int id, player->handCards()) {
                if (player->canDiscard(player, id))
                    ids << id;
            }
            if (ids.isEmpty()) return false;
            int id = ids.at(qrand() % ids.length());
            room->throwCard(id, objectName(), player);
        }

        damage.damage--;
        data = QVariant::fromValue(damage);
        if (damage.damage <= 0)
            return true;
        return false;
    }
};

YingruiCard::YingruiCard()
{
    will_throw = false;
    handling_method = Card::MethodNone;
}

bool YingruiCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && Self->inMyAttackRange(to_select) && to_select != Self;
}

void YingruiCard::onEffect(CardEffectStruct &effect) const
{
    ServerPlayer *from = effect.from, *to = effect.to;
    Room *room = from->getRoom();

    room->giveCard(from, to, this, "yingrui");

    if (to->isDead()) return;

    if (from->isDead())
        room->damage(DamageStruct("yingrui", NULL, to));
    else {
        const Card *card = room->askForExchange(to, "yingrui", 99999, 2, true, "@yingrui-give:" + from->objectName(), true, "EquipCard");
        if (card) {
           room->giveCard(to, from, card, "yingrui", true);
        } else
            room->damage(DamageStruct("yingrui", from->isAlive() ? from : NULL, to));
    }
}

class Yingrui : public OneCardViewAsSkill
{
public:
    Yingrui() : OneCardViewAsSkill("yingrui")
    {
        filter_pattern = ".";
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("YingruiCard");
    }

    const Card *viewAs(const Card *c) const
    {
        YingruiCard *card = new YingruiCard();
        card->addSubcard(c);
        return card;
    }
};

class Fuyuan : public TriggerSkill
{
public:
    Fuyuan() : TriggerSkill("fuyuan")
    {
        events << TargetConfirmed;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!room->hasCurrent()) return false;
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.card->isKindOf("SkillCard")) return false;
        if (!use.to.contains(player)) return false;

        if (use.card->isRed())
            room->addPlayerMark(player, "fuyuan_red-Clear", 1);

        int n = 0;
        if (use.card->isRed() && use.card->isKindOf("Slash"))
            n++;

        if (use.card->isKindOf("Slash") && player->getMark("fuyuan_red-Clear") == n) {
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (player->isDead()) return false;
                if (p->isDead() || !p->hasSkill(this)) continue;
                if (!p->askForSkillInvoke(this, player)) continue;
                room->broadcastSkillInvoke(this);
                player->drawCards(1, objectName());
            }
        }
        return false;
    }
};

class TenyearKuanshiEffect : public TriggerSkill
{
public:
    TenyearKuanshiEffect() : TriggerSkill("#tenyearkuanshi-effect")
    {
        events << Damaged;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->isDead()) continue;
            if (damage.to->isDead() || damage.to->getMark("&tenyearkuanshi+#" + p->objectName()) <= 0) continue;
            room->addPlayerMark(damage.to, "tenyearkuanshi_damage-Clear", damage.damage);
            if (damage.to->getMark("tenyearkuanshi_damage-Clear") >= 2) {
                room->setPlayerMark(damage.to, "&tenyearkuanshi+#" + p->objectName(), 0);
                LogMessage log;
                log.type = "#ZhenguEffect";
                log.from = damage.to;
                log.arg = "tenyearkuanshi";
                room->sendLog(log);
                room->notifySkillInvoked(p, "tenyearkuanshi");
                room->broadcastSkillInvoke("tenyearkuanshi");
                room->recover(damage.to, RecoverStruct("tenyearkuanshi", p));
            }
        }
        return false;
    }
};

class TenyearQingren : public PhaseChangeSkill
{
public:
    TenyearQingren() : PhaseChangeSkill("tenyearqingren")
    {
        frequency = Frequent;
        waked_skills = "#tenyearqingren";
    }

    bool onPhaseChange(ServerPlayer *player, Room *) const
    {
        if (player->getPhase() != Player::Finish) return false;
        int mark = player->getMark("tenyearqingren_yizan-Clear");
        if (mark <= 0) return false;
        if (!player->askForSkillInvoke(this, "tenyearqingren:" + QString::number(mark))) return false;
        player->peiyin(this);
        player->drawCards(mark, objectName());
        return false;
    }
};

class TenyearQingrenRecord : public TriggerSkill
{
public:
    TenyearQingrenRecord() : TriggerSkill("#tenyearqingren")
    {
        events << PreCardUsed << PreCardResponded;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        const Card *card = NULL;
        if (event == PreCardResponded)
            card = data.value<CardResponseStruct>().m_card;
        else
            card = data.value<CardUseStruct>().card;
        if (card == NULL || card->isKindOf("SkillCard") || !card->getSkillNames().contains("yizan")) return false;
        room->addPlayerMark(player, "tenyearqingren_yizan-Clear");
        return false;
    }
};

class TenyearLongyuan : public TriggerSkill
{
public:
    TenyearLongyuan() : TriggerSkill("tenyearlongyuan")
    {
        events << EventPhaseChanging;
        frequency = Wake;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target&&target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
        foreach (ServerPlayer *player, room->getAllPlayers()) {
            if (player->isDead() || !player->hasSkill(this) || player->getMark(objectName()) > 0) continue;
            if(player->getMark("&yizan")>2){
				LogMessage log;
				log.type = "#LongyuanWake";
				log.from = player;
				log.arg = QString::number(player->getMark("&yizan"));
				log.arg2 = objectName();
				room->sendLog(log);
			}else if(!player->canWake(objectName()))
				continue;
            player->peiyin(this);
            room->notifySkillInvoked(player, objectName());

            room->doSuperLightbox(player, "tenyearlongyuan");
            room->setPlayerMark(player, "tenyearlongyuan", 1);

            if (room->changeMaxHpForAwakenSkill(player, 0, objectName())) {
                player->drawCards(2, objectName());
                room->recover(player, RecoverStruct(objectName(), player));
                room->setPlayerProperty(player, "yizan_level", 1);
                room->changeTranslation(player, "yizan", 2);
            }
            room->setPlayerMark(player, "&yizan", 0);
        }
        return false;
    }
};

class Yiyong : public TriggerSkill
{
public:
    Yiyong() : TriggerSkill("yiyong")
    {
        events << DamageCaused;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!room->hasCurrent() || player->getMark("yiyongUsed-Clear") > 1) return false;
        DamageStruct damage = data.value<DamageStruct>();
        ServerPlayer *to = damage.to;
        if (player == damage.to || damage.to->isDead() || to->isNude()) return false;
        if (!player->canDiscard(player, "he") || !player->askForSkillInvoke(this, to)) return false;
        player->peiyin(this);
        room->addPlayerMark(player, "yiyongUsed-Clear");

        QStringList cards;
        foreach (int id, player->handCards() + player->getEquipsId()) {
            if (player->canDiscard(player, id))
                cards << QString::number(id);
        }
        if (cards.isEmpty()) return false;

        player->tag["YiyongTarget"] = QVariant::fromValue(to);
        const Card *player_card = room->askForExchange(player, objectName(), 999999, 1, true,
                                 "@yiyong-discard:" + to->objectName(), false, cards.join(","));
        player->tag.remove("YiyongTarget");

        cards.clear();

        foreach (int id, to->handCards() + to->getEquipsId()) {
            if (to->canDiscard(to, id))
                cards << QString::number(id);
        }
        if (cards.isEmpty()) {
            QList<int> handcards = to->handCards();

            JsonArray gongxinArgs;
            gongxinArgs << to->objectName();
            gongxinArgs << false;
            gongxinArgs << JsonUtils::toJsonArray(handcards);

            foreach (int cardId, handcards) {
                WrappedCard *card = Sanguosha->getWrappedCard(cardId);
                if (card->isModified())
                    room->broadcastUpdateCard(room->getOtherPlayers(to), cardId, card);
                else
                    room->broadcastResetCard(room->getOtherPlayers(to), cardId);
            }

            LogMessage log;
            log.type = "$JileiShowAllCards";
            log.from = to;
            foreach(int card_id, handcards)
                Sanguosha->getCard(card_id)->setFlags("visible");
            log.card_str = ListI2S(handcards).join("+");
            room->sendLog(log);

            room->doBroadcastNotify(QSanProtocol::S_COMMAND_SHOW_ALL_CARDS, gongxinArgs);

            QVariant data = ListI2V(handcards);
            room->getThread()->trigger(ShowCards, room, to, data);

            return false;
        }

        to->tag["YiyongTarget"] = QVariant::fromValue(player);
        const Card *to_card = room->askForExchange(to, objectName(), 999999, 1, true,
                                 "@yiyong-discard:" + player->objectName(), false, cards.join(","));
        to->tag.remove("YiyongTarget");

        QList<int> player_to_discard = player_card->getSubcards(), to_to_discard = to_card->getSubcards();

        LogMessage log;
        log.type = "$DiscardCard";
        log.from = player;
        log.card_str = ListI2S(player_to_discard).join("+");
        room->sendLog(log);

        log.from = to;
        log.card_str = ListI2S(to_to_discard).join("+");
        room->sendLog(log);

        QList<CardsMoveStruct> moves;

        CardMoveReason reason1(CardMoveReason::S_REASON_THROW, player->objectName(), objectName(), "");
        CardsMoveStruct move1(player_to_discard, player, NULL, Player::PlaceUnknown, Player::DiscardPile, reason1);
        moves.append(move1);

        CardMoveReason reason2(CardMoveReason::S_REASON_THROW, to->objectName(), objectName(), "");
        CardsMoveStruct move2(to_to_discard, to, NULL, Player::PlaceUnknown, Player::DiscardPile, reason2);
        moves.append(move2);

        room->moveCardsAtomic(moves, true);

        int player_num = 0, to_num = 0;
        foreach (int id, player_to_discard)
            player_num += Sanguosha->getCard(id)->getNumber();
        foreach (int id, to_to_discard)
            to_num += Sanguosha->getCard(id)->getNumber();

        log.type = "#YiyongNum";
        log.from = player;
        log.arg = QString::number(player_num);
        room->sendLog(log);

        log.from = to;
        log.arg = QString::number(to_num);
        room->sendLog(log);

        if (player_num <= to_num)
            player->drawCards(to_to_discard.length(), objectName());
        if (player_num >= to_num) {
            log.type = "#YiyongDamage";
            log.from = player;
            room->sendLog(log);
            ++damage.damage;
            data = QVariant::fromValue(damage);
        }
        return false;
    }
};

class Xingchong : public TriggerSkill
{
public:
    Xingchong() : TriggerSkill("xingchong")
    {
        events << RoundStart << CardsMoveOneTime;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if(event==CardsMoveOneTime){
			CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
			if (move.from != player || !move.from_places.contains(Player::PlaceHand)) return false;
			for (int i = 0; i < move.card_ids.length(); i++) {
				if (move.from_places.at(i) != Player::PlaceHand) continue;
				int id = move.card_ids.at(i);
				if (player->getMark("xingchong_" + QString::number(id) + "_lun") <= 0) continue;
				room->setPlayerMark(player, "xingchong_" + QString::number(id) + "_lun", 0);
				if (player->isDead()) continue;
				room->sendCompulsoryTriggerLog(player, "xingchong");
				player->drawCards(2, "xingchong");
			}
		}else{
			int max = player->getMaxHp();
			if (max <= 0 || !player->askForSkillInvoke(this)) return false;
			player->peiyin(this);
	
			int _max = max + 1;
			QStringList choices;
			for (int i = 0; i < _max; i++)
				choices << "xingchong=" + QString::number(i);
			QString choice = room->askForChoice(player, objectName(), choices.join("+"));
	
			int draw = choice.split("=").last().toInt();
			player->drawCards(draw, objectName());
			if (player->isNude()) return false;
	
			int show = max - draw;
			if (show <= 0) return false;
	
			const Card *ex = room->askForExchange(player, objectName(), show, 1, false, "@xingchong-show:" + QString::number(show), true);
			if (!ex) return false;
	
			QList<int> subcards = ex->getSubcards();
			foreach (int id, subcards)
				room->setPlayerMark(player, "xingchong_" + QString::number(id) + "_lun", 1);
			room->showCard(player, subcards);
		}
        return false;
    }
};

class Liunian : public TriggerSkill
{
public:
    Liunian() : TriggerSkill("liunian")
    {
        events << EventPhaseChanging;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
        int times = room->getTag("SwapPile").toInt();
        if (times > 2) return false;
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->isDead() || !p->hasSkill(this)) continue;
            if (times == 1) {
                if (p->getMark("liunian1-Keep") > 0) continue;
                room->sendCompulsoryTriggerLog(p, this);
                room->setPlayerMark(p, "liunian1-Keep", 1);
                room->gainMaxHp(p, 1, objectName());
            } else if (times == 2) {
                if (p->getMark("liunian2-Keep") > 0) continue;
                room->sendCompulsoryTriggerLog(p, this);
                room->setPlayerMark(p, "liunian2-Keep", 1);
                room->recover(p, RecoverStruct("liunian", p));
                room->addMaxCards(p, 10);
                room->addPlayerMark(p, "&liunian2");
            }
        }
        return false;
    }
};

GuowuCard::GuowuCard()
{
    mute = true;
}

bool GuowuCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.length() < 2 * Self->getMark("guowu_three-PlayClear") && to_select->hasFlag("guowu_canchoose");
}

void GuowuCard::onUse(Room *room, CardUseStruct &card_use) const
{
    foreach (ServerPlayer *p, card_use.to)
        room->setPlayerFlag(p, "guowu_choose");
}

class GuowuVS : public ZeroCardViewAsSkill
{
public:
    GuowuVS() : ZeroCardViewAsSkill("guowu")
    {
    }

    bool isEnabledAtPlay(const Player *) const
    {
        return false;
    }

    bool isEnabledAtResponse(const Player *, const QString &pattern) const
    {
        return pattern.startsWith("@@guowu");
    }

    const Card *viewAs() const
    {
        QString pattern = Sanguosha->currentRoomState()->getCurrentCardUsePattern();
        if (pattern=="@@guowu1")
            return new ExtraCollateralCard;
        return new GuowuCard;
    }
};

class Guowu : public TriggerSkill
{
public:
    Guowu() : TriggerSkill("guowu")
    {
        events << PreCardUsed << EventPhaseStart;
        view_as_skill = new GuowuVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->getPhase() == Player::Play;
    }

    int getTypeNum(ServerPlayer *player) const
    {
        QList<int> type_ids;
        foreach (const Card *c, player->getHandcards()) {
            int id = c->getTypeId();
            if (type_ids.contains(id)) continue;
            type_ids << id;
        }
        return type_ids.length();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if(event==PreCardUsed){
			if (player->getMark("guowu_three-PlayClear")<1) return false;
			CardUseStruct use = data.value<CardUseStruct>();
			if (!use.card->isKindOf("Slash") && !use.card->isNDTrick()) return false;
			QList<ServerPlayer *> extras = room->getCardTargets(player, use.card, use.to);
			if (extras.isEmpty()) return false;
			int mark = 2*player->getMark("guowu_three-PlayClear");
			if (use.card->isKindOf("Collateral")) {
				for (int i = 0; i < mark; i++) {
					extras = room->getCardTargets(player, use.card, use.to);
					if (extras.isEmpty()) break;
					QStringList tos;
					tos << use.card->toString();
					foreach (ServerPlayer *t, use.to)
						tos << t->objectName();
					tos << objectName();
					room->setPlayerProperty(player, "extra_collateral", tos.join("+"));
					if (!room->askForUseCard(player, "@@guowu1", "@guowu1:" + use.card->objectName(), 1)) break;
					ServerPlayer *p = player->tag["ExtraCollateralTarget"].value<ServerPlayer *>();
					player->tag.remove("ExtraCollateralTarget");
					if (p) {
						use.to.append(p);
						room->sortByActionOrder(use.to);
						data = QVariant::fromValue(use);
					}
				}
			} else {
				foreach (ServerPlayer *p, extras)
					room->setPlayerFlag(p, "guowu_canchoose");
				room->askForUseCard(player, "@@guowu2", "@guowu2:" + use.card->objectName() + "::" + QString::number(mark), 2);
				LogMessage log;
				foreach (ServerPlayer *p, extras) {
					room->setPlayerFlag(p, "-guowu_canchoose");
					if (p->hasFlag("guowu_choose")) {
						room->setPlayerFlag(p, "-guowu_choose");
						log.to << p;
					}
				}
				if (log.to.isEmpty()) return false;
				log.type = "#QiaoshuiAdd";
				log.from = player;
				log.card_str = use.card->toString();
				log.arg = "guowu";
				room->sendLog(log);
				use.to << log.to;
				room->sortByActionOrder(use.to);
				data = QVariant::fromValue(use);
			}
		}else{
			if (player->isKongcheng() || !player->hasSkill(this)) return false;
			int n = getTypeNum(player);
			if (!player->askForSkillInvoke("guowu", "guowu:" + QString::number(n))) return false;
			room->broadcastSkillInvoke("guowu");
			room->showAllCards(player);
			n = getTypeNum(player);
			LogMessage log;
			log.type = "#GuoWuType";
			log.from = player;
			log.arg = QString::number(n);
			room->sendLog(log);	
			if (n >= 1) {
				QList<int> slashs;
				foreach (int id, room->getDiscardPile()) {
					if (Sanguosha->getCard(id)->isKindOf("Slash"))
						slashs << id;
				}
				if (!slashs.isEmpty()) {
					int id = slashs.at(qrand() % slashs.length());
					room->obtainCard(player, id);
				}
			}
			if (n >= 2 && player->isAlive())
				room->addPlayerMark(player, "guowu_two-PlayClear");
			if (n >= 3 && player->isAlive())
				room->addPlayerMark(player, "guowu_three-PlayClear");
		}
        return false;
    }
};

class GuowuTargetMod : public TargetModSkill
{
public:
    GuowuTargetMod() : TargetModSkill("#guowu")
    {
        frequency = NotFrequent;
        pattern = ".";
    }

    int getDistanceLimit(const Player *from, const Card *, const Player *) const
    {
        if (from->getMark("guowu_two-PlayClear") > 0)
            return 1000;
        return 0;
    }
};

class Zhuangrong : public TriggerSkill
{
public:
    Zhuangrong() : TriggerSkill("zhuangrong")
    {
        events << EventPhaseChanging;
        frequency = Wake;
        waked_skills = "shenwei,wushuang";
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target&&target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        if(data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
		foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->isDead() || !p->hasSkill(this) || p->getMark(objectName()) > 0) continue;
            if (p->canWake(objectName()) || p->getHandcardNum() == 1 || p->getHp() == 1) {
                room->sendCompulsoryTriggerLog(p, this);
                room->doSuperLightbox(p, "zhuangrong");
                room->setPlayerMark(p, objectName(), 1);

                if (room->changeMaxHpForAwakenSkill(p, -1, objectName())) {
                    int recover = p->getMaxHp() - p->getHp();
                    room->recover(p, RecoverStruct(p, NULL, recover, "zhuangrong"));
                    p->drawCards(p->getMaxHp() - p->getHandcardNum(), objectName());
                    room->handleAcquireDetachSkills(p, "shenwei|wushuang");
                }
            }
        }
        return false;
    }
};

class Fengxiang : public TriggerSkill
{
public:
    Fengxiang() : TriggerSkill("fengxiang")
    {
        events << Damaged << CardsMoveOneTime;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    static bool sortByXi(ServerPlayer *a, ServerPlayer *b)
    {
        return a->getMark("&lyznxi") > b->getMark("&lyznxi");
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == Damaged) {
            if (player->isDead()||!player->hasSkill(this)) return false;
            room->sendCompulsoryTriggerLog(player, this);
			QList<ServerPlayer *> players = room->getAlivePlayers();
            qSort(players.begin(), players.end(), sortByXi);
            int mark1 = players.first()->getMark("&lyznxi"), mark2 = players.at(1)->getMark("&lyznxi");
            if (mark2 != mark1)
                room->recover(players.first(), RecoverStruct("fengxiang", player));
            else
                player->drawCards(1, objectName());
        } else {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
			if(move.to==player&&move.reason.m_reason==CardMoveReason::S_REASON_GIVE
				&&move.to_place==Player::PlaceHand&&move.reason.m_skillName=="zhuning"){
				//QVariantList xi = room->getTag("ZhuningXi").toList();
                int n = 0;
				foreach (int id, player->handCards()) {
					if(move.card_ids.contains(id))
						room->setCardTip(id, "lyznxi");
					if(Sanguosha->getCard(id)->hasTip("lyznxi"))
						n++;
				}
                room->setPlayerMark(player, "&lyznxi", n);

				QList<ServerPlayer *> players = room->getAlivePlayers();
				qSort(players.begin(), players.end(), sortByXi);
				int mark1 = players.first()->getMark("&lyznxi"), mark2 = players.at(1)->getMark("&lyznxi");
				ServerPlayer *mostxi = room->getTag("MostXiPlayer").value<ServerPlayer *>();
				if(mostxi){
					if(mark1>0){
						if(mostxi!=players.first()){
							room->setTag("MostXiPlayer", QVariant::fromValue(players.first()));
							foreach (ServerPlayer *p, room->getAllPlayers()) {
								if (p->isDead() || !p->hasSkill(this)) continue;
								room->sendCompulsoryTriggerLog(p, this);
								p->drawCards(1, objectName());
							}
						}
					}else{
						room->removeTag("MostXiPlayer");
						foreach (ServerPlayer *p, room->getAllPlayers()) {
							if (p->isDead() || !p->hasSkill(this)) continue;
							room->sendCompulsoryTriggerLog(p, this);
							p->drawCards(1, objectName());
						}
					}
				}else if(mark2 != mark1){
					room->setTag("MostXiPlayer", QVariant::fromValue(players.first()));
                    foreach (ServerPlayer *p, room->getAllPlayers()) {
                        if (p->isDead() || !p->hasSkill(this)) continue;
                        room->sendCompulsoryTriggerLog(p, this);
                        p->drawCards(1, objectName());
                    }
				}
			}else if(move.from==player&&move.from_places.contains(Player::PlaceHand)){
                int n = 0;
				foreach (const Card*c, player->getHandcards()) {
					if(c->hasTip("lyznxi"))
						n++;
				}
                room->setPlayerMark(player, "&lyznxi", n);
				QList<ServerPlayer *> players = room->getAlivePlayers();
				qSort(players.begin(), players.end(), sortByXi);
				int mark1 = players.first()->getMark("&lyznxi"), mark2 = players.at(1)->getMark("&lyznxi");
				ServerPlayer *mostxi = room->getTag("MostXiPlayer").value<ServerPlayer *>();
				if(mostxi){
					if(mark1>0){
						if(mostxi!=players.first()){
							room->setTag("MostXiPlayer", QVariant::fromValue(players.first()));
							foreach (ServerPlayer *p, room->getAllPlayers()) {
								if (p->isDead() || !p->hasSkill(this)) continue;
								room->sendCompulsoryTriggerLog(p, this);
								p->drawCards(1, objectName());
							}
						}
					}else{
						room->removeTag("MostXiPlayer");
						foreach (ServerPlayer *p, room->getAllPlayers()) {
							if (p->isDead() || !p->hasSkill(this)) continue;
							room->sendCompulsoryTriggerLog(p, this);
							p->drawCards(1, objectName());
						}
					}
				}else if(mark2 != mark1){
					room->setTag("MostXiPlayer", QVariant::fromValue(players.first()));
                    foreach (ServerPlayer *p, room->getAllPlayers()) {
                        if (p->isDead() || !p->hasSkill(this)) continue;
                        room->sendCompulsoryTriggerLog(p, this);
                        p->drawCards(1, objectName());
                    }
				}
			}
			
            /*if (!move.from_places.contains(Player::PlaceHand) && move.to_place != Player::PlaceHand) return false;

            ServerPlayer *mostxi = room->getTag("MostXiPlayer").value<ServerPlayer *>();
            qSort(players.begin(), players.end(), sortByXi);

            int mark1 = players.first()->getMark("&lyznxi"), mark2 = players.at(1)->getMark("&lyznxi");
            if (mark1 > 0 && mark2 != mark1) {
                room->setTag("MostXiPlayer", QVariant::fromValue(players.first()));
                if (players.first() != mostxi && mostxi) {
                    foreach (ServerPlayer *p, room->getAllPlayers()) {
                        if (p->isDead() || !p->hasSkill(this)) continue;
                        room->sendCompulsoryTriggerLog(p, this);
                        p->drawCards(1, objectName());
                    }
                }
            }
            if (data.toString() != "fengxiang") return false;
            room->sendCompulsoryTriggerLog(player, this);
            player->drawCards(1, objectName());*/
        }
        return false;
    }
};

ZhuningCard::ZhuningCard()
{
    will_throw = false;
    handling_method = Card::MethodNone;
}

void ZhuningCard::onEffect(CardEffectStruct &effect) const
{
    ServerPlayer *from = effect.from, *to = effect.to;
    Room *room = from->getRoom();
    room->giveCard(from, to, this, "zhuning");

    if (from->isDead()) return;
    QList<int> cards = room->getAvailableCardList(from, "basic,trick", "zhuning");
    foreach (int id, cards) {
        const Card *card = Sanguosha->getEngineCard(id);
        if (!card->isKindOf("Slash") && !card->isDamageCard())
            cards.removeOne(id);
    }
    if (cards.isEmpty()) return;

    room->fillAG(cards, from);
    int id = room->askForAG(from, cards, true, "zhuning");
    room->clearAG(from);
    if (id < 0) return;
    room->setPlayerMark(from, "zhuning_id-PlayClear", id + 1);

    room->askForUseCard(from, "@@zhuning", "@zhuning:" + Sanguosha->getEngineCard(id)->objectName(), -1,
		Card::MethodUse, false, NULL, NULL, "zhuning_used_card_" + from->objectName());
}

class ZhuningVS : public ViewAsSkill
{
public:
    ZhuningVS() : ViewAsSkill("zhuning")
    {
    }

    bool viewFilter(const QList<const Card *> &, const Card *) const
    {
        QString pattern = Sanguosha->getCurrentCardUsePattern();
        if (pattern == "@@zhuning")
            return false;
        return true;
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        QString pattern = Sanguosha->getCurrentCardUsePattern();
        if (pattern == "@@zhuning") {
            if (!cards.isEmpty()) return NULL;
            int id = Self->getMark("zhuning_id-PlayClear") - 1;
            if (id < 0) return NULL;
            const Card *card = Sanguosha->getEngineCard(id);
            Card *c = Sanguosha->cloneCard(card->objectName(), Card::NoSuit, 0);
            c->setSkillName("_zhuning");
            return c;
        }

        if (cards.isEmpty()) return NULL;
        ZhuningCard *c = new ZhuningCard;
        c->addSubcards(cards);
        return c;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        if (player->getMark("zhuning_extra-PlayClear") > 0)
            return player->usedTimes("ZhuningCard") < 2;
        return !player->hasUsed("ZhuningCard");
    }

    bool isEnabledAtResponse(const Player *, const QString &pattern) const
    {
        return pattern == "@@zhuning";
    }
};

class Zhuning : public TriggerSkill
{
public:
    Zhuning() : TriggerSkill("zhuning")
    {
        events << DamageDone << CardFinished;
        view_as_skill = new ZhuningVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == CardsMoveOneTime) {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            QVariantList xi = room->getTag("ZhuningXi").toList();

            if (move.from == player && move.from_places.contains(Player::PlaceHand)) {
                foreach (int id, move.card_ids) {
                    if (xi.contains(QVariant(id)))
						xi.removeOne(id);
                }
                room->setTag("ZhuningXi", xi);

                int mark = 0;
                foreach (int id, player->handCards()) {
                    if (xi.contains(QVariant(id)))
						mark++;
                }
                room->setPlayerMark(player, "&lyznxi", mark);

                const TriggerSkill *fengxiang = Sanguosha->getTriggerSkill("fengxiang");  //神杀对CardsMoveOneTimeStruct的处理，导致只能这样做了
                if (fengxiang) {
                    ServerPlayer *mostxi = room->getTag("MostXiPlayer").value<ServerPlayer *>();
                    QList<ServerPlayer *> players = room->getAlivePlayers();
                    qSort(players.begin(), players.end(), Fengxiang::sortByXi);
                    int mark1 = players.first()->getMark("&lyznxi"), mark2 = players.at(1)->getMark("&lyznxi");
                    if (mark1 > 0 && mark2 != mark1) {
                        room->setTag("MostXiPlayer", QVariant::fromValue(players.first()));
                        if (players.first() != mostxi && mostxi) {
                            foreach (ServerPlayer *p, room->getAllPlayers()) {
                                if (p->isDead() || !p->hasSkill("fengxiang")) continue;
                                QVariant _data = "fengxiang";
                                fengxiang->trigger(CardsMoveOneTime, room, p, _data);
                            }
                        }
                    }
                }
            }

            if (move.to != player || move.to_place != Player::PlaceHand || move.reason.m_reason != CardMoveReason::S_REASON_GIVE
				|| move.reason.m_skillName != objectName()) return false;
            foreach (int id, move.card_ids) {
                if (xi.contains(QVariant(id))) continue;
				room->setCardTip(id, "lyznxi");
                xi << id;
            }
            room->setTag("ZhuningXi", xi);

            int mark = 0;
            foreach (int id, player->handCards()) {
                if (xi.contains(QVariant(id)))
					mark++;
            }
            room->setPlayerMark(player, "&lyznxi", mark);

            const TriggerSkill *fengxiang = Sanguosha->getTriggerSkill("fengxiang");
            if (fengxiang) {
                ServerPlayer *mostxi = room->getTag("MostXiPlayer").value<ServerPlayer *>();
                QList<ServerPlayer *> players = room->getAlivePlayers();
                qSort(players.begin(), players.end(), Fengxiang::sortByXi);
                int mark1 = players.first()->getMark("&lyznxi"), mark2 = players.at(1)->getMark("&lyznxi");
                if (mark1 > 0 && mark2 != mark1) {
                    room->setTag("MostXiPlayer", QVariant::fromValue(players.first()));
                    if (players.first() != mostxi && mostxi) {
                        foreach (ServerPlayer *p, room->getAllPlayers()) {
                            if (p->isDead() || !p->hasSkill("fengxiang")) continue;
                            QVariant _data = "fengxiang";
                            fengxiang->trigger(CardsMoveOneTime, room, p, _data);
                        }
                    }
                }
            }
        } else if (event == DamageDone) {
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.card) return false;
            if (damage.card->isKindOf("Slash") || (damage.card->isDamageCard() && damage.card->isNDTrick()))
                room->setCardFlag(damage.card, "zhuning_damaged");
        } else {
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card || use.card->hasFlag("zhuning_damaged")) return false;
            if (use.card->isKindOf("Slash") || (use.card->isDamageCard() && use.card->isNDTrick())) {
                ServerPlayer *user = NULL;
                foreach (QString flag, use.card->getFlags()) {
                    if (!flag.startsWith("zhuning_used_card_")) continue;
                    QString name = flag.split("_").last();
                    user = room->findChild<ServerPlayer *>(name);
                    if (user) break;
                }
                if (user && user->isAlive())
                    room->addPlayerMark(user, "zhuning_extra-PlayClear");
            }
        }
        return false;
    }
};

class ZhengeVS : public ZeroCardViewAsSkill
{
public:
    ZhengeVS() : ZeroCardViewAsSkill("zhenge")
    {
        response_pattern = "@@zhenge!";
    }

    const Card *viewAs() const
    {
        Slash *slash = new Slash(Card::NoSuit, 0);
        slash->setSkillName("_zhenge");
        return slash;
    }
};

class Zhenge : public PhaseChangeSkill
{
public:
    Zhenge() : PhaseChangeSkill("zhenge")
    {
        view_as_skill = new ZhengeVS;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Start) return false;
        ServerPlayer *t = room->askForPlayerChosen(player, room->getAlivePlayers(), objectName(), "@zhenge-invoke", true, true);
        if (!t) return false;
        room->broadcastSkillInvoke(objectName());

        QStringList names = player->property("ZhengeTargets").toStringList();
        if (!names.contains(t->objectName())) {
            names << t->objectName();
            room->setPlayerProperty(player, "ZhengeTargets", names);
        }

        if (t->getMark("&zhenge") < 5) {
            room->addAttackRange(t, 1, false);
            room->addPlayerMark(t, "&zhenge");
        }
        if (t->isDead() || player->isDead()) return false;

        bool can_slash = false;
        Slash *slash = new Slash(Card::NoSuit, 0);
        slash->deleteLater();
        slash->setSkillName("_zhenge");

        foreach (ServerPlayer *p, room->getOtherPlayers(t)) {
            if (!t->inMyAttackRange(p)) return false;
            if (t->canSlash(p, slash))
                can_slash = true;
        }
        if (!can_slash || !player->askForSkillInvoke(this, "zhenge_slash:" + t->objectName(), false)) return false;

        if (room->askForUseCard(t, "@@zhenge!", "@zhenge")) return false;

        QList<ServerPlayer *> tos;
        foreach (ServerPlayer *p, room->getOtherPlayers(t)) {
            if (t->canSlash(p, slash))
                tos << p;
        }
        if (tos.isEmpty()) return false;
        ServerPlayer *to = tos.at(qrand() % tos.length());
        room->useCard(CardUseStruct(slash, t, to));
        return false;
    }
};

class Xinghan : public TriggerSkill
{
public:
    Xinghan() : TriggerSkill("xinghan")
    {
        events << Damage;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *) const
    {
        return true;
    }

    bool isOnlyMostHandcardNumPlayer(ServerPlayer *player) const
    {
        int num = player->getHandcardNum();
        Room *room = player->getRoom();
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->getHandcardNum() >= num)
                return true;
        }
        return false;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (!damage.card || !damage.card->isKindOf("Slash") || !damage.card->hasFlag("xinghan_first_slash")) return false;

        ServerPlayer *user = room->getCardUser(damage.card);
        if (!user) return false;
        QString name = user->objectName();

        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->isDead() || !p->hasSkill(this)) continue;
            QStringList names = p->property("ZhengeTargets").toStringList();
            if (!names.contains(name)) continue;
            room->sendCompulsoryTriggerLog(p, this);
            int x = 1;
            if (isOnlyMostHandcardNumPlayer(p)) //&& user->isAlive()
                x = qMin(5, user->getAttackRange());
            p->drawCards(x, objectName());
        }
        return false;
    }
};

class XinghanRecord : public TriggerSkill
{
public:
    XinghanRecord() : TriggerSkill("#xinghan-record")
    {
        events << PreCardUsed << EventPhaseStart;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == PreCardUsed) {
            if (!room->hasCurrent()) return false;
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->isKindOf("Slash") && !room->getTag("XinghanRecord").toBool()) {
                room->setTag("XinghanRecord", true);
                room->setCardFlag(use.card, "xinghan_first_slash");
            }
        } else {
            if (player->getPhase() != Player::NotActive) return false;
            room->setTag("XinghanRecord", false);
        }
        return false;
    }
};

CuijianCard::CuijianCard()
{
}

bool CuijianCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *) const
{
    return targets.isEmpty() && !to_select->isKongcheng();
}

void CuijianCard::onEffect(CardEffectStruct &effect) const
{
    Room *room = effect.from->getRoom();
    DummyCard *jink = new DummyCard;
    jink->deleteLater();
    foreach (const Card *card, effect.to->getHandcards()) {
        if (card->isKindOf("Jink"))
            jink->addSubcard(card);
    }

    int length = jink->subcardsLength();
    if (length > 0) {
        if (effect.from == effect.to) return;
        if (effect.to->getArmor())
            jink->addSubcard(effect.to->getArmor());
        room->giveCard(effect.to, effect.from, jink, "cuijian", true);

        if (effect.from->isAlive() && effect.to->isAlive()) {
            int give = length;
            if (effect.from->getMark("tongyuan_peach-Keep") > 0)
                give = 1;
            if (give <= 0 || effect.from->isNude()) return;
            const Card *ex = room->askForExchange(effect.from, "cuijian", give, give, true,
                                                  "@cuijian-give:" + effect.to->objectName() + "::" + QString::number(give));
            room->giveCard(effect.from, effect.to, ex, "cuijian");
        }
    } else {
        if (effect.from->isDead()) return;
        if (effect.from->getMark("tongyuan_nullification-Keep") > 0)
            effect.from->drawCards(1, "cuijian");
        else {
            if (!effect.from->canDiscard(effect.from, "h")) return;
            room->askForDiscard(effect.from, "cuijian", 1, 1, false, true);
        }
    }
}

class Cuijian : public ZeroCardViewAsSkill
{
public:
    Cuijian() : ZeroCardViewAsSkill("cuijian")
    {
    }

    const Card *viewAs() const
    {
        return new CuijianCard;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("CuijianCard");
    }
};

class Tongyuan : public TriggerSkill
{
public:
    Tongyuan() : TriggerSkill("tongyuan")
    {
        events << CardFinished;
        frequency = Compulsory;
    }

    void sendLog(ServerPlayer *player) const
    {
        if (!player->hasSkill("cuijian", true)) return;
        Room *room = player->getRoom();
        LogMessage log;
        log.type = "#TongyuanChangeTranslation";
        log.arg = objectName();
        log.arg2 = "cuijian";
        log.from = player;
        room->sendLog(log);
        room->notifySkillInvoked(player, objectName());
        room->broadcastSkillInvoke(this);
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->hasFlag("CurrentPlayer")) return false;
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.card->isKindOf("Peach")) {
            if (player->getMark("tongyuan_peach-Keep") <= 0) {
                sendLog(player);
                room->addPlayerMark(player, "tongyuan_peach-Keep");
                int num = player->getMark("tongyuan_nullification-Keep") > 0 ? 3 : 2;
                room->changeTranslation(player, "cuijian", num);
                room->changeTranslation(player, "tongyuan", num);
                if (num == 3)
                    room->setPlayerMark(player, "&tongyuan-Keep", 1);
            }
        } else if (use.card->isKindOf("Nullification")) {
            if (player->getMark("tongyuan_nullification-Keep") <= 0) {
                sendLog(player);
                room->addPlayerMark(player, "tongyuan_nullification-Keep");
                int num = player->getMark("tongyuan_peach-Keep") > 0 ? 3 : 1;
                room->changeTranslation(player, "cuijian", num);
                room->changeTranslation(player, "tongyuan", num);
                if (num == 3)
                    room->setPlayerMark(player, "&tongyuan-Keep", 1);
            }
        }
        return false;
    }
};

class TongyuanEffect : public TriggerSkill
{
public:
    TongyuanEffect() : TriggerSkill("#tongyuan")
    {
        events << CardUsed << PreHpRecover;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    void sendLog(ServerPlayer *player, const QString &name) const
    {
        Room *room = player->getRoom();
        LogMessage log;
        log.type = "#Tongyuan" + name;
        log.arg = "tongyuan";
        log.arg2 = name;
        log.from = player;
        room->sendLog(log);
        room->notifySkillInvoked(player, "tongyuan");
        room->broadcastSkillInvoke("tongyuan");
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == CardUsed) {
            if (player->getMark("&tongyuan-Keep") <= 0) return false;
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->isKindOf("Nullification")) {
                sendLog(player, "nullification");
                use.no_offset_list << "_ALL_TARGETS";
                data = QVariant::fromValue(use);
            } else if (use.card->isKindOf("Peach")) {
                sendLog(player, "peach");
                room->setCardFlag(use.card, "tongyuan_peach");
            }
        } else {
            RecoverStruct rec = data.value<RecoverStruct>();
            if (!rec.card || !rec.card->isKindOf("Peach") || !rec.card->hasFlag("tongyuan_peach")) return false;
            room->setCardFlag(rec.card, "-tongyuan_peach");
            ++rec.recover;
            data = QVariant::fromValue(rec);
        }
        return false;
    }
};

SecondCuijianCard::SecondCuijianCard()
{
}

bool SecondCuijianCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *) const
{
    return targets.isEmpty() && !to_select->isKongcheng();
}

void SecondCuijianCard::onEffect(CardEffectStruct &effect) const
{
    Room *room = effect.from->getRoom();
    DummyCard *get = new DummyCard;
    get->deleteLater();
    bool jink = false;
    foreach (const Card *card, effect.to->getCards("he")) {
        if (card->isKindOf("Jink"))
            jink = true;
        if (card->isKindOf("Jink") || card->isKindOf("Armor"))
            get->addSubcard(card);
    }

    if (!jink) {
        if (effect.from->getMark("secondtongyuan_redtrick-Keep") > 0)
            effect.from->drawCards(2, "secondcuijian");
        return;
    }

    int length = get->subcardsLength();
    if (length > 0) {
        if (effect.from == effect.to) return;
        room->giveCard(effect.to, effect.from, get, "secondcuijian", true);
        if (effect.from->isAlive() && effect.to->isAlive()) {
            int give = length;
            if (effect.from->getMark("secondtongyuan_redbasic-Keep") > 0)
                give = 0;
            if (give <= 0 || effect.from->isNude()) return;
            const Card *ex = room->askForExchange(effect.from, "secondcuijian", give, give, true,
                                                  "@cuijian-give:" + effect.to->objectName() + "::" + QString::number(give));
            room->giveCard(effect.from, effect.to, ex, "secondcuijian");
        }
    }
}

class SecondCuijian : public ZeroCardViewAsSkill
{
public:
    SecondCuijian() : ZeroCardViewAsSkill("secondcuijian")
    {
    }

    const Card *viewAs() const
    {
        return new SecondCuijianCard;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("SecondCuijianCard");
    }
};

class SecondTongyuan : public TriggerSkill
{
public:
    SecondTongyuan() : TriggerSkill("secondtongyuan")
    {
        events << CardFinished << CardResponded;
        frequency = Compulsory;
    }

    void sendLog(ServerPlayer *player) const
    {
        if (!player->hasSkill("secondcuijian", true)) return;
        Room *room = player->getRoom();
        LogMessage log;
        log.type = "#TongyuanChangeTranslation";
        log.arg = objectName();
        log.arg2 = "secondcuijian";
        log.from = player;
        room->sendLog(log);
        room->notifySkillInvoked(player, objectName());
        room->broadcastSkillInvoke(this);
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == CardFinished) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card->isRed()) return false;
            if (use.card->isKindOf("TrickCard")) {
                if (player->getMark("secondtongyuan_redtrick-Keep") <= 0) {
                    sendLog(player);
                    room->addPlayerMark(player, "secondtongyuan_redtrick-Keep");
                    int num = player->getMark("secondtongyuan_redbasic-Keep") > 0 ? 3 : 1;
                    room->changeTranslation(player, "secondcuijian", num);
                    room->changeTranslation(player, "secondtongyuan", num);
                    if (num == 3)
                        room->setPlayerMark(player, "&secondtongyuan-Keep", 1);
                }
            } else if (use.card->isKindOf("BasicCard")) {
                if (player->getMark("secondtongyuan_redbasic-Keep") <= 0) {
                    sendLog(player);
                    room->addPlayerMark(player, "secondtongyuan_redbasic-Keep");
                    int num = player->getMark("secondtongyuan_redtrick-Keep") > 0 ? 3 : 2;
                    room->changeTranslation(player, "secondcuijian", num);
                    room->changeTranslation(player, "secondtongyuan", num);
                    if (num == 3)
                        room->setPlayerMark(player, "&secondtongyuan-Keep", 1);
                }
            }
        } else {
            CardResponseStruct res = data.value<CardResponseStruct>();
            if (res.m_isUse || !res.m_card->isRed() || !res.m_card->isKindOf("BasicCard")) return false;
            if (player->getMark("secondtongyuan_redbasic-Keep") <= 0) {
                sendLog(player);
                room->addPlayerMark(player, "secondtongyuan_redbasic-Keep");
                int num = player->getMark("secondtongyuan_redtrick-Keep") > 0 ? 3 : 2;
                room->changeTranslation(player, "secondcuijian", num);
                room->changeTranslation(player, "secondtongyuan", num);
                if (num == 3)
                    room->setPlayerMark(player, "&secondtongyuan-Keep", 1);
            }
        }
        return false;
    }
};

class SecondTongyuanEffect : public TriggerSkill
{
public:
    SecondTongyuanEffect() : TriggerSkill("#secondtongyuan")
    {
        events << CardUsed << PreCardUsed;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive() && target->getMark("&secondtongyuan-Keep") > 0;
    }

    void sendLog(ServerPlayer *player, const QString &name) const
    {
        Room *room = player->getRoom();
        LogMessage log;
        log.type = "#SecondTongyuanredtrick";
        log.arg = "secondtongyuan";
        log.arg2 = name;
        log.from = player;
        room->sendLog(log);
        room->notifySkillInvoked(player, "secondtongyuan");
        room->broadcastSkillInvoke("secondtongyuan");
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (event == CardUsed) {
            if (use.card->isRed() && use.card->isNDTrick()) {
                sendLog(player, use.card->objectName());
                use.no_respond_list << "_ALL_TARGETS";
                data = QVariant::fromValue(use);
            }
        } else {
            if (use.card->isRed() && use.card->isKindOf("BasicCard")) {
                QList<ServerPlayer *> targets = room->getCardTargets(player, use.card, use.to);
                if (targets.isEmpty()) return false;
                player->tag["SecondTongyuanData"] = data;
                ServerPlayer *t = room->askForPlayerChosen(player, targets, "secondtongyuan", "@secondtongyuan-add:" + use.card->objectName(), true);
                player->tag.remove("SecondTongyuanData");
                if (!t) return false;
                LogMessage log;
                log.type = "#QiaoshuiAdd";
                log.from = player;
                log.to << t;
                log.card_str = use.card->toString();
                log.arg = "secondtongyuan";
                room->sendLog(log);
                room->broadcastSkillInvoke("secondtongyuan");
                room->notifySkillInvoked(player, "secondtongyuan");
                use.to << t;
                room->sortByActionOrder(use.to);
                data = QVariant::fromValue(use);
            }
        }
        return false;
    }
};

class TenyearXiecui : public TriggerSkill
{
public:
    TenyearXiecui() : TriggerSkill("tenyearxiecui")
    {
        events << DamageCaused;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (!damage.from || damage.from->isDead() || damage.from->getPhase() == Player::NotActive ||
                !damage.card || damage.card->isKindOf("SkillCard")) return false;
        room->addPlayerMark(player, "tenyearxiecui_damage-Clear");

        if (player->getMark("tenyearxiecui_damage-Clear") != 1) return false;

        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (player->isDead()) return false;
            if (p->isDead() || !p->hasSkill(this)) continue;

            damage = data.value<DamageStruct>();
            p->tag["TenyearXiecuiDamage"] = data;

            QString prompt;
            if (damage.to)
                prompt = QString("tenyearxiecui:%1:%2:%3").arg(player->objectName()).arg(damage.to->objectName()).arg(damage.damage + 1);
            else
                prompt = QString("tenyearxiecui:%1::%2").arg(player->objectName()).arg(damage.damage + 1);
            bool invoke = p->askForSkillInvoke(this, prompt);

            p->tag.remove("TenyearXiecuiDamage");

            if (!invoke) continue;
            p->peiyin(this);

            ++damage.damage;
            data = QVariant::fromValue(damage);

            if (player->isAlive() && player->getKingdom() == "wu") {
                if (room->CardInTable(damage.card))
                    room->obtainCard(player, damage.card);
                room->addMaxCards(player, 1);
                room->addPlayerMark(player, "&tenyearxiecui_add-Clear");
            }
        }
        return false;
    }
};

class TenyearYouxu : public TriggerSkill
{
public:
    TenyearYouxu() : TriggerSkill("tenyearyouxu")
    {
        events << EventPhaseChanging;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive() && !target->isKongcheng() && target->getHandcardNum() > target->getHp();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;

        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (player->isDead() || player->isKongcheng() || player->getHandcardNum() <= player->getHp()) return false;
            if (p->isDead() || !p->hasSkill(this)) continue;

            if (!p->askForSkillInvoke(this, player)) continue;
            p->peiyin(this);

            int id = room->askForCardChosen(p, player, "h", objectName());
            room->showCard(player, id);

            QList<ServerPlayer *> targets = room->getOtherPlayers(p);
            if (targets.contains(player))
                targets.removeOne(player);
            if (targets.isEmpty()) continue;

            room->fillAG(QList<int>() << id, p);
            ServerPlayer *t = room->askForPlayerChosen(p, targets, objectName(), "@tenyearyouxu-give");
            room->clearAG(p);

            room->giveCard(p, t, Sanguosha->getCard(id), objectName(), true);

            if (t->isAlive() && t->isLowestHpPlayer())
                room->recover(t, RecoverStruct("tenyearyouxu", p));
        }
        return false;
    }
};

class Tongli : public TriggerSkill
{
public:
    Tongli() : TriggerSkill("tongli")
    {
        events << TargetSpecified << CardFinished;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if(event==TargetSpecified){
			CardUseStruct use = data.value<CardUseStruct>();
			if (use.card->getTypeId()>0&&!use.card->hasFlag("tongliUse")
				&&player->getPhase()==Player::Play&&player->hasSkill(this)){
				QList<Card::Suit> suits;
				foreach (const Card *c, player->getHandcards()) {
					Card::Suit suit = c->getSuit();
					if (suits.contains(suit)) continue;
					suits << suit;
				}
				int num = player->getMark("jingce");
				if (num != suits.length()) return false;
				QString prompt = QString("tongli:%1::%2").arg(use.card->objectName()).arg(num);
				if (!player->askForSkillInvoke(this, prompt)) return false;
				player->peiyin(this);
				LogMessage log;
				log.type = "#TongliTimes";
				log.card_str = use.card->toString();
				log.arg = QString::number(num);
				log.to = use.to;
				room->sendLog(log);
				if (use.card->isKindOf("EquipCard") || use.card->isKindOf("DelayedTrick")) return false;
				player->setMark("tongliUse",num);
				player->tag["tongliUse"] = data;
			}
		}else{
			int num = player->getMark("tongliUse");
			CardUseStruct use = data.value<CardUseStruct>();
			CardUseStruct use2 = player->tag["tongliUse"].value<CardUseStruct>();
			if(num>0&&use.card==use2.card){
				player->setMark("tongliUse",0);
				room->setCardFlag(use2.card,"tongliUse");
				use2.m_addHistory = false;
				for (int i = 0; i < num; i++){
					use2.card->onUse(room,use2);
					foreach (ServerPlayer *p, use2.to) {
						if(p->isDead()) return false;
					}
				}
			}
		}
        return false;
    }
};

class Shezang : public TriggerSkill
{
public:
    Shezang() : TriggerSkill("shezang")
    {
        events << Dying;
        frequency = Frequent;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->getMark("shezang_used_lun") > 0) return false;
        DyingStruct dying = data.value<DyingStruct>();
        if (dying.who == player || player->hasFlag("CurrentPlayer")) {
            if (!player->askForSkillInvoke(this)) return false;
            player->peiyin(this);
            room->addPlayerMark(player, "shezang_used_lun");

            QList<int> heart, diamond, club, spade, other, ids, draw = room->getDrawPile();
            foreach (int id, draw) {
                Card::Suit suit = Sanguosha->getCard(id)->getSuit();
                if (suit == Card::Heart)
                   heart << id;
                else if (suit == Card::Diamond)
                    diamond << id;
                else if (suit == Card::Spade)
                    spade << id;
                else if (suit == Card::Club)
                    club << id;
                else
                    other << id;
            }

            if (!heart.isEmpty()) {
                int id = heart.at(qrand() % heart.length());
                ids << id;
            }
            if (!diamond.isEmpty()) {
                int id = diamond.at(qrand() % diamond.length());
                ids << id;
            }
            if (!club.isEmpty()) {
                int id = club.at(qrand() % club.length());
                ids << id;
            }
            if (!spade.isEmpty()) {
                int id = spade.at(qrand() % spade.length());
                ids << id;
            }
            if (!other.isEmpty()) {
                int id = other.at(qrand() % other.length());
                ids << id;
            }
            if (ids.isEmpty()) return false;

            DummyCard get(ids);
            room->obtainCard(player, &get);
        }
        return false;
    }
};

FupingCard::FupingCard()
{
    mute = true;
    will_throw = false;
    handling_method = Card::MethodNone;
}

bool FupingCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
        Card *card = Sanguosha->cloneCard(user_string.split("+").first());
        if (card){
			card->setCanRecast(false);
            card->deleteLater();
			return card->targetFilter(targets, to_select, Self);
		}
    } else if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE) {
        return false;
    }

    const Card *_card = Self->tag.value("fuping").value<const Card *>();
    if (_card == NULL)
        return false;

    Card *card = Sanguosha->cloneCard(_card);
    card->setCanRecast(false);
    card->deleteLater();
    return card->targetFilter(targets, to_select, Self);
}

bool FupingCard::targetFixed() const
{
    if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
        Card *card = Sanguosha->cloneCard(user_string.split("+").first());
        if (card){
			card->setCanRecast(false);
            card->deleteLater();
			return card->targetFixed();
		}
    } else if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE) {
        return true;
    }

    const Card *_card = Self->tag.value("fuping").value<const Card *>();
    if (_card == NULL)
        return false;

    Card *card = Sanguosha->cloneCard(_card);
    card->setCanRecast(false);
    card->deleteLater();
    return card && card->targetFixed();
}

bool FupingCard::targetsFeasible(const QList<const Player *> &targets, const Player *Self) const
{
    if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
        Card *card = Sanguosha->cloneCard(user_string.split("+").first());
        if (card){
			card->setCanRecast(false);
            card->deleteLater();
			return card->targetsFeasible(targets, Self);
		}
    } else if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE) {
        return true;
    }

    const Card *_card = Self->tag.value("fuping").value<const Card *>();
    if (_card == NULL)
        return false;

    Card *card = Sanguosha->cloneCard(_card);
    card->setCanRecast(false);
    card->deleteLater();
    return card && card->targetsFeasible(targets, Self);
}

const Card *FupingCard::validate(CardUseStruct &card_use) const
{
    ServerPlayer *source = card_use.from;
    Room *room = source->getRoom();

    QString record = source->property("SkillDescriptionRecord_fuping").toString();
    QStringList records = record.isEmpty() ? QStringList() : record.split("+");
    if (records.isEmpty()) return NULL;

    QString to_fuping;

    if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
        QStringList to_fupings;
        QList<const Card *> cards = Sanguosha->findChildren<const Card *>();

        foreach (QString str, user_string.split(",")) {
            QStringList strs = str.split("+");
            foreach (QString strr, strs) {
                if (strr == "slash" || strr == "Slash") {
                    foreach (QString rec, records) {
                        if (rec.isEmpty()) continue;
                        Card *c = Sanguosha->cloneCard(rec);
                        if (!c) continue;
                        c->deleteLater();
                        if (c->isKindOf("Slash")) {
                            to_fupings << rec;
                            break;
                        }
                    }
                } else {
                    QString name;
                    foreach (const Card *c, cards) {
                        if (c->objectName() == strr || c->getClassName() == strr) {
                            name = c->objectName();
                            break;
                        }
                    }
                    if (name.isEmpty() || !records.contains(name)) continue;
                    to_fupings << name;
                }
            }
        }

        if (!to_fupings.isEmpty())
            to_fuping = room->askForChoice(source, "fuping_card", to_fupings.join("+"));
    } else
        to_fuping = user_string;

    if (to_fuping.isEmpty()) return NULL;

    Card *c = Sanguosha->cloneCard(to_fuping, Card::SuitToBeDecided, -1);
    if (!c) return NULL;
    c->addSubcards(subcards);
    c->setSkillName("fuping");
    if (source->isLocked(c) || source->getMark("fuping_guhuo_remove_" + c->objectName() + "-Clear") > 0) return NULL;
    room->addPlayerMark(source, "fuping_guhuo_remove_" + c->objectName() + "-Clear");
	c->deleteLater();
    return c;
}

const Card *FupingCard::validateInResponse(ServerPlayer *source) const
{
    Room *room = source->getRoom();
    QStringList to_fupings;
    QString to_fuping;
    QList<const Card *> cards = Sanguosha->findChildren<const Card *>();
    QString record = source->property("SkillDescriptionRecord_fuping").toString();
    QStringList records = record.isEmpty() ? QStringList() : record.split("+");

    foreach (QString str, user_string.split(",")) {
        QStringList strs = str.split("+");
        foreach (QString strr, strs) {
            if (strr == "slash" || strr == "Slash") {
                foreach (QString rec, records) {
                    if (rec.isEmpty()) continue;
                    Card *c = Sanguosha->cloneCard(rec);
                    if (!c) continue;
                    c->deleteLater();
                    if (c->isKindOf("Slash")) {
                        to_fupings << rec;
                        break;
                    }
                }
            } else {
                QString name;
                foreach (const Card *c, cards) {
                    if (c->objectName() == strr || c->getClassName() == strr) {
                        name = c->objectName();
                        break;
                    }
                }
                if (name.isEmpty() || !records.contains(name)) continue;
                to_fupings << name;
            }
        }
    }

    if (!to_fupings.isEmpty())
        to_fuping = room->askForChoice(source, "fuping_card", to_fupings.join("+"));

    if (to_fuping.isEmpty()) return NULL;

    Card *c = Sanguosha->cloneCard(to_fuping, Card::SuitToBeDecided, -1);
    if (!c) return NULL;
    c->addSubcards(subcards);
    c->setSkillName("fuping");
    Card::HandlingMethod method = Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE ?
                Card::MethodResponse : Card::MethodUse;
    if (source->isCardLimited(c, method) || source->getMark("fuping_guhuo_remove_" + c->objectName() + "-Clear") > 0) return NULL;
    room->addPlayerMark(source, "fuping_guhuo_remove_" + c->objectName() + "-Clear");
	c->deleteLater();
    return c;
}

class FupingVS : public OneCardViewAsSkill
{
public:
    FupingVS() : OneCardViewAsSkill("fuping")
    {
        response_or_use = true;
    }

    bool viewFilter(const Card *to_select) const
    {
        return !to_select->isKindOf("BasicCard");
    }

    bool isEnabledAtResponse(const Player *player, const QString &pattern) const
    {
        if (pattern.startsWith(".") || pattern.startsWith("@")) return false;
        if (pattern == "peach" && player->getMark("Global_PreventPeach") > 0) return false;
        QString record = player->property("SkillDescriptionRecord_fuping").toString();
        QStringList records = record.isEmpty() ? QStringList() : record.split("+");
        QStringList patterns = pattern.split("+");
        foreach (QString record, records) {
            if (player->getMark("fuping_guhuo_remove_" + record + "-Clear") > 0) continue;
            foreach (QString patt, patterns) {
                QStringList patts = patt.split(",");
                Card *c = Sanguosha->cloneCard(record);
                if (!c) continue;
                c->deleteLater();
                if (c->isKindOf("Slash") && (patts.contains("slash") || patts.contains("Slash")))
                    return true;
                else if (!c->isKindOf("Slash") && patts.contains(record))
                    return true;
            }
        }
        return false;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        QString record = player->property("SkillDescriptionRecord_fuping").toString();
        return !record.isEmpty();
    }

    bool isEnabledAtNullification(const ServerPlayer *player) const
    {
        QString record = player->property("SkillDescriptionRecord_fuping").toString();
        QStringList records = record.isEmpty() ? QStringList() : record.split("+");
        return records.contains("nullification") && player->getMark("fuping_guhuo_remove_nullification-Clear") <= 0;
    }

    const Card *viewAs(const Card *originalCard) const
    {
        if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE
            || Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
            FupingCard *card = new FupingCard;
            card->setUserString(Sanguosha->currentRoomState()->getCurrentCardUsePattern());
            card->addSubcard(originalCard);
            return card;
        }

        const Card *c = Self->tag.value("fuping").value<const Card *>();
        if (c) {
            FupingCard *card = new FupingCard;
            card->setUserString(c->objectName());
            card->addSubcard(originalCard);
            return card;
        } else
            return NULL;
    }
};

class Fuping : public TriggerSkill
{
public:
    Fuping() : TriggerSkill("fuping")
    {
        events << CardFinished << EventAcquireSkill << EventLoseSkill << ThrowEquipArea;
        view_as_skill = new FupingVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    QDialog *getDialog() const
    {
        return GuhuoDialog::getInstance("fuping", true, true, true, true, true, true);
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == CardFinished) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.from || !use.card || use.card->isKindOf("SkillCard")) return false;

            QString name = use.card->objectName();

            foreach (ServerPlayer *p, use.to) {
                if (p->isDead() || p == use.from || !p->hasSkill(this) || !p->hasEquipArea()) continue;
                QString record = p->property("SkillDescriptionRecord_fuping").toString();
                QStringList records = record.isEmpty() ? QStringList() : record.split("+");
                if (records.contains(name)) continue;
                if (use.card->isKindOf("Slash")) {
                    bool slash = false;
                    foreach (QString rec, records) {
                        if (rec.isEmpty()) continue;
                        Card *c = Sanguosha->cloneCard(rec);
                        if (!c) continue;
                        c->deleteLater();
                        if (c->isKindOf("Slash")) {
                            slash = true;
                            break;
                        }
                    }
                    if (slash) continue;
                }
                if (!p->askForSkillInvoke(this, "fuping:" + name)) continue;
                p->peiyin(this);

                QStringList choices;
                for (int i = 0; i < S_EQUIP_AREA_LENGTH; i++) {
                    if (p->hasEquipArea(i))
                        choices << QString::number(i);
                }
                if (choices.isEmpty()) continue;

                QString choice = room->askForChoice(p, objectName(), choices.join("+"));
                int area = choice.toInt();
                p->throwEquipArea(area);

                records << name;
				choices.clear();
				foreach (QString src, records)
					choices << src << "|";
                room->setPlayerProperty(p, "SkillDescriptionRecord_fuping", records.join("+"));
				p->setSkillDescriptionSwap(objectName(),"%arg11",choices.join("+"));
                room->changeTranslation(p, objectName(), 1);
                QVariant _data = "fuping_record";
                room->getThread()->trigger(EventForDiy, room, p, _data);
            }
        } else if (event == EventAcquireSkill) {
            if (data.toString() != "fuping" || player->getMark("fuping_lose_all_area") <= 0 || !player->hasSkill("fuping", true)) return false;
            room->setPlayerMark(player, "&fuping_buff", 1);
        } else if (event == EventLoseSkill) {
            if (data.toString() != "fuping" || player->hasSkill("fuping", true)) return false;
            room->setPlayerMark(player, "&fuping_buff", 0);
        }else{
			if (player->getMark("fuping_lose_all_area") > 0) return false;
			QVariantList list = data.toList();
			foreach (QVariant area, list)
				room->setPlayerMark(player, "fuping_lose_area_" + QString::number(area.toInt()), 1);
			for (int i = 0; i < S_EQUIP_AREA_LENGTH; i++) {
				if (player->getMark("fuping_lose_area_" + QString::number(i)) <= 0)
					return false;
			}
			room->setPlayerMark(player, "fuping_lose_all_area", 1);
			if (player->hasSkill("fuping", true))
				room->setPlayerMark(player, "&fuping_buff", 1);
		}
        return false;
    }
};

class FupingTargetMod : public TargetModSkill
{
public:
    FupingTargetMod() : TargetModSkill("#fuping")
    {
        frequency = NotFrequent;
        pattern = ".";
    }

    int getDistanceLimit(const Player *from, const Card *, const Player *) const
    {
        if (from->getMark("fuping_lose_all_area")>0&&from->hasSkill("fuping"))
            return 1000;
        return 0;
    }
};

WeilieCard::WeilieCard()
{
}

bool WeilieCard::targetFilter(const QList<const Player *> &targets, const Player *, const Player *) const
{
    return targets.isEmpty();
}

void WeilieCard::onUse(Room *room, CardUseStruct &use) const
{
    room->addPlayerMark(use.from, "weilie_used_times");
    SkillCard::onUse(room, use);
}

void WeilieCard::onEffect(CardEffectStruct &effect) const
{
    ServerPlayer *from = effect.from, *to = effect.to;
    Room *room = from->getRoom();
    room->recover(to, RecoverStruct("weilie", from));
    if (to->getHp() < to->getMaxHp())
        to->drawCards(1, "weilie");
}

class WeilieVS : public OneCardViewAsSkill
{
public:
    WeilieVS() : OneCardViewAsSkill("weilie")
    {
        filter_pattern = ".!";
    }

    const Card *viewAs(const Card *c) const
    {
        WeilieCard *card = new WeilieCard;
        card->addSubcard(c);
        return card;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getMark("weilie_used_times") < player->getMark("&weilie_time") + 1;
    }
};

class Weilie : public TriggerSkill
{
public:
    Weilie() : TriggerSkill("weilie")
    {
        events << EventForDiy;
        view_as_skill = new WeilieVS;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (data.toString() != "fuping_record") return false;
        LogMessage log;
        log.from = player;
        log.arg = objectName();
        log.type = "#WeilieLog";
        room->sendLog(log);
        room->notifySkillInvoked(player, objectName());
        player->peiyin(this);
        room->addPlayerMark(player, "&weilie_time");
        return false;
    }
};

YuanyuCard::YuanyuCard()
{
    target_fixed = true;
}

void YuanyuCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    source->drawCards(1, "yuanyu");
    if (!source->isKongcheng()) {
        const Card * c = room->askForExchange(source, "yuanyu", 1, 1, false, "@yuanyu-put");
        source->addToPile("zyyyyuan", c);
    }
    if (source->isDead()) return;
    ServerPlayer *t = room->askForPlayerChosen(source, room->getOtherPlayers(source), "yuanyu", "@yuanyu-target");
    room->doAnimate(1, source->objectName(), t->objectName());
    room->setPlayerMark(t, "&yuanyu+#" + source->objectName(), 1);
}

class YuanyuVS : public ZeroCardViewAsSkill
{
public:
    YuanyuVS() : ZeroCardViewAsSkill("yuanyu")
    {
    }

    const Card *viewAs() const
    {
        return new YuanyuCard;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("YuanyuCard");
    }
};

class Yuanyu : public TriggerSkill
{
public:
    Yuanyu() : TriggerSkill("yuanyu")
    {
        events << Damage;
        view_as_skill = new YuanyuVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && !target->isKongcheng();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        int n = damage.damage;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->isDead() || player->getMark("&yuanyu+#" + p->objectName()) <= 0) continue;
            if (player->isDead() || player->isKongcheng()) return false;
            room->sendCompulsoryTriggerLog(p, this);
            for (int i = 0; i < n; i++) {
                if (player->isDead() || player->isKongcheng()) return false;
                const Card * c = room->askForExchange(player, "yuanyu", 1, 1, false, "@yuanyu-put2:" + p->objectName());
                p->addToPile("zyyyyuan", c);
            }
        }
        return false;
    }
};

class Xiyan : public TriggerSkill
{
public:
    Xiyan() : TriggerSkill("xiyan")
    {
        events << CardsMoveOneTime;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (move.to == player && move.to_place == Player::PlaceSpecial && move.to_pile_name == "zyyyyuan") {
            QList<Card::Suit> suits;
            QList<int> yuans = player->getPile("zyyyyuan");
            foreach (int id, yuans) {
                const Card *card = Sanguosha->getCard(id);
                Card::Suit suit = card->getSuit();
                if (suits.contains(suit)) continue;
                suits << suit;
            }
            if (suits.length() < 4) return false;
            room->sendCompulsoryTriggerLog(player, this);

            foreach (ServerPlayer *p, room->getOtherPlayers(player))
                room->setPlayerMark(p, "&yuanyu+#" + player->objectName(), 0);

            LogMessage log;
            log.type = "$KuangbiGet";
            log.from = player;
            log.arg = "zyyyyuan";
            log.card_str = ListI2S(yuans).join("+");
            room->sendLog(log);
            DummyCard dummy(yuans);
            room->obtainCard(player, &dummy, true);

            ServerPlayer *current = room->getCurrent();
            if (!current) return false;

            if (current == player) {
                room->addPlayerMark(current, "&xiyan1-Clear");
                room->addMaxCards(current, 4);
            } else {
                room->addPlayerMark(current, "&xiyan2-Clear");
                room->addMaxCards(current, -4);
                room->setPlayerCardLimitation(current, "use", "BasicCard", true);
            }
        }
        return false;
    }
};

class XiyanTargetMod : public TargetModSkill
{
public:
    XiyanTargetMod() : TargetModSkill("#xiyan")
    {
        pattern = ".";
    }

    int getResidueNum(const Player *from, const Card *, const Player *) const
    {
        if (from->getMark("&xiyan1-Clear") > 0)
            return 1000;
        return 0;
    }
};

ChenjianCard::ChenjianCard()
{
    mute = true;
    will_throw = false;
}

bool ChenjianCard::targetFilter(const QList<const Player *> &targets, const Player *, const Player *) const
{
    return targets.length() == 0;
}

void ChenjianCard::onUse(Room *room, CardUseStruct &use) const
{
    room->addPlayerMark(use.to.first(), "chenjian_target-Clear");
}

class ChenjianVS : public OneCardViewAsSkill
{
public:
    ChenjianVS() : OneCardViewAsSkill("chenjian")
    {
        expand_pile = "#chenjian";
    }

    bool viewFilter(const Card *to_select) const
    {
        int id = to_select->getEffectiveId();
        if (Self->hasCard(id))
            return Self->canDiscard(Self, id);
        else if (Self->getPile("#chenjian").contains(id)) {
            const Card *card = Sanguosha->getCard(id);
            return card->isAvailable(Self) && !Self->isLocked(card) && Sanguosha->getCurrentCardUsePattern() != "@@chenjian2";
        }
        return false;
    }

    const Card *viewAs(const Card *originalCard) const
    {
        if (Self->getHandcards().contains(originalCard)) {
            ChenjianCard *card = new ChenjianCard;
            card->addSubcard(originalCard);
            return card;
        }
        return originalCard;
    }

    bool isEnabledAtPlay(const Player *) const
    {
        return false;
    }

    bool isEnabledAtResponse(const Player *, const QString &pattern) const
    {
        return pattern.startsWith("@@chenjian");
    }
};

class Chenjian : public PhaseChangeSkill
{
public:
    Chenjian() : PhaseChangeSkill("chenjian")
    {
        view_as_skill = new ChenjianVS;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Start) return false;
        int num = player->getMark("SkillDescriptionArg1_chenjian");
        num = qMax(num, 3);
        if (!player->askForSkillInvoke(this, "chenjian:" + QString::number(num))) return false;
        player->peiyin(this);

        QList<int> ids = room->showDrawPile(player, num, objectName());

        QString pattern = "@@chenjian1", prompt = "@chenjian1";
        int xxx = 0;
        try {
            for (int i = 0; i < 2; i++) {
                if (player->isDead() || ids.isEmpty()) break;

                if (!pattern.endsWith("2"))
                    room->notifyMoveToPile(player, ids, objectName(), Player::PlaceTable, true);

                const Card *c = room->askForUseCard(player, pattern, prompt, 1);

                if (!pattern.endsWith("2"))
                    room->notifyMoveToPile(player, ids, objectName(), Player::PlaceTable, false);
                if (!c) break;

                xxx++;

                int card_id = c->getSubcards().first();
                const Card *ccc = Sanguosha->getCard(card_id);
                Card::Suit suit = ccc->getSuit();

                ServerPlayer *geter = NULL;
                foreach (ServerPlayer *p, room->getAllPlayers(true)) {
                    if (p->getMark("chenjian_target-Clear") > 0) {
                        room->setPlayerMark(p, "chenjian_target-Clear", 0);
                        geter = p;
                        room->doAnimate(1, player->objectName(), p->objectName());
                        break;
                    }
                }

                if (geter) {
                    pattern = "@@chenjian3";
                    prompt = "@chenjian3";

                    room->throwCard(ccc, "chenjian", player);
                    if (geter->isDead()) continue;

                    DummyCard *dummy = new DummyCard;
                    dummy->deleteLater();
                    foreach (int id, ids) {
                        if (Sanguosha->getCard(id)->getSuit() == suit) {
                            ids.removeOne(id);
                            dummy->addSubcard(id);
                        };
                    }
                    if (dummy->subcardsLength() > 0)
                        room->obtainCard(geter, dummy);
                } else {
                    ids.removeOne(card_id);

                    pattern = "@@chenjian2";
                    prompt = "@chenjian2";
                }
            }

            if (xxx >= 2) {
                if (num < 5) {
                    num++;
                    room->setPlayerMark(player, "SkillDescriptionArg1_chenjian", num);
					player->setSkillDescriptionSwap(objectName(),"%arg1",QString::number(num));
                    room->changeTranslation(player, objectName(), 1);
                }

                if (player->isAlive()) {
                    QList<int> recast;
                    foreach (int id, player->handCards()) {
                        if (!player->isCardLimited(Sanguosha->getCard(id), Card::MethodRecast, true))
                            recast << id;
                    }

                    if (!recast.isEmpty()) {
                        CardMoveReason reason(CardMoveReason::S_REASON_RECAST, player->objectName());
                        reason.m_skillName = objectName();
                        CardsMoveStruct move(recast, NULL, Player::DiscardPile, reason);
                        room->moveCardsAtomic(move, true);
                        player->broadcastSkillInvoke("@recast");
                        LogMessage log;
                        log.type = "$RecastCard";
                        log.from = player;
                        log.card_str = ListI2S(recast).join("+");
                        room->sendLog(log);
                        player->drawCards(recast.length(), "recast");
                    }
                }
            }

            if (!ids.isEmpty()) {
                DummyCard *dummy = new DummyCard(ids);
                dummy->deleteLater();
                CardMoveReason reason(CardMoveReason::S_REASON_NATURAL_ENTER, player->objectName(), objectName(), "");
                room->throwCard(dummy, reason, NULL);
            }
        }
        catch (TriggerEvent triggerEvent) {
            if (triggerEvent == TurnBroken || triggerEvent == StageChange) {
                foreach (ServerPlayer *p, room->getAllPlayers(true))
                    room->setPlayerMark(p, "chenjian_target-Clear", 0);
                if (!ids.isEmpty()) {
                    DummyCard *dummy = new DummyCard(ids);
                    dummy->deleteLater();
                    CardMoveReason reason(CardMoveReason::S_REASON_NATURAL_ENTER, player->objectName(), objectName(), "");
                    room->throwCard(dummy, reason, NULL);
                }
            }
            throw triggerEvent;
        }
        return false;
    }
};

class Xixiu : public TriggerSkill
{
public:
    Xixiu() : TriggerSkill("xixiu")
    {
        events << TargetConfirming << BeforeCardsMove;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == TargetConfirming) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->isKindOf("SkillCard") || !use.to.contains(player) || !use.from || use.from == player) return false;
            if (!use.card->hasSuit()) return false;
            Card::Suit suit = use.card->getSuit();
            foreach (const Card *card, player->getEquips()) {
                if (card->getSuit() != suit) continue;
                room->sendCompulsoryTriggerLog(player, this);
                player->drawCards(1, objectName());
                break;
            }
        } else {
            if (player->getEquips().length() != 1) return false;
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.from != player || !move.from_places.contains(Player::PlaceEquip)) return false;
            if ((move.reason.m_reason & CardMoveReason::S_MASK_BASIC_REASON) == CardMoveReason::S_REASON_DISCARD) {
                QString from = move.reason.m_playerId;
                if (from.isEmpty() || from == player->objectName()) return false;
                int equip_id = player->getEquipsId().first();
                foreach (int id, move.card_ids) {
                    if (id != equip_id) continue;
                    room->sendCompulsoryTriggerLog(player, this);
                    move.card_ids.removeOne(id);
                    data = QVariant::fromValue(move);
                    return false;
                }
            }
        }
        return false;
    }
};

JinhuiCard::JinhuiCard()
{
    target_fixed = true;
}

void JinhuiCard::usecard(Room *room, ServerPlayer *source, ServerPlayer *target, const Card *card) const
{
    QList<ServerPlayer *> targets;
    targets << target;
    if (card->isKindOf("Collateral")) {
        QList<ServerPlayer *> victims;
        foreach (ServerPlayer *p, room->getOtherPlayers(target)) {
            if (target->canSlash(p))
                victims << p;
        }
        if (victims.isEmpty()) return;
        ServerPlayer *victim = room->askForPlayerChosen(source, victims, "jinhui_collateral", "@jinhui-collateral:" + target->objectName());
        target->tag["collateralVictim"] = QVariant::fromValue(victim);
        LogMessage log;
        log.type = "#CollateralSlash";
        log.from = source;
        log.to << victim;
        room->sendLog(log);
        room->doAnimate(QSanProtocol::S_ANIMATE_INDICATE, target->objectName(), victim->objectName());
        targets << victim;
    }
    if (card->targetFixed())
        room->useCard(CardUseStruct(card, source));
    else
       room->useCard(CardUseStruct(card, source, targets));
}

void JinhuiCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    QList<int> drawpile, show;
    QStringList names;
    foreach (int id, room->getDrawPile()) {
        const Card *card = Sanguosha->getCard(id);
        if (!card->isSingleTargetCard()) continue;
        QString name = card->objectName();
        if (!names.contains(name))
            names << name;
        drawpile << id;
    }

    int i = 0;
    while (i < 3) {
        if (drawpile.isEmpty()) break;
        i++;
        int id = drawpile.at(qrand() % drawpile.length());
        show << id;
        const Card *card = Sanguosha->getCard(id);
        foreach (int idd, drawpile) {
            const Card *c = Sanguosha->getCard(idd);
            if (card->sameNameWith(c))
                drawpile.removeOne(idd);
        }
    }
    if (show.isEmpty()) return;

    CardsMoveStruct move(show, NULL, Player::PlaceTable,
        CardMoveReason(CardMoveReason::S_REASON_TURNOVER, source->objectName(), "jinhui", ""));
    room->moveCardsAtomic(move, true);

    ServerPlayer *t = room->askForPlayerChosen(source, room->getOtherPlayers(source), "jinhui", "@jinhui-choose");
    room->doAnimate(1, source->objectName(), t->objectName());

    try {
        QList<int> uses;
        foreach (int id, show) {
            const Card *c = Sanguosha->getCard(id);
            room->setCardFlag(c, "jinhui_card");
            if (t->canUse(c, c->targetFixed() ? t : source, true))
                uses << id;
            room->setCardFlag(c, "-jinhui_card");
        }
        if (!uses.isEmpty()) {
            room->notifyMoveToPile(t, uses, "jinhui", Player::PlaceTable, true);
            const Card *card = room->askForUseCard(t, "@@jinhui2!", "@jinhui2", 2);
            room->notifyMoveToPile(t, uses, "jinhui", Player::PlaceTable, false);
            int id = -1;
            if (!card) {
                id = show.at(qrand() % show.length());
                card = Sanguosha->getCard(id);
            } else
                id = card->getSubcards().first();
            show.removeOne(id);
            const Card *t_card = Sanguosha->getCard(id);
            usecard(room, t, source, t_card);
        }

        for (int i = 0; i < 2; i++) {
            if (source->isDead()) break;
            uses.clear();
            foreach (int id, show) {
                const Card *c = Sanguosha->getCard(id);
                room->setCardFlag(c, "jinhui_card");
                if (source->canUse(c, c->targetFixed() ? source : t, true))
                    uses << id;
                room->setCardFlag(c, "-jinhui_card");
            }
            if (!uses.isEmpty()) {
                room->notifyMoveToPile(source, uses, "jinhui", Player::PlaceTable, true);
                const Card *card = room->askForUseCard(source, "@@jinhui1", "@jinhui1", 1);
                room->notifyMoveToPile(source, uses, "jinhui", Player::PlaceTable, false);
                if (!card) break;
                int id = card->getSubcards().first();
                show.removeOne(id);
                const Card *t_card = Sanguosha->getCard(id);
                usecard(room, source, t, t_card);
            }
        }

        if (!show.isEmpty()) {
            DummyCard *dummy = new DummyCard(show);
            dummy->deleteLater();
            CardMoveReason reason(CardMoveReason::S_REASON_NATURAL_ENTER, source->objectName(), "jinhui", "");
            room->throwCard(dummy, reason, NULL);
        }
    }
    catch (TriggerEvent triggerEvent) {
        if (triggerEvent == TurnBroken || triggerEvent == StageChange) {
            if (!show.isEmpty()) {
                DummyCard *dummy = new DummyCard(show);
                dummy->deleteLater();
                CardMoveReason reason(CardMoveReason::S_REASON_NATURAL_ENTER, source->objectName(), "jinhui", "");
                room->throwCard(dummy, reason, NULL);
            }
        }
        throw triggerEvent;
    }
}

JinhuiUseCard::JinhuiUseCard()
{
    will_throw = false;
    target_fixed = true;
    handling_method = Card::MethodUse;
}

void JinhuiUseCard::onUse(Room *, CardUseStruct &) const
{
}

class Jinhui : public ViewAsSkill
{
public:
    Jinhui() : ViewAsSkill("jinhui")
    {
        expand_pile = "#jinhui";
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        if (Sanguosha->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_PLAY)
            return false;
        return selected.isEmpty() && Self->getPile("#jinhui").contains(to_select->getEffectiveId());
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (Sanguosha->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_PLAY)
            return new JinhuiCard();

        if (cards.isEmpty()) return NULL;
        JinhuiUseCard *card = new JinhuiUseCard();
        card->addSubcards(cards);
        return card;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("JinhuiCard");
    }

    bool isEnabledAtResponse(const Player *, const QString &pattern) const
    {
        return pattern.startsWith("@@jinhui");
    }
};

class JinhuiTarget : public TargetModSkill
{
public:
    JinhuiTarget() : TargetModSkill("#jinhui-target")
    {
        frequency = NotFrequent;
        pattern = ".";
    }

    int getResidueNum(const Player *from, const Card *card, const Player *) const
    {
        if (card->hasFlag("jinhui_card"))
            return 1000;
        if (from->hasFlag("wanchanUse"))
            return 1000;
        return 0;
    }

    int getDistanceLimit(const Player *from, const Card *card, const Player *) const
    {
        if (card->hasFlag("jinhui_card"))
            return 1000;
        if (from->hasFlag("wanchanUse"))
            return 1000;
        return 0;
    }

    int getExtraTargetNum(const Player *from, const Card *card) const
    {
        if (card->getSkillName()=="shimou"&&from->getMark("shimouBf")==1)
            return 1;
        return 0;
    }
};

class Qingman : public TriggerSkill
{
public:
    Qingman() : TriggerSkill("qingman")
    {
        events << EventPhaseChanging;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    int getnum(ServerPlayer *player) const
    {
        int num = 0;
        for (int i = 0; i < S_EQUIP_AREA_LENGTH; i++) {
            if (player->hasEquipArea(i) && !player->getEquip(i))
                num++;
        }
        return num;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        ServerPlayer *current = room->getCurrent();
        if (!current || current->isDead()) return false;
        if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->isDead() || !p->hasSkill(this)) continue;
            int num = getnum(current);
            if (num > p->getHandcardNum()) {
                room->sendCompulsoryTriggerLog(p, this);
                p->drawCards(num - p->getHandcardNum(), objectName());
            }
        }
        return false;
    }
};

class Mingluan : public PhaseChangeSkill
{
public:
    Mingluan() : PhaseChangeSkill("mingluan")
    {
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->getPhase() == Player::Finish;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (!room->getTag("MingLuanRecover").toBool()) return false;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->isDead() || !p->hasSkill(this) || !p->canDiscard(p, "he")) continue;
            if (!room->askForCard(p, "..", "@mingluan-discard", QVariant(), objectName())) continue;
            room->broadcastSkillInvoke(this);
            ServerPlayer *current = room->getCurrent();
            if (!current || current->isDead()) continue;
            int hand = current->getHandcardNum(), han = p->getHandcardNum();
            if (hand + han > 5)
                hand = 5 - han;
            if (hand > 0)
                p->drawCards(hand, objectName());
        }
        return false;
    }
};

class MingluanRecord : public TriggerSkill
{
public:
    MingluanRecord() : TriggerSkill("#mingluan")
    {
        events << HpRecover << EventPhaseChanging;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *, QVariant &data) const
    {
        if (event == HpRecover) {
            if (!room->hasCurrent()) return false;
            room->setTag("MingLuanRecover", true);
        } else {
            if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
            room->setTag("MingLuanRecover", false);
        }
        return false;
    }
};

class Huguan : public TriggerSkill
{
public:
    Huguan() : TriggerSkill("huguan")
    {
        events << CardResponded << CardUsed;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive() && target->getPhase() == Player::Play && target->getMark("wanglie-PlayClear") == 1;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        const Card *card = NULL;
        if (event == CardUsed)
            card = data.value<CardUseStruct>().card;
        else {
            CardResponseStruct resp = data.value<CardResponseStruct>();
            if (!resp.m_isUse) return false;
            card = resp.m_card;
        }
        if (!card || card->isKindOf("SkillCard") || !card->isRed()) return false;
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (player->isDead()) return false;
            if (p->isDead() || !p->hasSkill(this)) continue;
            if (!p->askForSkillInvoke(this, player)) continue;

            int index = qrand() % 2 + 1;
            if (p->getGeneralName().contains("wangyue") || p->getGeneral2Name().contains("wangyue"))
                index += 2;
            room->broadcastSkillInvoke(this, index);

            int suit = int(room->askForSuit(p, objectName()));

            LogMessage log;
            log.type = "#ChooseSuit";
            log.from = p;
            log.arg = Card::Suit2String(Card::Suit(suit));
            room->sendLog(log);

            if (!room->hasCurrent()) continue;
            QVariantList suits = player->tag["HuguanSuits"].toList();
            if (suits.contains(QVariant(suit))) continue;
            suits << suit;
            player->tag["HuguanSuits"] = suits;
        }
        return false;
    }
};

class HuguanIgnore : public TriggerSkill
{
public:
    HuguanIgnore() : TriggerSkill("#huguan")
    {
        events << EventPhaseProceeding << EventPhaseChanging;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseProceeding) {
            if (player->isDead() || player->getPhase() != Player::Discard) return false;
            QVariantList suits = player->tag["HuguanSuits"].toList();
            if (suits.isEmpty()) return false;
            QList<int> _suits = ListV2I(suits);

            foreach (const Card *card, player->getHandcards()) {
                int suit = int(card->getSuit());
                if (!_suits.contains(suit)) continue;
                room->ignoreCards(player, card);
            }
        } else {
            if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
            player->tag.remove("HuguanSuits");
        }
        return false;
    }
};

class Yaopei : public TriggerSkill
{
public:
    Yaopei() : TriggerSkill("yaopei")
    {
        events << CardsMoveOneTime << EventPhaseEnd;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == CardsMoveOneTime && TriggerSkill::triggerable(player)) {
            ServerPlayer *current = room->getCurrent();
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();

            if (!current || player == current || current->getPhase() != Player::Discard)
                return false;

            QVariantList discard_suits = current->tag["YaopeiDiscardSuits"].toList();

            if ((move.reason.m_reason & CardMoveReason::S_MASK_BASIC_REASON) == CardMoveReason::S_REASON_DISCARD) {
                int i = 0;
                foreach (int card_id, move.card_ids) {
                    if (move.from == current && (move.from_places[i] == Player::PlaceHand || move.from_places[i] == Player::PlaceEquip)) {
                        int suit = (int)Sanguosha->getCard(card_id)->getSuit();
                        discard_suits << suit;
                    }
                    i++;
                }
            }
            current->tag["YaopeiDiscardSuits"] = discard_suits;
        } else if (triggerEvent == EventPhaseEnd && player->getPhase() == Player::Discard) {
            QVariantList discard_suits = player->tag["YaopeiDiscardSuits"].toList();
            if (discard_suits.isEmpty()) return false;

            try {
                foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                    if (p->isDead() || !p->hasSkill(this)) continue;

                    QVariantList discard_suits = player->tag["YaopeiDiscardSuits"].toList();

                    QStringList can_discards;
                    foreach (const Card *card, p->getCards("he")) {
                        int suit = (int)card->getSuit();
                        if (!discard_suits.contains(QVariant(suit)) && p->canDiscard(p, card->getEffectiveId()))
                            can_discards << card->toString();
                    }
                    if (can_discards.isEmpty() || !room->askForCard(p, can_discards.join(","), "@yaopei-discard",
                                                 QVariant::fromValue(player), objectName())) continue;

                    if (p->isDead()) continue;

                    QStringList choices;
                    choices << "self=" + player->objectName();
                    if (player->isAlive())
                        choices << "other=" + player->objectName();

                    QString choice = room->askForChoice(p, objectName(), choices.join("+"), QVariant::fromValue(player));
                    if (choice.startsWith("self")) {
                        room->recover(p, RecoverStruct("yaopei", p));
                        player->drawCards(2, objectName());
                    } else {
                        room->recover(player, RecoverStruct("yaopei", p));
                        p->drawCards(2, objectName());
                    }
                }
            }
            catch (TriggerEvent triggerEvent) {
                if (triggerEvent == TurnBroken || triggerEvent == StageChange)
                    player->tag.remove("YaopeiDiscardSuits");
                throw triggerEvent;
            }

            player->tag.remove("YaopeiDiscardSuits");
        }
        return false;
    }
};

class Yachai : public MasochismSkill
{
public:
    Yachai() : MasochismSkill("yachai")
    {
    }

    int getCeilHandcardNum(ServerPlayer *player) const
    {
        int num = player->getHandcardNum();
        num++;
        return floor(num / 2);
    }

    void onDamaged(ServerPlayer *player, const DamageStruct &damage) const
    {
        ServerPlayer *from = damage.from;
        if (!from || from->isDead() || !player->askForSkillInvoke(this, from)) return;
        Room *room = player->getRoom();
        room->broadcastSkillInvoke(this);

        QStringList choices;

        //int hand = ceil(from->getHandcardNum() / 2); 依然是向下取整，大概是因为int除以int还是int
        int hand = getCeilHandcardNum(from);
        if (hand > 0 && from->canDiscard(from, "h"))
            choices << "discard=" + QString::number(hand);
        choices << "limit=" + player->objectName();
        if (!damage.from->isKongcheng())
            choices << "show=" + player->objectName();
        if (choices.isEmpty()) return;

        QString choice = room->askForChoice(from, objectName(), choices.join("+"), QVariant::fromValue(damage));

        if (choice.startsWith("discard")) {
            //int hand = ceil(from->getHandcardNum() / 2);
            int hand = getCeilHandcardNum(from);
            if (hand > 0 && from->canDiscard(from, "h"))
                room->askForDiscard(from, objectName(), hand, hand);
        } else if (choice.startsWith("limit")) {
            room->addPlayerMark(from, "yachai_limit-Clear");
            player->drawCards(2, objectName());
        } else {
            if (from->isKongcheng()) return;
            room->showAllCards(from);
            QStringList suits;
            foreach (const Card *c, from->getHandcards()) {
                QString suit = c->getSuitString();
                if (suits.contains(suit)) continue;
                suits << suit;
            }
            if (suits.isEmpty()) return;
            QString suit = room->askForChoice(from, "yachai_suit", suits.join("+"), QVariant::fromValue(player));
            QList<int> ids;
            foreach (const Card *c, from->getHandcards()) {
                if (c->getSuitString() == suit)
                    ids << c->getEffectiveId();
            }
            if (ids.isEmpty() || player->isDead()) return;
            room->giveCard(from, player, ids, objectName(), true);
        }
    }
};

class YachaiLimit : public CardLimitSkill
{
public:
    YachaiLimit() : CardLimitSkill("#yachai-limit")
    {
    }

    QString limitList(const Player *) const
    {
        return "use";
    }

    QString limitPattern(const Player *target) const
    {
        if (target->getMark("yachai_limit-Clear") > 0)
            return ".|.|.|hand";
        return "";
    }
};

QingtanCard::QingtanCard()
{
    target_fixed = true;
}

void QingtanCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    QHash<ServerPlayer *, int> hash;
    QStringList suits, cards;
    foreach(ServerPlayer *p, room->getAllPlayers(source)) {
        if (p->isDead() || p->isKongcheng()) continue;
        const Card *card = room->askForCardShow(p, source, "qingtan");
        hash[p] = card->getEffectiveId() + 1;
        cards << card->toString();
        QString suit = card->getSuitString();
        if (!suits.contains(suit))
            suits << suit;
    }
    foreach(ServerPlayer *p, room->getAllPlayers(source)) {
        int id = hash[p] - 1;
        if (id < 0) continue;
        room->showCard(p, id);
    }

    suits << "cancel";
    QString suit = room->askForChoice(source, "qingtan", suits.join("+"), cards);
    if (suit == "cancel") return;

    QList<ServerPlayer *> drawers;
    QList<CardsMoveStruct> moves;
    foreach(ServerPlayer *p, room->getAllPlayers(source)) {
        int id = hash[p] - 1;
        const Card *card = Sanguosha->getCard(id);
        if (!card || card->getSuitString() != suit) continue;
        CardsMoveStruct move(id, source, Player::PlaceHand,
            CardMoveReason(CardMoveReason::S_REASON_EXTRACTION, source->objectName()));
        moves << move;
        drawers << p;
    }

    if (!moves.isEmpty() && source->isAlive())
        room->moveCardsAtomic(moves, true);

    if (!drawers.isEmpty())
        room->drawCards(drawers, 1, "qingtan");

    foreach(ServerPlayer *p, room->getAllPlayers(source)) {
        if (p->isDead()) continue;
        int id = hash[p] - 1;
        const Card *card = Sanguosha->getCard(id);
        if (!card || card->getSuitString() == suit || !p->hasCard(card) || !p->canDiscard(p, id)) continue;
        room->throwCard(id, "qingtan", p);
    }
}

class Qingtan : public ZeroCardViewAsSkill
{
public:
    Qingtan() : ZeroCardViewAsSkill("qingtan")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("QingtanCard");
    }

    const Card *viewAs() const
    {
        return new QingtanCard;
    }
};

class TenyearXiahuiMove : public TriggerSkill
{
public:
    TenyearXiahuiMove() : TriggerSkill("#tenyearxiahui-move")
    {
        events << CardsMoveOneTime;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (!move.from || move.from->isDead()) return false;
        if (!move.from_places.contains(Player::PlaceHand) && !move.from_places.contains(Player::PlaceEquip)) return false;
        ServerPlayer *from = (ServerPlayer *)move.from;
        QString string = "tenyearxiahui_limited" + player->objectName();
        QVariantList limited = from->tag[string].toList();
        if (limited.isEmpty()) return false;
        QList<int> limited_ids = ListV2I(limited);

        for (int i = 0; i < move.card_ids.length(); i++) {
            if (move.from_places.at(i) != Player::PlaceHand && move.from_places.at(i) != Player::PlaceEquip) continue;
            if (!limited_ids.contains(move.card_ids.at(i))) continue;
            room->addPlayerMark(from, "tenyearxiahui_lose_" + player->objectName() + "-Clear");
            break;
        }
        return false;
    }
};

class TenyearMeibu : public PhaseChangeSkill
{
public:
    TenyearMeibu(const QString &meibu) : PhaseChangeSkill(meibu), meibu(meibu)
    {
        waked_skills = "tenyearzhixi";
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
            if (!p->canDiscard(p, "he")) continue;
            const Card *card = room->askForCard(p, "..", "@" + meibu + "-dis:" + player->objectName(), QVariant::fromValue(player), objectName());
            if (!card) continue;
            room->broadcastSkillInvoke(objectName());

            if (meibu == "secondtenyearmeibu") {
                QString mark;
                foreach (QString mk, p->getMarkNames()) {
                    if (!mk.startsWith("&" + meibu + "+") || !mk.endsWith("-Clear") || p->getMark(mk) <= 0) continue;
                    mark = mk;
                    break;
                }
                QString string = card->getSuitString() + "_char";
                if (mark.isEmpty())
                    mark = "&" + meibu + "+" + string + "-Clear";
                else {
                    if (mark.contains(string)) return false;
                    room->setPlayerMark(p, mark, 0);
                    QString clear = "-Clear";
                    mark.chop(clear.length());
                    mark = mark + "+" + string + clear;
                }
                room->addPlayerMark(p, mark);
            }

            room->acquireOneTurnSkills(player, meibu, "tenyearzhixi");
        }
        return false;
    }
private:
    QString meibu;
};

class SecondTenyearMeibuGet : public TriggerSkill
{
public:
    SecondTenyearMeibuGet() : TriggerSkill("#secondtenyearmeibu-get")
    {
        events << CardsMoveOneTime;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!player->hasSkill("secondtenyearmeibu")) return false;
        QString mark;
        foreach (QString mk, player->getMarkNames()) {
            if (!mk.startsWith("&secondtenyearmeibu+") || !mk.endsWith("-Clear") || player->getMark(mk) <= 0) continue;
            mark = mk;
            break;
        }
        if (mark.isEmpty()) return false;

        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if ((move.reason.m_reason & CardMoveReason::S_MASK_BASIC_REASON) == CardMoveReason::S_REASON_DISCARD) {
            if (move.reason.m_skillName != "tenyearzhixi") return false;
            QList<int> gets;
            foreach (int id, move.card_ids) {
                if (room->getCardPlace(id) != Player::DiscardPile) continue;
                const Card *card = Sanguosha->getCard(id);
                QString string = card->getSuitString() + "_char";
                if (!mark.contains(string)) continue;
                gets << id;
            }
            if (gets.isEmpty()) return false;
            room->sendCompulsoryTriggerLog(player, "secondtenyearmeibu", true, true);
            DummyCard get(gets);
            room->obtainCard(player, &get, true);
        }
        return false;
    }
};

class TenyearMumu : public PhaseChangeSkill
{
public:
    TenyearMumu() : PhaseChangeSkill("tenyearmumu")
    {
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Play) return false;
        QList<ServerPlayer *> targets, targets2;
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            if (p != player && !p->getEquips().isEmpty() && player->canDiscard(p, "e"))
                targets << p;
            if (p->getArmor())
                targets2 << p;
        }

        QStringList choices;
        if (!targets.isEmpty())
            choices << "discard";
        if (!targets2.isEmpty())
            choices << "get";
        if (choices.isEmpty()) return false;
        if (!player->askForSkillInvoke(this)) return false;
        room->broadcastSkillInvoke(objectName());
        QString choice = room->askForChoice(player, objectName(), choices.join("+"));
        if (choice == "discard") {
            ServerPlayer *target = room->askForPlayerChosen(player, targets, objectName(), "@tenyearmumu-dis");
            room->doAnimate(1, player->objectName(), target->objectName());
            if (!player->canDiscard(target, "e")) return false;
            int id = room->askForCardChosen(player, target, "e", objectName(), false, Card::MethodDiscard);
            room->throwCard(id, objectName(), target, player);
            room->addSlashCishu(player, 1);
        } else {
            ServerPlayer *target = room->askForPlayerChosen(player, targets2, objectName(), "@tenyearmumu-get");
            room->doAnimate(1, player->objectName(), target->objectName());
            if (!target->getArmor()) return false;
            room->obtainCard(player, target->getArmor(), true);
            room->addSlashCishu(player, -1);
        }
        return false;
    }
};

class SecondTenyearMumu : public PhaseChangeSkill
{
public:
    SecondTenyearMumu() : PhaseChangeSkill("secondtenyearmumu")
    {
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Play) return false;
        QList<ServerPlayer *> targets, targets2;
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            if (p != player && !p->getEquips().isEmpty() && player->canDiscard(p, "e"))
                targets << p;
            if (!p->getEquips().isEmpty())
                targets2 << p;
        }

        QStringList choices;
        if (!targets.isEmpty())
            choices << "discard";
        if (!targets2.isEmpty())
            choices << "get";
        if (choices.isEmpty()) return false;
        if (!player->askForSkillInvoke(this)) return false;
        room->broadcastSkillInvoke(objectName());
        QString choice = room->askForChoice(player, objectName(), choices.join("+"));
        if (choice == "discard") {
            ServerPlayer *target = room->askForPlayerChosen(player, targets, objectName(), "@secondtenyearmumu-dis");
            room->doAnimate(1, player->objectName(), target->objectName());
            if (!player->canDiscard(target, "e")) return false;
            int id = room->askForCardChosen(player, target, "e", objectName(), false, Card::MethodDiscard);
            room->throwCard(id, objectName(), target, player);
            room->addSlashCishu(player, 1);
        } else {
            ServerPlayer *target = room->askForPlayerChosen(player, targets2, objectName(), "@secondtenyearmumu-get");
            room->doAnimate(1, player->objectName(), target->objectName());
            if (target->getEquips().isEmpty()) return false;
            int id = room->askForCardChosen(player, target, "e", objectName());
            room->obtainCard(player, id, true);
            room->addSlashCishu(player, -1);
        }
        return false;
    }
};

class TenyearZhixi : public TriggerSkill
{
public:
    TenyearZhixi() : TriggerSkill("tenyearzhixi")
    {
        events << CardUsed;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->getPhase() != Player::Play) return false;
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("Slash") && !use.card->isNDTrick()) return false;
        if (player->isKongcheng()) return false;
        room->sendCompulsoryTriggerLog(player, objectName(), true, true);
        room->askForDiscard(player, objectName(), 1, 1);
        return false;
    }
};

XunjiCard::XunjiCard()
{
}

void XunjiCard::onEffect(CardEffectStruct &effect) const
{
    ServerPlayer *from = effect.from, *to = effect.to;
    from->getRoom()->addPlayerMark(to, "&xunji_debuff+#" + from->objectName() +"-SelfClear");
}

class XunjiVS : public ZeroCardViewAsSkill
{
public:
    XunjiVS() : ZeroCardViewAsSkill("xunji")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("XunjiCard");
    }

    const Card *viewAs() const
    {
        return new XunjiCard;
    }
};

class Xunji : public PhaseChangeSkill
{
public:
    Xunji() : PhaseChangeSkill("xunji")
    {
        view_as_skill = new XunjiVS;
        waked_skills = "#xunji";
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive() && target->getPhase() == Player::Finish && target->getMark("damage_point_round") > 0;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (player->isDead()) return false;

            int mark = player->getMark("&xunji_debuff+#" + p->objectName() +"-SelfClear");
            room->setPlayerMark(player, "&xunji_debuff+#" + p->objectName() +"-SelfClear", 0);
            if (p->isDead() || mark <= 0) continue;

            Duel *du = new Duel(Card::NoSuit, 0);
            du->deleteLater();
            du->setSkillName("_xunji");
            room->setCardFlag(du, QString("xunji_duel_%1_%2").arg(p->objectName()).arg(player->objectName()));

            for (int i = 0; i < mark; i++) {
                if (player->isDead()) return false;
                if (p->isDead() || !p->canUse(du, player, true)) break;

                LogMessage log;
                log.type = "#ZhenguEffect";
                log.from = player;
                log.arg = objectName();
                room->sendLog(log);

                room->useCard(CardUseStruct(du, p, player));
            }
        }
        return false;
    }
};

class XunjiLose : public TriggerSkill
{
public:
    XunjiLose() : TriggerSkill("#xunji")
    {
        events << Damage;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (!damage.card || !damage.card->isKindOf("Duel") || !damage.to) return false;
        if (!damage.card->hasFlag(QString("xunji_duel_%1_%2").arg(player->objectName()).arg(damage.to->objectName()))) return false;
        room->loseHp(HpLostStruct(player, damage.damage, "xunji", player));
        return false;
    }
};

class Jiaofeng : public TriggerSkill
{
public:
    Jiaofeng() : TriggerSkill("jiaofeng")
    {
        events << DamageCaused;
        frequency = Compulsory;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!room->hasCurrent()) return false;
        room->addPlayerMark(player, "jiaofeng_damage-Clear");
        if (!player->hasSkill(this)) return false;
        if (player->getMark("jiaofeng_damage-Clear") != 1) return false;

        int lose = player->getLostHp();
        if (lose <= 0) return false;

        room->sendCompulsoryTriggerLog(player, this);

        if (lose > 0)
            player->drawCards(1, objectName());
        if (lose > 1) {
            DamageStruct damage = data.value<DamageStruct>();
            damage.damage++;
            data = QVariant::fromValue(damage);
        }
        if (lose > 2)
            room->recover(player, RecoverStruct("zhongjie", player));
        return false;
    }
};

class Liedan : public PhaseChangeSkill
{
public:
    Liedan() : PhaseChangeSkill("liedan")
    {
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive() && target->getPhase() == Player::Start;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (player->isDead()) return false;
            if (p->isDead() || !p->hasSkill(this) || p->getMark("&zhuangdan-SelfClear") > 0) continue;
            room->sendCompulsoryTriggerLog(p, this);
            int handpl = player->getHandcardNum(), handp = p->getHandcardNum(),
                hppl = player->getHp(), hpp = p->getHp(),
                equippl = player->getEquips().length(), equipp = p->getEquips().length(),
                num = 0;
            if (handp > handpl) num++;
            if (hpp > hppl) num++;
            if (equipp > equippl) num++;
            p->drawCards(num, objectName());
            if (num == 3 && p->isAlive() && p->getMaxHp() < 8)
                room->gainMaxHp(p, 1, objectName());
            else if (num == 0 && p->isAlive()) {
                room->loseHp(HpLostStruct(p, 1, objectName(), p));
                if (p->isAlive()) p->gainMark("&xhjldlie");
            }
        }
		if(player->hasSkill(this)&&player->getMark("&zhuangdan-SelfClear")<1&&player->getMark("&xhjldlie")>4){
			room->sendCompulsoryTriggerLog(player, "liedan", true, true);
			room->killPlayer(player);
		}
        return false;
    }
};

class Zhuangdan : public TriggerSkill
{
public:
    Zhuangdan() : TriggerSkill("zhuangdan")
    {
        events << EventPhaseChanging;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool isMaxHandcardnumPlayer(ServerPlayer *player) const
    {
        Room *room = player->getRoom();
        int hand = player->getHandcardNum();
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->getHandcardNum() >= hand)
                return false;
        }
        return true;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->isDead() || !p->hasSkill(this) || !isMaxHandcardnumPlayer(p)) continue;
            room->sendCompulsoryTriggerLog(p, this);
            room->setPlayerMark(p, "&zhuangdan-SelfClear", 1);
        }
        return false;
    }
};

class Cangchu : public TriggerSkill
{
public:
    Cangchu() : TriggerSkill("cangchu")
    {
        events << GameStart << CardsMoveOneTime;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == GameStart) {
            room->sendCompulsoryTriggerLog(player, objectName(), true, true);
            player->gainMark("&ccliang", qMin(3, room->alivePlayerCount()));
        } else {
            if (room->getTag("FirstRound").toBool()) return false;
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.to && move.to->isAlive() && move.to_place == Player::PlaceHand && move.to->getMark("cangchu-Clear") <= 0
				&& !move.to->hasFlag("CurrentPlayer") && move.to == player && room->hasCurrent()) {
                int mark = player->getMark("&ccliang");
                if (mark >= room->alivePlayerCount()) return false;
                room->sendCompulsoryTriggerLog(player, objectName(), true, true);
                room->addPlayerMark(player, "cangchu-Clear");
                player->gainMark("&ccliang");
            }
        }
        return false;
    }
};

class CangchuKeep : public MaxCardsSkill
{
public:
    CangchuKeep() : MaxCardsSkill("#cangchu-keep")
    {
    }

    int getExtra(const Player *target) const
    {
        if (target->hasSkill("cangchu"))
            return target->getMark("&ccliang");
        return 0;
    }
};

class Liangying : public PhaseChangeSkill
{
public:
    Liangying() : PhaseChangeSkill("liangying")
    {
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Discard) return false;
        int mark = player->getMark("&ccliang");
        if (mark <= 0 || !player->askForSkillInvoke(objectName())) return false;
        room->broadcastSkillInvoke(objectName());

        QStringList nums;
        for (int i = 1; i <= mark; i++)
            nums << QString::number(i);

        QString num = room->askForChoice(player, objectName(), nums.join("+"));
        player->drawCards(num.toInt(), objectName());
        if (player->isDead() || player->isKongcheng()) return false;

        QList<ServerPlayer *> alives = room->getAlivePlayers(), tos;
        while (!alives.isEmpty()) {
            if (player->isDead() || player->isKongcheng() || alives.isEmpty()) break;
            if (tos.length() >= num.toInt()) break;
            QList<int> hands = player->handCards();
            ServerPlayer *to = room->askForYiji(player, hands, objectName(), false, false, false, 1, alives, CardMoveReason(), "liangying-give");
            tos << to;
            alives.removeOne(to);
            room->addPlayerMark(to, "liangying-Clear");
        }

        foreach (ServerPlayer *p, room->getAllPlayers(true)) {
            if (p->getMark("liangying-Clear") > 0)
                room->setPlayerMark(p, "liangying-Clear", 0);
        }
        return false;
    }
};

class Shishou : public TriggerSkill
{
public:
    Shishou() : TriggerSkill("shishou")
    {
        events << CardUsed << Damaged << EventPhaseStart;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == CardUsed) {
            const Card *card = data.value<CardUseStruct>().card;
            if (!card->isKindOf("Analeptic")) return false;
            if (player->getMark("&ccliang") <= 0) return false;
            room->sendCompulsoryTriggerLog(player, objectName(), true, true);
            player->loseMark("&ccliang");
        } else if (event == Damaged) {
            DamageStruct damage = data.value<DamageStruct>();
            if (damage.nature != DamageStruct::Fire) return false;
            int lose = qMin(player->getMark("&ccliang"), damage.damage);
            if (lose <= 0) return false;
            room->sendCompulsoryTriggerLog(player, objectName(), true, true);
            player->loseMark("&ccliang");
        } else {
            if (player->getPhase() != Player::Start) return false;
            if (player->getMark("&ccliang") > 0) return false;
            room->sendCompulsoryTriggerLog(player, objectName(), true, true);
            room->loseHp(HpLostStruct(player, 1, objectName(), player));
        }
        return false;
    }
};

LiushiCard::LiushiCard()
{
    will_throw = false;
    handling_method = Card::MethodNone;
}

bool LiushiCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    Slash *slash = new Slash(NoSuit, 0);
    slash->setSkillName("_liushi");
    slash->deleteLater();
    return targets.isEmpty()&&!Self->isLocked(slash)&&Self->canSlash(to_select, slash, false);
}

void LiushiCard::onEffect(CardEffectStruct &effect) const
{
    Room *room = effect.from->getRoom();
    CardMoveReason reason(CardMoveReason::S_REASON_PUT, effect.from->objectName(), "liushi", "");
    room->moveCardTo(this, NULL, Player::DrawPile, reason, true);
    if (effect.from->isDead() || effect.to->isDead()) return;
    Slash *slash = new Slash(NoSuit, 0);
    slash->setSkillName("_liushi");
    slash->deleteLater();
    room->setCardFlag(slash, "liushi_slash");
    room->useCard(CardUseStruct(slash, effect.from, effect.to));
}

class LiushiVS : public OneCardViewAsSkill
{
public:
    LiushiVS() : OneCardViewAsSkill("liushi")
    {
        filter_pattern = ".|heart";
    }

    const Card *viewAs(const Card *originalCard) const
    {
        LiushiCard *c = new LiushiCard;
        c->addSubcard(originalCard);
        return c;
    }
};

class Liushi : public TriggerSkill
{
public:
    Liushi() : TriggerSkill("liushi")
    {
        events << DamageComplete;
        view_as_skill = new LiushiVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (!damage.card || !damage.card->isKindOf("Slash")
			|| (!damage.card->getSkillNames().contains(objectName()) && !damage.card->hasFlag("liushi_slash"))) return false;
        int n = player->tag["LiushiDamage"].toInt();
        player->tag["LiushiDamage"] = ++n;
        room->addMaxCards(player, -1, false);
        room->setPlayerMark(player, "&liushi", n);
        return false;
    }
};

class Zhanwan : public TriggerSkill
{
public:
    Zhanwan() : TriggerSkill("zhanwan")
    {
        events << EventPhaseEnd;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->getPhase() == Player::Discard && target->tag["LiushiDamage"].toInt() > 0
			&& target->getMark("liushi_num-Clear") > 0;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->isDead() || !p->hasSkill(this)) continue;
            int mark = player->getMark("liushi_num-Clear");
            if (mark <= 0) return false;
            room->sendCompulsoryTriggerLog(p, objectName(), true, true);
            p->drawCards(mark, objectName());
            int n = player->tag["LiushiDamage"].toInt();
            room->addMaxCards(player, n, false);
            player->tag.remove("LiushiDamage");
            room->setPlayerMark(player, "&liushi", 0);
        }
        return false;
    }
};

class ZhanwanMove : public TriggerSkill
{
public:
    ZhanwanMove() : TriggerSkill("#zhanwan-move")
    {
        events << CardsMoveOneTime;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (!move.from || move.from->isDead() || move.from->getPhase() != Player::Discard) return false;
        if ((move.reason.m_reason & CardMoveReason::S_MASK_BASIC_REASON) == CardMoveReason::S_REASON_DISCARD) {
            ServerPlayer *from = room->findChild<ServerPlayer *>(move.from->objectName());
            if (!from || from->isDead()) return false;
            room->addPlayerMark(from, "liushi_num-Clear", move.card_ids.length());
        }
        return false;
    }
};

class Xuhe : public TriggerSkill
{
public:
    Xuhe() :TriggerSkill("xuhe")
    {
        events << EventPhaseStart << EventPhaseEnd;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (player->getPhase() != Player::Play) return false;
        if (event == EventPhaseStart) {
            if (!player->askForSkillInvoke(this)) return false;
            room->broadcastSkillInvoke(objectName());
            room->loseMaxHp(player, 1, "xuhe");
            if (player->isDead()) return false;

            QStringList choices;
            QList<ServerPlayer *> players;
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (player->distanceTo(p) <= 1)
                    players << p;
            }
            if (players.isEmpty()) return false;

            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (player->distanceTo(p) <= 1 && player->canDiscard(p, "he")) {
                    choices << "discard";
                    break;
                }
            }
            choices << "draw";
            if (room->askForChoice(player, objectName(), choices.join("+")) == "discard") {
                foreach (ServerPlayer *p, players) {
                    if (player->isDead()) return false;
                    if (p->isAlive() && player->distanceTo(p) <= 1 && player->canDiscard(p, "he")) {
                        int card_id = room->askForCardChosen(player, p, "he", objectName(), false, Card::MethodDiscard);
                        room->throwCard(card_id, objectName(), p, player);
                    }
                }
            } else {
                room->drawCards(players, 1, objectName());
            }

        } else {
            int maxhp = player->getMaxHp();
            bool invoke = false;
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (p->getMaxHp() > maxhp) {
                    invoke = true;
                    break;
                }
            }
            if (!invoke) return false;
            room->sendCompulsoryTriggerLog(player, this);
            room->gainMaxHp(player, 1, objectName());

            QStringList choices;
            if (player->isWounded())
                choices << "recover";
            choices << "selfdraw";
            QString choice = room->askForChoice(player, objectName(), choices.join("+"));
            if (choice == "recover")
                room->recover(player, RecoverStruct("xuhe", player));
            else
                player->drawCards(2, objectName());
        }
        return false;
    }
};

TenyearKuangfuCard::TenyearKuangfuCard()
{
}

bool TenyearKuangfuCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && Self->canDiscard(to_select, "e");
}

void TenyearKuangfuCard::onEffect(CardEffectStruct &effect) const
{
    if (effect.to->getEquips().isEmpty()) return;
    Room *room = effect.from->getRoom();
    int card_id = room->askForCardChosen(effect.from, effect.to, "e", "tenyearkuangfu", false, Card::MethodDiscard);
    room->throwCard(card_id, "tenyearkuangfu", effect.to, effect.from);
    if (effect.from->isDead()) return;
    Slash *slash = new Slash(Card::NoSuit, 0);
    slash->setSkillName("_tenyearkuangfu");
    slash->deleteLater();
    QList<ServerPlayer *> targets;
    foreach (ServerPlayer *p, room->getOtherPlayers(effect.from)) {
        if (effect.from->canSlash(p, slash, false))
            targets << p;
    }
    if (targets.isEmpty()) return;
    if (!room->askForUseCard(effect.from, "@@tenyearkuangfu!", "@tenyearkuangfu")) {
        ServerPlayer *target = targets.at(qrand() % targets.length());
        room->useCard(CardUseStruct(slash, effect.from , target), false);
    }
    bool damage = effect.from->getMark("tenyearkuangfu_damage-Clear") > 0;
    room->setPlayerMark(effect.from, "tenyearkuangfu_damage-Clear", 0);
    if (effect.to == effect.from && damage)
        effect.from->drawCards(2, "tenyearkuangfu");
    else if (effect.to != effect.from && !damage)
        room->askForDiscard(effect.from, "tenyearkuangfu", 2, 2);
}

class TenyearKuangfuVS : public ZeroCardViewAsSkill
{
public:
    TenyearKuangfuVS() : ZeroCardViewAsSkill("tenyearkuangfu")
    {
        response_pattern = "@@tenyearkuangfu!";
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("TenyearKuangfuCard");
    }

    const Card *viewAs() const
    {
        if (Sanguosha->currentRoomState()->getCurrentCardUsePattern() == "@@tenyearkuangfu!") {
            Slash *slash = new Slash(Card::NoSuit, 0);
            slash->setSkillName("_tenyearkuangfu");
            return slash;
        }
        return new TenyearKuangfuCard;
    }
};

class TenyearKuangfu : public TriggerSkill
{
public:
    TenyearKuangfu() : TriggerSkill("tenyearkuangfu")
    {
        events << PreCardUsed << Damage;
        view_as_skill = new TenyearKuangfuVS;
    }

    int getPriority(TriggerEvent) const
    {
        return 5;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == PreCardUsed) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->getSkillNames().contains("tenyearkuangfu") && !use.card->isKindOf("SkillCard")){
				use.m_addHistory = false;
				data = QVariant::fromValue(use);
			}
        } else {
            DamageStruct damage = data.value<DamageStruct>();
            if (damage.card && damage.card->getSkillNames().contains("tenyearkuangfu") && !damage.card->isKindOf("SkillCard"))
                room->setPlayerMark(player, "tenyearkuangfu_damage-Clear", 1);
        }
        return false;
    }
};

class Silve : public TriggerSkill
{
public:
    Silve() : TriggerSkill("silve")
    {
        events << GameStart << Damage << Damaged;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if(event==GameStart&&player->hasSkill(this)){
			ServerPlayer *to = room->askForPlayerChosen(player,room->getOtherPlayers(player),objectName(),"silve0:");
			if(to){
				QList<ServerPlayer *> ps;
				ps << player;
				room->doAnimate(1, player->objectName(), to->objectName(),ps);
				player->skillInvoked(this,-1);
				room->setPlayerMark(to,"&silve+#"+player->objectName(),1,ps);
			}
		}else if(event==Damage){
            DamageStruct damage = data.value<DamageStruct>();
			foreach (ServerPlayer *p, room->getAllPlayers()) {
				if (p->isDead() || !p->hasSkill(this)) continue;
				if (player->getMark("&silve+#"+p->objectName())<1) continue;
				if (p->getMark(damage.to->objectName()+"silve-Clear")>0) continue;
				if(damage.to->getCardCount()>0&&p->askForSkillInvoke(this,data)){
					room->broadcastSkillInvoke(objectName(),-1,p);
					p->addMark(damage.to->objectName()+"silve-Clear");
					int id = room->askForCardChosen(p,damage.to,"he",objectName());
					if(id>=0) room->obtainCard(p,id,false);
				}
			}
		}else if(event==Damaged){
            DamageStruct damage = data.value<DamageStruct>();
			foreach (ServerPlayer *p, room->getAllPlayers()) {
				if (player->getMark("&silve+#"+p->objectName())<1) continue;
				if (p->isDead() || !p->hasSkill(this)) continue;
				room->sendCompulsoryTriggerLog(p,this);
				if(!damage.from||damage.from->isDead()||!room->askForUseSlashTo(p,damage.from,"silve1:"+damage.from->objectName())){
					QList<int> ids = p->handCards();
					qShuffle(ids);
					foreach (int id, ids) {
						if(p->canDiscard(p,id)){
							room->throwCard(id,objectName(),p);
							break;
						}
					}
				}
			}
		}
        return false;
    }
};

ShuaijieCard::ShuaijieCard()
{
    target_fixed = true;
}

void ShuaijieCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    room->removePlayerMark(source, "@shuaijieMark");
    room->doSuperLightbox(source, "shuaijie");
	room->loseMaxHp(source,1,"shuaijie");
	bool has = false;
	foreach(ServerPlayer *p, room->getAllPlayers(source)) {
		if (p->getMark("&silve+#"+source->objectName())<1) continue;
		room->setPlayerMark(p, "&silve+#"+source->objectName(), 0);
		if(source->getHp()>p->getHp()&&source->getEquips().length()>p->getEquips().length()){
			has = true;
            DummyCard *dummy = new DummyCard;
			for (int i = 0; i < 3; i++) {
				if(dummy->subcardsLength()>=p->getCardCount()) break;
				int id = room->askForCardChosen(source,p,"he","shuaijie",false,Card::MethodNone,dummy->getSubcards());
				if (id>=0) dummy->addSubcard(id);
				else break;
			}
			if(dummy->subcardsLength()>0)
				room->obtainCard(source,dummy,false);
			delete dummy;
		}
    }
	if(!has){
		DummyCard *dummy = new DummyCard;
		QStringList types;
		foreach(int id, room->getDrawPile()) {
			if(!types.contains(Sanguosha->getCard(id)->getType())){
				types.append(Sanguosha->getCard(id)->getType());
				dummy->addSubcard(id);
			}
		}
		if(dummy->subcardsLength()>0)
			room->obtainCard(source,dummy,false);
		delete dummy;
	}
	room->setPlayerMark(source, "&silve+#"+source->objectName(), 1);
}

class ShuaijieVS : public ZeroCardViewAsSkill
{
public:
    ShuaijieVS() : ZeroCardViewAsSkill("shuaijie")
    {
        response_pattern = "@@shuaijie";
        frequency = Limited;
        limit_mark = "@shuaijieMark";
    }

    bool isEnabledAtPlay(const Player *player) const
    {
		bool has = false;
		foreach(const Player *p, player->getAliveSiblings()) {
			if (p->getMark("&silve+#"+player->objectName())<1) continue;
			if(player->getHp()>p->getHp()&&player->getEquips().length()>p->getEquips().length())
				return player->getMark("@shuaijieMark")>0;
			has = true;
		}
		return !has&&player->getMark("@shuaijieMark")>0;
    }

    const Card *viewAs() const
    {
        return new ShuaijieCard;
    }
};

QianzhengCard::QianzhengCard()
{
    will_throw = false;
    target_fixed = true;
    mute = true;
    handling_method = Card::MethodNone;
}

void QianzhengCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
	LogMessage log;
	log.type = "#UseCard_Recast";
	log.from = source;
	log.card_str = toString();
	room->sendLog(log);

	CardMoveReason reason(CardMoveReason::S_REASON_RECAST, source->objectName());
	reason.m_skillName = getSkillName();
	room->moveCardTo(this, NULL, Player::DiscardPile, reason, true);
	source->drawCards(2, "recast");
}

class Qianzhengvs : public ViewAsSkill
{
public:
    Qianzhengvs() : ViewAsSkill("qianzheng")
    {
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        return selected.length()<2 && !Self->isCardLimited(to_select,Card::MethodRecast);
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (cards.length()<2) return NULL;
        QianzhengCard *card = new QianzhengCard();
        card->addSubcards(cards);
        return card;
    }

    bool isEnabledAtPlay(const Player *) const
    {
        return false;
    }

    bool isEnabledAtResponse(const Player *, const QString &pattern) const
    {
        return pattern.startsWith("@@qianzheng");
    }
};

class Qianzheng : public TriggerSkill
{
public:
    Qianzheng() :TriggerSkill("qianzheng")
    {
        events << TargetConfirming << CardsMoveOneTime;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == TargetConfirming) {
			CardUseStruct use = data.value<CardUseStruct>();
			if(use.card->isKindOf("Slash")||use.card->isNDTrick()){
				if (use.from!=player&&player->getMark("qianzheng-Clear")<2){
					const Card*dc = room->askForUseCard(player,"@@qianzheng","@qianzheng-recast:"+use.card->objectName(),-1,Card::MethodRecast);
					if(dc){
						player->addMark("qianzheng-Clear");
						foreach(int id, dc->getSubcards()) {
							if(Sanguosha->getCard(id)->getType()==use.card->getType())
								return false;
						}
						player->tag["qianzhengCard"] = use.card->toString();
					}
				}
			}
        } else {
			CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
			if(move.reason.m_reason != CardMoveReason::S_REASON_USE||move.to_place!=Player::DiscardPile) return false;
			if(move.reason.m_useStruct.card->toString()==player->tag["qianzhengCard"].toString()){
				player->tag.remove("qianzhengCard");
				if(room->getCardPlace(move.reason.m_useStruct.card->getEffectiveId())==Player::DiscardPile
				&&player->askForSkillInvoke(this,"qianzheng",false)){
					room->obtainCard(player,move.reason.m_useStruct.card,false);
				}
			}
        }
        return false;
    }
};

class Shuangrui : public TriggerSkill
{
public:
    Shuangrui() :TriggerSkill("shuangrui")
    {
        events << EventPhaseStart << ConfirmDamage;
		waked_skills = "shaxue,shouxing";
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if(player->getPhase()==Player::Start&&player->hasSkill(this)){
				QList<ServerPlayer *>tos;
				foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
					if(player->canSlash(p,false))
						tos << p;
				}
				ServerPlayer *tp = room->askForPlayerChosen(player,tos,objectName(),"shuangrui0",true,true);
				if(tp){
					player->peiyin(this);
					Card*dc = Sanguosha->cloneCard("slash");
					dc->setSkillName("_shuangrui");
					if(player->inMyAttackRange(tp)){
						player->addMark("shuangrui_shaxue");
						room->acquireSkill(player,"shaxue");
						room->setCardFlag(dc, "shuangrui_shaxue");
					}else{
						player->addMark("shuangrui_shouxing");
						room->acquireSkill(player,"shouxing");
						room->setCardFlag(dc, "SlashNoRespond");
					}
					room->useCard(CardUseStruct(dc,player,tp));
					dc->deleteLater();
				}
			}else if(player->getPhase()==Player::NotActive){
				if(player->getMark("shuangrui_shaxue")>0){
					player->setMark("shuangrui_shaxue",0);
					room->detachSkillFromPlayer(player,"shaxue");
				}
				if(player->getMark("shuangrui_shouxing")>0){
					player->setMark("shuangrui_shouxing",0);
					room->detachSkillFromPlayer(player,"shouxing");
				}
			}
        }else{
            DamageStruct damage = data.value<DamageStruct>();
			if(damage.card&&damage.card->hasFlag("shuangrui_shaxue")){
				player->damageRevises(data,1);
			}
		}
        return false;
    }
};

FuxieCard::FuxieCard()
{
}

bool FuxieCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && Self!=to_select;
}

void FuxieCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const
{
	if(subcardsLength()<1){
		QStringList skills;
		foreach (const Skill *s, source->getVisibleSkillList()) {
			if(s->isAttachedLordSkill()) continue;
			skills << s->objectName();
		}
		QString choice = room->askForChoice(source,"fuxie",skills.join("+"));
		room->detachSkillFromPlayer(source,choice);
	}
	foreach (ServerPlayer *p, targets) {
		room->askForDiscard(p,"fuxie",2,2);
	}
}

class Fuxie : public ViewAsSkill
{
public:
    Fuxie() : ViewAsSkill("fuxie")
    {
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        return selected.isEmpty()&&to_select->isKindOf("Armor")
		&&!Self->isJilei(to_select);
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        Card *card = new FuxieCard();
        card->addSubcards(cards);
        return card;
    }

    bool isEnabledAtPlay(const Player *) const
    {
        return true;
    }
};

class Shaxue : public TriggerSkill
{
public:
    Shaxue() :TriggerSkill("shaxue")
    {
        events << Damage;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == Damage) {
            DamageStruct damage = data.value<DamageStruct>();
			if(damage.to!=player&&damage.to->isAlive()&&player->askForSkillInvoke(this)){
				player->peiyin(this);
				player->drawCards(2,objectName());
				int n = player->distanceTo(damage.to);
				room->askForDiscard(player,objectName(),n,n,false,true);
			}
		}
        return false;
    }
};

ShouxingCard::ShouxingCard()
{
    handling_method = Card::MethodUse;
}

bool ShouxingCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
	if(targets.isEmpty()&&!Self->inMyAttackRange(to_select)&&Self->distanceTo(to_select)==subcardsLength()){
		Card*dc = Sanguosha->cloneCard("slash");
		dc->setSkillName("shouxing");
		dc->addSubcards(subcards);
		dc->deleteLater();
		return Self->canSlash(to_select,dc,false);
	}
	return false;
}

const Card *ShouxingCard::validate(CardUseStruct &card_use) const
{
    card_use.m_addHistory = false;
	Card *c = Sanguosha->cloneCard("slash");
    c->addSubcards(subcards);
    c->setSkillName("shouxing");
	c->deleteLater();
    return c;
}

class Shouxing : public ViewAsSkill
{
public:
    Shouxing() : ViewAsSkill("shouxing")
    {
    }

    bool viewFilter(const QList<const Card *> &, const Card *) const
    {
        return true;
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        Card *card = new ShouxingCard();
        card->addSubcards(cards);
        return card;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getCardCount()>0&&Slash::IsAvailable(player);
    }
};

PingzhiCard::PingzhiCard()
{
}

bool PingzhiCard::targetFilter(const QList<const Player *> &targets, const Player *to, const Player *) const
{
    return targets.isEmpty()&&!to->isKongcheng();
}

void PingzhiCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const
{
	foreach (ServerPlayer *p, targets) {
		int id = room->doGongxin(source,p,p->handCards(),"pingzhi");
		room->showCard(p,id);
		if(source->getChangeSkillState("pingzhi")==1){
			room->setChangeSkillState(source, "pingzhi", 2);
			if(source->canDiscard(p,id)){
				room->throwCard(id,"pingzhi",source);
				Card*dc = Sanguosha->cloneCard("FireAttack");
				dc->setSkillName("_pingzhi");
				dc->addMark("PingzhiCard");
				if(p->canUse(dc,source)){
					room->useCard(CardUseStruct(dc,p,source));
					if(dc->getMark("PingzhiCard")>0){
						room->addPlayerHistory(source,"PingzhiCard",-1);
					}
				}
				dc->deleteLater();
			}
		}else{
			room->setChangeSkillState(source, "pingzhi", 1);
			const Card*c = Sanguosha->getCard(id);
			c->addMark("PingzhiCard");
			if(c->isAvailable(p)&&room->askForUseCard(p,c->toString()+"!","pingzhi0:"+c->objectName())){
				if(c->getMark("PingzhiCard")<1){
					room->addPlayerHistory(source,"PingzhiCard",-1);
				}
			}
			c->removeMark("PingzhiCard");
		}
	}
}

class PingzhiVs : public ZeroCardViewAsSkill
{
public:
    PingzhiVs() : ZeroCardViewAsSkill("pingzhi")
    {
        change_skill = true;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
		return player->usedTimes("PingzhiCard")<1;
    }

    const Card *viewAs() const
    {
        return new PingzhiCard;
    }
};

class Pingzhi : public TriggerSkill
{
public:
    Pingzhi() :TriggerSkill("pingzhi")
    {
        events << DamageDone;
		view_as_skill = new PingzhiVs;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }
    bool trigger(TriggerEvent event, Room *, ServerPlayer *, QVariant &data) const
    {
        if (event == DamageDone) {
            DamageStruct damage = data.value<DamageStruct>();
			if(damage.card){
				damage.card->removeMark("PingzhiCard");
			}
		}
        return false;
    }
};

class Gangjian : public TriggerSkill
{
public:
    Gangjian() :TriggerSkill("gangjian")
    {
        events << ShowCards << EventPhaseChanging << DamageDone;
        frequency = Compulsory;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }
    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if(event == ShowCards) {
			QVariantList ids = player->tag["gangjianIds"].toList();
			foreach (QVariant t, data.toList()) {
				if(ids.contains(t)) continue;
				ids.append(t);
			}
			player->tag["gangjianIds"] = ids;
        }else if (event == DamageDone) {
			player->addMark("gangjianDamage-Clear");
		}else{
			if(data.value<PhaseChangeStruct>().to==Player::NotActive){
				QVariantList ids = player->tag["gangjianIds"].toList();
				player->tag.remove("gangjianIds");
				if(player->getMark("gangjianDamage-Clear")<1&&player->hasSkill(this)){
					room->sendCompulsoryTriggerLog(player,this);
					player->drawCards(qMin(5,ids.length()),objectName());
				}
			}
		}
        return false;
    }
};

class Guyin : public TriggerSkill
{
public:
    Guyin() :TriggerSkill("guyin")
    {
        events << DrawNCards << CardsMoveOneTime;
        frequency = Compulsory;
    }
    int getPriority(TriggerEvent event) const
    {
        if(event == DrawNCards)
			return 3;
		return 2;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }
    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if(event == DrawNCards) {
            DrawStruct draw = data.value<DrawStruct>();
			if (draw.reason!="InitialHandCards") return false;
			foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
				if(p->hasSkill(this))
					draw.num++;
			}
			if(player->hasSkill(this)){
				room->sendCompulsoryTriggerLog(player,this);
				draw.num = 0;
			}
			data.setValue(draw);
		}else{
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
			if(move.from&&move.to_place==Player::DiscardPile&&player->hasSkill(this)){
				if((move.reason.m_reason&CardMoveReason::S_MASK_BASIC_REASON)==CardMoveReason::S_REASON_DISCARD
				||move.reason.m_reason==CardMoveReason::S_REASON_USE){
					QVariantList ids = move.from->property("InitialHandCards").toList();
					if(ids.isEmpty()) return false;
					foreach (int id, move.card_ids) {
						if(ids.contains(QVariant(id))){
							room->sendCompulsoryTriggerLog(player,this);
							player->drawCards(1,objectName());
							break;
						}
					}
				}
			}
		}
        return false;
    }
};

PingluCard::PingluCard()
{
	target_fixed = true;
}

void PingluCard::onUse(Room *room, CardUseStruct &use) const
{
	foreach (ServerPlayer *p, room->getAlivePlayers()) {
		if(use.from->inMyAttackRange(p)) use.to << p;
	}
	SkillCard::onUse(room,use);
}

void PingluCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const
{
	foreach (ServerPlayer *p, targets) {
		int id = p->getRandomHandCardId();
		if(id>-1){
			room->obtainCard(source,id,false);
			if(source->handCards().contains(id))
				room->setCardTip(id,"pinglu");
		}
	}
}

class Pinglu : public ZeroCardViewAsSkill
{
public:
    Pinglu() : ZeroCardViewAsSkill("pinglu")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
		foreach (const Card *h, player->getHandcards()) {
			if(h->hasTip("pinglu"))
				return false;
		}
		return true;
    }

    const Card *viewAs() const
    {
        return new PingluCard;
    }
};

class TyZhangji : public TriggerSkill
{
public:
    TyZhangji() :TriggerSkill("tyzhangji")
    {
        events << TargetSpecifying;
        frequency = Compulsory;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }
    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == TargetSpecifying) {
			CardUseStruct use = data.value<CardUseStruct>();
			if(use.card->getTypeId()>0&&use.to.length()>1){
				foreach(ServerPlayer *tp, use.to) {
					if(tp->hasSkill(this)){
						room->sendCompulsoryTriggerLog(player,this);
						use.to.removeOne(tp);
						use.to.prepend(tp);
						data.setValue(use);
						tp->drawCards(use.to.length()-1,objectName());
					}
				}
			}
        }
        return false;
    }
};

TyZhenguiCard::TyZhenguiCard()
{
    handling_method = Card::MethodNone;
	will_throw = false;
}

bool TyZhenguiCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
	return targets.isEmpty()&&Self!=to_select;
}

void TyZhenguiCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const
{
	foreach (ServerPlayer *p, targets) {
		room->giveCard(source,p,this,"tyzhengui");
		p->addMark("tyzhenguiTarget");
		foreach (int id, subcards) {
			if(p->handCards().contains(id))
				room->setCardFlag(id,"tyzhengui");
		}
	}
}

class TyZhenguiVs : public ViewAsSkill
{
public:
    TyZhenguiVs() : ViewAsSkill("tyzhengui")
    {
    }

    bool viewFilter(const QList<const Card *> &cards, const Card *) const
    {
        return cards.length()<Self->getMaxHp();
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if(cards.isEmpty()) return NULL;
		Card *card = new TyZhenguiCard();
        card->addSubcards(cards);
        return card;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getCardCount()>0&&player->usedTimes("TyZhenguiCard")<1;
    }
};

class TyZhengui : public TriggerSkill
{
public:
    TyZhengui() :TriggerSkill("tyzhengui")
    {
        events << CardFinished << HpRecover;
        view_as_skill = new TyZhenguiVs;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->getMark("tyzhenguiTarget")>0;
    }
    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == CardFinished) {
			CardUseStruct use = data.value<CardUseStruct>();
			if(use.card->getTypeId()<1) return false;
        }
		player->setMark("tyzhenguiTarget",0);
		room->showAllCards(player);
		int n = 0;
		foreach (const Card *h, player->getHandcards()) {
			if(h->hasFlag("tyzhengui")) n++;
		}
		if(n>0)
			room->loseHp(player,n,true,player,objectName());
        return false;
    }
};

class Dufeng : public TriggerSkill
{
public:
    Dufeng() :TriggerSkill("dufeng")
    {
        events << EventPhaseStart;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (event == EventPhaseStart) {
			if(player->getPhase()==Player::Play&&player->askForSkillInvoke(this)){
				player->peiyin(this);
				QStringList choices;
				choices << "dufeng1";
				for (int i = 0; i < 5; i++) {
					if(player->hasEquipArea(i))
						choices << QString("dufeng2=EquipArea%1").arg(i);
				}
				QString choice = room->askForChoice(player,objectName(),choices.join("+"));
				if(choice=="dufeng1")
					room->loseHp(player,1,true,player,objectName());
				else{
					choice = choice.split("ea").last();
					player->throwEquipArea(choice.toInt());
				}
				int n = player->getLostHp();
				for (int i = 0; i < 5; i++) {
					if(!player->hasEquipArea(i))
						n++;
				}
				n = qMin(n,player->getMaxHp());
				player->drawCards(n,objectName());
				room->setPlayerMark(player,"&dufeng",n);
			}
		}
        return false;
    }
};

class DufengRange : public AttackRangeSkill
{
public:
    DufengRange() : AttackRangeSkill("#DufengRange")
    {
    }

    int getFixed(const Player *target, bool) const
    {
        if(target->getMark("&dufeng")>0)
			return target->getMark("&dufeng");
		return -1;
    }
};

YanzuoCard::YanzuoCard()
{
    will_throw = false;
    target_fixed = true;
    handling_method = Card::MethodNone;
}

void YanzuoCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
	source->addToPile("yanzuo",this);
	QStringList choices;
	foreach (int id, source->getPile("yanzuo")) {
		const Card*c = Sanguosha->getCard(id);
		if(choices.contains(c->objectName())) continue;
		Card*dc = Sanguosha->cloneCard(c->objectName());
		dc->deleteLater();
		if(dc->isAvailable(source))
			choices << c->objectName();
	}
	if(choices.isEmpty()) return;
	QString choice = room->askForChoice(source,"yanzuo",choices.join("+"));
	room->setPlayerProperty(source,"yanzuoCard",choice);
	room->askForUseCard(source,"@@yanzuo!","yanzuo0:"+choice);
}

class Yanzuo : public ViewAsSkill
{
public:
    Yanzuo() : ViewAsSkill("yanzuo")
    {
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        if(Sanguosha->getCurrentCardUsePattern().contains("@@yanzuo"))
			return false;
        if(selected.isEmpty()){
			if(to_select->isKindOf("BasicCard")||to_select->isNDTrick()){
				Card*dc = Sanguosha->cloneCard(to_select->objectName());
				dc->deleteLater();
				if(dc->isAvailable(Self))
					return true;
			}
			foreach (int id, Self->getPile("yanzuo")) {
				const Card*c = Sanguosha->getCard(id);
				Card*dc = Sanguosha->cloneCard(c->objectName());
				dc->deleteLater();
				if(dc->isAvailable(Self))
					return true;
			}
		}
		return false;
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if(Sanguosha->getCurrentCardUsePattern().contains("@@yanzuo")){
			Card*dc = Sanguosha->cloneCard(Self->property("yanzuoCard").toString());
			dc->setSkillName("_yanzuo");
			return dc;
		}
		if (cards.isEmpty()) return NULL;
        Card *card = new YanzuoCard();
        card->addSubcards(cards);
        return card;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getCardCount()>0&&player->usedTimes("YanzuoCard")<=player->getMark("YanzuoUse");
    }

    bool isEnabledAtResponse(const Player *, const QString &pattern) const
    {
        return pattern.contains("@@yanzuo");
    }
};

class Zhuyin : public TriggerSkill
{
public:
    Zhuyin() :TriggerSkill("zhuyin")
    {
        events << TargetConfirmed;
        frequency = Compulsory;
    }
    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == TargetConfirmed) {
			CardUseStruct use = data.value<CardUseStruct>();
			if(use.card->isKindOf("Slash")||use.card->isNDTrick()){
				if(use.to.contains(player)){
					Card*dc = dummyCard();
					foreach (int id, player->getPile("yanzuo")) {
						const Card*c = Sanguosha->getCard(id);
						if(c->sameNameWith(use.card))
							dc->addSubcard(id);
					}
					room->sendCompulsoryTriggerLog(player,this);
					if(dc->subcardsLength()>0){
						use.nullified_list << "_ALL_TARGETS";
						data.setValue(use);
						room->throwCard(dc,objectName(),player);
					}else{
						int n = qMin(3,player->getMark("yanzuo"));
						room->setPlayerMark(player,"YanzuoUse",n);
						QString new_translation = QString(Sanguosha->translate(":yanzuo1")).arg(n);
						room->changeTranslation(player,"yanzuo",new_translation,0);
						foreach (int id, room->getDrawPile()+room->getDiscardPile()) {
							const Card*c = Sanguosha->getCard(id);
							if(c->sameNameWith(use.card)){
								player->addToPile("yanzuo",c);
								break;
							}
						}
					}
				}
			}
        }
        return false;
    }
};

class Pijian : public TriggerSkill
{
public:
    Pijian() :TriggerSkill("pijian")
    {
        events << EventPhaseStart;
        frequency = Compulsory;
    }
    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (event == EventPhaseStart) {
			if(player->getPhase()==Player::Finish&&player->getPile("yanzuo").length()>=room->getPlayers().length()){
				room->sendCompulsoryTriggerLog(player,this);
				room->throwCard(player->getPile("yanzuo"),objectName(),player);
				if(player->isAlive()){
					ServerPlayer *tp = room->askForPlayerChosen(player,room->getAlivePlayers(),objectName(),"pijian0");
					room->doAnimate(1,player->objectName(),tp->objectName());
					room->damage(DamageStruct(objectName(),player,tp,2));
				}
			}
        }
        return false;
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

class Tianban : public TriggerSkill
{
public:
    Tianban() :TriggerSkill("tianban")
    {
        events << EventPhaseEnd << AfterDrawNCards;
    }
    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseEnd) {
			if(player->getPhase()==Player::Draw&&player->askForSkillInvoke(this)){
				player->peiyin(this);
				foreach (const Card*c, player->getHandcards()){
					if(c->hasTip("tianban"))
						room->setCardTip(c->getId(),"-tianban");
					else
						room->setCardTip(c->getId(),"tianban");
				}
			}
        }else{
			DrawStruct draw = data.value<DrawStruct>();
			if(draw.reason!="InitialHandCards") return false;
			foreach (const Card*c, player->getHandcards()){
				room->setCardTip(c->getId(),"tianban");
			}
		}
        return false;
    }
};

class TianbanLimit : public CardLimitSkill
{
public:
    TianbanLimit() : CardLimitSkill("#TianbanLimit")
    {
    }

    QString limitList(const Player *) const
    {
        return "ignore";
    }

    QString limitPattern(const Player *target,const Card *card) const
    {
        if (card->hasTip("tianban")&&target->hasSkill("tianban"))
            return card->toString();
        if (card->hasTip("tyjiaowei_xuan")&&target->hasSkill("tyjiaowei"))
            return card->toString();
        return "";
    }
};

class DiouVs : public ZeroCardViewAsSkill
{
public:
    DiouVs() : ZeroCardViewAsSkill("diou")
    {
		response_pattern = "@@diou";
    }

    bool isEnabledAtPlay(const Player *) const
    {
		return false;
    }

    const Card *viewAs() const
    {
		Card*dc = Sanguosha->cloneCard(Self->property("diouCard").toString());
		dc->setSkillName("_diou");
        return dc;
    }
};

class Diou : public TriggerSkill
{
public:
    Diou() :TriggerSkill("diou")
    {
        events << PreCardUsed << CardFinished;
		view_as_skill = new DiouVs;
    }
    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == PreCardUsed) {
            CardUseStruct use = data.value<CardUseStruct>();
			if(use.card->hasTip("tianban")){
				room->setCardFlag(use.card,"tianbanUse");
			}
		}else{
            CardUseStruct use = data.value<CardUseStruct>();
			if(use.card->hasFlag("tianbanUse")){
				QStringList ids;
				foreach (const Card*c, player->getHandcards()){
					if(!c->hasTip("tianban")) ids << c->toString();
				}
				if(ids.isEmpty()) return false;
				const Card*c = room->askForCard(player,ids.join(","),"diou0",data,Card::MethodNone);
				if(c){
					player->peiyin(this);
					room->showCard(player,c->getId());
					player->addMark("diouShow-Clear");
					if(player->getMark("diouShow-Clear")==1||c->sameNameWith(use.card)){
						player->drawCards(2,objectName());
					}
					Card*dc = Sanguosha->cloneCard(c->objectName());
					dc->deleteLater();
					if(player->isAlive()&&dc->isAvailable(player)){
						room->setPlayerProperty(player,"diouCard",c->objectName());
						room->askForUseCard(player,"@@diou","diou1:"+c->objectName());
					}
				}
			}
		}
        return false;
    }
};

ZhengyueCard::ZhengyueCard()
{
    will_throw = false;
    target_fixed = true;
    handling_method = Card::MethodNone;
}

void ZhengyueCard::onUse(Room *room, CardUseStruct &use) const
{
	room->moveCardTo(this,use.from,Player::PlaceTable);
	if(use.from->isAlive()) use.from->addToPile("yanzuo",subcards);
}

class ZhengyueVs : public ViewAsSkill
{
public:
    ZhengyueVs() : ViewAsSkill("zhengyue")
    {
		expand_pile = "zyzheng,#zhengyue";
    }

    bool viewFilter(const QList<const Card *> &, const Card *to_select) const
    {
		return Self->getPileName(to_select->getId()).contains("zheng");
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
		int n = qMax(Self->getPile("zyzheng").length(),Self->getPile("#zhengyue").length());
		if (cards.length()<n) return NULL;
        Card *card = new ZhengyueCard();
        card->addSubcards(cards);
        return card;
    }

    bool isEnabledAtPlay(const Player *) const
    {
        return false;
    }

    bool isEnabledAtResponse(const Player *, const QString &pattern) const
    {
        return pattern.contains("@@zhengyue");
    }
};

class Zhengyue : public TriggerSkill
{
public:
    Zhengyue() :TriggerSkill("zhengyue")
    {
        events << EventPhaseStart << CardFinished;
		view_as_skill = new ZhengyueVs;
    }
    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
			if(player->getPhase()==Player::RoundStart&&player->getPile("zyzheng").isEmpty()
				&&player->askForSkillInvoke(this)){
				player->peiyin(this);
				int n = room->askForChoice(player,objectName(),"1+2+3+4+5").toInt();
				QList<int>ids = room->getNCards(n);
				room->notifyMoveToPile(player,ids,"zhengyue");
				if(!room->askForUseCard(player,"@@zhengyue","zhengyue0:"))
					player->addToPile("zyzheng",ids);
				room->notifyMoveToPile(player,ids,"zhengyue",Player::DrawPile,false);
			}
		}else{
            CardUseStruct use = data.value<CardUseStruct>();
			if(use.card->getTypeId()<1) return false;
			QList<int>ids = player->getPile("zyzheng");
			if(ids.isEmpty()) return false;
			const Card*c = Sanguosha->getCard(ids.first());
			if(c->sameNameWith(use.card)||c->getSuit()==use.card->getSuit()||c->getNumber()==c->getNumber()){
				room->throwCard(c,objectName(),player);
				player->drawCards(2,objectName());
			}else if(ids.length()<5&&!room->getCardOwner(use.card->getEffectiveId())){
				player->addToPile("zyzheng",use.card);
				if(player->isAlive())
					room->askForUseCard(player,"@@zhengyue","zhengyue1:");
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

class Tongguan : public TriggerSkill
{
public:
    Tongguan() :TriggerSkill("tongguan")
    {
        events << EventPhaseStart;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }
    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (event == EventPhaseStart) {
			if(player->getPhase()==Player::RoundStart){
				player->addMark("tongguanRoundStart");
			}else if(player->getPhase()==Player::Start&&player->getMark("tongguanRoundStart")==1){
				foreach (ServerPlayer *p, room->getAllPlayers()) {
					if(p->hasSkill(this)){
						QStringList choices;
						if(p->getMark("tg_wuyong")<2)
							choices << "tg_wuyong";
						if(p->getMark("tg_gangying")<2)
							choices << "tg_gangying";
						if(p->getMark("tg_duomou")<2)
							choices << "tg_duomou";
						if(p->getMark("tg_guojue")<2)
							choices << "tg_guojue";
						if(p->getMark("tg_renzhi")<2)
							choices << "tg_renzhi";
						if(choices.isEmpty()) continue;
						QString choice = room->askForChoice(p,objectName(),choices.join("+"),QVariant::fromValue(player));
						p->addMark(choice);
						room->setPlayerMark(player,"tongguan_"+choice,1);
					}
				}
			}
		}
        return false;
    }
};

class Mengjie : public TriggerSkill
{
public:
    Mengjie() :TriggerSkill("mengjie")
    {
        events << EventPhaseChanging << DamageDone << HpRecover << CardsMoveOneTime;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }
    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseChanging) {
			if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
			foreach (ServerPlayer *p, room->getAllPlayers()) {
				if(p->hasSkill(this)){
					foreach (QString m, player->getMarkNames()) {
						if(m.contains("tongguan_")&&player->getMark(m)>0){
							m.remove("tongguan_");
							if(player->getMark(m+"Num-Clear")>0||(m=="tg_gangying"&&player->getHp()<player->getHandcardNum())){
								room->sendCompulsoryTriggerLog(p,this);
								if(m.contains("tg_wuyong")){
									ServerPlayer *tp = room->askForPlayerChosen(p,room->getOtherPlayers(p),objectName(),"tg_wuyong0");
									room->doAnimate(1,p->objectName(),tp->objectName());
									room->damage(DamageStruct(objectName(),p,tp));
								}else if(m.contains("tg_gangying")){
									ServerPlayer *tp = room->askForPlayerChosen(p,room->getAlivePlayers(),objectName(),"tg_gangying0");
									room->doAnimate(1,p->objectName(),tp->objectName());
									room->recover(tp,RecoverStruct(objectName(),p));
								}else if(m.contains("tg_duomou")){
									p->drawCards(2,objectName());
								}else if(m.contains("tg_guojue")){
									QList<ServerPlayer *>tps;
									foreach (ServerPlayer *q, room->getOtherPlayers(p)) {
										if(p->canDiscard(q,"hej")) tps << q;
									}
									ServerPlayer *tp = room->askForPlayerChosen(p,tps,objectName(),"tg_guojue0");
									if(tp){
										room->doAnimate(1,p->objectName(),tp->objectName());
										Card*dc = dummyCard();
										for (int i = 0; i < 2; i++) {
											int id = room->askForCardChosen(p,tp,"hej",objectName(),false,Card::MethodDiscard,dc->getSubcards(),i>0);
											if(id<0) break;
											dc->addSubcard(id);
										}
										room->throwCard(dc,objectName(),tp,p);
									}
								}else if(m.contains("tg_renzhi")){
									ServerPlayer *tp = room->askForPlayerChosen(p,room->getOtherPlayers(p),objectName(),"tg_renzhi0");
									room->doAnimate(1,p->objectName(),tp->objectName());
									int n = tp->getMaxHp()-tp->getHandcardNum();
									if(n>0) tp->drawCards(qMin(5,n),objectName());
								}
							}
						}
					}
				}
			}
        }else if(event == DamageDone){
			DamageStruct damage = data.value<DamageStruct>();
			if(damage.from) damage.from->addMark("tg_wuyongNum-Clear");
        }else if(event == HpRecover){
			player->addMark("tg_gangyingNum-Clear");
        }else if(event == CardsMoveOneTime){
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
			if(move.to_place==Player::PlaceHand&&move.to==player){
				if(move.reason.m_reason==CardMoveReason::S_REASON_DRAW&&player->hasFlag("CurrentPlayer")&&player->getPhase()!=Player::Draw)
					player->addMark("tg_duomouNum-Clear");
				if(move.from!=player&&(move.from_places.contains(Player::PlaceHand)||move.from_places.contains(Player::PlaceEquip))){
					player->addMark("tg_guojueNum-Clear");
				}
			}else if(move.reason.m_reason==CardMoveReason::S_REASON_DISMANTLE
			&&move.reason.m_playerId==player->objectName()&&move.reason.m_targetId!=player->objectName()){
				player->addMark("tg_guojueNum-Clear");
			}else if(move.reason.m_reason==CardMoveReason::S_REASON_GIVE
			&&move.reason.m_playerId==player->objectName()){
				player->addMark("tg_renzhiNum-Clear");
			}
		}
        return false;
    }
};

YinluCard::YinluCard()
{
}

bool YinluCard::targetFilter(const QList<const Player *> &targets, const Player *to, const Player *,int &m) const
{
    if(Sanguosha->getCurrentCardUsePattern()=="@@yinlu1"){
		if(targets.isEmpty()){
			return to->getMark("&yl_lequan")>0||to->getMark("&yl_huoxi")>0
			||to->getMark("&yl_zhangqi")>0||to->getMark("&yl_yunxiang")>0;
		}
		return targets.length()<2&&!targets.contains(to);
	}
	m = targets.length()<3?1:0;
	return targets.length()<3;
}

bool YinluCard::targetsFeasible(const QList<const Player *> &targets, const Player *) const
{
    if(Sanguosha->getCurrentCardUsePattern()=="@@yinlu1")
		return targets.length()==2;
	return targets.length()==3;
}

void YinluCard::onUse(Room *room, CardUseStruct &use) const
{
	room->setTag("YinluUse",QVariant::fromValue(use));
	SkillCard::onUse(room, use);
}

void YinluCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
	QStringList choices;
	choices << "yl_lequan" << "yl_huoxi" << "yl_zhangqi" << "yl_yunxiang";
	CardUseStruct use = room->getTag("YinluUse").value<CardUseStruct>();
    if(Sanguosha->getCurrentCardUsePattern()=="@@yinlu1"){
		foreach (QString m, choices){
			if(use.to.first()->getMark("&"+m)<1)
				choices.removeOne(m);
		}
		QString choice = room->askForChoice(source,"jiaohao",choices.join("+"));
		room->setPlayerMark(use.to.first(),"&"+choice,0);
		room->setPlayerMark(use.to.last(),"&"+choice,1);
	}else{
		foreach (ServerPlayer *p, use.to)
			room->addPlayerMark(p,"&"+choices.takeFirst());
		room->addPlayerMark(source,"&"+choices.takeLast());
	}
}

class YinluVs : public ZeroCardViewAsSkill
{
public:
    YinluVs() : ZeroCardViewAsSkill("jiaohao")
    {
    }

    bool isEnabledAtResponse(const Player *, const QString &pattern) const
    {
		return pattern.contains("@@yinlu");
	}

    bool isEnabledAtPlay(const Player *) const
    {
		return false;
    }

    const Card *viewAs() const
    {
        return new YinluCard;
    }
};

class Yinlu : public TriggerSkill
{
public:
    Yinlu() :TriggerSkill("yinlu")
    {
        events << GameStart << Death << EventPhaseStart << MarkChanged;
		waked_skills = "yl_lequan,yl_huoxi,yl_zhangqi,yl_yunxiang";
		view_as_skill = new YinluVs;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target!=NULL;
    }
    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == GameStart) {
			if(player->isAlive()&&player->hasSkill(this))
				room->askForUseCard(player,"@@yinlu!","yinlu0");
		}else if(event == EventPhaseStart){
			if(player->isAlive()&&player->getPhase()==Player::Start&&player->hasSkill(this)){
				room->askForUseCard(player,"@@yinlu1","yinlu1");
			}
		}else if(event == MarkChanged){
			MarkStruct mark = data.value<MarkStruct>();
			if(mark.name=="&yl_lequan"){
				if(mark.gain>0) room->acquireSkill(player,"yl_lequan");
				else room->detachSkillFromPlayer(player,"yl_lequan");
			}else if(mark.name=="&yl_huoxi"){
				if(mark.gain>0) room->acquireSkill(player,"yl_huoxi");
				else room->detachSkillFromPlayer(player,"yl_huoxi");
			}else if(mark.name=="&yl_zhangqi"){
				if(mark.gain>0) room->acquireSkill(player,"yl_zhangqi");
				else room->detachSkillFromPlayer(player,"yl_zhangqi");
			}else if(mark.name=="&yl_yunxiang"){
				if(mark.gain>0) room->acquireSkill(player,"yl_yunxiang");
				else room->detachSkillFromPlayer(player,"yl_yunxiang");
			}
		}else if(player->isAlive()&&player->hasSkill(this)){
			DeathStruct death = data.value<DeathStruct>();
			QStringList choices;
			choices << "yl_lequan" << "yl_huoxi" << "yl_zhangqi" << "yl_yunxiang";
			foreach (QString m, choices){
				if(death.who->getMark("&"+m)>0){
					ServerPlayer *tp = room->askForPlayerChosen(player,room->getAlivePlayers(),objectName(),"yinlu2:"+m,true,true);
					if(tp){
						room->setPlayerMark(tp,"&"+m,1);
					}
				}
			}
		}
        return false;
    }
};

class Youqi : public TriggerSkill
{
public:
    Youqi() : TriggerSkill("youqi")
    {
        events << CardsMoveOneTime;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == CardsMoveOneTime) {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.from!=player&&(move.reason.m_reason&CardMoveReason::S_MASK_BASIC_REASON)==CardMoveReason::S_REASON_DISCARD){
				if(move.reason.m_skillName=="yl_lequan"||move.reason.m_skillName=="yl_huoxi"
				||move.reason.m_skillName=="yl_zhangqi"||move.reason.m_skillName=="yl_yunxiang"){
					int n = player->distanceTo(move.from);
					if(qrand()%5>=n){
						room->sendCompulsoryTriggerLog(player, this);
						Card*dc = dummyCard();
						foreach (int id, move.card_ids){
							if(room->getCardOwner(id)) continue;
							dc->addSubcard(id);
						}
						player->obtainCard(dc);
					}
				}
			}
        }
        return false;
    }
};

class YlLequan : public TriggerSkill
{
public:
    YlLequan() :TriggerSkill("yl_lequan")
    {
        events << EventPhaseStart;
    }
    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (event == EventPhaseStart) {
			if(player->getPhase()==Player::Finish){
				if(player->isWounded()&&player->canDiscard(player,"he")
				&&room->askForCard(player,".|diamond","yl_lequan0",QVariant(),objectName())){
					room->recover(player,RecoverStruct(objectName(),player));
				}
			}
		}
        return false;
    }
};

class YlHuoxi : public TriggerSkill
{
public:
    YlHuoxi() :TriggerSkill("yl_huoxi")
    {
        events << EventPhaseStart;
    }
    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (event == EventPhaseStart) {
			if(player->getPhase()==Player::Finish){
				if(player->canDiscard(player,"he")&&room->askForCard(player,".|heart","yl_huoxi0",QVariant(),objectName())){
					player->drawCards(2,objectName());
				}
			}
		}
        return false;
    }
};

class YlZhangqi : public TriggerSkill
{
public:
    YlZhangqi() :TriggerSkill("yl_zhangqi")
    {
        events << EventPhaseStart;
        frequency = Compulsory;
    }
    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (event == EventPhaseStart) {
			if(player->getPhase()==Player::Finish){
				room->sendCompulsoryTriggerLog(player,this);
				if(player->canDiscard(player,"he")&&room->askForCard(player,".|spade","yl_zhangqi0")){
				}else room->loseHp(player,1,true,player,objectName());
			}
		}
        return false;
    }
};

class YlYunxiang : public TriggerSkill
{
public:
    YlYunxiang() :TriggerSkill("yl_yunxiang")
    {
        events << EventPhaseStart << DamageInflicted;
    }
    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
			if(player->getPhase()==Player::Finish){
				if(player->canDiscard(player,"he")&&room->askForCard(player,".|club","yl_yunxiang0",QVariant(),objectName())){
					player->gainMark("&yl_yunxiang");
				}
			}
		}else{
			DamageStruct damage = data.value<DamageStruct>();
			int n = player->getMark("&yl_yunxiang");
			if(n>0&&player->askForSkillInvoke(this,data)){
				player->loseMark("&yl_yunxiang",n);
				n = qMin(n,damage.damage);
				return player->damageRevises(data,-n);
			}
		}
        return false;
    }
};

JichunCard::JichunCard()
{
    will_throw = false;
    handling_method = Card::MethodNone;
}

bool JichunCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    if(targets.isEmpty()){
		if(to_select->getHandcardNum()>Self->getHandcardNum())
			return !Self->isJilei(this);
		return to_select->getHandcardNum()<Self->getHandcardNum();
	}
	return false;
}

void JichunCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const
{
    room->showCard(source,getEffectiveId());
	int n = Sanguosha->getCard(getEffectiveId())->nameLength();
	foreach (ServerPlayer *p, targets) {
		if(p->getHandcardNum()<source->getHandcardNum()){
			room->giveCard(source,p,this,"jichun",true);
			source->drawCards(n,"jichun");
		}else{
			room->throwCard(this,"jichun",source);
			if(source->canDiscard(p,"hej")){
				Card*dc = dummyCard();
				for (int i = 0; i < n; i++) {
					int id = room->askForCardChosen(source,p,"hej","jichun",false,Card::MethodDiscard,dc->getSubcards(),i>0);
					if(id<0) break;
					dc->addSubcard(id);
					if(dc->subcardsLength()>=p->getCardCount(true,true)) break;
				}
				room->throwCard(dc,"jichun",p,source);
			}
		}
	}
}

class Jichun : public OneCardViewAsSkill
{
public:
    Jichun() : OneCardViewAsSkill("jichun")
    {
        filter_pattern = ".";
    }

    const Card *viewAs(const Card *originalCard) const
    {
        Card *c = new JichunCard;
        c->addSubcard(originalCard);
        return c;
    }
    bool isEnabledAtPlay(const Player *player) const
    {
		return player->usedTimes("JichunCard")<1;
    }
};

class Hanying : public TriggerSkill
{
public:
    Hanying() :TriggerSkill("hanying")
    {
        events << EventPhaseStart;
    }
    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (event == EventPhaseStart) {
			if(player->getPhase()==Player::Start){
				foreach (int id, room->getDrawPile()) {
					const Card*c = Sanguosha->getCard(id);
					if(c->isKindOf("EquipCard")){
						if(player->askForSkillInvoke(this)){
							player->peiyin(this);
							QList<int>ids;
							ids << id;
							room->fillAG(ids);
							room->askForAG(player,ids,true,objectName());
							room->clearAG();
							QList<ServerPlayer *>tps;
							foreach (ServerPlayer *p, room->getAlivePlayers()) {
								if(p->getHandcardNum()==player->getHandcardNum())
									tps << p;
							}
							ServerPlayer *tp = room->askForPlayerChosen(player,tps,objectName(),"hanying0:"+c->objectName());
							room->doAnimate(1,player->objectName(),tp->objectName());
							if(c->isAvailable(tp))
								room->useCard(CardUseStruct(c,tp));
						}
						break;
					}
				}
			}
		}
        return false;
    }
};

class Jianjiang : public TriggerSkill
{
public:
    Jianjiang() :TriggerSkill("jianjiang")
    {
        events << DamageCaused;
    }
    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if(event==DamageCaused){
			QStringList choices;
			if(player->getMark("jianjiang1-Clear")<1)
				choices << "jianjiang1";
			if(player->getMark("jianjiang2-Clear")<1)
				choices << "jianjiang2";
			if(choices.isEmpty()||!player->askForSkillInvoke(this,data)) return false;
			player->peiyin(this);
			QString choice = room->askForChoice(player,objectName(),choices.join("+"),data);
			if(player->tag["shangjueUse"].toBool())
				player->addMark(choice+"-Clear");
			else{
				player->addMark("jianjiang1-Clear");
				player->addMark("jianjiang2-Clear");
			}
			if(choice=="jianjiang1"){
				player->drawCards(player->getMaxHp(),objectName());
			}else{
				DamageStruct damage = data.value<DamageStruct>();
				player->damageRevises(data,1);
				if(damage.card&&!room->getCardOwner(damage.card->getEffectiveId()))
					player->obtainCard(damage.card);
			}
		}
        return false;
    }
};

class Kuishang : public TriggerSkill
{
public:
    Kuishang() :TriggerSkill("kuishang")
    {
        events << EventPhaseChanging << DamageDone << CardsMoveOneTime;
        frequency = Compulsory;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }
    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseChanging) {
			if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
			if(player->getMark("kuishangDamage-Clear")>=player->getMaxHp()
				&&player->getMark("kuishangDRAW-Clear")>=player->getMaxHp()){
				if(player->hasSkill(this)){
					room->sendCompulsoryTriggerLog(player,this);
					room->loseHp(player,1,true,player,objectName());
				}
			}
        }else if(event == DamageDone){
			DamageStruct damage = data.value<DamageStruct>();
			if(damage.from) damage.from->addMark("kuishangDamage-Clear");
        }else if(event == CardsMoveOneTime){
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
			if(move.to_place==Player::PlaceHand&&player==move.to&&move.reason.m_reason==CardMoveReason::S_REASON_DRAW){
				player->addMark("kuishangDRAW-Clear",move.card_ids.length());
			}
		}
        return false;
    }
};

class Shangjue : public TriggerSkill
{
public:
    Shangjue() :TriggerSkill("shangjue")
    {
        events << EnterDying;
        frequency = Wake;
		waked_skills = "kunli";
    }
    bool triggerable(const ServerPlayer *player) const
    {
        return player&&player->isAlive();
    }
    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &) const
    {
        if(event==EnterDying){
			foreach (ServerPlayer *p, room->getAllPlayers()) {
				if(p->getMark("shangjue")<1&&p->hasSkill(this)){
					if(p->canWake(objectName())||p==player){
						room->sendCompulsoryTriggerLog(p,this);
						room->addPlayerMark(p,"shangjue");
						room->doSuperLightbox(p,objectName());
						room->recover(p,RecoverStruct(objectName(),p,1-p->getHp()));
						room->gainMaxHp(p,1,objectName());
						room->acquireSkill(p,"kunli");
						p->tag["shangjueUse"] = true;
						room->changeTranslation(p,"jianjiang",1);
					}
				}
			}
		}
        return false;
    }
};

class Kunli : public TriggerSkill
{
public:
    Kunli() :TriggerSkill("kunli")
    {
        events << EnterDying;
        frequency = Wake;
    }
    bool triggerable(const ServerPlayer *player) const
    {
        return player&&player->isAlive();
    }
    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &) const
    {
        if(event==EnterDying){
			foreach (ServerPlayer *p, room->getAllPlayers()) {
				if(p->getMark("kunli")<1&&p->hasSkill(this)){
					if(p->canWake(objectName())||p==player){
						room->sendCompulsoryTriggerLog(p,this);
						room->addPlayerMark(p,"kunli");
						room->doSuperLightbox(p,objectName());
						room->recover(p,RecoverStruct(objectName(),p,2-p->getHp()));
						room->gainMaxHp(p,1,objectName());
						room->detachSkillFromPlayer(p,"kuishang");
					}
				}
			}
		}
        return false;
    }
};

WanchanCard::WanchanCard()
{
}

bool WanchanCard::targetFilter(const QList<const Player *> &targets, const Player *, const Player *) const
{
	return targets.isEmpty();
}

void WanchanCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const
{
	foreach (ServerPlayer *p, targets){
		int n = source->distanceTo(p);
		p->drawCards(qMin(n,3),"wanchan");
		if(p->isAlive()){
			QStringList ids;
			room->setPlayerFlag(p,"wanchanUse");
			foreach (const Card *h, p->getHandcards()){
				if(h->isKindOf("BasicCard")||h->isNDTrick()){
					if(h->isAvailable(p)) ids << h->toString();
				}
			}
			if(!ids.isEmpty())
				room->askForUseCard(p,ids.join(","),"wanchan0",-1,Card::MethodUse,true,NULL,NULL,"wanchanUse");
			room->setPlayerFlag(p,"-wanchanUse");
		}
	}
}

class WanchanVs : public ZeroCardViewAsSkill
{
public:
    WanchanVs() : ZeroCardViewAsSkill("wanchan")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
		return player->usedTimes("WanchanCard")<1;
    }

    const Card *viewAs() const
    {
        return new WanchanCard;
    }
};

class Wanchan : public TriggerSkill
{
public:
    Wanchan() :TriggerSkill("wanchan")
    {
        events << PreCardUsed;
		view_as_skill = new WanchanVs;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target!=NULL;
    }
    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if(event == PreCardUsed){
			CardUseStruct use = data.value<CardUseStruct>();
			if(use.card->hasFlag("wanchanUse")){
				room->setPlayerFlag(player,"-wanchanUse");
				foreach (ServerPlayer *t, use.to){
					foreach (ServerPlayer *p, room->getAlivePlayers()){
						if(use.to.contains(p)) continue;
						if(t->isAdjacentTo(p))
							use.to.append(p);
					}
				}
				room->sortByActionOrder(use.to);
				data.setValue(use);
			}
		}
        return false;
    }
};

class Jiangzhi : public TriggerSkill
{
public:
    Jiangzhi() :TriggerSkill("jiangzhi")
    {
        events << TargetConfirmed;
    }
    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if(event == TargetConfirmed){
			CardUseStruct use = data.value<CardUseStruct>();
			if(use.card->isKindOf("BasicCard")||use.card->isNDTrick()){
				if(use.to.contains(player)&&use.to.length()>1&&player->askForSkillInvoke(this,data)){
					player->peiyin(this);
					JudgeStruct judge;
					judge.reason = objectName();
					judge.who = player;
					judge.pattern = ".|red,black";
					room->judge(judge);
					if(judge.card->isRed())
						player->drawCards(2,objectName());
					else if(judge.card->isBlack()){
						QList<ServerPlayer *>tps;
						foreach (ServerPlayer *p, room->getAlivePlayers()){
							if(use.to.contains(p)) continue;
							if(player->canDiscard(p,"he"))
								tps << p;
						}
						ServerPlayer *tp = room->askForPlayerChosen(player,tps,objectName(),"jiangzhi0");
						if(tp){
							room->doAnimate(1,player->objectName(),tp->objectName());
							Card*dc = dummyCard();
							for (int i = 0; i < 2; i++) {
								int id = room->askForCardChosen(player,tp,"hej",objectName(),false,Card::MethodDiscard,dc->getSubcards(),i>0);
								if(id<0) break;
								dc->addSubcard(id);
								if(dc->subcardsLength()>=tp->getCardCount()) break;
							}
							room->throwCard(dc,objectName(),tp,player);
						}
					}
				}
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

class TyTunchu : public TriggerSkill
{
public:
    TyTunchu() :TriggerSkill("tytunchu")
    {
        events << CardUsed << EventPhaseStart << GameStart;
    }
    bool triggerable(const ServerPlayer *player) const
    {
        return player&&player->isAlive();
    }
    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if(event == CardUsed){
			CardUseStruct use = data.value<CardUseStruct>();
			if(use.card->getTypeId()>0&&player->hasFlag("tytunchuBf")){
				player->addMark("tytunchuBf-Clear");
				if(player->getMark("tytunchuBf-Clear")==3)
					room->setPlayerCardLimitation(player,"use",".",true);
			}
		}else if(event == EventPhaseStart){
			if(player->getPhase()==Player::Start&&player->hasSkill(this)&&player->getHandcardNum()>player->getHp()){
				room->sendCompulsoryTriggerLog(player,this);
				player->setFlags("tytunchuBf");
			}
		}else if(event == GameStart){
			if(player->hasSkill(this)){
				room->sendCompulsoryTriggerLog(player,this);
				player->drawCards(room->getPlayers().length()*4,objectName());
			}
		}
        return false;
    }
};

class TyTunchuLimit : public CardLimitSkill
{
public:
    TyTunchuLimit() : CardLimitSkill("#TyTunchuLimit")
    {
    }

    QString limitList(const Player *) const
    {
        return "discard";
    }

    QString limitPattern(const Player *target,const Card *c) const
    {
        foreach (const Player *p, target->getAliveSiblings(true)){
			if(p->handCards().contains(c->getId())&&p->hasSkill("tytunchu"))
				return c->toString();
		}
        return "";
    }
};

TyShuliangCard::TyShuliangCard()
{
	will_throw = false;
    handling_method = Card::MethodNone;
}

bool TyShuliangCard::targetFilter(const QList<const Player *> &targets, const Player *to, const Player *Self) const
{
	return targets.length()<subcardsLength()&&to!=Self;
}

bool TyShuliangCard::targetsFeasible(const QList<const Player *> &targets, const Player *) const
{
	return targets.length()==subcardsLength();
}

void TyShuliangCard::onUse(Room *room, CardUseStruct &use) const
{
	room->setTag("tyshuliangUse",QVariant::fromValue(use));
	SkillCard::onUse(room,use);
}

void TyShuliangCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
	int i = 0;
	CardUseStruct use = room->getTag("tyshuliangUse").value<CardUseStruct>();
	foreach (ServerPlayer *p, use.to){
		if(p->isAlive())
			room->giveCard(source,p,Sanguosha->getCard(subcards[i]),"tyshuliang");
		i++;
	}
}

class TyShuliangVs : public ViewAsSkill
{
public:
    TyShuliangVs() : ViewAsSkill("tyshuliang")
    {
		response_pattern = "@@tyshuliang";
    }

    bool viewFilter(const QList<const Card *> &cards, const Card *) const
    {
		return cards.length()<=Self->getAliveSiblings().length();
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
		if (cards.length()>0){
			Card*c = new TyShuliangCard();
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

class TyShuliang : public TriggerSkill
{
public:
    TyShuliang() :TriggerSkill("tyshuliang")
    {
        events << EventPhaseChanging;
		view_as_skill = new TyShuliangVs;
    }
    bool triggerable(const ServerPlayer *player) const
    {
        return player&&player->isAlive();
    }
    bool trigger(TriggerEvent event, Room *room, ServerPlayer *, QVariant &data) const
    {
        if(event == EventPhaseChanging){
			if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
			foreach (ServerPlayer *p, room->getAllPlayers()){
				if(p->getHandcardNum()>0&&p->hasSkill(this)){
					foreach (ServerPlayer *q, room->getAlivePlayers()){
						if(q->isKongcheng()){
							room->askForUseCard(p,"@@tyshuliang","tyshuliang0");
							break;
						}
					}
				}
			}
		}
        return false;
    }
};

class TyJiaowei : public TriggerSkill
{
public:
    TyJiaowei() :TriggerSkill("tyjiaowei")
    {
        events << CardsMoveOneTime << AfterDrawNCards << DamageInflicted;
        frequency = Compulsory;
    }
    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == CardsMoveOneTime) {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
			if(move.from_places.contains(Player::PlaceHand)&&move.from==player){
				foreach (int id, move.card_ids){
					if(Sanguosha->getCard(id)->hasFlag("tyjiaowei_xuan")){
						room->setPlayerMark(player,"&tyjiaowei-Clear",1);
						room->setCardFlag(id,"-tyjiaowei_xuan");
					}
				}
			}
        }else if(event == DamageInflicted){
			if(player->getMark("&tyjiaowei-Clear")>0){
				DamageStruct damage = data.value<DamageStruct>();
				room->setPlayerMark(player,"&tyjiaowei-Clear",0);
				return player->damageRevises(data,-damage.damage);
			}
        }else{
			DrawStruct draw = data.value<DrawStruct>();
			if(draw.reason!="InitialHandCards") return false;
			foreach (int id, player->handCards()){
				room->setCardTip(id,"tyjiaowei_xuan");
				room->setCardFlag(id,"tyjiaowei_xuan");
			}
		}
        return false;
    }
};

class Feibai : public TriggerSkill
{
public:
    Feibai() :TriggerSkill("feibai")
    {
        events << CardFinished;
    }
    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if(event == CardFinished){
			CardUseStruct use = data.value<CardUseStruct>();
			if(use.card->getTypeId()<1) return false;
			if(player->getMark("feibaiBan-Clear")<1&&player->askForSkillInvoke(this,data)){
				player->peiyin(this);
				QString pn = Sanguosha->translate(use.card->objectName());
				if(player->getMark("feibaiName-Clear")>0)
					pn += Sanguosha->translate(player->tag["feibaiName"].toString());
				QList<int>ids = room->getDrawPile();
				qShuffle(ids);
				foreach (int id, ids){
					if(Sanguosha->translate(Sanguosha->getCard(id)->objectName()).length()==pn.length()){
						room->obtainCard(player,id);
						ids.clear();
						break;
					}
				}
				if(ids.length()>0){
					player->addMark("feibaiBan-Clear");
					ids = player->drawCardsList(1,objectName());
					room->setCardTip(ids.last(),"tyjiaowei_xuan");
					room->setCardFlag(ids.last(),"tyjiaowei_xuan");
				}
			}
			player->addMark("feibaiName-Clear");
			player->tag["feibaiName"] = use.card->objectName();
		}
        return false;
    }
};

class Qinxin : public TriggerSkill
{
public:
    Qinxin() :TriggerSkill("qinxin")
    {
        events << CardUsed << CardsMoveOneTime;
    }
    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if(event == CardUsed){
			CardUseStruct use = data.value<CardUseStruct>();
			if(use.card->hasFlag("qinxinUse"))
				player->peiyin(this);
			else if(use.card->getTypeId()==1&&player->askForSkillInvoke(this,data)){
				player->peiyin(this);
				player->drawCards(2,objectName());
			}
		}else if(event == CardsMoveOneTime){
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
			if(move.to_place==Player::PlaceHand&&move.to==player
			&&move.reason.m_skillName!=objectName()&&move.reason.m_reason==CardMoveReason::S_REASON_DRAW){
				room->askForUseCard(player,"$BasicCard","qinxin0",-1,Card::MethodUse,true,NULL,NULL,"qinxinUse");
			}
		}
        return false;
    }
};

JiusiCard::JiusiCard()
{
    handling_method = Card::MethodUse;
}

bool JiusiCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    if (Sanguosha->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE)
        return false;
    Card *card = Sanguosha->cloneCard(user_string.split("+").last());
    card->deleteLater();
    return card->targetFilter(targets, to_select, Self);
}

bool JiusiCard::targetFixed() const
{
    if (Sanguosha->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE)
        return true;
    Card *card = Sanguosha->cloneCard(user_string.split("+").last());
    card->deleteLater();
    return card->targetFixed();
}

bool JiusiCard::targetsFeasible(const QList<const Player *> &targets, const Player *Self) const
{
    if (Sanguosha->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE)
        return true;
    Card *card = Sanguosha->cloneCard(user_string.split("+").last());
    card->deleteLater();
    return card->targetsFeasible(targets, Self);
}

const Card *JiusiCard::validate(CardUseStruct &use) const
{
    Room *room = use.from->getRoom();
	QString pattern = room->askForChoice(use.from,"jiusi",user_string);
	room->addPlayerMark(use.from,"jiusiBan-Clear");
    Card *c = Sanguosha->cloneCard(pattern);
    c->setSkillName("jiusi");
	c->deleteLater();
	use.from->turnOver();
    return c;
}

const Card *JiusiCard::validateInResponse(ServerPlayer *source) const
{
    Room *room = source->getRoom();
	QString pattern = room->askForChoice(source,"jiusi",user_string);
	room->addPlayerMark(source,"jiusiBan-Clear");
    Card *c = Sanguosha->cloneCard(pattern);
    c->setSkillName("jiusi");
	c->deleteLater();
	source->turnOver();
    return c;
}

class Jiusi : public ZeroCardViewAsSkill
{
public:
    Jiusi() : ZeroCardViewAsSkill("jiusi")
    {
    }

    QDialog *getDialog() const
    {
        return GuhuoDialog::getInstance("jiusi", true, false);
    }

    bool isEnabledAtResponse(const Player *player, const QString &pattern) const
    {
        if(player->getMark("jiusiBan-Clear")>0) return false;
		foreach (QString cn, pattern.split("+")){
			Card*dc = Sanguosha->cloneCard(cn);
			if(dc){
				dc->deleteLater();
				if(dc->getTypeId()==1)
					return true;
			}
		}
		return pattern.contains("@@jiusi");
    }

    bool isEnabledAtPlay(const Player *player) const
    {
		return player->getMark("jiusiBan-Clear")<1;
    }

    const Card *viewAs() const
    {
        return new JiusiCard;
    }
};

class Laoyan : public TriggerSkill
{
public:
    Laoyan() :TriggerSkill("laoyan")
    {
        events << TargetSpecified << EventPhaseChanging;
        frequency = Compulsory;
    }
    bool triggerable(const ServerPlayer *player) const
    {
        return player&&player->isAlive();
    }
    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if(event == TargetSpecified){
			CardUseStruct use = data.value<CardUseStruct>();
			if(use.card->getTypeId()<1||use.to.length()<2) return false;
			foreach (ServerPlayer *p, use.to){
				if(p->hasSkill(this)){
					room->sendCompulsoryTriggerLog(p,this);
					foreach (ServerPlayer *q, use.to){
						if(q!=p) use.nullified_list << q->objectName();
					}
					data.setValue(use);
					Card*dc = dummyCard();
					QList<int>ids;
					foreach (int id, room->getDrawPile()){
						const Card*c = Sanguosha->getCard(id);
						if(c->getNumber()<use.card->getNumber()&&!ids.contains(c->getNumber())){
							ids << c->getNumber();
							dc->addSubcard(id);
						}
					}
					room->obtainCard(player,dc);
					foreach (int id, dc->getSubcards()){
						if(player->handCards().contains(id))
							room->setCardTip(id,"laoyan");
					}
				}
			}
		}else{
			if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
			foreach (ServerPlayer *p, room->getAllPlayers()){
				if(p->hasSkill(this,true)){
					Card*dc = dummyCard();
					foreach (const Card*h, p->getHandcards()){
						if(h->hasTip("laoyan"))
							dc->addSubcard(h);
					}
					room->throwCard(dc,objectName(),NULL);
				}
			}
		}
        return false;
    }
};

class TyJueyan : public TriggerSkill
{
public:
    TyJueyan() :TriggerSkill("tyjueyan")
    {
        events << PreCardUsed << CardFinished;
    }
    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if(event == PreCardUsed){
			CardUseStruct use = data.value<CardUseStruct>();
			if(use.card->getTypeId()>0&&use.to.length()==1&&player->getMark(use.card->getType()+"Ttyjueyan-Clear")<1){
				player->addMark(use.card->getType()+"Ttyjueyan-Clear");
				room->setCardFlag(use.card,"tyjueyanBf");
			}
		}else if(event == CardFinished){
			CardUseStruct use = data.value<CardUseStruct>();
			if(use.card->hasFlag("tyjueyanBf")&&player->askForSkillInvoke(this,data)){
				player->peiyin(this);
				QStringList choices;
				choices << "tyjueyan1="+QString::number(qMax(1,player->getMark("tyjueyan1")));
				choices << "tyjueyan2="+QString::number(qMax(1,player->getMark("tyjueyan2")));
				foreach (const Player *p, player->getAliveSiblings()){
					if(player->canPindian(p)){
						choices << "tyjueyan3="+QString::number(qMax(1,player->getMark("tyjueyan3")));
						break;
					}
				}
				QString choice = room->askForChoice(player,objectName(),choices.join("+"),data);
				foreach (QString st, choices){
					QStringList sts = st.split("=");
					if(choice==st){
						player->setMark(sts.first(),1);
					}else{
						int n = player->getMark(sts.first())+1;
						player->setMark(sts.first(),qMin(3,n));
					}
					int n = player->getMark(sts.first());
					if(sts.first().contains("yan1"))
						player->setSkillDescriptionSwap(objectName(),"%arg1",QString::number(n));
					else if(sts.first().contains("yan2"))
						player->setSkillDescriptionSwap(objectName(),"%arg2",QString::number(n));
					else if(sts.first().contains("yan3"))
						player->setSkillDescriptionSwap(objectName(),"%arg3",QString::number(n));
				}
				room->changeTranslation(player,objectName(),1);
				choices = choice.split("=");
				int n = choices.last().toInt();
				if(choice.contains("yan1")){
					player->drawCards(n,objectName());
				}else if(choice.contains("yan2")){
					QList<int>ids = room->getDrawPile();
					qShuffle(ids);
					Card*dc = dummyCard();
					foreach (int id, ids){
						dc->addSubcard(id);
						if(dc->subcardsLength()>=n) break;
					}
					player->obtainCard(dc);
				}else if(choice.contains("yan3")){
					QList<ServerPlayer *>tps;
					foreach (ServerPlayer *p, room->getOtherPlayers(player)){
						if(player->canPindian(p)) tps << p;
					}
					ServerPlayer *tp = room->askForPlayerChosen(player,tps,objectName());
					if(tp){
						room->doAnimate(1,player->objectName(),tp->objectName());
						PindianStruct *pd = player->PinDian(tp,objectName());
						if(pd->success){
							room->damage(DamageStruct(objectName(),player,tp));
						}else if(pd->to_number>pd->from_number){
							room->damage(DamageStruct(objectName(),tp,player));
						}
					}
				}
			}
		}
        return false;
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






TenyearHcPackage::TenyearHcPackage()
    : Package("tenyear_hc")
{

//无双上将
    General *tenyear_panfeng = new General(this, "tenyear_panfeng", "qun", 4);
    tenyear_panfeng->addSkill(new TenyearKuangfu);
    tenyear_panfeng->addSkill(new SlashNoDistanceLimitSkill("tenyearkuangfu"));
    related_skills.insertMulti("tenyearkuangfu", "#tenyearkuangfu-slash-ndl");
    addMetaObject<TenyearKuangfuCard>();

    General *xingdaorong = new General(this, "xingdaorong", "qun", 6, true, false, false, 4);
    xingdaorong->addSkill(new Xuhe);

    General *caoxing = new General(this, "caoxing*xh_huben", "qun", 4);
    caoxing->addSkill(new Liushi);
    caoxing->addSkill(new Zhanwan);
    caoxing->addSkill(new ZhanwanMove);
    related_skills.insertMulti("zhanwan", "#zhanwan-move");
    addMetaObject<LiushiCard>();

    General *chunyuqiong = new General(this, "chunyuqiong", "qun", 4);
    chunyuqiong->addSkill(new Cangchu);
    chunyuqiong->addSkill(new CangchuKeep);
    chunyuqiong->addSkill(new Liangying);
    chunyuqiong->addSkill(new Shishou);
    related_skills.insertMulti("cangchu", "#cangchu-keep");

    General *xiahoujie = new General(this, "xiahoujie", "wei", 5);
    xiahoujie->addSkill(new Liedan);
    xiahoujie->addSkill(new Zhuangdan);

    General *caiyang = new General(this, "caiyang", "wei", 4);
    caiyang->addSkill(new Xunji);
    caiyang->addSkill(new XunjiLose);
    caiyang->addSkill(new Jiaofeng);
    addMetaObject<XunjiCard>();

//才子佳人
    General *tenyear_sunluyu = new General(this, "tenyear_sunluyu", "wu", 3, false);
    tenyear_sunluyu->addSkill(new TenyearMeibu("tenyearmeibu"));
    tenyear_sunluyu->addSkill(new TenyearMumu);

    General *second_tenyear_sunluyu = new General(this, "second_tenyear_sunluyu", "wu", 3, false);
    second_tenyear_sunluyu->addSkill(new TenyearMeibu("secondtenyearmeibu"));
    second_tenyear_sunluyu->addSkill(new SecondTenyearMeibuGet);
    second_tenyear_sunluyu->addSkill(new SecondTenyearMumu);
    related_skills.insertMulti("secondtenyearmeibu", "#secondtenyearmeibu-get");
    skills << new TenyearZhixi;

    General *tenyear_dongbai = new General(this, "tenyear_dongbai", "qun", 3, false);
    tenyear_dongbai->addSkill("tenyearlianzhu");
    tenyear_dongbai->addSkill("tenyearxiahui");
    tenyear_dongbai->addSkill("#tenyearxiahui-clear");
    tenyear_dongbai->addSkill(new TenyearXiahuiMove);
    related_skills.insertMulti("tenyearxiahui", "#tenyearxiahui-move");

    General *heyan = new General(this, "heyan", "wei", 3);
    heyan->addSkill(new Yachai);
    heyan->addSkill(new YachaiLimit);
    heyan->addSkill(new Qingtan);
    related_skills.insertMulti("yachai", "#yachai-limit");
    addMetaObject<QingtanCard>();

    General *wangtao = new General(this, "wangtao", "shu", 3, false);
    wangtao->addSkill(new Huguan);
    wangtao->addSkill(new HuguanIgnore);
    wangtao->addSkill(new Yaopei);
    related_skills.insertMulti("huguan", "#huguan");

    General *wangyue = new General(this, "wangyue", "shu", 3, false);
    wangyue->addSkill("huguan");
    wangyue->addSkill(new Mingluan);
    wangyue->addSkill(new MingluanRecord);
    related_skills.insertMulti("mingluan", "#mingluan");

    General *zhaoyan = new General(this, "zhaoyan", "wu", 3, false);
    zhaoyan->addSkill(new Jinhui);
    zhaoyan->addSkill(new JinhuiTarget);
    zhaoyan->addSkill(new Qingman);
    related_skills.insertMulti("jinhui", "#jinhui-target");
    addMetaObject<JinhuiCard>();
    addMetaObject<JinhuiUseCard>();

    General *tengyin = new General(this, "tengyin", "wu", 3);
    tengyin->addSkill(new Chenjian);
    tengyin->addSkill(new Xixiu);
    addMetaObject<ChenjianCard>();

    General *zhangyao = new General(this, "zhangyao", "wu", 3, false);
    zhangyao->addSkill(new Yuanyu);
    zhangyao->addSkill(new Xiyan);
    zhangyao->addSkill(new XiyanTargetMod);
    related_skills.insertMulti("xiyan", "#xiyan");
    addMetaObject<YuanyuCard>();

    General *xiahoulingnv = new General(this, "xiahoulingnv", "wei", 4, false);
    xiahoulingnv->addSkill(new Fuping);
    xiahoulingnv->addSkill(new FupingTargetMod);
    xiahoulingnv->addSkill(new Weilie);
    related_skills.insertMulti("fuping", "#fuping");
    addMetaObject<FupingCard>();
    addMetaObject<WeilieCard>();

    General *zhangxuan = new General(this, "zhangxuan", "wu", 4, false);
    zhangxuan->addSkill(new Tongli);
    zhangxuan->addSkill(new Shezang);
    zhangxuan->addSkill("#jingce-record");
    related_skills.insertMulti("tongli", "#jingce-record");

    General *tenyear_sunru = new General(this, "tenyear_sunru", "wu", 3, false);
    tenyear_sunru->addSkill(new TenyearXiecui);
    tenyear_sunru->addSkill(new TenyearYouxu);

//芝兰玉树
    General *zhanghu = new General(this, "zhanghu", "wei", 4);
    zhanghu->addSkill(new Cuijian);
    zhanghu->addSkill(new Tongyuan);
    zhanghu->addSkill(new TongyuanEffect);
    related_skills.insertMulti("tongyuan", "#tongyuan");

    General *second_zhanghu = new General(this, "second_zhanghu", "wei", 4);
    second_zhanghu->addSkill(new SecondCuijian);
    second_zhanghu->addSkill(new SecondTongyuan);
    second_zhanghu->addSkill(new SecondTongyuanEffect);
    related_skills.insertMulti("secondtongyuan", "#secondtongyuan");
    addMetaObject<CuijianCard>();
    addMetaObject<SecondCuijianCard>();

    General *wanniangongzhu = new General(this, "wanniangongzhu", "qun", 3, false);
    wanniangongzhu->addSkill(new Zhenge);
    wanniangongzhu->addSkill(new Xinghan);
    wanniangongzhu->addSkill(new XinghanRecord);
    related_skills.insertMulti("xinghan", "#xinghan-record");

    General *liuyong = new General(this, "liuyong", "shu", 3);
    liuyong->addSkill(new Zhuning);
    liuyong->addSkill(new Fengxiang);
    addMetaObject<ZhuningCard>();

    General *lvlingqi = new General(this, "lvlingqi", "qun", 4, false);
    lvlingqi->addSkill(new Guowu);
    lvlingqi->addSkill(new GuowuTargetMod);
    lvlingqi->addSkill(new Zhuangrong);
    lvlingqi->addRelateSkill("shenwei");
    lvlingqi->addRelateSkill("wushuang");
    related_skills.insertMulti("guowu", "#guowu");
    addMetaObject<GuowuCard>();

    General *tenggongzhu = new General(this, "tenggongzhu", "wu", 3, false);
    tenggongzhu->addSkill(new Xingchong);
    tenggongzhu->addSkill(new Liunian);

    General *panghui = new General(this, "panghui", "wei", 5);
    panghui->addSkill(new Yiyong);

    General *tenyear_zhaotongzhaoguang = new General(this, "tenyear_zhaotongzhaoguang", "shu", 4);
    tenyear_zhaotongzhaoguang->addSkill("yizan");
    tenyear_zhaotongzhaoguang->addSkill(new TenyearQingren);
    tenyear_zhaotongzhaoguang->addSkill(new TenyearQingrenRecord);
    tenyear_zhaotongzhaoguang->addSkill(new TenyearLongyuan);

//天下归心
    General *tenyear_kanze = new General(this, "tenyear_kanze*xh_sibi", "wu", 3);
    tenyear_kanze->addSkill("xiashu");
    tenyear_kanze->addSkill("tenyearkuanshi");
    tenyear_kanze->addSkill("#tenyearkuanshi-mark");
    tenyear_kanze->addSkill(new TenyearKuanshiEffect);
    related_skills.insertMulti("tenyearkuanshi", "#tenyearkuanshi-effect");

    General *tenyear_chendeng = new General(this, "tenyear_chendeng", "qun", 3);
    tenyear_chendeng->addSkill(new Wangzu);
    tenyear_chendeng->addSkill(new Yingrui);
    tenyear_chendeng->addSkill(new Fuyuan);
    addMetaObject<YingruiCard>();

    General *tenyear_gaolan = new General(this, "tenyear_gaolan", "qun", 4);
    tenyear_gaolan->addSkill(new TenyearXizhen);
    tenyear_gaolan->addSkill(new TenyearXizhenEffect);
    related_skills.insertMulti("tenyearxizhen", "#tenyearxizhen");

    General *caimaozhangyun = new General(this, "caimaozhangyun", "wei", 4);
    caimaozhangyun->addSkill(new Lianzhou);
    caimaozhangyun->addSkill(new Jinglan);

    General *tenyear_lvkuanglvxiang = new General(this, "tenyear_lvkuanglvxiang", "wei", 4);
    tenyear_lvkuanglvxiang->addSkill(new TenyearShuhe);
    tenyear_lvkuanglvxiang->addSkill(new TenyearLiehou);
    addMetaObject<TenyearShuheCard>();

    General *yinfuren = new General(this, "yinfuren", "wei", 3, false);
    yinfuren->addSkill(new Yingyu);
    yinfuren->addSkill(new Yongbi);
    yinfuren->addSkill(new YongbiKeep);
    addMetaObject<YongbiCard>();

    General *chengui = new General(this, "chengui", "qun", 3);
    chengui->addSkill(new Yingtu);
    chengui->addSkill(new Congshi);

    General *chenjiao = new General(this, "chenjiao", "wei", 3);
    chenjiao->addSkill(new Xieshou);
    chenjiao->addSkill(new Qingyan);
    chenjiao->addSkill(new Qizi);

    General *tenyear_tangzi = new General(this, "tenyear_tangzi", "wei", 4);
    tenyear_tangzi->addSkill("tenyearxingzhao");
    tenyear_tangzi->addSkill("#tenyearxingzhao-xunxun");
    tenyear_tangzi->addRelateSkill("xunxun");

    General *qinlang = new General(this, "qinlang", "wei", 4);
    qinlang->addSkill(new Haochong);
    qinlang->addSkill(new Jinjin);

//代汉涂高
    General *mamidi = new General(this, "mamidi*xh_sibi", "qun", 6);
    mamidi->setStartHp(4);
    mamidi->addSkill(new Bingjie);
    mamidi->addSkill(new BingjieEffect);
    mamidi->addSkill(new Zhengding);
    related_skills.insertMulti("bingjie", "#bingjie");

    General *zhangxun = new General(this, "zhangxun", "qun", 4);
    zhangxun->addSkill(new Suizheng);
    zhangxun->addSkill(new SuizhengTargetMod);
    //由于新功能，关联的隐藏技能不需要单独加给related_skills了

    General *yuejiu = new General(this, "yuejiu", "qun", 4);
    yuejiu->addSkill(new Cuijin);

    General *qiaorui = new General(this, "qiaorui", "qun", 4);
    qiaorui->addSkill(new Aishou);
    qiaorui->addSkill(new Saowei);

    General *leibo = new General(this, "leibo", "qun");
    leibo->addSkill(new Silve);
    leibo->addSkill(new ShuaijieVS);
    addMetaObject<ShuaijieCard>();

//千里单骑
    General *guanning = new General(this, "guanning", "qun", 7);
    guanning->setStartHp(3);
    guanning->addSkill(new Dunshi);
    addMetaObject<DunshiCard>();

    General *tenyear_huangchengyan = new General(this, "tenyear_huangchengyan", "qun", 3);
    tenyear_huangchengyan->addSkill(new TenyearJiezhen);
    tenyear_huangchengyan->addSkill(new TenyearZecai);
    tenyear_huangchengyan->addSkill(new TenyearZecaiLose);
    tenyear_huangchengyan->addSkill(new TenyearYinshi);
    related_skills.insertMulti("tenyearzecai", "#tenyearzecai");
    addMetaObject<TenyearJiezhenCard>();

    General *huzhao = new General(this, "huzhao", "qun", 3);
    huzhao->addSkill(new Midu);
    huzhao->addSkill(new Xianwang);
    addMetaObject<MiduCard>();

    General *sp_wanglie = new General(this, "sp_wanglie", "qun", 3);
    sp_wanglie->addSkill(new Chongwang);
    sp_wanglie->addSkill(new ChongwangRecord);
    sp_wanglie->addSkill(new Huagui);

//悬壶济世
    General *jiping = new General(this, "jiping", "qun", 3);
    jiping->addSkill(new Xunli);
    jiping->addSkill(new Zhishi);
    jiping->addSkill(new ZhishiChoose);
    jiping->addSkill(new Lieyi);
    jiping->addSkill(new LieyiTarget);
    related_skills.insertMulti("zhishi", "#zhishi");
    related_skills.insertMulti("lieyi", "#lieyi");
    addMetaObject<XunliPutCard>();
    addMetaObject<XunliCard>();
    addMetaObject<ZhishiCard>();
    addMetaObject<LieyiCard>();

    General *zhenghun = new General(this, "zhenghun", "wei", 3);
    zhenghun->addSkill(new QiangzhiZH);
    zhenghun->addSkill(new Pitian);
    zhenghun->addSkill(new PitianKeep);
    addMetaObject<QiangzhiZHCard>();

//纵横捭阖
    General *luyusheng = new General(this, "luyusheng", "wu", 3, false);
    luyusheng->addSkill(new Zhente);
    luyusheng->addSkill(new Zhiwei);
    luyusheng->addSkill(new ZhiweiEffect);
    related_skills.insertMulti("zhiwei", "#zhiwei");

    General *huaxin = new General(this, "huaxin", "wei", 3);
    huaxin->addSkill(new Wanggui);
    huaxin->addSkill(new Xibing);

    General *tenyear_xunchen = new General(this, "tenyear_xunchen", "qun", 3);
    tenyear_xunchen->addSkill(new TenyearFenglve);
    tenyear_xunchen->addSkill(new Anyong);
    tenyear_xunchen->addSkill(new AnyongRecord);
    related_skills.insertMulti("anyong", "#anyong");
    addMetaObject<TenyearFenglveCard>();
    addMetaObject<TenyearFenglveGiveCard>();

    General *tenyear_dengzhi = new General(this, "tenyear_dengzhi", "shu", 3);
    tenyear_dengzhi->addSkill(new Jianliang);
    tenyear_dengzhi->addSkill(new Weimeng);
    addMetaObject<JianliangCard>();
    addMetaObject<WeimengCard>();

    General *fengxi = new General(this, "fengxi", "wu", 3);
    fengxi->addSkill(new Yusui);
    fengxi->addSkill(new Boyan);
    fengxi->addSkill(new BoyanLimit);
    related_skills.insertMulti("boyan", "#boyan-limit");
    addMetaObject<BoyanCard>();

    General *miheng = new General(this, "miheng", "qun", 3);
    miheng->addSkill(new Kuangcai);
    miheng->addSkill(new KuangcaiTarget);
    miheng->addSkill(new Shejian);
    related_skills.insertMulti("kuangcai", "#kuangcai");

    General *tenyear_yanghu = new General(this, "tenyear_yanghu", "wei", 3);
    tenyear_yanghu->addSkill(new TenyearDeshao);
    tenyear_yanghu->addSkill(new TenyearMingfa);
    tenyear_yanghu->addSkill(new TenyearMingfaEffect);
    related_skills.insertMulti("tenyearmingfa", "#tenyearmingfa");

//匡鼎炎汉
    General *liuba = new General(this, "liuba", "shu", 3);
    liuba->addSkill(new Zhubi);
    liuba->addSkill(new Liuzhuan);
    liuba->addSkill(new Liuzhuanbf);
    related_skills.insertMulti("liuzhuan", "#liuzhuan");

    General *tenyear_yangyi = new General(this, "tenyear_yangyi", "shu", 3);
    tenyear_yangyi->addSkill("tenyearjuanxia");
    tenyear_yangyi->addSkill("#tenyearjuanxia-slash");
    tenyear_yangyi->addSkill("dingcuo");

    General *tenyear_huangquan = new General(this, "tenyear_huangquan", "shu", 3);
    tenyear_huangquan->addSkill(new TenyearQuanjian);
    tenyear_huangquan->addSkill(new TenyearQuanjianLimit);
    tenyear_huangquan->addSkill(new TenyearTujue);
    addMetaObject<TenyearQuanjianCard>();

    General *furongfuqian = new General(this, "furongfuqian", "shu", 6);
    furongfuqian->setStartHp(4);
    furongfuqian->addSkill(new TenyearXuewei);
    furongfuqian->addSkill(new TenyearXueweiEffect);
    furongfuqian->addSkill(new TenyearYuguan);

    General *tenyear_huojun = new General(this, "tenyear_huojun", "shu", 4);
    tenyear_huojun->addSkill(new TenyearGue);
    tenyear_huojun->addSkill(new TenyearSigong);
    tenyear_huojun->addSkill(new TenyearSigongRecord);
    addMetaObject<TenyearGueCard>();

    General *xianglang = new General(this, "xianglang", "shu", 3);
    xianglang->addSkill(new Kanji);
    xianglang->addSkill(new Qianzheng);
    addMetaObject<KanjiCard>();
    addMetaObject<QianzhengCard>();

//太平甲子
    General *guanhai = new General(this, "guanhai", "qun", 4);
    guanhai->addSkill(new Suoliang);
    guanhai->addSkill(new Qinbao);

    General *liupi = new General(this, "liupi", "qun", 4);
    liupi->addSkill(new Juying);
    liupi->addSkill(new JuyingClear);
    liupi->addSkill(new JuyingTargetMod);

    General *zhangkai = new General(this, "zhangkai", "qun", 4);
    zhangkai->addSkill(new XiangshuZK);
    zhangkai->addSkill(new XiangshuZKEffect);

//异军突起
    General *gongsundu = new General(this, "gongsundu", "qun", 4);
    gongsundu->addSkill(new Zhenze);
    gongsundu->addSkill(new Anliao);
    addMetaObject<AnliaoCard>();

    General *zhaozhi = new General(this, "zhaozhi", "shu", 3);
    zhaozhi->addSkill(new Tongguan);
    zhaozhi->addSkill(new Mengjie);

    General *tymengjie = new General(this, "tymengjie", "qun", 3);
    tymengjie->addSkill(new Yinlu);
    tymengjie->addSkill(new Youqi);
    addMetaObject<YinluCard>();
	skills << new YlLequan << new YlHuoxi << new YlZhangqi << new YlYunxiang;

    General *ty_lifeng = new General(this, "ty_lifeng", "shu", 3);
    ty_lifeng->addSkill(new TyTunchu);
    ty_lifeng->addSkill(new TyTunchuLimit);
    ty_lifeng->addSkill(new TyShuliang);
    addMetaObject<TyShuliangCard>();

    General *zhugemengxue = new General(this, "zhugemengxue", "wei", 3,false);
    zhugemengxue->addSkill(new Jichun);
    zhugemengxue->addSkill(new Hanying);
    addMetaObject<JichunCard>();

    General *huangwudie = new General(this, "huangwudie", "shu", 4,false);
    huangwudie->addSkill(new Shuangrui);
    huangwudie->addSkill(new Fuxie);
    addMetaObject<FuxieCard>();
    addMetaObject<ShouxingCard>();
	skills << new Shaxue << new Shouxing;

    General *zhugejing = new General(this, "zhugejing", "qun", 4);
    zhugejing->addSkill(new Yanzuo);
    zhugejing->addSkill(new Zhuyin);
    zhugejing->addSkill(new Pijian);
    addMetaObject<YanzuoCard>();

    General *wenyuan = new General(this, "wenyuan", "shu", 3,false);
    wenyuan->addSkill(new Jianjiang);
    wenyuan->addSkill(new Kuishang);
    wenyuan->addSkill(new Shangjue);
	skills << new Kunli;

    General *ty_lincao = new General(this, "ty_lincao", "wu", 5,true,false,false,4);
    ty_lincao->addSkill(new Dufeng);
    ty_lincao->addSkill(new DufengRange);

    General *moqiongshu = new General(this, "moqiongshu", "wei", 3,false);
    moqiongshu->addSkill(new Wanchan);
    moqiongshu->addSkill(new Jiangzhi);
    addMetaObject<WanchanCard>();

    General *lvju = new General(this, "lvju", "wu", 4);
    lvju->addSkill(new Zhengyue);
    addMetaObject<ZhengyueCard>();

    General *panghong = new General(this, "panghong", "shu", 3);
    panghong->addSkill(new Pingzhi);
    panghong->addSkill(new Gangjian);
    addMetaObject<PingzhiCard>();


    General *ty_qinghe = new General(this, "ty_qinghe", "wei", 3,false);
    ty_qinghe->addSkill(new TyZhangji);
    ty_qinghe->addSkill(new TyZhengui);
    addMetaObject<TyZhenguiCard>();

    General *yue_diaochan = new General(this, "yue_diaochan", "qun", 3,false);
    yue_diaochan->addSkill(new Tianban);
    yue_diaochan->addSkill(new TianbanLimit);
    yue_diaochan->addSkill(new Diou);

    General *yue_zhouyu = new General(this, "yue_zhouyu", "wu", 3);
    yue_zhouyu->addSkill(new Guyin);
    yue_zhouyu->addSkill(new Pinglu);
    addMetaObject<PingluCard>();

    General *yue_caiyong = new General(this, "yue_caiyong", "qun", 3);
    yue_caiyong->addSkill(new TyJiaowei);
    yue_caiyong->addSkill(new Feibai);

    General *erliu = new General(this, "erliu", "wei", 3,false);
    erliu->addSkill(new Qinxin);
    erliu->addSkill(new Jiusi);
    addMetaObject<JiusiCard>();

    General *zhanghuai = new General(this, "zhanghuai", "wu", 3,false);
    zhanghuai->addSkill(new Laoyan);
    zhanghuai->addSkill(new TyJueyan);



}
ADD_PACKAGE(TenyearHc)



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












}
ADD_PACKAGE(TenyearMou)