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
#include "sp4.h"




class MobileShouye : public TriggerSkill
{
public:
    MobileShouye() : TriggerSkill("mobileshouye")
    {
        events << TargetConfirmed << BeforeCardsMove;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == TargetConfirmed) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->isKindOf("SkillCard") || use.to.length() != 1 || !use.to.contains(player)) return false;
            if (!use.from || use.from->isDead() || use.from == player) return false;
            if (player->getMark("mobileshouye-Clear") > 0 || !room->hasCurrent()) return false;
            player->tag["mobileshouyeForAI"] = data;
            bool invoke = player->askForSkillInvoke(this, QVariant::fromValue(use.from));
            player->tag.remove("mobileshouyeForAI");
            if (!invoke) return false;
            room->broadcastSkillInvoke(objectName());
            room->addPlayerMark(player, "mobileshouye-Clear");

            QString shouce = room->askForChoice(player, objectName(), "kaicheng+qixi");
            QString gongce = room->askForChoice(use.from, objectName(), "quanjun+fenbing");
            LogMessage log;
            log.type = "#MobileshouyeDuice";
            log.from = player;
            log.arg = "mobileshouye:" + shouce;
            log.to << use.from;
            log.arg2 = "mobileshouye:" + gongce;
            room->sendLog(log);

            if ((shouce == "kaicheng" && gongce == "fenbing") || (shouce == "qixi" && gongce == "quanjun")) {
                log.type = "#MobileshouyeDuiceSucceed";
                room->sendLog(log);
                use.nullified_list << player->objectName();
                data = QVariant::fromValue(use);
                room->setCardFlag(use.card, objectName() + player->objectName());
            } else {
                log.type = "#MobileshouyeDuiceFail";
                room->sendLog(log);
            }
        } else {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.from_places.contains(Player::PlaceTable) && move.to_place == Player::DiscardPile
                    && move.reason.m_reason == CardMoveReason::S_REASON_USE) {
                const Card *card = move.reason.m_extraData.value<const Card *>();
                if (!card || !card->hasFlag(objectName() + player->objectName())) return false;
                room->setCardFlag(card, "-" + objectName() + player->objectName());
                QList<int> ids;
                if (card->isVirtualCard())
                    ids = card->getSubcards();
                else
                    ids << card->getEffectiveId();

                if (ids.isEmpty() || !room->CardInTable(card)) return false;
                player->obtainCard(card, true);
                move.removeCardIds(ids);
                data = QVariant::fromValue(move);
            }
        }
        return false;
    }
};

MobileLiezhiCard::MobileLiezhiCard()
{
}

bool MobileLiezhiCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.length() < 2 && Self->canDiscard(to_select, "hej") && to_select != Self;
}

void MobileLiezhiCard::onEffect(CardEffectStruct &effect) const
{
    if (effect.from->isDead() || effect.to->isDead()) return;
    if (!effect.from->canDiscard(effect.to, "hej")) return;
    Room *room = effect.from->getRoom();
    int card_id = room->askForCardChosen(effect.from, effect.to, "hej", "mobileliezhi", false, Card::MethodDiscard);
    room->throwCard(card_id, room->getCardPlace(card_id) == Player::PlaceDelayedTrick ? NULL : effect.to, effect.from);
}

class MobileLiezhiVS : public ZeroCardViewAsSkill
{
public:
    MobileLiezhiVS() : ZeroCardViewAsSkill("mobileliezhi")
    {
        response_pattern = "@@mobileliezhi";
    }

    const Card *viewAs() const
    {
        return new MobileLiezhiCard;
    }

    bool isEnabledAtPlay(const Player *) const
    {
        return false;
    }
};

class MobileLiezhi : public TriggerSkill
{
public:
    MobileLiezhi() : TriggerSkill("mobileliezhi")
    {
        events << EventPhaseStart << Death << EventLoseSkill << Damaged;
        view_as_skill = new MobileLiezhiVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->hasSkill(this) && player->getPhase() == Player::Start && player->isAlive()) {
                if (player->getMark("mobileliezhi_disabled") > 0) return false;
                bool candis = false;
                foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                    if (player->canDiscard(p, "hej")) {
                        candis = true;
                        break;
                    }
                }
                if (!candis) return false;
                room->askForUseCard(player, "@@mobileliezhi", "@mobileliezhi");
            } else if (player->getPhase() == Player::Finish && player->hasSkill(this, true)) {
                if (player->getMark("mobileliezhi_disabled") <= 0) return false;
                room->setPlayerMark(player, "mobileliezhi_disabled", 0);
            }
        } else if (event == Damaged) {
            if (!player->isAlive() || !player->hasSkill(this)) return false;
            LogMessage log;
            log.type = "#MobileliezhiDisabled";
            log.from = player;
            log.arg = objectName();
            room->sendLog(log);
            room->notifySkillInvoked(player, objectName());
            room->broadcastSkillInvoke(objectName());
            room->addPlayerMark(player, "mobileliezhi_disabled");
        } else {
            if (event == Death) {
                DeathStruct death = data.value<DeathStruct>();
                if (death.who != player || !player->hasSkill(this)) return false;
            } else if (event == EventLoseSkill) {
                if (data.toString() != objectName() || player->isDead()) return false;
            }
            if (player->getMark("mobileliezhi_disabled") <= 0) return false;
            room->setPlayerMark(player, "mobileliezhi_disabled", 0);
        }
        return false;
    }
};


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



class SpFenxin : public TriggerSkill
{
public:
    SpFenxin() : TriggerSkill("spfenxin")
    {
        events << Death;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DeathStruct death = data.value<DeathStruct>();
        if (death.who == player) return false;
        QString role = death.who->getRole();
        if (player->getMark("jieyuan_" + role + "-Keep") > 0) return false;
        room->addPlayerMark(player, "jieyuan_" + role + "-Keep");
        room->sendCompulsoryTriggerLog(player, objectName(), true, true);
        return false;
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

JixuCard::JixuCard()
{
}

bool JixuCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    if (targets.isEmpty())
        return to_select != Self;
    else {
        int hp = targets.first()->getHp();
        return to_select != Self && to_select->getHp() == hp;
    }
}

void JixuCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const
{
    bool has_slash = false;
    foreach (const Card *c, source->getCards("h")) {
        if (c->isKindOf("Slash")) {
            has_slash = true;
            break;
        }
    }

    QStringList choices;
    QList<ServerPlayer *> players;
    foreach (ServerPlayer *p, targets) {
        if (source->isDead()) return;
        if (p->isDead()) continue;
        QString choice = room->askForChoice(p, "jixu", "has+not", QVariant::fromValue(source));
        if (p->isAlive()) {
            choices << choice;
            players << p;
        }
    }
    if (choices.isEmpty() || players.isEmpty()) return;

    QList<ServerPlayer *> nots;
    QList<ServerPlayer *> hass;

    int i = -1;
    foreach (ServerPlayer *p, players) {
        i++;
        if (i > choices.length()) break;
        if (p->isDead()) continue;

        QString str = choices.at(i);
        QString result = "wrong";
        if ((str == "has" && has_slash) || (str == "not" && !has_slash))
            result = "correct";

        LogMessage log;
        log.type = "#JixuChoice";
        log.from = p;
        log.arg = "jixu:" + str;
        log.arg2 = "jixu:" + result;
        room->sendLog(log);
        if (str == "has")
            hass << p;
        else
            nots << p;
    }

    if (has_slash) {
        if (nots.isEmpty()) {
            LogMessage log;
            log.type = "#JixuStop";
            log.from = source;
            room->sendLog(log);

            source->endPlayPhase(false);
            return;
        }
        foreach (ServerPlayer *p, nots) {
            room->addPlayerMark(p, "jixu_choose_not" + source->objectName() + "-PlayClear");
            room->addPlayerMark(p, "&jixu_wrong-PlayClear");
        }
        source->drawCards(nots.length(), "jixu");
    } else {
        if (hass.isEmpty()) {
            LogMessage log;
            log.type = "#JixuStop";
            log.from = source;
            room->sendLog(log);

            source->endPlayPhase(false);
            return;
        }
        foreach (ServerPlayer *p, hass) {
            if (source->isDead()) return;
            if (p->isDead() || !source->canDiscard(p, "he")) continue;
            int id = room->askForCardChosen(source, p, "he", "jixu", false, Card::MethodDiscard);
            room->throwCard(id, p, source);
        }
        source->drawCards(hass.length(), "jixu");
    }
}

class JixuVS : public ZeroCardViewAsSkill
{
public:
    JixuVS() : ZeroCardViewAsSkill("jixu")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("JixuCard");
    }

    const Card *viewAs() const
    {
        return new JixuCard;
    }
};

class Jixu : public TriggerSkill
{
public:
    Jixu() :TriggerSkill("jixu")
    {
        //events << TargetSpecified; 这个时机加目标，会崩
        events << CardUsed;
        view_as_skill = new JixuVS;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("Slash")) return false;

        QList<ServerPlayer *> add;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->isAlive() && !use.to.contains(p) && p->getMark("jixu_choose_not" + player->objectName() + "-PlayClear") > 0
                    && player->canSlash(p, use.card, false)) {
                add << p;
                use.to.append(p);
            }
        }

        if (!add.isEmpty()) {
            room->sortByActionOrder(add);
            foreach (ServerPlayer *p, add)
                room->doAnimate(1, player->objectName(), p->objectName());

            LogMessage log;
            log.type = "#JixuSlash";
            log.from = player;
            log.arg = objectName();
            log.to = add;
            log.card_str = use.card->toString();
            room->sendLog(log);
            room->notifySkillInvoked(player, objectName());
            room->broadcastSkillInvoke(objectName());

            room->sortByActionOrder(use.to);
            data = QVariant::fromValue(use);
        }
        return false;
    }
};

KannanCard::KannanCard()
{
}

bool KannanCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return Self->canPindian(to_select) && targets.isEmpty() && to_select->getMark("kannan_target-PlayClear") <= 0;
}

void KannanCard::onEffect(CardEffectStruct &effect) const
{
    if (!effect.from->canPindian(effect.to, false)) return;

    Room *room = effect.from->getRoom();
    int n = effect.from->pindianInt(effect.to, "kannan");
    if (n == 1) {
        room->addPlayerMark(effect.from, "kannan-PlayClear");
        room->addPlayerMark(effect.from, "&kannan");
    } else if (n == -1) {
        room->addPlayerMark(effect.to, "kannan_target-PlayClear");
        room->addPlayerMark(effect.to, "&kannan");
    }
}

class KannanVS : public ZeroCardViewAsSkill
{
public:
    KannanVS() : ZeroCardViewAsSkill("kannan")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        if (player->getMark("kannan-PlayClear") > 0) return false;
        if (player->usedTimes("KannanCard") >= player->getHp()) return false;
        foreach (const Player *p, player->getAliveSiblings()) {
            if (player->canPindian(p) && p->getMark("kannan_target-PlayClear") <= 0)
                return true;
        }
        return false;
    }

    const Card *viewAs() const
    {
        return new KannanCard;
    }
};

class Kannan : public TriggerSkill
{
public:
    Kannan() :TriggerSkill("kannan")
    {
        events << CardUsed << ConfirmDamage << CardFinished;
        view_as_skill = new KannanVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *, QVariant &data) const
    {
        if (event == CardUsed) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card->isKindOf("Slash") || use.from->isDead() || use.from->getMark("&kannan") <= 0) return false;
            int n = use.from->getMark("&kannan");
            room->setPlayerMark(use.from, "&kannan", 0);
            room->setTag("kannan_damage" + use.card->toString() + use.from->objectName(), n);
        } else if (event == ConfirmDamage) {
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.card) return false;
            int n = room->getTag("kannan_damage" + damage.card->toString() + damage.from->objectName()).toInt();
            if (n <= 0 || damage.from->isDead() || damage.to->isDead()) return false;
            LogMessage log;
            log.type = "#KannanDamage";
            log.from = damage.from;
            log.arg = QString::number(damage.damage);
            log.arg2 = QString::number(damage.damage += n);
            log.to << damage.to;
            room->sendLog(log);
            data = QVariant::fromValue(damage);
        } else {
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->isKindOf("SkillCard")) return false;
            room->removeTag("kannan_damage" + use.card->toString() + use.from->objectName());
        }
        return false;
    }
};

class Jijun : public TriggerSkill
{
public:
    Jijun() :TriggerSkill("jijun")
    {
        events << CardsMoveOneTime << TargetSpecified;
        frequency = Frequent;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == TargetSpecified) {
            if (player->getPhase() != Player::Play) return false;
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->isKindOf("SkillCard")) return false;
            if (use.card->isKindOf("Weapon") || !use.card->isKindOf("EquipCard")) {
                if (!use.to.contains(player)) return false;
                if (!player->askForSkillInvoke(this)) return false;
                room->broadcastSkillInvoke(objectName());
                JudgeStruct judge;
                judge.pattern = ".";
                judge.play_animation = false;
                judge.who = player;
                judge.reason = objectName();
                room->judge(judge);
            }
        } else {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (!move.to && move.to_place == Player::DiscardPile && move.reason.m_skillName == objectName() &&
                    move.reason.m_reason == CardMoveReason::S_REASON_JUDGEDONE)
                player->addToPile("jjfang", move.card_ids);
        }
        return false;
    }
};

FangtongCard::FangtongCard()
{
    will_throw = false;
    target_fixed = true;
    mute = true;
    handling_method = Card::MethodNone;
}

void FangtongCard::onUse(Room *, CardUseStruct &) const
{
}

class FangtongVS : public ViewAsSkill
{
public:
    FangtongVS() : ViewAsSkill("fangtong")
    {
        expand_pile = "jjfang";
    }

    bool viewFilter(const QList<const Card *> &, const Card *to_select) const
    {
        return Self->getPile("jjfang").contains(to_select->getEffectiveId());
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (cards.isEmpty())
            return NULL;

        FangtongCard *c = new FangtongCard;
        c->addSubcards(cards);
        return c;
    }

    bool isEnabledAtPlay(const Player *) const
    {
        return false;
    }

    bool isEnabledAtResponse(const Player *, const QString &pattern) const
    {
        return pattern == "@@fangtong!";
    }
};

class Fangtong : public PhaseChangeSkill
{
public:
    Fangtong() : PhaseChangeSkill("fangtong")
    {
        view_as_skill = new FangtongVS;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Finish) return false;
        if (player->getPile("jjfang").isEmpty()) return false;

        if (!player->canDiscard(player, "he")) return false;
        const Card *c = room->askForCard(player, "..", "fangtong-invoke", QVariant(), objectName());
        if (!c) return false;
        room->broadcastSkillInvoke(objectName());

        if (player->isDead() || player->getPile("jjfang").isEmpty()) return false;

        CardMoveReason reason(CardMoveReason::S_REASON_REMOVE_FROM_PILE, player->objectName(), "fangtong", QString());
        const Card *card = NULL;
        QList<int> fang = player->getPile("jjfang");
        if (fang.length() == 1)
            card = Sanguosha->getCard(fang.first());
        else {
            card = room->askForUseCard(player, "@@fangtong!", "@fangtong");
            if (!card) {
                card = Sanguosha->getCard(fang.at(qrand() % fang.length()));
            }
        }
        if (!card) return false;
        room->throwCard(card, reason, NULL);

        if (player->isDead()) return false;

        int num = Sanguosha->getCard(c->getSubcards().first())->getNumber();
        QList<int> ids;
        if (card->isVirtualCard())
            ids = card->getSubcards();
        else
            ids << card->getEffectiveId();
        foreach (int id, ids) {
            num += Sanguosha->getCard(id)->getNumber();
        }
        if (num != 36) return false;

        ServerPlayer *target = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@fangtong-damage");
        room->doAnimate(1, player->objectName(), target->objectName());
        room->damage(DamageStruct(objectName(), player, target, 3, DamageStruct::Thunder));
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

            int zhu = player->getMark("&lxzhu"), number = judge.pattern.toInt();
            if (number >= zhu) return false;

            const Card *card = room->askForDiscard(player, objectName(), zhu, zhu);

            if (!card) {
                room->loseHp(HpLostStruct(player, zhu, objectName(), player));
                return false;
            }
            int dis = zhu - card->subcardsLength();
            if (dis <= 0) return false;
            room->loseHp(HpLostStruct(player, dis, objectName(), player));
        }
        return false;
    }
};

class LixunJudge : public TriggerSkill
{
public:
    LixunJudge() : TriggerSkill("#lixun-judge")
    {
        events << FinishJudge;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent, Room *, ServerPlayer *, QVariant &data) const
    {
        JudgeStruct *judge = data.value<JudgeStruct *>();
        if (judge->reason != "lixun") return false;
        judge->pattern = QString::number(judge->card->getNumber());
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

        int hand = 0;
        int pile = 0;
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
        log.card_str = IntList2StringList(player->handCards()).join("+");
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
            log.card_str = IntList2StringList(ids1).join("+");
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

class Zhaohuo : public TriggerSkill
{
public:
    Zhaohuo() : TriggerSkill("zhaohuo")
    {
        events << Dying;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DyingStruct dying = data.value<DyingStruct>();
        if (dying.who == player) return false;
        if (player->getMaxHp() == 1) return false;
        int n = qrand() % 2 + 1;
        if (player->isJieGeneral())
            n += 2;
        room->sendCompulsoryTriggerLog(player, objectName(), true, true, n);
        if (player->getMaxHp() < 1) {
            room->gainMaxHp(player, 1 - player->getMaxHp(), objectName());
        } else {
            int change = player->getMaxHp() - 1;
            room->loseMaxHp(player, change, objectName());
            player->drawCards(change, objectName());
        }
        return false;
    }
};

class Yixiang : public TriggerSkill
{
public:
    Yixiang() : TriggerSkill("yixiang")
    {
        events << TargetConfirmed;
        frequency = Frequent;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->getMark("yixiang-Clear") > 0 || !room->hasCurrent()) return false;
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.card->isKindOf("SkillCard")) return false;
        if (!use.from || use.from->isDead() || use.from->getHp() <= player->getHp() || !use.to.contains(player)) return false;
        QList<int> get;
        foreach (int id, room->getDrawPile()) {
            const Card *c = Sanguosha->getCard(id);
            if (!c->isKindOf("BasicCard")) continue;
            foreach (const Card *card, player->getCards("he")) {
                if (card->sameNameWith(c)) continue;
                get << id;
                break;
            }
        }
        if (get.isEmpty()) return false;
        if (!player->askForSkillInvoke(this)) return false;
        room->broadcastSkillInvoke(objectName());
        room->addPlayerMark(player, "yixiang-Clear");
        int id = get.at(qrand() % get.length());
        player->obtainCard(Sanguosha->getCard(id), false);
        return false;
    }
};

class Yirang : public PhaseChangeSkill
{
public:
    Yirang() : PhaseChangeSkill("yirang")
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
                if (p->getMaxHp() > player->getMaxHp())
                    players << p;
            }
            if (!players.isEmpty()) {
                ServerPlayer *target = room->askForPlayerChosen(player, players, objectName(), "@yirang-invoke", true, true);
                if (target) {
                    room->broadcastSkillInvoke(objectName());
                    CardMoveReason reason(CardMoveReason::S_REASON_GIVE, player->objectName(), target->objectName(), "yirang", QString());
                    room->obtainCard(target, dummy, reason, false);
                    if (target->getMaxHp() > player->getMaxHp())
                        room->gainMaxHp(player, target->getMaxHp() - player->getMaxHp(), objectName());
                    else if (target->getMaxHp() < player->getMaxHp())
                        room->loseMaxHp(player, player->getMaxHp() - target->getMaxHp(), objectName());
                    QList<int> types;
                    foreach (int id, dummy->getSubcards()) {
                        if (!types.contains(Sanguosha->getCard(id)->getTypeId()))
                            types << Sanguosha->getCard(id)->getTypeId();
                    }
                    if (types.length() > 0) {
                        int n = qMin(types.length(), player->getMaxHp() - player->getHp());
                        if (n > 0)
                            room->recover(player, RecoverStruct(player, NULL, n, "yirang"));
                    }
                }
            }
        }
        delete dummy;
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

class Xuewei : public TriggerSkill
{
public:
    Xuewei() : TriggerSkill("xuewei")
    {
        events << EventPhaseStart << EventPhaseChanging << DamageInflicted << Death << EventLoseSkill;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->isDead() || player->getPhase() != Player::Start || !player->hasSkill(this)) return false;
            ServerPlayer *target = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@xuewei-invoke", true);
            if (!target) return false;
            room->broadcastSkillInvoke(objectName());
            room->notifySkillInvoked(player, objectName());

            LogMessage log;
            log.type = "#ChoosePlayerWithSkill";
            log.from = player;
            log.to << target;
            log.arg = objectName();
            room->sendLog(log, player);

            log.type = "#InvokeSkill";
            room->sendLog(log, room->getOtherPlayers(player, true));

            room->doAnimate(1, player->objectName(), target->objectName(), QList<ServerPlayer *>() << player);

            QStringList names = player->property("Xuewei_targets").toStringList();
            if (!names.contains(target->objectName()))
                names << target->objectName();
            room->setPlayerProperty(player, "Xuewei_targets", names);

            QList<ServerPlayer *> viewers;
            viewers << player;
            room->addPlayerMark(target, "&xuewei", 1, viewers);
        } else if (event == DamageInflicted) {
            if (player->isDead()) return false;
            DamageStruct damage = data.value<DamageStruct>();
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (p->isDead() || !p->hasSkill(this)) continue;
                QStringList names = p->property("Xuewei_targets").toStringList();
                if (!names.contains(player->objectName())) continue;
                names.removeOne(player->objectName());
                room->setPlayerProperty(p, "Xuewei_targets", names);
                room->setPlayerMark(player, "&xuewei", 0);

                LogMessage log;
                log.type = "#XueweiPrevent";
                log.from = p;
                log.to << player;
                log.arg = objectName();
                log.arg2 = QString::number(damage.damage);
                room->sendLog(log);
                room->broadcastSkillInvoke(objectName());
                room->notifySkillInvoked(p, objectName());

                room->damage(DamageStruct(objectName(), NULL, p, damage.damage));
                if (p->isAlive() && damage.from && damage.from->isAlive()) {
                    room->doAnimate(1, p->objectName(), damage.from->objectName());
                    room->damage(DamageStruct(objectName(), p, damage.from, damage.damage, damage.nature));
                }
                return true;
            }
        } else {
            if (event == EventPhaseChanging) {
                if (player->isDead()) return false;
                PhaseChangeStruct change = data.value<PhaseChangeStruct>();
                if (change.to != Player::RoundStart) return false;
            } else if (event == EventLoseSkill) {
                if (player->isDead()) return false;
                if (data.toString() != objectName()) return false;
            } else if (event == Death)
                if (data.value<DeathStruct>().who != player) return false;

            QStringList names = player->property("Xuewei_targets").toStringList();
            foreach (QString name, names) {
                ServerPlayer *p = room->findPlayerByObjectName(name);
                if (p)
                    room->setPlayerMark(p, "&xuewei", 0);
            }
            room->setPlayerProperty(player, "Xuewei_targets", QStringList());
        }
        return false;
    }
};

class Liechi : public TriggerSkill
{
public:
    Liechi() : TriggerSkill("liechi")
    {
        events << EnterDying;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DyingStruct dying = data.value<DyingStruct>();
        if (!dying.damage) return false;
        ServerPlayer *from = dying.damage->from;
        if (from && from->isAlive() && from->canDiscard(from, "he")) {
            room->sendCompulsoryTriggerLog(player, objectName(), true, true);
            room->askForDiscard(from, objectName(), 1, 1, false, true);
        }
        return false;
    }
};

class ZhiyiVS : public ZeroCardViewAsSkill
{
public:
    ZhiyiVS() : ZeroCardViewAsSkill("zhiyi")
    {
        response_pattern = "@@zhiyi!";
    }

    bool isEnabledAtPlay(const Player *) const
    {
        return false;
    }

    const Card *viewAs() const
    {
		QString name = Self->property("zhiyi_card_name").toString();
		Card *c = Sanguosha->cloneCard(name);
		c->setSkillName("_zhiyi");
        return c;
    }
};

class Zhiyi : public TriggerSkill
{
public:
    Zhiyi() : TriggerSkill("zhiyi")
    {
        events << CardUsed << CardResponded << CardFinished;
        frequency = Compulsory;
        view_as_skill = new ZhiyiVS;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!room->hasCurrent()) return false;
        if (event == CardFinished) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card->hasFlag("zhiyi_card")) return false;
            Card *c = Sanguosha->cloneCard(use.card->objectName());
            c->setSkillName("_" + objectName());
            c->deleteLater();
            if (player->isLocked(c)) return false;
            room->setPlayerProperty(player, "zhiyi_card_name", c->objectName());

			if (room->askForUseCard(player, "@@zhiyi!", "@zhiyi:" + c->objectName())) return false;
	
			QList<ServerPlayer *> targets = room->getCardTargets(player,c);
			if (targets.isEmpty()) return false;
			room->useCard(CardUseStruct(c, player, targets.at(qrand() % targets.length())), false);
        } else if (event == CardUsed) {
            if (player->getMark("zhiyi-Clear") > 0) return false;
            const Card *card = data.value<CardUseStruct>().card;
            if (!card || !card->isKindOf("BasicCard")) return false;

            room->sendCompulsoryTriggerLog(player, objectName(), true, true);
            room->addPlayerMark(player, "zhiyi-Clear");

            QStringList choices;
            Card *c = Sanguosha->cloneCard(card);
            c->setSkillName("_" + objectName());
			int n = player->usedTimes(c->getClassName());
			player->clearHistory(c->getClassName());
            if (c->isAvailable(player))
                choices << "use";
            choices << "draw";
			player->addHistory(c->getClassName(),n);

            QString choice = room->askForChoice(player, objectName(), choices.join("+"), QVariant::fromValue(card));
            if (choice == "use")
                room->setCardFlag(card, "zhiyi_card");
            else
                player->drawCards(1, objectName());
            delete c;
        } else {
            if (player->getMark("zhiyi-Clear") > 0) return false;
            const Card *card = data.value<CardResponseStruct>().m_card;
            if (!card || !card->isKindOf("BasicCard")) return false;

            room->sendCompulsoryTriggerLog(player, objectName(), true, true);
            room->addPlayerMark(player, "zhiyi-Clear");

            QStringList choices;
            Card *c = Sanguosha->cloneCard(card->objectName());
            c->setSkillName("_" + objectName());
            if (c->isAvailable(player))
                choices << "use";
            choices << "draw";

            QString choice = room->askForChoice(player, objectName(), choices.join("+"), QVariant::fromValue(card));
            if (choice == "use") {
                room->setPlayerProperty(player, "zhiyi_card_name", c->objectName());

				if (room->askForUseCard(player, "@@zhiyi!", "@zhiyi:" + c->objectName())) return false;

				QList<ServerPlayer *> targets = room->getCardTargets(player,c);
				if(!targets.isEmpty())
					room->useCard(CardUseStruct(c, player, targets.at(qrand() % targets.length())), false);
            }else
                player->drawCards(1, objectName());
            delete c;
        }
        return false;
    }
};

class SecondZhiyiVS : public ZeroCardViewAsSkill
{
public:
    SecondZhiyiVS() : ZeroCardViewAsSkill("secondzhiyi")
    {
        response_pattern = "@@secondzhiyi!";
    }

    bool isEnabledAtPlay(const Player *) const
    {
        return false;
    }

    const Card *viewAs() const
    {
		QString name = Self->property("secondzhiyi_card_name").toString();

		Card *c = Sanguosha->cloneCard(name);
		c->setSkillName("_secondzhiyi");
        return c;
    }
};

class SecondZhiyi : public PhaseChangeSkill
{
public:
    SecondZhiyi() : PhaseChangeSkill("secondzhiyi")
    {
        frequency = Compulsory;
        view_as_skill = new SecondZhiyiVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->getPhase() == Player::Finish;
    }

    bool onPhaseChange(ServerPlayer *, Room *room) const
    {
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->isDead() || !p->hasSkill(this)) continue;
            QStringList used_cards = p->tag["SecondZhiyiUsedCard"].toStringList();
            if (used_cards.isEmpty()) continue;

            room->sendCompulsoryTriggerLog(p, objectName(), true, true);
            QStringList choices;

            foreach (QString card_name, used_cards) {
                Card *c = Sanguosha->cloneCard(card_name);
                if (!c) continue;
                c->setSkillName("_secondzhiyi");
                if (p->canUse(c))
                    choices << card_name;
                delete c;
            }
            choices << "draw";
            QString choice = room->askForChoice(p, objectName(), choices.join("+"));
            if (choice == "draw")
                p->drawCards(1, objectName());
            else {
                Card *c = Sanguosha->cloneCard(choice);
                c->setSkillName("_secondzhiyi");
                c->deleteLater();
                if (c->targetFixed())
                    room->useCard(CardUseStruct(c, p, p), false);
                else {
                    room->setPlayerProperty(p, "secondzhiyi_card_name", choice);
                    if (!room->askForUseCard(p, "@@secondzhiyi!", "@secondzhiyi:" + choice)) {
                        QList<ServerPlayer *> targets;
                        foreach (ServerPlayer *target, room->getAlivePlayers()) {
                            if (c->targetFilter(QList<const Player *>(), target, p))
                                targets << target;
                        }
                        if (!targets.isEmpty()){
                            ServerPlayer *to = targets.at(qrand() % targets.length());
                            room->useCard(CardUseStruct(c, p, to), false);
                        }
                    }
                }
            }
        }
        return false;
    }
};

class SecondZhiyiRecord : public TriggerSkill
{
public:
    SecondZhiyiRecord() : TriggerSkill("#secondzhiyi-record")
    {
        events << CardUsed << CardResponded << EventPhaseChanging;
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
            foreach (ServerPlayer *p, room->getAllPlayers(true))
                p->tag.remove("SecondZhiyiUsedCard");
        } else {
            if (player->isDead()) return false;
            const Card *c = NULL;
            if (event == CardResponded)
                c = data.value<CardResponseStruct>().m_card;
            else
                c = data.value<CardUseStruct>().card;
            if (c == NULL || !c->isKindOf("BasicCard")) return false;
            QStringList used_cards = player->tag["SecondZhiyiUsedCard"].toStringList();
            if (used_cards.contains(c->objectName())) return false;
            used_cards << c->objectName();
            player->tag["SecondZhiyiUsedCard"] = used_cards;
        }
        return false;
    }
};

class Jimeng : public PhaseChangeSkill
{
public:
    Jimeng() : PhaseChangeSkill("jimeng")
    {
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
        ServerPlayer *target = room->askForPlayerChosen(player, targets, objectName(), "@jimeng-invoke", true, true);
        if (!target) return false;
        room->broadcastSkillInvoke(objectName());
        if (target->isNude()) return false;
        int id = room->askForCardChosen(player, target, "he", objectName());
        room->obtainCard(player, id, false);
        if (player->isNude() || player->getHp() <= 0) return false;

        int n = qMin(player->getCardCount(), player->getHp());
        QString prompt = QString("@jimeng-give:%1::%2").arg(target->objectName()).arg(QString::number(n));
        const Card *c = room->askForExchange(player, objectName(), n, n, true, prompt);
        CardMoveReason reason(CardMoveReason::S_REASON_GIVE, player->objectName(), target->objectName(), "jimeng", QString());
        room->obtainCard(target, c, reason, false);
        return false;
    }
};

class Shuaiyan : public PhaseChangeSkill
{
public:
    Shuaiyan() : PhaseChangeSkill("shuaiyan")
    {
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Discard) return false;
        if (player->getHandcardNum() <= 1) return false;
        QList<ServerPlayer *> targets;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (!p->isNude())
                targets << p;
        }

        if (targets.isEmpty()) {
            if (!player->askForSkillInvoke(this)) return false;
            room->broadcastSkillInvoke(objectName());
            room->showAllCards(player);
            return false;
        }

        ServerPlayer *target = room->askForPlayerChosen(player, targets, objectName(), "@shuaiyan-invoke", true, true);
        if (!target) return false;
        room->broadcastSkillInvoke(objectName());
        room->showAllCards(player);
        if (target->isNude()) return false;
        const Card *c = room->askForExchange(target, objectName(), 1, 1, true, "@shuaiyan-give:" + player->objectName());
        CardMoveReason reason(CardMoveReason::S_REASON_GIVE, target->objectName(), player->objectName(), "shuaiyan", QString());
        room->obtainCard(player, c, reason, false);
        return false;
    }
};


class Zhengjian : public TriggerSkill
{
public:
    Zhengjian() : TriggerSkill("zhengjian")
    {
        events << EventPhaseStart << EventLoseSkill << PreCardUsed << PreCardResponded << Death;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->isDead() || !player->hasSkill(this)) return false;
            if (player->getPhase() == Player::Finish) {
                ServerPlayer *target = room->askForPlayerChosen(player, room->getAlivePlayers(), objectName(), "@zhengjian-invoke", false, true);
                room->broadcastSkillInvoke(objectName());
                QStringList names = player->property("ZhengjianTargets").toStringList();
                if (names.contains(target->objectName())) return false;
                names << target->objectName();
                room->setPlayerProperty(player, "ZhengjianTargets", names);
                target->gainMark("&zhengjian");
            } else if (player->getPhase() == Player::RoundStart) {
                QStringList names = player->property("ZhengjianTargets").toStringList();
                if (names.isEmpty()) return false;
                room->setPlayerProperty(player, "ZhengjianTargets", QStringList());

                QList<ServerPlayer *> sp;
                foreach (QString name, names) {
                    ServerPlayer *target = room->findPlayerByObjectName(name);
                    if (target && target->isAlive() && !sp.contains(target))
                        sp << target;
                }
                if (sp.isEmpty()) return false;

                bool peiyin = false;
                room->sortByActionOrder(sp);
                foreach (ServerPlayer *p, sp) {
                    int mark = p->getMark("&zhengjiandraw");
                    room->setPlayerMark(p, "&zhengjiandraw", 0);
                    mark = qMin(5, mark);
                    mark = qMin(mark, p->getMaxHp());
                    if (mark > 0) {
                        if (!peiyin) {
                            peiyin = true;
                            room->sendCompulsoryTriggerLog(player, objectName(), true, true);
                        }
                        p->drawCards(mark, objectName());
                    }
                    if (p->getMark("&zhengjian") > 0) {
                        if (!peiyin) {
                            peiyin = true;
                            room->sendCompulsoryTriggerLog(player, objectName(), true, true);
                        }
                        p->loseAllMarks("&zhengjian");
                    }
                }
            }
        } else if (event == PreCardUsed) {
            if (player->getMark("&zhengjian") <= 0) return false;
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->isKindOf("SkillCard")) return false;
            room->addPlayerMark(player, "&zhengjiandraw");
        } else if (event == PreCardResponded) {
            if (player->getMark("&zhengjian") <= 0) return false;
            CardResponseStruct res = data.value<CardResponseStruct>();
            if (res.m_card->isKindOf("SkillCard")) return false;
            room->addPlayerMark(player, "&zhengjiandraw");
        } else {
            if (event == EventLoseSkill) {
                if (player->isDead() || data.toString() != objectName()) return false;
            } else if (event == Death) {
                if (data.value<DeathStruct>().who != player) return false;
            }

            QStringList names = player->property("ZhengjianTargets").toStringList();
            if (names.isEmpty()) return false;
            room->setPlayerProperty(player, "ZhengjianTargets", QStringList());

            QList<ServerPlayer *> sp;
            foreach (QString name, names) {
                ServerPlayer *target = room->findPlayerByObjectName(name);
                if (target && target->isAlive() && !sp.contains(target))
                    sp << target;
            }
            if (sp.isEmpty()) return false;

            room->sortByActionOrder(sp);
            foreach (ServerPlayer *p, sp) {
                room->setPlayerMark(p, "&zhengjian", 0);
                room->setPlayerMark(p, "&zhengjiandraw", 0);
            }
        }
        return false;
    }
};

GaoyuanCard::GaoyuanCard()
{
}

bool GaoyuanCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    if (!targets.isEmpty())
        return false;

    if (to_select->hasFlag("GaoyuanSlashSource") || to_select == Self)
        return false;

    const Player *from = NULL;
    foreach (const Player *p, Self->getAliveSiblings()) {
        if (p->hasFlag("GaoyuanSlashSource")) {
            from = p;
            break;
        }
    }

    const Card *slash = Card::Parse(Self->property("gaoyuan").toString());
    if (from && !from->canSlash(to_select, slash, false))
        return false;
    return to_select->getMark("&zhengjian") > 0;
}

void GaoyuanCard::onEffect(CardEffectStruct &effect) const
{
    effect.to->setFlags("GaoyuanTarget");
}

class GaoyuanVS : public OneCardViewAsSkill
{
public:
    GaoyuanVS() : OneCardViewAsSkill("gaoyuan")
    {
        filter_pattern = ".";
        response_pattern = "@@gaoyuan";
    }

    const Card *viewAs(const Card *originalCard) const
    {
        GaoyuanCard *c = new GaoyuanCard;
        c->addSubcard(originalCard);
        return c;
    }
};

class Gaoyuan : public TriggerSkill
{
public:
    Gaoyuan() : TriggerSkill("gaoyuan")
    {
        events << TargetConfirming;
        view_as_skill = new GaoyuanVS;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();

        if (use.card->isKindOf("Slash") && use.to.contains(player) && player->canDiscard(player, "he")) {
            QList<ServerPlayer *> players = room->getOtherPlayers(player);
            players.removeOne(use.from);

            bool can_invoke = false;
            foreach (ServerPlayer *p, players) {
                if (use.from->canSlash(p, use.card, false) && p->getMark("&zhengjian") > 0) {
                    can_invoke = true;
                    break;
                }
            }

            if (can_invoke) {
                QString prompt = "@gaoyuan:" + use.from->objectName();
                room->setPlayerFlag(use.from, "GaoyuanSlashSource");
                // a temp nasty trick
                player->tag["gaoyuan-card"] = QVariant::fromValue(use.card); // for the server (AI)
                room->setPlayerProperty(player, "gaoyuan", use.card->toString()); // for the client (UI)
                if (room->askForUseCard(player, "@@gaoyuan", prompt, -1, Card::MethodDiscard)) {
                    player->tag.remove("gaoyuan-card");
                    room->setPlayerProperty(player, "gaoyuan", QString());
                    room->setPlayerFlag(use.from, "-GaoyuanSlashSource");
                    foreach (ServerPlayer *p, players) {
                        if (p->hasFlag("GaoyuanTarget")) {
                            p->setFlags("-GaoyuanTarget");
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
                    player->tag.remove("gaoyuan-card");
                    room->setPlayerProperty(player, "gaoyuan", QString());
                    room->setPlayerFlag(use.from, "-GaoyuanSlashSource");
                }
            }
        }
        return false;
    }
};

class Zhaohan : public PhaseChangeSkill
{
public:
    Zhaohan() : PhaseChangeSkill("zhaohan")
    {
        frequency = Compulsory;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Start) return false;
        int n = room->getTag("Player_Start_Phase_Num_" + player->objectName()).toInt();
        if (n <= 4) {
            room->sendCompulsoryTriggerLog(player, this, 1);
            room->gainMaxHp(player, 1, objectName());
            room->recover(player, RecoverStruct("zhaohan", player));
        } else if (n > 4 && n <= 7) {
            room->sendCompulsoryTriggerLog(player, this, 2);
            room->loseMaxHp(player, 1, objectName());
        }
        return false;
    }
};

class ZhaohanNum : public PhaseChangeSkill
{
public:
    ZhaohanNum() : PhaseChangeSkill("#zhaohan-num")
    {
        frequency = Compulsory;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    int getPriority(TriggerEvent) const
    {
        return 6;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Start) return false;
        int num = room->getTag("Player_Start_Phase_Num_" + player->objectName()).toInt();
        num++;
        room->setTag("Player_Start_Phase_Num_" + player->objectName(), num);
        return false;
    }
};

class Rangjie : public MasochismSkill
{
public:
    Rangjie() : MasochismSkill("rangjie")
    {
        frequency = Frequent;
    }

    void onDamaged(ServerPlayer *player, const DamageStruct &damage) const
    {
        Room *room = player->getRoom();
        for (int i = 0; i < damage.damage; i++) {
            if (player->isDead() || !player->askForSkillInvoke(this)) return;
            room->broadcastSkillInvoke(objectName());

            QStringList choices;
            if (room->canMoveField("ej"))
                choices << "move";
            choices << "BasicCard" << "TrickCard" << "EquipCard";

            QString choice = room->askForChoice(player, objectName(), choices.join("+"));
            if (choice == "move")
                room->moveField(player, objectName(), false, "ej");
            else {
                const char *ch = choice.toStdString().c_str();
                QList<int> ids;
                foreach (int id, room->getDrawPile()) {
                    if (Sanguosha->getCard(id)->isKindOf(ch))
                        ids << id;
                }
                if (ids.isEmpty()) continue;
                int id = ids.at(qrand() % ids.length());
                room->obtainCard(player, id, true);
            }
            if (player->isDead()) return;
            player->drawCards(1, objectName());
        }
    }
};

YizhengCard::YizhengCard()
{
}


bool YizhengCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && Self->canPindian(to_select) && to_select->getHp() <= Self->getHp();
}

void YizhengCard::onEffect(CardEffectStruct &effect) const
{
    if (!effect.from->canPindian(effect.to, false)) return;
    Room *room = effect.from->getRoom();
    if (effect.from->pindian(effect.to, "yizheng"))
        room->addPlayerMark(effect.to, "&yizheng");
    else
        room->loseMaxHp(effect.from, 1, "yizheng");
}

class YizhengVS : public ZeroCardViewAsSkill
{
public:
    YizhengVS() : ZeroCardViewAsSkill("yizheng")
    {
    }

    const Card *viewAs() const
    {
        return new YizhengCard;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("YizhengCard") && player->canPindian();
    }
};

class Yizheng : public TriggerSkill
{
public:
    Yizheng() : TriggerSkill("yizheng")
    {
        events << EventPhaseChanging;
        view_as_skill = new YizhengVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        PhaseChangeStruct change = data.value<PhaseChangeStruct>();
        if (change.to != Player::Draw || player->isSkipped(Player::Draw) || player->getMark("&yizheng") <= 0) return false;
        LogMessage log;
        log.type = "#YizhengEffect";
        log.from = player;
        log.arg = objectName();
        room->sendLog(log);
        room->broadcastSkillInvoke(objectName());
        room->setPlayerMark(player, "&yizheng", 0);
        player->skip(Player::Draw);
        return false;
    }
};





class Tushe : public TriggerSkill
{
public:
    Tushe() : TriggerSkill("tushe")
    {
        events << TargetSpecified;
        frequency = Frequent;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.card->isKindOf("SkillCard") || use.card->isKindOf("EquipCard") || use.to.isEmpty()) return false;
        foreach (const Card *c, player->getCards("he"))
            if (c->isKindOf("BasicCard")) return false;
        if (!player->askForSkillInvoke(this)) return false;
        room->broadcastSkillInvoke(objectName());
        player->drawCards(use.to.length(), objectName());
        return false;
    }
};

LimuCard::LimuCard()
{
    mute = true;
    will_throw = false;
    target_fixed = true;
    handling_method = Card::MethodUse;
}

void LimuCard::onUse(Room *room, CardUseStruct &card_use) const
{
    const Card *c = Sanguosha->getCard(getSubcards().first());
    Indulgence *indulgence = new Indulgence(c->getSuit(), c->getNumber());
    indulgence->addSubcard(c);
    indulgence->setSkillName("limu");
    indulgence->deleteLater();
    if (card_use.from->isProhibited(card_use.from, indulgence)) return;
    room->useCard(CardUseStruct(indulgence, card_use.from, card_use.from), true);
    room->recover(card_use.from, RecoverStruct("limu", card_use.from));
}

class Limu : public OneCardViewAsSkill
{
public:
    Limu() : OneCardViewAsSkill("limu")
    {
        response_or_use = true;
    }

    bool viewFilter(const Card *to_select) const
    {
        if (to_select->getSuit() != Card::Diamond) return false;
        Indulgence *indulgence = new Indulgence(to_select->getSuit(), to_select->getNumber());
        indulgence->addSubcard(to_select);
        indulgence->setSkillName("limu");
        indulgence->deleteLater();
        return !Self->isLocked(indulgence) && !Self->isProhibited(Self, indulgence);
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        Indulgence *indulgence = new Indulgence(Card::NoSuit, 0);
        indulgence->setSkillName("limu");
        indulgence->deleteLater();
        return player->hasJudgeArea() && !player->containsTrick("indulgence") && !player->isProhibited(player, indulgence);
    }

    const Card *viewAs(const Card *originalcard) const
    {
        LimuCard *c = new LimuCard;
        c->addSubcard(originalcard);
        return c;
    }
};

class LimuTargetMod : public TargetModSkill
{
public:
    LimuTargetMod() : TargetModSkill("#limu-target")
    {
        frequency = NotFrequent;
        pattern = "^SkillCard";
    }

    int getResidueNum(const Player *from, const Card *, const Player *to) const
    {
        if (from->hasSkill("limu") && !from->getJudgingArea().isEmpty() && to && from->inMyAttackRange(to))
            return 1000;
        return 0;
    }

    int getDistanceLimit(const Player *from, const Card *, const Player *to) const
    {
        if (from->hasSkill("limu") && !from->getJudgingArea().isEmpty() && to && from->inMyAttackRange(to))
            return 1000;
        return 0;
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
            if (!room->askForUseCard(player, "@@tenyearnewshichou", "@tenyearnewshichou:" + use.card->objectName())) {
                player->tag.remove("tenyearnewshichou_data");
                foreach (ServerPlayer *p, room->getAlivePlayers()) {
                    if (!p->hasFlag("tenyearnewshichou_canchoose")) continue;
                    room->setPlayerFlag(p, "-tenyearnewshichou_canchoose");
                }
                return false;
            }
            player->tag.remove("tenyearnewshichou_data");
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (p->hasFlag("tenyearnewshichou_canchoose"))
                    room->setPlayerFlag(p, "-tenyearnewshichou_canchoose");
                if (p->hasFlag("tenyearnewshichou_extra_target")) {
                    room->setPlayerFlag(p, "-tenyearnewshichou_extra_target");
                    use.to.append(p);
                }
            }
            room->setCardFlag(use.card, "tenyearnewshichou_effect");
            room->sortByActionOrder(use.to);
            data = QVariant::fromValue(use);
        } else {
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card->isKindOf("Slash") || !use.card->hasFlag("tenyearnewshichou_effect") ||
                    use.card->hasFlag("tenyearnewshichou_damage")) return false;
            if (!room->CardInPlace(use.card, Player::DiscardPile)) return false;
            room->obtainCard(player, use.card);
        }
        return false;
    }
};

class TenyearNewShichouDamage : public TriggerSkill
{
public:
    TenyearNewShichouDamage() : TriggerSkill("#tenyearnewshichou")
    {
        events << DamageDone;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (!damage.card || !damage.card->isKindOf("Slash") || !damage.card->hasFlag("tenyearnewshichou_effect")) return false;
        room->setCardFlag(damage.card, "tenyearnewshichou_damage");
        return false;
    }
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
            log.card_str = IntList2StringList(dummy->getSubcards()).join("+");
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
    CardMoveReason reason(CardMoveReason::S_REASON_GIVE, p->objectName(), source->objectName(), "spmouzhu", QString());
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

BeizhuCard::BeizhuCard()
{
}

bool BeizhuCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && to_select != Self && !to_select->isKongcheng();
}

void BeizhuCard::onEffect(CardEffectStruct &effect) const
{
    if (effect.from->isDead() || effect.to->isDead() || effect.to->isKongcheng()) return;

    Room *room = effect.from->getRoom();
    room->doGongxin(effect.from, effect.to, QList<int>(), "beizhu");

    QList<int> slashs;
    foreach (const Card *c, effect.to->getCards("h")) {
        if (c->isKindOf("Slash")) {
            slashs << c->getEffectiveId();
        }
    }
    if (slashs.isEmpty()) {
        if (!effect.from->canDiscard(effect.to, "he")) return;
        int card_id = room->askForCardChosen(effect.from, effect.to, "he", "beizhu", true, Card::MethodDiscard);
        room->throwCard(card_id, effect.to, effect.from);
        if (effect.from->isDead() || effect.to->isDead()) return;
        QList<int> slash_ids;
        foreach (int id, room->getDrawPile()) {
            if (Sanguosha->getCard(id)->isKindOf("Slash"))
                slash_ids << id;
        }
        if (slash_ids.isEmpty()) return;
        if (!effect.from->askForSkillInvoke("beizhu", QString("beizhu:" + effect.to->objectName()), false)) return;
        room->obtainCard(effect.to, slash_ids.at(qrand() % slash_ids.length()), true);
    } else {
        try {
            QVariantList list = effect.from->tag["beizhu_slash"].toList();
            foreach (int id, slashs) {
                //if (list.contains(QVariant(id))) continue;
                list << id;
            }
            effect.from->tag["beizhu_slash"] = list;
            foreach (int id, slashs) {
                const Card *slash = Sanguosha->getCard(id);
                if (!effect.to->canSlash(effect.from, slash, false)) continue;
                room->useCard(CardUseStruct(slash, effect.to, effect.from));
            }
            effect.from->tag.remove("beizhu_slash");
        }
        catch (TriggerEvent triggerEvent) {
            if (triggerEvent == TurnBroken || triggerEvent == StageChange)
                effect.from->tag.remove("beizhu_slash");
            throw triggerEvent;
        }
    }
}

class BeizhuVS : public ZeroCardViewAsSkill
{
public:
    BeizhuVS() : ZeroCardViewAsSkill("beizhu")
    {
    }

    const Card *viewAs() const
    {
        return new BeizhuCard;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("BeizhuCard");
    }
};

class Beizhu : public MasochismSkill
{
public:
    Beizhu() : MasochismSkill("beizhu")
    {
        view_as_skill = new BeizhuVS;
    }

    void onDamaged(ServerPlayer *player, const DamageStruct &damage) const
    {
        if (!damage.card || !damage.card->isKindOf("Slash")) return;
        QVariantList list = player->tag["beizhu_slash"].toList();
        if (!list.contains(damage.card->getEffectiveId())) return;
        list.removeOne(damage.card->getEffectiveId());
        player->tag["beizhu_slash"] = list;
        player->getRoom()->sendCompulsoryTriggerLog(player, objectName(), true, true);
        player->drawCards(damage.damage, objectName());
    }
};

class Chengzhao : public PhaseChangeSkill
{
public:
    Chengzhao() : PhaseChangeSkill("chengzhao")
    {
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive() && target->getPhase() == Player::Finish;
    }

    bool onPhaseChange(ServerPlayer *, Room *room) const
    {
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->isDead() || !p->hasSkill(this)) continue;
            if (p->getMark("chengzhao-Clear") < 2) continue;
            QList<ServerPlayer *> targets;
            foreach (ServerPlayer *t, room->getOtherPlayers(p)) {
                if (p->canPindian(t))
                    targets << t;
            }
            if (targets.isEmpty()) continue;
            ServerPlayer *target = room->askForPlayerChosen(p, targets, objectName(), "@chengzhao-invoke", true, true);
            if (!target || !p->canPindian(target, false)) continue;
            room->broadcastSkillInvoke(objectName());
            if (!p->pindian(target, objectName())) continue;
            Slash *slash = new Slash(Card::NoSuit, 0);
            slash->setSkillName("_chengzhao");
            slash->deleteLater();
            if (!p->canSlash(target, slash, false)) continue;
            target->addQinggangTag(slash);
            room->useCard(CardUseStruct(slash, p, target));
        }
        return false;
    }
};

class ChengzhaoRecord : public TriggerSkill
{
public:
    ChengzhaoRecord() : TriggerSkill("#chengzhao-record")
    {
        events << CardsMoveOneTime;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (room->getTag("FirstRound").toBool() || !room->hasCurrent()) return false;
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (move.to && move.to == player && move.to_place == Player::PlaceHand)
            room->addPlayerMark(player, "chengzhao-Clear", move.card_ids.length());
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
    log.card_str = IntList2StringList(subcards).join("+");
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


HongyiCard::HongyiCard()
{
    handling_method = Card::MethodDiscard;
}

void HongyiCard::onEffect(CardEffectStruct &effect) const
{
    Room *room = effect.to->getRoom();
    QStringList names = effect.from->property("hongyi_targets").toStringList();
    if (!names.contains(effect.to->objectName())) {
        names << effect.to->objectName();
        room->setPlayerProperty(effect.from, "hongyi_targets", names);
    }
    room->addPlayerMark(effect.to, "&hongyi");
}

class HongyiVS : public ViewAsSkill
{
public:
    HongyiVS() : ViewAsSkill("hongyi")
    {
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        int n = 0;
        foreach (const Player *p, Self->getSiblings()) {
            if (p->isDead()) {
                n++;
                if (n >= 2)
                    break;
            }
        }
        if (n == 0) return false;
        return !Self->isJilei(to_select) && selected.length() < n;
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        int n = 0;
        foreach (const Player *p, Self->getSiblings()) {
            if (p->isDead()) {
                n++;
                if (n >= 2)
                    break;
            }
        }
        if (cards.length() != n) return NULL;

        HongyiCard *c = new HongyiCard;
        if (!cards.isEmpty())
            c->addSubcards(cards);
        return c;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("HongyiCard");
    }
};

class Hongyi : public TriggerSkill
{
public:
    Hongyi() : TriggerSkill("hongyi")
    {
        events << DamageCaused << EventPhaseStart << Death << FinishJudge;
        view_as_skill = new HongyiVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    int getPriority(TriggerEvent event) const
    {
        if (event == EventPhaseStart)
            return 5;
        return TriggerSkill::getPriority(event);
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() != Player::RoundStart) return false;
            QStringList names = player->property("hongyi_targets").toStringList();
            if (names.isEmpty()) return false;
            room->setPlayerProperty(player, "hongyi_targets", QStringList());
            foreach (QString name, names) {
                ServerPlayer *p = room->findChild<ServerPlayer *>(name);
                if (!p) continue;
                room->setPlayerMark(p, "&hongyi", 0);
            }
        } else if (event == DamageCaused) {
            if (player->isDead() || player->getMark("&hongyi") <= 0) return false;
            DamageStruct damage = data.value<DamageStruct>();
            int mark = player->getMark("&hongyi");
            for (int i = 1; i <= mark; i++) {
                if (player->isDead()) break;
                LogMessage log;
                log.type = "#ZhenguEffect";
                log.from = player;
                log.arg = objectName();
                room->sendLog(log);

                JudgeStruct judge;
                judge.who = player;
                judge.reason = objectName();
                judge.pattern = ".";
                judge.play_animation = false;
                room->judge(judge);

                Card::Color color = (Card::Color)(judge.pattern.toInt());

                if (color == Card::Red)
                    room->drawCards(damage.to, 1, objectName());
                else if (color == Card::Black)
                    damage.damage -= 1;
            }
            if (damage.damage <= 0)
                return true;
            else
                data = QVariant::fromValue(damage);
        } else if (event == Death) {
            DeathStruct death = data.value<DeathStruct>();
            if (!death.who->hasSkill(this, true) || player != death.who) return false;
            QStringList names = player->property("hongyi_targets").toStringList();
            if (names.isEmpty()) return false;
            room->setPlayerProperty(player, "hongyi_targets", QStringList());
            foreach (QString name, names) {
                ServerPlayer *p = room->findChild<ServerPlayer *>(name);
                if (!p) continue;
                room->setPlayerMark(p, "&hongyi", 0);
            }
        } else if (event == FinishJudge) {
            JudgeStruct *judge = data.value<JudgeStruct *>();
            if (judge->reason != objectName()) return false;
            judge->pattern = QString::number(int(judge->card->getColor()));
        }
        return false;
    }
};

class Quanfeng : public TriggerSkill
{
public:
    Quanfeng() : TriggerSkill("quanfeng")
    {
        frequency = Compulsory;
        limited_skill = true;
        limit_mark = "@quanfengMark";
        events << Death;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->getMark(getLimitMark()) <= 0) return false;
        room->sendCompulsoryTriggerLog(player, objectName(), true, true);
        room->doSuperLightbox(player, objectName());
        room->removePlayerMark(player, getLimitMark());

        DeathStruct death = data.value<DeathStruct>();
        QList<const Skill*> skills = death.who->getSkillList();
        QStringList gets;
        foreach (const Skill *skill, skills) {
            if (skill->isLimitedSkill()) continue;
            if (skill->getFrequency() == Skill::Wake) continue;
            if (skill->isLordSkill() || skill->isAttachedLordSkill()) continue;
            if (gets.contains(skill->objectName())) continue;
            gets << skill->objectName();
        }
        if (!gets.isEmpty()) {
            QString skill = room->askForChoice(player, objectName(), gets.join("+"));
            room->acquireSkill(player, skill);
        }
        room->gainMaxHp(player, 1, objectName());
        room->recover(player, RecoverStruct("quanfeng", player));
        return false;
    }
};

SecondHongyiCard::SecondHongyiCard()
{
}

void SecondHongyiCard::onEffect(CardEffectStruct &effect) const
{
    Room *room = effect.to->getRoom();
    QStringList names = effect.from->property("secondhongyi_targets").toStringList();
    if (!names.contains(effect.to->objectName())) {
        names << effect.to->objectName();
        room->setPlayerProperty(effect.from, "secondhongyi_targets", names);
    }
    room->addPlayerMark(effect.to, "&secondhongyi");
}

class SecondHongyiVS : public ZeroCardViewAsSkill
{
public:
    SecondHongyiVS() : ZeroCardViewAsSkill("secondhongyi")
    {
    }

    const Card *viewAs() const
    {
        return new SecondHongyiCard;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("SecondHongyiCard");
    }
};

class SecondHongyi : public TriggerSkill
{
public:
    SecondHongyi() : TriggerSkill("secondhongyi")
    {
        events << DamageCaused << EventPhaseStart << Death << FinishJudge;
        view_as_skill = new SecondHongyiVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    int getPriority(TriggerEvent event) const
    {
        if (event == EventPhaseStart)
            return 5;
        return TriggerSkill::getPriority(event);
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() != Player::RoundStart) return false;
            QStringList names = player->property("secondhongyi_targets").toStringList();
            if (names.isEmpty()) return false;
            room->setPlayerProperty(player, "secondhongyi_targets", QStringList());
            foreach (QString name, names) {
                ServerPlayer *p = room->findChild<ServerPlayer *>(name);
                if (!p) continue;
                room->setPlayerMark(p, "&secondhongyi", 0);
            }
        } else if (event == DamageCaused) {
            if (player->isDead() || player->getMark("&secondhongyi") <= 0) return false;
            DamageStruct damage = data.value<DamageStruct>();
            int mark = player->getMark("&secondhongyi");
            for (int i = 1; i <= mark; i++) {
                if (player->isDead()) break;
                LogMessage log;
                log.type = "#ZhenguEffect";
                log.from = player;
                log.arg = objectName();
                room->sendLog(log);

                JudgeStruct judge;
                judge.who = player;
                judge.reason = objectName();
                judge.pattern = ".";
                judge.play_animation = false;
                room->judge(judge);

                Card::Color color = (Card::Color)(judge.pattern.toInt());

                if (color == Card::Red)
                    room->drawCards(damage.to, 1, objectName());
                else if (color == Card::Black)
                    damage.damage -= 1;
            }
            if (damage.damage <= 0)
                return true;
            else
                data = QVariant::fromValue(damage);
        } else if (event == Death) {
            DeathStruct death = data.value<DeathStruct>();
            if (!death.who->hasSkill(this, true) || player != death.who) return false;
            QStringList names = player->property("secondhongyi_targets").toStringList();
            if (names.isEmpty()) return false;
            room->setPlayerProperty(player, "secondhongyi_targets", QStringList());
            foreach (QString name, names) {
                ServerPlayer *p = room->findChild<ServerPlayer *>(name);
                if (!p) continue;
                room->setPlayerMark(p, "&secondhongyi", 0);
            }
        } else if (event == FinishJudge) {
            JudgeStruct *judge = data.value<JudgeStruct *>();
            if (judge->reason != objectName()) return false;
            judge->pattern = QString::number(int(judge->card->getColor()));
        }
        return false;
    }
};

class SecondQuanfeng : public TriggerSkill
{
public:
    SecondQuanfeng() : TriggerSkill("secondquanfeng")
    {
        events << Death << AskForPeaches;
        frequency = Limited;
        limit_mark = "@secondquanfengMark";
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->getMark("@secondquanfengMark") <= 0) return false;
        if (event == Death) {
            DeathStruct death = data.value<DeathStruct>();
            if (death.who == player) return false;
            if (!player->hasSkill("secondhongyi")) return false;
            if (!player->askForSkillInvoke(this, death.who)) return false;
            room->broadcastSkillInvoke(objectName());
            room->doSuperLightbox(player, "secondquanfeng");
            room->removePlayerMark(player, "@secondquanfengMark");
            room->handleAcquireDetachSkills(player, "-secondhongyi");

            QStringList skills;
            const General *general = Sanguosha->getGeneral(death.who->getGeneralName());
            foreach (const Skill *sk, general->getSkillList()) {
                if (!sk->isVisible() || sk->isLordSkill()) continue;
                if (skills.contains(sk->objectName())) continue;
                skills << sk->objectName();
            }
            if (death.who->getGeneral2()) {
                const General *general2 = Sanguosha->getGeneral(death.who->getGeneral2Name());
                foreach (const Skill *sk, general2->getSkillList()) {
                    if (!sk->isVisible() || sk->isLordSkill()) continue;
                    if (skills.contains(sk->objectName())) continue;
                    skills << sk->objectName();
                }
            }
            if (!skills.isEmpty())
                room->handleAcquireDetachSkills(player, skills);
            room->gainMaxHp(player, 1, objectName());
            room->recover(player, RecoverStruct("secondquanfeng", player));
        } else {
            DyingStruct dying = data.value<DyingStruct>();
            if (dying.who != player) return false;
            if (!player->hasSkill(this) || !player->askForSkillInvoke(this)) return false;
            room->broadcastSkillInvoke(objectName());
            room->doSuperLightbox(player, "secondquanfeng");
            room->removePlayerMark(player, "@secondquanfengMark");
            room->gainMaxHp(player, 2, objectName());
            int num = qMin(4, player->getMaxHp() - player->getHp());
            room->recover(player, RecoverStruct(player, NULL, num, "secondquanfeng"));
        }
        return false;
    }
};

SP2Package::SP2Package()
    : Package("sp2")
{



    General *mobile_shenpei = new General(this, "mobile_shenpei", "qun", 3, true, false, false, 2);
    mobile_shenpei->addSkill(new MobileShouye);
    mobile_shenpei->addSkill(new MobileLiezhi);




    General *fanchou = new General(this, "fanchou", "qun", 4);
    fanchou->addSkill(new Xingluan("xingluan"));

    General *tenyear_fanchou = new General(this, "tenyear_fanchou", "qun", 4);
    tenyear_fanchou->addSkill(new Xingluan("tenyearxingluan"));



    General *sp_lingju = new General(this, "sp_lingju", "qun", 3, false);
    sp_lingju->addSkill("jieyuan");
    sp_lingju->addSkill(new SpFenxin);



    General *tenyear_xunchen = new General(this, "tenyear_xunchen", "qun", 3);
    tenyear_xunchen->addSkill(new TenyearFenglve);
    tenyear_xunchen->addSkill(new Anyong);
    tenyear_xunchen->addSkill(new AnyongRecord);
    related_skills.insertMulti("anyong", "#anyong");

    General *sp_taishici = new General(this, "sp_taishici", "qun", 4);
    sp_taishici->addSkill(new Jixu);

    General *liuyao = new General(this, "liuyao", "qun", 4);
    liuyao->addSkill(new Kannan);

    General *zhangliang = new General(this, "zhangliang", "qun", 4);
    zhangliang->addSkill(new Jijun);
    zhangliang->addSkill(new Fangtong);


    General *mangyachang = new General(this, "mangyachang", "qun", 4);
    mangyachang->addSkill(new Jiedao);

    General *xingdaorong = new General(this, "xingdaorong", "qun", 6, true, false, false, 4);
    xingdaorong->addSkill(new Xuhe);

    General *lisu = new General(this, "lisu", "qun", 2);
    lisu->addSkill(new Lixun);
    lisu->addSkill(new LixunJudge);
    lisu->addSkill(new SpKuizhu);
    related_skills.insertMulti("lixun", "#lixun-judge");

    General *taoqian = new General(this, "taoqian", "qun", 3);
    taoqian->addSkill(new Zhaohuo);
    taoqian->addSkill(new Yixiang);
    taoqian->addSkill(new Yirang);


    General *nanshengmi = new General(this, "nanshengmi", "qun", 3);
    nanshengmi->addSkill(new Chijiec);
    nanshengmi->addSkill(new Waishi);
    nanshengmi->addSkill(new Renshe);
    nanshengmi->addSkill(new RensheMark);
    related_skills.insertMulti("renshe", "#renshe-mark");

    General *furong = new General(this, "furong", "shu", 4);
    furong->addSkill(new Xuewei);
    furong->addSkill(new Liechi);

    General *sp_zhangyi = new General(this, "sp_zhangyi", "shu", 4);
    sp_zhangyi->addSkill(new Zhiyi);

    General *second_sp_zhangyi = new General(this, "second_sp_zhangyi", "shu", 4);
    second_sp_zhangyi->addSkill(new SecondZhiyi);
    second_sp_zhangyi->addSkill(new SecondZhiyiRecord);
    related_skills.insertMulti("secondzhiyi", "#secondzhiyi-record");

    General *dengzhi = new General(this, "dengzhi", "shu", 3);
    dengzhi->addSkill(new Jimeng);
    dengzhi->addSkill(new Shuaiyan);



    General *mobile_sufei = new General(this, "mobile_sufei", "qun", 4);
    mobile_sufei->addSkill(new Zhengjian);
    mobile_sufei->addSkill(new Gaoyuan);

    General *yangbiao = new General(this, "yangbiao", "qun", 3);
    yangbiao->addSkill(new Zhaohan);
    yangbiao->addSkill(new ZhaohanNum);
    yangbiao->addSkill(new Rangjie);
    yangbiao->addSkill(new Yizheng);
    related_skills.insertMulti("zhaohan", "#zhaohan-num");





    General *liuyan = new General(this, "liuyan", "qun", 3);
    liuyan->addSkill(new Tushe);
    liuyan->addSkill(new Limu);
    liuyan->addSkill(new LimuTargetMod);
    related_skills.insertMulti("limu", "#limu-target");



    General *new_spmachao = new General(this, "new_spmachao", "qun", 4);
    new_spmachao->addSkill(new NewZhuiji);
    new_spmachao->addSkill(new NewShichou("newshichou"));

    General *tenyear_new_spmachao = new General(this, "tenyear_new_spmachao", "qun", 4);
    tenyear_new_spmachao->addSkill("newzhuiji");
    tenyear_new_spmachao->addSkill(new TenyearNewShichou);
    tenyear_new_spmachao->addSkill(new TenyearNewShichouDamage);
    related_skills.insertMulti("tenyearnewshichou", "#tenyearnewshichou");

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





    General *sp_hejin = new General(this, "sp_hejin", "qun", 4);
    sp_hejin->addSkill(new SpMouzhu);
    sp_hejin->addSkill(new SpYanhuo);

    General *dingyuan = new General(this, "dingyuan", "qun", 4);
    dingyuan->addSkill(new Beizhu);

    General *dongcheng = new General(this, "dongcheng", "qun", 4);
    dongcheng->addSkill(new Chengzhao);
    dongcheng->addSkill(new ChengzhaoRecord);
    related_skills.insertMulti("chengzhao", "#chengzhao-record");

    General *tenyear_dongcheng = new General(this, "tenyear_dongcheng", "qun", 4);
    tenyear_dongcheng->addSkill(new Xuezhao("xuezhao"));

    General *second_tenyear_dongcheng = new General(this, "second_tenyear_dongcheng", "qun", 4);
    second_tenyear_dongcheng->addSkill(new Xuezhao("secondxuezhao"));

    General *tenyear_zhangbao = new General(this, "tenyear_zhangbao", "qun", 3);
    tenyear_zhangbao->addSkill("tenyearzhoufu");
    tenyear_zhangbao->addSkill(new TenyearYingbing);


    General *mobile_yuanshu = new General(this, "mobile_yuanshu", "qun", 4);
    mobile_yuanshu->addSkill(new MobileWangzun);
    mobile_yuanshu->addSkill(new MobileTongji);


    General *yanghuiyu = new General(this, "yanghuiyu", "wei", 3, false);
    yanghuiyu->addSkill(new Hongyi);
    yanghuiyu->addSkill(new Quanfeng);

    General *second_yanghuiyu = new General(this, "second_yanghuiyu", "wei", 3, false);
    second_yanghuiyu->addSkill(new SecondHongyi);
    second_yanghuiyu->addSkill(new SecondQuanfeng);

    addMetaObject<MobileLiezhiCard>();
    addMetaObject<TenyearFenglveCard>();
    addMetaObject<TenyearFenglveGiveCard>();
    addMetaObject<JixuCard>();
    addMetaObject<KannanCard>();
    addMetaObject<FangtongCard>();
    addMetaObject<SpKuizhuCard>();
    addMetaObject<WaishiCard>();
    addMetaObject<GaoyuanCard>();
    addMetaObject<YizhengCard>();
    addMetaObject<LimuCard>();
    addMetaObject<TenyearNewShichouCard>();
    addMetaObject<NewxuehenCard>();
    addMetaObject<SpMouzhuCard>();
    addMetaObject<BeizhuCard>();
    addMetaObject<XuezhaoCard>();
    addMetaObject<SecondXuezhaoCard>();
    addMetaObject<MobileTongjiCard>();
    addMetaObject<HongyiCard>();
    addMetaObject<SecondHongyiCard>();

}

ADD_PACKAGE(SP2)
