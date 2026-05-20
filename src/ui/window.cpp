#include "window.h"
#include "settings.h"
#include "button.h"
#include <QPainter>
#include <QGuiApplication>
#include <QScreen>

namespace {
    // 提示框文字字号收缩量:显示缩放倍率 ≥ 1.25x 时字体小 2px,否则不变。
    int promptFontShrink()
    {
        qreal ratio = 1.0;
        if (QGuiApplication::primaryScreen() != nullptr)
            ratio = QGuiApplication::primaryScreen()->devicePixelRatio();
        return (ratio >= 1.25) ? 2 : 0;
    }

    // 1:1 矢量还原 image/system/tip.png:外层黑色柔光晕(5px,alpha 7→71)+
    // 半透明近黑面板(8,9,4,α≈117)+ 深/暖金/深三线立体描边。像素值逐点采样自原图。
    // 矢量绘制,4K 下不再因位图九宫格拉伸采样而发糊。
    void paintTipFrame(QPainter *p, const QRectF &rect)
    {
        p->save();
        p->setRenderHint(QPainter::Antialiasing, false);   // 直角细线,关 AA 保锐利
        p->setBrush(Qt::NoBrush);

        // 外层柔和黑色光晕:5px,alpha 由外到内 7→71
        static const int haloA[5] = { 7, 22, 43, 64, 71 };
        for (int i = 0; i < 5; ++i) {
            p->setPen(QPen(QColor(0, 0, 0, haloA[i]), 1.0));
            p->drawRect(rect.adjusted(i + 0.5, i + 0.5, -i - 0.5, -i - 0.5));
        }

        // 半透明近黑面板
        p->fillRect(rect.adjusted(5, 5, -5, -5), QColor(8, 9, 4, 117));

        // 三线立体描边:深 / 暖金 / 深
        p->setPen(QPen(QColor(5, 3, 2, 152), 1.0));
        p->drawRect(rect.adjusted(5.5, 5.5, -5.5, -5.5));
        p->setPen(QPen(QColor(166, 150, 122, 152), 1.0));
        p->drawRect(rect.adjusted(6.5, 6.5, -6.5, -6.5));
        p->setPen(QPen(QColor(8, 6, 5, 152), 1.0));
        p->drawRect(rect.adjusted(7.5, 7.5, -7.5, -7.5));

        p->restore();
    }
}

Window::Window(const QString &title, const QSizeF &size, const QString &path)
    : size(size), keep_when_disappear(false), outimg(nullptr), bg(nullptr)
{
    setFlags(ItemIsMovable);

    // 提示框(未指定背景图、且宽>高)改走矢量绘制 —— 1:1 还原 tip.png,4K 下不糊。
    // 指定了背景图(如 pindian.png)或竖向窗口(about.png)仍走九宫格位图。
    if (!path.isEmpty())
        bg = new QPixmap(path);
    else if (size.width() <= size.height())
        bg = new QPixmap("image/system/about.png");

    if (bg)
        buildBackground();

    scaleTransform = new QGraphicsScale(this);
    scaleTransform->setXScale(1.05);
    scaleTransform->setYScale(0.95);
    scaleTransform->setOrigin(QVector3D(boundingRect().width() / 2, boundingRect().height() / 2, 0));

    QList<QGraphicsTransform *> transforms;
    transforms << scaleTransform;
    setTransformations(transforms);

    setOpacity(0.0);

    titleItem = new QGraphicsTextItem(this);
    setTitle(title);
}

Window::~Window()
{
    delete bg;
    delete outimg;
}

// 用九宫格(四角不拉伸、四边与中心拉伸)方式把背景图缩放到当前窗口尺寸。
void Window::buildBackground()
{
    QImage bgimg = bg->toImage();
    delete outimg;
    outimg = new QImage(size.toSize(), QImage::Format_ARGB32);

    qreal pad = 10;

    int w = bgimg.width(), h = bgimg.height();
    int tw = outimg->width(), th = outimg->height();

    qreal xc = (w - 2 * pad) / (tw - 2 * pad), yc = (h - 2 * pad) / (th - 2 * pad);

    for (int i = 0; i < tw; i++) {
        for (int j = 0; j < th; j++) {
            int x = i, y = j;

            if (x >= pad && x <= (tw - pad))
                x = pad + (x - pad) * xc;
            else if (x >= (tw - pad))
                x = w - (tw - x);

            if (y >= pad && y <= (th - pad))
                y = pad + (y - pad) * yc;
            else if (y >= (th - pad))
                y = h - (th - y);

            QRgb rgb = bgimg.pixel(x, y);
            outimg->setPixel(i, j, rgb);
        }
    }
}

void Window::resizeContent(const QSizeF &newSize)
{
    if (newSize == size) return;
    prepareGeometryChange();
    size = newSize;
    if (bg) buildBackground();   // 矢量提示框无需重建位图,改尺寸即重画
    // 缩放动画的原点跟随新尺寸,保持从中心弹出。
    scaleTransform->setOrigin(QVector3D(size.width() / 2, size.height() / 2, 0));
}

void Window::addContent(const QString &content)
{
    QGraphicsTextItem *content_item = new QGraphicsTextItem(this);
    content_item->moveBy(15, 40);
    content_item->setHtml(content);
    content_item->setDefaultTextColor(Qt::white);
    content_item->setTextWidth(size.width() - 30);

    QFont font;
	font.setBold(true);
	font.setPointSize(10 - promptFontShrink());
    content_item->setFont(font);
}

Button *Window::addCloseButton(const QString &label)
{
    Button *ok_button = new Button(label, 0.6);
    QFont font = Config.TinyFont;
    font.setBold(true);
    ok_button->setFont(font);
    ok_button->setParentItem(this);

    qreal x = size.width() - ok_button->boundingRect().width() - 25;
    qreal y = size.height() - ok_button->boundingRect().height() - 25;
    ok_button->setPos(x, y);

    connect(ok_button, SIGNAL(clicked()), this, SLOT(disappear()));
    return ok_button;
}

void Window::shift(int pos_x, int pos_y)
{
    resetTransform();
    setTransform(QTransform::fromTranslate((pos_x-size.width())/1.5, (pos_y-size.height())/1.5), true);
}

void Window::keepWhenDisappear()
{
    keep_when_disappear = true;
}

QRectF Window::boundingRect() const
{
    return QRectF(QPointF(), size);
}

void Window::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *)
{
    QRectF window_rect = boundingRect();

    painter->setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);
    if (!bg)
        paintTipFrame(painter, window_rect);   // 矢量提示框
    else
        painter->drawImage(window_rect, *outimg);
}

void Window::appear()
{
    QPropertyAnimation *scale_x = new QPropertyAnimation(scaleTransform, "xScale");
    QPropertyAnimation *scale_y = new QPropertyAnimation(scaleTransform, "yScale");
    QPropertyAnimation *opacity = new QPropertyAnimation(this, "opacity");
    QParallelAnimationGroup *group = new QParallelAnimationGroup();

    scale_x->setEndValue(1);
    scale_y->setEndValue(1);
    opacity->setEndValue(1.0);
    group->addAnimation(scale_x);
    group->addAnimation(scale_y);
    group->addAnimation(opacity);

    group->start(QAbstractAnimation::DeleteWhenStopped);
}

void Window::disappear()
{
    QPropertyAnimation *scale_x = new QPropertyAnimation(scaleTransform, "xScale");
    QPropertyAnimation *scale_y = new QPropertyAnimation(scaleTransform, "yScale");
    QPropertyAnimation *opacity = new QPropertyAnimation(this, "opacity");
    QParallelAnimationGroup *group = new QParallelAnimationGroup();

    scale_x->setEndValue(1.05);
    scale_y->setEndValue(0.95);
    opacity->setEndValue(0.0);
    group->addAnimation(scale_x);
    group->addAnimation(scale_y);
    group->addAnimation(opacity);

    group->start(QAbstractAnimation::DeleteWhenStopped);

    if (!keep_when_disappear)
        connect(group, SIGNAL(finished()), this, SLOT(deleteLater()));
}

void Window::setTitle(const QString &title)
{
    QString style;
    style.append(QString("font-size:%1pt; ").arg(18 - promptFontShrink()));
    style.append("color:#77c379; ");
    style.append(QString("font-family: %1").arg(Config.SmallFont.family()));

    titleItem->setHtml(QString("<h style=\"%1\">%2</h>").arg(style).arg(title));
    titleItem->setPos(size.width() / 2 - titleItem->boundingRect().width() / 2, 0);
}