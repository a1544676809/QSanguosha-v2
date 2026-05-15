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
    : QWidget(parent)
{
    m_header = new QToolButton;
    m_header->setText(title);
    m_header->setCheckable(true);
    m_header->setChecked(true);
    m_header->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_header->setArrowType(Qt::DownArrow);
    m_header->setAutoRaise(true);

    QPushButton *selectAllButton = new QPushButton(QString::fromUtf8("全选"));
    QPushButton *reverseButton = new QPushButton(QString::fromUtf8("反选"));

    QHBoxLayout *headerLayout = new QHBoxLayout;
    headerLayout->setContentsMargins(0, 0, 0, 0);
    headerLayout->addWidget(m_header, 1);
    headerLayout->addWidget(selectAllButton);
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
    connect(reverseButton, &QPushButton::clicked, this, &CollapsibleSection::reverseSelect);
}

void CollapsibleSection::addPackageCheckbox(QCheckBox *checkbox)
{
    int index = m_checkboxes.size();
    m_grid->addWidget(checkbox, index / kColumns, index % kColumns);
    m_checkboxes << checkbox;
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

void CollapsibleSection::reverseSelect()
{
    foreach (QCheckBox *c, m_checkboxes) {
        if (c->isEnabled())
            c->setChecked(!c->isChecked());
    }
}
