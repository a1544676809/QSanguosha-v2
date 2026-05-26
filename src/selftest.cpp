#include "selftest.h"

#include "engine.h"
#include "util.h"
#include "room.h"
#include "roomthread.h"
#include "serverplayer.h"
#include "settings.h"
#include "skill.h"
#include "skilldialogregistry.h"
#include "clientplayer.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QTimer>
#include <cstdio>

// 跑一局。返回 true = 正常 game_over;false = 超时。
static bool runOneGame(const QString &mode, int timeoutMs)
{
    Room *room = new Room(nullptr, mode);
    // to_test 属性会让 RoomThread::delay() 跳过所有 AIDelay 睡眠,对局按 CPU 全速跑。
    room->setProperty("to_test", true);
    if (!room->getLuaState())
        fprintf(stderr, "[selftest] WARNING: room lua state is null (LuaAI 未加载,对局走 C++ 后备 AI)\n");

    // addRobotCommand(nullptr, -1):owner 传 nullptr 跳过 owner 校验,
    // arg=-1 表示"补满到 player_count",把房间填满机器人。
    room->addRobotCommand(nullptr, QVariant(-1));

    QEventLoop loop;
    bool finished = false;
    QObject::connect(room, &Room::game_over, &loop, [&](const QString &winner) {
        int rounds = room->getTag("TurnLengthCount").toInt();
        fprintf(stdout, "[selftest] game over, winner=%s rounds=%d\n",
            qPrintable(winner), rounds);
        finished = true;
        loop.quit();
    });

    // 心跳:对局静默推进、无逐回合输出;按墙钟时间打点,确认进程还活着。
    QElapsedTimer elapsed;
    elapsed.start();
    QTimer heartbeat;
    QObject::connect(&heartbeat, &QTimer::timeout, &loop, [&]() {
        // 跨线程读 RoomThread 的状态:严格意义上数据竞争,但仅 read-only
        // 取 tag/计数,做诊断够用,不影响对局。
        int rounds = room->getTag("TurnLengthCount").toInt();
        int alive = room->getAlivePlayers().count();
        ServerPlayer *cur = room->getCurrent();
        QString curInfo;
        if (cur) {
            curInfo = QString("cur=%1(%2/%3hp)").arg(cur->objectName(),
                cur->getGeneralName()).arg(cur->getHp());
        }
        QString players;
        foreach (ServerPlayer *p, room->getAllPlayers()) {
            players += QString(" %1=%2/%3hp/h%4")
                .arg(p->objectName(), p->getGeneralName())
                .arg(p->getHp()).arg(p->getHandcardNum());
        }
        fprintf(stdout, "[selftest] heartbeat: %ds  round=%d  alive=%d  %s\n  players:%s\n",
            int(elapsed.elapsed() / 1000), rounds, alive, qPrintable(curInfo),
            qPrintable(players));
    });
    heartbeat.start(5000);

    QTimer timeout;
    timeout.setSingleShot(true);
    QObject::connect(&timeout, &QTimer::timeout, &loop, [&]() {
        fprintf(stderr, "[selftest] TIMEOUT after %d ms\n", timeoutMs);
        loop.quit();
    });
    timeout.start(timeoutMs);

    room->start();   // QThread::start -> Room::run()
    loop.exec();

    // 真正跑整局对局的是 Room 内部的 RoomThread(getThread()),不是 Room 这个
    // QThread 自身 —— Room::run() 起了 RoomThread 后几毫秒就返回了。game_over
    // 信号发出时 RoomThread 仍在收尾(GameOver 触发、GameFinished 异常退栈)。
    // 必须等它彻底结束再开下一局:否则两局的 RoomThread 会并发操作同一个全局
    // Lua 解释器(Sanguosha->getLuaState(),Lua 不允许多线程并发),把解释器内部
    // 堆写烂 → fail-fast(0xC0000602)。这就是单进程连跑十几局后必崩的真因 ——
    // 此前这里 room->wait() 等的是早已结束的 Room 线程,立刻返回、根本没等。
    if (finished) {
        if (RoomThread *gameThread = room->getThread())
            gameThread->wait(30000);
    }
    room->wait(5000);

    // room 仍不 delete:RoomThread 等停后 delete 本已安全,但 ~Room 会连带删
    // ServerPlayer/卡牌等与引擎全局状态交叉引用的对象,牵涉面大、未验证。泄漏
    // 只会让长跑进程缓慢涨内存,不再是堆损坏;冒烟测试 N 局即退进程,无碍。
    return finished;
}

int runSelfTest(int gameCount, const QString &mode)
{
    // 无缓冲输出:崩溃时也能看到进度,不丢日志。
    setvbuf(stdout, nullptr, _IONBF, 0);
    setvbuf(stderr, nullptr, _IONBF, 0);

    // headless 自对战没有客户端,音效纯属浪费:每次技能/卡牌触发都会走
    // Engine::playAudioEffect 做一次 QFile::exists 磁盘 stat,命中再调进 FMOD
    // (Audio::init 从未调用,System 为空)。关掉 EnableEffects 直接短路这条路径。
    // 只是表现层,不影响对局流程与 AI 决策。
    Config.EnableEffects = false;

    const int timeoutMs = 600000;        // 单局 10 分钟上限

    if (BenchmarkSeed != 0) {
        fprintf(stdout, "[selftest] benchmark mode: seed=%d,%d 局固定种子复现\n",
            BenchmarkSeed, gameCount);
        // os.time 冻成常量,消除脚本侧基于墙钟的节流抖动。
        FreezeLuaClock(Sanguosha->getLuaState());
    }

    int ok = 0;
    qint64 total = 0, best = -1, worst = -1;
    for (int i = 0; i < gameCount; i++) {
        fprintf(stdout, "[selftest] === game %d/%d ===\n", i + 1, gameCount);
        QElapsedTimer t;
        t.start();
        bool good = runOneGame(mode, timeoutMs);
        qint64 ms = t.elapsed();
        if (!good) {
            fprintf(stderr, "[selftest] game %d FAILED\n", i + 1);
            return 1;
        }
        ok++;
        total += ms;
        if (best < 0 || ms < best) best = ms;
        if (worst < 0 || ms > worst) worst = ms;
        fprintf(stdout, "[selftest] game %d done in %d ms\n", i + 1, int(ms));
    }
    fprintf(stdout, "[selftest] all %d games passed\n", ok);
    if (ok > 0)
        fprintf(stdout, "[selftest] wall: total=%d ms, avg=%d ms, min=%d ms, max=%d ms\n",
            int(total), int(total / ok), int(best), int(worst));
    return 0;
}

int runDialogCheck()
{
    setvbuf(stdout, nullptr, _IONBF, 0);
    setvbuf(stderr, nullptr, _IONBF, 0);

    // 部分对话框(如 fuping/fengying 的 GuhuoDialog)构造时读全局 Self 的属性/标记。
    // -dialogcheck 没有真实对局,补一个空 ClientPlayer 兜底:属性/标记全空,
    // 对话框照样能构造完整,只是内容为空 —— 对「能否造出对话框」的校验足够。
    if (Self == nullptr)
        Self = new ClientPlayer(nullptr);

    int total = 0, failed = 0;
    foreach (const QString &name, Sanguosha->getSkillNames()) {
        const Skill *skill = Sanguosha->getSkill(name);
        if (skill == nullptr || skill->dialogInfo().type.isEmpty())
            continue;
        total++;
        QDialog *dialog = SkillDialogRegistry::dialogFor(skill);
        if (dialog == nullptr) {
            fprintf(stderr, "[dialogcheck] FAIL skill='%s' type='%s' -> nullptr\n",
                qPrintable(skill->objectName()), qPrintable(skill->dialogInfo().type));
            failed++;
        } else {
            fprintf(stdout, "[dialogcheck] ok   skill='%s' type='%s'\n",
                qPrintable(skill->objectName()), qPrintable(skill->dialogInfo().type));
        }
    }
    fprintf(stdout, "[dialogcheck] %d skills with dialog, %d failed\n", total, failed);
    return failed == 0 ? 0 : 1;
}
