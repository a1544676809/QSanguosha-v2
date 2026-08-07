#include "settings.h"
//#include "photo.h"
//#include "card.h"
#include "engine.h"
#include "package.h"
#include "crashhandler.h"
#include "vfs.h"

#include <QTime>
#include <QStandardPaths>
#include <QFile>
#include <QTextStream>
#include <QGuiApplication>

Settings Config;

// 当前实际生效的全局 style 名,与上次应用的颜色模式。
// 用显式状态跟踪而不是 qApp->style()->objectName():Fusion 被 QStyleSheetStyle
// 包裹后 objectName 是空串,拿它判断"是否已是目标风格"会永远不匹配,造成递归。
static QString s_activeWidgetStyle;
static int s_activeColorScheme = -1;

// 应用启动时的系统默认 palette(Windows 11 原生亮色 Window≈#f3f3f3)。
// 切主题时用它恢复系统观感,不能改用 style()->standardPalette():
// QWindows11Style 的 standardPalette 继承 QWindowsStyle 经典灰(#d4d0c8),
// Fusion 的是 #efefef —— 都用系统默认 palette 才能保证亮色下背景是白/浅灰。
static QPalette s_defaultPalette;

void initWidgetPalette()
{
    s_defaultPalette = QGuiApplication::palette();
}

void applyColorScheme(int scheme)
{
    int s = qBound(0, scheme, 2);
    QGuiApplication::styleHints()->setColorScheme(static_cast<Qt::ColorScheme>(s));

    const bool native = widgetThemeIsNative(Config.WidgetTheme);
    const QString want = native ? QString::fromUtf8("windows11") : QString::fromUtf8("Fusion");
    // 需要切换风格,或 Fusion 的色阶变了(standardPalette 用旧实例会拿到上一轮缓存)
    // 时重建 style;否则保持现状,避免每次 setStyle 触发全局 repolish 造成卡顿。
    if (s_activeWidgetStyle != want || (!native && s_activeColorScheme != s)) {
        QStyle *sty = QStyleFactory::create(want);
        if (sty) {
            qApp->setStyle(sty);
            s_activeWidgetStyle = want;
        }
    }
    s_activeColorScheme = s;

    if (!native) {
        // 非原生主题:以系统默认 palette 为底(Window 保持原生浅灰白观感),
        // 暗色时柔化文本。不能用 qApp->style()->standardPalette():QSS 激活时
        // style 被 QStyleSheetStyle 包裹,委托到 base(Fusion) 的 #efefef 灰。
        QPalette pal = s_defaultPalette;
        if (s == 2) {
            const QColor softText(0xcf, 0xcf, 0xcf);
            const QColor softDisabled(0x80, 0x80, 0x80);
            pal.setColor(QPalette::WindowText, softText);
            pal.setColor(QPalette::Text, softText);
            pal.setColor(QPalette::ButtonText, softText);
            pal.setColor(QPalette::ToolTipText, softText);
            pal.setColor(QPalette::Disabled, QPalette::WindowText, softDisabled);
            pal.setColor(QPalette::Disabled, QPalette::Text, softDisabled);
            pal.setColor(QPalette::Disabled, QPalette::ButtonText, softDisabled);
            // Qt6 在 Windows 上把系统强调色(常为蓝)写进 Accent;Fusion 的 indicator 在
            // Dark 下会拿 Accent 作为 unchecked 背景 —— 看起来跟选中一样。压回暗灰即可。
            pal.setColor(QPalette::Accent, QColor(0x35, 0x35, 0x35));
        }
        qApp->setPalette(pal);
    } else {
        // Windows 原生主题:恢复系统默认 palette(setStyle 不会重置被污染过的
        // palette,必须显式恢复)。不能用 style()->standardPalette():QWindows11Style
        // 的 standardPalette 继承 QWindowsStyle 经典灰(#d4d0c8),切过去菜单栏/
        // 窗口背景会变成 Windows 2000 那种灰。
        qApp->setPalette(s_defaultPalette);
    }
    // sanguosha.qss 里 palette(base)/palette(window) 等是 setStyleSheet 那刻一次性解析的,
    // 之后改 palette 不会让 stylesheet 重算 —— 不重设一次的话 tab 内容/分组框/按钮等
    // 走 stylesheet 上色的子 widget 看起来"主题没变",得重启才生效。
    // 顺带按 Config.WidgetTheme 重建(基础样式 + 通用控件主题),保持拼接一致。
    applyWidgetTheme();
}

// 主题表:首个为默认主题。默认主题不启用通用控件主题(维持原外观);
// 其它主题声明支持的颜色模式与对应 qss 文件,配置对话框据此启用/禁用单选钮。
// native=true 的主题不加载 QSS 配色,改用系统原生控件(windows11 风格)绘制。
const QList<WidgetThemeInfo> &widgetThemes()
{
    static const QList<WidgetThemeInfo> themes = {
        { QString(), QString::fromUtf8("默认"), true, true, QString(), QString(), false },
        { QString::fromUtf8("gold"), QString::fromUtf8("暖金"), true, true,
          QString::fromUtf8("qss/widgets-light.qss"), QString::fromUtf8("qss/widgets-dark.qss"), false },
        { QString::fromUtf8("blue"), QString::fromUtf8("海蓝"), true, false,
          QString::fromUtf8("qss/blue-light.qss"), QString(), false },
        { QString::fromUtf8("night"), QString::fromUtf8("暗夜"), false, true,
          QString(), QString::fromUtf8("qss/night-dark.qss"), false },
#ifndef ANDROID
        { QString::fromUtf8("win11"), QString::fromUtf8("Windows"), true, true,
          QString(), QString(), true },
#endif
    };
    return themes;
}

const WidgetThemeInfo *widgetThemeById(const QString &id)
{
    const QList<WidgetThemeInfo> &themes = widgetThemes();
    for (int i = 0; i < themes.size(); i++)
        if (themes[i].id == id)
            return &themes[i];
    return &themes.first();
}

bool widgetThemeIsNative(const QString &id)
{
    const WidgetThemeInfo *info = widgetThemeById(id);
    return info && info->native;
}

void applyWidgetTheme()
{
    // 当前颜色模式:跟随系统时按系统实际亮暗,系统未明确时退回 ColorScheme 的选择。
    int scheme = qBound(0, Config.ColorScheme, 2);
    if (scheme == 0) {
        Qt::ColorScheme cs = QGuiApplication::styleHints()->colorScheme();
        if (cs == Qt::ColorScheme::Dark)
            scheme = 2;
        else if (cs == Qt::ColorScheme::Light)
            scheme = 1;
        else
            scheme = (Config.ColorScheme == 2) ? 2 : 1;
    }

    // 原生主题不加载主题 qss(lightQss/darkQss 为空),样式表只留基础 sanguosha.qss。
    const WidgetThemeInfo *info = widgetThemeById(Config.WidgetTheme);
    QString widgets_file;
    if (info && !info->native) {
        if (scheme == 2)
            widgets_file = info->darkQss;
        else
            widgets_file = info->lightQss;
        // 主题不支持当前颜色模式时,退回它支持的另一个模式(配置对话框已禁止
        // 这种组合,这里只是兜底,避免切系统亮暗时留出空白样式)。
        if (widgets_file.isEmpty())
            widgets_file = (scheme == 2) ? info->lightQss : info->darkQss;
    }

    QString ss = Config.BaseStyleSheet;
    if (!widgets_file.isEmpty()) {
        // 配色 + 尺寸修正拼接:前者只改配色,后者用显式 padding/min-width 复现
        // Fusion 原生 sizeHint,保证启用主题后控件大小与系统默认完全一致。
        const QStringList files = QStringList() << widgets_file << QString::fromUtf8("qss/widgets-size.qss");
        for (int i = 0; i < files.size(); i++) {
            QFile file(files[i]);
            if (file.open(QIODevice::ReadOnly)) {
                QTextStream stream(&file);
                if (!ss.isEmpty())
                    ss += "\n";
                ss += stream.readAll();
            }
        }
    }
    // QWindows11Style 的菜单栏比其它主题(Fusion)高且绘制风格不同,原生主题
    // 用 QSS 复刻 Fusion 菜单栏(背景/条目悬停 + 固定 21px 高度),与其它主题
    // 完全一致;其余控件仍保持 windows11 原生外观。
    if (info && info->native) {
        ss += QString::fromUtf8(
            "\nQMenuBar { background-color: palette(window); min-height: 21px; max-height: 21px; }"
            "\nQMenuBar::item { background: transparent; padding: 0 6px; }"
            "\nQMenuBar::item:selected { background: palette(highlight); color: palette(highlighted-text); }");
    }
    qApp->setStyleSheet(ss);
}

int BenchmarkSeed = 0;

uint qsanRandomSeed()
{
    if (BenchmarkSeed != 0)
        return uint(BenchmarkSeed);
    return uint(QTime(0, 0, 0).secsTo(QTime::currentTime()));
}

static const qreal ViewWidth = 1280 * 0.8;
static const qreal ViewHeight = 800 * 0.8;

//consts
const int Settings::S_SURRENDER_REQUEST_MIN_INTERVAL = 5000;
const int Settings::S_PROGRESS_BAR_UPDATE_INTERVAL = 200;
const int Settings::S_SERVER_TIMEOUT_GRACIOUS_PERIOD = 1000;
const int Settings::S_MOVE_CARD_ANIMATION_DURATION = 600;
const int Settings::S_JUDGE_ANIMATION_DURATION = 1200;
const int Settings::S_JUDGE_LONG_DELAY = 800;

Settings::Settings()
#ifdef Q_OS_WIN32
    : QSettings("config.ini", QSettings::IniFormat),
#elif defined(ANDROID)
    : QSettings(getAndroidConfigPath(), QSettings::IniFormat),
#elif defined(QSAN_IOS)
    // iOS 不用 QSettings 默认的 CFPreferences 后端:文件级全局对象 Settings Config
    // 在 dyld 静态初始化期就构造,此时 QMacSettingsPrivate 调 CFPreferences 同步
    // 在 LiveContainer 等环境下会 CFEqual(NULL) 闪退(main() 都进不去)。改用
    // IniFormat + 本地文件,与 Android 一致 —— 全局构造只打开一个 ini,安全。
    : QSettings(getIOSConfigPath(), QSettings::IniFormat),
#else
    : QSettings("QSanguosha.org", "QSanguosha"),
#endif
    Rect(-ViewWidth / 2, -ViewHeight / 2, ViewWidth, ViewHeight)
{
}

#if defined(ANDROID) || defined(QSAN_IOS)
QString Settings::getIOSConfigPath()
{
    // 可写数据目录下的 config.ini(LiveContainer 沙盒数据目录可写)。
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/config.ini";
}
#endif

#ifdef ANDROID
QString Settings::getAndroidConfigPath()
{
    // Fallback to standard Android path
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/config.ini";
}

void Settings::reinitializeConfigFile()
{
    // Check if we can now find the user's config.ini in the correct working directory
    QString userConfig = "config.ini";

    if (QFile::exists(userConfig)) {
        // Create a new QSettings object with the user's config
        QSettings userSettings(userConfig, QSettings::IniFormat);

        // Copy all values from the user settings to this object
        for (const QString &key : userSettings.allKeys())
            setValue(key, userSettings.value(key));

        // Force sync to ensure values are saved
        sync();
    }
}
#endif

void Settings::init()
{
#ifdef ANDROID
    // First, try to reinitialize with the correct config file
    reinitializeConfigFile();
#endif
    lua_State *lua = Sanguosha->getLuaState();
    if (!qApp->arguments().contains("-server") && !qApp->arguments().contains("-selftest")) {
        // 加载 font/simli.ttf(隶书)作为武将名、按钮等的艺术字体。
        // Android 上也注册 —— 但 AppFont/UIFont 必须用含中文字形的系统字体
        // (Noto Sans CJK),否则 Qt 渲染中文时 fallback 到唯一注册的 simli,
        // 导致所有界面文字变隶书(见下方 AppFont 分支)。
        QString font_path = value("DefaultFontPath", "font/simli.ttf").toString();
        int font_id = QFontDatabase::addApplicationFont(VFS::resolveOrSelf(font_path));
        if (font_id != -1) {
            QString font_family = QFontDatabase::applicationFontFamilies(font_id).first();
            BigFont.setFamily(font_family);
            SmallFont.setFamily(font_family);
            TinyFont.setFamily(font_family);
        } else
            qWarning("%s", qPrintable(tr("Font file %1 could not be loaded!").arg(font_path)));

		BigFont.setPixelSize(GetConfigFromLuaState(lua, "big_font").toInt());
        SmallFont.setPixelSize(GetConfigFromLuaState(lua, "small_font").toInt());
        TinyFont.setPixelSize(GetConfigFromLuaState(lua, "tiny_font").toInt());

        SmallFont.setWeight(QFont::Bold);

        AppFont = value("AppFont", QGuiApplication::font()).value<QFont>();
#ifdef ANDROID
        // Android:UI 默认字体必须选「含中文字形」的系统字体。系统默认
        // (Roboto) 不含 CJK,Qt 渲染中文会 fallback 到唯一注册的应用字体
        // simli.ttf(隶书),导致所有界面文字变隶书。Noto Sans CJK 是 Android
        // 内置的中文字体,自带字形,设给 AppFont/UIFont 后中文不再 fallback。
        QString ui_family = QGuiApplication::font().family();
        foreach (const QString &f, QFontDatabase::families()) {
            if (f.contains("Noto Sans CJK") || f.contains("Noto Serif CJK")
                    || f.contains("Droid Sans Fallback")) {
                ui_family = f;
                break;
            }
        }
        AppFont.setFamily(ui_family);
        UIFont = value("UIFont", QGuiApplication::font()).value<QFont>();
        UIFont.setFamily(ui_family);
        if (UIFont.pointSizeF() > 0)
            UIFont.setPointSizeF(UIFont.pointSizeF() - 2);
        else if (UIFont.pixelSize() > 0)
            UIFont.setPixelSize(qMax(1, UIFont.pixelSize() - 3));
#else
        // 应用全局默认字体用微软雅黑:摸牌堆信息、计时器、玩家标记、对话框、菜单栏等
        // 凡是没单独指定字体的控件/图元都统一成微软雅黑。显式指定字体的(武将名隶书、
        // 提示框楷体、日志框 UIFont 等)不受影响。
        AppFont.setFamily("Microsoft YaHei");
        UIFont = value("UIFont", QGuiApplication::font()).value<QFont>();
        // UI 正文(右侧日志框、气泡聊天等 QTextEdit 类控件)统一用微软雅黑,
        // 与皮肤 JSON 里的 UI 正文字体一致;字号在配置值基础上调小 2pt。
        UIFont.setFamily("Microsoft YaHei");
        if (UIFont.pointSizeF() > 0)
            UIFont.setPointSizeF(UIFont.pointSizeF() - 2);
        else if (UIFont.pixelSize() > 0)
            UIFont.setPixelSize(qMax(1, UIFont.pixelSize() - 3));
#endif
        TextEditColor = QColor(value("TextEditColor", "white").toString());
    }

    CountDownSeconds = value("CountDownSeconds", 3).toInt();
    GameMode = value("GameMode", "02p").toString();

    // 选包勾选状态以「启用包白名单」(EnabledPackages)持久化。运行时仍维护
    // BanPackages(禁用包)供引擎/房间/Lua/联机等约 80 处读取,由白名单反推。
    // 设计见 docs/specs/2026-05-17-enabled-packages-whitelist-design.md。
    //
    // 反推用的「可选包全集」:全部已注册包,排除剧情模式包与模式专属包
    // —— 与选包页 createPackageTab() 跳过的口径一致(这些包由游戏模式决定)。
    QStringList banUniverse;
    foreach (const Package *pkg, Sanguosha->getPackages()) {
        if (pkg->inherits("Scenario")
                || packageGroupOf(pkg->objectName()) == PackageGroup::SpecialPlay)
            continue;
        banUniverse << pkg->objectName();
    }

    EnabledPackages.clear();
    if (contains("EnabledPackages")) {
        // B 版用户:直接读白名单。
        EnabledPackages = value("EnabledPackages").toStringList();
    } else if (contains("BanPackages")) {
        // 老用户:把旧黑名单一次性迁移成等价白名单,勾选体验不变。
        QStringList legacyBan = value("BanPackages").toStringList();
        foreach (const QString &name, banUniverse) {
            if (!legacyBan.contains(name))
                EnabledPackages << name;
        }
        setValue("EnabledPackages", EnabledPackages);
        remove("BanPackages");
    } else {
        // 全新用户:默认只启用一小撮基础包(标准 + 风火林山 + 一将2011/2012
        // 武将,标准 / EX / 军争卡牌)。
        static const char *const defaultEnabled[] = {
            "standard", "wind", "fire", "thicket", "mountain",
            "YJCM", "YJCM2012",
            "standard_cards", "standard_ex_cards", "maneuvering"
        };
        const int count = sizeof(defaultEnabled) / sizeof(defaultEnabled[0]);
        for (int i = 0; i < count; i++)
            EnabledPackages << QString::fromUtf8(defaultEnabled[i]);
        setValue("EnabledPackages", EnabledPackages);
    }

    // 反推运行时禁用包列表。
    BanPackages.clear();
    foreach (const QString &name, banUniverse) {
        if (!EnabledPackages.contains(name))
            BanPackages << name;
    }

    // 特殊玩法 / 剧情模式包不在 banUniverse(选包页不给它们复选框,启用与否
    // 由游戏模式决定)。普通模式下须一律禁掉,否则其武将与卡牌会漏进选将 /
    // 选卡。特殊模式自有剧本逻辑与模式专属禁将表(Banlist/Doudizhu 等),
    // 不受此处影响。
    foreach (const Package *pkg, Sanguosha->getPackages()) {
        if ((pkg->inherits("Scenario")
                || packageGroupOf(pkg->objectName()) == PackageGroup::SpecialPlay)
                && !BanPackages.contains(pkg->objectName()))
            BanPackages << pkg->objectName();
    }

    RandomSeat = value("RandomSeat", true).toBool();
    EnableCheat = value("EnableCheat", false).toBool();
    FreeChoose = EnableCheat && value("FreeChoose", false).toBool();
    ForbidSIMC = value("ForbidSIMC", false).toBool();
    DisableChat = value("DisableChat", false).toBool();
    FreeAssignSelf = EnableCheat && value("FreeAssignSelf", false).toBool();
    Enable2ndGeneral = value("Enable2ndGeneral", false).toBool();
    EnableSame = value("EnableSame", false).toBool();
    EnableBasara = value("EnableBasara", false).toBool();
    EnableHegemony = value("EnableHegemony", false).toBool();
    MaxHpScheme = value("MaxHpScheme", 0).toInt();
    Scheme0Subtraction = value("Scheme0Subtraction", 3).toInt();
    PreventAwakenBelow3 = value("PreventAwakenBelow3", false).toBool();
    HalfHpHandCompensation = value("HalfHpHandCompensation", true).toBool();
    Address = value("Address", "").toString();
    EnableAI = value("EnableAI", true).toBool();
    OriginAIDelay = value("OriginAIDelay", 1000).toInt();
    AlterAIDelayAD = value("AlterAIDelayAD", false).toBool();
    AIDelayAD = value("AIDelayAD", 0).toInt();
    SurrenderAtDeath = value("SurrenderAtDeath", false).toBool();
    SkipInvalidAsk = value("SkipInvalidAsk", false).toBool();
    EnableLuckCard = value("EnableLuckCard", false).toBool();
    ServerPort = value("ServerPort", 9527u).toUInt();
    DisableLua = value("DisableLua", false).toBool();
    AddGodGeneral = value("AddGodGeneral", true).toBool();
    GeneralVersionDedup = value("GeneralVersionDedup", false).toBool();

#ifdef Q_OS_WIN32
    UserName = value("UserName", qgetenv("USERNAME")).toString();
#else
    UserName = value("USERNAME", qgetenv("USER")).toString();
#endif

    if (UserName == "Admin" || UserName == "Administrator")
        UserName = tr("Sanguosha-fans");
    ServerName = value("ServerName", tr("%1's server").arg(UserName)).toString();

    HostAddress = value("HostAddress", "127.0.0.1").toString();
    UserAvatar = value("UserAvatar", "shencaocao").toString();
    HistoryIPs = value("HistoryIPs").toStringList();
    DetectorPort = value("DetectorPort", 9526u).toUInt();
    MaxCards = value("MaxCards", 15).toInt();

    EnableHotKey = value("EnableHotKey", true).toBool();
    NeverNullifyMyTrick = value("NeverNullifyMyTrick", true).toBool();
    EnableMinimizeDialog = value("EnableMinimizeDialog", false).toBool();
    EnableAutoTarget = value("EnableAutoTarget", true).toBool();
    EnableIntellectualSelection = value("EnableIntellectualSelection", true).toBool();
    EnableDoubleClick = value("EnableDoubleClick", false).toBool();
    EnableSuperDrag = value("EnableSuperDrag", false).toBool();
    EnableAutoBackgroundChange = value("EnableAutoBackgroundChange", true).toBool();
    NullificationCountDown = value("NullificationCountDown", 8).toInt();
    OperationTimeout = value("OperationTimeout", 15).toInt();
    OperationNoLimit = value("OperationNoLimit", false).toBool();
    EnableEffects = value("EnableEffects", true).toBool();
    EnableLastWord = value("EnableLastWord", true).toBool();
    EnableBgMusic = value("EnableBgMusic", true).toBool();
    EnableCardDescription = value("EnableCardDescription", true).toBool();
    BGMVolume = value("BGMVolume", 1.0f).toFloat();
    EffectVolume = value("EffectVolume", 1.0f).toFloat();
    FrontBGMVolume = value("FrontBGMVolume", 1.0f).toFloat();

    BackgroundImage = value("BackgroundImage", "image/system/backdrop/new-version.jpg").toString();

    BubbleChatBoxKeepTime = value("BubbleChatboxKeepTime", 2000).toInt();

    LogFilesToKeep = value("LogFilesToKeep", 10).toInt();
    EnableFPSDisplay = value("EnableFPSDisplay", false).toBool();
    LongPressDelay = value("LongPressDelay", 500).toInt();
    ColorScheme = value("ColorScheme", 0).toInt();
    Language = value("Language", "zh_CN").toString();
    // 旧版 WidgetTheme 曾以 0/1/2/3 整数保存,已改为主题 id 字符串;旧值查不到主题,
    // widgetThemeById 会退回默认主题,安全。
    WidgetTheme = value("WidgetTheme").toString();


    //hulao_ban = GetConfigFromLuaState(lua, "hulao_ban").toStringList();
    //xmode_ban = GetConfigFromLuaState(lua, "xmode_ban").toStringList();

    if (value("Banlist/Roles").toStringList().isEmpty()) {
        setValue("Banlist/Roles", GetConfigFromLuaState(lua, "roles_ban").toStringList());
    }

    if (value("Banlist/1v1").toStringList().isEmpty()) {
        setValue("Banlist/1v1", GetConfigFromLuaState(lua, "kof_ban").toStringList());
    }

    if (value("Banlist/Doudizhu").toStringList().isEmpty()) {
        setValue("Banlist/Doudizhu", GetConfigFromLuaState(lua, "doudizhu_ban").toStringList());
    }

    if (value("Banlist/Happy2v2").toStringList().isEmpty()) {
        setValue("Banlist/Happy2v2", GetConfigFromLuaState(lua, "happy2v2_ban").toStringList());
    }

    if (value("Banlist/BossMode").toStringList().isEmpty()) {
        setValue("Banlist/BossMode", GetConfigFromLuaState(lua, "bossmode_ban").toStringList());
    }

    if (value("Banlist/05_ol").toStringList().isEmpty()) {
        setValue("Banlist/05_ol", GetConfigFromLuaState(lua, "god_ban").toStringList());
    }

    if (value("Banlist/06_ol").toStringList().isEmpty()) {
        setValue("Banlist/06_ol", GetConfigFromLuaState(lua, "god_ban").toStringList());
    }

    QStringList basara_ban = value("Banlist/Basara").toStringList();
    if (basara_ban.isEmpty()) {
		basara_ban = GetConfigFromLuaState(lua, "basara_ban").toStringList();
        setValue("Banlist/Basara", basara_ban);
    }

    if (value("Banlist/Hegemony").toStringList().isEmpty()) {
		basara_ban << GetConfigFromLuaState(lua, "hegemony_ban").toStringList();
		foreach (QString general, Sanguosha->getLimitedGeneralNames()) {
			if (!basara_ban.contains(general)&&Sanguosha->getGeneral(general)->getKingdom() == "god")
				basara_ban << general;
		}
		setValue("Banlist/Hegemony", basara_ban);
    }

    if (value("Banlist/Pairs").toStringList().isEmpty()) {
        setValue("Banlist/Pairs", GetConfigFromLuaState(lua, "pairs_ban").toStringList());
    }

    /*basara_ban = value("ForbidPackages").toStringList();
    if (basara_ban.isEmpty()) {
        basara_ban << "New3v3Card" << "New3v3_2013Card" << "New1v1Card" << "BossMode" << "JianGeDefense" << "test";
        setValue("ForbidPackages", basara_ban);
    }*/

    BossGenerals = GetConfigFromLuaState(lua, "bossmode_default_boss").toStringList();
    BossLevel = BossGenerals.length();
    BossEndlessSkills = GetConfigFromLuaState(lua, "bossmode_endless_skills").toStringList();

    QVariantMap jiange_defense_kingdoms = GetConfigFromLuaState(lua, "jiange_defense_kingdoms").toMap();
    foreach(QString key, jiange_defense_kingdoms.keys())
        JianGeDefenseKingdoms[key] = jiange_defense_kingdoms[key].toString();
    QVariantMap jiange_defense_machine = GetConfigFromLuaState(lua, "jiange_defense_machine").toMap();
    foreach(QString key, jiange_defense_machine.keys())
        JianGeDefenseMachine[key] = jiange_defense_machine[key].toString().split("+");
    QVariantMap jiange_defense_soul = GetConfigFromLuaState(lua, "jiange_defense_soul").toMap();
    foreach(QString key, jiange_defense_soul.keys())
        JianGeDefenseSoul[key] = jiange_defense_soul[key].toString().split("+");

    QMap<QString, int> exp_skill_map;
    foreach (QString skill, GetConfigFromLuaState(lua, "bossmode_exp_skills").toStringList()) {
        basara_ban = skill.split(":");
		exp_skill_map.insert(basara_ban.first(), basara_ban.last().toInt());
    }
    BossExpSkills = exp_skill_map;

    stashGameConfigForCrash();
}

QByteArray buildGameConfigSummary()
{
    auto onOff = [](bool b) { return b ? "开" : "关"; };

    QStringList lines;

    // 不在这里打「游戏模式」:Config.GameMode 是 Settings 启动时的默认值,
    // 与玩家在 ServerDialog 实际开局选的模式可能不一致,反而误导。
    // 真正的对局模式打在每个 Room 创建/开局日志的 mode= 段。

    // 服务器基本信息
    lines << QString("服务器: 名称='%1'  端口=%2  倒计时=%3 秒  无懈倒计时=%4 秒")
        .arg(Config.ServerName)
        .arg(Config.ServerPort)
        .arg(Config.CountDownSeconds)
        .arg(Config.NullificationCountDown);

    // 核心玩法开关(国战/暗将/双将/同将一行)
    lines << QString("玩法: 双将=%1  暗将=%2  国战=%3  同将=%4")
        .arg(onOff(Config.Enable2ndGeneral),
             onOff(Config.EnableBasara),
             onOff(Config.EnableHegemony),
             onOff(Config.EnableSame));

    // 双将体力上限方案(仅双将/国战相关):紧跟在玩法一行,便于核对
    if (Config.Enable2ndGeneral) {
        QString schemeDesc;
        switch (Config.MaxHpScheme) {
        case 0: schemeDesc = QString("总和-%1 [0]").arg(Config.Scheme0Subtraction); break;
        case 1: schemeDesc = "取较小 [1]"; break;
        case 2: schemeDesc = "取较大 [2]"; break;
        case 3:
            schemeDesc = QString("平均向下取整 [3]  半血补偿=%1")
                .arg(onOff(Config.HalfHpHandCompensation));
            break;
        default: schemeDesc = QString("未知 [%1]").arg(Config.MaxHpScheme);
        }
        lines << QString("双将体力上限: %1").arg(schemeDesc);
    }

    // 选将/座位/作弊一类
    lines << QString("选将/作弊: 随机座位=%1  自由选将=%2  自分配身份=%3  作弊=%4")
        .arg(onOff(Config.RandomSeat),
             onOff(Config.FreeChoose),
             onOff(Config.FreeAssignSelf),
             onOff(Config.EnableCheat));

    // 防作弊/对局规则
    lines << QString("规则: 禁同 IP 多开=%1  禁聊天=%2  防觉醒<3=%3  阵亡前确认投降=%4  欢乐卡=%5")
        .arg(onOff(Config.ForbidSIMC),
             onOff(Config.DisableChat),
             onOff(Config.PreventAwakenBelow3),
             onOff(Config.SurrenderAtDeath),
             onOff(Config.EnableLuckCard));

    // 武将池开关
    lines << QString("武将池: 加神将=%1  同名武将去重=%2")
        .arg(onOff(Config.AddGodGeneral),
             onOff(Config.GeneralVersionDedup));

    // AI / Lua
    lines << QString("AI: 启用=%1  禁 Lua=%2  出牌延迟=%3 ms  阵亡后延迟覆写=%4(%5 ms)")
        .arg(onOff(Config.EnableAI),
             onOff(Config.DisableLua),
             QString::number(Config.OriginAIDelay),
             onOff(Config.AlterAIDelayAD),
             QString::number(Config.AIDelayAD));

    // 操作时限
    lines << QString("操作: 不限时=%1  超时=%2 秒")
        .arg(onOff(Config.OperationNoLimit)).arg(Config.OperationTimeout);

    // 启用扩展包 —— 中文翻译版。翻译缺失退回 objectName;若多个包翻译撞名
    // (标准版 = StandardPackage 与 StandardCardPackage 都翻成「标准版」),
    // 撞名的几条后面带上 objectName 区分,避免列表里看到两个一模一样的字。
    QMap<QString, int> cnCount;     // 翻译 -> 出现次数
    QList<QPair<QString, QString>> pairs;  // (objectName, 中文翻译或原名)
    foreach (const QString &name, Config.EnabledPackages) {
        QString cn = Sanguosha->translate(name);
        if (cn.isEmpty() || cn == name)
            cn = name;
        pairs.append(qMakePair(name, cn));
        ++cnCount[cn];
    }
    QStringList pkgs;
    for (int i = 0; i < pairs.size(); ++i) {
        const QString &name = pairs[i].first;
        const QString &cn = pairs[i].second;
        if (cn != name && cnCount.value(cn) > 1)
            pkgs << QString("%1(%2)").arg(cn, name);
        else
            pkgs << cn;
    }
    lines << QString("启用扩展包(%1):").arg(pkgs.size());

    // 软换行:大约 80 列一行,行首两空格缩进
    QString cur = "  ";
    foreach (const QString &p, pkgs) {
        if (cur.length() > 2 && cur.length() + p.length() + 2 > 80) {
            lines << cur;
            cur = "  ";
        }
        if (cur.length() > 2) cur += ", ";
        cur += p;
    }
    if (cur.length() > 2) lines << cur;

    return lines.join("\r\n").toUtf8();
}

void stashGameConfigForCrash()
{
    QByteArray ba = buildGameConfigSummary();
    CrashHandler::setGameConfig(ba.constData());
}

