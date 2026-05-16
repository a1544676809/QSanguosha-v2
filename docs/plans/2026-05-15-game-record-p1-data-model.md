# 对局记录系统 v1 — P1 数据模型与 GameRecorder 实现计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 实现对局记录系统的数据层 —— SQLite 表结构、`GameRecorder` 写入类、积分/MVP 纯函数,以及一个 QtTest 测试工程,全部不依赖游戏运行。

**Architecture:** 纯数据结构放 `src/core/game-record.h`(只用 Qt 容器,无游戏依赖);积分/MVP 为无游戏依赖的纯函数;`GameRecorder` 用 QtSql(QSQLITE driver)封装建表与写入,任何失败只记日志、不抛异常。新增独立 QtTest 工程 `tests/` 覆盖纯函数与 DB 层。本阶段产物**不接入对局流程**(接入由后续 p2/p3 完成)。

**Tech Stack:** C++11、Qt 5.14(QtCore / QtSql / QtTest)、qmake、SQLite。

**关联 spec:** [docs/specs/2026-05-15-game-record-design.md](../specs/2026-05-15-game-record-design.md) —— 本计划覆盖 spec §5(统计字段)、§6(积分/MVP)、§8(数据模型)、§9(GameRecorder)。

---

## 文件结构

| 文件 | 职责 |
|---|---|
| `src/core/game-record.h` | 纯数据结构:`GameStatistics`、`PlayerGameRecord`、`TurnSnapshot`、`GameRecord`。header-only,只依赖 `<QString>` / `<QVector>` |
| `src/core/game-record-scoring.h` / `.cpp` | 纯函数 `computeScore` / `computeMvpScore`,只依赖 `game-record.h` |
| `src/client/game-recorder.h` / `.cpp` | `GameRecorder` 类:打开 `records.db`、建表、写入一局、累加总分。依赖 QtSql + `game-record.h` |
| `tests/game-record-test.pro` | QtTest 测试工程(qmake),编译上述三个 `.cpp/.h` + 测试源 |
| `tests/game-record-test.cpp` | QtTest 测试类 `GameRecordTest` |
| `QSanguosha.pro`(改) | `SOURCES` / `HEADERS` 注册三个新增 `src/` 文件 |

**字段顺序约定**:`GameStatistics` 共 33 个字段。`game_player` 表把 `PlayerGameRecord` 的 10 个元字段(`seat` 起到 `mvp_score`)+ `game_id` + `GameStatistics` 全部 33 个字段逐列展开,共 44 个可写列(`id` 为自增主键不写)。`alive` 归在 33 个统计字段内,不单独设元列。后续所有 `INSERT` 必须严格按本约定的顺序。

---

## Task 1: 数据结构头文件 + QtTest 测试工程脚手架

**Files:**
- Create: `src/core/game-record.h`
- Create: `tests/game-record-test.pro`
- Create: `tests/game-record-test.cpp`

- [ ] **Step 1: 写测试工程文件**

Create `tests/game-record-test.pro`:

```pro
QT       += core sql testlib
QT       -= gui

CONFIG   += console c++11 testcase
CONFIG   -= app_bundle

TEMPLATE  = app
TARGET    = game-record-test

INCLUDEPATH += ../src/core ../src/client

SOURCES += game-record-test.cpp \
           ../src/core/game-record-scoring.cpp \
           ../src/client/game-recorder.cpp

HEADERS += ../src/core/game-record.h \
           ../src/core/game-record-scoring.h \
           ../src/client/game-recorder.h
```

- [ ] **Step 2: 写冒烟测试**

Create `tests/game-record-test.cpp`:

```cpp
#include <QtTest>
#include "game-record.h"

class GameRecordTest : public QObject
{
    Q_OBJECT

private slots:
    void statistics_default_zero();
};

void GameRecordTest::statistics_default_zero()
{
    GameStatistics s;
    QCOMPARE(s.damage_dealt, 0);
    QCOMPARE(s.alive, true);
    QCOMPARE(s.first_blood, false);
}

QTEST_GUILESS_MAIN(GameRecordTest)
#include "game-record-test.moc"
```

- [ ] **Step 3: 构建测试工程,验证它因缺头文件而失败**

确保 Qt 的 mingw `bin` 与 Tools mingw `bin` 在 `PATH`(见 CLAUDE.md「构建」一节)。

Run:
```powershell
cd tests
qmake game-record-test.pro -spec win32-g++ "CONFIG+=debug"
mingw32-make -f Makefile.Debug
```
Expected: 编译失败,报错类似 `fatal error: game-record.h: No such file or directory`(`game-record.h` 与两个 `.cpp` 尚未创建)。

- [ ] **Step 4: 创建数据结构头文件**

Create `src/core/game-record.h`:

```cpp
#ifndef GAME_RECORD_H
#define GAME_RECORD_H

#include <QString>
#include <QVector>

// 一局中每位玩家累加的贡献统计(spec §5)。纯数据,服务端 StatisticsRule 填充。
// 字段顺序即 game_player 表统计列顺序,不可随意调整。
struct GameStatistics {
    // 伤害类
    int damage_dealt = 0;
    int damage_dealt_enemy = 0;
    int damage_dealt_ally = 0;
    int damage_taken = 0;
    int recover = 0;
    int recover_ally = 0;
    int hp_lost = 0;
    int max_single_damage = 0;
    // 牌库类
    int cards_gained = 0;
    int cards_used = 0;
    int cards_responded = 0;
    int cards_discarded = 0;
    int cards_lost = 0;
    int cards_given_ally = 0;
    // 击杀 / 生存类
    int kills = 0;
    int kills_enemy = 0;
    int kills_ally = 0;
    bool alive = true;
    int death_turn = 0;
    int dying_count = 0;
    int rescue_count = 0;
    bool first_blood = false;
    int kill_lord = 0;
    bool reached_endgame = false;
    // 关键牌计数
    int slash_used = 0;
    int slash_hit = 0;
    int jink_used = 0;
    int peach_used = 0;
    int analeptic_used = 0;
    int trick_used = 0;
    int equip_used = 0;
    // 判定类
    int judge_count = 0;
    int judge_modified = 0;
};

// 一局中每位玩家一行(spec §8 game_player 的元字段部分)。
struct PlayerGameRecord {
    int seat = 0;
    QString screen_name;
    bool is_local = false;
    bool is_ai = false;
    QString general;
    QString general2;
    QString role;
    bool is_winner = false;
    int score = 0;
    double mvp_score = 0.0;
    GameStatistics stats;
};

// 一局中某回合某玩家的实力快照(spec §8 game_turn_snapshot)。
struct TurnSnapshot {
    int turn_index = 0;
    int seat = 0;
    double strength = 0.0;
    int hp = 0;
    int max_hp = 0;
    int handcards = 0;
    int equip_count = 0;
    bool alive = true;
};

// 一整局记录(spec §8 game 表 + 关联行)。
struct GameRecord {
    QString started_at;      // ISO8601
    QString ended_at;        // ISO8601
    int duration_sec = 0;
    QString mode;
    QString mode_name;
    QString scenario;
    int player_count = 0;
    QString winner_roles;
    QVector<PlayerGameRecord> players;
    QVector<TurnSnapshot> snapshots;
};

#endif // GAME_RECORD_H
```

- [ ] **Step 5: 创建占位的 scoring / recorder 文件让测试工程能链接**

本 Task 只需冒烟测试通过,但 `.pro` 已列入两个尚不存在的 `.cpp`。创建最小占位:

Create `src/core/game-record-scoring.h`:

```cpp
#ifndef GAME_RECORD_SCORING_H
#define GAME_RECORD_SCORING_H

#include "game-record.h"
#include <QString>

// 计算一位玩家本局积分(spec §6.1)。Task 2 实现。
int computeScore(const QString &role, bool isWinner, bool reachedEndgame, bool isIdentityMode);

// 计算一位玩家本局 MVP 综合评分(spec §6.2)。Task 3 实现。
double computeMvpScore(const GameStatistics &stats);

#endif // GAME_RECORD_SCORING_H
```

Create `src/core/game-record-scoring.cpp`:

```cpp
#include "game-record-scoring.h"

int computeScore(const QString &, bool, bool, bool)
{
    return 0;
}

double computeMvpScore(const GameStatistics &)
{
    return 0.0;
}
```

Create `src/client/game-recorder.h`:

```cpp
#ifndef GAME_RECORDER_H
#define GAME_RECORDER_H

#include "game-record.h"
#include <QString>

// 把对局记录写入本机 SQLite(spec §8 / §9)。
// 任何失败都不抛异常、不影响调用方,只通过 isValid() 与返回值反映。
class GameRecorder
{
public:
    explicit GameRecorder(const QString &dbPath);
    ~GameRecorder();

    bool isValid() const { return m_valid; }

    // 事务内插入 1 局(game + game_player + game_turn_snapshot),
    // 并把 is_local 玩家的 score 累加进 profile.total_score。成功返回 true。
    bool recordGame(const GameRecord &record);

    // 读 profile.total_score。DB 无效时返回 0。
    int totalScore() const;

private:
    bool ensureSchema();

    QString m_connName;
    bool m_valid;
};

#endif // GAME_RECORDER_H
```

Create `src/client/game-recorder.cpp`:

```cpp
#include "game-recorder.h"

GameRecorder::GameRecorder(const QString &)
    : m_valid(false)
{
}

GameRecorder::~GameRecorder()
{
}

bool GameRecorder::recordGame(const GameRecord &)
{
    return false;
}

int GameRecorder::totalScore() const
{
    return 0;
}

bool GameRecorder::ensureSchema()
{
    return false;
}
```

- [ ] **Step 6: 重新构建并运行测试**

Run:
```powershell
cd tests
qmake game-record-test.pro -spec win32-g++ "CONFIG+=debug"
mingw32-make -f Makefile.Debug
.\debug\game-record-test.exe
```
Expected: 编译链接成功,运行输出 `Totals: 1 passed, 0 failed, 0 skipped, 0 blacklisted`。

- [ ] **Step 7: 提交**

```bash
git add src/core/game-record.h src/core/game-record-scoring.h src/core/game-record-scoring.cpp src/client/game-recorder.h src/client/game-recorder.cpp tests/game-record-test.pro tests/game-record-test.cpp
git commit -m "feat: 对局记录数据结构与 QtTest 测试工程脚手架"
```

---

## Task 2: computeScore 积分纯函数

**Files:**
- Modify: `src/core/game-record-scoring.cpp`
- Modify: `tests/game-record-test.cpp`

- [ ] **Step 1: 写失败测试**

在 `tests/game-record-test.cpp` 的 `#include "game-record.h"` 下加一行 `#include "game-record-scoring.h"`,在 `private slots:` 段加入下列声明,并在 `QTEST_GUILESS_MAIN` 之前加入实现:

声明(加到 `statistics_default_zero();` 之后):
```cpp
    void score_renegade_solo_win();
    void score_renegade_reached_endgame_lost();
    void score_renegade_died_early();
    void score_normal_winner();
    void score_normal_loser();
    void score_renegade_nonidentity_mode();
```

实现(加到 `statistics_default_zero` 的实现之后):
```cpp
void GameRecordTest::score_renegade_solo_win()
{
    // 内奸单挑获胜 → +2
    QCOMPARE(computeScore("renegade", true, true, true), 2);
}

void GameRecordTest::score_renegade_reached_endgame_lost()
{
    // 内奸打到 1v1 但落败 → +1
    QCOMPARE(computeScore("renegade", false, true, true), 1);
}

void GameRecordTest::score_renegade_died_early()
{
    // 内奸提前出局(未到残局) → 0
    QCOMPARE(computeScore("renegade", false, false, true), 0);
}

void GameRecordTest::score_normal_winner()
{
    // 非内奸获胜阵营 → +1
    QCOMPARE(computeScore("loyalist", true, false, true), 1);
    QCOMPARE(computeScore("rebel", true, true, true), 1);
}

void GameRecordTest::score_normal_loser()
{
    // 非内奸失败方 → 0
    QCOMPARE(computeScore("rebel", false, false, true), 0);
}

void GameRecordTest::score_renegade_nonidentity_mode()
{
    // 非身份局:即便 role 字面是 renegade,内奸两档不生效,只走获胜 +1
    QCOMPARE(computeScore("renegade", true, true, false), 1);
    QCOMPARE(computeScore("renegade", false, true, false), 0);
}
```

- [ ] **Step 2: 运行测试验证失败**

Run:
```powershell
cd tests
qmake game-record-test.pro -spec win32-g++ "CONFIG+=debug"
mingw32-make -f Makefile.Debug
.\debug\game-record-test.exe
```
Expected: FAIL —— `score_renegade_solo_win` 等失败,因占位实现恒返回 0(如 `Actual: 0 / Expected: 2`)。

- [ ] **Step 3: 实现 computeScore**

把 `src/core/game-record-scoring.cpp` 中的 `computeScore` 占位替换为:

```cpp
int computeScore(const QString &role, bool isWinner, bool reachedEndgame, bool isIdentityMode)
{
    // 内奸两档只在身份局生效;分档不叠加,自上而下命中即返回。
    if (isIdentityMode && role == "renegade") {
        if (isWinner)
            return 2;             // 内奸单挑获胜
        if (reachedEndgame)
            return 1;             // 内奸打到 1v1 但落败
        return 0;
    }
    return isWinner ? 1 : 0;      // 非内奸获胜阵营 +1
}
```

- [ ] **Step 4: 运行测试验证通过**

Run:
```powershell
cd tests
mingw32-make -f Makefile.Debug
.\debug\game-record-test.exe
```
Expected: PASS —— `Totals: 7 passed, 0 failed, 0 skipped, 0 blacklisted`。

- [ ] **Step 5: 提交**

```bash
git add src/core/game-record-scoring.cpp tests/game-record-test.cpp
git commit -m "feat: 实现对局积分纯函数 computeScore"
```

---

## Task 3: computeMvpScore 评分纯函数

**Files:**
- Modify: `src/core/game-record-scoring.cpp`
- Modify: `tests/game-record-test.cpp`

- [ ] **Step 1: 写失败测试**

在 `tests/game-record-test.cpp` 的 `private slots:` 段加入声明 `void mvp_weighted_sum();`,并加入实现:

```cpp
void GameRecordTest::mvp_weighted_sum()
{
    GameStatistics s;
    s.damage_dealt_enemy = 10;   // *2  = 20
    s.kills_enemy        = 2;    // *8  = 16
    s.recover_ally       = 3;    // *3  =  9
    s.rescue_count       = 1;    // *5  =  5
    s.alive              = true; //     =  4
    s.damage_taken       = 6;    // *0.5=  3
    s.damage_dealt_ally  = 1;    // *-2 = -2
    s.kills_ally         = 0;    // *-8 =  0
    // 合计 = 20+16+9+5+4+3-2-0 = 55
    QCOMPARE(computeMvpScore(s), 55.0);

    GameStatistics dead;
    dead.alive = false;          // 不加存活 4 分
    QCOMPARE(computeMvpScore(dead), 0.0);
}
```

- [ ] **Step 2: 运行测试验证失败**

Run:
```powershell
cd tests
qmake game-record-test.pro -spec win32-g++ "CONFIG+=debug"
mingw32-make -f Makefile.Debug
.\debug\game-record-test.exe
```
Expected: FAIL —— `mvp_weighted_sum` 失败,占位实现返回 0.0(`Actual: 0 / Expected: 55`)。

- [ ] **Step 3: 实现 computeMvpScore**

把 `src/core/game-record-scoring.cpp` 中的 `computeMvpScore` 占位替换为:

```cpp
double computeMvpScore(const GameStatistics &s)
{
    return s.damage_dealt_enemy * 2.0
         + s.kills_enemy        * 8.0
         + s.recover_ally       * 3.0
         + s.rescue_count       * 5.0
         + (s.alive ? 4.0 : 0.0)
         + s.damage_taken       * 0.5
         - s.damage_dealt_ally  * 2.0
         - s.kills_ally         * 8.0;
}
```

- [ ] **Step 4: 运行测试验证通过**

Run:
```powershell
cd tests
mingw32-make -f Makefile.Debug
.\debug\game-record-test.exe
```
Expected: PASS —— `Totals: 8 passed, 0 failed, 0 skipped, 0 blacklisted`。

- [ ] **Step 5: 提交**

```bash
git add src/core/game-record-scoring.cpp tests/game-record-test.cpp
git commit -m "feat: 实现 MVP 综合评分纯函数 computeMvpScore"
```

---

## Task 4: GameRecorder 建表与 totalScore

**Files:**
- Modify: `src/client/game-recorder.cpp`
- Modify: `tests/game-record-test.cpp`

- [ ] **Step 1: 写失败测试**

在 `tests/game-record-test.cpp` 顶部 include 段补充:

```cpp
#include "game-recorder.h"
#include <QTemporaryDir>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QStringList>
```

在 `private slots:` 段加入声明 `void recorder_creates_schema();`,并加入实现:

```cpp
void GameRecordTest::recorder_creates_schema()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString dbPath = dir.filePath("records.db");

    {
        GameRecorder rec(dbPath);
        QVERIFY(rec.isValid());
        QCOMPARE(rec.totalScore(), 0);
    }   // rec 析构后连接关闭,可另开连接检查表结构

    QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "verify_schema");
    db.setDatabaseName(dbPath);
    QVERIFY(db.open());
    QStringList tables = db.tables();
    QVERIFY(tables.contains("game"));
    QVERIFY(tables.contains("game_player"));
    QVERIFY(tables.contains("game_turn_snapshot"));
    QVERIFY(tables.contains("profile"));
    db.close();
    QSqlDatabase::removeDatabase("verify_schema");
}
```

- [ ] **Step 2: 运行测试验证失败**

Run:
```powershell
cd tests
qmake game-record-test.pro -spec win32-g++ "CONFIG+=debug"
mingw32-make -f Makefile.Debug
.\debug\game-record-test.exe
```
Expected: FAIL —— `recorder_creates_schema` 在 `QVERIFY(rec.isValid())` 处失败(占位构造函数令 `m_valid=false`)。

- [ ] **Step 3: 实现 GameRecorder 构造、析构、ensureSchema、totalScore**

把 `src/client/game-recorder.cpp` 整个文件替换为:

```cpp
#include "game-recorder.h"

#include <QSqlDatabase>
#include <QSqlQuery>
#include <QSqlError>
#include <QVariant>
#include <QAtomicInt>
#include <QPair>
#include <QDebug>

namespace {
// 每个 GameRecorder 实例用独立的 QSqlDatabase 连接名,避免互相干扰。
QString nextConnectionName()
{
    static QAtomicInt counter(0);
    return QStringLiteral("game_recorder_%1").arg(counter.fetchAndAddOrdered(1));
}
}

GameRecorder::GameRecorder(const QString &dbPath)
    : m_connName(nextConnectionName()), m_valid(false)
{
    QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", m_connName);
    db.setDatabaseName(dbPath);
    if (!db.open()) {
        qWarning() << "GameRecorder: 无法打开 records.db:" << db.lastError().text();
        return;
    }
    m_valid = ensureSchema();
    if (!m_valid)
        qWarning() << "GameRecorder: 建表失败,本局不会被记录";
}

GameRecorder::~GameRecorder()
{
    {
        QSqlDatabase db = QSqlDatabase::database(m_connName, false);
        if (db.isOpen())
            db.close();
    }
    QSqlDatabase::removeDatabase(m_connName);
}

bool GameRecorder::ensureSchema()
{
    QSqlDatabase db = QSqlDatabase::database(m_connName);
    QSqlQuery q(db);

    const QStringList ddl = {
        "CREATE TABLE IF NOT EXISTS game ("
        " id INTEGER PRIMARY KEY AUTOINCREMENT,"
        " started_at TEXT NOT NULL, ended_at TEXT NOT NULL,"
        " duration_sec INTEGER NOT NULL, mode TEXT NOT NULL,"
        " mode_name TEXT NOT NULL, scenario TEXT,"
        " player_count INTEGER NOT NULL, winner_roles TEXT NOT NULL)",

        "CREATE TABLE IF NOT EXISTS game_player ("
        " id INTEGER PRIMARY KEY AUTOINCREMENT,"
        " game_id INTEGER NOT NULL REFERENCES game(id),"
        " seat INTEGER NOT NULL, screen_name TEXT,"
        " is_local INTEGER NOT NULL, is_ai INTEGER NOT NULL,"
        " general TEXT NOT NULL, general2 TEXT, role TEXT NOT NULL,"
        " is_winner INTEGER NOT NULL, score INTEGER NOT NULL,"
        " mvp_score REAL NOT NULL,"
        " damage_dealt INTEGER NOT NULL DEFAULT 0,"
        " damage_dealt_enemy INTEGER NOT NULL DEFAULT 0,"
        " damage_dealt_ally INTEGER NOT NULL DEFAULT 0,"
        " damage_taken INTEGER NOT NULL DEFAULT 0,"
        " recover INTEGER NOT NULL DEFAULT 0,"
        " recover_ally INTEGER NOT NULL DEFAULT 0,"
        " hp_lost INTEGER NOT NULL DEFAULT 0,"
        " max_single_damage INTEGER NOT NULL DEFAULT 0,"
        " cards_gained INTEGER NOT NULL DEFAULT 0,"
        " cards_used INTEGER NOT NULL DEFAULT 0,"
        " cards_responded INTEGER NOT NULL DEFAULT 0,"
        " cards_discarded INTEGER NOT NULL DEFAULT 0,"
        " cards_lost INTEGER NOT NULL DEFAULT 0,"
        " cards_given_ally INTEGER NOT NULL DEFAULT 0,"
        " kills INTEGER NOT NULL DEFAULT 0,"
        " kills_enemy INTEGER NOT NULL DEFAULT 0,"
        " kills_ally INTEGER NOT NULL DEFAULT 0,"
        " alive INTEGER NOT NULL DEFAULT 1,"
        " death_turn INTEGER NOT NULL DEFAULT 0,"
        " dying_count INTEGER NOT NULL DEFAULT 0,"
        " rescue_count INTEGER NOT NULL DEFAULT 0,"
        " first_blood INTEGER NOT NULL DEFAULT 0,"
        " kill_lord INTEGER NOT NULL DEFAULT 0,"
        " reached_endgame INTEGER NOT NULL DEFAULT 0,"
        " slash_used INTEGER NOT NULL DEFAULT 0,"
        " slash_hit INTEGER NOT NULL DEFAULT 0,"
        " jink_used INTEGER NOT NULL DEFAULT 0,"
        " peach_used INTEGER NOT NULL DEFAULT 0,"
        " analeptic_used INTEGER NOT NULL DEFAULT 0,"
        " trick_used INTEGER NOT NULL DEFAULT 0,"
        " equip_used INTEGER NOT NULL DEFAULT 0,"
        " judge_count INTEGER NOT NULL DEFAULT 0,"
        " judge_modified INTEGER NOT NULL DEFAULT 0)",

        "CREATE TABLE IF NOT EXISTS game_turn_snapshot ("
        " id INTEGER PRIMARY KEY AUTOINCREMENT,"
        " game_id INTEGER NOT NULL REFERENCES game(id),"
        " turn_index INTEGER NOT NULL, seat INTEGER NOT NULL,"
        " strength REAL NOT NULL, hp INTEGER NOT NULL,"
        " max_hp INTEGER NOT NULL, handcards INTEGER NOT NULL,"
        " equip_count INTEGER NOT NULL, alive INTEGER NOT NULL)",

        "CREATE TABLE IF NOT EXISTS profile ("
        " key TEXT PRIMARY KEY, value TEXT NOT NULL)",

        "CREATE INDEX IF NOT EXISTS idx_gp_game ON game_player(game_id)",
        "CREATE INDEX IF NOT EXISTS idx_gp_local ON game_player(is_local)",
        "CREATE INDEX IF NOT EXISTS idx_ts_game ON game_turn_snapshot(game_id, turn_index)",
    };
    for (const QString &sql : ddl) {
        if (!q.exec(sql)) {
            qWarning() << "GameRecorder: DDL 失败:" << q.lastError().text();
            return false;
        }
    }

    // profile 初始行,已存在则忽略
    const QVector<QPair<QString, QString>> defaults = {
        { "db_version", "1" },
        { "total_score", "0" },
    };
    for (const QPair<QString, QString> &kv : defaults) {
        q.prepare("INSERT OR IGNORE INTO profile(key, value) VALUES(?, ?)");
        q.addBindValue(kv.first);
        q.addBindValue(kv.second);
        if (!q.exec()) {
            qWarning() << "GameRecorder: 写 profile 默认值失败:" << q.lastError().text();
            return false;
        }
    }
    return true;
}

bool GameRecorder::recordGame(const GameRecord &)
{
    return false;   // Task 5 实现
}

int GameRecorder::totalScore() const
{
    if (!m_valid)
        return 0;
    QSqlDatabase db = QSqlDatabase::database(m_connName);
    QSqlQuery q(db);
    if (!q.exec("SELECT value FROM profile WHERE key='total_score'") || !q.next())
        return 0;
    return q.value(0).toInt();
}
```

- [ ] **Step 4: 运行测试验证通过**

Run:
```powershell
cd tests
qmake game-record-test.pro -spec win32-g++ "CONFIG+=debug"
mingw32-make -f Makefile.Debug
.\debug\game-record-test.exe
```
Expected: PASS —— `Totals: 9 passed, 0 failed, 0 skipped, 0 blacklisted`。

- [ ] **Step 5: 提交**

```bash
git add src/client/game-recorder.cpp tests/game-record-test.cpp
git commit -m "feat: GameRecorder 建表与 totalScore 读取"
```

---

## Task 5: GameRecorder recordGame 写入一局与总分累加

**Files:**
- Modify: `src/client/game-recorder.cpp`
- Modify: `tests/game-record-test.cpp`

- [ ] **Step 1: 写失败测试**

在 `tests/game-record-test.cpp` 的 `private slots:` 段加入声明:

```cpp
    void recorder_inserts_game();
    void recorder_accumulates_total_score();
```

在测试实现段加入一个构造测试数据的辅助函数(放在 `GameRecordTest` 类之外、第一个 `void GameRecordTest::` 实现之前)与两个测试实现:

```cpp
// 构造一局两人记录:座位 0 为本机玩家、score 由参数指定;座位 1 为 AI。
static GameRecord makeSampleGame(int localScore)
{
    GameRecord g;
    g.started_at = "2026-05-15T20:00:00";
    g.ended_at = "2026-05-15T20:30:00";
    g.duration_sec = 1800;
    g.mode = "08p";
    g.mode_name = "8 人身份局";
    g.scenario = QString();
    g.player_count = 2;
    g.winner_roles = "lord+loyalist";

    PlayerGameRecord p0;
    p0.seat = 0;
    p0.screen_name = "本机玩家";
    p0.is_local = true;
    p0.is_ai = false;
    p0.general = "caocao";
    p0.role = "lord";
    p0.is_winner = true;
    p0.score = localScore;
    p0.mvp_score = 42.5;
    p0.stats.damage_dealt = 12;
    p0.stats.kills = 1;
    p0.stats.alive = true;

    PlayerGameRecord p1;
    p1.seat = 1;
    p1.screen_name = "电脑1";
    p1.is_local = false;
    p1.is_ai = true;
    p1.general = "menghuo";
    p1.role = "rebel";
    p1.is_winner = false;
    p1.score = 0;
    p1.mvp_score = 10.0;
    p1.stats.alive = false;
    p1.stats.death_turn = 7;

    g.players << p0 << p1;

    TurnSnapshot t0;
    t0.turn_index = 0;
    t0.seat = 0;
    t0.strength = 11.5;
    t0.hp = 4;
    t0.max_hp = 4;
    t0.handcards = 4;
    g.snapshots << t0;

    return g;
}

void GameRecordTest::recorder_inserts_game()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString dbPath = dir.filePath("records.db");

    {
        GameRecorder rec(dbPath);
        QVERIFY(rec.isValid());
        QVERIFY(rec.recordGame(makeSampleGame(1)));
    }

    QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "verify_insert");
    db.setDatabaseName(dbPath);
    QVERIFY(db.open());

    QSqlQuery q(db);
    QVERIFY(q.exec("SELECT COUNT(*) FROM game"));
    QVERIFY(q.next());
    QCOMPARE(q.value(0).toInt(), 1);

    QVERIFY(q.exec("SELECT COUNT(*) FROM game_player"));
    QVERIFY(q.next());
    QCOMPARE(q.value(0).toInt(), 2);

    QVERIFY(q.exec("SELECT COUNT(*) FROM game_turn_snapshot"));
    QVERIFY(q.next());
    QCOMPARE(q.value(0).toInt(), 1);

    QVERIFY(q.exec("SELECT damage_dealt, kills FROM game_player WHERE seat=0"));
    QVERIFY(q.next());
    QCOMPARE(q.value(0).toInt(), 12);
    QCOMPARE(q.value(1).toInt(), 1);

    db.close();
    QSqlDatabase::removeDatabase("verify_insert");
}

void GameRecordTest::recorder_accumulates_total_score()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString dbPath = dir.filePath("records.db");

    GameRecorder rec(dbPath);
    QVERIFY(rec.isValid());
    QCOMPARE(rec.totalScore(), 0);

    QVERIFY(rec.recordGame(makeSampleGame(2)));   // 本机玩家本局 +2
    QCOMPARE(rec.totalScore(), 2);

    QVERIFY(rec.recordGame(makeSampleGame(1)));   // 再 +1
    QCOMPARE(rec.totalScore(), 3);
}
```

- [ ] **Step 2: 运行测试验证失败**

Run:
```powershell
cd tests
qmake game-record-test.pro -spec win32-g++ "CONFIG+=debug"
mingw32-make -f Makefile.Debug
.\debug\game-record-test.exe
```
Expected: FAIL —— `recorder_inserts_game` 在 `QVERIFY(rec.recordGame(...))` 处失败(占位 `recordGame` 返回 false)。

- [ ] **Step 3: 实现 recordGame**

把 `src/client/game-recorder.cpp` 中的 `recordGame` 占位实现替换为下列完整实现:

```cpp
bool GameRecorder::recordGame(const GameRecord &r)
{
    if (!m_valid)
        return false;

    QSqlDatabase db = QSqlDatabase::database(m_connName);
    if (!db.transaction()) {
        qWarning() << "GameRecorder: 开启事务失败:" << db.lastError().text();
        return false;
    }

    QSqlQuery q(db);

    // 1) game 行
    q.prepare("INSERT INTO game(started_at, ended_at, duration_sec, mode,"
              " mode_name, scenario, player_count, winner_roles)"
              " VALUES(?, ?, ?, ?, ?, ?, ?, ?)");
    q.addBindValue(r.started_at);
    q.addBindValue(r.ended_at);
    q.addBindValue(r.duration_sec);
    q.addBindValue(r.mode);
    q.addBindValue(r.mode_name);
    q.addBindValue(r.scenario);
    q.addBindValue(r.player_count);
    q.addBindValue(r.winner_roles);
    if (!q.exec()) {
        qWarning() << "GameRecorder: 写 game 失败:" << q.lastError().text();
        db.rollback();
        return false;
    }
    const qlonglong gameId = q.lastInsertId().toLongLong();

    // 2) game_player 行(每列顺序须与 ensureSchema 的 CREATE TABLE 一致)
    for (const PlayerGameRecord &p : r.players) {
        const GameStatistics &s = p.stats;
        QSqlQuery pq(db);
        pq.prepare("INSERT INTO game_player("
                   "game_id, seat, screen_name, is_local, is_ai, general,"
                   " general2, role, is_winner, score, mvp_score,"
                   " damage_dealt, damage_dealt_enemy, damage_dealt_ally,"
                   " damage_taken, recover, recover_ally, hp_lost,"
                   " max_single_damage, cards_gained, cards_used,"
                   " cards_responded, cards_discarded, cards_lost,"
                   " cards_given_ally, kills, kills_enemy, kills_ally, alive,"
                   " death_turn, dying_count, rescue_count, first_blood,"
                   " kill_lord, reached_endgame, slash_used, slash_hit,"
                   " jink_used, peach_used, analeptic_used, trick_used,"
                   " equip_used, judge_count, judge_modified)"
                   " VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?,"
                   " ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?,"
                   " ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)");
        pq.addBindValue(gameId);
        pq.addBindValue(p.seat);
        pq.addBindValue(p.screen_name);
        pq.addBindValue(p.is_local ? 1 : 0);
        pq.addBindValue(p.is_ai ? 1 : 0);
        pq.addBindValue(p.general);
        pq.addBindValue(p.general2);
        pq.addBindValue(p.role);
        pq.addBindValue(p.is_winner ? 1 : 0);
        pq.addBindValue(p.score);
        pq.addBindValue(p.mvp_score);
        pq.addBindValue(s.damage_dealt);
        pq.addBindValue(s.damage_dealt_enemy);
        pq.addBindValue(s.damage_dealt_ally);
        pq.addBindValue(s.damage_taken);
        pq.addBindValue(s.recover);
        pq.addBindValue(s.recover_ally);
        pq.addBindValue(s.hp_lost);
        pq.addBindValue(s.max_single_damage);
        pq.addBindValue(s.cards_gained);
        pq.addBindValue(s.cards_used);
        pq.addBindValue(s.cards_responded);
        pq.addBindValue(s.cards_discarded);
        pq.addBindValue(s.cards_lost);
        pq.addBindValue(s.cards_given_ally);
        pq.addBindValue(s.kills);
        pq.addBindValue(s.kills_enemy);
        pq.addBindValue(s.kills_ally);
        pq.addBindValue(s.alive ? 1 : 0);
        pq.addBindValue(s.death_turn);
        pq.addBindValue(s.dying_count);
        pq.addBindValue(s.rescue_count);
        pq.addBindValue(s.first_blood ? 1 : 0);
        pq.addBindValue(s.kill_lord);
        pq.addBindValue(s.reached_endgame ? 1 : 0);
        pq.addBindValue(s.slash_used);
        pq.addBindValue(s.slash_hit);
        pq.addBindValue(s.jink_used);
        pq.addBindValue(s.peach_used);
        pq.addBindValue(s.analeptic_used);
        pq.addBindValue(s.trick_used);
        pq.addBindValue(s.equip_used);
        pq.addBindValue(s.judge_count);
        pq.addBindValue(s.judge_modified);
        if (!pq.exec()) {
            qWarning() << "GameRecorder: 写 game_player 失败:" << pq.lastError().text();
            db.rollback();
            return false;
        }
    }

    // 3) game_turn_snapshot 行
    for (const TurnSnapshot &t : r.snapshots) {
        QSqlQuery sq(db);
        sq.prepare("INSERT INTO game_turn_snapshot("
                   "game_id, turn_index, seat, strength, hp, max_hp,"
                   " handcards, equip_count, alive)"
                   " VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?)");
        sq.addBindValue(gameId);
        sq.addBindValue(t.turn_index);
        sq.addBindValue(t.seat);
        sq.addBindValue(t.strength);
        sq.addBindValue(t.hp);
        sq.addBindValue(t.max_hp);
        sq.addBindValue(t.handcards);
        sq.addBindValue(t.equip_count);
        sq.addBindValue(t.alive ? 1 : 0);
        if (!sq.exec()) {
            qWarning() << "GameRecorder: 写 game_turn_snapshot 失败:" << sq.lastError().text();
            db.rollback();
            return false;
        }
    }

    // 4) 本机玩家积分累加进 profile.total_score
    int localScore = 0;
    for (const PlayerGameRecord &p : r.players) {
        if (p.is_local)
            localScore += p.score;
    }
    if (localScore != 0) {
        QSqlQuery uq(db);
        uq.prepare("UPDATE profile SET value = CAST(value AS INTEGER) + ?"
                   " WHERE key='total_score'");
        uq.addBindValue(localScore);
        if (!uq.exec()) {
            qWarning() << "GameRecorder: 累加 total_score 失败:" << uq.lastError().text();
            db.rollback();
            return false;
        }
    }

    if (!db.commit()) {
        qWarning() << "GameRecorder: 提交事务失败:" << db.lastError().text();
        db.rollback();
        return false;
    }
    return true;
}
```

- [ ] **Step 4: 运行测试验证通过**

Run:
```powershell
cd tests
mingw32-make -f Makefile.Debug
.\debug\game-record-test.exe
```
Expected: PASS —— `Totals: 11 passed, 0 failed, 0 skipped, 0 blacklisted`。

- [ ] **Step 5: 提交**

```bash
git add src/client/game-recorder.cpp tests/game-record-test.cpp
git commit -m "feat: GameRecorder 事务写入一局并累加本机总分"
```

---

## Task 6: 把新文件注册进 QSanguosha.pro

**Files:**
- Modify: `QSanguosha.pro`

本 Task 让三个新增 `src/` 文件进入主工程编译,确认它们在主工程上下文下无语法错误。它们此阶段不被任何对局代码引用,只验证能编过。

- [ ] **Step 1: 在 SOURCES 段登记两个 .cpp**

打开 `QSanguosha.pro`,在 `SOURCES`(约 40-180 行)段内找到其它 `src/core/` 与 `src/client/` 条目附近,加入两行(注意行尾续行符 `\`,不要破坏段尾):

```pro
    src/core/game-record-scoring.cpp \
    src/client/game-recorder.cpp \
```

- [ ] **Step 2: 在 HEADERS 段登记三个 .h**

在 `HEADERS`(约 186-328 行)段内加入三行:

```pro
    src/core/game-record.h \
    src/core/game-record-scoring.h \
    src/client/game-recorder.h \
```

- [ ] **Step 3: 重新 qmake 并构建主工程**

Run(在仓库根目录,PATH 已含 Qt mingw):
```powershell
.\build-and-deploy.ps1 -Qmake
```
Expected: 构建成功完成,无报错。新增三个文件参与编译且无语法错误(`game-recorder.cpp` 用到的 QtSql 由 `.pro` 第 8 行已有的 `QT += ... sql` 提供)。

- [ ] **Step 4: 提交**

```bash
git add QSanguosha.pro
git commit -m "build: 注册对局记录数据层源文件到 QSanguosha.pro"
```

---

## Self-Review 结论

- **Spec 覆盖**:本计划覆盖 spec §5(`GameStatistics` 33 字段全部落为结构体成员与 `game_player` 列)、§6.1(`computeScore`)、§6.2(`computeMvpScore`)、§8(`game` / `game_player` / `game_turn_snapshot` / `profile` 四表 + 索引)、§9(`GameRecorder` 建表 / 写入 / 累加总分)。spec §7(协议)、§10/§11(UI)、§4(StatisticsRule)、§12(模式兼容)不属 p1,留给 p2 起的后续 sub-plan。
- **占位扫描**:无 TBD / TODO;每个代码步骤含完整代码。Task 1 Step 5 的占位实现是 TDD 红灯所需的中间态,Task 2-5 逐个替换为真实现。
- **类型一致性**:`GameStatistics` 字段名在 `game-record.h`、`ensureSchema` 的 CREATE TABLE 列、`recordGame` 的 INSERT 列、`computeMvpScore` 四处一致;`game_player` INSERT 的 44 个 `?` 与 44 个 `addBindValue` 一一对应,顺序与 CREATE TABLE 列顺序一致。

## 后续 sub-plan(不在本计划内)

- **p2**:服务端 `GameStatistics` 累加 —— `StatisticsRule` 全局 TriggerSkill、`TurnStart` 实力快照采样、`Room::gameOver` 算积分/MVP。
- **p3**:协议打通 —— `gameOver` 打包 `arg[2]`、`Client::gameOver` 解析并调 `GameRecorder`。
- **p4**:增强结算界面 + `GameTrendChart` 趋势图。
- **p5**:历史浏览界面 `GameRecordOverview`。
