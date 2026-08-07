#include "addon-manager.h"
#include "vfs.h"
#include "base-resource.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <QStandardPaths>

#include <cstring>

#include <zlib.h>

AddonManager *AddonManager::instance()
{
    static AddonManager s_instance;
    return &s_instance;
}

AddonManager::AddonManager()
{
}

QString AddonManager::platformAddonsRoot()
{
#if defined(ANDROID)
    QString base = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    if (base.isEmpty())
        base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    return base + "/QSanguosha/addons";
#elif defined(QSAN_IOS) || defined(Q_OS_IOS) || defined(Q_OS_MAC)
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/addons";
#else
    return QDir::currentPath() + "/addons";
#endif
}

QString AddonManager::addonsDir() const
{
    return platformAddonsRoot();
}

QList<AddonInfo> AddonManager::addons() const
{
    return m_addons;
}

const AddonInfo *AddonManager::find(const QString &id) const
{
    for (int i = 0; i < m_addons.size(); ++i) {
        if (m_addons[i].id == id)
            return &m_addons[i];
    }
    return nullptr;
}

void AddonManager::init()
{
    // VFS 初始化:清空根,加入内置根(cwd),随后 addon 根逐层 prepend。
    // 必须在任何 VFS 查询(GetFileNames/DoLuaScript/skin-bank)之前。
    VFS::instance()->init();

    // 基础资源层:在 addon 扫描之前挂载,保证 addon 根(prepend)仍在其上。
    // 桌面平台为空操作。
    BaseResource::ensure();

    const QString root = addonsDir();
    QDir().mkpath(root);
    const QString cacheDir = root + "/.cache";
    QDir().mkpath(cacheDir);

    // 当前存在的 addon 压缩包(字母序)
    QStringList zips = QDir(root).entryList(QStringList() << "*.zip" << "*.addon",
                                            QDir::Files, QDir::Name);

    QSet<QString> currentIds;
    foreach (const QString &f, zips) {
        QString base = f;
        base.chop(QFileInfo(f).suffix().length() + 1); // 去掉 ".zip"/".addon"
        currentIds.insert(base);
    }

    // 清理已被删除 zip 的缓存(即"移除 addon")
    foreach (const QString &sub, QDir(cacheDir).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        if (!currentIds.contains(sub))
            QDir(cacheDir + "/" + sub).removeRecursively();
    }

    m_addons.clear();
    foreach (const QString &f, zips) {
        const QString base = f.left(f.length() - QFileInfo(f).suffix().length() - 1);
        const QString zipPath = root + "/" + f;
        const QString destDir = cacheDir + "/" + base;

        bool needExtract = true;
        QFileInfo zfi(zipPath);
        const QString mark = destDir + "/.extracted";
        if (QFile::exists(mark) && QFileInfo(mark).lastModified() >= zfi.lastModified())
            needExtract = false;

        if (needExtract) {
            QDir(destDir).removeRecursively();
            QDir().mkpath(destDir);
            if (!extractZip(zipPath, destDir)) {
                // 解压失败:保留损坏包标记,避免每次启动都重试
                QFile fout(mark);
                if (fout.open(QIODevice::WriteOnly))
                    fout.write("broken");
                QDir(destDir).removeRecursively();
                continue;
            }
            // 剥离顶层单目录(允许把整包内容放在一个同名子目录里)
            QStringList dirs = QDir(destDir).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
            QStringList files = QDir(destDir).entryList(QDir::Files, QDir::Name);
            if (dirs.size() == 1 && files.isEmpty()) {
                QDir inner(destDir + "/" + dirs.first());
                foreach (const QString &e, inner.entryList(QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot, QDir::DirsFirst)) {
                    bool ok = QFile::rename(inner.filePath(e), destDir + "/" + e);
                    if (!ok)
                        QFile::copy(inner.filePath(e), destDir + "/" + e);
                }
                inner.removeRecursively();
            }
            QFile fout(mark);
            if (fout.open(QIODevice::WriteOnly))
                fout.write("ok");
        }

        AddonInfo info;
        info.id = base;
        info.root = destDir;
        info.valid = QFileInfo(destDir).isDir() && QFile::exists(destDir + "/.extracted");
        parseMeta(info);
        m_addons << info;

        // 注册为 VFS 资源根(高优先级);addon 根在字母序上靠后注册,
        // 经 VFS::addRoot 的 prepend 语义,名字靠后的 addon 优先。
        if (info.valid)
            VFS::instance()->addRoot(info.root);
    }
}

void AddonManager::parseMeta(AddonInfo &info) const
{
    info.name = info.id;
    info.version = "";
    info.author = "";
    info.description = "";

    QFile f(info.root + "/addon.txt");
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return;
    while (!f.atEnd()) {
        QString line = QString::fromUtf8(f.readLine()).trimmed();
        if (line.isEmpty() || line.startsWith('#'))
            continue;
        int eq = line.indexOf('=');
        if (eq < 0)
            continue;
        const QString key = line.left(eq).trimmed();
        const QString value = line.mid(eq + 1).trimmed();
        if (key == "name")
            info.name = value;
        else if (key == "version")
            info.version = value;
        else if (key == "author")
            info.author = value;
        else if (key == "description")
            info.description = value;
    }
}

// ---------------------------------------------------------------------------
// 极简 ZIP 解压(STORE + DEFLATE),基于 zlib。仅供 addon 加载使用。
// ---------------------------------------------------------------------------

static QByteArray inflateRaw(const QByteArray &input)
{
    z_stream strm;
    std::memset(&strm, 0, sizeof(strm));
    if (inflateInit2(&strm, -MAX_WBITS) != Z_OK)
        return QByteArray();

    strm.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(input.constData()));
    strm.avail_in = static_cast<uInt>(input.size());

    QByteArray out;
    QByteArray chunk(16384, '\0');
    int ret = Z_OK;
    do {
        strm.next_out = reinterpret_cast<Bytef *>(chunk.data());
        strm.avail_out = static_cast<uInt>(chunk.size());
        ret = inflate(&strm, Z_NO_FLUSH);
        const uInt produced = static_cast<uInt>(chunk.size()) - strm.avail_out;
        if (produced > 0)
            out.append(chunk.constData(), produced);
    } while (ret == Z_OK || ret == Z_BUF_ERROR);

    inflateEnd(&strm);
    if (ret != Z_STREAM_END)
        return QByteArray();
    return out;
}

static quint32 rd32(const uchar *p)
{
    return (quint32)p[0] | ((quint32)p[1] << 8) | ((quint32)p[2] << 16) | ((quint32)p[3] << 24);
}

static quint16 rd16(const uchar *p)
{
    return (quint16)(p[0] | (p[1] << 8));
}

bool AddonManager::extractZip(const QString &zipPath, const QString &destDir)
{
    QFile f(zipPath);
    if (!f.open(QIODevice::ReadOnly))
        return false;
    const QByteArray data = f.readAll();
    f.close();

    const uchar *buf = reinterpret_cast<const uchar *>(data.constData());
    const qsizetype size = data.size();
    if (size < 22)
        return false;

    // 定位 EOCD(从尾部向前找 PK\x05\x06)
    int eocd = -1;
    for (int i = size - 22; i >= 0; --i) {
        if (buf[i] == 0x50 && buf[i + 1] == 0x4b && buf[i + 2] == 0x05 && buf[i + 3] == 0x06) {
            eocd = i;
            break;
        }
    }
    if (eocd < 0)
        return false;

    const int entryCount = rd16(buf + eocd + 10);
    const int cdOffset = (int)rd32(buf + eocd + 16);

    int p = cdOffset;
    for (int n = 0; n < entryCount; ++n) {
        if (p + 46 > size)
            return false;
        if (buf[p] != 0x50 || buf[p + 1] != 0x4b || buf[p + 2] != 0x01 || buf[p + 3] != 0x02)
            return false;

        const int method = rd16(buf + p + 10);
        const int compSize = (int)rd32(buf + p + 20);
        const int nameLen = rd16(buf + p + 28);
        const int extraLen = rd16(buf + p + 30);
        const int commentLen = rd16(buf + p + 32);
        const int localOffset = (int)rd32(buf + p + 42);

        QString name = QString::fromUtf8(reinterpret_cast<const char *>(buf + p + 46), nameLen);
        p += 46 + nameLen + extraLen + commentLen;

        // 目录条目
        if (name.endsWith('/')) {
            QDir().mkpath(destDir + "/" + name);
            continue;
        }

        // 路径穿越防护
        QString clean = name;
        clean.replace('\\', '/');
        if (clean.startsWith('/') || clean.contains("../") || clean == "..")
            continue;

        if (localOffset + 30 > size)
            continue;
        const uchar *lh = buf + localOffset;
        if (lh[0] != 0x50 || lh[1] != 0x4b || lh[2] != 0x03 || lh[3] != 0x04)
            continue;
        const int lnameLen = rd16(lh + 26);
        const int lextraLen = rd16(lh + 28);
        const int dataOffset = localOffset + 30 + lnameLen + lextraLen;
        if (dataOffset + compSize > size)
            continue;

        const QByteArray raw(reinterpret_cast<const char *>(buf + dataOffset), compSize);
        QByteArray out;
        if (method == 0)
            out = raw;
        else if (method == 8)
            out = inflateRaw(raw);
        else
            continue;

        const QString outPath = destDir + "/" + clean;
        QDir().mkpath(QFileInfo(outPath).absolutePath());
        QFile of(outPath);
        if (of.open(QIODevice::WriteOnly))
            of.write(out);
    }
    return true;
}
