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
};

// 引擎能构造、武将加载非空。冒烟测试,顺带护住 engine.pri 文件清单。
void TestSkillDialogDescriptor::engineConstructs()
{
    QVERIFY(Sanguosha != nullptr);
    QVERIFY(Sanguosha->getGeneralCount() > 0);
}

// 定义于 tst_general_version.cpp —— 武将版本线去重的纯逻辑测试。
int runGeneralVersionTests(int argc, char *argv[]);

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
    return failed;
}

#include "test_skill_dialog_descriptor.moc"
