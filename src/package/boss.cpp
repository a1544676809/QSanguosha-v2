#include "boss.h"
//#include "settings.h"
//#include "skill.h"
#include "standard.h"
//#include "client.h"
//#include "clientplayer.h"
#include "engine.h"
#include "room.h"
#include "roomthread.h"
//#include "wrapped-card.h"

class BossGuimei : public ProhibitSkill
{
public:
    BossGuimei() : ProhibitSkill("bossguimei")
    {
    }

    bool isProhibited(const Player *, const Player *to, const Card *card, const QList<const Player *> &) const
    {
        return card->isKindOf("DelayedTrick") && to->hasSkill(this);
    }
};

class BossDidong : public PhaseChangeSkill
{
public:
    BossDidong() : PhaseChangeSkill("bossdidong")
    {
    }

    bool onPhaseChange(ServerPlayer *target, Room *room) const
    {
        if (target->getPhase() != Player::Finish) return false;

        ServerPlayer *player = room->askForPlayerChosen(target, room->getOtherPlayers(target), objectName(), "bossdidong-invoke", true, true);
        if (player) {
            room->broadcastSkillInvoke(objectName());
            player->turnOver();
        }
        return false;
    }
};

class BossShanbeng : public TriggerSkill
{
public:
    BossShanbeng() : TriggerSkill("bossshanbeng")
    {
        events << Death;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->hasSkill(this);
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DeathStruct death = data.value<DeathStruct>();
        if (player != death.who) return false;

        bool sendLog = false;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->getEquips().isEmpty()) continue;
            if (!sendLog) {
                sendLog = true;
                room->broadcastSkillInvoke(objectName());
                room->sendCompulsoryTriggerLog(player, objectName());
            }
            p->throwAllEquips();
        }
        return false;
    }
};

class BossBeiming : public TriggerSkill
{
public:
    BossBeiming() :TriggerSkill("bossbeiming")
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
        ServerPlayer *killer = death.damage ? death.damage->from : NULL;
        if (killer && killer != player) {
            LogMessage log;
            log.type = "#BeimingThrow";
            log.from = player;
            log.to << killer;
            log.arg = objectName();
            room->sendLog(log);
            room->notifySkillInvoked(player, objectName());

            room->broadcastSkillInvoke(objectName());

            killer->throwAllHandCards();
        }

        return false;
    }
};

class BossLuolei : public PhaseChangeSkill
{
public:
    BossLuolei() : PhaseChangeSkill("bossluolei")
    {
    }

    bool onPhaseChange(ServerPlayer *target, Room *room) const
    {
        if (target->getPhase() != Player::Start) return false;

        ServerPlayer *player = room->askForPlayerChosen(target, room->getOtherPlayers(target), objectName(), "bossluolei-invoke", true, true);
        if (player) {
            room->broadcastSkillInvoke(objectName());
            room->damage(DamageStruct(objectName(), target, player, 1, DamageStruct::Thunder));
        }
        return false;
    }
};

class BossGuihuo : public PhaseChangeSkill
{
public:
    BossGuihuo() : PhaseChangeSkill("bossguihuo")
    {
    }

    bool onPhaseChange(ServerPlayer *target, Room *room) const
    {
        if (target->getPhase() != Player::Start) return false;

        ServerPlayer *player = room->askForPlayerChosen(target, room->getOtherPlayers(target), objectName(), "bossguihuo-invoke", true, true);
        if (player) {
            room->broadcastSkillInvoke(objectName());
            room->damage(DamageStruct(objectName(), target, player, 1, DamageStruct::Fire));
        }
        return false;
    }
};

class BossMingbao : public TriggerSkill
{
public:
    BossMingbao() : TriggerSkill("bossmingbao")
    {
        events << Death;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->hasSkill(this);
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DeathStruct death = data.value<DeathStruct>();
        if (player != death.who) return false;

        room->broadcastSkillInvoke(objectName());
        room->sendCompulsoryTriggerLog(player, objectName());

        foreach(ServerPlayer *p, room->getOtherPlayers(player))
            room->damage(DamageStruct(objectName(), NULL, p, 1, DamageStruct::Fire));
        return false;
    }
};

class BossBaolian : public PhaseChangeSkill
{
public:
    BossBaolian() : PhaseChangeSkill("bossbaolian")
    {
        frequency = Compulsory;
    }

    int getPriority(TriggerEvent) const
    {
        return 4;
    }

    bool onPhaseChange(ServerPlayer *target, Room *room) const
    {
        if (target->getPhase() != Player::Finish) return false;

        room->broadcastSkillInvoke(objectName());
        room->sendCompulsoryTriggerLog(target, objectName());

        target->drawCards(2, objectName());
        return false;
    }
};

class BossManjia : public ViewAsEquipSkill
{
public:
    BossManjia() : ViewAsEquipSkill("bossmanjia")
    {
    }

    QString viewAsEquip(const Player *target) const
    {
        if (target->hasEquipArea(1) && !target->getArmor())
            return "vine";
        return QString();
    }
};

class BossXiaoshou : public PhaseChangeSkill
{
public:
    BossXiaoshou() : PhaseChangeSkill("bossxiaoshou")
    {
    }

    bool onPhaseChange(ServerPlayer *target, Room *room) const
    {
        if (target->getPhase() != Player::Finish) return false;

        QList<ServerPlayer *> players;
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            if (p->getHp() > target->getHp())
                players << p;
        }
        if (players.isEmpty()) return false;
        ServerPlayer *player = room->askForPlayerChosen(target, players, objectName(), "bossxiaoshou-invoke", true, true);
        if (player) {
            room->broadcastSkillInvoke(objectName());
            room->damage(DamageStruct(objectName(), target, player, 2));
        }
        return false;
    }
};

class BossGuiji : public TriggerSkill
{
public:
    BossGuiji() : TriggerSkill("bossguiji")
    {
        events << EventPhaseEnd;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (player->getPhase() != Player::Start || player->getJudgingArea().isEmpty())
            return false;

        room->broadcastSkillInvoke(objectName());
        room->sendCompulsoryTriggerLog(player, objectName());

        QList<const Card *> dtricks = player->getJudgingArea();
        int index = qrand() % dtricks.length();
        room->throwCard(dtricks.at(index), NULL, player);
        return false;
    }
};

class BossLianyu : public PhaseChangeSkill
{
public:
    BossLianyu() : PhaseChangeSkill("bosslianyu")
    {
    }

    bool onPhaseChange(ServerPlayer *target, Room *room) const
    {
        if (target->getPhase() != Player::Finish)
            return false;

        if (room->askForSkillInvoke(target, objectName())) {
            room->broadcastSkillInvoke(objectName());
            foreach(ServerPlayer *p, room->getOtherPlayers(target))
                room->damage(DamageStruct(objectName(), target, p, 1, DamageStruct::Fire));
        }
        return false;
    }
};

class BossTaiping : public DrawCardsSkill
{
public:
    BossTaiping() : DrawCardsSkill("bosstaiping")
    {
        frequency = Compulsory;
    }

    int getDrawNum(ServerPlayer *player, int n) const
    {
        Room *room = player->getRoom();

        room->broadcastSkillInvoke(objectName());
        room->sendCompulsoryTriggerLog(player, objectName());

        return n + 2;
    }
};

class BossSuoming : public PhaseChangeSkill
{
public:
    BossSuoming() : PhaseChangeSkill("bosssuoming")
    {
    }

    bool onPhaseChange(ServerPlayer *target, Room *room) const
    {
        if (target->getPhase() != Player::Finish) return false;

        QList<ServerPlayer *> to_chain;
        foreach (ServerPlayer *p, room->getOtherPlayers(target)) {
            if (!p->isChained())
                to_chain << p;
        }

        if (!to_chain.isEmpty() && room->askForSkillInvoke(target, objectName())) {
            room->broadcastSkillInvoke(objectName());

            foreach (ServerPlayer *p, to_chain) {
                if (p->isChained()) continue;
                p->setChained(true);
                room->broadcastProperty(p, "chained");
                room->setEmotion(p, "chain");
                room->getThread()->trigger(ChainStateChanged, room, p);
            }
        }
        return false;
    }
};

class BossXixing : public PhaseChangeSkill
{
public:
    BossXixing() : PhaseChangeSkill("bossxixing")
    {
    }

    bool onPhaseChange(ServerPlayer *target, Room *room) const
    {
        if (target->getPhase() != Player::Start) return false;

        QList<ServerPlayer *> chain;
        foreach (ServerPlayer *p, room->getOtherPlayers(target)) {
            if (p->isChained())
                chain << p;
        }
        if (chain.isEmpty()) return false;
        ServerPlayer *player = room->askForPlayerChosen(target, chain, objectName(), "bossxixing-invoke", true, true);
        if (player) {
            room->broadcastSkillInvoke(objectName());
            target->setFlags("bossxixing");
            try {
                room->damage(DamageStruct(objectName(), target, player, 1, DamageStruct::Thunder));
                if (target->isAlive() && target->hasFlag("bossxixing")) {
                    target->setFlags("-bossxixing");
                    if (target->isWounded())
                        room->recover(target, RecoverStruct(objectName(), target));
                }
            }
            catch (TriggerEvent triggerEvent) {
                if (triggerEvent == TurnBroken || triggerEvent == StageChange)
                    target->setFlags("-bossxixing");
                throw triggerEvent;
            }
        }
        return false;
    }
};

class BossQiangzheng : public PhaseChangeSkill
{
public:
    BossQiangzheng() : PhaseChangeSkill("bossqiangzheng")
    {
    }

    bool onPhaseChange(ServerPlayer *target, Room *room) const
    {
        if (target->getPhase() != Player::Finish) return false;

        bool can_invoke = false;
        foreach (ServerPlayer *p, room->getOtherPlayers(target)) {
            if (!p->isKongcheng()) {
                can_invoke = true;
                break;
            }
        }
        if (!can_invoke) return false;

        if (room->askForSkillInvoke(target, objectName())) {
            room->broadcastSkillInvoke(objectName());
            foreach (ServerPlayer *p, room->getOtherPlayers(target)) {
                if (p->isAlive() && !p->isKongcheng()) {
                    int card_id = room->askForCardChosen(target, p, "h", "bossqiangzheng");

                    CardMoveReason reason(CardMoveReason::S_REASON_EXTRACTION, target->objectName());
                    room->obtainCard(target, Sanguosha->getCard(card_id), reason, false);
                }
            }
        }
        return false;
    }
};

class BossZuijiu : public TriggerSkill
{
public:
    BossZuijiu() : TriggerSkill("bosszuijiu")
    {
        events << ConfirmDamage;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (damage.card && damage.card->isKindOf("Slash")) {
            LogMessage log;
            log.type = "#ZuijiuBuff";
            log.from = damage.from;
            log.to << damage.to;
            log.arg = QString::number(damage.damage);
            log.arg2 = QString::number(++damage.damage);
            room->sendLog(log);
            room->broadcastSkillInvoke(objectName());
            room->notifySkillInvoked(damage.from, objectName());

            data = QVariant::fromValue(damage);
        }

        return false;
    }
};

class BossModao : public PhaseChangeSkill
{
public:
    BossModao() : PhaseChangeSkill("bossmodao")
    {
        frequency = Compulsory;
    }

    bool onPhaseChange(ServerPlayer *target, Room *room) const
    {
        if (target->getPhase() != Player::Start) return false;

        room->broadcastSkillInvoke(objectName());
        room->sendCompulsoryTriggerLog(target, objectName());

        target->drawCards(2, objectName());
        return false;
    }
};

class BossQushou : public PhaseChangeSkill
{
public:
    BossQushou() : PhaseChangeSkill("bossqushou")
    {
    }

    bool onPhaseChange(ServerPlayer *target, Room *room) const
    {
        if (target->getPhase() != Player::Play) return false;

        SavageAssault *sa = new SavageAssault(Card::NoSuit, 0);
        sa->setSkillName("_" + objectName());
		    sa->deleteLater();
        bool can_invoke = false;
        if (!target->isCardLimited(sa, Card::MethodUse)) {
            foreach (ServerPlayer *p, room->getOtherPlayers(target)) {
                if (!room->isProhibited(target, p, sa)) {
                    can_invoke = true;
                    break;
                }
            }
        }
        if (!can_invoke) {
            return false;
        }
        if (room->askForSkillInvoke(target, objectName())) {
            room->broadcastSkillInvoke(objectName());
            room->useCard(CardUseStruct(sa, target, QList<ServerPlayer *>()));
        }
        return false;
    }
};

class BossMojian : public PhaseChangeSkill
{
public:
    BossMojian() : PhaseChangeSkill("bossmojian")
    {
    }

    bool onPhaseChange(ServerPlayer *target, Room *room) const
    {
        if (target->getPhase() != Player::Play) return false;

        ArcheryAttack *aa = new ArcheryAttack(Card::NoSuit, 0);
        aa->setSkillName("_" + objectName());
        bool can_invoke = false;
        if (!target->isCardLimited(aa, Card::MethodUse)) {
            foreach (ServerPlayer *p, room->getOtherPlayers(target)) {
                if (!room->isProhibited(target, p, aa)) {
                    can_invoke = true;
                    break;
                }
            }
        }
        if (!can_invoke) {
            delete aa;
            return false;
        }
        if (room->askForSkillInvoke(target, objectName())) {
            room->broadcastSkillInvoke(objectName());
            room->useCard(CardUseStruct(aa, target, QList<ServerPlayer *>()));
        } else {
            delete aa;
        }
        return false;
    }
};

class BossDanshu : public TriggerSkill
{
public:
    BossDanshu() : TriggerSkill("bossdanshu")
    {
        events << CardsMoveOneTime;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (player != move.from || player->hasFlag("CurrentPlayer")
            || (!move.from_places.contains(Player::PlaceHand) && !move.from_places.contains(Player::PlaceEquip)))
            return false;
        if (room->askForSkillInvoke(player, objectName(), data)) {
            JudgeStruct judge;
            judge.who = player;
            judge.reason = objectName();
            judge.good = true;
            judge.pattern = ".|red";
            room->judge(judge);

            if (judge.isGood() && player->isAlive() && player->isWounded())
                room->recover(player, RecoverStruct(objectName(), player));
        }
        return false;
    }
};



BossModePackage::BossModePackage()
    : Package("~BossMode")
{
    General *chi = new General(this, "boss_chi", "qun", 5, true, true);
    chi->addSkill(new BossGuimei);
    chi->addSkill(new BossDidong);
    chi->addSkill(new BossShanbeng);

    General *mei = new General(this, "boss_mei", "qun", 5, false, true);
    mei->addSkill("bossguimei");
    mei->addSkill("nosenyuan");
    mei->addSkill(new BossBeiming);

    General *wang = new General(this, "boss_wang", "qun", 5, true, true);
    wang->addSkill("bossguimei");
    wang->addSkill(new BossLuolei);
    wang->addSkill("huilei");

    General *liang = new General(this, "boss_liang", "qun", 5, false, true);
    liang->addSkill("bossguimei");
    liang->addSkill(new BossGuihuo);
    liang->addSkill(new BossMingbao);

    General *niutou = new General(this, "boss_niutou", "qun", 10, true, true);
    niutou->addSkill(new BossBaolian);
    niutou->addSkill("mengjin");
    niutou->addSkill(new BossManjia);
    niutou->addSkill(new BossXiaoshou);

    General *mamian = new General(this, "boss_mamian", "qun", 9, true, true);
    mamian->addSkill(new BossGuiji);
    mamian->addSkill("nosfankui");
    mamian->addSkill(new BossLianyu);
    mamian->addSkill("nosjuece");

    General *heiwuchang = new General(this, "boss_heiwuchang", "qun", 15, true, true);
    heiwuchang->addSkill("bossguiji");
    heiwuchang->addSkill(new BossTaiping);
    heiwuchang->addSkill(new BossSuoming);
    heiwuchang->addSkill(new BossXixing);

    General *baiwuchang = new General(this, "boss_baiwuchang", "qun", 18, true, true);
    baiwuchang->addSkill("bossbaolian");
    baiwuchang->addSkill(new BossQiangzheng);
    baiwuchang->addSkill(new BossZuijiu);
    baiwuchang->addSkill("nosjuece");

    General *luocha = new General(this, "boss_luocha", "qun", 20, false, true);
    luocha->addSkill(new BossModao);
    luocha->addSkill(new BossQushou);
    luocha->addSkill("yizhong");
    luocha->addSkill("kuanggu");

    General *yecha = new General(this, "boss_yecha", "qun", 18, true, true);
    yecha->addSkill("bossmodao");
    yecha->addSkill(new BossMojian);
    yecha->addSkill("bazhen");
    yecha->addSkill(new BossDanshu);
}
ADD_PACKAGE(BossMode)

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
    if (!source->hasSkill("tieji", true))
        skills << "tieji";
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
        room->sendCompulsoryTriggerLog(player, "shenwei", true, true);
		foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
			if (!player->isYourFriend(p))
				n++;
		}
        return n;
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
        if (target->hasSkill(objectName())){
			int n = 0;
			foreach (const Player *p, target->getAliveSiblings()) {
				if (!target->isYourFriend(p))
					n++;
			}
            return n;
		}
        return 0;
    }
};

class Shenji : public TargetModSkill
{
public:
    Shenji() : TargetModSkill("shenji")
    {
        frequency = NotCompulsory;
    }

    int getExtraTargetNum(const Player *from, const Card *) const
    {
        if (from->hasSkill(objectName()))
            return 2;
        return 0;
    }
    int getResidueNum(const Player *from, const Card *, const Player *) const
    {
        if (from->hasSkill(objectName()))
			return 1;
        return 0;
    }
};

class Jingjia : public TriggerSkill
{
public:
    Jingjia() : TriggerSkill("jingjia")
    {
        events << GameStart;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        room->sendCompulsoryTriggerLog(player,this);
		foreach (int id, Sanguosha->getRandomCards()) {
			if(room->getCardOwner(id)) continue;
			const Card *c = Sanguosha->getCard(id);
			if (c->objectName()=="wushuangji"||c->objectName()=="baihuapao"||c->objectName()=="shimandai"||c->objectName()=="zijinguan"){
				const EquipCard *equip = qobject_cast<const EquipCard *>(c->getRealCard());
				if(player->getEquip(equip->location())) continue;
				room->moveCardTo(c,NULL,Player::PlaceTable);
				c->use(room,player,QList<ServerPlayer *>() << player);
			}
		}
        return false;
    }
};

class BossAozhan : public TriggerSkill
{
public:
    BossAozhan() : TriggerSkill("bossaozhan")
    {
        events << DamageForseen << EventPhaseChanging << DrawNCards;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if(event==DamageForseen){
			DamageStruct damage = data.value<DamageStruct>();
			if (damage.damage>1) {
				foreach (const Card *e, player->getEquips()) {
					if (e->isKindOf("Armor")){
						room->sendCompulsoryTriggerLog(player,this);
						return true;
					}
				}
			}
		}else if(event==EventPhaseChanging){
			PhaseChangeStruct change = data.value<PhaseChangeStruct>();
			if (change.to == Player::Judge){
				foreach (const Card *e, player->getEquips()) {
					if (e->isKindOf("Treasure")){
						room->sendCompulsoryTriggerLog(player,this);
						player->skip(Player::Judge);
						return false;
					}
				}
			}
		}else if(event==DrawNCards){
			DrawStruct draw = data.value<DrawStruct>();
            if (draw.reason=="draw_phase"){
				foreach (const Card *e, player->getEquips()) {
					if (e->isKindOf("Horse")){
						room->sendCompulsoryTriggerLog(player,this);
						draw.num += 1;
						data = QVariant::fromValue(draw);
						return false;
					}
				}
			}
		}
        return false;
    }
};

class BossAozhanMod : public TargetModSkill
{
public:
    BossAozhanMod() : TargetModSkill("#bossaozhan-mod")
    {
    }

    int getResidueNum(const Player *from, const Card *, const Player *) const
    {
        if (from->hasSkill("bossaozhan")){
			foreach (const Card *e, from->getEquips()) {
				if (e->isKindOf("Weapon"))
					return 1;
			}
		}
        return 0;
    }
};


class WushuangjiSkill: public WeaponSkill {
public:
    WushuangjiSkill(): WeaponSkill("wushuangji") {
        events << Damage;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const{
        DamageStruct damage = data.value<DamageStruct>();
        if (damage.card&&damage.card->isKindOf("Slash")&&damage.to->isAlive()) {
			CardUseStruct use = room->getUseStruct(damage.card);
			if(use.to.contains(damage.to)&&player->askForSkillInvoke(this,damage.to)){
				room->setEmotion(player, "weapon/"+objectName());
				if(player->canDiscard(damage.to,"he")){
					int id = room->askForCardChosen(player,damage.to,"he",objectName(),false,Card::MethodDiscard,QList<int>(),true);
					if(id>-1){
						room->throwCard(id,objectName(),damage.to,player);
						return false;
					}
				}
				player->drawCards(1,objectName());
			}
		}
		return false;
    }
};

Wushuangji::Wushuangji(Suit suit, int number)
    : Weapon(suit, number, 4)
{
    setObjectName("wushuangji");
}

class BaihuapaoSkill: public ArmorSkill {
public:
    BaihuapaoSkill(): ArmorSkill("baihuapao") {
        events << DamageInflicted;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
	{
        DamageStruct damage = data.value<DamageStruct>();
        if (damage.nature != DamageStruct::Normal) {
			room->setEmotion(player, "armor/"+objectName());
			room->sendCompulsoryTriggerLog(player, this);
			return player->damageRevises(data,-damage.damage);
		}
		return false;
    }
};

Baihuapao::Baihuapao(Suit suit, int number)
    : Armor(suit, number)
{
    setObjectName("baihuapao");
}

class ShimandaiSkill: public ArmorSkill {
public:
    ShimandaiSkill(): ArmorSkill("shimandai")
	{
        events << TargetSpecified;
    }

    bool triggerable(const ServerPlayer *target) const
	{
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const{
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.card->getTypeId()>0&&use.to.size()==1) {
			foreach (ServerPlayer *p, use.to) {
				if(p!=use.from&&p->hasArmorEffect(objectName())&&p->askForSkillInvoke(this,data)){
					room->setEmotion(p, "armor/"+objectName());
					JudgeStruct judge;
					judge.who = p;
					judge.reason = objectName();
					judge.good = true;
					judge.pattern = ".|heart";
					room->judge(judge);
					if (judge.isGood())
						use.nullified_list << p->objectName();
					data.setValue(use);
				}
			}
		}
		return false;
    }
};

Shimandai::Shimandai(Suit suit, int number)
    : Armor(suit, number)
{
    setObjectName("shimandai");
}

class ZijinguanSkill : public TreasureSkill
{
public:
    ZijinguanSkill() : TreasureSkill("zijinguan")
    {
        events << EventPhaseStart;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
		if (player->getPhase()!=Player::Start) return false;
        ServerPlayer *to = room->askForPlayerChosen(player,room->getOtherPlayers(player),objectName(),"zijinguan0:",true,true);
        if (to){
			room->setEmotion(player, "treasure/"+objectName());
			room->damage(DamageStruct(objectName(),player,to));
		}
        return false;
    }
};

Zijinguan::Zijinguan(Suit suit, int number)
    : Treasure(suit, number)
{
    setObjectName("zijinguan");
}

Lianjunshengyan::Lianjunshengyan(Suit suit, int number)
    : GlobalEffect(suit, number)
{
    setObjectName("lianjunshengyan");
}

void Lianjunshengyan::onEffect(CardEffectStruct &effect) const
{
    Room *room = effect.from->getRoom();
    if(effect.from==effect.to){
		CardUseStruct use = room->getUseStruct(this);
		effect.from->drawCards(use.to.length(),objectName());
	}else{
		if(effect.to->getLostHp()>0&&room->askForChoice(effect.to,objectName(),"r+d")=="r"){
			room->recover(effect.to,RecoverStruct(effect.from,this));
		}else
			effect.to->drawCards(1,objectName());
	}
}

HulaoPassPackage::HulaoPassPackage()
    : Package("HulaoPass")
{
    General *shenlvbu1 = new General(this, "shenlvbu1", "god", 8, true, true); // SP 008 (2-1)
    shenlvbu1->addSkill("mashu");
    shenlvbu1->addSkill("wushuang");
    shenlvbu1->addSkill(new Jingjia);
    shenlvbu1->addSkill(new BossAozhan);
    shenlvbu1->addSkill(new BossAozhanMod);
    related_skills.insertMulti("bossaozhan", "#bossaozhan-mod");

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
    shenlvbu3->addRelateSkill("wansha");
    shenlvbu3->addRelateSkill("lieren");
    shenlvbu3->addRelateSkill("qiangxi");
    shenlvbu3->addRelateSkill("xuanfeng");
    shenlvbu3->addRelateSkill("tieji");
	addMetaObject<JiwuCard>();

    QList<Card *> cards;
    cards << new Wushuangji(Card::Diamond, 12)
		<< new Baihuapao(Card::Diamond, 1)
		<< new Shimandai(Card::Spade, 2)
		<< new Shimandai(Card::Club, 2)
		<< new Zijinguan(Card::Club, 1)
		<< new Lianjunshengyan(Card::Heart, 1)
		<< new Lianjunshengyan(Card::Heart, 3)
		<< new Lianjunshengyan(Card::Heart, 4);

    foreach (Card *card, cards)
        card->setParent(this);

    skills << new WushuangjiSkill << new BaihuapaoSkill << new ShimandaiSkill << new ZijinguanSkill;

}

ADD_PACKAGE(HulaoPass)