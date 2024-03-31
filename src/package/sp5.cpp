#include "sp5.h"
#include "settings.h"
//#include "skill.h"
//#include "standard.h"
//#include "client.h"
#include "clientplayer.h"
//#include "clientstruct.h"
#include "engine.h"
//#include "maneuvering.h"
//#include "util.h"
//#include "wrapped-card.h"
#include "room.h"
#include "roomthread.h"
//#include "json.h"
#include "yjcm2013.h"
#include "wind.h"

ZhouxuanzCard::ZhouxuanzCard()
{
    mute = true;
    will_throw = false;
    target_fixed = true;
    handling_method = Card::MethodNone;
}

void ZhouxuanzCard::onUse(Room *, CardUseStruct &) const
{
}

class ZhouxuanzVS :public OneCardViewAsSkill
{
public:
    ZhouxuanzVS() :OneCardViewAsSkill("zhouxuanz")
    {
        expand_pile = "spzhxuan";
        response_pattern = "@@zhouxuanz";
        filter_pattern = ".|.|.|spzhxuan";
    }

    const Card *viewAs(const Card *originalCard) const
    {
        ZhouxuanzCard *card = new ZhouxuanzCard;
        card->addSubcard(originalCard);
        return card;
    }
};

class Zhouxuanz : public TriggerSkill
{
public:
    Zhouxuanz() : TriggerSkill("zhouxuanz")
    {
        events << EventPhaseStart << EventPhaseEnd << CardUsed << CardResponded;
        view_as_skill = new ZhouxuanzVS;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->isKongcheng() || player->getPhase() != Player::Discard) return false;
            int num = 5 - player->getPile("spzhxuan").length();
            if (num <= 0) return false;
            const Card *card = room->askForExchange(player, objectName(), num, 1, false, "@zhouxuanz-put", true);
            if (!card) return false;

            LogMessage log;
            log.type = "#InvokeSkill";
            log.from = player;
            log.arg = objectName();
            room->sendLog(log);
            room->notifySkillInvoked(player, objectName());
            room->broadcastSkillInvoke(objectName());

            player->addToPile("spzhxuan", card);
        } else if (event == EventPhaseEnd) {
            if (player->getPhase() != Player::Play || player->getPile("spzhxuan").isEmpty()) return false;
            room->sendCompulsoryTriggerLog(player, objectName());
            player->clearOnePrivatePile("spzhxuan");
        } else {
            QList<int> xuan = player->getPile("spzhxuan");
            if (xuan.isEmpty()) return false;

            const Card *card = NULL;
            if (event == CardUsed)
                card = data.value<CardUseStruct>().card;
            else {
                CardResponseStruct res = data.value<CardResponseStruct>();
                if (!res.m_isUse) return false;
                card = res.m_card;
            }
            if (!card || card->isKindOf("SkillCard")) return false;

            room->sendCompulsoryTriggerLog(player, objectName());

            int num = 1;
            int hand = player->getHandcardNum();
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (p->getHandcardNum() >= hand) {
                    num = player->getPile("spzhxuan").length();
                    break;
                }
            }
            player->drawCards(num, objectName());
            if (player->isDead() || player->getPile("spzhxuan").isEmpty()) return false;

            int id = -1;
            if (xuan.length() == 1)
                id = xuan.first();
            else {
                const Card *c = room->askForUseCard(player, "@@zhouxuanz", "@zhouxuanz", -1, Card::MethodNone);
                if (c)
                    id = c->getSubcards().first();
            }
            if (id < 0)
                id = xuan.first();
            CardMoveReason reason(CardMoveReason::S_REASON_REMOVE_FROM_PILE, player->objectName(), objectName(), QString());
            room->throwCard(Sanguosha->getCard(id), reason, NULL);
        }
        return false;
    }
};



































SP5Package::SP5Package()
    : Package("sp5")
{
    General *sp_zhanghe = new General(this, "sp_zhanghe", "qun", 4);
    sp_zhanghe->addSkill(new Zhouxuanz);







































    addMetaObject<ZhouxuanzCard>();

}

ADD_PACKAGE(SP5)
