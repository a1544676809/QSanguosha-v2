#include "player.h"
#include "engine.h"
#include "room.h"
//#include "client.h"
#include "standard.h"
#include "settings.h"
#include "clientstruct.h"
#include "exppattern.h"
#include "wrapped-card.h"

Player::Player(QObject *parent)
    : QObject(parent), owner(false), general(NULL), general2(NULL),
    m_gender(General::Sexless), hp(-1), max_hp(-1), role("unknown"), state("online"),
	seat(0), player_seat(0), alive(true), phase(NotActive),
	equip_area(QList<int>()), equips(QList<const EquipCard *>()),
    //weapon(NULL), armor(NULL), defensive_horse(NULL), offensive_horse(NULL), treasure(NULL),
    face_up(true), chained(false),
    //hasweaponarea(true), hasarmorarea(true), hasdefensivehorsearea(true), hasoffensivehorsearea(true), hastreasurearea(true),
    hasjudgearea(true),
    role_shown(false), pile_open(QMap<QString, QStringList>())
{
	equip_area << 0 << 1 << 2 << 3 << 4;
	static QStringList areas;
	if(areas.isEmpty()) areas << "weapon_area" << "armor_area" << "defensive_horse_area" << "offensive_horse_area" << "treasure_area";
	foreach (int ea, equip_area) setProperty(areas[ea].toStdString().c_str(), true);
}

void Player::setScreenName(const QString &screen_name)
{
    this->screen_name = screen_name;
}

QString Player::screenName() const
{
    return screen_name;
}

bool Player::isOwner() const
{
    return owner;
}

void Player::setOwner(bool owner)
{
    if (this->owner != owner) {
        this->owner = owner;
        emit owner_changed(owner);
    }
}

bool Player::hasShownRole() const
{
    return role_shown;
}

void Player::setShownRole(bool shown)
{
    this->role_shown = shown;
}

void Player::setHp(int hp)
{
    if (this->hp != hp) {
        this->hp = hp;
        emit hp_changed();
    }
}

int Player::getHp() const
{
    return hp;
}

int Player::getMaxHp() const
{
    return max_hp;
}

void Player::setMaxHp(int max_hp)
{
    if (this->max_hp == max_hp)
        return;
    this->max_hp = max_hp;
    if (hp > max_hp)
        hp = max_hp;
    emit hp_changed();
}

int Player::getLostHp() const
{
    return max_hp - qMax(hp, 0);
}

bool Player::isWounded() const
{
	if (getKingdom() == "wu"){
		foreach (const Player *p, getAliveSiblings()) {
			if (p->hasFlag("CurrentPlayer") && p->hasLordSkill("guiming"))
				return true;
		}
	}
    return hp < 0 || hp < max_hp;
}

General::Gender Player::getGender() const
{
    return m_gender;
}

void Player::setGender(General::Gender gender)
{
    m_gender = gender;
}

bool Player::isMale() const
{
    return m_gender == General::Male;
}

bool Player::isFemale() const
{
    return m_gender == General::Female;
}

bool Player::isNeuter() const
{
    return m_gender == General::Neuter;
}

int Player::getSeat() const
{
    return seat;
}

void Player::setSeat(int seat)
{
    this->seat = seat;
}

int Player::getPlayerSeat() const
{
    return player_seat;
}

void Player::setPlayerSeat(int player_seat)
{
    this->player_seat = player_seat;
}

bool Player::isAdjacentTo(const Player *another) const
{
    if (seat<0||another->seat<0) return false;
    if (qAbs(seat-another->seat)==1) return true;
	int min = seat, max = seat;
	foreach (const Player *p, getAliveSiblings()) {
		if (p->seat<0) continue;
		min = qMin(min,p->seat);
		max = qMax(max,p->seat);
	}
    return (seat == min && another->seat == max)
        || (seat == max && another->seat == min);
}

bool Player::isAlive() const
{
    return alive;
}

bool Player::isDead() const
{
    return !alive;
}

void Player::setAlive(bool alive)
{
    this->alive = alive;
}

QString Player::getFlags() const
{
    return QStringList(flags.toList()).join("|");
}

QStringList Player::getFlagList() const
{
    return QStringList(flags.toList());
}

void Player::setFlags(const QString &flag)
{
    if (flag == ".")
        clearFlags();
    else{
		if (flag.startsWith("-")) {
			flags.remove(flag.mid(1));
		} else
			flags.insert(flag);
	}
}

bool Player::hasFlag(const QString &flag) const
{
    return flags.contains(flag);
}

void Player::clearFlags()
{
    flags.clear();
}

int Player::getAttackRange(bool include_weapon) const
{
    if (hasFlag("InfinityAttackRange") || getMark("InfinityAttackRange") > 0)
        return 1000;

    int range = Sanguosha->correctAttackRange(this, include_weapon, true);
    if (range >= 0) return range;

    range = 1;

    if (hasSkill("benshi"))
        include_weapon = false;

    if (include_weapon&&(marks["IgnoreArea0"]>0||hasWeaponArea())) {
        QStringList view_as_equips = property("View_As_Equips_List").toString().split("+");
		foreach (const Card *card, getEquips(0))
			view_as_equips << card->objectName();
		foreach (QString skill_name, skills + acquired_skills) {
			const ViewAsEquipSkill *vaes = Sanguosha->getViewAsEquipSkill(skill_name);
			if (vaes) view_as_equips << vaes->viewAsEquip(this).split(",");
		}
		if (view_as_equips.length()>0){
			bool origin = true;
			static QList<const Weapon *> weapons = Sanguosha->findChildren<const Weapon *>();
			foreach (const Weapon *w, weapons) {
				if (view_as_equips.contains(w->objectName()) || view_as_equips.contains(w->getClassName())){
					if(hasWeapon(w->objectName(),false)){
						if (origin){
							origin = false;
							range = w->getRange();
						}else
							range = qMax(range, w->getRange());
					}
				}
			}
		}
    }
    range += Sanguosha->correctAttackRange(this, include_weapon, false);
    return qMax(range, 0);
}

bool Player::inMyAttackRange(const Player *other, int distance_fix, bool chengwu) const
{
    if (attack_range_pair.contains(other)) return true;
    if (this == other) return false;

	if (other->property("inMyAttackRangeKingdoms").toString().split("+").contains(getKingdom()))
		return true;

	if (getKingdom() == "wu"){
		foreach (const Player *p, getAliveSiblings()) {
			if (p->hasLordSkill("zhaofu") && p->distanceTo(other) == 1)
				return true;
		}
	}

    if (chengwu && hasLordSkill("jinchengwu")) {
        foreach (const Player *p, getAliveSiblings()) {
            if (p->getKingdom() == "jin" && p->inMyAttackRange(other, distance_fix, false))
                return true;
        }
    }

    return distanceTo(other, distance_fix) <= getAttackRange();
}

bool Player::inMyAttackRange(const Player *other, QList<int> card_ids, bool chengwu) const
{
    int distance_fix = 0;
	const EquipCard *card = getWeapon();
    if (card && card_ids.contains(card->getEffectiveId())) {
        const Weapon *w = qobject_cast<const Weapon *>(card);
        distance_fix += w->getRange() - getAttackRange(false);
    }
	card = getOffensiveHorse();
    if (card && card_ids.contains(card->getEffectiveId())) {
        const Horse *oh = qobject_cast<const Horse *>(card);
        distance_fix -= oh->getCorrect();
    }
    return inMyAttackRange(other, distance_fix, chengwu);
}

void Player::setFixedDistance(const Player *player, int distance)
{
    fixed_distance.insert(player, distance);
}

void Player::removeFixedDistance(const Player *player, int distance)
{
    fixed_distance.remove(player, distance);
}

void Player::insertAttackRangePair(const Player *player)
{
    attack_range_pair.append(player);
}

void Player::removeAttackRangePair(const Player *player)
{
    attack_range_pair.removeOne(player);
}

int Player::distanceTo(const Player *other, int distance_fix) const
{
    if (!other || this == other)
        return 0;
	if(other->seat<0)
        return 999;

	int right = Sanguosha->correctDistance(this, other, true);
	if (right>0) return right;

    if (fixed_distance.contains(other)) {
        right = 10000;
        foreach (int d, fixed_distance.values(other)) {
            if (right > d) right = d;
        }
        return right;
    }

    right = qAbs(seat - other->seat);
    right = qMin(aliveCount() - right, right);

    right += Sanguosha->correctDistance(this, other);
    right += distance_fix;

    return qMax(right, 1);
}

void Player::setGeneral(const General *new_general)
{
    if (this->general != new_general) {
        this->general = new_general;

        if (new_general && kingdom.isEmpty())
            setKingdom(new_general->getKingdom());

        emit general_changed();
    }
}

void Player::setGeneralName(const QString &general_name)
{
    const General *new_general = Sanguosha->getGeneral(general_name);
    //Q_ASSERT(general_name.isEmpty() || new_general);
    if(new_general) setGeneral(new_general);
}

QString Player::getGeneralName() const
{
    if (general)
        return general->objectName();
    return QString();
}

void Player::setGeneral2Name(const QString &general_name)
{
    const General *new_general = Sanguosha->getGeneral(general_name);
    if (general2 != new_general) {
        general2 = new_general;

        emit general2_changed();
    }
}

QString Player::getGeneral2Name() const
{
    if (general2)
        return general2->objectName();
    return QString();
}

const General *Player::getGeneral2() const
{
    return general2;
}

QString Player::getState() const
{
    return state;
}

void Player::setState(const QString &state)
{
    if (this->state != state) {
        this->state = state;
        emit state_changed();
    }
}

void Player::setRole(const QString &role)
{
    if (this->role != role) {
        this->role = role;
        emit role_changed(role);
    }
}

QString Player::getRole() const
{
    return role;
}

Player::Role Player::getRoleEnum() const
{
    static QMap<QString, Role> role_map;
    if (role_map.isEmpty()) {
        role_map.insert("lord", Lord);
        role_map.insert("loyalist", Loyalist);
        role_map.insert("rebel", Rebel);
        role_map.insert("renegade", Renegade);
    }
    return role_map.value(role);
}

const General *Player::getAvatarGeneral() const
{
    if (general) return general;
    return Sanguosha->getGeneral(property("avatar").toString());
}

const General *Player::getGeneral() const
{
    return general;
}

bool Player::isLord() const
{
    return getRole() == "lord";
}

bool Player::hasSkill(const QString &skill_name, bool include_lose) const
{
    if(skills.contains(skill_name)||acquired_skills.contains(skill_name)
		||(!skill_name.isEmpty()&&property("pingjian_triggerskill").toString()==skill_name)){
		if(include_lose||hasEquipSkill(skill_name))
			return true;
		else{
			const Skill *skill = Sanguosha->getSkill(skill_name);
			if(skill) return !skill->isVisible()||skill->property("IgnoreInvalidity").toBool()||Sanguosha->correctSkillValidity(this, skill);
		}
	}
    return false;
}

bool Player::hasSkill(const Skill *skill, bool include_lose) const
{
    //Q_ASSERT(skill != NULL);
    return skill&&hasSkill(skill->objectName(), include_lose);
}

bool Player::hasSkills(const QString &skill_name, bool include_lose) const
{
    foreach(QString skill, skill_name.split("|")){
        bool checkpoint = true;
        foreach (QString sk, skill.split("+")) {
			checkpoint = hasSkill(sk, include_lose);
            if (!checkpoint) break;
        }
        if (checkpoint) return true;
    }
    return false;
}

bool Player::hasInnateSkill(const QString &skill_name) const
{
    if (general && general->hasSkill(skill_name))
        return true;

    return general2 && general2->hasSkill(skill_name);
}

bool Player::hasInnateSkill(const Skill *skill) const
{
    //Q_ASSERT(skill != NULL);
    return skill&&hasInnateSkill(skill->objectName());
}

bool Player::hasLordSkill(const QString &skill_name, bool include_lose) const
{
	if(isLord()){
		if (ServerInfo.EnableHegemony
		|| QString("06_3v3|06_XMode|02_1v1|03_1v2").contains(ServerInfo.GameMode)
		|| Config.value("WithoutLordskill", false).toBool())
			return false;
		return hasSkill(skill_name, include_lose);
	}else{
		if (hasSkill("weidi")) {
			foreach (const Player *player, getAliveSiblings()) {
				if (player->isLord()&&player->hasLordSkill(skill_name, true))
					return true;
			}
		}
		return acquired_skills.contains(skill_name)&&hasSkill(skill_name, include_lose);
	}/*

	if (!isLord() && hasSkill("weidi")) {
        foreach (const Player *player, getAliveSiblings()) {
            if (player->isLord()&&player->hasLordSkill(skill_name, true))
				return true;
        }
    }

    if (!hasSkill(skill_name, include_lose))
        return false;

    if (acquired_skills.contains(skill_name))
        return true;

    if (ServerInfo.EnableHegemony
	|| ServerInfo.GameMode == "06_3v3"
	|| ServerInfo.GameMode == "06_XMode"
	|| ServerInfo.GameMode == "02_1v1"
	|| ServerInfo.GameMode == "03_1v2"
	|| Config.value("WithoutLordskill", false).toBool())
        return false;

    return isLord() && skills.contains(skill_name);*/
}

bool Player::hasLordSkill(const Skill *skill, bool include_lose) const
{
    //Q_ASSERT(skill != NULL);
    return skill&&hasLordSkill(skill->objectName(), include_lose);
}

void Player::acquireSkill(const QString &skill_name)
{
    acquired_skills.append(skill_name);
}

void Player::detachSkill(const QString &skill_name)
{
    acquired_skills.removeOne(skill_name);
}

void Player::detachAllSkills()
{
    acquired_skills.clear();
}

void Player::addSkill(const QString &skill_name)
{
    skills << skill_name;
}

void Player::loseSkill(const QString &skill_name)
{
    skills.removeOne(skill_name);
}

QString Player::getPhaseString() const
{
    switch (phase) {
    case RoundStart: return "round_start";
    case Start: return "start";
    case Judge: return "judge";
    case Draw: return "draw";
    case Play: return "play";
    case Discard: return "discard";
    case Finish: return "finish";
    case NotActive:
    default:
        return "not_active";
    }
}

void Player::setPhaseString(const QString &phase_str)
{
    static QMap<QString, Phase> phase_map;
    if (phase_map.isEmpty()) {
        phase_map.insert("round_start", RoundStart);
        phase_map.insert("start", Start);
        phase_map.insert("judge", Judge);
        phase_map.insert("draw", Draw);
        phase_map.insert("play", Play);
        phase_map.insert("discard", Discard);
        phase_map.insert("finish", Finish);
        phase_map.insert("not_active", NotActive);
    }
    setPhase(phase_map.value(phase_str, NotActive));
}

static bool CompareByLocation(const EquipCard *a, const EquipCard *b)
{
    return a->location() <= b->location();
}

void Player::setEquip(const Card *equip)
{
    //const EquipCard *card = qobject_cast<const EquipCard *>(equip->getRealCard());
    //Q_ASSERT(card != NULL);
	equips << qobject_cast<const EquipCard *>(equip->getRealCard());
	/*switch (card->location()) {
    case EquipCard::WeaponLocation: weapon = equip; break;
    case EquipCard::ArmorLocation: armor = equip; break;
    case EquipCard::DefensiveHorseLocation: defensive_horse = equip; break;
    case EquipCard::OffensiveHorseLocation: offensive_horse = equip; break;
    case EquipCard::TreasureLocation: treasure = equip; break;
    }*/
	if (equips.length()>1)
		qStableSort(equips.begin(), equips.end(), CompareByLocation);
}

void Player::removeEquip(const Card *equip)
{
    //const EquipCard *card = qobject_cast<const EquipCard *>(Sanguosha->getEngineCard(equip->getId()));
    //const EquipCard *card = qobject_cast<const EquipCard *>(equip->getRealCard());
    //Q_ASSERT(card != NULL);
    foreach (const EquipCard *e, equips) {
        if (e->getEffectiveId()==equip->getEffectiveId())
			equips.removeAll(e);
    }
	/*switch (card->location()) {
    case EquipCard::WeaponLocation: weapon = NULL; break;
    case EquipCard::ArmorLocation: armor = NULL; break;
    case EquipCard::DefensiveHorseLocation: defensive_horse = NULL; break;
    case EquipCard::OffensiveHorseLocation: offensive_horse = NULL; break;
    case EquipCard::TreasureLocation: treasure = NULL; break;
    }*/
}

bool Player::hasEquip(const Card *card) const
{
    //Q_ASSERT(card != NULL);
    QList<int> ids;
    if (card->isVirtualCard())
        ids << card->getSubcards();
    else ids << card->getId();
    if (ids.isEmpty()) return false;
    foreach (int id, getEquipsId()) {
        if (ids.contains(id))
            return true;
    }
    return false;
}

bool Player::hasEquip() const
{
    return !equips.isEmpty();//weapon != NULL || armor != NULL || defensive_horse != NULL || offensive_horse != NULL || treasure != NULL;
}

const EquipCard *Player::getWeapon() const
{
    foreach (const EquipCard *e, equips) {
        if (e->location()==0) return e;
    }
	return NULL;//weapon;
}

const EquipCard *Player::getArmor() const
{
    foreach (const EquipCard *e, equips) {
        if (e->location()==1) return e;
    }
	return NULL;//armor;
}

const EquipCard *Player::getDefensiveHorse() const
{
    foreach (const EquipCard *e, equips) {
        if (e->location()==2) return e;
    }
    return NULL;//defensive_horse;
}

const EquipCard *Player::getOffensiveHorse() const
{
    foreach (const EquipCard *e, equips) {
        if (e->location()==3) return e;
    }
    return NULL;//offensive_horse;
}

const EquipCard *Player::getTreasure() const
{
    foreach (const EquipCard *e, equips) {
        if (e->location()==4) return e;
    }
    return NULL;//treasure;
}

QList<const Card *> Player::getEquips(int index) const
{
    QList<const Card *> _equips;
    foreach (const EquipCard *e, equips) {
        if (index<0||e->location()==index)
			_equips << e;
    }/*
    if (weapon)
        equips << weapon;
    if (armor)
        equips << armor;
    if (defensive_horse)
        equips << defensive_horse;
    if (offensive_horse)
        equips << offensive_horse;
    if (treasure)
        equips << treasure;*/
    return _equips;
}

QList<int> Player::getEquipsId() const
{
    QList<int> _equips;
    foreach (const EquipCard *e, equips)
        _equips << e->getEffectiveId();
    return _equips;
}

const EquipCard *Player::getEquip(int index) const
{
    foreach (const EquipCard *e, equips) {
        if (e->location()==index) return e;
    }/*
    WrappedCard *equip;
    switch (index) {
    case 0: equip = weapon; break;
    case 1: equip = armor; break;
    case 2: equip = defensive_horse; break;
    case 3: equip = offensive_horse; break;
    case 4: equip = treasure; break;
    default:
        return NULL;
    }
    if (equip != NULL)
        return qobject_cast<const EquipCard *>(equip->getRealCard());*/
    return NULL;
}

bool Player::viewAsEquip(const QString &equip_name) const
{
    QStringList view_as_equips = property("View_As_Equips_List").toString().split("+");
    if (view_as_equips.contains(equip_name)) return true;
    foreach (QString skill_name, skills + acquired_skills) {
		const ViewAsEquipSkill *vaes = Sanguosha->getViewAsEquipSkill(skill_name);
		if(vaes&&hasSkill(skill_name)){
			view_as_equips << vaes->viewAsEquip(this).split(",");
			if (view_as_equips.contains(equip_name)) return true;
		}
    }
	static QList<const EquipCard *> Equips = Sanguosha->findChildren<const EquipCard *>();
	foreach (const EquipCard *equip, Equips) {
		if (equip->isKindOf(equip_name.toStdString().c_str())) {
			if (view_as_equips.contains(equip->getClassName())) return true;
		}
	}
    return false;
}

bool Player::isLocked(const Card *card, bool isHandcard) const
{
	Card::HandlingMethod method = Card::MethodUse;
	if(Sanguosha->currentRoomState()->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE)
		method = Card::MethodResponse;
	return isCardLimited(card, method, isHandcard);
}

void Player::addEquipsNullified(const QString &pattern, bool single_turn)
{
	setCardLimitation("effect",pattern,single_turn);
}

void Player::removeEquipsNullified(const QString &pattern, bool single_turn)
{
    QString _pattern = pattern;
    if (!_pattern.endsWith("$1") && !_pattern.endsWith("$0"))
        _pattern = single_turn?_pattern+"$1":_pattern+"$0";
	removeCardLimitation("effect",_pattern);
}

bool Player::isEquipsNullified(const Card *card) const
{
    return isCardLimited(card,Card::MethodEffect);
}

bool Player::hasWeapon(const QString &weapon_name, bool need_area) const
{
    if (!alive||(need_area&&marks["IgnoreArea0"]<1&&!hasEquipArea(0))) return false;
	foreach (const Card *w, getEquips(0)) {
		if(w->objectName()==weapon_name||w->isKindOf(weapon_name.toStdString().c_str()))
			return !isEquipsNullified(w);
	}
	Card *wc = Sanguosha->cloneCard(weapon_name);
	if (wc){
		wc->deleteLater();
		if (!wc->isKindOf("Weapon")||isEquipsNullified(wc))
			return false;
	}
	return viewAsEquip(weapon_name);
}

bool Player::hasArmorEffect(const QString &armor_name, bool need_area) const
{
	if (!alive||(need_area&&marks["IgnoreArea1"]<1&&!hasEquipArea(1))||marks["Armor_Nullified"]>0)
        return false;
    if (armor_name.isEmpty()) {
		foreach (const Card *a, getEquips(1)) {
			if(!isEquipsNullified(a))
				return true;
		}
		QStringList view_as_equips = property("View_As_Equips_List").toString().split("+");
		foreach (QString skill_name, skills + acquired_skills) {
			const ViewAsEquipSkill *vaes = Sanguosha->getViewAsEquipSkill(skill_name);
			if(vaes&&hasSkill(skill_name)) view_as_equips << vaes->viewAsEquip(this).split(",");
		}
		foreach (QString an, view_as_equips) {
			Card *ac = Sanguosha->cloneCard(an);
			if (ac){
				ac->deleteLater();
				if (ac->isKindOf("Armor")&&!isEquipsNullified(ac))
					return true;
			}
		}
    } else {
		foreach (const Card *a, getEquips(1)) {
			if(a->objectName()==armor_name||a->isKindOf(armor_name.toStdString().c_str()))
				return !isEquipsNullified(a);
		}
		Card *ac = Sanguosha->cloneCard(armor_name);
		if (ac){
			ac->deleteLater();
			if (!ac->isKindOf("Armor")||isEquipsNullified(ac))
				return false;
		}
		return viewAsEquip(armor_name);
    }
	return false;
}

bool Player::hasDefensiveHorse(const QString &horse_name, bool need_area) const
{
    if (!alive||(need_area&&marks["IgnoreArea2"]<1&&!hasEquipArea(2))) return false;
	foreach (const Card *h, getEquips(2)) {
		if(h->objectName()==horse_name||h->isKindOf(horse_name.toStdString().c_str()))
			return !isEquipsNullified(h);
	}
	Card *hc = Sanguosha->cloneCard(horse_name);
	if (hc){
		hc->deleteLater();
		if (!hc->isKindOf("DefensiveHorse")||isEquipsNullified(hc))
			return false;
	}
	return viewAsEquip(horse_name);
}

bool Player::hasOffensiveHorse(const QString &horse_name, bool need_area) const
{
    if (!alive||(need_area&&marks["IgnoreArea3"]<1&&!hasEquipArea(3))) return false;
	foreach (const Card *h, getEquips(3)) {
		if(h->objectName()==horse_name||h->isKindOf(horse_name.toStdString().c_str()))
			return !isEquipsNullified(h);
	}
	Card *hc = Sanguosha->cloneCard(horse_name);
	if (hc){
		hc->deleteLater();
		if (!hc->isKindOf("OffensiveHorse")||isEquipsNullified(hc))
			return false;
	}
	return viewAsEquip(horse_name);
}

bool Player::hasTreasure(const QString &treasure_name, bool need_area) const
{
    if (!alive||(need_area&&marks["IgnoreArea4"]<1&&!hasEquipArea(4))) return false;
	foreach (const Card *t, getEquips(4)) {
		if(t->objectName()==treasure_name||t->isKindOf(treasure_name.toStdString().c_str()))
			return !isEquipsNullified(t);
	}
	Card *tc = Sanguosha->cloneCard(treasure_name);
	if (tc){
		tc->deleteLater();
		if (!tc->isKindOf("Treasure")||isEquipsNullified(tc))
			return false;
	}
	return viewAsEquip(treasure_name);
}

QList<const Card *> Player::getJudgingArea() const
{
    return judging_area;
}

QList<int> Player::getJudgingAreaID() const
{
    QList<int>ids;
    foreach(const Card *j, judging_area)
        ids << j->getEffectiveId();
    return ids;
}

Player::Phase Player::getPhase() const
{
    return phase;
}

void Player::setPhase(Phase phase)
{
    this->phase = phase;
    emit phase_changed();
}

bool Player::faceUp() const
{
    return face_up;
}

void Player::setFaceUp(bool face_up)
{
    if (this->face_up != face_up) {
        this->face_up = face_up;
        emit state_changed();
    }
}

int Player::getMaxCards() const
{
    int origin = Sanguosha->correctMaxCards(this, true);
    if (origin < 0) origin = qMax(hp, 0);
    if (general2&&Config.MaxHpScheme==3) {
        if (getMark("AwakenLostMaxHp")<1&&(general->getMaxHp()+general2->getMaxHp())%2!=0)
            origin += 1;
    }
    return qMax(origin+Sanguosha->correctMaxCards(this),0);
}

QString Player::getKingdom() const
{
    if (kingdom.isEmpty() && general)
        return general->getKingdom();
    else if (!kingdom.isEmpty()) {
        QStringList kins = kingdom.split("+");
        QString kin = kins.first();
        if (kin == "god" && kins.length() > 1) {
            foreach (QString king, kins)
                if (king != "god") return king;
        }
        return kin;
    }
    return QString();
}

void Player::setKingdom(const QString &kingdom)
{
    QString _kingdom = kingdom.split("+").first();
    if (this->kingdom != _kingdom) {
        this->kingdom = _kingdom;
        emit kingdom_changed();
    }
}

bool Player::isKongcheng() const
{
    return getHandcardNum() == 0;
}

bool Player::isNude() const
{
    return isKongcheng() && !hasEquip();
}

bool Player::isAllNude() const
{
    return isNude() && judging_area.isEmpty();
}

bool Player::canDiscard(const Player *to, const QString &flags) const
{
    if (!to || isDead() || to->isDead()) return false;/*
    static QChar handcard_flag('h');
    static QChar equip_flag('e');
    static QChar judging_flag('j');

    if (flags.contains(handcard_flag) && !to->isKongcheng()) return true;
    if (flags.contains(judging_flag) && !to->getJudgingArea().isEmpty()) return true;
    if (flags.contains(equip_flag)) {
        if (to->getDefensiveHorse() || to->getOffensiveHorse()) return true;
        if ((to->getWeapon() || to->getArmor() || to->getTreasure()) && (!to->hasSkill("qicai") || this == to)) return true;
    }*/
    if (flags.contains("h")){
		foreach (const Card *card, to->getHandcards())
			if (canDiscard(to,card->getEffectiveId())) return true;
	}
    if (flags.contains("e")){
		foreach (int id, to->getEquipsId())
			if (canDiscard(to,id)) return true;
	}
    if (flags.contains("j")){
		foreach (int id, to->getJudgingAreaID())
			if (canDiscard(to,id)) return true;
	}
    return false;
}

bool Player::canDiscard(const Player *to, int card_id) const
{
	const Card *c = Sanguosha->getCard(card_id);/*
    if (to->hasSkill("qicai") && this != to) {
        if ((to->getWeapon() && card_id == to->getWeapon()->getEffectiveId())
            || (to->getArmor() && card_id == to->getArmor()->getEffectiveId())
            || (to->getTreasure() && card_id == to->getTreasure()->getEffectiveId()))
            return false;
    } else if (this == to) {
        if (!getJudgingArea().contains(c) && isJilei(c))
            return false;
    }*/
	if (this==to) return !isCardLimited(c,Card::MethodDiscard);
	return Sanguosha->isCardLimited(this,c,Card::MethodDiscard)==NULL;
}

void Player::addDelayedTrick(const Card *trick)
{
    judging_area << trick;
}

void Player::removeDelayedTrick(const Card *trick)
{
    foreach (const Card *j, judging_area) {
        if (j->getEffectiveId() == trick->getEffectiveId())
            judging_area.removeOne(j);
    }
}

bool Player::containsTrick(const QString &trick_name) const
{
    foreach (const Card *trick, judging_area) {
        if (trick->objectName() == trick_name)
            return true;
    }
    return false;
}

bool Player::isChained() const
{
    return chained;
}

void Player::setChained(bool chained)
{
    if (this->chained != chained) {
        this->chained = chained;
        emit state_changed();
    }
}

void Player::addMark(const QString &mark, int add_num)
{
    int value = marks.value(mark, 0);
    value += add_num;
    setMark(mark, value);
}

void Player::removeMark(const QString &mark, int remove_num)
{
    int value = marks.value(mark, 0);
    value -= remove_num;
    setMark(mark, qMax(0, value));
}

void Player::setMark(const QString &mark, int value)
{
    if(value==0) marks.remove(mark);
	else marks[mark] = value;
}

int Player::getMark(const QString &mark) const
{
    return marks.value(mark, 0);
}

int Player::getHujia() const
{
    return getMark("@HuJia");
}

QStringList Player::getMarkNames() const
{
    return marks.keys();
}

bool Player::canSlash(const Player *other, const Card *slash, bool distance_limit,
    int rangefix, const QList<const Player *> &others) const
{
    if (!other || !other->isAlive())
        return false;
	if (!slash){
		Slash *newslash = new Slash(Card::NoSuit, 0);
		newslash->deleteLater();
		slash = newslash;
	}
    if (isCardLimited(slash,Card::MethodUse) || isProhibited(other, slash, others)) return false;
	if (attack_range_pair.contains(other)) return true;
	if(distance_limit){
		rangefix -= Sanguosha->correctCardTarget(TargetModSkill::DistanceLimit, this, slash, other);
		if (rangefix>-500) return inMyAttackRange(other, rangefix);
	}
	return this != other;
}

bool Player::canSlash(const Player *other, bool distance_limit, int rangefix, const QList<const Player *> &others) const
{
    return canSlash(other, NULL, distance_limit, rangefix, others);
}

int Player::getCardCount(bool include_equip, bool include_judging) const
{
    int count = getHandcardNum();
    if (include_equip) count += getEquips().length();
    if (include_judging) count += judging_area.length();
    return count;
}

QList<int> Player::getPile(const QString &pile_name) const
{
    return piles[pile_name];
}

QStringList Player::getPileNames() const
{
    /*QStringList names;
    foreach(QString pile_name, piles.keys())
        names.append(pile_name);*/
    return piles.keys();
}

QString Player::getPileName(int card_id) const
{
    foreach (QString pile_name, piles.keys()) {
        if (piles[pile_name].contains(card_id))
            return pile_name;
    }
    return QString();
}

bool Player::pileOpen(const QString &pile_name, const QString &player) const
{
    return pile_open[pile_name].contains(player);
}

void Player::setPileOpen(const QString &pile_name, const QString &player)
{
    if(player==".") pile_open[pile_name].clear();
	else if (!pile_open[pile_name].contains(player))
		pile_open[pile_name].append(player);
}

QList<int> Player::getHandPile() const
{
    QList<int> result;
    foreach (QString pile, getPileNames()) {
        if (pile=="wooden_ox"||pile.startsWith("&")) {
            foreach (int id, getPile(pile))
                result << id;
        }
    }
    return result;
}

void Player::addHistory(const QString &name, int times)
{
    history[name] += times;
}

int Player::getSlashCount() const
{/*
    return history.value("Slash", 0)
        + history.value("ThunderSlash", 0)
        + history.value("FireSlash", 0)
        + history.value("IceSlash", 0);*/
    int count = 0;
    QStringList classnames;
	static QList<const Slash *> slashs = Sanguosha->findChildren<const Slash *>();
    foreach (const Slash *slash, slashs) {
        QString classname = slash->getClassName();
        if (classnames.contains(classname)) continue;
        classnames << classname;
        count += history.value(classname, 0);
    }
    return count;
}

void Player::clearHistory(const QString &name)
{
    if (name.isEmpty()) history.clear();
    else history.remove(name);
}

bool Player::hasUsed(const QString &card_class, bool actual) const
{
    return usedTimes(card_class, actual) > 0;
}

int Player::usedTimes(const QString &card_class, bool actual) const
{
    if (!actual) {
        if (property("AllSkillNoLimitingTimes").toBool()) return 0;
        QStringList card_class_names = property("SkillNoLimitingTimes").toString().split("+");
        if (card_class_names.contains(card_class)) return 0;
    }
    return history.value(card_class, 0);
}

bool Player::hasEquipSkill(const QString &skill_name) const
{
	static QStringList equipsName;
	if(equipsName.isEmpty()){
		foreach (const EquipCard*ec, Sanguosha->findChildren<const EquipCard*>()){
			if(!equipsName.contains(ec->objectName())&&Sanguosha->getSkill(ec))
				equipsName.append(ec->objectName());
		}
	}
    return equipsName.contains(skill_name)&&(acquired_skills.contains(skill_name)||viewAsEquip(skill_name));
}

QSet<const TriggerSkill *> Player::getTriggerSkills() const
{
    QSet<const TriggerSkill *> skillList;
    foreach (QString skill_name, skills + acquired_skills) {
        const TriggerSkill *skill = Sanguosha->getTriggerSkill(skill_name);
        if (skill && !hasEquipSkill(skill_name))
            skillList << skill;
    }
    return skillList;
}

QSet<const Skill *> Player::getSkills(bool include_equip, bool visible_only) const
{
    return getSkillList(include_equip, visible_only).toSet();
}

QList<const Skill *> Player::getSkillList(bool include_equip, bool visible_only) const
{
    QList<const Skill *> skillList;
    foreach (QString skill_name, skills + acquired_skills) {
        const Skill *skill = Sanguosha->getSkill(skill_name);
        if (skill&&!skillList.contains(skill)&&(include_equip||!hasEquipSkill(skill_name))&&(!visible_only||skill->isVisible()))
            skillList << skill;
    }
    return skillList;
}

QSet<const Skill *> Player::getVisibleSkills(bool include_equip) const
{
    return getVisibleSkillList(include_equip).toSet();
}

QList<const Skill *> Player::getVisibleSkillList(bool include_equip) const
{
    return getSkillList(include_equip, true);
}

QStringList Player::getAcquiredSkills() const
{
    return acquired_skills;
}

QString Player::getSkillDescription() const
{
    QString description = QString();
    QList<const Skill *> basara_list;
    QStringList waked_skillList;
	const General *general = getGeneral();
	if (general) waked_skillList << general->getRelatedSkillNames();
	general = getGeneral2();
	if (general) waked_skillList << general->getRelatedSkillNames();
    if (getGeneralName() == "anjiang" || getGeneral2Name() == "anjiang") {
        foreach (QString basara_gen, property("basara_generals").toString().split("+")) {
			general = Sanguosha->getGeneral(basara_gen);
			if (general) basara_list.append(general->getVisibleSkillList());
        }
    }
    foreach (const Skill *skill, getVisibleSkillList()) {
        if (skill->isAttachedLordSkill() || basara_list.contains(skill))
            continue;
        QString desc = skill->getDescription(this);
		if (!hasSkill(skill)) desc = "<font color=\"#bab8ba\">"+desc+"</font>";
        description.append(QString("<b>%1</b>: %2<br/><br/>").arg(Sanguosha->translate(skill->objectName())).arg(desc));
		waked_skillList << skill->getWakedSkills().split(",");
    }
	foreach (QString sk_name, waked_skillList) {
		QString new_desc = Sanguosha->translate(":"+sk_name);
		const Skill *sk = Sanguosha->getSkill(sk_name);
		if (sk) {
			if (!sk->isVisible() || hasSkill(sk, true)) continue;
			new_desc = sk->getDescription(this);
		}
		if (new_desc==":"+sk_name) continue;
		new_desc = QString("<font color=\"#01A5AF\"><b>%1</b></font>: <font color=\"#01A5AF\">%2</font><br/><br/>")
			.arg(Sanguosha->translate(sk_name)).arg(new_desc);
		if (description.contains(new_desc)) continue;
		description.append(new_desc);
	}
    if (description.isEmpty()) description = tr("No skills");
	else description.replace("\n", "<br/>");
    return description;
}

bool Player::isProhibited(const Player *to, const Card *card, const QList<const Player *> &others) const
{
    return Sanguosha->isProhibited(this, to, card, others);
}

bool Player::isPindianProhibited(const Player *to) const
{
    return Sanguosha->isPindianProhibited(this, to);
}

bool Player::canSlashWithoutCrossbow(const Card *slash) const
{
	if(!slash){
		Slash *newslash = new Slash(Card::NoSuit, 0);
		newslash->deleteLater();
		slash = newslash;
	}
    int slash_count = getSlashCount();
    foreach (const Player *p, getAliveSiblings()) {
        if (slash_count <= Sanguosha->correctCardTarget(TargetModSkill::Residue, this, slash, p))
            return true;
    }
    return false;
}

void Player::setCardLimitation(const QString &limit_list, const QString &pattern, bool single_turn)
{
    QString _pattern = pattern;
    if (!pattern.endsWith("$1") && !pattern.endsWith("$0")) {
        QString symb = single_turn ? "$1" : "$0";
        _pattern = _pattern + symb;
    }
    foreach (QString limit, limit_list.split(",")) {
        Card::HandlingMethod method = Sanguosha->getCardHandlingMethod(limit);
        card_limitation[method] << _pattern;
    }
}

void Player::removeCardLimitation(const QString &limit_list, const QString &pattern)
{
    QString _pattern = pattern;
    if (!_pattern.endsWith("$1") && !_pattern.endsWith("$0"))
        _pattern = _pattern + "$0";
    foreach (QString limit, limit_list.split(",")) {
        Card::HandlingMethod method = Sanguosha->getCardHandlingMethod(limit);
        card_limitation[method].removeOne(_pattern);
    }
}

void Player::clearCardLimitation(bool single_turn)
{
    QList<Card::HandlingMethod> limit_type;
    limit_type << Card::MethodUse << Card::MethodResponse << Card::MethodDiscard
        << Card::MethodRecast << Card::MethodPindian << Card::MethodIgnore << Card::MethodEffect;
    foreach(Card::HandlingMethod method, limit_type){
        QStringList limit_patterns = card_limitation[method];
        foreach (QString pattern, limit_patterns) {
            if (!single_turn || pattern.endsWith("$1"))
                card_limitation[method].removeAll(pattern);
        }
    }
}

bool Player::isCardLimited(const Card *card, Card::HandlingMethod method, bool isHandcard) const
{
    if (method == Card::MethodNone) return false;
    if (card->inherits("SkillCard") && method == card->getHandlingMethod()) {
        foreach (int card_id, card->getSubcards()) {
            const Card *c = Sanguosha->getCard(card_id);
            foreach (QString pattern, card_limitation[method]) {
                QString _pattern = pattern.split("$").first();
                if (isHandcard) _pattern.replace("hand", ".");
                if (Sanguosha->matchExpPattern(_pattern,this, c)) return true;
            }
        }
    } else {
        foreach (QString pattern, card_limitation[method]) {
            QString _pattern = pattern.split("$").first();
            if (isHandcard) _pattern.replace("hand", ".");
            if (Sanguosha->matchExpPattern(_pattern,this, card)) return true;
        }
    }
    return Sanguosha->isCardLimited(this, card, method, isHandcard)!=NULL;
}

void Player::addQinggangTag(const Card *card)
{
    QStringList qinggang = tag["Qinggang"].toStringList();
    qinggang.append(card->toString());
    tag["Qinggang"] = qinggang;
	addEquipsNullified("Armor");
}

void Player::removeQinggangTag(const Card *card)
{
    QStringList qinggang = tag["Qinggang"].toStringList();
	foreach (QString qg, qinggang) {
		if(qg==card->toString()){
			qinggang.removeOne(qg);
			removeEquipsNullified("Armor");
			tag["Qinggang"] = qinggang;
		}
	}
}

void Player::copyFrom(Player *p)
{
    Player *b = this;
    Player *a = p;

    b->marks = QMap<QString, int>(a->marks);
    b->piles = QMap<QString, QList<int> >(a->piles);
    b->acquired_skills = QStringList(a->acquired_skills);
    b->flags = QSet<QString>(a->flags);
    b->history = QHash<QString, int>(a->history);
    b->m_gender = a->m_gender;

    b->hp = a->hp;
    b->max_hp = a->max_hp;
    b->kingdom = a->kingdom;
    b->role = a->role;
    b->seat = a->seat;
    b->alive = a->alive;

    b->phase = a->phase;/*
    b->weapon = a->weapon;
    b->armor = a->armor;
    b->defensive_horse = a->defensive_horse;
    b->offensive_horse = a->offensive_horse;
    b->treasure = a->treasure;*/
    b->equip_area = a->equip_area;
    b->equips = a->equips;
    b->face_up = a->face_up;
    b->chained = a->chained;
    b->judging_area = QList<const Card*>(a->judging_area);
    b->fixed_distance = QMultiHash<const Player *, int>(a->fixed_distance);
    b->card_limitation = QMap<Card::HandlingMethod, QStringList>(a->card_limitation);

    b->tag = QVariantMap(a->tag);
}

QList<const Player *> Player::getSiblings(bool include_self) const
{
    QList<const Player *> siblings;
    if (parent()) {
        siblings = parent()->findChildren<const Player *>();
        if(!include_self) siblings.removeOne(this);
    }
    return siblings;
}

QList<const Player *> Player::getAliveSiblings(bool include_self) const
{
    QList<const Player *> siblings = getSiblings(include_self);
    foreach (const Player *p, siblings) {
        if (!p->isAlive())
            siblings.removeOne(p);
    }
    return siblings;
}

bool Player::isNostalGeneral(const Player *p, const QString &general_name)
{
    static QStringList nostalMark;
    if (nostalMark.isEmpty())
        nostalMark << "nos_" << "tw_";
    foreach (const QString &s, nostalMark) {
        QString nostalName = s + general_name;
        if (p->getGeneralName().contains(nostalName) || (p->getGeneralName() != p->getGeneral2Name() && p->getGeneral2Name().contains(nostalName)))
            return true;
    }

    return false;
}

void Player::loseAttachLordSkill(const QString &skill_name )
{
    int nline = skill_name.indexOf("-");
    if (nline == -1) nline = skill_name.indexOf("_");
    QString engskillname = skill_name.left(nline);
    //find the lordskill that the lord owns from the attached skill. e.g. find "huangtian" of zhangjiao
    //from "huangtian_attach" of othen "qun" hero by splitting the "-" or "_";
    bool remove = true;
    
    foreach (const Player* p, getSiblings()) {
        const General* general = p->getGeneral();
        if (general->hasSkill(engskillname)) {
            remove = false;
            break;
        } else {
            if (general->hasSkill("weidi") && isLord() && hasSkill(engskillname)) {
                remove = false;
                break;
            }
            if (general->hasSkill("weiwudi_guixin") && p->hasSkill(engskillname)) {
                remove = false;
                break;
            }
        }
        if (p->getGeneral2()) {
            const General* general2 = p->getGeneral2();
            if (general2->hasSkill(engskillname)) {
                remove = false;
                break;
            } else {
                if (general2->hasSkill("weidi") && isLord() && hasSkill(engskillname)) {
                    remove = false;
                    break;
                }
                if (general2->hasSkill("weiwudi_guixin") && p->hasSkill(engskillname)) {
                    remove = false;
                    break;
                }
            }
        }
    }
    if (remove)
        loseSkill(skill_name);
}

bool Player::hasEquipArea(int i) const
{
    if (i == 0) return hasWeaponArea();
    else if (i == 1) return hasArmorArea();
    else if (i == 2) return hasDefensiveHorseArea();
    else if (i == 3) return hasOffensiveHorseArea();
    else if (i == 4) return hasTreasureArea();
    return false;
}

bool Player::hasEquipArea() const
{
    foreach (int i, equip_area) {
		if(hasEquipArea(i))
			return true;
	}
	return false;
}

bool Player::hasWeaponArea() const
{
    return equip_area.contains(0)&&weapon_area;
}

void Player::setWeaponArea(bool flag)
{
	setEquipArea(0,flag);
}

bool Player::hasArmorArea() const
{
    return equip_area.contains(1)&&armor_area;
}

void Player::setArmorArea(bool flag)
{
	setEquipArea(1,flag);
}

bool Player::hasDefensiveHorseArea() const
{
    return equip_area.contains(2)&&defensive_horse_area;
}

void Player::setDefensiveHorseArea(bool flag)
{
	setEquipArea(2,flag);
}

bool Player::hasOffensiveHorseArea() const
{
    return equip_area.contains(3)&&offensive_horse_area;
}

void Player::setOffensiveHorseArea(bool flag)
{
	setEquipArea(3,flag);
}

bool Player::hasTreasureArea() const
{
    return equip_area.contains(4)&&treasure_area;
}

void Player::setTreasureArea(bool flag)
{
	setEquipArea(4,flag);
}

void Player::setEquipArea(int i, bool flag)
{
    if (flag){
		if (!equip_area.contains(i)) equip_area << i;
	}else equip_area.removeOne(i);
    if (i == 0) weapon_area = equip_area.contains(0);
    else if (i == 1) armor_area = equip_area.contains(1);
    else if (i == 2) defensive_horse_area = equip_area.contains(2);
    else if (i == 3) offensive_horse_area = equip_area.contains(3);
    else if (i == 4) treasure_area = equip_area.contains(4);
}

void Player::addEquipArea(int i)
{
    equip_area << i;
}

int Player::getEquipArea(int i)
{
    int n = 0;
	foreach (int ea, equip_area) {
		if (i<0||ea==i) n++;
	}
	return n;
}

bool Player::hasJudgeArea() const
{
    return hasjudgearea;
}

void Player::setJudgeArea(bool flag)
{
    this->hasjudgearea = flag;
}

bool Player::canPindian(const Player *target, bool except_self) const
{
    if (isDead() || isKongcheng() || !target || target->isDead() || target->isKongcheng()) return false;
    if (except_self && this == target) return false;
    if (isPindianProhibited(target)) return false;
    return true;
}

bool Player::canPindian(bool except_self) const
{
    if (isDead() || isKongcheng()) return false;
    //if (isPindianProhibited(NULL)) return false;
    QList<const Player *> players = getAliveSiblings();
    players << this;
    foreach (const Player *p, players) {
        if (canPindian(p, except_self))
            return true;
    }
    return false;
}

bool Player::canBePindianed(bool except_self) const
{
    if (isDead() || isKongcheng()) return false;
    QList<const Player *> players = getAliveSiblings();
    players << this;
    foreach (const Player *p, players) {
        if (p->canPindian(this, except_self))
            return true;
    }
    return false;
}

bool Player::isYourFriend(const Player *fri) const
{
    if (role == "renegade") return this == fri;
    return fri->getRole().startsWith(role.at(0));
}

bool Player::isWeidi() const
{
    return !isLord() && hasSkill("weidi");
}

int Player::getChangeSkillState(const QString &skill_name) const
{
    QString str = "ChangeSkill_" + skill_name + "_State";
    int n = property(str.toStdString().c_str()).toInt();
    if (n <= 0) n = 1;
    return n;
}

bool Player::hasCard(const Card *card) const
{
    return card && hasCard(card->getEffectiveId());
}

bool Player::hasCard(int id) const
{
	foreach (const Card *card, getHandcards())
		if (card->getEffectiveId() == id) return true;
	return getEquipsId().contains(id);
}

QList<int> Player::handCards() const
{
    QList<int> cardIds;
    foreach(const Card *card, getHandcards())
        cardIds << card->getEffectiveId();
    return cardIds;
}

QList<int> Player::getdrawPile() const
{
    QObject *room = Sanguosha->currentRoomObject();
	if(room){
		Room *serverRoom = qobject_cast<Room *>(room);
		if(serverRoom) return serverRoom->getDrawPile();
	}
	return QList<int>();//ListS2I(property("PlayerWantToGetDrawPile").toString().split("+"));
}

QList<int> Player::getdiscardPile() const
{
    QObject *room = Sanguosha->currentRoomObject();
	if(room){
		Room *serverRoom = qobject_cast<Room *>(room);
		if(serverRoom) return serverRoom->getDiscardPile();
	}
	return QList<int>();// ListS2I(property("PlayerWantToGetDiscardPile").toString().split("+"));
}

QString Player::getDeathReason() const
{
    return property("My_Death_Reason").toString();
}

bool Player::isJieGeneral() const
{
    if (getGeneralName().startsWith("tenyear_") || getGeneral2Name().startsWith("tenyear_"))
        return true;
    if (getGeneralName().startsWith("ol_") || getGeneral2Name().startsWith("ol_"))
        return true;
    if (getGeneralName().startsWith("second_ol_") || getGeneral2Name().startsWith("second_ol_"))
        return true;
    if (getGeneralName().startsWith("mobile_") || getGeneral2Name().startsWith("mobile_"))
        return true;/*
    QString translate, translate2;
    if (translate.startsWith("界") || translate2.startsWith("界")) return true;
    if (translate.startsWith("OL界") || translate2.startsWith("OL界")) return true;
    if (translate.startsWith("手杀界") || translate2.startsWith("手杀界")) return true;
    if ((translate.startsWith("界") && translate.endsWith("-手杀")) ||
            (translate2.startsWith("界") && translate2.endsWith("-手杀"))) return true;*/
    return false;
}

bool Player::isJieGeneral(const QString &name, const QString &except_name) const
{
    if (!isJieGeneral()) return false;

    if (except_name != QString()) {
        if (getGeneralName().contains(except_name) || getGeneral2Name().contains(except_name))
            return false;
    }

    if (name == QString()) return true;

    if (getGeneralName().contains(name) || getGeneral2Name().contains(name)) return true;
    return false;
}

bool Player::hasHideSkill(int general) const
{
    if (general == 1 && getGeneral())
        return getGeneral()->hasHideSkill();
    else if (general == 2 && getGeneral2())
        return getGeneral2()->hasHideSkill();
    return false;
}

bool Player::inYinniState() const
{
    return !property("yinni_general").toString().isEmpty() || !property("yinni_general2").toString().isEmpty();
}

bool Player::canSeeHandcard(const Player *player) const
{
    if (this == player || (ServerInfo.GameMode == "04_2v2" && isYourFriend(player))) return true;
    foreach (QString mark, player->getMarkNames()) {
        if (mark.startsWith("HandcardVisible_ALL") && player->getMark(mark) > 0)
            return true;
    }
    foreach (QString mark, getMarkNames()) {
        if (mark.startsWith("HandcardVisible_" + player->objectName()) && getMark(mark) > 0)
            return true;
    }
    return false;
}

QString Player::getLogName() const
{
	QString general_name = Sanguosha->translate(getGeneralName());
	if (getGeneral2()) general_name.append("/"+Sanguosha->translate(getGeneral2Name()));
	if (ServerInfo.EnableSame || getGeneralName() == "anjiang")
		general_name = QString("%1[%2]").arg(general_name).arg(getSeat());
	return general_name;
}

void Player::removeCard(const Card *card, Place place)
{
    switch (place) {
    case PlaceHand: {
		foreach (const Card *h, handcards) {
			if(h->getEffectiveId()==card->getEffectiveId())
				handcards.removeOne(h);
		}
        break;
    }case PlaceEquip: {
        removeEquip(card);
        break;
    }case PlaceDelayedTrick: {
        removeDelayedTrick(card);
        break;
    }case PlaceSpecial: {
        int card_id = card->getEffectiveId();
		foreach (QString pile_name, piles.keys()) {
			if (piles[pile_name].contains(card_id)){
				piles[pile_name].removeAll(card_id);
				if(piles[pile_name].isEmpty())
					piles.remove(pile_name);
			}
		}
        break;
    }default:
        break;
    }
}

QList<const Card *> Player::getHandcards() const
{
    return handcards;
}

void Player::addCard(const Card *card, Place place)
{
    switch (place) {
    case PlaceHand: {
		foreach (const Card *h, handcards) {
			if(h->getEffectiveId()==card->getEffectiveId())
				return;
		}
        handcards << card;
        break;
    }case PlaceEquip: {
        setEquip(card);
        break;
    }case PlaceDelayedTrick: {
        addDelayedTrick(card);
        break;
    }default:
        break;
    }
}

bool Player::isLastHandCard(const Card *card, bool contain) const
{
	QList<int> hids = handCards();
	if(card->isVirtualCard()){
		QList<int> ids = card->getSubcards();
		if(ids.length()>0){
			if (contain) {
				foreach (int id, hids) {
					if (!ids.contains(id))
						return false;
				}
				return true;
			} else if(ids.length()>=hids.length()){
				foreach (int id, ids) {
					if (!hids.contains(id))
						return false;
				}
				return true;
			}
		}
	}
    return hids.length()==1&&hids.contains(card->getEffectiveId());
}

int Player::getHandcardNum() const
{
    return handcards.size();
}

int Player::getRandomHandCardId() const
{
    const Card * c = getRandomHandCard();
	if (c) return c->getEffectiveId();
	return -1;
}

const Card *Player::getRandomHandCard() const
{
	if (handcards.isEmpty()) return NULL;
    return handcards.at(qrand()%handcards.length());
}

void Player::drawCard(const Card *card)
{
    handcards << card;
}

void Player::sortHandCards(const QString &hands)
{
    sortHandCards(ListS2I(hands.split("+")));
}

void Player::sortHandCards(QList<int>hands)
{
    if(hands.isEmpty()) return;
	handcards.clear();
	foreach (int id, hands)
		handcards << Sanguosha->getCard(id);
}








