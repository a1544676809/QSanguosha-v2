# 崩溃报告器(Crash Handler)设计稿

- 日期:2026-05-15
- 状态:已实现,设计稿与实现对齐
- 适用范围:Windows MinGW Release 发行版(贴吧发行版)

## 1. 背景与目标

贴吧发行版网友反馈"玩到一半老是闪退"。需要一套机制,让网友崩溃后能拿到崩溃信息发回开发者定位问题。

当前仓库虽带 Google Breakpad 源码,但**实际完全未生效**:

- `QSanguosha.pro:380` 的 `USE_BREAKPAD` 宏与 breakpad 源文件,只在 `win32:`(MSVC)块的 release 分支里加。发行版是 MinGW(`win32-g++` 块)构建,**根本不编译 breakpad**。
- `main.cpp:14` 安装异常处理器的代码守卫是 `#if defined(WIN32) && defined(VS2013)`。MinGW 不定义 `VS2013`,这段 `ExceptionHandler` 永远被跳过。且此处用的宏(`VS2013`)与 `.pro` 定义的宏(`USE_BREAKPAD`)不一致,即使 MSVC 构建也失效。

**结论**:发行版崩溃后不产生任何 dump,`dmp/` 目录始终为空。

**目标**:为 MinGW Release 发行版增加一套可靠的崩溃报告机制。崩溃后自动生成一个崩溃报告 ZIP,弹对话框引导网友联系作者,并能一键定位到该 ZIP。

## 2. 关键决策(评审已确认)

| 项 | 决策 | 理由 |
|---|---|---|
| 架构 | 独立 helper 进程 `crashreporter.exe` | 崩溃时主进程状态不可靠;重活交给干净进程 |
| helper 形态 | 纯 Win32,不依赖 Qt;ZIP 用 miniz | 零依赖、体积小、永远能干净启动 |
| 录像 | 改 Recorder 增量落盘 | 崩溃局录像现状只在内存,需落盘才能进 ZIP |
| 捕获范围 | SEH + terminate + SIGABRT 三类 | SEH 只抓访问违例;abort/未捕获异常需另挂。purecall/invalid-parameter 是 MSVC CRT 机制,实测确认 MinGW 工具链上不生效,已移除(详见 4.1) |
| 启用条件 | 仅 Release(x86/x64) | Debug 装上会干扰 gdb 断在崩溃点 |
| 符号策略 | 发行包 = stripped exe + 符号 zip(放 `dmp\`);crash 报告本身不带符号 | 开源项目符号无泄露顾虑,随包则 build id 永不失配;crash 包保持小巧 |
| 联系方式 | 对话框写"百度贴吧「太阳神三国杀吧」" | 后续可补具体链接 |
| 上传 | 不做自动上传,仅本地生成 + 提示联系 | 保持简单;隐私可控 |

## 3. 总体架构

两个进程,职责分明:

- **主程序 `QSanguosha.exe`** —— 安装捕获器;崩溃瞬间只做被微软保证安全的最小动作(写 minidump、写文本摘要),拉起 helper,自己退出。崩溃上下文里不碰 Qt、不碰堆。
- **`crashreporter.exe`(新增)** —— 独立的纯 Win32 小程序,干净进程,不受主进程崩溃影响。负责把文件压成 ZIP、弹 `TaskDialog`、响应"打开文件夹"。

```
主程序崩溃
  │
  ├─ 捕获器触发(SEH filter / terminate / SIGABRT)
  │   汇入同一崩溃处理函数:
  │   1. 原子标志防重入(处理中再崩溃则放弃,不递归)
  │   2. 输出目录:exe 同目录 dmp/(CreateDirectory)
  │   3. 文件名前缀:crash-<yyyyMMdd-HHmmss>-<版本>-<buildid>
  │   4. MiniDumpWriteDump(MiniDumpNormal) → <前缀>.dmp
  │   5. 写 <前缀>.txt:崩溃摘要(异常码、崩溃指令地址、所在模块+相对
  │      偏移、符号化用的虚拟地址、崩溃线程 ID、游戏版本、游戏阶段、
  │      窗口状态)+ 启动时已缓存的环境信息
  │   6. 读全局变量取当前对局录像文件路径(不在对局中则为空)
  │   7. CreateProcessW 启动 crashreporter.exe,传 dmp/txt/录像 3 个
  │      文件路径 + build id 作命令行参数
  │   8. 返回,主进程退出
  │
  └─ crashreporter.exe(独立运行)
      9.  miniz 压 dmp/crash-<...>.zip(dmp/txt/录像,至多 3 项),
          删掉散落的源文件
      10. 弹 TaskDialog:告知崩溃 + 引导联系作者
      11. 用户点"打开报告所在文件夹" → ShellExecuteW explorer /select 高亮该 ZIP
```

**关键取舍**:dump 由**主进程自己**用 `MiniDumpWriteDump` 写(微软专门设计它能在异常上下文调用,实践很可靠);helper 只做压缩/弹窗这些重活。这比 Breakpad 的 out-of-process 模型(helper 远程 dump 主进程)简单很多,省掉传异常指针、`OpenProcess` 等机制。代价:极端的栈/堆彻底损坏时 dump 这一步仍可能失败,属少数情况,不为此引入完整 out-of-process 复杂度。

## 4. 组件设计

### 4.1 主进程捕获器 `src/util/crashhandler.{h,cpp}`

新增模块,只在 Release 编入(`.pro` 的 `win32-g++` release 块加 `DEFINES += QSG_CRASH_HANDLER`,源文件也仅在该块加入 `SOURCES`/`HEADERS`)。

**① 启动时安装捕获器** —— `main.cpp` 尽量靠前调用一次安装函数:

- `SetUnhandledExceptionFilter` —— 抓 SEH(访问违例、除零等)
- `std::set_terminate` —— 抓未捕获的 C++ 异常、纯虚函数调用(GCC 的 `__cxa_pure_virtual` 走此路)
- `signal(SIGABRT, ...)` —— 抓 `abort()` / `qFatal`

三条路径最后汇入同一个崩溃处理函数。SEH 路径自带 `EXCEPTION_POINTERS`;`terminate`/`abort` 路径没有,用 `RtlCaptureContext` 当场抓一份线程上下文补上,`MiniDumpWriteDump` 照常可用。

> **关于 `_set_purecall_handler` / `_set_invalid_parameter_handler`**:设计初稿曾计划用这两个 MSVC CRT 机制额外抓纯虚调用、非法 CRT 参数,凑成"五类捕获"。实现阶段实测确认它们在本工具链上是死代码:本项目用 MinGW 链接老式 `msvcrt.dll`,而 per-process 的 purecall / invalid-parameter handler 是 `msvcr80.dll` 之后才有的特性,老 `msvcrt.dll` 的 `_set_*_handler` 只是桩。直接调 `_purecall()` / `_invalid_parameter_noinfo()` 实测均未触发已注册的 handler。两者已移除。**真实崩溃零损失** —— 纯虚调用经 GCC 的 `__cxa_pure_virtual` 走 `terminate`,CRT 非法参数走 `SIGABRT` 或 SEH 兜底,三类捕获器全覆盖。
>
> 同理,`_set_abort_behavior`(抑制系统 abort 对话框)也不用:MinGW 的 msvcrt 导入库无此符号,且 `SIGABRT` 处理函数会立即 `_exit`,系统对话框本就来不及弹。

**② 启动时缓存环境信息** —— 安装捕获器时顺手收集并格式化成一个字符串,存入**全局静态 buffer**:

- build id
- OS 版本(`RtlGetVersion`,不用会在 Win8.1+ 撒谎的 `GetVersionEx`)
- 进程位数(32/64);CPU 架构与逻辑核心数(`GetNativeSystemInfo`)
- 物理内存大小
- 各显示器的分辨率 / 位置 / 设备名(`EnumDisplayMonitors`);主屏 DPI(与已知的 4K 糊屏问题相关)
- 系统 locale / 语言
- 硬件型号:CPU、主板(注册表 `HKLM\HARDWARE\DESCRIPTION\System`)、显卡(`EnumDisplayDevices`)
- 游戏所在盘的硬盘总量 / 可用量
- 程序路径、工作目录、命令行

注册表与 `EnumDisplayDevices` 等 API 用运行时 `GetProcAddress` 取址调用,避免为 crash handler 单独链接 `advapi32` / `user32`。崩溃时只是把这段现成 buffer 写进 txt,不在崩溃上下文里临时收集。

崩溃**当时**才有意义的几项(进程内存占用、进程已运行时长、崩溃线程是否主线程),则在崩溃处理时即时采集,写入 txt 的"崩溃摘要"段。

**游戏版本号**不在这份启动缓存里:`install()` 调用时 `Engine` 尚未构造,拿不到 `Engine::getVersionNumber()`。改由 `main()` 在 `Engine` 就绪后通过单独接口补登记,缓存进全局变量,供文件名前缀与崩溃摘要段使用;补登记前的极早期崩溃,版本段取占位值 `unknown`。

**③ 崩溃处理函数** —— 严守纪律:不调用 Qt、不分配堆,只用栈上固定 buffer + Win32 API;文件名格式化用 `wsprintf`,写文件用 `CreateFileW`/`WriteFile`。执行第 3 节时序的第 1–8 步。

**④ 录像路径登记** —— 提供一组接口供 Recorder 登记/清除"当前对局录像文件路径"到一个全局变量;崩溃处理函数第 6 步读它。不在对局中时为空,届时 ZIP 不含录像。

**⑤ 游戏阶段 / 窗口状态登记** —— 另提供两个接口,供 UI 在状态变化时把崩溃那一刻的上下文登记到全局变量,崩溃摘要据此说明"玩家当时在干什么":

- `setGamePhase` —— UI 在游戏阶段切换时登记粗粒度阶段:大厅 / 未开局、对局中(玩家存活)、对局中(玩家已阵亡,AI 接管快进)、录像回放。
- `setWindowState` —— 主窗口在 resize / move 时登记窗口位置 / 大小 / 所在屏幕设备名。屏幕设备名与 ② 的多显示器枚举同源,可对上"崩溃时游戏在哪块屏"。

两者均为 UI 线程写、崩溃线程读,无锁:这是尽力而为的诊断信息,撕裂读取至多得到一行乱码,不影响 minidump。崩溃处理时把这两项写入 txt 的"崩溃摘要"段。

### 4.2 `crashreporter.exe`

独立的 `crashreporter/crashreporter.pro`,纯 Win32,不依赖 Qt,不改主项目 `.pro`。编译飞快。随附 `crashreporter.rc` + `crashreporter.manifest`,声明依赖 v6 通用控件(`comctl32` v6)—— `TaskDialog` 需要 v6 才能正常工作。

**① 接收任务** —— 主进程崩溃时通过 `CreateProcessW` 命令行传参:`.dmp` 路径、`.txt` 路径、录像路径(不在对局中崩溃则为空)、buildid。路径用宽字符 + 引号,兼容中文/空格路径。

**② 打包** —— 用 miniz(单文件 C 库,public domain)把这几个文件压成 `dmp/crash-<时间>-<版本>-<buildid>.zip`。某源文件不存在则跳过(如无录像)。录像在 ZIP 内统一命名为 `record.txt`(磁盘上的临时文件名为 `live-<时间>.txt`,加入 ZIP 时重命名)。打包成功后**删掉散落的 dmp/txt/录像源文件**,目录里只留一个干净的 ZIP,避免网友困惑该发哪个。

**③ 弹 `TaskDialog`**:

```
┌─ QSanguosha 崩溃报告 ───────────────────────┐
│  ⚠  游戏意外崩溃了,非常抱歉。               │
│                                              │
│  已生成崩溃报告:                             │
│  crash-20260515-203045-<版本>-a1b2c3d.zip    │
│                                              │
│  如果方便,请把这个文件发到                   │
│  百度贴吧「太阳神三国杀吧」,                  │
│  帮助作者定位并修复问题。                     │
│                                              │
│  [ 打开报告所在文件夹 ]      [ 关闭 ]         │
└──────────────────────────────────────────────┘
```

**④ "打开报告所在文件夹"按钮** → `ShellExecuteW` 调 `explorer /select,<zip路径>`,打开目录并高亮选中该 ZIP。

**⑤ helper 自身健壮性** —— 它是独立干净进程;自己也要兜底:ZIP 创建失败(磁盘满 / 无写权限)时,弹降级对话框告知"报告生成失败,请手动打包游戏目录下的 `dmp` 文件夹发给作者"。

### 4.3 Recorder 增量落盘

现状(`src/util/recorder.cpp`):`recordLine()` 把每行 `<毫秒> <命令>\n` append 进内存 `QByteArray data`,只有 `save()` 才落盘,`recorderAutoSave()` 在对局结束时调用。崩溃发生在对局中途时,这局录像还在内存里,未落盘。

改造(改动小,因 `.txt` 录像格式天然适合逐行追加):

- Recorder 增加一个文件成员,开始记录时在 `record/` 下创建当局临时文件 `live-<时间>.txt`
- `recordLine()` 中,在 `data.append(s)` 旁同时把同样的 `s` 写入该文件并 `QFile::flush()`
- 因写入格式与内存一致,该临时文件本身即一个合法 `.txt` 录像,`Replayer` 可直接重放
- 临时文件路径通过 4.1 ④ 的接口登记到 crash handler 全局变量
- 对局正常结束:`recorderAutoSave()` 照旧生成正式录像,随后删除临时文件;Recorder 启动时清理遗留的旧 `live-*.txt`(上次崩溃残留)

**flush 策略**:每条消息 `write` + `QFile::flush()`,**不调 `fsync`/`FlushFileBuffers`**。理由:防的是进程崩溃,不是断电。进程崩溃后操作系统仍存活,OS 缓存里的数据会照常回写磁盘,helper 稍后能读到完整录像。`QFile::flush()` 只推到 OS 缓存,微秒级;三国杀回合制消息频率低、单条几百字节,开销淹没在游戏本身处理一条消息的毫秒级开销里。无需定时 flush,无需异步写线程。

## 5. 符号与版本管理

- **发行 exe**:`-g1` 编译 + `objcopy --strip-all` → 19 MB stripped exe(与现发行版一致)。
- **符号文件**:`objcopy --only-keep-debug` 拆出 `.debug`(`-g1` 实测 50.9 MB),打 ZIP 后 **11.4 MB**。
- **符号随发行包分发**:`build.ps1` 每次 Release 构建后把符号拆进构建目录 `build_mingw_x64\symbols\QSanguosha-<buildid>.debug.zip`;`-Deploy` 时再把这个符号 zip 复制进部署目录的 `dmp\`,随发行包一起发出。QSanguosha 是开源项目,源码本就公开,符号(函数名/行号)不构成额外泄露;符号随包则 build id 与符号永不失配,也免去开发者之间另建共享符号库。
- **build id**:`build.ps1` 每次构建前实时 `git rev-parse --short HEAD`,写入 gitignore 的头文件 `src/util/build_id.h`(`#define QSG_BUILD_ID`),`crashhandler.cpp` 直接 `#include`(`__has_include` 守卫,文件缺失时回退 `unknown`)。crash handler 把它写进文件名与 txt,用于精确对回 `.debug`。**不走编译宏**:早期由 `.pro` 的 `system(git ...)` 在 qmake 时 `DEFINES +=` 注入,但增量构建不重跑 qmake,build id 会停在上次 qmake 的 commit、与真实 HEAD 失配;改走头文件后,HEAD 一变文件内容即变并触发 `crashhandler.o` 重编,exe 内嵌 id 与符号包名始终同步当前 HEAD。
- **符号配对**:crash zip 本身不含符号(见第 6 节)。开发者按 txt 里的 build id 找对应 `QSanguosha-<buildid>.debug.zip` —— 本地构建过就在 `build_mingw_x64\symbols\`;否则向发来 crash zip 的玩家索取他游戏目录 `dmp\` 里的那一份(crash zip 内附的 `crash-report-readme.txt` 写明了这一步)。
- **调查工作流**:
  - 快速定位:txt 里直接带崩溃指令的「模块 + 相对偏移」,`addr2line -e QSanguosha.exe.debug -f -C -i 0x<偏移>` 即得函数名 + 源文件:行号,连 dmp 都不必打开。
  - 完整调用栈:WinDbg 打开 `.dmp` → `k` 列出「模块+偏移」→ 逐个 `addr2line`。`scripts\unpack-crash.ps1` 已封装「解压 crash zip + 打印摘要 txt」这一步。

## 6. 崩溃报告 ZIP 内容

ZIP 只含必要文件,至多 4 个:

- `crash-<时间>-<版本>-<buildid>.dmp` —— minidump(`MiniDumpNormal`,仅线程栈,几百 KB)
- `crash-<时间>-<版本>-<buildid>.txt` —— 崩溃点摘要(异常码、崩溃地址、模块+偏移、线程 ID、游戏版本、游戏阶段、窗口状态)+ 环境信息
- `record.txt` —— 崩溃那一局的录像(不在对局中崩溃时无此项)
- `crash-report-readme.txt` —— 给开发者的排查说明,由 crashreporter 内置文本写入(讲明符号文件用途与索取方式)

**符号不进 ZIP**:符号文件(约 11 MB)体积远大于 dmp/txt,塞进每份崩溃报告既臃肿又无必要 —— 符号已随发行包分发到玩家 `dmp\` 目录(见第 5 节)。crash zip 只带必要文件、保持小巧(几百 KB);开发者按 txt 里的 build id 配对符号,本地没有就照 `crash-report-readme.txt` 的指引向玩家索取。收到 zip 用 `scripts\unpack-crash.ps1` 一键解包。

## 7. 文件清理策略

- `record/live-*.txt`(增量录像临时文件):对局正常结束即删;只在对局进行中存在一个;遗留的由 Recorder 启动时清理。不会堆积。
- `dmp/crash-*.zip`(崩溃报告):**故意不自动清理**。玩家可能尚未发出,自动删旧的会误删。崩溃低频,单个 ZIP 仅几百 KB(只含 dmp/txt/录像/readme),堆积数个完全可接受;由玩家/开发者自行清理。
- `dmp/QSanguosha-<buildid>.debug.zip`(符号文件):发行包自带、非运行时产物,与崩溃报告同放 `dmp\` 仅因都关乎崩溃排查。清理 `dmp\` 时应保留它 —— 玩家无需理会,开发者排查同版本崩溃时可能要回收。`build.ps1 -Deploy` 每次只在 `dmp\` 保留当前版本的符号包,旧版随版本更替自动替换(构建目录 `symbols\` 则滚动保留最近 5 个)。
- 现有正式录像(`record/*.txt`,每局一个、游戏从不清理)是**既有行为**,不在本设计范围内。

## 8. 错误处理

- 崩溃处理函数:原子标志防重入,处理过程中再崩溃则放弃,不递归。
- `dmp/` 创建或写入失败 → 崩溃处理静默放弃。不做 `%LOCALAPPDATA%` 回退:发行版为绿色解压、游戏目录可写;只读目录下游戏的录像与配置同样无法工作,非 crash handler 单独需解决的问题。
- dump 写失败 → 仍继续写 txt、仍启动 helper。
- helper:源文件缺失则跳过;ZIP 失败 → 降级对话框引导手动打包 `dmp/`。
- `crashreporter.exe` 缺失(部署遗漏)→ 主进程 `CreateProcess` 失败,但 dmp/txt 散文件已留在 `dmp/`,不至于全丢。

## 9. 测试方案

崩溃处理代码无法做常规单元测试,靠**可控触发**:加隐藏入口 `-crashtest <type>`,分别故意触发空指针(`av` → SEH)、`abort()`、未捕获异常(`throw` → `terminate`),逐一验证三条捕获路径。

每类验证:dump 生成 → txt 内容正确 → helper 启动 → ZIP 内容齐全 → 对话框弹出 → "打开文件夹"生效。崩溃前处于对局中时,额外验证 ZIP 里录像可被 `Replayer` 重放。最后拿一个真 dump + `.debug` 跑 `addr2line`,确认命中正确源码行。测试在 Release 构建上手动执行。

## 10. 构建与部署

- `src/util/crashhandler.{h,cpp}` —— 模块始终编入 `win32-g++` 块(Debug 走空实现以保证链接);`QSG_CRASH_HANDLER` 定义与 `dbghelp`、`gdi32` 链接仅在 release 块(`gdi32` 用于采集屏幕 DPI),真实逻辑只在 Release 生效。
- `.pro` release 块:`-g1` 编译标志(`QSG_BUILD_ID` 改由 `build.ps1` 生成的 `src/util/build_id.h` 提供,见第 5 节;`.pro` 不再注入)。
- `crashreporter/crashreporter.pro` —— 独立构建,产物 `crashreporter.exe`。
- `scripts/build.ps1` —— 入库的一体化构建工具:构建 → 剥符号 → 部署 → 启动。每次 Release 构建后自动 `objcopy --only-keep-debug` 拆出 `.debug` 符号、压成构建目录 `symbols/QSanguosha-<buildid>.debug.zip`,并 `strip` 构建产物 exe;`-Deploy` 时另构建并部署 `crashreporter.exe`,并把符号 zip 复制进部署目录 `dmp\` 随发行包发出。本机路径走 gitignore 的 `build-config.ini`(首次运行向导生成),发布流程随仓库版本化。
- `scripts/unpack-crash.ps1` —— 入库的崩溃报告解包工具:把用户发来的 crash zip 摊开、打印崩溃摘要 txt,方便开发者排查。
- `main.cpp` —— 改为调用新的 crash handler 安装函数。
- **移除失效的 Breakpad**:`src/breakpad/` 自 2020-10-29 Initial commit 即从上游继承而来,从未生效。已核查确认它与 Android 手机版无关:
  - `.pro` 的 breakpad 块位于 `win32-msvc*{` 块内(仅 MSVC mkspec);`win32-g++`(MinGW)与 `android{` 块均不引用它。
  - `main.cpp` 的 `ExceptionHandler` 守卫宏 `VS2013` 又与 `.pro` 的 `USE_BREAKPAD` 不一致,即便 MSVC 构建也失效。
  - `src/breakpad/client/` 下只有 `windows/` 子目录、无 `linux/`,故 Android(Linux 内核)上也无对应崩溃捕获代码,技术上无法工作。

  新 crash handler 取代其职责,故一并清理:删除 `main.cpp` 的 `#if defined(WIN32) && defined(VS2013)` 死代码块、`.pro` 的 breakpad `SOURCES`/`HEADERS`/`DEFINES`/`INCLUDEPATH` 块、整个 `src/breakpad/` 目录(229 个文件)。已确认对 MinGW、MSVC、Android 三种构建均无功能影响;不影响发行 exe 体积(breakpad 本就未编入 MinGW 产物),仅缩减源码树约 2.6 MB。

## 11. 范围外(非目标)

- 不做崩溃报告自动上传,仅本地生成 ZIP + 对话框引导联系作者。
- 不做 out-of-process dump(helper 远程 dump 主进程),见第 3 节取舍说明。
- 不处理现有正式录像的无限堆积,作为独立的小改动另行评估。
