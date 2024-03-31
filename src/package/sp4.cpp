#include "sp4.h"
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
#include "wind.h"
#include "json.h"

Meirenji::Meirenji(Suit suit, int number)
    : SingleTargetTrick(suit, number)
{
    setObjectName("__meirenji");
    damage_card = true;
}

bool Meirenji::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    if (Self->isProhibited(to_select, this)) return false;
    int total_num = 1 + Sanguosha->correctCardTarget(TargetModSkill::ExtraTarget, Self, this);
    return targets.length() < total_num && to_select->isMale() && !to_select->isKongcheng() && to_select != Self;
}

void Meirenji::onEffect(CardEffectStruct &effect) const
{
    Room *room = effect.to->getRoom();
    foreach (ServerPlayer *p, room->getAllPlayers()) {
        if (effect.to->isDead() || effect.to->isKongcheng()) break;
        if (p->isDead() || !p->isFemale()) continue;
        int id = room->askForCardChosen(p, effect.to, "h", objectName());
        CardMoveReason reason(CardMoveReason::S_REASON_EXTRACTION, p->objectName());
        room->obtainCard(p, Sanguosha->getCard(id), reason, false);
        if (p->isAlive() && effect.from->isAlive() && !p->isKongcheng()) {
            const Card *card = room->askForCard(p, ".|.|.|hand", "@__meirenji-give:" + effect.from->objectName(),
                                                QVariant::fromValue(effect.from), Card::MethodNone);
            room->giveCard(p, effect.from, card, objectName());
        }
    }
    if (effect.from->isDead() || effect.to->isDead()) return;
    if (effect.from->getHandcardNum() > effect.to->getHandcardNum())
        room->damage(DamageStruct(this, effect.to, effect.from));
    else if (effect.from->getHandcardNum() < effect.to->getHandcardNum())
        room->damage(DamageStruct(this, effect.from, effect.to));
}

Xiaolicangdao::Xiaolicangdao(Suit suit, int number)
    : SingleTargetTrick(suit, number)
{
    setObjectName("__xiaolicangdao");
    damage_card = true;
}

bool Xiaolicangdao::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    if (Self->isProhibited(to_select, this)) return false;
    int total_num = 1 + Sanguosha->correctCardTarget(TargetModSkill::ExtraTarget, Self, this);
    return targets.length() < total_num && to_select != Self;
}

void Xiaolicangdao::onEffect(CardEffectStruct &effect) const
{
    effect.to->drawCards(qMin(5, effect.to->getLostHp()), objectName());
    if (effect.to->isDead()) return;
    effect.to->getRoom()->damage(DamageStruct(this, effect.from->isAlive() ? effect.from : NULL, effect.to));
}

class JingongViewAsSkill : public OneCardViewAsSkill
{
public:
    JingongViewAsSkill(const QString &name) : OneCardViewAsSkill(name), name(name)
    {
        response_or_use = true;
        filter_pattern = "EquipCard,Slash";
    }

    const Card *viewAs(const Card *originalCard) const
    {
        const Card *c = Self->tag.value(name).value<const Card *>();
        if (!c || !c->isAvailable(Self) || Self->isCardLimited(c, Card::MethodUse)) return NULL;
        Card *card = Sanguosha->cloneCard(c->objectName());
        card->setCanRecast(false);
        card->addSubcard(originalCard);
        card->setSkillName(name);
        return card;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getMark(name + "-PlayClear") <= 0;
    }

private:
    QString name;
};

class JingongSkill : public TriggerSkill
{
public:
    JingongSkill(const QString &name) : TriggerSkill(name), name(name)
    {
        events << EventPhaseStart << EventAcquireSkill << PreCardUsed;
        view_as_skill = new JingongViewAsSkill(name);
    }

    int getPriority(TriggerEvent event) const
    {
        if (event == PreCardUsed)
            return 5;
        return TriggerSkill::getPriority(event);
    }

    QDialog *getDialog() const
    {
        return GuhuoDialog::getInstance(name, false, true, true, false, true);
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() == Player::Finish) {
                if (name != "jingong") return false;
                if (player->getMark("damage_point_round") > 0) return false;
                int mark = player->getMark(name + "_used-Clear");
                if (mark <= 0) return false;

                for (int i = 0; i < mark; i++) {
                    if (player->isDead()) break;

                    LogMessage log;
                    log.type = "#ZhenguEffect";
                    log.from = player;
                    log.arg = objectName();
                    room->sendLog(log);

                    room->loseHp(HpLostStruct(player, 1, objectName(), player));
                }
            }

            if (!player->hasSkill(this, true)) return false;
            if (player->getPhase() != Player::Play)
                return false;
        } else if (event == EventAcquireSkill) {
            if (data.toString() != name)
                return false;
        } else if (event == PreCardUsed) {
            if (!player->hasSkill(this, true)) return false;
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->isNDTrick() && use.card->getSkillName() == name) {
                room->addPlayerMark(player, name + "-PlayClear");
                room->addPlayerMark(player, name + "_used-Clear");
                return false;
            }
        }

        QStringList card_names, tricks;
        QList<const TrickCard*> all_tricks = Sanguosha->findChildren<const TrickCard *>();
        foreach (const TrickCard *card, all_tricks) {
            QString name = card->objectName();
            if (name.startsWith("_")) continue;
            if (!ServerInfo.Extensions.contains("!" + card->getPackage()) && card->isNDTrick()
                && !tricks.contains(card->objectName()) && !card->isKindOf("Nullification"))
                tricks << name;
        }
        qShuffle(tricks);
        foreach (QString name, tricks) {
            card_names.append(name);
            if (card_names.length() >= 2) break;
        }
        int n = qrand() % 2;
        if (n == 0)
            card_names << "__meirenji";
        else
            card_names << "__xiaolicangdao";

        QString property_name = name + "_tricks";
        room->setPlayerProperty(player, property_name.toStdString().c_str(), card_names.join("+"));
        return false;
    }

private:
    QString name;
};






class NewTianming : public TriggerSkill
{
public:
    NewTianming() : TriggerSkill("newtianming")
    {
        events << TargetConfirmed;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.to.contains(player) && use.card->isKindOf("Slash") && room->askForSkillInvoke(player, objectName())) {
            room->broadcastSkillInvoke(objectName(), 1);
            room->askForDiscard(player, objectName(), 2, 2, false, true);
            player->drawCards(2, objectName());

            int max = -1000;
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (p->getHp() > max)
                    max = p->getHp();
            }
            if (player->getHp() == max)
                return false;

            QList<ServerPlayer *> maxs;
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (p->getHp() == max)
                    maxs << p;
                if (maxs.size() > 1)
                    return false;
            }
            ServerPlayer *mosthp = maxs.first();
            if (room->askForSkillInvoke(mosthp, objectName())) {
                room->doAnimate(QSanProtocol::S_ANIMATE_INDICATE, player->objectName(), mosthp->objectName());
                int index = 2;
                if (mosthp->isFemale())
                    index = 3;
                room->broadcastSkillInvoke(objectName(), index);
                room->askForDiscard(mosthp, objectName(), 2, 2, false, true);
                mosthp->drawCards(2, objectName());
            }
        }

        return false;
    }
};



















class Xunde : public MasochismSkill
{
public:
    Xunde() : MasochismSkill("xunde")
    {
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    void onDamaged(ServerPlayer *player, const DamageStruct &damage) const
    {
        ServerPlayer *from = damage.from;
        Room *room = player->getRoom();
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (player->isDead()) return;
            if (p->isDead() || !p->hasSkill(this) || p->distanceTo(player) > 1) continue;
            if (!p->askForSkillInvoke(this, player)) continue;
            room->broadcastSkillInvoke(this);

            JudgeStruct judge;
            judge.who = p;
            judge.reason = objectName();
            judge.play_animation = false;
            judge.pattern = ".|.|.|.";
            room->judge(judge);

            QStringList choices;
            const Card *jcard = judge.card;
            if (jcard->getNumber() >= 6 && room->CardInPlace(jcard, Player::DiscardPile) && player->isAlive())
                choices << "obtain=" + player->objectName() + "=" + jcard->objectName();
            if (jcard->getNumber() <= 6 && from && from->isAlive() && !from->isKongcheng())
                choices << "discard=" + from->objectName();
            if (choices.isEmpty()) continue;

            p->tag["XundeJudgeForAI"] = QVariant::fromValue(&judge);
            QString choice = room->askForChoice(p, objectName(), choices.join("+"), QVariant::fromValue(damage));
            p->tag.remove("XundeJudgeForAI");

            if (choice.startsWith("obtain")) {
                if (player->isDead()) continue;
                room->obtainCard(player, jcard);
            } else {
                if (from && from->isAlive() && from->canDiscard(from, "h"))
                    room->askForDiscard(from, objectName(), 1, 1);
            }
        }
    }
};

class Chuanyun : public TriggerSkill
{
public:
    Chuanyun() : TriggerSkill("chuanyun")
    {
        events << TargetSpecified;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("Slash")) return false;
        foreach (ServerPlayer *p, use.to.toSet()) {
            if (player->isDead()) return false;
            if (!p->canDiscard(p, "e")) continue;
            if (!player->askForSkillInvoke(this, p)) continue;
            room->broadcastSkillInvoke(this);

            QList<int> equips = p->getEquipsId();
            foreach (int id, equips) {
                if (!p->canDiscard(p, id))
                    equips.removeOne(id);
            }
            if (equips.isEmpty()) continue;

            int equip = equips.at(qrand() % equips.length());
            room->throwCard(equip, p);
        }
        return false;
    }
};

class Chenjie : public TriggerSkill
{
public:
    Chenjie() : TriggerSkill("chenjie")
    {
        events << AskForRetrial;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->isNude()) return false;
        JudgeStruct *judge = data.value<JudgeStruct *>();
        QStringList prompt_list;
        prompt_list << "@chenjie-card" << judge->who->objectName()
            << objectName() << judge->reason << QString::number(judge->card->getEffectiveId());
        QString prompt = prompt_list.join(":");

        const Card *card = room->askForCard(player, ".|" + judge->card->getSuitString(), prompt, QVariant::fromValue(judge),
                                            Card::MethodResponse, judge->who, true, objectName());
        if (!card) return false;
        room->broadcastSkillInvoke(objectName());
        room->retrial(card, player, judge, objectName());
        player->drawCards(2, objectName());
        return false;
    }
};









SP4Package::SP4Package()
    : Package("sp4")
{




    General *new_liuxie = new General(this, "new_liuxie", "qun", 3);
    new_liuxie->addSkill("mizhao");
    new_liuxie->addSkill(new NewTianming);





















    General *simafu = new General(this, "simafu", "wei", 3);
    simafu->addSkill(new Xunde);
    simafu->addSkill(new Chenjie);










    //addMetaObject<Meirenji>();
    //addMetaObject<Xiaolicangdao>();

    skills << new JingongSkill("jingong") << new JingongSkill("tenyearjingong")
	<< new Chuanyun;

    related_skills.insertMulti("binghuo", "#binghuo");
    related_skills.insertMulti("yuyun", "#yuyun-target");

    QList<Card *> cards;
    cards << new Meirenji(Card::NoSuit, 0) << new Xiaolicangdao(Card::NoSuit, 0);
    foreach(Card *card, cards)
        card->setParent(this);
}

ADD_PACKAGE(SP4)
