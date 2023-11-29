#include "god.h"
#include "client.h"
#include "engine.h"
#include "maneuvering.h"
#include "general.h"
#include "settings.h"
#include "clientplayer.h"
#include "wrapped-card.h"
#include "room.h"
#include "roomthread.h"
#include "json.h"

class Wushen : public FilterSkill
{
public:
    Wushen() : FilterSkill("wushen")
    {
    }

    bool viewFilter(const Card *to_select) const
    {
        Player::Place place = Sanguosha->currentRoom()->getCardPlace(to_select->getId());
        return place == Player::PlaceHand && to_select->getSuit() == Card::Heart;
    }

    const Card *viewAs(const Card *originalCard) const
    {
        Slash *slash = new Slash(originalCard->getSuit(), originalCard->getNumber());
        slash->setSkillName(objectName());
        WrappedCard *card = Sanguosha->getWrappedCard(originalCard->getId());
        card->takeOver(slash);
        return card;
    }
};

class WushenTargetMod : public TargetModSkill
{
public:
    WushenTargetMod() : TargetModSkill("#wushen-target")
    {
    }

    int getDistanceLimit(const Player *from, const Card *card, const Player *) const
    {
        if (from->hasSkill("wushen") && card->getSuit() == Card::Heart)
            return 1000;
        else
            return 0;
    }
};

class Wuhun : public TriggerSkill
{
public:
    Wuhun() : TriggerSkill("wuhun")
    {
        events << PreDamageDone;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();

        if (damage.from && damage.from != player) {
            damage.from->gainMark("&nightmare", damage.damage);
            int index = qrand() % 2 + 4;
            if (player->getGeneralName() == "shenguanyu" || (player->getGeneral2() && player->getGeneral2Name() == "shenguanyu"))
                index = 1;
            damage.from->getRoom()->broadcastSkillInvoke(objectName(), index);
            room->notifySkillInvoked(player, objectName());
        }

        return false;
    }
};

class WuhunRevenge : public TriggerSkill
{
public:
    WuhunRevenge() : TriggerSkill("#wuhun")
    {
        events << Death;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->hasSkill("wuhun");
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *shenguanyu, QVariant &data) const
    {
        DeathStruct death = data.value<DeathStruct>();
        if (death.who != shenguanyu)
            return false;

        QList<ServerPlayer *> players = room->getOtherPlayers(shenguanyu);

        int max = 0;
        foreach(ServerPlayer *player, players)
            max = qMax(max, player->getMark("&nightmare"));
        if (max == 0) return false;

        QList<ServerPlayer *> foes;
        foreach (ServerPlayer *player, players) {
            if (player->getMark("&nightmare") == max)
                foes << player;
        }

        if (foes.isEmpty())
            return false;

        ServerPlayer *foe;
        if (foes.length() == 1)
            foe = foes.first();
        else
            foe = room->askForPlayerChosen(shenguanyu, foes, "wuhun", "@wuhun-revenge");

        room->notifySkillInvoked(shenguanyu, "wuhun");

        JudgeStruct judge;
        judge.pattern = "Peach,GodSalvation";
        judge.good = true;
        judge.negative = true;
        judge.reason = "wuhun";
        judge.who = foe;

        room->judge(judge);

        if (judge.isBad()) {
            int index = qrand() % 2 + 4;
            if (shenguanyu->getGeneralName() == "shenguanyu" || (shenguanyu->getGeneral2() && shenguanyu->getGeneral2Name() == "shenguanyu"))
                index = 2;
            room->broadcastSkillInvoke("wuhun", index);
            //room->doLightbox("$WuhunAnimate", 3000);
            room->doSuperLightbox(shenguanyu, "wuhun");

            LogMessage log;
            log.type = "#WuhunRevenge";
            log.from = shenguanyu;
            log.to << foe;
            log.arg = QString::number(max);
            log.arg2 = "wuhun";
            room->sendLog(log);

            room->killPlayer(foe);
        } else {
            int index = qrand() % 2 + 4;
            if (shenguanyu->getGeneralName() == "shenguanyu" || (shenguanyu->getGeneral2() && shenguanyu->getGeneral2Name() == "shenguanyu"))
                index = 3;
            room->broadcastSkillInvoke("wuhun", index);
        }
        QList<ServerPlayer *> killers = room->getAllPlayers();
        foreach(ServerPlayer *player, killers)
            player->loseAllMarks("&nightmare");

        return false;
    }
};

static bool CompareBySuit(int card1, int card2)
{
    const Card *c1 = Sanguosha->getCard(card1);
    const Card *c2 = Sanguosha->getCard(card2);

    int a = static_cast<int>(c1->getSuit());
    int b = static_cast<int>(c2->getSuit());

    return a < b;
}

class Shelie : public PhaseChangeSkill
{
public:
    Shelie() : PhaseChangeSkill("shelie")
    {
    }

    bool onPhaseChange(ServerPlayer *shenlvmeng, Room *room) const
    {
        if (shenlvmeng->getPhase() != Player::Draw)
            return false;

        if (!shenlvmeng->askForSkillInvoke(this))
            return false;

        room->broadcastSkillInvoke(objectName());

        QList<int> card_ids = room->getNCards(5);
        qSort(card_ids.begin(), card_ids.end(), CompareBySuit);
        room->fillAG(card_ids);

        QList<int> to_get, to_throw;
        while (!card_ids.isEmpty()) {
            int card_id = room->askForAG(shenlvmeng, card_ids, false, "shelie");
            card_ids.removeOne(card_id);
            to_get << card_id;
            // throw the rest cards that matches the same suit
            const Card *card = Sanguosha->getCard(card_id);
            Card::Suit suit = card->getSuit();

            room->takeAG(shenlvmeng, card_id, false);

            QList<int> _card_ids = card_ids;
            foreach (int id, _card_ids) {
                const Card *c = Sanguosha->getCard(id);
                if (c->getSuit() == suit) {
                    card_ids.removeOne(id);
                    room->takeAG(NULL, id, false);
                    to_throw.append(id);
                }
            }
        }
        DummyCard *dummy = new DummyCard;
        if (!to_get.isEmpty()) {
            dummy->addSubcards(to_get);
            shenlvmeng->obtainCard(dummy);
        }
        dummy->clearSubcards();
        if (!to_throw.isEmpty()) {
            dummy->addSubcards(to_throw);
            CardMoveReason reason(CardMoveReason::S_REASON_NATURAL_ENTER, shenlvmeng->objectName(), objectName(), QString());
            room->throwCard(dummy, reason, NULL);
        }
        delete dummy;
        room->clearAG();
        return true;
    }
};

GongxinCard::GongxinCard()
{
}

bool GongxinCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && to_select != Self;
}

void GongxinCard::onEffect(const CardEffectStruct &effect) const
{
    Room *room = effect.from->getRoom();
    if (!effect.to->isKongcheng()) {
        QList<int> ids;
        foreach (const Card *card, effect.to->getHandcards()) {
            if (card->getSuit() == Card::Heart)
                ids << card->getEffectiveId();
        }

        int card_id = room->doGongxin(effect.from, effect.to, ids);
        if (card_id == -1) return;

        QString result = room->askForChoice(effect.from, "gongxin", "discard+put");
        effect.from->tag.remove("gongxin");
        if (result == "discard") {
            CardMoveReason reason(CardMoveReason::S_REASON_DISMANTLE, effect.from->objectName(), QString(), "gongxin", QString());
            room->throwCard(Sanguosha->getCard(card_id), reason, effect.to, effect.from);
        } else {
            effect.from->setFlags("Global_GongxinOperator");
            CardMoveReason reason(CardMoveReason::S_REASON_PUT, effect.from->objectName(), QString(), "gongxin", QString());
            room->moveCardTo(Sanguosha->getCard(card_id), effect.to, NULL, Player::DrawPile, reason, true);
            effect.from->setFlags("-Global_GongxinOperator");
        }
    }
}

class Gongxin : public ZeroCardViewAsSkill
{
public:
    Gongxin() : ZeroCardViewAsSkill("gongxin")
    {
    }

    const Card *viewAs() const
    {
        return new GongxinCard;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("GongxinCard");
    }

    int getEffectIndex(const ServerPlayer *player, const Card *) const
    {
        int index = qrand() % 2 + 1;
        if (!player->hasInnateSkill(this) && player->getMark("qinxue") > 0)
            index += 2;
        return index;
    }
};

void YeyanCard::damage(ServerPlayer *shenzhouyu, ServerPlayer *target, int point) const
{
    shenzhouyu->getRoom()->damage(DamageStruct("yeyan", shenzhouyu, target, point, DamageStruct::Fire));
}

GreatYeyanCard::GreatYeyanCard()
{
    mute = true;
    m_skillName = "yeyan";
}

bool GreatYeyanCard::targetFilter(const QList<const Player *> &, const Player *, const Player *) const
{
    Q_ASSERT(false);
    return false;
}

bool GreatYeyanCard::targetsFeasible(const QList<const Player *> &targets, const Player *) const
{
    if (subcards.length() != 4) return false;
    QList<Card::Suit> allsuits;
    foreach (int cardId, subcards) {
        const Card *card = Sanguosha->getCard(cardId);
        if (allsuits.contains(card->getSuit())) return false;
        allsuits.append(card->getSuit());
    }

    //We can only assign 2 damage to one player
    //If we select only one target only once, we assign 3 damage to the target
    if (targets.toSet().size() == 1)
        return true;
    else if (targets.toSet().size() == 2)
        return targets.size() == 3;
    return false;
}

bool GreatYeyanCard::targetFilter(const QList<const Player *> &targets, const Player *to_select,
    const Player *, int &maxVotes) const
{
    int i = 0;
    foreach(const Player *player, targets)
        if (player == to_select) i++;
    maxVotes = qMax(3 - targets.size(), 0) + i;
    return maxVotes > 0;
}

void GreatYeyanCard::use(Room *room, ServerPlayer *shenzhouyu, QList<ServerPlayer *> &targets) const
{
    int criticaltarget = 0;
    int totalvictim = 0;
    QMap<ServerPlayer *, int> map;

    foreach(ServerPlayer *sp, targets)
        map[sp]++;

    if (targets.size() == 1)
        map[targets.first()] += 2;

    foreach (ServerPlayer *sp, map.keys()) {
        if (map[sp] > 1) criticaltarget++;
        totalvictim++;
    }
    if (criticaltarget > 0) {
        room->removePlayerMark(shenzhouyu, "@flame");
        room->loseHp(HpLostStruct(shenzhouyu, 3, "yeyan", shenzhouyu));

        room->broadcastSkillInvoke("yeyan", (totalvictim > 1) ? 2 : 3);
        //room->doLightbox("$YeyanAnimate");
        room->doSuperLightbox(shenzhouyu, "yeyan");

        QList<ServerPlayer *> targets = map.keys();
        room->sortByActionOrder(targets);
        foreach(ServerPlayer *sp, targets)
            damage(shenzhouyu, sp, map[sp]);
    }
}

SmallYeyanCard::SmallYeyanCard()
{
    mute = true;
    m_skillName = "yeyan";
}

bool SmallYeyanCard::targetsFeasible(const QList<const Player *> &targets, const Player *) const
{
    return !targets.isEmpty();
}

bool SmallYeyanCard::targetFilter(const QList<const Player *> &targets, const Player *, const Player *) const
{
    return targets.length() < 3;
}

void SmallYeyanCard::use(Room *room, ServerPlayer *shenzhouyu, QList<ServerPlayer *> &targets) const
{
    room->broadcastSkillInvoke("yeyan", 1);
    //room->doLightbox("$YeyanAnimate");
    room->doSuperLightbox(shenzhouyu, "yeyan");
    room->removePlayerMark(shenzhouyu, "@flame");
    Card::use(room, shenzhouyu, targets);
}

void SmallYeyanCard::onEffect(const CardEffectStruct &effect) const
{
    damage(effect.from, effect.to, 1);
}

class Yeyan : public ViewAsSkill
{
public:
    Yeyan() : ViewAsSkill("yeyan")
    {
        frequency = Limited;
        limit_mark = "@flame";
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getMark("@flame") >= 1;
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        if (selected.length() >= 4)
            return false;

        if (to_select->isEquipped())
            return false;

        if (Self->isJilei(to_select))
            return false;

        foreach (const Card *item, selected) {
            if (to_select->getSuit() == item->getSuit())
                return false;
        }

        return true;
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (cards.length() == 0)
            return new SmallYeyanCard;
        if (cards.length() != 4)
            return NULL;

        GreatYeyanCard *card = new GreatYeyanCard;
        card->addSubcards(cards);

        return card;
    }
};

class Qinyin : public TriggerSkill
{
public:
    Qinyin() : TriggerSkill("qinyin")
    {
        events << CardsMoveOneTime << EventPhaseEnd << EventPhaseChanging;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    void perform(ServerPlayer *shenzhouyu) const
    {
        Room *room = shenzhouyu->getRoom();
        QStringList choices;
        choices << "down" << "cancel";
        QList<ServerPlayer *> all_players = room->getAllPlayers();
        foreach (ServerPlayer *player, all_players) {
            if (player->isWounded()) {
                choices.prepend("up");
                break;
            }
        }
        QString result = room->askForChoice(shenzhouyu, objectName(), choices.join("+"));
        if (result == "cancel")
            return;
        else
            room->notifySkillInvoked(shenzhouyu, "qinyin");
        if (result == "up") {
            room->broadcastSkillInvoke(objectName(), 2);
            foreach(ServerPlayer *player, all_players)
                room->recover(player, RecoverStruct(objectName(), shenzhouyu));
        } else if (result == "down") {
            foreach(ServerPlayer *player, all_players)
                room->loseHp(HpLostStruct(player, 1, "qinyin", shenzhouyu));

            int index = 1;
            if (room->findPlayer("caocao+shencaocao+yt_shencaocao"))
                index = 3;

            room->broadcastSkillInvoke(objectName(), index);
        }
    }

    bool trigger(TriggerEvent triggerEvent, Room *, ServerPlayer *shenzhouyu, QVariant &data) const
    {
        if (triggerEvent == CardsMoveOneTime) {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (shenzhouyu->getPhase() == Player::Discard && move.from == shenzhouyu
                && (move.reason.m_reason & CardMoveReason::S_MASK_BASIC_REASON) == CardMoveReason::S_REASON_DISCARD) {
                shenzhouyu->addMark("qinyin", move.card_ids.size());
            }
        } else if (triggerEvent == EventPhaseEnd && TriggerSkill::triggerable(shenzhouyu)
            && shenzhouyu->getPhase() == Player::Discard && shenzhouyu->getMark("qinyin") >= 2) {
            perform(shenzhouyu);
        } else if (triggerEvent == EventPhaseChanging) {
            shenzhouyu->setMark("qinyin", 0);
        }
        return false;
    }
};

Guixin::Guixin() : MasochismSkill("guixin")
{
}

void Guixin::onDamaged(ServerPlayer *shencc, const DamageStruct &damage) const
{
    Room *room = shencc->getRoom();
    int n = shencc->getMark(objectName() + "Times"); // mark for AI
    shencc->setMark(objectName() + "Times", 0);
    QVariant data = QVariant::fromValue(damage);
    QList<ServerPlayer *> players = room->getOtherPlayers(shencc);
    try {
        for (int i = 0; i < damage.damage; i++) {
            shencc->addMark(objectName() + "Times");
            if (shencc->askForSkillInvoke(this, data)) {
                room->broadcastSkillInvoke(objectName());

                shencc->setFlags(objectName() + "Using");
                /*
                if (players.length() >= 4 && (shencc->getGeneralName() == "shencaocao" || shencc->getGeneral2Name() == "shencaocao"))
                room->doLightbox("$GuixinAnimate");
                */
                foreach (ServerPlayer *player, players){
					room->doAnimate(QSanProtocol::S_ANIMATE_INDICATE, shencc->objectName(), player->objectName());
				}
				room->doSuperLightbox(shencc, "newguixin");

                foreach (ServerPlayer *player, players) {
                    if (player->isAlive() && !player->isAllNude()) {
                        CardMoveReason reason(CardMoveReason::S_REASON_EXTRACTION, shencc->objectName());
                        int card_id = -1;
                        if (objectName() == "guixin")
                            card_id = room->askForCardChosen(shencc, player, "hej", objectName());
                        else if (objectName() == "newguixin")
                            card_id = player->getCards("hej").at(qrand() % player->getCards("hej").length())->getEffectiveId();
                        if (card_id > 0)
                            room->obtainCard(shencc, Sanguosha->getCard(card_id), reason, room->getCardPlace(card_id) != Player::PlaceHand);

                        if (shencc->isDead()) {
                            shencc->setFlags("-" + objectName() + "Using");
                            shencc->setMark(objectName() + "Times", 0);
                            return;
                        }

                    }
                }

                shencc->turnOver();
                shencc->setFlags("-" + objectName() + "Using");
            } else
                break;
        }
        shencc->setMark(objectName() + "Times", n);
    }
    catch (TriggerEvent triggerEvent) {
        if (triggerEvent == TurnBroken || triggerEvent == StageChange) {
            shencc->setFlags("-" + objectName() + "Using");
            shencc->setMark(objectName() + "Times", n);
        }
        throw triggerEvent;
    }
}

class NewGuixin : public Guixin
{
public:
    NewGuixin() : Guixin()
    {
        setObjectName("newguixin");
    }
};

class Feiying : public DistanceSkill
{
public:
    Feiying() : DistanceSkill("feiying")
    {
    }

    int getCorrect(const Player *, const Player *to) const
    {
        if (to->hasSkill(this))
            return +1;
        else
            return 0;
    }
};

class Kuangbao : public TriggerSkill
{
public:
    Kuangbao() : TriggerSkill("kuangbao")
    {
        events << Damage << Damaged;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();

        LogMessage log;
        log.type = triggerEvent == Damage ? "#KuangbaoDamage" : "#KuangbaoDamaged";
        log.from = player;
        log.arg = QString::number(damage.damage);
        log.arg2 = objectName();
        room->sendLog(log);
        room->notifySkillInvoked(player, objectName());

        room->addPlayerMark(player, "&wrath", damage.damage);
        room->broadcastSkillInvoke(objectName());
        return false;
    }
};

class Wumou : public TriggerSkill
{
public:
    Wumou() : TriggerSkill("wumou")
    {
        frequency = Compulsory;
        events << CardUsed;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.card->isNDTrick()) {
            room->broadcastSkillInvoke(objectName());
            room->sendCompulsoryTriggerLog(player, objectName());

            int num = player->getMark("&wrath");
            if (num >= 1 && room->askForChoice(player, objectName(), "discard+losehp") == "discard") {
                player->loseMark("&wrath");
            } else
                room->loseHp(HpLostStruct(player, 1, "wumou", player));
        }

        return false;
    }
};

class Shenfen : public ZeroCardViewAsSkill
{
public:
    Shenfen() : ZeroCardViewAsSkill("shenfen")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getMark("&wrath") >= 6 && !player->hasUsed("ShenfenCard");
    }

    const Card *viewAs() const
    {
        return new ShenfenCard;
    }
};

ShenfenCard::ShenfenCard()
{
    target_fixed = true;
    mute = true;
}

void ShenfenCard::use(Room *room, ServerPlayer *shenlvbu, QList<ServerPlayer *> &) const
{
    shenlvbu->setFlags("ShenfenUsing");
    room->broadcastSkillInvoke("shenfen");
	QList<ServerPlayer *> players = room->getOtherPlayers(shenlvbu);
	foreach (ServerPlayer *player, players){
		room->doAnimate(QSanProtocol::S_ANIMATE_INDICATE, shenlvbu->objectName(), player->objectName());
	}
    room->doSuperLightbox(shenlvbu, "shenfen");
    shenlvbu->loseMark("&wrath", 6);
    try {
        foreach (ServerPlayer *player, players) {
            room->damage(DamageStruct("shenfen", shenlvbu, player));
            room->getThread()->delay();
        }

        foreach (ServerPlayer *player, players) {
            QList<const Card *> equips = player->getEquips();
            player->throwAllEquips();
            if (!equips.isEmpty())
                room->getThread()->delay();
        }

        foreach (ServerPlayer *player, players) {
            bool delay = !player->isKongcheng();
            room->askForDiscard(player, "shenfen", 4, 4);
            if (delay)
                room->getThread()->delay();
        }

        shenlvbu->turnOver();
        shenlvbu->setFlags("-ShenfenUsing");
    }
    catch (TriggerEvent triggerEvent) {
        if (triggerEvent == TurnBroken || triggerEvent == StageChange)
            shenlvbu->setFlags("-ShenfenUsing");
        throw triggerEvent;
    }
}

WuqianCard::WuqianCard()
{
}

bool WuqianCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && to_select != Self;
}

void WuqianCard::onEffect(const CardEffectStruct &effect) const
{
    Room *room = effect.to->getRoom();

    effect.from->loseMark("&wrath", 2);
    room->acquireSkill(effect.from, "wushuang");
    effect.from->setFlags("WuqianSource");
    effect.to->setFlags("WuqianTarget");
    room->addPlayerMark(effect.to, "Armor_Nullified");
}

class WuqianViewAsSkill : public ZeroCardViewAsSkill
{
public:
    WuqianViewAsSkill() : ZeroCardViewAsSkill("wuqian")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getMark("&wrath") >= 2;
    }

    const Card *viewAs() const
    {
        return new WuqianCard;
    }
};

class Wuqian : public TriggerSkill
{
public:
    Wuqian() : TriggerSkill("wuqian")
    {
        events << EventPhaseChanging << Death;
        view_as_skill = new WuqianViewAsSkill;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->hasFlag("WuqianSource");
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == EventPhaseChanging) {
            PhaseChangeStruct change = data.value<PhaseChangeStruct>();
            if (change.to != Player::NotActive)
                return false;
        }
        if (triggerEvent == Death) {
            DeathStruct death = data.value<DeathStruct>();
            if (death.who != player)
                return false;
        }

        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->hasFlag("WuqianTarget")) {
                p->setFlags("-WuqianTarget");
                if (p->getMark("Armor_Nullified") > 0)
                    room->removePlayerMark(p, "Armor_Nullified");
            }
        }
        room->detachSkillFromPlayer(player, "wushuang", false, true);

        return false;
    }
};

QixingCard::QixingCard()
{
    will_throw = false;
    handling_method = Card::MethodNone;
    target_fixed = true;
}

void QixingCard::onUse(Room *room, const CardUseStruct &card_use) const
{
    QList<int> pile = card_use.from->getPile("stars");
    QList<int> subCards = card_use.card->getSubcards();
    QList<int> to_handcard;
    QList<int> to_pile;
    foreach (int id, subCards) {
        if (pile.contains(id))
            to_handcard << id;
        else
            to_pile << id;
    }

    Q_ASSERT(to_handcard.length() == to_pile.length());

    if (to_pile.length() == 0 || to_handcard.length() != to_pile.length())
        return;

    room->broadcastSkillInvoke("qixing");
    room->notifySkillInvoked(card_use.from, "qixing");

    card_use.from->addToPile("stars", to_pile, false);

    DummyCard to_handcard_x(to_handcard);
    CardMoveReason reason(CardMoveReason::S_REASON_EXCHANGE_FROM_PILE, card_use.from->objectName());
    room->obtainCard(card_use.from, &to_handcard_x, reason, false);

    LogMessage log;
    log.type = "#QixingExchange";
    log.from = card_use.from;
    log.arg = QString::number(to_pile.length());
    log.arg2 = "qixing";
    room->sendLog(log);
}

class QixingVS : public ViewAsSkill
{
public:
    QixingVS() : ViewAsSkill("qixing")
    {
        response_pattern = "@@qixing";
        expand_pile = "stars";
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        if (selected.length() < 2 * Self->getPile("stars").length())
            return !to_select->isEquipped();

        return false;
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        int hand = 0;
        int pile = 0;
        foreach (const Card *card, cards) {
            if (Self->getHandcards().contains(card))
                hand++;
            else if (Self->getPile("stars").contains(card->getEffectiveId()))
                pile++;
        }

        if (hand == pile) {
            QixingCard *c = new QixingCard;
            c->addSubcards(cards);
            return c;
        }

        return NULL;
    }
};

class Qixing : public TriggerSkill
{
public:
    Qixing() : TriggerSkill("qixing")
    {
        view_as_skill = new QixingVS;
        events << EventPhaseEnd;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return TriggerSkill::triggerable(target) && target->getPile("stars").length() > 0
            && target->getPhase() == Player::Draw;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *shenzhuge, QVariant &) const
    {
        room->askForUseCard(shenzhuge, "@@qixing", "@qixing-exchange", -1, Card::MethodNone);
        return false;
    }
};

class QixingStart : public TriggerSkill
{
public:
    QixingStart() : TriggerSkill("#qixing")
    {
        events << DrawInitialCards << AfterDrawInitialCards;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *shenzhuge, QVariant &data) const
    {
        if (triggerEvent == DrawInitialCards) {
            room->sendCompulsoryTriggerLog(shenzhuge, "qixing");
            data = data.toInt() + 7;
        } else if (triggerEvent == AfterDrawInitialCards) {
            room->broadcastSkillInvoke("qixing");
            const Card *exchange_card = room->askForExchange(shenzhuge, "qixing", 7, 7);
            shenzhuge->addToPile("stars", exchange_card->getSubcards(), false);
        }
        return false;
    }
};

class QixingAsk : public PhaseChangeSkill
{
public:
    QixingAsk() : PhaseChangeSkill("#qixing-ask")
    {
    }

    bool onPhaseChange(ServerPlayer *target, Room *room) const
    {
        if (target->getPhase() == Player::Finish) {
            if (target->getPile("stars").length() > 0 && target->hasSkill("kuangfeng"))
                room->askForUseCard(target, "@@kuangfeng", "@kuangfeng-card", -1, Card::MethodNone);

            if (target->getPile("stars").length() > 0 && target->hasSkill("dawu"))
                room->askForUseCard(target, "@@dawu", "@dawu-card", -1, Card::MethodNone);
        }

        return false;
    }
};

class QixingClear : public TriggerSkill
{
public:
    QixingClear() : TriggerSkill("#qixing-clear")
    {
        events << EventPhaseStart << Death << EventLoseSkill;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == EventPhaseStart || triggerEvent == Death) {
            if (triggerEvent == Death) {
                DeathStruct death = data.value<DeathStruct>();
                if (death.who != player)
                    return false;
            }
            if (!player->tag.value("Qixing_user", false).toBool())
                return false;
            bool invoke = false;
            if ((triggerEvent == EventPhaseStart && player->getPhase() == Player::RoundStart) || triggerEvent == Death)
                invoke = true;
            if (!invoke)
                return false;
            QList<ServerPlayer *> players = room->getAllPlayers();
            foreach (ServerPlayer *player, players) {
                player->loseAllMarks("&kuangfeng");
                player->loseAllMarks("&dawu");
            }
            player->tag.remove("Qixing_user");
        } else if (triggerEvent == EventLoseSkill && data.toString() == "qixing") {
            player->clearOnePrivatePile("stars");
        }

        return false;
    }
};

KuangfengCard::KuangfengCard()
{
    handling_method = Card::MethodNone;
    will_throw = false;
}

bool KuangfengCard::targetFilter(const QList<const Player *> &targets, const Player *, const Player *) const
{
    return targets.isEmpty();
}

void KuangfengCard::onEffect(const CardEffectStruct &effect) const
{
    CardMoveReason reason(CardMoveReason::S_REASON_REMOVE_FROM_PILE, QString(), "kuangfeng", QString());
    effect.to->getRoom()->throwCard(this, reason, NULL);
    effect.from->tag["Qixing_user"] = true;
    effect.to->gainMark("&kuangfeng");
}

class KuangfengViewAsSkill : public OneCardViewAsSkill
{
public:
    KuangfengViewAsSkill() : OneCardViewAsSkill("kuangfeng")
    {
        response_pattern = "@@kuangfeng";
        filter_pattern = ".|.|.|stars";
        expand_pile = "stars";
    }

    const Card *viewAs(const Card *originalCard) const
    {
        KuangfengCard *kf = new KuangfengCard;
        kf->addSubcard(originalCard);
        return kf;
    }
};

class Kuangfeng : public TriggerSkill
{
public:
    Kuangfeng() : TriggerSkill("kuangfeng")
    {
        events << DamageForseen;
        view_as_skill = new KuangfengViewAsSkill;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->getMark("&kuangfeng") > 0;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (damage.nature == DamageStruct::Fire) {
            LogMessage log;
            log.type = "#GalePower";
            log.from = player;
            log.arg = QString::number(damage.damage);
            log.arg2 = QString::number(++damage.damage);
            room->sendLog(log);

            data = QVariant::fromValue(damage);
        }

        return false;
    }
};

DawuCard::DawuCard()
{
    handling_method = Card::MethodNone;
    will_throw = false;
}

bool DawuCard::targetFilter(const QList<const Player *> &targets, const Player *, const Player *) const
{
    return targets.length() < subcards.length();
}

bool DawuCard::targetsFeasible(const QList<const Player *> &targets, const Player *) const
{
    return targets.length() == subcards.length();
}

void DawuCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const
{
    CardMoveReason reason(CardMoveReason::S_REASON_REMOVE_FROM_PILE, QString(), "dawu", QString());
    room->throwCard(this, reason, NULL);

    source->tag["Qixing_user"] = true;

    foreach(ServerPlayer *target, targets)
        target->gainMark("&dawu");
}

class DawuViewAsSkill : public ViewAsSkill
{
public:
    DawuViewAsSkill() : ViewAsSkill("dawu")
    {
        response_pattern = "@@dawu";
        expand_pile = "stars";
    }

    bool viewFilter(const QList<const Card *> &, const Card *to_select) const
    {
        return Self->getPile("stars").contains(to_select->getId());
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (!cards.isEmpty()) {
            DawuCard *dw = new DawuCard;
            dw->addSubcards(cards);
            return dw;
        }

        return NULL;
    }
};

class Dawu : public TriggerSkill
{
public:
    Dawu() : TriggerSkill("dawu")
    {
        events << DamageForseen;
        view_as_skill = new DawuViewAsSkill;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->getMark("&dawu") > 0;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (damage.nature != DamageStruct::Thunder) {
            LogMessage log;
            log.type = "#FogProtect";
            log.from = player;
            log.arg = QString::number(damage.damage);
            if (damage.nature == DamageStruct::Normal)
                log.arg2 = "normal_nature";
            else if (damage.nature == DamageStruct::Fire)
                log.arg2 = "fire_nature";
            room->sendLog(log);

            return true;
        } else
            return false;
    }
};

class Renjie : public TriggerSkill
{
public:
    Renjie() : TriggerSkill("renjie")
    {
        events << Damaged << CardsMoveOneTime;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == CardsMoveOneTime) {
            if (player->getPhase() == Player::Discard) {
                CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
                if (move.from == player && (move.reason.m_reason & CardMoveReason::S_MASK_BASIC_REASON) == CardMoveReason::S_REASON_DISCARD) {
                    int n = move.card_ids.length();
                    if (n > 0) {
                        room->broadcastSkillInvoke(objectName());
                        room->notifySkillInvoked(player, objectName());
                        player->gainMark("&bear", n);
                    }
                }
            }
        } else if (triggerEvent == Damaged) {
            room->broadcastSkillInvoke(objectName());
            room->notifySkillInvoked(player, objectName());
            DamageStruct damage = data.value<DamageStruct>();
            player->gainMark("&bear", damage.damage);
        }

        return false;
    }
};

class Baiyin : public PhaseChangeSkill
{
public:
    Baiyin() : PhaseChangeSkill("baiyin")
    {
        frequency = Wake;
        waked_skills = "jilve";
    }

    bool canWake(TriggerEvent, ServerPlayer *player, QVariant &, Room *room) const
    {
        if (player->getPhase() != Player::Start || player->getMark("baiyin") > 0) return false;
        if (player->canWake("baiyin")) return true;
        if (player->getMark("&bear") >= 4) {
            LogMessage log;
            log.type = "#BaiyinWake";
            log.from = player;
            log.arg = QString::number(player->getMark("&bear"));
            room->sendLog(log);
            return true;
        }
        return false;
    }

    bool onPhaseChange(ServerPlayer *shensimayi, Room *room) const
    {
        room->broadcastSkillInvoke(objectName());
        room->notifySkillInvoked(shensimayi, objectName());
        //room->doLightbox("$BaiyinAnimate");
        room->doSuperLightbox(shensimayi, "baiyin");

        room->setPlayerMark(shensimayi, "baiyin", 1);
        if (room->changeMaxHpForAwakenSkill(shensimayi, -1, objectName()) && shensimayi->getMark("baiyin") == 1)
            room->acquireSkill(shensimayi, "jilve");

        return false;
    }
};

JilveCard::JilveCard()
{
    target_fixed = true;
    mute = true;
}

void JilveCard::onUse(Room *room, const CardUseStruct &card_use) const
{
    ServerPlayer *shensimayi = card_use.from;

    QStringList choices;
    if (!shensimayi->hasFlag("JilveZhiheng") && shensimayi->canDiscard(shensimayi, "he")) {
        if (Sanguosha->getSkill("zhiheng"))
            choices << "zhiheng";
        if (Sanguosha->getSkill("tenyearzhiheng"))
            choices << "jilve_tenyearzhiheng";
        if (Sanguosha->getSkill("mobilemouzhiheng"))
            choices << "jilve_mobilemouzhiheng";
    }
    if (!shensimayi->hasFlag("JilveWansha")) {
        if (Sanguosha->getSkill("wansha"))
            choices << "wansha";
        if (Sanguosha->getSkill("olwansha"))
            choices << "jilve_olwansha";
    }
    choices << "cancel";

    if (choices.length() == 1)
        return;

    QString choice = room->askForChoice(shensimayi, "jilve", choices.join("+"));
    if (choice == "cancel") {
        room->addPlayerHistory(shensimayi, "JilveCard", -1);
        return;
    }

    shensimayi->loseMark("&bear");
    room->notifySkillInvoked(shensimayi, "jilve");

    if (choice == "wansha") {
        shensimayi->tag["JilveWansha"] = "wansha";
        room->setPlayerFlag(shensimayi, "JilveWansha");
        room->acquireSkill(shensimayi, "wansha");
    } else if (choice == "jilve_olwansha") {
        shensimayi->tag["JilveWansha"] = "olwansha";
        room->setPlayerFlag(shensimayi, "JilveWansha");
        room->acquireSkill(shensimayi, "olwansha");
    } else if (choice == "zhiheng") {
        room->setPlayerFlag(shensimayi, "JilveZhiheng");
        room->askForUseCard(shensimayi, "@zhiheng", "@jilve-zhiheng", -1, Card::MethodDiscard);
    } else if (choice == "jilve_tenyearzhiheng") {
        room->setPlayerFlag(shensimayi, "JilveZhiheng");
        room->askForUseCard(shensimayi, "@tenyearzhiheng", "@jilve-tenyearzhiheng", -1, Card::MethodDiscard);
    } else if (choice == "jilve_mobilemouzhiheng") {
        room->setPlayerFlag(shensimayi, "JilveZhiheng");
        room->askForUseCard(shensimayi, "@mobilemouzhiheng", "@jilve-mobilemouzhiheng", -1, Card::MethodDiscard);
    }
}

class JilveViewAsSkill : public ZeroCardViewAsSkill
{
public: // wansha & zhiheng & tenyearzhiheng
    JilveViewAsSkill() : ZeroCardViewAsSkill("jilve")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->usedTimes("JilveCard") < 2 && player->getMark("&bear") > 0;
    }

    const Card *viewAs() const
    {
        return new JilveCard;
    }
};

class Jilve : public TriggerSkill
{
public:
    Jilve() : TriggerSkill("jilve")
    {
        events << CardUsed // JiZhi TenyearJizhi
            << AskForRetrial // GuiCai
            << Damaged; // FangZhu
        view_as_skill = new JilveViewAsSkill;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return TriggerSkill::triggerable(target) && target->getMark("&bear") > 0;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        player->setMark("JilveEvent", (int)triggerEvent);
        try {
            if (triggerEvent == CardUsed) {
                CardUseStruct use = data.value<CardUseStruct>();
                if (use.card && use.card->getTypeId() == Card::TypeTrick) {
                    QStringList skills;
                    const TriggerSkill *jizhi = Sanguosha->getTriggerSkill("jizhi");
                    const TriggerSkill *tenyearjizhi = Sanguosha->getTriggerSkill("tenyearjizhi");
                    if (jizhi)
                        skills << "jizhi";
                    if (tenyearjizhi)
                        skills << "jilve_tenyearjizhi";
                    if (skills.isEmpty() || !player->askForSkillInvoke("jilve_jizhi", data)) return false;
                    room->notifySkillInvoked(player, objectName());
                    player->loseMark("&bear");
                    if (room->askForChoice(player, "_jilve", skills.join("+")) == "jizhi")
                        jizhi->trigger(triggerEvent, room, player, data);
                    else
                        tenyearjizhi->trigger(triggerEvent, room, player, data);
                }
            } else if (triggerEvent == AskForRetrial) {
                const TriggerSkill *guicai = Sanguosha->getTriggerSkill("guicai");
                if (guicai && !player->isKongcheng() && player->askForSkillInvoke("jilve_guicai", data)) {
                    room->notifySkillInvoked(player, objectName());
                    player->loseMark("&bear");
                    guicai->trigger(triggerEvent, room, player, data);
                }
            } else if (triggerEvent == Damaged) {
                QStringList skills;
                const TriggerSkill *fangzhu = Sanguosha->getTriggerSkill("fangzhu");
                const TriggerSkill *mobilefangzhu = Sanguosha->getTriggerSkill("mobilefangzhu");
                if (fangzhu)
                    skills << "fangzhu";
                if (mobilefangzhu)
                    skills << "jilve_mobilefangzhu";
                if (!skills.isEmpty() && player->askForSkillInvoke("jilve_fangzhu", data)) {
                    room->notifySkillInvoked(player, objectName());
                    player->loseMark("&bear");
                    if (room->askForChoice(player, "_jilve", skills.join("+")) == "fangzhu")
                        fangzhu->trigger(triggerEvent, room, player, data);
                    else
                        mobilefangzhu->trigger(triggerEvent, room, player, data);
                }
            }
            player->setMark("JilveEvent", 0);
        }
        catch (TriggerEvent triggerEvent) {
            if (triggerEvent == StageChange || triggerEvent == TurnBroken)
                player->setMark("JilveEvent", 0);
            throw triggerEvent;
        }

        return false;
    }
};

class JilveClear : public TriggerSkill
{
public:
    JilveClear() : TriggerSkill("#jilve-clear")
    {
        events << EventPhaseChanging;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->hasFlag("JilveWansha");
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *target, QVariant &data) const
    {
        PhaseChangeStruct change = data.value<PhaseChangeStruct>();
        if (change.to != Player::NotActive)
            return false;
        QString wansha = target->tag["JilveWansha"].toString();
        if (wansha.isEmpty()) return false;
        room->detachSkillFromPlayer(target, wansha, false, true);
        return false;
    }
};

class LianpoCount : public TriggerSkill
{
public:
    LianpoCount() : TriggerSkill("#lianpo-count")
    {
        events << Death << TurnStart;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == Death) {
            DeathStruct death = data.value<DeathStruct>();
            if (death.who != player)
                return false;
            ServerPlayer *killer = death.damage ? death.damage->from : NULL;
            ServerPlayer *current = room->getCurrent();

            if (killer && current && (current->isAlive() || death.who == current)
                && current->getPhase() != Player::NotActive) {
                killer->addMark("lianpo");

                if (player->isAlive() && player->hasSkill("lianpo")) {
                    LogMessage log;
                    log.type = "#LianpoRecord";
                    log.from = killer;
                    log.to << player;

                    log.arg = current->getGeneralName();
                    room->sendLog(log);
                }
            }
        } else {
            foreach(ServerPlayer *p, room->getAlivePlayers())
                p->setMark("lianpo", 0);
        }

        return false;
    }
};

class Lianpo : public PhaseChangeSkill
{
public:
    Lianpo() : PhaseChangeSkill("lianpo")
    {
        frequency = Frequent;
    }

    int getPriority(TriggerEvent) const
    {
        return 1;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() == Player::NotActive) {
            ServerPlayer *shensimayi = room->findPlayerBySkillName("lianpo");
            if (shensimayi == NULL || shensimayi->getMark("lianpo") <= 0 || !shensimayi->askForSkillInvoke("lianpo"))
                return false;

            LogMessage log;
            log.type = "#LianpoCanInvoke";
            log.from = shensimayi;
            log.arg = QString::number(shensimayi->getMark("lianpo"));
            log.arg2 = objectName();
            room->sendLog(log);

            room->broadcastSkillInvoke(objectName());
            shensimayi->gainAnExtraTurn();
        }
        return false;
    }
};

class Juejing : public DrawCardsSkill
{
public:
    Juejing() : DrawCardsSkill("#juejing-draw")
    {
        frequency = Compulsory;
    }

    int getDrawNum(ServerPlayer *player, int n) const
    {
        if (player->isWounded() && player->hasSkill("juejing")) {
            Room *room = player->getRoom();
            room->notifySkillInvoked(player, "juejing");
            room->broadcastSkillInvoke("juejing");

            LogMessage log;
            log.type = "#YongsiGood";
            log.from = player;
            log.arg = QString::number(player->getLostHp());
            log.arg2 = "juejing";
            room->sendLog(log);
        }
        return n + player->getLostHp();
    }
};

class JuejingKeep : public MaxCardsSkill
{
public:
    JuejingKeep() : MaxCardsSkill("juejing")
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

Longhun::Longhun() : ViewAsSkill("longhun")
{
    response_or_use = true;
}

bool Longhun::isEnabledAtResponse(const Player *player, const QString &pattern) const
{
    return (pattern.contains("slash") || pattern.contains("Slash"))
        || pattern == "jink"
        || (pattern.contains("peach") && player->getMark("Global_PreventPeach") == 0)
        || pattern == "nullification";
}

bool Longhun::isEnabledAtPlay(const Player *player) const
{
    return player->isWounded() || Slash::IsAvailable(player);
}

bool Longhun::viewFilter(const QList<const Card *> &selected, const Card *card) const
{
    int n = getEffHp(Self);

    if (selected.length() >= n || card->hasFlag("using"))
        return false;

    if (n > 1 && !selected.isEmpty()) {
        Card::Suit suit = selected.first()->getSuit();
        return card->getSuit() == suit;
    }

    switch (Sanguosha->currentRoomState()->getCurrentCardUseReason()) {
    case CardUseStruct::CARD_USE_REASON_PLAY: {
        if (Self->isWounded() && card->getSuit() == Card::Heart)
            return true;
        else if (card->getSuit() == Card::Diamond) {
            FireSlash *slash = new FireSlash(Card::SuitToBeDecided, -1);
            slash->addSubcards(selected);
            slash->addSubcard(card->getEffectiveId());
            slash->deleteLater();
            return slash->isAvailable(Self);
        } else
            return false;
    }
    case CardUseStruct::CARD_USE_REASON_RESPONSE:
    case CardUseStruct::CARD_USE_REASON_RESPONSE_USE: {
        QString pattern = Sanguosha->currentRoomState()->getCurrentCardUsePattern();
        if (pattern == "jink")
            return card->getSuit() == Card::Club;
        else if (pattern == "nullification")
            return card->getSuit() == Card::Spade;
        else if (pattern == "peach" || pattern == "peach+analeptic")
            return card->getSuit() == Card::Heart;
        else if (pattern.contains("slash") || pattern.contains("Slash"))
            return card->getSuit() == Card::Diamond;
    }
    default:
        break;
    }

    return false;
}

const Card *Longhun::viewAs(const QList<const Card *> &cards) const
{
    int n = getEffHp(Self);

    if (cards.length() != n)
        return NULL;

    const Card *card = cards.first();
    Card *new_card = NULL;

    switch (card->getSuit()) {
    case Card::Spade: {
        new_card = new Nullification(Card::SuitToBeDecided, 0);
        break;
    }
    case Card::Heart: {
        new_card = new Peach(Card::SuitToBeDecided, 0);
        break;
    }
    case Card::Club: {
        new_card = new Jink(Card::SuitToBeDecided, 0);
        break;
    }
    case Card::Diamond: {
        new_card = new FireSlash(Card::SuitToBeDecided, 0);
        break;
    }
    default:
        break;
    }

    if (new_card) {
        new_card->setSkillName(objectName());
        new_card->addSubcards(cards);
    }

    return new_card;
}

int Longhun::getEffectIndex(const ServerPlayer *player, const Card *card) const
{
    if (!QFile::exists("audio/skill/"+objectName()+"1.ogg"))
		return -2;
	
	return static_cast<int>(player->getRoom()->getCard(card->getSubcards().first())->getSuit()) + 1;
}

bool Longhun::isEnabledAtNullification(const ServerPlayer *player) const
{
    int n = getEffHp(player), count = 0;
    foreach (const Card *card, player->getHandcards() + player->getEquips()) {
        if (card->getSuit() == Card::Spade)
            count++;
    }

    foreach (int id, player->getHandPile()) {
        if (Sanguosha->getCard(id)->getSuit() == Card::Spade)
            count++;
    }

    if (count >= n) return true;

    return false;
}

int Longhun::getEffHp(const Player *zhaoyun) const
{
    return qMax(1, zhaoyun->getHp());
}

class Longnu : public TriggerSkill
{
public:
    Longnu() : TriggerSkill("longnu")
    {
        events << EventPhaseStart << CardsMoveOneTime << EventPhaseChanging;
        change_skill = true;
        frequency = Compulsory;
    }

    int getPriority(TriggerEvent triggerEvent) const
    {
        if (triggerEvent == CardsMoveOneTime)
            return 6;
        return TriggerSkill::getPriority(triggerEvent);
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() != Player::Play || !player->hasSkill(this)) return false;
            room->sendCompulsoryTriggerLog(player, objectName(), true, true);
            if (player->getChangeSkillState("longnu") <= 1) {
                room->setPlayerFlag(player, "longnu1");
                room->setChangeSkillState(player, "longnu", 2);
                room->loseHp(HpLostStruct(player, 1, "longnu", player));
                if (player->isDead()) return false;
                player->drawCards(1, "longnu");
                foreach (int id, player->handCards()) {
                    const Card *c = Sanguosha->getCard(id);
                    if (c->isRed()) {
                        FireSlash *fire_slash = new FireSlash(c->getSuit(), c->getNumber());
                        fire_slash->setSkillName("longnu");
                        WrappedCard *card = Sanguosha->getWrappedCard(c->getId());
                        card->takeOver(fire_slash);
                        room->notifyUpdateCard(player, id, card);
                    }
                }
            } else if (player->getChangeSkillState("longnu") == 2) {
                room->setPlayerFlag(player, "longnu2");
                room->setChangeSkillState(player, "longnu", 1);
                room->loseMaxHp(player, 1, "longnu");
                if (player->isDead()) return false;
                player->drawCards(1, "longnu");
                foreach (int id, player->handCards()) {
                    const Card *c = Sanguosha->getCard(id);
                    if (c->isKindOf("TrickCard")) {
                        ThunderSlash *thunder_slash = new ThunderSlash(c->getSuit(), c->getNumber());
                        thunder_slash->setSkillName("longnu");
                        WrappedCard *card = Sanguosha->getWrappedCard(c->getId());
                        card->takeOver(thunder_slash);
                        room->notifyUpdateCard(player, id, card);
                    }
                }
            }
        } else if (event == EventPhaseChanging) {
            PhaseChangeStruct change = data.value<PhaseChangeStruct>();
            if (change.to != Player::NotActive) return false;
            room->filterCards(player, player->getCards("he"), true);
        } else if (event == CardsMoveOneTime) {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.to && move.to == player && move.to_place == Player::PlaceHand && player->hasSkill(this) &&
                    player->getPhase() != Player::NotActive) {
                if (player->hasFlag("longnu2")) {
                    foreach (int id, move.card_ids) {
                        const Card *c = Sanguosha->getCard(id);
                        if (c->isKindOf("TrickCard")) {
                            ThunderSlash *thunder_slash = new ThunderSlash(c->getSuit(), c->getNumber());
                            thunder_slash->setSkillName("longnu");
                            WrappedCard *card = Sanguosha->getWrappedCard(c->getId());
                            card->takeOver(thunder_slash);
                            room->notifyUpdateCard(player, id, card);
                        }
                    }
                } else if (player->hasFlag("longnu1")) {
                    foreach (int id, move.card_ids) {
                        const Card *c = Sanguosha->getCard(id);
                        if (c->isRed()) {
                            FireSlash *fire_slash = new FireSlash(c->getSuit(), c->getNumber());
                            fire_slash->setSkillName("longnu");
                            WrappedCard *card = Sanguosha->getWrappedCard(c->getId());
                            card->takeOver(fire_slash);
                            room->notifyUpdateCard(player, id, card);
                        }
                    }
                }
            }
        }
        return false;
    }
};

class LongnuTarget : public TargetModSkill
{
public:
    LongnuTarget() : TargetModSkill("#longnu-target")
    {
    }

    int getResidueNum(const Player *from, const Card *card, const Player *) const
    {
        if (from->hasSkill("longnu") && card->isKindOf("ThunderSlash") && card->getSkillName() == "longnu")
            return 1000;
        else
            return 0;
    }

    int getDistanceLimit(const Player *from, const Card *card, const Player *) const
    {
        if (from->hasSkill("longnu") && card->isKindOf("FireSlash") && card->getSkillName() == "longnu")
            return 1000;
        else
            return 0;
    }
};

class Jieying : public TriggerSkill
{
public:
    Jieying() : TriggerSkill("jieying")
    {
        events << EventPhaseStart << ChainStateChange << EventAcquireSkill << GameStart << Debut << Revived;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == GameStart || event == Debut || event == Revived || (event == EventAcquireSkill && data.toString() == objectName())) {
            if (player->isChained()) return false;
            room->sendCompulsoryTriggerLog(player, objectName(), true, true);
            room->setPlayerChained(player);
        } else if (event == ChainStateChange) {
            if (!player->isChained()) return false;
            room->sendCompulsoryTriggerLog(player, objectName(), true, true);
            return true;
        } else if (event == EventPhaseStart) {
            if (player->getPhase() != Player::Finish) return false;
            ServerPlayer *target = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@jieying-invoke", false, true);
            room->broadcastSkillInvoke(objectName());
            if (target->isChained()) return false;
            room->setPlayerChained(target);
        }
        return false;
    }
};

class JieyingKeep : public MaxCardsSkill
{
public:
    JieyingKeep() : MaxCardsSkill("#jieying-keep")
    {
    }

    int getExtra(const Player *target) const
    {
        if (target->isChained()) {
            int x = 0;
            QList<const Player *> players = target->getAliveSiblings();
            players << target;
            foreach (const Player *p, players) {
                if (p->hasSkill("jieying"))
                    x++;
            }
            return 2 * x;
        } else
            return 0;
    }
};

class Junlve : public TriggerSkill
{
public:
    Junlve() : TriggerSkill("junlve")
    {
        events << Damage << Damaged;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        room->sendCompulsoryTriggerLog(player, objectName(), true, true);
        DamageStruct damage = data.value<DamageStruct>();
        player->gainMark("&junlve", damage.damage);
        return false;
    }
};

class Cuike : public PhaseChangeSkill
{
public:
    Cuike() : PhaseChangeSkill("cuike")
    {
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Play) return false;
        int mark = player->getMark("&junlve");
        if (mark % 2 == 1) {
            ServerPlayer *target = room->askForPlayerChosen(player, room->getAlivePlayers(), objectName(), "@junlve-invoke", true, true);
            if (!target) return false;
            room->broadcastSkillInvoke(objectName());
            room->damage(DamageStruct(objectName(), player, target));
        } else {
            ServerPlayer *target = room->askForPlayerChosen(player, room->getAlivePlayers(), objectName(), "@junlve-invoke2", true, true);
            if (!target) return false;
            room->broadcastSkillInvoke(objectName());
            if (!target->isChained())
                room->setPlayerChained(target);
            if (player->canDiscard(target, "hej")) {
                int card_id = room->askForCardChosen(player, target, "hej", objectName(), false, Card::MethodDiscard);
                room->throwCard(card_id, room->getCardPlace(card_id) == Player::PlaceDelayedTrick ? NULL : target, player);
            }
        }

        if (player->getMark("&junlve") <= 7) return false;
        if (!player->askForSkillInvoke(this, QString("all"))) return false;
        room->broadcastSkillInvoke(objectName());
        player->loseAllMarks("&junlve");
        foreach (ServerPlayer *p, room->getOtherPlayers(player))
            room->doAnimate(QSanProtocol::S_ANIMATE_INDICATE, player->objectName(), p->objectName());
        foreach (ServerPlayer *p, room->getOtherPlayers(player))
            room->damage(DamageStruct(objectName(), player, p));

        return false;
    }
};

ZhanhuoCard::ZhanhuoCard()
{
}

bool ZhanhuoCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.length() < Self->getMark("&junlve") && to_select->isChained();
}

void ZhanhuoCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const
{
    room->doSuperLightbox(source, "zhanhuo");
    room->removePlayerMark(source, "@zhanhuoMark");
    source->loseAllMarks("&junlve");
    foreach (ServerPlayer *p, targets) {
        if (p->isDead()) continue;
        p->throwAllEquips();
    }
    if (source->isDead()) return;
    QList<ServerPlayer *> alives;
    foreach (ServerPlayer *p, targets) {
        if (p->isDead()) continue;
        alives << p;
    }
    if (alives.isEmpty()) return;
    ServerPlayer *target = room->askForPlayerChosen(source, alives, "zhanhuo", "@zhanhuo-damage");
    room->doAnimate(1, source->objectName(), target->objectName());
    room->damage(DamageStruct("zhanhuo", source, target, 1, DamageStruct::Fire));
}

class Zhanhuo : public ZeroCardViewAsSkill
{
public:
    Zhanhuo() : ZeroCardViewAsSkill("zhanhuo")
    {
        frequency = Limited;
        limit_mark = "@zhanhuoMark";
    }

    const Card *viewAs() const
    {
        return new ZhanhuoCard;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getMark("&junlve") > 0 && player->getMark("@zhanhuoMark") > 0;
    }
};

class OLWushen : public FilterSkill
{
public:
    OLWushen() : FilterSkill("olwushen")
    {
    }

    bool viewFilter(const Card *to_select) const
    {
        Room *room = Sanguosha->currentRoom();
        Player::Place place = room->getCardPlace(to_select->getEffectiveId());
        return to_select->getSuit() == Card::Heart && place == Player::PlaceHand;
    }

    const Card *viewAs(const Card *originalCard) const
    {
        Slash *slash = new Slash(originalCard->getSuit(), originalCard->getNumber());
        slash->setSkillName(objectName());
        WrappedCard *card = Sanguosha->getWrappedCard(originalCard->getId());
        card->takeOver(slash);
        return card;
    }
};

class OLWushenTargetMod : public TargetModSkill
{
public:
    OLWushenTargetMod() : TargetModSkill("#olwushen-target")
    {
    }

    int getResidueNum(const Player *from, const Card *card, const Player *) const
    {
        if (from->hasSkill("olwushen") && card->getSuit() == Card::Heart)
            return 1000;
        else
            return 0;
    }

    int getDistanceLimit(const Player *from, const Card *card, const Player *) const
    {
        if (from->hasSkill("olwushen") && card->getSuit() == Card::Heart)
            return 1000;
        else
            return 0;
    }
};

class OLWushenSlash : public TriggerSkill
{
public:
    OLWushenSlash() : TriggerSkill("#olwushen-slash")
    {
        events << TargetSpecified;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("Slash") || use.card->getSuit() != Card::Heart) return false;
        use.no_respond_list << "_ALL_TARGETS";
        LogMessage log;
        log.type = "#OLwushenSlash";
        log.from = player;
        log.arg = "olwushen";
        room->sendLog(log);
        //room->notifySkillInvoked(player, "olwushen");
        //room->broadcastSkillInvoke("olwushen");
        data = QVariant::fromValue(use);
        return false;
    }
};

class NewJuejing : public MaxCardsSkill
{
public:
    NewJuejing() : MaxCardsSkill("newjuejing")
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

class NewJuejingDraw : public TriggerSkill
{
public:
    NewJuejingDraw() : TriggerSkill("#newjuejing-draw")
    {
        events << EnterDying << QuitDying;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        room->sendCompulsoryTriggerLog(player, "newjuejing", true, true);
        player->drawCards(1, "newjuejing");
        return false;
    }
};

class NewLonghunVS : public ViewAsSkill
{
public:
    NewLonghunVS() : ViewAsSkill("newlonghun")
    {
        response_or_use = true;
    }

    bool isEnabledAtResponse(const Player *player, const QString &pattern) const
    {
        return (pattern.contains("slash") || pattern.contains("Slash"))
            || pattern == "jink"
            || (pattern.contains("peach") && player->getMark("Global_PreventPeach") == 0)
            || pattern == "nullification";
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->isWounded() || Slash::IsAvailable(player);
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *card) const
    {
        if (selected.length() >= 2 || card->hasFlag("using"))
            return false;

        if (!selected.isEmpty()) {
            Card::Suit suit = selected.first()->getSuit();
            return card->getSuit() == suit;
        }

        switch (Sanguosha->currentRoomState()->getCurrentCardUseReason()) {
        case CardUseStruct::CARD_USE_REASON_PLAY: {
            if (Self->isWounded() && card->getSuit() == Card::Heart)
                return true;
            else if (card->getSuit() == Card::Diamond) {
                FireSlash *slash = new FireSlash(Card::SuitToBeDecided, -1);
                slash->addSubcards(selected);
                slash->addSubcard(card->getEffectiveId());
                slash->deleteLater();
                return slash->isAvailable(Self);
            } else
                return false;
        }
        case CardUseStruct::CARD_USE_REASON_RESPONSE:
        case CardUseStruct::CARD_USE_REASON_RESPONSE_USE: {
            QString pattern = Sanguosha->currentRoomState()->getCurrentCardUsePattern();
            if (pattern == "jink")
                return card->getSuit() == Card::Club;
            else if (pattern == "nullification")
                return card->getSuit() == Card::Spade;
            else if (pattern == "peach" || pattern == "peach+analeptic")
                return card->getSuit() == Card::Heart;
            else if (pattern.contains("slash") || pattern.contains("Slash"))
                return card->getSuit() == Card::Diamond;
        }
        default:
            break;
        }
        return false;
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (cards.length() == 0 || cards.length() > 2)
            return NULL;

        const Card *card = cards.first();
        Card *new_card = NULL;

        switch (card->getSuit()) {
        case Card::Spade: {
            new_card = new Nullification(Card::SuitToBeDecided, 0);
            break;
        }
        case Card::Heart: {
            new_card = new Peach(Card::SuitToBeDecided, 0);
            break;
        }
        case Card::Club: {
            new_card = new Jink(Card::SuitToBeDecided, 0);
            break;
        }
        case Card::Diamond: {
            new_card = new FireSlash(Card::SuitToBeDecided, 0);
            break;
        }
        default:
            break;
        }

        if (new_card) {
            new_card->setSkillName(objectName());
            new_card->addSubcards(cards);
        }

        return new_card;
    }

    bool isEnabledAtNullification(const ServerPlayer *player) const
    {
        foreach (const Card *card, player->getHandcards() + player->getEquips()) {
            if (card->getSuit() == Card::Spade)
                return true;
        }

        foreach (int id, player->getHandPile()) {
            if (Sanguosha->getCard(id)->getSuit() == Card::Spade)
                return true;
        }
        return false;
    }
};

class NewLonghun : public TriggerSkill
{
public:
    NewLonghun() : TriggerSkill("newlonghun")
    {
        events << PreHpRecover << ConfirmDamage << CardUsed << CardResponded;
        view_as_skill = new NewLonghunVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == PreHpRecover) {
            RecoverStruct recover = data.value<RecoverStruct>();
            if (!recover.card || recover.card->getSkillName() != objectName()) return false;
            if (recover.card->subcardsLength() != 2) return false;
            foreach (int id, recover.card->getSubcards()) {
                if (!Sanguosha->getCard(id)->isRed()) return false;
            }
            int old = recover.recover;
            ++recover.recover;
            int now = qMin(recover.recover, player->getMaxHp() - player->getHp());
            if (now <= 0)
                return true;
            if (recover.who && now > old) {
                LogMessage log;
                log.type = "#NewlonghunRecover";
                log.from = recover.who;
                log.to << player;
                log.arg = objectName();
                log.arg2 = QString::number(now);
                room->sendLog(log);
            }

            recover.recover = now;
            data = QVariant::fromValue(recover);
        } else if (event == ConfirmDamage) {
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.card || damage.card->getSkillName() != objectName() || damage.to->isDead()) return false;
            if (damage.card->subcardsLength() != 2) return false;
            foreach (int id, damage.card->getSubcards()) {
                if (!Sanguosha->getCard(id)->isRed()) return false;
            }

            LogMessage log;
            log.type = "#NewlonghunDamage";
            log.from = player;
            log.to << damage.to;
            log.arg = objectName();
            log.arg2 = QString::number(++damage.damage);
            room->sendLog(log);

            data = QVariant::fromValue(damage);
        } else {
            if (!room->hasCurrent() || !player->canDiscard(room->getCurrent(), "he")) return false;
            const Card *card = NULL;
            if (event == CardUsed)
                card = data.value<CardUseStruct>().card;
            else
                card = data.value<CardResponseStruct>().m_card;

            if (!card || card->isKindOf("SkillCard") || card->getSkillName() != objectName()) return false;
            if (card->subcardsLength() != 2) return false;
            foreach (int id, card->getSubcards()) {
                if (!Sanguosha->getCard(id)->isBlack()) return false;
            }
            int id = room->askForCardChosen(player, room->getCurrent(), "he", objectName(), false, Card::MethodDiscard);
            room->throwCard(id, room->getCurrent(), player);
        }
        return false;
    }
};

class Duorui : public TriggerSkill
{
public:
    Duorui() : TriggerSkill("duorui")
    {
        events << Damage;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->getPhase() != Player::Play) return false;
        QStringList get_skills = player->property("duorui_skills").toStringList();
        if (!get_skills.isEmpty()) return false;
        DamageStruct damage = data.value<DamageStruct>();
        if (damage.to->isDead() || player == damage.to || !player->hasEquipArea()) return false;
        if (!player->askForSkillInvoke(this, QVariant::fromValue(damage.to))) return false;
        room->broadcastSkillInvoke(objectName());

        QStringList choices;
        for (int i = 0; i < S_EQUIP_AREA_LENGTH; i++) {
            if (player->hasEquipArea(i))
                choices << QString::number(i);
        }
        if (choices.isEmpty()) return false;
        QString choice = room->askForChoice(player, "duorui_area", choices.join("+"));
        if (player->hasEquipArea(choice.toInt()))
            player->throwEquipArea(choice.toInt());

        QStringList list;
        QString name = damage.to->getGeneralName();
        const General *g = Sanguosha->getGeneral(name);
        if (g) {
            QList<const Skill *> skills = g->getSkillList();
            foreach (const Skill *skill, skills) {
                if (!skill->isVisible()) continue;
                //if (skill->getFrequency() == Skill::Limited) continue;
                if (skill->isLimitedSkill()) continue;
                if (skill->getFrequency() == Skill::Wake) continue;
                if (skill->isLordSkill()) continue;
                if (!list.contains(skill->objectName()))
                    list << skill->objectName();
            }
        }

        if (damage.to->getGeneral2()) {
            QString name2 = damage.to->getGeneral2Name();
            const General *g2 = Sanguosha->getGeneral(name2);
            if (g2) {
                QList<const Skill *> skills2 = g2->getSkillList();
                foreach (const Skill *skill, skills2) {
                    if (!skill->isVisible()) continue;
                    //if (skill->getFrequency() == Skill::Limited) continue;
                    if (skill->isLimitedSkill()) continue;
                    if (skill->getFrequency() == Skill::Wake) continue;
                    if (skill->isLordSkill()) continue;
                    if (!list.contains(skill->objectName()))
                        list << skill->objectName();
                }
            }
        }
        if (list.isEmpty()) return false;

        QString skill = room->askForChoice(player, objectName(), list.join("+"), data);
        LogMessage log;
        log.type = "#DuoruiInvalidity";
        log.from = player;
        log.to << damage.to;
        log.arg = skill;
        room->sendLog(log);

        QStringList sks = damage.to->property("duorui_invalidity_skills").toStringList();
        if (!sks.contains(skill)) {
            sks << skill;
            room->setPlayerProperty(damage.to, "duorui_invalidity_skills", sks);
            if (damage.to->getMark("&duorui+:+" + skill) <= 0)
                room->addPlayerMark(damage.to, "&duorui+:+" + skill);
            foreach(ServerPlayer *p, room->getAllPlayers())
                room->filterCards(p, p->getCards("he"), true);

            JsonArray args;
            args << QSanProtocol::S_GAME_EVENT_UPDATE_SKILL;
            room->doBroadcastNotify(QSanProtocol::S_COMMAND_LOG_EVENT, args);
        }

        QStringList geters = damage.to->tag["duorui_geters"].toStringList();
        if (!geters.contains(player->objectName())) {
            geters << player->objectName();
            damage.to->tag["duorui_geters"] = geters;
        }
        if (get_skills.contains(skill)) return false;
        if (!player->hasSkill(skill, true)) {
            get_skills << skill;
            room->setPlayerProperty(player, "duorui_skills", skill);
            room->acquireSkill(player, skill);
        }
        return false;
    }
};

class DuoruiClear : public TriggerSkill
{
public:
    DuoruiClear() : TriggerSkill("#duorui-clear")
    {
        events << EventPhaseChanging << Death;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        QStringList sks = player->property("duorui_invalidity_skills").toStringList();
        if (sks.isEmpty()) return false;
        if (event == EventPhaseChanging) {
            if (player->isDead()) return false;
            if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
        } else {
            if (data.value<DeathStruct>().who != player) return false;
        }

        room->setPlayerProperty(player, "duorui_invalidity_skills", QStringList());
        foreach (QString sk, sks) {
            if (player->getMark("&duorui+:+" + sk) > 0)
                room->setPlayerMark(player, "&duorui+:+" + sk, 0);
        }

        foreach(ServerPlayer *p, room->getAllPlayers())
            room->filterCards(p, p->getCards("he"), false);

        JsonArray args;
        args << QSanProtocol::S_GAME_EVENT_UPDATE_SKILL;
        room->doBroadcastNotify(QSanProtocol::S_COMMAND_LOG_EVENT, args);

        QStringList geters = player->tag["duorui_geters"].toStringList();
        foreach (QString name, geters) {
            ServerPlayer *p = room->findChild<ServerPlayer *>(name);
            if (!p || p->isDead()) continue;
            QStringList get_skills = p->property("duorui_skills").toStringList();
            if (get_skills.isEmpty()) continue;

            QStringList lose;
            foreach (QString sk, get_skills) {
                if (!p->hasSkill(sk, true)) continue;
                lose << "-" + sk;
            }
            room->setPlayerProperty(p, "duorui_skills", QStringList());
            if (lose.isEmpty()) continue;
            room->handleAcquireDetachSkills(p, lose);
        }
        return false;
    }
};

class DuoruiInvalidity : public InvaliditySkill
{
public:
    DuoruiInvalidity() : InvaliditySkill("#duorui-inv")
    {
    }

    bool isSkillValid(const Player *player, const Skill *skill) const
    {
        QStringList sks = player->property("duorui_invalidity_skills").toStringList();
        return !sks.contains(skill->objectName());
    }
};

class Zhiti : public MaxCardsSkill
{
public:
    Zhiti() : MaxCardsSkill("zhiti")
    {
    }

    int getExtra(const Player *target) const
    {
        int extra = 0;
        foreach(const Player *p, target->parent()->findChildren<const Player *>())
        {
            if (p->isAlive() && p->hasSkill(this) && p->inMyAttackRange(target))
                extra++;
        }
        if (target->isWounded())
            return -extra;
        else
            return 0;
    }
};

class ZhitiEffect : public TriggerSkill
{
public:
    ZhitiEffect() : TriggerSkill("#zhiti-effect")
    {
        events << Pindian << Damage << Damaged;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        ServerPlayer *szy = NULL;
        if (event == Pindian) {
            PindianStruct *pd = data.value<PindianStruct *>();
            if (pd->from->hasSkill("zhiti") && pd->success && pd->from->inMyAttackRange(pd->to))
                szy = pd->from;
            if (pd->to->hasSkill("zhiti") && pd->to_number > pd->from_number && pd->to->inMyAttackRange(pd->from))
                szy = pd->to;
        } else {
            DamageStruct damage = data.value<DamageStruct>();
            if (event == Damage) {
                if (!player->hasSkill("zhiti") || damage.to->isDead() || !player->inMyAttackRange(damage.to)) return false;
                if (!damage.card || !damage.card->isKindOf("Duel")) return false;
                szy = player;
            } else {
                if (!player->hasSkill("zhiti") || !damage.from || damage.from->isDead() || !damage.from->isWounded()
                        || !player->inMyAttackRange(damage.from)) return false;
                szy = player;
            }
        }
        if (szy == NULL) return false;

        QStringList areas;
        for (int i = 0; i < 5; i++) {
            if (szy->hasEquipArea(i)) continue;
            areas << QString::number(i);
        }
        if (areas.isEmpty()) return false;
        room->sendCompulsoryTriggerLog(szy, "zhiti", true, true);
        QString area = room->askForChoice(szy, "zhiti", areas.join("+"));
        if (szy->hasEquipArea(area.toInt())) return false;
        szy->obtainEquipArea(area.toInt());
        return false;
    }
};

PoxiCard::PoxiCard()
{
}

bool PoxiCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && to_select != Self && !to_select->isKongcheng();
}

void PoxiCard::onEffect(const CardEffectStruct &effect) const
{
    Room *room = effect.from->getRoom();
    QList<int> hand;
    if (!effect.to->isKongcheng()) {
        hand = effect.to->handCards();

        LogMessage log;
        log.type = "$ViewAllCards";
        log.from = effect.from;
        log.to << effect.to;
        log.card_str = IntList2StringList(hand).join("+");
        room->sendLog(log, effect.from);

        room->notifyMoveToPile(effect.from, hand, "poxi", Player::PlaceHand, true);
    }

    const Card *c = room->askForUseCard(effect.from, "@@poxi", "@poxi:" + effect.to->objectName());
    if (!hand.isEmpty())
        room->notifyMoveToPile(effect.from, hand, "poxi", Player::PlaceHand, false);

    if (!c) return;

    QList<int> from_ids, to_ids;
    foreach (int id, c->getSubcards()) {
        if (hand.contains(id))
            to_ids << id;
        else
            from_ids << id;
    }

    QList<CardsMoveStruct> moves;
    if (!from_ids.isEmpty()) {
        CardMoveReason reason1(CardMoveReason::S_REASON_THROW, effect.from->objectName(), NULL, "poxi", QString());
        CardsMoveStruct move1(from_ids, effect.from, NULL, Player::PlaceHand, Player::DiscardPile, reason1);
        moves << move1;
        LogMessage log;
        log.type = "$DiscardCard";
        log.from = effect.from;
        log.card_str = IntList2StringList(from_ids).join("+");
        room->sendLog(log);

    }
    if (!to_ids.isEmpty()) {
        CardMoveReason reason2(CardMoveReason::S_REASON_DISMANTLE, effect.from->objectName(), effect.to->objectName(), "poxi", QString());
        CardsMoveStruct move2(to_ids, effect.to, NULL, Player::PlaceHand, Player::DiscardPile, reason2);
        moves << move2;
        LogMessage log;
        log.type = "$DiscardCardByOther";
        log.from = effect.from;
        log.to << effect.to;
        log.card_str = IntList2StringList(to_ids).join("+");
        room->sendLog(log);
    }

    if (!moves.isEmpty()) {
        room->moveCardsAtomic(moves, true);
        int length = from_ids.length();
        switch (length) {
        case 0:
            if (effect.from->getMaxHp() > 0)
                room->loseMaxHp(effect.from, 1, "poxi");
            break;

        case 1:
            room->addMaxCards(effect.from, -1);
            effect.from->endPlayPhase();
            break;

        case 3:
            room->recover(effect.from, RecoverStruct("poxi", effect.from));
            break;

        case 4:
            effect.from->drawCards(4, "poxi");
            break;

        default:
            break;
        }
    }
}

PoxiDisCard::PoxiDisCard()
{
    mute = true;
    handling_method = Card::MethodDiscard;
    will_throw = false;
    target_fixed = true;
    m_skillName = "poxi";
}

void PoxiDisCard::onUse(Room *, const CardUseStruct &) const
{
}

class Poxi : public ViewAsSkill
{
public:
    Poxi() : ViewAsSkill("poxi")
    {
        expand_pile = "#poxi";
        response_pattern = "@@poxi";
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        if (Sanguosha->currentRoomState()->getCurrentCardUsePattern() == "@@poxi") {
            if (to_select->isEquipped() || selected.length() > 3 || Self->isJilei(to_select)) return false;
            foreach (const Card *c, selected) {
                if (c->getSuit() == to_select->getSuit())
                    return false;
            }
            return Self->getPile("#poxi").contains(to_select->getEffectiveId()) || Self->hasCard(to_select);
        };
        return false;
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (Sanguosha->currentRoomState()->getCurrentCardUsePattern() == "@@poxi") {
            if (cards.length() != 4)
                return NULL;
            PoxiDisCard *c = new PoxiDisCard;
            c->addSubcards(cards);
            return c;
        }
        return new PoxiCard;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("PoxiCard");
    }
};

class Jieyingg : public PhaseChangeSkill
{
public:
    Jieyingg() : PhaseChangeSkill("jieyingg")
    {
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() == Player::RoundStart) {
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (p->getMark("&jygying") > 0)
                    return false;
            }
            room->sendCompulsoryTriggerLog(player, objectName(), true, true);
            player->gainMark("&jygying");
        } else if (player->getPhase() == Player::Finish) {
            if (player->getMark("&jygying") <= 0) return false;
            ServerPlayer *target = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@jieyingg-mark", true, true);
            if (!target) return false;
            room->broadcastSkillInvoke(objectName());
            int n = player->getMark("&jygying");
            player->loseAllMarks("&jygying");
            target->gainMark("&jygying", n);
        }
        return false;
    }
};

class jieyinggEffect : public TriggerSkill
{
public:
    jieyinggEffect() : TriggerSkill("#jieyingg-effect")
    {
        events << DrawNCards << EventPhaseChanging;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive() && target->getMark("&jygying") > 0;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == DrawNCards) {
            int length = 0;
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (p->isDead() || !p->hasSkill("jieyingg")) continue;
                room->notifySkillInvoked(p, "jieyingg");
                room->broadcastSkillInvoke("jieyingg");
                length++;
            }
            if (length <= 0) return false;
            LogMessage log;
            log.type = "#HuaijuDraw";
            log.from = player;
            log.arg = "jieyingg";
            log.arg2 = QString::number(length);
            room->sendLog(log);
            data = QVariant::fromValue(data.toInt() + length);
        } else {
            if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (player->isDead() || player->getMark("&jygying") <= 0) return false;
                if (p->isDead() || !p->hasSkill("jieyingg")) continue;
                room->sendCompulsoryTriggerLog(p, "jieyingg", true, true);
                int n = player->getMark("&jygying");
                player->loseAllMarks("&jygying");
                p->gainMark("&jygying", n);
                if (player->isDead()) return false;
                if (p->isDead() || player->isKongcheng()) continue;
                DummyCard *handcards = player->wholeHandCards();
                CardMoveReason reason(CardMoveReason::S_REASON_EXTRACTION, p->objectName());
                room->obtainCard(p, handcards, reason, false);
                delete handcards;
            }
        }
        return false;
    }
};

class JieyinggKeep : public MaxCardsSkill
{
public:
    JieyinggKeep() : MaxCardsSkill("#jieyingg-keep")
    {
        frequency = NotFrequent;
    }

    int getExtra(const Player *target) const
    {
        if (target->getMark("&jygying") > 0) {
            int n = 0;
            foreach (const Player *p, target->parent()->findChildren<const Player *>()) {
                if (p->isAlive() && p->hasSkill("jieyingg"))
                    n++;
            }
            return n;
        } else
            return 0;
    }
};

class JieyinggTargetMod : public TargetModSkill
{
public:
    JieyinggTargetMod() : TargetModSkill("#jieyingg-target")
    {
        frequency = NotFrequent;
    }

    int getResidueNum(const Player *from, const Card *, const Player *) const
    {
        if (from->getMark("&jygying") > 0) {
            int n = 0;
            foreach (const Player *p, from->parent()->findChildren<const Player *>()) {
                if (p->isAlive() && p->hasSkill("jieyingg"))
                    n++;
            }
            return n;
        } else
            return 0;
    }
};

class OLDuorui : public TriggerSkill
{
public:
    OLDuorui() : TriggerSkill("olduorui")
    {
        events << Damage;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->getPhase() != Player::Play) return false;
        DamageStruct damage = data.value<DamageStruct>();
        if (damage.to->isDead()) return false;
        QStringList dr = damage.to->property("olduorui_invalidity_skills").toStringList();
        if (!dr.isEmpty()) return false;

        QStringList list;
        QString name = damage.to->getGeneralName();
        const General *g = Sanguosha->getGeneral(name);
        if (g) {
            QList<const Skill *> skills = g->getSkillList();
            foreach (const Skill *skill, skills) {
                if (!skill->isVisible()) continue;
                if (!list.contains(skill->objectName()))
                    list << skill->objectName();
            }
        }

        if (damage.to->getGeneral2()) {
            QString name2 = damage.to->getGeneral2Name();
            const General *g2 = Sanguosha->getGeneral(name2);
            if (g2) {
                QList<const Skill *> skills2 = g2->getSkillList();
                foreach (const Skill *skill, skills2) {
                    if (!skill->isVisible()) continue;
                    if (!list.contains(skill->objectName()))
                        list << skill->objectName();
                }
            }
        }
        if (list.isEmpty()) return false;

        if (!player->askForSkillInvoke(this, QVariant::fromValue(damage.to))) return false;
        room->broadcastSkillInvoke(objectName());
        QString skill = room->askForChoice(player, objectName(), list.join("+"), data);
        dr << skill;
        room->setPlayerProperty(damage.to, "olduorui_invalidity_skills", dr);

        LogMessage log;
        log.type = "#DuoruiInvalidity";
        log.from = player;
        log.to << damage.to;
        log.arg = skill;
        room->sendLog(log);

        if (damage.to->getMark("&olduorui+:+" + skill) <= 0)
            room->addPlayerMark(damage.to, "&olduorui+:+" + skill);

        foreach(ServerPlayer *p, room->getAllPlayers())
            room->filterCards(p, p->getCards("he"), true);

        JsonArray args;
        args << QSanProtocol::S_GAME_EVENT_UPDATE_SKILL;
        room->doBroadcastNotify(QSanProtocol::S_COMMAND_LOG_EVENT, args);

        player->endPlayPhase();
        return false;
    }
};

class OLDuoruiClear : public TriggerSkill
{
public:
    OLDuoruiClear() : TriggerSkill("#olduorui-clear")
    {
        events << EventPhaseChanging << Death;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        QStringList sks = player->property("olduorui_invalidity_skills").toStringList();
        if (sks.isEmpty()) return false;
        if (event == EventPhaseChanging) {
            if (player->isDead()) return false;
            if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
        } else {
            if (data.value<DeathStruct>().who != player) return false;
        }

        room->setPlayerProperty(player, "olduorui_invalidity_skills", QStringList());
        foreach (QString sk, sks) {
            if (player->getMark("&olduorui+:+" + sk) > 0)
                room->setPlayerMark(player, "&olduorui+:+" + sk, 0);
        }

        foreach(ServerPlayer *p, room->getAllPlayers())
            room->filterCards(p, p->getCards("he"), false);

        JsonArray args;
        args << QSanProtocol::S_GAME_EVENT_UPDATE_SKILL;
        room->doBroadcastNotify(QSanProtocol::S_COMMAND_LOG_EVENT, args);

        return false;
    }
};

class OLDuoruiInvalidity : public InvaliditySkill
{
public:
    OLDuoruiInvalidity() : InvaliditySkill("#olduorui-inv")
    {
    }

    bool isSkillValid(const Player *player, const Skill *skill) const
    {
        QStringList sks = player->property("olduorui_invalidity_skills").toStringList();
        return !sks.contains(skill->objectName());
    }
};

class OLZhiti : public MaxCardsSkill
{
public:
    OLZhiti() : MaxCardsSkill("olzhiti")
    {
    }

    int getExtra(const Player *target) const
    {
        int extra = 0;
        int wounded = 0;
        foreach(const Player *p, target->parent()->findChildren<const Player *>())
        {
            if (p->isAlive() && p->hasSkill(this) && p->inMyAttackRange(target) && target->isWounded())
                extra++;
            if (p->isAlive() && p->isWounded() && target->hasSkill(this))
                wounded++;
        }
        wounded = qMin(1, wounded);
        return -extra + wounded;
    }
};

class OLZhitiEffect : public TriggerSkill
{
public:
    OLZhitiEffect() : TriggerSkill("#olzhiti-effect")
    {
        events << DrawNCards << EventPhaseChanging;
        frequency = Compulsory;
    }

    int wounded(Room *room) const
    {
        int num = 0;
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            if (p->isWounded())
                num++;
        }
        return num;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == DrawNCards) {
            if (wounded(room) < 3) return false;
            room->sendCompulsoryTriggerLog(player, "olzhiti", true, true);
            data = data.toInt() + 1;
        } else {
            if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
            if (wounded(room) < 5) return false;
            QList<ServerPlayer *> targets;
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (!p->hasEquipArea()) continue;
                targets << p;
            }
            if (targets.isEmpty()) return false;
            ServerPlayer *target = room->askForPlayerChosen(player, targets, "olzhiti", "@olzhiti-throw", true, true);
            if (!target) return false;
            room->broadcastSkillInvoke("olzhiti");
            QList<int> areas;
            for (int i = 0; i < 5; i++) {
                if (!target->hasEquipArea(i)) continue;
                areas << i;
            }
            if (areas.isEmpty()) return false;
            int area = areas.at(qrand() % areas.length());
            target->throwEquipArea(area);
        }
        return false;
    }
};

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
            Card *card = Sanguosha->cloneCard(user_string.split("+").first(), Card::SuitToBeDecided, -1);
            if (card) {
                card->deleteLater();
                card->addSubcards(subcards);
                card->setSkillName("shouli");
            }
            return card && card->targetFilter(targets, to_select, Self) && !Self->isProhibited(to_select, card, targets);
        }
    } else if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE)
        return false;

    Slash *slash = new Slash(Card::SuitToBeDecided, -1);
    slash->setSkillName("shouli");
    slash->addSubcards(subcards);
    slash->deleteLater();
    return slash->targetFilter(targets, to_select, Self) && !Self->isProhibited(to_select, slash, targets);
}

bool ShouliCard::targetFixed() const
{
    if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
        if (!user_string.isEmpty()) {
            Card *card = Sanguosha->cloneCard(user_string.split("+").first(), Card::SuitToBeDecided, -1);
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
            Card * card = Sanguosha->cloneCard(user_string.split("+").first(), Card::SuitToBeDecided, -1);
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

    if (user_string.contains("slash") || user_string.contains("Slash")) {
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
    } else if (user_string.contains("jink") || user_string.contains("Jink")) {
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

void ShencaiCard::onEffect(const CardEffectStruct &effect) const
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
        Room *room = Sanguosha->currentRoom();
        Player::Place place = room->getCardPlace(to_select->getEffectiveId());
        return place == Player::PlaceHand && to_select->isKindOf("TrickCard") &&
                !to_select->isKindOf("SingleTargetTrick") && !to_select->isKindOf("DelayedTrick");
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
        else
            return 0;
    }

    int getDistanceLimit(const Player *from, const Card *card, const Player *) const
    {
        if (from->hasSkill("xunshi") && card->getSuit()>5)
            return 1000;
        else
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

void TuoyuCard::onUse(Room *, const CardUseStruct &) const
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
    General *shenguanyu = new General(this, "shenguanyu", "god", 5); // LE 001
    shenguanyu->addSkill(new Wushen);
    shenguanyu->addSkill(new WushenTargetMod);
    shenguanyu->addSkill(new Wuhun);
    shenguanyu->addSkill(new WuhunRevenge);
    related_skills.insertMulti("wushen", "#wushen-target");
    related_skills.insertMulti("wuhun", "#wuhun");

    General *ol_shenguanyu = new General(this, "ol_shenguanyu", "god", 5);
    ol_shenguanyu->addSkill(new OLWushen);
    ol_shenguanyu->addSkill(new OLWushenTargetMod);
    ol_shenguanyu->addSkill(new OLWushenSlash);
    ol_shenguanyu->addSkill("wuhun");
    related_skills.insertMulti("olwushen", "#olwushen-target");
    related_skills.insertMulti("olwushen", "#olwushen-slash");

    General *shenlvmeng = new General(this, "shenlvmeng", "god", 3); // LE 002
    shenlvmeng->addSkill(new Shelie);
    shenlvmeng->addSkill(new Gongxin);

    General *shenzhouyu = new General(this, "shenzhouyu", "god"); // LE 003
    shenzhouyu->addSkill(new Qinyin);
    shenzhouyu->addSkill(new Yeyan);

    General *shenzhugeliang = new General(this, "shenzhugeliang", "god", 3); // LE 004
    shenzhugeliang->addSkill(new Qixing);
    shenzhugeliang->addSkill(new QixingStart);
    shenzhugeliang->addSkill(new QixingAsk);
    shenzhugeliang->addSkill(new QixingClear);
    shenzhugeliang->addSkill(new FakeMoveSkill("qixing"));
    shenzhugeliang->addSkill(new Kuangfeng);
    shenzhugeliang->addSkill(new Dawu);
    related_skills.insertMulti("qixing", "#qixing");
    related_skills.insertMulti("qixing", "#qixing-ask");
    related_skills.insertMulti("qixing", "#qixing-clear");
    related_skills.insertMulti("qixing", "#qixing-fake-move");

    General *shencaocao = new General(this, "shencaocao", "god", 3); // LE 005
    shencaocao->addSkill(new Guixin);
    shencaocao->addSkill(new Feiying);

    General *new_shencaocao = new General(this, "new_shencaocao", "god", 3);
    new_shencaocao->addSkill(new NewGuixin);
    new_shencaocao->addSkill("feiying");

    General *shenlvbu = new General(this, "shenlvbu", "god", 5); // LE 006
    shenlvbu->addSkill(new Kuangbao);
    shenlvbu->addSkill(new MarkAssignSkill("&wrath", 2));
    shenlvbu->addSkill(new Wumou);
    shenlvbu->addSkill(new Wuqian);
    shenlvbu->addSkill(new Shenfen);
    related_skills.insertMulti("kuangbao", "#&wrath-2");

    General *shenzhaoyun = new General(this, "shenzhaoyun", "god", 2); // LE 007
    shenzhaoyun->addSkill(new JuejingKeep);
    shenzhaoyun->addSkill(new Juejing);
    shenzhaoyun->addSkill(new Longhun);
    related_skills.insertMulti("juejing", "#juejing-draw");

    General *new_shenzhaoyun = new General(this, "new_shenzhaoyun", "god", 2);
    new_shenzhaoyun->addSkill(new NewJuejing);
    new_shenzhaoyun->addSkill(new NewJuejingDraw);
    new_shenzhaoyun->addSkill(new NewLonghun);
    related_skills.insertMulti("newjuejing", "#newjuejing-draw");

    General *shensimayi = new General(this, "shensimayi", "god", 4); // LE 008
    shensimayi->addSkill(new Renjie);
    shensimayi->addSkill(new Baiyin);
    shensimayi->addRelateSkill("jilve");
    related_skills.insertMulti("jilve", "#jilve-clear");
    shensimayi->addSkill(new Lianpo);
    shensimayi->addSkill(new LianpoCount);
    related_skills.insertMulti("lianpo", "#lianpo-count");

    General *shenliubei = new General(this, "shenliubei", "god", 6);
    shenliubei->addSkill(new Longnu);
    shenliubei->addSkill(new LongnuTarget);
    shenliubei->addSkill(new Jieying);
    shenliubei->addSkill(new JieyingKeep);
    related_skills.insertMulti("longnu", "#longnu-target");
    related_skills.insertMulti("jieying", "#jieying-keep");

    General *shenluxun = new General(this, "shenluxun", "god");
    shenluxun->addSkill(new Junlve);
    shenluxun->addSkill(new Cuike);
    shenluxun->addSkill(new Zhanhuo);

    General *shenzhangliao = new General(this, "shenzhangliao", "god");
    shenzhangliao->addSkill(new Duorui);
    shenzhangliao->addSkill(new DuoruiClear);
    shenzhangliao->addSkill(new DuoruiInvalidity);
    shenzhangliao->addSkill(new Zhiti);
    shenzhangliao->addSkill(new ZhitiEffect);
    related_skills.insertMulti("duorui", "#duorui-clear");
    related_skills.insertMulti("duorui", "#duorui-inv");
    related_skills.insertMulti("zhiti", "#zhiti-effect");

    General *ol_shenzhangliao = new General(this, "ol_shenzhangliao", "god");
    ol_shenzhangliao->addSkill(new OLDuorui);
    ol_shenzhangliao->addSkill(new OLDuoruiClear);
    ol_shenzhangliao->addSkill(new OLDuoruiInvalidity);
    ol_shenzhangliao->addSkill(new OLZhiti);
    ol_shenzhangliao->addSkill(new OLZhitiEffect);
    related_skills.insertMulti("olduorui", "#olduorui-clear");
    related_skills.insertMulti("olduorui", "#olduorui-inv");
    related_skills.insertMulti("olzhiti", "#olzhiti-effect");

    General *shenganning = new General(this, "shenganning", "god", 6, true, false, false, 3);
    shenganning->addSkill(new Poxi);
    shenganning->addSkill(new Jieyingg);
    shenganning->addSkill(new jieyinggEffect);
    shenganning->addSkill(new JieyinggKeep);
    shenganning->addSkill(new JieyinggTargetMod);
    related_skills.insertMulti("jieyingg", "#jieyingg-effect");
    related_skills.insertMulti("jieyingg", "#jieyingg-keep");
    related_skills.insertMulti("jieyingg", "#jieyingg-target");

    General *shencaopi = new General(this, "shencaopi", "god", 6, true, true);
    shencaopi->addSkill(new Chuyuan);
    shencaopi->addSkill(new ChuyuanKeep);
    shencaopi->addSkill(new Dengji);
    shencaopi->addRelateSkill("tianxing");
    shencaopi->addRelateSkill("tenyearrende");
    shencaopi->addRelateSkill("tenyearzhiheng");
    shencaopi->addRelateSkill("olluanji");
    shencaopi->addRelateSkill("olfangquan");
    related_skills.insertMulti("chuyuan", "#chuyuan-keep");

    General *shenzhenji = new General(this, "shenzhenji", "god", 4, false, true);
    shenzhenji->addSkill(new Shenfu);
    shenzhenji->addSkill(new Qixian);

    General *shenlvbu3 = new General(this, "shenlvbu3", "god", 4, true, true);
    shenlvbu3->addSkill("wushuang");
    shenlvbu3->addSkill(new Shenqu);
    shenlvbu3->addSkill(new Jiwu);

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

    addMetaObject<GongxinCard>();
    addMetaObject<YeyanCard>();
    addMetaObject<ShenfenCard>();
    addMetaObject<GreatYeyanCard>();
    addMetaObject<SmallYeyanCard>();
    addMetaObject<QixingCard>();
    addMetaObject<KuangfengCard>();
    addMetaObject<DawuCard>();
    addMetaObject<WuqianCard>();
    addMetaObject<JilveCard>();
    addMetaObject<ZhanhuoCard>();
    addMetaObject<PoxiCard>();
    addMetaObject<PoxiDisCard>();
    addMetaObject<JiwuCard>();
    addMetaObject<PingxiangCard>();
    addMetaObject<ShouliCard>();
    addMetaObject<ShencaiCard>();
    addMetaObject<TuoyuCard>();

    skills << new Jilve << new JilveClear << new Tianxing << new Cuixin << new CuixinTargetMod;
}

ADD_PACKAGE(God)

