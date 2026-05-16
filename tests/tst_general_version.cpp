#include <QtTest>
#include "general-version.h"

// 假「同角色」谓词:按 objectName 最后一个 '_' 之后的末段相等判定。
// 仅供测试,模拟引擎 sameNameWith 的「同名」概念,不依赖引擎。
static bool sameBaseName(const QString &a, const QString &b)
{
    QString ba = a.contains('_') ? a.section('_', -1) : a;
    QString bb = b.contains('_') ? b.section('_', -1) : b;
    return ba == bb;
}

class TestGeneralVersion : public QObject
{
    Q_OBJECT

private slots:
    void priority_knownPrefixes();
    void priority_bareAndUnknown();
    void dedup_singleCharacterKeepsHighest();
    void dedup_multipleCharactersIndependent();
    void dedup_duplicateDropped();
    void dedup_emptyList();
};

void TestGeneralVersion::priority_knownPrefixes()
{
    QCOMPARE(generalVersionPriority("tenyear_zhangjiao"), 5);
    QCOMPARE(generalVersionPriority("new_zhangjiao"), 4);
    QCOMPARE(generalVersionPriority("mobile_zhangjiao"), 3);
    QCOMPARE(generalVersionPriority("ol_zhangjiao"), 2);
    QCOMPARE(generalVersionPriority("nos_zhangjiao"), 1);
}

void TestGeneralVersion::priority_bareAndUnknown()
{
    QCOMPARE(generalVersionPriority("zhangjiao"), 0);    // 裸名
    QCOMPARE(generalVersionPriority("sp_zhangjiao"), 0); // 非版本线前缀
    QCOMPARE(generalVersionPriority("heg_caopi"), 0);
    QCOMPARE(generalVersionPriority(QString()), 0);      // 空串安全
}

void TestGeneralVersion::dedup_singleCharacterKeepsHighest()
{
    QStringList in;
    in << "zhangjiao" << "nos_zhangjiao" << "tenyear_zhangjiao";
    QStringList expected;
    expected << "tenyear_zhangjiao";
    QCOMPARE(dedupByVersion(in, sameBaseName), expected);
}

void TestGeneralVersion::dedup_multipleCharactersIndependent()
{
    QStringList in;
    in << "zhangjiao" << "huatuo" << "nos_zhangjiao" << "ol_huatuo";
    // 张角组留 nos(1>0);华佗组留 ol(2>0)。
    // 保留项相对顺序按各组首次出现位置:zhangjiao 槽在前、huatuo 槽在后。
    QStringList expected;
    expected << "nos_zhangjiao" << "ol_huatuo";
    QCOMPARE(dedupByVersion(in, sameBaseName), expected);
}

void TestGeneralVersion::dedup_duplicateDropped()
{
    QStringList in;
    in << "ol_zhangjiao" << "ol_zhangjiao"; // 同项重复
    QStringList expected;
    expected << "ol_zhangjiao";             // 只剩一个,不重复
    QCOMPARE(dedupByVersion(in, sameBaseName), expected);
}

void TestGeneralVersion::dedup_emptyList()
{
    QVERIFY(dedupByVersion(QStringList(), sameBaseName).isEmpty());
}

QTEST_MAIN(TestGeneralVersion)
#include "tst_general_version.moc"
