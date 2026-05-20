#ifndef _FPS_COUNTER_H
#define _FPS_COUNTER_H

// FPS 计数器(全局单例)。每次主视图 paintEvent 调一次 tick(),按时间戳
// 滑窗算 0.5s / 5s / 累计三档帧率,UI 端通过对应 getter 读取并显示。
//
// 设计要点:
//   * 不挂任何 QObject 信号,UI 端自己用 QTimer 拉,避免高频 paintEvent
//     里再 emit 信号引入开销。
//   * 内部用 QMutex 保护时间戳队列,跨线程 tick / 读取安全。

#include <QObject>
#include <QElapsedTimer>
#include <QQueue>
#include <QMutex>

class FpsCounter : public QObject
{
    Q_OBJECT

public:
    static FpsCounter *instance();

    // 每帧调一次。开销:加一个 qint64 入队 + 必要时弹掉 5s 以前的旧时间戳。
    void tick();

    // 重置历史累计起点(切换开关时由 UI 端调用),让「历史平均」从零开始计。
    void reset();

    // 单位均为 fps;尚未启动 / 数据不足时返回 0。
    double realtimeFps() const;        // 最近 0.5s
    double fiveSecondFps() const;      // 最近 5s
    double historicalFps() const;      // 自上次 reset 起累计

private:
    FpsCounter();

    mutable QMutex m_mutex;
    QQueue<qint64> m_recentMs;          // 最近 5s 内的帧时间戳(QElapsedTimer 毫秒)
    QElapsedTimer m_clock;              // 给 m_recentMs 当时间基准
    qint64 m_historyStartMs = 0;        // 历史段起点(reset 时刷新)
    qint64 m_historyFrames = 0;         // 历史段累计帧数
};

#endif // _FPS_COUNTER_H
