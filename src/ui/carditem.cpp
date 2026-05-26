#include "carditem.h"
#include "engine.h"
//#include "skill.h"
//#include "clientplayer.h"
//#include "settings.h"
#include "skin-bank.h"
#include "fpscounter.h"

void CardItem::_initialize()
{
    setFlag(QGraphicsItem::ItemIsMovable);
    m_opacityAtHome = 1.0;
    m_currentAnimation = nullptr;
    _m_width = G_COMMON_LAYOUT.m_cardNormalWidth;
    _m_height = G_COMMON_LAYOUT.m_cardNormalHeight;
    _m_isUnknownGeneral = false;
    _m_showFootnote = true;
    m_isSelected = false;
    m_isShiny = false;
    auto_back = true;
    frozen = false;
    resetTransform();
    setTransform(QTransform::fromTranslate(-_m_width / 2, -_m_height / 2), true);
    m_cardId = Card::S_UNKNOWN_CARD_ID;
	setObjectName("unknown");
}

CardItem::CardItem(const Card *card)
{
    _initialize();
    m_isShiny = qrand() < (RAND_MAX + 1L) / 4096;
    setCard(card);
    setAcceptHoverEvents(true);
}

CardItem::CardItem(const QString &general_name)
{
    _initialize();
    changeGeneral(general_name);
}

QRectF CardItem::boundingRect() const
{
    return G_COMMON_LAYOUT.m_cardFrameArea;
}

void CardItem::setVisualScale(qreal scale)
{
    if (qFuzzyCompare(scale, m_visualScale)) return;
    m_visualScale = scale;
    // 重建 transform:_initialize 里设的是 translate(-w/2,-h/2) 把原点挪到牌中心;
    // 现在再叠 scale。注意 scale 必须先 set,translate 后施加(QTransform 矩阵右乘),
    // 不然 translate 距离会被 scale 一起放大,定位整体偏移。
    prepareGeometryChange();
    QTransform t;
    t.scale(scale, scale);
    t.translate(-_m_width / 2.0, -_m_height / 2.0);
    setTransform(t);
}

void CardItem::setCard(const Card *card)
{
    if (!card) return;
	m_cardId = card->getId();
	const Card *c = Sanguosha->getCard(m_cardId);
	if(c!=nullptr){
		if(c->isKindOf("Xumou")) return;
		if(card->objectName().contains("_zhizhe_")) card = c;
	}
	setObjectName(card->objectName());
	QString description = card->getDescription();
	if (m_isShiny) description = QString("<font color=#FF0000>%1</font>").arg(description);
	setToolTip(description);
}

void CardItem::setEnabled(bool enabled)
{
    QSanSelectableItem::setEnabled(enabled);
}

CardItem::~CardItem()
{
    m_animationMutex.lock();
    if (m_currentAnimation != nullptr) {
        delete m_currentAnimation;
        m_currentAnimation = nullptr;
    }
    m_animationMutex.unlock();
}

void CardItem::changeGeneral(const QString &general_name)
{
    setObjectName(general_name);
    const General *general = Sanguosha->getGeneral(general_name);
    if (general) {
        _m_isUnknownGeneral = false;
        setToolTip(general->getSkillDescription(true));
    } else {
        _m_isUnknownGeneral = true;
        setToolTip("");
    }
}

const Card *CardItem::getCard() const
{
    return Sanguosha->getCard(m_cardId);
}

void CardItem::setHomePos(QPointF home_pos)
{
    this->home_pos = home_pos;
}

QPointF CardItem::homePos() const
{
    return home_pos;
}

void CardItem::goBack(bool playAnimation, bool doFade)
{
    if (playAnimation) {
        getGoBackAnimation(doFade);
        if (m_currentAnimation != nullptr)
            m_currentAnimation->start();
    } else {
        m_animationMutex.lock();
        if (m_currentAnimation != nullptr) {
            m_currentAnimation->stop();
            delete m_currentAnimation;
            m_currentAnimation = nullptr;
        }
        setPos(homePos());
        m_animationMutex.unlock();
    }
}

QAbstractAnimation *CardItem::getGoBackAnimation(bool doFade, bool smoothTransition, int duration)
{
    m_animationMutex.lock();
    if (m_currentAnimation != nullptr) {
        m_currentAnimation->stop();
        delete m_currentAnimation;
    }
    QPropertyAnimation *goback = new QPropertyAnimation(this, "pos");
    goback->setEasingCurve(QEasingCurve::OutQuad);
    goback->setDuration(duration);
    goback->setEndValue(home_pos);
	m_currentAnimation = goback;

    if (doFade) {
        QParallelAnimationGroup *group = new QParallelAnimationGroup;
        QPropertyAnimation *disappear = new QPropertyAnimation(this, "opacity");
        double middleOpacity = qMax(opacity(), m_opacityAtHome);
        if (middleOpacity == 0) middleOpacity = 1.0;
        disappear->setEndValue(m_opacityAtHome);
        if (!smoothTransition) {
            disappear->setKeyValueAt(0.2, middleOpacity);
            disappear->setKeyValueAt(0.8, middleOpacity);
            disappear->setDuration(duration);
        }

        group->addAnimation(goback);
        group->addAnimation(disappear);

        m_currentAnimation = group;
    }
    m_animationMutex.unlock();
    connect(m_currentAnimation, SIGNAL(finished()), this, SIGNAL(movement_animation_finished()));
    connect(m_currentAnimation, SIGNAL(destroyed()), this, SLOT(currentAnimationDestroyed()));
    return m_currentAnimation;
}

void CardItem::currentAnimationDestroyed()
{
    QObject *ca = sender();
    if (m_currentAnimation == ca)
        m_currentAnimation = nullptr;
}

void CardItem::showAvatar(const QString &general_name)
{
    _m_avatarName = general_name;
}

void CardItem::hideAvatar()
{
    _m_avatarName = "";
}

void CardItem::setAutoBack(bool auto_back)
{
    this->auto_back = auto_back;
}

bool CardItem::isEquipped() const
{
    const Card *card = getCard();
    Q_ASSERT(card);
    return Self->hasEquip(card);
}

void CardItem::setFrozen(bool is_frozen)
{
    frozen = is_frozen;
}

CardItem *CardItem::FindItem(const QList<CardItem *> &items, int card_id)
{
    foreach (CardItem *item, items) {
        if (item->getCard()) {
			if (item->getCard()->getId() == card_id)
				return item;
        }else if(card_id == Card::S_UNKNOWN_CARD_ID)
			return item;
    }
    return nullptr;
}

const int CardItem::_S_CLICK_JITTER_TOLERANCE = 1600;
const int CardItem::_S_MOVE_JITTER_TOLERANCE = 200;

void CardItem::mousePressEvent(QGraphicsSceneMouseEvent *mouseEvent)
{
    if (frozen) return;
    _m_lastMousePressScenePos = mapToParent(mouseEvent->pos());
}

void CardItem::mouseReleaseEvent(QGraphicsSceneMouseEvent *mouseEvent)
{
    if (frozen) return;

    QPointF totalMove = mapToParent(mouseEvent->pos()) - _m_lastMousePressScenePos;
    if (totalMove.x() * totalMove.x() + totalMove.y() * totalMove.y() < _S_MOVE_JITTER_TOLERANCE)
        emit clicked();
    else
        emit released();

    if (auto_back) {
        goBack(true, false);
    }
}

void CardItem::mouseMoveEvent(QGraphicsSceneMouseEvent *mouseEvent)
{
    if (!(flags() & QGraphicsItem::ItemIsMovable)) return;
    QPointF newPos = mapToParent(mouseEvent->pos());
    QPointF totalMove = newPos - _m_lastMousePressScenePos;
    if (totalMove.x() * totalMove.x() + totalMove.y() * totalMove.y() >= _S_CLICK_JITTER_TOLERANCE) {
        QPointF down_pos = mouseEvent->buttonDownPos(Qt::LeftButton);
        setPos(newPos - this->transform().map(down_pos));
    }
}

void CardItem::mouseDoubleClickEvent(QGraphicsSceneMouseEvent *event)
{
    if (frozen) return;

    if (hasFocus()) {
        event->accept();
        emit double_clicked();
    } else
        emit toggle_discards();
}

void CardItem::hoverEnterEvent(QGraphicsSceneHoverEvent *)
{
    emit enter_hover();
}

void CardItem::hoverLeaveEvent(QGraphicsSceneHoverEvent *)
{
    emit leave_hover();
}

void CardItem::paint(QPainter *outerPainter, const QStyleOptionGraphicsItem *, QWidget *widget)
{
    FpsCounters::paintCardItem.fetch_add(1, std::memory_order_relaxed);
    FpsCounters::paintTotalInstrumented.fetch_add(1, std::memory_order_relaxed);
    FpsPaintTimer _fpst(FpsCounters::nsCardItem);

    // 整张卡面 pixmap 缓存:所有「会影响视觉」的状态拼成 key,key 没变就直接 drawPixmap。
    // 没缓存的话每张牌每次重绘都要跑 5-6 次 drawPixmap + 多次 G_ROOM_SKIN 查表 + 文字处理。
    const bool dimmed = !isEnabled();
    const Card *card = Sanguosha->getEngineCard(m_cardId);
    const Card *card_now = Sanguosha->getCard(m_cardId, false);
    const bool zhizhe = card_now && card && card->objectName().contains("_zhizhe_");

    // 预先把 paint 期间会显示的 yingbian / footnote 文字算出来 —— 用来:
    //   (a) 进缓存 key:文字变了缓存就失效
    //   (b) 渲染时直接用,不再依赖 setFootnote 在 paint 内部副作用
    // 还原原代码 yingbian 文字逻辑:zhizhe 分支起手 push skill name,
    // 然后追加 YingBianEffects / CharTag,join(",")。
    QString prospYingbian;
    QString prospFootnote;
    if (card && !(card_now && card_now->isKindOf("Xumou"))) {
        QStringList yb;
        if (zhizhe) yb << Sanguosha->translate(card_now->getSkillName());
        QString info = card->property("YingBianEffects").toString();
        if (!info.isEmpty()) yb << Sanguosha->translate(":" + info);
        foreach (QString tag, card->property("CharTag").toStringList())
            yb << Sanguosha->translate(":" + tag);
        prospYingbian = yb.join(",");
    }
    // footnote 文字:仅 !_m_showFootnote 且 card_now 存在时才在 paint 内部算
    if (card && !(card_now && card_now->isKindOf("Xumou")) && !_m_showFootnote && card_now) {
        QStringList fn;
        foreach (QString tip, card_now->getTips())
            fn << Sanguosha->translate(tip);
        if (!(zhizhe || card_now->getSkillName().isEmpty())) {
            QString info = Sanguosha->translate(card_now->objectName());
            info.append(Sanguosha->translate(card_now->getSuitString()));
            info.append(card_now->getNumberString());
            fn << info;
        }
        prospFootnote = fn.join(",");
    }

    // 拼缓存 key —— 涵盖所有视觉相关字段 + 预算的 yingbian/footnote 文字。
    QString cacheKey;
    cacheKey.reserve(160);
    cacheKey += _m_isUnknownGeneral ? QStringLiteral("U|") : QStringLiteral("K|");
    cacheKey += zhizhe ? QStringLiteral("Z") : QStringLiteral("N");
    cacheKey += QLatin1Char('|');
    cacheKey += (zhizhe && card_now) ? card_now->objectName() : objectName();
    cacheKey += QLatin1Char('|');
    if (card) {
        cacheKey += QString::number((int)card->getSuit());
        cacheKey += QLatin1Char(',');
        cacheKey += QString::number(card->getNumber());
        cacheKey += QLatin1Char(',');
        cacheKey += QString::number((int)card->isRed());
    }
    cacheKey += QLatin1Char('|');
    cacheKey += _m_avatarName;
    cacheKey += QLatin1Char('|');
    cacheKey += dimmed ? '1' : '0';
    cacheKey += m_isShiny ? '1' : '0';
    cacheKey += _m_showFootnote ? '1' : '0';
    cacheKey += QLatin1Char('|');
    cacheKey += prospYingbian;
    cacheKey += QLatin1Char('|');
    cacheKey += prospFootnote;
    // _m_showFootnote=true 分支下 footnote 文字由外部 setFootnote 设进 _m_footnoteImage,
    // 用 _m_lastFootnoteText 反映那次外部设的文字。
    if (_m_showFootnote) {
        cacheKey += QLatin1Char('|');
        cacheKey += _m_lastFootnoteText;
    }

    const QRectF bRect = boundingRect();
    if (bRect.width() <= 0 || bRect.height() <= 0) return;

    // 视图缩放系数:fitInView 在主视图把场景按 KeepAspectRatio 缩到窗口大小,
    // worldTransform 的 m11/m22 反映「场景单位 → 设备像素」的实际倍率。
    // 缓存 pixmap 按 (逻辑尺寸 × scale)物理像素渲、设 devicePixelRatio = scale,
    // drawPixmap 输出时正好 1:1 落到屏幕像素;否则窗口最大化后被 painter 二次
    // 放大、变糊。scale 进 key,窗口大小变了缓存自动失效重建。
    // 量化到 0.1 步长,避免视图细微变化引发持续重建。
    // Qt6 把 OS DPR(Windows 显示缩放 150% 等)与 worldTransform 分离 —— DPR 走
    // viewport widget,worldTransform 只反映 view 的 fitInView。两者相乘才是真实
    // "场景 → 设备像素"倍率;少乘 osDpr 时,150% 屏的卡牌会按逻辑像素渲再被 OS 拉伸
    // → 模糊。Qt5 路径下 OS 缩放已经在 transform 里、dpr=1,两条路径乘出来等价。
    const QTransform &wt = outerPainter->worldTransform();
    qreal rawScale = qMax(qAbs(wt.m11()), qAbs(wt.m22()));
    qreal osDpr = widget ? widget->devicePixelRatioF() : 1.0;
    if (osDpr < 1.0) osDpr = 1.0;
    rawScale *= osDpr;
    if (rawScale <= 0) rawScale = 1.0;
    const qreal scale = qMax(qreal(0.5), qRound(rawScale * 10) / 10.0);
    cacheKey += QLatin1Char('|');
    cacheKey += QString::number(scale, 'f', 1);

    const QSize cacheSize(qRound(bRect.width() * scale),
                          qRound(bRect.height() * scale));
    if (cacheSize.width() <= 0 || cacheSize.height() <= 0) return;

    // 命中缓存:直接 drawPixmap,完事。
    if (!_m_paintCache.isNull() && _m_paintCacheKey == cacheKey
        && _m_paintCache.size() == cacheSize) {
        outerPainter->setRenderHint(QPainter::SmoothPixmapTransform);
        outerPainter->drawPixmap(bRect.topLeft(), _m_paintCache);
        return;
    }

    // 缓存未命中:渲到位图。下面所有 painter 都指向缓存 painter。
    _m_paintCache = QPixmap(cacheSize);
    _m_paintCache.setDevicePixelRatio(scale);   // 让 drawPixmap 按逻辑尺寸输出
    _m_paintCache.fill(Qt::transparent);
    QPainter _cp(&_m_paintCache);
    QPainter *painter = &_cp;
    // 缓存内部本地坐标(0,0)起算;原代码的绘制 rect(m_cardMainArea 等)是
    // 卡面 boundingRect 内的相对坐标,本来就从 (0,0) 起算,无需平移。
    // dpr 让 QPainter 自动按 scale 放大,无需手动 scale()。
    painter->setRenderHint(QPainter::SmoothPixmapTransform);

    if (_m_isUnknownGeneral)
        painter->drawPixmap(G_COMMON_LAYOUT.m_cardMainArea, G_ROOM_SKIN.getPixmap(QString("generalCardBack"), QString(), true));
    else{
        if (zhizhe)
            painter->drawPixmap(G_COMMON_LAYOUT.m_cardMainArea, G_ROOM_SKIN.getCardMainPixmap(card_now->objectName(), true));
        else
            painter->drawPixmap(G_COMMON_LAYOUT.m_cardMainArea, G_ROOM_SKIN.getCardMainPixmap(objectName(), true));
	}
    if (card&&!(card_now&&card_now->isKindOf("Xumou"))) {
		QStringList footnotes;
        if (zhizhe) {
			footnotes << Sanguosha->translate(card_now->getSkillName());
			QString description = card_now->getDescription();
			if (m_isShiny) description = QString("<font color=#FF0000>%1</font>").arg(description);
			setToolTip(description);
			painter->drawPixmap(G_COMMON_LAYOUT.m_cardSuitArea, G_ROOM_SKIN.getCardSuitPixmap(card_now->getSuit()));
			painter->drawPixmap(G_COMMON_LAYOUT.m_cardNumberArea, G_ROOM_SKIN.getCardNumberPixmap(card_now->getNumber(), card_now->isRed()));
        }else{
			painter->drawPixmap(G_COMMON_LAYOUT.m_cardSuitArea, G_ROOM_SKIN.getCardSuitPixmap(card->getSuit()));
			painter->drawPixmap(G_COMMON_LAYOUT.m_cardNumberArea, G_ROOM_SKIN.getCardNumberPixmap(card->getNumber(), card->isRed()));
		}
		QString info = card->property("YingBianEffects").toString();
		if (!info.isEmpty()) footnotes << Sanguosha->translate(":" + info);
		foreach (QString tag, card->property("CharTag").toStringList())
			footnotes << Sanguosha->translate(":" + tag);
        if (!footnotes.isEmpty()) {
			setYingbiannote(footnotes.join(","));
            painter->drawImage(G_COMMON_LAYOUT.m_cardYingbianArea, _m_yingbiannoteImage);
        }

        // Deal with stupid QT...
        if (_m_showFootnote)
			painter->drawImage(G_COMMON_LAYOUT.m_cardFootnoteArea, _m_footnoteImage);
		else if(card_now){
            footnotes.clear();
            foreach (QString tip, card_now->getTips())
                footnotes << Sanguosha->translate(tip);
            if (!(zhizhe||card_now->getSkillName().isEmpty())) {
				info = Sanguosha->translate(card_now->objectName());
				info.append(Sanguosha->translate(card_now->getSuitString()));
				info.append(card_now->getNumberString());
				footnotes << info;
            }

            if (!footnotes.isEmpty()) {
                setFootnote(footnotes.join(","));
                // Deal with stupid QT...
                painter->drawImage(G_COMMON_LAYOUT.m_cardFootnoteArea, _m_footnoteImage);
            }
		}
    }

    if (!_m_avatarName.isEmpty())
        painter->drawPixmap(G_COMMON_LAYOUT.m_cardAvatarArea, G_ROOM_SKIN.getCardAvatarPixmap(_m_avatarName));

    if (m_isShiny) {
        static QBrush painter_brush(QColor(255, 215, 0, 64));
        painter->setBrush(painter_brush);
        painter->drawRect(G_COMMON_LAYOUT.m_cardMainArea);
    }

    // 不可选的牌:卡面全部画完后盖一层半透明深色蒙版,明显变暗。
    if (dimmed)
        painter->fillRect(G_COMMON_LAYOUT.m_cardMainArea, QColor(0, 0, 0, 150));

    _cp.end();
    // 此次渲染由 cacheKey 描述的状态产出。保存 key,下次状态不变就走 drawPixmap。
    _m_paintCacheKey = cacheKey;

    outerPainter->setRenderHint(QPainter::SmoothPixmapTransform);
    outerPainter->drawPixmap(bRect.topLeft(), _m_paintCache);
}

void CardItem::setFootnote(const QString &desc)
{
    // 文字超采样:_m_footnoteImage 改由 paintTextToQPixmap 产出 s 倍像素的图像;
    // paint() 用 drawImage(目标矩形, image) 绘制,目标矩形显式给定,s 倍像素在终端
    // 设备分辨率采样后保持清晰。
    // 缓存:paint() 会在 _m_showFootnote=false 时频繁调本函数(每帧每张牌),
    // 重生位图占 30%+ 帧时间。同文字直接返回,只有变化时才重做。
    if (desc == _m_lastFootnoteText && !_m_footnoteImage.isNull())
        return;
    _m_lastFootnoteText = desc;
    const IQSanComponentSkin::QSanShadowTextFont &font = G_COMMON_LAYOUT.m_cardFootnoteFont;
    QRect rect = G_COMMON_LAYOUT.m_cardFootnoteArea;
    rect.moveTopLeft(QPoint(0, 0));
    _m_footnoteImage = font.paintTextToQPixmap(rect.size(),
        (Qt::AlignmentFlag)((int)Qt::AlignHCenter | Qt::AlignBottom | Qt::TextWrapAnywhere), desc).toImage();
}

void CardItem::setYingbiannote(const QString &desc)
{
    // 文字超采样:同 setFootnote。缓存同理。
    if (desc == _m_lastYingbianText && !_m_yingbiannoteImage.isNull())
        return;
    _m_lastYingbianText = desc;
    const IQSanComponentSkin::QSanShadowTextFont &font = G_COMMON_LAYOUT.m_cardFootnoteFont;
    QRect rect = G_COMMON_LAYOUT.m_cardYingbianArea;
    rect.moveTopLeft(QPoint(0, 0));
    _m_yingbiannoteImage = font.paintTextToQPixmap(rect.size(),
        (Qt::AlignmentFlag)((int)Qt::AlignHCenter | Qt::AlignBottom | Qt::TextWrapAnywhere), desc).toImage();
}