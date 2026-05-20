#include "serverlog.h"

#include "engine.h"
#include "settings.h"
#include "crashhandler.h"

#include <QFile>
#include <QMutex>
#include <QMutexLocker>
#include <QDateTime>
#include <QDir>
#include <QtGlobal>

// Task 4 在本文件内补 qInstallMessageHandler。

namespace {

QFile *g_logFile = nullptr;
QString g_logPath;
QMutex g_mutex;

QDateTime g_startTime;
int g_warnCount = 0;
int g_errorCount = 0;
int g_gameCount = 0;

QtMessageHandler g_prevHandler = nullptr;

// 是否要丢弃这条 qWarning 文本 —— 用于剔除资源固有的高频噪音,
// 否则真问题会被冲淡到看不见。
//   libpng warning: iCCP …  modded 资源里几乎每张 png 都报,与代码无关。
//   QPixmap::scaled: Pixmap is a null pixmap  皮肤资源缺失导致的 scale 空
//     位图,每次进房间 / 玩家连接都会触发,与代码无关、纯噪音。
bool shouldDropNoise(const QString &msg)
{
    return msg.contains(QStringLiteral("libpng warning: iCCP"))
        || msg.contains(QStringLiteral("QPixmap::scaled: Pixmap is a null pixmap"));
}

// 统一落盘。WARN/ERROR 累加计数器,收尾段用。
// 直接走 QFile::write + UTF-8 QByteArray,不经 QTextStream —— QTextStream
// 的 operator<<(const char *) 在 Windows + MinGW 上有坑,字面量中文会按
// local codec 解码后再用 setCodec 编码,绕路出乱码。
void writeLine(const char *level, const QString &context, const QString &msg)
{
    QMutexLocker locker(&g_mutex);
    if (!g_logFile || !g_logFile->isOpen())
        return;

    QString line = QDateTime::currentDateTime().toString("[hh:mm:ss.zzz] ");
    if (!context.isEmpty()) {
        line += QLatin1Char('[');
        line += context;
        line += QStringLiteral("] ");
    }
    line += QString::fromLatin1(level);
    line += QLatin1Char(' ');
    line += msg;
    line += QLatin1Char('\n');

    g_logFile->write(line.toUtf8());
    g_logFile->flush();

    if (level[0] == 'W')
        ++g_warnCount;
    else if (level[0] == 'E')
        ++g_errorCount;
}

// Qt 全局消息 handler。把 qWarning/qCritical/qFatal 自动落盘;
// Debug 构建额外吃 qDebug;链式调用上一个 handler(默认那个会输出到
// stderr / OutputDebugString,保留以便从 cmd 启动时仍可见)。
void qtMessageHandler(QtMsgType type, const QMessageLogContext &ctx, const QString &msg)
{
    // 资源固有的高频噪音(libpng iCCP 之类)直接丢弃,但仍链式传给原 handler
    // —— stderr 那边还是看得见,不影响别的诊断手段。
    if (shouldDropNoise(msg)) {
        if (g_prevHandler)
            g_prevHandler(type, ctx, msg);
        return;
    }

    QString line = msg;
    if (ctx.file)
        line += QString(" [%1:%2]").arg(QString::fromUtf8(ctx.file)).arg(ctx.line);

    switch (type) {
    case QtDebugMsg:
#ifdef QT_DEBUG
        writeLine("INFO ", QString(), line);
#endif
        break;
    case QtInfoMsg:    writeLine("INFO ", QString(), line); break;
    case QtWarningMsg: writeLine("WARN ", QString(), line); break;
    case QtCriticalMsg:
    case QtFatalMsg:   writeLine("ERROR", QString(), line); break;
    }

    if (g_prevHandler)
        g_prevHandler(type, ctx, msg);
}

} // anonymous namespace

namespace ServerLog {

void init()
{
    g_startTime = QDateTime::currentDateTime();
    g_warnCount = g_errorCount = g_gameCount = 0;

    QDir cwd = QDir::current();
    if (!cwd.exists("logs"))
        cwd.mkpath("logs");

    // 轮转:文件名时间戳升序 = 时间序,超过保留份数则删最老的若干个,
    // 给本次启动腾位置(注意是 >= keep,因为下面马上还要再开一个)。
    // keep <= 0 表示不限制份数。
    int keep = Config.LogFilesToKeep;
    if (keep > 0) {
        QDir logDir(cwd.absoluteFilePath("logs"));
        QStringList filters; filters << "server-*.log";
        QStringList existing = logDir.entryList(filters, QDir::Files, QDir::Name);
        while (existing.size() >= keep) {
            logDir.remove(existing.takeFirst());
        }
    }

    QString stamp = g_startTime.toString("yyyyMMdd-hhmmss");
    QString version = Sanguosha ? Sanguosha->getVersionNumber() : QStringLiteral("unknown");
    QString buildId = QString::fromUtf8(CrashHandler::buildId());
    g_logPath = cwd.absoluteFilePath(
        QString("logs/server-%1-%2-%3.log").arg(stamp, version, buildId));

    QMutexLocker locker(&g_mutex);
    g_logFile = new QFile(g_logPath);
    // 不带 QIODevice::Text:行尾自己用 '\n',避免 Windows 把 '\n' → "\r\n"
    // 时影响后续 raw 写入的字节计数。
    if (!g_logFile->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        delete g_logFile;
        g_logFile = nullptr;
        g_logPath.clear();
        return;
    }

    QString banner;
    banner += QStringLiteral("==== QSanguosha 服务端日志 ====\n");
    banner += QStringLiteral("启动时间: ") + g_startTime.toString("yyyy-MM-dd hh:mm:ss") + QLatin1Char('\n');
    banner += QStringLiteral("版本: ") + version + QLatin1Char('\n');
    banner += QStringLiteral("Build ID: ") + buildId + QLatin1Char('\n');
    banner += QStringLiteral("Qt: ") + QString::fromLatin1(qVersion()) + QLatin1Char('\n');
    banner += QStringLiteral("工作目录: ") + QDir::currentPath() + QStringLiteral("\n\n");
    banner += QStringLiteral("==== 服务器配置 ====\n");
    banner += QString::fromUtf8(buildGameConfigSummary());
    banner += QStringLiteral("\n\n");
    // 明确分割 banner / 运行期日志,方便人和 AI 一眼看出从哪里开始是事件流。
    // 顺带写出行格式:解析方按这个规则拆字段即可,不必再猜。
    banner += QStringLiteral("==== 运行期日志 ====\n");
    banner += QStringLiteral("# 行格式: [hh:mm:ss.zzz] [<context>] <LEVEL> <message>\n");
    banner += QStringLiteral("#   context 可省略;若房间正在录像,context 含 +mm:ss.s 偏移\n");
    banner += QStringLiteral("#   LEVEL = INFO | WARN | ERROR\n");
    g_logFile->write(banner.toUtf8());
    g_logFile->flush();

    // 文件就绪后再装 handler,避免 init 之前的 qWarning 进了空文件。
    g_prevHandler = qInstallMessageHandler(qtMessageHandler);
}

void shutdown()
{
    // 先卸 handler:此后再有 qWarning 走原 handler / stderr,不再触碰本文件
    qInstallMessageHandler(g_prevHandler);
    g_prevHandler = nullptr;
    {
        QMutexLocker locker(&g_mutex);
        if (g_logFile && g_logFile->isOpen()) {
            QDateTime now = QDateTime::currentDateTime();
            qint64 secs = qMax<qint64>(0, g_startTime.secsTo(now));
            int h = int(secs / 3600);
            int m = int((secs / 60) % 60);
            int s = int(secs % 60);
            QString tail;
            tail += QStringLiteral("\n==== 服务器关闭 ====\n");
            tail += QStringLiteral("关闭时间: ") + now.toString("yyyy-MM-dd hh:mm:ss") + QLatin1Char('\n');
            tail += QString::fromUtf8("本次运行: %1h%2m%3s, 共开 %4 局, 错误 %5 / 警告 %6\n")
                       .arg(h)
                       .arg(m, 2, 10, QLatin1Char('0'))
                       .arg(s, 2, 10, QLatin1Char('0'))
                       .arg(g_gameCount)
                       .arg(g_errorCount)
                       .arg(g_warnCount);
            g_logFile->write(tail.toUtf8());
            g_logFile->flush();
        }
    }

    QMutexLocker locker(&g_mutex);
    if (g_logFile) {
        g_logFile->close();
        delete g_logFile;
        g_logFile = nullptr;
    }
    g_logPath.clear();
}

void info(const QString &c, const QString &m)  { writeLine("INFO ", c, m); }
void warn(const QString &c, const QString &m)  { writeLine("WARN ", c, m); }
void error(const QString &c, const QString &m) { writeLine("ERROR", c, m); }

void noteGameEnded()
{
    QMutexLocker locker(&g_mutex);
    ++g_gameCount;
}

QString currentLogPath()
{
    QMutexLocker locker(&g_mutex);
    return g_logPath;
}

} // namespace ServerLog
