#include "mobilemougong.h"
//#include "settings.h"
//#include "skill.h"
//#include "standard.h"
//#include "client.h"
#include "clientplayer.h"
#include "engine.h"
#include "maneuvering.h"
//#include "util.h"
//#include "wrapped-card.h"
#include "room.h"
#include "roomthread.h"
//#include "json.h"

MobileMouZhihengCard::MobileMouZhihengCard()
{
    target_fixed = true;
    will_throw = true;
    mute = true;
}

void MobileMouZhihengCard::onUse(Room *room, CardUseStruct &card_use) const
{
    CardUseStruct use = card_use;
    QVariant data = QVariant::fromValue(use);
    RoomThread *thread = room->getThread();

    thread->trigger(PreCardUsed, room, card_use.from, data);
    use = data.value<CardUseStruct>();

    if (card_use.from->hasInnateSkill("mobilemouzhiheng") || !card_use.from->hasSkill("jilve"))
        room->broadcastSkillInvoke("mobilemouzhiheng");
    else
        room->broadcastSkillInvoke("jilve", 4);

    LogMessage log;
    log.from = card_use.from;
    log.type = "#UseCard";
    log.card_str = toString();
    room->sendLog(log);

    bool allhand = true;
    if (card_use.from->isKongcheng())
        allhand = false;
    if (allhand) {
        QList<int> sub = subcards;
        foreach(int id, card_use.from->handCards()) {
            if (!sub.contains(id)) {
                allhand = false;
                break;
            }
        }
    }
    if (allhand)
        room->setCardFlag(this, "mobilemouzhiheng_all_handcard_" + card_use.from->objectName());

    CardMoveReason reason(CardMoveReason::S_REASON_THROW, card_use.from->objectName(), QString(), "mobilemouzhiheng", QString());
    room->moveCardTo(this, card_use.from, NULL, Player::DiscardPile, reason, true);

    thread->trigger(CardUsed, room, card_use.from, data);
    use = data.value<CardUseStruct>();
    thread->trigger(CardFinished, room, card_use.from, data);
}

void MobileMouZhihengCard::use(Room *, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    int x = subcardsLength();
    bool all = hasFlag("mobilemouzhiheng_all_handcard_" + source->objectName());
    if (all)
        x = x + source->getMark("&mobilemouye") + 1;
    source->drawCards(x, "mobilemouzhiheng");
    if (all)
        source->loseMark("&mobilemouye");
}

class MobileMouZhiheng : public ViewAsSkill
{
public:
    MobileMouZhiheng() : ViewAsSkill("mobilemouzhiheng")
    {
    }

    bool viewFilter(const QList<const Card *> &, const Card *to_select) const
    {
        return !Self->isJilei(to_select);
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (cards.isEmpty())
            return NULL;

        MobileMouZhihengCard *zhiheng_card = new MobileMouZhihengCard;
        zhiheng_card->addSubcards(cards);
        return zhiheng_card;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->canDiscard(player, "he") && !player->hasUsed("MobileMouZhihengCard");
    }

    bool isEnabledAtResponse(const Player *, const QString &pattern) const
    {
        return pattern == "@mobilemouzhiheng";
    }
};

class MobileMouTongye : public PhaseChangeSkill
{
public:
    MobileMouTongye() : PhaseChangeSkill("mobilemoutongye")
    {
        frequency = Compulsory;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Finish) return false;
        room->sendCompulsoryTriggerLog(player, this);
        QString choice = room->askForChoice(player, objectName(), "gaibian+bubian");

        LogMessage log;
        log.type = "#FumianFirstChoice";
        log.from = player;
        log.arg = objectName() + ":" + choice;
        room->sendLog(log);

        int equip = 0;
        foreach (ServerPlayer *p, room->getAlivePlayers())
            equip += p->getEquips().length();
        room->setTag("MobileMouTongyeEquipNum", equip);

        int phase = (int)Player::Start;
        room->addPlayerMark(player, "&mobilemoutongye" + choice + "-Self" + QString::number(phase) + "Clear");
        return false;
    }
};

class MobileMouTongyeEquip : public PhaseChangeSkill
{
public:
    MobileMouTongyeEquip() : PhaseChangeSkill("#mobilemoutongye")
    {
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive() && target->getPhase() == Player::Start;
    }

    void sendLog(ServerPlayer *player, bool get) const
    {
        Room *room = player->getRoom();
        LogMessage log;
        log.type = "#ZhenguEffect";
        log.from = player;
        log.arg = "mobilemoutongye";
        room->sendLog(log);
        room->notifySkillInvoked(player, "mobilemoutongye");
        player->peiyin("mobilemoutongye");
        if (get)
            player->gainMark("&mobilemouye");
        else
            player->loseMark("&mobilemouye");
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        int phase = (int)Player::Start;
        int record_equip = room->getTag("MobileMouTongyeEquipNum").toInt();
        int equip = 0;
        foreach (ServerPlayer *p, room->getAlivePlayers())
            equip += p->getEquips().length();

        if (player->getMark("&mobilemoutongyegaibian-Self" + QString::number(phase) + "Clear") > 0) {
            if (record_equip != equip) {
                if (player->getMark("&mobilemouye") < 2)
                    sendLog(player, true);
            } else {
                if (player->getMark("&mobilemouye") > 0)
                    sendLog(player, false);
            }

        }
        if (player->getMark("&mobilemoutongyebubian-Self" + QString::number(phase) + "Clear") > 0) {
            if (record_equip == equip) {
                if (player->getMark("&mobilemouye") < 2)
                    sendLog(player, true);
            } else {
                if (player->getMark("&mobilemouye") > 0)
                    sendLog(player, false);
            }

        }
        return false;
    }
};

/*class MobileMouTongyeEquip : public TriggerSkill
{
public:
    MobileMouTongyeEquip() : TriggerSkill("#mobilemoutongye")
    {
        events << CardsMoveOneTime;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        int phase = (int)Player::Start;
        QString pha = "-Self" + QString::number(phase) + "Clear";
        int zengjia = player->getMark("&mobilemoutongyezengjia" + pha);
        int jianshao = player->getMark("&mobilemoutongyejianshao" + pha);
        if (zengjia <= 0 && jianshao <= 0) return false;

        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (move.from_places.contains(Player::PlaceEquip) || move.to_place == Player::PlaceEquip) {
            int _equip = room->getTag("MobileMouTongyeEquipNum").toInt();
            int equip = 0;
            foreach (ServerPlayer *p, room->getAlivePlayers())
                equip += p->getEquips().length();
            room->setTag("MobileMouTongyeEquipNum", equip);

            int ye = player->getMark("&mobilemouye");

            if (zengjia > 0) {
                if (equip > _equip && ye < 4) {
                    room->sendCompulsoryTriggerLog(player, "mobilemoutongye", true, true);
                    player->gainMark("&mobilemouye", (zengjia + ye < 4) ? zengjia : (4 - ye));
                } else if (equip < _equip && ye > 0) {
                    room->sendCompulsoryTriggerLog(player, "mobilemoutongye", true, true);
                    player->loseMark("&mobilemouye", zengjia);
                }
            }

            if (jianshao > 0) {
                if (equip < _equip && ye < 4) {
                    room->sendCompulsoryTriggerLog(player, "mobilemoutongye", true, true);
                    player->gainMark("&mobilemouye", (jianshao + ye < 4) ? jianshao : (4 - ye));
                } else if (equip > _equip && ye > 0) {
                    room->sendCompulsoryTriggerLog(player, "mobilemoutongye", true, true);
                    player->loseMark("&mobilemouye", jianshao);
                }
            }
        }
        return false;
    }
};*/

class MobileMouJiuyuan : public TriggerSkill
{
public:
    MobileMouJiuyuan() : TriggerSkill("mobilemoujiuyuan$")
    {
        events << CardUsed << PreHpRecover;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == CardUsed) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (player->getKingdom() != "wu" || !use.card->isKindOf("Peach")) return false;
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (p->isDead() || !p->hasLordSkill(this)) continue;
                if (p->isWeidi())
                    room->sendCompulsoryTriggerLog(p, "weidi", true, true);
                else
                    room->sendCompulsoryTriggerLog(p, this);
                p->drawCards(1, objectName());
            }
        } else {
            if (!player->hasLordSkill(this)) return false;
            RecoverStruct rec = data.value<RecoverStruct>();
            if (rec.card && rec.card->isKindOf("Peach") && rec.who && rec.who != player && rec.who->getKingdom() == "wu") {
                QString skill = objectName();
                if (player->isWeidi())
                    skill = "weidi";

                LogMessage log;
                log.type = "#JiuyuanExtraRecover";
                log.from = player;
                log.to << rec.who;
                log.arg = skill;
                room->sendLog(log);
                room->notifySkillInvoked(player, skill);
                room->broadcastSkillInvoke(skill);

                rec.recover++;
                data = QVariant::fromValue(rec);
            }
        }
        return false;
    }
};

MobileMouLeijiCard::MobileMouLeijiCard()
{
}

bool MobileMouLeijiCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && to_select!=Self;
}

void MobileMouLeijiCard::onEffect(CardEffectStruct &effect) const
{
    Room *room = effect.to->getRoom();
	if(!effect.from->hasFlag("CurrentPlayer"))
		room->addPlayerMark(effect.from,"ban_daobing");
	effect.from->loseMark("&mou_daobing",4);
    room->damage(DamageStruct(getSkillName(), effect.from, effect.to, 1,DamageStruct::Thunder));
}

class MobileMouLeiji : public ZeroCardViewAsSkill
{
public:
    MobileMouLeiji() : ZeroCardViewAsSkill("mobilemouleiji")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
		return player->getMark("&mou_daobing")>=4;
    }

    const Card *viewAs() const
    {
        return new MobileMouLeijiCard;
    }
};

class MobileMouGuidao : public TriggerSkill
{
public:
    MobileMouGuidao() : TriggerSkill("mobilemouguidao")
    {
        events << GameStart << Damaged << DamageInflicted << EventPhaseChanging;
    }
    bool triggerable(const ServerPlayer *player) const
    {
        return player && player->isAlive();
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == GameStart) {
            if (player->hasSkill(this)){
				room->sendCompulsoryTriggerLog(player,this);
				player->gainMark("&mou_daobing",2);
			}
        } else if (triggerEvent == Damaged) {
			DamageStruct damage = data.value<DamageStruct>();
            if (damage.nature != DamageStruct::Normal){
				foreach (ServerPlayer *p, room->getAllPlayers()) {
					if(p->hasSkill(this)&&p->getMark("&mou_daobing")<8&&p->getMark("ban_daobing")<1){
						room->sendCompulsoryTriggerLog(p,this);
						p->gainMark("&mou_daobing");
					}
				}
			}
        } else if (triggerEvent == DamageInflicted) {
			DamageStruct damage = data.value<DamageStruct>();
            if (player->getMark("&mou_daobing")>=2&&player->hasSkill(this)&&player->askForSkillInvoke(this,data)){
				player->peiyin(this);
				player->loseMark("&mou_daobing",2);
				if(!player->hasFlag("CurrentPlayer"))
					room->addPlayerMark(player,"ban_daobing");
				return true;
			}
        }else if (triggerEvent == EventPhaseChanging) {
            PhaseChangeStruct change = data.value<PhaseChangeStruct>();
            if (change.from == Player::NotActive)
				room->setPlayerMark(player,"ban_daobing",0);
		}
        return false;
    }
};

class MobileMouHuangtian : public TriggerSkill
{
public:
    MobileMouHuangtian() : TriggerSkill("mobilemouhuangtian$")
    {
        events << EventPhaseStart << Damage;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == EventPhaseStart) {
            if (player->getPhase()==Player::RoundStart&&room->getTag("TurnLengthCount").toInt()==1&&player->hasLordSkill(this)){
				room->sendCompulsoryTriggerLog(player,this);
				player->getDerivativeCard("_taipingyaoshu");
			}
        } else if (triggerEvent == Damage) {
			DamageStruct damage = data.value<DamageStruct>();
            if (player->getKingdom() == "qun"){
				foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
					if(p->hasLordSkill(this)&&p->getMark("&mou_daobing")<8&&p->getMark("ban_daobing_lun")<4){
						room->sendCompulsoryTriggerLog(p,this);
						int n = qMin(2,8-p->getMark("&mou_daobing"));
						p->gainMark("&mou_daobing",n);
						room->addPlayerMark(player,"ban_daobing_lun",n);
					}
				}
			}
        }
        return false;
    }
};

MobileMouZhiPackage::MobileMouZhiPackage()
    : Package("mobilemouzhi")
{
    General *mobilemou_sunquan = new General(this, "mobilemou_sunquan$", "wu", 4);
    mobilemou_sunquan->addSkill(new MobileMouZhiheng);
    mobilemou_sunquan->addSkill(new MobileMouTongye);
    mobilemou_sunquan->addSkill(new MobileMouTongyeEquip);
    mobilemou_sunquan->addSkill(new MobileMouJiuyuan);
    related_skills.insertMulti("mobilemoutongye", "#mobilemoutongye");

    addMetaObject<MobileMouZhihengCard>();

    General *mobilemou_zhangjiao = new General(this, "mobilemou_zhangjiao$", "qun", 3);
    mobilemou_zhangjiao->addSkill(new MobileMouLeiji);
    mobilemou_zhangjiao->addSkill(new MobileMouGuidao);
    mobilemou_zhangjiao->addSkill(new MobileMouHuangtian);

    addMetaObject<MobileMouLeijiCard>();
}

ADD_PACKAGE(MobileMouZhi)


MobileMouDuanliangCard::MobileMouDuanliangCard()
{
}

void MobileMouDuanliangCard::onEffect(CardEffectStruct &effect) const
{
    ServerPlayer *from = effect.from, *to = effect.to;
    Room *room = from->getRoom();

    QString str = "=" + to->objectName();
    QString choice1 = room->askForChoice(from, "mobilemouduanliang", "weicheng" + str + "+leigu" + str, QVariant::fromValue(to));
    if (to->isDead()) return;
    str = "=" + from->objectName();
    QString choice2 = room->askForChoice(to, "mobilemouduanliang", "weicheng2" + str + "+leigu2" + str, QVariant::fromValue(from));

    choice1 = choice1.split("=").first();
    choice2 = choice2.split("=").first();
    if (choice2.startsWith(choice1) || to->isDead() || from->isDead()) return;

    if (choice1 == "weicheng") {
        if (to->containsTrick("supply_shortage")) {
            if (to->isNude()) return;
            int card_id = room->askForCardChosen(from, to, "he", "mobilemouduanliang");
            CardMoveReason reason(CardMoveReason::S_REASON_EXTRACTION, from->objectName());
            room->obtainCard(from, Sanguosha->getCard(card_id),
                reason, room->getCardPlace(card_id) != Player::PlaceHand);
        } else {
            SupplyShortage *su = new SupplyShortage(Card::NoSuit, 0);
            su->setSkillName("_mobilemouduanliang");
            su->deleteLater();
            if (!to->hasJudgeArea() || !from->canUse(su, to, true) || to->containsTrick("supply_shortage")) return;
            su->addSubcard(room->drawCard());
            room->useCard(CardUseStruct(su, from, to), true);
        }
    } else {
        Duel *duel = new Duel(Card::NoSuit, 0);
        duel->deleteLater();
        duel->setSkillName("_mobilemouduanliang");
        if (from->canUse(duel, to, true))
            room->useCard(CardUseStruct(duel, from, to), true);
    }
}

class MobileMouDuanliang : public ZeroCardViewAsSkill
{
public:
    MobileMouDuanliang() : ZeroCardViewAsSkill("mobilemouduanliang")
    {
    }

    const Card *viewAs() const
    {
        return new MobileMouDuanliangCard;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->usedTimes("MobileMouDuanliangCard") < 2;
    }
};

MobileMouShipoCard::MobileMouShipoCard()
{
    mute = true;
    will_throw = false;
    handling_method = Card::MethodNone;
}

void MobileMouShipoCard::onUse(Room *room, CardUseStruct &use) const
{
    ServerPlayer *player = use.from, *to = use.to.first();
    room->setPlayerProperty(player, "mobilemoushipo_card_ids", QString());
    room->giveCard(player, to, this, "mobilemoushipo");
}

class MobileMouShipoVS : public ViewAsSkill
{
public:
    MobileMouShipoVS() : ViewAsSkill("mobilemoushipo")
    {
        response_pattern = "@@mobilemoushipo";
    }

    bool viewFilter(const QList<const Card *> &, const Card *to_select) const
    {
        QStringList l = Self->property("mobilemoushipo_card_ids").toString().split("+");
        QList<int> li = ListS2I(l);
        return li.contains(to_select->getId());
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (cards.isEmpty()) return NULL;
        MobileMouShipoCard *c = new MobileMouShipoCard;
        c->addSubcards(cards);
        return c;
    }
};

class MobileMouShipo : public PhaseChangeSkill
{
public:
    MobileMouShipo() : PhaseChangeSkill("mobilemoushipo")
    {
        view_as_skill = new MobileMouShipoVS;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Finish) return false;

        QStringList choices;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->getHp() < player->getHp() && !choices.contains("hp"))
                choices << "hp";
            if (p->containsTrick("supply_shortage") && !choices.contains("judge"))
                choices << "judge";
            if (choices.length() == 2)
                break;
        }
        if (choices.isEmpty()) return false;
        choices << "cancel";

        QString choice = room->askForChoice(player, objectName(), choices.join("+"));
        if (choice == "cancel") return false;

        LogMessage log;
        log.type = "#MobileMouShipoInvoke";
        log.from = player;
        log.arg = objectName();

        QList<ServerPlayer *> choose;
        if (choice == "hp") {
            QList<ServerPlayer *> targets;
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (p->getHp() < player->getHp())
                    targets << p;
            }
            if (targets.isEmpty()) return false;
            ServerPlayer *t = room->askForPlayerChosen(player, targets, objectName(), "@mobilemoushipo-target");
            choose << t;
        } else {
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (p->containsTrick("supply_shortage"))
                    choose << p;
            }
            if (choose.isEmpty()) return false;
        }

        foreach (ServerPlayer *p, choose)
            room->doAnimate(1, player->objectName(), p->objectName());

        log.to = choose;
        room->sendLog(log);
        room->notifySkillInvoked(player, objectName());
        room->broadcastSkillInvoke(this);

        QList<int> cards;
        foreach (ServerPlayer *p, choose) {
            if (p->isDead()) continue;
            if (player->isDead()) {
                room->damage(DamageStruct(objectName(), NULL, p));
                continue;
            }
            const Card *c = room->askForExchange(p, objectName(), 1, 1, false, "@mobilemoushipo-give:" + player->objectName(), true);
            if (c) {
                cards << c->getSubcards();
                room->giveCard(p, player, c, "mobilemoushipo");
            } else
                room->damage(DamageStruct(objectName(), NULL, p));
        }

        if (player->isDead()) return false;

        QList<int> ids;
        foreach (int id, cards) {
            if (!player->hasCard(id)) continue;
            ids << id;
        }
        if (ids.isEmpty()) return false;

        room->setPlayerProperty(player, "mobilemoushipo_card_ids", ListI2S(ids).join("+"));
        room->askForUseCard(player, "@@mobilemoushipo", "@mobilemoushipo", -1, Card::MethodNone);
        room->setPlayerProperty(player, "mobilemoushipo_card_ids", QString());
        return false;
    }
};

class MobileMouTieqi : public TriggerSkill
{
public:
    MobileMouTieqi() : TriggerSkill("mobilemoutieqi")
    {
        events << TargetSpecifying;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("Slash")) return false;
        QList<ServerPlayer *> tos;
        foreach (ServerPlayer *p, use.to) {
            if (!player->isAlive()) break;
            if (p->isDead()) continue;
            if (player->askForSkillInvoke(this, p)) {
                room->broadcastSkillInvoke(objectName());
                if (!tos.contains(p)) {
                    p->addMark("mobilemoutieqi");
                    room->addPlayerMark(p, "@skill_invalidity");
                    tos << p;

                    foreach(ServerPlayer *pl, room->getAllPlayers())
                        room->filterCards(pl, pl->getCards("he"), true);
                    JsonArray args;
                    args << QSanProtocol::S_GAME_EVENT_UPDATE_SKILL;
                    room->doBroadcastNotify(QSanProtocol::S_COMMAND_LOG_EVENT, args);
                }

                LogMessage log;
                log.type = "#NoJink";
                log.from = p;
                room->sendLog(log);

                use.no_respond_list << p->objectName();
                data = QVariant::fromValue(use);

                if (player->isDead() || p->isDead()) continue;

                QString str = "=" + p->objectName();
                QString choice1 = room->askForChoice(player, objectName(), "zhiqu" + str + "+raozhen" + str, QVariant::fromValue(p));
                if (p->isDead()) continue;
                str = "=" + player->objectName();
                QString choice2 = room->askForChoice(p, objectName(), "zhiqu2" + str + "+raozhen2" + str, QVariant::fromValue(player));

                choice1 = choice1.split("=").first();
                choice2 = choice2.split("=").first();
                if (choice2.startsWith(choice1) || p->isDead() || player->isDead()) continue;

                if (choice1 == "zhiqu") {
                    if (p->isNude()) continue;
                    int id = room->askForCardChosen(player, p, "he", objectName());
                    CardMoveReason reason(CardMoveReason::S_REASON_EXTRACTION, player->objectName());
                    room->obtainCard(player, Sanguosha->getCard(id), reason, room->getCardPlace(id) != Player::PlaceHand);
                } else
                    player->drawCards(2, objectName());
            }
        }
        return false;
    }
};

class MobileMouTieqiClear : public TriggerSkill
{
public:
    MobileMouTieqiClear() : TriggerSkill("#mobilemoutieqi")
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
            if (player->getMark("mobilemoutieqi") == 0) continue;
            room->removePlayerMark(player, "@skill_invalidity", player->getMark("mobilemoutieqi"));
            player->setMark("mobilemoutieqi", 0);

            foreach(ServerPlayer *p, room->getAllPlayers())
                room->filterCards(p, p->getCards("he"), false);
            JsonArray args;
            args << QSanProtocol::S_GAME_EVENT_UPDATE_SKILL;
            room->doBroadcastNotify(QSanProtocol::S_COMMAND_LOG_EVENT, args);
        }
        return false;
    }
};

MobileMouXingshangCard::MobileMouXingshangCard()
{
}

bool MobileMouXingshangCard::targetFilter(const QList<const Player *> &targets, const Player *, const Player *) const
{
    return targets.isEmpty();
}

void MobileMouXingshangCard::onEffect(CardEffectStruct &effect) const
{
    Room *room = effect.to->getRoom();
	QString choice;
	int n = 0;
	//QList<ServerPlayer *>dps;
	QStringList choices;
	foreach (ServerPlayer *p, room->getPlayers()) {
		if(p->isDead()){
			n++;
			if(!p->property("ZhuisiPlayer").toBool())
				choices << "ZhuisiPlayer="+p->objectName();
				//dps << p;
		}
	}
	n = qMax(2,qMin(5,n));
	if(effect.from->getMark("&mobilemouxingshang_song")>1){
		choice = "2mobilemouxingshang="+QString::number(n);
	}
	if(effect.from->getMark("&mobilemouxingshang_song")>4&&effect.from==effect.to&&effect.from->hasSkill("mobilemouxingshang",true)){
		choice += "+5mobilemouxingshang";
	}
    choice = room->askForChoice(effect.from,"mobilemouxingshang",choice,QVariant::fromValue(effect.to));
	if(choice=="5mobilemouxingshang"){
		effect.from->loseMark("&mobilemouxingshang_song",5);
		if(effect.to->getMaxHp()<=9){
			room->recover(effect.to,RecoverStruct("mobilemouxingshang",effect.from));
			room->gainMaxHp(effect.to,1,"mobilemouxingshang");
			QList<int>ids;
			for (int i = 0; i < 4; i++) {
				if(!effect.to->hasEquipArea(i))
					ids << i;
			}
			if(ids.length()>0){
				qShuffle(ids);
				effect.to->obtainEquipArea(ids.first());
			}
		}
		//ServerPlayer *t = room->askForPlayerChosen(effect.to,dps,"mobilemouxingshang","mobilemouxingshang0");
		if(choices.length()>0){
			choice = room->askForChoice(effect.from,"mobilemouxingshangZhuisi",choices.join("+"));
			ServerPlayer *t = room->findChild<ServerPlayer *>(choice.split("=").last());
			QStringList sks;
			foreach (const Skill *s, t->getGeneral()->getVisibleSkillList()) {
				sks << s->objectName();
			}
			if(t->getGeneral2()){
				foreach (const Skill *s, t->getGeneral2()->getVisibleSkillList()) {
					sks << s->objectName();
				}
			}
			sks << "-mobilemouxingshang";
			sks << "-mobilemoufangzhu";
			sks << "-mobilemousongwei";
			room->handleAcquireDetachSkills(effect.to,sks);
			room->setPlayerProperty(t,"ZhuisiPlayer",true);
		}
	}else{
		effect.from->loseMark("&mobilemouxingshang_song",2);
		effect.to->drawCards(n,"mobilemouxingshang");
		if(!effect.to->faceUp())
			effect.to->turnOver();
		if(effect.to->isChained())
			room->setPlayerChained(effect.to);
	}
}

class MobileMouXingshangvs : public ZeroCardViewAsSkill
{
public:
    MobileMouXingshangvs() : ZeroCardViewAsSkill("mobilemouxingshang")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
		return player->usedTimes("MobileMouXingshangCard")<2
			&&player->getMark("&mobilemouxingshang_song")>1;
    }

    const Card *viewAs() const
    {
        return new MobileMouXingshangCard;
    }
};

class MobileMouXingshang : public TriggerSkill
{
public:
    MobileMouXingshang() : TriggerSkill("mobilemouxingshang")
    {
        events << Damaged << Death;
		view_as_skill = new MobileMouXingshangvs;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target&&target->isAlive();
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (triggerEvent == Damaged) {
			foreach (ServerPlayer *p, room->getAllPlayers()) {
				if (p->getMark("mobilemouxingshangUse-Clear")>0||!p->hasSkill(this)||p->getMark("&mobilemouxingshang_song")>8) continue;
				p->addMark("mobilemouxingshangUse-Clear");
				room->sendCompulsoryTriggerLog(p, objectName());
				p->gainMark("&mobilemouxingshang_song", qMin(2,9-p->getMark("&mobilemouxingshang_song")));
			}
        } else if (triggerEvent == Death) {
            if (!player->hasSkill(this)||player->getMark("&mobilemouxingshang_song")>8)
                return false;
			room->sendCompulsoryTriggerLog(player, objectName());
			player->gainMark("&mobilemouxingshang_song", qMin(2,9-player->getMark("&mobilemouxingshang_song")));
        }
        return false;
    }
};

MobileMouFangzhuCard::MobileMouFangzhuCard()
{
}

bool MobileMouFangzhuCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && to_select!=Self;
}

void MobileMouFangzhuCard::onEffect(CardEffectStruct &effect) const
{
    Room *room = effect.to->getRoom();
	QStringList choices;
	for (int i = 1; i <= qMin(3,effect.from->getMark("&mobilemouxingshang_song")); i++) {
		choices << QString::number(i);
	}
    QString choice = room->askForChoice(effect.from,"mobilemoufangzhu",choices.join("+"),QVariant::fromValue(effect.to));
	effect.from->loseMark("&mobilemouxingshang_song",choice.toInt());
	if(choice=="1"){
		room->setPlayerMark(effect.to,"&mobilemoufangzhu+1-SelfClear",1);
	}
	if(choice=="2"){
		room->setPlayerMark(effect.to,"&mobilemoufangzhu+2-SelfClear",1);
	}
	if(choice=="3"){
		room->setPlayerMark(effect.to,"&mobilemoufangzhu+3-SelfClear",1);
		effect.to->turnOver();
	}
}

class MobileMouFangzhuvs : public ZeroCardViewAsSkill
{
public:
    MobileMouFangzhuvs() : ZeroCardViewAsSkill("mobilemoufangzhu")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
		return player->usedTimes("MobileMouFangzhuCard")<1
		&&player->hasSkill("mobilemouxingshang",true)
		&&player->getMark("&mobilemouxingshang_song")>0;
    }

    const Card *viewAs() const
    {
        return new MobileMouFangzhuCard;
    }
};

class MobileMouFangzhu : public TriggerSkill
{
public:
    MobileMouFangzhu() : TriggerSkill("mobilemoufangzhu")
    {
        events << CardUsed;
		view_as_skill = new MobileMouFangzhuvs;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target&&target->isAlive();
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == CardUsed) {
            CardUseStruct use = data.value<CardUseStruct>();
			if(use.card->getTypeId()>0){
				foreach (ServerPlayer *p, room->getAlivePlayers()) {
					if (p->getMark("&mobilemoufangzhu+2-SelfClear")<1||p==player) continue;
					use.no_respond_list << p->objectName();
					data.setValue(use);
				}
			}
        }
        return false;
    }
};

MobileMouSongweiCard::MobileMouSongweiCard()
{
}

bool MobileMouSongweiCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && to_select!=Self&&to_select->getKingdom()=="wei";
}

void MobileMouSongweiCard::onEffect(CardEffectStruct &effect) const
{
    Room *room = effect.to->getRoom();
	room->addPlayerMark(effect.from,"mobilemousongweiUse");
	QStringList sks;
	foreach (const Skill *s, effect.to->getVisibleSkillList()) {
		if(!s->isAttachedLordSkill())
			sks << "-"+s->objectName();
	}
	room->handleAcquireDetachSkills(effect.to,sks);
}

class MobileMouSongweivs : public ZeroCardViewAsSkill
{
public:
    MobileMouSongweivs() : ZeroCardViewAsSkill("mobilemousongwei")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
		return player->getMark("mobilemousongweiUse")<1&&player->hasLordSkill("mobilemousongwei");
    }

    const Card *viewAs() const
    {
        return new MobileMouSongweiCard;
    }
};

class MobileMouSongwei : public TriggerSkill
{
public:
    MobileMouSongwei() : TriggerSkill("mobilemousongwei$")
    {
        events << EventPhaseStart;
		view_as_skill = new MobileMouSongweivs;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target&&target->hasLordSkill(this);
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (triggerEvent == EventPhaseStart) {
			if(player->getPhase()==Player::Play&&player->hasSkill("mobilemouxingshang",true)&&player->getMark("&mobilemouxingshang_song")<9){
				int n = 0;
				foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
					if (p->getKingdom()=="wei") n += 2;
				}
				if(n>0){
					room->sendCompulsoryTriggerLog(player,this);
					player->gainMark("&mobilemouxingshang_song",qMin(n,9-player->getMark("&mobilemouxingshang_song")));
				}
			}
        }
        return false;
    }
};


MobileMouShiPackage::MobileMouShiPackage()
    : Package("mobilemoushi")
{
    General *mobilemou_xuhuang = new General(this, "mobilemou_xuhuang", "wei", 4);
    mobilemou_xuhuang->addSkill(new MobileMouDuanliang);
    mobilemou_xuhuang->addSkill(new MobileMouShipo);

    General *mobilemou_machao = new General(this, "mobilemou_machao", "shu", 4);
    mobilemou_machao->addSkill(new MobileMouTieqi);
    mobilemou_machao->addSkill(new MobileMouTieqiClear);
    mobilemou_machao->addSkill("mashu");
    related_skills.insertMulti("mobilemoutieqi", "#mobilemoutieqi");

    addMetaObject<MobileMouDuanliangCard>();
    addMetaObject<MobileMouShipoCard>();
	
    General *mobilemou_caopi = new General(this, "mobilemou_caopi$", "wei", 3);
    mobilemou_caopi->addSkill(new MobileMouXingshang);
    mobilemou_caopi->addSkill(new MobileMouFangzhu);
    mobilemou_caopi->addSkill(new MobileMouSongwei);
    addMetaObject<MobileMouXingshangCard>();
    addMetaObject<MobileMouFangzhuCard>();
    addMetaObject<MobileMouSongweiCard>();
}

ADD_PACKAGE(MobileMouShi)


class MobileMouLiegong : public TriggerSkill
{
public:
    MobileMouLiegong() : TriggerSkill("mobilemouliegong")
    {
        events << TargetSpecified << CardUsed << TargetConfirmed;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == TargetSpecified) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card->isKindOf("Slash") || use.to.length() != 1) return false;
            ServerPlayer *to = use.to.first();
            if (!player->askForSkillInvoke(this, to)) return false;
            player->peiyin(this);

            room->setCardFlag(use.card, "mobilemouliegongUsed");
            room->setCardFlag(use.card, "mobilemouliegongUsed_" + player->objectName());

            QStringList records = player->tag["MobileMouLiegongRecords"].toStringList();

            int attack = records.length() - 1;
            if (attack <= 0) return false;

            QList<int> shows = room->showDrawPile(player, attack, objectName(), false);
            room->getThread()->delay(1000);
            int damage = 0;
            foreach (int id, shows) {
                if (records.contains(Sanguosha->getCard(id)->getSuitString()))
                    damage++;
            }
            if (damage > 0)
                room->setCardFlag(use.card, "mobilemouliegongAddDamage_" + QString::number(damage));
            room->setPlayerProperty(to, "MobileMouLiegongTargetRecords", records.join(","));
        } else {
            const Card *card = NULL;
            if (event == CardUsed) {
                CardUseStruct use = data.value<CardUseStruct>();
                card = use.card;
            } else if (event == TargetConfirmed) {
                CardUseStruct use = data.value<CardUseStruct>();
                if (use.from == player || !use.to.contains(player)) return false;
                card = use.card;
            }
            if (!card || card->isKindOf("SkillCard") || !card->hasSuit()) return false;
			
			QStringList records = player->tag["MobileMouLiegongRecords"].toStringList();
			QString suit = card->getSuitString();
            if (records.contains(suit)) return false;
			records << suit;
			player->tag["MobileMouLiegongRecords"] = records;
            foreach (QString mark, player->getMarkNames()) {
                if (mark.startsWith("&mobilemouliegong+"))
					room->setPlayerMark(player, mark, 0);
            }
			suit = "&mobilemouliegong";
            foreach (QString s, records)
                suit = suit + "+" + s + "_char";
            room->setPlayerMark(player, suit, 1);
        }
        return false;
    }
};

class MobileMouLiegongEffect : public TriggerSkill
{
public:
    MobileMouLiegongEffect() : TriggerSkill("#mobilemouliegong")
    {
        events << ConfirmDamage << CardFinished << CardOffset << CardOnEffect << EventLoseSkill; // << JinkEffect;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    int getPriority(TriggerEvent event) const
    {
        if (event == CardOffset || event == CardOnEffect || event == CardFinished)
            return 5;
        return TriggerSkill::getPriority(event);
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventLoseSkill) {
            if (data.toString() != "mobilemouliegong") return false;
            foreach (QString mark, player->getMarkNames()) {
                if (mark.startsWith("&mobilemouliegong+"))
					room->setPlayerMark(player, mark, 0);
            }
        } else if (event == CardOnEffect || event == CardOffset) {
            CardEffectStruct effect = data.value<CardEffectStruct>();
            if (!effect.card->hasFlag("mobilemouliegongUsed")) return false;
            room->setPlayerProperty(effect.to, "MobileMouLiegongTargetRecords", QString());
        } else if (event == CardFinished) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card->hasFlag("mobilemouliegongUsed")) return false;
            foreach (QString flag, use.card->getFlags()) {
                if (flag.startsWith("mobilemouliegongUsed_")){
					QStringList flags = flag.split("_");
					ServerPlayer *from = room->findPlayerByObjectName(flags.last(), true);
					if (from){
						from->tag["MobileMouLiegongRecords"] = QStringList();
						foreach (QString mark, from->getMarkNames()) {
							if (mark.startsWith("&mobilemouliegong+"))
								room->setPlayerMark(from, mark, 0);
						}
					}
				}
            }
        } else if (event == ConfirmDamage) {
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.card || !damage.card->hasFlag("mobilemouliegongUsed") || !damage.to || damage.to->isDead()) return false;
            int d = 0;
            foreach (QString flag, damage.card->getFlags()) {
                if (!flag.startsWith("mobilemouliegongAddDamage_")) continue;
                QStringList flags = flag.split("_");
                d = flags.last().toInt();
                if (d > 0) break;
            }
            if (d <= 0) return false;

            LogMessage log;
            log.type = "#YHHankaiDamage";
            log.from = player;
            log.to << damage.to;
            log.arg = "mobilemouliegong";
            log.arg2 = QString::number(damage.damage);
            log.arg3 = QString::number(damage.damage += d);
            room->sendLog(log);

            data = QVariant::fromValue(damage);
        }
        return false;
    }
};

class MobileMouLiegongLimit : public CardLimitSkill
{
public:
    MobileMouLiegongLimit() : CardLimitSkill("#mobilemouliegong-limit")
    {
        frequency = NotFrequent;
    }

    QString limitList(const Player *) const
    {
        return "use";
    }

    QString limitPattern(const Player *target) const
    {
        QString record = target->property("MobileMouLiegongTargetRecords").toString();
        if (!record.isEmpty()) return "Jink|" + record;
		QStringList records;
		if(target->getMark("&mobilemoufangzhu+1-SelfClear")>0)
			records << "^BasicCard";
		if(target->getMark("&mobilemoufangzhu+2-SelfClear")>0)
			records << "^TrickCard";
		if(target->getMark("&mobilemoufangzhu+3-SelfClear")>0)
			records << "^EquipCard";
		if(records.length()>0)
			return records.join(",")+"|.|.|hand";
        return QString();
    }
};

MobileMouKejiCard::MobileMouKejiCard()
{
    target_fixed = true;
}

void MobileMouKejiCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    room->addPlayerMark(source, "mobilemoukeji-PlayClear", subcardsLength() + 1);
    if (subcards.isEmpty()) {
        room->loseHp(HpLostStruct(source, 1, "mobilemoukeji", source));
        if (source->isAlive())
            source->gainHujia(2, 5);
    } else
        source->gainHujia(1, 5);
}

class MobileMouKeji : public ViewAsSkill
{
public:
    MobileMouKeji() : ViewAsSkill("mobilemoukeji")
    {
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        return selected.isEmpty() && !Self->isJilei(to_select);
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        int mark = Self->getMark("mobilemoukeji-PlayClear");
        if (mark <= 0 && !cards.isEmpty() && cards.length() != 1) return NULL;
        if (mark == 1 && cards.length() != 1) return NULL;
        if (mark >= 2 && !cards.isEmpty()) return NULL;
        MobileMouKejiCard *c = new MobileMouKejiCard;
        if (!cards.isEmpty())
            c->addSubcards(cards);
        return c;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        if (player->getMark("mobilemoudujiang") > 0)
            return !player->hasUsed("MobileMouKejiCard");
        return player->getMark("mobilemoukeji-PlayClear") < 3;
    }
};

class MobileMouKejiMax : public MaxCardsSkill
{
public:
    MobileMouKejiMax() : MaxCardsSkill("#mobilemoukeji-max")
    {
        frequency = NotFrequent;
    }

    int getExtra(const Player *target) const
    {
        if (target->hasSkill("mobilemoukeji"))
            return qMax(target->getHujia(), 0);
        return 0;
    }
};

class MobileMouKejiLimit : public CardLimitSkill
{
public:
    MobileMouKejiLimit() : CardLimitSkill("#mobilemoukeji-limit")
    {
        frequency = NotFrequent;
    }

    QString limitList(const Player *) const
    {
        return "use";
    }

    QString limitPattern(const Player *target) const
    {
        if (!target->hasFlag("Global_Dying") && target->hasSkill("mobilemoukeji"))
            return "Peach";
        return QString();
    }
};

class MobileMouDujiang : public PhaseChangeSkill
{
public:
    MobileMouDujiang() : PhaseChangeSkill("mobilemoudujiang")
    {
        frequency = Wake;
        waked_skills = "mobilemouduojing";
    }

    bool triggerable(const ServerPlayer *player) const
    {
        return player && player->isAlive()&&player->getPhase() == Player::Start
		&& player->getMark(objectName())<1 && player->hasSkill(this);
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getHujia() >= 3) {
            LogMessage log;
            log.type = "#MobileMouDujiang";
            log.from = player;
            log.arg = QString::number(player->getHujia());
            log.arg2 = objectName();
            room->sendLog(log);
        }else if(!player->canWake(objectName()))
			return false;
        player->peiyin(this);
        room->notifySkillInvoked(player, objectName());
        room->doSuperLightbox(player, objectName());

        room->setPlayerMark(player, "mobilemoudujiang", 1);
        if (room->changeMaxHpForAwakenSkill(player, 0, objectName()))
            room->acquireSkill(player, "mobilemouduojing");
        return false;
    }
};

class MobileMouDuojiang : public TriggerSkill
{
public:
    MobileMouDuojiang() : TriggerSkill("mobilemouduojing")
    {
        events << TargetSpecifying;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("Slash")) return false;
        foreach (ServerPlayer *p, use.to) {
            if (player->isDead() || player->getHujia() <= 0) return false;
            if (p == player || p->isDead()) continue;
            if (!player->askForSkillInvoke(this, p)) continue;
            player->peiyin(this);
            player->loseHujia(1);
            if (p->isAlive())
                p->addQinggangTag(use.card);
            if (player->isAlive() && p->isAlive() && !p->isKongcheng()) {
                int card_id = room->askForCardChosen(player, p, "h", "mobilemouduojing");
                CardMoveReason reason(CardMoveReason::S_REASON_EXTRACTION, player->objectName());
                room->obtainCard(player, Sanguosha->getCard(card_id),
                    reason, room->getCardPlace(card_id) != Player::PlaceHand);
            }
            if (player->isAlive())
                room->addSlashCishu(player, 1);
        }
        return false;
    }
};

class MobileMouXiayuanRecord : public TriggerSkill
{
public:
    MobileMouXiayuanRecord() : TriggerSkill("#mobilemouxiayuan")
    {
        events << DamageDone;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    int getPriority(TriggerEvent triggerEvent) const
    {
        return TriggerSkill::getPriority(triggerEvent) - 1;
    }

    bool trigger(TriggerEvent, Room *, ServerPlayer *player, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        int d = damage.damage, hujia = player->getHujia();
        if (hujia > d || d <= 0 || hujia <= 0) return false;
        QStringList tips = damage.tips;
        foreach (QString tip, tips) {
            if (!tip.startsWith("MobileMouDuojiangDamage_")) continue;
            tips.removeOne(tip);
        }
        tips << "MobileMouDuojiangDamage_" + QString::number(hujia);
        damage.tips = tips;
        data = QVariant::fromValue(damage);
        return false;
    }
};

class MobileMouXiayuan : public MasochismSkill
{
public:
    MobileMouXiayuan() : MasochismSkill("mobilemouxiayuan")
    {
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    void onDamaged(ServerPlayer *player, const DamageStruct &damage) const
    {
        Room *room = player->getRoom();
        int d = 0;
        foreach (QString tip, damage.tips) {
            if (!tip.startsWith("MobileMouDuojiangDamage_")) continue;
            QStringList tips = tip.split("_");
            if (tips.length() != 2) continue;
            d = tips.last().toInt();
            if (d > 0) break;
        }
        if (d <= 0) return;

        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (player->isDead()) return;
            if (p->isDead() || !p->hasSkill(this) || p->getMark("mobilemouxiayuan_lun") > 0
                    || !p->canDiscard(p, "he") || p->getCardCount() < 2) continue;
            if (!room->askForDiscard(p, objectName(), 2, 2, true, false, "@mobilemouxiayuan:" + player->objectName() + "::" + QString::number(d),
                                     ".|.|.|hand", objectName())) continue;
            room->addPlayerMark(p, "mobilemouxiayuan_lun");
            if (player->isAlive())
                player->gainHujia(d, 5);
        }
    }
};

class MobileMouJieyue : public PhaseChangeSkill
{
public:
    MobileMouJieyue() : PhaseChangeSkill("mobilemoujieyue")
    {
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Finish) return false;
        ServerPlayer *t = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@mobilemoujieyue-invoke", true, true);
        if (!t) return false;
        room->broadcastSkillInvoke(this);
        t->gainHujia(1, 5);
        t->drawCards(2, objectName());
        if (t->isAlive() && !t->isNude() && player->isAlive()) {
            const Card *ex = room->askForExchange(t, objectName(), 2, 2, true, "@mobilemoujieyue-give:" + player->objectName());
            room->giveCard(t, player, ex, objectName());
        }
        return false;
    }
};

MobileMouYuPackage::MobileMouYuPackage()
    : Package("mobilemouyu")
{
    General *mobilemou_huangzhong = new General(this, "mobilemou_huangzhong", "shu", 4);
    mobilemou_huangzhong->addSkill(new MobileMouLiegong);
    mobilemou_huangzhong->addSkill(new MobileMouLiegongEffect);
    mobilemou_huangzhong->addSkill(new MobileMouLiegongLimit);
    mobilemou_huangzhong->addSkill("#tenyearliegongmod");
    related_skills.insertMulti("mobilemouliegong", "#mobilemouliegong");
    related_skills.insertMulti("mobilemouliegong", "#mobilemouliegong-limit");
    related_skills.insertMulti("mobilemouliegong", "#tenyearliegongmod");

    General *mobilemou_lvmeng = new General(this, "mobilemou_lvmeng", "wu", 4);
    mobilemou_lvmeng->addSkill(new MobileMouKeji);
    mobilemou_lvmeng->addSkill(new MobileMouKejiMax);
    mobilemou_lvmeng->addSkill(new MobileMouKejiLimit);
    mobilemou_lvmeng->addSkill(new MobileMouDujiang);
    mobilemou_lvmeng->addRelateSkill("mobilemouduojing");
    related_skills.insertMulti("mobilemoukeji", "#mobilemoukeji-max");
    related_skills.insertMulti("mobilemoukeji", "#mobilemoukeji-limit");

    General *mobilemou_yujin = new General(this, "mobilemou_yujin", "wei", 4);
    mobilemou_yujin->addSkill(new MobileMouXiayuan);
    mobilemou_yujin->addSkill(new MobileMouXiayuanRecord);
    mobilemou_yujin->addSkill(new MobileMouJieyue);
    related_skills.insertMulti("mobilemouxiayuan", "#mobilemouxiayuan");

    addMetaObject<MobileMouKejiCard>();

    skills << new MobileMouDuojiang;
}

ADD_PACKAGE(MobileMouYu)


MobileMouYangweiCard::MobileMouYangweiCard()
{
    target_fixed = true;
}

void MobileMouYangweiCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    source->drawCards(2, "mobilemouyangwei");
    room->addPlayerMark(source, "mobilemouyangwei-PlayClear");
    room->setPlayerMark(source, "mobilemouyangweiUsed", 2);
}

class MobileMouYangweiVS : public ZeroCardViewAsSkill
{
public:
    MobileMouYangweiVS() : ZeroCardViewAsSkill("mobilemouyangwei")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("MobileMouYangweiCard") && player->getMark("mobilemouyangweiUsed") <= 0;
    }

    const Card *viewAs() const
    {
        return new MobileMouYangweiCard;
    }
};

class MobileMouYangwei : public PhaseChangeSkill
{
public:
    MobileMouYangwei() : PhaseChangeSkill("mobilemouyangwei")
    {
        view_as_skill = new MobileMouYangweiVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->getMark("mobilemouyangweiUsed") > 0 && target->getPhase() == Player::Finish;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Finish) return false;
        room->removePlayerMark(player, "mobilemouyangweiUsed");
        return false;
    }
};

class MobileMouYangweiEffect : public TriggerSkill
{
public:
    MobileMouYangweiEffect() : TriggerSkill("#mobilemouyangwei")
    {
        events << CardUsed;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->getMark("mobilemouyangwei-PlayClear") > 0 && target->getPhase() == Player::Play;
    }

    bool trigger(TriggerEvent, Room *, ServerPlayer *, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("Slash")) return false;
        foreach (ServerPlayer *p, use.to)
            p->addQinggangTag(use.card);
        return false;
    }
};

class MobileMouYangweiTargetMod : public TargetModSkill
{
public:
    MobileMouYangweiTargetMod() : TargetModSkill("#mobilemouyangwei-target")
    {
        frequency = NotFrequent;
    }

    int getResidueNum(const Player *from, const Card *, const Player *) const
    {
        if (from->getPhase() == Player::Play)
            return from->getMark("mobilemouyangwei-PlayClear");
        return 0;
    }

    int getDistanceLimit(const Player *from, const Card *, const Player *) const
    {
        if (from->getPhase() == Player::Play && from->getMark("mobilemouyangwei-PlayClear") > 0)
            return 1000;
        return 0;
    }
};

MobileMouNengPackage::MobileMouNengPackage()
    : Package("mobilemouneng")
{
    General *mobilemou_huaxiong = new General(this, "mobilemou_huaxiong", "qun", 4);
    mobilemou_huaxiong->setStartHp(2);
    mobilemou_huaxiong->setStartHujia(1);
    mobilemou_huaxiong->addSkill("tenyearyaowu");
    mobilemou_huaxiong->addSkill(new MobileMouYangwei);
    mobilemou_huaxiong->addSkill(new MobileMouYangweiEffect);
    mobilemou_huaxiong->addSkill(new MobileMouYangweiTargetMod);
    related_skills.insertMulti("mobilemouyangwei", "#mobilemouyangwei");
    related_skills.insertMulti("mobilemouyangwei", "#mobilemouyangwei-target");

    addMetaObject<MobileMouYangweiCard>();
}

ADD_PACKAGE(MobileMouNeng)




MobileMouGangLieCard::MobileMouGangLieCard()
{
}

bool MobileMouGangLieCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && to_select->getMark("MobileMouGangLieDamage"+Self->objectName())>0
		&& to_select->getMark("MobileMouGangLieDamaged"+Self->objectName()) <= 0;
}

void MobileMouGangLieCard::onEffect(CardEffectStruct &effect) const
{
    Room *room = effect.to->getRoom();
    room->addPlayerMark(effect.to, "MobileMouGangLieDamaged"+effect.from->objectName());

    room->damage(DamageStruct("mobilemouganglie", effect.from, effect.to, 2));
}

class MobileMouGangLieVS : public ZeroCardViewAsSkill
{
public:
    MobileMouGangLieVS() : ZeroCardViewAsSkill("mobilemouganglie")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        foreach (const Player *p, player->getAliveSiblings()) {
			if(p->getMark("MobileMouGangLieDamaged"+player->objectName())<1&&p->getMark("MobileMouGangLieDamage"+player->objectName())>0)
				return true;
		}
		return false;
    }

    const Card *viewAs() const
    {
        return new MobileMouGangLieCard;
    }
};

class MobileMouGangLie : public TriggerSkill
{
public:
    MobileMouGangLie() : TriggerSkill("mobilemouganglie")
    {
        events << DamageDone;
		view_as_skill = new MobileMouGangLieVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (damage.from)
			room->addPlayerMark(damage.from,"MobileMouGangLieDamage"+player->objectName());
        
        return false;
    }
};

class MobileMouTongQingjian : public TriggerSkill
{
public:
    MobileMouTongQingjian() : TriggerSkill("mobilemouqingjian")
    {
        events << CardsMoveOneTime << EventPhaseEnd;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if(event==CardsMoveOneTime){
			CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
			if(move.to_place==Player::DiscardPile&&move.reason.m_reason!=CardMoveReason::S_REASON_USE){
				foreach (int id, move.card_ids) {
					if(room->getCardPlace(id)==Player::DiscardPile
						&&player->getPile("mobilemouqingjian").length()<=qMax(1,player->getHp()-1)){
						room->sendCompulsoryTriggerLog(player, this);
						player->addToPile("mobilemouqingjian",id);
					}
				}
			}
		}else if(player->getPhase()==Player::Play){
			QList<int> ids = player->getPile("mobilemouqingjian");
			if(ids.length()>0){
				player->assignmentCards(ids,"mobilemouqingjian|mobilemouqingjian0:",room->getAlivePlayers(),ids.length(),ids.length());
			}
		}
        return false;
    }
};



MobileMouTongPackage::MobileMouTongPackage()
    : Package("mobilemoutong")
{
    General *mobilemou_xiahoudun = new General(this, "mobilemou_xiahoudun", "wei", 4);
    mobilemou_xiahoudun->addSkill(new MobileMouGangLie);
    mobilemou_xiahoudun->addSkill(new MobileMouTongQingjian);

    addMetaObject<MobileMouGangLieCard>();
}

ADD_PACKAGE(MobileMouTong)


