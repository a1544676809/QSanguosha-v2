#include "serverplayer.h"
//#include "skill.h"
#include "engine.h"
//#include "standard.h"
#include "maneuvering.h"
//#include "ai.h"
#include "settings.h"
#include "recorder.h"
#include "banpair.h"
//#include "lua-wrapper.h"
#include "json.h"
#include "gamerule.h"
//#include "util.h"
#include "exppattern.h"
#include "wrapped-card.h"
#include "room.h"
#include "roomthread.h"
#include "socket.h"

using namespace QSanProtocol;

const int ServerPlayer::S_NUM_SEMAPHORES = 6;

ServerPlayer::ServerPlayer(Room *room)
    : Player(room), m_isClientResponseReady(false), m_isWaitingReply(false),
    socket(NULL), room(room),onsole_owner(NULL),
    ai(NULL), trust_ai(new TrustAI(this)), recorder(NULL),
    _m_phases_index(0), next(NULL)
{
    semas = new QSemaphore *[S_NUM_SEMAPHORES];
    for (int i = 0; i < S_NUM_SEMAPHORES; i++)
        semas[i] = new QSemaphore(0);
	onsole_owner = this;
}

ServerPlayer::~ServerPlayer()
{
    for (int i = 0; i < S_NUM_SEMAPHORES; i++)
        delete semas[i];
    delete[] semas;
    delete trust_ai;
}

/*void ServerPlayer::drawCard(const Card *card)
{
    handcards << card;
}*/

Room *ServerPlayer::getRoom() const
{
    return room;
}

void ServerPlayer::setOnsoleOwner(ServerPlayer *onsole_owner)
{
    this->onsole_owner = onsole_owner;
}

ServerPlayer *ServerPlayer::getOnsoleOwner() const
{
	return onsole_owner;
}

void ServerPlayer::broadcastSkillInvoke(const QString &card_name) const
{
    room->broadcastSkillInvoke(card_name, getGender()!=General::Female, -1);
}

void ServerPlayer::broadcastSkillInvoke(const Card *card) const
{
    if (card->isMute()) return;
    QString skill_name = card->getSkillName();
	if(skill_name.isEmpty()){
		skill_name = card->getCommonEffectName();
        if (skill_name.isEmpty()) broadcastSkillInvoke(card->objectName());
		else room->broadcastSkillInvoke(skill_name, "common");
	}else{
		const Skill *skill = Sanguosha->getSkill(skill_name);
		if (skill) {
			int index = skill->getEffectIndex(this, card);
			if (index == 0) return;
			if ((index == -1 && skill->getSources().isEmpty()) || index == -2) {
				skill_name = card->getCommonEffectName();
				if (skill_name.isEmpty()) broadcastSkillInvoke(card->objectName());
				else room->broadcastSkillInvoke(skill_name, "common");
			} else
				room->broadcastSkillInvoke(skill_name, index, (ServerPlayer *)this);
		}else
			broadcastSkillInvoke(skill_name);
	}
}

void ServerPlayer::peiyin(const Skill *skill, int type)
{
    room->broadcastSkillInvoke(skill, type, this);
}

void ServerPlayer::peiyin(const QString &skillName, int type)
{
    room->broadcastSkillInvoke(skillName, type, this);
}

/*int ServerPlayer::getRandomHandCardId() const
{
    const Card * c = getRandomHandCard();
	if (c) return c->getEffectiveId();
	return -1;
}

const Card *ServerPlayer::getRandomHandCard() const
{
	if (handcards.isEmpty()) return NULL;
    return handcards.at(qrand()%handcards.length());
}*/

void ServerPlayer::obtainCard(const Card *card, bool unhide)
{
    CardMoveReason reason(CardMoveReason::S_REASON_GOTCARD, objectName());
    room->obtainCard(this, card, reason, unhide);
}

void ServerPlayer::throwAllEquips(const QString &reason)
{
    DummyCard *card = new DummyCard;
    foreach (const Card *equip, getEquips())
        if (!isJilei(card)) card->addSubcard(equip);
    if (card->subcardsLength() > 0)
        room->throwCard(card, reason, this);
    delete card;
}

void ServerPlayer::throwAllHandCards(const QString &reason)
{
    int card_length = getHandcardNum();
    room->askForDiscard(this, reason, card_length, card_length);
}

void ServerPlayer::throwAllHandCardsAndEquips(const QString &reason)
{
    int card_length = getCardCount();
    room->askForDiscard(this, reason, card_length, card_length, false, true);
}

void ServerPlayer::throwAllMarks(bool visible_only)
{
    // throw all marks
    foreach (QString mark_name, marks.keys()) {
        if (mark_name == "@bossExp" || (visible_only && !mark_name.startsWith("@") && !mark_name.startsWith("&")) || mark_name.endsWith("-Keep"))
            continue;

        if (marks.value(mark_name, 0) != 0)
            room->setPlayerMark(this, mark_name, 0);
    }
}

void ServerPlayer::clearOnePrivatePile(const QString &pile_name)
{
    if (!piles.contains(pile_name))
        return;
    QList<int> &pile = piles[pile_name];

    if (pile.isEmpty()) return;

    DummyCard *dummy = new DummyCard(pile);
    CardMoveReason reason(CardMoveReason::S_REASON_REMOVE_FROM_PILE, objectName());
    room->throwCard(dummy, reason, NULL);
    delete dummy;
    piles.remove(pile_name);
}

void ServerPlayer::clearPrivatePiles()
{
    foreach(QString pile_name, piles.keys())
        clearOnePrivatePile(pile_name);
    piles.clear();
}

void ServerPlayer::bury()
{
    clearFlags();
    clearHistory();
    throwAllCards();
    throwAllMarks();
    clearPrivatePiles();

    room->clearPlayerCardLimitation(this, false);
}

void ServerPlayer::throwAllCards(const QString &reason)
{
    DummyCard *card = isKongcheng() ? new DummyCard : wholeHandCards();
    foreach(const Card *equip, getEquips())
        card->addSubcard(equip);
    if (card->subcardsLength() > 0)
        room->throwCard(card, reason, this);
    delete card;

    foreach (const Card *trick, getJudgingArea()) {
        CardMoveReason reason2(CardMoveReason::S_REASON_THROW, objectName(), "", reason);
        room->throwCard(trick, reason2, NULL);
    }
}

void ServerPlayer::drawCards(int n, const QString &reason, bool isTop, bool visible)
{
    room->drawCards(this, n, reason, isTop, visible);
}

QList<int> ServerPlayer::drawCardsList(int n, const QString &reason, bool isTop, bool visible)
{
    return room->drawCardsList(this, n, reason, isTop, visible);
}

bool ServerPlayer::askForSkillInvoke(const QString &skill_name, const QVariant &data, bool notify)
{
    return room->askForSkillInvoke(this, skill_name, data, notify);
}

bool ServerPlayer::askForSkillInvoke(const Skill *skill, const QVariant &data, bool notify)
{
    //Q_ASSERT(skill != NULL);
    return skill&&askForSkillInvoke(skill->objectName(), data, notify);
}

bool ServerPlayer::askForSkillInvoke(const QString &skill_name, ServerPlayer *player, bool notify)
{
    return askForSkillInvoke(skill_name, player == NULL ? QVariant() : QVariant::fromValue(player), notify);
}

bool ServerPlayer::askForSkillInvoke(const Skill *skill, ServerPlayer *player, bool notify)
{
    //Q_ASSERT(skill != NULL);
    return skill&&askForSkillInvoke(skill->objectName(), player, notify);
}

QList<int> ServerPlayer::forceToDiscard(int discard_num, bool include_equip, bool is_discard, const QString &pattern)
{
    QString flags = "h";
    if (include_equip)
        flags.append("e");

    QList<const Card *> all_cards = getCards(flags);
    qShuffle(all_cards);
    ExpPattern exp_pattern(pattern);

    QList<int> to_discard;
    foreach (const Card *c, all_cards){
        if ((is_discard&&isJilei(c))||!exp_pattern.match(this, c))
            continue;
        to_discard << c->getId();
        if (to_discard.length() >= discard_num)
            break;
    }
    return to_discard;
}

int ServerPlayer::aliveCount() const
{
    return room->alivePlayerCount();
}

/*int ServerPlayer::getHandcardNum() const
{
    return handcards.size();
}*/

void ServerPlayer::setSocket(ClientSocket *socket)
{
    if (socket) {
        connect(socket, SIGNAL(disconnected()), this, SIGNAL(disconnected()));
        connect(socket, SIGNAL(message_got(const char *)), this, SLOT(getMessage(const char *)));
        connect(this, SIGNAL(message_ready(QString)), this, SLOT(sendMessage(QString)));
    } else {
        if (this->socket) {
            this->disconnect(this->socket);
            this->socket->disconnect(this);
            this->socket->disconnectFromHost();
            this->socket->deleteLater();
        }

        disconnect(this, SLOT(sendMessage(QString)));
    }

    this->socket = socket;
}

void ServerPlayer::kick()
{
    room->notifyProperty(this, this, "flags", "is_kicked");
    if (socket != NULL) socket->disconnectFromHost();
    setSocket(NULL);
}

void ServerPlayer::getMessage(const char *message)
{
    QString request = message;
    if (request.endsWith("\n"))
        request.chop(1);

    emit request_got(request);
}

void ServerPlayer::unicast(const QString &message)
{
    emit message_ready(message);

    if (recorder)
        recorder->recordLine(message);
}

void ServerPlayer::startNetworkDelayTest()
{
    test_time = QDateTime::currentDateTime();
    Packet packet(S_SRC_ROOM | S_TYPE_NOTIFICATION | S_DEST_CLIENT, S_COMMAND_NETWORK_DELAY_TEST);
    invoke(&packet);
}

qint64 ServerPlayer::endNetworkDelayTest()
{
    return test_time.msecsTo(QDateTime::currentDateTime());
}

void ServerPlayer::startRecord()
{
    recorder = new Recorder(this);
}

void ServerPlayer::saveRecord(const QString &filename)
{
    if (recorder)
        recorder->save(filename);
}

void ServerPlayer::addToSelected(const QString &general)
{
    selected.append(general);
}

QStringList ServerPlayer::getSelected() const
{
    return selected;
}

QString ServerPlayer::findReasonable(const QStringList &generals, bool no_unreasonable)
{
    QStringList ban_list;
	if (Config.EnableBasara)
		ban_list << Config.value("Banlist/Basara").toStringList();
	if (Config.GameMode == "zombie_mode")
		ban_list << Config.value("Banlist/Zombie").toStringList();
	if (Config.GameMode.endsWith("p")
		|| Config.GameMode.endsWith("pd")
		|| Config.GameMode.endsWith("pz")
		|| Config.GameMode.contains("_mini_")
		|| Config.GameMode == "custom_scenario") {
		ban_list << Config.value("Banlist/Roles").toStringList();
	}
	foreach (QString name, generals) {
        if (Config.Enable2ndGeneral) {
            if (getGeneral()) {
                if (!BanPair::isBanned(getGeneralName()) && BanPair::isBanned(getGeneralName(), name)) continue;
				if (Config.EnableHegemony && getGeneral()->getKingdom() != Sanguosha->getGeneral(name)->getKingdom())
					continue;
            } else if(BanPair::isBanned(name)) continue;
        }
		if (ban_list.contains(name)) continue;
        return name;
    }

    if (no_unreasonable)
        return QString();

    return generals.first();
}

void ServerPlayer::clearSelected()
{
    selected.clear();
}

void ServerPlayer::sendMessage(const QString &message)
{
    if (socket) {
#ifndef QT_NO_DEBUG
        printf("%s", qPrintable(objectName()));
#endif
#ifdef LOGNETWORK
        emit Sanguosha->logNetworkMessage("send "+this->objectName()+":"+message);
#endif
        socket->send(message);
    }
}

void ServerPlayer::invoke(const AbstractPacket *packet)
{
    unicast(packet->toString());
}

QString ServerPlayer::reportHeader() const
{
    return QString("%1 ").arg(objectName().isEmpty()?tr("Anonymous"):objectName());
}

void ServerPlayer::removeCard(const Card *card, Place place)
{
    if(place==PlaceEquip){
        qobject_cast<const EquipCard *>(card->getRealCard())->onUninstall(this);
        LogMessage log;
        log.type = "#Uninstall";
        log.card_str = card->toString();
        log.from = this;
        room->sendLog(log);
	}
	Player::removeCard(card, place);
	/*switch (place) {
    case PlaceHand: {
        handcards.removeAll(card);
        break;
    }case PlaceEquip: {
        WrappedCard *wrapped = Sanguosha->getWrappedCard(card->getEffectiveId());
        const EquipCard *equip = qobject_cast<const EquipCard *>(wrapped->getRealCard());
        if (!equip) equip = qobject_cast<const EquipCard *>(wrapped);
            //equip = qobject_cast<const EquipCard *>(Sanguosha->getEngineCard(card->getEffectiveId()));
        //Q_ASSERT(equip != NULL);
        equip->onUninstall(this);
        removeEquip(wrapped);

        LogMessage log;
        log.type = "#Uninstall";
        log.card_str = wrapped->toString();
        log.from = this;
        room->sendLog(log);
        break;
    }case PlaceDelayedTrick: {
        removeDelayedTrick(card);
        break;
    }case PlaceSpecial: {
        int card_id = card->getEffectiveId();
        QString pile_name = getPileName(card_id);

        //@todo: sanity check required
        if (!pile_name.isEmpty())
            piles[pile_name].removeOne(card_id);

        break;
    }default:
        break;
    }*/
}

void ServerPlayer::addCard(const Card *card, Place place)
{
	Player::addCard(card, place);
    if(place==PlaceEquip){
        qobject_cast<const EquipCard *>(card->getRealCard())->onInstall(this);
	}
	/*switch (place) {
    case PlaceHand: {
        handcards << card;
        break;
    }case PlaceEquip: {
        WrappedCard *wrapped = Sanguosha->getWrappedCard(card->getEffectiveId());
        const EquipCard *equip = qobject_cast<const EquipCard *>(wrapped->getRealCard());
        setEquip(wrapped);
        equip->onInstall(this);
        break;
    }case PlaceDelayedTrick: {
        addDelayedTrick(card);
        break;
    }default:
        break;
    }*/
}

/*bool ServerPlayer::isLastHandCard(const Card *card, bool contain) const
{
	if(card->isVirtualCard()){
		QList<int> ids = card->getSubcards();
		if(ids.length()>0){
			if (contain) {
				foreach (const Card *h, handcards) {
					if (!ids.contains(h->getId()))
						return false;
				}
				return true;
			} else if(ids.length()>=handcards.length()){
				foreach (int id, ids) {
					if (!handcards.contains(Sanguosha->getCard(id)))
						return false;
				}
				return true;
			}
		}
	}else if(handcards.length() == 1)
		return handcards.contains(card);
    return false;
}

QList<const Card *> ServerPlayer::getHandcards() const
{
    return handcards;
}*/

QList<const Card *> ServerPlayer::getCards(const QString &flags) const
{
    QList<const Card *> cards;
    if (flags.contains("h"))
        cards << getHandcards();
    if (flags.contains("e"))
        cards << getEquips();
    if (flags.contains("j"))
        cards << getJudgingArea();

    return cards;
}

DummyCard *ServerPlayer::wholeHandCards() const
{
    if (isKongcheng()) return NULL;

    DummyCard *dummy_card = new DummyCard;
    foreach(const Card *card, getHandcards())
        dummy_card->addSubcard(card->getId());

    return dummy_card;
}

QList<int> ServerPlayer::getHandPile() const
{
    QList<int> handpile = Player::getHandPile();
    if (tag.value("TaoxiHere", false).toBool()) {
        bool ok = false;
        int id = tag.value("TaoxiId").toInt(&ok);
        if (ok && !handpile.contains(id))
            handpile << id;
    }
    return handpile;
}

bool ServerPlayer::hasNullification() const
{
    foreach (const Card *card, getHandcards()) {
        if (card->objectName() == "nullification")
            return true;
    }
    foreach (int id, getHandPile()) {
        if (Sanguosha->getCard(id)->objectName() == "nullification")
            return true;
    }
    foreach (const Skill *skill, getVisibleSkillList(true)) {
        if (!hasSkill(skill)) continue;
        if (skill->inherits("ViewAsSkill")) {
            const ViewAsSkill *vsskill = qobject_cast<const ViewAsSkill *>(skill);
            //if (vsskill->isEnabledAtNullification(this)) return true;
            if (vsskill->isEnabledAtResponse(this, "nullification")) return true;
        } else if (skill->inherits("TriggerSkill")) {
            const TriggerSkill *trigger_skill = qobject_cast<const TriggerSkill *>(skill);
            if (trigger_skill && trigger_skill->getViewAsSkill()) {
                const ViewAsSkill *vsskill = qobject_cast<const ViewAsSkill *>(trigger_skill->getViewAsSkill());
                //if (vsskill && vsskill->isEnabledAtNullification(this)) return true;
                if (vsskill && vsskill->isEnabledAtResponse(this, "nullification")) return true;
            }
        }
    }
    return false;
}

bool ServerPlayer::pindian(ServerPlayer *target, const QString &reason, const Card *card1)
{
    PindianStruct *pindian_struct = PinDian(target, reason, card1);
	if (pindian_struct) return pindian_struct->success;
    return NULL;
}

int ServerPlayer::pindianInt(ServerPlayer *target, const QString &reason, const Card *card1)
{
    PindianStruct *pindian_struct = PinDian(target, reason, card1);
    if (pindian_struct->success) return 1;
    else if (pindian_struct->from_number == pindian_struct->to_number) return 0;
    else if (pindian_struct->from_number < pindian_struct->to_number) return -1;
    return -2;
}

PindianStruct *ServerPlayer::PinDian(ServerPlayer *target, const QString &reason, const Card *card1)
{
    //Q_ASSERT(canPindian(target, false));

    LogMessage log;
    log.type = "#Pindian";
    log.from = this;
    log.to << target;
    room->sendLog(log);

    PindianStruct *pindian_struct = new PindianStruct;
    pindian_struct->from = this;
    pindian_struct->to = target;
    pindian_struct->from_card = card1;
    pindian_struct->to_card = NULL;
    pindian_struct->reason = reason;

    RoomThread *thread = room->getThread();
    QVariant data = QVariant::fromValue(pindian_struct);
    thread->trigger(AskforPindianCard, room, this, data);
    pindian_struct = data.value<PindianStruct *>();

    if (!pindian_struct->from_card && !pindian_struct->to_card) {
        QList<const Card *> cards = room->askForPindianRace(this, target, reason);
        pindian_struct->from_card = cards.first();
        pindian_struct->to_card = cards.last();
    } else if (!pindian_struct->to_card)
        pindian_struct->to_card = room->askForPindian(target, this, reason);
    else if (!pindian_struct->from_card)
        pindian_struct->from_card = room->askForPindian(this, this, reason);

    if (!pindian_struct->from_card || !pindian_struct->to_card) return NULL;

    pindian_struct->from_number = pindian_struct->from_card->getNumber();
    pindian_struct->to_number = pindian_struct->to_card->getNumber();

    CardsMoveStruct move1;
    move1.card_ids << pindian_struct->from_card->getEffectiveId();
    move1.from = room->getCardOwner(pindian_struct->from_card->getEffectiveId());
    move1.to = NULL;
    move1.to_place = Player::PlaceTable;
    move1.reason = CardMoveReason(CardMoveReason::S_REASON_PINDIAN, pindian_struct->from->objectName(),
        pindian_struct->to->objectName(), reason, "");

    CardsMoveStruct move2;
    move2.card_ids << pindian_struct->to_card->getEffectiveId();
    move2.from = room->getCardOwner(pindian_struct->to_card->getEffectiveId());
    move2.to = NULL;
    move2.to_place = Player::PlaceTable;
    move2.reason = CardMoveReason(CardMoveReason::S_REASON_PINDIAN, pindian_struct->to->objectName(),
		reason, "");

    QList<CardsMoveStruct> moves;
    moves.append(move1);
    moves.append(move2);
    room->moveCardsAtomic(moves, true);

    log.type = "$PindianResult";
    log.from = pindian_struct->from;
    log.card_str = QString::number(pindian_struct->from_card->getEffectiveId());
    room->sendLog(log);

    log.from = pindian_struct->to;
    log.card_str = QString::number(pindian_struct->to_card->getEffectiveId());
    room->sendLog(log);

    data = QVariant::fromValue(pindian_struct);
    thread->trigger(PindianVerifying, room, this, data);
    pindian_struct = data.value<PindianStruct *>();

    pindian_struct->success = pindian_struct->from_number > pindian_struct->to_number;

    log.type = pindian_struct->success ? "#PindianSuccess" : "#PindianFailure";
    log.from = this;
    log.to.clear();
    log.to << target;
    room->sendLog(log);

    JsonArray arg;
    arg << S_GAME_EVENT_REVEAL_PINDIAN << objectName() << pindian_struct->from_card->getEffectiveId()
		<< target->objectName() << pindian_struct->to_card->getEffectiveId() << pindian_struct->success << reason;
    room->doBroadcastNotify(S_COMMAND_LOG_EVENT, arg);

    data = QVariant::fromValue(pindian_struct);
    thread->trigger(Pindian, room, this, data);

    moves.clear();
    if (room->getCardPlace(pindian_struct->from_card->getEffectiveId()) == Player::PlaceTable) {
        CardsMoveStruct move1;
        move1.card_ids << pindian_struct->from_card->getEffectiveId();
        move1.from = pindian_struct->from;
        move1.to = NULL;
        move1.to_place = Player::DiscardPile;
        move1.reason = CardMoveReason(CardMoveReason::S_REASON_PINDIAN, pindian_struct->from->objectName(),
            pindian_struct->to->objectName(), reason, "");
        moves.append(move1);
    }

    if (room->getCardPlace(pindian_struct->to_card->getEffectiveId()) == Player::PlaceTable) {
        if (pindian_struct->to_card->getEffectiveId() != pindian_struct->from_card->getEffectiveId()) {
            CardsMoveStruct move2;
            move2.card_ids << pindian_struct->to_card->getEffectiveId();
            move2.from = pindian_struct->to;
            move2.to = NULL;
            move2.to_place = Player::DiscardPile;
            move2.reason = CardMoveReason(CardMoveReason::S_REASON_PINDIAN, pindian_struct->to->objectName(),
				reason, "");
            moves.append(move2);
        }
    }
    if (!moves.isEmpty())
        room->moveCardsAtomic(moves, true);

    QVariant decisionData = QString("pindian:%1:%2:%3:%4:%5").arg(reason).arg(objectName()).arg(pindian_struct->from_card->getEffectiveId())
		.arg(target->objectName()).arg(pindian_struct->to_card->getEffectiveId());
    thread->trigger(ChoiceMade, room, this, decisionData);

    return pindian_struct;
}

void ServerPlayer::turnOver()
{
    if (room->getThread()->trigger(TurnOver, room, this)) return;
    setFaceUp(!faceUp());
    room->broadcastProperty(this, "faceup");

    LogMessage log;
    log.type = "#TurnOver";
    log.from = this;
    log.arg = faceUp() ? "face_up" : "face_down";
    room->sendLog(log);

    room->getThread()->trigger(TurnedOver, room, this);
}

bool ServerPlayer::changePhase(Player::Phase from, Player::Phase to)
{
    RoomThread *thread = room->getThread();
    setPhase(PhaseNone);

    PhaseChangeStruct phase_change;
    phase_change.from = from;
    phase_change.to = to;
    QVariant data = QVariant::fromValue(phase_change);

    bool skip = thread->trigger(EventPhaseChanging, room, this, data);
    if (skip && to != NotActive) {
        setPhase(from);
        return true;
    }

    setPhase(to);
    room->broadcastProperty(this, "phase");

    if (!phases.isEmpty()) phases.removeFirst();
	skip = thread->trigger(EventPhaseStart, room, this);
	if (getPhase() == NotActive) return false;
	if (!skip) thread->trigger(EventPhaseProceeding, room, this);
	thread->trigger(EventPhaseEnd, room, this);
    return false;
}

void ServerPlayer::play(QList<Player::Phase> set_phases)
{
    static QList<Player::Phase> all_phases;
	if(all_phases.isEmpty()) all_phases << RoundStart << Start << Judge << Draw << Play << Discard << Finish;
    if (set_phases.isEmpty()) {
        if(getMark("@extra_turn")>0){
			foreach (QVariant l, tag["extraTurnPhases"].toList())
				set_phases << Player::Phase(l.toInt());
		}else
			set_phases = all_phases;
        QVariant turn = room->getTag("Global_AllTurnsNum").toInt() + 1;
        room->setTag("Global_AllTurnsNum", turn);
    }
	if (!set_phases.contains(NotActive))
        set_phases << NotActive;

	room->setPlayerFlag(this,"CurrentPlayer");

    static QStringList phase_names;
	if(phase_names.isEmpty()) phase_names << "roundstart" << "start" << "judge" << "draw" << "play" << "discard" << "finish";
    foreach (Player::Phase pha, set_phases) {
        int n = all_phases.indexOf(pha);
        if (n>=0&&getMark("LostPlayerPhase_"+phase_names.at(n))>0)
            set_phases.removeOne(pha);
    }
    phases = set_phases;
    _m_phases_state.clear();
    for (int i = 0; i < phases.length(); i++) {
        PhaseStruct _phase;
        _phase.phase = phases[i];
        _m_phases_state << _phase;
    }

    PhaseChangeStruct phase_change;
    RoomThread *thread = room->getThread();
    for (int i = 0; i < _m_phases_state.length(); i++) {
        if (isDead()) {
            changePhase(getPhase(), NotActive);
            break;
        }

        _m_phases_index = i;
        phase_change.from = getPhase();
        phase_change.to = phases[i];

        setPhase(PhaseNone);
        QVariant data = QVariant::fromValue(phase_change);
        bool skip = thread->trigger(EventPhaseChanging, room, this, data);
        _m_phases_state[i].phase = phases[i] = data.value<PhaseChangeStruct>().to;

        setPhase(phases[i]);
        room->broadcastProperty(this, "phase");
		if(phases[i] == NotActive){
			thread->trigger(EventPhaseStart, room, this);
			break;
		}else{
			if (skip || _m_phases_state[i].skipped != 0) {
				data = QVariant::fromValue(_m_phases_state[i].skipped < 0);
				if (!thread->trigger(EventPhaseSkipping, room, this, data)) {
					thread->trigger(EventPhaseSkipped, room, this);
					//Sanguosha->playSystemAudioEffect("skip");
					continue;
				}
			}
			skip = thread->trigger(EventPhaseStart, room, this);
			if (!skip) thread->trigger(EventPhaseProceeding, room, this);
			thread->trigger(EventPhaseEnd, room, this);
		}

        /*if (phases[i] != NotActive && (skip || _m_phases_state[i].skipped != 0)) {
            data = QVariant::fromValue(_m_phases_state[i].skipped < 0);
            if (!thread->trigger(EventPhaseSkipping, room, this, data)) {
                thread->trigger(EventPhaseSkipped, room, this);
                continue;
            }
        }
		skip = thread->trigger(EventPhaseStart, room, this);
		if (getPhase() == NotActive) break;
        if (!skip) thread->trigger(EventPhaseProceeding, room, this);
        thread->trigger(EventPhaseEnd, room, this);*/
    }
}

QList<Player::Phase> &ServerPlayer::getPhases()
{
    return phases;
}

void ServerPlayer::skip(Player::Phase phase, bool isCost)
{
    for (int i = _m_phases_index; i < _m_phases_state.size(); i++) {
        if (_m_phases_state[i].phase == phase) {
            if (_m_phases_state[i].skipped != 0) {
                if (isCost && _m_phases_state[i].skipped == 1)
                    _m_phases_state[i].skipped = -1;
                return;
            }
            _m_phases_state[i].skipped = (isCost ? -1 : 1);
            break;
        }
    }

    static QStringList phase_strings;
    if (phase_strings.isEmpty())
        phase_strings << "round_start" << "start" << "judge" << "draw" << "play" << "discard" << "finish" << "not_active";
    int index = static_cast<int>(phase);

    LogMessage log;
    log.type = "#SkipPhase";
    log.from = this;
    log.arg = phase_strings.at(index);
    room->sendLog(log);
}

void ServerPlayer::insertPhase(Player::Phase phase)
{
    PhaseStruct _phase;
    _phase.phase = phase;
    phases.insert(_m_phases_index, phase);
    _m_phases_state.insert(_m_phases_index, _phase);
}

bool ServerPlayer::isSkipped(Player::Phase phase)
{
    for (int i = _m_phases_index; i < _m_phases_state.size(); i++) {
        if (_m_phases_state[i].phase == phase)
            return (_m_phases_state[i].skipped != 0);
    }
    return false;
}

void ServerPlayer::gainMark(const QString &mark, int n)
{
    if (n == 0) return;
    int value = getMark(mark) + n;

    LogMessage log;
    log.type = "#GetMark";
    log.from = this;
    log.arg = mark;
    if (mark.startsWith("&"))
        log.arg = log.arg.mid(1);
	if (log.arg.contains("+"))
		log.arg = log.arg.split("+").first();
    log.arg2 = QString::number(n);

    room->sendLog(log);
    room->setPlayerMark(this, mark, value);
}

void ServerPlayer::loseMark(const QString &mark, int n)
{
    if (n == 0 || getMark(mark) == 0) return;
    int value = getMark(mark) - n;
    if (value < 0) {
        value = 0;
        n = getMark(mark);
    }

    QString new_mark = mark;
    if (mark.startsWith("&"))
        new_mark = new_mark.mid(1);
	if (new_mark.contains("+"))
		new_mark = new_mark.split("+").at(0);

    LogMessage log;
    log.type = "#LoseMark";
    log.from = this;
    log.arg = new_mark;
    log.arg2 = QString::number(n);

    room->sendLog(log);
    room->setPlayerMark(this, mark, value);
}

void ServerPlayer::loseAllMarks(const QString &mark_name)
{
    loseMark(mark_name, getMark(mark_name));
}

void ServerPlayer::gainHujia(int n, int max_num)
{
    if (n <= 0) return;

    int num = n, hujia = getHujia();
    if (max_num > 0) {
        if (hujia >= max_num) return;
        if (hujia + n > max_num)
            num = max_num - hujia;
    }

    QVariant data = num;
    RoomThread *thread = room->getThread();
    if (thread->trigger(GainHujia, room, this, data)) return;

    num = data.toInt();
    if (num <= 0) return;

    int value = getHujia() + num;

    LogMessage log;
    log.type = "#GetHujia";
    log.from = this;
    log.arg = QString::number(num);

    room->sendLog(log);
    room->setPlayerMark(this, "@HuJia", value);

    thread->trigger(GainedHujia, room, this, data);
}

void ServerPlayer::loseHujia(int n)
{
    if (n<1||getHujia()<1) return;

    QVariant data = n;
    RoomThread *thread = room->getThread();
    if (thread->trigger(LoseHujia, room, this, data)) return;

    int num = data.toInt();
    if (num <= 0) return;

    int value = getHujia() - num;
    if (value < 0) {
        value = 0;
        num = getHujia();
    }

    LogMessage log;
    log.type = "#LoseHuJia";
    log.from = this;
    log.arg = QString::number(num);

    room->sendLog(log);
    room->setPlayerMark(this, "@HuJia", value);

    thread->trigger(LostHujia, room, this, data);
}

void ServerPlayer::loseAllHujias()
{
    loseHujia(getHujia());
}

void ServerPlayer::addSkill(const QString &skill_name)
{
    if(room->getMode() == "03_1v2"){
		const Skill *skill = Sanguosha->getMainSkill(skill_name);
		if (!skill) skill = Sanguosha->getSkill(skill_name);
		if (skill && skill->isLordSkill()) return;
	}

    Player::addSkill(skill_name);
    JsonArray args;
    args << (int)QSanProtocol::S_GAME_EVENT_ADD_SKILL << objectName() << skill_name;
    room->doBroadcastNotify(QSanProtocol::S_COMMAND_LOG_EVENT, args);
}

void ServerPlayer::loseSkill(const QString &skill_name)
{
    Player::loseSkill(skill_name);
    JsonArray args;
    args << (int)QSanProtocol::S_GAME_EVENT_LOSE_SKILL << objectName() << skill_name;
    room->doBroadcastNotify(QSanProtocol::S_COMMAND_LOG_EVENT, args);
}

void ServerPlayer::setGender(General::Gender gender)
{
    if (gender == getGender())
        return;
    Player::setGender(gender);
    JsonArray args;
    args << (int)QSanProtocol::S_GAME_EVENT_CHANGE_GENDER << objectName() << (int)gender;
    room->doBroadcastNotify(QSanProtocol::S_COMMAND_LOG_EVENT, args);
}

bool ServerPlayer::isOnline() const
{
    return getState() == "online";
}

void ServerPlayer::setAI(AI *ai)
{
    this->ai = ai;
}

AI *ServerPlayer::getAI() const
{
    if (getState() == "online")
        return NULL;
    else if (getState() == "trust" && !Config.EnableCheat)
        return trust_ai;
    return ai;
}

AI *ServerPlayer::getSmartAI() const
{
    return ai;
}

void ServerPlayer::addVictim(ServerPlayer *victim)
{
    victims.append(victim);
}

QList<ServerPlayer *> ServerPlayer::getVictims() const
{
    return victims;
}

void ServerPlayer::setNext(ServerPlayer *next)
{
    this->next = next;
}

ServerPlayer *ServerPlayer::getNext() const
{
    return next;
}

ServerPlayer *ServerPlayer::getNextAlive(int n) const
{
    bool hasAlive = (room->getAlivePlayers().length() > 0);
    ServerPlayer *next = const_cast<ServerPlayer *>(this);
    if (!hasAlive) return next;
    for (int i = 0; i < n; i++) {
        do next = next->next; while (next->isDead());
    }
    return next;
}

int ServerPlayer::getGeneralMaxHp() const
{
    int max_hp = 0;

    if (getGeneral2() == NULL)
        max_hp = getGeneral()->getMaxHp();
    else {
        int first = getGeneral()->getMaxHp();
        int second = getGeneral2()->getMaxHp();

        int plan = Config.MaxHpScheme;
        if (Config.GameMode.contains("_mini_") || Config.GameMode == "custom_scenario") plan = 1;

        switch (plan) {
        case 3: max_hp = (first + second) / 2; break;
        case 2: max_hp = qMax(first, second); break;
        case 1: max_hp = qMin(first, second); break;
        default:
            max_hp = first + second - Config.Scheme0Subtraction; break;
        }

        max_hp = qMax(max_hp, 1);
    }

    if (room->hasWelfare(this))
        max_hp++;

    return max_hp;
}

int ServerPlayer::getGeneralStartHp() const
{
    int start_hp = 0;

    if (getGeneral2() == NULL)
        start_hp = getGeneral()->getStartHp();
    else {
        int first = getGeneral()->getStartHp();
        int second = getGeneral2()->getStartHp();

        int plan = Config.MaxHpScheme;
        if (Config.GameMode.contains("_mini_") || Config.GameMode == "custom_scenario") plan = 1;

        switch (plan) {
        case 3: start_hp = (first + second) / 2; break;
        case 2: start_hp = qMax(first, second); break;
        case 1: start_hp = qMin(first, second); break;
        default:
            start_hp = first + second - Config.Scheme0Subtraction; break;
        }

        start_hp = qMax(start_hp, 1);
    }

    if (room->hasWelfare(this))
        start_hp++;

    return start_hp;
}

int ServerPlayer::getGeneralStartHujia() const
{
    int start_hujia = getGeneral()->getStartHujia();
    if (getGeneral2())
        start_hujia += getGeneral2()->getStartHujia();
    return start_hujia;
}

QString ServerPlayer::getGameMode() const
{
    return room->getMode();
}

QString ServerPlayer::getIp() const
{
    if (socket)
        return socket->peerAddress();
    return QString();
}

void ServerPlayer::introduceTo(ServerPlayer *player)
{
    JsonArray introduce_str;
    //QString screen_name = QString("[%1]%2").arg(getSeat()).arg(screenName());
	//screen_name = screen_name.toUtf8().toBase64();
    QString screen_name = screenName().toUtf8().toBase64();
    introduce_str << objectName() << screen_name << property("avatar").toString();

    if (player)
        room->doNotify(player, S_COMMAND_ADD_PLAYER, introduce_str);
    else {
        QList<ServerPlayer *> players = room->getPlayers();
        players.removeOne(this);
        room->doBroadcastNotify(players, S_COMMAND_ADD_PLAYER, introduce_str);
    }
}

void ServerPlayer::marshal(ServerPlayer *player) const
{
    room->notifyProperty(player, this, "maxhp");
    room->notifyProperty(player, this, "hp");
    room->notifyProperty(player, this, "gender");
    room->notifyProperty(player, this, "player_seat");

    if (getKingdom() != getGeneral()->getKingdom())
        room->notifyProperty(player, this, "kingdom");

    if (isAlive()) {
        room->notifyProperty(player, this, "seat");
        if (getPhase() != Player::NotActive)
            room->notifyProperty(player, this, "phase");
    } else {
        room->notifyProperty(player, this, "alive");
        room->notifyProperty(player, this, "role");
        room->doNotify(player, S_COMMAND_KILL_PLAYER, objectName());
    }

    if (!faceUp())
        room->notifyProperty(player, this, "faceup");

    if (isChained())
        room->notifyProperty(player, this, "chained");

    QList<CardsMoveStruct> moves;

    QList<int> ids = handCards();
	if (ids.length()>0) {
        CardsMoveStruct move;
        foreach (int id, ids) {
            move.card_ids << id;
            if (player == this) {
				move.to = player;
                WrappedCard *wrapped = qobject_cast<WrappedCard *>(Sanguosha->getCard(id));
                if (wrapped&&wrapped->isModified())
                    room->notifyUpdateCard(player, id, wrapped);
            }
        }
        move.from_place = DrawPile;
        move.to_player_name = objectName();
        move.to_place = PlaceHand;
        moves << move;
    }

    ids = getEquipsId();
	if (ids.length()>0) {
        CardsMoveStruct move;
        foreach (int id, ids) {
            move.card_ids << id;
            WrappedCard *wrapped = qobject_cast<WrappedCard *>(Sanguosha->getCard(id));
            if (wrapped&&wrapped->isModified())
                room->notifyUpdateCard(player, id, wrapped);
        }
        move.from_place = DrawPile;
        move.to_player_name = objectName();
        move.to_place = PlaceEquip;
        moves << move;
    }

    ids = getJudgingAreaID();
	if (ids.length()>0) {
        CardsMoveStruct move;
		move.card_ids = ids;
        move.from_place = DrawPile;
        move.to_player_name = objectName();
        move.to_place = PlaceDelayedTrick;
        moves << move;
    }

    QList<ServerPlayer*> players;
    players << player;

    if (moves.length()>0) {
        room->notifyMoveCards(true, moves, false, players);
        room->notifyMoveCards(false, moves, false, players);
    }

    if (getPileNames().length()>0) {
        CardsMoveStruct move;
        move.from_place = DrawPile;
        move.to_player_name = objectName();
        move.to_place = PlaceSpecial;
        foreach (QString pile, piles.keys()) {
            move.card_ids.clear();
            move.card_ids.append(piles[pile]);
            move.to_pile_name = pile;
            QList<CardsMoveStruct> moves2;
            moves2 << move;
            bool open = pileOpen(pile, player->objectName());
            room->notifyMoveCards(true, moves2, open, players);
            room->notifyMoveCards(false, moves2, open, players);
        }
    }

    foreach (QString mark_name, marks.keys()) {
        if (mark_name.startsWith("@") || mark_name.startsWith("&")) {
            int value = getMark(mark_name);
            if (value > 0) {
                JsonArray arg;
                arg << objectName() << mark_name << value;
                room->doNotify(player, S_COMMAND_SET_MARK, arg);
            }
        }
    }

    foreach (const Skill *skill, getVisibleSkillList(true)) {
        JsonArray args1;
        args1 << S_GAME_EVENT_ACQUIRE_SKILL << objectName() << skill->objectName();
        room->doNotify(player, S_COMMAND_LOG_EVENT, args1);
    }

    foreach(QString flag, flags)
        room->notifyProperty(player, this, "flags", flag);

    foreach (QString item, history.keys()) {
        int value = history.value(item);
        if (value > 0) {
            JsonArray arg;
            arg << item << value;
            room->doNotify(player, S_COMMAND_ADD_HISTORY, arg);
        }
    }

    if (hasShownRole())
        room->notifyProperty(player, this, "role");
}

void ServerPlayer::addToPile(const QString &pile_name, const Card *card, bool open, QList<ServerPlayer *> open_players)
{
    QList<int> card_ids;
    if (card->isVirtualCard())
        card_ids = card->getSubcards();
    else card_ids << card->getId();
    return addToPile(pile_name, card_ids, open, open_players);
}

void ServerPlayer::addToPile(const QString &pile_name, int card_id, bool open, QList<ServerPlayer *> open_players)
{
    QList<int> card_ids;
    card_ids << card_id;
    return addToPile(pile_name, card_ids, open, open_players);
}

void ServerPlayer::addToPile(const QString &pile_name, QList<int> card_ids, bool open, QList<ServerPlayer *> open_players)
{
    return addToPile(pile_name, card_ids, open, open_players, CardMoveReason());
}

void ServerPlayer::addToPile(const QString &pile_name, QList<int> card_ids,
    bool open, QList<ServerPlayer *> open_players, CardMoveReason reason)
{
    if(card_ids.isEmpty()) return;
	if (open) open_players = room->getAlivePlayers();
    else{
		setPileOpen(pile_name, ".");
        if (open_players.isEmpty()) {
			foreach (int id, card_ids) {
                ServerPlayer *owner = room->getCardOwner(id);
                if (owner && !open_players.contains(owner))
                    open_players << owner;
            }
        }
	}
    foreach(ServerPlayer *p, open_players)
        setPileOpen(pile_name, p->objectName());
    piles[pile_name].append(card_ids);

    CardsMoveStruct move;
    move.card_ids = card_ids;
    move.to = this;
    move.to_place = Player::PlaceSpecial;
    move.reason = reason;
	move.to_pile_name = pile_name;
    room->moveCardsAtomic(move, open);
}

void ServerPlayer::addToRenPile(const Card *card, const QString &skill_name)
{
    QList<int> card_ids;
    if (card->isVirtualCard())
        card_ids = card->getSubcards();
    else card_ids << card->getId();
    return addToRenPile(card_ids, skill_name);
}

void ServerPlayer::addToRenPile(int card_id, const QString &skill_name)
{
    QList<int> card_ids;
    card_ids << card_id;
    return addToRenPile(card_ids, skill_name);
}

void ServerPlayer::addToRenPile(QList<int> card_ids, const QString &skill_name)
{
    if(card_ids.isEmpty()) return;

    QVariantList ren = room->getTag("ren_pile").toList();
	CardsMoveStruct move1;
    move1.to = NULL;
    move1.to_place = Player::DiscardPile;
    move1.reason = CardMoveReason(CardMoveReason::S_REASON_RULEDISCARD, objectName(),skill_name,"removeRenPile");
	move1.from_pile_name = "ren_pile";
    foreach (int id, card_ids) {
		if(ren.length()>=6)
			move1.card_ids << ren.takeFirst().toInt();
		ren << id;
	}
	//room->setTag("ren_pile",ren);
	CardsMoveStruct move2;
    move2.card_ids = card_ids;
    move2.to = NULL;
    move2.to_place = Player::PlaceTable;
    move2.reason = CardMoveReason(CardMoveReason::S_REASON_RECYCLE, objectName(),skill_name,"addRenPile");
	move2.to_pile_name = "ren_pile";
	QList<CardsMoveStruct> moves;
	moves << move1;
	moves << move2;
    room->moveCardsAtomic(moves, true);
}

void ServerPlayer::exchangeFreelyFromPrivatePile(const QString &skill_name, const QString &pile_name, int upperlimit, bool include_equip)
{
    QList<int> pile = getPile(pile_name);
    if (pile.isEmpty()) return;

    QString tempMovingFlag = QString("%1_InTempMoving").arg(skill_name);
    room->setPlayerFlag(this, tempMovingFlag);

    int ai_delay = Config.AIDelay;
    Config.AIDelay = 0;

    QList<int> will_to_pile, will_to_handcard;
    while (!pile.isEmpty()) {
        room->fillAG(pile, this);
        int card_id = room->askForAG(this, pile, true, skill_name);
        room->clearAG(this);
        if (card_id == -1) break;

        pile.removeOne(card_id);
        will_to_handcard << card_id;
        if (pile.length() >= upperlimit) break;

        CardMoveReason reason(CardMoveReason::S_REASON_EXCHANGE_FROM_PILE, objectName());
        room->obtainCard(this, Sanguosha->getCard(card_id), reason, false);
    }

    Config.AIDelay = ai_delay;

    int n = will_to_handcard.length();
    if (n == 0) return;
    const Card *exchange_card = room->askForExchange(this, skill_name, n, n, include_equip);
    will_to_pile = exchange_card->getSubcards();

    QList<int> will_to_handcard_x = will_to_handcard, will_to_pile_x = will_to_pile;
    QList<int> duplicate;
    foreach (int id, will_to_pile) {
        if (will_to_handcard_x.contains(id)) {
            duplicate << id;
            will_to_pile_x.removeOne(id);
            will_to_handcard_x.removeOne(id);
            n--;
        }
    }

    if (n == 0) {
        addToPile(pile_name, will_to_pile, false);
        room->setPlayerFlag(this, "-" + tempMovingFlag);
        return;
    }

    LogMessage log;
    log.type = "#QixingExchange";
    log.from = this;
    log.arg = QString::number(n);
    log.arg2 = skill_name;
    room->sendLog(log);

    addToPile(pile_name, duplicate, false);
    room->setPlayerFlag(this, "-" + tempMovingFlag);
    addToPile(pile_name, will_to_pile_x, false);

    room->setPlayerFlag(this, tempMovingFlag);
    addToPile(pile_name, will_to_handcard_x, false);
    room->setPlayerFlag(this, "-" + tempMovingFlag);

    DummyCard *dummy = new DummyCard(will_to_handcard_x);
    CardMoveReason reason(CardMoveReason::S_REASON_EXCHANGE_FROM_PILE, objectName());
    room->obtainCard(this, dummy, reason, false);
    delete dummy;
}

void ServerPlayer::gainAnExtraTurn(QList<Player::Phase> phases)
{
    ServerPlayer *current = room->getCurrent();
    try {
        room->setCurrent(this);
		if(phases.isEmpty()) phases << RoundStart << Start << Judge << Draw << Play << Discard << Finish;
		QVariantList Qphases;
		foreach (Player::Phase p, phases)
			Qphases << static_cast<int>(p);
		tag["extraTurnPhases"] = Qphases;
        room->setTag("Global_ExtraTurn" + objectName(), true);
        room->getThread()->trigger(TurnStart, room, this);
        room->removeTag("Global_ExtraTurn" + objectName());
        room->setCurrent(current);
    }catch (TriggerEvent triggerEvent) {
        if (triggerEvent == TurnBroken) {
            if (getPhase() != Player::NotActive) {
				QString gameRule = "game_rule";
                if (room->getMode() == "04_1v3") gameRule = "hulaopass_mode";
                const GameRule *game_rule = qobject_cast<const GameRule *>(Sanguosha->getSkill(gameRule));
                if (game_rule) game_rule->trigger(EventPhaseEnd, room, this);
                changePhase(getPhase(), Player::NotActive);
            }
            room->setCurrent(current);
        }
        throw triggerEvent;
    }
}

void ServerPlayer::copyFrom(ServerPlayer *sp)
{
    ServerPlayer *b = this;
    ServerPlayer *a = sp;

    //b->handcards = QList<const Card *>(a->handcards);
    b->phases = QList<ServerPlayer::Phase>(a->phases);
    b->selected = QStringList(a->selected);

    Player *c = b;
    c->copyFrom(a);
}

bool ServerPlayer::CompareByActionOrder(ServerPlayer *a, ServerPlayer *b)
{
    Room *room = a->getRoom();
    return room->getFront(a, b) == a;
}

void ServerPlayer::throwEquipArea(int i)
{
    QList<int> list;
	list << i;
	throwEquipArea(list);
}

void ServerPlayer::throwEquipArea(QList<int> list)
{
    QVariantList newlist;
    DummyCard *card = new DummyCard;
	static QStringList areas;
	if(areas.isEmpty())
		areas << "weapon_area" << "armor_area" << "defensive_horse_area" << "offensive_horse_area" << "treasure_area";
    foreach (int i, list) {
        if (i<0||i>4) continue;
		if (hasEquipArea(i)) {
            setEquipArea(i, false);
			room->broadcastProperty(this, areas.at(i).toStdString().c_str());
			newlist << i;

            LogMessage log;
            log.type = "#ThrowArea";
            log.from = this;
            log.arg = areas.at(i);
            room->sendLog(log);
            if (getEquip(i)) card->addSubcard(getEquip(i));
            //room->setPlayerMark(this, "@Equip" + QString::number(i) + "lose", 1);
        }
    }
    if (card->subcardsLength() > 0){
		CardMoveReason reason(CardMoveReason::S_REASON_THROW, objectName());
		room->throwCard(card, reason, NULL);
		room->broadcastProperty(this, "weapon_area");
	}
    delete card;
    if (newlist.isEmpty()) return;
    QVariant data = newlist;
    room->getThread()->trigger(ThrowEquipArea, room, this, data);
}

void ServerPlayer::throwEquipArea()
{
    QVariantList list;
	static QStringList areas;
	if(areas.isEmpty())
		areas << "weapon_area" << "armor_area" << "defensive_horse_area" << "offensive_horse_area" << "treasure_area";
    for (int i = 0; i < 5; i++) {
		for (int n = 0; n < getEquipArea(i); n++) {
            setEquipArea(i, false);
			room->broadcastProperty(this, areas.at(i).toStdString().c_str());
			//room->setPlayerMark(this, "@Equip"+QString::number(i)+"lose", 0);
            list << i;
        }
    }
    //room->setPlayerMark(this, "@Equip5lose", 1);
    if (!list.isEmpty()) {
        LogMessage log;
        log.type = "#ThrowArea";
        log.from = this;
        log.arg = "equip_area";
        room->sendLog(log);
    }
    DummyCard *card = new DummyCard(getEquipsId());
    if (card->subcardsLength() > 0){
		CardMoveReason reason(CardMoveReason::S_REASON_THROW, objectName());
		room->throwCard(card, reason, NULL);
		room->broadcastProperty(this, "weapon_area");
	}
    delete card;
    if (!list.isEmpty()) {
        QVariant data = list;
        room->getThread()->trigger(ThrowEquipArea, room, this, data);
    }
}

void ServerPlayer::obtainEquipArea(int i)
{
    QList<int> list;
	list << i;
	obtainEquipArea(list);
}

void ServerPlayer::obtainEquipArea(QList<int> list)
{
	static QStringList areas;
	if(areas.isEmpty())
		areas << "weapon_area" << "armor_area" << "defensive_horse_area" << "offensive_horse_area" << "treasure_area";
    QVariantList newlist;
    foreach (int i, list) {
        if (i<0||i>4) continue;
        if (!hasEquipArea(i)) {
            setEquipArea(i, true);
            newlist << i;
			room->broadcastProperty(this, areas.at(i).toStdString().c_str());

            LogMessage log;
            log.type = "#ObtainArea";
            log.from = this;
            log.arg = areas.at(i);
            room->sendLog(log);
			//room->setPlayerMark(this, "@Equip" + QString::number(i) + "lose", 0);
        }
    }
    if (newlist.isEmpty()) return;
    /*room->setPlayerMark(this, "@Equip5lose", 0);
    for (int m = 0; m < 5; m++) {
        if (!hasEquipArea(m))
            room->setPlayerMark(this, "@Equip" + QString::number(m) + "lose", 1);
    }*/
    QVariant data = newlist;
    room->getThread()->trigger(ObtainEquipArea, room, this, data);
}

void ServerPlayer::obtainEquipArea()
{
    QVariantList list;
	static QStringList areas;
	if(areas.isEmpty())
		areas << "weapon_area" << "armor_area" << "defensive_horse_area" << "offensive_horse_area" << "treasure_area";
    for (int i = 0; i < 5; i++) {
        if (!hasEquipArea(i)) {
            setEquipArea(i, true);
			room->broadcastProperty(this, areas.at(i).toStdString().c_str());
			//room->setPlayerMark(this, "@Equip"+QString::number(i)+"lose", 0);
            list << i;
        }
    }
    //room->setPlayerMark(this, "@Equip5lose", 0);
    if (!list.isEmpty()) {
        LogMessage log;
        log.type = "#ObtainArea";
        log.from = this;
        log.arg = "equip_area";
        room->sendLog(log);
        QVariant data = list;
        room->getThread()->trigger(ObtainEquipArea, room, this, data);
    }
}

void ServerPlayer::throwJudgeArea()
{
    if (hasJudgeArea()) {
        setJudgeArea(false);
        room->broadcastProperty(this, "hasjudgearea");

        LogMessage log;
        log.type = "#ThrowArea";
        log.from = this;
        log.arg = "judge_area";
        room->sendLog(log);

        DummyCard *card = new DummyCard(getJudgingAreaID());
        if (card->subcardsLength() > 0) {
            CardMoveReason reason(CardMoveReason::S_REASON_THROW, objectName());
            room->throwCard(card, reason, NULL);
        }
        delete card;
		//room->setPlayerMark(this, "@Judgelose", 1);
        room->getThread()->trigger(ThrowJudgeArea, room, this);
    }
}

void ServerPlayer::obtainJudgeArea()
{
    if (!hasJudgeArea()) {
        setJudgeArea(true);
        room->broadcastProperty(this, "hasjudgearea");
        LogMessage log;
        log.type = "#ObtainArea";
        log.from = this;
        log.arg = "judge_area";
        room->sendLog(log);
		//room->setPlayerMark(this, "@Judgelose", 0);
        room->getThread()->trigger(ObtainJudgeArea, room, this);
    }
}

ServerPlayer *ServerPlayer::getSaver() const
{
    QStringList list = property("MyDyingSaver").toStringList();
    if (list.isEmpty()) return NULL;
    foreach (ServerPlayer *p, room->getAlivePlayers()) {
        if (p->objectName() == list.first())
            return p;
    }
    return NULL;
}

bool ServerPlayer::isLowestHpPlayer(bool only)
{
    int hp = getHp();
    foreach (ServerPlayer *p, room->getAlivePlayers()) {
        if (p->getHp() < hp || (only && p->getHp() <= hp))
            return false;
    }
    return true;
}

void ServerPlayer::ViewAsEquip(const QString &equip_name, bool can_duplication)
{
    if (equip_name.isEmpty()) return;
    QStringList equips = property("View_As_Equips_List").toString().split("+");
    if (!can_duplication && equips.contains(equip_name)) return;
    equips << equip_name;
    room->setPlayerProperty(this, "View_As_Equips_List", equips.join("+"));
	const ViewAsSkill *vsSkill = Sanguosha->getViewAsSkill(equip_name);
	if (vsSkill) room->attachSkillToPlayer(this,equip_name);
	//else room->acquireSkill(this,equip_name,true,true,false);
}

void ServerPlayer::removeViewAsEquip(const QString &equip_name, bool all_duplication)
{
    if (equip_name.length()<2)
        room->setPlayerProperty(this, "View_As_Equips_List", QString());
    else{
		QStringList equips = property("View_As_Equips_List").toString().split("+");
		if (!equips.contains(equip_name)) return;
		if (all_duplication) equips.removeAll(equip_name);
		else equips.removeOne(equip_name);
		room->setPlayerProperty(this, "View_As_Equips_List", equips.join("+"));
		if (!equips.contains(equip_name)){
			const ViewAsSkill *vsSkill = Sanguosha->getViewAsSkill(equip_name);
			if (vsSkill) room->detachSkillFromPlayer(this,equip_name,true,true);
		}
	}
}

bool ServerPlayer::canUse(const Card *card, QList<ServerPlayer *> players, bool player_must_be_target)
{
    if(isCardLimited(card,Card::MethodUse)) return false;
    if(players.isEmpty()) players = room->getAlivePlayers();
    foreach (ServerPlayer *p, players) {
		if((player_must_be_target||p==this)&&!card->isAvailable(this))
			continue;
		int maxVotes = 0;
		if (card->targetFilter(QList<const Player *>(),p,this,maxVotes)||maxVotes>0)
			return true;
		else if(card->isKindOf("Slash")&&canSlash(p, card))
			return true;
    }
    return false;
}

bool ServerPlayer::canUse(const Card *card, ServerPlayer *player, bool player_must_be_target)
{
    if (player==NULL) return canUse(card);
    return canUse(card, QList<ServerPlayer *>() << player, player_must_be_target);
}

void ServerPlayer::endPlayPhase(bool sendLog)
{
    if (getPhase() != Player::Play || isDead()) return;
    if (hasFlag("Global_PlayPhaseTerminated")) return;
    if (sendLog) {
        LogMessage log;
        log.type = "#EndPlayPhase";
        log.from = this;
        log.arg = "play";
        room->sendLog(log);
    }
    room->setPlayerFlag(this, "Global_PlayPhaseTerminated");
}

void ServerPlayer::breakYinniState()
{
    QString generalname = property("yinni_general").toString();
    QString general2name = property("yinni_general2").toString();
    if (generalname.isEmpty() && general2name.isEmpty()) return;
    room->setPlayerProperty(this, "yinni_general", QString());
    room->setPlayerProperty(this, "yinni_general2", QString());

    if (getGeneralName() != "yinni_hide" && getGeneral2Name() != "yinni_hide") return;

    QStringList name;
    if (getGeneral()) {
        if (getGeneralName() == "yinni_hide")
            generalname = generalname.isEmpty() ? getGeneralName() : generalname;
        else
            generalname = getGeneralName();
        //name << Sanguosha->translate(generalname);
        name << generalname;
    }
    if (getGeneral2()) {
        if (getGeneral2Name() == "yinni_hide")
            general2name = general2name.isEmpty() ? getGeneral2Name() : general2name;
        else
            general2name = getGeneral2Name();
        //name << Sanguosha->translate(general2name);
        name << general2name;
    }
    if (!name.isEmpty()) {  //这么处理可能会有一些bug，再说吧。。。
        LogMessage log;

        log.from = this;
        //log.arg = name.join("/");  双将时发送的log是???/???
        if (getGeneral2()) {
            log.type = "#BreakYinniState2";
            log.arg = name.first();
            log.arg2 = name.last();
        } else {
            log.type = "#BreakYinniState";
            log.arg = generalname;
        }
        room->sendLog(log);

        if (!generalname.isEmpty() && generalname != getGeneralName())
            room->changeHero(this, generalname, false, false, false, false);
        if (!general2name.isEmpty() && general2name != getGeneral2Name())
            room->changeHero(this, general2name, false, false, true, false);

        Player::setMaxHp(getGeneralMaxHp());
        Player::setHp(getGeneralStartHp());
        room->broadcastProperty(this, "maxhp");
        room->broadcastProperty(this, "hp");

        room->getThread()->trigger(Appear, room, this);
    }
}

void ServerPlayer::enterYinniState(int type)
{
    if (type > 0) {  //只变主将
        room->setPlayerProperty(this, "yinni_general", getGeneralName());
        QString kingdom = getKingdom();
        room->setPlayerProperty(this, "yinni_general_kingdom", kingdom);
        room->changeHero(this, "yinni_hide", false, false, false, false);
        //room->setPlayerProperty(this, "kingdom", kingdom); 写在changeHero里了
    } else if (type == 0) {  //主将、副将都变
        room->setPlayerProperty(this, "yinni_general", getGeneralName());
        QString kingdom = getKingdom();
        room->setPlayerProperty(this, "yinni_general_kingdom", kingdom);
        room->changeHero(this, "yinni_hide", true, false, false, false);
        if (getGeneral2()) {
            room->setPlayerProperty(this, "yinni_general2", getGeneral2Name());
            room->changeHero(this, "yinni_hide", true, false, true, false);
        }
    } else {  //只变副将
        if (!getGeneral2()) return;
        room->setPlayerProperty(this, "yinni_general2", getGeneral2Name());
        room->changeHero(this, "yinni_hide", false, false, true, false);
    }
}

int ServerPlayer::getDerivativeCard(const QString &card_name, Player::Place place, bool visible) const
{
	if (card_name.isEmpty()) return -1;
	foreach (int id, Sanguosha->getRandomCards(true)) {
       const Card *card = Sanguosha->getCard(id);
       if (card->objectName() != card_name || room->getCardPlace(id) != Player::PlaceTable) continue;
       if (place == Player::PlaceTable) return id;
       if (card->isKindOf("EquipCard")) {
			CardMoveReason reason(CardMoveReason::S_REASON_EXCLUSIVE, objectName());
			QList<CardsMoveStruct> moves;
			if (place == Player::PlaceEquip){
				reason.m_reason = CardMoveReason::S_REASON_PUT;
				const EquipCard *equip = qobject_cast<const EquipCard *>(card->getRealCard());
				if(!hasEquipArea(equip->location())) return id;
				if(getEquip(equip->location())){
					CardsMoveStruct move(getEquip(equip->location())->getEffectiveId(), NULL, Player::DiscardPile, reason);
					moves << move;
				}
			}
			CardsMoveStruct move(id, (Player *)this, place, reason);
			moves << move;
			room->moveCardsAtomic(move, visible);
			return id;
       } else {
			if (place == Player::PlaceEquip) return id;
			CardMoveReason reason(CardMoveReason::S_REASON_EXCLUSIVE, objectName());
            CardsMoveStruct move(id, (Player *)this, place, reason);
            room->moveCardsAtomic(move, visible);
			return id;
		}
	}
	return -1;
}

void ServerPlayer::setCanWake(const QString &skill_name, const QString &waked_skill_name)
{
    QStringList names = tag[waked_skill_name + "_SKILLCANWAKE"].toStringList();
    if (names.contains(skill_name)) return;
    names << skill_name;
    tag[waked_skill_name + "_SKILLCANWAKE"] = names;
    room->setPlayerMark(this, "&" + skill_name + "+:+" + waked_skill_name, 1);
}

bool ServerPlayer::canWake(const QString &waked_skill_name)
{
    QStringList names = tag[waked_skill_name + "_SKILLCANWAKE"].toStringList();
    if (names.isEmpty()) return false;
    tag.remove(waked_skill_name + "_SKILLCANWAKE");

    LogMessage log;
    log.type = "#WakeSkillCanWake";
    log.from = this;
    log.arg = names.first();
    log.arg2 = waked_skill_name;
    room->sendLog(log);
    room->notifySkillInvoked(this, waked_skill_name);
    room->broadcastSkillInvoke(waked_skill_name);

    foreach (QString skill_name, names) {
        QString mark = "&" + skill_name + "+:+" + waked_skill_name;
        if (getMark(mark) <= 0) continue;
        room->setPlayerMark(this, mark, 0);
    }

    return true;
}

const Card *ServerPlayer::askForUseCard(const QString &pattern, const QString &prompt, ServerPlayer *who, const Card *whocard, QString flag)
{
    CardUseStruct card_use = room->askForUseCardStruct(this, pattern, prompt, -1, Card::MethodUse, true, who, whocard, flag);
	if (card_use.card) return card_use.card;
    return NULL;
}

const Card *ServerPlayer::askForUseCard(const QString &pattern, const QString &prompt, bool addHistory, ServerPlayer *who, const Card *whocard, QString flag)
{
    CardUseStruct card_use = room->askForUseCardStruct(this, pattern, prompt, -1, Card::MethodUse, addHistory, who, whocard, flag);
	if (card_use.card) return card_use.card;
    return NULL;
}

const Card *ServerPlayer::askForResponseCard(const QString &pattern, const QString &prompt, const QVariant &data, ServerPlayer *who, const Card *m_toCard)
{
    return room->askForCard(this, pattern, prompt, data, Card::MethodResponse, who, false, QString(), false, m_toCard);
}

const Card *ServerPlayer::askForResponseCard(const QString &pattern, const QString &prompt, const QVariant &data, ServerPlayer *who, bool isProvision, const Card *m_toCard)
{
    return room->askForCard(this, pattern, prompt, data, Card::MethodResponse, who, false, QString(), isProvision, m_toCard);
}

QList<ServerPlayer *> ServerPlayer::assignmentCards(QList<int> &cards, const QString &prompt, QList<ServerPlayer *> players, int max_num, int min_num, bool visible)
{
	if (max_num<0) max_num = cards.length();
    if (players.isEmpty()) players = room->getAlivePlayers();
    QList<int> ids,ids2;
    foreach(int id, cards){
		if (!hasCard(id))
			ids << id;
	}
    QList<CardsMoveStruct> moves,_moves;
	QList<ServerPlayer *> _guojia,tos;
    _guojia.append(this);
	if (!ids.isEmpty()){
		foreach (int id, ids) {
			CardsMoveStruct move(id, room->getCardOwner(id), this, Player::PlaceTable, Player::PlaceHand,
				CardMoveReason(CardMoveReason::S_REASON_PREVIEW, objectName()));
			_moves.append(move);
		}
        room->notifyMoveCards(true, _moves, false, _guojia);
        room->notifyMoveCards(false, _moves, false, _guojia);
	}
	int n = 0;
	QString prompt1 = prompt, prompt2;
	if (prompt.contains("|")) prompt2 = prompt.split("|").at(1);
	while (isAlive()&&n<max_num) {
		bool optional = n>=min_num;
		if (min_num<0&&n>0) optional = false;
		CardsMoveStruct yiji = room->askForYijiStruct(this, cards, prompt1.split("=").first(),
			true, visible, optional||players.contains(this), max_num-n, players, CardMoveReason(), prompt2, false, false);
		if (!yiji.to || yiji.card_ids.isEmpty()) break;
		ServerPlayer *to = (ServerPlayer *)yiji.to;
		if(!tos.contains(to)) tos << to;
        moves.append(yiji);
		QList<int> ids3;
		foreach (int id, yiji.card_ids) {
			if (hasCard(id)) ids2.append(id);
			ids.removeOne(id);
			ids3.append(id);
			n++;
		}
		if (ids3.isEmpty()) continue;
        CardsMoveStruct move(ids3, this, NULL, Player::PlaceHand, Player::PlaceTable,
            CardMoveReason(CardMoveReason::S_REASON_PREVIEW, objectName()));
		_moves.clear();
        _moves.append(move);
        room->notifyMoveCards(true, _moves, false, _guojia);
        room->notifyMoveCards(false, _moves, false, _guojia);
	}
	while (min_num>n&&cards.length()>0) {
        int id = cards.at(qrand()%cards.length());
        ServerPlayer *to = players.at(qrand()%players.length());
		if(players.contains(this)) to = this;
		CardsMoveStruct move(id, to, Player::PlaceHand, CardMoveReason(CardMoveReason::S_REASON_GIVE, objectName(),to->objectName(),prompt1.split("=").first(),""));
		if(!tos.contains(to)) tos << to;
		cards.removeOne(id);
        moves.append(move);
		n++;
	}
	_moves.clear();
	if (!ids2.isEmpty()){
        CardsMoveStruct move(ids2, NULL, this, Player::PlaceTable, Player::PlaceHand,
            CardMoveReason(CardMoveReason::S_REASON_PREVIEW, objectName()));
        _moves.append(move);
	}
	if (!ids.isEmpty()){
        CardsMoveStruct move(ids, this, NULL, Player::PlaceHand, Player::PlaceTable,
            CardMoveReason(CardMoveReason::S_REASON_PREVIEW, objectName()));
        _moves.append(move);
	}
    if (!_moves.isEmpty()){
        room->notifyMoveCards(true, _moves, false, _guojia);
        room->notifyMoveCards(false, _moves, false, _guojia);
	}
    room->moveCardsAtomic(moves, visible);
	return tos;
}

void ServerPlayer::skillInvoked(const QString &skill_name, int type, ServerPlayer *owner)
{
	LogMessage log;
	log.type = "#InvokeSkill";
	log.from = this;
	log.arg = skill_name;
	if(owner){
		log.type = "#InvokeOthersSkill";
		log.to << owner;
	}else
		owner = this;
	room->sendLog(log);
	if(type!=0) room->broadcastSkillInvoke(skill_name,type,owner);
	room->notifySkillInvoked(owner, skill_name);
}

void ServerPlayer::skillInvoked(const Skill* skill, int type, ServerPlayer *owner)
{
	skillInvoked(skill->objectName(),type,owner);
}

QList<ServerPlayer *> ServerPlayer::getRandomTargets(const Card *card, QList<ServerPlayer *> players)
{
	if (players.isEmpty()) players = room->getAlivePlayers();
	qShuffle(players);
    QList<const Player *> tos;
	for (int i = 0; i < players.length(); i++) {
		ServerPlayer *p = players.at(i);
		int x = 0;
		if(card->targetFilter(tos,p,this,x)||x>0){
			tos << p;
			if(card->targetsFeasible(tos,this))
				break;
			i = 0;
		}
	}
    QList<ServerPlayer *> targets;
    foreach (const Player *p, tos)
        targets << (ServerPlayer *)p;
    return targets;
}

void ServerPlayer::setSkillDescriptionSwap(const QString &skill_name, const QString &key, const QString &value)
{
	Skill *sk = Sanguosha->getRealSkill(skill_name);
	if(sk){
		sk->setDescriptionSwap(objectName(),key,value);
		JsonArray arg;
		arg << skill_name;
		arg << objectName();
		arg << key;
		arg << value;
		room->doBroadcastNotify(S_COMMAND_SKILL_DESCRIPTION_SWAP, arg);
	}
}

void ServerPlayer::setAvatarIcon(const QString &avatar_name, bool small)
{
	if(small) room->setPlayerProperty(this,"avatarIcon2",avatar_name);
	else room->setPlayerProperty(this,"avatarIcon",avatar_name);/*
    const General *general = getGeneral();
	if(small) general = getGeneral2();
	const_cast<General *>(general)->setObjectName(avatar_name);*/
    JsonArray args;
    args << (int)QSanProtocol::S_GAME_EVENT_AVATAR_ICON << objectName() << small << avatar_name;
    room->doBroadcastNotify(QSanProtocol::S_COMMAND_LOG_EVENT, args);
}

bool ServerPlayer::damageRevises(QVariant &data, int n)
{
	DamageStruct damage = data.value<DamageStruct>();
    int x = qMax(0,damage.damage+n);
	LogMessage log;
	log.type = "$DamageRevises1";
	if(this!=damage.to) log.type = "$DamageRevises2";
	if(x<1) log.type = "$DamageRevises0";
	log.from = this;
	log.arg = QString::number(damage.damage);
	log.arg2 = QString::number(x);
	log.arg3 = "Damage+";
	if(n<1) log.arg3 = "Damage-";
	room->sendLog(log);
	damage.damage = x;
	damage.prevented = x<1;
	data.setValue(damage);
    return x<1;
}

