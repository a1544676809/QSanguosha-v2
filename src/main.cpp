#include <cstring>

#include <QHash>
#include <QToolTip>
#include <QHelpEvent>
#include <QWidget>
#include <QScreen>
#include <QGuiApplication>
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QTextStream>
#include <QDateTime>
#include <QDialog>
#include <QPushButton>
#include <QHBoxLayout>
#include <QSet>
#include <QStandardPaths>
#include <QDialogButtonBox>
#include <QTimer>
#include <QHash>
#include <QLabel>
#include <QMouseEvent>
#include <QAbstractButton>
#include <QLineEdit>
#include <QComboBox>
#include <QSlider>
#include <QSpinBox>
#include <QTextEdit>
#include <QTextBrowser>
#include <QPlainTextEdit>
#include <QListView>
#include <QTableView>
#include <QTreeView>
#include <QScrollBar>
#include <QGraphicsView>
#include <QGraphicsScene>
#include <QGraphicsItem>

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
#include "vfs.h"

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
        // 移动端:按屏幕可用区域收缩(修复启动服务器/武将一览/卡牌一览等窗口超屏)。
        // 注意不能用 activeWindow():对话框弹出/失焦时 activeWindow 会随之变化,
        // 导致点空白处对话框被当成"缩小到自身"或"盖到主窗口后面"。始终用
        // primaryScreen 的可用区域,稳定不随焦点变 —— 移动端没有 PC 的
        // 多窗口/焦点切换语义,窗口统一按屏幕大小约束。
        QScreen *screen = QGuiApplication::primaryScreen();
        if (!screen)
            return;
        avail = screen->availableGeometry();
        if (!avail.isValid())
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
// 移动端交互统一处理(QDialog 级):
// 1) 关闭按钮:iOS/Android 无 PC 标题栏 X,给「没有 OK/Cancel/Close 按钮」的
//    对话框(武将一览、卡牌一览等)在底部加一个明确的「关闭」按钮(点击 reject)。
// 2) 拖动窗口:按住对话框空白处(非按钮/输入框/可交互控件)拖动,窗口跟随移动。
// 3) 长按详情:PC 靠鼠标悬停看 tooltip,移动端无 hover —— 长按带 tooltip 的
//    widget 超过阈值毫秒后,弹出一个详情浮窗显示其 tooltip;再点任意空白处隐藏。
// 4) 长按时长可在配置里调(Config.LongPressDelay,毫秒,默认 500)。
class MobileUiFilter : public QObject
{
public:
    using QObject::QObject;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        const QEvent::Type type = event->type();
        QWidget *w = qobject_cast<QWidget *>(watched);

        // --- QGraphicsView viewport:场景图形项长按(武将牌/技能按钮 tooltip)---
        if (w) {
            QGraphicsView *view = qobject_cast<QGraphicsView *>(w->parentWidget());
            if (view && view->viewport() == w) {
                if (type == QEvent::MouseButtonPress) {
                    QMouseEvent *me = static_cast<QMouseEvent *>(event);
                    const QString tip = sceneItemTipAt(view, me->position().toPoint());
                    if (!tip.isEmpty())
                        startLongPress(w, tip);
                } else if (type == QEvent::MouseButtonRelease) {
                    stopLongPress(w);
                }
            }
        }

        // --- QDialog(或其子控件):关闭按钮 / 拖动 / 控件长按 ---
        if (w) {
            QWidget *top = w->window();
            QDialog *dlg = qobject_cast<QDialog *>(top);
            if (dlg) {
                if (type == QEvent::Show && w == dlg) {
                    // 重复打开已存在的窗口(单例对话框如武将/卡牌/剧情一览)
                    // 时提到最前:Qt 对已可见窗口再 show() 不一定置前,显式 raise。
                    if (dlg->isVisible())
                        dlg->raise();
                    // 移动端:若对话框固定尺寸超屏(武将/卡牌/剧情一览等 ui 写死
                    // 桌面尺寸),铺满屏幕,避免内容/关闭按钮被挤出屏幕。
                    QScreen *sc = QGuiApplication::primaryScreen();
                    if (sc) {
                        const QRect avail = sc->availableGeometry();
                        if (dlg->width() > avail.width() || dlg->height() > avail.height()) {
                            dlg->resize(avail.size());
                            dlg->move(avail.topLeft());
                        }
                    }
                    if (!m_handled.contains(dlg)) {
                        m_handled.insert(dlg);
                        if (!hasCloseWay(dlg))
                            addCloseButton(dlg);
                    }
                } else if (type == QEvent::Resize && w == dlg) {
                    if (QPushButton *b = m_closeButtons.value(dlg))
                        positionCloseButton(dlg, b);
                } else if (type == QEvent::MouseButtonPress) {
                    if (!isInteractive(w))
                        startDrag(dlg, static_cast<QMouseEvent *>(event));
                    startLongPress(w, w->toolTip());
                } else if (type == QEvent::MouseButtonRelease) {
                    stopDrag();
                    stopLongPress(w);
                } else if (type == QEvent::MouseMove) {
                    doDrag(dlg, static_cast<QMouseEvent *>(event));
                }
            }
        }

        // 点任意非详情浮窗区域隐藏长按详情。
        if (type == QEvent::MouseButtonPress && m_detailWidget && w != m_detailWidget)
            hideDetail();
        return QObject::eventFilter(watched, event);
    }

private:
    // 取 QGraphicsView 视口坐标下最上层带 tooltip 的图形项文本。
    QString sceneItemTipAt(QGraphicsView *view, const QPoint &vpPos)
    {
        if (!view->scene())
            return QString();
        const QPointF scenePos = view->mapToScene(vpPos);
        const QList<QGraphicsItem *> items = view->scene()->items(scenePos);
        for (QGraphicsItem *item : items) {
            const QString tip = item->toolTip();
            if (!tip.isEmpty())
                return tip;
        }
        return QString();
    }

private:
    QSet<QWidget *> m_handled;
    QHash<QWidget *, QPushButton *> m_closeButtons;

    // --- 拖动 ---
    QWidget *m_dragTarget = nullptr;
    QPoint m_dragOffset;

    void startDrag(QWidget *w, QMouseEvent *e)
    {
        if (m_dragTarget)
            return;
        m_dragTarget = w;
        m_dragOffset = e->globalPosition().toPoint() - w->frameGeometry().topLeft();
    }

    void doDrag(QWidget *w, QMouseEvent *e)
    {
        if (m_dragTarget != w)
            return;
        if (m_detailWidget)
            return; // 长按详情已显示,不再拖动。
        w->move(e->globalPosition().toPoint() - m_dragOffset);
    }

    void stopDrag() { m_dragTarget = nullptr; }

    // --- 长按详情 ---
    QWidget *m_pressWidget = nullptr;
    QString m_pressTooltip;
    QTimer *m_longPressTimer = nullptr;
    QTextBrowser *m_detailWidget = nullptr;
    QWidget *m_detailAnchor = nullptr;

    void startLongPress(QWidget *w, const QString &tip)
    {
        // 仅在带 tooltip 的控件上启用长按。
        if (tip.isEmpty())
            return;
        if (!m_longPressTimer) {
            m_longPressTimer = new QTimer(this);
            m_longPressTimer->setSingleShot(true);
            connect(m_longPressTimer, &QTimer::timeout, this, [this]() {
                if (m_pressWidget)
                    showDetail(m_pressWidget, m_pressTooltip);
            });
        }
        m_pressWidget = w;
        m_pressTooltip = tip;
        m_longPressTimer->start(qMax(200, Config.LongPressDelay));
    }

    void stopLongPress(QWidget *w)
    {
        if (m_pressWidget != w)
            return;
        if (m_longPressTimer)
            m_longPressTimer->stop();
        m_pressWidget = nullptr;
    }

    void showDetail(QWidget *anchor, const QString &text)
    {
        hideDetail();
        if (text.isEmpty())
            return;
        QRect avail = QGuiApplication::primaryScreen()->availableGeometry();
        const int maxW = 360;
        m_detailWidget = new QTextBrowser;
        m_detailWidget->setObjectName(QStringLiteral("mobileDetail"));
        if (text.startsWith('<'))
            m_detailWidget->setHtml(text);
        else
            m_detailWidget->setPlainText(text);
        m_detailWidget->setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        m_detailWidget->setMaximumWidth(maxW);
        m_detailWidget->setStyleSheet(QStringLiteral(
            "background:#2b2b2b; color:#eee; border:1px solid #555;"
            "border-radius:6px; padding:8px; font-size:14px;"));
        m_detailWidget->setWindowFlags(Qt::ToolTip);
        m_detailWidget->show();
        m_detailAnchor = anchor;
        // 高度按文本内容自适应,但不超过屏幕可用区 85%,超出部分滚动查看。
        const int contentH = m_detailWidget->document()->size().height();
        const int maxH = qMax(100, avail.height() * 85 / 100);
        const int h = qMin(contentH + 30, maxH);
        m_detailWidget->resize(qMin(maxW, avail.width() - 8), h);
        // 定位在锚点下方,超出屏幕则上移。
        const QPoint gp = anchor->mapToGlobal(QPoint(0, anchor->height() + 4));
        int x = qMin(gp.x(), avail.right() - m_detailWidget->width() - 4);
        int y = gp.y();
        if (y + h > avail.bottom() - 4)
            y = qMax(avail.top() + 4, gp.y() - h - anchor->height() - 8);
        m_detailWidget->move(x, y);
    }

    void hideDetail()
    {
        if (m_detailWidget) {
            m_detailWidget->deleteLater();
            m_detailWidget = nullptr;
        }
        m_detailAnchor = nullptr;
    }

    // 是否为可交互控件(按钮/输入框/滑条等),这些区域不用于拖动窗口。
    bool isInteractive(QObject *w)
    {
        return qobject_cast<QAbstractButton *>(w)
               || qobject_cast<QLineEdit *>(w)
               || qobject_cast<QComboBox *>(w)
               || qobject_cast<QSlider *>(w)
               || qobject_cast<QSpinBox *>(w)
               || qobject_cast<QTextEdit *>(w)
               || qobject_cast<QPlainTextEdit *>(w)
               || qobject_cast<QListView *>(w)
               || qobject_cast<QTableView *>(w)
               || qobject_cast<QTreeView *>(w)
               || qobject_cast<QScrollBar *>(w);
    }

    // 判断对话框是否已有关闭途径:存在 OK/Cancel/Close 文本按钮,或已有标题栏关闭。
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

    // 在对话框底部加「关闭」按钮。用一个小布局垫底:若对话框已有垂直布局,
    // 把按钮 append 进去;否则用绝对定位放底部居中。
    void addCloseButton(QDialog *dlg)
    {
        QPushButton *btn = new QPushButton(tr("Close"), dlg);
        btn->setObjectName(QStringLiteral("mobileCloseButton"));
        btn->setMinimumHeight(44);
        btn->setCursor(Qt::PointingHandCursor);
        connect(btn, &QPushButton::clicked, dlg, &QDialog::reject);
        m_closeButtons.insert(dlg, btn);
        btn->show();
        QTimer::singleShot(0, dlg, [this, dlg]() {
            if (QPushButton *b = m_closeButtons.value(dlg))
                positionCloseButton(dlg, b);
        });
    }

    void positionCloseButton(QDialog *dlg, QPushButton *btn)
    {
        // 绝对定位到对话框右上角,不参与内容布局 —— 布局里的内容(表格/滚动
        // 区)可能占满窗口,把底部按钮挤出可视区(武将/卡牌/剧情一览都这样)。
        // 右上角固定可见,随 Resize 更新。
        btn->adjustSize();
        btn->setFixedSize(qMax(64, btn->width() + 24), qMax(36, btn->height() + 8));
        btn->move(dlg->width() - btn->width() - 8, 8);
        btn->raise();
    }
};
#endif

// 全平台:单例对话框(武将一览/卡牌一览/剧情一览等)重复打开时提到最前。
// 这些窗口用 static/getInstance 单例 + show(),Qt 对已可见窗口再 show() 不
// 一定置前,这里在 Show 时检测,若已可见则 raise + activateWindow。
class DialogRaiseFilter : public QObject
{
public:
    using QObject::QObject;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::Show) {
            if (QDialog *dlg = qobject_cast<QDialog *>(watched)) {
                if (dlg->isVisible()) {
                    dlg->raise();
                    dlg->activateWindow();
                }
            }
        }
        return QObject::eventFilter(watched, event);
    }
};

} // namespace

#ifdef QSAN_IOS
// 启动探针(LiveContainer 排障用):把每个启动阶段的日志追加写进可写数据目录的
// startup.log,通过 iOS 文件共享即可查看。用来区分「二进制根本没加载成功」还是
// 「加载后崩在了某个启动阶段」—— 若日志一行都没有,说明 QSanguosha 的 dylib
// 压根没被 LiveContainer 载入(拒绝/签名/dyld 层问题);若停在某行,即崩在那之后。
//
// 注意:iOS 上 crash 时宿主 LiveContainer 会记 ips,但那只覆盖宿主自身;本文件才是
// 我们自己的二进制的足迹。
static void iosProbe(const char *stage)
{
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (dir.isEmpty())
        return;
    QDir().mkpath(dir);
    QFile f(dir + "/startup.log");
    if (f.open(QIODevice::Append | QIODevice::WriteOnly)) {
        QTextStream ts(&f);
        ts << QDateTime::currentDateTime().toString("MM-dd HH:mm:ss.zzz") << "  " << stage << "\n";
    }
}
#endif

int main(int argc, char *argv[])
{
#ifdef QSAN_IOS
    iosProbe("main-enter");
#endif
#ifdef ANDROID
	AndroidAssets::copyAssetsToWritableLocation();
	QDir::setCurrent(AndroidAssets::getWritableDataPath());
#endif
#ifdef QSAN_IOS
	// 用户可访问的可写扩展目录:部署后直接把武将 lua 放进该目录即生效(.app 只读)
	QDir iosext(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/extensions");
	if (!iosext.exists()) iosext.mkpath(".");
	// 探针:记录 AppDataLocation 实际解析路径 + base-resources.zip 是否存在,
	// 确认「资源分离」这条新链路在真机/LiveContainer 下落地位置到底对不对。
	{
	    QString appdata = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
	    iosProbe(QString("qstandardpaths-appdata=" + appdata).toUtf8().constData());
	    iosProbe(QString("base-zip-exists=" + QString::number(QFile::exists(appdata + "/base-resources.zip") ? 1 : 0)).toUtf8().constData());
	}
	iosProbe("before-crashhandler-install");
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
#ifdef QSAN_IOS
    iosProbe("qapplication-created");
#endif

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
#ifdef QSAN_IOS
    iosProbe("engine-constructed");
#endif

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
    QFile file(VFS::resolveOrSelf("qss/sanguosha.qss"));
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

    // 全平台:单例对话框重复打开时提到最前。
    qApp->installEventFilter(new DialogRaiseFilter(qApp));

#if defined(ANDROID) || defined(QSAN_IOS)
    // 移动端:给无 OK/Cancel 的对话框注入关闭按钮 + 拖动 + 长按详情。
    qApp->installEventFilter(new MobileUiFilter(qApp));
#endif

    MainWindow *main_window = new MainWindow;
    Sanguosha->setParent(main_window);
    main_window->show();
#ifdef QSAN_IOS
    iosProbe("mainwindow-shown");
#endif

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