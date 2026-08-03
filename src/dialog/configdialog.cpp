#include "configdialog.h"
#include "ui_configdialog.h"
#include "settings.h"
#include "roomscene.h"
#include "mainwindow.h"
#include "engine.h"
#include "serverinfostruct.h"

#include <QMessageBox>

ConfigDialog::ConfigDialog(QWidget *parent)
    : QDialog(parent), ui(new Ui::ConfigDialog)
{
    ui->setupUi(this);

    // 语言下拉框:0=中文,1=English。改语言后重启生效(翻译在启动时加载)。
    ui->languageComboBox->setCurrentIndex(Config.Language == "en" ? 1 : 0);
    connect(ui->languageComboBox, SIGNAL(currentIndexChanged(int)), this, SLOT(onLanguageChanged(int)));

    // tab 1
    QString bg_path = Config.value("BackgroundImage").toString();
    if (!bg_path.startsWith(":"))
        ui->bgPathLineEdit->setText(bg_path);

    // 主题:0/1/2 直对 Qt::ColorScheme {Unknown(跟随系统), Light, Dark}
    switch (qBound(0, Config.ColorScheme, 2)) {
    case 1: ui->themeLightRadio->setChecked(true); break;
    case 2: ui->themeDarkRadio->setChecked(true); break;
    default: ui->themeSystemRadio->setChecked(true); break;
    }

    ui->bgMusicPathLineEdit->setText(Config.value("BackgroundMusic", "audio/system/background.ogg").toString());

    ui->enableEffectCheckBox->setChecked(Config.EnableEffects);

    ui->enableLastWordCheckBox->setEnabled(Config.EnableEffects);
    ui->enableLastWordCheckBox->setChecked(Config.EnableLastWord);
    connect(ui->enableEffectCheckBox, SIGNAL(toggled(bool)), ui->enableLastWordCheckBox, SLOT(setEnabled(bool)));

    //ui->enableBgMusicCheckBox->setChecked(Config.EnableBgMusic);

    bool enabled_full = QFile::exists("skins/fulldefaultSkin.layout.json");
    ui->fullSkinCheckBox->setEnabled(enabled_full);
    ui->fullSkinCheckBox->setChecked(enabled_full && Config.value("UseFullSkin", true).toBool());
    ui->noIndicatorCheckBox->setChecked(Config.value("NoIndicator").toBool());
    ui->noEquipAnimCheckBox->setChecked(Config.value("NoEquipAnim").toBool());

    // 整体界面缩放:1.00x = 不做高分屏放大(等同适配前的原始大小),2.00x = 放大
    // 铺满窗口。1.00x~2.00x 滑动条,步进 0.05,默认 1.5x。改动即时生效。
    // 底层 slider 范围 20~40(每格 = 0.05),让鼠标拖动/键盘/点 track 都按 0.05 吸附。
    connect(ui->uiScaleSlider, &QSlider::valueChanged, this, [this](int v) {
        ui->uiScaleValueLabel->setText(QString::asprintf("%.2fx", v / 20.0));
    });
    {
        double uiScale = qBound(1.0, Config.value("UIScale", 1.5).toDouble(), 2.0);
        const int sliderVal = qBound(20, (int)qRound(uiScale * 20), 40);
        ui->uiScaleSlider->setValue(sliderVal);
        ui->uiScaleValueLabel->setText(QString::asprintf("%.2fx", sliderVal / 20.0));
    }

    ui->bgmVolumeSlider->setValue(Config.BGMVolume*100);
    ui->effectVolumeSlider->setValue(Config.EffectVolume*100);
    ui->frontVolumeSlider->setValue(Config.FrontBGMVolume*100);
	ui->frontVolumeSlider->setToolTip("音频文件地址：audio/system/BGM/front-bgm.ogg 可替换为自己喜欢的音频");

    // tab 2
    ui->neverNullifyMyTrickCheckBox->setChecked(Config.NeverNullifyMyTrick);
    ui->autoTargetCheckBox->setChecked(Config.EnableAutoTarget);
    ui->intellectualSelectionCheckBox->setChecked(Config.EnableIntellectualSelection);
    ui->doubleClickCheckBox->setChecked(Config.EnableDoubleClick);
    ui->superDragCheckBox->setChecked(Config.EnableSuperDrag);
    ui->bubbleChatBoxKeepSpinBox->setSuffix(tr(" millisecond"));
    ui->bubbleChatBoxKeepSpinBox->setValue(Config.BubbleChatBoxKeepTime);
    ui->backgroundChangeCheckBox->setChecked(Config.EnableAutoBackgroundChange);
    ui->backgroundCardDescription->setChecked(Config.EnableCardDescription);
    ui->fpsDisplayCheckBox->setChecked(Config.EnableFPSDisplay);

    connect(ui->checkBoxRecorderAutoSave, SIGNAL(toggled(bool)), ui->checkBoxRecorderNetworkOnly, SLOT(setEnabled(bool)));
    ui->checkBoxRecorderAutoSave->setChecked(Config.value("recorder/autosave", true).toBool());
    ui->checkBoxRecorderNetworkOnly->setChecked(Config.value("recorder/networkonly", true).toBool());

    connect(this, SIGNAL(accepted()), this, SLOT(saveConfig()));

    QFont font = Config.AppFont;
    showFont(ui->appFontLineEdit, font);

    font = Config.UIFont;
    showFont(ui->textEditFontLineEdit, font);

    QPalette palette;
    palette.setColor(QPalette::Text, Config.TextEditColor);
    QColor color = Config.TextEditColor;
    int aver = (color.red() + color.green() + color.blue()) / 3;
    palette.setColor(QPalette::Base, aver >= 208 ? Qt::black : Qt::white);
    ui->textEditFontLineEdit->setPalette(palette);
}

void ConfigDialog::showFont(QLineEdit *lineedit, const QFont &font)
{
    lineedit->setFont(font);
    lineedit->setText(QString("%1 %2").arg(font.family()).arg(font.pointSize()));
}

void ConfigDialog::onLanguageChanged(int index)
{
    // 翻译在启动时一次性加载,切换后需重启生效。
    Q_UNUSED(index)
    QMessageBox::information(this, tr("Language"), tr("Language change will take effect after restart."));
}

ConfigDialog::~ConfigDialog()
{
    delete ui;
}

void ConfigDialog::on_browseBgButton_clicked()
{
    QString filename = QFileDialog::getOpenFileName(this,
        tr("Select a background image"),
        "image/system/backdrop/",
        tr("Images (*.png *.bmp *.jpg)"));

    if (!filename.isEmpty()) {
        QString app_path = QApplication::applicationDirPath();
        if (filename.startsWith(app_path))
            filename = filename.right(filename.length() - app_path.length() - 1);
        ui->bgPathLineEdit->setText(filename);

        Config.BackgroundImage = filename;
        Config.setValue("BackgroundImage", filename);

        emit bg_changed();
    }
}

void ConfigDialog::on_resetBgButton_clicked()
{
    ui->bgPathLineEdit->clear();

    QString filename = "image/system/backdrop/default.jpg";
    Config.BackgroundImage = filename;
    Config.setValue("BackgroundImage", filename);

    emit bg_changed();
}

void ConfigDialog::saveConfig()
{
    // 语言:0=中文,1=English。改动即时生效 —— 弹出提示告知需重启。
    if (ui->languageComboBox->currentIndex() == 0) {
        if (Config.Language != "zh_CN") {
            Config.Language = "zh_CN";
            Config.setValue("Language", "zh_CN");
        }
    } else {
        if (Config.Language != "en") {
            Config.Language = "en";
            Config.setValue("Language", "en");
        }
    }

    float volume = ui->bgmVolumeSlider->value() / 100.0;
    Config.BGMVolume = volume;
    Config.setValue("BGMVolume", volume);
    volume = ui->effectVolumeSlider->value() / 100.0;
    Config.EffectVolume = volume;
    Config.setValue("EffectVolume", volume);
    volume = ui->frontVolumeSlider->value() / 100.0;
    Config.FrontBGMVolume = volume;
    Config.setValue("FrontBGMVolume", volume);

    bool enabled = ui->enableEffectCheckBox->isChecked();
    Config.EnableEffects = enabled;
    Config.setValue("EnableEffects", enabled);

    enabled = ui->enableLastWordCheckBox->isChecked();
    Config.EnableLastWord = enabled;
    Config.setValue("EnableLastWord", enabled);

    /*enabled = ui->enableBgMusicCheckBox->isChecked();
    Config.EnableBgMusic = enabled;
    Config.setValue("EnableBgMusic", enabled);*/

#ifdef AUDIO_SUPPORT
	if(volume>0){
		if (!ServerInfo.DuringGame&&QFile::exists("audio/system/BGM/front-bgm.ogg"))
			Audio::playBGM("audio/system/BGM/front-bgm.ogg");
		Audio::setBGMVolume(volume);
	}else
		Audio::stopBGM();
#endif

    Config.setValue("UseFullSkin", ui->fullSkinCheckBox->isChecked());
    Config.setValue("NoIndicator", ui->noIndicatorCheckBox->isChecked());
    Config.setValue("NoEquipAnim", ui->noEquipAnimCheckBox->isChecked());
    Config.setValue("UIScale", ui->uiScaleSlider->value() / 20.0);

    int newScheme = ui->themeLightRadio->isChecked() ? 1
                  : ui->themeDarkRadio->isChecked()  ? 2 : 0;
    if (newScheme != Config.ColorScheme) {
        Config.ColorScheme = newScheme;
        Config.setValue("ColorScheme", newScheme);
        applyColorScheme(newScheme);
    }

    Config.NeverNullifyMyTrick = ui->neverNullifyMyTrickCheckBox->isChecked();
    Config.setValue("NeverNullifyMyTrick", Config.NeverNullifyMyTrick);

    Config.EnableAutoTarget = ui->autoTargetCheckBox->isChecked();
    Config.setValue("EnableAutoTarget", Config.EnableAutoTarget);

    Config.EnableIntellectualSelection = ui->intellectualSelectionCheckBox->isChecked();
    Config.setValue("EnableIntellectualSelection", Config.EnableIntellectualSelection);

    Config.EnableDoubleClick = ui->doubleClickCheckBox->isChecked();
    Config.setValue("EnableDoubleClick", Config.EnableDoubleClick);

    Config.EnableSuperDrag = ui->superDragCheckBox->isChecked();
    Config.setValue("EnableSuperDrag", Config.EnableSuperDrag);

    Config.BubbleChatBoxKeepTime = ui->bubbleChatBoxKeepSpinBox->value();
    Config.setValue("BubbleChatBoxKeepTime", Config.BubbleChatBoxKeepTime);

    Config.EnableAutoBackgroundChange = ui->backgroundChangeCheckBox->isChecked();
    Config.setValue("EnableAutoBackgroundChange", Config.EnableAutoBackgroundChange);

    Config.EnableCardDescription = ui->backgroundCardDescription->isChecked();
    Config.setValue("EnableCardDescription", Config.EnableCardDescription);

    // FPS 浮窗:状态变化时通知 MainWindow show/hide;无变化跳过 emit
    bool newFps = ui->fpsDisplayCheckBox->isChecked();
    if (newFps != Config.EnableFPSDisplay) {
        Config.EnableFPSDisplay = newFps;
        Config.setValue("EnableFPSDisplay", newFps);
        emit fps_display_toggled(newFps);
    }

    enabled = ui->checkBoxRecorderAutoSave->isChecked();
    Config.setValue("recorder/autosave", enabled);
    enabled = ui->checkBoxRecorderNetworkOnly->isChecked();
    Config.setValue("recorder/networkonly", enabled);

    if (RoomSceneInstance){
		MainWindow *mw = static_cast<MainWindow*>(Sanguosha->parent());
		if (qobject_cast<RoomScene*>(mw->getScene()) == RoomSceneInstance){
			RoomSceneInstance->updateVolumeConfig();
			// 「界面缩放」等影响场景布局的改动即时重排,无需重启。
			mw->refitScene();
		}
	}
}

void ConfigDialog::on_browseBgMusicButton_clicked()
{
    QString filename = QFileDialog::getOpenFileName(this,
        tr("Select a background music"),
        "audio/system/BGM",
        tr("Audio files (*.wav *.mp3 *.ogg)"));
    if (!filename.isEmpty()) {
        QString app_path = QApplication::applicationDirPath();
        if (filename.startsWith(app_path))
            filename = filename.right(filename.length() - app_path.length() - 1);
        ui->bgMusicPathLineEdit->setText(filename);
        Config.setValue("BackgroundMusic", filename);
    }
    /*QStringList fileNames = QFileDialog::getOpenFileNames(this, tr("Select a background music"), "audio/system", tr("Audio files (*.wav *.mp3 *.ogg)"));
	if(fileNames.isEmpty()) return;
    QString app_path = QApplication::applicationDirPath();
    app_path.replace("\\", "/");
    int app_path_len = app_path.length();
    foreach (const QString &name, fileNames) {
        const_cast<QString &>(name).replace("\\", "/");
        if (name.startsWith(app_path)) {
            const_cast<QString &>(name) = name.right(name.length() - app_path_len - 1);
        }
    }
    ui->bgMusicPathLineEdit->setText(fileNames.join(";"));
	Config.setValue("BackgroundMusic", fileNames.join(";"));*/
}

void ConfigDialog::on_resetBgMusicButton_clicked()
{
    QString default_music = "audio/system/background.ogg";
    Config.setValue("BackgroundMusic", default_music);
    ui->bgMusicPathLineEdit->setText(default_music);
}

void ConfigDialog::on_changeAppFontButton_clicked()
{
    bool ok;
    QFont font = QFontDialog::getFont(&ok, Config.AppFont, this);
    if (ok) {
        Config.AppFont = font;
        showFont(ui->appFontLineEdit, font);

        Config.setValue("AppFont", font);
        QApplication::setFont(font);
    }
}

void ConfigDialog::on_setTextEditFontButton_clicked()
{
    bool ok;
    QFont font = QFontDialog::getFont(&ok, Config.UIFont, this);
    if (ok) {
        Config.UIFont = font;
        showFont(ui->textEditFontLineEdit, font);

        Config.setValue("UIFont", font);
        QApplication::setFont(font, "QTextEdit");
    }
}

void ConfigDialog::on_setTextEditColorButton_clicked()
{
    QColor color = QColorDialog::getColor(Config.TextEditColor, this);
    if (color.isValid()) {
        Config.TextEditColor = color;
        Config.setValue("TextEditColor", color);
        QPalette palette;
        palette.setColor(QPalette::Text, color);
        int aver = (color.red() + color.green() + color.blue()) / 3;
        palette.setColor(QPalette::Base, aver >= 208 ? Qt::black : Qt::white);
        ui->textEditFontLineEdit->setPalette(palette);
    }
}

