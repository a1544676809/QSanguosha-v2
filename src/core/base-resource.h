#ifndef BASE_RESOURCE_H
#define BASE_RESOURCE_H

#include <QString>

// 基础资源(整个 game 资源:image/audio/lua/skins/qss/lang/scenarios/etc/extensions...)
// 的独立打包分发机制,仅移动端(Android/iOS)启用,使"资源与 ipa/apk 本体分离"。
//
// 约定:基础资源打包为可写目录下的 base-resources.zip(玩家可自行替换以更新资源)。
// 首启(或发现 zip 更新):
//   1) 把 zip 解压到 <可写目录>/resources/;
//   2) 写一个成功标记 resources/.base-ready);
//   3) 删除 zip(释放"解压后双份占用",防止重复占空间);
//   4) 并把 resources/ 挂载到 VFS 作为基础资源层(优先级高于内置兜底、低于 addon)。
// 幂等:无 zip 且已有标记 → 直接挂载;有 zip → 总是重新解压(视为更新)。
class BaseResource
{
public:
    // 在 AddonManager::init() 内部(VFS::init() 之后、addon 扫描之前)调用;
    // 桌面平台为空操作。
    static void ensure();   // 内部取 VFS::instance()

private:
    static QString writableRoot();   // 可写数据根目录(移动端才有意义)
    static QString unpackRoot();     // 解压到的目录(<root>/resources)
    static QString markerPath();     // 解压成功标记
    static QString zipPath();        // <root>/base-resources.zip
};

#endif // BASE_RESOURCE_H