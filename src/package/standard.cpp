#include "standard.h"
#include "serverplayer.h"
#include "room.h"
#include "skill.h"
#include "maneuvering.h"
#include "clientplayer.h"
#include "engine.h"
#include "client.h"
#include "exppattern.h"
#include "roomthread.h"
#include "wrapped-card.h"

QString BasicCard::getType() const
{
    return "basic";
}

Card::CardType BasicCard::getTypeId() const
{
    return TypeBasic;
}

TrickCard::TrickCard(Suit suit, int number)
    : Card(suit, number), cancelable(true)
{
    handling_method = Card::MethodUse;
}

void TrickCard::setCancelable(bool cancelable)
{
    this->cancelable = cancelable;
}

QString TrickCard::getType() const
{
    return "trick";
}

Card::CardType TrickCard::getTypeId() const
{
    return TypeTrick;
}

bool TrickCard::isCancelable(const CardEffectStruct &effect) const
{
    Q_UNUSED(effect);
    return cancelable;
}

QString EquipCard::getType() const
{
    return "equip";
}

Card::CardType EquipCard::getTypeId() const
{
    return TypeEquip;
}

bool EquipCard::isAvailable(const Player *player) const
{
    if (targetFixed()) {
        return !player->isProhibited(player, this) && Card::isAvailable(player) && player->hasEquipArea(location());
    }
    return Card::isAvailable(player);
}

void EquipCard::onUse(Room *room, const CardUseStruct &card_use) const
{
    CardUseStruct use = card_use;

    if (use.to.isEmpty())
        use.to << use.from;

    QVariant data = QVariant::fromValue(use);
    RoomThread *thread = room->getThread();
    thread->trigger(PreCardUsed, room, use.from, data);

    use = data.value<CardUseStruct>();

    CardMoveReason reason(CardMoveReason::S_REASON_USE, use.from->objectName(), use.card->getSkillName(), QString());
    if (use.to.size() == 1) reason.m_targetId = use.to.first()->objectName();
    reason.m_extraData = QVariant::fromValue(use.card);
    reason.m_useStruct = use;
	CardsMoveStruct move(use.card->getEffectiveId(), NULL, Player::PlaceTable, reason);
    QList<CardsMoveStruct> moves;
	moves.append(move);
    room->moveCardsAtomic(moves, true);

    if (thread->trigger(CardUsed, room, use.from, data) && room->getCardPlace(use.card->getEffectiveId()) == Player::PlaceTable) {
        CardMoveReason reason(CardMoveReason::S_REASON_USE, use.from->objectName(), use.card->getSkillName(), QString());
        if (use.to.size() == 1) reason.m_targetId = use.to.first()->objectName();
        reason.m_extraData = QVariant::fromValue(use.card);
        reason.m_useStruct = use;
		CardsMoveStruct move(use.card->getEffectiveId(), NULL, Player::DiscardPile, reason);
        QList<CardsMoveStruct> moves;
		moves.append(move);
		room->moveCardsAtomic(moves, true);
    }
    use = data.value<CardUseStruct>();
    thread->trigger(CardFinished, room, use.from, data);
}

void EquipCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const
{
    if (!room->CardInTable(this)) return;
    foreach (ServerPlayer *to, targets) {
		if (to->isDead()||!to->hasEquipArea(location())) continue;
		QList<CardsMoveStruct> exchangeMove;
        CardsMoveStruct move1(getEffectiveId(), to, Player::PlaceEquip,
            CardMoveReason(CardMoveReason::S_REASON_USE, to->objectName(), getSkillName(), QString()));
        exchangeMove.push_back(move1);
		if (to->getEquip(location())){
			CardsMoveStruct move2(to->getEquip(location())->getEffectiveId(), NULL, Player::DiscardPile,
				CardMoveReason(CardMoveReason::S_REASON_CHANGE_EQUIP, to->objectName(), QString(), "change equip"));
			exchangeMove.push_back(move2);
		}
		LogMessage log;
		log.from = to;
		log.type = "$Install";
		log.card_str = QString::number(getEffectiveId());
		room->sendLog(log);
		room->moveCardsAtomic(exchangeMove, true);
        return;
	}
	CardMoveReason reason(CardMoveReason::S_REASON_USE, source->objectName(), QString(), getSkillName(), QString());
	room->moveCardTo(this, NULL, Player::DiscardPile, reason, true);
}

static bool isEquipSkillViewAsSkill(const Skill *s)
{
    if (s->inherits("ViewAsSkill"))
        return true;

    if (s->inherits("TriggerSkill")) {
        const TriggerSkill *ts = qobject_cast<const TriggerSkill *>(s);
        if (ts && ts->getViewAsSkill())
            return true;
    }

    return false;
}

void EquipCard::onInstall(ServerPlayer *player) const
{
    const Skill *skill = Sanguosha->getSkill(this);

    if (skill) {
        Room *room = player->getRoom();
        if (skill->inherits("TriggerSkill")) {
            const TriggerSkill *trigger_skill = qobject_cast<const TriggerSkill *>(skill);
            room->getThread()->addTriggerSkill(trigger_skill);
        }

        if (isEquipSkillViewAsSkill(skill)) room->attachSkillToPlayer(player, objectName());
    }
}

void EquipCard::onUninstall(ServerPlayer *player) const
{/*
    const Skill *skill = Sanguosha->getSkill(this);
    if (isEquipSkillViewAsSkill(skill))
        player->getRoom()->detachSkillFromPlayer(player, objectName(), true);*/
	player->getRoom()->detachSkillFromPlayer(player,objectName(),true,true);
}

QString GlobalEffect::getSubtype() const
{
    return "global_effect";
}

void GlobalEffect::onUse(Room *room, const CardUseStruct &card_use) const
{
    QList<ServerPlayer *> targets;
    QHash<QString, QList<ServerPlayer*> > skill_players;
    foreach (ServerPlayer *player, room->getAllPlayers()) {
        const ProhibitSkill *skill = room->isProhibited(card_use.from, player, this);
        if (skill) {
            if (skill->isVisible()) {
				QList<ServerPlayer*> sp = skill_players[skill->objectName()];
				sp << player;
				skill_players[skill->objectName()] = sp;
            } else {
                const Skill *new_skill = Sanguosha->getMainSkill(skill->objectName());
                if (new_skill) {
					QList<ServerPlayer*> sp = skill_players[new_skill->objectName()];
					sp << player;
					skill_players[new_skill->objectName()] = sp;
                }
            }
        } else
            targets << player;
    }
	foreach (QString skill, skill_players.keys()) {
		QList<ServerPlayer*> sp = skill_players.value(skill);
		if (sp.isEmpty()) continue;
		LogMessage log;
		log.type = "#SkillAvoidFrom";
		log.from = sp[0];
		log.to = sp;
		log.arg = skill;
		log.arg2 = objectName();
		if (sp.length()==1){
			if (sp[0]->hasSkill(skill)){
				log.type = "#SkillAvoid";
				room->sendLog(log);
				room->broadcastSkillInvoke(skill);
                room->notifySkillInvoked(sp[0], skill);
			}else{
				ServerPlayer *p = room->findPlayerBySkillName(skill);
				if (p){
					log.from = p;
					room->sendLog(log);
					room->broadcastSkillInvoke(skill);
					room->notifySkillInvoked(p, skill);
				}else{
					log.type = "#SkillAvoid";
					room->sendLog(log);
					room->broadcastSkillInvoke(skill);
				}
			}
		}else{
			ServerPlayer *p = room->findPlayerBySkillName(skill);
			if (p){
				log.from = p;
				room->sendLog(log);
				room->broadcastSkillInvoke(skill);
				room->notifySkillInvoked(p, skill);
			}else{
				foreach (ServerPlayer *t, sp) {
					log.from = t;
					log.type = "#SkillAvoid";
					room->sendLog(log);
					room->broadcastSkillInvoke(skill);
				}
			}
		}
	}
    CardUseStruct use = card_use;
    use.to = targets;
    TrickCard::onUse(room, use);
}

bool GlobalEffect::isAvailable(const Player *player) const
{
    QList<const Player *> players = player->getAliveSiblings();
    players << player;
    foreach (const Player *p, players) {
        if (player->isProhibited(p, this))
            continue;
		return TrickCard::isAvailable(player);
    }
	return false;
}

QString AOE::getSubtype() const
{
    return "aoe";
}

bool AOE::isAvailable(const Player *player) const
{
    foreach (const Player *p, player->getAliveSiblings()) {
        if (player->isProhibited(p, this))
            continue;
		return TrickCard::isAvailable(player);
    }
    return false;
}

void AOE::onUse(Room *room, const CardUseStruct &card_use) const
{
	QList<ServerPlayer *> targets;
    QHash<QString, QList<ServerPlayer*> > skill_players;
    foreach (ServerPlayer *player, room->getOtherPlayers(card_use.from)) {
        const ProhibitSkill *skill = room->isProhibited(card_use.from, player, this);
        if (skill) {
            if (skill->isVisible()) {
				QList<ServerPlayer*> sp = skill_players[skill->objectName()];
				sp << player;
				skill_players[skill->objectName()] = sp;
            } else {
                const Skill *new_skill = Sanguosha->getMainSkill(skill->objectName());
                if (new_skill) {
					QList<ServerPlayer*> sp = skill_players[new_skill->objectName()];
					sp << player;
					skill_players[new_skill->objectName()] = sp;
                }
            }
        } else
            targets << player;
    }
	foreach (QString skill, skill_players.keys()) {
		QList<ServerPlayer*> sp = skill_players.value(skill);
		if (sp.isEmpty()) continue;
		LogMessage log;
		log.type = "#SkillAvoidFrom";
		log.from = sp[0];
		log.to = sp;
		log.arg = skill;
		log.arg2 = objectName();
		if (sp.length()==1){
			if (sp[0]->hasSkill(skill)){
				log.type = "#SkillAvoid";
				room->sendLog(log);
				room->broadcastSkillInvoke(skill);
                room->notifySkillInvoked(sp[0], skill);
			}else{
				ServerPlayer *p = room->findPlayerBySkillName(skill);
				if (p){
					log.from = p;
					room->sendLog(log);
					room->broadcastSkillInvoke(skill);
					room->notifySkillInvoked(p, skill);
				}else{
					log.type = "#SkillAvoid";
					room->sendLog(log);
					room->broadcastSkillInvoke(skill);
				}
			}
		}else{
			ServerPlayer *p = room->findPlayerBySkillName(skill);
			if (p){
				log.from = p;
				room->sendLog(log);
				room->broadcastSkillInvoke(skill);
				room->notifySkillInvoked(p, skill);
			}else{
				foreach (ServerPlayer *t, sp) {
					log.from = t;
					log.type = "#SkillAvoid";
					room->sendLog(log);
					room->broadcastSkillInvoke(skill);
				}
			}
		}
	}
    CardUseStruct use = card_use;
    use.to = targets;
    TrickCard::onUse(room, use);
}

QString SingleTargetTrick::getSubtype() const
{
    return "single_target_trick";
}

bool SingleTargetTrick::targetFilter(const QList<const Player *> &, const Player *, const Player *) const
{
    return true;
}

bool SingleTargetTrick::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self,
    int &maxVotes) const
{
    bool canSelect = targetFilter(targets, to_select, Self);
    maxVotes = canSelect ? 1 : 0;
    return canSelect;
}

DelayedTrick::DelayedTrick(Suit suit, int number, bool movable)
    : TrickCard(suit, number), movable(movable)
{
    judge.negative = true;
}

void DelayedTrick::onUse(Room *room, const CardUseStruct &card_use) const
{
    CardUseStruct use = card_use;
    //use.card = Sanguosha->getWrappedCard(getEffectiveId());

    QVariant data = QVariant::fromValue(use);
    RoomThread *thread = room->getThread();
    thread->trigger(PreCardUsed, room, use.from, data);
    use = data.value<CardUseStruct>();

    LogMessage log;
    log.from = use.from;
    log.to = use.to;
    log.type = "#UseCard";
    log.card_str = toString();
    room->sendLog(log);

    //CardMoveReason reason(CardMoveReason::S_REASON_USE, use.from->objectName(), use.to.first()->objectName(), this->getSkillName(), QString());
    //room->moveCardTo(this, use.to.first(), Player::PlaceDelayedTrick, reason, true);

    QList<CardsMoveStruct> moves;
    CardMoveReason reason(CardMoveReason::S_REASON_USE, use.from->objectName(), QString(), getSkillName(), QString());
    if (use.to.size() == 1) reason.m_targetId = use.to.first()->objectName();
    reason.m_extraData = QVariant::fromValue(use.card);
    reason.m_useStruct = use;
	CardsMoveStruct move(getEffectiveId(), NULL, Player::PlaceTable, reason);
	moves.append(move);
    room->moveCardsAtomic(moves, true);

    thread->trigger(CardUsed, room, use.from, data);
    use = data.value<CardUseStruct>();
    thread->trigger(CardFinished, room, use.from, data);
}

void DelayedTrick::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const
{
    if (!room->CardInTable(this)) return;
    CardUseStruct use = room->getTag("cardUseStruct"+toString()).value<CardUseStruct>();
	foreach (ServerPlayer *to, targets) {
		if (use.nullified_list.contains("_ALL_TARGETS")) break;
		if (to->isDead()||!to->hasJudgeArea()||to->containsTrick(objectName())||use.nullified_list.contains(to->objectName())) continue;
        CardMoveReason reason(CardMoveReason::S_REASON_USE, source->objectName(), to->objectName(), getSkillName(), QString());
        reason.m_extraData = QVariant::fromValue(getRealCard());
        CardUseStruct card_use(this, source, targets);
        reason.m_useStruct = card_use;
		WrappedCard *wrapped = Sanguosha->getWrappedCard(getEffectiveId());
		if (isVirtualCard()){
            wrapped->takeOver(Sanguosha->cloneCard(this));
            room->broadcastUpdateCard(room->getPlayers(), wrapped->getId(), wrapped);
		}
		room->moveCardTo(wrapped, to, Player::PlaceDelayedTrick, reason, true);
		return;
	}
	if (movable) {
		onNullified(source);
		if (room->getCardOwner(getEffectiveId()) != source) return;
	}
	CardMoveReason reason(CardMoveReason::S_REASON_USE, source->objectName(), QString(), getSkillName(), QString());
	reason.m_extraData = QVariant::fromValue(getRealCard());
	CardUseStruct card_use(this, source, targets);
	reason.m_useStruct = card_use;
	room->moveCardTo(this, source, NULL, Player::DiscardPile, reason, true);
}

QString DelayedTrick::getSubtype() const
{
    return "delayed_trick";
}

void DelayedTrick::onEffect(const CardEffectStruct &effect) const
{
    Room *room = effect.to->getRoom();

    LogMessage log;
    log.from = effect.to;
    log.type = "#DelayedTrick";
    log.arg = effect.card->objectName();
    room->sendLog(log);

    JudgeStruct judge_struct = judge;
    judge_struct.who = effect.to;
    room->judge(judge_struct);

    if (judge_struct.isBad()) {
        takeEffect(effect.to);
        if (room->getCardPlace(getEffectiveId()) == Player::PlaceDelayedTrick) {
            CardMoveReason reason(CardMoveReason::S_REASON_NATURAL_ENTER, QString());
            room->throwCard(this, reason, NULL);
        }
    } else if (movable) {
        onNullified(effect.to);
    } else {
        if (room->getCardPlace(getEffectiveId()) == Player::PlaceDelayedTrick) {
            CardMoveReason reason(CardMoveReason::S_REASON_NATURAL_ENTER, QString());
            room->throwCard(this, reason, NULL);
        }
    }
}

void DelayedTrick::onNullified(ServerPlayer *target) const
{
    Room *room = target->getRoom();
    if (movable) {
        QList<ServerPlayer *> players = room->getOtherPlayers(target);
        players << target;
		RoomThread *thread = room->getThread();
        foreach (ServerPlayer *player, players) {
            if (player->containsTrick(objectName()))
                continue;

            if (!player->hasJudgeArea()) {
                LogMessage log;
                log.type = "#NoJudgeAreaAvoid";
                log.from = player;
                log.arg = objectName();
                room->sendLog(log);
                continue;
            }

            //const ProhibitSkill *skill = room->isProhibited(target, player, this);
            const ProhibitSkill *skill = room->isProhibited(player, player, this);
            if (skill) {
                if (skill->isVisible() && player->hasSkill(skill)) {
                    LogMessage log;
                    log.type = "#SkillAvoid";
                    log.from = player;
                    log.arg = skill->objectName();
                    log.arg2 = objectName();
                    room->sendLog(log);

                    room->notifySkillInvoked(player, skill->objectName());
                    room->broadcastSkillInvoke(skill->objectName());
                } else {
                    const Skill *new_skill = Sanguosha->getMainSkill(skill->objectName());
                    if (new_skill) {
						ServerPlayer *p = room->findPlayerBySkillName(new_skill->objectName());
						if (!p||p==player) {
                            LogMessage log;
                            log.type = "#SkillAvoid";
                            log.from = player;
                            log.arg = new_skill->objectName();
                            log.arg2 = objectName();
                            room->sendLog(log);

                            room->notifySkillInvoked(player, new_skill->objectName());
                            room->broadcastSkillInvoke(new_skill->objectName());
                        } else {
                            LogMessage log;
                            log.type = "#SkillAvoidFrom";
                            log.from = p;
                            log.to << player;
                            log.arg = new_skill->objectName();
                            log.arg2 = objectName();
                            room->sendLog(log);

                            room->notifySkillInvoked(target, new_skill->objectName());
                            room->broadcastSkillInvoke(new_skill->objectName());
                        }
                    }
                }
                continue;
            }
			WrappedCard *wrapped = Sanguosha->getWrappedCard(getEffectiveId());
			if (isVirtualCard()){
				wrapped->takeOver(Sanguosha->cloneCard(this));
				room->broadcastUpdateCard(players, wrapped->getId(), wrapped);
			}
            CardMoveReason reason(CardMoveReason::S_REASON_TRANSFER, target->objectName(), QString(), getSkillName(), QString());
			reason.m_extraData = this;
            room->moveCardTo(wrapped, target, player, Player::PlaceDelayedTrick, reason, true);

            if (target == player) break;

            CardUseStruct use;
            use.from = NULL;
            use.to << player;
            use.card = this;
            QVariant data = QVariant::fromValue(use);
            thread->trigger(TargetConfirming, room, player, data);
            use = data.value<CardUseStruct>();
            if (use.to.isEmpty()) {
                onNullified(player);
                break;
            }

            foreach(ServerPlayer *p, room->getAllPlayers())
                thread->trigger(TargetConfirmed, room, p, data);
            break;
        }
    } else {
        CardMoveReason reason(CardMoveReason::S_REASON_NATURAL_ENTER, target->objectName());
		reason.m_extraData = this;
        room->throwCard(this, reason, NULL);
    }
}

Weapon::Weapon(Suit suit, int number, int range)
    : EquipCard(suit, number), range(range)
{
    can_recast = false;
}

bool Weapon::isAvailable(const Player *player) const
{
    return (player->getGameMode() == "04_1v3" && !player->isCardLimited(this, Card::MethodRecast))
		|| EquipCard::isAvailable(player);
}

int Weapon::getRange() const
{
    return range;
}

QString Weapon::getSubtype() const
{
    return "weapon";
}

void Weapon::onUse(Room *room, const CardUseStruct &card_use) const
{
    CardUseStruct use = card_use;
    ServerPlayer *player = card_use.from;
    if (room->getMode() == "04_1v3"
        && use.card->isKindOf("Weapon")
        && (player->isCardLimited(use.card, Card::MethodUse)
        || (!player->getHandPile().contains(getEffectiveId())
        && player->askForSkillInvoke("weapon_recast", QVariant::fromValue(use))))) {
        CardMoveReason reason(CardMoveReason::S_REASON_RECAST, player->objectName());
        reason.m_eventName = "weapon_recast";
        room->moveCardTo(use.card, player, NULL, Player::DiscardPile, reason);
        player->broadcastSkillInvoke("@recast");

        LogMessage log;
        log.type = "#UseCard_Recast";
        log.from = player;
        log.card_str = use.card->toString();
        room->sendLog(log);

        player->drawCards(1, "weapon_recast");
        return;
    }
    EquipCard::onUse(room, use);
}

EquipCard::Location Weapon::location() const
{
    return WeaponLocation;
}

QString Weapon::getCommonEffectName() const
{
    return "weapon";
}

QString Armor::getSubtype() const
{
    return "armor";
}

EquipCard::Location Armor::location() const
{
    return ArmorLocation;
}

QString Armor::getCommonEffectName() const
{
    return "armor";
}

Horse::Horse(Suit suit, int number, int correct)
    : EquipCard(suit, number), correct(correct)
{
}

int Horse::getCorrect() const
{
    return correct;
}

class horseSkill : public DistanceSkill
{
public:
    horseSkill(const QString &horse_name, const Horse *horse)
	: DistanceSkill(horse_name), horse_name(horse_name), horse(horse)
    {
    }

    int getCorrect(const Player *from, const Player *to) const
    {
        if (horse->inherits("OffensiveHorse"))
			if (from->hasOffensiveHorse(horse_name))
				return horse->getCorrect();
        if (horse->inherits("DefensiveHorse"))
			if (to->hasDefensiveHorse(horse_name))
				return horse->getCorrect();
		return 0;
    }
private:
    QString horse_name;
	const Horse *horse;
};

void Horse::onInstall(ServerPlayer *player) const
{
	/*const Skill *skill = Sanguosha->getSkill(objectName());
	if (skill==NULL) skill = new horseSkill(objectName(), this);
	player->getRoom()->acquireSkill(player,skill,false,true,false);*/
	EquipCard::onInstall(player);
}

void Horse::onUninstall(ServerPlayer *player) const
{
	player->getRoom()->detachSkillFromPlayer(player,objectName(),true,true);
}

QString Horse::getSubtype() const
{
    return "horse";
}

EquipCard::Location Horse::location() const
{
    if (correct > 0)
        return DefensiveHorseLocation;
    else
        return OffensiveHorseLocation;
}

QString Horse::getCommonEffectName() const
{
    return "horse";
}

OffensiveHorse::OffensiveHorse(Card::Suit suit, int number, int correct)
    : Horse(suit, number, correct)
{
}

QString OffensiveHorse::getSubtype() const
{
    return "offensive_horse";
}

EquipCard::Location OffensiveHorse::location() const
{
    return OffensiveHorseLocation;
}

DefensiveHorse::DefensiveHorse(Card::Suit suit, int number, int correct)
    : Horse(suit, number, correct)
{
}

QString DefensiveHorse::getSubtype() const
{
    return "defensive_horse";
}

EquipCard::Location DefensiveHorse::location() const
{
    return DefensiveHorseLocation;
}

QString Treasure::getSubtype() const
{
    return "treasure";
}

EquipCard::Location Treasure::location() const
{
    return TreasureLocation;
}

QString Treasure::getCommonEffectName() const
{
    return "treasure";
}

class GameRuleProhibit : public ProhibitSkill
{
public:
    GameRuleProhibit() : ProhibitSkill("gameruleprohibit")
    {
    }

    bool isProhibited(const Player *, const Player *to, const Card *card, const QList<const Player *> &) const
    {
        if (card->isKindOf("DelayedTrick"))
            return !to->hasJudgeArea();
        else if (card->isKindOf("EquipCard")) {
            const EquipCard *equip = qobject_cast<const EquipCard *>(card->getRealCard());
            int equip_index = static_cast<int>(equip->location());
            return !to->hasEquipArea(equip_index);
        }
        return false;
    }
};

class GameRuleEquipAndDelayedTrickMove : public TriggerSkill
{
public:
    GameRuleEquipAndDelayedTrickMove() : TriggerSkill("gameruleequipanddelayedtrickmove")
    {
        events << BeforeCardsMove;
        frequency = Compulsory;
        global = true;
    }

    int getPriority(TriggerEvent) const
    {
        return 11;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (!move.to) return false;
        QString str = move.from ? move.from->objectName() : QString();
        CardMoveReason reason(move.reason.m_reason, str , "" , "");
        DummyCard *dummy = new DummyCard;
        dummy->deleteLater();
        if (move.to_place == Player::PlaceEquip) {
            foreach (int id, move.card_ids) {
                const Card *card = Sanguosha->getCard(id);
                if (!card->isKindOf("EquipCard")) continue;
                const EquipCard *equip = qobject_cast<const EquipCard *>(card->getRealCard());
                int equip_index = static_cast<int>(equip->location());
                if (move.to->hasEquipArea(equip_index)) continue;
                dummy->addSubcard(card);
            }
        } else if (move.to_place == Player::PlaceDelayedTrick) {
            foreach (int id, move.card_ids) {
                const Card *card = Sanguosha->getCard(id);
                if (!card->isKindOf("DelayedTrick")) continue;
                if (move.to->hasJudgeArea() && !move.to->containsTrick(card->objectName())) continue;
                dummy->addSubcard(card);
            }
        }

        if (dummy->subcardsLength() <= 0) return false;
        move.removeCardIds(dummy->getSubcards());
        data = QVariant::fromValue(move);
        room->throwCard(dummy, reason, NULL);
        return false;
    }
};

class GameRuleMaxCards : public MaxCardsSkill
{
public:
    GameRuleMaxCards() : MaxCardsSkill("gamerulemaxcards")
    {
    }

    int getExtra(const Player *target) const
    {
        int a = target->property("ExtraMaxCards_OneTurn").toInt();
        int b = target->property("ExtraMaxCards_Forever").toInt();
        return a + b;
    }
};

class GameRuleAttackRange : public AttackRangeSkill
{
public:
    GameRuleAttackRange() : AttackRangeSkill("gameruleattackrange")
    {
    }

    int getExtra(const Player *target, bool) const
    {
        int a = target->property("ExtraAttackRange_OneTurn").toInt();
        int b = target->property("ExtraAttackRange_Forever").toInt();
        return a + b;
    }
};

class GameRuleSlashBuff : public TargetModSkill
{
public:
    GameRuleSlashBuff() : TargetModSkill("gameruleslashbuff")
    {
        pattern = "Slash";
    }

    int getResidueNum(const Player *from, const Card *, const Player *) const
    {
        int a = from->property("ExtraSlashCishu_OneTurn").toInt();
        int b = from->property("ExtraSlashCishu_Forever").toInt();
        return a + b;
    }

    int getDistanceLimit(const Player *from, const Card *, const Player *) const
    {
        int a = from->property("ExtraSlashJuli_OneTurn").toInt();
        int b = from->property("ExtraSlashJuli_Forever").toInt();
        return a + b;
    }

    int getExtraTargetNum(const Player *from, const Card *) const
    {
        int a = from->property("ExtraSlashMubiao_OneTurn").toInt();
        int b = from->property("ExtraSlashMubiao_Forever").toInt();
        return a + b;
    }
};

class GameRuleDistanceFrom : public DistanceSkill
{
public:
    GameRuleDistanceFrom() : DistanceSkill("gameruledistancefrom")
    {
    }

    int getCorrect(const Player *from, const Player *) const
    {
        int a = from->property("ExtraDistance_From_OneTurn").toInt();
        int b = from->property("ExtraDistance_From_Forever").toInt();
        return a + b;
    }
};

class GameRuleDistanceTo : public DistanceSkill
{
public:
    GameRuleDistanceTo() : DistanceSkill("gameruledistanceto")
    {
    }

    int getCorrect(const Player *, const Player *to) const
    {
        int a = to->property("ExtraDistance_To_OneTurn").toInt();
        int b = to->property("ExtraDistance_To_Forever").toInt();
        return a + b;
    }
};

class GameRuleChangeSkillState : public TriggerSkill
{
public:
    GameRuleChangeSkillState() : TriggerSkill("gamerulechangeskillstate")
    {
        events << GameStart << EventAcquireSkill << EventLoseSkill;
        frequency = Compulsory;
        global = true;
    }

    int getPriority(TriggerEvent) const
    {
        return 3;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == GameStart) {
            foreach (const Skill *sk, player->getSkillList()) {
                if (sk->isChangeSkill()) {
                    int n = player->getChangeSkillState(sk->objectName());
                    room->setPlayerMark(player, "&" + sk->objectName() + "+" + QString::number(n) + "_num", 1);
                }
            }
        } else if (event == EventAcquireSkill) {
            const Skill *sk = Sanguosha->getSkill(data.toString());
            if (sk && sk->isVisible() && sk->isChangeSkill() && player->hasSkill(sk)) {
                int n = player->getChangeSkillState(sk->objectName());
                room->setPlayerMark(player, "&" + sk->objectName() + "+" + QString::number(n) + "_num", 1);
            }
        } else if (event == EventLoseSkill) {
            const Skill *sk = Sanguosha->getSkill(data.toString());
            if (sk && sk->isVisible() && sk->isChangeSkill() && !player->hasSkill(sk)) {
                int n = player->getChangeSkillState(sk->objectName());
                room->setPlayerMark(player, "&" + sk->objectName() + "+" + QString::number(n) + "_num", 0);
            }
        }
        return false;
    }
};

StandardPackage::StandardPackage()
    : Package("standard")
{
    addGenerals();

    patterns["."] = new ExpPattern(".|.|.|hand");
    patterns[".S"] = new ExpPattern(".|spade|.|hand");
    patterns[".C"] = new ExpPattern(".|club|.|hand");
    patterns[".H"] = new ExpPattern(".|heart|.|hand");
    patterns[".D"] = new ExpPattern(".|diamond|.|hand");

    patterns[".black"] = new ExpPattern(".|black|.|hand");
    patterns[".red"] = new ExpPattern(".|red|.|hand");

    patterns[".."] = new ExpPattern(".");
    patterns["..S"] = new ExpPattern(".|spade");
    patterns["..C"] = new ExpPattern(".|club");
    patterns["..H"] = new ExpPattern(".|heart");
    patterns["..D"] = new ExpPattern(".|diamond");

    patterns[".Basic"] = new ExpPattern("BasicCard");
    patterns[".Trick"] = new ExpPattern("TrickCard");
    patterns[".Equip"] = new ExpPattern("EquipCard");

    patterns[".Weapon"] = new ExpPattern("Weapon");
    patterns["slash"] = new ExpPattern("Slash");
    patterns["jink"] = new ExpPattern("Jink");
    patterns["peach"] = new  ExpPattern("Peach");
    patterns["nullification"] = new ExpPattern("Nullification");
    patterns["peach+analeptic"] = new ExpPattern("Peach,Analeptic");

    skills << new GameRuleProhibit << new GameRuleEquipAndDelayedTrickMove << new GameRuleMaxCards << new GameRuleAttackRange << new GameRuleSlashBuff
           << new GameRuleDistanceFrom <<  new GameRuleDistanceTo << new GameRuleChangeSkillState;
}

ADD_PACKAGE(Standard)

