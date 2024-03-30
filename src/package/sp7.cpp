#include "sp7.h"
#include "settings.h"
//#include "skill.h"
//#include "standard.h"
//#include "client.h"
#include "clientplayer.h"
//#include "clientstruct.h"
#include "engine.h"
#include "maneuvering.h"
//#include "util.h"
#include "wrapped-card.h"
#include "room.h"
#include "roomthread.h"
#include "json.h"
#include "wind.h"

class Yiyong : public TriggerSkill
{
public:
    Yiyong() : TriggerSkill("yiyong")
    {
        events << DamageCaused;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!room->hasCurrent() || player->getMark("yiyongUsed-Clear") > 1) return false;
        DamageStruct damage = data.value<DamageStruct>();
        ServerPlayer *to = damage.to;
        if (player == damage.to || damage.to->isDead() || to->isNude()) return false;
        if (!player->canDiscard(player, "he") || !player->askForSkillInvoke(this, to)) return false;
        player->peiyin(this);
        room->addPlayerMark(player, "yiyongUsed-Clear");

        QStringList cards;
        foreach (int id, player->handCards() + player->getEquipsId()) {
            if (player->canDiscard(player, id))
                cards << QString::number(id);
        }
        if (cards.isEmpty()) return false;

        player->tag["YiyongTarget"] = QVariant::fromValue(to);
        const Card *player_card = room->askForExchange(player, objectName(), 999999, 1, true,
                                 "@yiyong-discard:" + to->objectName(), false, cards.join(","));
        player->tag.remove("YiyongTarget");

        cards.clear();

        foreach (int id, to->handCards() + to->getEquipsId()) {
            if (to->canDiscard(to, id))
                cards << QString::number(id);
        }
        if (cards.isEmpty()) {
            QList<int> handcards = to->handCards();

            JsonArray gongxinArgs;
            gongxinArgs << to->objectName();
            gongxinArgs << false;
            gongxinArgs << JsonUtils::toJsonArray(handcards);

            foreach (int cardId, handcards) {
                WrappedCard *card = Sanguosha->getWrappedCard(cardId);
                if (card->isModified())
                    room->broadcastUpdateCard(room->getOtherPlayers(to), cardId, card);
                else
                    room->broadcastResetCard(room->getOtherPlayers(to), cardId);
            }

            LogMessage log;
            log.type = "$JileiShowAllCards";
            log.from = to;
            foreach(int card_id, handcards)
                Sanguosha->getCard(card_id)->setFlags("visible");
            log.card_str = ListI2S(handcards).join("+");
            room->sendLog(log);

            room->doBroadcastNotify(QSanProtocol::S_COMMAND_SHOW_ALL_CARDS, gongxinArgs);

            QVariant data = ListI2V(handcards);
            room->getThread()->trigger(ShowCards, room, to, data);

            return false;
        }

        to->tag["YiyongTarget"] = QVariant::fromValue(player);
        const Card *to_card = room->askForExchange(to, objectName(), 999999, 1, true,
                                 "@yiyong-discard:" + player->objectName(), false, cards.join(","));
        to->tag.remove("YiyongTarget");

        QList<int> player_to_discard = player_card->getSubcards(), to_to_discard = to_card->getSubcards();

        LogMessage log;
        log.type = "$DiscardCard";
        log.from = player;
        log.card_str = ListI2S(player_to_discard).join("+");
        room->sendLog(log);

        log.from = to;
        log.card_str = ListI2S(to_to_discard).join("+");
        room->sendLog(log);

        QList<CardsMoveStruct> moves;

        CardMoveReason reason1(CardMoveReason::S_REASON_THROW, player->objectName(), objectName(), QString());
        CardsMoveStruct move1(player_to_discard, player, NULL, Player::PlaceUnknown, Player::DiscardPile, reason1);
        moves.append(move1);

        CardMoveReason reason2(CardMoveReason::S_REASON_THROW, to->objectName(), objectName(), QString());
        CardsMoveStruct move2(to_to_discard, to, NULL, Player::PlaceUnknown, Player::DiscardPile, reason2);
        moves.append(move2);

        room->moveCardsAtomic(moves, true);

        int player_num = 0, to_num = 0;
        foreach (int id, player_to_discard)
            player_num += Sanguosha->getCard(id)->getNumber();
        foreach (int id, to_to_discard)
            to_num += Sanguosha->getCard(id)->getNumber();

        log.type = "#YiyongNum";
        log.from = player;
        log.arg = QString::number(player_num);
        room->sendLog(log);

        log.from = to;
        log.arg = QString::number(to_num);
        room->sendLog(log);

        if (player_num <= to_num)
            player->drawCards(to_to_discard.length(), objectName());
        if (player_num >= to_num) {
            log.type = "#YiyongDamage";
            log.from = player;
            room->sendLog(log);
            ++damage.damage;
            data = QVariant::fromValue(damage);
        }
        return false;
    }
};

class Cuijin : public TriggerSkill
{
public:
    Cuijin() : TriggerSkill("cuijin")
    {
        events << CardUsed << ConfirmDamage << CardFinished;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == CardUsed) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card->isKindOf("Slash")) return false;

            int add = 0;
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (p->isDead() || !p->hasSkill(this) || p->isNude()) continue;
                if (p != player && !p->inMyAttackRange(player)) continue;
                if (!room->askForCard(p, "..", "@cuijin-discard:" + player->objectName(), data, objectName())) continue;
                p->peiyin(this);
                add++;
                room->setCardFlag(use.card, "cuijin_invoker_" + p->objectName());
            }
            if (add <= 0) return false;
            room->setCardFlag(use.card, "cuijinAddDamage_" + QString::number(add));
        } else if (event == ConfirmDamage) {
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.card || !damage.card->isKindOf("Slash")) return false;

            int add = 0;
            foreach (QString flag, damage.card->getFlags()) {
                if (!flag.startsWith("cuijinAddDamage_")) continue;
                QStringList flags = flag.split("_");
                if (flags.length() != 2) continue;
                add = flags.last().toInt();
                if (add > 0)
                    break;
            }
            if (add <= 0) return false;

            damage.damage += add;
            data = QVariant::fromValue(damage);
        } else {
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card->isKindOf("Slash") || use.card->hasFlag("DamageDone")) return false;

            QList<ServerPlayer *> drawers;
            foreach (QString flag, use.card->getFlags()) {
                if (!flag.startsWith("cuijin_invoker_")) continue;
                QStringList flags = flag.split("_");
                if (flags.length() != 3) continue;
                QString name = flags.last();
                ServerPlayer *p = room->findChild<ServerPlayer *>(name);
                if (p && p->isAlive())
                    drawers << p;
            }
            if (drawers.isEmpty()) return false;

            ServerPlayer *user = room->getCardUser(use.card);
            room->sortByActionOrder(drawers);
            foreach (ServerPlayer *p, drawers) {
                if (p->isDead()) continue;
                room->sendCompulsoryTriggerLog(p, this);
                p->drawCards(1, objectName());
                if (user && user->isAlive())
                    room->damage(DamageStruct(objectName(), p, user));
            }
        }
        return false;
    }
};



class TenyearQingren : public PhaseChangeSkill
{
public:
    TenyearQingren() : PhaseChangeSkill("tenyearqingren")
    {
        frequency = Frequent;
        waked_skills = "#tenyearqingren";
    }

    bool onPhaseChange(ServerPlayer *player, Room *) const
    {
        if (player->getPhase() != Player::Finish) return false;
        int mark = player->getMark("tenyearqingren_yizan-Clear");
        if (mark <= 0) return false;
        if (!player->askForSkillInvoke(this, "tenyearqingren:" + QString::number(mark))) return false;
        player->peiyin(this);
        player->drawCards(mark, objectName());
        return false;
    }
};

class TenyearQingrenRecord : public TriggerSkill
{
public:
    TenyearQingrenRecord() : TriggerSkill("#tenyearqingren")
    {
        events << PreCardUsed << PreCardResponded;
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
        const Card *card = NULL;
        if (event == PreCardResponded)
            card = data.value<CardResponseStruct>().m_card;
        else
            card = data.value<CardUseStruct>().card;
        if (card == NULL || card->isKindOf("SkillCard") || card->getSkillName() != "yizan") return false;
        room->addPlayerMark(player, "tenyearqingren_yizan-Clear");
        return false;
    }
};

class TenyearLongyuan : public TriggerSkill
{
public:
    TenyearLongyuan() : TriggerSkill("tenyearlongyuan")
    {
        events << EventPhaseChanging;
        frequency = Wake;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool canWake(TriggerEvent, ServerPlayer *, QVariant &data, Room *) const
    {
        if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
        return true;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &) const
    {
        foreach (ServerPlayer *player, room->getAllPlayers()) {
            if (player->isDead() || !player->hasSkill(this) || player->getMark(objectName()) > 0) continue;
            if (!player->canWake(objectName()) && player->getMark("&yizan") < 3) continue;

            LogMessage log;
            log.type = "#LongyuanWake";
            log.from = player;
            log.arg = QString::number(player->getMark("&yizan"));
            log.arg2 = objectName();
            room->sendLog(log);
            player->peiyin(this);
            room->notifySkillInvoked(player, objectName());

            room->setPlayerMark(player, "&yizan", 0);

            room->doSuperLightbox(player, "tenyearlongyuan");
            room->setPlayerMark(player, "tenyearlongyuan", 1);

            if (room->changeMaxHpForAwakenSkill(player, 0, objectName())) {
                player->drawCards(2, objectName());
                room->recover(player, RecoverStruct(objectName(), player));

                room->setPlayerProperty(player, "yizan_level", 1);
                QString translate = Sanguosha->translate(":yizan2");
                room->changeTranslation(player, "yizan", translate);
            }
        }
        return false;
    }
};






class Juying : public TriggerSkill
{
public:
    Juying() : TriggerSkill("juying")
    {
        events << EventPhaseEnd;
        waked_skills = "#juying,#juying-target";
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (player->getPhase() != Player::Play) return false;

        int times = player->getMark("JuyingUsedSlashTimes-PlayClear");
        Slash *slash = new Slash(Card::NoSuit, 0);
        int limit = 1 + Sanguosha->correctCardTarget(TargetModSkill::Residue, player, slash);
        delete slash;
        if (times >= limit) return false;

        QStringList choices, chosen;
        choices << "cishu" << "maxcards" << "draw" << "cancel";
        int i = 0;
        while (player->isAlive()) {
            if (choices.first() == "cancel") break;
            QString choice = room->askForChoice(player, objectName(), choices.join("+"), QVariant(), chosen.join("+"));
            if (choice == "cancel") break;

            choices.removeOne(choice);
            chosen << choice;

            LogMessage log;
            log.from = player;

            if (i == 0) {
                log.type = "#InvokeSkill";
                log.from = player;
                log.arg = objectName();
                room->sendLog(log);
                room->notifySkillInvoked(player, objectName());
                player->peiyin(this);
            }

            i++;

            log.type = "#FumianFirstChoice";
            log.arg = "juying:" + choice.split("=").first();
            room->sendLog(log);

            if (choice == "cishu") {
                int turn = player->getMark("Global_TurnCount2") + 1;
                QString mark = "&juying_cishu+#" + QString::number(turn);
                room->addPlayerMark(player, mark);
            } else if (choice == "maxcards")
                room->addMaxCards(player, 2);
            else
                player->drawCards(3, objectName());
        }

        int length = chosen.length(), cha = qAbs(player->getHp() - chosen.length());
        if (player->isDead() || length <= player->getHp() || player->isNude() || player->getCardCount() < cha) return false;
        room->askForDiscard(player, objectName(), cha, cha, false, true);
        return false;
    }
};

class JuyingClear : public TriggerSkill
{
public:
    JuyingClear() : TriggerSkill("#juying")
    {
        events << EventPhaseChanging;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
        int turn = player->getMark("Global_TurnCount2");
        QString mark = "&juying_cishu+#" + QString::number(turn);
        room->setPlayerMark(player, mark, 0);
        return false;
    }
};

class JuyingTargetMod : public TargetModSkill
{
public:
    JuyingTargetMod() : TargetModSkill("#juying-target")
    {
        frequency = NotFrequent;
    }

    int getResidueNum(const Player *from, const Card *, const Player *) const
    {
        int turn = from->getMark("Global_TurnCount2");
        QString mark = "&juying_cishu+#" + QString::number(turn);
        return from->getMark(mark);
    }
};



class TenyearXuewei : public PhaseChangeSkill
{
public:
    TenyearXuewei() : PhaseChangeSkill("tenyearxuewei")
    {
        waked_skills = "#tenyearxuewei";
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Finish) return false;
        QList<ServerPlayer *> targets;
        int hp = player->getHp();
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->getHp() <= hp)
                targets << p;
        }
        if (targets.isEmpty()) return false;
        ServerPlayer *t = room->askForPlayerChosen(player, targets, objectName(), "@tenyearxuewei-invoke", true, true);
        if (!t) return false;
        player->peiyin(this);
        room->addPlayerMark(t, "&tenyearxuewei_buff+#" + player->objectName());
        return false;
    }

};

class TenyearXueweiEffect : public TriggerSkill
{
public:
    TenyearXueweiEffect() : TriggerSkill("#tenyearxuewei")
    {
        events << EventPhaseStart << DamageInflicted;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() != Player::RoundStart) return false;
            foreach (ServerPlayer *p, room->getAllPlayers())
                room->setPlayerMark(p, "&tenyearxuewei_buff+#" + player->objectName(), 0);
        } else {
            if (player->isDead()) return false;
            DamageStruct damage = data.value<DamageStruct>();
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (player->getMark("&tenyearxuewei_buff+#" + p->objectName()) <= 0) continue;
                room->sendCompulsoryTriggerLog(p, "tenyearxuewei", true, true);

                LogMessage log;
                log.from = player;
                log.type = damage.from ? "#ZhengxuPrevent" : "#ZhengxuPrevent2";
                log.arg = QString::number(damage.damage);
                if (damage.from)
                    log.to << damage.from;
                room->sendLog(log);

                room->loseHp(HpLostStruct(p, 1, "tenyearxuewei", p));

                QList<ServerPlayer *> targets;
                targets << player << p;
                room->sortByActionOrder(targets);
                room->drawCards(targets, 1, "tenyearxuewei");
                return true;
            }
        }
        return false;
    }
};

class TenyearYuguan : public TriggerSkill
{
public:
    TenyearYuguan() : TriggerSkill("tenyearyuguan")
    {
        events << EventPhaseChanging;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool isMostHpLostPlayer(ServerPlayer *player) const
    {
        Room *room = player->getRoom();
        int lost = player->getLostHp();
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->getLostHp() > lost)
                return false;
        }
        return true;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->isDead() || !p->hasSkill(this) || p->getLostHp() <= 0 || !isMostHpLostPlayer(p) || p->getMaxHp() <= 0) continue;
            if (!p->askForSkillInvoke(this)) continue;
            p->peiyin(this);
            room->loseMaxHp(p, 1, objectName());
            if (p->isDead()) continue;

            int lost = p->getLostHp();
            if (lost <= 0 || room->alivePlayerCount() < lost) continue;

            QList<ServerPlayer *> targets;
            if (room->alivePlayerCount() == lost)
                targets = room->getAllPlayers();
            else
                targets = room->askForPlayersChosen(p, room->getAllPlayers(), objectName(), -1, lost, "@tenyearyuguan-target:" + QString::number(lost));
            if (targets.isEmpty()) continue;

            foreach (ServerPlayer *t, targets)
                room->doAnimate(1, p->objectName(), t->objectName());
            foreach (ServerPlayer *t, targets)
                t->drawCards(t->getMaxHp() - t->getHandcardNum(), objectName());
        }
        return false;
    }
};

TenyearGueCard::TenyearGueCard()
{
}

bool TenyearGueCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
        Card *c = NULL;
        if (!user_string.isEmpty()) {
            c = Sanguosha->cloneCard(user_string.split("+").first());
            if (c) {
                c->setSkillName("tenyeargue");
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
    slash->setSkillName("tenyeargue");
    return slash && slash->targetFilter(targets, to_select, Self) && !Self->isProhibited(to_select, slash, targets);
}

bool TenyearGueCard::targetsFeasible(const QList<const Player *> &targets, const Player *Self) const
{
    if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
        Card *c = NULL;
        if (!user_string.isEmpty()) {
            c = Sanguosha->cloneCard(user_string.split("+").first());
            if (c) {
                c->setSkillName("tenyeargue");
                c->deleteLater();
            }
            return c && c->targetsFeasible(targets, Self);
        }
        return false;
    }

    Slash *slash = new Slash(Card::NoSuit, 0);
    slash->deleteLater();
    slash->setSkillName("tenyeargue");
    return slash && slash->targetsFeasible(targets, Self);
}

const Card *TenyearGueCard::validate(CardUseStruct &cardUse) const
{
    ServerPlayer *source = cardUse.from;
    Room *room = source->getRoom();
    if (room->hasCurrent())
        room->addPlayerMark(source, "tenyeargue_used-Clear");

    if (source->isKongcheng()) return NULL;

    QString str = user_string;
    if ((user_string.contains("Slash") || user_string.contains("slash")) &&
         Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
        QStringList slashs = Sanguosha->getSlashNames();
        if (slashs.isEmpty())
            slashs << "slash";
        str = room->askForChoice(source, "tenyeargue_slash", slashs.join("+"));
    }

    room->showAllCards(source);
    int num = 0;
    foreach (const Card *c, source->getHandcards()) {
        if (c->isKindOf("Slash") || c->isKindOf("Jink")) {
            num++;
            if (num > 1)
                break;
        }
    }
    if (num > 1) return NULL;

    Card *c = Sanguosha->cloneCard(str);
    if (!c) return NULL;
    c->setSkillName("tenyeargue");
	c->deleteLater();
    if (source->isLocked(c)) return NULL;
    return c;
}

const Card *TenyearGueCard::validateInResponse(ServerPlayer *user) const
{
    Room *room = user->getRoom();
    if (room->hasCurrent())
        room->addPlayerMark(user, "tenyeargue_used-Clear");

    if (user->isKongcheng()) return NULL;

    QString str = user_string;
    if (user_string.contains("Slash") || user_string.contains("slash")) {
        QStringList slashs = Sanguosha->getSlashNames();
        if (slashs.isEmpty())
            slashs << "slash";
        str = room->askForChoice(user, "tenyeargue_slash", slashs.join("+"));
    } else if (user_string.contains("Jink") || user_string.contains("jink"))
        str = "jink";

    room->showAllCards(user);
    int num = 0;
    foreach (const Card *c, user->getHandcards()) {
        if (c->isKindOf("Slash") || c->isKindOf("Jink")) {
            num++;
            if (num > 1)
                break;
        }
    }
    if (num > 1) return NULL;

    Card *c = Sanguosha->cloneCard(str);
    if (!c) return NULL;
    c->setSkillName("tenyeargue");
	c->deleteLater();

    if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE) {
        if (user->isCardLimited(c, Card::MethodResponse))
            return NULL;
    } else {
        if (user->isLocked(c))
            return NULL;
    }
    return c;
}

class TenyearGue : public ZeroCardViewAsSkill
{
public:
    TenyearGue() : ZeroCardViewAsSkill("tenyeargue")
    {
    }

    QDialog *getDialog() const
    {
        return GuhuoDialog::getInstance("tenyeargue", true, false);
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        bool current = false;
        foreach (const Player *p, player->getAliveSiblings()) {
            if (p->getPhase() != Player::NotActive) {
                current = true;
                break;
            }
        }
        return current && !player->isKongcheng() && Slash::IsAvailable(player) && player->getPhase() == Player::NotActive &&
                player->getMark("tenyeargue_used-Clear") <= 0;
    }

    bool isEnabledAtResponse(const Player *player, const QString &pattern) const
    {
        bool current = false;
        foreach (const Player *p, player->getAliveSiblings()) {
            if (p->getPhase() != Player::NotActive) {
                current = true;
                break;
            }
        }
        return current && !player->isKongcheng() && player->getPhase() == Player::NotActive && player->getMark("tenyeargue_used-Clear") <= 0 &&
                ((pattern.contains("Jink") || pattern.contains("jink")) || pattern.contains("Slash") || pattern.contains("slash"));
    }

    const Card *viewAs() const
    {
        if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE ||
                Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
            TenyearGueCard *c = new TenyearGueCard;
            c->setUserString(Sanguosha->currentRoomState()->getCurrentCardUsePattern());
            return c;
        }

        const Card *c = Self->tag.value("tenyeargue").value<const Card *>();
        if (c) {
            Card *cc = Sanguosha->cloneCard(c->objectName());
            cc->deleteLater();
            cc->setSkillName("tenyeargue");
            if (cc->isAvailable(Self)) {
                TenyearGueCard *c = new TenyearGueCard;
                c->setUserString(c->objectName());
                return c;
            }
        }
        return NULL;
    }
};

class TenyearSigong : public TriggerSkill
{
public:
    TenyearSigong() : TriggerSkill("tenyearsigong")
    {
        events << EventPhaseChanging << DamageDone << CardEffected << ConfirmDamage;
        waked_skills = "#tenyearsigong";
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseChanging){
            if (player->isDead() || player->getMark("tenyearsigong_xiangying-Clear") <= 0) return false;
            if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;

            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (player->isDead()) return false;
                if (p->isDead() || !p->hasSkill(this) || p->getMark("tenyearsigongWuxiao_lun") > 0) continue;

                int x = 0;
                if (p->getHandcardNum() > 1) {
                    int num = p->getHandcardNum() - 1;
                    const Card *c = room->askForDiscard(p, objectName(), num, num, true, false,
                                QString("@tenyearsigong-discard:%1:%2").arg(player->objectName()).arg(num), ".", objectName());
                    if (!c) continue;
                    x = c->subcardsLength();
                } else {
                    if (!p->askForSkillInvoke(this, player)) continue;
                    p->drawCards(1 - p->getHandcardNum());
                    x = 1;
                }
                if (x == 0) continue;

                Slash *slash = new Slash(Card::NoSuit, 0);
                slash->setSkillName("_tenyearsigong");
                slash->deleteLater();
                room->setCardFlag(slash, "tenyearsigong_useFrom_" + p->objectName());
                if (x != 1)
                    room->setCardFlag(slash, "tenyearsigong_jinkNum_" + QString::number(x));
                if (p->canSlash(player, slash, false))
                    room->useCard(CardUseStruct(slash, p, player));
            }
        } else if (event == DamageDone){
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.card || !damage.card->isKindOf("Slash")) return false;
            if (damage.card->getSkillName() == objectName() || damage.card->hasFlag("tenyearsigong_used_slash")) {
                QString name = QString();
                foreach (QString flag, damage.card->getFlags()) {
                    if (!flag.startsWith("tenyearsigong_useFrom_")) continue;
                    QStringList flags = flag.split("_");
                    if (flags.length() != 3) continue;
                    name = flags.last();
                    break;
                }
                if (name.isEmpty()) return false;
                ServerPlayer *from = room->findChild<ServerPlayer *>(name);
                if (from && from->isAlive())
                    room->setPlayerMark(from, "tenyearsigongWuxiao_lun", 1);
            }
        } else if (event == ConfirmDamage) {
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.card || !damage.card->isKindOf("Slash")) return false;
            if (damage.card->getSkillName() == objectName() || damage.card->hasFlag("tenyearsigong_used_slash")) {
                damage.damage++;
                data = QVariant::fromValue(damage);
            }
        } else if (event == CardEffected) {
            CardEffectStruct effect = data.value<CardEffectStruct>();
            if (!effect.card->isKindOf("Slash")) return false;
            QString x_str = QString();
            foreach (QString flag, effect.card->getFlags()) {
                if (!flag.startsWith("tenyearsigong_jinkNum_")) continue;
                QStringList flags = flag.split("_");
                if (flags.length() != 3) continue;
                x_str = flags.last();
                break;
            }
            if (x_str.isEmpty()) return false;
            bool ok;
            int x = x_str.toInt(&ok);
            if (ok) {
                effect.offset_num = x;
                data = QVariant::fromValue(effect);
            }
        }
        return false;
    }
};

class TenyearSigongRecord : public TriggerSkill
{
public:
    TenyearSigongRecord() : TriggerSkill("#tenyearsigong")
    {
        events << PreCardUsed << PreCardResponded;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    int getPriority(TriggerEvent) const
    {
        return 5;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *, QVariant &data) const
    {
        if (!room->hasCurrent()) return false;
        ServerPlayer *current = room->getCurrent();

        ServerPlayer *who = NULL;
        const Card *c = NULL;

        if (event == CardUsed) {
            CardUseStruct use = data.value<CardUseStruct>();
            //if (use.card->isKindOf("SkillCard")) return false;
            who = use.who;
            c = use.whocard;
        } else {
            CardResponseStruct res = data.value<CardResponseStruct>();
            if (res.m_isRetrial) return false;  //不加改判会崩，不知为啥
            //if (res.m_card->isKindOf("SkillCard")) return false;
            who = res.m_who;
            c = res.m_toCard;
        }

        if (!who || !c || current != who || room->getCardUser(c) != who || c->isKindOf("SkillCard")) return false;
        room->setPlayerMark(who, "tenyearsigong_xiangying-Clear", 1);
        return false;
    }
};



class Haochong : public TriggerSkill
{
public:
    Haochong() : TriggerSkill("haochong")
    {
        events << CardFinished;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.card->isKindOf("SkillCard")) return false;
        int hand = player->getHandcardNum(), max = player->getMaxCards();
        if (hand < max) {
            if (!player->askForSkillInvoke(this, QString("haochong:%1").arg(max - hand))) return false;
            player->peiyin(this);
            hand = player->getHandcardNum();
            max = player->getMaxCards();
            player->drawCards(qMin(5, max - hand), objectName());
            room->addMaxCards(player, -1, false);
        } else if (hand > max) {
            if (!room->askForDiscard(player, objectName(), hand - max, hand - max, true, false,
                            QString("@haochong-discard:%1").arg(hand - max), ".", objectName())) return false;
            room->addMaxCards(player, 1, false);
        }
        return false;
    }
};

class Jinjin : public TriggerSkill
{
public:
    Jinjin() : TriggerSkill("jinjin")
    {
        events << Damage << Damaged;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!room->hasCurrent() || player->getMark("jinjinUsed-Clear") > 0) return false;

        int max = player->getMaxCards(), hp = player->getHp(), change = 0;
        if (!player->askForSkillInvoke(this, QString("jinjin:%1:%2").arg(max).arg(hp))) return false;
        player->peiyin(this);
        room->addPlayerMark(player, "jinjinUsed-Clear");

        max = player->getMaxCards(), hp = player->getHp();
        room->addMaxCards(player, hp - max, false);
        change = qAbs(hp - max);
        change = qMax(change, 1);

        DamageStruct damage = data.value<DamageStruct>();
        if (!damage.from || damage.from->isDead()) return false;

        if (damage.from->isNude()) {
            player->drawCards(change, objectName());
            return false;
        }

        int discard = 0;
        damage.from->tag["JinjinData"] = data;
        const Card *c = room->askForDiscard(damage.from, objectName(), change, 1, true, true, QString("@jinjin-discard:%1").arg(change));
        damage.from->tag.remove("JinjinData");
        if (c)
            discard = c->subcardsLength();
        player->drawCards(change - discard, objectName());
        return false;
    }
};

class Aishou : public TriggerSkill
{
public:
    Aishou() : TriggerSkill("aishou")
    {
        events << EventPhaseStart << CardsMoveOneTime << BeforeCardsMove;
        frequency = Frequent;
    }

    int getPriority(TriggerEvent triggerEvent) const
    {
        if (triggerEvent == BeforeCardsMove)
            return 0;
        return TriggerSkill::getPriority(triggerEvent);
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() == Player::Finish) {
                if (player->getMaxHp() <= 0 || !player->askForSkillInvoke(this)) return false;
                player->peiyin(this);
                QList<int> draw = room->drawCardsList(player, player->getMaxHp(), objectName());
                QList<int> hand = player->handCards();
                foreach (int id, draw) {
                    if (!hand.contains(id)) continue;
                    room->setCardTip(id, "qrasai");
                }
            } else if (player->getPhase() == Player::Start) {
                DummyCard *dummy = new DummyCard;
                foreach (int id, player->handCards()) {
                    const Card *c = Sanguosha->getCard(id);
                    if (!c->hasTip("qrasai")) continue;
                    room->setCardTip(id, "-qrasai");
                    if (player->canDiscard(player, id))
                        dummy->addSubcard(id);
                }
                if (dummy->subcardsLength() > 0) {  //有隘但是不能弃置，应该展示，这里偷懒
                    room->sendCompulsoryTriggerLog(player, this);
                    room->throwCard(dummy, objectName(), player);
                    if (dummy->subcardsLength() > player->getHp() && player->getMaxHp() < 8)
                        room->gainMaxHp(player, 1, objectName());
                }
                delete dummy;
            }
        } else if (event == BeforeCardsMove) {
            if (player->hasFlag("CurrentPlayer")) return false;
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.from == player && move.from_places.contains(Player::PlaceHand)) {
                QList<int> ids = move.card_ids;
                bool lose_ai = false;
                foreach (int id, ids) {
                    const Card *c = Sanguosha->getCard(id);
                    if (!c->hasTip("qrasai")) continue;
                    lose_ai = true;
                    break;
                }
                if (!lose_ai) return false;

                foreach (int id, player->handCards()) {
                    if (ids.contains(id)) continue;
                    const Card *c = Sanguosha->getCard(id);
                    if (c->hasTip("qrasai"))
                        return false;
                }
                player->setFlags("aishouLast");
            }
        } else {
            if (!player->hasFlag("aishouLast")) return false;
            player->setFlags("-aishouLast");
            //if (player->getMaxHp() <= 0) return false;
            room->sendCompulsoryTriggerLog(player, this);
            room->loseMaxHp(player, 1, objectName());
        }
        return false;
    }
};

class SaoweiVS :public OneCardViewAsSkill
{
public:
    SaoweiVS() :OneCardViewAsSkill("saowei")
    {
        response_pattern = "@@saowei";
    }

    bool viewFilter(const Card *to_select) const
    {
        Slash *slash = new Slash(Card::SuitToBeDecided, -1);
        slash->addSubcard(to_select);
        slash->setSkillName("saowei");
        slash->deleteLater();
        return to_select->hasTip("qrasai") && slash->isAvailable(Self);
    }

    const Card *viewAs(const Card *originalCard) const
    {
        Slash *slash = new Slash(Card::SuitToBeDecided, -1);
        slash->addSubcard(originalCard);
        slash->setSkillName("saowei");
        return slash;
    }
};

class Saowei : public TriggerSkill
{
public:
    Saowei() : TriggerSkill("saowei")
    {
        events << CardFinished;
        view_as_skill = new SaoweiVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool hasAi(ServerPlayer *player) const
    {
        foreach (const Card *c, player->getHandcards()) {
            if (c->hasTip("qrasai"))
                return true;
        }
        return false;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("Slash") || use.to.isEmpty()) return false;
        QList<ServerPlayer *> tos = use.to;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->isDead() || !p->hasSkill(this) || !hasAi(p)) continue;

            bool saowei = false;
            foreach (ServerPlayer *to, tos) {
                if (to->isAlive() && to != p && p->inMyAttackRange(to)) {
                    saowei = true;
                    break;
                }
            }
            if (!saowei) continue;

            room->setPlayerFlag(p, "slashTargetFix");
            foreach (ServerPlayer *to, tos)
                room->setPlayerFlag(to, "SlashAssignee");

            if (!room->askForUseCard(p, "@@saowei", "@saowei")) {
                room->setPlayerFlag(p, "-slashTargetFix");
                foreach (ServerPlayer *to, tos)
                    room->setPlayerFlag(to, "-SlashAssignee");
            }
        }
        return false;
    }
};


class XiangshuZK : public PhaseChangeSkill
{
public:
    XiangshuZK() : PhaseChangeSkill("xiangshuzk")
    {
        waked_skills = "#xiangshuzk";
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive() && target->getPhase() == Player::Play;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (player->isDead()) break;
            if (p->isDead() || !p->hasSkill(this)) continue;
            QStringList choices;
            choices << "0" << "1" << "2" << "3" << "4" << "5" << "cancel";
            QString choice = room->askForChoice(p, objectName(), choices.join("+"), QVariant::fromValue(player));
            if (choice == "cancel") continue;

            LogMessage log;
            log.type = "#InvokeSkill";
            log.from = p;
            log.arg = objectName();
            room->sendLog(log);
            room->notifySkillInvoked(p, objectName());
            p->peiyin(this);

            if (!p->isKongcheng() && room->askForDiscard(p, objectName(), 1, 1, true, false, "@xiangshuzk-card:" + choice))
                room->addPlayerMark(player, "&xiangshuzk+#" + p->objectName() + "+" + choice + "-PlayClear", 1, QList<ServerPlayer *>() << p);
            else
                room->addPlayerMark(player, "&xiangshuzk+#" + p->objectName() + "+" + choice + "-PlayClear");
        }
        return false;
    }
};

class XiangshuZKEffect : public TriggerSkill
{
public:
    XiangshuZKEffect() : TriggerSkill("#xiangshuzk")
    {
        events << EventPhaseEnd;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive() && target->getPhase() == Player::Play;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (player->isDead()) return false;
            if (p->isDead()) continue;

            QList<int> numbers;
            foreach (QString mark, player->getMarkNames()) {
                if (!mark.startsWith("&xiangshuzk+#" + p->objectName()) || !mark.endsWith("-PlayClear") || player->getMark(mark) <= 0) continue;
                QStringList marks1 = mark.split("-");
                if (marks1.length() != 2) continue;
                QStringList marks2 = marks1.first().split("+");
                if (marks2.length() != 3) continue;
                bool ok;
                int num = marks2.last().toInt(&ok);
                if (ok)
                    numbers << num;
            }
            if (numbers.isEmpty()) continue;

            int hand = player->getHandcardNum();
            foreach (int num, numbers) {
                if (p->isDead() || player->isDead()) break;
                bool send = true;
                if (qAbs(hand - num) <= 1 && !player->isNude()) {
                    room->sendCompulsoryTriggerLog(p, "xiangshuzk", true, true);
                    send = false;
                    int id = room->askForCardChosen(p, player, "he", "xiangshuzk");
                    room->obtainCard(p, id);
                }
                if (hand == num && p->isAlive() && player->isAlive()) {
                    if (send)
                        room->sendCompulsoryTriggerLog(p, "xiangshuzk", true, true);
                    room->damage(DamageStruct("xiangshuzk", p, player));
                }
            }
        }
        return false;
    }
};






QiangzhiZHCard::QiangzhiZHCard()
{
}

bool QiangzhiZHCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    if (!targets.isEmpty() || to_select == Self) return false;
    if (3 - subcardsLength() <= 0) return true;
    int can_dis = 0;
    foreach (int id, to_select->getEquipsId()) {
        if (Self->canDiscard(to_select, id))
            can_dis++;
    }
    can_dis += to_select->getHandcardNum();
    return can_dis >= 3 - subcardsLength() && Self->canDiscard(to_select, "he");
}

void QiangzhiZHCard::onEffect(CardEffectStruct &effect) const
{
    ServerPlayer *from = effect.from, *to = effect.to;
    Room *room = from->getRoom();

    int dis_num = 3 - subcardsLength();
    if (dis_num <= 0) {
        room->damage(DamageStruct("qiangzhizh", from, to));
        return;
    }

    QList<int> cards;
    for (int i = 0; i < dis_num; ++i) {
        if (from->getCardCount()<=i) break;
        int id = room->askForCardChosen(from, to, "he", "qiangzhizh", false, Card::MethodDiscard, cards);
		if(id<0) break;
        cards << id;
    }
    room->throwCard(cards, "qiangzhizh", to, from);

    if (cards.length() >= 3)
        room->damage(DamageStruct("qiangzhizh", to, from));
}

class QiangzhiZH : public ViewAsSkill
{
public:
    QiangzhiZH() : ViewAsSkill("qiangzhizh")
    {
        waked_skills = "#qiangzhizh-fake-move";
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        return selected.length() < 3 && !Self->isJilei(to_select);
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        QiangzhiZHCard *c = new QiangzhiZHCard;
        c->addSubcards(cards);
        return c;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("QiangzhiZHCard");
    }
};

class Pitian : public TriggerSkill
{
public:
    Pitian() : TriggerSkill("pitian")
    {
        events << CardsMoveOneTime << Damaged << EventPhaseStart;
        waked_skills = "#pitian";
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() != Player::Finish) return false;
            if (player->getHandcardNum() >= player->getMaxCards()) return false;
            if (!player->askForSkillInvoke(this)) return false;
            player->peiyin(this);
            player->drawCards(qMin(5, player->getMaxCards() - player->getHandcardNum()), objectName());
            room->setPlayerMark(player, "&pitian_add", 0);
        } else {
            if (event == CardsMoveOneTime) {
                CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
                if (move.from != player) return false;
                if (!move.from_places.contains(Player::PlaceHand) && !move.from_places.contains(Player::PlaceEquip)) return false;
                if ((move.reason.m_reason & CardMoveReason::S_MASK_BASIC_REASON) != CardMoveReason::S_REASON_DISCARD) return false;
            }
            LogMessage log;
            log.type = "#PitianMaxCards";
            log.from = player;
            log.arg = objectName();
            room->sendLog(log);
            room->notifySkillInvoked(player, objectName());
            player->peiyin(this);
            room->addPlayerMark(player, "&pitian_add");
        }
        return false;
    }
};

class PitianKeep : public MaxCardsSkill
{
public:
    PitianKeep() : MaxCardsSkill("#pitian")
    {
        frequency = NotFrequent;
    }

    int getExtra(const Player *target) const
    {
        return target->getMark("&pitian_add");
    }
};



KanjiCard::KanjiCard()
{
    target_fixed = true;
}

void KanjiCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    if (source->isKongcheng()) return;
    room->showAllCards(source);
    QList<Card::Suit> suits;
    foreach (const Card *c, source->getHandcards()) {
        Card::Suit suit = c->getSuit();
        if (suits.contains(suit))
            return;
        suits << suit;
    }
    source->drawCards(2, "kanji");
}

class KanjiVS : public ZeroCardViewAsSkill
{
public:
    KanjiVS() : ZeroCardViewAsSkill("kanji")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->isKongcheng() && player->usedTimes("KanjiCard") < 2;
    }

    const Card *viewAs() const
    {
        return new KanjiCard;
    }
};

class Kanji : public TriggerSkill
{
public:
    Kanji() : TriggerSkill("kanji")
    {
        events << CardsMoveOneTime << EventPhaseChanging;
        view_as_skill = new KanjiVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == CardsMoveOneTime) {
            if (!room->hasCurrent()) return false;
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.to != player || move.to_place != Player::PlaceHand || move.reason.m_reason != CardMoveReason::S_REASON_DRAW ||
                    move.reason.m_skillName != objectName() || !move.from_places.contains(Player::DrawPile)) return false;
            QList<int> hands = player->handCards(), ids = move.card_ids;
            QList<Card::Suit> suits, old_suits;
            foreach (int id, hands) {
                Card::Suit suit = Sanguosha->getCard(id)->getSuit();
                if (!suits.contains(suit))
                    suits << suit;
                if (ids.contains(id)) continue;
                if (old_suits.contains(suit)) continue;
                old_suits << suit;
            }
            if (suits.length() >= 4 && old_suits.length() < 4)
                room->setPlayerMark(player, "&kanji_skip-Clear", 1);
        } else {
            if (data.value<PhaseChangeStruct>().to != Player::Discard) return false;
            if (player->getMark("&kanji_skip-Clear") <= 0) return false;
            if (player->isSkipped(Player::Discard)) return false;
            room->sendCompulsoryTriggerLog(player, this);
            player->skip(Player::Discard);
        }
        return false;
    }
};

SP7Package::SP7Package()
    : Package("sp7")
{
    General *panghui = new General(this, "panghui", "wei", 5);
    panghui->addSkill(new Yiyong);

    General *yuejiu = new General(this, "yuejiu", "qun", 4);
    yuejiu->addSkill(new Cuijin);



    General *tenyear_zhaotongzhaoguang = new General(this, "tenyear_zhaotongzhaoguang", "shu", 4);
    tenyear_zhaotongzhaoguang->addSkill("yizan");
    tenyear_zhaotongzhaoguang->addSkill(new TenyearQingren);
    tenyear_zhaotongzhaoguang->addSkill(new TenyearQingrenRecord);
    tenyear_zhaotongzhaoguang->addSkill(new TenyearLongyuan);







    General *liupi = new General(this, "liupi", "qun", 4);
    liupi->addSkill(new Juying);
    liupi->addSkill(new JuyingClear);
    liupi->addSkill(new JuyingTargetMod);



    General *furongfuqian = new General(this, "furongfuqian", "shu", 6);
    furongfuqian->setStartHp(4);
    furongfuqian->addSkill(new TenyearXuewei);
    furongfuqian->addSkill(new TenyearXueweiEffect);
    furongfuqian->addSkill(new TenyearYuguan);

    General *tenyear_huojun = new General(this, "tenyear_huojun", "shu", 4);
    tenyear_huojun->addSkill(new TenyearGue);
    tenyear_huojun->addSkill(new TenyearSigong);
    tenyear_huojun->addSkill(new TenyearSigongRecord);




    General *qinlang = new General(this, "qinlang", "wei", 4);
    qinlang->addSkill(new Haochong);
    qinlang->addSkill(new Jinjin);

    General *qiaorui = new General(this, "qiaorui", "qun", 4);
    qiaorui->addSkill(new Aishou);
    qiaorui->addSkill(new Saowei);


    General *zhangkai = new General(this, "zhangkai", "qun", 4);
    zhangkai->addSkill(new XiangshuZK);
    zhangkai->addSkill(new XiangshuZKEffect);





    General *zhenghun = new General(this, "zhenghun", "wei", 3);
    zhenghun->addSkill(new QiangzhiZH);
    zhenghun->addSkill(new FakeMoveSkill("qiangzhizh"));
    zhenghun->addSkill(new Pitian);
    zhenghun->addSkill(new PitianKeep);

    General *xianglang = new General(this, "xianglang", "shu", 3);
    xianglang->addSkill(new Kanji);

    addMetaObject<TenyearGueCard>();
    addMetaObject<QiangzhiZHCard>();
    addMetaObject<KanjiCard>();

}

ADD_PACKAGE(SP7)