#ifndef SP4_H
#define SP4_H

//#include "package.h"
//#include "card.h"
#include "standard.h"

class SP4Package : public Package
{
    Q_OBJECT

public:
    SP4Package();
};

class Meirenji :public SingleTargetTrick
{
    Q_OBJECT

public:
    Q_INVOKABLE Meirenji(Card::Suit suit, int number);

    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(CardEffectStruct &effect) const;
};

class Xiaolicangdao :public SingleTargetTrick
{
    Q_OBJECT

public:
    Q_INVOKABLE Xiaolicangdao(Card::Suit suit, int number);

    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    void onEffect(CardEffectStruct &effect) const;
};














#endif
