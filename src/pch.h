#ifndef PCH_H
#define PCH_H

#ifdef _MSC_VER
#pragma execution_character_set("utf-8")
#endif

//#define LOGNETWORK

// QSAN_TRAINER_BUILD:headless 训练器(qsanguosha-trainer)构建。
// 引擎层只需 QtCore+QtGui;QtWidgets/QtQml/freetype 等 GUI 重型依赖仅主 exe 需要。
// 主 exe 不定义该宏,以下分支行为与历史一致。

#ifndef QSAN_TRAINER_BUILD
#ifndef ANDROID
#include <ft2build.h>
#endif
#endif

#ifdef __cplusplus

#ifdef QSAN_TRAINER_BUILD
#include <QtGui>
#else
#include <QtWidgets>
#endif

// 引擎层(nativesocket / qtupnpportmapping 等)用 QTcpServer/QTcpSocket 等,
// 这些头不自带 QtNetwork include,靠 PCH 提供。主 exe 历史上经 QtWidgets 间接
// 拿到;trainer 走 QtGui 分支拿不到,故这里显式引入,两个构建一致。
#include <QtNetwork>

#include <algorithm>

#ifndef QSAN_TRAINER_BUILD
#include <QtQml>
#endif

// QRegExp / QTextCodec / QLinkedList 在 Qt6 迁到 core5compat,不再由 <QtCore>/
// <QtWidgets> 伞头自动带入,集中放这里供各处零改动使用。
#include <QRegExp>
#include <QTextCodec>
#include <QLinkedList>

// qrand()/qsrand() 在 Qt6 删了,项目里数百处调用,集中补等价实现 ——
// 底层换 QRandomGenerator(线程安全、自带种子)。
#include <QRandomGenerator>
#include <cstdlib> // RAND_MAX
// 自有 QRandomGenerator 实例:不能用 QRandomGenerator::global()——那是 process
// 单例、不允许 seed()(Qt6 内部走断言),且 seed 会被各路 Qt 内部代码意外覆写。
// 静态局部 + bool flag 保证首次 qrand() 前若无 qsrand,自动用系统熵播种。
inline QRandomGenerator &qsanRng()
{
    static QRandomGenerator g(*QRandomGenerator::system());
    return g;
}
inline int qrand() { return int(qsanRng().bounded(uint(RAND_MAX) + 1u)); }
// 基准模式下 BenchmarkSeed 才真生效;早先 qsrand 写成 noop 时所有
// qsrand(BenchmarkSeed) 都被悬空,同种子并行跑因 global() 自发系统熵走出 8 倍方差。
inline void qsrand(uint s) { qsanRng().seed(s); }

#ifdef AUDIO_SUPPORT
#include <fmod.hpp>
#endif

#endif

#endif // PCH_H
