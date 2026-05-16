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
    // hover「鼓一下」只是把卡牌整体缩放,不需要逐像素加工。给画笔加一个绕卡牌
    // 中心的缩放变换后直接 drawSource(),避开离屏 QPixmap —— 后者在远程桌面下
    // 跟随屏幕的无 alpha 像素格式,会把卡牌周围的透明区烤成黑框。
    qreal scale = (-qAbs(index - 50) + 50) / 1000.0;
    scale = 0.1 - scale;
    const qreal factor = 1.2 - 2.0 * scale;   // index 0 → 1.0 原大;index 40 → 1.08 放大 8%

    const QPointF c = sourceBoundingRect().center();
    painter->save();
    painter->setRenderHint(QPainter::SmoothPixmapTransform);
    painter->translate(c);
    painter->scale(factor, factor);
    painter->translate(-c);
    drawSource(painter);
    painter->restore();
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
    qreal scale = 0.05;
    QRectF rect(sourceRect);
    rect.adjust(-sourceRect.width() * scale,
        -sourceRect.height() * scale,
        sourceRect.width() * scale,
        sourceRect.height() * scale);
    return rect;
}

void SentbackEffect::draw(QPainter *painter)
{
    // 置后变灰要逐像素读卡牌成品像素算灰度,绕不开离屏渲染。但不能用 sourcePixmap()
    // —— 它返回的 QPixmap 跟随屏幕格式,远程桌面无 alpha 通道,透明区会变黑。改为
    // 自己把源渲染到固定 32 位带 alpha 的 QImage,再做灰度处理。
    const QRectF br = boundingRect();
    if (br.isEmpty()) return;

    QImage source(br.size().toSize(), QImage::Format_ARGB32);
    source.fill(Qt::transparent);
    {
        QPainter ip(&source);
        ip.translate(-br.topLeft());
        drawSource(&ip);
    }

    if (!grayed) {
        grayed = new QImage(source.size(), QImage::Format_ARGB32);

        int width = source.width();
        int height = source.height();

        for (int i = 0; i < width; ++i) {
            for (int j = 0; j < height; ++j) {
                QRgb col = source.pixel(i, j);
                int gray = qGray(col) >> 1;
                grayed->setPixel(i, j, qRgba(gray, gray, gray, qAlpha(col)));
            }
        }
    }

    painter->drawImage(br.topLeft(), source);
    painter->setOpacity((40 - qAbs(index - 40)) / 80.0);
    painter->drawImage(br.topLeft(), *grayed);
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
    // 渐入只调整整体透明度,不需要离屏 QPixmap。直接 drawSource() 避开远程桌面下
    // 无 alpha 像素格式把透明区烤成黑框的问题。
    painter->setOpacity(index / 40.0);
    drawSource(painter);
}

