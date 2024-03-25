#include "ol.h"
//#include "client.h"
//#include "general.h"
//#include "skill.h"
#include "yjcm2013.h"
#include "engine.h"
#include "maneuvering.h"
#include "json.h"
#include "settings.h"
#include "clientplayer.h"
#include "wrapped-card.h"
#include "room.h"
#include "roomthread.h"
#include "clientstruct.h"

QingyiCard::QingyiCard()
{
    mute = true;
}

bool QingyiCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    Slash *slash = new Slash(NoSuit, 0);
    slash->setSkillName("qingyi");
    slash->deleteLater();
    return slash->targetFilter(targets, to_select, Self);
}

void QingyiCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const
{
    foreach (ServerPlayer *target, targets) {
        if (!source->canSlash(target, NULL, false))
            targets.removeOne(target);
    }

    if (targets.length() > 0) {
        Slash *slash = new Slash(Card::NoSuit, 0);
        slash->setSkillName("_qingyi");
		  	slash->deleteLater();
        room->useCard(CardUseStruct(slash, source, targets));
    }
}

class QingyiViewAsSkill : public ZeroCardViewAsSkill
{
public:
    QingyiViewAsSkill() : ZeroCardViewAsSkill("qingyi")
    {
        response_pattern = "@@qingyi";
    }

    bool isEnabledAtPlay(const Player *) const
    {
        return false;
    }

    bool isEnabledAtResponse(const Player *, const QString &pattern) const
    {
        return pattern == "@@qingyi";
    }

    const Card *viewAs() const
    {
        return new QingyiCard;
    }
};

class Qingyi : public TriggerSkill
{
public:
    Qingyi() : TriggerSkill("qingyi")
    {
        events << EventPhaseChanging;
        view_as_skill = new QingyiViewAsSkill;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        PhaseChangeStruct change = data.value<PhaseChangeStruct>();
        if (change.to == Player::Judge && !player->isSkipped(Player::Judge)
            && !player->isSkipped(Player::Draw)) {
            if (Slash::IsAvailable(player) && room->askForUseCard(player, "@@qingyi", "@qingyi-slash")) {
                player->skip(Player::Judge, true);
                player->skip(Player::Draw, true);
            }
        }
        return false;
    }
};

class Shixin : public TriggerSkill
{
public:
    Shixin() : TriggerSkill("shixin")
    {
        events << DamageInflicted;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (damage.nature == DamageStruct::Fire) {
            room->notifySkillInvoked(player, objectName());
            room->broadcastSkillInvoke(objectName());

            LogMessage log;
            log.type = "#ShixinProtect";
            log.from = player;
            log.arg = QString::number(damage.damage);
            log.arg2 = "fire_nature";
            room->sendLog(log);
            return true;
        }
        return false;
    }
};

SanyaoCard::SanyaoCard()
{
}

bool SanyaoCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    if (!targets.isEmpty()) return false;
    QList<const Player *> players = Self->getAliveSiblings();
    players << Self;
    int max = -1000;
    foreach (const Player *p, players) {
        if (max < p->getHp())
            max = p->getHp();
    }
    return to_select->getHp() == max;
}

void SanyaoCard::onEffect(CardEffectStruct &effect) const
{
    effect.from->getRoom()->damage(DamageStruct("sanyao", effect.from, effect.to));
}

class Sanyao : public OneCardViewAsSkill
{
public:
    Sanyao() : OneCardViewAsSkill("sanyao")
    {
        filter_pattern = ".!";
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->canDiscard(player, "he") && !player->hasUsed("SanyaoCard");
    }

    const Card *viewAs(const Card *originalcard) const
    {
        SanyaoCard *first = new SanyaoCard;
        first->addSubcard(originalcard->getId());
        first->setSkillName(objectName());
        return first;
    }
};

class Zhiman : public TriggerSkill
{
public:
    Zhiman() : TriggerSkill("zhiman")
    {
        events << DamageCaused;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();

        if (player->askForSkillInvoke(this, QVariant::fromValue(damage.to))) {
            int index = qrand() % 2 + 1;
            if (player->getGeneralName().contains("guansuo") || (!player->getGeneralName().contains("masu") && player->getGeneral2Name().contains("guansuo")))
                index = 3;
            room->broadcastSkillInvoke(objectName(), index);
            LogMessage log;
            log.type = "#Yishi";
            log.from = player;
            log.arg = objectName();
            log.to << damage.to;
            room->sendLog(log);

            if (damage.to->getEquips().isEmpty() && damage.to->getJudgingArea().isEmpty())
                return true;
            int card_id = room->askForCardChosen(player, damage.to, "ej", objectName());
            CardMoveReason reason(CardMoveReason::S_REASON_EXTRACTION, player->objectName());
            room->obtainCard(player, Sanguosha->getCard(card_id), reason);
            return true;
        }
        return false;
    }
};

JieyueCard::JieyueCard()
{

}

void JieyueCard::onEffect(CardEffectStruct &effect) const
{
    if (!effect.to->isNude()) {
        Room *room = effect.to->getRoom();
        const Card *card = room->askForExchange(effect.to, "jieyue", 1, 1, true, QString("@jieyue_put:%1").arg(effect.from->objectName()), true);

        if (card != NULL)
            effect.from->addToPile("jieyue_pile", card);
        else if (effect.from->canDiscard(effect.to, "he")) {
            int id = room->askForCardChosen(effect.from, effect.to, "he", objectName(), false, Card::MethodDiscard);
            room->throwCard(id, effect.to, effect.from);
        }
    }
}

class JieyueVS : public OneCardViewAsSkill
{
public:
    JieyueVS() : OneCardViewAsSkill("jieyue")
    {
    }

    bool isResponseOrUse() const
    {
        return !Self->getPile("jieyue_pile").isEmpty();
    }

    bool viewFilter(const QList<const Card *> &, const Card *to_select) const
    {
        if (to_select->isEquipped())
            return false;
        QString pattern = Sanguosha->getCurrentCardUsePattern();
        if (pattern == "@@jieyue") {
            return !Self->isJilei(to_select);
        }

        if (pattern == "jink")
            return to_select->isRed();
        else if (pattern == "nullification")
            return to_select->isBlack();
        return false;
    }

    bool isEnabledAtPlay(const Player *) const
    {
        return false;
    }

    bool isEnabledAtResponse(const Player *player, const QString &pattern) const
    {
        return (!player->getPile("jieyue_pile").isEmpty() && (pattern == "jink" || pattern == "nullification")) || (pattern == "@@jieyue" && !player->isKongcheng());
    }

    bool isEnabledAtNullification(const ServerPlayer *player) const
    {
        if (!player->getPile("jieyue_pile").isEmpty()) {
            foreach(const Card *card, player->getHandcards() + player->getEquips()) {
                if (card->isBlack())
                    return true;
            }
            
            foreach(int id, player->getHandPile())  {
                if (Sanguosha->getCard(id)->isBlack())
                    return true;
            }
        }

        return false;
    }

    const Card *viewAs(const Card *card) const
    {
        QString pattern = Sanguosha->currentRoomState()->getCurrentCardUsePattern();
        if (pattern == "@@jieyue") {
            JieyueCard *jy = new JieyueCard;
            jy->addSubcard(card);
            return jy;
        }

        if (card->isRed()) {
            Jink *jink = new Jink(Card::SuitToBeDecided, 0);
            jink->addSubcard(card);
            jink->setSkillName(objectName());
            return jink;
        } else if (card->isBlack()) {
            Nullification *nulli = new Nullification(Card::SuitToBeDecided, 0);
            nulli->addSubcard(card);
            nulli->setSkillName(objectName());
            return nulli;
        }
        return NULL;
    }

    int getEffectIndex(const ServerPlayer *, const Card *card) const
    {
        if (card->isKindOf("Nullification"))
            return 3;
        else if (card->isKindOf("Jink"))
            return 2;

        return 1;
    }
};

class Jieyue : public TriggerSkill
{
public:
    Jieyue() : TriggerSkill("jieyue")
    {
        events << EventPhaseStart;
        view_as_skill = new JieyueVS;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (player->getPhase() == Player::Start && !player->getPile("jieyue_pile").isEmpty()) {
            LogMessage log;
            log.type = "#TriggerSkill";
            log.from = player;
            log.arg = objectName();
            room->sendLog(log);
            DummyCard *dummy = new DummyCard(player->getPile("jieyue_pile"));
            player->obtainCard(dummy);
            delete dummy;
        } else if (player->getPhase() == Player::Finish) {
            room->askForUseCard(player, "@@jieyue", "@jieyue", -1, Card::MethodDiscard, false);
        }
        return false;
    }
};


class Tunchu : public DrawCardsSkill
{
public:
    Tunchu() : DrawCardsSkill("tunchu")
    {

    }

    int getDrawNum(ServerPlayer *player, int n) const
    {
        if (player->askForSkillInvoke("tunchu")) {
            player->setFlags("tunchu");
            player->getRoom()->broadcastSkillInvoke("tunchu");
            return n + 2;
        }

        return n;
    }
};

class TunchuEffect : public TriggerSkill
{
public:
    TunchuEffect() : TriggerSkill("#tunchu-effect")
    {
        events << AfterDrawNCards;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive() && target->hasFlag("tunchu");
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DrawStruct draw = data.value<DrawStruct>();
		if (draw.reason=="draw_phase"&&player->hasFlag("tunchu") && !player->isKongcheng()) {
            player->setFlags("-tunchu");
            const Card *c = room->askForExchange(player, "tunchu", 1, 1, false, "@tunchu-put");
            if (c != NULL) player->addToPile("food", c);
        }

        return false;
    }
};

class TunchuLimit : public CardLimitSkill
{
public:
    TunchuLimit() : CardLimitSkill("#tunchu-limit")
    {
    }

    QString limitList(const Player *) const
    {
        return "use";
    }

    QString limitPattern(const Player *target) const
    {
        if (target->hasSkill("tunchu") && !target->getPile("food").isEmpty())
            return "Slash,Duel";
        return QString();
    }
};

ShuliangCard::ShuliangCard()
{
    target_fixed = true;
    will_throw = false;
    handling_method = Card::MethodNone;
}

void ShuliangCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    CardMoveReason r(CardMoveReason::S_REASON_REMOVE_FROM_PILE, source->objectName(), "shuliang", QString());
    room->moveCardTo(this, NULL, Player::DiscardPile, r, true);
}

class ShuliangVS : public OneCardViewAsSkill
{
public:
    ShuliangVS() : OneCardViewAsSkill("shuliang")
    {
        response_pattern = "@@shuliang";
        filter_pattern = ".|.|.|food";
        expand_pile = "food";
    }

    const Card *viewAs(const Card *originalCard) const
    {
        ShuliangCard *c = new ShuliangCard;
        c->addSubcard(originalCard);
        return c;
    }
};

class Shuliang : public TriggerSkill
{
public:
    Shuliang() : TriggerSkill("shuliang")
    {
        events << EventPhaseStart;
        view_as_skill = new ShuliangVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive() && target->getPhase() == Player::Finish && target->isKongcheng();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        foreach (ServerPlayer *const &p, room->getAllPlayers()) {
            if (player->isDead()) return false;
            if (!TriggerSkill::triggerable(p))
                continue;

            if (!p->getPile("food").isEmpty()) {
                if (room->askForUseCard(p, "@@shuliang", "@shuliang:" + player->objectName(), -1, Card::MethodNone))
                    player->drawCards(2, objectName());
            }
        }

        return false;
    }
};

ZhanyiViewAsBasicCard::ZhanyiViewAsBasicCard()
{
    m_skillName = "_zhanyi";
    will_throw = false;
    handling_method = Card::MethodNone;
}

bool ZhanyiViewAsBasicCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
        const Card *card = NULL;
        if (!user_string.isEmpty())
            card = Sanguosha->cloneCard(user_string.split("+").first());
        return card && card->targetFilter(targets, to_select, Self) && !Self->isProhibited(to_select, card, targets);
    } else if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE) {
        return false;
    }

    const Card *card = Self->tag.value("zhanyi").value<const Card *>();
    return card && card->targetFilter(targets, to_select, Self) && !Self->isProhibited(to_select, card, targets);
}

bool ZhanyiViewAsBasicCard::targetFixed() const
{
    if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
        const Card *card = NULL;
        if (!user_string.isEmpty())
            card = Sanguosha->cloneCard(user_string.split("+").first());
        return card && card->targetFixed();
    } else if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE) {
        return true;
    }

    const Card *card = Self->tag.value("zhanyi").value<const Card *>();
    return card && card->targetFixed();
}

bool ZhanyiViewAsBasicCard::targetsFeasible(const QList<const Player *> &targets, const Player *Self) const
{
    if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
        const Card *card = NULL;
        if (!user_string.isEmpty())
            card = Sanguosha->cloneCard(user_string.split("+").first());
        return card && card->targetsFeasible(targets, Self);
    } else if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE) {
        return true;
    }

    const Card *card = Self->tag.value("zhanyi").value<const Card *>();
    return card && card->targetsFeasible(targets, Self);
}

const Card *ZhanyiViewAsBasicCard::validate(CardUseStruct &card_use) const
{
    ServerPlayer *zhuling = card_use.from;
    Room *room = zhuling->getRoom();

    QString to_zhanyi = user_string;
    if (user_string == "slash" && Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
        QStringList guhuo_list;
        guhuo_list << "slash";
        if (!Config.BanPackages.contains("maneuvering"))
            guhuo_list << "normal_slash" << "thunder_slash" << "fire_slash";
        to_zhanyi = room->askForChoice(zhuling, "zhanyi_slash", guhuo_list.join("+"));
    }

    const Card *card = Sanguosha->getCard(subcards.first());
    QString user_str;
    if (to_zhanyi == "slash") {
        if (card->isKindOf("Slash"))
            user_str = card->objectName();
        else
            user_str = "slash";
    } else if (to_zhanyi == "normal_slash")
        user_str = "slash";
    else
        user_str = to_zhanyi;
    Card *use_card = Sanguosha->cloneCard(user_str, card->getSuit(), card->getNumber());
    use_card->setSkillName("_zhanyi");
    use_card->addSubcard(subcards.first());
    use_card->deleteLater();
    return use_card;
}

const Card *ZhanyiViewAsBasicCard::validateInResponse(ServerPlayer *zhuling) const
{
    Room *room = zhuling->getRoom();

    QString to_zhanyi;
    if (user_string == "peach+analeptic") {
        QStringList guhuo_list;
        guhuo_list << "peach";
        if (!Config.BanPackages.contains("maneuvering"))
            guhuo_list << "analeptic";
        to_zhanyi = room->askForChoice(zhuling, "zhanyi_saveself", guhuo_list.join("+"));
    } else if (user_string == "slash") {
        QStringList guhuo_list;
        guhuo_list << "slash";
        if (!Config.BanPackages.contains("maneuvering"))
            guhuo_list << "normal_slash" << "thunder_slash" << "fire_slash";
        to_zhanyi = room->askForChoice(zhuling, "zhanyi_slash", guhuo_list.join("+"));
    } else
        to_zhanyi = user_string;

    const Card *card = Sanguosha->getCard(subcards.first());
    QString user_str;
    if (to_zhanyi == "slash") {
        if (card->isKindOf("Slash"))
            user_str = card->objectName();
        else
            user_str = "slash";
    } else if (to_zhanyi == "normal_slash")
        user_str = "slash";
    else
        user_str = to_zhanyi;
    Card *use_card = Sanguosha->cloneCard(user_str, card->getSuit(), card->getNumber());
    use_card->setSkillName("_zhanyi");
    use_card->addSubcard(subcards.first());
    use_card->deleteLater();
    return use_card;
}

ZhanyiCard::ZhanyiCard()
{
    target_fixed = true;
}

void ZhanyiCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    room->loseHp(HpLostStruct(source, 1, "zhanyi", source));
    if (source->isAlive()) {
        const Card *c = Sanguosha->getCard(subcards.first());
        if (c->getTypeId() == Card::TypeBasic) {
            room->setPlayerMark(source, "ViewAsSkill_zhanyiEffect", 1);
        } else if (c->getTypeId() == Card::TypeEquip)
            source->setFlags("zhanyiEquip");
        else if (c->getTypeId() == Card::TypeTrick) {
            source->drawCards(2, "zhanyi");
            room->setPlayerFlag(source, "zhanyiTrick");
        }
    }
}

class ZhanyiNoDistanceLimit : public TargetModSkill
{
public:
    ZhanyiNoDistanceLimit() : TargetModSkill("#zhanyi-trick")
    {
        pattern = "^SkillCard";
    }

    int getDistanceLimit(const Player *from, const Card *, const Player *) const
    {
        return from->hasFlag("zhanyiTrick") ? 1000 : 0;
    }
};

class ZhanyiDiscard2 : public TriggerSkill
{
public:
    ZhanyiDiscard2() : TriggerSkill("#zhanyi-equip")
    {
        events << TargetSpecified;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive() && target->hasFlag("zhanyiEquip");
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.card == NULL || !use.card->isKindOf("Slash"))
            return false;


        foreach (ServerPlayer *p, use.to) {
            if (p->isNude())
                continue;

            if (p->getCardCount() <= 2) {
                DummyCard dummy;
                dummy.addSubcards(p->getCards("he"));
                room->throwCard(&dummy, p);
            } else
                room->askForDiscard(p, "zhanyi_equip", 2, 2, false, true, "@zhanyiequip_discard");
        }
        return false;
    }
};

class Zhanyi : public OneCardViewAsSkill
{
public:
    Zhanyi() : OneCardViewAsSkill("zhanyi")
    {

    }

    bool isResponseOrUse() const
    {
        return Self->getMark("ViewAsSkill_zhanyiEffect") > 0;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        if (!player->hasUsed("ZhanyiCard"))
            return true;

        if (player->getMark("ViewAsSkill_zhanyiEffect") > 0)
            return true;

        return false;
    }

    bool isEnabledAtResponse(const Player *player, const QString &pattern) const
    {
        if (player->getMark("ViewAsSkill_zhanyiEffect") == 0) return false;
        if (pattern.startsWith(".") || pattern.startsWith("@")) return false;
        if (pattern == "peach" && player->getMark("Global_PreventPeach") > 0) return false;
        for (int i = 0; i < pattern.length(); i++) {
            QChar ch = pattern[i];
            if (ch.isUpper() || ch.isDigit()) return false; // This is an extremely dirty hack!! For we need to prevent patterns like 'BasicCard'
        }
        return !(pattern == "nullification");
    }

    QDialog *getDialog() const
    {
        return GuhuoDialog::getInstance("zhanyi", true, false);
    }

    bool viewFilter(const Card *to_select) const
    {
        if (Self->getMark("ViewAsSkill_zhanyiEffect") > 0)
            return to_select->isKindOf("BasicCard");
        else
            return true;
    }

    const Card *viewAs(const Card *originalCard) const
    {
        if (Self->getMark("ViewAsSkill_zhanyiEffect") == 0) {
            ZhanyiCard *zy = new ZhanyiCard;
            zy->addSubcard(originalCard);
            return zy;
        }

        if (Sanguosha->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE
            || Sanguosha->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
            ZhanyiViewAsBasicCard *card = new ZhanyiViewAsBasicCard;
            card->setUserString(Sanguosha->getCurrentCardUsePattern());
            card->addSubcard(originalCard);
            return card;
        }

        const Card *c = Self->tag.value("zhanyi").value<const Card *>();
        if (c && c->isAvailable(Self)) {
            ZhanyiViewAsBasicCard *card = new ZhanyiViewAsBasicCard;
            card->setUserString(c->objectName());
            card->addSubcard(originalCard);
            return card;
        } else
            return NULL;
    }
};

class ZhanyiRemove : public TriggerSkill
{
public:
    ZhanyiRemove() : TriggerSkill("#zhanyi-basic")
    {
        events << EventPhaseChanging;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive() && target->getMark("ViewAsSkill_zhanyiEffect") > 0;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        PhaseChangeStruct change = data.value<PhaseChangeStruct>();
        if (change.to == Player::NotActive)
            room->setPlayerMark(player, "ViewAsSkill_zhanyiEffect", 0);

        return false;
    }
};

class OlShenxian : public TriggerSkill
{
public:
    OlShenxian() : TriggerSkill("olshenxian")
    {
        events << CardsMoveOneTime;
        frequency = Frequent;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
			CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (!player->hasFlag("CurrentPlayer") && player->getMark("olshenxian-Clear")<1
				&& (move.from_places.contains(Player::PlaceHand) || move.from_places.contains(Player::PlaceEquip))
				&& move.from->isAlive() && move.from != player
                && (move.reason.m_reason & CardMoveReason::S_MASK_BASIC_REASON) == CardMoveReason::S_REASON_DISCARD) {
                foreach (int id, move.card_ids) {
                    if (Sanguosha->getCard(id)->getTypeId() == Card::TypeBasic) {
                        if (room->askForSkillInvoke(player, objectName(), data)) {
                            room->broadcastSkillInvoke(objectName());
                            player->drawCards(1, objectName());
                            player->addMark("olshenxian-Clear");
                        }
                        break;
                    }
                }
            }
        return false;
    }
};


class OlMeibu : public TriggerSkill
{
public:
    OlMeibu() : TriggerSkill("olmeibu")
    {
        events << EventPhaseStart << EventPhaseChanging << CardUsed;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    int getPriority(TriggerEvent triggerEvent) const
    {
        if (triggerEvent == CardUsed)
            return 6;

        return TriggerSkill::getPriority(triggerEvent);
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == EventPhaseStart && player->getPhase() == Player::Play) {
            foreach (ServerPlayer *sunluyu, room->getOtherPlayers(player)) {
                if (!player->inMyAttackRange(sunluyu) && TriggerSkill::triggerable(sunluyu) && sunluyu->askForSkillInvoke(this)) {
                    room->broadcastSkillInvoke(objectName());
                    if (!player->hasSkill("#olmeibu-filter", true)) {
                        room->acquireSkill(player, "#olmeibu-filter", false);
                        room->filterCards(player, player->getCards("he"), false);
                    }
                    QVariantList sunluyus = player->tag[objectName()].toList();
                    sunluyus << QVariant::fromValue(sunluyu);
                    player->tag[objectName()] = QVariant::fromValue(sunluyus);
                    room->insertAttackRangePair(player, sunluyu);
                }
            }
        } else if (triggerEvent == EventPhaseChanging) {
            PhaseChangeStruct change = data.value<PhaseChangeStruct>();
            if (change.to != Player::NotActive) return false;

            QVariantList sunluyus = player->tag[objectName()].toList();
            foreach (const QVariant &sunluyu, sunluyus) {
                ServerPlayer *s = sunluyu.value<ServerPlayer *>();
                room->removeAttackRangePair(player, s);
            }

            player->tag[objectName()] = QVariantList();

            if (player->hasSkill("#olmeibu-filter", true)) {
                room->detachSkillFromPlayer(player, "#olmeibu-filter");
                room->filterCards(player, player->getCards("he"), true);
            }
        } else if (triggerEvent == CardUsed) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (player->hasSkill("#olmeibu-filter", true) && use.card != NULL && use.card->getSkillName() == "olmeibu") {
                room->detachSkillFromPlayer(player, "#olmeibu-filter");
                room->filterCards(player, player->getCards("he"), true);
            }
        }
        return false;
    }

    int getEffectIndex(const ServerPlayer *, const Card *card) const
    {
        if (card->isKindOf("Slash"))
            return -2;

        return -1;
    }
};

OlMumuCard::OlMumuCard()
{

}

bool OlMumuCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    if (targets.isEmpty()) {
        if (to_select->getWeapon() && Self->canDiscard(to_select, to_select->getWeapon()->getEffectiveId()))
            return true;
        if (to_select != Self && to_select->getArmor() && Self->hasArmorArea())
            return true;
    }

    return false;
}

void OlMumuCard::onEffect(CardEffectStruct &effect) const
{
    ServerPlayer *target = effect.to;
    ServerPlayer *player = effect.from;

    QStringList choices;
    if (target->getWeapon() && player->canDiscard(target, target->getWeapon()->getEffectiveId()))
        choices << "weapon";
    if (target != player && target->getArmor() && player->hasArmorArea())
        choices << "armor";

    if (choices.length() == 0)
        return;

    Room *r = target->getRoom();
    QString choice = choices.length() == 1 ? choices.first() : r->askForChoice(player, "olmumu", choices.join("+"), QVariant::fromValue(target));

    if (choice == "weapon") {
        r->throwCard(target->getWeapon(), target, player == target ? NULL : player);
        player->drawCards(1, "olmumu");
    } else {
        int equip = target->getArmor()->getEffectiveId();
        QList<CardsMoveStruct> exchangeMove;
        CardsMoveStruct move1(equip, player, Player::PlaceEquip, CardMoveReason(CardMoveReason::S_REASON_ROB, player->objectName()));
        exchangeMove.push_back(move1);
        if (player->getArmor()) {
            CardsMoveStruct move2(player->getArmor()->getEffectiveId(), NULL, Player::DiscardPile, CardMoveReason(CardMoveReason::S_REASON_CHANGE_EQUIP, player->objectName()));
            exchangeMove.push_back(move2);
        }
        r->moveCardsAtomic(exchangeMove, true);
    }
}

class OlMumu : public OneCardViewAsSkill
{
public:
    OlMumu() : OneCardViewAsSkill("olmumu")
    {
        filter_pattern = "Slash#TrickCard|black!";
    }

    const Card *viewAs(const Card *originalCard) const
    {
        OlMumuCard *mm = new OlMumuCard;
        mm->addSubcard(originalCard);
        return mm;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("OlMumuCard");
    }
};

class OlPojun : public TriggerSkill
{
public:
    OlPojun() : TriggerSkill("olpojun")
    {
        events << TargetSpecified << EventPhaseStart << Death;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == TargetSpecified) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card != NULL && use.card->isKindOf("Slash") && TriggerSkill::triggerable(player) && player->getPhase() == Player::Play) {
                foreach (ServerPlayer *t, use.to) {
                    int n = qMin(t->getCards("he").length(), t->getHp());
                    if (n > 0 && player->askForSkillInvoke(this, QVariant::fromValue(t))) {
                        DummyCard *dummy = new DummyCard;

                        for (int i = 0; i < n; ++i) {
							int id = room->askForCardChosen(player, t, "he", objectName() + "_dis", false, Card::MethodNone, dummy->getSubcards(), i>0);
                            if (id<0) break;
							dummy->addSubcard(id);
                        }

                        t->addToPile("olpojun", dummy, false);
						dummy->deleteLater();
                    }
                }
            }
        } else if (cardGoBack(triggerEvent, player, data)) {
            foreach (ServerPlayer *p, room->getAllPlayers()) {
				QList<int> to_obtain = p->getPile("olpojun");
				if (!to_obtain.isEmpty()) {
					DummyCard dummy(to_obtain);
					room->obtainCard(p, &dummy, false);
                }
            }
        }

        return false;
    }

private:
    static bool cardGoBack(TriggerEvent triggerEvent, ServerPlayer *player, const QVariant &data)
    {
        if (triggerEvent == EventPhaseStart)
            return player->getPhase() == Player::Finish;
        else if (triggerEvent == Death) {
            DeathStruct death = data.value<DeathStruct>();
            return death.who == player;
        }

        return false;
    }
};

class OlZhixi : public TriggerSkill
{
public:
    OlZhixi() : TriggerSkill("olzhixi")
    {
        events << CardUsed << EventLoseSkill;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    int getPriority(TriggerEvent triggerEvent) const
    {
        if (triggerEvent == CardUsed)
            return 6;

        return TriggerSkill::getPriority(triggerEvent);
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == CardUsed) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card != NULL && use.card->isKindOf("TrickCard") && TriggerSkill::triggerable(player)) {
                if (!player->hasSkill("#olzhixi-filter", true)) {
                    room->acquireSkill(player, "#olzhixi-filter", false);
                    room->filterCards(player, player->getCards("he"), true);
                }
            }
        } else if (triggerEvent == EventLoseSkill) {
            QString name = data.toString();
            if (name == objectName()) {
                if (player->hasSkill("#olzhixi-filter", true)) {
                    room->detachSkillFromPlayer(player, "#olzhixi-filter");
                    room->filterCards(player, player->getCards("he"), true);
                }
            }
        }
        return false;
    }

    int getEffectIndex(const ServerPlayer *, const Card *card)
    {
        if (card->isKindOf("Slash"))
            return -2;

        return -1;
    }
};

class OlMeibu2 : public TriggerSkill
{
public:
    OlMeibu2() : TriggerSkill("olmeibu2")
    {
        events << EventPhaseStart << EventPhaseChanging;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == EventPhaseStart && player->getPhase() == Player::Play) {
            foreach (ServerPlayer *sunluyu, room->getOtherPlayers(player)) {
                if (!player->inMyAttackRange(sunluyu) && TriggerSkill::triggerable(sunluyu) && sunluyu->askForSkillInvoke(this)) {
                    room->broadcastSkillInvoke(objectName());
                    if (!player->hasSkill("olzhixi", true))
                        room->acquireSkill(player, "olzhixi");
                    if (sunluyu->getMark("olmumu2") == 0) {
                        QVariantList sunluyus = player->tag[objectName()].toList();
                        sunluyus << QVariant::fromValue(sunluyu);
                        player->tag[objectName()] = QVariant::fromValue(sunluyus);
                        room->insertAttackRangePair(player, sunluyu);
                    }
                }
            }
        } else if (triggerEvent == EventPhaseChanging) {
            PhaseChangeStruct change = data.value<PhaseChangeStruct>();
            if (change.to != Player::NotActive) return false;

            QVariantList sunluyus = player->tag[objectName()].toList();
            foreach (const QVariant &sunluyu, sunluyus) {
                ServerPlayer *s = sunluyu.value<ServerPlayer *>();
                room->removeAttackRangePair(player, s);
            }

            player->tag[objectName()] = QVariantList();

            if (player->hasSkill("olzhixi", true))
                room->detachSkillFromPlayer(player, "olzhixi");
        }
        return false;
    }

    int getEffectIndex(const ServerPlayer *, const Card *card) const
    {
        if (card->isKindOf("Slash"))
            return -2;

        return -1;
    }
};


OlMumu2Card::OlMumu2Card()
{

}

bool OlMumu2Card::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    if (targets.isEmpty() && !to_select->getEquips().isEmpty()) {
        QList<const Card *> equips = to_select->getEquips();
        foreach (const Card *e, equips) {
            if (to_select->getArmor() != NULL && to_select->getArmor()->getRealCard() == e->getRealCard())
                return true;

            if (Self->canDiscard(to_select, e->getEffectiveId()))
                return true;
        }
    }

    return false;
}

void OlMumu2Card::onEffect(CardEffectStruct &effect) const
{
    ServerPlayer *target = effect.to;
    ServerPlayer *player = effect.from;

    Room *r = target->getRoom();

    QList<int> disabled;
    foreach (const Card *e, target->getEquips()) {
        if (target->getArmor() != NULL && target->getArmor()->getRealCard() == e->getRealCard())
            continue;

        if (!player->canDiscard(target, e->getEffectiveId()))
            disabled << e->getEffectiveId();
    }

    int id = r->askForCardChosen(player, target, "e", "olmumu2", false, Card::MethodNone, disabled);

    QString choice = "discard";
    if (target->getArmor() != NULL && id == target->getArmor()->getEffectiveId()) {
        if (!player->canDiscard(target, id))
            choice = "obtain";
        else
            choice = r->askForChoice(player, "olmumu2", "discard+obtain", id);
    }

    if (choice == "discard") {
        r->throwCard(Sanguosha->getCard(id), target, player == target ? NULL : player);
        player->drawCards(1, "olmumu2");
    } else
        r->obtainCard(player, id);


    int used_id = subcards.first();
    const Card *c = Sanguosha->getCard(used_id);
    if (c->isKindOf("Slash") || (c->isBlack() && c->isKindOf("TrickCard")))
        player->addMark("olmumu2");
}

class OlMumu2VS : public OneCardViewAsSkill
{
public:
    OlMumu2VS() : OneCardViewAsSkill("olmumu2")
    {
        filter_pattern = ".!";
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("OlMumu2Card");
    }

    const Card *viewAs(const Card *originalCard) const
    {
        OlMumu2Card *mm = new OlMumu2Card;
        mm->addSubcard(originalCard);
        return mm;
    }
};

class OlMumu2 : public PhaseChangeSkill
{
public:
    OlMumu2() : PhaseChangeSkill("olmumu2")
    {
        view_as_skill = new OlMumu2VS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->getPhase() == Player::RoundStart;
    }

    bool onPhaseChange(ServerPlayer *target, Room *) const
    {
        target->setMark("olmumu2", 0);

        return false;
    }
};

class Chenqing : public TriggerSkill
{
public:
    Chenqing() : TriggerSkill("chenqing")
    {
        events << AskForPeaches;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        ServerPlayer *current = room->getCurrent();
        if (current == NULL || current->getPhase() == Player::NotActive || current->isDead())
            return false;
        if (current->hasFlag("chenqing_used")) return false;

        DyingStruct dying = data.value<DyingStruct>();

        QList<ServerPlayer *> players = room->getOtherPlayers(player);
        players.removeAll(dying.who);
        ServerPlayer *target = room->askForPlayerChosen(player, players, objectName(), "@ChenqingAsk", true, true);
        if (target) {
            room->broadcastSkillInvoke(objectName());
            if (target->isDead()) return false;
            target->drawCards(4, objectName());
            const Card *card = NULL;
            if (target->getCardCount() < 4) { // for limit broken xiahoudun && trashbin!!!!!!!!!!!!!
                DummyCard *dm = new DummyCard;
                dm->addSubcards(target->getCards("he"));
                card = dm;
            } else
                card = room->askForExchange(target, "Chenqing", 4, 4, true, "ChenqingDiscard");
            QSet<Card::Suit> suit;
            foreach (int id, card->getSubcards()) {
                const Card *c = Sanguosha->getCard(id);
                if (c == NULL) continue;
                suit.insert(c->getSuit());
            }
            room->throwCard(card, target);

            if (suit.count() == 4 && room->getCurrentDyingPlayer() == dying.who) {
                Peach *peach = new Peach(Card::NoSuit, 0);
                peach->setSkillName("_chenqing");
                if (target->isCardLimited(peach, Card::MethodUse) || target->isProhibited(dying.who, peach)) return false;
                room->useCard(CardUseStruct(peach, target, dying.who, false), true);
            }

            room->setPlayerFlag(current, "chenqing_used");
        }
        return false;
    }
};

class MozhiRecord : public TriggerSkill
{
public:
    MozhiRecord() : TriggerSkill("#mozhi-record")
    {
        events << PreCardUsed;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent e, Room *, ServerPlayer *player, QVariant &data) const
    {
        if (player->getPhase() != Player::Play) return false;
        const Card *card = NULL;
        if (e == PreCardUsed)
            card = data.value<CardUseStruct>().card;
        
        if (card->isKindOf("BasicCard") || card->isNDTrick()) {
            QStringList list = player->tag["MozhiRecord"].toStringList();
            list.append(card->objectName());
            player->tag["MozhiRecord"] = list;
        }
        return false;
    }
};

class MozhiViewAsSkill : public OneCardViewAsSkill
{
public:
    MozhiViewAsSkill() : OneCardViewAsSkill("mozhi")
    {
        response_or_use = true;
        response_pattern = "@@mozhi";
    }

    bool viewFilter(const Card *to_select) const
    {
        if (to_select->isEquipped()) return false;
        QString ori = Self->property("mozhi").toString();
        if (ori.isEmpty()) return NULL;
        Card *a = Sanguosha->cloneCard(ori);
        a->addSubcard(to_select);
        return a->isAvailable(Self);
    }

    const Card *viewAs(const Card *originalCard) const
    {
        QString ori = Self->property("mozhi").toString();
        Card *a = Sanguosha->cloneCard(ori);
        a->addSubcard(originalCard);
        a->setSkillName(objectName());
        return a;
    }

    bool isEnabledAtPlay(const Player *) const
    {
        return false;
    }
};

class Mozhi : public PhaseChangeSkill
{
public:
    Mozhi() : PhaseChangeSkill("mozhi")
    {
        view_as_skill = new MozhiViewAsSkill;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() == Player::Finish) {
            QStringList list = player->tag["MozhiRecord"].toStringList();
            player->tag.remove("MozhiRecord");
            if (list.isEmpty()) return false;
			for (int i = 0; i < 2; i++) {
				room->setPlayerProperty(player, "mozhi", list.first());
				if(!room->askForUseCard(player, "@@mozhi", "@mozhi_ask:"+list.takeFirst())||list.isEmpty())
					break;
			}
        }
        return false;
    }
};

class FengpoRecord : public TriggerSkill
{
public:
    FengpoRecord() : TriggerSkill("#fengpo-record")
    {
        events << EventPhaseChanging << PreCardUsed;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == EventPhaseChanging) {
            if (data.value<PhaseChangeStruct>().to == Player::Play)
                room->setPlayerFlag(player, "-fengporec");
        } else {
            if (player->getPhase() != Player::Play)
                return false;

            const Card *c = NULL;
            if (triggerEvent == PreCardUsed)
                c = data.value<CardUseStruct>().card;

            if (c == NULL || c->isKindOf("SkillCard"))
                return false;
            
            if (triggerEvent == PreCardUsed && !player->hasFlag("fengporec"))
                room->setCardFlag(c, "fengporecc");

            room->setPlayerFlag(player, "fengporec");
        }

        return false;
    }
};

class Fengpo : public TriggerSkill
{
public:
    Fengpo() : TriggerSkill("fengpo")
    {
        events << TargetSpecified << DamageCaused << CardFinished;
    }

    bool trigger(TriggerEvent e, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (e == TargetSpecified) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.to.length() != 1) return false;
            if (use.card == NULL) return false;
            if (!use.card->isKindOf("Slash") && !use.card->isKindOf("Duel")) return false;
            if (!use.card->hasFlag("fengporecc")) return false;

            int n = 0;
            foreach (const Card *card, use.to.first()->getHandcards()) {
                if (card->getSuit() == Card::Diamond)
                    ++n;
            }

            QStringList choices;
            choices << "drawCards" << "addDamage" << "cancel";
            QString choice = room->askForChoice(player, objectName(), choices.join("+"), data);
            if (choice == "cancel") return false;
            room->broadcastSkillInvoke(objectName());
            if (choice == "drawCards") {
                if (n > 0)
                    player->drawCards(n, objectName());
            } else if (choice == "addDamage")
                player->tag["fengpoaddDamage" + use.card->toString()] = n;
        } else if (e == DamageCaused) {
            DamageStruct damage = data.value<DamageStruct>();
            if (damage.card == NULL || damage.from == NULL)
                return false;
            if (damage.from->tag.contains("fengpoaddDamage" + damage.card->toString()) && (damage.card->isKindOf("Slash") || damage.card->isKindOf("Duel"))) {
                damage.damage += damage.from->tag.value("fengpoaddDamage" + damage.card->toString()).toInt();
                data = QVariant::fromValue(damage);
                damage.from->tag.remove("fengpoaddDamage" + damage.card->toString());
            }
        } else if (e == CardFinished) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.to.length() != 1) return false;
            if (use.to.first()->isKongcheng()) return false;
            if (!use.card->isKindOf("Slash") || !use.card->isKindOf("Duel")) return false;
            if (player->tag.contains("fengpoaddDamage" + use.card->toString()))
                player->tag.remove("fengpoaddDamage" + use.card->toString());
        }
        return false;
    }
};

class OlMiji : public TriggerSkill
{
public:
    OlMiji() : TriggerSkill("olmiji")
    {
        events << EventPhaseStart << ChoiceMade;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *target, QVariant &data) const
    {
        if (TriggerSkill::triggerable(target) && triggerEvent == EventPhaseStart
            && target->getPhase() == Player::Finish && target->isWounded() && target->askForSkillInvoke(this)) {
            room->broadcastSkillInvoke(objectName());
            QStringList draw_num;
            for (int i = 1; i <= target->getLostHp(); draw_num << QString::number(i++)){}
            int num = room->askForChoice(target, "olmiji_draw", draw_num.join("+")).toInt();
            target->drawCards(num, objectName());
			QList<int> handcards = target->handCards();
			target->assignmentCards(handcards,objectName(),room->getOtherPlayers(target),num,-1);
			/*
            target->setMark(objectName(), 0);
            if (!target->isKongcheng()) {
                forever {
                    int n = target->getMark(objectName());
                    if (n < num && !target->isKongcheng()) {
                        QList<int> handcards = target->handCards();
                        if (!room->askForYiji(target, handcards, objectName(), false, false, n == 0, num - n)) {
                            if (n == 0)
                                return false; // User select cancel at the first time of askForYiji, it can be treated as canceling the distribution of the cards

                            break;
                        }
                    } else {
                        break;
                    }
                }
                // give the rest cards randomly
                if (target->getMark(objectName()) < num && !target->isKongcheng()) {
                    int rest_num = num - target->getMark(objectName());
                    forever {
                        QList<int> handcard_list = target->handCards();
                        qShuffle(handcard_list);
                        int give = qrand() % rest_num + 1;
                        rest_num -= give;
                        QList<int> to_give = handcard_list.length() < give ? handcard_list : handcard_list.mid(0, give);
                        ServerPlayer *receiver = room->getOtherPlayers(target).at(qrand() % (target->aliveCount() - 1));
                        DummyCard *dummy = new DummyCard(to_give);
                        room->obtainCard(receiver, dummy, false);
                        delete dummy;
                        if (rest_num == 0 || target->isKongcheng())
                            break;
                    }
                }
            }*/
        } else if (triggerEvent == ChoiceMade) {
            QString str = data.toString();
            if (str.startsWith("Yiji:" + objectName()))
                target->addMark(objectName(), str.split(":").last().split("+").length());
        }
        return false;
    }
};


class OlQianxi : public PhaseChangeSkill
{
public:
    OlQianxi() : PhaseChangeSkill("olqianxi")
    {
    }

    bool onPhaseChange(ServerPlayer *target, Room *room) const
    {
        if (target->getPhase() == Player::Start && target->askForSkillInvoke(this)) {

            room->broadcastSkillInvoke(objectName());

            target->drawCards(1, objectName());

            if (target->isNude())
                return false;

            const Card *c = room->askForCard(target, "..!", "@olqianxi");
            if (c == NULL) {
                c = target->getCards("he").at(qrand() % target->getCardCount());
                room->throwCard(c, target);
            }

            if (target->isDead())
                return false;

            QString color;
            if (c->isBlack())
                color = "black";
            else if (c->isRed())
                color = "red";
            else
                return false;
            QList<ServerPlayer *> to_choose;
            foreach (ServerPlayer *p, room->getOtherPlayers(target)) {
                if (target->distanceTo(p) == 1)
                    to_choose << p;
            }
            if (to_choose.isEmpty())
                return false;

            ServerPlayer *victim = room->askForPlayerChosen(target, to_choose, objectName());
            QString pattern = QString(".|%1|.|hand$0").arg(color);
            target->tag[objectName()] = QVariant::fromValue(color);

            room->setPlayerFlag(victim, "OlQianxiTarget");
            room->addPlayerMark(victim, QString("@qianxi_%1").arg(color));
            room->setPlayerCardLimitation(victim, "use,response", pattern, false);

            LogMessage log;
            log.type = "#Qianxi";
            log.from = victim;
            log.arg = QString("no_suit_%1").arg(color);
            room->sendLog(log);
        }
        return false;
    }
};

class OlQianxiClear : public TriggerSkill
{
public:
    OlQianxiClear() : TriggerSkill("#olqianxi-clear")
    {
        events << EventPhaseChanging << Death;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return !target->tag["olqianxi"].toString().isNull();
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == EventPhaseChanging) {
            PhaseChangeStruct change = data.value<PhaseChangeStruct>();
            if (change.to != Player::NotActive)
                return false;
        } else if (triggerEvent == Death) {
            DeathStruct death = data.value<DeathStruct>();
            if (death.who != player)
                return false;
        }

        QString color = player->tag["olqianxi"].toString();
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->hasFlag("OlQianxiTarget")) {
                room->removePlayerCardLimitation(p, "use,response", QString(".|%1|.|hand$0").arg(color));
                room->setPlayerMark(p, QString("@qianxi_%1").arg(color), 0);
            }
        }
        return false;
    }
};

OlRendeCard::OlRendeCard()
{
    mute = true;
    will_throw = false;
    handling_method = Card::MethodNone;
}

bool OlRendeCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    QStringList rende_prop = Self->property("olrende").toString().split("+");
    if (rende_prop.contains(to_select->objectName()))
        return false;

    return targets.isEmpty() && to_select != Self;
}

void OlRendeCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const
{
    ServerPlayer *target = targets.first();

    QDateTime dtbefore = source->tag.value("olrende", QDateTime(QDate::currentDate(), QTime(0, 0, 0))).toDateTime();
    QDateTime dtafter = QDateTime::currentDateTime();

    if (dtbefore.secsTo(dtafter) > 3 * Config.AIDelay / 1000)
        room->broadcastSkillInvoke("rende");

    source->tag["olrende"] = QDateTime::currentDateTime();

    CardMoveReason reason(CardMoveReason::S_REASON_GIVE, source->objectName(), target->objectName(), "olrende", QString());
    room->obtainCard(target, this, reason, false);

    int old_value = source->getMark("olrende");
    int new_value = old_value + subcards.length();
    room->setPlayerMark(source, "olrende", new_value);

    if (old_value < 2 && new_value >= 2)
        room->recover(source, RecoverStruct("olrende", source));

    QSet<QString> rende_prop = source->property("olrende").toString().split("+").toSet();
    rende_prop.insert(target->objectName());
    room->setPlayerProperty(source, "olrende", QStringList(rende_prop.toList()).join("+"));
}

class OlRendeVS : public ViewAsSkill
{
public:
    OlRendeVS() : ViewAsSkill("olrende")
    {
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        if (ServerInfo.GameMode == "04_1v3" && selected.length() + Self->getMark("olrende") >= 2)
            return false;
        else
            return !to_select->isEquipped();
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        if (ServerInfo.GameMode == "04_1v3" && player->getMark("olrende") >= 2)
            return false;

        bool f = false;
        QStringList rende_prop = player->property("olrende").toString().split("+");
        foreach (const Player *p, player->getAliveSiblings()) {
            if (p == player)
                continue;

            if (!rende_prop.contains(p->objectName())) {
                f = true;
                break;
            }
        }

        if (!f)
            return false;

        return !player->isKongcheng();
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (cards.isEmpty())
            return NULL;

        OlRendeCard *rende_card = new OlRendeCard;
        rende_card->addSubcards(cards);
        return rende_card;
    }
};

/*class OlRende : public TriggerSkill
{
public:
    OlRende() : TriggerSkill("olrende")
    {
        events << EventPhaseChanging;
        view_as_skill = new OlRendeVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->getMark("olrende") > 0;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        PhaseChangeStruct change = data.value<PhaseChangeStruct>();
        if (change.to != Player::NotActive)
            return false;
        room->setPlayerMark(player, "olrende", 0);

        room->setPlayerProperty(player, "olrende", QVariant());
        return false;
    }
};*/

OlQingjianCard::OlQingjianCard()
{
    will_throw = false;
    handling_method = Card::MethodNone;
}

void OlQingjianCard::onUse(Room *, CardUseStruct &card_use) const
{
    card_use.to.first()->obtainCard(this, false);
}

class OlQingjianVS : public ViewAsSkill
{
public:
    OlQingjianVS() : ViewAsSkill("olqingjian")
    {
        expand_pile = "olqingjian";
        response_pattern = "@@olqingjian!";
    }

    bool viewFilter(const QList<const Card *> &, const Card *to_select) const
    {
        return Self->getPile("olqingjian").contains(to_select->getId());
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (cards.isEmpty())
            return NULL;

        OlQingjianCard *qj = new OlQingjianCard;
        qj->addSubcards(cards);
        return qj;
    }
};

class OlQingjian : public TriggerSkill
{
public:
    OlQingjian() : TriggerSkill("olqingjian")
    {
        events << CardsMoveOneTime << EventPhaseChanging;
        view_as_skill = new OlQingjianVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == CardsMoveOneTime) {
            if (!TriggerSkill::triggerable(player))
                return false;

            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (!room->getTag("FirstRound").toBool() && player->getPhase() != Player::Draw && move.to == player && move.to_place == Player::PlaceHand) {
                QList<int> ids;
                foreach (int id, move.card_ids) {
                    if (room->getCardOwner(id) == player && room->getCardPlace(id) == Player::PlaceHand)
                        ids << id;
                }
                if (ids.isEmpty())
                    return false;

                player->tag["olqingjian"] = IntList2VariantList(ids);
                const Card *c = room->askForExchange(player, "olqingjian", ids.length(), 1, false, "@olqingjian", true, IntList2StringList(ids).join("#"));
                if (c == NULL) return false;

                player->addToPile("olqingjian", c);
                ServerPlayer *current = room->getCurrent();
                if (!(current == NULL || current->isDead() || current->getPhase() == Player::NotActive))
                    player->setFlags("olqingjian");
            }
        } else {
            PhaseChangeStruct change = data.value<PhaseChangeStruct>();
            if (change.to == Player::NotActive) {
                foreach (ServerPlayer *p, room->getAllPlayers()) {
                    if (p->hasFlag("olqingjian")) {
                        while (!p->getPile("olqingjian").isEmpty()) { // cannot cancel!!!!!!!! must have AI to make program continue
                            if (room->askForUseCard(p, "@@olqingjian!", "@olqingjian-distribute", -1, Card::MethodNone)) {
                                if (p->getPile("olqingjian").isEmpty())
                                    break;
                                if (p->isDead())
                                    break;
                            }
                        }
                        p->setFlags("-olqingjian");
                    }
                }
            }
        }
        return false;
    }
};

OlAnxuCard::OlAnxuCard()
{
    mute = true;
    will_throw = true;
    target_fixed = false;
}

bool OlAnxuCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    if (to_select == Self)
        return false;

    if (targets.isEmpty())
        return true;

    if (targets.length() == 1)
        return to_select->getHandcardNum() != targets.first()->getHandcardNum();

    return false;
}

bool OlAnxuCard::targetsFeasible(const QList<const Player *> &targets, const Player *) const
{
    return targets.length() == 2;
}

void OlAnxuCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const
{
    ServerPlayer *playerA = targets.first();
    ServerPlayer *playerB = targets.last();
    if (playerA->getHandcardNum() < playerB->getHandcardNum()) {
        playerA = targets.last();
        playerB = targets.first();
    }
    if (playerA->isKongcheng())
        return;

    room->setPlayerFlag(playerB, "olanxu_target"); // For AI
    const Card *card = room->askForExchange(playerA, "olanxu", 1, 1, false, QString("@olanxu:%1:%2").arg(source->objectName()).arg(playerB->objectName()));
    room->setPlayerFlag(playerB, "-olanxu_target"); // For AI
    if (!card)
        card = playerA->getRandomHandCard();

    room->obtainCard(playerB, card);

    if (playerA->getHandcardNum() == playerB->getHandcardNum()) {
        QString choices = source->getLostHp() > 0 ? "draw+recover" : "draw";
        QString choice = room->askForChoice(source, "olanxu", choices);
        if (choice == "draw")
            room->drawCards(source, 1, "olanxu");
        else if (choice == "recover") {
            RecoverStruct recover;
            recover.recover = 1;
            recover.who = source;
            recover.reason = "olanxu";
            room->recover(source, recover);
        }
    }
}

class OlAnxu : public ZeroCardViewAsSkill
{
public:
    OlAnxu() : ZeroCardViewAsSkill("olanxu") {
    }

    const Card *viewAs() const
    {
        return new OlAnxuCard;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("OlAnxuCard") && player->getSiblings().length() >= 2;
    }
};

class OlChenqing : public TriggerSkill
{
public:
    OlChenqing() : TriggerSkill("olchenqing") {
        events << Dying;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DyingStruct dying = data.value<DyingStruct>();
        if (dying.who != player)
            return false;

        QList<ServerPlayer *> alives = room->getAlivePlayers();
        foreach(ServerPlayer *source, alives) {
            if (source->hasSkill(this) && source->getMark("@advise_lun") == 0) {
                if (doChenqing(room, source, player)) {
                    if (player->getHp() > 0)
                        return false;
                }
            }
        }
        return false;
    }

    bool triggerable(const Player *target) const
    {
        if (target)
            return target->isAlive();

        return false;
    }

private:
    bool doChenqing(Room *room, ServerPlayer *source, ServerPlayer *victim) const
    {
        QList<ServerPlayer *> targets = room->getOtherPlayers(source);
        targets.removeOne(victim);
        if (targets.isEmpty())
            return false;

        ServerPlayer *target = room->askForPlayerChosen(source, targets, "olchenqing", QString("@olchenqing:%1").arg(victim->objectName()), true, true);
        if (target) {
            room->addPlayerMark(source, "@advise_lun");
            room->broadcastSkillInvoke("olchenqing");

            room->drawCards(target, 4, "olchenqing");

            const Card *to_discard = NULL;
            if (target->getCardCount() > 4) {
                to_discard = room->askForExchange(target, "olchenqing", 4, 4, true, QString("@olchenqing-exchange:%1:%2").arg(source->objectName()).arg(victim->objectName()), false);
            }
            else {
                DummyCard *dummy = new DummyCard;
                dummy->addSubcards(target->getCards("he"));
                dummy->deleteLater();
                to_discard = dummy;
            }
            QSet<Card::Suit> suit;
            foreach(int id, to_discard->getSubcards()) {
                const Card *c = Sanguosha->getCard(id);
                if (c == NULL) continue;
                suit.insert(c->getSuit());
            }
            room->throwCard(to_discard, target);

            if (suit.count() == 4 && room->getCurrentDyingPlayer() == victim) {
                Card *peach = Sanguosha->cloneCard("peach");
                peach->setSkillName("_olchenqing");
                room->useCard(CardUseStruct(peach, target, victim, false), true);
            }

            return true;
        }
        return false;
    }
};

class OlYongsi : public TriggerSkill
{
public:
    OlYongsi() : TriggerSkill("olyongsi") {
        frequency = Compulsory;
        events << DrawNCards << EventPhaseStart;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == DrawNCards) {
            DrawStruct draw = data.value<DrawStruct>();
			if(draw.reason!="draw_phase") return false;
			room->sendCompulsoryTriggerLog(player, "olyongsi", true);
            room->broadcastSkillInvoke("olyongsi");

            QSet<QString> kingdoms;
            QList<ServerPlayer *> alives = room->getAlivePlayers();
            foreach(ServerPlayer *p, alives) {
                QString kingdom = p->getKingdom();
                if (!kingdoms.contains(kingdom))
                    kingdoms.insert(kingdom);
            }
			draw.num = kingdoms.count();
            data = QVariant::fromValue(draw);
        }
        else {
            if (player->getPhase() == Player::Discard) {
                room->sendCompulsoryTriggerLog(player, "olyongsi", true);
                if (!room->askForDiscard(player, "olyongsi", 1, 1, true, true, "@olyongsi"))
                    room->loseHp(HpLostStruct(player, 1, "olyongsi", player));
            }
        }
        return false;
    }
};

class OlJixi : public PhaseChangeSkill
{
public:
    OlJixi() : PhaseChangeSkill("oljixi") {
        frequency = Wake;
        waked_skills = "wangzun";
    }

    bool canWake(TriggerEvent, ServerPlayer *player, QVariant &, Room *room) const
    {
        if (player->getPhase() != Player::Finish || player->getMark(objectName()) > 0) return false;
        if (player->canWake("oljixi")) return true;
        if (player->getMark("oljixi_turn") == 3) {
            LogMessage msg;
            msg.type = "#oljixi-wake";
            msg.from = player;
            msg.arg = objectName();
            room->sendLog(msg);
            return true;
        }
        return false;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        room->setPlayerMark(player, objectName(), 1);

        room->doSuperLightbox(player, "oljixi");
        room->broadcastSkillInvoke("oljixi");
        room->notifySkillInvoked(player, "oljixi");
        if (room->changeMaxHpForAwakenSkill(player, 1, objectName())) {
            room->recover(player, RecoverStruct("oljixi", player));
            QStringList choices;
            if (Sanguosha->getSkill("wangzun"))
                choices << "wangzun";
            QStringList lordskills;
            ServerPlayer *lord = room->getLord();
            if (lord) {
                QList<const Skill *> skills = lord->getVisibleSkillList();
                foreach(const Skill *skill, skills) {
                    if (skill->isLordSkill() && lord->hasLordSkill(skill, true)) {
                        lordskills.append(skill->objectName());
                    }
                }
            }
            if (!lordskills.isEmpty())
                choices << "lordskill";
            if (choices.isEmpty())
                return false;

            QString choice = room->askForChoice(player, "oljixi", choices.join("+"));
            if (choice == "wangzun")
                room->handleAcquireDetachSkills(player, "wangzun");
            else {
                room->drawCards(player, 2, "oljixi");
                room->handleAcquireDetachSkills(player, lordskills);
            }
        }
        return false;
    }
};

class OlJixiRecord : public TriggerSkill
{
public:
    OlJixiRecord() : TriggerSkill("#oljixi") {
        //frequency = Wake;
        events << EventPhaseStart << HpLost;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    int getPriority(TriggerEvent triggerEvent) const
    {
        return TriggerSkill::getPriority(triggerEvent) + 1;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (triggerEvent == EventPhaseStart) {
            if (player->getPhase() == Player::Finish && player->getMark("oljixi") == 0)
                room->addPlayerMark(player, "oljixi_turn", 1);
        }
        else if (triggerEvent == HpLost) {
            if (player->getMark("oljixi") == 0)
                room->setPlayerMark(player, "oljixi_turn", 0);
        }
        return false;
    }
};

class OLLuoying : public TriggerSkill
{
public:
    OLLuoying() : TriggerSkill("olluoying")
    {
        events << CardsMoveOneTime;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *caozhi, QVariant &data) const
    {
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (move.from == caozhi || move.from == NULL)
            return false;
        if (move.to_place == Player::DiscardPile
            && ((move.reason.m_reason & CardMoveReason::S_MASK_BASIC_REASON) == CardMoveReason::S_REASON_DISCARD
            || move.reason.m_reason == CardMoveReason::S_REASON_JUDGEDONE)) {
            QList<int> card_ids;
            int i = 0;
            foreach(int card_id, move.card_ids) {
                if (Sanguosha->getCard(card_id)->getSuit() == Card::Club) {
                    if (move.reason.m_reason == CardMoveReason::S_REASON_JUDGEDONE
                        && move.from_places[i] == Player::PlaceJudge)
                        card_ids << card_id;
                    else if (move.reason.m_reason != CardMoveReason::S_REASON_JUDGEDONE
                        && (move.from_places[i] == Player::PlaceHand || move.from_places[i] == Player::PlaceEquip))
                        card_ids << card_id;
                }
                i++;
            }
            if (card_ids.isEmpty())
                return false;
            if (caozhi->askForSkillInvoke(this, data)) {
                room->broadcastSkillInvoke("luoying");
                DummyCard *dummy = new DummyCard(card_ids);
                room->obtainCard(caozhi, dummy);
                delete dummy;
            }
        }
        return false;
    }
};

class OLZhengnan : public TriggerSkill
{
public:
    OLZhengnan() : TriggerSkill("olzhengnan")
    {
        events << Death;
        frequency = Frequent;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *guansuo, QVariant &data) const
    {
        DeathStruct death = data.value<DeathStruct>();
        ServerPlayer *player = death.who;
        if (guansuo == player) return false;
        if (guansuo->isAlive() && room->askForSkillInvoke(guansuo, objectName(), data)) {
            room->broadcastSkillInvoke(objectName());
            guansuo->drawCards(3, objectName());
            if (guansuo->isDead()) return false;
            QStringList choices;
            if (!guansuo->hasSkill("wusheng", true)) choices << "wusheng";
            if (!guansuo->hasSkill("dangxian", true)) choices << "dangxian";
            if (!guansuo->hasSkill("zhiman", true)) choices << "zhiman";
            if (choices.isEmpty()) return false;
            QString choice = room->askForChoice(guansuo, "olzhengnan", choices.join("+"), QVariant());
            if (!guansuo->hasSkill(choice))
                room->handleAcquireDetachSkills(guansuo, choice);
        }
        return false;
    }
};

class Lingren : public TriggerSkill
{
public:
    Lingren() : TriggerSkill("lingren")
    {
        events << TargetSpecified;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->getMark("lingren-PlayClear") > 0 || player->getPhase() != Player::Play) return false;
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.card->isKindOf("Slash") || (use.card->isKindOf("TrickCard") && use.card->isDamageCard())) {
            QList<ServerPlayer *> targets = use.to;
            if (targets.contains(player))
                targets.removeOne(player);
            if (targets.isEmpty()) return false;
            ServerPlayer *target = room->askForPlayerChosen(player, targets, objectName(), "@lingren-invoke", true, true);
            if (!target) return false;
            room->broadcastSkillInvoke(objectName());
            room->addPlayerMark(player, "lingren-PlayClear");
            QString hasbasic = "hasnobasic", hastrick = "hasnotrick", hasequip = "hasnoequip";
            foreach (const Card *c, target->getCards("h")) {
                if (c->isKindOf("BasicCard")) hasbasic = "hasbasic";
                else if (c->isKindOf("TrickCard")) hastrick = "hastrick";
                else if (c->isKindOf("EquipCard")) hasequip = "hasequip";
            }
            LogMessage log;
            log.type = "#LingrenGuess";
            log.from = player;
            log.to << target;

            QString choiceo = room->askForChoice(player, "lingren", "hasbasic+hasnobasic", QVariant::fromValue(target));
            log.arg = "lingren:" + choiceo;
            room->sendLog(log);

            QString choicet = room->askForChoice(player, "lingren", "hastrick+hasnotrick", QVariant::fromValue(target));
            log.arg = "lingren:" + choicet;
            room->sendLog(log);

            QString choiceth = room->askForChoice(player, "lingren", "hasequip+hasnoequip", QVariant::fromValue(target));
            log.arg = "lingren:" + choiceth;
            room->sendLog(log);

            int n = 0;
            if (choiceo == hasbasic)
                n++;
            if (choicet == hastrick)
                n++;
            if (choiceth == hasequip)
                n++;

            log.type = "#LingrenGuessResult";
            log.arg= QString::number(n);
            room->sendLog(log);

            if (n == 0) return false;
            if (n == 3) {
                room->setPlayerFlag(target, "lingren_damage_to");
                room->setCardFlag(use.card, "lingren_damage_card");
                player->drawCards(2, objectName());
                room->acquireNextTurnSkills(player, objectName(), "jianxiong|xingshang");
            } else if (n == 2) {
                room->setPlayerFlag(target, "lingren_damage_to");
                room->setCardFlag(use.card, "lingren_damage_card");
                player->drawCards(2, objectName());
            } else {
                room->setPlayerFlag(target, "lingren_damage_to");
                room->setCardFlag(use.card, "lingren_damage_card");
            }
        }
        return false;
    }
};

class LingrenEffect : public TriggerSkill
{
public:
    LingrenEffect() : TriggerSkill("#lingreneffect")
    {
        events << DamageCaused;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (damage.to->isAlive() && damage.to->hasFlag("lingren_damage_to") && damage.card->hasFlag("lingren_damage_card")) {
            room->setPlayerFlag(damage.to, "-lingren_damage_to");
            room->setCardFlag(damage.card, "-lingren_damage_card");
            LogMessage log;
            log.type = "#LingrenDamage";
            log.from = damage.from;
            log.to << damage.to;
            log.arg = "lingren";
            log.arg2 = QString::number(++damage.damage);
            room->sendLog(log);
            data = QVariant::fromValue(damage);
        }
        return false;
    }
};

class Fujian : public PhaseChangeSkill
{
public:
    Fujian() : PhaseChangeSkill("fujian")
    {
        frequency = Compulsory;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Finish) return false;
        int n = player->getHandcardNum();
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            if (p->getHandcardNum() < n)
                n = p->getHandcardNum();
        }
        if (n < 0) n = 0;
        ServerPlayer *target = room->getOtherPlayers(player).at(qrand() % room->getOtherPlayers(player).length());
        room->notifySkillInvoked(player, objectName());
        room->broadcastSkillInvoke(objectName());
        room->doAnimate(QSanProtocol::S_ANIMATE_INDICATE, player->objectName(), target->objectName());;
        LogMessage log;
        log.type = "#FujianWatch";
        log.from = player;
        log.to << target;
        log.arg = "fujian";
        log.arg2 = QString::number(n);
        if (n == 0)
            room->sendLog(log);
        else {
            QList<int> handcards;
            QList<int> list;
            foreach (int id, target->handCards()) {
                handcards << id;
            }
            for (int i = 1; i <= n; i++) {
                if (handcards.isEmpty()) break;
                int id = handcards.at(qrand() % handcards.length());
                handcards.removeOne(id);
                list << id;
            }
            if (list.isEmpty())
                room->sendLog(log);
            else {
                QStringList slist;
                foreach (int id, list) {
                    slist << Sanguosha->getCard(id)->toString();
                }
                foreach(ServerPlayer *p, room->getAllPlayers(true)) {
                    if (p == player) continue;
                    room->sendLog(log, p);
                }
                log.type = "$FujianWatch";
                log.card_str = slist.join("+");
                room->sendLog(log, player);
                room->fillAG(list, player);
                room->askForAG(player, list, true, objectName());
                room->clearAG(player);
            }
        }
        return false;
    }
};

NeifaCard::NeifaCard()
{
}

bool NeifaCard::targetsFeasible(const QList<const Player *> &targets, const Player *) const
{
    return targets.length() >= 0 && targets.length() <= 1;
}

bool NeifaCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *) const
{
    return targets.isEmpty() && to_select->getCardCount(true, true) > to_select->getHandcardNum();
}

void NeifaCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const
{
    if (targets.isEmpty())
        source->drawCards(2, "neifa");
    else {
        foreach (ServerPlayer *p, targets) {
            if (source->isDead()) return;
            if (p->isDead() || p->getCards("ej").isEmpty()) continue;
            int card_id = room->askForCardChosen(source, p, "ej", "neifa");
            room->obtainCard(source, card_id, true);
        }
    }
}

class NeifaVS : public ZeroCardViewAsSkill
{
public:
    NeifaVS() : ZeroCardViewAsSkill("neifa")
    {
    }

    const Card *viewAs() const
    {
        QString pattern = Sanguosha->currentRoomState()->getCurrentCardUsePattern();
        if (pattern == "@@neifa")
            return new NeifaCard;
        else
            return new ExtraCollateralCard;
    }

    bool isEnabledAtPlay(const Player *) const
    {
        return false;
    }

    bool isEnabledAtResponse(const Player *, const QString &pattern) const
    {
        return pattern.startsWith("@@neifa");
    }
};

class Neifa : public TriggerSkill
{
public:
    Neifa() : TriggerSkill("neifa")
    {
        events << EventPhaseStart << CardUsed << PreCardUsed;
        view_as_skill = new NeifaVS;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() != Player::Play) return false;
            if (!room->askForUseCard(player, "@@neifa", "@neifa")) return false;
            if (player->isDead() || !player->canDiscard(player, "he")) return false;

            const Card *card = room->askForDiscard(player, objectName(), 1, 1, false, true);
            if (!card) return false;
            card = Sanguosha->getCard(card->getSubcards().first());

            if (card->isKindOf("BasicCard")) {
                room->setPlayerCardLimitation(player, "use", "TrickCard,EquipCard", true);
                int x = qMin(5, NeifaX(player));
                if (x <= 0) return false;
                room->addPlayerMark(player, "&neifa+basic-Clear", x);
                room->addSlashCishu(player, x);
                room->addSlashMubiao(player, 1);
            } else {
                room->setPlayerCardLimitation(player, "use", "BasicCard", true);
                room->setPlayerFlag(player, "neifa_not_basic");
                int x = qMin(5, NeifaX(player));
                if (x <= 0) return false;
                room->addPlayerMark(player, "&neifa+notbasic-Clear", x);
            }
        } else if (event == CardUsed) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card->isKindOf("EquipCard")) return false;

            int n = player->getMark("&neifa+notbasic-Clear");
            n = qMin(5, n);
            int mark = player->getMark("neifa_equip-Clear");
            room->addPlayerMark(player, "neifa_equip-Clear");
            if (n <= 0 || mark >= 2) return false;

            room->sendCompulsoryTriggerLog(player, objectName(), true, true);
            player->drawCards(n, objectName());
        } else {
            if (!player->hasFlag("neifa_not_basic")) return false;
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card->isNDTrick() || use.card->isKindOf("Nullification")) return false;

            QList<ServerPlayer *> ava;
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (use.to.contains(p)) continue;
                if (use.from->canUse(use.card,p))
                    ava << p;
            }

            QStringList choices;
            if (!ava.isEmpty()) choices << "add";
            if (use.to.length() > 1) choices << "remove";
            if (choices.isEmpty()) return false;
            choices << "cancel";

            QString choice = room->askForChoice(player, objectName(), choices.join("+"), data);
            if (choice == "cancel") return false;

            if (use.card->isKindOf("Collateral")) {
                if (choice == "add") {
					QStringList tos;
					tos.append(use.card->toString());
					foreach (ServerPlayer *t, use.to)
						tos.append(t->objectName());
					room->setPlayerProperty(player, "extra_collateral", tos.join("+"));
                    room->askForUseCard(player, "@@neifa!", "@neifa1:" + use.card->objectName(), 1);

					ServerPlayer *p = player->tag["ExtraCollateralTarget"].value<ServerPlayer *>();
					player->tag.remove("ExtraCollateralTarget");
					if (p) {
						LogMessage log;
						log.type = "#QiaoshuiAdd";
						log.from = player;
						log.to << p;
						log.card_str = use.card->toString();
						log.arg = "neifa";
						room->sendLog(log);
						room->doAnimate(QSanProtocol::S_ANIMATE_INDICATE, player->objectName(), p->objectName());
						room->notifySkillInvoked(player, objectName());
						room->broadcastSkillInvoke(objectName());

						use.to.append(p);
						room->sortByActionOrder(use.to);
						ServerPlayer *victim = p->tag["collateralVictim"].value<ServerPlayer *>();
						if (victim) {
							LogMessage log;
							log.type = "#CollateralSlash";
							log.from = player;
							log.to << victim;
							room->sendLog(log);
							room->doAnimate(QSanProtocol::S_ANIMATE_INDICATE, p->objectName(), victim->objectName());
						}
					}else {
                        ServerPlayer *target = ava.at(qrand() % ava.length());
                        QList<ServerPlayer *> victims;
                        foreach (ServerPlayer *p, room->getOtherPlayers(target)) {
                            if (target->canSlash(p))
                                victims << p;
                        }
                        Q_ASSERT(!victims.isEmpty());
                        ServerPlayer *victim = victims.at(qrand() % victims.length());
                        target->tag["collateralVictim"] = QVariant::fromValue(victim);
                        LogMessage log;
                        log.type = "#QiaoshuiAdd";
                        log.from = player;
                        log.to << target;
                        log.card_str = use.card->toString();
                        log.arg = "neifa";
                        room->sendLog(log);
                        room->doAnimate(QSanProtocol::S_ANIMATE_INDICATE, player->objectName(), target->objectName());
                        room->notifySkillInvoked(player, objectName());
                        room->broadcastSkillInvoke(objectName());

                        use.to.append(target);
                        room->sortByActionOrder(use.to);

                        log.to.clear();
                        log.type = "#CollateralSlash";
                        log.to << victim;
                        room->sendLog(log);
                        room->doAnimate(QSanProtocol::S_ANIMATE_INDICATE, target->objectName(), victim->objectName());
                    }
                } else {
                    ServerPlayer *target = room->askForPlayerChosen(player, use.to, objectName(), "@neifa-remove:" + use.card->objectName());
                    LogMessage log;
                    log.type = "#QiaoshuiRemove";
                    log.from = player;
                    log.to << target;
                    log.card_str = use.card->toString();
                    log.arg = "neifa";
                    room->sendLog(log);
                    room->doAnimate(QSanProtocol::S_ANIMATE_INDICATE, player->objectName(), target->objectName());
                    room->notifySkillInvoked(player, objectName());
                    room->broadcastSkillInvoke(objectName());
                    use.to.removeOne(target);
                }
            } else {
                if (choice == "add") {
                    ServerPlayer *target = room->askForPlayerChosen(player, ava, objectName(), "@neifa-add:" + use.card->objectName());
                    LogMessage log;
                    log.type = "#QiaoshuiAdd";
                    log.from = player;
                    log.to << target;
                    log.card_str = use.card->toString();
                    log.arg = "neifa";
                    room->sendLog(log);
                    room->doAnimate(QSanProtocol::S_ANIMATE_INDICATE, player->objectName(), target->objectName());
                    room->notifySkillInvoked(player, objectName());
                    room->broadcastSkillInvoke(objectName());
                    use.to << target;
                    room->sortByActionOrder(use.to);
                } else {
                    ServerPlayer *target = room->askForPlayerChosen(player, use.to, objectName(), "@neifa-remove:" + use.card->objectName());
                    LogMessage log;
                    log.type = "#QiaoshuiRemove";
                    log.from = player;
                    log.to << target;
                    log.card_str = use.card->toString();
                    log.arg = "neifa";
                    room->sendLog(log);
                    room->doAnimate(QSanProtocol::S_ANIMATE_INDICATE, player->objectName(), target->objectName());
                    room->notifySkillInvoked(player, objectName());
                    room->broadcastSkillInvoke(objectName());
                    use.to.removeOne(target);
                }
            }
            data = QVariant::fromValue(use);
        }
        return false;
    }
private:
    int NeifaX(ServerPlayer *player) const
    {
        int x = 0;
        foreach (const Card *c, player->getCards("h")) {
            if (!player->canUse(c))
                x++;
        }

        return x;
    }
};

class Tuogu : public TriggerSkill
{
public:
    Tuogu() : TriggerSkill("tuogu")
    {
        events << Death;
        frequency = Limited;
        limit_mark = "@tuoguMark";
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        ServerPlayer *who = data.value<DeathStruct>().who;
        if (!who || who == player || player->getMark("@tuoguMark") <= 0) return false;

        QStringList list;

        QString name = who->getGeneralName();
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

        if (who->getGeneral2()) {
            QString name2 = who->getGeneral2Name();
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
        if (!player->askForSkillInvoke(this, QVariant::fromValue(who))) return false;

        room->broadcastSkillInvoke(objectName());
        room->doSuperLightbox(player, "tuogu");
        room->removePlayerMark(player, "@tuoguMark");

        QString skill = room->askForChoice(who, objectName(), list.join("+"), QVariant::fromValue(player));
        if (player->hasSkill(skill)) return false;
        room->acquireSkill(player, skill);
        return false;
    }
};

class Shanzhuan : public TriggerSkill
{
public:
    Shanzhuan() : TriggerSkill("shanzhuan")
    {
        events << Damage << EventPhaseChanging;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == Damage) {
            ServerPlayer *to = data.value<DamageStruct>().to;
            if (!to || to->isDead() || to == player || to->isNude() || !to->hasJudgeArea() || !to->getJudgingArea().isEmpty()) return false;
            if (!player->askForSkillInvoke(this, QVariant::fromValue(to))) return false;
            room->broadcastSkillInvoke(objectName());

            int id = room->askForCardChosen(player, to, "he", objectName());
            const Card *card = Sanguosha->getCard(id);

            LogMessage log;
            log.from = player;
            log.to << to;
            log.card_str = card->toString();
            CardMoveReason reason(CardMoveReason::S_REASON_PUT, player->objectName(), to->objectName(), "shanzhuan", QString());
            if (card->isKindOf("DelayedTrick")) {
                log.type = "$ShanzhuanPut";
            } else {
                log.type = "$ShanzhuanViewAsPut";
                WrappedCard *c = Sanguosha->getWrappedCard(card->getId());
				room->moveCardTo(card, to, Player::PlaceTable, reason, true);
                if (card->isRed()) {
                    Indulgence *indulgence = new Indulgence(card->getSuit(), card->getNumber());
                    indulgence->setSkillName("shanzhuan");
                    c->takeOver(indulgence);
                    room->broadcastUpdateCard(room->getAllPlayers(true), card->getId(), indulgence);
                } else if (card->isBlack()) {
                    SupplyShortage *supply_shortage = new SupplyShortage(card->getSuit(), card->getNumber());
                    supply_shortage->setSkillName("shanzhuan");
                    c->takeOver(supply_shortage);
                    room->broadcastUpdateCard(room->getAllPlayers(true), card->getId(), supply_shortage);
                }
                log.arg = card->objectName();
            }
            room->sendLog(log);
			room->moveCardTo(card, to, Player::PlaceDelayedTrick, reason, true);
        } else {
            PhaseChangeStruct change = data.value<PhaseChangeStruct>();
            if (change.to != Player::NotActive) return false;
            if (player->getMark("damage_point_round") > 0) return false;
            if (!player->askForSkillInvoke(this, "draw")) return false;
            room->broadcastSkillInvoke(objectName());
            player->drawCards(1, objectName());
        }

        return false;
    }
};

class SecondTuogu : public TriggerSkill
{
public:
    SecondTuogu() : TriggerSkill("secondtuogu")
    {
        events << Death;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        ServerPlayer *who = data.value<DeathStruct>().who;
        if (!who || who == player) return false;

        QStringList list;

        QString name = who->getGeneralName();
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

        if (who->getGeneral2()) {
            QString name2 = who->getGeneral2Name();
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
        if (!player->askForSkillInvoke(this, QVariant::fromValue(who))) return false;
        room->broadcastSkillInvoke(objectName());
        QString sk = player->property("secondtuogu_skill").toString();
        QString skill = room->askForChoice(who, objectName(), list.join("+"), QVariant::fromValue(player));
        room->setPlayerProperty(player, "secondtuogu_skill", skill);
        /*QStringList sks;
        if (player->hasSkill(sk))
            sks << "-" + sk;
        if (!player->hasSkill(skill))
            sks << skill;
        if (sks.isEmpty()) return false;
        room->handleAcquireDetachSkills(player, sks);*/
        if (player->hasSkill(sk))
            room->detachSkillFromPlayer(player, sk);
        if (player->isAlive() && !player->hasSkill(skill))
            room->acquireSkill(player, skill);
        return false;
    }
};

YoulongDialog *YoulongDialog::getInstance(const QString &object)
{
    static YoulongDialog *instance;
    if (instance == NULL || instance->objectName() != object)
        instance = new YoulongDialog(object);

    return instance;
}

YoulongDialog::YoulongDialog(const QString &object)
    : GuhuoDialog(object)
{
}

bool YoulongDialog::isButtonEnabled(const QString &button_name) const
{
    const Card *card = map[button_name];
    if (Self->getChangeSkillState("youlong") == 1 && !card->isNDTrick()) return false;
    if (Self->getChangeSkillState("youlong") == 2 && !card->isKindOf("BasicCard")) return false;
    return Self->getMark(objectName() + "_" + button_name) <= 0 && button_name != "normal_slash"
            && !Self->isCardLimited(card, Card::MethodUse) && card->isAvailable(Self);
}

YoulongCard::YoulongCard()
{
    mute = true;
}

bool YoulongCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
        const Card *card = NULL;
        if (!user_string.isEmpty())
            card = Sanguosha->cloneCard(user_string.split("+").first());
        return card && card->targetFilter(targets, to_select, Self) && !Self->isProhibited(to_select, card, targets);
    }

    const Card *_card = Self->tag.value("youlong").value<const Card *>();
    if (_card == NULL)
        return false;

    Card *card = Sanguosha->cloneCard(_card);
    card->setCanRecast(false);
    card->deleteLater();
    if (card && card->targetFixed())  //��Դ��bug�������Ѷ�Ϊ֮
        return targets.isEmpty() && to_select == Self && !Self->isProhibited(to_select, card, targets);
    return card && card->targetFilter(targets, to_select, Self) && !Self->isProhibited(to_select, card, targets);
}

/*bool YoulongCard::targetFixed() const
{
    if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
        const Card *card = NULL;
        if (!user_string.isEmpty())
            card = Sanguosha->cloneCard(user_string.split("+").first());
        return card && card->targetFixed();
    }

    const Card *_card = Self->tag.value("youlong").value<const Card *>();
    if (_card == NULL)
        return false;

    Card *card = Sanguosha->cloneCard(_card);
    card->setCanRecast(false);
    card->deleteLater();
    return card && card->targetFixed();
}*/

bool YoulongCard::targetsFeasible(const QList<const Player *> &targets, const Player *Self) const
{
    if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
        const Card *card = NULL;
        if (!user_string.isEmpty())
            card = Sanguosha->cloneCard(user_string.split("+").first());
        return card && card->targetsFeasible(targets, Self);
    }

    const Card *_card = Self->tag.value("youlong").value<const Card *>();
    if (_card == NULL)
        return false;

    Card *card = Sanguosha->cloneCard(_card);
    card->setCanRecast(false);
    card->deleteLater();
    return card && card->targetsFeasible(targets, Self);
}

const Card *YoulongCard::validate(CardUseStruct &card_use) const
{
    ServerPlayer *source = card_use.from;
    Room *room = source->getRoom();

    QString tl = user_string;
    if ((user_string.contains("slash") || user_string.contains("Slash"))
        && Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
        QStringList tl_list;
        if (card_use.from->getMark("youlong_slash") <= 0)
            tl_list << "slash";
        if (!Config.BanPackages.contains("maneuvering")) {
            if (card_use.from->getMark("youlong_thunder_slash") <= 0)
                tl_list << "thunder_slash";
            if (card_use.from->getMark("youlong_fire_slash") <= 0)
                tl_list << "fire_slash";
        }
        if (tl_list.isEmpty()) return NULL;
        tl = room->askForChoice(source, "youlong_slash", tl_list.join("+"));
    }
    if (card_use.from->getMark("youlong_" + tl) > 0) return NULL;

    QStringList areas;
    for (int i = 0; i < 5; i++){
        if (source->hasEquipArea(i))
            areas << QString::number(i);
    }
    if (areas.isEmpty()) return NULL;

    if (source->getChangeSkillState("youlong") == 1) {
        room->addPlayerMark(source, "youlong_trick_lun");
        room->setChangeSkillState(source, "youlong", 2);
    } else {
        room->addPlayerMark(source, "youlong_basic_lun");
        room->setChangeSkillState(source, "youlong", 1);
    }

    QString area = room->askForChoice(source, "youlong", areas.join("+"));
    source->throwEquipArea(area.toInt());

    Card *use_card = Sanguosha->cloneCard(tl);
    use_card->setSkillName("youlong");
	use_card->deleteLater();
    room->addPlayerMark(source, "youlong_" + tl);
    return use_card;
}

const Card *YoulongCard::validateInResponse(ServerPlayer *source) const
{
    Room *room = source->getRoom();
    QString tl;
    if (user_string == "peach+analeptic") {
        QStringList tl_list;
        if (source->getMark("youlong_peach") <= 0)
            tl_list << "peach";
        if (!Config.BanPackages.contains("maneuvering") && source->getMark("youlong_analeptic") <= 0)
            tl_list << "analeptic";
        if (tl_list.isEmpty()) return NULL;
        tl = room->askForChoice(source, "youlong_saveself", tl_list.join("+"));
    } else if (user_string == "slash") {
        QStringList tl_list;
        if (source->getMark("youlong_slash") <= 0)
            tl_list << "slash";
        if (!Config.BanPackages.contains("maneuvering")) {
            if (source->getMark("youlong_thunder_slash") <= 0)
                tl_list << "thunder_slash";
            if (source->getMark("youlong_fire_slash") <= 0)
                tl_list << "fire_slash";
        }
        if (tl_list.isEmpty()) return NULL;
        tl = room->askForChoice(source, "youlong_slash", tl_list.join("+"));
    } else
        tl = user_string;

    if (source->getMark("youlong_" + tl) > 0) return NULL;

    QStringList areas;
    for (int i = 0; i < 5; i++){
        if (source->hasEquipArea(i))
            areas << QString::number(i);
    }
    if (areas.isEmpty()) return NULL;

    if (source->getChangeSkillState("youlong") == 1) {
        room->addPlayerMark(source, "youlong_trick_lun");
        room->setChangeSkillState(source, "youlong", 2);
    } else {
        room->addPlayerMark(source, "youlong_basic_lun");
        room->setChangeSkillState(source, "youlong", 1);
    }

    QString area = room->askForChoice(source, "youlong", areas.join("+"));
    source->throwEquipArea(area.toInt());

    Card *use_card = Sanguosha->cloneCard(tl);
    use_card->setSkillName("youlong");
	use_card->deleteLater();
    room->addPlayerMark(source, "youlong_" + tl);
    return use_card;
}

class Youlong : public ZeroCardViewAsSkill
{
public:
    Youlong() : ZeroCardViewAsSkill("youlong")
    {
        change_skill = true;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        if (!player->hasEquipArea()) return false;
        return (player->getChangeSkillState(objectName()) == 1 && player->getMark("youlong_trick_lun") <= 0) ||
                (player->getChangeSkillState(objectName()) == 2 && player->getMark("youlong_basic_lun") <= 0);
    }

    bool isEnabledAtResponse(const Player *player, const QString &pattern) const
    {
        if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE)
            return false;
        if (!player->hasEquipArea()) return false;
        if (pattern == "peach" && player->getMark("Global_PreventPeach") > 0) return false;

        bool can_use = false, trick = false, basic = false;
        QStringList patterns = pattern.split("+");
        foreach (QString name, patterns) {
            name = name.toLower();
            if (player->getMark("youlong_" + name) > 0) continue;
            Card *card = Sanguosha->cloneCard(name);
            if (!card) continue;
            card->deleteLater();
            can_use = true;
            if (card->isKindOf("BasicCard"))
                basic = true;
            else if (card->isNDTrick())
                trick = true;
        }
        if (!can_use) {
            patterns = pattern.split(",");
            foreach (QString name, patterns) {
                name = name.toLower();
                if (player->getMark("youlong_" + name) > 0) continue;
                Card *card = Sanguosha->cloneCard(name);
                if (!card) continue;
                card->deleteLater();
                can_use = true;
                if (card->isKindOf("BasicCard"))
                    basic = true;
                else if (card->isNDTrick())
                    trick = true;
            }
        }
        if (!can_use) return false;
        return (player->getMark("youlong_trick_lun") <= 0 && trick && player->getChangeSkillState("youlong") == 1) ||
                (player->getMark("youlong_basic_lun") <= 0 && basic && player->getChangeSkillState("youlong") == 2);
    }

    bool isEnabledAtNullification(const ServerPlayer *player) const
    {
        if (player->getMark("youlong_trick_lun") > 0) return false;
        return player->getMark("youlong_nullification") <= 0 && player->hasEquipArea() && player->getChangeSkillState("youlong") == 1;
    }

    const Card *viewAs() const
    {
        if (Sanguosha->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
            YoulongCard *card = new YoulongCard;
            card->setUserString(Sanguosha->getCurrentCardUsePattern());
            return card;
        }

        const Card *c = Self->tag.value("youlong").value<const Card *>();
        if (c && c->isAvailable(Self)) {
            YoulongCard *card = new YoulongCard;
            card->setUserString(c->objectName());
            return card;
        } else
            return NULL;
        return NULL;
    }

    QDialog *getDialog() const
    {
        return YoulongDialog::getInstance("youlong");
    }
};

class Luanfeng : public TriggerSkill
{
public:
    Luanfeng() : TriggerSkill("luanfeng")
    {
        events << Dying;
        frequency = Limited;
        limit_mark = "@luanfengMark";
    }


    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->getMark("@luanfengMark") <= 0) return false;
        DyingStruct dying = data.value<DyingStruct>();
        if (dying.who->getMaxHp() < player->getMaxHp()) return false;
        if (!player->askForSkillInvoke(this, dying.who)) return false;

        room->broadcastSkillInvoke(objectName());
        room->doSuperLightbox(player, "luanfeng");
        room->removePlayerMark(player, "@luanfengMark");

        int recover = qMin(3, dying.who->getMaxHp()) - dying.who->getHp();
        room->recover(dying.who, RecoverStruct(player, NULL, recover, "luanfeng"));
        QList<int> list;
        for (int i = 0; i < 5; i++) {
            if (!dying.who->hasEquipArea(i))
                list << i;
        }
        if (!list.isEmpty())
            dying.who->obtainEquipArea(list);
        int n = 6 - list.length() - dying.who->getHandcardNum();
        if (n > 0)
            dying.who->drawCards(n, objectName());
        if (dying.who == player) {
            foreach (QString mark, player->getMarkNames()) {
                if (mark.startsWith("youlong_") && !mark.endsWith("_lun") && player->getMark(mark) > 0)
                    room->setPlayerMark(player, mark, 0);
            }
        }
        return false;
    }
};

class Weiyi : public MasochismSkill
{
public:
    Weiyi() : MasochismSkill("weiyi")
    {
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    void onDamaged(ServerPlayer *player, const DamageStruct &) const
    {
        Room *room = player->getRoom();
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (player->isDead()) return;
            if (!p->isAlive() || !p->hasSkill(this)) continue;
            QStringList targets = p->property("weiyi_targets").toStringList();
            if (targets.contains(player->objectName())) continue;

            QStringList choices;
            if (player->getHp() >= p->getHp())
                choices << "losehp=" + player->objectName();
            if (player->getHp() <= p->getHp() && player->isWounded())
                choices << "recover=" + player->objectName();
            if (choices.isEmpty()) continue;
            choices << "cancel";
            QString choice = room->askForChoice(p, objectName(), choices.join("+"), QVariant::fromValue(player));
            if (choice == "cancel") continue;

            targets << player->objectName();
            room->setPlayerProperty(p, "weiyi_targets", targets);
            if (choice.startsWith("losehp")) {
                room->broadcastSkillInvoke(objectName(), 1);
                room->loseHp(HpLostStruct(player, 1, objectName(), p));
            } else {
                room->broadcastSkillInvoke(objectName(), 2);
                room->recover(player, RecoverStruct("weiyi", p));
            }

        }
    }
};

JinzhiCard::JinzhiCard(QString skill_name): skill_name(skill_name)
{
    handling_method = Card::MethodDiscard;
}

bool JinzhiCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
        Card *card = Sanguosha->cloneCard(user_string.split("+").first());
		if (card){
			card->addSubcards(subcards);
			card->setSuit(Card::NoSuit);
			card->setNumber(0);
			card->setCanRecast(false);
			card->deleteLater();
		}
        if (card && card->targetFilter(targets, to_select, Self) && !Self->isProhibited(to_select, card, targets)) {
            if (!card->isKindOf("Slash"))
                return true;
            else {
                if (Self->hasFlag("slashNoDistanceLimit"))
                    return true;

                int distance_fix = 0;
                if (Self->getWeapon() && subcards.contains(Self->getWeapon()->getId())) {
                    const Weapon *weapon = qobject_cast<const Weapon *>(Self->getWeapon()->getRealCard());
                    distance_fix += weapon->getRange() - Self->getAttackRange(false);
                }
                if (Self->getOffensiveHorse() && subcards.contains(Self->getOffensiveHorse()->getId())) {
                    const Horse *OffensiveHorse = qobject_cast<const Horse *>(Self->getOffensiveHorse()->getRealCard());
                    distance_fix -= OffensiveHorse->getCorrect();
                }
                return Self->canSlash(to_select, true, distance_fix);
            }
        }
    }

    const Card *_card = Self->tag.value(skill_name).value<const Card *>();
    if (_card == NULL)
        return false;

    Card *card = Sanguosha->cloneCard(_card);
	card->addSubcards(subcards);
	card->setSuit(Card::NoSuit);
	card->setNumber(0);
    card->setCanRecast(false);
    card->deleteLater();
    if (card && card->targetFilter(targets, to_select, Self) && !Self->isProhibited(to_select, card, targets)) {
        if (!card->isKindOf("Slash"))
            return true;
        else {
            if (Self->hasFlag("slashNoDistanceLimit"))
                return true;

            int distance_fix = 0;
            if (Self->getWeapon() && subcards.contains(Self->getWeapon()->getId())) {
                const Weapon *weapon = qobject_cast<const Weapon *>(Self->getWeapon()->getRealCard());
                distance_fix += weapon->getRange() - Self->getAttackRange(false);
            }
            if (Self->getOffensiveHorse() && subcards.contains(Self->getOffensiveHorse()->getId())) {
                const Horse *OffensiveHorse = qobject_cast<const Horse *>(Self->getOffensiveHorse()->getRealCard());
                distance_fix -= OffensiveHorse->getCorrect();
            }
            return Self->canSlash(to_select, true, distance_fix);
        }
    }
    return false;
}

bool JinzhiCard::targetFixed() const
{
    if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
        const Card *card = NULL;
        if (!user_string.isEmpty())
            card = Sanguosha->cloneCard(user_string.split("+").first());
        return card && card->targetFixed();
    }

    const Card *_card = Self->tag.value(skill_name).value<const Card *>();
    if (_card == NULL)
        return false;

    Card *card = Sanguosha->cloneCard(_card);
    card->setCanRecast(false);
    card->deleteLater();
    return card && card->targetFixed();
}

bool JinzhiCard::targetsFeasible(const QList<const Player *> &targets, const Player *Self) const
{
    if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
        const Card *card = NULL;
        if (!user_string.isEmpty())
            card = Sanguosha->cloneCard(user_string.split("+").first());
        return card && card->targetsFeasible(targets, Self);
    }

    const Card *_card = Self->tag.value(skill_name).value<const Card *>();
    if (_card == NULL)
        return false;

    Card *card = Sanguosha->cloneCard(_card);
	card->addSubcards(subcards);
	card->setSuit(Card::NoSuit);
	card->setNumber(0);
    card->setCanRecast(false);
    card->deleteLater();
    return card && card->targetsFeasible(targets, Self);
}

const Card *JinzhiCard::validate(CardUseStruct &card_use) const
{
    ServerPlayer *source = card_use.from;
    Room *room = source->getRoom();

    QString tl = user_string;
    if ((user_string.contains("slash") || user_string.contains("Slash"))
        && Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
        QStringList tl_list;
        tl_list << "slash";
        if (!Config.BanPackages.contains("maneuvering"))
            tl_list << "thunder_slash" << "fire_slash";
        if (tl_list.isEmpty()) return NULL;
        tl = room->askForChoice(source, skill_name + "_slash", tl_list.join("+"));
    }

    room->addPlayerMark(source, "&" + skill_name + "_lun");

    LogMessage log;
    log.from = source;
    log.type = "#UseCard";
    log.card_str = toString();
    room->sendLog(log);

    room->broadcastSkillInvoke(skill_name);

    CardMoveReason reason(CardMoveReason::S_REASON_THROW, source->objectName(), QString(), skill_name, QString());
    QList<CardsMoveStruct> moves;
    foreach (int id, subcards) {
        CardsMoveStruct move(id, NULL, Player::DiscardPile, reason);
        moves.append(move);
    }
    room->moveCardsAtomic(moves, true);

    source->drawCards(1, skill_name);

    bool same = true;
    const Card *first = Sanguosha->getCard(subcards.first());
    foreach (int id, subcards) {
        const Card *card = Sanguosha->getCard(id);
        if (!card->sameColorWith(first)) {
            same = false;
            break;
        }
    }

    if (!same) return NULL;

    Card *use_card = Sanguosha->cloneCard(tl);
    use_card->setSkillName("_" + skill_name);
	use_card->deleteLater();
    return use_card;
}

const Card *JinzhiCard::validateInResponse(ServerPlayer *source) const
{
    Room *room = source->getRoom();
    QString tl;
    if (user_string == "peach+analeptic") {
        QStringList tl_list;
        tl_list << "peach";
        if (!Config.BanPackages.contains("maneuvering"))
            tl_list << "analeptic";
        if (tl_list.isEmpty()) return NULL;
        tl = room->askForChoice(source, skill_name + "_saveself", tl_list.join("+"));
    } else if (user_string == "slash") {
        QStringList tl_list;
        tl_list << "slash";
        if (!Config.BanPackages.contains("maneuvering"))
            tl_list << "thunder_slash" << "fire_slash";
        if (tl_list.isEmpty()) return NULL;
        tl = room->askForChoice(source, skill_name + "_slash", tl_list.join("+"));
    } else
        tl = user_string;

    room->addPlayerMark(source, "&" + skill_name + "_lun");

    LogMessage log;
    log.from = source;
    log.type = "#UseCard";
    log.card_str = toString();
    room->sendLog(log);

    room->broadcastSkillInvoke(skill_name);

    CardMoveReason reason(CardMoveReason::S_REASON_THROW, source->objectName(), QString(), "jinzhi", QString());
    QList<CardsMoveStruct> moves;
    foreach (int id, subcards) {
        CardsMoveStruct move(id, NULL, Player::DiscardPile, reason);
        moves.append(move);
    }
    room->moveCardsAtomic(moves, true);

    source->drawCards(1, skill_name);

    bool same = true;
    const Card *first = Sanguosha->getCard(subcards.first());
    foreach (int id, subcards) {
        const Card *card = Sanguosha->getCard(id);
        if (!card->sameColorWith(first)) {
            same = false;
            break;
        }
    }

    if (!same) return NULL;

    Card *use_card = Sanguosha->cloneCard(tl);
    use_card->setSkillName("_" + skill_name);
	use_card->deleteLater();
    return use_card;
}

class Jinzhi : public ViewAsSkill
{
public:
    Jinzhi(const QString &skill_name) : ViewAsSkill(skill_name), skill_name(skill_name)
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->canDiscard(player, "he");
    }

    bool isEnabledAtResponse(const Player *player, const QString &pattern) const
    {
        if (pattern == "peach" && player->getMark("Global_PreventPeach") > 0) return false;

        bool basic = false;
        QStringList patterns = pattern.split("+");
        foreach (QString name, patterns) {
            name = name.toLower();
            Card *card = Sanguosha->cloneCard(name);
            if (!card) continue;
            card->deleteLater();
            if (card->isKindOf("BasicCard")) {
                basic = true;
                break;
            }
        }
        if (!basic) {
            patterns = pattern.split(",");
            foreach (QString name, patterns) {
                name = name.toLower();
                Card *card = Sanguosha->cloneCard(name);
                if (!card) continue;
                card->deleteLater();
                if (card->isKindOf("BasicCard")) {
                    basic = true;
                    break;
                }
            }
        }
        if (!basic) return false;
        return player->canDiscard(player, "he");
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        int mark = Self->getMark("&" + skill_name + "_lun") + 1;
        if (!Self->isJilei(to_select) && selected.length() < mark) {
            if (skill_name == "jinzhi")
                return true;
            else if (skill_name == "secondjinzhi") {
                if (selected.isEmpty())
                    return true;
                else {
                    return to_select->sameColorWith(selected.first());
                }
            }
        }
        return false;
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        int mark = Self->getMark("&" + skill_name + "_lun") + 1;
        if (cards.length() != mark) return NULL;

        SkillCard *card = NULL;
        if (skill_name == "jinzhi")
            card = new JinzhiCard;
        else if (skill_name == "secondjinzhi")
            card = new SecondJinzhiCard;
        if (!card) return NULL;

        card->addSubcards(cards);

        if (Sanguosha->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE ||
                Sanguosha->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE) {
            card->setUserString(Sanguosha->getCurrentCardUsePattern());

            return card;
        }

        const Card *c = Self->tag.value(skill_name).value<const Card *>();
        if (c && c->isAvailable(Self)) {
            card->setUserString(c->objectName());
            return card;
        } else
            return NULL;
        return NULL;
    }

    QDialog *getDialog() const
    {
        return GuhuoDialog::getInstance(skill_name, true, false);
    }

private:
    QString skill_name;
};

SecondJinzhiCard::SecondJinzhiCard() : JinzhiCard("secondjinzhi")
{
    handling_method = Card::MethodDiscard;
}

class Zhuangshu : public PhaseChangeSkill
{
public:
    Zhuangshu() : PhaseChangeSkill("zhuangshu")
    {
        waked_skills = "_qiongshu,_xishu,_jinshu";
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->getPhase() == Player::RoundStart;
    }

    int getBaoshu(Room *room, const QString &baoshu) const
    {
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            QList<int> ids = p->getEquipsId() + p->getJudgingAreaID();
            foreach (int id, ids) {
                const Card *card = Sanguosha->getEngineCard(id);
                if (card->objectName() == baoshu)
                    return id;
            }
        }
        return -1;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->isDead() || !p->hasSkill(this) || !p->canDiscard(p, "h")) continue;
            const Card *card = room->askForCard(p, "..", "@zhuangshu-discard:" + player->objectName(), QVariant::fromValue(player), objectName());
            if (!card) continue;
            room->broadcastSkillInvoke(this);

            if (player->isDead() || !player->hasTreasureArea() || player->getTreasure()) continue;

            QString baoshu = "_qiongshu";
            if (card->isKindOf("TrickCard"))
                baoshu = "_xishu";
            else if (card->isKindOf("EquipCard"))
                baoshu = "_jinshu";

            int id = getBaoshu(room, baoshu);
            if (id >= 0) {
                const Card *card = Sanguosha->getCard(id);
                CardMoveReason reason(CardMoveReason::S_REASON_TRANSFER, p->objectName(), "zhuangshu", QString());
                room->moveCardTo(card, player, Player::PlaceEquip, reason, true);
            } else {
                id = player->getDerivativeCard(baoshu, Player::PlaceEquip);
                if (id > 0 && room->getCardOwner(id) == player && room->getCardPlace(id) == Player::PlaceEquip) {
                    LogMessage log;
                    log.type = "#ZhuangshuEquip";
                    log.from = p;
                    log.to << player;
                    log.arg = baoshu;
                    room->sendLog(log);
                }
            }
        }
        return false;
    }
};

class ZhuangshuStart : public GameStartSkill
{
public:
    ZhuangshuStart() : GameStartSkill("#zhuangshu")
    {
    }

    void onGameStart(ServerPlayer *player) const
    {
        if (!player->hasSkill("zhuangshu")) return;
        if (!player->hasTreasureArea() || player->getTreasure()) return;

        QList<int> baoshus;
        QStringList baoshu_names;
        baoshu_names << "_qiongshu" << "_xishu" << "_jinshu";
        foreach (QString baoshu, baoshu_names) {
            int id = player->getDerivativeCard(baoshu, Player::PlaceTable);
            if (id > -1)
                baoshus << id;
        }
        if (baoshus.isEmpty()) return;

        if (!player->askForSkillInvoke("zhuangshu")) return;
        Room *room = player->getRoom();
        room->broadcastSkillInvoke("zhuangshu");

        room->fillAG(baoshus, player);
        int id = room->askForAG(player, baoshus, false, "zhuangshu");
        room->clearAG(player);

        CardMoveReason reason(CardMoveReason::S_REASON_EXCLUSIVE, "zhuangshu");
        CardsMoveStruct move(id, NULL, player, Player::PlaceTable, Player::PlaceEquip, reason);
        room->moveCardsAtomic(move, true);
        if (room->getCardOwner(id) == player && room->getCardPlace(id) == Player::PlaceEquip) {
            LogMessage log;
            log.type = "#ZhuangshuEquip";
            log.from = player;
            log.to << player;
            log.arg = Sanguosha->getCard(id)->objectName();
            room->sendLog(log);
        }
        return;
    }
};

class ChuitiVS : public OneCardViewAsSkill
{
public:
    ChuitiVS() : OneCardViewAsSkill("chuiti")
    {
        response_pattern = "@@chuiti";
        expand_pile = "#chuiti";
    }

    bool viewFilter(const Card *to_select) const
    {
        return Self->getPile("#chuiti").contains(to_select->getEffectiveId());
    }

    const Card *viewAs(const Card *originalCard) const
    {
        return originalCard;
    }
};

class Chuiti : public TriggerSkill
{
public:
    Chuiti() : TriggerSkill("chuiti")
    {
        events << CardsMoveOneTime;
        view_as_skill = new ChuitiVS;
    }

    bool hasBaoshu(Player *player) const
    {
        QStringList baoshu_names;
        baoshu_names << "_qiongshu" << "_xishu" << "_jinshu";
        foreach (const Card *card, player->getEquips()) {
            if (baoshu_names.contains(card->objectName()))
                return true;
        }
        return false;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!room->hasCurrent() || player->getMark("chuiti-Clear") > 0) return false;
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (move.to_place != Player::DiscardPile || !move.from) return false;

        if (move.from != player && !hasBaoshu(move.from)) return false;

        if (!move.from_places.contains(Player::PlaceHand) && !move.from_places.contains(Player::PlaceEquip)) return false;
        if ((move.reason.m_reason & CardMoveReason::S_MASK_BASIC_REASON) == CardMoveReason::S_REASON_DISCARD) {
            QList<int> ids;
            for (int i = 0; i < move.card_ids.length(); i++) {
                if (move.from_places.at(i) == Player::PlaceHand || move.from_places.at(i) == Player::PlaceEquip) {
                    int id = move.card_ids.at(i);
                    if (room->getCardPlace(id) == Player::DiscardPile) {
                        const Card *card = Sanguosha->getCard(id);
                        if (player->canUse(card))
                            ids << id;
                    }
                }
            }
            if (ids.isEmpty()) return false;

            room->notifyMoveToPile(player, ids, objectName(), Player::DiscardPile, true);

            try {
                room->askForUseCard(player, "@@chuiti", "@chuiti", -1, Card::MethodUse, true, NULL, NULL, "chuiti_use_card");
            }
            catch (TriggerEvent triggerEvent) {
                if (triggerEvent == TurnBroken || triggerEvent == StageChange)
                    room->notifyMoveToPile(player, ids, objectName(), Player::DiscardPile, false);
                throw triggerEvent;
            }

            room->notifyMoveToPile(player, ids, objectName(), Player::DiscardPile, false);
        }
        return false;
    }
};

class ChuitiLog : public TriggerSkill
{
public:
    ChuitiLog() : TriggerSkill("#chuiti-log")
    {
        events << ChoiceMade;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        if (data.isNull() || !data.canConvert<CardUseStruct>()) return false;
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.from || !use.card || !use.card->hasFlag("chuiti_use_card")) return false;
        //room->setCardFlag(use.card, "-chuiti_use_card");

        LogMessage log;
        log.type = "#InvokeSkill";
        log.from = use.from;
        log.arg = "chuiti";
        room->sendLog(log);
        room->notifySkillInvoked(use.from, "chuiti");
        room->broadcastSkillInvoke("chuiti");

        if (room->hasCurrent())
            room->addPlayerMark(use.from, "chuiti-Clear");
        return false;
    }
};

class OLWuniang : public TriggerSkill
{
public:
    OLWuniang() : TriggerSkill("olwuniang")
    {
        events << CardFinished;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->getMark("olwuniang-Clear") > 0 || !player->hasFlag("CurrentPlayer")) return false;
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("Slash") || use.to.length() != 1) return false;
        ServerPlayer *to = use.to.first();
        if (to->isDead() || !to->canSlash(player, false) || !player->askForSkillInvoke(this, to)) return false;
        room->addPlayerMark(player, "olwuniang-Clear");
        room->broadcastSkillInvoke(objectName());
        room->askForUseSlashTo(to, player, "@olwuniang-slash:" + player->objectName(), false);
        if (player->isDead()) return false;
        player->drawCards(1, objectName());
        room->addSlashCishu(player, 1);
        return false;
    }
};

class OLXushen : public TriggerSkill
{
public:
    OLXushen() : TriggerSkill("olxushen")
    {
        events << Dying;
        frequency = Limited;
        limit_mark = "@olxushenMark";
        waked_skills = "olzhennan";
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DyingStruct dying = data.value<DyingStruct>();
        if (player != dying.who || player->getMark("@olxushenMark") <= 0) return false;
        if (!player->askForSkillInvoke(this)) return false;
        room->broadcastSkillInvoke(objectName());
        room->doSuperLightbox(player, "olxushen");
        room->removePlayerMark(player, "@olxushenMark");
        room->recover(player, RecoverStruct(player, NULL, qMin(1 - player->getHp(), player->getMaxHp() - player->getHp()), "olxushen"));
        if (player->isDead()) return false;
        room->acquireSkill(player, "olzhennan");
        if (player->isDead()) return false;
        bool guansuo = false;
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->getGeneralName().contains("guansuo") || p->getGeneral2Name().contains("guansuo")) {
                guansuo = true;
                break;
            }
        }
        if (guansuo) return false;
        QList<ServerPlayer *> males;
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            if (p->isMale())
                males << p;
        }
        if (males.isEmpty()) return false;
        ServerPlayer *target = room->askForPlayerChosen(player, males, objectName(), "@olxushen-invoke", true);
        if (!target) return false;
        room->doAnimate(1, player->objectName(), target->objectName());
        if (target->askForSkillInvoke("tenyearxushenChange", "guansuo"))
            room->changeHero(target, "ol_guansuo", false, false);
        return false;
    }
};

class Shajue : public TriggerSkill
{
public:
    Shajue() : TriggerSkill("shajue")
    {
        events << Dying;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DyingStruct dying = data.value<DyingStruct>();
        if (dying.who == player || dying.who->getHp() >= 0) return false;
        room->sendCompulsoryTriggerLog(player, objectName(), true, true);
        player->gainMark("&brutal");
        if (!dying.damage || !dying.damage->card) return false;
        if (dying.damage->card->isKindOf("SkillCard") || !room->CardInTable(dying.damage->card)) return false;
        room->obtainCard(player, dying.damage->card);
        return false;
    }
};

XionghuoCard::XionghuoCard()
{
}

bool XionghuoCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && to_select->getMark("&brutal") <= 0 && to_select != Self;
}

void XionghuoCard::onEffect(CardEffectStruct &effect) const
{
    if (effect.from->getMark("&brutal") < 0) return;
    effect.from->loseMark("&brutal");
    effect.to->gainMark("&brutal");
}

class XionghuoViewAsSkill : public ZeroCardViewAsSkill
{
public:
    XionghuoViewAsSkill() : ZeroCardViewAsSkill("xionghuo")
    {
    }

    const Card *viewAs() const
    {
        return new XionghuoCard;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getMark("&brutal") > 0;
    }
};

class Xionghuo : public TriggerSkill
{
public:
    Xionghuo() : TriggerSkill("xionghuo")
    {
        events << DamageCaused << EventPhaseStart;
        view_as_skill = new XionghuoViewAsSkill;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == EventPhaseStart) {
            if (player->getPhase() != Player::Play) return false;
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (p->hasSkill(objectName()) && player->isAlive() && player->getMark("&brutal") > 0) {
                    room->sendCompulsoryTriggerLog(p, "xionghuo", true, true);
                    player->loseAllMarks("&brutal");
                    int i = qrand() % 3;
                    LogMessage log;
                    log.type = "#XionghuoEffect";
                    log.from = player;
                    log.arg = "xionghuo";
                    if (i == 0) {
                        log.arg2 = "xionghuo_choice0";
                        room->sendLog(log);
                        room->damage(DamageStruct(objectName(), p, player, 1, DamageStruct::Fire));
                        if (player->isAlive()) {
                            room->setPlayerMark(player, "xionghuo_from-Clear", 1);
                            room->setPlayerMark(p, "xionghuo_to-Clear", 1);
                        }
                    } else if (i == 1) {
                        log.arg2 = "xionghuo_choice1";
                        room->sendLog(log);
                        room->loseHp(HpLostStruct(player, 1, objectName(), p));
                        if (player->isAlive())
                            room->addMaxCards(player, -1);
                    } else {
                        log.arg2 = "xionghuo_choice2";
                        room->sendLog(log);
                        DummyCard *dummy = new DummyCard;
                        if (player->hasEquip()) {
                            int i = qrand() % player->getEquips().length();
                            dummy->addSubcard(player->getEquips().at(i));
                        }
                        if (!player->isKongcheng())
                            dummy->addSubcard(player->getRandomHandCardId());
                        if (dummy->subcardsLength() > 0)
                            room->obtainCard(p, dummy, false);
                        delete dummy;
                    }
                }
            }
        } else {
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.from->hasSkill(objectName()) || damage.from == damage.to || damage.to->getMark("&brutal") <= 0) return false;
            LogMessage log;
            log.type = "#XionghuoDamage";
            log.from = damage.from;
            log.to << damage.to;
            log.arg = "xionghuo";
            log.arg2 = QString::number(++damage.damage);
            room->sendLog(log);
            data = QVariant::fromValue(damage);
        }
        return false;
    }
};

class XionghuoMark : public GameStartSkill
{
public:
    XionghuoMark() : GameStartSkill("#xionghuomark")
    {
    }

    void onGameStart(ServerPlayer *player) const
    {
        Room *room = player->getRoom();
        room->sendCompulsoryTriggerLog(player, "xionghuo", true, true);
        player->gainMark("&brutal", 3);
    }
};

class XionghuoPro : public ProhibitSkill
{
public:
    XionghuoPro() : ProhibitSkill("#xionghuopro")
    {
    }

    bool isProhibited(const Player *from, const Player *to, const Card *card, const QList<const Player *> &) const
    {
        return card->isKindOf("Slash") && from->getMark("xionghuo_from-Clear") > 0 && to->getMark("xionghuo_to-Clear") > 0;
    }
};

class Falu : public TriggerSkill
{
public:
    Falu() : TriggerSkill("falu")
    {
        events << GameStart << CardsMoveOneTime;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == GameStart) {
            bool send = false;
            if (player->getMark("@flziwei") <= 0) {
                if (!send) {
                    send = true;
                    room->sendCompulsoryTriggerLog(player, objectName(), true, true);
                }
                player->gainMark("@flziwei");
            }
            if (player->getMark("@flhoutu") <= 0) {
                if (!send) {
                    send = true;
                    room->sendCompulsoryTriggerLog(player, objectName(), true, true);
                }
                player->gainMark("@flhoutu");
            }
            if (player->getMark("@flyuqing") <= 0) {
                if (!send) {
                    send = true;
                    room->sendCompulsoryTriggerLog(player, objectName(), true, true);
                }
                player->gainMark("@flyuqing");
            }
            if (player->getMark("@flgouchen") <= 0) {
                if (!send) {
                    send = true;
                    room->sendCompulsoryTriggerLog(player, objectName(), true, true);
                }
                player->gainMark("@flgouchen");
            }
        } else {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.from && move.from == player && move.to_place == Player::DiscardPile &&
            (move.reason.m_reason & CardMoveReason::S_MASK_BASIC_REASON) == CardMoveReason::S_REASON_DISCARD &&
                    (move.from_places.contains(Player::PlaceHand) || move.from_places.contains(Player::PlaceEquip))) {
                bool send = false;
                for (int i = 0; i < move.card_ids.length(); i++) {
                    if (move.from_places.at(i) == Player::PlaceHand || move.from_places.at(i) == Player::PlaceEquip) {
                        const Card *c = Sanguosha->getCard(move.card_ids.at(i));
                        if (c->getSuit() == Card::Spade) {
                            if (player->getMark("@flziwei") <= 0) {
                                if (!send) {
                                    send = true;
                                    room->sendCompulsoryTriggerLog(player, objectName(), true, true);
                                }
                                player->gainMark("@flziwei");
                            }
                        } else if (c->getSuit() == Card::Club) {
                            if (player->getMark("@flhoutu") <= 0) {
                                if (!send) {
                                    send = true;
                                    room->sendCompulsoryTriggerLog(player, objectName(), true, true);
                                }
                                player->gainMark("@flhoutu");
                            }
                        } else if (c->getSuit() == Card::Heart) {
                            if (player->getMark("@flyuqing") <= 0) {
                                if (!send) {
                                    send = true;
                                    room->sendCompulsoryTriggerLog(player, objectName(), true, true);
                                }
                                player->gainMark("@flyuqing");
                            }
                        } else if (c->getSuit() == Card::Diamond) {
                            if (player->getMark("@flgouchen") <= 0) {
                                if (!send) {
                                    send = true;
                                    room->sendCompulsoryTriggerLog(player, objectName(), true, true);
                                }
                                player->gainMark("@flgouchen");
                            }
                        }
                    }
                }
            }
        }
        return false;
    }
};

class ZhenyiVS : public OneCardViewAsSkill
{
public:
    ZhenyiVS() : OneCardViewAsSkill("zhenyi")
    {
        filter_pattern = ".|.|.|hand";
        response_or_use = true;
    }

    bool isEnabledAtPlay(const Player *) const
    {
        return false;
    }

    bool isEnabledAtResponse(const Player *player, const QString &pattern) const
    {
        return pattern == "peach+analeptic" && !player->hasFlag("Global_PreventPeach") && player->getMark("@flhoutu") > 0;
    }

    const Card *viewAs(const Card *originalCard) const
    {
        Peach *peach = new Peach(originalCard->getSuit(), originalCard->getNumber());
        peach->addSubcard(originalCard->getId());
        peach->setSkillName(objectName());
        return peach;
    }
};

class Zhenyi : public TriggerSkill
{
public:
    Zhenyi() : TriggerSkill("zhenyi")
    {
        events << AskForRetrial << DamageCaused << Damaged << PreCardUsed;
        view_as_skill = new ZhenyiVS;
    }

    int getPriority(TriggerEvent triggerEvent) const
    {
        if (triggerEvent == PreCardUsed)
            return 5;
        return TriggerSkill::getPriority(triggerEvent);
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == DamageCaused) {
            if (player->getMark("@flyuqing") > 0) {
                player->tag["flyuqing"] = data;
                DamageStruct damage = data.value<DamageStruct>();
                bool invoke = player->askForSkillInvoke(this, QString("flyuqing:%1").arg(damage.to->objectName()));
                player->tag.remove("flyuqing");
                if (!invoke) return false;
                room->broadcastSkillInvoke(objectName());
                player->loseMark("@flyuqing");
                JudgeStruct judge;
                judge.pattern = ".|black";
                judge.who = player;
                judge.reason = objectName();
                judge.good = true;
                room->judge(judge);
                if (judge.isGood()) {
                    ++damage.damage;
                    data = QVariant::fromValue(damage);
                }
            }
        } else if (event == AskForRetrial) {
            JudgeStruct *judge = data.value<JudgeStruct *>();
            if (player->getMark("@flziwei") > 0) {
                player->tag["flziwei"] = data;
                bool invoke = player->askForSkillInvoke(this, QString("flziwei:%1").arg(judge->who->objectName()));
                player->tag.remove("flziwei");
                if (!invoke) return false;
                room->broadcastSkillInvoke(objectName());
                player->loseMark("@flziwei");
                QString choice = room->askForChoice(player, objectName(), "spade+heart", data);

                WrappedCard *new_card = Sanguosha->getWrappedCard(judge->card->getId());
                new_card->setSkillName("zhenyi");
                new_card->setNumber(5);
                new_card->setModified(true);
                new_card->deleteLater();

                if (choice == "spade")
                    new_card->setSuit(Card::Spade);
                else
                    new_card->setSuit(Card::Heart);

                LogMessage log;
                log.type = "#ZhenyiRetrial";
                log.from = player;
                log.to << judge->who;
                log.arg2 = QString::number(5);
                log.arg = new_card->getSuitString();
                room->sendLog(log);
                room->broadcastUpdateCard(room->getAllPlayers(true), judge->card->getId(), new_card);
                judge->updateResult();
            }
        } else if (event == PreCardUsed) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->getSkillName() != objectName()) return false;
            player->loseMark("@flhoutu");
        } else {
            DamageStruct damage = data.value<DamageStruct>();
            if (damage.nature == DamageStruct::Normal) return false;
            if (player->getMark("@flgouchen") <= 0 || !player->askForSkillInvoke(this, QString("flgouchen"))) return false;
            room->broadcastSkillInvoke(objectName());
            player->loseMark("@flgouchen");

            QList<int> basic, equip, trick;
            foreach (int id, room->getDrawPile()) {
                const Card *c = Sanguosha->getCard(id);
                if (c->isKindOf("BasicCard"))
                    basic << id;
                else if (c->isKindOf("EquipCard"))
                    equip << id;
                else if (c->isKindOf("TrickCard"))
                    trick << id;
            }

            DummyCard *dummy = new DummyCard;
            if (!basic.isEmpty())
                dummy->addSubcard(basic.at(qrand() % basic.length()));
            if (!equip.isEmpty())
                dummy->addSubcard(equip.at(qrand() % equip.length()));
            if (!trick.isEmpty())
                dummy->addSubcard(trick.at(qrand() % trick.length()));

            if (dummy->subcardsLength() > 0)
                room->obtainCard(player, dummy, false);
            delete dummy;
        }
        return false;
    }
};

class Dianhua : public PhaseChangeSkill
{
public:
    Dianhua() : PhaseChangeSkill("dianhua")
    {
        frequency = Frequent;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Start && player->getPhase() != Player::Finish) return false;
        int x = 0;
        if (player->getMark("@flziwei") > 0)
            x++;
        if (player->getMark("@flhoutu") > 0)
            x++;
        if (player->getMark("@flyuqing") > 0)
            x++;
        if (player->getMark("@flgouchen") > 0)
            x++;
        if (x == 0) return false;
        if (!player->askForSkillInvoke(this)) return false;
        room->broadcastSkillInvoke(objectName());
        room->askForGuanxing(player, room->getNCards(x, false), Room::GuanxingUpOnly);
        return false;
    }
};

OLZhennanCard::OLZhennanCard()
{
    will_throw = false;
    mute = true;
    handling_method = Card::MethodUse;
}

bool OLZhennanCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    SavageAssault *sa = new SavageAssault(Card::SuitToBeDecided, -1);
    sa->addSubcards(subcards);
    sa->setSkillName("olzhennan");
    sa->deleteLater();

    if (subcardsLength() >= Self->getAliveSiblings().length())
        return !Self->isLocked(sa, true);

    return !Self->isLocked(sa) && targets.length() < subcardsLength() && sa->targetFilter(targets, to_select, Self);
}

bool OLZhennanCard::targetsFeasible(const QList<const Player *> &targets, const Player *Self) const
{
    if (subcardsLength() >= Self->getAliveSiblings().length())
        return true;
    return !targets.isEmpty();
}

void OLZhennanCard::onUse(Room *room, CardUseStruct &card_use) const
{
    room->addPlayerMark(card_use.from, "olzhennan-PlayClear");

    SavageAssault *sa = new SavageAssault(Card::SuitToBeDecided, -1);
    sa->addSubcards(subcards);
    sa->setSkillName("olzhennan");
    sa->deleteLater();

    if (card_use.from->isLocked(sa)) return;

    foreach (ServerPlayer *p, card_use.to)
        room->addPlayerMark(p, "olzhennan_target-PlayClear");
    room->useCard(CardUseStruct(sa, card_use.from, card_use.to), true);
}

class OLZhennanVS : public ViewAsSkill
{
public:
    OLZhennanVS() : ViewAsSkill("olzhennan")
    {
        response_or_use = true;
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        if (to_select->isEquipped() || selected.length() >= Self->getAliveSiblings().length()) return false;
        SavageAssault *sa = new SavageAssault(Card::SuitToBeDecided, -1);
        sa->addSubcards(selected);
        sa->addSubcard(to_select);
        sa->setSkillName("olzhennan");
        sa->deleteLater();
        return !Self->isLocked(sa);
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (cards.isEmpty() || cards.length() > Self->getAliveSiblings().length()) return NULL;
        OLZhennanCard *zhennan = new OLZhennanCard;
        zhennan->addSubcards(cards);
        return zhennan;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getMark("olzhennan-PlayClear") <= 0;
    }
};

class OLZhennan : public TriggerSkill
{
public:
    OLZhennan() : TriggerSkill("olzhennan")
    {
        events << PreCardUsed;
        view_as_skill = new OLZhennanVS;
    }

    int getPriority(TriggerEvent) const
    {
        return 7;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("SavageAssault") || use.card->getSkillName() != objectName()) return false;
        QList<ServerPlayer *> targets;
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            if (p->getMark("olzhennan_target-PlayClear") > 0) {
                room->setPlayerMark(p, "olzhennan_target-PlayClear", 0);
                targets << p;
            }
        }
        if (targets.isEmpty()) return false;
        room->sortByActionOrder(targets);
        use.to = targets;
        data = QVariant::fromValue(use);
        return false;
    }
};

class OLZhennanWuxiao : public TriggerSkill
{
public:
    OLZhennanWuxiao() : TriggerSkill("#olzhennan-wuxiao")
    {
        events << CardEffected;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        CardEffectStruct effect = data.value<CardEffectStruct>();
        if (effect.to->hasSkill("olzhennan") && effect.card->isKindOf("SavageAssault")) {
            LogMessage log;
            log.type = "#OLZhennanWuxiao";
            log.from = effect.to;
            log.arg = effect.card->objectName();
            log.arg2 = "olzhennan";
            room->sendLog(log);
            room->notifySkillInvoked(effect.to, "olzhennan");
            room->broadcastSkillInvoke("olzhennan");
            return true;
        }
        return false;
    }
};


OLPackage::OLPackage()
    : Package("OL")
{
    General *sunru = new General(this, "sunru", "wu", 3, false);
    sunru->addSkill(new Qingyi);
    sunru->addSkill(new SlashNoDistanceLimitSkill("qingyi"));
    sunru->addSkill(new Shixin);
    related_skills.insertMulti("qingyi", "#qingyi-slash-ndl");


    General *lifeng = new General(this, "lifeng", "shu", 3);
    lifeng->addSkill(new Tunchu);
    lifeng->addSkill(new TunchuEffect);
    lifeng->addSkill(new TunchuLimit);
    lifeng->addSkill(new Shuliang);
    related_skills.insertMulti("tunchu", "#tunchu-effect");
    related_skills.insertMulti("tunchu", "#tunchu-limit");

    General *zhuling = new General(this, "zhuling", "wei");
    zhuling->addSkill(new Zhanyi);
    zhuling->addSkill(new ZhanyiDiscard2);
    zhuling->addSkill(new ZhanyiNoDistanceLimit);
    zhuling->addSkill(new ZhanyiRemove);
    related_skills.insertMulti("zhanyi", "#zhanyi-basic");
    related_skills.insertMulti("zhanyi", "#zhanyi-equip");
    related_skills.insertMulti("zhanyi", "#zhanyi-trick");

    General *ol_fazheng = new General(this, "ol_fazheng", "shu", 3, true);
    ol_fazheng->addSkill("enyuan");
    ol_fazheng->addSkill("xuanhuo");

    General *olmasu = new General(this, "olmasu", "shu", 3);
    olmasu->addSkill(new Sanyao);
    olmasu->addSkill(new Zhiman);

    General *ol_xushu = new General(this, "ol_xushu", "shu", 3, true);
    ol_xushu->addSkill("wuyan");
    ol_xushu->addSkill("jujian");

    General *ol_guanxingzhangbao = new General(this, "ol_guanxingzhangbao", "shu", 4, true);
    ol_guanxingzhangbao->addSkill("fuhun");

    General *ol_madai = new General(this, "ol_madai", "shu");
    ol_madai->addSkill("mashu");
    ol_madai->addSkill(new OlQianxi);
    ol_madai->addSkill(new OlQianxiClear);
    related_skills.insertMulti("olqianxi", "#olqianxi-clear");

    General *ol_wangyi = new General(this, "ol_wangyi", "wei", 3, false);
    ol_wangyi->addSkill("zhenlie");
    ol_wangyi->addSkill(new OlMiji);

    General *ol_yujin = new General(this, "ol_yujin", "wei");
    ol_yujin->addSkill(new Jieyue);


    General *ol_xiaohu = new General(this, "ol_sunluyu", "wu", 3, false);
    ol_xiaohu->addSkill(new OlMeibu);
    ol_xiaohu->addSkill(new OlMumu);

    General *ol_xusheng = new General(this, "ol_xusheng", "wu");
    ol_xusheng->addSkill(new OlPojun);
    ol_xusheng->addSkill(new FakeMoveSkill("olpojun"));
    related_skills.insertMulti("olpojun", "#olpojun-fake-move");

    General *ol_x1aohu = new General(this, "ol_sun1uyu", "wu", 3, false);
    ol_x1aohu->addSkill(new OlMeibu2);
    ol_x1aohu->addSkill(new OlMumu2);
    ol_x1aohu->addRelateSkill("olzhixi");


    /*General *olliubei = new General(this, "ol_liubei$", "shu");
    olliubei->addSkill(new OlRende);
    olliubei->addSkill("jijiang");*/

    General *ol_xiahd = new General(this, "ol_xiahoudun", "wei");
    ol_xiahd->addSkill("ganglie");
    ol_xiahd->addSkill(new OlQingjian);

    General *bulianshi = new General(this, "ol_bulianshi", "wu", 3, false);
    bulianshi->addSkill(new OlAnxu);
    bulianshi->addSkill("zhuiyi");

    General *yuanshu = new General(this, "ol_yuanshu", "qun");
    yuanshu->addSkill(new OlYongsi);
    yuanshu->addSkill(new OlJixi);
    yuanshu->addSkill(new OlJixiRecord);
    related_skills.insertMulti("oljixi", "#oljixi");

    General *ol_caozhi = new General(this, "ol_caozhi", "wei", 3);
    ol_caozhi->addSkill(new OLLuoying);
    ol_caozhi->addSkill("jiushi");

    addMetaObject<QingyiCard>();
    addMetaObject<SanyaoCard>();
    addMetaObject<JieyueCard>();
    addMetaObject<ShuliangCard>();
    addMetaObject<ZhanyiCard>();
    addMetaObject<OlMumuCard>();
    addMetaObject<ZhanyiViewAsBasicCard>();
    addMetaObject<OlMumu2Card>();
    addMetaObject<OlRendeCard>();
    addMetaObject<OlQingjianCard>();
    addMetaObject<OlAnxuCard>();

    skills << new MeibuFilter("olmeibu") << new MeibuFilter("olzhixi") << new OlZhixi;
	
}

ADD_PACKAGE(OL)

OLQifuPackage::OLQifuPackage()
    : Package("OLQifu")
{

    General *ol_guansuo = new General(this, "ol_guansuo*qifu", "shu", 4);
    ol_guansuo->addSkill("xiefang");
    ol_guansuo->addSkill(new OLZhengnan);

    General *ol_baosanniang = new General(this, "ol_baosanniang*qifu", "shu", 4, false);
    ol_baosanniang->addSkill(new OLWuniang);
    ol_baosanniang->addSkill(new OLXushen);
    ol_baosanniang->addRelateSkill("olzhennan");
	skills << new OLZhennan << new OLZhennanWuxiao;
    related_skills.insertMulti("olzhennan", "#olzhennan-wuxiao");
    addMetaObject<OLZhennanCard>();

    General *caoying = new General(this, "caoying*qifu", "wei", 4, false);
    caoying->addSkill(new Lingren);
    caoying->addSkill(new LingrenEffect);
    caoying->addSkill(new Fujian);
    related_skills.insertMulti("lingren", "#lingreneffect");

    General *ol_caochun = new General(this, "ol_caochun*qifu", "wei", 4);
    ol_caochun->addSkill("olshanjia");

    General *xurong = new General(this, "xurong*qifu", "qun", 4);
    xurong->addSkill(new Shajue);
    xurong->addSkill(new Xionghuo);
    xurong->addSkill(new XionghuoMark);
    xurong->addSkill(new XionghuoPro);
    related_skills.insertMulti("xionghuo", "#xionghuomark");
    related_skills.insertMulti("xionghuo", "#xionghuopro");
    addMetaObject<XionghuoCard>();

    General *zhangqiying = new General(this, "zhangqiying*qifu", "qun", 3, false);
    zhangqiying->addSkill(new Falu);
    zhangqiying->addSkill(new Zhenyi);
    zhangqiying->addSkill(new Dianhua);

    General *yuantanyuanshang = new General(this, "yuantanyuanshang*qifu", "qun", 4);
    yuantanyuanshang->addSkill(new Neifa);
    addMetaObject<NeifaCard>();

    General *caoshuang = new General(this, "caoshuang*qifu", "wei", 4);
    caoshuang->addSkill(new Tuogu);
    caoshuang->addSkill(new Shanzhuan);

    General *second_caoshuang = new General(this, "second_caoshuang*qifu", "wei", 4);
    second_caoshuang->addSkill(new SecondTuogu);
    second_caoshuang->addSkill("shanzhuan");

    General *wolongfengchu = new General(this, "wolongfengchu*qifu", "shu", 4);
    wolongfengchu->addSkill(new Youlong);
    wolongfengchu->addSkill(new Luanfeng);
    addMetaObject<YoulongCard>();

    General *panshu = new General(this, "panshu*qifu", "wu", 3, false);
    panshu->addSkill(new Weiyi);
    panshu->addSkill(new Jinzhi("jinzhi"));

    General *second_panshu = new General(this, "second_panshu*qifu", "wu", 3, false);
    second_panshu->addSkill("weiyi");
    second_panshu->addSkill(new Jinzhi("secondjinzhi"));

    General *fengfangnv = new General(this, "fengfangnv*qifu", "qun", 3, false);
    fengfangnv->addSkill(new Zhuangshu);
    fengfangnv->addSkill(new ZhuangshuStart);
    fengfangnv->addSkill(new Chuiti);
    fengfangnv->addSkill(new ChuitiLog);
    fengfangnv->addRelateSkill("_qiongshu");
    fengfangnv->addRelateSkill("_xishu");
    fengfangnv->addRelateSkill("_jinshu");
    related_skills.insertMulti("zhuangshu", "#zhuangshu");
    related_skills.insertMulti("chuiti", "#chuiti-log");


}
ADD_PACKAGE(OLQifu)






class Danji : public PhaseChangeSkill
{
public:
    Danji() : PhaseChangeSkill("danji")
    { // What a silly skill!
        frequency = Wake;
    }

    bool canWake(TriggerEvent, ServerPlayer *player, QVariant &, Room *room) const
    {
        if (player->getPhase() != Player::Start || player->getMark(objectName()) > 0) return false;
        if (player->canWake(objectName())) return true;
        if (player->getHandcardNum() > player->getHp()) {
            ServerPlayer *the_lord = room->getLord();
            if (the_lord && (the_lord->getGeneralName().contains("caocao") || the_lord->getGeneral2Name().contains("caocao"))) {
                LogMessage log;
                log.type = "#DanjiWake";
                log.from = player;
                log.arg = QString::number(player->getHandcardNum());
                log.arg2 = QString::number(player->getHp());
                room->sendLog(log);
                room->broadcastSkillInvoke(objectName());
                return true;
            }
        }
        return false;
    }

    bool onPhaseChange(ServerPlayer *guanyu, Room *room) const
    {
        room->notifySkillInvoked(guanyu, objectName());

        //room->doLightbox("$DanjiAnimate", 5000);
        room->doSuperLightbox(guanyu, "danji");

        room->setPlayerMark(guanyu, "danji", 1);
        if (room->changeMaxHpForAwakenSkill(guanyu, -1, objectName()) && guanyu->getMark("danji") == 1)
            room->acquireSkill(guanyu, "mashu");
        return false;
    }
};

class Kunfen : public PhaseChangeSkill
{
public:
    Kunfen() : PhaseChangeSkill("kunfen")
    {

    }

    Frequency getFrequency(const Player *target) const
    {
        if (target != NULL) {
            return target->getMark("fengliang") > 0 ? NotFrequent : Compulsory;
        }

        return Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return PhaseChangeSkill::triggerable(target) && target->getPhase() == Player::Finish;
    }

    bool onPhaseChange(ServerPlayer *target, Room *) const
    {
        if (invoke(target))
            effect(target);

        return false;
    }

private:
    bool invoke(ServerPlayer *target) const
    {
        return getFrequency(target) == Compulsory ? true : target->askForSkillInvoke(this);
    }

    void effect(ServerPlayer *target) const
    {
        Room *room = target->getRoom();

        if (getFrequency(target) == Compulsory)
            room->sendCompulsoryTriggerLog(target, objectName(), true, true, 1);
        else
            room->broadcastSkillInvoke(objectName(), 2);

        room->loseHp(HpLostStruct(target, 1, objectName(), target));
        if (target->isAlive())
            target->drawCards(2, objectName());
    }
};

class Fengliang : public TriggerSkill
{
public:
    Fengliang() : TriggerSkill("fengliang")
    {
        frequency = Wake;
        events << Dying;
    }

    bool canWake(TriggerEvent, ServerPlayer *player, QVariant &data, Room *) const
    {
        if (player->getMark("fengliang") > 0) return false;
        DyingStruct dying = data.value<DyingStruct>();
        if (dying.who != player) return false;
        player->canWake("fengliang");
        return true;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        room->sendCompulsoryTriggerLog(player, this);
        room->doSuperLightbox(player, objectName());

        room->addPlayerMark(player, objectName(), 1);
        if (room->changeMaxHpForAwakenSkill(player, -1, objectName()) && player->getMark(objectName()) > 0) {
            int recover = 2 - player->getHp();
            room->recover(player, RecoverStruct(player, NULL, recover, objectName()));
            room->handleAcquireDetachSkills(player, "tiaoxin");

            //if (player->hasSkill("kunfen", true)) {
                QString translate = Sanguosha->translate(":kunfen2");
                Sanguosha->addTranslationEntry(":kunfen", translate.toStdString().c_str());
                room->doNotify(player, QSanProtocol::S_COMMAND_UPDATE_SKILL, QVariant("kunfen"));
            //}
        }

        return false;
    }
};

JiqiaoCard::JiqiaoCard()
{
    target_fixed = true;
}

void JiqiaoCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    QList<int> card_ids = room->getNCards(subcardsLength()*2, false);
    CardMoveReason reason1(CardMoveReason::S_REASON_TURNOVER, source->objectName(), "jiqiao", QString());
    CardsMoveStruct move(card_ids, NULL, Player::PlaceTable, reason1);
    room->moveCardsAtomic(move, true);
    room->getThread()->delay();
    
    DummyCard get, thro;

    foreach (int id, card_ids) {
        const Card *c = Sanguosha->getCard(id);
        if (c->isKindOf("TrickCard"))
            get.addSubcard(c);
        else
            thro.addSubcard(c);
    }

    if (get.subcardsLength() > 0)
        source->obtainCard(&get);

    if (thro.subcardsLength() > 0) {
        CardMoveReason reason2(CardMoveReason::S_REASON_NATURAL_ENTER, QString(), "jiqiao", QString());
        room->throwCard(&thro, reason2, NULL);
    }
}

class JiqiaoVS : public ViewAsSkill
{
public:
    JiqiaoVS() : ViewAsSkill("jiqiao")
    {
        response_pattern = "@@jiqiao";
    }

    bool viewFilter(const QList<const Card *> &, const Card *to_select) const
    {
        return to_select->isKindOf("EquipCard") && !Self->isJilei(to_select);
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (cards.length() == 0)
            return NULL;

        JiqiaoCard *jq = new JiqiaoCard;
        jq->addSubcards(cards);
        return jq;
    }
};

class Jiqiao : public PhaseChangeSkill
{
public:
    Jiqiao() : PhaseChangeSkill("jiqiao")
    {
        view_as_skill = new JiqiaoVS;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Play)
            return false;

        if (!player->canDiscard(player, "he"))
            return false;

        room->askForUseCard(player, "@@jiqiao", "@jiqiao", -1, Card::MethodDiscard);

        return false;
    }
};

class Linglong : public ViewAsEquipSkill
{
public:
    Linglong() : ViewAsEquipSkill("linglong")
    {
    }

    QString viewAsEquip(const Player *target) const
    {
        if (target->hasEquipArea(1) && !target->getArmor())
            return "eight_diagram";
        return QString();
    }
};

class LinglongMax : public MaxCardsSkill
{
public:
    LinglongMax() : MaxCardsSkill("#linglong-horse")
    {
    }

    int getExtra(const Player *target) const
    {
        if (target->hasSkill("linglong") && !target->getDefensiveHorse() && !target->getOffensiveHorse())
            return 1;
        return 0;
    }
};

class LinglongTrigger : public TriggerSkill
{
public:
    LinglongTrigger() : TriggerSkill("#linglong")
    {
        events << GameStart << EventAcquireSkill << EventLoseSkill << CardsMoveOneTime << InvokeSkill;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventLoseSkill && data.toString() == "linglong") {
            room->handleAcquireDetachSkills(player, "-qicai", true);
            player->setMark("linglong_qicai", 0);
        } else if ((event == EventAcquireSkill && data.toString() == "linglong") || event == GameStart) {
            if (!player->getTreasure()) {
                room->notifySkillInvoked(player, objectName());
                room->handleAcquireDetachSkills(player, "qicai");
                player->setMark("linglong_qicai", 1);
            }
        } else if (event == CardsMoveOneTime && player->hasSkill("linglong", true)) {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.from == player && move.from_places.contains(Player::PlaceEquip)) {
                if (!player->getTreasure() && player->getMark("linglong_qicai")<1) {
                    room->notifySkillInvoked(player, objectName());
                    room->handleAcquireDetachSkills(player, "qicai");
                    player->setMark("linglong_qicai", 1);
                }
            } else if (move.to == player && move.to_place == Player::PlaceEquip) {
                if (player->getTreasure() && player->getMark("linglong_qicai")>0) {
                    room->handleAcquireDetachSkills(player, "-qicai", true);
                    player->setMark("linglong_qicai", 0);
                }
            }
        } else if (event == InvokeSkill && player->hasSkill("linglong")) {
			if (data.toString() != "eight_diagram") return false;
			room->sendCompulsoryTriggerLog(player, "linglong", true, true);
        }
        return false;
    }
};

class Liangzhu : public TriggerSkill
{
public:
    Liangzhu() : TriggerSkill("liangzhu")
    {
        events << HpRecover;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive() && target->getPhase() == Player::Play;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        foreach (ServerPlayer *sun, room->getAllPlayers()) {
            if (TriggerSkill::triggerable(sun)) {
                QString choice = room->askForChoice(sun, objectName(), "draw+letdraw+dismiss", QVariant::fromValue(player));
                if (choice == "dismiss")
                    continue;

                room->broadcastSkillInvoke(objectName());
                room->notifySkillInvoked(sun, objectName());
                if (choice == "draw") {
                    sun->drawCards(1);
                    sun->tag["liangzhu_draw" + sun->objectName()] = true;
                    room->setPlayerMark(sun, "@liangzhu_draw", 1);
                } else if (choice == "letdraw") {
                    player->drawCards(2);
                    player->tag["liangzhu_draw" + sun->objectName()] = true;
                    room->setPlayerMark(player, "@liangzhu_draw", 1);
                }
            }
        }
        return false;
    }
};

class Fanxiang : public TriggerSkill
{
public:
    Fanxiang() : TriggerSkill("fanxiang")
    {
        events << EventPhaseStart;
        frequency = Skill::Wake;
        waked_skills = "xiaoji";
    }

    bool canWake(TriggerEvent, ServerPlayer *player, QVariant &, Room *room) const
    {
        if (player->getPhase() != Player::Start || player->getMark("fanxiang") > 0) return false;
        if (player->canWake("fanxiang")) return true;
        bool flag = false;
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            if (p->tag["liangzhu_draw" + player->objectName()].toBool() && p->isWounded()) {
                flag = true;
                break;
            }
        }
        return flag;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        room->broadcastSkillInvoke(objectName());

        room->notifySkillInvoked(player, objectName());
        room->doSuperLightbox(player, "fanxiang");

        //room->doLightbox("$fanxiangAnimate", 5000);
        room->setPlayerMark(player, "fanxiang", 1);
        if (room->changeMaxHpForAwakenSkill(player, 1, objectName()) && player->getMark("fanxiang") > 0) {
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (p->tag["liangzhu_draw" + player->objectName()].toBool() && p->getMark("@liangzhu_draw") > 0)
                    room->setPlayerMark(p, "@liangzhu_draw", 0);
            }

            room->recover(player, RecoverStruct(objectName(), player));
            room->handleAcquireDetachSkills(player, "-liangzhu|xiaoji");
        }
        return false;
    }
};

class Zhuiji : public DistanceSkill
{
public:
    Zhuiji() : DistanceSkill("zhuiji")
    {
    }

    int getFixed(const Player *from, const Player *to) const
    {
        if (from->hasSkill(this) && to->getHp()<from->getHp())
            return 1;
        return 0;
    }
};

class CihuaiVS : public ZeroCardViewAsSkill
{
public:
    CihuaiVS() : ZeroCardViewAsSkill("cihuai")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return Slash::IsAvailable(player) && player->getMark("@cihuai") > 0;
    }

    bool isEnabledAtResponse(const Player *player, const QString &pattern) const
    {
        return (pattern.contains("slash") || pattern.contains("Slash")) && player->getMark("@cihuai") > 0;
    }

    const Card *viewAs() const
    {
        Slash *slash = new Slash(Card::NoSuit, 0);
        slash->setSkillName("_" + objectName());
        return slash;
    }
};

class Cihuai : public TriggerSkill
{
public:
    Cihuai() : TriggerSkill("cihuai")
    {
        events << EventPhaseStart << CardsMoveOneTime << Death;
        view_as_skill = new CihuaiVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive() && (target->hasSkill(this) || target->getMark("ViewAsSkill_cihuaiEffect") > 0);
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == EventPhaseStart) {
            if (player->getPhase() == Player::Play && !player->isKongcheng() && TriggerSkill::triggerable(player) && player->askForSkillInvoke(this, data)) {
                room->showAllCards(player);
                bool flag = true;
                foreach (const Card *card, player->getHandcards()) {
                    if (card->isKindOf("Slash")) {
                        flag = false;
                        break;
                    }
                }
                room->setPlayerMark(player, "cihuai_handcardnum", player->getHandcardNum());
                if (flag) {
                    room->broadcastSkillInvoke(objectName(), 2);
                    room->setPlayerMark(player, "@cihuai", 1);
                    room->setPlayerMark(player, "ViewAsSkill_cihuaiEffect", 1);
                } else
                    room->broadcastSkillInvoke(objectName(), 1);
            }
        } else if (triggerEvent == CardsMoveOneTime) {
            if (player->getMark("@cihuai") > 0 && player->getHandcardNum() != player->getMark("cihuai_handcardnum")) {
                room->setPlayerMark(player, "@cihuai", 0);
                room->setPlayerMark(player, "ViewAsSkill_cihuaiEffect", 0);
            }
        } else if (triggerEvent == Death) {
            room->setPlayerMark(player, "@cihuai", 0);
            room->setPlayerMark(player, "ViewAsSkill_cihuaiEffect", 0);
        }
        return false;
    }
};


class Nuzhan : public TriggerSkill
{
public:
    Nuzhan() : TriggerSkill("nuzhan")
    {
        events << PreCardUsed << CardUsed << ConfirmDamage;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        if (triggerEvent == PreCardUsed) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (TriggerSkill::triggerable(use.from)) {
                if (use.card != NULL && use.card->isKindOf("Slash") && use.card->isVirtualCard() && use.card->subcardsLength() == 1 && Sanguosha->getCard(use.card->getSubcards().first())->isKindOf("TrickCard")) {
                    room->broadcastSkillInvoke(objectName(), 1);
                    room->addPlayerHistory(use.from, use.card->getClassName(), -1);
                    use.m_addHistory = false;
                    data = QVariant::fromValue(use);
                }
            }
        } else if (triggerEvent == CardUsed) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (TriggerSkill::triggerable(use.from)) {
                if (use.card != NULL && use.card->isKindOf("Slash") && use.card->isVirtualCard() && use.card->subcardsLength() == 1 && Sanguosha->getCard(use.card->getSubcards().first())->isKindOf("EquipCard"))
                    use.card->setFlags("nuzhan_slash");
            }
        } else if (triggerEvent == ConfirmDamage) {
            DamageStruct damage = data.value<DamageStruct>();
            if (damage.card != NULL && damage.card->hasFlag("nuzhan_slash")) {
                if (damage.from != NULL)
                    room->sendCompulsoryTriggerLog(damage.from, objectName(), true);

                room->broadcastSkillInvoke(objectName(), 2);

                ++damage.damage;
                data = QVariant::fromValue(damage);
            }
        }
        return false;
    }
};

/*
class Nuzhan_tms : public TargetModSkill {
public:
Nuzhan_tms() : TargetModSkill("#nuzhan") {

}

int getResidueNum(const Player *from, const Card *card) const {
if (from->hasSkill("nuzhan")) {
if ((card->isVirtualCard() && card->subcardsLength() == 1 && Sanguosha->getCard(card->getSubcards().first())->isKindOf("TrickCard")) || card->hasFlag("Global_SlashAvailabilityChecker"))
return 1000;
}

return 0;
}
};
*/

class JspDanqi : public PhaseChangeSkill
{
public:
    JspDanqi() : PhaseChangeSkill("jspdanqi")
    {
        frequency = Wake;
        waked_skills = "mashu,nuzhan";
    }

    bool canWake(TriggerEvent, ServerPlayer *player, QVariant &, Room *room) const
    {
        if (player->getPhase() != Player::Start || player->getMark("jspdanqi") > 0) return false;
        if (player->canWake("jspdanqi")) return true;
        if (player->getHandcardNum() > player->getHp() && !lordIsLiubei(room))
            return true;
        return false;
    }

    bool onPhaseChange(ServerPlayer *target, Room *room) const
    {
        room->sendCompulsoryTriggerLog(target, this);
        //room->doLightbox("$JspdanqiAnimate");
        room->doSuperLightbox(target, "jspdanqi");
        room->setPlayerMark(target, objectName(), 1);
        if (room->changeMaxHpForAwakenSkill(target, -1, objectName()) && target->getMark(objectName()) > 0)
            room->handleAcquireDetachSkills(target, "mashu|nuzhan");

        return false;
    }

private:
    static bool lordIsLiubei(const Room *room)
    {
        if (room->getLord() != NULL) {
            const ServerPlayer *const lord = room->getLord();
            if (lord->getGeneral() && lord->getGeneralName().contains("liubei"))
                return true;

            if (lord->getGeneral2() && lord->getGeneral2Name().contains("liubei"))
                return true;
        }

        return false;
    }
};


class Chixin : public OneCardViewAsSkill
{  // Slash::isSpecificAssignee
public:
    Chixin() : OneCardViewAsSkill("chixin")
    {
        filter_pattern = ".|diamond";
        response_or_use = true;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return Slash::IsAvailable(player);
    }

    bool isEnabledAtResponse(const Player *, const QString &pattern) const
    {
        return pattern == "jink" || pattern.contains("slash") || pattern.contains("Slash");
    }

    const Card *viewAs(const Card *originalCard) const
    {
        //CardUseStruct::CardUseReason r = Sanguosha->currentRoomState()->getCurrentCardUseReason();
        QString p = Sanguosha->currentRoomState()->getCurrentCardUsePattern();
        Card *c = NULL;
        if (p == "jink")
            c = new Jink(Card::SuitToBeDecided, -1);
        else
            c = new Slash(Card::SuitToBeDecided, -1);

        if (c == NULL)
            return NULL;

        c->setSkillName(objectName());
        c->addSubcard(originalCard);
        return c;
    }
};

class ChixinTrigger : public TriggerSkill
{
public:
    ChixinTrigger() : TriggerSkill("chixin")
    {
        events << PreCardUsed << EventPhaseEnd;
        view_as_skill = new Chixin;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target;
    }

    int getPriority(TriggerEvent) const
    {
        return 8;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == PreCardUsed) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card != NULL && use.card->isKindOf("Slash") && player->getPhase() == Player::Play) {
                QSet<QString> s = player->property("chixin").toString().split("+").toSet();
                foreach(ServerPlayer *p, use.to)
                    s.insert(p->objectName());

                QStringList l = s.toList();
                room->setPlayerProperty(player, "chixin", l.join("+"));
            }
        } else if (player->getPhase() == Player::Play)
            room->setPlayerProperty(player, "chixin", QString());

        return false;
    }
};

class ChixinTargetMod : public TargetModSkill
{
public:
    ChixinTargetMod() : TargetModSkill("#chixin-target")
    {
        frequency = NotFrequent;
    }

    int getResidueNum(const Player *from, const Card *, const Player *to) const
    {
        QStringList chixin_list = from->property("chixin").toString().split("+");
        if (from->hasSkill("chixin") && from->getPhase() == Player::Play && to
			&& from->inMyAttackRange(to) && !chixin_list.contains(to->objectName()))
            return 1000;
        return 0;
    }
};

class Suiren : public PhaseChangeSkill
{
public:
    Suiren() : PhaseChangeSkill("suiren")
    {
        frequency = Limited;
        limit_mark = "@suiren";
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return TriggerSkill::triggerable(target) && target->getPhase() == Player::Start && target->getMark("@suiren") > 0;
    }

    bool onPhaseChange(ServerPlayer *target, Room *room) const
    {
        ServerPlayer *p = room->askForPlayerChosen(target, room->getAlivePlayers(), objectName(), "@suiren-draw", true, true);
        if (p == NULL)
            return false;

        room->broadcastSkillInvoke(objectName());
        room->doSuperLightbox(target, "suiren");
        room->setPlayerMark(target, "@suiren", 0);
        
        room->handleAcquireDetachSkills(target, "-yicong");
        int maxhp = target->getMaxHp() + 1;
        room->setPlayerProperty(target, "maxhp", maxhp);
        room->recover(target, RecoverStruct(objectName(), target));

        room->doAnimate(QSanProtocol::S_ANIMATE_INDICATE, target->objectName(), p->objectName());
        p->drawCards(3, objectName());

        return false;
    }
};

GusheCard::GusheCard(QString skill_name) : skill_name(skill_name)
{
}

bool GusheCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.length() < 3 && Self->canPindian(to_select);
}

int GusheCard::pindian(ServerPlayer *from, ServerPlayer *target, const Card *card1, const Card *card2) const
{
    if (!card2||!from->canPindian(target, false)) return -2;

    Room *room = from->getRoom();

    PindianStruct *pindian_struct = new PindianStruct;
    pindian_struct->from = from;
    pindian_struct->to = target;
    pindian_struct->from_card = card1;
    pindian_struct->to_card = card2;
    pindian_struct->from_number = card1->getNumber();
    pindian_struct->to_number = card2->getNumber();
    pindian_struct->reason = skill_name;
    QVariant data = QVariant::fromValue(pindian_struct);

    CardsMoveStruct move1;
    move1.card_ids << pindian_struct->from_card->getEffectiveId();
    move1.from = pindian_struct->from;
    move1.to = NULL;
    move1.to_place = Player::PlaceTable;
    move1.reason = CardMoveReason(CardMoveReason::S_REASON_PINDIAN, pindian_struct->from->objectName(),
        pindian_struct->to->objectName(), skill_name, QString());

    CardsMoveStruct move2;
    move2.card_ids << pindian_struct->to_card->getEffectiveId();
    move2.from = pindian_struct->to;
    move2.to = NULL;
    move2.to_place = Player::PlaceTable;
    move2.reason = CardMoveReason(CardMoveReason::S_REASON_PINDIAN, pindian_struct->to->objectName(), skill_name, QString());

    QList<CardsMoveStruct> moves;
    moves.append(move1);
    moves.append(move2);
    room->moveCardsAtomic(moves, true);

    LogMessage log;
    log.type = "$PindianResult";
    log.from = pindian_struct->from;
    log.card_str = QString::number(pindian_struct->from_card->getEffectiveId());
    room->sendLog(log);

    log.type = "$PindianResult";
    log.from = pindian_struct->to;
    log.card_str = QString::number(pindian_struct->to_card->getEffectiveId());
    room->sendLog(log);

    RoomThread *thread = room->getThread();
    thread->trigger(PindianVerifying, room, from, data);

	pindian_struct = data.value<PindianStruct *>();

    pindian_struct->success = pindian_struct->from_number > pindian_struct->to_number;

    log.type = pindian_struct->success ? "#PindianSuccess" : "#PindianFailure";
    log.from = from;
    log.to << target;
    log.card_str.clear();
    room->sendLog(log);

    JsonArray arg;
    arg << QSanProtocol::S_GAME_EVENT_REVEAL_PINDIAN << pindian_struct->from->objectName() << pindian_struct->from_card->getEffectiveId() << target->objectName()
        << pindian_struct->to_card->getEffectiveId() << pindian_struct->success << skill_name;
    room->doBroadcastNotify(QSanProtocol::S_COMMAND_LOG_EVENT, arg);

    data = QVariant::fromValue(pindian_struct);
	thread->trigger(Pindian, room, from, data);

    moves.clear();
    if (room->getCardPlace(pindian_struct->from_card->getEffectiveId()) == Player::PlaceTable) {
        CardsMoveStruct move1;
        move1.card_ids << pindian_struct->from_card->getEffectiveId();
        move1.from = pindian_struct->from;
        move1.to = NULL;
        move1.to_place = Player::DiscardPile;
        move1.reason = CardMoveReason(CardMoveReason::S_REASON_PINDIAN, pindian_struct->from->objectName(),
            pindian_struct->to->objectName(), skill_name, QString());
        moves.append(move1);
    }

    if (room->getCardPlace(pindian_struct->to_card->getEffectiveId()) == Player::PlaceTable) {
        CardsMoveStruct move2;
        move2.card_ids << pindian_struct->to_card->getEffectiveId();
        move2.from = pindian_struct->to;
        move2.to = NULL;
        move2.to_place = Player::DiscardPile;
        move2.reason = CardMoveReason(CardMoveReason::S_REASON_PINDIAN, pindian_struct->to->objectName(), skill_name, QString());
        moves.append(move2);
    }
    if (!moves.isEmpty())
        room->moveCardsAtomic(moves, true);

    QVariant decisionData = QVariant::fromValue(QString("pindian:%1:%2:%3:%4:%5")
        .arg(skill_name).arg(from->objectName()).arg(pindian_struct->from_card->getEffectiveId())
        .arg(target->objectName()).arg(pindian_struct->to_card->getEffectiveId()));
    thread->trigger(ChoiceMade, room, from, decisionData);

    if (pindian_struct->success) return 1;
    else if (pindian_struct->from_number == pindian_struct->to_number) return 0;
    else if (pindian_struct->from_number < pindian_struct->to_number) return -1;
    return -2;
}

void GusheCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const
{
    if (!source->canPindian()) return;
    LogMessage log;
    log.type = "#Pindian";
    log.from = source;
    log.to = targets;
    room->sendLog(log);

    const Card *cardss = NULL;
    QHash<ServerPlayer *, const Card *> hash;
    foreach (ServerPlayer *target, targets) {
        if (!source->canPindian(target, false)) continue;
        PindianStruct *pindian = new PindianStruct;
        pindian->from = source;
        pindian->to = target;
        pindian->from_card = cardss;
        pindian->to_card = NULL;
        pindian->reason = skill_name;

        RoomThread *thread = room->getThread();
        QVariant data = QVariant::fromValue(pindian);
        thread->trigger(AskforPindianCard, room, source, data);

        pindian = data.value<PindianStruct *>();

        if (!pindian->from_card && !pindian->to_card) {
            QList<const Card *> cards = room->askForPindianRace(source, target, skill_name);
            pindian->from_card = cards.first();
            pindian->to_card = cards.last();
        } else if (!pindian->to_card) {
            if (pindian->from_card->isVirtualCard())
                pindian->from_card = Sanguosha->getCard(pindian->from_card->getEffectiveId());
            pindian->to_card = room->askForPindian(target, source, skill_name);
        } else if (!pindian->from_card) {
            if (pindian->to_card->isVirtualCard())
                pindian->to_card = Sanguosha->getCard(pindian->to_card->getEffectiveId());
            pindian->from_card = room->askForPindian(source, source, skill_name);
        }
        cardss = pindian->from_card;
        hash[target] = pindian->to_card;
    }

    if (!cardss) return;

    foreach (ServerPlayer *target, targets) {
        int n = pindian(source, target, cardss, hash[target]);
        if (n == -2) continue;

        QList<ServerPlayer *>losers;
        if (n == 1)
            losers << target;
        else if (n == 0)
            losers << source << target;
        else if (n == -1)
            losers << source;
        if (losers.isEmpty()) continue;

        room->sortByActionOrder(losers);

        foreach (ServerPlayer *p, losers) {
            if (!p->canDiscard(p, "he"))
                source->drawCards(1, skill_name);
            else {
                p->tag[skill_name + "Discard"] = QVariant::fromValue(source);
                const Card *dis = room->askForDiscard(p, skill_name, 1, 1, true, true, "gushe-discard:" + source->objectName());
                p->tag.remove(skill_name + "Discard");
                if (!dis)
                    source->drawCards(1, skill_name);
            }
        }

        if (losers.contains(source))
            source->gainMark("&raoshe");
    }
}

class GusheVS : public ZeroCardViewAsSkill
{
public:
    GusheVS() : ZeroCardViewAsSkill("gushe")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->usedTimes("GusheCard") < 1 + player->getMark("gushe_extra-Clear") && player->canPindian();
    }

    const Card *viewAs() const
    {
        return new GusheCard;
    }
};

class Gushe : public TriggerSkill
{
public:
    Gushe() : TriggerSkill("gushe")
    {
        events << MarkChanged;
        view_as_skill = new GusheVS;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        MarkStruct mark = data.value<MarkStruct>();
        if (mark.name == "&raoshe" && player->getMark("&raoshe") >= 7)
            room->killPlayer(player);
        return false;
    }
};

class Jici : public TriggerSkill
{
public:
    Jici() : TriggerSkill("jici")
    {
        events << PindianVerifying;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        PindianStruct *pindian = data.value<PindianStruct *>();
        if (pindian->reason != "gushe") return false;

        QList<ServerPlayer *> pindian_players;
        pindian_players << pindian->from << pindian->to;
        room->sortByActionOrder(pindian_players);
        foreach (ServerPlayer *p, pindian_players) {
            if (p && p->isAlive() && p->hasSkill(this)) {
                int n = p->getMark("&raoshe");
                int number = (p == pindian->from) ? pindian->from_number : pindian->to_number;
                if (number < n) {
                    if (p->askForSkillInvoke(this, QString("jici_invoke:%1").arg(QString::number(n)))) {
                        room->broadcastSkillInvoke(objectName());
                        int num = 0;
                        if (p == pindian->from) {
                            pindian->from_number = qMin(13, pindian->from_number + n);
                            num = pindian->from_number;
                        } else {
                            pindian->to_number = qMin(13, pindian->to_number + n);
                            num = pindian->to_number;
                        }

                        LogMessage log;
                        log.type = "#JiciUp";
                        log.from = p;
                        log.arg = QString::number(num);
                        room->sendLog(log);

                        data = QVariant::fromValue(pindian);
                    }
                } else if (number == n) {
                    room->notifySkillInvoked(p, objectName());
                    room->broadcastSkillInvoke(objectName());
                    if (p->hasSkill("gushe")) {
                        LogMessage log;
                        log.type = "#Jici";
                        log.from = p;
                        log.arg = objectName();
                        log.arg2 = "gushe";
                        room->sendLog(log);
                    }

                    room->addPlayerMark(p, "gushe_extra-Clear");
                }
            }
        }
        return false;
    }
};

GuolunCard::GuolunCard()
{
}

bool GuolunCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && !to_select->isKongcheng() && to_select != Self;
}

void GuolunCard::onEffect(CardEffectStruct &effect) const
{
    if (effect.to->isDead() || effect.to->isKongcheng()) return;
    Room *room = effect.from->getRoom();
    int id = room->askForCardChosen(effect.from, effect.to, "h", "guolun");
    room->showCard(effect.to, id);
    if (effect.from->isDead() || effect.from->isNude()) return;
    const Card *card = room->askForCard(effect.from, "..", "guolun-show", id, Card::MethodNone, effect.to);
    if (!card) return;
    int card_id = card->getEffectiveId();
    room->showCard(effect.from, card_id);

    int to_num = Sanguosha->getCard(id)->getNumber();
    int from_num = Sanguosha->getCard(card_id)->getNumber();
    if (to_num == from_num) return;

    foreach (ServerPlayer *p, room->getAlivePlayers()) {
        if (p != effect.from && p != effect.to) {
            JsonArray arr;
            arr << effect.from->objectName() << effect.to->objectName();
            room->doNotify(p, QSanProtocol::S_COMMAND_EXCHANGE_KNOWN_CARDS, arr);
        }
    }
    QList<CardsMoveStruct> exchangeMove;
    CardsMoveStruct move1(QList<int>(), effect.to, Player::PlaceHand,
        CardMoveReason(CardMoveReason::S_REASON_SWAP, effect.from->objectName(), effect.to->objectName(), "guolun", QString()));
    move1.card_ids << card_id;
    CardsMoveStruct move2(QList<int>(), effect.from, Player::PlaceHand,
        CardMoveReason(CardMoveReason::S_REASON_SWAP, effect.to->objectName(), effect.from->objectName(), "guolun", QString()));
    move2.card_ids << id;
    exchangeMove.push_back(move1);
    exchangeMove.push_back(move2);
    room->moveCardsAtomic(exchangeMove, true);

    ServerPlayer *drawer = NULL;
    if (to_num < from_num)
        drawer = effect.to;
    else if (to_num > from_num)
        drawer = effect.from;
    if (drawer == NULL) return;
    drawer->drawCards(1, "guolun");
}

class Guolun : public ZeroCardViewAsSkill
{
public:
    Guolun() : ZeroCardViewAsSkill("guolun")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("GuolunCard");
    }

    const Card *viewAs() const
    {
        return new GuolunCard;
    }
};

class Songsang : public TriggerSkill
{
public:
    Songsang() : TriggerSkill("songsang")
    {
        events << Death;
        frequency = Limited;
        limit_mark = "@songsangMark";
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DeathStruct death = data.value<DeathStruct>();
        if (death.who == player || player->getMark("@songsangMark")<1) return false;
        if (!player->askForSkillInvoke(this)) return false;
        room->broadcastSkillInvoke("songsang");
        room->doSuperLightbox(player, "songsang");
        room->removePlayerMark(player, "@songsangMark");
        if (player->isWounded())
            room->recover(player, RecoverStruct("songsang", player));
        else
            room->gainMaxHp(player, 1, objectName());
        if (player->hasSkill("zhanji")) return false;
        room->acquireSkill(player, "zhanji");
        return false;
    }
};

class Zhanji : public TriggerSkill
{
public:
    Zhanji() : TriggerSkill("zhanji")
    {
        events << CardsMoveOneTime;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (move.to == player && move.to_place == Player::PlaceHand && move.from_places.contains(Player::DrawPile)) {
            if (move.reason.m_reason == CardMoveReason::S_REASON_DRAW && move.reason.m_skillName != objectName()) {
                if (player->getPhase() == Player::Play) {
                    room->sendCompulsoryTriggerLog(player, objectName(), true, true);
                    player->drawCards(1, objectName());
                }
            }
        }
        return false;
    }
};

MubingCard::MubingCard()
{
    mute = true;
    target_fixed = true;
    will_throw = false;
}

void MubingCard::onUse(Room *, CardUseStruct &) const
{
}

class MubingVS : public ViewAsSkill
{
public:
    MubingVS() : ViewAsSkill("mubing")
    {
        response_pattern = "@@mubing";
        expand_pile = "#mubing";
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        if (to_select->isEquipped()) return false;
        if (selected.isEmpty()) return true;

        int hand = 0;
        int pile = 0;
        foreach (const Card *card, selected) {
            if (Self->getHandcards().contains(card))
                hand += card->getNumber();
            else if (Self->getPile("#mubing").contains(card->getEffectiveId()))
                pile += card->getNumber();
        }
        if (Self->getHandcards().contains(to_select))
            return hand + to_select->getNumber() >= pile;
        else if (Self->getPile("#mubing").contains(to_select->getEffectiveId()))
            return hand >= pile + to_select->getNumber();
        return false;
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        int hand = 0;
        int hand_num = 0;
        int pile = 0;
        int pile_num = 0;
        foreach (const Card *card, cards) {
            if (Self->getHandcards().contains(card)) {
                hand += card->getNumber();
                hand_num++;
            } else if (Self->getPile("#mubing").contains(card->getEffectiveId())) {
                pile += card->getNumber();
                pile_num++;
            }
        }

        if (hand >= pile && hand_num > 0 && pile_num > 0) {
            MubingCard *c = new MubingCard;
            c->addSubcards(cards);
            return c;
        }

        return NULL;
    }
};

class Mubing : public PhaseChangeSkill
{
public:
    Mubing() : PhaseChangeSkill("mubing")
    {
        view_as_skill = new MubingVS;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Play) return false;
        if (!player->askForSkillInvoke(this)) return false;
        bool up = player->property("mubing_levelup").toBool();
        int show_num = 3;
        if (up)
            show_num++;

        QList<int> list = room->showDrawPile(player, show_num, objectName(), false);
        room->fillAG(list);
        room->getThread()->delay();
        room->notifyMoveToPile(player, list, objectName(), Player::DrawPile, true);

        const Card *c = room->askForUseCard(player, "@@mubing", "@mubing");

        room->clearAG();
        room->notifyMoveToPile(player, list, objectName(), Player::DrawPile, false);

        if (!c) return false;

        DummyCard *dummy = new DummyCard;
        DummyCard *card = new DummyCard;
        DummyCard *all = new DummyCard;

        dummy->deleteLater();
        card->deleteLater();
        all->deleteLater();

        all->addSubcards(list);

        foreach (int id, c->getSubcards()) {
            if (!player->handCards().contains(id)) {
                list.removeOne(id);
                card->addSubcard(id);
            } else
                dummy->addSubcard(id);
        }

        room->clearAG();

        LogMessage log;
        log.type = "$DiscardCardWithSkill";
        log.from = player;
        log.arg = objectName();
        log.card_str = IntList2StringList(dummy->getSubcards()).join("+");
        room->sendLog(log);
        room->notifySkillInvoked(player, objectName());
        room->broadcastSkillInvoke(objectName());

        CardMoveReason reason(CardMoveReason::S_REASON_THROW, player->objectName(), QString(), "mubing", QString());
        room->moveCardTo(dummy, player, NULL, Player::DiscardPile, reason, true);
        if (player->isAlive()) {
            CardMoveReason reason(CardMoveReason::S_REASON_UNKNOWN, player->objectName(), objectName(), QString());
            room->obtainCard(player, card, reason, true);
            if (!list.isEmpty()) {
                DummyCard *left = new DummyCard;
                left->addSubcards(list);
                CardMoveReason reason(CardMoveReason::S_REASON_NATURAL_ENTER, QString(), objectName(), QString());
                room->throwCard(left, reason, NULL);
                delete left;
            }
            if (up && player->isAlive()) {
                QList<int> give = card->getSubcards();
                while (room->askForYiji(player, give, objectName(), false, true)) {
                    if (player->isDead()) break;
                }
            }
        } else {
            CardMoveReason reason(CardMoveReason::S_REASON_NATURAL_ENTER, QString(), objectName(), QString());
            room->throwCard(all, reason, NULL);
        }
        return false;
    }
};

ZiquCard::ZiquCard()
{
    mute = true;
    will_throw = false;
    target_fixed = true;
    handling_method = Card::MethodNone;
}

void ZiquCard::onUse(Room *, CardUseStruct &) const
{
}

class ZiquVS : public OneCardViewAsSkill
{
public:
    ZiquVS() : OneCardViewAsSkill("ziqu")
    {
        response_pattern = "@@ziqu!";
    }

    bool viewFilter(const Card *to_select) const
    {
        int num = Self->getHandcards().first()->getNumber();
        QList<const Card *> cards = Self->getHandcards() + Self->getEquips();
        foreach (const Card *c, cards) {
            if (c->getNumber() > num)
                num = c->getNumber();
        }
        return to_select->getNumber() >= num;
    }

    const Card *viewAs(const Card *originalCard) const
    {
        ZiquCard *card = new ZiquCard;
        card->addSubcard(originalCard);
        return card;
    }
};

class Ziqu : public TriggerSkill
{
public:
    Ziqu() : TriggerSkill("ziqu")
    {
        events << DamageCaused;
        view_as_skill = new ZiquVS;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (damage.to->isDead() || damage.to == player) return false;
        QStringList names = player->property("ziqu_names").toStringList();
        if (names.contains(damage.to->objectName())) return false;
        if (!player->askForSkillInvoke(this, QVariant::fromValue(damage.to))) return false;
        room->broadcastSkillInvoke(objectName());
        names << damage.to->objectName();
        room->setPlayerProperty(player, "ziqu_names", names);
        if (!damage.to->isNude()) {
            QList<const Card *> big;
            const Card *give = NULL;
            int num = damage.to->getCards("he").first()->getNumber();
            foreach (const Card *c, damage.to->getCards("he")) {
                if (c->getNumber() > num)
                    num = c->getNumber();
            }
            foreach (const Card *c, damage.to->getCards("he")) {
                if (c->getNumber() >= num)
                    big << c;
            }
            if (big.length() == 1)
                give = big.first();
            else
                give = room->askForUseCard(damage.to, "@@ziqu!", "@ziqu:" + player->objectName());
            CardMoveReason reason(CardMoveReason::S_REASON_GIVE, damage.to->objectName(), player->objectName(), objectName(), QString());
            if (give == NULL)
                give = big.at(qrand() % big.length());
            if (give == NULL) return false;
            room->obtainCard(player, give, reason, true);
        }
        return true;
    }
};

class Diaoling : public PhaseChangeSkill
{
public:
    Diaoling() : PhaseChangeSkill("diaoling")
    {
        frequency = Wake;
    }

    bool canWake(TriggerEvent, ServerPlayer *player, QVariant &, Room *room) const
    {
        if (player->getPhase() != Player::RoundStart || player->getMark(objectName()) > 0) return false;
        if (player->canWake(objectName())) return true;
        int mark = player->getMark("&mubing") + player->getMark("mubing_num");
        if (mark >= 6) {
            LogMessage log;
            log.type = "#DiaolingWake";
            log.from = player;
            log.arg = "mubing";
            log.arg2 = QString::number(mark);
            room->sendLog(log);
            return true;
        }
        return false;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        room->broadcastSkillInvoke(objectName());
        room->notifySkillInvoked(player, objectName());
        room->doSuperLightbox(player, objectName());
        room->setPlayerProperty(player, "mubing_levelup", true);
        room->setPlayerMark(player, objectName(), 1);
        if (room->changeMaxHpForAwakenSkill(player, 0, objectName())) {
            QStringList choices;
            if (player->getLostHp() > 0)
                choices << "recover";
            choices << "draw";
            if (room->askForChoice(player, objectName(), choices.join("+")) == "recover")
                room->recover(player, RecoverStruct("diaoling", player));
            else
                player->drawCards(2, objectName());
            if (player->hasSkill("mubing", true)) {
                LogMessage log;
                log.type = "#JiexunChange";
                log.from = player;
                log.arg = "mubing";
                room->sendLog(log);
            }
            QString translate = Sanguosha->translate(":mubing2");
            room->changeTranslation(player, "mubing", translate);
        }
        return false;
    }
};

class DiaolingRecord : public TriggerSkill
{
public:
    DiaolingRecord() : TriggerSkill("#diaoling-record")
    {
        events << CardsMoveOneTime;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (move.reason.m_skillName != "mubing") return false;
        if (!move.to || move.to_place != Player::PlaceHand) return false;
        int n = 0;
        foreach (int id, move.card_ids) {
            const Card *c = Sanguosha->getCard(id);
            if (c->isKindOf("Slash"))
                n++;
            else if (c->isKindOf("Weapon"))
                n++;
            else if (c->isKindOf("TrickCard") && c->isDamageCard())
                n++;
        }
        if (n <= 0) return false;
        if (player->hasSkill("diaoling", true) && player->getMark("diaoling") <= 0)
            room->addPlayerMark(player, "&mubing", n);
        else
            room->addPlayerMark(player, "mubing_num", n);
        return false;
    }
};

ManwangCard::ManwangCard()
{
    target_fixed = true;
}

void ManwangCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    int n = subcardsLength();
    if (n >= 1 && source->getMark("manwang_remove_last") < 4)
        room->acquireSkill(source, "panqin");
    if (n >= 2 && source->getMark("manwang_remove_last") < 3)
        source->drawCards(1, "manwang");
    if (n >= 3 && source->getMark("manwang_remove_last") < 2)
        room->recover(source, RecoverStruct("manwang", source));
    if (n >= 4 && source->getMark("manwang_remove_last") < 1) {
        source->drawCards(2, "manwang");
        room->detachSkillFromPlayer(source, "panqin");
    }
}

class Manwang : public ViewAsSkill
{
public:
    Manwang() : ViewAsSkill("manwang")
    {
        waked_skills = "panqin";
    }

    bool viewFilter(const QList<const Card *> &, const Card *to_select) const
    {
        return !Self->isJilei(to_select);
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (cards.isEmpty()) return NULL;
        ManwangCard *c = new ManwangCard;
        c->addSubcards(cards);
        return c;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->canDiscard(player, "he");
    }
};

class Panqin : public TriggerSkill
{
public:
    Panqin() : TriggerSkill("panqin")
    {
        events << EventPhaseEnd << CardUsed;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseEnd) {
            if (player->getPhase() != Player::Play && player->getPhase() != Player::Discard) return false;

            QVariantList dis = player->tag["PanqinRecord"].toList();
            QList<int> subcards;
            foreach (QVariant card_data, dis) {
                int card_id = card_data.toInt();
                if (room->getCardPlace(card_id) == Player::DiscardPile)
                    subcards << card_id;
            }
            if (subcards.isEmpty()) return false;

            SavageAssault *sa = new SavageAssault(Card::SuitToBeDecided, -1);
            sa->deleteLater();
            sa->setSkillName("panqin");
            sa->addSubcards(subcards);
            if (!player->canUse(sa)) return false;

            room->fillAG(subcards, player);
            bool invoke = player->askForSkillInvoke(this, "panqin", false);
            room->clearAG(player);
            if (!invoke) return false;

            room->useCard(CardUseStruct(sa, player, player), true);
        } else {
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card->isKindOf("SavageAssault") || use.card->getSkillName() != objectName()) return false;
            int mark = player->getMark("manwang_remove_last"), length = use.to.length(), sub = use.card->subcardsLength();

            if (length >= sub && mark < 4) {
                room->sendCompulsoryTriggerLog(player, this);

                mark = qMax(0, mark);
                mark++;
                if (mark == 1) {
                    player->drawCards(2, "manwang");
                    room->detachSkillFromPlayer(player, "panqin");
                } else if (mark == 2)
                    room->recover(player, RecoverStruct("panqin", player));
                else if (mark == 3)
                    player->drawCards(1, "manwang");
                else if (mark >= 4)
                    room->acquireSkill(player, "panqin");

                if (mark > 4) return false;
                room->setPlayerMark(player, "manwang_remove_last", mark);
                room->changeTranslation(player, "manwang", 5 - mark);
            }
        }
        return false;
    }
};

class PanqinRecord : public TriggerSkill
{
public:
    PanqinRecord() : TriggerSkill("#panqin")
    {
        events << CardsMoveOneTime << EventPhaseChanging;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *, ServerPlayer *player, QVariant &data) const
    {
        if (event == CardsMoveOneTime) {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (!move.from) return false;
            if (move.from->getPhase() != Player::Play && move.from->getPhase() != Player::Discard) return false;
            if ((move.reason.m_reason & CardMoveReason::S_MASK_BASIC_REASON) == CardMoveReason::S_REASON_DISCARD) {
                ServerPlayer *from = (ServerPlayer *)move.from;
                QVariantList dis = from->tag["PanqinRecord"].toList();
                int i = 0;
                foreach (int card_id, move.card_ids) {
                    if (!dis.contains(QVariant(card_id))) {
                        if (move.from_places[i] == Player::PlaceHand || move.from_places[i] == Player::PlaceEquip)
                            dis << card_id;
                    }
                    i++;
                }
                from->tag["PanqinRecord"] = dis;
            }
        } else {
            PhaseChangeStruct change = data.value<PhaseChangeStruct>();
            if (change.from != Player::Play && change.from != Player::Discard) return false;
            player->tag.remove("PanqinRecord");
        }
        return false;
    }
};

JuesiCard::JuesiCard()
{
}

bool JuesiCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && to_select != Self && Self->inMyAttackRange(to_select);
}

void JuesiCard::onEffect(CardEffectStruct &effect) const
{
    if (effect.to->isDead() || !effect.to->canDiscard(effect.to, "he")) return;

    Room *room = effect.from->getRoom();
    effect.to->tag["juesiSource"] = QVariant::fromValue(effect.from);
    const Card *c = room->askForDiscard(effect.to, "juesi", 1, 1, false, true);
    effect.to->tag.remove("juesiSource");
    if (!c) return;
    c = Sanguosha->getCard(c->getSubcards().first());
    if (!c->isKindOf("Slash") && effect.from->isAlive() && effect.from->getHp() <= effect.to->getHp()) {
        Duel *duel = new Duel(Card::NoSuit, 0);
        duel->setSkillName("_juesi");
        if (!duel->isAvailable(effect.from) || effect.from->isCardLimited(duel, Card::MethodUse) || effect.from->isProhibited(effect.to, duel)) return;
        duel->setFlags("YUANBEN");
        room->useCard(CardUseStruct(duel, effect.from, effect.to), true);
    }
}

class Juesi : public OneCardViewAsSkill
{
public:
    Juesi() : OneCardViewAsSkill("juesi")
    {
        filter_pattern = "Slash";
    }

    const Card *viewAs(const Card *originalcard) const
    {
        JuesiCard *c = new JuesiCard;
        c->addSubcard(originalcard->getId());
        return c;
    }
};

class Zhenlve : public TriggerSkill
{
public:
    Zhenlve() : TriggerSkill("zhenlve")
    {
        events << CardUsed << TrickCardCanceling;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == TrickCardCanceling) {
            CardEffectStruct effect = data.value<CardEffectStruct>();
            return effect.card->isNDTrick()&&effect.from&&effect.from->isAlive()&&effect.from->hasSkill(this);
        } else {
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card->isNDTrick() || !player->hasSkill(this)) return false;
            room->sendCompulsoryTriggerLog(player, objectName(), true, true);
        }
        return false;
    }
};

class ZhenlvePro : public ProhibitSkill
{
public:
    ZhenlvePro() : ProhibitSkill("#zhenlve-pro")
    {
    }

    bool isProhibited(const Player *, const Player *to, const Card *card, const QList<const Player *> &) const
    {
        return to->hasSkill("zhenlve") && card->isKindOf("DelayedTrick");
    }
};

JianshuCard::JianshuCard()
{
    will_throw = false;
    handling_method = Card::MethodNone;
}

bool JianshuCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    if (to_select == Self || targets.length() >= 2) return false;
    if (targets.isEmpty()) return true;
    if (targets.length() == 1)
        return targets.first()->inMyAttackRange(to_select);
    return false;
}

bool JianshuCard::targetsFeasible(const QList<const Player *> &targets, const Player *) const
{
    return targets.length() == 2;
}

void JianshuCard::onUse(Room *room, CardUseStruct &card_use) const
{
    CardUseStruct use = card_use;
    QVariant data = QVariant::fromValue(use);
    RoomThread *thread = room->getThread();

    thread->trigger(PreCardUsed, room, card_use.from, data);
    use = data.value<CardUseStruct>();

    LogMessage log;
    log.from = card_use.from;
    log.to << card_use.to;
    log.type = "#UseCard";
    log.card_str = toString();
    room->sendLog(log);

    thread->trigger(CardUsed, room, card_use.from, data);
    use = data.value<CardUseStruct>();
    thread->trigger(CardFinished, room, card_use.from, data);
}

void JianshuCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const
{
    room->doSuperLightbox(source, "jianshu");

    room->removePlayerMark(source, "@jianshuMark");

    ServerPlayer *a = targets.first();
    ServerPlayer *b = targets.last();
    if (a->isDead() || (b != NULL && b->isDead())) return;

    CardMoveReason reason(CardMoveReason::S_REASON_GIVE, source->objectName(), a->objectName(), "jianshu", QString());
    room->obtainCard(a, this, reason, true);

    if (a->isDead() || !b || b->isDead() || !a->canPindian(b, false)) return;

    room->doAnimate(1, a->objectName(), b->objectName());
    int pindian = a->pindianInt(b, "jianshu");

    ServerPlayer *winner = NULL;
    QList<ServerPlayer *> losers;

    if (pindian == 1) {
        winner = a;
        losers << b;
    } else if (pindian == -1) {
        winner = b;
        losers << a;
    } else if (pindian == 0) {
        losers << a << b;
        //if (a == b)
            //losers.removeOne(a);
    }

    if (winner != NULL) {
        if (!winner->isDead())
            room->askForDiscard(winner, "jianshu", 2, 2, false, true);
    }

    if (losers.isEmpty()) return;
    room->sortByActionOrder(losers);
    foreach (ServerPlayer *p, losers) {
        if (p->isAlive())
            room->loseHp(HpLostStruct(p, 1, "jianshu", source));
    }
}

class Jianshu : public OneCardViewAsSkill
{
public:
    Jianshu() : OneCardViewAsSkill("jianshu")
    {
        filter_pattern = ".|black|.|hand";
        frequency = Limited;
        limit_mark = "@jianshuMark";
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getMark("@jianshuMark") > 0;
    }

    const Card *viewAs(const Card *originalCard) const
    {
        JianshuCard *c = new JianshuCard;
        c->addSubcard(originalCard);
        return c;
    }
};

class Yongdi : public PhaseChangeSkill
{
public:
    Yongdi() : PhaseChangeSkill("yongdi")
    {
        frequency = Limited;
        limit_mark = "@yongdiMark";
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::RoundStart || player->getMark("@yongdiMark") <= 0) return false;

        QList<ServerPlayer *> males;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->isMale())
                males << p;
        }
        if (males.isEmpty()) return false;

        ServerPlayer *male = room->askForPlayerChosen(player, males, objectName(), "@yongdi-invoke", true, true);
        if (!male) return false;

        room->broadcastSkillInvoke(objectName());
        room->doSuperLightbox(player, "yongdi");
        room->removePlayerMark(player, "@yongdiMark");

        room->gainMaxHp(male, 1, objectName());
        room->recover(male, RecoverStruct("yongdi", player));

        QStringList skills;

        foreach (const Skill *skill, male->getGeneral()->getVisibleSkillList()) {
            if (skill->isLordSkill() && !male->hasLordSkill(skill, true) && !skills.contains(skill->objectName()))
                skills << skill->objectName();
        }

        if (male->getGeneral2()) {
            foreach (const Skill *skill, male->getGeneral2()->getVisibleSkillList()) {
                if (skill->isLordSkill() && !male->hasLordSkill(skill, true) && !skills.contains(skill->objectName()))
                    skills << skill->objectName();
            }
        }

        if (skills.isEmpty()) return false;
        room->handleAcquireDetachSkills(male, skills);
        return false;
    }
};

LizhanCard::LizhanCard()
{
}

bool LizhanCard::targetFilter(const QList<const Player *> &, const Player *to_select, const Player *) const
{
    return to_select->isWounded();
}

void LizhanCard::use(Room *room, ServerPlayer *, QList<ServerPlayer *> &targets) const
{
    room->drawCards(targets, 1, "lizhan");
}

class LizhanVS : public ZeroCardViewAsSkill
{
public:
    LizhanVS() : ZeroCardViewAsSkill("lizhan")
    {
        response_pattern = "@@lizhan";
    }

    const Card *viewAs() const
    {
        return new LizhanCard;
    }
};

class Lizhan : public TriggerSkill
{
public:
    Lizhan() : TriggerSkill("lizhan")
    {
        events << EventPhaseChanging;
        view_as_skill = new LizhanVS;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            if (p->isWounded()) {
				room->askForUseCard(player, "@@lizhan", "@lizhan");
                break;
            }
        }
        return false;
    }
};

WeikuiCard::WeikuiCard()
{
}

bool WeikuiCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && to_select != Self && !to_select->isKongcheng();
}

void WeikuiCard::onEffect(CardEffectStruct &effect) const
{
    Room *room = effect.from->getRoom();
    room->loseHp(HpLostStruct(effect.from, 1, "weikui", effect.from));
    if (effect.from->isDead() || effect.to->isDead() || effect.to->isKongcheng()) return;

    QList<int> dis;
    bool has_jink = false;
    foreach (const Card *c, effect.to->getCards("h")) {
        if (c->isKindOf("Jink")) has_jink = true;
        if (effect.from->canDiscard(effect.to, c->getEffectiveId()))
            dis << c->getEffectiveId();
    }
    room->doGongxin(effect.from, effect.to, dis, "weikui");

    if (has_jink) {
        Slash *slash = new Slash(Card::NoSuit, 0);
        slash->setSkillName("_weikui");
        slash->deleteLater();
        if (effect.from->canSlash(effect.to, slash, false))
            room->useCard(CardUseStruct(slash, effect.from, effect.to), false);
        room->setPlayerMark(effect.from, effect.to->objectName() +"weikuibf-Clear", 1);
    } else {
        if (!effect.from->canDiscard(effect.to, "h")) return;
        int id = room->askForCardChosen(effect.from, effect.to, "h", "weikui", true, Card::MethodDiscard);
        room->throwCard(id, effect.to, effect.from);
    }
}

class Weikui : public ZeroCardViewAsSkill
{
public:
    Weikui() : ZeroCardViewAsSkill("weikui")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("WeikuiCard");
    }

    const Card *viewAs() const
    {
        return new WeikuiCard;
    }
};

class WeikuiBf : public DistanceSkill
{
public:
    WeikuiBf() : DistanceSkill("#weikuibf")
    {
    }

    int getFixed(const Player *from, const Player *to) const
    {
        if (from->hasSkill(this)&&from->getMark(to->objectName()+"weikuibf-Clear")>0)
            return 1;
        return 0;
    }
};

LihunCard::LihunCard()
{
    mute = true;
}

bool LihunCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && to_select->isMale() && to_select != Self;
}

void LihunCard::onEffect(CardEffectStruct &effect) const
{
    Room *room = effect.from->getRoom();
    effect.to->setFlags("LihunTarget");
    effect.from->setFlags("LihunSource");// for ai
    effect.from->turnOver();
    room->broadcastSkillInvoke("lihun", 1);
    DummyCard dummy_card(effect.to->handCards());

    try {
        if (!effect.to->isKongcheng()) {
            CardMoveReason reason(CardMoveReason::S_REASON_TRANSFER, effect.from->objectName(),
                effect.to->objectName(), "lihun", QString());
            room->moveCardTo(&dummy_card, effect.to, effect.from, Player::PlaceHand, reason, false);
        }
        effect.from->setFlags("-LihunSource");
    }catch (TriggerEvent triggerEvent) {
        if (triggerEvent == TurnBroken || triggerEvent == StageChange) {
            effect.from->setFlags("-LihunSource");
            effect.to->setFlags("-LihunTarget");
        }
        throw triggerEvent;
    }
}

class LihunSelect : public OneCardViewAsSkill
{
public:
    LihunSelect() : OneCardViewAsSkill("lihun")
    {
        filter_pattern = ".!";
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->canDiscard(player, "he") && !player->hasUsed("LihunCard");
    }

    const Card *viewAs(const Card *originalCard) const
    {
        LihunCard *card = new LihunCard;
        card->addSubcard(originalCard);
        return card;
    }
};

class Lihun : public TriggerSkill
{
public:
    Lihun() : TriggerSkill("lihun")
    {
        events << EventPhaseStart << EventPhaseEnd;
        view_as_skill = new LihunSelect;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->hasUsed("LihunCard");
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *diaochan, QVariant &) const
    {
        if (triggerEvent == EventPhaseEnd && diaochan->getPhase() == Player::Play) {
            ServerPlayer *target = NULL;
            foreach (ServerPlayer *other, room->getOtherPlayers(diaochan)) {
                if (other->hasFlag("LihunTarget")) {
                    other->setFlags("-LihunTarget");
                    target = other;
                    break;
                }
            }

            if (!target || target->getHp() < 1 || diaochan->isNude())
                return false;

            room->broadcastSkillInvoke(objectName(), 2);
            const Card *to_goback = room->askForExchange(diaochan, objectName(), target->getHp(), target->getHp(), true, "LihunGoBack");

            CardMoveReason reason(CardMoveReason::S_REASON_GIVE, diaochan->objectName(),
                target->objectName(), objectName(), QString());
            room->moveCardTo(to_goback, diaochan, target, Player::PlaceHand, reason);
        } else if (triggerEvent == EventPhaseStart && diaochan->getPhase() == Player::NotActive) {
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (p->hasFlag("LihunTarget"))
                    p->setFlags("-LihunTarget");
            }
        }

        return false;
    }
};

class Chongzhen : public TriggerSkill
{
public:
    Chongzhen() : TriggerSkill("chongzhen")
    {
        events << CardResponded << CardUsed;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == CardResponded) {
            CardResponseStruct resp = data.value<CardResponseStruct>();
            if (resp.m_card->getSkillName() == "longdan"
                && resp.m_who && !resp.m_who->isKongcheng()) {
                if (player->askForSkillInvoke(this, QVariant::fromValue(resp.m_who))) {
                    room->broadcastSkillInvoke("chongzhen", 1);
                    int card_id = room->askForCardChosen(player, resp.m_who, "h", objectName());
                    CardMoveReason reason(CardMoveReason::S_REASON_EXTRACTION, player->objectName());
                    room->obtainCard(player, Sanguosha->getCard(card_id), reason, false);
                }
            }
        } else {
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->getSkillName() == "longdan") {
                foreach (ServerPlayer *p, use.to) {
                    if (p->isKongcheng()) continue;
                    if (player->askForSkillInvoke(this, QVariant::fromValue(p))) {
                        room->broadcastSkillInvoke("chongzhen", 2);
                        int card_id = room->askForCardChosen(player, p, "h", objectName());
                        CardMoveReason reason(CardMoveReason::S_REASON_EXTRACTION, player->objectName());
                        room->obtainCard(player, Sanguosha->getCard(card_id), reason, false);
                    }
                }
				if(use.to.isEmpty()&&use.who&&use.who!=player&&!use.who->isKongcheng()){
                    if (player->askForSkillInvoke(this, QVariant::fromValue(use.who))) {
                        room->broadcastSkillInvoke("chongzhen", 2);
                        int card_id = room->askForCardChosen(player, use.who, "h", objectName());
                        CardMoveReason reason(CardMoveReason::S_REASON_EXTRACTION, player->objectName());
                        room->obtainCard(player, Sanguosha->getCard(card_id), reason, false);
                    }
				}
            }
        }
        return false;
    }
};





OLSpPackage::OLSpPackage()
    : Package("OLSp")
{
    General *jsp_sunshangxiang = new General(this, "jsp_sunshangxiang", "shu", 3, false); // JSP 001
    jsp_sunshangxiang->addSkill(new Liangzhu);
    jsp_sunshangxiang->addSkill(new Fanxiang);

    General *jsp_machao = new General(this, "jsp_machao", "qun"); // JSP 002
    jsp_machao->addSkill(new Zhuiji);
    jsp_machao->addSkill(new Cihuai);

    General *jsp_guanyu = new General(this, "jsp_guanyu", "wei"); // JSP 003
    jsp_guanyu->addSkill("wusheng");
    jsp_guanyu->addSkill(new JspDanqi);
    jsp_guanyu->addRelateSkill("nuzhan");
    skills << new Nuzhan;

    General *sp_guanyu = new General(this, "sp_guanyu", "wei", 4); // SP 007
    sp_guanyu->addSkill("wusheng");
    sp_guanyu->addSkill(new Danji);

    General *jsp_jiangwei = new General(this, "jsp_jiangwei", "wei");
    jsp_jiangwei->addSkill(new Kunfen);
    jsp_jiangwei->addSkill(new Fengliang);

    General *jsp_zhaoyun = new General(this, "jsp_zhaoyun", "qun", 3);
    jsp_zhaoyun->addSkill(new ChixinTrigger);
    jsp_zhaoyun->addSkill(new ChixinTargetMod);
    jsp_zhaoyun->addSkill(new Suiren);
    jsp_zhaoyun->addSkill("yicong");
    related_skills.insertMulti("chixin", "#chixin-target");

    General *bgm_zhaoyun = new General(this, "bgm_zhaoyun", "qun", 3); // *SP 001
    bgm_zhaoyun->addSkill("longdan");
    bgm_zhaoyun->addSkill(new Chongzhen);

    General *jsp_huangyy = new General(this, "jsp_huangyueying", "qun", 3, false);
    jsp_huangyy->addSkill(new Jiqiao);
    jsp_huangyy->addSkill(new Linglong);
    jsp_huangyy->addSkill(new LinglongMax);
    jsp_huangyy->addSkill(new LinglongTrigger);
    related_skills.insertMulti("linglong", "#linglong-horse");
    related_skills.insertMulti("linglong", "#linglong");
    addMetaObject<JiqiaoCard>();

    General *new_sppangde = new General(this, "new_sppangde", "wei", 4);
    new_sppangde->addSkill(new Juesi);
    new_sppangde->addSkill("mashu");
    addMetaObject<JuesiCard>();

    General *ol_caiwenji = new General(this, "ol_caiwenji", "wei", 3, false);
    ol_caiwenji->addSkill(new Chenqing);
    ol_caiwenji->addSkill(new Mozhi);
    ol_caiwenji->addSkill(new MozhiRecord);
    related_skills.insertMulti("mozhi", "#mozhi-record");

    General *caiwenji2 = new General(this, "ol_ii_caiwenji", "wei", 3, false);
    caiwenji2->addSkill(new OlChenqing);
    caiwenji2->addSkill("mozhi");

    General *new_sp_jiaxu = new General(this, "new_sp_jiaxu", "wei", 3);
    new_sp_jiaxu->addSkill(new Zhenlve);
    new_sp_jiaxu->addSkill(new ZhenlvePro);
    new_sp_jiaxu->addSkill(new Jianshu);
    new_sp_jiaxu->addSkill(new Yongdi);
    related_skills.insertMulti("zhenlve", "#zhenlve-pro");
    addMetaObject<JianshuCard>();

    General *sp_caoren = new General(this, "sp_caoren", "wei", 4);
    sp_caoren->addSkill(new Lizhan);
    sp_caoren->addSkill(new Weikui);
    sp_caoren->addSkill(new WeikuiBf);
    related_skills.insertMulti("weikui", "#weikuibf");
    addMetaObject<LizhanCard>();
    addMetaObject<WeikuiCard>();

    General *bgm_diaochan = new General(this, "bgm_diaochan", "qun", 3, false); // *SP 002
    bgm_diaochan->addSkill(new Lihun);
    bgm_diaochan->addSkill("biyue");
    addMetaObject<LihunCard>();


    General *wanglang = new General(this, "wanglang", "wei", 3);
    wanglang->addSkill(new Gushe);
    wanglang->addSkill(new Jici);
    addMetaObject<GusheCard>();

    General *sp_pangtong = new General(this, "sp_pangtong", "wu", 3);
    sp_pangtong->addSkill(new Guolun);
    sp_pangtong->addSkill(new Songsang);
    sp_pangtong->addRelateSkill("zhanji");
    addMetaObject<GuolunCard>();
    skills << new Zhanji;

    General *sp_zhangliao = new General(this, "sp_zhangliao", "qun", 4);
    sp_zhangliao->addSkill(new Mubing);
    sp_zhangliao->addSkill(new Ziqu);
    sp_zhangliao->addSkill(new Diaoling);
    sp_zhangliao->addSkill(new DiaolingRecord);
    related_skills.insertMulti("diaoling", "#diaoling-record");
    addMetaObject<MubingCard>();
    addMetaObject<ZiquCard>();

    General *sp_menghuo = new General(this, "sp_menghuo", "qun", 4);
    sp_menghuo->addSkill(new Manwang);
    addMetaObject<ManwangCard>();
    skills << new Panqin << new PanqinRecord;
    related_skills.insertMulti("panqin", "#panqin");









}
ADD_PACKAGE(OLSp)


class Kangkai : public TriggerSkill
{
public:
    Kangkai() : TriggerSkill("kangkai")
    {
        events << TargetConfirmed;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.card->isKindOf("Slash")) {
            foreach (ServerPlayer *to, use.to) {
                if (!player->isAlive()) break;
                if (player->distanceTo(to) <= 1 && TriggerSkill::triggerable(player)) {
                    player->tag["KangkaiSlash"] = data;
                    bool will_use = room->askForSkillInvoke(player, objectName(), QVariant::fromValue(to));
                    player->tag.remove("KangkaiSlash");
                    if (!will_use) continue;

                    room->broadcastSkillInvoke(objectName());

                    player->drawCards(1, "kangkai");
                    if (!player->isNude() && player != to) {
                        const Card *card = NULL;
                        if (player->getCardCount() > 1) {
                            card = room->askForCard(player, "..!", "@kangkai-give:" + to->objectName(), data, Card::MethodNone);
                            if (!card)
                                card = player->getCards("he").at(qrand() % player->getCardCount());
                        } else {
                            Q_ASSERT(player->getCardCount() == 1);
                            card = player->getCards("he").first();
                        }
                        CardMoveReason r(CardMoveReason::S_REASON_GIVE, player->objectName(), objectName(), QString());
                        room->obtainCard(to, card, r);
                        if (card->getTypeId() == Card::TypeEquip && room->getCardOwner(card->getEffectiveId()) == to && !to->isLocked(card)) {
                            to->tag["KangkaiSlash"] = data;
                            to->tag["KangkaiGivenCard"] = QVariant::fromValue(card);
                            bool will_use = room->askForSkillInvoke(to, "kangkai_use", "use");
                            to->tag.remove("KangkaiSlash");
                            to->tag.remove("KangkaiGivenCard");
                            if (will_use)
                                room->useCard(CardUseStruct(card, to, to));
                        }
                    }
                }
            }
        }
        return false;
    }
};

class Meibu : public TriggerSkill
{
public:
    Meibu() : TriggerSkill("meibu")
    {
        events << EventPhaseStart << EventPhaseChanging;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == EventPhaseStart && player->getPhase() == Player::Play) {
            foreach (ServerPlayer *sunluyu, room->getOtherPlayers(player)) {
                if (!player->inMyAttackRange(sunluyu) && TriggerSkill::triggerable(sunluyu) && room->askForSkillInvoke(sunluyu, objectName())) {
                    room->broadcastSkillInvoke(objectName());
                    if (!player->hasSkill("#meibu-filter", true)) {
                        room->acquireSkill(player, "#meibu-filter", false);
                        room->filterCards(player, player->getCards("he"), false);
                    }
                    QVariantList sunluyus = player->tag[objectName()].toList();
                    sunluyus << QVariant::fromValue(sunluyu);
                    player->tag[objectName()] = sunluyus;
                    room->insertAttackRangePair(player, sunluyu);
                }
            }
        } else if (triggerEvent == EventPhaseChanging) {
            PhaseChangeStruct change = data.value<PhaseChangeStruct>();
            if (change.to != Player::NotActive) return false;

            QVariantList sunluyus = player->tag[objectName()].toList();
            foreach (QVariant sunluyu, sunluyus) {
                ServerPlayer *s = sunluyu.value<ServerPlayer *>();
                room->removeAttackRangePair(player, s);
            }
            room->detachSkillFromPlayer(player, "#meibu-filter");

            player->tag[objectName()] = QVariantList();

            room->filterCards(player, player->getCards("he"), true);
        }
        return false;
    }

    int getEffectIndex(const ServerPlayer *, const Card *card) const
    {
        if (card->isKindOf("Slash"))
            return -2;
        return -1;
    }
};

class Mumu : public TriggerSkill
{
public:
    Mumu() : TriggerSkill("mumu")
    {
        events << EventPhaseStart;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (player->getPhase() == Player::Finish && player->getMark("damage_point_play_phase") == 0) {
            QList<ServerPlayer *> weapon_players, armor_players;
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (p->getWeapon() && player->canDiscard(p, p->getWeapon()->getEffectiveId()))
                    weapon_players << p;
                if (p != player && p->getArmor())
                    armor_players << p;
            }
            QStringList choices;
            choices << "cancel";
            if (!armor_players.isEmpty()) choices.prepend("armor");
            if (!weapon_players.isEmpty()) choices.prepend("weapon");
            if (choices.length() == 1) return false;
            QString choice = room->askForChoice(player, objectName(), choices.join("+"));
            if (choice == "cancel") {
                return false;
            } else {
                room->notifySkillInvoked(player, objectName());
                if (choice == "weapon") {
                    room->broadcastSkillInvoke(objectName(), 1);
                    ServerPlayer *victim = room->askForPlayerChosen(player, weapon_players, objectName(), "@mumu-weapon");
                    room->throwCard(victim->getWeapon(), victim, player);
                    player->drawCards(1, objectName());
                } else {
                    room->broadcastSkillInvoke(objectName(), 2);
                    ServerPlayer *victim = room->askForPlayerChosen(player, armor_players, objectName(), "@mumu-armor");
                    int equip = victim->getArmor()->getEffectiveId();
                    QList<CardsMoveStruct> exchangeMove;
                    CardsMoveStruct move1(equip, player, Player::PlaceEquip, CardMoveReason(CardMoveReason::S_REASON_ROB, player->objectName()));
                    exchangeMove.push_back(move1);
                    if (player->getArmor()) {
                        CardsMoveStruct move2(player->getArmor()->getEffectiveId(), NULL, Player::DiscardPile,
                            CardMoveReason(CardMoveReason::S_REASON_CHANGE_EQUIP, player->objectName()));
                        exchangeMove.push_back(move2);
                    }
                    room->moveCardsAtomic(exchangeMove, true);
                }
            }
        }
        return false;
    }
};

LiluCard::LiluCard()
{
    mute = true;
    will_throw = false;
    handling_method = Card::MethodNone;
}

void LiluCard::onUse(Room *room, CardUseStruct &card_use) const
{
    int mark = card_use.from->getMark("&lilu");
    int n = subcardsLength();
    room->setPlayerMark(card_use.from, "&lilu", n);
    room->giveCard(card_use.from, card_use.to.first(), this, "lilu");
    if (card_use.from->isAlive() && n > mark && mark > 0) {
        room->gainMaxHp(card_use.from, 1, "lilu");
        room->recover(card_use.from, RecoverStruct("lilu", card_use.from));
    }
}

class LiluVS : public ViewAsSkill
{
public:
    LiluVS() : ViewAsSkill("lilu")
    {
        response_pattern = "@@lilu!";
    }

    bool viewFilter(const QList<const Card *> &, const Card *to_select) const
    {
        return !to_select->isEquipped();
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (cards.isEmpty()) return NULL;
        LiluCard *c = new LiluCard;
        c->addSubcards(cards);
        return c;
    }
};

class Lilu : public PhaseChangeSkill
{
public:
    Lilu() : PhaseChangeSkill("lilu")
    {
        view_as_skill = new LiluVS;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Draw) return false;
        if (!player->askForSkillInvoke(this)) return false;
        room->broadcastSkillInvoke(objectName());
        int draw = qMin(player->getMaxHp(), 5) - player->getHandcardNum();
        if (draw > 0)
            player->drawCards(draw, objectName());
        if (player->isKongcheng()) return true;
        if (!room->askForUseCard(player, "@@lilu!", "@lilu", -1, Card::MethodNone)) {
            room->setPlayerMark(player, "&lilu", 1);
            ServerPlayer *to = room->getOtherPlayers(player).at(qrand() % room->getOtherPlayers(player).length());
            int id = player->getRandomHandCardId();
            room->giveCard(player, to, QList<int>() << id, objectName());
        }
        return true;
    }
};

class Yizhengc : public PhaseChangeSkill
{
public:
    Yizhengc() : PhaseChangeSkill("yizhengc")
    {
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Finish) return false;
        ServerPlayer *target = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@yizhengc-invoke", true, true);
        if (!target) return false;
        room->broadcastSkillInvoke(objectName());
        room->addPlayerMark(target, "&yizhengc+#" + player->objectName());
        return false;
    }
};

class YizhengcEffect : public TriggerSkill
{
public:
    YizhengcEffect() : TriggerSkill("#yizhengc")
    {
        events << EventPhaseStart << PreHpRecover << DamageCaused;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    int Yizhengnum(ServerPlayer *player) const
    {
        Room *room = player->getRoom();
        int num = 0;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->isAlive() && p->hasSkill("yizhengc") && p->getMaxHp() > player->getMaxHp() &&
                    player->getMark("&yizhengc+#" + p->objectName()) > 0) {
                room->sendCompulsoryTriggerLog(p, "yizhengc", true, true);
                room->loseMaxHp(p, 1, "yizhengc");
                num++;
            }
        }
        return num;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() != Player::RoundStart) return false;
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (p->getMark("&yizhengc+#" + player->objectName()) > 0)
                    room->setPlayerMark(p, "&yizhengc+#" + player->objectName(), 0);
            }
        } else if (event == PreHpRecover) {
            if (player->isDead()) return false;
            RecoverStruct recover = data.value<RecoverStruct>();
            int num = Yizhengnum(player) + qMin(recover.recover, player->getMaxHp() - player->getHp());
            num = qMin(num, player->getMaxHp() - player->getHp());
            if (num <= 0 || num == recover.recover) return false;
            recover.recover = num;
            data = QVariant::fromValue(recover);
        } else {
            if (player->isDead()) return false;
            int num = Yizhengnum(player);
            if (num <= 0) return false;
            DamageStruct damage = data.value<DamageStruct>();
            damage.damage += num;
            data = QVariant::fromValue(damage);
        }
        return false;
    }
};

class Wanwei : public TriggerSkill
{
public:
    Wanwei() : TriggerSkill("wanwei")
    {
        events << CardsMoveOneTime;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!room->hasCurrent() || player->getMark("wanwei-Clear") > 0) return false;
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (move.from == player && move.from_places.contains(Player::PlaceHand)
            && ((move.reason.m_reason == CardMoveReason::S_REASON_DISMANTLE
            && move.reason.m_playerId != move.reason.m_targetId)
            || (move.to && move.to != move.from && move.to_place == Player::PlaceHand
            && move.reason.m_reason != CardMoveReason::S_REASON_GIVE
            && move.reason.m_reason != CardMoveReason::S_REASON_SWAP))) {

            if (!player->askForSkillInvoke(this, data)) return false;
            room->broadcastSkillInvoke(this);
            room->addPlayerMark(player, "wanwei-Clear");

            room->fillAG(move.card_ids, player);
            int id = room->askForAG(player, move.card_ids, false, objectName());
            room->clearAG(player);
            const Card *card = Sanguosha->getCard(id);

            QList<int> same_names;
            foreach (int id, room->getDrawPile()) {
                const Card *c = Sanguosha->getCard(id);
                if (c->sameNameWith(card))
                    same_names << id;
            }

            if (same_names.isEmpty()) {
                LogMessage log;
                log.type = "#WanweiDraw";
                log.from = player;
                log.arg = card->objectName();
                room->sendLog(log);
                player->drawCards(1, objectName());
            } else {
                int get = same_names.at(qrand() % same_names.length());
                room->obtainCard(player, get, false);
            }
        }
        return false;
    }
};

class Yuejian : public TriggerSkill
{
public:
    Yuejian() : TriggerSkill("yuejian")
    {
        events << BeforeCardsMove;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!room->hasCurrent() || player->getMark("yuejian-Clear") >= 2 || player->isKongcheng()) return false;
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (move.from_places.contains(Player::PlaceTable) && move.to_place == Player::DiscardPile
            && (move.reason.m_reason == CardMoveReason::S_REASON_USE || move.reason.m_reason == CardMoveReason::S_REASON_LETUSE)) {

            CardUseStruct use = move.reason.m_useStruct;
            if (!use.card || use.card->isKindOf("SkillCard") || !use.from || use.from == player || !use.to.contains(player)) return false;
            if (!player->askForSkillInvoke(this, QVariant::fromValue(use))) return false;
            room->broadcastSkillInvoke(this);
            room->addPlayerMark(player, "yuejian-Clear");

            room->showAllCards(player);
            if (!use.card->hasSuit() || !room->CardInTable(use.card)) return false;
            Card::Suit suit = use.card->getSuit();
            foreach (const Card *c, player->getHandcards()) {
                if (c->getSuit() == suit)
                    return false;
            }

            QList<int> subcards;
            if (use.card->isVirtualCard())
                subcards = use.card->getSubcards();
            else
                subcards << use.card->getEffectiveId();
            if (!subcards.isEmpty()) {
                move.removeCardIds(subcards);
                data = QVariant::fromValue(move);
            }

            room->obtainCard(player, use.card);
        }
        return false;
    }
};

class Shiyuan : public TriggerSkill
{
public:
    Shiyuan() : TriggerSkill("shiyuan")
    {
        events << TargetConfirmed;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!room->hasCurrent()) return false;
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.card->isKindOf("SkillCard")) return false;
        if (!use.from || use.from->isDead() || use.from == player || !use.to.contains(player)) return false;
        int n = 1;
        if (room->getCurrent()->getKingdom() == "qun" && player->hasLordSkill("yuwei"))
            n++;

        int from_hp = use.from->getHp();
        int player_hp = player->getHp();
        int draw_num = 3;

        if (from_hp > player_hp) {
            if (player->getMark("shiyuan_dayu-Clear") >= n) return false;
            room->addPlayerMark(player, "shiyuan_dayu-Clear");
        } else if (from_hp == player_hp) {
            if (player->getMark("shiyuan_dengyu-Clear") >= n) return false;
            draw_num = 2;
            room->addPlayerMark(player, "shiyuan_dengyu-Clear");
        } else {
            if (player->getMark("shiyuan_xiaoyu-Clear") >= n) return false;
            draw_num = 1;
            room->addPlayerMark(player, "shiyuan_xiaoyu-Clear");
        }

        room->sendCompulsoryTriggerLog(player, objectName(), true, true);
        player->drawCards(draw_num, objectName());
        return false;
    }
};

class SpDushi : public TriggerSkill
{
public:
    SpDushi() : TriggerSkill("spdushi")
    {
        events << Death;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->hasSkill(this);
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DeathStruct death = data.value<DeathStruct>();
        if (death.who != player)
            return false;

        ServerPlayer *target = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@spdushi-invoke", false, true);
        room->broadcastSkillInvoke(objectName());
        /*if (!target) {  askForPlayerChosen���Զ����ѡ��
            if (death.damage && death.damage->from && death.damage->from->isAlive())
                target = death.damage->from;
            else
                target = room->getOtherPlayers(player).at(qrand() % room->getOtherPlayers(player).length());
        }*/
        room->handleAcquireDetachSkills(target, "spdushi");
        return false;
    }
};

class SpDushiDying : public TriggerSkill
{
public:
    SpDushiDying() : TriggerSkill("#spdushi-dying")
    {
        events << AskForPeaches << PreventPeach << AfterPreventPeach;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    int getPriority(TriggerEvent event) const
    {
        if (event == AskForPeaches)
            return 7;
        return TriggerSkill::getPriority(event);
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == AskForPeaches) {
            if (player == room->getAllPlayers().first()) {
                DyingStruct dying = data.value<DyingStruct>();
                if (!dying.who->hasSkill("spdushi")) return false;
                room->sendCompulsoryTriggerLog(dying.who, "spdushi", true, true);
            }
        } else if (event == PreventPeach) {
            DyingStruct dying = data.value<DyingStruct>();
            if (dying.who->isAlive() && dying.who->hasSkill("spdushi") && player != dying.who) {
                player->setFlags("spdushi");
                room->addPlayerMark(player, "Global_PreventPeach");
            }
        } else {
            if (player->hasFlag("spdushi") && player->getMark("Global_PreventPeach") > 0) {
                player->setFlags("-spdushi");
                room->removePlayerMark(player, "Global_PreventPeach");
            }
        }
        return false;
    }
};

class SpDushiPro : public ProhibitSkill
{
public:
    SpDushiPro() : ProhibitSkill("#spdushi-pro")
    {
    }

    bool isProhibited(const Player *from, const Player *to, const Card *card, const QList<const Player *> &) const
    {
        return to->hasSkill("spdushi") && card->isKindOf("Peach") && to->hasFlag("Global_Dying") && from != to;
    }
};

class Zengou : public TriggerSkill
{
public:
    Zengou() : TriggerSkill("zengou")
    {
        events  << CardUsed;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == CardUsed) {
			CardUseStruct use = data.value<CardUseStruct>();
			if (!use.card->isKindOf("Jink")) return false;
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (player->isDead()) return false;
                if (p->isDead() || !p->hasSkill(this) || !p->inMyAttackRange(player)) continue;

                QStringList choices;
                foreach (const Card *c, p->getCards("he")) {
                    if (!c->isKindOf("BasicCard") && p->canDiscard(p, c->getEffectiveId())) {
                        choices << "discard=" + player->objectName();
                        break;
                    }
                }
                choices << "lose=" + player->objectName();
                choices << "cancel";

                QString choice = room->askForChoice(p, objectName(), choices.join("+"), data);
                if (choice == "cancel") continue;
				use.nullified_list << "_ALL_TARGETS";
				data = QVariant::fromValue(use);

                if (choice.startsWith("lose")) {
                    LogMessage log;
                    log.type = "#InvokeSkill";
                    log.from = p;
                    log.arg = objectName();
                    room->sendLog(log);
                    room->notifySkillInvoked(p, objectName());
                    p->peiyin(this);
                    room->loseHp(HpLostStruct(p, 1, objectName(), p));
                } else {
                    if (!room->askForCard(p, "^BasicCard", "@zengou-discard", data, objectName()))
                        continue;
                    else
                        p->peiyin(this);
                }
                if (p->isAlive() && room->CardInTable(use.card))
                    room->obtainCard(p, use.card);
            }
		} else if (event == CardResponded) {
			CardResponseStruct res = data.value<CardResponseStruct>();
			if (!res.m_isUse||!res.m_card->isKindOf("Jink")) return false;
			foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (player->isDead()) return false;
                if (p->isDead() || !p->hasSkill(this) || !p->inMyAttackRange(player)) continue;

                QStringList choices;
                foreach (const Card *c, p->getCards("he")) {
                    if (!c->isKindOf("BasicCard") && p->canDiscard(p, c->getEffectiveId())) {
                        choices << "discard=" + player->objectName();
                        break;
                    }
                }
                choices << "lose=" + player->objectName();
                choices << "cancel";

                QString choice = room->askForChoice(p, objectName(), choices.join("+"), data);
                if (choice == "cancel") continue;
				res.nullified = true;
				data = QVariant::fromValue(res);

                if (choice.startsWith("lose")) {
                    LogMessage log;
                    log.type = "#InvokeSkill";
                    log.from = p;
                    log.arg = objectName();
                    room->sendLog(log);
                    room->notifySkillInvoked(p, objectName());
                    p->peiyin(this);
                    room->loseHp(HpLostStruct(p, 1, objectName(), p));
                } else {
                    if (!room->askForCard(p, "^BasicCard", "@zengou-discard", data, objectName()))
                        continue;
                    else
                        p->peiyin(this);
                }
                if (p->isAlive() && room->CardInTable(res.m_card))
                    room->obtainCard(p, res.m_card);
            }

        }
        return false;
    }
};

class Zhangji : public PhaseChangeSkill
{
public:
    Zhangji() : PhaseChangeSkill("zhangji")
    {
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive() && target->getPhase() == Player::Finish;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (player->isDead()) return false;
            if (p->isDead() || !p->hasSkill(this)) continue;
            if (p->getMark("zhongzuo_damage-Clear") > 0) {
                if (p->askForSkillInvoke(this, "draw:" + player->objectName())) {
                    p->peiyin(this);
                    player->drawCards(2, objectName());
                }
            }
            if (p->isAlive() && player->isAlive() && p->getMark("zhongzuo_damaged-Clear") > 0 && player->canDiscard(player, "he")) {
                if (p->askForSkillInvoke(this, "discard:" + player->objectName())) {
                    p->peiyin(this);
                    room->askForDiscard(player, objectName(), 2, 2, false, true);
                }
            }
        }
        return false;
    }
};

class Kangge : public TriggerSkill
{
public:
    Kangge() : TriggerSkill("kangge")
    {
        events << EventPhaseStart << TurnStart << CardsMoveOneTime << Dying << Death;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == TurnStart) {
            if (!player->faceUp()) return false;
            if (player->getMark("kanggeRound-Keep") >= 2) return false;
            room->addPlayerMark(player, "kanggeRound-Keep");
        } else if (event == EventPhaseStart) {
            if (player->getMark("kanggeRound-Keep") != 1 || player->getPhase() != Player::RoundStart) return false;
            ServerPlayer *target = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@kangge-target", false, true);
            room->broadcastSkillInvoke(this);
            room->setPlayerMark(target, "&kangge+#" + player->objectName(), 1);
        } else if (event == Dying) {
            if (player->getMark("kangge_lun") > 0) return false;
            DyingStruct dying = data.value<DyingStruct>();
            if (dying.who->getMark("&kangge+#" + player->objectName()) <= 0) return false;
            if (!player->askForSkillInvoke(this, dying.who)) return false;
            room->broadcastSkillInvoke(this);
            room->addPlayerMark(player, "kangge_lun");
            int recover_num = qMin(1 - dying.who->getHp(), dying.who->getMaxHp() - dying.who->getHp());
            room->recover(dying.who, RecoverStruct(player, NULL, recover_num, "kangge"));
        } else if (event == Death) {
            DeathStruct death = data.value<DeathStruct>();
            if (death.who->getMark("&kangge+#" + player->objectName()) <= 0) return false;
            room->sendCompulsoryTriggerLog(player, this);
            player->throwAllHandCardsAndEquips();
            room->loseHp(HpLostStruct(player, 1, objectName(), player));
        } else {
            if (!room->hasCurrent() || player->getMark("kangge-Clear") > 0) return false;
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (!move.to || move.to->getMark("&kangge+#" + player->objectName()) <= 0 || move.to->hasFlag("CurrentPlayer")) return false;
            if (!move.from_places.contains(Player::DrawPile) || move.reason.m_reason != CardMoveReason::S_REASON_DRAW) return false;
            int num = 0;
            for (int i = 0; i < move.card_ids.length(); i++) {
                if (move.from_places.at(i) == Player::DrawPile)
                    num++;
            }
            num = qMin(num, 3);
            if (num <= 0) return false;
            room->sendCompulsoryTriggerLog(player, this);
            room->addPlayerMark(player, "kangge-Clear");
            player->drawCards(num, objectName());
        }
        return false;
    }
};

class Jielie : public TriggerSkill
{
public:
    Jielie() : TriggerSkill("jielie")
    {
        events << DamageInflicted;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (!damage.from || damage.from == player || damage.from->getMark("&kangge+#" + player->objectName()) > 0) return false;
        if (damage.damage <= 0) return false;
        player->tag["jielie_damage_data"] = data;
        bool invoke = player->askForSkillInvoke(this, "jielie:" + QString::number(damage.damage));
        player->tag.remove("jielie_damage_data");
        if (!invoke) return false;
        room->broadcastSkillInvoke(this);
        Card::Suit suit = room->askForSuit(player, objectName());
        LogMessage log;
        log.type = "#ChooseSuit";
        log.from = player;
        log.arg = Card::Suit2String(suit);
        room->sendLog(log);
        room->loseHp(HpLostStruct(player, damage.damage, objectName(), player));
        if (player->isDead()) return true;
        QList<int> list, get;
        foreach (int id, room->getDiscardPile()) {
            const Card *card = Sanguosha->getCard(id);
            if (card->getSuit() != suit) continue;
            list << id;
        }
        for (int i = 0; i < damage.damage; i++) {
            if (list.isEmpty()) break;
            int id = list.at(qrand() % list.length());
            list.removeOne(id);
            get << id;
        }
        if (get.isEmpty()) return true;
        DummyCard _get(get);
        room->obtainCard(player, &_get);
        return true;
    }
};

YujueCard::YujueCard(QString zhihu) : zhihu(zhihu)
{
    target_fixed = true;
}

void YujueCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    QStringList choices;
    for (int i = 0; i < 5; i++) {
        if (source->hasEquipArea(i))
            choices << QString::number(i);
    }
    if (choices.isEmpty()) return;

    QString choice = room->askForChoice(source, "yujue", choices.join("+"));
    source->throwEquipArea(choice.toInt());

    if (source->isDead()) return;

    QList<ServerPlayer *> targets;
    foreach (ServerPlayer *p, room->getOtherPlayers(source)) {
        if (p->isKongcheng()) continue;
        targets << p;
    }
    if (targets.isEmpty()) return;

    QString skill = "yujue";
    if (zhihu == "secondzhihu") skill = "secondyujue";
    ServerPlayer *target = room->askForPlayerChosen(source, targets, skill, "@yujue-invoke");
    room->doAnimate(1, source->objectName(), target->objectName());

    if (target->isKongcheng()) return;
    const Card *c = room->askForExchange(target, "yujue", 1, 1, false, "@yujue-give:" + source->objectName());
    CardMoveReason reason(CardMoveReason::S_REASON_GIVE, target->objectName(), source->objectName(), "yujue", QString());
    room->obtainCard(source, c, reason, false);

    if (target->isDead() || source->isDead()) return;
    if (target->hasSkill(zhihu, true)) return;

    QStringList names = source->tag[zhihu + "_names"].toStringList();
    if (!names.contains(target->objectName())) {
        names << target->objectName();
        source->tag[zhihu + "_names"] = names;
    }
    room->acquireSkill(target, zhihu);
}

class YujueVS : public ZeroCardViewAsSkill
{
public:
    YujueVS() : ZeroCardViewAsSkill("yujue")
    {
    }

    const Card *viewAs() const
    {
        return new YujueCard;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->hasEquipArea() && !player->hasUsed("YujueCard");
    }
};

class Yujue : public PhaseChangeSkill
{
public:
    Yujue() : PhaseChangeSkill("yujue")
    {
        view_as_skill = new YujueVS;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::RoundStart) return false;
        QStringList names = player->tag["zhihu_names"].toStringList();
        if (names.isEmpty()) return false;
        player->tag.remove("zhihu_names");
        QList<ServerPlayer *> targets;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (!names.contains(p->objectName())) continue;
            if (!p->hasSkill("zhihu", true)) continue;
            targets << p;
        }
        if (targets.isEmpty()) return false;
        room->sortByActionOrder(targets);
        foreach (ServerPlayer *p, targets) {
            if (p->isDead() || !p->hasSkill("zhihu", true)) continue;
            room->detachSkillFromPlayer(p, "zhihu");
        }
        return false;
    }
};

class Tuxing : public TriggerSkill
{
public:
    Tuxing() : TriggerSkill("tuxing")
    {
        events << ThrowEquipArea << DamageCaused;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == ThrowEquipArea) {
            if (!player->hasSkill(this)) return false;
            QVariantList areas = data.toList();
            for (int i = 0; i < areas.length(); i++) {
                room->sendCompulsoryTriggerLog(player, objectName(), true, true);
                room->gainMaxHp(player, 1, objectName());
                room->recover(player, RecoverStruct("tuxing", player));
            }
            if (player->hasEquipArea()) return false;
            room->loseMaxHp(player, 4, objectName());
            room->addPlayerMark(player, "&tuxing");
        } else {
            int mark = player->getMark("&tuxing");
            if (mark <= 0) return false;
            DamageStruct damage = data.value<DamageStruct>();
            LogMessage log;
            log.type = "#TuxingDamage";
            log.from = player;
            log.to << damage.to;
            log.arg = QString::number(damage.damage);
            log.arg2 = QString::number(damage.damage += mark);
            room->sendLog(log);
            room->notifySkillInvoked(player, objectName());
            room->broadcastSkillInvoke(this);

            data = QVariant::fromValue(damage);
        }
        return false;
    }
};

class Luochong : public TriggerSkill
{
public:
    Luochong() : TriggerSkill("luochong")
    {
        events << Damaged << EventPhaseStart;
    }

    static void changeLuochongTranslation(ServerPlayer *player)
    {
        QString chosen = player->property("SkillDescriptionRecord_luochong").toString(),
                remove = player->property("SkillDescriptionChoiceRecord1_luochong").toString();
        QStringList chosens = chosen.isEmpty() ? QStringList() : chosen.split("+"),
                removes = remove.isEmpty() ? QStringList() : remove.split("+");
        Room *room = player->getRoom();
        int type = 4;
        if (!chosens.isEmpty() && !removes.isEmpty())
            type = 3;
        if (!chosens.isEmpty() && removes.isEmpty())
            type = 1;
        if (chosens.isEmpty() && !removes.isEmpty())
            type = 2;
        room->changeTranslation(player, "luochong", type);
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (event == EventPhaseStart && player->getPhase() != Player::Start)
            return false;

        QString chosen = player->property("SkillDescriptionRecord_luochong").toString(),
                remove = player->property("SkillDescriptionChoiceRecord1_luochong").toString();
        QStringList chosens = chosen.isEmpty() ? QStringList() : chosen.split("+"),
                removes = remove.isEmpty() ? QStringList() : remove.split("+");
        if (chosens.length() >= 4 || removes.length() >= 4) return false;

        QStringList choices;
        if (!chosens.contains("luochong:recover") && !removes.contains("recover")) {
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (p->isWounded()) {
                    choices << "recover";
                    break;
                }
            }
        }
        if (!chosens.contains("luochong:lose") && !removes.contains("lose"))
            choices << "lose";
        if (!chosens.contains("luochong:discard") && !removes.contains("discard")) {
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (player->canDiscard(p, "he")) {
                    choices << "discard";
                    break;
                }
            }
        }
        if (!chosens.contains("luochong:draw") && !removes.contains("draw"))
            choices << "draw";
        if (choices.isEmpty()) return false;
        choices << "cancel";

        QString choice = room->askForChoice(player, objectName(), choices.join("+"));
        if (choice.isEmpty()) return false;
        chosens << "luochong:" + choice;
        room->setPlayerProperty(player, "SkillDescriptionRecord_luochong", chosens.join("+"));

        changeLuochongTranslation(player);

        QList<ServerPlayer *> players = room->getAlivePlayers();
        if (choice == "recover") {
            players.clear();
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (p->isWounded()) players << p;
            }
        } else if (choice == "discard") {
            players.clear();
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (player->canDiscard(p, "he")) players << p;
            }
        } else if (choice == "lose")
            players = room->getOtherPlayers(player);
        if (players.isEmpty()) return false;

        ServerPlayer *t = room->askForPlayerChosen(player, players, objectName(), "@luochong-" + choice, false, true);
        if (choice == "recover")
            room->recover(t, RecoverStruct("luochong", player));
        else if (choice == "lose")
            room->loseHp(HpLostStruct(t, 1, "luochong", player));
        else if (choice == "draw")
            t->drawCards(2, objectName());
        else {
            QList<int> cards;
            for (int i = 0; i < 2; ++i) {
                if (t->getCardCount()<=i) break;
                int id = room->askForCardChosen(player, t, "he", objectName(), false, Card::MethodDiscard, cards, i > 0);
                if (id < 0) break;
                cards << id;
            }
            if (!cards.isEmpty()) {
                DummyCard dummy(cards);
                room->throwCard(&dummy, t, player);
            }
        }
        return false;
    }
};

class LuochongClear : public TriggerSkill
{
public:
    LuochongClear() : TriggerSkill("#luochong")
    {
        events << RoundStart;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        room->setPlayerProperty(player, "SkillDescriptionRecord_luochong", QString());
        Luochong::changeLuochongTranslation(player);
        return false;
    }
};

class Aicheng : public TriggerSkill
{
public:
    Aicheng() : TriggerSkill("aicheng")
    {
        events << Dying;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DyingStruct dy = data.value<DyingStruct>();
        if (dy.who != player || !player->hasSkill("luochong", true)) return false;

        QString chosen = player->property("SkillDescriptionRecord_luochong").toString(),
                remove = player->property("SkillDescriptionChoiceRecord1_luochong").toString();
        QStringList chosens = chosen.isEmpty() ? QStringList() : chosen.split("+"),
                removes = remove.isEmpty() ? QStringList() : remove.split("+");
        if (chosens.length() >= 4 || removes.length() >= 4) return false;

        QStringList choices, all;
        all << "recover" << "lose" << "discard" << "draw";
        foreach (QString str, all) {
            if (!removes.contains(str))
                choices << str;
        }
        if (choices.isEmpty()) return false;

        room->sendCompulsoryTriggerLog(player, this);

        int num = qMin(1, player->getMaxHp()) - player->getHp();
        room->recover(player, RecoverStruct(player, NULL, num, "aicheng"));

        QString choice = room->askForChoice(player, objectName(), choices.join("+"));
        removes << choice;
        room->setPlayerProperty(player, "SkillDescriptionChoiceRecord1_luochong", removes.join("+"));

        Luochong::changeLuochongTranslation(player);

        LogMessage log;
        log.type = "#FumianFirstChoice";
        log.from = player;
        log.arg = "aicheng:" + choice;
        room->sendLog(log);
        return false;
    }
};

class QiaoliVS : public OneCardViewAsSkill
{
public:
    QiaoliVS() : OneCardViewAsSkill("qiaoli")
    {
        response_or_use = true;
    }

    bool viewFilter(const Card *to_select) const
    {
        int weapon = Self->getMark("qiaoliWeapon-PlayClear"), equip = Self->getMark("qiaoliEquip-PlayClear");
        if (weapon <= 0 && equip <= 0)
            return to_select->isKindOf("EquipCard");
        if (weapon > 0 && equip <= 0)
            return to_select->isKindOf("EquipCard") && !to_select->isKindOf("Weapon");
        if (equip > 0 && weapon <= 0)
            return to_select->isKindOf("Weapon");
        return false;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getMark("qiaoliWeapon-PlayClear") <= 0 || player->getMark("qiaoliEquip-PlayClear") <= 0;
    }

    const Card *viewAs(const Card *originalCard) const
    {
        Duel *duel = new Duel(originalCard->getSuit(), originalCard->getNumber());
        duel->addSubcard(originalCard);
        duel->setSkillName(objectName());
        return duel;
    }
};

class Qiaoli : public TriggerSkill
{
public:
    Qiaoli() : TriggerSkill("qiaoli")
    {
        events << PreCardUsed << Damage << EventPhaseStart;
        view_as_skill = new QiaoliVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    int getPriority(TriggerEvent triggerEvent) const
    {
        if (triggerEvent == PreCardUsed)
            return 5;
        return TriggerSkill::getPriority(triggerEvent);
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == PreCardUsed) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card->isKindOf("Duel") || use.card->getSkillName() != objectName()) return false;
            int id = use.card->getSubcards().first();
            const Card *c = Sanguosha->getCard(id);
            if (c->isKindOf("Weapon")) {
                room->addPlayerMark(player, "qiaoliWeapon-PlayClear");
                room->setCardFlag(use.card, "qiaoliUser_" + player->objectName());
            } else {
                room->addPlayerMark(player, "qiaoliEquip-PlayClear");
                room->addPlayerMark(player, "qiaoliEquip-Clear");
                use.no_respond_list << "_ALL_TARGETS";
                data =  QVariant::fromValue(use);
            }
        } else if (event == Damage) {
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.card->isKindOf("Duel") || damage.card->getSkillName() != objectName()) return false;
            if (damage.transfer || damage.chain) return false;

            ServerPlayer *user = NULL;
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (damage.card->hasFlag("qiaoliUser_" + p->objectName())) {
                    user = p;
                    break;
                }
            }
            if (!user || user->isDead()) return false;

            int id = damage.card->getSubcards().first();
            const Card *c = Sanguosha->getCard(id);
            if (!c->isKindOf("Weapon")) return false;
            const Weapon *weapon = qobject_cast<const Weapon *>(c->getRealCard());
            if (!weapon) return false;
            int range = weapon->getRange();
            if (range <= 0) return false;

            QList<int> draws = room->drawCardsList(user, range, objectName());
            QList<int> hands = user->handCards(), yijis;
            foreach (int id, draws) {
                if (hands.contains(id))
                    yijis << id;
            }
            if (yijis.isEmpty()) return false;

            QHash<ServerPlayer *, QStringList> hash;

            while (!yijis.isEmpty()) {
                if (user->isDead()) break;
                CardsMoveStruct yiji_move = room->askForYijiStruct(user, yijis, objectName(), false, false, true, -1,
                                            room->getOtherPlayers(user), CardMoveReason(), QString(), false, false);
                if (!yiji_move.to || yiji_move.card_ids.isEmpty()) break;

                QStringList id_strings = hash[(ServerPlayer *)yiji_move.to];
                foreach (int id, yiji_move.card_ids) {
                    id_strings << QString::number(id);
                    yijis.removeOne(id);
                }
                hash[(ServerPlayer *)yiji_move.to] = id_strings;
            }

            QList<CardsMoveStruct> moves;
            foreach (ServerPlayer *p, room->getOtherPlayers(user)) {
                if (p->isDead()) continue;
                QList<int> ids = StringList2IntList(hash[p]);
                if (ids.isEmpty()) continue;
                hash.remove(p);
                CardsMoveStruct move(ids, user, p, Player::PlaceHand, Player::PlaceHand,
                    CardMoveReason(CardMoveReason::S_REASON_GIVE, user->objectName(), p->objectName(), objectName(), QString()));
                moves.append(move);
            }
            if (!moves.isEmpty())
                room->moveCardsAtomic(moves, false);
        } else if (event == EventPhaseStart) {
            if (player->getPhase() != Player::Finish) return false;
            int mark = player->getMark("qiaoliEquip-Clear");
            for (int i = 0; i < mark; i++) {
                if (player->isDead()) break;

                QList<int> equips, card_ids = room->getDrawPile();
                foreach (int id, card_ids) {
                    if (Sanguosha->getCard(id)->isKindOf("EquipCard"))
                        equips << id;
                }
                if (equips.isEmpty()) break;

                room->sendCompulsoryTriggerLog(player, this);

                int id = equips.at(qrand() % equips.length());
                room->obtainCard(player, id);
            }
        }
        return false;
    }
};

class Qingliang : public TriggerSkill
{
public:
    Qingliang() : TriggerSkill("qingliang")
    {
        events << TargetConfirming;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!room->hasCurrent() || player->getMark("qingliangUsed-Clear") > 0) return false;
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("Slash") && !use.card->isNDTrick()) return false;
        if (!use.to.contains(player) || use.to.length() != 1 || use.from == player) return false;
        if (player->isKongcheng() || !player->askForSkillInvoke(this)) return false;
        player->peiyin(this);
        room->addPlayerMark(player, "qingliangUsed-Clear");

        room->showAllCards(player);

        QStringList choices;
        choices << "draw=" + use.from->objectName();

        foreach (int id, player->handCards()) {
            if (!player->canDiscard(player, id)) continue;
            QString suit = Sanguosha->getCard(id)->getSuitString();
            if (choices.contains("discard=" + suit)) continue;
            choices << "discard=" + suit;
        }

        QString choice = room->askForChoice(player, objectName(), choices.join("+"));

        if (choice.startsWith("draw")) {
            QList<ServerPlayer *> drawers;
            drawers << player << use.from;
            room->sortByActionOrder(drawers);
            room->drawCards(drawers, 1, objectName());
        } else {
            QString suit = choice.split("=").last();
            QList<int> discard;
            foreach (int id, player->handCards()) {
                if (!player->canDiscard(player, id)) continue;
                if (Sanguosha->getCard(id)->getSuitString() == suit)
                    discard << id;
            }
            if (discard.isEmpty()) return false;

            DummyCard dis(discard);
            room->throwCard(&dis, player);

            use.to.clear();
            data = QVariant::fromValue(use);
        }
        return false;
    }
};

class Wenji : public TriggerSkill
{
public:
    Wenji() : TriggerSkill("wenji")
    {
        events << EventPhaseStart << CardUsed << EventPhaseChanging;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() != Player::Play) return false;

            QList<ServerPlayer *> players;
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (!p->isNude())
                    players << p;
            }
            if (players.isEmpty()) return false;
            ServerPlayer * target = room->askForPlayerChosen(player, players, objectName(), "@wenji-invoke", true, true);
            if (!target || target->isNude()) {
                room->setPlayerProperty(player, "wenji_name", QString());
                return false;
            }
            room->broadcastSkillInvoke(objectName());
            const Card *c = NULL;
            const Card *card = room->askForCard(target, "..", "wenji-give:" + player->objectName(), QVariant::fromValue(player), Card::MethodNone);
            if (!card) {
                card = target->getCards("he").at(qrand() % target->getCards("he").length());
                c = card;
            } else
                c = Sanguosha->getCard(card->getSubcards().first());

            if (!card || !c) return false;
            CardMoveReason reason(CardMoveReason::S_REASON_GIVE, target->objectName(), player->objectName(), "wenji", QString());
            room->obtainCard(player, card, reason, true);

            QString name = c->objectName();
            room->setPlayerProperty(player, "wenji_name", name);

            if (c->isKindOf("Slash"))
                name = "slash";
            room->addPlayerMark(player, "&wenji+" + name + "-Clear");
        } else if (event == EventPhaseChanging) {
            PhaseChangeStruct change = data.value<PhaseChangeStruct>();
            if (change.to != Player::NotActive) return false;
            room->setPlayerProperty(player, "wenji_name", QString());
        } else {
            if (player->getPhase() == Player::NotActive) return false;
            QString name = player->property("wenji_name").toString();
            if (name == QString()) return false;
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->isKindOf("SkillCard")) return false;
            if (!use.card->sameNameWith(name) || use.to.isEmpty()) return false;
            foreach (ServerPlayer *p, room->getOtherPlayers(player))
                use.no_respond_list << p->objectName();
            data = QVariant::fromValue(use);
        }
        return false;
    }
};

class Tunjiang : public TriggerSkill
{
public:
    Tunjiang() : TriggerSkill("tunjiang")
    {
        events << PreCardUsed << EventPhaseStart << EventPhaseSkipped;
        frequency = Frequent;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    int getPriority(TriggerEvent event) const
    {
        if (event == PreCardUsed)
            return 6;
        else
            return TriggerSkill::getPriority(event);
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == PreCardUsed && player->isAlive() && player->getPhase() == Player::Play) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->getTypeId() != Card::TypeSkill) {
                foreach (ServerPlayer *p, use.to) {
                    if (p != player) {
                        player->addMark("tunjiang-Clear");
                        return false;
                    }
                }
            }
        } else if (triggerEvent == EventPhaseStart) {
            //if (!player->hasSkill(this) || player->getPhase() != Player::Finish || player->isSkipped(Player::Play)) return false;
            if (!player->hasSkill(this) || player->getPhase() != Player::Finish) return false;
            if (player->getMark("tunjiang-Clear") > 0 || player->getMark("tunjiang_skip_play-Clear") > 0) return false;
            if (!player->askForSkillInvoke(this)) return false;
            QStringList kingdoms;
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (!kingdoms.contains(p->getKingdom()))
                    kingdoms << p->getKingdom();
            }
            room->broadcastSkillInvoke(objectName());
            player->drawCards(kingdoms.length(), objectName());
        } else if (triggerEvent == EventPhaseSkipped) {
            if (player->getPhase() != Player::Play) return false;
            room->addPlayerMark(player, "tunjiang_skip_play-Clear");
        }
        return false;
    }
};


class ZishuGet : public TriggerSkill
{
public:
    ZishuGet() : TriggerSkill("#zishu-get")
    {
        events << CardsMoveOneTime << EventPhaseChanging;
        frequency = Compulsory;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    int getPriority(TriggerEvent triggerEvent) const
    {
        if (triggerEvent == EventPhaseChanging)
            return TriggerSkill::getPriority(triggerEvent) - 1;
        return TriggerSkill::getPriority(triggerEvent);
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == CardsMoveOneTime) {
            if (room->getTag("FirstRound").toBool() || !room->hasCurrent() || room->getCurrent() == player) return false;
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.to_place == Player::PlaceHand) {
                QVariantList ids = player->tag["Zishu_ids"].toList();
                foreach (int id, move.card_ids) {
                    if (ids.contains(QVariant(id))) continue;
                    ids << id;
                }
                player->tag["Zishu_ids"] = ids;
            }
        } else {
            if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
            foreach (ServerPlayer *p, room->getAllPlayers(true))
                p->tag.remove("Zishu_ids");
        }
        return false;
    }
};

class Zishu : public TriggerSkill
{
public:
    Zishu() : TriggerSkill("zishu")
    {
        events << CardsMoveOneTime << EventPhaseChanging;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseChanging) {
            if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (p->isDead() || !p->hasSkill(this)) continue;
                QVariantList ids = p->tag["Zishu_ids"].toList();
                if (ids.isEmpty()) continue;
                QList<int> list;
                foreach (int id, p->handCards()) {
                    if (ids.contains(QVariant(id)) && p->canDiscard(p, id))
                        list << id;
                }
                if (list.isEmpty()) continue;
                room->sendCompulsoryTriggerLog(p, objectName(), true, true, 2);
                DummyCard *dummy = new DummyCard(list);
                room->throwCard(dummy, p, NULL);
                delete dummy;
            }
        } else {
            if (!player->hasFlag("CurrentPlayer") || !player->hasSkill(this)) return false;
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.to_place != Player::PlaceHand || move.to != player || move.reason.m_skillName == objectName()) return false;
            room->sendCompulsoryTriggerLog(player, objectName(), true, true, 1);
            player->drawCards(1, objectName());
        }
        return false;
    }
};

class Yingyuan : public TriggerSkill
{
public:
    Yingyuan() : TriggerSkill("yingyuan")
    {
        events << CardUsed << CardResponded;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!player->hasFlag("CurrentPlayer")) return false;
        const Card *card = NULL;
        if (event == CardUsed)
            card = data.value<CardUseStruct>().card;
        else {
            CardResponseStruct res = data.value<CardResponseStruct>();
            if (!res.m_isUse) return false;
            card = res.m_card;
        }

        if (card == NULL || card->isKindOf("SkillCard")) return false;
        if (player->getMark("yingyuan" + card->getType() + "-Clear") > 0) return false;

        player->tag["yingyuanCard"] = QVariant::fromValue(card);
        ServerPlayer *target = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@yingyuan:" + card->getType(), true, true);
        player->tag.remove("yingyuanCard");
        if (!target) return false;
        room->broadcastSkillInvoke(objectName());
        room->addPlayerMark(player, "yingyuan" + card->getType() + "-Clear");

        QList<int> list;
        foreach (int id, room->getDrawPile()) {
            if (Sanguosha->getCard(id)->getType() == card->getType())
                list << id;
        }
        if (list.isEmpty()) return false;

        int id = list.at(qrand() % list.length());
        room->obtainCard(target, id, true);

        return false;
    }
};

class Junbing : public TriggerSkill
{
public:
    Junbing() : TriggerSkill("junbing")
    {
        events << EventPhaseStart;
    }

    bool triggerable(const ServerPlayer *player) const
    {
        return player && player->isAlive() && player->getPhase() == Player::Finish && player->getHandcardNum() <= 1;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        ServerPlayer *simalang = room->findPlayerBySkillName(objectName());
        if (!simalang || !simalang->isAlive())
            return false;
        if (player->askForSkillInvoke(this, QString("junbing_invoke:%1").arg(simalang->objectName()))) {
            room->broadcastSkillInvoke(objectName());
            room->notifySkillInvoked(simalang, objectName());
            player->drawCards(1);
            if (player->objectName() != simalang->objectName()) {
                DummyCard *cards = player->wholeHandCards();
                CardMoveReason reason = CardMoveReason(CardMoveReason::S_REASON_GIVE, player->objectName());
                room->moveCardTo(cards, simalang, Player::PlaceHand, reason);

                int x = qMin(cards->subcardsLength(), simalang->getHandcardNum());

                if (x > 0) {
                    const Card *return_cards = room->askForExchange(simalang, objectName(), x, x, false, QString("@junbing-return:%1::%2").arg(player->objectName()).arg(cards->subcardsLength()));
                    CardMoveReason return_reason = CardMoveReason(CardMoveReason::S_REASON_GIVE, simalang->objectName());
                    room->moveCardTo(return_cards, player, Player::PlaceHand, return_reason);
                }
                delete cards;
            }
        }
        return false;
    }
};

QujiCard::QujiCard()
{
}

bool QujiCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *) const
{
    if (subcardsLength() <= targets.length())
        return false;
    return to_select->isWounded();
}

bool QujiCard::targetsFeasible(const QList<const Player *> &targets, const Player *) const
{
    if (targets.length() > 0) {
        foreach (const Player *p, targets) {
            if (!p->isWounded())
                return false;
        }
        return true;
    }
    return false;
}

void QujiCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const
{
    foreach(ServerPlayer *p, targets)
        room->cardEffect(this, source, p);

    foreach (int id, getSubcards()) {
        if (Sanguosha->getCard(id)->isBlack()) {
            room->loseHp(HpLostStruct(source, 1, "quji", source));
            break;
        }
    }
}

void QujiCard::onEffect(CardEffectStruct &effect) const
{
    RecoverStruct recover;
    recover.who = effect.from;
    recover.recover = 1;
    recover.reason = "quji";
    effect.to->getRoom()->recover(effect.to, recover);
}

class Quji : public ViewAsSkill
{
public:
    Quji() : ViewAsSkill("quji")
    {
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *) const
    {
        return selected.length() < Self->getLostHp();
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->isWounded() && !player->hasUsed("QujiCard");
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (cards.length() == Self->getLostHp()) {
            QujiCard *quji = new QujiCard;
            quji->addSubcards(cards);
            return quji;
        }
        return NULL;
    }
};

class Hongde : public TriggerSkill
{
public:
    Hongde() : TriggerSkill("hongde")
    {
        events << CardsMoveOneTime;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        int n = 0;
        if (!room->getTag("FirstRound").toBool() && move.to && move.to == player && move.to_place == Player::PlaceHand) {
            if (move.card_ids.length() > 1)
                n++;
        }
        if (move.from && move.from == player && (move.from_places.contains(Player::PlaceHand) || move.from_places.contains(Player::PlaceEquip))) {
            int lose = 0;
            for (int i = 0; i < move.card_ids.length(); i++) {
                if (move.from_places.at(i) == Player::PlaceHand || move.from_places.at(i) == Player::PlaceEquip) {
                    lose++;
                    if (lose > 1)
                        break;
                }
            }
            if (lose > 1)
                n++;
        }

        if (n <= 0) return false;
        for (int i = 0; i < n; i++) {
            if (player->isDead() || !player->hasSkill(this)) return false;
            ServerPlayer *target = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@hongde-invoke", true, true);
            if (!target) break;
            room->broadcastSkillInvoke(objectName());
            target->drawCards(1, objectName());
        }
        return false;
    }
};

DingpanCard::DingpanCard()
{
}

bool DingpanCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *) const
{
    return targets.isEmpty() && !to_select->getEquips().isEmpty();
}

void DingpanCard::onEffect(CardEffectStruct &effect) const
{
    effect.to->drawCards(1, "dingpan");
    if (effect.to->getEquips().isEmpty() || effect.from->isDead()) return;

    Room *room = effect.from->getRoom();
    QStringList choices;
    if (effect.from->canDiscard(effect.to, "e"))
        choices << "discard";
    choices << "get";

    QString choice = room->askForChoice(effect.to, "dingpan", choices.join("+"), QVariant::fromValue(effect.from));
    if (choice == "discard") {
        if (!effect.from->canDiscard(effect.to, "e")) return;
        int id = room->askForCardChosen(effect.from, effect.to, "e", "dingpan", false, Card::MethodDiscard);
        room->throwCard(id, effect.to, effect.from);
    } else {
        DummyCard *dummy = new DummyCard;
        dummy->addSubcards(effect.to->getEquips());
        room->obtainCard(effect.to, dummy);
        delete dummy;
        room->damage(DamageStruct("dingpan", effect.from, effect.to));
    }
}

class DingpanVS : public ZeroCardViewAsSkill
{
public:
    DingpanVS() : ZeroCardViewAsSkill("dingpan")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        /*int n = 0;
        QList<const Player *> as = player->getAliveSiblings();
        as << player;
        foreach (const Player *p, as) {
            if (p->getRole() == "rebel")
                n++;
        }*/
        int n = player->getMark("dingpan-PlayClear");
        return player->usedTimes("DingpanCard") < n;
    }

    const Card *viewAs() const
    {
        return new DingpanCard;
    }
};

class Dingpan : public TriggerSkill
{
public:
    Dingpan() : TriggerSkill("dingpan")
    {
        events << EventPhaseStart << CardFinished << EventAcquireSkill << Death << Revived;
        view_as_skill = new DingpanVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &) const
    {
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
			if(p->getPhase()==Player::Play&&p->hasSkill(this)){
				int n = 0;
				foreach (ServerPlayer *pp, room->getAlivePlayers()) {
					if (pp->getRole() == "rebel")
						n++;
				}
				room->setPlayerMark(p, "dingpan-PlayClear", n);
			}
		}
        return false;
    }
};

class Xiashu : public PhaseChangeSkill
{
public:
    Xiashu() : PhaseChangeSkill("xiashu")
    {
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Play || player->isKongcheng()) return false;
        ServerPlayer *target = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@xiashu-invoke", true, true);
        if (!target) return false;
        int index = qrand() % 2 + 1;
        if (player->getGeneralName().contains("tenyear_") || player->getGeneral2Name().contains("tenyear_"))
            index += 2;
        room->broadcastSkillInvoke(objectName(), index);

        DummyCard *handcards = player->wholeHandCards();
        CardMoveReason reason(CardMoveReason::S_REASON_GIVE, player->objectName(), target->objectName(), "xiashu", QString());
        room->obtainCard(target, handcards, reason, false);
        delete handcards;

        if (target->isKongcheng()) return false;
        int hand = target->getHandcardNum();
        const Card *show = room->askForExchange(target, objectName(), hand, 1, false, "xiashu-show");
        QList<int> ids = show->getSubcards();
        LogMessage log;
        log.type = "$ShowCard";
        log.from = target;
        log.card_str = IntList2StringList(ids).join("+");
        room->sendLog(log);
        room->fillAG(ids);
        room->getThread()->delay();

        QStringList choices;
        choices << "getshow";
        if (ids.length() != hand)
            choices << "getnotshow";
        QString choice = room->askForChoice(player, objectName(), choices.join("+"), IntList2VariantList(ids));
        room->clearAG();
        if (choice == "getshow") {
            DummyCard *dummy = new DummyCard(ids);
            CardMoveReason reason(CardMoveReason::S_REASON_EXTRACTION, player->objectName());
            room->obtainCard(player, dummy, reason, false);
            delete dummy;
        } else {
            QList<int> get;
            foreach (int id, target->handCards()) {
                if (!ids.contains(id))
                    get << id;
            }
            if (get.isEmpty()) return false;
            DummyCard *dummy = new DummyCard(get);
            CardMoveReason reason(CardMoveReason::S_REASON_EXTRACTION, player->objectName());
            room->obtainCard(player, dummy, reason, false);
            delete dummy;
        }
        return false;
    }
};

class Kuanshi : public TriggerSkill
{
public:
    Kuanshi(const QString &kuanshi) : TriggerSkill(kuanshi), kuanshi(kuanshi)
    {
        events << EventPhaseStart << EventPhaseChanging;
    }

    int getPriority(TriggerEvent event) const
    {
        if (event == EventPhaseChanging)
            return 6;
        else
            return TriggerSkill::getPriority(event);
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() != Player::Finish) return false;
            ServerPlayer *target = room->askForPlayerChosen(player, room->getAlivePlayers(), objectName(), "@kuanshi-invoke", true, true);
            if (!target) return false;
            room->broadcastSkillInvoke(objectName());
            room->setPlayerMark(target, "&" + kuanshi + "+#" + player->objectName(), 1);
        } else {
            PhaseChangeStruct change = data.value<PhaseChangeStruct>();
            if (change.to == Player::RoundStart) {
                foreach (ServerPlayer *p, room->getAllPlayers()) {
                    if (p->getMark("&" + kuanshi + "+#" + player->objectName()) <= 0) continue;
                    room->setPlayerMark(p, "&" + kuanshi + "+#" + player->objectName(), 0);
                }
            } else if (change.to == Player::Draw) {
                if (kuanshi != "kuanshi" || player->isSkipped(Player::Draw) || player->getMark("kuanshi_skip") <= 0) return false;
                room->sendCompulsoryTriggerLog(player, objectName(), true, true);
                room->setPlayerMark(player, "kuanshi_skip", 0);
                player->skip(Player::Draw);
            }
        }
        return false;
    }
private:
    QString kuanshi;
};

class KuanshiMark : public TriggerSkill
{
public:
    KuanshiMark(const QString &kuanshi) : TriggerSkill("#" + kuanshi + "-mark"), kuanshi(kuanshi)
    {
        events << EventLoseSkill << Death;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventLoseSkill) {
            if (data.toString() != kuanshi) return false;
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (p->getMark("&" + kuanshi + "+#" + player->objectName()) <= 0) continue;
                room->setPlayerMark(p, "&" + kuanshi + "+#" + player->objectName(), 0);
            }
        } else if (event == Death) {
            DeathStruct death = data.value<DeathStruct>();
            if (death.who != player) return false;
            if (!player->hasSkill(kuanshi, true)) return false;
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (p->getMark("&" + kuanshi + "+#" + player->objectName()) <= 0) continue;
                room->setPlayerMark(p, "&" + kuanshi + "+#" + player->objectName(), 0);
            }
        }
        return false;
    }
private:
    QString kuanshi;
};

class KuanshiEffect : public TriggerSkill
{
public:
    KuanshiEffect() : TriggerSkill("#kuanshi-effect")
    {
        events << DamageInflicted;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (damage.damage <= 1) return false;
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->isDead()) continue;
            if (damage.to->isDead() || damage.to->getMark("&kuanshi+#" + p->objectName()) <= 0) continue;
            LogMessage log;
            log.type = damage.from != NULL ? "#KuanshiEffect" : "#KuanshiNoFromEffect";
            log.from = damage.to;
            if (damage.from)
                log.to << damage.from;
            log.arg = "kuanshi";
            log.arg2 = QString::number(damage.damage);
            room->sendLog(log);
            room->notifySkillInvoked(p, "kuanshi");
            room->broadcastSkillInvoke("kuanshi");
            room->setPlayerMark(damage.to, "&kuanshi+#" + p->objectName(), 0);
            room->addPlayerMark(p, "kuanshi_skip");
            return true;
        }
        return false;
    }
};

class TenyearKuanshiEffect : public TriggerSkill
{
public:
    TenyearKuanshiEffect() : TriggerSkill("#tenyearkuanshi-effect")
    {
        events << Damaged;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->isDead()) continue;
            if (damage.to->isDead() || damage.to->getMark("&tenyearkuanshi+#" + p->objectName()) <= 0) continue;
            room->addPlayerMark(damage.to, "tenyearkuanshi_damage-Clear", damage.damage);
            if (damage.to->getMark("tenyearkuanshi_damage-Clear") >= 2) {
                room->setPlayerMark(damage.to, "&tenyearkuanshi+#" + p->objectName(), 0);
                LogMessage log;
                log.type = "#ZhenguEffect";
                log.from = damage.to;
                log.arg = "tenyearkuanshi";
                room->sendLog(log);
                room->notifySkillInvoked(p, "tenyearkuanshi");
                room->broadcastSkillInvoke("tenyearkuanshi");
                room->recover(damage.to, RecoverStruct("tenyearkuanshi", p));
            }
        }
        return false;
    }
};

class Xianfu : public TriggerSkill
{
public:
    Xianfu() : TriggerSkill("xianfu")
    {
        events << Damaged << HpRecover << GameStart;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == GameStart) {
			if(player->hasSkill(this)){
				ServerPlayer *target = room->askForPlayerChosen(player, room->getOtherPlayers(player), "xianfu", "@xianfu-choose", false);
		
				room->notifySkillInvoked(player, "xianfu");
				player->peiyin("xianfu", qrand() % 2 + 1);
		
				LogMessage log;
				log.from = player;
				log.to << target;
				log.arg = "xianfu";
				log.type = "#ChoosePlayerWithSkill";
				room->sendLog(log, player);
		
				log.type = "#InvokeSkill";
				room->sendLog(log, room->getOtherPlayers(player, true));
		
				room->doAnimate(1, player->objectName(), target->objectName(), QList<ServerPlayer *>() << player);
		
				room->addPlayerMark(target, "&xianfu+#" + player->objectName(), 1, QList<ServerPlayer *>() << player);
				room->setPlayerMark(target, "xianfu_hide_" + player->objectName(), 1);
			}
		} else if (triggerEvent == Damaged) {
            int d = data.value<DamageStruct>().damage;
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                int mark = player->getMark("&xianfu+#" + p->objectName());
                if (p->isDead() || mark <= 0) continue;
                if (player->getMark("xianfu_hide_" + p->objectName()) > 0) {
                    room->setPlayerMark(player, "xianfu_hide_" + p->objectName(), 0);
                    room->setPlayerMark(player, "&xianfu+#" + p->objectName(), mark);
                }
                for (int i = 0; i < mark; i++) {
                    if (p->isDead()) break;
                    room->sendCompulsoryTriggerLog(p, objectName(), true, true, qrand() % 2 + 3);
                    room->damage(DamageStruct(objectName(), NULL, p, d));
                }
            }
        } else {
            int rec = data.value<RecoverStruct>().recover;
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                int mark = player->getMark("&xianfu+#" + p->objectName());
                if (p->isDead() || mark <= 0) continue;
                if (player->getMark("xianfu_hide_" + p->objectName()) > 0 && p->getLostHp() > 0) {
                    room->setPlayerMark(player, "xianfu_hide_" + p->objectName(), 0);
                    room->setPlayerMark(player, "&xianfu+#" + p->objectName(), mark);
                }
                for (int i = 0; i < mark; i++) {
                    if (p->isDead()) break;
                    if (p->getLostHp() > 0)
                        room->sendCompulsoryTriggerLog(p, objectName(), true, true, qrand() % 2 + 5);
                    room->recover(p, RecoverStruct(p, NULL, qMin(rec, p->getMaxHp() - p->getHp()), "xianfu"));
                }
            }
        }
        return false;
    }
};

class Chouce : public MasochismSkill
{
public:
    Chouce() : MasochismSkill("chouce")
    {
    }

    void onDamaged(ServerPlayer *player, const DamageStruct &damage) const
    {
        Room *room = player->getRoom();
        for (int i = 0; i < damage.damage; i++) {
            if (player->isAlive() && room->askForSkillInvoke(player, objectName())) {
                player->peiyin(this);

                JudgeStruct judge;
                judge.pattern = ".";
                judge.play_animation = false;
                judge.reason = objectName();
                judge.who = player;
                room->judge(judge);

                if (judge.card->getColor() == Card::Black) {
                    QList<ServerPlayer *> targets;
                    foreach (ServerPlayer *p, room->getAlivePlayers()) {
                        if (player->canDiscard(p, "hej"))
                            targets << p;
                    }
                    if (targets.isEmpty()) continue;
                    ServerPlayer *target = room->askForPlayerChosen(player, targets, "chouce", "@chouce-discard");
                    room->doAnimate(1, player->objectName(), target->objectName());
                    int card_id = room->askForCardChosen(player, target, "hej", objectName(), false, Card::MethodDiscard);
                    room->throwCard(card_id, room->getCardPlace(card_id) == Player::PlaceDelayedTrick ? NULL : target, player);
                } else if (judge.card->getColor() == Card::Red) {
                    ServerPlayer *target = room->askForPlayerChosen(player, room->getAlivePlayers(), "chouce_draw", "@chouce-draw");
                    room->doAnimate(1, player->objectName(), target->objectName());
                    int n = 1;
                    if (target->getMark("&xianfu+#" + player->objectName()) > 0) {
                        n = 2;
                        int mark = target->getMark("xianfu_hide_" + player->objectName());
                        if (mark > 0) {
                            room->setPlayerMark(target, "xianfu_hide_" + player->objectName(), 0);
                            room->setPlayerMark(target, "&xianfu+#" + player->objectName(), 0);
                            room->setPlayerMark(target, "&xianfu+#" + player->objectName(), mark);
                        }
                    }
                    target->drawCards(n, objectName());
                }
            } else
                break;
        }
    }
};

class Qianya : public TriggerSkill
{
public:
    Qianya() : TriggerSkill("qianya")
    {
        events << TargetConfirmed;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.to.contains(player)) return false;
        if (use.card->isKindOf("TrickCard")) {
            if (player->isKongcheng()) return false;
            QList<int> handcards = player->handCards();
            room->askForYiji(player, handcards, objectName(), false, false, true, -1, QList<ServerPlayer *>(),
                             CardMoveReason(), "qianya-give", true);
        }
        return false;
    }
};

class Shuomeng : public TriggerSkill
{
public:
    Shuomeng() : TriggerSkill("shuomeng")
    {
        events << EventPhaseEnd;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (player->getPhase() != Player::Play) return false;
        QList<ServerPlayer *> targets;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (player->canPindian(p))
                targets << p;
        }
        if (targets.isEmpty()) return false;
        ServerPlayer *target = room->askForPlayerChosen(player, targets, objectName(), "@shuomeng-invoke", true, true);
        if (!target) return false;
        room->broadcastSkillInvoke(objectName());
        bool success = player->pindian(target, objectName());
        if (success) {
            ExNihilo *ex_nihilo = new ExNihilo(Card::NoSuit, 0);
            ex_nihilo->setSkillName("_shuomeng");
            if (!player->isLocked(ex_nihilo) && !player->isProhibited(player, ex_nihilo))
                room->useCard(CardUseStruct(ex_nihilo, player, player));
        } else {
            Dismantlement *dismantlement = new Dismantlement(Card::NoSuit, 0);
            dismantlement->setSkillName("_shuomeng");
            if (!target->isLocked(dismantlement) && !target->isProhibited(player, dismantlement) &&
                    dismantlement->targetFilter(QList<const Player *>(), player, target))
                room->useCard(CardUseStruct(dismantlement, target, player));
        }
        return false;
    }
};

class Sanwen : public TriggerSkill
{
public:
    Sanwen() : TriggerSkill("sanwen")
    {
        events << CardsMoveOneTime;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (room->getTag("FirstRound").toBool()) return false;
        if (player->getMark("sanwen-Clear") > 0) return false;
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (!move.to || move.to != player || move.to_place != Player::PlaceHand) return false;
        DummyCard *dummy = new DummyCard;
        QList<const Card *> handcards = player->getCards("h");
        if (handcards.isEmpty()) return false;
        QList<int> shows;
        foreach (int id, move.card_ids) {
            const Card *card = Sanguosha->getCard(id);
            if (room->getCardPlace(id) != Player::PlaceHand || room->getCardOwner(id) != player) continue;
            foreach (const Card *c, handcards) {
                if (c->sameNameWith(card) && !move.card_ids.contains(c->getEffectiveId())) {
                    if (!dummy->getSubcards().contains(id))
                        dummy->addSubcard(id);
                    if (!shows.contains(id))
                        shows << id;
                    if (!shows.contains(c->getEffectiveId()))
                        shows << c->getEffectiveId();
                }
            }
        }
        QList<int> subcards = dummy->getSubcards();
        if (dummy->subcardsLength() > 0 && player->askForSkillInvoke(this, IntList2VariantList(subcards))) {
            room->broadcastSkillInvoke(objectName());
            LogMessage log;
            log.type = "$ShowCard";
            log.from = player;
            log.card_str = IntList2StringList(shows).join("+");
            room->sendLog(log);
            room->fillAG(shows);
            room->getThread()->delay();
            room->clearAG();
            room->addPlayerMark(player, "sanwen-Clear");
            room->throwCard(dummy, player, NULL);
            player->drawCards(2 * subcards.length());
        }
        delete dummy;
        return false;
    }
};

class Qiai : public TriggerSkill
{
public:
    Qiai() : TriggerSkill("qiai")
    {
        events << EnterDying;
        frequency = Limited;
        limit_mark = "@qiaiMark";
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (player->getMark("@qiaiMark") <= 0) return false;
        if (!player->askForSkillInvoke(this)) return false;
        room->removePlayerMark(player, "@qiaiMark");
        room->broadcastSkillInvoke(objectName());
        room->doSuperLightbox(player, "qiai");

        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (player->isDead()) return false;
            if (p->isAlive() && !p->isNude()) {
                const Card *card = room->askForCard(p, "..", "qiai-give:" + player->objectName(), QVariant::fromValue(player), Card::MethodNone);
                if (!card)
                    card = p->getCards("he").at(qrand() % p->getCards("he").length());
                CardMoveReason reason(CardMoveReason::S_REASON_GIVE, p->objectName(), player->objectName(), "qiai", QString());
                room->obtainCard(player, card, reason, false);
            }
        }
        return false;
    }
};

DenglouCard::DenglouCard()
{
    will_throw = false;
    handling_method = Card::MethodNone;
}

bool DenglouCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    int id = getSubcards().first();
    const Card *card = Sanguosha->getEngineCard(id);
    if (card->targetFixed())
        return to_select == Self;
    return card->targetFilter(targets, to_select, Self) && !Self->isProhibited(to_select, card, targets);
}

void DenglouCard::onUse(Room *room, CardUseStruct &card_use) const
{
    int id = getSubcards().first();
    const Card *card = Sanguosha->getEngineCard(id);
    if (card->targetFixed()) return;
    foreach (ServerPlayer *p, card_use.to)
        room->setPlayerFlag(p, "denglou_target");
}

class DenglouVS : public OneCardViewAsSkill
{
public:
    DenglouVS() : OneCardViewAsSkill("denglou")
    {
        response_pattern = "@@denglou!";
        frequency = Limited;
        limit_mark = "@denglouMark";
    }

    bool viewFilter(const Card *to_select) const
    {
        QStringList cards = Self->property("denglou_ids").toString().split("+");
        return cards.contains(to_select->toString());
    }

    bool isEnabledAtPlay(const Player *) const
    {
        return false;
    }

    const Card *viewAs(const Card *originalcard) const
    {
        DenglouCard *card = new DenglouCard;
        card->addSubcard(originalcard);
        return card;
    }
};

class Denglou : public PhaseChangeSkill
{
public:
    Denglou() : PhaseChangeSkill("denglou")
    {
        frequency = Limited;
        limit_mark = "@denglouMark";
        view_as_skill = new DenglouVS;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Finish) return false;
        if (!player->isKongcheng() || player->getMark("@denglouMark") <= 0) return false;
        if (!player->askForSkillInvoke(this)) return false;
        room->removePlayerMark(player, "@denglouMark");
        room->broadcastSkillInvoke(objectName());
        room->doSuperLightbox(player, "denglou");

        QList<int> views = room->getNCards(4);
        LogMessage log;
        log.type = "$ViewDrawPile";
        log.from = player;
        log.card_str = IntList2StringList(views).join("+");
        room->sendLog(log, player);

        DummyCard *dummy = new DummyCard;
        foreach (int id, views) {
            if (!Sanguosha->getCard(id)->isKindOf("BasicCard")) {
                dummy->addSubcard(id);
                views.removeOne(id);
            }
        }
        if (dummy->subcardsLength() > 0)
            room->obtainCard(player, dummy, true);
        delete dummy;
        if (views.isEmpty()) return false;

        QList<ServerPlayer *> _player;
        _player.append(player);

        while (!views.isEmpty()) {
            if (player->isDead()) break;
            QList<int> use_ids;

            foreach (int id, views) {
                const Card *card = Sanguosha->getEngineCard(id);
                if (player->isLocked(card)) continue;
                if (card->targetFixed()) {
                    if (card->isAvailable(player)) {
                        use_ids << id;
                    }
                } else {
                    foreach (ServerPlayer *p, room->getAlivePlayers()) {
                        if (player->isProhibited(p, card) || !card->targetFilter(QList<const Player *>(), p, player)) continue;
                        use_ids << id;
                        break;
                    }
                }
            }
            if (use_ids.isEmpty()) break;

            CardsMoveStruct move(views, NULL, player, Player::PlaceTable, Player::PlaceHand,
                CardMoveReason(CardMoveReason::S_REASON_PREVIEW, player->objectName(), objectName(), QString()));
            QList<CardsMoveStruct> moves;
            moves.append(move);
            room->notifyMoveCards(true, moves, false, _player);
            room->notifyMoveCards(false, moves, false, _player);

            room->setPlayerProperty(player, "denglou_ids", IntList2StringList(use_ids).join("+"));

            const Card *c = room->askForUseCard(player, "@@denglou!", "@denglou");

            room->setPlayerProperty(player, "denglou_ids", QString());

            CardsMoveStruct move2(views, player, NULL, Player::PlaceHand, Player::PlaceTable,
                CardMoveReason(CardMoveReason::S_REASON_PREVIEW, player->objectName(), objectName(), QString()));
            QList<CardsMoveStruct> moves2;
            moves2.append(move2);
            room->notifyMoveCards(true, moves2, false, _player);
            room->notifyMoveCards(false, moves2, false, _player);

            QList<ServerPlayer *> tos;
            const Card *use = NULL;

            if (!c) {
                int id = use_ids.at(qrand() & use_ids.length());
                views.removeOne(id);
                use = Sanguosha->getEngineCard(id);
            } else {
                int id = c->getSubcards().first();
                views.removeOne(id);
                use = Sanguosha->getEngineCard(id);
            }

            if (use->targetFixed())
                room->useCard(CardUseStruct(use, player, player));
            else {
                foreach (ServerPlayer *p, room->getAlivePlayers()) {
                    if (p->hasFlag("denglou_target")) {
                        room->setPlayerFlag(p, "-denglou_target");
                        tos << p;
                    }
                }
                if (!tos.isEmpty()) {
                    room->sortByActionOrder(tos);
                    room->useCard(CardUseStruct(use, player, tos), false);
                } else {
                    QList<ServerPlayer *> ava;
                    foreach (ServerPlayer *p, room->getAlivePlayers()) {
                        if (player->isProhibited(p, use) || !use->targetFilter(QList<const Player *>(), p, player)) continue;
                        ava << p;
                    }
                    if (ava.isEmpty()) continue;
                    room->useCard(CardUseStruct(use, player, ava.at(qrand() % ava.length())));
                }
            }
        }

        if (views.isEmpty()) return false;

        DummyCard *new_dummy = new DummyCard(views);
        CardMoveReason reason(CardMoveReason::S_REASON_NATURAL_ENTER, player->objectName(), "denglou", QString());
        room->throwCard(new_dummy, reason, NULL);
        delete new_dummy;
        return false;
    }
};

class Weilu : public TriggerSkill
{
public:
    Weilu() : TriggerSkill("weilu")
    {
        events << Damaged << EventPhaseStart << EventPhaseChanging;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == Damaged) {
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.from || damage.from == player) return false;
            room->sendCompulsoryTriggerLog(player, objectName(), true, true);
            QStringList names = player->property("weilu_damage_from").toStringList();
            if (!names.contains(damage.from->objectName())) {
                names << damage.from->objectName();
                room->setPlayerProperty(player, "weilu_damage_from", names);
                room->addPlayerMark(damage.from, "&weilu");
            }
        } else if (event == EventPhaseStart) {
            if (player->getPhase() != Player::Play) return false;
            QStringList names = player->property("weilu_damage_from").toStringList();
            if (names.isEmpty()) return false;
            bool log = true;
            foreach (QString name, names) {
                ServerPlayer *p = room->findPlayerByObjectName(name);
                if (!p || p->isDead() || p->getHp() <= 1) continue;
                if (log) {
                    log = false;
                    room->sendCompulsoryTriggerLog(player, objectName(), true, true);
                }
                int lose = p->getHp() - 1;
                room->loseHp(HpLostStruct(p, lose, "weilu", player));
                if (p->isAlive())
                    room->addPlayerMark(p, "weilu_losehp-Clear", lose);
            }
        } else {
            PhaseChangeStruct change = data.value<PhaseChangeStruct>();
            if (change.to != Player::NotActive) return false;
            QStringList names = player->property("weilu_damage_from").toStringList();
            if (names.isEmpty()) return false;
            room->setPlayerProperty(player, "weilu_damage_from", QStringList());
            bool log = true;
            foreach (QString name, names) {
                ServerPlayer *p = room->findPlayerByObjectName(name);
                if (!p || p->isDead()) continue;
                if (p->getMark("&weilu") > 0)
                    room->removePlayerMark(p, "&weilu");
                int recover = p->getMark("weilu_losehp-Clear");
                room->setPlayerMark(p, "weilu_losehp-Clear", 0);
                recover = qMin(recover, p->getMaxHp() - p->getHp());
                if (recover > 0) {
                    if (log) {
                        log = false;
                        room->sendCompulsoryTriggerLog(player, objectName(), true, true);
                    }
                    room->recover(p, RecoverStruct(player, NULL, recover, "weilu"));
                }
            }
        }
        return false;
    }
};

ZengdaoCard::ZengdaoCard()
{
    will_throw = false;
    handling_method = Card::MethodNone;
}

void ZengdaoCard::onEffect(CardEffectStruct &effect) const
{
    Room *room = effect.from->getRoom();
    room->removePlayerMark(effect.from, "@zengdaoMark");
    room->doSuperLightbox(effect.from, "zengdao");
    effect.to->addToPile("zengdao", this);
}

ZengdaoRemoveCard::ZengdaoRemoveCard()
{
    mute = true;
    target_fixed = true;
    will_throw = false;
    m_skillName = "zengdao";
    handling_method = Card::MethodNone;
}

void ZengdaoRemoveCard::onUse(Room *room, CardUseStruct &) const
{
    CardMoveReason reason(CardMoveReason::S_REASON_REMOVE_FROM_PILE, QString(), "zengdao", QString());
    room->throwCard(this, reason, NULL);
}

class ZengdaoVS : public ViewAsSkill
{
public:
    ZengdaoVS() : ViewAsSkill("zengdao")
    {
        expand_pile = "zengdao";
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        QString pattern = Sanguosha->currentRoomState()->getCurrentCardUsePattern();
        if (pattern == "@@zengdao!")
            return selected.isEmpty() && Self->getPile("zengdao").contains(to_select->getEffectiveId());
        return to_select->isEquipped();
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (cards.isEmpty())
            return NULL;

        QString pattern = Sanguosha->currentRoomState()->getCurrentCardUsePattern();
        if (pattern == "@@zengdao!") {
            ZengdaoRemoveCard *card = new ZengdaoRemoveCard;
            card->addSubcards(cards);
            return card;
        }
        ZengdaoCard *card = new ZengdaoCard;
        card->addSubcards(cards);
        return card;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getMark("@zengdaoMark") > 0 && !player->getEquips().isEmpty();
    }

    bool isEnabledAtResponse(const Player *, const QString &pattern) const
    {
        return pattern == "@@zengdao!";
    }
};

class Zengdao : public TriggerSkill
{
public:
    Zengdao() : TriggerSkill("zengdao")
    {
        events << DamageCaused;
        view_as_skill = new ZengdaoVS;
        frequency = Limited;
        limit_mark = "@zengdaoMark";
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive() && !target->getPile("zengdao").isEmpty();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (damage.to->isDead()) return false;
        LogMessage log;
        log.type = "#Zengdao";
        log.from = player;
        log.arg = objectName();
        room->sendLog(log);

        CardMoveReason reason(CardMoveReason::S_REASON_REMOVE_FROM_PILE, QString(), "zengdao", QString());
        if (player->getPile("zengdao").length() == 1) {
            room->throwCard(Sanguosha->getCard(player->getPile("zengdao").first()), reason, NULL);
        } else {
            if (!room->askForUseCard(player, "@@zengdao!", "@zengdao")) {
                int id = player->getPile("zengdao").at(qrand() % player->getPile("zengdao").length());
                room->throwCard(Sanguosha->getCard(id), reason, NULL);
            }
        }
        LogMessage newlog;
        newlog.type = "#ZengdaoDamage";
        newlog.from = player;
        newlog.to << damage.to;
        newlog.arg = QString::number(damage.damage);
        newlog.arg2 = QString::number(++damage.damage);
        room->sendLog(newlog);

        data = QVariant::fromValue(damage);

        return false;
    }
};

class Gangzhi : public TriggerSkill
{
public:
    Gangzhi() : TriggerSkill("gangzhi")
    {
        frequency = Compulsory;
        events << Predamage;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        QList<ServerPlayer *> players;
        DamageStruct damage = data.value<DamageStruct>();
        if (damage.to->isDead()) return false;

        if (damage.from && damage.from->isAlive() && damage.from->hasSkill(this) && damage.from != damage.to)
            players << damage.from;
        if (damage.to && damage.to->isAlive() && damage.to->hasSkill(this) && damage.from != damage.to && !players.contains(damage.to))
            players << damage.to;
        if (players.isEmpty()) return false;

        room->sortByActionOrder(players);
        ServerPlayer *player = players.first();
        room->sendCompulsoryTriggerLog(player, objectName(), true, true);
        //room->loseHp(HpLostStruct(damage.to, damage.damage, objectName(), damage.from, damage.ignore_hujia));
        room->loseHp(HpLostStruct(damage.to, damage.damage, objectName(), damage.from));
        return true;
    }
};

class Beizhan : public TriggerSkill
{
public:
    Beizhan() : TriggerSkill("beizhan")
    {
        events << EventPhaseChanging << EventPhaseStart;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseChanging) {
            if (!player->hasSkill(this)) return false;
            PhaseChangeStruct change = data.value<PhaseChangeStruct>();
            if (change.to != Player::NotActive) return false;
            ServerPlayer *target = room->askForPlayerChosen(player, room->getAlivePlayers(), objectName(), "@beizhan-invoke", true, true);
            if (!target) return false;
            room->broadcastSkillInvoke(objectName());

            QStringList names = room->getTag("beizhan_targets").toStringList();
            if (!names.contains(target->objectName())) {
                names << target->objectName();
                room->setTag("beizhan_targets", names);
            }
            room->setPlayerMark(target, "&beizhan", 1);
            int n = qMin(target->getMaxHp(), 5);
            if (target->getHandcardNum() >= n) return false;
            target->drawCards(n - target->getHandcardNum(), objectName());
        } else {
            if (player->getPhase() != Player::RoundStart) return false;
            room->setPlayerMark(player, "&beizhan", 0);
            QStringList names = room->getTag("beizhan_targets").toStringList();
            if (!names.contains(player->objectName())) return false;
            names.removeAll(player->objectName());
            room->setTag("beizhan_targets", names);
            int hand = player->getHandcardNum();
            bool max = true;
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (p != player && p->getHandcardNum() > hand)
                    max = false;
            }
            if (max == false) return false;
            LogMessage log;
            log.type = "#BeizhanEffect";
            log.from = player;
            log.arg = objectName();
            room->sendLog(log);
            room->addPlayerMark(player, "beizhan_pro-Clear");
        }
        return false;
    }
};

class BeizhanPro : public ProhibitSkill
{
public:
    BeizhanPro() : ProhibitSkill("#beizhan-prohibit")
    {
    }

    bool isProhibited(const Player *from, const Player *to, const Card *card, const QList<const Player *> &) const
    {
        return from != to && from->getMark("beizhan_pro-Clear") > 0 && !card->isKindOf("SkillCard");
    }
};

FenglveCard::FenglveCard()
{
    target_fixed = true;
    will_throw = false;
    mute = true;
    handling_method = Card::MethodNone;
}

void FenglveCard::onUse(Room *, CardUseStruct &) const
{
}

class FenglveVS : public ViewAsSkill
{
public:
    FenglveVS() : ViewAsSkill("fenglve")
    {
        expand_pile = "#fenglve";
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        QList<const Card *> hand = Self->getHandcards();
        QList<const Card *> equip = Self->getEquips();
        QList<int> judge = Self->getPile("#fenglve");
        int x = 0;
        if (!hand.isEmpty()) x++;
        if (!equip.isEmpty()) x++;
        if (!judge.isEmpty()) x++;
        if (selected.length() < x) {
            if (selected.isEmpty())
                return true;
            else if (selected.length() == 1) {
                if (hand.contains(selected.first()))
                    return !hand.contains(to_select);
                else if (equip.contains(selected.first()))
                    return !equip.contains(to_select);
                else
                    return !judge.contains(to_select->getEffectiveId());
            } else {
                if (Self->hasCard(selected.first()->getEffectiveId()) && Self->hasCard(selected.last()->getEffectiveId()))
                    return judge.contains(to_select->getEffectiveId());
                else if (hand.contains(selected.first()) && judge.contains(selected.last()->getEffectiveId()))
                    return equip.contains(to_select);
                else if (hand.contains(selected.last()) && judge.contains(selected.first()->getEffectiveId()))
                    return equip.contains(to_select);
                else if (equip.contains(selected.first()) && judge.contains(selected.last()->getEffectiveId()))
                    return hand.contains(to_select);
                else if (equip.contains(selected.last()) && judge.contains(selected.first()->getEffectiveId()))
                    return hand.contains(to_select);
            }
        }
        return false;
    }

    bool isEnabledAtPlay(const Player *) const
    {
        return false;
    }

    bool isEnabledAtResponse(const Player *, const QString &pattern) const
    {
        return pattern == "@@fenglve!";
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (cards.isEmpty())
            return NULL;
        int x = 0;
        if (!Self->isKongcheng()) x++;
        if (!Self->getEquips().isEmpty()) x++;
        if (!Self->getPile("#fenglve").isEmpty()) x++;
        if (cards.length() != x) return NULL;

        FenglveCard *card = new FenglveCard;
        card->addSubcards(cards);
        return card;
    }
};

class Fenglve : public TriggerSkill
{
public:
    Fenglve() : TriggerSkill("fenglve")
    {
        events << EventPhaseStart << Pindian;
        view_as_skill = new FenglveVS;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() != Player::Play) return false;
            QList<ServerPlayer *> targets;
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (!player->canPindian(p)) continue;
                targets << p;
            }
            if (targets.isEmpty()) return false;
            ServerPlayer *target = room->askForPlayerChosen(player, targets, objectName(), "@fenglve-invoke", true, true);
            if (!target) return false;
            room->broadcastSkillInvoke(objectName());
            if (player->pindian(target, objectName())) {
                if (target->isAllNude()) return false;

                QList<int> judge_ids = target->getJudgingAreaID();

                if (!judge_ids.isEmpty())
                    room->notifyMoveToPile(target, judge_ids, objectName(), Player::PlaceDelayedTrick, true);

                const Card *c = room->askForUseCard(target, "@@fenglve!", "@fenglve:" + player->objectName());

                if (!judge_ids.isEmpty())
                    room->notifyMoveToPile(target, judge_ids, objectName(), Player::PlaceDelayedTrick, false);

                DummyCard *dummy = new DummyCard;
                if (!c) {
                    if (!target->isKongcheng())
                        dummy->addSubcard(target->getRandomHandCardId());
                    if (!target->getEquips().isEmpty())
                        dummy->addSubcard(target->getEquips().at(qrand() % target->getEquips().length()));
                    if (!judge_ids.isEmpty())
                        dummy->addSubcard(judge_ids.at(qrand() % judge_ids.length()));
                    if (dummy->subcardsLength() > 0) {
                        CardMoveReason reason(CardMoveReason::S_REASON_GIVE, target->objectName(), player->objectName(), "fenglve", QString());
                        room->obtainCard(player, dummy, reason, false);
                    }
                } else {
                    dummy->addSubcards(c->getSubcards());
                    CardMoveReason reason(CardMoveReason::S_REASON_GIVE, target->objectName(), player->objectName(), "fenglve", QString());
                    room->obtainCard(player, dummy, reason, false);
                }
                delete dummy;
            } else {
                if (player->isNude()) return false;
                const Card *card = room->askForExchange(player, objectName(), 1, 1, true, "fenglve-give:" + target->objectName());
                CardMoveReason reason(CardMoveReason::S_REASON_GIVE, player->objectName(), target->objectName(), "fenglve", QString());
                room->obtainCard(target, card, reason, false);
            }
        } else {
            PindianStruct *pindian = data.value<PindianStruct *>();
            if (pindian->reason != objectName()) return false;
            /*const Card *card = NULL;
            ServerPlayer *target = NULL;
            if (pindian->from == player) {
                card = pindian->from_card;
                target = pindian->to;
            } else if (pindian->to == player) {
                card = pindian->to_card;
                target = pindian->from;
            }
            if (!card || !target || target->isDead()) return false;*/
            if (pindian->from != player) return false;
            if (pindian->to->isDead() || !room->CardInTable(pindian->from_card)) return false;
            if (!player->askForSkillInvoke(this, QString("fenglve_invoke:%1::%2").arg(pindian->to->objectName()).arg(pindian->from_card->objectName())))
                return false;
            room->broadcastSkillInvoke(objectName());
            room->obtainCard(pindian->to, pindian->from_card, true);
        }
        return false;
    }
};

MoushiCard::MoushiCard()
{
    will_throw = false;
    handling_method = Card::MethodNone;
}

void MoushiCard::onEffect(CardEffectStruct &effect) const
{
    if (effect.from->isDead() || effect.to->isDead()) return;
    Room *room = effect.from->getRoom();
    QStringList names = effect.to->property("moushi_from").toStringList();
    if (!names.contains(effect.from->objectName())) {
        names << effect.from->objectName();
        room->setPlayerProperty(effect.to, "moushi_from", names);
    }
    room->setPlayerMark(effect.to, "&moushi", 1);
    CardMoveReason reason(CardMoveReason::S_REASON_GIVE, effect.from->objectName(), effect.to->objectName(), "moushi", QString());
    room->obtainCard(effect.to, this, reason, false);
}

class MoushiVS : public OneCardViewAsSkill
{
public:
    MoushiVS() :OneCardViewAsSkill("moushi")
    {
        filter_pattern = ".|.|.|hand";
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("MoushiCard");
    }

    const Card *viewAs(const Card *originalCard) const
    {
        MoushiCard *c = new MoushiCard;
        c->addSubcard(originalCard);
        return c;
    }
};

class Moushi : public TriggerSkill
{
public:
    Moushi() : TriggerSkill("moushi")
    {
        events << EventPhaseChanging << Death << Damage;
        view_as_skill = new MoushiVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        ServerPlayer *current = room->getCurrent();
        if (event == EventPhaseChanging) {
            if (!current || current != player) return false;
            PhaseChangeStruct change = data.value<PhaseChangeStruct>();
            if (change.from != Player::Play) return false;
            room->setPlayerProperty(player, "moushi_from", QStringList());
            room->setPlayerMark(player, "&moushi", 0);
        } else if (event == Damage) {
            if (player->isDead() || !current || current != player || player->getPhase() != Player::Play) return false;
            QStringList names = player->property("moushi_from").toStringList();
            if (names.isEmpty()) return false;

            DamageStruct damage = data.value<DamageStruct>();
            if (player->getMark("moushi_" + damage.to->objectName() + "-Clear") > 0) return false;
            room->addPlayerMark(player, "moushi_" + damage.to->objectName() + "-Clear");

            QList<ServerPlayer *> xunchens;
            foreach (QString str, names) {
                ServerPlayer *xunchen = room->findPlayerByObjectName(str);
                if (xunchen && xunchen->isAlive() && xunchen->hasSkill(this))
                    xunchens << xunchen;
            }
            if (xunchens.isEmpty()) return false;

            room->sortByActionOrder(xunchens);
            foreach (ServerPlayer *p, xunchens) {
                if (p->isAlive() && p->hasSkill(this)) {
                    room->sendCompulsoryTriggerLog(p, objectName(), true, true);
                    p->drawCards(1, objectName());
                }
            }
        } else {
            DeathStruct death = data.value<DeathStruct>();
            room->setPlayerProperty(death.who, "moushi_from", QStringList());
            room->setPlayerMark(death.who, "&moushi", 0);
        }
        return false;
    }
};

class Weicheng : public TriggerSkill
{
public:
    Weicheng() : TriggerSkill("weicheng")
    {
        events << CardsMoveOneTime;
        frequency = Frequent;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (!move.from || move.from != player || !move.to || move.to == player || player->isDead()) return false;
        if (!move.from_places.contains(Player::PlaceHand) || move.to_place != Player::PlaceHand) return false;
        if (player->getHandcardNum() >= player->getHp()) return false;
        if (!player->askForSkillInvoke(this)) return false;
        room->broadcastSkillInvoke(objectName());
        player->drawCards(1, objectName());
        return false;
    }
};

DaoshuCard::DaoshuCard()
{
}

bool DaoshuCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *) const
{
    return targets.isEmpty() && !to_select->isKongcheng();
}

void DaoshuCard::onEffect(CardEffectStruct &effect) const
{
    Room *room = effect.from->getRoom();
    Card::Suit suit = room->askForSuit(effect.from, "daoshu");

    LogMessage log;
    log.type = "#ChooseSuit";
    log.from = effect.from;
    log.arg = Card::Suit2String(suit);
    room->sendLog(log);

    if (effect.to->isKongcheng()) return;
    int id = room->askForCardChosen(effect.from, effect.to, "h", "daoshu");
    CardMoveReason reason(CardMoveReason::S_REASON_EXTRACTION, effect.from->objectName());
    const Card *card = Sanguosha->getCard(id);
    room->obtainCard(effect.from, card, reason, true);

    if (effect.from->isDead() || effect.to->isDead()) return;
    if (card->getSuit() == suit) {
        room->damage(DamageStruct("daoshu", effect.from, effect.to));
        int times = effect.from->usedTimes("DaoshuCard");
        if (times > 0)
            room->addPlayerHistory(effect.from, "DaoshuCard", -times);
    } else {
        QList<const Card *> cards;
        foreach (const Card *c, effect.from->getCards("h")) {
            if (c->getSuit() != card->getSuit()) {
                cards << c;
            }
        }
        if (cards.isEmpty())
            room->showAllCards(effect.from);
        else {
            QStringList data;
            data << effect.to->objectName() << card->getSuitString();
            const Card *give = room->askForCard(effect.from, ".|^" + card->getSuitString() + "|.|hand!", "daoshu-give:" + effect.to->objectName(),
                                                data, Card::MethodNone);

            if (!give)
                give = cards.at(qrand() % cards.length());

            CardMoveReason reason(CardMoveReason::S_REASON_GIVE, effect.from->objectName(), effect.to->objectName(), "daoshu", QString());
            room->obtainCard(effect.to, give, reason, true);
        }
    }
}

class Daoshu : public ZeroCardViewAsSkill
{
public:
    Daoshu() : ZeroCardViewAsSkill("daoshu")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("DaoshuCard");
    }

    const Card *viewAs() const
    {
        DaoshuCard *card = new DaoshuCard;
        return card;
    }
};

class Bizheng : public TriggerSkill
{
public:
    Bizheng() : TriggerSkill("bizheng")
    {
        events << EventPhaseEnd;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (player->getPhase() != Player::Draw) return false;
        ServerPlayer *target = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@bizheng-invoke", true, true);
        if (!target) return false;
        room->broadcastSkillInvoke(objectName());
        target->drawCards(2, objectName());
        QList<ServerPlayer *> players;
        players << player << target;
        room->sortByActionOrder(players);
        foreach (ServerPlayer *p, players) {
            if (p->isAlive() && p->getHandcardNum() > p->getMaxHp()) {
                room->askForDiscard(p, objectName(), 2, 2, false, true);
            }
        }
        return false;
    }
};

class YidianVS : public ZeroCardViewAsSkill
{
public:
    YidianVS() : ZeroCardViewAsSkill("yidian")
    {
        response_pattern = "@@yidian";
    }

    bool isEnabledAtPlay(const Player *) const
    {
        return false;
    }

    const Card *viewAs() const
    {
        return new ExtraCollateralCard;
    }
};

class Yidian : public TriggerSkill
{
public:
    Yidian() : TriggerSkill("yidian")
    {
        events << PreCardUsed;
        view_as_skill = new YidianVS;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isNDTrick() && !use.card->isKindOf("BasicCard")) return false;

        room->setCardFlag(use.card, "yidian_distance");
        QList<ServerPlayer *> ava;
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            if (use.to.contains(p)) continue;
            if (use.from->canUse(use.card,p))
                ava << p;
        }
        room->setCardFlag(use.card, "-yidian_distance");
        if (ava.isEmpty()) return false;

        QString name = use.card->objectName();
        if (use.card->isKindOf("Slash"))
            name = "slash";
        bool has = false;
        foreach (int id, room->getDiscardPile()) {
            const Card *card = Sanguosha->getCard(id);
            QString card_name = card->objectName();
            if (card->isKindOf("Slash"))
                card_name = "slash";
            if (card_name == name) {
                has = true;
                break;
            }
        }
        if (has) return false;
        ServerPlayer *target;
        if (use.card->isKindOf("Collateral")) {
			QStringList tos;
			tos.append(use.card->toString());
			foreach (ServerPlayer *t, use.to)
				tos.append(t->objectName());
			room->setPlayerProperty(player, "extra_collateral", tos.join("+"));
            room->askForUseCard(player, "@@yidian", "@yidian:" + name);
			target = player->tag["ExtraCollateralTarget"].value<ServerPlayer *>();
			player->tag.remove("ExtraCollateralTarget");
        } else {
            player->tag["YidianData"] = data;
            target = room->askForPlayerChosen(player, ava, objectName(), "@yidian-invoke:" + name, true);
        }
        if (!target) return false;
        LogMessage log;
        log.type = "#QiaoshuiAdd";
        log.from = player;
        log.to << target;
        log.card_str = use.card->toString();
        log.arg = "yidian";
        room->sendLog(log);
        room->doAnimate(QSanProtocol::S_ANIMATE_INDICATE, player->objectName(), target->objectName());
        room->notifySkillInvoked(player, objectName());
        room->broadcastSkillInvoke(objectName());
        use.to.append(target);
        room->sortByActionOrder(use.to);
        if (use.card->isKindOf("Collateral")) {
            ServerPlayer *victim = target->tag["collateralVictim"].value<ServerPlayer *>();
            if (victim) {
                LogMessage log;
                log.type = "#CollateralSlash";
                log.from = player;
                log.to << victim;
                room->sendLog(log);
                room->doAnimate(QSanProtocol::S_ANIMATE_INDICATE, target->objectName(), victim->objectName());
            }
        }
        data = QVariant::fromValue(use);
        return false;
    }
};

class YidianTargetMod : public TargetModSkill
{
public:
    YidianTargetMod() : TargetModSkill("#yidian-target")
    {
        frequency = NotFrequent;
        pattern = ".";
    }

    int getDistanceLimit(const Player *, const Card *card, const Player *) const
    {
        if (card->hasFlag("yidian_distance") && (card->isNDTrick() || card->isKindOf("BasicCard")))
            return 1000;
        else
            return 0;
    }
};

TunanCard::TunanCard()
{
}

void TunanCard::onEffect(CardEffectStruct &effect) const
{
    Room *room = effect.from->getRoom();
    QList<int> ids = room->getNCards(1, false);
    room->returnToTopDrawPile(ids);

    LogMessage log;
    log.type = "$ViewDrawPile";
    log.from = effect.to;
    log.arg = QString::number(1);
    log.card_str = IntList2StringList(ids).join("+");
    room->sendLog(log, effect.to);

    room->fillAG(ids, effect.to);
    room->askForAG(effect.to, ids, true, "tunan");

    QStringList choices;
    QList<ServerPlayer *> players, slash_to;
    const Card *card = Sanguosha->getCard(ids.first());
    card->setFlags("tunan_distance");
    if (effect.to->canUse(card))
        choices << "use";
    card->setFlags("-tunan_distance");

    Slash *slash = new Slash(card->getSuit(), card->getNumber());
    slash->addSubcard(card);
    slash->setSkillName("_tunan");
    slash->deleteLater();

    foreach (ServerPlayer *p, room->getAlivePlayers()) {
        if (effect.to->canSlash(p, slash, true))
            slash_to << p;
    }
    if (!slash_to.isEmpty())
        choices << "slash";

    if (choices.isEmpty()) {
        room->clearAG(effect.to);
        return;
    }

    QString choice = room->askForChoice(effect.to, "tunan", choices.join("+"), QVariant::fromValue(card));
    room->clearAG(effect.to);
    room->addPlayerMark(effect.to, "tunan_id-PlayClear", ids.first() + 1);

    ServerPlayer *target = NULL;
    if (choice == "use") {
        if (card->targetFixed())
            room->useCard(CardUseStruct(card, effect.to, effect.to), false);
        else {
            if (!room->askForUseCard(effect.to, "@@tunan1!", "@tunan1:" + card->objectName(), 1)) {
                if (card->targetFixed())
                    target = effect.to;
                else
                    target = players.at(qrand() % players.length());

                if (target != NULL) {
                    if (card->isKindOf("Collateral")) {
                        QList<ServerPlayer *> victims;
                        foreach (ServerPlayer *p, room->getOtherPlayers(target)) {
                            if (target->canSlash(p, NULL, true))
                                victims << p;
                        }
                        Q_ASSERT(!victims.isEmpty());
                        target->tag["collateralVictim"] = QVariant::fromValue((victims.at(qrand() % victims.length())));
                    }
                    room->useCard(CardUseStruct(card, effect.to, target), false);
                }
            }
        }
    } else {
        if (!room->askForUseCard(effect.to, "@@tunan2!", "@tunan2", 2)) {
            target = slash_to.at(qrand() % slash_to.length());
            if (target != NULL)
                room->useCard(CardUseStruct(slash, effect.to, target), false);
        }
    }
    if (card->hasFlag("tunan_distance"))
        card->setFlags("-tunan_distance");
    room->setPlayerMark(effect.to, "tunan_id-PlayClear", 0);
}

class Tunan : public ZeroCardViewAsSkill
{
public:
    Tunan() : ZeroCardViewAsSkill("tunan")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("TunanCard");
    }

    bool isEnabledAtResponse(const Player *, const QString &pattern) const
    {
        return pattern == "@@tunan1!" || pattern == "@@tunan2!";
    }

    const Card *viewAs() const
    {
        QString pattern = Sanguosha->currentRoomState()->getCurrentCardUsePattern();
        if (pattern == "@@tunan1!") {
            int id = Self->getMark("tunan_id-PlayClear") - 1;
            if (id < 0) return NULL;
            const Card *card = Sanguosha->getEngineCard(id);
            card->setFlags("tunan_distance");
            return card;
        } else if (pattern == "@@tunan2!") {
            int id = Self->getMark("tunan_id-PlayClear") - 1;
            if (id < 0) return NULL;
            const Card *card = Sanguosha->getEngineCard(id);
            Slash *slash = new Slash(card->getSuit(), card->getNumber());
            slash->addSubcard(card);
            slash->setSkillName("_tunan");
            return slash;
        } else
            return new TunanCard;
    }
};

class TunanTargetMod : public TargetModSkill
{
public:
    TunanTargetMod() : TargetModSkill("#tunan-target")
    {
        frequency = NotFrequent;
        pattern = ".";
    }

    int getDistanceLimit(const Player *, const Card *card, const Player *) const
    {
        if (card->hasFlag("tunan_distance"))
            return 1000;
        else
            return 0;
    }
};

class Bijing : public TriggerSkill
{
public:
    Bijing() : TriggerSkill("bijing")
    {
        events << EventPhaseStart << CardsMoveOneTime << EventLoseSkill;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() == Player::Finish && player->hasSkill(this)) {
                if (player->isKongcheng()) return false;
                const Card *card = room->askForCard(player, ".|.|.|hand", "bijing-invoke", data, Card::MethodNone);
                if (!card) return false;
                LogMessage log;
                log.type = "#InvokeSkill";
                log.from = player;
                log.arg = objectName();
                room->sendLog(log);
                room->notifySkillInvoked(player, objectName());
                player->peiyin(this);

                int id = card->getSubcards().first();
                if (!player->handCards().contains(id)) return false;
                QVariantList bijing = player->tag["BijingIds"].toList();
                if (!bijing.contains(QVariant(id))) {
                    bijing << id;
                    room->setCardTip(id, objectName());
                }
                player->tag["BijingIds"] = bijing;
            } else if (player->getPhase() == Player::Start && player->hasSkill(this)) {
                QVariantList bijing = player->tag["BijingIds"].toList();
                QList<int> ids = VariantList2IntList(bijing);
                player->tag.remove("BijingIds");
                if (ids.isEmpty()) return false;

                DummyCard *dummy = new DummyCard();
                foreach (int id, player->handCards()) {
                    if (!ids.contains(id)) continue;
                    room->setCardTip(id, "-bijing");
                    if (player->canDiscard(player, id))
                        dummy->addSubcard(id);
                }
                if (dummy->subcardsLength() > 0) {
                    room->sendCompulsoryTriggerLog(player, objectName(), true, true);
                    room->throwCard(dummy, player, NULL);
                }
                delete dummy;
            } else if (player->getPhase() == Player::Discard) {
                int n = player->getMark("bijing_lose-Clear");
                if (n <= 0) return false;
                room->setPlayerMark(player, "bijing_lose-Clear", 0);
                QList<ServerPlayer *> losers;
                foreach (ServerPlayer *p, room->getAlivePlayers()) {
                    if (p->hasSkill(this)) {
                        int n = p->getMark("bijing_lose_from-Clear");
                        if (n > 0) {
                            for (int i = 0; i < n; i++) {
                                losers << p;
                            }
                            room->setPlayerMark(p, "bijing_lose_from-Clear", 0);
                        }
                    }
                }
                if (losers.isEmpty()) return false;

                int num = qMin(n, losers.length());
                for (int i = 0; i < num; i++) {
                    if (player->isDead()) return false;
                    foreach (ServerPlayer *p, losers) {
                        if (p->isDead() || !p->hasSkill(this))
                            losers.removeOne(p);
                    }
                    if (losers.isEmpty()) return false;
                    if (player->isNude()) {
                        LogMessage log;
                        log.type = "#BijingKongcheng";
                        log.from = losers.first();
                        log.to << player;
                        log.arg = objectName();
                        room->sendLog(log);
                        room->notifySkillInvoked(losers.first(), objectName());
                        room->broadcastSkillInvoke(objectName());
                        return false;
                    }
                    room->sendCompulsoryTriggerLog(losers.first(), objectName(), true, true);
                    losers.removeFirst();
                    room->askForDiscard(player, objectName(), 2, 2, false, true);
                    if (!player->canDiscard(player, "he")) return false;
                }
          }
        } else if (event == EventLoseSkill) {
            if (data.toString() != objectName()) return false;
            player->tag.remove("BijingIds");
        } else {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.from == player && player->hasSkill(this) && !player->hasFlag("CurrentPlayer")
				&& move.from_places.contains(Player::PlaceHand)) {
                ServerPlayer *current = room->getCurrent();
                if (!current || current->isDead()) return false;
                QVariantList bijing = player->tag["BijingIds"].toList();
                QList<int> ids = VariantList2IntList(bijing);
                foreach (int id, move.card_ids) {
                    if (ids.contains(id)) {
                        ids.removeOne(id);
                        room->addPlayerMark(player, "bijing_lose_from-Clear");
                        room->addPlayerMark(current, "bijing_lose-Clear");
                    }
                }
                QVariantList new_bijing = IntList2VariantList(ids);
                player->tag["BijingIds"] = new_bijing;
            }
        }
        return false;
    }
};

class Guanchao : public TriggerSkill
{
public:
    Guanchao() : TriggerSkill("guanchao")
    {
        events << EventPhaseStart << CardUsed << EventPhaseChanging;
        frequency = Frequent;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() != Player::Play) return false;
            if (!player->askForSkillInvoke(this)) return false;
            room->broadcastSkillInvoke(objectName());
            QString choice = room->askForChoice(player, objectName(), "up+down");
            LogMessage log;
            log.type = "#FumianFirstChoice";
            log.from = player;
            log.arg = "guanchao:" + choice;
            room->sendLog(log);
            room->setPlayerFlag(player, "guanchao_" + choice);
            room->setPlayerMark(player, "guanchao-PlayClear", -1); //避免第一张使用的牌点数为0的问�?
        } else if (event == EventPhaseChanging) {
            PhaseChangeStruct change = data.value<PhaseChangeStruct>();
            if (change.from != Player::Play) return false;
            if (player->hasFlag("guanchao_up"))
                room->setPlayerFlag(player, "-guanchao_up");
            if (player->hasFlag("guanchao_down"))
                room->setPlayerFlag(player, "-guanchao_down");
        } else {
            const Card *card = NULL;
            if (event == CardUsed){
                CardUseStruct use = data.value<CardUseStruct>();
                if (use.card->isKindOf("SkillCard")) return false;
                card = use.card;
			}
            if (!card) return false;

            int mark = player->getMark("guanchao-PlayClear");
            int num = card->getNumber();
            if (mark < 0) {
                room->setPlayerMark(player, "guanchao-PlayClear", num);
                return false;
            }

            if (player->hasFlag("guanchao_up")) {
                if (num > mark) {
                    room->setPlayerMark(player, "guanchao-PlayClear", num);
                    room->sendCompulsoryTriggerLog(player, objectName(), true, true);
                    player->drawCards(1, objectName());
                } else {
                    room->setPlayerFlag(player, "-guanchao_up");
                }
            } else if (player->hasFlag("guanchao_down")) {
                if (num < mark) {
                    room->setPlayerMark(player, "guanchao-PlayClear", num);
                    room->sendCompulsoryTriggerLog(player, objectName(), true, true);
                    player->drawCards(1, objectName());
                } else {
                    room->setPlayerFlag(player, "-guanchao_down");
                }
            }
        }
        return false;
    }
};

class Xunxian : public TriggerSkill
{
public:
    Xunxian() : TriggerSkill("xunxian")
    {
        events << BeforeCardsMove;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        if (!room->hasCurrent()) return false;
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (move.to_place != Player::DiscardPile) return false;
        if ((move.from_places.contains(Player::PlaceTable) && (move.reason.m_reason == CardMoveReason::S_REASON_USE ||
             move.reason.m_reason == CardMoveReason::S_REASON_LETUSE)) || move.reason.m_reason == CardMoveReason::S_REASON_RESPONSE) {
            const Card *card = move.reason.m_extraData.value<const Card *>();
            if (!card || card->isKindOf("SkillCard")) return false;
            ServerPlayer *from = room->findPlayerByObjectName(move.reason.m_playerId);
            if (!from || from->isDead() || !from->hasSkill(this)) return false;
            if (from->getMark("xunxian-Clear") > 0 || (room->getCurrent() && room->getCurrent() == from)) return false;
            if (move.reason.m_reason == CardMoveReason::S_REASON_USE || move.reason.m_reason == CardMoveReason::S_REASON_LETUSE) {
                if (!room->CardInPlace(card, Player::PlaceTable)) return false;
            }

            QList<ServerPlayer *> targets;
            foreach (ServerPlayer *p, room->getOtherPlayers(from)) {
                if (p->getHandcardNum() > from->getHandcardNum())
                    targets << p;
            }
            if (targets.isEmpty()) return false;
            ServerPlayer *target = room->askForPlayerChosen(from, targets, objectName(), "@xunxian-give:" + card->objectName(), true, true);
            if (!target) return false;
            room->broadcastSkillInvoke(objectName());
            room->addPlayerMark(from, "xunxian-Clear");
            CardMoveReason reason(CardMoveReason::S_REASON_GIVE, from->objectName(), target->objectName(), "xunxian", QString());
            room->obtainCard(target, card, reason, true);

            QList<int> ids;
            if (card->isVirtualCard())
                ids = card->getSubcards();
            else
                ids << card->getEffectiveId();
            move.removeCardIds(ids);
            data = QVariant::fromValue(move);
        }
        return false;
    }
};

class Guanwei : public TriggerSkill
{
public:
    Guanwei() : TriggerSkill("guanwei")
    {
        events << EventPhaseEnd << CardFinished << EventPhaseChanging;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    int getPriority(TriggerEvent) const
    {
        return 0;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseEnd) {
            if (player->getPhase() != Player::Play) return false;
            foreach (ServerPlayer *p, room->findPlayersBySkillName(objectName())) {
                if (player->isDead()) return false;
                if (player->getMark("guanwei_disable-Clear") > 0 || player->getMark("guanwei_num-Clear") < 2) return false;
                if (p->isDead() || !p->hasSkill(this) || p->getMark("guanwei_used-Clear") > 0 || !p->canDiscard(p, "he")) continue;
                const Card *card = room->askForCard(p, "..", "guanwei-invoke:" + player->objectName(), QVariant::fromValue(player), objectName());
                if (!card) continue;
                room->broadcastSkillInvoke(objectName());
                room->addPlayerMark(p, "guanwei_used-Clear");
                player->drawCards(2, objectName());
                if (player->isDead()) return false;

                room->addPlayerHistory(player, ".");
                foreach (ServerPlayer *p, room->getAllPlayers(true)) {
                    foreach (QString mark, p->getMarkNames()) {
                        if (mark.endsWith("-PlayClear") && p->getMark(mark) > 0)
                            room->setPlayerMark(p, mark, 0);
                    }
                }

                RoomThread *thread = room->getThread();
                if (!thread->trigger(EventPhaseStart, room, player)) {
                    thread->trigger(EventPhaseProceeding, room, player);
                }
                thread->trigger(EventPhaseEnd, room, player);
            }
        } else if (event == EventPhaseChanging) {
            PhaseChangeStruct change = data.value<PhaseChangeStruct>();
            if (change.to != Player::NotActive) return false;
            room->setPlayerProperty(player, "guanwei_used_suit", QString());
        } else {
            if (player->isDead()) return false;
            //if (player->getPhase() == Player::NotActive) return false;
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->isKindOf("SkillCard")) return false;
            room->addPlayerMark(player, "guanwei_num-Clear");
            QString suit = use.card->getSuitString();
            QString used_suit = player->property("guanwei_used_suit").toString();
            if (used_suit != QString() && used_suit != suit)
                room->addPlayerMark(player, "guanwei_disable-Clear");
            else if (used_suit == QString())
                room->setPlayerProperty(player, "guanwei_used_suit", suit);
        }
        return false;
    }
};

class Gongqing : public TriggerSkill
{
public:
    Gongqing() : TriggerSkill("gongqing")
    {
        events << DamageInflicted;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (!damage.from || damage.from->isDead()) return false;
        int n = damage.from->getAttackRange();
        if (n == 3) return false;

        LogMessage log;
        log.from = player;
        log.to << damage.from;
        log.arg = QString::number(damage.damage);
        if (n < 3) {
            if (damage.damage <= 1) return false;
            log.type = "#GongqingReduce";
            log.arg2 = QString::number(1);
            room->sendLog(log);
            room->notifySkillInvoked(player, objectName());
            room->broadcastSkillInvoke(objectName());
            damage.damage = 1;
        } else {
            log.type = "#GongqingAdd";
            log.arg2 = QString::number(++damage.damage);
            room->sendLog(log);
            room->notifySkillInvoked(player, objectName());
            room->broadcastSkillInvoke(objectName());
        }
        data = QVariant::fromValue(damage);
        return false;
    }
};

QuxiCard::QuxiCard()
{
    mute = true;
}

bool QuxiCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    if (to_select == Self || targets.length() >= 2) return false;

    QString pattern = Sanguosha->getCurrentCardUsePattern();
    if (!pattern.startsWith("@@quxi")) return false;
    if (pattern.endsWith("1")) {
        if (targets.isEmpty()) return true;
        if (targets.length() == 1)
            return to_select->getHandcardNum() != targets.first()->getHandcardNum();
    } else if (pattern.endsWith("2")) {
        if (!targets.isEmpty()) {
            if (targets.first()->getMark("&quxifeng") > 0 || targets.first()->getMark("&quxiqian") > 0)
                return true;
            else
                return false;
        }
        QString death_name = Self->property("QuxiDeathPlayer").toString();
        //const Player *death = Self->findChild<const Player *>(death_name);  �Ҳ���death
        const Player *death = NULL;
        foreach (const Player *p, Self->getSiblings()) {
            if (p->objectName() == death_name) {
                death = p;
                break;
            }
        }
        if (death) {
            if (death->getMark("&quxifeng") > 0 || death->getMark("&quxiqian") > 0)
                return true;
            else
                return to_select->getMark("&quxifeng") > 0 || to_select->getMark("&quxiqian") > 0;
        } else if (!death)
            return to_select->getMark("&quxifeng") > 0 || to_select->getMark("&quxiqian") > 0;
    } else if (pattern.endsWith("3")) {
        if (targets.isEmpty())
            return to_select->getMark("&quxifeng") > 0 || to_select->getMark("&quxiqian") > 0;
        else
            return true;
    }
    return false;
}

bool QuxiCard::targetsFeasible(const QList<const Player *> &targets, const Player *) const
{
    QString pattern = Sanguosha->getCurrentCardUsePattern();
    if (!pattern.startsWith("@@quxi")) return false;
    if (!pattern.endsWith("2"))
        return targets.length() == 2;
    else
        return targets.length() >= 1;
}

void QuxiCard::onUse(Room *room, CardUseStruct &card_use) const
{
    QString pattern = Sanguosha->getCurrentCardUsePattern();
    if (!pattern.startsWith("@@quxi")) return;
    if (pattern.endsWith("1"))
        SkillCard::onUse(room, card_use);
    else {
        CardUseStruct use = card_use;
        QVariant data = QVariant::fromValue(use);
        RoomThread *thread = room->getThread();

        thread->trigger(PreCardUsed, room, card_use.from, data);
        use = data.value<CardUseStruct>();

        room->broadcastSkillInvoke("quxi");

        LogMessage log;
        log.from = card_use.from;
        log.to << card_use.to;
        log.type = "#UseCard";
        log.card_str = toString();
        room->sendLog(log);

        thread->trigger(CardUsed, room, card_use.from, data);
        use = data.value<CardUseStruct>();
        thread->trigger(CardFinished, room, card_use.from, data);
    }
}

void QuxiCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const
{
    QString pattern = Sanguosha->getCurrentCardUsePattern();
    if (!pattern.startsWith("@@quxi")) return;

    if (pattern.endsWith("1")) {
        ServerPlayer *more, *less;
        if (targets.first()->getHandcardNum() > targets.last()->getHandcardNum()) {
            more = targets.first();
            less = targets.last();
        } else {
            more = targets.last();
            less = targets.first();
        }
        if (more->isNude()) return;
        int id = room->askForCardChosen(less, more, "he", "quxi");
        CardMoveReason reason(CardMoveReason::S_REASON_EXTRACTION, less->objectName());
        room->obtainCard(less, Sanguosha->getCard(id), reason, room->getCardPlace(id) != Player::PlaceHand);
        if (less->isAlive())
            less->gainMark("&quxifeng");
        if (more->isAlive())
            more->gainMark("&quxiqian");
    } else {
        ServerPlayer *first = NULL, *last = NULL;
        QStringList choices;
        if (targets.length() == 1 && pattern.endsWith("2")) {
            QString death_name = source->property("QuxiDeathPlayer").toString();
            ServerPlayer *death = room->findChild<ServerPlayer *>(death_name);
            if (!death) return;
            first = death;
            last = targets.first();
        } else if (targets.length() >= 2) {
            first = targets.first();
            last = targets.last();
        }
        if (!first || !last) return;

        if (first->getMark("&quxifeng") > 0)
            choices << "feng";
        if (first->getMark("&quxiqian") > 0)
            choices << "qian";
        if (choices.isEmpty()) return;

        QString mark, choice = room->askForChoice(source, "quxi", choices.join("+"), QVariant::fromValue(first));
        mark = "&quxi" + choice;
        int num = first->getMark(mark);
        first->loseAllMarks(mark);
        last->gainMark(mark, num);
    }
}

class QuxiVS : public ZeroCardViewAsSkill
{
public:
    QuxiVS() : ZeroCardViewAsSkill("quxi")
    {
    }

    bool isEnabledAtPlay(const Player *) const
    {
        return false;
    }

    bool isEnabledAtResponse(const Player *, const QString &pattern) const
    {
        return pattern.startsWith("@@quxi");
    }

    const Card *viewAs() const
    {
        return new QuxiCard;
    }
};

class Quxi : public TriggerSkill
{
public:
    Quxi() : TriggerSkill("quxi")
    {
        events << EventPhaseEnd << Death << RoundStart;
        view_as_skill = new QuxiVS;
        frequency = Limited;
        limit_mark = "@quxiMark";
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseEnd) {
            if (player->getPhase() != Player::Play || player->getMark("@quxiMark") <= 0 || player->isSkipped(Player::Discard)) return false;
            if (!player->askForSkillInvoke(this)) return false;
            room->broadcastSkillInvoke(objectName());
            room->doSuperLightbox(player, "quxi");
            room->removePlayerMark(player, "@quxiMark");

            player->skip(Player::Discard);
            if (player->faceUp())
                player->turnOver();
            if (player->isDead() || room->alivePlayerCount() <= 2) return false;
            if (room->askForUseCard(player, "@@quxi1", "@quxi1", 1, Card::MethodNone)) return false;

            QList<ServerPlayer *> a_list;
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                int hand = p->getHandcardNum();
                foreach (ServerPlayer *pp, room->getOtherPlayers(player)) {
                    if (pp == p || pp->getHandcardNum() == hand) continue;
                    a_list << p;
                    break;
                }
            }
            if (a_list.isEmpty()) return false;
            ServerPlayer *a = a_list.at(qrand() % a_list.length());
            int hand = a->getHandcardNum();

            QList<ServerPlayer *> b_list;
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (p == a || p->getHandcardNum() == hand) continue;
                b_list << p;
            }
            if (b_list.isEmpty()) return false;
            ServerPlayer *b = b_list.at(qrand() % b_list.length());

            ServerPlayer *more, *less;
            if (a->getHandcardNum() > b->getHandcardNum()) {
                more = a;
                less = b;
            } else {
                more = b;
                less = a;
            }

            QList<ServerPlayer *> tos;
            tos << a << b;
            room->sortByActionOrder(tos);
            LogMessage log;
            log.from = player;
            log.to << tos;
            log.type = "#ChoosePlayerWithSkill";
            log.arg = objectName();
            room->sendLog(log);
            foreach (ServerPlayer *p, tos)
                room->doAnimate(1, player->objectName(), p->objectName());

            if (more->isNude()) return false;
            int id = room->askForCardChosen(less, more, "he", objectName());
            CardMoveReason reason(CardMoveReason::S_REASON_EXTRACTION, less->objectName());
            room->obtainCard(less, Sanguosha->getCard(id), reason, room->getCardPlace(id) != Player::PlaceHand);
            if (less->isAlive())
                less->gainMark("&quxifeng");
            if (more->isAlive())
                more->gainMark("&quxiqian");
        } else if (event == RoundStart) {
            if (room->alivePlayerCount() < 3) return false;
            bool can_transfer = false;
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (p->getMark("&quxifeng") > 0 || p->getMark("&quxiqian") > 0) {
                    can_transfer = true;
                    break;
                }
            }
            if (!can_transfer) return false;
            room->askForUseCard(player, "@@quxi3", "@quxi3", 3, Card::MethodNone);
        } else {
            if (room->alivePlayerCount() < 2) return false;
            DeathStruct death = data.value<DeathStruct>();
            if (death.who == player) return false;
            bool can_transfer = false;
            foreach (ServerPlayer *p, room->getAllPlayers(true)) {
                if (p->getMark("&quxifeng") > 0 || p->getMark("&quxiqian") > 0) {
                    can_transfer = true;
                    break;
                }
            }
            if (!can_transfer) return false;
            room->setPlayerProperty(player, "QuxiDeathPlayer", death.who->objectName());
            room->askForUseCard(player, "@@quxi2", "@quxi2", 2, Card::MethodNone);
            room->setPlayerProperty(player, "QuxiDeathPlayer", QString());
        }
        return false;
    }
};

class QuxiDraw : public DrawCardsSkill
{
public:
    QuxiDraw() : DrawCardsSkill("#quxi")
    {
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && (target->getMark("&quxifeng") > 0 || target->getMark("&quxiqian") > 0);
    }

    int getDrawNum(ServerPlayer *player, int n) const
    {
        Room *room = player->getRoom();
        int feng = player->getMark("&quxifeng"), qian = player->getMark("&quxiqian");
        if (feng == qian) return n;

        LogMessage log;
        log.type = "#ZhenguEffect";
        log.from = player;
        log.arg = "quxi";
        room->sendLog(log);
        room->broadcastSkillInvoke("quxi");

        return n + feng - qian;
    }
};

class Bixiong : public TriggerSkill
{
public:
    Bixiong() : TriggerSkill("bixiong")
    {
        events << CardsMoveOneTime;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->getPhase() != Player::Discard) return false;
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (move.from != player) return false;
        if ((move.reason.m_reason & CardMoveReason::S_MASK_BASIC_REASON) == CardMoveReason::S_REASON_DISCARD) {
            QString mark = "&bixiong+";
            for (int i = 0; i < move.card_ids.length(); i++) {
                if (move.from_places.at(i) != Player::PlaceHand) continue;
                const Card *card = Sanguosha->getCard(move.card_ids.at(i));
                QString suit = card->getSuitString() + "_char";
                if (mark.contains(suit)) continue;
                mark = mark + "+" + suit;
            }
            if (mark == "&bixiong+") return false;
            room->sendCompulsoryTriggerLog(player, this);
            foreach (QString m, player->getMarkNames()) {
                if (!m.startsWith("&bixiong+")) continue;
                room->setPlayerMark(player, m, 0);
            }
            room->addPlayerMark(player, mark);
        }
        return false;
    }
};

class BixiongClear : public PhaseChangeSkill
{
public:
    BixiongClear() : PhaseChangeSkill("#bixiong-clear")
    {
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::RoundStart) return false;
        foreach (QString m, player->getMarkNames()) {
            if (!m.startsWith("&bixiong+")) continue;
            room->setPlayerMark(player, m, 0);
        }
        return false;
    }
};

class BixiongProhibit : public ProhibitSkill
{
public:
    BixiongProhibit() : ProhibitSkill("#bixiong-prohibit")
    {
    }

    bool isProhibited(const Player *, const Player *to, const Card *card, const QList<const Player *> &) const
    {
        foreach (QString m, to->getMarkNames()) {
            if (!m.startsWith("&bixiong+") || to->getMark(m) <= 0) continue;
            return m.contains(card->getSuitString() + "_char");
        }
        return false;
    }
};

class Juanxia : public TriggerSkill
{
public:
    Juanxia(const QString &juanxia) : TriggerSkill(juanxia), juanxia(juanxia)
    {
        events << EventPhaseChanging;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
        ServerPlayer *t = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@juanxia-invoke", true, true);
        if (!t) return false;
        player->peiyin(objectName());

        int n = 2;
        if (objectName() == "tenyearjuanxia")
            n = 3;

        int num = 0;
        QStringList choices;
        try {
            for (int i = 0; i < n; i++) {
                if (player->isDead() || t->isDead()) return false;

                QStringList cards;
                QList<const SingleTargetTrick *>singles = Sanguosha->findChildren<const SingleTargetTrick *>();
                foreach (const SingleTargetTrick *st, singles) {
                    if (!player->canUse(st, t, true)) continue;
                    QString name = st->objectName();
                    if (name.startsWith("_")) continue;
                    if (!ServerInfo.Extensions.contains("!" + st->getPackage()) && st->isNDTrick()
                        && !cards.contains(st->objectName()) && !st->isKindOf("Nullification") && !choices.contains(name))
                        cards << name;
                }
                if (cards.isEmpty()) break;

                if (i != 0)
                    cards << "cancel";

                QString card_name = room->askForChoice(player, objectName(), cards.join("+"), QVariant::fromValue(t));
                if (card_name == "cancel") break;

                choices << card_name;

                Card *card = Sanguosha->cloneCard(card_name);
                if (!card) continue;
                card->setSkillName("_" + juanxia);
                card->deleteLater();
                if (!player->canUse(card, t, true)) continue;
                QList<ServerPlayer *> tos;
				tos << t;
                if (card->isKindOf("Collateral")) {
                    QList<ServerPlayer *> victims;
                    foreach (ServerPlayer *p, room->getOtherPlayers(t)) {
                        if (t->canSlash(p))
                            victims << p;
                    }
                    if (victims.isEmpty()) continue;

                    ServerPlayer *victim = room->askForPlayerChosen(player, victims, "juanxia_collateral", "@zenhui-collateral:" + t->objectName());
					tos << victim;
                }

                num++;
                room->useCard(CardUseStruct(card, player, tos));
            }
        }
        catch (TriggerEvent triggerEvent) {
            if (triggerEvent == TurnBroken || triggerEvent == StageChange) {
                if (num > 0 && t->isAlive())
                    room->addPlayerMark(t, QString("&%1+#%2").arg(objectName()).arg(player->objectName()), num);
            }
            throw triggerEvent;
        }

        if (num > 0 && t->isAlive())
            room->addPlayerMark(t, QString("&%1+#%2").arg(objectName()).arg(player->objectName()), num);
        return false;
    }

private:
    QString juanxia;
};

class JuanxiaSlash : public TriggerSkill
{
public:
    JuanxiaSlash(const QString &juanxia) : TriggerSkill("#" + juanxia + "-slash"), juanxia(juanxia)
    {
        events << EventPhaseChanging;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;

        QList<ServerPlayer *> tos;
        QHash<ServerPlayer *, int> hash;

        foreach (QString mark, player->getMarkNames()) {
            int mark_num = player->getMark(mark);
            if (!mark.startsWith("&" + juanxia + "+#") || mark_num <= 0) continue;
            QStringList marks = mark.split("#");
            if (marks.length() != 2) continue;
            room->setPlayerMark(player, mark, 0);
            ServerPlayer *to = room->findChild<ServerPlayer *>(marks.last());
            if (!to || to->isDead()) continue;
            hash[to] = mark_num;
            tos << to;
        }
        if (tos.isEmpty()) return false;
        room->sortByActionOrder(tos);

        foreach (ServerPlayer *to, tos) {
            if (player->isDead()) return false;
            if (to->isDead() || !player->canSlash(to, false)) continue;

            int mark_num = hash[to];
            if (mark_num <= 0) continue;

            LogMessage log;
            log.type = "#ZhenguEffect";
            log.from = to;
            log.arg = juanxia;
            room->sendLog(log);
            room->notifySkillInvoked(to, juanxia);

            QString prompt = juanxia + "_slash:" + to->objectName() + "::" + QString::number(mark_num);
            if (!player->askForSkillInvoke(juanxia + "_slash", prompt, false)) continue;

            for (int i = 0; i < mark_num; i++) {
                if (player->isDead()) return false;
                if (to->isDead() || !player->canSlash(to, false)) break;

                Slash *slash = new Slash(Card::NoSuit, 0);
                slash->setSkillName("_" + juanxia);
                slash->deleteLater();
                room->useCard(CardUseStruct(slash, player, to));
            }
        }
        return false;
    }

private:
    QString juanxia;
};

class Dingcuo : public TriggerSkill
{
public:
    Dingcuo() : TriggerSkill("dingcuo")
    {
        events << Damage << Damaged;
        frequency = Frequent;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (!room->hasCurrent() || player->getMark("dingcuo-Clear") > 0) return false;
        if (!player->askForSkillInvoke(this)) return false;
        room->broadcastSkillInvoke(this);
        room->addPlayerMark(player, "dingcuo-Clear");

        QList<int> draw_ids = room->drawCardsList(player, 2, objectName());
        const Card *first = Sanguosha->getCard(draw_ids.first());
        const Card *last = Sanguosha->getCard(draw_ids.last());
        if (first->sameColorWith(last)) return false;
        if (player->canDiscard(player, "h"))
            room->askForDiscard(player, objectName(), 1, 1);
        return false;
    }
};

class Chijie : public TriggerSkill
{
public:
    Chijie() : TriggerSkill("chijie")
    {
        events << Damaged << DamageCaused << DamageDone << CardFinished;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == CardFinished) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->isKindOf("SkillCard") || use.card->hasFlag("chijie_damage_done")) return false;
            foreach (ServerPlayer *p, use.to) {
                if (p->isDead() || !p->hasSkill(this) || use.from == p || p->getMark("chijie-Clear") > 0 ||
                        !room->CardInPlace(use.card, Player::DiscardPile)) continue;
                room->addPlayerMark(p, "chijie-Clear");
                room->sendCompulsoryTriggerLog(p, this);
                room->obtainCard(p, use.card);
            }
        } else {
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.card || damage.card->isKindOf("SkillCard")) return false;
            if (event == Damaged) {
                if (!room->hasCurrent() || player->getMark("chijie-Clear") > 0 || player->isDead() || !player->hasSkill(this)) return false;
                if (room->getCardUser(damage.card) == player) return false;
                if (player->askForSkillInvoke(this, QString("chijie_damage:" + damage.card->objectName()))) {
                    room->addPlayerMark(player, "chijie-Clear");
                    room->setCardFlag(damage.card, "chijie");
                    room->setCardFlag(damage.card, "chijie_" + player->objectName());
                }
            } else if (event == DamageCaused) {
                if (damage.to->isDead() || damage.damage <= 0) return false;
                if (damage.card->hasFlag("chijie") && !damage.card->hasFlag("chijie_" + damage.to->objectName())) {
                    LogMessage log;
                    log.type = "#ChijiePrevent";
                    log.from = damage.to;
                    log.arg = objectName();
                    log.arg2 = QString::number(damage.damage);
                    room->sendLog(log);
                    return true;
                }
            } else
                room->setCardFlag(damage.card, "chijie_damage_done");
        }
        return false;
    }
};

YinjuCard::YinjuCard()
{
}

void YinjuCard::onEffect(CardEffectStruct &effect) const
{
    Room *room = effect.from->getRoom();
    room->doSuperLightbox(effect.from, "yinju");
    room->removePlayerMark(effect.from, "@yinjuMark");
    if (!room->hasCurrent()) return;
    room->addPlayerMark(effect.from, "yinju_from-Clear");
    room->addPlayerMark(effect.to, "yinju_to-Clear");
}

class YinjuVS : public ZeroCardViewAsSkill
{
public:
    YinjuVS() : ZeroCardViewAsSkill("yinju")
    {
        frequency = Limited;
        limit_mark = "@yinjuMark";
    }

    const Card *viewAs() const
    {
        return new YinjuCard;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getMark("@yinjuMark") > 0;
    }
};

class Yinju : public TriggerSkill
{
public:
    Yinju() : TriggerSkill("yinju")
    {
        events << DamageCaused << TargetSpecified;
        view_as_skill = new YinjuVS;
        frequency = Limited;
        limit_mark = "@yinjuMark";
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == DamageCaused) {
            DamageStruct damage = data.value<DamageStruct>();
            if (damage.to->isDead()) return false;
            if (player->getMark("yinju_from-Clear") <= 0 || damage.to->getMark("yinju_to-Clear") <= 0) return false;
            LogMessage log;
            log.type = damage.to->getLostHp() > 0 ? "#YinjuPrevent1" : "#YinjuPrevent2";
            log.from = player;
            log.to << damage.to;
            log.arg = objectName();
            log.arg2 = QString::number(damage.damage);
            room->sendLog(log);
            room->notifySkillInvoked(player, objectName());
            room->broadcastSkillInvoke(objectName());
            int n = qMin(damage.damage, damage.to->getMaxHp() - damage.to->getHp());
            if (n > 0)
                room->recover(damage.to, RecoverStruct(player, NULL, n, "yinju"));
            return true;
        } else {
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->isKindOf("SkillCard")) return false;
            if (player->getMark("yinju_from-Clear") <= 0) return false;
            foreach (ServerPlayer *p, use.to) {
                if (p->getMark("yinju_to-Clear") <= 0) continue;
                room->sendCompulsoryTriggerLog(player, objectName(), true, true);
                player->drawCards(1, objectName());
            }
        }
        return false;
    }
};

class OLFengji : public PhaseChangeSkill
{
public:
    OLFengji() : PhaseChangeSkill("olfengji")
    {
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Draw) return false;
        room->sendCompulsoryTriggerLog(player, this);
        QStringList choices, chosen;
        choices << "draw" << "slash" << "cancel";
        while (choices.length() > 1) {
            if (player->isDead()) return false;
            QString choice = room->askForChoice(player, "olfengji", choices.join("+"), QVariant(), chosen.join("+"));
            if (choice == "cancel") break;
            choices.removeOne(choice);
            chosen << choice;
            ServerPlayer *t = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@olfengji" + choice);
            room->doAnimate(1, player->objectName(), t->objectName());
            room->addPlayerMark(t, "&olfengji" + choice + "-SelfClear");
        }
        if (!chosen.contains("draw") && player->isAlive())
            room->addPlayerMark(player, "&olfengjidraw-SelfClear");
        if (!chosen.contains("slash") && player->isAlive())
            room->addPlayerMark(player, "&olfengjislash-SelfClear");
        return false;
    }
};

class OLFengjiDraw : public DrawCardsSkill
{
public:
    OLFengjiDraw() : DrawCardsSkill("#olfengji-draw")
    {
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive() && target->getMark("&olfengjidraw-SelfClear") > 0;
    }

    int getDrawNum(ServerPlayer *player, int n) const
    {
        Room *room = player->getRoom();
        LogMessage log;
        log.type = "#ZhenguEffect";
        log.from = player;
        log.arg = "olfengji";
        room->sendLog(log);
        room->broadcastSkillInvoke("olfengji");
        return n += 2 * player->getMark("&olfengjidraw-SelfClear");
    }
};

class OLFengjiTargetMod : public TargetModSkill
{
public:
    OLFengjiTargetMod() : TargetModSkill("#olfengji-target")
    {
        frequency = NotFrequent;
    }

    int getResidueNum(const Player *from, const Card *, const Player *) const
    {
        if (from->getPhase() == Player::Play)
            return qMax(0, 2 * from->getMark("&olfengjislash-SelfClear"));
        return 0;
    }
};

class JinHuaiyuan : public TriggerSkill
{
public:
    JinHuaiyuan() : TriggerSkill("jinhuaiyuan")
    {
        events << CardsMoveOneTime;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        QString InitialHandCard = player->property("InitialHandCards").toString();
        if (InitialHandCard.isEmpty()) return false;
        QList<int> InitialHandCards = StringList2IntList(InitialHandCard.split("+"));
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (move.from != player || !move.from_places.contains(Player::PlaceHand)) return false;
        for (int i = 0; i < move.card_ids.length(); i++) {
            if (player->isDead()) break;
            if (move.from_places.at(i) != Player::PlaceHand) continue;
            int id = move.card_ids.at(i);
            if (!InitialHandCards.contains(id)) continue;

            ServerPlayer *t = room->askForPlayerChosen(player, room->getAllPlayers(), objectName(), "@jinhuaiyuan-target", false, true);
            player->peiyin(this);

            QStringList choices;
            choices << "maxcards=" + t->objectName() << "attack=" + t->objectName() << "draw=" + t->objectName();
            QString choice = room->askForChoice(player, objectName(), choices.join("+"), QVariant::fromValue(t));
            if (choice.startsWith("maxcards"))
                room->addPlayerMark(t, "&jinhuaiyuanmaxcards");
            else if (choice.startsWith("attack"))
                room->addPlayerMark(t, "&jinhuaiyuanattack");
            else
                t->drawCards(1, objectName());
        }
        return false;
    }
};

class JinHuaiyuanDeath : public TriggerSkill
{
public:
    JinHuaiyuanDeath() : TriggerSkill("#jinhuaiyuan")
    {
        events << Death;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->hasSkill("jinhuaiyuan");
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DeathStruct death = data.value<DeathStruct>();
        if (death.who != player) return false;

        int max = player->getMark("&jinhuaiyuanmaxcards"), attack = player->getMark("&jinhuaiyuanattack");
        if (max <= 0 && attack <= 0) return false;

        QString prompt = QString("@jinhuaiyuan-death:%1::%2").arg(max).arg(attack);
        ServerPlayer *t = room->askForPlayerChosen(player, room->getOtherPlayers(player), "jinhuaiyuan", prompt, true, true);
        if (!t) return false;
        player->peiyin("jinhuaiyuan");

        room->setPlayerMark(player, "&jinhuaiyuanmaxcards", 0);
        room->setPlayerMark(player, "&jinhuaiyuanattack", 0);

        room->addPlayerMark(t, "&jinhuaiyuanmaxcards", max);
        room->addPlayerMark(t, "&jinhuaiyuanattack", max);
        return false;
    }
};

class JinHuaiyuanKeep : public MaxCardsSkill
{
public:
    JinHuaiyuanKeep() : MaxCardsSkill("#jinhuaiyuan-keep")
    {
        frequency = NotFrequent;
    }

    int getExtra(const Player *target) const
    {
        return target->getMark("&jinhuaiyuanmaxcards");
    }
};

class JinHuaiyuanAttack : public AttackRangeSkill
{
public:
    JinHuaiyuanAttack() : AttackRangeSkill("#jinhuaiyuan-attack")
    {
        frequency = NotFrequent;
    }

    int getExtra(const Player *target, bool) const
    {
        return target->getMark("&jinhuaiyuanattack");
    }
};

JinChongxinCard::JinChongxinCard()
{
}

bool JinChongxinCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && !to_select->isKongcheng() && Self != to_select;
}

void JinChongxinCard::onEffect(CardEffectStruct &effect) const
{
    ServerPlayer *from = effect.from, *to = effect.to;
    Room *room = from->getRoom();

    QList<ServerPlayer *> players;
    players << from << to;
    room->sortByActionOrder(players);

    foreach (ServerPlayer *p, players) {
        if (p->isDead() || p->isNude()) continue;

        QList<const Card *> recasts;
        foreach (const Card *c, p->getCards("he")) {
            if (p->isCardLimited(c, Card::MethodRecast, true)) continue;
            if (p->isCardLimited(c, Card::MethodRecast, false)) continue;
            recasts << c;
        }
        if (recasts.isEmpty()) continue;

        const Card *c = room->askForCard(p, "..", "@jinchongxin-recast", QVariant::fromValue(from), Card::MethodRecast);
        if (!c)
            c = recasts.at(qrand() % recasts.length());

        LogMessage log;
        log.type = "$RecastCard";
        log.from = p;
        log.card_str = c->toString();
        room->sendLog(log);

        room->moveCardTo(c, p, NULL, Player::DiscardPile, CardMoveReason(CardMoveReason::S_REASON_RECAST, p->objectName(), "jinchongxin", ""));
        p->drawCards(1, "recast");
    }
}

class JinChongxin : public ZeroCardViewAsSkill
{
public:
    JinChongxin() : ZeroCardViewAsSkill("jinchongxin")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        bool recast = false;
        foreach (const Card *c, player->getHandcards() + player->getEquips()) {
            if (player->isCardLimited(c, Card::MethodRecast, true)) continue;
            if (player->isCardLimited(c, Card::MethodRecast, false)) continue;
            recast = true;
            break;
        }
        return recast && !player->hasUsed("JinChongxinCard");
    }

    const Card *viewAs() const
    {
        return new JinChongxinCard;
    }
};

class JinDezhang : public PhaseChangeSkill
{
public:
    JinDezhang() : PhaseChangeSkill("jindezhang")
    {
        frequency = Wake;
        waked_skills = "jinweishu";
    }

    bool canWake(TriggerEvent, ServerPlayer *player, QVariant &, Room *) const
    {
        if (player->getPhase() != Player::Start || player->getMark(objectName()) > 0) return false;
        if (player->canWake(objectName())) return true;
        QString InitialHandCard = player->property("InitialHandCards").toString();
        if (InitialHandCard.isEmpty()) return true;
        return false;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        room->sendCompulsoryTriggerLog(player, this);
        room->doSuperLightbox(player, "jindezhang");
        room->addPlayerMark(player, objectName());
        if (room->changeMaxHpForAwakenSkill(player, -1, objectName()))
            room->acquireSkill(player, "jinweishu");
        return false;
    }
};

class JinWeishu : public TriggerSkill
{
public:
    JinWeishu() : TriggerSkill("jinweishu")
    {
        events << CardsMoveOneTime;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (move.reason.m_reason == CardMoveReason::S_REASON_DRAW) {
            if (move.to == player && move.to_place == Player::PlaceHand && move.from_places.contains(Player::DrawPile) &&
                    move.reason.m_skillName != objectName() && player->getPhase() != Player::Draw) {
                ServerPlayer *t = room->askForPlayerChosen(player, room->getAllPlayers(), objectName(), "@jinweishu-draw", false, true);
                player->peiyin(this);
                t->drawCards(1, objectName());
            }
        } else if ((move.reason.m_reason & CardMoveReason::S_MASK_BASIC_REASON) == CardMoveReason::S_REASON_DISCARD) {
            if (move.from == player && (move.from_places.contains(Player::PlaceHand) || move.from_places.contains(Player::PlaceEquip)) &&
                    player->getPhase() != Player::Discard) {
                for (int i = 0; i < move.card_ids.length(); i++) {
                    if (player->isDead()) break;
                    if (move.from_places.at(i) == Player::PlaceHand || move.from_places.at(i) == Player::PlaceEquip) {
                        QList<ServerPlayer *> targets;
                        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                            if (player->canDiscard(p, "he"))
                                targets << p;
                        }
                        if (targets.isEmpty()) break;
                        ServerPlayer *t = room->askForPlayerChosen(player, targets, "jinweishu_dis", "@jinweishu-discard", false, true);
                        player->peiyin(this);
                        int id = room->askForCardChosen(player, t, "he", objectName(), false, Card::MethodDiscard);
                        room->throwCard(id, t, player);
                    }
                }
            }
        }
        return false;
    }
};

class Xianlve : public PhaseChangeSkill
{
public:
    Xianlve() : PhaseChangeSkill("xianlve")
    {
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isLord() && target->getPhase() == Player::Start;
    }

    static QString getOldName(ServerPlayer *player)
    {
        QString old;
        foreach (QString mark, player->getMarkNames()) {
            if (!mark.startsWith("&xianlve+:+") || player->getMark(mark) <= 0) continue;
            QStringList marks = mark.split("+");
            if (marks.length() != 3) continue;
            old = marks.last();
            break;
        }
        return old;
    }

    static void changeTrick(ServerPlayer *player, QString trick_name)
    {
        QString old = getOldName(player);
        if (old == trick_name) return;
        Room *room = player->getRoom();
        if (!old.isEmpty())
            room->setPlayerMark(player, "&xianlve+:+" + old, 0);
        if (!trick_name.isEmpty())
            room->setPlayerMark(player, "&xianlve+:+" + trick_name, 1);
    }

    bool onPhaseChange(ServerPlayer *, Room *room) const
    {
        if (!isNormalGameMode(room->getMode()))
            return false;

        QList<int> all_tricks = Sanguosha->getRandomCards(), tricks;
        QStringList names;
        foreach (int id, all_tricks) {
            const Card *c = Sanguosha->getEngineCard(id);
            if (!c->isKindOf("TrickCard")) continue;
            QString name = c->objectName();
            if (names.contains(name)) continue;
            names << name;
            tricks << id;
        }
        if (tricks.isEmpty()) return false;

        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->isDead() || !p->hasSkill(this)) continue;
            if (!p->askForSkillInvoke(this)) continue;
            room->broadcastSkillInvoke(objectName());
            room->fillAG(tricks, p);
            int id = room->askForAG(p, tricks, false, objectName());
            room->clearAG(p);
            changeTrick(p, Sanguosha->getEngineCard(id)->objectName());
        }
        return false;
    }
};

class XianlveEffect : public TriggerSkill
{
public:
    XianlveEffect() : TriggerSkill("#xianlve-effect")
    {
        events << CardFinished;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!room->hasCurrent()) return false;
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("TrickCard")) return false;

        QString name = use.card->objectName();
        QList<int> all_tricks = Sanguosha->getRandomCards(), tricks;
        QStringList names;
        foreach (int id, all_tricks) {
            const Card *c = Sanguosha->getEngineCard(id);
            if (!c->isKindOf("TrickCard")) continue;
            QString name = c->objectName();
            if (names.contains(name)) continue;
            names << name;
            tricks << id;
        }

        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->isDead() || !p->hasSkill("xianlve")) continue;
            if (p->getMark("xianlve_used-Clear") > 0) continue;
            QString trick = Xianlve::getOldName(p);
            if (trick != name) continue;

            room->addPlayerMark(p, "xianlve_used-Clear");
            room->sendCompulsoryTriggerLog(p, "xianlve", true, true);

            QList<int> draw_ids = room->drawCardsList(p, 2, "xianlve"), ids;
            foreach (int id, draw_ids) {
                if (p->hasCard(id))
                    ids << id;
            }
            if (ids.isEmpty()) continue;

            QHash<ServerPlayer *, QStringList> hash;

            while (p->isAlive()) {
                CardsMoveStruct yiji_move = room->askForYijiStruct(p, ids, objectName(), true, false, true, -1,
                                            room->getOtherPlayers(p), CardMoveReason(), QString(), false, false);
                if (!yiji_move.to || yiji_move.card_ids.isEmpty()) break;

                QStringList id_strings = hash[(ServerPlayer *)yiji_move.to];
                foreach (int id, yiji_move.card_ids) {
                    id_strings << QString::number(id);
                    ids.removeOne(id);
                }
                hash[(ServerPlayer *)yiji_move.to] = id_strings;
                if (ids.isEmpty()) break;
            }

            QList<CardsMoveStruct> moves;
            foreach (ServerPlayer *pp, room->getOtherPlayers(p)) {
                if (pp->isDead()) continue;
                QList<int> ids = StringList2IntList(hash[pp]);
                if (ids.isEmpty()) continue;
                hash.remove(pp);
                CardsMoveStruct move(ids, p, pp, Player::PlaceHand, Player::PlaceHand,
                    CardMoveReason(CardMoveReason::S_REASON_GIVE, p->objectName(), pp->objectName(), "xianlve", QString()));
                moves.append(move);
            }
            if (!moves.isEmpty())
                room->moveCardsAtomic(moves, false);

            if (p->isAlive() && !tricks.isEmpty()) {
                room->fillAG(tricks, p);
                int id = room->askForAG(p, tricks, true, "xianlve");
                room->clearAG(p);
                QString name;
                if (id > 0)
                    name = Sanguosha->getEngineCard(id)->objectName();
                Xianlve::changeTrick(p, name);
            }
        }
        return false;
    }
};

ZaowangCard::ZaowangCard()
{
}

bool ZaowangCard::targetFilter(const QList<const Player *> &targets, const Player *, const Player *) const
{
    return targets.isEmpty();
}

void ZaowangCard::onEffect(CardEffectStruct &effect) const
{
    ServerPlayer *to = effect.to;
    Room *room = to->getRoom();

    room->removePlayerMark(effect.from, "@zaowangMark");
    room->doSuperLightbox(effect.from, "zaowang");

    room->gainMaxHp(to, 1, "zaowang");
    room->recover(to, RecoverStruct("zaowang", effect.from));
    to->drawCards(3, "zaowang");

    if (to->isDead()) return;
    room->setPlayerMark(to, "&zaowang", 1);
}

class ZaowangVS : public ZeroCardViewAsSkill
{
public:
    ZaowangVS() : ZeroCardViewAsSkill("zaowang")
    {
    }

    const Card *viewAs() const
    {
        return new ZaowangCard;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getMark("@zaowangMark") > 0;
    }
};

class Zaowang : public TriggerSkill
{
public:
    Zaowang() : TriggerSkill("zaowang")
    {
        events << Death << BeforeGameOverJudge;
        view_as_skill = new ZaowangVS;
        frequency = Limited;
        limit_mark = "@zaowangMark";
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *, QVariant &data) const
    {
        if (!isNormalGameMode(room->getMode())) return false;
        DeathStruct death = data.value<DeathStruct>();

        if (event == BeforeGameOverJudge) {
            if (!death.who->isLord()) return false;
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (p->getRole() == "loyalist" && p->getMark("&zaowang") > 0) {
                    LogMessage log;
                    log.type = "#ZhenguEffect";
                    log.from = p;
                    log.arg = "zaowang";
                    room->sendLog(log);
                    room->broadcastSkillInvoke("zaowang");

                    room->setPlayerMark(p, "&zaowang", 0);
                    room->setPlayerProperty(death.who, "role", "loyalist");
                    room->setPlayerProperty(p, "role", "lord");
                    break;
                }
            }
        } else {
            if (death.who->getRole() != "rebel" || death.who->getMark("&zaowang") <= 0) return false;
            if (!death.damage || !death.damage->from) return false;
            //if (!death.damage->from->getRole().startsWith("l")) return false;
            if (death.damage->from->getRole() == "lord" || death.damage->from->getRole() == "loyalist") {
                LogMessage log;
                log.type = "#ZhenguEffect";
                log.from = death.who;
                log.arg = "zaowang";
                room->sendLog(log);
                room->broadcastSkillInvoke("zaowang");
                room->gameOver("lord+loyalist");
            }
        }
        return false;
    }
};

JijieCard::JijieCard()
{
    target_fixed = true;
}

void JijieCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    QList<int> ids = room->getNCards(1, false, false);
    room->returnToEndDrawPile(ids);

    QList<ServerPlayer *> _source;
    _source.append(source);
    CardsMoveStruct move(ids, NULL, source, Player::PlaceTable, Player::PlaceHand,
        CardMoveReason(CardMoveReason::S_REASON_PREVIEW, source->objectName(), "jijie", QString()));
    QList<CardsMoveStruct> moves;
    moves.append(move);
    room->notifyMoveCards(true, moves, false, _source);
    room->notifyMoveCards(false, moves, false, _source);

    QList<int> jijie_ids = ids;
    CardsMoveStruct jijie_move = room->askForYijiStruct(source, jijie_ids, "jijie", true, false, true, -1, room->getAlivePlayers(),
                                                        CardMoveReason(), QString(), false, false);

    CardsMoveStruct move2(ids, source, NULL, Player::PlaceHand, Player::PlaceTable,
                         CardMoveReason(CardMoveReason::S_REASON_PREVIEW, source->objectName(), "jijie", QString()));
    moves.clear();
    moves.append(move2);
    room->notifyMoveCards(true, moves, false, _source);
    room->notifyMoveCards(false, moves, false, _source);

    ServerPlayer *target = jijie_move.to != NULL ? (ServerPlayer *)jijie_move.to : NULL;
    if (!target)
        target = source;

    CardMoveReason reason(CardMoveReason::S_REASON_PREVIEWGIVE, source->objectName(), "jijie", QString());
    room->obtainCard(target, Sanguosha->getCard(ids.first()), reason, false);
}

class Jijie : public ZeroCardViewAsSkill
{
public:
    Jijie() : ZeroCardViewAsSkill("jijie")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("JijieCard");
    }

    const Card *viewAs() const
    {
        return new JijieCard;
    }
};

class Jiyuan : public TriggerSkill
{
public:
    Jiyuan() : TriggerSkill("jiyuan")
    {
        events << Dying << CardsMoveOneTime;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == Dying) {
            DyingStruct dying = data.value<DyingStruct>();
            if (!dying.who || dying.who->isDead()) return false;
            if (!player->askForSkillInvoke(this, QVariant::fromValue(dying.who))) return false;
            room->broadcastSkillInvoke(objectName());
            dying.who->drawCards(1, objectName());
        } else {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.from != player && move.reason.m_playerId != player->objectName()) return false;
            if ((move.to && move.to == player) || !move.to || move.to->isDead()) return false;
            if (move.reason.m_reason != CardMoveReason::S_REASON_GIVE && move.reason.m_reason != CardMoveReason::S_REASON_PREVIEWGIVE) return false;
            if (move.to_place != Player::PlaceHand) return false;
            ServerPlayer *to = room->findPlayerByObjectName(move.to->objectName());
            if (!to || to->isDead()) return false;
            if (!player->askForSkillInvoke(this, QVariant::fromValue(to))) return false;
            room->broadcastSkillInvoke(objectName());
            to->drawCards(1, objectName());
        }
        return false;
    }
};

class Bingjie : public PhaseChangeSkill
{
public:
    Bingjie() : PhaseChangeSkill("bingjie")
    {
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Play) return false;
        if (!player->askForSkillInvoke(this)) return false;
        player->peiyin(this);
        room->loseMaxHp(player, 1, objectName());
        if (player->isAlive())
            room->addPlayerMark(player, "&bingjie-Clear");
        return false;
    }
};

class BingjieEffect : public TriggerSkill
{
public:
    BingjieEffect() : TriggerSkill("#bingjie")
    {
        events  << TargetSpecified;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive() && target->getMark("&bingjie-Clear") > 0;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("Slash") && !use.card->isNDTrick()) return false;
        int mark = player->getMark("&bingjie-Clear");
        foreach (ServerPlayer *p, use.to) {
            if (p == player) continue;
            for (int i = 0; i < mark; i++) {
                if (p->isDead() || !p->canDiscard(p, "he")) continue;

                LogMessage log;
                log.type = "#ZhenguEffect";
                log.from = player;
                log.arg = "bingjie";
                room->sendLog(log);
                room->notifySkillInvoked(player, "bingjie");
                player->peiyin("bingjie");

                room->askForDiscard(p, "bingjie", 1, 1, false, true);
            }
        }
        return false;
    }
};

class Zhengding : public TriggerSkill
{
public:
    Zhengding() : TriggerSkill("zhengding")
    {
        events  << CardUsed << CardResponded;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->hasFlag("CurrentPlayer")) return false;

        const Card *my_card = NULL, *card = NULL;
        if (event == CardUsed) {
            CardUseStruct use = data.value<CardUseStruct>();
            my_card = use.card;
            card = use.whocard;
        } else {
            CardResponseStruct res = data.value<CardResponseStruct>();
            if (res.m_isRetrial) return false;  //���Ӹ��л������֪Ϊɶ
            my_card = res.m_card;
            card = res.m_toCard;
        }

        if (!card || !my_card || card->isKindOf("SkillCard") || my_card->isKindOf("SkillCard") || !card->sameColorWith(my_card)) return false;

        ServerPlayer *from = room->getCardUser(card);
        if (!from || from == player) return false;

        room->sendCompulsoryTriggerLog(player, this);
        room->gainMaxHp(player, 1, objectName());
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

void JinJianheCard::onEffect(CardEffectStruct &effect) const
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

class Huantu : public TriggerSkill
{
public:
    Huantu() : TriggerSkill("huantu")
    {
        events << EventPhaseChanging << EventPhaseEnd;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseChanging) {
            if (data.value<PhaseChangeStruct>().to != Player::Draw || player->isSkipped(Player::Draw)) return false;
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (player->isDead()) return false;
                if (p->isDead() || !p->hasSkill(this) || p->isNude() || p->getMark("huantu_lun") > 0) continue;
                if (!p->inMyAttackRange(player)) continue;
                const Card *card = room->askForCard(p, "..", "@huantu-invoke:" + player->objectName(), data, Card::MethodNone);
                if (!card) continue;

                LogMessage log;
                log.type = "#InvokeSkill";
                log.from = p;
                log.arg = objectName();
                room->sendLog(log);
                room->notifySkillInvoked(p, objectName());
                room->broadcastSkillInvoke(this);

                room->addPlayerMark(p, "huantu_lun");
                room->giveCard(p, player, card, objectName());
                player->addMark("huantu_players_" + p->objectName() + "-Clear");
                player->skip(Player::Draw);
            }
        } else {
            if (player->getPhase() != Player::Finish) return false;
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (p->isDead()) continue;
                int mark = player->getMark("huantu_players_" + p->objectName() + "-Clear");
                if (mark <= 0) continue;

                if (!p->askForSkillInvoke(this, player)) continue;
                room->broadcastSkillInvoke(this);

                QStringList choices;
                if (player->isAlive())
                    choices << "recover=" + player->objectName();
                choices << "draw=" + player->objectName();

                QString choice = room->askForChoice(p, objectName(), choices.join("+"), QVariant::fromValue(player));
                if (choice.startsWith("recover")) {
                    room->recover(player, RecoverStruct("huantu", p));
                    player->drawCards(2, objectName());
                } else {
                    p->drawCards(3, objectName());
                    if (p->isDead() || p->isKongcheng() || player->isDead()) continue;
                    const Card *cards = room->askForExchange(p, objectName(), 2, 2, false, "@huantu-give:" + player->objectName());
                    room->giveCard(p, player, cards, objectName());
                }
            }
        }
        return false;
    }
};

class Bihuo : public TriggerSkill
{
public:
    Bihuo() : TriggerSkill("bihuo")
    {
        events << QuitDying;
        frequency = Limited;
        limit_mark = "@bihuoMark";
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (player->isDead()) return false;
            if (!p->hasSkill(this) || p->getMark("@bihuoMark") <= 0) continue;
            if (!p->askForSkillInvoke(this, player)) continue;
            room->broadcastSkillInvoke(this);

            room->removePlayerMark(p, "@bihuoMark");
            room->doSuperLightbox(p, "bihuo");

            player->drawCards(3, objectName());
            room->addPlayerMark(player, "&bihuo_lun");
        }
        return false;
    }
};

class BihuoDistance : public DistanceSkill
{
public:
    BihuoDistance() : DistanceSkill("#bihuo")
    {
        frequency = Limited;
    }

    int getCorrect(const Player *, const Player *to) const
    {
        if (to->getMark("&bihuo_lun") > 0) {
            int extra = 0;
            QSet<QString> kingdom_set;
            if (to->parent()) {
                foreach(const Player *player, to->parent()->findChildren<const Player *>()) {
                    if (player->isAlive())
                        kingdom_set << player->getKingdom();
                }
            }
            extra = kingdom_set.size();
            return to->getMark("&bihuo_lun") * extra;
        }
        return 0;
    }
};

class Jilei : public TriggerSkill
{
public:
    Jilei() : TriggerSkill("jilei")
    {
        events << Damaged;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *yangxiu, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        ServerPlayer *current = room->getCurrent();
        if (!current || current->getPhase() == Player::NotActive || current->isDead() || !damage.from)
            return false;

        if (room->askForSkillInvoke(yangxiu, objectName(), data)) {
            QString choice = room->askForChoice(yangxiu, objectName(), "BasicCard+EquipCard+TrickCard");
            room->broadcastSkillInvoke(objectName());

            LogMessage log;
            log.type = "#Jilei";
            log.from = damage.from;
            log.arg = choice;
            room->sendLog(log);

            QStringList jilei_list = damage.from->tag[objectName()].toStringList();
            if (jilei_list.contains(choice)) return false;
            jilei_list.append(choice);
            damage.from->tag[objectName()] = QVariant::fromValue(jilei_list);
            QString _type = choice + "|.|.|hand"; // Handcards only
            room->setPlayerCardLimitation(damage.from, "use,response,discard", _type, true);

            QString type_name = choice.replace("Card", "").toLower();
            if (damage.from->getMark("@jilei_" + type_name) == 0)
                room->addPlayerMark(damage.from, "@jilei_" + type_name);
        }

        return false;
    }
};

class JileiClear : public TriggerSkill
{
public:
    JileiClear() : TriggerSkill("#jilei-clear")
    {
        events << EventPhaseChanging << Death;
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
        QList<ServerPlayer *> players = room->getAllPlayers();
        foreach (ServerPlayer *player, players) {
            QStringList jilei_list = player->tag["jilei"].toStringList();
            if (!jilei_list.isEmpty()) {
                LogMessage log;
                log.type = "#JileiClear";
                log.from = player;
                room->sendLog(log);

                foreach (QString jilei_type, jilei_list) {
                    room->removePlayerCardLimitation(player, "use,response,discard", jilei_type + "|.|.|hand$1");
                    QString type_name = jilei_type.replace("Card", "").toLower();
                    room->setPlayerMark(player, "@jilei_" + type_name, 0);
                }
                player->tag.remove("jilei");
            }
        }

        return false;
    }
};

class Danlao : public TriggerSkill
{
public:
    Danlao() : TriggerSkill("danlao")
    {
        events << TargetConfirmed;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.to.length() <= 1 || !use.to.contains(player)
            || !use.card->isKindOf("TrickCard")
            || !room->askForSkillInvoke(player, objectName(), data))
            return false;

        room->broadcastSkillInvoke(objectName());
        player->setFlags("-DanlaoTarget");
        player->setFlags("DanlaoTarget");
        player->drawCards(1, objectName());
        if (player->isAlive() && player->hasFlag("DanlaoTarget")) {
            player->setFlags("-DanlaoTarget");
            use.nullified_list << player->objectName();
            data = QVariant::fromValue(use);
        }
        return false;
    }
};

ShefuCard::ShefuCard()
{
    will_throw = false;
    target_fixed = true;
}

void ShefuCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    QString mark = "Shefu_" + user_string;
    source->setMark(mark, getEffectiveId() + 1);

    JsonArray arg;
    arg << source->objectName() << mark << (getEffectiveId() + 1);
    room->doNotify(source, QSanProtocol::S_COMMAND_SET_MARK, arg);

    source->addToPile("ambush", this, false);

    LogMessage log;
    log.type = "$ShefuRecord";
    log.from = source;
    log.card_str = QString::number(getEffectiveId());
    log.arg = user_string;
    room->sendLog(log, source);
}

ShefuDialog *ShefuDialog::getInstance(const QString &object)
{
    static ShefuDialog *instance;
    if (instance == NULL || instance->objectName() != object)
        instance = new ShefuDialog(object);
    return instance;
}

ShefuDialog::ShefuDialog(const QString &object)
    : GuhuoDialog(object, true, true, false, true, true)
{
}

bool ShefuDialog::isButtonEnabled(const QString &button_name) const
{
    return Self->getMark("Shefu_" + button_name) == 0;
}

class ShefuViewAsSkill : public OneCardViewAsSkill
{
public:
    ShefuViewAsSkill() : OneCardViewAsSkill("shefu")
    {
        filter_pattern = ".|.|.|hand";
        response_pattern = "@@shefu";
    }

    const Card *viewAs(const Card *originalCard) const
    {
        const Card *c = Self->tag.value("shefu").value<const Card *>();
        if (c) {
            QString user_string = c->objectName();
            if (Self->getMark("Shefu_" + user_string) > 0)
                return NULL;
            ShefuCard *card = new ShefuCard;
            card->setUserString(user_string);
            card->addSubcard(originalCard);
            return card;
        } else
            return NULL;
    }
};

class Shefu : public PhaseChangeSkill
{
public:
    Shefu() : PhaseChangeSkill("shefu")
    {
        view_as_skill = new ShefuViewAsSkill;
    }

    bool onPhaseChange(ServerPlayer *target, Room *room) const
    {
        if (target->getPhase() != Player::Finish || target->isKongcheng())
            return false;
        room->askForUseCard(target, "@@shefu", "@shefu-prompt", -1, Card::MethodNone);
        return false;
    }

    QDialog *getDialog() const
    {
        return ShefuDialog::getInstance("shefu");
    }
};

class ShefuCancel : public TriggerSkill
{
public:
    ShefuCancel() : TriggerSkill("#shefu-cancel")
    {
        events << CardUsed;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == CardUsed) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->getTypeId() != Card::TypeBasic && use.card->getTypeId() != Card::TypeTrick)
                return false;
            QString card_name = use.card->objectName();
            if (card_name.contains("slash")) card_name = "slash";
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (ShefuTriggerable(p, player)) {
                    room->setTag("ShefuData", data);
                    if (!room->askForSkillInvoke(p, "shefu_cancel", "data:::" + card_name) || p->getMark("Shefu_" + card_name) == 0)
                        continue;

                    room->broadcastSkillInvoke("shefu", 2);

                    LogMessage log;
                    log.type = "#ShefuEffect";
                    log.from = p;
                    log.to << player;
                    log.arg = card_name;
                    log.arg2 = "shefu";
                    room->sendLog(log);

                    CardMoveReason reason(CardMoveReason::S_REASON_REMOVE_FROM_PILE, QString(), "shefu", QString());
                    int id = p->getMark("Shefu_" + card_name) - 1;
                    room->setPlayerMark(p, "Shefu_" + card_name, 0);
                    room->throwCard(Sanguosha->getCard(id), reason, NULL);

                    use.nullified_list << "_ALL_TARGETS";
                }
            }
            data = QVariant::fromValue(use);
        }
        return false;
    }

    int getEffectIndex(const ServerPlayer *, const Card *) const
    {
        return 1;
    }

private:
    bool ShefuTriggerable(ServerPlayer *chengyu, ServerPlayer *user) const
    {
        return !chengyu->hasFlag("CurrentPlayer") && chengyu != user
            && chengyu->hasSkill("shefu") && !chengyu->getPile("ambush").isEmpty();
    }
};

class BenyuViewAsSkill : public ViewAsSkill
{
public:
    BenyuViewAsSkill() : ViewAsSkill("benyu")
    {
        response_pattern = "@@benyu";
    }

    bool viewFilter(const QList<const Card *> &, const Card *to_select) const
    {
        return !to_select->isEquipped();
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (cards.length() < Self->getMark("benyu"))
            return NULL;

        DummyCard *card = new DummyCard;
        card->addSubcards(cards);
        return card;
    }
};

class Benyu : public MasochismSkill
{
public:
    Benyu() : MasochismSkill("benyu")
    {
        view_as_skill = new BenyuViewAsSkill;
    }

    void onDamaged(ServerPlayer *target, const DamageStruct &damage) const
    {
        if (!damage.from || damage.from->isDead())
            return;
        Room *room = target->getRoom();
        int from_handcard_num = damage.from->getHandcardNum(), handcard_num = target->getHandcardNum();
        QVariant data = QVariant::fromValue(damage);
        if (handcard_num == from_handcard_num) {
            return;
        } else if (handcard_num < from_handcard_num && handcard_num < 5 && room->askForSkillInvoke(target, objectName(), data)) {
            room->broadcastSkillInvoke(objectName(), 1);
            room->drawCards(target, qMin(5, from_handcard_num) - handcard_num, objectName());
        } else if (handcard_num > from_handcard_num) {
            room->setPlayerMark(target, objectName(), from_handcard_num + 1);
            //if (room->askForUseCard(target, "@@benyu", QString("@benyu-discard::%1:%2").arg(damage.from->objectName()).arg(from_handcard_num + 1), -1, Card::MethodDiscard)) 
            if (room->askForCard(target, "@@benyu", QString("@benyu-discard::%1:%2").arg(damage.from->objectName()).arg(from_handcard_num + 1), QVariant(), objectName())) {
                room->broadcastSkillInvoke(objectName(), 2);
                room->damage(DamageStruct(objectName(), target, damage.from));
            }
        }
        return;
    }
};

class Bingzheng : public TriggerSkill
{
public:
    Bingzheng() : TriggerSkill("bingzheng")
    {
        events << EventPhaseEnd;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (player->getPhase() != Player::Play) return false;
        QList<ServerPlayer *> targets;
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            if (p->getHp() != p->getHandcardNum())
                targets << p;
        }
        if (targets.isEmpty()) return false;
        ServerPlayer *target = room->askForPlayerChosen(player, targets, objectName(), "@bingzheng-invoke", true, true);
        if (!target) return false;
        room->broadcastSkillInvoke(objectName());
        QStringList choices;
        if (!target->isKongcheng())
            choices << "discard";
        choices << "draw";
        QString choice = room->askForChoice(player, objectName(), choices.join("+"), QVariant::fromValue(target));
        if (choice == "draw")
            target->drawCards(1, objectName());
        else {
            if (!target->canDiscard(target, "h")) return false;
            room->askForDiscard(target, objectName(), 1, 1);
        }
        if (target->isAlive() && player->isAlive() && target->getHp() == target->getHandcardNum()) {
            player->drawCards(1, objectName());
            if (player->isNude() || player == target) return false;
            QList<ServerPlayer *> players;
            players << target;
            QList<int> give = player->handCards() + player->getEquipsId();
            room->askForYiji(player, give, objectName(), false, false, true, -1, players, CardMoveReason(),
                             "bingzheng-give:" + target->objectName());
        }
        return false;
    }
};

class SheyanVS : public ZeroCardViewAsSkill
{
public:
    SheyanVS() : ZeroCardViewAsSkill("sheyan")
    {
        response_pattern = "@@sheyan!";
    }

    bool isEnabledAtPlay(const Player *) const
    {
        return false;
    }

    const Card *viewAs() const
    {
        return new ExtraCollateralCard;
    }
};

class Sheyan : public TriggerSkill
{
public:
    Sheyan() : TriggerSkill("sheyan")
    {
        events << TargetConfirming;
        view_as_skill = new SheyanVS;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isNDTrick() || !use.to.contains(player)) return false;

        room->setCardFlag(use.card, "sheyan_distance");
        QList<ServerPlayer *> ava;
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            if (use.to.contains(p)) continue;
            if (use.from->canUse(use.card,p))
                ava << p;
        }

        QStringList choices;
        if (!ava.isEmpty()) choices << "add";
        if (use.to.length() > 1) choices << "remove";
        if (choices.isEmpty()) return false;
        choices << "cancel";

        QString choice = room->askForChoice(player, objectName(), choices.join("+"), data);
        if (choice == "cancel") return false;

        if (use.card->isKindOf("Collateral")) {
            if (choice == "add") {
				QStringList tos;
				tos.append(use.card->toString());
				foreach (ServerPlayer *t, use.to)
					tos.append(t->objectName());
				room->setPlayerProperty(player, "extra_collateral", tos.join("+"));
                room->askForUseCard(player, "@@sheyan!", "@sheyan:" + use.card->objectName());
                room->setCardFlag(use.card, "-sheyan_distance");

				ServerPlayer *p = player->tag["ExtraCollateralTarget"].value<ServerPlayer *>();
				player->tag.remove("ExtraCollateralTarget");
				if (p) {
					room->setPlayerFlag(p,"-ExtraCollateralTarget");
					LogMessage log;
					log.type = "#QiaoshuiAdd";
					log.from = player;
					log.to << p;
					log.card_str = use.card->toString();
					log.arg = "sheyan";
					room->sendLog(log);
					room->doAnimate(QSanProtocol::S_ANIMATE_INDICATE, player->objectName(), p->objectName());
					room->notifySkillInvoked(player, objectName());
					room->broadcastSkillInvoke(objectName());

					use.to.append(p);
					room->sortByActionOrder(use.to);
				}else {
                    ServerPlayer *target = ava.at(qrand() % ava.length());
                    QList<ServerPlayer *> victims;
                    foreach (ServerPlayer *p, room->getOtherPlayers(target)) {
                        if (target->canSlash(p))
                            victims << p;
                    }
                    Q_ASSERT(!victims.isEmpty());
                    ServerPlayer *victim = victims.at(qrand() % victims.length());
                    target->tag["collateralVictim"] = QVariant::fromValue(victim);
                    LogMessage log;
                    log.type = "#QiaoshuiAdd";
                    log.from = player;
                    log.to << target;
                    log.card_str = use.card->toString();
                    log.arg = "sheyan";
                    room->sendLog(log);
                    room->doAnimate(QSanProtocol::S_ANIMATE_INDICATE, player->objectName(), target->objectName());
                    room->notifySkillInvoked(player, objectName());
                    room->broadcastSkillInvoke(objectName());

                    use.to.append(target);
                    room->sortByActionOrder(use.to);

                    LogMessage newlog;
                    newlog.type = "#CollateralSlash";
                    newlog.from = player;
                    newlog.to << victim;
                    room->sendLog(newlog);
                    room->doAnimate(QSanProtocol::S_ANIMATE_INDICATE, target->objectName(), victim->objectName());
                }
            } else {
                ServerPlayer *target = room->askForPlayerChosen(player, use.to, objectName(), "@sheyan-remove:" + use.card->objectName());
                LogMessage log;
                log.type = "#QiaoshuiRemove";
                log.from = player;
                log.to << target;
                log.card_str = use.card->toString();
                log.arg = "sheyan";
                room->sendLog(log);
                room->doAnimate(QSanProtocol::S_ANIMATE_INDICATE, player->objectName(), target->objectName());
                room->notifySkillInvoked(player, objectName());
                room->broadcastSkillInvoke(objectName());
                use.to.removeOne(target);
            }
        } else {
            room->setCardFlag(use.card, "-sheyan_distance");
            if (choice == "add") {
                ServerPlayer *target = room->askForPlayerChosen(player, ava, objectName(), "@sheyan-add:" + use.card->objectName());
                LogMessage log;
                log.type = "#QiaoshuiAdd";
                log.from = player;
                log.to << target;
                log.card_str = use.card->toString();
                log.arg = "sheyan";
                room->sendLog(log);
                room->doAnimate(QSanProtocol::S_ANIMATE_INDICATE, player->objectName(), target->objectName());
                room->notifySkillInvoked(player, objectName());
                room->broadcastSkillInvoke(objectName());
                use.to << target;
                room->sortByActionOrder(use.to);
            } else {
                ServerPlayer *target = room->askForPlayerChosen(player, use.to, objectName(), "@sheyan-remove:" + use.card->objectName());
                LogMessage log;
                log.type = "#QiaoshuiRemove";
                log.from = player;
                log.to << target;
                log.card_str = use.card->toString();
                log.arg = "sheyan";
                room->sendLog(log);
                room->doAnimate(QSanProtocol::S_ANIMATE_INDICATE, player->objectName(), target->objectName());
                room->notifySkillInvoked(player, objectName());
                room->broadcastSkillInvoke(objectName());
                use.to.removeOne(target);
            }
        }
        data = QVariant::fromValue(use);
        return false;
    }
};

class SheyanTargetMod : public TargetModSkill
{
public:
    SheyanTargetMod() : TargetModSkill("#sheyan-target")
    {
        frequency = NotFrequent;
        pattern = ".";
    }

    int getDistanceLimit(const Player *, const Card *card, const Player *) const
    {
        if (card->hasFlag("sheyan_distance") && card->isNDTrick())
            return 1000;
        else
            return 0;
    }
};

BifaCard::BifaCard()
{
    will_throw = false;
    handling_method = Card::MethodNone;
}

bool BifaCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && to_select->getPile("bifa").isEmpty() && to_select != Self;
}

void BifaCard::use(Room *, ServerPlayer *source, QList<ServerPlayer *> &targets) const
{
    ServerPlayer *target = targets.first();
    target->tag["BifaSource" + QString::number(getEffectiveId())] = QVariant::fromValue(source);
    target->addToPile("bifa", this, false);
}

class BifaViewAsSkill : public OneCardViewAsSkill
{
public:
    BifaViewAsSkill() : OneCardViewAsSkill("bifa")
    {
        filter_pattern = ".|.|.|hand";
        response_pattern = "@@bifa";
    }

    const Card *viewAs(const Card *originalcard) const
    {
        Card *card = new BifaCard;
        card->addSubcard(originalcard);
        return card;
    }
};

class Bifa : public TriggerSkill
{
public:
    Bifa() : TriggerSkill("bifa")
    {
        events << EventPhaseStart;
        view_as_skill = new BifaViewAsSkill;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (TriggerSkill::triggerable(player) && player->getPhase() == Player::Finish && !player->isKongcheng()) {
            room->askForUseCard(player, "@@bifa", "@bifa-remove", -1, Card::MethodNone);
        } else if (player->getPhase() == Player::RoundStart && player->getPile("bifa").length() > 0) {
            int card_id = player->getPile("bifa").first();
            ServerPlayer *chenlin = player->tag["BifaSource" + QString::number(card_id)].value<ServerPlayer *>();
            QList<int> ids;
            ids << card_id;

            LogMessage log;
            log.type = "$BifaView";
            log.from = player;
            log.card_str = QString::number(card_id);
            log.arg = "bifa";
            room->sendLog(log, player);

            room->fillAG(ids, player);
            const Card *cd = Sanguosha->getCard(card_id);
            QString pattern;
            if (cd->isKindOf("BasicCard"))
                pattern = "BasicCard";
            else if (cd->isKindOf("TrickCard"))
                pattern = "TrickCard";
            else if (cd->isKindOf("EquipCard"))
                pattern = "EquipCard";
            QVariant data_for_ai = QVariant::fromValue(pattern);
            pattern.append("|.|.|hand");
            const Card *to_give = NULL;
            if (!player->isKongcheng() && chenlin && chenlin->isAlive())
                to_give = room->askForCard(player, pattern, "@bifa-give", data_for_ai, Card::MethodNone, chenlin);
            if (chenlin && to_give) {
                room->broadcastSkillInvoke(objectName(), 2);
                CardMoveReason reasonG(CardMoveReason::S_REASON_GIVE, player->objectName(), chenlin->objectName(), "bifa", QString());
                room->obtainCard(chenlin, to_give, reasonG, false);
                CardMoveReason reason(CardMoveReason::S_REASON_EXCHANGE_FROM_PILE, player->objectName(), "bifa", QString());
                room->obtainCard(player, cd, reason, false);
            } else {
                room->broadcastSkillInvoke(objectName(), 3);
                CardMoveReason reason(CardMoveReason::S_REASON_REMOVE_FROM_PILE, QString(), objectName(), QString());
                room->throwCard(cd, reason, NULL);
                room->loseHp(HpLostStruct(player, 1, "bifa", chenlin));
            }
            room->clearAG(player);
            player->tag.remove("BifaSource" + QString::number(card_id));
        }
        return false;
    }

    int getEffectIndex(const ServerPlayer *, const Card *) const
    {
        return 1;
    }
};

SongciCard::SongciCard()
{
    mute = true;
}

bool SongciCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && to_select->getMark("songci" + Self->objectName()) == 0 && to_select->getHandcardNum() != to_select->getHp();
}

void SongciCard::onEffect(CardEffectStruct &effect) const
{
    int handcard_num = effect.to->getHandcardNum();
    int hp = effect.to->getHp();
    Room *room = effect.from->getRoom();
    room->setPlayerMark(effect.to, "@songci", 1);
    room->addPlayerMark(effect.to, "songci" + effect.from->objectName());
    if (handcard_num > hp) {
        room->broadcastSkillInvoke("songci", 2);
        room->askForDiscard(effect.to, "songci", 2, 2, false, true);
    } else if (handcard_num < hp) {
        room->broadcastSkillInvoke("songci", 1);
        effect.to->drawCards(2, "songci");
    }
}

class SongciViewAsSkill : public ZeroCardViewAsSkill
{
public:
    SongciViewAsSkill() : ZeroCardViewAsSkill("songci")
    {
    }

    const Card *viewAs() const
    {
        return new SongciCard;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        if (player->getMark("songci" + player->objectName()) == 0 && player->getHandcardNum() != player->getHp()) return true;
        foreach(const Player *sib, player->getAliveSiblings())
            if (sib->getMark("songci" + player->objectName()) == 0 && sib->getHandcardNum() != sib->getHp())
                return true;
        return false;
    }
};

class Songci : public TriggerSkill
{
public:
    Songci() : TriggerSkill("songci")
    {
        events << Death;
        view_as_skill = new SongciViewAsSkill;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->hasSkill(this);
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DeathStruct death = data.value<DeathStruct>();
        if (death.who != player) return false;
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->getMark("@songci") > 0)
                room->setPlayerMark(p, "@songci", 0);
            if (p->getMark("songci" + player->objectName()) > 0)
                room->setPlayerMark(p, "songci" + player->objectName(), 0);
        }
        return false;
    }
};

class Biluan : public PhaseChangeSkill
{
public:
    Biluan() : PhaseChangeSkill("biluan")
    {

    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool onPhaseChange(ServerPlayer *target, Room *room) const
    {
        switch (target->getPhase()) {
        case (Player::Draw) :
            if (PhaseChangeSkill::triggerable(target) && target->askForSkillInvoke(this)) {
                room->broadcastSkillInvoke(objectName());
                room->setPlayerMark(target, "biluan", 1);
                return true;
            }
            break;
        case (Player::RoundStart) :
            room->setPlayerMark(target, "biluan", 0);
            break;
        default:

            break;
        }

        return false;
    }
};

class BiluanDist : public DistanceSkill
{
public:
    BiluanDist() : DistanceSkill("#biluan-dist")
    {

    }

    int getCorrect(const Player *, const Player *to) const
    {
        if (to->getMark("biluan") == 1) {
            QList<const Player *> sib = to->getAliveSiblings();
            sib << to;
            QSet<QString> kingdoms;
            foreach (const Player *p, sib)
                kingdoms.insert(p->getKingdom());

            return kingdoms.count();
        }

        return 0;
    }
};

class Lixia : public PhaseChangeSkill
{
public:
    Lixia() : PhaseChangeSkill("lixia")
    {

    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool onPhaseChange(ServerPlayer *target, Room *room) const
    {
        switch (target->getPhase()) {
        case (Player::Finish) : {
            QList<ServerPlayer *> misterious1s = room->getOtherPlayers(target);
            foreach (ServerPlayer *misterious1, misterious1s) {
                if (TriggerSkill::triggerable(misterious1) && !target->inMyAttackRange(misterious1) && misterious1->askForSkillInvoke(this, QVariant::fromValue(target))) {
                    room->broadcastSkillInvoke(objectName());
                    misterious1->drawCards(1, objectName());
                    room->addPlayerMark(misterious1, "lixia", 1);
                }
            }
        }
            break;
        case (Player::RoundStart) :
            room->setPlayerMark(target, "lixia", 0);
            break;
        default:

            break;
        }

        return false;
    }
};

class LixiaDist : public DistanceSkill
{
public:
    LixiaDist() : DistanceSkill("#lixia-dist")
    {

    }

    int getCorrect(const Player *, const Player *to) const
    {
        return -to->getMark("lixia");
    }
};

OLLianjiCard::OLLianjiCard()
{
}

void OLLianjiCard::onEffect(CardEffectStruct &effect) const
{
    if (!effect.to->hasWeaponArea()) return;
    Room *room = effect.from->getRoom();
    QList<const Card *> weapons;
    foreach (int id, room->getDrawPile()) {
        const Card *card = Sanguosha->getCard(id);
        if (!card->isKindOf("Weapon")) continue;
        if (!effect.to->canUse(card)) continue;
        weapons << card;
    }
    if (weapons.isEmpty()) return;

    const Card *weapon = weapons.at(qrand() % weapons.length());
    room->useCard(CardUseStruct(weapon, effect.to, effect.to));

    if (effect.to->isDead() || effect.from->isDead()) return;
    QList<ServerPlayer *> tos;
    foreach (ServerPlayer *p, room->getOtherPlayers(effect.to)) {
        if (effect.to->canSlash(p, NULL, true))
            tos << p;
    }
    if (tos.isEmpty()) return;

    ServerPlayer *to = room->askForPlayerChosen(effect.from, tos, "ollianji", "@ollianji-target:" + effect.to->objectName());
    LogMessage log;
    log.type = "#CollateralSlash";
    log.from = effect.from;
    log.to << to;
    room->sendLog(log);
    room->doAnimate(QSanProtocol::S_ANIMATE_INDICATE, effect.to->objectName(), to->objectName());

    effect.to->tag["ollianji_weapon"] = QVariant::fromValue(weapon); //FOR AI

    if (room->askForUseSlashTo(effect.to, to, "@ollianji-slash:" + to->objectName(), true, false, false, effect.from, this,
                               "ollianji_slash_" + effect.from->objectName()))
        effect.to->tag.remove("ollianji_weapon");
    else {
        effect.to->tag.remove("ollianji_weapon");
        if (effect.from->isDead() || effect.to->isDead() || !effect.to->getWeapon()) return;

        const Card *weapon2 = Sanguosha->getCard(effect.to->getWeapon()->getEffectiveId());

        effect.from->tag["ollianji_give_weapon"] = QVariant::fromValue(weapon2); //FOR AI
        ServerPlayer *give = room->askForPlayerChosen(effect.from, room->getAlivePlayers(), "ollianji_give",
                                                      "@ollianji-give:" + weapon->objectName());
        effect.from->tag.remove("ollianji_give_weapon");
        room->giveCard(effect.from, give, weapon2, "ollianji", true);
    }

}

class OLLianji : public OneCardViewAsSkill
{
public:
    OLLianji() : OneCardViewAsSkill("ollianji")
    {
        filter_pattern = ".|.|.|hand!";
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("OLLianjiCard");
    }

    const Card *viewAs(const Card *originalcard) const
    {
        OLLianjiCard *card = new OLLianjiCard;
        card->addSubcard(originalcard);
        return card;
    }
};

class OLMoucheng : public PhaseChangeSkill
{
public:
    OLMoucheng() : PhaseChangeSkill("olmoucheng")
    {
        frequency = Wake;
        waked_skills = "tenyearjingong";
    }

    bool canWake(TriggerEvent, ServerPlayer *player, QVariant &, Room *room) const
    {
        if (player->getPhase() != Player::RoundStart || player->getMark(objectName()) > 0) return false;
        if (player->canWake(objectName())) return true;
        if (player->getMark("&ollianji") >= 3) {
            LogMessage log;
            log.type = "#OLMouchengWake";
            log.from = player;
            log.arg = QString::number(player->getMark("&ollianji"));
            log.arg2 = objectName();
            room->sendLog(log);
            return true;
        }
        return false;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        room->notifySkillInvoked(player, objectName());
        room->broadcastSkillInvoke(objectName());

        room->doSuperLightbox(player, "olmoucheng");
        room->setPlayerMark(player, "olmoucheng", 1);

        if (room->changeMaxHpForAwakenSkill(player, 0, objectName()))
            room->handleAcquireDetachSkills(player, "-ollianji|tenyearjingong");
        return false;
    }
};

class OLMouchengUse : public TriggerSkill
{
public:
    OLMouchengUse() : TriggerSkill("#olmoucheng-use")
    {
        events << PreCardUsed;
        //frequency = Wake;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!data.value<CardUseStruct>().card->isKindOf("OLLianjiCard")) return false;
        if (!player->hasSkill("ollianji", true)) return false;
        room->addPlayerMark(player, "&ollianji");
        return false;
    }
};

class OLJuyi : public PhaseChangeSkill
{
public:
    OLJuyi() : PhaseChangeSkill("oljuyi")
    {
        frequency = Wake;
        waked_skills = "benghuai,olweizhong";
    }

    bool canWake(TriggerEvent, ServerPlayer *player, QVariant &, Room *room) const
    {
        if (player->getPhase() != Player::Start || player->getMark(objectName()) > 0) return false;
        if (player->canWake(objectName())) return true;
        if (player->getMaxHp() > player->aliveCount()) {
            LogMessage log;
            log.type = "#JuyiWake";
            log.from = player;
            log.arg = QString::number(player->getMaxHp());
            log.arg2 = QString::number(player->aliveCount());
            log.arg3 = objectName();
            room->sendLog(log);
            return true;
        }
        return false;
    }

    bool onPhaseChange(ServerPlayer *zhugedan, Room *room) const
    {
        zhugedan->peiyin(objectName());
        room->notifySkillInvoked(zhugedan, objectName());
        room->doSuperLightbox(zhugedan, "oljuyi");

        room->setPlayerMark(zhugedan, "oljuyi", 1);
        if (room->changeMaxHpForAwakenSkill(zhugedan, 0, objectName())) {
            room->drawCards(zhugedan, zhugedan->getMaxHp(), objectName());
            room->handleAcquireDetachSkills(zhugedan, "benghuai|olweizhong");
        }
        return false;
    }
};

class OLWeizhong : public TriggerSkill
{
public:
    OLWeizhong() : TriggerSkill("olweizhong")
    {
        events << MaxHpChanged;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        room->sendCompulsoryTriggerLog(player, this);

        int x = 1, hand = player->getHandcardNum();
        bool min = true;

        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->getHandcardNum() < hand) {
                min = false;
                break;
            }
        }
        if (min)
            x = 2;

        player->drawCards(x, objectName());
        return false;
    }
};

class Zhidao : public TriggerSkill
{
public:
    Zhidao() : TriggerSkill("zhidao")
    {
        events << Damage;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->getPhase() != Player::Play || player->getMark("zhidao-PlayClear") > 0) return false;
        DamageStruct damage = data.value<DamageStruct>();
        if (damage.to == player) return false;
        room->addPlayerMark(player, "zhidao-PlayClear");

        if (damage.to->isDead() || damage.to->isAllNude()) return false;
        room->sendCompulsoryTriggerLog(player, objectName(), true, true);
        DummyCard get;
        if (!damage.to->isKongcheng()) {
            int id = room->askForCardChosen(player, damage.to, "h", objectName());
            get.addSubcard(id);
        }
        if (!damage.to->getEquips().isEmpty()) {
            int id = room->askForCardChosen(player, damage.to, "e", objectName());
            get.addSubcard(id);
        }
        if (!damage.to->getJudgingArea().isEmpty()) {
            int id = room->askForCardChosen(player, damage.to, "j", objectName());
            get.addSubcard(id);
        }
        if (get.subcardsLength() > 0) {
            CardMoveReason reason(CardMoveReason::S_REASON_EXTRACTION, player->objectName());
            room->obtainCard(player, &get, reason, false);
            room->addPlayerMark(player, "zhidao-Clear");
        }
        return false;
    }
};

class ZhidaoPro : public ProhibitSkill
{
public:
    ZhidaoPro() : ProhibitSkill("#zhidao-pro")
    {
    }

    bool isProhibited(const Player *from, const Player *to, const Card *card, const QList<const Player *> &) const
    {
        return from->getMark("zhidao-Clear") > 0 && from != to && !card->isKindOf("SkillCard");
    }
};

class SpJili : public TriggerSkill
{
public:
    SpJili() : TriggerSkill("spjili")
    {
        events << TargetConfirming;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.card->isKindOf("SkillCard") || !use.card->isRed()) return false;
        if (!use.card->isKindOf("BasicCard") && !use.card->isNDTrick()) return false;

        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->isDead() || use.to.contains(p) || use.from == p || !p->hasSkill(this)) continue;
            if (player->distanceTo(p) != 1) return false;
            if (use.from && use.from->isAlive() && use.from->isProhibited(p, use.card)) continue;
            int n = 1;
            if (use.card->isKindOf("Peach") || use.card->isKindOf("ExNihilo") || use.card->isKindOf("Analeptic"))
                n = 2;
            //room->sendCompulsoryTriggerLog(p, objectName(), true, true, n);
            LogMessage log;
            log.type = "#SPJiliAdd";
            log.from = p;
            log.to << use.from;
            log.arg = objectName();
            log.arg2 = use.card->objectName();
            room->sendLog(log);
            room->notifySkillInvoked(p, objectName());
            room->broadcastSkillInvoke(objectName(), n);
            room->doAnimate(1, use.from->objectName(), p->objectName());

            use.to.append(p);
            room->sortByActionOrder(use.to);
            data = QVariant::fromValue(use);
            room->getThread()->trigger(TargetConfirming, room, p, data);
        }
        return false;
    }
};

LvemingCard::LvemingCard()
{
}

bool LvemingCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && to_select != Self && to_select->getEquips().length() < Self->getEquips().length();
}

void LvemingCard::onEffect(CardEffectStruct &effect) const
{
    Room *room = effect.from->getRoom();
    room->addPlayerMark(effect.from, "&lveming");
    QStringList nums;
    for (int i = 1; i < 14; i++) {
        nums << QString::number(i);
    }
    QString choice = room->askForChoice(effect.to, "lveming", nums.join("+"));
    LogMessage log;
    log.type = "#FumianFirstChoice";
    log.from = effect.to;
    log.arg = choice;
    room->sendLog(log);

    JudgeStruct judge;
    judge.pattern = ".";
    judge.who = effect.from;
    judge.reason = "lveming";
    judge.play_animation = false;
    room->judge(judge);

    int number = judge.pattern.toInt();

    if (number == choice.toInt()) {
        room->damage(DamageStruct("lveming", effect.from, effect.to, 2));
    } else {
        if (effect.to->isAllNude()) return;
        const Card *card = effect.to->getCards("hej").at(qrand() % effect.to->getCards("hej").length());
        CardMoveReason reason(CardMoveReason::S_REASON_EXTRACTION, effect.from->objectName());
        room->obtainCard(effect.from, card, reason, room->getCardPlace(card->getEffectiveId()) != Player::PlaceHand);
    }
}

class LvemingVS : public ZeroCardViewAsSkill
{
public:
    LvemingVS() : ZeroCardViewAsSkill("lveming")
    {
    }

    const Card *viewAs() const
    {
        return new LvemingCard;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("LvemingCard") && !player->getEquips().isEmpty();
    }
};

class Lveming : public TriggerSkill
{
public:
    Lveming() : TriggerSkill("lveming")
    {
        events << FinishJudge;
        view_as_skill = new LvemingVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent, Room *, ServerPlayer *, QVariant &data) const
    {
        JudgeStruct *judge = data.value<JudgeStruct *>();
        if (judge->reason != objectName()) return false;
        judge->pattern = QString::number(judge->card->getNumber());
        return false;
    }
};

TunjunCard::TunjunCard()
{
}

bool TunjunCard::targetFilter(const QList<const Player *> &targets, const Player *, const Player *) const
{
    return targets.isEmpty();
}

QList<int> TunjunCard::removeList(QList<int> equips, QList<int> ids) const
{
    foreach (int id, ids)
        equips.removeOne(id);
    return equips;
}

void TunjunCard::onEffect(CardEffectStruct &effect) const
{
    Room *room = effect.from->getRoom();
    room->doSuperLightbox(effect.from, "tunjun");
    room->removePlayerMark(effect.from, "@tunjunMark");

    int n = effect.from->getMark("&lveming");
    if (n <= 0) return;

    QList<int> weapon, armor, defensivehorse, offensivehorse, treasure, equips;
    foreach (int id, room->getDrawPile()) {
        equips << id;
        const Card *card = Sanguosha->getCard(id);
        if (card->isKindOf("Weapon"))
            weapon << id;
        else if (card->isKindOf("Armor"))
            armor << id;
        else if (card->isKindOf("DefensiveHorse"))
            defensivehorse << id;
        else if (card->isKindOf("OffensiveHorse"))
            offensivehorse << id;
        else if (card->isKindOf("Treasure"))
            treasure << id;
        else
            equips.removeOne(id);
    }
    if (equips.isEmpty()) return;

    QList<int> use_cards;
    for (int i = 0; i < n; i++) {
        if (equips.isEmpty()) break;
        int id = equips.at(qrand() % equips.length());
        use_cards << id;
        if (weapon.contains(id))
            equips = removeList(equips, weapon);
        else if (armor.contains(id))
            equips = removeList(equips, armor);
        else if (defensivehorse.contains(id))
            equips = removeList(equips, defensivehorse);
        else if (offensivehorse.contains(id))
            equips = removeList(equips, offensivehorse);
        else if (treasure.contains(id))
            equips = removeList(equips, treasure);
    }
    if (use_cards.isEmpty()) return;

    foreach (int id, use_cards) {
        if (effect.from->isDead()) return;
        const Card *card = Sanguosha->getCard(id);
        if (!card->isAvailable(effect.to)) continue;
        room->useCard(CardUseStruct(card, effect.to, effect.to), true);
    }
}

class Tunjun : public ZeroCardViewAsSkill
{
public:
    Tunjun() : ZeroCardViewAsSkill("tunjun")
    {
        frequency = Limited;
        limit_mark = "@tunjunMark";
    }

    const Card *viewAs() const
    {
        return new TunjunCard;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getMark("@tunjunMark") > 0 && player->getMark("&lveming") > 0;
    }
};

class Langxi : public PhaseChangeSkill
{
public:
    Langxi() : PhaseChangeSkill("langxi")
    {
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Start) return false;
        QList<ServerPlayer *> targets;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->getHp() <= player->getHp())
                targets << p;
        }
        if (targets.isEmpty()) return false;
        ServerPlayer *target = room->askForPlayerChosen(player, targets, objectName(), "@langxi-invoke", true, true);
        if (!target) return false;
        room->broadcastSkillInvoke(objectName());
        int n = qrand() % 3;
        if (n == 0) {
            LogMessage log;
            log.type = "#Damage";
            log.from = player;
            log.to << target;
            log.arg = QString::number(n);
            log.arg2 = "normal_nature";
            room->sendLog(log);
            return false;
        }
        room->damage(DamageStruct(objectName(), player, target, n));
        return false;
    }
};

class Yisuan : public TriggerSkill
{
public:
    Yisuan() : TriggerSkill("yisuan")
    {
        events << CardsMoveOneTime;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->getPhase() != Player::Play || player->getMark("yisuan-PlayClear") > 0) return false;
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (move.to_place != Player::DiscardPile || !move.from || move.from != player) return false;
        if ((move.from_places.contains(Player::PlaceTable) && (move.reason.m_reason == CardMoveReason::S_REASON_USE ||
          move.reason.m_reason == CardMoveReason::S_REASON_LETUSE))) {
            const Card *card = move.reason.m_extraData.value<const Card *>();
            if (!card || !card->isKindOf("TrickCard")) return false;
            player->tag["yisuanForAI"] = QVariant::fromValue(card);
            bool invoke = player->askForSkillInvoke(this, QString("yisuan_invoke:%1").arg(card->objectName()));
            player->tag.remove("yisuanForAI");
            if (!invoke) return false;
            room->broadcastSkillInvoke(objectName());
            room->addPlayerMark(player, "yisuan-PlayClear");
            room->loseMaxHp(player, 1, "yisuan");
            if (player->isDead()) return false;
            room->obtainCard(player, card, true);
        }
        return false;
    }
};

TanbeiCard::TanbeiCard()
{
}

void TanbeiCard::onEffect(CardEffectStruct &effect) const
{
    if (effect.to->isDead()) return;
    Room *room = effect.from->getRoom();
    QStringList choices;
    if (!effect.to->isAllNude())
        choices << "get";
    choices << "nolimit";

    QString choice = room->askForChoice(effect.to, "tanbei", choices.join("+"), QVariant::fromValue(effect.from));
    if (choice == "get") {
        const Card *c = effect.to->getCards("hej").at(qrand() % effect.to->getCards("hej").length());
        CardMoveReason reason(CardMoveReason::S_REASON_EXTRACTION, effect.from->objectName());
        room->obtainCard(effect.from, c, reason, room->getCardPlace(c->getEffectiveId()) != Player::PlaceHand);
        room->addPlayerMark(effect.from, "tanbei_pro_from-Clear");
        room->addPlayerMark(effect.to, "tanbei_pro_to-Clear");
    } else {
        room->addPlayerMark(effect.from, "tanbei_from-Clear");
        room->addPlayerMark(effect.to, "tanbei_to-Clear");
    }
}

class Tanbei : public ZeroCardViewAsSkill
{
public:
    Tanbei() : ZeroCardViewAsSkill("tanbei")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("TanbeiCard");
    }

    const Card *viewAs() const
    {
        return new TanbeiCard;
    }
};

class TanbeiTargetMod : public TargetModSkill
{
public:
    TanbeiTargetMod() : TargetModSkill("#tanbei-target")
    {
        frequency = NotFrequent;
        pattern = "^SkillCard";
    }

    int getResidueNum(const Player *from, const Card *, const Player *to) const
    {
        if (from->getMark("tanbei_from-Clear") > 0 && to && to->getMark("tanbei_to-Clear") > 0)
            return 1000;
        else
            return 0;
    }

    int getDistanceLimit(const Player *from, const Card *, const Player *to) const
    {
        if (from->getMark("tanbei_from-Clear") > 0 && to && to->getMark("tanbei_to-Clear") > 0)
            return 1000;
        else
            return 0;
    }
};

class TanbeiPro : public ProhibitSkill
{
public:
    TanbeiPro() : ProhibitSkill("#tanbei-pro")
    {
    }

    bool isProhibited(const Player *from, const Player *to, const Card *card, const QList<const Player *> &) const
    {
        return from->getMark("tanbei_pro_from-Clear") > 0 && to->getMark("tanbei_pro_to-Clear") > 0 && !card->isKindOf("SkillCard");
    }
};

SidaoCard::SidaoCard()
{
    mute = true;
    target_fixed = true;
    will_throw = false;
    handling_method = Card::MethodUse;
}

void SidaoCard::onUse(Room *, CardUseStruct &) const
{
}

class SidaoVS : public OneCardViewAsSkill
{
public:
    SidaoVS() : OneCardViewAsSkill("sidao")
    {
        response_pattern = "@@sidao";
        response_or_use = true;
    }

    bool viewFilter(const Card *to_select) const
    {
        if (to_select->isEquipped()) return false;
        QString name = Self->property("sidao_target").toString();
        const Player *to = NULL;
        foreach (const Player *p, Self->getAliveSiblings()) {
            if (p->objectName() == name) {
                to = p;
                break;
            }
        }
        if (!to) return false;
        Snatch *snatch = new Snatch(to_select->getSuit(), to_select->getNumber());
        snatch->setSkillName("sidao");
        snatch->addSubcard(to_select);
        snatch->deleteLater();
        return snatch->targetFilter(QList<const Player *>(), to, Self) && !Self->isLocked(snatch);
    }

    const Card *viewAs(const Card *originalcard) const
    {
        SidaoCard *c = new SidaoCard;
        c->addSubcard(originalcard);
        return c;
    }
};

class Sidao : public TriggerSkill
{
public:
    Sidao() : TriggerSkill("sidao")
    {
        events << CardFinished;
        view_as_skill = new SidaoVS;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.from->isDead() || use.card->isKindOf("SkillCard")) return false;
        foreach (ServerPlayer *p, use.to) {
            if (p == use.from || p->isDead()) continue;
            room->addPlayerMark(p, "sidao_" + use.from->objectName() + "-PlayClear");
            if (!p->isAllNude() && p->getMark("sidao_" + use.from->objectName() + "-PlayClear") == 2 && use.from->hasSkill(this)
				&& use.from->getMark("sidao-PlayClear") <= 0) {
                room->setPlayerProperty(use.from, "sidao_target", p->objectName());
                const Card *c = room->askForUseCard(use.from, "@@sidao", "@sidao:" + p->objectName());
                if (!c) {
                    room->setPlayerProperty(use.from, "sidao_target", QString());
                    continue;
                }
                room->setPlayerProperty(use.from, "sidao_target", QString());
                room->addPlayerMark(use.from, "sidao-PlayClear");
                c = Sanguosha->getCard(c->getSubcards().first());
                Snatch *snatch = new Snatch(c->getSuit(), c->getNumber());
                snatch->setSkillName("sidao");
                snatch->addSubcard(c);
                snatch->deleteLater();
                room->useCard(CardUseStruct(snatch, use.from, p), true);
            }
        }
        return false;
    }
};

class SidaoTargetMod : public TargetModSkill
{
public:
    SidaoTargetMod() : TargetModSkill("#sidao-target")
    {
        frequency = NotFrequent;
        pattern = "Snatch";
    }

    int getDistanceLimit(const Player *, const Card *card, const Player *) const
    {
        if (card->getSkillName() == "sidao")
            return 1000;
        return 0;
    }
};

class Jili : public TriggerSkill
{
public:
    Jili() : TriggerSkill("jili")
    {
        events << CardUsed << CardResponded;
        frequency = Frequent;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        const Card *card = NULL;
        if (event == CardUsed)
            card = data.value<CardUseStruct>().card;
        else
            card = data.value<CardResponseStruct>().m_card;
        if (card == NULL || card->isKindOf("SkillCard")) return false;

        room->addPlayerMark(player, "jili-Clear");
        int attackrange = player->getAttackRange();
        if (player->getMark("jili-Clear") == attackrange && player->hasSkill(this) && player->askForSkillInvoke(this, data)) {
            room->broadcastSkillInvoke(objectName());
            player->drawCards(attackrange, objectName());
        }
        return false;
    }
};

class Wangong : public TriggerSkill
{
public:
    Wangong() : TriggerSkill("wangong")
    {
        events << PreCardUsed << ConfirmDamage << EventAcquireSkill;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == ConfirmDamage) {
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.card->hasFlag("wangong_ConfirmDamage")) return false;
            LogMessage log;
            log.type = "#WangongDamage";
            log.from = player;
            log.to << damage.to;
            log.arg = objectName();
            log.arg2 = QString::number(++damage.damage);
            room->sendLog(log);
            room->notifySkillInvoked(player, objectName());
            room->broadcastSkillInvoke(objectName());
            data = QVariant::fromValue(damage);
        } else if (event == PreCardUsed) {
            if (player->getMark("&wangong") + player->getMark("wangong") <= 0) return false;
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card->isKindOf("Slash")) return false;
            room->setCardFlag(use.card, "wangong_ConfirmDamage");
            room->setPlayerMark(player, "&wangong", 0);
            room->setPlayerMark(player, "wangong", 0);
            if (!use.m_addHistory) return false;
            use.m_addHistory = false;
            room->addPlayerHistory(player, use.card->getClassName(), -1);
            data = QVariant::fromValue(use);
        } else {
            if (data.toString() != objectName()) return false;
            if (player->getMark("wangong") <= 0) return false;
            room->setPlayerMark(player, "wangong", 0);
            room->setPlayerMark(player, "&wangong", 1);
        }
        return false;
    }
};

class WangongRecord : public TriggerSkill
{
public:
    WangongRecord() : TriggerSkill("#wangong-record")
    {
        events << CardFinished << EventLoseSkill;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventLoseSkill) {
            if (player->isDead() || data.toString() != "wangong") return false;
            int n = player->getMark("&wangong");
            if (n <= 0) return false;
            room->setPlayerMark(player, "&wangong", 0);
            room->setPlayerMark(player, "wangong", 1);
        } else {
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->isKindOf("SkillCard")) return false;
            if (use.card->isKindOf("BasicCard")) {
                if (player->hasSkill("wangong", true))
                    room->setPlayerMark(player, "&wangong", 1);
                else
                    room->setPlayerMark(player, "wangong", 1);
            } else {
               room->setPlayerMark(player, "&wangong", 0);
               room->setPlayerMark(player, "wangong", 0);
            }
        }
        return false;
    }
};

class WangongTargetMod : public TargetModSkill
{
public:
    WangongTargetMod() : TargetModSkill("#wangong-target")
    {
    }

    int getDistanceLimit(const Player *from, const Card *, const Player *) const
    {
        if (from->hasSkill("wangong") && from->getMark("&wangong") + from->getMark("wangong") > 0)
            return 1000;
        else
            return 0;
    }
};

JuguanDialog *JuguanDialog::getInstance(const QString &object, const QString &card_names)
{
    static JuguanDialog *instance;
    if (instance == NULL || instance->objectName() != object)
        instance = new JuguanDialog(object, card_names);

    return instance;
}

JuguanDialog::JuguanDialog(const QString &object, const QString &card_names)
    : cards(card_names)
{
    setObjectName(object);
    setWindowTitle(Sanguosha->translate(object));
    group = new QButtonGroup(this);

    button_layout = new QVBoxLayout;
    setLayout(button_layout);
    connect(group, SIGNAL(buttonClicked(QAbstractButton *)), this, SLOT(selectCard(QAbstractButton *)));
}

bool JuguanDialog::MarkJudge(const QString &button_name) const
{
    bool judge = true;
    QString mark = objectName() + "_juguan_remove_" + button_name;
    foreach (QString m, Self->getMarkNames()) {
        if (m.startsWith(mark) && Self->getMark(m) > 0) {
            judge = false;
            break;
        }
    }
    return judge;
}

bool JuguanDialog::isButtonEnabled(const QString &button_name) const
{
    const Card *card = map[button_name];
    return !Self->isCardLimited(card, Card::MethodUse) && card->isAvailable(Self) && MarkJudge(button_name);
}

void JuguanDialog::popup()
{
    Self->tag.remove(objectName());
    foreach (QAbstractButton *button, group->buttons()) {
        button_layout->removeWidget(button);
        group->removeButton(button);
        delete button;
    }

    if (cards.isEmpty()) {
        emit onButtonClick();
        return;
    }

    QStringList names = cards.split(","), created;
    if (names.contains("all_slashs")) {
        names.removeOne("all_slashs");
        QStringList all_slashs = Sanguosha->getSlashNames();
        foreach (const QString name, all_slashs) {
            if (created.contains(name)) continue;
            created << name;
            Card *card = Sanguosha->cloneCard(name);
            if (!card) continue;
            card->setSkillName(objectName());
            card->setParent(this);
            button_layout->addWidget(createButton(card));
        }
    }

    foreach (const QString name, names) {
        if (created.contains(name)) continue;
        created << name;
        Card *card = Sanguosha->cloneCard(name);
        if (!card) continue;
        card->setSkillName(objectName());
        card->setParent(this);
        button_layout->addWidget(createButton(card));
    }

    bool has_enabled_button = false;
    foreach (QAbstractButton *button, group->buttons()) {
        bool enabled = isButtonEnabled(button->objectName());
        if (enabled)
            has_enabled_button = true;
        button->setEnabled(enabled);
    }
    if (!has_enabled_button) {
        emit onButtonClick();
        return;
    }

    exec();
}

void JuguanDialog::selectCard(QAbstractButton *button)
{
    const Card *card = map.value(button->objectName());
    Self->tag[objectName()] = QVariant::fromValue(card);
    emit onButtonClick();
    accept();
}

QAbstractButton *JuguanDialog::createButton(const Card *card)
{
    QCommandLinkButton *button = new QCommandLinkButton(Sanguosha->translate(card->objectName()));
    button->setObjectName(card->objectName());
    button->setToolTip(card->getDescription());

    map.insert(card->objectName(), card);
    group->addButton(button);

    return button;
}

JuguanCard::JuguanCard()
{
    mute = true;
    will_throw = false;
    handling_method = Card::MethodUse;
}

bool JuguanCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    const Card *_card = Self->tag.value("juguan").value<const Card *>();
    if (_card == NULL)
        return false;

    Card *card = Sanguosha->cloneCard(_card->objectName());
    card->setCanRecast(false);
    card->deleteLater();
    return card && card->targetFilter(targets, to_select, Self) && !Self->isProhibited(to_select, card, targets);
}

void JuguanCard::onUse(Room *room, CardUseStruct &card_use) const
{
    QString str = getUserString();
    if (str.isEmpty()) return;
    Card *card = Sanguosha->cloneCard(str);
    if (!card) return;
    card->addSubcards(subcards);
    card->setSkillName("juguan");
    room->setCardFlag(card, "juguan:" + card_use.from->objectName());
    card->deleteLater();
    room->useCard(CardUseStruct(card, card_use.from, card_use.to), true);
}

class JuguanVS : public OneCardViewAsSkill
{
public:
    JuguanVS() : OneCardViewAsSkill("juguan")
    {
        response_or_use = true;
    }

    bool viewFilter(const Card *to_select) const
    {
        if (to_select->isEquipped()) return false;
        const Card *c = Self->tag.value("juguan").value<const Card *>();
        if (!c || !c->isAvailable(Self)) return false;
        Card *card = Sanguosha->cloneCard(c->objectName());
        if (!card) return false;
        card->addSubcard(to_select);
        card->setSkillName("juguan");
        card->deleteLater();
        return card->isAvailable(Self) && !Self->isLocked(card, true);
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("JuguanCard") && !player->isKongcheng();
    }

    const Card *viewAs(const Card *originalCard) const
    {
        const Card *c = Self->tag.value("juguan").value<const Card *>();
        if (c && c->isAvailable(Self)) {
            JuguanCard *card = new JuguanCard;
            card->addSubcard(originalCard);
            card->setUserString(c->objectName());
            return card;
        }
        return NULL;
    }
};

class Juguan : public TriggerSkill
{
public:
    Juguan() : TriggerSkill("juguan")
    {
        events << DamageDone << EventPhaseChanging << DrawNCards;
        view_as_skill = new JuguanVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    QDialog *getDialog() const
    {
        return JuguanDialog::getInstance("juguan", "slash,duel");
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == DamageDone) {
            DamageStruct damage = data.value<DamageStruct>();
            if (damage.card && (damage.card->isKindOf("Slash") || damage.card->isKindOf("Duel"))) {
                QString name;
                foreach (QString flag, damage.card->getFlags()) {
                    if (!flag.startsWith("juguan:")) continue;
                    QStringList flags = flag.split(":");
                    if (flags.length() != 2) continue;
                    name = flags.last();
                    break;
                }
                if (!name.isEmpty())
                    room->addPlayerMark(damage.to, "&juguan+#" + name + "-Keep");
            }
            if (damage.from)
                room->setPlayerMark(damage.from, "&juguan+#" + damage.to->objectName() + "-Keep", 0);
        } else if (event == EventPhaseChanging) {
            if (data.value<PhaseChangeStruct>().to != Player::RoundStart) return false;
            int n = 0;
            QString mark = "&juguan+#" + player->objectName() + "-Keep";
            foreach (ServerPlayer *p, room->getAllPlayers(true)) {
                if (p->getMark(mark) > 0) {
                    room->setPlayerMark(p, mark, 0);
                    n++;
                }
            }
            if (n > 0 && player->isAlive())
                room->addPlayerMark(player, "juguan_draw-Clear", n);
        } else {
            DrawStruct draw = data.value<DrawStruct>();
			if (draw.reason!="draw_phase") return false;
            int mark = 2 * player->getMark("juguan_draw-Clear");
            if (mark < 1) return false;
            room->setPlayerMark(player, "juguan_draw-Clear", 0);

            LogMessage log;
            log.type = "#JuguanExtraDraw";
            log.from = player;
            log.arg = objectName();
            log.arg2 = QString::number(mark);
            room->sendLog(log);
            room->notifySkillInvoked(player, objectName());
            room->broadcastSkillInvoke(this);

            draw.num += mark;
			data = QVariant::fromValue(draw);
        }
        return false;
    }
};

CixiaoCard::CixiaoCard()
{
    mute = true;
}

bool CixiaoCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *) const
{
    if (targets.length() > 1) return false;
    if (targets.isEmpty())
        return to_select->getMark("&cxyizi") > 0;
    return true;
}

bool CixiaoCard::targetsFeasible(const QList<const Player *> &targets, const Player *) const
{
    return targets.length() == 2;
}

void CixiaoCard::onUse(Room *room, CardUseStruct &card_use) const
{
    CardUseStruct use = card_use;
    QVariant data = QVariant::fromValue(use);
    RoomThread *thread = room->getThread();

    thread->trigger(PreCardUsed, room, card_use.from, data);
    use = data.value<CardUseStruct>();

    room->broadcastSkillInvoke("cixiao");

    LogMessage log;
    log.from = card_use.from;
    log.to << card_use.to;
    log.type = "#UseCard";
    log.card_str = toString();
    room->sendLog(log);

    CardMoveReason reason(CardMoveReason::S_REASON_THROW, card_use.from->objectName(), QString(), "cixiao", QString());
    room->moveCardTo(this, card_use.from, NULL, Player::DiscardPile, reason, true);

    thread->trigger(CardUsed, room, card_use.from, data);
    use = data.value<CardUseStruct>();
    thread->trigger(CardFinished, room, card_use.from, data);
}

void CixiaoCard::use(Room *, ServerPlayer *, QList<ServerPlayer *> &targets) const
{
    ServerPlayer *first = targets.at(0);
    if (first->isDead() || first->getMark("&cxyizi") <= 0) return;
    ServerPlayer *second = targets.at(1);
    if (second->isDead()) return;

    first->loseMark("&cxyizi");
    second->gainMark("&cxyizi");
}

class CixiaoVS : public OneCardViewAsSkill
{
public:
    CixiaoVS() : OneCardViewAsSkill("cixiao")
    {
        filter_pattern = ".!";
        response_pattern = "@@cixiao";
    }

    const Card *viewAs(const Card *card) const
    {
        CixiaoCard *c = new CixiaoCard;
        c->addSubcard(card);
        return c;
    }
};

class Cixiao : public PhaseChangeSkill
{
public:
    Cixiao() : PhaseChangeSkill("cixiao")
    {
        view_as_skill = new CixiaoVS;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Start) return false;
        bool yizi = false;
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            if (p->getMark("&cxyizi") <= 0) continue;
            yizi = true;
            break;
        }
        if (yizi && player->canDiscard(player, "he"))
            room->askForUseCard(player, "@@cixiao", "@cixiao", -1, Card::MethodDiscard);
        else if (!yizi) {
            ServerPlayer *target = room->askForPlayerChosen(player, room->getOtherPlayers(player), "cixiao", "@cixiao-give", true, true);
            if (!target) return false;
            room->broadcastSkillInvoke(objectName());
            target->gainMark("&cxyizi");
        }
        return false;
    }
};

class CixiaoSkill : public TriggerSkill
{
public:
    CixiaoSkill() : TriggerSkill("#cixiao-skill")
    {
        events << MarkChanged;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    /*bool hasDingyuan(Room *room) const
    {
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            if (p->hasSkill("cixiao"))
                return true;
        }
        return false;
    }*/

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        //if (!hasDingyuan(room)) return false;
        MarkStruct mark = data.value<MarkStruct>();
        if (mark.name != "&cxyizi") return false;
        if (player->getMark("&cxyizi") <= 0)
            room->detachSkillFromPlayer(player, "panshi");
        else
            room->acquireSkill(player, "panshi");
        return false;
    }
};

class Xianshuai : public TriggerSkill
{
public:
    Xianshuai() : TriggerSkill("xianshuai")
    {
        events << Damage;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        if (room->getTag("XianshuaiFirstDamage").toInt() > 1) return false;
        DamageStruct damage = data.value<DamageStruct>();
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->isDead() || !p->hasSkill(this)) continue;
            room->sendCompulsoryTriggerLog(p, objectName(), true, true);
            p->drawCards(1, objectName());
            if (damage.from && p->isAlive() && p == damage.from && damage.to->isAlive())
                room->damage(DamageStruct("xianshuai", p, damage.to));
        }
        return false;
    }
};

class XianshuaiRecord : public TriggerSkill
{
public:
    XianshuaiRecord() : TriggerSkill("#xianshuai")
    {
        events << Damage << RoundStart;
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

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *, QVariant &) const
    {
        if (event == Damage) {
            int d = room->getTag("XianshuaiFirstDamage").toInt();
            room->setTag("XianshuaiFirstDamage", d + 1);
        } else
            room->removeTag("XianshuaiFirstDamage");
        return false;
    }
};

class Panshi : public TriggerSkill
{
public:
    Panshi() : TriggerSkill("panshi")
    {
        events << EventPhaseStart << DamageCaused << Damage;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() != Player::Start) return false;
            if (player->isKongcheng()) return false;
            //QList<ServerPlayer *> dingyuans = room->findPlayersBySkillName("cixiao");
            QList<ServerPlayer *> dingyuans;
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (p->hasSkill("cixiao", true) && p != player) {
                    dingyuans << p;
                    room->setPlayerFlag(p, "dingyuan");
                }
            }
            if (dingyuans.isEmpty()) return false;
            room->sendCompulsoryTriggerLog(player, objectName(), true, true);

            try {
                while (!player->isKongcheng()) {
                    if (player->isDead()) break;
                    QList<int> cards = player->handCards();
                    ServerPlayer *dingyuan = room->askForYiji(player, cards, objectName(), false, false, false, 1,
                                            dingyuans, CardMoveReason(), "@panshi-give", false);
                    if (!dingyuan) {
                        dingyuan = dingyuans.at(qrand() % dingyuans.length());
                        const Card *card = player->getRandomHandCard();
                        CardMoveReason reason(CardMoveReason::S_REASON_GIVE, player->objectName(), dingyuan->objectName(), "panshi", QString());
                        room->obtainCard(dingyuan, card, reason, false);
                    }
                    dingyuans.removeOne(dingyuan);
                    room->setPlayerFlag(dingyuan, "-dingyuan");
                    foreach (ServerPlayer *p, dingyuans) {
                        if (!p->hasSkill("cixiao", true)) {
                            dingyuans.removeOne(p);
                            room->setPlayerFlag(p, "-dingyuan");
                        }
                    }

                    if (dingyuans.isEmpty()) break;
                }
            }
            catch (TriggerEvent triggerEvent) {
                if (triggerEvent == TurnBroken || triggerEvent == StageChange) {
                    foreach (ServerPlayer *p, room->getAlivePlayers()) {
                        if (p->hasFlag("dingyuan"))
                            room->setPlayerFlag(p, "-dingyuan");
                    }
                }
                throw triggerEvent;
            }

            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (p->hasFlag("dingyuan"))
                    room->setPlayerFlag(p, "-dingyuan");
            }
        } else {
            if (player->getPhase() != Player::Play) return false;
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.card || !damage.card->isKindOf("Slash")) return false;
            if (!damage.to->hasSkill("cixiao", true)) return false;
            if (event == DamageCaused) {
                if (damage.to->isDead()) return false;
                LogMessage log;
                log.type = "#PanshiDamage";
                log.from = player;
                log.to << damage.to;
                log.arg = objectName();
                log.arg2 = QString::number(++damage.damage);
                room->sendLog(log);
                room->notifySkillInvoked(player, objectName());
                room->broadcastSkillInvoke(objectName());
                data = QVariant::fromValue(damage);
            } else {
                player->endPlayPhase();
            }
        }
        return false;
    }
};


class Yuanchou : public TriggerSkill
{
public:
    Yuanchou() : TriggerSkill("yuanchou")
    {
        events << CardUsed;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("Slash") || !use.card->isBlack()) return false;

        QList<ServerPlayer *> players;
        if (player->isAlive() && player->hasSkill(this))
            players << player;
        foreach (ServerPlayer *p, use.to) {
            if (p->hasSkill(this) && p != use.from)
                players << p;
        }
        room->sortByActionOrder(players);
        foreach (ServerPlayer *p, players)
            room->sendCompulsoryTriggerLog(p, this);

        QList<ServerPlayer *> playerss;
        if (players.contains(player)) {
            foreach (ServerPlayer *p, use.to) {
                playerss << p;
                p->addQinggangTag(use.card);
            }
        }
        foreach (ServerPlayer *p, players) {
            if (p == player || playerss.contains(p)) continue;
            p->addQinggangTag(use.card);
        }
        return false;
    }
};

class JueshengVS : public ZeroCardViewAsSkill
{
public:
    JueshengVS() : ZeroCardViewAsSkill("juesheng")
    {
    }

    const Card *viewAs() const
    {
        Duel *duel = new Duel(Card::NoSuit, 0);
        duel->setSkillName("juesheng");
        return duel;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        Duel *duel = new Duel(Card::NoSuit, 0);
        duel->setSkillName("juesheng");
        duel->deleteLater();
        return duel->isAvailable(player) && player->getMark("@jueshengMark") > 0;
    }
};

class Juesheng : public TriggerSkill
{
public:
    Juesheng() : TriggerSkill("juesheng")
    {
        events << PreCardUsed << DamageCaused << CardFinished << EventPhaseChanging;
        frequency = Limited;
        limit_mark = "@jueshengMark";
        view_as_skill = new JueshengVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    int getPriority(TriggerEvent event) const
    {
        if (event == PreCardUsed)
            return 5;
        return TriggerSkill::getPriority(event);
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == PreCardUsed) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card->isKindOf("Duel") || use.card->getSkillName() != objectName()) return false;

            room->removePlayerMark(player, "@jueshengMark");
            room->doSuperLightbox(player, objectName());

            QStringList targets;
            foreach (ServerPlayer *p, use.to)
                targets << p->objectName();
            room->setTag("Juesheng_" + use.card->toString(), targets);
        } else if (event == CardFinished) {
            CardUseStruct use = data.value<CardUseStruct>();
            room->removeTag("Juesheng_" + use.card->toString());
        } else if (event == EventPhaseChanging) {
            if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
            if (player->isDead() || player->getMark("juesheng_mark-Keep") <= 0 || !player->hasSkill(this, true)) return false;
            room->detachSkillFromPlayer(player, objectName());
        } else if (event == DamageCaused) {
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.card || !damage.card->isKindOf("Duel") || damage.card->getSkillName() != objectName()) return false;

            QString name = damage.to->objectName();
            QStringList names = room->getTag("Juesheng_" + damage.card->toString()).toStringList();
            if (!names.contains(name)) return false;
            names.removeOne(name);
            room->setTag("Juesheng_" + damage.card->toString(), names);

            int x = damage.to->property("JueshengSlashNum").toInt();

            LogMessage log;
            log.type = "#JueshengDamage";
            log.from = damage.from;
            log.to << damage.to;
            log.arg = objectName();
            log.arg2 = QString::number(x);
            room->sendLog(log);

            if (x > 0) {
                damage.damage = x;
                data = QVariant::fromValue(damage);
            }
            if (!damage.to->hasSkill(objectName(), true)) {
                int flag = damage.to->getMark("juesheng_mark-Keep") <= 0;
                room->setPlayerMark(damage.to, "juesheng_mark-Keep", 1);
                room->acquireSkill(damage.to, objectName(), true, flag);
            }
            if (x <= 0)
                return true;
        }
        return false;
    }
};

class JueshengRecord : public TriggerSkill
{
public:
    JueshengRecord() : TriggerSkill("#juesheng")
    {
        events  << CardFinished;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("Slash")) return false;
        int x = player->property("JueshengSlashNum").toInt();
        x++;
        room->setPlayerProperty(player, "JueshengSlashNum", x);
        return false;
    }
};

class Lulve : public PhaseChangeSkill
{
public:
    Lulve() : PhaseChangeSkill("lulve")
    {
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Play) return false;
        int num = player->getHandcardNum();
        QList<ServerPlayer *> targets;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->isKongcheng() || p->getHandcardNum() >= num) continue;
            targets << p;
        }
        if (targets.isEmpty()) return false;

        ServerPlayer *target = room->askForPlayerChosen(player, targets, objectName(), "@lulve-invoke", true, true);
        if (!target) return false;
        room->broadcastSkillInvoke(this);

        if (target->isDead()) return false;
        QStringList choices;
        if (!target->isKongcheng())
            choices << "give=" + player->objectName();
        choices << "fanmian=" + player->objectName();

        QString choice = room->askForChoice(target, objectName(), choices.join("+"), QVariant::fromValue(player));

        if (choice.startsWith("give")) {
            room->giveCard(target, player, target->handCards(), objectName(), false);
            if (player->isAlive())
                player->turnOver();
        } else {
            target->turnOver();
            if (target->isDead() || player->isDead()) return false;
            Slash *slash = new Slash(Card::NoSuit, 0);
            slash->setSkillName("_lulve");
            slash->deleteLater();
            if (!target->canSlash(player, slash, false)) return false;
            room->setCardFlag(slash, "YUANBEN");
            room->useCard(CardUseStruct(slash, target, player));
        }
        return false;
    }
};

class Zhuixi : public TriggerSkill
{
public:
    Zhuixi() : TriggerSkill("zhuixi")
    {
        events << DamageCaused;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (damage.to->isDead()) return false;

        bool from = damage.from->faceUp();
        bool to = damage.to->faceUp();
        if (from == to) return false;

        QList<ServerPlayer *> players;
        if (damage.from->hasSkill(this))
            players << damage.from;
        if (damage.to->hasSkill(this))
            players << damage.to;
        room->sortByActionOrder(players);

        foreach (ServerPlayer *p, players) {
            room->sendCompulsoryTriggerLog(p, this);
            ++damage.damage;
        }
        data = QVariant::fromValue(damage);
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

            room->removeTag("JuemanFirstUser");  //��������ʹ�õ���Ҳ�ᱻ��¼����Ҫ���tag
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

class Ranshang : public TriggerSkill
{
public:
    Ranshang() : TriggerSkill("ranshang")
    {
        events << EventPhaseStart << Damaged;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == Damaged) {
            DamageStruct damage = data.value<DamageStruct>();
            if (damage.nature != DamageStruct::Fire) return false;
            room->sendCompulsoryTriggerLog(player, objectName(), true, true);
            //player->gainMark("@rsran", damage.damage);
            player->gainMark("&rsran", damage.damage);
        } else {
            if (player->getPhase() != Player::Finish || player->getMark("&rsran") <= 0) return false;
            room->sendCompulsoryTriggerLog(player, objectName(), true, true);
            room->loseHp(HpLostStruct(player, player->getMark("&rsran"), objectName(), player));
        }
        return false;
    }
};

class Hanyong : public TriggerSkill
{
public:
    Hanyong() : TriggerSkill("hanyong")
    {
        events << CardUsed << DamageCaused;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == CardUsed) {
            if (!player->hasSkill(this)) return false;
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card->isKindOf("ArcheryAttack") && !use.card->isKindOf("SavageAssault")) return false;
            if (player->getHp() >= room->getTag("TurnLengthCount").toInt()) return false;
            if (!player->askForSkillInvoke(this, data)) return false;
            room->broadcastSkillInvoke(objectName());
            room->setCardFlag(use.card, "hanyong");
        } else {
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.card || !damage.card->hasFlag(objectName()) || damage.to->isDead()) return false;
            ++damage.damage;
            data = QVariant::fromValue(damage);
        }
        return false;
    }
};

OLLuanzhanCard::OLLuanzhanCard()
{
    mute = true;
}

bool OLLuanzhanCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    int n = Self->getMark("olluanzhan_target_num-Clear");
    return targets.length() < n && to_select->hasFlag("olluanzhan_canchoose");
}

void OLLuanzhanCard::onUse(Room *room, CardUseStruct &card_use) const
{
    foreach (ServerPlayer *p, card_use.to)
        room->setPlayerFlag(p, "olluanzhan_extratarget");
}

class OLLuanzhanVS : public ZeroCardViewAsSkill
{
public:
    OLLuanzhanVS() : ZeroCardViewAsSkill("olluanzhan")
    {
    }

    bool isEnabledAtPlay(const Player *) const
    {
        return false;
    }

    bool isEnabledAtResponse(const Player *, const QString &pattern) const
    {
        return pattern.contains("@@olluanzhan");
    }

    const Card *viewAs() const
    {
        QString pattern = Sanguosha->currentRoomState()->getCurrentCardUsePattern();
        if (pattern=="@@olluanzhan1")
            return new ExtraCollateralCard;
        return new OLLuanzhanCard;
    }
};

class OLLuanzhan : public TriggerSkill
{
public:
    OLLuanzhan() : TriggerSkill("olluanzhan")
    {
        events << TargetSpecified << PreCardUsed;
        view_as_skill = new OLLuanzhanVS;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (event == PreCardUsed) {
            int n = player->getMark("&luanzhanMark") + player->getMark("luanzhanMark") + player->getMark("olluanzhanMark");
            if (use.to.length()>=n) return false;
            if (!use.card->isKindOf("Slash") && !(use.card->isBlack() && use.card->isNDTrick())) return false;
			if (use.card->isKindOf("Collateral")) {
                for (int i = 1; i <= n; i++) {
                    bool canextra = false;
                    foreach (ServerPlayer *p, room->getAlivePlayers()) {
                        if (use.to.contains(p)) continue;
						if (player->canUse(use.card, p)) {
                            canextra = true;
                            break;
                        }
                    }
                    if (!canextra) break;
					QStringList tos;
					tos.append(use.card->toString());
					foreach (ServerPlayer *t, use.to)
						tos.append(t->objectName());
					room->setPlayerProperty(player, "extra_collateral", tos.join("+"));
                    room->askForUseCard(player, "@@olluanzhan1", QString("@luanzhan:%1::%2").arg(use.card->objectName()).arg(QString::number(n)));
					ServerPlayer *p = player->tag["ExtraCollateralTarget"].value<ServerPlayer *>();
					player->tag.remove("ExtraCollateralTarget");
					if (p) {
						LogMessage log;
						log.type = "#QiaoshuiAdd";
						log.from = player;
						log.to << p;
						log.card_str = use.card->toString();
						log.arg = "olluanzhan";
						room->sendLog(log);
						room->doAnimate(QSanProtocol::S_ANIMATE_INDICATE, player->objectName(), p->objectName());

						ServerPlayer *victim = p->tag["collateralVictim"].value<ServerPlayer *>();
						if (victim) {
							use.to.append(p);
							LogMessage log;
							log.type = "#CollateralSlash";
							log.from = player;
							log.to << victim;
							room->sendLog(log);
							room->doAnimate(QSanProtocol::S_ANIMATE_INDICATE, p->objectName(), victim->objectName());
						}
					}
                    room->sortByActionOrder(use.to);
                    data = QVariant::fromValue(use);
                }
            }else if(use.card->targetFixed()){
                bool canextra = false;
                foreach (ServerPlayer *p, room->getAlivePlayers()) {
                    if (use.to.contains(p) || !player->canUse(use.card,p)) continue;
                    room->setPlayerFlag(p, "olluanzhan_canchoose");
                    canextra = true;
                }
                if (!canextra) return false;
                room->setPlayerMark(player, "olluanzhan_target_num-Clear", n);
                player->tag["olluanzhanData"] = data;
                if (!room->askForUseCard(player, "@@olluanzhan", QString("@luanzhan:%1::%2").arg(use.card->objectName()).arg(n)))
                    return false;
                LogMessage log;
                foreach(ServerPlayer *p, room->getAlivePlayers()) {
                    room->setPlayerFlag(p, "-olluanzhan_canchoose");
                    if (p->hasFlag("olluanzhan_extratarget")) {
                        room->setPlayerFlag(p,"-olluanzhan_extratarget");
                        use.to.append(p);
                        log.to << p;
						room->doAnimate(QSanProtocol::S_ANIMATE_INDICATE, player->objectName(), p->objectName());
                    }
                }
                if (log.to.isEmpty()) return false;
                log.type = "#QiaoshuiAdd";
                log.from = player;
                log.card_str = use.card->toString();
                log.arg = "olluanzhan";
                room->sendLog(log);

                room->sortByActionOrder(use.to);
                data = QVariant::fromValue(use);
			}
        } else {
            if (!use.card->isKindOf("Slash") && !(use.card->isBlack() && use.card->isNDTrick())) return false;
            int n = player->getMark("&luanzhanMark") + player->getMark("luanzhanMark") + player->getMark("olluanzhanMark");
            if (use.to.length() < n) {
                room->setPlayerMark(player, "luanzhanMark", 0);
                room->setPlayerMark(player, "olluanzhanMark", 0);
                room->setPlayerMark(player, "&luanzhanMark", floor(n / 2));
            }
        }
        return false;
    }
};

class OLLuanzhanTargetMod : public TargetModSkill
{
public:
    OLLuanzhanTargetMod() : TargetModSkill("#olluanzhan-target")
    {
        frequency = NotFrequent;
        pattern = ".";
    }

    int getExtraTargetNum(const Player *from, const Card *card) const
    {
        if (from->hasSkill("olluanzhan") && (card->isKindOf("Slash") || (card->isBlack() && card->isNDTrick())))
            return from->getMark("&luanzhanMark") + from->getMark("luanzhanMark") + from->getMark("olluanzhanMark");
        return 0;
    }
};

class Xingluan : public TriggerSkill
{
public:
    Xingluan(const QString &xingluan) : TriggerSkill(xingluan), xingluan(xingluan)
    {
        events << CardFinished;
        frequency = Frequent;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->getPhase() != Player::Play || player->getMark(xingluan + "-PlayClear") > 0) return false;
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.card->isKindOf("SkillCard") || use.to.length() != 1) return false;
        if (!player->askForSkillInvoke(this)) return false;
        room->broadcastSkillInvoke(objectName());
        room->addPlayerMark(player, xingluan + "-PlayClear");
        QList<int> ids;
        foreach (int id, room->getDrawPile()) {
            if (Sanguosha->getCard(id)->getNumber() == 6)
                ids << id;
        }
		if(xingluan=="olxingluan"){
			QList<ServerPlayer *> tos;
			foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
				if(p->getCardCount()>0)
					tos << p;
				else{
					foreach (const Card *c, player->getCards("j")) {
						if(c->getNumber()==6){
							tos << player;
							break;
						}
					}
				}
			}
			foreach (const Card *c, player->getCards("ej")) {
				if(c->getNumber()==6){
					tos << player;
					break;
				}
			}
			ServerPlayer *to = room->askForPlayerChosen(player,tos,xingluan,"olxingluan0:",true);
			if(to){
				QString choices = "olxingluan3";
				foreach (const Card *c, to->getCards("ej")) {
					if(c->getNumber()==6){
						choices = "olxingluan1+olxingluan3";
						break;
					}
				}
				if(room->askForChoice(player,xingluan,choices)=="olxingluan1"){
					QList<int> disabled_ids;
					foreach (const Card *c, to->getCards("ej")) {
						if(c->getNumber()!=6)
							disabled_ids << c->getId();
					}
					int id = room->askForCardChosen(player,to,"ej",xingluan,false,Card::MethodNone,disabled_ids);
					room->obtainCard(player, id, true);
				}else{
					if(!room->askForDiscard(to,xingluan,1,1,true,true,"olxingluan01:"+player->objectName(),".|.|6")){
						const Card *c = room->askForExchange(to,xingluan,1,1,true);
						if (c) room->obtainCard(player, c, false);
					}
				}
			}else{
				QList<int> ag_ids;
				if(!ids.isEmpty()){
					int id = ids.at(qrand() % ids.length());
					ag_ids << id;
					ids.removeOne(id);
					if(!ids.isEmpty())
						ag_ids << ids.at(qrand() % ids.length());
				}
				if(ag_ids.isEmpty()){
					player->drawCards(1,xingluan);
				}else{
					room->fillAG(ag_ids);
                    int id = room->askForAG(player, ag_ids, true, xingluan);
					room->clearAG();
					room->obtainCard(player, id, true);
				}
			}
			return false;
		}
        if (ids.isEmpty()) {
            if (xingluan == "xingluan") {
                LogMessage log;
                log.type = "#XingluanNoSix";
                log.arg = QString::number(6);
                room->sendLog(log);
            } else if (xingluan == "tenyearxingluan")
                player->drawCards(6, xingluan);
            return false;
        }
        int id = ids.at(qrand() % ids.length());
        room->obtainCard(player, id, true);
        return false;
    }
private:
    QString xingluan;
};


class SpManyi : public TriggerSkill
{
public:
    SpManyi() : TriggerSkill("spmanyi")
    {
        events << CardEffected;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardEffectStruct effect = data.value<CardEffectStruct>();
        if (effect.card->isKindOf("SavageAssault")) {
            room->broadcastSkillInvoke(objectName());
            room->notifySkillInvoked(player, objectName());
            LogMessage log;
            log.type = "#SkillNullify";
            log.from = player;
            log.arg = objectName();
            log.arg2 = "savage_assault";
            room->sendLog(log);
            return true;
        }
        return false;
    }
};

class Mansi : public TriggerSkill
{
public:
    Mansi() : TriggerSkill("mansi")
    {
        events << CardFinished << PreDamageDone;
        frequency = Frequent;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *, QVariant &data) const
    {
        if (event == CardFinished) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card->isKindOf("SavageAssault")) return false;
            QStringList names = room->getTag("MansiDamage" + use.card->toString()).toStringList();
            room->removeTag("MansiDamage" + use.card->toString());
            if (names.isEmpty()) return false;
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (p->isDead() || !p->hasSkill(this)) continue;
                if (!p->askForSkillInvoke(objectName())) continue;
                room->broadcastSkillInvoke(objectName());
                p->drawCards(names.length(), objectName());
            }
        } else {
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.card || !damage.card->isKindOf("SavageAssault")) return false;
            //QStringList names = damage.card->tag["MansiDamage"].toStringList();
            QStringList names = room->getTag("MansiDamage" + damage.card->toString()).toStringList();
            if (names.contains(damage.to->objectName())) return false;
            names << damage.to->objectName();
            //damage.card->tag["MansiDamage"] = names;
            room->setTag("MansiDamage" + damage.card->toString(), names);
        }
        return false;
    }
};

class Souying : public TriggerSkill
{
public:
    Souying() : TriggerSkill("souying")
    {
        events << DamageCaused;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        ServerPlayer *from = damage.from;
        ServerPlayer *to = damage.to;
        if (!from || !to || from->isDead() || to->isDead()) return false;
        room->addPlayerMark(from, "souying_damage_ " + to->objectName() + "-Clear");
        QList<ServerPlayer *> players;
        if (from->hasSkill(this) && to->isMale() && from->getMark("souying_damage_ " + to->objectName() + "-Clear") == 2)
            players << from;
        if (from->isMale() && to->hasSkill(this) && from->getMark("souying_damage_ " + to->objectName() + "-Clear") == 2 && !players.contains(to))
            players << to;
        if (players.isEmpty()) return false;
        room->sortByActionOrder(players);

        foreach (ServerPlayer *p, players) {
            if (p->isDead() || !p->hasSkill(this)) continue;
            if (!p->canDiscard(p, "h") || p->getMark("souying_used-Clear") > 0) continue;
            if (!room->askForCard(p, ".", "souying-invoke:" + to->objectName(), data, objectName())) continue;
            room->broadcastSkillInvoke(objectName());
            room->addPlayerMark(p, "souying_used-Clear");
            if (p == from) {
                LogMessage log;
                log.type = "#SouyingAdd";
                log.from = from;
                log.to << to;
                log.arg = QString::number(damage.damage);
                log.arg2 = QString::number(++damage.damage);
                room->sendLog(log);
            } else if (p == to) {
                LogMessage log;
                log.type = (damage.damage > 1) ? "#SouyingReduce" : "#SouyingPrevent";
                log.from = from;
                log.to << to;
                log.arg = QString::number(damage.damage);
                log.arg2 = QString::number(--damage.damage);
                room->sendLog(log);
                if (damage.damage <= 0)
                    return true;
            }
        }
        data = QVariant::fromValue(damage);
        return false;
    }
};

class Zhanyuan : public PhaseChangeSkill
{
public:
    Zhanyuan() : PhaseChangeSkill("zhanyuan")
    {
        frequency = Wake;
        waked_skills = "xili";
    }

    bool canWake(TriggerEvent, ServerPlayer *player, QVariant &, Room *room) const
    {
        if (player->getPhase() != Player::Start || player->getMark(objectName()) > 0) return false;
        if (player->canWake(objectName())) return true;
        int mark = player->getMark("&zhanyuan_num") + player->getMark("zhanyuan_num");
        if (mark <= 7) return false;
        LogMessage log;
        log.type = "#ZhanyuanWake";
        log.from = player;
        log.arg = objectName();
        log.arg2 = QString::number(mark);
        room->sendLog(log);
        return true;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        room->notifySkillInvoked(player, objectName());
        room->broadcastSkillInvoke(objectName());
        room->doSuperLightbox(player, objectName());
        room->addPlayerMark(player, objectName());
        if (room->changeMaxHpForAwakenSkill(player, 1, objectName())) {
            QList<ServerPlayer *> males;
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (p->isMale())
                    males << p;
            }
            if (males.isEmpty()) return false;
            ServerPlayer *male = room->askForPlayerChosen(player, males, objectName(), "@zhanyuan-invoke", true);
            if (!male) return false;
            room->doAnimate(1, player->objectName(), male->objectName());
            QList<ServerPlayer *> players;
            players << player;
            if (!players.contains(male))
                players << male;
            if (players.isEmpty()) return false;
            room->sortByActionOrder(players);
            foreach (ServerPlayer *p, players) {
                if (p->hasSkill("xili", true)) continue;
                room->handleAcquireDetachSkills(p, "xili");
            }
            if (player->hasSkill("mansi", true))
                room->handleAcquireDetachSkills(player, "-mansi");
        }
        return false;
    }
};

class ZhanyuanRecord : public TriggerSkill
{
public:
    ZhanyuanRecord(const QString &zhanyuan) : TriggerSkill("#" + zhanyuan), zhanyuan(zhanyuan)
    {
        events << CardsMoveOneTime;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        QString mansi = "mansi";
        if (zhanyuan == "secondzhanyuan") mansi = "secondmansi";
        if (move.to && move.to->isAlive() && move.to == player && move.to_place == Player::PlaceHand && move.reason.m_skillName == mansi) {
            if (player->hasSkill(zhanyuan, true))
                room->addPlayerMark(player, "&" + zhanyuan + "_num", move.card_ids.length());
            else
                room->addPlayerMark(player, zhanyuan + "_num", move.card_ids.length());
        }
        return false;
    }
private:
    QString zhanyuan;
};

class Xili : public TriggerSkill
{
public:
    Xili() : TriggerSkill("xili")
    {
        events << TargetSpecified << DamageCaused << CardFinished;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *, QVariant &data) const
    {
        if (event == TargetSpecified) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.from->isDead() || !use.from->hasSkill(this, true) || !use.from->hasFlag("CurrentPlayer") || !use.card->isKindOf("Slash")) return false;
            foreach (ServerPlayer *p, room->getOtherPlayers(use.from)) {
                if (p->isDead() || !p->hasSkill(this, true) || !p->canDiscard(p, "h") || p->hasFlag("CurrentPlayer")) continue;
                if (!room->askForCard(p, ".", "xili-invoke", data, objectName())) continue;
                room->broadcastSkillInvoke(objectName());
                //int n = use.card->tag["XiliDamage"].toInt();
                //use.card->tag["XiliDamage"] = n + 1;
                int n = room->getTag("XiliDamage" + use.card->toString()).toInt();
                room->setTag("XiliDamage" + use.card->toString(), n + 1);
            }
        } else if (event == CardFinished) {
              CardUseStruct use = data.value<CardUseStruct>();
              if (use.card->isKindOf("SkillCard")) return false;
              //use.card->removeTag("XiliDamage");
              room->removeTag("XiliDamage" + use.card->toString());
        } else {
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.card || !damage.card->isKindOf("Slash") || damage.to->isDead()) return false;
            //int n = damage.card->tag["XiliDamage"].toInt(); //ai����ʱ�޷���ȡ���tag
            int n = room->getTag("XiliDamage" + damage.card->toString()).toInt();
            if (n <= 0) return false;
            damage.damage += n;
            data = QVariant::fromValue(damage);
        }
        return false;
    }
};

SecondMansiCard::SecondMansiCard()
{
    mute = true;
    target_fixed = true;
}

void SecondMansiCard::onUse(Room *room, CardUseStruct &card_use) const
{
    if (card_use.from->isKongcheng()) return;
    SavageAssault *sa = new SavageAssault(Card::SuitToBeDecided, 0);
    foreach (const Card *c, card_use.from->getHandcards())
        sa->addSubcard(c);
    sa->setSkillName("secondmansi");
    sa->deleteLater();
    if (!sa->isAvailable(card_use.from)) return;
    room->useCard(CardUseStruct(sa, card_use.from, QList<ServerPlayer *>()), true);
}

class SecondMansiVS : public ZeroCardViewAsSkill
{
public:
    SecondMansiVS() : ZeroCardViewAsSkill("secondmansi")
    {
    }

    const Card *viewAs() const
    {
        if (Self->isKongcheng()) return NULL;
        SavageAssault *sa = new SavageAssault(Card::SuitToBeDecided, 0);
        foreach (const Card *c, Self->getHandcards())
            sa->addSubcard(c);
        sa->setSkillName("secondmansi");
        sa->deleteLater();
        if (!sa->isAvailable(Self)) return NULL;
        //return sa;
        return new SecondMansiCard;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        SavageAssault *sa = new SavageAssault(Card::SuitToBeDecided, 0);
        foreach (const Card *c, player->getHandcards())
            sa->addSubcard(c);
        sa->setSkillName("secondmansi");
        sa->deleteLater();
        if (!sa->isAvailable(player)) return false;
        return !player->isKongcheng() && !player->hasUsed("SecondMansiCard");
    }
};

class SecondMansi : public MasochismSkill
{
public:
    SecondMansi() : MasochismSkill("secondmansi")
    {
        view_as_skill = new SecondMansiVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    void onDamaged(ServerPlayer *player, const DamageStruct &damage) const
    {
        if (!damage.card || !damage.card->isKindOf("SavageAssault")) return;
        Room *room = player->getRoom();
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->isDead() || !p->hasSkill(this)) continue;
            room->sendCompulsoryTriggerLog(p, objectName(), true, true);
            p->drawCards(1, objectName());
        }
    }
};

class SecondSouying : public TriggerSkill
{
public:
    SecondSouying() : TriggerSkill("secondsouying")
    {
        events << TargetConfirmed;
    }

    bool triggerable(const ServerPlayer *target, Room *room) const
    {
        return target != NULL && room->hasCurrent();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.card->isKindOf("SkillCard")) return false;
        if (use.from != player) return false;
        if (use.to.length() != 1 || use.from->isDead()) return false;

        ServerPlayer *first = use.to.first();
        if (first == use.from || first->getMark("secondsouying_num_" + use.from->objectName() + first->objectName() + "-Clear") == 1) return false;

        QList<ServerPlayer *> huamans;
        if (use.from->hasSkill(this))
            huamans << use.from;
        if (first->hasSkill(this))
            huamans << first;
        if (huamans.isEmpty()) return false;
        room->sortByActionOrder(huamans);

        foreach (ServerPlayer *p, huamans) {
            if (p->isDead() || !p->hasSkill(this)) continue;
            if (p->getMark("secondsouying-Clear") > 0 || !p->canDiscard(p, "he")) return false;

            QString prompt = "@secondsouying-dis:" + use.card->objectName();
            if (p == first)
                prompt = "@secondsouying-dis2:" + use.card->objectName();

            if (!room->askForCard(p, "..", prompt, data, objectName())) continue;
            room->broadcastSkillInvoke(objectName());
            room->addPlayerMark(p, "secondsouying-Clear");

            if (p == use.from) {
                if (!room->CardInTable(use.card)) return false;
                room->obtainCard(use.from, use.card, true);
            } else {
                use.nullified_list << p->objectName();
                data = QVariant::fromValue(use);
            }
        }
        return false;
    }
};

class SecondSouyingRecord : public TriggerSkill
{
public:
    SecondSouyingRecord() : TriggerSkill("#secondsouying-record")
    {
        events << PreCardUsed;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.card->isKindOf("SkillCard")) return false;
        foreach (ServerPlayer *p, use.to)
            room->addPlayerMark(p, "secondsouying_num_" + use.from->objectName() + p->objectName() + "-Clear");
        return false;
    }
};

class SecondZhanyuan : public PhaseChangeSkill
{
public:
    SecondZhanyuan() : PhaseChangeSkill("secondzhanyuan")
    {
        frequency = Wake;
        waked_skills = "secondxili";
    }

    bool canWake(TriggerEvent, ServerPlayer *player, QVariant &, Room *room) const
    {
        if (player->getPhase() != Player::Start || player->getMark(objectName()) > 0) return false;
        if (player->canWake(objectName())) return true;
        int mark = player->getMark("&secondzhanyuan_num") + player->getMark("secondzhanyuan_num");
        if (mark <= 7) return false;
        LogMessage log;
        log.type = "#ZhanyuanWake";
        log.from = player;
        log.arg = objectName();
        log.arg2 = QString::number(mark);
        room->sendLog(log);
        return true;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        room->notifySkillInvoked(player, objectName());
        room->broadcastSkillInvoke(objectName());
        room->doSuperLightbox(player, objectName());
        room->addPlayerMark(player, objectName());
        if (room->changeMaxHpForAwakenSkill(player, 1, objectName())) {
            room->recover(player, RecoverStruct("secondzhanyuan", player));
            QList<ServerPlayer *> males, geters;
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (p->isMale())
                    males << p;
            }
            if (!males.isEmpty()) {
                ServerPlayer *male = room->askForPlayerChosen(player, males, objectName(), "@secondzhanyuan-invoke", true);
                if (male) {
                    room->doAnimate(1, player->objectName(), male->objectName());
                    geters << male;
                }
            }
            if (!geters.contains(player))
                geters << player;
            if (geters.isEmpty()) return false;
            room->sortByActionOrder(geters);

            foreach (ServerPlayer *p, geters) {
                if (p->hasSkill("secondxili", true)) continue;
                room->handleAcquireDetachSkills(p, "secondxili");
            }
            if (player->hasSkill("secondmansi", true))
                room->handleAcquireDetachSkills(player, "-secondmansi");
        }
        return false;
    }
};

class SecondXili : public TriggerSkill
{
public:
    SecondXili() : TriggerSkill("secondxili")
    {
        events << DamageCaused;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive() && target->hasFlag("CurrentPlayer") && target->hasSkill(this, true);
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (damage.to->hasSkill(this, true)) return false;

        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p == damage.from || p->getMark("secondxili-Clear") > 0) continue;
            if (!damage.from || damage.from->isDead() || !damage.from->hasSkill(this, true)) return false;
            if (damage.to->isDead() || damage.to->hasSkill(this, true)) return false;

            if (p->isDead() || !p->hasSkill(this) || p->hasFlag("CurrentPlayer")) continue;
            if (!p->canDiscard(p, "he")) continue;
            if (!room->askForCard(p, "..", "@secondxili-dis:" + damage.to->objectName(), data, objectName())) continue;
            room->broadcastSkillInvoke(objectName());
            room->addPlayerMark(p, "secondxili-Clear");

            LogMessage log;
            log.type = "#SecondxiliDamage";
            log.from = damage.from;
            log.to << damage.to;
            log.arg = QString::number(damage.damage);
            log.arg2 = QString::number(++damage.damage);
            room->sendLog(log);

            data = QVariant::fromValue(damage);

            QList<ServerPlayer *> drawers;
            drawers << p << damage.from;
            room->sortByActionOrder(drawers);
            room->drawCards(drawers, 2, objectName());
        }
        return false;
    }
};

class Youyan : public TriggerSkill
{
public:
    Youyan() : TriggerSkill("youyan")
    {
        events << CardsMoveOneTime;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->getPhase() != Player::Play && player->getPhase() != Player::Discard) return false;
        QString phase = QString::number(int(player->getPhase()));
        if (player->getMark("youyan-" + phase + "Clear") > 0) return false;

        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if ((move.reason.m_reason & CardMoveReason::S_MASK_BASIC_REASON) == CardMoveReason::S_REASON_DISCARD) {
            if (move.from != player || !(move.from_places.contains(Player::PlaceHand) || move.from_places.contains(Player::PlaceEquip)))
                return false;
            if (move.to_place != Player::DiscardPile) return false;

            QList<Card::Suit> suits;
            for (int i = 0; i < move.card_ids.length(); i++) {
                if (move.from_places.at(i) == Player::PlaceHand || move.from_places.at(i) == Player::PlaceEquip) {
                    const Card *card = Sanguosha->getCard(move.card_ids.at(i));
                    if (!suits.contains(card->getSuit()))
                        suits << card->getSuit();
                }
            }
            if (suits.length() >= 4) return false;

            if (!player->askForSkillInvoke(this, data)) return false;
            room->broadcastSkillInvoke(this);
            room->addPlayerMark(player, "youyan-" + phase + "Clear");

            QList<const Card *> cards;
            foreach (int id, room->getDrawPile()) {
                const Card *card = Sanguosha->getCard(id);
                if (suits.contains(card->getSuit())) continue;
                cards << card;
            }
            if (cards.isEmpty()) return false;

            DummyCard *dummy = new DummyCard;
            dummy->deleteLater();

            while (!cards.empty()) {
                const Card *card = cards.first();
                Card::Suit suit = card->getSuit();
                QList<const Card *> new_cards;
                foreach (const Card *c, cards) {
                    if (c->getSuit() != suit) continue;
                    new_cards << c;
                    cards.removeOne(c);
                }
                const Card *cd = new_cards.at(qrand() % new_cards.length());
                dummy->addSubcard(cd);
            }

            if (dummy->subcardsLength() == 0) return false;
            room->obtainCard(player, dummy, true);
        }
        return false;
    }
};

class Zhuihuan : public PhaseChangeSkill
{
public:
    Zhuihuan() : PhaseChangeSkill("zhuihuan")
    {
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Finish) return false;
        ServerPlayer *target = room->askForPlayerChosen(player, room->getAlivePlayers(), objectName(), "", true, true);
        if (!target) return false;
        room->broadcastSkillInvoke(this);
        room->addPlayerMark(target, "&zhuihuan");
        return false;
    }
};

class ZhuihuanEffect : public TriggerSkill
{
public:
    ZhuihuanEffect() : TriggerSkill("#zhuihuan")
    {
        events << DamageDone << EventPhaseStart << Death;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == DamageDone) {
            DamageStruct damage = data.value<DamageStruct>();
            if (damage.to->isDead() || damage.to->getMark("&zhuihuan") <= 0 || !damage.from) return false;
            QStringList names = damage.to->tag["zhuihuan_damage_from"].toStringList();
            if (names.contains(damage.from->objectName())) return false;
            names << damage.from->objectName();
            damage.to->tag["zhuihuan_damage_from"] = names;
        } else if (event == EventPhaseStart) {
            if (player->isDead() || player->getPhase() != Player::Start) return false;
            room->setPlayerMark(player, "&zhuihuan", 0);
            QStringList names = player->tag["zhuihuan_damage_from"].toStringList();
            player->tag.remove("zhuihuan_damage_from");

            bool effect = false;

            foreach (QString name, names) {
                ServerPlayer *p = room->findChild<ServerPlayer *>(name);
                if (!p || p->isDead()) continue;

                if (!effect) {
                    effect = true;
                    LogMessage log;
                    log.type = "#ZhenguEffect";
                    log.arg = "zhuihuan";
                    log.from = player;
                    room->sendLog(log);
                    room->broadcastSkillInvoke("zhuihuan");
                }

                if (p->getHp() > player->getHp())
                    room->damage(DamageStruct("zhuihuan", player, p, 2));
                else {
                    DummyCard *dummy = new DummyCard();
                    dummy->deleteLater();

                    QList<int> discards;
                    foreach (int id, p->handCards()) {
                        if (p->canDiscard(p, id))
                            discards << id;
                    }
                    for (int i = 0; i < 2; i++) {
                        if (discards.isEmpty()) break;
                        int id = discards.at(qrand() % discards.length());
                        discards.removeOne(id);
                        dummy->addSubcard(id);
                    }
                    if (dummy->subcardsLength() == 0) {
                        LogMessage log;
                        log.type = "#ZhuihuanCantDiscard";
                        log.from = p;
                        room->sendLog(log);
                    } else
                        room->throwCard(dummy, p, NULL);
                }
            }
        } else if (event == Death) {
            DeathStruct death = data.value<DeathStruct>();
            if (death.who != player) return false;
            death.who->tag.remove("zhuihuan_damage_from");
        }
        return false;
    }
};

class JinZhefu : public TriggerSkill
{
public:
    JinZhefu() : TriggerSkill("jinzhefu")
    {
        events << CardFinished << PostCardResponded;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->hasFlag("CurrentPlayer")) return false;

        const Card *card = NULL;
        if (event == CardFinished)
            card = data.value<CardUseStruct>().card;
        else
            card = data.value<CardResponseStruct>().m_card;
        if (!card || !card->isKindOf("BasicCard")) return false;

        QList<ServerPlayer *> targets;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->isKongcheng()) continue;
            targets << p;
        }
        if (targets.isEmpty()) return false;

        QString name = card->objectName();
        ServerPlayer *t = room->askForPlayerChosen(player, targets, objectName(), "@jinzhefu-invoke:" + name, true, true);
        if (!t) return false;
        player->peiyin(this);

        QString pattern = card->getClassName();
        if (card->isKindOf("Slash")) {
            pattern = "Slash";
            name = "slash";
        }

        t->tag["JinZhefuForAI"] = pattern;
        if (room->askForDiscard(t, objectName(), 1, 1, true, false, "@jinzhefu-discard:" + player->objectName() + "::" + name, pattern))
            return false;
        room->damage(DamageStruct(objectName(), player, t));
        return false;
    }
};

class JinYidu : public TriggerSkill
{
public:
    JinYidu() : TriggerSkill("jinyidu")
    {
        events << CardFinished;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.to.length() != 1) return false;
        if (use.card->isKindOf("Slash") || (use.card->isDamageCard() && use.card->isNDTrick())) {
            ServerPlayer *to = use.to.first();
            if (to->isKongcheng() || use.card->hasFlag("DamageDone_" + to->objectName())) return false;
            if (!player->askForSkillInvoke(this, to)) return false;
            player->peiyin(this);

            QList<int> cards;
            for (int i = 0; i < 3; i++) {
                if (to->getHandcardNum()<=i) break;
                int id = room->askForCardChosen(player, to, "h", objectName(), false, Card::MethodNone, cards, i > 0);
                if (id < 0) break;
                cards << id;
            }
            room->showCard(to, cards);

            Card::Color color = Sanguosha->getCard(cards.first())->getColor();
            foreach (int id, cards) {
                if (Sanguosha->getCard(id)->getColor() != color)
                    return false;
            }

            QList<int> to_throw;
            foreach (int id, cards) {
                if (!to->canDiscard(to, id)) continue;
                to_throw << id;
            }
            if (to_throw.isEmpty()) return false;

            DummyCard dummy(to_throw);
            room->throwCard(&dummy, to);
        }
        return false;
    }
};

LianzhuCard::LianzhuCard(QString lianzhu) : lianzhu(lianzhu)
{
    will_throw = false;
    handling_method = Card::MethodNone;
}

void LianzhuCard::onEffect(CardEffectStruct &effect) const
{
    Room *room = effect.from->getRoom();
    int id = getSubcards().first();
    room->showCard(effect.from, id);
    CardMoveReason reason(CardMoveReason::S_REASON_GIVE, effect.from->objectName(), effect.to->objectName(), lianzhu, QString());
    room->obtainCard(effect.to, this, reason, true);
    if (effect.to->isDead()) return;
    const Card *card = Sanguosha->getCard(id);
    if (!card->isBlack()) {
        if (lianzhu == "tenyearlianzhu" && card->isRed())
            effect.from->drawCards(1, lianzhu);
        return;
    }
    effect.to->tag["LianzhuFrom"] = QVariant::fromValue(effect.from);
    const Card *dis = room->askForDiscard(effect.to, lianzhu, 2, 2, true, true, "lianzhu-discard:" + effect.from->objectName());
    effect.to->tag.remove("LianzhuFrom");
    if (dis) return;
    effect.from->drawCards(2, lianzhu);
}

TenyearLianzhuCard::TenyearLianzhuCard() : LianzhuCard("tenyearlianzhu")
{
    will_throw = false;
    handling_method = Card::MethodNone;
}

class Lianzhu : public OneCardViewAsSkill
{
public:
    Lianzhu(const QString &lianzhu) : OneCardViewAsSkill(lianzhu), lianzhu(lianzhu)
    {
        filter_pattern = ".";
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        if (lianzhu == "lianzhu")
            return !player->hasUsed("LianzhuCard");
        else if (lianzhu == "tenyearlianzhu")
            return !player->hasUsed("TenyearLianzhuCard");
        else
            return false;
    }

    const Card *viewAs(const Card *originalCard) const
    {
        if (lianzhu == "lianzhu") {
            LianzhuCard *card = new LianzhuCard;
            card->addSubcard(originalCard);
            return card;
        } else if (lianzhu == "tenyearlianzhu") {
            TenyearLianzhuCard *card = new TenyearLianzhuCard;
            card->addSubcard(originalCard);
            return card;
        }
        return NULL;
    }
private:
    QString lianzhu;
};

class Xiahui : public TriggerSkill
{
public:
    Xiahui(const QString &xiahui) : TriggerSkill(xiahui), xiahui(xiahui)
    {
        events << EventPhaseProceeding << CardsMoveOneTime;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseProceeding) {
            if (player->getPhase() != Player::Discard) return false;
            QList<int> blacks;
            foreach (int id, player->handCards()) {
                if (Sanguosha->getCard(id)->isBlack())
                    blacks << id;
            }
            room->sendCompulsoryTriggerLog(player, this);
            if (blacks.isEmpty()) return false;
            room->ignoreCards(player, blacks);
        } else {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if ((move.from_places.contains(Player::PlaceHand) || move.from_places.contains(Player::PlaceEquip))
				&& move.to_place == Player::PlaceHand && move.from != move.to and move.from == player) {
				ServerPlayer *to = (ServerPlayer *)move.to;
				if (!to || to->isDead()) return false;
				QString string = xiahui + "_limited" + player->objectName();
				QVariantList limited = to->tag[string].toList();
				for (int i = 0; i < move.card_ids.length(); i++) {
					if (!Sanguosha->getCard(move.card_ids.at(i))->isBlack()) continue;
					if (move.from_places.at(i) == Player::PlaceHand || move.from_places.at(i) == Player::PlaceEquip) {
						if (!limited.contains(QVariant(move.card_ids.at(i))))
							limited << move.card_ids.at(i);
					}
				}
				if (limited.isEmpty()) return false;
				room->sendCompulsoryTriggerLog(player, this);
				to->tag[string] = limited;

				foreach (int id, VariantList2IntList(limited))
					room->setPlayerCardLimitation(to, "use,response,discard", QString::number(id), false);
            }
        }
        return false;
    }
private:
    QString xiahui;
};

class XiahuiClear : public TriggerSkill
{
public:
    XiahuiClear(const QString &xiahui) : TriggerSkill("#" + xiahui + "-clear"), xiahui(xiahui)
    {
        events << EventLoseSkill << HpChanged << Death << EventPhaseEnd;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventLoseSkill) {
            if (player->isDead() || data.toString() != xiahui) return false;
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                QString string = xiahui + "_limited" + player->objectName();
                QVariantList limited = p->tag[string].toList();
                if (limited.isEmpty()) continue;
                QList<int> limit_ids = VariantList2IntList(limited);
                p->tag.remove(string);

                foreach (int id, limit_ids) {
                    room->removePlayerCardLimitation(p, "use,response,discard", QString::number(id) + "$0");
                }
            }
        } else if (event == HpChanged) {
            if (player->isDead() || data.isNull() || data.canConvert<RecoverStruct>()) return false;
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                QString string = xiahui + "_limited" + p->objectName();
                QVariantList limited = player->tag[string].toList();
                if (limited.isEmpty()) continue;
                QList<int> limit_ids = VariantList2IntList(limited);
                player->tag.remove(string);

                foreach (int id, limit_ids) {
                    room->removePlayerCardLimitation(player, "use,response,discard", QString::number(id) + "$0");
                }
            }
        } else if (event == EventPhaseEnd) {
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (player->isDead()) return false;
                if (p->isDead() || !p->hasSkill("tenyearxiahui") || player->getMark("tenyearxiahui_lose_" + p->objectName() + "-Clear") <=0)
                    continue;
                QString string = "tenyearxiahui_limited" + p->objectName();
                QVariantList limited = player->tag[string].toList();
                if (limited.isEmpty()) continue;
                QList<int> limited_ids = VariantList2IntList(limited);
                bool contain = false;
                foreach (int id, player->handCards()) {
                    if (limited_ids.contains(id)) {
                        contain = true;
                        break;
                    }
                }
                if (contain) continue;
                room->sendCompulsoryTriggerLog(p, "tenyearxiahui", true, true);
                room->loseHp(HpLostStruct(player, 1, "tenyearxiahui", p));
            }
        } else {
            DeathStruct death = data.value<DeathStruct>();
            if (death.who == player && player->hasSkill("xiahui")) {
                foreach (ServerPlayer *p, room->getAlivePlayers()) {
                    QString string = xiahui + "_limited" + player->objectName();
                    QVariantList limited = p->tag[string].toList();
                    if (limited.isEmpty()) continue;
                    QList<int> limit_ids = VariantList2IntList(limited);
                    p->tag.remove(string);

                    foreach (int id, limit_ids) {
                        room->removePlayerCardLimitation(p, "use,response,discard", QString::number(id) + "$0");
                    }
                }
            } else {
                foreach (ServerPlayer *p, room->getAlivePlayers()) {
                    QString string = xiahui + "_limited" + p->objectName();
                    QVariantList limited = player->tag[string].toList();
                    if (limited.isEmpty()) continue;
                    QList<int> limit_ids = VariantList2IntList(limited);
                    player->tag.remove(string);

                    foreach (int id, limit_ids) {
                        room->removePlayerCardLimitation(player, "use,response,discard", QString::number(id) + "$0");
                    }
                }
            }
        }
        return false;
    }
private:
    QString xiahui;
};

class Yishe : public TriggerSkill
{
public:
    Yishe() : TriggerSkill("yishe")
    {
        events << EventPhaseStart << CardsMoveOneTime;
        frequency = Frequent;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == EventPhaseStart) {
            if (player->getPile("rice").isEmpty() && player->getPhase() == Player::Finish) {
                if (player->askForSkillInvoke(this)) {
                    room->broadcastSkillInvoke(objectName());
                    player->drawCards(2, objectName());
                    if (!player->isNude()) {
                        const Card *dummy = room->askForExchange(player, objectName(), 2, 2, true, "@yishe");
                        player->addToPile("rice", dummy);
                    }
                }
            }
        } else {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.from == player && move.from_pile_names.contains("rice") && move.from->getPile("rice").isEmpty() && player->getLostHp() > 0) {
                room->sendCompulsoryTriggerLog(player, objectName(), true, true);
                room->recover(player, RecoverStruct("yishe", player));
            }
        }
        return false;
    }
};

BushiCard::BushiCard()
{
    target_fixed = true;
    will_throw = false;
    handling_method = Card::MethodNone;
}

void BushiCard::onUse(Room *, CardUseStruct &) const
{
}

class BushiVS : public OneCardViewAsSkill
{
public:
    BushiVS() : OneCardViewAsSkill("bushi")
    {
        response_pattern = "@@bushi";
        expand_pile = "rice,%rice";
    }

    bool viewFilter(const Card *to_select) const{
        QString name = Self->property("bushi_from").toString();
        if (name == QString()) return false;
        const Player *from = NULL;
        QList<const Player *> ali = Self->getAliveSiblings();
        ali << Self;
        foreach (const Player *p, ali) {
            if (p->objectName() == name) {
                from = p;
                break;
            }
        }
        if (from == NULL) return false;
        return from->getPile("rice").contains(to_select->getEffectiveId());
    }

    const Card *viewAs(const Card *card) const
    {
        BushiCard *bs = new BushiCard;
        bs->addSubcard(card);
        return bs;
    }
};

class Bushi : public TriggerSkill
{
public:
    Bushi() : TriggerSkill("bushi")
    {
        events << Damage << Damaged;
        view_as_skill = new BushiVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!player->hasSkill(this) || player->getPile("rice").isEmpty())
            return false;

        DamageStruct damage = data.value<DamageStruct>();
        ServerPlayer *p = damage.to;
        if (event == Damage && player == p) return false;
        if (event == Damaged && damage.from && damage.from == p) return false;

        if (!damage.from || damage.from->isDead() || damage.to->isDead())
            return false;

        for (int i = 0; i < damage.damage; ++i) {
            room->setPlayerProperty(p, "bushi_from", player->objectName());
            const Card *c = room->askForUseCard(p, "@@bushi", "@bushi", -1, Card::MethodNone);
            room->setPlayerProperty(p, "bushi_from", QString());
            if (!c) break;
            LogMessage log;
            log.type = (p == player) ? "#InvokeSkill" : "#InvokeOthersSkill";
            log.arg = objectName();
            log.from = p;
            log.to << player;
            room->sendLog(log);
            room->notifySkillInvoked(player, objectName());
            room->broadcastSkillInvoke(objectName());

            if (player == p) {
                LogMessage log;
                log.type = "$KuangbiGet";
                log.arg = "rice";
                log.from = p;
                log.card_str = Sanguosha->getCard(c->getSubcards().first())->toString();
                room->sendLog(log);
            }
            p->obtainCard(c, true);

            if (p->isDead() || player->getPile("rice").isEmpty())
                break;
        }
        return false;
    }
};

MidaoCard::MidaoCard()
{
    target_fixed = true;
    will_throw = false;
    handling_method = Card::MethodResponse;
}

void MidaoCard::onUse(Room *, CardUseStruct &) const
{
}

class MidaoVS : public OneCardViewAsSkill
{
public:
    MidaoVS() : OneCardViewAsSkill("midao")
    {
        response_pattern = "@@midao";
        filter_pattern = ".|.|.|rice";
        expand_pile = "rice";
    }

    const Card *viewAs(const Card *card) const
    {
        MidaoCard *bs = new MidaoCard;
        bs->addSubcard(card);
        return bs;
    }
};

class Midao : public RetrialSkill
{
public:
    Midao() : RetrialSkill("midao", false)
    {
        view_as_skill = new MidaoVS;
    }

    const Card *onRetrial(ServerPlayer *player, JudgeStruct *judge) const
    {
        if (player->getPile("rice").isEmpty())
            return NULL;

        QStringList prompt_list;
        prompt_list << "@midao-card" << judge->who->objectName() << objectName()
			<< judge->reason << QString::number(judge->card->getEffectiveId());
        QString prompt = prompt_list.join(":");

        Room *room = player->getRoom();
        player->tag["judgeData"] = QVariant::fromValue(judge);
        const Card *c = room->askForUseCard(player, "@@midao", prompt, -1, Card::MethodResponse);
        if (c) {
            room->broadcastSkillInvoke(objectName());
            return Sanguosha->getCard(c->getEffectiveId());
        }
        return NULL;
    }
};

class Zongkui : public TriggerSkill
{
public:
    Zongkui() : TriggerSkill("zongkui")
    {
        events << EventPhaseStart << RoundStart;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() != Player::RoundStart) return false;
            QList<ServerPlayer *> players;
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (p->getMark("&kui") <= 0)
                    players << p;
            }
            if (players.isEmpty()) return false;
            ServerPlayer *target = room->askForPlayerChosen(player, players, objectName(), "@zongkui-invoke", true, true);
            if (!target) return false;
            room->broadcastSkillInvoke(objectName());
            target->gainMark("&kui");
        } else {
            int hp = player->getHp();
            QList<ServerPlayer *> players;
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (p->getHp() < hp)
                    hp = p->getHp();
            }
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (p->getHp() == hp && p->getMark("&kui") <= 0)
                    players << p;
            }
            if (players.isEmpty()) return false;
            room->sendCompulsoryTriggerLog(player, objectName(), true, true);
            ServerPlayer *target = room->askForPlayerChosen(player, players, objectName(), "@zongkui-trigger");
            room->doAnimate(1, player->objectName(), target->objectName());
            target->gainMark("&kui");
        }
        return false;
    }
};

class Guju : public MasochismSkill
{
public:
    Guju() : MasochismSkill("guju")
    {
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    void onDamaged(ServerPlayer *player, const DamageStruct &) const
    {
        if (player->getMark("&kui") <= 0) return;
        Room *room = player->getRoom();
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->isDead() || !p->hasSkill(this)) continue;
            room->sendCompulsoryTriggerLog(p, objectName(), true, true);
            p->drawCards(1, objectName());
        }
    }
};

class Baijia : public PhaseChangeSkill
{
public:
    Baijia() : PhaseChangeSkill("baijia")
    {
        frequency = Wake;
        waked_skills = "spcanshi";
    }

    bool canWake(TriggerEvent, ServerPlayer *player, QVariant &, Room *room) const
    {
        if (player->getPhase() != Player::Start || player->getMark(objectName()) > 0) return false;
        if (player->canWake(objectName())) return true;
        int mark = player->getMark("&baijia_num") + player->getMark("baijia_num");
        if (mark >= 7) {
            LogMessage log;
            log.type = "#BaijiaWake";
            log.from = player;
            log.arg = objectName();
            log.arg2 = QString::number(mark);
            room->sendLog(log);
            return true;
        }
        return false;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        room->notifySkillInvoked(player, objectName());
        room->broadcastSkillInvoke(objectName());
        room->doSuperLightbox(player, objectName());
        room->addPlayerMark(player, objectName());
        if (room->changeMaxHpForAwakenSkill(player, 1, objectName())) {
            room->recover(player, RecoverStruct("baijia", player));
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (p->isAlive() && p->getMark("&kui") <= 0)
                    p->gainMark("&kui");
            }
            room->handleAcquireDetachSkills(player, "-guju|spcanshi");
        }
        return false;
    }
};

class BaijiaRecord : public TriggerSkill
{
public:
    BaijiaRecord() : TriggerSkill("#baijia")
    {
        events << CardsMoveOneTime;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (move.to && move.to->isAlive() && move.to == player && move.to_place == Player::PlaceHand && move.reason.m_skillName == "guju") {
            if (player->hasSkill("baijia", true))
                room->addPlayerMark(player, "&baijia_num", move.card_ids.length());
            else
                room->addPlayerMark(player, "baijia_num", move.card_ids.length());
        }
        return false;
    }
};

SpCanshiCard::SpCanshiCard()
{
}

bool SpCanshiCard::targetFilter(const QList<const Player *> &, const Player *to_select, const Player *Self) const
{
    QStringList names = Self->property("spcanshi_ava").toString().split("+");
    return to_select->getMark("&kui") > 0 && names.contains(to_select->objectName());
}

void SpCanshiCard::onUse(Room *room, CardUseStruct &card_use) const
{
    foreach (ServerPlayer *p, card_use.to) {
        room->doAnimate(1, card_use.from->objectName(), p->objectName());
        room->setPlayerFlag(p, "spcanshi_extra");
    }
}

class SpCanshiVS : public ZeroCardViewAsSkill
{
public:
    SpCanshiVS() : ZeroCardViewAsSkill("spcanshi")
    {
        response_pattern = "@@spcanshi";
    }

    bool isEnabledAtPlay(const Player *) const
    {
        return false;
    }

    const Card *viewAs() const
    {
        return new SpCanshiCard;
    }
};

class SpCanshi : public TriggerSkill
{
public:
    SpCanshi() : TriggerSkill("spcanshi")
    {
        events << TargetSpecifying;
        view_as_skill = new SpCanshiVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("BasicCard") && !use.card->isNDTrick()) return false;
        if (use.card->isKindOf("Collateral")) return false;
        if (use.to.length() != 1) return false;
        if (use.from->hasSkill(this)) {
            QStringList ava;
            room->setCardFlag(use.card, "spcanshi_distance");
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if ((use.card->isKindOf("AOE") && p == use.from) || p->getMark("&kui") <= 0) continue;
                if (use.to.contains(p) || room->isProhibited(use.from, p, use.card)) continue;
                if (use.card->targetFixed()) {
                    if (!use.card->isKindOf("Peach") || p->isWounded())
                        ava << p->objectName();
                } else {
                    if (use.card->targetFilter(QList<const Player *>(), p, use.from))
                        ava << p->objectName();
                }
            }
            room->setCardFlag(use.card, "-spcanshi_distance");
            if (ava.isEmpty()) return false;
            QString names = ava.join("+");
            room->setPlayerProperty(player, "spcanshi_ava", names);
            player->tag["SPCanshiForAI"] = data;
            if (!room->askForUseCard(player, "@@spcanshi", "@spcanshi:" + use.card->objectName())) {
                room->setPlayerProperty(player, "spcanshi_ava", QString());
                player->tag.remove("SPCanshiForAI");
            } else {
                room->setPlayerProperty(player, "spcanshi_ava", QString());
                player->tag.remove("SPCanshiForAI");
                QList<ServerPlayer *> tos;
                foreach (ServerPlayer *p, room->getAlivePlayers()) {
                    if (p->hasFlag("spcanshi_extra")) {
                        room->setPlayerFlag(p, "-spcanshi_extra");
                        use.to.append(p);
                        tos << p;
                    }
                }
                if (tos.isEmpty()) return false;
                room->sortByActionOrder(tos);
                room->sortByActionOrder(use.to);
                data = QVariant::fromValue(use);
                LogMessage log;
                log.type = "#QiaoshuiAdd";
                log.from = player;
                log.to = tos;
                log.card_str = use.card->toString();
                log.arg = objectName();
                room->sendLog(log);
                room->broadcastSkillInvoke(objectName());
                room->notifySkillInvoked(player, objectName());
                foreach (ServerPlayer *p, tos) {
                    if (p->getMark("&kui") > 0)
                        p->loseAllMarks("&kui");
                }
            }
        } else {
            if (!use.to.first()->hasSkill(this) || use.from->getMark("&kui") <= 0) return false;
            use.to.first()->tag["SPCanshi"] = data;
            bool invoke = use.to.first()->askForSkillInvoke(this, QVariant::fromValue(use.from));
            use.to.first()->tag.remove("SPCanshi");
            if (!invoke) return false;
            room->broadcastSkillInvoke(objectName());
            use.to.removeOne(use.to.first());
            data = QVariant::fromValue(use);
            use.from->loseAllMarks("&kui");
        }
        return false;
    }
};

class SpCanshiMod : public TargetModSkill
{
public:
    SpCanshiMod() : TargetModSkill("#spcanshi-target")
    {
        frequency = NotFrequent;
        pattern = ".";
    }

    int getDistanceLimit(const Player *from, const Card *card, const Player *) const
    {
        if (card->hasFlag("spcanshi_distance") && from->hasSkill("spcanshi"))
            return 1000;
        else
            return 0;
    }
};

class Yuxu : public TriggerSkill
{
public:
    Yuxu() : TriggerSkill("yuxu")
    {
        events << PreCardUsed << CardFinished;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->getPhase() != Player::Play) return false;
        if (event == CardFinished) {
            if (!player->hasSkill(this)) return false;
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->isKindOf("SkillCard")) return false;
            if (use.card->hasFlag("yuxu_ji")) {
                room->setCardFlag(use.card, "-yuxu_ji");
                if (!player->askForSkillInvoke(this, data)) return false;
                room->broadcastSkillInvoke(objectName());
                player->drawCards(1, objectName());
            } else if (use.card->hasFlag("yuxu_ou")) {
                room->setCardFlag(use.card, "-yuxu_ou");
                if (player->isNude()) return false;
                room->sendCompulsoryTriggerLog(player, objectName(), true, true);
                room->askForDiscard(player, objectName(), 1, 1, false, true);
            }
        } else {
            const Card *card = NULL;
            if (event == PreCardUsed)
                card = data.value<CardUseStruct>().card;
            
            if (card == NULL || card->isKindOf("SkillCard")) return false;
            room->addPlayerMark(player, "yuxu_jiou-PlayClear");
            int n = player->getMark("yuxu_jiou-PlayClear") % 2;
            if (n == 0)
                room->setCardFlag(card, "yuxu_ou");
            else
                room->setCardFlag(card, "yuxu_ji");
        }
        return false;
    }
};

class Shijian : public TriggerSkill
{
public:
    Shijian() : TriggerSkill("shijian")
    {
        events << PreCardUsed << CardFinished;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->getPhase() != Player::Play) return false;
        if (event == CardFinished) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->isKindOf("SkillCard")) return false;
            if (use.card->hasFlag("shijian_second")) {
                room->setCardFlag(use.card, "-shijian_second");
                foreach (ServerPlayer *p, room->findPlayersBySkillName(objectName())) {
                    if (p->isAlive() && p->hasSkill(this) && p != player && !p->isNude()) {
                        if (room->askForCard(p, "..", "@shijian-discard:" + player->objectName(), QVariant::fromValue(player), objectName())) {
                            room->broadcastSkillInvoke(objectName());
                            room->acquireOneTurnSkills(player, QString(), "yuxu");
                        }
                    }
                }
            }
        } else {
            const Card *card = NULL;
            if (event == PreCardUsed)
                card = data.value<CardUseStruct>().card;
            
            if (card == NULL || card->isKindOf("SkillCard")) return false;
            room->addPlayerMark(player, "shijian-PlayClear");
            int n = player->getMark("shijian-PlayClear");
            if (n == 2)
                room->setCardFlag(card, "shijian_second");
        }
        return false;
    }
};

class Huqi : public MasochismSkill
{
public:
    Huqi() : MasochismSkill("huqi")
    {
        frequency = Compulsory;
    }

    void onDamaged(ServerPlayer *target, const DamageStruct &damage) const
    {
        if (target->hasFlag("CurrentPlayer")) return;
        Room *room = target->getRoom();
        room->sendCompulsoryTriggerLog(target, objectName(), true, true);
        JudgeStruct judge;
        judge.who = target;
        judge.reason = objectName();
        judge.pattern = ".|red";
        room->judge(judge);

        if (!judge.isGood()) return;
        if (!damage.from || damage.from->isDead()) return;
        Slash *slash = new Slash(Card::NoSuit, 0);
        slash->setSkillName("_huqi");
        slash->deleteLater();
        if (!target->canSlash(damage.from, slash, false)) return;
        room->useCard(CardUseStruct(slash, target, damage.from));
    }
};

class HuqiDistance : public DistanceSkill
{
public:
    HuqiDistance() : DistanceSkill("#huqi-distance")
    {
    }

    int getCorrect(const Player *from, const Player *) const
    {
        if (from->hasSkill("huqi"))
            return -1;
        return 0;
    }
};

ShoufuCard::ShoufuCard()
{
    target_fixed = true;
}

void ShoufuCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    source->drawCards(1, "shoufu");
    if (source->isKongcheng()) return;

    QList<ServerPlayer *> targets;
    foreach (ServerPlayer *p, room->getAlivePlayers()) {
        if (!p->getPile("sflu").isEmpty()) continue;
        targets << p;
    }
    if (targets.isEmpty()) return;

    if (!room->askForUseCard(source, "@@shoufu!", "@shoufu", Card::MethodNone)) {
        int id = source->getRandomHandCardId();
        targets.at(qrand() % targets.length())->addToPile("sflu", id);
    }
}

ShoufuPutCard::ShoufuPutCard()
{
    mute = true;
    will_throw = false;
    handling_method = Card::MethodNone;
    m_skillName = "shoufu";
}

bool ShoufuPutCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *) const
{
    return targets.isEmpty() && to_select->getPile("sflu").isEmpty();
}

void ShoufuPutCard::onUse(Room *, CardUseStruct &card_use) const
{
    card_use.to.first()->addToPile("sflu", this);
}

class ShoufuVS : public ViewAsSkill
{
public:
    ShoufuVS() : ViewAsSkill("shoufu")
    {
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_PLAY)
            return false;
        else if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE)
            return selected.isEmpty() && !to_select->isEquipped();
        return false;
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_PLAY) {
            if (!cards.isEmpty()) return NULL;
            return new ShoufuCard;
        } else if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
            if (cards.length() != 1) return NULL;
            ShoufuPutCard *c = new ShoufuPutCard;
            c->addSubcards(cards);
            return c;
        }
        return NULL;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("ShoufuCard");
    }

    bool isEnabledAtResponse(const Player *, const QString &pattern) const
    {
        return pattern == "@@shoufu!";
    }
};

class Shoufu : public TriggerSkill
{
public:
    Shoufu() : TriggerSkill("shoufu")
    {
        events << CardsMoveOneTime << DamageInflicted;
        view_as_skill = new ShoufuVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && !target->getPile("sflu").isEmpty();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == DamageInflicted) {
            player->clearOnePrivatePile("sflu");
        } else {
            if (player->getPhase() != Player::Discard) return false;
            int basic = player->tag["shoufu_basic"].toInt();
            int trick = player->tag["shoufu_trick"].toInt();
            int equip = player->tag["shoufu_equip"].toInt();
            DummyCard *dummy = new DummyCard;

            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if ((move.reason.m_reason & CardMoveReason::S_MASK_BASIC_REASON) == CardMoveReason::S_REASON_DISCARD) {
                foreach (int id, move.card_ids) {
                    const Card *card = Sanguosha->getCard(id);
                    if (card->isKindOf("BasicCard"))
                        basic++;
                    if (card->isKindOf("TrickCard"))
                        trick++;
                    if (card->isKindOf("EquipCard"))
                        equip++;
                }
                player->tag["shoufu_basic"] = basic >= 2 ? 0 : basic;
                player->tag["shoufu_trick"] = trick >= 2 ? 0 : trick;
                player->tag["shoufu_equip"] = equip >= 2 ? 0 : equip;
            }
            foreach (int id, player->getPile("sflu")) {
                const Card *card = Sanguosha->getCard(id);
                if ((card->isKindOf("BasicCard") && basic >= 2) || (card->isKindOf("TrickCard") && trick >= 2) ||
                        (card->isKindOf("EquipCard") && equip >= 2))
                    dummy->addSubcard(card);
            }
            if (dummy->subcardsLength() > 0) {
                CardMoveReason reason(CardMoveReason::S_REASON_NATURAL_ENTER, player->objectName(), "shoufu", QString());
                room->throwCard(dummy, reason, NULL);
            }
            delete dummy;
        }
        return false;
    }
};

class ShoufuLimit : public CardLimitSkill
{
public:
    ShoufuLimit() : CardLimitSkill("#shoufu-limit")
    {
    }

    bool hasShoufuPlayer(const Player *target) const
    {
        foreach (const Player *p, target->getAliveSiblings()) {
            if (p->hasSkill("shoufu"))
                return true;
        }
        return false;
    }

    QString limitList(const Player *) const
    {
        return "use,response";
    }

    QString limitPattern(const Player *target) const
    {
        if (!target->getPile("sflu").isEmpty() && hasShoufuPlayer(target)) {
            QStringList patterns;
            foreach (int id, target->getPile("sflu")) {
                const Card *card = Sanguosha->getCard(id);
                if (card->isKindOf("BasicCard") && !patterns.contains("BasicCard"))
                    patterns << "BasicCard";
                else if (card->isKindOf("TrickCard") && !patterns.contains("TrickCard"))
                    patterns << "TrickCard";
                else if (card->isKindOf("EquipCard") && !patterns.contains("EquipCard"))
                    patterns << "EquipCard";
            }
            return patterns.join(",");
        }
		return QString();
    }
};

GuanxuCard::GuanxuCard()
{
}

bool GuanxuCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && to_select != Self && !to_select->isKongcheng();
}

void GuanxuCard::onEffect(CardEffectStruct &effect) const
{
    if (effect.to->isKongcheng()) return;
    Room *room = effect.from->getRoom();
    QList<int> drawpile = room->getNCards(5, false), hands = effect.to->handCards(), _drawpile;
    room->returnToTopDrawPile(drawpile);

    foreach (int id, drawpile) //����˳��
        _drawpile.prepend(id);

    LogMessage log;
    log.type = "$ViewAllCards";
    log.from = effect.from;
    log.to << effect.to;
    log.card_str = IntList2StringList(hands).join("+");
    room->sendLog(log, effect.from);

    room->notifyMoveToPile(effect.from, hands, "guanxuhand", Player::PlaceHand, true);
    room->notifyMoveToPile(effect.from, _drawpile, "guanxudrawpile", Player::DrawPile, true);

    const Card *card = room->askForUseCard(effect.from, "@@guanxu1", "@guanxu1", 1, Card::MethodNone);

    room->notifyMoveToPile(effect.from, hands, "guanxuhand", Player::PlaceHand, false);
    room->notifyMoveToPile(effect.from, _drawpile, "guanxudrawpile", Player::DrawPile, false);

    if (!card || effect.to->isDead()) return;
    int hand_id = -1, drawpile_id = -1;
    foreach (int id, card->getSubcards()) {
        if (hands.contains(id))
            hand_id = id;
        else if (drawpile.contains(id))
            drawpile_id = id;
    }
    if (drawpile_id < 0 || hand_id < 0) return;

    int n = 1;
    foreach (int id, drawpile) {
        if (id == drawpile_id) break;
        n++;
    }

    room->obtainCard(effect.to, drawpile_id, false);
    room->moveCardsInToDrawpile(effect.to, hand_id, "guanxu", n);

    if (effect.from->isDead() || effect.to->isDead() || effect.to->getHandcardNum() < 3) return;

    QList<int> spade, club, heart, diamond, all;
    foreach (const Card *c, effect.to->getCards("h")) {
        if (c->getSuit() == Card::Spade)
            spade << c->getEffectiveId();
        if (c->getSuit() == Card::Club)
            club << c->getEffectiveId();
        if (c->getSuit() == Card::Heart)
            heart << c->getEffectiveId();
        if (c->getSuit() == Card::Diamond)
            diamond << c->getEffectiveId();
    }
    if (spade.length() >= 3)
        all += spade;
    if (club.length() >= 3)
        all += club;
    if (heart.length() >= 3)
        all += heart;
    if (diamond.length() >= 3)
        all += diamond;
    if (all.length() < 3) return;

    if (all.length() == 3) {
        DummyCard discard(all);
        room->throwCard(&discard, effect.to, effect.from);
        return;
    }

    room->notifyMoveToPile(effect.from, all, "guanxu", Player::PlaceHand, true);
    const Card *card2 = room->askForUseCard(effect.from, "@@guanxu2", "@guanxu2", 2, Card::MethodDiscard);
    room->notifyMoveToPile(effect.from, all, "guanxu", Player::PlaceHand, false);
    if (card2)
        room->throwCard(card2, effect.to, effect.from);
    else {
        int id = all.at(qrand() % all.length());
        Card::Suit suit = Sanguosha->getCard(id)->getSuit();
        QList<int> _discard;
        foreach (int id, all) {
            if (Sanguosha->getCard(id)->getSuit() != suit) continue;
            _discard << id;
            if (_discard.length() >= 3) break;
        }
        DummyCard discard(_discard);
        room->throwCard(&discard, effect.to, effect.from);
    }
}

GuanxuChooseCard::GuanxuChooseCard()
{
    target_fixed = true;
    will_throw = false;
    mute = true;
    handling_method = Card::MethodNone;
    m_skillName = "guanxu";
}

void GuanxuChooseCard::onUse(Room *, CardUseStruct &) const
{
}

GuanxuDiscardCard::GuanxuDiscardCard()
{
    target_fixed = true;
    will_throw = false;
    mute = true;
    handling_method = Card::MethodNone;
    m_skillName = "guanxu";
}

void GuanxuDiscardCard::onUse(Room *, CardUseStruct &) const
{
}

class Guanxu : public ViewAsSkill
{
public:
    Guanxu() : ViewAsSkill("guanxu")
    {
        expand_pile = "#guanxu,#guanxuhand,#guanxudrawpile";
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        if (Sanguosha->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_PLAY) {
            return false;
        } else {
            QString pattern = Sanguosha->currentRoomState()->getCurrentCardUsePattern();
            if (pattern == "@@guanxu1") {
                if (selected.length() >= 2) return false;
                if (selected.isEmpty())
                    return Self->getPile("#guanxuhand").contains(to_select->getEffectiveId()) ||
                            Self->getPile("#guanxudrawpile").contains(to_select->getEffectiveId());
                else {
                    if (Self->getPile("#guanxuhand").contains(selected.first()->getEffectiveId()))
                        return Self->getPile("#guanxudrawpile").contains(to_select->getEffectiveId());
                    else
                        return Self->getPile("#guanxuhand").contains(to_select->getEffectiveId());
                }
            } else if (pattern == "@@guanxu2")
                return selected.length() < 3 && Self->getPile("#guanxu").contains(to_select->getEffectiveId());
        }
        return false;
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (Sanguosha->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_PLAY) {
            if (!cards.isEmpty()) return NULL;
            return new GuanxuCard;
        } else {
            QString pattern = Sanguosha->currentRoomState()->getCurrentCardUsePattern();
            if (pattern == "@@guanxu1") {
                if (cards.length() != 2) return NULL;
                GuanxuChooseCard *card = new GuanxuChooseCard;
                card->addSubcards(cards);
                return card;
            } else {
                if (cards.length() != 3) return NULL;
                GuanxuDiscardCard *card = new GuanxuDiscardCard;
                card->addSubcards(cards);
                return card;
            }
        }
        return NULL;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("GuanxuCard");
    }

    bool isEnabledAtResponse(const Player *, const QString &pattern) const
    {
        return pattern.startsWith("@@guanxu");
    }
};

class Yashi : public MasochismSkill
{
public:
    Yashi() : MasochismSkill("yashi")
    {
    }

    void onDamaged(ServerPlayer *player, const DamageStruct &damage) const
    {
        Room *room = player->getRoom();
        QStringList choices;
        if (damage.from && damage.from->isAlive())
            choices << "wuxiao=" + damage.from->objectName();
        GuanxuCard *card = new GuanxuCard;
        card->setSkillName("guanxu");
        card->deleteLater();
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->isKongcheng()|| player->isProhibited(p, card)) continue;
            choices << "guanxu";
            break;
        }

        if (choices.isEmpty() ||!player->askForSkillInvoke(this)) return;
        room->broadcastSkillInvoke(objectName());
        QString choice = room->askForChoice(player, objectName(), choices.join("+"), QVariant::fromValue(damage));
        if (choice.startsWith("wuxiao")) {
            room->addPlayerMark(damage.from, "&yashi");

            foreach(ServerPlayer *p, room->getAllPlayers())
                room->filterCards(p, p->getCards("he"), true);

            JsonArray args;
            args << QSanProtocol::S_GAME_EVENT_UPDATE_SKILL;
            room->doBroadcastNotify(QSanProtocol::S_COMMAND_LOG_EVENT, args);
        } else {
            QList<ServerPlayer *> targets;
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (p->isKongcheng() || player->isProhibited(p, card)) continue;
                targets << p;
            }
            if (targets.isEmpty()) return;
            ServerPlayer *target = room->askForPlayerChosen(player, targets, objectName(), "@yashi-guanxu");
            room->useCard(CardUseStruct(card, player, target), true);
        }
    }
};

class YashiClear : public PhaseChangeSkill
{
public:
    YashiClear() : PhaseChangeSkill("#yashi")
    {
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive() && target->getPhase() == Player::RoundStart && target->getMark("&yashi") > 0;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        player->getRoom()->setPlayerMark(player, "&yashi", 0);

        foreach(ServerPlayer *p, room->getAllPlayers())
            room->filterCards(p, p->getCards("he"), false);

        JsonArray args;
        args << QSanProtocol::S_GAME_EVENT_UPDATE_SKILL;
        room->doBroadcastNotify(QSanProtocol::S_COMMAND_LOG_EVENT, args);
        return false;
    }
};

class YashiInvalidity : public InvaliditySkill
{
public:
    YashiInvalidity() : InvaliditySkill("#yashi-invalidity")
    {
    }

    bool isSkillValid(const Player *player, const Skill *skill) const
    {
        return player->getMark("&yashi") == 0 || skill->getFrequency(player) == Skill::Compulsory ||
                skill->getFrequency(player) == Skill::Wake || skill->isAttachedLordSkill() || !skill->isVisible();
    }
};

NewZhoufuCard::NewZhoufuCard()
{
    will_throw = false;
    handling_method = Card::MethodNone;
}

bool NewZhoufuCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && to_select != Self && to_select->getPile("incantation").isEmpty();
}

void NewZhoufuCard::use(Room *, ServerPlayer *, QList<ServerPlayer *> &targets) const
{
    targets.first()->addToPile("incantation", this);
}

TenyearZhoufuCard::TenyearZhoufuCard() : NewZhoufuCard()
{
    will_throw = false;
    handling_method = Card::MethodNone;
}

class NewZhoufuVS : public OneCardViewAsSkill
{
public:
    NewZhoufuVS(const QString &zhoufu) : OneCardViewAsSkill(zhoufu), zhoufu(zhoufu)
    {
        filter_pattern = ".|.|.|hand";
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        if (zhoufu == "newzhoufu")
            return !player->hasUsed("NewZhoufuCard");
        else if (zhoufu == "tenyearzhoufu")
            return !player->hasUsed("TenyearZhoufuCard");
        return false;
    }

    const Card *viewAs(const Card *originalcard) const
    {
        if (zhoufu == "newzhoufu") {
            NewZhoufuCard *card = new NewZhoufuCard;
            card->addSubcard(originalcard);
            return card;
        } else if (zhoufu == "tenyearzhoufu") {
            TenyearZhoufuCard *card = new TenyearZhoufuCard;
            card->addSubcard(originalcard);
            return card;
        }
        return NULL;
    }
private:
    QString zhoufu;
};

class NewZhoufu : public TriggerSkill
{
public:
    NewZhoufu(const QString &zhoufu) : TriggerSkill(zhoufu), zhoufu(zhoufu)
    {
        events << StartJudge << EventPhaseChanging;
        view_as_skill = new NewZhoufuVS(zhoufu);
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == StartJudge) {
            if (player->getPile("incantation").isEmpty()) return false;
            int card_id = player->getPile("incantation").first();

            JudgeStruct *judge = data.value<JudgeStruct *>();
            judge->card = Sanguosha->getCard(card_id);

            LogMessage log;
            log.type = "$ZhoufuJudge";
            log.from = player;
            log.arg = objectName();
            log.card_str = QString::number(judge->card->getEffectiveId());
            room->sendLog(log);

            room->moveCardTo(judge->card, NULL, judge->who, Player::PlaceJudge,
                CardMoveReason(CardMoveReason::S_REASON_JUDGE,
                judge->who->objectName(),
                QString(), QString(), judge->reason), true);
            judge->updateResult();
            room->setTag("SkipGameRule", true);
        } else {
            if (zhoufu != "newzhoufu") return false;
            PhaseChangeStruct change = data.value<PhaseChangeStruct>();
            if (change.to == Player::NotActive) {
                foreach (ServerPlayer *zhangbao, room->getAllPlayers()) {
                    if (zhangbao->isDead() || !zhangbao->hasSkill(this)) continue;
                    bool send = true;
                    foreach (ServerPlayer *p, room->getAllPlayers()) {
                        if (p->isDead() || p->getMark("newzhoufu_lost-Clear") <= 0) continue;
                        if (send) {
                            send = false;
                            room->sendCompulsoryTriggerLog(zhangbao, objectName(), true, true);
                        }
                        room->loseHp(HpLostStruct(p, 1, objectName(), zhangbao));
                    }
                }
            }
        }
        return false;
    }
private:
    QString zhoufu;
};

class NewZhoufuRecord : public TriggerSkill
{
public:
    NewZhoufuRecord() : TriggerSkill("#newzhoufu-record")
    {
        events << CardsMoveOneTime;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (move.from && move.from == player && move.from_places.contains(Player::PlaceSpecial)
                && move.from_pile_names.contains("incantation")) {
            room->addPlayerMark(player, "newzhoufu_lost-Clear");
        }
        return false;
    }
};

class NewYingbing : public TriggerSkill
{
public:
    NewYingbing() : TriggerSkill("newyingbing")
    {
        events << CardUsed << CardResponded;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->getPile("incantation").length() > 0;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        const Card *card = NULL;
        if (event == CardUsed)
            card = data.value<CardUseStruct>().card;
        else {
            CardResponseStruct res = data.value<CardResponseStruct>();
            if (!res.m_isUse) return false;
            card = res.m_card;
        }

        if (card == NULL || card->isKindOf("SkillCard")) return false;

        foreach (ServerPlayer *zhangbao, room->getAllPlayers()) {
            if (zhangbao->isDead() || !zhangbao->hasSkill(this) || player->getPile("incantation").isEmpty()) continue;

            foreach (int id, player->getPile("incantation")) {
                const Card *c = Sanguosha->getCard(id);
                if (c->getSuit() != card->getSuit()) continue;
                room->sendCompulsoryTriggerLog(zhangbao, objectName(), true, true);
                zhangbao->drawCards(1, objectName());

                int num = zhangbao->tag["newyingbing" + QString::number(id)].toInt();
                zhangbao->tag["newyingbing" + QString::number(id)] = ++num;

                if (zhangbao->tag["newyingbing" + QString::number(id)].toInt() > 1) {
                    zhangbao->tag.remove("newyingbing" + QString::number(id));
                    CardMoveReason reason(CardMoveReason::S_REASON_REMOVE_FROM_PILE, QString(), objectName(), QString());
                    room->throwCard(Sanguosha->getCard(id), reason, NULL);
                }
            }
        }
        return false;
    }
};

JianjieCard::JianjieCard()
{
    mute = true;
}

bool JianjieCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *) const
{
    if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_PLAY) {
        if (targets.isEmpty())
            return to_select->getMark("&dragon_signet") > 0 || to_select->getMark("&phoenix_signet") > 0;
        else if (targets.length() == 1)
            return true;
        else
            return false;
    }
    return targets.length() < 2;
}

bool JianjieCard::targetsFeasible(const QList<const Player *> &targets, const Player *) const
{
    return targets.length() == 2;
}

void JianjieCard::onUse(Room *room, CardUseStruct &card_use) const
{
    CardUseStruct use = card_use;
    QVariant data = QVariant::fromValue(use);
    RoomThread *thread = room->getThread();

    thread->trigger(PreCardUsed, room, card_use.from, data);
    use = data.value<CardUseStruct>();

    room->broadcastSkillInvoke("jianjie");

    LogMessage log;
    log.from = card_use.from;
    log.to << card_use.to;
    log.type = "#UseCard";
    log.card_str = toString();
    room->sendLog(log);

    thread->trigger(CardUsed, room, card_use.from, data);
    use = data.value<CardUseStruct>();
    thread->trigger(CardFinished, room, card_use.from, data);
}

void JianjieCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const
{
    if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_PLAY) {
        QStringList choices;
        if (targets.first()->getMark("&dragon_signet") > 0)
            choices << "dragon";
        if (targets.first()->getMark("&phoenix_signet") > 0)
            choices << "phoenix";
        if (choices.isEmpty()) return;
        QString choice = room->askForChoice(source, "jianjie", choices.join("+"), QVariant::fromValue(targets.first()));
        QString mark = "&" + choice + "_signet";
        int n = targets.first()->getMark(mark);
        if (n > 0) {
            targets.first()->loseAllMarks(mark);
            targets.last()->gainMark(mark, n);
            return;
        }
    }
    targets.first()->gainMark("&dragon_signet");
    targets.last()->gainMark("&phoenix_signet");
}

class JianjieVS : public ZeroCardViewAsSkill
{
public:
    JianjieVS() : ZeroCardViewAsSkill("jianjie")
    {
        response_pattern = "@@jianjie!";
    }

    const Card *viewAs() const
    {
        return new JianjieCard;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("JianjieCard") && player->getMark("jianjie_Round-Keep") > 1;
    }
};

class Jianjie : public TriggerSkill
{
public:
    Jianjie() : TriggerSkill("jianjie")
    {
        events << EventPhaseStart << Death << MarkChanged << TurnStart;
        view_as_skill = new JianjieVS;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == TurnStart) {
            if (!player->faceUp()) return false;
            if (player->getMark("jianjie_Round-Keep") >= 2) return false;
            room->addPlayerMark(player, "jianjie_Round-Keep");
        } else if (event == EventPhaseStart) {
            if (player->isDead()) return false;
            if (player->getPhase() != Player::Start || player->getMark("jianjie-Keep") > 0) return false;
            room->addPlayerMark(player, "jianjie-Keep");
            if (!player->hasSkill(this)) return false;
            if (room->askForUseCard(player, "@@jianjie!", "@jianjie")) return false;
            room->sendCompulsoryTriggerLog(player, objectName(), true, true);
            ServerPlayer *first = room->getAlivePlayers().at(qrand() % room->getAlivePlayers().length());
            ServerPlayer *second = room->getOtherPlayers(first).at(qrand() % room->getOtherPlayers(first).length());
            room->doAnimate(1, player->objectName(), first->objectName());
            room->doAnimate(1, player->objectName(), second->objectName());
            first->gainMark("&dragon_signet");
            second->gainMark("&phoenix_signet");
        } else if (event == Death) {
            if (!player->hasSkill(this)) return false;
            DeathStruct death = data.value<DeathStruct>();
            int dragon = death.who->getMark("&dragon_signet");
            int phoenix = death.who->getMark("&phoenix_signet");
            if (dragon > 0) {
                ServerPlayer *to = room->askForPlayerChosen(player, room->getAlivePlayers(), "jianjie_dragon", "@jianjie-dragon", true, true);
                if (!to) return false;
                room->broadcastSkillInvoke(objectName());
                death.who->loseAllMarks("&dragon_signet");
                to->gainMark("&dragon_signet", dragon);
            }
            if (phoenix > 0) {
                ServerPlayer *to = room->askForPlayerChosen(player, room->getAlivePlayers(), "jianjie_phoenix", "@jianjie-phoenix", true, true);
                if (!to) return false;
                room->broadcastSkillInvoke(objectName());
                death.who->loseAllMarks("&phoenix_signet");
                to->gainMark("&phoenix_signet", phoenix);
            }
        } else {
            MarkStruct mark = data.value<MarkStruct>();
            int dragon = player->getMark("&dragon_signet");
            int phoenix = player->getMark("&phoenix_signet");
            if (mark.name == "&dragon_signet") {
                if (dragon > 0 && phoenix > 0)
                    room->handleAcquireDetachSkills(player, "jianjiehuoji|jianjieyeyan", false, false);
                else if (dragon > 0)
                    room->handleAcquireDetachSkills(player, "jianjiehuoji", false, false);
                if (dragon <= 0)
                    room->handleAcquireDetachSkills(player, "-jianjiehuoji|-jianjieyeyan", true, false);
            } else if (mark.name == "&phoenix_signet") {
                if (dragon > 0 && phoenix > 0)
                    room->handleAcquireDetachSkills(player, "jianjielianhuan|jianjieyeyan", false, false);
                else if (phoenix > 0)
                    room->handleAcquireDetachSkills(player, "jianjielianhuan", false, false);
                if (phoenix <= 0)
                    room->handleAcquireDetachSkills(player, "-jianjielianhuan|-jianjieyeyan", true, false);
            }
        }
        return false;
    }
};

JianjieHuojiCard::JianjieHuojiCard()
{
    will_throw = false;
    handling_method = Card::MethodUse;
}

bool JianjieHuojiCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    int id = getSubcards().first();
    const Card *card = Sanguosha->getCard(id);
    FireAttack *fire_attack = new FireAttack(card->getSuit(), card->getNumber());
    fire_attack->addSubcard(card);
    fire_attack->setSkillName("jianjiehuoji");
    fire_attack->deleteLater();
    if (Self->isLocked(fire_attack)) return false;
    return fire_attack->targetFilter(targets, to_select, Self);
}

void JianjieHuojiCard::onUse(Room *room, CardUseStruct &card_use) const
{
    int id = getSubcards().first();
    const Card *card = Sanguosha->getCard(id);
    FireAttack *fire_attack = new FireAttack(card->getSuit(), card->getNumber());
    fire_attack->addSubcard(card);
    fire_attack->setSkillName("jianjiehuoji");
    fire_attack->deleteLater();
    room->useCard(CardUseStruct(fire_attack, card_use.from, card_use.to));
}

class JianjieHuoji : public OneCardViewAsSkill
{
public:
    JianjieHuoji() : OneCardViewAsSkill("jianjiehuoji")
    {
        filter_pattern = ".|red";
        response_or_use = true;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        FireAttack *fire_attack = new FireAttack(Card::NoSuit, 0);
        fire_attack->setSkillName("jianjiehuoji");
        fire_attack->deleteLater();
        return player->usedTimes("JianjieHuojiCard") < 3 && !player->isLocked(fire_attack);
    }

    const Card *viewAs(const Card *originalcard) const
    {
        JianjieHuojiCard *card = new JianjieHuojiCard;
        card->addSubcard(originalcard->getId());
        return card;
    }
};

JianjieLianhuanCard::JianjieLianhuanCard()
{
    will_throw = false;
    handling_method = Card::MethodUse;
    can_recast = true;
}

bool JianjieLianhuanCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    int id = getSubcards().first();
    const Card *card = Sanguosha->getCard(id);
    IronChain *iron_chain = new IronChain(card->getSuit(), card->getNumber());
    iron_chain->addSubcard(card);
    iron_chain->setSkillName("jianjielianhuan");
    iron_chain->deleteLater();
    if (Self->isLocked(iron_chain)) return false;
    return iron_chain->targetFilter(targets, to_select, Self);
}

bool JianjieLianhuanCard::targetsFeasible(const QList<const Player *> &targets, const Player *Self) const
{
    int id = getSubcards().first();
    const Card *card = Sanguosha->getCard(id);
    IronChain *iron_chain = new IronChain(card->getSuit(), card->getNumber());
    iron_chain->addSubcard(card);
    iron_chain->setSkillName("jianjielianhuan");
    iron_chain->deleteLater();
    return iron_chain->targetsFeasible(targets, Self);
}

void JianjieLianhuanCard::onUse(Room *room, CardUseStruct &card_use) const
{
    int id = getSubcards().first();
    const Card *card = Sanguosha->getCard(id);
    IronChain *iron_chain = new IronChain(card->getSuit(), card->getNumber());
    iron_chain->addSubcard(card);
    iron_chain->setSkillName("jianjielianhuan");
    iron_chain->deleteLater();

    if (card_use.to.isEmpty()) {
        CardMoveReason reason(CardMoveReason::S_REASON_RECAST, card_use.from->objectName());
        reason.m_skillName = this->getSkillName();
        QList<int> ids = getSubcards();
        QList<CardsMoveStruct> moves;
        foreach (int id, ids) {
            CardsMoveStruct move(id, NULL, Player::DiscardPile, reason);
            moves << move;
        }
        room->moveCardsAtomic(moves, true);
        card_use.from->broadcastSkillInvoke("@recast");

        LogMessage log;
        log.type = "#UseCard_Recast";
        log.from = card_use.from;
        log.card_str = iron_chain->toString();
        room->sendLog(log);

        card_use.from->drawCards(1, "recast");
        return;
    }
    room->useCard(CardUseStruct(iron_chain, card_use.from, card_use.to));
}

class JianjieLianhuan : public OneCardViewAsSkill
{
public:
    JianjieLianhuan() : OneCardViewAsSkill("jianjielianhuan")
    {
        filter_pattern = ".|club";
        response_or_use = true;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        IronChain *iron_chain = new IronChain(Card::NoSuit, 0);
        iron_chain->setSkillName("jianjielianhuan");
        iron_chain->deleteLater();
        return player->usedTimes("JianjieLianhuanCard") < 3 && !player->isLocked(iron_chain) &&
                !player->isCardLimited(iron_chain, Card::MethodRecast);
    }

    const Card *viewAs(const Card *originalcard) const
    {
        JianjieLianhuanCard *card = new JianjieLianhuanCard;
        card->addSubcard(originalcard->getId());
        return card;
    }
};

void JianjieYeyanCard::damage(ServerPlayer *shenzhouyu, ServerPlayer *target, int point) const
{
    shenzhouyu->getRoom()->damage(DamageStruct("jianjieyeyan", shenzhouyu, target, point, DamageStruct::Fire));
}

GreatJianjieYeyanCard::GreatJianjieYeyanCard()
{
    mute = true;
    m_skillName = "jianjieyeyan";
}

bool GreatJianjieYeyanCard::targetFilter(const QList<const Player *> &, const Player *, const Player *) const
{
    Q_ASSERT(false);
    return false;
}

bool GreatJianjieYeyanCard::targetsFeasible(const QList<const Player *> &targets, const Player *) const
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

bool GreatJianjieYeyanCard::targetFilter(const QList<const Player *> &targets, const Player *to_select,
    const Player *, int &maxVotes) const
{
    int i = 0;
    foreach(const Player *player, targets)
        if (player == to_select) i++;
    maxVotes = qMax(3 - targets.size(), 0) + i;
    return maxVotes > 0;
}

void GreatJianjieYeyanCard::onUse(Room *room, CardUseStruct &card_use) const
{
    QList<ServerPlayer *> targets;
	foreach(ServerPlayer *sp, card_use.to){
		sp->addMark("jianjieyeyan_damage");
		if(!targets.contains(sp))
			targets << sp;
	}
	card_use.to = targets;
    JianjieYeyanCard::onUse(room, card_use);
}

void GreatJianjieYeyanCard::use(Room *room, ServerPlayer *shenzhouyu, QList<ServerPlayer *> &targets) const
{
    room->broadcastSkillInvoke("jianjieyeyan");
	shenzhouyu->loseAllMarks("&dragon_signet");
	shenzhouyu->loseAllMarks("&phoenix_signet");
	room->doSuperLightbox("simahui", "jianjieyeyan");
	room->loseHp(HpLostStruct(shenzhouyu, 3, "jianjieyeyan", shenzhouyu));

	foreach(ServerPlayer *sp, targets){
		damage(shenzhouyu, sp, sp->getMark("jianjieyeyan_damage"));
		sp->setMark("jianjieyeyan_damage",0);
    }
}

SmallJianjieYeyanCard::SmallJianjieYeyanCard()
{
    mute = true;
    m_skillName = "jianjieyeyan";
}

bool SmallJianjieYeyanCard::targetsFeasible(const QList<const Player *> &targets, const Player *) const
{
    return !targets.isEmpty();
}

bool SmallJianjieYeyanCard::targetFilter(const QList<const Player *> &targets, const Player *, const Player *) const
{
    return targets.length() < 3;
}

void SmallJianjieYeyanCard::use(Room *room, ServerPlayer *shenzhouyu, QList<ServerPlayer *> &targets) const
{
    room->broadcastSkillInvoke("jianjieyeyan");
    shenzhouyu->loseAllMarks("&dragon_signet");
    shenzhouyu->loseAllMarks("&phoenix_signet");
    room->doSuperLightbox("simahui", "jianjieyeyan");
    JianjieYeyanCard::use(room, shenzhouyu, targets);
}

void SmallJianjieYeyanCard::onEffect(CardEffectStruct &effect) const
{
    damage(effect.from, effect.to, 1);
}

class JianjieYeyan : public ViewAsSkill
{
public:
    JianjieYeyan() : ViewAsSkill("jianjieyeyan")
    {
        frequency = Limited;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getMark("&dragon_signet") > 0 && player->getMark("&phoenix_signet") > 0;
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
            return new SmallJianjieYeyanCard;
        if (cards.length() != 4)
            return NULL;

        GreatJianjieYeyanCard *card = new GreatJianjieYeyanCard;
        card->addSubcards(cards);

        return card;
    }
};

class Chenghao : public TriggerSkill
{
public:
    Chenghao() : TriggerSkill("chenghao")
    {
        events << DamageInflicted;
        frequency = Frequent;
    }

    int getPriority(TriggerEvent event) const
    {
        return TriggerSkill::getPriority(event) + 1;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (damage.nature == DamageStruct::Normal) return false;
            if (player->isDead() || !player->isChained() || damage.chain) return false;
            if (p->isDead() || !p->hasSkill(this)) continue;
            if (!p->askForSkillInvoke(this)) continue;
            p->peiyin(this);

            QList<ServerPlayer *> _player;
            _player.append(p);
            int n = 0;
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (p->isChained())
                    n++;
            }
            if (n <= 0) return false;

            QList<int> ids = room->getNCards(n, false);
            CardsMoveStruct move(ids, NULL, p, Player::PlaceTable, Player::PlaceHand,
                CardMoveReason(CardMoveReason::S_REASON_PREVIEW, p->objectName(), objectName(), QString()));
            QList<CardsMoveStruct> moves;
            moves.append(move);
            room->notifyMoveCards(true, moves, false, _player);
            room->notifyMoveCards(false, moves, false, _player);

            QList<int> origin_ids = ids;
            while (room->askForYiji(p, ids, objectName(), true, false, true, -1, room->getAlivePlayers())) {
                CardsMoveStruct move(QList<int>(), p, NULL, Player::PlaceHand, Player::PlaceTable,
                    CardMoveReason(CardMoveReason::S_REASON_PREVIEW, p->objectName(), objectName(), QString()));
                foreach (int id, origin_ids) {
                    if (room->getCardPlace(id) != Player::DrawPile) {
                        move.card_ids << id;
                        ids.removeOne(id);
                    }
                }
                origin_ids = ids;
                QList<CardsMoveStruct> moves;
                moves.append(move);
                room->notifyMoveCards(true, moves, false, _player);
                room->notifyMoveCards(false, moves, false, _player);
                if (!p->isAlive())
                    break;
            }

            if (!ids.isEmpty()) {
                if (p->isAlive()) {
                    CardsMoveStruct move(ids, p, NULL, Player::PlaceHand, Player::PlaceTable,
                                         CardMoveReason(CardMoveReason::S_REASON_PREVIEW, p->objectName(), objectName(), QString()));
                    QList<CardsMoveStruct> moves;
                    moves.append(move);
                    room->notifyMoveCards(true, moves, false, _player);
                    room->notifyMoveCards(false, moves, false, _player);

                    DummyCard *dummy = new DummyCard(ids);
                    p->obtainCard(dummy, false);
                    delete dummy;
                } else {
                    DummyCard *dummy = new DummyCard(ids);
                    CardMoveReason reason(CardMoveReason::S_REASON_NATURAL_ENTER, p->objectName(), objectName(), QString());
                    room->throwCard(dummy, reason, NULL);
                    delete dummy;
                }

            }
        }
        return false;
    }
};

class Yinshi : public TriggerSkill
{
public:
    Yinshi() : TriggerSkill("yinshi")
    {
        events << DamageInflicted;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (damage.nature != DamageStruct::Normal || (damage.card && damage.card->isKindOf("TrickCard"))) {
            if (player->getMark("&dragon_signet") > 0 || player->getMark("&phoenix_signet") > 0 || player->getEquip(1)) return false;
            LogMessage log;
            log.type = "#YinshiPrevent";
            log.from = player;
            log.arg = objectName();
            log.arg2 = QString::number(damage.damage);
            room->sendLog(log);
            room->notifySkillInvoked(player, objectName());
            room->broadcastSkillInvoke(objectName());
            return true;
        }
        return false;
    }
};

class OlYuhua :public TriggerSkill
{
public:
    OlYuhua() : TriggerSkill("olyuhua")
    {
        events << EventPhaseProceeding;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (player->getPhase() != Player::Discard)
            return false;
		QList<int> not_basics;
        foreach (int id, player->handCards()) {
            if (!Sanguosha->getCard(id)->isKindOf("BasicCard"))
                not_basics << id;
        }
        room->sendCompulsoryTriggerLog(player, "olyuhua", true, true);
        if (not_basics.isEmpty()) return false;
        room->ignoreCards(player,not_basics);
        return false;
    }
};

class OlQirang : public TriggerSkill
{
public:
    OlQirang() : TriggerSkill("olqirang")
    {
        events << CardsMoveOneTime;
        frequency = Frequent;
    }

    bool trigger(TriggerEvent , Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (!move.to)
            return false;
        if (move.to->objectName() != player->objectName())
            return false;
        if (move.to_place != Player::PlaceEquip)
            return false;
        if (!player->askForSkillInvoke("olqirang", data))
            return false;

        room->broadcastSkillInvoke("olqirang");

        QList<int> drawPile = room->getDrawPile();
        QList<int> trickIDs;
        foreach(int id, drawPile)
        {
            if (Sanguosha->getCard(id)->isKindOf("TrickCard"))
                trickIDs.append(id);
        }

        if (trickIDs.isEmpty()) {
            LogMessage msg;
            msg.type = "#olqirang-failed";
            room->sendLog(msg);
            return false;
        }

        /*room->fillAG(trickIDs, player);
        int trick_id = room->askForAG(player, trickIDs, true, "olqirang");
        room->clearAG(player);*/
        int trick_id = trickIDs.at(qrand() % trickIDs.length());
        if (trick_id != -1)
            room->obtainCard(player, trick_id, true);

        return false;
    }
};

YinbingCard::YinbingCard()
{
    will_throw = false;
    target_fixed = true;
    handling_method = Card::MethodNone;
}

void YinbingCard::use(Room *, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    source->addToPile("yinbing", this);
}

class YinbingViewAsSkill : public ViewAsSkill
{
public:
    YinbingViewAsSkill() : ViewAsSkill("yinbing")
    {
        response_pattern = "@@yinbing";
    }

    bool viewFilter(const QList<const Card *> &, const Card *to_select) const
    {
        return to_select->getTypeId() != Card::TypeBasic;
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (cards.length() == 0) return NULL;

        Card *acard = new YinbingCard;
        acard->addSubcards(cards);
        acard->setSkillName(objectName());
        return acard;
    }
};

class Yinbing : public TriggerSkill
{
public:
    Yinbing() : TriggerSkill("yinbing")
    {
        events << EventPhaseStart << Damaged;
        view_as_skill = new YinbingViewAsSkill;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == EventPhaseStart && player->getPhase() == Player::Finish && !player->isNude()) {
            room->askForUseCard(player, "@@yinbing", "@yinbing", -1, Card::MethodNone);
        } else if (triggerEvent == Damaged && !player->getPile("yinbing").isEmpty()) {
            DamageStruct damage = data.value<DamageStruct>();
            if (damage.card && (damage.card->isKindOf("Slash") || damage.card->isKindOf("Duel"))) {
                room->sendCompulsoryTriggerLog(player, objectName());

                QList<int> ids = player->getPile("yinbing");
                room->fillAG(ids, player);
                int id = room->askForAG(player, ids, false, objectName());
                room->clearAG(player);
                room->throwCard(id, NULL);
            }
        }

        return false;
    }
};

class Juedi : public PhaseChangeSkill
{
public:
    Juedi() : PhaseChangeSkill("juedi")
    {
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return PhaseChangeSkill::triggerable(target) && target->getPhase() == Player::Start
            && !target->getPile("yinbing").isEmpty();
    }

    bool onPhaseChange(ServerPlayer *target, Room *room) const
    {
        if (!room->askForSkillInvoke(target, objectName())) return false;
        room->broadcastSkillInvoke(objectName());

        QList<ServerPlayer *> playerlist;
        foreach (ServerPlayer *p, room->getOtherPlayers(target)) {
            if (p->getHp() <= target->getHp())
                playerlist << p;
        }
        ServerPlayer *to_give = NULL;
        if (!playerlist.isEmpty())
            to_give = room->askForPlayerChosen(target, playerlist, objectName(), "@juedi", true);
        if (to_give) {
            room->recover(to_give, RecoverStruct("juedi", target));
            DummyCard *dummy = new DummyCard(target->getPile("yinbing"));
            room->obtainCard(to_give, dummy);
            delete dummy;
        } else {
            int len = target->getPile("yinbing").length();
            target->clearOnePrivatePile("yinbing");
            if (target->isAlive())
                room->drawCards(target, len, objectName());
        }
        return false;
    }
};

class SpZhenwei : public TriggerSkill
{
public:
    SpZhenwei() : TriggerSkill("spzhenwei")
    {
        events << TargetConfirming << EventPhaseChanging;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == EventPhaseChanging) {
            PhaseChangeStruct change = data.value<PhaseChangeStruct>();
            if (change.to == Player::NotActive) {
                foreach (ServerPlayer *p, room->getAllPlayers()) {
                    if (!p->getPile("zhenweipile").isEmpty()) {
                        DummyCard *dummy = new DummyCard(p->getPile("zhenweipile"));
                        room->obtainCard(p, dummy);
                        delete dummy;
                    }
                }
            }
            return false;
        } else {
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card == NULL || use.to.length() != 1 || !(use.card->isKindOf("Slash") || (use.card->getTypeId() == Card::TypeTrick && use.card->isBlack())))
                return false;
            ServerPlayer *wp = room->findPlayerBySkillName(objectName());
            if (wp == NULL || wp->getHp() <= player->getHp())
                return false;
            if (!room->askForCard(wp, "..", QString("@sp_zhenwei:%1").arg(player->objectName()), data, objectName()))
                return false;
            room->broadcastSkillInvoke(objectName());
            QString choice = room->askForChoice(wp, objectName(), "draw+null", data);
            if (choice == "draw") {
                room->drawCards(wp, 1, objectName());

                if (use.card->isKindOf("Slash")) {
                    if (!use.from->canSlash(wp, use.card, false))
                        return false;
                }

                if (!use.card->isKindOf("DelayedTrick")) {
                    if (use.from->isProhibited(wp, use.card))
                        return false;

                    if (use.card->isKindOf("Collateral")) {
                        QList<ServerPlayer *> targets;
                        foreach (ServerPlayer *p, room->getOtherPlayers(wp)) {
                            if (wp->canSlash(p))
                                targets << p;
                        }

                        if (targets.isEmpty())
                            return false;

                        use.to.first()->tag.remove("collateralVictim");
                        ServerPlayer *target = room->askForPlayerChosen(use.from, targets, objectName(), QString("@dummy-slash2:%1").arg(wp->objectName()));
                        wp->tag["collateralVictim"] = QVariant::fromValue(target);

                        LogMessage log;
                        log.type = "#CollateralSlash";
                        log.from = use.from;
                        log.to << target;
                        room->sendLog(log);
                        room->doAnimate(1, wp->objectName(), target->objectName());
                    }
                    use.to = QList<ServerPlayer *>();
                    use.to << wp;
                    data = QVariant::fromValue(use);
                } else {
                    if (use.from->isProhibited(wp, use.card) || wp->containsTrick(use.card->objectName()))
                        return false;
                    room->moveCardTo(use.card, wp, Player::PlaceDelayedTrick, true);
                }
            } else {
                room->setCardFlag(use.card, "zhenweinull");
                use.from->addToPile("zhenweipile", use.card);

                use.nullified_list << "_ALL_TARGETS";
                data = QVariant::fromValue(use);
            }
            return false;
        }
        return false;
    }
};

class Tuifeng : public TriggerSkill
{
public:
    Tuifeng() : TriggerSkill("tuifeng")
    {
        events << Damaged << EventPhaseStart;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == Damaged) {
            DamageStruct damage = data.value<DamageStruct>();
            for (int i = 1; i <= damage.damage; i++) {
                if (player->isDead() || player->isNude()) break;
                const Card *card = room->askForCard(player, "..", "tuifeng-put", data, Card::MethodNone);
                if (!card) break;
                LogMessage log;
                log.type = "#InvokeSkill";
                log.from = player;
                log.arg = objectName();
                room->sendLog(log);
                room->notifySkillInvoked(player, objectName());
                room->broadcastSkillInvoke(objectName());
                player->addToPile("tfeng", card);
            }
        } else {
            if (player->getPhase() != Player::Start) return false;
            int n = player->getPile("tfeng").length();
            if (n <= 0) return false;
            room->sendCompulsoryTriggerLog(player, objectName(), true, true);
            player->clearOnePrivatePile("tfeng");
            player->drawCards(2 * n, objectName());
            room->addSlashCishu(player, n);
        }
        return false;
    }
};

class Fuqi : public TriggerSkill
{
public:
    Fuqi() : TriggerSkill("fuqi")
    {
        events << CardUsed;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.card->isKindOf("SkillCard")) return false;

        QList<ServerPlayer *> tos;
        foreach (ServerPlayer *p, room->getOtherPlayers(use.from)) {
            if (p->distanceTo(use.from) != 1) continue;
            tos << p;
            use.no_respond_list << p->objectName();
        }
        if (tos.isEmpty()) return false;

        LogMessage log;
        log.type = "#FuqiNoResponse";
        log.from = use.from;
        log.arg = objectName();
        log.card_str = use.card->toString();
        log.to = tos;
        room->sendLog(log);
        room->notifySkillInvoked(use.from, objectName());
        room->broadcastSkillInvoke(objectName());

        data = QVariant::fromValue(use);
        return false;
    }
};

class Jiaozi : public TriggerSkill
{
public:
    Jiaozi() : TriggerSkill("jiaozi")
    {
        events << DamageCaused << DamageInflicted;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        int hand = player->getHandcardNum();
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            if (p->getHandcardNum() >= hand && p != player)
                return false;
        }

        LogMessage log;
        log.from = player;
        log.arg = objectName();
        if (event == DamageCaused) {
            if (damage.to->isDead()) return false;
            log.type = "#JiaoziDoDamage";
            log.to << damage.to;
        } else {
            log.type = "#JiaoziSufferDamage";
        }
        log.arg2 = QString::number(++damage.damage);
        room->sendLog(log);
        room->notifySkillInvoked(player, objectName());
        room->broadcastSkillInvoke(objectName());

        data = QVariant::fromValue(damage);
        return false;
    }
};

class Qingzhong : public TriggerSkill
{
public:
    Qingzhong() : TriggerSkill("qingzhong")
    {
        events << EventPhaseStart << EventPhaseEnd;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (player->getPhase() != Player::Play) return false;
        if (event == EventPhaseStart) {
            if (!player->hasSkill(this) || !player->askForSkillInvoke(this)) return false;
            room->broadcastSkillInvoke(objectName());
            room->addPlayerMark(player, "qingzhong-PlayClear");
            player->drawCards(2, objectName());
        } else {
            if (player->getMark("qingzhong-PlayClear") <= 0) return false;
            room->setPlayerMark(player, "qingzhong-PlayClear", 0);
            if (player->isKongcheng()) return false;
            int n = player->getHandcardNum();
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (p->getHandcardNum() < n)
                    n = p->getHandcardNum();
            }
            QList<ServerPlayer *> least_hand;
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (p->getHandcardNum() <= n)
                    least_hand << p;
            }
            if (least_hand.contains(player))
                least_hand.removeOne(player);
            if (least_hand.isEmpty()) return false;

            room->sendCompulsoryTriggerLog(player, objectName(), true, true);
            ServerPlayer *target = room->askForPlayerChosen(player, least_hand, objectName(), "@qingzhong-invoke");
            room->doAnimate(QSanProtocol::S_ANIMATE_INDICATE, player->objectName(), target->objectName());

            LogMessage log;
            log.type = "#Dimeng";
            log.from = player;
            log.to << target;
            log.arg = QString::number(player->getHandcardNum());
            log.arg2 = QString::number(target->getHandcardNum());
            room->sendLog(log);
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (p != player && p != target) {
                    JsonArray arr;
                    arr << player->objectName() << target->objectName();
                    room->doNotify(p, QSanProtocol::S_COMMAND_EXCHANGE_KNOWN_CARDS, arr);
                }
            }
            QList<CardsMoveStruct> exchangeMove;
            CardsMoveStruct move1(player->handCards(), target, Player::PlaceHand,
                CardMoveReason(CardMoveReason::S_REASON_SWAP, player->objectName(), target->objectName(), "qingzhong", QString()));
            CardsMoveStruct move2(target->handCards(), player, Player::PlaceHand,
                CardMoveReason(CardMoveReason::S_REASON_SWAP, target->objectName(), player->objectName(), "qingzhong", QString()));
            exchangeMove.push_back(move1);
            exchangeMove.push_back(move2);
            room->moveCardsAtomic(exchangeMove, false);
            room->getThread()->delay();
        }
        return false;
    }
};

class WeijingVS : public ZeroCardViewAsSkill
{
public:
    WeijingVS() : ZeroCardViewAsSkill("weijing")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return Slash::IsAvailable(player) && player->getMark("weijing_lun") <= 0;
    }

    bool isEnabledAtResponse(const Player *player, const QString &pattern) const
    {
        if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE)
            return false;
        return (pattern == "jink" || pattern.contains("slash") || pattern.contains("Slash")) && player->getMark("weijing_lun") <= 0;
    }

    const Card *viewAs() const
    {
        if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_PLAY){
            Slash *slash = new Slash(Card::NoSuit, -1);
            slash->setSkillName(objectName());
            return slash;
        }

        if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE)
            return NULL;
        QString pattern = Sanguosha->currentRoomState()->getCurrentCardUsePattern();
        if (pattern == "jink") {
            Jink *jink = new Jink(Card::NoSuit, 0);
            jink->setSkillName(objectName());
            return jink;
        } else if (pattern.contains("slash") || pattern.contains("Slash")) {
            Slash *slash = new Slash(Card::NoSuit, 0);
            slash->setSkillName(objectName());
            return slash;
        } else
            return NULL;
    }
};

class Weijing : public TriggerSkill
{
public:
    Weijing() : TriggerSkill("weijing")
    {
        events << PreCardUsed << PreCardResponded;
        view_as_skill = new WeijingVS;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        const Card *card = NULL;
        if (event == PreCardUsed) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->isKindOf("SkillCard") || use.card->getSkillName() != objectName()) return false;
            card = use.card;
        } else {
            CardResponseStruct resp = data.value<CardResponseStruct>();
            if (resp.m_card->isKindOf("SkillCard") || resp.m_card->getSkillName() != objectName()) return false;
            card = resp.m_card;
        }
        if (!card) return false;
        room->addPlayerMark(player, "weijing_lun");
        return false;
    }
};

class Xingzhao : public TriggerSkill
{
public:
    Xingzhao(const QString &xingzhao) : TriggerSkill(xingzhao), xingzhao(xingzhao)
    {
        events << CardUsed <<  EventPhaseChanging << ConfirmDamage;
        frequency = Compulsory;
    }

    int getWounded(Room *room) const
    {
        int n = 0;
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            if (p->isWounded())
                n++;
        }
        return n;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == CardUsed) {
            if (getWounded(room) < 2) return false;
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card->isKindOf("EquipCard")) return false;
            room->sendCompulsoryTriggerLog(player, this);
            player->drawCards(1, objectName());
        } else if (event == EventPhaseChanging) {
            PhaseChangeStruct change = data.value<PhaseChangeStruct>();
            if (change.to != Player::Discard || getWounded(room) < 3 || player->isSkipped(Player::Discard)) return false;
            room->sendCompulsoryTriggerLog(player, this);
            player->skip(Player::Discard);
        } else {
            if (objectName() != "tenyearxingzhao" || getWounded(room) < 4) return false;
            DamageStruct damage = data.value<DamageStruct>();
            if (damage.chain || damage.transfer || !damage.by_user || !damage.card || damage.card->isKindOf("SkillCard")) return false;
            room->sendCompulsoryTriggerLog(player, this);
            damage.damage++;
            data = QVariant::fromValue(damage);
        }
        return false;
    }
private:
    QString xingzhao;
};

class XingzhaoXunxun : public TriggerSkill
{
public:
    XingzhaoXunxun(const QString &xingzhao) : TriggerSkill("#" + xingzhao + "-xunxun"), xingzhao(xingzhao)
    {
        events << GameStart << HpChanged << MaxHpChanged << EventAcquireSkill << EventLoseSkill << Death << Revived;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    void XunxunChange(Room *room, ServerPlayer *player) const
    {
        QStringList xingzhao_xunxun = player->tag[xingzhao + "_xunxun"].toStringList();
        int n = 0;
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            if (p->isWounded())
                n++;
        }
        if (n >= 1 && !xingzhao_xunxun.contains("xunxun") && !player->hasSkill("xunxun", true)) {
            xingzhao_xunxun << "xunxun";
            player->tag[xingzhao + "_xunxun"] = xingzhao_xunxun;
            room->sendCompulsoryTriggerLog(player, xingzhao, true, true);
            room->acquireSkill(player, "xunxun");
        } else if (n < 1 && xingzhao_xunxun.contains("xunxun") && player->hasSkill("xunxun", true)) {
            player->tag.remove(xingzhao + "_xunxun");
            room->sendCompulsoryTriggerLog(player, xingzhao, true, true);
            room->detachSkillFromPlayer(player, "xunxun");
        }
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == EventLoseSkill) {
            if (data.toString() == xingzhao) {
                QStringList xingzhao_xunxun = player->tag[xingzhao + "_xunxun"].toStringList();
                player->tag.remove(xingzhao + "_xunxun");
                QStringList detachList;
                foreach(QString skill_name, xingzhao_xunxun)
                    detachList.append("-" + skill_name);
                if (!detachList.isEmpty())
                    room->handleAcquireDetachSkills(player, detachList);
            }
            return false;
        } else if (triggerEvent == EventAcquireSkill) {
            if (data.toString() != xingzhao) return false;
            if (player->isDead() || !player->hasSkill(xingzhao)) return false;
            XunxunChange(room, player);
            return false;
        } else if (triggerEvent == Death) {
            DeathStruct death = data.value<DeathStruct>();
            if (death.who == player || !player->hasSkill(xingzhao)) return false;
        }

        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (!p->isAlive() || !p->hasSkill(xingzhao)) continue;
            XunxunChange(room, p);
        }
        return false;
    }
private:
    QString xingzhao;
};

class Lianpian : public TriggerSkill
{
public:
    Lianpian() : TriggerSkill("lianpian")
    {
        events << TargetSpecifying <<  CardFinished << EventPhaseChanging;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseChanging) {
            room->setPlayerProperty(player, "lianpian_targets", QStringList());
        } else {
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->isKindOf("SkillCard")) return false;
            if (event == TargetSpecifying) {
                if (!player->hasSkill(this) || player->getMark("lianpian-PlayClear") >= 3) return false;
                if (!room->CardInTable(use.card)) return false;
                QList<ServerPlayer *> targets;
                QStringList names = player->property("lianpian_targets").toStringList();
                foreach (ServerPlayer *p, use.to) {
                    if (p->isAlive() && names.contains(p->objectName())) {
                        targets << p;
                    }
                }
                if (targets.isEmpty()) return false;
                if (!player->askForSkillInvoke(this)) return false;
                room->broadcastSkillInvoke(objectName());
                room->addPlayerMark(player, "lianpian-PlayClear");
                player->drawCards(1, objectName());
                if (targets.contains(player))
                    targets.removeOne(player);
                if (targets.isEmpty()) return false;
                ServerPlayer *target = room->askForPlayerChosen(player, targets, objectName(), "@lianpian-give:" + use.card->objectName(), true, true);
                if (!target) return false;
                CardMoveReason reason(CardMoveReason::S_REASON_GIVE, player->objectName(), target->objectName(), "lianpian", QString());
                room->obtainCard(target, use.card, reason, true);
            } else {
                if (!use.from || use.from->isDead()) return false;
                QStringList names;
                foreach (ServerPlayer *p, use.to) {
                    if (p->isAlive() && !names.contains(p->objectName()))
                        names << p->objectName();
                }
                room->setPlayerProperty(use.from, "lianpian_targets", names);
            }
        }
        return false;
    }
};

class Xiying : public TriggerSkill
{
public:
    Xiying(const QString &xiying) : TriggerSkill(xiying), xiying(xiying)
    {
        events << EventPhaseStart << Death << EventPhaseChanging << EventPhaseEnd;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    int getPriority(TriggerEvent event) const
    {
        if (event == EventPhaseStart)
            return TriggerSkill::getPriority(event);
        return 5;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (xiying == "secondxiying" && player->isAlive() && player->getPhase() == Player::Finish) {
                int mark = player->getMark("secondxiying_damage-Clear");
                for (int i = 0; i < mark; i++) {
                    QList<int> ids;
                    foreach (int id, room->getDrawPile()) {
                        const Card *card = Sanguosha->getCard(id);
                        if (card->isKindOf("Slash") || (card->isDamageCard() && card->isNDTrick()))
                            ids << id;
                    }
                    if (ids.isEmpty()) {
                        LogMessage log;
                        log.type = "#SecondXiyingFail";
                        log.arg = objectName();
                        log.from = player;
                        room->sendLog(log);
                        room->notifySkillInvoked(player, objectName());
                        room->broadcastSkillInvoke(this);
                        break;
                    } else {
                        room->sendCompulsoryTriggerLog(player, this);
                        int id = ids.at(qrand() % ids.length());
                        room->obtainCard(player, id, true);
                    }
                }
            }

            if (!player->isAlive() || !player->hasSkill(this) || player->getPhase() != Player::Play) return false;
            if (!player->canDiscard(player, "h")) return false;
            if (!room->askForCard(player, "EquipCard,TrickCard|.|.|hand", xiying + "-invoke", data, objectName())) return false;
            room->addPlayerMark(player, xiying + "_used-PlayClear");
            room->broadcastSkillInvoke(objectName());
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (!room->askForDiscard(p, objectName(), 1, 1, true, true, xiying + "-discard")) {
                    LogMessage log;
                    log.type = "#XiyingEffect";
                    log.from = p;
                    room->sendLog(log);
                    room->setPlayerCardLimitation(p, "use,response", ".", true);
                    room->addPlayerMark(p, xiying + "_limit-Clear");
                }
            }
        } else if (event == EventPhaseEnd) {
            if (xiying != "secondxiying" || player->isDead() || player->getPhase() != Player::Play) return false;
            if (player->getMark("secondxiying_used-PlayClear") <= 0 || player->getMark("damage_point_play_phase") <= 0) return false;
            room->setPlayerMark(player, "secondxiying_used-PlayClear", 0);
            room->addPlayerMark(player, "secondxiying_damage-Clear");
        } else {
            if (event == Death) {
                DeathStruct death = data.value<DeathStruct>();
                if (death.who != player || (room->getCurrent() && player != room->getCurrent())) return false;
            } else {
                PhaseChangeStruct change = data.value<PhaseChangeStruct>();
                if (change.to != Player::NotActive) return false;
            }
            foreach (ServerPlayer *p, room->getAllPlayers(true)) {
                int mark = p->getMark(xiying + "_limit-Clear");
                room->setPlayerMark(p, xiying + "_limit-Clear", 0);
                for (int i = 0; i < mark; i++)
                    room->removePlayerCardLimitation(p, "use,response", ".$1");
            }
        }
        return false;
    }
private:
    QString xiying;
};

class SpYoudi : public PhaseChangeSkill
{
public:
    SpYoudi() : PhaseChangeSkill("spyoudi")
    {
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Finish || player->isKongcheng()) return false;
        QList<ServerPlayer *> targets;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->canDiscard(player, "h"))
                targets << p;
        }
        if (targets.isEmpty()) return false;
        ServerPlayer *target = room->askForPlayerChosen(player, targets, objectName(), "@spyoudi-invoke", true, true);
        if (!target) return false;

        room->broadcastSkillInvoke(objectName());
        if (!target->canDiscard(player, "h")) return false;
        int card_id = room->askForCardChosen(target, player, "h", objectName(), false, Card::MethodDiscard);
        room->throwCard(card_id, player, target);
        const Card *card = Sanguosha->getCard(card_id);
        if (!card->isKindOf("Slash")) {
            if (target->isAlive() && !target->isNude()) {
                int card_id = room->askForCardChosen(player, target, "he", objectName());
                CardMoveReason reason(CardMoveReason::S_REASON_EXTRACTION, player->objectName());
                room->obtainCard(player, Sanguosha->getCard(card_id), reason, room->getCardPlace(card_id) != Player::PlaceHand);
            }
        }
        if (!card->isBlack())
            player->drawCards(1, objectName());
        return false;
    }
};

DuanfaCard::DuanfaCard()
{
    target_fixed = true;
}

void DuanfaCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    int n = subcardsLength();
    room->addPlayerMark(source, "duanfa_num-PlayClear", n);
    source->drawCards(n, "duanfa");
}

class Duanfa : public ViewAsSkill
{
public:
    Duanfa() : ViewAsSkill("duanfa")
    {
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        int n = Self->getMaxHp() - Self->getMark("duanfa_num-PlayClear");
        return !Self->isJilei(to_select) && to_select->isBlack() && selected.length() < n;
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (cards.isEmpty())
            return NULL;

        DuanfaCard *c = new DuanfaCard;
        c->addSubcards(cards);
        return c;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getMaxHp() > player->getMark("duanfa_num-PlayClear");
    }
};

LiushiCard::LiushiCard()
{
    will_throw = false;
    handling_method = Card::MethodNone;
}

bool LiushiCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    Slash *slash = new Slash(NoSuit, 0);
    slash->setSkillName("_liushi");
    slash->deleteLater();
    return !Self->isLocked(slash) && slash->targetFilter(targets, to_select, Self);
}

void LiushiCard::onEffect(CardEffectStruct &effect) const
{
    Room *room = effect.from->getRoom();
    CardMoveReason reason(CardMoveReason::S_REASON_PUT, effect.from->objectName(), "liushi", QString());
    room->moveCardTo(this, NULL, Player::DrawPile, reason, true);

    if (effect.from->isDead() || effect.to->isDead()) return;
    Slash *slash = new Slash(NoSuit, 0);
    slash->deleteLater();
    slash->setSkillName("_liushi");
    room->setCardFlag(slash, "liushi_slash");
    if (effect.from->isCardLimited(slash, Card::MethodUse) || !effect.from->canSlash(effect.to, slash, false)) return;
    room->useCard(CardUseStruct(slash, effect.from, effect.to), false);
}

class LiushiVS : public OneCardViewAsSkill
{
public:
    LiushiVS() : OneCardViewAsSkill("liushi")
    {
        filter_pattern = ".|heart";
    }

    const Card *viewAs(const Card *originalCard) const
    {
        LiushiCard *c = new LiushiCard;
        c->addSubcard(originalCard);
        return c;
    }
};

class Liushi : public TriggerSkill
{
public:
    Liushi() : TriggerSkill("liushi")
    {
        events << DamageComplete;
        view_as_skill = new LiushiVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (!damage.card || !damage.card->isKindOf("Slash") ||
                (damage.card->getSkillName() != objectName() && !damage.card->hasFlag("liushi_slash"))) return false;
        int n = player->tag["LiushiDamage"].toInt();
        player->tag["LiushiDamage"] = ++n;
        room->addMaxCards(player, -1, false);
        room->setPlayerMark(player, "&liushi", n);
        return false;
    }
};

class Zhanwan : public TriggerSkill
{
public:
    Zhanwan() : TriggerSkill("zhanwan")
    {
        events << EventPhaseEnd;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive() && target->getPhase() == Player::Discard && target->tag["LiushiDamage"].toInt() > 0
                && target->getMark("liushi_num-Clear") > 0;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->isDead() || !p->hasSkill(this)) continue;
            int mark = player->getMark("liushi_num-Clear");
            if (mark <= 0) return false;
            room->sendCompulsoryTriggerLog(p, objectName(), true, true);
            p->drawCards(mark, objectName());
            int n = player->tag["LiushiDamage"].toInt();
            room->addMaxCards(player, n, false);
            player->tag.remove("LiushiDamage");
            room->setPlayerMark(player, "&liushi", 0);
        }
        return false;
    }
};

class ZhanwanMove : public TriggerSkill
{
public:
    ZhanwanMove() : TriggerSkill("#zhanwan-move")
    {
        events << CardsMoveOneTime;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (!move.from || move.from->isDead() || move.from->getPhase() != Player::Discard) return false;
        if ((move.reason.m_reason & CardMoveReason::S_MASK_BASIC_REASON) == CardMoveReason::S_REASON_DISCARD) {
            ServerPlayer *from = room->findChild<ServerPlayer *>(move.from->objectName());
            if (!from || from->isDead()) return false;
            room->addPlayerMark(from, "liushi_num-Clear", move.card_ids.length());
        }
        return false;
    }
};

class Qigong : public TriggerSkill
{
public:
    Qigong() : TriggerSkill("qigong")
    {
        events << CardOffset;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardEffectStruct effect = data.value<CardEffectStruct>();
        if (effect.card->isKindOf("Slash")||effect.multiple || !effect.to->isAlive()) return false;
        QList<ServerPlayer *> targets;
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            if (!p->canSlash(effect.to, NULL, false)) continue;
            targets << p;
        }
        if (targets.isEmpty()) return false;
        ServerPlayer *target = room->askForPlayerChosen(player, targets, objectName(), "@qigong-invoke:" + effect.to->objectName(), true, true);
        if (!target) return false;
        room->broadcastSkillInvoke(this);

        room->askForUseSlashTo(target, effect.to, "@qigong-slash:" + effect.to->objectName(), false, false, true, NULL, NULL, "SlashNoRespond");

        return false;
    }
};

LiehouCard::LiehouCard()
{
}

bool LiehouCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && !to_select->isKongcheng() && Self->inMyAttackRange(to_select);
}

void LiehouCard::onEffect(CardEffectStruct &effect) const
{
    if (effect.to->isDead() || effect.to->isKongcheng()) return;
    Room *room = effect.from->getRoom();
    const Card *card = room->askForExchange(effect.to, "liehou", 1, 1, false, "@liehou-give1:" + effect.from->objectName());
    room->giveCard(effect.to, effect.from, card, "liehou");

    if (effect.from->isDead() || effect.from->isKongcheng()) return;

    QList<ServerPlayer *> targets;
    foreach (ServerPlayer *p, room->getOtherPlayers(effect.to)) {
        if (!effect.from->inMyAttackRange(p)) continue;
        targets << p;
    }
    if (targets.isEmpty()) return;

    effect.from->tag["LiehouTarget"] = QVariant::fromValue(effect.to);

    QList<int> hands = effect.from->handCards();
    room->askForYiji(effect.from, hands, "liehou", false, false, false, 1, targets, CardMoveReason(), "@liehou-give2");

    effect.from->tag.remove("LiehouTarget");
}

class Liehou : public ZeroCardViewAsSkill
{
public:
    Liehou() : ZeroCardViewAsSkill("liehou")
    {
    }

    const Card *viewAs() const
    {
        return new LiehouCard;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("LiehouCard");
    }
};

class Lanjiang : public PhaseChangeSkill
{
public:
    Lanjiang() : PhaseChangeSkill("lanjiang")
    {
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Finish) return false;

        QList<ServerPlayer *> players;
        int hand = player->getHandcardNum();
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->getHandcardNum() >= hand)
                players << p;
        }
        if (players.isEmpty() || !player->askForSkillInvoke(this)) return false;
        room->broadcastSkillInvoke(this);

        foreach (ServerPlayer *p, players) {
            if (player->isDead()) return false;
            if (p->isDead()) continue;
            if (!p->askForSkillInvoke("lanjiang_draw", "lanjiang:" + player->objectName(), false)) continue;
            player->drawCards(1, objectName());
        }
        if (player->isDead()) return false;

        QList<ServerPlayer *> targets;
        hand = player->getHandcardNum();
        foreach (ServerPlayer *p, players) {
            if (p->isDead()) continue;
            if (p->getHandcardNum() == hand)
                targets << p;
        }
        if (targets.isEmpty()) return false;

        ServerPlayer *t = room->askForPlayerChosen(player, targets, objectName(), "@lanjiang-damage", true);
        if (!t) return false;
        room->doAnimate(1, player->objectName(), t->objectName());
        room->damage(DamageStruct(objectName(), player, t));

        if (player->isDead()) return false;

        targets.clear();
        hand = player->getHandcardNum();
        foreach (ServerPlayer *p, players) {
            if (p->isDead()) continue;
            if (p->getHandcardNum() < hand)
                targets << p;
        }
        if (targets.isEmpty()) return false;

        t = room->askForPlayerChosen(player, targets, objectName(), "@lanjiang-draw");
        room->doAnimate(1, player->objectName(), t->objectName());
        t->drawCards(1, objectName());
        return false;
    }
};

class JixianZL : public TriggerSkill
{
public:
    JixianZL() : TriggerSkill("jixianzl")
    {
        events << EventPhaseEnd;
    }

    static int getSkills(ServerPlayer *player)
    {
        int num = 0;
        foreach (const Skill *sk, player->getVisibleSkillList()) {
            if (sk->isAttachedLordSkill()) continue;
            num++;
        }
        return num;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (player->getPhase() != Player::Draw) return false;

        Slash *slash = new Slash(Card::NoSuit, 0);
        slash->deleteLater();
        slash->setSkillName("jixianzl");

        QList<ServerPlayer *> players;
        int skill = getSkills(player);
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            if (!player->canSlash(p, slash, false)) continue;
            if (!p->getEquips().isEmpty())
                players << p;
            else if (p->getLostHp() == 0)
                players << p;
            else if (getSkills(p) > skill)
                players << p;
        }
        if (players.isEmpty()) return false;

        ServerPlayer *t = room->askForPlayerChosen(player, players, objectName(), "@jixianzl-slash", true);
        if (!t) return false;

        room->setCardFlag(slash, "jixianzl_slash_to_" + t->objectName());
        room->setCardFlag(slash, "jixianzl_slash_from_" + player->objectName());

        room->useCard(CardUseStruct(slash, player, t), true);
        return false;
    }
};

class JixianZLEffect : public TriggerSkill
{
public:
    JixianZLEffect() : TriggerSkill("#jixianzl")
    {
        events << CardFinished << DamageDone;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == DamageDone) {
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.card || !damage.card->isKindOf("Slash")) return false;
            if (!damage.card->hasFlag("jixianzl_slash_to_" + player->objectName())) return false;
            room->setCardFlag(damage.card, "jixianzl_slash_damage");
        } else {
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card || !use.card->isKindOf("Slash")) return false;

            ServerPlayer *from = NULL, *to = NULL;
            foreach (QString flag, use.card->getFlags()) {
                if (!flag.startsWith("jixianzl_slash_from_")) continue;
                QStringList flags = flag.split("_");
                if (flags.length() != 4) continue;
                from = room->findChild<ServerPlayer *>(flags.last());
                break;
            }
            foreach (QString flag, use.card->getFlags()) {
                if (!flag.startsWith("jixianzl_slash_to_")) continue;
                QStringList flags = flag.split("_");
                if (flags.length() != 4) continue;
                to = room->findChild<ServerPlayer *>(flags.last());
                break;
            }

            if (!from || from->isDead()) return false;

            if (to && to->isAlive()) {
                int num = 0;
                if (!to->getEquips().isEmpty())
                    num++;
                if (to->getLostHp() == 0)
                    num++;
                if (JixianZL::getSkills(to) > JixianZL::getSkills(from))
                    num++;
                from->drawCards(num, "jixianzl");
            }

            if (use.card->hasFlag("jixianzl_slash_damage")) return false;
            room->loseHp(HpLostStruct(from, 1, "jixianzl", from));
        }
        return false;
    }
};

class Saodi : public TriggerSkill
{
public:
    Saodi() : TriggerSkill("saodi")
    {
        events << TargetSpecifying;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("Slash") && !use.card->isNDTrick()) return false;
        if (use.card->isKindOf("Collateral")) return false;
        ServerPlayer *first = use.to.first();
        if (use.to.length() != 1 || first == player) return false;

        QList<ServerPlayer *> rights, lefts;

        ServerPlayer *next = player->getNextAlive();
        while (next != first) {
            rights << next;
            next = next->getNextAlive();
        }

        next = first->getNextAlive();
        while (next != player) {
            lefts << next;
            next = next->getNextAlive();
        }

        int right = rights.length(), left = lefts.length();

        if (right <= 0 || left <= 0) return false;
        QString name = use.card->objectName();
        QStringList choices;
        if (right < left)
            choices << "right=" + name;
        else if (left < right)
            choices << "left=" + name;
        else {
            choices << "right=" + name;
            choices << "left=" + name;
        }
        choices << "cancel";

        QString choice = room->askForChoice(player, objectName(), choices.join("+"), data);
        if (choice == "cancel") return false;

        room->sortByActionOrder(lefts);

        LogMessage log;
        log.type = "#QiaoshuiAdd";
        log.from = player;
        log.card_str = use.card->toString();
        log.arg = objectName();
        log.to = choice.startsWith("right") ? rights : lefts;
        room->sendLog(log);

        foreach (ServerPlayer *p, log.to)
            room->doAnimate(1, player->objectName(), p->objectName());

        room->notifySkillInvoked(player, objectName());
        room->broadcastSkillInvoke(this);

        use.to << log.to;
        data = QVariant::fromValue(use);
        return false;
    }
};

class Zhuitao : public TriggerSkill
{
public:
    Zhuitao() : TriggerSkill("zhuitao")
    {
        events << EventPhaseStart << Damage;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() != Player::Start) return false;
            QList<ServerPlayer *> players;
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (p->getMark("&zhuitao+#" + player->objectName()) <= 0)
                    players << p;
            }
            if (players.isEmpty()) return false;
            ServerPlayer *t = room->askForPlayerChosen(player, players, objectName(), "@zhuitao-invoke", true, true);
            if (!t) return false;
            room->broadcastSkillInvoke(this);
            room->addPlayerMark(t, "&zhuitao+#" + player->objectName());
        } else {
            DamageStruct damage = data.value<DamageStruct>();
            if (damage.to->isDead() || damage.to->getMark("&zhuitao+#" + player->objectName()) <= 0) return false;
            LogMessage log;
            log.type = "#ZhuitaoDistance";
            log.arg = objectName();
            log.from = player;
            log.to << damage.to;
            room->sendLog(log);
            room->notifySkillInvoked(player, objectName());
            room->broadcastSkillInvoke(this);
            room->setPlayerMark(damage.to, "&zhuitao+#" + player->objectName(), 0);
        }
        return false;
    }
};

class ZhuitaoDistance : public DistanceSkill
{
public:
    ZhuitaoDistance() : DistanceSkill("#zhuitao")
    {
    }

    int getCorrect(const Player *from, const Player *to) const
    {
        if (from->hasSkill("zhuitao"))
            return -to->getMark("&zhuitao+#" + from->objectName());
        else
            return 0;
    }
};

class Tongxie : public PhaseChangeSkill
{
public:
    Tongxie() : PhaseChangeSkill("tongxie")
    {
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Play) return false;
        QList<ServerPlayer *> targets = room->askForPlayersChosen(player, room->getAlivePlayers(), objectName(), 0, 2, "@tongxie-target", true);
        if (targets.isEmpty()) return false;

        foreach (ServerPlayer *p, targets)
            room->setPlayerMark(p, "&tongxie+#" + player->objectName(), 1);

        if (targets.length() == 1)
            targets.first()->drawCards(1, objectName());
        else {
            ServerPlayer *first = targets.first(), *last = targets.last();
            if (first->getHandcardNum() < last->getHandcardNum())
                first->drawCards(1, objectName());
            else if (first->getHandcardNum() > last->getHandcardNum())
                last->drawCards(1, objectName());
        }
        return false;
    }
};

class TongxieEffect : public TriggerSkill
{
public:
    TongxieEffect() : TriggerSkill("#tongxie")
    {
        events << CardFinished << DamageInflicted << EventPhaseStart << Death;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    QList<ServerPlayer *> getTongxieSources(ServerPlayer *player) const
    {
        QList<ServerPlayer *> sources;
        Room *room = player->getRoom();
        foreach (QString mark, player->getMarkNames()) {
            if (!mark.startsWith("&tongxie+#") || player->getMark(mark) <= 0) continue;
            QStringList marks = mark.split("#");
            if (marks.length() != 2) continue;
            ServerPlayer *p = room->findChild<ServerPlayer *>(marks.last());
            if (p)
                sources << p;
        }
        room->sortByActionOrder(sources);
        return sources;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() != Player::RoundStart) return false;
            foreach (ServerPlayer *p, room->getAllPlayers(true))
                room->setPlayerMark(p, "&tongxie+#" + player->objectName(), 0);
        } else if (event == Death) {
            ServerPlayer *who = data.value<DeathStruct>().who;
            if (!who || who != player) return false;
            foreach (ServerPlayer *p, room->getAllPlayers(true))
                room->setPlayerMark(p, "&tongxie+#" + who->objectName(), 0);
        } else if (event == CardFinished) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card->isKindOf("Slash") || use.to.length() != 1 || use.card->hasFlag("tongxie_slash")) return false;
            QList<ServerPlayer *> sources = getTongxieSources(player);
            if (sources.isEmpty()) return false;
            ServerPlayer *to = use.to.first();
            foreach (ServerPlayer *p, sources) {
                //if (p->isDead()) continue;
                foreach (ServerPlayer *q, room->getAllPlayers()) {
                    if (q == player || q->isDead() || q->getMark("&tongxie+#" + p->objectName()) <= 0 || !q->canSlash(to, false)) continue;
                    if (!room->askForUseSlashTo(q, to, "@tongxie-slash:" + to->objectName(), false, false, true, p, NULL, "tongxie_slash")) continue;
                }
            }
        } else {
            QList<ServerPlayer *> sources = getTongxieSources(player);
            if (sources.isEmpty()) return false;
            DamageStruct damage = data.value<DamageStruct>();
            int d = damage.damage;
            QString prompt = QString("tongxieprevent:%1::%2").arg(player->objectName()).arg(d);
            foreach (ServerPlayer *p, sources) {
                //if (p->isDead()) continue;
                foreach (ServerPlayer *q, room->getAllPlayers()) {
                    if (q == player || q->isDead() || q->getMark("&tongxie+#" + p->objectName()) <= 0 || q->getMark("tongxie_losehp-Clear") > 0) continue;
                    if (!q->askForSkillInvoke("tongxieprevent", prompt, false)) continue;
                    LogMessage log;
                    log.from = q;
                    log.to << p;
                    log.type = "#InvokeOthersSkill";
                    log.arg = "tongxie";
                    room->sendLog(log);
                    room->notifySkillInvoked(p, "tongxie");
                    p->peiyin("tongxie");
                    room->loseHp(HpLostStruct(q, 1, "tongxie", p));
                    return true;
                }
            }
        }
        return false;
    }
};

class TongxieRecord : public TriggerSkill
{
public:
    TongxieRecord() : TriggerSkill("#tongxie-record")
    {
        events << HpLost;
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
        if (!room->hasCurrent()) return false;
        room->addPlayerMark(player, "tongxie_losehp-Clear", 1);
        return false;
    }
};

class TongxieTargetMod : public TargetModSkill
{
public:
    TongxieTargetMod() : TargetModSkill("#tongxie-target")
    {
        frequency = NotFrequent;
    }

    int getResidueNum(const Player *, const Card *card, const Player *) const
    {
        if (card->hasFlag("tongxie_slash"))
            return 1000;
        else
            return 0;
    }

    int getDistanceLimit(const Player *, const Card *card, const Player *) const
    {
        if (card->hasFlag("tongxie_slash"))
            return 1000;
        else
            return 0;
    }
};

class KanpoDZVS : public OneCardViewAsSkill
{
public:
    KanpoDZVS() : OneCardViewAsSkill("kanpodz")
    {
        response_or_use = true;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return Slash::IsAvailable(player) && player->getMark("kanpodz_used-Clear") <= 0;
    }

    bool isEnabledAtResponse(const Player *player, const QString &pattern) const
    {
        if (!pattern.contains("slash") && !pattern.contains("Slash")) return false;
        if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE)
            return false;
        return player->getMark("kanpodz_used-Clear") <= 0;
    }

    bool viewFilter(const Card *card) const
    {
        if (card->isEquipped()) return false;
        Slash *slash = new Slash(Card::SuitToBeDecided, -1);
        slash->addSubcard(card);
        slash->deleteLater();
        slash->setSkillName(objectName());
        return slash->isAvailable(Self);
    }

    const Card *viewAs(const Card *originalCard) const
    {
        Card *slash = new Slash(originalCard->getSuit(), originalCard->getNumber());
        slash->addSubcard(originalCard);
        slash->setSkillName(objectName());
        return slash;
    }
};

class KanpoDZ : public TriggerSkill
{
public:
    KanpoDZ() : TriggerSkill("kanpodz")
    {
        events << Damage;
        view_as_skill = new KanpoDZVS;
        waked_skills = "#kanpodz";
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (!damage.card || !damage.card->isKindOf("Slash")) return false;
        if (!damage.to || damage.to->isDead() || damage.to->isKongcheng()) return false;
        if (!player->askForSkillInvoke(this, damage.to)) return false;
        player->peiyin(this);

        QList<int> ids;
        Card::Suit suit = damage.card->getSuit();
        foreach (const Card *card, damage.to->getHandcards()) {
            if (card->getSuit() == suit)
                ids << card->getEffectiveId();
        }

        int card_id = room->doGongxin(player, damage.to, ids, objectName());
        if (card_id < 0) {
            if (ids.isEmpty())
                return false;
            else
               card_id = ids.at(qrand() % ids.length());
        }

        CardMoveReason reason(CardMoveReason::S_REASON_EXTRACTION, player->objectName());
        room->obtainCard(player, Sanguosha->getCard(card_id), reason);
        return false;
    }
};

class KanpoDZMark : public TriggerSkill
{
public:
    KanpoDZMark() : TriggerSkill("#kanpodz")
    {
        events << PreChangeSlash;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card || !use.card->isKindOf("Slash")) return false;
        if (use.card->getSkillName() == "kanpodz" || use.card->hasFlag("kanpodz_used_slash"))
            room->addPlayerMark(player, "kanpodz_used-Clear");
        return false;
    }
};

class Gengzhan : public TriggerSkill
{
public:
    Gengzhan() : TriggerSkill("gengzhan")
    {
        events << CardsMoveOneTime;
        waked_skills = "#gengzhan,#gengzhan-target";
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (move.from == player || player->getMark("gengzhan-PlayClear") > 0 || !move.from || move.from->getPhase() != Player::Play) return false;
        if ((move.reason.m_reason & CardMoveReason::S_MASK_BASIC_REASON) == CardMoveReason::S_REASON_DISCARD) {
            QList<int> ids;
            foreach (int id, move.card_ids) {
                const Card *card = Sanguosha->getCard(id);
                if (!card->isKindOf("Slash")) continue;
                if (room->getCardPlace(id) != Player::DiscardPile) continue;
                ids << id;
            }
            if (ids.isEmpty() || !player->askForSkillInvoke(this)) return false;
            player->peiyin(this);
            room->addPlayerMark(player, "gengzhan-PlayClear");
            room->fillAG(ids, player);
            int id = room->askForAG(player, ids, false, objectName(), "@gengzhan-slash");
            room->clearAG(player);
            room->obtainCard(player, id);
        }
        return false;
    }
};

class GengzhanBuff : public TriggerSkill
{
public:
    GengzhanBuff() : TriggerSkill("#gengzhan")
    {
        events << PreCardUsed << EventPhaseStart << EventPhaseEnd;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if(event==PreCardUsed){
			if (player->getPhase() == Player::NotActive) return false;
			CardUseStruct use = data.value<CardUseStruct>();
			if (!use.card->isKindOf("Slash")) return false;
			room->addPlayerMark(player, "gengzhan_record-Clear");
		}else if (event == EventPhaseStart) {
            if (player->getPhase() != Player::Finish || player->getMark("gengzhan_record-Clear") > 0) return false;
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (p->isDead() ||!p->hasSkill("gengzhan")) continue;
                room->sendCompulsoryTriggerLog(p, "gengzhan", true, true);
                room->addPlayerMark(p, "&gengzhan_buff");
            }
        } else {
            if (player->getPhase() != Player::Play) return false;
            room->setPlayerMark(player, "&gengzhan_buff", 0);
        }
        return false;
    }
};

class GengzhanTargetMod : public TargetModSkill
{
public:
    GengzhanTargetMod() : TargetModSkill("#gengzhan-target")
    {
        frequency = NotFrequent;
    }

    int getResidueNum(const Player *from, const Card *, const Player *) const
    {
        if (from->getPhase() == Player::Play)
            return from->getMark("&gengzhan_buff");
        return 0;
    }
};

class Qiongshou : public GameStartSkill
{
public:
    Qiongshou() : GameStartSkill("qiongshou")
    {
        frequency = Compulsory;
        waked_skills = "#qiongshou";
    }

    void onGameStart(ServerPlayer *player) const
    {
        Room *room = player->getRoom();
        room->sendCompulsoryTriggerLog(player, this);
        player->throwEquipArea();
        player->drawCards(4, objectName());
        room->addPlayerMark(player, "qiongshou");
    }
};

class QiongshouKeep : public MaxCardsSkill
{
public:
    QiongshouKeep() : MaxCardsSkill("#qiongshou")
    {
    }

    int getExtra(const Player *target) const
    {
        if (target->hasSkill("qiongshou"))
            return 4 * target->getMark("qiongshou");
        return 0;
    }
};

class Fenrui : public PhaseChangeSkill
{
public:
    Fenrui() : PhaseChangeSkill("fenrui")
    {
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Finish) return false;
        //if (!player->canDiscard(player, "he")) return false;
        if (!room->askForCard(player, "..", "@fenrui", QVariant(), objectName())) return false;
        player->peiyin(this);

        QStringList choices;
        for (int i = 0; i < S_EQUIP_AREA_LENGTH; i++) {
            if (!player->hasEquipArea(i))
                choices << QString::number(i);
        }
        if (choices.isEmpty()) return false;

        QString choice = room->askForChoice(player, objectName(), choices.join("+"));
        int area = choice.toInt();
        player->obtainEquipArea(area);

        QList<const Card *> equips;
        QList<int> piles = room->getDrawPile();
        foreach (int id, piles) {
            const Card *c = Sanguosha->getCard(id);
            if (!c->isKindOf("EquipCard") || !player->canUse(c, player, true)) continue;
            const EquipCard *equip = qobject_cast<const EquipCard *>(c->getRealCard());
            if (!equip) continue;
            if (static_cast<int>(equip->location()) == area)
                equips << c;
        }
        if (equips.isEmpty()) return false;

        const Card *equip = equips.at(qrand() % equips.length());
        room->useCard(CardUseStruct(equip, player, player));

        if (player->getMark(objectName()) > 0) return false;

        QList<ServerPlayer *> targets;
        int length = player->getEquips().length();
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (length > p->getEquips().length())
                targets << p;
        }
        if (targets.isEmpty()) return false;

        ServerPlayer *t = room->askForPlayerChosen(player, targets, objectName(), "@fenrui-damage", true);
        if (!t) return false;
        room->doAnimate(1, player->objectName(), t->objectName());
        room->addPlayerMark(player, objectName());
        room->damage(DamageStruct(objectName(), player, t, player->getEquips().length() - t->getEquips().length()));
        return false;
    }
};

class Choutao : public TriggerSkill
{
public:
    Choutao() : TriggerSkill("choutao")
    {
        events << TargetSpecified << TargetConfirmed;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("Slash")) return false;
        if (event == TargetConfirmed) {
            if (!use.to.contains(player))
                return false;
        }
        if (!use.from || !player->canDiscard(use.from, "he")) return false;
        if (!player->askForSkillInvoke(this, use.from)) return false;
        player->peiyin(this);

        int id = room->askForCardChosen(player, use.from, "he", objectName(), false, Card::MethodNone);
        room->throwCard(id, use.from, player);

        foreach (ServerPlayer *p, use.to)
            use.no_offset_list << p->objectName();
        if (use.from == player) {
            use.m_addHistory = false;
            room->addPlayerHistory(player, use.card->getClassName(), -1);
        }
        data = QVariant::fromValue(use);
        return false;
    }
};

class Xiangshu : public PhaseChangeSkill
{
public:
    Xiangshu() : PhaseChangeSkill("xiangshu")
    {
        frequency = Limited;
        limit_mark = "@xiangshuMark";
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Finish || player->getMark("@xiangshuMark") <= 0) return false;
        int mark = player->getMark("damage_point_round");
        if (mark <= 0) return false;
        QList<ServerPlayer *> players;
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->isWounded())
                players << p;
        }
        if (players.isEmpty()) return false;
        mark = qMin(mark, 5);
        ServerPlayer *t = room->askForPlayerChosen(player, players, objectName(), "@xiangshu-target:" + QString::number(mark), true, true);
        if (!t) return false;
        player->peiyin(this);
        room->doSuperLightbox(player, "xiangshu");
        room->removePlayerMark(player, "@xiangshuMark");
        room->recover(t, RecoverStruct(player, NULL, qMin(mark, t->getMaxHp() - t->getHp()), "xiangshu"));
        t->drawCards(mark, objectName());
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

void XiaosiCard::onEffect(CardEffectStruct &effect) const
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

void XiaosiUseCard::onUse(Room *room, CardUseStruct &card_use) const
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

class AocaiViewAsSkill : public ZeroCardViewAsSkill
{
public:
    AocaiViewAsSkill() : ZeroCardViewAsSkill("aocai")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
		return !player->hasFlag("CurrentPlayer");
    }

    bool isEnabledAtResponse(const Player *player, const QString &pattern) const
    {
        if (player->hasFlag("CurrentPlayer") || player->hasFlag("Global_AocaiFailed")) return false;/*
        if (pattern.contains("slash") || pattern.contains("Slash"))
            return Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE;
        else if (pattern == "peach")
            return player->getMark("Global_PreventPeach") == 0;
        else if (pattern.contains("analeptic"))
            return true;*/
		if (pattern=="@@aocai") return true;
		foreach (QString cn, pattern.split("+")) {
			Card *c = Sanguosha->cloneCard(cn);
			if (c){
				c->deleteLater();
				if (c->getTypeId()==1)
					return true;
			}
		}
        return false;
    }

    const Card *viewAs() const
    {
        QString pattern = Sanguosha->currentRoomState()->getCurrentCardUsePattern();
		if (pattern=="@@aocai"){
			int id = Self->getMark("aocaiId");
			return Sanguosha->getCard(id);
		}
        AocaiCard *aocai_card = new AocaiCard;
		/*if (pattern == "peach+analeptic" && Self->getMark("Global_PreventPeach") > 0)
            pattern = "analeptic";*/
        aocai_card->setUserString(pattern);
        return aocai_card;
    }
};

class Aocai : public TriggerSkill
{
public:
    Aocai() : TriggerSkill("aocai")
    {
        //events << CardAsked;
        events << CardUsed;
        view_as_skill = new AocaiViewAsSkill;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == CardUsed) {
            foreach (ServerPlayer *p, room->getPlayers()) {
				room->setPlayerFlag(p, "-Global_AocaiFailed");
			}
			return false;
        }
        QString pattern = data.toStringList().first();
        if (player!=room->getCurrent()
            && (pattern.contains("slash") || pattern.contains("Slash") || pattern == "jink")
            && room->askForSkillInvoke(player, objectName(), data)) {
            QList<int> ids = room->getNCards(2, false);
            QList<int> enabled, disabled;
            foreach (int id, ids) {
                if (Sanguosha->getCard(id)->objectName().contains(pattern))
                    enabled << id;
                else
                    disabled << id;
            }
            int id = Aocai::view(room, player, ids, enabled, disabled);
            if (id != -1) {
                const Card *card = Sanguosha->getCard(id);
                room->provide(card);
                return true;
            }
        }
        return false;
    }

    static int view(Room *room, ServerPlayer *player, QList<int> &ids, QList<int> &enabled, QList<int> &disabled)
    {
        int result = -1, index = -1;
        LogMessage log;
        log.type = "$ViewDrawPile";
        log.from = player;
        log.card_str = IntList2StringList(ids).join("+");
        room->sendLog(log, player);

        room->broadcastSkillInvoke("aocai");
        room->notifySkillInvoked(player, "aocai");
        if (enabled.isEmpty()) {
            JsonArray arg;
            arg << "." << false << JsonUtils::toJsonArray(ids);
            room->doNotify(player, QSanProtocol::S_COMMAND_SHOW_ALL_CARDS, arg);
        } else {
            room->fillAG(ids, player, disabled);
            int id = room->askForAG(player, enabled, true, "aocai");
            if (id != -1) {
                index = ids.indexOf(id);
                ids.removeOne(id);
                result = id;
            }
            room->clearAG(player);
        }

		room->returnToTopDrawPile(ids);
        if (result == -1)
            room->setPlayerFlag(player, "Global_AocaiFailed");
        else {
            LogMessage log;
            log.type = "#AocaiUse";
            log.from = player;
            log.arg = "aocai";
            log.arg2 = QString::number(index + 1);
            room->sendLog(log);
        }
        return result;
    }
};

AocaiCard::AocaiCard()
{
}

bool AocaiCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    const Card *card = NULL;
    if (!user_string.isEmpty())
        card = Sanguosha->cloneCard(user_string.split("+").first());
    return card && card->targetFilter(targets, to_select, Self) && !Self->isProhibited(to_select, card, targets);
}

bool AocaiCard::targetFixed() const
{
    if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE)
        return true;

    const Card *card = NULL;
    if (!user_string.isEmpty())
        card = Sanguosha->cloneCard(user_string.split("+").first());
    return card && card->targetFixed();
}

bool AocaiCard::targetsFeasible(const QList<const Player *> &targets, const Player *Self) const
{
    const Card *card = NULL;
    if (user_string.isEmpty())
		return true;
	else
        card = Sanguosha->cloneCard(user_string.split("+").first());
    return card && card->targetsFeasible(targets, Self);
}

const Card *AocaiCard::validateInResponse(ServerPlayer *user) const
{
    Room *room = user->getRoom();
    QList<int> ids = room->getNCards(2, false);
    QStringList names = user_string.split("+");
    //if (names.contains("slash")) names << "fire_slash" << "thunder_slash";

    QList<int> enabled, disabled;
    foreach (int id, ids) {
        const Card*c = Sanguosha->getCard(id);
		if (user->isCardLimited(c,Card::MethodResponse)){
			disabled << id;
			continue;
		}
		foreach (QString cn, names) {
			if (c->objectName().endsWith(cn)){
				enabled << id;
				break;
			}
		}
		if (enabled.contains(id)) continue;
		disabled << id;
    }

    LogMessage log;
    log.type = "#InvokeSkill";
    log.from = user;
    log.arg = "aocai";
    room->sendLog(log);

    int id = Aocai::view(room, user, ids, enabled, disabled);
    return Sanguosha->getCard(id);
}

const Card *AocaiCard::validate(CardUseStruct &cardUse) const
{
    cardUse.m_isOwnerUse = false;
    Room *room = cardUse.from->getRoom();
    QList<int> ids = room->getNCards(2, false);
    QStringList names = user_string.split("+");
    //if (names.contains("slash")) names << "fire_slash" << "thunder_slash";

    QList<int> enabled, disabled;
    foreach (int id, ids) {
        const Card*c = Sanguosha->getCard(id);
		if (cardUse.from->isLocked(c)){
			disabled << id;
			continue;
		}
		foreach (QString cn, names) {
			if (user_string.isEmpty()){
				if (c->getTypeId()==1&&c->isAvailable(cardUse.from)){
					enabled << id;
					break;
				}
			}else if (c->objectName().endsWith(cn)){
				enabled << id;
				break;
			}
		}
		if (enabled.contains(id)) continue;
		disabled << id;
    }

    LogMessage log;
    log.type = "#InvokeSkill";
    log.from = cardUse.from;
    log.arg = "aocai";
    room->sendLog(log);
    int id = Aocai::view(room, cardUse.from, ids, enabled, disabled);
	if (user_string.isEmpty()&&id>=0){
		room->setPlayerMark(cardUse.from,"aocaiId",id);
		room->askForUseCard(cardUse.from,"@@aocai","aocai0:"+Sanguosha->getCard(id)->objectName());
		return NULL;
	}
    return Sanguosha->getCard(id);
}

DuwuCard::DuwuCard()
{
    mute = true;
}

bool DuwuCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && qMax(0, to_select->getHp()) == subcardsLength() && Self->inMyAttackRange(to_select, subcards);
}

void DuwuCard::onEffect(CardEffectStruct &effect) const
{
    Room *room = effect.to->getRoom();

    if (subcards.length() <= 1)
        room->broadcastSkillInvoke("duwu", 2);
    else
        room->broadcastSkillInvoke("duwu", 1);

    room->damage(DamageStruct("duwu", effect.from, effect.to));
}

class DuwuViewAsSkill : public ViewAsSkill
{
public:
    DuwuViewAsSkill() : ViewAsSkill("duwu")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->canDiscard(player, "he") && !player->hasFlag("DuwuEnterDying");
    }

    bool viewFilter(const QList<const Card *> &, const Card *to_select) const
    {
        return !Self->isJilei(to_select);
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        DuwuCard *duwu = new DuwuCard;
        if (!cards.isEmpty())
            duwu->addSubcards(cards);
        return duwu;
    }
};

class Duwu : public TriggerSkill
{
public:
    Duwu() : TriggerSkill("duwu")
    {
        events << QuitDying;
        view_as_skill = new DuwuViewAsSkill;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        DyingStruct dying = data.value<DyingStruct>();
        if (dying.damage && dying.damage->getReason() == "duwu" && !dying.damage->chain && !dying.damage->transfer) {
            ServerPlayer *from = dying.damage->from;
            if (from && from->isAlive()) {
                room->setPlayerFlag(from, "DuwuEnterDying");
                room->loseHp(HpLostStruct(from, 1, "duwu", from));
            }
        }
        return false;
    }
};

YuanhuCard::YuanhuCard()
{
    mute = true;
    will_throw = false;
    handling_method = Card::MethodNone;
}

bool YuanhuCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *) const
{
    if (!targets.isEmpty())
        return false;

    const Card *card = Sanguosha->getCard(subcards.first());
    const EquipCard *equip = qobject_cast<const EquipCard *>(card->getRealCard());
    int equip_index = static_cast<int>(equip->location());
    return to_select->getEquip(equip_index) == NULL;
}

void YuanhuCard::onUse(Room *room, CardUseStruct &card_use) const
{
    int index = -1;
    if (card_use.to.first() == card_use.from)
        index = 5;
    else if (card_use.to.first()->getGeneralName().contains("caocao"))
        index = 4;
    else {
        const Card *card = Sanguosha->getCard(card_use.card->getSubcards().first());
        if (card->isKindOf("Weapon"))
            index = 1;
        else if (card->isKindOf("Armor"))
            index = 2;
        else if (card->isKindOf("Horse"))
            index = 3;
    }
    room->broadcastSkillInvoke("yuanhu", index);
    SkillCard::onUse(room, card_use);
}

void YuanhuCard::onEffect(CardEffectStruct &effect) const
{
    ServerPlayer *caohong = effect.from;
    Room *room = caohong->getRoom();
    room->moveCardTo(this, caohong, effect.to, Player::PlaceEquip,
        CardMoveReason(CardMoveReason::S_REASON_PUT, caohong->objectName(), "yuanhu", QString()));

    const Card *card = Sanguosha->getCard(subcards.first());

    LogMessage log;
    log.type = "$ZhijianEquip";
    log.from = effect.to;
    log.card_str = QString::number(card->getEffectiveId());
    room->sendLog(log);

    if (card->isKindOf("Weapon")) {
        QList<ServerPlayer *> targets;
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (effect.to->distanceTo(p) == 1 && caohong->canDiscard(p, "hej"))
                targets << p;
        }
        if (!targets.isEmpty()) {
            ServerPlayer *to_dismantle = room->askForPlayerChosen(caohong, targets, "yuanhu", "@yuanhu-discard:" + effect.to->objectName());
            int card_id = room->askForCardChosen(caohong, to_dismantle, "hej", "yuanhu", false, Card::MethodDiscard);
            room->throwCard(Sanguosha->getCard(card_id), to_dismantle, caohong);
        }
    } else if (card->isKindOf("Armor")) {
        effect.to->drawCards(1, "yuanhu");
    } else if (card->isKindOf("Horse")) {
        room->recover(effect.to, RecoverStruct("yuanhu", effect.from));
    }
}

class YuanhuViewAsSkill : public OneCardViewAsSkill
{
public:
    YuanhuViewAsSkill() : OneCardViewAsSkill("yuanhu")
    {
        filter_pattern = "EquipCard";
        response_pattern = "@@yuanhu";
    }

    const Card *viewAs(const Card *originalcard) const
    {
        YuanhuCard *first = new YuanhuCard;
        first->addSubcard(originalcard->getId());
        first->setSkillName(objectName());
        return first;
    }
};

class Yuanhu : public PhaseChangeSkill
{
public:
    Yuanhu() : PhaseChangeSkill("yuanhu")
    {
        view_as_skill = new YuanhuViewAsSkill;
    }

    bool onPhaseChange(ServerPlayer *target, Room *room) const
    {
        if (target->getPhase() == Player::Finish && !target->isNude())
            room->askForUseCard(target, "@@yuanhu", "@yuanhu-equip", -1, Card::MethodNone);
        return false;
    }
};

class Baobian : public TriggerSkill
{
public:
    Baobian() : TriggerSkill("baobian")
    {
        events << GameStart << HpChanged << MaxHpChanged << EventAcquireSkill << EventLoseSkill;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == EventLoseSkill) {
            if (data.toString() == objectName()) {
                QStringList baobian_skills = player->tag["BaobianSkills"].toStringList();
                QStringList detachList;
                foreach(QString skill_name, baobian_skills)
                    detachList.append("-" + skill_name);
                room->handleAcquireDetachSkills(player, detachList);
                player->tag["BaobianSkills"] = QVariant();
            }
            return false;
        } else if (triggerEvent == EventAcquireSkill) {
            if (data.toString() != objectName()) return false;
        }

        if (!player->isAlive() || !player->hasSkill(this, true)) return false;

        acquired_skills.clear();
        detached_skills.clear();
        BaobianChange(room, player, 1, "shensu");
        BaobianChange(room, player, 2, "paoxiao");
        BaobianChange(room, player, 3, "tiaoxin");
        if (!acquired_skills.isEmpty() || !detached_skills.isEmpty())
            room->handleAcquireDetachSkills(player, acquired_skills + detached_skills);
        return false;
    }

private:
    void BaobianChange(Room *room, ServerPlayer *player, int hp, const QString &skill_name) const
    {
        QStringList baobian_skills = player->tag["BaobianSkills"].toStringList();
        if (player->getHp() <= hp) {
            if (!baobian_skills.contains(skill_name)) {
                room->notifySkillInvoked(player, "baobian");
                if (player->getHp() == hp)
                    room->broadcastSkillInvoke("baobian", 4 - hp);
                acquired_skills.append(skill_name);
                baobian_skills << skill_name;
            }
        } else {
            if (baobian_skills.contains(skill_name)) {
                detached_skills.append("-" + skill_name);
                baobian_skills.removeOne(skill_name);
            }
        }
        player->tag["BaobianSkills"] = QVariant::fromValue(baobian_skills);
    }

    mutable QStringList acquired_skills, detached_skills;
};

class Dianhu : public TriggerSkill
{
public:
    Dianhu() : TriggerSkill("dianhu")
    {
        events << Damage << HpRecover;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == Damage) {
            DamageStruct damage = data.value<DamageStruct>();
            if (damage.to->isDead() || !damage.from->hasSkill(this) || damage.damage <= 0) return false;
            ServerPlayer *target = damage.from->tag["DianhuTarget"].value<ServerPlayer *>();
            if (target && target->isAlive() && target == damage.to) {
                room->sendCompulsoryTriggerLog(damage.from, objectName(), true, true);
                damage.from->drawCards(1, objectName());
            }
        } else {
            RecoverStruct recover = data.value<RecoverStruct>();
            if (recover.recover <= 0) return false;
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (player->isDead()) return false;
                if (!p->hasSkill(this) || p->isDead()) continue;
                ServerPlayer *target = p->tag["DianhuTarget"].value<ServerPlayer *>();
                if (target && target->isAlive() && target == player) {
                    room->sendCompulsoryTriggerLog(p, objectName(), true, true);
                    p->drawCards(1, objectName());
                }
            }
        }
        return false;
    }
};

class DianhuTarget : public GameStartSkill
{
public:
    DianhuTarget() : GameStartSkill("#dianhu-target")
    {
        frequency = Compulsory;
    }

    void onGameStart(ServerPlayer *player) const
    {
        Room *room = player->getRoom();
        ServerPlayer *target = room->askForPlayerChosen(player, room->getOtherPlayers(player), "dianhu", "@dianhu-choose", false, true);
        room->broadcastSkillInvoke("dianhu");
        player->tag["DianhuTarget"] = QVariant::fromValue(target);
        room->addPlayerMark(target, "&dianhu");
    }
};

JianjiCard::JianjiCard()
{
}

void JianjiCard::onEffect(CardEffectStruct &effect) const
{
    QList<int> ids = effect.to->drawCardsList(1, "jianji");
    if (ids.isEmpty()) return;
    if (effect.to->isDead()) return;

    Room *room = effect.from->getRoom();
    int id = ids.first();
    if (room->getCardPlace(id) != Player::PlaceHand || room->getCardOwner(id) != effect.to) return;

    const Card *card = Sanguosha->getCard(id);
    if (!effect.to->canUse(card)) return;

    room->addPlayerMark(effect.to, "jianji_id-PlayClear", id + 1);
    room->askForUseCard(effect.to, "@@jianji", "@jianji:" + card->objectName());
    room->setPlayerMark(effect.to, "jianji_id-PlayClear", 0);
}

class Jianji : public ZeroCardViewAsSkill
{
public:
    Jianji() : ZeroCardViewAsSkill("jianji")
    {
        response_pattern = "@@jianji";
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("JianjiCard");
    }

    const Card *viewAs() const
    {
        QString pattern = Sanguosha->currentRoomState()->getCurrentCardUsePattern();
        if (pattern == "@@jianji") {
            int id = Self->getMark("jianji_id-PlayClear") - 1;
            if (id < 0) return NULL;
            const Card *card = Sanguosha->getEngineCard(id);
            return card;
        }
        return new JianjiCard;
    }
};

class Dujin : public DrawCardsSkill
{
public:
    Dujin() : DrawCardsSkill("dujin")
    {
        frequency = Frequent;
    }

    int getDrawNum(ServerPlayer *player, int n) const
    {
        if (player->askForSkillInvoke(this)) {
            player->getRoom()->broadcastSkillInvoke(objectName());
            return n + player->getEquips().length() / 2 + 1;
        } else
            return n;
    }
};

ZiyuanCard::ZiyuanCard()
{
    will_throw = false;
    handling_method = Card::MethodNone;
}

void ZiyuanCard::onEffect(CardEffectStruct &effect) const
{
    Room *room = effect.from->getRoom();
    CardMoveReason reason(CardMoveReason::S_REASON_GIVE, effect.from->objectName(), effect.to->objectName(), "ziyuan", QString());
    room->obtainCard(effect.to, this, reason, true);

    if (effect.to->isAlive())
        room->recover(effect.to, RecoverStruct("ziyuan", effect.from));
}

class Ziyuan : public ViewAsSkill
{
public:
    Ziyuan() : ViewAsSkill("ziyuan")
    {
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        if (to_select->isEquipped()) return false;
        int n = to_select->getNumber();
        int num = 0;
        foreach (const Card *c, selected) {
            num = num + c->getNumber();
        }
        return num + n <= 13;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("ZiyuanCard");
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (cards.isEmpty())
            return NULL;
        int num = 0;
        foreach (const Card *c, cards) {
            num = num + c->getNumber();
        }
        if (num != 13) return NULL;

        ZiyuanCard *card = new ZiyuanCard;
        card->addSubcards(cards);
        return card;
    }
};

class Jugu : public GameStartSkill
{
public:
    Jugu() : GameStartSkill("jugu")
    {
        frequency = Compulsory;
    }

    void onGameStart(ServerPlayer *player) const
    {
        Room *room = player->getRoom();
        int n = player->getMaxHp();
        if (n <= 0) return;
        room->sendCompulsoryTriggerLog(player, objectName(), true, true);
        player->drawCards(n, objectName());
    }
};

class JuguMax : public MaxCardsSkill
{
public:
    JuguMax() : MaxCardsSkill("#jugu-max")
    {
    }

    int getExtra(const Player *target) const
    {
        if (target->hasSkill("jugu"))
            return target->getMaxHp();
        return 0;
    }
};

class Yuanzi : public PhaseChangeSkill
{
public:
    Yuanzi() : PhaseChangeSkill("yuanzi")
    {
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive() && target->getPhase() == Player::Start;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (player->isDead()) return false;
            if (p->isDead() || !p->hasSkill(this) || p->isKongcheng() || p->getMark("yuanzi_used_lun") > 0) continue;
            if (!p->askForSkillInvoke(this, player)) continue;
            p->peiyin(this);
            DummyCard *hand = p->wholeHandCards();
            room->giveCard(p, player, hand, objectName());
            delete hand;
            room->addPlayerMark(p, "yuanzi_used_lun");
            if (room->hasCurrent())
                room->addPlayerMark(p, "yuanzi_" + player->objectName() + "-Clear");
        }
        return false;
    }
};

class YuanziDraw : public TriggerSkill
{
public:
    YuanziDraw() : TriggerSkill("#yuanzi")
    {
        events << Damage;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (!room->hasCurrent()) return false;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (player->isDead()) return false;
            if (p->isDead()) continue;
            int mark = p->getMark("yuanzi_" + player->objectName() + "-Clear");
            if (mark <= 0) continue;
            for (int i = 0; i < mark; i++) {
                if (p->isDead() || player->isDead()) break;
                if (player->getHandcardNum() < p->getHandcardNum()) break;
                if (!p->askForSkillInvoke("yuanzi", "draw")) break;
                p->peiyin("yuanzi");
                p->drawCards(2, "yuanzi");
            }
        }
        return false;
    }
};

class Liejie : public MasochismSkill
{
public:
    Liejie() : MasochismSkill("liejie")
    {
    }

    void onDamaged(ServerPlayer *player, const DamageStruct &damage) const
    {
        Room *room = player->getRoom();
        const Card *c = room->askForDiscard(player, objectName(), 3, 1, true, true, "@liejie-discard");
        if (!c) return;
        player->drawCards(c->subcardsLength(), objectName());
        ServerPlayer *from = damage.from;
        if (!from || from->isDead() || !player->canDiscard(from, "he")) return;

        int red = 0;
        foreach (int id, c->getSubcards()) {
            if (Sanguosha->getCard(id)->isRed())
                red++;
        }
        if (red == 0) return;

        QList<int> cards;

        for (int i = 0; i < red; ++i) {
            if(from->getCardCount()<=i) break;
			int id = room->askForCardChosen(player, from, "he", objectName(), false, Card::MethodDiscard, cards, true);
            if (id < 0) break;
            cards << id;
        }

        if (cards.isEmpty()) return;
        DummyCard dummy(cards);
        room->throwCard(&dummy, from, player);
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

void XingguCard::onEffect(CardEffectStruct &effect) const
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
        //filter_pattern = ".|.|.|xinggu";  //����ͨ�����������м֡�����ӷ�װ���ƣ�����bug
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

class OLDuanbing : public TriggerSkill
{
public:
    OLDuanbing() : TriggerSkill("olduanbing")
    {
        events << TargetSpecified << CardUsed;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("Slash")) return false;
        if (event == CardUsed) {
            QList<ServerPlayer *> targets;
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (!player->canSlash(p, use.card, false) || player->distanceTo(p) != 1 || use.to.contains(p)) continue;
                targets << p;
            }
            ServerPlayer *to = room->askForPlayerChosen(player, targets, objectName(), "@olduanbing-target", true);
            if (!to) return false;

            LogMessage log;
            log.type = "#QiaoshuiAdd";
            log.from = player;
            log.to << to;
            log.card_str = use.card->toString();
            log.arg = "olduanbing";
            room->sendLog(log);
            room->notifySkillInvoked(player, objectName());
            int index = qrand() % 2 + 1;
            if (player->getGeneralName().contains("heqi") || (!player->getGeneralName().contains("dingfeng") && player->getGeneral2Name().contains("heqi")))
                index = 3;
            room->broadcastSkillInvoke(objectName(), index);
            room->doAnimate(QSanProtocol::S_ANIMATE_INDICATE, player->objectName(), to->objectName());

            use.to << to;
            room->sortByActionOrder(use.to);
            data = QVariant::fromValue(use);
        } else {
            bool trigger = false;
			QVariantList jink_list = player->tag["Jink_" + use.card->toString()].toList();
            for (int i = 0; i < use.to.length(); i++) {
                if (jink_list.at(i).toInt() == 1 && player->distanceTo(use.to.at(i)) == 1){
                    jink_list.replace(i, QVariant(2));
					if(trigger) continue;
					room->sendCompulsoryTriggerLog(player, objectName(), true, true);
					trigger = true;
				}
            }
            player->tag["Jink_" + use.card->toString()] = jink_list;
        }
        return false;
    }
};

OLFenxunCard::OLFenxunCard()
{
}

void OLFenxunCard::onEffect(CardEffectStruct &effect) const
{
    Room *room = effect.from->getRoom();
    room->setPlayerMark(effect.from, effect.to->objectName()+"olfenxunbf-Clear", 1);
    QStringList targets = effect.from->tag["olfenxun_targets"].toStringList();
    if (targets.contains(effect.to->objectName())) return;
    targets << effect.to->objectName();
    effect.from->tag["olfenxun_targets"] = targets;
}

class OLFenxunVS : public ZeroCardViewAsSkill
{
public:
    OLFenxunVS() :ZeroCardViewAsSkill("olfenxun")
    {
    }

    const Card *viewAs() const
    {
        return new OLFenxunCard;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("OLFenxunCard");
    }
};

class OLFenxun : public TriggerSkill
{
public:
    OLFenxun() : TriggerSkill("olfenxun")
    {
        events << EventPhaseChanging << DamageDone;
        view_as_skill = new OLFenxunVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if(event==DamageDone){
			DamageStruct damage = data.value<DamageStruct>();
			if (!damage.from) return false;
			room->addPlayerMark(damage.from, "olduanbing_did_damage" + damage.to->objectName() + "-Clear");
		}else if (data.value<PhaseChangeStruct>().to == Player::NotActive){
			QStringList targets = player->tag["olfenxun_targets"].toStringList();
			player->tag.remove("olfenxun_targets");
	
			bool log = true;
			foreach (QString name, targets) {
				if (player->isDead()) break;
				if (player->getMark("olduanbing_did_damage" + name + "-Clear") > 0) continue;
				if (log) {
					log = false;
					room->sendCompulsoryTriggerLog(player, objectName(), true, true);
				}
				room->askForDiscard(player, objectName(), 1, 1, false, true);
			}
		}
        return false;
    }
};

class OLFenxunBf : public DistanceSkill
{
public:
    OLFenxunBf() : DistanceSkill("#olfenxunbf")
    {
    }

    int getFixed(const Player *from, const Player *to) const
    {
        if (from->hasSkill(this)&&from->getMark(to->objectName()+"olfenxunbf-Clear")>0)
            return 1;
        return 0;
    }
};

class NewZhendu : public PhaseChangeSkill
{
public:
    NewZhendu() : PhaseChangeSkill("newzhendu")
    {
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Play)
            return false;

        foreach (ServerPlayer *hetaihou, room->getAllPlayers()) {
            if (!TriggerSkill::triggerable(hetaihou))
                continue;

            if (!hetaihou->isAlive() || !hetaihou->canDiscard(hetaihou, "h"))
                continue;
            if (room->askForCard(hetaihou, ".", "@newzhendu-discard:" + player->objectName(), QVariant::fromValue(player), objectName())) {
                Analeptic *analeptic = new Analeptic(Card::NoSuit, 0);
                analeptic->setSkillName("_newzhendu");
		        		analeptic->deleteLater();
                room->useCard(CardUseStruct(analeptic, player, QList<ServerPlayer *>()), true);
                if (player != hetaihou && player->isAlive())
                    room->damage(DamageStruct(objectName(), hetaihou, player));
            }
        }
        return false;
    }
};

class NewQiluan : public TriggerSkill
{
public:
    NewQiluan() : TriggerSkill("newqiluan")
    {
        events << Death << EventPhaseChanging;
        frequency = Frequent;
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
            if (!room->hasCurrent()) return false;
            ServerPlayer *killer = death.damage ? death.damage->from : NULL;
            foreach (ServerPlayer *p, room->getAllPlayers(true)) {
                int n = 1;
                if (killer && killer == p)
                    n = 3;
                p->addMark("newqiluan-Clear", n);
            }
        } else {
            if (!room->hasCurrent()) return false;
            PhaseChangeStruct change = data.value<PhaseChangeStruct>();
            if (change.to == Player::NotActive) {
                foreach (ServerPlayer *p, room->getAllPlayers()) {
                    if (p->isAlive() && p->getMark("newqiluan-Clear") > 0 && p->hasSkill(this) && p->askForSkillInvoke(this)) {
                        room->broadcastSkillInvoke(objectName());
                        p->drawCards(p->getMark("newqiluan-Clear"), objectName());
                    }
                }
            }
        }
        return false;
    }
};




OLXhccPackage::OLXhccPackage()
: Package("OLXhcc")
{
    General *liuxie = new General(this, "liuxie*xh_tianji", "qun", 3);
    liuxie->addSkill("tianming");
    liuxie->addSkill("mizhao");

    General *caoang = new General(this, "caoang*xh_tianji", "wei"); // SP 026
    caoang->addSkill(new Kangkai);

    General *ol_sunhao = new General(this, "ol_sunhao$*xh_tianji", "wu", 5);
    ol_sunhao->addSkill("tenyearcanshi");
    ol_sunhao->addSkill("chouhai");
    ol_sunhao->addSkill("guiming");

    General *new_sphetaihou = new General(this, "new_sphetaihou", "qun", 3, false);
    new_sphetaihou->addSkill(new NewZhendu);
    new_sphetaihou->addSkill(new NewQiluan);

    General *sunluyu = new General(this, "sunluyu*xh_tianji", "wu", 3, false); // SP 034
    sunluyu->addSkill(new Meibu);
    sunluyu->addSkill(new Mumu);

    General *caosong = new General(this, "caosong*xh_tianji", "wei", 3);
    caosong->addSkill(new Lilu);
    caosong->addSkill(new Yizhengc);
    caosong->addSkill(new YizhengcEffect);
    related_skills.insertMulti("yizhengc", "#yizhengc");
    addMetaObject<LiluCard>();

    General *liuqi = new General(this, "liuqi*xh_tianji", "qun", 3);
    liuqi->addSkill(new Wenji);
    liuqi->addSkill(new Tunjiang);

    General *bianfuren = new General(this, "bianfuren*xh_tianji", "wei", 3, false);
    bianfuren->addSkill(new Wanwei);
    bianfuren->addSkill(new Yuejian);

    General *liubian = new General(this, "liubian$*xh_tianji", "qun", 3);
    liubian->addSkill(new Shiyuan);
    liubian->addSkill(new SpDushi);
    liubian->addSkill(new SpDushiDying);
    liubian->addSkill(new SpDushiPro);
    liubian->addSkill(new Skill("yuwei$", Skill::Compulsory));
    related_skills.insertMulti("spdushi", "#spdushi-dying");
    related_skills.insertMulti("spdushi", "#spdushi-pro");

    General *qinghegongzhu = new General(this, "qinghegongzhu*xh_tianji", "wei", 3, false);
    qinghegongzhu->addSkill(new Zengou);
    qinghegongzhu->addSkill(new Zhangji);
    related_skills.insertMulti("zhangji", "#zhongzuo-record");

    General *tangji = new General(this, "tangji*xh_tianji", "qun", 3, false);
    tangji->addSkill(new Kangge);
    tangji->addSkill(new Jielie);

    General *liuhong = new General(this, "liuhong*xh_tianji", "qun", 4);
    liuhong->addSkill(new Yujue);
    liuhong->addSkill(new Tuxing);
    liuhong->addRelateSkill("zhihu");
    addMetaObject<YujueCard>();

    General *tengfanglan = new General(this, "tengfanglan*xh_tianji", "wu", 3, false);
    tengfanglan->addSkill(new Luochong);
    tengfanglan->addSkill(new LuochongClear);
    tengfanglan->addSkill(new FakeMoveSkill("luochong"));
    tengfanglan->addSkill(new Aicheng);
    related_skills.insertMulti("luochong", "#luochong");
    related_skills.insertMulti("luochong", "#luochong-fake-move");

    General *ruiji = new General(this, "ruiji*xh_tianji", "wu", 3, false);
    ruiji->addSkill(new Qiaoli);
    ruiji->addSkill(new Qingliang);
	
    General *yangxiu = new General(this, "yangxiu*xh_sibi", "wei", 3); // SP 001
    yangxiu->addSkill(new Jilei);
    yangxiu->addSkill(new JileiClear);
    yangxiu->addSkill(new Danlao);
    related_skills.insertMulti("jilei", "#jilei-clear");

    General *chengyu = new General(this, "chengyu*xh_sibi", "wei", 3);
    chengyu->addSkill(new Shefu);
    chengyu->addSkill(new ShefuCancel);
    chengyu->addSkill(new Benyu);
    related_skills.insertMulti("shefu", "#shefu-cancel");
    addMetaObject<ShefuCard>();

    General *sp_zhugejin = new General(this, "sp_zhugejin*xh_sibi", "wu", 3, true, true); // SP 027
    sp_zhugejin->addSkill("hongyuan");
    sp_zhugejin->addSkill("huanshi");
    sp_zhugejin->addSkill("mingzhe");

    General *chenlin = new General(this, "chenlin*xh_sibi", "wei", 3); // SP 020
    chenlin->addSkill(new Bifa);
    chenlin->addSkill(new Songci);
    addMetaObject<BifaCard>();
    addMetaObject<SongciCard>();

    General *shixie = new General(this, "shixie*xh_sibi", "qun", 3);
    shixie->addSkill(new Biluan);
    shixie->addSkill(new BiluanDist);
    shixie->addSkill(new Lixia);
    shixie->addSkill(new LixiaDist);
    related_skills.insertMulti("biluan", "#biluan-dist");
    related_skills.insertMulti("lixia", "#lixia-dist");

    General *new_maliang = new General(this, "new_maliang*xh_sibi", "shu", 3);
    new_maliang->addSkill(new Zishu);
    new_maliang->addSkill(new ZishuGet);
    new_maliang->addSkill(new Yingyuan);
    related_skills.insertMulti("zishu", "#zishu-get");

    General *simalang = new General(this, "simalang*xh_sibi", "wei", 3); // SP 040
    simalang->addSkill(new Quji);
    simalang->addSkill(new Junbing);
    addMetaObject<QujiCard>();

    General *buzhi = new General(this, "buzhi*xh_sibi", "wu", 3);
    buzhi->addSkill(new Hongde);
    buzhi->addSkill(new Dingpan);
    addMetaObject<DingpanCard>();

    General *dongyun = new General(this, "dongyun*xh_sibi", "shu", 3);
    dongyun->addSkill(new Bingzheng);
    dongyun->addSkill(new Sheyan);
    dongyun->addSkill(new SheyanTargetMod);
    related_skills.insertMulti("sheyan", "#sheyan-target");

    General *kanze = new General(this, "kanze*xh_sibi", "wu", 3);
    kanze->addSkill(new Xiashu);
    kanze->addSkill(new Kuanshi("kuanshi"));
    kanze->addSkill(new KuanshiMark("kuanshi"));
    kanze->addSkill(new KuanshiEffect);
    related_skills.insertMulti("kuanshi", "#kuanshi-mark");
    related_skills.insertMulti("kuanshi", "#kuanshi-effect");

    General *tenyear_kanze = new General(this, "tenyear_kanze*xh_sibi", "wu", 3);
    tenyear_kanze->addSkill("xiashu");
    tenyear_kanze->addSkill(new Kuanshi("tenyearkuanshi"));
    tenyear_kanze->addSkill(new KuanshiMark("tenyearkuanshi"));
    tenyear_kanze->addSkill(new TenyearKuanshiEffect);
    related_skills.insertMulti("tenyearkuanshi", "#tenyearkuanshi-mark");
    related_skills.insertMulti("tenyearkuanshi", "#tenyearkuanshi-effect");

    General *xizhicai = new General(this, "xizhicai*xh_sibi", "wei", 3);
    xizhicai->addSkill("tiandu");
    xizhicai->addSkill(new Xianfu);
    xizhicai->addSkill(new Chouce);
    related_skills.insertMulti("xianfu", "#xianfu-target");
    related_skills.insertMulti("chouce", "#chouce-judge");

    General *sunqian = new General(this, "sunqian*xh_sibi", "shu", 3);
    sunqian->addSkill(new Qianya);
    sunqian->addSkill(new Shuomeng);

    General *wangcan = new General(this, "wangcan*xh_sibi", "qun", 3);
    wangcan->addSkill(new Sanwen);
    wangcan->addSkill(new Qiai);
    wangcan->addSkill(new Denglou);
    addMetaObject<DenglouCard>();

    General *lvqian = new General(this, "lvqian*xh_sibi", "wei", 4);
    lvqian->addSkill(new Weilu);
    lvqian->addSkill(new Zengdao);
    addMetaObject<ZengdaoCard>();
    addMetaObject<ZengdaoRemoveCard>();

    General *shenpei = new General(this, "shenpei*xh_sibi", "qun", 3);
    shenpei->addSkill(new Gangzhi);
    shenpei->addSkill(new Beizhan);
    shenpei->addSkill(new BeizhanPro);
    related_skills.insertMulti("beizhan", "#beizhan-prohibit");

    General *xunchen = new General(this, "xunchen*xh_sibi", "qun", 3);
    xunchen->addSkill(new Fenglve);
    xunchen->addSkill(new Moushi);
    addMetaObject<FenglveCard>();
    addMetaObject<MoushiCard>();

    General *jianggan = new General(this, "jianggan*xh_sibi", "wei", 3);
    jianggan->addSkill(new Weicheng);
    jianggan->addSkill(new Daoshu);
    addMetaObject<DaoshuCard>();

    General *sunshao = new General(this, "sunshao*xh_sibi", "wu", 3);
    sunshao->addSkill(new Bizheng);
    sunshao->addSkill(new Yidian);
    sunshao->addSkill(new YidianTargetMod);
    related_skills.insertMulti("yidian", "#yidian-target");

    General *lvkai = new General(this, "lvkai*xh_sibi", "shu", 3);
    lvkai->addSkill(new Tunan);
    lvkai->addSkill(new TunanTargetMod);
    lvkai->addSkill(new Bijing);
    related_skills.insertMulti("tunan", "#tunan-target");
    addMetaObject<TunanCard>();

    General *yanjun = new General(this, "yanjun*xh_sibi", "wu", 3);
    yanjun->addSkill(new Guanchao);
    yanjun->addSkill(new Xunxian);

    General *panjun = new General(this, "panjun*xh_sibi", "wu", 3);
    panjun->addSkill(new Guanwei);
    panjun->addSkill(new Gongqing);

    General *duxi = new General(this, "duxi*xh_sibi", "wei", 3);
    duxi->addSkill(new Quxi);
    duxi->addSkill(new QuxiDraw);
    duxi->addSkill(new Bixiong);
    duxi->addSkill(new BixiongClear);
    duxi->addSkill(new BixiongProhibit);
    related_skills.insertMulti("quxi", "#quxi");
    related_skills.insertMulti("bixiong", "#bixiong-clear");
    related_skills.insertMulti("bixiong", "#bixiong-prohibit");
    addMetaObject<QuxiCard>();

    General *ol_wangyun = new General(this, "ol_wangyun*xh_sibi", "qun", 4);
    ol_wangyun->addSkill(new OLLianji);
    ol_wangyun->addSkill(new OLMoucheng);
    ol_wangyun->addSkill(new OLMouchengUse);
    ol_wangyun->addRelateSkill("tenyearjingong");
    related_skills.insertMulti("olmoucheng", "#olmoucheng-use");
    addMetaObject<OLLianjiCard>();

    General *ol_yangyi = new General(this, "ol_yangyi*xh_sibi", "shu", 3);
    ol_yangyi->addSkill(new Juanxia("juanxia"));
    ol_yangyi->addSkill(new JuanxiaSlash("juanxia"));
    ol_yangyi->addSkill(new Dingcuo);
    related_skills.insertMulti("juanxia", "#juanxia-slash");

    General *xinpi = new General(this, "xinpi*xh_sibi", "wei", 3);
    xinpi->addSkill(new Chijie);
    xinpi->addSkill(new Yinju);
    addMetaObject<YinjuCard>();

    General *ol_chendeng = new General(this, "ol_chendeng*xh_sibi", "qun", 4);
    ol_chendeng->addSkill(new OLFengji);
    ol_chendeng->addSkill(new OLFengjiDraw);
    ol_chendeng->addSkill(new OLFengjiTargetMod);
    related_skills.insertMulti("olfengji", "#olfengji-draw");
    related_skills.insertMulti("olfengji", "#olfengji-target");

    General *jin_yanghu = new General(this, "jin_yanghu*xh_sibi", "jin", 4);
    jin_yanghu->addSkill(new JinHuaiyuan);
    jin_yanghu->addSkill(new JinHuaiyuanDeath);
    jin_yanghu->addSkill(new JinHuaiyuanKeep);
    jin_yanghu->addSkill(new JinHuaiyuanAttack);
    jin_yanghu->addSkill(new JinChongxin);
    jin_yanghu->addSkill(new JinDezhang);
    related_skills.insertMulti("jinhuaiyuan", "#jinhuaiyuan");
    related_skills.insertMulti("jinhuaiyuan", "#jinhuaiyuan-keep");
    related_skills.insertMulti("jinhuaiyuan", "#jinhuaiyuan-attack");
    addMetaObject<JinChongxinCard>();
	skills << new JinWeishu;

    General *dongzhao = new General(this, "dongzhao*xh_sibi", "wei", 3);
    dongzhao->addSkill(new Xianlve);
    dongzhao->addSkill(new XianlveEffect);
    dongzhao->addSkill(new Zaowang);
    related_skills.insertMulti("xianlve", "#xianlve-effect");
    addMetaObject<ZaowangCard>();

    General *sp_yiji = new General(this, "sp_yiji*xh_sibi", "shu", 3);
    sp_yiji->addSkill(new Jijie);
    sp_yiji->addSkill(new Jiyuan);
    addMetaObject<JijieCard>();

    General *mamidi = new General(this, "mamidi*xh_sibi", "qun", 6);
    mamidi->setStartHp(4);
    mamidi->addSkill(new Bingjie);
    mamidi->addSkill(new BingjieEffect);
    mamidi->addSkill(new Zhengding);
    related_skills.insertMulti("bingjie", "#bingjie");

    General *jin_zhanghua = new General(this, "jin_zhanghua*xh_sibi", "jin", 3);
    jin_zhanghua->addSkill(new JinBihun);
    jin_zhanghua->addSkill(new JinJianhe);
    jin_zhanghua->addSkill(new JinChuanwu);
    jin_zhanghua->addSkill(new JinChuanwuSkill);
    addMetaObject<JinJianheCard>();

    General *yanpu = new General(this, "yanpu*xh_sibi", "qun", 3);
    yanpu->addSkill(new Huantu);
    yanpu->addSkill(new Bihuo);
    yanpu->addSkill(new BihuoDistance);
    related_skills.insertMulti("bihuo", "#bihuo");

    General *sp_panfeng = new General(this, "sp_panfeng*xh_tianzhu", "qun", 4, true); // SP 029
    sp_panfeng->addSkill("kuangfu");

    General *ol_zhugedan = new General(this, "ol_zhugedan*xh_tianzhu", "wei", 4);
    ol_zhugedan->addSkill("gongao");
    ol_zhugedan->addSkill(new OLJuyi);
	skills << new OLWeizhong;

    General *yanbaihu = new General(this, "yanbaihu*xh_tianzhu", "qun", 4);
    yanbaihu->addSkill(new Zhidao);
    yanbaihu->addSkill(new ZhidaoPro);
    yanbaihu->addSkill(new SpJili);
    related_skills.insertMulti("zhidao", "#zhidao-pro");

    General *sp_zhangji = new General(this, "sp_zhangji*xh_tianzhu", "qun", 4);
    sp_zhangji->addSkill(new Lveming);
    sp_zhangji->addSkill(new Tunjun);
    addMetaObject<LvemingCard>();
    addMetaObject<TunjunCard>();

    General *lijue = new General(this, "lijue*xh_tianzhu", "qun", 6, true, false, false, 4);
    lijue->addSkill(new Langxi);
    lijue->addSkill(new Yisuan);

    General *guosi = new General(this, "guosi*xh_tianzhu", "qun", 4);
    guosi->addSkill(new Tanbei);
    guosi->addSkill(new TanbeiTargetMod);
    guosi->addSkill(new TanbeiPro);
    guosi->addSkill(new Sidao);
    guosi->addSkill(new SidaoTargetMod);
    related_skills.insertMulti("tanbei", "#tanbei-target");
    related_skills.insertMulti("tanbei", "#tanbei-pro");
    related_skills.insertMulti("sidao", "#sidao-target");
    addMetaObject<TanbeiCard>();
    addMetaObject<SidaoCard>();

    General *ol_fanchou = new General(this, "ol_fanchou*xh_tianzhu", "qun", 4);
    ol_fanchou->addSkill(new Xingluan("olxingluan"));

    General *ol_tadun = new General(this, "ol_tadun*xh_tianzhu", "qun", 4);
    ol_tadun->addSkill(new OLLuanzhan);
    ol_tadun->addSkill(new OLLuanzhanTargetMod);
    related_skills.insertMulti("olluanzhan", "#olluanzhan-target");
    related_skills.insertMulti("olluanzhan", "#luanzhan-mark");
    addMetaObject<OLLuanzhanCard>();

    General *wutugu = new General(this, "wutugu*xh_tianzhu", "qun", 15);
    wutugu->addSkill(new Ranshang);
    wutugu->addSkill(new Hanyong);

    General *shamoke = new General(this, "shamoke*xh_tianzhu", "shu", 4);
    shamoke->addSkill(new Jili);

    General *huangzu = new General(this, "huangzu*xh_tianzhu", "qun", 4);
    huangzu->addSkill(new Wangong);
    huangzu->addSkill(new WangongRecord);
    huangzu->addSkill(new WangongTargetMod);
    related_skills.insertMulti("wangong", "#wangong-record");
    related_skills.insertMulti("wangong", "#wangong-target");

    General *gaogan = new General(this, "gaogan*xh_tianzhu", "qun", 4);
    gaogan->addSkill(new Juguan);
    addMetaObject<JuguanCard>();

    General *tenyear_dingyuan = new General(this, "tenyear_dingyuan*xh_tianzhu", "qun", 4);
    tenyear_dingyuan->addSkill(new Cixiao);
    tenyear_dingyuan->addSkill(new CixiaoSkill);
    tenyear_dingyuan->addSkill(new Xianshuai);
    tenyear_dingyuan->addSkill(new XianshuaiRecord);
    tenyear_dingyuan->addRelateSkill("panshi");
    related_skills.insertMulti("cixiao", "#cixiao-skill");
    related_skills.insertMulti("xianshuai", "#xianshuai");
    addMetaObject<CixiaoCard>();
	skills << new Panshi;


    General *fanjiangzhangda = new General(this, "fanjiangzhangda*xh_tianzhu", "wu", 4);
    fanjiangzhangda->addSkill(new Yuanchou);
    fanjiangzhangda->addSkill(new Juesheng);
    fanjiangzhangda->addSkill(new JueshengRecord);
    related_skills.insertMulti("juesheng", "#juesheng");

    General *liangxing = new General(this, "liangxing*xh_tianzhu", "qun", 4);
    liangxing->addSkill(new Lulve);
    liangxing->addSkill(new Zhuixi);

    General *ahuinan = new General(this, "ahuinan*xh_tianzhu", "qun", 4);
    ahuinan->addSkill(new Jueman);
    ahuinan->addSkill(new JuemanRecord);

    General *lingju = new General(this, "lingju*xh_nvshi", "qun", 3, false);
    lingju->addSkill("jieyuan");
    lingju->addSkill("fenxin");

    General *ol_xingcai = new General(this, "ol_xingcai", "shu", 3, false);
    ol_xingcai->addSkill(new OlShenxian);
    ol_xingcai->addSkill("qiangwu");

    General *mayl = new General(this, "mayunlu", "shu", 4, false);
    mayl->addSkill("mashu");
    mayl->addSkill(new Fengpo);
    mayl->addSkill(new FengpoRecord);
    related_skills.insertMulti("fengpo", "#fengpo-record");

    General *ol_erqiao = new General(this, "ol_erqiao*xh_nvshi", "wu", 3, false);
    ol_erqiao->addSkill("olxingwu");
    ol_erqiao->addSkill("olluoyan");
    ol_erqiao->addRelateSkill("oltianxiang");
    ol_erqiao->addRelateSkill("liuli");

    General *dongbai = new General(this, "dongbai*xh_nvshi", "qun", 3, false);
    dongbai->addSkill(new Lianzhu("lianzhu"));
    dongbai->addSkill(new Xiahui("xiahui"));
    dongbai->addSkill(new XiahuiClear("xiahui"));
    related_skills.insertMulti("xiahui", "#xiahui-clear");
    addMetaObject<LianzhuCard>();
    addMetaObject<TenyearLianzhuCard>();
	skills << new Lianzhu("tenyearlianzhu") << new Xiahui("tenyearxiahui") << new XiahuiClear("tenyearxiahui");
    related_skills.insertMulti("tenyearxiahui", "#tenyearxiahui-clear");
    related_skills.insertMulti("tenyearxiahui", "#tenyearxiahui-move");

    General *ol_zhaoxiang = new General(this, "ol_zhaoxiang*xh_nvshi", "shu", 4, false);
    ol_zhaoxiang->addSkill("olfanghun");
    ol_zhaoxiang->addSkill("olfuhan");

    General *second_huaman = new General(this, "second_huaman*xh_nvshi", "shu", 3, false);
    second_huaman->addSkill("spmanyi");
    second_huaman->addSkill(new SecondMansi);
    second_huaman->addSkill(new SecondSouying);
    second_huaman->addSkill(new SecondSouyingRecord);
    second_huaman->addSkill(new SecondZhanyuan);
    second_huaman->addSkill(new ZhanyuanRecord("secondzhanyuan"));
    second_huaman->addRelateSkill("secondxili");
    related_skills.insertMulti("secondsouying", "#secondsouying-record");
    related_skills.insertMulti("secondzhanyuan", "#secondzhanyuan");

    General *huaman = new General(this, "huaman*xh_nvshi", "shu", 3, false);
    huaman->addSkill(new SpManyi);
    huaman->addSkill(new Mansi);
    huaman->addSkill(new Souying);
    huaman->addSkill(new Zhanyuan);
    huaman->addSkill(new ZhanyuanRecord("zhanyuan"));
    huaman->addRelateSkill("xili");
    related_skills.insertMulti("zhanyuan", "#zhanyuan");
    addMetaObject<SecondMansiCard>();
	skills << new Xili << new SecondXili;

    General *yangwan = new General(this, "yangwan*xh_nvshi", "shu", 3, false);
    yangwan->addSkill(new Youyan);
    yangwan->addSkill(new Zhuihuan);
    yangwan->addSkill(new ZhuihuanEffect);
    related_skills.insertMulti("zhuihuan", "#zhuihuan");

    General *jin_guohuai = new General(this, "jin_guohuai*xh_nvshi", "jin", 3, false);
    jin_guohuai->addSkill(new JinZhefu);
    jin_guohuai->addSkill(new JinYidu);
    jin_guohuai->addSkill(new FakeMoveSkill("jinyidu"));
    related_skills.insertMulti("jinyidu", "#jinyidu-fake-move");

    General *zhanglu = new General(this, "zhanglu*xh_shaowei", "qun", 3);
    zhanglu->addSkill(new Yishe);
    zhanglu->addSkill(new Bushi);
    zhanglu->addSkill(new Midao);
    addMetaObject<MidaoCard>();
    addMetaObject<BushiCard>();

    General *new_zhangbao = new General(this, "new_zhangbao*xh_shaowei", "qun", 3);
    new_zhangbao->addSkill(new NewZhoufu("newzhoufu"));
    new_zhangbao->addSkill(new NewZhoufuRecord);
    new_zhangbao->addSkill(new NewYingbing);
    related_skills.insertMulti("newzhoufu", "#newzhoufu-record");
    addMetaObject<NewZhoufuCard>();
    addMetaObject<TenyearZhoufuCard>();
	skills << new NewZhoufu("tenyearzhoufu");

    General *beimihu = new General(this, "beimihu*xh_shaowei", "qun", 3, false);
    beimihu->addSkill(new Zongkui);
    beimihu->addSkill(new Guju);
    beimihu->addSkill(new Baijia);
    beimihu->addSkill(new BaijiaRecord);
    beimihu->addRelateSkill("spcanshi");
    related_skills.insertMulti("baijia", "#baijia");
    related_skills.insertMulti("spcanshi", "#spcanshi-target");
    addMetaObject<SpCanshiCard>();
	skills << new SpCanshi << new SpCanshiMod;

    General *xujing = new General(this, "xujing*xh_shaowei", "shu", 3);
    xujing->addSkill(new Yuxu);
    xujing->addSkill(new Shijian);

    General *zhugeguo = new General(this, "zhugeguo*xh_shaowei", "shu", 3, false);
    zhugeguo->addSkill(new OlYuhua);
    zhugeguo->addSkill(new OlQirang);

    General *simahui = new General(this, "simahui*xh_shaowei", "qun", 3);
    simahui->addSkill(new Jianjie);
    simahui->addSkill(new Chenghao);
    simahui->addSkill(new Yinshi);
    simahui->addRelateSkill("jianjiehuoji");
    simahui->addRelateSkill("jianjielianhuan");
    simahui->addRelateSkill("jianjieyeyan");
    addMetaObject<JianjieCard>();
    addMetaObject<JianjieHuojiCard>();
    addMetaObject<JianjieLianhuanCard>();
    addMetaObject<JianjieYeyanCard>();
    addMetaObject<SmallJianjieYeyanCard>();
    addMetaObject<GreatJianjieYeyanCard>();
    skills << new JianjieHuoji << new JianjieLianhuan << new JianjieYeyan;

    General *zhangling = new General(this, "zhangling*xh_shaowei", "qun", 3);
    zhangling->addSkill(new Huqi);
    zhangling->addSkill(new HuqiDistance);
    zhangling->addSkill(new Shoufu);
    zhangling->addSkill(new ShoufuLimit);
    related_skills.insertMulti("huqi", "#huqi-distance");
    related_skills.insertMulti("shoufu", "#shoufu-limit");
    addMetaObject<ShoufuCard>();
    addMetaObject<ShoufuPutCard>();

    General *huangchengyan = new General(this, "huangchengyan*xh_shaowei", "qun", 3);
    huangchengyan->addSkill(new Guanxu);
    huangchengyan->addSkill(new Yashi);
    huangchengyan->addSkill(new YashiClear);
    huangchengyan->addSkill(new YashiInvalidity);
    related_skills.insertMulti("yashi", "#yashi");
    related_skills.insertMulti("yashi", "#yashi-invalidity");
    addMetaObject<GuanxuCard>();
    addMetaObject<GuanxuChooseCard>();
    addMetaObject<GuanxuDiscardCard>();

    General *caohong = new General(this, "caohong*xh_huben", "wei"); // SP 013
    caohong->addSkill(new Yuanhu);
    addMetaObject<YuanhuCard>();

    General *xiahouba = new General(this, "xiahouba*xh_huben", "shu"); // SP 019
    xiahouba->addSkill(new Baobian);
    xiahouba->addRelateSkill("tiaoxin");
    xiahouba->addRelateSkill("paoxiao");
    xiahouba->addRelateSkill("shensu");

    General *sp_yuejin = new General(this, "sp_yuejin*xh_huben", "wei", 4, true); // SP 024
    sp_yuejin->addSkill("xiaoguo");

    General *lingcao = new General(this, "lingcao*xh_huben", "wu", 4);
    lingcao->addSkill(new Dujin);

    General *ol_dingfeng = new General(this, "ol_dingfeng", "wu", 4);
    ol_dingfeng->addSkill(new OLDuanbing);
    ol_dingfeng->addSkill(new OLFenxun);
    ol_dingfeng->addSkill(new OLFenxunBf);
    related_skills.insertMulti("olfenxun", "#olfenxunbf");
    addMetaObject<OLFenxunCard>();

    General *zumao = new General(this, "zumao*xh_huben", "wu"); // SP 030
    zumao->addSkill(new Yinbing);
    zumao->addSkill(new Juedi);
    addMetaObject<YinbingCard>();

    General *sp_wenpin = new General(this, "sp_wenpin*xh_huben", "wei"); // SP 039
    sp_wenpin->addSkill(new SpZhenwei);

    General *litong = new General(this, "litong*xh_huben", "wei", 4);
    litong->addSkill(new Tuifeng);

    General *zhugeke = new General(this, "zhugeke*xh_huben", "wu", 3); // OL 002
    zhugeke->addSkill(new Aocai);
    zhugeke->addSkill(new Duwu);
    addMetaObject<AocaiCard>();
    addMetaObject<DuwuCard>();

    General *ol_heqi = new General(this, "ol_heqi*xh_huben", "wu", 4);
    ol_heqi->addSkill("olqizhou");
    ol_heqi->addSkill("shanxi");
    ol_heqi->addRelateSkill("yingzi");
    ol_heqi->addRelateSkill("olduanbing");

    General *huangquan = new General(this, "huangquan*xh_huben", "shu", 3);
    huangquan->addSkill(new Dianhu);
    huangquan->addSkill(new DianhuTarget);
    huangquan->addSkill(new Jianji);
    related_skills.insertMulti("dianhu*xh_huben", "#dianhu-target");
    addMetaObject<JianjiCard>();

    General *quyi = new General(this, "quyi*xh_huben", "qun", 4);
    quyi->addSkill(new Fuqi);
    quyi->addSkill(new Jiaozi);

    General *sp_luzhi = new General(this, "sp_luzhi*xh_huben", "wei", 3);
    sp_luzhi->addSkill(new Qingzhong);
    sp_luzhi->addSkill(new Weijing);

    General *tangzi = new General(this, "tangzi*xh_huben", "wei", 4);
    tangzi->addSkill(new Xingzhao("xingzhao"));
    tangzi->addSkill(new XingzhaoXunxun("xingzhao"));
    tangzi->addRelateSkill("xunxun");
    related_skills.insertMulti("xingzhao", "#xingzhao-xunxun");
    related_skills.insertMulti("tenyearxingzhao", "#tenyearxingzhao-xunxun");
	skills << new Xingzhao("tenyearxingzhao") << new XingzhaoXunxun("tenyearxingzhao");

    General *sufei = new General(this, "sufei*xh_huben", "wu", 4);
    sufei->addSkill(new Lianpian);

    General *second_gaolan = new General(this, "second_gaolan*xh_huben", "qun", 4);
    second_gaolan->addSkill(new Xiying("secondxiying"));

    General *gaolan = new General(this, "gaolan*xh_huben", "qun", 4);
    gaolan->addSkill(new Xiying("xiying"));

    General *zhoufang = new General(this, "zhoufang*xh_huben", "wu", 3);
    zhoufang->addSkill(new SpYoudi);
    zhoufang->addSkill(new Duanfa);
    addMetaObject<DuanfaCard>();

    General *caoxing = new General(this, "caoxing*xh_huben", "qun", 4);
    caoxing->addSkill(new Liushi);
    caoxing->addSkill(new SlashNoDistanceLimitSkill("liushi"));
    caoxing->addSkill(new Zhanwan);
    caoxing->addSkill(new ZhanwanMove);
    related_skills.insertMulti("liushi", "#liushi-slash-ndl");
    related_skills.insertMulti("zhanwan", "#zhanwan-move");
    addMetaObject<LiushiCard>();

    General *lvkuanglvxiang = new General(this, "lvkuanglvxiang*xh_huben", "qun", 4);
    lvkuanglvxiang->addSkill(new Qigong);
    lvkuanglvxiang->addSkill(new Liehou);
    addMetaObject<LiehouCard>();

    General *sp_wuyan = new General(this, "sp_wuyan*xh_huben", "wu", 4);
    sp_wuyan->addSkill(new Lanjiang);

    General *ol_zhuling = new General(this, "ol_zhuling*xh_huben", "wei", 4);
    ol_zhuling->addSkill(new JixianZL);
    ol_zhuling->addSkill(new JixianZLEffect);
    related_skills.insertMulti("jixianzl", "#jixianzl");

    General *tianyu = new General(this, "tianyu*xh_huben", "wei", 4);
    tianyu->addSkill(new Saodi);
    tianyu->addSkill(new Zhuitao);
    tianyu->addSkill(new ZhuitaoDistance);
    related_skills.insertMulti("zhuitao", "#zhuitao");

    General *zhaoyanw = new General(this, "zhaoyanw*xh_huben", "wei", 4);
    zhaoyanw->addSkill(new Tongxie);
    zhaoyanw->addSkill(new TongxieEffect);
    zhaoyanw->addSkill(new TongxieRecord);
    zhaoyanw->addSkill(new TongxieTargetMod);
    related_skills.insertMulti("tongxie", "#tongxie");
    related_skills.insertMulti("tongxie", "#luochong-record");
    related_skills.insertMulti("tongxie", "#luochong-target");

    General *dengzhong = new General(this, "dengzhong*xh_huben", "wei", 4);
    dengzhong->addSkill(new KanpoDZ);
    dengzhong->addSkill(new KanpoDZMark);
    dengzhong->addSkill(new Gengzhan);
    dengzhong->addSkill(new GengzhanBuff);
    dengzhong->addSkill(new GengzhanTargetMod);

    General *huojun = new General(this, "huojun*xh_huben", "shu", 4);
    huojun->addSkill(new Qiongshou);
    huojun->addSkill(new QiongshouKeep);
    huojun->addSkill(new Fenrui);

    General *yanrou = new General(this, "yanrou*xh_huben", "wei", 4);
    yanrou->addSkill(new Choutao);
    yanrou->addSkill(new Xiangshu);

    General *ol_furong = new General(this, "ol_furong*xh_huben", "shu", 4);
    ol_furong->addSkill(new Xiaosi);
    ol_furong->addSkill(new XiaosiTargetMod);
    addMetaObject<XiaosiCard>();
    addMetaObject<XiaosiUseCard>();

    General *luoxian = new General(this, "luoxian*xh_huben", "shu", 4);
    luoxian->addSkill(new Daili);
    luoxian->addSkill(new DailiRecord);

    General *mizhu = new General(this, "mizhu*leisi", "shu", 3);
    mizhu->addSkill(new Ziyuan);
    mizhu->addSkill(new Jugu);
    mizhu->addSkill(new JuguMax);
    related_skills.insertMulti("jugu", "#jugu-max");
    addMetaObject<ZiyuanCard>();

    General *weizi = new General(this, "weizi*leisi", "qun", 3);
    weizi->addSkill(new Yuanzi);
    weizi->addSkill(new YuanziDraw);
    weizi->addSkill(new Liejie);
    weizi->addSkill(new FakeMoveSkill("liejie"));
    related_skills.insertMulti("yuanzi", "#yuanzi");
    related_skills.insertMulti("liejie", "#liejie-fake-move");

    General *zhangshiping = new General(this, "zhangshiping*leisi", "shu", 3);
    zhangshiping->addSkill(new Hongji);
    zhangshiping->addSkill(new Xinggu);
    addMetaObject<XingguCard>();

}

ADD_PACKAGE(OLXhcc)
