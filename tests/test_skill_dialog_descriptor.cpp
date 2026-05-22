// 单元测试:护住 GUI 解耦 Plan B 的技能对话框描述符。
// 见 docs/specs/2026-05-17-test-infrastructure-design.md
#include <QtTest>
#include <QCoreApplication>

#include "engine.h"
#include "skill.h"

class TestSkillDialogDescriptor : public QObject
{
    Q_OBJECT

private slots:
    void engineConstructs();
    void dialogDescriptorTypes_data();
    void dialogDescriptorTypes();
    void nonDialogSkillHasEmptyType_data();
    void nonDialogSkillHasEmptyType();
};

// 引擎能构造、武将加载非空。冒烟测试,顺带护住 engine.pri 文件清单。
void TestSkillDialogDescriptor::engineConstructs()
{
    QVERIFY(Sanguosha != nullptr);
    QVERIFY(Sanguosha->getGeneralCount() > 0);
}

// 对照表:每个对话框 type 取一个代表 C++ 技能。
// type 与 skill 名多数相同,juguan/tiansuan 两行故意 type != skill 名 ——
// 正好证明描述符不是简单回显技能名。
// 表来源:src/dialog/skill/skilldialogregistry.cpp 的 type 分支
//        + 各 package 里的 setDialogInfo(...) 调用点。
void TestSkillDialogDescriptor::dialogDescriptorTypes_data()
{
    QTest::addColumn<QString>("skillName");
    QTest::addColumn<QString>("expectedType");

    QTest::newRow("guhuo")          << "guhuo"          << "guhuo";
    QTest::newRow("juguan")         << "ifyinglve"      << "juguan";
    QTest::newRow("tiansuan")       << "olsanyao"       << "tiansuan";
    QTest::newRow("youlong")        << "youlong"        << "youlong";
    QTest::newRow("shefu")          << "shefu"          << "shefu";
    QTest::newRow("caozhao")        << "caozhao"        << "caozhao";
    QTest::newRow("taoluan")        << "taoluan"        << "taoluan";
    QTest::newRow("mobilejianying") << "mobilejianying" << "mobilejianying";
    QTest::newRow("huomo")          << "huomo"          << "huomo";
    QTest::newRow("weidi")          << "weidi"          << "weidi";
    QTest::newRow("pingjian")       << "pingjian"       << "pingjian";
    QTest::newRow("huashen")        << "huashen"        << "huashen";
}

// 逐技能断言 dialogInfo().type 等于预期。
// 这是 -dialogcheck 抓不到的回归:type 被改成另一个合法 type,dialogFor 照样
// 返回非空,只有这里的精确比对能发现。
void TestSkillDialogDescriptor::dialogDescriptorTypes()
{
    QFETCH(QString, skillName);
    QFETCH(QString, expectedType);

    const Skill *skill = Sanguosha->getSkill(skillName);
    QVERIFY2(skill != nullptr, qPrintable("技能未找到: " + skillName));
    QCOMPARE(skill->dialogInfo().type, expectedType);
}

// 反向:普通无对话框技能,描述符 type 必须为空。
// 防「描述符被误塞 type」的反向回归。取标准包里铁定无对话框的技能。
void TestSkillDialogDescriptor::nonDialogSkillHasEmptyType_data()
{
    QTest::addColumn<QString>("skillName");

    QTest::newRow("jianxiong") << "jianxiong";
    QTest::newRow("rende")     << "rende";
    QTest::newRow("kurou")     << "kurou";
}

void TestSkillDialogDescriptor::nonDialogSkillHasEmptyType()
{
    QFETCH(QString, skillName);

    const Skill *skill = Sanguosha->getSkill(skillName);
    QVERIFY2(skill != nullptr, qPrintable("技能未找到: " + skillName));
    QVERIFY2(skill->dialogInfo().type.isEmpty(),
        qPrintable(skillName + " 的描述符 type 应为空,实为: " + skill->dialogInfo().type));
}

// 定义于 tst_general_version.cpp —— 武将版本线去重的纯逻辑测试。
int runGeneralVersionTests(int argc, char *argv[]);
// 定义于 tst_spear_mixed_suit.cpp —— 丈八蛇矛混色 → 杀颜色应为 Colorless。
int runSpearMixedSuitTests(int argc, char *argv[]);

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    // 只构造全局引擎单例:技能对话框描述符在 Engine 构造期(各 package 的
    // setDialogInfo 调用)就已就位,枚举技能、读描述符不需要 Config。
    // 故意不调 Config.init() —— 它在非 -selftest 下会走 QFontDatabase 字体加载,
    // 而 QFontDatabase 需要 QGuiApplication,在 QCoreApplication 下会崩。
    Sanguosha = new Engine;

    int failed = 0;
    TestSkillDialogDescriptor tc;
    failed += QTest::qExec(&tc, argc, argv);
    failed += runGeneralVersionTests(argc, argv);
    failed += runSpearMixedSuitTests(argc, argv);
    return failed;
}

#include "test_skill_dialog_descriptor.moc"
