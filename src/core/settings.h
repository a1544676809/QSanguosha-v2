#ifndef _SETTINGS_H
#define _SETTINGS_H

//#include "protocol.h"

class Settings : public QSettings
{
    Q_OBJECT

public:
    explicit Settings();
    void init();
#ifdef ANDROID
    void reinitializeConfigFile();
#endif

#if defined(ANDROID) || defined(QSAN_IOS)
private:
    static QString getAndroidConfigPath();
    static QString getIOSConfigPath();
public:
#endif

    const QRectF Rect;
    QFont BigFont;
    QFont SmallFont;
    QFont TinyFont;

    QFont AppFont;
    QFont UIFont;
    QColor TextEditColor;

    // server side
    QString ServerName;
    int CountDownSeconds;
    int NullificationCountDown;
    bool EnableMinimizeDialog;
    QString GameMode;
    QStringList EnabledPackages;  // 选包页勾选的「启用包白名单」,持久化用
    QStringList BanPackages;      // 运行时「禁用包」,由白名单反推,不直接存盘
    bool RandomSeat;
    bool EnableCheat;
    bool FreeChoose;
    bool ForbidSIMC;
    bool DisableChat;
    bool FreeAssignSelf;
    bool Enable2ndGeneral;
    bool EnableSame;
    bool EnableBasara;
    bool EnableHegemony;
    int MaxHpScheme;
    int Scheme0Subtraction;
    bool PreventAwakenBelow3;
    // 平均血方案(MaxHpScheme==3,双将/国战常用)下的"半血补偿":
    // 主+副血量和为奇数时,max_hp 向下取整(丢半血),手牌上限 +1 作为补偿。
    // 仅方案 3 生效,默认开。
    bool HalfHpHandCompensation;
    QString Address;
    bool EnableAI;
    int AIDelay;
    int OriginAIDelay;
    bool AlterAIDelayAD;
    int AIDelayAD;
    bool SurrenderAtDeath;
    bool SkipInvalidAsk;
    bool EnableLuckCard;
    ushort ServerPort;
    bool DisableLua;
    bool AddGodGeneral;
    bool GeneralVersionDedup;

    QStringList BossGenerals;
    int BossLevel;
    QStringList BossEndlessSkills;
    QMap<QString, int> BossExpSkills;

    QMap<QString, QString> JianGeDefenseKingdoms;
    QMap<QString, QStringList> JianGeDefenseMachine;
    QMap<QString, QStringList> JianGeDefenseSoul;

    // client side
    QString HostAddress;
    QString UserName;
    QString UserAvatar;
    QStringList HistoryIPs;
    ushort DetectorPort;
    int MaxCards;

    bool EnableHotKey;
    bool NeverNullifyMyTrick;
    bool EnableAutoTarget;
    bool EnableIntellectualSelection;
    bool EnableDoubleClick;
    bool EnableSuperDrag;
    bool EnableAutoBackgroundChange;
    int OperationTimeout;
    bool OperationNoLimit;
    bool EnableEffects;
    bool EnableLastWord;
    bool EnableBgMusic;
    float BGMVolume, EffectVolume, FrontBGMVolume;
    bool EnableCardDescription;
    bool BossModeExp;

    QString BackgroundImage;
    int BubbleChatBoxKeepTime;

    // 是否在主视图右上角显示 FPS 浮窗(配置-游戏开关,默认关)。
    bool EnableFPSDisplay;

    // 主题:0=跟随系统,1=亮色,2=暗色。值即 Qt::ColorScheme 枚举值。
    int ColorScheme;

    // UI 语言:"zh_CN" 加载中文本地化;"en" 用英文源文本。
    // 只影响走 tr() 的控件文字;技能/卡牌名等数据层不受影响。
    QString Language;

    // 服务端日志保留份数(logs/server-*.log),超出则删最老的几份。
    // 0 或负值表示不轮转、无限保留。
    int LogFilesToKeep;

    // consts
    static const int S_SURRENDER_REQUEST_MIN_INTERVAL;
    static const int S_PROGRESS_BAR_UPDATE_INTERVAL;
    static const int S_SERVER_TIMEOUT_GRACIOUS_PERIOD;
    static const int S_MOVE_CARD_ANIMATION_DURATION;
    static const int S_JUDGE_ANIMATION_DURATION;
    static const int S_JUDGE_LONG_DELAY;
#ifdef ANDROID
private:
    static QString getAndroidConfigPath();
#endif
};

extern Settings Config;

// 切换/初始化应用主题:
//   1) 调 styleHints->setColorScheme(scheme)
//   2) 重设 Fusion style 触发全局 unpolish/polish,所有 widget 用新方案重画
//   3) 暗色下把文字色从纯白柔化到中灰,避免高对比刺眼;其它方案不动 palette
// scheme: 0=跟随系统,1=亮色,2=暗色 (同 Qt::ColorScheme 枚举值)
void applyColorScheme(int scheme);

// 把当前 Config 状态格式化成 UTF-8 配置摘要,供 CrashHandler::setGameConfig
// 暂存。包含游戏模式、双将/暗将/国战/同将开关、AI 延迟、操作不限时、
// 启用扩展包翻译版列表。Settings::init() 末尾、ServerDialog::config()
// 确定后各调一次 stashGameConfigForCrash(),使崩溃/卡死上报始终带最新配置。
QByteArray buildGameConfigSummary();
void stashGameConfigForCrash();

// 基准测试:固定随机种子。0 = 关闭(走时间播种,正常游戏行为不变)。
extern int BenchmarkSeed;
// 返回当前应使用的随机种子:基准模式下为固定 BenchmarkSeed,否则为时间派生值。
uint qsanRandomSeed();

#endif