#include "sp6.h"
#include "settings.h"
#include "skill.h"
#include "standard.h"
#include "client.h"
#include "clientplayer.h"
#include "clientstruct.h"
#include "engine.h"
#include "maneuvering.h"
#include "util.h"
#include "wrapped-card.h"
#include "room.h"
#include "roomthread.h"
#include "json.h"
#include "wind.h"

QianlongCard::QianlongCard()
{
    mute = true;
    handling_method = Card::MethodNone;
    will_throw = false;
    target_fixed = true;
}

void QianlongCard::onUse(Room *room, const CardUseStruct &use) const
{
    room->obtainCard(use.from, this, true);
}

class QianlongVS : public ViewAsSkill
{
public:
    QianlongVS() : ViewAsSkill("qianlong")
    {
        expand_pile = "#qianlong";
        response_pattern = "@@qianlong";
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        int losehp = Self->getLostHp();
        return selected.length() < losehp && Self->getPile("#qianlong").contains(to_select->getEffectiveId());
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (cards.isEmpty()) return NULL;

        QianlongCard *c = new QianlongCard;
        c->addSubcards(cards);
        return c;
    }
};

class Qianlong : public MasochismSkill
{
public:
    Qianlong() : MasochismSkill("qianlong")
    {
        view_as_skill = new QianlongVS;
    }

    void onDamaged(ServerPlayer *player, const DamageStruct &) const
    {
        if (!player->askForSkillInvoke(this)) return;
        player->peiyin(this);

        Room *room = player->getRoom();
        QList<int> shows = room->showDrawPile(player, 3, objectName(), false);
        room->fillAG(shows);

        int losehp = player->getLostHp();
        if (losehp <= 0) {
            room->askForGuanxing(player, shows, Room::GuanxingDownOnly);
            room->clearAG();
            return;
        }

        room->notifyMoveToPile(player, shows, objectName(), Player::DrawPile, true);
        const Card *c = room->askForUseCard(player, "@@qianlong", "@qianlong:" + QString::number(losehp));
        room->notifyMoveToPile(player, shows, objectName(), Player::DrawPile, false);

        if (c) {
            foreach (int id, c->getSubcards())
                shows.removeOne(id);
        }

        room->clearAG();
        if (!shows.isEmpty() && player->isAlive())
            room->askForGuanxing(player, shows, Room::GuanxingDownOnly);
    }
};

class Fensi : public PhaseChangeSkill
{
public:
    Fensi() : PhaseChangeSkill("fensi")
    {
        frequency = Compulsory;
    }

    bool onPhaseChange(ServerPlayer *player) const
    {
        if (player->getPhase() != Player::Start) return false;

        Room *room = player->getRoom();
        QList<ServerPlayer *> targets;
        int hp = player->getHp();
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            if (p->getHp() >= hp)
                targets << p;
        }
        if (targets.isEmpty()) return false;

        ServerPlayer *t = room->askForPlayerChosen(player, targets, objectName(), "@fensi-damage", false, true);
        player->peiyin(this);
        room->damage(DamageStruct(objectName(), player, t));

        if (t->isAlive() && player->isAlive() && t != player) {
            Slash *slash = new Slash(Card::NoSuit, 0);
            slash->deleteLater();
            room->setCardFlag(slash, "YUANBEN");
            slash->setSkillName("_fensi");
            if (t->canSlash(player, slash, false))
                room->useCard(CardUseStruct(slash, t, player), true);
        }
        return false;
    }
};

class JuetaoVS : public ZeroCardViewAsSkill
{
public:
    JuetaoVS() : ZeroCardViewAsSkill("juetao")
    {
        response_pattern = "@@juetao!";
    }

    const Card *viewAs() const
    {
        int id = Self->getMark("juetao_card_id") - 1;
        if (id < 0) return NULL;
        return Sanguosha->getCard(id);
    }
};

class Juetao : public PhaseChangeSkill
{
public:
    Juetao() : PhaseChangeSkill("juetao")
    {
        frequency = Limited;
        limit_mark = "@juetaoMark";
        view_as_skill = new JuetaoVS;
    }

    bool onPhaseChange(ServerPlayer *player) const
    {
        Room *room = player->getRoom();
        if (player->getPhase() != Player::Play || player->getMark("@juetaoMark") <= 0 ||
                player->getHp() != 1 || room->getDrawPile().isEmpty()) return false;

        ServerPlayer *t = room->askForPlayerChosen(player, room->getAlivePlayers(), objectName(), "@juetao-use", true, true);
        if (!t) return false;
        player->peiyin(this);

        room->doSuperLightbox("caomao", objectName());
        room->removePlayerMark(player, "@juetaoMark");

        room->setPlayerMark(player, "juetao_buff", 1);
        room->setPlayerMark(t, "juetao_buff", 1);

        try {
            while (player->isAlive()) {
                int id = room->getDrawPile().last();
                QList<int> list;
                list << id;
                room->fillAG(list, player);

                const Card *card = Sanguosha->getCard(id);
                room->setCardFlag(card, "juetao_card");

                if (!player->canUse(card)) {
                    room->getThread()->delay();
                    room->clearAG(player);
                    break;
                }

                if (card->targetFixed()) {
                    room->clearAG(player);
                    room->useCard(CardUseStruct(card, player, player), true);
                } else {
                    room->setPlayerMark(player, "juetao_card_id", id + 1);
                    if (!room->askForUseCard(player, "@@juetao!", "@juetao:" + card->objectName())) {
                        room->clearAG(player);
                        QList<ServerPlayer *> players;
                        foreach (ServerPlayer *p, room->getAllPlayers()) {
                            if ((card->isKindOf("Slash") && player->canSlash(p, card)) || (!card->isKindOf("Slash") && player->canUse(card, p, true)))
                                players << p;
                        }
                        if (players.isEmpty()) break;
                        ServerPlayer *to = players.at(qrand() % players.length());
                        room->useCard(CardUseStruct(card, player, to), true);
                    } else
                        room->clearAG(player);
                }
            }
        }
        catch (TriggerEvent triggerEvent) {
            if (triggerEvent == TurnBroken || triggerEvent == StageChange) {
                room->setPlayerMark(player, "juetao_buff", 0);
                room->setPlayerMark(t, "juetao_buff", 0);
            }
            throw triggerEvent;
        }

        room->setPlayerMark(player, "juetao_buff", 0);
        room->setPlayerMark(t, "juetao_buff", 0);

        return false;
    }
};

class JuetaoPro : public ProhibitSkill
{
public:
    JuetaoPro() : ProhibitSkill("#juetao")
    {
    }

    bool isProhibited(const Player *, const Player *to, const Card *card, const QList<const Player *> &) const
    {
        return card->hasFlag("juetao_card") && to->getMark("juetao_buff") <= 0;
    }
};

class Zhushi : public TriggerSkill
{
public:
    Zhushi() : TriggerSkill("zhushi$")
    {
        events << HpRecover;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive() && target->getKingdom() == "wei";
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (!room->hasCurrent() || player != room->getCurrent()) return false;
        QList<ServerPlayer *> caomaos;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->isDead() || !p->hasLordSkill(this)) continue;
            if (p->getMark("zhushi_used_" + player->objectName() + "-Clear") > 0) continue;
            caomaos << p;
        }
        if (caomaos.isEmpty()) return false;

        QList<ServerPlayer *> drawers = room->askForPlayersChosen(player, caomaos, objectName(), 0, 999, "@zhushi-draw", false, false);
        if (drawers.isEmpty()) return false;

        foreach (ServerPlayer *p, drawers) {
            QString name = objectName();
            if (p->isWeidi())
                name = "weidi";
            LogMessage log;
            log.type = "#InvokeOthersSkill";
            log.from = player;
            log.arg = name;
            log.to << p;
            room->sendLog(log);
            room->notifySkillInvoked(p, name);
            p->peiyin(name);
            room->doAnimate(1, player->objectName(), p->objectName());
            room->addPlayerMark(p, "zhushi_used_" + player->objectName() + "-Clear");
        }
        room->drawCards(drawers, 1, objectName());
        return false;
    }
};

XiaowuCard::XiaowuCard()
{
    target_fixed = true;
    //mute = true;
}

void XiaowuCard::onUse(Room *room, const CardUseStruct &use) const
{
    ServerPlayer *source = use.from;

    QStringList choices;
    ServerPlayer *next = source->getNextAlive(), *last = source->getNextAlive(room->alivePlayerCount() - 1), *start, *end;
    choices << "shangjia";
    if (next != last)
        choices << "xiajia";
    QString choice = room->askForChoice(source, "xiaowu", choices.join("+"));
    start = choice == "shangjia" ? last : next;
    end = room->askForPlayerChosen(source, room->getOtherPlayers(start), "xiaowu", "@xiaowu-end", false, false);

    QList<ServerPlayer *> players;
    players << start;
    while (start != end) {
        ServerPlayer *next = start->getNextAlive();
        players << next;
        start = next;
    }
    if (players.isEmpty()) return;
    //room->sortByActionOrder(players);

    RoomThread *thread = room->getThread();

    CardUseStruct new_use = use;
    new_use.to = players;
    QVariant data = QVariant::fromValue(new_use);

    thread->trigger(PreCardUsed, room, source, data);
    new_use = data.value<CardUseStruct>();

    //source->peiyin("xiaowu");

    LogMessage log;
    log.from = source;
    log.to << new_use.to;
    log.type = "#UseCard";
    log.card_str = toString();
    room->sendLog(log);

    thread->trigger(CardUsed, room, new_use.from, data);
    new_use = data.value<CardUseStruct>();
    thread->trigger(CardFinished, room, new_use.from, data);
}

void XiaowuCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const
{
    int you = 0, self = 0;
    QStringList choices;
    choices << "draw=" + source->objectName() << "selfdraw";
    QList<ServerPlayer *> players;

    foreach (ServerPlayer *p, targets) {
        if (p->isDead()) continue;
        if (source->isDead()) {
            choices.clear();
            choices << "selfdraw";
        }
        QStringList tips;
        tips << "tip=" + source->objectName() + "=" + QString::number(you) + "=" + QString::number(self);

        QString choice = room->askForChoice(p, "xiaowu", choices.join("+"), QVariant::fromValue(source), tips.join("+"));
        if (choice == "selfdraw") {
            p->drawCards(1, "xiaowu");
            self++;
            players << p;
        } else {
            source->drawCards(1, "xiaowu");
            you++;
        }
    }
    if (source->isDead() || you == self) return;

    if (you > self)
        source->gainMark("&lyexwsha");
    else {
        foreach (ServerPlayer *p, players)
            room->damage(DamageStruct("xiaowu", source->isAlive() ? source : NULL, p));
    }
}

class Xiaowu : public ZeroCardViewAsSkill
{
public:
    Xiaowu() : ZeroCardViewAsSkill("xiaowu")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("XiaowuCard");
    }

    const Card *viewAs() const
    {
        return new XiaowuCard;
    }
};

class Huaping : public TriggerSkill
{
public:
    Huaping() : TriggerSkill("huaping")
    {
        events << Death;
        frequency = Limited;
        limit_mark = "@huapingMark";
        waked_skills = "shawu";
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->hasSkill(this) && target->getMark("@huapingMark") > 0;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DeathStruct death = data.value<DeathStruct>();
        if (!death.who) return false;

        if (death.who != player) {
            if (!player->askForSkillInvoke(this, death.who)) return false;
            player->peiyin(this);
            room->doSuperLightbox("laiyinger", "huaping");
            room->removePlayerMark(player, "@huapingMark");

            QStringList skills;
            foreach (const Skill *sk, death.who->getVisibleSkillList()) {
                if (!player->hasSkill(sk, true) && !sk->inherits("SPConvertSkill") && !sk->isAttachedLordSkill() &&
                        !skills.contains(sk->objectName()))
                    skills << sk->objectName();
            }
            room->handleAcquireDetachSkills(player, skills);
            room->detachSkillFromPlayer(player, "xiaowu");
            int mark = player->getMark("&lyexwsha");
            if (mark > 0) {
                player->loseAllMarks("&lyexwsha");
                player->drawCards(mark, objectName());
            }
        } else {
            if (player->tag["HuapingInvoke"].toBool()) return false;
            ServerPlayer *t = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@huaping-target", true, true);
            if (!t) return false;
            player->peiyin(this);
            room->doSuperLightbox("laiyinger", "huaping");
            room->removePlayerMark(player, "@huapingMark");
            room->acquireSkill(t, "shawu");
            int mark = player->getMark("&lyexwsha");
            if (mark > 0)
                t->gainMark("&lyexwsha", mark);
        }
        return false;
    }
};

class HuapingInvoke : public TriggerSkill
{
public:
    HuapingInvoke() : TriggerSkill("#huaping")
    {
        events << ChoiceMade;
        frequency = Limited;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent, Room *, ServerPlayer *player, QVariant &data) const
    {
        if (data.toString().isEmpty()) return false;
        QStringList invoke = data.toString().split(":");
        if (invoke[1] == "skillInvoke") {
            if (invoke[2] == "huaping" && invoke.last() == "yes")
                player->tag["HuapingInvoke"] = true;
        } else if (invoke[1] == "playerChosen") {
            if (invoke[2] == "huaping")
                player->tag["HuapingInvoke"] = true;
        }
        return false;
    }
};

ShawuCard::ShawuCard()
{
    target_fixed = true;
}

void ShawuCard::use(Room *, ServerPlayer *, QList<ServerPlayer *> &) const
{
}

class ShawuVS : public ViewAsSkill
{
public:
    ShawuVS() : ViewAsSkill("shawu")
    {
        response_pattern = "@@shawu";
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        if (to_select->isEquipped()) return false;
        return selected.length() < 2 && !Self->isJilei(to_select);
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (Self->getMark("&lyexwsha") <= 0 && cards.isEmpty()) return NULL;
        if (cards.isEmpty())
            return new ShawuCard;

        if (cards.length() != 2) return NULL;
        ShawuCard *card = new ShawuCard;
        card->addSubcards(cards);
        return card;
    }
};

class Shawu : public TriggerSkill
{
public:
    Shawu() : TriggerSkill("shawu")
    {
        events << TargetSpecified;
        view_as_skill = new ShawuVS;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("Slash")) return false;

        foreach (ServerPlayer *p, use.to) {
            if (player->isDead()) return false;
            if (player->getHandcardNum() < 2 && player->getMark("&lyexwsha") <= 0) return false;
            if (p->isDead()) continue;

            player->tag["ShawuTarget"] = QVariant::fromValue(p);
            const Card *c = room->askForUseCard(player, "@@shawu", "@shawu:" + p->objectName());
            player->tag.remove("ShawuTarget");

            if (!c) continue;

            if (c->subcardsLength() == 0)
                player->loseMark("&lyexwsha");
            room->damage(DamageStruct(objectName(), player->isAlive() ? player : NULL, p));
            if (c->subcardsLength() == 0)
                player->drawCards(2, objectName());
        }
        return false;
    }
};

class TenyearXizhen : public PhaseChangeSkill
{
public:
    TenyearXizhen() : PhaseChangeSkill("tenyearxizhen")
    {
    }

    bool onPhaseChange(ServerPlayer *player) const
    {
        if (player->getPhase() != Player::Play) return false;
        Room *room = player->getRoom();
        ServerPlayer *t = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@tenyearxizhen-target", true, true);
        if (!t) return false;
        player->peiyin(this);

        QStringList choices;

        Slash *slash = new Slash(Card::NoSuit, 0);
        slash->setSkillName("_tenyearxizhen");
        slash->deleteLater();
        if (player->canSlash(t, slash, false))
            choices << "slash=" + t->objectName();
        Duel *duel = new Duel(Card::NoSuit, 0);
        duel->setSkillName("_tenyearxizhen");
        duel->deleteLater();
        if (player->canUse(duel, t, true))
            choices << "duel=" + t->objectName();

        if (choices.isEmpty()) return false;

        QString choice = room->askForChoice(player, objectName(), choices.join("+"), QVariant::fromValue(t));

        QString name = choice.split("=").first();
        Card *c = Sanguosha->cloneCard(name);
        c->deleteLater();
        c->setSkillName("_tenyearxizhen");
        room->useCard(CardUseStruct(c, player, t));

        if (player->isAlive()) {
            room->addPlayerMark(player, "tenyearxizhen_from-PlayClear");
            QStringList target_names = player->tag["TenyearXizhenTargets"].toStringList();
            target_names << t->objectName();
            player->tag["TenyearXizhenTargets"] = target_names;
        }
        return false;
    }
};

class TenyearXizhenEffect : public TriggerSkill
{
public:
    TenyearXizhenEffect() : TriggerSkill("#tenyearxizhen")
    {
        events << CardUsed << CardResponded << EventPhaseEnd;
    }

    int getPriority(TriggerEvent triggerEvent) const
    {
        if (triggerEvent == EventPhaseEnd)
            return 0;
        return TriggerSkill::getPriority(triggerEvent);
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseEnd) {
            if (player->getPhase() != Player::Play) return false;
            player->tag.remove("TenyearXizhenTargets");
        } else {
            const Card *card = NULL, *tocard = NULL;
            ServerPlayer *who;
            if (event == CardUsed) {
                CardUseStruct use = data.value<CardUseStruct>();
                card = use.card;
                tocard = use.whocard;
                who = use.who;
            } else {
                CardResponseStruct res = data.value<CardResponseStruct>();
                card = res.m_card;
                tocard = res.m_toCard;
                who = res.m_who;
            }
            if (card == NULL || tocard == NULL || card->isKindOf("SkillCard") || tocard->isKindOf("SkillCard")) return false;
            if (!who || who->isDead() || who->getMark("tenyearxizhen_from-PlayClear") <= 0) return false;

            QStringList target_names = who->tag["TenyearXizhenTargets"].toStringList();
            QList<ServerPlayer *> targets;
            foreach (QString name, target_names) {
                ServerPlayer *p = room->findChild<ServerPlayer *>(name);
                if (!p) continue;
                targets << p;
            }
            if (targets.isEmpty()) return false;
            room->sortByActionOrder(targets);
            foreach (ServerPlayer *p, targets) {
                //if (who->isDead()) return false;
                room->sendCompulsoryTriggerLog(who, "tenyearxizhen", true, true);
                int num = 1;
                if (p->isAlive() && p->getHp() == p->getMaxHp())
                    num = 2;
                who->drawCards(num, "tenyearxizhen");
                room->recover(p, RecoverStruct(who->isAlive() ? who : NULL));
            }
        }
        return false;
    }
};

class Luochong : public TriggerSkill
{
public:
    Luochong() : TriggerSkill("luochong")
    {
        events << Damaged << EventPhaseStart;
    }

    static void changeLuochongTranslation(ServerPlayer *player)
    {
        QString chosen = player->property("SkillDescriptionRecord_luochong").toString(),
                remove = player->property("SkillDescriptionChoiceRecord1_luochong").toString();
        QStringList chosens = chosen.isEmpty() ? QStringList() : chosen.split("+"),
                removes = remove.isEmpty() ? QStringList() : remove.split("+");
        Room *room = player->getRoom();
        int type = 4;
        if (!chosens.isEmpty() && !removes.isEmpty())
            type = 3;
        if (!chosens.isEmpty() && removes.isEmpty())
            type = 1;
        if (chosens.isEmpty() && !removes.isEmpty())
            type = 2;
        room->changeTranslation(player, "luochong", type);
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() != Player::Start) return false;
        }

        QString chosen = player->property("SkillDescriptionRecord_luochong").toString(),
                remove = player->property("SkillDescriptionChoiceRecord1_luochong").toString();
        QStringList chosens = chosen.isEmpty() ? QStringList() : chosen.split("+"),
                removes = remove.isEmpty() ? QStringList() : remove.split("+");
        if (chosens.length() >= 4 || removes.length() >= 4) return false;

        QStringList choices;
        if (!chosens.contains("luochong:recover") && !removes.contains("recover")) {
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (p->isWounded()) {
                    choices << "recover";
                    break;
                }
            }
        }
        if (!chosens.contains("luochong:lose") && !removes.contains("lose"))
            choices << "lose";
        if (!chosens.contains("luochong:discard") && !removes.contains("discard")) {
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (player->canDiscard(p, "he")) {
                    choices << "discard";
                    break;
                }
            }
        }
        if (!chosens.contains("luochong:draw") && !removes.contains("draw"))
            choices << "draw";
        if (choices.isEmpty()) return false;
        choices << "cancel";

        QString choice = room->askForChoice(player, objectName(), choices.join("+"));
        if (choice.isEmpty()) return false;
        chosens << "luochong:" + choice;
        room->setPlayerProperty(player, "SkillDescriptionRecord_luochong", chosens.join("+"));

        changeLuochongTranslation(player);

        QList<ServerPlayer *> players = room->getAlivePlayers();
        if (choice == "recover") {
            players.clear();
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (p->isWounded())
                    players << p;
            }
        } else if (choice == "discard") {
            players.clear();
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (player->canDiscard(p, "he"))
                    players << p;
            }
        } else if (choice == "lose")
            players = room->getOtherPlayers(player);
        if (players.isEmpty()) return false;

        ServerPlayer *t = room->askForPlayerChosen(player, players, objectName(), "@luochong-" + choice, false, true);
        if (choice == "recover")
            room->recover(t, RecoverStruct(player));
        else if (choice == "lose")
            room->loseHp(HpLostStruct(t, 1, "luochong", player));
        else if (choice == "draw")
            t->drawCards(2, objectName());
        else {
            int ad = Config.AIDelay;
            Config.AIDelay = 0;
            QList<Player::Place> orig_places;
            QList<int> cards;
            t->setFlags("luochong_InTempMoving");
            for (int i = 0; i < 2; ++i) {
                if (!player->canDiscard(t, "he")) break;
                int id = room->askForCardChosen(player, t, "he", objectName(), false, Card::MethodDiscard, QList<int>(), i != 0);
                if (id < 0) break;
                Player::Place place = room->getCardPlace(id);
                orig_places << place;
                cards << id;
                t->addToPile("#luochong", id, false);
            }
            for (int i = 0; i < orig_places.length(); ++i)
                room->moveCardTo(Sanguosha->getCard(cards.value(i)), t, orig_places.value(i), false);
            t->setFlags("-luochong_InTempMoving");
            Config.AIDelay = ad;
            if (!cards.isEmpty()) {
                DummyCard dummy(cards);
                room->throwCard(&dummy, t, player);
            }
        }
        return false;
    }
};

class LuochongClear : public TriggerSkill
{
public:
    LuochongClear() : TriggerSkill("#luochong")
    {
        events << RoundStart;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        room->setPlayerProperty(player, "SkillDescriptionRecord_luochong", QString());
        Luochong::changeLuochongTranslation(player);
        return false;
    }
};

class Aicheng : public TriggerSkill
{
public:
    Aicheng() : TriggerSkill("aicheng")
    {
        events << Dying;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DyingStruct dy = data.value<DyingStruct>();
        if (dy.who != player || !player->hasSkill("luochong", true)) return false;

        QString chosen = player->property("SkillDescriptionRecord_luochong").toString(),
                remove = player->property("SkillDescriptionChoiceRecord1_luochong").toString();
        QStringList chosens = chosen.isEmpty() ? QStringList() : chosen.split("+"),
                removes = remove.isEmpty() ? QStringList() : remove.split("+");
        if (chosens.length() >= 4 || removes.length() >= 4) return false;

        QStringList choices, all;
        all << "recover" << "lose" << "discard" << "draw";
        foreach (QString str, all) {
            if (!removes.contains(str))
                choices << str;
        }
        if (choices.isEmpty()) return false;

        room->sendCompulsoryTriggerLog(player, this);

        int num = qMin(1, player->getMaxHp()) - player->getHp();
        room->recover(player, RecoverStruct(player, NULL, num));

        QString choice = room->askForChoice(player, objectName(), choices.join("+"));
        removes << choice;
        room->setPlayerProperty(player, "SkillDescriptionChoiceRecord1_luochong", removes.join("+"));

        Luochong::changeLuochongTranslation(player);

        LogMessage log;
        log.type = "#FumianFirstChoice";
        log.from = player;
        log.arg = "aicheng:" + choice;
        room->sendLog(log);
        return false;
    }
};

class Tongxie : public PhaseChangeSkill
{
public:
    Tongxie() : PhaseChangeSkill("tongxie")
    {
    }

    bool onPhaseChange(ServerPlayer *player) const
    {
        if (player->getPhase() != Player::Play) return false;
        Room *room = player->getRoom();
        QList<ServerPlayer *> targets = room->askForPlayersChosen(player, room->getAlivePlayers(), objectName(), 0, 2, "@tongxie-target", true);
        if (targets.isEmpty()) return false;

        foreach (ServerPlayer *p, targets)
            room->setPlayerMark(p, "&tongxie+#" + player->objectName(), 1);

        if (targets.length() == 1)
            targets.first()->drawCards(1, objectName());
        else {
            ServerPlayer *first = targets.first(), *last = targets.last();
            if (first->getHandcardNum() < last->getHandcardNum())
                first->drawCards(1, objectName());
            else if (first->getHandcardNum() > last->getHandcardNum())
                last->drawCards(1, objectName());
        }
        return false;
    }
};

class TongxieEffect : public TriggerSkill
{
public:
    TongxieEffect() : TriggerSkill("#tongxie")
    {
        events << CardFinished << DamageInflicted << EventPhaseStart << Death;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    QList<ServerPlayer *> getTongxieSources(ServerPlayer *player) const
    {
        QList<ServerPlayer *> sources;
        Room *room = player->getRoom();
        foreach (QString mark, player->getMarkNames()) {
            if (!mark.startsWith("&tongxie+#") || player->getMark(mark) <= 0) continue;
            QStringList marks = mark.split("#");
            if (marks.length() != 2) continue;
            ServerPlayer *p = room->findChild<ServerPlayer *>(marks.last());
            if (p)
                sources << p;
        }
        room->sortByActionOrder(sources);
        return sources;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() != Player::RoundStart) return false;
            foreach (ServerPlayer *p, room->getAllPlayers(true))
                room->setPlayerMark(p, "&tongxie+#" + player->objectName(), 0);
        } else if (event == Death) {
            ServerPlayer *who = data.value<DeathStruct>().who;
            if (!who || who != player) return false;
            foreach (ServerPlayer *p, room->getAllPlayers(true))
                room->setPlayerMark(p, "&tongxie+#" + who->objectName(), 0);
        } else if (event == CardFinished) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card->isKindOf("Slash") || use.to.length() != 1 || use.card->hasFlag("tongxie_slash")) return false;
            QList<ServerPlayer *> sources = getTongxieSources(player);
            if (sources.isEmpty()) return false;
            ServerPlayer *to = use.to.first();
            foreach (ServerPlayer *p, sources) {
                //if (p->isDead()) continue;
                foreach (ServerPlayer *q, room->getAllPlayers()) {
                    if (q == player || q->isDead() || q->getMark("&tongxie+#" + p->objectName()) <= 0 || !q->canSlash(to, false)) continue;
                    if (!room->askForUseSlashTo(q, to, "@tongxie-slash:" + to->objectName(), false, false, true, p, NULL, "tongxie_slash")) continue;
                }
            }
        } else {
            QList<ServerPlayer *> sources = getTongxieSources(player);
            if (sources.isEmpty()) return false;
            DamageStruct damage = data.value<DamageStruct>();
            int d = damage.damage;
            QString prompt = QString("tongxieprevent:%1::%2").arg(player->objectName()).arg(d);
            foreach (ServerPlayer *p, sources) {
                //if (p->isDead()) continue;
                foreach (ServerPlayer *q, room->getAllPlayers()) {
                    if (q == player || q->isDead() || q->getMark("&tongxie+#" + p->objectName()) <= 0 || q->getMark("tongxie_losehp-Clear") > 0) continue;
                    if (!q->askForSkillInvoke("tongxieprevent", prompt, false)) continue;
                    LogMessage log;
                    log.from = q;
                    log.to << p;
                    log.type = "#InvokeOthersSkill";
                    log.arg = "tongxie";
                    room->sendLog(log);
                    room->notifySkillInvoked(p, "tongxie");
                    p->peiyin("tongxie");
                    room->loseHp(HpLostStruct(q, 1, "tongxie", p));
                    return true;
                }
            }
        }
        return false;
    }
};

class TongxieRecord : public TriggerSkill
{
public:
    TongxieRecord() : TriggerSkill("#tongxie-record")
    {
        events << HpLost;
        global = true;
    }

    int getPriority(TriggerEvent) const
    {
        return 5;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (!room->hasCurrent()) return false;
        room->addPlayerMark(player, "tongxie_losehp-Clear", 1);
        return false;
    }
};

class TongxieTargetMod : public TargetModSkill
{
public:
    TongxieTargetMod() : TargetModSkill("#tongxie-target")
    {
        frequency = NotFrequent;
    }

    int getResidueNum(const Player *, const Card *card, const Player *) const
    {
        if (card->hasFlag("tongxie_slash"))
            return 1000;
        else
            return 0;
    }

    int getDistanceLimit(const Player *, const Card *card, const Player *) const
    {
        if (card->hasFlag("tongxie_slash"))
            return 1000;
        else
            return 0;
    }
};

FupingCard::FupingCard()
{
    mute = true;
    will_throw = false;
    handling_method = Card::MethodNone;
}

bool FupingCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
        const Card *card = NULL;
        if (!user_string.isEmpty())
            card = Sanguosha->cloneCard(user_string.split("+").first());
        return card && card->targetFilter(targets, to_select, Self) && !Self->isProhibited(to_select, card, targets);
    } else if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE) {
        return false;
    }

    const Card *_card = Self->tag.value("fuping").value<const Card *>();
    if (_card == NULL)
        return false;

    Card *card = Sanguosha->cloneCard(_card);
    card->setCanRecast(false);
    card->deleteLater();
    return card && card->targetFilter(targets, to_select, Self) && !Self->isProhibited(to_select, card, targets);
}

bool FupingCard::targetFixed() const
{
    if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
        const Card *card = NULL;
        if (!user_string.isEmpty())
            card = Sanguosha->cloneCard(user_string.split("+").first());
        return card && card->targetFixed();
    } else if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE) {
        return true;
    }

    const Card *_card = Self->tag.value("fuping").value<const Card *>();
    if (_card == NULL)
        return false;

    Card *card = Sanguosha->cloneCard(_card);
    card->setCanRecast(false);
    card->deleteLater();
    return card && card->targetFixed();
}

bool FupingCard::targetsFeasible(const QList<const Player *> &targets, const Player *Self) const
{
    if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
        const Card *card = NULL;
        if (!user_string.isEmpty())
            card = Sanguosha->cloneCard(user_string.split("+").first());
        return card && card->targetsFeasible(targets, Self);
    } else if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE) {
        return true;
    }

    const Card *_card = Self->tag.value("fuping").value<const Card *>();
    if (_card == NULL)
        return false;

    Card *card = Sanguosha->cloneCard(_card);
    card->setCanRecast(false);
    card->deleteLater();
    return card && card->targetsFeasible(targets, Self);
}

const Card *FupingCard::validate(CardUseStruct &card_use) const
{
    ServerPlayer *source = card_use.from;
    Room *room = source->getRoom();

    QString record = source->property("SkillDescriptionRecord_fuping").toString();
    QStringList records = record.isEmpty() ? QStringList() : record.split("+");
    if (records.isEmpty()) return NULL;

    QString to_fuping;

    if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
        QStringList to_fupings;
        QList<const Card *> cards = Sanguosha->findChildren<const Card *>();

        foreach (QString str, user_string.split(",")) {
            QStringList strs = str.split("+");
            foreach (QString strr, strs) {
                if (strr == "slash" || strr == "Slash") {
                    foreach (QString rec, records) {
                        if (rec.isEmpty()) continue;
                        Card *c = Sanguosha->cloneCard(rec);
                        if (!c) continue;
                        c->deleteLater();
                        if (c->isKindOf("Slash")) {
                            to_fupings << rec;
                            break;
                        }
                    }
                } else {
                    QString name;
                    foreach (const Card *c, cards) {
                        if (c->objectName() == strr || c->getClassName() == strr) {
                            name = c->objectName();
                            break;
                        }
                    }
                    if (name.isEmpty() || !records.contains(name)) continue;
                    to_fupings << name;
                }
            }
        }

        if (!to_fupings.isEmpty())
            to_fuping = room->askForChoice(source, "fuping_card", to_fupings.join("+"));
    } else
        to_fuping = user_string;

    if (to_fuping.isEmpty()) return NULL;

    Card *c = Sanguosha->cloneCard(to_fuping, Card::SuitToBeDecided, -1);
    if (!c) return NULL;
    c->addSubcards(subcards);
    c->deleteLater();
    c->setSkillName("fuping");
    if (source->isLocked(c) || source->getMark("fuping_guhuo_remove_" + c->objectName() + "-Clear") > 0) return NULL;
    room->addPlayerMark(source, "fuping_guhuo_remove_" + c->objectName() + "-Clear");
    return c;
}

const Card *FupingCard::validateInResponse(ServerPlayer *source) const
{
    Room *room = source->getRoom();
    QStringList to_fupings;
    QString to_fuping;
    QList<const Card *> cards = Sanguosha->findChildren<const Card *>();
    QString record = source->property("SkillDescriptionRecord_fuping").toString();
    QStringList records = record.isEmpty() ? QStringList() : record.split("+");

    foreach (QString str, user_string.split(",")) {
        QStringList strs = str.split("+");
        foreach (QString strr, strs) {
            if (strr == "slash" || strr == "Slash") {
                foreach (QString rec, records) {
                    if (rec.isEmpty()) continue;
                    Card *c = Sanguosha->cloneCard(rec);
                    if (!c) continue;
                    c->deleteLater();
                    if (c->isKindOf("Slash")) {
                        to_fupings << rec;
                        break;
                    }
                }
            } else {
                QString name;
                foreach (const Card *c, cards) {
                    if (c->objectName() == strr || c->getClassName() == strr) {
                        name = c->objectName();
                        break;
                    }
                }
                if (name.isEmpty() || !records.contains(name)) continue;
                to_fupings << name;
            }
        }
    }

    if (!to_fupings.isEmpty())
        to_fuping = room->askForChoice(source, "fuping_card", to_fupings.join("+"));

    if (to_fuping.isEmpty()) return NULL;

    Card *c = Sanguosha->cloneCard(to_fuping, Card::SuitToBeDecided, -1);
    if (!c) return NULL;
    c->addSubcards(subcards);
    c->deleteLater();
    c->setSkillName("fuping");
    Card::HandlingMethod method = Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE ?
                Card::MethodResponse : Card::MethodUse;
    if (source->isCardLimited(c, method) || source->getMark("fuping_guhuo_remove_" + c->objectName() + "-Clear") > 0) return NULL;
    room->addPlayerMark(source, "fuping_guhuo_remove_" + c->objectName() + "-Clear");
    return c;
}

class FupingVS : public OneCardViewAsSkill
{
public:
    FupingVS() : OneCardViewAsSkill("fuping")
    {
        response_or_use = true;
    }

    bool viewFilter(const Card *to_select) const
    {
        return !to_select->isKindOf("BasicCard");
    }

    bool isEnabledAtResponse(const Player *player, const QString &pattern) const
    {
        if (pattern.startsWith(".") || pattern.startsWith("@")) return false;
        if (pattern == "peach" && player->getMark("Global_PreventPeach") > 0) return false;
        QString record = player->property("SkillDescriptionRecord_fuping").toString();
        QStringList records = record.isEmpty() ? QStringList() : record.split("+");
        QStringList patterns = pattern.split("+");
        foreach (QString record, records) {
            if (player->getMark("fuping_guhuo_remove_" + record + "-Clear") > 0) continue;
            foreach (QString patt, patterns) {
                QStringList patts = patt.split(",");
                Card *c = Sanguosha->cloneCard(record);
                if (!c) continue;
                c->deleteLater();
                if (c->isKindOf("Slash") && (patts.contains("slash") || patts.contains("Slash")))
                    return true;
                else if (!c->isKindOf("Slash") && patts.contains(record))
                    return true;
            }
        }
        return false;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        QString record = player->property("SkillDescriptionRecord_fuping").toString();
        return !record.isEmpty();
    }

    bool isEnabledAtNullification(const ServerPlayer *player) const
    {
        QString record = player->property("SkillDescriptionRecord_fuping").toString();
        QStringList records = record.isEmpty() ? QStringList() : record.split("+");
        return records.contains("nullification") && player->getMark("fuping_guhuo_remove_nullification-Clear") <= 0;
    }

    const Card *viewAs(const Card *originalCard) const
    {
        if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE
            || Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
            FupingCard *card = new FupingCard;
            card->setUserString(Sanguosha->currentRoomState()->getCurrentCardUsePattern());
            card->addSubcard(originalCard);
            return card;
        }

        const Card *c = Self->tag.value("fuping").value<const Card *>();
        if (c) {
            FupingCard *card = new FupingCard;
            card->setUserString(c->objectName());
            card->addSubcard(originalCard);
            return card;
        } else
            return NULL;
    }
};

class Fuping : public TriggerSkill
{
public:
    Fuping() : TriggerSkill("fuping")
    {
        events << CardFinished << EventAcquireSkill << EventLoseSkill;
        view_as_skill = new FupingVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    QDialog *getDialog() const
    {
        return GuhuoDialog::getInstance("fuping", true, true, true, true, true, true);
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == CardFinished) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.from || !use.card || use.card->isKindOf("SkillCard")) return false;

            QString name = use.card->objectName();

            foreach (ServerPlayer *p, use.to) {
                if (p->isDead() || p == use.from || !p->hasSkill(this) || !p->hasEquipArea()) continue;
                QString record = p->property("SkillDescriptionRecord_fuping").toString();
                QStringList records = record.isEmpty() ? QStringList() : record.split("+");
                if (records.contains(name)) continue;
                if (use.card->isKindOf("Slash")) {
                    bool slash = false;
                    foreach (QString rec, records) {
                        if (rec.isEmpty()) continue;
                        Card *c = Sanguosha->cloneCard(rec);
                        if (!c) continue;
                        c->deleteLater();
                        if (c->isKindOf("Slash")) {
                            slash = true;
                            break;
                        }
                    }
                    if (slash) continue;
                }
                if (!p->askForSkillInvoke(this, "fuping:" + name)) continue;
                p->peiyin(this);

                QStringList choices;
                for (int i = 0; i < S_EQUIP_AREA_LENGTH; i++) {
                    if (p->hasEquipArea(i))
                        choices << QString::number(i);
                }
                if (choices.isEmpty()) continue;

                QString choice = room->askForChoice(p, objectName(), choices.join("+"));
                int area = choice.toInt();
                p->throwEquipArea(area);

                records << name;
                room->setPlayerProperty(p, "SkillDescriptionRecord_fuping", records.join("+"));
                room->changeTranslation(p, objectName(), 1);

                QVariant _data = "fuping_record";
                room->getThread()->trigger(EventForDiy, room, p, _data);
            }
        } else if (event == EventAcquireSkill) {
            if (data.toString() != "fuping" || player->getMark("fuping_lose_all_area") <= 0 || !player->hasSkill("fuping", true)) return false;
            room->setPlayerMark(player, "&fuping_buff", 1);
        } else {
            if (data.toString() != "fuping" || player->hasSkill("fuping", true)) return false;
            room->setPlayerMark(player, "&fuping_buff", 0);
        }
        return false;
    }
};

class FupingArea : public TriggerSkill
{
public:
    FupingArea() : TriggerSkill("#fuping")
    {
        events << ThrowEquipArea;
        global = true;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->getMark("fuping_lose_all_area") > 0) return false;
        QVariantList list = data.toList();
        foreach (QVariant area, list)
            room->setPlayerMark(player, "fuping_lose_area_" + QString::number(area.toInt()), 1);
        for (int i = 0; i < S_EQUIP_AREA_LENGTH; i++) {
            if (player->getMark("fuping_lose_area_" + QString::number(i)) <= 0)
                return false;
        }
        room->setPlayerMark(player, "fuping_lose_all_area", 1);
        if (player->hasSkill("fuping", true))
            room->setPlayerMark(player, "&fuping_buff", 1);
        return false;
    }
};

class FupingTargetMod : public TargetModSkill
{
public:
    FupingTargetMod() : TargetModSkill("#fuping-target")
    {
        frequency = NotFrequent;
        pattern = "^SkillCard";
    }

    int getDistanceLimit(const Player *from, const Card *, const Player *) const
    {
        if (from->hasSkill("fuping") && from->getMark("fuping_lose_all_area") > 0)
            return 1000;
        else
            return 0;
    }
};

WeilieCard::WeilieCard()
{
}

bool WeilieCard::targetFilter(const QList<const Player *> &targets, const Player *, const Player *) const
{
    return targets.isEmpty();
}

void WeilieCard::onUse(Room *room, const CardUseStruct &use) const
{
    room->addPlayerMark(use.from, "weilie_used_times");
    SkillCard::onUse(room, use);
}

void WeilieCard::onEffect(const CardEffectStruct &effect) const
{
    ServerPlayer *from = effect.from, *to = effect.to;
    Room *room = from->getRoom();
    room->recover(to, RecoverStruct(from));
}

class WeilieVS : public OneCardViewAsSkill
{
public:
    WeilieVS() : OneCardViewAsSkill("weilie")
    {
        filter_pattern = ".!";
    }

    const Card *viewAs(const Card *c) const
    {
        WeilieCard *card = new WeilieCard;
        card->addSubcard(c);
        return card;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getMark("weilie_used_times") < player->getMark("&weilie_time") + 1;
    }
};

class Weilie : public TriggerSkill
{
public:
    Weilie() : TriggerSkill("weilie")
    {
        events << EventForDiy;
        view_as_skill = new WeilieVS;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (data.toString() != "fuping_record") return false;
        LogMessage log;
        log.from = player;
        log.arg = objectName();
        log.type = "#WeilieLog";
        room->sendLog(log);
        room->notifySkillInvoked(player, objectName());
        player->peiyin(this);
        room->addPlayerMark(player, "&weilie_time");
        return false;
    }
};

class TenyearJinggongVS : public OneCardViewAsSkill
{
public:
    TenyearJinggongVS() : OneCardViewAsSkill("tenyearjinggong")
    {
        response_or_use = true;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return Slash::IsAvailable(player);
    }

    bool isEnabledAtResponse(const Player *, const QString &pattern) const
    {
        if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE)
            return false;
        return (pattern.contains("slash") || pattern.contains("Slash"));
    }

    bool viewFilter(const Card *to_select) const
    {
        if (to_select->getTypeId() != Card::TypeEquip) return false;
        Slash *slash = new Slash(Card::SuitToBeDecided, -1);
        slash->addSubcard(to_select);
        slash->deleteLater();
        return slash->isAvailable(Self);
    }

    const Card *viewAs(const Card *originalCard) const
    {
        Slash *slash = new Slash(originalCard->getSuit(), originalCard->getNumber());
        slash->addSubcard(originalCard);
        slash->setSkillName(objectName());
        return slash;
    }
};

class TenyearJinggong : public TriggerSkill
{
public:
    TenyearJinggong() : TriggerSkill("tenyearjinggong")
    {
        events << ConfirmDamage;
        view_as_skill = new TenyearJinggongVS;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (!damage.card || !damage.card->isKindOf("Slash")) return false;
        if (damage.card->getSkillName() == objectName() || damage.card->hasFlag("tenyearjinggong_used_slash")) {
            if (!damage.to || damage.to->isDead()) return false;
            int distance = player->distanceTo(damage.to);
            distance = qMin(3, distance);
            LogMessage log;
            log.type = "#TenyearJinggongDamage";
            log.from = player;
            log.to << damage.to;
            log.arg = objectName();
            log.arg2 = QString::number(damage.damage);
            log.arg3 = QString::number(distance);
            room->sendLog(log);
            room->notifySkillInvoked(player, objectName());
            player->peiyin(this);
            if (distance <= 0) return true;
            damage.damage = distance;
            data = QVariant::fromValue(damage);
        }
        return false;
    }
};

class TenyearJinggongTargetMod : public TargetModSkill
{
public:
    TenyearJinggongTargetMod() : TargetModSkill("#tenyearjinggong")
    {
        frequency = NotFrequent;
    }

    int getDistanceLimit(const Player *, const Card *card, const Player *) const
    {
        if (card->getSkillName() == "tenyearjinggong" || card->hasFlag("tenyearjinggong_used_slash"))
            return 1000;
        else
            return 0;
    }
};

class TenyearXiaojun : public TriggerSkill
{
public:
    TenyearXiaojun() : TriggerSkill("tenyearxiaojun")
    {
        events << TargetSpecified;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card || use.card->isKindOf("SkillCard") || use.to.length() != 1) return false;
        ServerPlayer *to = use.to.first();
        if (to == player) return false;
        if (!player->canDiscard(to, "h")) return false;
        int dis = to->getHandcardNum() / 2;
        if (dis <= 0 || !player->askForSkillInvoke(this, QString("tenyearxiaojun:%1::%2").arg(to->objectName()).arg(dis))) return false;
        player->peiyin(this);

        int ad = Config.AIDelay;
        Config.AIDelay = 0;
        QList<int> cards;
        to->setFlags("tenyearxiaojun_InTempMoving");

        for (int i = 0; i < dis; ++i) {
            if (!player->canDiscard(to, "h")) break;
            int id = room->askForCardChosen(player, to, "h", objectName(), false, Card::MethodDiscard);
            cards << id;
            to->addToPile("#tenyearxiaojun", id, false);
        }
        for (int i = 0; i < cards.length(); ++i)
            room->moveCardTo(Sanguosha->getCard(cards.value(i)), to, Player::PlaceHand, false);

        to->setFlags("-tenyearxiaojun_InTempMoving");
        Config.AIDelay = ad;

        if (cards.isEmpty()) return false;
        DummyCard dummy(cards);
        room->throwCard(&dummy, to, player);

        bool same = false;
        foreach (int id, cards) {
            if (Sanguosha->getCard(id)->getSuit() == use.card->getSuit()) {
                same = true;
                break;
            }
        }
        if (!same || player->isKongcheng()) return false;
        dis = player->getHandcardNum() / 2;
        if (dis <= 0) return false;
        room->askForDiscard(player, objectName(), dis, dis);
        return false;
    }
};

class TenyearDeshao : public TriggerSkill
{
public:
    TenyearDeshao() : TriggerSkill("tenyeardeshao")
    {
        events << TargetConfirmed;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!room->hasCurrent()) return false;
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card || use.card->isKindOf("SkillCard") || !use.card->isBlack() || !use.to.contains(player)) return false;
        if (!use.from || use.from == player) return false;
        if (player->getMark("tenyeardeshao_used-Clear") >= 2 || !player->askForSkillInvoke(this, use.from)) return false;
        room->addPlayerMark(player, "tenyeardeshao_used-Clear");
        player->peiyin(this);
        player->drawCards(1, objectName());
        if (player->isAlive() && use.from->isAlive() && player->canDiscard(use.from, "he") && use.from->getHandcardNum() >= player->getHandcardNum()) {
            int id = room->askForCardChosen(player, use.from, "he", objectName(), false, Card::MethodDiscard);
            room->throwCard(id, use.from, player);
        }
        return false;
    }
};

class TenyearMingfa : public TriggerSkill
{
public:
    TenyearMingfa() : TriggerSkill("tenyearmingfa")
    {
        events << CardFinished;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->getPhase() != Player::Play || player->getMark("tenyearmingfa_used-PlayClear") > 0) return false;
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.card->isVirtualCard() || !use.card->getSkillName().isEmpty()) return false;
        if (!use.card->isKindOf("Slash") && !use.card->isNDTrick()) return false;
        if (!room->CardInPlace(use.card, Player::DiscardPile)) return false;
        if (!player->getPile("tenyearmingfa").isEmpty()) return false;
        if (!player->askForSkillInvoke(this, "tenyearmingfa:" + use.card->objectName())) return false;
        player->peiyin(this);

        room->addPlayerMark(player, "tenyearmingfa_used-PlayClear");
        player->addToPile(objectName(), use.card);

        ServerPlayer *t = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@tenyearmingfa-target");
        room->addPlayerMark(player, "tenyearmingfa_used-PlayClear");
        room->doAnimate(1, player->objectName(), t->objectName());

        foreach (ServerPlayer *p, room->getOtherPlayers(player))
            room->setPlayerMark(p, "&tenyearmingfa+#" + player->objectName(), 0);
        room->setPlayerMark(t, "&tenyearmingfa+#" + player->objectName(), 1);

        player->tag["TenyearMingfaTarget"] = QVariant::fromValue(t);
        return false;
    }
};

class TenyearMingfaEffect : public TriggerSkill
{
public:
    TenyearMingfaEffect() : TriggerSkill("#tenyearmingfa")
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
        QList<ServerPlayer *> yanghus;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->tag["TenyearMingfaTarget"].value<ServerPlayer *>() != player) continue;
            yanghus << p;
            p->tag.remove("TenyearMingfaTarget");
        }
        foreach (ServerPlayer *p, room->getOtherPlayers(player))
            room->setPlayerMark(player, "&tenyearmingfa+#" + p->objectName(), 0);
        if (yanghus.isEmpty()) return false;

        foreach (ServerPlayer *p, yanghus) {
            if (p->isDead()) continue;
            QList<int> mingfa = p->getPile("tenyearmingfa");
            if (mingfa.isEmpty()) continue;

            const Card *card = Sanguosha->getCard(mingfa.first());
            Card *c = Sanguosha->cloneCard(card->objectName(), Card::NoSuit, 0);
            c->deleteLater();
            c->setSkillName("_tenyearmingfa");

            room->sendCompulsoryTriggerLog(p, "tenyearmingfa", true, true);

            if (player->isDead() || !p->canUse(c, player, true)) {
                DummyCard *dummy = new DummyCard(mingfa);
                CardMoveReason reason(CardMoveReason::S_REASON_NATURAL_ENTER, p->objectName(), "tenyearmingfa", QString());
                room->throwCard(dummy, reason, NULL);
                delete dummy;
                continue;
            }

            int hand = player->getHandcardNum();
            hand = qMin(hand, 5);
            hand = qMax(hand, 1);

            for (int i = 0; i < hand; i++) {
                if (p->isDead() || player->isDead() || !p->canUse(c, player, true)) break;
                room->useCard(CardUseStruct(c, p, player));
            }

            mingfa = p->getPile("tenyearmingfa");
            if (mingfa.isEmpty()) continue;
            DummyCard *dummy = new DummyCard(mingfa);
            CardMoveReason reason(CardMoveReason::S_REASON_NATURAL_ENTER, p->objectName(), "tenyearmingfa", QString());
            room->throwCard(dummy, reason, NULL);
            delete dummy;
        }
        return false;
    }
};

class TenyearMingfaDeath : public TriggerSkill
{
public:
    TenyearMingfaDeath() : TriggerSkill("#tenyearmingfa-death")
    {
        events << Death;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DeathStruct death = data.value<DeathStruct>();
        ServerPlayer *who = death.who;
        if (!who || who == player) return false;
        QList<ServerPlayer *> yanghus;
        foreach (ServerPlayer *p, room->getOtherPlayers(who)) {
            if (p->tag["TenyearMingfaTarget"].value<ServerPlayer *>() != who) continue;
            yanghus << p;
            p->tag.remove("TenyearMingfaTarget");
        }
        //foreach (ServerPlayer *p, room->getOtherPlayers(who))
            //room->setPlayerMark(who, "&tenyearmingfa+#" + p->objectName(), 0);
        if (yanghus.isEmpty()) return false;
        foreach (ServerPlayer *p, yanghus) {
            if (p->isDead()) continue;
            QList<int> mingfa = p->getPile("tenyearmingfa");
            if (mingfa.isEmpty()) continue;
            room->sendCompulsoryTriggerLog(p, "tenyearmingfa", true, true);
            DummyCard *dummy = new DummyCard(mingfa);
            CardMoveReason reason(CardMoveReason::S_REASON_NATURAL_ENTER, p->objectName(), "tenyearmingfa", QString());
            room->throwCard(dummy, reason, NULL);
            delete dummy;
        }
        return false;
    }
};

class Yuanzi : public PhaseChangeSkill
{
public:
    Yuanzi() : PhaseChangeSkill("yuanzi")
    {
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive() && target->getPhase() == Player::Start;
    }

    bool onPhaseChange(ServerPlayer *player) const
    {
        Room *room = player->getRoom();
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (player->isDead()) return false;
            if (p->isDead() || !p->hasSkill(this) || p->isKongcheng() || p->getMark("yuanzi_used_lun") > 0) continue;
            if (!p->askForSkillInvoke(this, player)) continue;
            p->peiyin(this);
            DummyCard *hand = p->wholeHandCards();
            room->giveCard(p, player, hand, objectName());
            delete hand;
            room->addPlayerMark(p, "yuanzi_used_lun");
            if (room->hasCurrent())
                room->addPlayerMark(p, "yuanzi_" + player->objectName() + "-Clear");
        }
        return false;
    }
};

class YuanziDraw : public TriggerSkill
{
public:
    YuanziDraw() : TriggerSkill("#yuanzi")
    {
        events << Damage;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (!room->hasCurrent()) return false;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (player->isDead()) return false;
            if (p->isDead()) continue;
            int mark = p->getMark("yuanzi_" + player->objectName() + "-Clear");
            if (mark <= 0) continue;
            for (int i = 0; i < mark; i++) {
                if (p->isDead() || player->isDead()) break;
                if (player->getHandcardNum() < p->getHandcardNum()) break;
                if (!p->askForSkillInvoke("yuanzi", "draw")) break;
                p->peiyin("yuanzi");
                p->drawCards(2, "yuanzi");
            }
        }
        return false;
    }
};

class Liejie : public MasochismSkill
{
public:
    Liejie() : MasochismSkill("liejie")
    {
    }

    void onDamaged(ServerPlayer *player, const DamageStruct &damage) const
    {
        Room *room = player->getRoom();
        const Card *c = room->askForDiscard(player, objectName(), 3, 1, true, true, "@liejie-discard");
        if (!c) return;
        player->drawCards(c->subcardsLength(), objectName());
        ServerPlayer *from = damage.from;
        if (!from || from->isDead() || !player->canDiscard(from, "he")) return;

        int red = 0;
        foreach (int id, c->getSubcards()) {
            if (Sanguosha->getCard(id)->isRed())
                red++;
        }
        if (red == 0) return;

        int ad = Config.AIDelay;
        Config.AIDelay = 0;

        QList<Player::Place> orig_places;
        QList<int> cards;
        from->setFlags("liejie_InTempMoving");

        for (int i = 0; i < red; ++i) {
            int id = room->askForCardChosen(player, from, "he", objectName(), false, Card::MethodDiscard, QList<int>(), true);
            if (id < 0) break;
            Player::Place place = room->getCardPlace(id);
            orig_places << place;
            cards << id;
            from->addToPile("#liejie", id, false);
        }

        for (int i = 0; i < cards.length(); ++i)
            room->moveCardTo(Sanguosha->getCard(cards.value(i)), from, orig_places.value(i), false);

        from->setFlags("-liejie_InTempMoving");
        Config.AIDelay = ad;

        if (cards.isEmpty()) return;
        DummyCard dummy(cards);
        room->throwCard(&dummy, from, player);
    }
};

class Tongli : public TriggerSkill
{
public:
    Tongli() : TriggerSkill("tongli")
    {
        events << TargetSpecified;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->getPhase() != Player::Play) return false;
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.card->isKindOf("SkillCard")) return false;

        int num = player->getMark("jingce");
        QList<Card::Suit> suits;
        foreach (const Card *c, player->getHandcards()) {
            Card::Suit suit = c->getSuit();
            if (suits.contains(suit)) continue;
            suits << suit;
        }
        int suit_num = suits.length();
        if (num != suit_num) return false;

        QString prompt = QString("tongli:%1::%2").arg(use.card->objectName()).arg(num);
        if (!player->askForSkillInvoke(this, prompt)) return false;
        player->peiyin(this);

        LogMessage log;
        log.type = "#TongliTimes";
        log.arg = use.card->objectName();
        log.arg2 = QString::number(num);
        room->sendLog(log);

        if (use.card->isKindOf("EquipCard") || use.card->isKindOf("DelayedTrick")) return false;

        if (use.card->isKindOf("Slash")) {
            for (int i = 0; i < num; i++) {
                foreach (ServerPlayer *p, use.to) {
                    if (p->isDead()) continue;
                    SlashEffectStruct se;
                    se.from = player;
                    se.slash = use.card;
                    se.to = p;
                    se.multiple = use.to.length() > 1;
                    se.nullified = use.nullified_list.contains(p->objectName()) || use.nullified_list.contains("_ALL_TARGETS");
                    se.no_respond = use.no_respond_list.contains(p->objectName()) || use.no_respond_list.contains("_ALL_TARGETS");
                    se.no_offset = use.no_offset_list.contains(p->objectName()) || use.no_offset_list.contains("_ALL_TARGETS");
                    se.nature = DamageStruct::Normal;
                    if (use.card->objectName() == "fire_slash")
                        se.nature = DamageStruct::Fire;
                    else if (use.card->objectName() == "thunder_slash")
                        se.nature = DamageStruct::Thunder;
                    else if (use.card->objectName() == "ice_slash")
                        se.nature = DamageStruct::Ice;
                    if (player->getMark("drank") > 0) {
                        room->setCardFlag(use.card, "drank");
                        use.card->setTag("drank", player->getMark("drank"));
                    }
                    se.drank = use.card->tag["drank"].toInt();
                    room->slashEffect(se);
                }
            }

        } else {
            for (int i = 0; i < num; i++)
                use.card->use(room, player, use.to);
        }
        return false;
    }
};

class Shezang : public TriggerSkill
{
public:
    Shezang() : TriggerSkill("shezang")
    {
        events << Dying;
        frequency = Frequent;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->getMark("shezang_used_lun") > 0) return false;
        DyingStruct dying = data.value<DyingStruct>();
        if (dying.who == player || player->getPhase() != Player::NotActive) {
            if (!player->askForSkillInvoke(this)) return false;
            player->peiyin(this);
            room->addPlayerMark(player, "shezang_used_lun");

            QList<int> heart, diamond, club, spade, other, ids, draw = room->getDrawPile();
            foreach (int id, draw) {
                Card::Suit suit = Sanguosha->getCard(id)->getSuit();
                if (suit == Card::Heart)
                   heart << id;
                else if (suit == Card::Diamond)
                    diamond << id;
                else if (suit == Card::Spade)
                    spade << id;
                else if (suit == Card::Club)
                    club << id;
                else
                    other << id;
            }

            if (!heart.isEmpty()) {
                int id = heart.at(qrand() % heart.length());
                ids << id;
            }
            if (!diamond.isEmpty()) {
                int id = diamond.at(qrand() % diamond.length());
                ids << id;
            }
            if (!club.isEmpty()) {
                int id = club.at(qrand() % club.length());
                ids << id;
            }
            if (!spade.isEmpty()) {
                int id = spade.at(qrand() % spade.length());
                ids << id;
            }
            if (!other.isEmpty()) {
                int id = other.at(qrand() % other.length());
                ids << id;
            }
            if (ids.isEmpty()) return false;

            DummyCard get(ids);
            room->obtainCard(player, &get);
        }
        return false;
    }
};

class Piaoping : public TriggerSkill
{
public:
    Piaoping() : TriggerSkill("piaoping")
    {
        events << CardUsed << CardResponded;
        frequency = Compulsory;
        change_skill = true;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!room->hasCurrent() || player->getMark("piaoping_wuxiao-Clear") > 0) return false;

        const Card *card = NULL;
        if (event == CardUsed)
            card = data.value<CardUseStruct>().card;
        else {
            CardResponseStruct res = data.value<CardResponseStruct>();
            if (!res.m_isUse) return false;
            card = res.m_card;
        }

        if (!card || card->isKindOf("SkillCard")) return false;

        room->sendCompulsoryTriggerLog(player, this);
        room->addPlayerMark(player, "&piaoping_trigger-Clear");

        int x = player->getMark("&piaoping_trigger-Clear");
        x = qMin(x, player->getHp());
        if (x <= 0) return false;

        int n = player->getChangeSkillState(objectName());
        if (n <= 1) {
            room->setChangeSkillState(player, objectName(), 2);
            player->drawCards(x, objectName());
        } else if (n >= 2) {
            room->setChangeSkillState(player, objectName(), 1);
            room->askForDiscard(player, objectName(), x, x, false, true);
        }
        return false;
    }
};

TuoxianCard::TuoxianCard()
{
    mute = true;
    target_fixed = true;
}

void TuoxianCard::onUse(Room *room, const CardUseStruct &use) const
{
    CardMoveReason reason(CardMoveReason::S_REASON_THROW, use.from->objectName(), QString(), "tuoxian", QString());
    room->throwCard(this, reason, use.from);
}

class TuoxianVS : public ViewAsSkill
{
public:
    TuoxianVS() : ViewAsSkill("tuoxian")
    {
        expand_pile = "#tuoxian";
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        return !Self->isJilei(to_select) && selected.length() < Self->getMark("tuoxian_discard");
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (cards.length() != Self->getMark("tuoxian_discard")) return NULL;

        TuoxianCard *c = new TuoxianCard;
        c->addSubcards(cards);
        return c;
    }

    bool isEnabledAtPlay(const Player *) const
    {
        return false;
    }

    bool isEnabledAtResponse(const Player *, const QString &pattern) const
    {
        return pattern == "@@tuoxian";
    }
};

class Tuoxian : public TriggerSkill
{
public:
    Tuoxian() : TriggerSkill("tuoxian")
    {
        events << BeforeCardsMove;
        view_as_skill = new TuoxianVS;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->getMark("&tuoxian_num") <= 0) return false;
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if ((move.reason.m_reason & CardMoveReason::S_MASK_BASIC_REASON) == CardMoveReason::S_REASON_DISCARD) {
            if (move.reason.m_skillName != "piaoping") return false;

            room->fillAG(move.card_ids, player);
            ServerPlayer *t = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@tuoxian-target", true, true);
            room->clearAG(player);
            if (!t) return false;
            player->peiyin(this);

            room->removePlayerMark(player, "&tuoxian_num");
            int x = move.card_ids.length();
            room->giveCard(player, t, move.card_ids, objectName());
            move.card_ids.clear();
            data = QVariant::fromValue(move);

            if (t->isDead()) return false;

            QList<int> judge_ids = t->getJudgingAreaID();

            try {
                room->setPlayerMark(t, "tuoxian_discard", x);
                if (!judge_ids.isEmpty())
                    room->notifyMoveToPile(t, judge_ids, objectName(), Player::PlaceDelayedTrick, true);
                const Card *c = room->askForUseCard(t, "@@tuoxian", QString("@tuoxian:%1::%2").arg(player->objectName()).arg(x),
                                -1, Card::MethodDiscard);
                room->setPlayerMark(t, "tuoxian_discard", 0);
                if (!judge_ids.isEmpty())
                    room->notifyMoveToPile(t, judge_ids, objectName(), Player::PlaceDelayedTrick, false);

                if (!c) {
                    LogMessage log;
                    log.type = "#TuoxianWuxiao";
                    log.from = player;
                    log.arg = "piaoping";
                    room->sendLog(log);
                    if (room->hasCurrent())
                        room->addPlayerMark(player, "piaoping_wuxiao-Clear");
                }
            }
            catch (TriggerEvent triggerEvent) {
                if (triggerEvent == TurnBroken || triggerEvent == StageChange) {
                    room->setPlayerMark(t, "tuoxian_discard", 0);
                    if (!judge_ids.isEmpty())
                        room->notifyMoveToPile(t, judge_ids, objectName(), Player::PlaceDelayedTrick, false);
                }
                throw triggerEvent;
            }
        }
        return false;
    }
};

class Zhuili : public TriggerSkill
{
public:
    Zhuili() : TriggerSkill("zhuili")
    {
        events << TargetConfirming;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isBlack() || use.card->isKindOf("SkillCard") || use.from == player || !use.from || !use.to.contains(player) ||
                !player->hasSkill("piaoping", true) || player->getMark("zhuili_wuxiao-Clear") > 0) return false;
        int x = player->getChangeSkillState("piaoping");
        room->sendCompulsoryTriggerLog(player, this);
        if (x <= 1) {
            room->addPlayerMark(player, "&tuoxian_num");
            if (room->hasCurrent()) {
                LogMessage log;
                log.type = "#ZhuiliOne";
                log.from = player;
                log.arg = objectName();
                log.arg2 = "tuoxian";
                room->sendLog(log);
                room->addPlayerMark(player, "zhuili_wuxiao-Clear");
            }
        } else {
            LogMessage log;
            log.type = "#ZhuiliTwo";
            log.from = player;
            log.arg = objectName();
            log.arg2 = "piaoping";
            room->sendLog(log);
            room->setChangeSkillState(player, "piaoping", 1);
        }
        return false;
    }
};

class Dunxi : public TriggerSkill
{
public:
    Dunxi() : TriggerSkill("dunxi")
    {
        events << CardFinished;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isDamageCard() || use.card->isKindOf("SkillCard") || use.card->isKindOf("DelayedTrick")) return false;
        QList<ServerPlayer *> targets = use.to;
        if (targets.contains(player))
            targets.removeOne(player);
        if (targets.isEmpty()) return false;
        ServerPlayer *t = room->askForPlayerChosen(player, targets, objectName(), "@dunxi-target", true, true);
        if (!t) return false;
        player->peiyin(this);
        t->gainMark("&bxdxdun");
        return false;
    }
};

class DunxiEffect : public TriggerSkill
{
public:
    DunxiEffect() : TriggerSkill("#dunxi")
    {
        events << TargetSpecifying;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->getMark("&bxdxdun") > 0;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("BasicCard") && !use.card->isKindOf("TrickCard")) return false;
        if (use.to.length() != 1) return false;

        player->loseMark("&bxdxdun");

        LogMessage log;
        log.arg = "dunxi";
        log.arg2 = use.card->objectName();
        log.from = player;

        QList<ServerPlayer *> targets = room->getCardTargets(player, use.card);

        if (targets.isEmpty()) {
            log.type = "#DunxiNoTarget";
            room->sendLog(log);
            use.to.clear();
            data = QVariant::fromValue(use);
            return false;
        }

        ServerPlayer *old = use.to.first();
        ServerPlayer *neww = targets.at(qrand() % targets.length());
        room->doAnimate(1, player->objectName(), neww->objectName());

        log.type = "#DunxiTarget";
        log.to << neww;
        room->sendLog(log);
        use.to.clear();
        use.to << neww;
        data = QVariant::fromValue(use);

        if (use.card->isKindOf("Collateral")) {
            QList<ServerPlayer *> victims;
            foreach (ServerPlayer *p, room->getOtherPlayers(neww)) {
                if (neww->canSlash(p))
                    victims << p;
            }
            Q_ASSERT(!victims.isEmpty());
            ServerPlayer *victim = victims.at(qrand() % victims.length());

            log.type = "#DunxiTarget2";
            log.arg = use.card->objectName();
            log.arg2 = "slash";
            log.to.clear();
            log.to << victim;
            room->sendLog(log);

            room->doAnimate(1, neww->objectName(), victim->objectName());
            neww->tag["collateralVictim"] = QVariant::fromValue((victim));
        }

        if (old == neww) {
            player->loseAllMarks("&bxdxdun");
            room->loseHp(HpLostStruct(player, 1, "dunxi", player));
            player->endPlayPhase();
        }
        return false;
    }
};

class TenyearXiecui : public TriggerSkill
{
public:
    TenyearXiecui() : TriggerSkill("tenyearxiecui")
    {
        events << DamageCaused;
        global = true;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (!damage.from || damage.from->isDead() || damage.from->getPhase() == Player::NotActive ||
                !damage.card || damage.card->isKindOf("SkillCard")) return false;
        room->addPlayerMark(player, "tenyearxiecui_damage-Clear");

        if (player->getMark("tenyearxiecui_damage-Clear") != 1) return false;

        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (player->isDead()) return false;
            if (p->isDead() || !p->hasSkill(this)) continue;

            damage = data.value<DamageStruct>();
            p->tag["TenyearXiecuiDamage"] = data;

            QString prompt;
            if (damage.to)
                prompt = QString("tenyearxiecui:%1:%2:%3").arg(player->objectName()).arg(damage.to->objectName()).arg(damage.damage + 1);
            else
                prompt = QString("tenyearxiecui:%1::%2").arg(player->objectName()).arg(damage.damage + 1);
            bool invoke = p->askForSkillInvoke(this, prompt);

            p->tag.remove("TenyearXiecuiDamage");

            if (!invoke) continue;
            p->peiyin(this);

            ++damage.damage;
            data = QVariant::fromValue(damage);

            if (player->isAlive() && player->getKingdom() == "wu") {
                if (room->CardInTable(damage.card))
                    room->obtainCard(player, damage.card);
                room->addMaxCards(player, 1);
                room->addPlayerMark(player, "&tenyearxiecui_add-Clear");
            }
        }
        return false;
    }
};

class TenyearYouxu : public TriggerSkill
{
public:
    TenyearYouxu() : TriggerSkill("tenyearyouxu")
    {
        events << EventPhaseChanging;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive() && !target->isKongcheng() && target->getHandcardNum() > target->getHp();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;

        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (player->isDead() || player->isKongcheng() || player->getHandcardNum() <= player->getHp()) return false;
            if (p->isDead() || !p->hasSkill(this)) continue;

            if (!p->askForSkillInvoke(this, player)) continue;
            p->peiyin(this);

            int id = room->askForCardChosen(p, player, "h", objectName());
            room->showCard(player, id);

            QList<ServerPlayer *> targets = room->getOtherPlayers(p);
            if (targets.contains(player))
                targets.removeOne(player);
            if (targets.isEmpty()) continue;

            room->fillAG(QList<int>() << id, p);
            ServerPlayer *t = room->askForPlayerChosen(p, targets, objectName(), "@tenyearyouxu-give");
            room->clearAG(p);

            room->giveCard(p, t, Sanguosha->getCard(id), objectName(), true);

            if (t->isAlive() && t->isLowestHpPlayer())
                room->recover(t, RecoverStruct(p));
        }
        return false;
    }
};

class Zhongjie : public TriggerSkill
{
public:
    Zhongjie() : TriggerSkill("zhongjie")
    {
        events << Dying;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DyingStruct dying = data.value<DyingStruct>();
        if (!dying.who || !dying.hplost) return false;
        if (player->getMark("zhongjie_used_lun") > 0) return false;
        if (!player->askForSkillInvoke(this, dying.who)) return false;
        player->peiyin(this);
        room->addPlayerMark(player, "zhongjie_used_lun");
        room->recover(dying.who, RecoverStruct(player));
        dying.who->drawCards(1, objectName());
        return false;
    }
};

SushouCard::SushouCard()
{
    will_throw = false;
    handling_method = Card::MethodNone;
    target_fixed = true;
}

void SushouCard::onUse(Room *, const CardUseStruct &) const
{
}

class SushouVS : public ViewAsSkill
{
public:
    SushouVS() : ViewAsSkill("sushou")
    {
        response_pattern = "@@sushou";
        expand_pile = "#sushou";
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        if (selected.length() < 2 * Self->getPile("#sushou").length() && selected.length() < 2 * Self->getLostHp())
            return !to_select->isEquipped();
        return false;
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        int hand = 0;
        int pile = 0;
        foreach (const Card *card, cards) {
            if (Self->getHandcards().contains(card))
                hand++;
            else if (Self->getPile("#sushou").contains(card->getEffectiveId()))
                pile++;
        }

        if (hand == pile && hand <= Self->getLostHp()) {
            SushouCard *c = new SushouCard;
            c->addSubcards(cards);
            return c;
        }
        return NULL;
    }
};

class Sushou : public PhaseChangeSkill
{
public:
    Sushou() : PhaseChangeSkill("sushou")
    {
        view_as_skill = new SushouVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive() && target->getPhase() == Player::Play;
    }

    bool onPhaseChange(ServerPlayer *player) const
    {
        Room *room = player->getRoom();

        foreach (ServerPlayer *p, room->getAllPlayers()) {
            int hand = player->getHandcardNum();
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (p->getHandcardNum() >= hand)
                    return false;
            }

            if (p->isDead() || !p->hasSkill(this)) continue;
            if (!p->askForSkillInvoke(this, player)) continue;
            p->peiyin(this);

            room->loseHp(HpLostStruct(p, 1, objectName(), p));
            p->drawCards(p->getLostHp(), objectName());

            if (p->isDead() || p->getPhase() != Player::NotActive) continue;

            ServerPlayer *current = room->getCurrent();
            if (!current || current->isDead()) continue;
            hand = current->getHandcardNum() / 2;
            if (hand <= 0) continue;

            int ad = Config.AIDelay;
            Config.AIDelay = 0;

            QList<int> cards;
            current->setFlags("sushou_InTempMoving");

            for (int i = 0; i < hand; ++i) {
                int id = room->askForCardChosen(p, current, "h", objectName());
                cards << id;
                current->addToPile("#sushou", id, false);
            }

            for (int i = 0; i < hand; ++i)
                room->moveCardTo(Sanguosha->getCard(cards.value(i)), current, Player::PlaceHand, false);

            current->setFlags("-sushou_InTempMoving");
            Config.AIDelay = ad;

            int length = cards.length();

            LogMessage log;
            log.type = "$SushouWatch";
            log.from = p;
            log.to << current;
            log.arg = QString::number(length);
            log.card_str = IntList2StringList(cards).join("+");
            room->sendLog(log);

            length = qMin(length, p->getLostHp());
            room->notifyMoveToPile(p, cards, objectName(), Player::PlaceHand, true);
            const Card *c = room->askForUseCard(p, "@@sushou", "@sushou:" + QString::number(length));
            room->notifyMoveToPile(p, cards, objectName(), Player::PlaceHand, false);
            if (!c || c->subcardsLength() <= 0) continue;

            QList<int> other, self;
            foreach (int id, c->getSubcards()) {
                if (cards.contains(id))
                    other << id;
                else
                    self << id;
            }

            foreach (ServerPlayer *q, room->getAlivePlayers()) {
                if (q != p && q != current) {
                    JsonArray arr;
                    arr << p->objectName() << current->objectName();
                    room->doNotify(q, QSanProtocol::S_COMMAND_EXCHANGE_KNOWN_CARDS, arr);
                }
            }
            QList<CardsMoveStruct> exchangeMove;
            CardsMoveStruct move1(self, p, current, Player::PlaceHand, Player::PlaceHand,
                CardMoveReason(CardMoveReason::S_REASON_SWAP, p->objectName(), current->objectName(), objectName(), QString()));
            CardsMoveStruct move2(other, current, p, Player::PlaceHand, Player::PlaceHand,
                CardMoveReason(CardMoveReason::S_REASON_SWAP, current->objectName(), p->objectName(), objectName(), QString()));
            exchangeMove.push_back(move1);
            exchangeMove.push_back(move2);
            room->moveCardsAtomic(exchangeMove, false);

            LogMessage log2;
            log2.type = "#SushouExchange";
            log2.from = p;
            log2.to << current;
            log2.arg = QString::number(self.length());
            room->sendLog(log2);
        }
        return false;
    }
};

SuizhengCard::SuizhengCard()
{
    mute = true;
}

bool SuizhengCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    Slash *slash = new Slash(Card::NoSuit, 0);
    slash->setSkillName("suizheng");
    slash->deleteLater();
    return to_select != Self && slash->targetFilter(targets, to_select, Self) && to_select->hasFlag("suizheng_target");
}

void SuizhengCard::onUse(Room *room, const CardUseStruct &use) const
{
    foreach (ServerPlayer *p, use.to)
        room->setPlayerFlag(p, "suizheng_slash_target");
}

class SuizhengVS : public ZeroCardViewAsSkill
{
public:
    SuizhengVS() : ZeroCardViewAsSkill("suizheng")
    {
        response_pattern = "@@suizheng";
    }

    const Card *viewAs() const
    {
        return new SuizhengCard;
    }
};

class Suizheng : public TriggerSkill
{
public:
    Suizheng() : TriggerSkill("suizheng")
    {
        events << EventPhaseEnd;
        view_as_skill = new SuizhengVS;
        waked_skills = "#suizheng,#suizheng-target,#suizheng-record";  //在这里添加关联的隐藏技就行了
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->getPhase() == Player::Play;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            int mark = player->getMark("&suizheng_buff+#" + p->objectName());
            if (mark <= 0) continue;
            room->setPlayerMark(player, "&suizheng_buff+#" + p->objectName(), 0);

            Slash *slash = new Slash(Card::NoSuit, 0);
            slash->setSkillName(objectName());
            slash->deleteLater();

            for (int i = 0; i < mark; i++) {
                if (p->isDead() || p->isLocked(slash)) break;
                bool damage = false;
                foreach (ServerPlayer *q, room->getOtherPlayers(p)) {
                    if (!p->canSlash(q, slash, false) || q->getMark(QString("suizheng_record_%1_%2-Keep").arg(player->objectName()).arg(q->objectName())) <= 0) continue;
                    damage = true;
                    room->setPlayerFlag(q, "suizheng_target");
                }
                if (!damage) break;

                const Card *c = room->askForUseCard(p, "@@suizheng", "@suizheng");

                foreach (ServerPlayer *q, room->getOtherPlayers(p))
                    room->setPlayerFlag(q, "-suizheng_target");

                if (!c) break;

                QList<ServerPlayer *> targets;
                foreach (ServerPlayer *q, room->getOtherPlayers(p)) {
                    if (q->hasFlag("suizheng_slash_target")) {
                        room->setPlayerFlag(q, "-suizheng_slash_target");
                        targets << q;
                    }
                }

                if (targets.isEmpty()) break;
                room->useCard(CardUseStruct(slash, p, targets));
            }
        }
        return false;
    }
};

class SuizhengChoose : public PhaseChangeSkill
{
public:
    SuizhengChoose() : PhaseChangeSkill("#suizheng")
    {
    }

    bool onPhaseChange(ServerPlayer *player) const
    {
        if (player->getPhase() != Player::Finish || !player->hasSkill("suizheng")) return false;
        Room *room = player->getRoom();
        ServerPlayer *t = room->askForPlayerChosen(player, room->getAlivePlayers(), "suizheng", "@suizheng-target", true, true);
        if (!t) return false;
        player->peiyin("suizheng");
        room->addPlayerMark(t, "&suizheng_buff+#" + player->objectName());
        return false;
    }
};

class SuizhengTargetMod : public TargetModSkill
{
public:
    SuizhengTargetMod() : TargetModSkill("#suizheng-target")
    {
        frequency = NotFrequent;
    }

    int getSuiZhengMark(const Player *from, bool stop) const
    {
        int num = 0;
        foreach (QString mark, from->getMarkNames()) {
            if (!mark.startsWith("&suizheng_buff+#") || from->getMark(mark) < 0) continue;
            num++;
            if (stop) return num;
        }
        return num;
    }

    int getResidueNum(const Player *from, const Card *, const Player *) const
    {
        int mark = qMax(0, getSuiZhengMark(from, false));
        if (from->getPhase() == Player::Play)
            return mark;
        return 0;
    }

    int getDistanceLimit(const Player *from, const Card *, const Player *) const
    {
        if (getSuiZhengMark(from, true) > 0)
            return 1000;
        return 0;
    }
};

class SuizhengRecord : public TriggerSkill
{
public:
    SuizhengRecord() : TriggerSkill("#suizheng-record")
    {
        events << DamageDone << EventPhaseChanging;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == DamageDone) {
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.from || damage.from->getPhase() != Player::Play) return false;
            room->addPlayerMark(player, QString("suizheng_record_%1_%2-Keep").arg(damage.from->objectName()).arg(player->objectName()));
        } else {
            PhaseChangeStruct change = data.value<PhaseChangeStruct>();
            if (change.from == Player::Play || change.to == Player::NotActive) {
                foreach (ServerPlayer *p, room->getAllPlayers(true)) {
                    foreach (ServerPlayer *q, room->getAllPlayers(true)) {
                        room->setPlayerMark(p, QString("suizheng_record_%1_%2-Keep").arg(p->objectName()).arg(q->objectName()), 0);
                        room->setPlayerMark(q, QString("suizheng_record_%1_%2-Keep").arg(p->objectName()).arg(q->objectName()), 0);
                    }
                }
            }
        }
        return false;
    }
};

KaijiCard::KaijiCard()
{
    mute = true;
    target_fixed = true;
}

void KaijiCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    int n = source->getChangeSkillState("kaiji");
    if (n <= 1) {
        source->drawCards(source->getMaxHp(), "kaiji");
        room->setChangeSkillState(source, "kaiji", 2);
    } else
        room->setChangeSkillState(source, "kaiji", 1);
}

class Kaiji : public ViewAsSkill
{
public:
    Kaiji() : ViewAsSkill("kaiji")
    {
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        int n = Self->getChangeSkillState("kaiji");
        if (n <= 1) return false;
        return !Self->isJilei(to_select) && selected.length() < qMax(1, Self->getMaxHp());
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        int n = Self->getChangeSkillState("kaiji");
        if (cards.isEmpty() && n > 1) return NULL;

        KaijiCard *c = new KaijiCard;
        if (!cards.isEmpty())
            c->addSubcards(cards);
        return c;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("KaijiCard");
    }
};

class Pingxi : public PhaseChangeSkill
{
public:
    Pingxi() : PhaseChangeSkill("pingxi")
    {
    }

    bool onPhaseChange(ServerPlayer *player) const
    {
        if (player->getPhase() != Player::Finish) return false;
        int mark = player->getMark("pingxi_discard-Clear");
        if (mark <= 0) return false;
        Room *room = player->getRoom();
        QList<ServerPlayer *> targets = room->askForPlayersChosen(player, room->getOtherPlayers(player), objectName(), 0, mark,
                                "@pingxi-targets:" + QString::number(mark), true);
        if (targets.isEmpty()) return false;
        player->peiyin("pingxi");

        foreach (ServerPlayer *p, targets) {
            if (player->isDead()) return false;
            if (p->isDead() || !player->canDiscard(p, "he")) continue;
            int id = room->askForCardChosen(player, p, "he", objectName(), false, Card::MethodDiscard);
            room->throwCard(id, p, player);
        }

        Slash *slash = new Slash(Card::NoSuit, 0);
        slash->deleteLater();
        slash->setSkillName("_pingxi");

        foreach (ServerPlayer *p, targets) {
            if (player->isDead()) return false;
            if (p->isDead() || !player->canSlash(p, slash, false)) continue;
            room->useCard(CardUseStruct(slash, player, p));
        }
        return false;
    }
};

class Diting : public PhaseChangeSkill
{
public:
    Diting() : PhaseChangeSkill("diting")
    {
        waked_skills = "#diting-fake-move,#diting";
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive() && target->getPhase() == Player::Play;
    }

    bool onPhaseChange(ServerPlayer *player) const
    {
        Room *room = player->getRoom();
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (player->isDead()) return false;
            if (p->isDead() || !p->hasSkill(this) || !player->inMyAttackRange(p)) continue;
            int hp = qMin(p->getHp(), player->getHandcardNum());
            if (hp <= 0 || !p->askForSkillInvoke(this, player)) continue;

            int ad = Config.AIDelay;
            Config.AIDelay = 0;
            QList<int> cards;
            player->setFlags("diting_InTempMoving");

            for (int i = 0; i < hp; ++i) {
                if (player->isKongcheng()) break;
                int id = room->askForCardChosen(p, player, "h", objectName(), false, Card::MethodNone);
                cards << id;
                player->addToPile("#diting", id, false);
            }

            for (int i = 0; i < cards.length(); ++i)
                room->moveCardTo(Sanguosha->getCard(cards.value(i)), player, Player::PlaceHand, false);

            player->setFlags("-diting_InTempMoving");
            Config.AIDelay = ad;

            if (cards.isEmpty()) continue;

            room->showCard(player, cards, p, false);
            room->fillAG(cards, p);
            int id = room->askForAG(p, cards, false, objectName());
            room->clearAG(p);

            room->addPlayerMark(player, QString("diting_show_%1_%2-PlayClear").arg(id).arg(p->objectName()));
        }
        return false;
    }
};

class DitingEffect : public TriggerSkill
{
public:
    DitingEffect() : TriggerSkill("#diting")
    {
        events << EventPhaseEnd << TargetSpecified;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->getPhase() == Player::Play;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == TargetSpecified) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->isKindOf("SkillCard")) return false;
            int id = use.card->getEffectiveId();
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                QString mark = QString("diting_show_%1_%2-PlayClear").arg(id).arg(p->objectName());
                int num = player->getMark(mark);
                room->setPlayerMark(player, mark, 0);
                if (p->isDead()) continue;
                if (num > 0) {
                    if (use.to.contains(p)) {
                        room->sendCompulsoryTriggerLog(p, "diting", true, true);
                        use.nullified_list << p->objectName();
                        data = QVariant::fromValue(use);
                    } else {
                        for (int i = 0; i < num; i++) {
                            if (p->isDead()) break;
                            room->sendCompulsoryTriggerLog(p, "diting", true, true);
                            p->drawCards(2, "diting");
                        }
                    }

                }
            }
        } else {
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                DummyCard *dummy = new DummyCard;
                dummy->deleteLater();

                foreach (int id, player->handCards()) {
                    QString mark = QString("diting_show_%1_%2-PlayClear").arg(id).arg(p->objectName());
                    int num = player->getMark(mark);
                    room->setPlayerMark(player, mark, 0);
                    if (num > 0)
                        dummy->addSubcard(id);
                }

                if (p->isAlive() && dummy->subcardsLength() > 0) {
                    room->sendCompulsoryTriggerLog(p, "diting", true, true);
                    room->obtainCard(p, dummy, false);
                }
            }
        }
        return false;
    }
};

class Bihuof : public TriggerSkill
{
public:
    Bihuof() : TriggerSkill("bihuof")
    {
        events << Damage << Damaged;
        waked_skills = "#bihuof";
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (damage.from == damage.to || !damage.to || !damage.from) return false;

        QString prompt = "@bihuof-jia", reason = objectName();

        if (event == Damage)
            prompt = "@bihuof-jian", reason = "bihuof2";

        ServerPlayer *t = room->askForPlayerChosen(player, room->getAlivePlayers(), reason, prompt, true, true);
        if (!t) return false;
        player->peiyin(this);

        int turn = t->getMark("Global_TurnCount") + 1;
        QString mark = "&bihuofjia+#" + QString::number(turn) +"-SelfClear";
        if (event == Damage)
            mark = "&bihuofjian+#" + QString::number(turn) +"-SelfClear";

        room->addPlayerMark(t, mark);
        return false;
    }
};

class BihuofDraw : public DrawCardsSkill
{
public:
    BihuofDraw() : DrawCardsSkill("#bihuof")
    {
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    int getDrawNum(ServerPlayer *player, int n) const
    {
        QString turn = QString::number(player->getMark("Global_TurnCount"));
        int jia = player->getMark("&bihuofjia+#" + turn + "-SelfClear"), jian = player->getMark("&bihuofjian+#" + turn + "-SelfClear");
        int draw = n + jia - jian;
        Room *room = player->getRoom();
        //room->setPlayerMark(player, "&bihuofjia+#" + QString::number(turn) +"-SelfClear", 0);   //是下回合摸牌阶段摸牌数受影响，不是下一个摸牌阶段摸牌数
        //room->setPlayerMark(player, "&bihuofjian+#" + QString::number(turn) +"-SelfClear", 0);
        if (jia > 0 || jian > 0) {
            LogMessage log;
            log.type = "#BihuofDraw";
            log.from = player;
            log.arg = "bihuof";
            log.arg2 = QString::number(draw); //qMax(0, draw)
            room->sendLog(log);
        }
        return draw;
    }
};

XunjiCard::XunjiCard()
{
}

void XunjiCard::onEffect(const CardEffectStruct &effect) const
{
    ServerPlayer *from = effect.from, *to = effect.to;
    from->getRoom()->addPlayerMark(to, "&xunji_debuff+#" + from->objectName() +"-SelfClear");
}

class XunjiVS : public ZeroCardViewAsSkill
{
public:
    XunjiVS() : ZeroCardViewAsSkill("xunji")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("XunjiCard");
    }

    const Card *viewAs() const
    {
        return new XunjiCard;
    }
};

class Xunji : public PhaseChangeSkill
{
public:
    Xunji() : PhaseChangeSkill("xunji")
    {
        view_as_skill = new XunjiVS;
        waked_skills = "#xunji";
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive() && target->getPhase() == Player::Finish && target->getMark("damage_point_round") > 0;
    }

    bool onPhaseChange(ServerPlayer *player) const
    {
        Room *room = player->getRoom();

        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (player->isDead()) return false;

            int mark = player->getMark("&xunji_debuff+#" + p->objectName() +"-SelfClear");
            room->setPlayerMark(player, "&xunji_debuff+#" + p->objectName() +"-SelfClear", 0);
            if (p->isDead() || mark <= 0) continue;

            Duel *du = new Duel(Card::NoSuit, 0);
            du->deleteLater();
            du->setSkillName("_xunji");
            room->setCardFlag(du, QString("xunji_duel_%1_%2").arg(p->objectName()).arg(player->objectName()));

            for (int i = 0; i < mark; i++) {
                if (player->isDead()) return false;
                if (p->isDead() || !p->canUse(du, player, true)) break;

                LogMessage log;
                log.type = "#ZhenguEffect";
                log.from = player;
                log.arg = objectName();
                room->sendLog(log);

                room->useCard(CardUseStruct(du, p, player));
            }
        }
        return false;
    }
};

class XunjiLose : public TriggerSkill
{
public:
    XunjiLose() : TriggerSkill("#xunji")
    {
        events << Damage;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (!damage.card || !damage.card->isKindOf("Duel") || !damage.to) return false;
        if (!damage.card->hasFlag(QString("xunji_duel_%1_%2").arg(player->objectName()).arg(damage.to->objectName()))) return false;
        room->loseHp(HpLostStruct(player, damage.damage, "xunji", player));
        return false;
    }
};

class Jiaofeng : public TriggerSkill
{
public:
    Jiaofeng() : TriggerSkill("jiaofeng")
    {
        events << DamageCaused;
        global = true;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!room->hasCurrent()) return false;
        room->addPlayerMark(player, "jiaofeng_damage-Clear");
        if (!player->hasSkill(this)) return false;
        if (player->getMark("jiaofeng_damage-Clear") != 1) return false;

        int lose = player->getLostHp();
        if (lose <= 0) return false;

        room->sendCompulsoryTriggerLog(player, this);

        if (lose > 0)
            player->drawCards(1, objectName());
        if (lose > 1) {
            DamageStruct damage = data.value<DamageStruct>();
            damage.damage++;
            data = QVariant::fromValue(damage);
        }
        if (lose > 2)
            room->recover(player, RecoverStruct(player));
        return false;
    }
};

class FanyinVS : public ZeroCardViewAsSkill
{
public:
    FanyinVS() : ZeroCardViewAsSkill("fanyin")
    {
        response_pattern = "@@fanyin";
    }

    const Card *viewAs() const
    {
        int id = Self->getMark("fanyin_id-PlayClear") - 1;
        if (id < 0) return NULL;
        const Card *c = Sanguosha->getCard(id);
        c->setFlags("fanyin_use_card");
        return c;
    }
};

class Fanyin : public PhaseChangeSkill
{
public:
    Fanyin() : PhaseChangeSkill("fanyin")
    {
        view_as_skill = new FanyinVS;
        waked_skills = "#fanyin,#fanyin-target";
    }

    int getCardId(Room *room, int number) const
    {
        int id = -1;
        QList<int> ids, pile = room->getDrawPile();
        if (pile.isEmpty()) return id;

        if (number >= 0) {
            foreach (int id, pile) {
                if (Sanguosha->getCard(id)->getNumber() == number)
                    ids << id;
            }
            if (!ids.isEmpty())
                id = ids.at(qrand() % ids.length());
        } else {
            int min = Sanguosha->getCard(pile.first())->getNumber();
            foreach (int id, pile) {
                int num = Sanguosha->getCard(id)->getNumber();
                if (num < min)
                    min = num;
            }
            foreach (int id, pile) {
                if (Sanguosha->getCard(id)->getNumber() == min)
                    ids << id;
            }
            if (!ids.isEmpty())
                id = ids.at(qrand() % ids.length());
        }
        return id;
    }

    bool onPhaseChange(ServerPlayer *player) const
    {
        if (player->getPhase() != Player::Play) return false;
        Room *room = player->getRoom();
        if (room->getDrawPile().isEmpty()) return false;
        if (!player->askForSkillInvoke(this)) return false;
        player->peiyin(this);

        int number = -1;
        while(player->isAlive()) {
            int id = getCardId(room, number);
            if (id < 0) break;
            const Card *card = Sanguosha->getCard(id);
            number = 2 * card->getNumber();
            CardsMoveStruct move(id, NULL, Player::PlaceTable,
                CardMoveReason(CardMoveReason::S_REASON_TURNOVER, player->objectName(), objectName(), QString()));
            room->moveCardsAtomic(move, true);

            room->setPlayerMark(player, "fanyin_id-PlayClear", id + 1);
            try {
                if (card->targetFixed()) {
                    if (!player->canUse(card, player, true) ||
                            !player->askForSkillInvoke("fanyin_targetfixed", "fanyin_targetfixed:" + card->objectName(), false)) {
                        room->addPlayerMark(player, "&fanyin_buff-Clear");
                        DummyCard *dummy = new DummyCard();
                        dummy->addSubcard(id);
                        CardMoveReason reason(CardMoveReason::S_REASON_NATURAL_ENTER, player->objectName(), objectName(), QString());
                        room->throwCard(dummy, reason, NULL);
                        delete dummy;
                    } else
                        room->useCard(CardUseStruct(card, player, player));
                } else {
                    if (!room->askForUseCard(player, "@@fanyin", "@fanyin:" + card->objectName(), -1, Card::MethodUse, !card->isKindOf("Slash"))) {
                        room->addPlayerMark(player, "&fanyin_buff-Clear");
                        DummyCard *dummy = new DummyCard();
                        dummy->addSubcard(id);
                        CardMoveReason reason(CardMoveReason::S_REASON_NATURAL_ENTER, player->objectName(), objectName(), QString());
                        room->throwCard(dummy, reason, NULL);
                        delete dummy;
                    }
                }
            }
            catch (TriggerEvent triggerEvent) {
                if (triggerEvent == TurnBroken || triggerEvent == StageChange) {
                    DummyCard *dummy = new DummyCard();
                    dummy->addSubcard(id);
                    CardMoveReason reason(CardMoveReason::S_REASON_NATURAL_ENTER, player->objectName(), objectName(), QString());
                    room->throwCard(dummy, reason, NULL);
                    delete dummy;
                }
                throw triggerEvent;
            }

            room->getThread()->delay();
        }
        return false;
    }
};

class FanyinEffect : public TriggerSkill
{
public:
    FanyinEffect() : TriggerSkill("#fanyin")
    {
        events << PreCardUsed;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive() && target->getMark("&fanyin_buff-Clear") > 0;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.card->isKindOf("BasicCard") || (use.card->isNDTrick() && !use.card->isKindOf("Nullification"))) {
            int mark = player->getMark("&fanyin_buff-Clear");
            room->setPlayerMark(player, "&fanyin_buff-Clear", 0);
            if (mark <= 0) return false;
            QList<ServerPlayer *> targets = room->getCardTargets(player, use.card, use.to);
            if (targets.isEmpty()) return false;

            QList<ServerPlayer *> adds = room->askForPlayersChosen(player, targets, "fanyin", 0,
                                     mark, QString("@fanyin-extra:%1::%2").arg(use.card->objectName()).arg(mark), true);
            if (adds.isEmpty()) return false;
            LogMessage log;
            log.type = "#QiaoshuiAdd";
            log.from = player;
            log.to = adds;
            log.card_str = use.card->toString();
            log.arg = "fanyin";
            room->sendLog(log);
            use.to.append(adds);
            room->sortByActionOrder(use.to);
            data = QVariant::fromValue(use);
        }
        return false;
    }
};

class FanyinTargetMod : public TargetModSkill
{
public:
    FanyinTargetMod() : TargetModSkill("#fanyin-target")
    {
        frequency = NotFrequent;
        pattern = "^SkillCard";
    }

    int getDistanceLimit(const Player *, const Card *card, const Player *) const
    {
        if (card->hasFlag("fanyin_use_card"))
            return 1000;
        else
            return 0;
    }
};

class Peiqi : public MasochismSkill
{
public:
    Peiqi() : MasochismSkill("peiqi")
    {
    }

    void onDamaged(ServerPlayer *player, const DamageStruct &) const
    {
        Room *room = player->getRoom();
        if (!room->canMoveField() || !player->askForSkillInvoke(this)) return;
        player->peiyin(this);
        room->moveField(player, objectName());

        foreach (ServerPlayer *p, room->getAllPlayers()) {
            foreach (ServerPlayer *pp, room->getOtherPlayers(p)) {
                if (!p->inMyAttackRange(pp) || !pp->inMyAttackRange(p))
                    return;
            }
        }
        room->moveField(player, objectName(), true);
    }
};

SP6Package::SP6Package()
    : Package("sp6")
{
    General *caomao = new General(this, "caomao$", "wei", 4);
    caomao->addSkill(new Qianlong);
    caomao->addSkill(new Fensi);
    caomao->addSkill(new Juetao);
    caomao->addSkill(new JuetaoPro);
    caomao->addSkill(new Zhushi);
    related_skills.insertMulti("juetao", "#juetao");

    General *laiyinger = new General(this, "laiyinger", "qun", 3, false);
    laiyinger->addSkill(new Xiaowu);
    laiyinger->addSkill(new Huaping);
    laiyinger->addSkill(new HuapingInvoke);
    related_skills.insertMulti("huaping", "#huaping");

    General *tenyear_gaolan = new General(this, "tenyear_gaolan", "qun", 4);
    tenyear_gaolan->addSkill(new TenyearXizhen);
    tenyear_gaolan->addSkill(new TenyearXizhenEffect);
    related_skills.insertMulti("tenyearxizhen", "#tenyearxizhen");

    General *tengfanglan = new General(this, "tengfanglan", "wu", 3, false);
    tengfanglan->addSkill(new Luochong);
    tengfanglan->addSkill(new LuochongClear);
    tengfanglan->addSkill(new FakeMoveSkill("luochong"));
    tengfanglan->addSkill(new Aicheng);
    related_skills.insertMulti("luochong", "#luochong");
    related_skills.insertMulti("luochong", "#luochong-fake-move");

    General *zhaoyanw = new General(this, "zhaoyanw", "wei", 4);
    zhaoyanw->addSkill(new Tongxie);
    zhaoyanw->addSkill(new TongxieEffect);
    zhaoyanw->addSkill(new TongxieRecord);
    zhaoyanw->addSkill(new TongxieTargetMod);
    related_skills.insertMulti("tongxie", "#tongxie");
    related_skills.insertMulti("tongxie", "#luochong-record");
    related_skills.insertMulti("tongxie", "#luochong-target");

    General *xiahoulingnv = new General(this, "xiahoulingnv", "wei", 4, false);
    xiahoulingnv->addSkill(new Fuping);
    xiahoulingnv->addSkill(new FupingArea);
    xiahoulingnv->addSkill(new FupingTargetMod);
    xiahoulingnv->addSkill(new Weilie);
    related_skills.insertMulti("fuping", "#fuping");
    related_skills.insertMulti("fuping", "#fuping-target");

    General *tenyear_huangzu = new General(this, "tenyear_huangzu", "qun", 4);
    tenyear_huangzu->addSkill(new TenyearJinggong);
    tenyear_huangzu->addSkill(new TenyearJinggongTargetMod);
    tenyear_huangzu->addSkill(new TenyearXiaojun);
    tenyear_huangzu->addSkill(new FakeMoveSkill("tenyearxiaojun"));
    related_skills.insertMulti("tenyearjinggong", "#tenyearjinggong");
    related_skills.insertMulti("tenyearxiaojun", "#tenyearxiaojun-fake-move");

    General *tenyear_yanghu = new General(this, "tenyear_yanghu", "wei", 3);
    tenyear_yanghu->addSkill(new TenyearDeshao);
    tenyear_yanghu->addSkill(new TenyearMingfa);
    tenyear_yanghu->addSkill(new TenyearMingfaEffect);
    tenyear_yanghu->addSkill(new TenyearMingfaDeath);
    related_skills.insertMulti("tenyearmingfa", "#tenyearmingfa");
    related_skills.insertMulti("tenyearmingfa", "#tenyearmingfa-death");

    General *weizi = new General(this, "weizi", "qun", 3);
    weizi->addSkill(new Yuanzi);
    weizi->addSkill(new YuanziDraw);
    weizi->addSkill(new Liejie);
    weizi->addSkill(new FakeMoveSkill("liejie"));
    related_skills.insertMulti("yuanzi", "#yuanzi");
    related_skills.insertMulti("liejie", "#liejie-fake-move");

    General *zhangxuan = new General(this, "zhangxuan", "wu", 4, false);
    zhangxuan->addSkill(new Tongli);
    zhangxuan->addSkill(new Shezang);

    General *qinyilu = new General(this, "qinyilu", "qun", 3);
    qinyilu->addSkill(new Piaoping);
    qinyilu->addSkill(new Tuoxian);
    qinyilu->addSkill(new Zhuili);

    General *bianxi = new General(this, "bianxi", "wei", 4);
    bianxi->addSkill(new Dunxi);
    bianxi->addSkill(new DunxiEffect);
    related_skills.insertMulti("dunxi", "#dunxi");

    General *tenyear_sunru = new General(this, "tenyear_sunru", "wu", 3, false);
    tenyear_sunru->addSkill(new TenyearXiecui);
    tenyear_sunru->addSkill(new TenyearYouxu);

    General *zhaoang = new General(this, "zhaoang", "wei", 4);
    zhaoang->setStartHp(3);
    zhaoang->addSkill(new Zhongjie);
    zhaoang->addSkill(new Sushou);
    zhaoang->addSkill(new FakeMoveSkill("sushou"));
    related_skills.insertMulti("sushou", "#sushou-fake-move");

    General *zhangxun = new General(this, "zhangxun", "qun", 4);
    zhangxun->addSkill(new Suizheng);
    zhangxun->addSkill(new SuizhengChoose);
    zhangxun->addSkill(new SuizhengTargetMod);
    zhangxun->addSkill(new SuizhengRecord);
    //由于新功能，关联的隐藏技能不需要单独加给related_skills了

    General *wangchang = new General(this, "wangchang", "wei", 3);
    wangchang->addSkill(new Kaiji);
    wangchang->addSkill(new Pingxi);

    General *fengfang = new General(this, "fengfang", "qun", 3);
    fengfang->addSkill(new Diting);
    fengfang->addSkill(new FakeMoveSkill("diting"));
    fengfang->addSkill(new DitingEffect);
    fengfang->addSkill(new Bihuof);
    fengfang->addSkill(new BihuofDraw);

    General *caiyang = new General(this, "caiyang", "wei", 4);
    caiyang->addSkill(new Xunji);
    caiyang->addSkill(new XunjiLose);
    caiyang->addSkill(new Jiaofeng);

    General *dukui = new General(this, "dukui", "wei", 3);
    dukui->addSkill(new Fanyin);
    dukui->addSkill(new FanyinEffect);
    dukui->addSkill(new FanyinTargetMod);
    dukui->addSkill(new Peiqi);

    addMetaObject<QianlongCard>();
    addMetaObject<XiaowuCard>();
    addMetaObject<ShawuCard>();
    addMetaObject<FupingCard>();
    addMetaObject<WeilieCard>();
    addMetaObject<TuoxianCard>();
    addMetaObject<SushouCard>();
    addMetaObject<SuizhengCard>();
    addMetaObject<KaijiCard>();
    addMetaObject<XunjiCard>();

    skills << new Shawu;
}

ADD_PACKAGE(SP6)
