#ifndef ADDON_MANAGER_H
#define ADDON_MANAGER_H

#include <QString>
#include <QStringList>
#include <QList>

// 一个已安装的 addon(从 addons/ 下的 zip 解压而来)。
struct AddonInfo
{
    QString id;          // zip 基名(唯一标识,如 "wanwan")
    QString name;        // 显示名(addon.txt 的 name,缺省用 id)
    QString version;
    QString author;
    QString description;
    QString root;        // 解压根的绝对路径(addons/.cache/<id>)
    bool valid;          // 解压成功且目录存在
};

// Minecraft 式"资源包"管理器:
//   addons/*.zip (或 *.addon) 内部结构必须与游戏资源目录一致
//   (extensions/image/lua/...),启动时解压到 addons/.cache/<id>/,
//   并把该目录注册为 VFS 的一个资源根(高优先级,优先于内置资源);
//   绝不写入内置目录;删除 zip 后下次启动自动清理对应缓存。
class AddonManager
{
public:
    static AddonManager *instance();

    void init();                    // 扫描/解压/清理,并把 addon 根注册进 VFS

    // 极简 ZIP 解压(STORE + DEFLATE),供 addon 与 base-resource 共用。
    static bool extractZip(const QString &zipPath, const QString &destDir);

    QString addonsDir() const;              // addons 目录(绝对路径)
    QList<AddonInfo> addons() const;        // 所有 addon(字母序)
    const AddonInfo *find(const QString &id) const;

private:
    AddonManager();
    void parseMeta(AddonInfo &info) const;
    static QString platformAddonsRoot();

    QList<AddonInfo> m_addons;
};

#endif // ADDON_MANAGER_H
