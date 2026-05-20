#ifndef _SERVER_LOG_H
#define _SERVER_LOG_H

// 服务端运行日志。与崩溃 dump(终点)和录像(画面)互补,记录 qWarning /
// 房间生命周期事件 / 异常分支等「操作视角」的诊断信息。
//
// 详细设计:docs/specs/2026-05-20-server-log-design.md

#include <QString>

namespace ServerLog {

// 进程启动早期(Settings::init 之后、监听之前)调一次。
// 创建 logs/ 目录、轮转旧日志、打开新文件、写 banner、装 qInstallMessageHandler。
void init();

// 干净退出前调一次。写收尾段、卸 handler、关文件。
// 缺尾的日志文件即「异常退出」—— 排查时一眼可辨。
void shutdown();

// 显式埋点 API。context 为空串时只输出 [时间戳] 级别 msg;否则
// 输出 [时间戳] [context] 级别 msg。
void info(const QString &context, const QString &msg);
void warn(const QString &context, const QString &msg);
void error(const QString &context, const QString &msg);

// 由 Room::gameOver 调用,累加本次 server 生命周期的对局计数,
// 收尾段写出时一并打印。
void noteGameEnded();

// 当前 log 文件绝对路径,crashhandler 打包时用。未 init 返回空串。
QString currentLogPath();

} // namespace ServerLog

#endif // _SERVER_LOG_H
