#include "mainwindow.h"
#include "startscene.h"
#include "roomscene.h"
#include "server.h"
#include "serverdialogs.h"
//#include "client.h"
#include "generaloverview.h"
#include "cardoverview.h"
#include "ui_mainwindow.h"
#include "scenario-overview.h"
#include "window.h"
#include "pixmapanimation.h"
#include "record-analysis.h"
#include "banipdialog.h"
#include "recorder.h"
#include "lua.hpp"
//#include "clientplayer.h"
#include "engine.h"
#include "connectiondialog.h"
#include "configdialog.h"
#include "serverinfostruct.h"
#include "settings.h"
#include "button.h"
#include "crashhandler.h"
#include "fpscounter.h"
#include "fpsoverlay.h"

#include <QScreen>
#include <QElapsedTimer>
#include <QTimer>
#include <QProcess>
#include <QQuickWidget>
#include <functional>

class FitView : public QGraphicsView
{
public:
	FitView(QGraphicsScene *scene) : QGraphicsView(scene)
	{
		setSceneRect(Config.Rect);
		// SmoothPixmapTransform 不可少:本视图会用 fitInView 等比缩放整个场景
		// (高分屏适配),少了它位图按最近邻采样放大,会糊成马赛克方块。
		setRenderHints(QPainter::TextAntialiasing | QPainter::Antialiasing
			| QPainter::SmoothPixmapTransform);
		// QGraphicsView(QAbstractScrollArea)默认带一圈 StyledPanel 凹陷边框,
		// 会在游戏画面四周留下一道 1~2px 没铺满的细缝,且占掉视口空间使
		// fitInView 无法严丝合缝铺满窗口。去掉边框、关掉滚动条,视口即等于
		// 整个窗口。
		setFrameShape(QFrame::NoFrame);
		setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
		setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

		// resize 重排节流:拖动过程每个像素都跑 RoomScene::adjustItems() 会卡 ——
		// 它要把 dashboard / photos / log / chat 等几十个 item 全部重新布局。
		// 拖动中只让 fitInView 把整画面等比缩放(便宜、视觉跟手),真正的
		// adjustItems 推迟到 timer 停下来再跑一次。timeout 越短越跟手、CPU 越忙。
		m_resizeThrottle.setSingleShot(true);
		m_resizeThrottle.setInterval(60);
		QObject::connect(&m_resizeThrottle, &QTimer::timeout, this, [this] {
			doFullResize(viewport()->size());
		});
	}

	// FPS 计数 hook:主视图每次重绘调一次 tick;开关关闭时仍 tick 但
	// FpsCounter 内部成本只是入队一个 qint64,与不开几乎无差。要彻底为零
	// 开销可在此判 Config.EnableFPSDisplay,这里不做 —— 让计数始终活,
	// 切换到「开」时立刻有数,不必等积累。
	// 同时夹一个 QElapsedTimer 量 view 单次完整 paint 耗时,累加到
	// FpsCounters::nsViewPaintTotal —— FpsOverlay 据此显示「paint 占帧比」。
	virtual void paintEvent(QPaintEvent *event) override
	{
		QElapsedTimer pt; pt.start();
		QGraphicsView::paintEvent(event);
		FpsCounters::nsViewPaintTotal.fetch_add(pt.nsecsElapsed(),
			std::memory_order_relaxed);
		FpsCounter::instance()->tick();
	}

	virtual void resizeEvent(QResizeEvent *event)
	{
		QGraphicsView::resizeEvent(event);
		if (!scene()) return;
		if (scene()->inherits("RoomScene")) {
			// 拖动中只跑 fitInView(整画面按当前 sceneRect 等比缩放,O(1)、便宜)。
			// 真正会触底重排几十个 item 的 adjustItems / setSceneRect 推迟到 timer,
			// 拖动一停下来才跑一次。
			fitInView(scene()->sceneRect(), Qt::KeepAspectRatio);
			m_resizeThrottle.start();
		} else {
			// StartScene 之类轻量场景:doFullResize 只是 setSceneRect,便宜,直接跑。
			// 节流的话启动时会先把 ctor 时设的小 sceneRect 用 fitInView 放大到撑满
			// 窗口 → 主菜单"超大号瞬间闪一下"再缩回正常。
			doFullResize(viewport()->size());
		}
	}

	// 真正的重排:节流 timer 触发,或外部直接调一次(例如开新场景)。
	void doFullResize(const QSize &size)
	{
		if (!scene()) return;
		MainWindow *main_window = qobject_cast<MainWindow *>(parentWidget());
		if (scene()->inherits("RoomScene")) {
			RoomScene *room_scene = qobject_cast<RoomScene *>(scene());
			QRectF newSceneRect(0, 0, size.width(), size.height());
			room_scene->setSceneRect(newSceneRect);
			room_scene->adjustItems();
			setSceneRect(room_scene->sceneRect());
			if (newSceneRect != room_scene->sceneRect())
				fitInView(room_scene->sceneRect(), Qt::KeepAspectRatio);
			else
				resetTransform();
			if (main_window) main_window->setBackgroundBrush(false);
			return;
		} else if (scene()->inherits("StartScene")) {
			StartScene *start_scene = qobject_cast<StartScene *>(scene());
			QRectF newSceneRect(-size.width() / 2.0, -size.height() / 2.0,
				size.width(), size.height());
			start_scene->setSceneRect(newSceneRect);
			setSceneRect(start_scene->sceneRect());
			if (newSceneRect != start_scene->sceneRect())
				fitInView(start_scene->sceneRect(), Qt::KeepAspectRatio);
			else
				// 开始场景的场景矩形恒等于窗口大小,本应 1:1 显示。少了这个
				// 分支,从对局返回主菜单时会残留对局场景 fitInView 留下的放大
				// 变换,导致主菜单被放大、内容显示不全。
				resetTransform();
		}
		if (main_window)
			main_window->setBackgroundBrush(true);
	}

private:
	QTimer m_resizeThrottle;
};

#if defined(ANDROID) || defined(QSAN_IOS)
void HamburgerButton::paintEvent(QPaintEvent *)
{
	QPainter painter(this);
	painter.setRenderHint(QPainter::Antialiasing);
	// 画三条横线。颜色用深灰而非 windowText():Android 亮色主题下
	// windowText 是白色,画在浅色背景上看不见(之前用 ☰ 字符也是同样
	// 问题,显示成几乎不可见的占位符)。
	QColor color(0x33, 0x33, 0x33);
	if (!isEnabled())
		color.setAlpha(128);
	painter.setPen(Qt::NoPen);
	painter.setBrush(color);
	const int w = width();
	const int h = height();
	const int bar_w = w * 0.55;
	const int bar_h = 3;
	const int spacing = 7;
	const int total = bar_h * 3 + spacing * 2;
	int x = (w - bar_w) / 2;
	int y = (h - total) / 2;
	for (int i = 0; i < 3; ++i) {
		painter.drawRoundedRect(x, y, bar_w, bar_h, 1, 1);
		y += bar_h + spacing;
	}
}
#endif

MainWindow::MainWindow(QWidget *parent)
	: QMainWindow(parent), ui(new Ui::MainWindow), server(nullptr)
{
	ui->setupUi(this);

	setWindowTitle(tr("Sanguosha")+" 谷雨 "+Sanguosha->getVersionNumber());

	scene = nullptr;
	bg_item = nullptr;

	connection_dialog = new ConnectionDialog(this);
	connect(ui->actionStart_Game, SIGNAL(triggered()), connection_dialog, SLOT(exec()));
	connect(connection_dialog, SIGNAL(accepted()), this, SLOT(startConnection()));

	config_dialog = new ConfigDialog(this);
	connect(ui->actionConfigure, SIGNAL(triggered()), config_dialog, SLOT(show()));
	connect(config_dialog, SIGNAL(bg_changed()), this, SLOT(changeBackground()));
	connect(config_dialog, &ConfigDialog::fps_display_toggled,
		this, &MainWindow::toggleFpsOverlay);

	connect(ui->actionAbout_Qt, SIGNAL(triggered()), qApp, SLOT(aboutQt()));
	connect(ui->actionAcknowledgement_2, SIGNAL(triggered()), this, SLOT(on_actionAcknowledgement_triggered()));

	StartScene *start_scene = new StartScene;

	start_scene->addButton(ui->actionStart_Game);
	start_scene->addButton(ui->actionStart_Server);
	start_scene->addButton(ui->actionReplay);
	start_scene->addButton(ui->actionConfigure);
	start_scene->addButton(ui->actionGeneral_Overview);
	start_scene->addButton(ui->actionCard_Overview);
	start_scene->addButton(ui->actionScenario_Overview);
	start_scene->addButton(ui->actionAbout);

	view = new FitView(scene);

	setCentralWidget(view);
	restoreFromConfig();

	// FPS 浮窗:挂在 view 上,启动时按 Config 决定是否显示
	fps_overlay = new FpsOverlay(view);
	if (Config.EnableFPSDisplay)
		fps_overlay->setActive(true);

	//BackLoader::preload();
	gotoScene(start_scene);

	addAction(ui->actionShow_Hide_Menu);
	addAction(ui->actionFullscreen);

	// Qt6 下首次给某 QWidget 挂 QQuickWidget 子时,父被升级为「容纳非顶层
	// native 子窗口」的容器形态,HWND 重建 —— 整屏闪一下像最小化又还原。
	// 各挂一个 1x1 常驻 QQuickWidget 保住容器形态。细节见
	// docs/specs/2026-05-27-qt6-flash-and-qml-fixes.md。
	auto makeAnchor = [](QWidget *parent, const QString &name) {
		QQuickWidget *anchor = new QQuickWidget(parent);
		anchor->setObjectName(name);
		anchor->resize(1, 1);
		anchor->lower();
		anchor->show();
	};
	makeAnchor(view, "qquickwidget-anchor-view");        // 防觉醒/特效闪
	makeAnchor(this, "qquickwidget-anchor-mainwindow");  // 防进对局闪

	connect(ui->actionRestart_Game, SIGNAL(triggered()), this, SLOT(startConnection()));
	connect(ui->actionReturn_to_Main_Menu, SIGNAL(triggered()), this, SLOT(gotoStartScene()));

#if defined(ANDROID) || defined(QSAN_IOS)
	// 移动端:左上角一个小按钮,负责菜单入口。
	// - Android:菜单栏显示不出(QMenuBar 在触屏上占空间且难用),按钮替代
	//   整个菜单栏,点开弹出全部菜单。
	// - iOS:菜单栏正常显示,按钮默认隐藏;仅当用户通过「视图→显示/隐藏菜单」
	//   把菜单栏藏掉后,按钮出现,点它把菜单栏叫回来(否则菜单栏没了就再也
	//   找不到入口)。放在左上角而非右上角:对局里右上角是身份显示区。
	mobile_menu_button = new HamburgerButton(this);
	mobile_menu_button->setFixedSize(36, 36);
	mobile_menu_button->setGeometry(8, 8, 36, 36);
	mobile_menu_button->raise();
	mobile_menu_button->setStyleSheet(
	    "QPushButton { background: transparent; border: none; }");
	mobile_menu_button->setVisible(false);
	// 移动端无系统托盘(QSystemTrayIcon 在 iOS/Android 上无效),「最小化到
	// 系统托盘」会隐藏主窗口且找不回来,直接从视图菜单移除。
	ui->menuView->removeAction(ui->actionMinimize_to_system_tray);
#ifdef ANDROID
	// Android:按钮替代菜单栏,点开弹出完整菜单。
	menuBar()->setVisible(false);
	QMenu *menu = new QMenu(mobile_menu_button);
	menu->addMenu(ui->menuGame);
	menu->addMenu(ui->menuView);
	menu->addMenu(ui->menuOptions);
	menu->addMenu(ui->menuCheat);
	menu->addMenu(ui->menuHelp);
	mobile_menu_button->setMenu(menu);
	// Android 上 QMenu 的禁用项文字与可用项同为白色,触屏无从区分。
	// 递归给本菜单树的所有 QMenu 追加 disabled 变灰规则(widget 级 QSS
	// 追加到全局样式,不影响主题里 QMenu 的背景/选中高亮)。
	std::function<void(QMenu *)> styleMenuItems = [&styleMenuItems](QMenu *m) {
		m->setStyleSheet(
			"QMenu::item:disabled { color: #777777; }"
			"QMenu::item:selected:disabled { color: #777777; }");
		foreach (QAction *a, m->actions())
			if (a->menu()) styleMenuItems(a->menu());
	};
	styleMenuItems(menu);
#endif
#ifdef QSAN_IOS
	// iOS:点按钮把被隐藏的菜单栏叫回来,然后隐藏自身。
	connect(mobile_menu_button, &QPushButton::clicked, this, [this]() {
		menuBar()->setVisible(true);
		mobile_menu_button->setVisible(false);
	});
#endif
#endif

	systray = nullptr;
}

void MainWindow::restoreFromConfig()
{
	resize(Config.value("WindowSize", QSize(1366, 706)).toSize());
	move(Config.value("WindowPosition", QPoint(-8, -8)).toPoint());
	Qt::WindowStates window_state = (Qt::WindowStates)Config.value("WindowState").toInt();
	if (window_state != Qt::WindowMinimized)
		setWindowState(window_state);

	QFont font;
	if (Config.UIFont != font)
		QApplication::setFont(Config.UIFont, "QTextEdit");

	ui->actionEnable_Hotkey->setChecked(Config.EnableHotKey);
	ui->actionNever_nullify_my_trick->setChecked(Config.NeverNullifyMyTrick);
	ui->actionNever_nullify_my_trick->setEnabled(false);
}

void MainWindow::closeEvent(QCloseEvent *)
{
	// 主窗口关闭(点 X 或退出菜单)即进入正常关闭流程:此后退出清理阶段
	// (Engine 析构 → Lua 关闭 → __gc 终结器经 SWIG 析构 C++ 对象)抛出的
	// 崩溃不再上报。这些清理在 qApp->exec() 内被处理,早于 main() 里的
	// beginShutdown(),故须在此最早的退出时点登记。
	CrashHandler::beginShutdown();

	Config.setValue("WindowSize", size());
	Config.setValue("WindowPosition", pos());
	Config.setValue("WindowState", (int)windowState());
}

// 把当前窗口几何与所在屏幕登记给 crash handler,崩溃摘要里用得到。
static void reportWindowState(QWidget *w)
{
	QRect g = w->geometry();
	QScreen *scr = QGuiApplication::screenAt(g.center());
	QString name = scr ? scr->name() : QString();
	CrashHandler::setWindowState(g.x(), g.y(), g.width(), g.height(),
		(const wchar_t *)name.utf16());
}

void MainWindow::resizeEvent(QResizeEvent *event)
{
	QMainWindow::resizeEvent(event);
	reportWindowState(this);
#ifdef ANDROID
	if (android_menu_button)
		android_menu_button->setGeometry(8, 8, 36, 36);
#endif
	if (fps_overlay) fps_overlay->reposition();
}

void MainWindow::toggleFpsOverlay(bool on)
{
	if (fps_overlay) fps_overlay->setActive(on);
}

void MainWindow::moveEvent(QMoveEvent *event)
{
	QMainWindow::moveEvent(event);
	reportWindowState(this);
}

MainWindow::~MainWindow()
{
	delete ui;
	view->deleteLater();
	if (scene) scene->deleteLater();
	QSanSkinFactory::destroyInstance();
}

void MainWindow::gotoScene(QGraphicsScene *scene)
{
	if (this->scene)
		this->scene->deleteLater();
	this->scene = scene;
	bg_item = nullptr; // 旧 item 随旧 scene 一起被销毁
	view->setScene(scene);
	// 场景切换需要立刻完成完整布局,绕开 resize 节流。
	view->doFullResize(view->viewport()->size());
	changeBackground();
}

void MainWindow::refitScene()
{
	if (!view) return;
	view->doFullResize(view->viewport()->size());
}

void MainWindow::on_actionExit_triggered()
{
	QMessageBox::StandardButton result;
	result = QMessageBox::question(this,
		tr("Sanguosha"),
		tr("Are you sure to exit?"),
		QMessageBox::Ok | QMessageBox::Cancel);
	if (result == QMessageBox::Ok) {
		delete systray;
		systray = nullptr;
		close();
	}
}

void MainWindow::on_actionStart_Server_triggered()
{
	static ServerDialog *dialog = new ServerDialog(this);
	int accept_type = dialog->config();
	if (accept_type == 0)
		return;

	server = new Server(this);
	if (!server->listen()) {
		QMessageBox::warning(this, tr("Warning"), tr("Can not start server!"));
		return;
	}

	server->checkUpnpAndListServer();

	if (accept_type == 1) {
		server->daemonize();

		ui->actionStart_Game->disconnect();
		connect(ui->actionStart_Game, SIGNAL(triggered()), this, SLOT(startGameInAnotherInstance()));

		StartScene *start_scene = qobject_cast<StartScene *>(scene);
		if (start_scene) {
			start_scene->switchToServer(server);
			if (Config.value("EnableMinimizeDialog").toBool())
				on_actionMinimize_to_system_tray_triggered();
		}
	} else {
		Config.HostAddress = "127.0.0.1";
		startConnection();
	}
}

void MainWindow::checkVersion(const QString &server_version, const QString &server_mod, int card_num)
{
	if (Sanguosha->getMODName() != server_mod) {
		QMessageBox::warning(this, tr("Warning"), tr("Client MOD name is not same as the server!"));
		return;
	}

	if (Sanguosha->getCardCount() != card_num) {
		QMessageBox::warning(this, tr("Warning"), tr("Your card count or enabled package count differs from the server's; cannot join the game!"));
		return;
	}

	Client *client = qobject_cast<Client *>(sender());
	QString client_version = Sanguosha->getVersionNumber();

	if (server_version == client_version) {
		client->signup();
		connect(client, SIGNAL(server_connected()), SLOT(enterRoom()));
		return;
	}

	client->disconnectFromHost();

	QString text = tr("Server version is %1, client version is %2 <br/>").arg(server_version).arg(client_version);
	if (server_version > client_version)
		text.append(tr("Your client version is older than the server's, please update it <br/>"));
	else
		text.append(tr("The server version is older than your client version, please ask the server to update<br/>"));

	static QString link = "https://gitee.com/L-T-Y/QSanguosha-v2";

	text.append(tr("Download link : <a href='%1'>%1</a> <br/>").arg(link));
	QMessageBox::warning(this, tr("Warning"), text);
}

void MainWindow::startConnection()
{
	Client *client = new Client(this);

	connect(client, SIGNAL(version_checked(QString, QString, int)), SLOT(checkVersion(QString, QString, int)));
	connect(client, SIGNAL(error_message(QString)), SLOT(networkError(QString)));
}

void MainWindow::on_actionReplay_triggered()
{
	QString location = QStandardPaths::writableLocation(QStandardPaths::HomeLocation);
	QString last_dir = Config.value("LastReplayDir").toString();
	if (!last_dir.isEmpty())
		location = last_dir;

	QString filename = QFileDialog::getOpenFileName(this,
		tr("Select a reply file"),
		location,
		tr("Pure text replay file (*.txt);; Image replay file (*.png)"));

	if (filename.isEmpty())
		return;

	QFileInfo file_info(filename);
	last_dir = file_info.absoluteDir().path();
	Config.setValue("LastReplayDir", last_dir);

	Client *client = new Client(this, filename);
	connect(client, SIGNAL(server_connected()), SLOT(enterRoom()));
	client->signup();
}

void MainWindow::networkError(const QString &error_msg)
{
	if (isVisible())
		QMessageBox::warning(this, tr("Network error"), error_msg);
}

void BackLoader::preload()
{
	foreach (QString emotion, G_ROOM_SKIN.getAnimationFileNames()) {
		for (int i = 0; i < PixmapAnimation::GetFrameCount(emotion); i++)
			G_ROOM_SKIN.getPixmapFromFileName(QString("image/system/emotion/%1/%2.png").arg(emotion).arg(i), true);
	}
}

void MainWindow::enterRoom()
{
	// add current ip to history
	if (!Config.HistoryIPs.contains(Config.HostAddress)) {
		Config.HistoryIPs << Config.HostAddress;
		Config.HistoryIPs.sort();
		Config.setValue("HistoryIPs", Config.HistoryIPs);
	}

	ui->actionStart_Game->setEnabled(false);
	ui->actionStart_Server->setEnabled(false);
	ui->actionReplay->setEnabled(false);
	ui->actionRestart_Game->setEnabled(false);
	ui->actionReturn_to_Main_Menu->setEnabled(false);

	RoomScene *room_scene = new RoomScene(this);
	ui->actionView_Discarded->setEnabled(true);
	ui->actionView_distance->setEnabled(true);
	ui->actionView_Maxcards->setEnabled(true);
	ui->actionServerInformation->setEnabled(true);
	ui->actionSurrender->setEnabled(true);
	ui->actionNever_nullify_my_trick->setEnabled(true);
	ui->actionSaveRecord->setEnabled(true);
	ui->actionPause_Resume->setEnabled(true);
	ui->actionHide_Show_chat_box->setEnabled(true);

	connect(ClientInstance, SIGNAL(surrender_enabled(bool)), ui->actionSurrender, SLOT(setEnabled(bool)));

	connect(ui->actionView_Discarded, SIGNAL(triggered()), room_scene, SLOT(toggleDiscards()));
	connect(ui->actionView_distance, SIGNAL(triggered()), room_scene, SLOT(viewDistance()));
	connect(ui->actionView_Maxcards, SIGNAL(triggered()), room_scene, SLOT(viewMaxCards()));
	connect(ui->actionServerInformation, SIGNAL(triggered()), room_scene, SLOT(showServerInformation()));
	connect(ui->actionSurrender, SIGNAL(triggered()), room_scene, SLOT(surrender()));
	connect(ui->actionSaveRecord, SIGNAL(triggered()), room_scene, SLOT(saveReplayRecord()));
	connect(ui->actionPause_Resume, SIGNAL(triggered()), room_scene, SLOT(pause()));
	connect(ui->actionHide_Show_chat_box, SIGNAL(triggered()), room_scene, SLOT(setChatBoxVisibleSlot()));

	if (ServerInfo.EnableCheat) {
		ui->menuCheat->setEnabled(true);

		connect(ui->actionDeath_note, SIGNAL(triggered()), room_scene, SLOT(makeKilling()));
		connect(ui->actionDamage_maker, SIGNAL(triggered()), room_scene, SLOT(makeDamage()));
		connect(ui->actionRevive_wand, SIGNAL(triggered()), room_scene, SLOT(makeReviving()));
		connect(ui->actionExecute_script_at_server_side, SIGNAL(triggered()), room_scene, SLOT(doScript()));
		connect(ui->actionState_editor, SIGNAL(triggered()), room_scene, SLOT(changeState()));
		connect(ui->actionDebug_LuaAI, SIGNAL(toggled(bool)), room_scene, SLOT(toggleDebugLuaAI(bool)));
		connect(ui->actionAI_Breakpoint, SIGNAL(toggled(bool)), room_scene, SLOT(toggleAIBreak(bool)));
		room_scene->setAIBreakAction(ui->actionAI_Breakpoint);
		room_scene->setAIDebugAction(ui->actionDebug_LuaAI);   // 开局继承上一局透视/数值勾选
	} else {
		ui->menuCheat->setEnabled(false);
		ui->actionDeath_note->disconnect();
		ui->actionDamage_maker->disconnect();
		ui->actionRevive_wand->disconnect();
		ui->actionSend_lowlevel_command->disconnect();
		ui->actionExecute_script_at_server_side->disconnect();
		ui->actionState_editor->disconnect();
		ui->actionDebug_LuaAI->disconnect();
		ui->actionAI_Breakpoint->disconnect();
	}

	connect(room_scene, SIGNAL(restart()), this, SLOT(startConnection()));
	connect(room_scene, SIGNAL(return_to_start()), this, SLOT(gotoStartScene()));
	connect(room_scene, SIGNAL(game_over_dialog_rejected()), this, SLOT(enableDialogButtons()));

	gotoScene(room_scene);
}

void MainWindow::gotoStartScene()
{
	CrashHandler::setGamePhase(CrashHandler::PhaseLobby);
	ServerInfo.DuringGame = false;
	delete systray;
	systray = nullptr;

	if (server) {
		server->deleteLater();
		server = nullptr;
	}
	if (Self) {
		Self->deleteLater();
		Self = nullptr;
	}

	StartScene *start_scene = new StartScene;

	ui->actionStart_Game->setEnabled(true);
	ui->actionStart_Server->setEnabled(true);
	ui->actionReplay->setEnabled(true);
	ui->actionRestart_Game->setEnabled(false);
	ui->actionReturn_to_Main_Menu->setEnabled(false);
	
	start_scene->addButton(ui->actionStart_Game);
	start_scene->addButton(ui->actionStart_Server);
	start_scene->addButton(ui->actionReplay);
	start_scene->addButton(ui->actionConfigure);
	start_scene->addButton(ui->actionGeneral_Overview);
	start_scene->addButton(ui->actionCard_Overview);
	start_scene->addButton(ui->actionScenario_Overview);
	start_scene->addButton(ui->actionAbout);

	setCentralWidget(view);

	ui->menuCheat->setEnabled(false);
	ui->actionDeath_note->disconnect();
	ui->actionDamage_maker->disconnect();
	ui->actionRevive_wand->disconnect();
	ui->actionSend_lowlevel_command->disconnect();
	ui->actionExecute_script_at_server_side->disconnect();
	ui->actionState_editor->disconnect();
	gotoScene(start_scene);

	addAction(ui->actionShow_Hide_Menu);
	addAction(ui->actionFullscreen);

	ui->actionView_Discarded->setEnabled(false);
	ui->actionView_distance->setEnabled(false);
	ui->actionView_Maxcards->setEnabled(false);
	ui->actionServerInformation->setEnabled(false);
	ui->actionSurrender->setEnabled(false);
	ui->actionNever_nullify_my_trick->setEnabled(false);
	ui->actionSaveRecord->setEnabled(false);
	ui->actionPause_Resume->setEnabled(false);
	ui->actionHide_Show_chat_box->setEnabled(false);

	if (ClientInstance) {
		ClientInstance->disconnectFromHost();
		delete ClientInstance;
		ClientInstance = nullptr;
	}
	if (Config.FrontBGMVolume>0&&QFile::exists("audio/system/BGM/front-bgm.ogg")){
#ifdef AUDIO_SUPPORT
		Audio::playBGM("audio/system/BGM/front-bgm.ogg");
		Audio::setBGMVolume(Config.FrontBGMVolume);
#endif
	}
}

void MainWindow::enableDialogButtons()
{
	ui->actionRestart_Game->setEnabled(true);
	ui->actionReturn_to_Main_Menu->setEnabled(true);
}

void MainWindow::startGameInAnotherInstance()
{
#if !defined(QSAN_IOS)
	// QProcess 在 iOS/tvOS/watchOS 上不支持(Qt 编译时 QT_CONFIG(process)=0,
	// qprocess.h 里类不声明,链接也无符号);iOS 上也不存在多开进程的场景。
	QProcess::startDetached(QApplication::applicationFilePath(), QStringList());
#endif
}

void MainWindow::on_actionGeneral_Overview_triggered()
{
	GeneralOverview *overview = GeneralOverview::getInstance(this);
	overview->fillGenerals(Sanguosha->getAllGenerals());
	overview->show();
}

void MainWindow::on_actionCard_Overview_triggered()
{
	CardOverview *overview = CardOverview::getInstance(this);
	overview->loadFromAll();
	overview->show();
}

void MainWindow::on_actionEnable_Hotkey_toggled(bool checked)
{
	if (Config.EnableHotKey != checked) {
		Config.EnableHotKey = checked;
		Config.setValue("EnableHotKey", checked);
	}
}

void MainWindow::on_actionNever_nullify_my_trick_toggled(bool checked)
{
	if (Config.NeverNullifyMyTrick != checked) {
		Config.NeverNullifyMyTrick = checked;
		Config.setValue("NeverNullifyMyTrick", checked);
	}
}

void MainWindow::on_actionReport_Hang_triggered()
{
	// 不弹「你确定要上报吗」—— 玩家既然主动点了就上报,后续 crashreporter
	// 弹窗本身就是确认环节(显示生成路径、复制按钮、关闭按钮)。
	CrashHandler::reportHang();
}

void MainWindow::on_actionAbout_triggered()
{
	// Cao Cao's pixmap
	QString content = "<center><img src='image/system/shencc.png'></center>";

	// Cao Cao' poem
	QString poem = tr("Disciples dressed in blue, my heart worries for you. You are the cause, of this song without pause <br/>"
		"\"A Short Song\" by Cao Cao");
	content.append(QString("<p align='right'><i>%1</i></p>").arg(poem));

	// Cao Cao's signature
	content.append(QString("<p align='right'><i>%1</i></p>").arg(tr("\"A Short Song\" by Cao Cao")));
	content.append(tr("QSanguosha to gamerule")+"<br/>");

	content.append(tr("This is the open source clone of the popular <b>Sanguosha</b> game,"
		"totally written in C++ Qt GUI framework <br/>"
		"My Email: <a href='mailto:%1' style = \"color:#0072c1; \">%1</a> <br/>"
		"My QQ: 365840793 <br/>"
		"My Weibo: http://weibo.com/moligaloo <br/>").arg("moligaloo@gmail.com"));

	QString config = "debug";

#ifdef QT_NO_DEBUG
	config = "release";
#endif

	content.append(tr("Current version: %1 %2 (%3)<br/>")
		.arg(Sanguosha->getVersion()).arg(config).arg(Sanguosha->getVersionName()));

	const char *date = __DATE__;
	const char *time = __TIME__;
	content.append(tr("Compilation time: %1 %2 <br/>").arg(date).arg(time));

	content.append(tr("Forum: <a href='%1' style = \"color:#0072c1; \">%1</a> <br/>").arg("http://mogara.org"));

	content.append(tr("Source code: <a href='%1' style = \"color:#0072c1; \">%1</a> <br/>").arg("https://gitee.com/L-T-Y/QSanguosha-v2"));

	Window *window = new Window(tr("About QSanguosha"), QSize(420, 470));
	window->setZValue(32766);
	scene->addItem(window);

	window->addContent(content);
	window->addCloseButton(tr("OK"));
	window->shift(scene->inherits("RoomScene") ? scene->width() : 0, scene->inherits("RoomScene") ? scene->height() : 0);

	window->appear();
}

void MainWindow::setBackgroundBrush(bool centerAsOrigin)
{
	Q_UNUSED(centerAsOrigin);
	if (!scene) return;

	QString bgFile = Config.BackgroundImage;
#ifndef ANDROID
	// PC / Linux / Mac:同目录存在 <名>@2x.<扩展> 高清背景时优先加载它。
	// Android 屏幕小、显存吃紧,不走高清,沿用原图。
	const int dot = bgFile.lastIndexOf('.');
	if (dot > 0) {
		const QString hd = bgFile.left(dot) + "@2x" + bgFile.mid(dot);
		if (QFile::exists(hd))
			bgFile = hd;
	}
#endif
	QPixmap pixmap(bgFile);
	if (pixmap.isNull()) return;
	// Qt6 的 QImageReader 会从 JPG/PNG 的 DPI 元数据推断 devicePixelRatio,
	// 后续 .scaled() 会保留这个 DPR,使位图「逻辑尺寸 = 像素尺寸 / DPR」 ——
	// 画上去只能覆盖目标的左上一小块,其余露底色。强制把源图 DPR 置 1。
	pixmap.setDevicePixelRatio(1.0);

	// 等比放大到至少覆盖 sceneRect,再居中裁剪到 sceneRect 大小,
	// 作为最底层的 QGraphicsPixmapItem 注入场景。
	// (Qt5 旧实现走 QGraphicsScene::setBackgroundBrush + 带 transform 的
	// QBrush,Qt6 下不再可靠:brush.translate 即使指到 sceneRect 左上,
	// scene 仍只在视口一小块上铺贴图,其余露黑。)
	const QRectF sr = scene->sceneRect();
	const qreal dpr = devicePixelRatioF();
	const QSize sceneSize(int(sr.width()), int(sr.height()));
	if (sceneSize.isEmpty()) return;
	const QSize bitmapSize = sceneSize * dpr;
	QPixmap scaled = pixmap.scaled(bitmapSize, Qt::KeepAspectRatioByExpanding,
		Qt::SmoothTransformation);
	QPixmap cropped(bitmapSize);
	cropped.fill(Qt::black);
	{
		QPainter p(&cropped);
		p.drawPixmap((bitmapSize.width()  - scaled.width())  / 2,
		             (bitmapSize.height() - scaled.height()) / 2, scaled);
	}
	cropped.setDevicePixelRatio(dpr);

	if (!bg_item || bg_item->scene() != scene) {
		bg_item = new QGraphicsPixmapItem;
		bg_item->setZValue(-1e9);
		bg_item->setTransformationMode(Qt::SmoothTransformation);
		scene->addItem(bg_item);
	}
	bg_item->setOffset(sr.topLeft());
	bg_item->setPixmap(cropped);
}

void MainWindow::changeBackground()
{
	setBackgroundBrush(scene && !scene->inherits("RoomScene"));

	if (scene && scene->inherits("StartScene")) {
		StartScene *start_scene = qobject_cast<StartScene *>(scene);
		start_scene->setServerLogBackground();
	}
}

void MainWindow::on_actionFullscreen_triggered()
{
	if (isFullScreen())
		showNormal();
	else
		showFullScreen();
}

void MainWindow::on_actionShow_Hide_Menu_triggered()
{
	QMenuBar *menu_bar = menuBar();
	menu_bar->setVisible(!menu_bar->isVisible());
#if defined(ANDROID) || defined(QSAN_IOS)
	// 移动端:菜单栏被藏掉时,显示左上角按钮(点它把菜单栏叫回来);
	// 菜单栏可见时按钮隐藏。Android 上按钮始终可见(替代菜单栏),保持现状。
#ifdef QSAN_IOS
	if (mobile_menu_button)
		mobile_menu_button->setVisible(!menu_bar->isVisible());
#endif
#endif
}

void MainWindow::on_actionMinimize_to_system_tray_triggered()
{
	if (systray == nullptr) {
		static QIcon icon("image/system/magatamas/5.png");
		systray = new QSystemTrayIcon(icon, this);

		QAction *appear = new QAction(tr("Show main window"), this);
		connect(appear, SIGNAL(triggered()), this, SLOT(show()));

		QMenu *menu = new QMenu;
		menu->addAction(appear);
		menu->addMenu(ui->menuGame);
		menu->addMenu(ui->menuView);
		menu->addMenu(ui->menuOptions);
		menu->addMenu(ui->menuHelp);

		systray->setContextMenu(menu);

		systray->show();
		systray->showMessage(windowTitle(), tr("Game is minimized"));

		hide();
	}
}

void MainWindow::on_actionRole_assign_table_triggered()
{
	QString content;

	QStringList headers;
	headers << tr("Count") << tr("Lord") << tr("Loyalist") << tr("Rebel") << tr("Renegade");
	foreach(QString header, headers)
		content += QString("<th>%1</th>").arg(header);

	content = QString("<tr>%1</tr>").arg(content);

	QStringList rows;
	rows << "2 1 0 1 0" << "3 1 0 1 1" << "4 1 0 2 1"
		<< "5 1 1 2 1" << "6 1 1 3 1" << "6d 1 1 2 2"
		<< "7 1 2 3 1" << "8 1 2 4 1" << "8d 1 2 3 2"
		<< "8z 1 3 4 0" << "9 1 3 4 1" << "10 1 3 4 2"
		<< "10z 1 4 5 0" << "10o 1 3 5 1";

	foreach (QString row, rows) {
		QStringList cells = row.split(" ");
		QString header = cells.takeFirst();
		if (header.endsWith("d")) {
			header.chop(1);
			header += tr(" (double renegade)");
		}
		if (header.endsWith("z")) {
			header.chop(1);
			header += tr(" (no renegade)");
		}
		if (header.endsWith("o")) {
			header.chop(1);
			header += tr(" (single renegade)");
		}

		QString row_content;
		row_content = QString("<td>%1</td>").arg(header);
		foreach(QString cell, cells)
			row_content += QString("<td>%1</td>").arg(cell);

		content += QString("<tr>%1</tr>").arg(row_content);
	}

	content = QString("<table border='1'>%1</table").arg(content);

	Window *window = new Window(tr("Role assign table"), QSize(240, 450));
	scene->addItem(window);

	window->addContent(content);
	window->addCloseButton(tr("OK"));
	window->shift(scene->inherits("RoomScene") ? scene->width() : 0, scene->inherits("RoomScene") ? scene->height() : 0);
	window->setZValue(32766);

	window->appear();
}

void MainWindow::on_actionScenario_Overview_triggered()
{
	static ScenarioOverview *dialog = new ScenarioOverview(this);
	dialog->show();
}

BroadcastBox::BroadcastBox(Server *server, QWidget *parent)
	: QDialog(parent), server(server)
{
	setWindowTitle(tr("Broadcast"));

	QVBoxLayout *layout = new QVBoxLayout;
	layout->addWidget(new QLabel(tr("Please input the message to broadcast")));

	text_edit = new QTextEdit;
	layout->addWidget(text_edit);

	QHBoxLayout *hlayout = new QHBoxLayout;
	hlayout->addStretch();
	QPushButton *ok_button = new QPushButton(tr("OK"));
	hlayout->addWidget(ok_button);

	layout->addLayout(hlayout);

	setLayout(layout);

	connect(ok_button, SIGNAL(clicked()), this, SLOT(accept()));
}

void BroadcastBox::accept()
{
	QDialog::accept();
	server->broadcast(text_edit->toPlainText());
}

void MainWindow::on_actionBroadcast_triggered()
{
	Server *server = findChild<Server *>();
	if (server == nullptr) {
		QMessageBox::warning(this, tr("Warning"), tr("Server is not started yet!"));
		return;
	}

	static BroadcastBox *dialog = new BroadcastBox(server, this);
	dialog->exec();
}

void MainWindow::on_actionAcknowledgement_triggered()
{
	Window *window = new Window("", QSize(1000, 677), "image/system/acknowledgement.png");
	scene->addItem(window);

	Button *button = window->addCloseButton(tr("OK"));
	button->moveBy(-85, -35);
	window->setZValue(32766);
	window->shift(scene->inherits("RoomScene") ? scene->width() : 0, scene->inherits("RoomScene") ? scene->height() : 0);

	window->addContent(QString("<a style = \"color:#0072c1; \">%1</a>").arg(Sanguosha->translate("Acknowledgement")));
	window->appear();
}

void MainWindow::on_actionManage_Ban_IP_triggered()
{
	static BanIpDialog *dlg = new BanIpDialog(this, server);
	dlg->show();
}

void MainWindow::on_actionReplay_file_convert_triggered()
{
	QString filename = QFileDialog::getOpenFileName(this,
		tr("Please select a replay file"),
		Config.value("LastReplayDir").toString(),
		tr("Pure text replay file (*.txt);; Image replay file (*.png)"));

	if (filename.isEmpty())
		return;

	QFile file(filename);
	bool success = false;
	if (file.open(QIODevice::ReadOnly)) {
		QFileInfo info(filename);
		QString tosave = info.absoluteDir().absoluteFilePath(info.baseName());
		QString suffix = filename.right(4).toLower();

		if (suffix == ".txt") {
			tosave.append(".png");

			// txt to png
			Recorder::TXT2PNG(file.readAll()).save(tosave);
			success = true;
		} else if (suffix == ".png") {
			tosave.append(".txt");

			// png to txt
			QByteArray data = Recorder::PNG2TXT(filename);

			QFile tosave_file(tosave);
			if (!data.isEmpty() && tosave_file.open(QIODevice::WriteOnly)) {
				tosave_file.write(data);
				success = true;
			}
		}
	}
	if (success)
		QMessageBox::warning(this, tr("Replay file convert"), tr("Conversion done!"));
	else
		QMessageBox::warning(this, tr("Replay file convert"), tr("Conversion failed!"));
}

void MainWindow::on_actionRecord_analysis_triggered()
{
	QString location = QStandardPaths::writableLocation(QStandardPaths::HomeLocation);
	QString filename = QFileDialog::getOpenFileName(this,
		tr("Load replay record"),
		location,
		tr("Pure text replay file (*.txt);; Image replay file (*.png)"));

	if (filename.isEmpty()) return;

	QDialog *rec_dialog = new QDialog(this);
	rec_dialog->setWindowTitle(tr("Record Analysis"));
	rec_dialog->resize(800, 500);
	QTableWidget *table = new QTableWidget;

	RecAnalysis *record = new RecAnalysis(filename);
	QMap<QString, PlayerRecordStruct *> record_map = record->getRecordMap();
	table->setColumnCount(11);
	table->setRowCount(record_map.keys().length());
	table->setEditTriggers(QAbstractItemView::NoEditTriggers);

	static QStringList labels;
	if (labels.isEmpty()) {
		labels << tr("ScreenName") << tr("General") << tr("Role") << tr("Living") << tr("WinOrLose") << tr("TurnCount")
			<< tr("Recover") << tr("Damage") << tr("Damaged") << tr("Kill") << tr("Designation");
	}
	table->setHorizontalHeaderLabels(labels);
	table->setSelectionBehavior(QTableWidget::SelectRows);

	int i = 0;
	foreach (PlayerRecordStruct *rec, record_map.values()) {
		QTableWidgetItem *item = new QTableWidgetItem;
		QString screen_name = Sanguosha->translate(rec->m_screenName);
		if (rec->m_statue == "robot")
			screen_name += "(" + Sanguosha->translate("robot") + ")";

		item->setText(screen_name);
		table->setItem(i, 0, item);

		item = new QTableWidgetItem;
		QString generals = Sanguosha->translate(rec->m_generalName);
		if (!rec->m_general2Name.isEmpty())
			generals += "/" + Sanguosha->translate(rec->m_general2Name);
		item->setText(generals);
		table->setItem(i, 1, item);

		item = new QTableWidgetItem;
		item->setText(Sanguosha->translate(rec->m_role));
		table->setItem(i, 2, item);

		item = new QTableWidgetItem;
		item->setText(rec->m_isAlive ? tr("Alive") : tr("Dead"));
		table->setItem(i, 3, item);

		item = new QTableWidgetItem;
		bool is_win = record->getRecordWinners().contains(rec->m_role)
			|| record->getRecordWinners().contains(record_map.key(rec));
		item->setText(is_win ? tr("Win") : tr("Lose"));
		table->setItem(i, 4, item);

		item = new QTableWidgetItem;
		item->setText(QString::number(rec->m_turnCount));
		table->setItem(i, 5, item);

		item = new QTableWidgetItem;
		item->setText(QString::number(rec->m_recover));
		table->setItem(i, 6, item);

		item = new QTableWidgetItem;
		item->setText(QString::number(rec->m_damage));
		table->setItem(i, 7, item);

		item = new QTableWidgetItem;
		item->setText(QString::number(rec->m_damaged));
		table->setItem(i, 8, item);

		item = new QTableWidgetItem;
		item->setText(QString::number(rec->m_kill));
		table->setItem(i, 9, item);

		item = new QTableWidgetItem;
		item->setText(rec->m_designation.join(", "));
		table->setItem(i, 10, item);
		i++;
	}

	table->resizeColumnsToContents();

	QLabel *label = new QLabel;
	label->setText(tr("Packages:"));

	QTextEdit *package_label = new QTextEdit;
	package_label->setReadOnly(true);
	package_label->setText(record->getRecordPackages().join(", "));

	QLabel *label_game_mode = new QLabel;
	label_game_mode->setText(tr("GameMode:") + Sanguosha->getModeName(record->getRecordGameMode()));

	QLabel *label_options = new QLabel;
	label_options->setText(tr("ServerOptions:") + record->getRecordServerOptions().join(","));

	QTextEdit *chat_info = new QTextEdit;
	chat_info->setReadOnly(true);
	chat_info->setText(record->getRecordChat());

	QLabel *table_chat_title = new QLabel;
	table_chat_title->setText(tr("Chat Information:"));

	QVBoxLayout *layout = new QVBoxLayout;
	layout->addWidget(label);
	layout->addWidget(package_label);
	layout->addWidget(label_game_mode);
	layout->addWidget(label_options);
	layout->addWidget(table);
	layout->addSpacing(15);
	layout->addWidget(table_chat_title);
	layout->addWidget(chat_info);
	rec_dialog->setLayout(layout);

	rec_dialog->exec();
}

void MainWindow::on_actionView_ban_list_triggered()
{
	static BanlistDialog *dialog = new BanlistDialog(this, true);
	dialog->exec();
}

void MainWindow::on_actionAbout_fmod_triggered()
{
	QString content = tr("FMOD is a proprietary audio library made by Firelight Technologies");
	content.append("<p align='center'> <img src='image/logo/fmod.png' /> </p> <br/>");

	QString address = "http://www.fmod.org";
	content.append(tr("Official site: <a href='%1' style = \"color:#0072c1; \">%1</a> <br/>").arg(address));

#ifdef AUDIO_SUPPORT
	content.append(tr("Current versionn %1 <br/>").arg(Audio::getVersion()));
#endif

	Window *window = new Window(tr("About fmod"), QSize(500, 260));
	scene->addItem(window);

	window->addContent(content);
	window->addCloseButton(tr("OK"));
	window->setZValue(32766);
	window->shift(scene->inherits("RoomScene") ? scene->width() : 0, scene->inherits("RoomScene") ? scene->height() : 0);

	window->appear();
}

void MainWindow::on_actionAbout_Lua_triggered()
{
	QString content = tr("Lua is a powerful, fast, lightweight, embeddable scripting language.");
	content.append("<p align='center'> <img src='image/logo/lua.png' /> </p> <br/>");

	QString address = "http://www.lua.org";
	content.append(tr("Official site: <a href='%1' style = \"color:#0072c1; \">%1</a> <br/>").arg(address));

	content.append(tr("Current version %1 <br/>").arg(LUA_RELEASE));
	content.append(LUA_COPYRIGHT);

	Window *window = new Window(tr("About Lua"), QSize(500, 585));
	scene->addItem(window);

	window->addContent(content);
	window->addCloseButton(tr("OK"));
	window->setZValue(32766);
	window->shift(scene->inherits("RoomScene") ? scene->width() : 0, scene->inherits("RoomScene") ? scene->height() : 0);

	window->appear();
}

void MainWindow::on_actionAbout_GPLv3_triggered()
{
	QString content = tr("The GNU General Public License is the most widely used free software license, which guarantees end users the freedoms to use, study, share, and modify the software.");
	content.append("<p align='center'> <img src='image/logo/gplv3.png' /> </p> <br/>");

	QString address = "http://gplv3.fsf.org";
	content.append(tr("Official site: <a href='%1' style = \"color:#0072c1; \">%1</a> <br/>").arg(address));

	Window *window = new Window(tr("About GPLv3"), QSize(500, 225));
	scene->addItem(window);

	window->addContent(content);
	window->addCloseButton(tr("OK"));
	window->setZValue(32766);
	window->shift(scene->inherits("RoomScene") ? scene->width() : 0, scene->inherits("RoomScene") ? scene->height() : 0);

	window->appear();
}

QGraphicsScene* MainWindow::getScene()
{
	return scene;
}

