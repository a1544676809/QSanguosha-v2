#include "sp.h"
//#include "client.h"
//#include "general.h"
//#include "skill.h"
//#include "standard-generals.h"
#include "engine.h"
#include "maneuvering.h"
#include "json.h"
#include "settings.h"
#include "clientplayer.h"
//#include "util.h"
#include "wrapped-card.h"
#include "room.h"
#include "roomthread.h"
#include "yjcm2013.h"
#include "wind.h"

class SPMoonSpearSkill : public WeaponSkill
{
public:
    SPMoonSpearSkill() : WeaponSkill("sp_moonspear")
    {
        events << CardUsed << CardResponded;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->hasFlag("CurrentPlayer"))
            return false;

        const Card *card = NULL;
        if (triggerEvent == CardUsed) {
            CardUseStruct card_use = data.value<CardUseStruct>();
            card = card_use.card;
        } else if (triggerEvent == CardResponded) {
            card = data.value<CardResponseStruct>().m_card;
        }

        if (card == NULL || !card->isBlack()
            || (card->getHandlingMethod() != Card::MethodUse && card->getHandlingMethod() != Card::MethodResponse))
            return false;

        QList<ServerPlayer *> targets;
        foreach (ServerPlayer *tmp, room->getAlivePlayers()) {
            if (player->inMyAttackRange(tmp))
                targets << tmp;
        }
        if (targets.isEmpty()) return false;

        ServerPlayer *target = room->askForPlayerChosen(player, targets, objectName(), "@sp_moonspear", true, true);
        if (!target) return false;
        room->setEmotion(player, "weapon/moonspear");
        if (!room->askForCard(target, "jink", "@moon-spear-jink", QVariant(), Card::MethodResponse, player))
            room->damage(DamageStruct(objectName(), player, target));
        return false;
    }
};

SPMoonSpear::SPMoonSpear(Suit suit, int number)
    : Weapon(suit, number, 3)
{
    setObjectName("sp_moonspear");
}

class MoonSpearSkill : public WeaponSkill
{
public:
    MoonSpearSkill() : WeaponSkill("moon_spear")
    {
        events << PreCardUsed << CardUsed << CardResponded;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->hasFlag("CurrentPlayer"))
            return false;
        if (triggerEvent == PreCardUsed){
            CardUseStruct use = data.value<CardUseStruct>();
			if (use.card->isKindOf("Slash")&&player->hasFlag("MoonspearUse")){
				player->setFlags("-MoonspearUse");
				room->setEmotion(player, "weapon/moonspear");
				LogMessage log;
				log.type = "#InvokeSkill";
				log.from = player;
				log.arg = "moon_spear";
				room->sendLog(log);
				room->notifySkillInvoked(player, "moon_spear");
			}
            return false;
		}

        const Card *card = NULL;
        if (triggerEvent == CardUsed)
            card = data.value<CardUseStruct>().card;
        else if (triggerEvent == CardResponded)
            card = data.value<CardResponseStruct>().m_card;

        if (!card || !card->isBlack() || (card->getHandlingMethod() != Card::MethodUse && card->getHandlingMethod() != Card::MethodResponse))
            return false;

        player->setFlags("MoonspearUse");
        room->askForUseCard(player, "slash", "@moon-spear-slash", -1, Card::MethodUse, false);
        player->setFlags("-MoonspearUse");

        return false;
    }
};

MoonSpear::MoonSpear(Suit suit, int number)
    : Weapon(suit, number, 3)
{
    setObjectName("moon_spear");
}

SPCardPackage::SPCardPackage()
    : Package("sp_cards")
{
    (new SPMoonSpear)->setParent(this);

    Card *moon_spear = new MoonSpear;
    moon_spear->setParent(this);

    skills << new SPMoonSpearSkill << new MoonSpearSkill;

    type = CardPack;
}

ADD_PACKAGE(SPCard)

HegemonySPPackage::HegemonySPPackage()
: Package("hegemony_sp")
{
    General *sp_heg_zhouyu = new General(this, "sp_heg_zhouyu", "wu", 3, true, true); // GSP 001
    sp_heg_zhouyu->addSkill("nosyingzi");
    sp_heg_zhouyu->addSkill("nosfanjian");

    General *sp_heg_xiaoqiao = new General(this, "sp_heg_xiaoqiao", "wu", 3, false, true); // GSP 002
    sp_heg_xiaoqiao->addSkill("tianxiang");
    sp_heg_xiaoqiao->addSkill("hongyan");
}

ADD_PACKAGE(HegemonySP)

class Jilei : public TriggerSkill
{
public:
    Jilei() : TriggerSkill("jilei")
    {
        events << Damaged;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *yangxiu, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        ServerPlayer *current = room->getCurrent();
        if (!current || current->getPhase() == Player::NotActive || current->isDead() || !damage.from)
            return false;

        if (room->askForSkillInvoke(yangxiu, objectName(), data)) {
            QString choice = room->askForChoice(yangxiu, objectName(), "BasicCard+EquipCard+TrickCard");
            room->broadcastSkillInvoke(objectName());

            LogMessage log;
            log.type = "#Jilei";
            log.from = damage.from;
            log.arg = choice;
            room->sendLog(log);

            QStringList jilei_list = damage.from->tag[objectName()].toStringList();
            if (jilei_list.contains(choice)) return false;
            jilei_list.append(choice);
            damage.from->tag[objectName()] = QVariant::fromValue(jilei_list);
            QString _type = choice + "|.|.|hand"; // Handcards only
            room->setPlayerCardLimitation(damage.from, "use,response,discard", _type, true);

            QString type_name = choice.replace("Card", "").toLower();
            if (damage.from->getMark("@jilei_" + type_name) == 0)
                room->addPlayerMark(damage.from, "@jilei_" + type_name);
        }

        return false;
    }
};

class JileiClear : public TriggerSkill
{
public:
    JileiClear() : TriggerSkill("#jilei-clear")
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
        QList<ServerPlayer *> players = room->getAllPlayers();
        foreach (ServerPlayer *player, players) {
            QStringList jilei_list = player->tag["jilei"].toStringList();
            if (!jilei_list.isEmpty()) {
                LogMessage log;
                log.type = "#JileiClear";
                log.from = player;
                room->sendLog(log);

                foreach (QString jilei_type, jilei_list) {
                    room->removePlayerCardLimitation(player, "use,response,discard", jilei_type + "|.|.|hand$1");
                    QString type_name = jilei_type.replace("Card", "").toLower();
                    room->setPlayerMark(player, "@jilei_" + type_name, 0);
                }
                player->tag.remove("jilei");
            }
        }

        return false;
    }
};

class Danlao : public TriggerSkill
{
public:
    Danlao() : TriggerSkill("danlao")
    {
        events << TargetConfirmed;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.to.length() <= 1 || !use.to.contains(player)
            || !use.card->isKindOf("TrickCard")
            || !room->askForSkillInvoke(player, objectName(), data))
            return false;

        room->broadcastSkillInvoke(objectName());
        player->setFlags("-DanlaoTarget");
        player->setFlags("DanlaoTarget");
        player->drawCards(1, objectName());
        if (player->isAlive() && player->hasFlag("DanlaoTarget")) {
            player->setFlags("-DanlaoTarget");
            use.nullified_list << player->objectName();
            data = QVariant::fromValue(use);
        }
        return false;
    }
};

Yongsi::Yongsi() : TriggerSkill("yongsi")
{
    events << DrawNCards << EventPhaseStart;
    frequency = Compulsory;
}

int Yongsi::getKingdoms(ServerPlayer *yuanshu) const
{
    QSet<QString> kingdom_set;
    Room *room = yuanshu->getRoom();
    foreach(ServerPlayer *p, room->getAlivePlayers())
        kingdom_set << p->getKingdom();

    return kingdom_set.size();
}

bool Yongsi::trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *yuanshu, QVariant &data) const
{
    if (triggerEvent == DrawNCards) {
        int x = getKingdoms(yuanshu);
        data = data.toInt() + x;

        Room *room = yuanshu->getRoom();
        LogMessage log;
        log.type = "#YongsiGood";
        log.from = yuanshu;
        log.arg = QString::number(x);
        log.arg2 = objectName();
        room->sendLog(log);
        room->notifySkillInvoked(yuanshu, objectName());

        room->broadcastSkillInvoke("yongsi", x % 2 + 1);
    } else if (triggerEvent == EventPhaseStart && yuanshu->getPhase() == Player::Discard) {
        int x = getKingdoms(yuanshu);
        LogMessage log;
        log.type = yuanshu->getCardCount() > x ? "#YongsiBad" : "#YongsiWorst";
        log.from = yuanshu;
        log.arg = QString::number(log.type == "#YongsiBad" ? x : yuanshu->getCardCount());
        log.arg2 = objectName();
        room->sendLog(log);
        room->notifySkillInvoked(yuanshu, objectName());
        if (x > 0)
            room->askForDiscard(yuanshu, "yongsi", x, x, false, true);
    }

    return false;
}

class WeidiViewAsSkill : public ViewAsSkill
{
public:
    WeidiViewAsSkill() : ViewAsSkill("weidi")
    {
    }

    static QList<const ViewAsSkill *> getLordViewAsSkills(const Player *player)
    {
        const Player *lord = NULL;
        foreach (const Player *p, player->getAliveSiblings()) {
            if (p->isLord()) {
                lord = p;
                break;
            }
        }
        if (!lord) return QList<const ViewAsSkill *>();

        QList<const ViewAsSkill *> vs_skills;
        foreach (const Skill *skill, lord->getVisibleSkillList()) {
            if (skill->isLordSkill() && player->hasLordSkill(skill->objectName())) {
                const ViewAsSkill *vs = ViewAsSkill::parseViewAsSkill(skill);
                if (vs)
                    vs_skills << vs;
            }
        }
        return vs_skills;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        QList<const ViewAsSkill *> vs_skills = getLordViewAsSkills(player);
        foreach (const ViewAsSkill *skill, vs_skills) {
            if (skill->isEnabledAtPlay(player))
                return true;
        }
        return false;
    }

    bool isEnabledAtResponse(const Player *player, const QString &pattern) const
    {
        QList<const ViewAsSkill *> vs_skills = getLordViewAsSkills(player);
        foreach (const ViewAsSkill *skill, vs_skills) {
            if (skill->isEnabledAtResponse(player, pattern))
                return true;
        }
        return false;
    }

    bool isEnabledAtNullification(const ServerPlayer *player) const
    {
        QList<const ViewAsSkill *> vs_skills = getLordViewAsSkills(player);
        foreach (const ViewAsSkill *skill, vs_skills) {
            if (skill->isEnabledAtNullification(player))
                return true;
        }
        return false;
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        QString skill_name = Self->tag["weidi"].toString();
        if (skill_name.isEmpty()) return false;
        const ViewAsSkill *vs_skill = Sanguosha->getViewAsSkill(skill_name);
        if (vs_skill) return vs_skill->viewFilter(selected, to_select);
        return false;
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        QString skill_name = Self->tag["weidi"].toString();
        if (skill_name.isEmpty()) return NULL;
        const ViewAsSkill *vs_skill = Sanguosha->getViewAsSkill(skill_name);
        if (vs_skill) return vs_skill->viewAs(cards);
        return NULL;
    }
};

WeidiDialog *WeidiDialog::getInstance()
{
    static WeidiDialog *instance;
    if (instance == NULL)
        instance = new WeidiDialog();

    return instance;
}

WeidiDialog::WeidiDialog()
{
    setObjectName("weidi");
    setWindowTitle(Sanguosha->translate("weidi"));
    group = new QButtonGroup(this);

    button_layout = new QVBoxLayout;
    setLayout(button_layout);
    connect(group, SIGNAL(buttonClicked(QAbstractButton *)), this, SLOT(selectSkill(QAbstractButton *)));
}

void WeidiDialog::popup()
{
    Self->tag.remove(objectName());
    foreach (QAbstractButton *button, group->buttons()) {
        button_layout->removeWidget(button);
        group->removeButton(button);
        delete button;
    }

    QList<const ViewAsSkill *> vs_skills = WeidiViewAsSkill::getLordViewAsSkills(Self);
    int count = 0;
    QString name;
    foreach (const ViewAsSkill *skill, vs_skills) {
        QAbstractButton *button = createSkillButton(skill->objectName());
        button->setEnabled(skill->isAvailable(Self, Sanguosha->currentRoomState()->getCurrentCardUseReason(),
            Sanguosha->currentRoomState()->getCurrentCardUsePattern()));
        if (button->isEnabled()) {
            count++;
            name = skill->objectName();
        }
        button_layout->addWidget(button);
    }

    if (count == 0) {
        emit onButtonClick();
        return;
    } else if (count == 1) {
        Self->tag[objectName()] = name;
        emit onButtonClick();
        return;
    }

    exec();
}

void WeidiDialog::selectSkill(QAbstractButton *button)
{
    Self->tag[objectName()] = button->objectName();
    emit onButtonClick();
    accept();
}

QAbstractButton *WeidiDialog::createSkillButton(const QString &skill_name)
{
    const Skill *skill = Sanguosha->getSkill(skill_name);
    if (!skill) return NULL;

    QCommandLinkButton *button = new QCommandLinkButton(Sanguosha->translate(skill_name));
    button->setObjectName(skill_name);
    button->setToolTip(skill->getDescription(Self));

    group->addButton(button);
    return button;
}

class Weidi : public GameStartSkill
{
public:
    Weidi() : GameStartSkill("weidi")
    {
        frequency = Compulsory;
        view_as_skill = new WeidiViewAsSkill;
    }

    void onGameStart(ServerPlayer *) const
    {
        return;
    }

    QDialog *getDialog() const
    {
        return WeidiDialog::getInstance();
    }
};

class Yicong : public DistanceSkill
{
public:
    Yicong() : DistanceSkill("yicong")
    {
    }

    int getCorrect(const Player *from, const Player *to) const
    {
        int correct = 0;
        if (from->hasSkill(this) && from->getHp() > 2)
            correct--;
        if (to->hasSkill(this) && to->getHp() <= 2)
            correct++;

        return correct;
    }
};

class YicongEffect : public TriggerSkill
{
public:
    YicongEffect() : TriggerSkill("#yicong-effect")
    {
        events << HpChanged;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        int hp = player->getHp();
        int index = 0;
        int reduce = 0;
        if (data.canConvert<RecoverStruct>()) {
            int rec = data.value<RecoverStruct>().recover;
            if (hp > 2 && hp - rec <= 2)
                index = 1;
        } else {
            if (data.canConvert<DamageStruct>()) {
                DamageStruct damage = data.value<DamageStruct>();
                reduce = damage.damage;
            } else if (!data.isNull()) {
                reduce = data.toInt();
            }
            if (hp <= 2 && hp + reduce > 2)
                index = 2;
        }

        if (index > 0) {
            if (player->getGeneralName() == "gongsunzan"
                || (player->getGeneralName() != "st_gongsunzan" && player->getGeneral2Name() == "gongsunzan"))
                index += 2;
            room->broadcastSkillInvoke("yicong", index);
        }
        return false;
    }
};

class Danji : public PhaseChangeSkill
{
public:
    Danji() : PhaseChangeSkill("danji")
    { // What a silly skill!
        frequency = Wake;
    }

    bool canWake(TriggerEvent, ServerPlayer *player, QVariant &, Room *room) const
    {
        if (player->getPhase() != Player::Start || player->getMark(objectName()) > 0) return false;
        if (player->canWake(objectName())) return true;
        if (player->getHandcardNum() > player->getHp()) {
            ServerPlayer *the_lord = room->getLord();
            if (the_lord && (the_lord->getGeneralName().contains("caocao") || the_lord->getGeneral2Name().contains("caocao"))) {
                LogMessage log;
                log.type = "#DanjiWake";
                log.from = player;
                log.arg = QString::number(player->getHandcardNum());
                log.arg2 = QString::number(player->getHp());
                room->sendLog(log);
                room->broadcastSkillInvoke(objectName());
                return true;
            }
        }
        return false;
    }

    bool onPhaseChange(ServerPlayer *guanyu, Room *room) const
    {
        room->notifySkillInvoked(guanyu, objectName());

        //room->doLightbox("$DanjiAnimate", 5000);
        room->doSuperLightbox(guanyu, "danji");

        room->setPlayerMark(guanyu, "danji", 1);
        if (room->changeMaxHpForAwakenSkill(guanyu, -1, objectName()) && guanyu->getMark("danji") == 1)
            room->acquireSkill(guanyu, "mashu");
        return false;
    }
};

YuanhuCard::YuanhuCard()
{
    mute = true;
    will_throw = false;
    handling_method = Card::MethodNone;
}

bool YuanhuCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *) const
{
    if (!targets.isEmpty())
        return false;

    const Card *card = Sanguosha->getCard(subcards.first());
    const EquipCard *equip = qobject_cast<const EquipCard *>(card->getRealCard());
    int equip_index = static_cast<int>(equip->location());
    return to_select->getEquip(equip_index) == NULL;
}

void YuanhuCard::onUse(Room *room, CardUseStruct &card_use) const
{
    int index = -1;
    if (card_use.to.first() == card_use.from)
        index = 5;
    else if (card_use.to.first()->getGeneralName().contains("caocao"))
        index = 4;
    else {
        const Card *card = Sanguosha->getCard(card_use.card->getSubcards().first());
        if (card->isKindOf("Weapon"))
            index = 1;
        else if (card->isKindOf("Armor"))
            index = 2;
        else if (card->isKindOf("Horse"))
            index = 3;
    }
    room->broadcastSkillInvoke("yuanhu", index);
    SkillCard::onUse(room, card_use);
}

void YuanhuCard::onEffect(CardEffectStruct &effect) const
{
    ServerPlayer *caohong = effect.from;
    Room *room = caohong->getRoom();
    room->moveCardTo(this, caohong, effect.to, Player::PlaceEquip,
        CardMoveReason(CardMoveReason::S_REASON_PUT, caohong->objectName(), "yuanhu", QString()));

    const Card *card = Sanguosha->getCard(subcards.first());

    LogMessage log;
    log.type = "$ZhijianEquip";
    log.from = effect.to;
    log.card_str = QString::number(card->getEffectiveId());
    room->sendLog(log);

    if (card->isKindOf("Weapon")) {
        QList<ServerPlayer *> targets;
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (effect.to->distanceTo(p) == 1 && caohong->canDiscard(p, "hej"))
                targets << p;
        }
        if (!targets.isEmpty()) {
            ServerPlayer *to_dismantle = room->askForPlayerChosen(caohong, targets, "yuanhu", "@yuanhu-discard:" + effect.to->objectName());
            int card_id = room->askForCardChosen(caohong, to_dismantle, "hej", "yuanhu", false, Card::MethodDiscard);
            room->throwCard(Sanguosha->getCard(card_id), to_dismantle, caohong);
        }
    } else if (card->isKindOf("Armor")) {
        effect.to->drawCards(1, "yuanhu");
    } else if (card->isKindOf("Horse")) {
        room->recover(effect.to, RecoverStruct("yuanhu", effect.from));
    }
}

class YuanhuViewAsSkill : public OneCardViewAsSkill
{
public:
    YuanhuViewAsSkill() : OneCardViewAsSkill("yuanhu")
    {
        filter_pattern = "EquipCard";
        response_pattern = "@@yuanhu";
    }

    const Card *viewAs(const Card *originalcard) const
    {
        YuanhuCard *first = new YuanhuCard;
        first->addSubcard(originalcard->getId());
        first->setSkillName(objectName());
        return first;
    }
};

class Yuanhu : public PhaseChangeSkill
{
public:
    Yuanhu() : PhaseChangeSkill("yuanhu")
    {
        view_as_skill = new YuanhuViewAsSkill;
    }

    bool onPhaseChange(ServerPlayer *target, Room *room) const
    {
        if (target->getPhase() == Player::Finish && !target->isNude())
            room->askForUseCard(target, "@@yuanhu", "@yuanhu-equip", -1, Card::MethodNone);
        return false;
    }
};

XuejiCard::XuejiCard()
{
}

bool XuejiCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return Self->inMyAttackRange(to_select, subcards) && targets.length() < Self->getLostHp() && to_select != Self;
}

void XuejiCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const
{
    DamageStruct damage;
    damage.from = source;
    damage.reason = "xueji";

    foreach (ServerPlayer *p, targets) {
        damage.to = p;
        room->damage(damage);
    }
    foreach (ServerPlayer *p, targets) {
        if (p->isAlive())
            p->drawCards(1, "xueji");
    }
}

class Xueji : public OneCardViewAsSkill
{
public:
    Xueji() : OneCardViewAsSkill("xueji")
    {
        filter_pattern = ".|red!";
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getLostHp() > 0 && player->canDiscard(player, "he") && !player->hasUsed("XuejiCard");
    }

    const Card *viewAs(const Card *originalcard) const
    {
        XuejiCard *first = new XuejiCard;
        first->addSubcard(originalcard->getId());
        first->setSkillName(objectName());
        return first;
    }
};

class Huxiao : public TargetModSkill
{
public:
    Huxiao() : TargetModSkill("huxiao")
    {
    }

    int getResidueNum(const Player *from, const Card *, const Player *) const
    {
        if (from->hasSkill(this))
            return from->getMark(objectName());
        else
            return 0;
    }
};

class HuxiaoCount : public TriggerSkill
{
public:
    HuxiaoCount() : TriggerSkill("#huxiao-count")
    {
        events << CardOffset << EventPhaseChanging;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == CardOffset) {
            CardEffectStruct effect = data.value<CardEffectStruct>();
            if (player->getPhase() == Player::Play&&effect.card->isKindOf("Slash"))
                room->addPlayerMark(player, "huxiao");
        } else if (triggerEvent == EventPhaseChanging) {
            PhaseChangeStruct change = data.value<PhaseChangeStruct>();
            if (change.from == Player::Play)
                if (player->getMark("huxiao") > 0)
                    room->setPlayerMark(player, "huxiao", 0);
        }

        return false;
    }
};

class HuxiaoClear : public DetachEffectSkill
{
public:
    HuxiaoClear() : DetachEffectSkill("huxiao")
    {
    }

    void onSkillDetached(Room *room, ServerPlayer *player) const
    {
        room->setPlayerMark(player, "huxiao", 0);
    }
};

class Wuji : public PhaseChangeSkill
{
public:
    Wuji() : PhaseChangeSkill("wuji")
    {
        frequency = Wake;
    }

    bool canWake(TriggerEvent, ServerPlayer *player, QVariant &, Room *room) const
    {
        if (player->getPhase() != Player::Finish || player->getMark(objectName()) > 0) return false;
        if (player->canWake(objectName())) return true;
        if (player->getMark("damage_point_round") >= 3) {
            LogMessage log;
            log.type = "#WujiWake";
            log.from = player;
            log.arg = QString::number(player->getMark("damage_point_round"));
            log.arg2 = objectName();
            room->sendLog(log);
            return true;
        }
        return false;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        room->notifySkillInvoked(player, objectName());

        room->broadcastSkillInvoke(objectName());
        //room->doLightbox("$WujiAnimate", 4000);

        room->doSuperLightbox(player, "wuji");

        room->setPlayerMark(player, "wuji", 1);
        if (room->changeMaxHpForAwakenSkill(player, 1, objectName())) {
            room->recover(player, RecoverStruct("wuji", player));
            if (player->getMark("wuji") == 1)
                room->detachSkillFromPlayer(player, "huxiao");
        }

        return false;
    }
};

class Baobian : public TriggerSkill
{
public:
    Baobian() : TriggerSkill("baobian")
    {
        events << GameStart << HpChanged << MaxHpChanged << EventAcquireSkill << EventLoseSkill;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == EventLoseSkill) {
            if (data.toString() == objectName()) {
                QStringList baobian_skills = player->tag["BaobianSkills"].toStringList();
                QStringList detachList;
                foreach(QString skill_name, baobian_skills)
                    detachList.append("-" + skill_name);
                room->handleAcquireDetachSkills(player, detachList);
                player->tag["BaobianSkills"] = QVariant();
            }
            return false;
        } else if (triggerEvent == EventAcquireSkill) {
            if (data.toString() != objectName()) return false;
        }

        if (!player->isAlive() || !player->hasSkill(this, true)) return false;

        acquired_skills.clear();
        detached_skills.clear();
        BaobianChange(room, player, 1, "shensu");
        BaobianChange(room, player, 2, "paoxiao");
        BaobianChange(room, player, 3, "tiaoxin");
        if (!acquired_skills.isEmpty() || !detached_skills.isEmpty())
            room->handleAcquireDetachSkills(player, acquired_skills + detached_skills);
        return false;
    }

private:
    void BaobianChange(Room *room, ServerPlayer *player, int hp, const QString &skill_name) const
    {
        QStringList baobian_skills = player->tag["BaobianSkills"].toStringList();
        if (player->getHp() <= hp) {
            if (!baobian_skills.contains(skill_name)) {
                room->notifySkillInvoked(player, "baobian");
                if (player->getHp() == hp)
                    room->broadcastSkillInvoke("baobian", 4 - hp);
                acquired_skills.append(skill_name);
                baobian_skills << skill_name;
            }
        } else {
            if (baobian_skills.contains(skill_name)) {
                detached_skills.append("-" + skill_name);
                baobian_skills.removeOne(skill_name);
            }
        }
        player->tag["BaobianSkills"] = QVariant::fromValue(baobian_skills);
    }

    mutable QStringList acquired_skills, detached_skills;
};

class TenyearBaobian : public TriggerSkill
{
public:
    TenyearBaobian() : TriggerSkill("tenyearbaobian")
    {
        events << Damaged;
        frequency = Compulsory;
        waked_skills = "tiaoxin,tenyearpaoxiao,tenyearshensu";
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        foreach (QString sk, waked_skills.split(",")) {
            if (!player->hasSkill(sk, true)) {
                room->sendCompulsoryTriggerLog(player, this);
                room->acquireSkill(player, sk);
                break;
            }
        }
        return false;
    }
};

BifaCard::BifaCard()
{
    will_throw = false;
    handling_method = Card::MethodNone;
}

bool BifaCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && to_select->getPile("bifa").isEmpty() && to_select != Self;
}

void BifaCard::use(Room *, ServerPlayer *source, QList<ServerPlayer *> &targets) const
{
    ServerPlayer *target = targets.first();
    target->tag["BifaSource" + QString::number(getEffectiveId())] = QVariant::fromValue(source);
    target->addToPile("bifa", this, false);
}

class BifaViewAsSkill : public OneCardViewAsSkill
{
public:
    BifaViewAsSkill() : OneCardViewAsSkill("bifa")
    {
        filter_pattern = ".|.|.|hand";
        response_pattern = "@@bifa";
    }

    const Card *viewAs(const Card *originalcard) const
    {
        Card *card = new BifaCard;
        card->addSubcard(originalcard);
        return card;
    }
};

class Bifa : public TriggerSkill
{
public:
    Bifa() : TriggerSkill("bifa")
    {
        events << EventPhaseStart;
        view_as_skill = new BifaViewAsSkill;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (TriggerSkill::triggerable(player) && player->getPhase() == Player::Finish && !player->isKongcheng()) {
            room->askForUseCard(player, "@@bifa", "@bifa-remove", -1, Card::MethodNone);
        } else if (player->getPhase() == Player::RoundStart && player->getPile("bifa").length() > 0) {
            int card_id = player->getPile("bifa").first();
            ServerPlayer *chenlin = player->tag["BifaSource" + QString::number(card_id)].value<ServerPlayer *>();
            QList<int> ids;
            ids << card_id;

            LogMessage log;
            log.type = "$BifaView";
            log.from = player;
            log.card_str = QString::number(card_id);
            log.arg = "bifa";
            room->sendLog(log, player);

            room->fillAG(ids, player);
            const Card *cd = Sanguosha->getCard(card_id);
            QString pattern;
            if (cd->isKindOf("BasicCard"))
                pattern = "BasicCard";
            else if (cd->isKindOf("TrickCard"))
                pattern = "TrickCard";
            else if (cd->isKindOf("EquipCard"))
                pattern = "EquipCard";
            QVariant data_for_ai = QVariant::fromValue(pattern);
            pattern.append("|.|.|hand");
            const Card *to_give = NULL;
            if (!player->isKongcheng() && chenlin && chenlin->isAlive())
                to_give = room->askForCard(player, pattern, "@bifa-give", data_for_ai, Card::MethodNone, chenlin);
            if (chenlin && to_give) {
                room->broadcastSkillInvoke(objectName(), 2);
                CardMoveReason reasonG(CardMoveReason::S_REASON_GIVE, player->objectName(), chenlin->objectName(), "bifa", QString());
                room->obtainCard(chenlin, to_give, reasonG, false);
                CardMoveReason reason(CardMoveReason::S_REASON_EXCHANGE_FROM_PILE, player->objectName(), "bifa", QString());
                room->obtainCard(player, cd, reason, false);
            } else {
                room->broadcastSkillInvoke(objectName(), 3);
                CardMoveReason reason(CardMoveReason::S_REASON_REMOVE_FROM_PILE, QString(), objectName(), QString());
                room->throwCard(cd, reason, NULL);
                room->loseHp(HpLostStruct(player, 1, "bifa", chenlin));
            }
            room->clearAG(player);
            player->tag.remove("BifaSource" + QString::number(card_id));
        }
        return false;
    }

    int getEffectIndex(const ServerPlayer *, const Card *) const
    {
        return 1;
    }
};

SongciCard::SongciCard()
{
    mute = true;
}

bool SongciCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && to_select->getMark("songci" + Self->objectName()) == 0 && to_select->getHandcardNum() != to_select->getHp();
}

void SongciCard::onEffect(CardEffectStruct &effect) const
{
    int handcard_num = effect.to->getHandcardNum();
    int hp = effect.to->getHp();
    Room *room = effect.from->getRoom();
    room->setPlayerMark(effect.to, "@songci", 1);
    room->addPlayerMark(effect.to, "songci" + effect.from->objectName());
    if (handcard_num > hp) {
        room->broadcastSkillInvoke("songci", 2);
        room->askForDiscard(effect.to, "songci", 2, 2, false, true);
    } else if (handcard_num < hp) {
        room->broadcastSkillInvoke("songci", 1);
        effect.to->drawCards(2, "songci");
    }
}

class SongciViewAsSkill : public ZeroCardViewAsSkill
{
public:
    SongciViewAsSkill() : ZeroCardViewAsSkill("songci")
    {
    }

    const Card *viewAs() const
    {
        return new SongciCard;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        if (player->getMark("songci" + player->objectName()) == 0 && player->getHandcardNum() != player->getHp()) return true;
        foreach(const Player *sib, player->getAliveSiblings())
            if (sib->getMark("songci" + player->objectName()) == 0 && sib->getHandcardNum() != sib->getHp())
                return true;
        return false;
    }
};

class Songci : public TriggerSkill
{
public:
    Songci() : TriggerSkill("songci")
    {
        events << Death;
        view_as_skill = new SongciViewAsSkill;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->hasSkill(this);
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DeathStruct death = data.value<DeathStruct>();
        if (death.who != player) return false;
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->getMark("@songci") > 0)
                room->setPlayerMark(p, "@songci", 0);
            if (p->getMark("songci" + player->objectName()) > 0)
                room->setPlayerMark(p, "songci" + player->objectName(), 0);
        }
        return false;
    }
};

class XingwuRecord : public TriggerSkill
{
public:
    XingwuRecord() : TriggerSkill("#xingwu")
    {
        events << PreCardUsed;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent triggerEvent, Room *, ServerPlayer *player, QVariant &data) const
    {
        const Card *card = NULL;
        if (triggerEvent == PreCardUsed)
            card = data.value<CardUseStruct>().card;
        
        if (card && card->getTypeId() != Card::TypeSkill && card->getHandlingMethod() == Card::MethodUse) {
            int n = player->getMark("xingwu");
            if (card->isBlack())
                n |= 1;
            else if (card->isRed())
                n |= 2;
            player->setMark("xingwu", n);
        }
        return false;
    }
};

class Xingwu : public TriggerSkill
{
public:
    Xingwu() : TriggerSkill("xingwu")
    {
        events << EventPhaseStart << CardsMoveOneTime;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == EventPhaseStart) {
            if (player->getPhase() == Player::Discard) {
                int n = player->getMark(objectName());
                bool red_avail = ((n & 2) == 0), black_avail = ((n & 1) == 0);
                if (player->isKongcheng() || (!red_avail && !black_avail))
                    return false;
                QString pattern = ".|.|.|hand";
                if (red_avail != black_avail)
                    pattern = QString(".|%1|.|hand").arg(red_avail ? "red" : "black");
                const Card *card = room->askForCard(player, pattern, "@xingwu", QVariant(), Card::MethodNone);
                if (card) {
                    room->notifySkillInvoked(player, objectName());
                    room->broadcastSkillInvoke(objectName(), 1);

                    LogMessage log;
                    log.type = "#InvokeSkill";
                    log.from = player;
                    log.arg = objectName();
                    room->sendLog(log);

                    player->addToPile(objectName(), card);
                }
            } else if (player->getPhase() == Player::RoundStart) {
                player->setMark(objectName(), 0);
            }
        } else if (triggerEvent == CardsMoveOneTime) {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.to == player && move.to_place == Player::PlaceSpecial && player->getPile(objectName()).length() >= 3) {
                player->clearOnePrivatePile(objectName());
                QList<ServerPlayer *> males;
                foreach (ServerPlayer *p, room->getAlivePlayers()) {
                    if (p->isMale())
                        males << p;
                }
                if (males.isEmpty()) return false;

                ServerPlayer *target = room->askForPlayerChosen(player, males, objectName(), "@xingwu-choose");
                room->broadcastSkillInvoke(objectName(), 2);
                room->damage(DamageStruct(objectName(), player, target, 2));

                if (!player->isAlive()) return false;
                QList<const Card *> equips = target->getEquips();
                if (!equips.isEmpty()) {
                    DummyCard *dummy = new DummyCard;
                    foreach (const Card *equip, equips) {
                        if (player->canDiscard(target, equip->getEffectiveId()))
                            dummy->addSubcard(equip);
                    }
                    if (dummy->subcardsLength() > 0)
                        room->throwCard(dummy, target, player);
                    delete dummy;
                }
            }
        }
        return false;
    }
};

class Luoyan : public TriggerSkill
{
public:
    Luoyan(const QString &luoyan) : TriggerSkill(luoyan), luoyan(luoyan)
    {
        events << CardsMoveOneTime << EventAcquireSkill << EventLoseSkill;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == EventLoseSkill && data.toString() == objectName()) {
            player->setMark(luoyan + "_help", 0);
            room->sendCompulsoryTriggerLog(player, objectName(), true, true);
            QString skills = "-tianxiang|-liuli";
            if (luoyan == "olluoyan")
                skills = "-oltianxiang|-liuli";

            room->handleAcquireDetachSkills(player, skills, true);
        } else if (triggerEvent == EventAcquireSkill && data.toString() == objectName()) {
            if (!player->getPile("xingwu").isEmpty()) {
                player->setMark(luoyan + "_help", 1);
                room->sendCompulsoryTriggerLog(player, objectName(), true, true);

                QString skills = "tianxiang|liuli";
                if (luoyan == "olluoyan")
                    skills = "oltianxiang|liuli";

                room->handleAcquireDetachSkills(player, skills);
            }
        } else if (triggerEvent == CardsMoveOneTime && player->isAlive() && player->hasSkill(this, true)) {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.to == player && move.to_place == Player::PlaceSpecial && move.to_pile_name == "xingwu") {
                if (!player->getPile("xingwu").isEmpty() && player->getMark(luoyan + "_help") <= 0) {
                    player->setMark(luoyan + "_help", 1);
                    room->sendCompulsoryTriggerLog(player, objectName(), true, true);

                    QString skills = "tianxiang|liuli";
                    if (luoyan == "olluoyan")
                        skills = "oltianxiang|liuli";

                    room->handleAcquireDetachSkills(player, skills);
                }
            } else if (move.from == player && move.from_places.contains(Player::PlaceSpecial)
                && move.from_pile_names.contains("xingwu")) {
                if (player->getPile("xingwu").isEmpty() && player->getMark(luoyan + "_help") > 0) {
                    player->setMark(luoyan + "_help", 0);
                    room->sendCompulsoryTriggerLog(player, objectName(), true, true);

                    QString skills = "-tianxiang|-liuli";
                    if (luoyan == "olluoyan")
                        skills = "-oltianxiang|-liuli";

                    room->handleAcquireDetachSkills(player, skills, true);
                }
            }
        }
        return false;
    }

private:
    QString luoyan;
};

OLXingwuCard::OLXingwuCard()
{
    mute = true;
    handling_method = Card::MethodNone;
    will_throw = false;
    m_skillName = "olxingwu";
}

void OLXingwuCard::onEffect(CardEffectStruct &effect) const
{
    ServerPlayer *from = effect.from, *to = effect.to;
    Room *room = from->getRoom();
    from->peiyin(m_skillName, 2);

    if (m_skillName == "tenyearxingwu" || from->getPile("xingwu").contains(subcards.first())) {
        CardMoveReason reason(CardMoveReason::S_REASON_REMOVE_FROM_PILE, from->objectName(), m_skillName, QString());
        room->throwCard(this, reason, NULL);
    } else {
        from->turnOver();
        room->throwCard(this, from, NULL);
    }

    QList<const Card *> equips = to->getEquips();
    if (!equips.isEmpty()) {
        DummyCard *dummy = new DummyCard;
        foreach (const Card *equip, equips) {
            if (from->canDiscard(to, equip->getEffectiveId()))
                dummy->addSubcard(equip);
        }
        if (dummy->subcardsLength() > 0)
            room->throwCard(dummy, to, from);
        delete dummy;
    }

    if (to->isDead()) return;

    int damage = 2;

    if (m_skillName == "tenyearxingwu") {
        damage = 0;
        QList<Card::Suit> suits;
        foreach (int id, subcards) {
            const Card *c = Sanguosha->getCard(id);
            Card::Suit suit = c->getSuit();
            if (suits.contains(suit)) continue;
            suits << suit;
            damage++;
        }
        damage = qMax(damage, 1);
    }

    damage = to->isMale() ? damage : 1;
    room->damage(DamageStruct(m_skillName, from->isAlive() ? from : NULL, to, damage));
}

TenyearXingwuCard::TenyearXingwuCard() : OLXingwuCard()
{
    mute = true;
    handling_method = Card::MethodNone;
    will_throw = false;
    m_skillName = "tenyearxingwu";
}

class OLXingwuVS : public ViewAsSkill
{
public:
    OLXingwuVS(const QString &xingwu) : ViewAsSkill(xingwu), xingwu(xingwu)
    {
        expand_pile = "xingwu";
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        if (selected.length() >= 3) return false;
        if (selected.isEmpty())
            return Self->getPile("xingwu").contains(to_select->getEffectiveId()) ||
                (xingwu == "olxingwu" && Self->getHandcards().contains(to_select) && !Self->isJilei(to_select, true));
        else if (selected.length() == 1) {
            if (Self->getPile("xingwu").contains(selected.first()->getEffectiveId()))
                return selected.length() < 3 && Self->getPile("xingwu").contains(to_select->getEffectiveId());
            else
                return xingwu == "olxingwu" && selected.length() < 2 && Self->getHandcards().contains(to_select) && !Self->isJilei(to_select, true);
        } else if (selected.length() == 2) {
            if (Self->getPile("xingwu").contains(selected.first()->getEffectiveId()))
                return selected.length() < 3 && Self->getPile("xingwu").contains(to_select->getEffectiveId());
            else
                return false;
        }
        return false;
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (cards.isEmpty()) return NULL;
        if (Self->getPile("xingwu").contains(cards.first()->getEffectiveId()) && cards.length() != 3) return NULL;
        if (Self->getHandcards().contains(cards.first()) && cards.length() != 2) return NULL;

        if (xingwu == "olxingwu") {
            OLXingwuCard *c = new OLXingwuCard;
            c->addSubcards(cards);
            return c;
        } else if (xingwu == "tenyearxingwu") {
            TenyearXingwuCard *c = new TenyearXingwuCard;
            c->addSubcards(cards);
            return c;
        }
        return NULL;
    }

    bool isEnabledAtPlay(const Player *) const
    {
        return false;
    }

    bool isEnabledAtResponse(const Player *, const QString &pattern) const
    {
        return pattern == "@@" + xingwu;
    }

private:
    QString xingwu;
};

class OLXingwu : public PhaseChangeSkill
{
public:
    OLXingwu(const QString &xingwu) : PhaseChangeSkill(xingwu), xingwu(xingwu)
    {
        view_as_skill = new OLXingwuVS(xingwu);
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Discard || player->isNude()) return false;
        if (xingwu == "tenyearxingwu" && player->isKongcheng()) return false;

        QString pattern = "..";
        if(xingwu == "tenyearxingwu")
            pattern = ".|.|.|hand";

        const Card *card = room->askForCard(player, pattern, "@" + xingwu + "-card", QVariant(), Card::MethodNone);
        if (!card) return false;
        room->notifySkillInvoked(player, objectName());
        player->peiyin(objectName(), 1);

        LogMessage log;
        log.type = "#InvokeSkill";
        log.from = player;
        log.arg = objectName();
        room->sendLog(log);

        player->addToPile("xingwu", card);

        if (player->isDead()) return false;
        if (player->getPile("xingwu").length() >= 3 || (player->getHandcardNum() >= 2 && xingwu == "olxingwu"))
            room->askForUseCard(player, "@@" + xingwu, "@olxingwu");
        return false;
    }

private:
    QString xingwu;
};

class Yanyu : public TriggerSkill
{
public:
    Yanyu() : TriggerSkill("yanyu")
    {
        events << EventPhaseStart << BeforeCardsMove << EventPhaseChanging;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == EventPhaseStart) {
            ServerPlayer *xiahou = room->findPlayerBySkillName(objectName());
            if (xiahou && player->getPhase() == Player::Play) {
                if (!xiahou->canDiscard(xiahou, "he")) return false;
                const Card *card = room->askForCard(xiahou, "..", "@yanyu-discard", QVariant(), objectName());
                if (card) {
                    room->broadcastSkillInvoke(objectName(), 1);
                    xiahou->addMark("YanyuDiscard" + QString::number(card->getTypeId()), 3);
                }
            }
        } else if (triggerEvent == BeforeCardsMove && TriggerSkill::triggerable(player)) {
            ServerPlayer *current = room->getCurrent();
            if (!current || current->getPhase() != Player::Play) return false;
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.to_place == Player::DiscardPile) {
                QList<int> ids, disabled;
                QList<int> all_ids = move.card_ids;
                foreach (int id, move.card_ids) {
                    const Card *card = Sanguosha->getCard(id);
                    if (player->getMark("YanyuDiscard" + QString::number(card->getTypeId())) > 0)
                        ids << id;
                    else
                        disabled << id;
                }
                if (ids.isEmpty()) return false;
                while (!ids.isEmpty()) {
                    room->fillAG(all_ids, player, disabled);
                    bool only = (all_ids.length() == 1);
                    int card_id = -1;
                    if (only)
                        card_id = ids.first();
                    else
                        card_id = room->askForAG(player, ids, true, objectName());
                    room->clearAG(player);
                    if (card_id == -1) break;
                    if (only)
                        player->setMark("YanyuOnlyId", card_id + 1); // For AI
                    const Card *card = Sanguosha->getCard(card_id);
                    ServerPlayer *target = room->askForPlayerChosen(player, room->getAlivePlayers(), objectName(),
                        QString("@yanyu-give:::%1:%2\\%3").arg(card->objectName())
                        .arg(card->getSuitString() + "_char")
                        .arg(card->getNumberString()),
                        only, true);
                    player->setMark("YanyuOnlyId", 0);
                    if (target) {
                        player->removeMark("YanyuDiscard" + QString::number(card->getTypeId()));
                        Player::Place place = move.from_places.at(move.card_ids.indexOf(card_id));
                        QList<int> _card_id;
                        _card_id << card_id;
                        move.removeCardIds(_card_id);
                        data = QVariant::fromValue(move);
                        ids.removeOne(card_id);
                        disabled << card_id;
                        foreach (int id, ids) {
                            const Card *card = Sanguosha->getCard(id);
                            if (player->getMark("YanyuDiscard" + QString::number(card->getTypeId())) == 0) {
                                ids.removeOne(id);
                                disabled << id;
                            }
                        }
                        if (move.from && move.from->objectName() == target->objectName() && place != Player::PlaceTable) {
                            // just indicate which card she chose...
                            LogMessage log;
                            log.type = "$MoveCard";
                            log.from = target;
                            log.to << target;
                            log.card_str = QString::number(card_id);
                            room->sendLog(log);
                        }

                        room->broadcastSkillInvoke(objectName(), 2);
                        target->obtainCard(card);
                    } else
                        break;
                }
            }
        } else if (triggerEvent == EventPhaseChanging) {
            PhaseChangeStruct change = data.value<PhaseChangeStruct>();
            if (change.to == Player::NotActive) {
                foreach (ServerPlayer *p, room->getAlivePlayers()) {
                    p->setMark("YanyuDiscard1", 0);
                    p->setMark("YanyuDiscard2", 0);
                    p->setMark("YanyuDiscard3", 0);
                }
            }
        }
        return false;
    }
};

class Xiaode : public TriggerSkill
{
public:
    Xiaode() : TriggerSkill("xiaode")
    {
        events << BuryVictim;
    }

    int getPriority(TriggerEvent) const
    {
        return -2;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &) const
    {
        ServerPlayer *xiahoushi = room->findPlayerBySkillName(objectName());
        if (!xiahoushi || !xiahoushi->tag["XiaodeSkill"].toString().isEmpty()) return false;
        QStringList skill_list = xiahoushi->tag["XiaodeVictimSkills"].toStringList();
        if (skill_list.isEmpty()) return false;
        if (!room->askForSkillInvoke(xiahoushi, objectName(), QVariant::fromValue(skill_list))) return false;
        QString skill_name = room->askForChoice(xiahoushi, objectName(), skill_list.join("+"));
        room->broadcastSkillInvoke(objectName());
        xiahoushi->tag["XiaodeSkill"] = skill_name;
        room->acquireSkill(xiahoushi, skill_name);
        return false;
    }
};

class XiaodeEx : public TriggerSkill
{
public:
    XiaodeEx() : TriggerSkill("#xiaode")
    {
        events << EventPhaseChanging << EventLoseSkill << Death;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == EventPhaseChanging) {
            PhaseChangeStruct change = data.value<PhaseChangeStruct>();
            if (change.to == Player::NotActive) {
                QString skill_name = player->tag["XiaodeSkill"].toString();
                if (!skill_name.isEmpty()) {
                    room->detachSkillFromPlayer(player, skill_name, false, true);
                    player->tag.remove("XiaodeSkill");
                }
            }
        } else if (triggerEvent == EventLoseSkill && data.toString() == "xiaode") {
            QString skill_name = player->tag["XiaodeSkill"].toString();
            if (!skill_name.isEmpty()) {
                room->detachSkillFromPlayer(player, skill_name, false, true);
                player->tag.remove("XiaodeSkill");
            }
        } else if (triggerEvent == Death && TriggerSkill::triggerable(player)) {
            DeathStruct death = data.value<DeathStruct>();
            QStringList skill_list;
            skill_list.append(addSkillList(death.who->getGeneral()));
            skill_list.append(addSkillList(death.who->getGeneral2()));
            player->tag["XiaodeVictimSkills"] = QVariant::fromValue(skill_list);
        }
        return false;
    }

private:
    QStringList addSkillList(const General *general) const
    {
        if (!general) return QStringList();
        QStringList skill_list;
        foreach (const Skill *skill, general->getSkillList()) {
            if (skill->isVisible() && !skill->isLordSkill() && skill->getFrequency() != Skill::Wake)
                skill_list.append(skill->objectName());
        }
        return skill_list;
    }
};

ZhoufuCard::ZhoufuCard()
{
    will_throw = false;
    handling_method = Card::MethodNone;
}

bool ZhoufuCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && to_select != Self && to_select->getPile("incantation").isEmpty();
}

void ZhoufuCard::use(Room *, ServerPlayer *source, QList<ServerPlayer *> &targets) const
{
    ServerPlayer *target = targets.first();
    target->tag["ZhoufuSource" + QString::number(getEffectiveId())] = QVariant::fromValue(source);
    target->addToPile("incantation", this);
}

class ZhoufuViewAsSkill : public OneCardViewAsSkill
{
public:
    ZhoufuViewAsSkill() : OneCardViewAsSkill("zhoufu")
    {
        filter_pattern = ".|.|.|hand";
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("ZhoufuCard");
    }

    const Card *viewAs(const Card *originalcard) const
    {
        Card *card = new ZhoufuCard;
        card->addSubcard(originalcard);
        return card;
    }
};

class Zhoufu : public TriggerSkill
{
public:
    Zhoufu() : TriggerSkill("zhoufu")
    {
        events << StartJudge << EventPhaseChanging;
        view_as_skill = new ZhoufuViewAsSkill;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->getPile("incantation").length() > 0;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == StartJudge) {
            int card_id = player->getPile("incantation").first();

            JudgeStruct *judge = data.value<JudgeStruct *>();
            judge->card = Sanguosha->getCard(card_id);

            LogMessage log;
            log.type = "$ZhoufuJudge";
            log.from = player;
            log.arg = objectName();
            log.card_str = QString::number(judge->card->getEffectiveId());
            room->sendLog(log);

            room->moveCardTo(judge->card, NULL, judge->who, Player::PlaceJudge,
                CardMoveReason(CardMoveReason::S_REASON_JUDGE,
                judge->who->objectName(),
                QString(), QString(), judge->reason), true);
            judge->updateResult();
            room->setTag("SkipGameRule", true);
        } else {
            PhaseChangeStruct change = data.value<PhaseChangeStruct>();
            if (change.to == Player::NotActive) {
                int id = player->getPile("incantation").first();
                ServerPlayer *zhangbao = player->tag["ZhoufuSource" + QString::number(id)].value<ServerPlayer *>();
                if (zhangbao && zhangbao->isAlive())
                    zhangbao->obtainCard(Sanguosha->getCard(id));
            }
        }
        return false;
    }
};

class Yingbing : public TriggerSkill
{
public:
    Yingbing() : TriggerSkill("yingbing")
    {
        events << StartJudge;
        frequency = Frequent;
    }

    int getPriority(TriggerEvent) const
    {
        return -1;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        JudgeStruct *judge = data.value<JudgeStruct *>();
        int id = judge->card->getEffectiveId();
        ServerPlayer *zhangbao = player->tag["ZhoufuSource" + QString::number(id)].value<ServerPlayer *>();
        if (zhangbao && TriggerSkill::triggerable(zhangbao)
            && zhangbao->askForSkillInvoke(this, data)) {
            room->broadcastSkillInvoke(objectName());
            zhangbao->drawCards(2, "yingbing");
        }
        return false;
    }
};

class Kangkai : public TriggerSkill
{
public:
    Kangkai() : TriggerSkill("kangkai")
    {
        events << TargetConfirmed;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.card->isKindOf("Slash")) {
            foreach (ServerPlayer *to, use.to) {
                if (!player->isAlive()) break;
                if (player->distanceTo(to) <= 1 && TriggerSkill::triggerable(player)) {
                    player->tag["KangkaiSlash"] = data;
                    bool will_use = room->askForSkillInvoke(player, objectName(), QVariant::fromValue(to));
                    player->tag.remove("KangkaiSlash");
                    if (!will_use) continue;

                    room->broadcastSkillInvoke(objectName());

                    player->drawCards(1, "kangkai");
                    if (!player->isNude() && player != to) {
                        const Card *card = NULL;
                        if (player->getCardCount() > 1) {
                            card = room->askForCard(player, "..!", "@kangkai-give:" + to->objectName(), data, Card::MethodNone);
                            if (!card)
                                card = player->getCards("he").at(qrand() % player->getCardCount());
                        } else {
                            Q_ASSERT(player->getCardCount() == 1);
                            card = player->getCards("he").first();
                        }
                        CardMoveReason r(CardMoveReason::S_REASON_GIVE, player->objectName(), objectName(), QString());
                        room->obtainCard(to, card, r);
                        if (card->getTypeId() == Card::TypeEquip && room->getCardOwner(card->getEffectiveId()) == to && !to->isLocked(card)) {
                            to->tag["KangkaiSlash"] = data;
                            to->tag["KangkaiGivenCard"] = QVariant::fromValue(card);
                            bool will_use = room->askForSkillInvoke(to, "kangkai_use", "use");
                            to->tag.remove("KangkaiSlash");
                            to->tag.remove("KangkaiGivenCard");
                            if (will_use)
                                room->useCard(CardUseStruct(card, to, to));
                        }
                    }
                }
            }
        }
        return false;
    }
};

class Shenxian : public TriggerSkill
{
public:
    Shenxian() : TriggerSkill("shenxian")
    {
        events << CardsMoveOneTime;
        frequency = Frequent;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (!player->hasFlag("CurrentPlayer") && move.from && move.from->isAlive()
            && move.from->objectName() != player->objectName()
            && (move.from_places.contains(Player::PlaceHand) || move.from_places.contains(Player::PlaceEquip))
            && (move.reason.m_reason & CardMoveReason::S_MASK_BASIC_REASON) == CardMoveReason::S_REASON_DISCARD) {
            foreach (int id, move.card_ids) {
                if (Sanguosha->getCard(id)->getTypeId() == Card::TypeBasic) {
                    if (room->askForSkillInvoke(player, objectName(), data)) {
                        room->broadcastSkillInvoke(objectName());
                        player->drawCards(1, "shenxian");
                    }
                    break;
                }
            }
        }
        return false;
    }
};

QiangwuCard::QiangwuCard()
{
    target_fixed = true;
}

void QiangwuCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    JudgeStruct judge;
    judge.pattern = ".";
    judge.who = source;
    judge.reason = "qiangwu";
    judge.play_animation = false;
    room->judge(judge);

    bool ok = false;
    int num = judge.pattern.toInt(&ok);
    if (ok)
        room->setPlayerMark(source, "qiangwu", num);
}

class QiangwuViewAsSkill : public ZeroCardViewAsSkill
{
public:
    QiangwuViewAsSkill() : ZeroCardViewAsSkill("qiangwu")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("QiangwuCard");
    }

    const Card *viewAs() const
    {
        return new QiangwuCard;
    }
};

class Qiangwu : public TriggerSkill
{
public:
    Qiangwu() : TriggerSkill("qiangwu")
    {
        events << EventPhaseChanging << PreCardUsed << FinishJudge;
        view_as_skill = new QiangwuViewAsSkill;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == EventPhaseChanging) {
            PhaseChangeStruct change = data.value<PhaseChangeStruct>();
            if (change.to == Player::NotActive)
                room->setPlayerMark(player, "qiangwu", 0);
        } else if (triggerEvent == FinishJudge) {
            JudgeStruct *judge = data.value<JudgeStruct *>();
            if (judge->reason == "qiangwu")
                judge->pattern = QString::number(judge->card->getNumber());
        } else if (triggerEvent == PreCardUsed) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->isKindOf("Slash") && player->getMark("qiangwu") > 0
                && use.card->getNumber() > player->getMark("qiangwu")) {
                if (use.m_addHistory) {
                    room->addPlayerHistory(player, use.card->getClassName(), -1);
                    use.m_addHistory = false;
                    data = QVariant::fromValue(use);
                }
            }
        }
        return false;
    }
};

class QiangwuTargetMod : public TargetModSkill
{
public:
    QiangwuTargetMod() : TargetModSkill("#qiangwu-target")
    {
    }

    int getDistanceLimit(const Player *from, const Card *card, const Player *) const
    {
        if (card->getNumber() < from->getMark("qiangwu"))
            return 1000;
        else
            return 0;
    }

    int getResidueNum(const Player *from, const Card *card, const Player *) const
    {
        if (from->getMark("qiangwu") > 0
            && (card->getNumber() > from->getMark("qiangwu") || card->hasFlag("Global_SlashAvailabilityChecker")))
            return 1000;
        else
            return 0;
    }
};

class Meibu : public TriggerSkill
{
public:
    Meibu() : TriggerSkill("meibu")
    {
        events << EventPhaseStart << EventPhaseChanging;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == EventPhaseStart && player->getPhase() == Player::Play) {
            foreach (ServerPlayer *sunluyu, room->getOtherPlayers(player)) {
                if (!player->inMyAttackRange(sunluyu) && TriggerSkill::triggerable(sunluyu) && room->askForSkillInvoke(sunluyu, objectName())) {
                    room->broadcastSkillInvoke(objectName());
                    if (!player->hasSkill("#meibu-filter", true)) {
                        room->acquireSkill(player, "#meibu-filter", false);
                        room->filterCards(player, player->getCards("he"), false);
                    }
                    QVariantList sunluyus = player->tag[objectName()].toList();
                    sunluyus << QVariant::fromValue(sunluyu);
                    player->tag[objectName()] = QVariant::fromValue(sunluyus);
                    room->insertAttackRangePair(player, sunluyu);
                }
            }
        } else if (triggerEvent == EventPhaseChanging) {
            PhaseChangeStruct change = data.value<PhaseChangeStruct>();
            if (change.to != Player::NotActive) return false;

            QVariantList sunluyus = player->tag[objectName()].toList();
            foreach (QVariant sunluyu, sunluyus) {
                ServerPlayer *s = sunluyu.value<ServerPlayer *>();
                room->removeAttackRangePair(player, s);
            }
            room->detachSkillFromPlayer(player, "#meibu-filter");

            player->tag[objectName()] = QVariantList();

            room->filterCards(player, player->getCards("he"), true);
        }
        return false;
    }

    int getEffectIndex(const ServerPlayer *, const Card *card) const
    {
        if (card->isKindOf("Slash"))
            return -2;
        
        return -1;
    }
};


MeibuFilter::MeibuFilter(const QString &skill_name) : FilterSkill(QString("#%1-filter").arg(skill_name)), n(skill_name)
{

}

bool MeibuFilter::viewFilter(const Card *to_select) const
{
    return to_select->getTypeId() == Card::TypeTrick;
}

const Card * MeibuFilter::viewAs(const Card *originalCard) const
{
    Slash *slash = new Slash(originalCard->getSuit(), originalCard->getNumber());
    slash->setSkillName("_" + n);
    WrappedCard *card = Sanguosha->getWrappedCard(originalCard->getId());
    card->takeOver(slash);
    return card;
}

class Mumu : public TriggerSkill
{
public:
    Mumu() : TriggerSkill("mumu")
    {
        events << EventPhaseStart;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (player->getPhase() == Player::Finish && player->getMark("damage_point_play_phase") == 0) {
            QList<ServerPlayer *> weapon_players, armor_players;
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (p->getWeapon() && player->canDiscard(p, p->getWeapon()->getEffectiveId()))
                    weapon_players << p;
                if (p != player && p->getArmor())
                    armor_players << p;
            }
            QStringList choices;
            choices << "cancel";
            if (!armor_players.isEmpty()) choices.prepend("armor");
            if (!weapon_players.isEmpty()) choices.prepend("weapon");
            if (choices.length() == 1) return false;
            QString choice = room->askForChoice(player, objectName(), choices.join("+"));
            if (choice == "cancel") {
                return false;
            } else {
                room->notifySkillInvoked(player, objectName());
                if (choice == "weapon") {
                    room->broadcastSkillInvoke(objectName(), 1);
                    ServerPlayer *victim = room->askForPlayerChosen(player, weapon_players, objectName(), "@mumu-weapon");
                    room->throwCard(victim->getWeapon(), victim, player);
                    player->drawCards(1, objectName());
                } else {
                    room->broadcastSkillInvoke(objectName(), 2);
                    ServerPlayer *victim = room->askForPlayerChosen(player, armor_players, objectName(), "@mumu-armor");
                    int equip = victim->getArmor()->getEffectiveId();
                    QList<CardsMoveStruct> exchangeMove;
                    CardsMoveStruct move1(equip, player, Player::PlaceEquip, CardMoveReason(CardMoveReason::S_REASON_ROB, player->objectName()));
                    exchangeMove.push_back(move1);
                    if (player->getArmor()) {
                        CardsMoveStruct move2(player->getArmor()->getEffectiveId(), NULL, Player::DiscardPile,
                            CardMoveReason(CardMoveReason::S_REASON_CHANGE_EQUIP, player->objectName()));
                        exchangeMove.push_back(move2);
                    }
                    room->moveCardsAtomic(exchangeMove, true);
                }
            }
        }
        return false;
    }
};

YinbingCard::YinbingCard()
{
    will_throw = false;
    target_fixed = true;
    handling_method = Card::MethodNone;
}

void YinbingCard::use(Room *, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    source->addToPile("yinbing", this);
}

class YinbingViewAsSkill : public ViewAsSkill
{
public:
    YinbingViewAsSkill() : ViewAsSkill("yinbing")
    {
        response_pattern = "@@yinbing";
    }

    bool viewFilter(const QList<const Card *> &, const Card *to_select) const
    {
        return to_select->getTypeId() != Card::TypeBasic;
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (cards.length() == 0) return NULL;

        Card *acard = new YinbingCard;
        acard->addSubcards(cards);
        acard->setSkillName(objectName());
        return acard;
    }
};

class Yinbing : public TriggerSkill
{
public:
    Yinbing() : TriggerSkill("yinbing")
    {
        events << EventPhaseStart << Damaged;
        view_as_skill = new YinbingViewAsSkill;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == EventPhaseStart && player->getPhase() == Player::Finish && !player->isNude()) {
            room->askForUseCard(player, "@@yinbing", "@yinbing", -1, Card::MethodNone);
        } else if (triggerEvent == Damaged && !player->getPile("yinbing").isEmpty()) {
            DamageStruct damage = data.value<DamageStruct>();
            if (damage.card && (damage.card->isKindOf("Slash") || damage.card->isKindOf("Duel"))) {
                room->sendCompulsoryTriggerLog(player, objectName());

                QList<int> ids = player->getPile("yinbing");
                room->fillAG(ids, player);
                int id = room->askForAG(player, ids, false, objectName());
                room->clearAG(player);
                room->throwCard(id, NULL);
            }
        }

        return false;
    }
};

class Juedi : public PhaseChangeSkill
{
public:
    Juedi() : PhaseChangeSkill("juedi")
    {
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return PhaseChangeSkill::triggerable(target) && target->getPhase() == Player::Start
            && !target->getPile("yinbing").isEmpty();
    }

    bool onPhaseChange(ServerPlayer *target, Room *room) const
    {
        if (!room->askForSkillInvoke(target, objectName())) return false;
        room->broadcastSkillInvoke(objectName());

        QList<ServerPlayer *> playerlist;
        foreach (ServerPlayer *p, room->getOtherPlayers(target)) {
            if (p->getHp() <= target->getHp())
                playerlist << p;
        }
        ServerPlayer *to_give = NULL;
        if (!playerlist.isEmpty())
            to_give = room->askForPlayerChosen(target, playerlist, objectName(), "@juedi", true);
        if (to_give) {
            room->recover(to_give, RecoverStruct("juedi", target));
            DummyCard *dummy = new DummyCard(target->getPile("yinbing"));
            room->obtainCard(to_give, dummy);
            delete dummy;
        } else {
            int len = target->getPile("yinbing").length();
            target->clearOnePrivatePile("yinbing");
            if (target->isAlive())
                room->drawCards(target, len, objectName());
        }
        return false;
    }
};

class Gongao : public TriggerSkill
{
public:
    Gongao() : TriggerSkill("gongao")
    {
        events << Death;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        room->broadcastSkillInvoke(objectName());
        room->sendCompulsoryTriggerLog(player, objectName());
        room->gainMaxHp(player, 1, objectName());
        room->recover(player, RecoverStruct("gongao", player));
        return false;
    }
};

class Juyi : public PhaseChangeSkill
{
public:
    Juyi() : PhaseChangeSkill("juyi")
    {
        frequency = Wake;
        waked_skills = "benghuai,weizhong";
    }

    bool canWake(TriggerEvent, ServerPlayer *player, QVariant &, Room *room) const
    {
        if (player->getPhase() != Player::Start || player->getMark(objectName()) > 0) return false;
        if (player->canWake(objectName())) return true;
        if (player->isWounded() && player->getMaxHp() > player->aliveCount()) {
            LogMessage log;
            log.type = "#JuyiWake";
            log.from = player;
            log.arg = QString::number(player->getMaxHp());
            log.arg2 = QString::number(player->aliveCount());
            log.arg3 = objectName();
            room->sendLog(log);
            return true;
        }
        return false;
    }

    bool onPhaseChange(ServerPlayer *zhugedan, Room *room) const
    {
        zhugedan->peiyin(objectName());
        room->notifySkillInvoked(zhugedan, objectName());
        //room->doLightbox("$JuyiAnimate");

        room->doSuperLightbox(zhugedan, "juyi");

        room->setPlayerMark(zhugedan, "juyi", 1);
        if (room->changeMaxHpForAwakenSkill(zhugedan, 0, objectName())) {
            int diff = zhugedan->getHandcardNum() - zhugedan->getMaxHp();
            if (diff < 0)
                room->drawCards(zhugedan, -diff, objectName());
            if (zhugedan->getMark("juyi") == 1)
                room->handleAcquireDetachSkills(zhugedan, "benghuai|weizhong");
        }

        return false;
    }
};

class Weizhong : public TriggerSkill
{
public:
    Weizhong() : TriggerSkill("weizhong")
    {
        events << MaxHpChanged;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        room->broadcastSkillInvoke(objectName());
        room->sendCompulsoryTriggerLog(player, objectName());

        player->drawCards(1, objectName());
        return false;
    }
};

class OLJuyi : public PhaseChangeSkill
{
public:
    OLJuyi() : PhaseChangeSkill("oljuyi")
    {
        frequency = Wake;
        waked_skills = "benghuai,olweizhong";
    }

    bool canWake(TriggerEvent, ServerPlayer *player, QVariant &, Room *room) const
    {
        if (player->getPhase() != Player::Start || player->getMark(objectName()) > 0) return false;
        if (player->canWake(objectName())) return true;
        if (player->getMaxHp() > player->aliveCount()) {
            LogMessage log;
            log.type = "#JuyiWake";
            log.from = player;
            log.arg = QString::number(player->getMaxHp());
            log.arg2 = QString::number(player->aliveCount());
            log.arg3 = objectName();
            room->sendLog(log);
            return true;
        }
        return false;
    }

    bool onPhaseChange(ServerPlayer *zhugedan, Room *room) const
    {
        zhugedan->peiyin(objectName());
        room->notifySkillInvoked(zhugedan, objectName());
        room->doSuperLightbox(zhugedan, "oljuyi");

        room->setPlayerMark(zhugedan, "oljuyi", 1);
        if (room->changeMaxHpForAwakenSkill(zhugedan, 0, objectName())) {
            room->drawCards(zhugedan, zhugedan->getMaxHp(), objectName());
            room->handleAcquireDetachSkills(zhugedan, "benghuai|olweizhong");
        }
        return false;
    }
};

class OLWeizhong : public TriggerSkill
{
public:
    OLWeizhong() : TriggerSkill("olweizhong")
    {
        events << MaxHpChanged;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        room->sendCompulsoryTriggerLog(player, this);

        int x = 1, hand = player->getHandcardNum();
        bool min = true;

        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->getHandcardNum() < hand) {
                min = false;
                break;
            }
        }
        if (min)
            x = 2;

        player->drawCards(x, objectName());
        return false;
    }
};

XiemuCard::XiemuCard()
{
    target_fixed = true;
}

void XiemuCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    QString kingdom = room->askForKingdom(source, "xiemu");
    room->setPlayerMark(source, "@xiemu_" + kingdom, 1);
}

class XiemuViewAsSkill : public OneCardViewAsSkill
{
public:
    XiemuViewAsSkill() : OneCardViewAsSkill("xiemu")
    {
        filter_pattern = "Slash";
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->canDiscard(player, "he") && !player->hasUsed("XiemuCard");
    }

    const Card *viewAs(const Card *originalCard) const
    {
        XiemuCard *card = new XiemuCard;
        card->addSubcard(originalCard);
        return card;
    }
};

class Xiemu : public TriggerSkill
{
public:
    Xiemu() : TriggerSkill("xiemu")
    {
        events << TargetConfirmed << EventPhaseStart;
        view_as_skill = new XiemuViewAsSkill;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == TargetConfirmed) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.from && player != use.from && use.card->getTypeId() != Card::TypeSkill
                && use.card->isBlack() && use.to.contains(player)
                && player->getMark("@xiemu_" + use.from->getKingdom()) > 0) {
                LogMessage log;
                log.type = "#InvokeSkill";
                log.from = player;
                log.arg = objectName();
                room->sendLog(log);

                room->notifySkillInvoked(player, objectName());
                player->drawCards(2, objectName());
            }
        } else {
            if (player->getPhase() == Player::RoundStart) {
                foreach (QString kingdom, Sanguosha->getKingdoms()) {
                    QString markname = "@xiemu_" + kingdom;
                    if (player->getMark(markname) > 0)
                        room->setPlayerMark(player, markname, 0);
                }
            }
        }
        return false;
    }
};

class Naman : public TriggerSkill
{
public:
    Naman() : TriggerSkill("naman")
    {
        events << CardResponded;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        CardResponseStruct response = data.value<CardResponseStruct>();
		if (response.m_isUse||!response.m_card->isKindOf("Slash")) return false;
		foreach (ServerPlayer *p, room->getAlivePlayers()) {
			if (p->hasSkill(this) && room->getCardPlace(response.m_card->getEffectiveId()) == Player::DiscardPile
			&&room->askForSkillInvoke(p, objectName(), data)){
				room->broadcastSkillInvoke(objectName());
				room->obtainCard(p, response.m_card);
			}
		}
        return false;
    }
};

ShefuCard::ShefuCard()
{
    will_throw = false;
    target_fixed = true;
}

void ShefuCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    QString mark = "Shefu_" + user_string;
    source->setMark(mark, getEffectiveId() + 1);

    JsonArray arg;
    arg << source->objectName() << mark << (getEffectiveId() + 1);
    room->doNotify(source, QSanProtocol::S_COMMAND_SET_MARK, arg);

    source->addToPile("ambush", this, false);

    LogMessage log;
    log.type = "$ShefuRecord";
    log.from = source;
    log.card_str = QString::number(getEffectiveId());
    log.arg = user_string;
    room->sendLog(log, source);
}

ShefuDialog *ShefuDialog::getInstance(const QString &object)
{
    static ShefuDialog *instance;
    if (instance == NULL || instance->objectName() != object)
        instance = new ShefuDialog(object);
    return instance;
}

ShefuDialog::ShefuDialog(const QString &object)
    : GuhuoDialog(object, true, true, false, true, true)
{
}

bool ShefuDialog::isButtonEnabled(const QString &button_name) const
{
    return Self->getMark("Shefu_" + button_name) == 0;
}

class ShefuViewAsSkill : public OneCardViewAsSkill
{
public:
    ShefuViewAsSkill() : OneCardViewAsSkill("shefu")
    {
        filter_pattern = ".|.|.|hand";
        response_pattern = "@@shefu";
    }

    const Card *viewAs(const Card *originalCard) const
    {
        const Card *c = Self->tag.value("shefu").value<const Card *>();
        if (c) {
            QString user_string = c->objectName();
            if (Self->getMark("Shefu_" + user_string) > 0)
                return NULL;
            ShefuCard *card = new ShefuCard;
            card->setUserString(user_string);
            card->addSubcard(originalCard);
            return card;
        } else
            return NULL;
    }
};

class Shefu : public PhaseChangeSkill
{
public:
    Shefu() : PhaseChangeSkill("shefu")
    {
        view_as_skill = new ShefuViewAsSkill;
    }

    bool onPhaseChange(ServerPlayer *target, Room *room) const
    {
        if (target->getPhase() != Player::Finish || target->isKongcheng())
            return false;
        room->askForUseCard(target, "@@shefu", "@shefu-prompt", -1, Card::MethodNone);
        return false;
    }

    QDialog *getDialog() const
    {
        return ShefuDialog::getInstance("shefu");
    }
};

class ShefuCancel : public TriggerSkill
{
public:
    ShefuCancel() : TriggerSkill("#shefu-cancel")
    {
        events << CardUsed;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == CardUsed) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->getTypeId() != Card::TypeBasic && use.card->getTypeId() != Card::TypeTrick)
                return false;
            QString card_name = use.card->objectName();
            if (card_name.contains("slash")) card_name = "slash";
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (ShefuTriggerable(p, player)) {
                    room->setTag("ShefuData", data);
                    if (!room->askForSkillInvoke(p, "shefu_cancel", "data:::" + card_name) || p->getMark("Shefu_" + card_name) == 0)
                        continue;

                    room->broadcastSkillInvoke("shefu", 2);

                    LogMessage log;
                    log.type = "#ShefuEffect";
                    log.from = p;
                    log.to << player;
                    log.arg = card_name;
                    log.arg2 = "shefu";
                    room->sendLog(log);

                    CardMoveReason reason(CardMoveReason::S_REASON_REMOVE_FROM_PILE, QString(), "shefu", QString());
                    int id = p->getMark("Shefu_" + card_name) - 1;
                    room->setPlayerMark(p, "Shefu_" + card_name, 0);
                    room->throwCard(Sanguosha->getCard(id), reason, NULL);

                    use.nullified_list << "_ALL_TARGETS";
                }
            }
            data = QVariant::fromValue(use);
        }
        return false;
    }

    int getEffectIndex(const ServerPlayer *, const Card *) const
    {
        return 1;
    }

private:
    bool ShefuTriggerable(ServerPlayer *chengyu, ServerPlayer *user) const
    {
        return !chengyu->hasFlag("CurrentPlayer") && chengyu != user
            && chengyu->hasSkill("shefu") && !chengyu->getPile("ambush").isEmpty();
    }
};

class BenyuViewAsSkill : public ViewAsSkill
{
public:
    BenyuViewAsSkill() : ViewAsSkill("benyu")
    {
        response_pattern = "@@benyu";
    }

    bool viewFilter(const QList<const Card *> &, const Card *to_select) const
    {
        return !to_select->isEquipped();
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (cards.length() < Self->getMark("benyu"))
            return NULL;

        DummyCard *card = new DummyCard;
        card->addSubcards(cards);
        return card;
    }
};

class Benyu : public MasochismSkill
{
public:
    Benyu() : MasochismSkill("benyu")
    {
        view_as_skill = new BenyuViewAsSkill;
    }

    void onDamaged(ServerPlayer *target, const DamageStruct &damage) const
    {
        if (!damage.from || damage.from->isDead())
            return;
        Room *room = target->getRoom();
        int from_handcard_num = damage.from->getHandcardNum(), handcard_num = target->getHandcardNum();
        QVariant data = QVariant::fromValue(damage);
        if (handcard_num == from_handcard_num) {
            return;
        } else if (handcard_num < from_handcard_num && handcard_num < 5 && room->askForSkillInvoke(target, objectName(), data)) {
            room->broadcastSkillInvoke(objectName(), 1);
            room->drawCards(target, qMin(5, from_handcard_num) - handcard_num, objectName());
        } else if (handcard_num > from_handcard_num) {
            room->setPlayerMark(target, objectName(), from_handcard_num + 1);
            //if (room->askForUseCard(target, "@@benyu", QString("@benyu-discard::%1:%2").arg(damage.from->objectName()).arg(from_handcard_num + 1), -1, Card::MethodDiscard)) 
            if (room->askForCard(target, "@@benyu", QString("@benyu-discard::%1:%2").arg(damage.from->objectName()).arg(from_handcard_num + 1), QVariant(), objectName())) {
                room->broadcastSkillInvoke(objectName(), 2);
                room->damage(DamageStruct(objectName(), target, damage.from));
            }
        }
        return;
    }
};

class FuluVS : public OneCardViewAsSkill
{
public:
    FuluVS() : OneCardViewAsSkill("fulu")
    {
        filter_pattern = "%slash";
        response_or_use = true;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return Slash::IsAvailable(player);
    }

    bool isEnabledAtResponse(const Player *, const QString &pattern) const
    {
        return Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE &&
                (pattern.contains("slash") || pattern.contains("Slash"));
    }

    const Card *viewAs(const Card *originalCard) const
    {
        ThunderSlash *acard = new ThunderSlash(originalCard->getSuit(), originalCard->getNumber());
        acard->addSubcard(originalCard->getId());
        acard->setSkillName(objectName());
        return acard;
    }
};

class Fulu : public TriggerSkill
{
public:
    Fulu() : TriggerSkill("fulu")
    {
        events << ChangeSlash;
        view_as_skill = new FuluVS;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.card->objectName() != "slash") return false;
        bool has_changed = false;
        QString skill_name = use.card->getSkillName();
        if (!skill_name.isEmpty()) {
            const Skill *skill = Sanguosha->getSkill(skill_name);
            if (skill && !skill->inherits("FilterSkill") && !skill->objectName().contains("guhuo"))
                has_changed = true;
        }
        if (!has_changed || (use.card->isVirtualCard() && use.card->subcardsLength() == 0)) {
            ThunderSlash *thunder_slash = new ThunderSlash(use.card->getSuit(), use.card->getNumber());
            if (!use.card->isVirtualCard() || use.card->subcardsLength() > 0)
                thunder_slash->addSubcard(use.card);
            thunder_slash->setSkillName("fulu");
            bool can_use = true;
            foreach (ServerPlayer *p, use.to) {
                if (!player->canSlash(p, thunder_slash, false)) {
                    can_use = false;
                    break;
                }
            }
            if (can_use && room->askForSkillInvoke(player, "fulu", data, false)) {
                //room->broadcastSkillInvoke("fulu");
                use.card = thunder_slash;
                data = QVariant::fromValue(use);
            }
        }
        return false;
    }
};

class Zhuji : public TriggerSkill
{
public:
    Zhuji() : TriggerSkill("zhuji")
    {
        events << DamageCaused << FinishJudge;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == DamageCaused) {
            DamageStruct damage = data.value<DamageStruct>();
            if (damage.nature != DamageStruct::Thunder || !damage.from)
                return false;
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (TriggerSkill::triggerable(p) && room->askForSkillInvoke(p, objectName(), data)) {
                    room->broadcastSkillInvoke(objectName());
                    JudgeStruct judge;
                    judge.good = true;
                    judge.play_animation = false;
                    judge.reason = objectName();
                    judge.pattern = ".";
                    judge.who = damage.from;

                    room->judge(judge);
                    if (judge.pattern == "black") {
                        LogMessage log;
                        log.type = "#ZhujiBuff";
                        log.from = p;
                        log.to << damage.to;
                        log.arg = QString::number(damage.damage);
                        log.arg2 = QString::number(++damage.damage);
                        room->sendLog(log);

                        data = QVariant::fromValue(damage);
                    }
                }
            }
        } else if (triggerEvent == FinishJudge) {
            JudgeStruct *judge = data.value<JudgeStruct *>();
            if (judge->reason == objectName()) {
                judge->pattern = (judge->card->isRed() ? "red" : "black");
                if (room->getCardPlace(judge->card->getEffectiveId()) == Player::PlaceJudge && judge->card->isRed())
                    player->obtainCard(judge->card);
            }
        }
        return false;
    }
};


class SpZhenwei : public TriggerSkill
{
public:
    SpZhenwei() : TriggerSkill("spzhenwei")
    {
        events << TargetConfirming << EventPhaseChanging;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == EventPhaseChanging) {
            PhaseChangeStruct change = data.value<PhaseChangeStruct>();
            if (change.to == Player::NotActive) {
                foreach (ServerPlayer *p, room->getAllPlayers()) {
                    if (!p->getPile("zhenweipile").isEmpty()) {
                        DummyCard *dummy = new DummyCard(p->getPile("zhenweipile"));
                        room->obtainCard(p, dummy);
                        delete dummy;
                    }
                }
            }
            return false;
        } else {
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card == NULL || use.to.length() != 1 || !(use.card->isKindOf("Slash") || (use.card->getTypeId() == Card::TypeTrick && use.card->isBlack())))
                return false;
            ServerPlayer *wp = room->findPlayerBySkillName(objectName());
            if (wp == NULL || wp->getHp() <= player->getHp())
                return false;
            if (!room->askForCard(wp, "..", QString("@sp_zhenwei:%1").arg(player->objectName()), data, objectName()))
                return false;
            room->broadcastSkillInvoke(objectName());
            QString choice = room->askForChoice(wp, objectName(), "draw+null", data);
            if (choice == "draw") {
                room->drawCards(wp, 1, objectName());

                if (use.card->isKindOf("Slash")) {
                    if (!use.from->canSlash(wp, use.card, false))
                        return false;
                }

                if (!use.card->isKindOf("DelayedTrick")) {
                    if (use.from->isProhibited(wp, use.card))
                        return false;

                    if (use.card->isKindOf("Collateral")) {
                        QList<ServerPlayer *> targets;
                        foreach (ServerPlayer *p, room->getOtherPlayers(wp)) {
                            if (wp->canSlash(p))
                                targets << p;
                        }

                        if (targets.isEmpty())
                            return false;

                        use.to.first()->tag.remove("collateralVictim");
                        ServerPlayer *target = room->askForPlayerChosen(use.from, targets, objectName(), QString("@dummy-slash2:%1").arg(wp->objectName()));
                        wp->tag["collateralVictim"] = QVariant::fromValue(target);

                        LogMessage log;
                        log.type = "#CollateralSlash";
                        log.from = use.from;
                        log.to << target;
                        room->sendLog(log);
                        room->doAnimate(1, wp->objectName(), target->objectName());
                    }
                    use.to = QList<ServerPlayer *>();
                    use.to << wp;
                    data = QVariant::fromValue(use);
                } else {
                    if (use.from->isProhibited(wp, use.card) || wp->containsTrick(use.card->objectName()))
                        return false;
                    room->moveCardTo(use.card, wp, Player::PlaceDelayedTrick, true);
                }
            } else {
                room->setCardFlag(use.card, "zhenweinull");
                use.from->addToPile("zhenweipile", use.card);

                use.nullified_list << "_ALL_TARGETS";
                data = QVariant::fromValue(use);
            }
            return false;
        }
        return false;
    }
};

class Junbing : public TriggerSkill
{
public:
    Junbing() : TriggerSkill("junbing")
    {
        events << EventPhaseStart;
    }

    bool triggerable(const ServerPlayer *player) const
    {
        return player && player->isAlive() && player->getPhase() == Player::Finish && player->getHandcardNum() <= 1;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        ServerPlayer *simalang = room->findPlayerBySkillName(objectName());
        if (!simalang || !simalang->isAlive())
            return false;
        if (player->askForSkillInvoke(this, QString("junbing_invoke:%1").arg(simalang->objectName()))) {
            room->broadcastSkillInvoke(objectName());
            room->notifySkillInvoked(simalang, objectName());
            player->drawCards(1);
            if (player->objectName() != simalang->objectName()) {
                DummyCard *cards = player->wholeHandCards();
                CardMoveReason reason = CardMoveReason(CardMoveReason::S_REASON_GIVE, player->objectName());
                room->moveCardTo(cards, simalang, Player::PlaceHand, reason);

                int x = qMin(cards->subcardsLength(), simalang->getHandcardNum());

                if (x > 0) {
                    const Card *return_cards = room->askForExchange(simalang, objectName(), x, x, false, QString("@junbing-return:%1::%2").arg(player->objectName()).arg(cards->subcardsLength()));
                    CardMoveReason return_reason = CardMoveReason(CardMoveReason::S_REASON_GIVE, simalang->objectName());
                    room->moveCardTo(return_cards, player, Player::PlaceHand, return_reason);
                }
                delete cards;
            }
        }
        return false;
    }
};

QujiCard::QujiCard()
{
}

bool QujiCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *) const
{
    if (subcardsLength() <= targets.length())
        return false;
    return to_select->isWounded();
}

bool QujiCard::targetsFeasible(const QList<const Player *> &targets, const Player *) const
{
    if (targets.length() > 0) {
        foreach (const Player *p, targets) {
            if (!p->isWounded())
                return false;
        }
        return true;
    }
    return false;
}

void QujiCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const
{
    foreach(ServerPlayer *p, targets)
        room->cardEffect(this, source, p);

    foreach (int id, getSubcards()) {
        if (Sanguosha->getCard(id)->isBlack()) {
            room->loseHp(HpLostStruct(source, 1, "quji", source));
            break;
        }
    }
}

void QujiCard::onEffect(CardEffectStruct &effect) const
{
    RecoverStruct recover;
    recover.who = effect.from;
    recover.recover = 1;
    recover.reason = "quji";
    effect.to->getRoom()->recover(effect.to, recover);
}

class Quji : public ViewAsSkill
{
public:
    Quji() : ViewAsSkill("quji")
    {
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *) const
    {
        return selected.length() < Self->getLostHp();
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->isWounded() && !player->hasUsed("QujiCard");
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (cards.length() == Self->getLostHp()) {
            QujiCard *quji = new QujiCard;
            quji->addSubcards(cards);
            return quji;
        }
        return NULL;
    }
};

class Canshi : public TriggerSkill
{
public:
    Canshi() : TriggerSkill("canshi")
    {
        events << EventPhaseStart << CardUsed;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == EventPhaseStart) {
            if (TriggerSkill::triggerable(player) && player->getPhase() == Player::Draw) {
                int n = 0;
                foreach (ServerPlayer *p, room->getAllPlayers()) {
                    if (p->isWounded())
                        ++n;
                }

                if (n > 0 && player->askForSkillInvoke(this)) {
                    room->broadcastSkillInvoke(objectName());
                    player->setFlags(objectName());
                    player->drawCards(n, objectName());
                    return true;
                }
            }
        } else {
            if (player->hasFlag(objectName())) {
                const Card *card = NULL;
                if (triggerEvent == CardUsed)
                    card = data.value<CardUseStruct>().card;
                if (card != NULL && (card->isKindOf("BasicCard") || card->isKindOf("TrickCard"))) {
                    room->sendCompulsoryTriggerLog(player, objectName());
                    if (!room->askForDiscard(player, objectName(), 1, 1, false, true, "@canshi-discard")) {
                        QList<const Card *> cards = player->getCards("he");
                        const Card *c = cards.at(qrand() % cards.length());
                        room->throwCard(c, player);
                    }
                }
            }
        }
        return false;
    }
};

class Chouhai : public TriggerSkill
{
public:
    Chouhai() : TriggerSkill("chouhai")
    {
        events << DamageInflicted;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->isKongcheng()) {
            room->sendCompulsoryTriggerLog(player, objectName(), true);
            room->broadcastSkillInvoke(objectName());

            DamageStruct damage = data.value<DamageStruct>();
            ++damage.damage;
            data = QVariant::fromValue(damage);
        }
        return false;
    }
};

class Guiming : public TriggerSkill // play audio effect only. This skill is coupled in Player::isWounded().
{
public:
    Guiming() : TriggerSkill("guiming$")
    {
        events << EventPhaseStart;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive() && target->hasLordSkill(this) && target->getPhase() == Player::RoundStart;
    }

    int getPriority(TriggerEvent) const
    {
        return 6;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        foreach (const ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->getKingdom() == "wu" && p->isWounded() && p->getHp() == p->getMaxHp()) {
                if (player->hasSkill("weidi"))
                    room->broadcastSkillInvoke("weidi");
                else
                    room->broadcastSkillInvoke(objectName());
                return false;
            }
        }

        return false;
    }
};

class Conqueror : public TriggerSkill
{
public:
    Conqueror() : TriggerSkill("conqueror")
    {
        events << TargetSpecified;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.card != NULL && use.card->isKindOf("Slash")) {
            int n = 0;
            foreach (ServerPlayer *target, use.to) {
                if (player->askForSkillInvoke(this, QVariant::fromValue(target))) {
                    QString choice = room->askForChoice(player, objectName(), "BasicCard+EquipCard+TrickCard", QVariant::fromValue(target));

                    room->broadcastSkillInvoke(objectName(), 1);

                    const Card *c = room->askForCard(target, choice, QString("@conqueror-exchange:%1::%2").arg(player->objectName()).arg(choice), choice, Card::MethodNone);
                    if (c != NULL) {
                        room->broadcastSkillInvoke(objectName(), 2);
                        CardMoveReason reason(CardMoveReason::S_REASON_GIVE, target->objectName(), player->objectName(), objectName(), QString());
                        room->obtainCard(player, c, reason);
                        use.nullified_list << target->objectName();
                        data = QVariant::fromValue(use);
                    } else {
                        room->broadcastSkillInvoke(objectName(), 3);
                        QVariantList jink_list = player->tag["Jink_" + use.card->toString()].toList();
                        jink_list[n] = QVariant(0);
                        player->tag["Jink_" + use.card->toString()] = QVariant::fromValue(jink_list);
                        LogMessage log;
                        log.type = "#NoJink";
                        log.from = target;
                        room->sendLog(log);
                    }
                }
                ++n;
            }
        }
        return false;
    }
};

class Fentian : public PhaseChangeSkill
{
public:
    Fentian() : PhaseChangeSkill("fentian")
    {
        frequency = Compulsory;
    }

    bool onPhaseChange(ServerPlayer *hanba, Room *room) const
    {
        if (hanba->getPhase() != Player::Finish)
            return false;

        if (hanba->getHandcardNum() >= hanba->getHp())
            return false;

        QList<ServerPlayer*> targets;

        foreach (ServerPlayer *p, room->getOtherPlayers(hanba)) {
            if (hanba->inMyAttackRange(p) && !p->isNude())
                targets << p;
        }

        if (targets.isEmpty())
            return false;

        room->broadcastSkillInvoke(objectName());
        ServerPlayer *target = room->askForPlayerChosen(hanba, targets, objectName(), "@fentian-choose", false, true);
        int id = room->askForCardChosen(hanba, target, "he", objectName());
        hanba->addToPile("burn", id);
        return false;
    }
};

class FentianRange : public AttackRangeSkill
{
public:
    FentianRange() : AttackRangeSkill("#fentian")
    {

    }

    int getExtra(const Player *target, bool) const
    {
        if (target->hasSkill(this))
            return target->getPile("burn").length();

        return 0;
    }
};

class Zhiri : public PhaseChangeSkill
{
public:
    Zhiri() : PhaseChangeSkill("zhiri")
    {
        frequency = Wake;
        waked_skills = "xintan";
    }

    bool canWake(TriggerEvent, ServerPlayer *player, QVariant &, Room *room) const
    {
        if (player->getPhase() != Player::Start || player->getMark(objectName()) > 0) return false;
        if (player->canWake(objectName())) return true;
        if (player->getPile("burn").length() >= 3) {
            LogMessage log;
            log.from = player;
            log.type = "#ZhiriWake";
            log.arg = QString::number(player->getPile("burn").length());
            log.arg2 = objectName();
            room->sendLog(log);
            return true;
        }
        return false;
    }

    bool onPhaseChange(ServerPlayer *hanba, Room *room) const
    {
        room->broadcastSkillInvoke(objectName());
        room->doSuperLightbox(hanba, "zhiri");

        room->setPlayerMark(hanba, objectName(), 1);
        if (room->changeMaxHpForAwakenSkill(hanba, -1, objectName()) && hanba->getMark("zhiri") > 0)
            room->acquireSkill(hanba, "xintan");

        return false;
    }

};

XintanCard::XintanCard()
{
    will_throw = false;
    handling_method = Card::MethodNone;
}

bool XintanCard::targetFilter(const QList<const Player *> &targets, const Player *, const Player *) const
{
    return targets.isEmpty();
}

void XintanCard::onEffect(CardEffectStruct &effect) const
{
    ServerPlayer *hanba = effect.from;
    Room *room = hanba->getRoom();

    CardMoveReason reason(CardMoveReason::S_REASON_REMOVE_FROM_PILE, hanba->objectName(), objectName(), QString());
    room->moveCardTo(this, NULL, Player::DiscardPile, reason, true);

    room->loseHp(HpLostStruct(effect.to, 1, "xintan", hanba));
}

class Xintan : public ViewAsSkill
{
public:
    Xintan() : ViewAsSkill("xintan")
    {
        expand_pile = "burn";
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getPile("burn").length() >= 2 && !player->hasUsed("XintanCard");
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        if (selected.length() < 2)
            return Self->getPile("burn").contains(to_select->getId());

        return false;
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (cards.length() == 2) {
            XintanCard *xt = new XintanCard;
            xt->addSubcards(cards);
            return xt;
        }

        return NULL;
    }
};

class Shajue : public TriggerSkill
{
public:
    Shajue() : TriggerSkill("shajue")
    {
        events << Dying;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DyingStruct dying = data.value<DyingStruct>();
        if (dying.who == player || dying.who->getHp() >= 0) return false;
        room->sendCompulsoryTriggerLog(player, objectName(), true, true);
        player->gainMark("&brutal");
        if (!dying.damage || !dying.damage->card) return false;
        if (dying.damage->card->isKindOf("SkillCard") || !room->CardInTable(dying.damage->card)) return false;
        room->obtainCard(player, dying.damage->card);
        return false;
    }
};

XionghuoCard::XionghuoCard()
{
}

bool XionghuoCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && to_select->getMark("&brutal") <= 0 && to_select != Self;
}

void XionghuoCard::onEffect(CardEffectStruct &effect) const
{
    if (effect.from->getMark("&brutal") < 0) return;
    effect.from->loseMark("&brutal");
    effect.to->gainMark("&brutal");
}

class XionghuoViewAsSkill : public ZeroCardViewAsSkill
{
public:
    XionghuoViewAsSkill() : ZeroCardViewAsSkill("xionghuo")
    {
    }

    const Card *viewAs() const
    {
        return new XionghuoCard;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getMark("&brutal") > 0;
    }
};

class Xionghuo : public TriggerSkill
{
public:
    Xionghuo() : TriggerSkill("xionghuo")
    {
        events << DamageCaused << EventPhaseStart;
        view_as_skill = new XionghuoViewAsSkill;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == EventPhaseStart) {
            if (player->getPhase() != Player::Play) return false;
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (p->hasSkill(objectName()) && player->isAlive() && player->getMark("&brutal") > 0) {
                    room->sendCompulsoryTriggerLog(p, "xionghuo", true, true);
                    player->loseAllMarks("&brutal");
                    int i = qrand() % 3;
                    LogMessage log;
                    log.type = "#XionghuoEffect";
                    log.from = player;
                    log.arg = "xionghuo";
                    if (i == 0) {
                        log.arg2 = "xionghuo_choice0";
                        room->sendLog(log);
                        room->damage(DamageStruct(objectName(), p, player, 1, DamageStruct::Fire));
                        if (player->isAlive()) {
                            room->setPlayerMark(player, "xionghuo_from-Clear", 1);
                            room->setPlayerMark(p, "xionghuo_to-Clear", 1);
                        }
                    } else if (i == 1) {
                        log.arg2 = "xionghuo_choice1";
                        room->sendLog(log);
                        room->loseHp(HpLostStruct(player, 1, objectName(), p));
                        if (player->isAlive())
                            room->addMaxCards(player, -1);
                    } else {
                        log.arg2 = "xionghuo_choice2";
                        room->sendLog(log);
                        DummyCard *dummy = new DummyCard;
                        if (player->hasEquip()) {
                            int i = qrand() % player->getEquips().length();
                            dummy->addSubcard(player->getEquips().at(i));
                        }
                        if (!player->isKongcheng())
                            dummy->addSubcard(player->getRandomHandCardId());
                        if (dummy->subcardsLength() > 0)
                            room->obtainCard(p, dummy, false);
                        delete dummy;
                    }
                }
            }
        } else {
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.from->hasSkill(objectName()) || damage.from == damage.to || damage.to->getMark("&brutal") <= 0) return false;
            LogMessage log;
            log.type = "#XionghuoDamage";
            log.from = damage.from;
            log.to << damage.to;
            log.arg = "xionghuo";
            log.arg2 = QString::number(++damage.damage);
            room->sendLog(log);
            data = QVariant::fromValue(damage);
        }
        return false;
    }
};

class XionghuoMark : public GameStartSkill
{
public:
    XionghuoMark() : GameStartSkill("#xionghuomark")
    {
    }

    void onGameStart(ServerPlayer *player) const
    {
        Room *room = player->getRoom();
        room->sendCompulsoryTriggerLog(player, "xionghuo", true, true);
        player->gainMark("&brutal", 3);
    }
};

class XionghuoPro : public ProhibitSkill
{
public:
    XionghuoPro() : ProhibitSkill("#xionghuopro")
    {
    }

    bool isProhibited(const Player *from, const Player *to, const Card *card, const QList<const Player *> &) const
    {
        return card->isKindOf("Slash") && from->getMark("xionghuo_from-Clear") > 0 && to->getMark("xionghuo_to-Clear") > 0;
    }
};

class Falu : public TriggerSkill
{
public:
    Falu() : TriggerSkill("falu")
    {
        events << GameStart << CardsMoveOneTime;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == GameStart) {
            bool send = false;
            if (player->getMark("@flziwei") <= 0) {
                if (!send) {
                    send = true;
                    room->sendCompulsoryTriggerLog(player, objectName(), true, true);
                }
                player->gainMark("@flziwei");
            }
            if (player->getMark("@flhoutu") <= 0) {
                if (!send) {
                    send = true;
                    room->sendCompulsoryTriggerLog(player, objectName(), true, true);
                }
                player->gainMark("@flhoutu");
            }
            if (player->getMark("@flyuqing") <= 0) {
                if (!send) {
                    send = true;
                    room->sendCompulsoryTriggerLog(player, objectName(), true, true);
                }
                player->gainMark("@flyuqing");
            }
            if (player->getMark("@flgouchen") <= 0) {
                if (!send) {
                    send = true;
                    room->sendCompulsoryTriggerLog(player, objectName(), true, true);
                }
                player->gainMark("@flgouchen");
            }
        } else {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.from && move.from == player && move.to_place == Player::DiscardPile &&
            (move.reason.m_reason & CardMoveReason::S_MASK_BASIC_REASON) == CardMoveReason::S_REASON_DISCARD &&
                    (move.from_places.contains(Player::PlaceHand) || move.from_places.contains(Player::PlaceEquip))) {
                bool send = false;
                for (int i = 0; i < move.card_ids.length(); i++) {
                    if (move.from_places.at(i) == Player::PlaceHand || move.from_places.at(i) == Player::PlaceEquip) {
                        const Card *c = Sanguosha->getCard(move.card_ids.at(i));
                        if (c->getSuit() == Card::Spade) {
                            if (player->getMark("@flziwei") <= 0) {
                                if (!send) {
                                    send = true;
                                    room->sendCompulsoryTriggerLog(player, objectName(), true, true);
                                }
                                player->gainMark("@flziwei");
                            }
                        } else if (c->getSuit() == Card::Club) {
                            if (player->getMark("@flhoutu") <= 0) {
                                if (!send) {
                                    send = true;
                                    room->sendCompulsoryTriggerLog(player, objectName(), true, true);
                                }
                                player->gainMark("@flhoutu");
                            }
                        } else if (c->getSuit() == Card::Heart) {
                            if (player->getMark("@flyuqing") <= 0) {
                                if (!send) {
                                    send = true;
                                    room->sendCompulsoryTriggerLog(player, objectName(), true, true);
                                }
                                player->gainMark("@flyuqing");
                            }
                        } else if (c->getSuit() == Card::Diamond) {
                            if (player->getMark("@flgouchen") <= 0) {
                                if (!send) {
                                    send = true;
                                    room->sendCompulsoryTriggerLog(player, objectName(), true, true);
                                }
                                player->gainMark("@flgouchen");
                            }
                        }
                    }
                }
            }
        }
        return false;
    }
};

class ZhenyiVS : public OneCardViewAsSkill
{
public:
    ZhenyiVS() : OneCardViewAsSkill("zhenyi")
    {
        filter_pattern = ".|.|.|hand";
        response_or_use = true;
    }

    bool isEnabledAtPlay(const Player *) const
    {
        return false;
    }

    bool isEnabledAtResponse(const Player *player, const QString &pattern) const
    {
        return pattern == "peach+analeptic" && !player->hasFlag("Global_PreventPeach") && player->getMark("@flhoutu") > 0;
    }

    const Card *viewAs(const Card *originalCard) const
    {
        Peach *peach = new Peach(originalCard->getSuit(), originalCard->getNumber());
        peach->addSubcard(originalCard->getId());
        peach->setSkillName(objectName());
        return peach;
    }
};

class Zhenyi : public TriggerSkill
{
public:
    Zhenyi() : TriggerSkill("zhenyi")
    {
        events << AskForRetrial << DamageCaused << Damaged << PreCardUsed;
        view_as_skill = new ZhenyiVS;
    }

    int getPriority(TriggerEvent triggerEvent) const
    {
        if (triggerEvent == PreCardUsed)
            return 5;
        return TriggerSkill::getPriority(triggerEvent);
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == DamageCaused) {
            if (player->getMark("@flyuqing") > 0) {
                player->tag["flyuqing"] = data;
                DamageStruct damage = data.value<DamageStruct>();
                bool invoke = player->askForSkillInvoke(this, QString("flyuqing:%1").arg(damage.to->objectName()));
                player->tag.remove("flyuqing");
                if (!invoke) return false;
                room->broadcastSkillInvoke(objectName());
                player->loseMark("@flyuqing");
                JudgeStruct judge;
                judge.pattern = ".|black";
                judge.who = player;
                judge.reason = objectName();
                judge.good = true;
                room->judge(judge);
                if (judge.isGood()) {
                    ++damage.damage;
                    data = QVariant::fromValue(damage);
                }
            }
        } else if (event == AskForRetrial) {
            JudgeStruct *judge = data.value<JudgeStruct *>();
            if (player->getMark("@flziwei") > 0) {
                player->tag["flziwei"] = data;
                bool invoke = player->askForSkillInvoke(this, QString("flziwei:%1").arg(judge->who->objectName()));
                player->tag.remove("flziwei");
                if (!invoke) return false;
                room->broadcastSkillInvoke(objectName());
                player->loseMark("@flziwei");
                QString choice = room->askForChoice(player, objectName(), "spade+heart", data);

                WrappedCard *new_card = Sanguosha->getWrappedCard(judge->card->getId());
                new_card->setSkillName("zhenyi");
                new_card->setNumber(5);
                new_card->setModified(true);
                new_card->deleteLater();

                if (choice == "spade")
                    new_card->setSuit(Card::Spade);
                else
                    new_card->setSuit(Card::Heart);

                LogMessage log;
                log.type = "#ZhenyiRetrial";
                log.from = player;
                log.to << judge->who;
                log.arg2 = QString::number(5);
                log.arg = new_card->getSuitString();
                room->sendLog(log);
                room->broadcastUpdateCard(room->getAllPlayers(true), judge->card->getId(), new_card);
                judge->updateResult();
            }
        } else if (event == PreCardUsed) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->getSkillName() != objectName()) return false;
            player->loseMark("@flhoutu");
        } else {
            DamageStruct damage = data.value<DamageStruct>();
            if (damage.nature == DamageStruct::Normal) return false;
            if (player->getMark("@flgouchen") <= 0 || !player->askForSkillInvoke(this, QString("flgouchen"))) return false;
            room->broadcastSkillInvoke(objectName());
            player->loseMark("@flgouchen");

            QList<int> basic, equip, trick;
            foreach (int id, room->getDrawPile()) {
                const Card *c = Sanguosha->getCard(id);
                if (c->isKindOf("BasicCard"))
                    basic << id;
                else if (c->isKindOf("EquipCard"))
                    equip << id;
                else if (c->isKindOf("TrickCard"))
                    trick << id;
            }

            DummyCard *dummy = new DummyCard;
            if (!basic.isEmpty())
                dummy->addSubcard(basic.at(qrand() % basic.length()));
            if (!equip.isEmpty())
                dummy->addSubcard(equip.at(qrand() % equip.length()));
            if (!trick.isEmpty())
                dummy->addSubcard(trick.at(qrand() % trick.length()));

            if (dummy->subcardsLength() > 0)
                room->obtainCard(player, dummy, false);
            delete dummy;
        }
        return false;
    }
};

class Dianhua : public PhaseChangeSkill
{
public:
    Dianhua() : PhaseChangeSkill("dianhua")
    {
        frequency = Frequent;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Start && player->getPhase() != Player::Finish) return false;
        int x = 0;
        if (player->getMark("@flziwei") > 0)
            x++;
        if (player->getMark("@flhoutu") > 0)
            x++;
        if (player->getMark("@flyuqing") > 0)
            x++;
        if (player->getMark("@flgouchen") > 0)
            x++;
        if (x == 0) return false;
        if (!player->askForSkillInvoke(this)) return false;
        room->broadcastSkillInvoke(objectName());
        room->askForGuanxing(player, room->getNCards(x, false), Room::GuanxingUpOnly);
        return false;
    }
};

class TenyearZhenyiVS : public OneCardViewAsSkill
{
public:
    TenyearZhenyiVS() : OneCardViewAsSkill("tenyearzhenyi")
    {
        filter_pattern = ".|.|.|hand";
        response_or_use = true;
    }

    bool isEnabledAtPlay(const Player *) const
    {
        return false;
    }

    bool isEnabledAtResponse(const Player *player, const QString &pattern) const
    {
        return pattern.contains("peach") && !player->hasFlag("Global_PreventPeach")
			&& player->getMark("@flhoutu") > 0 && !player->hasFlag("CurrentPlayer");
    }

    const Card *viewAs(const Card *originalCard) const
    {
        Peach *peach = new Peach(originalCard->getSuit(), originalCard->getNumber());
        peach->addSubcard(originalCard->getId());
        peach->setSkillName(objectName());
        return peach;
    }
};

class TenyearZhenyi : public TriggerSkill
{
public:
    TenyearZhenyi() : TriggerSkill("tenyearzhenyi")
    {
        events << AskForRetrial << DamageCaused << Damaged << PreCardUsed;
        view_as_skill = new TenyearZhenyiVS;
    }

    int getPriority(TriggerEvent triggerEvent) const
    {
        if (triggerEvent == PreCardUsed)
            return 5;
        return TriggerSkill::getPriority(triggerEvent);
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == DamageCaused) {
            if (player->getMark("@flyuqing") > 0) {
                player->tag["flyuqing_tenyear"] = data;
                DamageStruct damage = data.value<DamageStruct>();
                bool invoke = player->askForSkillInvoke(this, QString("flyuqing:%1").arg(damage.to->objectName()));
                player->tag.remove("flyuqing_tenyear");
                if (!invoke) return false;
                room->broadcastSkillInvoke(objectName());
                player->loseMark("@flyuqing");
                ++damage.damage;
                data = QVariant::fromValue(damage);
            }
        } else if (event == AskForRetrial) {
            JudgeStruct *judge = data.value<JudgeStruct *>();
            if (player->getMark("@flziwei") > 0) {
                player->tag["flziwei_tenyear"] = data;
                bool invoke = player->askForSkillInvoke("tenyearzhenyi", QString("flziwei:%1").arg(judge->who->objectName()));
                player->tag.remove("flziwei_tenyear");
                if (!invoke) return false;
                room->broadcastSkillInvoke(objectName());
                player->loseMark("@flziwei");
                QString choice = room->askForChoice(player, "zhenyi", "spade+heart", data);

                WrappedCard *new_card = Sanguosha->getWrappedCard(judge->card->getId());
                new_card->setSkillName("tenyearzhenyi");
                new_card->setNumber(5);
                new_card->setModified(true);
                new_card->deleteLater();

                if (choice == "spade")
                    new_card->setSuit(Card::Spade);
                else
                    new_card->setSuit(Card::Heart);

                LogMessage log;
                log.type = "#ZhenyiRetrial";
                log.from = player;
                log.to << judge->who;
                log.arg2 = QString::number(5);
                log.arg = new_card->getSuitString();
                room->sendLog(log);
                room->broadcastUpdateCard(room->getAllPlayers(true), judge->card->getId(), new_card);
                judge->updateResult();
            }
        } else if (event == PreCardUsed) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->getSkillName() != objectName()) return false;
            player->loseMark("@flhoutu");
        } else {
            DamageStruct damage = data.value<DamageStruct>();
            if (damage.nature == DamageStruct::Normal) return false;
            if (player->getMark("@flgouchen") <= 0 || !player->askForSkillInvoke("zhenyi", QString("flgouchen"))) return false;
            room->broadcastSkillInvoke(objectName());
            player->loseMark("@flgouchen");

            QList<int> basic, equip, trick;
            foreach (int id, room->getDrawPile()) {
                const Card *c = Sanguosha->getCard(id);
                if (c->isKindOf("BasicCard"))
                    basic << id;
                else if (c->isKindOf("EquipCard"))
                    equip << id;
                else if (c->isKindOf("TrickCard"))
                    trick << id;
            }

            DummyCard *dummy = new DummyCard;
            if (!basic.isEmpty())
                dummy->addSubcard(basic.at(qrand() % basic.length()));
            if (!equip.isEmpty())
                dummy->addSubcard(equip.at(qrand() % equip.length()));
            if (!trick.isEmpty())
                dummy->addSubcard(trick.at(qrand() % trick.length()));

            if (dummy->subcardsLength() > 0)
                room->obtainCard(player, dummy, false);
            delete dummy;
        }
        return false;
    }
};

class Zhidao : public TriggerSkill
{
public:
    Zhidao() : TriggerSkill("zhidao")
    {
        events << Damage;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->getPhase() != Player::Play || player->getMark("zhidao-PlayClear") > 0) return false;
        DamageStruct damage = data.value<DamageStruct>();
        if (damage.to == player) return false;
        room->addPlayerMark(player, "zhidao-PlayClear");

        if (damage.to->isDead() || damage.to->isAllNude()) return false;
        room->sendCompulsoryTriggerLog(player, objectName(), true, true);
        DummyCard get;
        if (!damage.to->isKongcheng()) {
            int id = room->askForCardChosen(player, damage.to, "h", objectName());
            get.addSubcard(id);
        }
        if (!damage.to->getEquips().isEmpty()) {
            int id = room->askForCardChosen(player, damage.to, "e", objectName());
            get.addSubcard(id);
        }
        if (!damage.to->getJudgingArea().isEmpty()) {
            int id = room->askForCardChosen(player, damage.to, "j", objectName());
            get.addSubcard(id);
        }
        if (get.subcardsLength() > 0) {
            CardMoveReason reason(CardMoveReason::S_REASON_EXTRACTION, player->objectName());
            room->obtainCard(player, &get, reason, false);
            room->addPlayerMark(player, "zhidao-Clear");
        }
        return false;
    }
};

class ZhidaoPro : public ProhibitSkill
{
public:
    ZhidaoPro() : ProhibitSkill("#zhidao-pro")
    {
    }

    bool isProhibited(const Player *from, const Player *to, const Card *card, const QList<const Player *> &) const
    {
        return from->getMark("zhidao-Clear") > 0 && from != to && !card->isKindOf("SkillCard");
    }
};

class SpJili : public TriggerSkill
{
public:
    SpJili() : TriggerSkill("spjili")
    {
        events << TargetConfirming;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.card->isKindOf("SkillCard") || !use.card->isRed()) return false;
        if (!use.card->isKindOf("BasicCard") && !use.card->isNDTrick()) return false;

        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->isDead() || use.to.contains(p) || use.from == p || !p->hasSkill(this)) continue;
            if (player->distanceTo(p) != 1) return false;
            if (use.from && use.from->isAlive() && use.from->isProhibited(p, use.card)) continue;
            int n = 1;
            if (use.card->isKindOf("Peach") || use.card->isKindOf("ExNihilo") || use.card->isKindOf("Analeptic"))
                n = 2;
            //room->sendCompulsoryTriggerLog(p, objectName(), true, true, n);
            LogMessage log;
            log.type = "#SPJiliAdd";
            log.from = p;
            log.to << use.from;
            log.arg = objectName();
            log.arg2 = use.card->objectName();
            room->sendLog(log);
            room->notifySkillInvoked(p, objectName());
            room->broadcastSkillInvoke(objectName(), n);
            room->doAnimate(1, use.from->objectName(), p->objectName());

            use.to.append(p);
            room->sortByActionOrder(use.to);
            data = QVariant::fromValue(use);
            room->getThread()->trigger(TargetConfirming, room, p, data);
        }
        return false;
    }
};

LianzhuCard::LianzhuCard(QString lianzhu) : lianzhu(lianzhu)
{
    will_throw = false;
    handling_method = Card::MethodNone;
}

void LianzhuCard::onEffect(CardEffectStruct &effect) const
{
    Room *room = effect.from->getRoom();
    int id = getSubcards().first();
    room->showCard(effect.from, id);
    CardMoveReason reason(CardMoveReason::S_REASON_GIVE, effect.from->objectName(), effect.to->objectName(), lianzhu, QString());
    room->obtainCard(effect.to, this, reason, true);
    if (effect.to->isDead()) return;
    const Card *card = Sanguosha->getCard(id);
    if (!card->isBlack()) {
        if (lianzhu == "tenyearlianzhu" && card->isRed())
            effect.from->drawCards(1, lianzhu);
        return;
    }
    effect.to->tag["LianzhuFrom"] = QVariant::fromValue(effect.from);
    const Card *dis = room->askForDiscard(effect.to, lianzhu, 2, 2, true, true, "lianzhu-discard:" + effect.from->objectName());
    effect.to->tag.remove("LianzhuFrom");
    if (dis) return;
    effect.from->drawCards(2, lianzhu);
}

TenyearLianzhuCard::TenyearLianzhuCard() : LianzhuCard("tenyearlianzhu")
{
    will_throw = false;
    handling_method = Card::MethodNone;
}

class Lianzhu : public OneCardViewAsSkill
{
public:
    Lianzhu(const QString &lianzhu) : OneCardViewAsSkill(lianzhu), lianzhu(lianzhu)
    {
        filter_pattern = ".";
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        if (lianzhu == "lianzhu")
            return !player->hasUsed("LianzhuCard");
        else if (lianzhu == "tenyearlianzhu")
            return !player->hasUsed("TenyearLianzhuCard");
        else
            return false;
    }

    const Card *viewAs(const Card *originalCard) const
    {
        if (lianzhu == "lianzhu") {
            LianzhuCard *card = new LianzhuCard;
            card->addSubcard(originalCard);
            return card;
        } else if (lianzhu == "tenyearlianzhu") {
            TenyearLianzhuCard *card = new TenyearLianzhuCard;
            card->addSubcard(originalCard);
            return card;
        }
        return NULL;
    }
private:
    QString lianzhu;
};

class Xiahui : public TriggerSkill
{
public:
    Xiahui(const QString &xiahui) : TriggerSkill(xiahui), xiahui(xiahui)
    {
        events << EventPhaseProceeding << CardsMoveOneTime;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseProceeding) {
            if (player->getPhase() != Player::Discard) return false;
            QList<int> blacks;
            foreach (int id, player->handCards()) {
                if (Sanguosha->getCard(id)->isBlack())
                    blacks << id;
            }
            room->sendCompulsoryTriggerLog(player, this);
            if (blacks.isEmpty()) return false;
            room->ignoreCards(player, blacks);
        } else {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if ((move.from_places.contains(Player::PlaceHand) || move.from_places.contains(Player::PlaceEquip))
				&& move.to_place == Player::PlaceHand && move.from != move.to and move.from == player) {
				ServerPlayer *to = (ServerPlayer *)move.to;
				if (!to || to->isDead()) return false;
				QString string = xiahui + "_limited" + player->objectName();
				QVariantList limited = to->tag[string].toList();
				for (int i = 0; i < move.card_ids.length(); i++) {
					if (!Sanguosha->getCard(move.card_ids.at(i))->isBlack()) continue;
					if (move.from_places.at(i) == Player::PlaceHand || move.from_places.at(i) == Player::PlaceEquip) {
						if (!limited.contains(QVariant(move.card_ids.at(i))))
							limited << move.card_ids.at(i);
					}
				}
				if (limited.isEmpty()) return false;
				room->sendCompulsoryTriggerLog(player, this);
				to->tag[string] = limited;

				foreach (int id, VariantList2IntList(limited))
					room->setPlayerCardLimitation(to, "use,response,discard", QString::number(id), false);
            }
        }
        return false;
    }
private:
    QString xiahui;
};

class XiahuiClear : public TriggerSkill
{
public:
    XiahuiClear(const QString &xiahui) : TriggerSkill("#" + xiahui + "-clear"), xiahui(xiahui)
    {
        events << EventLoseSkill << HpChanged << Death << EventPhaseEnd;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventLoseSkill) {
            if (player->isDead() || data.toString() != xiahui) return false;
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                QString string = xiahui + "_limited" + player->objectName();
                QVariantList limited = p->tag[string].toList();
                if (limited.isEmpty()) continue;
                QList<int> limit_ids = VariantList2IntList(limited);
                p->tag.remove(string);

                foreach (int id, limit_ids) {
                    room->removePlayerCardLimitation(p, "use,response,discard", QString::number(id) + "$0");
                }
            }
        } else if (event == HpChanged) {
            if (player->isDead() || data.isNull() || data.canConvert<RecoverStruct>()) return false;
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                QString string = xiahui + "_limited" + p->objectName();
                QVariantList limited = player->tag[string].toList();
                if (limited.isEmpty()) continue;
                QList<int> limit_ids = VariantList2IntList(limited);
                player->tag.remove(string);

                foreach (int id, limit_ids) {
                    room->removePlayerCardLimitation(player, "use,response,discard", QString::number(id) + "$0");
                }
            }
        } else if (event == EventPhaseEnd) {
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (player->isDead()) return false;
                if (p->isDead() || !p->hasSkill("tenyearxiahui") || player->getMark("tenyearxiahui_lose_" + p->objectName() + "-Clear") <=0)
                    continue;
                QString string = "tenyearxiahui_limited" + p->objectName();
                QVariantList limited = player->tag[string].toList();
                if (limited.isEmpty()) continue;
                QList<int> limited_ids = VariantList2IntList(limited);
                bool contain = false;
                foreach (int id, player->handCards()) {
                    if (limited_ids.contains(id)) {
                        contain = true;
                        break;
                    }
                }
                if (contain) continue;
                room->sendCompulsoryTriggerLog(p, "tenyearxiahui", true, true);
                room->loseHp(HpLostStruct(player, 1, "tenyearxiahui", p));
            }
        } else {
            DeathStruct death = data.value<DeathStruct>();
            if (death.who == player && player->hasSkill("xiahui")) {
                foreach (ServerPlayer *p, room->getAlivePlayers()) {
                    QString string = xiahui + "_limited" + player->objectName();
                    QVariantList limited = p->tag[string].toList();
                    if (limited.isEmpty()) continue;
                    QList<int> limit_ids = VariantList2IntList(limited);
                    p->tag.remove(string);

                    foreach (int id, limit_ids) {
                        room->removePlayerCardLimitation(p, "use,response,discard", QString::number(id) + "$0");
                    }
                }
            } else {
                foreach (ServerPlayer *p, room->getAlivePlayers()) {
                    QString string = xiahui + "_limited" + p->objectName();
                    QVariantList limited = player->tag[string].toList();
                    if (limited.isEmpty()) continue;
                    QList<int> limit_ids = VariantList2IntList(limited);
                    player->tag.remove(string);

                    foreach (int id, limit_ids) {
                        room->removePlayerCardLimitation(player, "use,response,discard", QString::number(id) + "$0");
                    }
                }
            }
        }
        return false;
    }
private:
    QString xiahui;
};

class TenyearXiahuiMove : public TriggerSkill
{
public:
    TenyearXiahuiMove() : TriggerSkill("#tenyearxiahui-move")
    {
        events << CardsMoveOneTime;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (!move.from || move.from->isDead()) return false;
        if (!move.from_places.contains(Player::PlaceHand) && !move.from_places.contains(Player::PlaceEquip)) return false;
        ServerPlayer *from = (ServerPlayer *)move.from;
        QString string = "tenyearxiahui_limited" + player->objectName();
        QVariantList limited = from->tag[string].toList();
        if (limited.isEmpty()) return false;
        QList<int> limited_ids = VariantList2IntList(limited);

        for (int i = 0; i < move.card_ids.length(); i++) {
            if (move.from_places.at(i) != Player::PlaceHand && move.from_places.at(i) != Player::PlaceEquip) continue;
            if (!limited_ids.contains(move.card_ids.at(i))) continue;
            room->addPlayerMark(from, "tenyearxiahui_lose_" + player->objectName() + "-Clear");
            break;
        }
        return false;
    }
};

class Fuqi : public TriggerSkill
{
public:
    Fuqi() : TriggerSkill("fuqi")
    {
        events << CardUsed;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.card->isKindOf("SkillCard")) return false;

        QList<ServerPlayer *> tos;
        foreach (ServerPlayer *p, room->getOtherPlayers(use.from)) {
            if (p->distanceTo(use.from) != 1) continue;
            tos << p;
            use.no_respond_list << p->objectName();
        }
        if (tos.isEmpty()) return false;

        LogMessage log;
        log.type = "#FuqiNoResponse";
        log.from = use.from;
        log.arg = objectName();
        log.card_str = use.card->toString();
        log.to = tos;
        room->sendLog(log);
        room->notifySkillInvoked(use.from, objectName());
        room->broadcastSkillInvoke(objectName());

        data = QVariant::fromValue(use);
        return false;
    }
};

class Jiaozi : public TriggerSkill
{
public:
    Jiaozi() : TriggerSkill("jiaozi")
    {
        events << DamageCaused << DamageInflicted;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        int hand = player->getHandcardNum();
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            if (p->getHandcardNum() >= hand && p != player)
                return false;
        }

        LogMessage log;
        log.from = player;
        log.arg = objectName();
        if (event == DamageCaused) {
            if (damage.to->isDead()) return false;
            log.type = "#JiaoziDoDamage";
            log.to << damage.to;
        } else {
            log.type = "#JiaoziSufferDamage";
        }
        log.arg2 = QString::number(++damage.damage);
        room->sendLog(log);
        room->notifySkillInvoked(player, objectName());
        room->broadcastSkillInvoke(objectName());

        data = QVariant::fromValue(damage);
        return false;
    }
};

class Zongkui : public TriggerSkill
{
public:
    Zongkui() : TriggerSkill("zongkui")
    {
        events << EventPhaseStart << RoundStart;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() != Player::RoundStart) return false;
            QList<ServerPlayer *> players;
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (p->getMark("&kui") <= 0)
                    players << p;
            }
            if (players.isEmpty()) return false;
            ServerPlayer *target = room->askForPlayerChosen(player, players, objectName(), "@zongkui-invoke", true, true);
            if (!target) return false;
            room->broadcastSkillInvoke(objectName());
            target->gainMark("&kui");
        } else {
            int hp = player->getHp();
            QList<ServerPlayer *> players;
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (p->getHp() < hp)
                    hp = p->getHp();
            }
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (p->getHp() == hp && p->getMark("&kui") <= 0)
                    players << p;
            }
            if (players.isEmpty()) return false;
            room->sendCompulsoryTriggerLog(player, objectName(), true, true);
            ServerPlayer *target = room->askForPlayerChosen(player, players, objectName(), "@zongkui-trigger");
            room->doAnimate(1, player->objectName(), target->objectName());
            target->gainMark("&kui");
        }
        return false;
    }
};

class Guju : public MasochismSkill
{
public:
    Guju() : MasochismSkill("guju")
    {
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    void onDamaged(ServerPlayer *player, const DamageStruct &) const
    {
        if (player->getMark("&kui") <= 0) return;
        Room *room = player->getRoom();
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->isDead() || !p->hasSkill(this)) continue;
            room->sendCompulsoryTriggerLog(p, objectName(), true, true);
            p->drawCards(1, objectName());
        }
    }
};

class Baijia : public PhaseChangeSkill
{
public:
    Baijia() : PhaseChangeSkill("baijia")
    {
        frequency = Wake;
        waked_skills = "spcanshi";
    }

    bool canWake(TriggerEvent, ServerPlayer *player, QVariant &, Room *room) const
    {
        if (player->getPhase() != Player::Start || player->getMark(objectName()) > 0) return false;
        if (player->canWake(objectName())) return true;
        int mark = player->getMark("&baijia_num") + player->getMark("baijia_num");
        if (mark >= 7) {
            LogMessage log;
            log.type = "#BaijiaWake";
            log.from = player;
            log.arg = objectName();
            log.arg2 = QString::number(mark);
            room->sendLog(log);
            return true;
        }
        return false;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        room->notifySkillInvoked(player, objectName());
        room->broadcastSkillInvoke(objectName());
        room->doSuperLightbox(player, objectName());
        room->addPlayerMark(player, objectName());
        if (room->changeMaxHpForAwakenSkill(player, 1, objectName())) {
            room->recover(player, RecoverStruct("baijia", player));
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (p->isAlive() && p->getMark("&kui") <= 0)
                    p->gainMark("&kui");
            }
            room->handleAcquireDetachSkills(player, "-guju|spcanshi");
        }
        return false;
    }
};

class BaijiaRecord : public TriggerSkill
{
public:
    BaijiaRecord() : TriggerSkill("#baijia")
    {
        events << CardsMoveOneTime;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (move.to && move.to->isAlive() && move.to == player && move.to_place == Player::PlaceHand && move.reason.m_skillName == "guju") {
            if (player->hasSkill("baijia", true))
                room->addPlayerMark(player, "&baijia_num", move.card_ids.length());
            else
                room->addPlayerMark(player, "baijia_num", move.card_ids.length());
        }
        return false;
    }
};

SpCanshiCard::SpCanshiCard()
{
}

bool SpCanshiCard::targetFilter(const QList<const Player *> &, const Player *to_select, const Player *Self) const
{
    QStringList names = Self->property("spcanshi_ava").toString().split("+");
    return to_select->getMark("&kui") > 0 && names.contains(to_select->objectName());
}

void SpCanshiCard::onUse(Room *room, CardUseStruct &card_use) const
{
    foreach (ServerPlayer *p, card_use.to) {
        room->doAnimate(1, card_use.from->objectName(), p->objectName());
        room->setPlayerFlag(p, "spcanshi_extra");
    }
}

class SpCanshiVS : public ZeroCardViewAsSkill
{
public:
    SpCanshiVS() : ZeroCardViewAsSkill("spcanshi")
    {
        response_pattern = "@@spcanshi";
    }

    bool isEnabledAtPlay(const Player *) const
    {
        return false;
    }

    const Card *viewAs() const
    {
        return new SpCanshiCard;
    }
};

class SpCanshi : public TriggerSkill
{
public:
    SpCanshi() : TriggerSkill("spcanshi")
    {
        events << TargetSpecifying;
        view_as_skill = new SpCanshiVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("BasicCard") && !use.card->isNDTrick()) return false;
        if (use.card->isKindOf("Collateral")) return false;
        if (use.to.length() != 1) return false;
        if (use.from->hasSkill(this)) {
            QStringList ava;
            room->setCardFlag(use.card, "spcanshi_distance");
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if ((use.card->isKindOf("AOE") && p == use.from) || p->getMark("&kui") <= 0) continue;
                if (use.to.contains(p) || room->isProhibited(use.from, p, use.card)) continue;
                if (use.card->targetFixed()) {
                    if (!use.card->isKindOf("Peach") || p->isWounded())
                        ava << p->objectName();
                } else {
                    if (use.card->targetFilter(QList<const Player *>(), p, use.from))
                        ava << p->objectName();
                }
            }
            room->setCardFlag(use.card, "-spcanshi_distance");
            if (ava.isEmpty()) return false;
            QString names = ava.join("+");
            room->setPlayerProperty(player, "spcanshi_ava", names);
            player->tag["SPCanshiForAI"] = data;
            if (!room->askForUseCard(player, "@@spcanshi", "@spcanshi:" + use.card->objectName())) {
                room->setPlayerProperty(player, "spcanshi_ava", QString());
                player->tag.remove("SPCanshiForAI");
            } else {
                room->setPlayerProperty(player, "spcanshi_ava", QString());
                player->tag.remove("SPCanshiForAI");
                QList<ServerPlayer *> tos;
                foreach (ServerPlayer *p, room->getAlivePlayers()) {
                    if (p->hasFlag("spcanshi_extra")) {
                        room->setPlayerFlag(p, "-spcanshi_extra");
                        use.to.append(p);
                        tos << p;
                    }
                }
                if (tos.isEmpty()) return false;
                room->sortByActionOrder(tos);
                room->sortByActionOrder(use.to);
                data = QVariant::fromValue(use);
                LogMessage log;
                log.type = "#QiaoshuiAdd";
                log.from = player;
                log.to = tos;
                log.card_str = use.card->toString();
                log.arg = objectName();
                room->sendLog(log);
                room->broadcastSkillInvoke(objectName());
                room->notifySkillInvoked(player, objectName());
                foreach (ServerPlayer *p, tos) {
                    if (p->getMark("&kui") > 0)
                        p->loseAllMarks("&kui");
                }
            }
        } else {
            if (!use.to.first()->hasSkill(this) || use.from->getMark("&kui") <= 0) return false;
            use.to.first()->tag["SPCanshi"] = data;
            bool invoke = use.to.first()->askForSkillInvoke(this, QVariant::fromValue(use.from));
            use.to.first()->tag.remove("SPCanshi");
            if (!invoke) return false;
            room->broadcastSkillInvoke(objectName());
            use.to.removeOne(use.to.first());
            data = QVariant::fromValue(use);
            use.from->loseAllMarks("&kui");
        }
        return false;
    }
};

class SpCanshiMod : public TargetModSkill
{
public:
    SpCanshiMod() : TargetModSkill("#spcanshi-target")
    {
        frequency = NotFrequent;
        pattern = ".";
    }

    int getDistanceLimit(const Player *from, const Card *card, const Player *) const
    {
        if (card->hasFlag("spcanshi_distance") && from->hasSkill("spcanshi"))
            return 1000;
        else
            return 0;
    }
};

class Xiefang : public DistanceSkill
{
public:
    Xiefang() : DistanceSkill("xiefang")
    {
    }

    int getCorrect(const Player *from, const Player *) const
    {
        if (from->hasSkill(this)) {
            int x=0;
            QList<const Player *> players = from->getAliveSiblings();
            players << from;
            foreach (const Player *p, players) {
                if (p->isFemale())
                    x++;
            }
            return -x;
        } else
            return 0;
    }
};

class Zhengnan : public TriggerSkill
{
public:
    Zhengnan() : TriggerSkill("zhengnan")
    {
        events << Death;
        frequency = Frequent;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *guansuo, QVariant &data) const
    {
        DeathStruct death = data.value<DeathStruct>();
        ServerPlayer *player = death.who;
        if (guansuo == player) return false;
        if (guansuo->isAlive() && room->askForSkillInvoke(guansuo, objectName(), data)) {
            room->broadcastSkillInvoke(objectName());
            QStringList choices;
            choices << "draw";
            if (!guansuo->hasSkill("wusheng", true)) choices << "wusheng";
            if (!guansuo->hasSkill("dangxian", true)) choices << "dangxian";
            if (!guansuo->hasSkill("zhiman"), true) choices << "zhiman";
            if (choices.isEmpty()) return false;
            QString choice = room->askForChoice(guansuo, "zhengnan", choices.join("+"), QVariant());
            if (choice == "draw")
                guansuo->drawCards(3, objectName());
            else {
                if (!guansuo->hasSkill(choice, true))
                    room->handleAcquireDetachSkills(guansuo, choice);
            }
        }
        return false;
    }
};

class OLZhengnan : public TriggerSkill
{
public:
    OLZhengnan() : TriggerSkill("olzhengnan")
    {
        events << Death;
        frequency = Frequent;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *guansuo, QVariant &data) const
    {
        DeathStruct death = data.value<DeathStruct>();
        ServerPlayer *player = death.who;
        if (guansuo == player) return false;
        if (guansuo->isAlive() && room->askForSkillInvoke(guansuo, objectName(), data)) {
            room->broadcastSkillInvoke(objectName());
            guansuo->drawCards(3, objectName());
            if (guansuo->isDead()) return false;
            QStringList choices;
            if (!guansuo->hasSkill("wusheng", true)) choices << "wusheng";
            if (!guansuo->hasSkill("dangxian", true)) choices << "dangxian";
            if (!guansuo->hasSkill("zhiman", true)) choices << "zhiman";
            if (choices.isEmpty()) return false;
            QString choice = room->askForChoice(guansuo, "olzhengnan", choices.join("+"), QVariant());
            if (!guansuo->hasSkill(choice))
                room->handleAcquireDetachSkills(guansuo, choice);
        }
        return false;
    }
};

class TenyearZhengnan : public TriggerSkill
{
public:
    TenyearZhengnan() : TriggerSkill("tenyearzhengnan")
    {
        events << Dying;
        frequency = Frequent;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *guansuo, QVariant &data) const
    {
        DyingStruct dying = data.value<DyingStruct>();
        QStringList names = guansuo->property("tenyearzhengnan_names").toStringList();
        if (names.contains(dying.who->objectName())) return false;
        if (!guansuo->askForSkillInvoke(this)) return false;
        room->broadcastSkillInvoke(objectName());
        names << dying.who->objectName();
        room->setPlayerProperty(guansuo, "tenyearzhengnan_names", names);
        room->recover(guansuo, RecoverStruct("tenyearzhengnan", guansuo));
        guansuo->drawCards(1, objectName());
        QStringList choices;
        if (!guansuo->hasSkill("tenyearwusheng", true)) choices << "wusheng";
        if (!guansuo->hasSkill("tenyeardangxian", true)) choices << "dangxian";
        if (!guansuo->hasSkill("tenyearzhiman", true)) choices << "zhiman";
        if (choices.isEmpty())
            guansuo->drawCards(3, objectName());
        else {
            QString choice = room->askForChoice(guansuo, "tenyearzhengnan", choices.join("+"), QVariant());
            if (!guansuo->hasSkill("tenyear" + choice, true))
                room->handleAcquireDetachSkills(guansuo, "tenyear" + choice);
        }
        return false;
    }
};

FanghunCard::FanghunCard()
{
    will_throw = false;
    handling_method = Card::MethodNone;
    m_skillName = "fanghun";
}

bool FanghunCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    QString pattern = Sanguosha->currentRoomState()->getCurrentCardUsePattern();
    CardUseStruct::CardUseReason reason = Sanguosha->currentRoomState()->getCurrentCardUseReason();

    if (this->subcardsLength() != 0 && (reason == CardUseStruct::CARD_USE_REASON_PLAY || (reason == CardUseStruct::CARD_USE_REASON_RESPONSE_USE &&
                                   (pattern.contains("slash") || pattern.contains("Slash"))))) {
        Slash *slash = new Slash(NoSuit, 0);
        slash->setSkillName("_longdan");
        slash->addSubcards(this->getSubcards());
        slash->deleteLater();
        return slash->targetFilter(targets, to_select, Self);
    }
    return false;
}

bool FanghunCard::targetsFeasible(const QList<const Player *> &targets, const Player *Self) const
{
    CardUseStruct::CardUseReason reason = Sanguosha->currentRoomState()->getCurrentCardUseReason();
    QString pattern = Sanguosha->currentRoomState()->getCurrentCardUsePattern();

    if (reason == CardUseStruct::CARD_USE_REASON_PLAY || (reason == CardUseStruct::CARD_USE_REASON_RESPONSE_USE &&
                                         (pattern.contains("slash") || pattern.contains("Slash")))) {
        const Card *card = Sanguosha->getCard(this->getSubcards().first());
        Slash *slash = new Slash(card->getSuit(), card->getNumber());
        slash->setSkillName("_longdan");
        slash->addSubcard(card);
        slash->deleteLater();
        QList<const Player *> players;
        foreach (const Player *p, targets) {
            players <<p;
        }
        return slash->targetsFeasible(players, Self);
    } else {
        return targets.length() == 0;
    }
}

const Card *FanghunCard::validate(CardUseStruct &card_use) const
{
    ServerPlayer *player = card_use.from;
    Room *room = player->getRoom();

    CardUseStruct::CardUseReason reason = Sanguosha->currentRoomState()->getCurrentCardUseReason();
    QString pattern = Sanguosha->currentRoomState()->getCurrentCardUsePattern();

    if (reason == CardUseStruct::CARD_USE_REASON_PLAY || (reason == CardUseStruct::CARD_USE_REASON_RESPONSE_USE &&
                                            (pattern.contains("slash") || pattern.contains("Slash")))) {
        const Card *card = Sanguosha->getCard(this->getSubcards().first());
        Slash *slash = new Slash(card->getSuit(), card->getNumber());
        slash->setSkillName("_longdan");
        slash->addSubcard(card);
        slash->setFlags("JINGYIN");
		slash->deleteLater();
        for (int i = card_use.to.length() - 1; i >=0 ; i--) {
            if (!player->canSlash(card_use.to.at(i)))
                card_use.to.removeOne(card_use.to.at(i));
        }
        if (card_use.to.isEmpty()) return NULL;
        LogMessage log;
        log.type = "#InvokeSkill";
        log.from = player;
        log.arg = m_skillName;
        room->sendLog(log);
        room->notifySkillInvoked(player, m_skillName);
        room->broadcastSkillInvoke(m_skillName);
        player->loseMark("&meiying");
        room->setPlayerMark(player, m_skillName + "_id", this->getSubcards().first() + 1);
        //room->useCard(CardUseStruct(slash, player, card_use.to), player->getPhase() == Player::Play);
       // player->drawCards(1, objectName());
        return slash;
    } else {
        const Card *card = Sanguosha->getCard(this->getSubcards().first());
        Jink *jink = new Jink(card->getSuit(), card->getNumber());
        jink->setSkillName("_longdan");
        jink->addSubcard(card);
        jink->setFlags("JINGYIN");
		jink->deleteLater();
        LogMessage log;
        log.type = "#InvokeSkill";
        log.from = player;
        log.arg = m_skillName;
        room->sendLog(log);
        room->notifySkillInvoked(player, m_skillName);
        room->broadcastSkillInvoke(m_skillName);
        player->loseMark("&meiying");
        room->setPlayerMark(player, m_skillName + "_id", this->getSubcards().first() + 1);
        return jink;
    }
    return NULL;
}

const Card *FanghunCard::validateInResponse(ServerPlayer *player) const
{
    Room *room = player->getRoom();
    QString pattern = Sanguosha->currentRoomState()->getCurrentCardUsePattern();

    if (pattern == "jink") {
        const Card *card = Sanguosha->getCard(this->getSubcards().first());
        Jink *jink = new Jink(card->getSuit(), card->getNumber());
        jink->setSkillName("_longdan");
        jink->addSubcard(card);
        jink->setFlags("JINGYIN");
		jink->deleteLater();
        LogMessage log;
        log.type = "#InvokeSkill";
        log.from = player;
        log.arg = m_skillName;
        room->sendLog(log);
        room->notifySkillInvoked(player, m_skillName);
        room->broadcastSkillInvoke(m_skillName);
        player->loseMark("&meiying");
        room->setPlayerMark(player, m_skillName + "_id", this->getSubcards().first() + 1);
        return jink;
    } else {
        const Card *card = Sanguosha->getCard(this->getSubcards().first());
        Slash *slash = new Slash(card->getSuit(), card->getNumber());
        slash->setSkillName("_longdan");
        slash->addSubcard(card);
        slash->setFlags("JINGYIN");
		slash->deleteLater();
        LogMessage log;
        log.type = "#InvokeSkill";
        log.from = player;
        log.arg = m_skillName;
        room->sendLog(log);
        room->notifySkillInvoked(player, m_skillName);
        room->broadcastSkillInvoke(m_skillName);
        player->loseMark("&meiying");
        room->setPlayerMark(player, m_skillName + "_id", this->getSubcards().first() + 1);
        return slash;
    }
    return NULL;
}

class FanghunViewAsSkill : public OneCardViewAsSkill
{
public:
    FanghunViewAsSkill(const QString &fanghun_skill) : OneCardViewAsSkill(fanghun_skill), fanghun_skill(fanghun_skill)
    {
        response_or_use = true;
    }

    bool viewFilter(const Card *to_select) const
    {
        const Card *card = to_select;

        switch (Sanguosha->currentRoomState()->getCurrentCardUseReason()) {
        case CardUseStruct::CARD_USE_REASON_PLAY: {
            return card->isKindOf("Jink");
        }
        case CardUseStruct::CARD_USE_REASON_RESPONSE:
        case CardUseStruct::CARD_USE_REASON_RESPONSE_USE: {
            QString pattern = Sanguosha->currentRoomState()->getCurrentCardUsePattern();
            if (pattern.contains("slash") || pattern.contains("Slash"))
                return card->isKindOf("Jink");
            else if (pattern == "jink")
                return card->isKindOf("Slash");
        }
        default:
            return false;
        }
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return Slash::IsAvailable(player) && player->getMark("&meiying") > 0;
    }

    bool isEnabledAtResponse(const Player *player, const QString &pattern) const
    {
        return (pattern == "jink" || pattern.contains("slash") || pattern.contains("Slash")) && player->getMark("&meiying") > 0;
    }

    const Card *viewAs(const Card *originalCard) const
    {
        if (fanghun_skill == "fanghun") {
            FanghunCard *card = new FanghunCard;
            card->addSubcard(originalCard);
            return card;
        }
        if (fanghun_skill == "olfanghun") {
            OLFanghunCard *card = new OLFanghunCard;
            card->addSubcard(originalCard);
            return card;
        }
        if (fanghun_skill == "mobilefanghun") {
            MobileFanghunCard *card = new MobileFanghunCard;
            card->addSubcard(originalCard);
            return card;
        }
        if (fanghun_skill == "tenyearfanghun") {
            TenyearFanghunCard *card = new TenyearFanghunCard;
            card->addSubcard(originalCard);
            return card;
        }
        return NULL;
    }

private:
    QString fanghun_skill;
};

class FanghunDraw : public TriggerSkill
{
public:
    FanghunDraw(const QString &fanghun_skill) : TriggerSkill("#" + fanghun_skill), fanghun_skill(fanghun_skill)
    {
        events << CardResponded << CardFinished << MarkChanged;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    int getPriority(TriggerEvent) const
    {
        return 0;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == CardResponded) {
            const Card *card = data.value<CardResponseStruct>().m_card;
            int id = card->getEffectiveId();
            foreach(ServerPlayer *p, room->getAllPlayers()) {
                int marks = p->getMark(fanghun_skill + "_id") - 1;
                if (marks < 0) continue;
                if (marks == id) {
                    room->setPlayerMark(player, fanghun_skill + "_id", 0);
                    p->drawCards(1, objectName());
                    break;
                }
            }
        } else if (triggerEvent == CardFinished) {
            const Card *card = data.value<CardUseStruct>().card;
            int id = card->getEffectiveId();
            foreach(ServerPlayer *p, room->getAllPlayers()) {
                int marks = p->getMark(fanghun_skill + "_id") - 1;
                if (marks < 0) continue;
                if (marks == id) {
                    room->setPlayerMark(player, fanghun_skill + "_id", 0);
                    p->drawCards(1, objectName());
                    break;
                }
            }
        } else {
			MarkStruct mark = data.value<MarkStruct>();
			if (mark.name == "&meiying" && mark.gain < 0)
				room->addPlayerMark(player, "meiying", -mark.gain);
			return false;
		}
        return false;
    }

private:
    QString fanghun_skill;
};

class Fanghun : public TriggerSkill
{
public:
    Fanghun() : TriggerSkill("fanghun")
    {
        events << Damage << Damaged;
        view_as_skill = new FanghunViewAsSkill("fanghun");
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (!damage.card || !damage.card->isKindOf("Slash")) return false;
        if ((triggerEvent == Damage && damage.by_user) || triggerEvent == Damaged) {
            room->sendCompulsoryTriggerLog(player, objectName(), true, true);
            player->gainMark("&meiying");
        }
        return false;
     }
};

class Fuhan : public PhaseChangeSkill
{
public:
    Fuhan() : PhaseChangeSkill("fuhan")
    {
        frequency = Limited;
        limit_mark = "@fuhanMark";
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::RoundStart) return false;
        if (player->getMark("@fuhanMark") <= 0 || player->getMark("&meiying") <= 0) return false;
        QString num = QString::number(player->getMark("meiying") + player->getMark("&meiying"));
        if (!player->askForSkillInvoke("fuhan", QString("fuhan_invoke:%1").arg(num))) return false;
        room->broadcastSkillInvoke(objectName());
        room->doSuperLightbox(player, "fuhan");
        room->removePlayerMark(player, "@fuhanMark");
        int meiying = player->getMark("&meiying");
        player->loseAllMarks("&meiying");
        player->drawCards(meiying, objectName());
        QStringList shus = Sanguosha->getLimitedGeneralNames("shu");
        QStringList five_shus;
        for (int i = 1; i < 6; i++) {
            if (shus.isEmpty()) break;
            QString name = shus.at((qrand() % shus.length()));
            five_shus << name;
            shus.removeOne(name);
        }
        if (five_shus.isEmpty()) return false;
        QString shu_general = room->askForGeneral(player, five_shus);
        room->changeHero(player, shu_general, false, false, (player->getGeneralName() != "zhaoxiang" && player->getGeneral2Name() == "zhaoxiang"));
        int n = player->getMark("meiying");
        room->setPlayerProperty(player, "maxhp", n);
        int hp = player->getHp();
        bool recover = true;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->getHp() < hp) {
                recover = false;
                break;
            }
        }
        if (recover == false) return false;
        room->recover(player, RecoverStruct("fuhan", player));
        return false;
    }
};

OLFanghunCard::OLFanghunCard() : FanghunCard()
{
    will_throw = false;
    handling_method = Card::MethodNone;
    m_skillName = "olfanghun";
}

class OLFanghun : public TriggerSkill
{
public:
    OLFanghun() : TriggerSkill("olfanghun")
    {
        events << Damage << Damaged;
        view_as_skill = new FanghunViewAsSkill("olfanghun");
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == Damage || triggerEvent == Damaged) {
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.card || !damage.card->isKindOf("Slash")) return false;
            if ((triggerEvent == Damage && damage.by_user) || triggerEvent == Damaged) {
                room->sendCompulsoryTriggerLog(player, objectName(), true, true);
                player->gainMark("&meiying", damage.damage);
            }
        }
        return false;
     }
};

class OLFuhan : public PhaseChangeSkill
{
public:
    OLFuhan() : PhaseChangeSkill("olfuhan")
    {
        frequency = Limited;
        limit_mark = "@olfuhanMark";
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::RoundStart) return false;
        if (player->getMark("@olfuhanMark") <= 0 || player->getMark("&meiying") <= 0) return false;
        int nn = player->getMark("meiying") + player->getMark("&meiying");
        nn = qMin(8, nn);
        nn = qMax(2, nn);
        QString num = QString::number(nn);
        if (!player->askForSkillInvoke("olfuhan", QString("olfuhan_invoke:%1").arg(num))) return false;
        room->broadcastSkillInvoke(objectName());
        room->doSuperLightbox(player, "olfuhan");
        room->removePlayerMark(player, "@olfuhanMark");
        player->loseAllMarks("&meiying");
        QStringList shus = Sanguosha->getLimitedGeneralNames("shu");
        QStringList five_shus;
        for (int i = 1; i < 6; i++) {
            if (shus.isEmpty()) break;
            QString name = shus.at((qrand() % shus.length()));
            five_shus << name;
            shus.removeOne(name);
        }
        if (five_shus.isEmpty()) return false;
        QString shu_general = room->askForGeneral(player, five_shus);
        room->changeHero(player, shu_general, false, false, (player->getGeneralName() != "ol_zhaoxiang" && player->getGeneral2Name() == "ol_zhaoxiang"));
        int n = player->getMark("meiying");
        n = qMin(8, n);
        n = qMax(2, n);
        room->setPlayerProperty(player, "maxhp", n);
        room->recover(player, RecoverStruct("olfuhan", player));
        return false;
    }
};

MobileFanghunCard::MobileFanghunCard() : FanghunCard()
{
    will_throw = false;
    handling_method = Card::MethodNone;
    m_skillName = "mobilefanghun";
}

class MobileFanghun : public TriggerSkill
{
public:
    MobileFanghun() : TriggerSkill("mobilefanghun")
    {
        events << Damage;
        view_as_skill = new FanghunViewAsSkill("mobilefanghun");
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (!damage.card || !damage.card->isKindOf("Slash")) return false;
        if (damage.by_user) {
            room->sendCompulsoryTriggerLog(player, objectName(), true, true);
            player->gainMark("&meiying", 1);
        }
        return false;
     }
};

class MobileFuhan : public PhaseChangeSkill
{
public:
    MobileFuhan() : PhaseChangeSkill("mobilefuhan")
    {
        frequency = Limited;
        limit_mark = "@mobilefuhanMark";
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::RoundStart) return false;
        if (player->getMark("@mobilefuhanMark") <= 0) return false;

        int nn = player->getMark("meiying") + player->getMark("&meiying");
        if (nn <= 0) return false;
        nn = qMin(room->getPlayers().length(), nn);
        QString num = QString::number(nn);
        if (!player->askForSkillInvoke("mobilefuhan", QString("mobilefuhan_invoke:%1").arg(num))) return false;
        room->broadcastSkillInvoke(objectName());
        room->doSuperLightbox(player, "mobilefuhan");
        room->removePlayerMark(player, "@mobilefuhanMark");
        player->loseAllMarks("&meiying");

        QStringList shus = Sanguosha->getLimitedGeneralNames("shu");
        foreach (QString name, shus) {
            if (hasshu(name, room))
                shus.removeOne(name);
        }
        QStringList five_shus;
        for (int i = 1; i < 6; i++) {
            if (shus.isEmpty()) break;
            QString name = shus.at((qrand() % shus.length()));
            five_shus << name;
            shus.removeOne(name);
        }
        if (five_shus.isEmpty()) return false;
        QString shu_general = room->askForGeneral(player, five_shus);
        room->changeHero(player, shu_general, false, false, (player->getGeneralName() != "mobile_zhaoxiang" && player->getGeneral2Name() == "mobile_zhaoxiang"));
        int n = player->getMark("meiying");
        n = qMin(room->getPlayers().length(), n);
        room->setPlayerProperty(player, "maxhp", n);
        if (!player->isLowestHpPlayer()) return false;
        room->recover(player, RecoverStruct("mobilefuhan", player));
        return false;
    }

    bool hasshu(const QString name, Room *room) const
    {
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            if (p->getGeneralName() == name || p->getGeneral2Name() == name)
                return true;
        }
        return false;
    }
};

TenyearFanghunCard::TenyearFanghunCard() : FanghunCard()
{
    will_throw = false;
    handling_method = Card::MethodNone;
    m_skillName = "tenyearfanghun";
}

class TenyearFanghun : public TriggerSkill
{
public:
    TenyearFanghun() : TriggerSkill("tenyearfanghun")
    {
        events << TargetSpecified << TargetConfirmed;
        view_as_skill = new FanghunViewAsSkill("tenyearfanghun");
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("Slash")) return false;
        if (triggerEvent == TargetSpecified || (triggerEvent == TargetConfirmed && use.to.contains(player))) {
            room->sendCompulsoryTriggerLog(player, objectName(), true, true);
            player->gainMark("&meiying", 1);
        }
        return false;
     }
};

class TenyearFuhan : public PhaseChangeSkill
{
public:
    TenyearFuhan() : PhaseChangeSkill("tenyearfuhan")
    {
        frequency = Limited;
        limit_mark = "@tenyearfuhanMark";
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::RoundStart || player->getMark("@tenyearfuhanMark") <= 0 ||
                player->getMark("&meiying") <= 0) return false;
        if (!player->askForSkillInvoke(this)) return false;
        room->broadcastSkillInvoke(objectName());
        room->doSuperLightbox(player, "tenyearfuhan");
        room->removePlayerMark(player, "@tenyearfuhanMark");
        int mark = player->getMark("&meiying");
        player->loseAllMarks("&meiying");
        player->drawCards(mark, objectName());

        if (!player->askForSkillInvoke("tenyearfuhan", QString("getskill"), false)) {
            if (!player->isLowestHpPlayer()) return false;
            room->recover(player, RecoverStruct("tenyearfuhan", player));
            return false;
        }

        QStringList all_shus = Sanguosha->getLimitedGeneralNames("shu");
        foreach (QString shu, all_shus) {
            const General *g = Sanguosha->getGeneral(shu);
            if (!g || g->getVisibleSkillList().isEmpty())
                all_shus.removeOne(shu);
        }
        if (all_shus.isEmpty()) return false;

        int n = room->alivePlayerCount();
        n = qMax(n, 4);
        QStringList shus;
        for (int i = 1; i <= n; i++) {
            if (all_shus.isEmpty()) break;
            QString name = all_shus.at((qrand() % all_shus.length()));
            shus << name;
            all_shus.removeOne(name);
        }
        if (shus.isEmpty()) return false;

        for (int i = 1; i <= 2; i++) {
            if (shus.isEmpty() || player->isDead()) break;

            QString shu_general = room->askForGeneral(player, shus);
            const General *g = Sanguosha->getGeneral(shu_general);
            if (!g) {
                shus.removeOne(shu_general);
                continue;
            }
            QList<const Skill *> sks = g->getVisibleSkillList();
            if (sks.isEmpty()) {
                shus.removeOne(shu_general);
                continue;
            }
            QStringList sk_names;
            foreach (const Skill *sk, sks) {
                if (sk_names.contains(sk->objectName()) || player->hasSkill(sk, true)) continue;
                if (sk->isLimitedSkill() || sk->isLordSkill() || sk->getFrequency() == Skill::Wake) continue;
                sk_names << sk->objectName();
            }
            if (sk_names.isEmpty()) {
                shus.removeOne(shu_general);
                continue;
            }
            QString sk = room->askForChoice(player, objectName(), sk_names.join("+"));
            sk_names.removeOne(sk);
            if (sk_names.isEmpty())
                shus.removeOne(shu_general);

            room->acquireSkill(player, sk);
            if (i == 1) {
                if (!player->askForSkillInvoke("tenyearfuhan", QString("continue"), false))
                    break;
            }
        }

        if (!player->isLowestHpPlayer()) return false;
        room->recover(player, RecoverStruct("tenyearfuhan", player));
        return false;
    }
};

class Wuniang : public TriggerSkill
{
public:
    Wuniang() : TriggerSkill("wuniang")
    {
        events << CardUsed << CardResponded;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        const Card *card;
        if (triggerEvent == CardUsed) card = data.value<CardUseStruct>().card;
        else card = data.value<CardResponseStruct>().m_card;
        if (!card || !card->isKindOf("Slash")) return false;
        QList<ServerPlayer *> players;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (!p->isNude())
                players << p;
        }
        if (players.isEmpty()) return false;
        ServerPlayer *target = room->askForPlayerChosen(player, players, objectName(), "@wuniang-invoke", true, true);
        if (!target) return false;
        room->broadcastSkillInvoke(objectName());
        if (target->isNude()) return false;
        int id = room->askForCardChosen(player, target, "he", objectName());
        room->obtainCard(player, id, false);
        if (target->isAlive()) target->drawCards(1, objectName());
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->getGeneralName().contains("guansuo") || p->getGeneral2Name().contains("guansuo"))
                p->drawCards(1, objectName());
        }
        return false;
    }
};

class Xushen : public TriggerSkill
{
public:
    Xushen() : TriggerSkill("xushen")
    {
        events << QuitDying;
        frequency = Limited;
        limit_mark = "@xushenMark";
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (player->getMark("@xushenMark") <= 0) return false;
        ServerPlayer *saver = player->getSaver();
        if (!saver || !saver->isMale() || saver == player) return false;
        bool guansuo = false;
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->getGeneralName().contains("guansuo") || p->getGeneral2Name().contains("guansuo")) {
                guansuo = true;
                break;
            }
        }
        if (guansuo) return false;
        if (!saver->askForSkillInvoke(objectName(), player, false)) return false;
        LogMessage log;
        log.type = "#InvokeOthersSkill";
        log.from = saver;
        log.to << player;
        log.arg = "xushen";
        room->sendLog(log);
        room->notifySkillInvoked(player, objectName());
        room->broadcastSkillInvoke(objectName());
        room->doSuperLightbox(player, "xushen");
        room->removePlayerMark(player, "@xushenMark");
        room->changeHero(saver, "guansuo", false, false);
        room->recover(player, RecoverStruct("xushen", player));
        if (!player->hasSkill("zhennan", true))
            room->handleAcquireDetachSkills(player, "zhennan");
        return false;
    }
};

class Zhennan : public TriggerSkill
{
public:
    Zhennan() : TriggerSkill("zhennan")
    {
        events << TargetConfirmed;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        const Card *card = data.value<CardUseStruct>().card;
        if (!card->isKindOf("SavageAssault")) return false;
        ServerPlayer *target = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@zhennan-invoke", true, true);
        if (!target) return false;
        room->broadcastSkillInvoke(objectName());
        int n = qrand() % 3 + 1;
        room->damage(DamageStruct(objectName(), player, target, n));
        return false;
    }
};

class Shuyong : public TriggerSkill
{
public:
    Shuyong() : TriggerSkill("shuyong")
    {
        events << CardUsed << CardResponded;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        const Card *card;
        if (triggerEvent == CardUsed)
            card = data.value<CardUseStruct>().card;
        else
            card = data.value<CardResponseStruct>().m_card;
        if (!card || !card->isKindOf("Slash")) return false;
        QList<ServerPlayer *> players;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (!p->isAllNude())
                players << p;
        }
        if (players.isEmpty()) return false;
        ServerPlayer *target = room->askForPlayerChosen(player, players, objectName(), "@shuyong-invoke", true, true);
        if (!target) return false;
        room->broadcastSkillInvoke(objectName());
        if (target->isAllNude()) return false;
        int id = room->askForCardChosen(player, target, "hej", objectName());
        room->obtainCard(player, id, false);
        if (target->isAlive())
            target->drawCards(1, objectName());
        return false;
    }
};

MobileXushenCard::MobileXushenCard()
{
    target_fixed = true;
}

void MobileXushenCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    room->doSuperLightbox(source, "mobilexushen");
    room->removePlayerMark(source, "@mobilexushenMark");
    int male = 0;
    foreach (ServerPlayer *p, room->getAlivePlayers()) {
        if (!p->isMale()) continue;
        male++;
    }
    if (male <= 0) return;
    room->loseHp(HpLostStruct(source, male, "mobilexushen", source));
}

class MobileXushenVS : public ZeroCardViewAsSkill
{
public:
    MobileXushenVS() : ZeroCardViewAsSkill("mobilexushen")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        if (player->getMark("@mobilexushenMark") <= 0) return false;
        QList<const Player *> as = player->getAliveSiblings();
        as << player;
        foreach (const Player *p, as) {
            if (p->isMale())
                return true;
        }
        return false;
    }

    const Card *viewAs() const
    {
        return new MobileXushenCard;
    }
};

class MobileXushen : public TriggerSkill
{
public:
    MobileXushen() : TriggerSkill("mobilexushen")
    {
        events << QuitDying;
        frequency = Limited;
        limit_mark = "@mobilexushenMark";
        view_as_skill = new MobileXushenVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DyingStruct dying = data.value<DyingStruct>();
        if (!dying.hplost || dying.hplost->reason != objectName() || dying.hplost->from != player) return false;
        ServerPlayer *saver = player->getSaver();
        if (!saver) return false;
        if (!player->askForSkillInvoke(objectName(), QString("mobilexushen:%1").arg(saver->objectName()))) return false;
        QStringList skills;
        skills << "wusheng" << "dangxian";
        room->handleAcquireDetachSkills(saver, skills);
        return false;
    }
};

class MoboleZhennan : public TriggerSkill
{
public:
    MoboleZhennan() : TriggerSkill("mobolezhennan")
    {
        events << TargetSpecified;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.card->isKindOf("SkillCard")) return false;
        if (use.to.length() <= 1) return false;
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (player->isDead()) return false;
            if (use.to.length() <= player->getHp()) return false;
            if (p->isDead() || !p->hasSkill(this) || !use.to.contains(p)) continue;
            if (!p->canDiscard(p, "he")) continue;
            if (!room->askForCard(p, "..", "@mobolezhennan-discard:" + player->objectName(), data, objectName())) continue;
            room->broadcastSkillInvoke(objectName());
            room->damage(DamageStruct(objectName(), p, player));
        }
        return false;
    }
};

class TenyearXushen : public TriggerSkill
{
public:
    TenyearXushen() : TriggerSkill("tenyearxushen")
    {
        events << QuitDying;
        frequency = Limited;
        limit_mark = "@tenyearxushenMark";
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (player->getMark("@tenyearxushenMark") <= 0) return false;
        ServerPlayer *saver = player->getSaver();
        if (!saver || saver == player) return false;
        bool guansuo = false;
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->getGeneralName().contains("guansuo") || p->getGeneral2Name().contains("guansuo")) {
                guansuo = true;
                break;
            }
        }
        if (guansuo) return false;

        if (!player->askForSkillInvoke(objectName(), QVariant::fromValue(saver))) return false;
        room->broadcastSkillInvoke(objectName());
        room->doSuperLightbox(player, "tenyearxushen");
        room->removePlayerMark(player, "@tenyearxushenMark");
        if (saver->askForSkillInvoke("tenyearxushenChange", "guansuo"))
            room->changeHero(saver, "tenyear_guansuo", false, false);
        saver->drawCards(3, objectName());
        room->recover(player, RecoverStruct("tenyearxushen", player));
        if (!player->hasSkill("tenyearzhennan", true))
            room->handleAcquireDetachSkills(player, "tenyearzhennan");
        return false;
    }
};

class TenyearZhennan : public TriggerSkill
{
public:
    TenyearZhennan() : TriggerSkill("tenyearzhennan")
    {
        events << TargetConfirmed;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("TrickCard") || !use.to.contains(player)) return false;
        if (use.to.length() <= 1) return false;
        ServerPlayer *target = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@tenyearzhennan-invoke", true, true);
        if (!target) return false;
        room->broadcastSkillInvoke(objectName());
        room->damage(DamageStruct(objectName(), player, target));
        return false;
    }
};

class SecondWuniang : public TriggerSkill
{
public:
    SecondWuniang() : TriggerSkill("secondwuniang")
    {
        events << CardUsed << CardResponded;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        const Card *card;
        if (triggerEvent == CardUsed) card = data.value<CardUseStruct>().card;
        else card = data.value<CardResponseStruct>().m_card;
        if (!card || !card->isKindOf("Slash")) return false;
        QList<ServerPlayer *> players;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (!p->isNude())
                players << p;
        }
        if (players.isEmpty()) return false;
        ServerPlayer *target = room->askForPlayerChosen(player, players, objectName(), "@wuniang-invoke", true, true);
        if (!target) return false;
        room->broadcastSkillInvoke(objectName());
        if (target->isNude()) return false;
        int id = room->askForCardChosen(player, target, "he", objectName());
        room->obtainCard(player, id, false);
        if (target->isAlive()) target->drawCards(1, objectName());
        if (!player->tag["secondxushen_used"].toBool()) return false;
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->getGeneralName().contains("guansuo") || p->getGeneral2Name().contains("guansuo"))
                p->drawCards(1, objectName());
        }
        return false;
    }
};

class SecondXushen : public TriggerSkill
{
public:
    SecondXushen() : TriggerSkill("secondxushen")
    {
        events << Dying;
        frequency = Limited;
        limit_mark = "@secondxushenMark";
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DyingStruct dying = data.value<DyingStruct>();
        if (player != dying.who || player->getMark("@secondxushenMark") <= 0) return false;
        if (!player->askForSkillInvoke(this)) return false;
        player->tag["secondxushen_used"] = true;
        room->broadcastSkillInvoke(objectName());
        room->doSuperLightbox(player, "secondxushen");
        room->removePlayerMark(player, "@secondxushenMark");
        room->recover(player, RecoverStruct("secondxushen", player));
        if (player->isDead()) return false;
        room->acquireSkill(player, "secondzhennan");
        if (player->isDead()) return false;
        bool guansuo = false;
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->getGeneralName().contains("guansuo") || p->getGeneral2Name().contains("guansuo")) {
                guansuo = true;
                break;
            }
        }
        if (guansuo) return false;
        ServerPlayer *target = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@secondxushen-invoke", true);
        if (!target) return false;
        room->doAnimate(1, player->objectName(), target->objectName());
        if (target->askForSkillInvoke("tenyearxushenChange", "guansuo"))
            room->changeHero(target, "tenyear_guansuo", false, false);
        target->drawCards(3, objectName());
        return false;
    }
};

class SecondZhennan : public TriggerSkill
{
public:
    SecondZhennan() : TriggerSkill("secondzhennan")
    {
        events << TargetSpecified;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isNDTrick()) return false;
        if (use.to.length() <= 1) return false;
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->isDead() || !p->hasSkill(this)) continue;
            ServerPlayer *target = room->askForPlayerChosen(p, room->getOtherPlayers(p), objectName(), "@tenyearzhennan-invoke", true, true);
            if (!target) return false;
            room->broadcastSkillInvoke(objectName());
            room->damage(DamageStruct(objectName(), p, target));
        }
        return false;
    }
};

class OLWuniang : public TriggerSkill
{
public:
    OLWuniang() : TriggerSkill("olwuniang")
    {
        events << CardFinished;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->getMark("olwuniang-Clear") > 0 || !player->hasFlag("CurrentPlayer")) return false;
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("Slash") || use.to.length() != 1) return false;
        ServerPlayer *to = use.to.first();
        if (to->isDead() || !to->canSlash(player, false) || !player->askForSkillInvoke(this, to)) return false;
        room->addPlayerMark(player, "olwuniang-Clear");
        room->broadcastSkillInvoke(objectName());
        room->askForUseSlashTo(to, player, "@olwuniang-slash:" + player->objectName(), false);
        if (player->isDead()) return false;
        player->drawCards(1, objectName());
        room->addSlashCishu(player, 1);
        return false;
    }
};

class OLXushen : public TriggerSkill
{
public:
    OLXushen() : TriggerSkill("olxushen")
    {
        events << Dying;
        frequency = Limited;
        limit_mark = "@olxushenMark";
        waked_skills = "olzhennan";
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DyingStruct dying = data.value<DyingStruct>();
        if (player != dying.who || player->getMark("@olxushenMark") <= 0) return false;
        if (!player->askForSkillInvoke(this)) return false;
        room->broadcastSkillInvoke(objectName());
        room->doSuperLightbox(player, "olxushen");
        room->removePlayerMark(player, "@olxushenMark");
        room->recover(player, RecoverStruct(player, NULL, qMin(1 - player->getHp(), player->getMaxHp() - player->getHp()), "olxushen"));
        if (player->isDead()) return false;
        room->acquireSkill(player, "olzhennan");
        if (player->isDead()) return false;
        bool guansuo = false;
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->getGeneralName().contains("guansuo") || p->getGeneral2Name().contains("guansuo")) {
                guansuo = true;
                break;
            }
        }
        if (guansuo) return false;
        QList<ServerPlayer *> males;
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            if (p->isMale())
                males << p;
        }
        if (males.isEmpty()) return false;
        ServerPlayer *target = room->askForPlayerChosen(player, males, objectName(), "@olxushen-invoke", true);
        if (!target) return false;
        room->doAnimate(1, player->objectName(), target->objectName());
        if (target->askForSkillInvoke("tenyearxushenChange", "guansuo"))
            room->changeHero(target, "ol_guansuo", false, false);
        return false;
    }
};

OLZhennanCard::OLZhennanCard()
{
    will_throw = false;
    mute = true;
    handling_method = Card::MethodUse;
}

bool OLZhennanCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    SavageAssault *sa = new SavageAssault(Card::SuitToBeDecided, -1);
    sa->addSubcards(subcards);
    sa->setSkillName("olzhennan");
    sa->deleteLater();

    if (subcardsLength() >= Self->getAliveSiblings().length())
        return !Self->isLocked(sa, true);

    return !Self->isLocked(sa) && targets.length() < subcardsLength() && sa->targetFilter(targets, to_select, Self);
}

bool OLZhennanCard::targetsFeasible(const QList<const Player *> &targets, const Player *Self) const
{
    if (subcardsLength() >= Self->getAliveSiblings().length())
        return true;
    return !targets.isEmpty();
}

void OLZhennanCard::onUse(Room *room, CardUseStruct &card_use) const
{
    room->addPlayerMark(card_use.from, "olzhennan-PlayClear");

    SavageAssault *sa = new SavageAssault(Card::SuitToBeDecided, -1);
    sa->addSubcards(subcards);
    sa->setSkillName("olzhennan");
    sa->deleteLater();

    if (card_use.from->isLocked(sa)) return;

    foreach (ServerPlayer *p, card_use.to)
        room->addPlayerMark(p, "olzhennan_target-PlayClear");
    room->useCard(CardUseStruct(sa, card_use.from, card_use.to), true);
}

class OLZhennanVS : public ViewAsSkill
{
public:
    OLZhennanVS() : ViewAsSkill("olzhennan")
    {
        response_or_use = true;
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        if (to_select->isEquipped() || selected.length() >= Self->getAliveSiblings().length()) return false;
        SavageAssault *sa = new SavageAssault(Card::SuitToBeDecided, -1);
        sa->addSubcards(selected);
        sa->addSubcard(to_select);
        sa->setSkillName("olzhennan");
        sa->deleteLater();
        return !Self->isLocked(sa);
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (cards.isEmpty() || cards.length() > Self->getAliveSiblings().length()) return NULL;
        OLZhennanCard *zhennan = new OLZhennanCard;
        zhennan->addSubcards(cards);
        return zhennan;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getMark("olzhennan-PlayClear") <= 0;
    }
};

class OLZhennan : public TriggerSkill
{
public:
    OLZhennan() : TriggerSkill("olzhennan")
    {
        events << PreCardUsed;
        view_as_skill = new OLZhennanVS;
    }

    int getPriority(TriggerEvent) const
    {
        return 7;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("SavageAssault") || use.card->getSkillName() != objectName()) return false;
        QList<ServerPlayer *> targets;
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            if (p->getMark("olzhennan_target-PlayClear") > 0) {
                room->setPlayerMark(p, "olzhennan_target-PlayClear", 0);
                targets << p;
            }
        }
        if (targets.isEmpty()) return false;
        room->sortByActionOrder(targets);
        use.to = targets;
        data = QVariant::fromValue(use);
        return false;
    }
};

class OLZhennanWuxiao : public TriggerSkill
{
public:
    OLZhennanWuxiao() : TriggerSkill("#olzhennan-wuxiao")
    {
        events << CardEffected;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        CardEffectStruct effect = data.value<CardEffectStruct>();
        if (effect.to->hasSkill("olzhennan") && effect.card->isKindOf("SavageAssault")) {
            LogMessage log;
            log.type = "#OLZhennanWuxiao";
            log.from = effect.to;
            log.arg = effect.card->objectName();
            log.arg2 = "olzhennan";
            room->sendLog(log);
            room->notifySkillInvoked(effect.to, "olzhennan");
            room->broadcastSkillInvoke("olzhennan");
            return true;
        }
        return false;
    }
};

class Lingren : public TriggerSkill
{
public:
    Lingren() : TriggerSkill("lingren")
    {
        events << TargetSpecified;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->getMark("lingren-PlayClear") > 0 || player->getPhase() != Player::Play) return false;
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.card->isKindOf("Slash") || (use.card->isKindOf("TrickCard") && use.card->isDamageCard())) {
            QList<ServerPlayer *> targets = use.to;
            if (targets.contains(player))
                targets.removeOne(player);
            if (targets.isEmpty()) return false;
            ServerPlayer *target = room->askForPlayerChosen(player, targets, objectName(), "@lingren-invoke", true, true);
            if (!target) return false;
            room->broadcastSkillInvoke(objectName());
            room->addPlayerMark(player, "lingren-PlayClear");
            bool hasbasiccard = false;
            bool hastrickcard = false;
            bool hasequipcard = false;
            foreach (const Card *c, target->getCards("h")) {
                if (c->isKindOf("BasicCard"))
                    hasbasiccard = true;
                else if (c->isKindOf("TrickCard"))
                    hastrickcard = true;
                else if (c->isKindOf("EquipCard"))
                    hasequipcard = true;
                if (hasbasiccard && hastrickcard && hasequipcard)
                    break;
            }
            LogMessage log;
            log.type = "#LingrenGuess";
            log.from = player;
            log.to << target;

            QString choiceo = room->askForChoice(player, "lingren", "hasbasic+hasnobasic", QVariant::fromValue(target));
            log.arg = "lingren:" + choiceo;
            room->sendLog(log);

            QString choicet = room->askForChoice(player, "lingren", "hastrick+hasnotrick", QVariant::fromValue(target));
            log.arg = "lingren:" + choicet;
            room->sendLog(log);

            QString choiceth = room->askForChoice(player, "lingren", "hasequip+hasnoequip", QVariant::fromValue(target));
            log.arg = "lingren:" + choiceth;
            room->sendLog(log);

            int n = 0;
            if ((choiceo == "hasbasic" && hasbasiccard) || (choiceo == "hasnobasic" && !hasbasiccard))
                n++;
            if ((choicet == "hastrick" && hastrickcard) || (choicet == "hasnotrick" && !hastrickcard))
                n++;
            if ((choiceth == "hasequip" && hasequipcard) || (choiceth == "hasnoequip" && !hasequipcard))
                n++;

            log.type = "#LingrenGuessResult";
            log.arg= QString::number(n);
            room->sendLog(log);

            if (n == 0) return false;
            if (n == 3) {
                room->setPlayerFlag(target, "lingren_damage_to");
                room->setCardFlag(use.card, "lingren_damage_card");
                player->drawCards(2, objectName());
                room->acquireNextTurnSkills(player, objectName(), "jianxiong|xingshang");
            } else if (n == 2) {
                room->setPlayerFlag(target, "lingren_damage_to");
                room->setCardFlag(use.card, "lingren_damage_card");
                player->drawCards(2, objectName());
            } else {
                room->setPlayerFlag(target, "lingren_damage_to");
                room->setCardFlag(use.card, "lingren_damage_card");
            }
        }
        return false;
    }
};

class LingrenEffect : public TriggerSkill
{
public:
    LingrenEffect() : TriggerSkill("#lingreneffect")
    {
        events << DamageCaused;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (damage.to->isAlive() && damage.to->hasFlag("lingren_damage_to") && damage.card->hasFlag("lingren_damage_card")) {
            room->setPlayerFlag(damage.to, "-lingren_damage_to");
            room->setCardFlag(damage.card, "-lingren_damage_card");
            LogMessage log;
            log.type = "#LingrenDamage";
            log.from = damage.from;
            log.to << damage.to;
            log.arg = "lingren";
            log.arg2 = QString::number(++damage.damage);
            room->sendLog(log);
            data = QVariant::fromValue(damage);
        }
        return false;
    }
};

class Fujian : public PhaseChangeSkill
{
public:
    Fujian() : PhaseChangeSkill("fujian")
    {
        frequency = Compulsory;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Finish) return false;
        int n = player->getHandcardNum();
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            if (p->getHandcardNum() < n)
                n = p->getHandcardNum();
        }
        if (n < 0) n = 0;
        ServerPlayer *target = room->getOtherPlayers(player).at(qrand() % room->getOtherPlayers(player).length());
        room->notifySkillInvoked(player, objectName());
        room->broadcastSkillInvoke(objectName());
        room->doAnimate(QSanProtocol::S_ANIMATE_INDICATE, player->objectName(), target->objectName());;
        LogMessage log;
        log.type = "#FujianWatch";
        log.from = player;
        log.to << target;
        log.arg = "fujian";
        log.arg2 = QString::number(n);
        if (n == 0)
            room->sendLog(log);
        else {
            QList<int> handcards;
            QList<int> list;
            foreach (int id, target->handCards()) {
                handcards << id;
            }
            for (int i = 1; i <= n; i++) {
                if (handcards.isEmpty()) break;
                int id = handcards.at(qrand() % handcards.length());
                handcards.removeOne(id);
                list << id;
            }
            if (list.isEmpty())
                room->sendLog(log);
            else {
                QStringList slist;
                foreach (int id, list) {
                    slist << Sanguosha->getCard(id)->toString();
                }
                foreach(ServerPlayer *p, room->getAllPlayers(true)) {
                    if (p == player) continue;
                    room->sendLog(log, p);
                }
                log.type = "$FujianWatch";
                log.card_str = slist.join("+");
                room->sendLog(log, player);
                room->fillAG(list, player);
                room->askForAG(player, list, true, objectName());
                room->clearAG(player);
            }
        }
        return false;
    }
};

ShanjiaCard::ShanjiaCard(QString shanjia) : shanjia(shanjia)
{
    mute = true;
}

bool ShanjiaCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    Slash *slash = new Slash(Card::NoSuit, 0);
    //slash->setSkillName("_" + getSkillName());
    slash->setSkillName("_" + shanjia);
    slash->deleteLater();
    return slash->targetFilter(targets, to_select, Self);
}

void ShanjiaCard::onUse(Room *room, CardUseStruct &card_use) const
{
    Slash *slash = new Slash(Card::NoSuit, 0);
    //slash->setSkillName("_" + getSkillName());
    slash->setSkillName("_" + shanjia);
    slash->deleteLater();

    room->useCard(CardUseStruct(slash, card_use.from, card_use.to), false);
}

OLShanjiaCard::OLShanjiaCard() : ShanjiaCard("olshanjia")
{
    mute = true;
}

class ShanjiaViewAsSkill : public ZeroCardViewAsSkill
{
public:
    ShanjiaViewAsSkill(const QString &shanjia) : ZeroCardViewAsSkill(shanjia), shanjia(shanjia)
    {
        response_pattern = "@@" + shanjia;
    }

    bool isEnabledAtPlay(const Player *) const
    {
        return false;
    }

    const Card *viewAs() const
    {
        //Slash *slash = new Slash(Card::NoSuit, 0);
        //slash->setSkillName("_shanjia");
        if (shanjia == "shanjia")
            return new ShanjiaCard;
        else if (shanjia == "olshanjia")
            return new OLShanjiaCard;
        return NULL;
    }

private:
    QString shanjia;
};

class Shanjia : public PhaseChangeSkill
{
public:
    Shanjia(const QString &shanjia) : PhaseChangeSkill(shanjia), shanjia(shanjia)
    {
        view_as_skill = new ShanjiaViewAsSkill(shanjia);
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Play) return false;
        if (!player->askForSkillInvoke(objectName())) return false;
        room->broadcastSkillInvoke(objectName());
        player->drawCards(3, objectName());

        int n = 3 - player->getMark("&" + shanjia) - player->getMark(shanjia + "Mark");
        bool flag = true;
        if (n > 0) {
            const Card *card = room->askForDiscard(player, objectName(), n, n , false, true, shanjia + "-discard:" + QString::number(n));
            foreach(int id, card->getSubcards()) {
                const Card *c = Sanguosha->getCard(id);
                if (c->isKindOf("BasicCard") || c->isKindOf("TrickCard")) {
                    flag = false;
                    break;
                }
            }
            delete card;
        }

        if (flag) {
            Slash *slash = new Slash(Card::NoSuit, 0);
            slash->setSkillName("_" + shanjia);
		    		slash->deleteLater();

            bool distance_limit = shanjia == "shanjia" ? true : false;

            bool canslash = false;
            foreach(ServerPlayer *p, room->getAlivePlayers()) {
                if (player->canSlash(p, slash, distance_limit)) {
                    canslash = true;
                    break;
                }
            }
            if (canslash == false) return false;
            room->askForUseCard(player, "@@" + shanjia, "@" + shanjia);
        }
        return false;
    }

private:
    QString shanjia;
};

class ShanjiaRecord : public TriggerSkill
{
public:
    ShanjiaRecord() : TriggerSkill("#shanjia-record")
    {
        events << CardsMoveOneTime;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (!move.from || move.from->isDead() || move.from != player) return false;
        int n = 0, m = 0;
        for (int i = 0; i < move.card_ids.length(); i++) {
            if (move.from_places[i] == Player::PlaceEquip)
                n++;
            if (Sanguosha->getCard(move.card_ids.at(i))->isKindOf("EquipCard") && move.reason.m_reason != CardMoveReason::S_REASON_USE &&
                    (move.from_places[i] == Player::PlaceEquip || move.from_places[i] == Player::PlaceHand))
                m++;
        }
        n = qMin(n, 3 - player->getMark("&shanjia") - player->getMark("shanjiaMark"));
        m = qMin(m, 3 - player->getMark("&olshanjia") - player->getMark("olshanjiaMark"));
        if (n > 0) {
            if (player->hasSkill("shanjia", true))
                room->addPlayerMark(player, "&shanjia", n);
            else
                room->addPlayerMark(player, "shanjiaMark", n);
        }
        if (m > 0) {
            if (player->hasSkill("olshanjia", true))
                room->addPlayerMark(player, "&olshanjia", m);
            else
                room->addPlayerMark(player, "olshanjiaMark", m);
        }
        return false;
    }
};

class Xianfu : public TriggerSkill
{
public:
    Xianfu() : TriggerSkill("xianfu")
    {
        events << Damaged << HpRecover;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == Damaged) {
            int d = data.value<DamageStruct>().damage;
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                int mark = player->getMark("&xianfu+#" + p->objectName());
                if (p->isDead() || mark <= 0) continue;
                if (player->getMark("xianfu_hide_" + p->objectName()) > 0) {
                    room->setPlayerMark(player, "xianfu_hide_" + p->objectName(), 0);
                    room->setPlayerMark(player, "&xianfu+#" + p->objectName(), 0);
                    room->setPlayerMark(player, "&xianfu+#" + p->objectName(), mark);
                }
                for (int i = 0; i < mark; i++) {
                    if (p->isDead()) break;
                    room->sendCompulsoryTriggerLog(p, objectName(), true, true, qrand() % 2 + 3);
                    room->damage(DamageStruct(objectName(), NULL, p, d));
                }
            }
        } else {
            int rec = data.value<RecoverStruct>().recover;
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                int mark = player->getMark("&xianfu+#" + p->objectName());
                if (p->isDead() || mark <= 0) continue;
                if (player->getMark("xianfu_hide_" + p->objectName()) > 0 && p->getLostHp() > 0) {
                    room->setPlayerMark(player, "xianfu_hide_" + p->objectName(), 0);
                    room->setPlayerMark(player, "&xianfu+#" + p->objectName(), 0);
                    room->setPlayerMark(player, "&xianfu+#" + p->objectName(), mark);
                }
                for (int i = 0; i < mark; i++) {
                    if (p->isDead()) break;
                    if (p->getLostHp() > 0)
                        room->sendCompulsoryTriggerLog(p, objectName(), true, true, qrand() % 2 + 5);
                    room->recover(p, RecoverStruct(p, NULL, qMin(rec, p->getMaxHp() - p->getHp()), "xianfu"));
                }
            }
        }
        return false;
    }
};

class XianfuTarget : public GameStartSkill
{
public:
    XianfuTarget() : GameStartSkill("#xianfu-target")
    {
        frequency = Compulsory;
    }

    void onGameStart(ServerPlayer *player) const
    {
        if (!player->hasSkill("xianfu")) return;
        Room *room = player->getRoom();
        ServerPlayer *target = room->askForPlayerChosen(player, room->getOtherPlayers(player), "xianfu", "@xianfu-choose", false);

        room->notifySkillInvoked(player, "xianfu");
        player->peiyin("xianfu", qrand() % 2 + 1);

        LogMessage log;
        log.from = player;
        log.to << target;
        log.arg = "xianfu";
        log.type = "#ChoosePlayerWithSkill";
        room->sendLog(log, player);

        log.type = "#InvokeSkill";
        room->sendLog(log, room->getOtherPlayers(player, true));

        room->doAnimate(1, player->objectName(), target->objectName(), QList<ServerPlayer *>() << player);

        room->addPlayerMark(target, "&xianfu+#" + player->objectName(), 1, QList<ServerPlayer *>() << player);
        room->setPlayerMark(target, "xianfu_hide_" + player->objectName(), 1);
    }
};

class Chouce : public MasochismSkill
{
public:
    Chouce() : MasochismSkill("chouce")
    {
    }

    void onDamaged(ServerPlayer *player, const DamageStruct &damage) const
    {
        Room *room = player->getRoom();
        for (int i = 0; i < damage.damage; i++) {
            if (player->isAlive() && room->askForSkillInvoke(player, objectName())) {
                player->peiyin(this);

                JudgeStruct judge;
                judge.pattern = ".";
                judge.play_animation = false;
                judge.reason = objectName();
                judge.who = player;
                room->judge(judge);

                Card::Color color = (Card::Color)(judge.pattern.toInt());

                if (color == Card::Black) {
                    QList<ServerPlayer *> targets;
                    foreach (ServerPlayer *p, room->getAlivePlayers()) {
                        if (player->canDiscard(p, "hej"))
                            targets << p;
                    }
                    if (targets.isEmpty()) continue;
                    ServerPlayer *target = room->askForPlayerChosen(player, targets, "chouce", "@chouce-discard");
                    room->doAnimate(1, player->objectName(), target->objectName());
                    int card_id = room->askForCardChosen(player, target, "hej", objectName(), false, Card::MethodDiscard);
                    room->throwCard(card_id, room->getCardPlace(card_id) == Player::PlaceDelayedTrick ? NULL : target, player);
                } else if (color == Card::Red) {
                    ServerPlayer *target = room->askForPlayerChosen(player, room->getAlivePlayers(), "chouce_draw", "@chouce-draw");
                    room->doAnimate(1, player->objectName(), target->objectName());
                    int n = 1;
                    if (target->getMark("&xianfu+#" + player->objectName()) > 0) {
                        n = 2;
                        int mark = target->getMark("xianfu_hide_" + player->objectName());
                        if (mark > 0) {
                            room->setPlayerMark(target, "xianfu_hide_" + player->objectName(), 0);
                            room->setPlayerMark(target, "&xianfu+#" + player->objectName(), 0);
                            room->setPlayerMark(target, "&xianfu+#" + player->objectName(), mark);
                        }
                    }
                    target->drawCards(n, objectName());
                }
            } else
                break;
        }
    }
};

class ChouceJudge : public TriggerSkill
{
public:
    ChouceJudge() : TriggerSkill("#chouce-judge")
    {
        events << FinishJudge;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent, Room *, ServerPlayer *, QVariant &data) const
    {
        JudgeStruct *judge = data.value<JudgeStruct *>();
        if (judge->reason != "chouce") return false;
        judge->pattern = QString::number(int(judge->card->getColor()));
        return false;
    }
};

class Qianya : public TriggerSkill
{
public:
    Qianya() : TriggerSkill("qianya")
    {
        events << TargetConfirmed;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.to.contains(player)) return false;
        if (use.card->isKindOf("TrickCard")) {
            if (player->isKongcheng()) return false;
            QList<int> handcards = player->handCards();
            room->askForYiji(player, handcards, objectName(), false, false, true, -1, QList<ServerPlayer *>(),
                             CardMoveReason(), "qianya-give", true);
        }
        return false;
    }
};

class Shuomeng : public TriggerSkill
{
public:
    Shuomeng() : TriggerSkill("shuomeng")
    {
        events << EventPhaseEnd;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (player->getPhase() != Player::Play) return false;
        QList<ServerPlayer *> targets;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (player->canPindian(p))
                targets << p;
        }
        if (targets.isEmpty()) return false;
        ServerPlayer *target = room->askForPlayerChosen(player, targets, objectName(), "@shuomeng-invoke", true, true);
        if (!target) return false;
        room->broadcastSkillInvoke(objectName());
        bool success = player->pindian(target, objectName());
        if (success) {
            ExNihilo *ex_nihilo = new ExNihilo(Card::NoSuit, 0);
            ex_nihilo->setSkillName("_shuomeng");
            if (!player->isLocked(ex_nihilo) && !player->isProhibited(player, ex_nihilo))
                room->useCard(CardUseStruct(ex_nihilo, player, player));
        } else {
            Dismantlement *dismantlement = new Dismantlement(Card::NoSuit, 0);
            dismantlement->setSkillName("_shuomeng");
            if (!target->isLocked(dismantlement) && !target->isProhibited(player, dismantlement) &&
                    dismantlement->targetFilter(QList<const Player *>(), player, target))
                room->useCard(CardUseStruct(dismantlement, target, player));
        }
        return false;
    }
};

class Tuifeng : public TriggerSkill
{
public:
    Tuifeng() : TriggerSkill("tuifeng")
    {
        events << Damaged << EventPhaseStart;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == Damaged) {
            DamageStruct damage = data.value<DamageStruct>();
            for (int i = 1; i <= damage.damage; i++) {
                if (player->isDead() || player->isNude()) break;
                const Card *card = room->askForCard(player, "..", "tuifeng-put", data, Card::MethodNone);
                if (!card) break;
                LogMessage log;
                log.type = "#InvokeSkill";
                log.from = player;
                log.arg = objectName();
                room->sendLog(log);
                room->notifySkillInvoked(player, objectName());
                room->broadcastSkillInvoke(objectName());
                player->addToPile("tfeng", card);
            }
        } else {
            if (player->getPhase() != Player::Start) return false;
            int n = player->getPile("tfeng").length();
            if (n <= 0) return false;
            room->sendCompulsoryTriggerLog(player, objectName(), true, true);
            player->clearOnePrivatePile("tfeng");
            player->drawCards(2 * n, objectName());
            room->addSlashCishu(player, n);
        }
        return false;
    }
};

class Andong : public TriggerSkill
{
public:
    Andong() : TriggerSkill("andong")
    {
        events << DamageInflicted << EventPhaseProceeding;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == DamageInflicted) {
            if (!player->hasSkill(this)) return false;
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.from || damage.from->isDead() || damage.from == player) return false;
            if (!player->askForSkillInvoke(this, QVariant::fromValue(damage.from))) return false;
            room->broadcastSkillInvoke(objectName());
            QStringList choices;
            choices << "prevent" << "get";
            QString choice = room->askForChoice(damage.from, objectName(), choices.join("+"), data);
            LogMessage log;
            log.type = "#FumianFirstChoice";
            log.from = damage.from;
            log.arg = "andong:" + choice;
            room->sendLog(log);
            if (choice == "prevent") {
                room->addPlayerMark(damage.from, "andong_heart-Clear");
                return true;
            } else {
                room->doGongxin(player, damage.from, QList<int>(), objectName());
                QList<int> hearts;
                foreach (int id, damage.from->handCards()) {
                    if (Sanguosha->getCard(id)->getSuit() == Card::Heart) {
                        hearts << id;
                    }
                }
                if (hearts.isEmpty()) return false;
                DummyCard get(hearts);
                CardMoveReason reason(CardMoveReason::S_REASON_EXTRACTION, player->objectName());
                room->obtainCard(player, &get, reason, false);
            }
        } else {
            if (player->getPhase() != Player::Discard) return false;
            if (player->getMark("andong_heart-Clear") <= 0) return false;
            QList<int> hearts;
            foreach (int id, player->handCards()) {
                if (Sanguosha->getCard(id)->getSuit() == Card::Heart)
                    hearts << id;
            }
            room->ignoreCards(player, hearts);
        }
        return false;
    }
};

YingshiCard::YingshiCard()
{
    target_fixed = true;
    will_throw = false;
}

void YingshiCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    room->setPlayerProperty(source, "yingshi_name", QString());
    LogMessage log;
    log.type = "$KuangbiGet";
    log.from = source;
    log.arg = "yschou";
    log.card_str = Sanguosha->getCard(getSubcards().first())->toString();
    room->sendLog(log);
    room->obtainCard(source, this, true);
}

class YingshiVS : public OneCardViewAsSkill
{
public:
    YingshiVS() : OneCardViewAsSkill("yingshi")
    {
        expand_pile = "%yschou";
        response_pattern = "@@yingshi";
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        if (selected.length() >= 2)
            return false;
        QString name = Self->property("yingshi_name").toString();
        QList<const Player *> as = Self->getAliveSiblings();
        as << Self;
        foreach (const Player *p, as) {
            if (!p->getPile("yschou").isEmpty() && p->objectName() == name) {
                return p->getPile("yschou").contains(to_select->getId());
            }
        }
        return false;
    }

    const Card *viewAs(const Card *originalCard) const
    {
        YingshiCard *card = new YingshiCard;
        card->addSubcard(originalCard);
        return card;
    }

    bool isEnabledAtPlay(const Player *) const
    {
        return false;
    }
};

class Yingshi : public TriggerSkill
{
public:
    Yingshi() : TriggerSkill("yingshi")
    {
        events << EventPhaseStart << Damage;
        view_as_skill = new YingshiVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() != Player::Play || !player->hasSkill(this)) return false;
            bool has_chou = false;
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (!p->getPile("yschou").isEmpty()) {
                    has_chou = true;
                    break;
                }
            }
            if (has_chou) return false;
            QList<int> hearts;
            foreach (const Card *c, player->getCards("he")) {
                if (c->getSuit() == Card::Heart)
                    hearts << c->getEffectiveId();
            }
            if (hearts.isEmpty()) return false;
            ServerPlayer *target = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@yingshi-invoke", true, true);
            if (!target) return false;
            room->broadcastSkillInvoke(objectName());
            target->addToPile("yschou", hearts);
        } else {
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.card || !damage.card->isKindOf("Slash")) return false;
            if (damage.to->isDead() || damage.to->getPile("yschou").isEmpty()) return false;
            room->setPlayerProperty(player, "yingshi_name", damage.to->objectName());
            if (!room->askForUseCard(player, "@@yingshi", "@yingshi:" + damage.to->objectName()))
                room->setPlayerProperty(player, "yingshi_name", QString());
        }
        return false;
    }
};

class YingshiDeath : public TriggerSkill
{
public:
    YingshiDeath() : TriggerSkill("#yingshi-death")
    {
        events << Death;
        view_as_skill = new YingshiVS;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DeathStruct death = data.value<DeathStruct>();
        if (death.who == player || death.who->getPile("yschou").isEmpty()) return false;
        room->sendCompulsoryTriggerLog(player, "yingshi", true, true);
        DummyCard get(death.who->getPile("yschou"));
        room->obtainCard(player, &get, true);
        return false;
    }
};

class Weilu : public TriggerSkill
{
public:
    Weilu() : TriggerSkill("weilu")
    {
        events << Damaged << EventPhaseStart << EventPhaseChanging;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == Damaged) {
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.from || damage.from == player) return false;
            room->sendCompulsoryTriggerLog(player, objectName(), true, true);
            QStringList names = player->property("weilu_damage_from").toStringList();
            if (!names.contains(damage.from->objectName())) {
                names << damage.from->objectName();
                room->setPlayerProperty(player, "weilu_damage_from", names);
                room->addPlayerMark(damage.from, "&weilu");
            }
        } else if (event == EventPhaseStart) {
            if (player->getPhase() != Player::Play) return false;
            QStringList names = player->property("weilu_damage_from").toStringList();
            if (names.isEmpty()) return false;
            bool log = true;
            foreach (QString name, names) {
                ServerPlayer *p = room->findPlayerByObjectName(name);
                if (!p || p->isDead() || p->getHp() <= 1) continue;
                if (log) {
                    log = false;
                    room->sendCompulsoryTriggerLog(player, objectName(), true, true);
                }
                int lose = p->getHp() - 1;
                room->loseHp(HpLostStruct(p, lose, "weilu", player));
                if (p->isAlive())
                    room->addPlayerMark(p, "weilu_losehp-Clear", lose);
            }
        } else {
            PhaseChangeStruct change = data.value<PhaseChangeStruct>();
            if (change.to != Player::NotActive) return false;
            QStringList names = player->property("weilu_damage_from").toStringList();
            if (names.isEmpty()) return false;
            room->setPlayerProperty(player, "weilu_damage_from", QStringList());
            bool log = true;
            foreach (QString name, names) {
                ServerPlayer *p = room->findPlayerByObjectName(name);
                if (!p || p->isDead()) continue;
                if (p->getMark("&weilu") > 0)
                    room->removePlayerMark(p, "&weilu");
                int recover = p->getMark("weilu_losehp-Clear");
                room->setPlayerMark(p, "weilu_losehp-Clear", 0);
                recover = qMin(recover, p->getMaxHp() - p->getHp());
                if (recover > 0) {
                    if (log) {
                        log = false;
                        room->sendCompulsoryTriggerLog(player, objectName(), true, true);
                    }
                    room->recover(p, RecoverStruct(player, NULL, recover, "weilu"));
                }
            }
        }
        return false;
    }
};

ZengdaoCard::ZengdaoCard()
{
    will_throw = false;
    handling_method = Card::MethodNone;
}

void ZengdaoCard::onEffect(CardEffectStruct &effect) const
{
    Room *room = effect.from->getRoom();
    room->removePlayerMark(effect.from, "@zengdaoMark");
    room->doSuperLightbox(effect.from, "zengdao");
    effect.to->addToPile("zengdao", this);
}

ZengdaoRemoveCard::ZengdaoRemoveCard()
{
    mute = true;
    target_fixed = true;
    will_throw = false;
    m_skillName = "zengdao";
    handling_method = Card::MethodNone;
}

void ZengdaoRemoveCard::onUse(Room *room, CardUseStruct &) const
{
    CardMoveReason reason(CardMoveReason::S_REASON_REMOVE_FROM_PILE, QString(), "zengdao", QString());
    room->throwCard(this, reason, NULL);
}

class ZengdaoVS : public ViewAsSkill
{
public:
    ZengdaoVS() : ViewAsSkill("zengdao")
    {
        expand_pile = "zengdao";
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        QString pattern = Sanguosha->currentRoomState()->getCurrentCardUsePattern();
        if (pattern == "@@zengdao!")
            return selected.isEmpty() && Self->getPile("zengdao").contains(to_select->getEffectiveId());
        return to_select->isEquipped();
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (cards.isEmpty())
            return NULL;

        QString pattern = Sanguosha->currentRoomState()->getCurrentCardUsePattern();
        if (pattern == "@@zengdao!") {
            ZengdaoRemoveCard *card = new ZengdaoRemoveCard;
            card->addSubcards(cards);
            return card;
        }
        ZengdaoCard *card = new ZengdaoCard;
        card->addSubcards(cards);
        return card;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getMark("@zengdaoMark") > 0 && !player->getEquips().isEmpty();
    }

    bool isEnabledAtResponse(const Player *, const QString &pattern) const
    {
        return pattern == "@@zengdao!";
    }
};

class Zengdao : public TriggerSkill
{
public:
    Zengdao() : TriggerSkill("zengdao")
    {
        events << DamageCaused;
        view_as_skill = new ZengdaoVS;
        frequency = Limited;
        limit_mark = "@zengdaoMark";
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive() && !target->getPile("zengdao").isEmpty();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (damage.to->isDead()) return false;
        LogMessage log;
        log.type = "#Zengdao";
        log.from = player;
        log.arg = objectName();
        room->sendLog(log);

        CardMoveReason reason(CardMoveReason::S_REASON_REMOVE_FROM_PILE, QString(), "zengdao", QString());
        if (player->getPile("zengdao").length() == 1) {
            room->throwCard(Sanguosha->getCard(player->getPile("zengdao").first()), reason, NULL);
        } else {
            if (!room->askForUseCard(player, "@@zengdao!", "@zengdao")) {
                int id = player->getPile("zengdao").at(qrand() % player->getPile("zengdao").length());
                room->throwCard(Sanguosha->getCard(id), reason, NULL);
            }
        }
        LogMessage newlog;
        newlog.type = "#ZengdaoDamage";
        newlog.from = player;
        newlog.to << damage.to;
        newlog.arg = QString::number(damage.damage);
        newlog.arg2 = QString::number(++damage.damage);
        room->sendLog(newlog);

        data = QVariant::fromValue(damage);

        return false;
    }
};

SPPackage::SPPackage()
: Package("sp")
{

    General *sp_diaochan = new General(this, "sp_diaochan", "qun", 3, false); // SP 002
    sp_diaochan->addSkill("noslijian");
    sp_diaochan->addSkill("biyue");

    General *gongsunzan = new General(this, "gongsunzan", "qun"); // SP 003
    gongsunzan->addSkill(new Yicong);
    gongsunzan->addSkill(new YicongEffect);
    related_skills.insertMulti("yicong", "#yicong-effect");

    General *ol_sp_gongsunzan = new General(this, "ol_sp_gongsunzan", "qun");
    ol_sp_gongsunzan->addSkill("olyicong");

    General *yuanshu = new General(this, "yuanshu", "qun"); // SP 004
    yuanshu->addSkill(new Yongsi);
    yuanshu->addSkill(new Weidi);

    General *sp_sunshangxiang = new General(this, "sp_sunshangxiang", "shu", 3, false); // SP 005
    sp_sunshangxiang->addSkill("jieyin");
    sp_sunshangxiang->addSkill("xiaoji");

    General *sp_pangde = new General(this, "sp_pangde", "wei", 4, true); // SP 006
    sp_pangde->addSkill("mashu");
    sp_pangde->addSkill("mengjin");

    General *sp_guanyu = new General(this, "sp_guanyu", "wei", 4); // SP 007
    sp_guanyu->addSkill("wusheng");
    sp_guanyu->addSkill(new Danji);


    General *sp_caiwenji = new General(this, "sp_caiwenji", "wei", 3, false); // SP 009
    sp_caiwenji->addSkill("beige");
    sp_caiwenji->addSkill("duanchang");

    General *sp_machao = new General(this, "sp_machao", "qun", 4, true); // SP 011
    sp_machao->addSkill("mashu");
    sp_machao->addSkill("nostieji");

    General *sp_jiaxu = new General(this, "sp_jiaxu", "wei", 3, true); // SP 012
    sp_jiaxu->addSkill("wansha");
    sp_jiaxu->addSkill("luanwu");
    sp_jiaxu->addSkill("weimu");

    General *caohong = new General(this, "caohong", "wei"); // SP 013
    caohong->addSkill(new Yuanhu);

    General *guanyinping = new General(this, "guanyinping", "shu", 3, false); // SP 014
    guanyinping->addSkill(new Xueji);
    guanyinping->addSkill(new Huxiao);
    guanyinping->addSkill(new HuxiaoCount);
    guanyinping->addSkill(new HuxiaoClear);
    guanyinping->addSkill(new Wuji);
    related_skills.insertMulti("huxiao", "#huxiao-count");
    related_skills.insertMulti("huxiao", "#huxiao-clear");

    General *sp_zhenji = new General(this, "sp_zhenji", "wei", 3, false); // SP 015
    sp_zhenji->addSkill("qingguo");
    sp_zhenji->addSkill("luoshen");


    General *xiahouba = new General(this, "xiahouba", "shu"); // SP 019
    xiahouba->addSkill(new Baobian);

    General *tenyear_xiahouba = new General(this, "tenyear_xiahouba", "shu");
    tenyear_xiahouba->addSkill(new TenyearBaobian);
    tenyear_xiahouba->addRelateSkill("tiaoxin");
    tenyear_xiahouba->addRelateSkill("tenyearpaoxiao");
    tenyear_xiahouba->addRelateSkill("tenyearshensu");


    General *ol_erqiao = new General(this, "ol_erqiao", "wu", 3, false);
    ol_erqiao->addSkill(new OLXingwu("olxingwu"));
    ol_erqiao->addSkill(new Luoyan("olluoyan"));
    ol_erqiao->addRelateSkill("oltianxiang");
    ol_erqiao->addRelateSkill("liuli");

    General *tenyear_erqiao = new General(this, "tenyear_erqiao", "wu", 3, false);
    tenyear_erqiao->addSkill(new OLXingwu("tenyearxingwu"));
    tenyear_erqiao->addSkill("olluoyan");
    tenyear_erqiao->addRelateSkill("oltianxiang");
    tenyear_erqiao->addRelateSkill("liuli");

    General *sp_shenlvbu = new General(this, "sp_shenlvbu", "god", 5, true); // SP 022
    sp_shenlvbu->addSkill("kuangbao");
    sp_shenlvbu->addSkill("wumou");
    sp_shenlvbu->addSkill("wuqian");
    sp_shenlvbu->addSkill("shenfen");

    General *xiahoushi = new General(this, "xiahoushi", "shu", 3, false); // SP 023
    xiahoushi->addSkill(new Yanyu);
    xiahoushi->addSkill(new Xiaode);
    xiahoushi->addSkill(new XiaodeEx);
    related_skills.insertMulti("xiaode", "#xiaode");

    General *sp_yuejin = new General(this, "sp_yuejin", "wei", 4, true); // SP 024
    sp_yuejin->addSkill("xiaoguo");

    General *zhangbao = new General(this, "zhangbao", "qun", 3); // SP 025
    zhangbao->addSkill(new Zhoufu);
    zhangbao->addSkill(new Yingbing);


    General *zumao = new General(this, "zumao", "wu"); // SP 030
    zumao->addSkill(new Yinbing);
    zumao->addSkill(new Juedi);

    General *sp_dingfeng = new General(this, "sp_dingfeng", "wu", 4, true); // SP 031
    sp_dingfeng->addSkill("duanbing");
    sp_dingfeng->addSkill("fenxun");

    General *zhugedan = new General(this, "zhugedan", "wei", 4); // SP 032
    zhugedan->addSkill(new Gongao);
    zhugedan->addSkill(new Juyi);


    General *sp_ganfuren = new General(this, "sp_ganfuren", "shu", 3, false); // SP 037
    sp_ganfuren->addSkill("shushen");
    sp_ganfuren->addSkill("shenzhi");

    General *huangjinleishi = new General(this, "huangjinleishi", "qun", 3, false); // SP 038
    huangjinleishi->addSkill(new Fulu);
    huangjinleishi->addSkill(new Zhuji);

    General *sp_wenpin = new General(this, "sp_wenpin", "wei"); // SP 039
    sp_wenpin->addSkill(new SpZhenwei);


    General *sunhao = new General(this, "sunhao$", "wu", 5); // SP 041, SE god god god god god god god god god god god god god god god god god god god god god god god god god god god god god god god god
    sunhao->addSkill(new Canshi);
    sunhao->addSkill(new Chouhai);
    sunhao->addSkill(new Guiming);

    General *xurong = new General(this, "xurong", "qun", 4);
    xurong->addSkill(new Shajue);
    xurong->addSkill(new Xionghuo);
    xurong->addSkill(new XionghuoMark);
    xurong->addSkill(new XionghuoPro);
    related_skills.insertMulti("xionghuo", "#xionghuomark");
    related_skills.insertMulti("xionghuo", "#xionghuopro");

    General *zhangqiying = new General(this, "zhangqiying", "qun", 3, false);
    zhangqiying->addSkill(new Falu);
    zhangqiying->addSkill(new Zhenyi);
    zhangqiying->addSkill(new Dianhua);

    General *tenyear_zhangqiying = new General(this, "tenyear_zhangqiying", "qun", 3, false);
    tenyear_zhangqiying->addSkill("falu");
    tenyear_zhangqiying->addSkill(new TenyearZhenyi);
    tenyear_zhangqiying->addSkill("dianhua");



    General *tenyear_dongbai = new General(this, "tenyear_dongbai", "qun", 3, false);
    tenyear_dongbai->addSkill(new Lianzhu("tenyearlianzhu"));
    tenyear_dongbai->addSkill(new Xiahui("tenyearxiahui"));
    tenyear_dongbai->addSkill(new XiahuiClear("tenyearxiahui"));
    tenyear_dongbai->addSkill(new TenyearXiahuiMove);
    related_skills.insertMulti("tenyearxiahui", "#tenyearxiahui-clear");
    related_skills.insertMulti("tenyearxiahui", "#tenyearxiahui-move");

    General *quyi = new General(this, "quyi", "qun", 4);
    quyi->addSkill(new Fuqi);
    quyi->addSkill(new Jiaozi);

    General *beimihu = new General(this, "beimihu", "qun", 3, false);
    beimihu->addSkill(new Zongkui);
    beimihu->addSkill(new Guju);
    beimihu->addSkill(new Baijia);
    beimihu->addSkill(new BaijiaRecord);
    beimihu->addRelateSkill("spcanshi");
    related_skills.insertMulti("baijia", "#baijia");
    related_skills.insertMulti("spcanshi", "#spcanshi-target");

    General *guansuo = new General(this, "guansuo", "shu", 4);
    guansuo->addSkill(new Xiefang);
    guansuo->addSkill(new Zhengnan);

    General *ol_guansuo = new General(this, "ol_guansuo", "shu", 4);
    ol_guansuo->addSkill("xiefang");
    ol_guansuo->addSkill(new OLZhengnan);

    General *tenyear_guansuo = new General(this, "tenyear_guansuo", "shu", 4);
    tenyear_guansuo->addSkill("xiefang");
    tenyear_guansuo->addSkill(new TenyearZhengnan);

    General *zhaoxiang = new General(this, "zhaoxiang", "shu", 4, false);
    zhaoxiang->addSkill(new Fanghun);
    zhaoxiang->addSkill(new FanghunDraw("fanghun"));
    zhaoxiang->addSkill(new Fuhan);
    related_skills.insertMulti("fanghun", "#fanghun");


    General *mobile_zhaoxiang = new General(this, "mobile_zhaoxiang", "shu", 4, false);
    mobile_zhaoxiang->addSkill(new MobileFanghun);
    mobile_zhaoxiang->addSkill(new FanghunDraw("mobilefanghun"));
    mobile_zhaoxiang->addSkill(new MobileFuhan);
    related_skills.insertMulti("mobilefanghun", "#mobilefanghun");

    General *tenyear_zhaoxiang = new General(this, "tenyear_zhaoxiang", "shu", 4, false);
    tenyear_zhaoxiang->addSkill(new TenyearFanghun);
    tenyear_zhaoxiang->addSkill(new FanghunDraw("tenyearfanghun"));
    tenyear_zhaoxiang->addSkill(new TenyearFuhan);
    related_skills.insertMulti("tenyearfanghun", "#tenyearfanghun");

    General *baosanniang = new General(this, "baosanniang", "shu", 3, false);
    baosanniang->addSkill(new Wuniang);
    baosanniang->addSkill(new Xushen);
    baosanniang->addRelateSkill("zhennan");

    General *mobile_baosanniang = new General(this, "mobile_baosanniang", "shu", 3, false);
    mobile_baosanniang->addSkill(new Shuyong);
    mobile_baosanniang->addSkill(new MobileXushen);
    mobile_baosanniang->addSkill(new MoboleZhennan);

    General *tenyear_baosanniang = new General(this, "tenyear_baosanniang", "shu", 3, false);
    tenyear_baosanniang->addSkill("wuniang");
    tenyear_baosanniang->addSkill(new TenyearXushen);
    tenyear_baosanniang->addRelateSkill("tenyearzhennan");

    General *second_tenyear_baosanniang = new General(this, "second_tenyear_baosanniang", "shu", 3, false);
    second_tenyear_baosanniang->addSkill(new SecondWuniang);
    second_tenyear_baosanniang->addSkill(new SecondXushen);
    second_tenyear_baosanniang->addRelateSkill("secondzhennan");

    General *ol_baosanniang = new General(this, "ol_baosanniang", "shu", 4, false);
    ol_baosanniang->addSkill(new OLWuniang);
    ol_baosanniang->addSkill(new OLXushen);
    ol_baosanniang->addRelateSkill("olzhennan");

    General *caoying = new General(this, "caoying", "wei", 4, false);
    caoying->addSkill(new Lingren);
    caoying->addSkill(new LingrenEffect);
    caoying->addSkill(new Fujian);
    related_skills.insertMulti("lingren", "#lingreneffect");

    General *caochun = new General(this, "caochun", "wei", 4);
    caochun->addSkill(new Shanjia("shanjia"));
    caochun->addSkill(new ShanjiaRecord);
    related_skills.insertMulti("shanjia", "#shanjia-record");

    General *ol_caochun = new General(this, "ol_caochun", "wei", 4);
    ol_caochun->addSkill(new Shanjia("olshanjia"));
    ol_caochun->addSkill("#shanjia-record");
    ol_caochun->addSkill(new SlashNoDistanceLimitSkill("olshanjia"));
    related_skills.insertMulti("olshanjia", "#shanjia-record");
    related_skills.insertMulti("olshanjia", "#olshanjia-slash-ndl");



    General *litong = new General(this, "litong", "wei", 4);
    litong->addSkill(new Tuifeng);

    General *duji = new General(this, "duji", "wei", 3);
    duji->addSkill(new Andong);
    duji->addSkill(new Yingshi);
    duji->addSkill(new YingshiDeath);
    related_skills.insertMulti("yingshi", "#yingshi-death");


    addMetaObject<YuanhuCard>();
    addMetaObject<XuejiCard>();
    addMetaObject<OLXingwuCard>();
    addMetaObject<TenyearXingwuCard>();
    addMetaObject<ZhoufuCard>();
    addMetaObject<YinbingCard>();
    addMetaObject<XionghuoCard>();
    addMetaObject<TenyearLianzhuCard>();
    addMetaObject<SpCanshiCard>();
    addMetaObject<FanghunCard>();
    addMetaObject<MobileFanghunCard>();
    addMetaObject<TenyearFanghunCard>();
    addMetaObject<MobileXushenCard>();
    addMetaObject<OLZhennanCard>();
    addMetaObject<ShanjiaCard>();
    addMetaObject<OLShanjiaCard>();
    addMetaObject<YingshiCard>();

    skills << new Weizhong << new OLWeizhong << new MeibuFilter("meibu") << new SpCanshi << new SpCanshiMod
           << new Zhennan << new TenyearZhennan << new SecondZhennan << new OLZhennan << new OLZhennanWuxiao;
    related_skills.insertMulti("olzhennan", "#olzhennan-wuxiao");
}

ADD_PACKAGE(SP)

MiscellaneousPackage::MiscellaneousPackage()
: Package("miscellaneous")
{
    General *wz_daqiao = new General(this, "wz_nos_daqiao", "wu", 3, false, true); // WZ 001
    wz_daqiao->addSkill("nosguose");
    wz_daqiao->addSkill("liuli");

    General *wz_xiaoqiao = new General(this, "wz_xiaoqiao", "wu", 3, false, true); // WZ 002
    wz_xiaoqiao->addSkill("tianxiang");
    wz_xiaoqiao->addSkill("hongyan");

    General *pr_shencaocao = new General(this, "pr_shencaocao", "god", 3, true, true); // PR LE 005
    pr_shencaocao->addSkill("guixin");
    pr_shencaocao->addSkill("feiying");

    General *pr_nos_simayi = new General(this, "pr_nos_simayi", "wei", 3, true, true); // PR WEI 002
    pr_nos_simayi->addSkill("nosfankui");
    pr_nos_simayi->addSkill("nosguicai");

    General *Caesar = new General(this, "caesar", "god", 4); // E.SP 001
    Caesar->addSkill(new Conqueror);

    General *hanba = new General(this, "hanba", "qun", 4, false);
    hanba->addSkill(new Fentian);
    hanba->addSkill(new Zhiri);
    hanba->addSkill(new FentianRange);
    related_skills.insertMulti("fentian", "#fentian");
    hanba->addRelateSkill("xintan");

    skills << new Xintan;

    addMetaObject<XintanCard>();
}

ADD_PACKAGE(Miscellaneous)

LiluCard::LiluCard()
{
    mute = true;
    will_throw = false;
    handling_method = Card::MethodNone;
}

void LiluCard::onUse(Room *room, CardUseStruct &card_use) const
{
    int mark = card_use.from->getMark("&lilu");
    int n = subcardsLength();
    room->setPlayerMark(card_use.from, "&lilu", n);
    room->giveCard(card_use.from, card_use.to.first(), this, "lilu");
    if (card_use.from->isAlive() && n > mark && mark > 0) {
        room->gainMaxHp(card_use.from, 1, "lilu");
        room->recover(card_use.from, RecoverStruct("lilu", card_use.from));
    }
}

class LiluVS : public ViewAsSkill
{
public:
    LiluVS() : ViewAsSkill("lilu")
    {
        response_pattern = "@@lilu!";
    }

    bool viewFilter(const QList<const Card *> &, const Card *to_select) const
    {
        return !to_select->isEquipped();
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (cards.isEmpty()) return NULL;
        LiluCard *c = new LiluCard;
        c->addSubcards(cards);
        return c;
    }
};

class Lilu : public PhaseChangeSkill
{
public:
    Lilu() : PhaseChangeSkill("lilu")
    {
        view_as_skill = new LiluVS;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Draw) return false;
        if (!player->askForSkillInvoke(this)) return false;
        room->broadcastSkillInvoke(objectName());
        int draw = qMin(player->getMaxHp(), 5) - player->getHandcardNum();
        if (draw > 0)
            player->drawCards(draw, objectName());
        if (player->isKongcheng()) return true;
        if (!room->askForUseCard(player, "@@lilu!", "@lilu", -1, Card::MethodNone)) {
            room->setPlayerMark(player, "&lilu", 1);
            ServerPlayer *to = room->getOtherPlayers(player).at(qrand() % room->getOtherPlayers(player).length());
            int id = player->getRandomHandCardId();
            room->giveCard(player, to, QList<int>() << id, objectName());
        }
        return true;
    }
};

class Yizhang : public PhaseChangeSkill
{
public:
    Yizhang() : PhaseChangeSkill("Yizhang")
    {
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Finish) return false;
        ServerPlayer *target = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@Yizhang-invoke", true, true);
        if (!target) return false;
        room->broadcastSkillInvoke(objectName());
        room->addPlayerMark(target, "&Yizhang+#" + player->objectName());
        return false;
    }
};

class YizhangEffect : public TriggerSkill
{
public:
    YizhangEffect() : TriggerSkill("#Yizhang")
    {
        events << EventPhaseStart << PreHpRecover << DamageCaused;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    int Yizhengnum(ServerPlayer *player) const
    {
        Room *room = player->getRoom();
        int num = 0;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->isAlive() && p->hasSkill("Yizhang") && p->getMaxHp() > player->getMaxHp() &&
                    player->getMark("&Yizhang+#" + p->objectName()) > 0) {
                room->sendCompulsoryTriggerLog(p, "Yizhang", true, true);
                room->loseMaxHp(p, 1, "Yizhang");
                num++;
            }
        }
        return num;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() != Player::RoundStart) return false;
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (p->getMark("&Yizhang+#" + player->objectName()) > 0)
                    room->setPlayerMark(p, "&Yizhang+#" + player->objectName(), 0);
            }
        } else if (event == PreHpRecover) {
            if (player->isDead()) return false;
            RecoverStruct recover = data.value<RecoverStruct>();
            int num = Yizhengnum(player) + qMin(recover.recover, player->getMaxHp() - player->getHp());
            num = qMin(num, player->getMaxHp() - player->getHp());
            if (num <= 0 || num == recover.recover) return false;
            recover.recover = num;
            data = QVariant::fromValue(recover);
        } else {
            if (player->isDead()) return false;
            int num = Yizhengnum(player);
            if (num <= 0) return false;
            DamageStruct damage = data.value<DamageStruct>();
            damage.damage += num;
            data = QVariant::fromValue(damage);
        }
        return false;
    }
};

class Shiyuan : public TriggerSkill
{
public:
    Shiyuan() : TriggerSkill("shiyuan")
    {
        events << TargetConfirmed;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!room->hasCurrent()) return false;
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.card->isKindOf("SkillCard")) return false;
        if (!use.from || use.from->isDead() || use.from == player || !use.to.contains(player)) return false;
        int n = 1;
        if (room->getCurrent()->getKingdom() == "qun" && player->hasLordSkill("yuwei"))
            n++;

        int from_hp = use.from->getHp();
        int player_hp = player->getHp();
        int draw_num = 3;

        if (from_hp > player_hp) {
            if (player->getMark("shiyuan_dayu-Clear") >= n) return false;
            room->addPlayerMark(player, "shiyuan_dayu-Clear");
        } else if (from_hp == player_hp) {
            if (player->getMark("shiyuan_dengyu-Clear") >= n) return false;
            draw_num = 2;
            room->addPlayerMark(player, "shiyuan_dengyu-Clear");
        } else {
            if (player->getMark("shiyuan_xiaoyu-Clear") >= n) return false;
            draw_num = 1;
            room->addPlayerMark(player, "shiyuan_xiaoyu-Clear");
        }

        room->sendCompulsoryTriggerLog(player, objectName(), true, true);
        player->drawCards(draw_num, objectName());
        return false;
    }
};

class SpDushi : public TriggerSkill
{
public:
    SpDushi() : TriggerSkill("spdushi")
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

        ServerPlayer *target = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@spdushi-invoke", false, true);
        room->broadcastSkillInvoke(objectName());
        /*if (!target) {  askForPlayerChosen���Զ����ѡ��
            if (death.damage && death.damage->from && death.damage->from->isAlive())
                target = death.damage->from;
            else
                target = room->getOtherPlayers(player).at(qrand() % room->getOtherPlayers(player).length());
        }*/
        room->handleAcquireDetachSkills(target, "spdushi");
        return false;
    }
};

class SpDushiDying : public TriggerSkill
{
public:
    SpDushiDying() : TriggerSkill("#spdushi-dying")
    {
        events << AskForPeaches << PreventPeach << AfterPreventPeach;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    int getPriority(TriggerEvent event) const
    {
        if (event == AskForPeaches)
            return 7;
        return TriggerSkill::getPriority(event);
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == AskForPeaches) {
            if (player == room->getAllPlayers().first()) {
                DyingStruct dying = data.value<DyingStruct>();
                if (!dying.who->hasSkill("spdushi")) return false;
                room->sendCompulsoryTriggerLog(dying.who, "spdushi", true, true);
            }
        } else if (event == PreventPeach) {
            DyingStruct dying = data.value<DyingStruct>();
            if (dying.who->isAlive() && dying.who->hasSkill("spdushi") && player != dying.who) {
                player->setFlags("spdushi");
                room->addPlayerMark(player, "Global_PreventPeach");
            }
        } else {
            if (player->hasFlag("spdushi") && player->getMark("Global_PreventPeach") > 0) {
                player->setFlags("-spdushi");
                room->removePlayerMark(player, "Global_PreventPeach");
            }
        }
        return false;
    }
};

class SpDushiPro : public ProhibitSkill
{
public:
    SpDushiPro() : ProhibitSkill("#spdushi-pro")
    {
    }

    bool isProhibited(const Player *from, const Player *to, const Card *card, const QList<const Player *> &) const
    {
        return to->hasSkill("spdushi") && card->isKindOf("Peach") && to->hasFlag("Global_Dying") && from != to;
    }
};

class Zengou : public TriggerSkill
{
public:
    Zengou() : TriggerSkill("zengou")
    {
        events  << CardUsed;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == CardUsed) {
			CardUseStruct use = data.value<CardUseStruct>();
			if (!use.card->isKindOf("Jink")) return false;
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (player->isDead()) return false;
                if (p->isDead() || !p->hasSkill(this) || !p->inMyAttackRange(player)) continue;

                QStringList choices;
                foreach (const Card *c, p->getCards("he")) {
                    if (!c->isKindOf("BasicCard") && p->canDiscard(p, c->getEffectiveId())) {
                        choices << "discard=" + player->objectName();
                        break;
                    }
                }
                choices << "lose=" + player->objectName();
                choices << "cancel";

                QString choice = room->askForChoice(p, objectName(), choices.join("+"), data);
                if (choice == "cancel") continue;
				use.nullified_list << "_ALL_TARGETS";
				data = QVariant::fromValue(use);

                if (choice.startsWith("lose")) {
                    LogMessage log;
                    log.type = "#InvokeSkill";
                    log.from = p;
                    log.arg = objectName();
                    room->sendLog(log);
                    room->notifySkillInvoked(p, objectName());
                    p->peiyin(this);
                    room->loseHp(HpLostStruct(p, 1, objectName(), p));
                } else {
                    if (!room->askForCard(p, "^BasicCard", "@zengou-discard", data, objectName()))
                        continue;
                    else
                        p->peiyin(this);
                }
                if (p->isAlive() && room->CardInTable(use.card))
                    room->obtainCard(p, use.card);
            }
		} else if (event == CardResponded) {
			CardResponseStruct res = data.value<CardResponseStruct>();
			if (!res.m_isUse||!res.m_card->isKindOf("Jink")) return false;
			foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (player->isDead()) return false;
                if (p->isDead() || !p->hasSkill(this) || !p->inMyAttackRange(player)) continue;

                QStringList choices;
                foreach (const Card *c, p->getCards("he")) {
                    if (!c->isKindOf("BasicCard") && p->canDiscard(p, c->getEffectiveId())) {
                        choices << "discard=" + player->objectName();
                        break;
                    }
                }
                choices << "lose=" + player->objectName();
                choices << "cancel";

                QString choice = room->askForChoice(p, objectName(), choices.join("+"), data);
                if (choice == "cancel") continue;
				res.nullified = true;
				data = QVariant::fromValue(res);

                if (choice.startsWith("lose")) {
                    LogMessage log;
                    log.type = "#InvokeSkill";
                    log.from = p;
                    log.arg = objectName();
                    room->sendLog(log);
                    room->notifySkillInvoked(p, objectName());
                    p->peiyin(this);
                    room->loseHp(HpLostStruct(p, 1, objectName(), p));
                } else {
                    if (!room->askForCard(p, "^BasicCard", "@zengou-discard", data, objectName()))
                        continue;
                    else
                        p->peiyin(this);
                }
                if (p->isAlive() && room->CardInTable(res.m_card))
                    room->obtainCard(p, res.m_card);
            }

        }
        return false;
    }
};

class Zhangji : public PhaseChangeSkill
{
public:
    Zhangji() : PhaseChangeSkill("zhangji")
    {
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive() && target->getPhase() == Player::Finish;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (player->isDead()) return false;
            if (p->isDead() || !p->hasSkill(this)) continue;
            if (p->getMark("zhongzuo_damage-Clear") > 0) {
                if (p->askForSkillInvoke(this, "draw:" + player->objectName())) {
                    p->peiyin(this);
                    player->drawCards(2, objectName());
                }
            }
            if (p->isAlive() && player->isAlive() && p->getMark("zhongzuo_damaged-Clear") > 0 && player->canDiscard(player, "he")) {
                if (p->askForSkillInvoke(this, "discard:" + player->objectName())) {
                    p->peiyin(this);
                    room->askForDiscard(player, objectName(), 2, 2, false, true);
                }
            }
        }
        return false;
    }
};

class Kangge : public TriggerSkill
{
public:
    Kangge() : TriggerSkill("kangge")
    {
        events << EventPhaseStart << TurnStart << CardsMoveOneTime << Dying << Death;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == TurnStart) {
            if (!player->faceUp()) return false;
            if (player->getMark("kanggeRound-Keep") >= 2) return false;
            room->addPlayerMark(player, "kanggeRound-Keep");
        } else if (event == EventPhaseStart) {
            if (player->getMark("kanggeRound-Keep") != 1 || player->getPhase() != Player::RoundStart) return false;
            ServerPlayer *target = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@kangge-target", false, true);
            room->broadcastSkillInvoke(this);
            room->setPlayerMark(target, "&kangge+#" + player->objectName(), 1);
        } else if (event == Dying) {
            if (player->getMark("kangge_lun") > 0) return false;
            DyingStruct dying = data.value<DyingStruct>();
            if (dying.who->getMark("&kangge+#" + player->objectName()) <= 0) return false;
            if (!player->askForSkillInvoke(this, dying.who)) return false;
            room->broadcastSkillInvoke(this);
            room->addPlayerMark(player, "kangge_lun");
            int recover_num = qMin(1 - dying.who->getHp(), dying.who->getMaxHp() - dying.who->getHp());
            room->recover(dying.who, RecoverStruct(player, NULL, recover_num, "kangge"));
        } else if (event == Death) {
            DeathStruct death = data.value<DeathStruct>();
            if (death.who->getMark("&kangge+#" + player->objectName()) <= 0) return false;
            room->sendCompulsoryTriggerLog(player, this);
            player->throwAllHandCardsAndEquips();
            room->loseHp(HpLostStruct(player, 1, objectName(), player));
        } else {
            if (!room->hasCurrent() || player->getMark("kangge-Clear") > 0) return false;
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (!move.to || move.to->getMark("&kangge+#" + player->objectName()) <= 0 || move.to->hasFlag("CurrentPlayer")) return false;
            if (!move.from_places.contains(Player::DrawPile) || move.reason.m_reason != CardMoveReason::S_REASON_DRAW) return false;
            int num = 0;
            for (int i = 0; i < move.card_ids.length(); i++) {
                if (move.from_places.at(i) == Player::DrawPile)
                    num++;
            }
            num = qMin(num, 3);
            if (num <= 0) return false;
            room->sendCompulsoryTriggerLog(player, this);
            room->addPlayerMark(player, "kangge-Clear");
            player->drawCards(num, objectName());
        }
        return false;
    }
};

class Jielie : public TriggerSkill
{
public:
    Jielie() : TriggerSkill("jielie")
    {
        events << DamageInflicted;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (!damage.from || damage.from == player || damage.from->getMark("&kangge+#" + player->objectName()) > 0) return false;
        if (damage.damage <= 0) return false;
        player->tag["jielie_damage_data"] = data;
        bool invoke = player->askForSkillInvoke(this, "jielie:" + QString::number(damage.damage));
        player->tag.remove("jielie_damage_data");
        if (!invoke) return false;
        room->broadcastSkillInvoke(this);
        Card::Suit suit = room->askForSuit(player, objectName());
        LogMessage log;
        log.type = "#ChooseSuit";
        log.from = player;
        log.arg = Card::Suit2String(suit);
        room->sendLog(log);
        room->loseHp(HpLostStruct(player, damage.damage, objectName(), player));
        if (player->isDead()) return true;
        QList<int> list, get;
        foreach (int id, room->getDiscardPile()) {
            const Card *card = Sanguosha->getCard(id);
            if (card->getSuit() != suit) continue;
            list << id;
        }
        for (int i = 0; i < damage.damage; i++) {
            if (list.isEmpty()) break;
            int id = list.at(qrand() % list.length());
            list.removeOne(id);
            get << id;
        }
        if (get.isEmpty()) return true;
        DummyCard _get(get);
        room->obtainCard(player, &_get);
        return true;
    }
};

YujueCard::YujueCard(QString zhihu) : zhihu(zhihu)
{
    target_fixed = true;
}

void YujueCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    QStringList choices;
    for (int i = 0; i < 5; i++) {
        if (source->hasEquipArea(i))
            choices << QString::number(i);
    }
    if (choices.isEmpty()) return;

    QString choice = room->askForChoice(source, "yujue", choices.join("+"));
    source->throwEquipArea(choice.toInt());

    if (source->isDead()) return;

    QList<ServerPlayer *> targets;
    foreach (ServerPlayer *p, room->getOtherPlayers(source)) {
        if (p->isKongcheng()) continue;
        targets << p;
    }
    if (targets.isEmpty()) return;

    QString skill = "yujue";
    if (zhihu == "secondzhihu") skill = "secondyujue";
    ServerPlayer *target = room->askForPlayerChosen(source, targets, skill, "@yujue-invoke");
    room->doAnimate(1, source->objectName(), target->objectName());

    if (target->isKongcheng()) return;
    const Card *c = room->askForExchange(target, "yujue", 1, 1, false, "@yujue-give:" + source->objectName());
    CardMoveReason reason(CardMoveReason::S_REASON_GIVE, target->objectName(), source->objectName(), "yujue", QString());
    room->obtainCard(source, c, reason, false);

    if (target->isDead() || source->isDead()) return;
    if (target->hasSkill(zhihu, true)) return;

    QStringList names = source->tag[zhihu + "_names"].toStringList();
    if (!names.contains(target->objectName())) {
        names << target->objectName();
        source->tag[zhihu + "_names"] = names;
    }
    room->acquireSkill(target, zhihu);
}

class YujueVS : public ZeroCardViewAsSkill
{
public:
    YujueVS() : ZeroCardViewAsSkill("yujue")
    {
    }

    const Card *viewAs() const
    {
        return new YujueCard;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->hasEquipArea() && !player->hasUsed("YujueCard");
    }
};

class Yujue : public PhaseChangeSkill
{
public:
    Yujue() : PhaseChangeSkill("yujue")
    {
        view_as_skill = new YujueVS;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::RoundStart) return false;
        QStringList names = player->tag["zhihu_names"].toStringList();
        if (names.isEmpty()) return false;
        player->tag.remove("zhihu_names");
        QList<ServerPlayer *> targets;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (!names.contains(p->objectName())) continue;
            if (!p->hasSkill("zhihu", true)) continue;
            targets << p;
        }
        if (targets.isEmpty()) return false;
        room->sortByActionOrder(targets);
        foreach (ServerPlayer *p, targets) {
            if (p->isDead() || !p->hasSkill("zhihu", true)) continue;
            room->detachSkillFromPlayer(p, "zhihu");
        }
        return false;
    }
};

SecondYujueCard::SecondYujueCard() : YujueCard("secondzhihu")
{
    target_fixed = true;
}

class SecondYujueVS : public ZeroCardViewAsSkill
{
public:
    SecondYujueVS() : ZeroCardViewAsSkill("secondyujue")
    {
    }

    const Card *viewAs() const
    {
        return new SecondYujueCard;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->hasEquipArea() && !player->hasUsed("SecondYujueCard");
    }
};

class SecondYujue : public PhaseChangeSkill
{
public:
    SecondYujue() : PhaseChangeSkill("secondyujue")
    {
        view_as_skill = new SecondYujueVS;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::RoundStart) return false;
        QStringList names = player->tag["secondzhihu_names"].toStringList();
        if (names.isEmpty()) return false;
        player->tag.remove("secondzhihu_names");
        QList<ServerPlayer *> targets;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (!names.contains(p->objectName())) continue;
            if (!p->hasSkill("secondzhihu", true)) continue;
            targets << p;
        }
        if (targets.isEmpty()) return false;
        room->sortByActionOrder(targets);
        foreach (ServerPlayer *p, targets) {
            if (p->isDead() || !p->hasSkill("secondzhihu", true)) continue;
            room->detachSkillFromPlayer(p, "secondzhihu");
        }
        return false;
    }
};

class Tuxing : public TriggerSkill
{
public:
    Tuxing() : TriggerSkill("tuxing")
    {
        events << ThrowEquipArea << DamageCaused;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == ThrowEquipArea) {
            if (!player->hasSkill(this)) return false;
            QVariantList areas = data.toList();
            for (int i = 0; i < areas.length(); i++) {
                room->sendCompulsoryTriggerLog(player, objectName(), true, true);
                room->gainMaxHp(player, 1, objectName());
                room->recover(player, RecoverStruct("tuxing", player));
            }
            if (player->hasEquipArea()) return false;
            room->loseMaxHp(player, 4, objectName());
            room->addPlayerMark(player, "&tuxing");
        } else {
            int mark = player->getMark("&tuxing");
            if (mark <= 0) return false;
            DamageStruct damage = data.value<DamageStruct>();
            LogMessage log;
            log.type = "#TuxingDamage";
            log.from = player;
            log.to << damage.to;
            log.arg = QString::number(damage.damage);
            log.arg2 = QString::number(damage.damage += mark);
            room->sendLog(log);
            room->notifySkillInvoked(player, objectName());
            room->broadcastSkillInvoke(this);

            data = QVariant::fromValue(damage);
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
            room->recover(t, RecoverStruct("luochong", player));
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
        room->recover(player, RecoverStruct(player, NULL, num, "aicheng"));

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

class QiaoliVS : public OneCardViewAsSkill
{
public:
    QiaoliVS() : OneCardViewAsSkill("qiaoli")
    {
        response_or_use = true;
    }

    bool viewFilter(const Card *to_select) const
    {
        int weapon = Self->getMark("qiaoliWeapon-PlayClear"), equip = Self->getMark("qiaoliEquip-PlayClear");
        if (weapon <= 0 && equip <= 0)
            return to_select->isKindOf("EquipCard");
        if (weapon > 0 && equip <= 0)
            return to_select->isKindOf("EquipCard") && !to_select->isKindOf("Weapon");
        if (equip > 0 && weapon <= 0)
            return to_select->isKindOf("Weapon");
        return false;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getMark("qiaoliWeapon-PlayClear") <= 0 || player->getMark("qiaoliEquip-PlayClear") <= 0;
    }

    const Card *viewAs(const Card *originalCard) const
    {
        Duel *duel = new Duel(originalCard->getSuit(), originalCard->getNumber());
        duel->addSubcard(originalCard);
        duel->setSkillName(objectName());
        return duel;
    }
};

class Qiaoli : public TriggerSkill
{
public:
    Qiaoli() : TriggerSkill("qiaoli")
    {
        events << PreCardUsed << Damage << EventPhaseStart;
        view_as_skill = new QiaoliVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    int getPriority(TriggerEvent triggerEvent) const
    {
        if (triggerEvent == PreCardUsed)
            return 5;
        return TriggerSkill::getPriority(triggerEvent);
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == PreCardUsed) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card->isKindOf("Duel") || use.card->getSkillName() != objectName()) return false;
            int id = use.card->getSubcards().first();
            const Card *c = Sanguosha->getCard(id);
            if (c->isKindOf("Weapon")) {
                room->addPlayerMark(player, "qiaoliWeapon-PlayClear");
                room->setCardFlag(use.card, "qiaoliUser_" + player->objectName());
            } else {
                room->addPlayerMark(player, "qiaoliEquip-PlayClear");
                room->addPlayerMark(player, "qiaoliEquip-Clear");
                use.no_respond_list << "_ALL_TARGETS";
                data =  QVariant::fromValue(use);
            }
        } else if (event == Damage) {
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.card->isKindOf("Duel") || damage.card->getSkillName() != objectName()) return false;
            if (damage.transfer || damage.chain) return false;

            ServerPlayer *user = NULL;
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (damage.card->hasFlag("qiaoliUser_" + p->objectName())) {
                    user = p;
                    break;
                }
            }
            if (!user || user->isDead()) return false;

            int id = damage.card->getSubcards().first();
            const Card *c = Sanguosha->getCard(id);
            if (!c->isKindOf("Weapon")) return false;
            const Weapon *weapon = qobject_cast<const Weapon *>(c->getRealCard());
            if (!weapon) return false;
            int range = weapon->getRange();
            if (range <= 0) return false;

            QList<int> draws = room->drawCardsList(user, range, objectName());
            QList<int> hands = user->handCards(), yijis;
            foreach (int id, draws) {
                if (hands.contains(id))
                    yijis << id;
            }
            if (yijis.isEmpty()) return false;

            QHash<ServerPlayer *, QStringList> hash;

            while (!yijis.isEmpty()) {
                if (user->isDead()) break;
                CardsMoveStruct yiji_move = room->askForYijiStruct(user, yijis, objectName(), false, false, true, -1,
                                            room->getOtherPlayers(user), CardMoveReason(), QString(), false, false);
                if (!yiji_move.to || yiji_move.card_ids.isEmpty()) break;

                QStringList id_strings = hash[(ServerPlayer *)yiji_move.to];
                foreach (int id, yiji_move.card_ids) {
                    id_strings << QString::number(id);
                    yijis.removeOne(id);
                }
                hash[(ServerPlayer *)yiji_move.to] = id_strings;
            }

            QList<CardsMoveStruct> moves;
            foreach (ServerPlayer *p, room->getOtherPlayers(user)) {
                if (p->isDead()) continue;
                QList<int> ids = StringList2IntList(hash[p]);
                if (ids.isEmpty()) continue;
                hash.remove(p);
                CardsMoveStruct move(ids, user, p, Player::PlaceHand, Player::PlaceHand,
                    CardMoveReason(CardMoveReason::S_REASON_GIVE, user->objectName(), p->objectName(), objectName(), QString()));
                moves.append(move);
            }
            if (!moves.isEmpty())
                room->moveCardsAtomic(moves, false);
        } else if (event == EventPhaseStart) {
            if (player->getPhase() != Player::Finish) return false;
            int mark = player->getMark("qiaoliEquip-Clear");
            for (int i = 0; i < mark; i++) {
                if (player->isDead()) break;

                QList<int> equips, card_ids = room->getDrawPile();
                foreach (int id, card_ids) {
                    if (Sanguosha->getCard(id)->isKindOf("EquipCard"))
                        equips << id;
                }
                if (equips.isEmpty()) break;

                room->sendCompulsoryTriggerLog(player, this);

                int id = equips.at(qrand() % equips.length());
                room->obtainCard(player, id);
            }
        }
        return false;
    }
};

class Qingliang : public TriggerSkill
{
public:
    Qingliang() : TriggerSkill("qingliang")
    {
        events << TargetConfirming;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!room->hasCurrent() || player->getMark("qingliangUsed-Clear") > 0) return false;
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("Slash") && !use.card->isNDTrick()) return false;
        if (!use.to.contains(player) || use.to.length() != 1 || use.from == player) return false;
        if (player->isKongcheng() || !player->askForSkillInvoke(this)) return false;
        player->peiyin(this);
        room->addPlayerMark(player, "qingliangUsed-Clear");

        room->showAllCards(player);

        QStringList choices;
        choices << "draw=" + use.from->objectName();

        foreach (int id, player->handCards()) {
            if (!player->canDiscard(player, id)) continue;
            QString suit = Sanguosha->getCard(id)->getSuitString();
            if (choices.contains("discard=" + suit)) continue;
            choices << "discard=" + suit;
        }

        QString choice = room->askForChoice(player, objectName(), choices.join("+"));

        if (choice.startsWith("draw")) {
            QList<ServerPlayer *> drawers;
            drawers << player << use.from;
            room->sortByActionOrder(drawers);
            room->drawCards(drawers, 1, objectName());
        } else {
            QString suit = choice.split("=").last();
            QList<int> discard;
            foreach (int id, player->handCards()) {
                if (!player->canDiscard(player, id)) continue;
                if (Sanguosha->getCard(id)->getSuitString() == suit)
                    discard << id;
            }
            if (discard.isEmpty()) return false;

            DummyCard dis(discard);
            room->throwCard(&dis, player);

            use.to.clear();
            data = QVariant::fromValue(use);
        }
        return false;
    }
};

class Wenji : public TriggerSkill
{
public:
    Wenji() : TriggerSkill("wenji")
    {
        events << EventPhaseStart << CardUsed << EventPhaseChanging;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() != Player::Play) return false;

            QList<ServerPlayer *> players;
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (!p->isNude())
                    players << p;
            }
            if (players.isEmpty()) return false;
            ServerPlayer * target = room->askForPlayerChosen(player, players, objectName(), "@wenji-invoke", true, true);
            if (!target || target->isNude()) {
                room->setPlayerProperty(player, "wenji_name", QString());
                return false;
            }
            room->broadcastSkillInvoke(objectName());
            const Card *c = NULL;
            const Card *card = room->askForCard(target, "..", "wenji-give:" + player->objectName(), QVariant::fromValue(player), Card::MethodNone);
            if (!card) {
                card = target->getCards("he").at(qrand() % target->getCards("he").length());
                c = card;
            } else
                c = Sanguosha->getCard(card->getSubcards().first());

            if (!card || !c) return false;
            CardMoveReason reason(CardMoveReason::S_REASON_GIVE, target->objectName(), player->objectName(), "wenji", QString());
            room->obtainCard(player, card, reason, true);

            QString name = c->objectName();
            room->setPlayerProperty(player, "wenji_name", name);

            if (c->isKindOf("Slash"))
                name = "slash";
            room->addPlayerMark(player, "&wenji+" + name + "-Clear");
        } else if (event == EventPhaseChanging) {
            PhaseChangeStruct change = data.value<PhaseChangeStruct>();
            if (change.to != Player::NotActive) return false;
            room->setPlayerProperty(player, "wenji_name", QString());
        } else {
            if (player->getPhase() == Player::NotActive) return false;
            QString name = player->property("wenji_name").toString();
            if (name == QString()) return false;
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->isKindOf("SkillCard")) return false;
            if (!use.card->sameNameWith(name) || use.to.isEmpty()) return false;
            foreach (ServerPlayer *p, room->getOtherPlayers(player))
                use.no_respond_list << p->objectName();
            data = QVariant::fromValue(use);
        }
        return false;
    }
};

class Tunjiang : public TriggerSkill
{
public:
    Tunjiang() : TriggerSkill("tunjiang")
    {
        events << PreCardUsed << EventPhaseStart << EventPhaseSkipped;
        frequency = Frequent;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    int getPriority(TriggerEvent event) const
    {
        if (event == PreCardUsed)
            return 6;
        else
            return TriggerSkill::getPriority(event);
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == PreCardUsed && player->isAlive() && player->getPhase() == Player::Play) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->getTypeId() != Card::TypeSkill) {
                foreach (ServerPlayer *p, use.to) {
                    if (p != player) {
                        player->addMark("tunjiang-Clear");
                        return false;
                    }
                }
            }
        } else if (triggerEvent == EventPhaseStart) {
            //if (!player->hasSkill(this) || player->getPhase() != Player::Finish || player->isSkipped(Player::Play)) return false;
            if (!player->hasSkill(this) || player->getPhase() != Player::Finish) return false;
            if (player->getMark("tunjiang-Clear") > 0 || player->getMark("tunjiang_skip_play-Clear") > 0) return false;
            if (!player->askForSkillInvoke(this)) return false;
            QStringList kingdoms;
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (!kingdoms.contains(p->getKingdom()))
                    kingdoms << p->getKingdom();
            }
            room->broadcastSkillInvoke(objectName());
            player->drawCards(kingdoms.length(), objectName());
        } else if (triggerEvent == EventPhaseSkipped) {
            if (player->getPhase() != Player::Play) return false;
            room->addPlayerMark(player, "tunjiang_skip_play-Clear");
        }
        return false;
    }
};


XhccTjPackage::XhccTjPackage()
: Package("XhccTj")
{
    General *liuxie = new General(this, "liuxie", "qun", 3);
    liuxie->addSkill("tianming");
    liuxie->addSkill("mizhao");

    General *caoang = new General(this, "caoang", "wei"); // SP 026
    caoang->addSkill(new Kangkai);

    General *sp_hetaihou = new General(this, "sp_hetaihou", "qun", 3, false); // SP 033
    sp_hetaihou->addSkill("zhendu");
    sp_hetaihou->addSkill("qiluan");

    General *sunluyu = new General(this, "sunluyu", "wu", 3, false); // SP 034
    sunluyu->addSkill(new Meibu);
    sunluyu->addSkill(new Mumu);

    General *ol_sunhao = new General(this, "ol_sunhao$", "wu", 5);
    ol_sunhao->addSkill("tenyearcanshi");
    ol_sunhao->addSkill("chouhai");
    ol_sunhao->addSkill("guiming");

    General *liuqi = new General(this, "liuqi", "qun", 3);
    liuqi->addSkill(new Wenji);
    liuqi->addSkill(new Tunjiang);

    General *caosong = new General(this, "caosong", "wei", 3);
    caosong->addSkill(new Lilu);
    caosong->addSkill(new Yizhang);
    caosong->addSkill(new YizhangEffect);
    related_skills.insertMulti("Yizhang", "#Yizhang");
    addMetaObject<LiluCard>();

    General *liubian = new General(this, "liubian$", "qun", 3);
    liubian->addSkill(new Shiyuan);
    liubian->addSkill(new SpDushi);
    liubian->addSkill(new SpDushiDying);
    liubian->addSkill(new SpDushiPro);
    liubian->addSkill(new Skill("yuwei$", Skill::Compulsory));
    related_skills.insertMulti("spdushi", "#spdushi-dying");
    related_skills.insertMulti("spdushi", "#spdushi-pro");

    General *qinghegongzhu = new General(this, "qinghegongzhu", "wei", 3, false);
    qinghegongzhu->addSkill(new Zengou);
    qinghegongzhu->addSkill(new Zhangji);
    related_skills.insertMulti("zhangji", "#zhongzuo-record");

    General *tangji = new General(this, "tangji", "qun", 3, false);
    tangji->addSkill(new Kangge);
    tangji->addSkill(new Jielie);

    General *liuhong = new General(this, "liuhong", "qun", 4);
    liuhong->addSkill(new Yujue);
    liuhong->addSkill(new Tuxing);
    liuhong->addRelateSkill("zhihu");

    General *second_liuhong = new General(this, "second_liuhong", "qun", 4);
    second_liuhong->addSkill(new SecondYujue);
    second_liuhong->addSkill("tuxing");
    second_liuhong->addRelateSkill("secondzhihu");
    addMetaObject<YujueCard>();
    addMetaObject<SecondYujueCard>();

    General *tengfanglan = new General(this, "tengfanglan", "wu", 3, false);
    tengfanglan->addSkill(new Luochong);
    tengfanglan->addSkill(new LuochongClear);
    tengfanglan->addSkill(new FakeMoveSkill("luochong"));
    tengfanglan->addSkill(new Aicheng);
    related_skills.insertMulti("luochong", "#luochong");
    related_skills.insertMulti("luochong", "#luochong-fake-move");

    General *ruiji = new General(this, "ruiji", "wu", 3, false);
    ruiji->addSkill(new Qiaoli);
    ruiji->addSkill(new Qingliang);
}

ADD_PACKAGE(XhccTj)

class Hongde : public TriggerSkill
{
public:
    Hongde() : TriggerSkill("hongde")
    {
        events << CardsMoveOneTime;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        int n = 0;
        if (!room->getTag("FirstRound").toBool() && move.to && move.to == player && move.to_place == Player::PlaceHand) {
            if (move.card_ids.length() > 1)
                n++;
        }
        if (move.from && move.from == player && (move.from_places.contains(Player::PlaceHand) || move.from_places.contains(Player::PlaceEquip))) {
            int lose = 0;
            for (int i = 0; i < move.card_ids.length(); i++) {
                if (move.from_places.at(i) == Player::PlaceHand || move.from_places.at(i) == Player::PlaceEquip) {
                    lose++;
                    if (lose > 1)
                        break;
                }
            }
            if (lose > 1)
                n++;
        }

        if (n <= 0) return false;
        for (int i = 0; i < n; i++) {
            if (player->isDead() || !player->hasSkill(this)) return false;
            ServerPlayer *target = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@hongde-invoke", true, true);
            if (!target) break;
            room->broadcastSkillInvoke(objectName());
            target->drawCards(1, objectName());
        }
        return false;
    }
};

DingpanCard::DingpanCard()
{
}

bool DingpanCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *) const
{
    return targets.isEmpty() && !to_select->getEquips().isEmpty();
}

void DingpanCard::onEffect(CardEffectStruct &effect) const
{
    effect.to->drawCards(1, "dingpan");
    if (effect.to->getEquips().isEmpty() || effect.from->isDead()) return;

    Room *room = effect.from->getRoom();
    QStringList choices;
    if (effect.from->canDiscard(effect.to, "e"))
        choices << "discard";
    choices << "get";

    QString choice = room->askForChoice(effect.to, "dingpan", choices.join("+"), QVariant::fromValue(effect.from));
    if (choice == "discard") {
        if (!effect.from->canDiscard(effect.to, "e")) return;
        int id = room->askForCardChosen(effect.from, effect.to, "e", "dingpan", false, Card::MethodDiscard);
        room->throwCard(id, effect.to, effect.from);
    } else {
        DummyCard *dummy = new DummyCard;
        dummy->addSubcards(effect.to->getEquips());
        room->obtainCard(effect.to, dummy);
        delete dummy;
        room->damage(DamageStruct("dingpan", effect.from, effect.to));
    }
}

class DingpanVS : public ZeroCardViewAsSkill
{
public:
    DingpanVS() : ZeroCardViewAsSkill("dingpan")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        /*int n = 0;
        QList<const Player *> as = player->getAliveSiblings();
        as << player;
        foreach (const Player *p, as) {
            if (p->getRole() == "rebel")
                n++;
        }*/
        int n = player->getMark("dingpan-PlayClear");
        return player->usedTimes("DingpanCard") < n;
    }

    const Card *viewAs() const
    {
        return new DingpanCard;
    }
};

class Dingpan : public TriggerSkill
{
public:
    Dingpan() : TriggerSkill("dingpan")
    {
        events << EventPhaseStart << CardFinished << EventAcquireSkill << Death;
        view_as_skill = new DingpanVS;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (player->getPhase() != Player::Play) return false;
        int n = 0;
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            if (p->getRole() == "rebel")
                n++;
        }
        room->setPlayerMark(player, "dingpan-PlayClear", n);
        return false;
    }
};

class DingpanRevived : public TriggerSkill
{
public:
    DingpanRevived() : TriggerSkill("#dingpan-revived")
    {
        events << Revived;
        view_as_skill = new DingpanVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &) const
    {
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            if (p->isDead() || !p->hasSkill("dingpan") || p->getPhase() != Player::Play) return false;
            int n = 0;
            foreach (ServerPlayer *q, room->getAlivePlayers()) {
                if (q->getRole() == "rebel")
                    n++;
            }
            room->setPlayerMark(p, "dingpan-PlayClear", n);
        }
        return false;
    }
};

class Xiashu : public PhaseChangeSkill
{
public:
    Xiashu() : PhaseChangeSkill("xiashu")
    {
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Play || player->isKongcheng()) return false;
        ServerPlayer *target = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@xiashu-invoke", true, true);
        if (!target) return false;
        int index = qrand() % 2 + 1;
        if (player->getGeneralName().contains("tenyear_") || player->getGeneral2Name().contains("tenyear_"))
            index += 2;
        room->broadcastSkillInvoke(objectName(), index);

        DummyCard *handcards = player->wholeHandCards();
        CardMoveReason reason(CardMoveReason::S_REASON_GIVE, player->objectName(), target->objectName(), "xiashu", QString());
        room->obtainCard(target, handcards, reason, false);
        delete handcards;

        if (target->isKongcheng()) return false;
        int hand = target->getHandcardNum();
        const Card *show = room->askForExchange(target, objectName(), hand, 1, false, "xiashu-show");
        QList<int> ids = show->getSubcards();
        LogMessage log;
        log.type = "$ShowCard";
        log.from = target;
        log.card_str = IntList2StringList(ids).join("+");
        room->sendLog(log);
        room->fillAG(ids);
        room->getThread()->delay();

        QStringList choices;
        choices << "getshow";
        if (ids.length() != hand)
            choices << "getnotshow";
        QString choice = room->askForChoice(player, objectName(), choices.join("+"), IntList2VariantList(ids));
        room->clearAG();
        if (choice == "getshow") {
            DummyCard *dummy = new DummyCard(ids);
            CardMoveReason reason(CardMoveReason::S_REASON_EXTRACTION, player->objectName());
            room->obtainCard(player, dummy, reason, false);
            delete dummy;
        } else {
            QList<int> get;
            foreach (int id, target->handCards()) {
                if (!ids.contains(id))
                    get << id;
            }
            if (get.isEmpty()) return false;
            DummyCard *dummy = new DummyCard(get);
            CardMoveReason reason(CardMoveReason::S_REASON_EXTRACTION, player->objectName());
            room->obtainCard(player, dummy, reason, false);
            delete dummy;
        }
        return false;
    }
};

class Kuanshi : public TriggerSkill
{
public:
    Kuanshi(const QString &kuanshi) : TriggerSkill(kuanshi), kuanshi(kuanshi)
    {
        events << EventPhaseStart << EventPhaseChanging;
    }

    int getPriority(TriggerEvent event) const
    {
        if (event == EventPhaseChanging)
            return 6;
        else
            return TriggerSkill::getPriority(event);
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() != Player::Finish) return false;
            ServerPlayer *target = room->askForPlayerChosen(player, room->getAlivePlayers(), objectName(), "@kuanshi-invoke", true, true);
            if (!target) return false;
            room->broadcastSkillInvoke(objectName());
            room->setPlayerMark(target, "&" + kuanshi + "+#" + player->objectName(), 1);
        } else {
            PhaseChangeStruct change = data.value<PhaseChangeStruct>();
            if (change.to == Player::RoundStart) {
                foreach (ServerPlayer *p, room->getAllPlayers()) {
                    if (p->getMark("&" + kuanshi + "+#" + player->objectName()) <= 0) continue;
                    room->setPlayerMark(p, "&" + kuanshi + "+#" + player->objectName(), 0);
                }
            } else if (change.to == Player::Draw) {
                if (kuanshi != "kuanshi" || player->isSkipped(Player::Draw) || player->getMark("kuanshi_skip") <= 0) return false;
                room->sendCompulsoryTriggerLog(player, objectName(), true, true);
                room->setPlayerMark(player, "kuanshi_skip", 0);
                player->skip(Player::Draw);
            }
        }
        return false;
    }
private:
    QString kuanshi;
};

class KuanshiMark : public TriggerSkill
{
public:
    KuanshiMark(const QString &kuanshi) : TriggerSkill("#" + kuanshi + "-mark"), kuanshi(kuanshi)
    {
        events << EventLoseSkill << Death;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventLoseSkill) {
            if (data.toString() != kuanshi) return false;
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (p->getMark("&" + kuanshi + "+#" + player->objectName()) <= 0) continue;
                room->setPlayerMark(p, "&" + kuanshi + "+#" + player->objectName(), 0);
            }
        } else if (event == Death) {
            DeathStruct death = data.value<DeathStruct>();
            if (death.who != player) return false;
            if (!player->hasSkill(kuanshi, true)) return false;
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (p->getMark("&" + kuanshi + "+#" + player->objectName()) <= 0) continue;
                room->setPlayerMark(p, "&" + kuanshi + "+#" + player->objectName(), 0);
            }
        }
        return false;
    }
private:
    QString kuanshi;
};

class KuanshiEffect : public TriggerSkill
{
public:
    KuanshiEffect() : TriggerSkill("#kuanshi-effect")
    {
        events << DamageInflicted;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (damage.damage <= 1) return false;
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->isDead()) continue;
            if (damage.to->isDead() || damage.to->getMark("&kuanshi+#" + p->objectName()) <= 0) continue;
            LogMessage log;
            log.type = damage.from != NULL ? "#KuanshiEffect" : "#KuanshiNoFromEffect";
            log.from = damage.to;
            if (damage.from)
                log.to << damage.from;
            log.arg = "kuanshi";
            log.arg2 = QString::number(damage.damage);
            room->sendLog(log);
            room->notifySkillInvoked(p, "kuanshi");
            room->broadcastSkillInvoke("kuanshi");
            room->setPlayerMark(damage.to, "&kuanshi+#" + p->objectName(), 0);
            room->addPlayerMark(p, "kuanshi_skip");
            return true;
        }
        return false;
    }
};

class TenyearKuanshiEffect : public TriggerSkill
{
public:
    TenyearKuanshiEffect() : TriggerSkill("#tenyearkuanshi-effect")
    {
        events << Damaged;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->isDead()) continue;
            if (damage.to->isDead() || damage.to->getMark("&tenyearkuanshi+#" + p->objectName()) <= 0) continue;
            room->addPlayerMark(damage.to, "tenyearkuanshi_damage-Clear", damage.damage);
            if (damage.to->getMark("tenyearkuanshi_damage-Clear") >= 2) {
                room->setPlayerMark(damage.to, "&tenyearkuanshi+#" + p->objectName(), 0);
                LogMessage log;
                log.type = "#ZhenguEffect";
                log.from = damage.to;
                log.arg = "tenyearkuanshi";
                room->sendLog(log);
                room->notifySkillInvoked(p, "tenyearkuanshi");
                room->broadcastSkillInvoke("tenyearkuanshi");
                room->recover(damage.to, RecoverStruct("tenyearkuanshi", p));
            }
        }
        return false;
    }
};

class Sanwen : public TriggerSkill
{
public:
    Sanwen() : TriggerSkill("sanwen")
    {
        events << CardsMoveOneTime;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (room->getTag("FirstRound").toBool()) return false;
        if (player->getMark("sanwen-Clear") > 0) return false;
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (!move.to || move.to != player || move.to_place != Player::PlaceHand) return false;
        DummyCard *dummy = new DummyCard;
        QList<const Card *> handcards = player->getCards("h");
        if (handcards.isEmpty()) return false;
        QList<int> shows;
        foreach (int id, move.card_ids) {
            const Card *card = Sanguosha->getCard(id);
            if (room->getCardPlace(id) != Player::PlaceHand || room->getCardOwner(id) != player) continue;
            foreach (const Card *c, handcards) {
                if (c->sameNameWith(card) && !move.card_ids.contains(c->getEffectiveId())) {
                    if (!dummy->getSubcards().contains(id))
                        dummy->addSubcard(id);
                    if (!shows.contains(id))
                        shows << id;
                    if (!shows.contains(c->getEffectiveId()))
                        shows << c->getEffectiveId();
                }
            }
        }
        QList<int> subcards = dummy->getSubcards();
        if (dummy->subcardsLength() > 0 && player->askForSkillInvoke(this, IntList2VariantList(subcards))) {
            room->broadcastSkillInvoke(objectName());
            LogMessage log;
            log.type = "$ShowCard";
            log.from = player;
            log.card_str = IntList2StringList(shows).join("+");
            room->sendLog(log);
            room->fillAG(shows);
            room->getThread()->delay();
            room->clearAG();
            room->addPlayerMark(player, "sanwen-Clear");
            room->throwCard(dummy, player, NULL);
            player->drawCards(2 * subcards.length());
        }
        delete dummy;
        return false;
    }
};

class Qiai : public TriggerSkill
{
public:
    Qiai() : TriggerSkill("qiai")
    {
        events << EnterDying;
        frequency = Limited;
        limit_mark = "@qiaiMark";
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (player->getMark("@qiaiMark") <= 0) return false;
        if (!player->askForSkillInvoke(this)) return false;
        room->removePlayerMark(player, "@qiaiMark");
        room->broadcastSkillInvoke(objectName());
        room->doSuperLightbox(player, "qiai");

        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (player->isDead()) return false;
            if (p->isAlive() && !p->isNude()) {
                const Card *card = room->askForCard(p, "..", "qiai-give:" + player->objectName(), QVariant::fromValue(player), Card::MethodNone);
                if (!card)
                    card = p->getCards("he").at(qrand() % p->getCards("he").length());
                CardMoveReason reason(CardMoveReason::S_REASON_GIVE, p->objectName(), player->objectName(), "qiai", QString());
                room->obtainCard(player, card, reason, false);
            }
        }
        return false;
    }
};

DenglouCard::DenglouCard()
{
    will_throw = false;
    handling_method = Card::MethodNone;
}

bool DenglouCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    int id = getSubcards().first();
    const Card *card = Sanguosha->getEngineCard(id);
    if (card->targetFixed())
        return to_select == Self;
    return card->targetFilter(targets, to_select, Self) && !Self->isProhibited(to_select, card, targets);
}

void DenglouCard::onUse(Room *room, CardUseStruct &card_use) const
{
    int id = getSubcards().first();
    const Card *card = Sanguosha->getEngineCard(id);
    if (card->targetFixed()) return;
    foreach (ServerPlayer *p, card_use.to)
        room->setPlayerFlag(p, "denglou_target");
}

class DenglouVS : public OneCardViewAsSkill
{
public:
    DenglouVS() : OneCardViewAsSkill("denglou")
    {
        response_pattern = "@@denglou!";
        frequency = Limited;
        limit_mark = "@denglouMark";
    }

    bool viewFilter(const Card *to_select) const
    {
        QStringList cards = Self->property("denglou_ids").toString().split("+");
        return cards.contains(to_select->toString());
    }

    bool isEnabledAtPlay(const Player *) const
    {
        return false;
    }

    const Card *viewAs(const Card *originalcard) const
    {
        DenglouCard *card = new DenglouCard;
        card->addSubcard(originalcard);
        return card;
    }
};

class Denglou : public PhaseChangeSkill
{
public:
    Denglou() : PhaseChangeSkill("denglou")
    {
        frequency = Limited;
        limit_mark = "@denglouMark";
        view_as_skill = new DenglouVS;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Finish) return false;
        if (!player->isKongcheng() || player->getMark("@denglouMark") <= 0) return false;
        if (!player->askForSkillInvoke(this)) return false;
        room->removePlayerMark(player, "@denglouMark");
        room->broadcastSkillInvoke(objectName());
        room->doSuperLightbox(player, "denglou");

        QList<int> views = room->getNCards(4);
        LogMessage log;
        log.type = "$ViewDrawPile";
        log.from = player;
        log.card_str = IntList2StringList(views).join("+");
        room->sendLog(log, player);

        DummyCard *dummy = new DummyCard;
        foreach (int id, views) {
            if (!Sanguosha->getCard(id)->isKindOf("BasicCard")) {
                dummy->addSubcard(id);
                views.removeOne(id);
            }
        }
        if (dummy->subcardsLength() > 0)
            room->obtainCard(player, dummy, true);
        delete dummy;
        if (views.isEmpty()) return false;

        QList<ServerPlayer *> _player;
        _player.append(player);

        while (!views.isEmpty()) {
            if (player->isDead()) break;
            QList<int> use_ids;

            foreach (int id, views) {
                const Card *card = Sanguosha->getEngineCard(id);
                if (player->isLocked(card)) continue;
                if (card->targetFixed()) {
                    if (card->isAvailable(player)) {
                        use_ids << id;
                    }
                } else {
                    foreach (ServerPlayer *p, room->getAlivePlayers()) {
                        if (player->isProhibited(p, card) || !card->targetFilter(QList<const Player *>(), p, player)) continue;
                        use_ids << id;
                        break;
                    }
                }
            }
            if (use_ids.isEmpty()) break;

            CardsMoveStruct move(views, NULL, player, Player::PlaceTable, Player::PlaceHand,
                CardMoveReason(CardMoveReason::S_REASON_PREVIEW, player->objectName(), objectName(), QString()));
            QList<CardsMoveStruct> moves;
            moves.append(move);
            room->notifyMoveCards(true, moves, false, _player);
            room->notifyMoveCards(false, moves, false, _player);

            room->setPlayerProperty(player, "denglou_ids", IntList2StringList(use_ids).join("+"));

            const Card *c = room->askForUseCard(player, "@@denglou!", "@denglou");

            room->setPlayerProperty(player, "denglou_ids", QString());

            CardsMoveStruct move2(views, player, NULL, Player::PlaceHand, Player::PlaceTable,
                CardMoveReason(CardMoveReason::S_REASON_PREVIEW, player->objectName(), objectName(), QString()));
            QList<CardsMoveStruct> moves2;
            moves2.append(move2);
            room->notifyMoveCards(true, moves2, false, _player);
            room->notifyMoveCards(false, moves2, false, _player);

            QList<ServerPlayer *> tos;
            const Card *use = NULL;

            if (!c) {
                int id = use_ids.at(qrand() & use_ids.length());
                views.removeOne(id);
                use = Sanguosha->getEngineCard(id);
            } else {
                int id = c->getSubcards().first();
                views.removeOne(id);
                use = Sanguosha->getEngineCard(id);
            }

            if (use->targetFixed())
                room->useCard(CardUseStruct(use, player, player));
            else {
                foreach (ServerPlayer *p, room->getAlivePlayers()) {
                    if (p->hasFlag("denglou_target")) {
                        room->setPlayerFlag(p, "-denglou_target");
                        tos << p;
                    }
                }
                if (!tos.isEmpty()) {
                    room->sortByActionOrder(tos);
                    room->useCard(CardUseStruct(use, player, tos), false);
                } else {
                    QList<ServerPlayer *> ava;
                    foreach (ServerPlayer *p, room->getAlivePlayers()) {
                        if (player->isProhibited(p, use) || !use->targetFilter(QList<const Player *>(), p, player)) continue;
                        ava << p;
                    }
                    if (ava.isEmpty()) continue;
                    room->useCard(CardUseStruct(use, player, ava.at(qrand() % ava.length())));
                }
            }
        }

        if (views.isEmpty()) return false;

        DummyCard *new_dummy = new DummyCard(views);
        CardMoveReason reason(CardMoveReason::S_REASON_NATURAL_ENTER, player->objectName(), "denglou", QString());
        room->throwCard(new_dummy, reason, NULL);
        delete new_dummy;
        return false;
    }
};

class Gangzhi : public TriggerSkill
{
public:
    Gangzhi() : TriggerSkill("gangzhi")
    {
        frequency = Compulsory;
        events << Predamage;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        QList<ServerPlayer *> players;
        DamageStruct damage = data.value<DamageStruct>();
        if (damage.to->isDead()) return false;

        if (damage.from && damage.from->isAlive() && damage.from->hasSkill(this) && damage.from != damage.to)
            players << damage.from;
        if (damage.to && damage.to->isAlive() && damage.to->hasSkill(this) && damage.from != damage.to && !players.contains(damage.to))
            players << damage.to;
        if (players.isEmpty()) return false;

        room->sortByActionOrder(players);
        ServerPlayer *player = players.first();
        room->sendCompulsoryTriggerLog(player, objectName(), true, true);
        //room->loseHp(HpLostStruct(damage.to, damage.damage, objectName(), damage.from, damage.ignore_hujia));
        room->loseHp(HpLostStruct(damage.to, damage.damage, objectName(), damage.from));
        return true;
    }
};

class Beizhan : public TriggerSkill
{
public:
    Beizhan() : TriggerSkill("beizhan")
    {
        events << EventPhaseChanging << EventPhaseStart;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseChanging) {
            if (!player->hasSkill(this)) return false;
            PhaseChangeStruct change = data.value<PhaseChangeStruct>();
            if (change.to != Player::NotActive) return false;
            ServerPlayer *target = room->askForPlayerChosen(player, room->getAlivePlayers(), objectName(), "@beizhan-invoke", true, true);
            if (!target) return false;
            room->broadcastSkillInvoke(objectName());

            QStringList names = room->getTag("beizhan_targets").toStringList();
            if (!names.contains(target->objectName())) {
                names << target->objectName();
                room->setTag("beizhan_targets", names);
            }
            room->setPlayerMark(target, "&beizhan", 1);
            int n = qMin(target->getMaxHp(), 5);
            if (target->getHandcardNum() >= n) return false;
            target->drawCards(n - target->getHandcardNum(), objectName());
        } else {
            if (player->getPhase() != Player::RoundStart) return false;
            room->setPlayerMark(player, "&beizhan", 0);
            QStringList names = room->getTag("beizhan_targets").toStringList();
            if (!names.contains(player->objectName())) return false;
            names.removeAll(player->objectName());
            room->setTag("beizhan_targets", names);
            int hand = player->getHandcardNum();
            bool max = true;
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (p != player && p->getHandcardNum() > hand)
                    max = false;
            }
            if (max == false) return false;
            LogMessage log;
            log.type = "#BeizhanEffect";
            log.from = player;
            log.arg = objectName();
            room->sendLog(log);
            room->addPlayerMark(player, "beizhan_pro-Clear");
        }
        return false;
    }
};

class BeizhanPro : public ProhibitSkill
{
public:
    BeizhanPro() : ProhibitSkill("#beizhan-prohibit")
    {
    }

    bool isProhibited(const Player *from, const Player *to, const Card *card, const QList<const Player *> &) const
    {
        return from != to && from->getMark("beizhan_pro-Clear") > 0 && !card->isKindOf("SkillCard");
    }
};

FenglveCard::FenglveCard()
{
    target_fixed = true;
    will_throw = false;
    mute = true;
    handling_method = Card::MethodNone;
}

void FenglveCard::onUse(Room *, CardUseStruct &) const
{
}

class FenglveVS : public ViewAsSkill
{
public:
    FenglveVS() : ViewAsSkill("fenglve")
    {
        expand_pile = "#fenglve";
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        QList<const Card *> hand = Self->getHandcards();
        QList<const Card *> equip = Self->getEquips();
        QList<int> judge = Self->getPile("#fenglve");
        int x = 0;
        if (!hand.isEmpty()) x++;
        if (!equip.isEmpty()) x++;
        if (!judge.isEmpty()) x++;
        if (selected.length() < x) {
            if (selected.isEmpty())
                return true;
            else if (selected.length() == 1) {
                if (hand.contains(selected.first()))
                    return !hand.contains(to_select);
                else if (equip.contains(selected.first()))
                    return !equip.contains(to_select);
                else
                    return !judge.contains(to_select->getEffectiveId());
            } else {
                if (Self->hasCard(selected.first()->getEffectiveId()) && Self->hasCard(selected.last()->getEffectiveId()))
                    return judge.contains(to_select->getEffectiveId());
                else if (hand.contains(selected.first()) && judge.contains(selected.last()->getEffectiveId()))
                    return equip.contains(to_select);
                else if (hand.contains(selected.last()) && judge.contains(selected.first()->getEffectiveId()))
                    return equip.contains(to_select);
                else if (equip.contains(selected.first()) && judge.contains(selected.last()->getEffectiveId()))
                    return hand.contains(to_select);
                else if (equip.contains(selected.last()) && judge.contains(selected.first()->getEffectiveId()))
                    return hand.contains(to_select);
            }
        }
        return false;
    }

    bool isEnabledAtPlay(const Player *) const
    {
        return false;
    }

    bool isEnabledAtResponse(const Player *, const QString &pattern) const
    {
        return pattern == "@@fenglve!";
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (cards.isEmpty())
            return NULL;
        int x = 0;
        if (!Self->isKongcheng()) x++;
        if (!Self->getEquips().isEmpty()) x++;
        if (!Self->getPile("#fenglve").isEmpty()) x++;
        if (cards.length() != x) return NULL;

        FenglveCard *card = new FenglveCard;
        card->addSubcards(cards);
        return card;
    }
};

class Fenglve : public TriggerSkill
{
public:
    Fenglve() : TriggerSkill("fenglve")
    {
        events << EventPhaseStart << Pindian;
        view_as_skill = new FenglveVS;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() != Player::Play) return false;
            QList<ServerPlayer *> targets;
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (!player->canPindian(p)) continue;
                targets << p;
            }
            if (targets.isEmpty()) return false;
            ServerPlayer *target = room->askForPlayerChosen(player, targets, objectName(), "@fenglve-invoke", true, true);
            if (!target) return false;
            room->broadcastSkillInvoke(objectName());
            if (player->pindian(target, objectName())) {
                if (target->isAllNude()) return false;

                QList<int> judge_ids = target->getJudgingAreaID();

                if (!judge_ids.isEmpty())
                    room->notifyMoveToPile(target, judge_ids, objectName(), Player::PlaceDelayedTrick, true);

                const Card *c = room->askForUseCard(target, "@@fenglve!", "@fenglve:" + player->objectName());

                if (!judge_ids.isEmpty())
                    room->notifyMoveToPile(target, judge_ids, objectName(), Player::PlaceDelayedTrick, false);

                DummyCard *dummy = new DummyCard;
                if (!c) {
                    if (!target->isKongcheng())
                        dummy->addSubcard(target->getRandomHandCardId());
                    if (!target->getEquips().isEmpty())
                        dummy->addSubcard(target->getEquips().at(qrand() % target->getEquips().length()));
                    if (!judge_ids.isEmpty())
                        dummy->addSubcard(judge_ids.at(qrand() % judge_ids.length()));
                    if (dummy->subcardsLength() > 0) {
                        CardMoveReason reason(CardMoveReason::S_REASON_GIVE, target->objectName(), player->objectName(), "fenglve", QString());
                        room->obtainCard(player, dummy, reason, false);
                    }
                } else {
                    dummy->addSubcards(c->getSubcards());
                    CardMoveReason reason(CardMoveReason::S_REASON_GIVE, target->objectName(), player->objectName(), "fenglve", QString());
                    room->obtainCard(player, dummy, reason, false);
                }
                delete dummy;
            } else {
                if (player->isNude()) return false;
                const Card *card = room->askForExchange(player, objectName(), 1, 1, true, "fenglve-give:" + target->objectName());
                CardMoveReason reason(CardMoveReason::S_REASON_GIVE, player->objectName(), target->objectName(), "fenglve", QString());
                room->obtainCard(target, card, reason, false);
            }
        } else {
            PindianStruct *pindian = data.value<PindianStruct *>();
            if (pindian->reason != objectName()) return false;
            /*const Card *card = NULL;
            ServerPlayer *target = NULL;
            if (pindian->from == player) {
                card = pindian->from_card;
                target = pindian->to;
            } else if (pindian->to == player) {
                card = pindian->to_card;
                target = pindian->from;
            }
            if (!card || !target || target->isDead()) return false;*/
            if (pindian->from != player) return false;
            if (pindian->to->isDead() || !room->CardInTable(pindian->from_card)) return false;
            if (!player->askForSkillInvoke(this, QString("fenglve_invoke:%1::%2").arg(pindian->to->objectName()).arg(pindian->from_card->objectName())))
                return false;
            room->broadcastSkillInvoke(objectName());
            room->obtainCard(pindian->to, pindian->from_card, true);
        }
        return false;
    }
};

MoushiCard::MoushiCard()
{
    will_throw = false;
    handling_method = Card::MethodNone;
}

void MoushiCard::onEffect(CardEffectStruct &effect) const
{
    if (effect.from->isDead() || effect.to->isDead()) return;
    Room *room = effect.from->getRoom();
    QStringList names = effect.to->property("moushi_from").toStringList();
    if (!names.contains(effect.from->objectName())) {
        names << effect.from->objectName();
        room->setPlayerProperty(effect.to, "moushi_from", names);
    }
    room->setPlayerMark(effect.to, "&moushi", 1);
    CardMoveReason reason(CardMoveReason::S_REASON_GIVE, effect.from->objectName(), effect.to->objectName(), "moushi", QString());
    room->obtainCard(effect.to, this, reason, false);
}

class MoushiVS : public OneCardViewAsSkill
{
public:
    MoushiVS() :OneCardViewAsSkill("moushi")
    {
        filter_pattern = ".|.|.|hand";
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("MoushiCard");
    }

    const Card *viewAs(const Card *originalCard) const
    {
        MoushiCard *c = new MoushiCard;
        c->addSubcard(originalCard);
        return c;
    }
};

class Moushi : public TriggerSkill
{
public:
    Moushi() : TriggerSkill("moushi")
    {
        events << EventPhaseChanging << Death << Damage;
        view_as_skill = new MoushiVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        ServerPlayer *current = room->getCurrent();
        if (event == EventPhaseChanging) {
            if (!current || current != player) return false;
            PhaseChangeStruct change = data.value<PhaseChangeStruct>();
            if (change.from != Player::Play) return false;
            room->setPlayerProperty(player, "moushi_from", QStringList());
            room->setPlayerMark(player, "&moushi", 0);
        } else if (event == Damage) {
            if (player->isDead() || !current || current != player || player->getPhase() != Player::Play) return false;
            QStringList names = player->property("moushi_from").toStringList();
            if (names.isEmpty()) return false;

            DamageStruct damage = data.value<DamageStruct>();
            if (player->getMark("moushi_" + damage.to->objectName() + "-Clear") > 0) return false;
            room->addPlayerMark(player, "moushi_" + damage.to->objectName() + "-Clear");

            QList<ServerPlayer *> xunchens;
            foreach (QString str, names) {
                ServerPlayer *xunchen = room->findPlayerByObjectName(str);
                if (xunchen && xunchen->isAlive() && xunchen->hasSkill(this))
                    xunchens << xunchen;
            }
            if (xunchens.isEmpty()) return false;

            room->sortByActionOrder(xunchens);
            foreach (ServerPlayer *p, xunchens) {
                if (p->isAlive() && p->hasSkill(this)) {
                    room->sendCompulsoryTriggerLog(p, objectName(), true, true);
                    p->drawCards(1, objectName());
                }
            }
        } else {
            DeathStruct death = data.value<DeathStruct>();
            room->setPlayerProperty(death.who, "moushi_from", QStringList());
            room->setPlayerMark(death.who, "&moushi", 0);
        }
        return false;
    }
};

class Weicheng : public TriggerSkill
{
public:
    Weicheng() : TriggerSkill("weicheng")
    {
        events << CardsMoveOneTime;
        frequency = Frequent;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (!move.from || move.from != player || !move.to || move.to == player || player->isDead()) return false;
        if (!move.from_places.contains(Player::PlaceHand) || move.to_place != Player::PlaceHand) return false;
        if (player->getHandcardNum() >= player->getHp()) return false;
        if (!player->askForSkillInvoke(this)) return false;
        room->broadcastSkillInvoke(objectName());
        player->drawCards(1, objectName());
        return false;
    }
};

DaoshuCard::DaoshuCard()
{
}

bool DaoshuCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *) const
{
    return targets.isEmpty() && !to_select->isKongcheng();
}

void DaoshuCard::onEffect(CardEffectStruct &effect) const
{
    Room *room = effect.from->getRoom();
    Card::Suit suit = room->askForSuit(effect.from, "daoshu");

    LogMessage log;
    log.type = "#ChooseSuit";
    log.from = effect.from;
    log.arg = Card::Suit2String(suit);
    room->sendLog(log);

    if (effect.to->isKongcheng()) return;
    int id = room->askForCardChosen(effect.from, effect.to, "h", "daoshu");
    CardMoveReason reason(CardMoveReason::S_REASON_EXTRACTION, effect.from->objectName());
    const Card *card = Sanguosha->getCard(id);
    room->obtainCard(effect.from, card, reason, true);

    if (effect.from->isDead() || effect.to->isDead()) return;
    if (card->getSuit() == suit) {
        room->damage(DamageStruct("daoshu", effect.from, effect.to));
        int times = effect.from->usedTimes("DaoshuCard");
        if (times > 0)
            room->addPlayerHistory(effect.from, "DaoshuCard", -times);
    } else {
        QList<const Card *> cards;
        foreach (const Card *c, effect.from->getCards("h")) {
            if (c->getSuit() != card->getSuit()) {
                cards << c;
            }
        }
        if (cards.isEmpty())
            room->showAllCards(effect.from);
        else {
            QStringList data;
            data << effect.to->objectName() << card->getSuitString();
            const Card *give = room->askForCard(effect.from, ".|^" + card->getSuitString() + "|.|hand!", "daoshu-give:" + effect.to->objectName(),
                                                data, Card::MethodNone);

            if (!give)
                give = cards.at(qrand() % cards.length());

            CardMoveReason reason(CardMoveReason::S_REASON_GIVE, effect.from->objectName(), effect.to->objectName(), "daoshu", QString());
            room->obtainCard(effect.to, give, reason, true);
        }
    }
}

class Daoshu : public ZeroCardViewAsSkill
{
public:
    Daoshu() : ZeroCardViewAsSkill("daoshu")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("DaoshuCard");
    }

    const Card *viewAs() const
    {
        DaoshuCard *card = new DaoshuCard;
        return card;
    }
};

class Bizheng : public TriggerSkill
{
public:
    Bizheng() : TriggerSkill("bizheng")
    {
        events << EventPhaseEnd;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (player->getPhase() != Player::Draw) return false;
        ServerPlayer *target = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@bizheng-invoke", true, true);
        if (!target) return false;
        room->broadcastSkillInvoke(objectName());
        target->drawCards(2, objectName());
        QList<ServerPlayer *> players;
        players << player << target;
        room->sortByActionOrder(players);
        foreach (ServerPlayer *p, players) {
            if (p->isAlive() && p->getHandcardNum() > p->getMaxHp()) {
                room->askForDiscard(p, objectName(), 2, 2, false, true);
            }
        }
        return false;
    }
};

class YidianVS : public ZeroCardViewAsSkill
{
public:
    YidianVS() : ZeroCardViewAsSkill("yidian")
    {
        response_pattern = "@@yidian";
    }

    bool isEnabledAtPlay(const Player *) const
    {
        return false;
    }

    const Card *viewAs() const
    {
        return new ExtraCollateralCard;
    }
};

class Yidian : public TriggerSkill
{
public:
    Yidian() : TriggerSkill("yidian")
    {
        events << PreCardUsed;
        view_as_skill = new YidianVS;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isNDTrick() && !use.card->isKindOf("BasicCard")) return false;

        room->setCardFlag(use.card, "yidian_distance");
        QList<ServerPlayer *> ava;
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            if (use.card->isKindOf("AOE") && p == use.from) continue;
            if (use.to.contains(p) || room->isProhibited(use.from, p, use.card)) continue;
            if (use.card->targetFixed())
                ava << p;
            else {
                if (use.card->targetFilter(QList<const Player *>(), p, use.from))
                    ava << p;
            }
        }
        room->setCardFlag(use.card, "-yidian_distance");
        if (ava.isEmpty()) return false;

        QString name = use.card->objectName();
        if (use.card->isKindOf("Slash"))
            name = "slash";
        bool has = false;
        foreach (int id, room->getDiscardPile()) {
            const Card *card = Sanguosha->getCard(id);
            QString card_name = card->objectName();
            if (card->isKindOf("Slash"))
                card_name = "slash";
            if (card_name == name) {
                has = true;
                break;
            }
        }
        if (has) return false;
        ServerPlayer *target = NULL;
        if (!use.card->isKindOf("Collateral")) {
            player->tag["YidianData"] = data;
            target = room->askForPlayerChosen(player, ava, objectName(), "@yidian-invoke:" + name, true);
            player->tag.remove("YidianData");
        } else {
			QStringList tos;
			tos.append(use.card->toString());
			foreach (ServerPlayer *t, use.to)
				tos.append(t->objectName());
			room->setPlayerProperty(player, "extra_collateral", tos.join("+"));
            room->askForUseCard(player, "@@yidian", "@yidian:" + name);
            room->setPlayerProperty(player, "extra_collateral", QString());
			target = player->tag["ExtraCollateralTarget"].value<ServerPlayer *>();
			player->tag.remove("ExtraCollateralTarget");
        }
        if (!target) return false;
        LogMessage log;
        log.type = "#QiaoshuiAdd";
        log.from = player;
        log.to << target;
        log.card_str = use.card->toString();
        log.arg = "yidian";
        room->sendLog(log);
        room->doAnimate(QSanProtocol::S_ANIMATE_INDICATE, player->objectName(), target->objectName());
        room->notifySkillInvoked(player, objectName());
        room->broadcastSkillInvoke(objectName());
        use.to.append(target);
        room->sortByActionOrder(use.to);
        if (use.card->isKindOf("Collateral")) {
            ServerPlayer *victim = target->tag["collateralVictim"].value<ServerPlayer *>();
            if (victim) {
                LogMessage log;
                log.type = "#CollateralSlash";
                log.from = player;
                log.to << victim;
                room->sendLog(log);
                room->doAnimate(QSanProtocol::S_ANIMATE_INDICATE, target->objectName(), victim->objectName());
            }
        }
        data = QVariant::fromValue(use);
        return false;
    }
};

class YidianTargetMod : public TargetModSkill
{
public:
    YidianTargetMod() : TargetModSkill("#yidian-target")
    {
        frequency = NotFrequent;
        pattern = ".";
    }

    int getDistanceLimit(const Player *, const Card *card, const Player *) const
    {
        if (card->hasFlag("yidian_distance") && (card->isNDTrick() || card->isKindOf("BasicCard")))
            return 1000;
        else
            return 0;
    }
};

TunanCard::TunanCard()
{
}

void TunanCard::onEffect(CardEffectStruct &effect) const
{
    Room *room = effect.from->getRoom();
    QList<int> ids = room->getNCards(1, false);
    room->returnToTopDrawPile(ids);

    LogMessage log;
    log.type = "$ViewDrawPile";
    log.from = effect.to;
    log.arg = QString::number(1);
    log.card_str = IntList2StringList(ids).join("+");
    room->sendLog(log, effect.to);

    room->fillAG(ids, effect.to);
    room->askForAG(effect.to, ids, true, "tunan");

    QStringList choices;
    QList<ServerPlayer *> players, slash_to;
    const Card *card = Sanguosha->getCard(ids.first());
    card->setFlags("tunan_distance");
    if (effect.to->canUse(card))
        choices << "use";
    card->setFlags("-tunan_distance");

    Slash *slash = new Slash(card->getSuit(), card->getNumber());
    slash->addSubcard(card);
    slash->setSkillName("_tunan");
    slash->deleteLater();

    foreach (ServerPlayer *p, room->getAlivePlayers()) {
        if (effect.to->canSlash(p, slash, true))
            slash_to << p;
    }
    if (!slash_to.isEmpty())
        choices << "slash";

    if (choices.isEmpty()) {
        room->clearAG(effect.to);
        return;
    }

    QString choice = room->askForChoice(effect.to, "tunan", choices.join("+"), QVariant::fromValue(card));
    room->clearAG(effect.to);
    room->addPlayerMark(effect.to, "tunan_id-PlayClear", ids.first() + 1);

    ServerPlayer *target = NULL;
    if (choice == "use") {
        if (card->targetFixed())
            room->useCard(CardUseStruct(card, effect.to, effect.to), false);
        else {
            if (!room->askForUseCard(effect.to, "@@tunan1!", "@tunan1:" + card->objectName(), 1)) {
                if (card->targetFixed())
                    target = effect.to;
                else
                    target = players.at(qrand() % players.length());

                if (target != NULL) {
                    if (card->isKindOf("Collateral")) {
                        QList<ServerPlayer *> victims;
                        foreach (ServerPlayer *p, room->getOtherPlayers(target)) {
                            if (target->canSlash(p, NULL, true))
                                victims << p;
                        }
                        Q_ASSERT(!victims.isEmpty());
                        target->tag["collateralVictim"] = QVariant::fromValue((victims.at(qrand() % victims.length())));
                    }
                    room->useCard(CardUseStruct(card, effect.to, target), false);
                }
            }
        }
    } else {
        if (!room->askForUseCard(effect.to, "@@tunan2!", "@tunan2", 2)) {
            target = slash_to.at(qrand() % slash_to.length());
            if (target != NULL)
                room->useCard(CardUseStruct(slash, effect.to, target), false);
        }
    }
    if (card->hasFlag("tunan_distance"))
        card->setFlags("-tunan_distance");
    room->setPlayerMark(effect.to, "tunan_id-PlayClear", 0);
}

class Tunan : public ZeroCardViewAsSkill
{
public:
    Tunan() : ZeroCardViewAsSkill("tunan")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("TunanCard");
    }

    bool isEnabledAtResponse(const Player *, const QString &pattern) const
    {
        return pattern == "@@tunan1!" || pattern == "@@tunan2!";
    }

    const Card *viewAs() const
    {
        QString pattern = Sanguosha->currentRoomState()->getCurrentCardUsePattern();
        if (pattern == "@@tunan1!") {
            int id = Self->getMark("tunan_id-PlayClear") - 1;
            if (id < 0) return NULL;
            const Card *card = Sanguosha->getEngineCard(id);
            card->setFlags("tunan_distance");
            return card;
        } else if (pattern == "@@tunan2!") {
            int id = Self->getMark("tunan_id-PlayClear") - 1;
            if (id < 0) return NULL;
            const Card *card = Sanguosha->getEngineCard(id);
            Slash *slash = new Slash(card->getSuit(), card->getNumber());
            slash->addSubcard(card);
            slash->setSkillName("_tunan");
            return slash;
        } else
            return new TunanCard;
    }
};

class TunanTargetMod : public TargetModSkill
{
public:
    TunanTargetMod() : TargetModSkill("#tunan-target")
    {
        frequency = NotFrequent;
        pattern = ".";
    }

    int getDistanceLimit(const Player *, const Card *card, const Player *) const
    {
        if (card->hasFlag("tunan_distance"))
            return 1000;
        else
            return 0;
    }
};

class Bijing : public TriggerSkill
{
public:
    Bijing() : TriggerSkill("bijing")
    {
        events << EventPhaseStart << CardsMoveOneTime << EventLoseSkill;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() == Player::Finish && player->hasSkill(this)) {
                if (player->isKongcheng()) return false;
                const Card *card = room->askForCard(player, ".|.|.|hand", "bijing-invoke", data, Card::MethodNone);
                if (!card) return false;
                LogMessage log;
                log.type = "#InvokeSkill";
                log.from = player;
                log.arg = objectName();
                room->sendLog(log);
                room->notifySkillInvoked(player, objectName());
                player->peiyin(this);

                int id = card->getSubcards().first();
                if (!player->handCards().contains(id)) return false;
                QVariantList bijing = player->tag["BijingIds"].toList();
                if (!bijing.contains(QVariant(id))) {
                    bijing << id;
                    room->setCardTip(id, objectName());
                }
                player->tag["BijingIds"] = bijing;
            } else if (player->getPhase() == Player::Start && player->hasSkill(this)) {
                QVariantList bijing = player->tag["BijingIds"].toList();
                QList<int> ids = VariantList2IntList(bijing);
                player->tag.remove("BijingIds");
                if (ids.isEmpty()) return false;

                DummyCard *dummy = new DummyCard();
                foreach (int id, player->handCards()) {
                    if (!ids.contains(id)) continue;
                    room->setCardTip(id, "-bijing");
                    if (player->canDiscard(player, id))
                        dummy->addSubcard(id);
                }
                if (dummy->subcardsLength() > 0) {
                    room->sendCompulsoryTriggerLog(player, objectName(), true, true);
                    room->throwCard(dummy, player, NULL);
                }
                delete dummy;
            } else if (player->getPhase() == Player::Discard) {
                int n = player->getMark("bijing_lose-Clear");
                if (n <= 0) return false;
                room->setPlayerMark(player, "bijing_lose-Clear", 0);
                QList<ServerPlayer *> losers;
                foreach (ServerPlayer *p, room->getAlivePlayers()) {
                    if (p->hasSkill(this)) {
                        int n = p->getMark("bijing_lose_from-Clear");
                        if (n > 0) {
                            for (int i = 0; i < n; i++) {
                                losers << p;
                            }
                            room->setPlayerMark(p, "bijing_lose_from-Clear", 0);
                        }
                    }
                }
                if (losers.isEmpty()) return false;

                int num = qMin(n, losers.length());
                for (int i = 0; i < num; i++) {
                    if (player->isDead()) return false;
                    foreach (ServerPlayer *p, losers) {
                        if (p->isDead() || !p->hasSkill(this))
                            losers.removeOne(p);
                    }
                    if (losers.isEmpty()) return false;
                    if (player->isNude()) {
                        LogMessage log;
                        log.type = "#BijingKongcheng";
                        log.from = losers.first();
                        log.to << player;
                        log.arg = objectName();
                        room->sendLog(log);
                        room->notifySkillInvoked(losers.first(), objectName());
                        room->broadcastSkillInvoke(objectName());
                        return false;
                    }
                    room->sendCompulsoryTriggerLog(losers.first(), objectName(), true, true);
                    losers.removeFirst();
                    room->askForDiscard(player, objectName(), 2, 2, false, true);
                    if (!player->canDiscard(player, "he")) return false;
                }
          }
        } else if (event == EventLoseSkill) {
            if (data.toString() != objectName()) return false;
            player->tag.remove("BijingIds");
        } else {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.from == player && player->hasSkill(this) && !player->hasFlag("CurrentPlayer")
				&& move.from_places.contains(Player::PlaceHand)) {
                ServerPlayer *current = room->getCurrent();
                if (!current || current->isDead()) return false;
                QVariantList bijing = player->tag["BijingIds"].toList();
                QList<int> ids = VariantList2IntList(bijing);
                foreach (int id, move.card_ids) {
                    if (ids.contains(id)) {
                        ids.removeOne(id);
                        room->addPlayerMark(player, "bijing_lose_from-Clear");
                        room->addPlayerMark(current, "bijing_lose-Clear");
                    }
                }
                QVariantList new_bijing = IntList2VariantList(ids);
                player->tag["BijingIds"] = new_bijing;
            }
        }
        return false;
    }
};

class Guanchao : public TriggerSkill
{
public:
    Guanchao() : TriggerSkill("guanchao")
    {
        events << EventPhaseStart << CardUsed << EventPhaseChanging;
        frequency = Frequent;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseStart) {
            if (player->getPhase() != Player::Play) return false;
            if (!player->askForSkillInvoke(this)) return false;
            room->broadcastSkillInvoke(objectName());
            QString choice = room->askForChoice(player, objectName(), "up+down");
            LogMessage log;
            log.type = "#FumianFirstChoice";
            log.from = player;
            log.arg = "guanchao:" + choice;
            room->sendLog(log);
            room->setPlayerFlag(player, "guanchao_" + choice);
            room->setPlayerMark(player, "guanchao-PlayClear", -1); //避免第一张使用的牌点数为0的问�?
        } else if (event == EventPhaseChanging) {
            PhaseChangeStruct change = data.value<PhaseChangeStruct>();
            if (change.from != Player::Play) return false;
            if (player->hasFlag("guanchao_up"))
                room->setPlayerFlag(player, "-guanchao_up");
            if (player->hasFlag("guanchao_down"))
                room->setPlayerFlag(player, "-guanchao_down");
        } else {
            const Card *card = NULL;
            if (event == CardUsed){
                CardUseStruct use = data.value<CardUseStruct>();
                if (use.card->isKindOf("SkillCard")) return false;
                card = use.card;
			}
            if (!card) return false;

            int mark = player->getMark("guanchao-PlayClear");
            int num = card->getNumber();
            if (mark < 0) {
                room->setPlayerMark(player, "guanchao-PlayClear", num);
                return false;
            }

            if (player->hasFlag("guanchao_up")) {
                if (num > mark) {
                    room->setPlayerMark(player, "guanchao-PlayClear", num);
                    room->sendCompulsoryTriggerLog(player, objectName(), true, true);
                    player->drawCards(1, objectName());
                } else {
                    room->setPlayerFlag(player, "-guanchao_up");
                }
            } else if (player->hasFlag("guanchao_down")) {
                if (num < mark) {
                    room->setPlayerMark(player, "guanchao-PlayClear", num);
                    room->sendCompulsoryTriggerLog(player, objectName(), true, true);
                    player->drawCards(1, objectName());
                } else {
                    room->setPlayerFlag(player, "-guanchao_down");
                }
            }
        }
        return false;
    }
};

class Xunxian : public TriggerSkill
{
public:
    Xunxian() : TriggerSkill("xunxian")
    {
        events << BeforeCardsMove;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        if (!room->hasCurrent()) return false;
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (move.to_place != Player::DiscardPile) return false;
        if ((move.from_places.contains(Player::PlaceTable) && (move.reason.m_reason == CardMoveReason::S_REASON_USE ||
             move.reason.m_reason == CardMoveReason::S_REASON_LETUSE)) || move.reason.m_reason == CardMoveReason::S_REASON_RESPONSE) {
            const Card *card = move.reason.m_extraData.value<const Card *>();
            if (!card || card->isKindOf("SkillCard")) return false;
            ServerPlayer *from = room->findPlayerByObjectName(move.reason.m_playerId);
            if (!from || from->isDead() || !from->hasSkill(this)) return false;
            if (from->getMark("xunxian-Clear") > 0 || (room->getCurrent() && room->getCurrent() == from)) return false;
            if (move.reason.m_reason == CardMoveReason::S_REASON_USE || move.reason.m_reason == CardMoveReason::S_REASON_LETUSE) {
                if (!room->CardInPlace(card, Player::PlaceTable)) return false;
            }

            QList<ServerPlayer *> targets;
            foreach (ServerPlayer *p, room->getOtherPlayers(from)) {
                if (p->getHandcardNum() > from->getHandcardNum())
                    targets << p;
            }
            if (targets.isEmpty()) return false;
            ServerPlayer *target = room->askForPlayerChosen(from, targets, objectName(), "@xunxian-give:" + card->objectName(), true, true);
            if (!target) return false;
            room->broadcastSkillInvoke(objectName());
            room->addPlayerMark(from, "xunxian-Clear");
            CardMoveReason reason(CardMoveReason::S_REASON_GIVE, from->objectName(), target->objectName(), "xunxian", QString());
            room->obtainCard(target, card, reason, true);

            QList<int> ids;
            if (card->isVirtualCard())
                ids = card->getSubcards();
            else
                ids << card->getEffectiveId();
            move.removeCardIds(ids);
            data = QVariant::fromValue(move);
        }
        return false;
    }
};

class Guanwei : public TriggerSkill
{
public:
    Guanwei() : TriggerSkill("guanwei")
    {
        events << EventPhaseEnd << CardFinished << EventPhaseChanging;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    int getPriority(TriggerEvent) const
    {
        return 0;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseEnd) {
            if (player->getPhase() != Player::Play) return false;
            foreach (ServerPlayer *p, room->findPlayersBySkillName(objectName())) {
                if (player->isDead()) return false;
                if (player->getMark("guanwei_disable-Clear") > 0 || player->getMark("guanwei_num-Clear") < 2) return false;
                if (p->isDead() || !p->hasSkill(this) || p->getMark("guanwei_used-Clear") > 0 || !p->canDiscard(p, "he")) continue;
                const Card *card = room->askForCard(p, "..", "guanwei-invoke:" + player->objectName(), QVariant::fromValue(player), objectName());
                if (!card) continue;
                room->broadcastSkillInvoke(objectName());
                room->addPlayerMark(p, "guanwei_used-Clear");
                player->drawCards(2, objectName());
                if (player->isDead()) return false;

                room->addPlayerHistory(player, ".");
                foreach (ServerPlayer *p, room->getAllPlayers(true)) {
                    foreach (QString mark, p->getMarkNames()) {
                        if (mark.endsWith("-PlayClear") && p->getMark(mark) > 0)
                            room->setPlayerMark(p, mark, 0);
                    }
                }

                RoomThread *thread = room->getThread();
                if (!thread->trigger(EventPhaseStart, room, player)) {
                    thread->trigger(EventPhaseProceeding, room, player);
                }
                thread->trigger(EventPhaseEnd, room, player);
            }
        } else if (event == EventPhaseChanging) {
            PhaseChangeStruct change = data.value<PhaseChangeStruct>();
            if (change.to != Player::NotActive) return false;
            room->setPlayerProperty(player, "guanwei_used_suit", QString());
        } else {
            if (player->isDead()) return false;
            //if (player->getPhase() == Player::NotActive) return false;
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->isKindOf("SkillCard")) return false;
            room->addPlayerMark(player, "guanwei_num-Clear");
            QString suit = use.card->getSuitString();
            QString used_suit = player->property("guanwei_used_suit").toString();
            if (used_suit != QString() && used_suit != suit)
                room->addPlayerMark(player, "guanwei_disable-Clear");
            else if (used_suit == QString())
                room->setPlayerProperty(player, "guanwei_used_suit", suit);
        }
        return false;
    }
};

class Gongqing : public TriggerSkill
{
public:
    Gongqing() : TriggerSkill("gongqing")
    {
        events << DamageInflicted;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (!damage.from || damage.from->isDead()) return false;
        int n = damage.from->getAttackRange();
        if (n == 3) return false;

        LogMessage log;
        log.from = player;
        log.to << damage.from;
        log.arg = QString::number(damage.damage);
        if (n < 3) {
            if (damage.damage <= 1) return false;
            log.type = "#GongqingReduce";
            log.arg2 = QString::number(1);
            room->sendLog(log);
            room->notifySkillInvoked(player, objectName());
            room->broadcastSkillInvoke(objectName());
            damage.damage = 1;
        } else {
            log.type = "#GongqingAdd";
            log.arg2 = QString::number(++damage.damage);
            room->sendLog(log);
            room->notifySkillInvoked(player, objectName());
            room->broadcastSkillInvoke(objectName());
        }
        data = QVariant::fromValue(damage);
        return false;
    }
};

QuxiCard::QuxiCard()
{
    mute = true;
}

bool QuxiCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    if (to_select == Self || targets.length() >= 2) return false;

    QString pattern = Sanguosha->getCurrentCardUsePattern();
    if (!pattern.startsWith("@@quxi")) return false;
    if (pattern.endsWith("1")) {
        if (targets.isEmpty()) return true;
        if (targets.length() == 1)
            return to_select->getHandcardNum() != targets.first()->getHandcardNum();
    } else if (pattern.endsWith("2")) {
        if (!targets.isEmpty()) {
            if (targets.first()->getMark("&quxifeng") > 0 || targets.first()->getMark("&quxiqian") > 0)
                return true;
            else
                return false;
        }
        QString death_name = Self->property("QuxiDeathPlayer").toString();
        //const Player *death = Self->findChild<const Player *>(death_name);  �Ҳ���death
        const Player *death = NULL;
        foreach (const Player *p, Self->getSiblings()) {
            if (p->objectName() == death_name) {
                death = p;
                break;
            }
        }
        if (death) {
            if (death->getMark("&quxifeng") > 0 || death->getMark("&quxiqian") > 0)
                return true;
            else
                return to_select->getMark("&quxifeng") > 0 || to_select->getMark("&quxiqian") > 0;
        } else if (!death)
            return to_select->getMark("&quxifeng") > 0 || to_select->getMark("&quxiqian") > 0;
    } else if (pattern.endsWith("3")) {
        if (targets.isEmpty())
            return to_select->getMark("&quxifeng") > 0 || to_select->getMark("&quxiqian") > 0;
        else
            return true;
    }
    return false;
}

bool QuxiCard::targetsFeasible(const QList<const Player *> &targets, const Player *) const
{
    QString pattern = Sanguosha->getCurrentCardUsePattern();
    if (!pattern.startsWith("@@quxi")) return false;
    if (!pattern.endsWith("2"))
        return targets.length() == 2;
    else
        return targets.length() >= 1;
}

void QuxiCard::onUse(Room *room, CardUseStruct &card_use) const
{
    QString pattern = Sanguosha->getCurrentCardUsePattern();
    if (!pattern.startsWith("@@quxi")) return;
    if (pattern.endsWith("1"))
        SkillCard::onUse(room, card_use);
    else {
        CardUseStruct use = card_use;
        QVariant data = QVariant::fromValue(use);
        RoomThread *thread = room->getThread();

        thread->trigger(PreCardUsed, room, card_use.from, data);
        use = data.value<CardUseStruct>();

        room->broadcastSkillInvoke("quxi");

        LogMessage log;
        log.from = card_use.from;
        log.to << card_use.to;
        log.type = "#UseCard";
        log.card_str = toString();
        room->sendLog(log);

        thread->trigger(CardUsed, room, card_use.from, data);
        use = data.value<CardUseStruct>();
        thread->trigger(CardFinished, room, card_use.from, data);
    }
}

void QuxiCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const
{
    QString pattern = Sanguosha->getCurrentCardUsePattern();
    if (!pattern.startsWith("@@quxi")) return;

    if (pattern.endsWith("1")) {
        ServerPlayer *more, *less;
        if (targets.first()->getHandcardNum() > targets.last()->getHandcardNum()) {
            more = targets.first();
            less = targets.last();
        } else {
            more = targets.last();
            less = targets.first();
        }
        if (more->isNude()) return;
        int id = room->askForCardChosen(less, more, "he", "quxi");
        CardMoveReason reason(CardMoveReason::S_REASON_EXTRACTION, less->objectName());
        room->obtainCard(less, Sanguosha->getCard(id), reason, room->getCardPlace(id) != Player::PlaceHand);
        if (less->isAlive())
            less->gainMark("&quxifeng");
        if (more->isAlive())
            more->gainMark("&quxiqian");
    } else {
        ServerPlayer *first = NULL, *last = NULL;
        QStringList choices;
        if (targets.length() == 1 && pattern.endsWith("2")) {
            QString death_name = source->property("QuxiDeathPlayer").toString();
            ServerPlayer *death = room->findChild<ServerPlayer *>(death_name);
            if (!death) return;
            first = death;
            last = targets.first();
        } else if (targets.length() >= 2) {
            first = targets.first();
            last = targets.last();
        }
        if (!first || !last) return;

        if (first->getMark("&quxifeng") > 0)
            choices << "feng";
        if (first->getMark("&quxiqian") > 0)
            choices << "qian";
        if (choices.isEmpty()) return;

        QString mark, choice = room->askForChoice(source, "quxi", choices.join("+"), QVariant::fromValue(first));
        mark = "&quxi" + choice;
        int num = first->getMark(mark);
        first->loseAllMarks(mark);
        last->gainMark(mark, num);
    }
}

class QuxiVS : public ZeroCardViewAsSkill
{
public:
    QuxiVS() : ZeroCardViewAsSkill("quxi")
    {
    }

    bool isEnabledAtPlay(const Player *) const
    {
        return false;
    }

    bool isEnabledAtResponse(const Player *, const QString &pattern) const
    {
        return pattern.startsWith("@@quxi");
    }

    const Card *viewAs() const
    {
        return new QuxiCard;
    }
};


class Quxi : public TriggerSkill
{
public:
    Quxi() : TriggerSkill("quxi")
    {
        events << EventPhaseEnd << Death << RoundStart;
        view_as_skill = new QuxiVS;
        frequency = Limited;
        limit_mark = "@quxiMark";
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventPhaseEnd) {
            if (player->getPhase() != Player::Play || player->getMark("@quxiMark") <= 0 || player->isSkipped(Player::Discard)) return false;
            if (!player->askForSkillInvoke(this)) return false;
            room->broadcastSkillInvoke(objectName());
            room->doSuperLightbox(player, "quxi");
            room->removePlayerMark(player, "@quxiMark");

            player->skip(Player::Discard);
            if (player->faceUp())
                player->turnOver();
            if (player->isDead() || room->alivePlayerCount() <= 2) return false;
            if (room->askForUseCard(player, "@@quxi1", "@quxi1", 1, Card::MethodNone)) return false;

            QList<ServerPlayer *> a_list;
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                int hand = p->getHandcardNum();
                foreach (ServerPlayer *pp, room->getOtherPlayers(player)) {
                    if (pp == p || pp->getHandcardNum() == hand) continue;
                    a_list << p;
                    break;
                }
            }
            if (a_list.isEmpty()) return false;
            ServerPlayer *a = a_list.at(qrand() % a_list.length());
            int hand = a->getHandcardNum();

            QList<ServerPlayer *> b_list;
            foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                if (p == a || p->getHandcardNum() == hand) continue;
                b_list << p;
            }
            if (b_list.isEmpty()) return false;
            ServerPlayer *b = b_list.at(qrand() % b_list.length());

            ServerPlayer *more, *less;
            if (a->getHandcardNum() > b->getHandcardNum()) {
                more = a;
                less = b;
            } else {
                more = b;
                less = a;
            }

            QList<ServerPlayer *> tos;
            tos << a << b;
            room->sortByActionOrder(tos);
            LogMessage log;
            log.from = player;
            log.to << tos;
            log.type = "#ChoosePlayerWithSkill";
            log.arg = objectName();
            room->sendLog(log);
            foreach (ServerPlayer *p, tos)
                room->doAnimate(1, player->objectName(), p->objectName());

            if (more->isNude()) return false;
            int id = room->askForCardChosen(less, more, "he", objectName());
            CardMoveReason reason(CardMoveReason::S_REASON_EXTRACTION, less->objectName());
            room->obtainCard(less, Sanguosha->getCard(id), reason, room->getCardPlace(id) != Player::PlaceHand);
            if (less->isAlive())
                less->gainMark("&quxifeng");
            if (more->isAlive())
                more->gainMark("&quxiqian");
        } else if (event == RoundStart) {
            if (room->alivePlayerCount() < 3) return false;
            bool can_transfer = false;
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (p->getMark("&quxifeng") > 0 || p->getMark("&quxiqian") > 0) {
                    can_transfer = true;
                    break;
                }
            }
            if (!can_transfer) return false;
            room->askForUseCard(player, "@@quxi3", "@quxi3", 3, Card::MethodNone);
        } else {
            if (room->alivePlayerCount() < 2) return false;
            DeathStruct death = data.value<DeathStruct>();
            if (death.who == player) return false;
            bool can_transfer = false;
            foreach (ServerPlayer *p, room->getAllPlayers(true)) {
                if (p->getMark("&quxifeng") > 0 || p->getMark("&quxiqian") > 0) {
                    can_transfer = true;
                    break;
                }
            }
            if (!can_transfer) return false;
            room->setPlayerProperty(player, "QuxiDeathPlayer", death.who->objectName());
            room->askForUseCard(player, "@@quxi2", "@quxi2", 2, Card::MethodNone);
            room->setPlayerProperty(player, "QuxiDeathPlayer", QString());
        }
        return false;
    }
};

class QuxiDraw : public DrawCardsSkill
{
public:
    QuxiDraw() : DrawCardsSkill("#quxi")
    {
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive() && (target->getMark("&quxifeng") > 0 || target->getMark("&quxiqian") > 0);
    }

    int getDrawNum(ServerPlayer *player, int n) const
    {
        Room *room = player->getRoom();
        int feng = player->getMark("&quxifeng"), qian = player->getMark("&quxiqian");
        if (feng == qian) return n;

        LogMessage log;
        log.type = "#ZhenguEffect";
        log.from = player;
        log.arg = "quxi";
        room->sendLog(log);
        room->broadcastSkillInvoke("quxi");

        return n + feng - qian;
    }
};

class Bixiong : public TriggerSkill
{
public:
    Bixiong() : TriggerSkill("bixiong")
    {
        events << CardsMoveOneTime;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->getPhase() != Player::Discard) return false;
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (move.from != player) return false;
        if ((move.reason.m_reason & CardMoveReason::S_MASK_BASIC_REASON) == CardMoveReason::S_REASON_DISCARD) {
            QString mark = "&bixiong+";
            for (int i = 0; i < move.card_ids.length(); i++) {
                if (move.from_places.at(i) != Player::PlaceHand) continue;
                const Card *card = Sanguosha->getCard(move.card_ids.at(i));
                QString suit = card->getSuitString() + "_char";
                if (mark.contains(suit)) continue;
                mark = mark + "+" + suit;
            }
            if (mark == "&bixiong+") return false;
            room->sendCompulsoryTriggerLog(player, this);
            foreach (QString m, player->getMarkNames()) {
                if (!m.startsWith("&bixiong+") || player->getMark(m) <= 0) continue;
                room->setPlayerMark(player, m, 0);
            }
            room->addPlayerMark(player, mark);
        }
        return false;
    }
};

class BixiongClear : public PhaseChangeSkill
{
public:
    BixiongClear() : PhaseChangeSkill("#bixiong-clear")
    {
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::RoundStart) return false;
        foreach (QString m, player->getMarkNames()) {
            if (!m.startsWith("&bixiong+") || player->getMark(m) <= 0) continue;
            room->setPlayerMark(player, m, 0);
        }
        return false;
    }
};

class BixiongProhibit : public ProhibitSkill
{
public:
    BixiongProhibit() : ProhibitSkill("#bixiong-prohibit")
    {
    }

    bool isProhibited(const Player *, const Player *to, const Card *card, const QList<const Player *> &) const
    {
        QString mark;
        foreach (QString m, to->getMarkNames()) {
            if (!m.startsWith("&bixiong+") || to->getMark(m) <= 0) continue;
            mark = m;
            break;
        }
        return !mark.isEmpty() && mark.contains(card->getSuitString() + "_char");
    }
};

class Juanxia : public TriggerSkill
{
public:
    Juanxia(const QString &juanxia) : TriggerSkill(juanxia), juanxia(juanxia)
    {
        events << EventPhaseChanging;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
        ServerPlayer *t = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@juanxia-invoke", true, true);
        if (!t) return false;
        player->peiyin(objectName());

        int n = 2;
        if (objectName() == "tenyearjuanxia")
            n = 3;

        int num = 0;
        QStringList choices;
        try {
            for (int i = 0; i < n; i++) {
                if (player->isDead() || t->isDead()) return false;

                QStringList cards;
                foreach (const SingleTargetTrick *st, Sanguosha->findChildren<const SingleTargetTrick *>()) {
                    if (!player->canUse(st, t, true)) continue;
                    QString name = st->objectName();
                    if (name.startsWith("_")) continue;
                    if (st->isNDTrick() && !cards.contains(st->objectName()) && !Sanguosha->getBanPackages().contains(st->getPackage())
                        && !st->isKindOf("Nullification") && !choices.contains(name))
                        cards << name;
                }
                if (cards.isEmpty()) break;

                if (i != 0)
                    cards << "cancel";

                QString card_name = room->askForChoice(player, objectName(), cards.join("+"), QVariant::fromValue(t));
                if (card_name == "cancel") break;

                choices << card_name;

                Card *card = Sanguosha->cloneCard(card_name);
                if (!card) continue;
                card->setSkillName("_" + juanxia);
                card->deleteLater();
                if (!player->canUse(card, t, true)) continue;
                QList<ServerPlayer *> tos;
				tos << t;
                if (card->isKindOf("Collateral")) {
                    QList<ServerPlayer *> victims;
                    foreach (ServerPlayer *p, room->getOtherPlayers(t)) {
                        if (t->canSlash(p))
                            victims << p;
                    }
                    if (victims.isEmpty()) continue;

                    ServerPlayer *victim = room->askForPlayerChosen(player, victims, "juanxia_collateral", "@zenhui-collateral:" + t->objectName());
					tos << victim;
                }

                num++;
                room->useCard(CardUseStruct(card, player, tos));
            }
        }
        catch (TriggerEvent triggerEvent) {
            if (triggerEvent == TurnBroken || triggerEvent == StageChange) {
                if (num > 0 && t->isAlive())
                    room->addPlayerMark(t, QString("&%1+#%2").arg(objectName()).arg(player->objectName()), num);
            }
            throw triggerEvent;
        }

        if (num > 0 && t->isAlive())
            room->addPlayerMark(t, QString("&%1+#%2").arg(objectName()).arg(player->objectName()), num);
        return false;
    }

private:
    QString juanxia;
};

class JuanxiaSlash : public TriggerSkill
{
public:
    JuanxiaSlash(const QString &juanxia) : TriggerSkill("#" + juanxia + "-slash"), juanxia(juanxia)
    {
        events << EventPhaseChanging;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;

        QList<ServerPlayer *> tos;
        QHash<ServerPlayer *, int> hash;

        foreach (QString mark, player->getMarkNames()) {
            int mark_num = player->getMark(mark);
            if (!mark.startsWith("&" + juanxia + "+#") || mark_num <= 0) continue;
            QStringList marks = mark.split("#");
            if (marks.length() != 2) continue;
            room->setPlayerMark(player, mark, 0);
            ServerPlayer *to = room->findChild<ServerPlayer *>(marks.last());
            if (!to || to->isDead()) continue;
            hash[to] = mark_num;
            tos << to;
        }
        if (tos.isEmpty()) return false;
        room->sortByActionOrder(tos);

        foreach (ServerPlayer *to, tos) {
            if (player->isDead()) return false;
            if (to->isDead() || !player->canSlash(to, false)) continue;

            int mark_num = hash[to];
            if (mark_num <= 0) continue;

            LogMessage log;
            log.type = "#ZhenguEffect";
            log.from = to;
            log.arg = juanxia;
            room->sendLog(log);
            room->notifySkillInvoked(to, juanxia);

            QString prompt = juanxia + "_slash:" + to->objectName() + "::" + QString::number(mark_num);
            if (!player->askForSkillInvoke(juanxia + "_slash", prompt, false)) continue;

            for (int i = 0; i < mark_num; i++) {
                if (player->isDead()) return false;
                if (to->isDead() || !player->canSlash(to, false)) break;

                Slash *slash = new Slash(Card::NoSuit, 0);
                slash->setSkillName("_" + juanxia);
                slash->deleteLater();
                room->useCard(CardUseStruct(slash, player, to));
            }
        }
        return false;
    }

private:
    QString juanxia;
};

class Dingcuo : public TriggerSkill
{
public:
    Dingcuo() : TriggerSkill("dingcuo")
    {
        events << Damage << Damaged;
        frequency = Frequent;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &) const
    {
        if (!room->hasCurrent() || player->getMark("dingcuo-Clear") > 0) return false;
        if (!player->askForSkillInvoke(this)) return false;
        room->broadcastSkillInvoke(this);
        room->addPlayerMark(player, "dingcuo-Clear");

        QList<int> draw_ids = room->drawCardsList(player, 2, objectName());
        const Card *first = Sanguosha->getCard(draw_ids.first());
        const Card *last = Sanguosha->getCard(draw_ids.last());
        if (first->sameColorWith(last)) return false;
        if (player->canDiscard(player, "h"))
            room->askForDiscard(player, objectName(), 1, 1);
        return false;
    }
};

class Chijie : public TriggerSkill
{
public:
    Chijie() : TriggerSkill("chijie")
    {
        events << Damaged << DamageCaused << DamageDone << CardFinished;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == CardFinished) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->isKindOf("SkillCard") || use.card->hasFlag("chijie_damage_done")) return false;
            foreach (ServerPlayer *p, use.to) {
                if (p->isDead() || !p->hasSkill(this) || use.from == p || p->getMark("chijie-Clear") > 0 ||
                        !room->CardInPlace(use.card, Player::DiscardPile)) continue;
                room->addPlayerMark(p, "chijie-Clear");
                room->sendCompulsoryTriggerLog(p, this);
                room->obtainCard(p, use.card);
            }
        } else {
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.card || damage.card->isKindOf("SkillCard")) return false;
            if (event == Damaged) {
                if (!room->hasCurrent() || player->getMark("chijie-Clear") > 0 || player->isDead() || !player->hasSkill(this)) return false;
                if (room->getCardUser(damage.card) == player) return false;
                if (player->askForSkillInvoke(this, QString("chijie_damage:" + damage.card->objectName()))) {
                    room->addPlayerMark(player, "chijie-Clear");
                    room->setCardFlag(damage.card, "chijie");
                    room->setCardFlag(damage.card, "chijie_" + player->objectName());
                }
            } else if (event == DamageCaused) {
                if (damage.to->isDead() || damage.damage <= 0) return false;
                if (damage.card->hasFlag("chijie") && !damage.card->hasFlag("chijie_" + damage.to->objectName())) {
                    LogMessage log;
                    log.type = "#ChijiePrevent";
                    log.from = damage.to;
                    log.arg = objectName();
                    log.arg2 = QString::number(damage.damage);
                    room->sendLog(log);
                    return true;
                }
            } else
                room->setCardFlag(damage.card, "chijie_damage_done");
        }
        return false;
    }
};

YinjuCard::YinjuCard()
{
}

void YinjuCard::onEffect(CardEffectStruct &effect) const
{
    Room *room = effect.from->getRoom();
    room->doSuperLightbox(effect.from, "yinju");
    room->removePlayerMark(effect.from, "@yinjuMark");
    if (!room->hasCurrent()) return;
    room->addPlayerMark(effect.from, "yinju_from-Clear");
    room->addPlayerMark(effect.to, "yinju_to-Clear");
}

class YinjuVS : public ZeroCardViewAsSkill
{
public:
    YinjuVS() : ZeroCardViewAsSkill("yinju")
    {
        frequency = Limited;
        limit_mark = "@yinjuMark";
    }

    const Card *viewAs() const
    {
        return new YinjuCard;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getMark("@yinjuMark") > 0;
    }
};

class Yinju : public TriggerSkill
{
public:
    Yinju() : TriggerSkill("yinju")
    {
        events << DamageCaused << TargetSpecified;
        view_as_skill = new YinjuVS;
        frequency = Limited;
        limit_mark = "@yinjuMark";
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == DamageCaused) {
            DamageStruct damage = data.value<DamageStruct>();
            if (damage.to->isDead()) return false;
            if (player->getMark("yinju_from-Clear") <= 0 || damage.to->getMark("yinju_to-Clear") <= 0) return false;
            LogMessage log;
            log.type = damage.to->getLostHp() > 0 ? "#YinjuPrevent1" : "#YinjuPrevent2";
            log.from = player;
            log.to << damage.to;
            log.arg = objectName();
            log.arg2 = QString::number(damage.damage);
            room->sendLog(log);
            room->notifySkillInvoked(player, objectName());
            room->broadcastSkillInvoke(objectName());
            int n = qMin(damage.damage, damage.to->getMaxHp() - damage.to->getHp());
            if (n > 0)
                room->recover(damage.to, RecoverStruct(player, NULL, n, "yinju"));
            return true;
        } else {
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->isKindOf("SkillCard")) return false;
            if (player->getMark("yinju_from-Clear") <= 0) return false;
            foreach (ServerPlayer *p, use.to) {
                if (p->getMark("yinju_to-Clear") <= 0) continue;
                room->sendCompulsoryTriggerLog(player, objectName(), true, true);
                player->drawCards(1, objectName());
            }
        }
        return false;
    }
};

class OLFengji : public PhaseChangeSkill
{
public:
    OLFengji() : PhaseChangeSkill("olfengji")
    {
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Draw) return false;
        room->sendCompulsoryTriggerLog(player, this);
        QStringList choices, chosen;
        choices << "draw" << "slash" << "cancel";
        while (choices.length() > 1) {
            if (player->isDead()) return false;
            QString choice = room->askForChoice(player, "olfengji", choices.join("+"), QVariant(), chosen.join("+"));
            if (choice == "cancel") break;
            choices.removeOne(choice);
            chosen << choice;
            ServerPlayer *t = room->askForPlayerChosen(player, room->getOtherPlayers(player), objectName(), "@olfengji" + choice);
            room->doAnimate(1, player->objectName(), t->objectName());
            room->addPlayerMark(t, "&olfengji" + choice + "-SelfClear");
        }
        if (!chosen.contains("draw") && player->isAlive())
            room->addPlayerMark(player, "&olfengjidraw-SelfClear");
        if (!chosen.contains("slash") && player->isAlive())
            room->addPlayerMark(player, "&olfengjislash-SelfClear");
        return false;
    }
};

class OLFengjiDraw : public DrawCardsSkill
{
public:
    OLFengjiDraw() : DrawCardsSkill("#olfengji-draw")
    {
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive() && target->getMark("&olfengjidraw-SelfClear") > 0;
    }

    int getDrawNum(ServerPlayer *player, int n) const
    {
        Room *room = player->getRoom();
        LogMessage log;
        log.type = "#ZhenguEffect";
        log.from = player;
        log.arg = "olfengji";
        room->sendLog(log);
        room->broadcastSkillInvoke("olfengji");
        return n += 2 * player->getMark("&olfengjidraw-SelfClear");
    }
};

class OLFengjiTargetMod : public TargetModSkill
{
public:
    OLFengjiTargetMod() : TargetModSkill("#olfengji-target")
    {
        frequency = NotFrequent;
    }

    int getResidueNum(const Player *from, const Card *, const Player *) const
    {
        if (from->getPhase() == Player::Play)
            return qMax(0, 2 * from->getMark("&olfengjislash-SelfClear"));
        return 0;
    }
};

class JinHuaiyuan : public TriggerSkill
{
public:
    JinHuaiyuan() : TriggerSkill("jinhuaiyuan")
    {
        events << CardsMoveOneTime;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        QString InitialHandCard = player->property("InitialHandCards").toString();
        if (InitialHandCard.isEmpty()) return false;
        QList<int> InitialHandCards = StringList2IntList(InitialHandCard.split("+"));
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (move.from != player || !move.from_places.contains(Player::PlaceHand)) return false;
        for (int i = 0; i < move.card_ids.length(); i++) {
            if (player->isDead()) break;
            if (move.from_places.at(i) != Player::PlaceHand) continue;
            int id = move.card_ids.at(i);
            if (!InitialHandCards.contains(id)) continue;

            ServerPlayer *t = room->askForPlayerChosen(player, room->getAllPlayers(), objectName(), "@jinhuaiyuan-target", false, true);
            player->peiyin(this);

            QStringList choices;
            choices << "maxcards=" + t->objectName() << "attack=" + t->objectName() << "draw=" + t->objectName();
            QString choice = room->askForChoice(player, objectName(), choices.join("+"), QVariant::fromValue(t));
            if (choice.startsWith("maxcards"))
                room->addPlayerMark(t, "&jinhuaiyuanmaxcards");
            else if (choice.startsWith("attack"))
                room->addPlayerMark(t, "&jinhuaiyuanattack");
            else
                t->drawCards(1, objectName());
        }
        return false;
    }
};

class JinHuaiyuanDeath : public TriggerSkill
{
public:
    JinHuaiyuanDeath() : TriggerSkill("#jinhuaiyuan")
    {
        events << Death;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->hasSkill("jinhuaiyuan");
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        DeathStruct death = data.value<DeathStruct>();
        if (death.who != player) return false;

        int max = player->getMark("&jinhuaiyuanmaxcards"), attack = player->getMark("&jinhuaiyuanattack");
        if (max <= 0 && attack <= 0) return false;

        QString prompt = QString("@jinhuaiyuan-death:%1::%2").arg(max).arg(attack);
        ServerPlayer *t = room->askForPlayerChosen(player, room->getOtherPlayers(player), "jinhuaiyuan", prompt, true, true);
        if (!t) return false;
        player->peiyin("jinhuaiyuan");

        room->setPlayerMark(player, "&jinhuaiyuanmaxcards", 0);
        room->setPlayerMark(player, "&jinhuaiyuanattack", 0);

        room->addPlayerMark(t, "&jinhuaiyuanmaxcards", max);
        room->addPlayerMark(t, "&jinhuaiyuanattack", max);
        return false;
    }
};

class JinHuaiyuanKeep : public MaxCardsSkill
{
public:
    JinHuaiyuanKeep() : MaxCardsSkill("#jinhuaiyuan-keep")
    {
        frequency = NotFrequent;
    }

    int getExtra(const Player *target) const
    {
        return target->getMark("&jinhuaiyuanmaxcards");
    }
};

class JinHuaiyuanAttack : public AttackRangeSkill
{
public:
    JinHuaiyuanAttack() : AttackRangeSkill("#jinhuaiyuan-attack")
    {
        frequency = NotFrequent;
    }

    int getExtra(const Player *target, bool) const
    {
        return target->getMark("&jinhuaiyuanattack");
    }
};

JinChongxinCard::JinChongxinCard()
{
}

bool JinChongxinCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && !to_select->isKongcheng() && Self != to_select;
}

void JinChongxinCard::onEffect(CardEffectStruct &effect) const
{
    ServerPlayer *from = effect.from, *to = effect.to;
    Room *room = from->getRoom();

    QList<ServerPlayer *> players;
    players << from << to;
    room->sortByActionOrder(players);

    foreach (ServerPlayer *p, players) {
        if (p->isDead() || p->isNude()) continue;

        QList<const Card *> recasts;
        foreach (const Card *c, p->getCards("he")) {
            if (p->isCardLimited(c, Card::MethodRecast, true)) continue;
            if (p->isCardLimited(c, Card::MethodRecast, false)) continue;
            recasts << c;
        }
        if (recasts.isEmpty()) continue;

        const Card *c = room->askForCard(p, "..", "@jinchongxin-recast", QVariant::fromValue(from), Card::MethodRecast);
        if (!c)
            c = recasts.at(qrand() % recasts.length());

        LogMessage log;
        log.type = "$RecastCard";
        log.from = p;
        log.card_str = c->toString();
        room->sendLog(log);

        room->moveCardTo(c, p, NULL, Player::DiscardPile, CardMoveReason(CardMoveReason::S_REASON_RECAST, p->objectName(), "jinchongxin", ""));
        p->drawCards(1, "recast");
    }
}

class JinChongxin : public ZeroCardViewAsSkill
{
public:
    JinChongxin() : ZeroCardViewAsSkill("jinchongxin")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        bool recast = false;
        foreach (const Card *c, player->getHandcards() + player->getEquips()) {
            if (player->isCardLimited(c, Card::MethodRecast, true)) continue;
            if (player->isCardLimited(c, Card::MethodRecast, false)) continue;
            recast = true;
            break;
        }
        return recast && !player->hasUsed("JinChongxinCard");
    }

    const Card *viewAs() const
    {
        return new JinChongxinCard;
    }
};

class JinDezhang : public PhaseChangeSkill
{
public:
    JinDezhang() : PhaseChangeSkill("jindezhang")
    {
        frequency = Wake;
        waked_skills = "jinweishu";
    }

    bool canWake(TriggerEvent, ServerPlayer *player, QVariant &, Room *) const
    {
        if (player->getPhase() != Player::Start || player->getMark(objectName()) > 0) return false;
        if (player->canWake(objectName())) return true;
        QString InitialHandCard = player->property("InitialHandCards").toString();
        if (InitialHandCard.isEmpty()) return true;
        return false;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        room->sendCompulsoryTriggerLog(player, this);
        room->doSuperLightbox(player, "jindezhang");
        room->addPlayerMark(player, objectName());
        if (room->changeMaxHpForAwakenSkill(player, -1, objectName()))
            room->acquireSkill(player, "jinweishu");
        return false;
    }
};

class JinWeishu : public TriggerSkill
{
public:
    JinWeishu() : TriggerSkill("jinweishu")
    {
        events << CardsMoveOneTime;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (move.reason.m_reason == CardMoveReason::S_REASON_DRAW) {
            if (move.to == player && move.to_place == Player::PlaceHand && move.from_places.contains(Player::DrawPile) &&
                    move.reason.m_skillName != objectName() && player->getPhase() != Player::Draw) {
                ServerPlayer *t = room->askForPlayerChosen(player, room->getAllPlayers(), objectName(), "@jinweishu-draw", false, true);
                player->peiyin(this);
                t->drawCards(1, objectName());
            }
        } else if ((move.reason.m_reason & CardMoveReason::S_MASK_BASIC_REASON) == CardMoveReason::S_REASON_DISCARD) {
            if (move.from == player && (move.from_places.contains(Player::PlaceHand) || move.from_places.contains(Player::PlaceEquip)) &&
                    player->getPhase() != Player::Discard) {
                for (int i = 0; i < move.card_ids.length(); i++) {
                    if (player->isDead()) break;
                    if (move.from_places.at(i) == Player::PlaceHand || move.from_places.at(i) == Player::PlaceEquip) {
                        QList<ServerPlayer *> targets;
                        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
                            if (player->canDiscard(p, "he"))
                                targets << p;
                        }
                        if (targets.isEmpty()) break;
                        ServerPlayer *t = room->askForPlayerChosen(player, targets, "jinweishu_dis", "@jinweishu-discard", false, true);
                        player->peiyin(this);
                        int id = room->askForCardChosen(player, t, "he", objectName(), false, Card::MethodDiscard);
                        room->throwCard(id, t, player);
                    }
                }
            }
        }
        return false;
    }
};

class Xianlve : public PhaseChangeSkill
{
public:
    Xianlve() : PhaseChangeSkill("xianlve")
    {
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isLord() && target->getPhase() == Player::Start;
    }

    static QString getOldName(ServerPlayer *player)
    {
        QString old;
        foreach (QString mark, player->getMarkNames()) {
            if (!mark.startsWith("&xianlve+:+") || player->getMark(mark) <= 0) continue;
            QStringList marks = mark.split("+");
            if (marks.length() != 3) continue;
            old = marks.last();
            break;
        }
        return old;
    }

    static void changeTrick(ServerPlayer *player, QString trick_name)
    {
        QString old = getOldName(player);
        if (old == trick_name) return;
        Room *room = player->getRoom();
        if (!old.isEmpty())
            room->setPlayerMark(player, "&xianlve+:+" + old, 0);
        if (!trick_name.isEmpty())
            room->setPlayerMark(player, "&xianlve+:+" + trick_name, 1);
    }

    bool onPhaseChange(ServerPlayer *, Room *room) const
    {
        if (!isNormalGameMode(room->getMode()))
            return false;

        QList<int> all_tricks = Sanguosha->getRandomCards(), tricks;
        QStringList names;
        foreach (int id, all_tricks) {
            const Card *c = Sanguosha->getEngineCard(id);
            if (!c->isKindOf("TrickCard")) continue;
            QString name = c->objectName();
            if (names.contains(name)) continue;
            names << name;
            tricks << id;
        }
        if (tricks.isEmpty()) return false;

        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->isDead() || !p->hasSkill(this)) continue;
            if (!p->askForSkillInvoke(this)) continue;
            room->broadcastSkillInvoke(objectName());
            room->fillAG(tricks, p);
            int id = room->askForAG(p, tricks, false, objectName());
            room->clearAG(p);
            changeTrick(p, Sanguosha->getEngineCard(id)->objectName());
        }
        return false;
    }
};

class XianlveEffect : public TriggerSkill
{
public:
    XianlveEffect() : TriggerSkill("#xianlve-effect")
    {
        events << CardFinished;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!room->hasCurrent()) return false;
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("TrickCard")) return false;

        QString name = use.card->objectName();
        QList<int> all_tricks = Sanguosha->getRandomCards(), tricks;
        QStringList names;
        foreach (int id, all_tricks) {
            const Card *c = Sanguosha->getEngineCard(id);
            if (!c->isKindOf("TrickCard")) continue;
            QString name = c->objectName();
            if (names.contains(name)) continue;
            names << name;
            tricks << id;
        }

        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->isDead() || !p->hasSkill("xianlve")) continue;
            if (p->getMark("xianlve_used-Clear") > 0) continue;
            QString trick = Xianlve::getOldName(p);
            if (trick != name) continue;

            room->addPlayerMark(p, "xianlve_used-Clear");
            room->sendCompulsoryTriggerLog(p, "xianlve", true, true);

            QList<int> draw_ids = room->drawCardsList(p, 2, "xianlve"), ids;
            foreach (int id, draw_ids) {
                if (p->hasCard(id))
                    ids << id;
            }
            if (ids.isEmpty()) continue;

            QHash<ServerPlayer *, QStringList> hash;

            while (p->isAlive()) {
                CardsMoveStruct yiji_move = room->askForYijiStruct(p, ids, objectName(), true, false, true, -1,
                                            room->getOtherPlayers(p), CardMoveReason(), QString(), false, false);
                if (!yiji_move.to || yiji_move.card_ids.isEmpty()) break;

                QStringList id_strings = hash[(ServerPlayer *)yiji_move.to];
                foreach (int id, yiji_move.card_ids) {
                    id_strings << QString::number(id);
                    ids.removeOne(id);
                }
                hash[(ServerPlayer *)yiji_move.to] = id_strings;
                if (ids.isEmpty()) break;
            }

            QList<CardsMoveStruct> moves;
            foreach (ServerPlayer *pp, room->getOtherPlayers(p)) {
                if (pp->isDead()) continue;
                QList<int> ids = StringList2IntList(hash[pp]);
                if (ids.isEmpty()) continue;
                hash.remove(pp);
                CardsMoveStruct move(ids, p, pp, Player::PlaceHand, Player::PlaceHand,
                    CardMoveReason(CardMoveReason::S_REASON_GIVE, p->objectName(), pp->objectName(), "xianlve", QString()));
                moves.append(move);
            }
            if (!moves.isEmpty())
                room->moveCardsAtomic(moves, false);

            if (p->isAlive() && !tricks.isEmpty()) {
                room->fillAG(tricks, p);
                int id = room->askForAG(p, tricks, true, "xianlve");
                room->clearAG(p);
                QString name;
                if (id > 0)
                    name = Sanguosha->getEngineCard(id)->objectName();
                Xianlve::changeTrick(p, name);
            }
        }
        return false;
    }
};

ZaowangCard::ZaowangCard()
{
}

bool ZaowangCard::targetFilter(const QList<const Player *> &targets, const Player *, const Player *) const
{
    return targets.isEmpty();
}

void ZaowangCard::onEffect(CardEffectStruct &effect) const
{
    ServerPlayer *to = effect.to;
    Room *room = to->getRoom();

    room->removePlayerMark(effect.from, "@zaowangMark");
    room->doSuperLightbox(effect.from, "zaowang");

    room->gainMaxHp(to, 1, "zaowang");
    room->recover(to, RecoverStruct("zaowang", effect.from));
    to->drawCards(3, "zaowang");

    if (to->isDead()) return;
    room->setPlayerMark(to, "&zaowang", 1);
}

class ZaowangVS : public ZeroCardViewAsSkill
{
public:
    ZaowangVS() : ZeroCardViewAsSkill("zaowang")
    {
    }

    const Card *viewAs() const
    {
        return new ZaowangCard;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getMark("@zaowangMark") > 0;
    }
};

class Zaowang : public TriggerSkill
{
public:
    Zaowang() : TriggerSkill("zaowang")
    {
        events << Death << BeforeGameOverJudge;
        view_as_skill = new ZaowangVS;
        frequency = Limited;
        limit_mark = "@zaowangMark";
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *, QVariant &data) const
    {
        if (!isNormalGameMode(room->getMode())) return false;
        DeathStruct death = data.value<DeathStruct>();

        if (event == BeforeGameOverJudge) {
            if (!death.who->isLord()) return false;
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (p->getRole() == "loyalist" && p->getMark("&zaowang") > 0) {
                    LogMessage log;
                    log.type = "#ZhenguEffect";
                    log.from = p;
                    log.arg = "zaowang";
                    room->sendLog(log);
                    room->broadcastSkillInvoke("zaowang");

                    room->setPlayerMark(p, "&zaowang", 0);
                    room->setPlayerProperty(death.who, "role", "loyalist");
                    room->setPlayerProperty(p, "role", "lord");
                    break;
                }
            }
        } else {
            if (death.who->getRole() != "rebel" || death.who->getMark("&zaowang") <= 0) return false;
            if (!death.damage || !death.damage->from) return false;
            //if (!death.damage->from->getRole().startsWith("l")) return false;
            if (death.damage->from->getRole() == "lord" || death.damage->from->getRole() == "loyalist") {
                LogMessage log;
                log.type = "#ZhenguEffect";
                log.from = death.who;
                log.arg = "zaowang";
                room->sendLog(log);
                room->broadcastSkillInvoke("zaowang");
                room->gameOver("lord+loyalist");
            }
        }
        return false;
    }
};

JijieCard::JijieCard()
{
    target_fixed = true;
}

void JijieCard::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &) const
{
    QList<int> ids = room->getNCards(1, false, false);
    room->returnToEndDrawPile(ids);

    QList<ServerPlayer *> _source;
    _source.append(source);
    CardsMoveStruct move(ids, NULL, source, Player::PlaceTable, Player::PlaceHand,
        CardMoveReason(CardMoveReason::S_REASON_PREVIEW, source->objectName(), "jijie", QString()));
    QList<CardsMoveStruct> moves;
    moves.append(move);
    room->notifyMoveCards(true, moves, false, _source);
    room->notifyMoveCards(false, moves, false, _source);

    QList<int> jijie_ids = ids;
    CardsMoveStruct jijie_move = room->askForYijiStruct(source, jijie_ids, "jijie", true, false, true, -1, room->getAlivePlayers(),
                                                        CardMoveReason(), QString(), false, false);

    CardsMoveStruct move2(ids, source, NULL, Player::PlaceHand, Player::PlaceTable,
                         CardMoveReason(CardMoveReason::S_REASON_PREVIEW, source->objectName(), "jijie", QString()));
    moves.clear();
    moves.append(move2);
    room->notifyMoveCards(true, moves, false, _source);
    room->notifyMoveCards(false, moves, false, _source);

    ServerPlayer *target = jijie_move.to != NULL ? (ServerPlayer *)jijie_move.to : NULL;
    if (!target)
        target = source;

    CardMoveReason reason(CardMoveReason::S_REASON_PREVIEWGIVE, source->objectName(), "jijie", QString());
    room->obtainCard(target, Sanguosha->getCard(ids.first()), reason, false);
}

class Jijie : public ZeroCardViewAsSkill
{
public:
    Jijie() : ZeroCardViewAsSkill("jijie")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("JijieCard");
    }

    const Card *viewAs() const
    {
        return new JijieCard;
    }
};

class Jiyuan : public TriggerSkill
{
public:
    Jiyuan() : TriggerSkill("jiyuan")
    {
        events << Dying << CardsMoveOneTime;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == Dying) {
            DyingStruct dying = data.value<DyingStruct>();
            if (!dying.who || dying.who->isDead()) return false;
            if (!player->askForSkillInvoke(this, QVariant::fromValue(dying.who))) return false;
            room->broadcastSkillInvoke(objectName());
            dying.who->drawCards(1, objectName());
        } else {
            CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
            if (move.from != player && move.reason.m_playerId != player->objectName()) return false;
            if ((move.to && move.to == player) || !move.to || move.to->isDead()) return false;
            if (move.reason.m_reason != CardMoveReason::S_REASON_GIVE && move.reason.m_reason != CardMoveReason::S_REASON_PREVIEWGIVE) return false;
            if (move.to_place != Player::PlaceHand) return false;
            ServerPlayer *to = room->findPlayerByObjectName(move.to->objectName());
            if (!to || to->isDead()) return false;
            if (!player->askForSkillInvoke(this, QVariant::fromValue(to))) return false;
            room->broadcastSkillInvoke(objectName());
            to->drawCards(1, objectName());
        }
        return false;
    }
};

class Bingjie : public PhaseChangeSkill
{
public:
    Bingjie() : PhaseChangeSkill("bingjie")
    {
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Play) return false;
        if (!player->askForSkillInvoke(this)) return false;
        player->peiyin(this);
        room->loseMaxHp(player, 1, objectName());
        if (player->isAlive())
            room->addPlayerMark(player, "&bingjie-Clear");
        return false;
    }
};

class BingjieEffect : public TriggerSkill
{
public:
    BingjieEffect() : TriggerSkill("#bingjie")
    {
        events  << TargetSpecified;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive() && target->getMark("&bingjie-Clear") > 0;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("Slash") && !use.card->isNDTrick()) return false;
        int mark = player->getMark("&bingjie-Clear");
        foreach (ServerPlayer *p, use.to) {
            if (p == player) continue;
            for (int i = 0; i < mark; i++) {
                if (p->isDead() || !p->canDiscard(p, "he")) continue;

                LogMessage log;
                log.type = "#ZhenguEffect";
                log.from = player;
                log.arg = "bingjie";
                room->sendLog(log);
                room->notifySkillInvoked(player, "bingjie");
                player->peiyin("bingjie");

                room->askForDiscard(p, "bingjie", 1, 1, false, true);
            }
        }
        return false;
    }
};

class Zhengding : public TriggerSkill
{
public:
    Zhengding() : TriggerSkill("zhengding")
    {
        events  << CardUsed << CardResponded;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->hasFlag("CurrentPlayer")) return false;

        const Card *my_card = NULL, *card = NULL;
        if (event == CardUsed) {
            CardUseStruct use = data.value<CardUseStruct>();
            my_card = use.card;
            card = use.whocard;
        } else {
            CardResponseStruct res = data.value<CardResponseStruct>();
            if (res.m_isRetrial) return false;  //���Ӹ��л������֪Ϊɶ
            my_card = res.m_card;
            card = res.m_toCard;
        }

        if (!card || !my_card || card->isKindOf("SkillCard") || my_card->isKindOf("SkillCard") || !card->sameColorWith(my_card)) return false;

        ServerPlayer *from = room->getCardUser(card);
        if (!from || from == player) return false;

        room->sendCompulsoryTriggerLog(player, this);
        room->gainMaxHp(player, 1, objectName());
        return false;
    }
};

class JinBihun : public TriggerSkill
{
public:
    JinBihun() : TriggerSkill("jinbihun")
    {
        events << TargetSpecifying;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.card->isKindOf("SkillCard") || use.to.isEmpty() || player->getHandcardNum() <= player->getMaxCards()) return false;

        ServerPlayer *to = use.to.first();
        int num = use.to.length();
        if (num == 1 && to == player) return false;

        room->sendCompulsoryTriggerLog(player, this);

        bool contain = use.to.contains(player);
        use.to.clear();
        if (contain)
            use.to << player;
        data = QVariant::fromValue(use);

        if (num == 1 && to != player && to->isAlive())
            to->obtainCard(use.card);
        return false;
    }
};

JinJianheCard::JinJianheCard()
{
    will_throw = false;
    handling_method = Card::MethodRecast;
}

bool JinJianheCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *) const
{
    return targets.isEmpty() && to_select->getMark("jinjianheTarget-PlayClear") <= 0;
}

void JinJianheCard::onEffect(CardEffectStruct &effect) const
{
    ServerPlayer *from = effect.from, *to = effect.to;
    Room *room = from->getRoom();
    room->addPlayerMark(to, "jinjianheTarget-PlayClear");

    int num = subcardsLength();
    QString type = Sanguosha->getCard(subcards.first())->getType();

    LogMessage log;
    log.type = "$RecastCard";
    log.from = from;
    log.card_str = IntList2StringList(subcards).join("+");
    room->sendLog(log);

    CardMoveReason reason(CardMoveReason::S_REASON_RECAST, from->objectName());
    reason.m_skillName = "jinjianhe";
    room->moveCardTo(this, from, NULL, Player::DiscardPile, reason);
    //from->broadcastSkillInvoke("@recast");

    from->drawCards(num, "recast");

    if (to->isDead()) return;

    if (to->getCardCount() < num)
        room->damage(DamageStruct("jinjianhe", from, to, 1, DamageStruct::Thunder));
    else {
        QString pattern = ".";
        if (type == "basic")
            pattern = "BasicCard";
        else if (type == "equip")
            pattern = "EquipCard";
        else if (type == "trick")
            pattern = "TrickCard";
        const Card *ex = room->askForExchange(to, "jinjianhe", num, num, true,
              QString("@jinjianhe-recast:%1:%2:%3").arg(from->objectName()).arg(num).arg(type), true, pattern);
        if (!ex)
            room->damage(DamageStruct("jinjianhe", from, to, 1, DamageStruct::Thunder));
        else {
            QList<int> ex_ids = ex->getSubcards();

            LogMessage log;
            log.type = "$RecastCard";
            log.from = to;
            log.card_str = IntList2StringList(ex_ids).join("+");
            room->sendLog(log);

            CardMoveReason reason(CardMoveReason::S_REASON_RECAST, to->objectName());
            reason.m_skillName = "jinjianhe";
            room->moveCardTo(ex, to, NULL, Player::DiscardPile, reason);
            //to->broadcastSkillInvoke("@recast");

            to->drawCards(num, "recast");
        }
    }
}

class JinJianhe : public ViewAsSkill
{
public:
    JinJianhe() : ViewAsSkill("jinjianhe")
    {
    }

    bool viewFilter(const QList<const Card *> &selected, const Card *to_select) const
    {
        if (Self->isCardLimited(to_select, Card::MethodRecast)) return false;
        if (selected.isEmpty()) return true;
        if (to_select->sameNameWith(selected.first())) return true;
        if (to_select->isKindOf("EquipCard") && selected.first()->isKindOf("EquipCard")) return true;
        return false;
    }

    const Card *viewAs(const QList<const Card *> &cards) const
    {
        if (cards.length() < 2)
            return NULL;

        JinJianheCard *c = new JinJianheCard;
        c->addSubcards(cards);
        return c;
    }

    bool isEnabledAtPlay(const Player *) const
    {
        return true;
    }
};

class JinChuanwu : public TriggerSkill
{
public:
    JinChuanwu() : TriggerSkill("jinchuanwu")
    {
        events << Damage << Damaged;
        frequency = Compulsory;
        waked_skills = "#jinchuanwu";
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!room->hasCurrent()) return false;

        int attack = player->getAttackRange();
        QStringList zhu_skills, fu_skills;

        const General *gen = player->getGeneral();
        int i = 0;
        foreach (const Skill *sk, gen->getSkillList()) {
            if (sk->isAttachedLordSkill() || !sk->isVisible() || sk->inherits("SPConvertSkill")) continue;
            i++;
            if (player->hasSkill(sk, true))
                zhu_skills << sk->objectName();
            if (i >= attack)
                break;
        }

        const General *gen2 = player->getGeneral2();
        if (gen2) {
            i = 0;
            foreach (const Skill *sk, gen2->getSkillList()) {
                if (sk->isAttachedLordSkill() || !sk->isVisible() || sk->inherits("SPConvertSkill")) continue;
                i++;
                if (player->hasSkill(sk, true))
                    fu_skills << sk->objectName();
                if (i >= attack)
                    break;
            }
        }

        int zhu = zhu_skills.length(), fu = fu_skills.length();
        QStringList choices;
        if (zhu > 0)
            choices << QString("zhu=%1").arg(zhu);
        if (fu > 0)
            choices << QString("fu=%1").arg(fu);
        if (choices.isEmpty()) return false;

        room->sendCompulsoryTriggerLog(player, this);

        QString choice = room->askForChoice(player, objectName(), choices.join("+"), data, QString(), "tip");
        QStringList skills = player->tag["JinChuanwuSkills"].toStringList(), lose_skills, choice_skills = zhu_skills;
        if (choice.startsWith("fu"))
            choice_skills = fu_skills;
        foreach (QString sk, choice_skills) {
            if (skills.contains(sk)) continue;
            skills << sk;
            lose_skills << "-" + sk;
        }
        if (!lose_skills.isEmpty()) {
            player->tag["JinChuanwuSkills"] = skills;
            room->handleAcquireDetachSkills(player, lose_skills);
            player->drawCards(lose_skills.length(), objectName());
        }
        return false;
    }
};

class JinChuanwuSkill : public TriggerSkill
{
public:
    JinChuanwuSkill() : TriggerSkill("#jinchuanwu")
    {
        events << EventPhaseChanging;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->isDead()) continue;
            QStringList skills = p->tag["JinChuanwuSkills"].toStringList();
            p->tag.remove("JinChuanwuSkills");
            if (skills.isEmpty()) continue;
            room->sendCompulsoryTriggerLog(p, "jinchuanwu", true, true);
            room->handleAcquireDetachSkills(p, skills);
        }
        return false;
    }
};

class Biluan : public PhaseChangeSkill
{
public:
    Biluan() : PhaseChangeSkill("biluan")
    {

    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool onPhaseChange(ServerPlayer *target, Room *room) const
    {
        switch (target->getPhase()) {
        case (Player::Draw) :
            if (PhaseChangeSkill::triggerable(target) && target->askForSkillInvoke(this)) {
                room->broadcastSkillInvoke(objectName());
                room->setPlayerMark(target, "biluan", 1);
                return true;
            }
            break;
        case (Player::RoundStart) :
            room->setPlayerMark(target, "biluan", 0);
            break;
        default:

            break;
        }

        return false;
    }
};

class BiluanDist : public DistanceSkill
{
public:
    BiluanDist() : DistanceSkill("#biluan-dist")
    {

    }

    int getCorrect(const Player *, const Player *to) const
    {
        if (to->getMark("biluan") == 1) {
            QList<const Player *> sib = to->getAliveSiblings();
            sib << to;
            QSet<QString> kingdoms;
            foreach (const Player *p, sib)
                kingdoms.insert(p->getKingdom());

            return kingdoms.count();
        }

        return 0;
    }
};

class Lixia : public PhaseChangeSkill
{
public:
    Lixia() : PhaseChangeSkill("lixia")
    {

    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool onPhaseChange(ServerPlayer *target, Room *room) const
    {
        switch (target->getPhase()) {
        case (Player::Finish) : {
            QList<ServerPlayer *> misterious1s = room->getOtherPlayers(target);
            foreach (ServerPlayer *misterious1, misterious1s) {
                if (TriggerSkill::triggerable(misterious1) && !target->inMyAttackRange(misterious1) && misterious1->askForSkillInvoke(this, QVariant::fromValue(target))) {
                    room->broadcastSkillInvoke(objectName());
                    misterious1->drawCards(1, objectName());
                    room->addPlayerMark(misterious1, "lixia", 1);
                }
            }
        }
            break;
        case (Player::RoundStart) :
            room->setPlayerMark(target, "lixia", 0);
            break;
        default:

            break;
        }

        return false;
    }
};

class LixiaDist : public DistanceSkill
{
public:
    LixiaDist() : DistanceSkill("#lixia-dist")
    {

    }

    int getCorrect(const Player *, const Player *to) const
    {
        return -to->getMark("lixia");
    }
};

OLLianjiCard::OLLianjiCard()
{
}

void OLLianjiCard::onEffect(CardEffectStruct &effect) const
{
    if (!effect.to->hasWeaponArea()) return;
    Room *room = effect.from->getRoom();
    QList<const Card *> weapons;
    foreach (int id, room->getDrawPile()) {
        const Card *card = Sanguosha->getCard(id);
        if (!card->isKindOf("Weapon")) continue;
        if (!effect.to->canUse(card)) continue;
        weapons << card;
    }
    if (weapons.isEmpty()) return;

    const Card *weapon = weapons.at(qrand() % weapons.length());
    room->useCard(CardUseStruct(weapon, effect.to, effect.to));

    if (effect.to->isDead() || effect.from->isDead()) return;
    QList<ServerPlayer *> tos;
    foreach (ServerPlayer *p, room->getOtherPlayers(effect.to)) {
        if (effect.to->canSlash(p, NULL, true))
            tos << p;
    }
    if (tos.isEmpty()) return;

    ServerPlayer *to = room->askForPlayerChosen(effect.from, tos, "ollianji", "@ollianji-target:" + effect.to->objectName());
    LogMessage log;
    log.type = "#CollateralSlash";
    log.from = effect.from;
    log.to << to;
    room->sendLog(log);
    room->doAnimate(QSanProtocol::S_ANIMATE_INDICATE, effect.to->objectName(), to->objectName());

    effect.to->tag["ollianji_weapon"] = QVariant::fromValue(weapon); //FOR AI

    if (room->askForUseSlashTo(effect.to, to, "@ollianji-slash:" + to->objectName(), true, false, false, effect.from, this,
                               "ollianji_slash_" + effect.from->objectName()))
        effect.to->tag.remove("ollianji_weapon");
    else {
        effect.to->tag.remove("ollianji_weapon");
        if (effect.from->isDead() || effect.to->isDead() || !effect.to->getWeapon()) return;

        const Card *weapon2 = Sanguosha->getCard(effect.to->getWeapon()->getEffectiveId());

        effect.from->tag["ollianji_give_weapon"] = QVariant::fromValue(weapon2); //FOR AI
        ServerPlayer *give = room->askForPlayerChosen(effect.from, room->getAlivePlayers(), "ollianji_give",
                                                      "@ollianji-give:" + weapon->objectName());
        effect.from->tag.remove("ollianji_give_weapon");
        room->giveCard(effect.from, give, weapon2, "ollianji", true);
    }

}

class OLLianji : public OneCardViewAsSkill
{
public:
    OLLianji() : OneCardViewAsSkill("ollianji")
    {
        filter_pattern = ".|.|.|hand!";
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("OLLianjiCard");
    }

    const Card *viewAs(const Card *originalcard) const
    {
        OLLianjiCard *card = new OLLianjiCard;
        card->addSubcard(originalcard);
        return card;
    }
};

class OLMoucheng : public PhaseChangeSkill
{
public:
    OLMoucheng() : PhaseChangeSkill("olmoucheng")
    {
        frequency = Wake;
        waked_skills = "tenyearjingong";
    }

    bool canWake(TriggerEvent, ServerPlayer *player, QVariant &, Room *room) const
    {
        if (player->getPhase() != Player::RoundStart || player->getMark(objectName()) > 0) return false;
        if (player->canWake(objectName())) return true;
        if (player->getMark("&ollianji") >= 3) {
            LogMessage log;
            log.type = "#OLMouchengWake";
            log.from = player;
            log.arg = QString::number(player->getMark("&ollianji"));
            log.arg2 = objectName();
            room->sendLog(log);
            return true;
        }
        return false;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        room->notifySkillInvoked(player, objectName());
        room->broadcastSkillInvoke(objectName());

        room->doSuperLightbox(player, "olmoucheng");
        room->setPlayerMark(player, "olmoucheng", 1);

        if (room->changeMaxHpForAwakenSkill(player, 0, objectName()))
            room->handleAcquireDetachSkills(player, "-ollianji|tenyearjingong");
        return false;
    }
};

class OLMouchengUse : public TriggerSkill
{
public:
    OLMouchengUse() : TriggerSkill("#olmoucheng-use")
    {
        events << PreCardUsed;
        //frequency = Wake;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (!data.value<CardUseStruct>().card->isKindOf("OLLianjiCard")) return false;
        if (!player->hasSkill("ollianji", true)) return false;
        room->addPlayerMark(player, "&ollianji");
        return false;
    }
};

class SecondOLMoucheng : public PhaseChangeSkill
{
public:
    SecondOLMoucheng() : PhaseChangeSkill("secondolmoucheng")
    {
        frequency = Wake;
        waked_skills = "tenyearjingong";
    }

    bool canWake(TriggerEvent, ServerPlayer *player, QVariant &, Room *) const
    {
        if (player->getPhase() != Player::RoundStart || player->getMark(objectName()) > 0) return false;
        if (player->canWake(objectName())) return true;
        if (player->getMark("&ollianjidamage") <= 0) return false;
        return true;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        room->setPlayerMark(player, "&ollianjidamage", 0);
        room->sendCompulsoryTriggerLog(player, objectName(), true, true);

        room->doSuperLightbox(player, "secondolmoucheng");
        room->setPlayerMark(player, "secondolmoucheng", 1);

        if (room->changeMaxHpForAwakenSkill(player, 0, objectName()))
            room->handleAcquireDetachSkills(player, "-ollianji|tenyearjingong");
        return false;
    }
};

class SecondOLMouchengDamage : public TriggerSkill
{
public:
    SecondOLMouchengDamage() : TriggerSkill("#secondolmoucheng-damage")
    {
        events << DamageDone;
        //frequency = Wake;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (damage.card && damage.card->isKindOf("Slash")) {
            foreach (QString flag, damage.card->getFlags()) {
                if (!flag.startsWith("ollianji_slash_")) continue;
                QString name = flag.split("_").last();
                ServerPlayer *player = room->findChild<ServerPlayer *>(name);
                if (player && player->isAlive() && player->hasSkill("secondolmoucheng", true))
                    room->setPlayerMark(player, "&ollianjidamage", 1);
            }
        }
        return false;
    }
};

XhccSbPackage::XhccSbPackage()
: Package("XhccSb")
{
    General *yangxiu = new General(this, "yangxiu", "wei", 3); // SP 001
    yangxiu->addSkill(new Jilei);
    yangxiu->addSkill(new JileiClear);
    yangxiu->addSkill(new Danlao);
    related_skills.insertMulti("jilei", "#jilei-clear");

    General *chenlin = new General(this, "chenlin", "wei", 3); // SP 020
    chenlin->addSkill(new Bifa);
    chenlin->addSkill(new Songci);
    addMetaObject<BifaCard>();
    addMetaObject<SongciCard>();

    General *chengyu = new General(this, "chengyu", "wei", 3);
    chengyu->addSkill(new Shefu);
    chengyu->addSkill(new ShefuCancel);
    chengyu->addSkill(new Benyu);
    related_skills.insertMulti("shefu", "#shefu-cancel");
    addMetaObject<ShefuCard>();

    General *fuwan = new General(this, "fuwan", "qun", 4);
    fuwan->addSkill("moukui");

    General *shixie = new General(this, "shixie", "qun", 3);
    shixie->addSkill(new Biluan);
    shixie->addSkill(new BiluanDist);
    shixie->addSkill(new Lixia);
    shixie->addSkill(new LixiaDist);
    related_skills.insertMulti("biluan", "#biluan-dist");
    related_skills.insertMulti("lixia", "#lixia-dist");

	General *sp_zhugejin = new General(this, "sp_zhugejin", "wu", 3, true, true); // SP 027
    sp_zhugejin->addSkill("hongyuan");
    sp_zhugejin->addSkill("huanshi");
    sp_zhugejin->addSkill("mingzhe");

    General *maliang = new General(this, "maliang", "shu", 3); // SP 035
    maliang->addSkill(new Xiemu);
    maliang->addSkill(new Naman);
    addMetaObject<XiemuCard>();

    General *simalang = new General(this, "simalang", "wei", 3); // SP 040
    simalang->addSkill(new Quji);
    simalang->addSkill(new Junbing);
    addMetaObject<QujiCard>();

    General *buzhi = new General(this, "buzhi", "wu", 3);
    buzhi->addSkill(new Hongde);
    buzhi->addSkill(new Dingpan);
    buzhi->addSkill(new DingpanRevived);
    related_skills.insertMulti("dingpan", "#dingpan-revived");
    addMetaObject<DingpanCard>();

    General *kanze = new General(this, "kanze", "wu", 3);
    kanze->addSkill(new Xiashu);
    kanze->addSkill(new Kuanshi("kuanshi"));
    kanze->addSkill(new KuanshiMark("kuanshi"));
    kanze->addSkill(new KuanshiEffect);
    related_skills.insertMulti("kuanshi", "#kuanshi-mark");
    related_skills.insertMulti("kuanshi", "#kuanshi-effect");

    General *tenyear_kanze = new General(this, "tenyear_kanze", "wu", 3);
    tenyear_kanze->addSkill("xiashu");
    tenyear_kanze->addSkill(new Kuanshi("tenyearkuanshi"));
    tenyear_kanze->addSkill(new KuanshiMark("tenyearkuanshi"));
    tenyear_kanze->addSkill(new TenyearKuanshiEffect);
    related_skills.insertMulti("tenyearkuanshi", "#tenyearkuanshi-mark");
    related_skills.insertMulti("tenyearkuanshi", "#tenyearkuanshi-effect");

    General *xizhicai = new General(this, "xizhicai", "wei", 3);
    xizhicai->addSkill("tiandu");
    xizhicai->addSkill(new Xianfu);
    xizhicai->addSkill(new XianfuTarget);
    xizhicai->addSkill(new Chouce);
    xizhicai->addSkill(new ChouceJudge);
    related_skills.insertMulti("xianfu", "#xianfu-target");
    related_skills.insertMulti("chouce", "#chouce-judge");

    General *sunqian = new General(this, "sunqian", "shu", 3);
    sunqian->addSkill(new Qianya);
    sunqian->addSkill(new Shuomeng);

    General *wangcan = new General(this, "wangcan", "qun", 3);
    wangcan->addSkill(new Sanwen);
    wangcan->addSkill(new Qiai);
    wangcan->addSkill(new Denglou);
    addMetaObject<DenglouCard>();

    General *lvqian = new General(this, "lvqian", "wei", 4);
    lvqian->addSkill(new Weilu);
    lvqian->addSkill(new Zengdao);
    addMetaObject<ZengdaoCard>();
    addMetaObject<ZengdaoRemoveCard>();

    General *shenpei = new General(this, "shenpei", "qun", 3);
    shenpei->addSkill(new Gangzhi);
    shenpei->addSkill(new Beizhan);
    shenpei->addSkill(new BeizhanPro);
    related_skills.insertMulti("beizhan", "#beizhan-prohibit");

    General *xunchen = new General(this, "xunchen", "qun", 3);
    xunchen->addSkill(new Fenglve);
    xunchen->addSkill(new Moushi);
    addMetaObject<FenglveCard>();
    addMetaObject<MoushiCard>();

    General *jianggan = new General(this, "jianggan", "wei", 3);
    jianggan->addSkill(new Weicheng);
    jianggan->addSkill(new Daoshu);
    addMetaObject<DaoshuCard>();

    General *sunshao = new General(this, "sunshao", "wu", 3);
    sunshao->addSkill(new Bizheng);
    sunshao->addSkill(new Yidian);
    sunshao->addSkill(new YidianTargetMod);
    related_skills.insertMulti("yidian", "#yidian-target");

    General *lvkai = new General(this, "lvkai", "shu", 3);
    lvkai->addSkill(new Tunan);
    lvkai->addSkill(new TunanTargetMod);
    lvkai->addSkill(new Bijing);
    related_skills.insertMulti("tunan", "#tunan-target");
    addMetaObject<TunanCard>();

    General *yanjun = new General(this, "yanjun", "wu", 3);
    yanjun->addSkill(new Guanchao);
    yanjun->addSkill(new Xunxian);

    General *panjun = new General(this, "panjun", "wu", 3);
    panjun->addSkill(new Guanwei);
    panjun->addSkill(new Gongqing);

    General *duxi = new General(this, "duxi", "wei", 3);
    duxi->addSkill(new Quxi);
    duxi->addSkill(new QuxiDraw);
    duxi->addSkill(new Bixiong);
    duxi->addSkill(new BixiongClear);
    duxi->addSkill(new BixiongProhibit);
    related_skills.insertMulti("quxi", "#quxi");
    related_skills.insertMulti("bixiong", "#bixiong-clear");
    related_skills.insertMulti("bixiong", "#bixiong-prohibit");
    addMetaObject<QuxiCard>();

    General *ol_yangyi = new General(this, "ol_yangyi", "shu", 3);
    ol_yangyi->addSkill(new Juanxia("juanxia"));
    ol_yangyi->addSkill(new JuanxiaSlash("juanxia"));
    ol_yangyi->addSkill(new Dingcuo);
    related_skills.insertMulti("juanxia", "#juanxia-slash");

    General *tenyear_yangyi = new General(this, "tenyear_yangyi", "shu", 3);
    tenyear_yangyi->addSkill(new Juanxia("tenyearjuanxia"));
    tenyear_yangyi->addSkill(new JuanxiaSlash("tenyearjuanxia"));
    tenyear_yangyi->addSkill("dingcuo");
    related_skills.insertMulti("tenyearjuanxia", "#tenyearjuanxia-slash");

    General *xinpi = new General(this, "xinpi", "wei", 3);
    xinpi->addSkill(new Chijie);
    xinpi->addSkill(new Yinju);
    addMetaObject<YinjuCard>();

    General *ol_chendeng = new General(this, "ol_chendeng", "qun", 4);
    ol_chendeng->addSkill(new OLFengji);
    ol_chendeng->addSkill(new OLFengjiDraw);
    ol_chendeng->addSkill(new OLFengjiTargetMod);
    related_skills.insertMulti("olfengji", "#olfengji-draw");
    related_skills.insertMulti("olfengji", "#olfengji-target");

    General *ol_wangyun = new General(this, "ol_wangyun", "qun", 4);
    ol_wangyun->addSkill(new OLLianji);
    ol_wangyun->addSkill(new OLMoucheng);
    ol_wangyun->addSkill(new OLMouchengUse);
    ol_wangyun->addRelateSkill("tenyearjingong");
    related_skills.insertMulti("olmoucheng", "#olmoucheng-use");
    addMetaObject<OLLianjiCard>();

    General *second_ol_wangyun = new General(this, "second_ol_wangyun", "qun", 4);
    second_ol_wangyun->addSkill("ollianji");
    second_ol_wangyun->addSkill(new SecondOLMoucheng);
    second_ol_wangyun->addSkill(new SecondOLMouchengDamage);
    second_ol_wangyun->addRelateSkill("tenyearjingong");
    related_skills.insertMulti("secondolmoucheng", "#secondolmoucheng-damage");

    General *jin_yanghu = new General(this, "jin_yanghu", "jin", 4);
    jin_yanghu->addSkill(new JinHuaiyuan);
    jin_yanghu->addSkill(new JinHuaiyuanDeath);
    jin_yanghu->addSkill(new JinHuaiyuanKeep);
    jin_yanghu->addSkill(new JinHuaiyuanAttack);
    jin_yanghu->addSkill(new JinChongxin);
    jin_yanghu->addSkill(new JinDezhang);
    related_skills.insertMulti("jinhuaiyuan", "#jinhuaiyuan");
    related_skills.insertMulti("jinhuaiyuan", "#jinhuaiyuan-keep");
    related_skills.insertMulti("jinhuaiyuan", "#jinhuaiyuan-attack");
    addMetaObject<JinChongxinCard>();

    General *dongzhao = new General(this, "dongzhao", "wei", 3);
    dongzhao->addSkill(new Xianlve);
    dongzhao->addSkill(new XianlveEffect);
    dongzhao->addSkill(new Zaowang);
    related_skills.insertMulti("xianlve", "#xianlve-effect");
    addMetaObject<ZaowangCard>();

    General *sp_yiji = new General(this, "sp_yiji", "shu", 3);
    sp_yiji->addSkill(new Jijie);
    sp_yiji->addSkill(new Jiyuan);
    addMetaObject<JijieCard>();

    General *mamidi = new General(this, "mamidi", "qun", 6);
    mamidi->setStartHp(4);
    mamidi->addSkill(new Bingjie);
    mamidi->addSkill(new BingjieEffect);
    mamidi->addSkill(new Zhengding);
    related_skills.insertMulti("bingjie", "#bingjie");

    General *jin_zhanghua = new General(this, "jin_zhanghua", "jin", 3);
    jin_zhanghua->addSkill(new JinBihun);
    jin_zhanghua->addSkill(new JinJianhe);
    jin_zhanghua->addSkill(new JinChuanwu);
    jin_zhanghua->addSkill(new JinChuanwuSkill);
    addMetaObject<JinJianheCard>();



	skills << new JinWeishu;
}

ADD_PACKAGE(XhccSb)

LvemingCard::LvemingCard()
{
}

bool LvemingCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && to_select != Self && to_select->getEquips().length() < Self->getEquips().length();
}

void LvemingCard::onEffect(CardEffectStruct &effect) const
{
    Room *room = effect.from->getRoom();
    room->addPlayerMark(effect.from, "&lveming");
    QStringList nums;
    for (int i = 1; i < 14; i++) {
        nums << QString::number(i);
    }
    QString choice = room->askForChoice(effect.to, "lveming", nums.join("+"));
    LogMessage log;
    log.type = "#FumianFirstChoice";
    log.from = effect.to;
    log.arg = choice;
    room->sendLog(log);

    JudgeStruct judge;
    judge.pattern = ".";
    judge.who = effect.from;
    judge.reason = "lveming";
    judge.play_animation = false;
    room->judge(judge);

    int number = judge.pattern.toInt();

    if (number == choice.toInt()) {
        room->damage(DamageStruct("lveming", effect.from, effect.to, 2));
    } else {
        if (effect.to->isAllNude()) return;
        const Card *card = effect.to->getCards("hej").at(qrand() % effect.to->getCards("hej").length());
        CardMoveReason reason(CardMoveReason::S_REASON_EXTRACTION, effect.from->objectName());
        room->obtainCard(effect.from, card, reason, room->getCardPlace(card->getEffectiveId()) != Player::PlaceHand);
    }
}

class LvemingVS : public ZeroCardViewAsSkill
{
public:
    LvemingVS() : ZeroCardViewAsSkill("lveming")
    {
    }

    const Card *viewAs() const
    {
        return new LvemingCard;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("LvemingCard") && !player->getEquips().isEmpty();
    }
};

class Lveming : public TriggerSkill
{
public:
    Lveming() : TriggerSkill("lveming")
    {
        events << FinishJudge;
        view_as_skill = new LvemingVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent, Room *, ServerPlayer *, QVariant &data) const
    {
        JudgeStruct *judge = data.value<JudgeStruct *>();
        if (judge->reason != objectName()) return false;
        judge->pattern = QString::number(judge->card->getNumber());
        return false;
    }
};


TunjunCard::TunjunCard()
{
}

bool TunjunCard::targetFilter(const QList<const Player *> &targets, const Player *, const Player *) const
{
    return targets.isEmpty();
}

QList<int> TunjunCard::removeList(QList<int> equips, QList<int> ids) const
{
    foreach (int id, ids)
        equips.removeOne(id);
    return equips;
}

void TunjunCard::onEffect(CardEffectStruct &effect) const
{
    Room *room = effect.from->getRoom();
    room->doSuperLightbox(effect.from, "tunjun");
    room->removePlayerMark(effect.from, "@tunjunMark");

    int n = effect.from->getMark("&lveming");
    if (n <= 0) return;

    QList<int> weapon, armor, defensivehorse, offensivehorse, treasure, equips;
    foreach (int id, room->getDrawPile()) {
        equips << id;
        const Card *card = Sanguosha->getCard(id);
        if (card->isKindOf("Weapon"))
            weapon << id;
        else if (card->isKindOf("Armor"))
            armor << id;
        else if (card->isKindOf("DefensiveHorse"))
            defensivehorse << id;
        else if (card->isKindOf("OffensiveHorse"))
            offensivehorse << id;
        else if (card->isKindOf("Treasure"))
            treasure << id;
        else
            equips.removeOne(id);
    }
    if (equips.isEmpty()) return;

    QList<int> use_cards;
    for (int i = 0; i < n; i++) {
        if (equips.isEmpty()) break;
        int id = equips.at(qrand() % equips.length());
        use_cards << id;
        if (weapon.contains(id))
            equips = removeList(equips, weapon);
        else if (armor.contains(id))
            equips = removeList(equips, armor);
        else if (defensivehorse.contains(id))
            equips = removeList(equips, defensivehorse);
        else if (offensivehorse.contains(id))
            equips = removeList(equips, offensivehorse);
        else if (treasure.contains(id))
            equips = removeList(equips, treasure);
    }
    if (use_cards.isEmpty()) return;

    foreach (int id, use_cards) {
        if (effect.from->isDead()) return;
        const Card *card = Sanguosha->getCard(id);
        if (!card->isAvailable(effect.to)) continue;
        room->useCard(CardUseStruct(card, effect.to, effect.to), true);
    }
}

class Tunjun : public ZeroCardViewAsSkill
{
public:
    Tunjun() : ZeroCardViewAsSkill("tunjun")
    {
        frequency = Limited;
        limit_mark = "@tunjunMark";
    }

    const Card *viewAs() const
    {
        return new TunjunCard;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return player->getMark("@tunjunMark") > 0 && player->getMark("&lveming") > 0;
    }
};

TanbeiCard::TanbeiCard()
{
}

void TanbeiCard::onEffect(CardEffectStruct &effect) const
{
    if (effect.to->isDead()) return;
    Room *room = effect.from->getRoom();
    QStringList choices;
    if (!effect.to->isAllNude())
        choices << "get";
    choices << "nolimit";

    QString choice = room->askForChoice(effect.to, "tanbei", choices.join("+"), QVariant::fromValue(effect.from));
    if (choice == "get") {
        const Card *c = effect.to->getCards("hej").at(qrand() % effect.to->getCards("hej").length());
        CardMoveReason reason(CardMoveReason::S_REASON_EXTRACTION, effect.from->objectName());
        room->obtainCard(effect.from, c, reason, room->getCardPlace(c->getEffectiveId()) != Player::PlaceHand);
        room->addPlayerMark(effect.from, "tanbei_pro_from-Clear");
        room->addPlayerMark(effect.to, "tanbei_pro_to-Clear");
    } else {
        room->addPlayerMark(effect.from, "tanbei_from-Clear");
        room->addPlayerMark(effect.to, "tanbei_to-Clear");
    }
}

class Tanbei : public ZeroCardViewAsSkill
{
public:
    Tanbei() : ZeroCardViewAsSkill("tanbei")
    {
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("TanbeiCard");
    }

    const Card *viewAs() const
    {
        return new TanbeiCard;
    }
};


class TanbeiTargetMod : public TargetModSkill
{
public:
    TanbeiTargetMod() : TargetModSkill("#tanbei-target")
    {
        frequency = NotFrequent;
        pattern = "^SkillCard";
    }

    int getResidueNum(const Player *from, const Card *, const Player *to) const
    {
        if (from->getMark("tanbei_from-Clear") > 0 && to && to->getMark("tanbei_to-Clear") > 0)
            return 1000;
        else
            return 0;
    }

    int getDistanceLimit(const Player *from, const Card *, const Player *to) const
    {
        if (from->getMark("tanbei_from-Clear") > 0 && to && to->getMark("tanbei_to-Clear") > 0)
            return 1000;
        else
            return 0;
    }
};

class TanbeiPro : public ProhibitSkill
{
public:
    TanbeiPro() : ProhibitSkill("#tanbei-pro")
    {
    }

    bool isProhibited(const Player *from, const Player *to, const Card *card, const QList<const Player *> &) const
    {
        return from->getMark("tanbei_pro_from-Clear") > 0 && to->getMark("tanbei_pro_to-Clear") > 0 && !card->isKindOf("SkillCard");
    }
};

SidaoCard::SidaoCard()
{
    mute = true;
    target_fixed = true;
    will_throw = false;
    handling_method = Card::MethodUse;
}

void SidaoCard::onUse(Room *, CardUseStruct &) const
{
}

class SidaoVS : public OneCardViewAsSkill
{
public:
    SidaoVS() : OneCardViewAsSkill("sidao")
    {
        response_pattern = "@@sidao";
        response_or_use = true;
    }

    bool viewFilter(const Card *to_select) const
    {
        if (to_select->isEquipped()) return false;
        QString name = Self->property("sidao_target").toString();
        const Player *to = NULL;
        foreach (const Player *p, Self->getAliveSiblings()) {
            if (p->objectName() == name) {
                to = p;
                break;
            }
        }
        if (!to) return false;
        Snatch *snatch = new Snatch(to_select->getSuit(), to_select->getNumber());
        snatch->setSkillName("sidao");
        snatch->addSubcard(to_select);
        snatch->deleteLater();
        return snatch->targetFilter(QList<const Player *>(), to, Self) && !Self->isLocked(snatch) && !Self->isProhibited(to, snatch);
    }

    const Card *viewAs(const Card *originalcard) const
    {
        SidaoCard *c = new SidaoCard;
        c->addSubcard(originalcard);
        return c;
    }
};

class Sidao : public TriggerSkill
{
public:
    Sidao() : TriggerSkill("sidao")
    {
        events << CardFinished;
        view_as_skill = new SidaoVS;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.from->isDead() || use.card->isKindOf("SkillCard")) return false;
        foreach (ServerPlayer *p, use.to) {
            if (p == use.from || p->isDead()) continue;
            room->addPlayerMark(p, "sidao_" + use.from->objectName() + "-PlayClear");
            if (!p->isAllNude() && p->getMark("sidao_" + use.from->objectName() + "-PlayClear") == 2 && use.from->hasSkill(this) &&
                    use.from->getMark("sidao-PlayClear") <= 0) {
                room->setPlayerProperty(use.from, "sidao_target", p->objectName());
                const Card *c = room->askForUseCard(use.from, "@@sidao", "@sidao:" + p->objectName());
                if (!c) {
                    room->setPlayerProperty(use.from, "sidao_target", QString());
                    continue;
                }
                room->setPlayerProperty(use.from, "sidao_target", QString());
                room->addPlayerMark(use.from, "sidao-PlayClear");
                c = Sanguosha->getCard(c->getSubcards().first());
                Snatch *snatch = new Snatch(c->getSuit(), c->getNumber());
                snatch->setSkillName("sidao");
                snatch->addSubcard(c);
                snatch->deleteLater();
                room->useCard(CardUseStruct(snatch, use.from, p), true);
            }
        }
        return false;
    }
};

class SidaoTargetMod : public TargetModSkill
{
public:
    SidaoTargetMod() : TargetModSkill("#sidao-target")
    {
        frequency = NotFrequent;
        pattern = "Snatch";
    }

    int getDistanceLimit(const Player *, const Card *card, const Player *) const
    {
        if (card->getSkillName() == "sidao")
            return 1000;
        else
            return 0;
    }
};

class Jili : public TriggerSkill
{
public:
    Jili() : TriggerSkill("jili")
    {
        events << CardUsed << CardResponded;
        frequency = Frequent;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        const Card *card = NULL;
        if (event == CardUsed)
            card = data.value<CardUseStruct>().card;
        else
            card = data.value<CardResponseStruct>().m_card;
        if (card == NULL || card->isKindOf("SkillCard")) return false;

        room->addPlayerMark(player, "jili-Clear");
        int attackrange = player->getAttackRange();
        if (player->getMark("jili-Clear") == attackrange && player->hasSkill(this) && player->askForSkillInvoke(this, data)) {
            room->broadcastSkillInvoke(objectName());
            player->drawCards(attackrange, objectName());
        }
        return false;
    }
};

class Wangong : public TriggerSkill
{
public:
    Wangong() : TriggerSkill("wangong")
    {
        events << PreCardUsed << ConfirmDamage << EventAcquireSkill;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == ConfirmDamage) {
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.card->hasFlag("wangong_ConfirmDamage")) return false;
            LogMessage log;
            log.type = "#WangongDamage";
            log.from = player;
            log.to << damage.to;
            log.arg = objectName();
            log.arg2 = QString::number(++damage.damage);
            room->sendLog(log);
            room->notifySkillInvoked(player, objectName());
            room->broadcastSkillInvoke(objectName());
            data = QVariant::fromValue(damage);
        } else if (event == PreCardUsed) {
            if (player->getMark("&wangong") + player->getMark("wangong") <= 0) return false;
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card->isKindOf("Slash")) return false;
            room->setCardFlag(use.card, "wangong_ConfirmDamage");
            room->setPlayerMark(player, "&wangong", 0);
            room->setPlayerMark(player, "wangong", 0);
            if (!use.m_addHistory) return false;
            use.m_addHistory = false;
            room->addPlayerHistory(player, use.card->getClassName(), -1);
            data = QVariant::fromValue(use);
        } else {
            if (data.toString() != objectName()) return false;
            if (player->getMark("wangong") <= 0) return false;
            room->setPlayerMark(player, "wangong", 0);
            room->setPlayerMark(player, "&wangong", 1);
        }
        return false;
    }
};

class WangongRecord : public TriggerSkill
{
public:
    WangongRecord() : TriggerSkill("#wangong-record")
    {
        events << CardFinished << EventLoseSkill;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == EventLoseSkill) {
            if (player->isDead() || data.toString() != "wangong") return false;
            int n = player->getMark("&wangong");
            if (n <= 0) return false;
            room->setPlayerMark(player, "&wangong", 0);
            room->setPlayerMark(player, "wangong", 1);
        } else {
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.card->isKindOf("SkillCard")) return false;
            if (use.card->isKindOf("BasicCard")) {
                if (player->hasSkill("wangong", true))
                    room->setPlayerMark(player, "&wangong", 1);
                else
                    room->setPlayerMark(player, "wangong", 1);
            } else {
               room->setPlayerMark(player, "&wangong", 0);
               room->setPlayerMark(player, "wangong", 0);
            }
        }
        return false;
    }
};

class WangongTargetMod : public TargetModSkill
{
public:
    WangongTargetMod() : TargetModSkill("#wangong-target")
    {
    }

    int getDistanceLimit(const Player *from, const Card *, const Player *) const
    {
        if (from->hasSkill("wangong") && from->getMark("&wangong") + from->getMark("wangong") > 0)
            return 1000;
        else
            return 0;
    }
};

JuguanDialog *JuguanDialog::getInstance(const QString &object, const QString &card_names)
{
    static JuguanDialog *instance;
    if (instance == NULL || instance->objectName() != object)
        instance = new JuguanDialog(object, card_names);

    return instance;
}

JuguanDialog::JuguanDialog(const QString &object, const QString &card_names)
    : cards(card_names)
{
    setObjectName(object);
    setWindowTitle(Sanguosha->translate(object));
    group = new QButtonGroup(this);

    button_layout = new QVBoxLayout;
    setLayout(button_layout);
    connect(group, SIGNAL(buttonClicked(QAbstractButton *)), this, SLOT(selectCard(QAbstractButton *)));
}

bool JuguanDialog::MarkJudge(const QString &button_name) const
{
    bool judge = true;
    QString mark = objectName() + "_juguan_remove_" + button_name;
    foreach (QString m, Self->getMarkNames()) {
        if (m.startsWith(mark) && Self->getMark(m) > 0) {
            judge = false;
            break;
        }
    }
    return judge;
}

bool JuguanDialog::isButtonEnabled(const QString &button_name) const
{
    const Card *card = map[button_name];
    return !Self->isCardLimited(card, Card::MethodUse) && card->isAvailable(Self) && MarkJudge(button_name);
}

void JuguanDialog::popup()
{
    Self->tag.remove(objectName());
    foreach (QAbstractButton *button, group->buttons()) {
        button_layout->removeWidget(button);
        group->removeButton(button);
        delete button;
    }

    if (cards.isEmpty()) {
        emit onButtonClick();
        return;
    }

    QStringList names = cards.split(","), created;
    if (names.contains("all_slashs")) {
        names.removeOne("all_slashs");
        QStringList all_slashs = Sanguosha->getSlashNames();
        foreach (const QString name, all_slashs) {
            if (created.contains(name)) continue;
            created << name;
            Card *card = Sanguosha->cloneCard(name);
            if (!card) continue;
            card->setSkillName(objectName());
            card->setParent(this);
            button_layout->addWidget(createButton(card));
        }
    }

    foreach (const QString name, names) {
        if (created.contains(name)) continue;
        created << name;
        Card *card = Sanguosha->cloneCard(name);
        if (!card) continue;
        card->setSkillName(objectName());
        card->setParent(this);
        button_layout->addWidget(createButton(card));
    }

    bool has_enabled_button = false;
    foreach (QAbstractButton *button, group->buttons()) {
        bool enabled = isButtonEnabled(button->objectName());
        if (enabled)
            has_enabled_button = true;
        button->setEnabled(enabled);
    }
    if (!has_enabled_button) {
        emit onButtonClick();
        return;
    }

    exec();
}

void JuguanDialog::selectCard(QAbstractButton *button)
{
    const Card *card = map.value(button->objectName());
    Self->tag[objectName()] = QVariant::fromValue(card);
    emit onButtonClick();
    accept();
}

QAbstractButton *JuguanDialog::createButton(const Card *card)
{
    QCommandLinkButton *button = new QCommandLinkButton(Sanguosha->translate(card->objectName()));
    button->setObjectName(card->objectName());
    button->setToolTip(card->getDescription());

    map.insert(card->objectName(), card);
    group->addButton(button);

    return button;
}

JuguanCard::JuguanCard()
{
    mute = true;
    will_throw = false;
    handling_method = Card::MethodUse;
}

bool JuguanCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    const Card *_card = Self->tag.value("juguan").value<const Card *>();
    if (_card == NULL)
        return false;

    Card *card = Sanguosha->cloneCard(_card->objectName());
    card->setCanRecast(false);
    card->deleteLater();
    return card && card->targetFilter(targets, to_select, Self) && !Self->isProhibited(to_select, card, targets);
}

void JuguanCard::onUse(Room *room, CardUseStruct &card_use) const
{
    QString str = getUserString();
    if (str.isEmpty()) return;
    Card *card = Sanguosha->cloneCard(str);
    if (!card) return;
    card->addSubcards(subcards);
    card->setSkillName("juguan");
    room->setCardFlag(card, "juguan:" + card_use.from->objectName());
    card->deleteLater();
    room->useCard(CardUseStruct(card, card_use.from, card_use.to), true);
}

class JuguanVS : public OneCardViewAsSkill
{
public:
    JuguanVS() : OneCardViewAsSkill("juguan")
    {
        response_or_use = true;
    }

    bool viewFilter(const Card *to_select) const
    {
        if (to_select->isEquipped()) return false;
        const Card *c = Self->tag.value("juguan").value<const Card *>();
        if (!c || !c->isAvailable(Self)) return false;
        Card *card = Sanguosha->cloneCard(c->objectName());
        if (!card) return false;
        card->addSubcard(to_select);
        card->setSkillName("juguan");
        card->deleteLater();
        return card->isAvailable(Self) && !Self->isLocked(card, true);
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("JuguanCard") && !player->isKongcheng();
    }

    const Card *viewAs(const Card *originalCard) const
    {
        const Card *c = Self->tag.value("juguan").value<const Card *>();
        if (c && c->isAvailable(Self)) {
            JuguanCard *card = new JuguanCard;
            card->addSubcard(originalCard);
            card->setUserString(c->objectName());
            return card;
        }
        return NULL;
    }
};

class Juguan : public TriggerSkill
{
public:
    Juguan() : TriggerSkill("juguan")
    {
        events << DamageDone << EventPhaseChanging << DrawNCards;
        view_as_skill = new JuguanVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    QDialog *getDialog() const
    {
        return JuguanDialog::getInstance("juguan", "slash,duel");
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == DamageDone) {
            DamageStruct damage = data.value<DamageStruct>();
            if (damage.card && (damage.card->isKindOf("Slash") || damage.card->isKindOf("Duel"))) {
                QString name;
                foreach (QString flag, damage.card->getFlags()) {
                    if (!flag.startsWith("juguan:")) continue;
                    QStringList flags = flag.split(":");
                    if (flags.length() != 2) continue;
                    name = flags.last();
                    break;
                }
                if (!name.isEmpty())
                    room->addPlayerMark(damage.to, "&juguan+#" + name + "-Keep");
            }
            if (damage.from)
                room->setPlayerMark(damage.from, "&juguan+#" + damage.to->objectName() + "-Keep", 0);
        } else if (event == EventPhaseChanging) {
            if (data.value<PhaseChangeStruct>().to != Player::RoundStart) return false;
            int n = 0;
            QString mark = "&juguan+#" + player->objectName() + "-Keep";
            foreach (ServerPlayer *p, room->getAllPlayers(true)) {
                if (p->getMark(mark) > 0) {
                    n++;
                    room->setPlayerMark(p, mark, 0);
                }
            }
            if (n > 0 && player->isAlive())
                room->addPlayerMark(player, "juguan_draw-Clear", n);
        } else {
            if (player->isDead()) return false;
            int mark = 2 * player->getMark("juguan_draw-Clear");
            if (mark <= 0) return false;
            room->setPlayerMark(player, "juguan_draw-Clear", 0);

            LogMessage log;
            log.type = "#JuguanExtraDraw";
            log.from = player;
            log.arg = objectName();
            log.arg2 = QString::number(mark);
            room->sendLog(log);
            room->notifySkillInvoked(player, objectName());
            room->broadcastSkillInvoke(this);

            data = data.toInt() + mark;
        }
        return false;
    }
};

BeizhuCard::BeizhuCard()
{
}

bool BeizhuCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && to_select != Self && !to_select->isKongcheng();
}

void BeizhuCard::onEffect(CardEffectStruct &effect) const
{
    if (effect.from->isDead() || effect.to->isDead() || effect.to->isKongcheng()) return;

    Room *room = effect.from->getRoom();
    room->doGongxin(effect.from, effect.to, QList<int>(), "beizhu");

    QList<int> slashs;
    foreach (const Card *c, effect.to->getCards("h")) {
        if (c->isKindOf("Slash")) {
            slashs << c->getEffectiveId();
        }
    }
    if (slashs.isEmpty()) {
        if (!effect.from->canDiscard(effect.to, "he")) return;
        int card_id = room->askForCardChosen(effect.from, effect.to, "he", "beizhu", true, Card::MethodDiscard);
        room->throwCard(card_id, effect.to, effect.from);
        if (effect.from->isDead() || effect.to->isDead()) return;
        QList<int> slash_ids;
        foreach (int id, room->getDrawPile()) {
            if (Sanguosha->getCard(id)->isKindOf("Slash"))
                slash_ids << id;
        }
        if (slash_ids.isEmpty()) return;
        if (!effect.from->askForSkillInvoke("beizhu", QString("beizhu:" + effect.to->objectName()), false)) return;
        room->obtainCard(effect.to, slash_ids.at(qrand() % slash_ids.length()), true);
    } else {
        try {
            QVariantList list = effect.from->tag["beizhu_slash"].toList();
            foreach (int id, slashs) {
                //if (list.contains(QVariant(id))) continue;
                list << id;
            }
            effect.from->tag["beizhu_slash"] = list;
            foreach (int id, slashs) {
                const Card *slash = Sanguosha->getCard(id);
                if (!effect.to->canSlash(effect.from, slash, false)) continue;
                room->useCard(CardUseStruct(slash, effect.to, effect.from));
            }
            effect.from->tag.remove("beizhu_slash");
        }
        catch (TriggerEvent triggerEvent) {
            if (triggerEvent == TurnBroken || triggerEvent == StageChange)
                effect.from->tag.remove("beizhu_slash");
            throw triggerEvent;
        }
    }
}

class BeizhuVS : public ZeroCardViewAsSkill
{
public:
    BeizhuVS() : ZeroCardViewAsSkill("beizhu")
    {
    }

    const Card *viewAs() const
    {
        return new BeizhuCard;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        return !player->hasUsed("BeizhuCard");
    }
};

class Beizhu : public MasochismSkill
{
public:
    Beizhu() : MasochismSkill("beizhu")
    {
        view_as_skill = new BeizhuVS;
    }

    void onDamaged(ServerPlayer *player, const DamageStruct &damage) const
    {
        if (!damage.card || !damage.card->isKindOf("Slash")) return;
        QVariantList list = player->tag["beizhu_slash"].toList();
        if (!list.contains(damage.card->getEffectiveId())) return;
        list.removeOne(damage.card->getEffectiveId());
        player->tag["beizhu_slash"] = list;
        player->getRoom()->sendCompulsoryTriggerLog(player, objectName(), true, true);
        player->drawCards(damage.damage, objectName());
    }
};

class Zhuilie : public TriggerSkill
{
public:
    Zhuilie() : TriggerSkill("zhuilie")
    {
        events << TargetSpecified << ConfirmDamage;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == TargetSpecified) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card->isKindOf("Slash")) return false;
            foreach (ServerPlayer *p, use.to) {
                if (!player->inMyAttackRange(p)) {
                    room->sendCompulsoryTriggerLog(player, objectName(), true, true);
                    if (use.m_addHistory)
                        room->addPlayerHistory(player, use.card->getClassName(), -1);
                    JudgeStruct judge;
                    judge.reason = objectName();
                    judge.who = player;
                    judge.pattern = "Weapon,OffensiveHorse,DefensiveHorse";
                    judge.good = true;
                    room->judge(judge);

                    if (judge.isGood())
                        room->setCardFlag(use.card, "zhuilie_" + p->objectName());
                    else
                        room->loseHp(HpLostStruct(player, 1, objectName(), player));
                }
            }
        } else {
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.card || !damage.card->isKindOf("Slash") || damage.to->isDead()) return false;
            if (!damage.card->hasFlag("zhuilie_" + damage.to->objectName())) return false;
            room->setCardFlag(damage.card, "-zhuilie_" + damage.to->objectName());
            LogMessage log;
            log.type = damage.to->getHp() > 0 ? "#ZhuilieDamage" : "#ZhuiliePrevent";
            log.from = player;
            log.to << damage.to;
            log.arg = objectName();
            log.arg2 = QString::number(qMax(0, damage.to->getHp()));
            room->sendLog(log);
            if (damage.to->getHp() > 0) {
                damage.damage = damage.to->getHp();
                data = QVariant::fromValue(damage);
            } else
                return true;
            return false;
        }
        return false;
    }
};

class ZhuilieSlash : public TargetModSkill
{
public:
    ZhuilieSlash() : TargetModSkill("#zhuilie-slash")
    {
    }

    int getDistanceLimit(const Player *from, const Card *, const Player *) const
    {
        if (from->hasSkill("zhuilie"))
            return 1000;
        else
            return 0;
    }
};

class Yuanchou : public TriggerSkill
{
public:
    Yuanchou() : TriggerSkill("yuanchou")
    {
        events << CardUsed;
        frequency = Compulsory;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("Slash") || !use.card->isBlack()) return false;

        QList<ServerPlayer *> players;
        if (player->isAlive() && player->hasSkill(this))
            players << player;
        foreach (ServerPlayer *p, use.to) {
            if (p->hasSkill(this) && p != use.from)
                players << p;
        }
        room->sortByActionOrder(players);
        foreach (ServerPlayer *p, players)
            room->sendCompulsoryTriggerLog(p, this);

        QList<ServerPlayer *> playerss;
        if (players.contains(player)) {
            foreach (ServerPlayer *p, use.to) {
                playerss << p;
                p->addQinggangTag(use.card);
            }
        }
        foreach (ServerPlayer *p, players) {
            if (p == player || playerss.contains(p)) continue;
            p->addQinggangTag(use.card);
        }
        return false;
    }
};

class JueshengVS : public ZeroCardViewAsSkill
{
public:
    JueshengVS() : ZeroCardViewAsSkill("juesheng")
    {
    }

    const Card *viewAs() const
    {
        Duel *duel = new Duel(Card::NoSuit, 0);
        duel->setSkillName("juesheng");
        return duel;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        Duel *duel = new Duel(Card::NoSuit, 0);
        duel->setSkillName("juesheng");
        duel->deleteLater();
        return duel->isAvailable(player) && player->getMark("@jueshengMark") > 0;
    }
};

class Juesheng : public TriggerSkill
{
public:
    Juesheng() : TriggerSkill("juesheng")
    {
        events << PreCardUsed << DamageCaused << CardFinished << EventPhaseChanging;
        frequency = Limited;
        limit_mark = "@jueshengMark";
        view_as_skill = new JueshengVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    int getPriority(TriggerEvent event) const
    {
        if (event == PreCardUsed)
            return 5;
        return TriggerSkill::getPriority(event);
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == PreCardUsed) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card->isKindOf("Duel") || use.card->getSkillName() != objectName()) return false;

            room->removePlayerMark(player, "@jueshengMark");
            room->doSuperLightbox(player, objectName());

            QStringList targets;
            foreach (ServerPlayer *p, use.to)
                targets << p->objectName();
            room->setTag("Juesheng_" + use.card->toString(), targets);
        } else if (event == CardFinished) {
            CardUseStruct use = data.value<CardUseStruct>();
            room->removeTag("Juesheng_" + use.card->toString());
        } else if (event == EventPhaseChanging) {
            if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;
            if (player->isDead() || player->getMark("juesheng_mark-Keep") <= 0 || !player->hasSkill(this, true)) return false;
            room->detachSkillFromPlayer(player, objectName());
        } else if (event == DamageCaused) {
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.card || !damage.card->isKindOf("Duel") || damage.card->getSkillName() != objectName()) return false;

            QString name = damage.to->objectName();
            QStringList names = room->getTag("Juesheng_" + damage.card->toString()).toStringList();
            if (!names.contains(name)) return false;
            names.removeOne(name);
            room->setTag("Juesheng_" + damage.card->toString(), names);

            int x = damage.to->property("JueshengSlashNum").toInt();

            LogMessage log;
            log.type = "#JueshengDamage";
            log.from = damage.from;
            log.to << damage.to;
            log.arg = objectName();
            log.arg2 = QString::number(x);
            room->sendLog(log);

            if (x > 0) {
                damage.damage = x;
                data = QVariant::fromValue(damage);
            }
            if (!damage.to->hasSkill(objectName(), true)) {
                int flag = damage.to->getMark("juesheng_mark-Keep") <= 0;
                room->setPlayerMark(damage.to, "juesheng_mark-Keep", 1);
                room->acquireSkill(damage.to, objectName(), true, flag);
            }
            if (x <= 0)
                return true;
        }
        return false;
    }
};

class JueshengRecord : public TriggerSkill
{
public:
    JueshengRecord() : TriggerSkill("#juesheng")
    {
        events  << CardFinished;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (!use.card->isKindOf("Slash")) return false;
        int x = player->property("JueshengSlashNum").toInt();
        x++;
        room->setPlayerProperty(player, "JueshengSlashNum", x);
        return false;
    }
};

class Lulve : public PhaseChangeSkill
{
public:
    Lulve() : PhaseChangeSkill("lulve")
    {
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Play) return false;
        int num = player->getHandcardNum();
        QList<ServerPlayer *> targets;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->isKongcheng() || p->getHandcardNum() >= num) continue;
            targets << p;
        }
        if (targets.isEmpty()) return false;

        ServerPlayer *target = room->askForPlayerChosen(player, targets, objectName(), "@lulve-invoke", true, true);
        if (!target) return false;
        room->broadcastSkillInvoke(this);

        if (target->isDead()) return false;
        QStringList choices;
        if (!target->isKongcheng())
            choices << "give=" + player->objectName();
        choices << "fanmian=" + player->objectName();

        QString choice = room->askForChoice(target, objectName(), choices.join("+"), QVariant::fromValue(player));

        if (choice.startsWith("give")) {
            room->giveCard(target, player, target->handCards(), objectName(), false);
            if (player->isAlive())
                player->turnOver();
        } else {
            target->turnOver();
            if (target->isDead() || player->isDead()) return false;
            Slash *slash = new Slash(Card::NoSuit, 0);
            slash->setSkillName("_lulve");
            slash->deleteLater();
            if (!target->canSlash(player, slash, false)) return false;
            room->setCardFlag(slash, "YUANBEN");
            room->useCard(CardUseStruct(slash, target, player));
        }
        return false;
    }
};

class Zhuixi : public TriggerSkill
{
public:
    Zhuixi() : TriggerSkill("zhuixi")
    {
        events << DamageCaused;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (damage.to->isDead()) return false;

        bool from = damage.from->faceUp();
        bool to = damage.to->faceUp();
        if (from == to) return false;

        QList<ServerPlayer *> players;
        if (damage.from->hasSkill(this))
            players << damage.from;
        if (damage.to->hasSkill(this))
            players << damage.to;
        room->sortByActionOrder(players);

        foreach (ServerPlayer *p, players) {
            room->sendCompulsoryTriggerLog(p, this);
            ++damage.damage;
        }
        data = QVariant::fromValue(damage);
        return false;
    }
};

class JuemanVS : public ZeroCardViewAsSkill
{
public:
    JuemanVS() : ZeroCardViewAsSkill("jueman")
    {
        response_pattern = "@@jueman!";
    }

    const Card *viewAs() const
    {
        QString name = Self->property("JuemanCardName").toString();
        if (name.isEmpty()) return NULL;
        Card *c = Sanguosha->cloneCard(name, Card::NoSuit, 0);
        if (!c) return NULL;
        c->setSkillName("_jueman");
        return c;
    }
};

class Jueman : public TriggerSkill
{
public:
    Jueman() : TriggerSkill("jueman")
    {
        events << EventPhaseChanging;
        frequency = Compulsory;
        waked_skills = "#jueman";
        view_as_skill = new JuemanVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        if (data.value<PhaseChangeStruct>().to != Player::NotActive) return false;

        ServerPlayer *first = room->getTag("JuemanFirstUser").value<ServerPlayer *>();
        ServerPlayer *second = room->getTag("JuemanSecondUser").value<ServerPlayer *>();
        const Card *card = room->getTag("JuemanThirdCard").value<const Card *>();

        room->removeTag("JuemanFirstUser");
        room->removeTag("JuemanSecondUser");
        room->removeTag("JuemanThirdCard");

        if (!first || !second) return false;

        try {
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (p->isDead() || !p->hasSkill(this)) continue;
                if (first != p && second != p) {
                    if (!card) continue;
                    if (!card->isAvailable(p)) continue;

                    Card *c = Sanguosha->cloneCard(card->objectName(), Card::NoSuit, 0);
                    if (!c) continue;
                    c->setSkillName("_jueman");
                    c->deleteLater();

                    if (!c->targetFixed()) {
                        bool invoke = false;
                        foreach (ServerPlayer *pp, room->getAllPlayers()) {
                            if (p->canUse(c, pp, true)) {
                                invoke = true;
                                break;
                            }
                        }
                        if (!invoke) continue;
                    }

                    room->sendCompulsoryTriggerLog(p, this);

                    room->setPlayerProperty(p, "JuemanCardName", card->objectName());
                    const Card *jueman = room->askForUseCard(p, "@@jueman!", "@jueman:" + card->objectName());
                    //room->setPlayerProperty(p, "JuemanCardName", QString());

                    if (!jueman) {
                        if (c->targetFixed())
                            room->useCard(CardUseStruct(c, p, p), true);
                        else {
                            QList<ServerPlayer *> targets;
                            foreach (ServerPlayer *pp, room->getAllPlayers()) {
                                if (p->canUse(c, pp, true))
                                    targets << pp;
                            }
                            if (targets.isEmpty()) continue;
                            ServerPlayer *target = targets.at(qrand() % targets.length());
                            room->useCard(CardUseStruct(c, p, target), true);
                        }
                    }
                } else if ((first == p && second != p) || (first != p && second == p)) {
                    room->sendCompulsoryTriggerLog(p, this);
                    p->drawCards(1, objectName());
                }
            }

            room->removeTag("JuemanFirstUser");  //��������ʹ�õ���Ҳ�ᱻ��¼����Ҫ���tag
            room->removeTag("JuemanSecondUser");
            room->removeTag("JuemanThirdCard");
        }
        catch (TriggerEvent triggerEvent) {
            if (triggerEvent == TurnBroken || triggerEvent == StageChange) {
                room->removeTag("JuemanFirstUser");
                room->removeTag("JuemanSecondUser");
                room->removeTag("JuemanThirdCard");
            }
            throw triggerEvent;
        }
        return false;
    }
};

class JuemanRecord : public TriggerSkill
{
public:
    JuemanRecord() : TriggerSkill("#jueman")
    {
        events << PreCardUsed << PreCardResponded;
        frequency = Compulsory;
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
        const Card *c = NULL;
        if (event == PreCardUsed)
            c = data.value<CardUseStruct>().card;
        else {
            CardResponseStruct res = data.value<CardResponseStruct>();
            if (!res.m_isUse) return false;
            c = res.m_card;
        }
        if (!c || !c->isKindOf("BasicCard")) return false;

        ServerPlayer *first = room->getTag("JuemanFirstUser").value<ServerPlayer *>();
        ServerPlayer *second = room->getTag("JuemanSecondUser").value<ServerPlayer *>();
        const Card *card = room->getTag("JuemanThirdCard").value<const Card *>();

        if (!first) {
            room->setTag("JuemanFirstUser", QVariant::fromValue(player));
            return false;
        }

        if (!second) {
            room->setTag("JuemanSecondUser", QVariant::fromValue(player));
            return false;
        }

        if (!card)
            room->setTag("JuemanThirdCard", QVariant::fromValue(c));
        return false;
    }
};

OLLuanzhanCard::OLLuanzhanCard()
{
    mute = true;
}

bool OLLuanzhanCard::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    int n = Self->getMark("olluanzhan_target_num-Clear");
    return targets.length() < n && to_select->hasFlag("olluanzhan_canchoose");
}

void OLLuanzhanCard::onUse(Room *room, CardUseStruct &card_use) const
{
    foreach (ServerPlayer *p, card_use.to)
        room->setPlayerFlag(p, "olluanzhan_extratarget");
}

class OLLuanzhanVS : public ZeroCardViewAsSkill
{
public:
    OLLuanzhanVS() : ZeroCardViewAsSkill("olluanzhan")
    {
        response_pattern = "@@olluanzhan";
    }

    bool isEnabledAtPlay(const Player *) const
    {
        return false;
    }

    const Card *viewAs() const
    {
        if (Self->hasFlag("olluanzhan_now_use_collateral"))
            return new ExtraCollateralCard;
        else
            return new OLLuanzhanCard;
    }
};

class OLLuanzhan : public TriggerSkill
{
public:
    OLLuanzhan() : TriggerSkill("olluanzhan")
    {
        events << TargetSpecified << PreCardUsed;
        view_as_skill = new OLLuanzhanVS;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (event == PreCardUsed) {
            int n = player->getMark("&luanzhanMark") + player->getMark("luanzhanMark") + player->getMark("olluanzhanMark");
            if (n <= 0) return false;
            if (use.card->isKindOf("SkillCard")) return false;
            if (!use.card->isKindOf("Slash") && !(use.card->isBlack() && use.card->isNDTrick())) return false;
            if (use.card->isKindOf("Nullification")) return false;
            if (!use.card->isKindOf("Collateral") && use.card->targetFixed()) {
                bool canextra = false;
                foreach (ServerPlayer *p, room->getAlivePlayers()) {
                    if (use.card->isKindOf("AOE") && p == player) continue;
                    if (use.to.contains(p) || room->isProhibited(player, p, use.card)) continue;
                    canextra = true;
                    room->setPlayerFlag(p, "olluanzhan_canchoose");
                }
                if (canextra == false) return false;
                room->addPlayerMark(player, "olluanzhan_target_num-Clear", n);
                player->tag["olluanzhanData"] = data;
                if (!room->askForUseCard(player, "@@olluanzhan", QString("@luanzhan:%1::%2").arg(use.card->objectName()).arg(QString::number(n)))) {
                    player->tag.remove("olluanzhanData");
                    room->setPlayerMark(player, "olluanzhan_target_num-Clear", 0);
                    return false;
                }
                player->tag.remove("olluanzhanData");
                room->setPlayerMark(player, "olluanzhan_target_num-Clear", 0);
                QList<ServerPlayer *> add;
                foreach(ServerPlayer *p, room->getAlivePlayers()) {
                    if (p->hasFlag("olluanzhan_canchoose"))
                        room->setPlayerFlag(p, "-olluanzhan_canchoose");
                    if (p->hasFlag("olluanzhan_extratarget")) {
                        room->setPlayerFlag(p,"-olluanzhan_extratarget");
                        use.to.append(p);
                        add << p;
                    }
                }
                if (add.isEmpty()) return false;
                room->sortByActionOrder(add);
                LogMessage log;
                log.type = "#QiaoshuiAdd";
                log.from = player;
                log.to = add;
                log.card_str = use.card->toString();
                log.arg = "olluanzhan";
                room->sendLog(log);
                foreach(ServerPlayer *p, add)
                    room->doAnimate(QSanProtocol::S_ANIMATE_INDICATE, player->objectName(), p->objectName());

                room->sortByActionOrder(use.to);
                data = QVariant::fromValue(use);
            } else if (use.card->isKindOf("Collateral")) {
                for (int i = 1; i <= n; i++) {
                    bool canextra = false;
                    foreach (ServerPlayer *p, room->getAlivePlayers()) {
                        if (use.to.contains(p) || room->isProhibited(player, p, use.card)) continue;
                        if (use.card->targetFilter(QList<const Player *>(), p, player)) {
                            canextra = true;
                            break;
                        }
                    }
                    if (canextra == false) break;
					QStringList tos;
					tos.append(use.card->toString());
					foreach (ServerPlayer *t, use.to)
						tos.append(t->objectName());
					room->setPlayerProperty(player, "extra_collateral", tos.join("+"));
                    room->setPlayerFlag(player, "olluanzhan_now_use_collateral");
                    room->askForUseCard(player, "@@olluanzhan", QString("@luanzhan:%1::%2").arg(use.card->objectName()).arg(QString::number(n)));
                    room->setPlayerFlag(player, "-olluanzhan_now_use_collateral");
                    room->setPlayerProperty(player, "extra_collateral", QString());
					ServerPlayer *p = player->tag["ExtraCollateralTarget"].value<ServerPlayer *>();
					player->tag.remove("ExtraCollateralTarget");
					if (p) {
						LogMessage log;
						log.type = "#QiaoshuiAdd";
						log.from = player;
						log.to << p;
						log.card_str = use.card->toString();
						log.arg = "olluanzhan";
						room->sendLog(log);
						room->doAnimate(QSanProtocol::S_ANIMATE_INDICATE, player->objectName(), p->objectName());

						use.to.append(p);
						ServerPlayer *victim = p->tag["collateralVictim"].value<ServerPlayer *>();
						Q_ASSERT(victim != NULL);
						if (victim) {
							LogMessage log;
							log.type = "#CollateralSlash";
							log.from = player;
							log.to << victim;
							room->sendLog(log);
							room->doAnimate(QSanProtocol::S_ANIMATE_INDICATE, p->objectName(), victim->objectName());
						}
					}
                    room->sortByActionOrder(use.to);
                    data = QVariant::fromValue(use);
                }
            }
        } else {
            if (!use.card->isKindOf("Slash") && !(use.card->isBlack() && use.card->isNDTrick())) return false;
            int n = player->getMark("&luanzhanMark") + player->getMark("luanzhanMark") + player->getMark("olluanzhanMark");
            int length = use.to.length();
            if (length < n) {
                room->setPlayerMark(player, "luanzhanMark", 0);
                room->setPlayerMark(player, "olluanzhanMark", 0);
                room->setPlayerMark(player, "&luanzhanMark", floor(n / 2));
            }
        }
        return false;
    }
};

class OLLuanzhanTargetMod : public TargetModSkill
{
public:
    OLLuanzhanTargetMod() : TargetModSkill("#olluanzhan-target")
    {
        frequency = NotFrequent;
        pattern = ".";
    }

    int getExtraTargetNum(const Player *from, const Card *card) const
    {
        if (from->hasSkill("olluanzhan") && (card->isKindOf("Slash") || (card->isBlack() && card->isNDTrick())))
            return from->getMark("&luanzhanMark") + from->getMark("luanzhanMark") + from->getMark("olluanzhanMark");
        else
            return 0;
    }
};

class Ranshang : public TriggerSkill
{
public:
    Ranshang() : TriggerSkill("ranshang")
    {
        events << EventPhaseStart << Damaged;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == Damaged) {
            DamageStruct damage = data.value<DamageStruct>();
            if (damage.nature != DamageStruct::Fire) return false;
            room->sendCompulsoryTriggerLog(player, objectName(), true, true);
            //player->gainMark("@rsran", damage.damage);
            player->gainMark("&rsran", damage.damage);
        } else {
            if (player->getPhase() != Player::Finish || player->getMark("&rsran") <= 0) return false;
            room->sendCompulsoryTriggerLog(player, objectName(), true, true);
            room->loseHp(HpLostStruct(player, player->getMark("&rsran"), objectName(), player));
        }
        return false;
    }
};

class Hanyong : public TriggerSkill
{
public:
    Hanyong() : TriggerSkill("hanyong")
    {
        events << CardUsed << DamageCaused;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == CardUsed) {
            if (!player->hasSkill(this)) return false;
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card->isKindOf("ArcheryAttack") && !use.card->isKindOf("SavageAssault")) return false;
            if (player->getHp() >= room->getTag("TurnLengthCount").toInt()) return false;
            if (!player->askForSkillInvoke(this, data)) return false;
            room->broadcastSkillInvoke(objectName());
            room->setCardFlag(use.card, "hanyong");
        } else {
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.card || !damage.card->hasFlag(objectName()) || damage.to->isDead()) return false;
            ++damage.damage;
            data = QVariant::fromValue(damage);
        }
        return false;
    }
};

class Langxi : public PhaseChangeSkill
{
public:
    Langxi() : PhaseChangeSkill("langxi")
    {
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Start) return false;
        QList<ServerPlayer *> targets;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->getHp() <= player->getHp())
                targets << p;
        }
        if (targets.isEmpty()) return false;
        ServerPlayer *target = room->askForPlayerChosen(player, targets, objectName(), "@langxi-invoke", true, true);
        if (!target) return false;
        room->broadcastSkillInvoke(objectName());
        int n = qrand() % 3;
        if (n == 0) {
            LogMessage log;
            log.type = "#Damage";
            log.from = player;
            log.to << target;
            log.arg = QString::number(n);
            log.arg2 = "normal_nature";
            room->sendLog(log);
            return false;
        }
        room->damage(DamageStruct(objectName(), player, target, n));
        return false;
    }
};

class Yisuan : public TriggerSkill
{
public:
    Yisuan() : TriggerSkill("yisuan")
    {
        events << CardsMoveOneTime;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->getPhase() != Player::Play || player->getMark("yisuan-PlayClear") > 0) return false;
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if (move.to_place != Player::DiscardPile || !move.from || move.from != player) return false;
        if ((move.from_places.contains(Player::PlaceTable) && (move.reason.m_reason == CardMoveReason::S_REASON_USE ||
          move.reason.m_reason == CardMoveReason::S_REASON_LETUSE))) {
            const Card *card = move.reason.m_extraData.value<const Card *>();
            if (!card || !card->isKindOf("TrickCard")) return false;
            player->tag["yisuanForAI"] = QVariant::fromValue(card);
            bool invoke = player->askForSkillInvoke(this, QString("yisuan_invoke:%1").arg(card->objectName()));
            player->tag.remove("yisuanForAI");
            if (!invoke) return false;
            room->broadcastSkillInvoke(objectName());
            room->addPlayerMark(player, "yisuan-PlayClear");
            room->loseMaxHp(player, 1, "yisuan");
            if (player->isDead()) return false;
            room->obtainCard(player, card, true);
        }
        return false;
    }
};




XhccTzPackage::XhccTzPackage()
: Package("XhccTz")
{
    General *sp_panfeng = new General(this, "sp_panfeng", "qun", 4, true); // SP 029
    sp_panfeng->addSkill("kuangfu");

    General *ol_zhugedan = new General(this, "ol_zhugedan", "wei", 4);
    ol_zhugedan->addSkill("gongao");
    ol_zhugedan->addSkill(new OLJuyi);

    General *yanbaihu = new General(this, "yanbaihu", "qun", 4);
    yanbaihu->addSkill(new Zhidao);
    yanbaihu->addSkill(new ZhidaoPro);
    yanbaihu->addSkill(new SpJili);
    related_skills.insertMulti("zhidao", "#zhidao-pro");

    General *sp_zhangji = new General(this, "sp_zhangji", "qun", 4);
    sp_zhangji->addSkill(new Lveming);
    sp_zhangji->addSkill(new Tunjun);
    addMetaObject<LvemingCard>();
    addMetaObject<TunjunCard>();

    General *wutugu = new General(this, "wutugu", "qun", 15);
    wutugu->addSkill(new Ranshang);
    wutugu->addSkill(new Hanyong);

    General *lijue = new General(this, "lijue", "qun", 6, true, false, false, 4);
    lijue->addSkill(new Langxi);
    lijue->addSkill(new Yisuan);

    General *guosi = new General(this, "guosi", "qun", 4);
    guosi->addSkill(new Tanbei);
    guosi->addSkill(new TanbeiTargetMod);
    guosi->addSkill(new TanbeiPro);
    guosi->addSkill(new Sidao);
    guosi->addSkill(new SidaoTargetMod);
    related_skills.insertMulti("tanbei", "#tanbei-target");
    related_skills.insertMulti("tanbei", "#tanbei-pro");
    related_skills.insertMulti("sidao", "#sidao-target");
    addMetaObject<TanbeiCard>();
    addMetaObject<SidaoCard>();

    General *ol_tadun = new General(this, "ol_tadun", "qun", 4);
    ol_tadun->addSkill(new OLLuanzhan);
    ol_tadun->addSkill(new OLLuanzhanTargetMod);
    related_skills.insertMulti("olluanzhan", "#olluanzhan-target");
    related_skills.insertMulti("olluanzhan", "#luanzhan-mark");
    addMetaObject<OLLuanzhanCard>();

    General *shamoke = new General(this, "shamoke", "shu", 4);
    shamoke->addSkill(new Jili);

    General *huangzu = new General(this, "huangzu", "qun", 4);
    huangzu->addSkill(new Wangong);
    huangzu->addSkill(new WangongRecord);
    huangzu->addSkill(new WangongTargetMod);
    related_skills.insertMulti("wangong", "#wangong-record");
    related_skills.insertMulti("wangong", "#wangong-target");

    General *gaogan = new General(this, "gaogan", "qun", 4);
    gaogan->addSkill(new Juguan);
    addMetaObject<JuguanCard>();

    General *dingyuan = new General(this, "dingyuan", "qun", 4);
    dingyuan->addSkill(new Beizhu);
    addMetaObject<BeizhuCard>();

    General *wangshuang = new General(this, "wangshuang", "wei", 8);
    wangshuang->addSkill(new Zhuilie);
    wangshuang->addSkill(new ZhuilieSlash);
    related_skills.insertMulti("zhuilie", "#zhuilie-slash");

    General *fanjiangzhangda = new General(this, "fanjiangzhangda", "wu", 4);
    fanjiangzhangda->addSkill(new Yuanchou);
    fanjiangzhangda->addSkill(new Juesheng);
    fanjiangzhangda->addSkill(new JueshengRecord);
    related_skills.insertMulti("juesheng", "#juesheng");

    General *liangxing = new General(this, "liangxing", "qun", 4);
    liangxing->addSkill(new Lulve);
    liangxing->addSkill(new Zhuixi);

    General *ahuinan = new General(this, "ahuinan", "qun", 4);
    ahuinan->addSkill(new Jueman);
    ahuinan->addSkill(new JuemanRecord);

}

ADD_PACKAGE(XhccTz)

class FengpoRecord : public TriggerSkill
{
public:
    FengpoRecord() : TriggerSkill("#fengpo-record")
    {
        events << EventPhaseChanging << PreCardUsed;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target;
    }

    bool trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (triggerEvent == EventPhaseChanging) {
            if (data.value<PhaseChangeStruct>().to == Player::Play)
                room->setPlayerFlag(player, "-fengporec");
        } else {
            if (player->getPhase() != Player::Play)
                return false;

            const Card *c = NULL;
            if (triggerEvent == PreCardUsed)
                c = data.value<CardUseStruct>().card;

            if (c == NULL || c->isKindOf("SkillCard"))
                return false;
            
            if (triggerEvent == PreCardUsed && !player->hasFlag("fengporec"))
                room->setCardFlag(c, "fengporecc");

            room->setPlayerFlag(player, "fengporec");
        }

        return false;
    }
};

class Fengpo : public TriggerSkill
{
public:
    Fengpo() : TriggerSkill("fengpo")
    {
        events << TargetSpecified << DamageCaused << CardFinished;
    }

    bool trigger(TriggerEvent e, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (e == TargetSpecified) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.to.length() != 1) return false;
            if (use.card == NULL) return false;
            if (!use.card->isKindOf("Slash") && !use.card->isKindOf("Duel")) return false;
            if (!use.card->hasFlag("fengporecc")) return false;

            int n = 0;
            foreach (const Card *card, use.to.first()->getHandcards()) {
                if (card->getSuit() == Card::Diamond)
                    ++n;
            }

            QStringList choices;
            choices << "drawCards" << "addDamage" << "cancel";
            QString choice = room->askForChoice(player, objectName(), choices.join("+"), data);
            if (choice == "cancel") return false;
            room->broadcastSkillInvoke(objectName());
            if (choice == "drawCards") {
                if (n > 0)
                    player->drawCards(n, objectName());
            } else if (choice == "addDamage")
                player->tag["fengpoaddDamage" + use.card->toString()] = n;
        } else if (e == DamageCaused) {
            DamageStruct damage = data.value<DamageStruct>();
            if (damage.card == NULL || damage.from == NULL)
                return false;
            if (damage.from->tag.contains("fengpoaddDamage" + damage.card->toString()) && (damage.card->isKindOf("Slash") || damage.card->isKindOf("Duel"))) {
                damage.damage += damage.from->tag.value("fengpoaddDamage" + damage.card->toString()).toInt();
                data = QVariant::fromValue(damage);
                damage.from->tag.remove("fengpoaddDamage" + damage.card->toString());
            }
        } else if (e == CardFinished) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.to.length() != 1) return false;
            if (use.to.first()->isKongcheng()) return false;
            if (!use.card->isKindOf("Slash") || !use.card->isKindOf("Duel")) return false;
            if (player->tag.contains("fengpoaddDamage" + use.card->toString()))
                player->tag.remove("fengpoaddDamage" + use.card->toString());
        }
        return false;
    }
};

class SpManyi : public TriggerSkill
{
public:
    SpManyi() : TriggerSkill("spmanyi")
    {
        events << CardEffected;
        frequency = Compulsory;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardEffectStruct effect = data.value<CardEffectStruct>();
        if (effect.card->isKindOf("SavageAssault")) {
            room->broadcastSkillInvoke(objectName());
            room->notifySkillInvoked(player, objectName());
            LogMessage log;
            log.type = "#SkillNullify";
            log.from = player;
            log.arg = objectName();
            log.arg2 = "savage_assault";
            room->sendLog(log);
            return true;
        }
        return false;
    }
};

class Mansi : public TriggerSkill
{
public:
    Mansi() : TriggerSkill("mansi")
    {
        events << CardFinished << PreDamageDone;
        frequency = Frequent;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *, QVariant &data) const
    {
        if (event == CardFinished) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (!use.card->isKindOf("SavageAssault")) return false;
            QStringList names = room->getTag("MansiDamage" + use.card->toString()).toStringList();
            room->removeTag("MansiDamage" + use.card->toString());
            if (names.isEmpty()) return false;
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (p->isDead() || !p->hasSkill(this)) continue;
                if (!p->askForSkillInvoke(objectName())) continue;
                room->broadcastSkillInvoke(objectName());
                p->drawCards(names.length(), objectName());
            }
        } else {
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.card || !damage.card->isKindOf("SavageAssault")) return false;
            //QStringList names = damage.card->tag["MansiDamage"].toStringList();
            QStringList names = room->getTag("MansiDamage" + damage.card->toString()).toStringList();
            if (names.contains(damage.to->objectName())) return false;
            names << damage.to->objectName();
            //damage.card->tag["MansiDamage"] = names;
            room->setTag("MansiDamage" + damage.card->toString(), names);
        }
        return false;
    }
};

class Souying : public TriggerSkill
{
public:
    Souying() : TriggerSkill("souying")
    {
        events << DamageCaused;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        ServerPlayer *from = damage.from;
        ServerPlayer *to = damage.to;
        if (!from || !to || from->isDead() || to->isDead()) return false;
        room->addPlayerMark(from, "souying_damage_ " + to->objectName() + "-Clear");
        QList<ServerPlayer *> players;
        if (from->hasSkill(this) && to->isMale() && from->getMark("souying_damage_ " + to->objectName() + "-Clear") == 2)
            players << from;
        if (from->isMale() && to->hasSkill(this) && from->getMark("souying_damage_ " + to->objectName() + "-Clear") == 2 && !players.contains(to))
            players << to;
        if (players.isEmpty()) return false;
        room->sortByActionOrder(players);

        foreach (ServerPlayer *p, players) {
            if (p->isDead() || !p->hasSkill(this)) continue;
            if (!p->canDiscard(p, "h") || p->getMark("souying_used-Clear") > 0) continue;
            if (!room->askForCard(p, ".", "souying-invoke:" + to->objectName(), data, objectName())) continue;
            room->broadcastSkillInvoke(objectName());
            room->addPlayerMark(p, "souying_used-Clear");
            if (p == from) {
                LogMessage log;
                log.type = "#SouyingAdd";
                log.from = from;
                log.to << to;
                log.arg = QString::number(damage.damage);
                log.arg2 = QString::number(++damage.damage);
                room->sendLog(log);
            } else if (p == to) {
                LogMessage log;
                log.type = (damage.damage > 1) ? "#SouyingReduce" : "#SouyingPrevent";
                log.from = from;
                log.to << to;
                log.arg = QString::number(damage.damage);
                log.arg2 = QString::number(--damage.damage);
                room->sendLog(log);
                if (damage.damage <= 0)
                    return true;
            }
        }
        data = QVariant::fromValue(damage);
        return false;
    }
};

class Zhanyuan : public PhaseChangeSkill
{
public:
    Zhanyuan() : PhaseChangeSkill("zhanyuan")
    {
        frequency = Wake;
        waked_skills = "xili";
    }

    bool canWake(TriggerEvent, ServerPlayer *player, QVariant &, Room *room) const
    {
        if (player->getPhase() != Player::Start || player->getMark(objectName()) > 0) return false;
        if (player->canWake(objectName())) return true;
        int mark = player->getMark("&zhanyuan_num") + player->getMark("zhanyuan_num");
        if (mark <= 7) return false;
        LogMessage log;
        log.type = "#ZhanyuanWake";
        log.from = player;
        log.arg = objectName();
        log.arg2 = QString::number(mark);
        room->sendLog(log);
        return true;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        room->notifySkillInvoked(player, objectName());
        room->broadcastSkillInvoke(objectName());
        room->doSuperLightbox(player, objectName());
        room->addPlayerMark(player, objectName());
        if (room->changeMaxHpForAwakenSkill(player, 1, objectName())) {
            QList<ServerPlayer *> males;
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (p->isMale())
                    males << p;
            }
            if (males.isEmpty()) return false;
            ServerPlayer *male = room->askForPlayerChosen(player, males, objectName(), "@zhanyuan-invoke", true);
            if (!male) return false;
            room->doAnimate(1, player->objectName(), male->objectName());
            QList<ServerPlayer *> players;
            players << player;
            if (!players.contains(male))
                players << male;
            if (players.isEmpty()) return false;
            room->sortByActionOrder(players);
            foreach (ServerPlayer *p, players) {
                if (p->hasSkill("xili", true)) continue;
                room->handleAcquireDetachSkills(p, "xili");
            }
            if (player->hasSkill("mansi", true))
                room->handleAcquireDetachSkills(player, "-mansi");
        }
        return false;
    }
};

class ZhanyuanRecord : public TriggerSkill
{
public:
    ZhanyuanRecord(const QString &zhanyuan) : TriggerSkill("#" + zhanyuan), zhanyuan(zhanyuan)
    {
        events << CardsMoveOneTime;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        QString mansi = "mansi";
        if (zhanyuan == "secondzhanyuan") mansi = "secondmansi";
        if (move.to && move.to->isAlive() && move.to == player && move.to_place == Player::PlaceHand && move.reason.m_skillName == mansi) {
            if (player->hasSkill(zhanyuan, true))
                room->addPlayerMark(player, "&" + zhanyuan + "_num", move.card_ids.length());
            else
                room->addPlayerMark(player, zhanyuan + "_num", move.card_ids.length());
        }
        return false;
    }
private:
    QString zhanyuan;
};

class Xili : public TriggerSkill
{
public:
    Xili() : TriggerSkill("xili")
    {
        events << TargetSpecified << DamageCaused << CardFinished;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *, QVariant &data) const
    {
        if (event == TargetSpecified) {
            CardUseStruct use = data.value<CardUseStruct>();
            if (use.from->isDead() || !use.from->hasSkill(this, true) || !use.from->hasFlag("CurrentPlayer") || !use.card->isKindOf("Slash")) return false;
            foreach (ServerPlayer *p, room->getOtherPlayers(use.from)) {
                if (p->isDead() || !p->hasSkill(this, true) || !p->canDiscard(p, "h") || p->hasFlag("CurrentPlayer")) continue;
                if (!room->askForCard(p, ".", "xili-invoke", data, objectName())) continue;
                room->broadcastSkillInvoke(objectName());
                //int n = use.card->tag["XiliDamage"].toInt();
                //use.card->tag["XiliDamage"] = n + 1;
                int n = room->getTag("XiliDamage" + use.card->toString()).toInt();
                room->setTag("XiliDamage" + use.card->toString(), n + 1);
            }
        } else if (event == CardFinished) {
              CardUseStruct use = data.value<CardUseStruct>();
              if (use.card->isKindOf("SkillCard")) return false;
              //use.card->removeTag("XiliDamage");
              room->removeTag("XiliDamage" + use.card->toString());
        } else {
            DamageStruct damage = data.value<DamageStruct>();
            if (!damage.card || !damage.card->isKindOf("Slash") || damage.to->isDead()) return false;
            //int n = damage.card->tag["XiliDamage"].toInt(); //ai����ʱ�޷���ȡ���tag
            int n = room->getTag("XiliDamage" + damage.card->toString()).toInt();
            if (n <= 0) return false;
            damage.damage += n;
            data = QVariant::fromValue(damage);
        }
        return false;
    }
};

SecondMansiCard::SecondMansiCard()
{
    mute = true;
    target_fixed = true;
}

void SecondMansiCard::onUse(Room *room, CardUseStruct &card_use) const
{
    if (card_use.from->isKongcheng()) return;
    SavageAssault *sa = new SavageAssault(Card::SuitToBeDecided, 0);
    foreach (const Card *c, card_use.from->getHandcards())
        sa->addSubcard(c);
    sa->setSkillName("secondmansi");
    sa->deleteLater();
    if (!sa->isAvailable(card_use.from)) return;
    room->useCard(CardUseStruct(sa, card_use.from, QList<ServerPlayer *>()), true);
}

class SecondMansiVS : public ZeroCardViewAsSkill
{
public:
    SecondMansiVS() : ZeroCardViewAsSkill("secondmansi")
    {
    }

    const Card *viewAs() const
    {
        if (Self->isKongcheng()) return NULL;
        SavageAssault *sa = new SavageAssault(Card::SuitToBeDecided, 0);
        foreach (const Card *c, Self->getHandcards())
            sa->addSubcard(c);
        sa->setSkillName("secondmansi");
        sa->deleteLater();
        if (!sa->isAvailable(Self)) return NULL;
        //return sa;
        return new SecondMansiCard;
    }

    bool isEnabledAtPlay(const Player *player) const
    {
        SavageAssault *sa = new SavageAssault(Card::SuitToBeDecided, 0);
        foreach (const Card *c, player->getHandcards())
            sa->addSubcard(c);
        sa->setSkillName("secondmansi");
        sa->deleteLater();
        if (!sa->isAvailable(player)) return false;
        return !player->isKongcheng() && !player->hasUsed("SecondMansiCard");
    }
};

class SecondMansi : public MasochismSkill
{
public:
    SecondMansi() : MasochismSkill("secondmansi")
    {
        view_as_skill = new SecondMansiVS;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    void onDamaged(ServerPlayer *player, const DamageStruct &damage) const
    {
        if (!damage.card || !damage.card->isKindOf("SavageAssault")) return;
        Room *room = player->getRoom();
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p->isDead() || !p->hasSkill(this)) continue;
            room->sendCompulsoryTriggerLog(p, objectName(), true, true);
            p->drawCards(1, objectName());
        }
    }
};

class SecondSouying : public TriggerSkill
{
public:
    SecondSouying() : TriggerSkill("secondsouying")
    {
        events << TargetConfirmed;
    }

    bool triggerable(const ServerPlayer *target, Room *room) const
    {
        return target != NULL && room->hasCurrent();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.card->isKindOf("SkillCard")) return false;
        if (use.from != player) return false;
        if (use.to.length() != 1 || use.from->isDead()) return false;

        ServerPlayer *first = use.to.first();
        if (first == use.from || first->getMark("secondsouying_num_" + use.from->objectName() + first->objectName() + "-Clear") == 1) return false;

        QList<ServerPlayer *> huamans;
        if (use.from->hasSkill(this))
            huamans << use.from;
        if (first->hasSkill(this))
            huamans << first;
        if (huamans.isEmpty()) return false;
        room->sortByActionOrder(huamans);

        foreach (ServerPlayer *p, huamans) {
            if (p->isDead() || !p->hasSkill(this)) continue;
            if (p->getMark("secondsouying-Clear") > 0 || !p->canDiscard(p, "he")) return false;

            QString prompt = "@secondsouying-dis:" + use.card->objectName();
            if (p == first)
                prompt = "@secondsouying-dis2:" + use.card->objectName();

            if (!room->askForCard(p, "..", prompt, data, objectName())) continue;
            room->broadcastSkillInvoke(objectName());
            room->addPlayerMark(p, "secondsouying-Clear");

            if (p == use.from) {
                if (!room->CardInTable(use.card)) return false;
                room->obtainCard(use.from, use.card, true);
            } else {
                use.nullified_list << p->objectName();
                data = QVariant::fromValue(use);
            }
        }
        return false;
    }
};

class SecondSouyingRecord : public TriggerSkill
{
public:
    SecondSouyingRecord() : TriggerSkill("#secondsouying-record")
    {
        events << PreCardUsed;
    }
    bool triggerable(const ServerPlayer *target) const
    {
        return target && target->isAlive();
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.card->isKindOf("SkillCard")) return false;
        foreach (ServerPlayer *p, use.to)
            room->addPlayerMark(p, "secondsouying_num_" + use.from->objectName() + p->objectName() + "-Clear");
        return false;
    }
};

class SecondZhanyuan : public PhaseChangeSkill
{
public:
    SecondZhanyuan() : PhaseChangeSkill("secondzhanyuan")
    {
        frequency = Wake;
        waked_skills = "secondxili";
    }

    bool canWake(TriggerEvent, ServerPlayer *player, QVariant &, Room *room) const
    {
        if (player->getPhase() != Player::Start || player->getMark(objectName()) > 0) return false;
        if (player->canWake(objectName())) return true;
        int mark = player->getMark("&secondzhanyuan_num") + player->getMark("secondzhanyuan_num");
        if (mark <= 7) return false;
        LogMessage log;
        log.type = "#ZhanyuanWake";
        log.from = player;
        log.arg = objectName();
        log.arg2 = QString::number(mark);
        room->sendLog(log);
        return true;
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        room->notifySkillInvoked(player, objectName());
        room->broadcastSkillInvoke(objectName());
        room->doSuperLightbox(player, objectName());
        room->addPlayerMark(player, objectName());
        if (room->changeMaxHpForAwakenSkill(player, 1, objectName())) {
            room->recover(player, RecoverStruct("secondzhanyuan", player));
            QList<ServerPlayer *> males, geters;
            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                if (p->isMale())
                    males << p;
            }
            if (!males.isEmpty()) {
                ServerPlayer *male = room->askForPlayerChosen(player, males, objectName(), "@secondzhanyuan-invoke", true);
                if (male) {
                    room->doAnimate(1, player->objectName(), male->objectName());
                    geters << male;
                }
            }
            if (!geters.contains(player))
                geters << player;
            if (geters.isEmpty()) return false;
            room->sortByActionOrder(geters);

            foreach (ServerPlayer *p, geters) {
                if (p->hasSkill("secondxili", true)) continue;
                room->handleAcquireDetachSkills(p, "secondxili");
            }
            if (player->hasSkill("secondmansi", true))
                room->handleAcquireDetachSkills(player, "-secondmansi");
        }
        return false;
    }
};

class SecondXili : public TriggerSkill
{
public:
    SecondXili() : TriggerSkill("secondxili")
    {
        events << DamageCaused;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL && target->isAlive() && target->hasFlag("CurrentPlayer") && target->hasSkill(this, true);
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *, QVariant &data) const
    {
        DamageStruct damage = data.value<DamageStruct>();
        if (damage.to->hasSkill(this, true)) return false;

        foreach (ServerPlayer *p, room->getAllPlayers()) {
            if (p == damage.from || p->getMark("secondxili-Clear") > 0) continue;
            if (!damage.from || damage.from->isDead() || !damage.from->hasSkill(this, true)) return false;
            if (damage.to->isDead() || damage.to->hasSkill(this, true)) return false;

            if (p->isDead() || !p->hasSkill(this) || p->hasFlag("CurrentPlayer")) continue;
            if (!p->canDiscard(p, "he")) continue;
            if (!room->askForCard(p, "..", "@secondxili-dis:" + damage.to->objectName(), data, objectName())) continue;
            room->broadcastSkillInvoke(objectName());
            room->addPlayerMark(p, "secondxili-Clear");

            LogMessage log;
            log.type = "#SecondxiliDamage";
            log.from = damage.from;
            log.to << damage.to;
            log.arg = QString::number(damage.damage);
            log.arg2 = QString::number(++damage.damage);
            room->sendLog(log);

            data = QVariant::fromValue(damage);

            QList<ServerPlayer *> drawers;
            drawers << p << damage.from;
            room->sortByActionOrder(drawers);
            room->drawCards(drawers, 2, objectName());
        }
        return false;
    }
};

class Youyan : public TriggerSkill
{
public:
    Youyan() : TriggerSkill("youyan")
    {
        events << CardsMoveOneTime;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->getPhase() != Player::Play && player->getPhase() != Player::Discard) return false;
        QString phase = QString::number(int(player->getPhase()));
        if (player->getMark("youyan-" + phase + "Clear") > 0) return false;

        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();
        if ((move.reason.m_reason & CardMoveReason::S_MASK_BASIC_REASON) == CardMoveReason::S_REASON_DISCARD) {
            if (move.from != player || !(move.from_places.contains(Player::PlaceHand) || move.from_places.contains(Player::PlaceEquip)))
                return false;
            if (move.to_place != Player::DiscardPile) return false;

            QList<Card::Suit> suits;
            for (int i = 0; i < move.card_ids.length(); i++) {
                if (move.from_places.at(i) == Player::PlaceHand || move.from_places.at(i) == Player::PlaceEquip) {
                    const Card *card = Sanguosha->getCard(move.card_ids.at(i));
                    if (!suits.contains(card->getSuit()))
                        suits << card->getSuit();
                }
            }
            if (suits.length() >= 4) return false;

            if (!player->askForSkillInvoke(this, data)) return false;
            room->broadcastSkillInvoke(this);
            room->addPlayerMark(player, "youyan-" + phase + "Clear");

            QList<const Card *> cards;
            foreach (int id, room->getDrawPile()) {
                const Card *card = Sanguosha->getCard(id);
                if (suits.contains(card->getSuit())) continue;
                cards << card;
            }
            if (cards.isEmpty()) return false;

            DummyCard *dummy = new DummyCard;
            dummy->deleteLater();

            while (!cards.empty()) {
                const Card *card = cards.first();
                Card::Suit suit = card->getSuit();
                QList<const Card *> new_cards;
                foreach (const Card *c, cards) {
                    if (c->getSuit() != suit) continue;
                    new_cards << c;
                    cards.removeOne(c);
                }
                const Card *cd = new_cards.at(qrand() % new_cards.length());
                dummy->addSubcard(cd);
            }

            if (dummy->subcardsLength() == 0) return false;
            room->obtainCard(player, dummy, true);
        }
        return false;
    }
};

class Zhuihuan : public PhaseChangeSkill
{
public:
    Zhuihuan() : PhaseChangeSkill("zhuihuan")
    {
    }

    bool onPhaseChange(ServerPlayer *player, Room *room) const
    {
        if (player->getPhase() != Player::Finish) return false;
        ServerPlayer *target = room->askForPlayerChosen(player, room->getAlivePlayers(), objectName(), "", true, true);
        if (!target) return false;
        room->broadcastSkillInvoke(this);
        room->addPlayerMark(target, "&zhuihuan");
        return false;
    }
};

class ZhuihuanEffect : public TriggerSkill
{
public:
    ZhuihuanEffect() : TriggerSkill("#zhuihuan")
    {
        events << DamageDone << EventPhaseStart << Death;
    }

    bool triggerable(const ServerPlayer *target) const
    {
        return target != NULL;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (event == DamageDone) {
            DamageStruct damage = data.value<DamageStruct>();
            if (damage.to->isDead() || damage.to->getMark("&zhuihuan") <= 0 || !damage.from) return false;
            QStringList names = damage.to->tag["zhuihuan_damage_from"].toStringList();
            if (names.contains(damage.from->objectName())) return false;
            names << damage.from->objectName();
            damage.to->tag["zhuihuan_damage_from"] = names;
        } else if (event == EventPhaseStart) {
            if (player->isDead() || player->getPhase() != Player::Start) return false;
            room->setPlayerMark(player, "&zhuihuan", 0);
            QStringList names = player->tag["zhuihuan_damage_from"].toStringList();
            player->tag.remove("zhuihuan_damage_from");

            bool effect = false;

            foreach (QString name, names) {
                ServerPlayer *p = room->findChild<ServerPlayer *>(name);
                if (!p || p->isDead()) continue;

                if (!effect) {
                    effect = true;
                    LogMessage log;
                    log.type = "#ZhenguEffect";
                    log.arg = "zhuihuan";
                    log.from = player;
                    room->sendLog(log);
                    room->broadcastSkillInvoke("zhuihuan");
                }

                if (p->getHp() > player->getHp())
                    room->damage(DamageStruct("zhuihuan", player, p, 2));
                else {
                    DummyCard *dummy = new DummyCard();
                    dummy->deleteLater();

                    QList<int> discards;
                    foreach (int id, p->handCards()) {
                        if (p->canDiscard(p, id))
                            discards << id;
                    }
                    for (int i = 0; i < 2; i++) {
                        if (discards.isEmpty()) break;
                        int id = discards.at(qrand() % discards.length());
                        discards.removeOne(id);
                        dummy->addSubcard(id);
                    }
                    if (dummy->subcardsLength() == 0) {
                        LogMessage log;
                        log.type = "#ZhuihuanCantDiscard";
                        log.from = p;
                        room->sendLog(log);
                    } else
                        room->throwCard(dummy, p, NULL);
                }
            }
        } else if (event == Death) {
            DeathStruct death = data.value<DeathStruct>();
            if (death.who != player) return false;
            death.who->tag.remove("zhuihuan_damage_from");
        }
        return false;
    }
};

class JinZhefu : public TriggerSkill
{
public:
    JinZhefu() : TriggerSkill("jinzhefu")
    {
        events << CardFinished << PostCardResponded;
    }

    bool trigger(TriggerEvent event, Room *room, ServerPlayer *player, QVariant &data) const
    {
        if (player->hasFlag("CurrentPlayer")) return false;

        const Card *card = NULL;
        if (event == CardFinished)
            card = data.value<CardUseStruct>().card;
        else
            card = data.value<CardResponseStruct>().m_card;
        if (!card || !card->isKindOf("BasicCard")) return false;

        QList<ServerPlayer *> targets;
        foreach (ServerPlayer *p, room->getOtherPlayers(player)) {
            if (p->isKongcheng()) continue;
            targets << p;
        }
        if (targets.isEmpty()) return false;

        QString name = card->objectName();
        ServerPlayer *t = room->askForPlayerChosen(player, targets, objectName(), "@jinzhefu-invoke:" + name, true, true);
        if (!t) return false;
        player->peiyin(this);

        QString pattern = card->getClassName();
        if (card->isKindOf("Slash")) {
            pattern = "Slash";
            name = "slash";
        }

        t->tag["JinZhefuForAI"] = pattern;
        if (room->askForDiscard(t, objectName(), 1, 1, true, false, "@jinzhefu-discard:" + player->objectName() + "::" + name, pattern))
            return false;
        room->damage(DamageStruct(objectName(), player, t));
        return false;
    }
};

class JinYidu : public TriggerSkill
{
public:
    JinYidu() : TriggerSkill("jinyidu")
    {
        events << CardFinished;
    }

    bool trigger(TriggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
    {
        CardUseStruct use = data.value<CardUseStruct>();
        if (use.to.length() != 1) return false;
        if (use.card->isKindOf("Slash") || (use.card->isDamageCard() && use.card->isNDTrick())) {
            ServerPlayer *to = use.to.first();
            if (to->isKongcheng() || use.card->hasFlag("DamageDone_" + to->objectName())) return false;
            if (!player->askForSkillInvoke(this, to)) return false;
            player->peiyin(this);

            int ad = Config.AIDelay;
            Config.AIDelay = 0;
            to->setFlags("jinyidu_InTempMoving");

            QList<int> cards;
            for (int i = 0; i < 3; i++) {
                if (to->isKongcheng()) break;
                int id = room->askForCardChosen(player, to, "h", objectName(), false, Card::MethodNone, QList<int>(), i != 0);
                if (id < 0) break;
                cards << id;
                to->addToPile("#jinyidu", id, false);
            }
            foreach (int id, cards)
                room->moveCardTo(Sanguosha->getCard(id), to, Player::PlaceHand, false);

            to->setFlags("-jinyidu_InTempMoving");
            Config.AIDelay = ad;

            room->showCard(to, cards);

            Card::Color color = Sanguosha->getCard(cards.first())->getColor();
            foreach (int id, cards) {
                if (Sanguosha->getCard(id)->getColor() != color)
                    return false;
            }

            QList<int> to_throw;
            foreach (int id, cards) {
                if (!to->canDiscard(to, id)) continue;
                to_throw << id;
            }
            if (to_throw.isEmpty()) return false;

            DummyCard dummy(to_throw);
            room->throwCard(&dummy, to);
        }
        return false;
    }
};


XhccNsPackage::XhccNsPackage()
: Package("XhccNs")
{
    General *lingju = new General(this, "lingju", "qun", 3, false);
    lingju->addSkill("jieyuan");
    lingju->addSkill("fenxin");

    General *erqiao = new General(this, "erqiao", "wu", 3, false); // SP 021
    erqiao->addSkill(new Xingwu);
    erqiao->addSkill(new XingwuRecord);
    erqiao->addSkill(new Luoyan("luoyan"));
    related_skills.insertMulti("xingwu", "#xingwu");

    General *xingcai = new General(this, "xingcai", "shu", 3, false); // SP 028
    xingcai->addSkill(new Shenxian);
    xingcai->addSkill(new Qiangwu);
    xingcai->addSkill(new QiangwuTargetMod);
    related_skills.insertMulti("qiangwu", "#qiangwu-target");
    addMetaObject<QiangwuCard>();

    General *mayl = new General(this, "mayunlu", "shu", 4, false);
    mayl->addSkill("mashu");
    mayl->addSkill(new Fengpo);
    mayl->addSkill(new FengpoRecord);
    related_skills.insertMulti("fengpo", "#fengpo-record");

    General *dongbai = new General(this, "dongbai", "qun", 3, false);
    dongbai->addSkill(new Lianzhu("lianzhu"));
    dongbai->addSkill(new Xiahui("xiahui"));
    dongbai->addSkill(new XiahuiClear("xiahui"));
    related_skills.insertMulti("xiahui", "#xiahui-clear");
    addMetaObject<LianzhuCard>();

    General *ol_zhaoxiang = new General(this, "ol_zhaoxiang", "shu", 4, false);
    ol_zhaoxiang->addSkill(new OLFanghun);
    ol_zhaoxiang->addSkill(new FanghunDraw("olfanghun"));
    ol_zhaoxiang->addSkill(new OLFuhan);
    related_skills.insertMulti("olfanghun", "#olfanghun");
    addMetaObject<OLFanghunCard>();

    General *huaman = new General(this, "huaman", "shu", 3, false);
    huaman->addSkill(new SpManyi);
    huaman->addSkill(new Mansi);
    huaman->addSkill(new Souying);
    huaman->addSkill(new Zhanyuan);
    huaman->addSkill(new ZhanyuanRecord("zhanyuan"));
    huaman->addRelateSkill("xili");
    related_skills.insertMulti("zhanyuan", "#zhanyuan");

    General *second_huaman = new General(this, "second_huaman", "shu", 3, false);
    second_huaman->addSkill("spmanyi");
    second_huaman->addSkill(new SecondMansi);
    second_huaman->addSkill(new SecondSouying);
    second_huaman->addSkill(new SecondSouyingRecord);
    second_huaman->addSkill(new SecondZhanyuan);
    second_huaman->addSkill(new ZhanyuanRecord("secondzhanyuan"));
    second_huaman->addRelateSkill("secondxili");
    related_skills.insertMulti("secondsouying", "#secondsouying-record");
    related_skills.insertMulti("secondzhanyuan", "#secondzhanyuan");
    addMetaObject<SecondMansiCard>();

    General *yangwan = new General(this, "yangwan", "shu", 3, false);
    yangwan->addSkill(new Youyan);
    yangwan->addSkill(new Zhuihuan);
    yangwan->addSkill(new ZhuihuanEffect);
    related_skills.insertMulti("zhuihuan", "#zhuihuan");

    General *jin_guohuai = new General(this, "jin_guohuai", "jin", 3, false);
    jin_guohuai->addSkill(new JinZhefu);
    jin_guohuai->addSkill(new JinYidu);
    jin_guohuai->addSkill(new FakeMoveSkill("jinyidu"));
    related_skills.insertMulti("jinyidu", "#jinyidu-fake-move");

	skills << new Xili << new SecondXili;

}

ADD_PACKAGE(XhccNs)







