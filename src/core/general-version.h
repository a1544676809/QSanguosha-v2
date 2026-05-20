#ifndef _GENERAL_VERSION_H
#define _GENERAL_VERSION_H

#include <QString>
#include <QStringList>
#include <functional>

// 武将版本线优先级:数字越大越优先。
// 三版=10 > 二版=9 > 谋攻篇=8 > 界·OL=7 > 十周年=6 > 新版=5 > 手杀=4 > OL=3 > 翼=2 > 怀旧=1 > 基础(裸名)=0。
// 取 objectName 第一个 '_' 之前的段为前缀;未命中下表的前缀
// (sp_/heg_/god_ 等)与裸名一样按基础级 0 处理。
int generalVersionPriority(const QString &objectName);

// 同名武将版本去重:同一角色只保留版本线优先级最高的一个。
// sameChar 注入「判定两个 objectName 是否同一角色」的谓词
// (引擎侧传入 sameNameWith;测试可注入假谓词)。
// 优先级相同时保留先遍历到的;返回值保持输入中保留项的相对顺序。
QStringList dedupByVersion(
    const QStringList &names,
    const std::function<bool(const QString &, const QString &)> &sameChar);

#endif
