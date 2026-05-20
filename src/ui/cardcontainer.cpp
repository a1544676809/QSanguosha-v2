#include "cardcontainer.h"
#include "clientplayer.h"
#include "carditem.h"
#include "engine.h"
#include "client.h"
#include "qsan-frame.h"

#include <QPainter>

namespace {
    // 五谷丰登框外框尺寸:在原 card-container.png 560×346 基础上加高 24,
    // 给顶部主/副标题区让位。
    const QSize kCardContainerSize(560, 370);
}

CardContainer::CardContainer()
{
    setTransform(QTransform::fromTranslate(-kCardContainerSize.width() / 2,
                                           -kCardContainerSize.height() / 2), true);
    _m_boundingRect = QRectF(QPointF(0, 0), kCardContainerSize);
    setFlag(ItemIsFocusable);
    setFlag(ItemIsMovable);
    close_button = new CloseButton;
    close_button->setParentItem(this);
    close_button->setPos(517, 21);
    close_button->hide();
    connect(close_button, SIGNAL(clicked()), this, SLOT(clear()));
}

void CardContainer::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *)
{
    // 五谷丰登框:原 card-container.png 位图,4K 下糊;现矢量绘制,顶部带主/副标题。
    QSanFrame::paintFrame(painter, _m_boundingRect, m_mainTitle, m_subtitle);
}

QRectF CardContainer::boundingRect() const
{
    return _m_boundingRect;
}

void CardContainer::fillCards(const QList<int> &card_ids, const QList<int> &disabled_ids)
{
    if (card_ids.isEmpty() && items.isEmpty())
        return;
    QList<CardItem *> card_items;
	if(!items.isEmpty()){
		if(card_ids.isEmpty()){
			card_items = items;
			items.clear();
		}else{
			retained_stack.push(retained());
			items_stack.push(items);
			foreach(CardItem *item, items)
				item->hide();
			items.clear();
		}
	}

    close_button->hide();
    if (card_items.isEmpty())
        card_items = _createCards(card_ids);

    int card_width = G_COMMON_LAYOUT.m_cardNormalWidth;
    // 顶部 64px 留给主/副标题区,两排卡牌相应下移(原基线 40 / 184)。
    QPointF pos1(30 + card_width / 2, 64 + G_COMMON_LAYOUT.m_cardNormalHeight / 2);
    QPointF pos2(30 + card_width / 2, 208 + G_COMMON_LAYOUT.m_cardNormalHeight / 2);
    int skip = 102;
    qreal whole_width = skip * 4;
    items.append(card_items);
    int n = items.length();

    for (int i = 0; i < n; i++) {
        QPointF pos;
        if (n <= 10) {
            if (i < 5) {
                pos = pos1;
                pos.setX(pos.x() + i * skip);
            } else {
                pos = pos2;
                pos.setX(pos.x() + (i - 5) * skip);
            }
        } else {
            int half = (n + 1) / 2;
            qreal real_skip = whole_width / (half - 1);

            if (i < half) {
                pos = pos1;
                pos.setX(pos.x() + i * real_skip);
            } else {
                pos = pos2;
                pos.setX(pos.x() + (i - half) * real_skip);
            }
        }
        items[i]->setPos(pos);
        items[i]->setHomePos(pos);
        items[i]->setOpacity(1.0);
        items[i]->setHomeOpacity(1.0);
        items[i]->setFlag(QGraphicsItem::ItemIsFocusable);
        items[i]->setEnabled(!disabled_ids.contains(items[i]->getId()));
        items[i]->show();
    }
}

bool CardContainer::_addCardItems(QList<CardItem *> &, const CardsMoveStruct &)
{
    return true;
}

bool CardContainer::retained()
{
    return close_button != nullptr && close_button->isVisible();
}

void CardContainer::setMainTitle(const QString &title)
{
    m_mainTitle = title;
    update();
}

void CardContainer::setSubtitle(const QString &subtitle)
{
    m_subtitle = subtitle;
    update();
}

void CardContainer::clear()
{
    foreach (CardItem *item, items) {
        item->hide();
		delete item;
    }
    items.clear();
    m_mainTitle.clear();
    m_subtitle.clear();
    if (items_stack.isEmpty()) {
        close_button->hide();
        hide();
    } else {
        items = items_stack.pop();
        bool retained = retained_stack.pop();
        fillCards();
        if (retained)
            close_button->show();
    }
}

void CardContainer::freezeCards(bool is_frozen)
{
    foreach(CardItem *item, items)
        item->setFrozen(is_frozen);
}

QList<CardItem *> CardContainer::removeCardItems(const QList<int> &card_ids, Player::Place)
{
    QList<CardItem *> result;/*
    foreach (int card_id, card_ids) {
        CardItem *to_take = nullptr;
        foreach (CardItem *item, items) {
            if (item->getId() == card_id) {
                to_take = item;
                break;
            }
        }
        if (to_take == nullptr) continue;

        to_take->setEnabled(false);

        CardItem *copy = new CardItem(to_take->getCard());
        copy->setPos(mapToScene(to_take->pos()));
        copy->setEnabled(false);
        result.append(copy);

        if (m_currentPlayer)
            to_take->setFootnote(m_currentPlayer->getLogName());
            //to_take->showAvatar(m_currentPlayer->getGeneralName());
    }*/
	foreach (CardItem *item, items) {
        if (card_ids.contains(item->getId())){
			item->setEnabled(false);
			CardItem *copy = new CardItem(item->getCard());
			copy->setPos(mapToScene(item->pos()));
			copy->setEnabled(false);
			result.append(copy);
			if (m_currentPlayer){
				item->showAvatar(m_currentPlayer->getGeneralName());
				item->setFootnote(m_currentPlayer->getLogName());
			}
		}
    }
    return result;
}

int CardContainer::getFirstEnabled() const
{
    foreach (CardItem *card, items) {
        if (card->isEnabled())
            return card->getId();
    }
    return -1;
}

void CardContainer::startChoose()
{
    close_button->hide();
    foreach (CardItem *item, items) {
        connect(item, SIGNAL(leave_hover()), this, SLOT(grabItem()));
        connect(item, SIGNAL(double_clicked()), this, SLOT(chooseItem()));
    }
}

void CardContainer::startGongxin(const QList<int> &enabled_ids)
{
    if (enabled_ids.isEmpty()) return;
    foreach (CardItem *item, items) {
        if (enabled_ids.contains(item->getId()))
            connect(item, SIGNAL(double_clicked()), this, SLOT(gongxinItem()));
        else
            item->setEnabled(false);
    }
}

void CardContainer::addCloseButton()
{
    close_button->show();
}

void CardContainer::grabItem()
{
    CardItem *card_item = qobject_cast<CardItem *>(sender());
    if (card_item && !collidesWithItem(card_item)) {
        card_item->disconnect(this);
        emit item_chosen(card_item->getId());
    }
}

void CardContainer::chooseItem()
{
    CardItem *card_item = qobject_cast<CardItem *>(sender());
    if (card_item) {
        card_item->disconnect(this);
        emit item_chosen(card_item->getId());
    }
}

void CardContainer::gongxinItem()
{
    CardItem *card_item = qobject_cast<CardItem *>(sender());
    if (card_item) {
        emit item_gongxined(card_item->getId());
        clear();
    }
}

CloseButton::CloseButton()
    : QSanSelectableItem(false)
{
    _m_width = 28;
    _m_height = 28;
    setFlag(ItemIsFocusable);
    setAcceptedMouseButtons(Qt::LeftButton);
}

// 深色圆底 + 暖米黄描边 + 米黄叉,与 QSanFrame 框风格统一,矢量绘制 4K 下不糊。
void CloseButton::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *)
{
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    const QRectF r(0.0, 0.0, _m_width, _m_height);
    painter->setPen(QPen(QColor(166, 150, 122, 230), 1.4));
    painter->setBrush(QColor(8, 9, 4, 220));
    painter->drawEllipse(r.adjusted(1.5, 1.5, -1.5, -1.5));
    const qreal m = 9.0;
    painter->setPen(QPen(QColor(232, 210, 150), 2.2, Qt::SolidLine, Qt::RoundCap));
    painter->drawLine(QPointF(m, m), QPointF(_m_width - m, _m_height - m));
    painter->drawLine(QPointF(_m_width - m, m), QPointF(m, _m_height - m));
    painter->restore();
}

void CloseButton::mousePressEvent(QGraphicsSceneMouseEvent *event)
{
    event->accept();
}

void CloseButton::mouseReleaseEvent(QGraphicsSceneMouseEvent *)
{
    emit clicked();
}

void CardContainer::view(const ClientPlayer *player)
{
    QList<int> card_ids;
    foreach(const Card *card, player->getKnownCards())
        card_ids << card->getEffectiveId();

    fillCards(card_ids);
}

namespace {
    // 观星框布局(框本地坐标):卡槽 0 左上角 + 两排基线,由 QSanFrame 规格推导。
    const int gx_title_h  = 52;   // 双标题区高度(主标题「X 发动观星」+ 副标题)
    const int gx_start_x  = QSanFrame::kBorder + QSanFrame::kPad;
    const int gx_start_y1 = QSanFrame::kBorder + gx_title_h + QSanFrame::kPad;
    const int gx_start_y2 = gx_start_y1 + 130 + 16;
    const int gx_middle_y = gx_start_y1 + 130 + 8;
}

GuanxingBox::GuanxingBox()
    : QSanSelectableItem(true), type(0), m_count(0)
{
    setFlag(ItemIsFocusable);
    setFlag(ItemIsMovable);
}

int GuanxingBox::boxWidth() const
{
    const int cols = qMax(1, m_count);
    return QSanFrame::kBorder * 2 + QSanFrame::kPad * 2 + (cols - 1) * skip + kCardW;
}

int GuanxingBox::boxHeight() const
{
    return QSanFrame::kBorder * 2 + gx_title_h + QSanFrame::kPad * 2
           + kCardH * 2 + kRowGap;
}

void GuanxingBox::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *)
{
    if (m_count <= 0)
        return;
    QSanFrame::paintFrame(painter, QRectF(0, 0, _m_width, _m_height),
                          m_mainTitle, tr("Please arrange cards"));
    for (int i = 0; i < m_count; i++) {
        QSanFrame::paintSlot(painter, QRectF(gx_start_x + i * skip, gx_start_y1, kCardW, kCardH),
                             tr("Top"));
        QSanFrame::paintSlot(painter, QRectF(gx_start_x + i * skip, gx_start_y2, kCardW, kCardH),
                             tr("Bottom"));
    }
}

void GuanxingBox::doGuanxing(const QList<int> &card_ids, int type, const QString &reason)
{
    if (card_ids.isEmpty()) {
        clear();
        return;
    }
    this->type = type;
    // 主标题「X 发动观星」:观星框总是当前玩家自己排自己的牌,发动者即 Self。
    QString who = Self ? Sanguosha->translate(Self->getGeneralName()) : QString();
    m_mainTitle = tr("%1 invokes %2").arg(who).arg(Sanguosha->translate(reason));
    up_items.clear();
    down_items.clear();

    // 按牌数定框尺寸,重设「以中心为原点」的变换。
    m_count = card_ids.length();
    _m_width = boxWidth();
    _m_height = boxHeight();
    prepareGeometryChange();
    resetTransform();
    setTransform(QTransform::fromTranslate(-_m_width / 2.0, -_m_height / 2.0));

    foreach (int card_id, card_ids) {
        const Card *c = Sanguosha->getCard(card_id);
        CardItem *card_item = new CardItem(c);
        card_item->setAutoBack(false);
        card_item->setFlag(QGraphicsItem::ItemIsFocusable);
        QStringList footnotes;
        foreach (const QString &tip, c->getTips()) {
            footnotes << Sanguosha->translate(tip);
            if (Sanguosha->getGeneral(tip))
                card_item->showAvatar(tip);
        }
        card_item->setFootnote(footnotes.join(","));

        connect(card_item, SIGNAL(released()), this, SLOT(adjust()));

        if (type != -1) up_items << card_item;
        else down_items << card_item;
        card_item->setParentItem(this);
    }

    show();

    // CardItem 以中心为原点,定位时卡槽左上角要加上半张卡偏移(同五谷丰登框 fillCards)。
    if (type == -1) {
        QPointF source(gx_start_x + kCardW / 2, gx_start_y2 + kCardH / 2);
        for (int i = 0; i < down_items.length(); i++) {
            CardItem *card_item = down_items.at(i);
            QPointF pos(gx_start_x + i * skip + kCardW / 2, gx_start_y2 + kCardH / 2);
            card_item->setPos(source);
            card_item->setHomePos(pos);
            card_item->goBack(true);
        }
    } else {
        QPointF source(gx_start_x + kCardW / 2, gx_start_y1 + kCardH / 2);
        for (int i = 0; i < up_items.length(); i++) {
            CardItem *card_item = up_items.at(i);
            QPointF pos(gx_start_x + i * skip + kCardW / 2, gx_start_y1 + kCardH / 2);
            card_item->setPos(source);
            card_item->setHomePos(pos);
            card_item->goBack(true);
        }
    }
}

void GuanxingBox::adjust()
{
    CardItem *item = qobject_cast<CardItem *>(sender());
    if (item == nullptr) return;

    up_items.removeOne(item);
    down_items.removeOne(item);

    QList<CardItem *> *items = (item->y() <= gx_middle_y) ? &up_items : &down_items;
    if (type == -1) items = &down_items;
    else if (type == 1) items = &up_items;
    // item->x() 是卡牌中心 x(中心原点),减框内起点即得落在第几列。
    int n = (item->x() - gx_start_x) / G_COMMON_LAYOUT.m_cardNormalWidth;
    items->insert(qBound(0, n, items->length()), item);

    for (int i = 0; i < up_items.length(); i++) {
        QPointF pos(gx_start_x + i * skip + kCardW / 2, gx_start_y1 + kCardH / 2);
        up_items.at(i)->setHomePos(pos);
        up_items.at(i)->goBack(true);
    }

    for (int i = 0; i < down_items.length(); i++) {
        QPointF pos(gx_start_x + i * skip + kCardW / 2, gx_start_y2 + kCardH / 2);
        down_items.at(i)->setHomePos(pos);
        down_items.at(i)->goBack(true);
    }
}

void GuanxingBox::clear()
{
    foreach (CardItem *card_item, up_items)
        card_item->deleteLater();
    foreach (CardItem *card_item, down_items)
        card_item->deleteLater();

    up_items.clear();
    down_items.clear();
    m_count = 0;

    hide();
}

void GuanxingBox::reply()
{
    QList<int> up_cards, down_cards;
    foreach (CardItem *card_item, up_items)
        up_cards << card_item->getId();

    foreach (CardItem *card_item, down_items)
        down_cards << card_item->getId();

    ClientInstance->onPlayerReplyGuanxing(up_cards, down_cards);
    clear();
}

