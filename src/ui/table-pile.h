#ifndef _TABLE_PILE_H
#define _TABLE_PILE_H

//#include "qsan-selectable-item.h"
//#include "player.h"
//#include "carditem.h"
//#include "protocol.h"
#include "generic-cardcontainer-ui.h"

class CardItem;
struct CardsMoveStruct;

class TablePile : public GenericCardContainer
{
    Q_OBJECT

public:
    inline TablePile() : GenericCardContainer(), m_currentTime(0)
    {
        m_timer = startTimer(S_CLEARANCE_UPDATE_INTERVAL_MSEC);
    }
    virtual QList<CardItem *> removeCardItems(const QList<int> &card_ids, Player::Place place);
    inline void setSize(QSize newSize)
    {
        setSize(newSize.width(), newSize.height());
    }
    void setSize(double width, double height);
    inline void setNumCardsVisible(int num)
    {
        m_numCardsVisible = num;
    }
    inline int getNumCardsVisible()
    {
        return m_numCardsVisible;
    }
    inline virtual void paint(QPainter *, const QStyleOptionGraphicsItem *, QWidget *)
    {
    }
    void adjustCards();
    virtual QRectF boundingRect() const;
    void showJudgeResult(int cardId, bool takeEffect);

public slots:
    void clear(bool delayRequest = true);

protected:
    // This function must be called with mutex_pileCards locked.
    void _fadeOutCardsLocked(const QList<CardItem *> &cards);
    // Timer 拍子。原本 1000ms,但 AI 0 延迟下太粗 —— 标记到真消失要等满 1 整拍。
    // 200ms 粒度足够细,5 次/秒的 wakeup 开销可忽略。
    static const int S_CLEARANCE_UPDATE_INTERVAL_MSEC = 200;
    // 桌面牌的可见时长由 Config.AIDelay 决定,不再写死。
    // 默认 AIDelay=1000ms → 3s(与改前相同);AIDelay=0(全 AI 托管)→ 600ms 快消;
    // AIDelay=2000ms(慢回放)→ 6s 留时间看。
    // 返回的是 timer 拍数(每拍 S_CLEARANCE_UPDATE_INTERVAL_MSEC ms),
    // 实际可见时长 = 返回值 × 200ms。
    static int clearanceBucketsForAIDelay();
    virtual void timerEvent(QTimerEvent *);
    virtual bool _addCardItems(QList<CardItem *> &card_items, const CardsMoveStruct &moveInfo);
    void _markClearance(CardItem *item);
    QList<CardItem *> m_visibleCards;
    QMutex _m_mutex_pileCards;
    int m_numCardsVisible;
    QRect m_cardsDisplayRegion;
    int m_timer;
    int m_currentTime;
};

#endif

