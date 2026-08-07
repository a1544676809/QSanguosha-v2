# -------------------------------------------------
# Project created by QtCreator 2010-06-13T04:26:52
# Qt 6.11+ MinGW x64 only (Qt5 与 32 位支持已下线)
# -------------------------------------------------
TARGET = QSanguosha

QT += widgets quickwidgets sql network core gui qml quick
QT += qmlmodels

# QRegExp / QTextCodec / QLinkedList 用 core5compat 兼容模块
QT += core5compat

# Android:Qt6 把 QtAndroidExtras 合并进 QtCore(QJniObject 等),无需再 QT += androidextras。

TEMPLATE = app
CONFIG += audio
CONFIG += lua
CONFIG -= flat

# debug 版本默认不再附带控制台窗口:引擎初始化会刷大量警告,同步写控制台会拖慢游戏。
# 需要看 qDebug/qWarning 输出时,用 build-and-deploy.ps1 -Gdb 在调试器里跑,或取消下面这行注释。
# CONFIG(debug, debug|release): win32:CONFIG += console #添加控制台

# Platform-specific libraries
win32 {
	LIBS += -lwinhttp
}

CONFIG += precompile_header
PRECOMPILED_HEADER = src/pch.h
DEFINES += USING_PCH

DEFINES += QT_DEPRECATED_WARNINGS
DEFINES += QT_DISABLE_DEPRECATED_BEFORE=0x050400

include(engine.pri)

SOURCES += \
	src/main.cpp \
	src/selftest.cpp \
	src/client/serverinfowidget.cpp \
	src/dialog/cardeditor.cpp \
	src/dialog/cardoverview.cpp \
	src/dialog/choosegeneraldialog.cpp \
	src/dialog/configdialog.cpp \
	src/dialog/connectiondialog.cpp \
	src/dialog/customassigndialog.cpp \
	src/dialog/distanceviewdialog.cpp \
	src/dialog/maxcardsviewdialog.cpp \
	src/dialog/generaloverview.cpp \
	src/dialog/mainwindow.cpp \
	src/dialog/playercarddialog.cpp \
	src/dialog/roleassigndialog.cpp \
	src/dialog/scenario-overview.cpp \
	src/dialog/serverdialogs.cpp \
	src/dialog/banipdialog.cpp \
	src/dialog/mainwindowserverlist.cpp \
	src/dialog/dialogslsettings.cpp \
	src/dialog/skill/skilldialogregistry.cpp \
	src/dialog/skill/skilldialogs.cpp \
	src/ui/button.cpp \
	src/ui/cardcontainer.cpp \
	src/ui/carditem.cpp \
	src/ui/chatwidget.cpp \
	src/ui/clientlogbox.cpp \
	src/ui/dashboard.cpp \
	src/ui/collapsible-section.cpp \
	src/ui/indicatoritem.cpp \
	src/ui/floatingtextitem.cpp \
	src/ui/aidebugpanel.cpp \
	src/ui/magatamas-item.cpp \
	src/ui/photo.cpp \
	src/ui/pixmapanimation.cpp \
	src/ui/qsanbutton.cpp \
	src/ui/rolecombobox.cpp \
	src/ui/roomscene.cpp \
	src/ui/sprite.cpp \
	src/ui/startscene.cpp \
	src/ui/window.cpp \
	src/ui/bubblechatbox.cpp \
	src/ui/generic-cardcontainer-ui.cpp \
	src/ui/phase-banner.cpp \
	src/ui/qsan-selectable-item.cpp \
	src/ui/qsan-frame.cpp \
	src/ui/guhuo-box.cpp \
	src/ui/skin-bank.cpp \
	src/ui/table-pile.cpp \
	src/ui/timed-progressbar.cpp \
	src/ui/ui-utils.cpp \
	src/ui/graphicspixmaphoveritem.cpp \
	src/ui/EmbeddedQmlLoader.cpp \
	src/ui/fpsoverlay.cpp \
	src/ui/heroskincontainer.cpp \
	src/ui/skinitem.cpp \
	src/util/fpscounter.cpp

android {# Android-specific sources
	SOURCES += src/core/android_assets.cpp
}

HEADERS += \
	src/selftest.h \
	src/client/serverinfowidget.h \
	src/dialog/cardeditor.h \
	src/dialog/cardoverview.h \
	src/dialog/choosegeneraldialog.h \
	src/dialog/configdialog.h \
	src/dialog/connectiondialog.h \
	src/dialog/customassigndialog.h \
	src/dialog/distanceviewdialog.h \
	src/dialog/maxcardsviewdialog.h \
	src/dialog/generaloverview.h \
	src/dialog/mainwindow.h \
	src/dialog/playercarddialog.h \
	src/dialog/roleassigndialog.h \
	src/dialog/scenario-overview.h \
	src/dialog/serverdialogs.h \
	src/dialog/banipdialog.h \
	src/dialog/mainwindowserverlist.h \
	src/dialog/dialogslsettings.h \
	src/dialog/skill/skilldialogregistry.h \
	src/dialog/skill/skilldialogs.h \
	src/ui/button.h \
	src/ui/cardcontainer.h \
	src/ui/carditem.h \
	src/ui/chatwidget.h \
	src/ui/clientlogbox.h \
	src/ui/dashboard.h \
	src/ui/collapsible-section.h \
	src/ui/indicatoritem.h \
	src/ui/floatingtextitem.h \
	src/ui/aidebugpanel.h \
	src/ui/magatamas-item.h \
	src/ui/photo.h \
	src/ui/pixmapanimation.h \
	src/ui/qsanbutton.h \
	src/ui/rolecombobox.h \
	src/ui/roomscene.h \
	src/ui/sprite.h \
	src/ui/startscene.h \
	src/ui/window.h \
	src/ui/bubblechatbox.h \
	src/ui/generic-cardcontainer-ui.h \
	src/ui/phase-banner.h \
	src/ui/qsan-selectable-item.h \
	src/ui/qsan-frame.h \
	src/ui/guhuo-box.h \
	src/ui/skin-bank.h \
	src/ui/table-pile.h \
	src/ui/timed-progressbar.h \
	src/ui/ui-utils.h \
	src/ui/graphicspixmaphoveritem.h \
	src/ui/EmbeddedQmlLoader.h \
	src/ui/fpsoverlay.h \
	src/ui/heroskincontainer.h \
	src/ui/skinitem.h \
	src/util/fpscounter.h \
	src/pch.h

android {# Android-specific headers
	HEADERS += src/core/android_assets.h
}

FORMS += \
	src/dialog/cardoverview.ui \
	src/dialog/configdialog.ui \
	src/dialog/connectiondialog.ui \
	src/dialog/generaloverview.ui \
	src/dialog/mainwindow.ui \
	src/dialog/mainwindowserverlist.ui \
	src/dialog/dialogslsettings.ui

CONFIG(buildbot) {
	DEFINES += USE_BUILDBOT
	SOURCES += src/bot_version.cpp
}

INCLUDEPATH += src/dialog
INCLUDEPATH += src/dialog/skill
INCLUDEPATH += src/ui

win32{
	RC_FILE += resource/icon.rc
}

macx{
	ICON = resource/icon/sgs.icns
}

LIBS += -L.
win32-msvc*{
	DEFINES += _CRT_SECURE_NO_WARNINGS WIN64
	LIBS += -L"$$_PRO_FILE_PWD_/lib/win/x64"
	CONFIG(debug, debug|release) {
		INCLUDEPATH += include/vld
	} else {
		QMAKE_LFLAGS_RELEASE = $$QMAKE_LFLAGS_RELEASE_WITH_DEBUGINFO
	}
}
win32-g++{
	DEFINES += WIN32 GPP

	# crash handler 的 build id 由 src/util/build_id.h 提供 —— build.ps1 每次构建前
	# 按当前 HEAD 刷新它(见该脚本 Write-BuildIdHeader)。旧做法用 $$system(git ...)
	# 在 qmake 时把 hash 固化进编译宏,增量构建不重跑 qmake 就一直停在旧 commit。
	# crashhandler.cpp 用 __has_include 守卫,该文件缺失(不经 build.ps1 直接
	# qmake)时回退 unknown,故这里 .pro 无需再注入。

	# Release 保留精简调试信息(-g1),供崩溃符号化;Debug 不受影响。
	# win32-g++ release 默认链接带 -Wl,-s 会把符号 strip 掉,必须移除,
	# 否则 -g1 信息进不了 exe,发布时 objcopy 拆不出符号文件。
	CONFIG(release, debug|release) {
		QMAKE_CXXFLAGS_RELEASE += -g1
		QMAKE_CFLAGS_RELEASE += -g1
		QMAKE_LFLAGS_RELEASE -= -Wl,-s
	}

	# Qt6.11 的 QtCore5Compat/qlinkedlist.h 在 -O2 下触发 -Wfree-nonheap-object
	# (它对内部 shared_null 静态实例做 delete 时被 GCC 14+ 误判),改不了上游,
	# 关掉这条警告。其他警告不受影响。
	QMAKE_CXXFLAGS_WARN_ON += -Wno-free-nonheap-object

	# crash handler:仅 Release 启用真实逻辑并链接 dbghelp。
	# 模块本身(含非 Windows 的空实现)放公共区全平台编译,见下方 CONFIG(audio) 之后。
	CONFIG(release, debug|release) {
		DEFINES += QSG_CRASH_HANDLER
		LIBS += -ldbghelp -lgdi32
	}

	LIBS += -L"$$_PRO_FILE_PWD_/lib/win/MinGW64"
	LIBS += -lz
}
macx{
	DEFINES += MAC
	LIBS += -L"$$_PRO_FILE_PWD_/lib/mac/lib"
	LIBS += -lz
}
ios{
	# 不要定义 IOS:Qt 的 qoperatingsystemversion.h 里有同名枚举成员(IOS),
	# 宏展开会让 Qt 头解析失败。LUA_USE_IOS 让 lua 的 loslib.c 不再调用
	# iOS 上不存在的 system()。
	DEFINES += QSAN_IOS LUA_USE_IOS
	CONFIG(iphonesimulator){
		LIBS += -L"$$_PRO_FILE_PWD_/lib/ios/simulator/lib"
	} else {
		LIBS += -L"$$_PRO_FILE_PWD_/lib/ios/device/lib"
	}
	# miniaudio(iOS 后端)通过 AVAudioSession 管音频会话,需链 AVFoundation。
	LIBS += -framework AVFoundation
	# audio_ios.mm 是 Objective-C++,miniaudio 的 iOS 实现用 ARC 的 __bridge 转换。
	QMAKE_OBJECTIVE_CFLAGS += -fobjc-arc
	LIBS += -lz
}
linux{
	android{
		DEFINES += ANDROID
		# Android libraries are provided by Qt and NDK, no custom lib path needed
		# ANDROID_LIBPATH = $$_PRO_FILE_PWD_/lib/android/$$ANDROID_ARCHITECTURE/lib
		# LIBS += -L"$$ANDROID_LIBPATH"

		# Android specific settings - compatible with Qt 5.14.2
		ANDROID_COMPILE_SDK_VERSION = 28
		ANDROID_TARGET_SDK_VERSION = 28
		ANDROID_MIN_SDK_VERSION = 21

		#CONFIG -= audio  # Disable FMOD audio for now
        # 根据架构添加FMOD库
        contains(ANDROID_TARGET_ARCH, arm64-v8a) {
            LIBS += -L"$$_PRO_FILE_PWD_/lib/android/arm64-v8a"
        } else: contains(ANDROID_TARGET_ARCH, armeabi-v7a) {
            LIBS += -L"$$_PRO_FILE_PWD_/lib/android/armeabi-v7a"
        } else: contains(ANDROID_TARGET_ARCH, x86_64) {
            LIBS += -L"$$_PRO_FILE_PWD_/lib/android/x86_64"
        } else: contains(ANDROID_TARGET_ARCH, x86) {
            LIBS += -L"$$_PRO_FILE_PWD_/lib/android/x86"
        }

		# Android permissions and package info
		ANDROID_PACKAGE_SOURCE_DIR = $$_PRO_FILE_PWD_/resource/android
		LIBS += -lz
		assets.files = $$PWD/Bin/newsgs/sanguosha.qm \
					$$PWD/Bin/newsgs/config.ini \
					$$PWD/Bin/newsgs/qt_zh_CN.qm \
					$$PWD/Bin/newsgs/audio \
					$$PWD/Bin/newsgs/diy \
					$$PWD/Bin/newsgs/dmp \
					$$PWD/Bin/newsgs/doc \
					$$PWD/Bin/newsgs/etc \
					$$PWD/Bin/newsgs/extensions \
					$$PWD/Bin/newsgs/font \
					$$PWD/Bin/newsgs/iconengines \
					$$PWD/Bin/newsgs/image \
					$$PWD/Bin/newsgs/imageformats \
					$$PWD/Bin/newsgs/lang \
					$$PWD/Bin/newsgs/listserver \
					$$PWD/Bin/newsgs/lua \
					$$PWD/Bin/newsgs/platforminputcontexts \
					$$PWD/Bin/newsgs/platforms \
					$$PWD/Bin/newsgs/qmltooling \
					$$PWD/Bin/newsgs/qss \
					$$PWD/Bin/newsgs/QtQuick.2 \
					$$PWD/Bin/newsgs/scenarios \
					$$PWD/Bin/newsgs/skins \
					#$$PWD/Bin/newsgs/sqldrivers \
					$$PWD/Bin/newsgs/translations \
					$$PWD/Bin/newsgs/virtualkeyboard \
					$$PWD/Bin/newsgs/ui-script
		assets.path = /assets
		INSTALLS += assets

		# Android app info
		ANDROID_APP_NAME = "QSanguosha"
		ANDROID_PACKAGE_NAME = "org.qsanguosha.game"
		ANDROID_VERSION_NAME = "2.0.0"
		ANDROID_VERSION_CODE = 1
	} else {
		DEFINES += LINUX
		contains(QMAKE_HOST.arch, x86_64) {
			LIBS += -L"$$_PRO_FILE_PWD_/lib/linux/x64"
			QMAKE_LFLAGS += -Wl,--rpath=lib/linux/x64
		} else {
			LIBS += -L"$$_PRO_FILE_PWD_/lib/linux/x86"
			QMAKE_LFLAGS += -Wl,--rpath=lib/linux/x86
		}
	}
}

CONFIG(audio){
    DEFINES += AUDIO_SUPPORT
    # 全平台统一用 miniaudio(单头文件实现,见 src/core/audio.cpp 顶部 MINIAUDIO_IMPLEMENTATION),
    # 替换专有 FMOD。Windows 走 WASAPI/WinMM,Android 走 AAudio/OpenSL ES。
    INCLUDEPATH += include/miniaudio
    ios: OBJECTIVE_SOURCES += src/core/audio_ios.mm
    else: SOURCES += src/core/audio.cpp
}

# crash handler 全平台编译:非 Windows 走空实现(见 crashhandler.cpp 里
# #if defined(QSG_CRASH_HANDLER) && defined(Q_OS_WIN) 守卫),Windows Release
# 才在 win32-g++ 块里定义 QSG_CRASH_HANDLER 启用真实逻辑。
SOURCES += src/util/crashhandler.cpp
HEADERS += src/util/crashhandler.h

# Lua 源(CONFIG(lua) 块)与 SWIG wrapper 生成已移入 engine.pri,主 exe 与 trainer 共享。

!build_pass{
	system("lrelease $$_PRO_FILE_PWD_/builds/sanguosha.ts -qm $$_PRO_FILE_PWD_/sanguosha.qm")
}

TRANSLATIONS += builds/sanguosha.ts

android {# Android-specific optimizations and settings
	# Optimize for mobile devices
	QMAKE_CXXFLAGS += -Os  # Optimize for size
	QMAKE_CXXFLAGS += -ffunction-sections -fdata-sections
	QMAKE_LFLAGS += -Wl,--gc-sections

	# Android-specific defines
	DEFINES += MOBILE_DEVICE
	DEFINES += TOUCH_INTERFACE

	# Disable some desktop-only features
	DEFINES += NO_DESKTOP_FEATURES

	# Enable Android logging
	DEFINES += ANDROID_LOGGING
} else:!ios {# FreeType library - only for desktop platforms
	CONFIG(debug, debug|release): LIBS += -lfreetype_D
	else:LIBS += -lfreetype

	INCLUDEPATH += $$_PRO_FILE_PWD_/include/freetype
	DEPENDPATH += $$_PRO_FILE_PWD_/include/freetype
}

# Note: The following lines were corrupted in the original file
# If heroskincontainer files exist, uncomment and fix the paths:
# SOURCES += src/ui/heroskincontainer.cpp
# HEADERS += src/ui/heroskincontainer.h

DISTFILES += \
    resource/android/AndroidManifest.xml \
    resource/android/build.gradle \
    resource/android/gradle/wrapper/gradle-wrapper.jar \
    resource/android/gradle/wrapper/gradle-wrapper.properties \
    resource/android/gradlew \
    resource/android/gradlew.bat \
    resource/android/res/values/libs.xml
