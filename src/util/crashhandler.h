#ifndef QSG_CRASHHANDLER_H
#define QSG_CRASHHANDLER_H

// 崩溃报告器对外接口。实现仅在 Windows + 定义了 QSG_CRASH_HANDLER 时生效;
// 其他构建下所有函数为空实现(见 crashhandler.cpp),调用方无需加条件编译。
namespace CrashHandler {

// 在 main() 中尽早调用一次:安装三类崩溃捕获器并缓存环境信息。
void install();

// 由 main() 在 Engine 构造后调用,登记游戏版本号 —— install() 阶段
// Engine 尚未就绪拿不到版本号,只能稍后补登记。内部会拷贝字符串。
void setVersion(const char *version);

// 由 main() 在 qApp->exec() 返回后调用,标记进程进入正常关闭流程。
// 此后退出清理阶段(Lua 关闭、__gc 终结器经 SWIG 回调 C++ 析构等)抛出的
// 崩溃不再上报 —— 玩家已主动退出,这类崩溃无损失、非游戏内闪退。
void beginShutdown();

// 由 Recorder 调用,登记当前对局录像文件的绝对路径(宽字符)。
// 传 nullptr 清除登记(对局结束/不在对局中)。内部会拷贝字符串。
void setLiveRecordPath(const wchar_t *path);

// 游戏阶段(粗粒度)—— 崩溃摘要据此说明玩家当时在做什么。
enum GamePhase {
    PhaseLobby = 0,            // 大厅 / 未开局
    PhasePlaying = 1,          // 对局中,玩家存活
    PhaseDeadFastForward = 2,  // 对局中,玩家已阵亡(AI 接管,快进)
    PhaseReplay = 3            // 录像回放
};

// 由 UI 在游戏阶段变化时调用,登记当前阶段。
void setGamePhase(GamePhase phase);

// 由主窗口在 resize/move 时调用,登记崩溃那一刻的窗口位置/大小/所在屏幕。
// screenName 为屏幕设备名(如 \\.\DISPLAY1),可为 nullptr。内部只存格式化结果。
void setWindowState(int x, int y, int w, int h, const wchar_t *screenName);

// 触发一次指定类型的崩溃,仅供 -crashtest 验证使用。
// type: "av"=访问违例 "abort"=abort() "throw"=未捕获异常
void selfTest(const char *type);

} // namespace CrashHandler

#endif // QSG_CRASHHANDLER_H
