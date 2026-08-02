#include "generic-cardcontainer-ui.h"
#include "engine.h"
#include "standard.h"
#include "graphicspixmaphoveritem.h"
#include "roomscene.h"
#include "wrapped-card.h"
#include "timed-progressbar.h"
#include "magatamas-item.h"
#include "rolecombobox.h"
#include "serverinfostruct.h"
#include "carditem.h"
#include "generaloverview.h"
#include "heroskincontainer.h"
#include "phase-banner.h"
#include "skilldialogs.h"   // HuashenDialog —— 点化身按钮弹 F12 那个武将一览
#include <QPainter>
#include <QImage>

#include <QToolTip>
#include <QGraphicsSceneHoverEvent>

using namespace QSanProtocol;

EquipPixmapItem::EquipPixmapItem(QGraphicsItem *parent)
    : QGraphicsObject(parent)
{
}

void EquipPixmapItem::setPixmap(const QPixmap &p)
{
    prepareGeometryChange();
    m_pixmap = p;
    update();
}

QRectF EquipPixmapItem::boundingRect() const
{
    // 用 device-independent(逻辑)尺寸 —— pixmap 物理像素 / dpr。supersample
    // 后 pixmap 物理是 slot × s,dpr=s,deviceIndependentSize 还原到 slot 逻辑尺寸。
    return QRectF(QPointF(0, 0), m_pixmap.deviceIndependentSize());
}

void EquipPixmapItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *)
{
    if (m_pixmap.isNull()) return;
    painter->setRenderHint(QPainter::SmoothPixmapTransform, true);
    // drawPixmap(QPointF, QPixmap) 按 pixmap 自身 dpr 渲到逻辑坐标 —— view
    // worldTransform + viewport dpr 共同决定最终设备像素采样率,高分 pixmap 直接发挥。
    painter->drawPixmap(QPointF(0, 0), m_pixmap);
}

QList<CardItem *> GenericCardContainer::cloneCardItems(QList<int> card_ids)
{
    return _createCards(card_ids);
}

QList<CardItem *> GenericCardContainer::_createCards(QList<int> card_ids)
{
    QList<CardItem *> result;
    foreach (int card_id, card_ids)
        result.append(_createCard(card_id));
    return result;
}

CardItem *GenericCardContainer::_createCard(int card_id)
{
    CardItem *item = new CardItem(Sanguosha->getEngineCard(card_id));
    item->setParentItem(this);
    item->setOpacity(0);
    return item;
}

void GenericCardContainer::_destroyCard()
{
    CardItem *card = (CardItem *)sender();
	RoomSceneInstance->removeItem(card);
    card->setVisible(false);
    card->deleteLater();
}

bool GenericCardContainer::_horizontalPosLessThan(const CardItem *card1, const CardItem *card2)
{
    return card1->x() < card2->x();
}

void GenericCardContainer::_disperseCards(QList<CardItem *> &cards, QRectF fillRegion,
    Qt::Alignment align, bool useHomePos, bool keepOrder)
{
    int numCards = cards.length();
    if (numCards<1) return;
    if (!keepOrder&&numCards>1)
		std::sort(cards.begin(), cards.end(), _horizontalPosLessThan);
    // 步长按 cardNormalWidth × visualScale —— 默认 scale=1 与原行为一致;
    // TablePile 等放大的容器 visualScale=1.25,卡间距跟着自动放大,不重叠。
    const qreal vs = cards.first()->visualScale();
    double w = G_COMMON_LAYOUT.m_cardNormalWidth * vs;
    double step = qMin(w, (fillRegion.width() - w) / (numCards - 1));
    align &= Qt::AlignHorizontal_Mask;
    for (int i = 0; i < numCards; i++) {
        if (align == Qt::AlignHCenter)
            w = fillRegion.center().x() + step * (i - (numCards - 1) / 2.0);
        else if (align == Qt::AlignLeft)
            w = fillRegion.left() + step * i + cards[i]->boundingRect().width() / 2.0;
        else if (align == Qt::AlignRight)
            w = fillRegion.right() + step * (i - numCards) + cards[i]->boundingRect().width() / 2.0;
        else
            continue;
        if (useHomePos) cards[i]->setHomePos(QPointF(w, fillRegion.center().y()));
        else cards[i]->setPos(QPointF(w, fillRegion.center().y()));
		cards[i]->setZValue(11.0+_m_highestZ*0.01);
		_m_highestZ++;
    }
}

void GenericCardContainer::onAnimationFinished()
{
    QParallelAnimationGroup *animation = qobject_cast<QParallelAnimationGroup *>(sender());
    if (animation) {
        while (animation->animationCount() > 0)
            animation->takeAnimation(0);
        animation->deleteLater();
    }
}

void GenericCardContainer::_playMoveCardsAnimation(QList<CardItem *> &cards, bool destroyCards)
{
    QParallelAnimationGroup *animation = new QParallelAnimationGroup;
    foreach (CardItem *card_item, cards) {
		if (destroyCards)
            connect(card_item, SIGNAL(movement_animation_finished()), this, SLOT(_destroyCard()));
        animation->addAnimation(card_item->getGoBackAnimation(true));
    }

    //connect(animation, SIGNAL(finished()), this, SLOT(update()));
    connect(animation, SIGNAL(finished()), this, SLOT(onAnimationFinished()));
    animation->start();
}

void GenericCardContainer::addCardItems(QList<CardItem *> &card_items, const CardsMoveStruct &moveInfo)
{
    foreach (CardItem *card_item, card_items) {
        card_item->setPos(mapFromScene(card_item->scenePos()));
        card_item->setParentItem(this);
    }
    _playMoveCardsAnimation(card_items, _addCardItems(card_items, moveInfo));
}

void PlayerCardContainer::_paintPixmap(QGraphicsPixmapItem *&item, const QRect &rect, const QString &key)
{
    _paintPixmap(item, rect, _getPixmap(key));
}

void PlayerCardContainer::_paintPixmap(QGraphicsPixmapItem *&item, const QRect &rect,
    const QString &key, QGraphicsItem *parent)
{
    _paintPixmap(item, rect, _getPixmap(key), parent);
}

void PlayerCardContainer::_paintPixmap(QGraphicsPixmapItem *&item, const QRect &rect, const QPixmap &pixmap)
{
    _paintPixmap(item, rect, pixmap, _m_groupMain);
}

QPixmap PlayerCardContainer::_getPixmap(const QString &key, const QString &sArg, bool cache)
{
    //Q_ASSERT(key.contains("%1"));
    if (key.contains("%2")) {
        QString rKey = key.arg(getResourceKeyName()).arg(sArg);

        if (G_ROOM_SKIN.isImageKeyDefined(rKey))
            return G_ROOM_SKIN.getPixmap(rKey, QString(), cache); // first try "%1key%2 = ...", %1 = "photo", %2 = sArg

        rKey = key.arg(getResourceKeyName());
        return G_ROOM_SKIN.getPixmap(rKey, sArg, cache); // then try "%1key = ..."
    }
	return G_ROOM_SKIN.getPixmap(key, sArg, cache); // finally, try "key = ..."
}

QPixmap PlayerCardContainer::_getPixmap(const QString &key, bool cache)
{
    if (key.contains("%1") && G_ROOM_SKIN.isImageKeyDefined(key.arg(getResourceKeyName())))
        return G_ROOM_SKIN.getPixmap(key.arg(getResourceKeyName()), QString(), cache);
    return G_ROOM_SKIN.getPixmap(key, QString(), cache);
}

void PlayerCardContainer::_paintPixmap(QGraphicsPixmapItem *&item, const QRect &rect,
    const QPixmap &pixmap, QGraphicsItem *parent)
{
    if (item == NULL) {
        item = new QGraphicsPixmapItem(parent);
        item->setTransformationMode(Qt::SmoothTransformation);
    }
    item->setPos(rect.x(), rect.y());
    // pixmap 可能带 devicePixelRatio(@2x 高清素材 / 文字超采样):它的「逻辑尺寸」
    // = 物理尺寸 / dpr,QGraphicsPixmapItem 按逻辑尺寸渲染。逻辑尺寸已等于目标
    // rect 就直接用;否则缩放到 rect 的物理像素(rect × dpr)再标回 dpr —— 最终
    // 逻辑尺寸贴合 rect 且不丢高清。dpr=1 时与原行为完全一致。
    const qreal dpr = pixmap.devicePixelRatio();
    if (pixmap.size() == rect.size() * dpr) {
        item->setPixmap(pixmap);
    } else {
        QPixmap scaled = pixmap.scaled(rect.size() * dpr, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        scaled.setDevicePixelRatio(dpr);
        item->setPixmap(scaled);
    }
    item->setParentItem(parent);
}

void PlayerCardContainer::_clearPixmap(QGraphicsPixmapItem *pixmap)
{
    if (pixmap == nullptr) return;
    QPixmap dummy;
    pixmap->setPixmap(dummy);
    pixmap->hide();
}

void PlayerCardContainer::hideProgressBar()
{
    _m_progressBar->hide();
}

void PlayerCardContainer::showProgressBar(Countdown countdown)
{
    _m_progressBar->setCountdown(countdown);
    _m_progressBar->show();
}

QPixmap PlayerCardContainer::getSmallAvatarIcon(const QString &generalName)
{
    return paintByMask(G_ROOM_SKIN.getGeneralPixmap(generalName, QSanRoomSkin::GeneralIconSize(_m_layout->m_smallAvatarSize)));
}

QPixmap PlayerCardContainer::_getAvatarIcon(const QString &heroName)
{
    int avatarSize = m_player->getGeneral2() ? _m_layout->m_primaryAvatarSize : _m_layout->m_avatarSize;
    return G_ROOM_SKIN.getGeneralPixmap(heroName, (QSanRoomSkin::GeneralIconSize)avatarSize);
}

void PlayerCardContainer::updateAvatar()
{
    if (_m_avatarIcon == nullptr) {
        _m_avatarIcon = new GraphicsPixmapHoverItem(this, _getAvatarParent());
        _m_avatarIcon->setTransformationMode(Qt::SmoothTransformation);
        _m_avatarIcon->setFlag(QGraphicsItem::ItemStacksBehindParent);
    }
    const General *general = nullptr;
    if (m_player) {
        general = m_player->getAvatarGeneral();
		_m_screenNameItem->setVisible(Self != m_player);
		_m_layout->m_screenNameFont.paintText(_m_screenNameItem, _m_layout->m_screenNameArea, Qt::AlignCenter, m_player->screenName());
    }
	QGraphicsPixmapItem *avatarIconTmp = _m_avatarIcon;
    if (general) {
        QString name = m_player->property("avatarIcon").toString();
        if (name.isEmpty()) name = general->objectName();
		
        QPixmap avatarIcon;
		if(m_player->property("avatarIcon2").toString().isEmpty()) avatarIcon = _getAvatarIcon(name);
		else avatarIcon = G_ROOM_SKIN.getGeneralPixmap(name, QSanRoomSkin::GeneralIconSize(_m_layout->m_primaryAvatarSize));
        _paintPixmap(avatarIconTmp, _m_layout->m_avatarArea, avatarIcon, _getAvatarParent());
        // this is just avatar general, perhaps game has not started yet.
        if (m_player->getGeneral()) {
            _paintPixmap(_m_kingdomIcon, _m_layout->m_kingdomIconArea, G_ROOM_SKIN.getPixmap(QSanRoomSkin::S_SKIN_KEY_KINGDOM_ICON, m_player->getKingdom()), _getAvatarParent());
            QString key = inherits("Photo") ? QSanRoomSkin::S_SKIN_KEY_KINGDOM_COLOR_MASK : QSanRoomSkin::S_SKIN_KEY_DASHBOARD_KINGDOM_COLOR_MASK;
            _paintPixmap(_m_kingdomColorMaskIcon, _m_layout->m_kingdomMaskArea, G_ROOM_SKIN.getPixmap(key, m_player->getKingdom()), _getAvatarParent());
            _paintPixmap(_m_handCardBg, _m_layout->m_handCardArea, _getPixmap(QSanRoomSkin::S_SKIN_KEY_HANDCARDNUM, m_player->getKingdom()), _getHandCardNumParent());
			if(name==general->objectName()) name = general->getBriefName();
			else name = Sanguosha->translate(name);
            _m_layout->m_avatarNameFont.paintText(_m_avatarNameItem, _m_layout->m_avatarNameArea, Qt::AlignLeft | Qt::AlignJustify, name);
        } else
            _paintPixmap(_m_handCardBg, _m_layout->m_handCardArea, _getPixmap(QSanRoomSkin::S_SKIN_KEY_HANDCARDNUM, QSanRoomSkin::S_SKIN_KEY_DEFAULT_SECOND), _getHandCardNumParent());
    } else {
        _paintPixmap(avatarIconTmp, _m_layout->m_avatarArea, QSanRoomSkin::S_SKIN_KEY_BLANK_GENERAL, _getAvatarParent());
        _clearPixmap(_m_kingdomColorMaskIcon);
        _clearPixmap(_m_kingdomIcon);
        _paintPixmap(_m_handCardBg, _m_layout->m_handCardArea, _getPixmap(QSanRoomSkin::S_SKIN_KEY_HANDCARDNUM, QSanRoomSkin::S_SKIN_KEY_DEFAULT_SECOND), _getHandCardNumParent());
        _m_avatarArea->setToolTip("");
    }
    _m_avatarIcon->show();
    _adjustComponentZValues();
}

QPixmap PlayerCardContainer::paintByMask(QPixmap source)
{
    QPixmap tmp = G_ROOM_SKIN.getPixmap(QSanRoomSkin::S_SKIN_KEY_GENERAL_CIRCLE_MASK, QString::number(_m_layout->m_circleImageSize), true);
    if (tmp.height() <= 1 && tmp.width() <= 1) return source;
    QPainter p(&tmp);
    p.setCompositionMode(QPainter::CompositionMode_SourceIn);
    p.drawPixmap(0, 0, _m_layout->m_smallAvatarArea.width(), _m_layout->m_smallAvatarArea.height(), source);
    return tmp;
}

void PlayerCardContainer::updateSmallAvatar()
{
    updateAvatar();

    if (_m_smallAvatarIcon == nullptr) {
        _m_smallAvatarIcon = new GraphicsPixmapHoverItem(this, _getAvatarParent());
        _m_smallAvatarIcon->setTransformationMode(Qt::SmoothTransformation);
        _m_smallAvatarIcon->setFlag(QGraphicsItem::ItemStacksBehindParent);
    }

    QString name;
    if (m_player){
		name = m_player->getGeneral2Name();
		if (name.isEmpty()) name = m_player->property("avatarIcon2").toString();
	}
    if (name.isEmpty()) {
        _clearPixmap(_m_smallAvatarIcon);
        _clearPixmap(_m_circleItem);
        _m_layout->m_smallAvatarNameFont.paintText(_m_smallAvatarNameItem, _m_layout->m_smallAvatarNameArea, Qt::AlignLeft | Qt::AlignJustify, name);
        _m_smallAvatarArea->setToolTip(name);
    } else {
		QGraphicsPixmapItem *smallAvatarIconTmp = _m_smallAvatarIcon;
        _paintPixmap(smallAvatarIconTmp, _m_layout->m_smallAvatarArea, paintByMask(G_ROOM_SKIN.getGeneralPixmap(name, QSanRoomSkin::GeneralIconSize(_m_layout->m_smallAvatarSize))), _getAvatarParent());
        _paintPixmap(_m_circleItem, _m_layout->m_circleArea, QString(QSanRoomSkin::S_SKIN_KEY_GENERAL_CIRCLE_IMAGE).arg(_m_layout->m_circleImageSize), _getAvatarParent());
		if(m_player->getGeneral2()) name = m_player->getGeneral2()->getBriefName();
		else name = Sanguosha->translate(name);
        _m_layout->m_smallAvatarNameFont.paintText(_m_smallAvatarNameItem, _m_layout->m_smallAvatarNameArea, Qt::AlignLeft | Qt::AlignJustify, name);
        _m_smallAvatarIcon->show();
    }
    _adjustComponentZValues();
}

void PlayerCardContainer::updatePhase()
{
	if(m_player&&m_player->isAlive()){
		if(m_player->getPhase() < Player::NotActive){
			QRect phaseArea = _m_layout->m_phaseArea.getTranslatedRect(_getPhaseParent()->boundingRect().toRect());
			// 阶段横幅改为矢量绘制:按 phaseArea ×超采样系数 渲染一张高分位图,
			// 标上 devicePixelRatio —— 逻辑尺寸仍等于 phaseArea,场景被 fitInView
			// 缩放时依旧清晰。updatePhase 仅在换阶段时调用,重绘开销可忽略。
			const int s = getUITextSupersample();
			QPixmap banner(phaseArea.size() * s);
			banner.setDevicePixelRatio(s);
			banner.fill(Qt::transparent);
			QPainter bannerPainter(&banner);
			bannerPainter.setRenderHints(QPainter::Antialiasing
				| QPainter::SmoothPixmapTransform | QPainter::TextAntialiasing);
			paintPhaseBanner(&bannerPainter,
				QRectF(QPointF(0, 0), QSizeF(phaseArea.size())),
				m_player->getPhase());
			bannerPainter.end();
			_paintPixmap(_m_phaseIcon, phaseArea, banner, _getPhaseParent());
			_m_phaseIcon->show();
		}else{
			if (_m_progressBar) _m_progressBar->hide();
			if (_m_phaseIcon) _m_phaseIcon->hide();
		}
	}else
        _clearPixmap(_m_phaseIcon);
}

void PlayerCardContainer::updateHp()
{
    //Q_ASSERT(_m_hpBox && _m_saveMeIcon && m_player);
    _m_hpBox->setHp(m_player->getHp());
    _m_hpBox->setMaxHp(m_player->getMaxHp());
    _m_hpBox->update();
    _m_saveMeIcon->setVisible(m_player->isAlive()&&m_player->hasFlag("Global_Dying"));
}

static bool CompareByNumber(const Card *card1, const Card *card2)
{
    return card1->getNumber() < card2->getNumber();
}

void PlayerCardContainer::updatePile(const QString &pile_name)
{
    if (!m_player) return;

    QStringList treasureNames;
	foreach(const Card *e, m_player->getEquips())
		treasureNames << e->objectName();

    QList<int> pile = m_player->getPile(pile_name);
    if (pile.isEmpty()) {
        if (_m_privatePiles.contains(pile_name)) {
			_m_privatePiles[pile_name]->widget()->deleteLater();
			_m_privatePiles[pile_name]->setWidget(nullptr);
			delete _m_privatePiles[pile_name];
            _m_privatePiles.remove(pile_name);
        }
    } else {
        // retrieve menu and create a new pile if necessary
        QPushButton *button;
        if (_m_privatePiles.contains(pile_name)) {
            button = (QPushButton *)_m_privatePiles[pile_name]->widget();
			if(button->menu()) button->menu()->deleteLater();
        } else {
            button = new QPushButton;
            button->setObjectName(pile_name);
            if (treasureNames.contains(pile_name))
                button->setProperty("treasure", "true");
            else {
                button->setProperty("private_pile", "true");
                button->setStyleSheet("background-color:black");
            }
            _m_privatePiles[pile_name] = new QGraphicsProxyWidget(_getPileParent());
            _m_privatePiles[pile_name]->setObjectName(pile_name);
            _m_privatePiles[pile_name]->setWidget(button);
        }
        button->setText(QString("%1(%2)").arg(Sanguosha->translate(pile_name)).arg(pile.length()));

        //Sort the cards in pile by number can let players know what is in this pile more clear.
        //If someone has "buqu", we can got which card he need or which he hate easier.
        QList<const Card *> cards;
        foreach (int id, pile){
            const Card *card = Sanguosha->getEngineCard(id);
			if(card) cards << card;
		}
        if(cards.isEmpty()){
			button->setMenu(nullptr);
		}else{
			QMenu* menu = new QMenu(button);
			std::sort(cards.begin(), cards.end(), CompareByNumber);
			foreach(const Card *card, cards)
				menu->addAction(G_ROOM_SKIN.getCardSuitPixmap(card->getSuit()), card->getFullName());
			if (treasureNames.contains(pile_name)) menu->setProperty("treasure", "true");
			else menu->setProperty("private_pile", "true");
			button->setMenu(menu);
		}
    }

    QList<QGraphicsProxyWidget *> widgets, widgets_p;
    foreach (QGraphicsProxyWidget *widget, _m_privatePiles.values()) {
        if (treasureNames.contains(widget->objectName())) widgets << widget;
        else widgets_p << widget;
    }
    widgets << widgets_p;
    for (int i = 0; i < widgets.length(); i++) {
        //widgets[i]->resize(_m_layout->m_privatePileButtonSize);
        widgets[i]->setPos(_m_layout->m_privatePileStartPos + i * _m_layout->m_privatePileStep);
    }
}

void PlayerCardContainer::updateHuashen()
{
    // 化身武将名存在 Huashens property(服务端广播给所有客户端),但化身对其他玩家
    // 隐藏 —— 只在自己的容器渲染下拉菜单,与 F12/HuashenDialog 行为一致。
    static const QString key = "huashen-list";

    QStringList huashens;
    if (m_player != nullptr && m_player == Self) {
        QString prop = m_player->property("Huashens").toString();
        if (!prop.isEmpty())
            huashens = prop.split("+");
    }

    if (huashens.isEmpty()) {
        if (_m_privatePiles.contains(key)) {
            _m_privatePiles[key]->widget()->deleteLater();
            _m_privatePiles[key]->setWidget(nullptr);
            delete _m_privatePiles[key];
            _m_privatePiles.remove(key);
        }
    } else {
        // 复用私人牌堆(不屈)那套按钮外观与定位;点击直接弹 F12 那个化身武将一览(HuashenDialog),
        // 比下拉菜单能看到头像/技能,信息更全。连接只在新建按钮时挂一次,避免复用时重复弹窗。
        QPushButton *button;
        if (_m_privatePiles.contains(key)) {
            button = (QPushButton *)_m_privatePiles[key]->widget();
        } else {
            button = new QPushButton;
            button->setObjectName(key);
            button->setProperty("private_pile", "true");
            button->setStyleSheet("background-color:black");
            _m_privatePiles[key] = new QGraphicsProxyWidget(_getPileParent());
            _m_privatePiles[key]->setObjectName(key);
            _m_privatePiles[key]->setWidget(button);
            connect(button, &QPushButton::clicked, this, []() {
                if (Self->property("Huashens").toString().isEmpty()) return;
                static HuashenDialog *dialog = new HuashenDialog;
                dialog->popup();
            });
        }
        button->setText(QString("%1(%2)").arg(Sanguosha->translate("huashen")).arg(huashens.length()));
    }

    QList<QGraphicsProxyWidget *> widgets = _m_privatePiles.values();
    for (int i = 0; i < widgets.length(); i++)
        widgets[i]->setPos(_m_layout->m_privatePileStartPos + i * _m_layout->m_privatePileStep);
}

void PlayerCardContainer::updateMark(const QString &mark_name, int mark_num)
{
    /*ClientPlayer *player = (ClientPlayer *)sender();
    if (!player) player = m_player;
    if (!player) return;*/

    if (mark_num==0) {
        if (_m_privatePiles.contains(mark_name)) {
			_m_privatePiles[mark_name]->widget()->deleteLater();
			_m_privatePiles[mark_name]->setWidget(nullptr);
            delete _m_privatePiles[mark_name];
            _m_privatePiles.remove(mark_name);
        }
    } else {
        QPushButton *button = new QPushButton;
		button->setObjectName(mark_name);
		button->setProperty("private_pile", "true");
		//button->setStyleSheet("background-color:transparent");//把标记背景变透明
        if (_m_privatePiles.contains(mark_name)){
			_m_privatePiles[mark_name]->widget()->deleteLater();
			_m_privatePiles[mark_name]->setWidget(nullptr);
		}else{
			_m_privatePiles[mark_name] = new QGraphicsProxyWidget(_getPileParent());
			_m_privatePiles[mark_name]->setObjectName(mark_name);
		}

        QStringList new_mark;
		QString text, dest, arg, arg2, arg3;
        foreach (QString name, mark_name.mid(1).split("+")) {
            if (name.startsWith("#")) {
				dest = name.mid(1);
				if (name.endsWith("Clear") || name.endsWith("-Keep"))
					dest = dest.split("-").first();
				else if (name.endsWith("_lun"))
					dest.remove("_lun");
            }else if (name.startsWith("arg:")) {
				arg = name.mid(1);
				if (name.endsWith("Clear") || name.endsWith("-Keep"))
					arg = arg.split("-").first();
				else if (name.endsWith("_lun"))
					arg.remove("_lun");
            }else if (name.startsWith("arg2:")) {
				arg2 = name.mid(1);
				if (name.endsWith("Clear") || name.endsWith("-Keep"))
					arg2 = arg2.split("-").first();
				else if (name.endsWith("_lun"))
					arg2.remove("_lun");
            }else if (name.startsWith("arg3:")) {
				arg3 = name.mid(1);
				if (name.endsWith("Clear") || name.endsWith("-Keep"))
					arg3 = arg3.split("-").first();
				else if (name.endsWith("_lun"))
					arg3.remove("_lun");
            }else if (name.endsWith("Clear") || name.endsWith("-Keep")) {
                name = name.split("-").first();
                new_mark.append(name);
                text.append(Sanguosha->translate(name));
            } else if (name.endsWith("_lun")) {
                name.remove("_lun");
                new_mark.append(name);
                text.append(Sanguosha->translate(name));
            } else {
                new_mark.append(name);
                text.append(Sanguosha->translate(name));
            }
        }

        if (mark_num != 1)
            text.append(QString("[%1]").arg(mark_num));
        button->setText(text);

        if (mark_name.endsWith("+#tuoyu"))
            button->setToolTip(Sanguosha->translate(":tuoyuarea"));
        else if(new_mark.length()>0){
			text = Sanguosha->translate(":&" + new_mark.join("+"));
			if (text.contains(":&")) {
				if (!dest.isEmpty()) {
					text = Sanguosha->translate(":&commonmarktooltip");
					text.replace("%dest", ClientInstance->getPlayerName(dest));
					button->setToolTip(text);
				}
			} else {
				if (!dest.isEmpty()) text.replace("%dest", ClientInstance->getPlayerName(dest));
				if (!arg3.isEmpty()) text.replace("%arg3", ClientInstance->getPlayerName(arg3));
				if (!arg2.isEmpty()) text.replace("%arg2", ClientInstance->getPlayerName(arg2));
				if (!arg.isEmpty()) text.replace("%arg", ClientInstance->getPlayerName(arg));
				if (text.contains("%src+1")) text.replace("%src+1", QString::number(mark_num+1));
				else text.replace("%src", QString::number(mark_num));
				button->setToolTip(text);
			}
		}
		_m_privatePiles[mark_name]->setWidget(button);
    }

    QList<QGraphicsProxyWidget *> widgets = _m_privatePiles.values();
    for (int i = 0; i < widgets.length(); i++) {
        //widgets[i]->resize(_m_layout->m_privatePileButtonSize);
        widgets[i]->setPos(_m_layout->m_privatePileStartPos + i * _m_layout->m_privatePileStep);
    }
}

void PlayerCardContainer::updateDrankState()
{
    if (m_player->getMark("drank") > 0)
        _m_avatarArea->setBrush(G_PHOTO_LAYOUT.m_drankMaskColor);
    else
        _m_avatarArea->setBrush(Qt::NoBrush);
}

void PlayerCardContainer::updateDuanchang()
{
    return;
}

void PlayerCardContainer::updateHandcardNum()
{
    //QString num = "0 /  0";
    //if (m_player) num = QString("%1 /  %2").arg(m_player->getHandcardNum()).arg(m_player->property("handMax").toInt());
    QString num = "0";
    if (m_player) num = QString::number(m_player->getHandcardNum());
    _m_layout->m_handCardFont.paintText(_m_handCardNumText, _m_layout->m_handCardArea, Qt::AlignCenter, num);
    _m_handCardNumText->setVisible(true);
}

void PlayerCardContainer::updateMarks()
{
    if (!_m_markItem) return;
    QRect parentRect = _getMarkParent()->boundingRect().toRect();
    QSize markSize = _m_markItem->boundingRect().size().toSize();
    QRect newRect = _m_layout->m_markTextArea.getTranslatedRect(parentRect, markSize);
    if (_m_layout == &G_PHOTO_LAYOUT)
        _m_markItem->setPos(newRect.topLeft());
    else
        _m_markItem->setPos(newRect.left(), newRect.top() + newRect.height() / 2);
}

// 与皮肤底图边框对齐的装备槽落位:皮肤定义的 m_equipAreas 与 modded photo 底图槽
// 略有错位,这里做统一修正。
// - 仪表盘:x 统一对到槽 0(modded 资源里槽 4 单独偏左,强行拉齐),y 在槽 0 与槽 4
//   之间线性等距插值,避免槽间距忽宽忽窄。
// - 敌方头像:-1 马(OffensiveHorse,默认 correct=-1,对应 OffensiveHorseLocation)
//   保留原位,其余 4 个槽向右挪一点 —— 否则 -1 马的花色/点数会蹭出 photo 边框。
//   注意命名反直觉:OffensiveHorse 显示为「-1」,DefensiveHorse 显示为「+1」。
QPoint PlayerCardContainer::_equipSlotPos(int slot) const
{
	const bool isDashboard = (_m_layout != &G_PHOTO_LAYOUT);
	if(isDashboard){
		const int N = S_EQUIP_AREA_LENGTH;
		const int topY = _m_layout->m_equipAreas[0].y() - 2;
		const int botY = _m_layout->m_equipAreas[N - 1].y() + 2;
		const int x    = _m_layout->m_equipAreas[0].x() - 4;
		const int y    = topY + ((botY - topY) * slot + (N - 1) / 2) / (N - 1);
		return QPoint(x, y);
	}
	QPoint base = _m_layout->m_equipAreas[slot].topLeft();
	if(slot != EquipCard::OffensiveHorseLocation) base += QPoint(1, 0);
	return base;
}

void PlayerCardContainer::_updateEquips()
{
    if(!m_player) return;
	for (int i = 0; i < S_EQUIP_AREA_LENGTH; i++) {
		if(m_player->hasEquipArea(i)){
			if(_m_equipCards[i]){
				const Card *card = _m_equipCards[i]->getCard();
				_m_equipRegions[i]->setPixmap(_getEquipPixmap(card, i));
				_m_equipRegions[i]->setPos(_equipSlotPos(i));
				_m_equipRegions[i]->setToolTip(card->getDescription());
			}else
				_m_equipRegions[i]->setOpacity(0);
		}else if(_m_equipCards[i]==nullptr){
			_m_equipRegions[i]->setPixmap(_getEquipPixmap(nullptr, i));
			_m_equipRegions[i]->setPos(_equipSlotPos(i));
			_m_equipRegions[i]->setToolTip("");
			_m_equipRegions[i]->setOpacity(1);
			_m_equipRegions[i]->show();
		}
    }
}

void PlayerCardContainer::refresh(bool killed)
{
	if(m_player){
        if (_m_chainIcon) _m_chainIcon->setVisible(m_player->isChained());
        if (_m_faceTurnedIcon) _m_faceTurnedIcon->setVisible(!m_player->faceUp());
        if (_m_actionIcon) _m_actionIcon->setVisible(m_player->hasFlag("actioned"));
        if (_m_saveMeIcon) _m_saveMeIcon->setVisible(m_player->isAlive()&&m_player->hasFlag("Global_Dying"));
        if (_m_deathIcon && !(ServerInfo.GameMode == "04_1v3" && m_player->getGeneralName() != "shenlvbu2" && m_player->getGeneralName() != "shenlvbu3"))
            _m_deathIcon->setVisible(m_player->isDead());
	}else{
        _m_chainIcon->setVisible(false);
        _m_faceTurnedIcon->setVisible(false);
        _m_actionIcon->setVisible(false);
        _m_saveMeIcon->setVisible(false);
	}
    updateHandcardNum();
    _adjustComponentZValues(killed);
}

void PlayerCardContainer::repaintAll(bool all)
{
    _m_avatarArea->setRect(_m_layout->m_avatarArea);
    _m_smallAvatarArea->setRect(_m_layout->m_smallAvatarArea);

    //updateAvatar();
    updateSmallAvatar();
    updatePhase();
    updateMarks();
    _updateProgressBar();
    _updateDeathIcon();
    _updateEquips();
    updateDelayedTricks();

    if (_m_huashenAnimation != nullptr)
        startHuaShen(_m_huashenGeneralName, _m_huashenSkillName);

    _paintPixmap(_m_faceTurnedIcon, _m_layout->m_avatarArea, QSanRoomSkin::S_SKIN_KEY_FACETURNEDMASK,
        _getAvatarParent());
    _paintPixmap(_m_chainIcon, _m_layout->m_chainedIconRegion, QSanRoomSkin::S_SKIN_KEY_CHAIN,
        _getAvatarParent());
    _paintPixmap(_m_saveMeIcon, _m_layout->m_saveMeIconRegion, QSanRoomSkin::S_SKIN_KEY_SAVE_ME_ICON,
        _getAvatarParent());
    _paintPixmap(_m_actionIcon, _m_layout->m_actionedIconRegion, QSanRoomSkin::S_SKIN_KEY_ACTIONED_ICON,
        _getAvatarParent());

    if (m_changePrimaryHeroSKinBtn) {
        m_changePrimaryHeroSKinBtn->setPos(_m_layout->m_changePrimaryHeroSkinBtnPos);
    }
    if (m_changeSecondaryHeroSkinBtn) {
        m_changeSecondaryHeroSkinBtn->setPos(_m_layout->m_changeSecondaryHeroSkinBtnPos);
    }

    if (_m_roleComboBox != nullptr)
        _m_roleComboBox->setPos(_m_layout->m_roleComboBoxPos);

    _m_hpBox->setIconSize(_m_layout->m_magatamaSize);
    _m_hpBox->setOrientation(_m_layout->m_magatamasHorizontal ? Qt::Horizontal : Qt::Vertical);
    _m_hpBox->setBackgroundVisible(_m_layout->m_magatamasBgVisible);
    _m_hpBox->setAnchorEnable(true);
    _m_hpBox->setAnchor(_m_layout->m_magatamasAnchor, _m_layout->m_magatamasAlign);
    _m_hpBox->setImageArea(_m_layout->m_magatamaImageArea);
    _m_hpBox->update();
	if(all){
		updateHp();
		for (int i = 0; i < S_EQUIP_AREA_LENGTH; i++) {
			if(_m_equipCards[i]){
				_m_equipCards[i]->setHomeOpacity(0.0);
				delete _m_equipCards[i];
			}
			_m_equipCards[i] = nullptr;
			_m_equipRegions[i]->setPixmap(QPixmap());
			_m_equipRegions[i]->setOpacity(0);
			_m_equipRegions[i]->hide();
		}
		QList<CardItem *> card_items = _createCards(m_player->getEquipsId());
		addEquips(card_items);
		for (int i = 0; i < _m_judgeIcons.length(); i++){
			_m_judgeIcons[i]->setOpacity(0);
			delete _m_judgeIcons[i];
		}
		_m_judgeIcons.clear();
		card_items = _createCards(m_player->getJudgingAreaID());
		addDelayedTricks(card_items);
		foreach (QGraphicsProxyWidget *widget, _m_privatePiles.values())
			delete widget;
		_m_privatePiles.clear();
		foreach (QString pn, m_player->getPileNames())
			updatePile(pn);
		updateHuashen();
		_allZAdjusted = false;
	}

    refresh();
}

void PlayerCardContainer::_createRoleComboBox()
{
    _m_roleComboBox = new RoleComboBox(_getRoleComboBoxParent());
}

void PlayerCardContainer::setPlayer(ClientPlayer *player)
{
    m_player = player;
    if (player) {
        connect(player, SIGNAL(general_changed()), this, SLOT(updateAvatar()));
        connect(player, SIGNAL(general2_changed()), this, SLOT(updateSmallAvatar()));
        connect(player, SIGNAL(state_changed()), this, SLOT(refresh()));
        connect(player, SIGNAL(phase_changed()), this, SLOT(updatePhase()));
        connect(player, SIGNAL(drank_changed()), this, SLOT(updateDrankState()));
        connect(player, SIGNAL(duanchang_invoked()), this, SLOT(updateDuanchang()));
        connect(player, SIGNAL(pile_changed(QString)), this, SLOT(updatePile(QString)));
        connect(player, SIGNAL(Mark_changed(QString, int)), this, SLOT(updateMark(QString, int)));
        connect(player, SIGNAL(huashens_changed()), this, SLOT(updateHuashen()));
        connect(player, SIGNAL(role_changed(QString)), _m_roleComboBox, SLOT(fix(QString)));
        connect(player, SIGNAL(hp_changed()), this, SLOT(updateHp()));

        QTextDocument *textDoc = m_player->getMarkDoc();
        Q_ASSERT(_m_markItem);
        _m_markItem->setDocument(textDoc);
        connect(textDoc, SIGNAL(contentsChanged()), this, SLOT(updateMarks()));
    }
    updateAvatar();
    refresh();
}

QList<CardItem *> PlayerCardContainer::removeDelayedTricks(const QList<int> &cardIds)
{
    QList<CardItem *> result;
    foreach (int card_id, cardIds) {
        CardItem *item = CardItem::FindItem(_m_judgeCards, card_id);
        if(!item) continue;
        int index = _m_judgeCards.indexOf(item);
        QRect start = _m_layout->m_delayedTrickFirstRegion;
        QPoint step = _m_layout->m_delayedTrickStep;
        start.translate(step * index);
        item->setOpacity(0);
        item->setPos(start.center());
        _m_judgeCards.removeAt(index);
        delete _m_judgeIcons.takeAt(index);
        result.append(item);
    }
    updateDelayedTricks();
    return result;
}

void PlayerCardContainer::updateDelayedTricks()
{
	for (int i = 0; i < _m_judgeIcons.length(); i++) {
        QRect start = _m_layout->m_delayedTrickFirstRegion;
        QPoint step = _m_layout->m_delayedTrickStep;
        start.translate(step * i);
        _m_judgeIcons[i]->setPos(start.topLeft());
    }
    if(!m_player) return;
	if(m_player->hasJudgeArea()){
		if(_m_judgeCards.isEmpty()){
			for (int i = 0; i < _m_judgeIcons.length(); i++){
				_m_judgeIcons[i]->setOpacity(0);
				delete _m_judgeIcons[i];
			}
			_m_judgeIcons.clear();
		}
	}else{
		for (int i = 0; i < _m_judgeCards.length(); i++)
			delete _m_judgeCards[i];
		_m_judgeCards.clear();
		for (int i = 0; i < _m_judgeIcons.length(); i++){
			_m_judgeIcons[i]->setOpacity(0);
			delete _m_judgeIcons[i];
		}
		_m_judgeIcons.clear();
		QRect start = _m_layout->m_delayedTrickFirstRegion;
		QGraphicsPixmapItem *item = new QGraphicsPixmapItem(_getDelayedTrickParent());
		_paintPixmap(item, start, G_ROOM_SKIN.getCardJudgeIconPixmap(QString("Judgelose")));
		item->setOpacity(1);
		_m_judgeIcons.append(item);
	}
}

void PlayerCardContainer::addDelayedTricks(QList<CardItem *> &tricks)
{
    foreach (CardItem *trick, tricks) {
        QGraphicsPixmapItem *item = new QGraphicsPixmapItem(_getDelayedTrickParent());
        QRect start = _m_layout->m_delayedTrickFirstRegion;
        QPoint step = _m_layout->m_delayedTrickStep;
        start.translate(step * int(_m_judgeCards.size()));
        const Card *tc = trick->getCard();
        _paintPixmap(item, start, G_ROOM_SKIN.getCardJudgeIconPixmap(tc->objectName()));
        trick->setHomeOpacity(0);
        trick->setHomePos(start.center());
        QString toolTip = Sanguosha->getEngineCard(tc->getId())->getLogName();
		toolTip.append("<br/>").append(tc->getDescription());
		if(tc->isKindOf("Xumou")) toolTip = "";
        item->setToolTip(toolTip);
        _m_judgeCards.append(trick);
        _m_judgeIcons.append(item);
    }
}

namespace {
    // 装备行文字用隶书(整行矢量化后,装备名/马术距离不再是位图烤字,4K 下清晰)。
    QFont equipRowFont(int pixelSize)
    {
        QFont f;
        QStringList eqFonts = QStringList() << QStringLiteral("隶书")
                                            << QStringLiteral("LiSu")
                                            << QStringLiteral("STLiti")
                                            << QStringLiteral("微软雅黑");
#ifdef ANDROID
        QString eqFamily = androidResolveFontFamily(eqFonts);
        if (!eqFamily.isEmpty())
            f.setFamily(eqFamily);
        else
#endif
            f.setFamilies(eqFonts);
        f.setPixelSize(qMax(8, pixelSize));
        f.setBold(true);
        f.setStyleStrategy(QFont::PreferAntialias);
        f.setHintingPreference(QFont::PreferNoHinting);
        return f;
    }

    // 装备名按可用宽度自适应:只有名称真的放不下时才逐步收紧字间距、再收字形宽度。
    // 短名(绝大多数装备)保持原始字宽,不再被全局拍扁。
    QFont equipNameFontFit(int pixelSize, const QString &text, qreal maxWidth)
    {
        QFont f = equipRowFont(pixelSize);
        if (maxWidth <= 0.0 || text.isEmpty())
            return f;
        if (QFontMetricsF(f).horizontalAdvance(text) <= maxWidth)
            return f;
        qreal spacing = 0.0;
        while (QFontMetricsF(f).horizontalAdvance(text) > maxWidth && spacing > -3.0) {
            spacing -= 0.5;
            f.setLetterSpacing(QFont::AbsoluteSpacing, spacing);
        }
        int stretch = 100;
        while (QFontMetricsF(f).horizontalAdvance(text) > maxWidth && stretch > 70) {
            stretch -= 2;
            f.setStretch(stretch);
        }
        return f;
    }

    // 把整数转中文大写数字(武器攻击距离用),范围外回退阿拉伯数字。
    QString chineseNumeral(int n)
    {
        static const QString d[] = {
            QStringLiteral("〇"), QStringLiteral("一"), QStringLiteral("二"),
            QStringLiteral("三"), QStringLiteral("四"), QStringLiteral("五"),
            QStringLiteral("六"), QStringLiteral("七"), QStringLiteral("八"),
            QStringLiteral("九")
        };
        if (n >= 0 && n < 10) return d[n];
        if (n >= 10 && n < 20)
            return QStringLiteral("十") + (n % 10 ? d[n % 10] : QString());
        return QString::number(n);
    }

    // 装备图标:取该装备「高清卡牌主图」中部插画作图标。裁剪区按 400×560 基准卡面
    // 的 (63,121)-(338,332) 归一化(横向 275:211);边缘羽化 2px,融入白底不显硬边。
    // ssample 为 UI 文字超采样倍数,图标按 device 像素渲染,4K 下保持清晰。
    void paintEquipCardArtIcon(QPainter &p, const QRectF &box, const QString &cardName,
                               int ssample)
    {
        QPixmap card = G_ROOM_SKIN.getCardMainPixmap(cardName, true);
        if (card.width() < 4 || card.height() < 4)
            return;   // 卡图缺失:留空,不画图标
        const qreal cw = card.width(), ch = card.height();
        QRectF src(cw * (63.0 / 400.0), ch * (121.0 / 560.0),
                   cw * (275.0 / 400.0), ch * (211.0 / 560.0));
        src &= QRectF(0, 0, cw, ch);

        const int W = qMax(1, qRound(box.width() * ssample));
        const int H = qMax(1, qRound(box.height() * ssample));
        QImage img(W, H, QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::transparent);
        {
            QPainter ip(&img);
            ip.setRenderHint(QPainter::SmoothPixmapTransform, true);
            ip.drawPixmap(QRectF(0, 0, W, H), card, src);
        }
        // 边缘羽化:外圈 2px(逻辑)按到边距离线性淡出到透明
        const qreal feather = 2.0 * ssample;
        if (feather >= 1.0) {
            for (int y = 0; y < H; ++y) {
                QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
                for (int x = 0; x < W; ++x) {
                    const qreal dist = qMin(qMin<qreal>(x, W - 1 - x),
                                            qMin<qreal>(y, H - 1 - y));
                    if (dist >= feather) continue;
                    const qreal f = dist / feather;
                    const QRgb c = line[x];
                    line[x] = qRgba(qRound(qRed(c) * f), qRound(qGreen(c) * f),
                                    qRound(qBlue(c) * f), qRound(qAlpha(c) * f));
                }
            }
        }
        p.drawImage(box, img);
    }

    // 装备行背景:米色底 (217,212,190) + 1px 黑色细描边。
    void paintEquipRowBg(QPainter &p, const QRectF &row)
    {
        p.save();
        p.setRenderHint(QPainter::Antialiasing, false);
        p.fillRect(row, QColor(217, 212, 190));
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(0, 0, 0, 179), 1.0));
        p.drawRect(row.adjusted(0.5, 0.5, -0.5, -0.5));
        p.restore();
    }

    // 可分离盒式模糊(对预乘 ARGB 图就地模糊;多趟逼近高斯)。
    void boxBlurArgb(QImage &img, int radius, int passes)
    {
        const int w = img.width(), h = img.height();
        if (radius < 1 || w < 2 || h < 2) return;
        for (int pass = 0; pass < passes; ++pass) {
            QImage tmp = img;                              // 横向
            for (int y = 0; y < h; ++y) {
                const QRgb *src = reinterpret_cast<const QRgb *>(tmp.constScanLine(y));
                QRgb *dst = reinterpret_cast<QRgb *>(img.scanLine(y));
                for (int x = 0; x < w; ++x) {
                    int a = 0, rr = 0, gg = 0, bb = 0, cnt = 0;
                    for (int k = -radius; k <= radius; ++k) {
                        const int xx = x + k;
                        if (xx < 0 || xx >= w) continue;
                        const QRgb c = src[xx];
                        a += qAlpha(c); rr += qRed(c); gg += qGreen(c); bb += qBlue(c);
                        ++cnt;
                    }
                    dst[x] = qRgba(rr / cnt, gg / cnt, bb / cnt, a / cnt);
                }
            }
            tmp = img;                                     // 纵向
            for (int y = 0; y < h; ++y) {
                QRgb *dst = reinterpret_cast<QRgb *>(img.scanLine(y));
                for (int x = 0; x < w; ++x) {
                    int a = 0, rr = 0, gg = 0, bb = 0, cnt = 0;
                    for (int k = -radius; k <= radius; ++k) {
                        const int yy = y + k;
                        if (yy < 0 || yy >= h) continue;
                        const QRgb c = reinterpret_cast<const QRgb *>(
                            tmp.constScanLine(yy))[x];
                        a += qAlpha(c); rr += qRed(c); gg += qGreen(c); bb += qBlue(c);
                        ++cnt;
                    }
                    dst[x] = qRgba(rr / cnt, gg / cnt, bb / cnt, a / cnt);
                }
            }
        }
    }

    // 柔光文字:文字渲染到离屏图后多趟盒式模糊,得到「背后一盏灯」般的弥散光晕,
    // 再在上面叠深色正文。调用前需先 setFont。flags 传 Qt::Alignment。
    void drawGlowText(QPainter &p, const QRectF &r, int flags, const QString &text,
                      const QColor &textColor, const QColor &glowColor)
    {
        const qreal dpr = qMax(1.0, p.device()->devicePixelRatioF());
        const int pad = 8;                                  // 留给光晕扩散的边距
        const int W = qMax(1, qRound((r.width() + 2 * pad) * dpr));
        const int H = qMax(1, qRound((r.height() + 2 * pad) * dpr));
        QImage glow(W, H, QImage::Format_ARGB32_Premultiplied);
        glow.fill(Qt::transparent);
        {
            QPainter gp(&glow);
            gp.scale(dpr, dpr);
            gp.setFont(p.font());
            gp.setPen(glowColor);
            gp.drawText(QRectF(pad, pad, r.width(), r.height()), flags, text);
        }
        boxBlurArgb(glow, qMax(1, qRound(1.6 * dpr)), 3);
        p.save();
        const QRectF glowDst(r.x() - pad, r.y() - pad,
                             r.width() + 2 * pad, r.height() + 2 * pad);
        for (int i = 0; i < 2; ++i)   // 叠两遍,模糊后的光晕更实、在浅底上也看得清
            p.drawImage(glowDst, glow);
        p.setPen(textColor);
        p.drawText(r, flags, text);
        p.restore();
    }
}

QPixmap PlayerCardContainer::_getEquipPixmap(const Card *equip, int slot)
{
    // 装备行整行矢量绘制:米色底 + 黑细描边 + 高清卡图裁出的图标 + 隶书装备名。
    // 行内文字分两段并竖直居中:前缀位(武器=攻击距离中文大写 / 马=马术距离 +1/-1 /
    // 防具宝物留空)+ 名称位 —— 留空也占位,使各类装备名称起始位置对齐。
    // 尺寸按当前皮肤该装备槽 m_equipAreas[slot]:己方仪表盘整行、敌方头像马牌半宽并排。
    const int s = getUITextSupersample();
    const QSize slotSize = _m_layout->m_equipAreas[slot].size();
    QPixmap equipIcon(slotSize * s);
    equipIcon.fill(Qt::transparent);
    equipIcon.setDevicePixelRatio(s);

    // 空装备槽:留空不绘制,保持简洁。
    if (!equip)
        return equipIcon;

    QPainter painter(&equipIcon);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.setRenderHint(QPainter::TextAntialiasing);
    painter.setRenderHint(QPainter::Antialiasing);   // 描边/底色形状走 AA,边缘不锯齿

    const Card *realCard = Sanguosha->getEngineCard(equip->getEffectiveId());
    if (realCard->objectName().contains("_zhizhe_")) realCard = equip;

    const bool isHorse = equip->isKindOf("Horse");
    const bool isDashboard = (_m_layout != &G_PHOTO_LAYOUT);   // 己方仪表盘 vs 敌方头像

    if (isDashboard) {
        // ===== 己方仪表盘:按 298×50 基准布局缩放绘制 =====
        // 实际槽宽多为基准的一半(149×25),k 为「基准→实际」缩放系数。
        const qreal k = slotSize.width() / 298.0;
        const QRectF outer(0, 0, slotSize.width(), slotSize.height());
        painter.fillRect(outer, QColor(0, 0, 0));                 // 黑色边框底
        const QRectF inner = outer.adjusted(0.0, 4.0 * k, -4.0 * k, -4.0 * k);
        painter.fillRect(inner, QColor(217, 212, 190));           // 米色底

        // 图标区:基准横向 16 起,上下铺满装备条,等比(275:211)。
        const qreal iconH = inner.height();
        const qreal iconW = iconH * 275.0 / 211.0;
        const QRectF iconBox(16.0 * k - 4.0, inner.top(), iconW, iconH);
        paintEquipCardArtIcon(painter, iconBox, equip->objectName(), s);

        QRect suitArea  = isHorse ? _m_layout->m_horseSuitArea  : _m_layout->m_equipSuitArea;
        QRect pointArea = isHorse ? _m_layout->m_horsePointArea : _m_layout->m_equipPointArea;

        // 隶书文字:字号略小于行高,带弱外发光。
        const int fontPx = qMax(8, qRound(inner.height() * 0.84) - 3);
        const QColor textColor(38, 30, 16);
        const QColor glowColor(255, 253, 228, 255);   // 浅黄色柔光(低饱和、亮于米底)

        // 距离区:基准横向 60~100,左对齐。武器=攻击距离 / 马=马术距离。
        const QRectF rngRect(60.0 * k + 2.0, inner.top(),
                             (100.0 - 60.0) * k, inner.height());
        if (isHorse) {
            int correct = 0;
            if (const Horse *h = qobject_cast<const Horse *>(equip->getRealCard()))
                correct = h->getCorrect(m_player);
            const QString dist = (correct > 0 ? QStringLiteral("+") : QString())
                                 + QString::number(correct);
            auto horseFont = _m_layout->m_equipPointFontBlack;   // 点数同款、黑色
            horseFont.m_spacing -= 4;                            // 字间距收紧
            horseFont.m_fontSize -= QSize(1, 1);                 // 字号较点数小一档
            painter.drawPixmap(rngRect.topLeft() - QPointF(0, 1),   // 上移 1px 视觉居中
                horseFont.paintTextToQPixmap(rngRect.size().toSize(),
                                             Qt::AlignVCenter | Qt::AlignLeft, dist));
        } else if (const Weapon *w = qobject_cast<const Weapon *>(equip->getRealCard())) {
            painter.setFont(equipRowFont(fontPx));
            drawGlowText(painter, rngRect, Qt::AlignVCenter | Qt::AlignLeft,
                         chineseNumeral(w->getRange(m_player)), textColor, glowColor);
        }
        // 防具 / 宝物:距离区留空(位置预留,名称仍与武器对齐)

        // 名称区:基准横向 100 起,到点数区左侧。
        const qreal nameL = 100.0 * k;
        const QRectF nameRect(nameL, inner.top(),
                              qMax<qreal>(8.0, pointArea.x() - 2.0 - nameL),
                              inner.height());
        const QString equipName = Sanguosha->translate(equip->objectName());
        painter.setFont(equipNameFontFit(fontPx, equipName, nameRect.width()));
        drawGlowText(painter, nameRect, Qt::AlignVCenter | Qt::AlignLeft,
                     equipName, textColor, glowColor);

        // 花色:沿用皮肤位置,略微内缩。
        suitArea.translate(-2, -1);
        QRectF suitRect(suitArea);
        suitRect.adjust(suitRect.width() * 0.005, suitRect.height() * 0.005,
                        -suitRect.width() * 0.005, -suitRect.height() * 0.005);
        QPixmap suitPm = G_ROOM_SKIN.getCardSuitPixmap(realCard->getSuit());
        painter.drawPixmap(suitRect, suitPm, QRectF(suitPm.rect()));

        // 点数:改用 image/system/{black|red}/ 数字图片,等比缩放、竖直居中。
        QPixmap numPm = G_ROOM_SKIN.getCardNumberPixmap(equip->getNumber(),
                                                        realCard->isRed());
        if (!numPm.isNull() && numPm.width() > 1 && numPm.height() > 1) {
            const qreal nh = pointArea.height() * 0.891;
            const qreal nw = numPm.width() * nh / numPm.height();
            const QRectF nr(pointArea.x() - 6.0 + (isHorse ? 0.0 : -1.0),
                            pointArea.y() + (pointArea.height() - nh) / 2.0 + 3.0,
                            nw, nh);
            painter.drawPixmap(nr, numPm, QRectF(numPm.rect()));
        }
        return equipIcon;
    }

    // ===== 敌方头像:横条布局(米色底 + 图标 + 前缀位 + 名称) =====
    QRect suitArea  = isHorse ? _m_layout->m_horseSuitArea  : _m_layout->m_equipSuitArea;
    QRect pointArea = isHorse ? _m_layout->m_horsePointArea : _m_layout->m_equipPointArea;

    // 普通装备面板:皮肤 equipImageArea 决定行高与纵向位置。
    const QRectF equipPanel = QRectF(_m_layout->m_equipImageArea).adjusted(0, 2, -3, -2);
    // 马是半宽槽并排:横向填满整个槽(两马均分、无中缝、右侧对齐),
    // 纵向沿用普通装备的 top 与高度,使马与其他装备同高、不显突兀。
    const QRectF panelRect = isHorse
        ? QRectF(0, equipPanel.top(), slotSize.width(), equipPanel.height())
        : equipPanel;
    paintEquipRowBg(painter, panelRect);

    const qreal iconH = panelRect.height();   // 上下铺满装备条
    const qreal iconW = iconH * (275.0 / 211.0);
    QRectF iconBox(panelRect.left(), panelRect.top(), iconW, iconH);
    paintEquipCardArtIcon(painter, iconBox, equip->objectName(), s);

    const qreal gap = 3.0;
    const qreal prefixLeft = iconBox.right() + gap;
    const qreal prefixW = panelRect.height() * 1.3;
    const qreal nameLeft = prefixLeft + prefixW + 2.0;
    const qreal contentRight = suitArea.left() - 1.0;
    const QRectF prefixRect(prefixLeft, panelRect.top(), prefixW, panelRect.height());

    if (isHorse) {
        int correct = 0;
        if (const Horse *h = qobject_cast<const Horse *>(equip->getRealCard()))
            correct = h->getCorrect();
        const QString dist = (correct > 0 ? QStringLiteral("+") : QString())
                             + QString::number(correct);
        auto horseFont = _m_layout->m_equipPointFontBlack;
        horseFont.m_fontSize -= QSize(3, 3);
        horseFont.m_spacing -= 4;
        if (correct < 0)
            horseFont.m_spacing += 2;          // -1 字间距略增
        painter.drawPixmap(prefixRect.topLeft() - QPointF(0, 1),
            horseFont.paintTextToQPixmap(prefixRect.size().toSize(),
                                         Qt::AlignVCenter | Qt::AlignLeft, dist));
    } else if (const Weapon *w = qobject_cast<const Weapon *>(equip->getRealCard())) {
        painter.setPen(QColor(38, 30, 16));
        painter.setFont(equipRowFont(qRound(panelRect.height() * 0.84)));
        painter.drawText(prefixRect, Qt::AlignVCenter | Qt::AlignHCenter,
                         chineseNumeral(w->getRange()));
    }

    // 名称:敌方头像上的马是半宽位,只显示 +1/-1,不显示名。
    if (!isHorse) {
        QRectF nameRect(nameLeft, panelRect.top(),
                        qMax<qreal>(8.0, contentRight - nameLeft), panelRect.height());
        painter.setPen(QColor(38, 30, 16));
        painter.setFont(equipRowFont(qRound(panelRect.height() * 0.84)));
        painter.drawText(nameRect, Qt::AlignVCenter | Qt::AlignLeft,
                         Sanguosha->translate(equip->objectName()));
    }

    // 花色:略微缩小。
    QRectF suitRect(suitArea);
    suitRect.adjust(suitRect.width() * 0.05, suitRect.height() * 0.05,
                    -suitRect.width() * 0.05, -suitRect.height() * 0.05);
    QPixmap suitPm = G_ROOM_SKIN.getCardSuitPixmap(realCard->getSuit());
    painter.drawPixmap(suitRect, suitPm, QRectF(suitPm.rect()));

    // 点数:与己方一致,改用 image/system/{black|red}/ 数字图片。
    pointArea.translate(2, 0);
    QPixmap numPm = G_ROOM_SKIN.getCardNumberPixmap(equip->getNumber(), realCard->isRed());
    if (!numPm.isNull() && numPm.width() > 1 && numPm.height() > 1) {
        const qreal nh = pointArea.height() * 0.9504;
        const qreal nw = numPm.width() * nh / numPm.height();
        const QRectF nr(pointArea.x() - 2.0 + (isHorse ? 0.0 : -1.0),
                        pointArea.y() + (pointArea.height() - nh) / 2.0
                            + (isHorse ? 3.0 : 2.0),
                        nw, nh);
        painter.drawPixmap(nr, numPm, QRectF(numPm.rect()));
    }

    return equipIcon;
}

void PlayerCardContainer::setFloatingArea(QRect rect)
{
    _m_floatingAreaRect = rect;
    QPixmap dummy(rect.size());
    dummy.fill(Qt::transparent);
    _m_floatingArea->setPixmap(dummy);
    _m_floatingArea->setPos(rect.topLeft());
    if (_getMarkParent() == _m_floatingArea) updateMarks();
    if (_getPhaseParent() == _m_floatingArea) updatePhase();
    if (_getProgressBarParent() == _m_floatingArea) _updateProgressBar();
}

void PlayerCardContainer::addEquips(QList<CardItem *> &equips)
{
    foreach (CardItem *equip, equips) {
        const Card *card = equip->getCard();
        //Q_ASSERT(_m_equipCards[index] == nullptr);
        int index = qobject_cast<const EquipCard *>(card->getRealCard())->location();
        connect(equip, SIGNAL(mark_changed()), this, SLOT(_onEquipSelectChanged()));
		if(_m_equipCards[index]){
			for (int i = 0; i < S_EQUIP_AREA_LENGTH; i++) {
				if(m_player->hasEquipArea(i)) continue;
				index = i;
				break;
			}
		}
        equip->setHomePos(_m_layout->m_equipAreas[index].center());
        equip->setHomeOpacity(0.0);
        _m_equipCards[index] = equip;
        //_m_equipRegions[index]->setToolTip(card->getDescription());
		
        _m_equipRegions[index]->setPixmap(_getEquipPixmap(card, index));
		
        _mutexEquipAnim.lock();
        _m_equipRegions[index]->setPos(_m_layout->m_equipAreas[index].topLeft()+QPoint(_m_layout->m_equipAreas[index].width()/2,0));
        _m_equipRegions[index]->setOpacity(0);
        _m_equipRegions[index]->show();
        _m_equipAnim[index]->stop();
        _m_equipAnim[index]->clear();
		
        QPropertyAnimation *anim = new QPropertyAnimation(_m_equipRegions[index], "pos");
        anim->setEndValue(_equipSlotPos(index));
        anim->setDuration(200);
        _m_equipAnim[index]->addAnimation(anim);
        connect(anim, SIGNAL(finished()), anim, SLOT(deleteLater()));

        anim = new QPropertyAnimation(_m_equipRegions[index], "opacity");
        anim->setEndValue(255);
        anim->setDuration(200);
        _m_equipAnim[index]->addAnimation(anim);
        connect(anim, SIGNAL(finished()), anim, SLOT(deleteLater()));
		
        _m_equipAnim[index]->start();
        _mutexEquipAnim.unlock();/*
		
        const Skill *skill = Sanguosha->getSkill(card->objectName());
        if (skill) emit add_equip_skill(skill, true);*/
    }
    _updateEquips();
}

QList<CardItem *> PlayerCardContainer::removeEquips(const QList<int> &cardIds)
{
    QList<CardItem *> result;/*
    foreach (int card_id, cardIds) {
		CardItem *equip = nullptr;
		int index = -1;
		for (int i = 0; i < S_EQUIP_AREA_LENGTH; i++) {
			if(_m_equipCards[i]&&_m_equipCards[i]->getId()==card_id){
				equip = _m_equipCards[i];
				index = i;
				break;
			}
		}
		if(index < 0) continue;
        equip->setHomeOpacity(0.0);
        equip->setPos(_m_layout->m_equipAreas[index].center());
        result.append(equip);
        _m_equipCards[index] = nullptr;
        _mutexEquipAnim.lock();
        _m_equipAnim[index]->stop();
        _m_equipAnim[index]->clear();
        QPropertyAnimation *anim = new QPropertyAnimation(_m_equipRegions[index], "pos");
        anim->setEndValue(_m_layout->m_equipAreas[index].topLeft()+QPoint(_m_layout->m_equipAreas[index].width()/2,0));
        anim->setDuration(200);
        _m_equipAnim[index]->addAnimation(anim);
        connect(anim, SIGNAL(finished()), anim, SLOT(deleteLater()));
        anim = new QPropertyAnimation(_m_equipRegions[index], "opacity");
        anim->setEndValue(0);
        anim->setDuration(200);
        _m_equipAnim[index]->addAnimation(anim);
        connect(anim, SIGNAL(finished()), anim, SLOT(deleteLater()));
        _m_equipAnim[index]->start();
        _mutexEquipAnim.unlock();
        const Skill *skill = Sanguosha->getSkill(equip->objectName());
        if (skill != nullptr) emit remove_equip_skill(skill->objectName());
    }*/
	for (int index = 0; index < S_EQUIP_AREA_LENGTH; index++) {
		if(_m_equipCards[index]&&cardIds.contains(_m_equipCards[index]->getId())){
			_m_equipCards[index]->setPos(_m_layout->m_equipAreas[index].center());
			_m_equipCards[index]->setHomeOpacity(0.0);
			result.append(_m_equipCards[index]);
			_mutexEquipAnim.lock();
			_m_equipAnim[index]->stop();
			_m_equipAnim[index]->clear();
			
			QPropertyAnimation *anim = new QPropertyAnimation(_m_equipRegions[index], "pos");
			if(m_player->hasEquipArea(index))
				anim->setEndValue(_m_layout->m_equipAreas[index].topLeft()+QPoint(_m_layout->m_equipAreas[index].width()/2,0));
			anim->setDuration(200);
			_m_equipAnim[index]->addAnimation(anim);
			connect(anim, SIGNAL(finished()), anim, SLOT(deleteLater()));
			
			anim = new QPropertyAnimation(_m_equipRegions[index], "opacity");
			if(m_player->hasEquipArea(index))
				anim->setEndValue(0);
			anim->setDuration(200);
			_m_equipAnim[index]->addAnimation(anim);
			connect(anim, SIGNAL(finished()), anim, SLOT(deleteLater()));
			
			_m_equipAnim[index]->start();
			_mutexEquipAnim.unlock();/*
			
			if (Sanguosha->getSkill(result.last()->objectName()))
				emit remove_equip_skill(result.last()->objectName());*/
			_m_equipCards[index] = nullptr;
		}
	}
    _updateEquips();
    return result;
}

void PlayerCardContainer::startHuaShen(QString generalName, QString skillName)
{
    if(!m_player) return;

    _m_huashenSkillName = skillName;
    _m_huashenGeneralName = generalName;

    bool second_zuoci = m_player->getGeneral2Name().contains("zuoci");
    int avatarSize = second_zuoci ? _m_layout->m_smallAvatarSize : (m_player->getGeneral2() ? _m_layout->m_primaryAvatarSize : _m_layout->m_avatarSize);
    QPixmap pixmap = G_ROOM_SKIN.getGeneralPixmap(generalName, (QSanRoomSkin::GeneralIconSize)avatarSize);

    QRect animRect = second_zuoci ? _m_layout->m_smallAvatarArea : _m_layout->m_avatarArea;
    // pixmap 可能是 @2x 素材(dpr=2):按逻辑尺寸缩放,scaledKeepingDpr 会保留 dpr。
    if (pixmap.size() != animRect.size() * pixmap.devicePixelRatio())
        pixmap = scaledKeepingDpr(pixmap, animRect.size());
    if (second_zuoci)
        pixmap = paintByMask(pixmap);

    stopHuaShen();
    _m_huashenAnimation = G_ROOM_SKIN.createHuaShenAnimation(pixmap, animRect.topLeft(), _getAvatarParent(), _m_huashenItem);
    _m_huashenAnimation->start();

    _paintPixmap(_m_extraSkillBg, _m_layout->m_extraSkillArea, QSanRoomSkin::S_SKIN_KEY_EXTRA_SKILL_BG, _getAvatarParent());
    _m_layout->m_extraSkillFont.paintText(_m_extraSkillText, _m_layout->m_extraSkillTextArea, Qt::AlignCenter, Sanguosha->translate(skillName).left(2));
    if (!skillName.isEmpty()) {
        _m_extraSkillBg->show();
        _m_extraSkillText->show();
        _m_extraSkillBg->setToolTip(Sanguosha->getSkill(skillName)->getDescription(m_player));
    }
    _adjustComponentZValues();
}

void PlayerCardContainer::stopHuaShen()
{
    if (_m_huashenAnimation != nullptr) {
        _m_huashenAnimation->stop();
        _m_huashenAnimation->deleteLater();
        delete _m_huashenItem;
        _m_huashenItem = nullptr;
        _m_huashenAnimation = nullptr;
        _clearPixmap(_m_extraSkillBg);
        _clearPixmap(_m_extraSkillText);
    }
}

void PlayerCardContainer::onAvatarHoverEnter()
{
    if(!m_player) return;
	updateAvatarTooltip();

    if (_m_screenNameItem&&Self==m_player)
		_m_screenNameItem->setVisible(true);

	QString general = m_player->getGeneralName();
	GraphicsPixmapHoverItem *avatarItem = _m_avatarIcon;
	QSanButton *heroSKinBtn = m_changePrimaryHeroSKinBtn;

	if (sender() == _m_avatarIcon) {
		m_changeSecondaryHeroSkinBtn->hide();
	}else{
		avatarItem = _m_smallAvatarIcon;
		general = m_player->getGeneral2Name();
		heroSKinBtn = m_changeSecondaryHeroSkinBtn;

		m_changePrimaryHeroSKinBtn->hide();
	}

	if (general!=""&&avatarItem->isSkinChangingFinished()) {
		if(Config.value("HeroSkin/"+general, 0).toInt()>0)
			heroSKinBtn->show();
		else{
			Config.beginGroup("HeroSkin");
			Config.setValue(general, 1);
			Config.endGroup();
			QPixmap pixmap = G_ROOM_SKIN.getCardMainPixmap(general);
			Config.beginGroup("HeroSkin");
			Config.remove(general);
			Config.endGroup();
			if(pixmap.width()>1 || pixmap.height()>1)
				heroSKinBtn->show();
		}
    }
}

void PlayerCardContainer::onAvatarHoverLeave()
{
	if (_m_screenNameItem&&Self==m_player)
		_m_screenNameItem->setVisible(false);
	QSanButton *heroSKinBtn = m_changePrimaryHeroSKinBtn;
	if (sender() == _m_smallAvatarIcon) heroSKinBtn = m_changeSecondaryHeroSkinBtn;
	if (heroSKinBtn->isMouseInside()) return;
	heroSKinBtn->hide();
	doAvatarHoverLeave();
}

void PlayerCardContainer::updateAvatarTooltip()
{
    if (m_player) {
        QString description = m_player->getSkillDescription();
        _m_avatarArea->setToolTip(description);
        if (m_player->getGeneral2()||m_player->property("avatarIcon2").toString()!="")
            _m_smallAvatarArea->setToolTip(description);
    }
}

PlayerCardContainer::PlayerCardContainer()
{
    _m_layout = nullptr;
    _m_avatarArea = _m_smallAvatarArea = nullptr;
    _m_avatarNameItem = _m_smallAvatarNameItem = nullptr;
    _m_avatarIcon = nullptr;
    _m_smallAvatarIcon = nullptr;
	_m_circleItem = nullptr;
    _m_screenNameItem = nullptr;
    _m_chainIcon = _m_faceTurnedIcon = nullptr;
    _m_handCardBg = _m_handCardNumText = nullptr;
    _m_kingdomColorMaskIcon = _m_deathIcon = nullptr;
    _m_actionIcon = nullptr;
    _m_kingdomIcon = nullptr;
    _m_saveMeIcon = nullptr;
    _m_phaseIcon = nullptr;
    _m_markItem = nullptr;
    _m_roleComboBox = nullptr;
    m_player = nullptr;
    _m_selectedFrame = nullptr;

    for (int i = 0; i < S_EQUIP_AREA_LENGTH; i++) {
        _m_equipCards[i] = nullptr;
        _m_equipRegions[i] = nullptr;
        _m_equipAnim[i] = nullptr;
    }
    _m_huashenItem = nullptr;
    _m_huashenAnimation = nullptr;
    _m_extraSkillBg = nullptr;
    _m_extraSkillText = nullptr;

    _m_floatingArea = nullptr;
    _m_votesGot = 0;
    _m_maxVotes = 1;
    _m_votesItem = nullptr;
    _m_distanceItem = nullptr;
    _m_groupMain = new QGraphicsPixmapItem(this);
    _m_groupMain->setFlag(ItemHasNoContents);
    _m_groupMain->setPos(0, 0);
    _m_groupDeath = new QGraphicsPixmapItem(this);
    _m_groupDeath->setFlag(ItemHasNoContents);
    _m_groupDeath->setPos(0, 0);
    _allZAdjusted = false;
    m_changePrimaryHeroSKinBtn = nullptr;
    m_changeSecondaryHeroSkinBtn = nullptr;
    m_primaryHeroSkinContainer = nullptr;
    m_secondaryHeroSkinContainer = nullptr;
    _m_mouseOverHandcard = false;
    setAcceptHoverEvents(true);
}

void PlayerCardContainer::hideAvatars()
{
    if (_m_avatarIcon) _m_avatarIcon->hide();
    if (_m_smallAvatarIcon) _m_smallAvatarIcon->hide();
}

void PlayerCardContainer::_layUnder(QGraphicsItem *item)
{
    //_lastZ--;
    //Q_ASSERT((unsigned long)item != 0xcdcdcdcd);
    if (item) item->setZValue(--_lastZ);
    else _allZAdjusted = false;
}

bool PlayerCardContainer::_startLaying()
{
    if (_allZAdjusted) return false;
    _allZAdjusted = true;
    _lastZ = -1;
    return true;
}

void PlayerCardContainer::_layBetween(QGraphicsItem *middle, QGraphicsItem *item1, QGraphicsItem *item2)
{
    if (middle && item1 && item2)
        middle->setZValue((item1->zValue() + item2->zValue()) / 2.0);
    else
        _allZAdjusted = false;
}

void PlayerCardContainer::_adjustComponentZValues(bool killed)
{
    // all components use negative zvalues to ensure that no other generated
    // cards can be under us.

    // layout
    //if (!_startLaying()) return;
    if (_allZAdjusted) return;
    _allZAdjusted = true;
    _lastZ = -1;

    _layUnder(_m_floatingArea);
    _layUnder(_m_distanceItem);
    _layUnder(_m_votesItem);
    if (!killed) {
        foreach(QGraphicsItem *pile, _m_privatePiles.values())
            _layUnder(pile);
    }
    foreach(QGraphicsItem *judge, _m_judgeIcons)
        _layUnder(judge);
    _layUnder(_m_markItem);
    _layUnder(_m_progressBarItem);
    _layUnder(_m_roleComboBox);
    _layUnder(_m_chainIcon);
    _layUnder(_m_hpBox);
    //_layUnder(_m_handCardNumText);
    _layUnder(_m_handCardBg);
    _layUnder(_m_actionIcon);
    _layUnder(_m_saveMeIcon);
    _layUnder(_m_phaseIcon);
    _layUnder(_m_smallAvatarNameItem);
    _layUnder(_m_avatarNameItem);
    _layUnder(_m_kingdomIcon);
    _layUnder(_m_kingdomColorMaskIcon);
    _layUnder(_m_screenNameItem);
    for (int i = S_EQUIP_AREA_LENGTH; i > 0; i--)
        _layUnder(_m_equipRegions[i]);
    _layUnder(_m_selectedFrame);
    _layUnder(_m_extraSkillText);
    _layUnder(_m_extraSkillBg);
    _layUnder(_m_faceTurnedIcon);
    _layUnder(_m_smallAvatarArea);
    _layUnder(_m_avatarArea);
    _layUnder(_m_circleItem);
    bool second_zuoci = m_player && m_player->getGeneral2Name().contains("zuoci");
    if (!second_zuoci)
        _layUnder(_m_smallAvatarIcon);
    if (!killed)
        _layUnder(_m_huashenItem);
    if (second_zuoci)
        _layUnder(_m_smallAvatarIcon);
    _layUnder(_m_avatarIcon);
}

void PlayerCardContainer::updateRole(const QString &role)
{
    _m_roleComboBox->fix(role);
}

void PlayerCardContainer::_updateProgressBar()
{
    QGraphicsItem *parent = _getProgressBarParent();
    if (parent == nullptr) return;
    _m_progressBar->setOrientation(_m_layout->m_isProgressBarHorizontal ? Qt::Horizontal : Qt::Vertical);
    QRectF newRect = _m_layout->m_progressBarArea.getTranslatedRect(parent->boundingRect().toRect());
    _m_progressBar->setFixedHeight(newRect.height());
    _m_progressBar->setFixedWidth(newRect.width());
    _m_progressBarItem->setParentItem(parent);
    _m_progressBarItem->setPos(newRect.left(), newRect.top());
}

void PlayerCardContainer::_createControls()
{
    _m_floatingArea = new QGraphicsPixmapItem(_m_groupMain);

    _m_screenNameItem = new QGraphicsPixmapItem(_getAvatarParent());

    _m_avatarArea = new QGraphicsRectItem(_m_layout->m_avatarArea, _getAvatarParent());
    _m_avatarArea->setPen(Qt::NoPen);
    _m_avatarNameItem = new QGraphicsPixmapItem(_getAvatarParent());

    _m_smallAvatarArea = new QGraphicsRectItem(_m_layout->m_smallAvatarArea, _getAvatarParent());
    _m_smallAvatarArea->setPen(Qt::NoPen);
    _m_smallAvatarNameItem = new QGraphicsPixmapItem(_getAvatarParent());

    _m_extraSkillText = new QGraphicsPixmapItem(_getAvatarParent());
    _m_extraSkillText->hide();

    _m_handCardNumText = new QGraphicsPixmapItem(_getHandCardNumParent());
    _m_handCardNumText->setZValue(22);

    _m_hpBox = new MagatamasBoxItem(_getAvatarParent());

    // Now set up progress bar
    _m_progressBar = new QSanCommandProgressBar;
    _m_progressBar->setAutoHide(true);
    _m_progressBar->hide();
    _m_progressBarItem = new QGraphicsProxyWidget(_getProgressBarParent());
    _m_progressBarItem->setWidget(_m_progressBar);
    _updateProgressBar();

    for (int i = 0; i < S_EQUIP_AREA_LENGTH; i++) {
        _m_equipRegions[i] = new EquipPixmapItem(_getEquipParent());
        _m_equipRegions[i]->setPos(_m_layout->m_equipAreas[i].topLeft());
        _m_equipRegions[i]->hide();
        _m_equipAnim[i] = new QParallelAnimationGroup(this);
    }

    _m_markItem = new QGraphicsTextItem(_getMarkParent());
    _m_markItem->setDefaultTextColor(Qt::white);

    m_changePrimaryHeroSKinBtn = new QSanButton("player_container", "change-heroskin", _getAvatarParent());
    m_changePrimaryHeroSKinBtn->hide();
    connect(m_changePrimaryHeroSKinBtn, SIGNAL(clicked()), this, SLOT(showHeroSkinList()));
    connect(m_changePrimaryHeroSKinBtn, SIGNAL(clicked()), this, SLOT(heroSkinBtnMouseOutsideClicked()));

    m_changeSecondaryHeroSkinBtn = new QSanButton("player_container", "change-heroskin", _getAvatarParent());
    m_changeSecondaryHeroSkinBtn->hide();
    connect(m_changeSecondaryHeroSkinBtn, SIGNAL(clicked()), this, SLOT(showHeroSkinList()));
    connect(m_changeSecondaryHeroSkinBtn, SIGNAL(clicked()), this, SLOT(heroSkinBtnMouseOutsideClicked()));

    _createRoleComboBox();
    repaintAll();

    connect(_m_avatarIcon, SIGNAL(hover_enter()), this, SLOT(onAvatarHoverEnter()));
    connect(_m_avatarIcon, SIGNAL(hover_leave()), this, SLOT(onAvatarHoverLeave()));
    connect(_m_smallAvatarIcon, SIGNAL(hover_enter()), this, SLOT(onAvatarHoverEnter()));
    connect(_m_smallAvatarIcon, SIGNAL(hover_leave()), this, SLOT(onAvatarHoverLeave()));
}

void PlayerCardContainer::showHeroSkinList()
{
    if (m_player) {
        if (sender() == m_changePrimaryHeroSKinBtn) {
            showHeroSkinListHelper(m_player->getGeneral(), _m_avatarIcon, m_primaryHeroSkinContainer);
        }else {
            showHeroSkinListHelper(m_player->getGeneral2(), _m_smallAvatarIcon, m_secondaryHeroSkinContainer);
        }
    }
}

void PlayerCardContainer::showHeroSkinListHelper(const General *general,
    GraphicsPixmapHoverItem *avatarIcon,
    HeroSkinContainer *&heroSkinContainer)
{
    if (!general) return;
    QString generalName = general->objectName();
    if (!heroSkinContainer) {
        heroSkinContainer = RoomSceneInstance->findHeroSkinContainer(generalName);
    }

    if (!heroSkinContainer) {
        heroSkinContainer = new HeroSkinContainer(generalName, general->getKingdom());

        connect(heroSkinContainer, &HeroSkinContainer::skin_changed,
            avatarIcon, &GraphicsPixmapHoverItem::startChangeHeroSkinAnimation);

        RoomSceneInstance->addHeroSkinContainer(m_player, heroSkinContainer);
        RoomSceneInstance->addItem(heroSkinContainer);

        heroSkinContainer->setPos(getHeroSkinContainerPosition());

        RoomSceneInstance->bringToFront(heroSkinContainer);
    }

    if (!heroSkinContainer->isVisible()) {
        heroSkinContainer->show();
    }

    heroSkinContainer->bringToTopMost();
}

void PlayerCardContainer::heroSkinBtnMouseOutsideClicked()
{
	QSanButton *heroSKinBtn = m_changeSecondaryHeroSkinBtn;
	if (sender() == m_changePrimaryHeroSKinBtn)
		heroSKinBtn = m_changePrimaryHeroSKinBtn;

	QGraphicsItem *parent = heroSKinBtn->parentItem();
	if (parent && !parent->isUnderMouse()) {
		heroSKinBtn->hide();
    }
}

void PlayerCardContainer::_updateDeathIcon()
{
    if (!m_player || m_player->isAlive()) return;
    QRect deathArea = _m_layout->m_deathIconRegion.getTranslatedRect(_getDeathIconParent()->boundingRect().toRect());
    _paintPixmap(_m_deathIcon, deathArea, QPixmap(m_player->getDeathPixmapPath()), _getDeathIconParent());
    _m_deathIcon->setZValue(11);
}

void PlayerCardContainer::killPlayer()
{
    _m_roleComboBox->fix(m_player->getRole());
	_m_roleComboBox->setEnabled(m_player->property("RestPlayer").toBool());
    _updateDeathIcon();
    //_m_saveMeIcon->hide();
    if (_m_votesItem) _m_votesItem->hide();
    if (_m_distanceItem) _m_distanceItem->hide();
    QGraphicsColorizeEffect *effect = new QGraphicsColorizeEffect();
    effect->setColor(_m_layout->m_deathEffectColor);
    effect->setStrength(1.0);
    _m_groupMain->setGraphicsEffect(effect);
    refresh(true);
    if (ServerInfo.GameMode == "04_1v3" && !m_player->isLord()) {
        _m_deathIcon->hide();
        _m_votesGot = 6;
        updateVotes(false, true);
    } else
        _m_deathIcon->show();
}

void PlayerCardContainer::revivePlayer()
{
    _m_votesGot = 0;
    _m_groupMain->setGraphicsEffect(nullptr);
	_m_roleComboBox->setEnabled(true);
    Q_ASSERT(_m_deathIcon);
    _m_deathIcon->hide();
    refresh();
}

void PlayerCardContainer::mousePressEvent(QGraphicsSceneMouseEvent *)
{
}

void PlayerCardContainer::hoverMoveEvent(QGraphicsSceneHoverEvent *event)
{
    // 手牌上限只读服务端推送来的缓存值 handMax —— 客户端绝不能调 getMaxCards()。
    // getMaxCards() 会执行扩展武将的「手牌上限」Lua 技能,而 Lua 状态机由服务端
    // RoomThread 独占;UI 线程一旦也去跑 Lua,两个线程并发踩同一个 lua_State,
    // 虚拟机必崩(crash-20260519 即此因)。handMax 由 RoomThread 算好后下发,
    // 这里读到的是纯整数,无 Lua、无线程问题。
    bool over = m_player != nullptr && _m_handCardBg != nullptr && _m_handCardBg->isVisible()
        && _m_handCardBg->boundingRect().contains(_m_handCardBg->mapFromScene(event->scenePos()));
    if (over && !_m_mouseOverHandcard) {
        const int handMax = m_player->property("handMax").toInt();
        QString tip = tr("Handcards: %1 / Max: %2")
            .arg(m_player->getHandcardNum())
            .arg(handMax > 0 ? QString::number(handMax) : QStringLiteral("—"));
        QToolTip::showText(event->screenPos(), tip);
    } else if (!over && _m_mouseOverHandcard) {
        QToolTip::hideText();
    }
    _m_mouseOverHandcard = over;
    GenericCardContainer::hoverMoveEvent(event);
}

void PlayerCardContainer::hoverLeaveEvent(QGraphicsSceneHoverEvent *event)
{
    if (_m_mouseOverHandcard) {
        QToolTip::hideText();
        _m_mouseOverHandcard = false;
    }
    GenericCardContainer::hoverLeaveEvent(event);
}

void PlayerCardContainer::updateVotes(bool need_select, bool display_1)
{
    if ((need_select && !isSelected()) || _m_votesGot < 1 || (!display_1 && _m_votesGot == 1))
        _clearPixmap(_m_votesItem);
    else {
        _paintPixmap(_m_votesItem, _m_layout->m_votesIconRegion,
            _getPixmap(QSanRoomSkin::S_SKIN_KEY_VOTES_NUMBER, QString::number(_m_votesGot)),
            _getAvatarParent());
        _m_votesItem->setZValue(1);
        _m_votesItem->show();
    }
}

void PlayerCardContainer::updateReformState()
{
    _m_votesGot--;
    updateVotes(false, true);
}

void PlayerCardContainer::showDistance()
{
    bool isNull = (_m_distanceItem == nullptr);
    _paintPixmap(_m_distanceItem, _m_layout->m_votesIconRegion,
        _getPixmap(QSanRoomSkin::S_SKIN_KEY_VOTES_NUMBER, QString::number(Self->distanceTo(m_player))),
        _getAvatarParent());
    _m_distanceItem->setZValue(2.1);
    if (Self->inMyAttackRange(m_player)) {
        _m_distanceItem->setGraphicsEffect(nullptr);
    } else {
        QGraphicsColorizeEffect *effect = new QGraphicsColorizeEffect();
        effect->setColor(_m_layout->m_deathEffectColor);
        effect->setStrength(1.0);
        _m_distanceItem->setGraphicsEffect(effect);
    }
    if (_m_distanceItem->isVisible() && !isNull)
        _m_distanceItem->hide();
    else
        _m_distanceItem->show();
}

void PlayerCardContainer::updateScreenName(const QString &screenName)
{
    if (_m_screenNameItem){
		_m_screenNameItem->setVisible(Self != m_player);
        _m_layout->m_screenNameFont.paintText(_m_screenNameItem, _m_layout->m_screenNameArea, Qt::AlignCenter, screenName);
	}
}

void PlayerCardContainer::mouseReleaseEvent(QGraphicsSceneMouseEvent *event)
{
    QGraphicsItem *item = getMouseClickReceiver();
    if (item != nullptr && item->isUnderMouse() && isEnabled() && (flags() & QGraphicsItem::ItemIsSelectable)) {
        if (event->button() == Qt::RightButton)
            setSelected(false);
        else if (event->button() == Qt::LeftButton) {
            _m_votesGot++;
            setSelected(_m_votesGot <= _m_maxVotes);
            if (_m_votesGot > 1) emit selected_changed();
        }
        updateVotes();
    }
}

void PlayerCardContainer::mouseDoubleClickEvent(QGraphicsSceneMouseEvent *)
{
    if (Config.EnableDoubleClick)
        RoomSceneInstance->doOkButton();
}

QVariant PlayerCardContainer::itemChange(GraphicsItemChange change, const QVariant &value)
{
    if (change == ItemSelectedHasChanged) {
        if (!value.toBool()) {
            _m_votesGot = 0;
            _clearPixmap(_m_selectedFrame);
            _m_selectedFrame->hide();
        } else {
            _paintPixmap(_m_selectedFrame, _m_layout->m_focusFrameArea,
                _getPixmap(QSanRoomSkin::S_SKIN_KEY_SELECTED_FRAME, true),
                _getFocusFrameParent());
            _m_selectedFrame->show();
        }
        updateVotes();
        emit selected_changed();
    } else if (change == ItemEnabledHasChanged) {
        _m_votesGot = 0;
        emit enable_changed();
    }

    return QGraphicsObject::itemChange(change, value);
}

void PlayerCardContainer::_onEquipSelectChanged()
{
}

bool PlayerCardContainer::canBeSelected()
{
    QGraphicsItem *item1 = getMouseClickReceiver();
    return item1 && isEnabled() && (flags() & QGraphicsItem::ItemIsSelectable);
}

