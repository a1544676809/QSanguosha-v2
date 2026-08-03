#include "qsan-frame.h"
#include "skin-bank.h"
#include "fpscounter.h"

#include <QPainter>
#include <QPolygonF>

namespace {
    // —— 提示框观感配色(像素采样自 image/system/tip.png)——
    // 面板近黑、约 46% 不透明;描边是「深 / 暖米黄 / 深」三线立体感,直角矩形。
    const QColor kPanelFill(  8,   9,   4, 198);  // 深色面板:这几个框都带卡牌,面板调实些
    const QColor kEdgeGold (166, 150, 122, 220);  // 主描边:暖米黄
    const QColor kEdgeDark (  5,   3,   2, 150);  // 描边内外侧深线
    const QColor kEdgeHalo (  0,   0,   0,  70);  // 最外柔和暗边
    const QColor kTitleInk (232, 210, 150);       // 主标题文字:暖黄
    const QColor kSubInk   (206, 198, 178);       // 副标题文字:浅暖灰
    const QColor kSlotFill (  0,   0,   0,  90);  // 空卡槽:半透明深色
    const QColor kSlotEdge (166, 150, 122,  90);  // 空卡槽描边:淡米黄
    const QColor kSlotInk  (170, 162, 140);       // 卡槽标签字

    QFont uiFont(int pixelSize, bool bold)
    {
        QFont f;
        // 项目 UI 文字统一微软雅黑(见 commit ec83b092)。
        QStringList frameFonts = QStringList() << QStringLiteral("微软雅黑")
                                               << QStringLiteral("Microsoft YaHei");
#ifdef ANDROID
        QString frameFamily = androidResolveFontFamily(frameFonts);
        if (!frameFamily.isEmpty())
            f.setFamily(frameFamily);
        else
#endif
            f.setFamilies(frameFonts);
        f.setPixelSize(pixelSize);
        f.setBold(bold);
        return f;
    }
}

void QSanFrame::paintFrame(QPainter *p, const QRectF &outer, const QString &title,
                           const QString &subtitle)
{
    FpsCounters::paintQSanFrame.fetch_add(1, std::memory_order_relaxed);
    FpsCounters::paintTotalInstrumented.fetch_add(1, std::memory_order_relaxed);
    FpsPaintTimer _fpst(FpsCounters::nsQSanFrame);
    using namespace QSanFrame;
    p->save();
    p->setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);

    // 半透明深色面板(直角矩形,还原 tip.png:近黑、约 46% 不透明)。
    p->fillRect(outer, kPanelFill);

    p->setBrush(Qt::NoBrush);

    // 立体描边:外柔暗边 + 深 / 米黄 / 深 三线。+0.5 偏移让 1px 细线落在像素上不发虚。
    const QRectF r = outer.adjusted(0.5, 0.5, -0.5, -0.5);
    p->setPen(QPen(kEdgeHalo, 1.0));
    p->drawRect(r);
    p->setPen(QPen(kEdgeDark, 1.0));
    p->drawRect(r.adjusted(2, 2, -2, -2));
    p->setPen(QPen(kEdgeGold, 1.0));
    p->drawRect(r.adjusted(3, 3, -3, -3));
    p->setPen(QPen(kEdgeDark, 1.0));
    p->drawRect(r.adjusted(4, 4, -4, -4));

    // 四角小三角(米黄)—— 还原 tip.png 角部装饰,直角顶点贴米黄主线那一圈。
    const qreal cs = 7.0;     // 三角直角边长
    const qreal in = 3.5;     // 顶点到外框的内移量
    const qreal l = outer.left() + in,   rt = outer.right() - in;
    const qreal t = outer.top() + in,    bt = outer.bottom() - in;
    p->setPen(Qt::NoPen);
    p->setBrush(kEdgeGold);
    p->drawPolygon(QPolygonF() << QPointF(l, t)   << QPointF(l + cs, t)   << QPointF(l, t + cs));
    p->drawPolygon(QPolygonF() << QPointF(rt, t)  << QPointF(rt - cs, t)  << QPointF(rt, t + cs));
    p->drawPolygon(QPolygonF() << QPointF(l, bt)  << QPointF(l + cs, bt)  << QPointF(l, bt - cs));
    p->drawPolygon(QPolygonF() << QPointF(rt, bt) << QPointF(rt - cs, bt) << QPointF(rt, bt - cs));
    p->setBrush(Qt::NoBrush);

    // 标题:框内顶部居中,无分隔栏(tip.png 风格)。主标题暖黄大字,副标题浅色小字。
    qreal ty = outer.top() + kBorder;
    if (!title.isEmpty()) {
        p->setFont(uiFont(18, true));
        p->setPen(kTitleInk);
        p->drawText(QRectF(outer.left(), ty, outer.width(), 28), Qt::AlignCenter, title);
        ty += 28;
    }
    if (!subtitle.isEmpty()) {
        p->setFont(uiFont(13, false));
        p->setPen(kSubInk);
        p->drawText(QRectF(outer.left() + kPad, ty, outer.width() - kPad * 2, 22),
                    Qt::AlignHCenter | Qt::AlignTop, subtitle);
    }

    p->restore();
}

void QSanFrame::paintSlot(QPainter *p, const QRectF &slot, const QString &label)
{
    p->save();
    p->setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);

    // 半透明深色格 + 淡米黄细描边,直角(与整体提示框风格一致)。
    p->fillRect(slot, kSlotFill);
    p->setBrush(Qt::NoBrush);
    p->setPen(QPen(kSlotEdge, 1.0));
    p->drawRect(slot.adjusted(0.5, 0.5, -0.5, -0.5));

    if (!label.isEmpty()) {
        p->setFont(uiFont(11, false));
        p->setPen(kSlotInk);
        p->drawText(slot, Qt::AlignCenter, label);
    }

    p->restore();
}

QMarginsF QSanFrame::contentMargins(bool hasTitle)
{
    const qreal inset = kBorder + kPad;
    return QMarginsF(inset, inset + (hasTitle ? kTitleH : 0), inset, inset);
}

QSanFrameItem::QSanFrameItem(const QSizeF &outerSize, const QString &title, bool centerAsOrigin)
    : m_title(title), m_centerAsOrigin(centerAsOrigin)
{
    _m_width = qRound(outerSize.width());
    _m_height = qRound(outerSize.height());
    applyGeometry();
}

void QSanFrameItem::applyGeometry()
{
    prepareGeometryChange();
    resetTransform();
    if (m_centerAsOrigin)
        setTransform(QTransform::fromTranslate(-_m_width / 2.0, -_m_height / 2.0));
    update();
}

void QSanFrameItem::resizeFrame(const QSizeF &outerSize)
{
    _m_width = qRound(outerSize.width());
    _m_height = qRound(outerSize.height());
    applyGeometry();
}

void QSanFrameItem::setFrameTitle(const QString &title)
{
    m_title = title;
    update();
}

void QSanFrameItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *)
{
    QSanFrame::paintFrame(painter, QRectF(0, 0, _m_width, _m_height), m_title);
}
