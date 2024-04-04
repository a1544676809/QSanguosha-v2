#include "jie.h"
//#include "skill.h"
//#include "standard.h"
#include "clientplayer.h"
#include "engine.h"
#include "settings.h"
//#include "standard-generals.h"
//#include "util.h"
//#include "wrapped-card.h"
#include "room.h"
//#include "roomthread.h"
#include "wind.h"

class JinBolan : public TriggerSkill
{
public:
    JinBolan() : TriggerSkill("jinbolan")
    {
        events << EventPhaseStart << GameStart << EventAcquireSkill;
        frequency = Frequent;
    }

    static QStringList getSkills(ServerPlayer *player)
    {
        //QStringList all_skill_names = Sanguosha->getSkillNames();觉醒获得的技能也加进去了

        QStringList skill_names, skills;
        QStringList general_names = Sanguosha->getLimitedGeneralNames();
        foreach (QString general_name, general_names) {
            const General *general = Sanguosha->getGeneral(general_name);
            if (!general) continue;
            foreach (const Skill *skill, general->getSkillList()) {
                if (skill->objectName() == "jinbolan" || !skill->inherits("ViewAsSkill") || skill_names.contains(skill->objectName())) continue;
                if (!skill->isVisible() || skill->isAttachedLordSkill() || player->hasSkill(skill, true)) continue;

                const ViewAsSkill *vs = Sanguosha->getViewAsSkill(skill->objectName());
                if (!vs) continue;

                QString translation = skill->getDescription();
                if (!translation.contains("出牌阶段限一次，") && !translation.contains("阶段技，") && !translation.contains("出牌阶段限一次。")
                        && !translation.contains("阶段技。")) continue;
                if (translation.contains("，出牌阶段限一次") || translation.contains("，阶段技") || translation.contains("（出牌阶段限一次") ||
                        translation.contains("（阶段技")) continue;

                skill_names << skill->objectName();
            }
        }

        for (int i = 0; i < 3; i++) {
            if (skill_names.isEmpty()) break;
            int n = qrand() % skill_names.length();
            skills << skill_names.at(n);
            skill_names.removeOne(skills.last());
        }

        return skills;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() != Player::Play) return false;
            if (!player->askForSkillInvoke(this)) return false;
            room->broadcastSkillInvoke(objectName());

            QStringList skill_names = getSkills(player);
            if (skill_names.isEmpty()) return false;

            QString skill = room->askForChoice(player, objectName(), skill_names.join("+"));
            player->tag["jinbolan_get_skill"] = skill;
            room->handleAcquireDetachSkills(player, skill);

        } else {
            if (event == EventAcquireSkill && data.toString() != objectName()) return false;
            QList<ServerPlayer *> players = room->getOtherPlayers(player, true);
            if (room->findPlayersBySkillName(objectName()).length() > 1)
                players = room->getAllPlayers(true);
            foreach (ServerPlayer *p, players) {
                if (p->hasSkill("jinbolan_skill", true)) continue;
                room->attachSkillToPlayer(p, "jinbolan_skill");
            }
        }
        return false;
    }
};

class JinBolanLose : public TriggerSkill
{
public:
    JinBolanLose() : TriggerSkill("#jinbolan")
    {
        events << EventPhaseEnd << Death;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseEnd) {
            if (player->getPhase() != Player::Play) return false;
            QString skill1 = player->tag["jinbolan_get_skill"].toString();
            QString skill2 = player->tag["jinbolan_skill_get_skill"].toString();
            player->tag.remove("jinbolan_get_skill");
            player->tag.remove("jinbolan_skill_get_skill");
            if (!skill1.isEmpty())
                room->handleAcquireDetachSkills(player, "-" + skill1);
            if (!skill2.isEmpty())
                room->handleAcquireDetachSkills(player, "-" + skill2);
        } else {
            DeathStruct death = data.value<DeathStruct>();
            QString skill1 = death.who->tag["jinbolan_get_skill"].toString();
            QString skill2 = death.who->tag["jinbolan_skill_get_skill"].toString();
            death.who->tag.remove("jinbolan_get_skill");
            death.who->tag.remove("jinbolan_skill_get_skill");
            if (!skill1.isEmpty())
                room->handleAcquireDetachSkills(death.who, "-" + skill1);
            if (!skill2.isEmpty())
                room->handleAcquireDetachSkills(death.who, "-" + skill2);

        }
        return false;
    }
};

JinBolanSkillCard::JinBolanSkillCard()
{
    mute = true;
    m_skillName = "jinbolan_skill";
}

bool JinBolanSkillCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && to_select->hasSkill("jinbolan") && to_select != Self && to_select->getMark("jinbolan-PlayClear") <= 0;
}

void JinBolanSkillCard::onEffect(CardEffectStruct &effect) const
{
    if (!effect.to->hasSkill("jinbolan")) return;

    Room *room = effect.from->getRoom();
    room->addPlayerMark(effect.to, "jinbolan-PlayClear");

    room->notifySkillInvoked(effect.to, "jinbolan");
    room->broadcastSkillInvoke("jinbolan");

    room->loseHp(HpLostStruct(effect.from, 1, "jinbolan", effect.from));

    QStringList skill_names = JinBolan::getSkills(effect.from);
    if (skill_names.isEmpty() || effect.to->isDead()) return;

    QString skill = room->askForChoice(effect.to, "jinbolan_skill", skill_names.join("+"), QVariant::fromValue(effect.from));
    if (effect.from->isDead()) return;

    effect.from->tag["jinbolan_skill_get_skill"] = skill;
    room->handleAcquireDetachSkills(effect.from, skill);
}

class JinBolanSkill : public ZeroCardViewAsSkill
{
public:
    JinBolanSkill() : ZeroCardViewAsSkill("jinbolan_skill")
    {
        attached_lord_skill = true;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return hasTarget(player);
    }

    bool hasTarget(const Player *player) const
    {
        QList<const Player *> as = player->getAliveSiblings();
        foreach (const Player *p, as) {
            if (p->hasSkill("jinbolan") && p->getMark("jinbolan-PlayClear") <= 0)
                return true;
        }
        return false;
    }

    const Card *viewAs() const
    {
        return new JinBolanSkillCard;
    }
};

class JinYifa : public TriggerSkill
{
public:
    JinYifa() : TriggerSkill("jinyifa")
    {
        events << TargetSpecified << EventPhaseChanging;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == TargetSpecified) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->isKindOf("Slash") || (use.card->isBlack() && use.card->isNDTrick())) {
                foreach (ServerPlayer *p, use.to) {
                    if (player->isDead()) return false;
                    if (p->isDead() || !p->hasSkill(this) || p == use.from) continue;
                    room->sendCompulsoryTriggerLog(p, objectName(), true, true);
                    room->addPlayerMark(player, "&jinyifa");
                }
            }
        } else {
            if (player->getMark("&jinyifa") <= 0) return false;
            if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
            room->setPlayerMark(player, "&jinyifa", 0);
        }
        return false;
    }
};

class JinYifaMax : public MaxCardsSkill
{
public:
    JinYifaMax() : MaxCardsSkill("#jinyifa")
    {
    }

    int getExtra(const Player *target) const
    {
        return -target->getMark("&jinyifa");
    }
};

class JinCanmou : public TriggerSkill
{
public:
    JinCanmou() : TriggerSkill("jincanmou")
    {
        events << TargetSpecifying;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isNDTrick() || use.card->isKindOf("Collateral")) return false;

        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (player->isDead()) return false;
            if (p->isDead() || !p->hasSkill(this)) continue;

            int hand = player->getHandcardNum();
            foreach (ServerPlayer *q, room->getOtherPlayers(player)) {
                if (q->getHandcardNum() >= hand) return false;
            }
            QList<ServerPlayer *> targets = room->getCardTargets(player, use.card, use.to);
            if (targets.isEmpty()) return false;

            p->tag["JincanmouData"] = data;
            ServerPlayer *t = room->askForPlayerChosen(p, targets, objectName(), "@jincanmou-target:" + use.card->objectName(), true, true);
            p->tag.remove("JincanmouData");
            if (!t) continue;
            room->broadcastSkillInvoke(this);
            use.to << t;
            room->sortByActionOrder(use.to);
            data = QVariant::fromValue(use);
        }
        return false;
    }
};

class JinCongjian : public TriggerSkill
{
public:
    JinCongjian() : TriggerSkill("jincongjian")
    {
        events << TargetConfirming;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isNDTrick() || use.card->isKindOf("Collateral")) return false;

        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (use.to.length() != 1) return false;
            if (p->isDead() || !p->hasSkill(this)) continue;

            int hp = player->getHp();
            foreach (ServerPlayer *q, room->getOtherPlayers(player)) {
                if (q->getHp() >= hp) return false;
            }

            if (use.from && !use.from->canUse(use.card, p, true)) continue;
            p->tag["JincongjianData"] = data;
            bool invoke = p->askForSkillInvoke(this, "jincongjian:" + use.card->objectName());
            p->tag.remove("JincongjianData");
            if (!invoke) continue;
            use.to << p;
            room->sortByActionOrder(use.to);
            data = QVariant::fromValue(use);
            room->setCardFlag(use.card, "jincongjian_" + p->objectName());
        }
        return false;
    }
};

class JinCongjianEffect : public TriggerSkill
{
public:
    JinCongjianEffect() : TriggerSkill("#jincongjian-effect")
    {
        events << DamageDone << CardFinished;
    }

    bool triggerable(const ServerPlayer *) const
    {
        return true;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == DamageDone) {
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.card || !damage.card->hasFlag("jincongjian_" + player->objectName())) return false;
            room->setCardFlag(damage.card, "jincongjian_damage_" + player->objectName());
        } else {
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card->isNDTrick()) return false;
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (p->isDead()) continue;
                if (!use.card->hasFlag("jincongjian_damage_" + p->objectName())) continue;
                p->drawCards(2, "jincongjian");
            }
        }
        return false;
    }
};

class JinXiongshu : public PhaseChangeSkill
{
public:
    JinXiongshu() : PhaseChangeSkill("jinxiongshu")
    {
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->getPhase() == Player::Play;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->isDead() || !p->hasSkill(this)) continue;
            int mark = p->getMark("&jinxiongshu_num_lun");
            bool invoke = false;
            if (mark == 0)
                invoke = p->askForSkillInvoke(this, player);
            else
                invoke = room->askForDiscard(p, objectName(), mark, mark, true, true,
                                QString("@jinxiongshu-discard:%1::%2").arg(player->objectName()).arg(mark), ".", objectName());
            if (!invoke) continue;
            room->addPlayerMark(p, "&jinxiongshu_num_lun");

            if (p->isDead() || player->isKongcheng()) continue;

            int id = room->askForCardChosen(p, player, "h", objectName());
            room->showCard(player, id);
            player->tag["JinXiongshuShowCard_" + p->objectName()] = id + 1;

            const Card *c = Sanguosha->getCard(id);
            QString name = c->objectName();
            if (c->isKindOf("Slash"))
                name = "slash";

            int guess = p->askForSkillInvoke("jinxiongshu_guess", QString("jinxiongshu_guess:%1::%2").arg(player->objectName()).arg(name)) ? 2 : 1;
            room->setPlayerMark(p, "jinxiongshu_show_" + name + "-PlayClear", guess);
        }
        return false;
    }
};

class JinXiongshuEffect : public TriggerSkill
{
public:
    JinXiongshuEffect() : TriggerSkill("#jinxiongshu")
    {
        events << PreCardUsed << EventPhaseEnd;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    int getMark(ServerPlayer *player, QString _mark) const
    {
        int mark = 0;
        QString mark_name = "jinxiongshu_" + _mark + "_";
        foreach (QString m, player->getMarkNames()) {
            if (!m.startsWith(mark_name) || player->getMark(m) <= 0 || !m.endsWith("-PlayClear")) continue;
            mark = player->getMark(m);
            break;
        }
        return mark;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseEnd) {
            if (player->getPhase() != Player::Play) return false;

            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                int id = player->tag["JinXiongshuShowCard_" + p->objectName()].toInt() - 1;
                player->tag.remove("JinXiongshuShowCard_" + p->objectName());

                int guess = getMark(p, "show");
                if (guess <= 0) continue;

                room->sendCompulsoryTriggerLog(p, "jinxiongshu", true, true);

                int use = getMark(p, "used");
                if ((guess == 2 && use == 1) || (guess == 1 && use <= 0))
                    room->damage(DamageStruct("jinxiongshu", p, player));
                else {
                    if (id < 0) continue;
                    room->obtainCard(p, id);
                }
            }
        } else {
            const Card *card = NULL;
            if (event == PreCardUsed)
                card = data.value<CardUseStruct>().card;
            if (!card || card->isKindOf("SkillCard")) return false;

            QString name = card->objectName();
            if (card->isKindOf("Slash"))
                name = "slash";

            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (p->getMark("jinxiongshu_show_" + name + "-PlayClear") <= 0) continue;
                room->setPlayerMark(p, "jinxiongshu_used_" + name + "-PlayClear", 1);
            }
        }
        return false;
    }
};

class JinJianhui : public TriggerSkill
{
public:
    JinJianhui() : TriggerSkill("jinjianhui")
    {
        events << Damage << Damaged;
        frequency = Compulsory;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        ServerPlayer *last = player->tag["JinJianhuiDamageYou"].value<ServerPlayer *>();

        if (event == Damage) {
            if (!player->hasSkill(this)) return false;
            if (damage.to && damage.to == last) {
                room->sendCompulsoryTriggerLog(player, this);
                player->drawCards(1, objectName());
            }
        } else {
            if (!damage.from) return false;
            player->tag["JinJianhuiDamageYou"] = QVariant::fromValue(damage.from);

            if (!player->hasSkill(this)) return false;
            if (damage.from == last && last->canDiscard(last, "he")) {
                room->sendCompulsoryTriggerLog(player, this);
                room->askForDiscard(damage.from, objectName(), 1, 1, false, true);
            }
        }
        return false;
    }
};

JinBingxinCard::JinBingxinCard()
{
    mute = true;
    handling_method = Card::MethodUse;
	//target_fixed = true;
}

bool JinBingxinCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
        Card *card = NULL;
        if (!user_string.isEmpty()){
            card = Sanguosha->cloneCard(user_string.split("+").first());
			card->deleteLater();
        }
        return card && card->targetFilter(targets, to_select, Self) && !Self->isProhibited(to_select, card, targets);
    }
    const Card *card = Self->tag.value("jinbingxin").value<const Card *>();
    return card && card->targetFilter(targets, to_select, Self) && !Self->isProhibited(to_select, card, targets);
}

bool JinBingxinCard::targetFixed() const
{
    if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
        Card *card = NULL;
        if (!user_string.isEmpty()){
            card = Sanguosha->cloneCard(user_string.split("+").first());
			card->deleteLater();
		}
        return card && card->targetFixed();
    }
    const Card *card = Self->tag.value("jinbingxin").value<const Card *>();
    return card && card->targetFixed();
}

bool JinBingxinCard::targetsFeasible(const QList<const Player *> &targets, const Player *Self) const
{
    if (Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
        Card *card = NULL;
        if (!user_string.isEmpty()){
            card = Sanguosha->cloneCard(user_string.split("+").first());
			card->deleteLater();
		}
        return card && card->targetsFeasible(targets, Self);
    }
    const Card *card = Self->tag.value("jinbingxin").value<const Card *>();
    return card && card->targetsFeasible(targets, Self);
}

const Card *JinBingxinCard::validate(CardUseStruct &card_use) const
{
    Room *room = card_use.from->getRoom();

    QString to_yizan = user_string;
    if ((user_string.contains("slash") || user_string.contains("Slash"))
		&& Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
        QStringList guhuo_list = Sanguosha->getSlashNames();
        if (guhuo_list.isEmpty()) guhuo_list << "slash";
        to_yizan = room->askForChoice(card_use.from, "jinbingxin_slash", guhuo_list.join("+"));
    }

    Card *use_card = Sanguosha->cloneCard(to_yizan);
    use_card->setSkillName("jinbingxin");
	use_card->deleteLater();/*
	if(!use_card->targetFixed()&&card_use.to.isEmpty()){
		room->setPlayerProperty(card_use.from,"jinbingxinUse",to_yizan);
		if(room->askForCard(card_use.from,"@@jinbingxin","jinbingxin0:"+to_yizan,QVariant::fromValue(card_use),Card::MethodUse,NULL,true)){
			card_use.clientReply();
		}else
			return NULL;
	}*/
    card_use.from->drawCards(1, "jinbingxin");
    room->addPlayerMark(card_use.from, "jinbingxin_guhuo_remove_" + to_yizan + "-Clear");
    if (use_card->isKindOf("Slash"))
        room->addPlayerMark(card_use.from, "jinbingxin_guhuo_remove_normal_slash-Clear");
    return use_card;
}

const Card *JinBingxinCard::validateInResponse(ServerPlayer *player) const
{
    Room *room = player->getRoom();

    QString to_yizan;
    if (user_string == "peach+analeptic") {
        QStringList guhuo_list;
        guhuo_list << "peach";
        if (Sanguosha->hasCard("analeptic")) guhuo_list << "analeptic";
        to_yizan = room->askForChoice(player, "jinbingxin_saveself", guhuo_list.join("+"));
    } else if (user_string.contains("slash") || user_string.contains("Slash")) {
        QStringList guhuo_list = Sanguosha->getSlashNames();
        if (guhuo_list.isEmpty()) guhuo_list << "slash";
        to_yizan = room->askForChoice(player, "jinbingxin_slash", guhuo_list.join("+"));
    } else
        to_yizan = user_string;

    Card *use_card = Sanguosha->cloneCard(to_yizan);
    use_card->setSkillName("jinbingxin");

    player->drawCards(1, "jinbingxin");
    room->addPlayerMark(player, "jinbingxin_guhuo_remove_" + to_yizan + "-Clear");
    if (use_card->isKindOf("Slash"))
        room->addPlayerMark(player, "jinbingxin_guhuo_remove_normal_slash-Clear");
	use_card->deleteLater();
    return use_card;
}

class JinBingxin : public ZeroCardViewAsSkill
{
public:
    JinBingxin() : ZeroCardViewAsSkill("jinbingxin")
    {
    }

    QDialog *getDialog() const
    {
        return GuhuoDialog::getInstance("jinbingxin", true, false);
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        if (player->getHandcardNum() != player->getHp()) return false;
        if (player->isKongcheng()) return true;
        const Card *card = player->getHandcards().first();
        foreach (const Card *c, player->getHandcards()) {
            if (!c->sameColorWith(card))
                return false;
        }
        return true;
    }

    bool isEnabledAtResponse(const Player *player, const QString &pattern) const
    {
        if (Sanguosha->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE) return false;
        if (pattern == "peach" && player->getMark("Global_PreventPeach") > 0) return false;
        if (player->getHandcardNum() != player->getHp()) return false;
        if (!player->isKongcheng()) {
            const Card *card = player->getHandcards().first();
            foreach (const Card *c, player->getHandcards()) {
                if (!c->sameColorWith(card)) return false;
            }
        }
		if(pattern.contains(",")){
			foreach (QString name, pattern.split(",")) {
				if(player->getMark("jinbingxin_guhuo_remove_"+name+"-Clear")>0)
					continue;
				Card *card = Sanguosha->cloneCard(name);
				if (!card) continue;
				card->setSkillName(objectName());
				card->deleteLater();
				if (card->isKindOf("BasicCard"))
					return true;
			}
		}else{
			foreach (QString name, pattern.split("+")) {
				if(player->getMark("jinbingxin_guhuo_remove_"+name+"-Clear")>0)
					continue;
				Card *card = Sanguosha->cloneCard(name);
				if (!card) continue;
				card->setSkillName(objectName());
				card->deleteLater();
				if (card->isKindOf("BasicCard"))
					return true;
			}
		}
        return pattern=="@@jinbingxin";
    }

    const Card *viewAs() const
    {
        QString pattern = Sanguosha->getCurrentCardUsePattern();
		if(pattern=="@@jinbingxin"){
			pattern = Self->property("jinbingxinUse").toString();
			Card *use_card = Sanguosha->cloneCard(pattern);
			use_card->setSkillName("jinbingxin");
			return use_card;
		}else if (Sanguosha->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE) {
            JinBingxinCard *c = new JinBingxinCard;
            c->setUserString(pattern);
            return c;
        }
        const Card *c = Self->tag.value("jinbingxin").value<const Card *>();
        if (c && c->isAvailable(Self)) {
            JinBingxinCard *cc = new JinBingxinCard;
            cc->setUserString(c->objectName());
            return cc;
        }
        return NULL;
    }
};

JiePackage::JiePackage()
    : Package("jie_package")
{
    General *jin_zhongyan = new General(this, "jin_zhongyan", "jin", 3, false);
    jin_zhongyan->addSkill(new JinBolan);
    jin_zhongyan->addSkill(new JinBolanLose);
    jin_zhongyan->addSkill(new JinYifa);
    jin_zhongyan->addSkill(new JinYifaMax);
    related_skills.insertMulti("jinbolan", "#jinbolan");
    related_skills.insertMulti("jinyifa", "#jinyifa");

    General *jin_xinchang = new General(this, "jin_xinchang", "jin", 3);
    jin_xinchang->addSkill(new JinCanmou);
    jin_xinchang->addSkill(new JinCongjian);
    jin_xinchang->addSkill(new JinCongjianEffect);
    related_skills.insertMulti("jincongjian", "#jincongjian-effect");

    General *jin_jiachong = new General(this, "jin_jiachong", "jin", 3);
    jin_jiachong->addSkill(new JinXiongshu);
    jin_jiachong->addSkill(new JinXiongshuEffect);
    jin_jiachong->addSkill(new JinJianhui);
    related_skills.insertMulti("jinxiongshu", "#jinxiongshu");

    General *jin_wangxiang = new General(this, "jin_wangxiang", "jin", 3);
    jin_wangxiang->addSkill(new JinBingxin);

    addMetaObject<JinBolanSkillCard>();
    addMetaObject<JinBingxinCard>();

    skills << new JinBolanSkill;
}

ADD_PACKAGE(Jie)
