# 崩溃报告改进设计稿

> 2026-05-19。本稿讨论如何让崩溃报告能直接给出「带函数名行号的调用栈」,
> 减少排查时人工扒 minidump 的成本。
>
> 2026-05-20 更正:实现时发现 dbghelp 不会从磁盘模块文件自动读 `.pdata`
> 走栈,据此修正了「走栈数据来源」的相关描述(见下文方案 A 第 2 点)。

## 背景

2026-05-19 排查两个崩溃,暴露了现有崩溃报告的短板:

- **crash-20260519-132331**(SIGABRT —— 悬停手牌数时 UI 线程与 RoomThread
  并发跑 Lua,踩坏 `lua_State`)。报告里只有「异常码:(无,abort/terminate
  类崩溃)」,**没有崩溃地址、没有调用栈**。最终靠人工用 Python 扒 minidump
  线程栈 + 逻辑推断才定位,耗时约一小时。
- **crash-20260519-141644**(SEH 访问违例 —— `Player::setEquip` 把判空失败
  的 `nullptr` 塞进 `equips`,排序时空指针解引用)。报告给了崩溃地址,
  `addr2line` 一下就定位到 `CompareByLocation`,几分钟搞定。

结论:现有崩溃报告的**环境信息**部分(硬件、多屏、游戏阶段、内存、版本/
符号一一对应)做得很扎实;**SEH 类崩溃**因为带崩溃地址也基本够用;真正的
缺口是 **SIGABRT / abort / terminate 类崩溃丢失崩溃现场**,以及**任何崩溃都
没有调用栈**——当崩溃点是个通用叶子函数(如比较器、Qt 容器内联函数)时,
没有调用栈就难知道是谁、用什么数据触发的。

## 现状:crashhandler.cpp 做了什么

- 捕获 SEH(`SetUnhandledExceptionFilter`)、`terminate`、`SIGABRT`。
- 写 `MiniDumpNormal` 的 `.dmp` —— 其中**已包含全部线程的栈内存 + 各线程
  context + 模块表(名字/基址/大小)**。
- 写 `.txt` 摘要:环境信息齐全;崩溃地址 / 模块 / 偏移**仅 SEH 路径有**。
- **不抓调用栈。**
- SIGABRT / terminate 路径 `EXCEPTION_POINTERS` 为 `nullptr`,故 `.txt` 写
  「异常码:(无)」。但注意:`.dmp` 的 `MINIDUMP_EXCEPTION_INFORMATION.ThreadId`
  填的是 `GetCurrentThreadId()` —— **崩溃线程 id 本身是对的**;`.dmp` 的线程
  列表里也有这个线程 dump 那一刻的真实 context 与完整栈。

## 目标

开发者拿到崩溃包后,**不靠人工扒 dump**,就能看到一条准确的、带函数名行号
的调用栈;尤其是目前完全没现场的 SIGABRT 类崩溃。

## 关键认识:数据已经齐全,问题全在离线工具

重建任意线程调用栈所需的数据都拿得到:`.dmp` 里有每个线程 dump 那一刻的
寄存器 context、完整栈内存、模块基址表;x64 走栈还要各模块的 `.pdata`/`.xdata`
展开信息,这部分在模块文件(那次构建的发行 exe/dll)里 —— 做二开的本机就有。
上次扒 132331 那个 SIGABRT 时,崩溃线程的栈里实打实扒出了 117 个代码指针 ——
**数据从来不缺,缺的是一个会读 x64 unwind 信息、把这堆数据走成干净调用栈的
离线工具**。当时那个临时脚本只会裸扫地址区间,90% 是 vtable 指针 / 陈旧返回
地址的噪声。

由此得到三条结论:

1. **崩溃路径不需要任何改动。** 不必、也不应在崩溃进程里跑回溯 —— 崩溃进程
   状态不可信,走栈用的 `dbghelp` 拿锁可能死锁,导致游戏卡死、连报告都产不
   出来,比现状更糟。回溯放离线做,对线上玩家**零风险**。注意:**离线对静态
   `.dmp` 文件跑 dbghelp,与「在崩溃进程里跑 dbghelp」是两回事** —— 前者另起
   一个进程读文件,无拿锁、无死锁问题。
2. **SIGABRT 也不需要进程内补救。** `.dmp` 里崩溃线程的真实 context + 完整栈
   都在。离线工具从该 context 起步往上走,跳过 crash handler 自己那几帧
   (`writeMiniDump` → `handleCrash` → `sigabrtHandler` → CRT 的 `raise`/`abort`)
   即到真正的崩溃点。
3. **回溯逻辑不必自己写。** x64 走栈(读 `.pdata`/`.xdata`、解 unwind code、
   处理链式信息与序言/尾声)是 Windows ABI 的标准动作,系统自带的
   `dbghelp.dll` 里的 `StackWalk64` 就是干这个的、久经考验。离线工具调它即可。

## 方案

### A. 离线走栈工具 + 升级 unpack-crash.ps1 —— 唯一核心工作,对玩家零风险

新增一个独立小工具 `crash-stackwalk`(单文件 C++,约 400 行,只依赖 Win32
与系统自带 `dbghelp.dll`),`unpack-crash.ps1` 调它走栈、再逐帧符号化。

1. **自动定位 addr2line 与 g++。** 除 `PATH` 外,补搜 Qt 的
   `Tools\mingw*\bin\`。当前脚本找不到 addr2line,导致连带崩溃地址的 SEH
   崩溃都没能自动符号化。`g++` 用于自动编译下面的工具。

2. **crash-stackwalk 离线走栈。** 它:
   - `MiniDumpReadDumpStream` 从 `.dmp` 读模块表、线程表、异常流、内存流。
   - 对每个模块按文件名在「该次构建的发行目录」找到 exe/dll,内存映射、解析
     其 PE 头(节表、异常目录位置)。
   - `StackWalk64` 逐线程走栈,但喂给它的**三个回调全部自备**:读内存回调先查
     `.dmp` 的栈内存/内存流、查不到再回退到映射的模块文件;函数表查询回调从
     模块文件的 `.pdata` 二分查覆盖该地址的 `RUNTIME_FUNCTION`;模块基址回调
     按地址定位模块。x64 unwind code 的解码仍由 `StackWalk64` 负责。
   - 输出每线程每帧的「模块名 + 模块内偏移 + 符号化用虚拟地址」。

   > **为何不靠 dbghelp 自动找展开信息**(实现时踩坑、修正记录):本想
   > `SymLoadModuleEx` 把模块文件交给 dbghelp、由它自动读 `.pdata` 走栈。但
   > `StackWalk64` 是经「读内存回调」从 dump 内存取 `.pdata`/`.xdata` 的,不会
   > 去读磁盘上的模块文件;而 `MiniDumpNormal` 只含「写 dump 那一刻在栈上的
   > 模块」(ntdll 等)的展开信息,**不含游戏自己 `QSanguosha.exe` 的** —— 故
   > 直接 `SymFunctionTableAccess64` 对它走栈会失败(`ERROR_INVALID_ADDRESS`)。
   > 所以工具必须自己映射模块文件、把 `.pdata`/`.xdata` 经自备回调喂给
   > `StackWalk64`。`SymLoadModuleEx` 那条路只能用于符号化,不能用于走栈。

3. **全线程回溯。** 对 `.dmp` 里每个线程都走一遍 —— 跨线程类 bug(如 132331
   那次两个线程并发踩 Lua)一眼可辨。

4. **线程角色识别。** 不在进程里建 id→名字 注册表;改为离线:看每个线程
   符号化后调用栈的栈底帧 —— `RoomThread::run` 即 RoomThread、`WinMain`/`qMain`
   即主线程,报告里直接标出角色。

5. **SIGABRT 处理。** 从 `.dmp` 异常流的 `ThreadId` 找到崩溃线程,用它在线程
   列表里的真实 context 起步回溯,并自动跳过开头那几帧 crash handler 代码。

6. **符号包带上 exe。** crash-stackwalk 走栈要对应那次构建的 `QSanguosha.exe`
   读 `.pdata`/`.xdata` —— `.debug` 文件被 `objcopy --only-keep-debug` 剥成
   空壳、不含这两段,`.dmp`(`MiniDumpNormal`)也只有模块表、没有模块镜像。
   注意 `strip --strip-all` **剥的是符号表与 DWARF 调试段,`.pdata`/`.xdata`
   是运行期必需的已分配段、不会被剥** —— 故剥符号后那个约 20MB 的发行
   `QSanguosha.exe` 仍可直接给 crash-stackwalk 读。`build.ps1` 改为把这个
   剥符号后的 exe 一并打进 `QSanguosha-<id>.debug.zip`;`unpack-crash.ps1`
   解符号包时 exe 随之就位。玩家只发崩溃包、本机没有对应游戏目录时,就靠
   符号包里这份 exe 走栈。

7. **工具自动编译。** `crash-stackwalk` 是单个 `.cpp`。`unpack-crash.ps1`
   首次用到时若 `crash-stackwalk.exe` 不在,自动用 MinGW 的 `g++`(与
   addr2line 同目录)编出来并缓存 —— 开发者无需手动 build,exe 本身不入 git。

### 实现取舍(已定)

- **选「小 C++ 工具调系统 `StackWalk64`」。** x64 unwind code 的解码(解
  unwind 序列、处理链式信息与序言/尾声态)由 `StackWalk64` —— 系统级、久经
  考验的实现 —— 负责;工具本身做装配:读 `.dmp`、映射模块文件、给
  `StackWalk64` 备好读内存/函数表查询/模块基址三个回调、格式化输出。代码量
  小、回溯可靠。
- **未选「纯 Python 自写回溯器」。** 那需把 `.pdata`/`.xdata` 解码、unwind
  code、链式信息、序言/尾声态等几百行回溯规则全部自己实现,边角情况易错、
  维护成本高。
- **未选「调 cdb」。** cdb 在 Windows SDK「调试工具」组件里,本机未装;
  `dbghelp.dll` 则每台 Windows 自带。
- C++ 工具「要先编译」的代价由 `unpack-crash.ps1` 自动编译消化,开发者无感。

### B.(后续,可选)断言文字

SWIG / CRT 的 `assert` 失败时那句「表达式 @ 文件:行号」目前丢失(上次
`lua_istable @ sanguosha_wrap.cxx:1620` 只存在于玩家手动截的弹窗里)。可在
`crashhandler.cpp` 挂 `_set_invalid_parameter_handler` / 重定向 stderr,把它
写进 `.txt`。这是唯一需要动崩溃路径的项,且优先级最低 —— 有了 A 的准确
调用栈,看到 `SWIG_Lua_class_do_get` / `abort` 等帧也能推出是断言失败。
若做,改动极小、且只是「多写一行字符串」,风险可控。

## 不做什么(YAGNI / 风险规避)

- **不在崩溃路径里跑回溯。** 崩溃进程状态不可信,dbghelp 拿锁可能死锁。
  调用栈数据 `.dmp` 已有,放离线做。
- **不为 SIGABRT 做进程内现场补救。** `.dmp` 里崩溃线程的 context 与栈已足够
  离线回溯(见「关键认识」第 2 条)。
- **不自己写 x64 回溯器。** 系统 `dbghelp` 已有 `StackWalk64`。
- **不抓全内存 dump。** 体积换来的信息对绝大多数崩溃用不上。
- **暂不支持 x86 dump。** modded x86 是边角情形;工具检测到非 x64 dump 直接
  报错退出,日后需要再补。

净结果:**A 一项即达成全部目标,崩溃路径(`crashhandler.cpp`)零改动、对
线上玩家零新增风险。** 发行侧唯一改动是 `build.ps1` 把 exe 打进符号包。仅
可选的 B 会动崩溃路径。

## 验证

- 游戏有隐藏入口 `QSanguosha.exe -crashtest <av|abort|throw>`(`main.cpp`
  接入 `CrashHandler::selfTest`),分别造 SEH / SIGABRT / terminate 三类崩溃。
  现编现崩 —— 对应 exe 与符号当场就在,是完全可复现的回归样本。
- 升级后的 `unpack-crash.ps1` 跑这三个崩溃包,各自应吐出能对上源码的全线程
  调用栈:
  - `av`(SEH)栈顶应落在 `CrashHandler::selfTest`。
  - `abort`(SIGABRT)跳过 crash handler 帧后应能走到 `abort` 一带。
  - `throw`(terminate)同理。

## 工作量与代价小结

| 项 | 改动 | 代价 / 风险 |
|----|------|-------------|
| A 离线走栈 | 新增 `crash-stackwalk.cpp`(约 400 行,调系统 `StackWalk64`)+ `unpack-crash.ps1` 升级 + `build.ps1` 把 exe 打进符号包 | 纯开发侧工具,**崩溃路径零改动、玩家零风险**;工具首次自动编译 |
| B 断言文字 | `crashhandler.cpp` 挂钩子,约十余行 | 后续可选;唯一动崩溃路径的项,改动极小 |

核心取舍:**调用栈靠离线工具重建,unwind code 解码交给系统 `StackWalk64`**
—— 重建调用栈的数据(`.dmp` 的栈/context + 模块文件的 `.pdata`)早已齐全,
这次排查的痛苦纯粹来自离线工具缺位。把工具补上,不给线上崩溃路径引入任何
新风险。
