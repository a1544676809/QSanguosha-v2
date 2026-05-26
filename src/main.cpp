#include <cstring>

#include <QHash>

#include "mainwindow.h"
#include "settings.h"
#include "banpair.h"
#include "server.h"
//#include "serverplayer.h"
#include "engine.h"
#include "package.h"
#include "crashhandler.h"
#include "serverlog.h"
#include "selftest.h"

#ifdef ANDROID
#include "android_assets.h"
#endif

int main(int argc, char *argv[])
{
#ifdef ANDROID
	AndroidAssets::copyAssetsToWritableLocation();
#endif
    CrashHandler::install();

    // 隐藏入口:-crashtest <type> 触发一次崩溃用于验证 crash handler
    if (argc > 2 && strcmp(argv[1], "-crashtest") == 0) {
        new QCoreApplication(argc, argv); // selfTest 可能用到 CWD
        CrashHandler::selfTest(argv[2]);
        return 0; // 正常情况下不会执行到这里
    }

    // Qt6 默认开启高 DPI 缩放与高 DPI pixmap,AA_EnableHighDpiScaling /
    // AA_UseHighDpiPixmaps 已废弃,无需再 setAttribute。

    if (argc > 1 && strcmp(argv[1], "-server") == 0)
        new QCoreApplication(argc, argv);
    else if (argc > 1 && strcmp(argv[1], "-manual") == 0) {
        new QCoreApplication(argc, argv);
        Sanguosha = new Engine(true);
        return 0;
    } else if (argc > 1 && strcmp(argv[1], "-selftest") == 0) {
        new QCoreApplication(argc, argv);
        // 默认 5 局。单进程连跑十几局后会因泄漏的 Room 累积撞堆损坏 fail-fast
        // (详见 selftest.cpp 注释),5 局留足安全余量;要更多局请走多进程多开。
        int games = (argc > 2) ? QString(argv[2]).toInt() : 5;
        if (games < 1) games = 5;
        // 第三个参数为对局模式串,缺省 "08p"(8 人身份局)。
        QString mode = (argc > 3) ? QString(argv[3]) : QString("08p");
        // 第四个参数:基准测试随机种子。给定非 0 值即进入基准模式 —— 所有 qsrand
        // 与 Lua math.random 都用固定种子、QHash 遍历顺序固定为 0,N 局对局逐一
        // 可复现,排除局长方差,供性能 A/B 对比。qSetGlobalQHashSeed 必须在 Engine
        // 构造前调用(引擎构造期已大量建表)。
        int seed = (argc > 4) ? QString(argv[4]).toInt() : 0;
        if (seed != 0) {
            BenchmarkSeed = seed;
            QHashSeed::setDeterministicGlobalSeed();
            // 让嵌入式 Lua 固定字符串哈希种子(makeseed 读此环境变量),
            // 否则 pairs() 遍历顺序逐进程变化,AI 决策无法复现。须在 Engine
            // 构造前置好(引擎构造期即建 Lua 状态)。
            qputenv("QSAN_LUA_DETSEED", "1");
            // qsanRng() 单例首次构造用系统熵。若不在 Engine 构造前立即
            // qsrand 到 BenchmarkSeed,Engine 构造与 modded extension 初始化期
            // 大量 qrand 调用会消耗系统熵序列,污染 Engine 内部状态(注册序
            // 等),让 getRandomGenerals 等后续 RNG 也跨进程发散 —— 实测两次
            // 同 seed 跑选将就已经不同。这里必须 seed 一次。
            qsrand(uint(seed));
        }
        Sanguosha = new Engine;
        Config.init();
        // -allpackages:压测/兼容性排查用,临时启用全部非 Scenario / 非 SpecialPlay
        // 包,不写回 QSettings(不污染用户配置)。
        if (qApp->arguments().contains("-allpackages")) {
            Config.EnabledPackages.clear();
            Config.BanPackages.clear();
            foreach (const Package *pkg, Sanguosha->getPackages()) {
                const QString name = pkg->objectName();
                if (pkg->inherits("Scenario") || packageGroupOf(name) == PackageGroup::SpecialPlay)
                    Config.BanPackages << name;
                else
                    Config.EnabledPackages << name;
            }
            printf("[selftest] -allpackages: %lld 包启用, %lld 包仍禁(Scenario/SpecialPlay)\n",
                (long long)Config.EnabledPackages.count(),
                (long long)Config.BanPackages.count());
        }
        return runSelfTest(games, mode);
    } else if (argc > 1 && strcmp(argv[1], "-dialogcheck") == 0) {
        // QDialog 是 QWidget,构造前必须有 QApplication(不能用 QCoreApplication)
        new QApplication(argc, argv);
        Sanguosha = new Engine;
        Config.init();
        return runDialogCheck();
    } else
        new QApplication(argc, argv);

    QCoreApplication::addLibraryPath(QCoreApplication::applicationDirPath() + "/plugins");

#ifdef Q_OS_MAC
#ifdef QT_NO_DEBUG
    QDir::setCurrent(qApp->applicationDirPath());
#endif
#endif

#ifdef Q_OS_LINUX
    QDir dir("lua");
    if (dir.exists() && dir.exists("config.lua")) {
        // things look good and use current dir
    } else
        QDir::setCurrent(qApp->applicationFilePath().replace("games", "share"));
#endif

    // initialize random seed for later use
    qsrand(qsanRandomSeed());

    QTranslator qt_translator, translator;
    // 翻译文件缺失不致命:Qt 内置文案与 hard-coded 中文都能正常显示,只是
    // 缺少本地化覆盖。这里显式 (void) 让 nodiscard 警告闭嘴,语义不变。
    (void)qt_translator.load("qt_zh_CN.qm");
    (void)translator.load("sanguosha.qm");

    qApp->installTranslator(&qt_translator);
    qApp->installTranslator(&translator);

    Sanguosha = new Engine;

	qApp->setApplicationVersion(Sanguosha->getVersionNumber()); // 设置当前版本号
	qApp->setApplicationName("QSanguosha");

    // Engine 已就绪,把真实版本号补登记给 crash handler(install() 时拿不到)
    CrashHandler::setVersion(Sanguosha->getVersionNumber().toUtf8().constData());

    Config.init();
    applyColorScheme(Config.ColorScheme);
    qApp->setFont(Config.AppFont);
    BanPair::loadBanPairs();

    // Config.init 完成后 buildGameConfigSummary() 可用,在此处启用服务端日志:
    // banner 段需要 Engine 版本号 + Settings 配置摘要,二者都已就绪。
    ServerLog::init();

    if (qApp->arguments().contains("-server")) {
        Server *server = new Server(qApp);
        printf("Server is starting on port %u\n", Config.ServerPort);

        if (server->listen())
            printf("Starting successfully\n");
        else {
            delete server;
            printf("Starting failed!\n");
        }

        int ret = qApp->exec();
        CrashHandler::beginShutdown(); // 进入正常关闭流程,退出清理阶段的崩溃不再上报
        ServerLog::shutdown();
        return ret;
    }

    QFile file("qss/sanguosha.qss");
    if (file.open(QIODevice::ReadOnly)) {
        QTextStream stream(&file);
        qApp->setStyleSheet(stream.readAll());
    }

    MainWindow *main_window = new MainWindow;
    Sanguosha->setParent(main_window);
    main_window->show();

#ifdef AUDIO_SUPPORT
    Audio::init();
	Config.FrontBGMVolume = Config.value("FrontBGMVolume", 1.0f).toFloat();
	if (Config.FrontBGMVolume>0&&QFile::exists("audio/system/BGM/front-bgm.ogg")){
		Audio::playBGM("audio/system/BGM/front-bgm.ogg");
		Audio::setBGMVolume(Config.FrontBGMVolume);
	}
#endif

    foreach (QString arg, qApp->arguments()) {
        if (arg.startsWith("-connect:")) {
            arg.remove("-connect:");
            Config.HostAddress = arg;
            Config.setValue("HostAddress", arg);

            main_window->startConnection();
            break;
        }
    }

    int ret = qApp->exec();
    CrashHandler::beginShutdown(); // 进入正常关闭流程,退出清理阶段的崩溃不再上报
    ServerLog::shutdown();
    return ret;
}