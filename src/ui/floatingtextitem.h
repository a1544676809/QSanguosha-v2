#ifndef FLOATINGTEXTITEM_H
#define FLOATINGTEXTITEM_H

#include <QGraphicsObject>
#include <QColor>

// LuaAI 调试器:身份倾向值变化时,在头像旁弹出的上浮渐隐飘字(类似得失金币动画)。
// 动画结束自删。
class FloatingTextItem : public QGraphicsObject
{
	Q_OBJECT
public:
	FloatingTextItem(const QString &text, const QColor &color);
	QRectF boundingRect() const override;
	void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override;
	void doAnimation();   // 上浮 + 渐隐,结束自删

private:
	QString m_text;
	QColor m_color;
};

#endif
