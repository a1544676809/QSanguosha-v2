#include "choosegeneraldialog.h"
//#include "general.h"
#include "engine.h"
#include "client.h"
//#include "settings.h"
//#include "protocol.h"
#include "skin-bank.h"
//#include "clientplayer.h"
#include "serverinfostruct.h"
#include "timed-progressbar.h"
#include <QTimer>
#include <QScreen>
#include <QGuiApplication>
#include <QCursor>

using namespace QSanProtocol;

OptionButton::OptionButton(QString icon_path, const QString &caption, QWidget *parent)
    : QToolButton(parent)
{
    QPixmap pixmap(icon_path);
    QIcon icon(pixmap);

    setIcon(icon);
    setIconSize(pixmap.size());

    if (!caption.isEmpty()) {
        setText(caption);
        setToolButtonStyle(Qt::ToolButtonTextUnderIcon);

        QFont font = Config.SmallFont;
        font.setPixelSize(Config.SmallFont.pixelSize() - 8);
        setFont(font);
    }
}

void OptionButton::mouseDoubleClickEvent(QMouseEvent *)
{
    emit double_clicked();
}

ChooseGeneralDialog::ChooseGeneralDialog(const QStringList &general_names, QWidget *parent, bool view_only, const QString &title)
    : QDialog(parent)
{
    m_freeChooseDialog = nullptr;
    if (title.isEmpty())
        setWindowTitle(tr("Choose general"));
    else
        setWindowTitle(title);

    QString lord_name;
    QList<const General *> generals;
    foreach (QString general_name, general_names) {
        if (general_name.contains("(lord)")) {
            general_name.chop(6);
            lord_name = general_name;
            if (Sanguosha->getGeneral(lord_name)->hasHideSkill())
                lord_name = "yinni_hide";
        }else {
            const General *g = Sanguosha->getGeneral(general_name);
            if (g) generals << g;
        }
    }

    QSize icon_size;
    QSignalMapper *mapper = new QSignalMapper(this);
    bool tooManyManyGenerals = (generals.length() > G_COMMON_LAYOUT.m_chooseGeneralBoxNoIconThreshold);
    bool tooManyGenerals = (generals.length() > G_COMMON_LAYOUT.m_chooseGeneralBoxSwitchIconSizeThreshold);
    QSanRoomSkin::GeneralIconSize icon_type = QSanRoomSkin::S_GENERAL_ICON_SIZE_CARD;
    if (!tooManyManyGenerals){
        if (tooManyGenerals) {
            icon_type = QSanRoomSkin::S_GENERAL_ICON_SIZE_LARGE;
            icon_size = G_COMMON_LAYOUT.m_chooseGeneralBoxDenseIconSize;
        } else {
            icon_type = QSanRoomSkin::S_GENERAL_ICON_SIZE_CARD;
            icon_size = G_COMMON_LAYOUT.m_chooseGeneralBoxSparseIconSize;
        }
    }
    QList<OptionButton *> buttons;
    foreach (const General *general, generals) {
        OptionButton *button = new OptionButton("", Sanguosha->translate(general->objectName()));
        if (tooManyManyGenerals) {
            button->setIcon(QIcon("image/system/no-general-icon.png"));
            button->setIconSize(QSize(G_COMMON_LAYOUT.m_chooseGeneralBoxDenseIconSize.width(), 1));
        } else {
            button->setIcon(QIcon(G_ROOM_SKIN.getGeneralPixmap(general->objectName(), icon_type)));
            button->setIconSize(icon_size);
        }
        button->setToolTip(general->getSkillDescription(true));
        buttons << button;

        if (!view_only) {
            mapper->setMapping(button, general->objectName());
            connect(button, SIGNAL(double_clicked()), mapper, SLOT(map()));
            connect(button, SIGNAL(double_clicked()), this, SLOT(accept()));
        }
    }

    if (!view_only && ServerInfo.EnableHegemony && ServerInfo.Enable2ndGeneral && generals.length() > 2) {
        for (int i = 0; i < generals.length(); i++) {
            int party = 0;
            foreach(const General *other, generals)
                if (other->getKingdom() == generals.at(i)->getKingdom())
                    party++;
            if (party < 2)
                buttons.at(i)->setEnabled(false);
            else if (Self->getGeneral())
                buttons.at(i)->setEnabled(Self->getGeneral()!=generals.at(i)&&Self->getGeneral()->getKingdom()==generals.at(i)->getKingdom());
		}
    }

    QHBoxLayout *layout = new QHBoxLayout;
    const int columns = tooManyGenerals ? G_COMMON_LAYOUT.m_chooseGeneralBoxSwitchIconEachRowForTooManyGenerals :
        G_COMMON_LAYOUT.m_chooseGeneralBoxSwitchIconEachRow;
    if (generals.length() <= columns) {

        if (lord_name.size()>0 && !ServerInfo.EnableHegemony && !tooManyManyGenerals) {
            QLabel *label = new QLabel;
            label->setPixmap(G_ROOM_SKIN.getGeneralPixmap(lord_name, icon_type));
            label->setToolTip(Sanguosha->getGeneral(lord_name)->getSkillDescription(true));
            layout->addWidget(label);
        }

        foreach(OptionButton *button, buttons)
            layout->addWidget(button);
    } else {
        QGridLayout *grid_layout = new QGridLayout;
        QVBoxLayout *lord_layout = new QVBoxLayout;

        if (lord_name.size()>0 && !ServerInfo.EnableHegemony && !tooManyManyGenerals) {
            QLabel *label = new QLabel;
            label->setPixmap(G_ROOM_SKIN.getCardMainPixmap(lord_name));
            label->setToolTip(Sanguosha->getGeneral(lord_name)->getSkillDescription(true));
            lord_layout->addWidget(label);
        }
        lord_layout->addStretch();
        layout->addLayout(lord_layout);

        int columns_x = qMin(columns, (buttons.length() + 1) / 2);
        for (int i = 0; i < buttons.length(); i++) {
            int row = i / columns_x;
            int column = i % columns_x;
            grid_layout->addWidget(buttons.at(i), row, column);
        }
        layout->addLayout(grid_layout);
    }

    QStringList _generals;
    for (int i = 0; i < buttons.size(); i++) {
        if (buttons.at(i)->isEnabled())
            _generals << generals.at(i)->objectName();
    }
    // 武将池为空(理论不应发生,防御):直接关闭,避免 .first() 崩溃。
    if (generals.isEmpty()) {
        QTimer::singleShot(0, this, SLOT(reject()));
        return;
    }
    QString default_name = generals.first()->objectName();
    if (!_generals.isEmpty())
        default_name = _generals.at(qrand() % _generals.length());

    if (!view_only) {
        mapper->setMapping(this, default_name);
        connect(this, SIGNAL(rejected()), mapper, SLOT(map()));

        connect(mapper, SIGNAL(mappedString(QString)), ClientInstance, SLOT(onPlayerChooseGeneral(QString)));
    }

    QVBoxLayout *dialog_layout = new QVBoxLayout;
    dialog_layout->addLayout(layout);

    if (!view_only && !ServerInfo.EnableHegemony) {
        // role prompt
		default_name = QString("CAPITAL(%1)").arg(Self->getSeat());
        QLabel *role_label = new QLabel(tr("Your role is %1").arg(Sanguosha->translate(Self->getRole())));
        if (lord_name.size()>0)
			role_label->setText(tr("The lord has chosen %1. Your seat is %2. %3")
            .arg(Sanguosha->translate(lord_name))
            .arg(Sanguosha->translate(default_name))
            .arg(role_label->text()));
        else
            role_label->setText(tr("Your seat is %1. %2")
			.arg(Sanguosha->translate(default_name))
			.arg(role_label->text()));
        dialog_layout->addWidget(role_label);
    }

    // progress bar & free choose button
    QHBoxLayout *last_layout = new QHBoxLayout;
    if (view_only || ServerInfo.OperationTimeout <= 0) {
        progress_bar = nullptr;
    } else {
        progress_bar = new QSanCommandProgressBar();
        progress_bar->setFixedWidth(300);
        progress_bar->setTimerEnabled(true);
        progress_bar->setCountdown(S_COMMAND_CHOOSE_GENERAL);
        progress_bar->show();
        last_layout->addWidget(progress_bar);
    }

    bool free_choose = ServerInfo.FreeChoose || ServerInfo.GameMode.startsWith("_mini_") || ServerInfo.GameMode == "custom_scenario";

    if (!view_only && free_choose) {
        name_edit = new QLineEdit;
        name_edit->clear();
        QPushButton *free_choose_button = new QPushButton(tr("Free choose ..."));
        connect(free_choose_button, SIGNAL(clicked()), this, SLOT(freeChoose()));
        last_layout->addWidget(name_edit);
        last_layout->addWidget(free_choose_button);
    }

    last_layout->addStretch();

    if (last_layout->count() != 0)
        dialog_layout->addLayout(last_layout);

    setLayout(dialog_layout);
}

void ChooseGeneralDialog::done(int result)
{
    if (m_freeChooseDialog != nullptr) {
        m_freeChooseDialog->reject();
        delete m_freeChooseDialog;
        m_freeChooseDialog = nullptr;
    }
    QDialog::done(result);
}

void ChooseGeneralDialog::freeChoose()
{
    QString name = name_edit->text();
    static QList<const General *> all_generals = Sanguosha->findChildren<const General *>();
    foreach (const General *general, all_generals) {
        if (general->isTotallyHidden()) continue;
        if (name.isEmpty() || general->objectName().contains(name) || Sanguosha->translate(general->objectName()).contains(name)) {
			QDialog *dialog = new FreeChooseDialog(name, this);

			// Qt6 下两个 modal 同帧 close 会让 MainWindow 在重新 expose 前空窗一帧,
			// 视觉上整屏闪一下。让外层 ChooseGeneralDialog 的 accept 延一帧,
			// 给 FreeChooseDialog 关闭后的 expose 留时间。
			// 注意 singleShot(0) 不够 —— Qt 把它当"下一个事件循环迭代",仍在
			// 同一渲染帧内。用 16ms(约 60fps 一帧)保证真跨过渲染帧。
			connect(dialog, &QDialog::accepted, this, [this]() {
				QTimer::singleShot(16, this, &QDialog::accept);
			});
			connect(dialog, SIGNAL(general_chosen(QString)), ClientInstance, SLOT(onPlayerChooseGeneral(QString)));

			m_freeChooseDialog = dialog;

			dialog->exec();
            return;
        }
    }
	QMessageBox::warning(this, tr("Warning"), tr("No generals are found"));
}

FreeChooseDialog::FreeChooseDialog(const QString &name, QWidget *parent, ButtonGroupType type)
    : QDialog(parent), type(type)
{
    setWindowTitle(tr("Free choose generals"));

    QTabWidget *tab_widget = new QTabWidget;

    group = new QButtonGroup(this);
    group->setExclusive(type == Exclusive);

    QMap<QString, QList<const General *> > map;
    static QList<const General *> all_generals = Sanguosha->findChildren<const General *>();
    foreach (const General *general, all_generals) {
        if (general->isTotallyHidden())
            continue;

        if (name.isEmpty() || (general->objectName().contains(name) || Sanguosha->translate(general->objectName()).contains(name))) {
            foreach (QString kingd, general->getKingdoms().split("+"))
                map[kingd] << general;
        }
    }

    foreach (QString kingdom, Sanguosha->getKingdoms()) {
        if(map[kingdom].isEmpty()) continue;

		QWidget *tab = createTab(map[kingdom]);

		QScrollArea *scrollArea = new QScrollArea(this);
		scrollArea->setBackgroundRole(QPalette::Light);
		scrollArea->setFrameShape(QFrame::NoFrame);
		scrollArea->setWidget(tab);
		scrollArea->setWidgetResizable(true);
		scrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);//隐藏水平滚动条
		// 自适应屏幕:窗口不超过当前屏幕可用区域,宽高都按屏幕检测。
		// 之前固定 5 列 + 固定最小高度 564,在 Android 竖屏下按钮会挤出
		// 屏幕、确定/取消点不到 —— 这里改成宽高都随屏幕可用区域自适应。
		QScreen *screen = QGuiApplication::screenAt(QCursor::pos());
		if (!screen)
			screen = QGuiApplication::primaryScreen();
		const QRect avail = screen ? screen->availableGeometry() : QRect(0, 0, 1280, 800);
		const int maxW = qMax(400, avail.width() - 40);
		const int maxH = qMax(300, avail.height() - 40);
#ifdef ANDROID
		// Android 竖屏:窄屏让出更多宽度给内容,高度留给确定/取消按钮。
		scrollArea->setMinimumSize(qMin(1500, maxW), qMin(564, maxH * 3 / 4));
#else
		scrollArea->setMinimumSize(qMin(1500, maxW), qMin(564, maxH));
#endif
		// 保证按钮文字不被裁切,按钮区高度不够时给滚动区域足够高度。
		scrollArea->setMaximumHeight(qMax(300, maxH - 80));

		tab_widget->addTab(scrollArea, QIcon(G_ROOM_SKIN.getPixmap(QSanRoomSkin::S_SKIN_KEY_KINGDOM_ICON, kingdom)),
						Sanguosha->translate(kingdom));
    }

    QPushButton *ok_button = new QPushButton(tr("OK"));
    ok_button->setMinimumHeight(40);
    connect(ok_button, SIGNAL(clicked()), this, SLOT(chooseGeneral()));

    QPushButton *cancel_button = new QPushButton(tr("Cancel"));
    cancel_button->setMinimumHeight(40);
    connect(cancel_button, SIGNAL(clicked()), this, SLOT(reject()));

    QHBoxLayout *button_layout = new QHBoxLayout;
    button_layout->addStretch();
    button_layout->addWidget(ok_button);
    button_layout->addWidget(cancel_button);

    QVBoxLayout *layout = new QVBoxLayout;
    layout->addWidget(tab_widget);
    layout->addLayout(button_layout);

    setLayout(layout);

    // 约束整个对话框不超出屏幕可用区域:Android 竖屏上窗口若超出屏幕,
    // 确定/取消会被挤到屏幕外点不到。这里把窗口尺寸限制在可用区域内。
    QScreen *screen = QGuiApplication::screenAt(QCursor::pos());
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    const QRect avail = screen ? screen->availableGeometry() : QRect(0, 0, 1280, 800);
    adjustSize();
    const int maxDlgW = qMax(320, avail.width() - 24);
    const int maxDlgH = qMax(240, avail.height() - 24);
    resize(qMin(width(), maxDlgW), qMin(height(), maxDlgH));

    if (type == Exclusive)
        group->buttons().first()->click();
}

void FreeChooseDialog::chooseGeneral()
{
    if (type == Pair) {
        QString first, second;
        foreach (QAbstractButton *button, group->buttons()) {
            if (!button->isChecked())
                continue;

            if (first.isEmpty())
                first = button->objectName();
            else {
                second = button->objectName();
                emit pair_chosen(first, second);
                break;
            }
        }
        if (second.isEmpty())
			emit general_chosen(first);
    } else if (type == Multi) {
        QStringList general_names;
        foreach (QAbstractButton *button, group->buttons()) {
            if (button->isChecked())
                general_names << button->objectName();
        }
        if (!general_names.isEmpty())
			emit general_chosen(general_names.join("+"));
    } else {
        QAbstractButton *button = group->checkedButton();
        if (button) emit general_chosen(button->objectName());
    }

    accept();
}

void FreeChooseDialog::onAvatarHoverEnter()
{
	QAbstractButton *button = (QAbstractButton *)sender();
    button->setToolTip(Sanguosha->getGeneral(button->objectName())->getSkillDescription(true));
}

QWidget *FreeChooseDialog::createTab(const QList<const General *> &generals)
{
    QWidget *tab = new QWidget;

    QGridLayout *layout = new QGridLayout;
    layout->setOriginCorner(Qt::TopLeftCorner);
    static QIcon lord_icon("image/system/roles/lord.png");

    // 自适应列数:先按固定列估算每个按钮的宽度,再根据当前可用宽度反推列数。
    // Android 竖屏(逻辑宽度通常 360~430px)下若固定 5 列,按钮会被挤到屏幕外,
    // 导致靠外的按钮(甚至确定/取消)无法点击 —— 这里按屏幕实际宽高动态排布。
    const int maxColumns = 8;
    // 每个按钮的近似宽度:横排用文本按钮(Exclusive)较窄,勾选框较宽。
    const int estimatedButtonWidth = 96;
    QScreen *screen = QGuiApplication::screenAt(QCursor::pos());
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    const QRect avail = screen ? screen->availableGeometry() : QRect(0, 0, 1280, 800);
#ifdef ANDROID
    // Android 上竖屏:可排列数按宽度收紧,避免按钮被裁掉/点不到。
    const int availW = qMax(200, avail.width() - 40);
    int columns = qMax(2, qMin(maxColumns, availW / estimatedButtonWidth));
#else
    const int availW = qMax(400, avail.width() - 40);
    int columns = qMax(2, qMin(maxColumns, availW / estimatedButtonWidth));
#endif

    for (int i = 0; i < generals.length(); i++) {
        QString text = QString("%1[%2]").arg(generals[i]->getBriefName()).arg(Sanguosha->translate(generals[i]->getPackage()));

        QAbstractButton *button;
        if (type == Exclusive){
			button = new TextButtonItem(text);
		}else
			button = new QCheckBox(text);

        button->setObjectName(generals[i]->objectName());
        button->setToolTip(generals[i]->getSkillDescription(true));
		//connect(button, SIGNAL(hover_enter()), this, SLOT(onAvatarHoverEnter()));

        if (generals[i]->isLord())
			button->setIcon(lord_icon);

        group->addButton(button);

        int row = i / columns;
        int column = i % columns;
        layout->addWidget(button, row, column);
    }

    QVBoxLayout *layout2 = new QVBoxLayout;
    layout2->addStretch();

    QVBoxLayout *tablayout = new QVBoxLayout;
    tablayout->addLayout(layout);
    tablayout->addLayout(layout2);

    tab->setLayout(tablayout);

    if (type == Pair)
        connect(group, SIGNAL(buttonClicked(QAbstractButton *)), this, SLOT(uncheckExtraButton(QAbstractButton *)));

    return tab;
}

void FreeChooseDialog::uncheckExtraButton(QAbstractButton *click_button)
{
    QAbstractButton *first = nullptr;
    foreach (QAbstractButton *button, group->buttons()) {
        if (click_button==button||!button->isChecked())
            continue;

		if(first){
            first->setChecked(false);
            break;
		}else
            first = button;
    }
}

TextButtonItem::TextButtonItem(QString parent)
    : QRadioButton(parent)
{
    setAcceptDrops(true);
}

void TextButtonItem::hoverEnterEvent(QGraphicsSceneHoverEvent *)
{
    emit hover_enter();
}

void TextButtonItem::hoverLeaveEvent(QGraphicsSceneHoverEvent *)
{
    emit hover_leave();
}