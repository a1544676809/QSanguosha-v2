# qsanguosha-trainer —— NN 训练器(独立 sibling exe)
# 玩家不需要;contributor 自行 `cd trainer && qmake && make` 构建。
# 见 docs/specs/2026-05-15-trainer-design.md §3.2

TARGET = qsanguosha-trainer
TEMPLATE = app

# 仅控制台程序:不链 QtWidgets / qml / quick。
QT = core gui network sql
# Qt6:引擎层用到的 QRegExp / QTextCodec 等迁到 core5compat 兼容模块
greaterThan(QT_MAJOR_VERSION, 5): QT += core5compat
CONFIG += console c++11
CONFIG -= app_bundle
CONFIG += lua          # 引擎层需要内嵌 Lua(AI 桥接)
CONFIG -= flat

# 共享引擎层文件清单。engine.pri 内部用 $$PWD 锚定自身目录,
# 故无论被仓库根的 QSanguosha.pro 还是 trainer/ 子目录的 trainer.pro include
# 都能正确解析 src/... 路径。
include($$PWD/../engine.pri)

DEFINES += WIN32 GPP
# 告知 src/pch.h 走 headless 分支(QtGui 而非 QtWidgets,不拉 QtQml/freetype)。
DEFINES += QSAN_TRAINER_BUILD

# 引擎层头文件(banpair.h 等)不自带 Qt include,依赖强制包含的 pch.h
# 提供 QPair/QString 等类型。trainer 同样强制包含 pch.h——经 QSAN_TRAINER_BUILD
# 走 QtGui 分支,不引入 QtWidgets。
CONFIG += precompile_header
PRECOMPILED_HEADER = $$PWD/../src/pch.h
DEFINES += USING_PCH

win32: LIBS += -lwinhttp
win32-g++{
	contains(QT_ARCH, x86_64) {
		LIBS += -L"$$PWD/../lib/win/MinGW64"
	} else {
		LIBS += -L"$$PWD/../lib/win/MinGW"
	}
	# crash handler:引擎层 recorder.cpp 引用其符号,必须编入。
	# 与 QSanguosha.pro 一致:Debug 走空实现,Release 才启用真实逻辑。
	# crashhandler.cpp 编译期需要 build id(git short hash);
	# 与 QSanguosha.pro 的 QSG_BUILD_ID 注入保持一致,否则 trainer 编不过。
	QSG_BUILDID = $$system(git rev-parse --short HEAD)
	isEmpty(QSG_BUILDID): QSG_BUILDID = unknown
	DEFINES += QSG_BUILD_ID=\\\"$$QSG_BUILDID\\\"
	SOURCES += $$PWD/../src/util/crashhandler.cpp
	HEADERS += $$PWD/../src/util/crashhandler.h
	CONFIG(release, debug|release) {
		DEFINES += QSG_CRASH_HANDLER
		LIBS += -ldbghelp -lgdi32
	}
}

SOURCES += $$PWD/main.cpp

DESTDIR     = $$PWD/build
OBJECTS_DIR = $$PWD/build/obj
MOC_DIR     = $$PWD/build/moc
RCC_DIR     = $$PWD/build/rcc
