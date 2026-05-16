#include "skilldialogs.h"

#include "engine.h"
#include "clientplayer.h"
#include "settings.h"
#include "serverinfostruct.h"
#include "wrapped-card.h"
#include "maneuvering.h"
#include "room.h"

// 本文件汇集 12 个技能对话框类的实现,原本散落在各扩展包的 .cpp 里。
// 迁来此处(GUI 层,仅主 exe)后,package/* 不再链 QtWidgets。

// ============================ GuhuoDialog(原 wind.cpp)============================

static QHash<QString, GuhuoDialog *> GuhuoDialogs;

GuhuoDialog *GuhuoDialog::getInstance(const QString &object, bool left, bool right, bool play_only, bool slash_combined, bool delayed_tricks, bool update)
{
    if(GuhuoDialogs[object]==nullptr||update){
		if(GuhuoDialogs[object]){
			foreach (Card *c, GuhuoDialogs[object]->findChildren<Card *>())
				delete c;
			delete GuhuoDialogs[object];
		}
		GuhuoDialogs[object] = new GuhuoDialog(object,left,right,play_only,slash_combined,delayed_tricks);
	}
	/*static GuhuoDialog *instance;
    if (instance==nullptr || instance->objectName() != object || update)
		instance = new GuhuoDialog(object,left,right,play_only,slash_combined,delayed_tricks);
	*/
    return GuhuoDialogs[object];
}

GuhuoDialog::GuhuoDialog(const QString &object, bool left, bool right, bool play_only, bool slash_combined, bool delayed_tricks)
    : play_only(play_only), slash_combined(slash_combined), delayed_tricks(delayed_tricks)
{
    setObjectName(object);
    setWindowTitle(Sanguosha->translate(object));
    group = new QButtonGroup(this);

    QHBoxLayout *layout = new QHBoxLayout;
    if (left) layout->addWidget(createLeft());
    if (right) layout->addWidget(createRight());
    setLayout(layout);

    connect(group, SIGNAL(buttonClicked(QAbstractButton *)), this, SLOT(selectCard(QAbstractButton *)));
}

bool GuhuoDialog::isButtonEnabled(const QString &button_name) const
{
    QString str = objectName()+"_guhuo_remove_"+button_name;
	foreach (QString m, Self->getMarkNames()) {
		if (Self->getMark(m)>0&&m.contains(str))
			return false;
	}
	if (play_only||Sanguosha->getCurrentCardUseReason()==CardUseStruct::CARD_USE_REASON_PLAY){
		if(!map[button_name]->isAvailable(Self))
			return false;
	}else if (Self->isLocked(map[button_name]))
		return false;

    if (objectName() == "dunshi") {
        if (map[button_name]->isKindOf("Slash") && Self->getMark("dunshi_used_slash") > 0) return false;
        return Self->getMark("dunshi_used_" + button_name)<1;
    }else if (objectName() == "mtzhihe") {
        foreach (int id, Self->getPile("yhjyye")) {
            if (Sanguosha->getCard(id)->objectName() == button_name)
                return true;
        }
        return false;
    }else if (objectName() == "fuping") {
        return Self->property("SkillDescriptionRecord_fuping").toString().split("+").contains(button_name);
    }else if (objectName() == "fengying") {
        return Self->property("SkillDescriptionRecord_fengying").toString().split("+").contains(button_name);
    }else if (objectName().endsWith("jingong")) {
        return Self->property((objectName()+"_tricks").toStdString().c_str()).toString().split("+").contains(button_name);
    }

    str = Self->property("allowed_guhuo_dialog_buttons").toString();
	return str.isEmpty() || str.split("+").contains(button_name);
}

void GuhuoDialog::popup()
{
    Self->tag.remove(objectName());/*
    if (objectName() == "zhanyi" && Self->getMark("ViewAsSkill_zhanyiEffect")<1) {
        emit onButtonClick();
        return;
    }else if (objectName() == "secondzhanyi" && Self->getMark("ViewAsSkill_secondzhanyiEffect")<1) {
        emit onButtonClick();
        return;
    }*/
    if (play_only && Sanguosha->getCurrentCardUseReason() != CardUseStruct::CARD_USE_REASON_PLAY) {
        emit onButtonClick();
        return;
    }

    bool has_enabled_button = false;
    foreach (QAbstractButton *button, group->buttons()) {
        bool enabled = isButtonEnabled(button->objectName());
        if (enabled) has_enabled_button = true;
        button->setEnabled(enabled);
    }
    if (has_enabled_button) {
		exec();
    }else
        emit onButtonClick();
}

void GuhuoDialog::selectCard(QAbstractButton *button)
{
    Self->tag[objectName()] = QVariant::fromValue(map[button->objectName()]);
    if (button->objectName().contains("slash")) {
        if (objectName() == "guhuo")
            Self->tag["GuhuoSlash"] = button->objectName();
        else if (objectName() == "nosguhuo")
            Self->tag["NosGuhuoSlash"] = button->objectName();
        else if (objectName() == "olguhuo")
            Self->tag["OLGuhuoSlash"] = button->objectName();
        else if (objectName() == "zhanyi")
            Self->tag["ZhanyiSlash"] = button->objectName();
        else if (objectName() == "yizan")
            Self->tag["YizanSlash"] = button->objectName();
    }
    emit onButtonClick();
    accept();
}

QGroupBox *GuhuoDialog::createLeft()
{
    QVBoxLayout *layout = new QVBoxLayout;

    if (objectName() == "fuping") {
        foreach (QString rec, Self->property("SkillDescriptionRecord_fuping").toString().split("+")) {
            Card *dc = Sanguosha->cloneCard(rec);
            if (dc){
				if(dc->isKindOf("BasicCard")) layout->addWidget(createButton(dc));
				else delete dc;
			}
        }
    } else if (objectName() == "wuxinghelingshan") {
		static QList<const NatureSlash *>cards = Sanguosha->findChildren<const NatureSlash *>();
        foreach (const Card *c, cards) {
            if (c->objectName().startsWith("_")||map.contains(c->objectName())||ServerInfo.BanPackages.contains(c->getPackage())) continue;
			layout->addWidget(createButton(Sanguosha->cloneCard(c->objectName())));
        }
    } else if (objectName() == "dunshi") {
        QStringList cards;
        cards << "slash" << "jink" << "peach" << "analeptic";
        foreach (QString cn, cards)
            layout->addWidget(createButton(Sanguosha->cloneCard(cn)));
    } else if (objectName() == "fengying") {
        foreach (QString rec, Self->property("SkillDescriptionRecord_fengying").toString().split("+")) {
            Card *dc = Sanguosha->cloneCard(rec);
            if (dc){
				if(dc->isKindOf("BasicCard")) layout->addWidget(createButton(dc));
				else delete dc;
			}
        }
    } else if (objectName() == "tenyeargue") {
		static QList<const Slash *>cards = Sanguosha->findChildren<const Slash *>();
        foreach (const Card *c, cards) {
            if (c->objectName().startsWith("_")||map.contains(c->objectName())||ServerInfo.BanPackages.contains(c->getPackage())) continue;
			layout->addWidget(createButton(Sanguosha->cloneCard(c->objectName())));
        }
    } else {
		static QList<const BasicCard *>cards = Sanguosha->findChildren<const BasicCard *>();
        foreach (const Card *c, cards) {
            if (c->objectName().startsWith("_")||ServerInfo.BanPackages.contains(c->getPackage())
			||map.contains(c->objectName())||(slash_combined&&c->isKindOf("Slash")&&c->objectName()!="slash")) continue;
			Card *dc = Sanguosha->cloneCard(c->objectName());
			layout->addWidget(createButton(dc));
			if (c->objectName()=="slash"&&!slash_combined) {
				dc->setObjectName("normal_slash");
				layout->addWidget(createButton(dc));
            }
        }
    }

    QGroupBox *box = new QGroupBox;
    box->setTitle(Sanguosha->translate("basic"));
    if(layout->count()>0){
		layout->addStretch();
		box->setLayout(layout);
	}
    return box;
}

QGroupBox *GuhuoDialog::createRight()
{
    QGroupBox *box1 = new QGroupBox(Sanguosha->translate("single_target_trick"));
    QVBoxLayout *layout1 = new QVBoxLayout;

    QGroupBox *box2 = new QGroupBox(Sanguosha->translate("multiple_target_trick"));
    QVBoxLayout *layout2 = new QVBoxLayout;

    QGroupBox *box3 = new QGroupBox(Sanguosha->translate("delayed_trick"));
    QVBoxLayout *layout3 = new QVBoxLayout;

    if (objectName() == "fuping") {
        foreach (QString rec, Self->property("SkillDescriptionRecord_fuping").toString().split("+")) {
            Card *dc = Sanguosha->cloneCard(rec);
            if (dc){
				if(dc->isKindOf("TrickCard")){
					if (dc->isKindOf("DelayedTrick"))
						layout3->addWidget(createButton(dc));
					else if (dc->isKindOf("SingleTargetTrick"))
						layout1->addWidget(createButton(dc));
					else
						layout2->addWidget(createButton(dc));
				}else
					delete dc;
			}
        }
    } else if (objectName() == "fengying") {
        foreach (QString rec, Self->property("SkillDescriptionRecord_fengying").toString().split("+")) {
            Card *dc = Sanguosha->cloneCard(rec);
            if (dc){
				if(dc->isKindOf("TrickCard")){
					if (dc->isKindOf("DelayedTrick"))
						layout3->addWidget(createButton(dc));
					else if (dc->isKindOf("SingleTargetTrick"))
						layout1->addWidget(createButton(dc));
					else
						layout2->addWidget(createButton(dc));
				}else
					delete dc;
			}
        }
    } else {
		static QList<const TrickCard *>cards = Sanguosha->findChildren<const TrickCard *>();
        foreach (const Card *c, cards) {
            if (c->objectName().startsWith("_")||map.contains(c->objectName())||ServerInfo.BanPackages.contains(c->getPackage())) continue;
            if (delayed_tricks || c->isNDTrick()){
				Card *dc = Sanguosha->cloneCard(c->objectName());
				if (dc->isKindOf("DelayedTrick")) layout3->addWidget(createButton(dc));
				else if (c->isKindOf("SingleTargetTrick")) layout1->addWidget(createButton(dc));
				else layout2->addWidget(createButton(dc));
			}
        }
        if (objectName().endsWith("jingong")) {
            Card *dc = Sanguosha->cloneCard("__meirenji");
            if (dc) layout1->addWidget(createButton(dc));
            dc = Sanguosha->cloneCard("__xiaolicangdao");
            if (dc) layout1->addWidget(createButton(dc));
        }
    }
    QGroupBox *box = new QGroupBox(Sanguosha->translate("trick"));
    QHBoxLayout *layout = new QHBoxLayout;

    box->setLayout(layout);
    box1->setLayout(layout1);
    box2->setLayout(layout2);
    box3->setLayout(layout3);

    layout1->addStretch();
    layout2->addStretch();
    layout3->addStretch();

    layout->addWidget(box1);
    layout->addWidget(box2);
    if (delayed_tricks)
        layout->addWidget(box3);
    return box;
}

QAbstractButton *GuhuoDialog::createButton(Card *card)
{
	card->setSkillName(objectName());
	card->setCanRecast(false);
	card->setParent(this);
	map.insert(card->objectName(), card);
	QCommandLinkButton *button = new QCommandLinkButton(Sanguosha->translate(card->objectName()));
	button->setToolTip(card->getDescription());
	button->setObjectName(card->objectName());
	group->addButton(button);
	return button;
}

// ============================ TaoluanDialog(原 yczh2016.cpp)============================

TaoluanDialog *TaoluanDialog::getInstance(const QString &object)
{
    static TaoluanDialog *instance;
    if (instance == nullptr || instance->objectName() != object)
        instance = new TaoluanDialog(object);

    return instance;
}

TaoluanDialog::TaoluanDialog(const QString &object)
    : GuhuoDialog(object)
{
}

bool TaoluanDialog::isButtonEnabled(const QString &button_name) const
{
    const Card *card = map[button_name];
    return Self->getMark(objectName() + "_" + button_name) <= 0 && button_name != "normal_slash"
            && !Self->isCardLimited(card, Card::MethodUse) && card->isAvailable(Self);
}

// ============================ HuomoDialog(原 yjcm2015.cpp)============================

HuomoDialog::HuomoDialog() : GuhuoDialog("huomo", true, false)
{
}

HuomoDialog *HuomoDialog::getInstance()
{
    static HuomoDialog *instance;
    if (instance == nullptr || instance->objectName() != "huomo")
        instance = new HuomoDialog;

    return instance;
}

bool HuomoDialog::isButtonEnabled(const QString &button_name) const
{
    const Card *c = map[button_name];
    QString classname = c->getClassName();
    if (c->isKindOf("Slash"))
        classname = "Slash";

    bool r = Self->getMark("Huomo_" + classname) == 0;
    if (!r)
        return false;

    return GuhuoDialog::isButtonEnabled(button_name);
}

// ====================== MobileJianyingDialog(原 mobile-strengthen.cpp)======================

MobileJianyingDialog *MobileJianyingDialog::getInstance(const QString &object)
{
    static MobileJianyingDialog *instance;
    if (instance == nullptr || instance->objectName() != object)
        instance = new MobileJianyingDialog(object);

    return instance;
}

MobileJianyingDialog::MobileJianyingDialog(const QString &object)
    : GuhuoDialog(object, true, false)
{
}

bool MobileJianyingDialog::isButtonEnabled(const QString &button_name) const
{
    const Card *c = map[button_name];
    c->setFlags(objectName());
    return button_name != "normal_slash" && !Self->isCardLimited(c, Card::MethodUse) && c->isAvailable(Self);
}

// ============================ YoulongDialog(原 ol.cpp)============================

YoulongDialog*YoulongDialog::getInstance(const QString &object)
{
	static YoulongDialog*instance;
	if (instance == nullptr || instance->objectName() != object)
		instance = new YoulongDialog(object);

	return instance;
}

YoulongDialog::YoulongDialog(const QString &object)
	: GuhuoDialog(object)
{
}

bool YoulongDialog::isButtonEnabled(const QString &button_name) const
{
	const Card*card = map[button_name];
	if (Self->getChangeSkillState("youlong") == 1 && !card->isNDTrick()) return false;
	if (Self->getChangeSkillState("youlong") == 2 && !card->isKindOf("BasicCard")) return false;
	return Self->getMark(objectName() + "_" + button_name) <= 0 && button_name != "normal_slash"
			&& !Self->isCardLimited(card, Card::MethodUse) && card->isAvailable(Self);
}

// ============================ ShefuDialog(原 ol.cpp)============================

ShefuDialog*ShefuDialog::getInstance(const QString &object)
{
	static ShefuDialog*instance;
	if (instance == nullptr || instance->objectName() != object)
		instance = new ShefuDialog(object);
	return instance;
}

ShefuDialog::ShefuDialog(const QString &object)
	: GuhuoDialog(object, true, true, false, true, true)
{
}

bool ShefuDialog::isButtonEnabled(const QString &button_name) const
{
	return Self->getMark("Shefu_" + button_name)<1;
}

// ============================ CaozhaoDialog(原 olwenwu.cpp)============================

CaozhaoDialog *CaozhaoDialog::getInstance(const QString &object)
{
	static CaozhaoDialog *instance;
	if (instance == nullptr || instance->objectName() != object)
		instance = new CaozhaoDialog(object);

	return instance;
}

CaozhaoDialog::CaozhaoDialog(const QString &object)
	: GuhuoDialog(object)
{
}

bool CaozhaoDialog::isButtonEnabled(const QString &button_name) const
{
	QStringList names = Self->property("CaozhaoNames").toString().split("+");
	return !names.contains(button_name) && button_name != "normal_slash";
}

// ============================ TiansuanDialog(原 mobile.cpp)============================

static QHash<QString,TiansuanDialog*> TiansuanDialogs;

TiansuanDialog *TiansuanDialog::getInstance(const QString &name, const QString &choices)
{
	if (TiansuanDialogs[name] == nullptr)
		TiansuanDialogs[name] = new TiansuanDialog(name, choices);

	return TiansuanDialogs[name];
}

TiansuanDialog::TiansuanDialog(const QString &name, const QString &choices)
	: tiansuan_choices(choices.split(","))
{
	setObjectName(name);
	setWindowTitle(Sanguosha->translate(name));
	group = new QButtonGroup(this);

	button_layout = new QVBoxLayout;
	setLayout(button_layout);
	connect(group, SIGNAL(buttonClicked(QAbstractButton *)), this, SLOT(selectChoice(QAbstractButton *)));
}

bool TiansuanDialog::MarkJudge(const QString &choice)
{
	QString mark = objectName() + "_tiansuan_remove_" + choice;
	foreach (QString m, Self->getMarkNames()) {
		if (m.startsWith(mark) && Self->getMark(m) > 0)
			return false;
	}
	return true;
}

void TiansuanDialog::popup()
{
	Self->tag.remove(objectName());
	foreach (QAbstractButton *button, group->buttons()) {
		button_layout->removeWidget(button);
		group->removeButton(button);
		delete button;
	}
	QStringList choices;

	if (objectName() == "tenyearjiaozhao") {
		int basic = Self->getMark("tenyearjiaozhao_basic-Clear") - 1;
		int trick = Self->getMark("tenyearjiaozhao_trick-Clear") - 1;

		if (Self->property("tenyearjiaozhao_level").toInt() < 2) {
			if (!Self->hasUsed("TenyearJiaozhaoCard") && Sanguosha->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_PLAY)
				choices << "show";
			if (basic >= 0)
				choices << "use=" + Self->property("tenyearjiaozhao_basic_name").toString();
			else if (trick >= 0)
				choices << "use=" + Self->property("tenyearjiaozhao_trick_name").toString();
		} else {
			if ((basic < 0 || trick < 0)&&Sanguosha->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_PLAY)
				choices << "show";
			if (basic >= 0)
				choices << "basic=" + Self->property("tenyearjiaozhao_basic_name").toString();
			if (trick >= 0)
				choices << "trick=" + Self->property("tenyearjiaozhao_trick_name").toString();
		}
	} else if (objectName() == "mtjieli") {
		foreach (const Card *c, Self->getHandcards()) {
			if (c->isRed()){
				if(choices.contains("red")) continue;
				choices << "red";
			}else if (c->isBlack()){
				if(choices.contains("black")) continue;
				choices << "black";
			}
			if (choices.length() >= 2)
				break;
		}
	} else {
		foreach (QString choice, tiansuan_choices) {
			if (MarkJudge(choice)) choices << choice;
		}
	}
	if (choices.isEmpty()) return;
	foreach (QString choice, choices) {
		QAbstractButton *button = createChoiceButton(choice);
		button_layout->addWidget(button);
		button->setEnabled(true);
	}
	exec();
}

void TiansuanDialog::selectChoice(QAbstractButton *button)
{
	Self->tag[objectName()] = button->objectName();
	emit onButtonClick();
	accept();
}

QAbstractButton *TiansuanDialog::createChoiceButton(const QString &choice)
{
	QStringList choices = choice.split("=");
	QString _choice = objectName() + ":" + choices.first();
	QString translate = Sanguosha->translate(_choice);
	translate.replace("%src", Sanguosha->translate(choices.last()));

	QCommandLinkButton *button = new QCommandLinkButton(translate);
	button->setObjectName(choice);

	translate = Sanguosha->translate(_choice + ":effect");
	if (!translate.endsWith(":effect")) button->setToolTip(translate);

	group->addButton(button);
	return button;
}

// ============================ JuguanDialog(原 ol.cpp)============================

static QHash<QString,JuguanDialog*>JuguanDialogs;

JuguanDialog*JuguanDialog::getInstance(const QString &object, const QString &card_names)
{
	if (JuguanDialogs[object] == nullptr)
		JuguanDialogs[object] = new JuguanDialog(object, card_names);

	return JuguanDialogs[object];
}

JuguanDialog::JuguanDialog(const QString &object, const QString &card_names)
	: cards(card_names)
{
	setObjectName(object);
	setWindowTitle(Sanguosha->translate(object));
	group = new QButtonGroup(this);

	button_layout = new QVBoxLayout;
	setLayout(button_layout);
	connect(group, SIGNAL(buttonClicked(QAbstractButton*)), this, SLOT(selectCard(QAbstractButton*)));
}

bool JuguanDialog::isButtonEnabled(const QString &button_name) const
{
	QString mark = objectName() + "_juguan_remove_" + button_name;
	foreach(QString m, Self->getMarkNames()){
		if (m.startsWith(mark) && Self->getMark(m) > 0)
			return false;
	}
	if(Self->isLocked(map[button_name])) return false;
	return cards.startsWith("$")||Sanguosha->getCurrentCardUseReason()!=CardUseStruct::CARD_USE_REASON_PLAY||map[button_name]->isAvailable(Self);
}

void JuguanDialog::popup()
{
	Self->tag.remove(objectName());

	if (cards.isEmpty()||(!cards.endsWith("!")&&Sanguosha->getCurrentCardUseReason()!=CardUseStruct::CARD_USE_REASON_PLAY)){
		emit onButtonClick();
		return;
	}
	foreach(QAbstractButton*button, group->buttons()){
		button_layout->removeWidget(button);
		delete map[button->objectName()];
		map.remove(button->objectName());
		group->removeButton(button);
		delete button;
	}

	QString cards2 = cards;
	cards2.remove("!");
	cards2.remove("$");
	foreach(QString name, cards2.split(",")){
		if(name=="all_slashs"){
			foreach(QString name, Sanguosha->getSlashNames()){
				Card*card = Sanguosha->cloneCard(name);
				if (card) {
					card->setParent(this);
					card->setSkillName(objectName());
					button_layout->addWidget(createButton(card));
				}
			}
			continue;
		}
		Card*card = Sanguosha->cloneCard(name);
		if (card) {
			card->setParent(this);
			card->setSkillName(objectName());
			button_layout->addWidget(createButton(card));
		}
	}

	bool has_enabled_button = false;
	foreach(QAbstractButton*button, group->buttons()){
		bool enabled = isButtonEnabled(button->objectName());
		if (enabled) has_enabled_button = true;
		button->setEnabled(enabled);
	}
	if (!has_enabled_button){
		emit onButtonClick();
		return;
	}
	exec();
}

void JuguanDialog::selectCard(QAbstractButton*button)
{
	Self->tag[objectName()] = QVariant::fromValue(map[button->objectName()]);
	emit onButtonClick();
	accept();
}

QAbstractButton*JuguanDialog::createButton(const Card*card)
{
	QCommandLinkButton*button = new QCommandLinkButton(Sanguosha->translate(card->objectName()));
	button->setObjectName(card->objectName());
	button->setToolTip(card->getDescription());

	map.insert(card->objectName(), card);
	group->addButton(button);
	return button;
}

// ============================ WeidiDialog(原 sp.cpp)============================

namespace {
// 原 sp.cpp 内 WeidiViewAsSkill::getLordViewAsSkills 的纯逻辑拷贝。
// 该 ViewAsSkill 类本身是引擎技能(留在 sp.cpp),对话框这边只需同样的「主公技收集」结果。
QList<const ViewAsSkill *> getWeidiLordViewAsSkills(const Player *player)
{
    QList<const ViewAsSkill *> vs_skills;
    foreach (const Player *p, player->getAliveSiblings()) {
        if (p->isLord()) {
            foreach (const Skill *skill, p->getVisibleSkillList()) {
                if (skill->isLordSkill() && player->hasLordSkill(skill->objectName())) {
                    const ViewAsSkill *vs = ViewAsSkill::parseViewAsSkill(skill);
                    if (vs) vs_skills << vs;
                }
            }
        }
    }
    return vs_skills;
}
}

WeidiDialog *WeidiDialog::getInstance()
{
    static WeidiDialog *instance;
    if (instance == nullptr)
        instance = new WeidiDialog();

    return instance;
}

WeidiDialog::WeidiDialog()
{
    setObjectName("weidi");
    setWindowTitle(Sanguosha->translate("weidi"));
    group = new QButtonGroup(this);

    button_layout = new QVBoxLayout;
    setLayout(button_layout);
    connect(group, SIGNAL(buttonClicked(QAbstractButton *)), this, SLOT(selectSkill(QAbstractButton *)));
}

void WeidiDialog::popup()
{
    Self->tag.remove(objectName());
    foreach (QAbstractButton *button, group->buttons()) {
        button_layout->removeWidget(button);
        group->removeButton(button);
        delete button;
    }

    QList<const ViewAsSkill *> vs_skills = getWeidiLordViewAsSkills(Self);
    int count = 0;
    QString name;
    foreach (const ViewAsSkill *skill, vs_skills) {
        QAbstractButton *button = createSkillButton(skill->objectName());
        button->setEnabled(skill->isAvailable(Self, Sanguosha->currentRoomState()->getCurrentCardUseReason(),
            Sanguosha->currentRoomState()->getCurrentCardUsePattern()));
        if (button->isEnabled()) {
            count++;
            name = skill->objectName();
        }
        button_layout->addWidget(button);
    }

    if (count == 0) {
        emit onButtonClick();
        return;
    } else if (count == 1) {
        Self->tag[objectName()] = name;
        emit onButtonClick();
        return;
    }

    exec();
}

void WeidiDialog::selectSkill(QAbstractButton *button)
{
    Self->tag[objectName()] = button->objectName();
    emit onButtonClick();
    accept();
}

QAbstractButton *WeidiDialog::createSkillButton(const QString &skill_name)
{
    const Skill *skill = Sanguosha->getSkill(skill_name);
    if (!skill) return nullptr;

    QCommandLinkButton *button = new QCommandLinkButton(Sanguosha->translate(skill_name));
    button->setObjectName(skill_name);
    button->setToolTip(skill->getDescription(Self));

    group->addButton(button);
    return button;
}

// ============================ PingjianDialog(原 tenyear2.cpp)============================

PingjianDialog*PingjianDialog::getInstance()
{
	static PingjianDialog*instance;
	if(instance==nullptr)
		instance = new PingjianDialog();
	return instance;
}

PingjianDialog::PingjianDialog()
{
	setObjectName("pingjian");
	setWindowTitle(Sanguosha->translate("pingjian"));
	group = new QButtonGroup(this);
	button_layout = new QVBoxLayout;
	setLayout(button_layout);
	connect(group,SIGNAL(buttonClicked(QAbstractButton*)),this,SLOT(selectSkill(QAbstractButton*)));
}

void PingjianDialog::popup()
{
	Self->tag.remove(objectName());
	foreach(QAbstractButton*button,group->buttons()){
		button_layout->removeWidget(button);
		group->removeButton(button);
		delete button;
	}
	QStringList generals,ava_generals,pingjian_skills = Self->property("pingjian_has_used_skills").toString().split("+");
	foreach(QString general_name,Sanguosha->getLimitedGeneralNames()){
		if(ava_generals.contains(general_name))continue;
		const General*general = Sanguosha->getGeneral(general_name);
		if(!general)continue;
		foreach(const Skill*skill,general->getVisibleSkillList()){
			if(skill->objectName()== "pingjian")continue;
			if(pingjian_skills.contains(skill->objectName()))continue;
			QString translation = skill->getDescription();
			if(translation.contains("出牌阶段限一次，")|| translation.contains("阶段技，")){
				const ViewAsSkill*vs = Sanguosha->getViewAsSkill(skill->objectName());
				if(vs&& vs->isEnabledAtPlay(Self)){
					ava_generals << general_name;
					break;
				}
			}
		}
	}
	for(int i = 1; i <= 3; i++){
		if(ava_generals.isEmpty())break;
		QString general = ava_generals.at(qrand()% ava_generals.length());
		ava_generals.removeOne(general);
		generals << general;
	}
	if(generals.isEmpty())return;
	foreach(QString general,generals){
		bool has_general_button = false;
		foreach(const Skill*skill,Sanguosha->getGeneral(general)->getVisibleSkillList()){
			if(skill->objectName()== "pingjian" || pingjian_skills.contains(skill->objectName()))continue;
			const ViewAsSkill*vs = Sanguosha->getViewAsSkill(skill->objectName());
			if(!vs || !vs->isEnabledAtPlay(Self))continue;
			QString translation = skill->getDescription();
			if(translation.contains("出牌阶段限一次，")|| translation.contains("阶段技，")){
				if(!has_general_button){
					has_general_button = true;
					QAbstractButton*button = createSkillButton(general);
					button->setEnabled(false);
					button_layout->addWidget(button);
				}
				QAbstractButton*button = createSkillButton(skill->objectName());
				button->setEnabled(true);
				button_layout->addWidget(button);
			}
		}
	}
	exec();
}

void PingjianDialog::selectSkill(QAbstractButton*button)
{
	Self->tag[objectName()] = button->objectName();
	emit onButtonClick();
	accept();
}

QAbstractButton*PingjianDialog::createSkillButton(const QString&skill_name)
{
	const Skill*skill = Sanguosha->getSkill(skill_name);
	if(!skill){
		if(!Sanguosha->getGeneral(skill_name))return nullptr;
	}
	QCommandLinkButton*button = new QCommandLinkButton(Sanguosha->translate(skill_name));
	button->setObjectName(skill_name);
	if(skill)button->setToolTip(skill->getDescription());
	group->addButton(button);
	return button;
}

// ============================ HuashenDialog(原 mountain.cpp)============================

HuashenDialog::HuashenDialog()
{
    setWindowTitle(Sanguosha->translate("huashen"));
}

void HuashenDialog::popup()
{
    QList<const General *> huashens;
    foreach(QString huashen, Self->property("Huashens").toString().split("+"))
        huashens << Sanguosha->getGeneral(huashen);

    fillGenerals(huashens);
    show();
}
