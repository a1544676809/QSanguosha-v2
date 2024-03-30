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
       log.card_str = ListI2S(ids).join("+");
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
















SP1Package::SP1Package()
: Package("sp1")
{


    General *tenyear_tangzi = new General(this, "tenyear_tangzi", "wei", 4);
    tenyear_tangzi->addSkill("tenyearxingzhao");
    tenyear_tangzi->addRelateSkill("xunxun");

    General *guanlu = new General(this, "guanlu", "wei", 3);
    guanlu->addSkill(new Tuiyan("tuiyan"));
    guanlu->addSkill(new Busuan);
    guanlu->addSkill(new Mingjie("mingjie"));
	skills << new Tuiyan("tenyeartuiyan") << new Mingjie("tenyearmingjie");



    General *heqi = new General(this, "heqi", "wu", 4);
    heqi->addSkill(new Qizhou("qizhou"));
    heqi->addSkill(new QizhouLose("qizhou"));
    heqi->addSkill(new Shanxi);
    heqi->addRelateSkill("yingzi");
    heqi->addRelateSkill("duanbing");
    related_skills.insertMulti("qizhou", "#qizhou-lose");
    related_skills.insertMulti("olqizhou", "#olqizhou-lose");
	skills << new Qizhou("olqizhou") << new QizhouLose("olqizhou");



    addMetaObject<BusuanCard>();
    addMetaObject<ShanxiCard>();

}

ADD_PACKAGE(SP1)
