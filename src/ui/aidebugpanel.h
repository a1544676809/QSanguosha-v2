#ifndef AIDEBUGPANEL_H
#define AIDEBUGPANEL_H

#include <QWidget>

class QLabel;
class QPushButton;
class QCloseEvent;

// LuaAI 调试器:断点命中时浮现的独立窗口(带标题栏、可自由拖动),顶部三按钮
// 步进/跑完回合/暂停断点 + 下方信息文本。窗口位置一经拖动便记住,后续断点不再跳回。
// 「暂停断点」只是停手、随时可恢复;标题栏右上角的关闭按钮 = 彻底关闭整个断点功能。
class AIDebugPanel : public QWidget
{
	Q_OBJECT
public:
	explicit AIDebugPanel(QWidget *parent = nullptr);
	void showBreak(const QString &info);   // 断点命中:显示信息,启用步进按钮
	void setRunning();                     // 断点之间:常驻「运行中」,禁用步进,暂停按钮显「暂停断点」
	void setPaused();                      // 已暂停:禁用步进,暂停按钮显「恢复断点」,随时可恢复
	void hidePanel();

signals:
	void step();         // 步进
	void runTurn();      // 跑完此 AI 回合
	void pauseResume();  // 暂停/恢复断点(面板内按钮,不下线功能)
	void fullyClose();   // 彻底关闭整个断点功能(标题栏右上角关闭按钮)

protected:
	void closeEvent(QCloseEvent *e) override;   // 右上角关闭 → 发 fullyClose

private:
	void placeAndShow();   // 首次落位 + 显示/置顶(showBreak/setRunning/setPaused 共用)
	QLabel *m_info;
	QPushButton *m_stepBtn, *m_runTurnBtn, *m_pauseBtn;
	bool m_placed = false;   // 是否已落过初始位置(之后保留用户拖动后的位置)
};

#endif
