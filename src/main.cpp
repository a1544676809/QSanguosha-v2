#include <cstring>

#include <QHash>
#include <QToolTip>
#include <QHelpEvent>
#include <QWidget>
#include <QScreen>
#include <QGuiApplication>
#include <QApplication>
#include <QDir>
#include <QDialog>
#include <QPushButton>
#include <QHBoxLayout>
#include <QSet>
#include <QDialogButtonBox>
#include <QTimer>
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

namespace {

// 把对话框 / 窗口里 QWidget 的 tooltip 显示时长顶到 60 秒。默认 Qt 按文本长度
// 估算时长(约 10 秒起),选将界面、武将一览里悬停看长技能描述时常常没读完就
// 自己消失了 —— 这本是 Qt5 时代做过的优化,但当时只覆盖了游戏主场景(走
// RoomScene::helpEvent),对话框这类普通 QWidget 一直是 Qt 默认时长。
//
// 装在 qApp 上拦截 QEvent::ToolTip:命中带 tooltip 文本的 widget 时,改用
// QToolTip::showText 的 msecDisplayTime 参数把上限顶到 60 秒,并把 widget 自身
// 矩形作为 rect 传入 —— 鼠标移出该 widget 即收起。实际效果是「悬停期间提示一直
// 在,移开立即消失」,60 秒只是兜底上限,正常读技能根本碰不到。
//
// 游戏主场景(QGraphicsView)的图形项 tooltip 不受影响:那里 ToolTip 事件落在
// viewport 上,而 viewport 自身 toolTip() 为空,本过滤器放行,交由 QGraphicsView
// 转发给 RoomScene::helpEvent 处理(它已自行延长到 60 秒)。两条路互不干扰。
//
// 重写虚函数 eventFilter 不涉及信号槽,无需 Q_OBJECT / moc,内联即可。
class ToolTipDurationFilter : public QObject
{
public:
    using QObject::QObject;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::ToolTip) {
            if (QWidget *w = qobject_cast<QWidget *>(watched)) {
                const QString tip = w->toolTip();
                if (!tip.isEmpty()) {
                    QHelpEvent *help = static_cast<QHelpEvent *>(event);
                    QToolTip::showText(help->globalPos(), tip, w, w->rect(), 60 * 1000);
                    event->setAccepted(true);
                    return true;
                }
            }
        }
        return QObject::eventFilter(watched, event);
    }
};

// 让顶层弹窗大小自适应可见区域:窗口若比屏幕(或移动端 app 当前大小)还大,
// 自动收缩到能放下的尺寸。只调大小、不限制位置 —— 用户仍可自由拖动窗口。
// 平台策略:桌面(Windows/macOS/Linux)按屏幕可用区域(screen availableGeometry);
// 移动端(Android/iOS)按 app 当前大小(主窗口几何区域)。监听 Show / Resize。
class WindowBoundsFilter : public QObject
{
public:
    using QObject::QObject;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        const QEvent::Type type = event->type();
        if (type == QEvent::Resize || type == QEvent::Show) {
            QWidget *w = qobject_cast<QWidget *>(watched);
            if (w && w->isWindow() && !w->isMaximized() && !w->isFullScreen()) {
                clampWindowToScreen(w);
            }
        }
        return QObject::eventFilter(watched, event);
    }

private:
    void clampWindowToScreen(QWidget *w)
    {
        const QRect geo = w->geometry();
        if (geo.isEmpty())
            return;
        QRect avail;
#if defined(ANDROID) || defined(QSAN_IOS)
        // 移动端:不做窗口尺寸收缩 —— Qt 在 iOS/Android 上对话框(含 exec())
        // 本身是全屏覆盖,尺寸由平台管理;这里若再按"主窗口/屏幕"去 resize,
        // 会把对话框压缩/移位,导致内容或 OK/Cancel 按钮被挤出屏幕(自由选将
        // 一度"打开后关不上"即源于此)。移动端也没有 PC 的多窗口/焦点切换
        // 语义,不做 clamp,点空白处窗口也不会被盖。
        return;
#else
        // 桌面:窗口所在屏幕的可用区域(排除任务栏/刘海等)。
        QScreen *screen = w->screen();
        if (!screen)
            screen = QGuiApplication::screenAt(geo.center());
        if (!screen)
            return;
        avail = screen->availableGeometry();
        if (!avail.isValid())
            return;
#endif

        // 只收缩尺寸,不动位置 —— 允许用户把窗口拖到任意位置(包括屏幕外)。
        QRect clamped = geo;
        if (clamped.width() > avail.width())
            clamped.setWidth(avail.width());
        if (clamped.height() > avail.height())
            clamped.setHeight(avail.height());

        if (clamped.size() != geo.size()) {
            w->resize(clamped.size());
            // resize 会触发新 Resize 事件,配合上面的判断可收敛。
        }
    }
};

#if defined(ANDROID) || defined(QSAN_IOS)
// 移动端对话框关闭入口:iOS/Android 没有 PC 标题栏的 X 关闭按钮,而无
// OK/Cancel 的对话框(武将一览、卡牌一览等)在 Windows 上靠标题栏 X 关闭,
// 移动端一旦打开就关不上。这里在 Show 时给「没有任何关闭途径」的 QDialog
// 自动在右上角注入一个 ✕ 关闭按钮(点击 reject)。已有关闭按钮的跳过。
class MobileDialogCloseFilter : public QObject
{
public:
    using QObject::QObject;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::Show) {
            QDialog *dlg = qobject_cast<QDialog *>(watched);
            if (dlg && !m_handled.contains(dlg)) {
                m_handled.insert(dlg);
                if (!hasCloseWay(dlg)) {
                    QPushButton *btn = addCloseButton(dlg);
                    m_closeButtons.insert(dlg, btn);
                    // 等布局/尺寸稳定后再定位(Show 时 sizeHint 可能未定)。
                    QTimer::singleShot(0, dlg, [this, dlg]() {
                        if (QPushButton *b = m_closeButtons.value(dlg))
                            positionCloseButton(dlg, b);
                    });
                }
            }
        } else if (event->type() == QEvent::Resize) {
            QDialog *dlg = qobject_cast<QDialog *>(watched);
            if (dlg) {
                if (QPushButton *b = m_closeButtons.value(dlg))
                    positionCloseButton(dlg, b);
            }
        }
        return QObject::eventFilter(watched, event);
    }

private:
    QSet<QWidget *> m_handled;
    QHash<QWidget *, QPushButton *> m_closeButtons;

    // 判断对话框是否已有关闭途径:存在 OK/Cancel/Close 文本按钮,或已有
    // 标题栏关闭按钮(Qt::WindowCloseButtonHint),或非顶层(模态嵌入)。
    bool hasCloseWay(QDialog *dlg)
    {
        if (!dlg->isWindow())
            return true;
        if (dlg->windowFlags() & Qt::WindowCloseButtonHint)
            return true;
        return findCloseButton(dlg) != nullptr;
    }

    QAbstractButton *findCloseButton(QWidget *root)
    {
        const QList<QPushButton *> btns = root->findChildren<QPushButton *>();
        for (QPushButton *b : btns) {
            const QString t = b->text().trimmed();
            if (t.isEmpty())
                continue;
            if (t == tr("OK") || t == tr("Cancel") || t == tr("Close") || t == tr("Done")
                || t == tr("确定") || t == tr("取消") || t == tr("关闭"))
                return b;
        }
        return nullptr;
    }

    QPushButton *addCloseButton(QDialog *dlg)
    {
        // 右上角固定 ✕ 按钮,点击关闭(reject)。
        QPushButton *closeBtn = new QPushButton(QStringLiteral("✕"), dlg);
        closeBtn->setObjectName(QStringLiteral("mobileCloseButton"));
        closeBtn->setFixedSize(40, 40);
        closeBtn->setCursor(Qt::PointingHandCursor);
        connect(closeBtn, &QPushButton::clicked, dlg, &QDialog::reject);
        closeBtn->show();
        return closeBtn;
    }

    void positionCloseButton(QDialog *dlg, QPushButton *btn)
    {
        btn->move(dlg->width() - btn->width() - 4, 4);
    }
};
#endif

} // namespace

int main(int argc, char *argv[])
{
#ifdef ANDROID
	AndroidAssets::copyAssetsToWritableLocation();
	QDir::setCurrent(AndroidAssets::getWritableDataPath());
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

    // 快照系统默认 palette,切主题恢复原生观感用(须在首次 applyColorScheme 前)。
    initWidgetPalette();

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

    // 语言:zh_CN 加载中文本地化;en 用源文本(不加载 .qm)。
    // 只影响走 tr() 的控件文字,技能/卡牌名等数据层不受影响。
    // 必须在 new Engine 之前安装:Engine 构造会用 tr() 填 modes 等全局表,
    // 若翻译器未就位,这些文本会被固化成英文源文本,之后即使切回中文也不会刷新
    // (启动服务器界面选几 v 几的地方就是 modes 表,曾因此卡在英文)。
    // Settings Config 全局对象已打开 config.ini,这里直接读 Language 即可。
    if (Config.value("Language", "zh_CN").toString() != "en") {
        QTranslator *qt_translator = new QTranslator(qApp);
        QTranslator *translator = new QTranslator(qApp);
        // 翻译文件缺失不致命:Qt 内置文案与 hard-coded 中文都能正常显示,只是
        // 缺少本地化覆盖。
        (void)qt_translator->load("qt_zh_CN.qm");
        (void)translator->load("sanguosha.qm");
        qApp->installTranslator(qt_translator);
        qApp->installTranslator(translator);
    }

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

    // 加载基础样式表并缓存,再按 Config.WidgetTheme 拼接通用控件主题。
    // 这样切 ColorScheme / WidgetTheme 时(applyColorScheme 内部)能重建完整样式表。
    QFile file("qss/sanguosha.qss");
    if (file.open(QIODevice::ReadOnly)) {
        QTextStream stream(&file);
        Config.BaseStyleSheet = stream.readAll();
    }
    applyWidgetTheme();

    // 全局延长 QWidget tooltip 显示时长(选将/武将一览等对话框里悬停看长技能
    // 描述不再读到一半就消失;详见 ToolTipDurationFilter 注释)。挂在 qApp 上、
    // 父对象设为 qApp,随应用生命周期存活与回收。
    qApp->installEventFilter(new ToolTipDurationFilter(qApp));

    // 全局把顶层窗口钳制在屏幕内(小屏设备/高分屏上窗口常被拖出屏幕外,
    // 见 WindowBoundsFilter 注释)。三平台统一逻辑。
    qApp->installEventFilter(new WindowBoundsFilter(qApp));

#if defined(ANDROID) || defined(QSAN_IOS)
    // 移动端对话框缺标题栏 X 关闭按钮,给无 OK/Cancel 的对话框注入 ✕ 关闭按钮。
    qApp->installEventFilter(new MobileDialogCloseFilter(qApp));
#endif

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