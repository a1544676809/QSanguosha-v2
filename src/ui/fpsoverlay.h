#ifndef _FPS_OVERLAY_H
#define _FPS_OVERLAY_H

// FPS 显示浮窗。挂在主视图 widget 上的 QLabel,半透明深底白字,
// 右上角对齐;QTimer 500 ms 拉一次 FpsCounter 数据刷新文本。
//
// 由 Settings::EnableFPSDisplay 控制可见性 —— ConfigDialog 改开关时由
// MainWindow 切换 show/hide。关闭状态下定时器停摆,无任何开销。

#include <QLabel>
#include <QTimer>

class FpsOverlay : public QLabel
{
    Q_OBJECT

public:
    explicit FpsOverlay(QWidget *parent);

    // 开关:打开同时 FpsCounter::reset(),让历史平均从打开点重新计起。
    void setActive(bool on);

    // 父 widget 大小变化时由 MainWindow 调用,让浮窗保持贴在右上角。
    void reposition();

private slots:
    void refresh();

private:
    QTimer m_timer;
};

#endif // _FPS_OVERLAY_H
