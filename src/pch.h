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

// Qt 5.14 compatibility: Include algorithm for std::sort and std::stable_sort
#include <algorithm>

#ifndef Q_OS_WINRT
#ifndef QSAN_TRAINER_BUILD
#include <QtQml>
#endif
#endif

#ifdef AUDIO_SUPPORT
#include <fmod.hpp>
#endif

#endif

#endif // PCH_H
