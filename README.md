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

源码与资源
----------

本仓库是**源码仓库**:包含 C++ 引擎、Lua 脚本与 AI、扩展包(`extensions/`)、剧本说明(`scenarios/`)、翻译(`lang/`)、样式(`qss/`)等全部源文件,但**不含**图片、音频、皮肤贴图、字体等二进制资源。

因此 `git clone` 下来的是「能编译的源码」,不是「能直接玩的游戏」—— 要跑起来,需把编译出的 `QSanguosha.exe` 与一份完整资源(图片/音频/皮肤贴图/字体)拼到一起,资源需从老 release 提取(见下方「依赖」)。

### 顶层目录一览

| 目录 | 说明 |
|------|------|
| `src/` | C++ 引擎、Qt UI、服务端/客户端源码。 |
| `swig/` | SWIG 接口文件(`*.i`),把 C++ 引擎暴露给 Lua;`sanguosha_wrap.cxx` 构建期生成,不入库。 |
| `lua/` | Lua 入口与运行时脚本:`sanguosha.lua` 入口、`config.lua` 配置、`sgs_ex.lua` 技能/卡牌工厂、`ai/` 各扩展 AI。 |
| `extensions/` | 纯 Lua 扩展包 —— 大批扩展武将/技能/卡牌定义,启动时自动扫描加载,无需编译。 |
| `extension-doc/` | DIY 扩展开发教程与接口示例,仅供阅读参考。 |
| `scenarios/` | 各剧本模式(乱斗/Boss/官渡/樊城/僵尸等)的图文说明 HTML。 |
| `etc/` | AI 选将权重与优先级数据、自定义场景配置 `customScenes/`。 |
| `ui-script/` | 运行时加载的 QML 界面脚本(开场动画、特效等)。 |
| `lang/` | 各扩展/模式的中文字符串(武将台词、技能描述)。 |
| `qss/` | Qt 样式表(QSS),界面主题与配色。 |
| `builds/` | `sanguosha.ts` 翻译源,构建时 `lrelease` 生成 `sanguosha.qm`。 |
| `doc/` | 杂项文档:通信协议说明、AI 策略/对局参考数据等。 |
| `docs/` | 本项目自己的开发文档:`specs/` 设计稿、`plans/` 实现计划稿。 |
| `skins/` | 皮肤的布局/图片映射 JSON 配置(皮肤贴图本身是资源,不在 git)。 |
| `resource/` | Android 打包资源、应用图标等构建期资源。 |
| `lib/` `include/` | 各平台 FMOD/freetype 等第三方库的 import lib、动态库与头文件。 |
| `crashreporter/` | 独立的崩溃报告器子项目(玩家崩溃后打包诊断包)。 |
| `listserver/` | 游戏大厅/服务器列表服务(Node.js)。 |
| `scripts/` | 开发脚本:`build.ps1` 一体化构建、`unpack-crash.ps1` 崩溃报告解包。 |

> 图片、音频、皮肤贴图、字体等二进制资源不在以上任何目录里 —— 运行游戏时它们来自另行获取的那份资源。

构建(Windows / MinGW)
----------

### 依赖

- **Qt 6.11 MinGW(默认)**:Qt 6 自带 windeployqt6 铺运行时,无须手动收 Qt DLL。x64 only —— Qt 6 不再发布 32 位 MinGW 预编译包。可用 [`aqtinstall`](https://github.com/miurahr/aqtinstall) 装:
  ```
  python -m aqt install-qt windows desktop 6.11.1 win64_mingw -O <QtRoot>
  python -m aqt install-tool windows desktop tools_mingw1310 qt.tools.win64_mingw1310
  ```
- **Qt 5.14.2 MinGW(可选,仅 32 位/旧分支需要)**:`win32_mingw73`(32 位)和/或 `win64_mingw73`(64 位)。Qt 5.14.2 是历史上最后一个提供 MinGW 32 位预编译包的版本;5.15 起仅 64 位。
  ```
  python -m aqt install-qt windows desktop 5.14.2 win32_mingw73 -O <QtRoot>
  python -m aqt install-qt windows desktop 5.14.2 win64_mingw73 -O <QtRoot>
  python -m aqt install-tool windows desktop tools_mingw qt.tools.win32_mingw730
  python -m aqt install-tool windows desktop tools_mingw qt.tools.win64_mingw730
  ```
- **SWIG**:从 <https://www.swig.org/download.html> 下载 swigwin,解压后将内容放到仓库根的 `tools\swig\`,使 `tools\swig\swig.exe` 可用(`tools/` 不进 git)。
- **运行时 DLL**:`fmodex.dll` / `fmodex64.dll`(FMOD Ex)、`libfreetype-6.dll` 及其传递依赖(libpng / harfbuzz / brotli / zlib / 等),不在仓库内,部署时与 exe 一起放到运行目录。`libfreetype-6.dll` 可从 MSYS2 mingw32 / mingw64 包抽出。Qt6 构建走 windeployqt6,这些第三方 DLL 也由它一并铺好。
- **游戏资源**(image / audio / font 等)不在仓库,需从老 release 提取。

### 构建

`scripts\build.ps1` 是一体化构建工具:构建 → 剥离调试符号 → 部署 → 启动,
支持双架构。**首次运行**会交互式询问三项路径并写入仓库根 `build-config.ini`
(已 gitignore,不入库),之后直接读取:

- **Qt 安装根** —— 其下应有 `5.14.2\mingw73_64\bin\qmake.exe`。
- **资源目录** —— 存放运行时游戏资源与运行时 DLL(`lua` / `skins` / `image` /
  `audio` / 平台插件 / Qt 与 FMOD DLL 等)。部署时它会被链接进部署目录。
- **部署目录** —— 游戏的运行目录(不存在会帮你创建)。

```powershell
# 默认编 64 位 Release(Qt6 工具链,不部署)
.\scripts\build.ps1

# 编完部署:从资源目录把资源链接进部署目录;Release 还会剥离符号、构建崩溃报告器
.\scripts\build.ps1 -Deploy

# 编完部署并启动
.\scripts\build.ps1 -Deploy -Run

# 切回 Qt5 工具链(老路径,目前仅 x86 必须用)
.\scripts\build.ps1 -Qt5 -Deploy

# 只编 32 位 / 同时编 32 + 64 位(自动落回 Qt5,Qt6 无 32 位 MinGW)
.\scripts\build.ps1 -Arch x86
.\scripts\build.ps1 -Arch Both

# Debug
.\scripts\build.ps1 -Config Debug

# 改了 .pro / 新加源文件后重跑 qmake;切换 Debug↔Release 后清 PCH 重编
.\scripts\build.ps1 -Qmake
.\scripts\build.ps1 -Clean

# 重跑首次配置向导(改路径)
.\scripts\build.ps1 -Reconfigure
```

构建产物:Qt6 在 `build_qt6_x64\`,Qt5 在 `build_mingw_x86\` / `build_mingw_x64\`,
互不干扰。Qt6 部署目录是 `<部署目录>-qt6\`(与 Qt5 目录分开,运行时 DLL 不兼容)。
默认不部署,加 `-Deploy` 才部署;`linked worktree` 会自动部署到
`<部署目录>__<worktree名>`,与主部署互不干扰。

### 手工命令(不用脚本)

```powershell
$env:Path = "F:\Qt\Qt5.14.2\5.14.2\mingw73_64\bin;F:\Qt\Qt5.14.2\Tools\mingw730_64\bin;" + $env:Path
mkdir build_mingw_x64; cd build_mingw_x64
qmake ..\QSanguosha.pro -spec win32-g++ "CONFIG+=release"
mingw32-make -j$env:NUMBER_OF_PROCESSORS -f Makefile.Release
```

32 位把 `mingw73_64` / `mingw730_64` 换成 `mingw73_32` / `mingw730_32`,构建目录改 `build_mingw_x86`。`.pro` 会按 `QT_ARCH` 自动从 `lib/win/MinGW`(32 位)或 `lib/win/MinGW64`(64 位)链接 FMOD/freetype import lib。

Qt6 与 Lua 5.4 升级须知
----------

项目同时兼容 **Qt 5.14 / 6.11** 和 **Lua 5.4.8**(原 Lua 5.2 已替换为 vanilla
5.4.8 + 自带 `continue` 关键字 patch)。日常开发与运行无须特别留意,这里列
**写新代码或诊断老 bug** 时容易踩到的差异。

### Qt 5 → 6 API 改动

代码里已用 `QT_VERSION` 守卫做了兼容,新增/迁移代码请沿用同样的写法:

- **信号槽**:`QSignalMapper::mapped()` → `mappedString()`、`QAbstractSocket::error()` →
  `errorOccurred()`。**旧式 `SIGNAL()/SLOT()` 字符串连接静默失败、不报错**,
  Qt6 下用新式 `&Class::signal` 函数指针连接才能编译期发现错位。
- **`QMultiMap::insertMulti(k, v)`** 在 Qt6 删了 ——`insert` 现在就是 multi
  语义。仓库内 ~48 处全部已切。
- **`QFile::open()`** 在 Qt6 标了 `[[nodiscard]]`,要么用返回值要么显式
  `(void)` 掩耳。
- **`qsizetype`** 在 Qt6 是 `qint64`(64 位下),`%d` 打印会编译警告/截断,
  用 `%lld` 并 cast。
- **`QJsonValue` 整数判型**:Qt6 整型 JSON 值进 `QJsonValue::Type::LongLong`,
  Qt5 没这个分支。`isNumber()` 等判断须同时覆盖两边,否则启动崩。
- **`QString::SkipEmptyParts`** → **`Qt::SkipEmptyParts`**(命名空间挪了)。

### Qt6 渲染陷阱(写 UI/自定义场景前必看)

- **`QGraphicsScene::setBackgroundBrush` + 带 transform 的 `QBrush` 在 Qt6
  不再可靠 cover**:即便 brush 已 `translate` 到 `sceneRect` 左上,scene
  也只在视口一小块上铺贴图,其余露底色。背景图请改用最底层的
  `QGraphicsPixmapItem`(z 极小值),绕开 brush 平铺机制(参见
  `src/dialog/mainwindow.cpp:setBackgroundBrush`)。
- **`QImageReader` 会从 JPG/PNG 的 DPI 元数据推断 `devicePixelRatio`**,
  `QPixmap::scaled` 保留这个 DPR,使「逻辑尺寸 = 像素尺寸 / DPR」 ——
  画到目标 pixmap 时只覆盖左上一小块。**加载位图后立刻 `setDevicePixelRatio(1.0)` 归零**。

### Qt6 调试

- **Qt6 默认吞 stderr**,`qWarning` / `qCritical` 在 Windows GUI 子进程下
  发不到管道。诊断时先设两个环境变量:
  ```
  QT_FORCE_STDERR_LOGGING=1
  QT_ASSUME_STDERR_HAS_CONSOLE=1
  ```
- GUI 自绘流程的关键节点诊断,日志直接 `fopen("foo.log", "a")` 写文件
  (cwd 就是 exe 所在目录),比走 Qt 日志通道省心。
- 部署目录与 Qt5 不互通:`<部署目录>-qt6\`,运行时 DLL 不兼容。

### SWIG 绑定写法

GCC 14 + Qt6 的警告级别下,有两类 SWIG 写法会触发警告,新写绑定请避开:

- **按值传枚举参数不要写顶层 `const`**(如 `void f(const Card::HandlingMethod m)`)——
  SWIG 生成的 `(EnumType const)(int)lua_tonumber(...)` cast 触发
  `-Wignored-qualifiers`。去掉 `const` 即可。
- **`QVariant::type()` 已弃用**,改 `userType()`(返回 `QMetaType` id,
  Qt5/Qt6 都能用)。

### Lua 5.2 → 5.4 语义变化

5.3 起 Lua 引入了整数/浮点子类型,且 `bit32` 库被原生位运算符替换,影响业务代码:

- **`bit32.band/bor/bxor/bnot/lshift/rshift`** 全部下线,改用原生 `& | ~ << >>`
  运算符。仓库内 13 文件 54 处已全替换 —— 写新扩展请直接用原生运算符。
- **`math.random` 严格要求整数入参**:`math.random(0.3, 0.5)` 在 5.4 报错。
  `lua/sanguosha.lua` 顶部已经装了隐式 `floor` shim 来兼容 modded AI 的浮点
  入参,但新代码请传 int。
- **整数/浮点的 `tostring` 行为差异**:5.4 在 `tostring(float)` 时,如果浮
  点值等于整数,会显式追加 `.0`(`1.0` 而非 `1`)。**仓库已经 patch 掉这个
  追加**(见 `src/lua/lobject.c` 注释)—— 否则 SWIG 用 `lua_pushnumber` 把
  C++ `int` 推成 Lua float 后,`"...:"..id..":"` 拼出的字符串会带 `.0`,导
  致 `Card::Parse` 等所有按字符串解析 id 的逻辑挂掉。新写 SWIG 绑定时若
  能改成 `lua_pushinteger` 更稳。
- **`luaL_checkint`** 在 5.4 被移除(是 5.1 compat 宏),用 `(int)luaL_checkinteger`。
- **数字字面量解析严格化**:`if x>0then` 这种紧贴写法 5.4 不识别,要加空格 `if x>0 then`。

### 32 位与 Lua 5.4

32 位构建仍走 Qt5(`build.ps1 -Arch x86` 自动落回),Lua 5.4 同时兼容
32/64 位 —— 32 位维护无障碍。

测试
----------

测试分两块:**单元测试**护住核心数据(如技能对话框描述符),**自对战测试**用全 AI 无头对局做端到端冒烟与性能基准。设计详见 `docs/specs/2026-05-17-test-infrastructure-design.md`。

### 单元测试(tests/)

`tests/` 是独立 QtTest 子工程,headless(不链 QtWidgets),与 `trainer/` 同构。

```powershell
cd tests
qmake tests.pro -spec win32-g++ "CONFIG+=release"
mingw32-make -j$env:NUMBER_OF_PROCESSORS -f Makefile.Release
# 产物在 tests\build\qsanguosha-tests.exe,在仓库根运行(用仓库自带 lua/)
.\tests\build\qsanguosha-tests.exe
```

退出码 0 = 全过,非 0 = 失败数。Qt 5.14.2 MinGW 下 QtTest 报告经 Windows `OutputDebugString` 输出,管道/重定向看不到 —— 要看完整报告用 `-o` 落到文件:

```powershell
.\tests\build\qsanguosha-tests.exe -o report.txt,txt
```

### 自对战(`-selftest`)

`QSanguosha.exe -selftest [局数] [模式] [种子]` 在同一进程里以无头全 AI 跑指定局数,跳过所有 `AIDelay` 睡眠按 CPU 全速对局。每局打印 `winner=` 与 `rounds=`。需先 `build.ps1 -Deploy` 部署(自对战真跑 AI,须用带完整资源的部署目录)。

```powershell
# 在部署目录里跑:5 人局,1 局
.\QSanguosha.exe -selftest 1 05p
```

第四个参数(种子)非 0 时进**确定性基准模式**:`qsrand` / `QHash` / Lua `math.random` 全部固定种子,`os.time` 冻结 —— 同种子下 K 局 bit-exact 相同,工作负载零方差,适合改前改后比平均耗时判断优化是否真有效。

> **一局一进程是硬要求**:单进程连跑多局会撞 Room 不释放导致的堆损坏(见 `src/selftest.cpp` 注释)。下面的脚本都是「每进程跑 1 局」。

### 自对战冒烟测试

`scripts\run-selfplay-test.ps1` 以子进程拉起部署好的 exe,5 人局跑 3 场,断言每场退出码 0:

```powershell
.\scripts\run-selfplay-test.ps1
```

### 自对战性能基准

`scripts\bench-selfplay.ps1` 用同一固定种子重复拉起 K 个进程、各跑 1 局,汇总 avg / min / max / stddev。固定种子下 K 局完全相同,差异即测量噪声:

```powershell
.\scripts\bench-selfplay.ps1 -Runs 10                 # 默认 seed=12345,8 人局
.\scripts\bench-selfplay.ps1 -Runs 20 -Mode 05p -Seed 999
```

### 自对战并行吞吐

`scripts\selfplay-parallel.ps1` 同时拉起 `-Jobs` 个子进程、各跑 1 局,跑完即补到累计 `-Games` 局,汇总吞吐(局/分)。训练器海量自对战数据生成的工具,i7-13700K(16 核 / 24 线程)满核约 10–14× 加速:

```powershell
.\scripts\selfplay-parallel.ps1                                  # 满核,默认 Games=核数*2
.\scripts\selfplay-parallel.ps1 -Games 48 -Jobs 24 -Seed 12345   # 固定种子精确测加速比
```

`-Seed` 默认 0,每个子进程种子=局序号(各局不同,贴近真实数据生成);非 0 时所有进程跑同一固定局(零长短方差)。个别种子会撞上数分钟超长对局,`-TimeoutSec`(默认 300s)会强杀。

### 发布:剥离调试符号(避免 exe 膨胀)

Release 构建**特意保留**精简调试信息(`-g1`,且移除链接期的 `-Wl,-s`),供崩溃报告事后符号化 —— 链接出的原始 exe 因此有 **70 MB 以上**。

`build.ps1` **每次 Release 构建后会自动剥离符号**(默认行为,与是否部署无关):

- `objcopy --only-keep-debug` 把符号拆进 `build_mingw_x64\symbols\QSanguosha-<buildid>.debug.zip` 单独留存;
- `strip --strip-all` 把构建目录里的 exe 瘦身到约 20 MB。

所以 `build.ps1` 的默认产物就是「Release + 已剥符号」的 ~20 MB exe,可直接发行。`-Deploy` 时,符号 zip 会被复制进部署目录的 `dmp\` **随发行包一起发出** —— QSanguosha 是开源项目,符号(函数名/行号)无泄露顾虑,随包则崩溃报告里的 build id 与符号永不失配,也免去开发者之间另维护符号库。崩溃报告 zip 本身不带符号(保持小巧、附一份 readme 说明);开发者按 zip 里的 build id 配对符号化,本地 `build_mingw_x64\symbols\` 没有就向发包玩家索取他游戏目录 `dmp\` 里的那份。用户发来的崩溃 zip 用 `scripts\unpack-crash.ps1` 解包。崩溃报告机制详见 `docs\specs\2026-05-15-crash-handler-design.md`。

如需手工剥离(不走脚本):

```powershell
# objcopy / strip 在 MinGW 的 Tools\mingw730_64\bin 下
$exe = "build_mingw_x64\release\QSanguosha.exe"
objcopy --only-keep-debug $exe QSanguosha.debug   # 拆出符号文件(事后符号化崩溃报告用)
strip --strip-all $exe                            # 剥离 exe 自身符号,瘦身到约 20 MB
```

> 直接发布未 strip 的 exe 不会有功能问题,只是体积白白大三倍多(符号信息混在 exe 里)。务必先剥离再分发 —— 拆出来的符号 zip 会另行随发行包部署。

### 排查崩溃报告(unpack-crash.ps1)

玩家崩溃后,游戏目录下的 `crashreporter.exe` 会自动打包一个崩溃报告
`dmp\crash-<时间戳>.zip`。拿到这个 zip,用 `scripts\unpack-crash.ps1` 一键解包排查:

```powershell
.\scripts\unpack-crash.ps1 <crash-xxx.zip>
.\scripts\unpack-crash.ps1 <crash-xxx.zip> -OutDir <目标目录>   # 指定解包位置
```

脚本会:

- 解包 zip 并打印文件清单;
- 打印崩溃摘要(崩溃类型、build id、崩溃地址、玩家所处阶段、硬件环境等);
- **自动符号化** —— 找到对应版本的符号文件后,调 `addr2line` 把崩溃地址翻译成函数名 + 源文件:行号;
- 打印崩溃当局录像 `record.txt` 的最后 10 行,便于看出事时玩家在做什么。

自动符号化需要与崩溃版本 build id 对应的符号文件 `QSanguosha-<buildid>.debug.zip`。脚本按序在这些位置找:崩溃 zip 所在目录、脚本所在 / 上级 / 当前工作目录下的 `dmp\`(release 发行目录的符号位置)与 `build_mingw_x64\symbols\`、`build_mingw_x86\symbols\`(源代码仓库的符号位置)。本机构建过该版本就直接命中;否则让发来 crash zip 的玩家把他游戏目录 `dmp\` 里的 `QSanguosha-*.debug.zip` 一起发来即可(符号随发行包分发,玩家那边本来就有)。

`addr2line` 由脚本按 `build-config.ini` 里的 QtRoot 自动定位。符号文件或 `addr2line` 任一缺失,脚本会跳过符号化、只打印摘要,不会报错中断。
