#include "aidebugpanel.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QCloseEvent>

AIDebugPanel::AIDebugPanel(QWidget *parent) : QWidget(parent)
{
	// 独立工具窗口:带标题栏 + 右上角关闭按钮、可自由拖动,始终浮于游戏窗口之上。
	setWindowFlags(Qt::Tool | Qt::WindowTitleHint | Qt::WindowCloseButtonHint
	               | Qt::CustomizeWindowHint | Qt::WindowStaysOnTopHint);
	setWindowTitle(tr("AI Breakpoint Debugging"));
	setAttribute(Qt::WA_ShowWithoutActivating);   // 浮现不抢焦点
	setStyleSheet("QWidget{background:rgba(20,20,20,235); color:#eee;}"
	              "QPushButton{background:#333; border:1px solid #777; padding:4px 8px;}"
	              "QPushButton:hover{background:#444;}");

	QVBoxLayout *v = new QVBoxLayout(this);

	// 三按钮放最顶:位置固定,不随下方信息文本长短而上下浮动。
	QHBoxLayout *h = new QHBoxLayout;
	m_stepBtn = new QPushButton(tr("Step"), this);
	m_runTurnBtn = new QPushButton(tr("Run this turn"), this);
	m_pauseBtn = new QPushButton(tr("Pause breakpoints"), this);
	h->addWidget(m_stepBtn);
	h->addWidget(m_runTurnBtn);
	h->addWidget(m_pauseBtn);
	v->addLayout(h);

	m_info = new QLabel(this);
	m_info->setWordWrap(true);
	m_info->setMinimumWidth(320);
	m_info->setTextInteractionFlags(Qt::TextSelectableByMouse);
	v->addWidget(m_info);

	connect(m_stepBtn, &QPushButton::clicked, this, &AIDebugPanel::step);
	connect(m_runTurnBtn, &QPushButton::clicked, this, &AIDebugPanel::runTurn);
	connect(m_pauseBtn, &QPushButton::clicked, this, &AIDebugPanel::pauseResume);

	hide();
}

void AIDebugPanel::showBreak(const QString &info)
{
	m_info->setText(info);
	m_stepBtn->setEnabled(true);
	m_runTurnBtn->setEnabled(true);
	m_pauseBtn->setText(tr("Pause breakpoints"));
	placeAndShow();
}

void AIDebugPanel::setRunning()
{
	// 断点之间常驻显示;禁用步进/跑完回合,避免误点把信号留给下一个断点(造成跳停)。
	m_info->setText(tr("(Running, waiting for next AI decision...)"));
	m_stepBtn->setEnabled(false);
	m_runTurnBtn->setEnabled(false);
	m_pauseBtn->setText(tr("Pause breakpoints"));
	placeAndShow();
}

void AIDebugPanel::setPaused()
{
	// 已暂停:AI 自由跑、不再命中断点,但面板与功能仍在,点「恢复断点」即可重新单步。
	m_info->setText(tr("(Paused - click Resume breakpoints to continue stepping)"));
	m_stepBtn->setEnabled(false);
	m_runTurnBtn->setEnabled(false);
	m_pauseBtn->setText(tr("Resume breakpoints"));
	placeAndShow();
}

void AIDebugPanel::closeEvent(QCloseEvent *e)
{
	// 标题栏右上角关闭 = 彻底关闭整个断点功能(交由 RoomScene 取消菜单勾选 + 收面板)。
	emit fullyClose();
	e->accept();
}

void AIDebugPanel::placeAndShow()
{
	adjustSize();
	// 只在第一次落初始位置(贴游戏窗口右上角);之后保留用户拖动后的位置。
	if (!m_placed) {
		if (parentWidget()) {
			QPoint tr = parentWidget()->mapToGlobal(QPoint(parentWidget()->width(), 0));
			move(tr.x() - width() - 30, tr.y() + 120);
		}
		m_placed = true;
	}
	if (!isVisible()) show();
	raise();
}

void AIDebugPanel::hidePanel()
{
	hide();
}
