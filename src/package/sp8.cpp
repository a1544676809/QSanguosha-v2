#include "sp8.h"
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

class MYJincui : public TriggerSkill
{
public:
    MYJincui() : TriggerSkill("myjincui")
    {
        events << GameStart << EventPhaseStart;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (event == GameStart) {
            if (player->getHandcardNum() >= 7) return false;
            room->sendCompulsoryTriggerLog(player, this);
            player->drawCards(7 - player->getHandcardNum(), objectName());
        } else {
            if (player->getPhase() != Player::Start) return false;
            int seven = 0, maxhp = player->getMaxHp();
            QList<int> drawpile = room->getDrawPile();
            foreach (int id, drawpile) {
                if (Sanguosha->getCard(id)->getNumber() == 7)
                    seven++;
                if (seven >= maxhp)
                    break;
            }
            seven = qMax(1, seven);

            LogMessage log;
            log.type = "#MYJincuiHp";
            log.from = player;
            log.arg = objectName();
            log.arg2 = QString::number(seven);
            room->sendLog(log);
            room->notifySkillInvoked(player, objectName());
            player->peiyin(this);

            room->setPlayerProperty(player, "hp", seven);

            int hp = player->getHp();
            if (hp <= 0) return false;

            QList<int> guanxing = room->getNCards(hp);

            log.type = "$ViewDrawPile";
            log.card_str = IntList2StringList(guanxing).join("+");
            room->sendLog(log, player);

            room->askForGuanxing(player, guanxing);
        }
        return false;
    }
};

class Qingshi : public TriggerSkill
{
public:
    Qingshi() : TriggerSkill("qingshi")
    {
        events << CardUsed << CardResponded;
        waked_skills = "#qingshi";
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->getPhase() != Player::Play || player->getMark("qingshiWuxiao-Clear") > 0) return false;

        QList<ServerPlayer *> targets;
        const Card *c = NULL;

        if (event == CardUsed) {
            CardUseStruct use = data.value<CardUseStruct>();
            c = use.card;
            targets = use.to;
        } else {
            CardResponseStruct res = data.value<CardResponseStruct>();
            if (!res.m_isUse) return false;
            c = res.m_card;
        }
        if (!c || c->isKindOf("SkillCard")) return false;

        QString name = c->objectName();
        if (c->isKindOf("Slash"))
            name = "slash";
        if (player->getMark("qingshiUsed_" + name + "-Clear") > 0) return false;

        QList<const Card *> handcards = player->getHandcards();
        bool same = false;
        foreach (const Card *card, handcards) {
            if (card->sameNameWith(c)) {
                same = true;
                break;
            }
        }
        if (!same) return false;

        QStringList choices;
        if (!targets.isEmpty())
            choices << "damage=" + c->objectName();
        choices << "draw";
        if (player->getHp() > 0)
            choices << "selfdraw";
        choices << "cancel";

        QString choice = room->askForChoice(player, objectName(), choices.join("+"), data);
        if (choice == "cancel") return false;

        LogMessage log;
        log.type = "#InvokeSkill";
        log.from = player;
        log.arg = objectName();
        room->sendLog(log);
        room->notifySkillInvoked(player, objectName());
        player->peiyin(this);
        room->addPlayerMark(player, "qingshiUsed_" + name + "-Clear");

        if (choice.startsWith("damage")) {
            ServerPlayer *t = room->askForPlayerChosen(player, targets, objectName(), "@qingshi-damage");
            room->doAnimate(1, player->objectName(), t->objectName());
            log.type = "#QingshiDamage";
            log.to << t;
            log.arg = c->objectName();
            room->sendLog(log);
            room->setCardFlag(c, "QingshiDamage_" + t->objectName());
        } else if (choice == "draw") {
            targets = room->askForPlayersChosen(player, room->getOtherPlayers(player), objectName(), 1, 9999, "@qingshi-draw");
            foreach (ServerPlayer *p, targets)
                room->doAnimate(1, player->objectName(), p->objectName());
            room->drawCards(targets, 1, objectName());
        } else {
            player->drawCards(3, objectName());
            room->setPlayerMark(player, "qingshiWuxiao-Clear", 1);
        }
        return false;
    }
};

class QingshiDamage : public TriggerSkill
{
public:
    QingshiDamage() : TriggerSkill("#qingshi")
    {
        events << ConfirmDamage;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent, Room *, ServerPlayer *, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (!damage.card || !damage.to || !damage.card->hasFlag("QingshiDamage_" + damage.to->objectName())) return false;
        damage.damage++;
        data = QVariant::fromValue(damage);
        return false;
    }
};

ZhizheCard::ZhizheCard()
{
    will_throw = false;
    target_fixed = true;
    handling_method = Card::MethodNone;
}

void ZhizheCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    room->removePlayerMark(source, "@zhizheMark");
    room->doSuperLightbox("wumiao_zhugeliang", "zhizhe");

    const Card *c = Sanguosha->getEngineCard(subcards.first());
    int id = -1;

    if (c->isKindOf("Suijiyingbian"))
        id = source->getDerivativeCard("_zhizhe_suijiyingbian", Player::PlaceTable);
    else if (c->isKindOf("BasicCard"))
        id = source->getDerivativeCard("_zhizhe_basic", Player::PlaceTable);
    else if (c->isKindOf("TrickCard") && !c->isKindOf("Suijiyingbian"))
        id = source->getDerivativeCard("_zhizhe_trick", Player::PlaceTable);
    else if (c->isKindOf("Weapon"))
        id = source->getDerivativeCard("_zhizhe_weapon", Player::PlaceTable);
    else if (c->isKindOf("Armor"))
        id = source->getDerivativeCard("_zhizhe_armor", Player::PlaceTable);
    else if (c->isKindOf("DefensiveHorse"))
        id = source->getDerivativeCard("_zhizhe_defensivehorse", Player::PlaceTable);
    else if (c->isKindOf("OffensiveHorse"))
        id = source->getDerivativeCard("_zhizhe_offensivehorse", Player::PlaceTable);
    else if (c->isKindOf("Treasure"))
        id = source->getDerivativeCard("_zhizhe_treasure", Player::PlaceTable);
    if (id < 0) return;

    QVariantList zhizhes = source->tag["ZhizheIds"].toList();
    if (!zhizhes.contains(QVariant(id))) {
        zhizhes << id;
        source->tag["ZhizheIds"] = zhizhes;
    }

    QStringList info;
    info << c->objectName() << c->getSuitString() << QString::number(c->getNumber());
    room->setTag("ZhizheFilter_" + QString::number(id), info.join("+"));

    foreach (ServerPlayer *p, room->getAllPlayers(true))
        room->acquireSkill(p, "#zhizhe");

    CardMoveReason reason(CardMoveReason::S_REASON_EXCLUSIVE, source->objectName());
    CardsMoveStruct move(id, NULL, source, Player::PlaceTable, Player::PlaceHand, reason);
    room->moveCardsAtomic(move, true);
}

class ZhizheVS : public OneCardViewAsSkill
{
public:
    ZhizheVS() : OneCardViewAsSkill("zhizhe")
    {
    }

    bool viewFilter(const Card *to_select) const
    {
        const Card *c = Sanguosha->getEngineCard(to_select->getEffectiveId());
        return !to_select->isEquipped() && !c->isKindOf("Suijiyingbian");
    }

    const Card *viewAs(const Card *originalCard) const
    {
        ZhizheCard *c = new ZhizheCard;
        c->addSubcard(originalCard);
        return c;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->isKongcheng() && player->getMark("@zhizheMark") > 0;
    }
};

class Zhizhe : public TriggerSkill
{
public:
    Zhizhe() : TriggerSkill("zhizhe")
    {
        events << CardsMoveOneTime;
        view_as_skill = new ZhizheVS;
        frequency = Limited;
        limit_mark = "@zhizheMark";
        waked_skills = "#zhizhe-revived,#zhizhe-limit";
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        QList<int> zhizhes = VariantList2IntList(player->tag["ZhizheIds"].toList());
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (move.to_place != Player::DiscardPile) return false;
        if (move.reason.m_reason != CardMoveReason::S_REASON_USE && move.reason.m_reason != CardMoveReason::S_REASON_LETUSE &&
                move.reason.m_reason != CardMoveReason::S_REASON_RESPONSE) return false;
        if (move.from != player && move.reason.m_playerId != player->objectName()) return false;

        foreach (int id, move.card_ids) {
            if (player->isDead()) break;
            if (!zhizhes.contains(id) || Sanguosha->getEngineCard(id)->getSubtype() != "zhizhe_card") continue;
            const Card *c = Sanguosha->getCard(id);
            if (!room->CardInPlace(c, Player::DiscardPile)) continue;
            room->sendCompulsoryTriggerLog(player, this);
            player->obtainCard(c);

            room->setPlayerMark(player, "zhizheLimit_" + QString::number(id) + "_-Clear", 1);
            //room->setPlayerCardLimitation(player, "use,response", QString::number(id), true); 别人的回合使用或打出这张牌，要到自己回合结束才清除limit
        }
        return false;
    }
};

class ZhizheRevived : public TriggerSkill
{
public:
    ZhizheRevived() : TriggerSkill("#zhizhe-revived")
    {
        events << Revived;
        frequency = Limited;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        room->acquireSkill(player, "#zhizhe");
        return false;
    }
};

class ZhizheLimit : public CardLimitSkill
{
public:
    ZhizheLimit() : CardLimitSkill("#zhizhe-limit")
    {
        frequency = Limited;
    }

    QString limitIds(const Player *target, bool need_break) const
    {
        QStringList limits;
        foreach (QString mark, target->getMarkNames()) {
            if (!mark.startsWith("zhizheLimit_") || !mark.endsWith("-Clear") || target->getMark(mark) <= 0) continue;
            QStringList marks = mark.split("_");
            if (marks.length() != 3) continue;
            limits << marks.at(1);
            if (need_break) break;
        }
        return limits.join(",");
    }

    QString limitList(const Player *target) const
    {
        if (!limitIds(target, true).isEmpty())
            return "use,response";
        else
            return QString();
    }

    QString limitPattern(const Player *target) const
    {
        QString limit = limitIds(target, false);
        if (!limit.isEmpty())
            return limit;
        else
            return QString();
    }
};

class ZhizheFilter : public FilterSkill
{
public:
    ZhizheFilter() : FilterSkill("#zhizhe")
    {
    }

    bool viewFilter(const Card *to_select) const
    {
        Room *room = Sanguosha->currentRoom();
        int id = to_select->getEffectiveId();
        if (room->getCardPlace(id) != Player::PlaceHand && room->getCardPlace(id) != Player::PlaceEquip) return false;
        QString info = room->getTag("ZhizheFilter_" + QString::number(id)).toString();
        if (info.isEmpty() || info.split("+").length() != 3) return false;
        ServerPlayer *p = room->getCardOwner(id);
        if (!p) return false;
        return true;
    }

    const Card *viewAs(const Card *originalCard) const
    {
        Room *room = Sanguosha->currentRoom();
        int id = originalCard->getEffectiveId();
        if (room->getCardPlace(id) != Player::PlaceHand && room->getCardPlace(id) != Player::PlaceEquip) return originalCard;
        QString info = room->getTag("ZhizheFilter_" + QString::number(id)).toString();
        if (info.isEmpty() || info.split("+").length() != 3) return originalCard;
        ServerPlayer *p = room->getCardOwner(id);
        if (!p) return originalCard;

        QStringList infos = info.split("+");
        QString name = infos.first();

        const Horse *horse = Sanguosha->findChild<const Horse *>(name);
        if (horse) {
            if (horse->isKindOf("OffensiveHorse")) {
                OffensiveHorse *c = new OffensiveHorse(getSuit(infos.at(1)), infos.last().toInt());
                c->setSkillName("zhizhe");
                c->setObjectName(name);
                WrappedCard *card = Sanguosha->getWrappedCard(originalCard->getId());
                card->takeOver(c);
                return card;
            } else if (horse->isKindOf("DefensiveHorse")) {
                DefensiveHorse *c = new DefensiveHorse(getSuit(infos.at(1)), infos.last().toInt());
                c->setSkillName("zhizhe");
                c->setObjectName(name);
                WrappedCard *card = Sanguosha->getWrappedCard(originalCard->getId());
                card->takeOver(c);
                return card;
            }
        } else {
            Card *c = Sanguosha->cloneCard(name, getSuit(infos.at(1)), infos.last().toInt());
            if (!c) return originalCard;
            c->setSkillName("zhizhe");
            WrappedCard *card = Sanguosha->getWrappedCard(originalCard->getId());
            card->takeOver(c);
            return card;
        }

        return originalCard;
    }

    Card::Suit getSuit(const QString &str) const
    {
        if (str == "spade")
            return Card::Spade;
        if (str == "heart")
            return Card::Heart;
        if (str == "diamond")
            return Card::Diamond;
        if (str == "club")
            return Card::Club;
        if (str == "no_suit_black")
            return Card::NoSuitBlack;
        if (str == "no_suit_red")
            return Card::NoSuitRed;
        return Card::NoSuit;
    }
};

SP8Package::SP8Package()
    : Package("sp8")
{
    General *wumiao_zhugeliang = new General(this, "wumiao_zhugeliang", "shu", 7);
    wumiao_zhugeliang->setStartHp(4);
    wumiao_zhugeliang->addSkill(new MYJincui);
    wumiao_zhugeliang->addSkill(new Qingshi);
    wumiao_zhugeliang->addSkill(new QingshiDamage);
    wumiao_zhugeliang->addSkill(new Zhizhe);
    wumiao_zhugeliang->addSkill(new ZhizheRevived);
    wumiao_zhugeliang->addSkill(new ZhizheLimit);

    addMetaObject<ZhizheCard>();

    skills << new ZhizheFilter;
}

ADD_PACKAGE(SP8)
