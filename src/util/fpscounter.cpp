#include "fpscounter.h"

#include <QMutexLocker>

namespace FpsCounters {
    std::atomic<int> paintQSanTextButton{0};
    std::atomic<int> paintQSanInvokeSkillButton{0};
    std::atomic<int> paintQSanFrame{0};
    std::atomic<int> paintPhaseBanner{0};
    std::atomic<int> paintMagatamas{0};
    std::atomic<int> paintCardItem{0};
    std::atomic<int> paintRoleSeal{0};
    std::atomic<int> paintTotalInstrumented{0};

    std::atomic<qint64> nsQSanTextButton{0};
    std::atomic<qint64> nsQSanInvokeSkillButton{0};
    std::atomic<qint64> nsQSanFrame{0};
    std::atomic<qint64> nsPhaseBanner{0};
    std::atomic<qint64> nsMagatamas{0};
    std::atomic<qint64> nsCardItem{0};
    std::atomic<qint64> nsRoleSeal{0};
    std::atomic<qint64> nsViewPaintTotal{0};
}

namespace {
    const qint64 WINDOW_MS = 5000;       // 5s 滑窗上限
    const qint64 REALTIME_MS = 500;      // 0.5s 实时窗口
}

FpsCounter *FpsCounter::instance()
{
    static FpsCounter inst;
    return &inst;
}

FpsCounter::FpsCounter()
{
    m_clock.start();
    m_historyStartMs = m_clock.elapsed();
}

void FpsCounter::tick()
{
    QMutexLocker locker(&m_mutex);
    qint64 now = m_clock.elapsed();
    m_recentMs.enqueue(now);
    while (!m_recentMs.isEmpty() && now - m_recentMs.head() > WINDOW_MS)
        m_recentMs.dequeue();
    ++m_historyFrames;
}

void FpsCounter::reset()
{
    QMutexLocker locker(&m_mutex);
    m_recentMs.clear();
    m_historyFrames = 0;
    m_historyStartMs = m_clock.elapsed();
}

double FpsCounter::realtimeFps() const
{
    QMutexLocker locker(&m_mutex);
    if (m_recentMs.isEmpty())
        return 0.0;
    qint64 now = m_clock.elapsed();
    qint64 cutoff = now - REALTIME_MS;
    // 反向数,直到撞到 cutoff 之前的那一帧。
    int count = 0;
    for (int i = m_recentMs.size() - 1; i >= 0; --i) {
        if (m_recentMs.at(i) < cutoff) break;
        ++count;
    }
    if (count == 0) return 0.0;
    return count * 1000.0 / REALTIME_MS;
}

double FpsCounter::fiveSecondFps() const
{
    QMutexLocker locker(&m_mutex);
    if (m_recentMs.size() < 2) return 0.0;
    qint64 span = m_recentMs.last() - m_recentMs.first();
    if (span <= 0) return 0.0;
    return (m_recentMs.size() - 1) * 1000.0 / span;
}

double FpsCounter::historicalFps() const
{
    QMutexLocker locker(&m_mutex);
    qint64 elapsed = m_clock.elapsed() - m_historyStartMs;
    if (elapsed <= 0 || m_historyFrames == 0) return 0.0;
    return m_historyFrames * 1000.0 / elapsed;
}
