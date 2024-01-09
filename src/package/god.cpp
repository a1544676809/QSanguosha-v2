#include "god.h"
//#include "client.h"
#include "engine.h"
#include "maneuvering.h"
//#include "general.h"
//#include "settings.h"
#include "clientplayer.h"
#include "wrapped-card.h"
#include "room.h"
#include "roomthread.h"
#include "json.h"









class Chuyuan : public MasochismSkill
{
public:
    Chuyuan() : MasochismSkill("chuyuan")
    {
        frequency = Frequent;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    void onDamaged(ServerPlayer *player, const DamageStruct &) const
    {
        Room *room = player->getRoom();
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (player->isDead()) return;
            if (p->isDead() || !p->hasSkill(this)) continue;
            if (!p->askForSkillInvoke(this, QVariant::fromValue(player))) continue;
            room->broadcastSkillInvoke(objectName());
            player->drawCards(1, objectName());
            if (player->isDead()) return;
            if (player->isKongcheng()) continue;
            const Card *c = room->askForExchange(player, objectName(), 1, 1, false, "@chuyuan-put:" + p->objectName());
            p->addToPile("cychu", c);
        }
    }
};

class ChuyuanKeep : public MaxCardsSkill
{
public:
    ChuyuanKeep() : MaxCardsSkill("#chuyuan-keep")
    {
        frequency = Frequent;
    }

    int getExtra(const Player *target) const
    {
        if (target->hasSkill("chuyuan"))
            return target->getPile("cychu").length();
        else
            return 0;
    }
};

class Dengji : public PhaseChangeSkill
{
public:
    Dengji() : PhaseChangeSkill("dengji")
    {
        frequency = Wake;
        waked_skills = "tianxing";
    }

    bool canWake(TriggerEvent, ServerPlayer *player, QVariant &, Room *room) const
    {
        if (player->getPhase() != Player::Start || player->getMark("dengji") > 0) return false;
        if (player->canWake("dengji")) return true;
        if (player->getPile("cychu").length() >= 3) {
            LogMessage log;
            log.type = "#DengjiWake";
            log.from = player;
            log.arg = QString::number(player->getPile("cychu").length());
            log.arg2 = objectName();
            room->sendLog(log);
            return true;
        }
        return false;
    }

    bool onPhaseChange(ServerPlayer *target, Room *room) const
    {
        room->broadcastSkillInvoke(objectName());
        room->notifySkillInvoked(target, objectName());
        room->doSuperLightbox(target, "dengji");

        room->setPlayerMark(target, "dengji", 1);
        if (room->changeMaxHpForAwakenSkill(target, -1, objectName())) {
            LogMessage log;
            log.type = "$KuangbiGet";
            log.from = target;
            log.arg = "cychu";
            log.card_str = IntList2StringList(target->getPile("cychu")).join("+");
            room->sendLog(log);
            DummyCard *dummy = new DummyCard(target->getPile("cychu"));
            room->obtainCard(target, dummy);
            delete dummy;
            room->handleAcquireDetachSkills(target, "tenyearjianxiong|tianxing");
        }
        return false;
    }
};

class Tianxing : public PhaseChangeSkill
{
public:
    Tianxing() : PhaseChangeSkill("tianxing")
    {
        frequency = Wake;
    }

    bool canWake(TriggerEvent, ServerPlayer *player, QVariant &, Room *room) const
    {
        if (player->getPhase() != Player::Start || player->getMark("tianxing") > 0) return false;
        if (player->canWake("tianxing")) return true;
        if (player->getPile("cychu").length() >= 3) {
            LogMessage log;
            log.type = "#DengjiWake";
            log.from = player;
            log.arg = QString::number(player->getPile("cychu").length());
            log.arg2 = objectName();
            room->sendLog(log);
            return true;
        }
        return false;
    }

    bool onPhaseChange(ServerPlayer *target, Room *room) const
    {
        room->broadcastSkillInvoke(objectName());
        room->notifySkillInvoked(target, objectName());
        room->doSuperLightbox(target, "tianxing");

        room->setPlayerMark(target, "tianxing", 1);
        if (room->changeMaxHpForAwakenSkill(target, -1, objectName())) {
            LogMessage log;
            log.type = "$KuangbiGet";
            log.from = target;
            log.arg = "cychu";
            log.card_str = IntList2StringList(target->getPile("cychu")).join("+");
            room->sendLog(log);
            DummyCard *dummy = new DummyCard(target->getPile("cychu"));
            room->obtainCard(target, dummy);
            delete dummy;
            QStringList skills;
            if (target->hasSkill("chuyuan", true))
                room->handleAcquireDetachSkills(target, "-chuyuan");
            if (!target->hasSkill("tenyearrende", true))
                skills << "tenyearrende";
            if (!target->hasSkill("tenyearzhiheng", true))
                skills << "tenyearzhiheng";
            if (!target->hasSkill("olluanji", true))
                skills << "olluanji";
            if (!target->hasSkill("olfangquan", true))
                skills << "olfangquan";
            if (skills.isEmpty()) return false;
            QString skill = room->askForChoice(target, objectName(), skills.join("+"));
            if (target->hasSkill(skill, true)) return false;
            room->handleAcquireDetachSkills(target, skill);
        }
        return false;
    }
};

class Shenfu : public TriggerSkill
{
public:
    Shenfu() : TriggerSkill("shenfu")
    {
        events << EventPhaseChanging;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
        int hand = player->getHandcardNum();
        if (hand % 2 == 0) {
            while (true) {
                QList<ServerPlayer *> targets;
                foreach (ServerPlayer *p, room->getAlivePlayers()) {
                    if (p->getMark("shenfu-Clear") > 0) continue;
                    targets << p;
                }
                if (targets.isEmpty()) break;
                ServerPlayer *target = room->askForPlayerChosen(player, targets, "shenfu_ou", "@shenfu-ou", true, true);
                if (!target) break;
                room->broadcastSkillInvoke(objectName());
                room->addPlayerMark(target, "shenfu-Clear");
                QStringList choices;
                choices << "draw";
                if (player->canDiscard(target, "h"))
                    choices << "discard";
                QString choice = room->askForChoice(player, objectName(), choices.join("+"), QVariant::fromValue(target));
                if (choice == "draw")
                    target->drawCards(1, objectName());
                else {
                    if (!player->canDiscard(target, "h")) break;
                    int id = room->askForCardChosen(player, target, "h", objectName(), false, Card::MethodDiscard);
                    room->throwCard(id, target, player);
                }
                if (target->isDead() || target->getHandcardNum() != target->getHp()) break;
            }
        } else {
            while (true) {
                ServerPlayer *target = room->askForPlayerChosen(player, room->getOtherPlayers(player), "shenfu_ji", "@shenfu-ji", true, true);
                if (!target) break;
                room->broadcastSkillInvoke(objectName());
                room->damage(DamageStruct("shenfu", player, target, 1, DamageStruct::Thunder));
                if (target->isAlive() || target->getDeathReason() != objectName()) break;
            }
        }
        return false;
    }
};

class Qixian : public MaxCardsSkill
{
public:
    Qixian() : MaxCardsSkill("qixian")
    {
    }

    int getFixed(const Player *target) const
    {
        if (target->hasSkill("qixian"))
            return 7;
        else
            return -1;
    }
};

class Shenqu : public TriggerSkill
{
public:
    Shenqu() : TriggerSkill("shenqu")
    {
        events << EventPhaseStart << Damaged;
        frequency = Frequent;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() != Player::RoundStart) return false;
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (p->isDead() || !p->hasSkill(this) || p->getHandcardNum() > p->getMaxHp()) continue;
                if (!p->askForSkillInvoke(this)) return false;
                room->broadcastSkillInvoke(objectName());
                p->drawCards(2, objectName());
            }
        } else {
            if (!player->hasSkill(this) || player->getLostHp() <= 0) return false;
            Card *peach = new Peach(Card::NoSuit, 0);
            peach->deleteLater();
            if (player->isLocked(peach)) return false;
            const Card *card = room->askForCard(player, "Peach", "@shenqu-peach", data, Card::MethodUse, NULL, true);
            if (!card) return false;
            LogMessage log;
            log.type = "#InvokeSkill";
            log.from = player;
            log.arg = objectName();
            room->sendLog(log);
            room->notifySkillInvoked(player, objectName());
            room->broadcastSkillInvoke(objectName());
            room->useCard(CardUseStruct(card, player, player));
        }
        return false;
    }
};

JiwuCard::JiwuCard()
{
    target_fixed = true;
}

void JiwuCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    QStringList skills;
    if (!source->hasSkill("wansha", true))
        skills << "wansha";
    if (!source->hasSkill("lieren", true))
        skills << "lieren";
    if (!source->hasSkill("qiangxi", true))
        skills << "qiangxi";
    if (!source->hasSkill("xuanfeng", true))
        skills << "xuanfeng";
    if (skills.isEmpty()) return;
    QString skill = room->askForChoice(source, "jiwu", skills.join("+"));
    room->acquireOneTurnSkills(source, "jiwu", skill);
}

class Jiwu : public OneCardViewAsSkill
{
public:
    Jiwu() : OneCardViewAsSkill("jiwu")
    {
        filter_pattern = ".|.|.|hand!";
    }

    const Card *viewAs(const Card *originalCard) const
    {
        JiwuCard *c = new JiwuCard;
        c->addSubcard(originalCard);
        return c;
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

        QString record = player->property("SkillDescriptionRecord_jiufa").toString();
        QStringList records;
        if (!record.isEmpty())
            records = record.split("+");
        if (records.contains(name)) return false;
        records << name;
        room->setPlayerProperty(player, "SkillDescriptionRecord_jiufa", records.join("+"));
        room->changeTranslation(player, objectName(), 1);

        if (records.length() < 9 || !player->askForSkillInvoke(this)) return false;
        player->peiyin(this);
        room->setPlayerProperty(player, "SkillDescriptionRecord_jiufa", QString());
        room->changeTranslation(player, objectName(), 2);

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
            CardMoveReason reason(CardMoveReason::S_REASON_NATURAL_ENTER, player->objectName(), objectName(), QString());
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
                CardMoveReason reason(CardMoveReason::S_REASON_NATURAL_ENTER, player->objectName(), objectName(), QString());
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
        else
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
    ServerPlayer *from = card_use.from;
    Room *room = from->getRoom();
    ServerPlayer *owner = room->getCardOwner(subcards.first());

    if (user_string.contains("jink") || user_string.contains("Jink")) {
        Jink *jink = new Jink(Card::SuitToBeDecided, -1);
        jink->setSkillName("shouli");
        jink->addSubcards(subcards);
		if (from->isLocked(jink)) return NULL;

        if (room->hasCurrent() && owner) {
            addMark(from, owner);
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
        if (from->isLocked(slash)) return NULL;

        if (room->hasCurrent() && owner) {
            addMark(from, owner);
            room->addPlayerMark(owner, "@skill_invalidity");
            foreach(ServerPlayer *p, room->getAllPlayers())
                room->filterCards(p, p->getCards("he"), true);
            JsonArray args;
            args << QSanProtocol::S_GAME_EVENT_UPDATE_SKILL;
            room->doBroadcastNotify(QSanProtocol::S_COMMAND_LOG_EVENT, args);
        }
		room->setCardFlag(slash, "RemoveFromHistory");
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

        QList<int> horses;
        foreach (int id, room->getDrawPile()) {
            if (Sanguosha->getCard(id)->isKindOf("Horse"))
                horses << id;
        }
        if (horses.isEmpty()) return;

        bool log = false;

        QList<ServerPlayer *> players = room->getOtherPlayers(player);
        players << player;

        foreach (ServerPlayer *p, players) {
            QList<int> can_uses;
            foreach (int id, horses) {
                const Card *c = Sanguosha->getCard(id);
                if (p->canUse(c, p, true))
                    can_uses << id;
            }
            if (can_uses.isEmpty()) continue;

            if (!log) {
                room->sendCompulsoryTriggerLog(player, this);
                log = true;
            }

            int id = can_uses.at(qrand() % can_uses.length());
            horses.removeOne(id);
            room->useCard(CardUseStruct(Sanguosha->getCard(id), p, p));
        }
    }
};

class ShouliDebuff : public TriggerSkill
{
public:
    ShouliDebuff() : TriggerSkill("#shouli")
    {
        events << ConfirmDamage;
        frequency =  Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        if (!room->hasCurrent()) return false;
        DamageStruct damage = data.value<DamageStruct>();
        if (damage.to && damage.to->getMark("&shouli_debuff-Clear") > 0) {
            int mark = damage.to->getMark("&shouli_debuff-Clear");
            damage.damage += mark;
            damage.nature = DamageStruct::Thunder;

            LogMessage log;
            log.type = "#ZhenguEffect";
            log.from = damage.to;
            log.arg = "shouli";
            room->sendLog(log);

            data = QVariant::fromValue(damage);
        }
        return false;
    }
};

class ShouliClear : public TriggerSkill
{
public:
    ShouliClear() : TriggerSkill("#shouli-clear")
    {
        events << EventPhaseChanging << Death;
        frequency =  Compulsory;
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
        QList<ServerPlayer *> players = room->getAllPlayers(true);
        foreach (ServerPlayer *player, players) {
            int mark = player->getMark("&shouli_debuff-Clear");
            if (mark == 0) continue;
            room->removePlayerMark(player, "@skill_invalidity", mark);
            room->setPlayerMark(player, "&shouli_debuff-Clear", 0);

            foreach(ServerPlayer *p, room->getAllPlayers())
                room->filterCards(p, p->getCards("he"), false);
            JsonArray args;
            args << QSanProtocol::S_GAME_EVENT_UPDATE_SKILL;
            room->doBroadcastNotify(QSanProtocol::S_COMMAND_LOG_EVENT, args);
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
        if (event == CardUsed)
            c = data.value<CardUseStruct>().card;
        else
            c = data.value<CardResponseStruct>().m_card;
        if (!c || c->isKindOf("SkillCard")) return false;

        bool invoke = true;
        Card::Suit suit = c->getSuit();
        foreach (const Card *card, player->getHandcards()) {
            if (card->getSuit() == suit) {
                invoke = false;
                break;
            }
        }
        if (!invoke) return false;

        int num = 0;
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            foreach (const Card *card, p->getEquips()) {
                if (card->getSuit() == suit)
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
    if (judge.pattern.contains("tili"))
        marks << "&szfscchi";
    if (judge.pattern.contains("wuqi"))
        marks << "&szfsczhang";
    if (judge.pattern.contains("dachu"))
        marks << "&szfsctu";
    if (judge.pattern.contains("juli"))
        marks << "&szfscliu";

    if (!marks.isEmpty()) {
        room->setPlayerMark(to, "&szfscchi", 0);
        room->setPlayerMark(to, "&szfsczhang", 0);
        room->setPlayerMark(to, "&szfsctu", 0);
        room->setPlayerMark(to, "&szfscliu", 0);
        foreach (QString mark, marks)
            to->gainMark(mark);
    } else {
        to->gainMark("&szfscsi");
        if (to->isAllNude()) return;
        int id = room->askForCardChosen(from, to, "hej", "shencai");
        room->obtainCard(from, id, false);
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
        events << Damaged << CardEffected << CardsMoveOneTime << EventPhaseStart << FinishJudge << EventPhaseChanging;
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
        if (event == FinishJudge) {
            JudgeStruct *judge = data.value<JudgeStruct *>();
            if (judge->reason != objectName()) return false;
            QStringList patterns;
            QString trans = Sanguosha->translate(":" + judge->card->objectName());
            if (trans.contains("体力"))
                patterns << "tili";
            if (trans.contains("武器"))
                patterns << "wuqi";
            if (trans.contains("打出"))
                patterns << "dachu";
            if (trans.contains("距离"))
                patterns << "juli";
            judge->pattern = patterns.join("+");
        } else if (event == Damaged) {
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
                CardMoveReason reason(CardMoveReason::S_REASON_THROW, from->objectName(), objectName(), QString());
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
        Player::Place place = Sanguosha->currentRoom()->getCardPlace(to_select->getId());
        return place == Player::PlaceHand && to_select->isKindOf("TrickCard")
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
        if (from->hasSkill("xunshi") && card->getSuit()>5)
            return 1000;
        return 0;
    }

    int getDistanceLimit(const Player *from, const Card *card, const Player *) const
    {
        if (from->hasSkill("xunshi") && card->getSuit()>5)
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
			player->setSkillDescriptionHash("shencai", "arg1", QString::number(mark));
            room->changeTranslation(player, "shencai", 1);
        } else {
			if (use.card->getSuit()<6) return false;
            if (use.m_addHistory) {
                use.m_addHistory = false;
                data = QVariant::fromValue(use);
                room->addPlayerHistory(player, use.card->getClassName(), -1);
            }
			player->setFlags("xunshi"+use.card->toString());
            QList<ServerPlayer *> targets = room->getCardTargets(player, use.card, use.to);
            if (targets.isEmpty()) return false;
            QList<ServerPlayer *> adds = room->askForPlayersChosen(player, targets, objectName(), 0, 999, "@xunshi-add:" + use.card->objectName());
            if (adds.isEmpty()) return false;
            room->sortByActionOrder(adds);
            use.to << adds;
            room->sortByActionOrder(use.to);
            data = QVariant::fromValue(use);

            LogMessage log;
            log.type = "#QiaoshuiAdd";
            log.from = player;
            log.to = adds;
            log.card_str = use.card->toString();
            log.arg = "xunshi";
            room->sendLog(log);
            foreach(ServerPlayer *p, adds)
                room->doAnimate(1, player->objectName(), p->objectName());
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
            QString new_mark = mark.mid(1);  //把&去掉，不然会not contains
            QStringList marks = new_mark.split("+");
            if (marks.contains("sdatyfengtian"))
                areas << "sdatyfengtian";
            if (marks.contains("sdatyqingqu"))
                areas << "sdatyqingqu";
            if (marks.contains("sdatyjunshan"))
                areas << "sdatyjunshan";
            return areas;
        }
        return QStringList();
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
                if (use.m_addHistory) {
                    LogMessage log;
                    log.type = "#TuoyuQingqu";
                    log.arg = "sdatyqingqu";
                    log.arg2 = use.card->objectName();
                    room->sendLog(log);
                    room->notifySkillInvoked(player, "tuoyu");
                    player->peiyin("tuoyu");

                    use.m_addHistory = false;
                    room->addPlayerHistory(player, use.card->getClassName(), -1);
                    data = QVariant::fromValue(use);
                }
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
        else
            return 0;
    }

    int getDistanceLimit(const Player *, const Card *card, const Player *) const
    {
        if (card->hasTip("sdatyqingqu") || card->hasFlag("sdatyqingqu"))
            return 1000;
        else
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
        return target != NULL;
    }

    bool canWake(TriggerEvent, ServerPlayer *player, QVariant &, Room *) const
    {
        return player->getPhase() == Player::NotActive;
    }

    bool onPhaseChange(ServerPlayer *, Room *room) const
    {
        QList<ServerPlayer *> players = room->getAllPlayers();
        foreach (ServerPlayer *p, players) {
            if (p->isDead() || p->getMark(objectName()) > 0) continue;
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
        if (!use.card || use.card->getSkillName() == objectName()) return false;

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
        else
            return 0;
    }

    int getDistanceLimit(const Player *, const Card *card, const Player *) const
    {
        if (card->getSkillName() == "cuixin" || (card->isKindOf("Slash") && card->hasFlag("cuixin_used_slash")))
            return 1000;
        else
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



GodPackage::GodPackage()
    : Package("god")
{
    General *shencaopi = new General(this, "shencaopi", "god", 6);
    shencaopi->addSkill(new Chuyuan);
    shencaopi->addSkill(new ChuyuanKeep);
    shencaopi->addSkill(new Dengji);
    shencaopi->addRelateSkill("tianxing");
    shencaopi->addRelateSkill("tenyearrende");
    shencaopi->addRelateSkill("tenyearzhiheng");
    shencaopi->addRelateSkill("olluanji");
    shencaopi->addRelateSkill("olfangquan");
    related_skills.insertMulti("chuyuan", "#chuyuan-keep");

    General *shenzhenji = new General(this, "shenzhenji", "god", 4, false);
    shenzhenji->addSkill(new Shenfu);
    shenzhenji->addSkill(new Qixian);

    General *shenjiangwei = new General(this, "shenjiangwei", "god");
    shenjiangwei->addSkill(new Tianren);
    shenjiangwei->addSkill(new Jiufa);
    shenjiangwei->addSkill(new Pingxiang);
    shenjiangwei->addSkill(new PingxiangMaxCards);
    related_skills.insertMulti("pingxiang", "#pingxiang");

    General *shenmachao = new General(this, "shenmachao", "god");
    shenmachao->addSkill(new Shouli);
    shenmachao->addSkill(new ShouliDebuff);
    shenmachao->addSkill(new ShouliClear);
    shenmachao->addSkill(new Hengwu);
    related_skills.insertMulti("shouli", "#shouli");
    related_skills.insertMulti("shouli", "#shouli-clear");

    General *shenzhangfei = new General(this, "shenzhangfei", "god");
    shenzhangfei->addSkill(new Shencai);
    shenzhangfei->addSkill(new ShencaiKeep);
    shenzhangfei->addSkill(new Xunshi);
    shenzhangfei->addSkill(new XunshiTarget);
    shenzhangfei->addSkill(new XunshiTrigger);

    General *shendengai = new General(this, "shendengai", "god");
    shendengai->addSkill(new Tuoyu);
    shendengai->addSkill(new TuoyuEffect);
    shendengai->addSkill(new TuoyuTargetMod);
    shendengai->addSkill(new Xianjin);
    shendengai->addSkill(new Qijing);

    //General *shendianwei = new General(this, "shendianwei", "god");
    //shendianwei->addSkill(new Juanjia);

    addMetaObject<PingxiangCard>();
    addMetaObject<ShouliCard>();
    addMetaObject<ShencaiCard>();
    addMetaObject<TuoyuCard>();

    skills << new Tianxing << new Cuixin << new CuixinTargetMod;
}

ADD_PACKAGE(God)

class Xiuluo : public PhaseChangeSkill
{
public:
    Xiuluo() : PhaseChangeSkill("xiuluo")
    {
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return PhaseChangeSkill::triggerable(target)
            && target->getPhase() == Player::Start
            && target->canDiscard(target, "h")
            && hasDelayedTrick(target);
    }

    bool onPhaseChange(ServerPlayer *target, Room *room) const
    {
        while (hasDelayedTrick(target) && target->canDiscard(target, "h")) {
            QStringList suits;
            foreach (const Card *jcard, target->getJudgingArea()) {
                if (!suits.contains(jcard->getSuitString()))
                    suits << jcard->getSuitString();
            }

            const Card *card = room->askForCard(target, QString(".|%1|.|hand").arg(suits.join(",")),
                "@xiuluo", QVariant(), objectName());
            if (!card || !hasDelayedTrick(target)) break;
            room->broadcastSkillInvoke(objectName());

            QList<int> avail_list, other_list;
            foreach (const Card *jcard, target->getJudgingArea()) {
                if (jcard->isKindOf("SkillCard")) continue;
                if (jcard->getSuit() == card->getSuit())
                    avail_list << jcard->getEffectiveId();
                else
                    other_list << jcard->getEffectiveId();
            }
            room->fillAG(avail_list + other_list, NULL, other_list);
            int id = room->askForAG(target, avail_list, false, objectName());
            room->clearAG();
            room->throwCard(id, NULL);
        }

        return false;
    }

private:
    static bool hasDelayedTrick(const ServerPlayer *target)
    {
        foreach(const Card *card, target->getJudgingArea())
            if (!card->isKindOf("SkillCard")) return true;
        return false;
    }
};

class Shenwei : public DrawCardsSkill
{
public:
    Shenwei() : DrawCardsSkill("#shenwei-draw")
    {
        frequency = Compulsory;
    }

    int getDrawNum(ServerPlayer *player, int n) const
    {
        Room *room = player->getRoom();

        room->broadcastSkillInvoke("shenwei");
        room->sendCompulsoryTriggerLog(player, "shenwei");

        return n + 2;
    }
};

class ShenweiKeep : public MaxCardsSkill
{
public:
    ShenweiKeep() : MaxCardsSkill("shenwei")
    {
    }

    int getExtra(const Player *target) const
    {
        if (target->hasSkill(this))
            return 2;
        else
            return 0;
    }
};

class Shenji : public TargetModSkill
{
public:
    Shenji() : TargetModSkill("shenji")
    {
    }

    int getExtraTargetNum(const Player *from, const Card *) const
    {
        if (from->hasSkill(this) && from->getWeapon() == NULL)
            return 2;
        else
            return 0;
    }
};

HulaoPassPackage::HulaoPassPackage()
    : Package("HulaoPass")
{
    General *shenlvbu1 = new General(this, "shenlvbu1", "god", 8, true, true); // SP 008 (2-1)
    shenlvbu1->addSkill("mashu");
    shenlvbu1->addSkill("wushuang");

    General *shenlvbu2 = new General(this, "shenlvbu2", "god", 4, true, true); // SP 008 (2-2)
    shenlvbu2->addSkill("mashu");
    shenlvbu2->addSkill("wushuang");
    shenlvbu2->addSkill(new Xiuluo);
    shenlvbu2->addSkill(new ShenweiKeep);
    shenlvbu2->addSkill(new Shenwei);
    shenlvbu2->addSkill(new Shenji);
    related_skills.insertMulti("shenwei", "#shenwei-draw");

    General *shenlvbu3 = new General(this, "shenlvbu3", "god", 4, true, true);
    shenlvbu3->addSkill("wushuang");
    shenlvbu3->addSkill(new Shenqu);
    shenlvbu3->addSkill(new Jiwu);
	addMetaObject<JiwuCard>();
}

ADD_PACKAGE(HulaoPass)