# engine.pri —— QSanguosha 引擎层共享文件清单
# 被 QSanguosha.pro(主 exe)与 trainer/trainer.pro(训练器 exe)共同 include。
# 只收录非 GUI 代码:core / server / package / scenario / util / lua / swig。

ENGINE_SOURCES = \
	src/client/aux-skills.cpp \
	src/client/client.cpp \
	src/client/clientplayer.cpp \
	src/client/serverinfostruct.cpp \
	src/core/addon-manager.cpp \
	src/core/base-resource.cpp \
	src/core/vfs.cpp \
	src/core/banpair.cpp \
	src/core/card.cpp \
	src/core/engine.cpp \
	src/core/general.cpp \
	src/core/general-version.cpp \
	src/core/json.cpp \
	src/core/lua-wrapper.cpp \
	src/core/player.cpp \
	src/core/protocol.cpp \
	src/core/settings.cpp \
	src/core/skill.cpp \
	src/core/structs.cpp \
	src/core/util.cpp \
	src/core/record-analysis.cpp \
	src/core/room-state.cpp \
	src/core/wrapped-card.cpp \
	src/core/filehandler.cpp \
	src/package/exppattern.cpp \
	src/package/maneuvering.cpp \
	src/package/package.cpp \
	src/package/standard.cpp \
	src/package/standard-cards.cpp \
	src/package/exclusive-cards.cpp \
	src/package/yingbian.cpp \
	src/package/standard-generals.cpp \
	src/package/thicket.cpp \
	src/package/wind.cpp \
	src/package/yin.cpp \
	src/package/lei.cpp \
	src/package/hegemony.cpp \
	src/package/assassins.cpp \
	src/package/bgm.cpp \
	src/package/boss.cpp \
	src/package/godlailailai.cpp \
	src/package/fire.cpp \
	src/package/h-formation.cpp \
	src/package/h-momentum.cpp \
	src/package/jiange-defense.cpp \
	src/package/mobile.cpp \
	src/package/joy.cpp \
	src/package/ling.cpp \
	src/package/mountain.cpp \
	src/package/mobileshiji.cpp \
	src/package/mobilemougong.cpp \
	src/package/sp.cpp \
	src/package/tenyear.cpp \
	src/package/tenyear2.cpp \
	src/package/special1v1.cpp \
	src/package/special3v3.cpp \
	src/package/wisdom.cpp \
	src/package/yitian.cpp \
	src/package/yjcm.cpp \
	src/package/yjcm2012.cpp \
	src/package/yjcm2013.cpp \
	src/package/yjcm2014.cpp \
	src/package/yjcm2015.cpp \
	src/package/yczh2016.cpp \
	src/package/yczh2017.cpp \
	src/package/yjcm2022.cpp \
	src/package/yjcm2023.cpp \
	src/package/doudizhu.cpp \
	src/package/tenyear-strengthen.cpp \
	src/package/ol-strengthen.cpp \
	src/package/mobile-strengthen.cpp \
	src/package/tw.cpp \
	src/package/ol.cpp \
	src/package/happy2v2.cpp \
	src/package/olwenwu.cpp \
	src/package/yinhu.cpp \
	src/package/maotu.cpp \
	src/package/dream.cpp \
	src/scenario/boss-mode-scenario.cpp \
	src/scenario/couple-scenario.cpp \
	src/scenario/guandu-scenario.cpp \
	src/scenario/miniscenarios.cpp \
	src/scenario/scenario.cpp \
	src/scenario/scenerule.cpp \
	src/scenario/zombie-scenario.cpp \
	src/scenario/fancheng-scenario.cpp \
	src/scenario/challengedeveloper-scenario.cpp \
	src/server/ai.cpp \
	src/server/gamerule.cpp \
	src/server/generalselector.cpp \
	src/server/room.cpp \
	src/server/roomthread.cpp \
	src/server/roomthread1v1.cpp \
	src/server/roomthread3v3.cpp \
	src/server/roomthreadxmode.cpp \
	src/server/server.cpp \
	src/server/serverplayer.cpp \
	src/server/qtupnpportmapping.cpp \
	src/util/dbg.cpp \
	src/util/detector.cpp \
	src/util/nativesocket.cpp \
	src/util/recorder.cpp \
	src/util/serverlog.cpp \
	swig/sanguosha_wrap.cxx

ENGINE_HEADERS = \
	src/client/aux-skills.h \
	src/client/client.h \
	src/client/clientplayer.h \
	src/client/serverinfostruct.h \
	src/core/audio.h \
	src/core/banpair.h \
	src/core/card.h \
	src/core/compiler-specific.h \
	src/core/engine.h \
	src/core/general.h \
	src/core/general-version.h \
	src/core/json.h \
	src/core/lua-wrapper.h \
	src/core/player.h \
	src/core/protocol.h \
	src/core/settings.h \
	src/core/skill.h \
	src/core/structs.h \
	src/core/util.h \
	src/core/record-analysis.h \
	src/core/room-state.h \
	src/core/wrapped-card.h \
	src/core/filehandler.h \
	src/core/defines.h \
	src/core/addon-manager.h \
	src/core/base-resource.h \
	src/core/vfs.h \
	src/package/exppattern.h \
	src/package/maneuvering.h \
	src/package/package.h \
	src/package/standard.h \
	src/package/standard-cards.h \
	src/package/exclusive-cards.h \
	src/package/yingbian.h \
	src/package/standard-generals.h \
	src/package/thicket.h \
	src/package/wind.h \
	src/package/hegemony.h \
	src/package/assassins.h \
	src/package/bgm.h \
	src/package/boss.h \
	src/package/godlailailai.h \
	src/package/fire.h \
	src/package/h-formation.h \
	src/package/h-momentum.h \
	src/package/jiange-defense.h \
	src/package/mobile.h \
	src/package/joy.h \
	src/package/yin.h \
	src/package/lei.h \
	src/package/ling.h \
	src/package/mountain.h \
	src/package/sp.h \
	src/package/tenyear.h \
	src/package/special1v1.h \
	src/package/special3v3.h \
	src/package/wisdom.h \
	src/package/yitian.h \
	src/package/yjcm.h \
	src/package/yjcm2012.h \
	src/package/yjcm2013.h \
	src/package/yjcm2014.h \
	src/package/yjcm2015.h \
	src/package/yczh2016.h \
	src/package/yczh2017.h \
	src/package/yjcm2022.h \
	src/package/yjcm2023.h \
	src/package/doudizhu.h \
	src/package/tenyear-strengthen.h \
	src/package/ol-strengthen.h \
	src/package/mobile-strengthen.h \
	src/package/tw.h \
	src/package/ol.h \
	src/package/happy2v2.h \
	src/package/mobileshiji.h \
	src/package/mobilemougong.h \
	src/package/olwenwu.h \
	src/package/yinhu.h \
	src/package/maotu.h \
	src/package/dream.h \
	src/scenario/boss-mode-scenario.h \
	src/scenario/couple-scenario.h \
	src/scenario/guandu-scenario.h \
	src/scenario/miniscenarios.h \
	src/scenario/scenario.h \
	src/scenario/scenerule.h \
	src/scenario/zombie-scenario.h \
	src/scenario/fancheng-scenario.h \
	src/scenario/challengedeveloper-scenario.h \
	src/server/ai.h \
	src/server/gamerule.h \
	src/server/generalselector.h \
	src/server/room.h \
	src/server/roomthread.h \
	src/server/roomthread1v1.h \
	src/server/roomthread3v3.h \
	src/server/roomthreadxmode.h \
	src/server/server.h \
	src/server/serverplayer.h \
	src/server/qtupnpportmapping.h \
	src/util/dbg.h \
	src/util/detector.h \
	src/util/nativesocket.h \
	src/util/recorder.h \
	src/util/serverlog.h \
	src/util/socket.h

# $$PWD 锚定 engine.pri 自身所在目录(仓库根)。无论被仓库根的
# QSanguosha.pro 还是 trainer/ 子目录的 trainer.pro include,路径都正确解析。
ENGINE_PRI_DIR = $$PWD

for(f, ENGINE_SOURCES): SOURCES += $$ENGINE_PRI_DIR/$$f
for(h, ENGINE_HEADERS): HEADERS += $$ENGINE_PRI_DIR/$$h

# 仓库根本身也加入 INCLUDEPATH —— 部分头(如 card.h)用 `#include "src/pch.h"`
# 这种以 src/ 为前缀的路径。
INCLUDEPATH += $$ENGINE_PRI_DIR
INCLUDEPATH += $$ENGINE_PRI_DIR/include
INCLUDEPATH += $$ENGINE_PRI_DIR/src/client
INCLUDEPATH += $$ENGINE_PRI_DIR/src/core
INCLUDEPATH += $$ENGINE_PRI_DIR/src/package
INCLUDEPATH += $$ENGINE_PRI_DIR/src/scenario
INCLUDEPATH += $$ENGINE_PRI_DIR/src/server
INCLUDEPATH += $$ENGINE_PRI_DIR/src/util

# 内嵌 Lua(AI 与扩展脚本)
CONFIG(lua){
	android:DEFINES += "\"getlocaledecpoint()='.'\""

	LUA_SOURCES = \
		src/lua/lzio.c \
		src/lua/lvm.c \
		src/lua/lutf8lib.c \
		src/lua/lundump.c \
		src/lua/ltm.c \
		src/lua/ltablib.c \
		src/lua/ltable.c \
		src/lua/lstrlib.c \
		src/lua/lstring.c \
		src/lua/lstate.c \
		src/lua/lparser.c \
		src/lua/loslib.c \
		src/lua/lopcodes.c \
		src/lua/lobject.c \
		src/lua/loadlib.c \
		src/lua/lmem.c \
		src/lua/lmathlib.c \
		src/lua/llex.c \
		src/lua/liolib.c \
		src/lua/linit.c \
		src/lua/lgc.c \
		src/lua/lfunc.c \
		src/lua/ldump.c \
		src/lua/ldo.c \
		src/lua/ldebug.c \
		src/lua/ldblib.c \
		src/lua/lctype.c \
		src/lua/lcorolib.c \
		src/lua/lcode.c \
		src/lua/lbaselib.c \
		src/lua/lauxlib.c \
		src/lua/lapi.c
	LUA_HEADERS = \
		src/lua/lzio.h \
		src/lua/lvm.h \
		src/lua/lundump.h \
		src/lua/lualib.h \
		src/lua/luaconf.h \
		src/lua/lua.hpp \
		src/lua/lua.h \
		src/lua/ltm.h \
		src/lua/ltable.h \
		src/lua/lstring.h \
		src/lua/lstate.h \
		src/lua/lparser.h \
		src/lua/lprefix.h \
		src/lua/lopnames.h \
		src/lua/lopcodes.h \
		src/lua/lobject.h \
		src/lua/lmem.h \
		src/lua/llimits.h \
		src/lua/llex.h \
		src/lua/ljumptab.h \
		src/lua/lgc.h \
		src/lua/lfunc.h \
		src/lua/ldo.h \
		src/lua/ldebug.h \
		src/lua/lctype.h \
		src/lua/lcode.h \
		src/lua/lauxlib.h \
		src/lua/lapi.h
	for(f, LUA_SOURCES): SOURCES += $$ENGINE_PRI_DIR/$$f
	for(h, LUA_HEADERS): HEADERS += $$ENGINE_PRI_DIR/$$h
	INCLUDEPATH += $$ENGINE_PRI_DIR/src/lua
}

# SWIG:由 .i 重新生成 sanguosha_wrap.cxx。主 exe 与 trainer 都需要这个 wrapper,
# 故 swig 生成步骤放在 engine.pri(translations 的 lrelease 仍留在 QSanguosha.pro)。
!build_pass{
	SWIG_bin = "swig"
	contains(QMAKE_HOST.os, "Windows"): SWIG_bin = "$$ENGINE_PRI_DIR/tools/swig/swig.exe"
	system("$$SWIG_bin -c++ -lua $$ENGINE_PRI_DIR/swig/sanguosha.i")
}
