#include "vfs.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSet>

VFS *VFS::instance()
{
    static VFS s_instance;
    return &s_instance;
}

VFS::VFS()
{
}

void VFS::init()
{
    m_roots.clear();
    // 内置根永远在最后兜底
    m_roots << QDir::currentPath();
}

void VFS::addRoot(const QString &absPath)
{
    const QString clean = QDir::cleanPath(absPath);
    if (clean.isEmpty() || !QFileInfo(clean).isDir())
        return;
    m_roots.prepend(clean);
}

QString VFS::resolve(const QString &relpath) const
{
    if (relpath.isEmpty())
        return QString();
    // 拒绝绝对路径与越界路径
    if (QFileInfo(relpath).isAbsolute() || relpath.contains(".."))
        return QString();

    for (int i = 0; i < m_roots.size(); ++i) {
        const QString p = m_roots.at(i) + "/" + relpath;
        if (QFile::exists(p))
            return p;
    }
    return QString();
}

bool VFS::exists(const QString &relpath) const
{
    return !resolve(relpath).isEmpty();
}

QStringList VFS::fileNames(const QString &dir, const QStringList &nameFilters) const
{
    QSet<QString> seen;
    QStringList names;
    for (int i = 0; i < m_roots.size(); ++i) {
        QDir d(m_roots.at(i) + "/" + dir);
        if (!d.exists())
            continue;
        const QStringList entries = d.entryList(nameFilters, QDir::Files, QDir::Name);
        for (int k = entries.size() - 1; k >= 0; --k) { // 高优先根先看到
            const QString &f = entries.at(k);
            if (seen.contains(f))
                continue;
            seen.insert(f);
            names.prepend(f);
        }
    }
    return names;
}

QByteArray VFS::readFile(const QString &relpath) const
{
    const QString path = resolve(relpath);
    if (path.isEmpty())
        return QByteArray();
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return QByteArray();
    return f.readAll();
}

QString VFS::resolveOrSelf(const QString &relpath)
{
    const QString p = VFS::instance()->resolve(relpath);
    return p.isEmpty() ? relpath : p;
}
