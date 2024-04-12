#include "exppattern.h"
#include "engine.h"

ExpPattern::ExpPattern(const QString &exp)
{
    this->exp = exp;
}

bool ExpPattern::match(const Player *player, const Card *card) const
{
    foreach(QString one_exp, exp.split('#'))
        if (matchOne(player, card, one_exp)) return true;

    return false;
}

// '|' means 'and', '#' means 'or'.
// the expression splited by '|' has 4 parts,
// 1st part means the card name, and ',' means more than one options.
// 2nd patt means the card suit, and ',' means more than one options.
// 3rd part means the card number, and ',' means more than one options,
// the number uses '~' to make a scale for valid expressions
// 4th part means the card place, and ',' means more than one options,
// "hand" stands for handcard and "equipped" stands for the cards in the placeequip
// if it is neigher "hand" nor "equipped", it stands for the pile the card is in.
bool ExpPattern::matchOne(const Player *player, const Card *card, QString one_exp) const
{
    bool checkpoint = false;
    QStringList factors = one_exp.split('|');
    foreach (QString or_name, factors.at(0).split(',')) {
        checkpoint = false;
        foreach (QString name, or_name.split('+')) {
            if (name == ".")
				checkpoint = true;
			else {
                bool positive = name.startsWith('^');
                if (positive) name = name.mid(1);
                if (card->isKindOf(name.toLocal8Bit().data())
                    || "%"+card->objectName() == name
                    || card->toString() == name)
                    checkpoint = !positive;
                else
                    checkpoint = positive;
            }
            if (!checkpoint) break;
        }
        if (checkpoint) break;
    }
	if(checkpoint){
		if (factors.size() < 2) return true;
	}else return false;

    checkpoint = false;
    foreach (QString suit, factors.at(1).split(',')) {
        if (suit == ".")
            checkpoint = true;
        else{
			bool positive = suit.startsWith('^');
			if (positive) suit = suit.mid(1);
			if (card->getSuitString() == suit || card->getColorString() == suit)
				checkpoint = !positive;
			else
				checkpoint = positive;
		}
        if (checkpoint) break;
    }
	if(checkpoint){
		if (factors.size() < 3) return true;
	}else return false;

    checkpoint = false;
    foreach (QString number, factors.at(2).split(',')) {
        if (number == ".")
            checkpoint = true;
        else{
			bool positive = number.startsWith('^');
			if (positive) number = number.mid(1);
			if(number.contains('~')){
				int from = 1, to = 13;
				QStringList params = number.split('~');
				if (params.at(0).size()) from = params.at(0).toInt();
				if (params.at(1).size()) to = params.at(1).toInt();
				int cdn = card->getNumber();
				if(cdn >= from && cdn <= to) checkpoint = !positive;
				else checkpoint = positive;
			}else{
				bool can;
				int n = number.toInt(&can);
				if(can){
					if(n==card->getNumber()) checkpoint = !positive;
					else checkpoint = positive;
				}else if(number==card->getNumberString())
					checkpoint = !positive;
				else
					checkpoint = positive;
			}
		}
        if (checkpoint) break;
    }
	if(checkpoint){
		if (factors.size() < 4) return true;
	}else return false;

	checkpoint = factors.at(3) == "." || !player;
    if (!checkpoint){
        QList<int> ids;
		QStringList places = factors.at(3).split(',');
        if (card->isVirtualCard()) ids = card->getSubcards();
        else ids << card->getEffectiveId();
		foreach (int id, ids) {
			checkpoint = false;
			foreach (QString place, places) {
				bool positive = place.startsWith('^');
				if (positive) place = place.mid(1);
				if (place == "equipped"){
					if(player->getEquipsId().contains(id))
						checkpoint = !positive;
					else checkpoint = positive;
				}else if (place == "hand"){
					checkpoint = player->handCards().contains(id);
					if(player->handCards().contains(id))
						checkpoint = !positive;
					else checkpoint = positive;
				}else if (place.startsWith("%")) {
					checkpoint = positive;
					foreach(const Player *as, player->getAliveSiblings()){
						if (as->getPile(place.mid(1)).contains(id)) {
							checkpoint = !positive;
							break;
						}
					}
				} else{
					if(player->getPile(place).contains(id))
						checkpoint = !positive;
					else checkpoint = positive;
				}
				if (checkpoint)
					break;
			}
			if (!checkpoint)
				break;
        }
    }
    return checkpoint;
}