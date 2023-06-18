#include "yue.h"
#include "skill.h"
#include "standard.h"
#include "clientplayer.h"
#include "engine.h"
#include "settings.h"
#include "standard-skillcards.h"
#include "util.h"
#include "wrapped-card.h"
#include "room.h"
#include "roomthread.h"

JinXuanbeiCard::JinXuanbeiCard()
{
}

bool JinXuanbeiCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && to_select != Self && !to_select->isAllNude();
}

void JinXuanbeiCard::onEffect(const CardEffectStruct &effect) const
{
    ServerPlayer *from = effect.from, *to = effect.to;
    if (to->isAllNude()) return;
    Room *room = from->getRoom();

    int id = room->askForCardChosen(from, to, "hej", "jinxuanbei");
    Slash *slash = new Slash(Card::SuitToBeDecided, -1);
    slash->deleteLater();
    slash->addSubcard(id);
    slash->setSkillName("_jinxuanbei");
    if (!to->canSlash(from, slash, false)) return;

    room->setCardFlag(slash, "jinxuanbei_slash_to_" + from->objectName());
    room->useCard(CardUseStruct(slash, to, from));
}

class JinXuanbeiVS : public ZeroCardViewAsSkill
{
public:
    JinXuanbeiVS() : ZeroCardViewAsSkill("jinxuanbei")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("JinXuanbeiCard");
    }

    const Card *viewAs() const
    {
        return new JinXuanbeiCard;
    }
};

class JinXuanbei : public TriggerSkill
{
public:
    JinXuanbei() : TriggerSkill("jinxuanbei")
    {
        events << CardFinished;
        view_as_skill = new JinXuanbeiVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("Slash")) return false;
        if (use.card->getSkillName() != objectName() && !use.card->hasFlag("jinxuanbei_used_slash")) return false;

        ServerPlayer *drawer = NULL;
        foreach (QString flag, use.card->getFlags()) {
            if (!flag.startsWith("jinxuanbei_slash_to_")) continue;
            QStringList flags = flag.split("_");
            if (flags.length() != 4) continue;
            drawer = room->findChild<ServerPlayer *>(flags.last());
            if (drawer) break;
        }
        if (!drawer) return false;

        int num = use.card->hasFlag("DamageDone_" + drawer->objectName()) ? 2 : 1;
        drawer->drawCards(num, objectName());
        return false;
    }
};

JinXianwanCard::JinXianwanCard()
{
}

bool JinXianwanCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
        Card *c = NULL;
        if (!user_string.isEmpty()) {
            c = Sanguosha->cloneCard(user_string.split("+").first());
            if (c) {
                c->setSkillName("jinxianwan");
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
    slash->setSkillName("jinxianwan");
    return slash && slash->targetFilter(targets, to_select, Self) && !Self->isProhibited(to_select, slash, targets);
}

bool JinXianwanCard::targetsFeasible(const QList<const Player *> &targets, const Player *Self) const
{
    if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
        Card *c = NULL;
        if (!user_string.isEmpty()) {
            c = Sanguosha->cloneCard(user_string.split("+").first());
            if (c) {
                c->setSkillName("jinxianwan");
                c->deleteLater();
            }
            return c && c->targetsFeasible(targets, Self);
        }
        return false;
    }

    Slash *slash = new Slash(Card::NoSuit, 0);
    slash->deleteLater();
    slash->setSkillName("jinxianwan");
    return slash && slash->targetsFeasible(targets, Self);
}

const Card *JinXianwanCard::validate(CardUseStruct &cardUse) const
{
    ServerPlayer *source = cardUse.from;

    QString str = user_string;
    if (user_string.contains("Slash") || user_string.contains("slash"))
        str = "slash";
    if (user_string.contains("Jink") || user_string.contains("jink"))
        str = "jink";

    if (source->isChained() && str == "jink") return NULL;
    if (!source->isChained() && str == "slash") return NULL;

    Card *c = Sanguosha->cloneCard(str);
    if (!c) return NULL;
    c->setSkillName("jinxianwan");
    c->deleteLater();
    if (source->isLocked(c)) return NULL;

    Room *room = source->getRoom();
    room->setPlayerChained(source);

    if (source->isDead()) return NULL;

    return c;
}

const Card *JinXianwanCard::validateInResponse(ServerPlayer *user) const
{
    QString str = user_string;
    if (user_string.contains("Slash") || user_string.contains("slash"))
        str = "slash";
    if (user_string.contains("Jink") || user_string.contains("jink"))
        str = "jink";

    if (user->isChained() && str == "jink") return NULL;
    if (!user->isChained() && str == "slash") return NULL;

    Card *c = Sanguosha->cloneCard(str);
    if (!c) return NULL;
    c->setSkillName("jinxianwan");
    c->deleteLater();

    if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE) {
        if (user->isCardLimited(c, Card::MethodResponse))
            return NULL;
    } else {
        if (user->isLocked(c))
            return NULL;
    }

    Room *room = user->getRoom();
    room->setPlayerChained(user);

    if (user->isDead()) return NULL;

    return c;
}

class JinXianwan : public ZeroCardViewAsSkill
{
public:
    JinXianwan() : ZeroCardViewAsSkill("jinxianwan")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->isChained() && Slash::IsAvailable(player);
    }

    bool isEnabledAtResponse(const Player *player, const QString &pattern) const
    {
        if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE) return false;
        if (pattern.contains("Jink") || pattern.contains("jink"))
            return !player->isChained();
        if (pattern.contains("Slash") || pattern.contains("slash"))
            return player->isChained();
        return false;
    }

    const Card *viewAs() const
    {
        if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
            JinXianwanCard *c = new JinXianwanCard;
            c->setUserString(Sanguosha->currentRoomState()->getCurrentCardUsePattern());
            return c;
        }

        Slash *slash = new Slash(Card::NoSuit, 0);
        slash->deleteLater();
        slash->setSkillName("jinxianwan");
        if (slash->IsAvailable(Self)) {
            JinXianwanCard *c = new JinXianwanCard;
            c->setUserString("slash");
            return c;
        }
        return NULL;
    }
};

class JinWanyi : public TriggerSkill
{
public:
    JinWanyi() : TriggerSkill("jinwanyi")
    {
        events << TargetSpecified << EventPhaseStart << Damaged;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == TargetSpecified) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card->isKindOf("Slash") && !use.card->isNDTrick()) return false;
            if (use.to.length() != 1 || use.to.first() == player) return false;
            ServerPlayer *to = use.to.first();
            if (to->isNude() || !player->askForSkillInvoke(this, to)) return false;
            player->peiyin(this);
            int id = room->askForCardChosen(player, to, "he", objectName());
            player->addToPile(objectName(), id);
        } else {
            if (player->getPile(objectName()).isEmpty()) return false;
            if (event == EventPhaseStart) {
                if (player->getPhase() != Player::Finish) return false;
            }
            ServerPlayer *t = room->askForPlayerChosen(player, room->getAlivePlayers(), objectName(), "@jinwanyi-target", false, true);
            player->peiyin(this);
            QList<int> wanyi = player->getPile(objectName());
            if (wanyi.isEmpty()) return false;
            room->fillAG(wanyi, t);
            int id = room->askForAG(t, wanyi, false, objectName(), "@jinwanyi-get");
            room->clearAG(t);

            if (t == player) {
                LogMessage log;
                log.type = "$KuangbiGet";
                log.from = player;
                log.arg = objectName();
                log.card_str = QString::number(id);
                room->sendLog(log);
            }

            room->obtainCard(t, id);
        }
        return false;
    }
};

class JinWanyiLimit : public CardLimitSkill
{
public:
    JinWanyiLimit() : CardLimitSkill("#jinwanyi-limit")
    {
    }

    QString limitList(const Player *target) const
    {
        if (!target->getPile("jinwanyi").isEmpty() && target->hasSkill("jinwanyi"))
            return "use,response,discard";
        else
            return QString();
    }

    QString limitPattern(const Player *target) const
    {
        if (!target->getPile("jinwanyi").isEmpty() && target->hasSkill("jinwanyi")) {
            QStringList suits;
            foreach (int id, target->getPile("jinwanyi")) {
                const Card *c = Sanguosha->getCard(id);
                QString str = c->getSuitString();
                if (suits.contains(str)) continue;
                suits << str;
            }
            return ".|" + suits.join(",");
        } else
            return QString();
    }
};

class JinMaihuo : public TriggerSkill
{
public:
    JinMaihuo() : TriggerSkill("jinmaihuo")
    {
        events << TargetSpecified << EventPhaseStart << Damage;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == TargetSpecified) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card->isKindOf("Slash") || use.card->isVirtualCard() || !use.card->getSkillName().isEmpty() ||
                    use.card->hasFlag("jinmaihuo_using")) return false;
            foreach (ServerPlayer *p, use.to) {
                if (!use.from || !use.from->getPile("jinmhhuo").isEmpty()) return false;
                if (p->isDead() || !p->hasSkill(this) || use.from == p) continue;
                if (!p->askForSkillInvoke(this, data)) continue;
                p->peiyin(this);

                use.nullified_list << p->objectName();
                data = QVariant::fromValue(use);

                use.from->tag["JinmaihuoPlayer"] = QVariant::fromValue(p);
                use.from->addToPile("jinmhhuo", use.card);
            }
        } else if (event == EventPhaseStart) {
            if (player->getPhase() != Player::Play) return false;
            QList<int> pile = player->getPile("jinmhhuo");
            if (pile.isEmpty()) return false;

            ServerPlayer *to = player->tag["JinmaihuoPlayer"].value<ServerPlayer *>();
            player->tag.remove("JinmaihuoPlayer");

            int id = pile.first();
            const Card *slash = Sanguosha->getCard(id);
            DummyCard dummy;
            dummy.addSubcards(pile);

            LogMessage log;
            log.type = "#ZhenguEffect";
            log.from = player;
            log.arg = objectName();
            room->sendLog(log);
            if (to)
                to->peiyin(this);
            else
                room->broadcastSkillInvoke(objectName());

            if (!to || to->isDead() || !slash->isKindOf("Slash") || !Slash::IsAvailable(player) || !player->canSlash(to, slash)) {
                CardMoveReason reason(CardMoveReason::S_REASON_REMOVE_FROM_PILE, player->objectName(), objectName(), QString());
                room->throwCard(&dummy, reason, NULL);
            } else {
                room->setCardFlag(slash, "jinmaihuo_using");
                room->useCard(CardUseStruct(slash, player, to), true);
            }
        } else {
            if (!player->hasSkill(this)) return false;
            DamageStruct damage = data.value<DamageStruct>();
            if (damage.from == damage.to || !damage.to) return false;
            QList<int> pile = damage.to->getPile("jinmhhuo");
            if (pile.isEmpty()) return false;

            room->sendCompulsoryTriggerLog(player, this);

            DummyCard dummy;
            dummy.addSubcards(pile);
            CardMoveReason reason(CardMoveReason::S_REASON_REMOVE_FROM_PILE, damage.to->objectName(), objectName(), QString());
            room->throwCard(&dummy, reason, NULL);
        }
        return false;
    }
};

YuePackage::YuePackage()
    : Package("yue")
{
    General *jin_yangyan = new General(this, "jin_yangyan", "jin", 3, false);
    jin_yangyan->addSkill(new JinXuanbei);
    jin_yangyan->addSkill(new JinXianwan);

    General *jin_yangzhi = new General(this, "jin_yangzhi", "jin", 3, false);
    jin_yangzhi->addSkill(new JinWanyi);
    jin_yangzhi->addSkill(new JinWanyiLimit);
    jin_yangzhi->addSkill(new JinMaihuo);
    related_skills.insertMulti("jinwanyi", "#jinwanyi-limit");

    addMetaObject<JinXuanbeiCard>();
    addMetaObject<JinXianwanCard>();
}

ADD_PACKAGE(Yue)
