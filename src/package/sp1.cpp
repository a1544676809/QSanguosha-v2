#include "sp1.h"
//#include "client.h"
//#include "general.h"
//#include "skill.h"
//#include "standard-generals.h"
#include "engine.h"
//#include "maneuvering.h"
#include "json.h"
#include "settings.h"
#include "clientplayer.h"
//#include "wrapped-card.h"
#include "room.h"
#include "roomthread.h"
#include "yjcm2013.h"


TenyearGusheCard::TenyearGusheCard() : GusheCard("tenyeargushe")
{
}

class TenyearGusheVS : public ZeroCardViewAsSkill
{
public:
    TenyearGusheVS() : ZeroCardViewAsSkill("tenyeargushe")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getMark("tenyeargushe_pindian_win-Clear") < 7 - player->getMark("&raoshe") && player->canPindian();
    }

    const Card *viewAs() const
    {
        return new TenyearGusheCard;
    }
};

class TenyearGushe : public TriggerSkill
{
public:
    TenyearGushe() : TriggerSkill("tenyeargushe")
    {
        events << MarkChanged << Pindian;
        view_as_skill = new TenyearGusheVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == MarkChanged) {
            MarkStruct mark = data.value<MarkStruct>();
            if (mark.name == "&raoshe" && player->getMark("&raoshe") >= 7 && player->hasSkill(this))
                room->killPlayer(player);
        } else {
            PindianStruct *pindian = data.value<PindianStruct *>();
            if ((pindian->from == player && pindian->from_number > pindian->to_number) ||
                    (pindian->to == player && pindian->to_number > pindian->from_number))
                room->addPlayerMark(player, "tenyeargushe_pindian_win-Clear");
        }
        return false;
    }
};

class TenyearJici : public TriggerSkill
{
public:
    TenyearJici() : TriggerSkill("tenyearjici")
    {
        events << PindianVerifying << Death;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == PindianVerifying) {
            PindianStruct *pindian = data.value<PindianStruct *>();
            QList<ServerPlayer *> pindian_players;
            pindian_players << pindian->from << pindian->to;
            room->sortByActionOrder(pindian_players);

            foreach (ServerPlayer *p, pindian_players) {
                if (p && p->isAlive() && p->hasSkill(this)) {
                    int n = p->getMark("&raoshe");
                    int number = (p == pindian->from) ? pindian->from_number : pindian->to_number;
                    if (number <= n) {
                        int num = 0;
                        if (p == pindian->from) {
                            pindian->from_number = qMin(13, pindian->from_number + n);
                            num = pindian->from_number;
                        } else {
                            pindian->to_number = qMin(13, pindian->to_number + n);
                            num = pindian->to_number;
                        }

                        LogMessage log;
                        log.type = "#TenyearJiciUp";
                        log.from = p;
                        log.arg = objectName();
                        log.arg2 = QString::number(num);
                        room->sendLog(log);
                        room->notifySkillInvoked(p, objectName());
                        room->broadcastSkillInvoke(objectName());

                        data = QVariant::fromValue(pindian);

                        QList<int> pindian_ids;
                        if (pindian->from_number >= pindian->to_number) {
                            if (room->CardInTable(pindian->from_card))
                                pindian_ids << pindian->from_card->getEffectiveId();
                            if (!pindian_ids.contains(pindian->to_card->getEffectiveId()) && room->CardInTable(pindian->to_card) &&
                                    pindian->from_number == pindian->to_number)
                                pindian_ids << pindian->to_card->getEffectiveId();
                        } else {
                            if (room->CardInTable(pindian->to_card))
                                pindian_ids << pindian->to_card->getEffectiveId();
                        }
                        if (pindian_ids.isEmpty()) continue;
                        DummyCard dummy(pindian_ids);
                        room->obtainCard(p, &dummy);
                    }
                }
            }
        } else {
            DeathStruct death = data.value<DeathStruct>();
            if (!death.who->hasSkill(this) || player != death.who) return false;
            if (!death.damage || !death.damage->from || death.damage->from->isDead()) return false;
            room->sendCompulsoryTriggerLog(death.who, objectName(), true, true);
            int mark = 7 - death.who->getMark("&raoshe");
            if (mark > 0 && death.damage->from->canDiscard(death.damage->from, "he"))
                room->askForDiscard(death.damage->from, objectName(), mark, mark, false, true);
            if (death.damage->from->isAlive())
                room->loseHp(HpLostStruct(death.damage->from, 1, objectName(), death.who));
        }
        return false;
    }
};









class Tuiyan : public PhaseChangeSkill
{
public:
    Tuiyan(const QString &tuiyan) : PhaseChangeSkill(tuiyan), tuiyan(tuiyan)
    {
        frequency = Frequent;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
       if (player->getPhase() != Player::Play) return false;
       if (!player->askForSkillInvoke(this)) return false;
       room->broadcastSkillInvoke(objectName());

       int n = 2;
       if (objectName() == "tenyeartuiyan")
           n = 3;

       QList<int> ids = room->getNCards(n, false);
       room->returnToTopDrawPile(ids);
       LogMessage log;
       log.type = "$ViewDrawPile";
       log.from = player;
       log.arg = QString::number(n);
       log.card_str = IntList2StringList(ids).join("+");
       room->sendLog(log, player);

       log.type = "#ViewDrawPile";
       room->sendLog(log, room->getOtherPlayers(player, true));

       room->fillAG(ids, player);
       room->askForAG(player, ids, true, objectName());
       room->clearAG(player);
       return false;
    }
private:
    QString tuiyan;
};

BusuanCard::BusuanCard()
{
}

void BusuanCard::onEffect(CardEffectStruct &effect) const
{
    Room *room = effect.from->getRoom();
    QStringList alllist;
    QList<int> ids;
    foreach(int id, Sanguosha->getRandomCards()) {
        const Card *c = Sanguosha->getEngineCard(id);
        if (c->isKindOf("EquipCard")) continue;
        if (alllist.contains(c->objectName())) continue;
        alllist << c->objectName();
        ids << id;
    }
    if (ids.isEmpty()) return;
    room->fillAG(ids, effect.from);
    int id = -1, id2 = -1;
    id = room->askForAG(effect.from, ids, false, "busuan");
    room->clearAG(effect.from);
    ids.removeOne(id);

    const Card *first_card = Sanguosha->getEngineCard(id);
    if (first_card->isKindOf("Slash")) {
        foreach (int id, ids) {
            if (Sanguosha->getEngineCard(id)->isKindOf("Slash"))
                ids.removeOne(id);
        }
    }

    if (!ids.isEmpty()) {
        room->fillAG(ids, effect.from);
        id2 = room->askForAG(effect.from, ids, false, "busuan");
        room->clearAG(effect.from);
    }

    QStringList list;
    QString name = first_card->objectName();
    list << name;
    QString name2 = QString();
    if (id2 >= 0) {
        name2 = Sanguosha->getEngineCard(id2)->objectName();
        list << name2;
    }
    LogMessage log;
    log.type = id2 >= 0 ? "#Busuantwo" : "#Busuanone";
    log.from = effect.from;
    log.arg = name;
    log.arg2 = name2;
    room->sendLog(log);

    if (list.isEmpty()) return;
    room->setPlayerProperty(effect.to, "busuan_names", list);
}

class BusuanVS : public ZeroCardViewAsSkill
{
public:
    BusuanVS() : ZeroCardViewAsSkill("busuan")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("BusuanCard");
    }

    const Card *viewAs() const
    {
        return new BusuanCard;
    }
};

class Busuan : public DrawCardsSkill
{
public:
    Busuan() : DrawCardsSkill("busuan")
    {
        view_as_skill = new BusuanVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    int getPriority(TriggerEvent) const
    {
        return 0;
    }

    int getDrawNum(ServerPlayer *player, int n) const
    {
        QStringList list = player->property("busuan_names").toStringList();
        if (list.isEmpty()) return n;

        Room *room = player->getRoom();
        room->setPlayerProperty(player, "busuan_names", QStringList());
        LogMessage log;
        log.type = "#BusuanEffect";
        log.from = player;
        log.arg = objectName();
        room->sendLog(log);

        DummyCard *dummy = new DummyCard();
        QList<int> all = room->getDrawPile() + room->getDiscardPile();
        foreach (QString str, list) {
            QList<int> ids;
            foreach (int id, all) {
                if (Sanguosha->getCard(id)->objectName() == str)
                    ids << id;
            }
            if (ids.isEmpty()) continue;
            int id = ids.at(qrand() % ids.length());
            dummy->addSubcard(id);
        }

        if (dummy->subcardsLength() > 0) {
            room->obtainCard(player, dummy, true);
        }
        delete dummy;
        return 0;
    }
};

class Mingjie : public TriggerSkill
{
public:
    Mingjie(const QString &mingjie) : TriggerSkill(mingjie), mingjie(mingjie)
    {
        events << EventPhaseStart << CardsMoveOneTime;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() != Player::Finish) return false;
            while (player->isAlive()) {
                if (player->isDead()) break;
                if (player->getMark(mingjie + "-Clear") > 0) break;
                if (player->getMark(mingjie + "_num-Clear") > 2) break;
                if (!player->askForSkillInvoke(this)) return false;
                room->broadcastSkillInvoke(objectName());
                player->drawCards(1, objectName(), true, true);
            }
        } else {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.reason.m_skillName == objectName() && move.to && move.to == player) {
                if (move.card_ids.length() <= 0) return false;
                room->addPlayerMark(player, mingjie + "_num-Clear", move.card_ids.length());
                foreach (int id, move.card_ids) {
                    if (!Sanguosha->getCard(id)->isBlack()) continue;
                    room->addPlayerMark(player, mingjie + "-Clear");
                    if (mingjie == "mingjie" || (mingjie == "tenyearmingjie" && player->getHp() > 1))
                        room->loseHp(HpLostStruct(player, 1, objectName(), player));
                    break;
                }
            }
        }
        return false;
    }
private:
    QString mingjie;
};

SpQianxinCard::SpQianxinCard()
{
    will_throw = false;
    handling_method = Card::MethodNone;
}

bool SpQianxinCard::targetFilter(const QList<const Player *> &targets, const Player *, const Player *) const
{
    return targets.isEmpty();
}

void SpQianxinCard::onEffect(CardEffectStruct &effect) const
{
    Room *room = effect.from->getRoom();
    int length = room->getDrawPile().length();
    int alive = room->alivePlayerCount();
    if (alive > length)
        room->swapPile();

    QVariantList list = room->getTag("spqianxin_xin").toList();
    foreach (int id, getSubcards()) {
        if (!list.contains(QVariant(id)))
            list << id;
    }
    room->setTag("spqianxin_xin", QVariant::fromValue(list));
    room->addPlayerMark(effect.to, "spspqianxin_target" + effect.from->objectName());
    foreach (ServerPlayer *p, room->getAllPlayers(true))
        room->addPlayerMark(p, "spqianxin_disabled");

    if (room->getDrawPile().length() <= alive)
        room->moveCardsToEndOfDrawpile(effect.from, getSubcards(), "spqianxin");
    else {
        QStringList choices;
        int n = 1;
        int len = room->getDrawPile().length();
        while (n * alive <= len) {
            choices << QString::number(n * alive);
            n++;
        }
        if (choices.isEmpty()) return;
        QString choice = room->askForChoice(effect.from, "spqianxin", choices.join("+"));
        room->moveCardsInToDrawpile(effect.from, this, "spqianxin", choice.toInt());
    }
}

class SpQianxinVS : public ViewAsSkill
{
public:
    SpQianxinVS() : ViewAsSkill("spqianxin")
    {
    }

    bool viewFilter(const QList<const Card *> &, const Card *to_select) const
    {
        return !to_select->isEquipped();
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("SpQianxinCard") && player->getMark("spqianxin_disabled") == 0;
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (cards.isEmpty())
            return NULL;

        SpQianxinCard *card = new SpQianxinCard;
        card->addSubcards(cards);
        return card;
    }
};

class SpQianxin : public TriggerSkill
{
public:
    SpQianxin() : TriggerSkill("spqianxin")
    {
        events << EventPhaseStart << CardsMoveOneTime << EventPhaseChanging;
        view_as_skill = new SpQianxinVS;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    int getPriority(TriggerEvent event) const
    {
        if (event == EventPhaseChanging)
            return 0;
        else
            return TriggerSkill::getPriority(event);
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() != Player::Discard) return false;
            if (player->getMark("spqianxin-Clear") <= 0) return false;
            room->setPlayerMark(player, "spqianxin-Clear", 0);
            foreach (ServerPlayer *p, room->findPlayersBySkillName(objectName())) {
                if (player->isDead()) return false;
                if (p->isDead() || !p->hasSkill(this)) continue;
                if (player->getMark("spspqianxin_target" + p->objectName()) <= 0) continue;
                if (room->getTag("spqianxin_xin").toList().isEmpty())
                    room->setPlayerMark(player, "spspqianxin_target" + p->objectName(), 0);
                QStringList choices;
                choices << "draw";
                if (player->getMaxCards() > 0)
                    choices << "maxcards";
                if (choices.isEmpty()) continue;
                room->sendCompulsoryTriggerLog(p, objectName(), true, true);
                QString choice = room->askForChoice(player, objectName(), choices.join("+"), QVariant::fromValue(p));

                LogMessage log;
                log.type = "#FumianFirstChoice";
                log.from = player;
                log.arg = "spqianxin:" + choice;
                room->sendLog(log);

                if ( choice == "draw") {
                    if (p->getHandcardNum() < 4)
                        p->drawCards(4 - p->getHandcardNum(), objectName());
                } else
                    room->addMaxCards(player, -2);
            }
        } else if (event == CardsMoveOneTime) {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (!move.from && move.from_places.contains(Player::DrawPile)) {
                QVariantList list = room->getTag("spqianxin_xin").toList();
                QList<int> ids = VariantList2IntList(list);
                foreach (int id, move.card_ids) {
                    if (ids.contains(id)) {
                        ids.removeOne(id);
                        if (move.to && move.to->isAlive() && move.to_place == Player::PlaceHand) {
                            QVariantList get = room->getTag("spqianxin_xin_get").toList();
                            if (!get.contains(QVariant(id))) {
                                get << id;
                            }
                            room->setTag("spqianxin_xin_get", QVariant::fromValue(get));
                            ServerPlayer *to = room->findPlayerByObjectName(move.to->objectName());
                            if (to && !to->isDead())
                                room->addPlayerMark(to, "spqianxin-Clear");
                        }
                    }
                }
                QVariantList new_list = IntList2VariantList(ids);
                room->setTag("spqianxin_xin", QVariant::fromValue(new_list));
                if (ids.isEmpty()) {
                    room->removeTag("spqianxin_xin");
                    foreach (ServerPlayer *p, room->getAllPlayers(true))
                        room->setPlayerMark(p, "spqianxin_disabled", 0);
                }
            }
            if (move.from && move.from->isAlive() && move.from_places.contains(Player::PlaceHand)) {
                QVariantList get = room->getTag("spqianxin_xin_get").toList();
                QList<int> ids = VariantList2IntList(get);
                ServerPlayer *from = room->findPlayerByObjectName(move.from->objectName());
                if (!from || from->isDead()) return false;
                foreach (int id, move.card_ids) {
                    if (ids.contains(id)) {
                        ids.removeOne(id);
                        room->removePlayerMark(from, "spqianxin-Clear");
                    }
                }
                QVariantList new_list = IntList2VariantList(ids);
                room->setTag("spqianxin_xin_get", QVariant::fromValue(new_list));
            }
        } else if (event == EventPhaseChanging){
            PhaseChangeStruct change = data.value<PhaseChangeStruct>();
            if (change.to != Player::NotActive) return false;
            room->removeTag("spqianxin_xin_get");
        }
        return false;
    }
};

class Zhenxing : public TriggerSkill
{
public:
    Zhenxing() : TriggerSkill("zhenxing")
    {
        events << EventPhaseStart << Damaged;
        frequency = Frequent;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() != Player::Finish) return false;
        }
        if (!player->askForSkillInvoke(this)) return false;
        room->broadcastSkillInvoke(objectName());

        QStringList choices;
        choices << "1" << "2" << "3";
        QString choice = room->askForChoice(player, objectName(), choices.join("+"), data);
        QList<int> views = room->getNCards(choice.toInt(), false);
        room->returnToTopDrawPile(views);

        LogMessage log;
        log.type = "$ViewDrawPile";
        log.from = player;
        log.arg = choice;
        log.card_str = IntList2StringList(views).join("+");
        room->sendLog(log, player);
        log.type = "#ViewDrawPile";
        room->sendLog(log, room->getOtherPlayers(player, true));

        QStringList suits, duplication;
        foreach (int id, views) {
            QString suit = Sanguosha->getCard(id)->getSuitString();
            if (!suits.contains(suit))
                suits << suit;
            else
                duplication << suit;
        }

        QList<int> enabled, disabled;
        foreach (int id, views) {
            if (duplication.contains(Sanguosha->getCard(id)->getSuitString()))
                disabled << id;
            else
                enabled << id;
        }

        if (enabled.isEmpty()) {
            room->fillAG(views, player);
            room->askForAG(player, views, true, objectName());
            room->clearAG(player);
            return false;
        }
        room->fillAG(views, player, disabled);
        if (!player->getAI() && enabled.length() == 1)
            room->getThread()->delay(1000);
        int id = room->askForAG(player, enabled, false, objectName());
        room->clearAG(player);
        room->obtainCard(player, id, false);
        return false;
    }
};












class Qizhou : public TriggerSkill
{
public:
    Qizhou(const QString &skill_name) : TriggerSkill(skill_name), skill_name(skill_name)
    {
        events << CardsMoveOneTime << EventAcquireSkill;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        bool flag = false;
        if (event == CardsMoveOneTime) {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.from && move.from == player && move.from_places.contains(Player::PlaceEquip))
                flag = true;
            if (move.to && move.to == player && move.to_place == Player::PlaceEquip)
                flag = true;
        } else {
            if (data.toString() == objectName())
                flag = true;
        }

        if (flag) {
            int n = QizhouNum(player);
			QStringList get_or_lose, skills = player->tag[skill_name + "_skills"].toStringList();
            if (n >= 1 && !player->hasSkill("mashu", true) && !skills.contains("mashu")) {
                skills << "mashu";
                player->tag[skill_name + "_skills"] = skills;
                get_or_lose << "mashu";
            }
            if (n < 1 && player->hasSkill("mashu", true) && skills.contains("mashu")) {
                skills.removeOne("mashu");
                player->tag[skill_name + "_skills"] = skills;
                get_or_lose << "-mashu";
            }
            if (n >= 2 && !player->hasSkill("yingzi", true) && !skills.contains("yingzi")) {
                skills << "yingzi";
                player->tag[skill_name + "_skills"] = skills;
                get_or_lose << "yingzi";
            }
            if (n < 2 && player->hasSkill("yingzi", true) && skills.contains("yingzi")) {
                skills.removeOne("yingzi");
                player->tag[skill_name + "_skills"] = skills;
                get_or_lose << "-yingzi";
            }
            QString duanbing = "duanbing";
            if (skill_name == "olqizhou") duanbing = "olduanbing";
            if (n >= 3 && !player->hasSkill(duanbing, true) && !skills.contains(duanbing)) {
                skills << duanbing;
                player->tag[skill_name + "_skills"] = skills;
                get_or_lose << duanbing;
            }
            if (n < 3 && player->hasSkill(duanbing, true) && skills.contains(duanbing)) {
                skills.removeOne(duanbing);
                player->tag[skill_name + "_skills"] = skills;
                get_or_lose << "-" + duanbing;
            }
            if (n >= 4 && !player->hasSkill("fenwei", true) && !skills.contains("fenwei")) {
                skills << "fenwei";
                player->tag[skill_name + "_skills"] = skills;
                int x = player->property("qizhou_fenwei_got").toInt();
                room->setPlayerProperty(player, "qizhou_fenwei_got", x + 1);
                get_or_lose << "fenwei";
            }
            if (n < 4 && player->hasSkill("fenwei", true) && skills.contains("fenwei")) {
                skills.removeOne("fenwei");
                player->tag[skill_name + "_skills"] = skills;
                get_or_lose << "-fenwei";
            }
            if (!get_or_lose.isEmpty()) {
                room->sendCompulsoryTriggerLog(player, objectName(), true, true);
                bool flag = true;
                if (player->property("qizhou_fenwei_got").toInt() > 1)
                    flag = false;
                room->handleAcquireDetachSkills(player, get_or_lose, false, flag);
            }
        }
        return false;
    }

    static int QizhouNum(ServerPlayer *player)
    {
        QStringList suits;
        foreach (const Card *c, player->getEquips()) {
            if (!suits.contains(c->getSuitString()))
                suits << c->getSuitString();
        }
        return suits.length();
    }

private:
    QString skill_name;
};

class QizhouLose : public TriggerSkill
{
public:
    QizhouLose(const QString &skill_name) : TriggerSkill("#" + skill_name + "-lose"), skill_name(skill_name)
    {
        events << EventLoseSkill;
        frequency = Compulsory;
    }
    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (data.toString() != skill_name) return false;
        QStringList new_list, skills = player->tag[skill_name + "_skills"].toStringList();
        player->tag.remove(skill_name + "_skills");
        foreach (QString str, skills) {
            if (player->hasSkill(str, true))
                new_list << "-" + str;
        }
        if (new_list.isEmpty()) return false;
        room->handleAcquireDetachSkills(player, new_list);
        return false;
    }
private:
    QString skill_name;
};

ShanxiCard::ShanxiCard()
{
    target_fixed = true;
}

void ShanxiCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    if (source->isDead()) return;
    QList<ServerPlayer *> players;
    foreach (ServerPlayer *p, room->getOtherPlayers(source)) {
        if (source->inMyAttackRange(p) && source->canDiscard(p, "he"))
            players << p;
    }
    if (players.isEmpty()) return;

    ServerPlayer *target = room->askForPlayerChosen(source, players, "shanxi", "@shanxi-choose");
    room->doAnimate(1, source->objectName(), target->objectName());
    int card_id = room->askForCardChosen(source, target, "he", "shanxi", false, Card::MethodDiscard);
    room->throwCard(card_id, target, source);

    ServerPlayer *watcher, *watched;
    if (Sanguosha->getCard(card_id)->isKindOf("Jink")) {
        watcher = source;
        watched = target;
    } else {
        watcher = target;
        watched = source;
    }
    if (!watcher || !watched || watcher->isDead() || watched->isDead()) return;
    if (watched->isKongcheng()) return;
    room->doGongxin(watcher, watched, QList<int>(), "shanxi");
}

class Shanxi : public OneCardViewAsSkill
{
public:
    Shanxi() : OneCardViewAsSkill("shanxi")
    {
        filter_pattern = "BasicCard|red";
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("ShanxiCard");
    }

    const Card *viewAs(const Card *originalCard) const
    {
        ShanxiCard *card = new ShanxiCard;
        card->addSubcard(originalCard);
        return card;
    }
};









class Lianhua : public PhaseChangeSkill
{
public:
    Lianhua() : PhaseChangeSkill("lianhua")
    {
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() == Player::Play) {
            room->setPlayerProperty(player, "danxue_red", 0);
            room->setPlayerProperty(player, "danxue_black", 0);
            player->loseAllMarks("&danxue");
        } else if (player->getPhase() == Player::Start) {
            int red = player->property("danxue_red").toInt();
            int black = player->property("danxue_black").toInt();
            int all = red + black;
            if (all <= 3) {
                room->acquireOneTurnSkills(player, "lianhua", "yingzi");
                LianhuaCard(player, "peach");
            } else {
                if (red > black) {
                    room->acquireOneTurnSkills(player, "lianhua", "tenyearguanxing");
                    LianhuaCard(player, "ex_nihilo");
                } else if (black > red) {
                    room->acquireOneTurnSkills(player, "lianhua", "zhiyan");
                    LianhuaCard(player, "snatch");
                } else if (black == red) {
                    room->acquireOneTurnSkills(player, "lianhua", "gongxin");
                    QList<int> slash, duel, get;
                    QList<int> cards = room->getDiscardPile() + room->getDrawPile();
                    foreach (int id, cards) {
                        const Card *card = Sanguosha->getCard(id);
                        if (card->isKindOf("Slash"))
                            slash << id;
                        else if (card->objectName() == "duel")
                            duel << id;
                    }
                    if (!slash.isEmpty())
                        get << slash.at(qrand() % slash.length());
                    if (!duel.isEmpty())
                        get << duel.at(qrand() % duel.length());
                    if (get.isEmpty()) return false;
                    DummyCard *dummy = new DummyCard(get);
                    room->obtainCard(player, dummy, true);
                    delete dummy;
                }
            }
        }
        return false;
    }

private:
    void LianhuaCard(ServerPlayer *player, const QString &name) const
    {
        Room *room = player->getRoom();
        QList<int> cards = room->getDiscardPile() + room->getDrawPile();
        QList<int> ids;
        foreach (int id, cards) {
            if (Sanguosha->getCard(id)->objectName() == name)
                ids << id;
        }
        if (ids.isEmpty()) return;
        int id = ids.at(qrand() % ids.length());
        room->obtainCard(player, id, true);
    }
};

class LianhuaEffect : public TriggerSkill
{
public:
    LianhuaEffect() : TriggerSkill("#lianhua-effect")
    {
        events << Damaged << EventLoseSkill;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == Damaged) {
            DamageStruct damage = data.value<DamageStruct>();
            foreach (ServerPlayer *p, room->getOtherPlayers(damage.to)) {
                if (!damage.to || damage.to->isDead()) return false;
                if (p->isDead() || !p->hasSkill("lianhua") || p->hasFlag("CurrentPlayer")) continue;
                room->sendCompulsoryTriggerLog(p, "lianhua", true, true);
                if (damage.to->isYourFriend(p)) {
                    int n = p->property("danxue_red").toInt();
                    room->setPlayerProperty(p, "danxue_red", n + 1);
                } else {
                    int n = p->property("danxue_black").toInt();
                    room->setPlayerProperty(p, "danxue_black", n + 1);
                }
                p->gainMark("&danxue");
            }
        } else {
            if (data.toString() != "lianhua") return false;
            room->setPlayerProperty(player, "danxue_red", 0);
            room->setPlayerProperty(player, "danxue_black", 0);
            player->loseAllMarks("&danxue");
        }
        return false;
    }
};

ZhafuCard::ZhafuCard()
{
}

void ZhafuCard::onEffect(CardEffectStruct &effect) const
{
    Room *room = effect.from->getRoom();
    room->doSuperLightbox(effect.from, "zhafu");
    room->removePlayerMark(effect.from, "@zhafuMark");

    QStringList names = effect.to->property("zhafu_from").toStringList();
    if (names.contains(effect.from->objectName())) return;
    names << effect.from->objectName();
    room->setPlayerProperty(effect.to, "zhafu_from", names);
}

class ZhafuVS : public ZeroCardViewAsSkill
{
public:
    ZhafuVS() : ZeroCardViewAsSkill("zhafu")
    {
        frequency = Limited;
        limit_mark = "@zhafuMark";
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getMark("@zhafuMark") > 0;
    }

    const Card *viewAs() const
    {
        return new ZhafuCard;
    }
};

class Zhafu : public PhaseChangeSkill
{
public:
    Zhafu() : PhaseChangeSkill("zhafu")
    {
        frequency = Limited;
        limit_mark = "@zhafuMark";
        view_as_skill = new ZhafuVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Discard) return false;
        QStringList names = player->property("zhafu_from").toStringList();
        if (names.isEmpty()) return false;
        room->setPlayerProperty(player, "zhafu_from", QStringList());

        LogMessage log;
        log.type = (player->getHandcardNum() > 1) ? "#ZhafuEffect" : (!player->isKongcheng() ? "#ZhafuOne" : "#ZhafuZero");
        log.from = player;
        log.arg = objectName();
        room->sendLog(log);
        if (player->getHandcardNum() <= 1) return false;

        QList<ServerPlayer *> players;
        foreach (QString name, names) {
            ServerPlayer *from = room->findPlayerByObjectName(name);
            if (from && from->isAlive() && from->hasSkill(this))
                players << from;
        }
        if (players.isEmpty()) return false;
        room->sortByActionOrder(players);

        foreach (ServerPlayer *p, players) {
            if (p->isDead() || !p->hasSkill(this)) continue;
            if (player->getHandcardNum() <= 1) return false;
            int id = -1;
            const Card *card = room->askForCard(player, ".!", "zhafu-keep:" + p->objectName(), QVariant::fromValue(p), Card::MethodNone, p);
            if (!card) {
                card = player->getRandomHandCard();
                id = card->getEffectiveId();
            } else
                id = card->getSubcards().first();

            DummyCard *dummy = new DummyCard;
            foreach (const Card *c, player->getCards("h")) {
                if (c->getEffectiveId() != id)
                    dummy->addSubcard(c);
            }
            if (dummy->subcardsLength() > 0) {
                CardMoveReason reason(CardMoveReason::S_REASON_GIVE, player->objectName(), p->objectName(), "zhafu", QString());
                room->obtainCard(p, dummy, reason, false);
            }
            delete dummy;
        }
        return false;
    }
};

SongshuCard::SongshuCard()
{
}

bool SongshuCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && Self->canPindian(to_select);
}

void SongshuCard::onEffect(CardEffectStruct &effect) const
{
    if (!effect.from->canPindian(effect.to, false)) return;
    Room *room = effect.from->getRoom();
    bool pindian = effect.from->pindian(effect.to, "songshu");
    if (pindian) {
        int n = effect.from->usedTimes("SongshuCard");
        room->addPlayerHistory(effect.from, "SongshuCard", -n);
    } else {
        QList<ServerPlayer *> drawers;
        drawers << effect.from << effect.to;
        room->sortByActionOrder(drawers);
        room->drawCards(drawers, 2, "songshu");
    }
}

class Songshu : public ZeroCardViewAsSkill
{
public:
    Songshu() : ZeroCardViewAsSkill("songshu")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("SongshuCard") && player->canPindian();
    }

    const Card *viewAs() const
    {
        return new SongshuCard;
    }
};

class Sibian : public PhaseChangeSkill
{
public:
    Sibian() : PhaseChangeSkill("sibian")
    {
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Draw) return false;
        if (!player->askForSkillInvoke(this)) return false;
        player->peiyin(this);

        QList<int> show = room->showDrawPile(player, 4, objectName());

        int max = Sanguosha->getCard(show.first())->getNumber();
        int min = Sanguosha->getCard(show.first())->getNumber();
        foreach (int id, show) {
            int num = Sanguosha->getCard(id)->getNumber();
            if (num > max)
                max = num;
            if (num < min)
                min = num;
        }
        DummyCard *dummy = new DummyCard;
        foreach (int id, show) {
            int num = Sanguosha->getCard(id)->getNumber();
            if (num == min || num == max) {
                dummy->addSubcard(id);
                show.removeOne(id);
            }
        }
        int length = dummy->subcardsLength();
        if (length > 0)
            room->obtainCard(player, dummy, true);
        delete dummy;

        DummyCard *dum = new DummyCard;
        dum->deleteLater();
        foreach (int id, show) {
            if (room->getCardPlace(id) == Player::PlaceTable)
                dum->addSubcard(id);
        }
        if (dum->subcardsLength() <= 0) return false;

        int hand = player->getHandcardNum();
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->getHandcardNum() < hand)
                hand = p->getHandcardNum();
        }
        QList<ServerPlayer *> targets;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->getHandcardNum() == hand)
                targets << p;
        }

        if (!targets.isEmpty()) {
            room->fillAG(dum->getSubcards(), player);
            ServerPlayer *target = room->askForPlayerChosen(player, targets, objectName(), "@sibian-give", true, true);
            room->clearAG(player);

            if (target)
                room->giveCard(player, target, dum, objectName(), true);
            else {
                CardMoveReason reason(CardMoveReason::S_REASON_NATURAL_ENTER, player->objectName(), "sibian", QString());
                room->throwCard(dum, reason, NULL);
            }
        } else {
            CardMoveReason reason(CardMoveReason::S_REASON_NATURAL_ENTER, player->objectName(), "sibian", QString());
            room->throwCard(dum, reason, NULL);
        }
        return true;
    }
};




MobileFuhaiCard::MobileFuhaiCard()
{
    target_fixed = true;
}

void MobileFuhaiCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    QStringList choices;
    foreach (ServerPlayer *p, room->getOtherPlayers(source)) {
        if (p->isDead()) continue;
        QString choice = room->askForChoice(p, "mobilefuhai", "up+down");
        if (p->isAlive())
            choices << choice;
    }
    if (choices.isEmpty()) return;

    int i = 0;
    foreach (ServerPlayer *p, room->getOtherPlayers(source)) {
        if  (i > choices.length()) break;
        if (p->isDead()) continue;
        LogMessage log;
        log.type = "#ShouxiChoice";
        log.from = p;
        log.arg = "mobilefuhai:" + choices.at(i);
        room->sendLog(log);
        i++;
    }

    int draw = 1;
    while (draw < choices.length()) {
        if (choices.at(draw - 1) != choices.at(draw)) break;
        draw++;
    }
    if (draw <= 1) return;
    source->drawCards(draw, "mobilefuhai");
}

class MobileFuhai : public ZeroCardViewAsSkill
{
public:
    MobileFuhai() : ZeroCardViewAsSkill("mobilefuhai")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("MobileFuhaiCard");
    }

    const Card *viewAs() const
    {
        MobileFuhaiCard *c = new MobileFuhaiCard;
        return c;
    }
};


SP1Package::SP1Package()
: Package("sp1")
{

    General *tenyear_wanglang = new General(this, "tenyear_wanglang", "wei", 3);
    tenyear_wanglang->addSkill(new TenyearGushe);
    tenyear_wanglang->addSkill(new TenyearJici);





    General *tenyear_tangzi = new General(this, "tenyear_tangzi", "wei", 4);
    tenyear_tangzi->addSkill("tenyearxingzhao");
    tenyear_tangzi->addRelateSkill("xunxun");






    General *guanlu = new General(this, "guanlu", "wei", 3);
    guanlu->addSkill(new Tuiyan("tuiyan"));
    guanlu->addSkill(new Busuan);
    guanlu->addSkill(new Mingjie("mingjie"));

    General *tenyear_guanlu = new General(this, "tenyear_guanlu", "wei", 3);
    tenyear_guanlu->addSkill(new Tuiyan("tenyeartuiyan"));
    tenyear_guanlu->addSkill("busuan");
    tenyear_guanlu->addSkill(new Mingjie("tenyearmingjie"));

    General *zhanggong = new General(this, "zhanggong", "wei", 3);
    zhanggong->addSkill(new SpQianxin);
    zhanggong->addSkill(new Zhenxing);











    General *tenyear_hujinding = new General(this, "tenyear_hujinding", "shu", 6, false, false, false, 3);
    tenyear_hujinding->addSkill("tenyeardeshi");
    tenyear_hujinding->addSkill("tenyearwuyuan");
    tenyear_hujinding->addSkill("huaizi");




    General *heqi = new General(this, "heqi", "wu", 4);
    heqi->addSkill(new Qizhou("qizhou"));
    heqi->addSkill(new QizhouLose("qizhou"));
    heqi->addSkill(new Shanxi);
    heqi->addRelateSkill("yingzi");
    heqi->addRelateSkill("duanbing");
    related_skills.insertMulti("qizhou", "#qizhou-lose");

    related_skills.insertMulti("olqizhou", "#olqizhou-lose");
	skills << new Qizhou("olqizhou") << new QizhouLose("olqizhou");









    General *gexuan = new General(this, "gexuan", "wu", 3);
    gexuan->addSkill(new Lianhua);
    gexuan->addSkill(new LianhuaEffect);
    gexuan->addSkill(new Zhafu);
    related_skills.insertMulti("lianhua", "#lianhua-effect");

    General *zhangwen = new General(this, "zhangwen", "wu", 3);
    zhangwen->addSkill(new Songshu);
    zhangwen->addSkill(new Sibian);




    General *mobile_weiwenzhugezhi = new General(this, "mobile_weiwenzhugezhi", "wu", 4);
    mobile_weiwenzhugezhi->addSkill(new MobileFuhai);


    addMetaObject<TenyearGusheCard>();
    addMetaObject<BusuanCard>();
    addMetaObject<SpQianxinCard>();
    addMetaObject<ShanxiCard>();
    addMetaObject<ZhafuCard>();
    addMetaObject<SongshuCard>();
    addMetaObject<MobileFuhaiCard>();

}

ADD_PACKAGE(SP1)
