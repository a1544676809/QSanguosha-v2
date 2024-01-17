#include "god.h"
//#include "client.h"
#include "engine.h"
#include "maneuvering.h"
//#include "general.h"
//#include "settings.h"
#include "clientplayer.h"
#include "wrapped-card.h"
#include "room.h"
#include "roomthread.h"
#include "json.h"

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







GodPackage::GodPackage()
    : Package("god")
{
    General *shencaopi = new General(this, "shencaopi", "god", 6);
    shencaopi->addSkill(new Chuyuan);
    shencaopi->addSkill(new ChuyuanKeep);
    shencaopi->addSkill(new Dengji);
    shencaopi->addRelateSkill("tianxing");
    shencaopi->addRelateSkill("tenyearrende");
    shencaopi->addRelateSkill("tenyearzhiheng");
    shencaopi->addRelateSkill("olluanji");
    shencaopi->addRelateSkill("olfangquan");
    related_skills.insertMulti("chuyuan", "#chuyuan-keep");

    General *shenzhenji = new General(this, "shenzhenji", "god", 4, false);
    shenzhenji->addSkill(new Shenfu);
    shenzhenji->addSkill(new Qixian);

    //General *shendianwei = new General(this, "shendianwei", "god");
    //shendianwei->addSkill(new Juanjia);

    skills << new Tianxing;
}

ADD_PACKAGE(God)

class Xiuluo : public PhaseChangeSkill
{
public:
    Xiuluo() : PhaseChangeSkill("xiuluo")
    {
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return PhaseChangeSkill::triggerable(target)
            && target->getPhase() == Player::Start
            && target->canDiscard(target, "h")
            && hasDelayedTrick(target);
    }

    bool onPhaseChange(ServerPlayer *target, Room *room) const
    {
        while (hasDelayedTrick(target) && target->canDiscard(target, "h")) {
            QStringList suits;
            foreach (const Card *jcard, target->getJudgingArea()) {
                if (!suits.contains(jcard->getSuitString()))
                    suits << jcard->getSuitString();
            }

            const Card *card = room->askForCard(target, QString(".|%1|.|hand").arg(suits.join(",")),
                "@xiuluo", QVariant(), objectName());
            if (!card || !hasDelayedTrick(target)) break;
            room->broadcastSkillInvoke(objectName());

            QList<int> avail_list, other_list;
            foreach (const Card *jcard, target->getJudgingArea()) {
                if (jcard->isKindOf("SkillCard")) continue;
                if (jcard->getSuit() == card->getSuit())
                    avail_list << jcard->getEffectiveId();
                else
                    other_list << jcard->getEffectiveId();
            }
            room->fillAG(avail_list + other_list, NULL, other_list);
            int id = room->askForAG(target, avail_list, false, objectName());
            room->clearAG();
            room->throwCard(id, NULL);
        }

        return false;
    }

private:
    static bool hasDelayedTrick(const ServerPlayer *target)
    {
        foreach(const Card *card, target->getJudgingArea())
            if (!card->isKindOf("SkillCard")) return true;
        return false;
    }
};

class Shenwei : public DrawCardsSkill
{
public:
    Shenwei() : DrawCardsSkill("#shenwei-draw")
    {
        frequency = Compulsory;
    }

    int getDrawNum(ServerPlayer *player, int n) const
    {
        Room *room = player->getRoom();

        room->broadcastSkillInvoke("shenwei");
        room->sendCompulsoryTriggerLog(player, "shenwei");

        return n + 2;
    }
};

class ShenweiKeep : public MaxCardsSkill
{
public:
    ShenweiKeep() : MaxCardsSkill("shenwei")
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

class Shenji : public TargetModSkill
{
public:
    Shenji() : TargetModSkill("shenji")
    {
    }

    int getExtraTargetNum(const Player *from, const Card *) const
    {
        if (from->hasSkill(this) && from->getWeapon() == NULL)
            return 2;
        else
            return 0;
    }
};

HulaoPassPackage::HulaoPassPackage()
    : Package("HulaoPass")
{
    General *shenlvbu1 = new General(this, "shenlvbu1", "god", 8, true, true); // SP 008 (2-1)
    shenlvbu1->addSkill("mashu");
    shenlvbu1->addSkill("wushuang");

    General *shenlvbu2 = new General(this, "shenlvbu2", "god", 4, true, true); // SP 008 (2-2)
    shenlvbu2->addSkill("mashu");
    shenlvbu2->addSkill("wushuang");
    shenlvbu2->addSkill(new Xiuluo);
    shenlvbu2->addSkill(new ShenweiKeep);
    shenlvbu2->addSkill(new Shenwei);
    shenlvbu2->addSkill(new Shenji);
    related_skills.insertMulti("shenwei", "#shenwei-draw");

    General *shenlvbu3 = new General(this, "shenlvbu3", "god", 4, true, true);
    shenlvbu3->addSkill("wushuang");
    shenlvbu3->addSkill(new Shenqu);
    shenlvbu3->addSkill(new Jiwu);
	addMetaObject<JiwuCard>();
}

ADD_PACKAGE(HulaoPass)