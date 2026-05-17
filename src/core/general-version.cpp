#include "general-version.h"

int generalVersionPriority(const QString &objectName)
{
    const int sep = objectName.indexOf('_');
    if (sep < 0)
        return 0; // 裸名,基础级
    const QString prefix = objectName.left(sep);
    if (prefix == "tenyear") return 5;
    if (prefix == "new")     return 4;
    if (prefix == "mobile")  return 3;
    if (prefix == "ol")      return 2;
    if (prefix == "nos")     return 1;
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
