#include "room-state.h"
#include "engine.h"
#include "wrapped-card.h"

RoomState::~RoomState()
{
    foreach(Card *card, m_cards.values())
        delete card;
    m_cards.clear();
}

Card *RoomState::getCard(int cardId) const
{
    if (m_cards.contains(cardId))
        return m_cards[cardId];
    return NULL;
}

void RoomState::resetCard(int cardId)
{
    Card *newCard = Card::Clone(Sanguosha->getEngineCard(cardId));
    if (newCard){
		newCard->tag = m_cards[cardId]->tag;
		newCard->setFlags(m_cards[cardId]->getFlags());
		newCard->setMarks(m_cards[cardId]->getMarks());
		m_cards[cardId]->copyEverythingFrom(newCard);
		m_cards[cardId]->setModified(false);
		newCard->clearFlags();
		newCard->tag.clear();
	}
}

// Reset all cards, generals' states of the room instance
void RoomState::reset()
{
    foreach(WrappedCard *card, m_cards.values())
        delete card;
    m_cards.clear();
    for (int i = 0; i < Sanguosha->getCardCount(); i++)
        m_cards[i] = new WrappedCard(Card::Clone(Sanguosha->getEngineCard(i)));
}

