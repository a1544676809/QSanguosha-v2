#ifndef _MAIN_WINDOW_H
#define _MAIN_WINDOW_H

#include "src/pch.h"

#if defined(ANDROID) || defined(QSAN_IOS)
#include <QPushButton>
// 移动端顶栏折叠按钮(Android/iOS)。不用文本字符 ☰(U+2630):Android 系统字体里
// 没有这个 glyph,渲染出来是"框内 X"的占位符;这里用 QPainter 直接画三条横线。
class HamburgerButton : public QPushButton
{
    Q_OBJECT
public:
    explicit HamburgerButton(QWidget *parent = 0)
        : QPushButton(parent) {}

protected:
    void paintEvent(QPaintEvent *) Q_DECL_OVERRIDE;
};
#endif

namespace Ui {
    class MainWindow;
}

class FitView;
class FpsOverlay;
class QGraphicsScene;
class QSystemTrayIcon;
class Server;
class QTextEdit;
class ConnectionDialog;
class ConfigDialog;

class BroadcastBox : public QDialog
{
    Q_OBJECT

public:
    BroadcastBox(Server *server, QWidget *parent = 0);

protected:
    virtual void accept();

private:
    Server *server;
    QTextEdit *text_edit;
};

class BackLoader
{
public:
    static void preload();
};

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    MainWindow(QWidget *parent = 0);
    ~MainWindow();
    void setBackgroundBrush(bool center_as_origin);
    QGraphicsScene* getScene();
    // 按当前窗口大小重新触发一次场景布局(等同手动 resize 一下)。
    // 用于配置项改动后即时重排,例如「界面缩放」。
    void refitScene();

protected:
    virtual void closeEvent(QCloseEvent *);
    virtual void resizeEvent(QResizeEvent *);
    virtual void moveEvent(QMoveEvent *);

private:
    FitView *view;
    QGraphicsScene *scene;
    // 背景图作为最底层的 QGraphicsPixmapItem 注入场景。
    // Qt6 下 QGraphicsScene::setBackgroundBrush + 带 transform 的 QBrush 不再可靠
    // (设了 translate 也只覆盖部分视口),改走 item 路径。
    class QGraphicsPixmapItem *bg_item;
    Ui::MainWindow *ui;
    ConnectionDialog *connection_dialog;
    ConfigDialog *config_dialog;
    QSystemTrayIcon *systray;
    Server *server;
    FpsOverlay *fps_overlay;
#if defined(ANDROID) || defined(QSAN_IOS)
    // 移动端顶栏折叠按钮。Android:菜单栏显示不出,按钮替代整个菜单栏;
    // iOS:菜单栏正常,按钮仅用于菜单栏被隐藏时把它叫回来。
    class HamburgerButton *mobile_menu_button;
#endif

    void restoreFromConfig();
    void toggleFpsOverlay(bool on);

public slots:
    void startConnection();

private slots:
    void on_actionAbout_GPLv3_triggered();
    void on_actionAbout_Lua_triggered();
    void on_actionAbout_fmod_triggered();
    void on_actionReplay_file_convert_triggered();
    void on_actionRecord_analysis_triggered();
    void on_actionAcknowledgement_triggered();
    void on_actionBroadcast_triggered();
    void on_actionScenario_Overview_triggered();
    void on_actionRole_assign_table_triggered();
    void on_actionMinimize_to_system_tray_triggered();
    void on_actionShow_Hide_Menu_triggered();
    void on_actionFullscreen_triggered();
    void on_actionReplay_triggered();
    void on_actionAbout_triggered();
    void on_actionReport_Hang_triggered();
    void on_actionEnable_Hotkey_toggled(bool);
    void on_actionNever_nullify_my_trick_toggled(bool);
    void on_actionCard_Overview_triggered();
    void on_actionGeneral_Overview_triggered();
    void on_actionStart_Server_triggered();
    void on_actionExit_triggered();
    void on_actionCard_editor_triggered();

    void checkVersion(const QString &server_version, const QString &server_mod, int card_num);
    void networkError(const QString &error_msg);
    void enterRoom();
    void gotoScene(QGraphicsScene *scene);
    void gotoStartScene();
    void enableDialogButtons();
    void startGameInAnotherInstance();
    void changeBackground();
    void on_actionView_ban_list_triggered();

    void on_actionManage_Ban_IP_triggered();
};

#endif