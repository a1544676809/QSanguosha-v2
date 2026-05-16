太阳神三国杀--开源三国杀
==========

|主页：| https://qsanguosha.org（已失效）|
|----------------|----------------------------------------------|
|参考接口：| http://gaodayihao.github.com/QSanguosha/api（已失效）|
|文档：| https://github.com/gaodayihao/QSanguosha/wiki (Chinese)（已失效）|

介绍
----------

三国杀是现行比较流行的棋牌游戏，也是网络游戏，而本项目尝试克隆网络版三国杀。整个项目用C++编写，使用Qt图形框架作为游戏引擎。我们曾经尝试过其他开源游戏引擎，如SDL，HGE，Clanlib等，但这些引擎缺乏一些重要功能。虽然Qt是一个应用程序框架而不是游戏引擎，但是它的图形框架适合开发这个游戏。

特征
----------

1.框架
* 使用 Qt 图形框架开源
* 使用 FMOD 作为声音引擎
* 使用 plib 作为后端操控
* 使用 Lua 作为AI脚本和扩展编写

2.操作经验
* 完整包（包括所有官方扩展包）
* 可以将牌拖动到目标来使用牌
* 键盘增加快捷方式
* 卡牌分类（按卡牌类型和卡牌花色）
* 卡牌超过上限时的多层显示

3.扩展
* 会基于此游戏提供的一些 MOD

构建(Windows / MinGW)
----------

### 依赖

- **Qt 5.14.2 MinGW**:`win32_mingw73`(32 位)和/或 `win64_mingw73`(64 位)。Qt 5.14.2 是历史上最后一个提供 MinGW 32 位预编译包的版本;5.15 起仅 64 位。可用 [`aqtinstall`](https://github.com/miurahr/aqtinstall) 装:
  ```
  python -m aqt install-qt windows desktop 5.14.2 win32_mingw73 -O <QtRoot>
  python -m aqt install-qt windows desktop 5.14.2 win64_mingw73 -O <QtRoot>
  python -m aqt install-tool windows desktop tools_mingw qt.tools.win32_mingw730
  python -m aqt install-tool windows desktop tools_mingw qt.tools.win64_mingw730
  ```
- **SWIG**:从 <https://www.swig.org/download.html> 下载 swigwin,解压后将内容放到仓库根的 `tools\swig\`,使 `tools\swig\swig.exe` 可用(`tools/` 不进 git)。
- **运行时 DLL**:`fmodex.dll` / `fmodex64.dll`(FMOD Ex)、`libfreetype-6.dll` 及其传递依赖(libpng / harfbuzz / brotli / zlib / 等),不在仓库内,部署时与 exe 一起放到运行目录。`libfreetype-6.dll` 可从 MSYS2 mingw32 / mingw64 包抽出。
- **游戏资源**(image / audio / font 等)不在仓库,需从老 release 提取。

### 构建

仓库根 `scripts\build-windows.ps1` 是一个 PowerShell 构建脚本,支持双架构。

```powershell
# 默认编 64 位 Release
$env:QT_ROOT = "F:\Qt\Qt5.14.2"   # 或用 -QtRoot 参数显式传入
.\scripts\build-windows.ps1

# 只编 32 位
.\scripts\build-windows.ps1 -Arch x86

# 同时编 32 + 64 位
.\scripts\build-windows.ps1 -Arch Both

# Debug
.\scripts\build-windows.ps1 -Config Debug

# 改了 .pro / 新加源文件 / 切换 Debug↔Release 后,清 PCH 重编
.\scripts\build-windows.ps1 -Clean
```

构建产物分别在 `build_mingw_x86\` 与 `build_mingw_x64\`。

### 手工命令(不用脚本)

```powershell
$env:Path = "F:\Qt\Qt5.14.2\5.14.2\mingw73_64\bin;F:\Qt\Qt5.14.2\Tools\mingw730_64\bin;" + $env:Path
mkdir build_mingw_x64; cd build_mingw_x64
qmake ..\QSanguosha.pro -spec win32-g++ "CONFIG+=release"
mingw32-make -j$env:NUMBER_OF_PROCESSORS -f Makefile.Release
```

32 位把 `mingw73_64` / `mingw730_64` 换成 `mingw73_32` / `mingw730_32`,构建目录改 `build_mingw_x86`。`.pro` 会按 `QT_ARCH` 自动从 `lib/win/MinGW`(32 位)或 `lib/win/MinGW64`(64 位)链接 FMOD/freetype import lib。

### 发布:剥离调试符号(避免 exe 膨胀)

Release 构建**特意保留**精简调试信息(`-g1`,且移除链接期的 `-Wl,-s`),供崩溃报告事后符号化。代价是 `build_mingw_x64\release\QSanguosha.exe` 原始产物有 **70 MB 以上** —— 这是带符号的中间产物,**不要直接当发行版分发**。

发布前需把调试符号从 exe 里剥离、单独留存:

```powershell
# objcopy / strip 在 MinGW 的 Tools\mingw730_64\bin 下
$exe = "build_mingw_x64\release\QSanguosha.exe"
objcopy --only-keep-debug $exe QSanguosha.debug   # 拆出符号文件(事后符号化崩溃报告用)
strip --strip-all $exe                            # 剥离 exe 自身符号,瘦身到约 20 MB
```

仓库脚本 `scripts\release-crashkit.ps1 -Symbols` 封装了这一步:它把符号压成 `symbols\QSanguosha-<buildid>.debug.zip`、strip 部署目录里的 exe,并一并构建崩溃报告器 `crashreporter.exe`。崩溃报告机制详见 `docs\specs\2026-05-15-crash-handler-design.md`。

> 直接发布未 strip 的 exe 不会有功能问题,只是体积白白大三倍多;且符号一旦随发行版扩散又难回收。务必先剥离再分发。
