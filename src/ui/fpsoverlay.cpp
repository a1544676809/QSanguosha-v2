#include "fpsoverlay.h"
#include "fpscounter.h"

FpsOverlay::FpsOverlay(QWidget *parent)
    : QLabel(parent)
{
    setAttribute(Qt::WA_TransparentForMouseEvents);  // 不挡点击,鼠标穿透
    setStyleSheet(
        "background-color: rgba(0, 0, 0, 160);"
        "color: rgb(255, 220, 90);"
        "padding: 6px 10px;"
        "border-radius: 4px;"
        "font-family: 'Consolas', monospace;"
        "font-size: 12px;"
    );
    setAlignment(Qt::AlignLeft | Qt::AlignTop);
    setTextInteractionFlags(Qt::NoTextInteraction);
    setText("FPS: --");
    adjustSize();
    hide();

    // 1s 一拍 —— 分项 paint 计数都按「每秒」展示,与刷新节奏一致避免数字抖动。
    connect(&m_timer, &QTimer::timeout, this, &FpsOverlay::refresh);
    m_timer.setInterval(1000);
}

void FpsOverlay::setActive(bool on)
{
    if (on) {
        FpsCounter::instance()->reset();
        m_timer.start();
        refresh();   // 立刻刷一次,免得开启后还得等 0.5s 才出数
        show();
        raise();
        reposition();
    } else {
        m_timer.stop();
        hide();
    }
}

void FpsOverlay::reposition()
{
    if (!parentWidget()) return;
    adjustSize();
    const int margin = 8;
    move(margin, margin);  // 左上角
}

void FpsOverlay::refresh()
{
    FpsCounter *c = FpsCounter::instance();
    // 每秒一拍读取分项计数并清零(exchange(0))。
    const int nText      = FpsCounters::paintQSanTextButton.exchange(0);
    const int nSkillBtn  = FpsCounters::paintQSanInvokeSkillButton.exchange(0);
    const int nFrame     = FpsCounters::paintQSanFrame.exchange(0);
    const int nBanner    = FpsCounters::paintPhaseBanner.exchange(0);
    const int nMaga      = FpsCounters::paintMagatamas.exchange(0);
    const int nCard      = FpsCounters::paintCardItem.exchange(0);
    const int nRole      = FpsCounters::paintRoleSeal.exchange(0);
    const int nTotal     = FpsCounters::paintTotalInstrumented.exchange(0);
    const double msText  = FpsCounters::nsQSanTextButton.exchange(0)        / 1.0e6;
    const double msSkill = FpsCounters::nsQSanInvokeSkillButton.exchange(0) / 1.0e6;
    const double msFrame = FpsCounters::nsQSanFrame.exchange(0)             / 1.0e6;
    const double msBan   = FpsCounters::nsPhaseBanner.exchange(0)           / 1.0e6;
    const double msMaga  = FpsCounters::nsMagatamas.exchange(0)             / 1.0e6;
    const double msCard  = FpsCounters::nsCardItem.exchange(0)              / 1.0e6;
    const double msRole  = FpsCounters::nsRoleSeal.exchange(0)              / 1.0e6;
    const double msView  = FpsCounters::nsViewPaintTotal.exchange(0)        / 1.0e6;

    auto row = [](const char *name, int n, double ms) {
        return QString("%1: %2/s   %3 ms/s")
            .arg(QString::fromLatin1(name), -22)
            .arg(n, 4)
            .arg(ms, 7, 'f', 1);
    };

    const double rtFps = c->realtimeFps();
    setText(QString(
            "FPS  live %1  | 5s %2  | avg %3\n"
            "ALL view paint: %4 ms/s   (paint/frame: %5 ms)\n"
            "%6\n%7\n%8\n%9\n%10\n%11\n%12\n"
            "TOTAL instrumented paints/s: %13")
        .arg(rtFps,                5, 'f', 1)
        .arg(c->fiveSecondFps(),   5, 'f', 1)
        .arg(c->historicalFps(),   5, 'f', 1)
        .arg(msView,               0, 'f', 1)
        .arg(rtFps > 0 ? msView / rtFps : 0, 0, 'f', 1)
        .arg(row("QSanTextButton",        nText,     msText))
        .arg(row("QSanInvokeSkillButton", nSkillBtn, msSkill))
        .arg(row("QSanFrame",             nFrame,    msFrame))
        .arg(row("PhaseBanner",           nBanner,   msBan))
        .arg(row("Magatamas",             nMaga,     msMaga))
        .arg(row("CardItem",              nCard,     msCard))
        .arg(row("RoleSeal",              nRole,     msRole))
        .arg(nTotal));
    reposition();   // 文本宽度/行数可能变化,重新贴左上角
}
