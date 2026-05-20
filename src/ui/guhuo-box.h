#ifndef _GUHUO_BOX_H
#define _GUHUO_BOX_H

#include "qsan-selectable-item.h"

class CardItem;
class Card;

// 蛊惑「声明牌」:于吉发动蛊惑时浮在场景中央。声明阶段显示一张牌背 +「声明为 X」,
// 结算亮牌时翻转显示真牌牌面。神于吉 / 旧于吉 / OL于吉三种蛊惑共用,矢量绘制,4K 下不糊。
// 设计见 docs/specs/2026-05-19-guhuo-declaration-ui-design.md。
class GuhuoBox : public QSanSelectableItem
{
    Q_OBJECT
    Q_PROPERTY(qreal flip READ flip WRITE setFlip)

public:
    GuhuoBox();

    virtual void paint(QPainter *painter, const QStyleOptionGraphicsItem *option,
                       QWidget *widget);

    qreal flip() const { return m_flip; }
    void setFlip(qreal v);

public slots:
    // phase:declare(显示声明牌)/ reveal(翻开真牌)/ clear(收起)。
    void doGuhuoBox(const QString &phase, const QString &yuji,
                    const QString &declared, int real_id);

private:
    QString translatedDeclared(const QString &raw) const;

    QString m_title;        // 框顶标题「X 发动蛊惑」
    QString m_declaredText; // 牌面叠字「声明为【杀】」
    CardItem *m_card;       // 真牌牌面,reveal 阶段创建
    qreal m_flip;           // 翻转进度 0..1:<0.5 显示牌背,>=0.5 显示真牌

    static const int kCardW;
    static const int kCardH;
};

#endif
