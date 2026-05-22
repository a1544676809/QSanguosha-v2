// 回归测试:丈八蛇矛用两张不同花色的牌打仁王盾应能命中。
//
// 历史 bug:两张子牌花色不同时,合成的【杀】被当成黑色,被仁王盾(挡黑杀)挡掉。
// 正确行为:Card::getSuit() 在两子牌颜色不一致时返回 NoSuit,getColor() == Colorless,
//          isBlack() == false,仁王盾不触发。
//
// 这里直接复现 SpearViewAsSkill::viewAs(...) 的构造路径 ——
// new Slash(SuitToBeDecided, 0) + setSkillName("spear") + addSubcards(...)。

#include <QtTest>

#include "engine.h"
#include "card.h"
#include "client.h"
#include "standard.h"

// Card::getSuit() 对虚拟卡走 Sanguosha->getCard(id) 取子牌,而该函数依赖当前线程
// 注册过 Room/Client(见 engine.cpp:registerRoom)。无 Room 时返回 nullptr,虚拟卡
// 的花色判定就会崩。这里用一个轻量 Client(无网络、无 GUI)把 RoomState 填上、
// 注册成当前线程的 Room,以让 getCard 能查到 WrappedCard。
class TestZhangbaSpear : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();

    // 表驱动:行名用中文,失败时输出形如
    //   FAIL!  : TestZhangbaSpear::slashColor(一红一黑应为无色不被仁王盾挡)
    void slashColor_data();
    void slashColor();

private:
    Client *m_client = nullptr;

    // 返回两张指定颜色的真牌 id(从牌堆里挑)。挑不到对应位为 -1。
    QPair<int, int> findTwoCardsOfColor(Card::Color c1, Card::Color c2) const;
};

void TestZhangbaSpear::initTestCase()
{
    qInfo("==== 丈八蛇矛(spear)合成杀的花色判定 / 与仁王盾交互的回归测试 ====");
    m_client = new Client(nullptr, QString());
    m_client->getRoomState()->reset();
    Sanguosha->registerRoom(m_client);
}

void TestZhangbaSpear::cleanupTestCase()
{
    Sanguosha->unregisterRoom();
    delete m_client;
    m_client = nullptr;
}

QPair<int, int> TestZhangbaSpear::findTwoCardsOfColor(Card::Color c1, Card::Color c2) const
{
    int id1 = -1, id2 = -1;
    int n = Sanguosha->getCardCount();
    for (int i = 0; i < n; ++i) {
        Card *c = Sanguosha->getCard(i);
        if (!c) continue;
        Card::Color col = c->getColor();
        if (id1 < 0 && col == c1) { id1 = i; continue; }
        if (id2 < 0 && col == c2 && i != id1) { id2 = i; }
        if (id1 >= 0 && id2 >= 0) break;
    }
    return qMakePair(id1, id2);
}

void TestZhangbaSpear::slashColor_data()
{
    QTest::addColumn<int>("color1");
    QTest::addColumn<int>("color2");
    QTest::addColumn<int>("expectedColor"); // 期望合成杀的 getColor()
    QTest::addColumn<bool>("expectedIsBlack");

    // 核心回归:一黑一红 → 无色,仁王盾不挡。
    QTest::newRow("一黑一红应为无色不被仁王盾挡")
        << (int)Card::Black << (int)Card::Red
        << (int)Card::Colorless << false;

    // 顺序反过来同样是无色(防御「按第一张子牌定色」的回归)。
    QTest::newRow("一红一黑顺序反过来也应为无色")
        << (int)Card::Red << (int)Card::Black
        << (int)Card::Colorless << false;

    // 两黑 → 黑,仁王盾照挡。
    QTest::newRow("两张黑色合成的杀仍为黑色")
        << (int)Card::Black << (int)Card::Black
        << (int)Card::Black << true;

    // 两红 → 红,不被挡。
    QTest::newRow("两张红色合成的杀仍为红色")
        << (int)Card::Red << (int)Card::Red
        << (int)Card::Red << false;
}

void TestZhangbaSpear::slashColor()
{
    QFETCH(int, color1);
    QFETCH(int, color2);
    QFETCH(int, expectedColor);
    QFETCH(bool, expectedIsBlack);

    QPair<int, int> ids = findTwoCardsOfColor(
        static_cast<Card::Color>(color1),
        static_cast<Card::Color>(color2));
    QVERIFY2(ids.first >= 0 && ids.second >= 0, "牌堆里没找到指定颜色的两张牌");

    Slash *slash = new Slash(Card::SuitToBeDecided, 0);
    slash->setSkillName("spear");
    QList<int> subs;
    subs << ids.first << ids.second;
    slash->addSubcards(subs);

    QCOMPARE((int)slash->getColor(), expectedColor);
    QCOMPARE(slash->isBlack(), expectedIsBlack);

    delete slash;
}

int runSpearMixedSuitTests(int argc, char *argv[])
{
    TestZhangbaSpear tc;
    return QTest::qExec(&tc, argc, argv);
}

#include "tst_spear_mixed_suit.moc"
