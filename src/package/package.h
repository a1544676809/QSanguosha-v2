#ifndef _PACKAGE_H
#define _PACKAGE_H

class Skill;
class Card;
class Player;

class CardPattern
{
public:
    virtual bool match(const Player *player, const Card *card) const = 0;
    virtual bool willThrow() const
    {
        return true;
    }
};

class Package : public QObject
{
    Q_OBJECT
    Q_ENUMS(Type)

public:
    enum Type
    {
        GeneralPack, CardPack, SpecialPack
    };

    Package(const QString &name, Type pack_type = GeneralPack)
    {
		forbid = name.startsWith("~");
		if(forbid) setObjectName(name.mid(1));
		else setObjectName(name);
        type = pack_type;
    }

    QList<const QMetaObject *> getMetaObjects() const
    {
        return metaobjects;
    }

    QList<const Skill *> getSkills() const
    {
        return skills;
    }

    inline void addSkills(const Skill *skill)
    {
        skills << skill;
    }

    QMap<QString, const CardPattern *> getPatterns() const
    {
        return patterns;
    }

    QMultiMap<QString, QString> getRelatedSkills() const
    {
        return related_skills;
    }

    QMultiMap<QString, QString> getConvertPairs() const
    {
        return convert_pairs;
    }

    Type getType() const
    {
        return type;
    }

    bool isForbid() const
    {
        return forbid;
    }

    template<typename T>
    void addMetaObject()
    {
        metaobjects << &T::staticMetaObject;
    }

    inline void insertRelatedSkills(const QString &main_skill, const QString &related_skill)
    {
        related_skills.insertMulti(main_skill, related_skill);
    }

    inline void insertConvertPairs(const QString &from, const QString &to)
    {
        convert_pairs.insertMulti(from, to);
    }

protected:
    Type type;
	bool forbid;
    QList<const Skill *> skills;
    QList<const QMetaObject *> metaobjects;
    QMap<QString, const CardPattern *> patterns;
    QMultiMap<QString, QString> related_skills, convert_pairs;
};

typedef QHash<QString, Package *> PackageHash;

class PackageAdder
{
public:
    PackageAdder(const QString &name, Package *pack)
    {
		packages()[name] = pack;
    }

    static PackageHash &packages(void);
};

#define ADD_PACKAGE(name) static PackageAdder name##PackageAdder(#name, new name##Package);

// 选包页用的「版本线分区」。分区在选包页的显示顺序由
// server.cpp 的 groupOrder 决定;此枚举仅作分区标识。
// 注:武将版本去重(core/general-version.cpp)按武将变体前缀分级,
// 与此处按扩展线分类整包是不同维度,不共用本枚举。
enum class PackageGroup
{
    Offline,      // 线下版
    OL,           // OL(网络版)
    Tenyear,      // 十周年
    Mobile,       // 手杀(移动版)
    Taiwan,       // TW版
    Hegemony,     // 国战
    SpecialPlay,  // 特殊玩法
    SpOther,      // SP·其他
    CommonCard,   // 通用卡牌
    Ungrouped     // 其他·未分类(分类表里没有的包落这里)
};

// 传入包的 objectName(即 package->objectName()),返回它所属分区。
// 表里没有的包返回 PackageGroup::Ungrouped。
PackageGroup packageGroupOf(const QString &packageObjectName);

// 返回包在所属分区内的排序键 —— 即它在 package.cpp 分类数组里的下标。
// 选包页据此在分区网格里排列 checkbox(同线扩展挨在一起),而非按引擎
// 注册顺序。表里没有的包返回一个大数,排在最后、彼此保持原遍历顺序。
int packageSortKey(const QString &packageObjectName);

// 返回分区的中文显示名。
QString packageGroupName(PackageGroup group);

#endif