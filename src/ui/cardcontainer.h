#ifndef _CARD_CONTAINER_H
#define _CARD_CONTAINER_H

class CardItem;
class ClientPlayer;

#include "qsan-selectable-item.h"
#include "generic-cardcontainer-ui.h"


// 矢量绘制的关闭按钮(原 image/system/close.png 位图,4K 下糊)。
class CloseButton : public QSanSelectableItem
{
    Q_OBJECT

public:
    CloseButton();

protected:
    virtual void paint(QPainter *painter, const QStyleOptionGraphicsItem *option,
                       QWidget *widget);
    virtual void mousePressEvent(QGraphicsSceneMouseEvent *event);
    virtual void mouseReleaseEvent(QGraphicsSceneMouseEvent *event);

signals:
    void clicked();
};

class CardContainer : public GenericCardContainer
{
    Q_OBJECT

public:
    explicit CardContainer();
    virtual QList<CardItem *> removeCardItems(const QList<int> &card_ids, Player::Place place);
    int getFirstEnabled() const;
    void startChoose();
    void startGongxin(const QList<int> &enabled_ids);
    void addCloseButton();
    void view(const ClientPlayer *player);
    virtual QRectF boundingRect() const;
    ClientPlayer *m_currentPlayer;
    virtual void paint(QPainter *, const QStyleOptionGraphicsItem *, QWidget *);
    bool retained();
    // 五谷框顶部主标题(「X 使用的五谷丰登」)与副标题(提示文字)。
    void setMainTitle(const QString &title);
    void setSubtitle(const QString &subtitle);

public slots:
    void fillCards(const QList<int> &card_ids = QList<int>(), const QList<int> &disabled_ids = QList<int>());
    void clear();
    void freezeCards(bool is_disable);

protected:
    QRectF _m_boundingRect;
    virtual bool _addCardItems(QList<CardItem *> &card_items, const CardsMoveStruct &moveInfo);

private:
    QList<CardItem *> items;
    CloseButton *close_button;
    QStack<QList<CardItem *> > items_stack;
    QStack<bool> retained_stack;
    QString m_mainTitle, m_subtitle;

    void _addCardItem(int card_id, const QPointF &pos);

private slots:
    void grabItem();
    void chooseItem();
    void gongxinItem();

signals:
    void item_chosen(int card_id);
    void item_gongxined(int card_id);
};

// 观星框:观星等技能用的「拖动排列卡牌」框。原为 guanxing-box{,3,7,9}.png 四张
// 固定位图,4K 下糊;现整框矢量绘制(QSanFrame),按牌数自适应宽度,一个类取代四张图。
class GuanxingBox : public QSanSelectableItem
{
    Q_OBJECT

public:
    GuanxingBox();
    void clear();
    void reply();

    virtual void paint(QPainter *painter, const QStyleOptionGraphicsItem *option,
                       QWidget *widget);

public slots:
    void doGuanxing(const QList<int> &card_ids, int type,
                    const QString &reason = QStringLiteral("guanxing"));
    void adjust();

private:
    int boxWidth() const;
    int boxHeight() const;

    QList<CardItem *> up_items, down_items;
    int type;
    int m_count;   // 当前框容纳的卡槽列数(= 牌数),决定框宽
    QString m_mainTitle;   // 主标题「X 发动观星」

    static const int kCardW  = 93;   // 卡牌常规宽(皮肤 cardNormalWidth)
    static const int kCardH  = 130;  // 卡牌常规高
    static const int kColGap = 9;    // 卡槽水平间隙
    static const int kRowGap = 16;   // 上下两排间隙
    static const int skip    = kCardW + kColGap;   // 卡槽水平步距 = 102
};

#endif