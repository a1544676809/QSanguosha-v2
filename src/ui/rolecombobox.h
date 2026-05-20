#ifndef _ROLE_COMBO_BOX_H
#define _ROLE_COMBO_BOX_H

#include "qsan-selectable-item.h"
//#include "clientstruct.h"
//#include "player.h"

class Photo;

class RoleComboBoxItem : public QSanSelectableItem
{
    Q_OBJECT

public:
    RoleComboBoxItem(const QString &role, int number, QSize size);
    QString getRole() const;
    void setRole(const QString &role);
    virtual QRectF boundingRect() const;

protected:
    virtual void mousePressEvent(QGraphicsSceneMouseEvent *event);
    virtual void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget);

private:
    QString m_role;
    int m_number;
    QSize m_size;
    QPixmap m_sealBg;   // 预渲染的矢量身份印章底(鸡蛋形 + 渐变 + 羽化);非矢量身份为空
    // 整张印章(底 + 柔光 + 文字)的成品缓存。柔光每次重绘要 32 次 drawText —— 重活,
    // 缓存后 paint() 走纯 drawPixmap;m_role / m_sealBg 变化时清缓存重建。
    QPixmap m_sealCache;

signals:
    void clicked();
};

class RoleComboBox : public QGraphicsObject
{
    Q_OBJECT

public:
    RoleComboBox(QGraphicsItem *photo);
    static const int S_ROLE_COMBO_BOX_WIDTH = 25;
    static const int S_ROLE_COMBO_BOX_HEIGHT = 30;
    static const int S_ROLE_COMBO_BOX_GAP = 5;
    QRectF boundingRect() const;
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget);

public slots:
    void fix(const QString &role);

protected:
    qreal _m_posX, _m_posY;
    QString _m_fixedRole;

private:
    QList<RoleComboBoxItem *> items;
    RoleComboBoxItem *m_currentRole;

private slots:
    void collapse();
    void expand();
    void toggle();
};

#endif

