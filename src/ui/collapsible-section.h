#ifndef _COLLAPSIBLE_SECTION_H
#define _COLLAPSIBLE_SECTION_H

#include <QWidget>
#include <QList>

class QCheckBox;
class QToolButton;
class QGridLayout;

// 一个可折叠的分区块:标题栏(可点击折叠)+ 全选/反选按钮 + 一格 checkbox 网格。
class CollapsibleSection : public QWidget
{
    Q_OBJECT

public:
    explicit CollapsibleSection(const QString &title, QWidget *parent = nullptr);

    // 把一个包 checkbox 加进本分区的网格(按加入顺序 5 列排布)。
    void addPackageCheckbox(QCheckBox *checkbox);

    // 本分区是否一个包都没有(createPackageTab 用它跳过空分区)。
    bool isEmpty() const { return m_checkboxes.isEmpty(); }

private slots:
    void onToggled(bool expanded);
    void selectAll();
    void deselectAll();
    void reverseSelect();
    // 刷新标题栏上的「已选/总数」计数。
    void updateCount();

private:
    QString m_title;
    QToolButton *m_header;
    QWidget *m_content;
    QGridLayout *m_grid;
    QList<QCheckBox *> m_checkboxes;
};

#endif
