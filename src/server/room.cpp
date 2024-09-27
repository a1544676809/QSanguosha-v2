#include "room.h"
#include "engine.h"
#include "settings.h"
#include "standard.h"
#include "ai.h"
#include "scenario.h"
#include "gamerule.h"
#include "banpair.h"
#include "roomthread3v3.h"
#include "roomthreadxmode.h"
#include "roomthread1v1.h"
#include "server.h"
#include "generalselector.h"
#include "json.h"
//#include "structs.h"
#include "miniscenarios.h"
#include "lua.hpp"
#include "exppattern.h"
//#include "util.h"
#include "wrapped-card.h"
#include "roomthread.h"
#include "clientstruct.h"

#ifdef QSAN_UI_LIBRARY_AVAILABLE
#pragma message WARN("UI elements detected in server side!!!")
#endif

using namespace QSanProtocol;

Room::Room(QObject *parent, const QString &mode)
    : QThread(parent), mode(mode), current(NULL), pile1(Sanguosha->getRandomCards(true)),
    m_drawPile(&pile1), m_discardPile(&pile2),
	game_state(0), game_paused(false), lua(Sanguosha->getLuaState()),//CreateLuaState();
	thread(NULL),//game_started(false), game_finished(false),
    thread_3v3(NULL), thread_xmode(NULL), thread_1v1(NULL), _m_semRaceRequest(0), _m_semRoomMutex(1),
    _m_raceStarted(false), m_surrenderRequestReceived(false), _virtual(false), _m_roomState(false)
{
    static int s_global_room_id = 0;
    _m_Id = s_global_room_id++;
    _m_lastMovementId = 0;
    player_count = Sanguosha->getPlayerCount(mode);
    scenario = Sanguosha->getScenario(mode);

    initCallbacks();

    if (!DoLuaScript(lua, "lua/ai/smart-ai.lua"))//(!DoLuaScript(lua, "lua/sanguosha.lua") || !DoLuaScript(lua, "lua/ai/smart-ai.lua"))
        lua = NULL;

    connect(this,SIGNAL(signalSetProperty(ServerPlayer*,const char*,QVariant)),this, SLOT(slotSetProperty(ServerPlayer*,const char*,QVariant)),Qt::QueuedConnection);
}

Room::~Room()
{
    //lua_close(lua);
	if (thread != NULL)
		delete thread;
}

void Room::initCallbacks()
{
    // init request response pair
    m_requestResponsePair[S_COMMAND_PLAY_CARD] = S_COMMAND_RESPONSE_CARD;
    m_requestResponsePair[S_COMMAND_NULLIFICATION] = S_COMMAND_RESPONSE_CARD;
    m_requestResponsePair[S_COMMAND_SHOW_CARD] = S_COMMAND_RESPONSE_CARD;
    m_requestResponsePair[S_COMMAND_ASK_PEACH] = S_COMMAND_RESPONSE_CARD;
    m_requestResponsePair[S_COMMAND_PINDIAN] = S_COMMAND_RESPONSE_CARD;
    m_requestResponsePair[S_COMMAND_EXCHANGE_CARD] = S_COMMAND_DISCARD_CARD;
    m_requestResponsePair[S_COMMAND_CHOOSE_DIRECTION] = S_COMMAND_MULTIPLE_CHOICE;
    m_requestResponsePair[S_COMMAND_LUCK_CARD] = S_COMMAND_INVOKE_SKILL;

    // client request handlers
    m_callbacks[S_COMMAND_SURRENDER] = &Room::processRequestSurrender;
    m_callbacks[S_COMMAND_CHEAT] = &Room::processRequestCheat;

    // Client notifications
    m_callbacks[S_COMMAND_TOGGLE_READY] = &Room::toggleReadyCommand;
    m_callbacks[S_COMMAND_ADD_ROBOT] = &Room::addRobotCommand;

    m_callbacks[S_COMMAND_SPEAK] = &Room::speakCommand;
    m_callbacks[S_COMMAND_TRUST] = &Room::trustCommand;
    m_callbacks[S_COMMAND_PAUSE] = &Room::pauseCommand;

    //Client request
    m_callbacks[S_COMMAND_NETWORK_DELAY_TEST] = &Room::networkDelayTestCommand;
}

ServerPlayer *Room::getCurrent() const
{
    return current;
}

void Room::setCurrent(ServerPlayer *current)
{
    this->current = current;
}

int Room::alivePlayerCount() const
{
    return m_alivePlayers.count();
}

bool Room::notifyUpdateCard(ServerPlayer *player, int cardId, const Card *newCard)
{
    JsonArray val;
    //Q_ASSERT(newCard);
    val << cardId << newCard->getSuit() << newCard->getNumber() << newCard->getClassName()
		<< newCard->getSkillName() << newCard->objectName() << JsonUtils::toJsonArray(newCard->getFlags());
    return doNotify(player, S_COMMAND_UPDATE_CARD, val);
}

bool Room::broadcastUpdateCard(const QList<ServerPlayer *> &players, int cardId, const Card *newCard)
{
    foreach(ServerPlayer *player, players)
        notifyUpdateCard(player, cardId, newCard);
    return true;
}

bool Room::notifyResetCard(ServerPlayer *player, int cardId)
{
    return doNotify(player, S_COMMAND_UPDATE_CARD, cardId);
}

bool Room::broadcastResetCard(const QList<ServerPlayer *> &players, int cardId)
{
    foreach(ServerPlayer *player, players)
        notifyResetCard(player, cardId);
    return true;
}

QList<ServerPlayer *> Room::getPlayers() const
{
    return m_players;
}

QList<ServerPlayer *> Room::getAllPlayers(bool include_dead) const
{
    //QList<ServerPlayer *> count_players = m_players;
	
    if (!current) return m_players;

    int index = m_players.indexOf(current);
    if (index < 0) return m_players;

    QList<ServerPlayer *> all_players;

    for (int i = index; i < m_players.length(); i++) {
        if (include_dead || m_players[i]->isAlive())
            all_players << m_players[i];
    }
    for (int i = 0; i < index; i++) {
        if (include_dead || m_players[i]->isAlive())
            all_players << m_players[i];
    }/*

    if (current->getPhase() == Player::NotActive) {
        all_players.removeOne(current);
        all_players.append(current);
    }*/

    return all_players;
}

QList<ServerPlayer *> Room::getOtherPlayers(ServerPlayer *except, bool include_dead) const
{
    QList<ServerPlayer *> other_players = getAllPlayers(include_dead);	
    if (except) other_players.removeOne(except);
    return other_players;
}

QList<ServerPlayer *> Room::getAlivePlayers() const
{
    return m_alivePlayers;
}

void Room::output(const QString &message)
{
    emit room_message(message);
}

void Room::outputEventStack()
{
    QString msg = "End of Event Stack.";
    foreach(EventTriplet triplet, *thread->getEventStack())
        msg.prepend(triplet.toString());
    msg.prepend("Event Stack:\n");
    output(msg);
}

void Room::enterDying(ServerPlayer *player, DamageStruct *reason, HpLostStruct *hplost)
{
    setPlayerFlag(player, "Global_Dying");
    QStringList currentdying = getTag("CurrentDying").toStringList();
    currentdying << player->objectName();
    setTag("CurrentDying", currentdying);

    JsonArray arg;
    arg << QSanProtocol::S_GAME_EVENT_PLAYER_DYING << player->objectName();
    doBroadcastNotify(QSanProtocol::S_COMMAND_LOG_EVENT, arg);

    DyingStruct dying;
    dying.who = player;
    dying.damage = reason;
    dying.hplost = hplost;
    QVariant dying_data = QVariant::fromValue(dying);

    if (!(thread->trigger(EnterDying, this, player, dying_data) || player->isDead() || player->getHp() > 0)) {
        foreach(ServerPlayer *p, getAllPlayers()) {
            if (thread->trigger(Dying, this, p, dying_data) || player->getHp() > 0 || player->isDead())
                break;
        }
        if (player->isAlive()) {
            if (player->getHp() < 1){
                LogMessage log;
                log.type = "#AskForPeaches";
                log.from = player;
                log.to = getAllPlayers();
                log.arg = QString::number(1 - player->getHp());
                sendLog(log);
                foreach(ServerPlayer *saver, log.to) {
                    if (player->getHp() > 0 || player->isDead()) break;
                    QString cd = saver->property("currentdying").toString();
                    setPlayerProperty(saver, "currentdying", player->objectName());
                    thread->trigger(AskForPeaches, this, saver, dying_data);
                    setPlayerProperty(saver, "currentdying", cd);
                }
				notifyMoveFocus(player, S_COMMAND_ASK_PEACH);
            }
            thread->trigger(AskForPeachesDone, this, player, dying_data);
        }
    }
    setPlayerFlag(player, "-Global_Dying");

    currentdying = getTag("CurrentDying").toStringList();
    currentdying.removeOne(player->objectName());
    setTag("CurrentDying", currentdying);

    if (player->isAlive()) {
        JsonArray arg;
        arg << QSanProtocol::S_GAME_EVENT_PLAYER_QUITDYING << player->objectName();
        doBroadcastNotify(QSanProtocol::S_COMMAND_LOG_EVENT, arg);
    }
    thread->trigger(QuitDying, this, player, dying_data);
    setPlayerProperty(player, "MyDyingSaver", QStringList());
}

ServerPlayer *Room::getCurrentDyingPlayer() const
{
    QStringList currentdying = getTag("CurrentDying").toStringList();
    if (currentdying.isEmpty()) return NULL;
    foreach (ServerPlayer *p, m_alivePlayers) {
        if (p->objectName() == currentdying.last())
            return p;
    }
    return NULL;
}

ServerPlayer *Room::getCardUser(const Card *card) const
{
	CardUseStruct card_use = getTag("UseHistory"+card->toString()).value<CardUseStruct>();
    if (card_use.from) return card_use.from;
    return NULL;
}

void Room::revivePlayer(ServerPlayer *player, bool sendlog, bool throw_mark, bool visible_only)
{
    if (player->isAlive()) return;

    QVariant rev = player->property("Revived_Times").toInt();
    if (thread->trigger(Revive, this, player, rev)) return;

    int turn = player->getMark("Global_TurnCount"), turn2 = player->getMark("Global_TurnCount2");
    if (throw_mark) {
        player->throwAllMarks(visible_only);
        if(!visible_only) {
            setPlayerMark(player, "Global_TurnCount", turn);
            setPlayerMark(player, "Global_TurnCount2", turn2);
        }
    }
    player->setAlive(true);
    broadcastProperty(player, "alive");
    setEmotion(player, "revive");

    m_alivePlayers.clear();
    foreach (ServerPlayer *p, m_players) {
        if (p->isAlive()) m_alivePlayers << p;
    }

    for (int i = 0; i < m_alivePlayers.length(); i++) {
        m_alivePlayers.at(i)->setSeat(i + 1);
        broadcastProperty(m_alivePlayers.at(i), "seat");
    }

    doBroadcastNotify(S_COMMAND_REVIVE_PLAYER, QVariant(player->objectName()));
    updateStateItem();

    if (sendlog) {
        LogMessage log;
        log.type = "#Revive";
        log.from = player;
        sendLog(log);
    }
	turn = rev.toInt();
    rev = turn++;
    thread->trigger(Revived, this, player, rev);
	player->setProperty("Revived_Times",rev);
}

static bool CompareByRole(ServerPlayer *player1, ServerPlayer *player2)
{
    int role1 = player1->getRoleEnum();
    int role2 = player2->getRoleEnum();

    if (role1 != role2)
        return role1 < role2;
    return player1->isAlive();
}

void Room::updateStateItem()
{
    QString roles;
    QList<ServerPlayer *> players = m_players;
    qSort(players.begin(), players.end(), CompareByRole);
    foreach (ServerPlayer *p, players) {
        QChar c = "ZCFN"[p->getRoleEnum()];
        if (p->isDead()) c = c.toLower();
        roles.append(c);
    }

    doBroadcastNotify(S_COMMAND_UPDATE_STATE_ITEM, QVariant(roles));
}

void Room::killPlayer(ServerPlayer *victim, DamageStruct *reason, HpLostStruct *hplost)
{
    ServerPlayer *killer = reason ? reason->from : NULL;

    victim->setAlive(false);

    int n = m_alivePlayers.indexOf(victim)+1;
    for (int i = n; i < m_alivePlayers.length(); i++) {
        ServerPlayer *p = m_alivePlayers.at(i);
        p->setSeat(p->getSeat() - 1);
        broadcastProperty(p, "seat");
    }

    m_alivePlayers.removeOne(victim);

    DeathStruct death;
    death.who = victim;
    death.damage = reason;
    death.hplost = hplost;
    QVariant data = QVariant::fromValue(death);
	if(thread->trigger(BeforeGameOverJudge, this, victim, data))
		return;

    updateStateItem();

    LogMessage log;
    log.type = killer ? (killer == victim ? "#Suicide" : "#Murder") : "#Contingency";
    log.to << victim;
    log.arg = Config.EnableHegemony ? victim->getKingdom() : victim->getRole();
    log.from = killer;
    sendLog(log);

    broadcastProperty(victim, "alive");
    broadcastProperty(victim, "role");

    doBroadcastNotify(S_COMMAND_KILL_PLAYER, QVariant(victim->objectName()));

    thread->trigger(GameOverJudge, this, victim, data);

    if (victim->isAlive()) return;

	setEmotion(victim, "death");
    foreach(ServerPlayer *p, getAllPlayers(true))
        if (p->isAlive() || p == victim)
            thread->trigger(Death, this, p, data);

    if (victim->isAlive()) return;

    victim->detachAllSkills();

    try {
        thread->trigger(BuryVictim, this, victim, data);
    } catch (TriggerEvent triggerEvent) {
        if (triggerEvent == TurnBroken || triggerEvent == StageChange)
            victim->setMark("wujieNoRewardAndPunish-Keep", 0);
    }
	victim->setMark("wujieNoRewardAndPunish-Keep", 0);

    QString death_reason = QString();
    death = data.value<DeathStruct>();
    if (death.damage) {
        if (death.damage->card) {
            if (death.damage->card->isKindOf("SkillCard"))
                death_reason = death.damage->card->getSkillName();
            else
                death_reason = death.damage->card->objectName();
        } else
            death_reason = death.damage->reason;
    }
    setPlayerProperty(victim, "My_Death_Reason", death_reason);

    if (!victim->isAlive() && Config.EnableAI) {
        bool expose_roles = true;
        foreach (ServerPlayer *player, m_alivePlayers) {
            if (!player->isOffline()) expose_roles = false;
			if (victim->getState() != "robot")
				notifyProperty(victim, player, "role");
        }

        if (expose_roles) {
            foreach (ServerPlayer *player, m_alivePlayers) {
                if (Config.EnableHegemony) {
                    QString role = player->getKingdom();
                    if (role == "god")
                        role = Sanguosha->getGeneral(player->property("basara_generals").toString().split("+").at(0))->getKingdom();
                    role = BasaraMode::getMappedRole(role);
                    broadcastProperty(player, "role", role);
                }
            }

            static QStringList continue_list;
            if (continue_list.isEmpty())
                continue_list << "02_1v1" << "04_1v3" << "06_XMode";
            if (continue_list.contains(Config.GameMode))
                return;

            if (Config.AlterAIDelayAD)
                Config.AIDelay = Config.AIDelayAD;
            if (victim->isOnline() && Config.SurrenderAtDeath && mode != "02_1v1"
				&& mode != "06_XMode" && askForSkillInvoke(victim, "surrender", "yes"))
                makeSurrender(victim);
        }
    }
}

void Room::judge(JudgeStruct &judge_struct)
{
    //Q_ASSERT(judge_struct.who != NULL);
    QVariant data = QVariant::fromValue(&judge_struct);
    thread->trigger(StartJudge, this, judge_struct.who, data);
    foreach (ServerPlayer *player, getAllPlayers()) {
        if (thread->trigger(AskForRetrial, this, player, data))
            break;
    }
	if(thread->trigger(FinishRetrial, this, judge_struct.who, data)){
		if(getCardPlace(judge_struct.card->getEffectiveId())==Player::PlaceJudge){
			CardMoveReason reason(CardMoveReason::S_REASON_NATURAL_ENTER, judge_struct.who->objectName(),"judge",QString());
			moveCardTo(judge_struct.card,NULL,Player::DiscardPile,reason,true);
		}
		judge_struct.card = NULL;
		judge(judge_struct);//终止判定后的再判
	}else
		thread->trigger(FinishJudge, this, judge_struct.who, data);
}

void Room::sendJudgeResult(const JudgeStruct *judge)
{
    JsonArray arg;
    arg << QSanProtocol::S_GAME_EVENT_JUDGE_RESULT << judge->card->getEffectiveId()
		<< judge->isEffected() << judge->who->objectName() << judge->reason;
    doBroadcastNotify(QSanProtocol::S_COMMAND_LOG_EVENT, arg);
}

QList<int> Room::getNCards(int n, bool update_pile_number, bool isTop)
{
    QList<int> card_ids;
    for (int i = 0; i < n; i++)
        card_ids << drawCard(isTop);

    if (update_pile_number)
        doBroadcastNotify(S_COMMAND_UPDATE_PILE, QVariant(m_drawPile->length()));

    return card_ids;
}

QStringList Room::aliveRoles(ServerPlayer *except) const
{
    QStringList roles;
    foreach (ServerPlayer *p, m_players) {
        if (p != except && (p->isAlive() || p->property("RestPlayer").toBool()))
            roles << p->getRole();
    }
    return roles;
}

void Room::gameOver(const QString &winner)
{
    QVariant data = winner;
    thread->trigger(GameOver, this, getAlivePlayers().first(), data);

    QStringList all_roles;
    foreach (ServerPlayer *player, m_players) {
        all_roles << player->getRole();
		QStringList handcards;
		foreach(const Card*h, player->getHandcards())
			handcards << h->getLogName();
		setPlayerProperty(player, "last_handcards", handcards.join(", ").toUtf8().toBase64());
    }

    game_state = -1;

    emit game_over(winner);

    if (mode.contains("_mini_")) {
        QStringList winners = winner.split("+");
        foreach (ServerPlayer *sp, m_players) {
            if (sp->getState() != "robot" && (winners.contains(sp->getRole())
                || winners.contains(sp->objectName()))) {
				QString id = Config.GameMode;
				id.replace("_mini_", QString());
				int current = id.toInt();
				if (current < Sanguosha->getMiniSceneCounts()) {
					int stage = Config.value("MiniSceneStage", 1).toInt();
					if (current + 1 > stage) Config.setValue("MiniSceneStage", current + 1);
					id = QString(MiniScene::S_KEY_MINISCENE).arg(QString::number(current + 1));
					Config.setValue("GameMode", id);
					Config.GameMode = id;
				}
                break;
            }
        }
    }
    Config.AIDelay = Config.OriginAIDelay;

	QString name = getTag("NextGameMode").toString();
    if (!name.isEmpty()) {
        Config.GameMode = name;
        Config.setValue("GameMode", name);
        removeTag("NextGameMode");
    }
	data = getTag("NextGameSecondGeneral");
    if (!data.isNull()) {
        Config.Enable2ndGeneral = data.toBool();
        Config.setValue("Enable2ndGeneral", data.toBool());
        removeTag("NextGameSecondGeneral");
    }

    JsonArray arg;
    arg << winner << JsonUtils::toJsonArray(all_roles);
    doBroadcastNotify(S_COMMAND_GAME_OVER, arg);
    throw GameFinished;
}

void Room::slashEffect(const SlashEffectStruct &effect)
{
    QVariant data = QVariant::fromValue(effect);
    if (thread->trigger(SlashEffected, this, effect.to, data)) {
        if (!effect.to->hasFlag("Global_NonSkillNullify"))
            setEmotion(effect.to, "skill_nullify");
        else
            effect.to->setFlags("-Global_NonSkillNullify");
        if (effect.slash)
            effect.to->removeQinggangTag(effect.slash);
    }
}

void Room::slashResult(const SlashEffectStruct &effect, const Card *jink)
{
    SlashEffectStruct result_effect = effect;
    result_effect.jink = jink;
    QVariant data = QVariant::fromValue(result_effect);

    if (effect.slash && effect.from && effect.to)
        setCardFlag(effect.slash, QString("-NonSkillNullify_%1").arg(effect.to->objectName()));

    if (jink == NULL) {
        if (effect.to->isAlive())
            thread->trigger(SlashHit, this, effect.from, data);
    } else {
        if (effect.to->isAlive()) {
            if (jink->getSkillName() != "eight_diagram")
                setEmotion(effect.to, "jink");
        }
        if (effect.slash) {
            effect.to->removeQinggangTag(effect.slash);
            if (effect.from && effect.to)
                setCardFlag(effect.slash, QString("NonSkillNullify_%1").arg(effect.to->objectName()));
        }
        thread->trigger(SlashMissed, this, effect.from, data);
    }
}

void Room::attachSkillToPlayer(ServerPlayer *player, const QString &skill_name)
{
    player->acquireSkill(skill_name);
    doNotify(player, S_COMMAND_ATTACH_SKILL, QVariant(skill_name));
}

void Room::detachSkillFromPlayer(ServerPlayer *player, const QString &skill_name, bool is_equip, bool acquire_only, bool event_and_log)
{
    if (player->hasSkill(skill_name, true)){
		if (player->getAcquiredSkills().contains(skill_name)) player->detachSkill(skill_name);
		else if (!acquire_only) player->loseSkill(skill_name);
		else return;

		const Skill *skill = Sanguosha->getSkill(skill_name);
		if(skill){
			if (skill->isVisible()) {
				JsonArray args;
				args << QSanProtocol::S_GAME_EVENT_DETACH_SKILL << player->objectName() << skill_name;
				doBroadcastNotify(QSanProtocol::S_COMMAND_LOG_EVENT, args);
				if (!is_equip && event_and_log) {
					LogMessage log;
					log.type = "#LoseSkill";
					log.from = player;
					log.arg = skill_name;
					sendLog(log);
					QVariant data = skill_name;
					thread->trigger(EventLoseSkill, this, player, data);
				}
				foreach (const Skill *rs, Sanguosha->getRelatedSkills(skill_name))
					if (rs->isVisible()) detachSkillFromPlayer(player, rs->objectName());
			}
			if (skill->inherits("ViewAsEquipSkill")) {
				const ViewAsEquipSkill *vaes = Sanguosha->getViewAsEquipSkill(skill_name);
				foreach (QString equip_name, vaes->viewAsEquip(player).split(",")) {
					const ViewAsSkill *vsSkill = Sanguosha->getViewAsSkill(equip_name);
					if (vsSkill&&skill_name!=equip_name)
						detachSkillFromPlayer(player,equip_name,true);
				}
			}
		}
	}
}

void Room::handleAcquireDetachSkills(ServerPlayer *player, const QStringList &skill_names, bool acquire_only, bool getmark, bool event_and_log)
{
    QStringList triggerList;
    QList<TriggerEvent> events;
    foreach (QString skill_name, skill_names) {
        if (skill_name.startsWith("-")) {
            skill_name = skill_name.mid(1);
            if (player->hasSkill(skill_name, true)){
				if (player->getAcquiredSkills().contains(skill_name)) player->detachSkill(skill_name);
				else if(!acquire_only) player->loseSkill(skill_name);
				else continue;
				
				const Skill *skill = Sanguosha->getSkill(skill_name);
				if(skill){
					if (skill->isVisible()) {
						JsonArray args;
						args << QSanProtocol::S_GAME_EVENT_DETACH_SKILL << player->objectName() << skill_name;
						doBroadcastNotify(QSanProtocol::S_COMMAND_LOG_EVENT, args);
						if (event_and_log) {
							LogMessage log;
							log.type = "#LoseSkill";
							log.from = player;
							log.arg = skill_name;
							sendLog(log);
							triggerList << skill_name;
							events << EventLoseSkill;
						}
						foreach (const Skill *rs, Sanguosha->getRelatedSkills(skill_name))
							if (rs->isVisible()) detachSkillFromPlayer(player, rs->objectName());
					}
					if (skill->inherits("ViewAsEquipSkill")) {
						const ViewAsEquipSkill *vaes = Sanguosha->getViewAsEquipSkill(skill->objectName());
						foreach (QString equip_name, vaes->viewAsEquip(player).split(",")) {
							const ViewAsSkill *vsSkill = Sanguosha->getViewAsSkill(equip_name);
							if (vsSkill) detachSkillFromPlayer(player,equip_name,true);
						}
					}
				}
			}
        } else {
            if (player->hasSkill(skill_name, true)) continue;
            player->acquireSkill(skill_name);
            const Skill *skill = Sanguosha->getSkill(skill_name);
			if(skill){
				if (skill->inherits("TriggerSkill"))
					thread->addTriggerSkill(qobject_cast<const TriggerSkill *>(skill));

				if (skill->inherits("ViewAsEquipSkill")) {
					const ViewAsEquipSkill *vaes = Sanguosha->getViewAsEquipSkill(skill_name);
					foreach (QString equip_name, vaes->viewAsEquip(player).split(",")) {
						const ViewAsSkill *vsSkill = Sanguosha->getViewAsSkill(equip_name);
						if (vsSkill) attachSkillToPlayer(player,equip_name);
					}
				}
				if (getmark && !skill->getLimitMark().isEmpty())
					setPlayerMark(player, skill->getLimitMark(), 1);
				if (skill->isVisible()) {
					JsonArray args;
					args << QSanProtocol::S_GAME_EVENT_ACQUIRE_SKILL << player->objectName() << skill_name;
					doBroadcastNotify(QSanProtocol::S_COMMAND_LOG_EVENT, args);
					if (event_and_log) {
						LogMessage log;
						log.type = "#AcquireSkill";
						log.from = player;
						log.arg = skill_name;
						sendLog(log);
						triggerList << skill_name;
						events << EventAcquireSkill;
					}
					foreach (const Skill *rs, Sanguosha->getRelatedSkills(skill_name))
						acquireSkill(player, rs);
				}
            }
        }
    }
    for (int i = 0; i < triggerList.length(); i++) {
        QVariant data = triggerList.at(i);
        thread->trigger(events.at(i), this, player, data);
    }
}

void Room::handleAcquireDetachSkills(ServerPlayer *player, const QString &skill_names, bool acquire_only, bool getmark, bool event_and_log)
{
    handleAcquireDetachSkills(player, skill_names.split("|"), acquire_only, getmark, event_and_log);
}

void Room::acquireOneTurnSkills(ServerPlayer *player,const QString &skill_name, const QStringList &skill_names)
{
    QStringList get,skilllist = player->property("OneTurnSkill").toStringList();
    QString st = "OneTurnSkill_" + skill_name;

    if (skilllist.contains(skill_name)) {
        QStringList list = player->property(st.toStdString().c_str()).toStringList();
        foreach (QString str, skill_names) {
            if (list.contains(str)||player->hasSkill(str, true)) continue;
            list << str;
            get << str;
        }
        if (!get.isEmpty()) {
            setPlayerProperty(player, st.toStdString().c_str(), list);
            handleAcquireDetachSkills(player, get);
        }
    } else {
        skilllist << skill_name;
        setPlayerProperty(player, "OneTurnSkill", skilllist);
        foreach (QString str, skill_names) {
            if (player->hasSkill(str, true)) continue;
            get << str;
        }
        if (!get.isEmpty()) {
            setPlayerProperty(player, st.toStdString().c_str(), get);
            handleAcquireDetachSkills(player, get);
        }
    }
}

void Room::acquireOneTurnSkills(ServerPlayer *player, const QString &skill_name, const QString &skill_names)
{
    acquireOneTurnSkills(player, skill_name, skill_names.split("|"));
}

void Room::acquireNextTurnSkills(ServerPlayer *player,const QString &skill_name, const QStringList &skill_names)
{
    QStringList get, skilllist = player->property("NextTurnSkill").toStringList();
    QString st = "NextTurnSkill_" + skill_name;

    if (skilllist.contains(skill_name)) {
        QStringList list = player->property(st.toStdString().c_str()).toStringList();
        foreach (QString str, skill_names) {
            if (list.contains(str) || !Sanguosha->getSkill(str)) continue;
            if (player->hasSkill(str, true)) continue;
            list << str;
            get << str;
        }
        if (!get.isEmpty()) {
            setPlayerProperty(player, st.toStdString().c_str(), list);
            handleAcquireDetachSkills(player, get);
        }
    } else {
        skilllist << skill_name;
        setPlayerProperty(player, "NextTurnSkill", skilllist);
        foreach (QString str, skill_names) {
            if (!Sanguosha->getSkill(str) || player->hasSkill(str, true)) continue;
            get << str;
        }
        if (!get.isEmpty()) {
            setPlayerProperty(player, st.toStdString().c_str(), get);
            handleAcquireDetachSkills(player, get);
        }
    }
}

void Room::acquireNextTurnSkills(ServerPlayer *player, const QString &skill_name, const QString &skill_names)
{
    acquireNextTurnSkills(player, skill_name, skill_names.split("|"));
}

bool Room::doRequest(ServerPlayer *player, QSanProtocol::CommandType command, const QVariant &arg, bool wait)
{
    time_t timeOut = ServerInfo.getCommandTimeout(command, S_SERVER_INSTANCE);
    return doRequest(player, command, arg, timeOut, wait);
}

bool Room::doRequest(ServerPlayer *player, QSanProtocol::CommandType command, const QVariant &arg, time_t timeOut, bool wait)
{
    Packet packet(S_SRC_ROOM | S_TYPE_REQUEST | S_DEST_CLIENT, command);
    packet.setMessageBody(arg);
	ServerPlayer *onsole_owner = player->getOnsoleOwner();
    onsole_owner->acquireLock(ServerPlayer::SEMA_MUTEX);
    onsole_owner->m_isClientResponseReady = false;
    onsole_owner->drainLock(ServerPlayer::SEMA_COMMAND_INTERACTIVE);
    onsole_owner->setClientReply(QVariant());
    onsole_owner->setClientReplyString(QString());
    onsole_owner->m_isWaitingReply = true;
    onsole_owner->m_expectedReplySerial = packet.globalSerial;
    if (m_requestResponsePair.contains(command))
        onsole_owner->m_expectedReplyCommand = m_requestResponsePair[command];
    else
        onsole_owner->m_expectedReplyCommand = command;

    onsole_owner->invoke(&packet);
    onsole_owner->releaseLock(ServerPlayer::SEMA_MUTEX);

    return !wait || getResult(onsole_owner, timeOut);
}

bool Room::doBroadcastRequest(QList<ServerPlayer *> &players, QSanProtocol::CommandType command)
{
    time_t timeOut = ServerInfo.getCommandTimeout(command, S_SERVER_INSTANCE);
    return doBroadcastRequest(players, command, timeOut);
}

bool Room::doBroadcastRequest(QList<ServerPlayer *> &players, QSanProtocol::CommandType command, time_t timeOut)
{
    foreach(ServerPlayer *player, players)
        doRequest(player, command, player->m_commandArgs, timeOut, false);
    QTime timer;
    timer.start();
    time_t remainTime = timeOut;
    foreach (ServerPlayer *player, players) {
        remainTime = timeOut - timer.elapsed();
        if (remainTime < 0) remainTime = 0;
        getResult(player, remainTime);
    }
    return true;
}

ServerPlayer *Room::doBroadcastRaceRequest(QList<ServerPlayer *> &players, QSanProtocol::CommandType command,
    time_t timeOut, ResponseVerifyFunction validateFunc, void *funcArg)
{
    _m_semRoomMutex.acquire();
    _m_raceStarted = true;
    _m_raceWinner = NULL;
    while (_m_semRaceRequest.tryAcquire(1)) {
    } //drain lock
    _m_semRoomMutex.release();
    Countdown countdown;
    countdown.max = timeOut;
    countdown.type = Countdown::S_COUNTDOWN_USE_SPECIFIED;
    if (command == S_COMMAND_NULLIFICATION)
        notifyMoveFocus(getAllPlayers(), command, countdown);
    else
        notifyMoveFocus(players, command, countdown);
    foreach(ServerPlayer *player, players)
        doRequest(player, command, player->m_commandArgs, timeOut, false);

    return getRaceResult(players, command, timeOut, validateFunc, funcArg);
}

ServerPlayer *Room::getRaceResult(QList<ServerPlayer *> &players, QSanProtocol::CommandType, time_t timeOut,
    ResponseVerifyFunction validateFunc, void *funcArg)
{
    QTime timer;
    timer.start();
    bool validResult = false;
    for (int i = 0; i < players.size(); i++) {
        time_t timeRemain = timeOut - timer.elapsed();
        if (timeRemain < 0) timeRemain = 0;
        bool tryAcquireResult = true;
        if (Config.OperationNoLimit) _m_semRaceRequest.acquire();
        else tryAcquireResult = _m_semRaceRequest.tryAcquire(1, timeRemain);

        if (!tryAcquireResult)
            _m_semRoomMutex.tryAcquire(1);
        // So that processResponse cannot update raceWinner when we are reading it.

        if (_m_raceWinner == NULL) {
            _m_semRoomMutex.release();
            continue;
        }

        if (validateFunc == NULL || (_m_raceWinner->m_isClientResponseReady
            && (this->*validateFunc)(_m_raceWinner, _m_raceWinner->getClientReply(), funcArg))) {
            validResult = true;
            break;
        } else {
            // Don't give this player any more chance for this race
            _m_raceWinner->m_isWaitingReply = false;
            _m_raceWinner = NULL;
            _m_semRoomMutex.release();
        }
    }

    if (!validResult) _m_semRoomMutex.acquire();
    _m_raceStarted = false;
    foreach (ServerPlayer *player, players) {
        player->acquireLock(ServerPlayer::SEMA_MUTEX);
        player->m_expectedReplyCommand = S_COMMAND_UNKNOWN;
        player->m_isWaitingReply = false;
        player->m_expectedReplySerial = -1;
        player->releaseLock(ServerPlayer::SEMA_MUTEX);
    }
    _m_semRoomMutex.release();
    return _m_raceWinner;
}

bool Room::doNotify(ServerPlayer *player, QSanProtocol::CommandType command, const QVariant &arg)
{
    Packet packet(S_SRC_ROOM | S_TYPE_NOTIFICATION | S_DEST_CLIENT, command);
    packet.setMessageBody(arg);
    player->invoke(&packet);
    return true;
}

bool Room::doBroadcastNotify(const QList<ServerPlayer *> &players, QSanProtocol::CommandType command, const QVariant &arg)
{
    foreach(ServerPlayer *player, players)
        doNotify(player, command, arg);
    return true;
}

bool Room::doBroadcastNotify(QSanProtocol::CommandType command, const QVariant &arg)
{
    return doBroadcastNotify(m_players, command, arg);
}

// the following functions for Lua
bool Room::doNotify(ServerPlayer *player, int command, const char *arg)
{
    Packet packet(S_SRC_ROOM | S_TYPE_NOTIFICATION | S_DEST_CLIENT, (QSanProtocol::CommandType)command);
    JsonDocument doc = JsonDocument::fromJson(arg);
    if (doc.isValid()) {
        packet.setMessageBody(doc.toVariant());
        player->invoke(&packet);
    } else
        output(QString("Fail to parse the Json Value %1").arg(arg));
    return true;
}

bool Room::doBroadcastNotify(const QList<ServerPlayer *> &players, int command, const char *arg)
{
    foreach(ServerPlayer *player, players)
        doNotify(player, command, arg);
    return true;
}

bool Room::doBroadcastNotify(int command, const char *arg)
{
    return doBroadcastNotify(m_players, command, arg);
}

bool Room::doNotify(ServerPlayer *player, int command, const QVariant &arg)
{
    Packet packet(S_SRC_ROOM | S_TYPE_NOTIFICATION | S_DEST_CLIENT, (QSanProtocol::CommandType)command);
    packet.setMessageBody(arg);
    player->invoke(&packet);
    return true;
}

bool Room::doBroadcastNotify(const QList<ServerPlayer *> &players, int command, const QVariant &arg)
{
    foreach(ServerPlayer *player, players)
        doNotify(player, command, arg);
    return true;
}

bool Room::doBroadcastNotify(int command, const QVariant &arg)
{
    return doBroadcastNotify(m_players, command, arg);
}

// end for Lua

void Room::broadcastInvoke(const char *method, const QString &arg, ServerPlayer *except)
{
    broadcast(QString("%1 %2").arg(method).arg(arg), except);
}

void Room::broadcastInvoke(const QSanProtocol::AbstractPacket *packet, ServerPlayer *except)
{
    broadcast(packet->toString(), except);
}

bool Room::getResult(ServerPlayer *player, time_t timeOut)
{
    //Q_ASSERT(player->m_isWaitingReply);
    bool validResult = false;
    player->acquireLock(ServerPlayer::SEMA_MUTEX);

    if (player->isOnline()) {
        player->releaseLock(ServerPlayer::SEMA_MUTEX);

        if (Config.OperationNoLimit)
            player->acquireLock(ServerPlayer::SEMA_COMMAND_INTERACTIVE);
        else
            player->tryAcquireLock(ServerPlayer::SEMA_COMMAND_INTERACTIVE, timeOut);

        // Note that we rely on processResponse to filter out all unrelevant packet.
        // By the time the lock is released, m_clientResponse must be the right message
        // assuming the client side is not tampered.

        // Also note that lock can be released when a player switch to trust or offline status.
        // It is ensured by trustCommand and reportDisconnection that the player reports these status
        // is the player waiting the lock. In these cases, the serial number and command type doesn't matter.
        player->acquireLock(ServerPlayer::SEMA_MUTEX);
        validResult = player->m_isClientResponseReady;
    }
    player->m_expectedReplyCommand = S_COMMAND_UNKNOWN;
    player->m_isWaitingReply = false;
    player->m_expectedReplySerial = -1;
    player->releaseLock(ServerPlayer::SEMA_MUTEX);
    return validResult&&!player->getClientReply().isNull();
}

bool Room::notifyMoveFocus(ServerPlayer *player)
{
    QList<ServerPlayer *> players;
    players.append(player);
    Countdown countdown;
    countdown.type = Countdown::S_COUNTDOWN_NO_LIMIT;
    return notifyMoveFocus(players, S_COMMAND_MOVE_FOCUS, countdown);
}

bool Room::notifyMoveFocus(ServerPlayer *player, CommandType command)
{
    QList<ServerPlayer *> players;
    players.append(player);
    Countdown countdown;
    countdown.max = ServerInfo.getCommandTimeout(command, S_CLIENT_INSTANCE);
    countdown.type = Countdown::S_COUNTDOWN_USE_SPECIFIED;
    return notifyMoveFocus(players, S_COMMAND_MOVE_FOCUS, countdown);
}

bool Room::notifyMoveFocus(const QList<ServerPlayer *> &players, CommandType command, Countdown countdown)
{
	JsonArray arg, arg1;
    foreach (ServerPlayer *p, players) {
		if (p->hasFlag("ignoreFocus"))
			p->setFlags("-ignoreFocus");
		else arg1 << p->objectName();
	}
    arg << QVariant(arg1) << command << countdown.toVariant();
    return doBroadcastNotify(S_COMMAND_MOVE_FOCUS, arg);
}

bool Room::askForSkillInvoke(ServerPlayer *player, const QString &skill_name, const QVariant &data, bool notify)
{
    QVariant skill_data = skill_name;
    thread->trigger(InvokeSkill, this, player, skill_data);

    tryPause();
    notifyMoveFocus(player, S_COMMAND_INVOKE_SKILL);

    bool invoked = false;
    AI *ai = player->getAI();
    if (ai) {
		QElapsedTimer timer;
		timer.start();
        invoked = ai->askForSkillInvoke(skill_name, data);
		if (Config.AIDelay-timer.elapsed()>0)
			thread->delay(Config.AIDelay-timer.elapsed());
    } else {
        JsonArray skillCommand;
        if (data.type() == QVariant::String)
            skillCommand << skill_name << data.toString();
        else {
            QString data_str;
            ServerPlayer *p = data.value<ServerPlayer *>();
            if (p != NULL) data_str = "playerdata:" + p->objectName();
            skillCommand << skill_name << data_str;
        }
        if (doRequest(player, S_COMMAND_INVOKE_SKILL, skillCommand, true)) {
            skill_data = player->getClientReply();
            if (skill_data.canConvert(QVariant::Bool))
                invoked = skill_data.toBool();
        }else{
			ai = player->getAI();
			if(ai) invoked = ai->askForSkillInvoke(skill_name, data);
		}
    }

    if (invoked && notify) {
        JsonArray msg;
        msg << skill_name << player->objectName();
        doBroadcastNotify(S_COMMAND_INVOKE_SKILL, msg);
        notifySkillInvoked(player, skill_name);
    }
    QString decision = QString("skillInvoke:" + skill_name);
    ServerPlayer *p = data.value<ServerPlayer *>();
    if (p != NULL) decision = decision + ":" + p->objectName();
	skill_data = decision + ":" + (invoked ? "yes" : "no");
    thread->trigger(ChoiceMade, this, player, skill_data);
    return invoked;
}

QString Room::askForChoice(ServerPlayer *player, const QString &skill_name, const QString &choices, const QVariant &data,
                           const QString &except_choices, const QString &tip)
{
    tryPause();
    notifyMoveFocus(player, S_COMMAND_MULTIPLE_CHOICE);

    QStringList validChoices = choices.split("+");
    //Q_ASSERT(!validChoices.isEmpty());

    QString answer = validChoices.first();
    if (validChoices.size() > 1){
		AI *ai = player->getAI();
        if (ai) {
			QElapsedTimer timer;
			timer.start();
            answer = ai->askForChoice(skill_name, choices, data);
			if (Config.AIDelay-timer.elapsed()>0)
				thread->delay(Config.AIDelay-timer.elapsed());
        } else {
			answer = "cancel";
			if (doRequest(player, S_COMMAND_MULTIPLE_CHOICE, JsonArray() << skill_name << choices << except_choices << tip, true)){
				QVariant clientReply = player->getClientReply();
				if (clientReply.canConvert(QVariant::String))
					answer = clientReply.toString();
			}else{
				ai = player->getAI();
				if(ai) answer = ai->askForChoice(skill_name, choices, data);
			}
        }
		if (!validChoices.contains(answer))
			answer = validChoices.at(qrand() % validChoices.length());
    }
    QVariant decisionData = "skillChoice:" + skill_name + ":" + answer;
    thread->trigger(ChoiceMade, this, player, decisionData);
    return answer;
}

void Room::obtainCard(ServerPlayer *target, const Card *card, const CardMoveReason &reason, bool unhide)
{
    moveCardTo(card, target, Player::PlaceHand, reason, unhide);
}

void Room::obtainCard(ServerPlayer *target, const Card *card, bool unhide)
{
    obtainCard(target, card, QString(),unhide);
}

void Room::obtainCard(ServerPlayer *target, int card_id, bool unhide)
{
    obtainCard(target, Sanguosha->getCard(card_id), unhide);
}

void Room::obtainCard(ServerPlayer *target, const Card *card, const QString &skill_name, bool unhide)
{
    CardMoveReason reason(CardMoveReason::S_REASON_GOTBACK, target->objectName());
	ServerPlayer *from = getCardOwner(card->getEffectiveId());
	if(from){
		reason.m_reason = CardMoveReason::S_REASON_EXTRACTION;
		reason.m_targetId = from->objectName();
	}
	reason.m_skillName = skill_name;
	reason.m_extraData = QVariant::fromValue(card);
    obtainCard(target, card, reason, unhide);
}

void Room::obtainCard(ServerPlayer *target, int card_id, const QString &skill_name, bool unhide)
{
    obtainCard(target, Sanguosha->getCard(card_id), skill_name, unhide);
}

bool Room::useNullified(const Card *use_card)
{
	CardUseStruct card_use = getTag("UseHistory"+use_card->toString()).value<CardUseStruct>();
    return card_use.nullified_list.contains("_ALL_TARGETS");
}

const Card *Room::isCanceled(const CardEffectStruct &effect)
{
    if (effect.offset_num<1||effect.no_offset||effect.no_respond) return NULL;
	if (effect.card->isKindOf("TrickCard")&&effect.card->isCancelable(effect)) {
		setTag("TrickEffectData", QVariant::fromValue(effect));
		return askForNullification(effect.card, effect.from, effect.to, true);
	}else if (effect.card->isKindOf("Slash")){
		if (effect.offset_num==1) {
			const Card *jink = askForUseCard(effect.to,"jink","slash-jink:"+effect.from->objectName(),-1,Card::MethodUse,true,effect.from,effect.card);
            if (jink&&!useNullified(jink))
				return jink;
		} else {
            //Card *jinks = Sanguosha->cloneCard("jink");
			//jinks->deleteLater();
            for (int i=effect.offset_num;i>0;i--) {
                QString prompt = QString("@multi-jink%1:%2::%3").arg(i==effect.offset_num?"-start":"").arg(effect.from->objectName()).arg(i);
				const Card *jink = askForUseCard(effect.to,"jink",prompt,-1,Card::MethodUse,true,effect.from,effect.card);
                if (jink&&!useNullified(jink)) {
					//jinks->addSubcard(jink);
					if (i==1) return jink;
				}else break;
            }
        }
	}
	return NULL;
}

bool Room::verifyNullificationResponse(ServerPlayer *, const QVariant &response, void *)
{
    if (response.canConvert<JsonArray>()) {
        JsonArray responseArray = response.value<JsonArray>();
        if (JsonUtils::isString(responseArray[0]))
            return Card::Parse(responseArray[0].toString())!=NULL;
    }
    return false;
}

const Card *Room::askForNullification(const Card *trick, ServerPlayer *from, ServerPlayer *to, bool positive)
{
    _NullificationAiHelper aiHelper;
    aiHelper.m_from = from;
    aiHelper.m_to = to;
    aiHelper.m_trick = trick;
    return _askForNullification(trick, from, to, positive, aiHelper);
}

const Card *Room::_askForNullification(const Card *trick, ServerPlayer *from, ServerPlayer *to,
    bool positive, _NullificationAiHelper aiHelper)
{
    tryPause();
	
    _m_roomState.setCurrentCardUseReason(CardUseStruct::CARD_USE_REASON_RESPONSE_USE);
    QList<ServerPlayer *> validHumanPlayers,validAiPlayers;
	
    JsonArray arg;
    arg << trick->objectName();
    arg << (from ? QVariant(from->objectName()) : QVariant());
    arg << (to ? QVariant(to->objectName()) : QVariant());
	
    CardEffectStruct trickEffect;
    trickEffect.card = trick;
    trickEffect.from = from;
    trickEffect.to = to;
	
    CardUseStruct card_use = getTag("UseHistory"+trick->toString()).value<CardUseStruct>();
    foreach (ServerPlayer *player, getAllPlayers()) {
		if (card_use.no_respond_list.contains("_ALL_TARGETS")) break;
		else if (card_use.no_respond_list.contains(player->objectName())) continue;
		if (card_use.no_offset_list.contains("_ALL_TARGETS")) break;
		else if (card_use.no_offset_list.contains(player->objectName())) continue;
        if (player->hasNullification()) {
			QVariant data = QVariant::fromValue(trickEffect);
            if(!thread->trigger(TrickCardCanceling,this,player,data)){
                validAiPlayers << player;
                if (player->isOnline()) {
                    player->m_commandArgs = arg;
                    validHumanPlayers << player;
                }
            }
        }
    }
	
    const Card *card = NULL;
    ServerPlayer *repliedPlayer = NULL;
    if (validHumanPlayers.length()>0) {
        if (card_use.to.length()>1) {
            foreach(ServerPlayer *p, validHumanPlayers)
                doNotify(p, S_COMMAND_NULLIFICATION_ASKED, QVariant(trick->objectName()));
        }
		time_t timeOut = ServerInfo.getCommandTimeout(S_COMMAND_NULLIFICATION, S_SERVER_INSTANCE);
        repliedPlayer = doBroadcastRaceRequest(validHumanPlayers, S_COMMAND_NULLIFICATION, timeOut, &Room::verifyNullificationResponse);
		if (repliedPlayer) {
			JsonArray clientReply = repliedPlayer->getClientReply().value<JsonArray>();
			if (clientReply.size()>0 && JsonUtils::isString(clientReply[0]))
				card = Card::Parse(clientReply[0].toString());
		}
    }
    if (!card) {
		QElapsedTimer timer;
		timer.start();
        foreach (ServerPlayer *player, validAiPlayers) {
            AI *ai = player->getAI();
            if (ai){
				card = ai->askForNullification(aiHelper.m_trick, aiHelper.m_from, aiHelper.m_to, positive);
				if (card) {
					repliedPlayer = player;
					if (Config.AIDelay-timer.elapsed()>0)
						thread->delay(Config.AIDelay-timer.elapsed());
					break;
				}
			}
        }
    }
	
    if (!card) return NULL;
    CardUseStruct use(card,repliedPlayer);
    use.whocard = trick;
    use.who = from;
    card = use.card->validate(use);
    if (!card||repliedPlayer->isCardLimited(card, Card::MethodUse))
        return _askForNullification(trick, from, to, positive, aiHelper);
    setTag("NullifyingEffect", QVariant::fromValue(trickEffect));
    use.card = card;
	//QVariant data = QVariant::fromValue(card);
    if (!useCard(use)||useNullified(card))//thread->trigger(NullificationEffect, this, repliedPlayer, data)
        return _askForNullification(trick, from, to, positive, aiHelper);
	
	/*暂时先注释吧
	QList<int> ids;
	if (card->isVirtualCard()) ids = card->getSubcards();
	else ids << card->getId();
	bool offsetNum = false;
    trickEffect = getTag("TrickEffectData").value<CardEffectStruct>();
    for (int i=1;i<trickEffect.offset_num;i++) {
		QList<ServerPlayer *> replieds;
		replieds << repliedPlayer;
		AI *ai = repliedPlayer->getAI();
		const Card *card2 = NULL;
		if (ai){
            card2 = ai->askForNullification(aiHelper.m_trick, aiHelper.m_from, aiHelper.m_to, positive);
            if (card2 && repliedPlayer->isCardLimited(card2, Card::MethodUse)) card2 = NULL;
		}else{
			ServerPlayer *repliedPlayer2 = doBroadcastRaceRequest(replieds, S_COMMAND_NULLIFICATION, timeOut, &Room::verifyNullificationResponse);
			if (repliedPlayer2) {
				JsonArray clientReply = repliedPlayer2->getClientReply().value<JsonArray>();
				if (clientReply.size() > 0 && JsonUtils::isString(clientReply[0]))
					card2 = Card::Parse(clientReply[0].toString());
			}
		}
		if (card2){
			use.card = card2;
			useCard(use);
			offsetNum = true;
			if (card2->isVirtualCard()) ids << card2->getSubcards();
			else ids << card2->getId();
		} else
			return NULL;
	}
	if (offsetNum){
		DummyCard *cards = new DummyCard;
		cards->addSubcards(ids);
		card = cards;
	}
*/
	QString tn = repliedPlayer->objectName();
	if (to) tn = to->objectName();
    thread->delay(Config.AIDelay/2);
    QVariant data = "Nullification:"+trick->getClassName()+":"+tn+":"+(positive?"true":"false");
    thread->trigger(ChoiceMade, this, repliedPlayer, data);
	
    trickEffect.card = card;
    trickEffect.to = repliedPlayer;
    if (card->isCancelable(trickEffect)&&_askForNullification(card, repliedPlayer, to, !positive, aiHelper))
        return NULL;
    return card;
}

int Room::askForCardChosen(ServerPlayer *player, ServerPlayer *who, const QString &flags, const QString &reason,
    bool handcard_visible, Card::HandlingMethod method, const QList<int> &disabled_ids, bool can_cancel)
{
    tryPause();
    notifyMoveFocus(player, S_COMMAND_CHOOSE_CARD);

    // process dongcha
    if (!handcard_visible && player->canSeeHandcard(who))
        handcard_visible = true;

    if (handcard_visible && !who->isKongcheng()) {
        JsonArray arg;
        arg << who->objectName() << JsonUtils::toJsonArray(who->handCards());
        doNotify(player, S_COMMAND_SET_KNOWN_CARDS, arg);
    }
    int card_id = -1;

    AI *ai = player->getAI();
    if (ai) {
		QElapsedTimer timer;
		timer.start();
        player->tag["cardChosenForAI"] = ListI2V(disabled_ids);
        card_id = ai->askForCardChosen(who, flags, reason, method);
		if (Config.AIDelay-timer.elapsed()>0)
			thread->delay(Config.AIDelay-timer.elapsed());
    } else {
        JsonArray arg;
        arg << who->objectName() << flags << reason << handcard_visible;
        arg << (int)method << JsonUtils::toJsonArray(disabled_ids) << can_cancel;
		if (doRequest(player, S_COMMAND_CHOOSE_CARD, arg, true)){
			const QVariant &clientReply = player->getClientReply();
			if (JsonUtils::isNumber(clientReply))
				card_id = clientReply.toInt();
		}else{
			ai = player->getAI();
			if(ai){
				player->tag["cardChosenForAI"] = ListI2V(disabled_ids);
				card_id = ai->askForCardChosen(who, flags, reason, method);
			}
		}
    }
	if (card_id==-1&&!can_cancel){
		foreach (const Card *c, who->getCards(flags)) {
			if (disabled_ids.contains(c->getId())) continue;
			if (method!=Card::MethodDiscard||player->canDiscard(who,c->getId())){
				card_id = c->getId();
				break;
			}
		}
	}
    //Q_ASSERT(card_id != Card::S_UNKNOWN_CARD_ID);
    QVariant madeData = QString("cardChosen:%1:%2:%3").arg(reason).arg(card_id).arg(who->objectName());
    thread->trigger(ChoiceMade, this, player, madeData);
    return card_id;
}

const Card *Room::askForCard(ServerPlayer *player, const QString &pattern, const QString &prompt,
    const QVariant &data, const QString &skill_name)
{
    return askForCard(player, pattern, prompt, data, Card::MethodDiscard, NULL, false, skill_name, false);
}

const Card *Room::askForCard(ServerPlayer *player, const QString &pattern, const QString &prompt,
    const QVariant &data, Card::HandlingMethod method, ServerPlayer *m_who, bool isRetrial, const QString &skill_name,
	bool isProvision, const Card *m_toCard)
{
    //Q_ASSERT(pattern != "slash" || method != Card::MethodUse); // use askForUseSlashTo instead
    if (!player->isAlive()) return NULL;
    tryPause();
    notifyMoveFocus(player, S_COMMAND_RESPONSE_CARD);
    _m_roomState.setCurrentCardUsePattern(pattern);
    CardUseStruct::CardUseReason reason = CardUseStruct::CARD_USE_REASON_UNKNOWN;
    if (method == Card::MethodResponse) reason = CardUseStruct::CARD_USE_REASON_RESPONSE;
    else if (method == Card::MethodUse) reason = CardUseStruct::CARD_USE_REASON_RESPONSE_USE;
    _m_roomState.setCurrentCardUseReason(reason);
    if ((method==Card::MethodUse||method==Card::MethodResponse)&&!isRetrial){
		QStringList asked;
		asked << pattern << prompt << (method==Card::MethodUse?"use":"response");
		if (m_toCard){
			asked << m_toCard->toString();
			CardUseStruct use = getTag("UseHistory"+m_toCard->toString()).value<CardUseStruct>();
			if (use.no_respond_list.contains("_ALL_TARGETS")||use.no_respond_list.contains(player->objectName()))
				return NULL;
		}
		QVariant askedData = QVariant::fromValue(asked);
        thread->trigger(CardAsked, this, player, askedData);
	}
	int n = 0;
    const Card *card = NULL;
	while (!card && n < 9 && player->isAlive()) {
		CardUseStruct use = getTag("provided").value<CardUseStruct>();
		if (use.card) {
			card = use.card;
			tag.remove("provided");
		} else {
			tag.remove("AiResult");
			AI *ai = player->getAI();
			if (ai) {
				QElapsedTimer timer;
				timer.start();
				card = ai->askForCard(pattern, prompt, data, method);
				if(card&&card->isKindOf("DummyCard")&&card->subcardsLength()==1)
					card = Sanguosha->getCard(card->getEffectiveId());
				if (Config.AIDelay-timer.elapsed()>0)
					thread->delay(Config.AIDelay-timer.elapsed());
			} else {
				JsonArray arg;
				arg << pattern << prompt << int(method);
				if (doRequest(player, S_COMMAND_RESPONSE_CARD, arg, true)){
					arg = player->getClientReply().value<JsonArray>();
					if (arg.size()>0){
						card = Card::Parse(arg[0].toString());
						tag["AiResult"] = player->getClientReply();
					}
				}else{
					ai = player->getAI();
					if(ai){
						card = ai->askForCard(pattern, prompt, data, method);
						if(card&&card->isKindOf("DummyCard")&&card->subcardsLength()==1)
							card = Sanguosha->getCard(card->getEffectiveId());
					}
				}
			}
		}
		QVariant askedData = QString("cardResponded:%1:%2:_nil_").arg(pattern).arg(prompt);
		if (!card) {
			thread->trigger(ChoiceMade, this, player, askedData);
			break;
		}
		card = card->validateInResponse(player);
		if(card&&player->isCardLimited(card, method))
			card = NULL;
		if(card&&!isRetrial){
			QList<int> ids;
			if (card->isVirtualCard())
				ids = card->getSubcards();
			else{
				ids << card->getId();
				WrappedCard *wrapped = Sanguosha->getWrappedCard(ids.first());
				if (wrapped&&wrapped->isModified())
					broadcastUpdateCard(m_players, ids.first(), wrapped);
				else
					broadcastResetCard(m_players, ids.first());
			}
			
			askedData = QString("cardResponded:%1:%2:_%3_").arg(pattern).arg(prompt).arg(card->toString());
			thread->trigger(ChoiceMade, this, player, askedData);
			
			if (method == Card::MethodDiscard) {
				LogMessage log;
				log.type = "$DiscardCardWithSkill";
				log.from = player;
				log.card_str = ListI2S(ids).join("+");
				log.arg = skill_name;
				if (skill_name.isEmpty())
					log.type = "$DiscardCard";					
				sendLog(log);
				CardMoveReason reason(CardMoveReason::S_REASON_THROW, player->objectName(), skill_name, QString());
				reason.m_extraData = QVariant::fromValue(card);
				CardsMoveStruct move(ids, NULL, Player::DiscardPile, reason);
				if (!skill_name.isEmpty())
					notifySkillInvoked(player, skill_name);
				moveCardsAtomic(move, true);
			} else if (method == Card::MethodUse || method == Card::MethodResponse) {
				CardResponseStruct resp(card, m_who, method == Card::MethodUse);
				resp.m_isHandcard = ids.length()>0;
				foreach (int id, ids) {
					if (!player->handCards().contains(id)) {
						resp.m_isHandcard = false;
						break;
					}
				}
				resp.m_toCard = m_toCard;
				askedData.setValue(resp);
				thread->trigger(PreCardResponded, this, player, askedData);
				LogMessage log;
				log.from = player;
				log.type = "#UseCard";
				log.card_str = card->toString();
				if (method == Card::MethodResponse)
					log.type += "_Resp";
				sendLog(log);
				QString cardName = card->objectName();
				if (card->hasFlag("YUANBEN")) {
					player->broadcastSkillInvoke(cardName);
				} else if(!card->hasFlag("JINGYIN"))
					player->broadcastSkillInvoke(card);
				if(cardName=="slash"){
					if(card->isRed()) cardName = "slash_red";
					else if(card->isBlack()) cardName = "slash_black";
				}
				if (QFile::exists("image/system/emotion/"+cardName+"/0.png"))
					setEmotion(player, cardName);
				else if(cardName.contains("slash"))
					setEmotion(player, "slash");
				cardName = card->getSkillName(false);
				if (!cardName.isEmpty()&&player->hasSkill(cardName,true))
					notifySkillInvoked(player, cardName);

				if (method == Card::MethodUse) {
					CardMoveReason reason(CardMoveReason::S_REASON_LETUSE, player->objectName(), card->getSkillName(), QString());
					reason.m_extraData = QVariant::fromValue(card);
					CardsMoveStruct move(ids, NULL, Player::PlaceTable, reason);
					moveCardsAtomic(move, true);
				} else {
					CardMoveReason reason(CardMoveReason::S_REASON_RESPONSE, player->objectName(), card->getSkillName(), QString());
					reason.m_extraData = QVariant::fromValue(card);
					CardsMoveStruct move(ids, NULL, isProvision ? Player::PlaceTable : Player::DiscardPile, reason);
					moveCardsAtomic(move, true);
				}
				thread->trigger(CardResponded, this, player, askedData);
				resp = askedData.value<CardResponseStruct>();
				if (method == Card::MethodUse) {
					QList<CardsMoveStruct> moves;
					CardMoveReason reason(CardMoveReason::S_REASON_LETUSE,player->objectName(), card->getSkillName(), QString());
					reason.m_extraData = QVariant::fromValue(card);
					foreach (int id, ids) {
						if (getCardPlace(id) == Player::PlaceTable) {
							CardsMoveStruct move(id, player, NULL, Player::PlaceTable, Player::DiscardPile, reason);
							moves << move;
						}
					}
					moveCardsAtomic(moves, true);/*
					CardUseStruct card_use;
					card_use.card = card;
					card_use.from = player;
					askedData.setValue(card_use);
					thread->trigger(CardFinished, this, player, askedData);*/
				}// else{
					thread->trigger(PostCardResponded, this, player, askedData);
					clearCardFlag(card);
				//}
				if (resp.nullified) return NULL;
			}
		}
		n++;
	}
	return card;
}

const Card *Room::askForUseCard(ServerPlayer *player, const QString &pattern, const QString &prompt, int notice_index,
    Card::HandlingMethod method, bool addHistory, ServerPlayer *who, const Card *whocard, QString flag)
{
    CardUseStruct card_use = askForUseCardStruct(player, pattern, prompt, notice_index, method, addHistory, who, whocard, flag);
	if (card_use.card) return card_use.card;
    return NULL;
}

CardUseStruct Room::askForUseCardStruct(ServerPlayer *player, const QString &pattern, const QString &prompt, int notice_index,
    Card::HandlingMethod method, bool addHistory, ServerPlayer *who, const Card *whocard, QString flag)
{
    //Q_ASSERT(method != Card::MethodResponse);
    if (!player->isAlive()) return CardUseStruct();
    tryPause();
    notifyMoveFocus(player, S_COMMAND_RESPONSE_CARD);
    _m_roomState.setCurrentCardUsePattern(pattern);
	if(method==Card::MethodPlay){
		_m_roomState.setCurrentCardUseReason(CardUseStruct::CARD_USE_REASON_PLAY);
		method = Card::MethodUse;
	}else
		_m_roomState.setCurrentCardUseReason(CardUseStruct::CARD_USE_REASON_RESPONSE_USE);
	
	QStringList asked;
	asked << pattern << prompt << "use";
	if (whocard){
		asked << whocard->toString();
		CardUseStruct use = getTag("UseHistory"+whocard->toString()).value<CardUseStruct>();
		if (use.no_respond_list.contains("_ALL_TARGETS")||use.no_respond_list.contains(player->objectName()))
			return CardUseStruct();
	}
	int n = 0;
	QVariant asked_data = QVariant::fromValue(asked);
    thread->trigger(CardAsked, this, player, asked_data);
	while (n < 9 && player->isAlive()) {
		CardUseStruct card_use;
		card_use.from = player;
		card_use.whocard = whocard;
		card_use.who = who;
		CardUseStruct use = getTag("provided").value<CardUseStruct>();
		if (use.card) {
			card_use.card = use.card;
			card_use.to = use.to;
			tag.remove("provided");
		} else {
			AI *ai = player->getAI();
			if (ai) {
				QElapsedTimer timer;
				timer.start();
				QString answer = ai->askForUseCard(pattern, prompt, method);
				if (answer != ".") card_use.parse(answer, this);
				if (Config.AIDelay-timer.elapsed()>0)
					thread->delay(Config.AIDelay-timer.elapsed());
			} else {
				JsonArray ask_str;
				ask_str << pattern << prompt << int(method) << notice_index;
				if (doRequest(player, S_COMMAND_RESPONSE_CARD, ask_str, true)) {
					const QVariant &clientReply = player->getClientReply();
					if (!clientReply.isNull()) card_use.tryParse(clientReply, this);
				}else{
					ai = player->getAI();
					if(ai){
						QString answer = ai->askForUseCard(pattern, prompt, method);
						if (answer != ".") card_use.parse(answer, this);
					}
				}
			}
		}
		if (card_use.card!=NULL) {/*&& card_use.isValid(pattern)
			asked_data.setValue(card_use);
			thread->trigger(ChoiceMade, this, player, asked_data);*/
			if (!flag.isEmpty()) setCardFlag(card_use.card, flag);
			if (useCard(card_use, addHistory)) return card_use;
		} else {
			asked_data = "cardUsed:" + pattern + ":" + prompt + ":nil";
			thread->trigger(ChoiceMade, this, player, asked_data);
			break;
		}
		n++;
	}
    return CardUseStruct();
}

const Card *Room::askForUseSlashTo(ServerPlayer *slasher, QList<ServerPlayer *> victims, const QString &prompt,
    bool distance_limit, bool disable_extra, bool addHistory, ServerPlayer *who, const Card *whocard, QString flag)
{
	CardUseStruct use = askForUseSlashToStruct(slasher, victims, prompt, distance_limit, disable_extra, addHistory, who, whocard, flag);
	if (use.card) return use.card;
    return NULL;
}

const Card *Room::askForUseSlashTo(ServerPlayer *slasher, ServerPlayer *victim, const QString &prompt,
    bool distance_limit, bool disable_extra, bool addHistory, ServerPlayer *who, const Card *whocard, QString flag)
{
    QList<ServerPlayer *> victims;
    victims << victim;
    return askForUseSlashTo(slasher, victims, prompt, distance_limit, disable_extra, addHistory, who, whocard, flag);
}

CardUseStruct Room::askForUseSlashToStruct(ServerPlayer *slasher, QList<ServerPlayer *> victims, const QString &prompt,
    bool distance_limit, bool disable_extra, bool addHistory, ServerPlayer *who, const Card *whocard, QString flag)
{
    // The realization of this function in the Slash::onUse and Slash::targetFilter.
    setPlayerFlag(slasher, "slashTargetFix");
    if (!distance_limit) setPlayerFlag(slasher, "slashNoDistanceLimit");
    if (disable_extra) setPlayerFlag(slasher, "slashDisableExtraTarget");
    if (victims.length() == 1) setPlayerFlag(slasher, "slashTargetFixToOne");
    foreach(ServerPlayer *victim, victims)
        setPlayerFlag(victim, "SlashAssignee");

    CardUseStruct use = askForUseCardStruct(slasher, "slash", prompt, -1, Card::MethodUse, addHistory, who, whocard, flag);
    if (!use.card) {
        setPlayerFlag(slasher, "-slashTargetFix");
        setPlayerFlag(slasher, "-slashTargetFixToOne");
        foreach(ServerPlayer *victim, victims)
            setPlayerFlag(victim, "-SlashAssignee");
        setPlayerFlag(slasher, "-slashNoDistanceLimit");
        setPlayerFlag(slasher, "-slashDisableExtraTarget");
    }
    return use;
}

CardUseStruct Room::askForUseSlashToStruct(ServerPlayer *slasher, ServerPlayer *victim, const QString &prompt,
    bool distance_limit, bool disable_extra, bool addHistory, ServerPlayer *who, const Card *whocard, QString flag)
{
    QList<ServerPlayer *> victims;
    victims << victim;
    return askForUseSlashToStruct(slasher, victims, prompt, distance_limit, disable_extra, addHistory, who, whocard, flag);
}

int Room::askForAG(ServerPlayer *player, const QList<int> &card_ids, bool refusable, const QString &reason, const QString &prompt)
{
    tryPause();
    notifyMoveFocus(player, S_COMMAND_AMAZING_GRACE);
    //Q_ASSERT(card_ids.length() > 0);

    int card_id = -1;
    if (!refusable && card_ids.length() == 1)
        card_id = card_ids.first();
    else {
        AI *ai = player->getAI();
        if (ai) {
			QElapsedTimer timer;
			timer.start();
            card_id = ai->askForAG(card_ids, refusable, reason);
			if (Config.AIDelay-timer.elapsed()>0)
				thread->delay(Config.AIDelay-timer.elapsed());
        } else {
            if (doRequest(player, S_COMMAND_AMAZING_GRACE, JsonArray() << refusable << reason << prompt, true)){
				const QVariant &clientReply = player->getClientReply();
                if (JsonUtils::isNumber(clientReply))
					card_id = clientReply.toInt();
			}else{
				ai = player->getAI();
				if(ai) card_id = ai->askForAG(card_ids, refusable, reason);
			}
        }

        if (!card_ids.contains(card_id))
            card_id = refusable ? -1 : card_ids.first();
    }
    QVariant decisionData = "AGChosen:" + reason + ":" + QString::number(card_id);
    thread->trigger(ChoiceMade, this, player, decisionData);
    return card_id;
}

const Card *Room::askForCardShow(ServerPlayer *player, ServerPlayer *requestor, const QString &reason)
{
    //Q_ASSERT(!player->isKongcheng());
    tryPause();
    notifyMoveFocus(player, S_COMMAND_SHOW_CARD);
    const Card *card = NULL;

	if (player->getHandcardNum() == 1)
		card = player->getHandcards().first();
	else {
		AI *ai = player->getAI();
		if (ai) card = ai->askForCardShow(requestor, reason);
		else if (doRequest(player, S_COMMAND_SHOW_CARD, requestor->objectName(), true)){
			JsonArray clientReply = player->getClientReply().value<JsonArray>();
			if (clientReply.size()>0 && JsonUtils::isString(clientReply[0]))
				card = Card::Parse(clientReply[0].toString());
		}else{
			ai = player->getAI();
			if(ai) card = ai->askForCardShow(requestor, reason);
		}
	}
	if (!card&&player->getHandcardNum()>0) card = player->getRandomHandCard();
    QVariant decisionData = "cardShow:" + reason + ":_nil_";
	if(card) decisionData = "cardShow:" + reason + ":_" + card->toString() + "_";
    thread->trigger(ChoiceMade, this, player, decisionData);
    return card;
}

const Card *Room::askForSinglePeach(ServerPlayer *player, ServerPlayer *dying)
{
    tryPause();
    notifyMoveFocus(player, S_COMMAND_ASK_PEACH);
    _m_roomState.setCurrentCardUseReason(CardUseStruct::CARD_USE_REASON_RESPONSE_USE);

    const Card *card = NULL;

    AI *ai = player->getAI();
    if (ai){
		QElapsedTimer timer;
		timer.start();
        card = ai->askForSinglePeach(dying);
		if (Config.AIDelay-timer.elapsed()>0)
			thread->delay(Config.AIDelay-timer.elapsed());
    }else{
        JsonArray arg;
        arg << dying->objectName() << 1-dying->getHp();
        if (doRequest(player, S_COMMAND_ASK_PEACH, arg, true)){
			arg = player->getClientReply().value<JsonArray>();
			if (arg.size()>0 && JsonUtils::isString(arg[0]))
				card = Card::Parse(arg[0].toString());
		}else{
			ai = player->getAI();
			if(ai) card = ai->askForSinglePeach(dying);
		}
    }
    if (card){
		card = card->validateInResponse(player);
		if (!card) return NULL;
		if (player->isCardLimited(card, Card::MethodUse))
			return askForSinglePeach(player, dying);
		else{
			QVariant decisionData = QString("peach:%1:%2:%3").arg(dying->objectName()).arg(1-dying->getHp()).arg(card->toString());
			thread->trigger(ChoiceMade, this, player, decisionData);
		}
	}
    return card;
}

void Room::addPlayerHistory(ServerPlayer *player, const QString &key, int times)
{
    if (player) {
        if (key == ".") player->clearHistory();
        else if (times == 0) player->clearHistory(key);
        else player->addHistory(key, times);
    }

    JsonArray arg;
    arg << key << times;

    if (player) doNotify(player, S_COMMAND_ADD_HISTORY, arg);
    else doBroadcastNotify(S_COMMAND_ADD_HISTORY, arg);
}

void Room::setPlayerFlag(ServerPlayer *player, const QString &flag)
{
    if (flag.startsWith("-")&&!player->hasFlag(flag.mid(1)))
        return;
    player->setFlags(flag);
    broadcastProperty(player, "flags", flag);
}

void Room::_setAreaMark(ServerPlayer *player, int i, bool flag)
{
    if (flag == true) {/*
        setPlayerMark(player, "@Equip5lose", 0);
        for (int m = 0; m < 5; m++) {
            if (!player->hasEquipArea(m))
                setPlayerMark(player, "@Equip" + QString::number(m) +"lose", 1);
        }*/
    } else {
        if (player->getEquip(i)){
			CardMoveReason reason(CardMoveReason::S_REASON_THROW, player->objectName());
            throwCard(player->getEquip(i), reason, NULL);
		}
        //setPlayerMark(player, "@Equip" + QString::number(i) +"lose", 1);
    }
}

void Room::setPlayerProperty(ServerPlayer *player, const char *property_name, const QVariant &value)
{
    int old = 0;
	QString propertyName = QString(property_name);
    if (propertyName == "maxhp") old = player->getMaxHp();
	bool has = player->property(property_name).toString()!=value.toString();

#ifdef QT_DEBUG
    if(currentThread()!=player->thread()){
		playerPropertySet = false;
        emit signalSetProperty(player,property_name,value);
		//while (!playerPropertySet) {}
    }else
        player->setProperty(property_name, value);
#else
	player->setProperty(property_name, value);
#endif // QT_DEBUG
	broadcastProperty(player, property_name);

	if(!has) return;
    if (propertyName == "hp") {
        QVariant data = getTag("HpChangedData");
        thread->trigger(HpChanged, this, player, data);
    }else if (propertyName == "maxhp" && player->getMaxHp() != old) {
		MaxHpStruct maxhp(player, player->getMaxHp() - old);
		QVariant data = QVariant::fromValue(maxhp);
		thread->trigger(MaxHpChanged, this, player, data);
    }else if (propertyName == "chained") {
        thread->trigger(ChainStateChanged, this, player);
    }else if (propertyName == "kingdom") {
        QVariant data = value;
        thread->trigger(KingdomChanged, this, player, data);
    }else if (propertyName == "weapon_area") {
        QVariantList list;
        list << 0;
        QVariant data = list;
        if (value.toBool()) {
            thread->trigger(ObtainEquipArea, this, player, data);
        } else {
			if (player->getEquip(0)){
				CardMoveReason reason(CardMoveReason::S_REASON_THROW, player->objectName());
				throwCard(player->getEquip(0), reason, NULL);
			}
            thread->trigger(ThrowEquipArea, this, player, data);
        }
    }else if (propertyName == "armor_area") {
        QVariantList list;
        list << 1;
        QVariant data = list;
        if (value.toBool()) {
            thread->trigger(ObtainEquipArea, this, player, data);
        } else {
			if (player->getEquip(1)){
				CardMoveReason reason(CardMoveReason::S_REASON_THROW, player->objectName());
				throwCard(player->getEquip(1), reason, NULL);
			}
            thread->trigger(ThrowEquipArea, this, player, data);
        }
    }else if (propertyName == "defensive_horse_area") {
        QVariantList list;
        list << 2;
        QVariant data = list;
        if (value.toBool()) {
            thread->trigger(ObtainEquipArea, this, player, data);
        } else {
			if (player->getEquip(1)){
				CardMoveReason reason(CardMoveReason::S_REASON_THROW, player->objectName());
				throwCard(player->getEquip(1), reason, NULL);
			}
            thread->trigger(ThrowEquipArea, this, player, data);
        }
    }else if (propertyName == "offensive_horse_area") {
        QVariantList list;
        list << 3;
        QVariant data = list;
        if (value.toBool()) {
            thread->trigger(ObtainEquipArea, this, player, data);
        } else {
			if (player->getEquip(3)){
				CardMoveReason reason(CardMoveReason::S_REASON_THROW, player->objectName());
				throwCard(player->getEquip(3), reason, NULL);
			}
            thread->trigger(ThrowEquipArea, this, player, data);
        }
    }else if (propertyName == "treasure_area") {
        QVariantList list;
        list << 4;
        QVariant data = list;
        if (value.toBool()) {
            thread->trigger(ObtainEquipArea, this, player, data);
        } else {
			if (player->getEquip(4)){
				CardMoveReason reason(CardMoveReason::S_REASON_THROW, player->objectName());
				throwCard(player->getEquip(4), reason, NULL);
			}
            thread->trigger(ThrowEquipArea, this, player, data);
        }
    }else if (propertyName == "hasjudgearea") {
        if (player->hasJudgeArea()) {
            thread->trigger(ObtainJudgeArea, this, player);
        } else {
            DummyCard *card = new DummyCard(player->getJudgingAreaID());
            if (card->subcardsLength() > 0) {
                CardMoveReason reason(CardMoveReason::S_REASON_THROW, player->objectName());
                throwCard(card, reason, NULL);
            }
            delete card;
            thread->trigger(ThrowJudgeArea, this, player);
        }
    }
}

void Room::slotSetProperty(ServerPlayer *player, const char *property_name, const QVariant &value)
{
    player->setProperty(property_name, value);
	playerPropertySet = true;
}

void Room::setPlayerMark(ServerPlayer *player, const QString &mark, int value, QList<ServerPlayer *> only_viewers)
{
    int gain = value - player->getMark(mark);
    if (gain == 0) return;

    if ((mark.endsWith("-PlayClear") || mark.endsWith("-Clear")) && !hasCurrent() && value != 0) return;

    bool trigger = game_state>0&&!(mark.endsWith("-Clear")||mark.endsWith("-PlayClear")||mark.endsWith("_lun")||mark.endsWith("-Keep")
			||mark.startsWith("ExtraBf")||mark=="@HuJia"||mark.startsWith("damage_point_"));

    MarkStruct mark_struct;
    mark_struct.who = player;
    mark_struct.name = mark;
    mark_struct.count = value;
    mark_struct.gain = gain;
	QVariant data = QVariant::fromValue(mark_struct);
	if(trigger){
		if(thread->trigger(MarkChange, this, player, data))
			return;
		mark_struct = data.value<MarkStruct>();
		if (mark_struct.gain == 0 || !mark_struct.who) return;
	}
	mark_struct.who->setMark(mark_struct.name, mark_struct.count);

	JsonArray arg;
	arg << mark_struct.who->objectName() << mark_struct.name << mark_struct.count;
	if (only_viewers.isEmpty()) doBroadcastNotify(S_COMMAND_SET_MARK, arg);
	else doBroadcastNotify(only_viewers, S_COMMAND_SET_MARK, arg);

	if (trigger) thread->trigger(MarkChanged, this, mark_struct.who, data);
}

void Room::addPlayerMark(ServerPlayer *player, const QString &mark, int add_num, QList<ServerPlayer *> only_viewers)
{
    int value = player->getMark(mark);
    value += add_num;
    setPlayerMark(player, mark, value, only_viewers);
}

void Room::removePlayerMark(ServerPlayer *player, const QString &mark, int remove_num)
{
    int value = player->getMark(mark);
    if (value == 0) return;
    value -= remove_num;
    setPlayerMark(player, mark, qMax(0, value));
}

void Room::setPlayerCardLimitation(ServerPlayer *player, const QString &limit_list,
    const QString &pattern, bool single_turn)
{
    player->setCardLimitation(limit_list, pattern, single_turn);

    JsonArray arg;
    arg << true << limit_list << pattern << single_turn;
    doNotify(player, S_COMMAND_CARD_LIMITATION, arg);
}

void Room::removePlayerCardLimitation(ServerPlayer *player, const QString &limit_list,
    const QString &pattern)
{
    player->removeCardLimitation(limit_list, pattern);

    JsonArray arg;
    arg << false << limit_list << pattern << false;
    doNotify(player, S_COMMAND_CARD_LIMITATION, arg);
}

void Room::clearPlayerCardLimitation(ServerPlayer *player, bool single_turn)
{
    player->clearCardLimitation(single_turn);

    JsonArray arg;
    arg << true << QVariant() << QVariant() << single_turn;
    doNotify(player, S_COMMAND_CARD_LIMITATION, arg);
}

void Room::addCardMark(int card_id, const QString &mark, int add_num, ServerPlayer *who)
{
    addCardMark(Sanguosha->getCard(card_id), mark, add_num, who);
}

void Room::addCardMark(const Card *card, const QString &mark, int add_num, ServerPlayer *who)
{
    int value = card->getMark(mark);
    value += add_num;
    setCardMark(card, mark, value, who);
}

void Room::removeCardMark(int card_id, const QString &mark, int remove_num)
{
    removeCardMark(Sanguosha->getCard(card_id), mark, remove_num);
}

void Room::removeCardMark(const Card *card, const QString &mark, int remove_num)
{
    int value = card->getMark(mark);
    if (value == 0) return;
    value -= remove_num;
    setCardMark(card, mark, qMax(0, value));
}

void Room::setCardMark(const Card *card, const QString &mark, int value, ServerPlayer *who)
{
    if (mark.isEmpty()) return;

    card->setMark(mark, value);

    if (!card->isVirtualCard())
        setCardMark(card->getEffectiveId(), mark, value, who);
}

void Room::setCardMark(int card_id, const QString &mark, int value, ServerPlayer *who)
{
    if (mark.isEmpty()) return;

    Sanguosha->getCard(card_id)->setMark(mark, value);

    JsonArray arg;
    arg << card_id;
    arg << mark;
    arg << value;
    if (who) doNotify(who, S_COMMAND_CARD_MARK, arg);
    else doBroadcastNotify(S_COMMAND_CARD_MARK, arg);
}

void Room::setCardFlag(const Card *card, const QString &flag, ServerPlayer *who)
{
    if (!card||flag.isEmpty()) return;

    card->setFlags(flag);

    if (!card->isVirtualCard())
        setCardFlag(card->getEffectiveId(), flag, who);
}

void Room::setCardFlag(int card_id, const QString &flag, ServerPlayer *who)
{
    if (flag.isEmpty()) return;

    Sanguosha->getCard(card_id)->setFlags(flag);

    JsonArray arg;
    arg << card_id;
    arg << flag;
    if (who) doNotify(who, S_COMMAND_CARD_FLAG, arg);
    else doBroadcastNotify(S_COMMAND_CARD_FLAG, arg);
}

void Room::clearCardFlag(const Card *card, ServerPlayer *who)
{
	setCardFlag(card,".",who);
}

void Room::clearCardFlag(int card_id, ServerPlayer *who)
{
	clearCardFlag(Sanguosha->getCard(card_id),who);
}

void Room::setCardTip(int card_id, const QString &tip)
{
    if (tip.isEmpty()) return;
    if (tip.startsWith("-")) setCardFlag(card_id, "-cardTip:"+tip.mid(1));
	else setCardFlag(card_id, "cardTip:"+tip);
}

void Room::clearCardTip(int card_id)
{
    const Card *card = Sanguosha->getCard(card_id);
    if (card==NULL) return;
    foreach (const QString &flag, card->getFlags()) {
        if (flag.startsWith("cardTip:"))
			setCardFlag(card_id, "-"+flag);
    }
}

ServerPlayer *Room::addSocket(ClientSocket *socket)
{
    ServerPlayer *player = new ServerPlayer(this);
    player->setSocket(socket);
    m_players << player;

    connect(player, SIGNAL(disconnected()), this, SLOT(reportDisconnection()));
    connect(player, SIGNAL(request_got(QString)), this, SLOT(processClientPacket(QString)));

    return player;
}

bool Room::isFull() const
{
    return m_players.length() == player_count;
}

bool Room::isFinished() const
{
    return game_state<0;
}

bool Room::canPause(ServerPlayer *player) const
{
    if (!isFull()||!player->isOwner()) return false;
    foreach (ServerPlayer *p, m_players) {
        if (!p->isAlive() || p->isOwner()) continue;
        if (p->getState() != "robot")
            return false;
    }
    return true;
}

void Room::tryPause()
{
    if (canPause(getOwner())){
		QMutexLocker locker(&m_mutex);
		while (game_paused)
			m_waitCond.wait(locker.mutex());
	}
}

int Room::getLack() const
{
    return player_count - m_players.length();
}

QString Room::getMode() const
{
    return mode;
}

const Scenario *Room::getScenario() const
{
    return scenario;
}

void Room::broadcast(const QString &message, ServerPlayer *except)
{
    foreach (ServerPlayer *player, m_players) {
        if (player != except)
            player->unicast(message);
    }
}

void Room::swapPile()
{
    swapPile(m_discardPile);/*
	if (m_discardPile->isEmpty())// the standoff
        gameOver(".");

    int times = tag.value("SwapPile", 0).toInt() + 1;
    tag.insert("SwapPile", times);

    QVariant data = times;
    foreach (ServerPlayer *p, getAllPlayers())
        thread->trigger(SwapPile, this, p, data);

    int limit = Config.value("PileSwappingLimitation", 5).toInt() + 1;
    if (mode == "04_1v3")
        limit = qMin(limit, Config.BanPackages.contains("maneuvering") ? 3 : 2);
    else if (mode == "08_defense")
        limit = qMin(limit, Config.BanPackages.contains("maneuvering") ? 9 : 6);
    if (limit > 0 && times >= limit)
        gameOver(".");

    qSwap(m_drawPile, m_discardPile);

    doBroadcastNotify(S_COMMAND_RESET_PILE, QVariant());
    doBroadcastNotify(S_COMMAND_UPDATE_PILE, m_drawPile->length());

    qShuffle(*m_drawPile);
    foreach(int card_id, *m_drawPile){
        setCardMapping(card_id, NULL, Player::DrawPile);
		clearCardFlag(card_id);
	}

    foreach (ServerPlayer *p, getAllPlayers())
        thread->trigger(SwappedPile, this, p, data);*/
}

void Room::swapPile(QList<int>*&swap_ids)
{
    if (swap_ids->isEmpty())// the standoff
        gameOver(".");

    int times = tag.value("SwapPile", 0).toInt() + 1;
    tag.insert("SwapPile", times);

    QVariant data = times;
    foreach (ServerPlayer *p, getAllPlayers())
        thread->trigger(SwapPile, this, p, data);

    int limit = Config.value("PileSwappingLimitation", 5).toInt() + 1;
    if (mode == "04_1v3")
        limit = qMin(limit, Config.BanPackages.contains("maneuvering") ? 3 : 2);
    else if (mode == "08_defense")
        limit = qMin(limit, Config.BanPackages.contains("maneuvering") ? 9 : 6);
    if (limit > 0 && times >= limit)
        gameOver(".");

    qSwap(m_drawPile, swap_ids);

    doBroadcastNotify(S_COMMAND_RESET_PILE, QVariant());
    doBroadcastNotify(S_COMMAND_UPDATE_PILE, m_drawPile->length());

    qShuffle(*m_drawPile);
    foreach(int card_id, *m_drawPile){
        setCardMapping(card_id, NULL, Player::DrawPile);
		clearCardFlag(card_id);
	}

    foreach (ServerPlayer *p, getAllPlayers())
        thread->trigger(SwappedPile, this, p, data);
}

ServerPlayer *Room::findPlayer(const QString &general_name, bool include_dead) const
{
    if (general_name.contains("+")) {
        QStringList names = general_name.split("+");
        foreach (ServerPlayer *player, include_dead ? m_players : m_alivePlayers) {
            if (names.contains(player->getGeneralName()))
                return player;
        }
    }else{
		foreach (ServerPlayer *player, include_dead ? m_players : m_alivePlayers) {
			if (player->getGeneralName() == general_name)
				return player;
		}
	}
    return NULL;
}

QList<ServerPlayer *>Room::findPlayersBySkillName(const QString &skill_name) const
{
    QList<ServerPlayer *> list;
    foreach (ServerPlayer *player, getAllPlayers()) {
        if (player->hasSkill(skill_name))
            list << player;
    }
    return list;
}

ServerPlayer *Room::findPlayerBySkillName(const QString &skill_name, bool include_lose) const
{
    foreach (ServerPlayer *player, getAllPlayers()) {
        if (player->hasSkill(skill_name, include_lose))
            return player;
    }
    return NULL;
}

ServerPlayer *Room::findPlayerByObjectName(const QString &objectName, bool include_dead) const
{
    foreach (ServerPlayer *p, getAllPlayers(include_dead)) {
        if (p->objectName() == objectName)
            return p;
    }
    return NULL;
}

void Room::installEquip(ServerPlayer *player, const QString &equip_name)
{
    int card_id = getCardFromPile(equip_name);
    if (card_id == -1) return;

    moveCardTo(Sanguosha->getCard(card_id), player, Player::PlaceEquip, true);
}

void Room::resetAI(ServerPlayer *player)
{
    AI *smart_ai = player->getSmartAI();
    int index = -1;
    if (smart_ai) {
        index = ais.indexOf(smart_ai);
        ais.removeOne(smart_ai);
        //delete smart_ai;  changeHero后返回主菜单会闪退
		smart_ai->deleteLater();
    }
    AI *new_ai = cloneAI(player);
    player->setAI(new_ai);
    if (index<0) ais.append(new_ai);
    else ais.insert(index, new_ai);
}

void Room::changeHero(ServerPlayer *player, const QString &new_general, bool full_state, bool invokeStart,
    bool isSecondaryHero, bool sendLog, int start_hp)
{
    JsonArray arg;
    arg << (int)S_GAME_EVENT_CHANGE_HERO << player->objectName();
    arg << new_general << isSecondaryHero << sendLog;
    doBroadcastNotify(QSanProtocol::S_COMMAND_LOG_EVENT, arg);

    QString old_kingdom = player->getKingdom();
    if (isSecondaryHero) changePlayerGeneral2(player, new_general);
    else changePlayerGeneral(player, new_general);

    int maxhp = player->getGeneralMaxHp();
    int max_hp = player->property("ChangeHeroMaxHp").toInt() - 1;
    setPlayerProperty(player, "ChangeHeroMaxHp", 0);
    if (max_hp >= 0) maxhp = max_hp;

    player->setMaxHp(maxhp);

    if (full_state)
        player->setHp(player->getMaxHp());
    else {
        if (start_hp > 0) {
            start_hp = qMin(start_hp, player->getMaxHp());
            player->setHp(start_hp);
        }
    }
    broadcastProperty(player, "hp");
    broadcastProperty(player, "maxhp");

    const General *gen = isSecondaryHero ? player->getGeneral2() : player->getGeneral();

    QString kingdom = player->property("yinni_general_kingdom").toString();
    if (!kingdom.isEmpty()) {
        setPlayerProperty(player, "yinni_general_kingdom", QString());
        setPlayerProperty(player, "kingdom", kingdom);
    } else if(gen&&!isSecondaryHero) {
        if (gen->getKingdoms().split("+").length() > 1)
            setPlayerProperty(player, "kingdom", askForKingdom(player, gen->objectName() + "_ChooseKingdom"));
        else if (gen->getKingdom() == "god" && player->getGeneralName() != "anjiang"
			&& !player->getGeneralName().startsWith("boss_") && !getScenario())
            setPlayerProperty(player, "kingdom", old_kingdom == "god" ? askForKingdom(player) : old_kingdom);
    }

    if (gen) {
		QList<const TriggerSkill *> game_start;
        foreach (const Skill *skill, gen->getSkillList()) {
            if (skill->inherits("TriggerSkill")) {
                const TriggerSkill *trigger = qobject_cast<const TriggerSkill *>(skill);
                thread->addTriggerSkill(trigger);
                if (invokeStart && trigger->hasEvent(GameStart) && trigger->triggerable(player, this, GameStart))
                    game_start << trigger;
            }
			if (skill->inherits("ViewAsEquipSkill")) {
				const ViewAsEquipSkill *vaes = Sanguosha->getViewAsEquipSkill(skill->objectName());
				foreach (QString equip_name, vaes->viewAsEquip(player).split(",")) {
					const ViewAsSkill *vsSkill = Sanguosha->getViewAsSkill(equip_name);
					if (vsSkill) attachSkillToPlayer(player,equip_name);
				}
			}
            if (!skill->getLimitMark().isEmpty()) {
                if (player->tag["DontGiveLimitMark_" + skill->objectName()].toBool())
                    player->tag["DontGiveLimitMark_" + skill->objectName()] = false;
                else
                    setPlayerMark(player, skill->getLimitMark(), 1);
            }
            QVariant data = skill->objectName();
            thread->trigger(EventAcquireSkill, this, player, data);
        }
		QVariant data;
		foreach(const TriggerSkill *skill, game_start)
			skill->trigger(GameStart, this, player, data);
    }
    resetAI(player);
}

lua_State *Room::getLuaState() const
{
    return lua;
}

void Room::setFixedDistance(Player *from, const Player *to, int distance)
{
    from->setFixedDistance(to, distance);

    JsonArray arg;
    arg << from->objectName() << to->objectName() << distance << true;
    doBroadcastNotify(S_COMMAND_FIXED_DISTANCE, arg);
}

void Room::removeFixedDistance(Player *from, const Player *to, int distance)
{
    from->removeFixedDistance(to, distance);

    JsonArray arg;
    arg << from->objectName() << to->objectName() << distance << false;
    doBroadcastNotify(S_COMMAND_FIXED_DISTANCE, arg);
}

void Room::insertAttackRangePair(Player *from, const Player *to)
{
    from->insertAttackRangePair(to);

    JsonArray arg;
    arg << from->objectName() << to->objectName() << true;
    doBroadcastNotify(S_COMMAND_ATTACK_RANGE, arg);
}

void Room::removeAttackRangePair(Player *from, const Player *to)
{
    from->removeAttackRangePair(to);

    JsonArray arg;
    arg << from->objectName() << to->objectName() << false;
	doBroadcastNotify(S_COMMAND_ATTACK_RANGE, arg);
}

void Room::reverseFor3v3(const Card *card, ServerPlayer *player, QList<ServerPlayer *> &list)
{
    tryPause();
    notifyMoveFocus(player, S_COMMAND_CHOOSE_DIRECTION);

    QString isClockwise = "ccw";
    if (player->isOnline()) {
        if (doRequest(player, S_COMMAND_CHOOSE_DIRECTION, QVariant(), true)){
			QVariant clientReply = player->getClientReply();
			if (JsonUtils::isString(clientReply))
				isClockwise = clientReply.toString();
		}
    } else
        isClockwise = askForChoice(player, "3v3_direction", "cw+ccw", QVariant::fromValue(card));

    LogMessage log;
    log.type = "#TrickDirection";
    log.from = player;
    log.arg = isClockwise;
    log.arg2 = card->objectName();
    sendLog(log);

    if (isClockwise == "cw") {
        QList<ServerPlayer *> new_list;

        while (list.length()>0)
            new_list << list.takeLast();

        if (new_list.contains(current)) {
            new_list.removeLast();
            new_list.prepend(current);
        }
        list = new_list;
    }
}

const ProhibitSkill *Room::isProhibited(const Player *from, const Player *to, const Card *card, const QList<const Player *> &others) const
{
    return Sanguosha->isProhibited(from, to, card, others);
}

const ProhibitPindianSkill *Room::isPindianProhibited(const Player *from, const Player *to) const
{
    return Sanguosha->isPindianProhibited(from, to);
}

int Room::drawCard(bool isTop)
{
    thread->trigger(FetchDrawPileCard, this, NULL);
    if (m_drawPile->isEmpty()) swapPile();
    if (isTop) return m_drawPile->takeFirst();
    else return m_drawPile->takeLast();
}

void Room::prepareForStart()
{
    if (scenario) {
        bool already = false;
        if (scenario->objectName() == "challengedeveloper") {
            Config.EnableCheat = false;
            Config.setValue("EnableCheat", false);

            QList<ServerPlayer *> humans;
            foreach (ServerPlayer *p, m_players) {
                if (p->getState() != "robot")
                    humans << p;
            }
            if (!humans.isEmpty()) {
                already = true;
                ServerPlayer *human = humans.at(qrand() % humans.length());
                human->setGeneralName("sujiang");
                broadcastProperty(human, "general");
                human->setRole("lord");
                broadcastProperty(human, "role");

                foreach (ServerPlayer *p, m_players) {
                    if (p == human) continue;
                    p->setGeneralName("sujiang");
                    broadcastProperty(p, "general");
                    p->setRole("rebel");
                    broadcastProperty(p, "role");
                }
            }
        }
        if (!already) {
			QStringList generals, roles;
            scenario->assign(generals, roles);
            for (int i = 0; i < m_players.length(); i++) {
                ServerPlayer *player = m_players[i];
                if (generals.length() > i && !generals[i].isEmpty()) {
                    player->setGeneralName(generals[i]);
                    broadcastProperty(player, "general");
                }
                player->setRole(roles[i]);
                if (scenario->exposeRoles()||roles[i]=="lord")
                    broadcastProperty(player, "role");
				else
                    notifyProperty(player, player, "role");
            }
        }
		updateStateItem();
    } else if (mode == "06_3v3" || mode == "06_XMode" || mode == "02_1v1") {
        return;
    } else if (mode == "04_2v2") {
        if (Config.RandomSeat)
            qShuffle(m_players);
        assignRoles();
    } else if (!Config.EnableHegemony && Config.EnableCheat && Config.value("FreeAssign", false).toBool()) {
        ServerPlayer *owner = getOwner();
        notifyMoveFocus(owner, S_COMMAND_CHOOSE_ROLE);
        if (owner && owner->isOnline()) {
            bool success = doRequest(owner, S_COMMAND_CHOOSE_ROLE, QVariant(), true);
            QVariant clientReply = owner->getClientReply();
            if (!success || !clientReply.canConvert<JsonArray>() || clientReply.value<JsonArray>().size() != 2) {
                if (Config.RandomSeat)
                    qShuffle(m_players);
                assignRoles();
            } else if (Config.FreeAssignSelf) {
                JsonArray replyArray = clientReply.value<JsonArray>();
                QString name = replyArray.value(0).value<JsonArray>().value(0).toString();
                QString role = replyArray.value(1).value<JsonArray>().value(0).toString();
                ServerPlayer *player_self = findChild<ServerPlayer *>(name);
                setPlayerProperty(player_self, "role", role);

                QList<ServerPlayer *> all_players = m_players;
                all_players.removeOne(player_self);
                int n = all_players.count();
                QStringList roles = Sanguosha->getRoleList(mode);
                roles.removeOne(role);
                qShuffle(roles);

                for (int i = 0; i < n; i++) {
                    ServerPlayer *player = all_players[i];
                    QString role = roles.at(i);

                    player->setRole(role);
                    if ((role == "lord" && !ServerInfo.EnableHegemony)||mode.contains("_"))
                        broadcastProperty(player, "role", role);
					else {/*
                        if (mode == "04_1v3" || mode == "04_boss" || mode == "08_defense" || mode == "03_1v2")
                            broadcastProperty(player, "role", role);
                        else*/
                            notifyProperty(player, player, "role");
                    }
                }
            } else {
                JsonArray replyArray = clientReply.value<JsonArray>();
                for (int i = 0; i < replyArray.value(0).value<JsonArray>().size(); i++) {
                    QString name = replyArray.value(0).value<JsonArray>().value(i).toString();
                    QString role = replyArray.value(1).value<JsonArray>().value(i).toString();

                    ServerPlayer *player = findChild<ServerPlayer *>(name);
                    setPlayerProperty(player, "role", role);

                    m_players.swap(i, m_players.indexOf(player));
                }
            }
        } else if (mode == "04_1v3" || mode == "04_boss") {
            if (Config.RandomSeat)
                qShuffle(m_players);
            ServerPlayer *lord = m_players.at(qrand() % 4);
            for (int i = 0; i < 4; i++) {
                ServerPlayer *player = m_players.at(i);
                if (player == lord) player->setRole("lord");
                else player->setRole("rebel");
                broadcastProperty(player, "role");
            }
        } else {
            if (Config.RandomSeat)
                qShuffle(m_players);
            assignRoles();
        }
    } else {
        if (Config.RandomSeat)
            qShuffle(m_players);
        assignRoles();
    }
    adjustSeats();
}

void Room::reportDisconnection()
{
    ServerPlayer *player = qobject_cast<ServerPlayer *>(sender());
    if (player == NULL) return;

    // send disconnection message to server log
    emit room_message(player->reportHeader() + tr("disconnected"));

    // the 4 kinds of circumstances
    // 1. Just connected, with no object name : just remove it from player list
    // 2. Connected, with an object name : remove it, tell other clients and decrease signup_count
    // 3. Game is not started, but role is assigned, give it the default general(general2) and others same with fourth case
    // 4. Game is started, do not remove it just set its state as offline
    // all above should set its socket to NULL

    player->setSocket(NULL);

    if (player->objectName().isEmpty()) {
        // first case
        player->setParent(NULL);
        m_players.removeOne(player);
    } else if (player->getRole().isEmpty()) {
        // second case
        if (m_players.length() < player_count) {
            player->setParent(NULL);
            m_players.removeOne(player);

            if (player->getState() != "robot") {
                QString leaveStr = tr("<font color=#000000>Player <b>%1</b> left the game</font>").arg(player->screenName());
                speakCommand(player, QString(leaveStr.toUtf8().toBase64()));
            }

            doBroadcastNotify(S_COMMAND_REMOVE_PLAYER, player->objectName());
        }
    } else {
        // fourth case
        if (player->m_isWaitingReply)
            player->releaseLock(ServerPlayer::SEMA_COMMAND_INTERACTIVE);
        setPlayerProperty(player, "state", "offline");

        bool someone_is_online = false;
        foreach (ServerPlayer *player, m_players) {
            if (player->getState() == "online" || player->getState() == "trust") {
                someone_is_online = true;
                break;
            }
        }

        if (!someone_is_online) {
            game_state = -1;
            emit game_over(QString());
            return;
        }
    }

    if (player->isOwner()) {
        player->setOwner(false);
        broadcastProperty(player, "owner");
        foreach (ServerPlayer *p, m_players) {
            if (p->getState() == "online") {
                p->setOwner(true);
                broadcastProperty(p, "owner");
                break;
            }
        }
    }
}

void Room::trustCommand(ServerPlayer *player, const QVariant &)
{
    player->acquireLock(ServerPlayer::SEMA_MUTEX);
    if (player->isOnline()) {
        player->setState("trust");
        if (player->m_isWaitingReply) {
            player->releaseLock(ServerPlayer::SEMA_MUTEX);
            player->releaseLock(ServerPlayer::SEMA_COMMAND_INTERACTIVE);
        }
    } else
        player->setState("online");

    player->releaseLock(ServerPlayer::SEMA_MUTEX);
    broadcastProperty(player, "state");
    return;
}

void Room::pauseCommand(ServerPlayer *player, const QVariant &arg)
{
    if (canPause(player)){
		bool pause = arg.toBool();
		QMutexLocker locker(&m_mutex);
		if (game_paused != pause) {
			JsonArray arg;
			arg << S_GAME_EVENT_PAUSE << pause;
			doNotify(player, S_COMMAND_LOG_EVENT, arg);

			game_paused = pause;
			if (!game_paused)
				m_waitCond.wakeAll();
		}
	}
}

void Room::processRequestCheat(ServerPlayer *player, const QVariant &arg)
{
    player->m_cheatArgs = QVariant();
    if (!Config.EnableCheat) return;
    if (!arg.canConvert<JsonArray>() || !arg.value<JsonArray>().value(0).canConvert(QVariant::Int))
        return;
    //@todo: synchronize this
    player->m_cheatArgs = arg;
    player->releaseLock(ServerPlayer::SEMA_COMMAND_INTERACTIVE);
    return;
}

bool Room::makeSurrender(ServerPlayer *initiator)
{
    bool loyalGiveup = true;
    int loyalAlive = 0;
    bool renegadeGiveup = true;
    int renegadeAlive = 0;
    bool rebelGiveup = true;
    int rebelAlive = 0;

    // broadcast polling request
    QList<ServerPlayer *> playersAlive;
    foreach (ServerPlayer *player, m_players) {
        QString playerRole = player->getRole();
        if ((playerRole == "loyalist" || playerRole == "lord") && player->isAlive()) loyalAlive++;
        else if (playerRole == "rebel" && player->isAlive()) rebelAlive++;
        else if (playerRole == "renegade" && player->isAlive()) renegadeAlive++;

        if (player != initiator && player->isAlive() && player->isOnline()) {
            player->m_commandArgs = (initiator->getGeneral()->objectName());
            playersAlive << player;
        }
    }
    doBroadcastRequest(playersAlive, S_COMMAND_SURRENDER);

    // collect polls
    foreach (ServerPlayer *player, playersAlive) {
        bool result = false;
        if (!player->m_isClientResponseReady || !player->getClientReply().canConvert(QVariant::Bool))
            result = !player->isOnline();
        else
            result = player->getClientReply().toBool();

        QString playerRole = player->getRole();
        if (playerRole == "loyalist" || playerRole == "lord") {
            loyalGiveup &= result;
            if (player->isAlive()) loyalAlive++;
        } else if (playerRole == "rebel") {
            rebelGiveup &= result;
            if (player->isAlive()) rebelAlive++;
        } else if (playerRole == "renegade") {
            renegadeGiveup &= result;
            if (player->isAlive()) renegadeAlive++;
        }
    }

    // vote counting
    if (loyalGiveup && renegadeGiveup && !rebelGiveup)
        gameOver("rebel");
    else if (loyalGiveup && !renegadeGiveup && rebelGiveup)
        gameOver("renegade");
    else if (!loyalGiveup && renegadeGiveup && rebelGiveup)
        gameOver("lord+loyalist");
    else if (loyalGiveup && renegadeGiveup && rebelGiveup) {
        // if everyone give up, then ensure that the initiator doesn't win.
        QString playerRole = initiator->getRole();
        if (playerRole == "lord" || playerRole == "loyalist")
            gameOver(renegadeAlive >= rebelAlive ? "renegade" : "rebel");
        else if (playerRole == "renegade")
            gameOver(loyalAlive >= rebelAlive ? "loyalist+lord" : "rebel");
        else if (playerRole == "rebel")
            gameOver(renegadeAlive >= loyalAlive ? "renegade" : "loyalist+lord");
    }

    m_surrenderRequestReceived = false;

    initiator->setFlags("Global_ForbidSurrender");
    doNotify(initiator, S_COMMAND_ENABLE_SURRENDER, QVariant(false));
    return true;
}

void Room::processRequestSurrender(ServerPlayer *player, const QVariant &)
{
    //@todo: Strictly speaking, the client must be in the PLAY phase
    //@todo: return false for 3v3 and 1v1!!!
    if (!player->m_isWaitingReply)
        return;
    if (!_m_isFirstSurrenderRequest
        && _m_timeSinceLastSurrenderRequest.elapsed() <= Config.S_SURRENDER_REQUEST_MIN_INTERVAL)
        return; //@todo: warn client here after new protocol has been enacted on the warn request

    _m_isFirstSurrenderRequest = false;
    _m_timeSinceLastSurrenderRequest.restart();
    m_surrenderRequestReceived = true;
    player->releaseLock(ServerPlayer::SEMA_COMMAND_INTERACTIVE);
    return;
}

void Room::processClientPacket(const QString &request)
{
    Packet packet;
    if (packet.parse(request.toLatin1().constData())) {
        ServerPlayer *player = qobject_cast<ServerPlayer *>(sender());
#ifdef LOGNETWORK
        emit Sanguosha->logNetworkMessage("recv "+player->objectName()+":"+request);
#endif // LOGNETWORK
        if (game_state<0) {
            if (player && player->isOnline())
                doNotify(player, S_COMMAND_WARN, QString("GAME_OVER"));
            return;
        }
        if (packet.getPacketType() == S_TYPE_REPLY) {
            if (player == NULL) return;
            player->setClientReplyString(request);
            processResponse(player, &packet);
        } else if (packet.getPacketType() == S_TYPE_REQUEST || packet.getPacketType() == S_TYPE_NOTIFICATION) {
            Callback callback = m_callbacks[packet.getCommandType()];
            if (!callback) return;
            (this->*callback)(player, packet.getMessageBody());
        }
    }
}

void Room::addRobotCommand(ServerPlayer *player, const QVariant &arg)
{
    if ((player && !player->isOwner()) || !arg.canConvert(QVariant::Int))
        return;

    int n = 0;
    foreach (ServerPlayer *player, m_players) {
        if (player->getState() == "robot")
            n++;
    }

    int add_num = arg.toInt();
    if (add_num == -1)
        add_num = player_count - m_players.length();

    for (int i = 0; i < add_num; i++) {
        if (isFull()) return;
        ServerPlayer *robot = new ServerPlayer(this);
        robot->setState("robot");

        m_players << robot;

        //const QString robot_name = tr("Computer %1").arg(QChar('A' + n));
        n++;
        signup(robot, "神小杀0"+QString::number(n)+"号", Sanguosha->getRandomGeneralName(), true);

        //QString greeting = tr("Hello, I'm a robot").toUtf8().toBase64();
        //speakCommand(robot, greeting);

        broadcastProperty(robot, "state");
    }
}

ServerPlayer *Room::getOwner() const
{
    foreach (ServerPlayer *player, m_players)
        if (player->isOwner()) return player;
    return NULL;
}

void Room::toggleReadyCommand(ServerPlayer *, const QVariant &)
{
    if (game_state<1 && isFull())
        start();
}

void Room::signup(ServerPlayer *player, const QString &screen_name, const QString &avatar, bool is_robot)
{
    player->setObjectName(generatePlayerName());
    player->setProperty("avatar", avatar);
    player->setScreenName(screen_name);

    if (!is_robot) {
        notifyProperty(player, player, "objectName");

        if (!getOwner()) {
            player->setOwner(true);
            notifyProperty(player, player, "owner");
        }
    }

    // introduce the new joined player to existing players except himself
    player->introduceTo(NULL);

    if (is_robot)
        toggleReadyCommand(player, QVariant());
    else{
        QString greetingStr = tr("<font color=#EEB422>Player <b>%1</b> joined the game</font>").arg(screen_name);
        speakCommand(player, QString(greetingStr.toUtf8().toBase64()));
        player->startNetworkDelayTest();

        // introduce all existing player to the new joined
        foreach (ServerPlayer *p, m_players) {
            if (p != player) p->introduceTo(player);
        }
	}
}

void Room::assignGeneralsForPlayers(const QList<ServerPlayer *> &to_assign)
{
    QSet<QString> existed;
    foreach (ServerPlayer *player, m_players) {
        if (player->getGeneral())
            existed << player->getGeneralName();
        if (player->getGeneral2())
            existed << player->getGeneral2Name();
    }
    if (Config.Enable2ndGeneral) {
        foreach(QString name, BanPair::getAllBanSet())
            existed << name;
        if (to_assign.first()->getGeneral()) {
            foreach(QString name, BanPair::getSecondBanSet())
                existed << name;
        }
    }

    const int max_choice = (Config.EnableHegemony && Config.Enable2ndGeneral) ?
        Config.value("HegemonyMaxChoice", 7).toInt() :
        Config.value("MaxChoice", 5).toInt();
    const int total = Sanguosha->getGeneralCount();
    const int max_available = (total - existed.size()) / to_assign.length();
    const int choice_count = qMin(max_choice, max_available);

    QStringList choices = Sanguosha->getRandomGenerals(total - existed.size(), existed);

    if (Config.EnableHegemony) {
        if (to_assign.first()->getGeneral()) {
            foreach (ServerPlayer *sp, m_players) {
                QStringList old_list = sp->getSelected();
                sp->clearSelected();

                //keep legal generals
                foreach (QString name, old_list) {
                    if (Sanguosha->getGeneral(name)->getKingdom() != sp->getGeneral()->getKingdom()
                        || sp->findReasonable(old_list, true) == name) {
                        sp->addToSelected(name);
                        old_list.removeOne(name);
                    }
                }

                //drop the rest and add new generals
                while (old_list.length()) {
                    QString choice = sp->findReasonable(choices);
                    sp->addToSelected(choice);
                    old_list.pop_front();
                    choices.removeOne(choice);
                }
            }
            return;
        }
    }

    foreach (ServerPlayer *player, to_assign) {
        player->clearSelected();

        for (int i = 0; i < choice_count; i++) {
            QString choice = player->findReasonable(choices, true);
            if (choice.isEmpty()) break;
            player->addToSelected(choice);
            choices.removeOne(choice);
        }
    }
}

void Room::assignGeneralsForPlayersOfJianGeDefenseMode(const QList<ServerPlayer *> &to_assign)
{
    QMap<QString, QSet<QString> > existed;
    foreach (ServerPlayer *player, m_players) {
        if (player->property("jiange_defense_type").toString() != "general")
            continue;
        if (player->getGeneral())
            existed[player->getGeneral()->getKingdom()] << player->getGeneralName();
        if (player->getGeneral2())
            existed[player->getGeneral2()->getKingdom()] << player->getGeneral2Name();
    }
    if (Config.Enable2ndGeneral) {
        foreach(QString name, BanPair::getAllBanSet()){
            const General *gen = Sanguosha->getGeneral(name);
            if (gen) existed[gen->getKingdom()] << name;
        }
        if (to_assign.first()->getGeneral()) {
            foreach(QString name, BanPair::getSecondBanSet()){
                const General *gen = Sanguosha->getGeneral(name);
                if (gen) existed[gen->getKingdom()] << name;
            }
        }
    }

    const int max_choice = Config.value("MaxChoice", 5).toInt();
    QMap<QString, QStringList> general_choices;
    foreach (QString key, Config.JianGeDefenseKingdoms.keys()) {
        QString kingdom = Config.JianGeDefenseKingdoms[key];
        int total = Sanguosha->getGeneralCount(false, kingdom);
        general_choices[kingdom] = Sanguosha->getRandomGenerals(total - existed[kingdom].size(), existed[kingdom], kingdom);
    }

    foreach (ServerPlayer *player, to_assign) {
        QStringList choices;
        int choice_count = 0;
        QString kingdom = Config.JianGeDefenseKingdoms[player->getRole()];
        QString jiange_defense_type = player->property("jiange_defense_type").toString();
        if (jiange_defense_type == "general") {
            int total = Sanguosha->getGeneralCount(false, kingdom);
            int max_available = (total - existed[kingdom].size()) / 2;
            choice_count = qMin(max_choice, max_available);
            choices = general_choices[kingdom];
        } else if (jiange_defense_type == "machine") {
            choices = Config.JianGeDefenseMachine[kingdom];
            choice_count = choices.length();
        } else if (jiange_defense_type == "soul") {
            choices = Config.JianGeDefenseSoul[kingdom];
            choice_count = choices.length();
        } else
            Q_ASSERT(false);

        player->clearSelected();

        for (int i = 0; i < choice_count; i++) {
            QString choice = player->findReasonable(choices, true);
            if (choice.isEmpty()) break;
            player->addToSelected(choice);
            choices.removeOne(choice);
            if (jiange_defense_type == "general")
                general_choices[kingdom].removeOne(choice);
        }
    }
}

void Room::chooseGenerals(QList<ServerPlayer *> players)
{
    if (players.isEmpty()) players = m_players;
    // for lord.
    QString general = "sujiang";
    ServerPlayer *the_lord = getLord();
    if (!Config.EnableHegemony && players.contains(the_lord)) {
        QStringList lord_list;
        if (Config.EnableSame || mode == "03_1v2")
            lord_list = Sanguosha->getRandomGenerals(Config.value("MaxChoice", 5).toInt());
        else
			lord_list = Sanguosha->getRandomLords();

        general = askForGeneral(the_lord, lord_list);
        the_lord->setGeneralName(general);
		notifyProperty(the_lord, the_lord, "general");
        if (!Config.EnableBasara) {
            if (the_lord->hasHideSkill()){
				setPlayerProperty(the_lord, "yinni_general", general);
				general = "yinni_hide";
				the_lord->setGeneralName(general);
			}
            if (mode != "03_1v2")
				broadcastProperty(the_lord, "general", general);
        }
        if (Config.EnableSame) {
            foreach (ServerPlayer *p, players) {
                if (!p->isLord())
                    p->setGeneralName(general);
            }
            Config.Enable2ndGeneral = false;
            return;
        }
    }
    QList<ServerPlayer *> to_assign = players;
    if (the_lord && !Config.EnableHegemony)
		to_assign.removeOne(the_lord);

    assignGeneralsForPlayers(to_assign);
    foreach(ServerPlayer *player, to_assign)
        _setupChooseGeneralRequestArgs(player);

    doBroadcastRequest(to_assign, S_COMMAND_CHOOSE_GENERAL);
    foreach (ServerPlayer *player, to_assign) {
        if (player->getGeneral()) continue;
		QString generalName = player->getClientReply().toString();
		if((player->m_isClientResponseReady&&_setPlayerGeneral(player, generalName, true))
			||_setPlayerGeneral(player, _chooseDefaultGeneral(player), true)){
			if (player->hasHideSkill()) {
				generalName = player->getGeneralName();
				setPlayerProperty(player, "yinni_general", generalName);
				player->setGeneralName("yinni_hide");
			}
			notifyProperty(player, player, "general");
		}
    }

    if (Config.Enable2ndGeneral) {
        to_assign = players;
        assignGeneralsForPlayers(to_assign);
        foreach(ServerPlayer *player, to_assign)
            _setupChooseGeneralRequestArgs(player);

        doBroadcastRequest(to_assign, S_COMMAND_CHOOSE_GENERAL);
        foreach (ServerPlayer *player, to_assign) {
            if (player->getGeneral2() != NULL) continue;
			QString generalName = player->getClientReply().toString();
			if((player->m_isClientResponseReady&&_setPlayerGeneral(player, generalName, false))
				||_setPlayerGeneral(player, _chooseDefaultGeneral(player), false)){
				if(player->hasHideSkill(2)){
					generalName = player->getGeneral2Name();
					setPlayerProperty(player, "yinni_general2", generalName);
					player->setGeneral2Name("yinni_hide");
				}
				notifyProperty(player, player, "general2");
			}
        }
    }

    if (mode == "03_1v2" && the_lord)
        broadcastProperty(the_lord, "general", general);

    if (Config.EnableBasara) {
        foreach (ServerPlayer *player, m_players) {
            QStringList names;
            if (player->getGeneral()) {
                QString name = player->getGeneralName();
                names.append(name);
                player->setGeneralName("anjiang");
                notifyProperty(player, player, "general");
            }
            if (player->getGeneral2() && Config.Enable2ndGeneral) {
                QString name = player->getGeneral2Name();
                names.append(name);
                player->setGeneral2Name("anjiang");
                notifyProperty(player, player, "general2");
            }
            player->setProperty("basara_generals", names.join("+"));
            notifyProperty(player, player, "basara_generals");
        }
    }
	/*if (Config.value("EnableSUPERConvert", true).toBool() && mode != "05_ol") {
        foreach (ServerPlayer *p, m_players) {
            QStringList choicelist;
            foreach (QString gen, Sanguosha->getLimitedGeneralNames()) {
                if (p->getGeneralName().endsWith(gen.split("_").last()))
					choicelist << gen;
            }
            QString to_cv;
            if (choicelist.length() > 1) {
                AI *ai = p->getAI();
                if (ai) to_cv = askForChoice(p, "gamerule", choicelist.join("+"));
                else to_cv = askForGeneral(p, choicelist);
                p->setGeneralName(to_cv);
                if (Config.EnableBasara)
                    notifyProperty(p, p, "general", to_cv);
                else
                    broadcastProperty(p, "general", to_cv);
                if (Config.EnableSame) {
                    foreach (ServerPlayer *p, players) {
                        if (!p->isLord())
						p->setGeneralName(to_cv);
                    }
                    Config.Enable2ndGeneral = false;
                    return;
                }
				to_cv = Sanguosha->getGeneral(to_cv)->getKingdom();
				if (to_cv != p->getKingdom())
					setPlayerProperty(p, "kingdom", to_cv);
            }
            if (p->getGeneral2()) {
                QStringList choicelis;
				foreach (QString gen, Sanguosha->getLimitedGeneralNames()) {
					if (p->getGeneral2Name().endsWith(gen.split("_").last()))
                        choicelis << gen;
                }
                if (choicelis.length() > 1) {
                    AI *ai = p->getAI();
                    if (ai) to_cv = askForChoice(p, "gamerule", choicelis.join("+"));
                    else to_cv = askForGeneral(p, choicelis);
                    p->setGeneral2Name(to_cv);
                    if (Config.EnableBasara)
                        notifyProperty(p, p, "general2", to_cv);
                    else
                        broadcastProperty(p, "general2", to_cv);
                    if (Config.EnableSame) {
                        foreach (ServerPlayer *p, players) {
							if (!p->isLord())
							p->setGeneralName(to_cv);
                        }
                    }
                }
            }
        }
    }*/
}

void Room::chooseGeneralsOfJianGeDefenseMode()
{
    QList<ServerPlayer *> to_assign = m_players;

    assignGeneralsForPlayersOfJianGeDefenseMode(to_assign);
    foreach(ServerPlayer *player, to_assign)
        _setupChooseGeneralRequestArgs(player);

    doBroadcastRequest(to_assign, S_COMMAND_CHOOSE_GENERAL);
    foreach (ServerPlayer *player, to_assign) {
        if (player->getGeneral() != NULL) continue;
        QString generalName = player->getClientReply().toString();
        if (!player->m_isClientResponseReady || !_setPlayerGeneral(player, generalName, true)) {
            QString result = _chooseDefaultGeneral(player);
            if (player->property("jiange_defense_type").toString() != "general") { // randomly chosen
                QStringList selected = player->getSelected();
                result = selected.at(qrand() % selected.length());
            }
            _setPlayerGeneral(player, result, true);
        }
    }

    if (Config.Enable2ndGeneral) {
        QList<ServerPlayer *> to_assign;
        foreach (ServerPlayer *p, m_players) {
            if (p->property("jiange_defense_type").toString() == "general")
                to_assign << p;
        }
        assignGeneralsForPlayersOfJianGeDefenseMode(to_assign);
        foreach(ServerPlayer *player, to_assign)
            _setupChooseGeneralRequestArgs(player);

        doBroadcastRequest(to_assign, S_COMMAND_CHOOSE_GENERAL);
        foreach (ServerPlayer *player, to_assign) {
            if (player->getGeneral2() != NULL) continue;
            QString generalName = player->getClientReply().toString();
            if (!player->m_isClientResponseReady || !_setPlayerGeneral(player, generalName, false)) {
                _setPlayerGeneral(player, _chooseDefaultGeneral(player), false);
            }
        }
    }
}

bool Room::changeBGM(const QString &bgm_name, bool reset, QList<ServerPlayer *> to_assign)
{
	QString bgm = QString("audio/system/BGM/%1.ogg").arg(bgm_name);
	if (!QFile::exists(bgm)) return false;
	if(to_assign.isEmpty()) to_assign = m_players;
    JsonArray arg;
    arg << QSanProtocol::S_GAME_EVENT_CHANGE_BGM;
    arg << bgm;
    arg << reset;
    foreach (ServerPlayer *player, to_assign)
		doNotify(player, QSanProtocol::S_COMMAND_LOG_EVENT, arg);
	return true;
}

void Room::run()
{
    // initialize random seed for later use
    qsrand(QTime(0, 0, 0).secsTo(QTime::currentTime()));
    AIHumanized = Config.value("AIHumanized", true).toBool();
    Config.AIDelay = Config.OriginAIDelay;

    foreach (ServerPlayer *player, m_players) {
        //Ensure that the game starts with all player's mutex locked
        player->drainAllLocks();
        player->releaseLock(ServerPlayer::SEMA_MUTEX);
    }
#ifdef AUDIO_SUPPORT
	Audio::stopBGM();
#endif

    prepareForStart();

    bool using_countdown = true;
    if (_virtual || !property("to_test").toString().isEmpty())
        using_countdown = false;

#ifndef QT_NO_DEBUG
    using_countdown = false;
#endif

    if (using_countdown) {
        for (int i = Config.CountDownSeconds; i >= 0; i--) {
            doBroadcastNotify(S_COMMAND_START_IN_X_SECONDS, i);
            sleep(1);
        }
    } else
        doBroadcastNotify(S_COMMAND_START_IN_X_SECONDS, QVariant(0));

    if (scenario && !scenario->generalSelection()){
	} else if (mode == "06_3v3") {
        thread_3v3 = new RoomThread3v3(this);
        thread_3v3->start();

        connect(thread_3v3, SIGNAL(finished()), this, SLOT(startGame()));
        connect(thread_3v3, SIGNAL(finished()), thread_3v3, SLOT(deleteLater()));
		return;
    } else if (mode == "06_XMode") {
        thread_xmode = new RoomThreadXMode(this);
        thread_xmode->start();

        connect(thread_xmode, SIGNAL(finished()), this, SLOT(startGame()));
        connect(thread_xmode, SIGNAL(finished()), thread_xmode, SLOT(deleteLater()));
		return;
    } else if (mode == "02_1v1") {
        thread_1v1 = new RoomThread1v1(this);
        thread_1v1->start();

        connect(thread_1v1, SIGNAL(finished()), this, SLOT(startGame()));
        connect(thread_1v1, SIGNAL(finished()), thread_1v1, SLOT(deleteLater()));
		return;
    } else if (mode == "04_1v3") {
        ServerPlayer *lord = m_players.first();
        setPlayerProperty(lord, "general", "shenlvbu1");

        QStringList names;
        foreach (QString gen_name, GetConfigFromLuaState(lua, "hulao_generals").toStringList()) {
            if (gen_name.startsWith("-")) { // means banned generals
                names.removeOne(gen_name.mid(1));
            } else if (gen_name.startsWith("package:")) {
                QString pack_name = gen_name.mid(8);
                const Package *pack = Sanguosha->findChild<const Package *>(pack_name);
                if (pack) {
                    foreach(const General *general, pack->findChildren<const General *>()) {
                        if (general->isTotallyHidden()||names.contains(general->objectName())) continue;
						if(!Config.AddGodGeneral&&general->getKingdoms().contains("god")) continue;
                        names << general->objectName();
                    }
                }
            } else if (!names.contains(gen_name))
                names << gen_name;
        }

        foreach (ServerPlayer *player, m_players) {
            if (player == lord) continue;

            qShuffle(names);
            QStringList choices = names.mid(0, 3);
            QString name = askForGeneral(player, choices);

            setPlayerProperty(player, "general", name);
            names.removeOne(name);
        }
    } else if (mode == "04_boss") {
        ServerPlayer *lord = m_players.first();
        QStringList boss_lv_1 = Config.BossGenerals.first().split("+");
		if (Config.value("BossYanluo", false).toBool()){
			boss_lv_1.clear();
			boss_lv_1 << "yl_qinguang";
		}

        if (Config.value("OptionalBoss", false).toBool()) {
            QString gen = askForGeneral(lord, boss_lv_1);
            setPlayerProperty(lord, "general", gen);
        } else
            setPlayerProperty(lord, "general", boss_lv_1.at(qrand() % boss_lv_1.length()));
        setPlayerMark(lord, "BossMode_Boss", 1);

        QList<ServerPlayer *> players = m_players;
        players.removeOne(lord);
        chooseGenerals(players);
    } else if (mode == "05_ol") {
        QStringList jiang_list, bing_list;
        jiang_list << "godlai_zhangji" << "godlai_fanchou" << "godlai_niufudongxie" << "godlai_dongyue" << "godlai_lijue" << "godlai_guosi";
        bing_list << "godlai_longxiang" << "godlai_huben" << "godlai_fengyao" << "godlai_baolve" << "godlai_feixiong_right" << "godlai_feixiong_right";
        foreach (ServerPlayer *player, m_players) {
            if (player->isLord()) {

                QString jiang = askForGeneral(player, jiang_list);
                setPlayerProperty(player, "general", jiang);
                QString bing = bing_list[jiang_list.indexOf(jiang)];
                foreach (ServerPlayer *p, m_players) {
                    if (p->getRole() == "loyalist") {
                        setPlayerProperty(p, "general", bing);
                        if (bing == "godlai_feixiong_right")
                            bing = "godlai_feixiong_left";
                    }
                }
            }
        }
        foreach (ServerPlayer *player, m_players) {
            if (player->getRole() == "rebel") {
				jiang_list = Sanguosha->getRandomGenerals(5);

                QString general = askForGeneral(player, jiang_list);
                setPlayerProperty(player, "general", general);
            }
        }
    } else if (mode == "06_ol") {
        QStringList gui_list, list, god_list;
        gui_list << "hundun" << "qiongqi" << "taowu" << "taotie" << "yingzhao" << "xiangliu" << "zhuyan" << "bifang";
        foreach (ServerPlayer *player, m_players) {
            if (player->getRole() == "loyalist")
                setPlayerProperty(player, "general", "zhuyin");
            else if (player->isLord()) {

                QString general = askForGeneral(player, gui_list);
                setPlayerProperty(player, "general", general);
            }
        }
        foreach (QString god, Sanguosha->getLimitedGeneralNames("god"))
			if (god.contains("shen")) list << god;
        for (int i = 0; i < Config.value("fuck_god_spinbox", 3).toInt(); ++i) {
            if (list.isEmpty()) continue;
			QString god = list.at(qrand()%list.length());
            list.removeOne(god);
            god_list << god;
        }
        foreach (ServerPlayer *player, m_players) {
            if (player->getRole() == "rebel") {
				list = Sanguosha->getRandomGenerals(5);
                list << god_list;

                QString general = askForGeneral(player, list);
                setPlayerProperty(player, "general", general);
                if (god_list.contains(general))
                    god_list.removeOne(general);
            }
        }
    } else if (mode == "08_defense") {
        QStringList type_list;
        type_list << "machine" << "general" << "soul" << "general"
            << "general" << "soul" << "general" << "machine";
        for (int i = 0; i < 8; i++)
            setPlayerProperty(m_players.at(i), "jiange_defense_type", type_list.at(i));
        chooseGeneralsOfJianGeDefenseMode();
    } else
        chooseGenerals();
	startGame();

	if (QFile::exists("lua/ai/cstring")){
		QStringList pns;
		foreach (General *general, Sanguosha->findChildren<General *>()) {
			if(general->isTotallyHidden()) continue;
			QString pn = general->objectName();
			if (!QFile::exists("image/fullskin/generals/full/"+pn+".jpg"))
				output(pn+"-full_jpg");
			if (!QFile::exists("image/generals/card/"+pn+".jpg"))
				output(pn+"-card_jpg");
			if (!QFile::exists("audio/death/"+pn+".ogg"))
				output(pn+"-death_ogg");
			foreach (const Skill *vs, general->getVisibleSkillList()) {
				pn = vs->objectName();
				if(pns.contains(pn)) continue;
				if (vs->getSources().isEmpty())
					output(pn+"-ogg");
				QString t = Sanguosha->translate("$"+pn+"1");
				if(t.contains(pn)) output(pn+"-translate");
				pns << pn;
			}
			foreach (QString pn, general->getRelatedSkillNames()) {
				if(pn.contains("#")||pns.contains(pn)) continue;
				if (!QFile::exists("audio/skill/"+pn+".ogg")&&!QFile::exists("audio/skill/"+pn+"1.ogg"))
					output(pn+"-ogg");
				QString t = Sanguosha->translate("$"+pn+"1");
				if(t.contains(pn)) output(pn+"-translate");
				pns << pn;
			}
		}
	}
}

void Room::assignRoles()
{
    QStringList roles = Sanguosha->getRoleList(mode);
    if (mode == "04_2v2") {
        roles.clear();
        int i = qrand() % 2;
        if (i == 0) roles << "loyalist" << "rebel" << "rebel" << "loyalist";
        else roles << "rebel" << "loyalist" << "loyalist" << "rebel";
    } else if (mode != "08_defense" && mode != "05_ol" && mode != "06_ol")
        qShuffle(roles);

    int n = m_players.count();
    for (int i = 0; i < n; i++) {
        ServerPlayer *player = m_players[i];
        QString role = roles.at(i);
        player->setRole(role);
        if ((role == "lord" && !ServerInfo.EnableHegemony) || mode.contains("_"))
			//|| mode == "06_ol"|| mode == "05_ol" || mode == "04_1v3" || mode == "04_boss" || mode == "08_defense" || mode == "03_1v2" || mode == "04_2v2")
            broadcastProperty(player, "role", role);
		else
            notifyProperty(player, player, "role");
    }
}

void Room::swapSeat(ServerPlayer *a, ServerPlayer *b)
{
	//ServerPlayer *ap = m_players.first();
    int seat1 = m_players.indexOf(a);
    int seat2 = m_players.indexOf(b);
    m_players.swap(seat1, seat2);/*

    QList<ServerPlayer *> aps;
    foreach(ServerPlayer *p, m_players){
		if (p==ap||aps.contains(ap))
			aps << p;
	}
    foreach(ServerPlayer *p, m_players){
		if (!aps.contains(p)) aps << p;
	}
	m_players = aps;*/
	QStringList player_circle;
    foreach(ServerPlayer *player, m_players)
        player_circle << player->objectName();
    doBroadcastNotify(S_COMMAND_ARRANGE_SEATS, JsonUtils::toJsonArray(player_circle));

    m_alivePlayers.clear();
    for (int i = 0; i < m_players.length(); i++) {
        ServerPlayer *player = m_players.at(i);
        if (player->isAlive()) {
            m_alivePlayers << player;
            player->setSeat(m_alivePlayers.length());
        } else
            player->setSeat(0);

        broadcastProperty(player, "seat");

        player->setPlayerSeat(i + 1);
        broadcastProperty(player, "player_seat");

        player->setNext(m_players.at((i + 1) % m_players.length()));
    }
}

void Room::adjustSeats()
{
    int n = 0;
	foreach (ServerPlayer *p, m_players) {
        if (p->getRoleEnum() == Player::Lord)
            break;
		n++;
    }
    QList<ServerPlayer *> players;
    for (int j = n; j < m_players.length(); j++)
        players << m_players.at(j);
    for (int j = 0; j < n; j++)
        players << m_players.at(j);

    m_players = players;

    QStringList player_circle;
    for (int i = 0; i < players.length(); i++) {
        players.at(i)->setSeat(i + 1);
        players.at(i)->setPlayerSeat(i + 1);
        broadcastProperty(players.at(i), "player_seat");
        player_circle << players.at(i)->objectName();
    }

    // tell the players about the seat, and the first is always the lord
    doBroadcastNotify(S_COMMAND_ARRANGE_SEATS, JsonUtils::toJsonArray(player_circle));
}

int Room::getCardFromPile(const QString &card_pattern)
{
    if (m_drawPile->isEmpty())
        swapPile();

    if (card_pattern.startsWith("@")) {
        if (card_pattern == "@duanliang") {
            foreach (int card_id, *m_drawPile) {
                const Card *card = Sanguosha->getCard(card_id);
                if (card->isBlack() && (card->isKindOf("BasicCard") || card->isKindOf("EquipCard")))
                    return card_id;
            }
        }
    } else {
        foreach (int card_id, *m_drawPile) {
            if (Sanguosha->getCard(card_id)->objectName() == card_pattern)
                return card_id;
        }
    }

    return -1;
}

QString Room::_chooseDefaultGeneral(ServerPlayer *player) const
{
    //Q_ASSERT(!player->getSelected().isEmpty());
    if (Config.EnableHegemony && Config.Enable2ndGeneral) {
        foreach (QString name, player->getSelected()) {
            //Q_ASSERT(!name.isEmpty());
			const General *gen = player->getGeneral();
            if (gen != NULL) { // choosing first general
                if (name == player->getGeneralName()) continue;
                if (Sanguosha->getGeneral(name)->getKingdom() == gen->getKingdom())
                    return name;
            } else {
                gen = Sanguosha->getGeneral(name);
				foreach (QString other, player->getSelected()) { // choosing second general
                    if (name == other) continue;
                    if (gen->getKingdom() == Sanguosha->getGeneral(other)->getKingdom())
                        return name;
                }
            }
        }
        //Q_ASSERT(false);
        return QString();
    } else {
        GeneralSelector *selector = GeneralSelector::getInstance();
        return selector->selectFirst(player, player->getSelected());
    }
}

bool Room::_setPlayerGeneral(ServerPlayer *player, const QString &generalName, bool isFirst)
{
    if (!Sanguosha->getGeneral(generalName) || (!Config.FreeChoose && !player->getSelected().contains(generalName)))
        return false;

    if (isFirst) {
        player->setGeneralName(generalName);
        notifyProperty(player, player, "general", generalName);
    } else {
        player->setGeneral2Name(generalName);
        notifyProperty(player, player, "general2", generalName);
    }
    return true;
}

void Room::speakCommand(ServerPlayer *player, const QVariant &arg)
{
#define _NO_BROADCAST_SPEAKING {\
								broadcast = false;\
								JsonArray nbbody;\
								nbbody << player->objectName();\
								nbbody << arg;\
								doNotify(player, S_COMMAND_SPEAK, nbbody);\
                               }
    bool broadcast = true;
    if (player) {
        QString sentence = QString::fromUtf8(QByteArray::fromBase64(arg.toString().toLatin1()));
        if (sentence.startsWith("$")) {
            QString new_sentence = sentence;
            new_sentence = new_sentence.mid(1);
            QStringList _new_sentence = new_sentence.split(":");

            if (_new_sentence.length() == 1) {
                QString audio = QString("audio/skill/%1.ogg").arg(new_sentence);
                if (QFile::exists(audio)) {
                    if (Sanguosha->translate(sentence) != sentence) {
                        JsonArray body;
                        body << player->objectName() << Sanguosha->translate(sentence).toUtf8().toBase64();
                        doBroadcastNotify(S_COMMAND_SPEAK, body);
                    }
                    broadcastSkillInvoke(new_sentence);
                }
            } else if (_new_sentence.length() == 2) {
                QString audio = QString("audio/skill/%1%2.ogg").arg(_new_sentence.first()).arg(_new_sentence.last());
                if (QFile::exists(audio)) {
                    QString _sentence = "$" + _new_sentence.first() + _new_sentence.last();
                    if (Sanguosha->translate(_sentence) != _sentence) {
                        JsonArray body;
                        body << player->objectName() << QVariant::fromValue(Sanguosha->translate(_sentence).toUtf8().toBase64());
                        doBroadcastNotify(S_COMMAND_SPEAK, body);
                    }
                    broadcastSkillInvoke(_new_sentence.first(), _new_sentence.last().toInt());
                }
            }
            return;
        } else if (sentence.startsWith("~")) {
            QString new_sentence = sentence;
            new_sentence = new_sentence.mid(1);
            QString filename = QString("audio/death/%1.ogg").arg(new_sentence);
            if (Sanguosha->translate(sentence) != sentence) {
                JsonArray body;
                body << player->objectName() << Sanguosha->translate(sentence).toUtf8().toBase64();
                doBroadcastNotify(S_COMMAND_SPEAK, body);
            }
            Sanguosha->playAudioEffect(filename);
            return;
        }
    }

    if (player && Config.EnableCheat) {
        QString sentence = QString::fromUtf8(QByteArray::fromBase64(arg.toString().toLatin1()));
        if (sentence == ".BroadcastRoles") {
            _NO_BROADCAST_SPEAKING
			foreach(ServerPlayer *p, m_alivePlayers)
                broadcastProperty(p, "role", p->getRole());
        } else if (sentence.startsWith(".BroadcastRoles=")) {
            _NO_BROADCAST_SPEAKING
			QString name = sentence.mid(12);
            foreach (ServerPlayer *p, m_alivePlayers) {
                if (p->objectName() == name || p->getGeneralName() == name) {
                    broadcastProperty(p, "role", p->getRole());
                    break;
                }
            }
        } else if (sentence == ".ShowHandCards") {
            _NO_BROADCAST_SPEAKING
			QString split("----------");
            split = split.toUtf8().toBase64();

            JsonArray body;
            body << player->objectName() << split;
            doNotify(player, S_COMMAND_SPEAK, body);

            foreach (ServerPlayer *p, m_alivePlayers) {
                if (!p->isKongcheng()) {
                    QStringList handcards;
					foreach(int id, p->handCards())
                        handcards << QString("<b>%1</b>").arg(Sanguosha->getEngineCard(id)->getLogName());
                    QString hand = handcards.join(", ");
                    hand = hand.toUtf8().toBase64();

                    JsonArray body;
                    body << p->objectName() << hand;
                    doNotify(player, S_COMMAND_SPEAK, body);
                }
            }
            doNotify(player, S_COMMAND_SPEAK, body);
        } else if (sentence.startsWith(".ShowHandCards=")) {
            _NO_BROADCAST_SPEAKING
			QString name = sentence.mid(15);
            foreach (ServerPlayer *p, m_alivePlayers) {
                if (p->objectName() == name || p->getGeneralName() == name) {
                    if (!p->isKongcheng()) {
                        QStringList handcards;
                        foreach(int id, p->handCards())
                            handcards << QString("<b>%1</b>").arg(Sanguosha->getEngineCard(id)->getLogName());
                        QString hand = handcards.join(", ");
                        hand = hand.toUtf8().toBase64();

                        JsonArray body;
                        body << p->objectName() << hand;
                        doNotify(player, S_COMMAND_SPEAK, body);
                    }
                    break;
                }
            }
        } else if (sentence.startsWith(".ShowPrivatePile=")) {
            _NO_BROADCAST_SPEAKING
			QStringList arg = sentence.mid(17).split(":");
            if (arg.length() == 2) {
                QString name = arg.first();
                QString pile_name = arg.last();
                foreach (ServerPlayer *p, m_alivePlayers) {
                    if (p->objectName() == name || p->getGeneralName() == name) {
                        if (!p->getPile(pile_name).isEmpty()) {
                            QStringList pile_cards;
                            foreach(int id, p->getPile(pile_name))
                                pile_cards << QString("<b>%1</b>").arg(Sanguosha->getEngineCard(id)->getLogName());
                            QString pile = pile_cards.join(", ");
                            pile = pile.toUtf8().toBase64();

                            JsonArray body;
                            body << p->objectName() << pile;
                            doNotify(player, S_COMMAND_SPEAK, body);
                        }
                        break;
                    }
                }
            }
        } else if (sentence == ".ShowHuashen") {
            _NO_BROADCAST_SPEAKING
			QList<ServerPlayer *> zuocis = findPlayersBySkillName("huashen");
            zuocis = zuocis + findPlayersBySkillName("olhuashen");
            foreach (ServerPlayer *zuoci, zuocis) {
				QStringList huashen_name;
                foreach(QVariant name, zuoci->tag["Huashens"].toList())
                    huashen_name << QString("<b>%1</b>").arg(Sanguosha->translate(name.toString()));
                QString huashen = huashen_name.join(", ");
                huashen = huashen.toUtf8().toBase64();

                JsonArray body;
                body << zuoci->objectName() << huashen;
                doNotify(player, S_COMMAND_SPEAK, body);
            }
        } else if (sentence.startsWith(".SetAIDelay=")) {
            _NO_BROADCAST_SPEAKING
			bool ok = false;
            int delay = sentence.mid(12).toInt(&ok);
            if (ok) {
                Config.AIDelay = Config.OriginAIDelay = delay;
                Config.setValue("OriginAIDelay", delay);
            }
        } else if (sentence.startsWith(".SetGameMode=")) {
            _NO_BROADCAST_SPEAKING
			QString name = sentence.mid(13);
            setTag("NextGameMode", name);
        } else if (sentence.startsWith(".SecondGeneral=")) {
            _NO_BROADCAST_SPEAKING
			QString prop = sentence.mid(15);
            setTag("NextGameSecondGeneral", !prop.isEmpty() && prop != "0" && prop != "false");
        } else if (sentence == ".Pause") {
            _NO_BROADCAST_SPEAKING
			pauseCommand(player, true);
        } else if (sentence == ".Resume") {
            _NO_BROADCAST_SPEAKING
			pauseCommand(player, false);
        }
    }
    if (broadcast && player) {
        JsonArray body;
        body << player->objectName() << arg;
        doBroadcastNotify(S_COMMAND_SPEAK, body);
    }
    return;
#undef _NO_BROADCAST_SPEAKING
}

void Room::processResponse(ServerPlayer *player, const Packet *packet)
{
    player->acquireLock(ServerPlayer::SEMA_MUTEX);
    bool success = false;
    if (player == NULL)
        emit room_message(tr("Unable to parse player"));
    else if (!player->m_isWaitingReply || player->m_isClientResponseReady)
        emit room_message(tr("Server is not waiting for reply from %1").arg(player->objectName()));
    else if (packet->getCommandType() != player->m_expectedReplyCommand)
        emit room_message(tr("Reply command should be %1 instead of %2")
        .arg(player->m_expectedReplyCommand).arg(packet->getCommandType()));
    else if (packet->localSerial != player->m_expectedReplySerial)
        emit room_message(tr("Reply serial should be %1 instead of %2")
        .arg(player->m_expectedReplySerial).arg(packet->localSerial));
    else
        success = true;

    if (!success) {
        player->releaseLock(ServerPlayer::SEMA_MUTEX);
        return;
    } else {
        _m_semRoomMutex.acquire();
        if (_m_raceStarted) {
            player->setClientReply(packet->getMessageBody());
            player->m_isClientResponseReady = true;
            // Warning: the statement below must be the last one before releasing the lock!!!
            // Any statement after this statement will totally compromise the synchronization
            // because getRaceResult will then be able to acquire the lock, reading a non-null
            // raceWinner and proceed with partial data. The current implementation is based on
            // the assumption that the following line is ATOMIC!!!
            // @todo: Find a Qt atomic semantic or use _asm to ensure the following line is atomic
            // on a multi-core machine. This is the core to the whole synchornization mechanism for
            // broadcastRaceRequest.
            _m_raceWinner = player;
            // the _m_semRoomMutex.release() signal is in getRaceResult();
            _m_semRaceRequest.release();
        } else {
            _m_semRoomMutex.release();
            player->setClientReply(packet->getMessageBody());
            player->m_isClientResponseReady = true;
            player->releaseLock(ServerPlayer::SEMA_COMMAND_INTERACTIVE);
        }

        player->releaseLock(ServerPlayer::SEMA_MUTEX);
    }
}

CardUseStruct Room::getUseStruct(const Card *card)
{
    return getTag("UseHistory"+card->toString()).value<CardUseStruct>();
}

bool Room::useCard(const CardUseStruct &use, bool add_history)
{
    CardUseStruct new_use = use;
	return useCard(new_use, add_history);
}

bool Room::useCard(CardUseStruct &use, bool add_history)
{
    QList<int> ids, hands = use.from->handCards();
    if (use.card->isVirtualCard()) ids = use.card->getSubcards();
    else ids << use.card->getId();
    use.m_isHandcard = ids.length()>0;
	foreach (int id, ids) {
		if (!hands.contains(id)) {
			use.m_isHandcard = false;
			break;
		}
	}
    use.m_addHistory = add_history;
	tag.remove("UseHistory"+use.card->toString());
    const Card *card = use.card->validate(use);
    if (!card) return false;
    if (use.from->isCardLimited(card,card->getHandlingMethod())&&(!card->canRecast()||use.from->isCardLimited(card,Card::MethodRecast)))
        return false;
	add_history = false;
	QString key = use.card->getClassName();
	if (use.card->inherits("LuaSkillCard"))
		key = "#" + use.card->objectName();
	if (use.m_addHistory && hasCurrent()){
		if (key == "Analeptic"){
			add_history = true;
			addPlayerHistory(use.from, key);
		}else if (use.from->getPhase() == Player::Play) {
			addPlayerHistory(NULL, "pushPile");
			addPlayerHistory(use.from, key);
			add_history = true;
		}
	}
    try {
        if (use.card->getRealCard() == card) {
            if (!use.card->isVirtualCard()) {
                WrappedCard *wrapped = Sanguosha->getWrappedCard(ids.first());
                if (wrapped&&wrapped->isModified())
                    broadcastUpdateCard(m_players, ids.first(), wrapped);
                else
                    broadcastResetCard(m_players, ids.first());
            }
			use.card->onUse(this, use);
        } else {
            use.card = card;
            return useCard(use, add_history);
        }
    } catch (TriggerEvent triggerEvent) {
        if (triggerEvent == StageChange || triggerEvent == TurnBroken) {
            CardMoveReason reason(CardMoveReason::S_REASON_UNKNOWN, use.from->objectName(), use.card->getSkillName(), QString());
            if (use.to.size() == 1) reason.m_targetId = use.to.first()->objectName();
			CardsMoveStruct move(QList<int>(), use.from, NULL, Player::PlaceTable, Player::DiscardPile, reason);
            foreach (int id, ids) {
                if (getCardPlace(id) == Player::PlaceTable)
                    move.card_ids << id;
            }
            moveCardsAtomic(move, true);
            QVariant data = QVariant::fromValue(use);
            use.from->setFlags("Global_ProcessBroken");
            thread->trigger(CardFinished, this, use.from, data);
            use.from->setFlags("-Global_ProcessBroken");
            foreach (ServerPlayer *p, m_alivePlayers) {
                p->removeQinggangTag(use.card);
                foreach (QString flag, p->getFlagList()) {
                    if (flag == "Global_GongxinOperator")
                        setPlayerFlag(p, "-" + flag);
                }
            }
            foreach (int id, pile1) {
                if (getCardPlace(id) == Player::PlaceJudge)
                    moveCardTo(Sanguosha->getCard(id), NULL, Player::DiscardPile, true);
                setCardFlag(id, "-using");
            }
        }
        throw triggerEvent;
    }
    if(add_history&&!use.m_addHistory)
		addPlayerHistory(use.from, key, -1);
	return true;
}

void Room::loseHp(ServerPlayer *victim, int lose, bool ignore_hujia, ServerPlayer *from, const QString &reason)
{
    HpLostStruct lost;
    lost.from = from;
    lost.to = victim;
    lost.lose = lose;
    lost.reason = reason;
    lost.ignore_hujia = ignore_hujia;
	loseHp(lost);
}

void Room::loseHp(const HpLostStruct &lost_data)
{
    QVariant data = QVariant::fromValue(lost_data);

    if (lost_data.to->isDead()||thread->trigger(PreHpLost, this, lost_data.to, data)) return;

    HpLostStruct lost = data.value<HpLostStruct>();
    if (lost.lose <= 0 || !lost.to || lost.to->isDead()) return;

	int hujia = lost.to->getHujia();
    if (hujia > 0 && !lost.ignore_hujia) {
        int need_lose = lost.lose;
        lost.lose -= hujia;
        lost.to->loseHujia(lost.lose >= 0 ? hujia : need_lose);
    }

    if (lost.lose > 0) {
        LogMessage log;
        log.type = "#LoseHp";
        log.from = lost.to;
        log.arg = QString::number(lost.lose);
        sendLog(log);

        JsonArray arg;
        arg << lost.to->objectName() << -lost.lose << -1;
        doBroadcastNotify(S_COMMAND_CHANGE_HP, arg);

        setTag("HpChangedData", data);
        setPlayerProperty(lost.to, "hp", lost.to->getHp() - lost.lose);
    }

    thread->trigger(HpLost, this, lost.to, data);
}

void Room::changePlayerMaxHp(ServerPlayer *player, int change, const QString &reason)
{
    if (change == 0 || player->isDead() || player->inYinniState())
        return;

    MaxHpStruct maxhp(player, change, reason);
    QVariant data = QVariant::fromValue(maxhp);
    if (thread->trigger(MaxHpChange, this, player, data)) return;

    maxhp = data.value<MaxHpStruct>();
    if (!maxhp.who || maxhp.who->isDead()) return;

    if (maxhp.change>0) {
        maxhp.who->setMaxHp(maxhp.who->getMaxHp() + maxhp.change);
        broadcastProperty(maxhp.who, "maxhp");

        LogMessage log;
        log.type = "#GainMaxHp";
        log.from = maxhp.who;
        log.arg = QString::number(maxhp.change);
        sendLog(log);

        log.type = "#GetHp";
        log.arg = QString::number(maxhp.who->getHp());
        log.arg2 = QString::number(maxhp.who->getMaxHp());
        sendLog(log);

        thread->trigger(MaxHpChanged, this, maxhp.who, data);
    } else if(maxhp.change<0){
        maxhp.who->setMaxHp(qMax(maxhp.who->getMaxHp() + maxhp.change, 0));
        broadcastProperty(maxhp.who, "maxhp");
        broadcastProperty(maxhp.who, "hp");

        LogMessage log;
        log.type = "#LoseMaxHp";
        log.from = maxhp.who;
        log.arg = QString::number(qAbs(maxhp.change));
        sendLog(log);

        JsonArray arg;
        arg << maxhp.who->objectName() << maxhp.change;
        doBroadcastNotify(S_COMMAND_CHANGE_MAXHP, arg);

        if (maxhp.who->getMaxHp() <= 0) killPlayer(maxhp.who);
        else thread->trigger(MaxHpChanged, this, maxhp.who, data);
    }
}

void Room::loseMaxHp(ServerPlayer *victim, int lose, const QString &reason)
{
    changePlayerMaxHp(victim, -lose, reason);
}

void Room::gainMaxHp(ServerPlayer *player, int gain, const QString &reason)
{
    changePlayerMaxHp(player, gain, reason);
}

bool Room::changeMaxHpForAwakenSkill(ServerPlayer *player, int magnitude, const QString &reason)
{
    addPlayerMark(player, "@waked");
    int n = player->getMark("@waked");
    if (magnitude < 0) {
        if (Config.Enable2ndGeneral && player->getGeneral() && player->getGeneral2()
            && Config.MaxHpScheme > 0 && Config.PreventAwakenBelow3 && player->getMaxHp() <= 3) {
            setPlayerMark(player, "AwakenLostMaxHp", 1);
        } else
            loseMaxHp(player, -magnitude, reason);
    } else if (magnitude > 0)
        gainMaxHp(player, magnitude, reason);
    return player->getMark("@waked") >= n;
}

void Room::recover(ServerPlayer *player, const RecoverStruct &recover, bool set_emotion)
{
    if (player->isDead() || recover.recover <= 0) return;

    QVariant data = QVariant::fromValue(recover);
    if (thread->trigger(StartHpRecover,this,player,data)||player->getLostHp()<=0||thread->trigger(PreHpRecover,this,player,data)) return;

    if (player->hasFlag("Global_Dying")&&recover.who) {
        QStringList list = player->tag["MyDyingSaver"].toStringList();
        list << recover.who->objectName();
        setPlayerProperty(player, "MyDyingSaver", list);
    }

    RecoverStruct recover_struct = data.value<RecoverStruct>();
    recover_struct.recover = qMin(player->getMaxHp() - player->getHp(), recover_struct.recover);

	setEmotion(player, "recover_hp");

	JsonArray arg;
    arg << player->objectName() << recover_struct.recover << (recover.card&&recover.card->isKindOf("Peach")?0:1);
    doBroadcastNotify(S_COMMAND_CHANGE_HP, arg);

    setTag("HpChangedData", data);
    setPlayerProperty(player, "hp", qMin(player->getHp() + recover_struct.recover, player->getMaxHp()));

    if (set_emotion)
        setEmotion(player, "recover");

    if (player->getHp() > 0 && player->hasFlag("Global_Dying")) {
        setPlayerFlag(player, "-Global_Dying");
        QStringList currentdying = getTag("CurrentDying").toStringList();
        currentdying.removeOne(player->objectName());
        setTag("CurrentDying", currentdying);
    }

    thread->trigger(HpRecover, this, player, data);
}

void Room::changeKingdom(ServerPlayer *player, const QString &kingdom)
{
    QVariant data = kingdom;
    if (kingdom.isEmpty()||player->getKingdom()==kingdom||thread->trigger(KingdomChange,this,player,data)) return;
    if (player->getKingdom()==data.toString()) return;
	LogMessage log;
	log.type = "#ChangeKingdom2";
	log.from = player;
	log.arg = player->getKingdom();
	log.arg2 = data.toString();
    static QMap<QString, QString> colorQString;
    if (colorQString.isEmpty()) {
        QVariantMap map = GetValueFromLuaState(lua, "config", "kingdom_colors").toMap();
        QMapIterator<QString, QVariant> itor(map);
        while (itor.hasNext()) {
            itor.next();
            colorQString[itor.key()] = itor.value().toString();
        }
    }
	log.arg3 = colorQString[player->getKingdom()];
	log.arg4 = colorQString[data.toString()];
	sendLog(log);
	setPlayerProperty(player,"kingdom",data);
}

ServerPlayer *Room::getSaver(ServerPlayer *player) const
{
    QStringList list = player->property("MyDyingSaver").toStringList();
    if (list.isEmpty()) return NULL;
    foreach (ServerPlayer *p, m_alivePlayers) {
        if (p->objectName() == list.first())
            return p;
    }
    return NULL;
}

bool Room::cardEffect(const Card *card, ServerPlayer *from, ServerPlayer *to, bool multiple)
{
    CardEffectStruct effect;
    effect.card = card;
    effect.from = from;
    effect.to = to;
    effect.multiple = multiple;
    return cardEffect(effect);
}

bool Room::cardEffect(CardEffectStruct &effect)
{
    bool cancel = false;
	QVariant data = QVariant::fromValue(effect);
    if (effect.to->isAlive()) { // Be care!!!
        // No skills should be triggered here!
        thread->trigger(CardEffect, this, effect.to, data);
		effect = data.value<CardEffectStruct>();
        // Make sure that effectiveness of Slash isn't judged here!
        if (thread->trigger(CardEffected, this, effect.to, data)) {
            if (effect.to->hasFlag("Global_NonSkillNullify"))
                effect.to->setFlags("-Global_NonSkillNullify");
            else
                setEmotion(effect.to, "skill_nullify");
        } else
            cancel = true;
		effect = data.value<CardEffectStruct>();
		effect.to->removeQinggangTag(effect.card);
    }
    thread->trigger(PostCardEffected, this, effect.to, data);
    return cancel;
}

bool Room::isJinkEffected(ServerPlayer *user, const Card *jink)
{
    //Q_ASSERT(jink->isKindOf("Jink"));
    QVariant jink_data = QVariant::fromValue(jink);
    return !thread->trigger(JinkEffect, this, user, jink_data);
}

void Room::damage(const DamageStruct &damage)
{
    if (damage.damage<1 || !damage.to || damage.to->isDead()) return;

    try {
        bool prevented = true;
		DamageStruct damage_struct = damage;
		QVariant data = QVariant::fromValue(damage);
        do {
            if (!damage_struct.tips.contains("ConfirmDamage")){//(!damage_struct.chain && !damage_struct.transfer) {
                damage_struct.tips << "STARTDAMAGE:" + QString::number(damage_struct.damage);
				if(damage_struct.reason.isEmpty()&&damage_struct.card)
					damage_struct.reason = damage_struct.card->getSkillName();
                damage_struct.tips << "ConfirmDamage";
                data.setValue(damage_struct);
                if (thread->trigger(ConfirmDamage, this, damage_struct.from, data))
                    break;
                damage_struct = data.value<DamageStruct>();
            }

            if (thread->trigger(Predamage, this, damage_struct.from, data))
                break;
            damage_struct = data.value<DamageStruct>();

            if (thread->trigger(DamageForseen, this, damage_struct.to, data))
                break;
            damage_struct = data.value<DamageStruct>();

            if (damage_struct.from && thread->trigger(DamageCaused, this, damage_struct.from, data))
				break;
            damage_struct = data.value<DamageStruct>();

            damage_struct.to->tag.remove("TransferDamage");
            if (thread->trigger(DamageInflicted, this, damage_struct.to, data)) {
                // Make sure that the trigger in which 'TransferDamage' tag is set returns TRUE
                DamageStruct transfer_damage = damage_struct.to->tag["TransferDamage"].value<DamageStruct>();
                if (transfer_damage.to) this->damage(transfer_damage);
                break;
            }
            damage_struct = data.value<DamageStruct>();

            prevented = false;
            m_damageStack.push_back(damage_struct);
            setTag("CurrentDamageStruct", data);

            //thread->trigger(PreDamageDone, this, damage_struct.to, data);

            if (damage_struct.from) {
                addPlayerMark(damage_struct.from, "damage_point_round", damage_struct.damage);
                if (damage_struct.from->getPhase() == Player::Play)
                    addPlayerMark(damage_struct.from, "damage_point_play_phase", damage_struct.damage);
                if (damage_struct.from != damage_struct.to)
                    addPlayerMark(damage_struct.from, "damage_point_turn-Clear", damage_struct.damage);
            }

            thread->trigger(DamageDone, this, damage_struct.to, data);
            damage_struct = data.value<DamageStruct>();

            if (damage_struct.from && !damage_struct.from->hasFlag("Global_DebutFlag"))
                thread->trigger(Damage, this, damage_struct.from, data);

            if (!damage_struct.to->hasFlag("Global_DebutFlag"))
                thread->trigger(Damaged, this, damage_struct.to, data);
        } while (false);

        damage_struct.prevented = prevented;
		data.setValue(damage_struct);

        thread->trigger(DamageComplete, this, damage_struct.to, data);

        if (!prevented) {
            m_damageStack.pop();
            if (m_damageStack.isEmpty()) removeTag("CurrentDamageStruct");
            else setTag("CurrentDamageStruct", QVariant::fromValue(m_damageStack.first()));
        }
    } catch (TriggerEvent triggerEvent) {
        if (triggerEvent == StageChange || triggerEvent == TurnBroken) {
            removeTag("CurrentDamageStruct");
            m_damageStack.clear();
        }
        throw triggerEvent;
    }
}

bool Room::hasWelfare(const ServerPlayer *player) const
{
    if (mode == "06_3v3")
        return player->isLord() || player->getRole() == "renegade";
    if (mode == "03_1v2")
        return player->isLord();
    else if (Config.EnableHegemony || mode == "06_XMode")
        return false;
    return player->isLord() && player_count > 4;
}

ServerPlayer *Room::getFront(ServerPlayer *a, ServerPlayer *b) const
{
    QList<ServerPlayer *> players = getAllPlayers(true);
    if (players.indexOf(a) < players.indexOf(b))
        return a;
    return b;
}

void Room::reconnect(ServerPlayer *player, ClientSocket *socket)
{
    player->setSocket(socket);
    player->setState("online");

    marshal(player);

    broadcastProperty(player, "state");
}

void Room::marshal(ServerPlayer *player)
{
    notifyProperty(player, player, "objectName");
    notifyProperty(player, player, "role");
    notifyProperty(player, player, "flags", "marshalling");

    foreach (ServerPlayer *p, m_players) {
        if (p != player)
            p->introduceTo(player);
    }

    QStringList player_circle;
    foreach(ServerPlayer *player, m_players)
        player_circle << player->objectName();
    doNotify(player, S_COMMAND_ARRANGE_SEATS, JsonUtils::toJsonArray(player_circle));

    doNotify(player, S_COMMAND_START_IN_X_SECONDS, QVariant(0));

    foreach (ServerPlayer *p, m_players) {
        notifyProperty(player, p, "general");

        if (p->getGeneral2())
            notifyProperty(player, p, "general2");

        notifyProperty(player, p, "state");
    }

    if (game_state>0) {
        doNotify(player, S_COMMAND_GAME_START, QVariant());

        QList<int> drawPile = Sanguosha->getRandomCards();
        doNotify(player, S_COMMAND_AVAILABLE_CARDS, JsonUtils::toJsonArray(drawPile));
    }

    foreach(ServerPlayer *p, m_players)
        p->marshal(player);

    notifyProperty(player, player, "flags", "-marshalling");

    if (game_state>0) {
        doNotify(player, S_COMMAND_UPDATE_PILE, QVariant(m_drawPile->length()));

        if (!m_fillAGarg.isNull()) {
            doNotify(player, S_COMMAND_FILL_AMAZING_GRACE, m_fillAGarg);
            foreach(const QVariant &takeAGarg, m_takeAGargs.value<JsonArray>())
                doNotify(player, S_COMMAND_TAKE_AMAZING_GRACE, takeAGarg);
        }

        QVariant discard = JsonUtils::toJsonArray(*m_discardPile);
        doNotify(player, S_COMMAND_SYNCHRONIZE_DISCARD_PILE, discard);
    }
}

void Room::startGame()
{
    m_alivePlayers = m_players;
    if (mode != "08_defense") {
        for (int i = 0; i < player_count - 1; i++)
            m_players.at(i)->setNext(m_players.at(i + 1));
        m_players.last()->setNext(m_players.first());
    } else {
        QList<int> next_list;
        next_list << 0 << 7 << 1 << 6 << 2 << 5 << 3 << 4;
        for (int i = 0; i < player_count - 1; i++)
            m_players.at(next_list.at(i))->setNext(m_players.at(next_list.at(i + 1)));
        m_players.at(4)->setNext(m_players.first());
    }

    foreach (ServerPlayer *player, m_players) {
        //Q_ASSERT(player->getGeneral());
		if (player->getGeneral()){
			int max_hp = player->getGeneralMaxHp();
			int start_hp = player->getGeneralStartHp();

			player->setMaxHp(max_hp);
			player->setHp(qMin(start_hp,max_hp));

			int hujia = player->getGeneralStartHujia();
			if (hujia > 0) addPlayerMark(player, "@HuJia", hujia);

			if (!Config.EnableBasara){
				broadcastProperty(player, "general");
				if(Config.Enable2ndGeneral && mode != "02_1v1" && mode != "06_3v3" && mode != "06_XMode" && mode != "04_1v3")
					broadcastProperty(player, "general2");
			}
			if (mode == "02_1v1")
				doBroadcastNotify(getOtherPlayers(player, true), S_COMMAND_REVEAL_GENERAL, JsonArray() << player->objectName() << player->getGeneralName());				

			broadcastProperty(player, "hp");
			broadcastProperty(player, "maxhp");

			//if (mode == "06_3v3" || mode == "06_XMode")
				//broadcastProperty(player, "role");
		}
        // setup AI
        AI *ai = cloneAI(player);
        ais << ai;
        player->setAI(ai);
    }

    preparePlayers();

    doBroadcastNotify(S_COMMAND_AVAILABLE_CARDS, JsonUtils::toJsonArray(*m_drawPile));
    doBroadcastNotify(S_COMMAND_GAME_START, QVariant());

    game_state = 1;

    Server *server = qobject_cast<Server *>(parent());
    foreach (ServerPlayer *player, m_players) {
        if (player->getState() == "online")
            server->signupPlayer(player);
    }

    current = m_alivePlayers.first();

    // initialize the place_map and owner_map;
    foreach(int card_id, *m_drawPile)
        setCardMapping(card_id, NULL, Player::DrawPile);

    doBroadcastNotify(S_COMMAND_UPDATE_PILE, QVariant(m_drawPile->length()));

    thread = new RoomThread(this);

	foreach (const EquipCard *e, Sanguosha->findChildren<const EquipCard *>()) {
		const TriggerSkill *ts = Sanguosha->getTriggerSkill(e->objectName());
		if (ts) thread->addTriggerSkill(ts);
	}
    if (mode != "02_1v1" && mode != "06_3v3" && mode != "06_XMode")
        _m_roomState.reset();
    connect(thread, SIGNAL(started()), this, SIGNAL(game_start()));

    if (!_virtual) thread->start();
}

bool Room::notifyProperty(ServerPlayer *playerToNotify, const ServerPlayer *propertyOwner, const char *propertyName, const QString &value)
{
    JsonArray arg;
    if (propertyOwner == playerToNotify)
        arg << QSanProtocol::S_PLAYER_SELF_REFERENCE_ID;
    else arg << propertyOwner->objectName();
    arg << propertyName;
    arg << (value.isEmpty()?propertyOwner->property(propertyName).toString():value);
    return doNotify(playerToNotify, S_COMMAND_SET_PROPERTY, arg);
}

bool Room::broadcastProperty(ServerPlayer *player, const char *property_name, const QString &value)
{
    if (strcmp(property_name, "role") == 0)
        player->setShownRole(true);

    JsonArray arg;
    arg << player->objectName() << property_name << (value.isEmpty()?player->property(property_name).toString():value);
    return doBroadcastNotify(S_COMMAND_SET_PROPERTY, arg);
}

QList<int> Room::drawCardsList(ServerPlayer *player, int n, const QString &reason, bool isTop, bool visible)
{
    if (n<1||(!player->isAlive()&&reason!="reform")) return QList<int>();
	
    DrawStruct draw;
	draw.who = player;
	draw.num = n;
	draw.reason = reason;
	draw.top = isTop;
	draw.visible = visible;
	QVariant data = QVariant::fromValue(draw);
	thread->trigger(DrawNCards, this, draw.who, data);
	draw = data.value<DrawStruct>();
	
    CardsMoveStruct move;
    move.card_ids = getNCards(draw.num, false, draw.top);
	move.open = draw.visible;
    move.from = NULL;
    move.to = draw.who;
    move.to_place = Player::PlaceHand;
    move.reason = CardMoveReason(CardMoveReason::S_REASON_DRAW, draw.who->objectName(), reason, QString());
    moveCardsAtomic(move, visible);
	draw.card_ids = move.card_ids;
	data.setValue(draw);
	thread->trigger(AfterDrawNCards, this, draw.who, data);
	
    return move.card_ids;
}

void Room::drawCards(ServerPlayer *player, int n, const QString &reason, bool isTop, bool visible)
{
    QList<ServerPlayer *> players;
    players.append(player);
    drawCards(players, n, reason, isTop, visible);
}

void Room::drawCards(QList<ServerPlayer *> players, int n, const QString &reason, bool isTop, bool visible)
{
    QList<int> n_list;
    n_list.append(n);
    drawCards(players, n_list, reason, isTop, visible);
}

void Room::drawCards(QList<ServerPlayer *> players, QList<int> n_list, const QString &reason, bool isTop, bool visible)
{
	QList<CardsMoveStruct> moves;
    QHash<ServerPlayer *, QVariant> datas;
	for (int i = 0; i < players.length(); i++) {
        DrawStruct draw;
		draw.who = players[i];
        if (!draw.who->isAlive() && reason != "reform") continue;
		draw.num = n_list[qMin(i, n_list.length()-1)];
        if (draw.num < 1) continue;
		draw.reason = reason;
		draw.top = isTop;
		draw.visible = visible;
		QVariant data = QVariant::fromValue(draw);
		thread->trigger(DrawNCards, this, draw.who, data);
		draw = data.value<DrawStruct>();
		
		CardsMoveStruct move;
        move.card_ids = getNCards(draw.num, false, draw.top);
        move.open = draw.visible;
        move.from = NULL;
        move.to = draw.who;
        move.to_place = Player::PlaceHand;
        move.reason = CardMoveReason(CardMoveReason::S_REASON_DRAW, draw.who->objectName(), reason, QString());
        moves.append(move);
		draw.card_ids = move.card_ids;
		datas[draw.who] = QVariant::fromValue(draw);
    }
    moveCardsAtomic(moves, visible);
	
    foreach (ServerPlayer *p, datas.keys())
		thread->trigger(AfterDrawNCards, this, p, datas[p]);
}

void Room::throwCard(const Card *card, ServerPlayer *who, ServerPlayer *thrower)
{
    CardMoveReason reason;
	reason.m_reason = CardMoveReason::S_REASON_THROW;
	reason.m_playerId = who ? who->objectName() : QString();
	if (thrower) {
        reason.m_reason = CardMoveReason::S_REASON_DISMANTLE;
        reason.m_targetId = who ? who->objectName() : QString();
        reason.m_playerId = thrower->objectName();
    }
	reason.m_extraData = QVariant::fromValue(card);
    reason.m_skillName = card->getSkillName();
    throwCard(card, reason, who, thrower);
}

void Room::throwCard(const Card *card, const CardMoveReason &reason, ServerPlayer *who, ServerPlayer *thrower)
{
    QList<int> to_discard;
    if (card->isVirtualCard()){
        to_discard = card->getSubcards();
		if (to_discard.isEmpty()) return;
	}else
        to_discard << card->getId();

    LogMessage log;
	log.type = "$EnterDiscardPile";
    if (who) {
		log.type = "$DiscardCard";
		log.from = who;
        if (thrower) {
            log.type = "$DiscardCardByOther";
            log.from = thrower;
            log.to << who;
        }
    }
    log.card_str = ListI2S(to_discard).join("+");
    sendLog(log);
	CardsMoveStruct move(to_discard, who, NULL, Player::PlaceUnknown, Player::DiscardPile, reason);
	moveCardsAtomic(move, true);
}

void Room::throwCard(int card_id, ServerPlayer *who, ServerPlayer *thrower)
{
    throwCard(Sanguosha->getCard(card_id), who, thrower);
}

void Room::throwCard(int card_id, const QString &skill_name, ServerPlayer *who, ServerPlayer *thrower)
{
    throwCard(Sanguosha->getCard(card_id), skill_name, who, thrower);
}

void Room::throwCard(const Card *card, const QString &skill_name, ServerPlayer *who, ServerPlayer *thrower)
{
    CardMoveReason reason;
	reason.m_reason = CardMoveReason::S_REASON_THROW;
	reason.m_playerId = who ? who->objectName() : QString();
    if (thrower) {
        reason.m_reason = CardMoveReason::S_REASON_DISMANTLE;
        reason.m_targetId = who ? who->objectName() : QString();
        reason.m_playerId = thrower->objectName();
    }
	reason.m_extraData = QVariant::fromValue(card);
    reason.m_skillName = skill_name;
    throwCard(card, reason, who, thrower);
}

void Room::throwCard(QList<int> card_ids, const QString &skill_name, ServerPlayer *who, ServerPlayer *thrower)
{
	DummyCard *dummy = new DummyCard(card_ids);
    throwCard(dummy, skill_name, who, thrower);
	dummy->deleteLater();
}

RoomThread *Room::getThread() const
{
    return thread;
}

void Room::moveCardTo(const Card *card, ServerPlayer *dstPlayer, Player::Place dstPlace, bool forceMoveVisible, bool guanxin)
{
    moveCardTo(card, dstPlayer, dstPlace, CardMoveReason(CardMoveReason::S_REASON_UNKNOWN, QString()), forceMoveVisible, guanxin);
}

void Room::moveCardTo(const Card *card, ServerPlayer *dstPlayer, Player::Place dstPlace,
    const CardMoveReason &reason, bool forceMoveVisible, bool guanxin)
{
    moveCardTo(card, NULL, dstPlayer, dstPlace, QString(), reason, forceMoveVisible, guanxin);
}

void Room::moveCardTo(const Card *card, ServerPlayer *srcPlayer, ServerPlayer *dstPlayer, Player::Place dstPlace,
    const CardMoveReason &reason, bool forceMoveVisible, bool guanxin)
{
    moveCardTo(card, srcPlayer, dstPlayer, dstPlace, QString(), reason, forceMoveVisible, guanxin);
}

void Room::moveCardTo(const Card *card, ServerPlayer *srcPlayer, ServerPlayer *dstPlayer, Player::Place dstPlace,
    const QString &pileName, const CardMoveReason &reason, bool forceMoveVisible, bool guanxin)
{
    CardsMoveStruct move;
    if (card->isVirtualCard()) {
        move.card_ids = card->getSubcards();
        if (move.card_ids.isEmpty()) return;
    } else
        move.card_ids << card->getId();
    move.to = dstPlayer;
    move.to_place = dstPlace;
    move.to_pile_name = pileName;
    move.from = srcPlayer;
    move.reason = reason;
    moveCardsAtomic(move, forceMoveVisible, guanxin);
}

void Room::_fillMoveInfo(CardsMoveStruct &moves, int id) const
{
	ServerPlayer *owner = getCardOwner(id);
	if(moves.from!=owner&&owner) moves.from = owner;
	moves.from_place = getCardPlace(id);
    if (moves.from) { // Hand/Equip/Judge
        moves.from_player_name = moves.from->objectName();
        if (moves.from_place == Player::PlaceSpecial || moves.from_place == Player::PlaceTable)
            moves.from_pile_name = moves.from->getPileName(id);
    }
    if (moves.to) {
        moves.to_player_name = moves.to->objectName();
        if (moves.to_place == Player::PlaceSpecial || moves.to_place == Player::PlaceTable)
            moves.to_pile_name = moves.to->getPileName(id);
    }
}

static bool CompareByActionOrder_OneTime(CardsMoveOneTimeStruct move1, CardsMoveOneTimeStruct move2)
{
    Player *a = move1.from, *b = move2.from;
    if (a == NULL) a = move1.to;
    if (b == NULL) b = move2.to;

    if (a == NULL || b == NULL) return a != NULL;
    ServerPlayer *sa = (ServerPlayer *)a, *sb = (ServerPlayer *)b;
    return sa->getRoom()->getFront(sa, sb) == sa;
}

static bool CompareByActionOrder(CardsMoveStruct move1, CardsMoveStruct move2)
{
    Player *a = move1.from, *b = move2.from;
    if (a == NULL) a = move1.to;
    if (b == NULL) b = move2.to;

    if (a == NULL || b == NULL) return a != NULL;
    ServerPlayer *sa = (ServerPlayer *)a, *sb = (ServerPlayer *)b;
    return sa->getRoom()->getFront(sa, sb) == sa;
}

QList<CardsMoveOneTimeStruct> Room::_mergeMoves(QList<CardsMoveStruct> cards_moves)
{
    QMap<_MoveMergeClassifier, QList<CardsMoveStruct> > moveMap;
    foreach (CardsMoveStruct cards_move, cards_moves) {
        _MoveMergeClassifier classifier(cards_move);
        moveMap[classifier].append(cards_move);
    }
    QList<CardsMoveOneTimeStruct> result;
    foreach (_MoveMergeClassifier cls, moveMap.keys()) {
        CardsMoveOneTimeStruct moveOneTime;
        moveOneTime.from = cls.m_from;
        moveOneTime.reason = cls.m_reason;//moveMap[cls].first().reason;
        moveOneTime.to = cls.m_to;
        moveOneTime.to_place = cls.m_to_place;
        moveOneTime.to_pile_name = cls.m_to_pile_name;
        foreach (CardsMoveStruct move, moveMap[cls]) {
            moveOneTime.card_ids.append(move.card_ids);
            for (int i = 0; i < move.card_ids.length(); i++) {
                moveOneTime.from_places.append(move.from_place);
                moveOneTime.from_pile_names.append(move.from_pile_name);
                moveOneTime.open.append(move.open);
            }
			moveOneTime.is_last_handcard = move.is_last_handcard;
			moveOneTime.last_hand_suits << move.last_hand_suits;
        }
        result.append(moveOneTime);
    }
    if (result.length()>1)
        qSort(result.begin(), result.end(), CompareByActionOrder_OneTime);
    return result;
}

QList<CardsMoveStruct> Room::_separateMoves(QList<CardsMoveOneTimeStruct> moveOneTimes)
{
    QList<QList<int> > ids;
    QList<_MoveSeparateClassifier> classifiers;
    foreach (CardsMoveOneTimeStruct moveOneTime, moveOneTimes) {
        for (int i = 0; i < moveOneTime.card_ids.length(); i++) {
            _MoveSeparateClassifier classifier(moveOneTime, i);
            if (classifiers.contains(classifier))
                ids[classifiers.indexOf(classifier)] << moveOneTime.card_ids[i];
            else {
                classifiers << classifier;
                QList<int> new_ids;
                new_ids << moveOneTime.card_ids[i];
                ids << new_ids;
            }
        }
    }

	QList<CardsMoveStruct> card_moves;
    foreach (_MoveSeparateClassifier cls, classifiers) {
        CardsMoveStruct card_move;
        card_move.from = cls.m_from;
        card_move.to = cls.m_to;
        if (cls.m_from) card_move.from_player_name = cls.m_from->objectName();
        if (cls.m_to) card_move.to_player_name = cls.m_to->objectName();
        card_move.from_place = cls.m_from_place;
        card_move.to_place = cls.m_to_place;
        card_move.from_pile_name = cls.m_from_pile_name;
        card_move.to_pile_name = cls.m_to_pile_name;
        card_move.open = cls.m_open;
        card_move.card_ids = ids.takeFirst();
        card_move.reason = cls.m_reason;

        if (cls.m_from_place==Player::PlaceHand) {
            QList<int> hands = cls.m_from->handCards();
            if (hands.length()>0) {
                foreach(int id, card_move.card_ids){
                    hands.removeOne(id);
                    QString str = Sanguosha->getCard(id)->getSuitString();
                    if (card_move.last_hand_suits.contains(str)) continue;
                    card_move.last_hand_suits << str;

                    foreach (int hand_id, hands) {
                        if (Sanguosha->getCard(hand_id)->getSuitString() == str) {
                            card_move.last_hand_suits.removeOne(str);
                            break;
                        }
                    }
				}
                card_move.is_last_handcard = hands.isEmpty();
            }
        }
        card_moves.append(card_move);
    }
    if (card_moves.length()>1)
        qSort(card_moves.begin(), card_moves.end(), CompareByActionOrder);
    return card_moves;
}

void Room::moveCardsAtomic(CardsMoveStruct cards_move, bool forceMoveVisible, bool guanxing)
{
    moveCardsAtomic(QList<CardsMoveStruct>() << cards_move, forceMoveVisible, guanxing);
}

void Room::moveCardsAtomic(QList<CardsMoveStruct> cards_moves, bool forceMoveVisible, bool guanxing)
{
    cards_moves = _breakDownCardMoves(cards_moves);
	if(cards_moves.length()<1) return;
    QList<CardsMoveOneTimeStruct> moveOneTimes = _mergeMoves(cards_moves);
    foreach (ServerPlayer *player, getAllPlayers()) {
        for (int i = 0; i < moveOneTimes.length(); i++) {
            QVariant data = QVariant::fromValue(moveOneTimes[i]);
            thread->trigger(BeforeCardsMove, this, player, data);
            moveOneTimes[i] = data.value<CardsMoveOneTimeStruct>();
        }
    }
    cards_moves = _separateMoves(moveOneTimes);
	if(cards_moves.length()<1) return;
    notifyMoveCards(true, cards_moves, forceMoveVisible);
    // First, process remove card
    foreach(CardsMoveStruct move, cards_moves){
		foreach(int id, move.card_ids){
            if (move.from) move.from->removeCard(Sanguosha->getCard(id), move.from_place);
            switch (move.from_place) {
            case Player::DiscardPile: m_discardPile->removeAll(id); break;
            case Player::DrawPile: m_drawPile->removeAll(id); break;
            case Player::PlaceSpecial: table_cards.removeAll(id); break;
            default: break;
            }
        }
        updateCardsOnLose(move);
		foreach(int id, move.card_ids)
            setCardMapping(id, (ServerPlayer *)move.to, move.to_place);
        updateCardsOnGet(move);
    }
    notifyMoveCards(false, cards_moves, forceMoveVisible);
    foreach(CardsMoveStruct move, cards_moves){
		foreach(int id, move.card_ids){
            clearCardTip(id);
            const Card *card = Sanguosha->getCard(id);
            if (forceMoveVisible) setCardFlag(card, "visible");
            else setCardFlag(card, "-visible");
            if (move.to) move.to->addCard(card, move.to_place);
            switch (move.to_place) {
            case Player::DiscardPile: m_discardPile->prepend(id); break;
            case Player::DrawPile: m_drawPile->prepend(id); break;
            case Player::PlaceSpecial: table_cards.append(id); break;
            default: break;
            }
        }
        if (move.from_place == Player::DrawPile || move.to_place == Player::DrawPile){
            doBroadcastNotify(S_COMMAND_UPDATE_PILE, QVariant(m_drawPile->length()));
			if(guanxing && move.to_place == Player::DrawPile){
				ServerPlayer *from = (ServerPlayer *)move.from;
				if (!from) from = findChild<ServerPlayer *>(move.reason.m_playerId);
				if (from && from->isAlive()) askForGuanxing(from, getNCards(move.card_ids.length(), false), GuanxingUpOnly, false);
			}
		}
    }
    moveOneTimes = _mergeMoves(cards_moves);
    foreach (ServerPlayer *player, getAllPlayers()) {
        foreach (CardsMoveOneTimeStruct moveOneTime, moveOneTimes) {
            QVariant data = QVariant::fromValue(moveOneTime);
            thread->trigger(CardsMoveOneTime, this, player, data);
        }
    }
}

QList<CardsMoveStruct> Room::_breakDownCardMoves(QList<CardsMoveStruct> cards_moves)
{
	QList<int> ids;
	QList<CardsMoveStruct> all_sub_moves;
    foreach(CardsMoveStruct move, cards_moves){
        QMap<_MoveSourceClassifier, QList<int> > moveMap;
		Player*m_from = move.from;
		foreach(int id, move.card_ids){
            if(ids.contains(id)) continue;
			move.from = m_from;
			_fillMoveInfo(move, id);
            _MoveSourceClassifier classifier(move);
            moveMap[classifier] << id;
			ids << id;
        }
        foreach (_MoveSourceClassifier cls, moveMap.keys()){
			cls.copyTo(move);
            if (move.from!=move.to||move.from_place!=move.to_place||move.from_pile_name!=move.to_pile_name){
				move.card_ids = moveMap[cls];
				all_sub_moves << move;
			}
        }
    }
    return all_sub_moves;
}

void Room::moveCardsToEndOfDrawpile(ServerPlayer *player, QList<int> card_ids, const QString &skill_name, bool forceMoveVisible, bool guanxing)
{
    QList<CardsMoveStruct> moves;
    CardMoveReason reason(CardMoveReason::S_REASON_PUT_END, player->objectName(), skill_name, QString());
    CardsMoveStruct move(card_ids, NULL, Player::DrawPile, reason);
    moves << move;
    moves = _breakDownCardMoves(moves);
	if(moves.length()<1) return;
    QList<CardsMoveOneTimeStruct> moveOneTimes = _mergeMoves(moves);
    foreach (ServerPlayer *player, getAllPlayers()) {
        for (int i = 0; i < moveOneTimes.length(); i++) {
            QVariant data = QVariant::fromValue(moveOneTimes[i]);
            thread->trigger(BeforeCardsMove, this, player, data);
            moveOneTimes[i] = data.value<CardsMoveOneTimeStruct>();
        }
    }
    moves = _separateMoves(moveOneTimes);
	if(moves.length()<1) return;
    notifyMoveCards(true, moves, forceMoveVisible);
    // First, process remove card
    foreach(CardsMoveStruct move, moves){
		foreach(int id, move.card_ids){
            if (move.from) move.from->removeCard(Sanguosha->getCard(id), move.from_place);
            switch (move.from_place) {
            case Player::DiscardPile: m_discardPile->removeAll(id); break;
            case Player::DrawPile: m_drawPile->removeAll(id); break;
            case Player::PlaceSpecial: table_cards.removeAll(id); break;
            default: break;
            }
        }
        updateCardsOnLose(move);
		foreach(int id, move.card_ids)
            setCardMapping(id, (ServerPlayer *)move.to, move.to_place);
        updateCardsOnGet(move);
    }
    notifyMoveCards(false, moves, forceMoveVisible);
    foreach(CardsMoveStruct move, moves){
		foreach(int id, move.card_ids){
            clearCardTip(id);
            const Card *card = Sanguosha->getCard(id);
            if (forceMoveVisible) setCardFlag(card, "visible");
            else setCardFlag(card, "-visible");
            if (move.to) move.to->addCard(card, move.to_place);
            switch (move.to_place) {
            case Player::DiscardPile: m_discardPile->prepend(id); break;
            case Player::DrawPile: m_drawPile->append(id); break;
            case Player::PlaceSpecial: table_cards.append(id); break;
            default: break;
            }
        }
        if (move.from_place == Player::DrawPile || move.to_place == Player::DrawPile){
            doBroadcastNotify(S_COMMAND_UPDATE_PILE, QVariant(m_drawPile->length()));
			if(guanxing && move.to_place == Player::DrawPile){
				ServerPlayer *from = (ServerPlayer *)move.from;
				if (!from) from = findChild<ServerPlayer *>(move.reason.m_playerId);
				if (from && from->isAlive()) askForGuanxing(from, getNCards(move.card_ids.length(), false, false), GuanxingDownOnly, false);
			}
		}
    }
    //trigger event
    moveOneTimes = _mergeMoves(moves);
    foreach (ServerPlayer *player, getAllPlayers()) {
        foreach (CardsMoveOneTimeStruct moveOneTime, moveOneTimes) {
            QVariant data = QVariant::fromValue(moveOneTime);
            thread->trigger(CardsMoveOneTime, this, player, data);
        }
    }
}

void Room::moveCardsInToDrawpile(ServerPlayer *player, const Card *card, const QString &skill_name, int n, bool forceMoveVisible)
{
    QList<int> card_ids;
    if (card->isVirtualCard())
        card_ids = card->getSubcards();
    else card_ids << card->getId();
    return moveCardsInToDrawpile(player, card_ids, skill_name, n, forceMoveVisible);
}

void Room::moveCardsInToDrawpile(ServerPlayer *player, int card_id, const QString &skill_name, int n, bool forceMoveVisible)
{
    //Q_ASSERT(card_id >= 0);
    QList<int> card_ids;
    card_ids << card_id;
    return moveCardsInToDrawpile(player, card_ids, skill_name, n, forceMoveVisible);
}

void Room::moveCardsInToDrawpile(ServerPlayer *player, QList<int> card_ids, const QString &skill_name, int n, bool forceMoveVisible)
{
    //Q_ASSERT(card_ids.length()>0);
    int length = m_drawPile->length();
    if (n <= 0) n = qrand()%length + 1;
    if (n >= length || length == 0) return moveCardsToEndOfDrawpile(player, card_ids, skill_name, forceMoveVisible);
    QList<CardsMoveStruct> moves;
    CardMoveReason reason(CardMoveReason::S_REASON_SHUFFLE, player->objectName(), skill_name, QString());
    CardsMoveStruct move(card_ids, NULL, Player::DrawPile, reason);
    moves << move;
    moves = _breakDownCardMoves(moves);
	if(moves.length()<1) return;
    QList<CardsMoveOneTimeStruct> moveOneTimes = _mergeMoves(moves);
    foreach (ServerPlayer *p, getAllPlayers()) {
        for (int i = 0; i < moveOneTimes.length(); i++) {
            QVariant data = QVariant::fromValue(moveOneTimes[i]);
            thread->trigger(BeforeCardsMove, this, p, data);
            moveOneTimes[i] = data.value<CardsMoveOneTimeStruct>();
        }
    }
    moves = _separateMoves(moveOneTimes);
	if(moves.length()<1) return;
    notifyMoveCards(true, moves, forceMoveVisible);
    // First, process remove card
    foreach(CardsMoveStruct move, moves){
		foreach(int id, move.card_ids){
            if (move.from) // Hand/Equip/Judge
                move.from->removeCard(Sanguosha->getCard(id), move.from_place);
            switch (move.from_place) {
            case Player::DiscardPile: m_discardPile->removeAll(id); break;
            case Player::DrawPile: m_drawPile->removeAll(id); break;
            case Player::PlaceSpecial: table_cards.removeAll(id); break;
            default: break;
            }
        }
        updateCardsOnLose(move);
		foreach(int id, move.card_ids)
            setCardMapping(id, (ServerPlayer *)move.to, move.to_place);
        updateCardsOnGet(move);
    }
    notifyMoveCards(false, moves, forceMoveVisible);
    QList<int> ncards;
    for (int m = 1; m < n; m++)
       ncards << m_drawPile->takeFirst();
    // Now, process add cards
    foreach(CardsMoveStruct move, moves){
		foreach(int id, move.card_ids){
            m_drawPile->prepend(id);
            clearCardTip(id);
            const Card *card = Sanguosha->getCard(id);
            if (forceMoveVisible) setCardFlag(card, "visible");
            else setCardFlag(card, "-visible");
        }
    }
    returnToTopDrawPile(ncards);
    //trigger event
    moveOneTimes = _mergeMoves(moves);
    foreach (ServerPlayer *p, getAllPlayers()) {
        foreach (CardsMoveOneTimeStruct moveOneTime, moveOneTimes) {
            QVariant data = QVariant::fromValue(moveOneTime);
            thread->trigger(CardsMoveOneTime, this, p, data);
        }
    }
}

void Room::shuffleIntoDrawPile(ServerPlayer *player, QList<int> card_ids, const QString &skill_name, bool forceMoveVisible)
{
    QList<CardsMoveStruct> moves;
    CardMoveReason reason(CardMoveReason::S_REASON_SHUFFLE, player ? player->objectName() : QString(), skill_name, QString());
    CardsMoveStruct move(card_ids, NULL, Player::DrawPile, reason);
    moves << move;
    moves = _breakDownCardMoves(moves);
	if(moves.length()<1) return;
    QList<CardsMoveOneTimeStruct> moveOneTimes = _mergeMoves(moves);
    foreach (ServerPlayer *p, getAllPlayers()) {
        for (int i = 0; i < moveOneTimes.length(); i++) {
            QVariant data = QVariant::fromValue(moveOneTimes[i]);
            thread->trigger(BeforeCardsMove, this, p, data);
            moveOneTimes[i] = data.value<CardsMoveOneTimeStruct>();
        }
    }
    moves = _separateMoves(moveOneTimes);
	if(moves.length()<1) return;
    notifyMoveCards(true, moves, forceMoveVisible);
    // First, process remove card
    foreach(CardsMoveStruct move, moves){
		foreach(int id, move.card_ids){
            if (move.from) // Hand/Equip/Judge
                move.from->removeCard(Sanguosha->getCard(id), move.from_place);
            switch (move.from_place) {
            case Player::DiscardPile: m_discardPile->removeAll(id); break;
            case Player::DrawPile: m_drawPile->removeAll(id); break;
            case Player::PlaceSpecial: table_cards.removeAll(id); break;
            default: break;
            }
        }
        updateCardsOnLose(move);
		foreach(int id, move.card_ids)
            setCardMapping(id, (ServerPlayer *)move.to, move.to_place);
        updateCardsOnGet(move);
    }
    notifyMoveCards(false, moves, forceMoveVisible);
    // Now, process add cards
    foreach(CardsMoveStruct move, moves){
		foreach(int id, move.card_ids){
            clearCardTip(id);
            const Card *card = Sanguosha->getCard(id);
            if (forceMoveVisible) setCardFlag(card, "visible");
            else setCardFlag(card, "-visible");
            QList<int> ncards;
			int n = m_drawPile->length();
			if(n>0){
				n = qrand()%n;
				for (int m = 0; m < n; m++)
					ncards << m_drawPile->takeFirst();
			}
            m_drawPile->prepend(id);
            returnToTopDrawPile(ncards);
        }
    }
    //trigger event
    moveOneTimes = _mergeMoves(moves);
    foreach (ServerPlayer *p, getAllPlayers()) {
        foreach (CardsMoveOneTimeStruct moveOneTime, moveOneTimes) {
            QVariant data = QVariant::fromValue(moveOneTime);
            thread->trigger(CardsMoveOneTime, this, p, data);
        }
    }
}

void Room::removeDerivativeCards()
{
    foreach (int id, *m_drawPile) {
        const Card *card = Sanguosha->getEngineCard(id);
        if (card->objectName().startsWith("_") || card->property("DerivativeCard").toBool()) {
            setCardMapping(id, NULL, Player::PlaceTable);
            m_drawPile->removeAll(id);
        }
    }
    doBroadcastNotify(S_COMMAND_UPDATE_PILE, QVariant(m_drawPile->length()));
}

void Room::updateCardsOnLose(const CardsMoveStruct &move)
{
    if (move.to_place != Player::DiscardPile) return;
	foreach(int cardId, move.card_ids) {
        WrappedCard *card = Sanguosha->getWrappedCard(cardId);
        if (card && card->isModified()) {
            resetCard(cardId);
            broadcastResetCard(m_players, cardId);
        }
    }
}

void Room::updateCardsOnGet(const CardsMoveStruct &move)
{
    if(move.from_place==Player::PlaceTable){
		QVariantList ren = getTag("ren_pile").toList();
		foreach(int id, move.card_ids) {
			if(ren.contains(QVariant(id)))
				ren.removeAll(QVariant(id));
		}
		setTag("ren_pile",ren);
	}else if(move.to_pile_name=="ren_pile"){
		QVariantList ren = getTag("ren_pile").toList();
		foreach(int id, move.card_ids) {
			if(!ren.contains(QVariant(id)))
				ren.append(QVariant(id));
		}
		setTag("ren_pile",ren);
	}
	if (move.to_place == Player::PlaceDelayedTrick) {
        foreach(int cardId, move.card_ids) {
            WrappedCard *card = Sanguosha->getWrappedCard(cardId);
            const Card *engine_card = Sanguosha->getEngineCard(cardId);
            if (card->getSuit() != engine_card->getSuit() || card->getNumber() != engine_card->getNumber()) {
                Card *trick = Sanguosha->cloneCard(card);
				trick->setNumber(engine_card->getNumber());
				trick->setSuit(engine_card->getSuit());
                card->takeOver(trick);
                broadcastUpdateCard(m_players, cardId, card);
            }
        }
    }else if(move.to){
        QList<const Card *> cards;
        foreach(int cardId, move.card_ids)
            cards.append(Sanguosha->getCard(cardId));
        filterCards((ServerPlayer *)move.to, cards, true);
    }
}

bool Room::notifyMoveCards(bool isLostPhase, QList<CardsMoveStruct> &moves, bool forceVisible, QList<ServerPlayer *> players)
{
    // Notify clients
    int moveId;
    if (isLostPhase) moveId = _m_lastMovementId++;
    else moveId = --_m_lastMovementId;
    //Q_ASSERT(_m_lastMovementId >= 0);
    if (players.isEmpty()) players = m_players;
    foreach (ServerPlayer *player, players) {
        if (player->isOffline()) continue;
        JsonArray arg;
        arg << moveId;
        for (int i = 0; i < moves.length(); i++) {
			bool visibles = moves[i].from_place == Player::DrawPile;
			if (visibles){
				foreach(int id, moves[i].card_ids){
					visibles = Sanguosha->getCard(id)->hasFlag("visible");
					if (!visibles) break;//只能先这样了
				}
			}
            moves[i].open = forceVisible || visibles || moves[i].isRelevant(player)
                // forceVisible will override cards to be visible
                || player->hasFlag("Global_GongxinOperator");
            // the player put someone's cards to the drawpile
            arg << moves[i].toVariant();
        }
		player->setFlags("-Global_GongxinOperator");
        doNotify(player, isLostPhase ? S_COMMAND_LOSE_CARD : S_COMMAND_GET_CARD, arg);
    }
    return true;
}

void Room::giveCard(ServerPlayer *from, ServerPlayer *to, const Card *card, const QString &reason, bool unhide)
{
    CardMoveReason reason1(CardMoveReason::S_REASON_GIVE, from->objectName(), to->objectName(), reason, QString());
	reason1.m_extraData = QVariant::fromValue(card);
    obtainCard(to, card, reason1, unhide);
}

void Room::giveCard(ServerPlayer *from, ServerPlayer *to, QList<int> give_ids, const QString &reason, bool unhide)
{
	DummyCard *dummy = new DummyCard(give_ids);
	dummy->deleteLater();
    return giveCard(from, to, dummy, reason, unhide);
}

void Room::swapCards(ServerPlayer *first, ServerPlayer *second, const QString &flags, const QString &reason, bool unhide)
{
	if(flags.contains("h"))
		swapCards(first,second,first->handCards(),second->handCards(),reason,unhide);
	if(flags.contains("e"))
		swapCards(first,second,first->getEquipsId(),second->getEquipsId(),reason,unhide);
	if(flags.contains("j"))
		swapCards(first,second,first->getJudgingAreaID(),second->getJudgingAreaID(),reason,unhide);
}

void Room::swapCards(ServerPlayer *first, ServerPlayer *second, QList<int> first_ids, QList<int> second_ids, const QString &reason, bool unhide)
{
    QList<CardsMoveStruct> exchangeMove;
    CardsMoveStruct move1(first_ids, NULL, Player::PlaceTable,
        CardMoveReason(CardMoveReason::S_REASON_SWAP, first->objectName(), reason, QString()));
    CardsMoveStruct move2(second_ids, NULL, Player::PlaceTable,
        CardMoveReason(CardMoveReason::S_REASON_SWAP, second->objectName(), reason, QString()));
    exchangeMove << move1;
    exchangeMove << move2;
    CardsMoveStruct move3(first_ids, first, second, getCardPlace(first_ids.first()), getCardPlace(second_ids.first()),
        CardMoveReason(CardMoveReason::S_REASON_SWAP, first->objectName(), second->objectName(), reason, QString()));
    CardsMoveStruct move4(second_ids, second, first, getCardPlace(second_ids.first()), getCardPlace(first_ids.first()),
        CardMoveReason(CardMoveReason::S_REASON_SWAP, second->objectName(), first->objectName(), reason, QString()));
    moveCardsAtomic(exchangeMove, unhide);
    exchangeMove.clear();
	exchangeMove << move3;
    exchangeMove << move4;
    moveCardsAtomic(exchangeMove, unhide);
}

void Room::setPlayerChained(ServerPlayer *player)
{
    if (thread->trigger(ChainStateChange, this, player))
		return;
	setEmotion(player, "chain");
	player->setChained(!player->isChained());
	LogMessage log;
	log.from = player;
	log.type = player->isChained() ? "#PlayerChained" : "#PlayerNotChained";
	sendLog(log);
	broadcastProperty(player, "chained");
	thread->trigger(ChainStateChanged, this, player);
}

void Room::setPlayerChained(ServerPlayer *player, bool is_chained)
{
    if (is_chained == player->isChained()) return;
    setPlayerChained(player);
}

void Room::notifySkillInvoked(ServerPlayer *player, const QString &skill_name)
{
    JsonArray args;
    args << QSanProtocol::S_GAME_EVENT_SKILL_INVOKED << player->objectName() << skill_name;
    doBroadcastNotify(QSanProtocol::S_COMMAND_LOG_EVENT, args);
    QVariant data = "notifyInvoked:"+skill_name;
    thread->trigger(ChoiceMade, this, player, data);
}

void Room::broadcastSkillInvoke(const QString &skill_name, const QString &category)
{
    JsonArray args;
    args << QSanProtocol::S_GAME_EVENT_PLAY_EFFECT << skill_name << category << -1 << QString();
    doBroadcastNotify(QSanProtocol::S_COMMAND_LOG_EVENT, args);
}

void Room::broadcastSkillInvoke(const QString &skill_name, ServerPlayer *player)
{
    JsonArray args;
    args << QSanProtocol::S_GAME_EVENT_PLAY_EFFECT << skill_name << true << -1;
    if (!player) player = findPlayerBySkillName(skill_name, true);
    args << (player != NULL ? player->objectName() : QString());
    doBroadcastNotify(QSanProtocol::S_COMMAND_LOG_EVENT, args);
}

void Room::broadcastSkillInvoke(const QString &skill_name, int type, ServerPlayer *player)
{
    JsonArray args;
    args << QSanProtocol::S_GAME_EVENT_PLAY_EFFECT << skill_name << true << type;
    if (!player) player = findPlayerBySkillName(skill_name, true);
    args << (player != NULL ? player->objectName() : QString());
    doBroadcastNotify(QSanProtocol::S_COMMAND_LOG_EVENT, args);
}

void Room::broadcastSkillInvoke(const QString &skill_name, bool isMale, int type)
{
    JsonArray args;
    args << QSanProtocol::S_GAME_EVENT_PLAY_EFFECT << skill_name << isMale << type << QString();
    doBroadcastNotify(QSanProtocol::S_COMMAND_LOG_EVENT, args);
}

void Room::broadcastSkillInvoke(const Skill *skill, int type, ServerPlayer *player)
{
    if (skill) broadcastSkillInvoke(skill->objectName(), type, player);
}

void Room::doLightbox(const QString &lightboxName, int duration, int pixelSize)
{
    if (Config.AIDelay < 1) return;
    doAnimate(S_ANIMATE_LIGHTBOX, lightboxName, QString("%1:%2").arg(duration).arg(pixelSize));
    thread->delay(duration / 1.2);
}

void Room::doSuperLightbox(const QString &heroName, const QString &skillName, bool delay)
{
    if (Config.AIDelay<1) return;
	if (QFile::exists("image/animate/"+heroName+".png")){
		doAnimate(S_ANIMATE_LIGHTBOX,"skill=Animate:"+heroName,skillName);
		if(delay) thread->delay(4500);
	}else if (QFile::exists("image/fullskin/generals/full/"+heroName+".jpg")){
		doAnimate(S_ANIMATE_LIGHTBOX,"skill="+heroName,skillName);
		if(delay) thread->delay(4500);
	}
}

void Room::doSuperLightbox(ServerPlayer *player, const QString &skillName, bool delay)
{
    if (player->getGeneral2()&&player->getGeneral2()->hasSkill(skillName))
		doSuperLightbox(player->getGeneral2Name(),skillName,delay);
    else doSuperLightbox(player->getGeneralName(),skillName,delay);
}

void Room::doAnimate(QSanProtocol::AnimateType type, const QString &arg1, const QString &arg2,
    QList<ServerPlayer *> players)
{
    JsonArray arg;
    arg << (int)type << arg1 << arg2;
    if (players.isEmpty()) players = m_players;
    doBroadcastNotify(players, S_COMMAND_ANIMATE, arg);
}

void Room::preparePlayers()
{
    foreach (ServerPlayer *player, m_players) {
		const General *gen = player->getGeneral();
		if(!gen) continue;
		player->setGender(gen->getGender());
		foreach(const Skill *skill, gen->getSkillList()){
			if(player->hasSkill(skill,true)) continue;
			player->addSkill(skill->objectName());
			if (skill->inherits("ViewAsEquipSkill")) {
				const ViewAsEquipSkill *vaes = Sanguosha->getViewAsEquipSkill(skill->objectName());
				foreach (QString equip_name, vaes->viewAsEquip(player).split(",")) {
					const ViewAsSkill *vsSkill = Sanguosha->getViewAsSkill(equip_name);
					if (vsSkill) attachSkillToPlayer(player,equip_name);
				}
			}
		}
		gen = player->getGeneral2();
		if (gen) {
			foreach(const Skill *skill, gen->getSkillList()){
				if(player->hasSkill(skill,true)) continue;
				player->addSkill(skill->objectName());
				if (skill->inherits("ViewAsEquipSkill")) {
					const ViewAsEquipSkill *vaes = Sanguosha->getViewAsEquipSkill(skill->objectName());
					foreach (QString equip_name, vaes->viewAsEquip(player).split(",")) {
						const ViewAsSkill *vsSkill = Sanguosha->getViewAsSkill(equip_name);
						if (vsSkill) attachSkillToPlayer(player,equip_name);
					}
				}
			}
		}
    }
    JsonArray args;
    args << (int)QSanProtocol::S_GAME_EVENT_PREPARE_SKILL;
    doBroadcastNotify(QSanProtocol::S_COMMAND_LOG_EVENT, args);
}

void Room::changePlayerGeneral(ServerPlayer *player, const QString &new_general)
{
    const General *gen = player->getGeneral();
	if (gen) {
        foreach(const Skill *skill, gen->getSkillList()) {
            player->loseSkill(skill->objectName());
            if (skill->isChangeSkill()) {
                foreach (QString mark, player->getMarkNames()) {
                    if (mark.startsWith("&" + skill->objectName()) && mark.endsWith("_num"))
                        setPlayerMark(player, mark, 0);
                }
            }
 			if (skill->inherits("ViewAsEquipSkill")) {
				const ViewAsEquipSkill *vaes = Sanguosha->getViewAsEquipSkill(skill->objectName());
				foreach (QString equip_name, vaes->viewAsEquip(player).split(",")) {
					const ViewAsSkill *vsSkill = Sanguosha->getViewAsSkill(equip_name);
					if (vsSkill) detachSkillFromPlayer(player,equip_name,true);
				}
			}
		}
    }
    setPlayerProperty(player, "general", new_general);
	gen = player->getGeneral();
    player->setGender(gen->getGender());
    setPlayerProperty(player,"kingdom",gen->getKingdom());
    foreach(const Skill *skill, player->getVisibleSkillList())
        if (skill->isAttachedLordSkill())
            player->loseAttachLordSkill(skill->objectName());
    foreach(const Skill *skill, gen->getSkillList()) {
        if (skill->isLordSkill() && !player->isLord()) continue;
		if (player->hasSkill(skill,true)) continue;
        player->addSkill(skill->objectName());
    }
    filterCards(player, player->getCards("he"), true);
}

void Room::changePlayerGeneral2(ServerPlayer *player, const QString &new_general)
{
    const General *gen = player->getGeneral2();
    if (gen) {
        foreach(const Skill *skill, gen->getSkillList()) {
            player->loseSkill(skill->objectName());
            if (skill->isChangeSkill()) {
                foreach (QString mark, player->getMarkNames()) {
                    if (mark.startsWith("&" + skill->objectName()) && mark.endsWith("_num"))
                        setPlayerMark(player, mark, 0);
                }
            }
 			if (skill->inherits("ViewAsEquipSkill")) {
				const ViewAsEquipSkill *vaes = Sanguosha->getViewAsEquipSkill(skill->objectName());
				foreach (QString equip_name, vaes->viewAsEquip(player).split(",")) {
					const ViewAsSkill *vsSkill = Sanguosha->getViewAsSkill(equip_name);
					if (vsSkill) detachSkillFromPlayer(player,equip_name,true);
				}
			}
        }
    }
    setPlayerProperty(player, "general2", new_general);
    foreach(const Skill *skill, player->getVisibleSkillList())
        if (skill->isAttachedLordSkill())
            player->loseAttachLordSkill(skill->objectName());
	gen = player->getGeneral2();
    if (gen) {
        foreach(const Skill *skill, gen->getSkillList()) {
            if (skill->isLordSkill() && !player->isLord()) continue;
			if(player->hasSkill(skill,true)) continue;
            player->addSkill(skill->objectName());
        }
    }
    filterCards(player, player->getCards("he"), true);
}

void Room::filterCards(ServerPlayer *player, QList<const Card *> cards, bool refilter)
{
    if (refilter) {
        for (int i = 0; i < cards.length(); i++) {
			int cardId = cards[i]->getEffectiveId();
            WrappedCard *card = Sanguosha->getWrappedCard(cardId);
            if (card) {
                resetCard(cardId);
                Player::Place place = getCardPlace(cardId);
                if (place != Player::PlaceHand) {
                    QList<ServerPlayer *> players = m_players;
                    if (place == Player::PlaceSpecial) {
                        QString pilename = player->getPileName(cardId);
                        foreach (ServerPlayer *p, m_players) {
                            if (!player->pileOpen(pilename, p->objectName()))
                                players.removeOne(p);
                        }
                    }
                    broadcastResetCard(players, cardId);
                } else
                    notifyResetCard(player, cardId);
            }
        }
    }
    QList<const FilterSkill *> filterSkills;
    foreach (const Skill *skill, player->getSkillList(true, false)) {
        if (skill->inherits("FilterSkill") && player->hasSkill(skill->objectName()))
            filterSkills << qobject_cast<const FilterSkill *>(skill);
    }
    if (filterSkills.length() < 1) return;
	setTag("CurrentFilterCardsPlayer", QVariant::fromValue(player));
    for (int i = 0; i < cards.length(); i++) {
        const Card *card = NULL;
        int cardId = cards[i]->getEffectiveId();
        Player::Place place = getCardPlace(cardId);
		foreach (const FilterSkill *skill, filterSkills) {
			if (place != Player::PlaceSpecial && skill->viewFilter(cards[i]))
				card = skill->viewAs(cards[i]);
		}
        if (card==NULL) continue;
        if (place == Player::PlaceHand)
            notifyUpdateCard(player, cardId, card);
        else {
            broadcastUpdateCard(m_players, cardId, card);
            if (place == Player::PlaceJudge) {
                LogMessage log;
                log.type = "#FilterJudge";
                log.arg = card->getSkillName();
				log.card_str = QString::number(cardId);
                log.from = player;
                sendLog(log);
                broadcastSkillInvoke(log.arg);
            }
        }
	}
}

/*const Card *Room::filterCard(ServerPlayer *owner, const Card *card, Player::Place place, bool refilter)
{
    setCardMapping(card->getEffectiveId(),owner,place);
	if (refilter) {
        resetCard(card->getEffectiveId());
		if (place != Player::PlaceHand) {
			QList<ServerPlayer *> players = m_players;
			if (place == Player::PlaceSpecial) {
				QString pilename = owner->getPileName(card->getEffectiveId());
				foreach (ServerPlayer *p, m_players) {
					if (!owner->pileOpen(pilename, p->objectName()))
						players.removeOne(p);
				}
			}
			broadcastResetCard(players, card->getEffectiveId());
		} else
			notifyResetCard(owner, card->getEffectiveId());
    }
	QList<const FilterSkill *> filterSkills;
	foreach (const Skill *skill, owner->getSkillList(true, false)) {
		if (skill->inherits("FilterSkill") && owner->hasSkill(skill->objectName()))
			filterSkills << qobject_cast<const FilterSkill *>(skill);
	}
	if (filterSkills.length() < 1) return card;
	const Card *newcard = NULL;
	foreach (const FilterSkill *skill, filterSkills) {
		if (skill->viewFilter(card))
			newcard = skill->viewAs(card);
	}
	if (newcard) return newcard;
	return card;
}*/

void Room::acquireSkill(ServerPlayer *player, const Skill *skill, bool open, bool getmark, bool event_and_log)
{
    //Q_ASSERT(skill != NULL);
    if (!skill||player->hasSkill(skill, true)) return;
    QString skill_name = skill->objectName();
    player->acquireSkill(skill_name);/*
	
	if (Sanguosha->getSkill(skill_name)==NULL){
		QList<const Skill *> skills;
		skills << skill;
		Sanguosha->addSkills(skills);
	}*/
	
    if (skill->inherits("TriggerSkill"))
        thread->addTriggerSkill(qobject_cast<const TriggerSkill *>(skill));

	if (skill->inherits("ViewAsEquipSkill")) {
		const ViewAsEquipSkill *vaes = Sanguosha->getViewAsEquipSkill(skill_name);
		foreach (QString equip_name, vaes->viewAsEquip(player).split(",")) {
			const ViewAsSkill *vsSkill = Sanguosha->getViewAsSkill(equip_name);
			if (vsSkill) attachSkillToPlayer(player,equip_name);
		}
	}
    if (getmark && !skill->getLimitMark().isEmpty())
        setPlayerMark(player, skill->getLimitMark(), 1);
	
    if (skill->isVisible()) {
        if (open) {
            JsonArray args;
			args << QSanProtocol::S_GAME_EVENT_ACQUIRE_SKILL << player->objectName() << skill_name;
            doBroadcastNotify(QSanProtocol::S_COMMAND_LOG_EVENT, args);
            if (event_and_log) {
                LogMessage log;
                log.type = "#AcquireSkill";
                log.from = player;
                log.arg = skill_name;
                sendLog(log);
            }
        }
        foreach (const Skill *rs, Sanguosha->getRelatedSkills(skill_name))
            acquireSkill(player, rs);
        if (event_and_log) {
            QVariant data = skill_name;
            thread->trigger(EventAcquireSkill, this, player, data);
        }
    }
}

void Room::acquireSkill(ServerPlayer *player, const QString &skill_name, bool open, bool getmark, bool event_and_log)
{
    const Skill *skill = Sanguosha->getSkill(skill_name);
    if (skill) acquireSkill(player, skill, open, getmark, event_and_log);
}

void Room::setTag(const QString &key, const QVariant &value)
{
    tag.insert(key, value);
    if (scenario) scenario->onTagSet(this, key);
}

QVariant Room::getTag(const QString &key) const
{
    return tag.value(key);
}

void Room::removeTag(const QString &key)
{
    tag.remove(key);
}

void Room::setEmotion(ServerPlayer *target, const QString &emotion)
{
    JsonArray arg;
    arg << target->objectName();
    arg << (emotion.isEmpty() ? QString(".") : emotion);
    doBroadcastNotify(S_COMMAND_SET_EMOTION, arg);
}

void Room::changeTableBg(const QString &tableBg)
{
	QString tb = QString("image/system/backdrop/%1.jpg").arg(tableBg);
	if (!QFile::exists(tb)) return;
	JsonArray arg;
    arg << tb;
    doBroadcastNotify(S_COMMAND_CHANGE_TABLE_BG, arg);
}

void Room::activate(ServerPlayer *player, CardUseStruct &card_use)
{
    tryPause();

    if (player->getPhase() != Player::Play) return;
    if (player->hasFlag("Global_PlayPhaseTerminated")) {
        setPlayerFlag(player, "-Global_PlayPhaseTerminated");
        return;
    }

    notifyMoveFocus(player, S_COMMAND_PLAY_CARD);
    _m_roomState.setCurrentCardUsePattern(QString());
    _m_roomState.setCurrentCardUseReason(CardUseStruct::CARD_USE_REASON_PLAY);

	card_use.from = player;

    AI *ai = player->getAI();
    if (ai) {
        QElapsedTimer timer;
        timer.start();
        ai->activate(card_use);
        if (Config.AIDelay-timer.elapsed()>0)
			thread->delay(Config.AIDelay-timer.elapsed());
		else if(Config.OperationTimeout*1000-timer.elapsed()<0)
			card_use.card = NULL;
    } else {
        bool success = doRequest(player, S_COMMAND_PLAY_CARD, player->objectName(), true);

        if (m_surrenderRequestReceived) {
            makeSurrender(player);
            if (game_state>0) activate(player, card_use);
        } else if(Config.EnableCheat && makeCheat(player)){
			if (player->isAlive()) activate(player, card_use);
        }else if(success){
			const QVariant &clientReply = player->getClientReply();
			//if (clientReply.isNull()) return;
			if (!card_use.tryParse(clientReply, this)) {
				JsonArray client = clientReply.value<JsonArray>();
				emit room_message(tr("Card cannot be parsed:\n %1").arg(client[0].toString()));
			}
		}else{
			ai = player->getAI();
			if(ai) ai->activate(card_use);
		}
    }
    /*if (!card_use.isValid(QString())) return;
    QVariant data = QVariant::fromValue(card_use);
    thread->trigger(ChoiceMade, this, player, data);*/
}

void Room::askForLuckCard()
{
    int luck = Config.value("LuckCardTimes").toInt();
    if (luck < 0) luck = INT_MAX;

    tryPause();

	QList<ServerPlayer *> players;
    for (int i = 0; i < luck; i++) {
		if (i<1){
			foreach (ServerPlayer *player, m_players) {
				if (player->isOnline()) {
					player->m_commandArgs = QVariant();
					players << player;
				}
			}
		}else{
			foreach (ServerPlayer *player, players) {
				if (player->isOnline()) player->m_commandArgs = QVariant();
				else players.removeOne(player);
			}
		}
		Countdown countdown;
        countdown.max = ServerInfo.getCommandTimeout(S_COMMAND_LUCK_CARD, S_CLIENT_INSTANCE);
        countdown.type = Countdown::S_COUNTDOWN_USE_SPECIFIED;
        notifyMoveFocus(players, S_COMMAND_LUCK_CARD, countdown);
        doBroadcastRequest(players, S_COMMAND_LUCK_CARD);

		QList<ServerPlayer *> used;
        foreach (ServerPlayer *player, players) {
			if(player->m_isClientResponseReady){
				const QVariant &clientReply = player->getClientReply();
				if(JsonUtils::isBool(clientReply)&&clientReply.toBool())
					used << player;
			}
        }
        if (used.isEmpty())
            break;

        players = used;

        LogMessage log;
        log.type = "#UseLuckCard";
        foreach (ServerPlayer *player, used) {
            log.from = player;
            sendLog(log);
        }

        QList<int> draw_list;
        foreach (ServerPlayer *player, used) {
            draw_list << player->getHandcardNum();

            CardMoveReason reason(CardMoveReason::S_REASON_PUT, player->objectName(), "luck_card", QString());
            CardsMoveStruct move;
            move.from = player;
            move.from_place = Player::PlaceHand;
            move.to = NULL;
            move.to_place = Player::DrawPile;
            move.card_ids = player->handCards();
            move.reason = reason;
            QList<CardsMoveStruct> moves;
            moves << move;
            moves = _breakDownCardMoves(moves);

            QList<ServerPlayer *> tmp_list;
            tmp_list << player;

            notifyMoveCards(true, moves, false, tmp_list);
			foreach(int id, move.card_ids)
                player->removeCard(Sanguosha->getCard(id), Player::PlaceHand);

            updateCardsOnLose(move);
			foreach(int id, move.card_ids)
                setCardMapping(id, NULL, Player::DrawPile);
            updateCardsOnGet(move);

            notifyMoveCards(false, moves, false, tmp_list);
			foreach(int id, move.card_ids)
                m_drawPile->append(id);
        }
        qShuffle(*m_drawPile);
        foreach (ServerPlayer *player, used) {
            CardsMoveStruct move;
            move.from = NULL;
            move.from_place = Player::DrawPile;
            move.to = player;
            move.to_place = Player::PlaceHand;
            move.card_ids = getNCards(draw_list.takeFirst(), false);
            QList<CardsMoveStruct> moves;
            moves << move;
            moves = _breakDownCardMoves(moves);

            QList<ServerPlayer *> tmp_list;
            tmp_list << player;

            notifyMoveCards(true, moves, false, tmp_list);

            updateCardsOnLose(move);
			foreach(int id, move.card_ids)
                setCardMapping(id, player, Player::PlaceHand);
            updateCardsOnGet(move);

            notifyMoveCards(false, moves, false, tmp_list);
			foreach(int id, move.card_ids)
                player->addCard(Sanguosha->getCard(id), Player::PlaceHand);
        }
        doBroadcastNotify(S_COMMAND_UPDATE_PILE, QVariant(m_drawPile->length()));
    }
}

Card::Suit Room::askForSuit(ServerPlayer *player, const QString &reason)
{
    tryPause();
    notifyMoveFocus(player, S_COMMAND_CHOOSE_SUIT);

    Card::Suit suit = Card::AllSuits[qrand() % 4];
    AI *ai = player->getAI();
    if (ai) suit = ai->askForSuit(reason);
    else if (doRequest(player, S_COMMAND_CHOOSE_SUIT, QVariant(), true)) {
        const QVariant &clientReply = player->getClientReply();
        if (clientReply.toString() == "spade") suit = Card::Spade;
        else if (clientReply.toString() == "club") suit = Card::Club;
        else if (clientReply.toString() == "heart") suit = Card::Heart;
        else if (clientReply.toString() == "diamond") suit = Card::Diamond;
    }else{
		ai = player->getAI();
		if (ai) suit = ai->askForSuit(reason);
	}
    return suit;
}

QString Room::askForKingdom(ServerPlayer *player, const QString &reason, QStringList kingdoms, bool send_log)
{
    tryPause();
    notifyMoveFocus(player, S_COMMAND_CHOOSE_KINGDOM);
    QString gkd = QString(), new_reason = reason, chop = "_ChooseKingdom";
    bool ends = reason.endsWith(chop);
    if (ends) {
        new_reason.chop(chop.length());
        const General *general = Sanguosha->getGeneral(new_reason);
        if (general) gkd = general->getKingdoms();
    }
    if(kingdoms.isEmpty()||kingdoms.first().isEmpty()){
		kingdoms = Sanguosha->getKingdoms();
		kingdoms.removeOne("god");
	}
	QStringList _all = (gkd.isEmpty()||gkd=="god") ? kingdoms : gkd.split("+");
    if (_all.isEmpty()) return "god";
	else if (_all.length() == 1) return _all.first();
    QString result = ends ? _all.first() : "wei";
    AI *ai = player->getAI();
    if (ai) {
        if (ends) result = ai->askForChoice(reason, gkd, QVariant());
        else if (!reason.isEmpty()) result = ai->askForChoice(reason, kingdoms.join("+"), QVariant());
        else result = ai->askForKingdom();
    } else {
        JsonArray arg;
        if (ends) arg << gkd;
        else arg << kingdoms.join("+");
        if (doRequest(player, S_COMMAND_CHOOSE_KINGDOM, arg, true)) {
			const QVariant &clientReply = player->getClientReply();
			if (JsonUtils::isString(clientReply)){
				if (ends) kingdoms = _all;
				QString kingdom = clientReply.toString();
				if (kingdoms.contains(kingdom)) result = kingdom;
			}
        }else{
			ai = player->getAI();
			if(ai){
				if (ends) result = ai->askForChoice(reason, gkd, QVariant());
				else if (!reason.isEmpty()) result = ai->askForChoice(reason, kingdoms.join("+"), QVariant());
				else result = ai->askForKingdom();
			}
		}
    }
    if(send_log){
		LogMessage log;
		log.type = "#ChooseKingdom";
		log.from = player;
		log.arg = result;
		sendLog(log);
	}
    return result;
}

QString Room::askForKingdom(ServerPlayer *player, const QString &reason, const QString &kingdoms, bool send_log)
{
    return askForKingdom(player,reason,kingdoms.split("+"),send_log);
}

const Card *Room::askForDiscard(ServerPlayer *player, const QString &reason, int discard_num, int min_num,
    bool optional, bool include_equip, const QString &prompt, const QString &pattern, const QString &skill_name)
{
    if (!player->isAlive())
        return NULL;
    tryPause();
    notifyMoveFocus(player, S_COMMAND_DISCARD_CARD);
    min_num = qMin(min_num, discard_num);
    QList<int> to_discard, jilei_list;
    QStringList ignore_list;
	bool hasDis = true;
    if (!optional) {
		QList<const Card *> cards = player->getHandcards();
		if (include_equip) cards << player->getEquips();
		ExpPattern exp_pattern(pattern);
		foreach (const Card *c, cards) {
			if (reason=="gamerule"&&player->isCardLimited(c,Card::MethodIgnore)) {
				setPlayerCardLimitation(player, "discard", c->toString(), true);
				ignore_list << c->toString();
			}else if(exp_pattern.match(player, c)){
				if(player->isJilei(c,true)) jilei_list << c->getId();
				else to_discard << c->getId();
			}
		}
		hasDis = to_discard.length()>min_num;
        if (hasDis) to_discard.clear();
    }
	if(hasDis){
		AI *ai = player->getAI();
		if (ai) {
			QElapsedTimer timer;
			timer.start();
			to_discard = ai->askForDiscard(reason, discard_num, min_num, optional, include_equip, pattern);
			if (Config.AIDelay-timer.elapsed()>0)
				thread->delay(Config.AIDelay-timer.elapsed());
		} else {
			JsonArray ask_str;
			ask_str << discard_num << min_num << optional << include_equip << prompt << pattern;
			if(doRequest(player, S_COMMAND_DISCARD_CARD, ask_str, true)){
				ask_str = player->getClientReply().value<JsonArray>();
				JsonUtils::tryParse(ask_str,to_discard);
			}else{
				ai = player->getAI();
				if(ai) to_discard = ai->askForDiscard(reason, discard_num, min_num, optional, include_equip, pattern);
				else if(!optional) to_discard = player->forceToDiscard(discard_num, include_equip, true, pattern);
			}
		}
	}
    foreach (QString str, ignore_list)
        removePlayerCardLimitation(player, "discard", str + "$1");
	if (to_discard.length() < min_num && jilei_list.length()>0) {
		foreach (int id, jilei_list) {
			WrappedCard *card = Sanguosha->getWrappedCard(id);
			if (card && card->isModified()) broadcastUpdateCard(getOtherPlayers(player), id, card);
			else broadcastResetCard(getOtherPlayers(player), id);
			//Sanguosha->getCard(id)->setFlags("visible");
			setCardFlag(id, "visible");
		}
		LogMessage log;
		log.type = "$JileiShowAllCards";
		log.from = player;
		log.card_str = ListI2S(jilei_list).join("+");
		sendLog(log);
		JsonArray gongxinArgs;
		gongxinArgs << player->objectName() << false << JsonUtils::toJsonArray(jilei_list);
		doBroadcastNotify(S_COMMAND_SHOW_ALL_CARDS, gongxinArgs);
		QVariant data = log.card_str;//ListI2V(jilei_list);
		thread->trigger(ShowCards, this, player, data);
	}
    if (to_discard.isEmpty()) return NULL;
    DummyCard *dummy_card = new DummyCard(to_discard);
	CardMoveReason mreason(CardMoveReason::S_REASON_THROW, player->objectName(), skill_name, QString());
    if (skill_name != QString()) {
        LogMessage log;
        log.from = player;
        log.arg = skill_name;
        log.type = "$DiscardCardWithSkill";
        log.card_str = ListI2S(to_discard).join("+");
        sendLog(log);
        //player->peiyin(skill_name);
        CardsMoveStruct move(to_discard, NULL, Player::DiscardPile, mreason);
        notifySkillInvoked(player, skill_name);
        moveCardsAtomic(move, true);
    } else {
        if (reason == "gamerule")
			mreason.m_reason = CardMoveReason::S_REASON_RULEDISCARD;
		throwCard(dummy_card, mreason, player);
    }
    QVariant data = QString("cardDiscard:%1:%2").arg(reason).arg(dummy_card->toString());
    thread->trigger(ChoiceMade, this, player, data);
    dummy_card->deleteLater();
    return dummy_card;
}

const Card *Room::askForExchange(ServerPlayer *player, const QString &reason, int exchange_num, int min_num,
    bool include_equip, const QString &prompt, bool optional, const QString &pattern)
{
    if (!player->isAlive())
        return NULL;
    tryPause();
    notifyMoveFocus(player, S_COMMAND_EXCHANGE_CARD);

	int num = player->getCardCount(include_equip);
	if(num<1) return NULL;
    min_num = qMin(min_num, exchange_num);

    if (!optional && num <= min_num) {
        DummyCard *card = new DummyCard;
        card->addSubcards(player->getCards(include_equip?"he":"h"));
		card->deleteLater();
        return card;
    }

    QList<int> to_exchange;
    AI *ai = player->getAI();
	player->setFlags("Global_AIDiscardExchanging");
    if (ai) {// share the same callback interface
		QElapsedTimer timer;
		timer.start();
        to_exchange = ai->askForDiscard(reason, exchange_num, min_num, optional, include_equip, pattern);
		if (Config.AIDelay-timer.elapsed()>0)
			thread->delay(Config.AIDelay-timer.elapsed());
    } else {
        JsonArray exchange_str;
        exchange_str << exchange_num << min_num << include_equip << prompt << optional << pattern;
		if (doRequest(player, S_COMMAND_EXCHANGE_CARD, exchange_str, true)){
			exchange_str = player->getClientReply().value<JsonArray>();
			JsonUtils::tryParse(exchange_str, to_exchange);
		}else{
			ai = player->getAI();
			if(ai) to_exchange = ai->askForDiscard(reason, exchange_num, min_num, optional, include_equip, pattern);
			else if(!optional) to_exchange = player->forceToDiscard(exchange_num, include_equip, false, pattern);
		}
    }
	player->setFlags("-Global_AIDiscardExchanging");
    if (to_exchange.length()<min_num&&!optional){
        QList<const Card *> cards = player->getHandcards();
		if (include_equip) cards << player->getEquips();
		ExpPattern exp_pattern(pattern);
		foreach (const Card *card, cards) {
			if(to_exchange.contains(card->getId())) continue;
			if(exp_pattern.match(player, card)) to_exchange << card->getId();
			if(to_exchange.length()>=min_num) break;
		}
	}
	if(to_exchange.isEmpty()) return NULL;
    DummyCard *card = new DummyCard(to_exchange);
    card->deleteLater();
    return card;
}

void Room::setCardMapping(int card_id, ServerPlayer *owner, Player::Place place)
{
    owner_map.insert(card_id, owner);
    place_map.insert(card_id, place);
}

ServerPlayer *Room::getCardOwner(int card_id) const
{
    return owner_map.value(card_id);
}

Player::Place Room::getCardPlace(int card_id) const
{
    if(card_id<0) return Player::PlaceUnknown;
	if(place_map.contains(card_id)) return place_map.value(card_id);
    return Player::PlaceTable;
}

ServerPlayer *Room::getLord() const
{
    if (mode == "04_2v2") return NULL;
    foreach (ServerPlayer *player, m_players) {
        if (player->getRole() == "lord")
            return player;
    }
    return NULL;
}

QList<int> Room::askForGuanxing(ServerPlayer *zhuge, const QList<int> &cards, GuanxingType guanxing_type, bool sendLod)
{
    if (zhuge->isDead()) return cards;

    tryPause();
    notifyMoveFocus(zhuge, S_COMMAND_SKILL_GUANXING);
    QList<int> top_cards, bottom_cards;

	if(cards.length() < 2 && guanxing_type != GuanxingBothSides){
		if(guanxing_type == GuanxingUpOnly) top_cards = cards;
		else bottom_cards = cards;
	}else{
		AI *ai = zhuge->getAI();
		if (ai) {
			QElapsedTimer timer;
			timer.start();
			ai->askForGuanxing(cards, top_cards, bottom_cards, (int)guanxing_type);
			if (Config.AIDelay-timer.elapsed()>0)
				thread->delay(Config.AIDelay-timer.elapsed());
		} else {
			JsonArray guanxingArgs;
			guanxingArgs << JsonUtils::toJsonArray(cards) << (guanxing_type != GuanxingBothSides);
			if(doRequest(zhuge, S_COMMAND_SKILL_GUANXING, guanxingArgs, true)){
				guanxingArgs = zhuge->getClientReply().value<JsonArray>();
				if (guanxingArgs.size() > 1) {
					JsonUtils::tryParse(guanxingArgs[0], top_cards);
					JsonUtils::tryParse(guanxingArgs[1], bottom_cards);
					if (guanxing_type == GuanxingDownOnly) {
						bottom_cards << top_cards;
						top_cards.clear();
					}
				}
			}else{
				ai = zhuge->getAI();
				if(ai) ai->askForGuanxing(cards, top_cards, bottom_cards, (int)guanxing_type);
			}
		}
	}

    if (top_cards.length()+bottom_cards.length()!=cards.length()||top_cards.toSet()+bottom_cards.toSet()!=cards.toSet()) {
        if (guanxing_type == GuanxingDownOnly) {
            bottom_cards = cards;
            top_cards.clear();
        } else {
            top_cards = cards;
            bottom_cards.clear();
        }
    }
	if(sendLod){
		LogMessage log;
		log.from = zhuge;
		if (guanxing_type == GuanxingBothSides) {
			log.type = "#GuanxingResult";
			log.arg = QString::number(top_cards.length());
			log.arg2 = QString::number(bottom_cards.length());
			sendLog(log);
		}
		if (top_cards.length()>0) {
			log.type = "$GuanxingTop";
			log.card_str = ListI2S(top_cards).join("+");
			sendLog(log, zhuge);
		}
		if (bottom_cards.length()>0) {
			log.type = "$GuanxingBottom";
			log.card_str = ListI2S(bottom_cards).join("+");
			sendLog(log, zhuge);
		}
	}

    QListIterator<int> ids(top_cards);
    ids.toBack();
    while (ids.hasPrevious()){
        int id = ids.previous();
		m_drawPile->removeAll(id);
		m_drawPile->prepend(id);
	}
    ids = bottom_cards;
    while (ids.hasNext()){
        int id = ids.next();
		m_drawPile->removeAll(id);
        m_drawPile->append(id);
	}

    doBroadcastNotify(S_COMMAND_UPDATE_PILE, QVariant(m_drawPile->length()));

    return top_cards;
}

void Room::returnToTopDrawPile(const QList<int> &cards)
{
    if (cards.isEmpty()) return;
    QListIterator<int> ids(cards);
    ids.toBack();
    while (ids.hasPrevious()) {
        int id = ids.previous();
		m_drawPile->removeAll(id);
        setCardMapping(id, NULL, Player::DrawPile);
        m_drawPile->prepend(id);
    }
    doBroadcastNotify(S_COMMAND_UPDATE_PILE, QVariant(m_drawPile->length()));
}

void Room::returnToEndDrawPile(const QList<int> &cards)
{
    if (cards.isEmpty()) return;
    QListIterator<int> ids(cards);
    ids.toBack();
    while (ids.hasPrevious()) {
        int id = ids.previous();
		m_drawPile->removeAll(id);
        setCardMapping(id, NULL, Player::DrawPile);
        m_drawPile->append(id);
    }
    doBroadcastNotify(S_COMMAND_UPDATE_PILE, QVariant(m_drawPile->length()));
}

int Room::doGongxin(ServerPlayer *shenlvmeng, ServerPlayer *target, QList<int> enabled_ids, QString skill_name)
{
    //Q_ASSERT(!target->isKongcheng());
    tryPause();
    notifyMoveFocus(shenlvmeng, S_COMMAND_SKILL_GONGXIN);

    QList<int> hand = target->handCards();
	if (hand.length()>0) {
        LogMessage log;
        log.type = "$ViewAllCards";
        log.from = shenlvmeng;
        log.to << target;
        log.card_str = ListI2S(hand).join("+");
        sendLog(log, shenlvmeng);
    }

    QVariant decisionData = "viewCards:" + target->objectName();
    thread->trigger(ChoiceMade, this, shenlvmeng, decisionData);

    int card_id = -1;
    shenlvmeng->tag[skill_name] = QVariant::fromValue(target);
    AI *ai = shenlvmeng->getAI();
    if (ai) {
        card_id = ai->askForAG(enabled_ids, true, skill_name);
        if (card_id == -1) shenlvmeng->tag.remove(skill_name);
    } else {
        foreach (int cardId, hand) {
            WrappedCard *card = Sanguosha->getWrappedCard(cardId);
            if (card && card->isModified())
                notifyUpdateCard(shenlvmeng, cardId, card);
            else
                notifyResetCard(shenlvmeng, cardId);
        }

        JsonArray args;
        args << target->objectName() << true << JsonUtils::toJsonArray(hand) << JsonUtils::toJsonArray(enabled_ids);
		if(doRequest(shenlvmeng, S_COMMAND_SKILL_GONGXIN, args, true)){
			const QVariant &clientReply = shenlvmeng->getClientReply();
			if(JsonUtils::isNumber(clientReply))
				card_id = clientReply.toInt();
		}else{
			ai = shenlvmeng->getAI();
			if(ai) card_id = ai->askForAG(enabled_ids, true, skill_name);
			if (card_id == -1) shenlvmeng->tag.remove(skill_name);
		}
    }
    return card_id; // Do remember to remove the tag later!
}

const Card *Room::askForPindian(ServerPlayer *player, ServerPlayer *from, const QString &reason)
{
    if (!from->isAlive() || !player->isAlive())
        return NULL;
    //Q_ASSERT(!player->isKongcheng());
    tryPause();
    notifyMoveFocus(player, S_COMMAND_PINDIAN);

    if (player->getHandcardNum() == 1)
        return player->getHandcards().first();
	const Card *card = NULL;
    AI *ai = player->getAI();
    if (ai) {
		QElapsedTimer timer;
		timer.start();
        card = ai->askForPindian(from, reason);
		if (Config.AIDelay-timer.elapsed()>0)
			thread->delay(Config.AIDelay-timer.elapsed());
    }else if (doRequest(player, S_COMMAND_PINDIAN, JsonArray() << from->objectName() << player->objectName(), true)) {
		JsonArray clientReply = player->getClientReply().value<JsonArray>();
		if (clientReply.size()>0 && JsonUtils::isString(clientReply[0])){
			card = Card::Parse(clientReply[0].toString());
			if (card&&card->isVirtualCard())
				card = Sanguosha->getCard(card->getEffectiveId());
		}
    }else{
		ai = player->getAI();
		if(ai) card = ai->askForPindian(from, reason);
	}
	if(!card) card = player->getRandomHandCard();
	return card;
}

QList<const Card *> Room::askForPindianRace(ServerPlayer *from, ServerPlayer *to, const QString &reason)
{
    if (!from->isAlive() || !to->isAlive())
        return QList<const Card *>() << NULL << NULL;
    //Q_ASSERT(!from->isKongcheng() && !to->isKongcheng());
    tryPause();
    Countdown countdown;
    countdown.max = ServerInfo.getCommandTimeout(S_COMMAND_PINDIAN, S_CLIENT_INSTANCE);
    countdown.type = Countdown::S_COUNTDOWN_USE_SPECIFIED;
    notifyMoveFocus(QList<ServerPlayer *>() << from << to, S_COMMAND_PINDIAN, countdown);

    const Card *from_card = NULL, *to_card = NULL;

    if (from->getHandcardNum() == 1)
        from_card = from->getHandcards().first();
    if (to->getHandcardNum() == 1)
        to_card = to->getHandcards().first();

	QElapsedTimer timer;
	timer.start();
    if (!from_card) {
        AI *ai = from->getAI();
        if (ai){
			from_card = ai->askForPindian(from, reason);
			if (Config.AIDelay-timer.elapsed()>0)
				thread->delay(Config.AIDelay-timer.elapsed());
		}
    }
    if (!to_card) {
        AI *ai = to->getAI();
        if (ai){
			to_card = ai->askForPindian(from, reason);
			if (Config.AIDelay-timer.elapsed()>0)
				thread->delay(Config.AIDelay-timer.elapsed());
		}
    }
    if (from_card && to_card)
        return QList<const Card *>() << from_card << to_card;

    QList<ServerPlayer *> players;
    if (!from_card) {
        JsonArray arr;
        arr << from->objectName() << to->objectName();
        from->m_commandArgs = arr;
        players << from;
    }
    if (!to_card) {
        JsonArray arr;
        arr << from->objectName() << to->objectName();
        to->m_commandArgs = arr;
        players << to;
    }

    doBroadcastRequest(players, S_COMMAND_PINDIAN);

    foreach (ServerPlayer *player, players) {
        const Card *c = NULL;
		if(player->m_isClientResponseReady){
			JsonArray clientReply = player->getClientReply().value<JsonArray>();
			if(clientReply.size()>0&&JsonUtils::isString(clientReply[0])){
				c = Card::Parse(clientReply[0].toString());
				if (c&&c->isVirtualCard())
					c = Sanguosha->getCard(c->getEffectiveId());
			}
		}else{
			AI *ai = player->getAI();
			if (ai) c = ai->askForPindian(from, reason);
		}
		if(!c) c = player->getRandomHandCard();
        if (player == from) from_card = c;
        else to_card = c;
    }
    return QList<const Card *>() << from_card << to_card;
}

ServerPlayer *Room::askForPlayerChosen(ServerPlayer *player, const QList<ServerPlayer *> &targets, const QString &skillName,
    const QString &prompt, bool optional, bool notify_skill)
{
    tryPause();
    notifyMoveFocus(player, S_COMMAND_CHOOSE_PLAYER);
    ServerPlayer *choice = NULL;
	if(targets.isEmpty()) return NULL;
	else if(targets.length() == 1 && !optional)
		choice = targets.first();
	else{
		AI *ai = player->getAI();
		if (ai) {
			QElapsedTimer timer;
			timer.start();
			choice = ai->askForPlayerChosen(targets, skillName);
			if (Config.AIDelay-timer.elapsed()>0)
				thread->delay(Config.AIDelay-timer.elapsed());
		} else {
			JsonArray req, req_targets;
			foreach(ServerPlayer *target, targets)
				req_targets << target->objectName();
			req << QVariant(req_targets) << skillName << prompt << 1 << (optional ? 0 : 1);
			if(doRequest(player, S_COMMAND_CHOOSE_PLAYER, req, true)){
				const QVariant &clientReply = player->getClientReply();
				if(JsonUtils::isString(clientReply))
					choice = findChild<ServerPlayer *>(clientReply.toString());
			}else{
				ai = player->getAI();
				if(ai) choice = ai->askForPlayerChosen(targets, skillName);
			}
		}
		if (!choice && !optional)
			choice = targets.at(qrand() % targets.length());
	}
    if (choice) {
        if (notify_skill) {
            doAnimate(S_ANIMATE_INDICATE, player->objectName(), choice->objectName());
            LogMessage log;
            log.type = "#ChoosePlayerWithSkill";
            log.from = player;
            log.to << choice;
            log.arg = skillName;
            sendLog(log);
            notifySkillInvoked(player, skillName);
            QVariant decisionData = "skillInvoke:" + skillName + ":yes";
            thread->trigger(ChoiceMade, this, player, decisionData);
        }
        QVariant data = QString("playerChosen:%1:%2").arg(skillName).arg(choice->objectName());
        thread->trigger(ChoiceMade, this, player, data);
    }
    return choice;
}

QList<ServerPlayer *> Room::askForPlayersChosen(ServerPlayer *player, const QList<ServerPlayer *> &targets, const QString &skillName,
                      int min_num, int max_num, const QString &prompt, bool notify_skill, bool sort_ActionOrder)
{
    tryPause();
    min_num = qMin(min_num, targets.length());
    max_num = qMin(max_num, targets.length());
    notifyMoveFocus(player, S_COMMAND_CHOOSE_PLAYER);
    QList<ServerPlayer *> result;
    if (targets.length() <= min_num)
        result = targets;
    else{
		AI *ai = player->getAI();
		if (ai) {
			QElapsedTimer timer;
			timer.start();
			result = ai->askForPlayersChosen(targets, skillName, max_num, min_num);
			if (Config.AIDelay-timer.elapsed()>0)
				thread->delay(Config.AIDelay-timer.elapsed());
		} else {
			JsonArray req, req_targets;
			foreach (ServerPlayer *target, targets)
				req_targets << target->objectName();
			req << QVariant(req_targets) << skillName << prompt << max_num << min_num;
	
			if(doRequest(player, S_COMMAND_CHOOSE_PLAYER, req, true)){
				const QVariant &clientReply = player->getClientReply();
				if(JsonUtils::isString(clientReply)){
					foreach (const QString &name, clientReply.toString().split("+")) {
						ServerPlayer *p = findChild<ServerPlayer *>(name);
						if (targets.contains(p)) result << p;
					}
				}
			}else{
				ai = player->getAI();
				if(ai) result = ai->askForPlayersChosen(targets, skillName, max_num, min_num);
			}
		}
		if (result.length() < min_num) {
			QList<ServerPlayer *> copy = targets;
			foreach (ServerPlayer *p, result)
				copy.removeOne(p);
			while (result.length() < min_num)
				result << copy.takeAt(qrand() % copy.length());
		}
	}
    if (result.length()>0) {
        if (sort_ActionOrder)
            sortByActionOrder(result);
        if (notify_skill) {
            LogMessage log;
            log.type = "#ChoosePlayerWithSkill";
            log.from = player;
            log.to = result;
            log.arg = skillName;
            sendLog(log);
            foreach (ServerPlayer *choice, result)
                doAnimate(S_ANIMATE_INDICATE, player->objectName(), choice->objectName());
            notifySkillInvoked(player, skillName);
            QVariant decisionData = "skillInvoke:" + skillName + ":yes";
            thread->trigger(ChoiceMade, this, player, decisionData);
        }
        QStringList names;
        foreach (ServerPlayer *p, result)
            names.append(p->objectName());
        QVariant data = QString("playerChosen:%1:%2").arg(skillName).arg(names.join("+"));
        thread->trigger(ChoiceMade, this, player, data);
    }
    return result;
}

void Room::_setupChooseGeneralRequestArgs(ServerPlayer *player)
{
    QStringList selected = player->getSelected();

	JsonArray options = JsonUtils::toJsonArray(selected).value<JsonArray>();
    if (Config.EnableBasara) options.append("anjiang(lord)");
    else if(getLord()) options.append(QString("%1(lord)").arg(getLord()->getGeneralName()));
    player->m_commandArgs = options;
}

QString Room::askForGeneral(ServerPlayer *player, const QStringList &generals, const QString &default_choice)
{
    tryPause();
    notifyMoveFocus(player, S_COMMAND_CHOOSE_GENERAL);

    if(generals.isEmpty()) return "caocao";
    else if(generals.length()<2) return generals.first();

    if (player->isOnline()) {
        JsonArray options = JsonUtils::toJsonArray(generals).value<JsonArray>();
		if (doRequest(player, S_COMMAND_CHOOSE_GENERAL, options, true)){
			QVariant clientResponse = player->getClientReply();
			if (JsonUtils::isString(clientResponse)){
				if (generals.contains(clientResponse.toString())||Config.FreeChoose||mode.startsWith("_mini_")||mode=="custom_scenario")
					return clientResponse.toString();
			}
		}
    }
    if (default_choice.isEmpty())
        return generals.at(qrand()%generals.length());
	return generals.first();
}

QString Room::askForGeneral(ServerPlayer *player, const QString &generals, const QString &default_choice)
{
    return askForGeneral(player, generals.split("+"), default_choice); // For Lua only!!!
}

bool Room::makeCheat(ServerPlayer *player)
{
    JsonArray arg = player->m_cheatArgs.value<JsonArray>();
    if (arg.isEmpty() || !JsonUtils::isNumber(arg[0])) return false;
    player->m_cheatArgs = QVariant();

    CheatCode code = (CheatCode)arg[0].toInt();
    if (code == S_CHEAT_KILL_PLAYER) {
        JsonArray arg1 = arg[1].value<JsonArray>();
        if (!JsonUtils::isStringArray(arg1, 0, 1)) return false;
        makeKilling(arg1[0].toString(), arg1[1].toString());

    } else if (code == S_CHEAT_MAKE_DAMAGE) {
        JsonArray arg1 = arg[1].value<JsonArray>();
        if (arg1.size() != 4 || !JsonUtils::isStringArray(arg1, 0, 1)
            || !JsonUtils::isNumber(arg1[2]) || !JsonUtils::isNumber(arg1[3]))
            return false;
        makeDamage(arg1[0].toString(), arg1[1].toString(), (QSanProtocol::CheatCategory)arg1[2].toInt(), arg1[3].toInt());

    } else if (code == S_CHEAT_REVIVE_PLAYER) {
        if (!JsonUtils::isString(arg[1])) return false;
        makeReviving(arg[1].toString());

    } else if (code == S_CHEAT_RUN_SCRIPT) {
        if (!JsonUtils::isString(arg[1])) return false;
        QByteArray data = QByteArray::fromBase64(arg[1].toString().toLatin1());
        data = qUncompress(data);
        doScript(data);

    } else if (code == S_CHEAT_GET_ONE_CARD) {
        if (!JsonUtils::isNumber(arg[1])) return false;
        int card_id = arg[1].toInt();

        LogMessage log;
        log.type = "$CheatCard";
        log.from = player;
        log.card_str = QString::number(card_id);
        sendLog(log);

		const Card *c = Sanguosha->getCard(card_id);
        if (c->objectName().startsWith("_")) {
            CardMoveReason reason(CardMoveReason::S_REASON_EXCLUSIVE, player->objectName());
            obtainCard(player, c, reason);
        } else
            obtainCard(player, c);

    } else if (code == S_CHEAT_CHANGE_GENERAL) {
        if (!JsonUtils::isString(arg[1]) || !JsonUtils::isBool(arg[2]))
            return false;
        QString generalName = arg[1].toString();
        bool isSecondaryHero = arg[2].toBool();
        changeHero(player, generalName, false, true, isSecondaryHero);

    } else if (code == S_CHEAT_STATE_EDITOR) {
        JsonArray arg1 = arg[1].value<JsonArray>();
        if (arg1.size() != 3 || !JsonUtils::isString(arg1[0])
            || !JsonUtils::isNumber(arg1[1]) || !JsonUtils::isNumber(arg1[2]))
            return false;
        stateChange(arg1[0].toString(), (QSanProtocol::StateEditorCheat)arg1[1].toInt(), arg1[2].toInt());
    }
    return true;
}

void Room::makeDamage(const QString &source, const QString &target, QSanProtocol::CheatCategory nature, int point)
{
    ServerPlayer *sourcePlayer = findChild<ServerPlayer *>(source);
    ServerPlayer *targetPlayer = findChild<ServerPlayer *>(target);
    if (targetPlayer == NULL) return;

    if (nature == S_CHEAT_HP_LOSE) {
        loseHp(targetPlayer, point, false, sourcePlayer, "cheat");
        return;
    } else if (nature == S_CHEAT_MAX_HP_LOSE) {
        loseMaxHp(targetPlayer, point, "cheat");
        return;
    } else if (nature == S_CHEAT_HP_RECOVER) {
        recover(targetPlayer, RecoverStruct(sourcePlayer, NULL, point, "cheat"));
        return;
    } else if (nature == S_CHEAT_MAX_HP_RESET) {
        setPlayerProperty(targetPlayer, "maxhp", point);
        return;
    } else if (nature == S_CHEAT_HUJIA_GET) {
        targetPlayer->gainHujia(point);
        return;
    } else if (nature == S_CHEAT_HUJIA_LOSE) {
        int hujia = targetPlayer->getHujia();
        point = qMin(point, hujia);
        targetPlayer->loseHujia(point);
        return;
    }

    static QMap<QSanProtocol::CheatCategory, DamageStruct::Nature> nature_map;
    if (nature_map.isEmpty()) {
        nature_map[S_CHEAT_NORMAL_DAMAGE] = DamageStruct::Normal;
        nature_map[S_CHEAT_THUNDER_DAMAGE] = DamageStruct::Thunder;
        nature_map[S_CHEAT_FIRE_DAMAGE] = DamageStruct::Fire;
        nature_map[S_CHEAT_ICE_DAMAGE] = DamageStruct::Ice;
        nature_map[S_CHEAT_GOD_DAMAGE] = DamageStruct::God;
    }

    if (targetPlayer == NULL) return;
    damage(DamageStruct("cheat", sourcePlayer, targetPlayer, point, nature_map[nature]));
}

void Room::stateChange(const QString &target, QSanProtocol::StateEditorCheat nature, int point)
{
    ServerPlayer *targetPlayer = findChild<ServerPlayer *>(target);
    if (targetPlayer == NULL || point == 0) return;
    if (nature == S_CHEAT_CHANGE_MAXCARDS) {
        addMaxCards(targetPlayer, point, false);
    } else if (nature == S_CHEAT_CHANGE_DISTANCE) {
        addDistance(targetPlayer, point, false, false);
    } else if (nature == S_CHEAT_CHANGE_DISTANCE_TO_OTHERS) {
        addDistance(targetPlayer, point, true, false);
    } else if (nature == S_CHEAT_CHANGE_ATTACKRANGE) {
        addAttackRange(targetPlayer, point, false);
    } else if (nature == S_CHEAT_CHANGE_SLASHCISHU) {
        addSlashCishu(targetPlayer, point, false);
    } else if (nature == S_CHEAT_CHANGE_SLASHJULI) {
        addSlashJuli(targetPlayer, point, false);
    } else if (nature == S_CHEAT_CHANGE_SLASHMUBIAO) {
        addSlashMubiao(targetPlayer, point, false);
    } else if (nature == S_CHEAT_DrawCards) {
        drawCards(targetPlayer, point, "cheat");
    } else if (nature == S_CHEAT_ThrowAllEquips) {
        targetPlayer->throwAllEquips("cheat");
    } else if (nature == S_CHEAT_ThrowAllHandCards) {
        targetPlayer->throwAllHandCards("cheat");
    } else if (nature == S_CHEAT_ThrowAllHandCardsAndEquips) {
        targetPlayer->throwAllHandCardsAndEquips("cheat");
    } else if (nature == S_CHEAT_ThrowAllCards) {
        targetPlayer->throwAllCards("cheat");
    } else if (nature == S_CHEAT_ThrowCards) {
        askForDiscard(targetPlayer, "cheat", point, point, false, true);
    } else if (nature == S_CHEAT_ThrowCardsWithoutEquips) {
        askForDiscard(targetPlayer, "cheat", point, point);
    } else if (nature == S_CHEAT_SetChained) {
        setPlayerChained(targetPlayer);
    } else if (nature == S_CHEAT_TurnOver) {
        targetPlayer->turnOver();
    } else if (nature == S_CHEAT_UseAnaleptic) {
        Card *ana = Sanguosha->cloneCard("analeptic");
        ana->setSkillName("cheat");
        ana->deleteLater();
        if (!targetPlayer->isCardLimited(ana, Card::MethodUse)&&!targetPlayer->isProhibited(targetPlayer, ana))
			useCard(CardUseStruct(ana, targetPlayer));
    }
}

void Room::makeKilling(const QString &killerName, const QString &victimName)
{
    ServerPlayer *killer = findChild<ServerPlayer *>(killerName), *victim = findChild<ServerPlayer *>(victimName);
    if (victim == NULL) return;
    if (killer == NULL) return killPlayer(victim);
    DamageStruct damage("cheat", killer, victim);
    killPlayer(victim, &damage);
}

void Room::makeReviving(const QString &name)
{
    ServerPlayer *player = findChild<ServerPlayer *>(name);
    //Q_ASSERT(player);
    revivePlayer(player);
    removeTag("HpChangedData");
    //setPlayerProperty(player, "maxhp", player->getGeneralMaxHp());
    //setPlayerProperty(player, "hp", player->getMaxHp());
    int start_hp = player->getGeneralStartHp();
    int max_hp = player->getGeneralMaxHp();
    if (start_hp > max_hp) start_hp = max_hp;
    player->setMaxHp(max_hp);
    broadcastProperty(player, "maxhp");
    player->setHp(start_hp);
    broadcastProperty(player, "hp");
}

void Room::fillAG(const QList<int> &card_ids, ServerPlayer *who, const QList<int> &disabled_ids)
{
    JsonArray arg;
    arg << JsonUtils::toJsonArray(card_ids) << JsonUtils::toJsonArray(disabled_ids);
    m_fillAGarg = arg;
    if (who) doNotify(who, S_COMMAND_FILL_AMAZING_GRACE, arg);
    else doBroadcastNotify(S_COMMAND_FILL_AMAZING_GRACE, arg);
}

void Room::takeAG(ServerPlayer *player, int card_id, bool move_cards, QList<ServerPlayer *> to_notify)
{
    if (to_notify.isEmpty()) to_notify = m_players;

    JsonArray arg;
    arg << (player ? QVariant(player->objectName()) : QVariant());
    arg << card_id << move_cards;

    if (player) {
        CardsMoveOneTimeStruct move;
        if (move_cards) {
            move.from = NULL;
            move.from_places << Player::DrawPile;
            move.to = player;
            move.to_place = Player::PlaceHand;
            move.card_ids << card_id;
            QVariant data = QVariant::fromValue(move);
            foreach(ServerPlayer *p, getAllPlayers())
                thread->trigger(BeforeCardsMove, this, p, data);
            move = data.value<CardsMoveOneTimeStruct>();
			arg[0] = move.to ? QVariant(move.to->objectName()) : QVariant();
			foreach(int id, move.card_ids){
                clearCardTip(id);
				if(move.to){
					const Card *c = Sanguosha->getCard(id);
					move.to->addCard(c, Player::PlaceHand);
					setCardMapping(id, (ServerPlayer *)move.to, Player::PlaceHand);
					setCardFlag(c, "visible");
					//c->setFlags("visible");
					QList<const Card *> cards;
					cards << c;
					filterCards((ServerPlayer *)move.to, cards, false);
				}
				arg[1] = id;
			}
            arg[2] = move.card_ids.length()>0;
        }
        foreach(ServerPlayer *p, to_notify)
            doNotify(p, S_COMMAND_TAKE_AMAZING_GRACE, arg);
        if (move.card_ids.length()>0) {
            QVariant data = QVariant::fromValue(move);
            foreach(ServerPlayer *p, getAllPlayers())
                thread->trigger(CardsMoveOneTime, this, p, data);
        }
    } else {
        foreach(ServerPlayer *p, to_notify)
            doNotify(p, S_COMMAND_TAKE_AMAZING_GRACE, arg);
        if (!move_cards) return;
        LogMessage log;
        log.type = "$EnterDiscardPile";
        log.card_str = QString::number(card_id);
        sendLog(log);

        m_discardPile->prepend(card_id);
        setCardMapping(card_id, NULL, Player::DiscardPile);
    }
    JsonArray takeagargs = m_takeAGargs.value<JsonArray>();
    takeagargs << arg;
    m_takeAGargs = takeagargs;
}

void Room::clearAG(ServerPlayer *player)
{
    m_fillAGarg = QVariant();
    m_takeAGargs = QVariant();
    if (player) doNotify(player, S_COMMAND_CLEAR_AMAZING_GRACE, QVariant());
    else doBroadcastNotify(S_COMMAND_CLEAR_AMAZING_GRACE, QVariant());
}

void Room::provide(const Card *card, QList<ServerPlayer *> tos)
{
    CardUseStruct use;
	use.card = card;
	use.to = tos;
	setTag("provided", QVariant::fromValue(use));
}

QList<ServerPlayer *> Room::getLieges(const QString &kingdom, ServerPlayer *lord) const
{
    QList<ServerPlayer *> lieges;
    foreach (ServerPlayer *p, getAllPlayers()) {
        if (p != lord && p->getKingdom() == kingdom)
            lieges << p;
    }
    return lieges;
}

void Room::sendLog(const LogMessage &log, QList<ServerPlayer *> players)
{
    if (log.type.isEmpty()) return;
    if (players.isEmpty()) doBroadcastNotify(QSanProtocol::S_COMMAND_LOG_SKILL, log.toVariant());
    else doBroadcastNotify(players, QSanProtocol::S_COMMAND_LOG_SKILL, log.toVariant());
}

void Room::sendLog(const LogMessage &log, ServerPlayer *player)
{
    if (log.type.isEmpty()) return;
    doNotify(player, QSanProtocol::S_COMMAND_LOG_SKILL, log.toVariant());
}

void Room::sendCompulsoryTriggerLog(ServerPlayer *player, const QString &skill_name, bool notify_skill, bool broadcast, int type)
{
    LogMessage log;
    log.type = "#TriggerSkill";
    log.arg = skill_name;
    log.from = player;
    sendLog(log);
    if (broadcast) {
        if (type > 0) broadcastSkillInvoke(skill_name, type, player);
        else broadcastSkillInvoke(skill_name, player);
    }
    if (notify_skill) notifySkillInvoked(player, skill_name);
}

void Room::sendCompulsoryTriggerLog(ServerPlayer *player, const Skill *skill, int type)
{
    if (!skill) return;
    sendCompulsoryTriggerLog(player, skill->objectName(), true, true, type);
}

void Room::sendShimingLog(ServerPlayer *player, const QString &skill_name, bool finish_or_failed, int index)
{
    LogMessage log;
    log.from = player;
    log.arg = skill_name;
    log.type = finish_or_failed ? "#FinishShiMing" : "#ShiMingFailed";
    sendLog(log);
    if (index <= 0) index = finish_or_failed ? 2 : 3;
    broadcastSkillInvoke(skill_name, index, player);
    notifySkillInvoked(player, skill_name);
    addPlayerMark(player, skill_name);
}

void Room::sendShimingLog(ServerPlayer *player, const Skill *skill, bool finish_or_failed, int index)
{
    if (!skill) return;
    sendShimingLog(player, skill->objectName(), finish_or_failed, index);
}

void Room::showCard(ServerPlayer *player, QList<int> card_ids, ServerPlayer *only_viewer, bool self_can_see)
{
    QList<int> has_ids;
    foreach (int card_id, card_ids) {
        if (getCardOwner(card_id) != player) continue;
        has_ids << card_id;
    }
    if (has_ids.isEmpty()) return;

    tryPause();
    notifyMoveFocus(player);
    JsonArray show_arg;
    show_arg << player->objectName() << ListI2S(has_ids).join("+");

    QList<ServerPlayer *> players;
    players << only_viewer;
    if (self_can_see)
        players << player;

    foreach (int card_id, has_ids) {
        WrappedCard *card = Sanguosha->getWrappedCard(card_id);
        if (only_viewer) {
            if (card&&card->isModified()) notifyUpdateCard(only_viewer, card_id, card);
            else notifyResetCard(only_viewer, card_id);
        } else {
			setCardFlag(card_id, "visible");
            //Sanguosha->getCard(card_id)->setFlags("visible");
            if (card&&card->isModified()) broadcastUpdateCard(getOtherPlayers(player), card_id, card);
            else broadcastResetCard(getOtherPlayers(player), card_id);
        }
    }

    QVariant data = show_arg[1];//ListI2V(has_ids);
    if (only_viewer){
		doBroadcastNotify(players, S_COMMAND_SHOW_CARD, show_arg);
		data = ListI2S(has_ids).join("+")+":"+only_viewer->objectName();
	}else doBroadcastNotify(S_COMMAND_SHOW_CARD, show_arg);

    thread->trigger(ShowCards, this, player, data);
}

void Room::showCard(ServerPlayer *player, int card_id, ServerPlayer *only_viewer, bool self_can_see)
{
    showCard(player, QList<int>() << card_id, only_viewer, self_can_see);
}

void Room::showAllCards(ServerPlayer *player, ServerPlayer *to)
{
    if (player->isKongcheng())
        return;
    tryPause();

    QList<int> has_ids = player->handCards();
    JsonArray gongxinArgs;
    gongxinArgs << player->objectName() << false << JsonUtils::toJsonArray(has_ids);

    foreach (int cardId, has_ids) {
        WrappedCard *card = Sanguosha->getWrappedCard(cardId);
        if (card&&card->isModified()) {
            if (to) notifyUpdateCard(to, cardId, card);
            else broadcastUpdateCard(getOtherPlayers(player), cardId, card);
        } else {
            if (to) notifyResetCard(to, cardId);
            else broadcastResetCard(getOtherPlayers(player), cardId);
        }
    }

    if (to) {
        LogMessage log;
        log.type = "$ViewAllCards";
        log.from = to;
        log.to << player;
        log.card_str = ListI2S(has_ids).join("+");
        sendLog(log, to);

        QVariant decisionData = "viewCards:" + player->objectName();
        thread->trigger(ChoiceMade, this, to, decisionData);

        doNotify(to, S_COMMAND_SHOW_ALL_CARDS, gongxinArgs);
    } else {
        LogMessage log;
        log.type = "$ShowAllCards";
        log.from = player;
        log.card_str = ListI2S(has_ids).join("+");
        sendLog(log);
        foreach(int id, has_ids)
			setCardFlag(id, "visible");
            //Sanguosha->getCard(id)->setFlags("visible");

        doBroadcastNotify(getOtherPlayers(player), S_COMMAND_SHOW_ALL_CARDS, gongxinArgs);

        QVariant data = log.card_str;//ListI2V(has_ids);
        thread->trigger(ShowCards, this, player, data);
    }
}

void Room::retrial(const Card *card, ServerPlayer *player, JudgeStruct *judge, const QString &skill_name, bool exchange)
{
    CardResponseStruct resp(card, judge->who);
    resp.m_isHandcard = player->handCards().contains(card->getEffectiveId());
    resp.m_isRetrial = true;
    QVariant data = QVariant::fromValue(resp);
	
    //if (resp.m_isHandcard)
        thread->trigger(PreCardResponded, this, player, data);
	
    CardsMoveStruct move1(card->getEffectiveId(), judge->who, Player::PlaceJudge,
        CardMoveReason(CardMoveReason::S_REASON_RETRIAL, player->objectName(), skill_name, QString()));
	
    int reasonType = exchange ? CardMoveReason::S_REASON_OVERRIDE : CardMoveReason::S_REASON_JUDGEDONE;
    CardMoveReason reason(reasonType, player->objectName(), exchange ? skill_name : QString(), QString());
    if (judge->retrial_by_response) reason.m_extraData = QVariant::fromValue(judge->retrial_by_response);
    CardsMoveStruct move2(judge->card->getEffectiveId(), judge->who, exchange ? player : NULL,
        Player::PlaceUnknown, exchange ? Player::PlaceHand : Player::DiscardPile, reason);
	
    judge->retrial_by_response = player;
	
    judge->card = Sanguosha->getCard(card->getEffectiveId());
	
    LogMessage log;
    log.type = "$ChangedJudge";
    log.arg = skill_name;
    log.from = player;
    log.to << judge->who;
    log.card_str = judge->card->toString();
    sendLog(log);
	
    QList<CardsMoveStruct> moves;
    moves.append(move1);
    moves.append(move2);
    moveCardsAtomic(moves, true);
    judge->updateResult();
	
    //if (resp.m_isHandcard) {
        thread->trigger(CardResponded, this, player, data);
        thread->trigger(PostCardResponded, this, player, data);
    //}
	
    thread->trigger(AfterRetrial, this, player, data);
}

ServerPlayer *Room::askForYiji(ServerPlayer *guojia, QList<int> &cards, const QString &skill_name,
    bool is_preview, bool visible, bool optional, int max_num, QList<ServerPlayer *> players,
	CardMoveReason reason, const QString &prompt, bool notify_skill)
{
	CardsMoveStruct yiji = askForYijiStruct(guojia,cards,skill_name,is_preview,visible,optional,max_num,players,reason,prompt,notify_skill);
    return (ServerPlayer *)yiji.to;
}

QList<int> Room::askForyiji(ServerPlayer *guojia, QList<int> &cards, const QString &skill_name,
    bool is_preview, bool visible, bool optional, int max_num, QList<ServerPlayer *> players,
	CardMoveReason reason, const QString &prompt, bool notify_skill)
{
	CardsMoveStruct yiji = askForYijiStruct(guojia,cards,skill_name,is_preview,visible,optional,max_num,players,reason,prompt,notify_skill);
    return yiji.card_ids;
}

CardsMoveStruct Room::askForYijiStruct(ServerPlayer *guojia, QList<int> &cards, const QString &skill_name,
    bool is_preview, bool visible, bool optional, int max_num, QList<ServerPlayer *> players,
	CardMoveReason reason, const QString &prompt, bool notify_skill, bool get)
{
    CardsMoveStruct move;
    if (max_num == -1) max_num = cards.length();
    if (cards.isEmpty() || max_num == 0) return move;
    if (players.isEmpty()) players = getOtherPlayers(guojia);
    if (reason.m_reason == CardMoveReason::S_REASON_UNKNOWN) {
        reason.m_playerId = guojia->objectName();
        // when we use ? : here, compiling error occurs under debug mode...
        if (is_preview) reason.m_reason = CardMoveReason::S_REASON_PREVIEWGIVE;
        else reason.m_reason = CardMoveReason::S_REASON_GIVE;
		reason.m_skillName = skill_name;
    }
    tryPause();
    notifyMoveFocus(guojia, S_COMMAND_SKILL_YIJI);
    ServerPlayer *target = NULL;
    AI *ai = guojia->getAI();
    if (ai) {
		QElapsedTimer timer;
		timer.start();
        int card_id = -1;
        QStringList player_names;
        foreach(ServerPlayer *p, players)
            player_names << p->objectName();
        guojia->tag["yijiForAI"] = player_names;
        target = ai->askForYiji(cards, skill_name, card_id);
        if (card_id>=0) move.card_ids << card_id;
		if (Config.AIDelay-timer.elapsed()>0)
			thread->delay(Config.AIDelay-timer.elapsed());
    } else {
        JsonArray arg, player_names;
        arg << JsonUtils::toJsonArray(cards) << optional << max_num;
        foreach(ServerPlayer *p, players)
            player_names << p->objectName();
        arg << QVariant(player_names);
        if (!prompt.isEmpty()) arg << prompt;
		if (doRequest(guojia, S_COMMAND_SKILL_YIJI, arg, true)){
			arg = guojia->getClientReply().value<JsonArray>();
			if (arg.size()>1&&JsonUtils::isString(arg[1])&&JsonUtils::tryParse(arg[0],move.card_ids))
				target = findChild<ServerPlayer *>(arg[1].toString());
		}else{
			ai = guojia->getAI();
			if(ai){
				int card_id = -1;
				QStringList names;
				foreach(ServerPlayer *p, players)
					names << p->objectName();
				guojia->tag["yijiForAI"] = names;
				target = ai->askForYiji(cards, skill_name, card_id);
				if (card_id>=0) move.card_ids << card_id;
			}
		}
    }
	if (!target) return move;
	reason.m_targetId = target->objectName();
    foreach (int id, move.card_ids)
        cards.removeOne(id);
	move.reason = reason;
    move.to = target;
    move.to_place = Player::PlaceHand;
    QVariant decisionData = QString("Yiji:%1:%2:%3").arg(skill_name)
		.arg(target->objectName()).arg(ListI2S(move.card_ids).join("+"));
    thread->trigger(ChoiceMade, this, guojia, decisionData);
    if (notify_skill) {
        LogMessage log;
        log.type = "#InvokeSkill";
        log.from = guojia;
        log.arg = skill_name;
        sendLog(log);
        const Skill *skill = Sanguosha->getSkill(skill_name);
        if (skill){
			DummyCard *dummy_card = new DummyCard(move.card_ids);
			broadcastSkillInvoke(skill_name, skill->getEffectIndex(guojia, dummy_card));
			notifySkillInvoked(guojia, skill_name);
			delete dummy_card;
		}
    }
    if (get){
		guojia->setFlags("Global_GongxinOperator");
        moveCardsAtomic(move, visible);
		guojia->setFlags("-Global_GongxinOperator");
	}
    return move;
}

void Room::addMaxCards(ServerPlayer *player, int num, bool one_turn)
{
    if (num == 0) return;
	if (one_turn) addPlayerMark(player, "ExtraBfMaxCards-Clear", num);
    else addPlayerMark(player, "ExtraBfMaxCards", num);
}

void Room::addAttackRange(ServerPlayer *player, int num, bool one_turn)
{
    if (num == 0) return;
	if (one_turn) addPlayerMark(player, "ExtraBfAttackRange-Clear", num);
    else addPlayerMark(player, "ExtraBfAttackRange", num);
}

void Room::addSlashCishu(ServerPlayer *player, int num, bool one_turn)
{
	if (one_turn) addPlayerMark(player, "ExtraBfSlashCishu-Clear", num);
    else addPlayerMark(player, "ExtraBfSlashCishu", num);
}

void Room::addSlashJuli(ServerPlayer *player, int num, bool one_turn)
{
	if (one_turn) addPlayerMark(player, "ExtraBfSlashJuli-Clear", num);
    else addPlayerMark(player, "ExtraBfSlashJuli", num);
}

void Room::addSlashMubiao(ServerPlayer *player, int num, bool one_turn)
{
	if (one_turn) addPlayerMark(player, "ExtraBfSlashMubiao-Clear", num);
    else addPlayerMark(player, "ExtraBfSlashMubiao", num);
}

void Room::addSlashBuff(ServerPlayer *player, const QString &flags, int num, bool one_turn)
{
    if (num == 0) return;
    QString buff = flags;
    if (buff.isEmpty())
        buff = "cjm";  //c means cishu, j means juli, m means mubiao

    if (buff.contains("c"))
        addSlashCishu(player, num, one_turn);
    if (buff.contains("j"))
        addSlashJuli(player, num, one_turn);
    if (buff.contains("m"))
        addSlashMubiao(player, num, one_turn);
}

void Room::addDistance(ServerPlayer *player, int num, bool player_isfrom ,bool one_turn)
{
    if (player_isfrom) {
		if (one_turn) addPlayerMark(player, "ExtraBfDistanceFrom-Clear", num);
		else addPlayerMark(player, "ExtraBfDistanceFrom", num);
    } else {
		if (one_turn) addPlayerMark(player, "ExtraBfDistanceTo-Clear", num);
		else addPlayerMark(player, "ExtraBfDistanceTo", num);
    }
}

QList<int> Room::getAvailableCardList(ServerPlayer *player, const QString &flags, const QString &skill_name, const Card *card, bool except_delayedtrick)
{
    QList<int> list;
    QStringList names, ban = Sanguosha->getBanPackages();
    for (int id = 0; id < Sanguosha->getCardCount(); id++) {
        const Card *c = Sanguosha->getEngineCard(id);
		if (names.contains(c->objectName())||(except_delayedtrick&&c->isKindOf("DelayedTrick"))
			||c->objectName().startsWith("_")||ban.contains(c->getPackage())) continue;
        if ((flags.contains("basic")&&c->isKindOf("BasicCard"))
			||(flags.contains("trick")&&c->isKindOf("TrickCard"))
			||(flags.contains("equip")&&c->isKindOf("EquipCard"))){
			Card *cc = Sanguosha->cloneCard(c->objectName());
			if (card != NULL) cc->addSubcard(card);
			cc->setSkillName(skill_name);
			cc->deleteLater();
			if (cc->isAvailable(player)){
				names << c->objectName();
				list << id;
			}
		}
    }
    return list;
}

QList<ServerPlayer *> Room::getCardTargets(ServerPlayer *from, const Card *card, QList<ServerPlayer *> except_players, bool isHandcard)
{
    QList<ServerPlayer *> targets;
    if (from->isCardLimited(card, Card::MethodUse, isHandcard)) return targets;
    //if (!card->isAvailable(from)) return targets;  //【杀】、【酒】就不能获取目标了
    //这个函数获得的是所有可以成为目标的角色，所以【无中生有】、【桃】、【酒】、装备牌等不会只return自己
    foreach (ServerPlayer *p, getAllPlayers()) {
        if (except_players.contains(p)) continue;
		int x = 0;
		if (card->targetFilter(QList<const Player *>(),p,from,x)||x>0)
			targets << p;
		else if(card->isKindOf("Slash")&&from->canSlash(p,card))
			targets << p;
    }
    return targets;
}

bool Room::canMoveField(const QString &flags, QList<ServerPlayer *> froms, QList<ServerPlayer *> tos)
{
    QString newflags = flags;
    if (flags.isEmpty()) newflags = "ej";
    if (froms.isEmpty()) froms = getAlivePlayers();
    foreach (ServerPlayer *p, froms) {
		QList<ServerPlayer *> new_tos = tos;
		if (new_tos.isEmpty()) new_tos = getOtherPlayers(p);
        foreach (const Card *c, p->getCards(newflags)) {
            foreach (ServerPlayer *d, new_tos) {
                if (c->isKindOf("EquipCard")) {
                    const EquipCard *equip = qobject_cast<const EquipCard *>(c->getRealCard());
                    if (!d->getEquip(equip->location())&&!p->isProhibited(d, c))
                        return true;
                } else if (c->isKindOf("DelayedTrick")) {
                    if (!p->isProhibited(d, c))
                        return true;
                }
            }
        }
    }
    return false;
}

bool Room::moveField(ServerPlayer *player, const QString &reason, bool optional, const QString &flags, QList<ServerPlayer *> froms,
                    QList<ServerPlayer *> tos)
{
    QString newflags = flags;
    if (flags.isEmpty()) newflags = "ej";

    QList<ServerPlayer *> from_players;
    if (froms.isEmpty()) froms = getAlivePlayers();

    foreach (ServerPlayer *p, froms) {
        QList<ServerPlayer *> newFroms;
		newFroms << p;
		if (canMoveField(newflags, newFroms, tos))
			from_players << p;
    }

    QString prompt = "@movefield-from";
    if (newflags.contains("e") && !newflags.contains("j"))
        prompt = "@movefield-equip-from";
    else if (newflags.contains("j") && !newflags.contains("e"))
        prompt = "@movefield-judge-from";

    if (optional) prompt = prompt + "-optional";
    ServerPlayer *from = askForPlayerChosen(player, from_players, reason + "_from", prompt, optional);
	if(!from) return false;

    QList<int> disabled_ids;
    if (tos.isEmpty()) tos = getOtherPlayers(from);
	foreach (const Card *c, from->getCards(newflags)) {
		bool add = true;
		foreach (ServerPlayer *d, tos) {
			if (c->isKindOf("EquipCard")) {
				const EquipCard *equip = qobject_cast<const EquipCard *>(c->getRealCard());
				if (!d->getEquip(equip->location()) && !from->isProhibited(from, c)){
					add = false;
					break;
				}
			} else if (c->isKindOf("DelayedTrick")) {
				if (!from->isProhibited(d, c)){
					add = false;
					break;
				}
			}
		}
		if (add)
			disabled_ids << c->getId();
	}
	doAnimate(S_ANIMATE_INDICATE, player->objectName(), from->objectName());
    int id = askForCardChosen(player, from, newflags, reason, false, Card::MethodNone, disabled_ids);
    Player::Place place = getCardPlace(id);
    const Card *c = Sanguosha->getCard(id);

    QList<ServerPlayer *> to_players;
    foreach (ServerPlayer *p, tos) {
        if (place == Player::PlaceEquip) {
            const EquipCard *equip = qobject_cast<const EquipCard *>(c->getRealCard());
            if (!p->getEquip(equip->location()) && !from->isProhibited(p, c))
                to_players << p;
        } else if (place == Player::PlaceDelayedTrick) {
            if (!from->isProhibited(p, c))
                to_players << p;
        }
    }
    if (to_players.isEmpty()) return false;

    ServerPlayer *to = askForPlayerChosen(player, to_players, reason + "_to", "@movefield-to:" + c->objectName());
	doAnimate(S_ANIMATE_INDICATE, player->objectName(), to->objectName());
    moveCardTo(c, from, to, place, CardMoveReason(CardMoveReason::S_REASON_TRANSFER, player->objectName(), reason, QString()), true);
    return true;
}

bool Room::isWeidi(ServerPlayer *player)
{
    return player && !player->isLord() && player->hasSkill("weidi");
}

void Room::changeTranslation(ServerPlayer *player, const QString &skill_name, const QString &new_translation, int num)
{
    Sanguosha->addTranslationEntry(":"+skill_name,new_translation);
    if (!player->hasSkill(skill_name, true)) return;
	JsonArray args1;//, args2;
	args1 << QSanProtocol::S_GAME_EVENT_UPDATE_SKILL << player->objectName() << skill_name;
	//args2 << QSanProtocol::S_GAME_EVENT_ACQUIRE_SKILL << player->objectName() << skill_name;
	if (num>0) args1 << num;
	doBroadcastNotify(QSanProtocol::S_COMMAND_LOG_EVENT, args1);
	//doBroadcastNotify(QSanProtocol::S_COMMAND_LOG_EVENT, args2);
    //更新技能图标上的技能描述
    doNotify(player, S_COMMAND_UPDATE_SKILL, QVariant(skill_name));  //自带更新武将图上的技能描述的功能，但有时会失灵，不知道为何
}

void Room::changeTranslation(ServerPlayer *player, const QString &skill_name, int num)
{
    QString new_translation = ":"+skill_name;
	if(num==0) new_translation = Sanguosha->translate(new_translation, true);
	else new_translation = Sanguosha->translate(new_translation+QString::number(num));
    changeTranslation(player, skill_name, new_translation, num);
}

int Room::getChangeSkillState(ServerPlayer *player, const QString &skill_name)
{
    QString str = "ChangeSkill_" + skill_name + "_State";
    int n = player->property(str.toStdString().c_str()).toInt();
    if (n <= 0) n = 1;
    return n;
}

void Room::setChangeSkillState(ServerPlayer *player, const QString &skill_name, int n)
{
    if (player->isDead()) return;
    int m = getChangeSkillState(player, skill_name);

    if (n <= 0) n = 1;

    QString str = "ChangeSkill_" + skill_name + "_State";
    setPlayerProperty(player, str.toStdString().c_str(), n);

    changeTranslation(player, skill_name, n);
    setPlayerMark(player, QString("&%1+%2_num").arg(skill_name).arg(m), 0);
    if (player->hasSkill(skill_name, true))
		setPlayerMark(player, QString("&%1+%2_num").arg(skill_name).arg(n), 1);
}

bool Room::CardInPlace(const Card *card, Player::Place place)
{
    QList<int> list;
    if (card->isVirtualCard())
        list = card->getSubcards();
    else list << card->getId();

    if (list.isEmpty()) return false;

    foreach (int id, list) {
        if (getCardPlace(id) != place)
            return false;
    }
    return true;
}

bool Room::CardInTable(const Card *card)
{
    //Q_ASSERT(card != NULL);
    return card&&CardInPlace(card, Player::PlaceTable);
}

bool Room::hasCurrent(bool need_alive)
{
    return current!=NULL&&(!need_alive||current->isAlive());
}

QList<int> Room::showDrawPile(ServerPlayer *player, int num, const QString &skill_name, bool liangchu, bool isTop)
{
    if (num <= 0) return QList<int>();
    QList<int> ids = getNCards(num, liangchu, isTop);
    if (liangchu) {
        CardsMoveStruct move(ids, NULL, Player::PlaceTable,
            CardMoveReason(CardMoveReason::S_REASON_TURNOVER, player->objectName(), skill_name, QString()));
        moveCardsAtomic(move, true);
    } else {
		JsonArray arg;
        arg << "." << false << JsonUtils::toJsonArray(ids);
        doBroadcastNotify(QSanProtocol::S_COMMAND_SHOW_ALL_CARDS, arg);
		LogMessage log;
        log.type = isTop ? "$TurnOver" : "$ShowEnd";
        log.from = player;
        log.card_str = ListI2S(ids).join("+");
        sendLog(log);
        if (isTop) returnToTopDrawPile(ids);
        else returnToEndDrawPile(ids);
    }
    return ids;
}

void Room::ignoreCards(ServerPlayer *player, QList<int> ids)
{
    foreach (int id, ids)
        setPlayerCardLimitation(player, "ignore", QString::number(id), true);
}

void Room::ignoreCards(ServerPlayer *player, int id)
{
    QList<int> ids;
    ids << id;
    return ignoreCards(player, ids);
}

void Room::ignoreCards(ServerPlayer *player, const Card *card)
{
    QList<int> ids;
    if (card->isVirtualCard())
		ids = card->getSubcards();
    else ids << card->getId();
    return ignoreCards(player, ids);
}

void Room::breakCard(QList<int> ids,ServerPlayer *player)
{
	if (ids.isEmpty()) return;
	LogMessage log;
	log.type = player?"$BreakCard":"$BreakCard2";
	log.from = player;
	log.card_str = ListI2S(ids).join("+");
	sendLog(log);
	QVariantList bds = getTag("BreakCard").toList();
    foreach (QVariant qv, bds){
		if(getCardPlace(qv.toInt())!=Player::PlaceTable)
			bds.removeAll(qv);
	}
    foreach (int id, ids){
		if(!bds.contains(QVariant(id)))
			bds << id;
	}
	setTag("BreakCard",bds);
    CardsMoveStruct move;
    move.card_ids = ids;
    move.to_place = Player::PlaceTable;
    CardMoveReason reason(CardMoveReason::S_MASK_BASIC_REASON, player?player->objectName():"", "BreakCard", QString());
    move.reason = reason;
    moveCardsAtomic(move, true, false);
}

void Room::breakCard(int id,ServerPlayer *player)
{
    QList<int> ids;
    ids << id;
    return breakCard(ids,player);
}

void Room::breakCard(const Card *card,ServerPlayer *player)
{
    QList<int> ids;
    if (card->isVirtualCard())
		ids = card->getSubcards();
    else ids << card->getId();
    return breakCard(ids,player);
}

void Room::notifyMoveToPile(ServerPlayer *player, const QList<int> &cards, const QString &reason, Player::Place place, bool in, bool is_visible)
{
    QList<CardsMoveStruct> moves;
    if (in) {
        foreach (int id, ListV2I(player->tag[reason + "ForAI"].toList())) {
			CardsMoveStruct move = CardsMoveStruct(id, player, getCardOwner(id), Player::PlaceSpecial, getCardPlace(id), CardMoveReason(CardMoveReason::S_REASON_UNKNOWN, player->objectName()));
			move.from_pile_name = "#" + reason;
			moves << move;
        }
        foreach (int id, cards) {/*
            const Card *card = Sanguosha->getCard(id);
            QStringList info;//为了处理锁定视为技影响的卡牌，先用这个蠢方法
            info << "CardInformationHelper" << card->getSuitString() << QString::number(card->getNumber());
            setCardFlag(card, info.join("|"));*/
			if(place==Player::PlaceUnknown) place = getCardPlace(id);
			CardsMoveStruct move = CardsMoveStruct(id, getCardOwner(id), player, place, Player::PlaceSpecial, CardMoveReason(CardMoveReason::S_REASON_UNKNOWN, player->objectName()));
			move.to_pile_name = "#" + reason;
			moves << move;
        }
        player->tag[reason + "ForAI"] = ListI2V(cards);/*
        CardsMoveStruct move = CardsMoveStruct(cards, getCardOwner(cards.first()), player, place, Player::PlaceSpecial, CardMoveReason(CardMoveReason::S_REASON_UNKNOWN, player->objectName()));
        move.to_pile_name = "#" + reason;
		moves << move;*/
    } else {/*
        foreach (int id, cards) {
            const Card *card = Sanguosha->getCard(id);
            foreach (QString flag, card->getFlags()) {
                if (flag.startsWith("CardInformationHelper|"))
					setCardFlag(card, "-" + flag);
            }
        }
        CardsMoveStruct move = CardsMoveStruct(cards, player, getCardOwner(cards.first()), Player::PlaceSpecial, place, CardMoveReason(CardMoveReason::S_REASON_UNKNOWN, player->objectName()));
        move.from_pile_name = "#" + reason;
		moves << move;*/
        foreach (int id, ListV2I(player->tag[reason + "ForAI"].toList())) {
			Player::Place place_ = place;
			if(place==Player::PlaceUnknown) place_ = getCardPlace(id);
			CardsMoveStruct move = CardsMoveStruct(id, player, getCardOwner(id), Player::PlaceSpecial, place_, CardMoveReason(CardMoveReason::S_REASON_UNKNOWN, player->objectName()));
			move.from_pile_name = "#" + reason;
			moves << move;
        }
		player->tag[reason + "ForAI"] = QVariantList();
    }
    QList<ServerPlayer *> _player;
    _player << player;
    notifyMoveCards(true, moves, is_visible, _player);
    notifyMoveCards(false, moves, is_visible, _player);
}

QString Room::ZhizheCardViewAsEquip(const Card *card)
{
	if(!card->isVirtualCard()||card->subcardsLength()==1){
		int id = card->getEffectiveId();
		if(Sanguosha->getEngineCard(id)->objectName().contains("_zhizhe_")){
			QStringList infos = getTag("ZhizheFilter_"+QString::number(id)).toString().split("+");
			if (infos.length()==3) return infos.first();
		}
	}
	return QString();
}

QString Room::generatePlayerName()
{
    static unsigned int id = 0;
    id++;
    return QString("sgs%1").arg(id);
}

QString Room::askForOrder(ServerPlayer *player, const QString &default_choice)
{
    tryPause();
    notifyMoveFocus(player, S_COMMAND_CHOOSE_ORDER);

	if(!player->getAI()&&doRequest(player, S_COMMAND_CHOOSE_ORDER, (int)S_REASON_CHOOSE_ORDER_TURN, true)){
		QVariant clientReply = player->getClientReply();
		if(JsonUtils::isNumber(clientReply))
			return (Game3v3Camp)clientReply.toInt() == S_CAMP_WARM ? "warm" : "cool";
	}
    return default_choice;
}

QString Room::askForRole(ServerPlayer *player, const QStringList &roles, const QString &scheme)
{
    tryPause();
    notifyMoveFocus(player, S_COMMAND_CHOOSE_ROLE_3V3);

    QStringList squeezed = roles.toSet().toList();
    QString result = "abstain";

    JsonArray arg;
    arg << scheme << JsonUtils::toJsonArray(squeezed);
	if(doRequest(player, S_COMMAND_CHOOSE_ROLE_3V3, arg, true)){
		QVariant clientReply = player->getClientReply();
		if(JsonUtils::isString(clientReply))
			result = clientReply.toString();
	}
    return result;
}

void Room::networkDelayTestCommand(ServerPlayer *player, const QVariant &)
{
    qint64 delay = player->endNetworkDelayTest();
    QString reportStr = tr("<font color=#EEB422>The network delay of player <b>%1</b> is %2 milliseconds.</font>").arg(player->screenName()).arg(delay);
    speakCommand(player, QVariant(reportStr.toUtf8().toBase64()));
    return ;
}

void Room::sortByActionOrder(QList<ServerPlayer *> &players)
{
    if (players.size()>1){
		QList<ServerPlayer *> newplayers;
		foreach (ServerPlayer *p, getAllPlayers(true)) {
			while (players.contains(p)){
				players.removeOne(p);
				newplayers << p;
			}
		}
		players = newplayers;
	}
	//qSort(players.begin(), players.end(), ServerPlayer::CompareByActionOrder);
}

int Room::getBossModeExpMult(int level) const
{
    lua_getglobal(lua, "bossModeExpMult");
    lua_pushinteger(lua, level);
    int res = 0, ret = lua_pcall(lua, 1, 1, 0);
    if (ret == 0) {
        res = lua_tointeger(lua, -1);
        lua_pop(lua, 1);
    }
    return res;
}

