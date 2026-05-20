# 服务端运行日志设计

> 关联前序工作:`2026-05-19-crash-handler-improvement-design.md`、`2026-05-20-hang-report-and-crash-config-design.md`。本设计在崩溃报告 zip 之外补齐「服务端运行期视角」的诊断信息。

## 背景与动机

目前 QSanguosha 排查问题的信息源只有两个:

- **崩溃 dump + summary**:`crashhandler` 已实现,记录崩溃终点(走栈、Qt 版本、build id、对局快照)。
- **录像 record**:`src/util/recorder.cpp` 客户端/服务端各自记录的协议流,回放器可重建画面。

中间断了一层 ——「服务端为什么做了那个决定?中间有没有 warning?」**目前完全没有留痕**:

- `qWarning` / `qCritical` 默认走 stderr,Windows GUI 程序看不到。
- 大厅级事件(玩家进出、版本不匹配)、房间生命周期、Lua/AI 异常,运行完即蒸发。
- 客户端弹「不能载入图片 `roles/-5.png`」时,服务端那一刻在做什么、为什么广播了空 role,**无法追溯**。

需要一份**操作视角的纯文本日志**,与录像(画面视角)互补。

## 与录像的边界划分

| 内容 | 录像 | 服务端日志 |
|---|:-:|:-:|
| 协议消息(广播/请求/响应) | ✅ 全量 | ❌ 不重复 |
| qWarning / qCritical | ❌ | ✅ |
| 异常分支命中(空 role 之类) | ❌ | ✅ 显式 sanity log |
| Lua 报错 / AI 异常 | ❌ | ✅ |
| 资源加载失败 | ❌ | ✅ |
| 阶段切换、阵亡、胜负 | 隐含在协议流里 | ✅ 显式一行 |
| 玩家加入/退出大厅 | ❌(还没开局) | ✅ |
| 服务器配置 | ❌ | ✅ 开头一次性 |

**职责正交,时间戳对齐**。排查时 server log 先定位事件,需要看画面时再翻录像。

## 文件位置与命名

```
<部署目录>/logs/server-20260520-143027-20260420-c123cdbb.log
                       ^^^^^^^^^^^^^^^^^ ^^^^^^^^ ^^^^^^^^
                       启动时刻         版本     build id
```

- 目录 `logs/`(若不存在则创建)。
- 文件名前缀 `server-` 区分于将来可能的其他 log 类型。
- 时间戳到秒,版本号从 `Sanguosha->getVersionNumber()`,build id 从 `crashhandler.cpp::g_buildId`。

## 文件粒度:每次服务器启动一个

不是每局对局一个。理由:

- 大厅里频繁开关房间,per-game 切文件运维麻烦。
- 关键事件(扩展加载、玩家进出、对局间隙的 warning)发生在「开局之前/之间」,per-game 文件会切掉这段。
- 崩溃常发生在对局间隙,per-game 日志会切到没人的文件。

一次 server 进程生命周期 = 一份 log 文件,跨多局对局。

## 轮转

- 启动时扫 `logs/server-*.log`,按文件名时间戳升序排。
- 超过 `LogFilesToKeep` 条(默认 10,走 `config.ini`)则删最老的几个。
- 然后打开新文件,写 banner。

## 文件结构

### 头部 banner(server 启动时一次性写入)

```
==== QSanguosha 服务端日志 ====
启动时间: 2026-05-20 14:30:27
版本: 20260420
Build ID: c123cdbb
Qt: 5.14.2 (MinGW 7.3.0 x86_64)
工作目录: E:\games\QSanguosha-local

==== 服务器配置 ====
[复用 Settings::buildGameConfigSummary() 的输出 —— 模式、扩展、开关、AI 延时、禁将单]

==== 启动加载 ====
扩展包: standard, wind, fire, ... (45 个)
Lua 扩展: kearjsrg, newgenerals, ... (12 个)
```

### 运行期日志行格式

```
[hh:mm:ss.mmm] [<context>] <level> <message>
```

- 时间戳:本地时间到毫秒。
- `<context>`:可选,典型有:
  - `[lobby]` 大厅级
  - `[room sgs-room-1]` 单房间
  - `[room sgs-room-1 +18m16.1s]` 该房间正在录像时,**多带「距 record 开始多久」的相对偏移** —— 排查时用 mm:ss seek 到录像对应位置即可
  - 全局事件可省略 context
- `<level>`:`INFO` / `WARN` / `ERROR` 三档,源自 Qt 的 `QtDebugMsg/QtWarningMsg/QtCriticalMsg`,加上我们显式写的事件。

示例:

```
[14:43:55.302] [room sgs-room-1]                开始录像 → records/2026-05-20_14-43-55_room1.txt
[14:51:03.117] [room sgs-room-1 +7m07.8s]  INFO 阵亡: sgs5 (kingdom=god, general=zuoci_god)
[15:02:11.448] [room sgs-room-1 +18m16.1s] WARN victim sgs5 role empty at broadcastProperty
[15:02:11.450]                             WARN QPixmap 加载失败: image/system/roles/-5.png
[15:08:42.881] [room sgs-room-1]                对局结束 (胜方: 反贼) 录像存档完成
```

### 尾部(干净退出时写)

```
==== 服务器关闭 ====
关闭时间: 2026-05-20 17:42:13
本次运行: 3h11m46s, 共开 7 局, 错误 0 / 警告 3
```

**缺这段就知道是异常结束**(崩溃 / 进程被杀)。

## 必须捕获的事件清单

### 通过 `qInstallMessageHandler` 自动落盘

所有 `qDebug` / `qWarning` / `qCritical` 全部写日志(`qDebug` 仅 Debug 构建写,Release 跳过避免噪音)。
`qFatal` 转 `ERROR` 写一条后 fall through 默认中止流程,让 crashhandler 接管。

### 显式埋点 —— 大厅级

- 玩家连接 / 断开 / 超时
- 密码错误、版本不匹配、被 ban
- server 启停

### 显式埋点 —— 房间级

- 房间创建 / 关闭
- 开始录像(打印 record 文件名)
- 开局(模式、人数、玩家列表)
- 阵亡(victim、kingdom、general、当前 role)
- 对局结束(胜方、最终 role 分布)
- 回合超时
- AI 替补

### 显式埋点 —— sanity 检查

针对已知 edge case 显式 warn,例如:

```cpp
if (Config.EnableHegemony && victim->getRole().isEmpty()) {
    qWarning("[hegemony] victim %s role empty at killPlayer broadcast! "
             "kingdom=%s, general=%s, general2=%s",
             qPrintable(victim->objectName()),
             qPrintable(victim->getKingdom()),
             qPrintable(victim->getGeneralName()),
             qPrintable(victim->getGeneral2Name()));
}
```

新发现的 edge case 都按这个模板加。

### 显式埋点 —— Lua / AI

- `lua_pcall` 失败:打印 Lua 报错 + 当前武将 / 触发 skill 名
- AI 抛 C++ 异常(`ai.cpp` catch 处)

### 不记录什么

- 每张牌的使用 / 每次 phase tick(噪音爆炸,录像里都有)
- 心跳包、简单查询
- AI 思考过程(单独开关 `LogAiThinking` 时再开,默认关)

## 与录像的对位 —— 第一层(本期实现)

每条日志行的 context 段,若该房间**正在录像**,自动追加 `+mm:ss.s` 偏移,值为「写日志的瞬间」距「该房间 record 开始的瞬间」的毫秒差。

实现:`Room` 持有 `QElapsedTimer m_recordStartedAt`,`startRecorder` 时 `start()`,写 log 时格式化 `elapsed()`。

**排查动线**(只有第一层就够覆盖 80% 场景):

1. 解 zip → 读 `server.log`
2. grep 警告 / 错误,锁定时间窗
3. log 行已经写了 `+18m16.1s`,直接在任何 replayer 里手动 seek 到 18:16,画面对上

## 与录像的对位 —— 第二层(后续单独立项,本期不做)

`.markers.txt` sidecar 文件 + replayer 书签面板,详见末尾「后续工作」一节,本期 spec 只占位。

## 崩溃 zip 打包

`crashhandler` 的 `launchReporter` 增加一个参数 `argv[6] = serverLogPath`,把**当前进程的 server.log** 复制到 dmp 同目录(类似 `copyConfigIni` 的做法),crashreporter 端 zip 时按 `dmp / txt / record / config.ini / server.log` 一起打包,readme 里说明这个文件作用。

每场 record 只带「当前那场」(保持现状,不打包整个 server 生命周期的 record 历史);需要更早某局的 record 时,server log 里有完整的「开始录像 → 文件名」登记,可单独问用户索取。

## 实现拆解(C++ 层)

新建文件:

- `src/util/serverlog.h`:接口声明
- `src/util/serverlog.cpp`:`QFile` 单例 + `qInstallMessageHandler` 实现

接口:

```cpp
namespace ServerLog {
    // server 进程启动早期(在 Settings::init 之后、监听之前)调一次
    void init();

    // 干净退出前调一次,写收尾段落、关文件
    void shutdown();

    // 显式埋点 API,context 可空
    void info(const QString &context, const QString &msg);
    void warn(const QString &context, const QString &msg);
    void error(const QString &context, const QString &msg);

    // 取当前日志文件绝对路径,crashhandler 打包时用
    QString currentLogPath();
}
```

`Room` 配套加一个 helper(可放 `room.h` 内联):

```cpp
QString Room::logContext() const; // 返回 "room <id>" 或 "room <id> +mm:ss.s"
```

埋点处统一 `ServerLog::warn(room->logContext(), ...)`。

`qInstallMessageHandler` 注册的 handler 内部按 `QtMsgType` 分发到 `info/warn/error`,context 段为空(Qt 警告通常不携带房间信息)。

## 已知边界 / 非目标

- **不做线程安全的精细加锁**:Qt 5 的 `qInstallMessageHandler` 全局唯一,handler 内部用 `QMutex` 互斥即可。性能不是瓶颈(日志频率远低于网络消息频率)。
- **不做日志级别过滤配置**:全开。后续如果噪音过大再加 `LogLevel` 配置项。
- **不做日志压缩 / 异步落盘**:`QTextStream` flush 即可,文件操作开销在毫秒级,可接受。
- **不动 record 文件格式**:本期完全是新增 sidecar 信息源,record 一字不改。

## 后续工作(单独 spec,不在本期范围)

- 第二层对位:`.markers.txt` sidecar + replayer 时间轴书签面板
- 客户端日志(`client.log`):目前只对服务端有 log,客户端的 qWarning 仍然丢失。如果未来需要,可复用同一份 `serverlog` 模块,改名 `runtimelog`。
- 日志级别配置 / 模块化开关(`LogAiThinking` 等)
- 日志查看 UI:菜单里直接打开 `logs/` 文件夹 / 查看最近一条 log
