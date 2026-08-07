#include "configdialog.h"
#include "ui_configdialog.h"
#include "settings.h"
#include "roomscene.h"
#include "mainwindow.h"
#include "engine.h"
#include "serverinfostruct.h"
#include "addon-manager.h"

#include <QFile>
#include <QTextStream>
#include <QGuiApplication>
#include <QStyle>
#include <QStyleFactory>
#include <QMessageBox>
#include <QDesktopServices>
#include <QGroupBox>
#include <QPushButton>
#include <QUrl>
#include <QVBoxLayout>

namespace {

// 卡片高度上限(px):内容放得下就压到上限内,文字太多放不开才放宽。
const int kAddonCardCapHeight = 150;

// 把已安装的 addon 逐条追加进 addonListLayout(addon 页内容)。
// 调用前提:addonEmptyLabel 已从布局移除。
void fillAddonList(QVBoxLayout *list)
{
    const QList<AddonInfo> addons = AddonManager::instance()->addons();
    if (addons.isEmpty())
        return;

    foreach (const AddonInfo &info, addons) {
        QGroupBox *box = new QGroupBox;
        QString title = info.name;
        if (!info.version.isEmpty())
            title += QString("    v%1").arg(info.version);
        if (info.valid)
            box->setTitle(title);
        else
            box->setTitle(title + "   " + QObject::tr("(failed to load)"));

        QVBoxLayout *bl = new QVBoxLayout(box);
        QLabel *id_label = new QLabel(QObject::tr("id: %1").arg(info.id), box);
        bl->addWidget(id_label);
        QLabel *author_label = nullptr;
        if (info.valid && !info.author.isEmpty()) {
            author_label = new QLabel(QObject::tr("author: %1").arg(info.author), box);
            bl->addWidget(author_label);
        }
        QLabel *desc = nullptr;
        if (!info.description.isEmpty()) {
            desc = new QLabel(info.description, box);
            desc->setWordWrap(true);
            bl->addWidget(desc);
        }

        // 高度收敛:默认限制在 kAddonCardCapHeight 内,内容(如长描述)放不开才放宽。
        box->setMaximumHeight(qMax(kAddonCardCapHeight, box->sizeHint().height()));
        list->addWidget(box);
    }
}

} // namespace

ConfigDialog::ConfigDialog(QWidget *parent)
    : QDialog(parent), ui(new Ui::ConfigDialog)
{
    ui->setupUi(this);

    // 语言下拉框:0=中文,1=English。改语言后重启生效(翻译在启动时加载)。
    ui->languageComboBox->setCurrentIndex(Config.Language == "en" ? 1 : 0);
    connect(ui->languageComboBox, SIGNAL(currentIndexChanged(int)), this, SLOT(onLanguageChanged(int)));

    // 移动端长按查看详情延迟(毫秒)。
    ui->longPressSpinBox->setValue(qBound(200, Config.LongPressDelay, 2000));

    // tab 1
    QString bg_path = Config.value("BackgroundImage").toString();
    if (!bg_path.startsWith(":"))
        ui->bgPathLineEdit->setText(bg_path);

    // 颜色模式:0/1/2 直对 Qt::ColorScheme {Unknown(跟随系统), Light, Dark}
    switch (qBound(0, Config.ColorScheme, 2)) {
    case 1: ui->themeLightRadio->setChecked(true); break;
    case 2: ui->themeDarkRadio->setChecked(true); break;
    default: ui->themeSystemRadio->setChecked(true); break;
    }

    // 主题下拉:填充主题表(首个为默认),选中当前配置的主题。
    const QList<WidgetThemeInfo> &themes = widgetThemes();
    for (int i = 0; i < themes.size(); i++)
        ui->themeComboBox->addItem(themes[i].displayName, themes[i].id);
    {
        const WidgetThemeInfo *cur = widgetThemeById(Config.WidgetTheme);
        int idx = ui->themeComboBox->findData(cur->id);
        if (idx < 0)
            idx = 0;
        ui->themeComboBox->setCurrentIndex(idx);
    }
    ui->previewComboBox->addItem(tr("Dropdown"));

    // 主题或颜色模式变化时刷新颜色模式可用性与预览。
    connect(ui->themeComboBox, SIGNAL(currentIndexChanged(int)), this, SLOT(updateThemeControls()));
    connect(ui->themeSystemRadio, SIGNAL(toggled(bool)), this, SLOT(updateThemeControls()));
    connect(ui->themeLightRadio, SIGNAL(toggled(bool)), this, SLOT(updateThemeControls()));
    connect(ui->themeDarkRadio, SIGNAL(toggled(bool)), this, SLOT(updateThemeControls()));
    updateThemeControls();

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
	ui->frontVolumeSlider->setToolTip(tr("Audio file path: audio/system/BGM/front-bgm.ogg can be replaced with your favorite audio"));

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

    // tab "Addons":空态标签只在无 addon 时显示;有 addon 则移除它、逐条填入。
    // Open folder 打开 addons 目录,便于放置/移除压缩包。
    const bool hasAddons = !AddonManager::instance()->addons().isEmpty();
    ui->addonEmptyLabel->setVisible(!hasAddons);
    if (hasAddons) {
        ui->addonListLayout->removeWidget(ui->addonEmptyLabel);
        ui->addonEmptyLabel->deleteLater();
        fillAddonList(ui->addonListLayout);
    }
    connect(ui->addonOpenFolderButton, &QPushButton::clicked, this, [] {
        QDesktopServices::openUrl(QUrl::fromLocalFile(AddonManager::instance()->addonsDir()));
    });
}

void ConfigDialog::showFont(QLineEdit *lineedit, const QFont &font)
{
    lineedit->setFont(font);
    lineedit->setText(QString("%1 %2").arg(font.family()).arg(font.pointSize()));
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
    Config.LongPressDelay = ui->longPressSpinBox->value();
    Config.setValue("LongPressDelay", Config.LongPressDelay);

    int newScheme = ui->themeLightRadio->isChecked() ? 1
                  : ui->themeDarkRadio->isChecked()  ? 2 : 0;
    QString newWidgetTheme = ui->themeComboBox->currentData().toString();
    // 颜色模式或主题任一变化都走 applyColorScheme:它统一负责切换全局 style
    // (原生 windows11 <-> Fusion)、调 palette、并按 Config.WidgetTheme 重建样式表。
    if (newScheme != Config.ColorScheme || newWidgetTheme != Config.WidgetTheme) {
        Config.ColorScheme = newScheme;
        Config.WidgetTheme = newWidgetTheme;
        Config.setValue("ColorScheme", newScheme);
        Config.setValue("WidgetTheme", newWidgetTheme);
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

// 主题页联动:主题切换时按支持范围启用/禁用颜色模式单选钮(跟随系统始终可用),
// 并刷新预览区。预览样式与实际应用逻辑(applyWidgetTheme)保持一致。
void ConfigDialog::updateThemeControls()
{
    const WidgetThemeInfo *info = widgetThemeById(ui->themeComboBox->currentData().toString());

    ui->themeSystemRadio->setEnabled(true);
    ui->themeLightRadio->setEnabled(info && info->supportLight);
    ui->themeDarkRadio->setEnabled(info && info->supportDark);

    // 当前选中的颜色模式被禁用(当前主题不支持)时,自动切回「跟随系统」。
    if (ui->themeLightRadio->isChecked() && !ui->themeLightRadio->isEnabled())
        ui->themeSystemRadio->setChecked(true);
    else if (ui->themeDarkRadio->isChecked() && !ui->themeDarkRadio->isEnabled())
        ui->themeSystemRadio->setChecked(true);

    // 预览用的颜色模式:按 UI 当前选择解析;跟随系统时按系统实际亮暗。
    int scheme = ui->themeLightRadio->isChecked() ? 1
               : ui->themeDarkRadio->isChecked()  ? 2 : 0;
    if (scheme == 0) {
        Qt::ColorScheme cs = QGuiApplication::styleHints()->colorScheme();
        if (cs == Qt::ColorScheme::Dark)
            scheme = 2;
        else if (cs == Qt::ColorScheme::Light)
            scheme = 1;
        else
            scheme = (Config.ColorScheme == 2) ? 2 : 1;
    }

    // Windows 原生主题:预览直接用系统 windows11 风格,只挂基础样式表,所见即所得。
    if (info && info->native) {
        ui->themePreview->setStyleSheet(Config.BaseStyleSheet);
        ui->themePreview->setStyle(QStyleFactory::create("windows11"));
        return;
    }
    // 非原生主题:预览恢复继承全局 style。
    ui->themePreview->setStyle(Q_NULLPTR);

    const QString &file = (scheme == 2) ? info->darkQss : info->lightQss;
    QString ss = Config.BaseStyleSheet;
    if (!file.isEmpty()) {
        // 与 applyWidgetTheme 一致:配色 + 尺寸修正,保证预览所见即所得。
        const QStringList files = QStringList() << file << QString::fromUtf8("qss/widgets-size.qss");
        for (int i = 0; i < files.size(); i++) {
            QFile f(files[i]);
            if (f.open(QIODevice::ReadOnly)) {
                QTextStream stream(&f);
                if (!ss.isEmpty())
                    ss += "\n";
                ss += stream.readAll();
            }
        }
    }
    ui->themePreview->setStyleSheet(ss);
}

void ConfigDialog::onLanguageChanged(int index)
{
    // 翻译在启动时一次性加载,切换后需重启生效。
    Q_UNUSED(index)
    QMessageBox::information(this, tr("Language"), tr("Language change will take effect after restart."));
}

