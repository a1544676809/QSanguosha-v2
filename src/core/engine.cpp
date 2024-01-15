#include "engine.h"
//#include "card.h"
#include "client.h"
//#include "ai.h"
#include "settings.h"
//#include "scenario.h"
#include "lua.hpp"
#include "banpair.h"
#include "audio.h"
//#include "protocol.h"
//#include "structs.h"
#include "lua-wrapper.h"
//#include "room-state.h"
#include "clientstruct.h"
//#include "util.h"
#include "exppattern.h"
#include "wrapped-card.h"
#include "room.h"
#include "miniscenarios.h"

#include "guandu-scenario.h"
#include "couple-scenario.h"
#include "boss-mode-scenario.h"
#include "zombie-scenario.h"
#include "fancheng-scenario.h"
#include "challengedeveloper-scenario.h"

Engine *Sanguosha = NULL;

int Engine::getMiniSceneCounts()
{
    return m_miniScenes.size();
}

void Engine::_loadMiniScenarios()
{
    static bool loaded = false;
    if (loaded) return;
    int i = 1;
    while (true) {
        if (!QFile::exists(QString("etc/customScenes/%1.txt").arg(QString::number(i))))
            break;

        QString sceneKey = QString(MiniScene::S_KEY_MINISCENE).arg(QString::number(i));
        m_miniScenes[sceneKey] = new LoadedScenario(QString::number(i));
        i++;
    }
    loaded = true;
}

void Engine::_loadModScenarios()
{
    addScenario(new GuanduScenario());
    addScenario(new CoupleScenario());
    addScenario(new FanchengScenario());
    addScenario(new ZombieScenario());
    addScenario(new ImpasseScenario());
    addScenario(new ChallengeDeveloperScenario());
}

void Engine::addPackage(const QString &name)
{
    Package *pack = PackageAdder::packages()[name];
    if (pack)
        addPackage(pack);
    else
        qWarning("Package %s cannot be loaded!", qPrintable(name));
}

struct ManualSkill
{
    ManualSkill(const Skill *skill)
        : skill(skill),
          baseName(skill->objectName().split("_").last())
    {
        static const QString prefixes[] = { "boss", "gd", "jg", "jsp", "kof", "neo", "nos", "ol", "sp",
		"tw", "vs", "yt", "diy", "new", "tenyear", "mobile", "second", "third" };

        for (int i = 0; i < 18; ++i) {//sizeof(prefixes) / sizeof(QString)
            QString prefix = prefixes[i];
            if (baseName.startsWith(prefix))
                baseName.remove(0, prefix.length());
        }

        QTextCodec *codec = QTextCodec::codecForName("GBK");
        translatedBytes = codec->fromUnicode(Sanguosha->translate(skill->objectName()));

        printf("%s:%d", skill->objectName().toLocal8Bit().constData(), translatedBytes.length());
    }

    const Skill *skill;
    QString baseName;
    QByteArray translatedBytes;
    QList<const General *> relatedGenerals;
};

static bool nameLessThan(const ManualSkill *skill1, const ManualSkill *skill2)
{
    return skill1->baseName < skill2->baseName;
}

static bool translatedNameLessThan(const ManualSkill *skill1, const ManualSkill *skill2)
{
    return skill1->translatedBytes < skill2->translatedBytes;
}

class ManualSkillList
{
public:
    ManualSkillList()
    {

    }

    ~ManualSkillList()
    {
        foreach (ManualSkill *manualSkill, m_skills)
            delete manualSkill;
    }

    void insert(const Skill *skill, const General *owner)
    {
        bool exist = false;
        foreach (ManualSkill *manualSkill, m_skills) {
            if (skill == manualSkill->skill) {
                exist = true;
                manualSkill->relatedGenerals << owner;
            }
        }

        if (!exist) {
            ManualSkill *manualSkill = new ManualSkill(skill);
            manualSkill->relatedGenerals << owner;
            m_skills << manualSkill;
        }
    }

    void insert(QList<const Skill *>skills, const General *owner) {
        foreach (const Skill *skill, skills)
            insert(skill, owner);
    }

    void insert(ManualSkill *skill)
    {
        m_skills << skill;
    }

    void clear()
    {
        m_skills.clear();
    }

    bool isEmpty() const
    {
        return m_skills.isEmpty();
    }

    void sortByName()
    {
        std::sort(m_skills.begin(), m_skills.end(), nameLessThan);
    }

    void sortByTranslatedName(QList<ManualSkill *>::iterator begin, QList<ManualSkill *>::iterator end)
    {
        std::sort(begin, end, translatedNameLessThan);
    }

    QList<ManualSkill *>::iterator begin()
    {
        return m_skills.begin();
    }

    QList<ManualSkill *>::iterator end()
    {
        return m_skills.end();
    }

    QString join(const QString &sep)
    {
        QStringList baseNames;
        foreach (ManualSkill *skill, m_skills)
            baseNames << Sanguosha->translate(skill->skill->objectName());

        return baseNames.join(sep);
    }

private:
    QList<ManualSkill *> m_skills;
};

Engine::Engine(bool isManualMode)
{
#ifdef LOGNETWORK
	logFile.setFileName("netmsg.log");
	logFile.open(QIODevice::WriteOnly|QIODevice::Text);
    connect(this, SIGNAL(logNetworkMessage(QString)), this, SLOT(handleNetworkMessage(QString)),Qt::QueuedConnection);
#endif // LOGNETWORK

    Sanguosha = this;

    lua = CreateLuaState();
    if (!DoLuaScript(lua, "lua/config.lua")) exit(1);

    QStringList stringlist_sp_convert = GetConfigFromLuaState(lua, "convert_pairs").toStringList();
    foreach (QString cv_pair, stringlist_sp_convert) {
        QStringList pairs = cv_pair.split("->");
        QStringList cv_to = pairs.at(1).split("|");
        foreach (QString to, cv_to)
            sp_convert_pairs.insertMulti(pairs.at(0), to);
    }

    extra_hidden_generals = GetConfigFromLuaState(lua, "extra_hidden_generals").toStringList();
    removed_hidden_generals = GetConfigFromLuaState(lua, "removed_hidden_generals").toStringList();
    extra_default_lords = GetConfigFromLuaState(lua, "extra_default_lords").toStringList();
    removed_default_lords = GetConfigFromLuaState(lua, "removed_default_lords").toStringList();

    QStringList package_names = GetConfigFromLuaState(lua, "package_names").toStringList();
    foreach (QString name, package_names)
        addPackage(name);

    _loadMiniScenarios();
    _loadModScenarios();
    m_customScene = new CustomScenario;

    connect(qApp, SIGNAL(aboutToQuit()), this, SLOT(deleteLater()));

    if (!DoLuaScript(lua, "lua/sanguosha.lua")) exit(1);

    if (isManualMode) {
        ManualSkillList allSkills;
        foreach (const General *general, getAllGenerals()) {
            allSkills.insert(general->getVisibleSkillList(), general);

            foreach (const QString &skillName, general->getRelatedSkillNames()) {
                const Skill *skill = getSkill(skillName);
                if (skill != NULL && skill->isVisible())
                    allSkills.insert(skill, general);
            }
        }

        allSkills.sortByName();

        QList<ManualSkill *>::iterator j = allSkills.begin();
        QList<ManualSkill *>::iterator i = j;
        for (char c = 'a'; c <= 'z'; ++c) {
            while (j != allSkills.end()) {
                if (!(*j)->baseName.startsWith(c))
                    break;
                else
                    ++j;
            }
            if (j - i > 1)
                allSkills.sortByTranslatedName(i, j);

            i = j;
        }

        QDir dir("manual");
        if (!dir.exists())
            QDir::current().mkdir("manual");

        Config.setValue("AutoSkillTypeColorReplacement", false);
        Config.setValue("AutoSuitReplacement", false);

        QList<ManualSkill *>::iterator iter = allSkills.begin();
        for (char c = 'a'; c <= 'z'; ++c) {
            QChar upper = QChar(c).toUpper();
            QFile file(QString("manual/Chapter%1.lua").arg(upper));
            if (file.open(QFile::WriteOnly | QFile::Truncate)) {
                QTextStream stream(&file);
                stream.setCodec(QTextCodec::codecForName("UTF-8"));

                ManualSkillList list;
                while (iter != allSkills.end()) {
                    if ((*iter)->baseName.startsWith(c)) {
                        list.insert(*iter);
                        ++iter;
                    } else {
                        break;
                    }
                }

                QString info;
                if (list.isEmpty())
                    info = translate("Manual_Empty");
                else
                    info = translate("Manual_Index") + list.join(" ");

                stream << translate("Manual_Head").arg(upper).arg(info).arg(getVersion())
                       << endl;

                for (QList<ManualSkill *>::iterator it = list.begin();
                     it < list.end(); ++it) {
                    ManualSkill *skill = *it;
                    QStringList generals;

                    foreach(const General *general, skill->relatedGenerals) {
                        generals << QString("%1-%2")
                                    .arg(translate(general->getPackage()))
                                    .arg(general->getBriefName());
                    }
                    stream << translate("Manual_Skill")
                              .arg(translate(skill->skill->objectName()))
                              .arg(generals.join(" "))
                              .arg(skill->skill->getDescription())
                           << endl << endl;
                }

                list.clear();
                file.close();
            }
        }
        return;
    }

    // available game modes
    modes["02p"] = tr("2 players");
    //modes["02pbb"] = tr("2 players (using blance beam)");
    modes["02_1v1"] = tr("2 players (KOF style)");
    modes["03p"] = tr("3 players");
    modes["03_1v2"] = tr("3 players (Dou Di Zhu)");
    modes["04p"] = tr("4 players");
    modes["04_1v3"] = tr("4 players (Hulao Pass)");
    modes["04_boss"] = "4人局[驱鬼逐邪]";//tr("4 players(Boss)");
    modes["04_2v2"] = tr("4 players (Happy)");
    modes["05p"] = tr("5 players");
    //if (Config.value("first_page", false).toBool()) {
		modes["05_ol"] = "诸侯伐董";
		modes["06_ol"] = "神武在世";
	//}
    modes["06p"] = tr("6 players");
    modes["06pd"] = tr("6 players (2 renegades)");
    modes["06_3v3"] = tr("6 players (3v3)");
    modes["06_XMode"] = tr("6 players (XMode)");
    modes["07p"] = tr("7 players");
    modes["08p"] = tr("8 players");
    modes["08pd"] = tr("8 players (2 renegades)");
    modes["08pz"] = tr("8 players (0 renegade)");
    modes["08_defense"] = tr("8 players (JianGe Defense)");
    modes["09p"] = tr("9 players");
    modes["10pd"] = tr("10 players");
    modes["10p"] = tr("10 players (1 renegade)");
    modes["10pz"] = tr("10 players (0 renegade)");

    foreach (const Skill *skill, skills.values()) {
        Skill *mutable_skill = const_cast<Skill *>(skill);
        mutable_skill->initMediaSource();
    }

	ZhinangCards << "ExNihilo" << "Dismantlement" << "Nullification" << "Qizhengxiangsheng"
			<< "Mantianguohai" << "Tiaojiyanmei" << "Binglinchengxia";//添加初始智囊牌名
}

lua_State *Engine::getLuaState() const
{
    return lua;
}

void Engine::addTranslationEntry(const char *key, const char *value)
{
    if (translations.value(key).isNull())
		engine_translations.insert(key, QString::fromUtf8(value));
	translations.insert(key, QString::fromUtf8(value));
}

void Engine::addModes(const char *key, const char *value, const QString &roles)
{
    modes[key] = value;
	if (!roles.isNull())
		mode_roles[key] = roles;
}

Engine::~Engine()
{
    lua_close(lua);
    delete m_customScene;
#ifdef AUDIO_SUPPORT
    Audio::quit();
#endif
}

QStringList Engine::getModScenarioNames() const
{
    return m_scenarios.keys();
}

void Engine::addScenario(Scenario *scenario)
{
    QString key = scenario->objectName();
    m_scenarios[key] = scenario;
    addPackage(scenario);
}

const Scenario *Engine::getScenario(const QString &name) const
{
    if (m_scenarios.contains(name))
        return m_scenarios[name];
    else if (m_miniScenes.contains(name))
        return m_miniScenes[name];
    else if (name == "custom_scenario")
        return m_customScene;
    else return NULL;
}

void Engine::addSkills(const QList<const Skill *> &all_skills)
{
    foreach (const Skill *skill, all_skills) {
        if (!skill) {
            QMessageBox::warning(NULL, "", tr("The engine tries to add an invalid skill"));
            continue;
        }
        if (skills.contains(skill->objectName()))
            QMessageBox::warning(NULL, "", tr("Duplicated skill : %1").arg(skill->objectName()));

        skills.insert(skill->objectName(), skill);

        if (skill->inherits("ProhibitSkill"))
            prohibit_skills << qobject_cast<const ProhibitSkill *>(skill);
        else if (skill->inherits("ProhibitPindianSkill"))
            prohibitpindian_skills << qobject_cast<const ProhibitPindianSkill *>(skill);
        else if (skill->inherits("DistanceSkill"))
            distance_skills << qobject_cast<const DistanceSkill *>(skill);
        else if (skill->inherits("MaxCardsSkill"))
            maxcards_skills << qobject_cast<const MaxCardsSkill *>(skill);
        else if (skill->inherits("TargetModSkill"))
            targetmod_skills << qobject_cast<const TargetModSkill *>(skill);
        else if (skill->inherits("InvaliditySkill"))
            invalidity_skills << qobject_cast<const InvaliditySkill *>(skill);
        else if (skill->inherits("AttackRangeSkill"))
            attack_range_skills << qobject_cast<const AttackRangeSkill *>(skill);
        else if (skill->inherits("ViewAsEquipSkill"))
            view_as_equip_skills << qobject_cast<const ViewAsEquipSkill *>(skill);
		else if (skill->inherits("CardLimitSkill"))
            card_limit_skills << qobject_cast<const CardLimitSkill *>(skill);
        else if (skill->inherits("TriggerSkill")) {
            const TriggerSkill *trigger_skill = qobject_cast<const TriggerSkill *>(skill);
            if (trigger_skill && trigger_skill->isGlobal())
                global_trigger_skills << trigger_skill;
        }
    }
}

QList<const DistanceSkill *> Engine::getDistanceSkills() const
{
    return distance_skills;
}

QList<const MaxCardsSkill *> Engine::getMaxCardsSkills() const
{
    return maxcards_skills;
}

QList<const TargetModSkill *> Engine::getTargetModSkills() const
{
    return targetmod_skills;
}

QList<const InvaliditySkill *> Engine::getInvaliditySkills() const
{
    return invalidity_skills;
}

QList<const TriggerSkill *> Engine::getGlobalTriggerSkills() const
{
    return global_trigger_skills;
}

QList<const AttackRangeSkill *> Engine::getAttackRangeSkills() const
{
    return attack_range_skills;
}

QList<const ViewAsEquipSkill *> Engine::getViewAsEquipSkills() const
{
    return view_as_equip_skills;
}

QList<const CardLimitSkill *> Engine::getCardLimitSkills() const
{
    return card_limit_skills;
}

void Engine::addPackage(Package *package)
{
    if (findChild<const Package *>(package->objectName()))
        return;

    package->setParent(this);
    sp_convert_pairs.unite(package->getConvertPairs());
    patterns.unite(package->getPatterns());
    related_skills.unite(package->getRelatedSkills());

    foreach (Skill *skill, package->findChildren<Skill *>()) {
        QString name = skill->objectName();
        foreach (QString sk_name, skill->getWakedSkills().split(",")) {
            if (!sk_name.startsWith("#") || related_skills.values(name).contains(sk_name)) continue;
            related_skills.insertMulti(name, sk_name);
        }
    }

    foreach (Card *card, package->findChildren<Card *>()) {
        card->setId(cards.length());
        cards << card;

        if (card->isKindOf("LuaBasicCard")) {
            const LuaBasicCard *lcard = qobject_cast<const LuaBasicCard *>(card);
            Q_ASSERT(lcard != NULL);
            luaBasicCard_className2objectName.insert(lcard->getClassName(), lcard->objectName());
            luaBasicCards.insert(lcard->getClassName(), lcard->clone());
            luaBasicCards.insert(lcard->objectName(), lcard->clone());
        } else if (card->isKindOf("LuaTrickCard")) {
            const LuaTrickCard *lcard = qobject_cast<const LuaTrickCard *>(card);
            Q_ASSERT(lcard != NULL);
            luaTrickCard_className2objectName.insert(lcard->getClassName(), lcard->objectName());
            luaTrickCards.insert(lcard->getClassName(), lcard->clone());
            luaTrickCards.insert(lcard->objectName(), lcard->clone());
        } else if (card->isKindOf("LuaWeapon")) {
            const LuaWeapon *lcard = qobject_cast<const LuaWeapon *>(card);
            Q_ASSERT(lcard != NULL);
            luaWeapon_className2objectName.insert(lcard->getClassName(), lcard->objectName());
            luaWeapons.insert(lcard->getClassName(), lcard->clone());
            luaWeapons.insert(lcard->objectName(), lcard->clone());
        } else if (card->isKindOf("LuaArmor")) {
            const LuaArmor *lcard = qobject_cast<const LuaArmor *>(card);
            Q_ASSERT(lcard != NULL);
            luaArmor_className2objectName.insert(lcard->getClassName(), lcard->objectName());
            luaArmors.insert(lcard->getClassName(), lcard->clone());
            luaArmors.insert(lcard->objectName(), lcard->clone());
        } else if (card->isKindOf("LuaOffensiveHorse")) {
            const LuaOffensiveHorse *lcard = qobject_cast<const LuaOffensiveHorse *>(card);
            Q_ASSERT(lcard != NULL);
            LuaOffensiveHorse_className2objectName.insert(lcard->getClassName(), lcard->objectName());
            LuaOffensiveHorses.insert(lcard->getClassName(), lcard->clone());
            LuaOffensiveHorses.insert(lcard->objectName(), lcard->clone());
        } else if (card->isKindOf("LuaDefensiveHorse")) {
            const LuaDefensiveHorse *lcard = qobject_cast<const LuaDefensiveHorse *>(card);
            Q_ASSERT(lcard != NULL);
            LuaDefensiveHorse_className2objectName.insert(lcard->getClassName(), lcard->objectName());
            LuaDefensiveHorses.insert(lcard->getClassName(), lcard->clone());
            LuaDefensiveHorses.insert(lcard->objectName(), lcard->clone());
        } else if (card->isKindOf("LuaTreasure")) {
            const LuaTreasure *lcard = qobject_cast<const LuaTreasure *>(card);
            Q_ASSERT(lcard != NULL);
            luaTreasure_className2objectName.insert(lcard->getClassName(), lcard->objectName());
			luaTreasures.insert(lcard->getClassName(), lcard->clone());
            luaTreasures.insert(lcard->objectName(), lcard->clone());
        } else {
            QString class_name = card->metaObject()->className();
			metaobjects.insert(class_name, card->metaObject());
			className2objectName.insert(class_name, card->objectName());
			metaobjects.insert(card->objectName(), card->metaObject());
        }
    }

    addSkills(package->getSkills());

    foreach (General *general, package->findChildren<General *>()) {
        addSkills(general->findChildren<const Skill *>());
        foreach (QString skill_name, general->getExtraSkillSet()) {
            if (skill_name.startsWith("#")) continue;
            foreach(const Skill *related, getRelatedSkills(skill_name))
                general->addSkill(related->objectName());
        }
        if (sp_convert_pairs.keys().contains(general->objectName())) {
            QStringList to_list(sp_convert_pairs.values(general->objectName()));
            const Skill *skill = new SPConvertSkill(general->objectName(), to_list.join("+"));
            addSkills(QList<const Skill *>() << skill);
            general->addSkill(skill->objectName());
        }
        generals.insert(general->objectName(), general);
        available_generals.insert(general->objectName(), general);
        if (isGeneralHidden(general->objectName())) continue;
        if ((general->isLord() && !removed_default_lords.contains(general->objectName()))
            || extra_default_lords.contains(general->objectName()))
            lord_list << general->objectName();
    }

    foreach(const QMetaObject *meta, package->getMetaObjects())
		metaobjects.insert(meta->className(), meta);
}

void Engine::addBanPackage(const QString &package_name)
{
    ban_package.insert(package_name);
}

QStringList Engine::getBanPackages() const
{
    if (qApp->arguments().contains("-server"))
        return Config.BanPackages;
    return ban_package.toList();
}

QList<const Package *> Engine::getPackages() const
{
    return findChildren<const Package *>();
}

Package *Engine::getPackage(const QString &package_name)
{
	return findChild<Package *>(package_name);
}

void Engine::setPackage(Package *package)
{
    package->setParent(this);
    sp_convert_pairs.unite(package->getConvertPairs());
    patterns.unite(package->getPatterns());
    related_skills.unite(package->getRelatedSkills());

    foreach (Skill *skill, package->findChildren<Skill *>()) {
        QString name = skill->objectName();
        foreach (QString sk_name, skill->getWakedSkills().split(",")) {
            if (!sk_name.startsWith("#") || related_skills.values(name).contains(sk_name)) continue;
            related_skills.insertMulti(name, sk_name);
        }
    }

    foreach (Card *card, package->findChildren<Card *>()) {
        if (card->getId()>=0||cards.contains(card)) continue;
		card->setId(cards.length());
        cards << card;

        if (card->isKindOf("LuaBasicCard")) {
            const LuaBasicCard *lcard = qobject_cast<const LuaBasicCard *>(card);
            Q_ASSERT(lcard != NULL);
            luaBasicCard_className2objectName.insert(lcard->getClassName(), lcard->objectName());
            luaBasicCards.insert(lcard->getClassName(), lcard->clone());
            luaBasicCards.insert(lcard->objectName(), lcard->clone());
        } else if (card->isKindOf("LuaTrickCard")) {
            const LuaTrickCard *lcard = qobject_cast<const LuaTrickCard *>(card);
            Q_ASSERT(lcard != NULL);
            luaTrickCard_className2objectName.insert(lcard->getClassName(), lcard->objectName());
            luaTrickCards.insert(lcard->getClassName(), lcard->clone());
            luaTrickCards.insert(lcard->objectName(), lcard->clone());
        } else if (card->isKindOf("LuaWeapon")) {
            const LuaWeapon *lcard = qobject_cast<const LuaWeapon *>(card);
            Q_ASSERT(lcard != NULL);
            luaWeapon_className2objectName.insert(lcard->getClassName(), lcard->objectName());
            luaWeapons.insert(lcard->getClassName(), lcard->clone());
            luaWeapons.insert(lcard->objectName(), lcard->clone());
        } else if (card->isKindOf("LuaArmor")) {
            const LuaArmor *lcard = qobject_cast<const LuaArmor *>(card);
            Q_ASSERT(lcard != NULL);
            luaArmor_className2objectName.insert(lcard->getClassName(), lcard->objectName());
            luaArmors.insert(lcard->getClassName(), lcard->clone());
            luaArmors.insert(lcard->objectName(), lcard->clone());
        } else if (card->isKindOf("LuaOffensiveHorse")) {
            const LuaOffensiveHorse *lcard = qobject_cast<const LuaOffensiveHorse *>(card);
            Q_ASSERT(lcard != NULL);
            LuaOffensiveHorse_className2objectName.insert(lcard->getClassName(), lcard->objectName());
            LuaOffensiveHorses.insert(lcard->getClassName(), lcard->clone());
            LuaOffensiveHorses.insert(lcard->objectName(), lcard->clone());
        } else if (card->isKindOf("LuaDefensiveHorse")) {
            const LuaDefensiveHorse *lcard = qobject_cast<const LuaDefensiveHorse *>(card);
            Q_ASSERT(lcard != NULL);
            LuaDefensiveHorse_className2objectName.insert(lcard->getClassName(), lcard->objectName());
            LuaDefensiveHorses.insert(lcard->getClassName(), lcard->clone());
            LuaDefensiveHorses.insert(lcard->objectName(), lcard->clone());
        } else if (card->isKindOf("LuaTreasure")) {
            const LuaTreasure *lcard = qobject_cast<const LuaTreasure *>(card);
            Q_ASSERT(lcard != NULL);
            luaTreasure_className2objectName.insert(lcard->getClassName(), lcard->objectName());
			luaTreasures.insert(lcard->getClassName(), lcard->clone());
            luaTreasures.insert(lcard->objectName(), lcard->clone());
        } else {
            QString class_name = card->metaObject()->className();
			metaobjects.insert(class_name, card->metaObject());
			className2objectName.insert(class_name, card->objectName());
			metaobjects.insert(card->objectName(), card->metaObject());
        }
    }

    foreach (const Skill *skill, package->getSkills()) {
        if (skills.contains(skill->objectName())) continue;
        skills.insert(skill->objectName(), skill);
        if (skill->inherits("ProhibitSkill"))
            prohibit_skills << qobject_cast<const ProhibitSkill *>(skill);
        else if (skill->inherits("ProhibitPindianSkill"))
            prohibitpindian_skills << qobject_cast<const ProhibitPindianSkill *>(skill);
        else if (skill->inherits("DistanceSkill"))
            distance_skills << qobject_cast<const DistanceSkill *>(skill);
        else if (skill->inherits("MaxCardsSkill"))
            maxcards_skills << qobject_cast<const MaxCardsSkill *>(skill);
        else if (skill->inherits("TargetModSkill"))
            targetmod_skills << qobject_cast<const TargetModSkill *>(skill);
        else if (skill->inherits("InvaliditySkill"))
            invalidity_skills << qobject_cast<const InvaliditySkill *>(skill);
        else if (skill->inherits("AttackRangeSkill"))
            attack_range_skills << qobject_cast<const AttackRangeSkill *>(skill);
        else if (skill->inherits("ViewAsEquipSkill"))
            view_as_equip_skills << qobject_cast<const ViewAsEquipSkill *>(skill);
		else if (skill->inherits("CardLimitSkill"))
            card_limit_skills << qobject_cast<const CardLimitSkill *>(skill);
        else if (skill->inherits("TriggerSkill")) {
            const TriggerSkill *trigger_skill = qobject_cast<const TriggerSkill *>(skill);
            if (trigger_skill && trigger_skill->isGlobal()) global_trigger_skills << trigger_skill;
        }
    }

    foreach (General *general, package->findChildren<General *>()) {
		foreach (const Skill *skill, general->findChildren<const Skill *>()) {
			if (skills.contains(skill->objectName())) continue;
			skills.insert(skill->objectName(), skill);
			if (skill->inherits("ProhibitSkill"))
				prohibit_skills << qobject_cast<const ProhibitSkill *>(skill);
			else if (skill->inherits("ProhibitPindianSkill"))
				prohibitpindian_skills << qobject_cast<const ProhibitPindianSkill *>(skill);
			else if (skill->inherits("DistanceSkill"))
				distance_skills << qobject_cast<const DistanceSkill *>(skill);
			else if (skill->inherits("MaxCardsSkill"))
				maxcards_skills << qobject_cast<const MaxCardsSkill *>(skill);
			else if (skill->inherits("TargetModSkill"))
				targetmod_skills << qobject_cast<const TargetModSkill *>(skill);
			else if (skill->inherits("InvaliditySkill"))
				invalidity_skills << qobject_cast<const InvaliditySkill *>(skill);
			else if (skill->inherits("AttackRangeSkill"))
				attack_range_skills << qobject_cast<const AttackRangeSkill *>(skill);
			else if (skill->inherits("ViewAsEquipSkill"))
				view_as_equip_skills << qobject_cast<const ViewAsEquipSkill *>(skill);
			else if (skill->inherits("CardLimitSkill"))
				card_limit_skills << qobject_cast<const CardLimitSkill *>(skill);
			else if (skill->inherits("TriggerSkill")) {
				const TriggerSkill *trigger_skill = qobject_cast<const TriggerSkill *>(skill);
				if (trigger_skill && trigger_skill->isGlobal()) global_trigger_skills << trigger_skill;
			}
		}
        foreach (QString skill_name, general->getExtraSkillSet()) {
            if (skill_name.startsWith("#")) continue;
            foreach(const Skill *related, getRelatedSkills(skill_name))
                general->addSkill(related->objectName());
        }
        if (sp_convert_pairs.keys().contains(general->objectName())) {
            QStringList to_list(sp_convert_pairs.values(general->objectName()));
            const Skill *skill = new SPConvertSkill(general->objectName(), to_list.join("+"));
            general->addSkill(skill->objectName());
			if (!skills.contains(skill->objectName())){
				skills.insert(skill->objectName(), skill);
				if (skill->inherits("ProhibitSkill"))
					prohibit_skills << qobject_cast<const ProhibitSkill *>(skill);
				else if (skill->inherits("ProhibitPindianSkill"))
					prohibitpindian_skills << qobject_cast<const ProhibitPindianSkill *>(skill);
				else if (skill->inherits("DistanceSkill"))
					distance_skills << qobject_cast<const DistanceSkill *>(skill);
				else if (skill->inherits("MaxCardsSkill"))
					maxcards_skills << qobject_cast<const MaxCardsSkill *>(skill);
				else if (skill->inherits("TargetModSkill"))
					targetmod_skills << qobject_cast<const TargetModSkill *>(skill);
				else if (skill->inherits("InvaliditySkill"))
					invalidity_skills << qobject_cast<const InvaliditySkill *>(skill);
				else if (skill->inherits("AttackRangeSkill"))
					attack_range_skills << qobject_cast<const AttackRangeSkill *>(skill);
				else if (skill->inherits("ViewAsEquipSkill"))
					view_as_equip_skills << qobject_cast<const ViewAsEquipSkill *>(skill);
				else if (skill->inherits("CardLimitSkill"))
					card_limit_skills << qobject_cast<const CardLimitSkill *>(skill);
				else if (skill->inherits("TriggerSkill")) {
					const TriggerSkill *trigger_skill = qobject_cast<const TriggerSkill *>(skill);
					if (trigger_skill && trigger_skill->isGlobal()) global_trigger_skills << trigger_skill;
				}
			}
        }
        generals.insert(general->objectName(), general);
        available_generals.insert(general->objectName(), general);
        if (isGeneralHidden(general->objectName())) continue;
        if ((general->isLord() && !removed_default_lords.contains(general->objectName()))
            || extra_default_lords.contains(general->objectName()))
            lord_list << general->objectName();
    }

    foreach(const QMetaObject *meta, package->getMetaObjects())
		metaobjects.insert(meta->className(), meta);
}

QStringList Engine::getZhinangCards() const
{
    return ZhinangCards;
}

void Engine::setZhinangCard(const QString &flag)
{
    if (flag.startsWith("-")){
		QString tag = tag.mid(1);
		if (ZhinangCards.contains(tag))
			ZhinangCards.removeOne(tag);
	}else if (!ZhinangCards.contains(flag))
		ZhinangCards << flag;
}

QString Engine::translate(const QString &to_translate) const
{
    QString res;
    foreach(QString str, to_translate.split("\\"))
		res.append(translations.value(str, str));
    return res;
}

QString Engine::initialTranslate(const QString &to_translate) const
{
    QString res;
    foreach(QString str, to_translate.split("\\"))
		res.append(engine_translations.value(str, str));
    return res;
}

int Engine::getRoleIndex() const
{
    if (ServerInfo.GameMode == "06_3v3" || ServerInfo.GameMode == "06_XMode")
        return 4;
    else if (ServerInfo.EnableHegemony)
        return 5;
	return 1;
}

const CardPattern *Engine::getPattern(const QString &name) const
{
    const CardPattern *ptn = patterns.value(name, NULL);
    if (ptn) return ptn;

    ExpPattern *expptn = new ExpPattern(name);
    patterns.insert(name, expptn);
    return expptn;
}

bool Engine::matchExpPattern(const QString &pattern, const Player *player, const Card *card) const
{
    ExpPattern p(pattern);
    return p.match(player, card);
}

Card::HandlingMethod Engine::getCardHandlingMethod(const QString &method_name) const
{
    if (method_name == "use")
        return Card::MethodUse;
    else if (method_name == "response")
        return Card::MethodResponse;
    else if (method_name == "discard")
        return Card::MethodDiscard;
    else if (method_name == "recast")
        return Card::MethodRecast;
    else if (method_name == "pindian")
        return Card::MethodPindian;
    else if (method_name == "ignore")
        return Card::MethodIgnore;
    else if (method_name == "effect")
        return Card::MethodEffect;
    else {
        Q_ASSERT(false);
        return Card::MethodNone;
    }
}

QList<const Skill *> Engine::getRelatedSkills(const QString &skill_name) const
{
    QList<const Skill *> skills;
    foreach(QString name, related_skills.values(skill_name))
        skills << getSkill(name);
    return skills;
}

const Skill *Engine::getMainSkill(const QString &skill_name) const
{
    if (!skill_name.startsWith("#") || related_skills.keys().contains(skill_name))
		return getSkill(skill_name);
    foreach (QString key, related_skills.keys())
		if (related_skills.values(key).contains(skill_name))
			return getSkill(key);
    return getSkill(skill_name);
}

const General *Engine::getGeneral(const QString &name) const
{
    return generals.value(name, NULL);
}

int Engine::getGeneralCount(bool include_banned, const QString &kingdom) const
{
    int total = 0;
    QHashIterator<QString, const General *> itor(generals);
    while (itor.hasNext()) {
        bool isBanned = false;
        itor.next();
        const General *general = itor.value();
        if ((!kingdom.isEmpty() && general->getKingdom() != kingdom)
                || isGeneralHidden(general->objectName()))
            continue;

        if (getBanPackages().contains(general->getPackage()))
            isBanned = true;
        else if (ServerInfo.GameMode == "03_1v2" && Config.value("Banlist/Doudizhu").toStringList().contains(general->objectName()))
            isBanned = true;
        else if (ServerInfo.GameMode == "04_2v2" && Config.value("Banlist/Happy2v2").toStringList().contains(general->objectName()))
            isBanned = true;
        else if (((isNormalGameMode(ServerInfo.GameMode) && ServerInfo.GameMode != "03_1v2" && ServerInfo.GameMode != "04_2v2")
            || ServerInfo.GameMode.contains("_mini_")
            || ServerInfo.GameMode == "custom_scenario")
            && Config.value("Banlist/Roles").toStringList().contains(general->objectName()))
            isBanned = true;
        else if (ServerInfo.Enable2ndGeneral && BanPair::isBanned(general->objectName()))
            isBanned = true;
        else if (ServerInfo.EnableBasara
            && Config.value("Banlist/Basara").toStringList().contains(general->objectName()))
            isBanned = true;
        else if (ServerInfo.EnableHegemony
            && Config.value("Banlist/Hegemony").toStringList().contains(general->objectName()))
            isBanned = true;
        if (include_banned || !isBanned)
            total++;
    }

    // special case for neo standard package
    if (getBanPackages().contains("standard") && !getBanPackages().contains("nostal_standard")) {
        if (kingdom.isEmpty() || kingdom == "wei")
            ++total; // zhenji
        if (kingdom.isEmpty() || kingdom == "shu")
            ++total; // zhugeliang
        if (kingdom.isEmpty() || kingdom == "wu")
            total += 2; // suanquan && sunshangxiang
    }

    return total;
}

void Engine::registerRoom(QObject *room)
{
    m_mutex.lock();
    m_rooms[QThread::currentThread()] = room;
    m_mutex.unlock();
}

void Engine::unregisterRoom()
{
    m_mutex.lock();
    m_rooms.remove(QThread::currentThread());
    m_mutex.unlock();
}

QObject *Engine::currentRoomObject()
{
    QObject *room;
    m_mutex.lock();
    room = m_rooms[QThread::currentThread()];
    Q_ASSERT(room);
    m_mutex.unlock();
    return room;
}

Room *Engine::currentRoom()
{
    QObject *roomObject = currentRoomObject();
    Room *room = qobject_cast<Room *>(roomObject);
    Q_ASSERT(room);
    return room;
}

RoomState *Engine::currentRoomState()
{
    QObject *roomObject = currentRoomObject();
    Room *room = qobject_cast<Room *>(roomObject);
    if (room) return room->getRoomState();
    else {
        Client *client = qobject_cast<Client *>(roomObject);
        Q_ASSERT(client);
        return client->getRoomState();
    }
}

QString Engine::getCurrentCardUsePattern()
{
    return currentRoomState()->getCurrentCardUsePattern();
}

CardUseStruct::CardUseReason Engine::getCurrentCardUseReason()
{
    return currentRoomState()->getCurrentCardUseReason();
}

QString Engine::findConvertFrom(const QString &general_name) const
{
    foreach (QString general, sp_convert_pairs.keys()) {
        if (sp_convert_pairs.values(general).contains(general_name))
            return general;
    }
    return QString();
}

bool Engine::isGeneralHidden(const QString &general_name) const
{
    const General *general = getGeneral(general_name);
    if (!general) return true;
    return (general->isHidden() && !removed_hidden_generals.contains(general_name))
        || extra_hidden_generals.contains(general_name);
}

WrappedCard *Engine::getWrappedCard(int cardId)
{
    Card *card = getCard(cardId);
    WrappedCard *wrappedCard = qobject_cast<WrappedCard *>(card);
    Q_ASSERT(wrappedCard && wrappedCard->getId() == cardId);
    return wrappedCard;
}

Card *Engine::getCard(int cardId, bool )
{
    if (cardId < 0 || cardId >= cards.length())
        return NULL;
    QObject *room = currentRoomObject();/*
    Q_ASSERT(room || !need_Q_ASSERT);
    if (!room && !need_Q_ASSERT) return NULL;
    Room *serverRoom = qobject_cast<Room *>(room);
    if (serverRoom) {
        return serverRoom->getCard(cardId);
    } else {
        Client *clientRoom = qobject_cast<Client *>(room);
        Q_ASSERT(clientRoom || !need_Q_ASSERT);
        if (!need_Q_ASSERT && !clientRoom) return NULL;
        return clientRoom->getCard(cardId);
    }*/
	if(room){
		Room *serverRoom = qobject_cast<Room *>(room);
		if(serverRoom) return serverRoom->getCard(cardId);
        Client *clientRoom = qobject_cast<Client *>(room);
		if(clientRoom) return clientRoom->getCard(cardId);
	}
	return NULL;
}

const Card *Engine::getEngineCard(int cardId) const
{
    if (cardId != Card::S_UNKNOWN_CARD_ID && cardId > -1 && cardId < cards.length())
        return cards[cardId];
    return NULL;
}

Card *Engine::cloneCard(const Card *card) const
{
    Card *result = cloneCard(card->getClassName(), card->getSuit(), card->getNumber(), card->getFlags());
    if (result){
		result->setId(card->getEffectiveId());
		result->setObjectName(card->objectName());
		result->setSkillName(card->getSkillName(false));
	}
    return result;
}

Card *Engine::cloneCard(const QString &name, Card::Suit suit, int number, const QStringList &flags) const
{
	QString c_name = name;
	if (name=="normal_slash") c_name = "slash";
    const QMetaObject *meta = metaobjects.value(c_name, NULL);
    if (!meta) meta = metaobjects.value(className2objectName.key(c_name, QString()), NULL);
    Card *card = NULL;
    if (meta) {
        QObject *card_obj = meta->newInstance(Q_ARG(Card::Suit, suit), Q_ARG(int, number));
        card_obj->setObjectName(className2objectName.value(c_name, c_name));
        card = qobject_cast<Card *>(card_obj);
    }
    if (!card) {
        if (luaBasicCard_className2objectName.keys().contains(c_name)) {
            const LuaBasicCard *lcard = luaBasicCards.value(c_name, NULL);
            if (lcard) card = lcard->clone(suit, number);
        } else if (luaBasicCard_className2objectName.values().contains(c_name)) {
            QString class_name = luaBasicCard_className2objectName.key(c_name, c_name);
            const LuaBasicCard *lcard = luaBasicCards.value(class_name, NULL);
            if (lcard) card = lcard->clone(suit, number);
        } else if (luaTrickCard_className2objectName.keys().contains(c_name)) {
            const LuaTrickCard *lcard = luaTrickCards.value(c_name, NULL);
            if (lcard) card = lcard->clone(suit, number);
        } else if (luaTrickCard_className2objectName.values().contains(c_name)) {
            QString class_name = luaTrickCard_className2objectName.key(c_name, c_name);
            const LuaTrickCard *lcard = luaTrickCards.value(class_name, NULL);
            if (lcard) card = lcard->clone(suit, number);
        } else if (luaWeapon_className2objectName.keys().contains(c_name)) {
            const LuaWeapon *lcard = luaWeapons.value(c_name, NULL);
            if (lcard) card = lcard->clone(suit, number);
        } else if (luaWeapon_className2objectName.values().contains(c_name)) {
            QString class_name = luaWeapon_className2objectName.key(c_name, c_name);
            const LuaWeapon *lcard = luaWeapons.value(class_name, NULL);
            if (lcard) card = lcard->clone(suit, number);
        } else if (luaArmor_className2objectName.keys().contains(c_name)) {
            const LuaArmor *lcard = luaArmors.value(c_name, NULL);
            if (lcard) card = lcard->clone(suit, number);
        } else if (luaArmor_className2objectName.values().contains(c_name)) {
            QString class_name = luaArmor_className2objectName.key(c_name, c_name);
            const LuaArmor *lcard = luaArmors.value(class_name, NULL);
            if (lcard) card = lcard->clone(suit, number);
        } else if (LuaOffensiveHorse_className2objectName.keys().contains(c_name)) {
            const LuaOffensiveHorse *lcard = LuaOffensiveHorses.value(c_name, NULL);
            if (lcard) card = lcard->clone(suit, number);
        } else if (LuaOffensiveHorse_className2objectName.values().contains(c_name)) {
            QString class_name = LuaOffensiveHorse_className2objectName.key(c_name, c_name);
            const LuaOffensiveHorse *lcard = LuaOffensiveHorses.value(class_name, NULL);
            if (lcard) card = lcard->clone(suit, number);
        } else if (LuaDefensiveHorse_className2objectName.keys().contains(c_name)) {
            const LuaDefensiveHorse *lcard = LuaDefensiveHorses.value(c_name, NULL);
            if (lcard) card = lcard->clone(suit, number);
        } else if (LuaDefensiveHorse_className2objectName.values().contains(c_name)) {
            QString class_name = LuaDefensiveHorse_className2objectName.key(c_name, c_name);
            const LuaDefensiveHorse *lcard = LuaDefensiveHorses.value(class_name, NULL);
            if (lcard) card = lcard->clone(suit, number);
        } else if (luaTreasure_className2objectName.keys().contains(c_name)) {
            const LuaTreasure *lcard = luaTreasures.value(c_name, NULL);
            if (lcard) card = lcard->clone(suit, number);
        } else if (luaTreasure_className2objectName.values().contains(c_name)) {
            QString class_name = luaTreasure_className2objectName.key(c_name, c_name);
            const LuaTreasure *lcard = luaTreasures.value(class_name, NULL);
            if (lcard) card = lcard->clone(suit, number);
        }
    }
    if (card){
		card->clearFlags();
		foreach(QString flag, flags)
			card->setFlags(flag);
	}
    return card;
}

SkillCard *Engine::cloneSkillCard(const QString &name) const
{
    const QMetaObject *meta = metaobjects.value(name, NULL);
    if (meta) {
        QObject *card_obj = meta->newInstance();
        SkillCard *card = qobject_cast<SkillCard *>(card_obj);
        return card;
    } else
        return NULL;
}

#ifndef USE_BUILDBOT
QString Engine::getVersionNumber() const
{
    return "20231222";
}
#endif

QString Engine::getVersion() const
{
    QString version_number = getVersionNumber();
    QString mod_name = getMODName();
    if (mod_name == "official") return version_number;
    else return QString("%1:%2").arg(version_number).arg(mod_name);
}

QString Engine::getVersionName() const
{
    return "V2";
}

QString Engine::getMODName() const
{
    return "official";
}

QStringList Engine::getExtensions() const
{
    QStringList extensions;
    QList<const Package *> packages = findChildren<const Package *>();
    foreach (const Package *package, packages) {
        if (package->inherits("Scenario")) continue;
        extensions << package->objectName();
    }
    return extensions;
}

QStringList Engine::getKingdoms() const
{
    static QStringList kingdoms;
    if (kingdoms.isEmpty())
        kingdoms = GetConfigFromLuaState(lua, "kingdoms").toStringList();

    return kingdoms;
}

QColor Engine::getKingdomColor(const QString &kingdom) const
{
    static QMap<QString, QColor> color_map;
    if (color_map.isEmpty()) {
        QVariantMap map = GetValueFromLuaState(lua, "config", "kingdom_colors").toMap();
        QMapIterator<QString, QVariant> itor(map);
        while (itor.hasNext()) {
            itor.next();
            QColor color(itor.value().toString());
            if (!color.isValid()) {
                qWarning("Invalid color for kingdom %s", qPrintable(itor.key()));
                color = QColor(128, 128, 128);
            }
            color_map[itor.key()] = color;
        }
        Q_ASSERT(!color_map.isEmpty());
    }

    return color_map.value(kingdom);
}

QMap<QString, QColor> Engine::getSkillTypeColorMap() const
{
    static QMap<QString, QColor> color_map;
    if (color_map.isEmpty()) {
        QVariantMap map = GetValueFromLuaState(lua, "config", "skill_type_colors").toMap();
        QMapIterator<QString, QVariant> itor(map);
        while (itor.hasNext()) {
            itor.next();
            QColor color(itor.value().toString());
            if (!color.isValid()) {
                qWarning("Invalid color for skill type %s", qPrintable(itor.key()));
                color = QColor(128, 128, 128);
            }
            color_map[itor.key()] = color;
        }
        Q_ASSERT(!color_map.isEmpty());
    }

    return color_map;
}

QStringList Engine::getChattingEasyTexts() const
{
    static QStringList easy_texts;
    if (easy_texts.isEmpty())
        easy_texts = GetConfigFromLuaState(lua, "easy_text").toStringList();

    return easy_texts;
}

QString Engine::getSetupString() const
{
    int timeout = Config.OperationNoLimit ? 0 : Config.OperationTimeout;
    QString flags;
    if (Config.RandomSeat)
        flags.append("R");
    if (Config.EnableCheat)
        flags.append("C");
    if (Config.EnableCheat && Config.FreeChoose)
        flags.append("F");
    if (Config.Enable2ndGeneral)
        flags.append("S");
    if (Config.EnableSame)
        flags.append("T");
    if (Config.EnableBasara)
        flags.append("B");
    if (Config.EnableHegemony)
        flags.append("H");
    if (Config.EnableAI)
        flags.append("A");
    if (Config.DisableChat)
        flags.append("M");

    if (Config.MaxHpScheme == 1)
        flags.append("1");
    else if (Config.MaxHpScheme == 2)
        flags.append("2");
    else if (Config.MaxHpScheme == 3)
        flags.append("3");
    else if (Config.MaxHpScheme == 0) {
        char c = Config.Scheme0Subtraction + 5 + 'a'; // from -5 to 12
        flags.append(c);
    }

    QString server_name = Config.ServerName.toUtf8().toBase64();
    QStringList setup_items;
    QString mode = Config.GameMode;
    if (mode == "02_1v1")
        mode = mode + Config.value("1v1/Rule", "2013").toString();
    else if (mode == "06_3v3")
        mode = mode + Config.value("3v3/OfficialRule", "2013").toString();
    setup_items << server_name
        << mode
        << QString::number(timeout)
        << QString::number(Config.NullificationCountDown)
        << Sanguosha->getBanPackages().join("+")
        << flags;

    return setup_items.join(":");
}

QMap<QString, QString> Engine::getAvailableModes() const
{
    return modes;
}

QString Engine::getModeName(const QString &mode) const
{
    if (modes.contains(mode)) return modes.value(mode);
    else return tr("%1 [Scenario mode]").arg(translate(mode));
}

int Engine::getPlayerCount(const QString &mode) const
{
    if (modes.contains(mode) || isNormalGameMode(mode)) { // hidden pz settings?
		if (mode_roles.contains(mode))
			return mode_roles.value(mode).length();
		QRegExp rx("(\\d+)");
        int index = rx.indexIn(mode);
        if (index != -1)
            return rx.capturedTexts().first().toInt();
    } else {
        // scenario mode
        const Scenario *scenario = getScenario(mode);
        Q_ASSERT(scenario);
        return scenario->getPlayerCount();
    }
    return -1;
}

QString Engine::getRoles(const QString &mode) const
{
    if (mode == "02_1v1")
        return "ZN";
    else if (mode == "03_1v2")
        return "ZFF";
    else if (mode == "04_2v2")
        return "CFFC";
    else if (mode == "04_1v3" || mode == "04_boss")
        return "ZFFF";
    else if (mode == "05_ol")
        return "ZCCFF";
    else if (mode == "06_ol")
        return "ZCCFFF";
    else if (mode == "08_defense")
        return "CCCCFFFF";
	if (mode_roles.contains(mode))
		return mode_roles.value(mode);

    int n = getPlayerCount(mode);
    if (modes.contains(mode) || isNormalGameMode(mode)) { // hidden pz settings?
        static const char *table1[] = {
            "",
            "",

            "ZF", // 2
            "ZFN", // 3
            "ZNFF", // 4
            "ZCFFN", // 5
            "ZCFFFN", // 6
            "ZCCFFFN", // 7
            "ZCCFFFFN", // 8
            "ZCCCFFFFN", // 9
            "ZCCCFFFFFN" // 10
        };

        static const char *table2[] = {
            "",
            "",

            "ZF", // 2
            "ZFN", // 3
            "ZNFF", // 4
            "ZCFFN", // 5
            "ZCFFNN", // 6
            "ZCCFFFN", // 7
            "ZCCFFFNN", // 8
            "ZCCCFFFFN", // 9
            "ZCCCFFFFNN" // 10
        };

        const char **table = mode.endsWith("d") ? table2 : table1;
        QString rolechar = table[n];
        if (mode.endsWith("z"))
            rolechar.replace("N", "C");
        else if (Config.EnableHegemony) {
            rolechar.replace("F", "N");
            rolechar.replace("C", "N");
        }
        return rolechar;
    } else if (mode.startsWith("@")) {
        if (n == 8)
            return "ZCCCNFFF";
        else if (n == 6)
            return "ZCCNFF";
    } else {
        const Scenario *scenario = getScenario(mode);
        if (scenario) return scenario->getRoles();
    }
    return QString();
}

QStringList Engine::getRoleList(const QString &mode) const
{
    QStringList role_list;
    QString roles = getRoles(mode);
    for (int i = 0; roles[i] != '\0'; i++) {
        switch (roles[i].toLatin1()) {
        case 'Z': role_list << "lord"; break;
        case 'C': role_list << "loyalist"; break;
        case 'N': role_list << "renegade"; break;
        case 'F': role_list << "rebel"; break;
        }
    }
    return role_list;
}

int Engine::getCardCount() const
{
    return cards.length();
}

QStringList Engine::getLords(bool contain_banned) const
{
    QStringList lords;
    QStringList general_names = getLimitedGeneralNames();

    // add intrinsic lord
    foreach (QString lord, lord_list) {
        if (!general_names.contains(lord))
            continue;
        if (!contain_banned) {
            if (ServerInfo.GameMode.endsWith("p")
                || ServerInfo.GameMode.endsWith("pd")
                || ServerInfo.GameMode.endsWith("pz")
                || ServerInfo.GameMode.contains("_mini_")
                || ServerInfo.GameMode == "custom_scenario")
                if (Config.value("Banlist/Roles", "").toStringList().contains(lord))
                    continue;
            if (Config.Enable2ndGeneral && BanPair::isBanned(lord))
                continue;
        }
        lords << lord;
    }

    return lords;
}

QStringList Engine::getRandomLords() const
{
    QStringList banlist_ban;
    if (Config.EnableBasara)
        banlist_ban = Config.value("Banlist/Basara").toStringList();

    if (Config.GameMode == "zombie_mode")
        banlist_ban.append(Config.value("Banlist/Zombie").toStringList());
    else if (Config.GameMode == "03_1v2")
        banlist_ban.append(Config.value("Banlist/Doudizhu").toStringList());
    else if (Config.GameMode == "04_2v2")
        banlist_ban.append(Config.value("Banlist/Happy2v2").toStringList());
    else if (isNormalGameMode(Config.GameMode))
        banlist_ban.append(Config.value("Banlist/Roles").toStringList());

    QStringList lords;

    foreach (QString alord, getLords()) {
        if (banlist_ban.contains(alord)) continue;
        lords << alord;
    }

    int lord_num = Config.value("LordMaxChoice", -1).toInt();
    if (lord_num != -1 && lord_num < lords.length()) {
        int to_remove = lords.length() - lord_num;
        for (int i = 0; i < to_remove; i++) {
            lords.removeAt(qrand() % lords.length());
        }
    }

    QStringList nonlord_list;
    foreach (QString nonlord, generals.keys()) {
        if (isGeneralHidden(nonlord) || lord_list.contains(nonlord)) continue;
        const General *general = generals.value(nonlord);
        if (getBanPackages().contains(general->getPackage()))
            continue;
        if (Config.Enable2ndGeneral && BanPair::isBanned(general->objectName()))
            continue;
        if (banlist_ban.contains(general->objectName()))
            continue;

        nonlord_list << nonlord;
    }

    godLottery(nonlord_list);

    qShuffle(nonlord_list);

    int i;
    int extra = Config.value("NonLordMaxChoice", 2).toInt();
    if (lord_num == 0 && extra == 0)
        extra = 1;
    for (i = 0; i < extra; i++) {
        lords << nonlord_list.at(i);
        if (i == nonlord_list.length() - 1) break;
    }

    return lords;
}

QStringList Engine::getLimitedGeneralNames(const QString &kingdom, bool available) const
{
	QStringList ban, general_names;
    QString mode = ServerInfo.GameMode;
	if (mode == "03_1v2")
		ban << Config.value("Banlist/Doudizhu").toStringList();
	if (mode == "04_2v2")
		ban << Config.value("Banlist/Happy2v2").toStringList();
	if (mode == "02_1v1")
		ban << Config.value("Banlist/1v1").toStringList();
	if ((isNormalGameMode(mode) && mode != "03_1v2" && mode != "04_2v2") || mode.contains("_mini_") || mode == "custom_scenario")
		ban << Config.value("Banlist/Roles").toStringList();
	if (ServerInfo.EnableBasara)
		ban << Config.value("Banlist/Basara").toStringList();
	if (ServerInfo.EnableHegemony)
		ban << Config.value("Banlist/Hegemony").toStringList();
	QHash<QString, const General *> Generals;
	if (available) Generals = available_generals;
	else Generals = generals;
    QHashIterator<QString, const General *> itor(Generals);
    while (itor.hasNext()) {
        itor.next();
        if (ban.contains(itor.key())) continue;
        const General *gen = itor.value();
        if ((kingdom.isEmpty() || gen->getKingdoms().split("+").contains(kingdom))
            && !isGeneralHidden(itor.key()) && !getBanPackages().contains(gen->getPackage()))
            general_names << itor.key();
    }

    // special case for neo standard package
    if (getBanPackages().contains("standard") && !getBanPackages().contains("nostal_standard")) {
        if (kingdom.isEmpty() || kingdom == "wei")
            general_names << "zhenji";
        if (kingdom.isEmpty() || kingdom == "shu")
            general_names << "zhugeliang";
        if (kingdom.isEmpty() || kingdom == "wu")
            general_names << "sunquan" << "sunshangxiang";
    }

    return general_names;
}

QStringList Engine::getSlashNames() const
{
    QStringList slashs;
    foreach (int id, getRandomCards()) {
        const Card *card = getEngineCard(id);
        if (!card->isKindOf("Slash")) continue;
        QString name = card->objectName();
        if (slashs.contains(name)) continue;
        slashs << name;
    }
    return slashs;
}

bool Engine::hasCard(const QString &name) const
{
    if (name.isEmpty()) return false;
    foreach (int id, getRandomCards()) {
        QString card_name = getEngineCard(id)->objectName();
        if (card_name == name)
            return true;
    }
    return false;
}

QStringList Engine::getRandomGenerals(int count, const QSet<QString> &ban_set, const QString &kingdom) const
{
    QStringList all_generals = getLimitedGeneralNames(kingdom);
    Q_ASSERT(all_generals.count() >= count);

    QSet<QString> general_set = all_generals.toSet();
    if (Config.EnableBasara)
        general_set = general_set.subtract(Config.value("Banlist/Basara", "").toStringList().toSet());
    if (Config.EnableHegemony)
        general_set = general_set.subtract(Config.value("Banlist/Hegemony", "").toStringList().toSet());
    if (ServerInfo.GameMode == "04_boss")
        general_set = general_set.subtract(Config.value("Banlist/BossMode", "").toStringList().toSet());
    if (ServerInfo.GameMode == "03_1v2")
        general_set = general_set.subtract(Config.value("Banlist/Doudizhu", "").toStringList().toSet());
    if (ServerInfo.GameMode == "04_2v2")
        general_set = general_set.subtract(Config.value("Banlist/Happy2v2", "").toStringList().toSet());
    if (ServerInfo.GameMode == "05_ol")
        general_set = general_set.subtract(Config.value("Banlist/05_ol", "").toStringList().toSet());
    if (ServerInfo.GameMode == "06_ol")
        general_set = general_set.subtract(Config.value("Banlist/06_ol", "").toStringList().toSet());

    if ((isNormalGameMode(ServerInfo.GameMode) && ServerInfo.GameMode != "03_1v2" && ServerInfo.GameMode != "04_2v2")
        || ServerInfo.GameMode.contains("_mini_") || ServerInfo.GameMode == "custom_scenario")
        general_set.subtract(Config.value("Banlist/Roles", "").toStringList().toSet());

    godLottery(general_set);

    all_generals = general_set.subtract(ban_set).toList();
    qShuffle(all_generals);

	QString general_names;
    QStringList general_list;
	foreach (QString general_name, all_generals.mid(0, all_generals.length())) {
		if(general_names.contains(general_name.split("_").last())) continue;
		general_list << general_name;
		if (general_list.length()>=count) break;
		general_names = general_list.join("|");
	}
    return general_list;
}

QList<int> Engine::getRandomCards(bool derivative) const
{
    bool exclude_disaters = false, using_2012_3v3 = false, using_2013_3v3 = false, challengedeveloper = false;

    if (Config.GameMode == "06_3v3") {
        using_2012_3v3 = (Config.value("3v3/OfficialRule", "2013").toString() == "2012");
        using_2013_3v3 = (Config.value("3v3/OfficialRule", "2013").toString() == "2013");
        exclude_disaters = !Config.value("3v3/UsingExtension", false).toBool() || Config.value("3v3/ExcludeDisasters", true).toBool();
    }

    if (Config.GameMode == "04_1v3")
        exclude_disaters = true;

    if (Config.GameMode == "challengedeveloper")
        challengedeveloper = true;

    QList<int> list;
    foreach (Card *card, cards) {
        if (card->objectName().startsWith("__")) continue;
        if (!derivative && card->objectName().startsWith("_")) continue;
        if (challengedeveloper && card->objectName() == "god_salvation") continue;

        card->clearFlags();

        bool removed = false;
        foreach (QString banned_pattern, Config.value("Banlist/Cards").toStringList()) {
            if (matchExpPattern(banned_pattern, NULL, card)) {
                removed = true;
                break;
            }
        }
        if (removed)
            continue;

        if (exclude_disaters && card->isKindOf("Disaster"))
            continue;

        if (card->getPackage() == "New3v3Card" && (using_2012_3v3 || using_2013_3v3))
            list << card->getId();
        else if (card->getPackage() == "New3v3_2013Card" && using_2013_3v3)
            list << card->getId();

        if (Config.GameMode == "02_1v1" && !Config.value("1v1/UsingCardExtension", false).toBool()) {
            if (card->getPackage() == "New1v1Card")
                list << card->getId();
            continue;
        }

        if (Config.GameMode == "06_3v3" && !Config.value("3v3/UsingExtension", false).toBool()
            && card->getPackage() != "standard_cards" && card->getPackage() != "standard_ex_cards")
            continue;
        if (!getBanPackages().contains(card->getPackage()))
            list << card->getId();
    }
    if (using_2012_3v3 || using_2013_3v3)
        list.removeOne(98);
    if (using_2013_3v3) {
        list.removeOne(53);
        list.removeOne(54);
    }

    qShuffle(list);

    return list;
}

QString Engine::getRandomGeneralName() const
{
    return generals.keys().at(qrand() % generals.size());
}

void Engine::playSystemAudioEffect(const QString &name, bool superpose) const
{
    playAudioEffect(QString("audio/system/%1.ogg").arg(name), superpose);
}

void Engine::playAudioEffect(const QString &filename, bool superpose) const
{
#ifdef AUDIO_SUPPORT
    if (!Config.EnableEffects||filename.isNull()||!QFile::exists(filename))
        return;
    Audio::play(filename, superpose);
#endif
}

void Engine::setAudioType(const QString &general_name, const QString &filename, const QString &types)
{
    audio_type[filename][general_name] = types;
}

int Engine::revisesAudioType(const QString &general_name, const QString &filename, int type) const
{
    QHash<QString, QString> rats = audio_type[filename];
	foreach (QString rat, rats.keys()) {
		if (general_name.startsWith(rat)){
			QStringList ras = rats.value(rat).split(",");
			if (type<0||type>ras.length())
				return ras[qrand()%ras.length()].toInt();
			return ras[type-1].toInt();
		}
	}
	return type;
}

void Engine::playSkillAudioEffect(const QString &skill_name, int index, bool superpose) const
{
    const Skill *skill = skills.value(skill_name, NULL);
    if (skill)
        skill->playAudioEffect(index, superpose);
}

const Skill *Engine::getSkill(const QString &skill_name) const
{
    return skills.value(skill_name, NULL);
}

const Skill *Engine::getSkill(const EquipCard *equip) const
{
    const Skill *skill;
    if (equip == NULL)
        skill = NULL;
    else
        skill = /*Sanguosha->*/getSkill(equip->objectName());

    return skill;
}

QStringList Engine::getSkillNames() const
{
    return skills.keys();
}

Skill *Engine::getRealSkill(const QString &skill_name)
{
    const Skill *skill = getSkill(skill_name);
	if (skill) return const_cast<Skill *>(skill);
	return NULL;
}

const TriggerSkill *Engine::getTriggerSkill(const QString &skill_name) const
{
    const Skill *skill = getSkill(skill_name);
    if (skill)
        return qobject_cast<const TriggerSkill *>(skill);
    return NULL;
}

const ViewAsSkill *Engine::getViewAsSkill(const QString &skill_name) const
{
    const Skill *skill = getSkill(skill_name);
    if (!skill) return NULL;

    if (skill->inherits("ViewAsSkill"))
        return qobject_cast<const ViewAsSkill *>(skill);
    else if (skill->inherits("TriggerSkill")) {
        const TriggerSkill *trigger_skill = qobject_cast<const TriggerSkill *>(skill);
        return trigger_skill->getViewAsSkill();
    } else
        return NULL;
}

const ViewAsEquipSkill *Engine::getViewAsEquipSkill(const QString &skill_name) const
{
    const Skill *skill = getSkill(skill_name);
    if (skill)
        return qobject_cast<const ViewAsEquipSkill *>(skill);
    else
        return NULL;
}

const CardLimitSkill *Engine::getCardLimitSkill(const QString &skill_name) const
{
    const Skill *skill = getSkill(skill_name);
    if (skill)
        return qobject_cast<const CardLimitSkill *>(skill);
    return NULL;
}

const ProhibitSkill *Engine::isProhibited(const Player *from, const Player *to, const Card *card, const QList<const Player *> &others) const
{
    foreach (const ProhibitSkill *skill, prohibit_skills) {
        if (skill->isProhibited(from, to, card, others))
            return skill;
    }
    return NULL;
}

const ProhibitPindianSkill *Engine::isPindianProhibited(const Player *from, const Player *to) const
{
    foreach (const ProhibitPindianSkill *skill, prohibitpindian_skills) {
        if (skill->isPindianProhibited(from, to))
            return skill;
    }
    return NULL;
}

const CardLimitSkill *Engine::isCardLimited(const Player *player, const Card *card, Card::HandlingMethod method, bool isHandcard) const
{
    QString method_name;
    if (method == Card::MethodUse) method_name = "use";
    else if (method == Card::MethodResponse) method_name = "response";
    else if (method == Card::MethodDiscard) method_name = "discard";
    else if (method == Card::MethodRecast) method_name = "recast";
    else if (method == Card::MethodPindian) method_name = "pindian";
    else if (method == Card::MethodIgnore) method_name = "ignore";
    else if (method == Card::MethodEffect) method_name = "effect";
	else return NULL;

    if (card->inherits("SkillCard") && method == card->getHandlingMethod()) {
        foreach (int card_id, card->getSubcards()) {
            const Card *c = Sanguosha->getCard(card_id);
            foreach (const CardLimitSkill *skill, card_limit_skills) {
                if (skill->limitList(player,c).contains(method_name)){
					QString pattern = skill->limitPattern(player,c);
					if (isHandcard) pattern.replace("hand", ".");
					ExpPattern p(pattern);
					if (p.match(player,c)) return skill;
				}
            }
        }
    } else {
        foreach (const CardLimitSkill *skill, card_limit_skills) {
            if (skill->limitList(player,card).contains(method_name)){
				QString pattern = skill->limitPattern(player,card);
				if (isHandcard) pattern.replace("hand", ".");
				ExpPattern p(pattern);
				if (p.match(player,card)) return skill;
			}
        }
    }
    return NULL;
}

int Engine::correctDistance(const Player *from, const Player *to, bool fixed) const
{
	int correct = 0;
	if (fixed){
		foreach (const DistanceSkill *skill, distance_skills) {
            int f = skill->getFixed(from, to);
            if (f > correct) correct = f;
		}
	}else{
		foreach (const DistanceSkill *skill, distance_skills) {
			correct += skill->getCorrect(from, to);
		}
	}
	return correct;
}

int Engine::correctMaxCards(const Player *target, bool fixed) const
{
    if (fixed) {
        int max = -1;
        foreach (const MaxCardsSkill *skill, maxcards_skills) {
            int f = skill->getFixed(target);
            if (f > max) max = f;
        }
        return max;
    } else {
        int extra = 0;
        foreach(const MaxCardsSkill *skill, maxcards_skills)
            extra += skill->getExtra(target);
        return extra;
    }
    return 0;
}

int Engine::correctCardTarget(const TargetModSkill::ModType type, const Player *from, const Card *card, const Player *to) const
{
    int x = 0;
	QStringList subcardNames;
	if (card->isVirtualCard()){
        foreach (int id, card->getSubcards()) {
            subcardNames << Sanguosha->getCard(id)->objectName();
		}
	}

    if (type == TargetModSkill::Residue) {
        foreach (const TargetModSkill *skill, targetmod_skills) {
			if (subcardNames.contains(skill->objectName())) continue;
			ExpPattern p(skill->getPattern());
            if (p.match(from, card)) {
                int residue = skill->getResidueNum(from, card, to);
                if (residue >= 998) return residue;
                x += residue;
            }
        }
    } else if (type == TargetModSkill::DistanceLimit) {
        foreach (const TargetModSkill *skill, targetmod_skills) {
			if (subcardNames.contains(skill->objectName())) continue;
            ExpPattern p(skill->getPattern());
            if (p.match(from, card)) {
                int distance_limit = skill->getDistanceLimit(from, card, to);
                if (distance_limit >= 998) return distance_limit;
                x += distance_limit;
            }
        }
    } else if (type == TargetModSkill::ExtraTarget) {
		foreach (const TargetModSkill *skill, targetmod_skills) {
			if (subcardNames.contains(skill->objectName())) continue;
            ExpPattern p(skill->getPattern());
            if (p.match(from, card))
                x += skill->getExtraTargetNum(from, card);
        }
    }

    return x;
}

bool Engine::correctSkillValidity(const Player *player, const Skill *skill) const
{
    foreach (const InvaliditySkill *is, invalidity_skills) {
        if (!is->isSkillValid(player, skill))
            return false;
    }
    return true;
}

int Engine::correctAttackRange(const Player *target, bool include_weapon, bool fixed) const
{
    if (fixed) {
		int extra = -1;
		foreach (const AttackRangeSkill *skill, attack_range_skills) {
            int f = skill->getFixed(target, include_weapon);
            if (f > extra)
                extra = f;
		}
		return extra;
	} else {
		int extra = 0;
		foreach (const AttackRangeSkill *skill, attack_range_skills) {
            extra += skill->getExtra(target, include_weapon);
        }
		return extra;
    }
}

QString Engine::removeNumberInQString(const QString &str) const
{
    QString _str;
    for (int i = 0; i < str.length(); i++) {
        if (QString(str[i]).toInt() > 0)
            break;
        else
            _str.append(str[i]);
    }
    return _str;
}

#ifdef LOGNETWORK
void Engine::handleNetworkMessage(QString s)
{
    QTextStream out(&logFile);
    out << s << "\n";
}
#endif // LOGNETWORK

void Engine::godLottery(QStringList &list) const
{
	qDebug("godLottery");
    if(!getBanPackages().contains("god"))
        return;

    QList<const Package *> packages = getPackages();
	foreach(const Package *package, packages) {
        if(package->objectName()=="god") {
            QList<General*> generals=package->findChildren<General*>();
            General *general;
            qsrand(QDateTime::currentMSecsSinceEpoch());
            Config.beginGroup("godlottery");
            foreach (general, generals) {
                int p=Config.value(general->objectName(),0).toInt();
                if(qrand()%10000 < p) {
                    list.append(general->objectName());
                    qDebug((general->objectName()+"被抽中").toUtf8().data());
                }
                else
                    qDebug((general->objectName()+"没中").toUtf8().data());
            }
            Config.endGroup();
            break;
        }
    }
}

void Engine::godLottery(QSet<QString> &generalSet) const
{
	QStringList list = generalSet.toList();
	godLottery(list);
	generalSet = list.toSet();
}