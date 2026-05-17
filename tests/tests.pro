QT       += core testlib
QT       -= gui

CONFIG   += console c++11
CONFIG   -= app_bundle

TARGET    = tst_general_version
TEMPLATE  = app

INCLUDEPATH += ../src/core

SOURCES  += tst_general_version.cpp \
            ../src/core/general-version.cpp

HEADERS  += ../src/core/general-version.h
