# 卡死手动上报 + 崩溃报告附带游戏配置 设计稿

日期:2026-05-20
状态:设计稿,待实现

## 背景

现有崩溃报告器(`src/util/crashhandler.cpp` + `crashreporter/`)只在「有异常」时触发 —— SEH 访问违例、`std::terminate`、`SIGABRT`。今天调查国战拆暗将卡死(`client.cpp:982` 那个客户端判空 bug)时撞到的痛点:

1. **卡死没有异常,报告器不会动**。玩家只能口头说「卡住了」,开发者得自己复现 + 挂 gdb 抓栈。
2. 即便能抓到崩溃报告,摘要里**缺少「玩家当时啥模式、开了哪些包、什么 AI 延迟」**这类对复现至关重要的信息。
3. 当前 zip 里没有 `config.ini`,排查同模式同配置的回归只能靠看摘要里零散字段。

本设计扩展 crash handler:加一个**玩家手动触发**的卡死上报入口,并把**游戏配置**(模式 / 启用包翻译版 / 双将/暗将/国战/同将开关 / AI 延迟等)和**完整 `config.ini`** 一并塞进上报 zip。配置增强对崩溃同样生效,顺手把崩溃报告整体加强。

## 目标

- 玩家在游戏卡死、**UI 线程仍存活**的情况下,**菜单一点**就能生成跟崩溃同款的诊断包(全线程 minidump + 摘要 + config.ini)。
- 上报包内容明显区分「崩溃」与「卡死」,reporter 弹窗文案对应调整。
- 崩溃/卡死摘要 txt 新增「游戏配置」一节,含游戏模式、四个模式开关、AI 延迟、操作不限时、启用扩展包**中文翻译版**列表。
- zip 里附带**完整 `config.ini`**(原文件,字节级保真)。
- **零误报、零回归**:不引入任何自动检测;若哪一步失败(配置暂存为空、配置文件复制失败),只让对应内容缺失,不影响主流程。

## 非目标

- **不做自动看门狗**。讨论中评估过两个变种(服务端「等 AI 超时」、客户端「静默 + 空闲」),前者抓不到无懈可击这类「等真人」卡死(`_askForNullification` 的 race 永远只问真人),后者实现量大、暂不引入。
- **不处理 UI 线程整个冻住**的情况。本方案触发依赖菜单可点击;UI 也卡死的场景 Windows 自己会弹「未响应」、可让玩家走任务管理器 dump,不归本方案管。
- **不做快捷键**。只加菜单项,避免占键位。

## 一、触发入口

- 位置:主窗口 `帮助` 菜单,新菜单项 `上报卡死/无响应`。
- 槽函数体:仅一行 `CrashHandler::reportHang()`,无任何 Qt 状态依赖。
- 不弹「你确定要上报吗」确认框 —— 玩家既然主动点了就上报,后续 reporter 弹窗本身就是确认环节。

## 二、上报后端 `CrashHandler::reportHang()`

新公开函数,逻辑与现有 `handleCrash` 高度同构,差异如下:

| 行为 | `handleCrash`(崩溃) | `reportHang`(卡死) |
|---|---|---|
| 触发上下文 | 异常处理 | 主线程菜单槽 |
| `EXCEPTION_POINTERS` | 真实异常 | `nullptr`(`writeMiniDump` 已有合成逻辑) |
| `g_handling` 锁 | 设置后不清(进程将 `_exit`) | **用局部 once 标志防重入,函数返回前清掉**(进程继续,后续真崩溃仍要能报) |
| 进程退出 | terminate/SIGABRT 路径会 `_exit(3)` | **不退出**(让玩家自己关) |
| 摘要 `崩溃类型` 字段 | `SEH` / `terminate` / `SIGABRT` | `卡死(玩家手动上报)` |
| 异常码/地址行 | 写 | **跳过** |
| 模块/偏移行 | 写 | **跳过**(没异常地址) |
| Lua 调用栈 | 当前线程 == Lua 线程才追加 | 同上(从主线程触发,通常不会追加) |
| `config.ini` 复制 | **新增,见下** | 同 |
| `crashreporter.exe` 启动 | 同一套命令行 | 同一套命令行 |

`reportHang()` 不进入「不可恢复」状态,任何一步失败(写 dump 失败、复制 config 失败、reporter 起不来)都静默继续,绝不弹错。

## 三、`crashreporter.exe` 区分崩溃 vs 卡死

启动时读 `.txt` 摘要首段,在 `崩溃类型:` 行匹配。规则:
- 包含「卡死」→ 视为卡死上报,标题/正文文案改为「游戏无响应诊断信息」「请把此 zip 发给开发者」之类。
- 否则按现有崩溃文案。

打包逻辑、zip 文件名、复制路径按钮等行为完全不变。

## 四、摘要新增「游戏配置」节

`writeSummary` 写完现有内容后,若 `g_gameConfig` 非空,追加:

```
==== 游戏配置 ====
游戏模式: 跑得快(02p)
双将模式: 关  暗将模式: 关  国战模式: 开  同将模式: 关
AI 出牌延迟: 1000 ms
阵亡后 AI 延迟覆写: 关(0 ms)
操作不限时: 开
启用扩展包(125):
  标准包, 风包, 火包, 林包, 山包, 一将成名2011, 一将成名2012, ...
```

枚举到的 Config 字段(暂列,具体在实现时按 `Settings.h` 对齐):

- `GameMode` —— 翻译后的中文模式名 + 原始 code(如 `跑得快(02p)`)
- `Enable2ndGeneral` / `EnableBasara` / `EnableHegemony` / `EnableSame` —— 四个模式开关,「开/关」标注
- `OriginAIDelay` / `AlterAIDelayAD` / `AIDelayAD` —— AI 延迟与阵亡后覆写
- `OperationNoLimit` / `OperationTimeout` —— 不限时开关与超时秒数
- `MaxHpScheme` / `Scheme0Subtraction` —— 体力上限方案
- `EnableLuckCard` / `RandomSeat` / `EnableCheat`
- `EnabledPackages` —— **每个包 `Sanguosha->translate()` 翻成中文**,失败用 objectName 兜底,逗号分隔(过长可分行,在 80 列附近软换)

字段顺序与人类阅读习惯对齐:模式 → 模式细节 → AI → 时间 → 杂项 → 包列表(放最后,可能很长)。

### 暂存机制(关键安全约束)

`crashhandler.cpp` 跑在**崩溃上下文**里,刻意只用 Win32 API,**不碰 Qt/Engine** —— 崩溃后 Qt 内部状态可能已被破坏,调用 `Sanguosha->translate()` 二次崩溃概率不低。

故采用与现有 `setVersion`/`setGamePhase`/`setLuaState` 同套路的**预暂存**:

```cpp
// crashhandler.h
namespace CrashHandler {
    // 由 Qt 侧在「Qt 状态正常」的时刻调用,把已格式化好的 UTF-8 配置摘要
    // 暂存进固定缓冲区。崩溃/卡死写摘要时原样吐出 —— 不再触碰 Engine/Config。
    // 16KB 上限,够 100+ 个包名的中文翻译。
    void setGameConfig(const char *utf8);
}
```

```cpp
// crashhandler.cpp
char g_gameConfig[16384] = {0};

void setGameConfig(const char *utf8) {
    if (utf8 && utf8[0]) lstrcpynA(g_gameConfig, utf8, sizeof(g_gameConfig));
    else g_gameConfig[0] = 0;
}
```

调用点(Qt 侧):

1. **`Settings::init()` 末尾**(settings.cpp:290 附近):游戏启动、白名单/`Config.BanPackages` 算完,**初始**暂存。此时 `Sanguosha` 已构造、包已注册、翻译表已加载,可放心调 `Sanguosha->translate()` 与遍历包。
2. **`ServerDialog::config()` 末尾**(server.cpp:1504 `Config.sync()` 之后):玩家改完选包/模式/延迟,**重新**暂存。

格式化函数 `QByteArray buildGameConfigSummary()` 在 `settings.cpp` 实现、`settings.h` 暴露声明(放 `Settings` 类外,作为同文件命名空间下的自由函数即可),两处调用都走它,保证两边格式严格一致。**返回 `QByteArray` 是为了 UTF-8 字节流直接交给 C API**,中间不经 QString。

调用方共用同一段「构造 + 暂存」骨架:

```cpp
// settings.cpp 末尾(或 settings.h 暴露)
inline void stashGameConfigForCrash() {
    QByteArray ba = buildGameConfigSummary();
    CrashHandler::setGameConfig(ba.constData());
}
```

两个调用点各自 `#include "settings.h"` 后调 `stashGameConfigForCrash()` 一行即可。

如果 `setGameConfig` 一次都没调过就崩了(极早期崩溃),`g_gameConfig` 为空 → 摘要里不写「游戏配置」节,无回归。

## 五、`config.ini` 入 zip

`handleCrash` / `reportHang` 写完 dmp/txt 后,在 `launchReporter` 之前:

```cpp
// 复制 config.ini 到 dmp\<prefix>-config.ini,失败静默(老用户首次启动 config.ini 可能还没生成)
wchar_t cfgDst[MAX_PATH];
wsprintfW(cfgDst, L"%s-config.ini", prefix);
CopyFileW(L"config.ini", cfgDst, FALSE);
```

`launchReporter` 命令行加**第 5 个参数**:

```
crashreporter.exe "<dmp>" "<txt>" "<record>" "<buildid>" "<config.ini 路径>"
```

`crashreporter/main.cpp` 解析时第 5 个参数缺失视为空(兼容老调用)、文件不存在跳过、存在就纳入 zip。zip 内文件名建议直接 `config.ini`(去掉前缀,跟玩家本地的名字一致,方便开发者还原)。

## 六、改动文件清单与体量

| 文件 | 改动 | 估算 |
|---|---|---|
| `src/util/crashhandler.h` | +`reportHang()` +`setGameConfig()` 声明 | +6 行 |
| `src/util/crashhandler.cpp` | +`g_gameConfig` 缓冲;`writeSummary` 写配置节、跳过无异常字段;`handleCrash`+`reportHang` 复制 config.ini;`launchReporter` 加第 5 参数;`reportHang` 函数体 | +80 行 |
| `src/core/settings.cpp` | +`buildGameConfigSummary()` 静态函数;`init()` 末尾调一次 `setGameConfig` | +50 行 |
| `src/server/server.cpp` | 对话框 OK 末尾再调一次 `setGameConfig`(用同一个 settings.cpp 暴露的 helper) | +3 行 |
| `src/dialog/mainwindow.h/.cpp/.ui` | `帮助` 菜单加项 + 槽 | +15 行 |
| `crashreporter/main.cpp` | 解析第 5 个参数;读摘要 `崩溃类型:` 切文案;zip 多打一个 `config.ini` | +30 行 |

总计约 +180 行,无删除,无既有行为回归。

## 七、故意不做 / 已知限制

- **不做自动检测**(原因见非目标)。
- **不处理 UI 整冻死**(原因见非目标)。
- **Lua 调用栈对卡死意义有限**:卡死时菜单槽运行在主线程,而对局逻辑在 `RoomThread`。现有 `appendLuaStack` 只读当前线程的 Lua,所以卡死上报里通常不会有 Lua 栈。**不为此扩展**(读异线程 Lua 状态不安全,且 minidump 已抓全栈,离线 `unpack-crash.ps1` 后续可独立加跨线程 Lua walk)。
- **翻译缺失**:`Sanguosha->translate()` 找不到中文时回落 objectName,不阻断上报。
- **`config.ini` 不存在**(老用户首次运行)`CopyFileW` 失败、reporter 跳过,不影响其他材料。
- **暂存时机**:若玩家从未打开过选包对话框、且崩在 `Settings::init()` 完成之前,配置节会缺失。极端少见。

## 八、验证方法

1. **菜单触发上报**:启动游戏 → `帮助 → 上报卡死` → 检查 `dmp\` 下生成 `.dmp` / `.txt` / `-config.ini` 三件套,reporter 弹窗按「卡死」文案显示,zip 含全部三个文件。
2. **崩溃路径回归**:`-crashtest av` 触发访问违例,确认摘要仍正常,新增的「游戏配置」节有内容,zip 含 `config.ini`。
3. **配置随选包刷新**:启动 → 上报一次(看摘要里的包列表 A)→ 选包对话框关掉某个包 → 再上报一次(看包列表 B 少了那个) → 验证两次差异符合预期。
4. **离线解包**:`unpack-crash.ps1 <zip>` 解包后,确认 `config.ini` 在解包目录、摘要正常显示「游戏配置」节、`crash-stackwalk` 全线程符号化正常。
5. **极早期崩溃**:用临时改动让 `Engine` 构造时 `abort()`,确认上报仍生成,只是「游戏配置」节缺失,无二次崩溃。

## 九、后续可扩展(本方案外)

- 跨线程 Lua 栈 walk(`unpack-crash.ps1` 侧,从 minidump 里的 `lua_State` 内存解析)。
- 客户端「静默 + 空闲」看门狗作为兜底自动检测(若手动上报使用率不足时再加)。
- reporter 弹窗加「直接上传到 GitHub Issue」按钮(需要服务端)。
