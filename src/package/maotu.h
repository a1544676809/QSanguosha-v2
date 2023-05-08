#ifndef MAOTU_H
#define MAOTU_H

#include "package.h"
#include "standard.h"

class MaotuPackage : public Package
{
    Q_OBJECT

public:
    MaotuPackage();
};

class MTJieliCard : public SkillCard
{
    Q_OBJECT

public:
    Q_INVOKABLE MTJieliCard();

    bool targetFilter(const QList<const Player *> &targets, const Player *to_select, const Player *Self) const;
    const Card *validate(CardUseStruct &) const;
};

#endif
