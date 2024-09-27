#include "clientplayer.h"
#include "client.h"
#include "engine.h"
#include "clientstruct.h"

ClientPlayer *Self = NULL;

ClientPlayer::ClientPlayer(Client *client)
    : Player(client)//, handcard_num(0)
{
    mark_doc = new QTextDocument(this);
}

int ClientPlayer::aliveCount() const
{
    return ClientInstance->alivePlayerCount();
}

void ClientPlayer::addKnownHandCard(const Card *card)
{
    if (!known_cards.contains(card))
        known_cards << card;
}

void ClientPlayer::addCard(const Card *card, Place place)
{
    if(!card) return;
    if(place==PlaceHand){
		known_cards << card;
		if(!hand_ids.contains(card->getId())){
			hand_ids << card->getId();
			if (hand_ids.size()>1) qShuffle(hand_ids);
		}
	}
	Player::addCard(card, place);
	/*switch (place) {
    case PlaceHand: {
        handcard_num++;
        if (card){
			known_cards << card;
			if(!hand_ids.contains(card->getId())){
				hand_ids << card->getId();
				if (hand_ids.size()>1) qShuffle(hand_ids);
			}
		}
        break;
    }
    case PlaceEquip: {
        setEquip(card);
        break;
    }
    case PlaceDelayedTrick: {
        addDelayedTrick(card);
        break;
    }
    default:
        break;
    }*/
}

void ClientPlayer::removeCard(const Card *card, Place place)
{
    if(!card) return;
	if(place==PlaceHand){
		known_cards.removeAll(card);
		hand_ids.removeAll(card->getId());
		if(hand_ids.isEmpty())
			known_cards.clear();
	}
	Player::removeCard(card,place);
	/*switch (place) {
    case PlaceHand: {
        handcard_num--;
        if (card){
			known_cards.removeAll(card);
			hand_ids.removeAll(card->getId());
		}
        break;
    }
    case PlaceEquip:{
        removeEquip(card);
        break;
    }
    case PlaceDelayedTrick:{
        removeDelayedTrick(card);
        break;
    }
    default:
        break;
    }*/
}

/*
bool ClientPlayer::isLastHandCard(const Card *card, bool contain) const
{
	if(card->isVirtualCard()){
		QList<int> ids = card->getSubcards();
		if(ids.length()>0){
			if (contain) {
				foreach (int hid, hand_ids) {
					if (!ids.contains(hid))
						return false;
				}
				return true;
			} else if(ids.length()>=hand_ids.length()){
				foreach (int id, ids) {
					if (!hand_ids.contains(id))
						return false;
				}
				return true;
			}
		}
	}else if(hand_ids.length()==1)
		return hand_ids.contains(card->getId());
    return false;
}

QList<const Card *> ClientPlayer::getHandcards() const
{
	QList<const Card *> cards;
	foreach (int id, hand_ids)
		cards << Sanguosha->getCard(id);

	return cards;
}

int ClientPlayer::getHandcardNum() const
{
    return hand_ids.size();
}*/

QList<int> ClientPlayer::handCards() const
{
	return hand_ids;
}

QList<const Card *> ClientPlayer::getKnownCards() const
{
	return known_cards;
}

void ClientPlayer::addHandIds(JsonArray args)
{
	/*JsonUtils::tryParse(args.first(), hand_ids);
	if (hand_ids.size()>1) qShuffle(hand_ids);*/
	QList<int> ids;
	JsonUtils::tryParse(args.first(), ids);
	foreach(int id, ids){
		hand_ids << id;
		Player::addCard(Sanguosha->getCard(id),PlaceHand);
	}
	if (hand_ids.size()>1) qShuffle(hand_ids);
}

void ClientPlayer::removeHandIds(JsonArray args)
{
	QList<int> ids;
	JsonUtils::tryParse(args.first(), ids);
	foreach(int id, ids){
		hand_ids.removeAll(id);
		Player::removeCard(Sanguosha->getCard(id),PlaceHand);
	}
	if(hand_ids.isEmpty())
		known_cards.clear();
}

void ClientPlayer::setCards(const QList<int> &card_ids)
{
    known_cards.clear();
    foreach(int cardId, card_ids){
        if(cardId < 0) continue;
		known_cards.append(Sanguosha->getCard(cardId));
	}
}

QTextDocument *ClientPlayer::getMarkDoc() const
{
    return mark_doc;
}

void ClientPlayer::changePile(const QString &name, bool add, QList<int> card_ids)
{
    if (add)
        piles[name].append(card_ids);
    else {
        foreach (int card_id, card_ids) {
            if (piles[name].isEmpty()) break;
            if (piles[name].contains(Card::S_UNKNOWN_CARD_ID) && !piles[name].contains(card_id))
                piles[name].removeOne(Card::S_UNKNOWN_CARD_ID);
            else if (piles[name].contains(card_id))
                piles[name].removeOne(card_id);
            else
                piles[name].takeLast();
        }
    }
    if (!name.startsWith("#"))
        emit pile_changed(name);
}

QString ClientPlayer::getDeathPixmapPath() const
{
    QString basename = getRole();
    if (ServerInfo.GameMode == "06_3v3" || ServerInfo.GameMode == "06_XMode") {
        if (basename == "lord" || basename == "renegade")
            basename = "marshal";
        else
            basename = "guard";
    }

    if (ServerInfo.EnableHegemony||property("RestPlayer").toBool())
        basename = "unknown";

    return QString("image/system/death/%1.png").arg(basename);
}

/*void ClientPlayer::setHandcardNum(int n)
{
    handcard_num = n;
}*/

QString ClientPlayer::getGameMode() const
{
    return ServerInfo.GameMode;
}

void ClientPlayer::setFlags(const QString &flag)
{
    Player::setFlags(flag);

    if (flag.endsWith("actioned"))
        emit action_taken();
}

void ClientPlayer::setMark(const QString &mark, int value)
{
    if (marks[mark] == value && mark != "@substitute")
        return;
    marks[mark] = value;

    if (mark == "drank")
        emit drank_changed();
    else if (mark.startsWith("@")) {
        // @todo: consider move all the codes below to PlayerCardContainerUI.cpp
        // set mark doc
        QString text = "";
        static QStringList marklist;
        if (marklist.isEmpty())
            marklist << "@huashen" << "@yongsi_test" << "@jushou_test"
            << "@max_cards_test" << "@defensive_distance_test" << "@offensive_distance_test"
            << "@bossExp";
        QStringList keys = marks.keys();
        foreach (QString key, marklist) {
            if (keys.contains(key)) {
                keys.removeAll(key);
                keys.prepend(key);
            }
        }
        foreach (QString key, keys) {
            if (key.startsWith("@") && marks[key] > 0) {
                int val = marks[key];
                QString mark_text = QString("<img src='image/mark/%1.png' />").arg(key);
                if (val != 1) mark_text.append(QString("%1").arg(val));
                if (this != Self) mark_text.append("<br>");
                text.append(mark_text);
                if (key == "@substitute") {
                    QString hp_str = property("tishen_hp").toString();
                    if (hp_str.isEmpty()) continue;
                    QString mark_text = QString("<img src='image/mark/@substitute_hp.png' />%1").arg(hp_str);
                    if (this != Self) mark_text.append("<br>");
                    text.append(mark_text);
                }
            }
        }
        mark_doc->setHtml(text);
        if (mark == "@duanchang")
            emit duanchang_invoked();
    } else if (mark.startsWith("&"))
        emit Mark_changed(mark, value > 0 ? true : false);
}

