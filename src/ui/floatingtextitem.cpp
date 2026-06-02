#include "floatingtextitem.h"

#include <QPainter>
#include <QPropertyAnimation>
#include <QSequentialAnimationGroup>

FloatingTextItem::FloatingTextItem(const QString &text, const QColor &color)
	: m_text(text), m_color(color)
{
	setZValue(2147483647);  // INT_MAX,盖在最上层
}

QRectF FloatingTextItem::boundingRect() const
{
	return QRectF(0, -24, 90, 24);
}

void FloatingTextItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *)
{
	QFont f;
	f.setPixelSize(18);
	f.setBold(true);
	painter->setFont(f);
	painter->setPen(m_color);
	painter->drawText(boundingRect(), Qt::AlignHCenter | Qt::AlignBottom, m_text);
}

void FloatingTextItem::doAnimation()
{
	QSequentialAnimationGroup *group = new QSequentialAnimationGroup(this);

	QPropertyAnimation *rise = new QPropertyAnimation(this, "y");
	rise->setEndValue(y() - 40);
	rise->setEasingCurve(QEasingCurve::OutCubic);
	rise->setDuration(700);

	QPropertyAnimation *fade = new QPropertyAnimation(this, "opacity");
	fade->setEndValue(0);
	fade->setEasingCurve(QEasingCurve::InQuart);
	fade->setDuration(500);

	group->addAnimation(rise);
	group->addAnimation(fade);
	group->start(QAbstractAnimation::DeleteWhenStopped);
	connect(group, SIGNAL(finished()), this, SLOT(deleteLater()));
}
