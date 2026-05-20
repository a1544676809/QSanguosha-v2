#include "package.h"

Q_GLOBAL_STATIC(PackageHash, Packages)
PackageHash &PackageAdder::packages()
{
    return *(::Packages());
}

namespace {
    // 分类表:每个包的所属分区,以及它在分区内的排序键。
    struct PackageGroupTable
    {
        QHash<QString, PackageGroup> group;  // objectName -> 分区
        QHash<QString, int> order;           // objectName -> 分区内排序键(数组下标)
    };

    // 把一组 objectName 全部登记到某个分区。数组里的先后顺序即选包页内的显示顺序。
    void addGroup(PackageGroupTable &t,
                  const char *const *names, int count, PackageGroup group)
    {
        for (int i = 0; i < count; i++) {
            QString name = QString::fromUtf8(names[i]);
            t.group.insert(name, group);
            t.order.insert(name, i);
        }
    }

    PackageGroupTable buildPackageGroupTable()
    {
        PackageGroupTable t;

        // —— 线下版(25)——
        static const char *const offline[] = {
            "standard", "wind", "fire", "thicket", "mountain",
            "Yin", "Lei",
            "YJCM", "YJCM2012", "YJCM2013", "YJCM2014", "YJCM2015",
            "YJCM2022", "YJCM2023", "YCZH2016", "YCZH2017",
            "strengthen",
            "nostal_wind", "nostal_yjcm", "nostal_yjcm2012", "nostal_yjcm2013",
            "NewShen", "NewYJCM2012", "SecondYJCM2012", "NewYJCM2014", "NewYJCM2015"
        };
        addGroup(t, offline, sizeof(offline) / sizeof(offline[0]), PackageGroup::Offline);

        // —— OL(网络版)(25)——
        static const char *const ol[] = {
            "OLStStandard", "OLStWind", "OLStThicket", "OLStFire", "OLStMountain",
            "OLStYin", "OLStLei",
            "OLStYJ2011", "OLStYJ2012", "OLStYJ2013", "OLStYJ2014", "OLStYJ2015",
            "OLStYC2016", "OLStYC2017",
            "ol_god", "ol_qifu", "ol_sp", "ol_ccxh", "ol_demon", "ol_mou",
            "ol_li", "ol_bei", "ol_guo", "ol_jie", "ol_yue"
        };
        addGroup(t, ol, sizeof(ol) / sizeof(ol[0]), PackageGroup::OL);

        // —— 十周年(14)——
        static const char *const tenyear[] = {
            "TenyearStStandard", "TenyearStWind", "TenyearStFire", "TenyearStThicket",
            "TenyearStYJ2011", "TenyearStYJ2012", "TenyearStYJ2013",
            "TenyearStYJ2014", "TenyearStYJ2015",
            "tenyear_xd", "tenyear_xh", "tenyear_mou", "tenyear_wei", "tenyear_hc"
        };
        addGroup(t, tenyear, sizeof(tenyear) / sizeof(tenyear[0]), PackageGroup::Tenyear);

        // —— 手杀(移动版)(30)——
        static const char *const mobile[] = {
            "mobile", "mobile_star", "mobile_sp", "mobile_xh",
            "mobilebs_qi", "mobilebs_zheng", "mobilebs_shi", "mobilebs_jie",
            "MobileStStandard", "MobileStWind", "MobileStThicket", "MobileStFire",
            "MobileStMountain", "MobileStLei",
            "MobileStYJ2011", "MobileStYJ2012", "MobileStYJ2013",
            "MobileStYJ2014", "MobileStYJ2015", "MobileStYC2017",
            "mobilezhi", "mobilexin", "mobileren", "mobileyong", "mobileyan",
            "mobilemouzhi", "mobilemoushi", "mobilemouyu", "mobilemouneng", "mobilemoutong"
        };
        addGroup(t, mobile, sizeof(mobile) / sizeof(mobile[0]), PackageGroup::Mobile);

        // —— TW版(2)——
        static const char *const taiwan[] = { "Taiwan_sp", "Taiwan_yjcm" };
        addGroup(t, taiwan, sizeof(taiwan) / sizeof(taiwan[0]), PackageGroup::Taiwan);

        // —— 国战(4)——
        static const char *const hegemony[] = {
            "hegemony", "h_formation", "h_momentum", "hegemony_sp"
        };
        addGroup(t, hegemony, sizeof(hegemony) / sizeof(hegemony[0]), PackageGroup::Hegemony);

        // —— 特殊玩法 / 模式专属包(21)——
        // 这些包是否启用完全由游戏模式决定,选包页勾选无效。createPackageTab()
        // 据此分组判定整组跳过、不在选包页显示。本表保留仅作「模式专属」标记。
        static const char *const specialPlay[] = {
            // 1v1 / 3v3 / 斗地主 / 欢乐2v2 的武将与卡牌包。
            "Special1v1", "Special1v1Ext", "Special3v3", "Special3v3Ext",
            "New1v1Card", "New3v3Card", "New3v3_2013Card",
            "Doudizhu", "yitian", "yitian_cards", "Happy2v2",
            // 剑阁防卫 / 虎牢关 / Boss / 神来也 —— 非 Scenario 的模式专属包。
            "JianGeDefense", "HulaoPass", "BossMode", "Godlailailai",
            // 官渡 / 夫妻协战 / 樊城 / 僵尸 / 绝境 / 挑战开发组 —— Scenario 子类,
            // 登记于此仅为完整;实际靠 inherits("Scenario") 整类跳过。
            "guandu", "couple", "fancheng", "zombie_mode",
            "impasse_fight", "challengedeveloper"
        };
        addGroup(t, specialPlay, sizeof(specialPlay) / sizeof(specialPlay[0]), PackageGroup::SpecialPlay);

        // —— SP·其他(10)——
        static const char *const spOther[] = {
            "sp", "miscellaneous", "assassins", "wisdom", "yinhu", "maotu",
            "BGM", "BGMDIY", "qs_dream", "ling"
        };
        addGroup(t, spOther, sizeof(spOther) / sizeof(spOther[0]), PackageGroup::SpOther);

        // —— 通用卡牌(10)——
        static const char *const commonCard[] = {
            "standard_cards", "standard_ex_cards", "maneuvering", "limitation_broken",
            "sp_cards", "yingbian_cards", "exclusive_cards", "Disaster", "JoyEquip", "joy"
        };
        addGroup(t, commonCard, sizeof(commonCard) / sizeof(commonCard[0]), PackageGroup::CommonCard);

        // 注:"test" 包不登记,自动落 PackageGroup::Ungrouped。
        return t;
    }
}

namespace {
    const PackageGroupTable &packageGroupTable()
    {
        static const PackageGroupTable table = buildPackageGroupTable();
        return table;
    }
}

PackageGroup packageGroupOf(const QString &packageObjectName)
{
    return packageGroupTable().group.value(packageObjectName, PackageGroup::Ungrouped);
}

int packageSortKey(const QString &packageObjectName)
{
    // 表外的包(Ungrouped)统一给一个大数,排到分区末尾。
    return packageGroupTable().order.value(packageObjectName, 100000);
}

QString packageGroupName(PackageGroup group)
{
    switch (group) {
    case PackageGroup::Offline:     return QString::fromUtf8("线下版");
    case PackageGroup::OL:          return QString::fromUtf8("OL(网络版)");
    case PackageGroup::Tenyear:     return QString::fromUtf8("十周年");
    case PackageGroup::Mobile:      return QString::fromUtf8("手杀(移动版)");
    case PackageGroup::Taiwan:      return QString::fromUtf8("TW版");
    case PackageGroup::Hegemony:    return QString::fromUtf8("国战");
    case PackageGroup::SpecialPlay: return QString::fromUtf8("特殊玩法");
    case PackageGroup::SpOther:     return QString::fromUtf8("SP·其他");
    case PackageGroup::CommonCard:  return QString::fromUtf8("通用卡牌");
    case PackageGroup::Ungrouped:   return QString::fromUtf8("其他·未分类");
    }
    return QString::fromUtf8("其他·未分类");
}
