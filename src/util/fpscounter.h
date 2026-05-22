#ifndef _FPS_COUNTER_H
#define _FPS_COUNTER_H

// FPS 计数器(全局单例)。每次主视图 paintEvent 调一次 tick(),按时间戳
// 滑窗算 0.5s / 5s / 累计三档帧率,UI 端通过对应 getter 读取并显示。
//
// 此外提供「按 paint 函数分类的次数 / 耗时」全局原子计数,FpsOverlay 读出来
// 显示每秒分项 paint 调用次数 + 累计耗时(ms/s),用来定位 paint 路径热点。
// 各分类 paint 函数(carditem / qsanbutton / qsan-frame / phase-banner /
// magatamas / rolecombobox)在自己的 paint 入口 fetch_add 增加计数;
// FpsOverlay::refresh 用 exchange(0) 每秒读一次。
//
// 设计要点:
//   * 不挂任何 QObject 信号,UI 端自己用 QTimer 拉,避免高频 paintEvent
//     里再 emit 信号引入开销。
//   * 内部用 QMutex 保护时间戳队列,跨线程 tick / 读取安全。
//   * 分项 paint counter 用 std::atomic,fetch_add(relaxed) 即可,无锁。

#include <QObject>
#include <QElapsedTimer>
#include <QQueue>
#include <QMutex>
#include <atomic>

// 各 paint 函数分类的原子计数:次数 + 累计耗时(纳秒)。FpsOverlay 一秒抓一次。
// 把热点函数都列在这,代价极低(每次 paint 一次 atomic fetch_add)。
namespace FpsCounters {
    extern std::atomic<int> paintQSanTextButton;
    extern std::atomic<int> paintQSanInvokeSkillButton;
    extern std::atomic<int> paintQSanFrame;
    extern std::atomic<int> paintPhaseBanner;
    extern std::atomic<int> paintMagatamas;
    extern std::atomic<int> paintCardItem;
    extern std::atomic<int> paintRoleSeal;
    extern std::atomic<int> paintTotalInstrumented;

    extern std::atomic<qint64> nsQSanTextButton;
    extern std::atomic<qint64> nsQSanInvokeSkillButton;
    extern std::atomic<qint64> nsQSanFrame;
    extern std::atomic<qint64> nsPhaseBanner;
    extern std::atomic<qint64> nsMagatamas;
    extern std::atomic<qint64> nsCardItem;
    extern std::atomic<qint64> nsRoleSeal;
    // 主视图 paintEvent 单次完整耗时累计,反映整张 scene 一秒被 paint 消耗多少 ms。
    extern std::atomic<qint64> nsViewPaintTotal;
}

// 给 paint 函数用的 RAII 计时器 —— 进作用域起表,析构时把纳秒累加到目标 atomic。
struct FpsPaintTimer
{
    QElapsedTimer t;
    std::atomic<qint64> &acc;
    explicit FpsPaintTimer(std::atomic<qint64> &a) : acc(a) { t.start(); }
    ~FpsPaintTimer() { acc.fetch_add(t.nsecsElapsed(), std::memory_order_relaxed); }
};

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
