#include "sp7.h"
#include "settings.h"
#include "skill.h"
#include "standard.h"
#include "client.h"
#include "clientplayer.h"
#include "clientstruct.h"
#include "engine.h"
#include "maneuvering.h"
#include "util.h"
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
            log.card_str = IntList2StringList(handcards).join("+");
            room->sendLog(log);

            room->doBroadcastNotify(QSanProtocol::S_COMMAND_SHOW_ALL_CARDS, gongxinArgs);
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
        log.card_str = IntList2StringList(player_to_discard).join("+");
        room->sendLog(log);

        log.from = to;
        log.card_str = IntList2StringList(to_to_discard).join("+");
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

class JuemanVS : public ZeroCardViewAsSkill
{
public:
    JuemanVS() : ZeroCardViewAsSkill("jueman")
    {
        response_pattern = "@@jueman!";
    }

    const Card *viewAs() const
    {
        QString name = Self->property("JuemanCardName").toString();
        if (name.isEmpty()) return NULL;
        Card *c = Sanguosha->cloneCard(name, Card::NoSuit, 0);
        if (!c) return NULL;
        c->setSkillName("_jueman");
        return c;
    }
};

class Jueman : public TriggerSkill
{
public:
    Jueman() : TriggerSkill("jueman")
    {
        events << EventPhaseChanging;
        frequency = Compulsory;
        waked_skills = "#jueman";
        view_as_skill = new JuemanVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;

        ServerPlayer *first = room->getTag("JuemanFirstUser").value<ServerPlayer *>();
        ServerPlayer *second = room->getTag("JuemanSecondUser").value<ServerPlayer *>();
        const Card *card = room->getTag("JuemanThirdCard").value<const Card *>();

        room->removeTag("JuemanFirstUser");
        room->removeTag("JuemanSecondUser");
        room->removeTag("JuemanThirdCard");

        if (!first || !second) return false;

        try {
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (p->isDead() || !p->hasSkill(this)) continue;
                if (first != p && second != p) {
                    if (!card) continue;
                    if (!card->isAvailable(p)) continue;

                    Card *c = Sanguosha->cloneCard(card->objectName(), Card::NoSuit, 0);
                    if (!c) continue;
                    c->setSkillName("_jueman");
                    c->deleteLater();

                    if (!c->targetFixed()) {
                        bool invoke = false;
                        foreach (ServerPlayer *pp, room->getAllPlayers()) {
                            if (p->canUse(c, pp, true)) {
                                invoke = true;
                                break;
                            }
                        }
                        if (!invoke) continue;
                    }

                    room->sendCompulsoryTriggerLog(p, this);

                    room->setPlayerProperty(p, "JuemanCardName", card->objectName());
                    const Card *jueman = room->askForUseCard(p, "@@jueman!", "@jueman:" + card->objectName());
                    //room->setPlayerProperty(p, "JuemanCardName", QString());

                    if (!jueman) {
                        if (c->targetFixed())
                            room->useCard(CardUseStruct(c, p, p), true);
                        else {
                            QList<ServerPlayer *> targets;
                            foreach (ServerPlayer *pp, room->getAllPlayers()) {
                                if (p->canUse(c, pp, true))
                                    targets << pp;
                            }
                            if (targets.isEmpty()) continue;
                            ServerPlayer *target = targets.at(qrand() % targets.length());
                            room->useCard(CardUseStruct(c, p, target), true);
                        }
                    }
                } else if ((first == p && second != p) || (first != p && second == p)) {
                    room->sendCompulsoryTriggerLog(p, this);
                    p->drawCards(1, objectName());
                }
            }

            room->removeTag("JuemanFirstUser");  //上述流程使用的牌也会被记录，需要清除tag
            room->removeTag("JuemanSecondUser");
            room->removeTag("JuemanThirdCard");
        }
        catch (TriggerEvent triggerEvent) {
            if (triggerEvent == TurnBroken || triggerEvent == StageChange) {
                room->removeTag("JuemanFirstUser");
                room->removeTag("JuemanSecondUser");
                room->removeTag("JuemanThirdCard");
            }
            throw triggerEvent;
        }
        return false;
    }
};

class JuemanRecord : public TriggerSkill
{
public:
    JuemanRecord() : TriggerSkill("#jueman")
    {
        events << PreCardUsed << PreCardResponded;
        frequency = Compulsory;
        global = true;
    }

    int getPriority(TriggerEvent) const
    {
        return 5;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        const Card *c = NULL;
        if (event == PreCardUsed)
            c = data.value<CardUseStruct>().card;
        else {
            CardResponseStruct res = data.value<CardResponseStruct>();
            if (!res.m_isUse) return false;
            c = res.m_card;
        }
        if (!c || !c->isKindOf("BasicCard")) return false;

        ServerPlayer *first = room->getTag("JuemanFirstUser").value<ServerPlayer *>();
        ServerPlayer *second = room->getTag("JuemanSecondUser").value<ServerPlayer *>();
        const Card *card = room->getTag("JuemanThirdCard").value<const Card *>();

        if (!first) {
            room->setTag("JuemanFirstUser", QVariant::fromValue(player));
            return false;
        }

        if (!second) {
            room->setTag("JuemanSecondUser", QVariant::fromValue(player));
            return false;
        }

        if (!card)
            room->setTag("JuemanThirdCard", QVariant::fromValue(c));
        return false;
    }
};

XiaosiCard::XiaosiCard()
{
}

bool XiaosiCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && !to_select->isKongcheng() && Self != to_select;
}

void XiaosiCard::onEffect(const CardEffectStruct &effect) const
{
    ServerPlayer *from = effect.from, *to = effect.to;
    if (to->isKongcheng()) return;

    Room *room = from->getRoom();
    int subcard = subcards.first(), to_id = -1;

    QList<int> basics;
    foreach (int id, to->handCards() + to->getEquipsId()) {
        if (Sanguosha->getCard(id)->isKindOf("BasicCard") && to->canDiscard(to, id))
            basics << id;
    }
    if (!basics.isEmpty()) {
        to->tag["XiaosiFrom"] = QVariant::fromValue(from);
        const Card *dis = room->askForDiscard(to, "xiaosi", 1, 1, false, true, "@xiaosi-discard", "BasicCard");
        to->tag.remove("XiaosiFrom");

        if (!dis) {
            to_id = basics.at(qrand() % basics.length());
            room->throwCard(to_id, to);
        } else
            to_id = dis->getEffectiveId();
    }

    basics.clear();
    basics << subcard;
    if (to_id > -1)
        basics << to_id;

    try {
        while (!basics.isEmpty()) {
            if (from->isDead()) break;

            room->setPlayerProperty(from, "XiaosiCards", IntList2StringList(basics).join("+"));

            foreach (int id, basics)
                room->notifyMoveToPile(from, QList<int>() << id, "xiaosi", room->getCardPlace(id), true);

            const Card *c = room->askForUseCard(from, "@@xiaosi", "@xiaosi");

            foreach (int id, basics)
                room->notifyMoveToPile(from, QList<int>() << id, "xiaosi", room->getCardPlace(id), false);

            room->setPlayerProperty(from, "XiaosiCards", QString());

            if (!c) break;

            int id  = c->getSubcards().first();
            basics.removeOne(id);

            const Card *card = Sanguosha->getCard(id);
            if (card->targetFixed())
                room->useCard(CardUseStruct(card, from, from));
            else {
                QList<ServerPlayer *> targets;
                foreach (ServerPlayer *p, room->getAlivePlayers()) {
                    if (p->hasFlag("xiaosiTarget")) {
                        room->setPlayerFlag(p, "-xiaosiTarget");
                        targets << p;
                    }
                }
                if (targets.isEmpty()) break;
                room->useCard(CardUseStruct(card, from, targets));
            }
        }
    }
    catch (TriggerEvent triggerEvent) {
        if (triggerEvent == TurnBroken || triggerEvent == StageChange)
            room->setPlayerProperty(from, "XiaosiCards", QString());
        throw triggerEvent;
    }

    if (to_id < 0)
        from->drawCards(1, "xiaosi");
}

XiaosiUseCard::XiaosiUseCard()
{
    will_throw = false;
    handling_method = Card::MethodNone;
    mute = true;
    m_skillName = "xiaosi";
}

bool XiaosiUseCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    const Card *c = Sanguosha->getCard(subcards.first());
    return c->targetFilter(targets, to_select, Self) && !Self->isProhibited(to_select, c, targets);
}

bool XiaosiUseCard::targetsFeasible(const QList<const Player *> &targets, const Player *Self) const
{
    const Card *c = Sanguosha->getCard(subcards.first());
    return c->targetsFeasible(targets, Self);
}

void XiaosiUseCard::onUse(Room *room, const CardUseStruct &card_use) const
{
    const Card *c = Sanguosha->getCard(subcards.first());
    if (c->targetFixed()) return;

    foreach (ServerPlayer *p, card_use.to)
        room->setPlayerFlag(p, "xiaosiTarget");
}

class Xiaosi : public OneCardViewAsSkill
{
public:
    Xiaosi() : OneCardViewAsSkill("xiaosi")
    {
        expand_pile = "#xiaosi";
        response_pattern = "@@xiaosi";
        waked_skills = "#xiaosi";
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("XiaosiCard");
    }

    bool viewFilter(const Card *to_select) const
    {
        if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_PLAY) {
            return !Self->isJilei(to_select) && to_select->isKindOf("BasicCard");
        } else {
            QString pattern = Sanguosha->currentRoomState()->getCurrentCardUsePattern();
            if (pattern == "@@xiaosi")
                return to_select->isAvailable(Self) && Self->getPile("#xiaosi").contains(to_select->getEffectiveId());
        }
        return false;
    }

    const Card *viewAs(const Card *originalCard) const
    {
        if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_PLAY) {
            XiaosiCard *card = new XiaosiCard;
            card->addSubcard(originalCard);
            return card;
        } else {
            QString pattern = Sanguosha->currentRoomState()->getCurrentCardUsePattern();
            if (pattern == "@@xiaosi") {
                XiaosiUseCard *card = new XiaosiUseCard;
                card->addSubcard(originalCard);
                return card;
            }
        }
        return NULL;
    }
};

class XiaosiTargetMod : public TargetModSkill
{
public:
    XiaosiTargetMod() : TargetModSkill("#xiaosi")
    {
        frequency = NotFrequent;
        pattern = "BasicCard";
    }

    int getResidueNum(const Player *from, const Card *card, const Player *) const
    {
        if (from->getPile("#xiaosi").contains(card->getEffectiveId()))
            return 1000;
        else
            return 0;
    }

    int getDistanceLimit(const Player *from, const Card *card, const Player *) const
    {
        if (from->getPile("#xiaosi").contains(card->getEffectiveId()))
            return 1000;
        else
            return 0;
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

    bool onPhaseChange(ServerPlayer *player) const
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
        global = true;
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

            room->doSuperLightbox("tenyear_zhaotongzhaoguang", "tenyearlongyuan");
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

void CuichuanCard::onEffect(const CardEffectStruct &effect) const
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
        events << CardFinished;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isBlack() || use.card->isKindOf("SkillCard")) return false;
        foreach (ServerPlayer *player, room->getAllPlayers()) {
            if (player->isDead() || !player->hasSkill(this)) continue;

            if (player == use.from) {
                bool effected = false;
                foreach (ServerPlayer *p, use.to) {
                    if (p == use.from) continue;
                    if (use.card->hasFlag(QString("NonSkillNullify_%1").arg(p->objectName()))) continue;
                    if (use.nullified_list.contains(p->objectName())) continue;
                    effected = true;
                    break;
                }
                if (effected) {
                    room->sendCompulsoryTriggerLog(player, this);
                    player->gainMark("&dgrlzjiao");
                }
            } else if (player != use.from && use.to.contains(player)) {
                if (use.card->hasFlag(QString("NonSkillNullify_%1").arg(player->objectName()))) continue;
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
        return !player->hasUsed("FengyingCard");
    }

    bool isEnabledAtResponse(const Player *player, const QString &pattern) const
    {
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

    bool onPhaseChange(ServerPlayer *player) const
    {
        Room *room = player->getRoom();
        QStringList names;
        QList<int> dispile = room->getDiscardPile();
        foreach (int id, dispile) {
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
            p->peiyin(this);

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

    bool onPhaseChange(ServerPlayer *player) const
    {
        if (player->getPhase() != Player::Finish) return false;
        if (player->getMark("&dgrlzjiao") <= 0) return false;

        Room *room = player->getRoom();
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

JingzaoCard::JingzaoCard()
{
}

bool JingzaoCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && to_select != Self && to_select->getMark("jingzao_target-PlayClear") <= 0;
}

void JingzaoCard::getCards(ServerPlayer *player, QList<int> card_ids) const
{
    Room *room = player->getRoom();
    QList<int> ids = card_ids, dummy_ids;

    while (!card_ids.isEmpty()) {
        int id = card_ids.at(qrand() % card_ids.length());
        dummy_ids << id;
        card_ids.removeOne(id);

        const Card *c = Sanguosha->getCard(id);
        foreach (int id, card_ids) {
            if (Sanguosha->getCard(id)->sameNameWith(c))
                card_ids.removeOne(id);
        }
    }
    if (!dummy_ids.isEmpty()) {
        DummyCard *dummy = new DummyCard(dummy_ids);
        room->obtainCard(player, dummy);
        delete dummy;
    }

    if (room->hasCurrent())
        room->addPlayerMark(player, "jingzao_wuxiao-Clear");

    DummyCard *to_throw = new DummyCard;
    foreach (int id, ids) {
        if (dummy_ids.contains(id)) continue;
        to_throw->addSubcard(id);
    }
    if (to_throw->subcardsLength() > 0) {
        CardMoveReason reason(CardMoveReason::S_REASON_NATURAL_ENTER, player->objectName(), "jingzao", QString());
        room->throwCard(to_throw, reason, NULL);
    }
    delete to_throw;
}

void JingzaoCard::onEffect(const CardEffectStruct &effect) const
{
    ServerPlayer *from = effect.from, *to = effect.to;

    Room *room = from->getRoom();
    room->addPlayerMark(to, "jingzao_target-PlayClear");

    int num = qMax(3, 3 + from->getMark("&jingzao_show-Clear"));
    QList<int> shows = room->showDrawPile(from, num, "jingzao");
    if (shows.isEmpty()) return;

    QStringList patterns;
    foreach (int id, shows) {
        QString classname = Sanguosha->getCard(id)->getClassName();
        if (!classname.isEmpty() && !patterns.contains(classname))
            patterns << classname;
    }
    if (patterns.isEmpty()) {
        getCards(from, shows);
        return;
    }

    if (to->isAlive() && room->askForDiscard(to, "jingzao", 1, 1, true, true, "@jingzao-discard", patterns.join(","))) {
        if (room->hasCurrent())
            room->addPlayerMark(from, "&jingzao_show-Clear");

        DummyCard *dummy = new DummyCard(shows);
        CardMoveReason reason(CardMoveReason::S_REASON_NATURAL_ENTER, from->objectName(), "jingzao", QString());
        room->throwCard(dummy, reason, NULL);
        delete dummy;
    } else
        getCards(from, shows);
}

class Jingzao : public ZeroCardViewAsSkill
{
public:
    Jingzao() : ZeroCardViewAsSkill("jingzao")
    {
    }

    const Card *viewAs() const
    {
        return new JingzaoCard;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getMark("jingzao_wuxiao-Clear") <= 0;
    }
};

class Enyu : public TriggerSkill
{
public:
    Enyu() : TriggerSkill("enyu")
    {
        events << TargetConfirmed;
        frequency = Compulsory;
        global = true;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.to.contains(player)) return false;

        if (use.card->isKindOf("BasicCard") || use.card->isNDTrick()) {
            QString name = use.card->objectName();
            if (use.card->isKindOf("Slash"))
                name = "slash";

            if (player->getMark("enyu_target_" + name + "-Clear") > 0) {
                if (use.from != player && player->hasSkill(this)) {
                    room->sendCompulsoryTriggerLog(player, this);
                    use.nullified_list << player->objectName();
                    data = QVariant::fromValue(use);
                }
            } else
                room->setPlayerMark(player, "enyu_target_" + name + "-Clear", 1);
        }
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

class Wumei : public TriggerSkill
{
public:
    Wumei() : TriggerSkill("wumei")
    {
        events << EventPhaseChanging << EventPhaseStart << TurnStart;
        waked_skills = "#wumei";
    }

    int getPriority(TriggerEvent triggerEvent) const
    {
        if (triggerEvent == TurnStart)
            return 0;
        return TriggerSkill::getPriority(triggerEvent);
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseChanging) {
            if (data.value<PhaseChangeStruct>().to == Player::NotActive) {
                if (!room->getTag("WumeiExtraTurn_" + player->objectName()).toBool()) return false;
                room->removeTag("WumeiExtraTurn_" + player->objectName());

                foreach (ServerPlayer *p, room->getAllPlayers()) {
                    int hp = p->getMark("wumeiHP-Clear");
                    hp = qMin(p->getMaxHp(), hp);
                    room->setPlayerProperty(p, "hp", hp);
                }
            }
        } else if (event == EventPhaseStart) {
            if (!room->getTag("WumeiExtraTurn_" + player->objectName()).toBool()) return false;
            if (player->getPhase() != Player::RoundStart) return false;
            foreach (ServerPlayer *p, room->getAllPlayers())
                room->setPlayerMark(p, "wumeiHP-Clear", p->getHp());
        } else if (event == TurnStart) {  //尝试过载change.to == Player::RoundStart时询问技能，结果兵和乐出了bug：如果对自己用，两个回合对应的阶段都跳过了
            if (player->isDead() || !player->faceUp() || !player->hasSkill(this) || player->getMark("wumeiUsed_lun") > 0) return false;
            ServerPlayer *t = room->askForPlayerChosen(player, room->getAllPlayers(), objectName(), "@wumei-target", true, true);
            if (!t) return false;
            player->peiyin(this);
            room->addPlayerMark(player, "wumeiUsed_lun");
            room->setTag("WumeiExtraTurn_" + t->objectName(), true);
            t->gainAnExtraTurn();
        }
        return false;
    }
};

class Zhanmeng : public TriggerSkill
{
public:
    Zhanmeng() : TriggerSkill("zhanmeng")
    {
        events << CardUsed << CardResponded;
        waked_skills = "#zhanmeng,#zhanmeng-record";
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!room->hasCurrent()) return false;

        const Card *c = NULL;
        if (event == CardUsed)
            c = data.value<CardUseStruct>().card;
        else {
            CardResponseStruct res = data.value<CardResponseStruct>();
            if (!res.m_isUse) return false;
            c = res.m_card;
        }
        if (!c || c->isKindOf("SkillCard")) return false;

        int last_turn = room->getTag("Global_AllTurnsNum").toInt() - 1;
        QString turn = QString::number(last_turn), name = c->objectName();
        QStringList used_names = room->getTag("ZhanmengRecord_" + turn).toStringList(), choices;
        if (c->isKindOf("Slash"))
            name = "slash";

        if (!used_names.contains(name) && last_turn > 0 && player->getMark("zhanmeng_last-Clear") <= 0)
            choices << "last";

        if (player->getMark("zhanmeng_next-Clear") <= 0)
            choices << "next";

        if (player->getMark("zhanmeng_discard-Clear") <= 0) {
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (p->isNude()) continue;
                choices << "discard";
                break;
            }
        }

        if (choices.isEmpty()) return false;
        choices << "cancel";

        QString choice = room->askForChoice(player, objectName(), choices.join("+"), data);
        if (choice == "cancel") return false;
        room->addPlayerMark(player, "zhanmeng_" + choice + "-Clear");

        LogMessage log;
        log.type = "#InvokeSkill";
        log.from = player;
        log.arg = objectName();
        room->sendLog(log);
        room->notifySkillInvoked(player, objectName());
        player->peiyin(this);

        QList<int> drawpile = room->getDrawPile(), card_ids;
        if (choice == "last") {
            foreach (int id, drawpile) {
                const Card *c = Sanguosha->getCard(id);
                if (!(c->isDamageCard() && !c->isKindOf("DelayedTrick")))
                    card_ids << id;
            }
            if (card_ids.isEmpty()) return false;
            int id = card_ids.at(qrand() % card_ids.length());
            room->obtainCard(player, id, true);
        } else if (choice == "next") {
            QString now_turn = QString::number(last_turn + 1);
            room->addPlayerMark(player, "&zhanmeng_record+" + name + "+#" + now_turn);
        } else {
            QList<ServerPlayer *> targets;
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (p->isNude()) continue;
                targets << p;
            }
            if (targets.isEmpty()) return false;

            ServerPlayer *t = room->askForPlayerChosen(player, targets, objectName(), "@zhanmeng-target");
            room->doAnimate(1, player->objectName(), t->objectName());
            const Card *discard = room->askForDiscard(t, objectName(), 2, 2, false, true, "@zhanmeng-discard");
            if (!discard) return false;

            int number = 0;
            foreach (int id, discard->getSubcards())
                number += Sanguosha->getCard(id)->getNumber();
            if (number <= 10) return false;
            room->damage(DamageStruct(objectName(), player, t, 1, DamageStruct::Fire));
        }
        return false;
    }
};

class ZhanmengEffect : public TriggerSkill
{
public:
    ZhanmengEffect() : TriggerSkill("#zhanmeng")
    {
        events << CardFinished << EventPhaseChanging;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *, QVariant &data) const
    {
        int last_turn = room->getTag("Global_AllTurnsNum").toInt() - 1;
        QString turn = QString::number(last_turn);

        if (event == CardFinished) {
            if (!room->hasCurrent()) return false;
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card || use.card->isKindOf("SkillCard")) return false;
            QString name = use.card->objectName();
            if (use.card->isKindOf("Slash"))
                name = "slash";
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                int mark = p->getMark("&zhanmeng_record+" + name + "+#" + turn);
                room->setPlayerMark(p, "&zhanmeng_record+" + name + "+#" + turn, 0);
                if (mark <= 0) continue;
                for (int i = 0; i < mark; i++) {
                    if (p->isDead()) break;
                    room->sendCompulsoryTriggerLog(p, "zhanmeng", true, true);

                    QList<int> drawpile = room->getDrawPile(), card_ids;
                    foreach (int id, drawpile) {
                        const Card *c = Sanguosha->getCard(id);
                        if (c->isDamageCard() && !c->isKindOf("DelayedTrick"))
                            card_ids << id;
                    }
                    if (card_ids.isEmpty()) continue;
                    int id = card_ids.at(qrand() % card_ids.length());
                    room->obtainCard(p, id, true);
                }
            }
        } else {
            if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
            foreach (ServerPlayer *p, room->getAllPlayers(true)) {
                foreach (QString mark, p->getMarkNames()) {
                    if (!mark.startsWith("&zhanmeng_record+") || !mark.endsWith(turn) || p->getMark(mark) == 0) continue;
                    room->setPlayerMark(p, mark, 0);
                }
            }
        }
        return false;
    }
};

class ZhanmengRecord : public TriggerSkill
{
public:
    ZhanmengRecord() : TriggerSkill("#zhanmeng-record")
    {
        events << PreCardUsed << PreCardResponded;
        global = true;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *, QVariant &data) const
    {
        if (!room->hasCurrent()) return false;

        const Card *c = NULL;
        if (event == PreCardUsed)
            c = data.value<CardUseStruct>().card;
        else {
            CardResponseStruct res = data.value<CardResponseStruct>();
            if (!res.m_isUse) return false;
            c = res.m_card;
        }
        if (!c || c->isKindOf("SkillCard")) return false;

        QString turn = QString::number(room->getTag("Global_AllTurnsNum").toInt()), name = c->objectName();
        QStringList used_names = room->getTag("ZhanmengRecord_" + turn).toStringList();
        if (c->isKindOf("Slash"))
            name = "slash";
        if (used_names.contains(name)) return false;
        used_names << name;
        room->setTag("ZhanmengRecord_" + turn, used_names);
        return false;
    }
};

class Xialei : public TriggerSkill
{
public:
    Xialei() : TriggerSkill("xialei")
    {
        events << CardsMoveOneTime;
        frequency = Frequent;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (move.from != player || move.to_place != Player::DiscardPile) return false;

        int watch = 3 - player->getMark("&xialei_watch-Clear");
        if (watch <= 0) return false;

        bool red = false;
        for (int i = 0; i < move.card_ids.length(); i++) {
            int id = move.card_ids.at(i);
            if (!Sanguosha->getCard(id)->isRed()) continue;

            if (move.reason.m_reason == CardMoveReason::S_REASON_USE || move.reason.m_reason == CardMoveReason::S_REASON_LETUSE) {
                if (move.from_places.at(i) != Player::PlaceTable)
                    continue;
            } else {
                if (move.from_places.at(i) != Player::PlaceHand && move.from_places.at(i) != Player::PlaceEquip)
                    continue;
            }

            red = true;
            break;
        }
        if (!red) return false;

        if (!player->askForSkillInvoke(this)) return false;
        player->peiyin(this);

        QList<int> watch_cards = room->getNCards(watch, false);
        //room->returnToTopDrawPile(watch_cards);

        try {
            LogMessage log;
            log.type = "$ViewDrawPile";
            log.from = player;
            log.card_str = IntList2StringList(watch_cards).join("+");
            room->sendLog(log, player);

            log.type = "#ViewDrawPile";
            log.arg = QString::number(watch_cards.length());
            room->sendLog(log, room->getOtherPlayers(player, true));

            room->fillAG(watch_cards, player);
            int id = room->askForAG(player, watch_cards, false, objectName());
            room->clearAG(player);
            room->obtainCard(player, id, false);

            watch_cards.removeOne(id);
            if (watch_cards.isEmpty()) {
                if (room->hasCurrent())
                    room->addPlayerMark(player, "&xialei_watch-Clear");
                return false;
            }

            if (player->isDead()) {
                room->returnToTopDrawPile(watch_cards);
            } else {
                room->fillAG(watch_cards, player);
                bool put = player->askForSkillInvoke("xialei_put", "xialei_put");
                room->clearAG(player);

                if (put) {
                    LogMessage mes;
                    mes.type = "$XialeiPut";
                    mes.from = player;
                    mes.card_str = IntList2StringList(watch_cards).join("+");
                    room->sendLog(mes, player);

                    mes.type = "#XialeiPut";
                    mes.arg = QString::number(watch_cards.length());
                    room->sendLog(mes, room->getOtherPlayers(player, true));

                    room->returnToEndDrawPile(watch_cards);
                    if (room->hasCurrent())
                        room->addPlayerMark(player, "&xialei_watch-Clear");
                } else {
                    room->returnToTopDrawPile(watch_cards);
                    if (room->hasCurrent())
                        room->addPlayerMark(player, "&xialei_watch-Clear");
                }
            }
        }
        catch (TriggerEvent triggerEvent) {
            if (triggerEvent == TurnBroken || triggerEvent == StageChange) {
                if (!watch_cards.isEmpty())
                    room->returnToTopDrawPile(watch_cards);
            }
        }
        return false;
    }
};

AnzhiCard::AnzhiCard()
{
    target_fixed = true;
}

void AnzhiCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    JudgeStruct judge;
    judge.pattern = ".";
    judge.play_animation = false;
    judge.reason = "anzhi";
    judge.who = source;
    room->judge(judge);

    if (source->isDead()) return;

    if (judge.pattern == "red")
        room->setPlayerMark(source, "&xialei_watch-Clear", 0);
    else if (judge.pattern == "black") {
        QList<int> enter = VariantList2IntList(room->getTag("AnzhiRecord").toList()), discardpile = room->getDiscardPile(), ids;
        foreach (int id, enter) {
            if (discardpile.contains(id))
                ids << id;
        }
        if (ids.isEmpty()) return;

        QList<ServerPlayer *> targets = room->getAllPlayers();
        if (room->getCurrent())
            targets.removeOne(room->getCurrent());
        if (targets.isEmpty()) return;

        ServerPlayer *t = room->askForPlayerChosen(source, targets, "anzhi", "@anzhi-target", true);
        if (!t) return;

        enter = VariantList2IntList(room->getTag("AnzhiRecord").toList()), discardpile = room->getDiscardPile();
        ids.clear();
        foreach (int id, enter) {
            if (discardpile.contains(id))
                ids << id;
        }
        if (ids.isEmpty()) return;

        DummyCard *dummy = new DummyCard();
        for (int i = 0; i < 2; i++) {
            if (ids.isEmpty() || source->isDead()) break;
            room->fillAG(ids, source);
            int id = room->askForAG(source, ids, false, "anzhi", QString("@anzhi-get:%1:%2").arg(t->objectName()).arg(i + 1));
            room->clearAG(source);
            ids.removeOne(id);
            dummy->addSubcard(id);
        }
        if (dummy->subcardsLength() > 0 && t->isAlive())
            room->obtainCard(t, dummy);
        delete dummy;

        if (room->hasCurrent() && source->isAlive())
            room->addPlayerMark(source, "anzhi_wuxiao-Clear");
    }
}

class AnzhiVS : public ZeroCardViewAsSkill
{
public:
    AnzhiVS() : ZeroCardViewAsSkill("anzhi")
    {
    }

    const Card *viewAs() const
    {
        return new AnzhiCard;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getMark("anzhi_wuxiao-Clear") <= 0;
    }
};

class Anzhi : public TriggerSkill
{
public:
    Anzhi() : TriggerSkill("anzhi")
    {
        events << Damaged << FinishJudge;
        view_as_skill = new AnzhiVS;
        waked_skills = "#anzhi";
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *source, QVariant &data) const
    {
        if (event == Damaged) {
            if (!TriggerSkill::triggerable(source)) return false;
            if (!source->askForSkillInvoke(this)) return false;
            source->peiyin(this);
            //AnzhiCard::use(room, player, QList<ServerPlayer *>());会报错
            JudgeStruct judge;
            judge.pattern = ".";
            judge.play_animation = false;
            judge.reason = "anzhi";
            judge.who = source;
            room->judge(judge);

            if (source->isDead()) return false;

            if (judge.pattern == "red")
                room->setPlayerMark(source, "&xialei_watch-Clear", 0);
            else if (judge.pattern == "black") {
                QList<int> enter = VariantList2IntList(room->getTag("AnzhiRecord").toList()), discardpile = room->getDiscardPile(), ids;
                foreach (int id, enter) {
                    if (discardpile.contains(id))
                        ids << id;
                }
                if (ids.isEmpty()) return false;

                QList<ServerPlayer *> targets = room->getAllPlayers();
                if (room->getCurrent())
                    targets.removeOne(room->getCurrent());
                if (targets.isEmpty()) return false;

                ServerPlayer *t = room->askForPlayerChosen(source, targets, "anzhi", "@anzhi-target", true);
                if (!t) return false;

                enter = VariantList2IntList(room->getTag("AnzhiRecord").toList()), discardpile = room->getDiscardPile();
                ids.clear();
                foreach (int id, enter) {
                    if (discardpile.contains(id))
                        ids << id;
                }
                if (ids.isEmpty()) return false;

                DummyCard *dummy = new DummyCard();
                for (int i = 0; i < 2; i++) {
                    if (ids.isEmpty() || source->isDead()) break;
                    room->fillAG(ids, source);
                    int id = room->askForAG(source, ids, false, "anzhi", QString("@anzhi-get:%1:%2").arg(t->objectName()).arg(i + 1));
                    room->clearAG(source);
                    ids.removeOne(id);
                    dummy->addSubcard(id);
                }
                if (dummy->subcardsLength() > 0 && t->isAlive())
                    room->obtainCard(t, dummy);
                delete dummy;

                if (room->hasCurrent() && source->isAlive())
                    room->addPlayerMark(source, "anzhi_wuxiao-Clear");
            }
        } else {
            JudgeStruct *judge = data.value<JudgeStruct *>();
            if (judge->reason != objectName()) return false;
            judge->pattern = judge->card->getColorString();
        }
        return false;
    }
};

class AnzhiRecord : public TriggerSkill
{
public:
    AnzhiRecord() : TriggerSkill("#anzhi")
    {
        events << CardsMoveOneTime << EventPhaseChanging;
        global = true;
    }

    int getPriority(TriggerEvent triggerEvent) const
    {
        if (triggerEvent == EventPhaseChanging)
            return 0;
        return TriggerSkill::getPriority(triggerEvent);
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *, QVariant &data) const
    {
        if (event == CardsMoveOneTime) {
            if (!room->hasCurrent()) return false;
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.to_place != Player::DiscardPile) return false;
            QVariantList records = room->getTag("AnzhiRecord").toList();
            foreach (int id, move.card_ids) {
                if (records.contains(QVariant(id)) || room->getCardPlace(id) != Player::DiscardPile) continue;
                records << id;
            }
            room->setTag("AnzhiRecord", records);
        } else {
            if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
            room->removeTag("AnzhiRecord");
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

    General *ahuinan = new General(this, "ahuinan", "qun", 4);
    ahuinan->addSkill(new Jueman);
    ahuinan->addSkill(new JuemanRecord);

    General *ol_furong = new General(this, "ol_furong", "shu", 4);
    ol_furong->addSkill(new Xiaosi);
    ol_furong->addSkill(new XiaosiTargetMod);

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

    General *chengbing = new General(this, "chengbing", "wu", 3);
    chengbing->addSkill(new Jingzao);
    chengbing->addSkill(new Enyu);

    General *sunlang = new General(this, "sunlang", "shu", 4);
    sunlang->addSkill(new Tingxian);
    sunlang->addSkill(new Benshi);
    sunlang->addSkill(new BenshiRange);

    General *tenyearzhouxuan = new General(this, "tenyearzhouxuan", "wei", 3);
    tenyearzhouxuan->addSkill(new Wumei);
    tenyearzhouxuan->addSkill(new Zhanmeng);
    tenyearzhouxuan->addSkill(new ZhanmengEffect);
    tenyearzhouxuan->addSkill(new ZhanmengRecord);

    General *xuelingyun = new General(this, "xuelingyun", "wei", 3, false);
    xuelingyun->addSkill(new Xialei);
    xuelingyun->addSkill(new Anzhi);
    xuelingyun->addSkill(new AnzhiRecord);

    addMetaObject<XiaosiCard>();
    addMetaObject<XiaosiUseCard>();
    addMetaObject<CuichuanCard>();
    addMetaObject<FengyingCard>();
    addMetaObject<JingzaoCard>();
    addMetaObject<AnzhiCard>();

    skills << new Zuojian << new Shouze;
}

ADD_PACKAGE(SP7)
