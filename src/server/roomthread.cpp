#include "roomthread.h"
#include "room.h"
#include "engine.h"
#include "gamerule.h"
//#include "scenario.h"
//#include "ai.h"
#include "json.h"
#include "settings.h"
//#include "standard.h"
#include "exppattern.h"

#ifdef QSAN_UI_LIBRARY_AVAILABLE
#pragma message WARN("UI elements detected in server side!!!")
#endif

using namespace QSanProtocol;
LogMessage::LogMessage()
    : from(NULL)
{
}

QVariant LogMessage::toVariant() const
{
    QStringList tos;
    foreach(ServerPlayer *player, to)
        if (player != NULL) tos << player->objectName();

    QStringList log;
    log << type << (from ? from->objectName() : "") << tos.join("+") << card_str << arg << arg2 << arg3 << arg4 << arg5;
    QVariant json_log = JsonUtils::toJsonArray(log);
    return json_log;
}

DamageStruct::DamageStruct()
    : from(NULL), to(NULL), card(NULL), damage(1), nature(Normal), chain(false),
    transfer(false), by_user(true), reason(QString()), transfer_reason(QString()), prevented(false), tips(QStringList()), ignore_hujia(false)
{
}

DamageStruct::DamageStruct(const Card *card, ServerPlayer *from, ServerPlayer *to, int damage, DamageStruct::Nature nature)
    : chain(false), transfer(false), by_user(true), reason(QString()), transfer_reason(QString()), prevented(false), tips(QStringList()),
      ignore_hujia(false)
{
    this->card = card;
    this->from = from;
    this->to = to;
    this->damage = damage;
    this->nature = nature;
}

DamageStruct::DamageStruct(const QString &reason, ServerPlayer *from, ServerPlayer *to, int damage, DamageStruct::Nature nature)
    : card(NULL), chain(false), transfer(false), by_user(true), transfer_reason(QString()), prevented(false), tips(QStringList()),
      ignore_hujia(false)
{
    this->from = from;
    this->to = to;
    this->damage = damage;
    this->nature = nature;
    this->reason = reason;
}

QString DamageStruct::getReason() const
{
    if (reason != QString())
        return reason;
    else if (card)
        return card->objectName();
    return QString();
}

CardEffectStruct::CardEffectStruct()
    : card(NULL), offset_card(NULL), offset_num(1), from(NULL), to(NULL), multiple(false),
	nullified(false), no_respond(false), no_offset(false)
{
}

SlashEffectStruct::SlashEffectStruct()
    : jink_num(1), slash(NULL), jink(NULL), from(NULL), to(NULL), drank(0), nature(DamageStruct::Normal), multiple(false), nullified(false),
      no_respond(false), no_offset(false)
{
}

DyingStruct::DyingStruct()
    : who(NULL), damage(NULL)
{
}

DeathStruct::DeathStruct()
    : who(NULL), damage(NULL)
{
}

RecoverStruct::RecoverStruct(ServerPlayer *who, const Card *card, int recover, const QString &reason)
    : recover(recover), who(who), card(card), reason(reason)
{
}

RecoverStruct::RecoverStruct(const QString &reason, ServerPlayer *who, int recover)
    : recover(recover), who(who), reason(reason)
{
    this->card = NULL;
}

MarkStruct::MarkStruct()
    : who(NULL), name(QString()), count(1), gain(-1)
{
}

DrawStruct::DrawStruct()
    : who(NULL), reason(QString()), num(1), top(true), visible(false), card_ids(QList<int>())
{
}

HpLostStruct::HpLostStruct()
    : from(NULL), to(NULL), reason(QString()), lose(1), ignore_hujia(true)
{
}

HpLostStruct::HpLostStruct(ServerPlayer *to, int lose, const QString &reason, ServerPlayer *from, bool ignore_hujia)
{
    this->from = from;
    this->to = to;
    this->reason = reason;
    this->lose = lose;
    this->ignore_hujia = ignore_hujia;
}

MaxHpStruct::MaxHpStruct()
    : who(NULL), change(0), reason(QString())
{
}

MaxHpStruct::MaxHpStruct(ServerPlayer *who, int change, const QString &reason)
{
    this->who = who;
    this->change = change;
    this->reason = reason;
}

PindianStruct::PindianStruct()
    : from(NULL), to(NULL), from_card(NULL), to_card(NULL), success(false)
{
}

bool PindianStruct::isSuccess() const
{
    return success;
}

JudgeStruct::JudgeStruct()
    : who(NULL), card(NULL), pattern("."), good(true), time_consuming(false),
    negative(false), play_animation(true), throw_card(true), retrial_by_response(NULL),
    _m_result(TRIAL_RESULT_UNKNOWN)
{
}

bool JudgeStruct::isEffected() const
{
    return negative ? isBad() : isGood();
}

void JudgeStruct::updateResult()
{
    if (good == ExpPattern(pattern).match(who, card))
        _m_result = TRIAL_RESULT_GOOD;
    else
        _m_result = TRIAL_RESULT_BAD;
}

bool JudgeStruct::isGood() const
{
    Q_ASSERT(_m_result != TRIAL_RESULT_UNKNOWN);
    return _m_result == TRIAL_RESULT_GOOD;
}

bool JudgeStruct::isBad() const
{
    return !isGood();
}

bool JudgeStruct::isGood(const Card *card) const
{
    Q_ASSERT(card);
    return (good == ExpPattern(pattern).match(who, card));
}

PhaseChangeStruct::PhaseChangeStruct()
    : from(Player::NotActive), to(Player::NotActive)
{
}

CardUseStruct::CardUseStruct()
    : card(NULL), from(NULL), to(QList<ServerPlayer *>()), m_isOwnerUse(true), m_addHistory(true), nullified_list(QStringList()), whocard(NULL), who(NULL),
    no_respond_list(QStringList()), no_offset_list(QStringList())
{
}

CardUseStruct::CardUseStruct(const Card *card, ServerPlayer *from, QList<ServerPlayer *> to, bool isOwnerUse, const Card *whocard, ServerPlayer *who)
{
    this->card = card;
    this->from = from;
    this->to = to;
    this->m_isOwnerUse = isOwnerUse;
    this->m_addHistory = true;
    this->whocard = whocard;
    this->who = who;
}

CardUseStruct::CardUseStruct(const Card *card, ServerPlayer *from, ServerPlayer *target, bool isOwnerUse, const Card *whocard, ServerPlayer *who)
{
    this->card = card;
    this->from = from;
	if (target) this->to << target;
    this->m_isOwnerUse = isOwnerUse;
    this->m_addHistory = true;
    this->whocard = whocard;
    this->who = who;
}

bool CardUseStruct::isValid(const QString &pattern) const
{
    Q_UNUSED(pattern)
	return card != NULL;
    /*if (card == NULL) return false;
    if (!card->getSkillName().isEmpty()) {
    bool validSkill = false;
    QString skillName = card->getSkillName();
    QSet<const Skill *> skills = from->getVisibleSkills();
    for (int i = 0; i < 4; i++) {
    const EquipCard *equip = from->getEquip(i);
    if (equip == NULL) continue;
    const Skill *skill = Sanguosha->getSkill(equip);
    if (skill)
    skills.insert(skill);
    }
    foreach (const Skill *skill, skills) {
    if (skill->objectName() != skillName) continue;
    const ViewAsSkill *vsSkill = ViewAsSkill::parseViewAsSkill(skill);
    if (vsSkill) {
    if (!vsSkill->isAvailable(from, m_reason, pattern))
    return false;
    else {
    validSkill = true;
    break;
    }
    } else if (skill->getFrequency() == Skill::Wake) {
    bool valid = (from->getMark(skill->objectName()) > 0);
    if (!valid)
    return false;
    else
    validSkill = true;
    } else
    return false;
    }
    if (!validSkill) return false;
    }
    if (card->targetFixed())
    return true;
    else {
    QList<const Player *> targets;
    foreach (const ServerPlayer *player, to)
    targets.push_back(player);
    return card->targetsFeasible(targets, from);
    }*/
}

bool CardUseStruct::tryParse(const QVariant &usage, Room *room)
{
	if(usage.canConvert<JsonArray>()){
		JsonArray use = usage.value<JsonArray>();
		if (use.length()>1&&JsonUtils::isString(use[0])&&use[1].canConvert<JsonArray>()){
			card = Card::Parse(use[0].toString());
			foreach(const QVariant &target, use[1].value<JsonArray>()) {
				if (JsonUtils::isString(target))
					to << room->findChild<ServerPlayer *>(target.toString());
			}
			return true;
		}
	}
	return false;
}

void CardUseStruct::parse(const QString &str, Room *room)
{
    QStringList words = str.split("->");//, QString::KeepEmptyParts);
	if(words.length()>0){
		card = Card::Parse(words.first());
		if (words.length()>1&&words.last().contains("sgs")){
			foreach(QString target_name, words.at(1).split("+"))
				to << room->findChild<ServerPlayer *>(target_name);
		}
	}
}

void CardUseStruct::clientReply()
{
    if (from){
		const QVariant &client = from->getRoom()->getTag("AiResult");
		if(client.canConvert<JsonArray>()) tryParse(client, from->getRoom());
		else parse(client.toString(), from->getRoom());
	}
}

void CardUseStruct::changeCard(Card *newcard)
{
	QVariantMap tag = newcard->tag;
	tag.unite(card->tag);
    newcard->tag = tag;
	QMap<QString, int> marks = newcard->getMarks();
	marks.unite(card->getMarks());
    newcard->setMarks(marks);
	QStringList flags = newcard->getFlags();
	flags << card->getFlags();
    newcard->setFlags(flags);
	newcard->change_cards << card;
	card = newcard;
}

void CardResponseStruct::changeCard(Card *newcard)
{
	QVariantMap tag = newcard->tag;
	tag.unite(m_card->tag);
    newcard->tag = tag;
	QMap<QString, int> marks = newcard->getMarks();
	marks.unite(m_card->getMarks());
    newcard->setMarks(marks);
	QStringList flags = newcard->getFlags();
	flags << m_card->getFlags();
    newcard->setFlags(flags);
	newcard->change_cards << m_card;
	m_card = newcard;
}

QString EventTriplet::toString() const
{
    return QString("event[%1], room[%2], target = %3[%4]\n")
        .arg(_m_event)
        .arg(_m_room->getId())
        .arg(_m_target ? _m_target->objectName() : "NULL")
        .arg(_m_target ? _m_target->getGeneralName() : QString());
}

RoomThread::RoomThread(Room *room)
    : room(room)
{
}

void RoomThread::addPlayerSkills(ServerPlayer *player, bool invoke_game_start)
{
    bool invoke_verify = false;

    foreach (const TriggerSkill *skill, player->getTriggerSkills()) {
        addTriggerSkill(skill);

        if (invoke_game_start && skill->getTriggerEvents().contains(GameReady))
            invoke_verify = true;
    }

    //We should make someone trigger a whole GameReady event instead of trigger a skill only.
    if (invoke_verify) {
        room->removeDerivativeCards();
        trigger(GameReady, room, player);
    }
}

void RoomThread::constructTriggerTable()
{
    foreach(ServerPlayer *player, room->getPlayers())
        addPlayerSkills(player, true);
}

ServerPlayer *RoomThread::find3v3Next(QList<ServerPlayer *> &first, QList<ServerPlayer *> &second)
{
    bool all_actioned = true;
    foreach (ServerPlayer *player, room->m_alivePlayers) {
        if (!player->hasFlag("actioned")) {
            all_actioned = false;
            break;
        }
    }

    if (all_actioned) {
        foreach (ServerPlayer *player, room->m_alivePlayers) {
            room->setPlayerFlag(player, "-actioned");
            trigger(ActionedReset, room, player);
        }

        qSwap(first, second);
        QList<ServerPlayer *> first_alive;
        foreach (ServerPlayer *p, first) {
            if (p->isAlive())
                first_alive << p;
        }
        return room->askForPlayerChosen(first.first(), first_alive, "3v3-action", "@3v3-action");
    }

    ServerPlayer *current = room->getCurrent();
    if (current != first.first()) {
        ServerPlayer *another = NULL;
        if (current == first.last())
            another = first.at(1);
        else
            another = first.last();
        if (!another->hasFlag("actioned") && another->isAlive())
            return another;
    }

    QList<ServerPlayer *> targets;
    do {
        targets.clear();
        qSwap(first, second);
        foreach (ServerPlayer *player, first) {
            if (!player->hasFlag("actioned") && player->isAlive())
                targets << player;
        }
    } while (targets.isEmpty());

    return room->askForPlayerChosen(first.first(), targets, "3v3-action", "@3v3-action");
}

void RoomThread::run3v3(QList<ServerPlayer *> &first, QList<ServerPlayer *> &second, GameRule *game_rule, ServerPlayer *current)
{
    try {
        forever{
            room->setCurrent(current);
            trigger(TurnStart, room, current);
            room->setPlayerFlag(current, "actioned");
            current = find3v3Next(first, second);
        }
    }catch (TriggerEvent triggerEvent) {
        if (triggerEvent == TurnBroken)
            _handleTurnBroken3v3(first, second, game_rule);
        else
            throw triggerEvent;
    }
}

void RoomThread::_handleTurnBroken3v3(QList<ServerPlayer *> &first, QList<ServerPlayer *> &second, GameRule *game_rule)
{
    try {
        ServerPlayer *player = room->getCurrent();
        trigger(TurnBroken, room, player);
        if (player->getPhase() != Player::NotActive) {
            game_rule->trigger(EventPhaseEnd, room, player);
            player->changePhase(player->getPhase(), Player::NotActive);
        }
        if (!player->hasFlag("actioned"))
            room->setPlayerFlag(player, "actioned");

        ServerPlayer *next = find3v3Next(first, second);
        run3v3(first, second, game_rule, next);
    }catch (TriggerEvent triggerEvent) {
        if (triggerEvent == TurnBroken)
            _handleTurnBroken3v3(first, second, game_rule);
        else
            throw triggerEvent;
    }
}

ServerPlayer *RoomThread::findHulaoPassNext(ServerPlayer *shenlvbu, QList<ServerPlayer *> league, int stage)
{
    ServerPlayer *current = room->getCurrent();
    if (stage == 1) {
        if (current == shenlvbu) {
            foreach (ServerPlayer *p, league) {
                if (p->isAlive() && !p->hasFlag("actioned"))
                    return p;
            }
            foreach (ServerPlayer *p, league) {
                if (p->isAlive())
                    return p;
            }
            Q_ASSERT(false);
            return league.first();
        } else {
            return shenlvbu;
        }
    } else {
        Q_ASSERT(stage == 2);
        return current->getNextAlive();
    }
}

void RoomThread::actionHulaoPass(ServerPlayer *shenlvbu, QList<ServerPlayer *> league, GameRule *game_rule, int stage)
{
    try {
        if (stage == 1) {
            forever{
                ServerPlayer *current = room->getCurrent();
                trigger(TurnStart, room, current);

                ServerPlayer *next = findHulaoPassNext(shenlvbu, league, 1);
                if (current != shenlvbu) {
                    if (current->isAlive() && !current->hasFlag("actioned"))
                        room->setPlayerFlag(current, "actioned");
                } else {
                    bool all_actioned = true;
                    foreach (ServerPlayer *player, league) {
                        if (player->isAlive() && !player->hasFlag("actioned")) {
                            all_actioned = false;
                            break;
                        }
                    }
                    if (all_actioned) {
                        foreach (ServerPlayer *player, league) {
                            if (player->hasFlag("actioned"))
                                room->setPlayerFlag(player, "-actioned");
                        }
                        foreach (ServerPlayer *player, league) {
                            if (player->isDead())
                                trigger(TurnStart, room, player);
                        }
                    }
                }

                room->setCurrent(next);
            }
        } else {
            Q_ASSERT(stage == 2);
            forever{
                ServerPlayer *current = room->getCurrent();
                trigger(TurnStart, room, current);

                ServerPlayer *next = findHulaoPassNext(shenlvbu, league, 2);

                if (current == shenlvbu) {
                    foreach (ServerPlayer *player, league) {
                        if (player->isDead())
                            trigger(TurnStart, room, player);
                    }
                }
                room->setCurrent(next);
            }
        }
    }catch (TriggerEvent triggerEvent) {
        if (triggerEvent == StageChange) {
            stage = 2;
            trigger(triggerEvent, room, NULL);
            foreach (ServerPlayer *player, room->getPlayers()) {
                if (player != shenlvbu) {
                    if (player->hasFlag("actioned"))
                        room->setPlayerFlag(player, "-actioned");

                    if (player->getPhase() != Player::NotActive) {
                        game_rule->trigger(EventPhaseEnd, room, player);
                        player->changePhase(player->getPhase(), Player::NotActive);
                    }
                }
            }

            room->setCurrent(shenlvbu);
            actionHulaoPass(shenlvbu, league, game_rule, 2);
        } else if (triggerEvent == TurnBroken) {
            _handleTurnBrokenHulaoPass(shenlvbu, league, game_rule, stage);
        } else
            throw triggerEvent;
    }
}

void RoomThread::_handleTurnBrokenHulaoPass(ServerPlayer *shenlvbu, QList<ServerPlayer *> league, GameRule *game_rule, int stage)
{
    try {
        ServerPlayer *player = room->getCurrent();
        trigger(TurnBroken, room, player);
        ServerPlayer *next = findHulaoPassNext(shenlvbu, league, stage);
        if (player->getPhase() != Player::NotActive) {
            game_rule->trigger(EventPhaseEnd, room, player);
            player->changePhase(player->getPhase(), Player::NotActive);
            if (player != shenlvbu && stage == 1)
                room->setPlayerFlag(player, "actioned");
        }
        room->setCurrent(next);
        actionHulaoPass(shenlvbu, league, game_rule, stage);
    }catch (TriggerEvent triggerEvent) {
        if (triggerEvent == TurnBroken)
            _handleTurnBrokenHulaoPass(shenlvbu, league, game_rule, stage);
        else
            throw triggerEvent;
    }
}

void RoomThread::actionNormal(GameRule *game_rule)
{
    try {
        forever{
            trigger(TurnStart, room, room->getCurrent());
            if (room->isFinished()) break;
            room->setCurrent(room->getCurrent()->getNextAlive());
        }
    }catch (TriggerEvent triggerEvent) {
        if (triggerEvent == TurnBroken)
            _handleTurnBrokenNormal(game_rule);
        else
            throw triggerEvent;
    }
}

void RoomThread::_handleTurnBrokenNormal(GameRule *game_rule)
{
    try {
        ServerPlayer *player = room->getCurrent();
        trigger(TurnBroken, room, player);
        ServerPlayer *next = player->getNextAlive();
        if (player->getPhase() != Player::NotActive) {
            game_rule->trigger(EventPhaseEnd, room, player);
            player->changePhase(player->getPhase(), Player::NotActive);
        }
        room->setCurrent(next);
        actionNormal(game_rule);
    }catch (TriggerEvent triggerEvent) {
        if (triggerEvent == TurnBroken)
            _handleTurnBrokenNormal(game_rule);
        else
            throw triggerEvent;
    }
}

void RoomThread::run()
{
    qsrand(QTime(0, 0, 0).secsTo(QTime::currentTime()));
    Sanguosha->registerRoom(room);
    GameRule *game_rule;
    if (room->getMode() == "04_1v3")
        game_rule = new HulaoPassMode(this);
    else
        game_rule = new GameRule(this);

    addTriggerSkill(game_rule);
    foreach(const TriggerSkill *triggerSkill, Sanguosha->getGlobalTriggerSkills())
        addTriggerSkill(triggerSkill);
    if (Config.EnableBasara) addTriggerSkill(new BasaraMode(this));

    if (room->getScenario() != NULL) {
        const ScenarioRule *rule = room->getScenario()->getRule();
        if (rule) addTriggerSkill(rule);
    }

    // start game
    try {
        QList<ServerPlayer *> warm, cool, first, second;
        if (room->getMode() == "06_3v3") {
            foreach (ServerPlayer *player, room->m_players) {
                switch (player->getRoleEnum()) {
                case Player::Lord: warm.prepend(player); break;
                case Player::Loyalist: warm.append(player); break;
                case Player::Renegade: cool.prepend(player); break;
                case Player::Rebel: cool.append(player); break;
                }
            }
            if (room->askForOrder(cool.first(), "cool") == "warm") {
                first = warm;
                second = cool;
            } else {
                first = cool;
                second = warm;
            }
        }
        constructTriggerTable();
        room->removeDerivativeCards();
        trigger(GameReady, (Room *)room, NULL);
        if (room->getMode() == "06_3v3") {
            run3v3(first, second, game_rule, first.first());
        } else if (room->getMode() == "04_1v3") {
            ServerPlayer *shenlvbu = room->getLord();
            QList<ServerPlayer *> league = room->getAlivePlayers();
            league.removeOne(shenlvbu);

            room->setCurrent(league.first());
            actionHulaoPass(shenlvbu, league, game_rule, 1);
        } else {
            if (room->getMode() == "02_1v1") {
				ServerPlayer *first = room->getAlivePlayers().first();
                if (first->getRole() != "renegade")
                    first = room->getAlivePlayers().at(1);
                ServerPlayer *second = first->getNext();
                trigger(Debut, (Room *)room, first);
                trigger(Debut, (Room *)room, second);
				room->setCurrent(first);
            }
            actionNormal(game_rule);
        }
    }catch (TriggerEvent triggerEvent) {
        if (triggerEvent == GameFinished) {
            Sanguosha->unregisterRoom();
            return;
        } else if (triggerEvent == TurnBroken || triggerEvent == StageChange) { // caused in Debut trigger
            ServerPlayer *first = room->getAlivePlayers().first();
            if (first->getRole() != "renegade")
                first = room->getAlivePlayers().at(1);
            room->setCurrent(first);
            actionNormal(game_rule);
        } else
            Q_ASSERT(false);
    }
}

const QList<EventTriplet> *RoomThread::getEventStack() const
{
    return &event_stack;
}

static bool CompareByPriority(TriggerSkill *a, TriggerSkill *b)
{
    int va = a->getDynamicPriority(), vb = b->getDynamicPriority();
	if (va != vb) return va > vb;
	return b->inherits("WeaponSkill") || b->inherits("ArmorSkill") || b->inherits("TreasureSkill") || b->inherits("GameRule");
}

/*static bool CompareByInt(int a, int b)
{
	return a > b;
}*/

bool RoomThread::trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *target, QVariant &data)
{
    // push it to event stack
    EventTriplet triplet(triggerEvent, room, target);
    event_stack.push_back(triplet);

    bool broken = false;
	QList<TriggerSkill *> triggered, &skills = skill_table[triggerEvent];
	QList<ServerPlayer *> players = room->getAllPlayers(true);
	foreach (TriggerSkill *skill, skills) {
		double priority = skill->getPriority(triggerEvent);
		int len = players.length();
		foreach (ServerPlayer *p, players) {
			if (p->hasSkill(skill->objectName())) {
				priority += (double)len/100;
				break;
			}
			len--;
		}
		skill->setDynamicPriority(priority);
	}
	qStableSort(skills.begin(), skills.end(), CompareByPriority);
    try {
        for (int i = 0; i < skills.length(); i++) {
			if (triggered.contains(skills[i])) continue;
			triggered << skills[i];
			if (skills[i]->triggerable(target, room, triggerEvent)) {
				if (skills[i]->getFrequency(target)==Skill::Wake&&!skills[i]->canWake(triggerEvent,target,data,room))
					continue;
				room->tryPause();
				broken = skills[i]->trigger(triggerEvent, room, target, data);/*
				if(triggerEvent!=SkillTriggered){
					QVariant skillName = skills[i]->objectName();
					trigger(SkillTriggered,room,target,skillName);
				}*/
				if (broken) break;
				i = 0;
            }
        }
		/*QList<int> prioritys;
        foreach (const TriggerSkill *skill, skill_table[triggerEvent]){
			int p = skill->getPriority(triggerEvent);
			if(prioritys.contains(p)) continue;
			prioritys << p;
		}
        QList<const TriggerSkill *> triggered;
        qStableSort(prioritys.begin(), prioritys.end(), CompareByInt);
        for (int i = 0; i < prioritys.length(); i++) {
			foreach (const TriggerSkill *skill, skill_table[triggerEvent]){
				if (triggered.contains(skill)||skill->getPriority(triggerEvent)<prioritys[i]) continue;
				if (skill->triggerable(target, room, triggerEvent)) {
					triggered << skill;
					if (skill->getFrequency(target)==Skill::Wake&&!skill->canWake(triggerEvent,target,data,room))
						continue;
					room->tryPause();
					broken = skill->trigger(triggerEvent, room, target, data);
					i = 0;
					break;
				}
			}
			if (broken) break;
		}*/
        if (target) target->getSmartAI()->filterEvent(triggerEvent, target, data);
		event_stack.pop_back();// pop event stack
    }catch (TriggerEvent throwed_event) {
        if (target) target->getSmartAI()->filterEvent(triggerEvent, target, data);
        event_stack.pop_back();// pop event stack
        throw throwed_event;
    }
    room->tryPause();
    return broken;
}

bool RoomThread::trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *target)
{
    QVariant data;
    //QVariant data = QVariant::fromValue(target);
    return trigger(triggerEvent, room, target, data);
}

void RoomThread::addTriggerSkill(const TriggerSkill *skill)
{
    if (!skill || skillSet.contains(skill)) return;
	QList<ServerPlayer *> players = room->getAllPlayers(true);
	TriggerSkill *mutable_skill = const_cast<TriggerSkill *>(skill);
    foreach (TriggerEvent event, skill->getTriggerEvents()) {
		if (skill_table[event].contains(mutable_skill)) break;
        skill_table[event] << mutable_skill;
        foreach (TriggerSkill *askill, skill_table[event]) {
            double len = players.length(), priority = askill->getPriority(event);
            foreach (ServerPlayer *p, players) {
                if (p->hasSkill(askill->objectName(),true)) {
                    priority += len / 100;
                    break;
                }
                len--;
            }
            askill->setDynamicPriority(priority);
        }
        qStableSort(skill_table[event].begin(), skill_table[event].end(), CompareByPriority);
    }
    skillSet << skill;
    if (skill->isVisible()) {
        foreach (const Skill *skill, Sanguosha->getRelatedSkills(skill->objectName())) {
            const TriggerSkill *trigger_skill = qobject_cast<const TriggerSkill *>(skill);
            if (trigger_skill) addTriggerSkill(trigger_skill);
        }
    }
}

void RoomThread::delay(long secs)
{
    if (secs == -1) secs = Config.AIDelay;
    //Q_ASSERT(secs >= 0);
    if (room->property("to_test").toString().isEmpty() && Config.AIDelay > 0)
        msleep(secs);
}