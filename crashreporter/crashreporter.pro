TEMPLATE = app
TARGET = crashreporter
CONFIG += release
CONFIG -= qt

# 纯 Win32,不依赖 Qt
DEFINES += UNICODE _UNICODE

SOURCES += main.cpp \
    third_party/miniz/miniz.c

HEADERS += third_party/miniz/miniz.h

RC_FILE += crashreporter.rc

LIBS += -lcomctl32 -lshell32 -lole32

# 窗口子系统(崩溃时不弹控制台窗口)+ -municode 让入口走 wWinMain
QMAKE_LFLAGS += -mwindows -municode

# 输出到与主程序构建目录同级,便于部署脚本拷贝
DESTDIR = $$PWD/bin
