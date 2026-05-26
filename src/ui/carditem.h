#ifndef _CARD_ITEM_H
#define _CARD_ITEM_H

#include "qsan-selectable-item.h"
#include "settings.h"

class FilterSkill;
class General;
class Card;

class CardItem : public QSanSelectableItem
{
    Q_OBJECT

public:
    CardItem(const Card *card);
    CardItem(const QString &general_name);
    ~CardItem();

    virtual QRectF boundingRect() const;
    virtual void setEnabled(bool enabled);

    const Card *getCard() const;
    void setCard(const Card *card);
    inline int getId() const
    {
        return m_cardId;
    }

    // For move card animation
    void setHomePos(QPointF home_pos);
    QPointF homePos() const;
    QAbstractAnimation *getGoBackAnimation(bool doFadeEffect, bool smoothTransition = false,
        int duration = Config.S_MOVE_CARD_ANIMATION_DURATION);
    void goBack(bool playAnimation, bool doFade = true);
    inline QAbstractAnimation *getCurrentAnimation(bool)
    {
        return m_currentAnimation;
    }
    inline void setHomeOpacity(double opacity)
    {
        m_opacityAtHome = opacity;
    }
    inline double getHomeOpacity()
    {
        return m_opacityAtHome;
    }

    void showAvatar(const QString &general_name);
    void hideAvatar();
    void setAutoBack(bool auto_back);

    // 视觉缩放:让某些场景(如 TablePile 中央展示区/弃牌堆)的卡牌比手牌更大。
    // 走 QGraphicsItem::setTransform 的 scale,paint 时 worldTransform 自动含进
    // 这一倍率,cache 物理像素跟着增大,放大后不糊。布局算步长走 sceneBoundingRect
    // 的话也会自动跟随。
    void setVisualScale(qreal scale);
    inline qreal visualScale() const { return m_visualScale; }
    void changeGeneral(const QString &general_name);
    void setFootnote(const QString &desc);
    void setYingbiannote(const QString &desc);

    inline bool isSelected() const
    {
        return m_isSelected;
    }
    inline void setSelected(bool selected)
    {
        m_isSelected = selected;
    }
    bool isEquipped() const;

    void setFrozen(bool is_frozen);

    inline void showFootnote()
    {
        _m_showFootnote = true;
    }
    inline void hideFootnote()
    {
        _m_showFootnote = false;
    }

    static CardItem *FindItem(const QList<CardItem *> &items, int card_id);

    struct UiHelper
    {
        int tablePileClearTimeStamp;
    } m_uiHelper;

    void clickItem()
    {
        emit clicked();
    }

private slots:
    void currentAnimationDestroyed();

protected:
    void _initialize();
    QAbstractAnimation *m_currentAnimation;
    QImage _m_footnoteImage;
    QImage _m_yingbiannoteImage;
    // 上一次生成 _m_footnoteImage / _m_yingbiannoteImage 用的文字。
    // 用来跳过相同文字的 paintTextToQPixmap —— 那是 HDPI 文字超采样的重活,
    // 没缓存的话每张牌每次重绘都会重生位图,7 人桌 AI 0 延迟下能吃掉 300+ ms/s。
    QString _m_lastFootnoteText;
    QString _m_lastYingbianText;
    // 整张卡面的成品缓存。状态(filter/avatar/footnote/yingbian/dimmed/shiny)
    // 全部 baked 进 pixmap;paint() 命中缓存就只 drawPixmap 一次。
    // 没缓存时每张牌 paint 要 5-6 次 drawPixmap + 多次 G_ROOM_SKIN 查表 + 文字处理,
    // 7 人桌 AI 0 延迟下吃掉 500+ ms/s。
    QPixmap _m_paintCache;
    QString _m_paintCacheKey;
    bool _m_showFootnote;
    // QGraphicsPixmapItem *_m_footnoteItem;
    QMutex m_animationMutex;
    double m_opacityAtHome;
    bool m_isSelected;
    bool _m_isUnknownGeneral;
    static const int _S_CLICK_JITTER_TOLERANCE;
    static const int _S_MOVE_JITTER_TOLERANCE;
    virtual void mousePressEvent(QGraphicsSceneMouseEvent *event);
    virtual void mouseReleaseEvent(QGraphicsSceneMouseEvent *event);
    virtual void mouseMoveEvent(QGraphicsSceneMouseEvent *event);
    virtual void mouseDoubleClickEvent(QGraphicsSceneMouseEvent *event);
    virtual void hoverEnterEvent(QGraphicsSceneHoverEvent *);
    virtual void hoverLeaveEvent(QGraphicsSceneHoverEvent *);
    virtual void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget);

private:
    int m_cardId;
    QString _m_avatarName;
    QPointF home_pos;
    QPointF _m_lastMousePressScenePos;
    bool auto_back, frozen;
    bool m_isShiny;
    qreal m_visualScale = 1.0;

signals:
    void toggle_discards();
    void clicked();
    void double_clicked();
    void thrown();
    void released();
    void enter_hover();
    void leave_hover();
    void movement_animation_finished();
};

#endif