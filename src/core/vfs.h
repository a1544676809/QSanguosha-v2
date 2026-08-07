#ifndef VFS_H
#define VFS_H

#include <QString>
#include <QStringList>

// 统一资源加载层(Virtual File System)。
//
// 游戏所有"相对路径"资源访问(image/audio/lua/extensions/font/qss ...)
// 都应当经由本层,而不是散落各处直接 QFile::exists / QPixmap(path)。
//
// 本层维护一组有序的"资源根":
//   roots[0..n-2]   addon 资源根(高优先级,名字靠后的 addon 优先)
//   roots[n-1]      内置根(游戏工作目录,兜底)
// 查找语义:Minecraft 资源包风格 —— addon 优先,内置兜底;
// 任意 addon 不命中时,结果恒等于直接访问内置目录,零回归。
//
// 未来可把某个根替换为"只读容器"(如 .pak),对上层透明。
class VFS
{
public:
    static VFS *instance();

    void init();                    // 清空根,加入内置根(cwd)
    void addRoot(const QString &absPath);   // 追加到高优先级一侧(最前)

    // relpath -> 第一个存在文件的"绝对路径";都不存在返回空串。
    QString resolve(const QString &relpath) const;
    bool exists(const QString &relpath) const;

    // 目录(如 "extensions")-> 合并所有根的条目名(仅文件,不含子目录),
    // 去重(高优先根同名条目覆盖低优先),按名字排序。
    QStringList fileNames(const QString &dir, const QStringList &nameFilters = QStringList()) const;

    // 读整个文件;所有根都无则返回空 QByteArray。
    QByteArray readFile(const QString &relpath) const;

    // 便捷:返回 resolve 结果,无命中时返回原相对路径。
    static QString resolveOrSelf(const QString &relpath);

private:
    VFS();
    QStringList m_roots;
};

#endif // VFS_H
