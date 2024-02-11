#include "playercarddialog.h"
//#include "carditem.h"
//#include "standard.h"
#include "engine.h"
#include "client.h"
#include "wrapped-card.h"
//#include "clientplayer.h"
#include "skin-bank.h"

QList<int> PlayerCardDialog::dummy_list;

PlayerCardButton::PlayerCardButton(const QString &name)
    : QCommandLinkButton(name), scale(1.0)
{
}

PlayerCardDialog::PlayerCardDialog(const ClientPlayer *player, const QString &flags,
    bool handcard_visible, Card::HandlingMethod method, QList<int> &disabled_ids, bool can_cancel)
    : player(player), handcard_visible(handcard_visible), method(method), disabled_ids(disabled_ids), can_cancel(can_cancel)
{
    QVBoxLayout *vlayout1 = new QVBoxLayout, *vlayout2 = new QVBoxLayout;

    static QChar handcard_flag('h');
    static QChar equip_flag('e');
    static QChar judging_flag('j');

    vlayout1->addWidget(createAvatar());
    vlayout1->addStretch();

    if (flags.contains(handcard_flag))
        vlayout2->addWidget(createHandcardButton());

    if (flags.contains(equip_flag))
        vlayout2->addWidget(createEquipArea());

    if (flags.contains(judging_flag))
        vlayout2->addWidget(createJudgingArea());

    QHBoxLayout *layout = new QHBoxLayout;
    layout->addLayout(vlayout1);
    layout->addLayout(vlayout2);

    if (can_cancel) {
        QPushButton *cancel_button = new QPushButton(Sanguosha->translate("cancel"));
        connect(cancel_button, SIGNAL(clicked()), this, SLOT(reject()));
        layout->addWidget(cancel_button);
    }

    setLayout(layout);
}

QWidget *PlayerCardDialog::createAvatar()
{
    QGroupBox *box = new QGroupBox(ClientInstance->getPlayerName(player->objectName()));
    box->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);

    QLabel *avatar = new QLabel(box);
    avatar->setPixmap(QPixmap(G_ROOM_SKIN.getGeneralPixmap(player->getGeneralName(), QSanRoomSkin::S_GENERAL_ICON_SIZE_LARGE)));

    QHBoxLayout *layout = new QHBoxLayout;
    layout->addWidget(avatar);

    if (player->getGeneral2()) {
        QLabel *avatar2 = new QLabel(box);
        avatar2->setPixmap(QPixmap(G_ROOM_SKIN.getGeneralPixmap(player->getGeneral2Name(), QSanRoomSkin::S_GENERAL_ICON_SIZE_LARGE)));
        layout->addWidget(avatar2);
    }

    box->setLayout(layout);

    return box;
}

QWidget *PlayerCardDialog::createHandcardButton()
{
    int n = player->getHandcardNum();
    if (n>0 && (Self == player || handcard_visible)) {
        QGroupBox *area = new QGroupBox(tr("Handcard area"));
        QVBoxLayout *layout = new QVBoxLayout;
		QList<const Card *> cards = player->getHandcards();
        for (int i = 0; i < cards.length(); i += 2) {
            const Card *card = Sanguosha->getEngineCard(cards.at(i)->getId());
            PlayerCardButton *button1 = new PlayerCardButton(card->getFullName());
            button1->setIcon(G_ROOM_SKIN.getCardSuitPixmap(card->getSuit()));
			button1->setEnabled(!disabled_ids.contains(card->getId())&&(method!=Card::MethodDiscard||Self->canDiscard(player,card->getId())));

            mapper.insert(button1, card->getId());
            connect(button1, SIGNAL(clicked()), this, SLOT(emitId()));

            PlayerCardButton *button2 = NULL;
            if (i < cards.length() - 1) {
                card = Sanguosha->getEngineCard(cards.at(i + 1)->getId());;
                button2 = new PlayerCardButton(card->getFullName());
                button2->setIcon(G_ROOM_SKIN.getCardSuitPixmap(card->getSuit()));
				button2->setEnabled(!disabled_ids.contains(card->getId())&&(method!=Card::MethodDiscard||Self->canDiscard(player,card->getId())));

                mapper.insert(button2, card->getId());
                connect(button2, SIGNAL(clicked()), this, SLOT(emitId()));
            }
            if (button1 && button2) {
                QHBoxLayout *hlayout = new QHBoxLayout;
                button1->setScale(0.65);
                button2->setScale(0.65);
                hlayout->addWidget(button1);
                hlayout->addWidget(button2);
                layout->addLayout(hlayout);
            } else {
                Q_ASSERT(button1 != NULL);
                layout->addWidget(button1);
            }
        }
        area->setLayout(layout);
        return area;
    }

    PlayerCardButton *button = new PlayerCardButton(tr("Handcard"));
    button->setObjectName("handcard_button");
    if (n == 0) {
        button->setDescription(tr("This guy has no any hand cards"));
        button->setEnabled(false);
    } else {/*
        button->setDescription(tr("This guy has %1 hand card(s)").arg(n));
        button->setEnabled(method != Card::MethodDiscard || Self->canDiscard(player, "h"));
        mapper.insert(button, -1);
        connect(button, SIGNAL(clicked()), this, SLOT(emitId()));*/

		int m = 0;
		QHBoxLayout *hlayout = new QHBoxLayout;
		QVBoxLayout *layout = new QVBoxLayout;
		QGroupBox *area = new QGroupBox(tr("Handcard area"));
		foreach (int id, player->getHandIds()) {
			PlayerCardButton *button = new PlayerCardButton("手牌");
			button->setIcon(QIcon("image/system/card-back.png"));
			button->setEnabled(!disabled_ids.contains(id)&&(method!=Card::MethodDiscard||Self->canDiscard(player,id)));
			connect(button, SIGNAL(clicked()), this, SLOT(emitId()));
			//layout->addWidget(button);
			mapper.insert(button, id);
			m++;
			if(m>=n){
                button->setScale(0.33);
                hlayout->addWidget(button);
                layout->addLayout(hlayout);
			}else if(m%4>=3){
                layout->addLayout(hlayout);
				hlayout = new QHBoxLayout;
                button->setScale(0.33);
                hlayout->addWidget(button);
			}else{
                button->setScale(0.33);
                hlayout->addWidget(button);
			}
		}
		area->setLayout(layout);
		return area;
    }
    return button;
}

QWidget *PlayerCardDialog::createEquipArea()
{
    QGroupBox *area = new QGroupBox(tr("Equip area"));
    QVBoxLayout *layout = new QVBoxLayout;/*

    WrappedCard *weapon = player->getWeapon();
    if (weapon) {
        PlayerCardButton *button = new PlayerCardButton(weapon->getFullName());
        button->setIcon(G_ROOM_SKIN.getCardSuitPixmap(Sanguosha->getEngineCard(weapon->getId())->getSuit()));
        button->setEnabled(!disabled_ids.contains(weapon->getId())
            && (method != Card::MethodDiscard || Self->canDiscard(player, weapon->getId())));
        mapper.insert(button, weapon->getId());
        connect(button, SIGNAL(clicked()), this, SLOT(emitId()));
        layout->addWidget(button);
    }

    WrappedCard *armor = player->getArmor();
    if (armor) {
        PlayerCardButton *button = new PlayerCardButton(armor->getFullName());
        button->setIcon(G_ROOM_SKIN.getCardSuitPixmap(Sanguosha->getEngineCard(armor->getId())->getSuit()));
        button->setEnabled(!disabled_ids.contains(armor->getId())
            && (method != Card::MethodDiscard || Self->canDiscard(player, armor->getId())));
        mapper.insert(button, armor->getId());
        connect(button, SIGNAL(clicked()), this, SLOT(emitId()));
        layout->addWidget(button);
    }

    WrappedCard *horse = player->getDefensiveHorse();
    if (horse) {
        PlayerCardButton *button = new PlayerCardButton(horse->getFullName() + tr("(+1 horse)"));
        button->setIcon(G_ROOM_SKIN.getCardSuitPixmap(Sanguosha->getEngineCard(horse->getId())->getSuit()));
        button->setEnabled(!disabled_ids.contains(horse->getId())
            && (method != Card::MethodDiscard || Self->canDiscard(player, horse->getId())));
        mapper.insert(button, horse->getId());
        connect(button, SIGNAL(clicked()), this, SLOT(emitId()));
        layout->addWidget(button);
    }

    horse = player->getOffensiveHorse();
    if (horse) {
        PlayerCardButton *button = new PlayerCardButton(horse->getFullName() + tr("(-1 horse)"));
        button->setIcon(G_ROOM_SKIN.getCardSuitPixmap(Sanguosha->getEngineCard(horse->getId())->getSuit()));
        button->setEnabled(!disabled_ids.contains(horse->getId())
            && (method != Card::MethodDiscard || Self->canDiscard(player, horse->getId())));
        mapper.insert(button, horse->getId());
        connect(button, SIGNAL(clicked()), this, SLOT(emitId()));
        layout->addWidget(button);
    }

    WrappedCard *treasure = player->getTreasure();
    if (treasure) {
        PlayerCardButton *button = new PlayerCardButton(treasure->getFullName());
        button->setIcon(G_ROOM_SKIN.getCardSuitPixmap(Sanguosha->getEngineCard(treasure->getId())->getSuit()));
        button->setEnabled(!disabled_ids.contains(treasure->getId())
            && (method != Card::MethodDiscard || Self->canDiscard(player, treasure->getId())));
        mapper.insert(button, treasure->getId());
        connect(button, SIGNAL(clicked()), this, SLOT(emitId()));
        layout->addWidget(button);
    }*/
	foreach (const Card *card, player->getEquips()) {
		PlayerCardButton *button = new PlayerCardButton(card->getFullName());
		button->setIcon(G_ROOM_SKIN.getCardSuitPixmap(card->getSuit()));
		button->setEnabled(!disabled_ids.contains(card->getId())&&(method!=Card::MethodDiscard||Self->canDiscard(player,card->getId())));
		button->setToolTip(Sanguosha->translate(":" + card->objectName()));
		mapper.insert(button, card->getId());
		connect(button, SIGNAL(clicked()), this, SLOT(emitId()));
		layout->addWidget(button);
	}
    if (layout->count() == 0) {
        delete layout;
        PlayerCardButton *button = new PlayerCardButton(tr("No equip"));
        button->setObjectName("noequip_button");
        button->setEnabled(false);
        return button;
    }
	area->setLayout(layout);
	return area;
}

QWidget *PlayerCardDialog::createJudgingArea()
{
    QVBoxLayout *layout = new QVBoxLayout;
    QGroupBox *area = new QGroupBox(tr("Judging Area"));
    foreach (int id, player->getJudgingAreaID()) {
        const Card *real = Sanguosha->getEngineCard(id);
        PlayerCardButton *button = new PlayerCardButton(real->getFullName());
        button->setIcon(G_ROOM_SKIN.getCardSuitPixmap(real->getSuit()));
		button->setToolTip(Sanguosha->translate(":" + Sanguosha->getCard(id)->objectName()));
        layout->addWidget(button);
        button->setEnabled(!disabled_ids.contains(id) && (method != Card::MethodDiscard || Self->canDiscard(player, id)));
        mapper.insert(button, id);
        connect(button, SIGNAL(clicked()), this, SLOT(emitId()));
    }
    if (layout->count() == 0) {
        delete layout;
        PlayerCardButton *button = new PlayerCardButton(tr("No judging cards"));
        button->setObjectName("nojuding_button");
        button->setEnabled(false);
        return button;
    }
	area->setLayout(layout);
	return area;
}

void PlayerCardDialog::emitId()
{
    int id = mapper.value(sender(), -2);
    if (id != -2)
        emit card_id_chosen(id);
}