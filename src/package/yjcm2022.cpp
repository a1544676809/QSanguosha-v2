#include "yjcm2022.h"
//#include "settings.h"
//#include "skill.h"
//#include "standard.h"
//#include "client.h"
#include "clientplayer.h"
#include "engine.h"
#include "maneuvering.h"
//#include "util.h"
#include "wrapped-card.h"
#include "room.h"
#include "roomthread.h"

class Liandui : public TriggerSkill
{
public:
    Liandui() : TriggerSkill("liandui")
    {
        events << CardUsed << CardResponded;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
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
        if (!card || card->isKindOf("SkillCard")) return false;

        ServerPlayer *last = room->getTag("ChongwangLastUser").value<ServerPlayer *>();

        if (player != last && last && last->isAlive() && player->hasSkill(this)) {
            if (player->askForSkillInvoke(this, "liandui:" + last->objectName())) {
                player->peiyin(this);
                last->drawCards(2, objectName());
            }
        }

        if (last && player != last && last->hasSkill(this) && last->isAlive()) {
            if (player->askForSkillInvoke("lianduiother", "lianduiother:" + last->objectName())) {
                LogMessage log;
                log.type = "#InvokeOthersSkill";
                log.arg = objectName();
                log.from = player;
                log.to << last;
                room->sendLog(log);
                room->notifySkillInvoked(last, objectName());
                last->peiyin(this);
                last->drawCards(2, objectName());
            }
        }
        return false;
    }
};

BiejunCard::BiejunCard()
{
    will_throw = false;
    handling_method = Card::MethodNone;
    m_skillName = "biejun";
    mute = true;
}

bool BiejunCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && to_select != Self && to_select->getMark("biejunTarget-PlayClear") <= 0 && to_select->hasSkill("biejun");
}

void BiejunCard::onEffect(CardEffectStruct &effect) const
{
    ServerPlayer *from = effect.from, *to = effect.to;
    Room *room = from->getRoom();

    room->notifySkillInvoked(to, "biejun");
    to->peiyin("biejun");

    if (room->hasCurrent())
        room->addPlayerMark(to, "biejunTarget-PlayClear");
    room->giveCard(from, to, this, "biejun");
}

class BiejunGive : public OneCardViewAsSkill
{
public:
    BiejunGive() : OneCardViewAsSkill("biejun-give&")
    {
        filter_pattern = ".|.|.|hand";
    }

    bool isEnabledAtPlay(const Player *) const
    {
        return true;
    }

    const Card *viewAs(const Card *c) const
    {
        BiejunCard *card = new BiejunCard;
        card->addSubcard(c);
        return card;
    }
};

class Biejun : public TriggerSkill
{
public:
    Biejun() : TriggerSkill("biejun")
    {
        events << GameStart << EventAcquireSkill;
        waked_skills = "#biejun,#biejun-damage";
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *, QVariant &data) const
    {
        if (event == GameStart || (event == EventAcquireSkill && data.toString() == objectName())) {
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (p->hasSkill("biejun-give", true)) continue;
                room->attachSkillToPlayer(p, "biejun-give");
            }
        }
        return false;
    }
};

class BiejunMove : public TriggerSkill
{
public:
    BiejunMove() : TriggerSkill("#biejun")
    {
        events << CardsMoveOneTime;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!room->hasCurrent()) return false;
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (move.to == player && move.to_place == Player::PlaceHand &&
                   move.reason.m_reason == CardMoveReason::S_REASON_GIVE && move.reason.m_skillName == "biejun") {
            QList<int> hands = player->handCards();
            foreach (int id, move.card_ids) {
                if (hands.contains(id))
                    room->setCardTip(id, "biejun-Clear");
            }
        }
        return false;
    }
};

class BiejunDamage : public TriggerSkill
{
public:
    BiejunDamage() : TriggerSkill("#biejun-damage")
    {
        events << DamageInflicted;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!room->hasCurrent()) return false;
        room->addPlayerMark(player, "biejunDamage-Clear");

        int mark = player->getMark("biejunDamage-Clear");
        if (mark != 1 || !player->hasSkill("biejun")) return false;

        bool has = false;
        foreach (int id, player->handCards()) {
            if (Sanguosha->getCard(id)->hasTip("biejun")) {
                has = true;
                break;
            }
        }
        if (!has && player->askForSkillInvoke("biejun", data)) {
            player->peiyin("biejun");
            player->turnOver();

            DamageStruct damage = data.value<DamageStruct>();
            LogMessage log;
            log.type = damage.from ? "#BiejunPrevent1" : "#BiejunPrevent2";
            log.from = player;
            log.to << damage.from;
            log.arg = QString::number(damage.damage);
            room->sendLog(log);
            return true;
        }
        return false;
    }
};

class Sangu : public TriggerSkill
{
public:
    Sangu() : TriggerSkill("sangu")
    {
        events << EventPhaseEnd;
        waked_skills = "#sangu,#sangu-record";
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (player->getPhase() != Player::Play) return false;
        ServerPlayer *t = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@sangu-invoke", true, true);
        if (!t) return false;
        player->peiyin(this);

        QStringList names;
        QList<int> cards;
        foreach (int id, Sanguosha->getRandomCards()) {
            const Card *c = Sanguosha->getEngineCard(id);
            if (c->objectName() == "slash") {
                if (names.contains("slash")) continue;
                cards << id;
                names << "slash";
            } else if (c->isNDTrick() && !c->isKindOf("Collateral") && !c->isKindOf("Nullification")) {
                if (names.contains(c->objectName())) continue;
                cards << id;
                names << c->objectName();
            }

        }

        QStringList choices;
        for (int i = 0; i < 3; i++) {
            if (cards.isEmpty() || player->isDead()) break;
            room->fillAG(cards, player);
            int id = room->askForAG(player, cards, i != 0, objectName(), "@sangu-card");
            room->clearAG(player);
            if (id < 0) break;
            cards.removeOne(id);

            QString name = Sanguosha->getEngineCard(id)->objectName();
            choices << name;

            LogMessage log;
            log.type = "#SanguCard";
            log.arg = name;
            log.from = player;
            room->sendLog(log);
        }

        if (choices.isEmpty()) return false;
        t->tag["SanguCards"] = choices.join("+");

        foreach (QString name, choices) {
            if (player->getMark("SanguRecord_" + name + "-PlayClear") <= 0) {
                room->loseHp(HpLostStruct(player, 1, objectName(), player));
                break;
            }
        }
        return false;
    }
};

class SanguRecord : public TriggerSkill
{
public:
    SanguRecord() : TriggerSkill("#sangu-record")
    {
        events << PreCardUsed; //PreCardResponded
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->getPhase() != Player::Play) return false;
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.card->isKindOf("SkillCard")) return false;
        QString name = use.card->objectName();
        if (use.card->isKindOf("Slash"))
            name = "slash";
        room->addPlayerMark(player, "SanguRecord_" + name + "-PlayClear");
        return false;
    }
};

class SanguFilter : public TriggerSkill
{
public:
    SanguFilter() : TriggerSkill("#sangu")
    {
        events << EventPhaseStart << CardUsed << EventPhaseChanging << CardsMoveOneTime; //CardResponded
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        QString sangu = player->tag["SanguCards"].toString();
        QStringList sangus;
        if (!sangu.isEmpty())
            sangus = sangu.split("+");

        if (event == EventPhaseStart) {
            if (player->isDead() || player->getPhase() != Player::Play || sangus.isEmpty()) return false;

            int i = 0;
            foreach (QString name, sangus) {
                i++;
                LogMessage log;
                log.from = player;
                log.type = "#SanguCard2";
                log.arg = QString::number(i);
                log.arg2 = name;
                log.arg3 = "sangu";
                room->sendLog(log);
            }
            QString name = sangus.first();
            foreach (int id, player->handCards()) {
                const Card *cc = Sanguosha->getCard(id);
                Card *c = Sanguosha->cloneCard(name, cc->getSuit(), cc->getNumber());
                c->setSkillName("sangu");
                WrappedCard *card = Sanguosha->getWrappedCard(id);
                card->takeOver(c);
                room->notifyUpdateCard(player, id, card);
            }
        } else if (event == CardUsed) {
            if (player->isDead() || sangus.isEmpty() || player->getPhase() != Player::Play) return false;
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->isKindOf("SkillCard")) return false;

            QString name = sangus.first();
            sangus.removeOne(name);

            if (sangus.isEmpty()) {
                player->tag.remove("SanguCards");
                room->filterCards(player, player->getCards("he"), true);
            } else {
                player->tag["SanguCards"] = sangus.join("+");
                name = sangus.first();
                foreach (int id, player->handCards()) {
                    const Card *cc = Sanguosha->getCard(id);
                    Card *c = Sanguosha->cloneCard(name, cc->getSuit(), cc->getNumber());
                    c->setSkillName("sangu");
                    WrappedCard *card = Sanguosha->getWrappedCard(id);
                    card->takeOver(c);
                    room->notifyUpdateCard(player, id, card);
                }
            }
        } else if (event == EventPhaseChanging) {
            if (data.value<PhaseChangeStruct>().from != Player::Play) return false;
            player->tag.remove("SanguCards");
            room->filterCards(player, player->getCards("he"), true);
        } else if (event == CardsMoveOneTime) {
            if (player->isDead()) return false;
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.to == player && move.to_place == Player::PlaceHand && !sangus.isEmpty() && player->getPhase() == Player::Play) {
                QString name = sangus.first();
                foreach (int id, player->handCards()) {
                    const Card *cc = Sanguosha->getCard(id);
                    Card *c = Sanguosha->cloneCard(name, cc->getSuit(), cc->getNumber());
                    c->setSkillName("sangu");
                    WrappedCard *card = Sanguosha->getWrappedCard(id);
                    card->takeOver(c);
                    room->notifyUpdateCard(player, id, card);
                }
            }
        }
        return false;
    }
};

class Yizu : public TriggerSkill
{
public:
    Yizu() : TriggerSkill("yizu")
    {
        events << TargetConfirmed;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!room->hasCurrent() || player->getMark("yizuTrigger-Clear") > 0) return false;
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.from || use.from->isDead() || player->getHp() > use.from->getHp() || !player->isWounded() || !use.to.contains(player)) return false;
        if (use.card->isKindOf("Slash") || use.card->isKindOf("Duel")) {
            room->addPlayerMark(player, "yizuTrigger-Clear");
            room->sendCompulsoryTriggerLog(player, this);
            room->recover(player, RecoverStruct("yizu", player));
        }
        return false;
    }
};

class BushiLK : public TriggerSkill
{
public:
    BushiLK() : TriggerSkill("bushilk")
    {
        events << EventPhaseStart << CardUsed << CardFinished << PostCardResponded << TargetConfirmed;
        waked_skills = "#bushilk";
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() == Player::Start) {
                if (!player->askForSkillInvoke(this, "bushilk")) return false;
                player->peiyin(this);

                QStringList suits, changes, args;
                suits << "heart" << "club" << "diamond" << "spade";
                changes << "cishu" << "shiyong" << "wuxiao" << "huode";

                int i = 0;
                foreach (QString change, changes) {
                    i++;
                    QStringList choices;
                    foreach (QString suit, suits)
                        choices << change + "=" + suit;
                    QString choice = room->askForChoice(player, objectName(), choices.join("+"));
                    QString suit = choice.split("=").last();
                    suits.removeOne(suit);
                    args << suit;

                    QString property = "SkillDescriptionSuit" + QString::number(i) + "_bushilk";
                    room->setPlayerProperty(player, property.toStdString().c_str(), suit);
					player->setSkillDescriptionSwap("bushilk","%suit"+QString::number(i),Sanguosha->translate(suit+"_char"));
                }

                room->changeTranslation(player, objectName(), 1);

                LogMessage log;
                log.type = "#BushiChange";
                log.from = player;
                log.arg = objectName();
                log.arg2 = args[0];
                log.arg3 = args[1];
                log.arg4 = args[2];
                log.arg5 = args[3];
                room->sendLog(log);
            } else if (player->getPhase() == Player::Finish) {
                QString suit = player->property("SkillDescriptionSuit4_bushilk").toString();
                if (suit.isEmpty())
                    suit = "diamond";

                QList<int> ids;
                foreach (int id, room->getDrawPile()) {
                    if (Sanguosha->getCard(id)->getSuitString() == suit)
                        ids << id;
                }
                if (ids.isEmpty()) return false;
                room->sendCompulsoryTriggerLog(player, this);
                int id = ids.at(qrand() % ids.length());
                room->obtainCard(player, id);
            }
        } else if (event == CardUsed) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->isKindOf("SkillCard") || !use.m_addHistory) return false;
            QString suit = player->property("SkillDescriptionSuit1_bushilk").toString();
            if (suit.isEmpty())
                suit = "spade";
            if (use.card->getSuitString() != suit) return false;
            use.m_addHistory = false;
            data = QVariant::fromValue(use);
            room->addPlayerHistory(player, use.card->getClassName(), -1);
        } else if (event == CardFinished) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->isKindOf("SkillCard")) return false;
            QString suit = player->property("SkillDescriptionSuit2_bushilk").toString();
            if (suit.isEmpty())
                suit = "heart";
            if (use.card->getSuitString() != suit) return false;
            room->sendCompulsoryTriggerLog(player, this);
            player->drawCards(1, objectName());
        } else if (event == PostCardResponded) {
            CardResponseStruct res = data.value<CardResponseStruct>();
            if (res.m_card->isKindOf("SkillCard")) return false;
            QString suit = player->property("SkillDescriptionSuit2_bushilk").toString();
            if (suit.isEmpty())
                suit = "heart";
            if (res.m_card->getSuitString() != suit) return false;
            room->sendCompulsoryTriggerLog(player, this);
            player->drawCards(1, objectName());
        } else if (event == TargetConfirmed) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->isKindOf("SkillCard") || !use.to.contains(player)) return false;
            QString suit = player->property("SkillDescriptionSuit3_bushilk").toString();
            if (suit.isEmpty())
                suit = "club";
            if (use.card->getSuitString() != suit) return false;
            if (player->canDiscard(player, "h") && room->askForCard(player, ".|.|.|hand", "@bushilk:" + use.card->objectName(), data, objectName())) {
                player->peiyin(this);
                use.nullified_list << player->objectName();
                data = QVariant::fromValue(use);
            }
        }
        return false;
    }
};

class BushiLKTargetMod : public TargetModSkill
{
public:
    BushiLKTargetMod() : TargetModSkill("#bushilk")
    {
        frequency = NotFrequent;
    }

    int getResidueNum(const Player *from, const Card *card, const Player *) const
    {
        QString suit = from->property("SkillDescriptionSuit1_bushilk").toString();
        if (suit.isEmpty())
            suit = "spade";
        if (from->hasSkill("bushilk") && card->getSuitString() == suit)
            return 1000;
        else
            return 0;
    }
};

class Zhongzhuang : public TriggerSkill
{
public:
    Zhongzhuang() : TriggerSkill("zhongzhuang")
    {
        events << DamageCaused;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (!damage.card || !damage.card->isKindOf("Slash") || !damage.by_user) return false;
        int attack = player->getAttackRange();
        if (attack > 3) {
            room->sendCompulsoryTriggerLog(player, this);
            damage.damage++;
            data = QVariant::fromValue(damage);
        } else if (attack < 3) {
            if (damage.damage <= 1) return false;
            room->sendCompulsoryTriggerLog(player, this);
            damage.damage = 1;
            data = QVariant::fromValue(damage);
        }
        return false;
    }
};

class Koujing : public PhaseChangeSkill
{
public:
    Koujing() : PhaseChangeSkill("koujing")
    {
        waked_skills = "#koujing,#koujing-target";
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Play || player->isKongcheng()) return false;
        const Card *c = room->askForExchange(player, objectName(), 999, 1, false, "@koujing-slash", true);
        if (!c) return false;

        LogMessage log;
        log.type = "#InvokeSkill";
        log.from = player;
        log.arg = objectName();
        room->sendLog(log);
        room->notifySkillInvoked(player, objectName());
        player->peiyin(this);

        foreach (int id, c->getSubcards()) {
            room->addPlayerMark(player, "koujing_slash_" + QString::number(id) + "-Clear");
            const Card *cc = Sanguosha->getCard(id);
            Slash *c = new Slash(cc->getSuit(), cc->getNumber());
            c->setSkillName("koujing");
            WrappedCard *card = Sanguosha->getWrappedCard(id);
            card->takeOver(c);
            room->notifyUpdateCard(player, id, card);
        }
        return false;
    }
};

class KoujingEffect : public TriggerSkill
{
public:
    KoujingEffect() : TriggerSkill("#koujing")
    {
        events << Damaged << CardsMoveOneTime << EventPhaseChanging << CardUsed;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == CardUsed) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card->isKindOf("Slash") || use.card->getSkillName() != "koujing" || !use.m_addHistory) return false;
            use.m_addHistory = false;
            data = QVariant::fromValue(use);
            room->addPlayerHistory(player, use.card->getClassName(), -1);
        } else if (event == Damaged) {
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.card->isKindOf("Slash") || damage.card->getSkillName() != "koujing") return false;

            ServerPlayer *user = room->getCardUser(damage.card);
            if (!user || user->isDead()) return false;

            QList<int> shows;
            foreach (int id, user->handCards()) {
                if (user->getMark("koujing_slash_" + QString::number(id) + "-Clear") > 0)
                    shows << id;
            }
            if (shows.isEmpty()) return false;
            room->sendCompulsoryTriggerLog(user, "koujing", true, true);
            room->showCard(user, shows);

            if (player->isDead() || player->isKongcheng()) return false;
            room->fillAG(shows, player);
            player->tag["KoujingShowCards"] = IntList2VariantList(shows);
            bool invoke = player->askForSkillInvoke("koujing", "koujing");
            room->clearAG(player);
            player->tag.remove("KoujingShowCards");
            if (!invoke) return false;

            QList<CardsMoveStruct> exchangeMove;
            CardsMoveStruct move1(player->handCards(), user, Player::PlaceHand,
                CardMoveReason(CardMoveReason::S_REASON_SWAP, player->objectName(), user->objectName(), "koujing", QString()));
            CardsMoveStruct move2(shows, player, Player::PlaceHand,
                CardMoveReason(CardMoveReason::S_REASON_SWAP, user->objectName(), player->objectName(), "koujing", QString()));
            exchangeMove.push_back(move1);
            exchangeMove.push_back(move2);
            room->moveCardsAtomic(exchangeMove, false);
        } else if (event == EventPhaseChanging) {
            if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
            room->filterCards(player, player->getCards("he"), true);
        } else if (event == CardsMoveOneTime) {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.from == player && move.from_places.contains(Player::PlaceHand)) {
                for (int i = 0; i < move.card_ids.length(); i++) {
                    if (move.from_places.at(i) == Player::PlaceHand) {
                        int id = move.card_ids.at(i);
                        room->setPlayerMark(player, "koujing_slash_" + QString::number(id) + "-Clear", 0);
                    }
                }
            }
        }
        return false;
    }
};

class KoujingTargetMod : public TargetModSkill
{
public:
    KoujingTargetMod() : TargetModSkill("#koujing-target")
    {
        frequency = NotFrequent;
    }

    int getResidueNum(const Player *, const Card *card, const Player *) const
    {
        if (card->getSkillName() == "koujing")
            return 1000;
        else
            return 0;
    }
};

YJCM2022Package::YJCM2022Package()
    : Package("YJCM2022")
{
    General *liwan = new General(this, "liwan", "wei", 3, false);
    liwan->addSkill(new Liandui);
    liwan->addSkill(new Biejun);
    liwan->addSkill(new BiejunMove);
    liwan->addSkill(new BiejunDamage);
    related_skills.insertMulti("liandui", "#chongwang");

    General *zhugeshang = new General(this, "zhugeshang", "shu", 3);
    zhugeshang->addSkill(new Sangu);
    zhugeshang->addSkill(new SanguRecord);
    zhugeshang->addSkill(new SanguFilter);
    zhugeshang->addSkill(new Yizu);

    General *lukai = new General(this, "lukai", "wu", 4);
    lukai->addSkill(new BushiLK);
    lukai->addSkill(new BushiLKTargetMod);
    lukai->addSkill(new Zhongzhuang);

    General *kebineng = new General(this, "kebineng", "qun", 4);
    kebineng->addSkill(new Koujing);
    kebineng->addSkill(new KoujingEffect);
    kebineng->addSkill(new KoujingTargetMod);

    addMetaObject<BiejunCard>();

    skills << new BiejunGive;
}

ADD_PACKAGE(YJCM2022)
