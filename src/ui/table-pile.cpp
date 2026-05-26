#include "table-pile.h"
//#include "skin-bank.h"
#include "pixmapanimation.h"
#include "structs.h"
#include "carditem.h"
#include "settings.h"

// 桌面卡(出牌大卡 / 弃牌堆 / 判定结果展示)按手牌 1.15 倍渲染,信息密度高时
// 看清楚出了哪几张关键牌。dashboard 手牌仍按 layout 原尺寸,不打乱手感。
static constexpr qreal kTablePileVisualScale = 1.15;

int TablePile::clearanceBucketsForAIDelay()
{
    // 公式:目标可见时长 ≈ 3 × AIDelay,与改前默认(AIDelay=1000ms → 3s)一致。
    // 用 Config.AIDelay(运行期生效值)而不是 OriginAIDelay —— 用户其实设了两个节奏:
    //   * OriginAIDelay:正常出牌时的延迟(我活着,我要看清每一手)
    //   * AIDelayAD:阵亡后的延迟(我已经死了,只是旁观,看个大概就行,常调更短)
    // 玩家阵亡时 Config.AIDelay 会从 OriginAIDelay 自动切到 AIDelayAD,正好两种节奏
    // 都跟着用户的明确设置走,桌面牌可见时长跟着一起切。
    // 下限 3 拍(600ms),避免完全 0 延迟时刚出牌就消失看不清。
    return qMax(3, 3 * Config.AIDelay / S_CLEARANCE_UPDATE_INTERVAL_MSEC);
}

QList<CardItem *> TablePile::removeCardItems(const QList<int> &card_ids, Player::Place)
{
	QList<CardItem *> result = _createCards(card_ids);
	foreach (CardItem *card, result) card->setVisualScale(kTablePileVisualScale);
	_disperseCards(result, m_cardsDisplayRegion, Qt::AlignCenter, false, true);
	foreach (CardItem *card, m_visibleCards) {
		for (int i = 0; i < result.size(); i++) {
			if (result[i]->getId() == card->getId()) {
				result[i]->setPos(card->pos());
				break;
			}
		}
	}
	return result;
}

QRectF TablePile::boundingRect() const
{
	return m_cardsDisplayRegion;
}

void TablePile::setSize(double width, double height)
{
	m_cardsDisplayRegion = QRect(0, 0, width, height);
	// 按放大后的卡牌高度估能容纳多少张,小一点就走 fade 而不是堆叠重叠。
	m_numCardsVisible = width / (G_COMMON_LAYOUT.m_cardNormalHeight * kTablePileVisualScale) + 1;
	resetTransform();
	setTransform(QTransform::fromTranslate(-width / 2, -height / 2), true);
}

void TablePile::timerEvent(QTimerEvent *)
{
	m_currentTime++;
	const int totalBuckets = clearanceBucketsForAIDelay();
	// 在真正消失前先置灰提示「这张快没了」。1s/totalBuckets 比例放在 ~1/3 处,
	// 也就是大约移除前 2/3 时长开始变灰。AIDelay=1000ms → 灰约 2s 后消失;
	// AIDelay=0 → 灰约 400ms 后消失(基本同时,几乎看不到中间灰阶,也合理)。
	const int greyAfter = qMax(1, totalBuckets / 3);
	QList<CardItem *> oldCards;
	_m_mutex_pileCards.lock();
	foreach (CardItem *toRemove, m_visibleCards) {
		const int age = m_currentTime - toRemove->m_uiHelper.tablePileClearTimeStamp;
		if (age > totalBuckets) {
			oldCards.append(toRemove);
			m_visibleCards.removeOne(toRemove);
		} else if (age > greyAfter)
			toRemove->setEnabled(false); // @todo: this is a dirty trick. Use another property in the future
	}
	_fadeOutCardsLocked(oldCards);
	_m_mutex_pileCards.unlock();

	adjustCards();
}

void TablePile::_markClearance(CardItem *item)
{
	if (item->m_uiHelper.tablePileClearTimeStamp > m_currentTime)
		item->m_uiHelper.tablePileClearTimeStamp = m_currentTime;
}

void TablePile::clear(bool delayRequest)
{
	if (m_visibleCards.isEmpty()) return;
	_m_mutex_pileCards.lock();
	// check again since we just gain the lock.

	if (delayRequest) {
		foreach(CardItem *toRemove, m_visibleCards)
			_markClearance(toRemove);
	} else {
		_fadeOutCardsLocked(m_visibleCards);
		m_visibleCards.clear();
	}

	_m_mutex_pileCards.unlock();
}

void TablePile::_fadeOutCardsLocked(const QList<CardItem *> &cards)
{
	if (cards.isEmpty()) return;
	QParallelAnimationGroup *group = new QParallelAnimationGroup;
	foreach (CardItem *toRemove, cards) {
		toRemove->setZValue(0.0);
		toRemove->setHomeOpacity(0.0);
		toRemove->setHomePos(QPointF(toRemove->homePos().x(), toRemove->homePos().y()));
		group->addAnimation(toRemove->getGoBackAnimation(true, false, 1000));
		//RoomSceneInstance->removeItem(toRemove);
		toRemove->deleteLater();
	}
	group->start(QAbstractAnimation::DeleteWhenStopped);
}

void TablePile::showJudgeResult(int cardId, bool takeEffect)
{
	CardItem *judgeCard = nullptr;
	_m_mutex_pileCards.lock();
	foreach (CardItem *toRemove, m_visibleCards) {
		if(toRemove->getId() == cardId){
			m_visibleCards.removeOne(toRemove);
			judgeCard = toRemove;
			break;
		}
	}
	if (judgeCard == nullptr) {
		judgeCard = _createCard(cardId);
		judgeCard->setVisualScale(kTablePileVisualScale);
	}
	_fadeOutCardsLocked(m_visibleCards);
	m_visibleCards.clear();
	m_visibleCards.append(judgeCard);
	_m_mutex_pileCards.unlock();
	PixmapAnimation::GetPixmapAnimation(judgeCard, takeEffect ? "judgegood" : "judgebad");
	adjustCards();
}

bool TablePile::_addCardItems(QList<CardItem *> &card_items, const CardsMoveStruct &moveInfo)
{
	if (card_items.isEmpty())
		return false;/*
	else if (moveInfo.from_place == Player::PlaceDelayedTrick
		&& moveInfo.reason.m_reason == CardMoveReason::S_REASON_NATURAL_ENTER) {
		foreach(CardItem *item, card_items)
			item->deleteLater();
		card_items.clear();
		return false;
	}*/

	const qreal stepX = G_COMMON_LAYOUT.m_cardNormalWidth * kTablePileVisualScale;
	QPointF rightMostPos = m_cardsDisplayRegion.center();
	if (m_visibleCards.length() > 0) {
		rightMostPos = m_visibleCards.last()->homePos();
		rightMostPos += QPointF(stepX, 0);
	}

	_m_mutex_pileCards.lock();
	m_visibleCards.append(card_items);

	for (int i = 0; i < m_visibleCards.size() - qMax(m_numCardsVisible, card_items.length() + 1); i++)
		_markClearance(m_visibleCards[i]);

	foreach (CardItem *card_item, card_items) {
		card_item->setVisualScale(kTablePileVisualScale);
		card_item->setHomeOpacity(1.0);
		card_item->showFootnote();
		if (moveInfo.from_place == Player::DrawPile
			|| moveInfo.from_place == Player::PlaceJudge
			|| moveInfo.from_place == Player::PlaceTable) {
			card_item->setOpacity(0.0);
			card_item->setPos(rightMostPos);
			rightMostPos += QPointF(stepX, 0);
		}/*else if(moveInfo.from_place == Player::PlaceDelayedTrick// && moveInfo.from->getPhase()==Player::Judge
			&& moveInfo.reason.m_reason == CardMoveReason::S_MASK_BASIC_REASON){
			PixmapAnimation::GetPixmapAnimation(card_item, "question");
		}*/
		card_item->m_uiHelper.tablePileClearTimeStamp = INT_MAX;
	}
	_m_mutex_pileCards.unlock();

	adjustCards();
	return false;
}

void TablePile::adjustCards()
{
	if (m_visibleCards.isEmpty()) return;
	_disperseCards(m_visibleCards, m_cardsDisplayRegion, Qt::AlignCenter, true, true);
	QParallelAnimationGroup *animation = new QParallelAnimationGroup;
	foreach(CardItem *card_item, m_visibleCards){
		animation->addAnimation(card_item->getGoBackAnimation(true));
	}
	connect(animation, SIGNAL(finished()), this, SLOT(onAnimationFinished()));
	animation->start();
}

