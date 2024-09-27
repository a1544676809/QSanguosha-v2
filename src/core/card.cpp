#include "card.h"
#include "settings.h"
#include "engine.h"
//#include "client.h"
#include "room.h"
//#include "structs.h"
#include "lua-wrapper.h"
//#include "standard.h"
#include "clientplayer.h"
#include "wrapped-card.h"
#include "roomthread.h"

const int Card::S_UNKNOWN_CARD_ID = -1;

const Card::Suit Card::AllSuits[4] = {
    Card::Spade,
    Card::Club,
    Card::Heart,
    Card::Diamond
};

Card::Card(Suit suit, int number, bool target_fixed, bool damage_card, bool is_gift, bool single_target)
    :target_fixed(target_fixed), mute(false), will_throw(true), has_preact(false), can_recast(false),
    m_suit(suit), m_number(number), m_id(-1), is_gift(is_gift), damage_card(damage_card), single_target(single_target)
{
    handling_method = will_throw ? Card::MethodDiscard : Card::MethodUse;
    static unsigned int cardId = 0;
	if(m_id==-1) m_id = --cardId;
}

QString Card::getSuitString() const
{
    return Suit2String(getSuit());
}

QString Card::Suit2String(Suit suit)
{
    switch (suit) {
    case Spade: return "spade";
    case Heart: return "heart";
    case Club: return "club";
    case Diamond: return "diamond";
    case NoSuitBlack: return "no_suit_black";
    case NoSuitRed: return "no_suit_red";
    default: return "no_suit";
    }
}

bool Card::isRed() const
{
    return getColor() == Red;
}

bool Card::isBlack() const
{
    return getColor() == Black;
}

int Card::getId() const
{
    return m_id;
}

void Card::setId(int id)
{
	this->m_id = id;
	if (id>=0){
		subcards.clear();
		subcards << id;
	}
}

int Card::getEffectiveId() const
{
    if (isVirtualCard()) {
        if (subcards.isEmpty())
            return -1;
        return subcards.first();
    }
	return m_id;
}

int Card::getNumber() const
{
    /*foreach (QString flag, getFlags()) {
        if (flag.startsWith("CardInformationHelper|")){
			QStringList info = flag.split("|");
			if (info.length() == 3)
				return info.last().toInt();
		}
    }*/
	if(m_number>0) return m_number;
	if(isVirtualCard()&&subcards.size() == 1)
		return Sanguosha->getCard(subcards.first())->getNumber();
	return 0;
}

void Card::setNumber(int number)
{
    this->m_number = number;
}

QString Card::getNumberString() const
{
    int num = getNumber();
    if (num == 10) return "10";
    static const char *number_string = "0A23456789-JQK";
	return QString(number_string[num]);
}

Card::Suit Card::getSuit() const
{
    /*foreach (QString flag, getFlags()) {
        if (flag.startsWith("CardInformationHelper|")){
			QString suit_str = flag.split("|").at(1);
			if (suit_str == "spade") return Spade;
			if (suit_str == "heart") return Heart;
			if (suit_str == "club") return Club;
			if (suit_str == "diamond") return Diamond;
			if (suit_str == "no_suit_black") return NoSuitBlack;
			if (suit_str == "no_suit_red") return NoSuitRed;
			return NoSuit;
		}
    }*/
	if(m_suit>=0&&m_suit<=5) return m_suit;

	if(isVirtualCard()&&subcards.length()>0){
		if(subcards.size()<2)
			return Sanguosha->getCard(subcards.first())->getSuit();
		else{
			Color color = Sanguosha->getCard(subcards.first())->getColor();
			foreach (int id, subcards) {
				Color color2 = Sanguosha->getCard(id)->getColor();
				if (color != color2) return NoSuit;
			}
			if(color == Red) return NoSuitRed;
			else if(color == Black) return NoSuitBlack;
		}
	}
	return NoSuit;
}

void Card::setSuit(Suit suit)
{
    this->m_suit = suit;
}

bool Card::sameColorWith(const Card *other) const
{
    return other != NULL && getColor() == other->getColor();
}

Card::Color Card::getColor() const
{
    switch (getSuit()) {
    case Spade:
    case Club:
    case NoSuitBlack:
        return Black;
    case Heart:
    case Diamond:
    case NoSuitRed:
        return Red;
    default:
        return Colorless;
    }
}

QString Card::getColorString() const
{
    switch (getColor()) {
    case Black:
        return "black";
    case Red:
        return "red";
    default:
        return "no_color";
    }
}

bool Card::hasSuit() const
{
    return getSuit() <= 3;
}

bool Card::isEquipped() const
{
    return Self && Self->hasEquip(this);
}

bool Card::match(const QString &pattern) const
{
    foreach(QString ptn, pattern.split("+"))
        if (objectName() == ptn || getType() == ptn || getSubtype() == ptn)
            return true;
    return false;
}

bool Card::CompareByNumber(const Card *a, const Card *b)
{
    static Suit new_suits[] = { Spade, Heart, Club, Diamond, NoSuitBlack, NoSuitRed, NoSuit };
    Suit suit1 = new_suits[a->getSuit()];
    Suit suit2 = new_suits[b->getSuit()];

    if (a->m_number != b->m_number)
        return a->m_number < b->m_number;
    return suit1 < suit2;
}

bool Card::CompareBySuit(const Card *a, const Card *b)
{
    static Suit new_suits[] = { Spade, Heart, Club, Diamond, NoSuitBlack, NoSuitRed, NoSuit };
    Suit suit1 = new_suits[a->getSuit()];
    Suit suit2 = new_suits[b->getSuit()];

    if (suit1 != suit2) return suit1 < suit2;
    return a->m_number < b->m_number;
}

bool Card::CompareByType(const Card *a, const Card *b)
{
    int order1 = a->getTypeId();
    int order2 = b->getTypeId();
    if (order1 != order2)
        return order1 < order2;
    else {
        switch (a->getTypeId()) {
        case TypeBasic: {
			static QStringList basic;
			if (basic.isEmpty())
				basic << "slash" << "thunder_slash" << "fire_slash" << "jink" << "peach" << "analeptic";
            foreach (QString object_name, basic) {
                if (a->objectName() == object_name) {
                    if (b->objectName() == object_name)
                        return CompareBySuit(a, b);
                    return true;
                }
                if (b->objectName() == object_name)
                    return false;
            }
            return CompareBySuit(a, b);
            break;
        }
        case TypeTrick: {
            if (a->objectName() == b->objectName())
                return CompareBySuit(a, b);
           return a->objectName() < b->objectName();
            break;
        }
        case TypeEquip: {
            const EquipCard *eq_a = qobject_cast<const EquipCard *>(a->getRealCard());
            const EquipCard *eq_b = qobject_cast<const EquipCard *>(b->getRealCard());
            if (eq_a->location() == eq_b->location()) {
                if (eq_a->isKindOf("Weapon")) {
                    const Weapon *wep_a = qobject_cast<const Weapon *>(a->getRealCard());
                    const Weapon *wep_b = qobject_cast<const Weapon *>(b->getRealCard());
                    if (wep_a->getRange() == wep_b->getRange())
                        return CompareBySuit(a, b);
                    return wep_a->getRange() < wep_b->getRange();
                } else {
                    if (a->objectName() == b->objectName())
                        return CompareBySuit(a, b);
                    return a->objectName() < b->objectName();
                }
            } else
                return eq_a->location() < eq_b->location();
            break;
        }
        default:
            return CompareBySuit(a, b);
        }
    }
}

bool Card::isNDTrick() const
{
    return getTypeId() == TypeTrick && !isKindOf("DelayedTrick");
}

QString Card::getPackage() const
{
    if (parent())
        return parent()->objectName();
    return QString();
}

QString Card::getFullName(bool include_suit) const
{
    if (include_suit)
        return QString("%1%2 %3").arg(Sanguosha->translate(getSuitString())).arg(getNumberString()).arg(getName());
	return QString("%1 %2").arg(getNumberString()).arg(getName());
}

QString Card::getLogName() const
{
    QString suit_char, number_string;

    switch (getSuit()) {
    case Spade:
    case Heart:
    case Club:
    case Diamond: {
        suit_char = QString("<img src='image/system/log/%1.png' height=12/>").arg(getSuitString());
        break;
    }
    case NoSuitRed: {
        suit_char = tr("NoSuitRed");
        break;
    }
    case NoSuitBlack: {
        suit_char = tr("NoSuitBlack");
        break;
    }
    case NoSuit: {
        suit_char = tr("NoSuit");
        break;
    }
    default:
        break;
    }

    int num = getNumber();
    if (num > 0 && num <= 13)
        number_string = getNumberString();

    return QString("%1[%2%3]").arg(getName()).arg(suit_char).arg(number_string);
}

QString Card::getCommonEffectName() const
{
    return QString();
}

QString Card::getName() const
{
    return Sanguosha->translate(objectName());
}

int Card::nameLength() const
{
    if(isKindOf("Slash")) return 1;
	return getName().length();
}

QString Card::getSkillName(bool removePrefix) const
{
    if (removePrefix && m_skillName.startsWith("_"))
        return m_skillName.mid(1);
    return m_skillName;
}

void Card::setSkillName(const QString &name)
{
    this->m_skillName = name;
}

bool Card::isGift() const
{
    const Card *c = qobject_cast<const Card *>(getRealCard());
    return c && c->is_gift;
}

void Card::setGift(bool flag)
{
    if (this->is_gift != flag)
        this->is_gift = flag;
}

bool Card::isDamageCard() const
{
    const Card *c = qobject_cast<const Card *>(getRealCard());
    return c && c->damage_card;
}

void Card::setDamageCard(bool flag)
{
    if (this->damage_card != flag)
        this->damage_card = flag;
}

bool Card::isSingleTargetCard() const
{
    if (isKindOf("EquipCard") || isKindOf("DelayedTrick")
		|| (isKindOf("SingleTargetTrick") && !isKindOf("Nullification"))) return true;
    const Card *c = qobject_cast<const Card *>(getRealCard());
    return c && c->single_target;
}

void Card::setSingleTargetCard(bool flag)
{
    if (this->single_target != flag)
        this->single_target = flag;
}

bool Card::isZhinangCard() const
{
    foreach (QString name, Sanguosha->getZhinangCards()) {
		if (getClassName().contains(name))
			return true;
	}
    return false;
}

void Card::addCharTag(QString tag)
{
    QStringList flags = property("CharTag").toStringList();
	flags << tag;
	setProperty("CharTag", flags);
}

QString Card::getDescription() const
{
    QString yingbian = property("YingBianEffects").toString();
    QString desc = yingbian.isEmpty() ? QString() : "<br/>" + Sanguosha->translate(":" + yingbian);
    desc = Sanguosha->translate(":" + objectName()).append(QString("<font color=red><b>%1</b></font>").arg(desc));
	foreach (QString tag, property("CharTag").toStringList()) {
		tag = "<br/>" + Sanguosha->translate(":" + tag);
		desc = desc + "<font color=red><b>" + tag + "</b></font>";
	}
    if (desc.startsWith(":"))
        desc = QString();
    else if (desc.startsWith("[NoAutoRep]"))
        desc = desc.mid(11);
    else {
        if (Config.value("AutoSkillTypeColorReplacement", true).toBool()) {
            QMap<QString, QColor> skilltype_color_map = Sanguosha->getSkillTypeColorMap();
            foreach (QString skill_type, skilltype_color_map.keys()) {
                QString type_name = Sanguosha->translate(skill_type);
                QString color_name = skilltype_color_map[skill_type].name();
                desc.replace(type_name, QString("<font color=%1><b>%2</b></font>").arg(color_name).arg(type_name));
            }
        }
        if (Config.value("AutoSuitReplacement", true).toBool()) {
            for (int i = 0; i <= 3; i++) {
                Card::Suit suit = (Card::Suit)i;
                QString suit_name = Sanguosha->translate(Card::Suit2String(suit));
                QString suit_char = Sanguosha->translate(Card::Suit2String(suit) + "_char");
                QString colored_suit_char = suit_char;
                if (i > 1) colored_suit_char = QString("<font color=#FF0000>%1</font>").arg(suit_char);
                desc.replace(suit_char, colored_suit_char);
                desc.replace(suit_name, colored_suit_char);
            }
        }
    }
    desc.replace("\n", "<br/>");
    return tr("<b>[%1]</b> %2").arg(getName()).arg(desc);
}

QString Card::toString(bool hidden) const
{
    Q_UNUSED(hidden);
    if (isVirtualCard())
        return QString("%1:%2[%3:%4]=%5").arg(objectName()).arg(m_skillName)
        .arg(getSuitString()).arg(getNumberString()).arg(subcardString());
    return QString::number(m_id);
}

QString Card::subcardString() const
{
    if (subcards.isEmpty())
        return ".";

    QStringList str;
    foreach(int id, subcards)
        str << QString::number(id);

    return str.join("+");
}

void Card::addSubcards(const QList<const Card *> &cards)
{
    foreach(const Card *card, cards)
        subcards.append(card->getEffectiveId());
}

void Card::addSubcards(const QList<int> &subcards_list)
{
    subcards.append(subcards_list);
}

int Card::subcardsLength() const
{
    return subcards.length();
}

bool Card::isVirtualCard(bool include_filter) const
{
    return m_id < 0 || (include_filter && Sanguosha->getWrappedCard(m_id)->isModified());
}

const Card *Card::Parse(const QString &str)
{
    static QMap<QString, Card::Suit> suit_map;
    if (suit_map.isEmpty()) {
        suit_map.insert("spade", Spade);
        suit_map.insert("club", Club);
        suit_map.insert("heart", Heart);
        suit_map.insert("diamond", Diamond);
        suit_map.insert("no_suit_red", NoSuitRed);
        suit_map.insert("no_suit_black", NoSuitBlack);
        //suit_map.insert("no_suit", NoSuit);
        //suit_map.insert("to_be_decided", SuitToBeDecided);
    }
	QString copy = str;
	if (copy.contains("->")) copy = copy.split("->").first();
	
    if (str.startsWith(QChar('@'))) {
        // skill card
        QRegExp pattern("@(\\w+)=([^:]+)(:.+)?");
        QRegExp ex_pattern("@(\\w*)\\[(\\w+):(.+)\\]=([^:]+)(:.+)?");
		
        QString card_name, card_suit, card_number;
        QString subcard_str, user_string;
		
        if (pattern.exactMatch(copy)) {
            QStringList texts = pattern.capturedTexts();
            card_name = texts.at(1);
            subcard_str = texts.at(2);
            user_string = texts.at(3);
        } else if (ex_pattern.exactMatch(copy)) {
            QStringList texts = ex_pattern.capturedTexts();
            card_name = texts.at(1);
            card_suit = texts.at(2);
            card_number = texts.at(3);
            subcard_str = texts.at(4);
            user_string = texts.at(5);
        } else
            return NULL;
		
        SkillCard *card = Sanguosha->cloneSkillCard(card_name);
        if (!card) return NULL;
        if (subcard_str != ".")
			card->addSubcards(ListS2I(subcard_str.split("+")));
        // skill name
        // @todo: This is extremely dirty and would cause endless troubles.
        if (card->getSkillName().isEmpty())
            card->setSkillName(card_name.remove("Card").toLower());
		
        if (!card_suit.isEmpty())
            card->setSuit(suit_map.value(card_suit, NoSuit));
        if (!card_number.isEmpty()) {
            int number = 0;
            if (card_number == "A") number = 1;
            else if (card_number == "J") number = 11;
            else if (card_number == "Q") number = 12;
            else if (card_number == "K") number = 13;
            else number = card_number.toInt();
            card->setNumber(number);
        }
        if (!user_string.isEmpty()) {
            user_string.remove(0, 1);
            card->setUserString(user_string);
        }
        card->deleteLater();
        return card;
    } else if (str.startsWith(QChar('$'))) {
        copy.remove(QChar('$'));
        DummyCard *dummy = new DummyCard(ListS2I(copy.split("+")));
        dummy->deleteLater();
        return dummy;
    } else if (str.startsWith(QChar('#'))) {
        LuaSkillCard *new_card = LuaSkillCard::Parse(copy);
        new_card->deleteLater();
        return new_card;
    } else if (str.contains(QChar('='))) {
        QRegExp pattern("(\\w+):(\\w*)\\[(\\w+):(.+)\\]=(.+)");
        if (!pattern.exactMatch(copy)) return NULL;
		
        QStringList subcard_ids, texts = pattern.capturedTexts();
        QString card_name = texts.at(1);
        QString m_skillName = texts.at(2);
        QString suit_string = texts.at(3);
        QString number_string = texts.at(4);
        if (texts.at(5) != ".") subcard_ids = texts.at(5).split("+");
		
        int number = 0;
        if (number_string == "A") number = 1;
        else if (number_string == "J") number = 11;
        else if (number_string == "Q") number = 12;
        else if (number_string == "K") number = 13;
        else number = number_string.toInt();
		
        Card *card = Sanguosha->cloneCard(card_name, suit_map.value(suit_string, NoSuit), number);
        if (!card) return NULL;
		
        card->addSubcards(ListS2I(subcard_ids));
        card->setSkillName(m_skillName);
        card->deleteLater();
        return card;
    } else {
        bool ok = false;
        int card_id = copy.toInt(&ok);
        if (ok&&card_id>=0)
			return Sanguosha->getCard(card_id);//->getRealCard();
    }
    return NULL;
}

Card *Card::Clone(const Card *card)
{
    QObject *card_obj = NULL;
    if (card->inherits("LuaBasicCard")) {
        const LuaBasicCard *lcard = qobject_cast<const LuaBasicCard *>(card);
        Q_ASSERT(lcard != NULL);
        card_obj = lcard->clone();
    } else if (card->inherits("LuaTrickCard")) {
        const LuaTrickCard *lcard = qobject_cast<const LuaTrickCard *>(card);
        Q_ASSERT(lcard != NULL);
        card_obj = lcard->clone();
    } else if (card->inherits("LuaWeapon")) {
        const LuaWeapon *lcard = qobject_cast<const LuaWeapon *>(card);
        Q_ASSERT(lcard != NULL);
        card_obj = lcard->clone();
    } else if (card->inherits("LuaArmor")) {
        const LuaArmor *lcard = qobject_cast<const LuaArmor *>(card);
        Q_ASSERT(lcard != NULL);
        card_obj = lcard->clone();
    } else if (card->inherits("LuaOffensiveHorse")) {
        const LuaOffensiveHorse *lcard = qobject_cast<const LuaOffensiveHorse *>(card);
        Q_ASSERT(lcard != NULL);
        card_obj = lcard->clone();
    } else if (card->inherits("LuaDefensiveHorse")) {
        const LuaDefensiveHorse *lcard = qobject_cast<const LuaDefensiveHorse *>(card);
        Q_ASSERT(lcard != NULL);
        card_obj = lcard->clone();
    } else if (card->inherits("LuaTreasure")) {
        const LuaTreasure *lcard = qobject_cast<const LuaTreasure *>(card);
        Q_ASSERT(lcard != NULL);
        card_obj = lcard->clone();
    } else {
        const QMetaObject *meta = card->metaObject();
        card_obj = meta->newInstance(Q_ARG(Card::Suit, card->getSuit()), Q_ARG(int, card->getNumber()));
    }
    if (card_obj) {
        Card *new_card = qobject_cast<Card *>(card_obj);
        new_card->setObjectName(card->objectName());
        new_card->setId(card->getId());
        return new_card;
    }
    return NULL;
}

bool Card::targetFixed() const
{
    return target_fixed;
}

bool Card::targetsFeasible(const QList<const Player *> &targets, const Player *) const
{
    return target_fixed || !targets.isEmpty();
}

bool Card::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const
{
    return targets.isEmpty() && (target_fixed || to_select != Self)
		&& !Self->isProhibited(to_select, this, targets);
}

bool Card::targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self, int &maxVotes) const
{
    bool canSelect = targetFilter(targets, to_select, Self);
    maxVotes = canSelect ? 1 : 0;
    return canSelect;
}

void Card::doPreAction(Room *, const CardUseStruct &) const
{
}

void Card::onUse(Room *room, CardUseStruct &card_use) const
{
    room->sortByActionOrder(card_use.to);

	if (room->getMode() == "06_3v3" && (card_use.card->isKindOf("AOE") || card_use.card->isKindOf("GlobalEffect")))
        room->reverseFor3v3(card_use.card, card_use.from, card_use.to);

    RoomThread *thread = room->getThread();
    QVariant data = QVariant::fromValue(card_use);
	thread->trigger(PreCardUsed, room, card_use.from, data);
    card_use = data.value<CardUseStruct>();

    LogMessage log;
    log.from = card_use.from;
    if (!card_use.card->targetFixed()||card_use.to.length()>1||!card_use.to.contains(card_use.from))
        log.to = card_use.to;
    log.type = "#UseCard";
	foreach (const Card *c, card_use.card->change_cards) {
		if(c->isVirtualCard(true)){
			log.card_str = c->toString(c->getTypeId()<1&&!c->willThrow());
			room->sendLog(log);
		}
	}

    log.card_str = card_use.card->toString(card_use.card->getTypeId()<1&&!card_use.card->willThrow());
    room->sendLog(log);

    if (card_use.card->isKindOf("Collateral")) { // put it here for I don't wanna repeat these codes in Card::onUse
        foreach (ServerPlayer *p, card_use.to) {
			ServerPlayer *victim = p->tag["collateralVictim"].value<ServerPlayer *>();
			if (!victim) continue;
            LogMessage log;
            log.type = "#CollateralSlash";
            log.from = card_use.from;
            log.to << victim;
            room->sendLog(log);
            room->doAnimate(QSanProtocol::S_ANIMATE_INDICATE, p->objectName(), victim->objectName());
		}
    }else if (card_use.card->isKindOf("Nullification")) {
		CardEffectStruct effect = room->getTag("NullifyingEffect").value<CardEffectStruct>();
		LogMessage log;
		log.type = "#NullificationDetails";
		log.from = effect.from;
		log.to << effect.to;
		log.card_str = effect.card->toString();
		room->sendLog(log);
		QString tn = card_use.from->objectName();
		if (effect.to) tn = effect.to->objectName();
		room->doAnimate(QSanProtocol::S_ANIMATE_NULLIFICATION, card_use.from->objectName(), tn);
	}

    QList<int> used_cards;
    if (card_use.card->isVirtualCard()) used_cards << card_use.card->getSubcards();
    else used_cards << card_use.card->getId();

	if (used_cards.length()>0){
		if (card_use.card->getTypeId()!=TypeSkill) {
			CardMoveReason reason(CardMoveReason::S_REASON_USE, card_use.from->objectName(), card_use.card->getSkillName(), QString());
			if (card_use.to.size()==1&&card_use.to.first()!=card_use.from) reason.m_targetId = card_use.to.first()->objectName();
			reason.m_extraData = QVariant::fromValue(this);
			reason.m_useStruct = card_use;
			CardsMoveStruct move(used_cards, NULL, Player::PlaceTable, reason);
			room->moveCardsAtomic(move, true);
		} else if (card_use.card->willThrow()){
			CardMoveReason reason(CardMoveReason::S_REASON_THROW, card_use.from->objectName(), card_use.card->getSkillName(), QString());
			reason.m_extraData = QVariant::fromValue(this);
			CardsMoveStruct move(used_cards, NULL, Player::DiscardPile, reason);
			room->moveCardsAtomic(move, true);
		}
	}

    thread->trigger(CardUsed, room, card_use.from, data);
    card_use = data.value<CardUseStruct>();

    QList<int> card_ids;
    if (card_use.card->isVirtualCard()) used_cards << card_use.card->getSubcards();
    else used_cards << card_use.card->getId();
    foreach (int id, used_cards) {
        if (!card_ids.contains(id)&&room->getCardPlace(id)==Player::PlaceTable)
			card_ids << id;
    }
    if (card_ids.length()>0){
		CardMoveReason reason(CardMoveReason::S_REASON_USE, card_use.from->objectName(), card_use.card->getSkillName(), QString());
		if (card_use.to.size()==1&&card_use.to.first()!=card_use.from) reason.m_targetId = card_use.to.first()->objectName();
		reason.m_extraData = QVariant::fromValue(this);
		reason.m_useStruct = card_use;
		CardsMoveStruct move(card_ids, card_use.from, NULL, Player::PlaceTable, Player::DiscardPile, reason);
        room->moveCardsAtomic(move, true);
	}
    thread->trigger(CardFinished, room, card_use.from, data);
}

void Card::use(Room *room, ServerPlayer *source, QList<ServerPlayer *> &targets) const
{
    CardUseStruct cardUse = room->getTag("UseHistory"+toString()).value<CardUseStruct>();
    foreach (ServerPlayer *target, targets) {
		CardEffectStruct effect;
		effect.card = this;
		effect.from = source;
        effect.to = target;
		effect.multiple = targets.length() > 1;
        effect.nullified = cardUse.nullified_list.contains("_ALL_TARGETS")
			||cardUse.nullified_list.contains(target->objectName());
        effect.no_respond = cardUse.no_respond_list.contains("_ALL_TARGETS")
			||cardUse.no_respond_list.contains(target->objectName());
        effect.no_offset = cardUse.no_offset_list.contains("_ALL_TARGETS")
			||cardUse.no_offset_list.contains(target->objectName());
        room->cardEffect(effect);
    }
}

void Card::onEffect(CardEffectStruct &) const
{
}

bool Card::isCancelable(const CardEffectStruct &) const
{
    return false;
}

void Card::addSubcard(int card_id)
{
    if (card_id < 0)
        qWarning("%s", qPrintable(tr("Subcard must not be virtual card!")));
    else
        subcards << card_id;
}

void Card::addSubcard(const Card *card)
{
    if (card->isVirtualCard())
		addSubcards(card->getSubcards());
	else
		addSubcard(card->getEffectiveId());
}

QList<int> Card::getSubcards() const
{
	return subcards;
}

void Card::clearSubcards()
{
    subcards.clear();
}

bool Card::isAvailable(const Player *player) const
{
	return !player->isCardLimited(this,handling_method)||(can_recast&&!player->isCardLimited(this,Card::MethodRecast));
}

const Card *Card::validate(CardUseStruct &) const
{
    return this;
}

const Card *Card::validateInResponse(ServerPlayer *) const
{
    return this;
}

bool Card::isMute() const
{
    return mute;
}

void Card::setMute(bool flag)
{
    if (mute != flag)
        this->mute = flag;
}

bool Card::willThrow() const
{
    return will_throw;
}

bool Card::canRecast() const
{
    return can_recast;
}

void Card::setCanRecast(bool can)
{
    can_recast = can;
}

bool Card::hasPreAction() const
{
    return has_preact;
}

Card::HandlingMethod Card::getHandlingMethod() const
{
    return handling_method;
}

void Card::addMark(const QString &mark, int add_num) const
{
    int value = marks.value(mark, 0);
    value += add_num;
    setMark(mark, value);
}

void Card::removeMark(const QString &mark, int remove_num) const
{
    int value = marks.value(mark, 0);
    value -= remove_num;
    setMark(mark, qMax(0, value));
}

void Card::setMark(const QString &mark, int value) const
{
    marks[mark] = value;
}

int Card::getMark(const QString &mark) const
{
    return marks.value(mark, 0);
}

QStringList Card::getMarkNames() const
{
    return marks.keys();
}

void Card::addChange(const Card *card)
{
    change_cards << card;
}

QStringList Card::getSkillNames(bool removePrefix) const
{
    QStringList names;
	foreach (const Card *c, change_cards) {
		names << c->getSkillName(removePrefix);
	}
	names << getSkillName(removePrefix);
    return names;
}

void Card::setFlags(const QString &flag) const
{
    if(flag.isEmpty()) return;
    if(flag == ".") flags.clear();
    else{
		//static char symbol_c = '-';
		if(flag.startsWith("-")){
			QString copy = flag;
			//copy.remove(symbol_c);  为了getTips里的“-Clear”的“-”不被移除而这样改动
			while (copy.startsWith("-"))
				copy = copy.mid(1);
			flags.removeAll(copy);
		} else if(!flags.contains(flag))
			flags << flag;
	}
}

bool Card::hasFlag(const QString &flag) const
{
    return flags.contains(flag);
}

void Card::clearFlags() const
{
    flags.clear();
}

QStringList Card::getTips(bool split) const
{
    QStringList tips;
    foreach (const QString &flag, flags) {
        if (!flag.startsWith("cardTip:")) continue;
        QString last_flag = flag.split(":").last();
        if (last_flag.endsWith("Clear")) {
            if (split) tips << last_flag.split("-").first();
            else tips << last_flag;
        } else if (last_flag.endsWith("_lun")) {
            if (split) tips << last_flag.split("_").first();
            else tips << last_flag;
        } else tips << last_flag;
    }
    return tips;
}

bool Card::hasTip(const QString &tip, bool split) const
{
    return getTips(split).contains(tip);
}

void Card::setTag(const QString &key, const QVariant &data) const
{
    tag[key] = data;
}

void Card::removeTag(const QString &key) const
{
    tag.remove(key);
}

bool Card::sameNameWith(const Card *card, bool different_slash) const
{
    //Q_ASSERT(card != NULL);
    if (card == NULL) return false;
    if (!different_slash && isKindOf("Slash") && card->isKindOf("Slash"))
        return true;
    return objectName() == card->objectName();
}

bool Card::sameNameWith(const QString &card_name, bool different_slash) const
{
    if (!different_slash && isKindOf("Slash")){
		Card *card = Sanguosha->cloneCard(card_name);
		if(card){
			card->deleteLater();
			if (card->isKindOf("Slash"))
				return true;
		}
	}

    return objectName() == card_name;
}

// ---------   Skill card     ------------------

SkillCard::SkillCard() : Card(NoSuit, 0)
{
    handling_method = will_throw ? Card::MethodDiscard : Card::MethodNone;
}

void SkillCard::setUserString(const QString &user_string)
{
    this->user_string = user_string;
}

QString SkillCard::getUserString() const
{
    return user_string;
}

QString SkillCard::getType() const
{
    return "skill_card";
}

QString SkillCard::getSubtype() const
{
    return "skill_card";
}

Card::CardType SkillCard::getTypeId() const
{
    return TypeSkill;
}

QString SkillCard::toString(bool hidden) const
{
    QString str;
    if (hidden) str = QString("@%1[no_suit:0]=.").arg(metaObject()->className());
    else str = QString("@%1[%2:%3]=%4").arg(metaObject()->className()) .arg(getSuitString()).arg(getNumberString()).arg(subcardString());

    if (hidden||user_string.isEmpty()) return str;

    return QString("%1:%2").arg(str).arg(user_string);
}

// ---------- Dummy card      -------------------

DummyCard::DummyCard() : SkillCard()
{
    target_fixed = true;
    handling_method = Card::MethodNone;
    setObjectName("dummy");
}

DummyCard::DummyCard(const QList<int> &subcards) : SkillCard()
{
    target_fixed = true;
    handling_method = Card::MethodNone;
    setObjectName("dummy");
    foreach(int id, subcards)
        this->subcards.append(id);
}

QString DummyCard::getType() const
{
    return "dummy_card";
}

QString DummyCard::getSubtype() const
{
    return "dummy_card";
}

QString DummyCard::toString(bool) const
{
    return "$" + subcardString();
}

