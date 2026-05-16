#include "skilldialogregistry.h"
#include "skill.h"

#include "wind.h"             // GuhuoDialog
#include "mobile.h"           // TiansuanDialog
#include "ol.h"               // JuguanDialog / ShefuDialog / YoulongDialog
#include "olwenwu.h"          // CaozhaoDialog
#include "yczh2016.h"         // TaoluanDialog
#include "yjcm2015.h"         // HuomoDialog
#include "mobile-strengthen.h"  // MobileJianyingDialog
#include "sp.h"               // WeidiDialog
#include "tenyear.h"          // PingjianDialog
#include "mountain.h"         // HuashenDialog

#include <QDialog>
#include <QHash>

QDialog *SkillDialogRegistry::dialogFor(const Skill *skill)
{
    if (skill == nullptr)
        return nullptr;

    const SkillDialogInfo &info = skill->dialogInfo();
    const QString &t = info.type;
    if (t.isEmpty())
        return nullptr;

    const QString &p = info.param;
    const QString name = skill->objectName();

    if (t == "guhuo")
        return GuhuoDialog::getInstance(name, p.contains("l"), p.contains("r"),
            !p.startsWith("!"), p.contains("s"), p.contains("d"), p.contains("u"));
    if (t == "juguan")
        return JuguanDialog::getInstance(name, p);
    if (t == "tiansuan")
        return TiansuanDialog::getInstance(name, p);
    if (t == "youlong")
        return YoulongDialog::getInstance(name);
    if (t == "shefu")
        return ShefuDialog::getInstance(name);
    if (t == "caozhao")
        return CaozhaoDialog::getInstance(name);
    if (t == "taoluan")
        return TaoluanDialog::getInstance(name);
    if (t == "mobilejianying")
        return MobileJianyingDialog::getInstance(name);
    if (t == "huomo")
        return HuomoDialog::getInstance();
    if (t == "weidi")
        return WeidiDialog::getInstance();
    if (t == "pingjian")
        return PingjianDialog::getInstance();
    if (t == "huashen") {
        // HuashenDialog 不按 objectName 索引(getInstance 无参形态);
        // 但原代码两个技能(huashen / olhuashen)各有独立的 static 实例,
        // 为保持「主 exe 行为零变化」,这里按 objectName 各缓存一个。
        static QHash<QString, QDialog *> cache;
        if (!cache.contains(name))
            cache.insert(name, new HuashenDialog);
        return cache.value(name);
    }

    qWarning("SkillDialogRegistry: unknown dialog type '%s' for skill '%s'",
        qPrintable(t), qPrintable(name));
    return nullptr;
}
