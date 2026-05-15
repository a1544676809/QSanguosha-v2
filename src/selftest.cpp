#include "selftest.h"

#include "engine.h"
#include "room.h"
#include "serverplayer.h"
#include "settings.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QTimer>
#include <cstdio>

// 跑一局。返回 true = 正常 game_over;false = 超时。
static bool runOneGame(const QString &mode, int timeoutMs)
{
    Room *room = new Room(nullptr, mode);
    if (!room->getLuaState())
        fprintf(stderr, "[selftest] WARNING: room lua state is null (LuaAI 未加载,对局走 C++ 后备 AI)\n");

    // addRobotCommand(nullptr, -1):owner 传 nullptr 跳过 owner 校验,
    // arg=-1 表示"补满到 player_count",把房间填满机器人。
    room->addRobotCommand(nullptr, QVariant(-1));

    QEventLoop loop;
    bool finished = false;
    QObject::connect(room, &Room::game_over, &loop, [&](const QString &winner) {
        fprintf(stdout, "[selftest] game over, winner=%s\n", qPrintable(winner));
        finished = true;
        loop.quit();
    });

    // 心跳:对局静默推进、无逐回合输出;按墙钟时间打点,确认进程还活着。
    QElapsedTimer elapsed;
    elapsed.start();
    QTimer heartbeat;
    QObject::connect(&heartbeat, &QTimer::timeout, &loop, [&]() {
        fprintf(stdout, "[selftest] heartbeat: %ds\n", int(elapsed.elapsed() / 1000));
    });
    heartbeat.start(30000);

    QTimer timeout;
    timeout.setSingleShot(true);
    QObject::connect(&timeout, &QTimer::timeout, &loop, [&]() {
        fprintf(stderr, "[selftest] TIMEOUT after %d ms\n", timeoutMs);
        loop.quit();
    });
    timeout.start(timeoutMs);

    room->start();   // QThread::start -> Room::run()
    loop.exec();

    // 此处不 delete room:~Room 会连带销毁其 RoomThread 子线程,而子线程未必
    // 已停,直接 delete 触发 Qt 致命错误。冒烟测试跑完 N 局即退进程,泄漏的
    // Room 由进程退出统一回收,无碍。
    room->wait(5000);
    return finished;
}

int runSelfTest(int gameCount)
{
    // 无缓冲输出:崩溃时也能看到进度,不丢日志。
    setvbuf(stdout, nullptr, _IONBF, 0);
    setvbuf(stderr, nullptr, _IONBF, 0);

    const QString mode = "08p";   // 标准 8 人身份局
    const int timeoutMs = 600000;        // 单局 10 分钟上限

    int ok = 0;
    for (int i = 0; i < gameCount; i++) {
        fprintf(stdout, "[selftest] === game %d/%d ===\n", i + 1, gameCount);
        if (runOneGame(mode, timeoutMs))
            ok++;
        else {
            fprintf(stderr, "[selftest] game %d FAILED\n", i + 1);
            return 1;
        }
    }
    fprintf(stdout, "[selftest] all %d games passed\n", ok);
    return 0;
}
