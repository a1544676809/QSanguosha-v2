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

    addMetaObject<XiaosiCard>();
    addMetaObject<XiaosiUseCard>();
    addMetaObject<CuichuanCard>();

    skills << new Zuojian;
}

ADD_PACKAGE(SP7)
