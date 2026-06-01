#ifndef AIDEBUGPANEL_H
#define AIDEBUGPANEL_H

#include <QWidget>

class QLabel;
class QPushButton;

// LuaAI 调试器:断点命中时浮现的小面板(信息文本 + 步进/跑完回合/关闭断点三按钮)。
// 作为 main_window 的子控件浮层。
class AIDebugPanel : public QWidget
{
	Q_OBJECT
public:
	explicit AIDebugPanel(QWidget *parent = nullptr);
	void showBreak(const QString &info);   // 显示断点信息并浮现
	void hidePanel();

signals:
	void step();         // 步进
	void runTurn();      // 跑完此 AI 回合
	void disableBreak(); // 关闭断点

private:
	QLabel *m_info;
	QPushButton *m_stepBtn, *m_runTurnBtn, *m_disableBtn;
};

#endif
