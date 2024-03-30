#include "sp2.h"
//#include "client.h"
//#include "general.h"
//#include "skill.h"
//#include "standard-generals.h"
#include "engine.h"
#include "maneuvering.h"
//#include "json.h"
//#include "settings.h"
#include "clientplayer.h"
//#include "util.h"
#include "wrapped-card.h"
#include "room.h"
#include "roomthread.h"
#include "yjcm2013.h"
//#include "wind.h"






class Xingluan : public TriggerSkill
{
public:
    Xingluan(const QString &xingluan) : TriggerSkill(xingluan), xingluan(xingluan)
    {
        events << CardFinished;
        frequency = Frequent;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->getPhase() != Player::Play || player->getMark(xingluan + "-PlayClear") > 0) return false;
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.card->isKindOf("SkillCard") || use.to.length() != 1) return false;
        if (!player->askForSkillInvoke(this)) return false;
        room->broadcastSkillInvoke(objectName());
        room->addPlayerMark(player, xingluan + "-PlayClear");
        QList<int> ids;
        foreach (int id, room->getDrawPile()) {
            if (Sanguosha->getCard(id)->getNumber() == 6)
                ids << id;
        }
		if(xingluan=="olxingluan"){
			QList<ServerPlayer *> tos;
			foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
				if(p->getCardCount()>0)
					tos << p;
				else{
					foreach (const Card *c, player->getCards("j")) {
						if(c->getNumber()==6){
							tos << player;
							break;
						}
					}
				}
			}
			foreach (const Card *c, player->getCards("ej")) {
				if(c->getNumber()==6){
					tos << player;
					break;
				}
			}
			ServerPlayer *to = room->askForPlayerChosen(player,tos,xingluan,"olxingluan0:",true);
			if(to){
				QString choices = "olxingluan3";
				foreach (const Card *c, to->getCards("ej")) {
					if(c->getNumber()==6){
						choices = "olxingluan1+olxingluan3";
						break;
					}
				}
				if(room->askForChoice(player,xingluan,choices)=="olxingluan1"){
					QList<int> disabled_ids;
					foreach (const Card *c, to->getCards("ej")) {
						if(c->getNumber()!=6)
							disabled_ids << c->getId();
					}
					int id = room->askForCardChosen(player,to,"ej",xingluan,false,Card::MethodNone,disabled_ids);
					room->obtainCard(player, id, true);
				}else{
					if(!room->askForDiscard(to,xingluan,1,1,true,true,"olxingluan01:",".|.|6")){
						const Card *c = room->askForExchange(to,xingluan,1,1,true);
						if (c) room->obtainCard(player, c, false);
					}
				}
			}else{
				QList<int> ag_ids;
				if(!ids.isEmpty()){
					int id = ids.at(qrand() % ids.length());
					ag_ids << id;
					ids.removeOne(id);
					if(!ids.isEmpty())
						ag_ids << ids.at(qrand() % ids.length());
				}
				if(ag_ids.isEmpty()){
					player->drawCards(1,xingluan);
				}else{
					room->fillAG(ag_ids);
                    int id = room->askForAG(player, ag_ids, true, xingluan);
					room->clearAG();
					room->obtainCard(player, id, true);
				}
			}
			return false;
		}
        if (ids.isEmpty()) {
            if (xingluan == "xingluan") {
                LogMessage log;
                log.type = "#XingluanNoSix";
                log.arg = QString::number(6);
                room->sendLog(log);
            } else if (xingluan == "tenyearxingluan")
                player->drawCards(6, xingluan);
            return false;
        }
        int id = ids.at(qrand() % ids.length());
        room->obtainCard(player, id, true);
        return false;
    }
private:
    QString xingluan;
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
            //不用damage_point_turn-Clear这个mark，因为死亡时会清零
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
                        room->throwCard(card_id, p, player);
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




class Chijiec : public GameStartSkill
{
public:
    Chijiec() : GameStartSkill("chijiec")
    {
    }

    void onGameStart(ServerPlayer *player) const
    {
        if (!player->askForSkillInvoke(this)) return;
        Room *room = player->getRoom();
        room->broadcastSkillInvoke(objectName());

        QStringList kingdoms;
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            if (!kingdoms.contains(p->getKingdom()))
                kingdoms << p->getKingdom();
        }
        if (kingdoms.isEmpty()) return;
        QString kingdom = room->askForChoice(player, objectName(), kingdoms.join("+"));
        LogMessage log;
        log.type = "#ChijieKingdom";
        log.from = player;
        log.arg = kingdom;
        room->sendLog(log);
        room->setPlayerProperty(player, "kingdom", kingdom);
    }
};

WaishiCard::WaishiCard()
{
    will_throw = false;
    handling_method = Card::MethodNone;
}

bool WaishiCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && to_select != Self && to_select->getHandcardNum() >= subcardsLength();
}

void WaishiCard::onEffect(CardEffectStruct &effect) const
{
    ServerPlayer *a = effect.from;
    ServerPlayer *b = effect.to;
    if (a->isDead() || b->isDead()) return;

    QList<int> subcards = getSubcards();
    QList<int> hand = b->handCards();
    QList<int> ids;
    for (int i = 1; i <= subcards.length(); i++) {
        int id = hand.at(qrand() % hand.length());
        hand.removeOne(id);
        ids << id;
        if (hand.isEmpty()) break;
    }

    Room *room = a->getRoom();
    QList<CardsMoveStruct> exchangeMove;
    CardsMoveStruct move1(subcards, b, Player::PlaceHand,
        CardMoveReason(CardMoveReason::S_REASON_SWAP, a->objectName(), b->objectName(), "waishi", QString()));
    CardsMoveStruct move2(ids, a, Player::PlaceHand,
        CardMoveReason(CardMoveReason::S_REASON_SWAP, b->objectName(), a->objectName(), "waishi", QString()));
    exchangeMove.push_back(move1);
    exchangeMove.push_back(move2);
    room->moveCardsAtomic(exchangeMove, false);

    if (a->isDead() || b->isDead()) return;
    if (a->getKingdom() == b->getKingdom() || b->getHandcardNum() > a->getHandcardNum())
        a->drawCards(1, "waishi");
}

class Waishi : public ViewAsSkill
{
public:
    Waishi() : ViewAsSkill("waishi")
    {
    }

    int getKingdom(const Player *player) const
    {
        QStringList kingdoms;
        foreach (const Player *p, player->getAliveSiblings()) {
            if (!kingdoms.contains(p->getKingdom()))
                kingdoms << p->getKingdom();
        }
        if (!kingdoms.contains(player->getKingdom()))
            kingdoms << player->getKingdom();
        return kingdoms.length();
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *) const
    {
        return selected.length() < getKingdom(Self);
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (cards.isEmpty())
            return NULL;

        WaishiCard *c = new WaishiCard;
        c->addSubcards(cards);
        return c;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->usedTimes("WaishiCard") < 1 + player->getMark("&waishi_extra");
    }
};

class Renshe : public MasochismSkill
{
public:
    Renshe() : MasochismSkill("renshe")
    {
        frequency = Frequent;
    }

    void onDamaged(ServerPlayer *player, const DamageStruct &) const
    {
        if (!player->askForSkillInvoke(this)) return;
        Room *room = player->getRoom();
        room->broadcastSkillInvoke(objectName());

        QStringList kingdoms;
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            if (p->getKingdom() != player->getKingdom())
                kingdoms << p->getKingdom();
        }

        QStringList choices;
        if (!kingdoms.isEmpty())
            choices << "change";
        choices << "extra" << "draw";

        QString choice = room->askForChoice(player, objectName(), choices.join("+"));
        if (choice == "change") {
            QString kingdom = room->askForChoice(player, "renshe_change", kingdoms.join("+"));
            LogMessage log;
            log.type = "#ChijieKingdom";
            log.from = player;
            log.arg = kingdom;
            room->sendLog(log);
            room->setPlayerProperty(player, "kingdom", kingdom);
        } else if (choice == "extra") {
            LogMessage log;
            log.type = "#FumianFirstChoice";
            log.from = player;
            log.arg = "renshe:extra";
            room->sendLog(log);
            room->addPlayerMark(player, "&waishi_extra");
        } else {
            ServerPlayer *target = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@renshe-target");
            room->doAnimate(1, player->objectName(), target->objectName());
            QList<ServerPlayer *> all;
            all << player << target;
            room->sortByActionOrder(all);
            room->drawCards(all, 1, objectName());
        }
    }
};

class RensheMark : public TriggerSkill
{
public:
    RensheMark() : TriggerSkill("#renshe-mark")
    {
        events << EventPhaseChanging;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        PhaseChangeStruct change = data.value<PhaseChangeStruct>();
        if (change.from == Player::Play)
            room->setPlayerMark(player, "&waishi_extra", 0);
        else if (change.to == Player::NotActive)
            room->setPlayerMark(player, "&waishi_extra", 0);
        return false;
    }
};







class NewZhuiji : public DistanceSkill
{
public:
    NewZhuiji() : DistanceSkill("newzhuiji")
    {
    }

    int getFixed(const Player *from, const Player *to) const
    {
        if (from->hasSkill(this) && to->getHp()<=from->getHp())
            return 1;
        return 0;
    }
};

class NewShichou : public TargetModSkill
{
public:
    NewShichou(const QString shichou) : TargetModSkill(shichou), shichou(shichou)
    {
        frequency = NotFrequent;
    }

    int getExtraTargetNum(const Player *from, const Card *) const
    {
        if (from->hasSkill(this)) {
            if (shichou == "newshichou")
                return qMax(1, from->getLostHp());
            else if (shichou == "olnewshichou")
                return from->getLostHp() + 1;
            return 0;
        } else
            return 0;
    }
private:
    QString shichou;
};


class OLNewZhuiji : public TriggerSkill
{
public:
    OLNewZhuiji() : TriggerSkill("olnewzhuiji")
    {
        events << TargetSpecified;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("Slash")) return false;
        foreach (ServerPlayer *p, use.to) {
            if (player->isDead()) return false;
            if (p->isDead() || p->isNude() || player->distanceTo(p) != 1) continue;
            room->sendCompulsoryTriggerLog(player, this);

            QString prompt = "@olnewzhuiji1";

            DummyCard *dummy = new DummyCard;
            dummy->deleteLater();
            foreach (const Card *c, p->getEquips())
                dummy->addSubcard(c);
            if (dummy->subcardsLength() <= 0 || p->isCardLimited(dummy, Card::MethodRecast))
                prompt = "@olnewzhuiji2";

            if (prompt.endsWith("2")) {
                if (!p->canDiscard(p, "he")) {
                    LogMessage log;
                    log.type = "#OLNewZhuijiLog";
                    log.from = p;
                    room->sendLog(log);
                    room->showAllCards(p);
                } else
                    room->askForDiscard(p, objectName(), 1, 1, false, true, prompt);
                continue;
            }

            if (room->askForDiscard(p, objectName(), 1, 1, true, true, prompt)) continue;
            LogMessage log;
            log.type = "$RecastCard";
            log.from = p;
            log.card_str = ListI2S(dummy->getSubcards()).join("+");
            room->sendLog(log);

            room->moveCardTo(dummy, p, NULL, Player::DiscardPile, CardMoveReason(CardMoveReason::S_REASON_RECAST, p->objectName(), "olnewzhuiji", ""));
            p->drawCards(dummy->subcardsLength(), "recast");
        }
        return false;
    }
};

class OLNewZhuijiBf : public DistanceSkill
{
public:
    OLNewZhuijiBf() : DistanceSkill("#olnewzhuijibf")
    {
    }

    int getFixed(const Player *from, const Player *to) const
    {
        if (from->hasSkill(this) && to->getHp()<=from->getHp())
            return 1;
        return 0;
    }
};



class NewYongdi : public MasochismSkill
{
public:
    NewYongdi() : MasochismSkill("newyongdi")
    {
        frequency = Limited;
        limit_mark = "@newyongdiMark";
    }

    void onDamaged(ServerPlayer *player, const DamageStruct &) const
    {
        if (player->getMark("@newyongdiMark") <= 0) return;
        Room *room = player->getRoom();

        QList<ServerPlayer *> males;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->isMale())
                males << p;
        }
        if (males.isEmpty()) return;

        ServerPlayer *male = room->askForPlayerChosen(player, males, objectName(), "@newyongdi-invoke", true, true);
        if (!male) return;

        room->broadcastSkillInvoke(objectName());
        room->doSuperLightbox(player, "newyongdi");
        room->removePlayerMark(player, "@newyongdiMark");

        room->gainMaxHp(male, 1, objectName());

        if (male->isLord()) return;
        QStringList skills;

        foreach (const Skill *skill, male->getGeneral()->getVisibleSkillList()) {
            if (skill->isLordSkill() && !male->hasLordSkill(skill, true) && !skills.contains(skill->objectName()))
                skills << skill->objectName();
        }

        if (male->getGeneral2()) {
            foreach (const Skill *skill, male->getGeneral2()->getVisibleSkillList()) {
                if (skill->isLordSkill() && !male->hasLordSkill(skill, true) && !skills.contains(skill->objectName()))
                    skills << skill->objectName();
            }
        }

        if (skills.isEmpty()) return;
        room->handleAcquireDetachSkills(male, skills);
        return;
    }
};

NewxuehenCard::NewxuehenCard()
{
}

bool NewxuehenCard::targetFilter(const QList<const Player *> &targets, const Player *, const Player *Self) const
{
    return targets.length() < Self->getLostHp();
}

void NewxuehenCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const
{
    foreach (ServerPlayer *p, targets) {
        if (p->isAlive() && !p->isChained()) {
            room->setPlayerChained(p);
        }
    }
    if (source->isDead()) return;

    ServerPlayer *to = room->askForPlayerChosen(source, targets, "newxuehen", "@newxuehen-invoke");
    room->doAnimate(1, source->objectName(), to->objectName());
    room->damage(DamageStruct("newxuehen", source, to, 1, DamageStruct::Fire));
}

class Newxuehen : public OneCardViewAsSkill
{
public:
    Newxuehen() : OneCardViewAsSkill("newxuehen")
    {
        filter_pattern = ".|red";
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("NewxuehenCard") && player->getLostHp() > 0;
    }

    const Card *viewAs(const Card *originalCard) const
    {
        NewxuehenCard *card = new NewxuehenCard;
        card->addSubcard(originalCard);
        return card;
    }
};

class NewHuxiao : public TriggerSkill
{
public:
    NewHuxiao() : TriggerSkill("newhuxiao")
    {
        events << Damage;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (damage.nature != DamageStruct::Fire || !damage.from || damage.from->isDead() || !damage.from->hasSkill(this) ||
            damage.to->isDead()) return false;
        room->sendCompulsoryTriggerLog(damage.from, objectName(), true, true);
        damage.to->drawCards(1, objectName());
        room->addPlayerMark(damage.from, "newhuxiao_from-Clear");
        room->addPlayerMark(damage.to, "newhuxiao_to-Clear");
        return false;
    }
};

class NewHuxiaoTargetMod : public TargetModSkill
{
public:
    NewHuxiaoTargetMod() : TargetModSkill("#newhuxiao-target")
    {
        pattern = "^SkillCard";
    }

    int getResidueNum(const Player *from, const Card *, const Player *to) const
    {
        if (from->getMark("newhuxiao_from-Clear") > 0 && to && to->getMark("newhuxiao_to-Clear") > 0)
            return 1000;
        else
            return 0;
    }
};

class NewWuji : public PhaseChangeSkill
{
public:
    NewWuji() : PhaseChangeSkill("newwuji")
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

        room->doSuperLightbox(player, "newwuji");

        room->setPlayerMark(player, "newwuji", 1);
        if (room->changeMaxHpForAwakenSkill(player, 1, objectName())) {
            room->recover(player, RecoverStruct("newwuji", player));

            if (player->isAlive())
                room->handleAcquireDetachSkills(player, "-newhuxiao");

            if (player->isDead()) return false;
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                foreach (const Card *c, p->getCards("ej")) {
                    if (Sanguosha->getEngineCard(c->getEffectiveId())->objectName() == "blade") {
                        room->obtainCard(player, c, true);
                        return false;
                    }
                }
            }

            QList<int> list = room->getDrawPile() + room->getDiscardPile();
            foreach (int id, list) {
                if (Sanguosha->getEngineCard(id)->objectName() == "blade") {
                    room->obtainCard(player, id, true);
                    return false;
                }
            }
        }
        return false;
    }
};


class MobileYingyuan : public TriggerSkill
{
public:
    MobileYingyuan() : TriggerSkill("mobileyingyuan")
    {
        events << CardsMoveOneTime;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!player->hasFlag("CurrentPlayer")) return false;

        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (move.to_place != Player::DiscardPile) return false;
        if (move.from_places.contains(Player::PlaceTable) && (move.reason.m_reason == CardMoveReason::S_REASON_USE ||
             move.reason.m_reason == CardMoveReason::S_REASON_LETUSE)) {
            const Card *card = move.reason.m_extraData.value<const Card *>();
            if (!card || card->isKindOf("SkillCard") || !room->CardInPlace(card, Player::DiscardPile)) return false;
            if (!move.from || move.from != player) return false;

            QString name = card->objectName();
            if (card->isKindOf("Slash"))
                name = "slash";
            if (player->getMark("mobileyingyuan" + name + "-Clear") > 0) return false;

            player->tag["mobileyingyuanCard"] = QVariant::fromValue(card);
            ServerPlayer *target = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(),
                                                            "@mobileyingyuan:" + card->objectName(), true, true);
            player->tag.remove("mobileyingyuanCard");
            if (!target) return false;
            room->broadcastSkillInvoke(objectName());
            room->addPlayerMark(player, "mobileyingyuan" + name + "-Clear");

            CardMoveReason reason(CardMoveReason::S_REASON_GIVE, player->objectName(), target->objectName(), "mobileyingyuan", QString());
            room->obtainCard(target, card, reason, true);
        }
        return false;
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



class MobileWangzun : public PhaseChangeSkill
{
public:
    MobileWangzun() : PhaseChangeSkill("mobilewangzun")
    {
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive() && target->getPhase() == Player::RoundStart;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (player->isDead()) return false;
            if (p->isDead() || !p->hasSkill(this) || player->getHp() <= p->getHp()) continue;
            room->sendCompulsoryTriggerLog(p, objectName(), true, true);
            if (player->isLord()) {
                p->drawCards(2, objectName());
                room->addMaxCards(player, -1);
            } else
                p->drawCards(1, objectName());
        }
        return false;
    }
};

MobileTongjiCard::MobileTongjiCard()
{
    mute = true;
}

bool MobileTongjiCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    if (!targets.isEmpty()) return false;
    if (to_select->hasFlag("MobileTongjiSlashSource") || to_select == Self) return false;

    const Player *from = NULL;
    foreach (const Player *p, Self->getAliveSiblings()) {
        if (p->hasFlag("MobileTongjiSlashSource")) {
            from = p;
            break;
        }
    }
    const Card *slash = Card::Parse(Self->property("mobiletongji").toString());
    if (from && !from->canSlash(to_select, slash, false)) return false;
    return to_select->hasSkill("mobiletongji") && Self->inMyAttackRange(to_select, subcards);
}

void MobileTongjiCard::onUse(Room *room, CardUseStruct &card_use) const
{
    CardUseStruct use = card_use;
    QVariant data = QVariant::fromValue(use);
    RoomThread *thread = room->getThread();

    thread->trigger(PreCardUsed, room, card_use.from, data);
    use = data.value<CardUseStruct>();

    room->broadcastSkillInvoke("mobiletongji");
    room->notifySkillInvoked(card_use.to.first(), "mobiletongji");

    LogMessage log;
    log.from = card_use.from;
    log.to << card_use.to;
    log.type = "$MobileTongjiUse";
    log.card_str = ListI2S(subcards).join("+");
    log.arg = "mobiletongji";
    room->sendLog(log);
    room->doAnimate(1, card_use.from->objectName(), card_use.to.first()->objectName());

    CardMoveReason reason(CardMoveReason::S_REASON_THROW, card_use.from->objectName(), QString(), "mobiletongji", QString());
    room->moveCardTo(this, card_use.from, NULL, Player::DiscardPile, reason, true);

    thread->trigger(CardUsed, room, card_use.from, data);
    use = data.value<CardUseStruct>();
    thread->trigger(CardFinished, room, card_use.from, data);
}

void MobileTongjiCard::onEffect(CardEffectStruct &effect) const
{
    effect.to->setFlags("MobileTongjiTarget");
}

class MobileTongjiVS : public OneCardViewAsSkill
{
public:
    MobileTongjiVS() : OneCardViewAsSkill("mobiletongji")
    {
        filter_pattern = ".";
        response_pattern = "@@mobiletongji";
    }

    const Card *viewAs(const Card *originalCard) const
    {
        MobileTongjiCard *c = new MobileTongjiCard;
        c->addSubcard(originalCard);
        return c;
    }
};

class MobileTongji : public TriggerSkill
{
public:
    MobileTongji() : TriggerSkill("mobiletongji")
    {
        events << TargetConfirming;
        view_as_skill = new MobileTongjiVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("Slash")) return false;
        if (!use.to.contains(player) || !player->canDiscard(player, "he")) return false;

        bool yuanshu = false;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->isDead() || !p->hasSkill(this) || p == use.from) continue;
            if (!player->inMyAttackRange(p) || !use.from->canSlash(p, use.card, false)) continue;
            yuanshu = true;
            break;
        }
        if (!yuanshu) return false;

        QString prompt = "@mobiletongji:" + use.from->objectName();
        room->setPlayerFlag(use.from, "MobileTongjiSlashSource");
        player->tag["mobiletongji-card"] = QVariant::fromValue(use.card); // for the server (AI)
        room->setPlayerProperty(player, "mobiletongji", use.card->toString()); // for the client (UI)

        if (room->askForUseCard(player, "@@mobiletongji", prompt, -1, Card::MethodDiscard)) {
            player->tag.remove("mobiletongji-card");
            room->setPlayerProperty(player, "mobiletongji", QString());
            room->setPlayerFlag(use.from, "-MobileTongjiSlashSource");
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (p->hasFlag("MobileTongjiTarget")) {
                    p->setFlags("-MobileTongjiTarget");
                    if (!use.from->canSlash(p, false))
                        return false;
                    use.to.removeOne(player);
                    use.to.append(p);
                    room->sortByActionOrder(use.to);
                    data = QVariant::fromValue(use);
                    room->getThread()->trigger(TargetConfirming, room, p, data);
                    return false;
                }
            }
        } else {
            player->tag.remove("mobiletongji-card");
            room->setPlayerProperty(player, "mobiletongji", QString());
            room->setPlayerFlag(use.from, "-MobileTongjiSlashSource");
        }
        return false;
    }
};



SP2Package::SP2Package()
    : Package("sp2")
{
    General *fanchou = new General(this, "fanchou", "qun", 4);
    fanchou->addSkill(new Xingluan("xingluan"));
	skills << new Xingluan("tenyearxingluan");

    General *tenyear_xunchen = new General(this, "tenyear_xunchen", "qun", 3);
    tenyear_xunchen->addSkill(new TenyearFenglve);
    tenyear_xunchen->addSkill(new Anyong);
    tenyear_xunchen->addSkill(new AnyongRecord);
    related_skills.insertMulti("anyong", "#anyong");


    General *xingdaorong = new General(this, "xingdaorong", "qun", 6, true, false, false, 4);
    xingdaorong->addSkill(new Xuhe);


    General *nanshengmi = new General(this, "nanshengmi", "qun", 3);
    nanshengmi->addSkill(new Chijiec);
    nanshengmi->addSkill(new Waishi);
    nanshengmi->addSkill(new Renshe);
    nanshengmi->addSkill(new RensheMark);
    related_skills.insertMulti("renshe", "#renshe-mark");

    General *new_spmachao = new General(this, "new_spmachao", "qun", 4);
    new_spmachao->addSkill(new NewZhuiji);
    new_spmachao->addSkill(new NewShichou("newshichou"));


    General *ol_new_spmachao = new General(this, "ol_new_spmachao", "qun", 4);
    ol_new_spmachao->addSkill(new OLNewZhuiji);
    ol_new_spmachao->addSkill(new OLNewZhuijiBf);
    ol_new_spmachao->addSkill(new NewShichou("olnewshichou"));
    related_skills.insertMulti("olnewzhuiji", "#olnewzhuijibf");


    General *second_new_sp_jiaxu = new General(this, "second_new_sp_jiaxu", "wei", 3);
    second_new_sp_jiaxu->addSkill("zhenlve");
    second_new_sp_jiaxu->addSkill("jianshu");
    second_new_sp_jiaxu->addSkill(new NewYongdi);

    General *new_guanyinping = new General(this, "new_guanyinping", "shu", 3, false);
    new_guanyinping->addSkill(new Newxuehen);
    new_guanyinping->addSkill(new NewHuxiao);
    new_guanyinping->addSkill(new NewHuxiaoTargetMod);
    new_guanyinping->addSkill(new NewWuji);
    related_skills.insertMulti("newhuxiao", "#newhuxiao-target");


    General *new_mobile_maliang = new General(this, "new_mobile_maliang", "shu", 3);
    new_mobile_maliang->addSkill("zishu");
    new_mobile_maliang->addSkill(new MobileYingyuan);








    General *tenyear_dongcheng = new General(this, "tenyear_dongcheng", "qun", 4);
    tenyear_dongcheng->addSkill(new Xuezhao("xuezhao"));

    General *second_tenyear_dongcheng = new General(this, "second_tenyear_dongcheng", "qun", 4);
    second_tenyear_dongcheng->addSkill(new Xuezhao("secondxuezhao"));



    General *mobile_yuanshu = new General(this, "mobile_yuanshu", "qun", 4);
    mobile_yuanshu->addSkill(new MobileWangzun);
    mobile_yuanshu->addSkill(new MobileTongji);



    addMetaObject<TenyearFenglveCard>();
    addMetaObject<TenyearFenglveGiveCard>();
    addMetaObject<WaishiCard>();
    addMetaObject<NewxuehenCard>();
    addMetaObject<XuezhaoCard>();
    addMetaObject<SecondXuezhaoCard>();
    addMetaObject<MobileTongjiCard>();

}

ADD_PACKAGE(SP2)
