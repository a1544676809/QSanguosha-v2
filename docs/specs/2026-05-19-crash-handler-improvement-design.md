# 崩溃报告改进设计稿

> 2026-05-19。本稿讨论如何让崩溃报告能直接给出「带函数名行号的调用栈」,
> 减少排查时人工扒 minidump 的成本。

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

`.dmp` 里**已包含**重建任意线程调用栈所需的一切:每个线程 dump 那一刻的
寄存器 context、完整栈内存、模块基址表。上次扒 132331 那个 SIGABRT 时,
崩溃线程的栈里实打实扒出了 117 个代码指针 —— **数据从来不缺,缺的是一个会
读 x64 unwind 信息、把这堆数据走成干净调用栈的离线工具**。我当时那个脚本
只会裸扫地址区间,90% 是 vtable 指针 / 陈旧返回地址的噪声。

由此得到两条结论:

1. **崩溃路径不需要任何改动。** 不必、也不应在崩溃进程里跑 `dbghelp` 的
   `StackWalk64` —— 崩溃进程状态不可信,dbghelp 拿锁可能死锁,导致游戏卡死、
   连报告都产不出来,比现状更糟。回溯放离线做,对线上玩家**零风险**。
2. **SIGABRT 也不需要进程内补救。** `.dmp` 里崩溃线程的真实 context + 完整栈
   都在。离线工具从该 context 起步往上走,跳过 crash handler 自己那几帧
   (`writeMiniDump` → `handleCrash` → `sigabrtHandler` → CRT 的 `raise`/`abort`)
   即到真正的崩溃点。

## 方案

### A. 升级 unpack-crash.ps1 —— 唯一的核心工作,对玩家零风险

1. **自动定位 addr2line。** 除 `PATH` 外,补搜 Qt 的
   `Tools\mingw*\bin\addr2line.exe`。当前脚本找不到它,导致连带崩溃地址的
   SEH 崩溃都没能自动符号化。

2. **接一个真正的 x64 栈回溯。** 流程:
   - 从 `.dmp` 取目标线程的 context(`RIP`/`RSP`/`RBP`)、栈内存、模块基址表。
   - 读 `.pdata`(`RUNTIME_FUNCTION` 表)与 `.xdata`(`UNWIND_INFO`)——
     **注意:这两个段要从对应那次构建的 `QSanguosha.exe` 读**,不能从
     `.debug` 文件读:`build.ps1` 剥符号用的 `objcopy --only-keep-debug`
     只保留调试段,`.pdata`/`.xdata` 这类已分配段会被剥成空壳。`.dmp` 里
     (`MiniDumpNormal`)也只有模块表、没有模块镜像。开发者手上有该次构建的
     完整发行包(exe 就是游戏本体),故 exe 始终可得;必要时发行包可把 exe
     或单独抽出的 `.pdata`/`.xdata` 一并放进 `dmp\` 随符号分发。
   - 按 x64 unwind 规则逐帧回溯,得「模块名 + 偏移」列表;每帧过
     `addr2line -f -C -i` → 函数名 + 文件行号(含内联展开)。

3. **全线程回溯。** 对 `.dmp` 里每个线程都走一遍 —— 跨线程类 bug(如 132331
   那次两个线程并发踩 Lua)一眼可辨。`.dmp` 已含全线程栈,离线慢慢走即可,
   无需在崩溃处理里挂起线程。

4. **线程角色识别(替代「进程内线程命名」)。** 不在进程里建 id→名字 注册表;
   改为离线:看每个线程调用栈的栈底帧 —— `RoomThread::run` 即 RoomThread、
   `qMain`/`WinMain` 即主线程、AI 线程同理。报告里直接标出角色。

5. **SIGABRT 处理。** 该类崩溃 `.txt` 无崩溃地址 —— 改为:从 `.dmp` 按
   `ExceptionStream.ThreadId` 找到崩溃线程,用它在线程列表里的真实 context
   起步回溯,并自动跳过开头那几帧 crash handler 代码。

实现取舍:

- **自带 unwinder(推荐)** —— Python,读 `.dmp` + exe 的 `.pdata`,仓库内
  自带、零外部依赖,谁拿到崩溃包都能跑。代价:x64 unwind code 解码有若干
  分支(prolog/epilog、frame pointer、chained info),需仔细实现与测试,
  规模数百行。
- **调 cdb(备选)** —— Windows SDK「调试工具」里的 `cdb.exe`,
  `cdb -z dump.dmp -c "~*k;q"` 直接吐全线程栈。回溯部分代码量极小,但需安装
  Windows SDK 组件(本机当前未装),且仍要再 `addr2line` 做符号化。

结论:推荐**自带 unwinder**,把工具链收敛进仓库。

### B.(后续,可选)断言文字

SWIG / CRT 的 `assert` 失败时那句「表达式 @ 文件:行号」目前丢失(上次
`lua_istable @ sanguosha_wrap.cxx:1620` 只存在于玩家手动截的弹窗里)。可在
`crashhandler.cpp` 挂 `_set_invalid_parameter_handler` / 重定向 stderr,把它
写进 `.txt`。这是唯一需要动崩溃路径的项,且优先级最低 —— 有了 A 的准确
调用栈,看到 `SWIG_Lua_class_do_get` / `abort` 等帧也能推出是断言失败。
若做,改动极小、且只是「多写一行字符串」,风险可控。

## 不做什么(YAGNI / 风险规避)

- **不在崩溃路径里跑 `StackWalk64` / dbghelp。** 崩溃进程状态不可信,
  dbghelp 拿锁可能死锁。调用栈数据 `.dmp` 已有,放离线做。
- **不为 SIGABRT 做进程内现场补救。** `.dmp` 里崩溃线程的 context 与栈已足够
  离线回溯(见「关键认识」第 2 条)。
- **不实时挂起全部线程回溯、不建进程内线程注册表。** 全线程栈 `.dmp` 已有,
  线程角色离线看栈底即可识别。
- **不抓全内存 dump。** 体积换来的信息对绝大多数崩溃用不上。

净结果:**A 一项即达成全部目标,崩溃路径(`crashhandler.cpp`)零改动、对
线上玩家零新增风险。** 仅可选的 B 会动崩溃路径。

## 验证

- `crashhandler.cpp` 已有 `selfTest("av" / "abort" / "throw")`,分别造
  SEH / SIGABRT / terminate 三类崩溃。
- 升级后的 `unpack-crash.ps1` 跑这三种自测崩溃包,应各自吐出一条能对上源码
  的调用栈。
- 用本日两个真实崩溃包回归:
  - 132331(SIGABRT)应能走出崩溃线程到 `SWIG_Lua_class_do_get` / `abort`
    一带,且全线程视图能看出有线程在 Lua 里。
  - 141644(SEH)应能走出 `CompareByLocation` ← `std::stable_sort` ←
    `Player::setEquip` ← 调用方。

## 工作量与代价小结

| 项 | 改动 | 代价 / 风险 |
|----|------|-------------|
| A 离线回溯 | `unpack-crash.ps1` + 一个自带 x64 unwinder(数百行) | 纯开发侧工具,**崩溃路径零改动、玩家零风险** |
| B 断言文字 | `crashhandler.cpp` 挂钩子,约十余行 | 后续可选;唯一动崩溃路径的项,改动极小 |

核心取舍:**调用栈完全靠离线工具重建** —— 数据 `.dmp` 早已齐全,这次排查的
痛苦纯粹来自离线工具缺位。把工具补上,不给线上崩溃路径引入任何新风险。
