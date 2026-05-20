#ifndef _PHASE_BANNER_H
#define _PHASE_BANNER_H

class QPainter;
class QRectF;

// 在 rect 内矢量绘制玩家阶段横幅:底为 play@2x.png 的 alpha 遮罩裁出的按阶段
// 填色渐变,字为隶书阶段名。phase 取 Player::Phase 枚举值(0=RoundStart .. 6=Finish),
// 越界或 rect 为空则不绘制。painter 需已开启 Antialiasing/SmoothPixmapTransform/
// TextAntialiasing 渲染提示。
void paintPhaseBanner(QPainter *painter, const QRectF &rect, int phase);

#endif
