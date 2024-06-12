#include "doudizhu.h"
//#include "settings.h"
//#include "skill.h"
//#include "standard.h"
//#include "client.h"
#include "clientplayer.h"
#include "engine.h"
#include "maneuvering.h"
//#include "util.h"
//#include "wrapped-card.h"
#include "room.h"
#include "roomthread.h"

FeiyangCard::FeiyangCard()
{
    //mute = true;
    target_fixed = true;
    //will_throw = false;
}

void FeiyangCard::onUse(Room *, CardUseStruct &) const
{
}

class FeiyangVS : public ViewAsSkill
{
public:
    FeiyangVS() : ViewAsSkill("feiyang")
    {
        response_pattern = "@@feiyang";
        expand_pile = "#feiyang";
        attached_lord_skill = true;
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        if (selected.length() > 2 || to_select->isEquipped()) return false;

        QList<int> ids = Self->getPile("#feiyang");
		if (selected.length() == 1) {
            if (ids.contains(selected.first()->getEffectiveId()))
                return !ids.contains(to_select->getEffectiveId());
        } else if (selected.length() == 2) {
            if (ids.contains(selected.first()->getEffectiveId()) || ids.contains(selected.last()->getEffectiveId()))
                return !ids.contains(to_select->getEffectiveId());
            else
                return ids.contains(to_select->getEffectiveId());
        }
		return true;
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (cards.length() == 3) {
            FeiyangCard *c = new FeiyangCard;
            c->addSubcards(cards);
            return c;
        }

        return NULL;
    }
};

class Feiyang : public PhaseChangeSkill
{
public:
    Feiyang() : PhaseChangeSkill("feiyang")
    {
        view_as_skill = new FeiyangVS;
        attached_lord_skill = true;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Judge || !player->canDiscard(player, "j") || player->hasFlag(objectName())) return false;
        int n = 0;
        foreach (int id, player->handCards()) {
            if (player->canDiscard(player, id)) {
                n++;
                if (n >= 2)
                    break;
            }
        }
        if (n < 2) return false;

        QList<int> ids = player->getJudgingAreaID();
		room->notifyMoveToPile(player, ids, objectName(), Player::PlaceDelayedTrick, true);
        const Card *c = room->askForUseCard(player, "@@feiyang", "@feiyang");
        room->notifyMoveToPile(player, ids, objectName(), Player::PlaceDelayedTrick, false);
        if (!c) return false;

        room->setPlayerFlag(player, objectName());
        DummyCard *dummy = new DummyCard, *card = new DummyCard;
        foreach (int id, c->getSubcards()) {
            if (player->handCards().contains(id))
                dummy->addSubcard(id);
            else
                card->addSubcard(id);
        }

        LogMessage log;
        log.type = "$DiscardCardWithSkill";
        log.from = player;
        log.arg = objectName();
        log.card_str = ListI2S(dummy->getSubcards()).join("+");
        room->sendLog(log);
        room->broadcastSkillInvoke(objectName());
        room->notifySkillInvoked(player, objectName());

        CardMoveReason reason(CardMoveReason::S_REASON_THROW, player->objectName(), "feiyang", QString());
        room->moveCardTo(dummy, player, NULL, Player::DiscardPile, reason, true);

        if (player->isAlive() && room->getCardPlace(card->getEffectiveId()) == Player::PlaceDelayedTrick)
			room->throwCard(card, NULL, player);

        delete dummy;
        delete card;
        return false;
    }
};

class Bahu : public PhaseChangeSkill
{
public:
    Bahu() : PhaseChangeSkill("bahu")
    {
        frequency = Compulsory;
        attached_lord_skill = true;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Start) return false;
        room->sendCompulsoryTriggerLog(player, objectName(), true, true);
        player->drawCards(1, objectName());
        return false;
    }
};

class BahuTargetMod : public TargetModSkill
{
public:
    BahuTargetMod() : TargetModSkill("#bahu-target")
    {
        attached_lord_skill = true;
    }

    int getResidueNum(const Player *from, const Card *, const Player *) const
    {
        if (from->hasSkill("bahu"))
            return 1;
        return 0;
    }
};

DoudizhuPackage::DoudizhuPackage()
    : Package("Doudizhu")
{
    related_skills.insertMulti("bahu", "#bahu-target");

    skills << new Feiyang << new Bahu << new BahuTargetMod;

    addMetaObject<FeiyangCard>();
}

ADD_PACKAGE(Doudizhu)
