#include "aidebugpanel.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>

AIDebugPanel::AIDebugPanel(QWidget *parent) : QWidget(parent)
{
	setWindowFlags(Qt::FramelessWindowHint | Qt::Tool);
	setAttribute(Qt::WA_ShowWithoutActivating);   // 浮现不抢焦点
	setStyleSheet("background:rgba(20,20,20,220); color:#eee; border:1px solid #888;");

	QVBoxLayout *v = new QVBoxLayout(this);
	m_info = new QLabel(this);
	m_info->setWordWrap(true);
	m_info->setMinimumWidth(320);
	m_info->setTextInteractionFlags(Qt::TextSelectableByMouse);
	v->addWidget(m_info);

	QHBoxLayout *h = new QHBoxLayout;
	m_stepBtn = new QPushButton(tr("Step"), this);
	m_runTurnBtn = new QPushButton(tr("Run this turn"), this);
	m_disableBtn = new QPushButton(tr("Disable breakpoint"), this);
	h->addWidget(m_stepBtn);
	h->addWidget(m_runTurnBtn);
	h->addWidget(m_disableBtn);
	v->addLayout(h);

	connect(m_stepBtn, &QPushButton::clicked, this, &AIDebugPanel::step);
	connect(m_runTurnBtn, &QPushButton::clicked, this, &AIDebugPanel::runTurn);
	connect(m_disableBtn, &QPushButton::clicked, this, &AIDebugPanel::disableBreak);

	hide();
}

void AIDebugPanel::showBreak(const QString &info)
{
	m_info->setText(info);
	adjustSize();
	if (parentWidget())
		move(parentWidget()->width() - width() - 30, 120);
	show();
	raise();
}

void AIDebugPanel::hidePanel()
{
	hide();
}
