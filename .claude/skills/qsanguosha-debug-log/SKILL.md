---
name: qsanguosha-debug-log
description: >-
  QSanguosha-v2 临时调试埋点 + 实时日志查看工作流。用户明示「看 X 的日志」「加日志」
  「调试 X」时,或问 AI 决策类问题(「AI 为什么不亮将/不出杀/选了 Y 而不选 Z」「这个
  技能怎么没触发」「卡在这步是为什么」)需要靠运行时观察才能定位时,务必使用本技能。
  本技能强制用统一的 sgs.dbg / QSG_DBG 埋点(写到部署目录 record/debug-*.log)、自动起
  游戏 + 新窗口实时 tail 日志,结束时主动提示 revert 埋点。
---

# QSanguosha-v2 临时调试埋点

## 这个技能解决什么

QSanguosha 是 Windows GUI 程序(windows-subsystem),默认没有 stdout —— `printf`/
`qDebug`/`writeToConsole` 全飞到虚空。要观察运行时行为(AI 决策、技能触发、阶段
推进、值的状态),得有埋点 + 能看见。

本技能固化了**统一埋点写文件 + 新窗口 tail 实时看**这套流程,避免每次:
- 临时用 `writeToConsole` 但根本看不到
- 临时 `qDebug` 又得 attach gdb
- 在不同文件用不一样的 tag 格式,后期搜不出来
- 调完忘了 revert,埋点遗留到 commit

## 何时用 / 不用

**用**:
- 用户明示「看 X 的日志」「在 Y 加日志」「调试 Z」
- 用户问 AI 决策 / 触发逻辑 / 卡在某步的原因,光读代码不能确定(需要运行时观察)
- 复现的 bug,光看代码定不到根因
- 想知道某条代码路径有没有被走到

**不用**:
- 编译错误 / 静态可见的逻辑 bug —— 看代码就够
- 一次性问题已经从已有日志(record/live-*.txt、stderr)定位清楚
- 测试用例可以表达的(应该写 test,不是埋点)

## 工作流

### 1. 加埋点

**全部用统一 API**,不要用 `writeToConsole` / `qDebug` / `printf` / `print`。

#### Lua 端

```lua
sgs.dbg("reveal", "%s round start: hidden=%s players#=%d",
        self.player:objectName(),
        self.player:property("basara_generals"):toString(),
        #players)
sgs.dbg("reveal", "skill %s triggers on event#%d → YES", name, ev)
```

- 第一个参数是 **category**(小写、连字符分隔的短标签:`reveal` / `ai-card` / `phase-flow`
  等)。后期 grep / 过滤靠它。
- 第二个起是 `string.format` 风格 fmt + args;也可以只传一个普通 string。
- 安全:格式串错了会 fallback 成原串,不会崩。

#### C++ 端

```cpp
#include "dbg.h"

QSG_DBG("reveal", "playerShowed: %s phase=%d", qPrintable(player->objectName()), player->getPhase());
QSG_DBG("phase-flow", "EventPhaseStart fired for %s", qPrintable(player->objectName()));
```

- `QSG_DBG(category, fmt, ...)` 是 `QString::asprintf` 风格(支持 `%s/%d/%f`,
  字符串拿 `qPrintable()`)。
- 头文件 `src/util/dbg.h`,**任意 .cpp 都能 include**(已在 engine.pri 里)。

### 2. 起游戏 + 实时看

```powershell
.\scripts\build.ps1 -Deploy -Run -Tail
```

`-Tail` 会:
1. 编 + 部署 + 起游戏(`-Run`)
2. 在**新 PowerShell 窗口**等 `record/debug-*.log` 出现(60s 超时)
3. 出现后 `Get-Content -Wait` 实时刷新日志

新窗口在游戏运行期间一直跟。退游戏后日志文件仍在,可以反复看。

C++ 改动需要重新编(`-Deploy` 默认 build),纯 Lua 埋点只需要 deploy(脚本会
自动同步 lua 目录)。

**`-Run` 是同步的!**:`build.ps1 -Run` 会**阻塞等到游戏窗口关闭**才返回。也就是说
"Bash 命令完成"等价于"用户已经关掉游戏" —— **不是**"游戏刚起来,可以让用户去测了"。
如果用前台 Bash 跑 `build.ps1 -Deploy -Run -Tail`,在它返回之前你看不到任何东西、
也不能跟用户对话。

推荐姿势:用 `run_in_background: true` 把它丢后台。这样:
- 编完 + 游戏窗口出现后,**仍然**收不到通知(因为命令本身没退);用户测完关游戏才
  收到 task-notification。
- 但你可以在等待期间继续跟用户对话、读其它文件、提前看部署目录的 record/ 等。
- 收到 task-notification = 游戏已退出 = 现在可以读 `record/debug-*.log`。

**不要**:
- 用 `sleep 60` 之类等"游戏起来" —— 没意义,`-Run` 是同步的,sleep 完游戏可能
  还在跑;且短 sleep 已经被 harness 拦截。
- 把"Bash 命令返回"当成"游戏起来了"对用户说"游戏起来了,请测试" —— 实际上那时
  游戏已经被用户关掉了。

### 3. 看日志 —— **必须等用户指令**

游戏起来后 **不要主动 Read 日志文件**。用户在新窗口里实时看,他自己掌握节奏:
对局没结束、没看出问题、想再多跑两轮的时候,我不该突然抢着读文件分析。

只有当用户**明确说**"看一下日志/分析一下/帮我看看为什么 X"之类的话,才去读
`record/debug-*.log`。task-notification(后台任务完成)**不是**让你去读日志的信号 ——
它只是说游戏退出了。

读日志,定位问题。日志格式:

```
[HH:MM:SS][category] message
```

按 category 过滤(在新 tail 窗口 Ctrl+C 后):
```powershell
Get-Content record\debug-<stamp>.log | Select-String '\[reveal\]'
```

### 4. 收尾:revert 埋点 ← **重要**

埋点是**临时调查工具**,不能跟正常 commit 混。调完一定要主动问用户:

> 调查告一段落了,要把这次加的埋点 revert 掉吗?(`git checkout -- <被改的文件>`,
> 或单独 `git stash` 起来留作下次复用)

- 用户说要 revert → 跑 `git diff --name-only` 列出动过的文件,逐个 `git checkout --`。
- 用户说留着 → 别动,但**不要**把埋点跟功能改动放一个 commit。

部署目录的 `record/debug-*.log` 文件不需要清,自然按时间堆积,要不要清自己决定。

## 关于 category 命名约定

历史用过的 category(保持一致性):

| category | 用途 |
|---|---|
| `reveal` | 国战/暗将亮将相关决策 |
| `ai-card` | AI 出牌/打牌决策 |
| `ai-skill` | AI 技能选择 |
| `phase-flow` | 阶段推进、回合切换 |
| `trigger` | 技能触发链路 |
| `room` | Room/服务端状态变化 |
| `network` | 客户端/服务端通信 |

新场景没匹配的就新起一个,但保持**短、小写、连字符**。

## 边角

- `sgs.dbg` 在 `lua/sanguosha.lua` 里 `dofile "lua/lib/dbg.lua"` 早期 require,
  所有 lua 模块加载前就可用。
- `QSG_DBG` 头文件 `src/util/dbg.h`,实现 `src/util/dbg.cpp`,通过线程安全
  `QMutex` 序列化写文件。
- 文件名 `record/debug-<YYYYMMDD-HHMMSS>.log`,按进程启动时戳。Lua 和 C++ 端
  各自独立创建,**同一局会有两个文件** —— 一个是 lua 写的,一个是 C++ 写的。
  如果两端都埋了点要看,两个都 tail(或 `Get-Content` 多文件 merge by time)。
- `-Tail` 只 tail **最新一个**(LastWriteTime 排序),通常游戏起后只有一个新文件;
  如果同时跑 lua 和 C++ 埋点,可能要手动 tail 第二个文件。
