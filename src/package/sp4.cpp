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


TenyearJiezhenCard::TenyearJiezhenCard()
{
}

void TenyearJiezhenCard::onEffect(CardEffectStruct &effect) const
{
    ServerPlayer *from = effect.from, *to = effect.to;
    Room *room = from->getRoom();

    QList<const Skill *> skills = to->getVisibleSkillList();
    QStringList detachList;
    foreach (const Skill *skill, skills) {
        if (!skill->inherits("SPConvertSkill") && !skill->isAttachedLordSkill() && skill->getFrequency(to) != Skill::Compulsory &&
                !skill->isLimitedSkill() && skill->getFrequency(to) != Skill::Wake && !skill->isLordSkill())
            detachList.append("-" + skill->objectName());
    }
    if (!detachList.isEmpty()) {
        to->tag["TenyearJiezhenSkills_" + from->objectName()] = detachList;
        room->handleAcquireDetachSkills(to, detachList);
    }
    room->acquireSkill(to, "bazhen");
}

class TenyearJiezhenVS : public ZeroCardViewAsSkill
{
public:
    TenyearJiezhenVS() : ZeroCardViewAsSkill("tenyearjiezhen")
    {
    }

    const Card *viewAs() const
    {
        return new TenyearJiezhenCard;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("TenyearJiezhenCard");
    }
};

class TenyearJiezhen : public TriggerSkill
{
public:
    TenyearJiezhen() : TriggerSkill("tenyearjiezhen")
    {
        events << EventPhaseStart << StartJudge;
        view_as_skill = new TenyearJiezhenVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() != Player::RoundStart) return false;
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                //if (p->isDead()) continue;
                QStringList detachList = p->tag["TenyearJiezhenSkills_" + player->objectName()].toStringList();
                if (detachList.isEmpty()) continue;
                room->sendCompulsoryTriggerLog(player, this);

                p->tag.remove("TenyearJiezhenSkills_" + player->objectName());

                QStringList skills;
                skills << "-bazhen";
                foreach (QString sk, detachList)
                    skills << sk.mid(1);
                room->handleAcquireDetachSkills(p, skills);

                if (!p->isAllNude() && player->isAlive()) {
                    int id = room->askForCardChosen(player, p, "hej", objectName());
                    room->obtainCard(player, id, false);
                }
            }
        } else {
            JudgeStruct *judge = data.value<JudgeStruct *>();
            if (judge->reason != "eight_diagram") return false;
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                QStringList detachList = player->tag["TenyearJiezhenSkills_" + p->objectName()].toStringList();
                if (detachList.isEmpty()) continue;
                room->sendCompulsoryTriggerLog(p, this);

                player->tag.remove("TenyearJiezhenSkills_" + p->objectName());

                QStringList skills;
                skills << "-bazhen";
                foreach (QString sk, detachList)
                    skills << sk.mid(1);
                room->handleAcquireDetachSkills(player, skills);

                if (!player->isAllNude() && p->isAlive()) {
                    int id = room->askForCardChosen(p, player, "hej", objectName());
                    room->obtainCard(p, id, false);
                }

            }
        }
        return false;
    }
};

class TenyearZecai : public TriggerSkill
{
public:
    TenyearZecai() : TriggerSkill("tenyearzecai")
    {
        events << RoundEnd;
        frequency = Limited;
        limit_mark = "@tenyearzecaiMark";
        waked_skills = "nosjizhi";
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (player->getMark("@tenyearzecaiMark") <= 0) return false;

        QList<ServerPlayer *> mosts;
        int mark = player->getNextAlive()->getMark("tenyearzecai_trick_lun");
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            int mark_p = p->getMark("tenyearzecai_trick_lun");
            if (mark_p > mark) {
                mark = mark_p;
            }
        }
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            if (p->getMark("tenyearzecai_trick_lun") == mark)
                mosts << p;
        }
        ServerPlayer *most = mosts.length() == 1 ? mosts.first() : NULL;
        if (most == player)
            most = NULL;
        QString prompt = most ? "@tenyearzecai-target1:" + most->objectName() + "::" + QString::number(most->getPlayerSeat()) : "@tenyearzecai-target2";

        ServerPlayer *t = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), prompt, true, true);
        if (!t) return false;
        player->peiyin(this);

        room->doSuperLightbox(player, "tenyearzecai");
        room->removePlayerMark(player, "@tenyearzecaiMark");

        if (!t->hasSkill("nosjizhi", true)) {
            t->tag["TenyearZecaiJizhi_" + player->objectName()] = true;
            room->acquireSkill(t, "nosjizhi");
        }
        if (most == t)
            t->gainAnExtraTurn();
        return false;
    }
};

class TenyearZecaiLose : public TriggerSkill
{
public:
    TenyearZecaiLose() : TriggerSkill("#tenyearzecai")
    {
        events << RoundEnd;
    }

    int getPriority(TriggerEvent triggerEvent) const
    {
        return TriggerSkill::getPriority(triggerEvent) + 1;
    }

    bool triggerable(const ServerPlayer *player) const
    {
        return player != NULL;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (!p->tag["TenyearZecaiJizhi_" + player->objectName()].toBool()) continue;
            p->tag.remove("TenyearZecaiJizhi_" + player->objectName());
            room->detachSkillFromPlayer(p, "nosjizhi");
        }
        return false;
    }
};

class TenyearZecaiRecord : public TriggerSkill
{
public:
    TenyearZecaiRecord() : TriggerSkill("#tenyearzecai-record")
    {
        events << PreCardUsed;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("TrickCard")) return false;
        room->addPlayerMark(player, "tenyearzecai_trick_lun");
        return false;
    }
};

class TenyearYinshi : public TriggerSkill
{
public:
    TenyearYinshi() : TriggerSkill("tenyearyinshi")
    {
        events << FinishJudge;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        JudgeStruct *judge = data.value<JudgeStruct *>();
        if (judge->reason != "eight_diagram") return false;
        int id = judge->card->getEffectiveId();
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->isDead() || !p->hasSkill(this)) continue;
            if (room->getCardPlace(id) != Player::PlaceJudge) continue;
            room->sendCompulsoryTriggerLog(p, this);
            room->obtainCard(p, id);
        }
        return false;
    }
};

class TenyearYinshiDamage : public TriggerSkill
{
public:
    TenyearYinshiDamage() : TriggerSkill("#tenyearyinshi")
    {
        events << DamageInflicted;
        frequency = Compulsory;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!room->hasCurrent()) return false;
        DamageStruct damage = data.value<DamageStruct>();
        if (!damage.card || (!damage.card->isRed() && !damage.card->isBlack())) {
            room->addPlayerMark(player, "tenyearyinshi_damage-Clear");
            if (player->getMark("tenyearyinshi_damage-Clear") != 1 || !player->hasSkill("tenyearyinshi")) return false;
            room->sendCompulsoryTriggerLog(player, "tenyearyinshi", true, true);
            return true;
        }
        return false;
    }
};

class Zhente : public TriggerSkill
{
public:
    Zhente() : TriggerSkill("zhente")
    {
        events << TargetConfirmed;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!room->hasCurrent() || player->getMark("zhente-Clear") > 0) return false;
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.to.contains(player) || (!use.card->isRed() && !use.card->isBlack()) || use.from->isDead() || use.from == player) return false;
        if (!use.card->isKindOf("BasicCard") && !use.card->isNDTrick()) return false;

        player->tag["zhente_data"] = data;
        bool invoke = player->askForSkillInvoke(this, use.from);
        player->tag.remove("zhente_data");

        if (!invoke) return false;
        room->addPlayerMark(player, "zhente-Clear");
        room->broadcastSkillInvoke(objectName());

        use.from->tag["zhente_usefrom_data"] = data;
        QStringList choices;
        if (use.card->isRed())
            choices << "color=red";
        else
            choices << "color=black";
        choices << "wuxiao=" + player->objectName();
        QString choice = room->askForChoice(use.from, objectName(), choices.join("+"), QVariant::fromValue(player));
        use.from->tag.remove("zhente_usefrom_data");

        if (choice.startsWith("color")) {
            use.from->setMark("zhente_limit-Keep", 1);
            QString pattern = use.card->isRed() ? ".|red|.|." : ".|black|.|.";

            QStringList patterns = use.from->tag["zhente_limit"].toStringList();
            if (!patterns.contains(pattern)) {
                patterns << pattern;
                use.from->tag["zhente_limit"] = patterns;
            }

            room->setPlayerCardLimitation(use.from, "use", pattern, true);
        } else {
            use.nullified_list << player->objectName();
            data = QVariant::fromValue(use);
        }
        return false;
    }
};

class ZhenteClear : public TriggerSkill
{
public:
    ZhenteClear() : TriggerSkill("#zhente")
    {
        events << EventPhaseChanging;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
        foreach (ServerPlayer *p, room->getAllPlayers(true)) {
            if (p->getMark("zhente_limit-Keep") <= 0) continue;
            p->setMark("zhente_limit-Keep", 0);

            QStringList patterns = p->tag["zhente_limit"].toStringList();
            if (patterns.isEmpty()) continue;

            foreach (QString pattern, patterns)
                room->removePlayerCardLimitation(p, "use", pattern + "$1");
        }
        return false;
    }
};

class Zhiwei : public TriggerSkill
{
public:
    Zhiwei() : TriggerSkill("zhiwei")
    {
        events << GameStart << EventPhaseEnd << EventPhaseStart << CardsMoveOneTime;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == GameStart) {
            ServerPlayer *target = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@zhiwei-invoke", false, true);
            room->broadcastSkillInvoke(objectName());
            room->setPlayerMark(target, "&zhiwei+#" + player->objectName(), 1);
        } else if (event == EventPhaseStart) {
            if (player->getPhase() != Player::RoundStart) return false;
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (p->getMark("&zhiwei+#" + player->objectName()) > 0)
                    return false;
            }
            ServerPlayer *target = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@zhiwei-invoke2", true, true);
            if (!target) return false;
            room->broadcastSkillInvoke(objectName());
            room->setPlayerMark(target, "&zhiwei+#" + player->objectName(), 1);
        } else if (event == CardsMoveOneTime) {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (!move.from || move.from != player || player->getPhase() != Player::Discard) return false;
            if ((move.reason.m_reason & CardMoveReason::S_MASK_BASIC_REASON) == CardMoveReason::S_REASON_DISCARD) {
                QVariantList discard = player->tag["ZhiweiDiscard"].toList();
                foreach (int id, move.card_ids) {
                    if (discard.contains(QVariant(id))) continue;
                    discard << id;
                }
                player->tag["ZhiweiDiscard"] = discard;
            }
        } else {
            if (player->getPhase() != Player::Discard) return false;
            QVariantList discard = player->tag["ZhiweiDiscard"].toList();
            player->tag.remove("ZhiweiDiscard");
            QList<int> list;
            foreach (QVariant id, discard) {
                int _id = id.toInt();
                if (!list.contains(_id) && room->getCardPlace(_id) == Player::DiscardPile)
                    list << _id;
            }
            if (list.isEmpty()) return false;
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (p->getMark("&zhiwei+#" + player->objectName()) <= 0) continue;
                room->sendCompulsoryTriggerLog(player, objectName(), true, true);
                DummyCard get(list);
                room->obtainCard(p, &get, true);
                break;
            }
        }
        return false;
    }
};

class ZhiweiEffect : public TriggerSkill
{
public:
    ZhiweiEffect() : TriggerSkill("#zhiwei")
    {
        events << Damage << Damaged;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (event == Damage) {
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (player->getMark("&zhiwei+#" + p->objectName()) <= 0 || p->isDead() || !p->hasSkill("zhiwei")) continue;
                room->sendCompulsoryTriggerLog(p, "zhiwei", true, true);
                p->drawCards(1, "zhiwei");
            }
        } else {
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (player->getMark("&zhiwei+#" + p->objectName()) <= 0 || p->isDead() || !p->hasSkill("zhiwei")) continue;

                QList<int> can_discard;
                foreach (int id, p->handCards()) {
                    if (!p->canDiscard(p, id)) continue;
                    can_discard << id;
                }
                if (can_discard.isEmpty()) continue;

                room->sendCompulsoryTriggerLog(p, "zhiwei", true, true);
                int id = can_discard.at(qrand() % can_discard.length());
                room->throwCard(id, p, NULL);
            }
        }
        return false;
    }
};



class Wanggui : public TriggerSkill
{
public:
    Wanggui() : TriggerSkill("wanggui")
    {
        events << Damage << Damaged;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (event == Damage) {
            if (!room->hasCurrent() || player->getMark("wanggui-Clear") > 0) return false;
            QList<ServerPlayer *> targets;
            QString kingdom = player->getKingdom();
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (p->getKingdom() != kingdom)
                    targets << p;
            }
            if (targets.isEmpty()) return false;
            ServerPlayer *target = room->askForPlayerChosen(player, targets, objectName(), "@wanggui-damage", true, true);
            if (!target) return false;
            room->broadcastSkillInvoke(this, 1);
            room->addPlayerMark(player, "wanggui-Clear");
            room->damage(DamageStruct("wanggui", player, target));
        } else {
            QList<ServerPlayer *> targets;
            QString kingdom = player->getKingdom();
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (p->getKingdom() == kingdom)
                    targets << p;
            }
            if (targets.isEmpty()) return false;
            ServerPlayer *target = room->askForPlayerChosen(player, targets, objectName(), "@wanggui-draw", true, true);
            if (!target) return false;
            room->broadcastSkillInvoke(this, 2);
            target->drawCards(1, objectName());
            if (target != player)
                player->drawCards(1, objectName());
        }
        return false;
    }
};

class Xibing : public TriggerSkill
{
public:
    Xibing() : TriggerSkill("xibing")
    {
        events << TargetSpecified;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive() && target->getPhase() == Player::Play && target->getRoom()->hasCurrent();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isBlack() || use.to.length() != 1) return false;
        if (use.card->isKindOf("Slash") || use.card->isNDTrick()) {
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (player->isDead()) break;
                if (p->isDead() || !p->hasSkill(this) || p->getMark("xibing-Clear") > 0 || !p->askForSkillInvoke(this, player)) continue;
                room->broadcastSkillInvoke(this);
                room->addPlayerMark(p, "xibing-Clear");
                int draw_num = player->getHp() - player->getHandcardNum();
                if (draw_num <= 0) continue;
                player->drawCards(draw_num, objectName());
                room->setPlayerCardLimitation(player, "use", ".", true);
            }
        }
        return false;
    }
};






TenyearShuheCard::TenyearShuheCard()
{
    will_throw = false;
    target_fixed = true;
    handling_method = Card::MethodNone;
}

void TenyearShuheCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    room->showCard(source, subcards);
    int number = Sanguosha->getCard(subcards.first())->getNumber();

    QList<CardsMoveStruct> moves;
    foreach(ServerPlayer *p, room->getAllPlayers(source)) {
        foreach (const Card *c, p->getCards("ej")) {
            if (c->getNumber() == number) {
                CardsMoveStruct move(c->getEffectiveId(), source, Player::PlaceHand,
                    CardMoveReason(CardMoveReason::S_REASON_EXTRACTION, source->objectName()));
                moves << move;
            }
        }
    }

    if (!moves.isEmpty())
        room->moveCardsAtomic(moves, true);
    else {
        room->fillAG(subcards, source);
        ServerPlayer *t = room->askForPlayerChosen(source, room->getOtherPlayers(source), "tenyearshuhe", "@tenyearshuhe-give");
        room->clearAG(source);
        room->giveCard(source, t, this, "tenyearshuhe", true);
        if (source->isAlive() && source->getMark("&tenyearliehou_buff") < 5) {
            if (source->getMark("&tenyearliehou_buff") == 0)
                room->addPlayerMark(source, "&tenyearliehou_buff", 2);
            else
                room->addPlayerMark(source, "&tenyearliehou_buff");
            room->setPlayerMark(source, "SkillDescriptionArg1_tenyearliehou", source->getMark("&tenyearliehou_buff"));
            room->changeTranslation(source, "tenyearliehou", 1);
        }
    }
}

class TenyearShuhe : public OneCardViewAsSkill
{
public:
    TenyearShuhe() : OneCardViewAsSkill("tenyearshuhe")
    {
       filter_pattern = ".|.|.|hand";
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("TenyearShuheCard");
    }

    const Card *viewAs(const Card *originalCard) const
    {
        TenyearShuheCard *card = new TenyearShuheCard;
        card->addSubcard(originalCard);
        return card;
    }
};

class TenyearLiehou : public DrawCardsSkill
{
public:
    TenyearLiehou() : DrawCardsSkill("tenyearliehou")
    {
        frequency = Compulsory;
        waked_skills = "#tenyearliehou";
    }

    int getDrawNum(ServerPlayer *player, int n) const
    {
        Room *room = player->getRoom();
        room->sendCompulsoryTriggerLog(player, this);
        int extra = qMax(1, player->getMark("&tenyearliehou_buff"));
        room->setPlayerMark(player, "tenyearliehou", extra);
        return n + extra;
    }
};

class TenyearLiehouEffect : public TriggerSkill
{
public:
    TenyearLiehouEffect() : TriggerSkill("#tenyearliehou")
    {
        events << AfterDrawNCards;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->getMark("tenyearliehou") > 0;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DrawStruct draw = data.value<DrawStruct>();
		if(draw.reason!="draw_phase") return false;
		int extra = player->getMark("tenyearliehou");
        if (room->askForDiscard(player, "tenyearliehou", extra, extra, true, true, "@tenyearliehou-discard:" + QString::number(extra))) return false;
        room->loseHp(HpLostStruct(player, 1, "tenyearliehou", player));
        return false;
    }
};


TenyearHuoshuiCard::TenyearHuoshuiCard()
{
}

bool TenyearHuoshuiCard::targetFilter(const QList<const Player *> &targets, const Player *, const Player *Self) const
{
    int lose = qMax(1, Self->getLostHp());
    return targets.length() < lose;
}

void TenyearHuoshuiCard::onEffect(CardEffectStruct &effect) const
{
    Room *room = effect.from->getRoom();
    effect.to->addMark("tenyearhuoshui");
    room->addPlayerMark(effect.to, "@skill_invalidity");

    foreach(ServerPlayer *p, room->getAllPlayers())
        room->filterCards(p, p->getCards("he"), true);
    JsonArray args;
    args << QSanProtocol::S_GAME_EVENT_UPDATE_SKILL;
    room->doBroadcastNotify(QSanProtocol::S_COMMAND_LOG_EVENT, args);
}

class TenyearHuoshuiVS : public ZeroCardViewAsSkill
{
public:
    TenyearHuoshuiVS() : ZeroCardViewAsSkill("tenyearhuoshui")
    {
        response_pattern = "@@tenyearhuoshui";
    }

    const Card *viewAs() const
    {
        return new TenyearHuoshuiCard;
    }
};

class TenyearHuoshui : public PhaseChangeSkill
{
public:
    TenyearHuoshui() : PhaseChangeSkill("tenyearhuoshui")
    {
        view_as_skill = new TenyearHuoshuiVS;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Start) return false;
        int lose = qMax(1, player->getLostHp());
        room->askForUseCard(player, "@@tenyearhuoshui", "@tenyearhuoshui:" + QString::number(lose));
        return false;
    }
};

class TenyearHuoshuiClear : public TriggerSkill
{
public:
    TenyearHuoshuiClear() : TriggerSkill("#tenyearhuoshui-clear")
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
        QList<ServerPlayer *> players = room->getAllPlayers(true);
        foreach (ServerPlayer *player, players) {
            if (player->getMark("tenyearhuoshui") == 0) continue;
            room->removePlayerMark(player, "@skill_invalidity", player->getMark("tenyearhuoshui"));
            player->setMark("tenyearhuoshui", 0);

            foreach(ServerPlayer *p, room->getAllPlayers())
                room->filterCards(p, p->getCards("he"), false);
            JsonArray args;
            args << QSanProtocol::S_GAME_EVENT_UPDATE_SKILL;
            room->doBroadcastNotify(QSanProtocol::S_COMMAND_LOG_EVENT, args);
        }
        return false;
    }
};

TenyearQingchengCard::TenyearQingchengCard()
{
}

bool TenyearQingchengCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && to_select != Self && to_select->isMale() && to_select->getHandcardNum() <= Self->getHandcardNum();
}

void TenyearQingchengCard::onEffect(CardEffectStruct &effect) const
{
    Room *room = effect.from->getRoom();
    ServerPlayer *a = effect.from;
    ServerPlayer *b = effect.to;
    b->setFlags("TenyearQingchengTarget");

    int n1 = a->getHandcardNum();
    int n2 = b->getHandcardNum();

    try {
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            if (p != a && p != b) {
                JsonArray arr;
                arr << a->objectName() << b->objectName();
                room->doNotify(p, QSanProtocol::S_COMMAND_EXCHANGE_KNOWN_CARDS, arr);
            }
        }
        QList<CardsMoveStruct> exchangeMove;
        CardsMoveStruct move1(a->handCards(), b, Player::PlaceHand,
            CardMoveReason(CardMoveReason::S_REASON_SWAP, a->objectName(), b->objectName(), "tenyearqingcheng", QString()));
        CardsMoveStruct move2(b->handCards(), a, Player::PlaceHand,
            CardMoveReason(CardMoveReason::S_REASON_SWAP, b->objectName(), a->objectName(), "tenyearqingcheng", QString()));
        exchangeMove.push_back(move1);
        exchangeMove.push_back(move2);
        room->moveCardsAtomic(exchangeMove, false);

        LogMessage log;
        log.type = "#Dimeng";
        log.from = a;
        log.to << b;
        log.arg = QString::number(n1);
        log.arg2 = QString::number(n2);
        room->sendLog(log);
        room->getThread()->delay();

        b->setFlags("-TenyearQingchengTarget");
    }
    catch (TriggerEvent triggerEvent) {
        if (triggerEvent == TurnBroken || triggerEvent == StageChange)
            b->setFlags("-TenyearQingchengTarget");
        throw triggerEvent;
    }
}

class TenyearQingcheng : public ZeroCardViewAsSkill
{
public:
    TenyearQingcheng() : ZeroCardViewAsSkill("tenyearqingcheng")
    {
    }

    const Card *viewAs() const
    {
        return new TenyearQingchengCard;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("TenyearQingchengCard");
    }
};


class Koulve : public TriggerSkill
{
public:
    Koulve(const QString &koulve) : TriggerSkill(koulve), koulve(koulve)
    {
        events << Damage;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->getPhase() != Player::Play) return false;
        DamageStruct damage = data.value<DamageStruct>();
        if (damage.to->isDead() || damage.to == player || damage.to->isKongcheng() || !player->askForSkillInvoke(this, damage.to)) return false;
        room->broadcastSkillInvoke(this);

        int num = 1;
        if (koulve == "secondkoulve")
            num = damage.to->getLostHp();
        if (num <= 0) return false;

        QList<int> show_ids;
        for (int i = 0; i < num; i++) {
            if (player->isDead() || damage.to->getHandcardNum()<=i) break;
            int id = room->askForCardChosen(player, damage.to, "h", objectName(), false, Card::MethodNone, show_ids);
			if(id<0) break;
            show_ids << id;
            room->showCard(damage.to, id);
        }

        DummyCard *dummy = new DummyCard();
        dummy->deleteLater();
        bool red = false;

        foreach (int id, show_ids) {
            const Card *card = Sanguosha->getCard(id);
            if (card->isKindOf("Slash") || (card->isNDTrick() && card->isDamageCard()))
                dummy->addSubcard(card);
            if (card->isRed())
                red = true;
        }

        if (dummy->subcardsLength() > 0)
            room->obtainCard(player, dummy);
        if (red) {
            if (player->isWounded())
                room->loseMaxHp(player, 1, objectName());
            else
                room->loseHp(HpLostStruct(player, 1, objectName(), player));
            player->drawCards(2, objectName());
        }

        return false;
    }
private:
    QString koulve;
};

class Suirenq : public TriggerSkill
{
public:
    Suirenq() : TriggerSkill("suirenq")
    {
        events << Death;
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

        QList<int> ids;
        foreach (const Card *card, player->getHandcards()) {
            if (card->isKindOf("Slash") || (card->isNDTrick() && card->isDamageCard()))
                ids << card->getEffectiveId();
        }
        if (ids.isEmpty()) return false;

        ServerPlayer *to = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@suirenq-invoke", true, true);
        if (!to) return false;
        room->broadcastSkillInvoke(this);
        room->giveCard(player, to, ids, objectName(), true);

        return false;
    }
};


CuijianCard::CuijianCard()
{
}

bool CuijianCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *) const
{
    return targets.isEmpty() && !to_select->isKongcheng();
}

void CuijianCard::onEffect(CardEffectStruct &effect) const
{
    Room *room = effect.from->getRoom();
    DummyCard *jink = new DummyCard;
    jink->deleteLater();
    foreach (const Card *card, effect.to->getHandcards()) {
        if (card->isKindOf("Jink"))
            jink->addSubcard(card);
    }

    int length = jink->subcardsLength();
    if (length > 0) {
        if (effect.from == effect.to) return;
        if (effect.to->getArmor())
            jink->addSubcard(effect.to->getArmor());
        room->giveCard(effect.to, effect.from, jink, "cuijian", true);

        if (effect.from->isAlive() && effect.to->isAlive()) {
            int give = length;
            if (effect.from->getMark("tongyuan_peach-Keep") > 0)
                give = 1;
            if (give <= 0 || effect.from->isNude()) return;
            const Card *ex = room->askForExchange(effect.from, "cuijian", give, give, true,
                                                  "@cuijian-give:" + effect.to->objectName() + "::" + QString::number(give));
            room->giveCard(effect.from, effect.to, ex, "cuijian");
        }
    } else {
        if (effect.from->isDead()) return;
        if (effect.from->getMark("tongyuan_nullification-Keep") > 0)
            effect.from->drawCards(1, "cuijian");
        else {
            if (!effect.from->canDiscard(effect.from, "h")) return;
            room->askForDiscard(effect.from, "cuijian", 1, 1, false, true);
        }
    }
}

class Cuijian : public ZeroCardViewAsSkill
{
public:
    Cuijian() : ZeroCardViewAsSkill("cuijian")
    {
    }

    const Card *viewAs() const
    {
        return new CuijianCard;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("CuijianCard");
    }
};

class Tongyuan : public TriggerSkill
{
public:
    Tongyuan() : TriggerSkill("tongyuan")
    {
        events << CardFinished;
        frequency = Compulsory;
    }

    void sendLog(ServerPlayer *player) const
    {
        if (!player->hasSkill("cuijian", true)) return;
        Room *room = player->getRoom();
        LogMessage log;
        log.type = "#TongyuanChangeTranslation";
        log.arg = objectName();
        log.arg2 = "cuijian";
        log.from = player;
        room->sendLog(log);
        room->notifySkillInvoked(player, objectName());
        room->broadcastSkillInvoke(this);
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->hasFlag("CurrentPlayer")) return false;
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.card->isKindOf("Peach")) {
            if (player->getMark("tongyuan_peach-Keep") <= 0) {
                sendLog(player);
                room->addPlayerMark(player, "tongyuan_peach-Keep");
                int num = player->getMark("tongyuan_nullification-Keep") > 0 ? 3 : 2;
                room->changeTranslation(player, "cuijian", num);
                room->changeTranslation(player, "tongyuan", num);
                if (num == 3)
                    room->setPlayerMark(player, "&tongyuan-Keep", 1);
            }
        } else if (use.card->isKindOf("Nullification")) {
            if (player->getMark("tongyuan_nullification-Keep") <= 0) {
                sendLog(player);
                room->addPlayerMark(player, "tongyuan_nullification-Keep");
                int num = player->getMark("tongyuan_peach-Keep") > 0 ? 3 : 1;
                room->changeTranslation(player, "cuijian", num);
                room->changeTranslation(player, "tongyuan", num);
                if (num == 3)
                    room->setPlayerMark(player, "&tongyuan-Keep", 1);
            }
        }
        return false;
    }
};

class TongyuanEffect : public TriggerSkill
{
public:
    TongyuanEffect() : TriggerSkill("#tongyuan")
    {
        events << CardUsed << PreHpRecover;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    void sendLog(ServerPlayer *player, const QString &name) const
    {
        Room *room = player->getRoom();
        LogMessage log;
        log.type = "#Tongyuan" + name;
        log.arg = "tongyuan";
        log.arg2 = name;
        log.from = player;
        room->sendLog(log);
        room->notifySkillInvoked(player, "tongyuan");
        room->broadcastSkillInvoke("tongyuan");
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == CardUsed) {
            if (player->getMark("&tongyuan-Keep") <= 0) return false;
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->isKindOf("Nullification")) {
                sendLog(player, "nullification");
                use.no_offset_list << "_ALL_TARGETS";
                data = QVariant::fromValue(use);
            } else if (use.card->isKindOf("Peach")) {
                sendLog(player, "peach");
                room->setCardFlag(use.card, "tongyuan_peach");
            }
        } else {
            RecoverStruct rec = data.value<RecoverStruct>();
            if (!rec.card || !rec.card->isKindOf("Peach") || !rec.card->hasFlag("tongyuan_peach")) return false;
            room->setCardFlag(rec.card, "-tongyuan_peach");
            ++rec.recover;
            data = QVariant::fromValue(rec);
        }
        return false;
    }
};

SecondCuijianCard::SecondCuijianCard()
{
}

bool SecondCuijianCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *) const
{
    return targets.isEmpty() && !to_select->isKongcheng();
}

void SecondCuijianCard::onEffect(CardEffectStruct &effect) const
{
    Room *room = effect.from->getRoom();
    DummyCard *get = new DummyCard;
    get->deleteLater();
    bool jink = false;
    foreach (const Card *card, effect.to->getCards("he")) {
        if (card->isKindOf("Jink"))
            jink = true;
        if (card->isKindOf("Jink") || card->isKindOf("Armor"))
            get->addSubcard(card);
    }

    if (!jink) {
        if (effect.from->getMark("secondtongyuan_redtrick-Keep") > 0)
            effect.from->drawCards(2, "secondcuijian");
        return;
    }

    int length = get->subcardsLength();
    if (length > 0) {
        if (effect.from == effect.to) return;
        room->giveCard(effect.to, effect.from, get, "secondcuijian", true);
        if (effect.from->isAlive() && effect.to->isAlive()) {
            int give = length;
            if (effect.from->getMark("secondtongyuan_redbasic-Keep") > 0)
                give = 0;
            if (give <= 0 || effect.from->isNude()) return;
            const Card *ex = room->askForExchange(effect.from, "secondcuijian", give, give, true,
                                                  "@cuijian-give:" + effect.to->objectName() + "::" + QString::number(give));
            room->giveCard(effect.from, effect.to, ex, "secondcuijian");
        }
    }
}

class SecondCuijian : public ZeroCardViewAsSkill
{
public:
    SecondCuijian() : ZeroCardViewAsSkill("secondcuijian")
    {
    }

    const Card *viewAs() const
    {
        return new SecondCuijianCard;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("SecondCuijianCard");
    }
};

class SecondTongyuan : public TriggerSkill
{
public:
    SecondTongyuan() : TriggerSkill("secondtongyuan")
    {
        events << CardFinished << CardResponded;
        frequency = Compulsory;
    }

    void sendLog(ServerPlayer *player) const
    {
        if (!player->hasSkill("secondcuijian", true)) return;
        Room *room = player->getRoom();
        LogMessage log;
        log.type = "#TongyuanChangeTranslation";
        log.arg = objectName();
        log.arg2 = "secondcuijian";
        log.from = player;
        room->sendLog(log);
        room->notifySkillInvoked(player, objectName());
        room->broadcastSkillInvoke(this);
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == CardFinished) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card->isRed()) return false;
            if (use.card->isKindOf("TrickCard")) {
                if (player->getMark("secondtongyuan_redtrick-Keep") <= 0) {
                    sendLog(player);
                    room->addPlayerMark(player, "secondtongyuan_redtrick-Keep");
                    int num = player->getMark("secondtongyuan_redbasic-Keep") > 0 ? 3 : 1;
                    room->changeTranslation(player, "secondcuijian", num);
                    room->changeTranslation(player, "secondtongyuan", num);
                    if (num == 3)
                        room->setPlayerMark(player, "&secondtongyuan-Keep", 1);
                }
            } else if (use.card->isKindOf("BasicCard")) {
                if (player->getMark("secondtongyuan_redbasic-Keep") <= 0) {
                    sendLog(player);
                    room->addPlayerMark(player, "secondtongyuan_redbasic-Keep");
                    int num = player->getMark("secondtongyuan_redtrick-Keep") > 0 ? 3 : 2;
                    room->changeTranslation(player, "secondcuijian", num);
                    room->changeTranslation(player, "secondtongyuan", num);
                    if (num == 3)
                        room->setPlayerMark(player, "&secondtongyuan-Keep", 1);
                }
            }
        } else {
            CardResponseStruct res = data.value<CardResponseStruct>();
            if (res.m_isUse || !res.m_card->isRed() || !res.m_card->isKindOf("BasicCard")) return false;
            if (player->getMark("secondtongyuan_redbasic-Keep") <= 0) {
                sendLog(player);
                room->addPlayerMark(player, "secondtongyuan_redbasic-Keep");
                int num = player->getMark("secondtongyuan_redtrick-Keep") > 0 ? 3 : 2;
                room->changeTranslation(player, "secondcuijian", num);
                room->changeTranslation(player, "secondtongyuan", num);
                if (num == 3)
                    room->setPlayerMark(player, "&secondtongyuan-Keep", 1);
            }
        }
        return false;
    }
};

class SecondTongyuanEffect : public TriggerSkill
{
public:
    SecondTongyuanEffect() : TriggerSkill("#secondtongyuan")
    {
        events << CardUsed << PreCardUsed;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive() && target->getMark("&secondtongyuan-Keep") > 0;
    }

    void sendLog(ServerPlayer *player, const QString &name) const
    {
        Room *room = player->getRoom();
        LogMessage log;
        log.type = "#SecondTongyuanredtrick";
        log.arg = "secondtongyuan";
        log.arg2 = name;
        log.from = player;
        room->sendLog(log);
        room->notifySkillInvoked(player, "secondtongyuan");
        room->broadcastSkillInvoke("secondtongyuan");
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (event == CardUsed) {
            if (use.card->isRed() && use.card->isNDTrick()) {
                sendLog(player, use.card->objectName());
                use.no_respond_list << "_ALL_TARGETS";
                data = QVariant::fromValue(use);
            }
        } else {
            if (use.card->isRed() && use.card->isKindOf("BasicCard")) {
                QList<ServerPlayer *> targets = room->getCardTargets(player, use.card, use.to);
                if (targets.isEmpty()) return false;
                player->tag["SecondTongyuanData"] = data;
                ServerPlayer *t = room->askForPlayerChosen(player, targets, "secondtongyuan", "@secondtongyuan-add:" + use.card->objectName(), true);
                player->tag.remove("SecondTongyuanData");
                if (!t) return false;
                LogMessage log;
                log.type = "#QiaoshuiAdd";
                log.from = player;
                log.to << t;
                log.card_str = use.card->toString();
                log.arg = "secondtongyuan";
                room->sendLog(log);
                room->broadcastSkillInvoke("secondtongyuan");
                room->notifySkillInvoked(player, "secondtongyuan");
                room->doAnimate(1, player->objectName(), t->objectName());
                use.to << t;
                room->sortByActionOrder(use.to);
                data = QVariant::fromValue(use);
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



class Yachai : public MasochismSkill
{
public:
    Yachai() : MasochismSkill("yachai")
    {
    }

    int getCeilHandcardNum(ServerPlayer *player) const
    {
        int num = player->getHandcardNum();
        num++;
        return floor(num / 2);
    }

    void onDamaged(ServerPlayer *player, const DamageStruct &damage) const
    {
        ServerPlayer *from = damage.from;
        if (!from || from->isDead() || !player->askForSkillInvoke(this, from)) return;
        Room *room = player->getRoom();
        room->broadcastSkillInvoke(this);

        QStringList choices;

        //int hand = ceil(from->getHandcardNum() / 2); 依然是向下取整，大概是因为int除以int还是int
        int hand = getCeilHandcardNum(from);
        if (hand > 0 && from->canDiscard(from, "h"))
            choices << "discard=" + QString::number(hand);
        choices << "limit=" + player->objectName();
        if (!damage.from->isKongcheng())
            choices << "show=" + player->objectName();
        if (choices.isEmpty()) return;

        QString choice = room->askForChoice(from, objectName(), choices.join("+"), QVariant::fromValue(damage));

        if (choice.startsWith("discard")) {
            //int hand = ceil(from->getHandcardNum() / 2);
            int hand = getCeilHandcardNum(from);
            if (hand > 0 && from->canDiscard(from, "h"))
                room->askForDiscard(from, objectName(), hand, hand);
        } else if (choice.startsWith("limit")) {
            room->addPlayerMark(from, "yachai_limit-Clear");
            player->drawCards(2, objectName());
        } else {
            if (from->isKongcheng()) return;
            room->showAllCards(from);
            QStringList suits;
            foreach (const Card *c, from->getHandcards()) {
                QString suit = c->getSuitString();
                if (suits.contains(suit)) continue;
                suits << suit;
            }
            if (suits.isEmpty()) return;
            QString suit = room->askForChoice(from, "yachai_suit", suits.join("+"), QVariant::fromValue(player));
            QList<int> ids;
            foreach (const Card *c, from->getHandcards()) {
                if (c->getSuitString() == suit)
                    ids << c->getEffectiveId();
            }
            if (ids.isEmpty() || player->isDead()) return;
            room->giveCard(from, player, ids, objectName(), true);
        }
    }
};

class YachaiLimit : public CardLimitSkill
{
public:
    YachaiLimit() : CardLimitSkill("#yachai-limit")
    {
    }

    QString limitList(const Player *) const
    {
        return "use";
    }

    QString limitPattern(const Player *target) const
    {
        if (target->getMark("yachai_limit-Clear") > 0)
            return ".|.|.|hand";
        return QString();
    }
};

QingtanCard::QingtanCard()
{
    target_fixed = true;
}

void QingtanCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    QHash<ServerPlayer *, int> hash;
    QStringList suits, cards;
    foreach(ServerPlayer *p, room->getAllPlayers(source)) {
        if (p->isDead() || p->isKongcheng()) continue;
        const Card *card = room->askForCardShow(p, source, "qingtan");
        hash[p] = card->getEffectiveId() + 1;
        cards << card->toString();
        QString suit = card->getSuitString();
        if (!suits.contains(suit))
            suits << suit;
    }
    foreach(ServerPlayer *p, room->getAllPlayers(source)) {
        int id = hash[p] - 1;
        if (id < 0) continue;
        room->showCard(p, id);
    }

    suits << "cancel";
    QString suit = room->askForChoice(source, "qingtan", suits.join("+"), cards);
    if (suit == "cancel") return;

    QList<ServerPlayer *> drawers;
    QList<CardsMoveStruct> moves;
    foreach(ServerPlayer *p, room->getAllPlayers(source)) {
        int id = hash[p] - 1;
        const Card *card = Sanguosha->getCard(id);
        if (!card || card->getSuitString() != suit) continue;
        CardsMoveStruct move(id, source, Player::PlaceHand,
            CardMoveReason(CardMoveReason::S_REASON_EXTRACTION, source->objectName()));
        moves << move;
        drawers << p;
    }

    if (!moves.isEmpty() && source->isAlive())
        room->moveCardsAtomic(moves, true);

    if (!drawers.isEmpty())
        room->drawCards(drawers, 1, "qingtan");

    foreach(ServerPlayer *p, room->getAllPlayers(source)) {
        if (p->isDead()) continue;
        int id = hash[p] - 1;
        const Card *card = Sanguosha->getCard(id);
        if (!card || card->getSuitString() == suit || !p->hasCard(card) || !p->canDiscard(p, id)) continue;
        room->throwCard(id, p);
    }
}

class Qingtan : public ZeroCardViewAsSkill
{
public:
    Qingtan() : ZeroCardViewAsSkill("qingtan")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("QingtanCard");
    }

    const Card *viewAs() const
    {
        return new QingtanCard;
    }
};


class ZhengeVS : public ZeroCardViewAsSkill
{
public:
    ZhengeVS() : ZeroCardViewAsSkill("zhenge")
    {
        response_pattern = "@@zhenge!";
    }

    const Card *viewAs() const
    {
        Slash *slash = new Slash(Card::NoSuit, 0);
        slash->setSkillName("_zhenge");
        return slash;
    }
};

class Zhenge : public PhaseChangeSkill
{
public:
    Zhenge() : PhaseChangeSkill("zhenge")
    {
        view_as_skill = new ZhengeVS;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Start) return false;
        ServerPlayer *t = room->askForPlayerChosen(player, room->getAlivePlayers(), objectName(), "@zhenge-invoke", true, true);
        if (!t) return false;
        room->broadcastSkillInvoke(objectName());

        QStringList names = player->property("ZhengeTargets").toStringList();
        if (!names.contains(t->objectName())) {
            names << t->objectName();
            room->setPlayerProperty(player, "ZhengeTargets", names);
        }

        if (t->getMark("&zhenge") < 5) {
            room->addAttackRange(t, 1, false);
            room->addPlayerMark(t, "&zhenge");
        }
        if (t->isDead() || player->isDead()) return false;

        bool can_slash = false;
        Slash *slash = new Slash(Card::NoSuit, 0);
        slash->deleteLater();
        slash->setSkillName("_zhenge");

        foreach (ServerPlayer *p, room->getOtherPlayers(t)) {
            if (!t->inMyAttackRange(p)) return false;
            if (t->canSlash(p, slash))
                can_slash = true;
        }
        if (!can_slash || !player->askForSkillInvoke(this, "zhenge_slash:" + t->objectName(), false)) return false;

        if (room->askForUseCard(t, "@@zhenge!", "@zhenge")) return false;

        QList<ServerPlayer *> tos;
        foreach (ServerPlayer *p, room->getOtherPlayers(t)) {
            if (t->canSlash(p, slash))
                tos << p;
        }
        if (tos.isEmpty()) return false;
        ServerPlayer *to = tos.at(qrand() % tos.length());
        room->useCard(CardUseStruct(slash, t, to));
        return false;
    }
};

class Xinghan : public TriggerSkill
{
public:
    Xinghan() : TriggerSkill("xinghan")
    {
        events << Damage;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *) const
    {
        return true;
    }

    bool isOnlyMostHandcardNumPlayer(ServerPlayer *player) const
    {
        int num = player->getHandcardNum();
        Room *room = player->getRoom();
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->getHandcardNum() >= num)
                return true;
        }
        return false;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (!damage.card || !damage.card->isKindOf("Slash") || !damage.card->hasFlag("xinghan_first_slash")) return false;

        ServerPlayer *user = room->getCardUser(damage.card);
        if (!user) return false;
        QString name = user->objectName();

        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->isDead() || !p->hasSkill(this)) continue;
            QStringList names = p->property("ZhengeTargets").toStringList();
            if (!names.contains(name)) continue;
            room->sendCompulsoryTriggerLog(p, this);
            int x = 1;
            if (isOnlyMostHandcardNumPlayer(p)) //&& user->isAlive()
                x = qMin(5, user->getAttackRange());
            p->drawCards(x, objectName());
        }
        return false;
    }
};

class XinghanRecord : public TriggerSkill
{
public:
    XinghanRecord() : TriggerSkill("#xinghan-record")
    {
        events << PreCardUsed << EventPhaseStart;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == PreCardUsed) {
            if (!room->hasCurrent()) return false;
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->isKindOf("Slash") && !room->getTag("XinghanRecord").toBool()) {
                room->setTag("XinghanRecord", true);
                room->setCardFlag(use.card, "xinghan_first_slash");
            }
        } else {
            if (player->getPhase() != Player::NotActive) return false;
            room->setTag("XinghanRecord", false);
        }
        return false;
    }
};




class Fengxiang : public TriggerSkill
{
public:
    Fengxiang() : TriggerSkill("fengxiang")
    {
        events << Damaged << CardsMoveOneTime;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    static bool sortByXi(ServerPlayer *a, ServerPlayer *b)
    {
        return a->getMark("&lyznxi") > b->getMark("&lyznxi");
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        QList<ServerPlayer *> players = room->getAlivePlayers();

        if (event == Damaged) {
            if (!player->hasSkill(this) || player->isDead()) return false;
            room->sendCompulsoryTriggerLog(player, this);
            qSort(players.begin(), players.end(), sortByXi);

            int mark1 = players.first()->getMark("&lyznxi"), mark2 = players.at(1)->getMark("&lyznxi");
            if (mark1 > 0 && mark2 != mark1)
                room->recover(players.first(), RecoverStruct("fengxiang", player));
            else
                player->drawCards(1, objectName());
        } else {
            /*CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.from != player) return false;
            if (!move.from_places.contains(Player::PlaceHand) && move.to_place != Player::PlaceHand) return false;

            ServerPlayer *mostxi = room->getTag("MostXiPlayer").value<ServerPlayer *>();
            qSort(players.begin(), players.end(), sortByXi);

            int mark1 = players.first()->getMark("&lyznxi"), mark2 = players.at(1)->getMark("&lyznxi");
            if (mark1 > 0 && mark2 != mark1) {
                room->setTag("MostXiPlayer", QVariant::fromValue(players.first()));
                if (players.first() != mostxi && mostxi) {
                    foreach (ServerPlayer *p, room->getAllPlayers()) {
                        if (p->isDead() || !p->hasSkill(this)) continue;
                        room->sendCompulsoryTriggerLog(p, this);
                        p->drawCards(1, objectName());
                    }
                }
            }*/
            if (data.toString() != "fengxiang") return false;
            room->sendCompulsoryTriggerLog(player, this);
            player->drawCards(1, objectName());
        }
        return false;
    }
};

ZhuningCard::ZhuningCard()
{
    will_throw = false;
    handling_method = Card::MethodNone;
}

void ZhuningCard::onEffect(CardEffectStruct &effect) const
{
    ServerPlayer *from = effect.from, *to = effect.to;
    Room *room = from->getRoom();
    room->giveCard(from, to, this, "zhuning");

    if (from->isDead()) return;
    QList<int> cards = room->getAvailableCardList(from, "basic,trick", "zhuning");
    foreach (int id, cards) {
        const Card *card = Sanguosha->getEngineCard(id);
        if (!card->isKindOf("Slash") && !card->isDamageCard())
            cards.removeOne(id);
    }
    if (cards.isEmpty()) return;

    room->fillAG(cards, from);
    int id = room->askForAG(from, cards, true, "zhuning");
    room->clearAG(from);
    if (id < 0) return;
    room->setPlayerMark(from, "zhuning_id-PlayClear", id + 1);

    try {
        room->askForUseCard(from, "@@zhuning", "@zhuning:" + Sanguosha->getEngineCard(id)->objectName(), -1, Card::MethodUse, false, NULL,
                            NULL, "zhuning_used_card_" + from->objectName());
    }
    catch (TriggerEvent e) {
        if (e == TurnBroken || e == StageChange) {
            room->setPlayerMark(from, "zhuning_id-PlayClear", 0);
        }
        throw e;
    }

    room->setPlayerMark(from, "zhuning_id-PlayClear", 0);
}

class ZhuningVS : public ViewAsSkill
{
public:
    ZhuningVS() : ViewAsSkill("zhuning")
    {
    }

    bool viewFilter(const QList<const Card *> &, const Card *) const
    {
        QString pattern = Sanguosha->getCurrentCardUsePattern();
        if (pattern == "@@zhuning")
            return false;
        return true;
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        QString pattern = Sanguosha->getCurrentCardUsePattern();
        if (pattern == "@@zhuning") {
            if (!cards.isEmpty()) return NULL;
            int id = Self->getMark("zhuning_id-PlayClear") - 1;
            if (id < 0) return NULL;
            const Card *card = Sanguosha->getEngineCard(id);
            Card *c = Sanguosha->cloneCard(card->objectName(), Card::NoSuit, 0);
            c->setSkillName("_zhuning");
            return c;
        }

        if (cards.isEmpty()) return NULL;
        ZhuningCard *c = new ZhuningCard;
        c->addSubcards(cards);
        return c;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        if (player->getMark("zhuning_extra-PlayClear") > 0)
            return player->usedTimes("ZhuningCard") < 2;
        return !player->hasUsed("ZhuningCard");
    }

    bool isEnabledAtResponse(const Player *, const QString &pattern) const
    {
        return pattern == "@@zhuning";
    }
};

class Zhuning : public TriggerSkill
{
public:
    Zhuning() : TriggerSkill("zhuning")
    {
        events << CardsMoveOneTime << DamageDone << CardFinished;
        view_as_skill = new ZhuningVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    /*int getPriority(TriggerEvent event) const
    {
        if (event == CardsMoveOneTime)
            return TriggerSkill::getPriority(event) + 2;
        return TriggerSkill::getPriority(event);
    }*/

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == CardsMoveOneTime) {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            QVariantList xi = room->getTag("ZhuningXi").toList();

            if (move.from == player && move.from_places.contains(Player::PlaceHand)) {
                foreach (int id, move.card_ids) {
                    if (!xi.contains(QVariant(id))) continue;
                    xi.removeOne(id);
                }
                room->setTag("ZhuningXi", xi);

                int mark = 0;
                foreach (int id, player->handCards()) {
                    if (!xi.contains(QVariant(id))) continue;
                    mark++;
                    room->setCardTip(id, "lyznxi");
                }
                room->setPlayerMark(player, "&lyznxi", mark);

                const TriggerSkill *fengxiang = Sanguosha->getTriggerSkill("fengxiang");  //神杀对CardsMoveOneTimeStruct的处理，导致只能这样做了
                if (fengxiang) {
                    ServerPlayer *mostxi = room->getTag("MostXiPlayer").value<ServerPlayer *>();
                    QList<ServerPlayer *> players = room->getAlivePlayers();
                    qSort(players.begin(), players.end(), Fengxiang::sortByXi);
                    int mark1 = players.first()->getMark("&lyznxi"), mark2 = players.at(1)->getMark("&lyznxi");
                    if (mark1 > 0 && mark2 != mark1) {
                        room->setTag("MostXiPlayer", QVariant::fromValue(players.first()));
                        if (players.first() != mostxi && mostxi) {
                            foreach (ServerPlayer *p, room->getAllPlayers()) {
                                if (p->isDead() || !p->hasSkill("fengxiang")) continue;
                                QVariant _data = "fengxiang";
                                fengxiang->trigger(CardsMoveOneTime, room, p, _data);
                            }
                        }
                    }
                }
            }

            if (move.to != player || move.to_place != Player::PlaceHand || move.reason.m_reason != CardMoveReason::S_REASON_GIVE ||
                    move.reason.m_skillName != objectName()) return false;
            foreach (int id, move.card_ids) {
                if (xi.contains(QVariant(id))) continue;
                xi << id;
            }
            room->setTag("ZhuningXi", xi);

            int mark = 0;
            foreach (int id, player->handCards()) {
                if (!xi.contains(QVariant(id))) continue;
                mark++;
            }
            room->setPlayerMark(player, "&lyznxi", mark);

            const TriggerSkill *fengxiang = Sanguosha->getTriggerSkill("fengxiang");
            if (fengxiang) {
                ServerPlayer *mostxi = room->getTag("MostXiPlayer").value<ServerPlayer *>();
                QList<ServerPlayer *> players = room->getAlivePlayers();
                qSort(players.begin(), players.end(), Fengxiang::sortByXi);
                int mark1 = players.first()->getMark("&lyznxi"), mark2 = players.at(1)->getMark("&lyznxi");
                if (mark1 > 0 && mark2 != mark1) {
                    room->setTag("MostXiPlayer", QVariant::fromValue(players.first()));
                    if (players.first() != mostxi && mostxi) {
                        foreach (ServerPlayer *p, room->getAllPlayers()) {
                            if (p->isDead() || !p->hasSkill("fengxiang")) continue;
                            QVariant _data = "fengxiang";
                            fengxiang->trigger(CardsMoveOneTime, room, p, _data);
                        }
                    }
                }
            }
        } else if (event == DamageDone) {
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.card) return false;
            if (damage.card->isKindOf("Slash") || (damage.card->isDamageCard() && damage.card->isNDTrick()))
                room->setCardFlag(damage.card, "zhuning_damaged");
        } else {
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card || use.card->hasFlag("zhuning_damaged")) return false;
            if (use.card->isKindOf("Slash") || (use.card->isDamageCard() && use.card->isNDTrick())) {
                ServerPlayer *user = NULL;
                foreach (QString flag, use.card->getFlags()) {
                    if (!flag.startsWith("zhuning_used_card_")) continue;
                    QString name = flag.split("_").last();
                    user = room->findChild<ServerPlayer *>(name);
                    if (user) break;
                }
                if (user && user->isAlive())
                    room->addPlayerMark(user, "zhuning_extra-PlayClear");
            }
        }

        return false;
    }
};

SP4Package::SP4Package()
    : Package("sp4")
{




    General *new_liuxie = new General(this, "new_liuxie", "qun", 3);
    new_liuxie->addSkill("mizhao");
    new_liuxie->addSkill(new NewTianming);


    General *tenyear_huangchengyan = new General(this, "tenyear_huangchengyan", "qun", 3);
    tenyear_huangchengyan->addSkill(new TenyearJiezhen);
    tenyear_huangchengyan->addSkill(new TenyearZecai);
    tenyear_huangchengyan->addSkill(new TenyearZecaiLose);
    tenyear_huangchengyan->addSkill(new TenyearZecaiRecord);
    tenyear_huangchengyan->addSkill(new TenyearYinshi);
    tenyear_huangchengyan->addSkill(new TenyearYinshiDamage);
    related_skills.insertMulti("tenyearzecai", "#tenyearzecai");
    related_skills.insertMulti("tenyearzecai", "#tenyearzecai-record");
    related_skills.insertMulti("tenyearyinshi", "#tenyearyinshi");

    General *luyusheng = new General(this, "luyusheng", "wu", 3, false);
    luyusheng->addSkill(new Zhente);
    luyusheng->addSkill(new ZhenteClear);
    luyusheng->addSkill(new Zhiwei);
    luyusheng->addSkill(new ZhiweiEffect);
    related_skills.insertMulti("zhente", "#zhente");
    related_skills.insertMulti("zhiwei", "#zhiwei");




    General *huaxin = new General(this, "huaxin", "wei", 3);
    huaxin->addSkill(new Wanggui);
    huaxin->addSkill(new Xibing);






    General *tenyear_lvkuanglvxiang = new General(this, "tenyear_lvkuanglvxiang", "wei", 4);
    tenyear_lvkuanglvxiang->addSkill(new TenyearShuhe);
    tenyear_lvkuanglvxiang->addSkill(new TenyearLiehou);
    tenyear_lvkuanglvxiang->addSkill(new TenyearLiehouEffect);


    General *tenyear_zoushi = new General(this, "tenyear_zoushi", "qun", 3, false);
    tenyear_zoushi->addSkill(new TenyearHuoshui);
    tenyear_zoushi->addSkill(new TenyearHuoshuiClear);
    tenyear_zoushi->addSkill(new TenyearQingcheng);
    related_skills.insertMulti("tenyearhuoshui", "#tenyearhuoshui-clear");


    General *qiuliju = new General(this, "qiuliju", "qun", 6);
    qiuliju->setStartHp(4);
    qiuliju->addSkill(new Koulve("koulve"));
    qiuliju->addSkill(new Suirenq);

    General *second_qiuliju = new General(this, "second_qiuliju", "qun", 6);
    second_qiuliju->setStartHp(4);
    second_qiuliju->addSkill(new Koulve("secondkoulve"));
    second_qiuliju->addSkill(new FakeMoveSkill("secondkoulve"));
    second_qiuliju->addSkill("suirenq");
    related_skills.insertMulti("secondkoulve", "#secondkoulve-fake-move");


    General *zhanghu = new General(this, "zhanghu", "wei", 4);
    zhanghu->addSkill(new Cuijian);
    zhanghu->addSkill(new Tongyuan);
    zhanghu->addSkill(new TongyuanEffect);
    related_skills.insertMulti("tongyuan", "#tongyuan");

    General *second_zhanghu = new General(this, "second_zhanghu", "wei", 4);
    second_zhanghu->addSkill(new SecondCuijian);
    second_zhanghu->addSkill(new SecondTongyuan);
    second_zhanghu->addSkill(new SecondTongyuanEffect);
    related_skills.insertMulti("secondtongyuan", "#secondtongyuan");


    General *simafu = new General(this, "simafu", "wei", 3);
    simafu->addSkill(new Xunde);
    simafu->addSkill(new Chenjie);



    General *heyan = new General(this, "heyan", "wei", 3);
    heyan->addSkill(new Yachai);
    heyan->addSkill(new YachaiLimit);
    heyan->addSkill(new Qingtan);
    related_skills.insertMulti("yachai", "#yachai-limit");


    General *wanniangongzhu = new General(this, "wanniangongzhu", "qun", 3, false);
    wanniangongzhu->addSkill(new Zhenge);
    wanniangongzhu->addSkill(new Xinghan);
    wanniangongzhu->addSkill(new XinghanRecord);
    related_skills.insertMulti("xinghan", "#xinghan-record");




    General *liuyong = new General(this, "liuyong", "shu", 3);
    liuyong->addSkill(new Zhuning);
    liuyong->addSkill(new Fengxiang);

    //addMetaObject<Meirenji>();
    //addMetaObject<Xiaolicangdao>();
    addMetaObject<TenyearJiezhenCard>();
    addMetaObject<TenyearShuheCard>();
    addMetaObject<TenyearHuoshuiCard>();
    addMetaObject<TenyearQingchengCard>();
    addMetaObject<CuijianCard>();
    addMetaObject<SecondCuijianCard>();
    addMetaObject<QingtanCard>();
    addMetaObject<ZhuningCard>();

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
