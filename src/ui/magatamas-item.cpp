#include "magatamas-item.h"
#include "skin-bank.h"
#include "sprite.h"
#include "fpscounter.h"

MagatamasBoxItem::MagatamasBoxItem()
    : QGraphicsObject(nullptr)
{
    m_hp = 0;
    m_maxHp = 0;
}

MagatamasBoxItem::MagatamasBoxItem(QGraphicsItem *parent)
    : QGraphicsObject(parent)
{
    m_hp = 0;
    m_maxHp = 0;
}

void MagatamasBoxItem::setOrientation(Qt::Orientation orientation)
{
    m_orientation = orientation;
    _updateLayout();
}

void MagatamasBoxItem::_updateLayout()
{
    int xStep = 0, yStep = m_iconSize.height();
    if (m_orientation == Qt::Horizontal) {
        xStep = m_iconSize.width();
        yStep = 0;
    }

    for (int i = 0; i < 6; i++) {
        _icons[i] = scaledKeepingDpr(
            G_ROOM_SKIN.getPixmap(QString(QSanRoomSkin::S_SKIN_KEY_MAGATAMAS).arg(i), QString(), true),
            m_iconSize);
    }

    for (int i = 1; i < 6; i++) {
        QSize bgSize;
        if (m_orientation == Qt::Horizontal) {
            bgSize.setWidth((xStep + 1) * i);
            bgSize.setHeight(m_iconSize.height());
        } else {
            bgSize.setWidth((yStep + 1) * i);
            bgSize.setHeight(m_iconSize.width());
        }
        _bgImages[i] = scaledKeepingDpr(
            G_ROOM_SKIN.getPixmap(QString(QSanRoomSkin::S_SKIN_KEY_MAGATAMAS_BG).arg(i)),
            bgSize);
    }
}

void MagatamasBoxItem::setIconSize(QSize size)
{
    m_iconSize = size;
    _updateLayout();
}

QRectF MagatamasBoxItem::boundingRect() const
{
    int buckets = qMin(m_maxHp, 5) + G_COMMON_LAYOUT.m_hpExtraSpaceHolder;
    if (m_orientation == Qt::Horizontal)
        return QRectF(0, 0, buckets * m_iconSize.width(), m_iconSize.height());
    else
        return QRectF(0, 0, m_iconSize.width(), buckets * m_iconSize.height());
}

void MagatamasBoxItem::setHp(int hp)
{
    _doHpChangeAnimation(hp);
    m_hp = hp;
    update();
}

void MagatamasBoxItem::setAnchor(QPoint anchor, Qt::Alignment align)
{
    m_anchor = anchor;
    m_align = align;
}

void MagatamasBoxItem::setMaxHp(int maxHp)
{
    m_maxHp = maxHp;
    _autoAdjustPos();
}

void MagatamasBoxItem::_autoAdjustPos()
{
    if (!anchorEnabled) return;
    QRectF rect = boundingRect();
    Qt::Alignment hAlign = m_align & Qt::AlignHorizontal_Mask;
    if (hAlign == Qt::AlignRight)
        setX(m_anchor.x() - rect.width());
    else if (hAlign == Qt::AlignHCenter)
        setX(m_anchor.x() - rect.width() / 2);
    else
        setX(m_anchor.x());
    Qt::Alignment vAlign = m_align & Qt::AlignVertical_Mask;
    if (vAlign == Qt::AlignBottom)
        setY(m_anchor.y() - rect.height());
    else if (vAlign == Qt::AlignVCenter)
        setY(m_anchor.y() - rect.height() / 2);
    else
        setY(m_anchor.y());
}

void MagatamasBoxItem::update()
{
    _updateLayout();
    _autoAdjustPos();
    QGraphicsItem::update();
}

void MagatamasBoxItem::_doHpChangeAnimation(int newHp)
{
    if (newHp >= m_hp) return;

    if (newHp < 0)
        newHp = 0;

    int mHp = m_hp;
    if (m_hp < 0) {
        newHp -= m_hp;
        mHp = 0;
    }
    int width = m_imageArea.width();
    int height = m_imageArea.height();
    int xStep = 0, yStep = height;
    if (m_orientation == Qt::Horizontal) {
        xStep = width;
        yStep = 0;
    }
	int pos = m_maxHp > 5 ? 1 : (m_maxHp - 1 - newHp);
    for (int i = qMax(newHp, mHp - 10); i < mHp; i++) {
        Sprite *aniMaga = new Sprite;
        aniMaga->setPixmap(_icons[qBound(1, i, 5)]);
        aniMaga->setParentItem(this);
        aniMaga->setOffset(QPoint(-(width - m_imageArea.left()) / 2, -(height - m_imageArea.top()) / 2));

        aniMaga->setPos(QPoint(xStep * pos - aniMaga->offset().x(), yStep * pos - aniMaga->offset().y()));

        QPropertyAnimation *fade = new QPropertyAnimation(aniMaga, "opacity");
        fade->setEndValue(0);
        fade->setDuration(500);

        connect(fade, SIGNAL(finished()), aniMaga, SLOT(deleteLater()));

        QParallelAnimationGroup *group = new QParallelAnimationGroup;
        group->addAnimation(fade);

        fade = new QPropertyAnimation(aniMaga, "scale");
        fade->setEndValue(5);
        fade->setDuration(500);
        group->addAnimation(fade);

        group->start(QAbstractAnimation::DeleteWhenStopped);

        aniMaga->show();
    }
}

void MagatamasBoxItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *)
{
    FpsCounters::paintMagatamas.fetch_add(1, std::memory_order_relaxed);
    FpsCounters::paintTotalInstrumented.fetch_add(1, std::memory_order_relaxed);
    FpsPaintTimer _fpst(FpsCounters::nsMagatamas);
    if (m_maxHp <= 0) return;
    int imageIndex = qBound(0, m_hp, 5);
    if (m_hp == m_maxHp) imageIndex = 5;

    int xStep = 0, yStep = m_iconSize.height();
    if (m_orientation == Qt::Horizontal) {
        xStep = m_iconSize.width();
        yStep = 0;
    }

    if (m_showBackground) {
        QPoint bgImagePos = m_imageArea.topLeft();
        if (m_orientation == Qt::Vertical) {
            painter->save();
            painter->translate(m_iconSize.width(), 0);
            painter->rotate(90);
			bgImagePos = QPoint(0, 0);
        }
        //painter->drawPixmap(0, 0, _bgImages[qMin(m_maxHp, 5)]);
        painter->drawPixmap(bgImagePos,_bgImages[qMin(m_maxHp, 5)]);
        if (m_orientation == Qt::Vertical)
            painter->restore();
    }

    if (m_maxHp <= 5) {
        int i;
        for (i = 0; i < qMin(m_maxHp-m_hp, m_maxHp); i++) {
            QRect rect(xStep * i, yStep * i, m_imageArea.width(), m_imageArea.height());
            rect.translate(m_imageArea.topLeft());
            painter->drawPixmap(rect, _icons[0]);
        }
        for (; i < m_maxHp; i++) {
            QRect rect(xStep * i, yStep * i, m_imageArea.width(), m_imageArea.height());
            rect.translate(m_imageArea.topLeft());
            painter->drawPixmap(rect, _icons[imageIndex]);
        }
    } else {
        painter->drawPixmap(m_imageArea, _icons[imageIndex]);
        QRect rect(xStep-2, yStep, m_imageArea.width()+2, m_imageArea.height());
        rect.translate(m_imageArea.topLeft());
        if (m_orientation == Qt::Horizontal)
            rect.translate(xStep * 0.5, yStep * 0.5);
        // 文字超采样:把数字渲成 s 倍 DPR pixmap 再 drawPixmap,场景整体放大后仍清晰。
        painter->drawPixmap(rect.topLeft(), G_COMMON_LAYOUT.m_hpFont[imageIndex].paintTextToQPixmap(rect.size(), Qt::AlignCenter, QString::number(m_hp)));
        rect.translate(xStep, yStep);
        painter->drawPixmap(rect.topLeft(), G_COMMON_LAYOUT.m_hpFont[imageIndex].paintTextToQPixmap(rect.size(), Qt::AlignCenter, "/"));
        rect.translate(xStep, yStep);
        painter->drawPixmap(rect.topLeft(), G_COMMON_LAYOUT.m_hpFont[imageIndex].paintTextToQPixmap(rect.size(), Qt::AlignCenter, QString::number(m_maxHp)));
    }
}

