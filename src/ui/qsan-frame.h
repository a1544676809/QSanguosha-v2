#ifndef _QSAN_FRAME_H
#define _QSAN_FRAME_H

#include "qsan-selectable-item.h"
#include <QMarginsF>

class QPainter;
class QRectF;

// 游戏内「框」的统一矢量边框 —— 高度还原老提示框 image/system/tip.png 的观感:
// 半透明深色面板 + 暖米黄三线立体描边 + 四角小三角,直角矩形。观星框 / 五谷丰登框 /
// 1v1 武将列 / 选将盘共用同一套规格,4K 下矢量绘制不糊。
// 设计见 docs/specs/2026-05-18-unified-vector-frame-design.md。
namespace QSanFrame
{
    // —— 统一规格(框本地坐标像素)——
    const int kBorder = 9;    // 边框带厚度:描边 + 到内容区的呼吸留白
    const int kTitleH = 30;   // 标题文字区高度(有标题时)
    const int kPad    = 14;   // 边框内沿到内容区的留白

    // 在 outer 矩形内画提示框风格边框:半透明深色面板 + 米黄三线描边 + 四角小三角
    //  + 可选顶部主标题(暖黄大字)与副标题(浅色小字)。
    void paintFrame(QPainter *painter, const QRectF &outer, const QString &title = QString(),
                    const QString &subtitle = QString());

    // 在 slot 矩形内画一个空卡槽占位:半透明深色格 + 淡米黄描边 + 可选居中标签。
    void paintSlot(QPainter *painter, const QRectF &slot, const QString &label = QString());

    // 外框到内容区的内缩量;hasTitle 为真时上边额外加 kTitleH。
    QMarginsF contentMargins(bool hasTitle);
}

// 一个「会自己画提示框风格边框的方块」。供本身只是一张框背景图的场景(选将盘)使用。
class QSanFrameItem : public QSanSelectableItem
{
    Q_OBJECT

public:
    // outerSize 为整框尺寸;centerAsOrigin 时以中心为原点(同选将盘原 QSanSelectableItem 用法)。
    QSanFrameItem(const QSizeF &outerSize, const QString &title = QString(),
                  bool centerAsOrigin = true);
    void resizeFrame(const QSizeF &outerSize);
    void setFrameTitle(const QString &title);

    virtual void paint(QPainter *painter, const QStyleOptionGraphicsItem *option,
                       QWidget *widget);

private:
    void applyGeometry();
    QString m_title;
    bool m_centerAsOrigin;
};

#endif
