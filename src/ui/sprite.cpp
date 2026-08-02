#include "sprite.h"

EffectAnimation::EffectAnimation()
    : QObject()
{
    effects.clear();
    registered.clear();
}

void EffectAnimation::fade(QGraphicsItem *map)
{
    QAnimatedEffect *effect = qobject_cast<QAnimatedEffect *>(map->graphicsEffect());
    if (effect) {
        effectOut(map);
        effect = registered.value(map);
        if (effect) effect->deleteLater();
        registered.insert(map, new FadeEffect(true, this));
        return;
    }

    map->show();
    FadeEffect *fade = new FadeEffect(true, this);
    map->setGraphicsEffect(fade);
    effects.insert(map, fade);
}

void EffectAnimation::emphasize(QGraphicsItem *map, bool stay)
{
    QAnimatedEffect *effect = qobject_cast<QAnimatedEffect *>(map->graphicsEffect());
    if (effect) {
        effectOut(map);
        effect = registered.value(map);
        if (effect) effect->deleteLater();
        registered.insert(map, new EmphasizeEffect(stay, this));
        return;
    }

    EmphasizeEffect *emphasize = new EmphasizeEffect(stay, this);
    map->setGraphicsEffect(emphasize);
    effects.insert(map, emphasize);
}

void EffectAnimation::sendBack(QGraphicsItem *map)
{
    QAnimatedEffect *effect = qobject_cast<QAnimatedEffect *>(map->graphicsEffect());
    if (effect) {
        effectOut(map);
        effect = registered.value(map);
        if (effect) effect->deleteLater();
        registered.insert(map, new SentbackEffect(true, this));
        return;
    }

    SentbackEffect *sendBack = new SentbackEffect(true, this);
    map->setGraphicsEffect(sendBack);
    effects.insert(map, sendBack);
}

void EffectAnimation::effectOut(QGraphicsItem *map)
{
    QAnimatedEffect *effect = qobject_cast<QAnimatedEffect *>(map->graphicsEffect());
    if (effect) {
        effect->setStay(false);
        connect(effect, SIGNAL(loop_finished()), this, SLOT(deleteEffect()));
    }

    effect = registered.value(map);
    if (effect) effect->deleteLater();
    registered.insert(map, nullptr);
}

void EffectAnimation::deleteEffect()
{
    QAnimatedEffect *effect = qobject_cast<QAnimatedEffect *>(sender());
    deleteEffect(effect);
}

void EffectAnimation::deleteEffect(QAnimatedEffect *effect)
{
    if (!effect) return;
    effect->deleteLater();
    QGraphicsItem *pix = effects.key(effect);
    if (pix) {
        QAnimatedEffect *effect = registered.value(pix);
        if (effect) effect->reset();
        pix->setGraphicsEffect(registered.value(pix));
        effects.insert(pix, registered.value(pix));
        registered.insert(pix, nullptr);
    }
}

EmphasizeEffect::EmphasizeEffect(bool stay, QObject *parent)
{
    this->setObjectName("emphasizer");
    this->setParent(parent);
    index = 0;
    this->stay = stay;
    QPropertyAnimation *anim = new QPropertyAnimation(this, "index");
    connect(anim, SIGNAL(valueChanged(QVariant)), this, SLOT(update()));
    anim->setEndValue(40);
    anim->setDuration((40 - index) * 5);
    anim->start(QAbstractAnimation::DeleteWhenStopped);
}

void EmphasizeEffect::draw(QPainter *painter)
{
    // hover 放大用 QGraphicsEffect 实现:先把卡牌栅格化成一张离屏图,再画回去。
    // 若用 Qt::LogicalCoordinates 取源图,源图只按卡牌「逻辑尺寸」栅格化,不含
    // FitView 把整个场景放大铺满窗口的那个倍率;之后这张图再被场景缩放放大
    // → 卡牌一 hover 就糊(@2x 高清图的清晰度在栅格化那步就被丢掉了)。
    // 改用 Qt::DeviceCoordinates:源图按最终设备分辨率(FitView 缩放 × DPR)
    // 栅格化,与卡牌静止时直接绘制一样清晰。代价是 draw() 须在设备坐标系作画,
    // 故把画笔的世界变换临时复位为单位矩阵(Qt 官方文档的标准做法)。
    QPoint offset;
    QPixmap pixmap = sourcePixmap(Qt::DeviceCoordinates, &offset);
    if (pixmap.isNull())
        return;

    qreal scale = (-qAbs(index - 50) + 50) / 1000.0;
    scale = 0.1 - scale;                   // 0.06 .. 0.1
    const qreal factor = 1.2 - 2 * scale;  // 1.0 .. 1.08,hover 时卡牌的放大系数

    // 源图含 boundingRectFor 留出的 10% 透明留白,绕中心等比放大即可:
    // 8% 的放大量远小于 20% 留白,不会被裁切。
    // sourcePixmap(Qt::DeviceCoordinates) 的 offset —— 实测在 QGraphicsItem 的
    // effect 渲染里返回的是「牌在视口内的逻辑坐标」(不含 OS dpr,尽管文档声称
    // DeviceCoordinates 是设备坐标)。pixmap 的 size() 则是物理像素、devicePixelRatio()
    // 是它的像素密度标记。
    // 清掉世界变换后 painter 走逻辑坐标,因此:
    //   - 定位:offset 本身就是逻辑坐标,直接用,不能再除 painter 的 dpr —— 否则
    //     高分屏下 dst 被画到 1/dpr 处,牌在原位消失、错位处冒出一张放大牌;
    //   - 定尺寸:pixmap 逻辑尺寸 = size() / pixmap.devicePixelRatio()。
    const qreal pixDpr = qMax(qreal(1.0), pixmap.devicePixelRatio());
    const qreal logW = pixmap.width() / pixDpr;
    const qreal logH = pixmap.height() / pixDpr;
    QRectF dst(0, 0, logW * factor, logH * factor);
    dst.moveCenter(QPointF(offset.x() + logW / 2.0,
                           offset.y() + logH / 2.0));

    const QTransform restore = painter->worldTransform();
    painter->setWorldTransform(QTransform());
    painter->setRenderHint(QPainter::SmoothPixmapTransform);
    painter->drawPixmap(dst, pixmap, QRectF(pixmap.rect()));
    painter->setWorldTransform(restore);
}

QRectF EmphasizeEffect::boundingRectFor(const QRectF &sourceRect) const
{
    qreal scale = 0.1;
    QRectF rect(sourceRect);
    rect.adjust(-sourceRect.width() * scale,
        -sourceRect.height() * scale,
        sourceRect.width() * scale,
        sourceRect.height() * scale);
    return rect;
}

void QAnimatedEffect::setStay(bool stay)
{
    this->stay = stay;
    if (!stay) {
        QPropertyAnimation *anim = new QPropertyAnimation(this, "index");
        anim->setEndValue(0);
        anim->setDuration(index * 5);

        connect(anim, SIGNAL(finished()), this, SLOT(deleteLater()));
        connect(anim, SIGNAL(valueChanged(QVariant)), this, SLOT(update()));
        anim->start(QAbstractAnimation::DeleteWhenStopped);
    }
}

SentbackEffect::SentbackEffect(bool stay, QObject *parent)
{
    grayed = nullptr;
    this->setObjectName("backsender");
    this->setParent(parent);
    index = 0;
    this->stay = stay;

    QPropertyAnimation *anim = new QPropertyAnimation(this, "index");
    connect(anim, SIGNAL(valueChanged(QVariant)), this, SLOT(update()));
    anim->setEndValue(40);
    anim->setDuration((40 - index) * 5);
    anim->start(QAbstractAnimation::DeleteWhenStopped);
}

SentbackEffect::~SentbackEffect()
{
    if (grayed) {
        delete grayed;
        grayed = nullptr;
    }
}

QRectF SentbackEffect::boundingRectFor(const QRectF &sourceRect) const
{
    // 不向外扩:原来的 5% 外扩会让灰雾溢出 photo 上沿、盖到名字带。
    return sourceRect;
}

void SentbackEffect::draw(QPainter *painter)
{
    // 用 DeviceCoordinates 直取设备像素 source,避开 LogicalCoordinates 在
    // HiDPI 下先逻辑栅格、drawPixmap 再上采样的模糊。代价:offset 与 pixmap
    // 都在设备坐标,需临时把 painter 的 transform 清成 identity 才能贴对。
    QPoint offset;
    QPixmap pixmap = sourcePixmap(Qt::DeviceCoordinates, &offset);

    if (!grayed) {
        grayed = new QImage(pixmap.size(), QImage::Format_ARGB32);
        grayed->setDevicePixelRatio(pixmap.devicePixelRatio());

        QImage image = pixmap.toImage();
        int width = image.width();
        int height = image.height();
        int gray;

        QRgb col;

        for (int i = 0; i < width; ++i) {
            for (int j = 0; j < height; ++j) {
                col = image.pixel(i, j);
                gray = qGray(col) >> 1;
                grayed->setPixel(i, j, qRgba(gray, gray, gray, qAlpha(col)));
            }
        }
    }

    painter->save();
    painter->setWorldTransform(QTransform());
    // 与 EmphasizeEffect 同理:offset 实测为逻辑坐标,直接定位;尺寸按 pixmap
    // 逻辑尺寸(size()/dpr)画 —— 否则高分屏下灰化层会偏移/放大 dpr 倍。
    const qreal pixDpr = qMax(qreal(1.0), pixmap.devicePixelRatio());
    const QPointF logicalOffset(offset.x(), offset.y());
    const QSizeF logicalSize(pixmap.width() / pixDpr, pixmap.height() / pixDpr);
    painter->drawPixmap(QRectF(logicalOffset, logicalSize), pixmap, QRectF(pixmap.rect()));
    painter->setOpacity((40 - qAbs(index - 40)) / 80.0);
    painter->drawImage(QRectF(logicalOffset, logicalSize), *grayed);
    painter->restore();
}

FadeEffect::FadeEffect(bool stay, QObject *parent)
{
    this->setObjectName("fader");
    this->setParent(parent);
    index = 0;
    this->stay = stay;

    QPropertyAnimation *anim = new QPropertyAnimation(this, "index");
    connect(anim, SIGNAL(valueChanged(QVariant)), this, SLOT(update()));
    anim->setEndValue(40);
    anim->setDuration((40 - index) * 5);
    anim->start(QAbstractAnimation::DeleteWhenStopped);
}

void FadeEffect::draw(QPainter *painter)
{
    QPoint offset;
    QPixmap pixmap = sourcePixmap(Qt::LogicalCoordinates, &offset);
    painter->setOpacity(index / 40.0);
    painter->drawPixmap(offset, pixmap);
}

