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
            log.card_str = IntList2StringList(handcards).join("+");
            room->sendLog(log);

            room->doBroadcastNotify(QSanProtocol::S_COMMAND_SHOW_ALL_CARDS, gongxinArgs);

            QVariant data = IntList2VariantList(handcards);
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
			room->setCardFlag(effect.card, "lingfangTo"+effect.to->objectName());
			return false;
		}
		CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isBlack() || use.card->isKindOf("SkillCard")) return false;
        foreach (ServerPlayer *player, room->getAllPlayers()) {
            if (player->isDead() || !player->hasSkill(this)) continue;

            if (player == use.from) {
                bool effected = false;
                foreach (ServerPlayer *p, use.to) {
                    if (p == use.from||use.nullified_list.contains(p->objectName())
						||!use.card->hasFlag("lingfangTo"+p->objectName())) continue;
                    effected = true;
                    break;
                }
                if (effected) {
                    room->sendCompulsoryTriggerLog(player, this);
                    player->gainMark("&dgrlzjiao");
                }
            } else if (use.to.contains(player)) {
                if (!use.card->hasFlag("lingfangTo"+player->objectName())) continue;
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

    to->tag["JingzaoPatternForAI"] = patterns;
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
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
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
        events << EventPhaseChanging << EventPhaseStart << TurnStarted;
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
        } else if (event == TurnStarted) {
            //尝试过载change.to == Player::RoundStart时询问技能，结果兵和乐出了bug：如果对自己用，两个回合对应的阶段都跳过了
            if (player->isDead() || !player->hasSkill(this) || player->getMark("wumeiUsed_lun") > 0) return false;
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
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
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

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == Damaged) {
            if (!TriggerSkill::triggerable(player)) return false;
            if (!player->askForSkillInvoke(this)) return false;
            player->peiyin(this);
            AnzhiCard *c = new AnzhiCard;
            QList<ServerPlayer *> targets;
            c->use(room, player, targets);
            delete c;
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
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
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

TenyearZhaohanCard::TenyearZhaohanCard()
{
    will_throw = false;
    mute = true;
    handling_method = Card::MethodNone;
}

bool TenyearZhaohanCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && to_select->isKongcheng() && to_select != Self;
}

void TenyearZhaohanCard::onUse(Room *room, const CardUseStruct &card_use) const
{
    room->giveCard(card_use.from, card_use.to.first(), this, "tenyearzhaohan");
}

class TenyearZhaohanVS : public ViewAsSkill
{
public:
    TenyearZhaohanVS() : ViewAsSkill("tenyearzhaohan")
    {
        response_pattern = "@@tenyearzhaohan!";
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        return selected.length() < 2 && !to_select->isEquipped();
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (cards.length() != 2) return NULL;

        TenyearZhaohanCard *c = new TenyearZhaohanCard;
        c->addSubcards(cards);
        return c;
    }
};

class TenyearZhaohan : public TriggerSkill
{
public:
    TenyearZhaohan() : TriggerSkill("tenyearzhaohan")
    {
        events << AfterDrawNCards << DrawNCards;
        view_as_skill = new TenyearZhaohanVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == AfterDrawNCards) {
            if (!player->hasFlag("tenyearzhaohan")) return false;
            player->setFlags("-tenyearzhaohan");
            if (player->getHandcardNum() < 2) return false;

            QStringList choices;
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (p->isKongcheng()) {
                    choices << "give";
                    break;
                }
            }

            int can_dis = 0;
            foreach (int id, player->handCards()) {
                if (player->canDiscard(player, id))
                    can_dis++;
                if (can_dis >= 2)
                    break;
            }
            if (can_dis >= 2)
                choices << "discard";

            QString choice = room->askForChoice(player, objectName(), choices.join("+"));
            if (choice == "give") {
                if (!room->askForUseCard(player, "@@tenyearzhaohan!", "@tenyearzhaohan", -1, Card::MethodNone)) {
                    QList<int> give, hands = player->handCards();
                    int id = hands.at(qrand() % hands.length());
                    hands.removeOne(id);
                    give << id;
                    if (!hands.isEmpty()) {
                        id = hands.at(qrand() % hands.length());
                        give << id;
                    }
                    if (!give.isEmpty()) {
                        QList<ServerPlayer *> targets = room->getOtherPlayers(player);
                        ServerPlayer *t = targets.at(qrand() % targets.length());
                        room->giveCard(player, t, give, objectName());
                    }
                }
            } else
                room->askForDiscard(player, objectName(), 2, 2);
        } else {
            if (!TriggerSkill::triggerable(player)) return false;
            if (!player->askForSkillInvoke(this)) return false;
            player->peiyin(this);
            player->setFlags("tenyearzhaohan");
            data = data.toInt() + 2;
        }
        return false;
    }
};

class TenyearJinjie : public TriggerSkill
{
public:
    TenyearJinjie() : TriggerSkill("tenyearjinjie")
    {
        events << Dying;
        waked_skills = "#tenyearjinjie";
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DyingStruct dy = data.value<DyingStruct>();
        ServerPlayer *who = dy.who;
        if (player->getMark("tenyearjinjieTurn_lun") > 0) {
            if (!player->askForSkillInvoke(this, "draw:" + who->objectName())) return false;
            player->peiyin(this);
            room->addPlayerMark(player, "&tenyearjinjieUsed_lun");
            who->drawCards(1, objectName());
        } else {
            int mark = player->getMark("&tenyearjinjieUsed_lun");
            if (mark <= 0) {
                if (!player->askForSkillInvoke(this, "recover:" + who->objectName())) return false;
                player->peiyin(this);
                room->addPlayerMark(player, "&tenyearjinjieUsed_lun");
                room->recover(who, RecoverStruct(objectName(), player));
            } else {
                if (player->getHandcardNum() < mark) return false;
                if (!room->askForDiscard(player, objectName(), mark, mark, true, false,
                         QString("@tenyearjinjie-discard:%1:%2").arg(who->objectName()).arg(mark), ".", objectName())) return false;
                room->addPlayerMark(player, "&tenyearjinjieUsed_lun");
                room->recover(who, RecoverStruct(objectName(), player));
            }
        }
        return false;
    }
};

class TenyearJinjieTurn : public TriggerSkill
{
public:
    TenyearJinjieTurn() : TriggerSkill("#tenyearjinjie")
    {
        events << EventPhaseStart;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    int getPriority(TriggerEvent) const
    {
        return 5;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (player->getPhase() != Player::RoundStart) return false;
        room->addPlayerMark(player, "tenyearjinjieTurn_lun");
        return false;
    }
};

TenyearJueCard::TenyearJueCard()
{
}

bool TenyearJueCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    Slash *slash = new Slash(Card::NoSuit, 0);
    slash->setSkillName("tenyearjue");
    slash->deleteLater();
    return to_select->getMaxHp() == to_select->getHp() && slash->targetFilter(targets, to_select, Self);
}

void TenyearJueCard::onUse(Room *room, const CardUseStruct &card_use) const
{
    Slash *slash = new Slash(Card::NoSuit, 0);
    slash->setSkillName("tenyearjue");
    slash->deleteLater();
    room->useCard(CardUseStruct(slash, card_use.from, card_use.to));
}

class TenyearJueVS : public ZeroCardViewAsSkill
{
public:
    TenyearJueVS() : ZeroCardViewAsSkill("tenyearjue")
    {
        response_pattern = "@@tenyearjue";
    }

    const Card *viewAs() const
    {
        return new TenyearJueCard;
    }
};

class TenyearJue : public PhaseChangeSkill
{
public:
    TenyearJue() : PhaseChangeSkill("tenyearjue")
    {
        view_as_skill = new TenyearJueVS;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Start) return false;
        Slash *slash = new Slash(Card::NoSuit, 0);
        slash->setSkillName("tenyearjue");
        slash->deleteLater();
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (player->canSlash(p, slash) && p->getMaxHp() == p->getHp()) {
                room->askForUseCard(player, "@@tenyearjue", "@tenyearjue");
                return false;
            }
        }
        return false;
    }
};

XiangmianCard::XiangmianCard()
{
}

bool XiangmianCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && to_select != Self && to_select->getMark("xiangmianTarget-Keep") <= 0;
}

void XiangmianCard::onEffect(const CardEffectStruct &effect) const
{
    ServerPlayer *from = effect.from, *to = effect.to;
    Room *room = from->getRoom();
    room->addPlayerMark(to, "xiangmianTarget-Keep");

    JudgeStruct judge;
    judge.who = to;
    judge.reason = "xiangmian";
    judge.play_animation = false;
    judge.pattern = ".";
    room->judge(judge);

    if (to->isDead()) return;

    QStringList patterns = judge.pattern.split("|");
    QString mark = QString("&xiangmianDebuff+%1+%2").arg(patterns[1] + "_char").arg(patterns[2]);
    room->addPlayerMark(to, mark);
}

class XiangmianVS : public ZeroCardViewAsSkill
{
public:
    XiangmianVS() : ZeroCardViewAsSkill("xiangmian")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("XiangmianCard");
    }

    const Card *viewAs() const
    {
        return new XiangmianCard;
    }
};

class Xiangmian : public TriggerSkill
{
public:
    Xiangmian() : TriggerSkill("xiangmian")
    {
        events << FinishJudge << CardFinished;
        view_as_skill = new XiangmianVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == FinishJudge) {
            JudgeStruct *judge = data.value<JudgeStruct *>();
            if (judge->reason != objectName()) return false;
            judge->pattern = QString(".|%1|%2").arg(judge->card->getSuitString()).arg(judge->card->getNumber());
        } else {
            if (player->isDead()) return false;
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card || use.card->isKindOf("SkillCard")) return false;
            room->addPlayerMark(player, "xiangmian_times");

            QString suit_str = use.card->getSuitString() + "_char", number_str = QString::number(player->getMark("xiangmian_times"));
            foreach (QString mark, player->getMarkNames()) {
                if (player->isDead()) break;
                if (!mark.startsWith("&xiangmianDebuff+") || player->getMark(mark) <= 0) continue;
                QStringList marks = mark.split("+");
                if (marks.length() != 3) continue;
                if (marks[1] != suit_str && marks.last() != number_str) continue;

                int num = player->getMark(mark);
                room->setPlayerMark(player, mark, 0);

                for (int i = 0; i < num; i++) {
                    if (player->isDead() || player->getHp() <= 0) break;
                    LogMessage log;
                    log.type = "#ZhenguEffect";
                    log.from = player;
                    log.arg = objectName();
                    room->sendLog(log);
                    room->loseHp(HpLostStruct(player, player->getHp(), objectName(), player));
                }
            }
        }
        return false;
    }
};

class Tianji : public TriggerSkill
{
public:
    Tianji() : TriggerSkill("tianji")
    {
        events << CardsMoveOneTime;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (move.to_place != Player::DiscardPile) return false;
        if (move.reason.m_reason != CardMoveReason::S_REASON_JUDGEDONE) return false;
        CardUseStruct use = move.reason.m_useStruct;
        if (!use.card) return false;

        Card::CardType type = use.card->getTypeId();
        Card::Suit suit = use.card->getSuit();
        int number = use.card->getNumber();

        QList<int> type_ids, suit_ids, number_ids, drawpile = room->getDrawPile();

        foreach (int id, drawpile) {
            const Card *c = Sanguosha->getCard(id);
            if (c->getTypeId() == type)
                type_ids << id;
            if (c->getSuit() == suit)
                suit_ids << id;
            if (c->getNumber() == number)
                number_ids << id;
        }

        if (type_ids.isEmpty() && suit_ids.isEmpty() && number_ids.isEmpty()) return false;

        room->sendCompulsoryTriggerLog(player, this);

        DummyCard *dummy = new DummyCard;
        dummy->deleteLater();
        int id = -1;

        if (!type_ids.isEmpty()) {
            id = type_ids.at(qrand() % type_ids.length());
            dummy->addSubcard(id);
        }
        if (!suit_ids.isEmpty()) {
            if (id > -1) {
                suit_ids.removeOne(id);
                number_ids.removeOne(id);
            }
            id = suit_ids.at(qrand() % suit_ids.length());
            dummy->addSubcard(id);
        }
        if (!number_ids.isEmpty()) {
            if (id > -1)
                number_ids.removeOne(id);
            id = number_ids.at(qrand() % number_ids.length());
            dummy->addSubcard(id);
        }
        if (dummy->subcardsLength() > 0) {
            room->obtainCard(player, dummy);
        }
        return false;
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

            int ad = Config.AIDelay;
            Config.AIDelay = 0;

            QList<Player::Place> orig_places;
            QList<int> cards;
            // fake move skill needed!!!
            t->setFlags("tenyearluochong_InTempMoving");

            for (int i = 0; i < all_num; ++i) {
                if (!player->canDiscard(t, "hej")) break;
                int id = room->askForCardChosen(player, t, "hej", objectName(), false, Card::MethodDiscard, QList<int>(), i != 0);
                if (id < 0) break;
                Player::Place place = room->getCardPlace(id);
                orig_places << place;
                cards << id;
                t->addToPile("#tenyearluochong", id, false);
            }

            for (int i = 0; i < cards.length(); ++i)
                room->moveCardTo(Sanguosha->getCard(cards.value(i)), t, orig_places.value(i), false);

            t->setFlags("-tenyearluochong_InTempMoving");
            Config.AIDelay = ad;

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

class JinBihun : public TriggerSkill
{
public:
    JinBihun() : TriggerSkill("jinbihun")
    {
        events << TargetSpecifying;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.card->isKindOf("SkillCard") || use.to.isEmpty() || player->getHandcardNum() <= player->getMaxCards()) return false;

        ServerPlayer *to = use.to.first();
        int num = use.to.length();
        if (num == 1 && to == player) return false;

        room->sendCompulsoryTriggerLog(player, this);

        bool contain = use.to.contains(player);
        use.to.clear();
        if (contain)
            use.to << player;
        data = QVariant::fromValue(use);

        if (num == 1 && to != player && to->isAlive())
            to->obtainCard(use.card);
        return false;
    }
};

JinJianheCard::JinJianheCard()
{
    will_throw = false;
    handling_method = Card::MethodRecast;
}

bool JinJianheCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *) const
{
    return targets.isEmpty() && to_select->getMark("jinjianheTarget-PlayClear") <= 0;
}

void JinJianheCard::onEffect(const CardEffectStruct &effect) const
{
    ServerPlayer *from = effect.from, *to = effect.to;
    Room *room = from->getRoom();
    room->addPlayerMark(to, "jinjianheTarget-PlayClear");

    int num = subcardsLength();
    QString type = Sanguosha->getCard(subcards.first())->getType();

    LogMessage log;
    log.type = "$RecastCard";
    log.from = from;
    log.card_str = IntList2StringList(subcards).join("+");
    room->sendLog(log);

    CardMoveReason reason(CardMoveReason::S_REASON_RECAST, from->objectName());
    reason.m_skillName = "jinjianhe";
    room->moveCardTo(this, from, NULL, Player::DiscardPile, reason);
    //from->broadcastSkillInvoke("@recast");

    from->drawCards(num, "recast");

    if (to->isDead()) return;

    if (to->getCardCount() < num)
        room->damage(DamageStruct("jinjianhe", from, to, 1, DamageStruct::Thunder));
    else {
        QString pattern = ".";
        if (type == "basic")
            pattern = "BasicCard";
        else if (type == "equip")
            pattern = "EquipCard";
        else if (type == "trick")
            pattern = "TrickCard";
        const Card *ex = room->askForExchange(to, "jinjianhe", num, num, true,
              QString("@jinjianhe-recast:%1:%2:%3").arg(from->objectName()).arg(num).arg(type), true, pattern);
        if (!ex)
            room->damage(DamageStruct("jinjianhe", from, to, 1, DamageStruct::Thunder));
        else {
            QList<int> ex_ids = ex->getSubcards();

            LogMessage log;
            log.type = "$RecastCard";
            log.from = to;
            log.card_str = IntList2StringList(ex_ids).join("+");
            room->sendLog(log);

            CardMoveReason reason(CardMoveReason::S_REASON_RECAST, to->objectName());
            reason.m_skillName = "jinjianhe";
            room->moveCardTo(ex, to, NULL, Player::DiscardPile, reason);
            //to->broadcastSkillInvoke("@recast");

            to->drawCards(num, "recast");
        }
    }
}

class JinJianhe : public ViewAsSkill
{
public:
    JinJianhe() : ViewAsSkill("jinjianhe")
    {
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        if (Self->isCardLimited(to_select, Card::MethodRecast)) return false;
        if (selected.isEmpty()) return true;
        if (to_select->sameNameWith(selected.first())) return true;
        if (to_select->isKindOf("EquipCard") && selected.first()->isKindOf("EquipCard")) return true;
        return false;
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (cards.length() < 2)
            return NULL;

        JinJianheCard *c = new JinJianheCard;
        c->addSubcards(cards);
        return c;
    }

    bool isEnabledAtPlay(const Player *) const
    {
        return true;
    }
};

class JinChuanwu : public TriggerSkill
{
public:
    JinChuanwu() : TriggerSkill("jinchuanwu")
    {
        events << Damage << Damaged;
        frequency = Compulsory;
        waked_skills = "#jinchuanwu";
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!room->hasCurrent()) return false;

        int attack = player->getAttackRange();
        QStringList zhu_skills, fu_skills;

        const General *gen = player->getGeneral();
        int i = 0;
        foreach (const Skill *sk, gen->getSkillList()) {
            if (sk->isAttachedLordSkill() || !sk->isVisible() || sk->inherits("SPConvertSkill")) continue;
            i++;
            if (player->hasSkill(sk, true))
                zhu_skills << sk->objectName();
            if (i >= attack)
                break;
        }

        const General *gen2 = player->getGeneral2();
        if (gen2) {
            i = 0;
            foreach (const Skill *sk, gen2->getSkillList()) {
                if (sk->isAttachedLordSkill() || !sk->isVisible() || sk->inherits("SPConvertSkill")) continue;
                i++;
                if (player->hasSkill(sk, true))
                    fu_skills << sk->objectName();
                if (i >= attack)
                    break;
            }
        }

        int zhu = zhu_skills.length(), fu = fu_skills.length();
        QStringList choices;
        if (zhu > 0)
            choices << QString("zhu=%1").arg(zhu);
        if (fu > 0)
            choices << QString("fu=%1").arg(fu);
        if (choices.isEmpty()) return false;

        room->sendCompulsoryTriggerLog(player, this);

        QString choice = room->askForChoice(player, objectName(), choices.join("+"), data, QString(), "tip");
        QStringList skills = player->tag["JinChuanwuSkills"].toStringList(), lose_skills, choice_skills = zhu_skills;
        if (choice.startsWith("fu"))
            choice_skills = fu_skills;
        foreach (QString sk, choice_skills) {
            if (skills.contains(sk)) continue;
            skills << sk;
            lose_skills << "-" + sk;
        }
        if (!lose_skills.isEmpty()) {
            player->tag["JinChuanwuSkills"] = skills;
            room->handleAcquireDetachSkills(player, lose_skills);
            player->drawCards(lose_skills.length(), objectName());
        }
        return false;
    }
};

class JinChuanwuSkill : public TriggerSkill
{
public:
    JinChuanwuSkill() : TriggerSkill("#jinchuanwu")
    {
        events << EventPhaseChanging;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->isDead()) continue;
            QStringList skills = p->tag["JinChuanwuSkills"].toStringList();
            p->tag.remove("JinChuanwuSkills");
            if (skills.isEmpty()) continue;
            room->sendCompulsoryTriggerLog(p, "jinchuanwu", true, true);
            room->handleAcquireDetachSkills(p, skills);
        }
        return false;
    }
};

class TenyearWangyuan : public TriggerSkill
{
public:
    TenyearWangyuan() : TriggerSkill("tenyearwangyuan")
    {
        events << CardsMoveOneTime;
        frequency = Frequent;
    }

    static void addWang(ServerPlayer *player)
    {
        if (player->isDead()) return;
        Room *room = player->getRoom();
        QStringList names;
        QList<int> pile = player->getPile("tyrjwywang"), drawpile = room->getDrawPile(), ids;
        foreach (int id, pile) {
            const Card *c = Sanguosha->getCard(id);
            QString name = c->objectName();
            if (c->isKindOf("Slash"))
                name = "slash";
            if (!names.contains(name))
                names << name;
        }
        foreach (int id, drawpile) {
            const Card *c = Sanguosha->getCard(id);
            if (!c->isKindOf("BasicCard") && !c->isKindOf("TrickCard")) continue;
            QString name = c->objectName();
            if (c->isKindOf("Slash"))
                name = "slash";
            if (names.contains(name)) continue;
            ids << id;
        }
        if (ids.isEmpty()) return;
        int id = ids.at(qrand() % ids.length());
        player->addToPile("tyrjwywang", id);
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (move.from != player || player->getPhase() != Player::NotActive) return false;
        if (!move.from_places.contains(Player::PlaceHand) && !move.from_places.contains(Player::PlaceEquip)) return false;
        if (player->getPile("tyrjwywang").length() > Sanguosha->getPlayerCount(room->getMode())) return false;
        if (!player->askForSkillInvoke(this)) return false;
        player->peiyin(this);
        addWang(player);
        return false;
    }
};

class TenyearLiying : public TriggerSkill
{
public:
    TenyearLiying() : TriggerSkill("tenyearliying")
    {
        events << CardsMoveOneTime;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (room->getTag("FirstRound").toBool()) return false;
        if (!room->hasCurrent() || player->getPhase() == Player::Draw || player->getMark("tenyearliyingUsed-Clear") > 0) return false;
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (move.to != player || move.to_place != Player::PlaceHand) return false;

        QList<int> move_ids = move.card_ids, ids;
        foreach (int id, move_ids) {
            if (!player->hasCard(id)) continue;
            ids << id;
        }
        if (ids.isEmpty()) return false;

        room->fillAG(ids, player);
        ServerPlayer *t = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@tenyearliying-give", true, true);
        room->clearAG(player);
        if (!t) return false;
        room->addPlayerMark(player, "tenyearliyingUsed-Clear");
        player->peiyin(this);

        room->giveCard(player, t, ids, objectName());
        player->drawCards(1, objectName());

        if (player->getPhase() == Player::NotActive) return false;
        if (player->getPile("tyrjwywang").length() > Sanguosha->getPlayerCount(room->getMode())) return false;
        TenyearWangyuan::addWang(player);
        return false;
    }
};

TenyearLingyinCard::TenyearLingyinCard()
{
    will_throw = false;
    target_fixed = true;
    handling_method = Card::MethodNone;
}

void TenyearLingyinCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    LogMessage log;
    log.type = "$KuangbiGet";
    log.from = source;
    log.arg = "tyrjwywang";
    log.card_str = IntList2StringList(subcards).join("+");
    room->sendLog(log);
    room->obtainCard(source, this, true);

    QList<int> pile = source->getPile("tyrjwywang");
    if (pile.isEmpty()) return;
    Card::Color color = Sanguosha->getCard(pile.first())->getColor();
    foreach (int id, pile) {
        if (Sanguosha->getCard(id)->getColor() != color)
            return;
    }
    room->addPlayerMark(source, "&tenyearlingyinBuff-Clear");
    room->setPlayerMark(source, "ViewAsSkill_tenyearlingyinEffect", 1);
}

class TenyearLingyinVS : public ViewAsSkill
{
public:
    TenyearLingyinVS() : ViewAsSkill("tenyearlingyin")
    {
        expand_pile = "tyrjwywang";
        response_or_use = true;
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_PLAY) {
            if (!selected.isEmpty() || Self->getPile("tyrjwywang").contains(to_select->getEffectiveId())) return false;
            if (!to_select->isKindOf("Armor") && !to_select->isKindOf("Weapon")) return false;
            Duel *duel = new Duel(Card::SuitToBeDecided, -1);
            duel->setSkillName(objectName());
            duel->addSubcard(to_select);
            duel->deleteLater();
            return duel->isAvailable(Self);
        } else {
            QString pattern = Sanguosha->currentRoomState()->getCurrentCardUsePattern();
            if (pattern == "@@tenyearlingyin") {
                int lun = Self->getMark("tenyearlingyin_lun-PalyClear");
                return Self->getPile("tyrjwywang").contains(to_select->getEffectiveId()) && selected.length() < lun;
            }
        }
        return false;
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (cards.isEmpty()) return NULL;

        if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_PLAY) {
            Duel *duel = new Duel(Card::SuitToBeDecided, -1);
            duel->setSkillName(objectName());
            duel->addSubcards(cards);
            return duel;
        } else {
            QString pattern = Sanguosha->currentRoomState()->getCurrentCardUsePattern();
            if (pattern == "@@tenyearlingyin") {
                TenyearLingyinCard *c = new TenyearLingyinCard;
                c->addSubcards(cards);
                return c;
            }
        }
        return NULL;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getMark("&tenyearlingyinBuff-Clear") > 0;
    }

    bool isEnabledAtResponse(const Player *, const QString &pattern) const
    {
        return pattern == "@@tenyearlingyin";
    }
};

class TenyearLingyin : public PhaseChangeSkill
{
public:
    TenyearLingyin() : PhaseChangeSkill("tenyearlingyin")
    {
        view_as_skill = new TenyearLingyinVS;
        waked_skills = "#tenyearlingyin";
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPile("tyrjwywang").isEmpty() || player->getPhase() != Player::Play) return false;
        int lun = room->getTag("TurnLengthCount").toInt();
        if (lun <= 0) return false;
        room->setPlayerMark(player, "tenyearlingyin_lun-PalyClear", lun);
        room->askForUseCard(player, "@@tenyearlingyin", "@tenyearlingyin:" + QString::number(lun), -1, Card::MethodNone);
        return false;
    }
};

class TenyearLingyinEffect : public TriggerSkill
{
public:
    TenyearLingyinEffect() : TriggerSkill("#tenyearlingyin")
    {
        events << ConfirmDamage << EventPhaseChanging;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == ConfirmDamage) {
            DamageStruct damage = data.value<DamageStruct>();
            if (player == damage.to) return false;
            int mark = player->getMark("&tenyearlingyinBuff-Clear");
            if (mark <= 0) return false;

            damage.damage += mark;
            data = QVariant::fromValue(damage);

            LogMessage log;
            log.type = "#XionghuoDamage";
            log.from = player;
            log.arg = "tenyearlingyin";
            log.to << damage.to;
            log.arg2 = QString::number(damage.damage);
            room->sendLog(log);
            room->notifySkillInvoked(player, "tenyearlingyin");
            player->peiyin("tenyearlingyin");
        } else {
            if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
            room->setPlayerMark(player, "ViewAsSkill_tenyearlingyinEffect", 0);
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
            if (player->getPhase() != Player::NotActive) return false;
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

class Cansi : public PhaseChangeSkill
{
public:
    Cansi() : PhaseChangeSkill("cansi")
    {
        waked_skills = "#cansi";
        frequency = Compulsory;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Start) return false;
        ServerPlayer *t = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@cansi-target", false, true);
        player->peiyin(this);
        QList<ServerPlayer *> players;
        players << player << t;
        room->sortByActionOrder(players);
        foreach (ServerPlayer *p, players) {
            if (p->isDead()) continue;
            room->recover(p, RecoverStruct(objectName(), player));
        }

        if (player->isDead() || t->isDead()) return false;

        Slash *slash = new Slash(Card::NoSuit, 0);
        slash->setSkillName("_cansi");
        slash->deleteLater();
        room->setCardFlag(slash, "YUANBEN");
        room->setCardFlag(slash, "cansiTarget_" + t->objectName());
        room->setCardFlag(slash, "cansiUser_" + player->objectName());
        if (player->canSlash(t, slash, false))
            room->useCard(CardUseStruct(slash, player, t));

        if (player->isDead() || t->isDead()) return false;

        Duel *duel = new Duel(Card::NoSuit, 0);
        duel->setSkillName("_cansi");
        duel->deleteLater();
        room->setCardFlag(duel, "YUANBEN");
        room->setCardFlag(duel, "cansiTarget_" + t->objectName());
        room->setCardFlag(duel, "cansiUser_" + player->objectName());
        if (player->canUse(duel, t, true))
            room->useCard(CardUseStruct(duel, player, t));

        if (player->isDead() || t->isDead()) return false;

        FireAttack *fa = new FireAttack(Card::NoSuit, 0);
        fa->setSkillName("_cansi");
        fa->deleteLater();
        room->setCardFlag(fa, "YUANBEN");
        room->setCardFlag(fa, "cansiTarget_" + t->objectName());
        room->setCardFlag(fa, "cansiUser_" + player->objectName());
        if (player->canUse(fa, t, true))
            room->useCard(CardUseStruct(fa, player, t));
        return false;
    }
};

class CansiDraw : public MasochismSkill
{
public:
    CansiDraw() : MasochismSkill("#cansi")
    {
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    void onDamaged(ServerPlayer *player, const DamageStruct &damage) const
    {
        if (!damage.card || !damage.card->hasFlag("cansiTarget_" + player->objectName())) return;
        if (damage.card->getSkillName() != "cansi" && !damage.card->hasFlag("cansi_used_slash")) return;
        if (damage.card->isKindOf("Slash") || damage.card->isKindOf("Duel") || damage.card->isKindOf("FireAttack")) {
            QString name;
            foreach (QString flag, damage.card->getFlags()) {
                if (!flag.startsWith("cansiUser_")) continue;
                QStringList flags = flag.split("_");
                if (flags.length() != 2) continue;
                name = flags.last();
                break;
            }
            if (name.isEmpty()) return;
            Room *room = player->getRoom();
            ServerPlayer *p = room->findChild<ServerPlayer *>(name);
            if (!p || p->isDead() || !p->hasSkill("cansi")) return;
            room->sendCompulsoryTriggerLog(p, "cansi", true, true);
            p->drawCards(2 * damage.damage, "cansi");
        }
    }
};

class Fozong : public PhaseChangeSkill
{
public:
    Fozong() : PhaseChangeSkill("fozong")
    {
        frequency = Compulsory;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Play) return false;
        int put = player->getHandcardNum() - 7;
        if (put <= 0) return false;

        room->sendCompulsoryTriggerLog(player, this);

        const Card *c = room->askForExchange(player, objectName(), put, put, false, "@fozong-put:" + QString::number(put));
        player->addToPile(objectName(), c);

        QList<int> pile = player->getPile(objectName());
        if (pile.length() < 7) return false;

        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            //if (player->isDead()) break;
            if (pile.isEmpty()) break;
            if (p->isDead()) continue;
            room->fillAG(pile, p);
            p->tag["FozongTarget"] = QVariant::fromValue(player);
            int id = room->askForAG(p, pile, true, objectName(), "@fozong-ag:" + player->objectName());
            p->tag.remove("FozongTarget");
            room->clearAG(p);
            if (id < 0)
                room->loseHp(HpLostStruct(player, 1, objectName(), p));
            else {
                pile.removeOne(id);
                room->obtainCard(p, id);
                room->recover(player, RecoverStruct(objectName(), p));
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

JianjiYHCard::JianjiYHCard()
{
}

bool JianjiYHCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    if (targets.length() >= Self->getAttackRange()) return false;
    if (targets.isEmpty()) return true;
    foreach (const Player *p, targets) {
        if (p->isAdjacentTo(to_select))
            return true;
    }
    return false;
}

void JianjiYHCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const
{
    foreach (ServerPlayer *p, targets) {
        if (p->isDead() || p->isNude()) continue;
        room->askForDiscard(p, "jianjiyh", 1, 1, false, true);
    }
    if (source->isDead() || targets.length() == 1) return;

    int hand = targets.first()->getHandcardNum();
    QList<ServerPlayer *> maxcards;
    foreach (ServerPlayer *p, targets)
        hand = qMax(hand, p->getHandcardNum());
    foreach (ServerPlayer *p, targets) {
        if (p->getHandcardNum() == hand)
            maxcards << p;
    }
    if (maxcards.isEmpty()) return;

    ServerPlayer *maxcard = room->askForPlayerChosen(source, maxcards, "jianjiyh", "@jianjiyh-target");
    LogMessage log;
    log.type = "#JianjiYHSlash";
    log.from = maxcard;
    room->sendLog(log);

    Slash *slash = new Slash(Card::NoSuit, 0);
    slash->setSkillName("_jianjiyh");
    slash->deleteLater();
    bool ask = false;
    foreach (ServerPlayer *p, targets) {
        if (p == maxcard || p->isDead()) continue;
        if (!maxcard->canSlash(p, slash, false)) continue;
        ask = true;
        break;
    }
    if (!ask) return;

    try {
        room->setPlayerFlag(maxcard, "slashTargetFix");
        foreach (ServerPlayer *p, targets) {
            room->setPlayerFlag(p, "SlashAssignee");
            room->setPlayerFlag(p, "jianjiyhTarget");
        }

        room->askForUseCard(maxcard, "@@jianjiyh", "@jianjiyh");

        room->setPlayerFlag(maxcard, "-slashTargetFix");
        foreach (ServerPlayer *p, targets) {
            room->setPlayerFlag(p, "-jianjiyhTarget");
            room->setPlayerFlag(p, "-SlashAssignee");
        }
    }
    catch (TriggerEvent triggerEvent) {
        if (triggerEvent == TurnBroken || triggerEvent == StageChange) {
            foreach (ServerPlayer *p, targets)
                room->setPlayerFlag(p, "-jianjiyhTarget");
        }
    }
}

class JianjiYH : public ZeroCardViewAsSkill
{
public:
    JianjiYH() : ZeroCardViewAsSkill("jianjiyh")
    {
        waked_skills = "#jianjiyh";
        response_pattern = "@@jianjiyh";
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("JianjiYHCard");
    }

    const Card *viewAs() const
    {
        if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_PLAY)
            return new JianjiYHCard;
        else {
            QString pattern = Sanguosha->currentRoomState()->getCurrentCardUsePattern();
            if (pattern == "@@jianjiyh") {
                Slash *slash = new Slash(Card::NoSuit, 0);
                slash->setSkillName("_jianjiyh");
                return slash;
            }
        }
        return NULL;
    }
};

class JianjiYHTargetMod : public TargetModSkill
{
public:
    JianjiYHTargetMod() : TargetModSkill("#jianjiyh")
    {
        frequency = NotFrequent;
    }

    int getDistanceLimit(const Player *, const Card *card, const Player *to) const
    {
        if (card->getSkillName() == "jianjiyh" && to && to->hasFlag("jianjiyhTarget"))
            return 1000;
        else
            return 0;
    }
};

class Yuanmo : public TriggerSkill
{
public:
    Yuanmo() : TriggerSkill("yuanmo")
    {
        events << EventPhaseStart << Damaged;
        waked_skills = "#yuanmo";
    }

    void changeMark(ServerPlayer *player, bool add) const
    {
        Room *room = player->getRoom();
        int jia = player->getMark("&yuanmo_add"), jian = player->getMark("&yuanmo_reduce");
        if (add) {
            if (jian > 0)
                room->removePlayerMark(player, "&yuanmo_reduce");
            else
                room->addPlayerMark(player, "&yuanmo_add");
        } else {
            if (jia > 0)
                room->removePlayerMark(player, "&yuanmo_add");
            else
                room->addPlayerMark(player, "&yuanmo_reduce");
        }
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (event == Damaged || (event == EventPhaseStart && player->getPhase() == Player::Start)) {
            QString choice = room->askForChoice(player, objectName(), "add+reduce+cancel");
            if (choice == "cancel") return false;

            LogMessage log;
            log.type = "#YuanmoInvoke";
            log.from = player;
            log.arg = objectName();
            log.arg2 = "yuanmo:" + choice;
            room->sendLog(log);
            room->notifySkillInvoked(player, objectName());
            player->peiyin(this);

            if (choice == "reduce") {
                changeMark(player, false);
                player->drawCards(2, objectName());
            } else {
                QList<ServerPlayer *> targets, targets2;
                foreach (ServerPlayer *p, room->getAllPlayers()) {
                    if (player->inMyAttackRange(p))
                        targets << p;
                }
                changeMark(player, true);
                foreach (ServerPlayer *p, room->getAllPlayers()) {
                    if (player->inMyAttackRange(p) && !targets.contains(p) && !p->isNude())
                        targets2 << p;
                }
                if (targets2.isEmpty()) return false;
                targets = room->askForPlayersChosen(player, targets2, objectName(), 0, targets2.length(), "@yuanmo-obtain");
                foreach (ServerPlayer *p, targets) {
                    if (player->isDead()) break;
                    if (p->isNude()) continue;
                    int id = room->askForCardChosen(player, p, "he", objectName());
                    room->obtainCard(player, id, false);
                }
            }
        } else if (event == EventPhaseStart && player->getPhase() == Player::Finish) {
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (player->inMyAttackRange(p))
                    return false;
            }
            if (!player->askForSkillInvoke(this, "yuanmo")) return false;
            player->peiyin(this);
            changeMark(player, true);
        }
        return false;
    }
};

class YuanmoRange : public AttackRangeSkill
{
public:
    YuanmoRange() : AttackRangeSkill("#yuanmo")
    {
        frequency = NotFrequent;
    }

    int getExtra(const Player *target, bool) const
    {
        return target->getMark("&yuanmo_add") - target->getMark("&yuanmo_reduce");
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

void JijiaoCard::onEffect(const CardEffectStruct &effect) const
{
    ServerPlayer *from = effect.from, *to = effect.to;
    Room *room = from->getRoom();

    room->removePlayerMark(from, "@jijiaoMark");
    room->doSuperLightbox(from, "jijiao");

    QList<int> dis = room->getDiscardPile(), tricks = VariantList2IntList(from->tag["JijiaoRecord"].toList()), give;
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

CaizhuangCard::CaizhuangCard()
{
    target_fixed = true;
}

int CaizhuangCard::getSuitsNum(ServerPlayer *source) const
{
    QList<Card::Suit> suits;
    foreach (const Card *c, source->getHandcards()) {
        Card::Suit suit = c->getSuit();
        if (suits.contains(suit)) continue;
        suits << suit;
    }
    return suits.length();
}

void CaizhuangCard::use(Room *, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    QList<Card::Suit> suits;
    foreach (int id, subcards) {
        Card::Suit suit = Sanguosha->getCard(id)->getSuit();
        if (suits.contains(suit)) continue;
        suits << suit;
    }

    while (getSuitsNum(source) < suits.length()) {
        if (source->isDead()) break;
        source->drawCards(1, "caizhuang");
    }
}

class Caizhuang : public ViewAsSkill
{
public:
    Caizhuang() : ViewAsSkill("caizhuang")
    {
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        if (Self->isJilei(to_select)) return false;
        foreach (const Card *c, selected) {
            if (to_select->getSuit() == c->getSuit())
                return false;
        }
        return true;
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (cards.isEmpty()) return NULL;
        CaizhuangCard *c = new CaizhuangCard;
        c->addSubcards(cards);
        return c;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("CaizhuangCard");
    }
};

class Huayi : public PhaseChangeSkill
{
public:
    Huayi() : PhaseChangeSkill("huayi")
    {
        frequency = Frequent;
        waked_skills = "#huayi";
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Finish) return false;
        if (!player->askForSkillInvoke(this)) return false;
        player->peiyin(this);

        JudgeStruct judge;
        judge.pattern = ".";
        judge.reason = objectName();
        judge.who = player;
        judge.play_animation = false;
        room->judge(judge);

        QString phase = QString::number((int)Player::RoundStart);
        if (judge.card->isBlack())
            room->addPlayerMark(player, "&huayi+black-Self" + phase + "Clear");
        else if (judge.card->isRed())
            room->addPlayerMark(player, "&huayi+red-Self" + phase + "Clear");
        return false;
    }
};

class HuayiEffect : public TriggerSkill
{
public:
    HuayiEffect() : TriggerSkill("#huayi")
    {
        events << EventPhaseChanging << Damaged;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        QString phase = QString::number((int)Player::RoundStart);
        if (event == EventPhaseChanging) {
            if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (p->isDead()) continue;
                int mark = p->getMark("&huayi+red-Self" + phase + "Clear");
                for (int i = 0; i < mark; i++) {
                    if (p->isDead()) break;
                    room->sendCompulsoryTriggerLog(p, "huayi", true, true);
                    p->drawCards(1, "huayi");
                }
            }
        } else {
            if (player->isDead()) return false;
            int mark = player->getMark("&huayi+black-Self" + phase + "Clear");
            for (int i = 0; i < mark; i++) {
                if (player->isDead()) break;
                room->sendCompulsoryTriggerLog(player, "huayi", true, true);
                player->drawCards(2, "huayi");
            }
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

void QiangzhiZHCard::onEffect(const CardEffectStruct &effect) const
{
    ServerPlayer *from = effect.from, *to = effect.to;
    Room *room = from->getRoom();

    int dis_num = 3 - subcardsLength();
    if (dis_num <= 0) {
        room->damage(DamageStruct("qiangzhizh", from, to));
        return;
    }

    int ad = Config.AIDelay;
    Config.AIDelay = 0;
    QList<Player::Place> orig_places;
    QList<int> cards;
    to->setFlags("qiangzhizh_InTempMoving");

    for (int i = 0; i < dis_num; ++i) {
        if (!from->canDiscard(to, "he")) break;
        int id = room->askForCardChosen(from, to, "he", "qiangzhizh", false, Card::MethodDiscard);
        Player::Place place = room->getCardPlace(id);
        orig_places << place;
        cards << id;
        to->addToPile("#qiangzhizh", id, false);
    }

    for (int i = 0; i < orig_places.length(); ++i)
        room->moveCardTo(Sanguosha->getCard(cards.value(i)), to, orig_places.value(i), false);

    to->setFlags("-qiangzhizh_InTempMoving");
    Config.AIDelay = ad;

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

class Daili : public TriggerSkill
{
public:
    Daili() : TriggerSkill("daili")
    {
        events << EventPhaseChanging << EventAcquireSkill;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseChanging) {
            if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (p->isDead() || !p->hasSkill(this)) continue;
                QVariantList records = p->tag["DailiRecord"].toList();
                if (records.length() % 2 != 0) continue;
                if (!p->askForSkillInvoke(this)) continue;
                p->peiyin(this);
                p->turnOver();
                QList<int> draws = p->drawCardsList(3, objectName());
                room->showCard(p, draws);
            }
        } else {
            if (data.toString() != objectName()) return false;
            QList<int> records = VariantList2IntList(player->tag["DailiRecord"].toList()), hands = player->handCards();
            foreach (int id, records) {
                if (hands.contains(id))
                    room->setCardTip(id, "daili");
                else
                    records.removeOne(id);
            }
            player->tag["DailiRecord"] = IntList2VariantList(records);
        }
        return false;
    }
};

class DailiRecord : public TriggerSkill
{
public:
    DailiRecord() : TriggerSkill("#daili")
    {
        events << ShowCards << CardsMoveOneTime;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        QVariantList records = player->tag["DailiRecord"].toList();
        if (event == ShowCards) {
            QList<int> ids = VariantList2IntList(data.toList()), hands = player->handCards();
            foreach (int id, ids) {
                if (!hands.contains(id) || records.contains(QVariant(id))) continue;
                records << id;
                if (player->hasSkill("daili", true))
                    room->setCardTip(id, "daili");
            }
            player->tag["DailiRecord"] = records;
        } else {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.from != player || !move.from_places.contains(Player::PlaceHand)) return false;
            for (int i = 0; i < move.card_ids.length(); i++) {
                if (move.from_places.at(i) != Player::PlaceHand) continue;
                int id = move.card_ids.at(i);
                if (!records.contains(QVariant(id))) continue;
                records.removeOne(QVariant(id));
            }
            player->tag["DailiRecord"] = records;
        }
        return false;
    }
};

class Hongji : public TriggerSkill
{
public:
    Hongji() : TriggerSkill("hongji")
    {
        events << EventPhaseStart << EventPhaseEnd; //<< EventPhaseChanging;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    int getPriority(TriggerEvent triggerEvent) const
    {
        if (triggerEvent == EventPhaseEnd)
            return -1;
        return TriggerSkill::getPriority(triggerEvent);
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() != Player::Start) return false;
            bool most = true, least = true;
            int hand = player->getHandcardNum();
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (p->getHandcardNum() > hand)
                    most = false;
                else if (p->getHandcardNum() < hand)
                    least = false;
                if (!most && !least)
                    break;
            }

            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (player->isDead()) break;
                if (p->isDead() || !p->hasSkill(this)) continue;
                if (least && p->getMark("hongjiLeast_lun") > 0) continue;
                if (most && p->getMark("hongjiMost_lun") > 0) continue;

                if (least && p->askForSkillInvoke(this, "draw:" + player->objectName())) {
                    p->peiyin(this);
                    room->addPlayerMark(p, "hongjiLeast_lun");
                    room->addPlayerMark(player, "&hongji+draw-Clear");
                }

                if (most && p->askForSkillInvoke(this, "play:" + player->objectName())) {
                    p->peiyin(this);
                    room->addPlayerMark(p, "hongjiMost_lun");
                    room->addPlayerMark(player, "&hongji+play-Clear");
                }
            }
        } else {
            Player::Phase phase = player->getPhase();
            if (phase == Player::Draw) {
                int mark = player->getMark("&hongji+draw-Clear");
                if (mark <= 0) return false;
                for (int i = 0; i < mark; i++) {
                    if (player->isDead()) break;
                    LogMessage log;
                    log.type = "#HongjiEffect";
                    log.from = player;
                    log.arg = objectName();
                    log.arg2 = "draw";
                    room->sendLog(log);
                    room->removePlayerMark(player, "&hongji+draw-Clear");

                    RoomThread *thread = room->getThread();
                    if (!thread->trigger(EventPhaseStart, room, player))
                        thread->trigger(EventPhaseProceeding, room, player);
                    thread->trigger(EventPhaseEnd, room, player);
                }
            } else if (phase == Player::Play) {
                int mark = player->getMark("&hongji+play-Clear");
                if (mark <= 0) return false;
                for (int i = 0; i < mark; i++) {
                    if (player->isDead()) break;
                    LogMessage log;
                    log.type = "#HongjiEffect";
                    log.from = player;
                    log.arg = objectName();
                    log.arg2 = "play";
                    room->sendLog(log);
                    room->removePlayerMark(player, "&hongji+play-Clear");

                    RoomThread *thread = room->getThread();
                    if (!thread->trigger(EventPhaseStart, room, player))
                        thread->trigger(EventPhaseProceeding, room, player);
                    thread->trigger(EventPhaseEnd, room, player);
                }
            }
        }
        return false;
    }
};

XingguCard::XingguCard()
{
    will_throw = false;
    handling_method = Card::MethodNone;
}

bool XingguCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    if (!targets.isEmpty() || to_select == Self)
        return false;

    const Card *card = Sanguosha->getCard(subcards.first());
    const EquipCard *equip = qobject_cast<const EquipCard *>(card->getRealCard());
    int equip_index = static_cast<int>(equip->location());
    return to_select->getEquip(equip_index) == NULL && !Self->isProhibited(to_select, card);
}

void XingguCard::onEffect(const CardEffectStruct &effect) const
{
    ServerPlayer *from = effect.from, *to = effect.to;
    Room *room = from->getRoom();
    room->moveCardTo(this, from, to, Player::PlaceEquip,
        CardMoveReason(CardMoveReason::S_REASON_PUT,
        from->objectName(), "xinggu", QString()));

    LogMessage log;
    log.type = "$ZhijianEquip";
    log.from = to;
    log.card_str = QString::number(getEffectiveId());
    room->sendLog(log);

    if (from->isDead()) return;
    QList<int> diamond, drawpile = room->getDrawPile();
    foreach (int id, drawpile) {
        if (Sanguosha->getCard(id)->getSuit() == Card::Diamond)
            diamond << id;
    }
    if (diamond.isEmpty()) return;

    int id = diamond.at(qrand() % diamond.length());
    room->obtainCard(from, id);
}

class XingguVS : public OneCardViewAsSkill
{
public:
    XingguVS() : OneCardViewAsSkill("xinggu")
    {
        //filter_pattern = ".|.|.|xinggu";  //避免通过作弊往“行贾”牌里加非装备牌，引起bug
        expand_pile = "xinggu";
        response_pattern = "@@xinggu";
    }

    bool viewFilter(const Card *to_select) const
    {
        return to_select->isKindOf("EquipCard") && Self->getPile(objectName()).contains(to_select->getEffectiveId());
    }

    const Card *viewAs(const Card *originalCard) const
    {
        XingguCard *c = new XingguCard;
        c->addSubcard(originalCard);
        return c;
    }
};

class Xinggu : public TriggerSkill
{
public:
    Xinggu() : TriggerSkill("xinggu")
    {
        events << EventPhaseStart << GameStart;
        view_as_skill = new XingguVS;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (event == GameStart) {
            QList<int> horses, drawpile = room->getDrawPile(), add;
            foreach (int id, drawpile) {
                if (Sanguosha->getCard(id)->isKindOf("Horse"))
                    horses << id;
            }
            if (horses.isEmpty()) return false;
            room->sendCompulsoryTriggerLog(player, this);

            for (int i = 0; i < 3; i++) {
                if (horses.isEmpty()) break;
                int id = horses.at(qrand() % horses.length());
                horses.removeOne(id);
                add << id;
            }

            player->addToPile(objectName(), add);
        } else {
            if (player->getPhase() != Player::Finish) return false;
            if (player->getPile(objectName()).isEmpty()) return false;
            room->askForUseCard(player, "@@xinggu", "@xinggu", -1, Card::MethodNone);
        }
        return false;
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

    General *liupi = new General(this, "liupi", "qun", 4);
    liupi->addSkill(new Juying);
    liupi->addSkill(new JuyingClear);
    liupi->addSkill(new JuyingTargetMod);

    General *tenyear_yangbiao = new General(this, "tenyear_yangbiao", "qun", 3);
    tenyear_yangbiao->addSkill(new TenyearZhaohan);
    tenyear_yangbiao->addSkill(new TenyearJinjie);
    tenyear_yangbiao->addSkill(new TenyearJinjieTurn);
    tenyear_yangbiao->addSkill(new TenyearJue);

    General *zhujianping = new General(this, "zhujianping", "qun", 3);
    zhujianping->addSkill(new Xiangmian);
    zhujianping->addSkill(new Tianji);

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

    General *jin_zhanghua = new General(this, "jin_zhanghua", "jin", 3);
    jin_zhanghua->addSkill(new JinBihun);
    jin_zhanghua->addSkill(new JinJianhe);
    jin_zhanghua->addSkill(new JinChuanwu);
    jin_zhanghua->addSkill(new JinChuanwuSkill);

    General *tenyear_ruiji = new General(this, "tenyear_ruiji", "wu", 4, false);
    tenyear_ruiji->addSkill(new TenyearWangyuan);
    tenyear_ruiji->addSkill(new TenyearLiying);
    tenyear_ruiji->addSkill(new TenyearLingyin);
    tenyear_ruiji->addSkill(new TenyearLingyinEffect);

    General *qinlang = new General(this, "qinlang", "wei", 4);
    qinlang->addSkill(new Haochong);
    qinlang->addSkill(new Jinjin);

    General *qiaorui = new General(this, "qiaorui", "qun", 4);
    qiaorui->addSkill(new Aishou);
    qiaorui->addSkill(new Saowei);

    General *zerong = new General(this, "zerong", "qun", 4);
    zerong->addSkill(new Cansi);
    zerong->addSkill(new CansiDraw);
    zerong->addSkill(new Fozong);

    General *zhangkai = new General(this, "zhangkai", "qun", 4);
    zhangkai->addSkill(new XiangshuZK);
    zhangkai->addSkill(new XiangshuZKEffect);

    General *yanghong = new General(this, "yanghong", "qun", 3);
    yanghong->addSkill(new JianjiYH);
    yanghong->addSkill(new JianjiYHTargetMod);
    yanghong->addSkill(new Yuanmo);
    yanghong->addSkill(new YuanmoRange);

    General *zhangjinyun = new General(this, "zhangjinyun", "shu", 3, false);
    zhangjinyun->addSkill(new Huizhi);
    zhangjinyun->addSkill(new Jijiao);
    zhangjinyun->addSkill(new JijiaoRecord);

    General *duanqiaoxiao = new General(this, "duanqiaoxiao", "wei", 3, false);
    duanqiaoxiao->addSkill(new Caizhuang);
    duanqiaoxiao->addSkill(new Huayi);
    duanqiaoxiao->addSkill(new HuayiEffect);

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

    General *luoxian = new General(this, "luoxian", "shu", 4);
    luoxian->addSkill(new Daili);
    luoxian->addSkill(new DailiRecord);

    General *zhangshiping = new General(this, "zhangshiping", "shu", 3);
    zhangshiping->addSkill(new Hongji);
    zhangshiping->addSkill(new Xinggu);

    General *xianglang = new General(this, "xianglang", "shu", 3);
    xianglang->addSkill(new Kanji);

    addMetaObject<XiaosiCard>();
    addMetaObject<XiaosiUseCard>();
    addMetaObject<CuichuanCard>();
    addMetaObject<FengyingCard>();
    addMetaObject<JingzaoCard>();
    addMetaObject<AnzhiCard>();
    addMetaObject<TenyearZhaohanCard>();
    addMetaObject<TenyearJueCard>();
    addMetaObject<XiangmianCard>();
    addMetaObject<TenyearGueCard>();
    addMetaObject<JinJianheCard>();
    addMetaObject<TenyearLingyinCard>();
    addMetaObject<JianjiYHCard>();
    addMetaObject<JijiaoCard>();
    addMetaObject<CaizhuangCard>();
    addMetaObject<LibangCard>();
    addMetaObject<QiangzhiZHCard>();
    addMetaObject<XingguCard>();
    addMetaObject<KanjiCard>();

    skills << new Zuojian << new Shouze;
}

ADD_PACKAGE(SP7)
