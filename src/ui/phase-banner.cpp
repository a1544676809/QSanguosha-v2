#include "phase-banner.h"
#include "skin-bank.h"
#include "fpscounter.h"
#include <QColor>
#include <QFont>
#include <QLinearGradient>
#include <QPainter>
#include <QPixmap>
#include <QStringList>

void paintPhaseBanner(QPainter *painter, const QRectF &rect, int phase)
{
    FpsCounters::paintPhaseBanner.fetch_add(1, std::memory_order_relaxed);
    FpsCounters::paintTotalInstrumented.fetch_add(1, std::memory_order_relaxed);
    FpsPaintTimer _fpst(FpsCounters::nsPhaseBanner);
    if (phase < 0 || phase > 6 || rect.isEmpty())
        return;

    // 7 个阶段的底色(扫描各 image/system/phase/<阶段>@2x.png 体部得出)
    static const QColor phaseColor[7] = {
        QColor(196, 139,  85),  // RoundStart 回合开始
        QColor( 85, 183, 170),  // Start      准备阶段
        QColor(114, 130,  40),  // Judge      判定阶段
        QColor( 49,  74, 176),  // Draw       摸牌阶段
        QColor(120,  34, 192),  // Play       出牌阶段
        QColor(153,   0,   0),  // Discard    弃牌阶段
        QColor(112, 112, 112),  // Finish     结束阶段
    };
    static const QString phaseText[7] = {
        QCoreApplication::translate("PhaseBanner", "Turn start"), QCoreApplication::translate("PhaseBanner", "Prepare"),
        QCoreApplication::translate("PhaseBanner", "Judge"), QCoreApplication::translate("PhaseBanner", "Draw"),
        QCoreApplication::translate("PhaseBanner", "Play"), QCoreApplication::translate("PhaseBanner", "Discard"),
        QCoreApplication::translate("PhaseBanner", "Finish"),
    };
    // 共用形状遮罩:mask.png 的 alpha(7 个阶段横幅形状一致,只用 alpha 通道)。
    // 函数内静态,首次调用时(运行期,QApplication 已存在)加载一次。
    static const QPixmap mask(QStringLiteral("image/system/phase/mask.png"));

    painter->save();

    // --- 底:竖向渐变填满 rect,再用遮罩 alpha 裁出横幅形状 ---
    const QColor base = phaseColor[phase];
    QLinearGradient grad(rect.topLeft(), rect.bottomLeft());
    grad.setColorAt(0.0, base.lighter(122));
    grad.setColorAt(0.5, base);
    grad.setColorAt(1.0, base.darker(118));
    painter->setCompositionMode(QPainter::CompositionMode_SourceOver);
    painter->fillRect(rect, grad);
    // DestinationIn:保留已画的渐变 × 遮罩 alpha,遮罩 RGB 被忽略。
    painter->setCompositionMode(QPainter::CompositionMode_DestinationIn);
    if (!mask.isNull())
        painter->drawPixmap(rect, mask, QRectF(mask.rect()));

    // --- 字:隶书阶段名,居中,白字 ---
    painter->setCompositionMode(QPainter::CompositionMode_SourceOver);
    QFont font;
    QStringList phaseFonts = QStringList() << QStringLiteral("隶书")
                                           << QStringLiteral("华文隶书")
                                           << QStringLiteral("LiSu")
                                           << QStringLiteral("SimLi");
#ifdef ANDROID
    QString phaseFamily = androidResolveFontFamily(phaseFonts);
    if (!phaseFamily.isEmpty())
        font.setFamily(phaseFamily);
    else
#endif
        font.setFamilies(phaseFonts);
    font.setPixelSize(qMax(1, qRound(rect.height() * 0.95)));
    font.setBold(true);
    painter->setFont(font);
    painter->setPen(Qt::white);
    // 略上移:隶书在 AlignCenter 下视觉偏低,上抬一点更贴横幅彩带
    painter->drawText(rect.translated(0, -rect.height() * 0.05),
                      Qt::AlignCenter, phaseText[phase]);

    painter->restore();
}
