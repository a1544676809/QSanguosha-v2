#ifndef _CONFIG_DIALOG_H
#define _CONFIG_DIALOG_H


namespace Ui {
    class ConfigDialog;
}

class ConfigDialog : public QDialog
{
    Q_OBJECT
public:
    ConfigDialog(QWidget *parent = 0);
    ~ConfigDialog();

private:
    Ui::ConfigDialog *ui;
    void showFont(QLineEdit *lineedit, const QFont &font);

private slots:
    void on_setTextEditColorButton_clicked();
    void on_setTextEditFontButton_clicked();
    void on_changeAppFontButton_clicked();
    void on_resetBgMusicButton_clicked();
    void on_browseBgMusicButton_clicked();
    void on_resetBgButton_clicked();
    void on_browseBgButton_clicked();
    void saveConfig();
    void updateThemeControls();
    void onLanguageChanged(int index);

signals:
    void bg_changed();
    void fps_display_toggled(bool on);  // FPS 浮窗开关变化,由 MainWindow 接管 show/hide
};

#endif