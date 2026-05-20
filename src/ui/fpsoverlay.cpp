#include "fpsoverlay.h"
#include "fpscounter.h"

FpsOverlay::FpsOverlay(QWidget *parent)
    : QLabel(parent)
{
    setAttribute(Qt::WA_TransparentForMouseEvents);  // 不挡点击,鼠标穿透
    setStyleSheet(
        "background-color: rgba(0, 0, 0, 90);"  // 半透明深底,不挡画面
        "color: white;"
        "padding: 4px 8px;"
        "border-radius: 4px;"
        "font-family: 'Consolas', monospace;"
        "font-size: 12px;"
    );
    setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    setText("FPS: --");
    adjustSize();
    hide();

    connect(&m_timer, &QTimer::timeout, this, &FpsOverlay::refresh);
    m_timer.setInterval(500);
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
    // 三档:realtime(0.5s) / 5s / 历史。保留 1 位小数,够看。
    setText(QString("FPS  实时 %1  | 5s %2  | 历史 %3")
        .arg(c->realtimeFps(),   5, 'f', 1)
        .arg(c->fiveSecondFps(), 5, 'f', 1)
        .arg(c->historicalFps(), 5, 'f', 1));
    reposition();   // 文本宽度可能变化,重新贴左上角
}
