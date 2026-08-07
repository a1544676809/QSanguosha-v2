#include "base-resource.h"
#include "vfs.h"
#include "addon-manager.h"

#include <QDir>
#include <QFile>
#include <QStandardPaths>

// 注释里的平台宏约定与 addon-manager.cpp 的 platformAddonsRoot 保持一致:
//   Android 用 GenericDataLocation
//   iOS( O_OS_IOS / QSAN_IOS)用 AppDataLocation(可写沙盒)
QString BaseResource::writableRoot()
{
#if defined(ANDROID)
    QString base = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    if (base.isEmpty())
        base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    return base + "/QSanguosha";
#elif defined(QSAN_IOS) || defined(Q_OS_IOS)
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
#else
    return QString();
#endif
}

QString BaseResource::unpackRoot()
{
    const QString root = writableRoot();
    return root.isEmpty() ? QString() : root + "/resources";
}

QString BaseResource::markerPath()
{
    const QString u = unpackRoot();
    return u.isEmpty() ? QString() : u + "/.base-ready";
}

QString BaseResource::zipPath()
{
    const QString root = writableRoot();
    return root.isEmpty() ? QString() : root + "/base-resources.zip";
}

void BaseResource::ensure()
{
    VFS *vfs = VFS::instance();

#if defined(ANDROID) || defined(QSAN_IOS) || defined(Q_OS_IOS)
    const QString root = writableRoot();
    const QString zip = zipPath();
    const QString unpack = unpackRoot();
    const QString marker = markerPath();
    if (root.isEmpty())
        return;
    QDir().mkpath(root);

    bool ready = QFile::exists(marker);
    if (QFile::exists(zip)) {
        // 发现 zip:无论是否已有标记,都重新解压(视作首次装载/资源更新)。
        QDir(unpack).removeRecursively();
        QDir().mkpath(unpack);
        if (AddonManager::extractZip(zip, unpack)) {
            QFile f(marker);
            if (f.open(QIODevice::WriteOnly))
                f.write("ok");
            QFile::remove(zip);          // 解压成功后删除 zip,避免重复占空间
            ready = true;
        }
        // 解压失败:保留 zip 以便下次重试/玩家检查;若尚未 ready 则不挂载。
    }

    if (ready && QFile::exists(marker)) {
        // 基础资源层:优先级高于内置兜底(但低于 addon,addon 可覆盖基础资源)。
        vfs->addRoot(unpack);
    }
#else
    Q_UNUSED(vfs);
#endif
}