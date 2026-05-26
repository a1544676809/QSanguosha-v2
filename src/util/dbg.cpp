#include "dbg.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QMutex>
#include <QMutexLocker>

namespace QsgDbg {

static QFile *g_file = nullptr;
static QMutex g_mutex;

static QFile *ensureFile()
{
    if (g_file) return g_file;
    QDir().mkpath("record");
    const QString stamp = QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss");
    QFile *f = new QFile(QString("record/debug-%1.log").arg(stamp));
    if (!f->open(QIODevice::Append | QIODevice::Text)) {
        delete f;
        return nullptr;
    }
    g_file = f;
    return g_file;
}

void log(const char *category, const QString &message)
{
    QMutexLocker locker(&g_mutex);
    QFile *f = ensureFile();
    if (!f) return;
    const QString line = QString("[%1][%2] %3\n")
        .arg(QDateTime::currentDateTime().toString("HH:mm:ss.zzz"))
        .arg(QString::fromUtf8(category ? category : "?"))
        .arg(message);
    f->write(line.toUtf8());
    f->flush();
}

}
