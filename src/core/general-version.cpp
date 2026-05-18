#include "general-version.h"

int generalVersionPriority(const QString &objectName)
{
    const int sep = objectName.indexOf('_');
    if (sep < 0)
        return 0; // 裸名,基础级
    const QString prefix = objectName.left(sep);
    if (prefix == "third")     return 10; // 三版
    if (prefix == "second")    return 9;  // 二版(二版/三版均为对已有版本的再修订)
    if (prefix == "mobilemou") return 8;  // 手杀·谋攻篇
    if (prefix == "oljie")     return 7;  // 界限突破·OL版
    if (prefix == "tenyear")   return 6;  // 界限突破/十周年
    if (prefix == "new")       return 5;  // 新版
    if (prefix == "mobile")    return 4;  // 手杀
    if (prefix == "ol")        return 3;  // OL
    if (prefix == "neo")       return 2;  // 翼(标准武将早期重做线)
    if (prefix == "nos")       return 1;  // 怀旧
    return 0; // sp_/heg_/god_ 等非版本线前缀,按基础级处理
}

QStringList dedupByVersion(
    const QStringList &names,
    const std::function<bool(const QString &, const QString &)> &sameChar)
{
    QStringList kept;
    foreach (const QString &name, names) {
        int sameIndex = -1;
        for (int i = 0; i < kept.size(); ++i) {
            if (sameChar(kept.at(i), name)) {
                sameIndex = i;
                break;
            }
        }
        if (sameIndex < 0)
            kept << name; // 新角色,直接保留
        else if (generalVersionPriority(name) > generalVersionPriority(kept.at(sameIndex)))
            kept[sameIndex] = name; // 同角色但版本更高,顶替
        // 同角色且版本不更高:丢弃 name,保留已有项
    }
    return kept;
}
