#include "collapsible-section.h"

#include <QToolButton>
#include <QCheckBox>
#include <QPushButton>
#include <QGridLayout>
#include <QVBoxLayout>
#include <QHBoxLayout>

namespace {
    const int kColumns = 5;
}

CollapsibleSection::CollapsibleSection(const QString &title, QWidget *parent)
    : QWidget(parent), m_title(title)
{
    m_header = new QToolButton;
    m_header->setText(title);
    m_header->setCheckable(true);
    m_header->setChecked(true);
    m_header->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_header->setArrowType(Qt::DownArrow);
    m_header->setAutoRaise(true);

    QPushButton *selectAllButton = new QPushButton(QString::fromUtf8("全选"));
    QPushButton *deselectAllButton = new QPushButton(QString::fromUtf8("全不选"));
    QPushButton *reverseButton = new QPushButton(QString::fromUtf8("反选"));
    // 三个操作按钮固定宽度,贴标题栏右侧;标题在左,中间留白。
    selectAllButton->setFixedWidth(96);
    deselectAllButton->setFixedWidth(96);
    reverseButton->setFixedWidth(96);

    QHBoxLayout *headerLayout = new QHBoxLayout;
    headerLayout->setContentsMargins(0, 0, 0, 0);
    headerLayout->addWidget(m_header);
    headerLayout->addStretch();
    headerLayout->addWidget(selectAllButton);
    headerLayout->addWidget(deselectAllButton);
    headerLayout->addWidget(reverseButton);

    m_grid = new QGridLayout;
    m_content = new QWidget;
    m_content->setLayout(m_grid);

    QVBoxLayout *mainLayout = new QVBoxLayout;
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->addLayout(headerLayout);
    mainLayout->addWidget(m_content);
    setLayout(mainLayout);

    connect(m_header, &QToolButton::toggled, this, &CollapsibleSection::onToggled);
    connect(selectAllButton, &QPushButton::clicked, this, &CollapsibleSection::selectAll);
    connect(deselectAllButton, &QPushButton::clicked, this, &CollapsibleSection::deselectAll);
    connect(reverseButton, &QPushButton::clicked, this, &CollapsibleSection::reverseSelect);
}

void CollapsibleSection::addPackageCheckbox(QCheckBox *checkbox)
{
    int index = m_checkboxes.size();
    m_grid->addWidget(checkbox, index / kColumns, index % kColumns);
    m_checkboxes << checkbox;
    connect(checkbox, &QCheckBox::toggled, this, &CollapsibleSection::updateCount);
    updateCount();
}

void CollapsibleSection::updateCount()
{
    int checked = 0;
    foreach (QCheckBox *c, m_checkboxes) {
        if (c->isChecked())
            checked++;
    }
    m_header->setText(QString("%1  %2/%3").arg(m_title).arg(checked).arg(m_checkboxes.size()));
}

void CollapsibleSection::onToggled(bool expanded)
{
    m_header->setArrowType(expanded ? Qt::DownArrow : Qt::RightArrow);
    m_content->setVisible(expanded);
}

void CollapsibleSection::selectAll()
{
    foreach (QCheckBox *c, m_checkboxes) {
        if (c->isEnabled())
            c->setChecked(true);
    }
}

void CollapsibleSection::deselectAll()
{
    foreach (QCheckBox *c, m_checkboxes) {
        if (c->isEnabled())
            c->setChecked(false);
    }
}

void CollapsibleSection::reverseSelect()
{
    foreach (QCheckBox *c, m_checkboxes) {
        if (c->isEnabled())
            c->setChecked(!c->isChecked());
    }
}
