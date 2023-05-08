#include "maotu.h"
#include "skill.h"
#include "engine.h"
#include "client.h"
#include "god.h"
#include "standard.h"
#include "maneuvering.h"
#include "clientplayer.h"
#include "util.h"
#include "wrapped-card.h"
#include "room.h"
#include "roomthread.h"
#include "json.h"
#include "clientstruct.h"
#include "sp4.h"

class MTLiaoshi : public TriggerSkill
{
public:
    MTLiaoshi() :TriggerSkill("mtliaoshi")
    {
        events << HpChanged << CardsMoveOneTime;
        waked_skills = "#mtliaoshi";
    }

    static void DOSTH(ServerPlayer *player, QString choice, bool change_num, QString reason)
    {
        Room *room = player->getRoom();
        int num = player->getMark("&mtliaoshi_num");
        int new_num = num;

        if (choice == "discard") {
            new_num++;
            if (new_num > 8)
                new_num = 1;
            if (player->canDiscard(player, "he"))
                room->askForDiscard(player, reason, 2, 2, false, true); //objectName()会报错
        } else if (choice == "lose") {
            new_num++;
            if (new_num > 8)
                new_num = 1;
            room->loseHp(HpLostStruct(player, 1, reason, player));
        } else if (choice == "draw") {
            new_num--;
            if (new_num < 1)
                new_num = 8;
            player->drawCards(2, reason);
        } else {
            new_num--;
            if (new_num < 1)
                new_num = 8;
            room->recover(player, RecoverStruct(player));
        }
        if (change_num && player->isAlive()) {  //复活后数字应该也变化了，这里为了ui，偷懒
            room->setPlayerMark(player, "&mtliaoshi_num", new_num);
            QVariant data = "mtliaoshi_choice_" + choice;
            room->getThread()->trigger(EventForDiy, room, player, data);
        }
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        int num = player->getMark("&mtliaoshi_num");
        if (num <= 0) return false;

        if (event == HpChanged && num != player->getHp()) return false;

        bool ok = false;

        if (event == CardsMoveOneTime) {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.to == player && move.to_place == Player::PlaceHand && num == player->getHandcardNum())
                ok = true;
            else if (move.from == player && move.from_places.contains(Player::PlaceHand) && num == player->getHandcardNum())
                ok = true;
        }

        if (!ok) return false;

        QStringList choices;
        int dis = 0;

        foreach (int id, player->handCards() + player->getEquipsId()) {
            if (player->canDiscard(player, id))
                dis++;
        }
        if (dis > 1) choices << "discard";
        choices << "lose" << "draw";
        if (player->isWounded()) choices << "recover";

        QString choice = room->askForChoice(player, objectName(), choices.join("+"));
        DOSTH(player, choice, true, objectName());
        return false;
    }
};

class MTLiaoshiChoose : public GameStartSkill
{
public:
    MTLiaoshiChoose() : GameStartSkill("#mtliaoshi")
    {
    }

    void onGameStart(ServerPlayer *player) const
    {
        Room *room = player->getRoom();
        room->sendCompulsoryTriggerLog(player, "mtliaoshi", true, true);
        QStringList choices;
        for (int i = 0; i < 8; i++) {
            int j = i + 1;
            if (j == player->getHp() || j == player->getHandcardNum()) continue;
            choices << QString::number(j);
        }
        if (choices.isEmpty()) return;
        QString choice = room->askForChoice(player, "mtliaoshi_num", choices.join("+"));
        int num = choice.toInt();
        if (num <= 0)
            num = 1;
        room->setPlayerMark(player, "&mtliaoshi_num", num);
    }
};

class MTTongyi : public TriggerSkill
{
public:
    MTTongyi() :TriggerSkill("mttongyi")
    {
        events << EventForDiy;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        QString str = data.toString();
        if (!str.startsWith("mtliaoshi_choice_")) return false;

        QString choice = str.split("_").last();
        QList<ServerPlayer *> targets;

        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->getMark("mttongyi_target-Keep") > 0) continue;
            if (choice == "recover" && !p->isWounded()) continue;
            if (choice == "discard" && p->getCardCount() < 2) continue;
            targets << p;
        }
        if (targets.isEmpty()) return false;

        ServerPlayer *t = room->askForPlayerChosen(player, targets, objectName(), "@mttongyi-invoke", true, true);
        if (!t) return false;
        player->peiyin(this);

        room->addPlayerMark(t, "mttongyi_target-Keep");
        MTLiaoshi::DOSTH(t, choice, false, objectName());
        return false;
    }
};

class MTXianzhengVS : public OneCardViewAsSkill
{
public:
    MTXianzhengVS() : OneCardViewAsSkill("mtxianzheng")
    {
        response_pattern = "@@mtxianzheng";
        response_or_use = true;
    }

    bool viewFilter(const Card *to_select) const
    {
        Slash *slash = new Slash(Card::SuitToBeDecided, -1);
        slash->addSubcard(to_select);
        slash->deleteLater();
        slash->setSkillName(objectName());
        return slash->isAvailable(Self);
    }

    const Card *viewAs(const Card *to_select) const
    {
        Slash *slash = new Slash(Card::SuitToBeDecided, -1);
        slash->addSubcard(to_select);
        slash->setSkillName(objectName());
        return slash;
    }
};

class MTXianzheng : public TriggerSkill
{
public:
    MTXianzheng() :TriggerSkill("mtxianzheng")
    {
        events << EventPhaseStart << Damage;
        view_as_skill = new MTXianzhengVS;
    }

    bool trigger(TriggerEvent event, Room* room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() != Player::Start) return false;
            if (player->isNude() && player->getHandPile().isEmpty()) return false;
            room->askForUseCard(player, "@@mtxianzheng", "@mtxianzheng");
        } else {
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.card || !damage.card->isKindOf("Slash") || damage.to->isDead()) return false;
            if (damage.to->getEquips().isEmpty() && damage.to->getJudgingArea().isEmpty()) return false;
            QList<ServerPlayer *> players;
            players << damage.to;
            if (!room->canMoveField("ej", players, room->getOtherPlayers(damage.to))) return false;
            if (!player->askForSkillInvoke(this, "mtxianzheng:" + damage.to->objectName())) return false;
            player->peiyin(this);
            room->moveField(player, objectName(), false, "ej", players, room->getOtherPlayers(damage.to));
        }
        return false;
    }
};

class MTNianchou : public TriggerSkill
{
public:
    MTNianchou() :TriggerSkill("mtnianchou")
    {
        events << EventPhaseStart << Death;
        shiming_skill = true;
        waked_skills = "tenyearshensu,baobian,#mtnianchou";
    }

    bool trigger(TriggerEvent event, Room* room, ServerPlayer *player, QVariant &data) const
    {
        if (player->getMark(objectName()) > 0) return false;

        if (event == EventPhaseStart) {
            if (player->getPhase() != Player::RoundStart) return false;
            ServerPlayer *t = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@mtnianchou-target", true, true);
            if (!t) return false;
            player->peiyin(this);
            room->addPlayerMark(player, "mtnianchou_from-Clear");
            room->addPlayerMark(t, "mtnianchou_to-Clear");

            if (player->getHp() != 1) return false;
            room->sendShimingLog(player, this, false);
            room->handleAcquireDetachSkills(player, "-mtxianzheng|-mtnianchou|baobian");
        } else {
            DeathStruct death = data.value<DeathStruct>();
            if (death.who == player || !death.who) return false;
            if (!death.damage || death.damage->from != player) return false;
            room->sendShimingLog(player, this);

            QString choices = "draw";
            if (player->isWounded()) choices = "recover+draw";
            QString choice = room->askForChoice(player, objectName(), choices);

            if (choice == "draw")
                player->drawCards(2, objectName());
            else
                room->recover(player, RecoverStruct(player));

            room->handleAcquireDetachSkills(player, "tenyearshensu");
        }
        return false;
    }
};

class MTNianchouTargetMod : public TargetModSkill
{
public:
    MTNianchouTargetMod() : TargetModSkill("#mtnianchou")
    {
        frequency = NotFrequent;
        shiming_skill = true;
        pattern = "^SkillCard";
    }

    int getDistanceLimit(const Player *from, const Card *, const Player *to) const
    {
        if (from->getMark("mtnianchou_from-Clear") > 0 && to && to->getMark("mtnianchou_to-Clear") > 0)
            return 1000;
        else
            return 0;
    }
};

MTJieliCard::MTJieliCard()
{
    will_throw = false;
    handling_method = Card::MethodNone;
}

bool MTJieliCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    Duel *duel = new Duel(Card::SuitToBeDecided, -1);
    duel->setSkillName(objectName());
    duel->deleteLater();
    duel->addSubcards(subcards);
    return duel->subcardsLength() > 0 && duel->targetFilter(targets, to_select, Self) && !Self->isProhibited(to_select, duel, targets);
}

const Card *MTJieliCard::validate(CardUseStruct &) const
{
    Duel *duel = new Duel(Card::SuitToBeDecided, -1);
    duel->setSkillName(objectName());
    duel->deleteLater();
    duel->addSubcards(subcards);
    return duel;
}

class MTJieliVS : public ZeroCardViewAsSkill
{
public:
    MTJieliVS() : ZeroCardViewAsSkill("mtjieli")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        if (player->isKongcheng())
            return false;
        else {
            if (player->getMark("SkillDescriptionArg1_mtjieli") <= 1)
                return !player->hasUsed("MTJieliCard");
            else
                return player->usedTimes("MTJieliCard") < player->getMark("SkillDescriptionArg1_mtjieli");
        }
    }

    const Card *viewAs() const
    {
        QString choice = Self->tag["mtjieli"].toString();

        Duel *duel = new Duel(Card::SuitToBeDecided, -1);
        duel->setSkillName(objectName());
        duel->deleteLater();

        MTJieliCard *card = new MTJieliCard;

        foreach (const Card *c, Self->getHandcards()) {
            if ((c->isRed() && choice == "red") || (c->isBlack() && choice == "black")) {
                duel->addSubcard(c);
                card->addSubcard(c);
            }
        }

        if (duel->subcardsLength() > 0 && duel->isAvailable(Self))
            return card;
        return NULL;
    }
};

class MTJieli : public TriggerSkill
{
public:
    MTJieli() :TriggerSkill("mtjieli")
    {
        events << CardFinished << DamageDone << EventPhaseChanging;
        view_as_skill = new MTJieliVS;
        waked_skills = "#mtjieli";
    }

    QDialog *getDialog() const
    {
        return TiansuanDialog::getInstance("mtjieli");
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room* room, ServerPlayer *player, QVariant &data) const
    {
        if (event == CardFinished) {
            if (player->getPhase() == Player::NotActive) return false;

            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card->isKindOf("Duel")) return false;

            foreach (QString flag, use.card->getFlags()) {
                if (!flag.startsWith("mtjieli_damage_point_")) continue;
                QStringList flags = flag.split("_");
                if (flags.length() != 4) continue;
                int damage = flags.last().toInt();
                if (damage < 2) continue;

                room->notifySkillInvoked(player, objectName());
                LogMessage log;
                log.type = "#MTJieliTimes";
                log.from = player;
                log.arg = objectName();
                room->sendLog(log);

                int mark = player->getMark("SkillDescriptionArg1_mtjieli");
                if (mark <= 0) mark = 1;
                room->setPlayerMark(player, "SkillDescriptionArg1_mtjieli", mark + 1);
                room->changeTranslation(player, "mtjieli", 1);
                break;
            }
        } else if (event == EventPhaseChanging) {
            if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
            room->setPlayerMark(player, "SkillDescriptionArg1_mtjieli", 0);
            room->changeTranslation(player, "mtjieli", 2);
        } else {
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.card || !damage.card->isKindOf("Duel")) return false;
            ServerPlayer *user = room->getCardUser(damage.card);
            if (!user || user->getPhase() == Player::NotActive) return false;

            int d = 0;

            foreach (QString flag, damage.card->getFlags()) {
                if (!flag.startsWith("mtjieli_damage_point_")) continue;
                QStringList flags = flag.split("_");
                if (flags.length() != 4) continue;

                room->setCardFlag(damage.card, "-" + flag);

                int dd = flags.last().toInt();
                if (dd > d)
                    d = dd;
            }

            d += damage.damage;
            room->setCardFlag(damage.card, "mtjieli_damage_point_" + QString::number(d));
        }
        return false;
    }
};

class MTJieliTargetMod : public TargetModSkill
{
public:
    MTJieliTargetMod() : TargetModSkill("#mtjieli")
    {
        frequency = NotFrequent;
        pattern = "Duel";
    }

    int getExtraTargetNum(const Player *from, const Card *) const
    {
        if (from->hasSkill("mtjieli"))
            return 1;
        else
            return 0;
    }
};

class MTFuyi : public TriggerSkill
{
public:
    MTFuyi() :TriggerSkill("mtfuyi")
    {
        events << Death;
        frequency = Wake;
        waked_skills = "#mtfuyi,#mtfuyi-turn";
    }

    bool canWake(TriggerEvent, ServerPlayer *player, QVariant &data, Room *room) const
    {
        if (player->getMark(objectName()) > 0) return false;
        if (player->canWake(objectName())) return true;

        DeathStruct death = data.value<DeathStruct>();

        if (death.who == player) return false;
        if (death.damage && death.damage->from && death.damage->from == player) return false;
        room->sendCompulsoryTriggerLog(player, this);
        return true;
    }

    bool trigger(TriggerEvent, Room* room, ServerPlayer *player, QVariant &) const
    {
        room->doSuperLightbox("mt_zhugeshang", "mtfuyi");
        room->setPlayerMark(player, "mtfuyi", 1);
        if (room->changeMaxHpForAwakenSkill(player, 1, objectName())) {
            room->recover(player, RecoverStruct(objectName(), player));
            room->addPlayerMark(player, "&mtfuyi_buff");
            room->addPlayerMark(player, "mtfuyi_extra_turn");
        }
        return false;
    }
};

class MTFuyiDamage : public TriggerSkill
{
public:
    MTFuyiDamage() :TriggerSkill("#mtfuyi")
    {
        events << ConfirmDamage;
        frequency = Wake;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent, Room* room, ServerPlayer *, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (!damage.to || damage.to->isDead()) return false;

        int d = damage.damage;

        if (damage.from && damage.from->getMark("&mtfuyi_buff") > 0) {
            d += damage.from->getMark("&mtfuyi_buff");

            LogMessage log;
            log.type = "#MTFuyiDamage";
            log.from = damage.from;
            log.to << damage.to;
            log.arg = "mtfuyi";
            log.arg2 = QString::number(d);
            room->sendLog(log);
            room->notifySkillInvoked(damage.from, "mtfuyi");
            damage.from->peiyin("mtfuyi");

            damage.damage = d;
            data = QVariant::fromValue(damage);
        }

        if (damage.to->getMark("&mtfuyi_buff") > 0) {
            d += damage.to->getMark("&mtfuyi_buff");

            LogMessage log;
            log.type = "#MTFuyiDamage";
            log.from = damage.to;
            log.to << damage.to;
            log.arg = "mtfuyi";
            log.arg2 = QString::number(d);
            room->sendLog(log);
            room->notifySkillInvoked(damage.to, "mtfuyi");
            damage.to->peiyin("mtfuyi");

            damage.damage = d;
            data = QVariant::fromValue(damage);
        }
        return false;
    }
};

class MTFuyiTurn : public PhaseChangeSkill
{
public:
    MTFuyiTurn() :PhaseChangeSkill("#mtfuyi-turn")
    {
        frequency = Wake;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->getPhase() == Player::NotActive;
    }

    bool onPhaseChange(ServerPlayer *target) const
    {
        Room *room = target->getRoom();
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            int mark = p->getMark("mtfuyi_extra_turn");
            if (mark <= 0) continue;

            for (int i = 0; i < mark; i++) {
                if (p->isDead()) break;
                room->removePlayerMark(p, "mtfuyi_extra_turn");

                LogMessage log;
                log.type = "#MTFuyiTurn";
                log.from = p;
                log.arg = "mtfuyi";
                room->sendLog(log);

                p->gainAnExtraTurn();
            }
        }
        return false;
    }
};

class MTZhongyi : public TriggerSkill
{
public:
    MTZhongyi() :TriggerSkill("mtzhongyi")
    {
        events << TargetConfirming << EventPhaseStart;
        waked_skills = "#mtzhongyi";
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room* room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() != Player::Finish) return false;

            ServerPlayer *current = room->getCurrent();
            if (!current || current->isDead() || current->isNude()) return false;

            foreach (ServerPlayer *p, room->getAllPlayers()) {
                foreach (ServerPlayer *pp, room->getAllPlayers()) {
                    if (pp->getMark("mtzhongyi_dead-Keep") > 0) continue;
                    if (pp->getHp() != pp->getMark("mtzhongyi_hp-Keep")) continue;
                    int mark = pp->getMark("mtzhongyi_" + p->objectName() + "-Keep");
                    //room->setPlayerMark(pp, "mtzhongyi_" + p->objectName() + "-Keep", 0);  //以防再给一个结束阶段
                    if (mark <= 0) continue;
                    if (p->isDead()) continue;

                    for (int i = 0; i < mark; i++) {
                        if (current->isDead() || current->isNude()) break;
                        if (p == current && p->getEquips().isEmpty()) break;
                        if (!p->askForSkillInvoke(this, "current:" + current->objectName())) break;
                        p->peiyin(this);
                        int card_id = room->askForCardChosen(p, current, p == current ? "e" : "he", "mtzhongyi");
                        CardMoveReason reason(CardMoveReason::S_REASON_EXTRACTION, p->objectName());
                        room->obtainCard(p, Sanguosha->getCard(card_id),
                            reason, room->getCardPlace(card_id) != Player::PlaceHand);
                    }

                }
            }
        } else {
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.to.length() != 1) return false;
            if (use.card->isKindOf("Slash") || (use.card->isDamageCard() && !use.card->isKindOf("DelayedTrick"))) {
                ServerPlayer *t = use.to.first();
                foreach (ServerPlayer *p, room->getAllPlayers()) {
                    if (p->isDead() || !p->hasSkill(this)) continue;
                    if (t->isDead() || !use.to.contains(t) || use.to.length() != 1) continue;
                    if (t == p || t->getHandcardNum() < p->getHandcardNum()) {
                        if (!p->askForSkillInvoke(this, "draw:" + t->objectName())) continue;
                        p->peiyin(this);
                        room->addPlayerMark(t, "mtzhongyi_" + p->objectName() + "-Keep");
                        t->drawCards(1, objectName());
                    }
                }
            }
        }
        return false;
    }
};

class MTZhongyiRecord : public TriggerSkill
{
public:
    MTZhongyiRecord() :TriggerSkill("#mtzhongyi")
    {
        events << EventPhaseStart << EventPhaseChanging;
        global = true;
    }

    bool trigger(TriggerEvent event, Room* room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() != Player::RoundStart) return false;
            foreach (ServerPlayer *p, room->getAllPlayers(true)) {
                if (p->isDead())
                    room->addPlayerMark(p, "mtzhongyi_dead-Keep");  //复活后应该没有记录，只能这么处理了
                int hp = p->getHp();
                room->setPlayerMark(p, "mtzhongyi_hp-Keep", hp);
            }
        } else {
            if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
            foreach (ServerPlayer *p, room->getAllPlayers(true)) {
                foreach (QString mark, p->getMarkNames()) {
                    if (!mark.startsWith("mtzhongyi_") || !mark.endsWith("-Keep")) continue;
                    room->setPlayerMark(p, mark, 0);
                }
            }
        }
        return false;
    }
};

MaotuPackage::MaotuPackage()
    : Package("maotu")
{
    General *mt_wenhui = new General(this, "mt_wenhui", "wei", 3);
    mt_wenhui->addSkill(new MTLiaoshi);
    mt_wenhui->addSkill(new MTLiaoshiChoose);
    mt_wenhui->addSkill(new MTTongyi);

    General *mt_xiahouba = new General(this, "mt_xiahouba", "wei", 4);
    mt_xiahouba->addSkill(new MTXianzheng);
    mt_xiahouba->addSkill(new MTNianchou);
    mt_xiahouba->addSkill(new MTNianchouTargetMod);

    General *mt_zhugeshang = new General(this, "mt_zhugeshang", "shu", 4);
    mt_zhugeshang->addSkill(new MTJieli);
    mt_zhugeshang->addSkill(new MTJieliTargetMod);
    mt_zhugeshang->addSkill(new MTFuyi);
    mt_zhugeshang->addSkill(new MTFuyiDamage);
    mt_zhugeshang->addSkill(new MTFuyiTurn);

    General *mt_luoxian = new General(this, "mt_luoxian", "shu", 4);
    mt_luoxian->addSkill(new MTZhongyi);
    mt_luoxian->addSkill(new MTZhongyiRecord);

    addMetaObject<MTJieliCard>();
}

ADD_PACKAGE(Maotu)
