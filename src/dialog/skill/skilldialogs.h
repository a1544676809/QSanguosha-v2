#ifndef _SKILL_DIALOGS_H
#define _SKILL_DIALOGS_H

#include "generaloverview.h"   // HuashenDialog 的基类

#include <QDialog>

class Card;
class QAbstractButton;
class QButtonGroup;
class QGroupBox;
class QVBoxLayout;

// 技能对话框类集合。原本散落在各扩展包的 .h 里,迁来此处后 package/* 不再链 QtWidgets。
// 由 SkillDialogRegistry 据 SkillDialogInfo 描述符实例化。

// ↓ 基类,必须最先(6 个子类继承它)。原 wind.h。
class GuhuoDialog : public QDialog
{
    Q_OBJECT

public:
    static GuhuoDialog *getInstance(const QString &object, bool left = true, bool right = true,
        bool play_only = true, bool slash_combined = false, bool delayed_tricks = false, bool update = false);

public slots:
    void popup();
    void selectCard(QAbstractButton *button);

protected:
    explicit GuhuoDialog(const QString &object, bool left = true, bool right = true,
        bool play_only = true, bool slash_combined = false, bool delayed_tricks = false);
    virtual bool isButtonEnabled(const QString &button_name) const;
    QAbstractButton *createButton(Card *card);

    QHash<QString, const Card *> map;

private:
    QGroupBox *createLeft();
    QGroupBox *createRight();
    QButtonGroup *group;

	bool play_only; // whether the dialog will pop only during the Play phase
    bool slash_combined; // create one 'Slash' button instead of 'Slash', 'Fire Slash', 'Thunder Slash'
    bool delayed_tricks; // whether buttons of Delayed Tricks will be created

signals:
    void onButtonClick();
};

// ↓ GuhuoDialog 的 6 个子类。

// 原 yczh2016.h
class TaoluanDialog : public GuhuoDialog
{
    Q_OBJECT

public:
    static TaoluanDialog *getInstance(const QString &object);

protected:
    explicit TaoluanDialog(const QString &object);
    bool isButtonEnabled(const QString &button_name) const;
};

// 原 yjcm2015.h
class HuomoDialog : public GuhuoDialog
{
    Q_OBJECT

public:
    static HuomoDialog *getInstance();

protected:
    explicit HuomoDialog();
    virtual bool isButtonEnabled(const QString &button_name) const;
};

// 原 mobile-strengthen.h
class MobileJianyingDialog : public GuhuoDialog
{
    Q_OBJECT

public:
    static MobileJianyingDialog *getInstance(const QString &object);

protected:
    explicit MobileJianyingDialog(const QString &object);
    bool isButtonEnabled(const QString &button_name) const;
};

// 原 ol.h
class YoulongDialog : public GuhuoDialog
{
    Q_OBJECT

public:
    static YoulongDialog *getInstance(const QString &object);

protected:
    explicit YoulongDialog(const QString &object);
    bool isButtonEnabled(const QString &button_name) const;
};

// 原 ol.h
class ShefuDialog : public GuhuoDialog
{
    Q_OBJECT

public:
    static ShefuDialog *getInstance(const QString &object);

protected:
    explicit ShefuDialog(const QString &object);
    bool isButtonEnabled(const QString &button_name) const;
};

// 原 olwenwu.h
class CaozhaoDialog : public GuhuoDialog
{
    Q_OBJECT

public:
    static CaozhaoDialog *getInstance(const QString &object);

protected:
    explicit CaozhaoDialog(const QString &object);
    bool isButtonEnabled(const QString &button_name) const;
};

// ↓ 直接继承 QDialog 的 4 个。

// 原 mobile.h
class TiansuanDialog : public QDialog
{
    Q_OBJECT

public:
    static TiansuanDialog *getInstance(const QString &name, const QString &choices = "");

public slots:
    void popup();
    void selectChoice(QAbstractButton *button);

private:
    explicit TiansuanDialog(const QString &name, const QString &choices = "");

    QAbstractButton *createChoiceButton(const QString &choice);
    bool MarkJudge(const QString &choice);
    QButtonGroup *group;
    QVBoxLayout *button_layout;
    QStringList tiansuan_choices;

signals:
    void onButtonClick();
};

// 原 ol.h
class JuguanDialog : public QDialog
{
    Q_OBJECT

public:
    static JuguanDialog *getInstance(const QString &object, const QString &card_names);

public slots:
    void popup();
    void selectCard(QAbstractButton *button);

private:
    explicit JuguanDialog(const QString &object, const QString &card_names);

    virtual bool isButtonEnabled(const QString &button_name) const;
    QAbstractButton *createButton(const Card *card);
    QHash<QString, const Card *> map;
    QButtonGroup *group;
    QVBoxLayout *button_layout;
    QString cards;

signals:
    void onButtonClick();
};

// 原 sp.h
class WeidiDialog : public QDialog
{
    Q_OBJECT

public:
    static WeidiDialog *getInstance();

public slots:
    void popup();
    void selectSkill(QAbstractButton *button);

private:
    explicit WeidiDialog();

    QAbstractButton *createSkillButton(const QString &skill_name);
    QButtonGroup *group;
    QVBoxLayout *button_layout;

signals:
    void onButtonClick();
};

// 原 tenyear.h
class PingjianDialog : public QDialog
{
    Q_OBJECT

public:
    static PingjianDialog *getInstance();

public slots:
    void popup();
    void selectSkill(QAbstractButton *button);

private:
    explicit PingjianDialog();

    QAbstractButton *createSkillButton(const QString &skill_name);
    QButtonGroup *group;
    QVBoxLayout *button_layout;

signals:
    void onButtonClick();
};

// ↓ 继承 GeneralOverview 的异类。原 mountain.h
class HuashenDialog : public GeneralOverview
{
    Q_OBJECT

public:
    HuashenDialog();

public slots:
    void popup();
};

#endif
