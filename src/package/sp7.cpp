#include "sp7.h"
#include "settings.h"
//#include "skill.h"
//#include "standard.h"
//#include "client.h"
#include "clientplayer.h"
//#include "clientstruct.h"
#include "engine.h"
#include "maneuvering.h"
//#include "util.h"
#include "wrapped-card.h"
#include "room.h"
#include "roomthread.h"
#include "json.h"
#include "wind.h"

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

        CardMoveReason reason1(CardMoveReason::S_REASON_THROW, player->objectName(), objectName(), QString());
        CardsMoveStruct move1(player_to_discard, player, NULL, Player::PlaceUnknown, Player::DiscardPile, reason1);
        moves.append(move1);

        CardMoveReason reason2(CardMoveReason::S_REASON_THROW, to->objectName(), objectName(), QString());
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

            int add = 0;
            foreach (QString flag, damage.card->getFlags()) {
                if (!flag.startsWith("cuijinAddDamage_")) continue;
                QStringList flags = flag.split("_");
                if (flags.length() != 2) continue;
                add = flags.last().toInt();
                if (add > 0)
                    break;
            }
            if (add <= 0) return false;

            damage.damage += add;
            data = QVariant::fromValue(damage);
        } else {
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card->isKindOf("Slash") || use.card->hasFlag("DamageDone")) return false;

            QList<ServerPlayer *> drawers;
            foreach (QString flag, use.card->getFlags()) {
                if (!flag.startsWith("cuijin_invoker_")) continue;
                QStringList flags = flag.split("_");
                if (flags.length() != 3) continue;
                QString name = flags.last();
                ServerPlayer *p = room->findChild<ServerPlayer *>(name);
                if (p && p->isAlive())
                    drawers << p;
            }
            if (drawers.isEmpty()) return false;

            ServerPlayer *user = room->getCardUser(use.card);
            room->sortByActionOrder(drawers);
            foreach (ServerPlayer *p, drawers) {
                if (p->isDead()) continue;
                room->sendCompulsoryTriggerLog(p, this);
                p->drawCards(1, objectName());
                if (user && user->isAlive())
                    room->damage(DamageStruct(objectName(), p, user));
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

    int getPriority(TriggerEvent) const
    {
        return 5;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        const Card *card = NULL;
        if (event == PreCardResponded)
            card = data.value<CardResponseStruct>().m_card;
        else
            card = data.value<CardUseStruct>().card;
        if (card == NULL || card->isKindOf("SkillCard") || card->getSkillName() != "yizan") return false;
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
        return target != NULL;
    }

    bool canWake(TriggerEvent, ServerPlayer *, QVariant &data, Room *) const
    {
        if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
        return true;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &) const
    {
        foreach (ServerPlayer *player, room->getAllPlayers()) {
            if (player->isDead() || !player->hasSkill(this) || player->getMark(objectName()) > 0) continue;
            if (!player->canWake(objectName()) && player->getMark("&yizan") < 3) continue;

            LogMessage log;
            log.type = "#LongyuanWake";
            log.from = player;
            log.arg = QString::number(player->getMark("&yizan"));
            log.arg2 = objectName();
            room->sendLog(log);
            player->peiyin(this);
            room->notifySkillInvoked(player, objectName());

            room->setPlayerMark(player, "&yizan", 0);

            room->doSuperLightbox(player, "tenyearlongyuan");
            room->setPlayerMark(player, "tenyearlongyuan", 1);

            if (room->changeMaxHpForAwakenSkill(player, 0, objectName())) {
                player->drawCards(2, objectName());
                room->recover(player, RecoverStruct(objectName(), player));

                room->setPlayerProperty(player, "yizan_level", 1);
                QString translate = Sanguosha->translate(":yizan2");
                room->changeTranslation(player, "yizan", translate);
            }
        }
        return false;
    }
};

CuichuanCard::CuichuanCard()
{
}

bool CuichuanCard::targetFilter(const QList<const Player *> &targets, const Player *, const Player *) const
{
    return targets.isEmpty();
}

void CuichuanCard::onEffect(CardEffectStruct &effect) const
{
    ServerPlayer *from = effect.from, *to = effect.to;
    Room *room = from->getRoom();

    QList<int> drawpile = room->getDrawPile();
    QList<const Card *> equips;
    foreach (int id, drawpile) {
        const Card *c = Sanguosha->getCard(id);
        if (!c->isKindOf("EquipCard")) continue;
        const EquipCard *equip = qobject_cast<const EquipCard *>(c->getRealCard());
        if (!equip) continue;
        int equip_index = static_cast<int>(equip->location());
        if (to->getEquip(equip_index) || !to->hasEquipArea(equip_index)) continue;
        equips << c;
    }

    try {
        if (!equips.isEmpty()) {
            const Card *equip = equips.at(qrand() % equips.length());

            LogMessage log;
            log.type = "$ZhijianEquip";
            log.from = to;
            log.card_str = equip->toString();
            room->sendLog(log);

            room->moveCardTo(equip, NULL, to, Player::PlaceEquip,
                  CardMoveReason(CardMoveReason::S_REASON_PUT, from->objectName(), "cuichuan", QString()));
        }

        from->drawCards(to->getEquips().length(), "cuichuan");
    }
    catch (TriggerEvent triggerEvent) {
        if (triggerEvent == TurnBroken || triggerEvent == StageChange)
            room->setPlayerMark(to, "cuichuan_equip_4-PlayClear", 0);
        throw triggerEvent;
    }

    if (to->getMark("cuichuan_equip_4-PlayClear") <= 0) return;
    room->setPlayerMark(to, "cuichuan_equip_4-PlayClear", 0);

    room->handleAcquireDetachSkills(from, "-cuichuan|zuojian");
    if (to->isAlive() && room->hasCurrent())
        room->addPlayerMark(to, "&cuichuan_extra_turn");
}

class CuichuanVS : public OneCardViewAsSkill
{
public:
    CuichuanVS() : OneCardViewAsSkill("cuichuan")
    {
    }

    bool viewFilter(const Card *to_select) const
    {
        return !to_select->isEquipped() && !Self->isJilei(to_select);
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("CuichuanCard");
    }

    const Card *viewAs(const Card *originalCard) const
    {
        CuichuanCard *c = new CuichuanCard;
        c->addSubcard(originalCard);
        return c;
    }
};

class Cuichuan : public TriggerSkill
{
public:
    Cuichuan() : TriggerSkill("cuichuan")
    {
        events << CardsMoveOneTime << BeforeCardsMove << EventPhaseStart;
        view_as_skill = new CuichuanVS;
        waked_skills = "zuojian";
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    int getPriority(TriggerEvent triggerEvent) const
    {
        if (triggerEvent == CardsMoveOneTime)
            return 5;
        else if (triggerEvent == BeforeCardsMove)
            return 0;
        return TriggerSkill::getPriority(triggerEvent);
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() != Player::NotActive) return false;
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                while (p->isAlive()) {
                    if (p->getMark("&cuichuan_extra_turn") <= 0) break;
                    room->removePlayerMark(p, "&cuichuan_extra_turn");
                    p->gainAnExtraTurn();
                }
            }
        } else {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (!move.to || move.to_place != Player::PlaceEquip) return false;
            CardMoveReason reason = move.reason;
            if (reason.m_skillName != objectName() || reason.m_playerId != player->objectName()) return false;

            ServerPlayer *to = (ServerPlayer *)move.to;

            if (event == BeforeCardsMove) {
                if (to->getEquips().length() >= 4) return false;
                room->setPlayerMark(to, "cuichuan_ok-PlayClear", 1);
            } else {
                if (to->getMark("cuichuan_ok-PlayClear") <= 0) return false;
                room->setPlayerMark(to, "cuichuan_ok-PlayClear", 0);
                if (to->getEquips().length() >= 4)
                    room->addPlayerMark(to, "cuichuan_equip_4-PlayClear");
            }
        }
        return false;
    }
};

class Zhengxu : public TriggerSkill
{
public:
    Zhengxu() : TriggerSkill("zhengxu")
    {
        events << CardsMoveOneTime << DamageInflicted << Damaged;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!room->hasCurrent()) return false;

        if (event == CardsMoveOneTime) {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.from != player) return false;
            if (!move.from_places.contains(Player::PlaceHand) && !move.from_places.contains(Player::PlaceEquip)) return false;

            if (player->getMark("zhengxu_move-Clear") <= 0 && player->hasSkill(this)) {
                room->setPlayerMark(player, "zhengxu_move-Clear", 1);
                room->addPlayerMark(player, "&zhengxu_damage-Clear");
            }

            int mark = player->getMark("&zhengxu_draw-Clear");
            room->setPlayerMark(player, "&zhengxu_draw-Clear", 0);

            int draw = 0;
            for (int i = 0; i < move.card_ids.length(); i++) {
                if (move.from_places.at(i) == Player::PlaceHand || move.from_places.at(i) == Player::PlaceEquip)
                    draw++;
            }
            if (draw <= 0) return false;

            for (int i = 0; i < mark; i++) {
                if (!player->askForSkillInvoke(this, "draw:" + QString::number(draw))) break;
                player->peiyin(this);
                player->drawCards(draw, objectName());
            }
        } else if (event == Damaged) {
            if (player->getMark("zhengxu_damaged-Clear") <= 0 && player->hasSkill(this)) {
                room->setPlayerMark(player, "zhengxu_damaged-Clear", 1);
                room->addPlayerMark(player, "&zhengxu_draw-Clear");
            }
        } else {
            int mark = player->getMark("&zhengxu_damage-Clear");
            room->setPlayerMark(player, "&zhengxu_damage-Clear", 0);
            if (mark <= 0) return false;

            DamageStruct damage = data.value<DamageStruct>();
            if (!player->askForSkillInvoke(this, "damage:" + QString::number(damage.damage))) return false;
            player->peiyin(this);

            LogMessage log;
            log.from = player;
            log.arg = QString::number(damage.damage);
            log.type = damage.from ? "#ZhengxuPrevent" : "#ZhengxuPrevent2";
            if (damage.from)
                log.to << damage.from;
            room->sendLog(log);
            return true;
        }
        return false;
    }
};

class Zuojian : public TriggerSkill
{
public:
    Zuojian() : TriggerSkill("zuojian")
    {
        events << EventPhaseEnd;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (player->getPhase() != Player::Play || player->getMark("zuojian_num-PlayClear") < player->getHp()) return false;

        QStringList choices;
        int equip_num = player->getEquips().length();

        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            int p_num = p->getEquips().length();
            if (p_num > equip_num && !choices.contains("draw"))
                choices << "draw";
            else if (p_num < equip_num && player->canDiscard(p, "h") && !choices.contains("discard"))
                choices << "discard";
            if (choices.contains("draw") && choices.contains("discard"))
                break;
        }
        if (choices.isEmpty()) return false;
        choices << "cancel";

        QString choice = room->askForChoice(player, objectName(), choices.join("+"));
        if (choice == "cancel") return false;

        LogMessage log;
        log.from = player;
        log.type = "#InvokeSkill";
        log.arg = objectName();
        room->sendLog(log);
        room->notifySkillInvoked(player, objectName());
        player->peiyin(this);

        equip_num = player->getEquips().length();
        if (choice == "draw") {
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                int p_num = p->getEquips().length();
                if (p_num > equip_num)
                    p->drawCards(1, objectName());
            }
        } else {
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                int p_num = p->getEquips().length();
                if (p_num < equip_num && player->canDiscard(p, "h")) {
                    int id = room->askForCardChosen(player, p, "h", objectName(), false, Card::MethodDiscard);
                    room->throwCard(id, p, player);
                }
            }
        }
        return false;
    }
};

class Lianzhi : public TriggerSkill
{
public:
    Lianzhi() : TriggerSkill("lianzhi")
    {
        events << Dying;
        waked_skills = "shouze,#lianzhi,#lianzhi-target";
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!room->hasCurrent()) return false;
        DyingStruct dying = data.value<DyingStruct>();
        if (dying.who != player || player->getMark("lianzhi_invoked-Clear") > 0) return false;

        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            int mark = p->getMark("&lianzhi+#" + player->objectName());
            if (p->isDead() || mark <= 0) continue;

            if (p->getMark("lianzhi_hide_" + player->objectName()) > 0) {
                room->setPlayerMark(p, "lianzhi_hide_" + player->objectName(), 0);
                room->setPlayerMark(p, "&lianzhi+#" + player->objectName(), 0);
                room->setPlayerMark(p, "&lianzhi+#" + player->objectName(), mark);
            }

            room->sendCompulsoryTriggerLog(player, this);
            room->addPlayerMark(player, "lianzhi_invoked-Clear");

            room->recover(player, RecoverStruct(objectName(), player));
            QList<ServerPlayer *> drawers;
            drawers << player << p;
            room->sortByActionOrder(drawers);
            room->drawCards(drawers, 1, objectName());

            break;
        }
        return false;
    }
};

class LianzhiTarget : public GameStartSkill
{
public:
    LianzhiTarget() : GameStartSkill("#lianzhi-target")
    {
    }

    void onGameStart(ServerPlayer *player) const
    {
        if (!player->hasSkill("lianzhi")) return;
        Room *room = player->getRoom();
        ServerPlayer *target = room->askForPlayerChosen(player, room->getOtherPlayers(player), "lianzhi", "@lianzhi-choose", false);

        room->notifySkillInvoked(player, "lianzhi");
        player->peiyin(this);

        LogMessage log;
        log.from = player;
        log.to << target;
        log.arg = "lianzhi";
        log.type = "#ChoosePlayerWithSkill";
        room->sendLog(log, player);

        log.type = "#InvokeSkill";
        room->sendLog(log, room->getOtherPlayers(player, true));

        room->doAnimate(1, player->objectName(), target->objectName(), QList<ServerPlayer *>() << player);

        room->addPlayerMark(target, "&lianzhi+#" + player->objectName(), 1, QList<ServerPlayer *>() << player);
        room->setPlayerMark(target, "lianzhi_hide_" + player->objectName(), 1);
    }
};

class LianzhiDeath : public TriggerSkill
{
public:
    LianzhiDeath() : TriggerSkill("#lianzhi")
    {
        events << Death;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!player->hasSkill("lianzhi")) return false;
        DeathStruct death = data.value<DeathStruct>();
        if (death.who->getMark("&lianzhi+#" + player->objectName()) <= 0) return false;

        ServerPlayer *t = room->askForPlayerChosen(player, room->getOtherPlayers(player), "lianzhi_shouze", "@lianzhi-shouze", true);
        if (!t) return false;

        LogMessage log;
        log.from = player;
        log.to << t;
        log.arg = "lianzhi";
        log.type = "#ChoosePlayerWithSkill";
        room->sendLog(log);
        room->notifySkillInvoked(player, "lianzhi");
        player->peiyin("lianzhi");

        room->doAnimate(1, player->objectName(), t->objectName());

        QList<ServerPlayer *> targets;
        targets << player << t;
        room->sortByActionOrder(targets);

        room->handleAcquireDetachSkills(targets.first(), "shouze");
        room->handleAcquireDetachSkills(targets.last(), "shouze");

        int mark = qMax(1, player->getMark("&dgrlzjiao"));
        t->gainMark("&dgrlzjiao", mark);
        return false;
    }
};

class Lingfang : public TriggerSkill
{
public:
    Lingfang() : TriggerSkill("lingfang")
    {
        events << CardFinished << CardOnEffect;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *, QVariant &data) const
    {
		if (event==CardOnEffect){
			CardEffectStruct effect = data.value<CardEffectStruct>();
			room->addPlayerMark(effect.to, "lingfangTo"+effect.card->toString());
			return false;
		}
		CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isBlack() || use.card->isKindOf("SkillCard")) return false;
        foreach (ServerPlayer *player, room->getAllPlayers()) {
            if (player->isDead() || !player->hasSkill(this)) continue;

            if (player == use.from) {
                foreach (ServerPlayer *p, use.to) {
                    if (p == use.from || use.nullified_list.contains(p->objectName())
						|| p->getMark("lingfangTo"+use.card->toString())<1) continue;
                    room->sendCompulsoryTriggerLog(player, this);
                    player->gainMark("&dgrlzjiao");
                    break;
                }
                foreach (ServerPlayer *p, use.to)
					room->setPlayerMark(p, "lingfangTo"+use.card->toString(),0);
            } else if (use.to.contains(player)) {
                if (player->getMark("lingfangTo"+use.card->toString())<1) continue;
				room->setPlayerMark(player, "lingfangTo"+use.card->toString(),0);
                if (use.nullified_list.contains(player->objectName())) continue;
                room->sendCompulsoryTriggerLog(player, this);
                player->gainMark("&dgrlzjiao");
            }
        }
        return false;
    }
};

FengyingCard::FengyingCard()
{
    mute = true;
    will_throw = false;
    handling_method = Card::MethodNone;
}

bool FengyingCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
        Card *card = NULL;
        if (!user_string.isEmpty())
            card = Sanguosha->cloneCard(user_string.split("+").first());
        if (card) {
            card->addSubcards(subcards);
            card->setSkillName("fengying");
        }
        return card && card->targetFilter(targets, to_select, Self) && !Self->isProhibited(to_select, card, targets);
    } else if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE) {
        return false;
    }

    const Card *_card = Self->tag.value("fengying").value<const Card *>();
    if (_card == NULL)
        return false;

    Card *card = Sanguosha->cloneCard(_card);
    card->setCanRecast(false);
    card->deleteLater();
    card->addSubcards(subcards);
    card->setSkillName("fengying");
    return card && card->targetFilter(targets, to_select, Self) && !Self->isProhibited(to_select, card, targets);
}

bool FengyingCard::targetFixed() const
{
    if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
        Card *card = NULL;
        if (!user_string.isEmpty())
            card = Sanguosha->cloneCard(user_string.split("+").first());
        if (card) {
            card->addSubcards(subcards);
            card->setSkillName("fengying");
        }
        return card && card->targetFixed();
    } else if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE) {
        return true;
    }

    const Card *_card = Self->tag.value("fengying").value<const Card *>();
    if (_card == NULL)
        return false;

    Card *card = Sanguosha->cloneCard(_card);
    card->setCanRecast(false);
    card->deleteLater();
    card->addSubcards(subcards);
    card->setSkillName("fengying");
    return card && card->targetFixed();
}

bool FengyingCard::targetsFeasible(const QList<const Player *> &targets, const Player *Self) const
{
    if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
        Card *card = NULL;
        if (!user_string.isEmpty())
            card = Sanguosha->cloneCard(user_string.split("+").first());
        if (card) {
            card->addSubcards(subcards);
            card->setSkillName("fengying");
        }
        return card && card->targetsFeasible(targets, Self);
    } else if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE) {
        return true;
    }

    const Card *_card = Self->tag.value("fengying").value<const Card *>();
    if (_card == NULL)
        return false;

    Card *card = Sanguosha->cloneCard(_card);
    card->setCanRecast(false);
    card->deleteLater();
    card->addSubcards(subcards);
    card->setSkillName("fengying");
    return card && card->targetsFeasible(targets, Self);
}

const Card *FengyingCard::validate(CardUseStruct &card_use) const
{
    ServerPlayer *player = card_use.from;
    if (Sanguosha->getCard(subcards.first())->getNumber() > player->getMark("&dgrlzjiao")) return NULL;

    QString record = player->property("SkillDescriptionRecord_fengying").toString();
    if (record.isEmpty()) return NULL;
    QStringList records = record.split("+");

    Room *room = player->getRoom();
    QString to_yizan = user_string;
    if (room->hasCurrent())
        room->addPlayerMark(player, "fengyingUsed-Clear");

    if ((user_string.contains("slash") || user_string.contains("Slash")) &&
            Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
        QStringList guhuo_list;
        foreach (QString name, records) {
            Card *c = Sanguosha->cloneCard(name);
            if (c && c->isKindOf("Slash") && !guhuo_list.contains(name))
                guhuo_list << name;
            if (c)
                delete c;
        }
        if (guhuo_list.isEmpty()) return NULL;
        to_yizan = room->askForChoice(player, "fengying_slash", guhuo_list.join("+"));
    }

    if (to_yizan == "normal_slash")
        to_yizan = "slash";

    Card *use_card = Sanguosha->cloneCard(to_yizan, Card::SuitToBeDecided, -1);
    use_card->setSkillName("fengying");
    use_card->addSubcards(getSubcards());
	use_card->deleteLater();
    return use_card;
}

const Card *FengyingCard::validateInResponse(ServerPlayer *player) const
{
    if (Sanguosha->getCard(subcards.first())->getNumber() > player->getMark("&dgrlzjiao")) return NULL;

    QString record = player->property("SkillDescriptionRecord_fengying").toString();
    if (record.isEmpty()) return NULL;
    QStringList records = record.split("+");

    Room *room = player->getRoom();
    QString to_yizan;
    if (room->hasCurrent())
        room->addPlayerMark(player, "fengyingUsed-Clear");

    if (user_string == "peach+analeptic") {
        QStringList guhuo_list;
        foreach (QString name, records) {
            Card *c = Sanguosha->cloneCard(name);
            if (!c) continue;
            if (c->isKindOf("Peach") && !guhuo_list.contains(name))
                guhuo_list << name;
            else if (c->isKindOf("Analeptic") && !guhuo_list.contains(name))
                guhuo_list << name;
            delete c;
        }
        if (guhuo_list.isEmpty()) return NULL;
        to_yizan = room->askForChoice(player, "fengying_saveself", guhuo_list.join("+"));
    } else if (user_string.contains("slash") || user_string.contains("Slash")) {
        QStringList guhuo_list;
        foreach (QString name, records) {
            Card *c = Sanguosha->cloneCard(name);
            if (c && c->isKindOf("Slash") && !guhuo_list.contains(name))
                guhuo_list << name;
            if (c)
                delete c;
        }
        if (guhuo_list.isEmpty()) return NULL;
        to_yizan = room->askForChoice(player, "fengying_slash", guhuo_list.join("+"));
    } else
        to_yizan = user_string;

    if (to_yizan == "normal_slash")
        to_yizan = "slash";

    Card *use_card = Sanguosha->cloneCard(to_yizan, Card::SuitToBeDecided, -1);
    use_card->setSkillName("fengying");
    use_card->addSubcards(getSubcards());
	use_card->deleteLater();
    return use_card;
}

class FengyingVS : public OneCardViewAsSkill
{
public:
    FengyingVS() : OneCardViewAsSkill("fengying")
    {
        response_or_use = true;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        if (player->getMark("fengyingUsed-Clear") > 0) return false;
        bool current = false;
        QList<const Player *> players = player->getAliveSiblings();
        players.append(player);
        foreach (const Player *p, players) {
            if (p->getPhase() != Player::NotActive) {
                current = true;
                break;
            }
        }
        return current;
    }

    bool isEnabledAtResponse(const Player *player, const QString &pattern) const
    {
        if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE)
            return false;
        if (player->getMark("fengyingUsed-Clear") > 0) return false;

        bool current = false;
        QList<const Player *> players = player->getAliveSiblings();
        players.append(player);
        foreach (const Player *p, players) {
            if (p->getPhase() != Player::NotActive) {
                current = true;
                break;
            }
        }
        if (!current) return false;

        QString record = player->property("SkillDescriptionRecord_fengying").toString();
        if (record.isEmpty()) return false;
        QStringList records = record.split("+");

        if (pattern.startsWith(".") || pattern.startsWith("@")) return false;
        if (pattern == "peach" && player->getMark("Global_PreventPeach") > 0) return false;

        QStringList patterns = pattern.split("+");

        foreach (QString pat, patterns) {
            QStringList names = pat.split(",");
            foreach (QString name, names) {
                name = name.toLower();
                Card *card = Sanguosha->cloneCard(name);
                if (!card) continue;
                delete card;
                if (records.contains(name))
                    return true;
            }
        }
        return false;
    }

    bool isEnabledAtNullification(const ServerPlayer *player) const
    {
        if (player->getMark("fengyingUsed-Clear") > 0) return false;
        QString record = player->property("SkillDescriptionRecord_fengying").toString();
        if (record.isEmpty()) return false;
        QStringList records = record.split("+");

        foreach (QString name, records) {
            Card *c = Sanguosha->cloneCard(name);
            if (!c) continue;
            c->deleteLater();
            if (c->isKindOf("Nullification"))
                return true;
        }
        return false;
    }

    bool viewFilter(const Card *to_select) const
    {
        if (to_select->isEquipped()) return false;

        if (Sanguosha->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE) {
            if (Self->isCardLimited(to_select, Card::MethodResponse))
                return false;
        } else {
            if (Self->isLocked(to_select))
                return false;
        }

        return to_select->getNumber() <= Self->getMark("&dgrlzjiao");
    }

    const Card *viewAs(const Card *originalCard) const
    {
        if (originalCard->getNumber() > Self->getMark("&dgrlzjiao")) return NULL;

        if (Sanguosha->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE
            || Sanguosha->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
            FengyingCard *card = new FengyingCard;
            card->setUserString(Sanguosha->getCurrentCardUsePattern());
            card->addSubcard(originalCard);
            return card;
        }

        const Card *c = Self->tag.value("fengying").value<const Card *>();
        if (c && c->isAvailable(Self)) {
            FengyingCard *card = new FengyingCard;
            card->setUserString(c->objectName());
            card->addSubcard(originalCard);
            return card;
        }
        return NULL;
    }
};

class Fengying : public PhaseChangeSkill
{
public:
    Fengying() : PhaseChangeSkill("fengying")
    {
        view_as_skill = new FengyingVS;
    }

    QDialog *getDialog() const
    {
        return GuhuoDialog::getInstance("fengying", true, true, true, false, true, true);
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->getPhase() == Player::RoundStart;
    }

    bool onPhaseChange(ServerPlayer *, Room *room) const
    {
        QStringList names;
        foreach (int id, room->getDiscardPile()) {
            const Card *c = Sanguosha->getCard(id);
            if (!c->isBlack() || names.contains(c->objectName())) continue;
            if (c->isKindOf("BasicCard") || c->isNDTrick())
                names << c->objectName();
        }
        if (names.isEmpty()) return false;

        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->isDead() || !p->hasSkill(this)) continue;

            LogMessage log;
            log.type = "#FengyingRecord";
            log.from = p;
            log.arg = objectName();
            room->sendLog(log);
            room->notifySkillInvoked(p, objectName());
            //p->peiyin(this);女BB机~~~

            room->setPlayerProperty(p, "SkillDescriptionRecord_fengying", names.join("+"));
            room->changeTranslation(p, objectName(), 1);
        }
        return false;
    }
};

class Shouze : public PhaseChangeSkill
{
public:
    Shouze() : PhaseChangeSkill("shouze")
    {
        frequency = Compulsory;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Finish) return false;
        if (player->getMark("&dgrlzjiao") <= 0) return false;

        room->sendCompulsoryTriggerLog(player, this);
        player->loseMark("&dgrlzjiao");

        QList<int> discardpile = room->getDiscardPile(), blacks;
        foreach (int id, discardpile) {
            if (Sanguosha->getCard(id)->isBlack())
                blacks << id;
        }
        if (!blacks.isEmpty()) {
            int id = blacks.at(qrand() % blacks.length());
            room->obtainCard(player, id);
        }

        room->loseHp(HpLostStruct(player, 1, objectName(), player));
        return false;
    }
};


class Tingxian : public TriggerSkill
{
public:
    Tingxian() : TriggerSkill("tingxian")
    {
        events << TargetSpecified;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!room->hasCurrent() || player->getMark("tingxian_used-Clear") > 0) return false;

        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("Slash") || use.to.isEmpty()) return false;

        int num = player->getEquips().length();
        if (num <= 0) return false;

        if (!player->askForSkillInvoke(this, "tingxian:" + QString::number((num)))) return false;
        player->peiyin(this);
        room->addPlayerMark(player, "tingxian_used-Clear");

        num = player->getEquips().length();
        player->drawCards(num, objectName());
        if (player->isDead() || num <= 0) return false;

        QList<ServerPlayer *> targets = room->askForPlayersChosen(player, use.to, objectName(), 0, num, "@tingxian-target:" + QString::number(num));
        if (targets.isEmpty()) return false;

        LogMessage log;
        log.from = player;
        log.to = targets;
        log.type = "#TingxianWuxiao";
        room->sendLog(log);

        foreach (ServerPlayer *p, targets) {
            room->doAnimate(1, player->objectName(), p->objectName());
            use.nullified_list << p->objectName();
            data = QVariant::fromValue(use);
        }
        return false;
    }
};

class Benshi : public TriggerSkill
{
public:
    Benshi() : TriggerSkill("benshi")
    {
        events << CardUsed;
        frequency = Compulsory;
        waked_skills = "#benshi";
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("Slash")) return false;

        QList<ServerPlayer *> adds;
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (use.to.contains(p) || !player->inMyAttackRange(p) || !player->canSlash(p,use.card)) continue;
            adds << p;
            room->doAnimate(1, player->objectName(), p->objectName());
            use.to << p;
            room->sortByActionOrder(use.to);
            data = QVariant::fromValue(use);
        }
        if (adds.isEmpty()) return false;

        LogMessage log;
        log.type = "#BenshiExtra";
        log.from = player;
        log.to = adds;
        log.arg = objectName();
        room->sendLog(log);
        room->notifySkillInvoked(player, objectName());
        player->peiyin(this);
        return false;
    }
};

class BenshiRange : public AttackRangeSkill
{
public:
    BenshiRange() : AttackRangeSkill("#benshi")
    {
    }

    int getExtra(const Player *target, bool) const
    {
        /*if (target->hasSkill("benshi")) {
            int x = 1;
            if (target->getWeapon()) {
                const Weapon *weapon = qobject_cast<const Weapon *>(target->getWeapon()->getRealCard());
                x = x - weapon->getRange() + 1;  //武器是将攻击范围改为y，而不是+y，所以要加上初始的攻击范围1
            }
            return x;
        }*/
        if (target->hasSkill("benshi"))
            return 1;
        return 0;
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

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (player->getPhase() != Player::Play) return false;

        int times = player->getMark("JuyingUsedSlashTimes-PlayClear");
        Slash *slash = new Slash(Card::NoSuit, 0);
        int limit = 1 + Sanguosha->correctCardTarget(TargetModSkill::Residue, player, slash);
        delete slash;
        if (times >= limit) return false;

        QStringList choices, chosen;
        choices << "cishu" << "maxcards" << "draw" << "cancel";
        int i = 0;
        while (player->isAlive()) {
            if (choices.first() == "cancel") break;
            QString choice = room->askForChoice(player, objectName(), choices.join("+"), QVariant(), chosen.join("+"));
            if (choice == "cancel") break;

            choices.removeOne(choice);
            chosen << choice;

            LogMessage log;
            log.from = player;

            if (i == 0) {
                log.type = "#InvokeSkill";
                log.from = player;
                log.arg = objectName();
                room->sendLog(log);
                room->notifySkillInvoked(player, objectName());
                player->peiyin(this);
            }

            i++;

            log.type = "#FumianFirstChoice";
            log.arg = "juying:" + choice.split("=").first();
            room->sendLog(log);

            if (choice == "cishu") {
                int turn = player->getMark("Global_TurnCount2") + 1;
                QString mark = "&juying_cishu+#" + QString::number(turn);
                room->addPlayerMark(player, mark);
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
        events << EventPhaseChanging;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
        int turn = player->getMark("Global_TurnCount2");
        QString mark = "&juying_cishu+#" + QString::number(turn);
        room->setPlayerMark(player, mark, 0);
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
        int turn = from->getMark("Global_TurnCount2");
        QString mark = "&juying_cishu+#" + QString::number(turn);
        return from->getMark(mark);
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

TenyearGueCard::TenyearGueCard()
{
}

bool TenyearGueCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
        Card *c = NULL;
        if (!user_string.isEmpty()) {
            c = Sanguosha->cloneCard(user_string.split("+").first());
            if (c) {
                c->setSkillName("tenyeargue");
                c->deleteLater();

                if (c->targetFixed())
                    return c->isAvailable(Self);
            }
            return c && c->targetFilter(targets, to_select, Self) && !Self->isProhibited(to_select, c, targets);
        }
        return false;
    }

    Slash *slash = new Slash(Card::NoSuit, 0);
    slash->deleteLater();
    slash->setSkillName("tenyeargue");
    return slash && slash->targetFilter(targets, to_select, Self) && !Self->isProhibited(to_select, slash, targets);
}

bool TenyearGueCard::targetsFeasible(const QList<const Player *> &targets, const Player *Self) const
{
    if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
        Card *c = NULL;
        if (!user_string.isEmpty()) {
            c = Sanguosha->cloneCard(user_string.split("+").first());
            if (c) {
                c->setSkillName("tenyeargue");
                c->deleteLater();
            }
            return c && c->targetsFeasible(targets, Self);
        }
        return false;
    }

    Slash *slash = new Slash(Card::NoSuit, 0);
    slash->deleteLater();
    slash->setSkillName("tenyeargue");
    return slash && slash->targetsFeasible(targets, Self);
}

const Card *TenyearGueCard::validate(CardUseStruct &cardUse) const
{
    ServerPlayer *source = cardUse.from;
    Room *room = source->getRoom();
    if (room->hasCurrent())
        room->addPlayerMark(source, "tenyeargue_used-Clear");

    if (source->isKongcheng()) return NULL;

    QString str = user_string;
    if ((user_string.contains("Slash") || user_string.contains("slash")) &&
         Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
        QStringList slashs = Sanguosha->getSlashNames();
        if (slashs.isEmpty())
            slashs << "slash";
        str = room->askForChoice(source, "tenyeargue_slash", slashs.join("+"));
    }

    room->showAllCards(source);
    int num = 0;
    foreach (const Card *c, source->getHandcards()) {
        if (c->isKindOf("Slash") || c->isKindOf("Jink")) {
            num++;
            if (num > 1)
                break;
        }
    }
    if (num > 1) return NULL;

    Card *c = Sanguosha->cloneCard(str);
    if (!c) return NULL;
    c->setSkillName("tenyeargue");
	c->deleteLater();
    if (source->isLocked(c)) return NULL;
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
        if (slashs.isEmpty())
            slashs << "slash";
        str = room->askForChoice(user, "tenyeargue_slash", slashs.join("+"));
    } else if (user_string.contains("Jink") || user_string.contains("jink"))
        str = "jink";

    room->showAllCards(user);
    int num = 0;
    foreach (const Card *c, user->getHandcards()) {
        if (c->isKindOf("Slash") || c->isKindOf("Jink")) {
            num++;
            if (num > 1)
                break;
        }
    }
    if (num > 1) return NULL;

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
        bool current = false;
        foreach (const Player *p, player->getAliveSiblings()) {
            if (p->getPhase() != Player::NotActive) {
                current = true;
                break;
            }
        }
        return current && !player->isKongcheng() && Slash::IsAvailable(player) && player->getPhase() == Player::NotActive &&
                player->getMark("tenyeargue_used-Clear") <= 0;
    }

    bool isEnabledAtResponse(const Player *player, const QString &pattern) const
    {
        bool current = false;
        foreach (const Player *p, player->getAliveSiblings()) {
            if (p->getPhase() != Player::NotActive) {
                current = true;
                break;
            }
        }
        return current && !player->isKongcheng() && player->getPhase() == Player::NotActive && player->getMark("tenyeargue_used-Clear") <= 0 &&
                ((pattern.contains("Jink") || pattern.contains("jink")) || pattern.contains("Slash") || pattern.contains("slash"));
    }

    const Card *viewAs() const
    {
        if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE ||
                Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
            TenyearGueCard *c = new TenyearGueCard;
            c->setUserString(Sanguosha->currentRoomState()->getCurrentCardUsePattern());
            return c;
        }

        const Card *c = Self->tag.value("tenyeargue").value<const Card *>();
        if (c) {
            Card *cc = Sanguosha->cloneCard(c->objectName());
            cc->deleteLater();
            cc->setSkillName("tenyeargue");
            if (cc->isAvailable(Self)) {
                TenyearGueCard *c = new TenyearGueCard;
                c->setUserString(c->objectName());
                return c;
            }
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
                if (x != 1)
                    room->setCardFlag(slash, "tenyearsigong_jinkNum_" + QString::number(x));
                if (p->canSlash(player, slash, false))
                    room->useCard(CardUseStruct(slash, p, player));
            }
        } else if (event == DamageDone){
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.card || !damage.card->isKindOf("Slash")) return false;
            if (damage.card->getSkillName() == objectName() || damage.card->hasFlag("tenyearsigong_used_slash")) {
                QString name = QString();
                foreach (QString flag, damage.card->getFlags()) {
                    if (!flag.startsWith("tenyearsigong_useFrom_")) continue;
                    QStringList flags = flag.split("_");
                    if (flags.length() != 3) continue;
                    name = flags.last();
                    break;
                }
                if (name.isEmpty()) return false;
                ServerPlayer *from = room->findChild<ServerPlayer *>(name);
                if (from && from->isAlive())
                    room->setPlayerMark(from, "tenyearsigongWuxiao_lun", 1);
            }
        } else if (event == ConfirmDamage) {
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.card || !damage.card->isKindOf("Slash")) return false;
            if (damage.card->getSkillName() == objectName() || damage.card->hasFlag("tenyearsigong_used_slash")) {
                damage.damage++;
                data = QVariant::fromValue(damage);
            }
        } else if (event == CardEffected) {
            CardEffectStruct effect = data.value<CardEffectStruct>();
            if (!effect.card->isKindOf("Slash")) return false;
            QString x_str = QString();
            foreach (QString flag, effect.card->getFlags()) {
                if (!flag.startsWith("tenyearsigong_jinkNum_")) continue;
                QStringList flags = flag.split("_");
                if (flags.length() != 3) continue;
                x_str = flags.last();
                break;
            }
            if (x_str.isEmpty()) return false;
            bool ok;
            int x = x_str.toInt(&ok);
            if (ok) {
                effect.offset_num = x;
                data = QVariant::fromValue(effect);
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
        if (!room->hasCurrent()) return false;
        ServerPlayer *current = room->getCurrent();

        ServerPlayer *who = NULL;
        const Card *c = NULL;

        if (event == CardUsed) {
            CardUseStruct use = data.value<CardUseStruct>();
            //if (use.card->isKindOf("SkillCard")) return false;
            who = use.who;
            c = use.whocard;
        } else {
            CardResponseStruct res = data.value<CardResponseStruct>();
            if (res.m_isRetrial) return false;  //不加改判会崩，不知为啥
            //if (res.m_card->isKindOf("SkillCard")) return false;
            who = res.m_who;
            c = res.m_toCard;
        }

        if (!who || !c || current != who || room->getCardUser(c) != who || c->isKindOf("SkillCard")) return false;
        room->setPlayerMark(who, "tenyearsigong_xiangying-Clear", 1);
        return false;
    }
};

class TenyearLuochong : public TriggerSkill
{
public:
    TenyearLuochong() : TriggerSkill("tenyearluochong")
    {
        events << RoundStart;
        waked_skills = "#tenyearluochong-fake-move";
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        int all_num = 4 - player->getMark("&tenyearluochong_debuff");
        if (all_num <= 0) return false;

        bool three = false, invoke = false;
        QList<ServerPlayer *> chosen;

        while (all_num > 0) {
            if (player->isDead()) break;

            QList<ServerPlayer *> targets;
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (player->canDiscard(p, "hej") && !chosen.contains(p))
                    targets << p;
            }
            if (targets.isEmpty()) break;
            ServerPlayer *t = room->askForPlayerChosen(player, targets, objectName(),
                                 "@tenyearluochong-invoke:" + QString::number(all_num), true);
            if (!t) break;
            chosen << t;

            if (!invoke) {
                invoke = true;
                LogMessage log;
                log.type = "#InvokeSkill";
                log.from = player;
                log.arg = objectName();
                room->sendLog(log);
                room->notifySkillInvoked(player, objectName());
                player->peiyin(this);
            }

            room->doAnimate(1, player->objectName(), t->objectName());

            QList<int> cards;
            for (int i = 0; i < all_num; ++i) {
                if (t->getCardCount(true, true)<=i) break;
                int id = room->askForCardChosen(player, t, "hej", objectName(), false, Card::MethodDiscard, cards, i != 0);
                if (id < 0) break;
                cards << id;
            }

            if (!cards.isEmpty()) {
                if (cards.length() > 2)
                    three = true;
                all_num -= cards.length();
                room->throwCard(cards, objectName(), t, player);
            }
        }

        if (three && player->isAlive())
            room->addPlayerMark(player, "&tenyearluochong_debuff");
        return false;
    }
};

class TenyearAichen : public TriggerSkill
{
public:
    TenyearAichen() : TriggerSkill("tenyearaichen")
    {
        events << CardsMoveOneTime << EventPhaseChanging;
        frequency = Compulsory;
        waked_skills = "#tenyearaichen";
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        int num = room->getDrawPile().length();
        if (event == CardsMoveOneTime) {
            if (num <= 80) return false;
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.reason.m_skillName != "tenyearluochong" || move.from != player || move.reason.m_playerId != player->objectName()) return false;
            if ((move.reason.m_reason & CardMoveReason::S_MASK_BASIC_REASON) == CardMoveReason::S_REASON_DISCARD) {
                for (int i = 0; i < move.card_ids.length(); i++) {
                    Player::Place place = move.from_places.at(i);
                    if (place == Player::PlaceHand || place == Player::PlaceEquip || place == Player::PlaceDelayedTrick) {
                        room->sendCompulsoryTriggerLog(player, this);
                        player->drawCards(2, objectName());
                        return false;
                    }
                }
            }
        } else {
            if (num <= 40) return false;
            if (player->isSkipped(Player::Discard)) return false;
            if (data.value<PhaseChangeStruct>().to != Player::Discard) return false;
            room->sendCompulsoryTriggerLog(player, this);
            player->skip(Player::Discard);
        }
        return false;
    }
};

class TenyearAichenSpade : public TriggerSkill
{
public:
    TenyearAichenSpade() : TriggerSkill("#tenyearaichen")
    {
        events << CardUsed;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        if (room->getDrawPile().length() >= 40) return false;
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card || use.card->isKindOf("SkillCard") || use.card->getSuit() != Card::Spade) return false;
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->isDead() || !p->hasSkill("tenyearaichen")) continue;
            LogMessage log;
            log.from = p;
            log.arg = "tenyearaichen";
            log.type = "#TenyearAichen";
            log.arg2 = use.card->objectName();
            room->sendLog(log);
            room->notifySkillInvoked(p, "tenyearaichen");
            p->peiyin("tenyearaichen");
            use.no_respond_list << p->objectName();
            data = QVariant::fromValue(use);
        }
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
        if (c)
            discard = c->subcardsLength();
        player->drawCards(change - discard, objectName());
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
            QStringList choices;
            choices << "0" << "1" << "2" << "3" << "4" << "5" << "cancel";
            QString choice = room->askForChoice(p, objectName(), choices.join("+"), QVariant::fromValue(player));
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
            if (player->isDead()) return false;
            if (p->isDead()) continue;

            QList<int> numbers;
            foreach (QString mark, player->getMarkNames()) {
                if (!mark.startsWith("&xiangshuzk+#" + p->objectName()) || !mark.endsWith("-PlayClear") || player->getMark(mark) <= 0) continue;
                QStringList marks1 = mark.split("-");
                if (marks1.length() != 2) continue;
                QStringList marks2 = marks1.first().split("+");
                if (marks2.length() != 3) continue;
                bool ok;
                int num = marks2.last().toInt(&ok);
                if (ok)
                    numbers << num;
            }
            if (numbers.isEmpty()) continue;

            int hand = player->getHandcardNum();
            foreach (int num, numbers) {
                if (p->isDead() || player->isDead()) break;
                bool send = true;
                if (qAbs(hand - num) <= 1 && !player->isNude()) {
                    room->sendCompulsoryTriggerLog(p, "xiangshuzk", true, true);
                    send = false;
                    int id = room->askForCardChosen(p, player, "he", "xiangshuzk");
                    room->obtainCard(p, id);
                }
                if (hand == num && p->isAlive() && player->isAlive()) {
                    if (send)
                        room->sendCompulsoryTriggerLog(p, "xiangshuzk", true, true);
                    room->damage(DamageStruct("xiangshuzk", p, player));
                }
            }
        }
        return false;
    }
};



class Huizhi : public TriggerSkill
{
public:
    Huizhi() : TriggerSkill("huizhi")
    {
        events << EventPhaseEnd;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (player->getPhase() != Player::Draw || player->isKongcheng()) return false;
        if (!room->askForDiscard(player, objectName(), 99999, 1, true, false, "@huizhi-discard", ".|.|.|hand", objectName())) return false;

        int hand = player->getHandcardNum();
        foreach (ServerPlayer *p, room->getOtherPlayers(player))
            hand = qMax(hand, p->getHandcardNum());
        hand -= player->getHandcardNum();
        hand = qMax(hand, 1);
        hand = qMin(hand, 5);

        player->drawCards(hand, objectName());
        return false;
    }
};

JijiaoCard::JijiaoCard()
{
}

bool JijiaoCard::targetFilter(const QList<const Player *> &targets, const Player *, const Player *) const
{
    return targets.isEmpty();
}

void JijiaoCard::onEffect(CardEffectStruct &effect) const
{
    ServerPlayer *from = effect.from, *to = effect.to;
    Room *room = from->getRoom();

    room->removePlayerMark(from, "@jijiaoMark");
    room->doSuperLightbox(from, "jijiao");

    QList<int> dis = room->getDiscardPile(), tricks = ListV2I(from->tag["JijiaoRecord"].toList()), give;
    foreach (int id, tricks) {
        if (dis.contains(id))
            give << id;
    }
    if (give.isEmpty()) return;

    room->giveCard(from, to, give, "jijiao", true);

    QVariantList _tricks = room->getTag("JijiaoRecord").toList();
    foreach (int id, give) {
        if (room->getCardPlace(id) == Player::PlaceHand) {
            _tricks << id;
            room->setCardTip(id, "jijiao");
        }
    }
    room->setTag("JijiaoRecord", _tricks);
}

class JijiaoVS : public ZeroCardViewAsSkill
{
public:
    JijiaoVS() : ZeroCardViewAsSkill("jijiao")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getMark("@jijiaoMark") > 0;
    }

    const Card *viewAs() const
    {
        return new JijiaoCard;
    }
};

class Jijiao : public TriggerSkill
{
public:
    Jijiao() : TriggerSkill("jijiao")
    {
        events << TrickCardCanceling << EventPhaseChanging << Death << SwappedPile;
        frequency = Limited;
        limit_mark = "@jijiaoMark";
        view_as_skill = new JijiaoVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *, QVariant &data) const
    {
        if (event == TrickCardCanceling) {
            CardEffectStruct effect = data.value<CardEffectStruct>();
            return effect.card->hasFlag("jijiaoTrick");
        } else if (event == EventPhaseChanging) {
            if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
            if (!room->getTag("JijiaoMark").toBool()) return false;
            room->removeTag("JijiaoMark");
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (p->isDead() || !p->hasSkill(this) || p->getMark("@jijiaoMark") > 0) continue;
                LogMessage log;
                log.type = "#JijiaoMark";
                log.arg = "jijiao";
                log.from = p;
                room->sendLog(log);
                room->notifySkillInvoked(p, objectName());
                p->peiyin(this);
                room->setPlayerMark(p, "@jijiaoMark", 1);
            }
        } else if (event == SwappedPile) {
            if (!room->hasCurrent()) return false;
            room->setTag("JijiaoMark", true);
        } else {
            if (!room->hasCurrent()) return false;
            DeathStruct death = data.value<DeathStruct>();
            if (!death.who) return false;
            room->setTag("JijiaoMark", true);
        }
        return false;
    }
};

class JijiaoRecord : public TriggerSkill
{
public:
    JijiaoRecord() : TriggerSkill("#jijiao")
    {
        events << PreCardUsed << CardsMoveOneTime;
        frequency = Limited;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        QVariantList tricks = player->tag["JijiaoRecord"].toList();
        QVariantList _tricks = room->getTag("JijiaoRecord").toList();

        if (event == PreCardUsed) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->isVirtualCard() || !use.card->getSkillName().isEmpty() || !use.card->isNDTrick()) return false;
            int id = use.card->getEffectiveId();
            if (!tricks.contains(QVariant(id))) {
                tricks << id;
                player->tag["JijiaoRecord"] = tricks;
            }
            if (_tricks.contains(QVariant(id))) {
                room->setCardFlag(id, "jijiaoTrick");
                LogMessage log;
                log.type = "#JijiaoEffect";
                log.arg = "jijiao";
                log.arg2 = use.card->objectName();
                room->sendLog(log);
            }
        } else {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.from != player || !move.from_places.contains(Player::PlaceHand)) return false;
            if ((move.reason.m_reason & CardMoveReason::S_MASK_BASIC_REASON) == CardMoveReason::S_REASON_DISCARD) {
                for (int i = 0; i < move.card_ids.length(); i++) {
                    if (move.from_places.at(i) != Player::PlaceHand) continue;
                    int id = move.card_ids.at(i);
                    if (!Sanguosha->getCard(id)->isNDTrick()) continue;
                    if (tricks.contains(QVariant(id))) continue;
                    tricks << id;
                }
                player->tag["JijiaoRecord"] = tricks;
            }

            for (int i = 0; i < move.card_ids.length(); i++) {
                if (move.from_places.at(i) != Player::PlaceHand) continue;
                int id = move.card_ids.at(i);
                if (!_tricks.contains(QVariant(id))) continue;
                _tricks.removeOne(id);
            }
            room->setTag("JijiaoRecord", _tricks);
        }
        return false;
    }
};


LibangCard::LibangCard()
{
}

bool LibangCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.length() < 2 && !to_select->isNude() && to_select != Self;
}

bool LibangCard::targetsFeasible(const QList<const Player *> &targets, const Player *) const
{
    return targets.length() == 2;
}

void LibangCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const
{
    QList<const Card *> gets;
    foreach (ServerPlayer *p, targets) {
        if (source->isDead()) return;
        if (p->isNude()) continue;
        int id = room->askForCardChosen(source, p, "he", "libang");
        room->obtainCard(source, id, false);

        gets << Sanguosha->getCard(id);

        if (source->isAlive() && source->hasCard(id))
            room->showCard(source, id);
    }

    if (source->isDead()) return;

    JudgeStruct judge;
    judge.pattern = ".";
    judge.reason = "libang";
    judge.who = source;
    judge.play_animation = false;
    room->judge(judge);

    if (source->isDead()) return;

    QString color = judge.pattern;
    int same = 0;

    foreach (const Card *c, gets) {
        if (c->getColorString() == color)
            same++;
    }

    if (same == 0) {
        if (source->getCardCount() < 2) {
            room->loseHp(HpLostStruct(source, 1, "libang", source));
            return;
        }

        QList<ServerPlayer *> new_targets;
        foreach (ServerPlayer *p, targets) {
            if (p->isAlive())
                new_targets << p;
        }
        if (new_targets.isEmpty()) {
            room->loseHp(HpLostStruct(source, 1, "libang", source));
            return;
        }

        QList<int> card_ids = source->handCards() + source->getEquipsId(), give;
        int n = 0;
        ServerPlayer *to = NULL;
        while (n < 2) {
            if (card_ids.isEmpty()) break;
            CardsMoveStruct move = room->askForYijiStruct(source, card_ids, "libang", false, false, n == 0, 2 - n, new_targets,
                                            CardMoveReason(), "@libang-give", false, false);
            if (move.card_ids.isEmpty() || !move.to)
                break;
            n+= move.card_ids.length();
            new_targets.clear();
            to = (ServerPlayer *)move.to;
            new_targets << to;
            foreach (int id, move.card_ids) {
                card_ids.removeOne(id);
                give << id;
            }
        }
        if (n < 2)
            room->loseHp(HpLostStruct(source, 1, "libang", source));
        else
            room->giveCard(source, to, give, "libang");
    } else {
        if (room->getCardPlace(judge.card->getEffectiveId()) == Player::DiscardPile)
            source->obtainCard(judge.card);
        if (source->isDead()) return;

        Slash *slash = new Slash(Card::NoSuit, 0);
        slash->setSkillName("_libang");
        slash->deleteLater();

        QList<ServerPlayer *> new_targets;
        foreach (ServerPlayer *p, targets) {
            if (p->isAlive() && source->canSlash(p, slash, false))
                new_targets << p;
        }
        if (new_targets.isEmpty()) return;

        try {
            room->setPlayerFlag(source, "slashTargetFix");
            foreach (ServerPlayer *p, targets) {
                room->setPlayerFlag(p, "SlashAssignee");
                room->setPlayerFlag(p, "libangTarget");
            }

            if (!room->askForUseCard(source, "@@libang!", "@libang")) {
                room->setPlayerFlag(source, "-slashTargetFix");
                foreach (ServerPlayer *p, targets) {
                    room->setPlayerFlag(p, "-SlashAssignee");
                    room->setPlayerFlag(p, "-libangTarget");
                }
                ServerPlayer *to = new_targets.at(qrand() % new_targets.length());
                room->useCard(CardUseStruct(slash, source, to), true);
            } else {
                foreach (ServerPlayer *p, targets)
                    room->setPlayerFlag(p, "-libangTarget");
            }
        }
        catch (TriggerEvent triggerEvent) {
            if (triggerEvent == TurnBroken || triggerEvent == StageChange) {
                foreach (ServerPlayer *p, targets)
                    room->setPlayerFlag(p, "-libangTarget");
            }
        }
    }
}

class LibangVS : public ViewAsSkill
{
public:
    LibangVS() : ViewAsSkill("libang")
    {
        response_pattern = "@@libang!";
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_PLAY)
            return selected.length() < 1 && !Self->isJilei(to_select);
        return false;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("LibangCard");
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_PLAY) {
            if (cards.isEmpty()) return NULL;
            LibangCard *c = new LibangCard;
            c->addSubcards(cards);
            return c;
        } else {
            //if (!cards.isEmpty()) return NULL;
            QString pattern = Sanguosha->currentRoomState()->getCurrentCardUsePattern();
            if (pattern == "@@libang!") {
                Slash *slash = new Slash(Card::NoSuit, 0);
                slash->setSkillName("_libang");
                return slash;
            }
        }
        return NULL;
    }
};

class Libang : public TriggerSkill
{
public:
    Libang() : TriggerSkill("libang")
    {
        events << FinishJudge;
        view_as_skill = new LibangVS;
        waked_skills = "#libang";
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent, Room *, ServerPlayer *, QVariant &data) const
    {
        JudgeStruct *judge = data.value<JudgeStruct *>();
        if (judge->reason != objectName()) return false;
        judge->pattern = judge->card->getColorString();
        return false;
    }
};

class LibangTargetMod : public TargetModSkill
{
public:
    LibangTargetMod() : TargetModSkill("#libang")
    {
        frequency = NotFrequent;
    }

    int getDistanceLimit(const Player *, const Card *card, const Player *to) const
    {
        if (card->getSkillName() == "libang" && to && to->hasFlag("libangTarget"))
            return 1000;
        else
            return 0;
    }
};

class Wujie : public TriggerSkill
{
public:
    Wujie() : TriggerSkill("wujie")
    {
        events << CardUsed;
        frequency = Compulsory;
        waked_skills = "#wujie";
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.card->isKindOf("SkillCard") || use.card->isRed() || use.card->isBlack() || !use.m_addHistory) return false;
        LogMessage log;
        log.type = "#WujieNoSuit";
        log.from = player;
        log.arg = objectName();
        log.arg2 = use.card->objectName();
        room->sendLog(log);
        room->notifySkillInvoked(player, objectName());
        player->peiyin(this);
        room->addPlayerHistory(player, use.card->getClassName(), -1);
        use.m_addHistory = false;
        data = QVariant::fromValue(use);
        return false;
    }
};

class WujieTargetMod : public TargetModSkill
{
public:
    WujieTargetMod() : TargetModSkill("#wujie")
    {
        pattern = "^SkillCard";
    }

    int getResidueNum(const Player *from, const Card *card, const Player *) const
    {
        if (from->hasSkill("wujie") && !card->isBlack() && !card->isRed())
            return 1;
        else
            return 0;
    }

    int getDistanceLimit(const Player *from, const Card *card, const Player *) const
    {
        if (from->hasSkill("wujie") && !card->isBlack() && !card->isRed())
            return 1000;
        else
            return 0;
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
        waked_skills = "#qiangzhizh-fake-move";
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

SP7Package::SP7Package()
    : Package("sp7")
{
    General *panghui = new General(this, "panghui", "wei", 5);
    panghui->addSkill(new Yiyong);

    General *yuejiu = new General(this, "yuejiu", "qun", 4);
    yuejiu->addSkill(new Cuijin);



    General *tenyear_zhaotongzhaoguang = new General(this, "tenyear_zhaotongzhaoguang", "shu", 4);
    tenyear_zhaotongzhaoguang->addSkill("yizan");
    tenyear_zhaotongzhaoguang->addSkill(new TenyearQingren);
    tenyear_zhaotongzhaoguang->addSkill(new TenyearQingrenRecord);
    tenyear_zhaotongzhaoguang->addSkill(new TenyearLongyuan);

    General *shiyi = new General(this, "shiyi", "wu", 3);
    shiyi->addSkill(new Cuichuan);
    shiyi->addSkill(new Zhengxu);

    General *dongguiren = new General(this, "dongguiren", "qun", 3, false);
    dongguiren->addSkill(new Lianzhi);
    dongguiren->addSkill(new LianzhiTarget);
    dongguiren->addSkill(new LianzhiDeath);
    dongguiren->addSkill(new Lingfang);
    dongguiren->addSkill(new Fengying);


    General *sunlang = new General(this, "sunlang", "shu", 4);
    sunlang->addSkill(new Tingxian);
    sunlang->addSkill(new Benshi);
    sunlang->addSkill(new BenshiRange);



    General *liupi = new General(this, "liupi", "qun", 4);
    liupi->addSkill(new Juying);
    liupi->addSkill(new JuyingClear);
    liupi->addSkill(new JuyingTargetMod);



    General *furongfuqian = new General(this, "furongfuqian", "shu", 6);
    furongfuqian->setStartHp(4);
    furongfuqian->addSkill(new TenyearXuewei);
    furongfuqian->addSkill(new TenyearXueweiEffect);
    furongfuqian->addSkill(new TenyearYuguan);

    General *tenyear_huojun = new General(this, "tenyear_huojun", "shu", 4);
    tenyear_huojun->addSkill(new TenyearGue);
    tenyear_huojun->addSkill(new TenyearSigong);
    tenyear_huojun->addSkill(new TenyearSigongRecord);

    General *tenyear_tengfanglan = new General(this, "tenyear_tengfanglan", "wu", 3, false);
    tenyear_tengfanglan->addSkill(new TenyearLuochong);
    tenyear_tengfanglan->addSkill(new FakeMoveSkill("tenyearluochong"));
    tenyear_tengfanglan->addSkill(new TenyearAichen);
    tenyear_tengfanglan->addSkill(new TenyearAichenSpade);



    General *qinlang = new General(this, "qinlang", "wei", 4);
    qinlang->addSkill(new Haochong);
    qinlang->addSkill(new Jinjin);

    General *qiaorui = new General(this, "qiaorui", "qun", 4);
    qiaorui->addSkill(new Aishou);
    qiaorui->addSkill(new Saowei);


    General *zhangkai = new General(this, "zhangkai", "qun", 4);
    zhangkai->addSkill(new XiangshuZK);
    zhangkai->addSkill(new XiangshuZKEffect);


    General *zhangjinyun = new General(this, "zhangjinyun", "shu", 3, false);
    zhangjinyun->addSkill(new Huizhi);
    zhangjinyun->addSkill(new Jijiao);
    zhangjinyun->addSkill(new JijiaoRecord);


    General *mengda = new General(this, "mengda", "wei", 4);
    mengda->addSkill(new Libang);
    mengda->addSkill(new LibangTargetMod);
    mengda->addSkill(new Wujie);
    mengda->addSkill(new WujieTargetMod);

    General *zhenghun = new General(this, "zhenghun", "wei", 3);
    zhenghun->addSkill(new QiangzhiZH);
    zhenghun->addSkill(new FakeMoveSkill("qiangzhizh"));
    zhenghun->addSkill(new Pitian);
    zhenghun->addSkill(new PitianKeep);

    General *xianglang = new General(this, "xianglang", "shu", 3);
    xianglang->addSkill(new Kanji);

    addMetaObject<CuichuanCard>();
    addMetaObject<FengyingCard>();
    addMetaObject<TenyearGueCard>();
    addMetaObject<JijiaoCard>();
    addMetaObject<LibangCard>();
    addMetaObject<QiangzhiZHCard>();
    addMetaObject<KanjiCard>();

    skills << new Zuojian << new Shouze;
}

ADD_PACKAGE(SP7)