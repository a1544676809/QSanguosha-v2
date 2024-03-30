#include "sp3.h"
#include "settings.h"
//#include "skill.h"
//#include "standard.h"
//#include "client.h"
#include "clientplayer.h"
#include "clientstruct.h"
#include "engine.h"
//#include "maneuvering.h"
//#include "util.h"
#include "wrapped-card.h"
#include "room.h"
#include "roomthread.h"
#include "yjcm2013.h"
//#include "wind.h"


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


class Wangzu : public TriggerSkill
{
public:
    Wangzu() : TriggerSkill("wangzu")
    {
        events << DamageInflicted;
    }

    int getFriends(ServerPlayer *player) const
    {
        Room *room = player->getRoom();
        int fri = 0;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->isYourFriend(player))
                fri++;
        }
        return fri;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!room->hasCurrent() || player->getMark("wangzuUsed-Clear") > 0 || !player->canDiscard(player, "h")) return false;
        DamageStruct damage = data.value<DamageStruct>();
        if (!damage.from || damage.from == player) return false;

        bool most = true;
        int fri = getFriends(player);
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (getFriends(p) > fri) {
                most = false;
                break;
            }
        }

        bool invoke = false;
        QString number = QString::number(damage.damage);
        player->tag["WangzuDamage"] = data;

        if (most)
            invoke = room->askForCard(player, ".|.|.|hand", "@wangzu-discard:" + number, data, objectName());
        else
            invoke = player->askForSkillInvoke(this, "wangzu:" + number);

        player->tag.remove("WangzuDamage");
        if (!invoke) return false;

        room->addPlayerMark(player, "wangzuUsed-Clear");
        player->peiyin(this);

        if (!most) {
            QList<int> ids;
            foreach (int id, player->handCards()) {
                if (player->canDiscard(player, id))
                    ids << id;
            }
            if (ids.isEmpty()) return false;
            int id = ids.at(qrand() % ids.length());
            room->throwCard(id, player);
        }

        damage.damage--;
        data = QVariant::fromValue(damage);
        if (damage.damage <= 0)
            return true;
        return false;
    }
};

YingruiCard::YingruiCard()
{
    will_throw = false;
    handling_method = Card::MethodNone;
}

bool YingruiCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && Self->inMyAttackRange(to_select) && to_select != Self;
}

void YingruiCard::onEffect(CardEffectStruct &effect) const
{
    ServerPlayer *from = effect.from, *to = effect.to;
    Room *room = from->getRoom();

    room->giveCard(from, to, this, "yingrui");

    if (to->isDead()) return;

    if (from->isDead())
        room->damage(DamageStruct("yingrui", NULL, to));
    else {
        const Card *card = room->askForExchange(to, "yingrui", 99999, 2, true, "@yingrui-give:" + from->objectName(), true, "EquipCard");
        if (card) {
           room->giveCard(to, from, card, "yingrui", true);
        } else
            room->damage(DamageStruct("yingrui", from->isAlive() ? from : NULL, to));
    }
}

class Yingrui : public OneCardViewAsSkill
{
public:
    Yingrui() : OneCardViewAsSkill("yingrui")
    {
        filter_pattern = ".";
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("YingruiCard");
    }

    const Card *viewAs(const Card *c) const
    {
        YingruiCard *card = new YingruiCard();
        card->addSubcard(c);
        return card;
    }
};

class Fuyuan : public TriggerSkill
{
public:
    Fuyuan() : TriggerSkill("fuyuan")
    {
        events << TargetConfirmed;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!room->hasCurrent()) return false;
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.card->isKindOf("SkillCard")) return false;
        if (!use.to.contains(player)) return false;

        if (use.card->isRed())
            room->addPlayerMark(player, "fuyuan_red-Clear", 1);

        int n = 0;
        if (use.card->isRed() && use.card->isKindOf("Slash"))
            n++;

        if (use.card->isKindOf("Slash") && player->getMark("fuyuan_red-Clear") == n) {
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (player->isDead()) return false;
                if (p->isDead() || !p->hasSkill(this)) continue;
                if (!p->askForSkillInvoke(this, player)) continue;
                room->broadcastSkillInvoke(this);
                player->drawCards(1, objectName());
            }
        }
        return false;
    }
};

class TenyearMeibu : public PhaseChangeSkill
{
public:
    TenyearMeibu(const QString &meibu) : PhaseChangeSkill(meibu), meibu(meibu)
    {
        waked_skills = "tenyearzhixi";
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive() && target->getPhase() == Player::Play;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (player->isDead()) return false;
            if (p->isDead() || !p->hasSkill(this) || !player->inMyAttackRange(p)) continue;
            if (!p->canDiscard(p, "he")) continue;
            const Card *card = room->askForCard(p, "..", "@" + meibu + "-dis:" + player->objectName(), QVariant::fromValue(player), objectName());
            if (!card) continue;
            room->broadcastSkillInvoke(objectName());

            if (meibu == "secondtenyearmeibu") {
                QString mark;
                foreach (QString mk, p->getMarkNames()) {
                    if (!mk.startsWith("&" + meibu + "+") || !mk.endsWith("-Clear") || p->getMark(mk) <= 0) continue;
                    mark = mk;
                    break;
                }
                QString string = card->getSuitString() + "_char";
                if (mark.isEmpty())
                    mark = "&" + meibu + "+" + string + "-Clear";
                else {
                    if (mark.contains(string)) return false;
                    room->setPlayerMark(p, mark, 0);
                    QString clear = "-Clear";
                    mark.chop(clear.length());
                    mark = mark + "+" + string + clear;
                }
                room->addPlayerMark(p, mark);
            }

            room->acquireOneTurnSkills(player, meibu, "tenyearzhixi");
        }
        return false;
    }
private:
    QString meibu;
};

class SecondTenyearMeibuGet : public TriggerSkill
{
public:
    SecondTenyearMeibuGet() : TriggerSkill("#secondtenyearmeibu-get")
    {
        events << CardsMoveOneTime;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!player->hasSkill("secondtenyearmeibu")) return false;
        QString mark;
        foreach (QString mk, player->getMarkNames()) {
            if (!mk.startsWith("&secondtenyearmeibu+") || !mk.endsWith("-Clear") || player->getMark(mk) <= 0) continue;
            mark = mk;
            break;
        }
        if (mark.isEmpty()) return false;

        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if ((move.reason.m_reason & CardMoveReason::S_MASK_BASIC_REASON) == CardMoveReason::S_REASON_DISCARD) {
            if (move.reason.m_skillName != "tenyearzhixi") return false;
            QList<int> gets;
            foreach (int id, move.card_ids) {
                if (room->getCardPlace(id) != Player::DiscardPile) continue;
                const Card *card = Sanguosha->getCard(id);
                QString string = card->getSuitString() + "_char";
                if (!mark.contains(string)) continue;
                gets << id;
            }
            if (gets.isEmpty()) return false;
            room->sendCompulsoryTriggerLog(player, "secondtenyearmeibu", true, true);
            DummyCard get(gets);
            room->obtainCard(player, &get, true);
        }
        return false;
    }
};

class TenyearMumu : public PhaseChangeSkill
{
public:
    TenyearMumu() : PhaseChangeSkill("tenyearmumu")
    {
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Play) return false;
        QList<ServerPlayer *> targets, targets2;
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            if (p != player && !p->getEquips().isEmpty() && player->canDiscard(p, "e"))
                targets << p;
            if (p->getArmor())
                targets2 << p;
        }

        QStringList choices;
        if (!targets.isEmpty())
            choices << "discard";
        if (!targets2.isEmpty())
            choices << "get";
        if (choices.isEmpty()) return false;
        if (!player->askForSkillInvoke(this)) return false;
        room->broadcastSkillInvoke(objectName());
        QString choice = room->askForChoice(player, objectName(), choices.join("+"));
        if (choice == "discard") {
            ServerPlayer *target = room->askForPlayerChosen(player, targets, objectName(), "@tenyearmumu-dis");
            room->doAnimate(1, player->objectName(), target->objectName());
            if (!player->canDiscard(target, "e")) return false;
            int id = room->askForCardChosen(player, target, "e", objectName(), false, Card::MethodDiscard);
            room->throwCard(id, target, player);
            room->addSlashCishu(player, 1);
        } else {
            ServerPlayer *target = room->askForPlayerChosen(player, targets2, objectName(), "@tenyearmumu-get");
            room->doAnimate(1, player->objectName(), target->objectName());
            if (!target->getArmor()) return false;
            room->obtainCard(player, target->getArmor(), true);
            room->addSlashCishu(player, -1);
        }
        return false;
    }
};

class SecondTenyearMumu : public PhaseChangeSkill
{
public:
    SecondTenyearMumu() : PhaseChangeSkill("secondtenyearmumu")
    {
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Play) return false;
        QList<ServerPlayer *> targets, targets2;
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            if (p != player && !p->getEquips().isEmpty() && player->canDiscard(p, "e"))
                targets << p;
            if (!p->getEquips().isEmpty())
                targets2 << p;
        }

        QStringList choices;
        if (!targets.isEmpty())
            choices << "discard";
        if (!targets2.isEmpty())
            choices << "get";
        if (choices.isEmpty()) return false;
        if (!player->askForSkillInvoke(this)) return false;
        room->broadcastSkillInvoke(objectName());
        QString choice = room->askForChoice(player, objectName(), choices.join("+"));
        if (choice == "discard") {
            ServerPlayer *target = room->askForPlayerChosen(player, targets, objectName(), "@secondtenyearmumu-dis");
            room->doAnimate(1, player->objectName(), target->objectName());
            if (!player->canDiscard(target, "e")) return false;
            int id = room->askForCardChosen(player, target, "e", objectName(), false, Card::MethodDiscard);
            room->throwCard(id, target, player);
            room->addSlashCishu(player, 1);
        } else {
            ServerPlayer *target = room->askForPlayerChosen(player, targets2, objectName(), "@secondtenyearmumu-get");
            room->doAnimate(1, player->objectName(), target->objectName());
            if (target->getEquips().isEmpty()) return false;
            int id = room->askForCardChosen(player, target, "e", objectName());
            room->obtainCard(player, id, true);
            room->addSlashCishu(player, -1);
        }
        return false;
    }
};

class TenyearZhixi : public TriggerSkill
{
public:
    TenyearZhixi() : TriggerSkill("tenyearzhixi")
    {
        events << CardUsed;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->getPhase() != Player::Play) return false;
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("Slash") && !use.card->isNDTrick()) return false;
        if (player->isKongcheng()) return false;
        room->sendCompulsoryTriggerLog(player, objectName(), true, true);
        room->askForDiscard(player, objectName(), 1, 1);
        return false;
    }
};


SecondYujueCard::SecondYujueCard() : YujueCard("secondzhihu")
{
    target_fixed = true;
}

class SecondYujueVS : public ZeroCardViewAsSkill
{
public:
    SecondYujueVS() : ZeroCardViewAsSkill("secondyujue")
    {
    }

    const Card *viewAs() const
    {
        return new SecondYujueCard;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->hasEquipArea() && !player->hasUsed("SecondYujueCard");
    }
};

class SecondYujue : public PhaseChangeSkill
{
public:
    SecondYujue() : PhaseChangeSkill("secondyujue")
    {
        view_as_skill = new SecondYujueVS;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::RoundStart) return false;
        QStringList names = player->tag["secondzhihu_names"].toStringList();
        if (names.isEmpty()) return false;
        player->tag.remove("secondzhihu_names");
        QList<ServerPlayer *> targets;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (!names.contains(p->objectName())) continue;
            if (!p->hasSkill("secondzhihu", true)) continue;
            targets << p;
        }
        if (targets.isEmpty()) return false;
        room->sortByActionOrder(targets);
        foreach (ServerPlayer *p, targets) {
            if (p->isDead() || !p->hasSkill("secondzhihu", true)) continue;
            room->detachSkillFromPlayer(p, "secondzhihu");
        }
        return false;
    }
};


class Zhihu : public TriggerSkill
{
public:
    Zhihu() : TriggerSkill("zhihu")
    {
        events << Damage;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!room->hasCurrent()) return false;
        if (player->getMark("zhihu-Clear") >= 2) return false;
        DamageStruct damage = data.value<DamageStruct>();
        if (damage.from == damage.to) return false;
        room->sendCompulsoryTriggerLog(player, objectName(), true, true);
        room->addPlayerMark(player, "zhihu-Clear");
        player->drawCards(2, objectName());
        return false;
    }
};

class SecondZhihu : public TriggerSkill
{
public:
    SecondZhihu() : TriggerSkill("secondzhihu")
    {
        events << Damage;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!room->hasCurrent()) return false;
        if (player->getMark("secondzhihu-Clear") >= 3) return false;
        DamageStruct damage = data.value<DamageStruct>();
        if (damage.from == damage.to) return false;
        room->sendCompulsoryTriggerLog(player, objectName(), true, true);
        room->addPlayerMark(player, "secondzhihu-Clear");
        player->drawCards(1, objectName());
        return false;
    }
};

SpNiluanCard::SpNiluanCard()
{
    mute = true;
    will_throw = false;
    handling_method = Card::MethodUse;
}

bool SpNiluanCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    const Card *card = Sanguosha->getCard(getSubcards().first());
    Slash *slash = new Slash(card->getSuit(), card->getNumber());
    slash->addSubcard(card);
    slash->setSkillName("spniluan");
    slash->deleteLater();
    return !Self->isLocked(slash) && slash->targetFilter(targets, to_select, Self);
}

void SpNiluanCard::onUse(Room *room, CardUseStruct &card_use) const
{
    const Card *card = Sanguosha->getCard(getSubcards().first());
    Slash *slash = new Slash(card->getSuit(), card->getNumber());
    slash->addSubcard(card);
    slash->setSkillName("spniluan");
    room->setCardFlag(slash, "spniluan_slash");
    slash->deleteLater();
    room->useCard(CardUseStruct(slash, card_use.from, card_use.to), true);
}

class SpNiluanVS : public OneCardViewAsSkill
{
public:
    SpNiluanVS() : OneCardViewAsSkill("spniluan")
    {
        filter_pattern = ".|black";
        response_or_use = true;
    }

    const Card *viewAs(const Card *card) const
    {
        SpNiluanCard *c = new SpNiluanCard;
        c->addSubcard(card);
        return c;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return Slash::IsAvailable(player);
    }
};

class SpNiluan : public TriggerSkill
{
public:
    SpNiluan() : TriggerSkill("spniluan")
    {
        events << DamageDone << CardFinished;
        view_as_skill = new SpNiluanVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *, QVariant &data) const
    {
        if (event == DamageDone) {
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.card || !damage.card->isKindOf("Slash") || !damage.from) return false;
            if (damage.card->getSkillName() != objectName() && !damage.card->hasFlag("spniluan_slash")) return false;
            room->setCardFlag(damage.card, "spniluan_damage");
        } else {
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card->isKindOf("Slash") || use.from->isDead()) return false;
            if (use.card->getSkillName() != objectName() && !use.card->hasFlag("spniluan_slash")) return false;
            if (use.card->hasFlag("spniluan_damage")) return false;
			use.m_addHistory = false;
			data = QVariant::fromValue(use);
        }
        return false;
    }
};

WeiwuCard::WeiwuCard()
{
    mute = true;
    will_throw = false;
    handling_method = Card::MethodUse;
}

bool WeiwuCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    const Card *card = Sanguosha->getCard(getSubcards().first());
    Snatch *snatch = new Snatch(card->getSuit(), card->getNumber());
    snatch->addSubcard(card);
    snatch->setSkillName("weiwu");
    snatch->deleteLater();
    return !Self->isLocked(snatch) && snatch->targetFilter(targets, to_select, Self) && to_select->getHandcardNum() >= Self->getHandcardNum()
            && !Self->isProhibited(to_select, snatch);
}

void WeiwuCard::onUse(Room *room, CardUseStruct &card_use) const
{
    const Card *card = Sanguosha->getCard(getSubcards().first());
    Snatch *snatch = new Snatch(card->getSuit(), card->getNumber());
    snatch->addSubcard(card);
    snatch->setSkillName("weiwu");
    snatch->deleteLater();
    room->useCard(CardUseStruct(snatch, card_use.from, card_use.to), true);
}

class Weiwu : public OneCardViewAsSkill
{
public:
    Weiwu() : OneCardViewAsSkill("weiwu")
    {
        filter_pattern = ".|red";
        response_or_use = true;
    }

    const Card *viewAs(const Card *card) const
    {
        WeiwuCard *c = new WeiwuCard;
        c->addSubcard(card);
        return c;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        Snatch *snatch = new Snatch(Card::NoSuit, 0);
        snatch->setSkillName("weiwu");
        snatch->deleteLater();
        return !player->hasUsed("WeiwuCard") && !player->isLocked(snatch);
    }
};

class Gongjian : public TriggerSkill
{
public:
    Gongjian() : TriggerSkill("gongjian")
    {
        events << TargetSpecified;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("Slash")) return false;
        QStringList names = room->getTag("gongjian_slash_targets").toStringList();

        bool same = false;
        foreach (ServerPlayer *p, use.to) {
            if (!names.contains(p->objectName())) continue;
            same = true;
            break;
        }
        if (!same) return false;

        foreach (ServerPlayer *player, room->getAllPlayers()) {
            if (player->isDead() || !player->hasSkill(this)) continue;
            foreach (ServerPlayer *p, use.to) {
                if (player->isDead() || player->getMark("gongjian-Clear") > 0) return false;
                if (p->isDead() || !player->canDiscard(p, "he")) continue;
                player->tag["gongjianData"] = data;
                bool invoke = player->askForSkillInvoke(this, p);
                player->tag.remove("gongjianData");
                if (!invoke) continue;
                player->peiyin(this);
                room->addPlayerMark(player, "gongjian-Clear");
				QList<int> cards;

                for (int i = 0; i < 2; ++i) {
                    if (p->getCardCount()<=i) break;
                    int id = room->askForCardChosen(player, p, "he", objectName(), false, Card::MethodDiscard, cards, i > 0);
                    if (id < 0) break;
                    cards << id;
                }

                if (!cards.isEmpty()) {
                    DummyCard dummy(cards);
                    room->throwCard(&dummy, p, player);
                    DummyCard *slash = new DummyCard;
                    slash->deleteLater();
                    foreach (int id, cards) {
                        if (!Sanguosha->getCard(id)->isKindOf("Slash")) continue;
                        slash->addSubcard(id);
                    }
                    if (slash->subcardsLength() <= 0) continue;
                    room->obtainCard(player, slash, true);
                }
            }
        }
        return false;
    }
};

class GongjianRecord : public TriggerSkill
{
public:
    GongjianRecord() : TriggerSkill("#gongjian-record")
    {
        events << CardFinished;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("Slash")) return false;
        QStringList names;
        foreach (ServerPlayer *p, use.to) {
            if (names.contains(p->objectName())) continue;
            names << p->objectName();
        }
        room->setTag("gongjian_slash_targets", names);
        return false;
    }
};

class Kuimang : public TriggerSkill
{
public:
    Kuimang() : TriggerSkill("kuimang")
    {
        events << Death;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DeathStruct death = data.value<DeathStruct>();
        if (!player->tag["kuimang_damage_" + death.who->objectName()].toBool()) return false;
        room->sendCompulsoryTriggerLog(player, objectName(), true, true);
        player->drawCards(2, objectName());
        return false;
    }
};

class KuimangRecord : public TriggerSkill
{
public:
    KuimangRecord() : TriggerSkill("#kuimang-record")
    {
        events << DamageDone;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *, ServerPlayer *, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (!damage.from) return false;
        damage.from->tag["kuimang_damage_" + damage.to->objectName()] = true;
        return false;
    }
};

class TenyearFuqi : public TriggerSkill
{
public:
    TenyearFuqi() : TriggerSkill("tenyearfuqi")
    {
        events << CardUsed;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("Slash") && !use.card->isNDTrick()) return false;

        QList<ServerPlayer *> tos;
        foreach (ServerPlayer *p, room->getOtherPlayers(use.from)) {
            if (use.from->distanceTo(p) != 1) continue;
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


JieyinghCard::JieyinghCard()
{
    mute = true;
}

bool JieyinghCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.length() < Self->getMark("&jieyingh") && to_select->hasFlag("jieyingh_canchoose");
}

void JieyinghCard::onUse(Room *room, CardUseStruct &card_use) const
{
    foreach (ServerPlayer *p, card_use.to)
        room->setPlayerFlag(p, "jieyingh_extratarget");
}

class JieyinghVS : public ZeroCardViewAsSkill
{
public:
    JieyinghVS() : ZeroCardViewAsSkill("jieyingh")
    {
    }

    bool isEnabledAtPlay(const Player *) const
    {
        return false;
    }

    bool isEnabledAtResponse(const Player *, const QString &pattern) const
    {
        return pattern.contains("@@jieyingh");
    }

    const Card *viewAs() const
    {
        QString pattern = Sanguosha->currentRoomState()->getCurrentCardUsePattern();
        if (pattern=="@@jieyingh1")
            return new ExtraCollateralCard;
        return new JieyinghCard;
    }
};

class Jieyingh : public TriggerSkill
{
public:
    Jieyingh() : TriggerSkill("jieyingh")
    {
        events << PreCardUsed << Damage << EventPhaseChanging;
        view_as_skill = new JieyinghVS;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == Damage) {
            if (player->getMark("&jieyingh") <= 0 || player->getPhase() == Player::NotActive) return false;
            LogMessage log;
            log.type = "#JieyinghEffect";
            log.from = player;
            log.arg = objectName();
            room->sendLog(log);
            room->setPlayerCardLimitation(player, "use", ".", true);
        } else if (event == EventPhaseChanging) {
            if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
            if (player->getMark("&jieyingh") <= 0) return false;
            room->setPlayerMark(player, "&jieyingh", 0);
        } else {
            if (player->getMark("&jieyingh") <= 0) return false;
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->isKindOf("Nullification")) return false;
            if (!use.card->isKindOf("Slash") && !use.card->isNDTrick()) return false;
            if (!player->hasFlag("CurrentPlayer")) return false;

            if (use.card->isKindOf("Collateral")) {
                for (int i = 1; i <= player->getMark("&jieyingh"); i++) {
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
					tos << use.card->toString();
					foreach (ServerPlayer *t, use.to)
						tos << t->objectName();
					tos << objectName();
					room->setPlayerProperty(player, "extra_collateral", tos.join("+"));
                    room->askForUseCard(player, "@@jieyingh1", "@jieyingh:" + use.card->objectName());
					ServerPlayer *p = player->tag["ExtraCollateralTarget"].value<ServerPlayer *>();
					player->tag.remove("ExtraCollateralTarget");
					if (p) {
						use.to.append(p);
						room->sortByActionOrder(use.to);
						data = QVariant::fromValue(use);
					}
                }
            } else {
                bool canextra = false;
                foreach (ServerPlayer *p, room->getAlivePlayers()) {
                    if (use.to.contains(p)) continue;
                    if (player->canUse(use.card,p)) {
                        room->setPlayerFlag(p, "jieyingh_canchoose");
                        canextra = true;
                    }
                }
                if (!canextra) return false;
                player->tag["jieyinghData"] = data;
                if (!room->askForUseCard(player, "@@jieyingh", "@jieyingh:" + use.card->objectName())) return false;
                LogMessage log;
                foreach(ServerPlayer *p, room->getAlivePlayers()) {
                    room->setPlayerFlag(p, "-jieyingh_canchoose");
                    if (p->hasFlag("jieyingh_extratarget")) {
                        room->setPlayerFlag(p,"-jieyingh_extratarget");
						room->doAnimate(QSanProtocol::S_ANIMATE_INDICATE, player->objectName(), p->objectName());
                        log.to << p;
                    }
                }
                if (log.to.isEmpty()) return false;
				use.to << log.to;
                log.type = "#QiaoshuiAdd";
                log.from = player;
                log.card_str = use.card->toString();
                log.arg = "jieyingh";
                room->sendLog(log);
                room->sortByActionOrder(use.to);
                data = QVariant::fromValue(use);
            }
        }
        return false;
    }
};

class JieyinghInvoke : public PhaseChangeSkill
{
public:
    JieyinghInvoke() : PhaseChangeSkill("#jieyingh-invoke")
    {
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Finish || !player->hasSkill("jieyingh")) return false;
        ServerPlayer *target = room->askForPlayerChosen(player, room->getOtherPlayers(player), "jieyingh", "@jieyingh-invoke", true, true);
        if (!target) return false;
        room->broadcastSkillInvoke("jieyingh");
        room->addPlayerMark(target, "&jieyingh");
        return false;
    }
};

class JieyinghTargetMod : public TargetModSkill
{
public:
    JieyinghTargetMod() : TargetModSkill("#jieyingh-target")
    {
        frequency = NotFrequent;
        pattern = ".";
    }

    int getDistanceLimit(const Player *from, const Card *card, const Player *) const
    {
        if (from->getMark("&jieyingh") > 0 && (card->isKindOf("Slash") || card->isNDTrick()) && !card->isKindOf("Nullification"))
            return 1000;
        else
            return 0;
    }
};

class Weipo : public TriggerSkill
{
public:
    Weipo() : TriggerSkill("weipo")
    {
        events << CardFinished << TargetSpecified << EventPhaseStart;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() != Player::RoundStart) return false;
            player->tag["Weipo_Wuxiao"] = false;
        } else if (event == TargetSpecified) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card->isKindOf("Slash") && !use.card->isNDTrick()) return false;
            foreach (ServerPlayer *p, use.to) {
                if (p == use.from) continue;
                if (p->isDead() || !p->hasSkill(this) || p->tag["Weipo_Wuxiao"].toBool()) continue;
                if (p->getHandcardNum() >= p->getMaxHp()) continue;
                room->sendCompulsoryTriggerLog(p, objectName(), true, true);
                p->drawCards(p->getMaxHp() - p->getHandcardNum(), objectName());
                p->tag["weipo_" + use.card->toString()] = p->getHandcardNum() + 1;
            }
        } else {
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card->isKindOf("Slash") && !use.card->isNDTrick()) return false;
            foreach (ServerPlayer *p, room->getAllPlayers(true)) {
                int n = p->tag["weipo_" + use.card->toString()].toInt() - 1;
                if (n >= 0) {
                    p->tag.remove("weipo_" + use.card->toString());
                    if (p->isDead() || p->getHandcardNum() >= n) continue;
                    p->tag["Weipo_Wuxiao"] = true;
                    if (use.from->isAlive() && !p->isKongcheng()) {
                        const Card *c = room->askForExchange(p, "weipo", 1, 1, false, "@weipo-give:" + use.from->objectName());
                        CardMoveReason reason(CardMoveReason::S_REASON_GIVE, p->objectName(), use.from->objectName(), "weipo", QString());
                        room->obtainCard(use.from, c, reason, false);
                    }
                }
            }
        }
        return false;
    }
};

MinsiCard::MinsiCard()
{
    target_fixed = true;
}

void MinsiCard::use(Room *, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    source->drawCards(2 * subcardsLength(), "minsi");
}

class MinsiVS : public ViewAsSkill
{
public:
    MinsiVS() : ViewAsSkill("minsi")
    {
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        if (Self->isJilei(to_select)) return false;
        int num = 0;
        foreach (const Card *card, selected)
            num += card->getNumber();
        return num + to_select->getNumber() <= 13;
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        int num = 0;
        foreach (const Card *card, cards)
            num += card->getNumber();
        if (num != 13) return NULL;

        MinsiCard *c = new MinsiCard;
        c->addSubcards(cards);
        return c;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("MinsiCard");
    }
};

class Minsi : public TriggerSkill
{
public:
    Minsi() : TriggerSkill("minsi")
    {
        events << CardsMoveOneTime;
        view_as_skill = new MinsiVS;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (move.reason.m_skillName != objectName() || move.to != player || move.to_place != Player::PlaceHand) return false;
        QStringList minsi_black = player->property("minsi_black").toString().split("+");
        QVariantList minsi_red = player->tag["minsi_red"].toList();
        QList<int> hands = player->handCards();
        foreach (int id, move.card_ids) {
            if (!hands.contains(id)) continue;
            room->setCardTip(id, objectName());
            const Card *card = Sanguosha->getCard(id);
            if (card->isRed()) {
                //room->ignoreCards(player, id); //万一之后有什么技能让红色牌视为黑色，这些牌需要计入手牌数？
                if (minsi_red.contains(id)) continue;
                minsi_red << id;
            } else if (card->isBlack()) {
                if (minsi_black.contains(QString::number(id))) continue;
                minsi_black << QString::number(id);
            }
        }
        room->setPlayerProperty(player, "minsi_black", minsi_black.join("+"));
        player->tag["minsi_red"] = minsi_red;
        return false;
    }
};

class MinsiEffect : public TriggerSkill
{
public:
    MinsiEffect() : TriggerSkill("#minsi-effect")
    {
        events << EventPhaseChanging << EventPhaseProceeding;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseChanging) {
            if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
            player->tag.remove("minsi_red");
            room->setPlayerProperty(player, "minsi_black", QString());
            foreach (int id, player->handCards() + player->getEquipsId())
                room->setCardTip(id, "-minsi");
        } else {
            if (player->getPhase() != Player::Discard) return false;
            QVariantList minsi_red = player->tag["minsi_red"].toList();
            if (minsi_red.isEmpty()) return false;
            room->ignoreCards(player, ListV2I(minsi_red));
        }
        return false;
    }
};

class MinsiTargetMod : public TargetModSkill
{
public:
    MinsiTargetMod() : TargetModSkill("#minsi-target")
    {
        frequency = NotFrequent;
        pattern = "^SkillCard";
    }

    int getDistanceLimit(const Player *from, const Card *card, const Player *) const
    {
        QStringList minsi_black = from->property("minsi_black").toString().split("+");
        if ((!card->isVirtualCard() || card->subcardsLength() == 1) && minsi_black.contains(QString::number(card->getEffectiveId()))
                && card->isBlack())
            return 1000;
        else
            return 0;
    }
};

JijingCard::JijingCard()
{
    mute = true;
    will_throw = false;
    target_fixed = true;
}

void JijingCard::onUse(Room *, CardUseStruct &) const
{
}

class JijingVS : public ViewAsSkill
{
public:
    JijingVS() : ViewAsSkill("jijing")
    {
        response_pattern = "@@jijing";
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        if (Self->isJilei(to_select)) return false;
        int judge_num = Self->property("jijing_judge").toInt();
        if (judge_num <= 0) return false;
        int num = 0;
        foreach (const Card *card, selected)
            num += card->getNumber();
        return num + to_select->getNumber() <= judge_num;
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        int judge_num = Self->property("jijing_judge").toInt();
        if (judge_num <= 0) return NULL;
        int num = 0;
        foreach (const Card *card, cards)
            num += card->getNumber();
        if (num != judge_num) return NULL;

        JijingCard *card = new JijingCard;
        card->addSubcards(cards);
        return card;
    }
};

class Jijing : public MasochismSkill
{
public:
    Jijing() : MasochismSkill("jijing")
    {
        view_as_skill = new JijingVS;
    }

    void onDamaged(ServerPlayer *player, const DamageStruct &) const
    {
        if (!player->askForSkillInvoke(this)) return;
        Room *room = player->getRoom();
        room->broadcastSkillInvoke(objectName());

        JudgeStruct judge;
        judge.reason = objectName();
        judge.who = player;
        judge.pattern = ".";
        judge.play_animation = false;
        room->judge(judge);

        int number = judge.pattern.toInt();

        if (number <= 0) {
            room->recover(player, RecoverStruct("jijing", player));
            return;
        }

        room->setPlayerProperty(player, "jijing_judge", number);
        const Card *card = room->askForUseCard(player, "@@jijing", "@jijing:" + QString::number(number), -1, Card::MethodDiscard);
        room->setPlayerProperty(player, "jijing_judge", 0);
        if (!card) return;
        CardMoveReason reason(CardMoveReason::S_REASON_THROW, player->objectName(), "jijing", QString());
        room->throwCard(card, reason, player);
        room->recover(player, RecoverStruct("jijing", player));
    }
};

class JijingJudge : public TriggerSkill
{
public:
    JijingJudge() : TriggerSkill("#jijing-judge")
    {
        events << FinishJudge;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent, Room *, ServerPlayer *, QVariant &data) const
    {
        JudgeStruct *judge = data.value<JudgeStruct *>();
        if (judge->reason != "jijing") return false;
        judge->pattern = QString::number(judge->card->getNumber());
        return false;
    }
};

class Zhuide : public TriggerSkill
{
public:
    Zhuide() : TriggerSkill("zhuide")
    {
        events << Death;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->hasSkill(this);
    }

    int getDraw(const QString &name, Room *room) const
    {
        QList<int> ids;
        foreach (int id, room->getDrawPile()) {
            const Card *card = Sanguosha->getCard(id);
            if ((name == "slash" && card->isKindOf("Slash")) || card->objectName() == name)
                ids << id;
        }
        if (ids.isEmpty()) return -1;
        return ids.at(qrand() % ids.length());
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DeathStruct death = data.value<DeathStruct>();
        if (death.who != player)
            return false;

        ServerPlayer *target = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@zhuide-invoke", true, true);
        if (!target) return false;
        room->broadcastSkillInvoke(objectName());

        QStringList names;
        foreach (int id, room->getDrawPile()) {
            const Card *card = Sanguosha->getCard(id);
            if (!card->isKindOf("BasicCard")) continue;
            QString name = card->objectName();
            if (card->isKindOf("Slash"))
                name = "slash";
            if (names.contains(name)) continue;
            names << name;
        }
        if (names.isEmpty()) return false;

        QList<int> draw_ids, four;
        foreach (QString name, names) {
            int id = getDraw(name, room);
            if (id <0) continue;
            draw_ids << id;
        }
        if (draw_ids.isEmpty()) return false;

        int num = qMin(4, draw_ids.length());
        for (int i = 0; i < num; i++) {
            int id = draw_ids.at(qrand() % draw_ids.length());
            four << id;
            draw_ids.removeOne(id);
        }

        CardsMoveStruct move;
        move.card_ids = four;
        move.from = NULL;
        move.to = target;
        move.to_place = Player::PlaceHand;
        move.reason = CardMoveReason(CardMoveReason::S_REASON_DRAW, target->objectName(), objectName(), QString());
        room->moveCardsAtomic(move, true);

        return false;
    }
};



class TenyearDaoji : public TriggerSkill
{
public:
    TenyearDaoji() : TriggerSkill("tenyeardaoji")
    {
        events << CardUsed;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("Weapon")) return false;
        room->addPlayerMark(player, "tenyeardaoji-Keep");
        if (player->getMark("tenyeardaoji-Keep") != 1) return false;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->isDead() || !p->hasSkill(this) || !p->askForSkillInvoke(this, player)) continue;
            room->broadcastSkillInvoke(this);
            QStringList choices;
            if (room->CardInTable(use.card))
                choices << "obtain=" + use.card->objectName();
            choices << "limit=" + player->objectName();
            if (room->askForChoice(p, objectName(), choices.join("+"), data).startsWith("obtain"))
                room->obtainCard(p, use.card);
            else {
                if (player->isDead()) continue;
                room->addPlayerMark(player, "tenyeardaoji_limit-Clear");
            }
        }
        return false;
    }
};

class TenyearDaojiLimit : public CardLimitSkill
{
public:
    TenyearDaojiLimit() : CardLimitSkill("#tenyeardaoji-limit")
    {
    }

    QString limitList(const Player *) const
    {
        return "use,response";
    }

    QString limitPattern(const Player *target) const
    {
        if (target->getMark("tenyeardaoji_limit-Clear") > 0)
            return "Slash";
        return QString();
    }
};

class Fuzhong : public TriggerSkill
{
public:
    Fuzhong() : TriggerSkill("fuzhong")
    {
        events << CardsMoveOneTime << DrawNCards << EventPhaseStart;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == CardsMoveOneTime) {
            if (room->getTag("FirstRound").toBool()) return false;
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.to != player || player->hasFlag("CurrentPlayer") || move.to_place != Player::PlaceHand) return false;
            room->sendCompulsoryTriggerLog(player, this);
            player->gainMark("&fzzhong");
        } else if (event == DrawNCards) {
            DrawStruct draw = data.value<DrawStruct>();
			if (draw.reason!="draw_phase"||player->getMark("&fzzhong") < 1) return false;
            LogMessage log;
            log.type = "#ZhenguEffect";
            log.from = player;
            log.arg = "fuzhong";
            room->sendLog(log);
            room->notifySkillInvoked(player, "fuzhong");
            room->broadcastSkillInvoke("fuzhong");
			draw.num++;
			data = QVariant::fromValue(draw);
        } else {
            if (player->getPhase() != Player::Finish) return false;
            if (player->getMark("&fzzhong") < 4) return false;
            ServerPlayer *to = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@fuzhong-damage", false, true);
            room->broadcastSkillInvoke(this);
            room->damage(DamageStruct("fuzhong", player, to));
            player->loseMark("&fzzhong", 4);
        }
        return false;
    }
};

class FuzhongMax : public MaxCardsSkill
{
public:
    FuzhongMax() : MaxCardsSkill("#fuzhong-max")
    {
    }

    int getExtra(const Player *target) const
    {
        if (target->hasSkill("fuzhong") && target->getMark("&fzzhong") >= 3)
            return 3;
        else
            return 0;
    }
};

class FuzhongDistance : public DistanceSkill
{
public:
    FuzhongDistance() : DistanceSkill("#fuzhong-distance")
    {
    }

    int getCorrect(const Player *from, const Player *) const
    {
        if (from->hasSkill("fuzhong") && from->getMark("&fzzhong") >= 2)
            return -2;
        else
            return 0;
    }
};


PingjianDialog *PingjianDialog::getInstance()
{
    static PingjianDialog *instance;
    if (instance == NULL)
        instance = new PingjianDialog();

    return instance;
}

PingjianDialog::PingjianDialog()
{
    setObjectName("pingjian");
    setWindowTitle(Sanguosha->translate("pingjian"));
    group = new QButtonGroup(this);

    button_layout = new QVBoxLayout;
    setLayout(button_layout);
    connect(group, SIGNAL(buttonClicked(QAbstractButton *)), this, SLOT(selectSkill(QAbstractButton *)));
}

void PingjianDialog::popup()
{
    Self->tag.remove(objectName());
    foreach (QAbstractButton *button, group->buttons()) {
        button_layout->removeWidget(button);
        group->removeButton(button);
        delete button;
    }

    QStringList pingjian_skills = Self->property("pingjian_has_used_skills").toStringList();
    QStringList ava_generals;
    QStringList general_names = Sanguosha->getLimitedGeneralNames();
    foreach (QString general_name, general_names) {
        if (ava_generals.contains(general_name)) continue;
        const General *general = Sanguosha->getGeneral(general_name);
        if (!general) continue;
        foreach (const Skill *skill, general->getSkillList()) {
            if (!skill->isVisible() || skill->objectName() == "pingjian") continue;
            if (pingjian_skills.contains(skill->objectName())) continue;
            if (!skill->inherits("ViewAsSkill")) continue;

            const ViewAsSkill *vs = Sanguosha->getViewAsSkill(skill->objectName());
            if (!vs || !vs->isEnabledAtPlay(Self)) continue;

            QString translation = skill->getDescription();
            if (!translation.contains("出牌阶段限一次，") && !translation.contains("阶段技，") && !translation.contains("出牌阶段限一次。")
                    && !translation.contains("阶段技。")) continue;
            if (translation.contains("，出牌阶段限一次") || translation.contains("，阶段技") || translation.contains("（出牌阶段限一次") ||
                    translation.contains("（阶段技")) continue;
            ava_generals << general_name;
        }
    }

    QStringList generals;
    for (int i = 1; i <= 3; i++) {
        if (ava_generals.isEmpty()) break;
        QString general = ava_generals.at(qrand() % ava_generals.length());
        generals << general;
        ava_generals.removeOne(general);
    }
    if (generals.isEmpty()) return;

    foreach (QString general, generals) {
        bool has_general_button = false;

        foreach (const Skill *skill, Sanguosha->getGeneral(general)->getSkillList()) {
            if (!skill->isVisible() || skill->objectName() == "pingjian") continue;
            if (pingjian_skills.contains(skill->objectName())) continue;
            if (!skill->inherits("ViewAsSkill")) continue;

            const ViewAsSkill *vs = Sanguosha->getViewAsSkill(skill->objectName());
            if (!vs || !vs->isEnabledAtPlay(Self)) continue;

            QString translation = skill->getDescription();
            if (!translation.contains("出牌阶段限一次，") && !translation.contains("阶段技，") && !translation.contains("出牌阶段限一次。")
                    && !translation.contains("阶段技。")) continue;
            if (translation.contains("，出牌阶段限一次") || translation.contains("，阶段技") || translation.contains("（出牌阶段限一次") ||
                    translation.contains("（阶段技")) continue;

            if (!has_general_button) {
                has_general_button = true;
                QAbstractButton *button = createSkillButton(general);
                button->setEnabled(false);
                button_layout->addWidget(button);
            }

            QAbstractButton *button = createSkillButton(skill->objectName());
            button->setEnabled(true);
            button_layout->addWidget(button);
        }
    }

    exec();
}

void PingjianDialog::selectSkill(QAbstractButton *button)
{
    Self->tag[objectName()] = button->objectName();
    emit onButtonClick();
    accept();
}

QAbstractButton *PingjianDialog::createSkillButton(const QString &skill_name)
{
    const Skill *skill = Sanguosha->getSkill(skill_name);
    if (!skill) {
        const General *general = Sanguosha->getGeneral(skill_name);
        if (!general)
            return NULL;
    }

    QCommandLinkButton *button = new QCommandLinkButton(Sanguosha->translate(skill_name));
    button->setObjectName(skill_name);
    if (skill)
        button->setToolTip(skill->getDescription());

    group->addButton(button);
    return button;
}

PingjianCard::PingjianCard()
{
    will_throw = false;
    handling_method = Card::MethodNone;
}

/*bool PingjianCard::targetFixed() const
{
    QString skill_name = Self->tag["pingjian"].toString();
    if (skill_name.isEmpty()) return false;

    const ViewAsSkill *vs_skill = Sanguosha->getViewAsSkill(skill_name);
    if (vs_skill) {
        QList<const Card *> cards;
        foreach (int id, subcards)
            cards << Sanguosha->getCard(id);
        const Card *card = vs_skill->viewAs(cards);
        return card && card->targetFixed();
    }
    return false;
}*/

bool PingjianCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    QString skill_name = Self->tag["pingjian"].toString();
    if (skill_name.isEmpty()) return false;

    const ViewAsSkill *vs_skill = Sanguosha->getViewAsSkill(skill_name);
    if (vs_skill) {
        QList<const Card *> cards;
        foreach (int id, subcards)
            cards << Sanguosha->getCard(id);
        const Card *card = vs_skill->viewAs(cards);
        return card && card->targetFilter(targets, to_select, Self);
    }
    return false;
}

bool PingjianCard::targetsFeasible(const QList<const Player *> &targets, const Player *Self) const
{
    QString skill_name = Self->tag["pingjian"].toString();
    if (skill_name.isEmpty()) return false;

    const ViewAsSkill *vs_skill = Sanguosha->getViewAsSkill(skill_name);
    if (vs_skill) {
        QList<const Card *> cards;
        foreach (int id, subcards)
            cards << Sanguosha->getCard(id);
        const Card *card = vs_skill->viewAs(cards);
        return card && card->targetsFeasible(targets, Self);
    }
    return false;
}

void PingjianCard::onUse(Room *room, CardUseStruct &card_use) const
{
    QString skill_name = getUserString();
    if (skill_name.isEmpty()) return;

    QStringList skills = card_use.from->property("pingjian_has_used_skills").toStringList();
    skills << skill_name;
    room->setPlayerProperty(card_use.from, "pingjian_has_used_skills", skills);

    const ViewAsSkill *vs_skill = Sanguosha->getViewAsSkill(skill_name);
    if (vs_skill) {
        QList<const Card *> cards;
        foreach (int id, subcards)
            cards << Sanguosha->getCard(id);
        const Card *card = vs_skill->viewAs(cards);
        if (card) {
            const Skill *skill = Sanguosha->getSkill(skill_name);
            if (skill) {
                RoomThread *thread = room->getThread();
                if (skill->inherits("TriggerSkill")) {
                    const TriggerSkill *trigger_skill = qobject_cast<const TriggerSkill *>(skill);
                    thread->addTriggerSkill(trigger_skill);
                }
                foreach (const Skill *related_skill, Sanguosha->getRelatedSkills(skill_name)) {
                    if (!related_skill->isVisible() && related_skill->inherits("TriggerSkill")) {
                        const TriggerSkill *trigger_skill = qobject_cast<const TriggerSkill *>(related_skill);
                        thread->addTriggerSkill(trigger_skill);
                    }
                }
            }

            LogMessage log;
            log.from = card_use.from;
            log.type = "#InvokeSkill";
            log.arg = "pingjian";
            room->sendLog(log);
            room->notifySkillInvoked(card_use.from, "pingjian");
            room->broadcastSkillInvoke("pingjian");
            room->addPlayerHistory(card_use.from, "PingjianCard");

            if (!card->isMute())
                room->broadcastSkillInvoke(skill_name);

            room->addPlayerHistory(card_use.from, card->getClassName());

            CardUseStruct new_card_use;
            new_card_use.card = card;
            new_card_use.from = card_use.from;
            new_card_use.to = card_use.to;

            card->onUse(room, new_card_use);
        }
    }
}

class PingjianVS : public ViewAsSkill
{
public:
    PingjianVS() : ViewAsSkill("pingjian")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("PingjianCard");
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        QString skill_name = Self->tag["pingjian"].toString();
        if (skill_name.isEmpty()) return false;
        const ViewAsSkill *vs_skill = Sanguosha->getViewAsSkill(skill_name);
        if (vs_skill) return vs_skill->viewFilter(selected, to_select);
        return false;
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        QString skill_name = Self->tag["pingjian"].toString();
        if (skill_name.isEmpty()) return NULL;
        const ViewAsSkill *vs_skill = Sanguosha->getViewAsSkill(skill_name);
        if (vs_skill) {
            const Card *card = vs_skill->viewAs(cards);
            if (card) {
                PingjianCard *pj = new PingjianCard;
                pj->addSubcards(cards);
                pj->setUserString(skill_name);
                return pj;
            }
        }
        return NULL;
    }
};

class Pingjian : public TriggerSkill
{
public:
    Pingjian() : TriggerSkill("pingjian")
    {
        events << Damaged << EventPhaseStart;
        view_as_skill = new PingjianVS;
    }

    QDialog *getDialog() const
    {
        return PingjianDialog::getInstance();
    }

    void getpingjianskill(ServerPlayer *source, const QString &str, const QString &strr, TriggerEvent event, QVariant &data) const
    {
        Room *room = source->getRoom();
        QStringList pingjian_skills = source->property("pingjian_has_used_skills").toStringList();
        QStringList ava_generals;
        QStringList general_names = Sanguosha->getLimitedGeneralNames();
        foreach (QString general_name, general_names) {
            if (ava_generals.contains(general_name)) continue;
            const General *general = Sanguosha->getGeneral(general_name);
            foreach (const Skill *skill, general->getSkillList()) {
                if (!skill->isVisible() || skill->objectName() == "pingjian") continue;
                if (pingjian_skills.contains(skill->objectName())) continue;

                if (!skill->inherits("TriggerSkill")) continue;
                const TriggerSkill *triggerskill = Sanguosha->getTriggerSkill(skill->objectName());
                if (!triggerskill) continue;
                bool has_event = false;
                if (triggerskill->hasEvent(event))
                    has_event = true;
                else {
                    foreach (const Skill *related_sk, Sanguosha->getRelatedSkills(skill->objectName())) {
                        if (!related_sk || !related_sk->inherits("TriggerSkill")) continue;
                        const TriggerSkill *related_trigger = Sanguosha->getTriggerSkill(related_sk->objectName());
                        if (!related_trigger || !related_trigger->hasEvent(event)) continue;
                        has_event = true;
                    }
                }
                if (!has_event) continue;

                QString translation = skill->getDescription();
                if (!translation.contains(str) && !strr.isEmpty() && !translation.contains(strr)) continue;
                if (str == "结束阶段" && (translation.contains("的结束阶段") || translation.contains("结束阶段结束"))) continue;
                ava_generals << general_name;
            }
        }

        QStringList generals;
        for (int i = 1; i <= 3; i++) {
            if (ava_generals.isEmpty()) break;
            QString general = ava_generals.at(qrand() % ava_generals.length());
            generals << general;
            ava_generals.removeOne(general);
        }
        if (generals.isEmpty()) return;

        QString general = room->askForGeneral(source, generals);

        QStringList skills;
        foreach (const Skill *skill, Sanguosha->getGeneral(general)->getSkillList()) {
            if (!skill->isVisible() || skill->objectName() == "pingjian") continue;
            if (pingjian_skills.contains(skill->objectName())) continue;

            if (!skill->inherits("TriggerSkill")) continue;
            const TriggerSkill *triggerskill = Sanguosha->getTriggerSkill(skill->objectName());
            if (!triggerskill) continue;
            bool has_event = false;
            if (triggerskill->hasEvent(event))
                has_event = true;
            else {
                foreach (const Skill *related_sk, Sanguosha->getRelatedSkills(skill->objectName())) {
                    if (!related_sk || !related_sk->inherits("TriggerSkill")) continue;
                    const TriggerSkill *related_trigger = Sanguosha->getTriggerSkill(related_sk->objectName());
                    if (!related_trigger || !related_trigger->hasEvent(event)) continue;
                    has_event = true;
                }
            }
            if (!has_event) continue;

            QString translation = skill->getDescription();
            if (!translation.contains(str) && !strr.isEmpty() && !translation.contains(strr)) continue;
            if (str == "结束阶段" && (translation.contains("的结束阶段") || translation.contains("结束阶段结束"))) continue;
            skills << skill->objectName();
        }
        if (skills.isEmpty()) return;

        QString skill_name = room->askForChoice(source, "pingjian", skills.join("+"));
        pingjian_skills << skill_name;
        room->setPlayerProperty(source, "pingjian_has_used_skills", pingjian_skills);

        const TriggerSkill *triggerskill = Sanguosha->getTriggerSkill(skill_name);
        if (!triggerskill) return;
        bool has_event = false;
        if (triggerskill->getTriggerEvents().contains(event))
            has_event = true;
        else {
            foreach (const Skill *related_sk, Sanguosha->getRelatedSkills(skill_name)) {
                if (!related_sk || !related_sk->inherits("TriggerSkill")) continue;
                const TriggerSkill *related_trigger = Sanguosha->getTriggerSkill(related_sk->objectName());
                if (!related_trigger || !related_trigger->hasEvent(event)) continue;
                has_event = true;
                triggerskill = related_trigger;
                break;
            }
        }
        room->setPlayerProperty(source, "pingjian_triggerskill", skill_name);
        if (!has_event || !triggerskill->triggerable(source)) {
            room->setPlayerProperty(source, "pingjian_triggerskill", QString());
            return;
        }

        if (triggerskill->getFrequency(source) == Skill::Wake) {
            bool ok = triggerskill->canWake(event, source, data, room);
            if (!ok) {
                room->setPlayerProperty(source, "pingjian_triggerskill", QString());
                return;
            }
        }

        room->getThread()->addTriggerSkill(triggerskill);
        try {
            triggerskill->trigger(event, room, source, data);
        }
        catch (TriggerEvent triggerEvent) {
            if (triggerEvent == TurnBroken || triggerEvent == StageChange)
                room->setPlayerProperty(source, "pingjian_triggerskill", QString());
            throw triggerEvent;
        }
        room->setPlayerProperty(source, "pingjian_triggerskill", QString());
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == Damaged) {
            if (!player->askForSkillInvoke(this)) return false;
            room->broadcastSkillInvoke(objectName());
            getpingjianskill(player, "你受到伤害后", "你受到1点伤害后", event, data);
        } else if (event == EventPhaseStart) {
            if (player->getPhase() != Player::Finish) return false;
            if (!player->askForSkillInvoke(this)) return false;
            room->broadcastSkillInvoke(objectName());
            getpingjianskill(player, "结束阶段", "结束阶段开始", event, data);
        }
        return false;
    }
};







class Cangchu : public TriggerSkill
{
public:
    Cangchu() : TriggerSkill("cangchu")
    {
        events << GameStart << CardsMoveOneTime;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == GameStart) {
            room->sendCompulsoryTriggerLog(player, objectName(), true, true);
            player->gainMark("&ccliang", qMin(3, room->alivePlayerCount()));
        } else {
            if (room->getTag("FirstRound").toBool()) return false;
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.to && move.to->isAlive() && move.to_place == Player::PlaceHand && move.to->getMark("cangchu-Clear") <= 0
				&& !move.to->hasFlag("CurrentPlayer") && move.to == player && room->hasCurrent()) {
                int mark = player->getMark("&ccliang");
                if (mark >= room->alivePlayerCount()) return false;
                room->sendCompulsoryTriggerLog(player, objectName(), true, true);
                room->addPlayerMark(player, "cangchu-Clear");
                player->gainMark("&ccliang");
            }
        }
        return false;
    }
};

class CangchuKeep : public MaxCardsSkill
{
public:
    CangchuKeep() : MaxCardsSkill("#cangchu-keep")
    {
    }

    int getExtra(const Player *target) const
    {
        if (target->hasSkill("cangchu"))
            return target->getMark("&ccliang");
        else
            return 0;
    }
};

class Liangying : public PhaseChangeSkill
{
public:
    Liangying() : PhaseChangeSkill("liangying")
    {
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Discard) return false;
        int mark = player->getMark("&ccliang");
        if (mark <= 0 || !player->askForSkillInvoke(objectName())) return false;
        room->broadcastSkillInvoke(objectName());

        QStringList nums;
        for (int i = 1; i <= mark; i++)
            nums << QString::number(i);

        QString num = room->askForChoice(player, objectName(), nums.join("+"));
        player->drawCards(num.toInt(), objectName());
        if (player->isDead() || player->isKongcheng()) return false;

        QList<ServerPlayer *> alives = room->getAlivePlayers(), tos;
        while (!alives.isEmpty()) {
            if (player->isDead() || player->isKongcheng() || alives.isEmpty()) break;
            if (tos.length() >= num.toInt()) break;
            QList<int> hands = player->handCards();
            ServerPlayer *to = room->askForYiji(player, hands, objectName(), false, false, false, 1, alives, CardMoveReason(), "liangying-give");
            tos << to;
            alives.removeOne(to);
            room->addPlayerMark(to, "liangying-Clear");
        }

        foreach (ServerPlayer *p, room->getAllPlayers(true)) {
            if (p->getMark("liangying-Clear") > 0)
                room->setPlayerMark(p, "liangying-Clear", 0);
        }
        return false;
    }
};

class Shishou : public TriggerSkill
{
public:
    Shishou() : TriggerSkill("shishou")
    {
        events << CardUsed << Damaged << EventPhaseStart;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == CardUsed) {
            const Card *card = data.value<CardUseStruct>().card;
            if (!card->isKindOf("Analeptic")) return false;
            if (player->getMark("&ccliang") <= 0) return false;
            room->sendCompulsoryTriggerLog(player, objectName(), true, true);
            player->loseMark("&ccliang");
        } else if (event == Damaged) {
            DamageStruct damage = data.value<DamageStruct>();
            if (damage.nature != DamageStruct::Fire) return false;
            int lose = qMin(player->getMark("&ccliang"), damage.damage);
            if (lose <= 0) return false;
            room->sendCompulsoryTriggerLog(player, objectName(), true, true);
            player->loseMark("&ccliang");
        } else {
            if (player->getPhase() != Player::Start) return false;
            if (player->getMark("&ccliang") > 0) return false;
            room->sendCompulsoryTriggerLog(player, objectName(), true, true);
            room->loseHp(HpLostStruct(player, 1, objectName(), player));
        }
        return false;
    }
};




class TenyearYixiang : public TriggerSkill
{
public:
    TenyearYixiang() : TriggerSkill("tenyearyixiang")
    {
        events << PreCardUsed << PreCardResponded << DamageCaused << CardEffected << CardUsed;
        frequency = Compulsory;
    }

    int getPriority(TriggerEvent triggerEvent) const
    {
        if (triggerEvent == PreCardUsed || triggerEvent == PreCardResponded)
            return 5;
        return TriggerSkill::getPriority(triggerEvent);
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == DamageCaused) {
            DamageStruct damage = data.value<DamageStruct>();
            if (damage.card && damage.card->hasFlag("tenyearyixiang_first_card") && damage.to->isAlive() && damage.to->hasSkill(this)) {
                if (damage.to->getPhase() == Player::Play) return false;
                room->sendCompulsoryTriggerLog(damage.to, objectName(), true, true);
                damage.damage -= 1;
                data = QVariant::fromValue(damage);
                if (damage.damage <= 0)
                    return true;
            }
        } else if (event == CardEffected) {
            if (!player->hasSkill(this) || player->getPhase() == Player::Play) return false;
            const Card *card = data.value<CardEffectStruct>().card;
            if (!card->isBlack() || !card->hasFlag("tenyearyixiang_second_card")) return false;
            room->sendCompulsoryTriggerLog(player, objectName(), true, true);
            return true;
        } else if (event == CardUsed) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card->isKindOf("DelayedTrick") || !use.card->isBlack() || !use.card->hasFlag("tenyearyixiang_second_card")) return false;
            if (!use.to.first()->hasSkill(this)) return false;
            room->sendCompulsoryTriggerLog(use.to.first(), objectName(), true, true);
            return true;
        } else {
            if (player->getPhase() != Player::Play) return false;
            const Card *card = NULL;
            if (event == PreCardUsed)
                card = data.value<CardUseStruct>().card;
            else {
                CardResponseStruct res = data.value<CardResponseStruct>();
                if (!res.m_isUse) return false;
                card = res.m_card;
            }
            if (!card || card->isKindOf("SkillCard")) return false;
            room->addPlayerMark(player, "tenyearyixiang_num-PlayClear");
            int mark = player->getMark("tenyearyixiang_num-PlayClear");
            if (mark == 1)
                room->setCardFlag(card, "tenyearyixiang_first_card");
            else if (mark == 2)
                room->setCardFlag(card, "tenyearyixiang_second_card");
        }
        return false;
    }
};

class TenyearYirang : public PhaseChangeSkill
{
public:
    TenyearYirang(const QString &tenyearyirang) : PhaseChangeSkill(tenyearyirang), tenyearyirang(tenyearyirang)
    {
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Play) return false;
        DummyCard *dummy = new DummyCard();
        foreach (const Card *c, player->getCards("he")) {
            if (!c->isKindOf("BasicCard"))
                dummy->addSubcard(c);
        }
        if (dummy->subcardsLength() > 0) {
            QList<ServerPlayer *> players;
            foreach(ServerPlayer *p, room->getOtherPlayers(player)) {
                if (p->getMaxHp() > player->getMaxHp() || tenyearyirang == "secondtenyearyirang")
                    players << p;
            }
            if (!players.isEmpty()) {
                ServerPlayer *target = room->askForPlayerChosen(player, players, objectName(), "@yirang-invoke", true, true);
                if (target) {
                    room->broadcastSkillInvoke(objectName());
                    CardMoveReason reason(CardMoveReason::S_REASON_GIVE, player->objectName(), target->objectName(), "yirang", QString());
                    room->obtainCard(target, dummy, reason, false);

                    if (target->getMaxHp() > player->getMaxHp())
                        room->gainMaxHp(player, target->getMaxHp() - player->getMaxHp(), objectName());
                    else if (target->getMaxHp() < player->getMaxHp() && tenyearyirang == "tenyearyirang")
                        room->loseMaxHp(player, player->getMaxHp() - target->getMaxHp(), objectName());

                    int n = qMin(dummy->subcardsLength(), player->getMaxHp() - player->getHp());
                    if (n > 0)
                        room->recover(player, RecoverStruct(player, NULL, n, tenyearyirang));
                }
            }
        }
        delete dummy;
        return false;
    }
private:
    QString tenyearyirang;
};







class Mouni : public PhaseChangeSkill
{
public:
    Mouni(const QString &mouni) : PhaseChangeSkill(mouni), mouni(mouni)
    {
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Start) return false;

        QList<const Card *> slashs;
        foreach (const Card *c, player->getHandcards()) {
            if (c->isKindOf("Slash"))
                slashs << c;
        }
        if (slashs.isEmpty()) return false;

        QList<ServerPlayer *> targets;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (player->canSlash(p, NULL, false))
                targets << p;
        }
        if (targets.isEmpty()) return false;

        ServerPlayer * target = room->askForPlayerChosen(player, targets, objectName(), "@" + mouni + "-invoke", true, true);
        if (!target) return false;
        room->broadcastSkillInvoke(objectName());

        try {
            int use_time = 0;
            while (!slashs.isEmpty()) {
                if (player->isDead() || target->hasFlag(mouni + "_dying")) break;
                foreach (const Card *c, slashs) {
                    if (!c->isKindOf("Slash") || !player->canSlash(target, c, false)) continue;
                    use_time++;
                    room->setPlayerMark(player, mouni + "-Clear", 1);
                    room->setCardFlag(c, mouni + "_used_slash");
                    room->useCard(CardUseStruct(c, player, target));
                    break;
                }

                slashs.clear();
                foreach (const Card *c, player->getHandcards()) {
                    if (c->isKindOf("Slash") && player->canSlash(target, c, false))
                        slashs << c;
                }
                room->getThread()->delay();
            }
            target->setFlags("-" + mouni + "_dying");

            int damage = room->getTag(mouni + "_damage_slashs").toInt();
            room->removeTag(mouni + "_damage_slashs");
            if (player->isAlive()) {
                if (damage < use_time) {
                    if (!player->isSkipped(Player::Play))
                        player->skip(Player::Play);
                    if (mouni == "secondmouni" && !player->isSkipped(Player::Discard))
                        player->skip(Player::Discard);
                }
            }
        }
        catch (TriggerEvent triggerEvent) {
            if (triggerEvent == TurnBroken || triggerEvent == StageChange) {
                target->setFlags("-" + mouni + "_dying");
                room->removeTag(mouni + "_damage_slashs");
            }
            throw triggerEvent;
        }

        return false;
    }
private:
    QString mouni;
};

class MouniDying : public TriggerSkill
{
public:
    MouniDying(const QString &mouni) : TriggerSkill("#" + mouni + "-dying"), mouni(mouni)
    {
        events << EnterDying << DamageDone;
    }

    int getPriority(TriggerEvent) const
    {
        return 5;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EnterDying) {
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (p->getMark(mouni + "-Clear") <= 0) continue;
                player->setFlags(mouni + "_dying");
                break;
            }
        } else {
            DamageStruct d = data.value<DamageStruct>();
            if (!d.card || !d.card->hasFlag(mouni + "_used_slash")) return false;
            room->setCardFlag(d.card, "-" + mouni + "_used_slash");
            int damage = room->getTag(mouni + "_damage_slashs").toInt();
            damage++;
            room->setTag(mouni + "_damage_slashs", damage);
        }
        return false;
    }
private:
    QString mouni;
};

class Zongfan : public TriggerSkill
{
public:
    Zongfan() : TriggerSkill("zongfan")
    {
        events << EventPhaseChanging << EventPhaseSkipped;
        frequency = Wake;
        waked_skills = "zhangu";
    }

    bool canWake(TriggerEvent event, ServerPlayer *player, QVariant &data, Room *) const
    {
        if (event==EventPhaseSkipped){
            if (player->getPhase() != Player::Play) return false;
            player->addMark("zongfanSkipPlay-Clear");
			return false;
		}
		if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
        if (player->getMark("zongfan") > 0) return false;
        if (player->canWake(objectName())) return true;
        if (player->getMark("zongfanSkipPlay-Clear") > 0) return false;
        if (player->getMark("mouni-Clear") <= 0) return false;
        return true;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        room->sendCompulsoryTriggerLog(player, objectName(), true, true);
        room->doSuperLightbox(player, "zongfan");
        room->setPlayerMark(player, "zongfan", 1);

        QList<int> ids = player->handCards();
        int n = room->askForyiji(player, ids, objectName()).length();
        if (player->isDead()) return false;

        n = qMin(n, 5);
        if (room->changeMaxHpForAwakenSkill(player, n, objectName())) {
            room->recover(player, RecoverStruct(player, NULL, qMin(n, player->getMaxHp() - player->getHp()), "zongfan"));
            if (player->isDead()) return false;
            room->handleAcquireDetachSkills(player, "-mouni|zhangu");
        }
        return false;
    }
};

class Zhangu : public PhaseChangeSkill
{
public:
    Zhangu() : PhaseChangeSkill("zhangu")
    {
        frequency = Compulsory;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::RoundStart) return false;
        if (player->getMaxHp() <= 1) return false;
        if (!player->isKongcheng() && !player->getEquips().isEmpty()) return false;

        room->sendCompulsoryTriggerLog(player, objectName(), true, true);
        room->loseMaxHp(player, 1, objectName());
        if (player->isDead()) return false;

        QList<int> basics, tricks, equips;
        foreach (int id, room->getDrawPile()) {
            const Card *c = Sanguosha->getCard(id);
            if (c->isKindOf("BasicCard"))
                basics << id;
            else if (c->isKindOf("TrickCard"))
                tricks << id;
            else if (c->isKindOf("EquipCard"))
                equips << id;
        }
        DummyCard *dummy = new DummyCard;
        dummy->deleteLater();
        if (!basics.isEmpty()) {
            int basic = basics.at(qrand() % basics.length());
            dummy->addSubcard(basic);
        }
        if (!tricks.isEmpty()) {
            int trick = tricks.at(qrand() % tricks.length());
            dummy->addSubcard(trick);
        }
        if (!equips.isEmpty()) {
            int equip = equips.at(qrand() % equips.length());
            dummy->addSubcard(equip);
        }
        if (dummy->subcardsLength() <= 0) return false;
        room->obtainCard(player, dummy, true);
        return false;
    }
};

SP3Package::SP3Package()
    : Package("sp3")
{


    General *tenyear_yangyi = new General(this, "tenyear_yangyi", "shu", 3);
    tenyear_yangyi->addSkill(new Juanxia("tenyearjuanxia"));
    tenyear_yangyi->addSkill(new JuanxiaSlash("tenyearjuanxia"));
    tenyear_yangyi->addSkill("dingcuo");
    related_skills.insertMulti("tenyearjuanxia", "#tenyearjuanxia-slash");


    General *tenyear_chendeng = new General(this, "tenyear_chendeng", "qun", 3);
    tenyear_chendeng->addSkill(new Wangzu);
    tenyear_chendeng->addSkill(new Yingrui);
    tenyear_chendeng->addSkill(new Fuyuan);


    General *tenyear_sunluyu = new General(this, "tenyear_sunluyu", "wu", 3, false);
    tenyear_sunluyu->addSkill(new TenyearMeibu("tenyearmeibu"));
    tenyear_sunluyu->addSkill(new TenyearMumu);
    tenyear_sunluyu->addRelateSkill("tenyearzhixi");

    General *second_tenyear_sunluyu = new General(this, "second_tenyear_sunluyu", "wu", 3, false);
    second_tenyear_sunluyu->addSkill(new TenyearMeibu("secondtenyearmeibu"));
    second_tenyear_sunluyu->addSkill(new SecondTenyearMeibuGet);
    second_tenyear_sunluyu->addSkill(new SecondTenyearMumu);
    second_tenyear_sunluyu->addRelateSkill("tenyearzhixi");
    related_skills.insertMulti("secondtenyearmeibu", "#secondtenyearmeibu-get");


    General *second_liuhong = new General(this, "second_liuhong", "qun", 4);
    second_liuhong->addSkill(new SecondYujue);
    second_liuhong->addSkill("tuxing");
    second_liuhong->addRelateSkill("secondzhihu");

    General *sp_hansui = new General(this, "sp_hansui", "qun", 4);
    sp_hansui->addSkill(new SpNiluan);
    sp_hansui->addSkill(new Weiwu);

    General *zhujun = new General(this, "zhujun", "qun", 4);
    zhujun->addSkill(new Gongjian);
    zhujun->addSkill(new GongjianRecord);
    zhujun->addSkill(new FakeMoveSkill("gongjian"));
    zhujun->addSkill(new Kuimang);
    zhujun->addSkill(new KuimangRecord);
    related_skills.insertMulti("gongjian", "#gongjian-record");
    related_skills.insertMulti("gongjian", "#gongjian-fake-move");
    related_skills.insertMulti("kuimang", "#kuimang-record");

    General *tenyear_quyi = new General(this, "tenyear_quyi", "qun", 4);
    tenyear_quyi->addSkill(new TenyearFuqi);
    tenyear_quyi->addSkill("jiaozi");


    General *hanfu = new General(this, "hanfu", "qun", 4);
    hanfu->addSkill(new Jieyingh);
    hanfu->addSkill(new JieyinghInvoke);
    hanfu->addSkill(new JieyinghTargetMod);
    hanfu->addSkill(new Weipo);
    related_skills.insertMulti("jieyingh", "#jieyingh-invoke");
    related_skills.insertMulti("jieyingh", "#jieyingh-target");

    General *wangrong = new General(this, "wangrong", "qun", 3, false);
    wangrong->addSkill(new Minsi);
    wangrong->addSkill(new MinsiEffect);
    wangrong->addSkill(new MinsiTargetMod);
    wangrong->addSkill(new Jijing);
    wangrong->addSkill(new JijingJudge);
    wangrong->addSkill(new Zhuide);
    related_skills.insertMulti("minsi", "#minsi-effect");
    related_skills.insertMulti("minsi", "#minsi-target");
    related_skills.insertMulti("jijing", "#jijing-judge");



    General *tenyear_hucheer = new General(this, "tenyear_hucheer", "qun", 4);
    tenyear_hucheer->addSkill(new TenyearDaoji);
    tenyear_hucheer->addSkill(new TenyearDaojiLimit);
    tenyear_hucheer->addSkill(new Fuzhong);
    tenyear_hucheer->addSkill(new FuzhongMax);
    tenyear_hucheer->addSkill(new FuzhongDistance);
    related_skills.insertMulti("tenyeardaoji", "#tenyeardaoji-limit");
    related_skills.insertMulti("fuzhong", "#fuzhong-max");
    related_skills.insertMulti("fuzhong", "#tenyeardaoji-distance");


    General *xushao = new General(this, "xushao", "qun", 4);
    xushao->addSkill(new Pingjian);







    General *chunyuqiong = new General(this, "chunyuqiong", "qun", 4);
    chunyuqiong->addSkill(new Cangchu);
    chunyuqiong->addSkill(new CangchuKeep);
    chunyuqiong->addSkill(new Liangying);
    chunyuqiong->addSkill(new Shishou);
    related_skills.insertMulti("cangchu", "#cangchu-keep");




    General *second_caosong = new General(this, "second_caosong", "wei", 4);
    second_caosong->addSkill("lilu");
    second_caosong->addSkill("yizhengc");

    General *tenyear_taoqian = new General(this, "tenyear_taoqian", "qun", 3);
    tenyear_taoqian->addSkill("zhaohuo");
    tenyear_taoqian->addSkill(new TenyearYixiang);
    tenyear_taoqian->addSkill(new TenyearYirang("tenyearyirang"));

    General *second_tenyear_taoqian = new General(this, "second_tenyear_taoqian", "qun", 3);
    second_tenyear_taoqian->addSkill("zhaohuo");
    second_tenyear_taoqian->addSkill("tenyearyixiang");
    second_tenyear_taoqian->addSkill(new TenyearYirang("secondtenyearyirang"));








    General *zhangmiao = new General(this, "zhangmiao", "qun", 4);
    zhangmiao->addSkill(new Mouni("mouni"));
    zhangmiao->addSkill(new MouniDying("mouni"));
    zhangmiao->addSkill(new Zongfan);
    zhangmiao->addRelateSkill("zhangu");
    related_skills.insertMulti("mouni", "#mouni-dying");

    General *second_zhangmiao = new General(this, "second_zhangmiao", "qun", 4);
    second_zhangmiao->addSkill(new Mouni("secondmouni"));
    second_zhangmiao->addSkill(new MouniDying("secondmouni"));
    second_zhangmiao->addSkill("zongfan");
    second_zhangmiao->addRelateSkill("zhangu");
    related_skills.insertMulti("secondmouni", "#secondmouni-dying");

    addMetaObject<YingruiCard>();
    addMetaObject<SecondYujueCard>();
    addMetaObject<SpNiluanCard>();
    addMetaObject<WeiwuCard>();
    addMetaObject<JieyinghCard>();
    addMetaObject<MinsiCard>();
    addMetaObject<JijingCard>();
    addMetaObject<PingjianCard>();
    addMetaObject<JinzhiCard>();
    addMetaObject<SecondJinzhiCard>();

    skills << new TenyearZhixi << new Zhihu << new SecondZhihu << new Zhangu;
}

ADD_PACKAGE(SP3)
