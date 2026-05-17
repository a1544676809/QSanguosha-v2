# qsanguosha-tests —— 单元测试工程(独立 sibling exe)
# 玩家不需要;contributor 自行 `cd tests && qmake && make` 构建。
# 见 docs/specs/2026-05-17-test-infrastructure-design.md

TARGET = qsanguosha-tests
TEMPLATE = app

# 控制台测试程序:引入 QtTest(testlib),不链 QtWidgets / qml / quick。
QT = core gui network sql testlib
# Qt6:引擎层用到的 QRegExp / QTextCodec 等迁到 core5compat 兼容模块
greaterThan(QT_MAJOR_VERSION, 5): QT += core5compat
CONFIG += console c++11
CONFIG -= app_bundle
CONFIG += lua          # 引擎层需要内嵌 Lua(AI 桥接)
CONFIG -= flat

# 共享引擎层文件清单。
include($$PWD/../engine.pri)

DEFINES += WIN32 GPP
# 告知 src/pch.h 走 headless 分支(QtGui 而非 QtWidgets)。
DEFINES += QSAN_TRAINER_BUILD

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
	# crashhandler.cpp 编译期需要 build id(git short hash);
	# 与 QSanguosha.pro / trainer.pro 的 QSG_BUILD_ID 注入保持一致。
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

SOURCES += $$PWD/test_skill_dialog_descriptor.cpp
# 武将版本线去重纯逻辑测试(general-version.cpp 已由 engine.pri 编入)。
SOURCES += $$PWD/tst_general_version.cpp
# 丈八蛇矛混色 → 杀颜色应为 Colorless(仁王盾不挡)的回归测试。
SOURCES += $$PWD/tst_spear_mixed_suit.cpp

DESTDIR     = $$PWD/build
OBJECTS_DIR = $$PWD/build/obj
MOC_DIR     = $$PWD/build/moc
RCC_DIR     = $$PWD/build/rcc
