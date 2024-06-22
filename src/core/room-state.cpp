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
		newCard->setFlags(m_cards[cardId]->getFlags());
		newCard->tag = m_cards[cardId]->tag;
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
    for (int i = 0; i < Sanguosha->getCardCount(); i++) {
        const Card *card = Sanguosha->getEngineCard(i);
        //Card *clonedCard = Card::Clone(card);
        //m_cards[i] = new WrappedCard(Card::Clone(clonedCard));
        m_cards[i] = new WrappedCard(Card::Clone(card));
    }
}

