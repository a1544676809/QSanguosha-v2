#include "general.h"
#include "engine.h"
//#include "skill.h"
//#include "package.h"
//#include "client.h"
#include "clientstruct.h"
#include "settings.h"

General::General(Package *package, const QString &name, const QString &kingdom,
    int max_hp, bool male, bool hidden, bool never_shown, int start_hp, int start_hujia)
    : QObject(package), kingdom(kingdom), max_hp(max_hp), gender(male ? Male : Female),
    hidden(hidden), never_shown(never_shown), start_hp(start_hp), start_hujia(start_hujia)
{
	QString copy = name;
    static QChar lord_symbol('$');
	lord = copy.contains(lord_symbol);
    if (lord) copy.remove(lord_symbol);
	if (copy.contains("*")){
		QStringList copys = copy.split("*");
		sub_package = copys[1];
		copy = copys[0];
	}
    setObjectName(copy);
}

int General::getMaxHp() const
{
    return max_hp;
}

QString General::getKingdom() const
{
    QStringList kins = kingdom.split("+");
    QString kin = kins.first();
    if (kin == "god" && kins.length() > 1) {
        foreach (QString king, kins)
            if (king != "god") return king;
    }
    return kin;
}

QString General::getKingdoms() const
{
    return kingdom;
}

bool General::isMale() const
{
    return gender == Male;
}

bool General::isFemale() const
{
    return gender == Female;
}

bool General::isNeuter() const
{
    return gender == Neuter;
}

bool General::isSexless() const
{
    return gender == Sexless;
}

void General::setGender(Gender gender)
{
    this->gender = gender;
}

General::Gender General::getGender() const
{
    return gender;
}

bool General::isLord() const
{
    return lord;
}

bool General::isHidden() const
{
    return hidden;
}

bool General::isTotallyHidden() const
{
    return never_shown;
}

void General::setStartHp(int hp)
{
    this->start_hp = qMin(hp, max_hp);
}

int General::getStartHp() const
{
    return qMin(start_hp, max_hp);
}

void General::setStartHujia(int hujia)
{
    this->start_hujia = hujia;
}

int General::getStartHujia() const
{
    return start_hujia;
}

void General::addSkill(Skill *skill)
{
    if (skill) {
		if (!skillname_list.contains(skill->objectName())) {
			QString ws = skill->getWakedSkills();
			if(!ws.isEmpty()) related_skills << ws.split(",");
			skillname_list << skill->objectName();
			skill->setParent(this);
		}
    }else
        QMessageBox::warning(NULL, "", tr("Invalid skill added to general %1").arg(objectName()));
}

void General::addSkill(const QString &skill_name)
{
    if (!skillname_list.contains(skill_name)) {
        skillname_list << skill_name;
        extra_set.insert(skill_name);
    }
}

bool General::hasSkill(const QString &skill_name, bool related) const
{
	return skillname_list.contains(skill_name)
		||(related&&related_skills.contains(skill_name));
}

QList<const Skill *> General::getSkillList() const
{
    QList<const Skill *> skills;
    foreach (QString skill_name, skillname_list) {
        if (skill_name == "mashu" && ServerInfo.DuringGame && ServerInfo.GameMode == "02_1v1"
			&& ServerInfo.GameRuleMode != "Classical") skill_name = "xiaoxi";
        const Skill *skill = Sanguosha->getSkill(skill_name);
		if(skill&&!skills.contains(skill)){
			skills << skill;
			if(skill->isVisible()){
				foreach (const Skill *rs, Sanguosha->getRelatedSkills(skill_name)) {
					if (!skills.contains(rs)) skills << rs;
				}
			}
		}
    }
    return skills;
}

QList<const Skill *> General::getVisibleSkillList() const
{
    QList<const Skill *> skills;
    foreach (const Skill *skill, getSkillList()) {
        if (skill->isVisible()) skills << skill;
    }
    return skills;
}

QSet<const Skill *> General::getVisibleSkills() const
{
    return getVisibleSkillList().toSet();
}

QSet<const TriggerSkill *> General::getTriggerSkills() const
{
    QSet<const TriggerSkill *> skills;
    foreach (QString skill_name, skillname_list) {
        const TriggerSkill *skill = Sanguosha->getTriggerSkill(skill_name);
        if (skill) skills << skill;
    }
    return skills;
}

void General::addRelateSkill(const QString &skill_name)
{
    related_skills << skill_name;
}

QStringList General::getRelatedSkillNames() const
{
    return related_skills;
}

QString General::getPackage() const
{
    QObject *p = parent();
    if (p) return p->objectName();
    return QString(); // avoid null pointer exception;
}

QString General::getSkillDescription(bool include_name) const
{
    QList<const Skill *> relateds, skills = getVisibleSkillList();

    foreach (const Skill *skill, skills) {
        QString ws = skill->getWakedSkills();
		if(ws.isEmpty()) continue;
		foreach (QString sk, ws.split(",")) {
            const Skill *ski = Sanguosha->getSkill(sk);
            if (ski && ski->isVisible() && !skills.contains(ski)) {
                relateds << ski;
                skills << ski;
            }
        }
    }

    foreach (const QString &skill_name, getRelatedSkillNames()) {
        const Skill *skill = Sanguosha->getSkill(skill_name);
        if (skill && skill->isVisible() && !skills.contains(skill)) {
            relateds << skill;
            skills << skill;
        }
    }

    QString description;
    foreach (const Skill *skill, skills) {
        QString desc = skill->getDescription();
		desc = "<b>"+Sanguosha->translate(skill->objectName())+"</b>："+desc+"<br/><br/>";
        if (relateds.contains(skill)) desc = "<font color=\"#01A5AF\">"+desc+"</font>";
		description.append(desc);
    }

    if (include_name) {
        QStringList kins = kingdom.split("+");
        QString name, str = Sanguosha->getKingdomColor(kins.first()).name();
        foreach (QString kin, kins)
            name.append(QString("<img src='image/kingdom/icon/%1.png'/>").arg(kin));
        name.append(QString("     <font color=%1><b>%2</b></font>     ").arg(str).arg(Sanguosha->translate(objectName())));

        QString gender("  <img src='image/gender/%1.png' height=17/>  ");
        if (isMale()) name.append(gender.arg("male"));
        else if (isFemale()) name.append(gender.arg("female"));
        else if (isNeuter()) name.append(gender.arg("neuter"));
        else if (isSexless()) name.append(gender.arg("sexless"));

        int start_hp = getStartHp();
        start_hp = qMin(start_hp, max_hp);
		for (int i = 0; i < start_hp; i++)
			name.append("<img src='image/system/magatamas/5.png' height=12/>");
        if (max_hp > start_hp) {
            for (int i = 0; i < max_hp - start_hp; i++)
                name.append("<img src='image/system/magatamas/0.png' height=12/>");
        }
        int hujia = getStartHujia();
        if (hujia > 0){
            for (int i = 0; i < hujia; i++)
                name.append("<img src='image/mark/@HuJia.png' height=17/>");
		}

        name.append("<br/><br/>");

        str = Sanguosha->translate("information:" + objectName());
        if (str.startsWith("information:"))
            str = Sanguosha->translate("information:" + objectName().split("_").last());
        if (!str.startsWith("information:")) {
            name.append(QString("<font color=\"#045b58\">%1</font>").arg(str));
            name.append("<br/><br/>");
        }
        description.prepend(name);
    }
	description.replace("\n", "<br/>");
    return description;
}

QString General::getBriefName() const
{
    static QMap<QString, QString> BriefNames;
	if(BriefNames.contains(objectName())) return BriefNames[objectName()];
	QString name = Sanguosha->translate("&" + objectName());
    if (name.startsWith("&")){
		name = Sanguosha->translate(objectName());
		name = name.split("[").first().split("-").first().split("·").first();
	}
	name.remove("&");
	BriefNames[objectName()] = name;
    return name;
}

void General::lastWord() const
{
    QString filename;
    int skin_index = Config.value(QString("HeroSkin/%1").arg(objectName()), 0).toInt();
    if (skin_index > 0) {
        filename = QString("image/heroskin/audio/%1/death/%2.ogg").arg(objectName() + "_" + QString::number(skin_index)).arg(objectName());
        if (QFile::exists(filename)) {
            Sanguosha->playAudioEffect(filename);
            return;
        }
    }

    filename = QString("audio/death/%1.ogg").arg(objectName());
    if (QFile::exists(filename)) {
        Sanguosha->playAudioEffect(filename);
        return;
    }

    QStringList origin_generals = objectName().split("_");
    if (origin_generals.length() > 1) {
        QString origin_general = origin_generals.last();
        if (Sanguosha->getGeneral(origin_general)) {
            skin_index = Config.value(QString("HeroSkin/%1").arg(origin_general), 0).toInt();
            if (skin_index > 0) {
                filename = QString("image/heroskin/audio/%1/death/%2.ogg").arg(origin_general + "_" + QString::number(skin_index)).arg(origin_general);
                if (QFile::exists(filename)) {
                    Sanguosha->playAudioEffect(filename);
                    return;
                }
            }
            filename = QString("audio/death/%1.ogg").arg(origin_general);
            Sanguosha->playAudioEffect(filename);
        }
    }
}

bool General::hasHideSkill() const
{
    foreach (const Skill *skill, getSkillList()) {
        if (skill->isHideSkill())
            return true;
    }
    return false;
}

QString General::getSubPackage() const
{
    return sub_package;
}

void General::setAudioType(const QString &filename, const QString &types)
{
    Sanguosha->setAudioType(objectName(),filename,types);
}

