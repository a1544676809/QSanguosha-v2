#include "gamerule.h"
//#include "serverplayer.h"
#include "room.h"
//#include "standard.h"
//#include "maneuvering.h"
#include "engine.h"
#include "settings.h"
#include "json.h"
#include "roomthread.h"
#include "wrapped-card.h"

GameRule::GameRule(QObject *)
    : TriggerSkill("game_rule")
{
    //@todo: this setParent is illegitimate in QT and is equivalent to calling
    // setParent(NULL). So taking it off at the moment until we figure out
    // a way to do it.
    //setParent(parent);

    events << GameReady
		<< TurnStart << EventPhaseStart << EventPhaseProceeding << EventPhaseEnd << EventPhaseChanging
        << ChangeSlash
        << PreCardUsed << CardUsed << TargetSpecified << CardFinished << CardEffected
        << PreCardResponded << CardResponded
        << TrickCardCanceling
        << HpChanged
        << EventLoseSkill << EventAcquireSkill
        << AskForPeaches << AskForPeachesDone << BuryVictim << GameOverJudge
        << SlashHit << SlashEffected << SlashProceed
        << ConfirmDamage << DamageCaused << DamageDone << DamageComplete
        << StartJudge << FinishRetrial << FinishJudge
        << ChoiceMade
        << CardsMoveOneTime;
}

bool GameRule::triggerable(const ServerPlayer *) const
{
    return true;
}

int GameRule::getPriority(TriggerEvent) const
{
    return 0;
}

void GameRule::onPhaseProceed(ServerPlayer *player, Room *room) const
{
    switch (player->getPhase()) {
    case Player::PhaseNone: {
        Q_ASSERT(false);
    }
    case Player::RoundStart:{
        break;
    }
    case Player::Start: {
        break;
    }
    case Player::Judge: {
		QList<int> jids;
        QList<const Card *> tricks = player->getJudgingArea();
        while (tricks.length()>0 && player->isAlive()) {
            const Card *trick = tricks.takeLast();
			if (jids.contains(trick->getEffectiveId())) continue;
			jids << trick->getEffectiveId();
            CardMoveReason reason(CardMoveReason::S_MASK_BASIC_REASON, QString(), player->objectName(), trick->getSkillName(), QString());
			reason.m_extraData = trick;
            room->moveCardTo(trick, NULL, Player::PlaceTable, reason, true);
            if (!room->cardEffect(trick, NULL, player)) trick->onNullified(player);
			tricks = player->getJudgingArea();
        }
        break;
    }
    case Player::Draw: {
        int num = 2;
        if (player->hasFlag("Global_FirstRound")) {
            room->setPlayerFlag(player, "-Global_FirstRound");
            if (room->getMode() == "02_1v1") num--;
        }
        QVariant data = num;
        room->getThread()->trigger(DrawNCards, room, player, data);
        if (data.toInt() > 0) player->drawCards(data.toInt(), "draw_phase");
        room->getThread()->trigger(AfterDrawNCards, room, player, data);
        break;
    }
    case Player::Play: {
        int continuing = 0;
		while (player->isAlive()) {
            CardUseStruct card_use;
			card_use.card = NULL;
            room->activate(player, card_use);
            if (card_use.card&&continuing<9)
				if (room->useCard(card_use, true)) continuing = 0;
				else continuing++;//防止无限询问
            else
				break;
        }
        break;
    }
    case Player::Discard: {
        int handcard_num = player->getHandcardNum();
		foreach (const Card *c, player->getHandcards()) {
			if (player->isCardLimited(c, Card::MethodIgnore))
				handcard_num--;
		}
        int discard_num = handcard_num - player->getMaxCards();
        if (discard_num > 0)
            room->askForDiscard(player, "gamerule", discard_num, discard_num);
        break;
    }
    case Player::Finish: {
        break;
    }
    case Player::NotActive:{
        break;
    }
    }
}

bool GameRule::trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
{
    if (room->getTag("SkipGameRule").toBool()) {
        room->removeTag("SkipGameRule");
        return false;
    }

    // Handle global events
    if (!player) {
        if (triggerEvent == GameReady) {
            ServerPlayer *lord = room->getLord();
			if (room->getMode() == "04_boss") {
                int difficulty = Config.value("BossModeDifficulty", 0).toInt();
                if ((difficulty & (1 << GameRule::BMDIncMaxHp)) > 0) {
                    foreach (ServerPlayer *p, room->getPlayers()) {
                        if (p->isLord()) continue;
                        int m = p->getMaxHp() + 2;
                        p->setProperty("maxhp", m);
                        p->setProperty("hp", m);
                        room->broadcastProperty(p, "maxhp");
                        room->broadcastProperty(p, "hp");
                    }
                }
            }else if (room->getMode() == "03_1v2" && lord)
                room->handleAcquireDetachSkills(lord, "feiyang|bahu");
            foreach (ServerPlayer *player, room->getPlayers()) {
                const General *general = player->getGeneral();
                Q_ASSERT(general != NULL);
                if (general->getKingdoms().split("+").length() > 1)
                    room->setPlayerProperty(player, "kingdom", room->askForKingdom(player, general->objectName() + "_ChooseKingdom")); 
				if (Sanguosha->getBanPackages().contains("Godlailailai")){
                    if (general->getKingdom() == "god" && player->getGeneralName() != "anjiang"
                        && !player->getGeneralName().startsWith("boss_") && !room->getScenario())
                        room->setPlayerProperty(player, "kingdom", room->askForKingdom(player,"gamerule_god"));
                }
                foreach (const Skill *skill, player->getVisibleSkillList()) {
                    if (skill->isLimitedSkill() && !skill->getLimitMark().isEmpty()
                        && (!skill->isLordSkill() || player->hasLordSkill(skill->objectName())))
                        room->setPlayerMark(player, skill->getLimitMark(), 1);
                }
            }
			if (room->getMode() == "06_ol") {
                room->setPlayerProperty(lord, "hp", lord->getHp() - 1);
                room->setPlayerProperty(lord, "maxhp", lord->getMaxHp() - 1);
				foreach (ServerPlayer *p, room->getPlayers()) {
					foreach (int id, room->getDrawPile()) {
						const Card *c = Sanguosha->getCard(id);
						if ((c->objectName() == "god_horse" && p->getGeneralName().endsWith("shencaocao"))
							|| (c->objectName() == "god_sword" && p->getGeneralName().endsWith("shenzhaoyun"))
							|| (c->objectName() == "god_hat" && p->getGeneralName().endsWith("shensimayi"))
							|| (c->objectName() == "god_diagram" && p->getGeneralName().endsWith("shenzhugeliang"))
							|| (c->objectName() == "god_qin" && p->getGeneralName().endsWith("shenzhouyu"))
							|| (c->objectName() == "god_pao" && p->getGeneralName().endsWith("shenlvmeng"))
							|| (c->objectName() == "god_halberd" && p->getGeneralName().endsWith("shenlvbu"))
							|| (c->objectName() == "god_double_sword" && p->getGeneralName().endsWith("shenliubei"))
							|| (c->objectName() == "god_deer" && p->getGeneralName().endsWith("shenluxun"))
							|| (c->objectName() == "god_bow" && p->getGeneralName().endsWith("shenganning"))
							|| (c->objectName() == "god_axe" && p->getGeneralName().endsWith("shenzhangliao"))
							|| (c->objectName() == "god_edict" && p->getGeneralName().endsWith("shencaopi"))
							|| (c->objectName() == "god_headdress" && p->getGeneralName().endsWith("shenzhenji"))
							|| (c->objectName() == "god_blade" && p->getGeneralName().endsWith("shenguanyu"))) {
							room->moveCardTo(c, p, Player::PlaceEquip, CardMoveReason(CardMoveReason::S_REASON_PUT, p->objectName(), "gamerule", QString()));
						}
					}
				}/*
				int n = 1;
				foreach (ServerPlayer *p, room->getPlayers()) {
					Player *peo = (Player *)p;
					if (n > 1) {
						peo->setSeat(n);
						++n;
					} else if (p->getRole() == "rebel") {
						peo->setSeat(n);
						++n;
					} else
						room->addPlayerMark(p, "stop");
				}
				foreach (ServerPlayer *p, room->getPlayers()) {
					Player *peo = (Player *)p;
					if (n == 7) {
						break;
					} else if (n > 1) {
						peo->setSeat(n);
						++n;
					}
				}*/
			}
			if (room->getMode() == "05_ol") {
                room->setPlayerProperty(lord, "hp", lord->getHp() - 1);
                room->setPlayerProperty(lord, "maxhp", lord->getMaxHp() - 1);/*
				int n = 1;
				foreach (ServerPlayer *p, room->getPlayers()) {
					Player *peo = (Player *)p;
					if (n > 1) {
						peo->setSeat(n);
						++n;
					} else if (p->getRole() == "rebel") {
						peo->setSeat(n);
						++n;
					} else
						room->addPlayerMark(p, "stop");
				}
				foreach (ServerPlayer *p, room->getPlayers()) {
					Player *peo = (Player *)p;
					if (n == 6) {
						break;
					} else if (n > 1) {
						peo->setSeat(n);
						++n;
					}
				}*/
			}
            QList<int> n_list;
            room->setTag("FirstRound", true);
            bool kof_mode = room->getMode() == "02_1v1" && Config.value("1v1/Rule", "2013").toString() != "Classical";
            foreach (ServerPlayer *p, room->getPlayers()) {
                int n = kof_mode ? p->getMaxHp() : 4;
				if (room->getMode() == "06_ol")
					n = p->isLord() ? 8 : 4;
				else if (room->getMode() == "05_ol")
					n = p->getRole() == "rebel" ? 5 : 4;
                QVariant data = n;
                room->getThread()->trigger(DrawInitialCards, room, p, data);
                n_list << data.toInt();
            }
            room->drawCards(room->getPlayers(), n_list, "InitialHandCards");

            int luck = Config.value("LuckCardTimes").toInt();
            if (luck != 0) room->askForLuckCard();

            foreach (ServerPlayer *p, room->getAlivePlayers()) {
                QList<int> hands = p->handCards();
                room->setPlayerProperty(p, "InitialHandCards", IntList2StringList(hands).join("+"));
            }

            int i = 0;
            foreach (ServerPlayer *p, room->getPlayers()) {
                QVariant _nlistati = n_list.at(i);
                room->getThread()->trigger(AfterDrawInitialCards, room, p, _nlistati);
                i++;
            }
			
        }
        return false;
    }

    switch (triggerEvent) {
    case TurnStart: {
        //player = room->getCurrent();
        if (room->getTag("FirstRound").toBool()) {
            room->setTag("FirstRound", false);
            room->setPlayerFlag(player, "Global_FirstRound");
            foreach(ServerPlayer *p, room->getAllPlayers())
                room->getThread()->trigger(GameStart, room, p);
			foreach (int id, room->getDrawPile())
				Sanguosha->getCard(id)->setFlags("-visible");
        }
        LogMessage log;
        log.type = "$AppendSeparator";
		room->sendLog(log);
        room->addPlayerMark(player, "Global_TurnCount");
        room->setPlayerMark(player, "damage_point_round", 0);
        if (room->getTag("Global_ExtraTurn" + player->objectName()).toBool()){
            room->setPlayerMark(player, "@extra_turn", 1);
		} else if (player == room->getAlivePlayers().first()) {
			QVariant rsdata = room->getTag("TurnLengthCount");
			if(player->getMark("TurnLengthCount")==rsdata.toInt()){
				rsdata = rsdata.toInt()+1;
				room->setTag("TurnLengthCount", rsdata);
				room->doBroadcastNotify(QSanProtocol::S_COMMAND_ADD_ROUND, rsdata);
				foreach(ServerPlayer *p, room->getAllPlayers()){
					room->getThread()->trigger(RoundStart, room, p, rsdata);
					p->addMark("TurnLengthCount");
				}
			}
        }
        if (room->getMode() == "04_boss" && player->isLord()) {
            int turn = player->getMark("Global_TurnCount");
            if (turn == 1)
                room->doLightbox("BossLevelA\\ 1 \\BossLevelB", 2000, 100);
            LogMessage log2;
            log2.type = "#BossTurnCount";
            log2.from = player;
            log2.arg = QString::number(turn);
            room->sendLog(log2);
            int level = room->getTag("BossModeLevel").toInt();
            int limit = Config.value("BossModeTurnLimit", 70).toInt();
            if (limit >= 0 && level < Config.BossLevel && player->getMark("Global_TurnCount") > limit)
                room->gameOver("lord");
        }
        if (player->faceUp()) {
            room->addPlayerMark(player, "Global_TurnCount2");  //这个标记是真正进行的回合数，被翻面了不增加
			QVariant rsdata = room->getTag("TurnLengthCount");
            room->getThread()->trigger(TurnStarted, room, player, rsdata);
			room->setPlayerFlag(player,"CurrentPlayer");
            player->play();
        } else
            player->turnOver();

        if (room->getTag("Global_ExtraTurn"+player->objectName()).toBool())
            room->setPlayerMark(player, "@extra_turn", 0);
		else if (player->getNextAlive() == room->getAlivePlayers().first()) {
			QVariant rsdata = room->getTag("TurnLengthCount");
			if(player->getMark("TurnLengthCount")==rsdata.toInt()){
				foreach(ServerPlayer *p, room->getAllPlayers())
					room->getThread()->trigger(RoundEnd, room, p, rsdata);
				foreach (ServerPlayer *p, room->getPlayers()) {
					foreach (QString mark, p->getMarkNames()) {
						if (mark.endsWith("_lun"))
							room->setPlayerMark(p, mark, 0);
					}
					foreach (const Card *c, p->getHandcards() + p->getEquips()) {
						foreach (const QString &tip, c->getTips(false)) {
							if (tip.endsWith("_lun"))
								room->setCardTip(c->getId(), "-" + tip);
						}
					}
				}
			}
		}
        break;
    }
    case EventPhaseStart: {
        if (player->getPhase() == Player::RoundStart)
            player->breakYinniState();
        break;
    }
    case EventPhaseProceeding: {
        onPhaseProceed(player, room);
        break;
    }
    case EventPhaseEnd: {
        ServerPlayer *current = room->getCurrent();
        if (player->getPhase() == Player::Play) {
            int ana = player->usedTimes("Analeptic");
            room->addPlayerHistory(player, ".");
            if (ana > 0)
                room->addPlayerHistory(player, "Analeptic", ana);

            foreach (ServerPlayer *p, room->getAllPlayers(true)) {
                foreach (QString mark, p->getMarkNames()) {
                    if (mark.endsWith("-PlayClear"))
                        room->setPlayerMark(p, mark, 0);
                    else if (current == p && mark.endsWith("-SelfPlayClear"))
                        room->setPlayerMark(p, mark, 0);
                }
            }
        }
        QString phase = QString::number(player->getPhase());
        foreach (ServerPlayer *p, room->getAllPlayers(true)) {
            foreach (QString mark, p->getMarkNames()) {
                if (mark.endsWith("-" + phase + "Clear"))
                    room->setPlayerMark(p, mark, 0);
                else if (current == p && mark.endsWith("-Self" + phase + "Clear"))
                    room->setPlayerMark(p, mark, 0);
            }
        }
        break;
    }
    case EventPhaseChanging: {
        PhaseChangeStruct change = data.value<PhaseChangeStruct>();
        if (change.to == Player::RoundStart) {
            QStringList skilllist = player->property("NextTurnSkill").toStringList();
            if (!skilllist.isEmpty()) {
                QStringList lose;
                room->setPlayerProperty(player, "NextTurnSkill", QVariant());
                foreach (QString str, skilllist) {
                    QString st = "NextTurnSkill_" + str;
                    foreach (QString strr, player->property(st.toStdString().c_str()).toStringList()) {
                        if (player->hasSkill(strr, true)) lose << "-" + strr;
                    }
                    room->setPlayerProperty(player, st.toStdString().c_str(), QVariant());
                }
                if (!lose.isEmpty())
                    room->handleAcquireDetachSkills(player, lose.join("|"));
            }
        }
		ServerPlayer *current = room->getCurrent();
        if (change.to == Player::NotActive) {
            room->addPlayerHistory(player, "Analeptic", 0);

            room->setPlayerProperty(player, "ExtraMaxCards_OneTurn", 0);
            room->setPlayerProperty(player, "ExtraAttackRange_OneTurn", 0);
            room->setPlayerProperty(player, "ExtraSlashCishu_OneTurn", 0);
            room->setPlayerProperty(player, "ExtraSlashJuli_OneTurn", 0);
            room->setPlayerProperty(player, "ExtraSlashMubiao_OneTurn", 0);
            room->setPlayerProperty(player, "ExtraDistance_From_OneTurn", 0);
            room->setPlayerProperty(player, "ExtraDistance_To_OneTurn", 0);
            room->setPlayerProperty(player, "ExtraFixedMaxCards_OneTurn", 0);

            room->setPlayerFlag(player, ".");
            room->clearPlayerCardLimitation(player, true);
            foreach (ServerPlayer *p, room->getAllPlayers(true)) {
				if (p->getMark("drank") > 0) {
					if (p->isAlive()) {
						LogMessage log;
						log.type = "#UnsetDrankEndOfTurn";
						log.from = player;
						log.to << p;
						room->sendLog(log);
					}
					room->setPlayerMark(p, "drank", 0);
				}
                foreach (QString mark, p->getMarkNames()) {
                    if (mark.endsWith("-Clear")||mark.endsWith("-PlayClear")||(current==p&&(mark.endsWith("-SelfClear")||mark.endsWith("-SelfPlayClear"))))
                        room->setPlayerMark(p, mark, 0);
                }
				p->tag.remove("Suijiyingbian");
                foreach (const Card *c, p->getHandcards() + p->getEquips()) {
                    foreach (const QString &tip, c->getTips(false)) {
                        if (tip.endsWith("-Clear"))
                            room->setCardTip(c->getId(), "-" + tip);
                        else if (current == p && tip.endsWith("-SelfClear"))
                            room->setCardTip(c->getId(), "-" + tip);
                    }
                    if (c->getSkillName()=="suijiyingbian"){
						QList<const Card *> suijiyingbians;
                        suijiyingbians << c;
						room->filterCards(p, suijiyingbians, true);
					}
                }
            }
			QStringList skilllist = player->tag["god_speelSkills"].toStringList();
			if (!skilllist.isEmpty()){
				player->tag.remove("god_speelSkills");
				foreach (QString sk, skilllist){
					room->removePlayerMark(player,"Qingcheng"+sk);
					room->removePlayerMark(player,"&god_speel+:+"+sk);
				}
			}
            skilllist = player->property("OneTurnSkill").toStringList();
            if (!skilllist.isEmpty()) {
                room->setPlayerProperty(player, "OneTurnSkill", QVariant());
                QStringList lose;
                foreach (QString str, skilllist) {
                    QString st = "OneTurnSkill_" + str;
                    foreach (QString strr, player->property(st.toStdString().c_str()).toStringList())
                        if (player->hasSkill(strr, true)) lose << "-" + strr;
                    room->setPlayerProperty(player, st.toStdString().c_str(), QVariant());
                }
                if (!lose.isEmpty())
                    room->handleAcquireDetachSkills(player, lose.join("|"));
            }
        } else if (change.to == Player::Play) {
            int ana = player->usedTimes("Analeptic");
            room->addPlayerHistory(player, ".");
            if (ana > 0)
                room->addPlayerHistory(player, "Analeptic", ana);
            room->setPlayerMark(player, "damage_point_play_phase", 0);
        }

        QString phase = QString::number(int(change.from));
        foreach (ServerPlayer *p, room->getAllPlayers(true)) {
            foreach (QString mark, p->getMarkNames()) {
                if (mark.endsWith("-"+phase+"Clear")||(current == p && mark.endsWith("-Self"+phase+"Clear")))
                    room->setPlayerMark(p, mark, 0);
				if (change.from == Player::Play && mark.endsWith("-PlayClear"))
					room->setPlayerMark(p, mark, 0);
            }
        }
        break;
    }
    case ChangeSlash: {
        if (data.canConvert<CardUseStruct>()) {
            CardUseStruct card_use = data.value<CardUseStruct>();
			if (card_use.from->getKingdom()=="god"&&card_use.card->objectName()=="slash"&&!Sanguosha->getBanPackages().contains("Godlailailai")){
				Card *gs = Sanguosha->cloneCard("_god_slash");
				gs->setSkillName("_god_effect");
				gs->addSubcard(card_use.card);
				gs->deleteLater();
				card_use.card = gs;
                data = QVariant::fromValue(card_use);
			}
			if (card_use.from->getMark("drank") > 0) {
				room->setCardFlag(card_use.card, "drank");
				card_use.card->setTag("drank", card_use.from->getMark("drank"));
				room->setPlayerMark(card_use.from, "drank", 0);
			}
        }
        break;
    }
    case PreCardUsed: {
        if (data.canConvert<CardUseStruct>()) {
            CardUseStruct card_use = data.value<CardUseStruct>();
            if (card_use.from->hasFlag("Global_ForbidSurrender")) {
                card_use.from->setFlags("-Global_ForbidSurrender");
                room->doNotify(card_use.from, QSanProtocol::S_COMMAND_ENABLE_SURRENDER, QVariant(true));
            }
            if (card_use.card->hasFlag("JINGYIN"))
                card_use.card->setFlags("-JINGYIN");
            else if (card_use.card->hasFlag("YUANBEN")) {
                card_use.card->setFlags("-YUANBEN");
                card_use.from->broadcastSkillInvoke(card_use.card->objectName());
            } else
                card_use.from->broadcastSkillInvoke(card_use.card);
            if (card_use.m_isOwnerUse && card_use.from->hasSkill(card_use.card->getSkillName()))
                room->notifySkillInvoked(card_use.from, card_use.card->getSkillName());
            if (card_use.card->hasFlag("RemoveFromHistory")) {
                room->setCardFlag(card_use.card, "-RemoveFromHistory");
                if (card_use.m_addHistory) {
                    card_use.m_addHistory = false;
                    room->addPlayerHistory(card_use.from, card_use.card->getClassName(), -1);
                    data = QVariant::fromValue(card_use);
                }
            }
			if (player->hasFlag("CurrentPlayer")&&card_use.card->getSkillName()!="suijiyingbian"
				&&(card_use.card->isKindOf("BasicCard")||card_use.card->isNDTrick())){
				foreach (const Card *c, player->getHandcards()) {
					if (c->isKindOf("Suijiyingbian")||c->isKindOf("ZhizheSuijiyingbian")||c->getSkillName()=="suijiyingbian"){
						Card *clone = Sanguosha->cloneCard(card_use.card->objectName(),c->getSuit(),c->getNumber());
						clone->setSkillName("suijiyingbian");
						WrappedCard *w_card = Sanguosha->getWrappedCard(c->getId());
						w_card->takeOver(clone);
						room->notifyUpdateCard(player,c->getId(),w_card);
					}
				}
				player->tag["Suijiyingbian"] = QVariant::fromValue(card_use.card->objectName());
			}
			if (QFile::exists("image/system/emotion/"+card_use.card->objectName()+"/0.png"))
				room->setEmotion(player, card_use.card->objectName());
        }
        break;
    }
    case CardUsed: {
        if (data.canConvert<CardUseStruct>()) {
            CardUseStruct card_use = data.value<CardUseStruct>();

            if (card_use.card->hasPreAction()) card_use.card->doPreAction(room, card_use);
            if (!card_use.card->isVirtualCard() && card_use.card->getTypeId()>0 && card_use.card->getSkillName().isEmpty()) {
				QString yingbian = Sanguosha->getEngineCard(card_use.card->getId())->property("YingBianEffects").toString();
                bool directly = player->getMark("YingBianDirectlyEffective") > 0;
				if (yingbian.startsWith("yb_fujia")) {
					bool fujia = true;
					foreach (ServerPlayer *p, room->getAlivePlayers()) {
						if (p->getHandcardNum() > player->getHandcardNum()) {
							fujia = false;
							break;
						}
					}
					if (fujia || directly) {
						if (yingbian == "yb_fujia1") {
							LogMessage log;
							log.type = "#FuJia1NoRespond";
							log.from = player;
							log.card_str = card_use.card->toString();
							log.arg = "yb_fujia1";
							room->sendLog(log);

							card_use.no_respond_list << "_ALL_TARGETS";
						} else if (yingbian == "yb_fujia2") {
							if (card_use.to.length() > 1) {
								player->tag["yb_fujia2_data"] = data;
								ServerPlayer *reduce = room->askForPlayerChosen(player, card_use.to, "yb_fujia2", "yb_fujia2-reduce:" + card_use.card->objectName(), true);
								player->tag.remove("yb_fujia2_data");
								if (reduce) {
									LogMessage log;
									log.type = "#QiaoshuiRemove";
									log.from = player;
									log.to << reduce;
									log.card_str = card_use.card->toString();
									log.arg = "yb_fujia2";
									room->sendLog(log);
									room->doAnimate(1, player->objectName(), reduce->objectName());
									card_use.to.removeOne(reduce);
								}
							}
						}
					}
				} else if (yingbian.startsWith("yb_kongchao")&&(directly||player->isKongcheng())){
					if (yingbian == "yb_kongchao1")
						player->drawCards(1, "yb_kongchao1");
					else if (yingbian == "yb_kongchao2") {
						if (card_use.whocard && !card_use.whocard->isKindOf("SkillCard")) {
							if (room->CardInPlace(card_use.whocard, Player::PlaceTable)) {
								if (card_use.card->isKindOf("Nullification")) {
									if (!card_use.whocard->isKindOf("DelayedTrick"))
										room->obtainCard(player, card_use.whocard);
								} else
									room->obtainCard(player, card_use.whocard);
							}
						}
					} else if (yingbian == "yb_kongchao3") {
						ServerPlayer *add = NULL;
						player->tag["yb_kongchao3_data"] = data;
						if (card_use.card->isKindOf("Collateral")) {
							QStringList tos;
							tos.append(card_use.card->toString());
							foreach(ServerPlayer *t, card_use.to)
								tos.append(t->objectName());
							room->setPlayerProperty(card_use.from, "extra_collateral", tos.join("+"));
							room->askForUseCard(card_use.from, "@@extra_collateral", "@qiaoshui-add:::collateral");
							room->setPlayerProperty(card_use.from, "extra_collateral", QString());
							add = card_use.from->tag["ExtraCollateralTarget"].value<ServerPlayer *>();
							card_use.from->tag.remove("ExtraCollateralTarget");
						} else {
							QList<ServerPlayer *> adds = room->getCardTargets(card_use.from, card_use.card, card_use.to);
							if (!adds.isEmpty())
								add = room->askForPlayerChosen(player, adds, "yb_kongchao3", "yb_kongchao3-add:" + card_use.card->objectName(), true);
						}
						player->tag.remove("yb_kongchao3_data");
						if (add) {
							LogMessage log;
							log.type = "#QiaoshuiAdd";
							log.from = player;
							log.to << add;
							log.card_str = card_use.card->toString();
							log.arg = "yb_kongchao3";
							room->sendLog(log);
							room->doAnimate(QSanProtocol::S_ANIMATE_INDICATE, player->objectName(), add->objectName());
							card_use.to.append(add);
							room->sortByActionOrder(card_use.to);
						}
					}
				} else if (yingbian.startsWith("yb_canqu")&&(directly||player->getHp()==1)) {
					if (yingbian == "yb_canqu1")
						room->setCardFlag(card_use.card, "yb_canqu1_add_damage");
					else if (yingbian == "yb_canqu2") {
						ServerPlayer *add = NULL;
						player->tag["yb_canqu2_data"] = data;
						if (card_use.card->isKindOf("Collateral")) {
							QStringList tos;
							tos.append(card_use.card->toString());
							foreach(ServerPlayer *t, card_use.to)
								tos.append(t->objectName());
							room->setPlayerProperty(card_use.from, "extra_collateral", tos.join("+"));
							room->askForUseCard(card_use.from, "@@extra_collateral", "@qiaoshui-add:::collateral");
							room->setPlayerProperty(card_use.from, "extra_collateral", QString());
							add = card_use.from->tag["ExtraCollateralTarget"].value<ServerPlayer *>();
							card_use.from->tag.remove("ExtraCollateralTarget");
						} else {
							QList<ServerPlayer *> adds = room->getCardTargets(card_use.from, card_use.card, card_use.to);
							if (!adds.isEmpty())
								add = room->askForPlayerChosen(player, adds, "yb_canqu2", "yb_canqu2-add:" + card_use.card->objectName(), true);
						}
						player->tag.remove("yb_canqu2_data");
						if (add) {
							LogMessage log;
							log.type = "#QiaoshuiAdd";
							log.from = player;
							log.to << add;
							log.card_str = card_use.card->toString();
							log.arg = "yb_canqu2";
							room->sendLog(log);
							room->doAnimate(QSanProtocol::S_ANIMATE_INDICATE, player->objectName(), add->objectName());
							card_use.to.append(add);
							room->sortByActionOrder(card_use.to);
						}
					}
                }
            }
            RoomThread *thread = room->getThread();
            if (card_use.from && !card_use.to.isEmpty()) {
				data = QVariant::fromValue(card_use);
                thread->trigger(TargetSpecifying, room, card_use.from, data);
                card_use = data.value<CardUseStruct>();
                QList<ServerPlayer *> targets = card_use.to;
                foreach (ServerPlayer *to, card_use.to) {
                    if (targets.contains(to)) {
                        thread->trigger(TargetConfirming, room, to, data);
                        targets = data.value<CardUseStruct>().to;
                    }
                }
                card_use = data.value<CardUseStruct>();
            }
            try {
                if (card_use.card->isKindOf("Slash")) {
                    QVariantList jink_list = card_use.from->tag["Jink_"+card_use.card->toString()].toList();
                    for (int i=jink_list.size();i<card_use.to.length();i++) jink_list.append(QVariant(1));
                    card_use.from->tag["Jink_"+card_use.card->toString()] = QVariant::fromValue(jink_list);
                }
                if (card_use.from && !card_use.to.isEmpty()) {
					data = QVariant::fromValue(card_use);
                    thread->trigger(TargetSpecified, room, card_use.from, data);
                    foreach(ServerPlayer *p, room->getAllPlayers())
                        thread->trigger(TargetConfirmed, room, p, data);
					card_use = data.value<CardUseStruct>();
                }
                room->setTag("cardUseStruct"+card_use.card->toString(),QVariant::fromValue(card_use));
                card_use.card->use(room, card_use.from, card_use.to);
            }
            catch (TriggerEvent triggerEvent) {
                if (triggerEvent == TurnBroken || triggerEvent == StageChange)
                    card_use.from->tag.remove("Jink_" + card_use.card->toString());
                throw triggerEvent;
            }
        }
        break;
    }
    case TargetSpecified: {
        CardUseStruct use = data.value<CardUseStruct>();

		if (!use.card->isVirtualCard() && use.card->getTypeId()>0 && use.card->getSkillName().isEmpty()) {
			QString yingbian = Sanguosha->getEngineCard(use.card->getEffectiveId())->property("YingBianEffects").toString();
			if (yingbian.startsWith("yb_zhuzhan")) {
				bool buff = use.from->getMark("YingBianDirectlyEffective") > 0;
				if (!buff) {
					QString pattern = "BasicCard";
					if (use.card->isKindOf("TrickCard")) pattern = "TrickCard";
					else if (use.card->isKindOf("EquipCard")) pattern = "EquipCard";
					foreach (ServerPlayer *p, room->getOtherPlayers(use.from)) {
						if (use.to.contains(p) || !p->canDiscard(p, "h")) continue;
						p->tag["yb_zhuzhan_data"] = data;
						const Card *discard = room->askForDiscard(p, yingbian, 1, 1, true, false, "yb_zhuzhan-discard:" + use.card->objectName(), pattern);
						p->tag.remove("yb_zhuzhan_data");
						if (discard) {
							buff = true;
							break;
						}
					}
				}
				if (buff) {
					if (yingbian == "yb_zhuzhan1")
						room->setCardFlag(use.card, "yb_zhuzhan1_buff");
					else if (yingbian == "yb_zhuzhan2" && use.from->isAlive()) {
						QList<ServerPlayer *> adds = room->getCardTargets(use.from, use.card, use.to);
						if (!adds.isEmpty()) {
							ServerPlayer *add = NULL;
							player->tag["yb_zhuzhan2_data"] = data;
							if (use.card->isKindOf("Collateral")) {
								QStringList tos;
								tos.append(use.card->toString());
								foreach(ServerPlayer *t, use.to)
									tos.append(t->objectName());
								room->setPlayerProperty(use.from, "extra_collateral", tos.join("+"));
								room->askForUseCard(use.from, "@@extra_collateral", "@qiaoshui-add:::collateral");
								room->setPlayerProperty(use.from, "extra_collateral", QString());
								add = use.from->tag["ExtraCollateralTarget"].value<ServerPlayer *>();
								use.from->tag.remove("ExtraCollateralTarget");
							} else
								add = room->askForPlayerChosen(player, adds, "yb_zhuzhan2", "yb_zhuzhan2-add:" + use.card->objectName(), true);
							player->tag.remove("yb_zhuzhan2_data");
							if (add) {
								LogMessage log;
								log.type = "#QiaoshuiAdd";
								log.from = player;
								log.to << add;
								log.card_str = use.card->toString();
								log.arg = "yb_zhuzhan2";
								room->sendLog(log);
								room->doAnimate(QSanProtocol::S_ANIMATE_INDICATE, player->objectName(), add->objectName());
								use.to.append(add);
								room->sortByActionOrder(use.to);
								data = QVariant::fromValue(use);
							}
						}
					}
                }
            }
        }
        if (use.card->isKindOf("Slash")) {
            if (use.card->hasFlag("SlashIgnoreArmor")) {
                room->setCardFlag(use.card, "-SlashIgnoreArmor");
                foreach (ServerPlayer *p, use.to)
                    p->addQinggangTag(use.card);
            }
            if (use.card->hasFlag("SlashNoRespond")) {
                room->setCardFlag(use.card, "-SlashNoRespond");
                use.no_respond_list << "_ALL_TARGETS";
                data = QVariant::fromValue(use);
            }
            if (use.card->hasFlag("SlashNoOffset")) {
                room->setCardFlag(use.card, "-SlashNoOffset");
                use.no_offset_list << "_ALL_TARGETS";
                data = QVariant::fromValue(use);
            }
        }
        break;
    }
    case CardFinished: {
        CardUseStruct use = data.value<CardUseStruct>();
        room->clearCardFlag(use.card);

        if (use.from) {
            QStringList users = room->getTag("CurrentCardUsers_" + use.card->toString()).toStringList();
            if (!users.isEmpty()) users.removeOne(users.last());
            room->setTag("CurrentCardUsers_" + use.card->toString(), users);
        }

        if (use.card->isKindOf("AOE") || use.card->isKindOf("GlobalEffect")) {
            foreach(ServerPlayer *p, room->getAlivePlayers())
                room->doNotify(p, QSanProtocol::S_COMMAND_NULLIFICATION_ASKED, QVariant("."));
        }else if (use.card->isKindOf("Slash"))
            use.from->tag.remove("Jink_" + use.card->toString());
        break;
    }
    case PreCardResponded: {
        CardResponseStruct resp = data.value<CardResponseStruct>();
		if (player->hasFlag("CurrentPlayer")&&resp.m_card->getSkillName()!="suijiyingbian"
			&&(resp.m_card->isKindOf("BasicCard")||resp.m_card->isNDTrick())){
			foreach (const Card *c, player->getHandcards()) {
				if (c->isKindOf("Suijiyingbian")||c->isKindOf("ZhizheSuijiyingbian")||c->getSkillName()=="suijiyingbian"){
					Card *clone = Sanguosha->cloneCard(resp.m_card->objectName(),c->getSuit(),c->getNumber());
					clone->setSkillName("suijiyingbian");
					WrappedCard *w_card = Sanguosha->getWrappedCard(c->getId());
					w_card->takeOver(clone);
					room->notifyUpdateCard(player,c->getId(),w_card);
				}
			}
			player->tag["Suijiyingbian"] = QVariant::fromValue(resp.m_card->objectName());
		}
        break;
    }
    case CardResponded: {
        CardResponseStruct resp = data.value<CardResponseStruct>();
        if (resp.m_isUse && !resp.m_card->isVirtualCard() && resp.m_card->getTypeId()>0 && resp.m_card->getSkillName().isEmpty()) {
			QString yingbian = Sanguosha->getEngineCard(resp.m_card->getId())->property("YingBianEffects").toString();
			if (yingbian.startsWith("yb_kongchao")) {
				if (player->isKongcheng() || player->getMark("YingBianDirectlyEffective") > 0) {
					if (yingbian == "yb_kongchao1")
						player->drawCards(1, "yb_kongchao1");
					else if (yingbian == "yb_kongchao2") {
						const Card *tocard = resp.m_toCard;
						if (tocard && !tocard->isKindOf("SkillCard")) {
							if (room->CardInPlace(tocard, Player::PlaceTable)) {
								if (resp.m_card->isKindOf("Nullification")) {
									if (!tocard->isKindOf("DelayedTrick"))
										room->obtainCard(player, tocard);
								} else
									room->obtainCard(player, tocard);
							}
						}
                    }
                }
            }
        }
        break;
    }
    case TrickCardCanceling: {
        CardEffectStruct effect = data.value<CardEffectStruct>();
        if (effect.no_respond || effect.no_offset)
            return true;
        break;
    }
    case EventAcquireSkill:
    case EventLoseSkill: {
        QString skill_name = data.toString();
        const Skill *skill = Sanguosha->getSkill(skill_name);

        if (skill->inherits("FilterSkill"))
            room->filterCards(player, player->getCards("he"), triggerEvent == EventLoseSkill);

        if (triggerEvent == EventLoseSkill) {
            QStringList lose;
            QStringList skilllistone = player->property("OneTurnSkill").toStringList();
            if (skilllistone.contains(skill_name)) {
                QString st = "OneTurnSkill_" + skill_name;
                foreach (QString str, player->property(st.toStdString().c_str()).toStringList()) {
                    if (player->hasSkill(str, true) && !lose.contains("-" + str))
                        lose << "-" + str;
                }
                skilllistone.removeOne(skill_name);
                room->setPlayerProperty(player, "OneTurnSkill", skilllistone);
                room->setPlayerProperty(player, st.toStdString().c_str(), QVariant());
            }
            QStringList skilllist = player->property("NextTurnSkill").toStringList();
            if (skilllist.contains(skill_name)) {
                QString st = "NextTurnSkill_" + skill_name;
                foreach (QString str, player->property(st.toStdString().c_str()).toStringList()) {
                    if (player->hasSkill(str, true) && !lose.contains("-" + str))
                        lose << "-" + str;
                }
                skilllist.removeOne(skill_name);
                room->setPlayerProperty(player, "NextTurnSkill", skilllist);
                room->setPlayerProperty(player, st.toStdString().c_str(), QVariant());
            }

            if (!lose.isEmpty())
                room->handleAcquireDetachSkills(player, lose.join("|"));
        }
        break;
    }
    case HpChanged: {

        player->breakYinniState();
		if (room->getMode()=="06_ol"&&player->isLord()&&player->getHp()<(player->getMaxHp()/2)&&!player->tag["BossWake"].toBool()){
			player->tag["BossWake"] = true;
            foreach (const QString skillName, player->getGeneral()->getRelatedSkillNames()) {
                const Skill *skill = Sanguosha->getSkill(skillName);
                if (skill && skill->isVisible())
                    room->acquireSkill(player, skill, true, true, false);
            }
		}
        if (player->getHp() > 0 || data.isNull() || data.canConvert<RecoverStruct>())
            break;
        if (data.canConvert<DamageStruct>()) {
            DamageStruct damage = data.value<DamageStruct>();
            room->enterDying(player, &damage);
        } else if (data.canConvert<HpLostStruct>()) {
            HpLostStruct hplost = data.value<HpLostStruct>();
            room->enterDying(player, NULL, &hplost);
        } else {
            room->enterDying(player, NULL);
        }
        break;
    }
    case AskForPeaches: {
        DyingStruct dying = data.value<DyingStruct>();
        RoomThread *thread = room->getThread();

        while (dying.who->getHp() <= 0) {

            thread->trigger(PreventPeach, room, player, data);
			const Card *peach = NULL;
            if (dying.who->isAlive())
                peach = room->askForSinglePeach(player, dying.who);

            thread->trigger(AfterPreventPeach, room, player, data);

            if (!peach) break;
            room->useCard(CardUseStruct(peach, player, dying.who));
        }
        break;
    }
    case AskForPeachesDone: {
        if (player->getHp() <= 0 && player->isAlive()) {
            DyingStruct dying = data.value<DyingStruct>();
            room->killPlayer(player, dying.damage, dying.hplost);
        }
        break;
    }
    case ConfirmDamage: {
        DamageStruct damage = data.value<DamageStruct>();
        if (damage.card && damage.card->hasFlag("drank")) {
            LogMessage log;
            log.type = "#AnalepticBuff";
            log.from = damage.from;
            log.to << damage.to;
            log.arg = QString::number(damage.damage);

            damage.damage += damage.card->tag["drank"].toInt();

            log.arg2 = QString::number(damage.damage);
            room->sendLog(log);

            data = QVariant::fromValue(damage);
        }
        break;
    }
    case DamageCaused: {
        DamageStruct damage = data.value<DamageStruct>();
        if (damage.card && damage.card->hasFlag("yb_canqu1_add_damage")) {
            LogMessage log;
            log.type = "#CanQu1AddDamage";
            log.from = damage.from;
            log.to << damage.to;
            log.arg = "yb_canqu1";
            room->sendLog(log);
            damage.damage++;
            data = QVariant::fromValue(damage);
        }

        if (damage.card && damage.nature == DamageStruct::Ice && damage.from && damage.from->isAlive() && damage.to->isAlive()
			&& damage.from->canDiscard(damage.to, "he") && damage.damage > 0 && !damage.chain) {

            damage.from->tag["IceDamageData"] = data;
            bool invoke = damage.from->askForSkillInvoke("IceDamagePrevent",
                            QString("IceDamagePrevent_info:%1::%2").arg(damage.to->objectName()).arg(QString::number(damage.damage)), false);
            damage.from->tag.remove("IceDamageData");

            if (invoke) {

                LogMessage log;
                log.type = "#IceDamageEffect";
                log.from = damage.from;
                log.to << damage.to;
                log.arg = "ice_nature";
                room->sendLog(log);

                int card_id = room->askForCardChosen(damage.from, damage.to, "he", "IceDamagePrevent", false, Card::MethodDiscard);
                room->throwCard(Sanguosha->getCard(card_id), damage.to, damage.from);

                if (damage.from->isAlive() && damage.to->isAlive() && damage.from->canDiscard(damage.to, "he")) {
                    card_id = room->askForCardChosen(damage.from, damage.to, "he", "IceDamagePrevent", false, Card::MethodDiscard);
                    room->throwCard(Sanguosha->getCard(card_id), damage.to, damage.from);
                }
                return true;
            }
        } else if(damage.nature == DamageStruct::God && damage.from && damage.from->isAlive() && damage.to->isAlive()){
            if(damage.from->askForSkillInvoke("GodDamage",QString("Info:%1::%2").arg(damage.to->objectName()).arg(damage.damage),false)){
                LogMessage log;
                log.type = "#GodDamage";
                log.from = damage.from;
                log.to << damage.to;
                log.arg = "god_nature";
                log.arg2 = QString::number(damage.damage);
                room->sendLog(log);
                room->loseMaxHp(damage.to,damage.damage,"GodDamage");
				return true;
			}
		}
        break;
    }
    case DamageDone: {
        DamageStruct damage = data.value<DamageStruct>();

        if (damage.card) {
            room->setCardFlag(damage.card, "DamageDone");
            room->setCardFlag(damage.card, "DamageDone_" + damage.to->objectName());
        }

        if (damage.from && !damage.from->isAlive()){
            damage.from = NULL;
			data = QVariant::fromValue(damage);
		}

        LogMessage log;
		log.type = "#DamageNoSource";
        if (damage.from) {
            log.type = "#Damage";
            log.from = damage.from;
        }
        log.to << damage.to;
        log.arg = QString::number(damage.damage);
		log.arg2 = "normal_nature";
        switch (damage.nature) {
        case DamageStruct::Fire: log.arg2 = "fire_nature"; break;
        case DamageStruct::Thunder: log.arg2 = "thunder_nature"; break;
        case DamageStruct::Ice: log.arg2 = "ice_nature"; break;
        case DamageStruct::God: log.arg2 = "god_nature"; break;
        case DamageStruct::Poison: log.arg2 = "poison_nature"; break;
        case DamageStruct::Normal: log.arg2 = "normal_nature"; break;
        }
        room->sendLog(log);

        int new_hp = damage.to->getHp() - damage.damage;
        int lose_hujia = damage.ignore_hujia ? 0 : qMin(damage.to->getHujia(), damage.damage);
        new_hp += lose_hujia;
/*
        QString change_str = QString("%1:%2").arg(damage.to->objectName()).arg(-damage.damage);
        switch (damage.nature) {
        case DamageStruct::Fire: change_str.append("F"); break;
        case DamageStruct::Thunder: change_str.append("T"); break;
        case DamageStruct::Ice: change_str.append("I"); break;
        case DamageStruct::Poison: change_str.append("P"); break;
        default: break;
        }  //这一段有啥用？
*/
        JsonArray arg;
        arg << damage.to->objectName() << -damage.damage << damage.nature;
        room->doBroadcastNotify(QSanProtocol::S_COMMAND_CHANGE_HP, arg);

        if (lose_hujia > 0)
            damage.to->loseHujia(lose_hujia);

        if (new_hp < damage.to->getHp())
            room->setTag("HpChangedData", data);

        if (damage.nature != DamageStruct::Normal && player->isChained()) {
            room->setPlayerChained(player);
            if (!damage.chain) {
                damage.tips << "need_chain_damage";
                data = QVariant::fromValue(damage);
            }
        }

        if (new_hp != damage.to->getHp())
            room->setPlayerProperty(damage.to, "hp", new_hp);
        break;
    }
    case DamageComplete: {
        DamageStruct damage = data.value<DamageStruct>();
        if (damage.prevented)
            break;
        /*if (damage.nature != DamageStruct::Normal && player->isChained())
            room->setPlayerChained(player);*/

        if (damage.tips.contains("need_chain_damage")&&!damage.tips.contains("not_need_chain_damage")&&damage.nature!=DamageStruct::Normal&&!damage.chain) {
			// iron chain effect

			QList<ServerPlayer *> chained_players = room->getAllPlayers();
			if (room->getCurrent()->isDead())
				chained_players = room->getOtherPlayers(room->getCurrent());
			chained_players.removeOne(player);

			foreach (ServerPlayer *chained_player, chained_players) {
				if (chained_player->isChained()) {
					room->getThread()->delay();
					LogMessage log;
					log.type = "#IronChainDamage";
					log.from = chained_player;
					log.arg = QString::number(damage.damage);
					room->sendLog(log);

					DamageStruct chain_damage = damage;
					chain_damage.to = chained_player;
					chain_damage.chain = true;
					chain_damage.transfer = false;
					chain_damage.transfer_reason = QString();

					room->damage(chain_damage);
				}
			}
        }
        if (room->getMode() == "02_1v1" || room->getMode() == "06_XMode") {
            foreach (ServerPlayer *p, room->getAllPlayers()) {
                if (p->hasFlag("Global_DebutFlag")) {
                    p->setFlags("-Global_DebutFlag");
                    if (room->getMode() == "02_1v1")
                        room->getThread()->trigger(Debut, room, p);
                }
            }
        }
        break;
    }
    case CardEffected: {
        if (data.canConvert<CardEffectStruct>()) {
            CardEffectStruct effect = data.value<CardEffectStruct>();
            if (effect.nullified) {
                LogMessage log;
                log.type = "#CardNullified";
                log.from = effect.to;
                log.arg = effect.card->objectName();
                room->sendLog(log);
                return true;
            }
			if (!effect.offset_card)
				effect.offset_card = room->isCanceled(effect);
			if (effect.offset_card) {
				data = QVariant::fromValue(effect);
				if (!room->getThread()->trigger(CardOffset, room, effect.from, data)){
					effect.to->setFlags("Global_NonSkillNullify");
					return true;
				}
			}
			room->getThread()->trigger(CardOnEffect, room, effect.to, data);
            if (effect.to->isAlive()) effect.card->onEffect(effect);
        }
        break;
    }
    case SlashEffected: {
        SlashEffectStruct effect = data.value<SlashEffectStruct>();
        if (effect.nullified) {
            LogMessage log;
            log.type = "#CardNullified";
            log.from = effect.to;
            log.arg = effect.slash->objectName();
            room->sendLog(log);

            if (effect.from && effect.to)
                room->setCardFlag(effect.slash, QString("NonSkillNullify_%1").arg(effect.to->objectName()));
            return true;
        }
        if (effect.no_respond || effect.no_offset) {
            room->slashResult(effect, NULL);
        } else {
            if (effect.jink_num > 0)
                room->getThread()->trigger(SlashProceed, room, effect.from, data);
            else
                room->slashResult(effect, NULL);
        }
        break;
    }
    case SlashProceed: {
        SlashEffectStruct effect = data.value<SlashEffectStruct>();
        QString slasher = effect.from->objectName();
        if (!effect.to->isAlive())
            break;
        if (effect.jink_num == 1) {
            const Card *jink = room->askForCard(effect.to, "jink", "slash-jink:" + slasher, data, Card::MethodUse, effect.from, false, QString(), false, effect.slash);
            room->slashResult(effect, room->isJinkEffected(effect.to, jink) ? jink : NULL);
        } else {
            DummyCard *jink = new DummyCard;
            for (int i = effect.jink_num; i > 0; i--) {
                QString prompt = QString("@multi-jink%1:%2::%3").arg(i == effect.jink_num ? "-start" : QString())
                    .arg(slasher).arg(i);
				const Card *asked_jink = room->askForCard(effect.to, "jink", prompt, data, Card::MethodUse, effect.from, false, QString(), false, effect.slash);
                if (!room->isJinkEffected(effect.to, asked_jink)) {
                    delete jink;
                    room->slashResult(effect, NULL);
                    return false;
                } else {
                    jink->addSubcard(asked_jink->getEffectiveId());
                }
            }
            room->slashResult(effect, jink);
        }
        break;
    }
    case SlashHit: {
        SlashEffectStruct effect = data.value<SlashEffectStruct>();

        if (effect.drank > 0) effect.to->setMark("SlashIsDrank", effect.drank);
        room->damage(DamageStruct(effect.slash, effect.from, effect.to, 1, effect.nature));
        break;
    }
    case GameOverJudge: {
        if (room->getMode() == "04_boss" && player->isLord()
            && (Config.value("BossModeEndless", false).toBool() || room->getTag("BossModeLevel").toInt() < Config.BossLevel - 1))
            break;
        if (room->getMode() == "02_1v1") {
            QStringList list = player->tag["1v1Arrange"].toStringList();
            QString rule = Config.value("1v1/Rule", "2013").toString();
            if (list.length() > ((rule == "2013") ? 3 : 0)) break;
        }

        QString winner = getWinner(player);
        if (!winner.isNull()) {
            room->gameOver(winner);
            return true;
        }
        break;
    }
    case BuryVictim: {
        DeathStruct death = data.value<DeathStruct>();
        player->bury();

        if (room->getTag("SkipNormalDeathProcess").toBool())
            return false;

        ServerPlayer *killer = death.damage ? death.damage->from : NULL;
        //if (killer)
            rewardAndPunish(killer, player);

		if (room->getMode() == "06_ol" && player->getGeneralName() == "zhuyin" && killer && killer->getRole() == "rebel"){
			killer->drawCards(3, "gamerule");
			room->recover(killer, RecoverStruct(killer));
		}

		if (room->getMode() == "05_ol" && player->getRole() == "rebel"){
			foreach (ServerPlayer *p, room->getAlivePlayers()) {
				if (p->getRole() == "rebel")
					p->drawCards(3, "gamerule");
			}
		}

        if (room->getMode() == "02_1v1") {
            QStringList list = player->tag["1v1Arrange"].toStringList();
            QString rule = Config.value("1v1/Rule", "2013").toString();
            if (list.length() <= ((rule == "2013") ? 3 : 0)) break;

            if (rule == "Classical") {
                player->tag["1v1ChangeGeneral"] = list.takeFirst();
                player->tag["1v1Arrange"] = list;
            } else {
                player->tag["1v1ChangeGeneral"] = list.first();
            }

            changeGeneral1v1(player);
            if (death.damage == NULL)
                room->getThread()->trigger(Debut, room, player);
            else
                player->setFlags("Global_DebutFlag");
            return false;
        } else if (room->getMode() == "06_XMode") {
            changeGeneralXMode(player);
            if (death.damage != NULL)
                player->setFlags("Global_DebutFlag");
            return false;
        } else if (room->getMode() == "04_boss" && player->isLord()) {
            int level = room->getTag("BossModeLevel").toInt();
            level++;
            room->setTag("BossModeLevel", level);
            doBossModeDifficultySettings(player);
            changeGeneralBossMode(player,room);
            if (death.damage != NULL)
                player->setFlags("Global_DebutFlag");
            room->doLightbox(QString("BossLevelA\\ %1 \\BossLevelB").arg(level + 1), 2000, 100);
            return false;
        }
        break;
    }
    case StartJudge: {
        JudgeStruct *judge = data.value<JudgeStruct *>();
		if (judge->card == NULL)
			judge->card = Sanguosha->getCard(room->drawCard());
        LogMessage log;
        log.type = "$InitialJudge";
        log.from = player;
        log.card_str = QString::number(judge->card->getEffectiveId());
        room->sendLog(log);
        room->moveCardTo(judge->card, judge->who, Player::PlaceJudge,
            CardMoveReason(CardMoveReason::S_REASON_JUDGE, judge->who->objectName(), QString(), judge->reason), true);
        judge->updateResult();
        break;
    }
    case FinishRetrial: {
        JudgeStruct *judge = data.value<JudgeStruct *>();
        LogMessage log;
        log.type = "$JudgeResult";
        log.from = player;
        log.card_str = QString::number(judge->card->getEffectiveId());
        room->sendLog(log);
        int delay = Config.AIDelay;
        if (judge->time_consuming) delay /= 1.25;
        room->getThread()->delay(delay);
        if (judge->play_animation) {
            room->sendJudgeResult(judge);
            room->getThread()->delay(Config.S_JUDGE_LONG_DELAY);
        }
		Card*card = Sanguosha->cloneCard(judge->card);
		card->setId(-1);
		card->deleteLater();
		judge->card = card;
		data = QVariant::fromValue(judge);//克隆判定牌以达到保留判定牌信息
        break;
    }
    case FinishJudge: {
        JudgeStruct *judge = data.value<JudgeStruct *>();
        if (judge->throw_card&&room->getCardPlace(judge->card->getEffectiveId()) == Player::PlaceJudge) {
            CardMoveReason reason(CardMoveReason::S_REASON_JUDGEDONE, judge->who->objectName(), judge->reason, QString());
            if (judge->retrial_by_response) reason.m_extraData = QVariant::fromValue(judge->retrial_by_response);
            reason.m_useStruct.card = judge->card;//这样可以知道这是生效后的判定牌
            room->moveCardTo(judge->card, NULL, Player::DiscardPile, reason, true);
        }
        break;
    }
    case ChoiceMade: {
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            foreach (QString flag, p->getFlagList()) {
                if (flag.startsWith("Global_") && flag.endsWith("Failed"))
                    room->setPlayerFlag(p, "-" + flag);
            }
        }
        break;
    }
    case CardsMoveOneTime: {
        CardsMoveOneTimeStruct move = data.value<CardsMoveOneTimeStruct>();/*
        if ((!move.from && move.from_places.contains(Player::DrawPile)) || (!move.to && move.to_place == Player::DrawPile)) {
            foreach (ServerPlayer *p, room->getAllPlayers(true))
                room->setPlayerProperty(p, "PlayerWantToGetDrawPile", IntList2StringList(room->getDrawPile()).join("+"));
        }
        if ((!move.from && move.from_places.contains(Player::DiscardPile)) || (!move.to && move.to_place == Player::DiscardPile)) {
            foreach (ServerPlayer *p, room->getAllPlayers(true))
                room->setPlayerProperty(p, "PlayerWantToGetDiscardPile", IntList2StringList(room->getDiscardPile()).join("+"));
        }
        if ((move.from == player && move.from_places.contains(Player::PlaceHand)) || (move.to == player && move.to_place == Player::PlaceHand)){
            room->setPlayerProperty(player, "My_Visible_HandCards", IntList2StringList(player->handCards()).join("+"));
		}*/
		if (move.to == player && move.to_place == Player::PlaceHand){
			QString name = player->tag["Suijiyingbian"].toString();
			if (!name.isEmpty()){
				foreach (int id, move.card_ids) {
					const Card *c = Sanguosha->getCard(id);
					if (c->isKindOf("Suijiyingbian")||c->isKindOf("ZhizheSuijiyingbian")||c->getSkillName()=="suijiyingbian"){
						Card *clone = Sanguosha->cloneCard(name,c->getSuit(),c->getNumber());
						clone->setSkillName("suijiyingbian");
						WrappedCard *w_card = Sanguosha->getWrappedCard(c->getId());
						w_card->takeOver(clone);
						room->notifyUpdateCard(player,c->getId(),w_card);
					}
				}
			}
		}
        if (move.from == player && move.from_places.contains(Player::PlaceHand)) {
            QStringList hands_str = player->property("InitialHandCards").toString().split("+");
            foreach (int id, move.card_ids) {
                QString str = QString::number(id);
                if (hands_str.contains(str))
					hands_str.removeOne(str);
			}
            room->setPlayerProperty(player, "InitialHandCards", hands_str.join("+"));
        }
        break;
    }
    default:
        break;
    }
    return false;
}

void GameRule::changeGeneral1v1(ServerPlayer *player) const
{
    Config.AIDelay = Config.OriginAIDelay;

    Room *room = player->getRoom();
    bool classical = (Config.value("1v1/Rule", "2013").toString() == "Classical");
    QString new_general;
    if (classical) {
        new_general = player->tag["1v1ChangeGeneral"].toString();
        player->tag.remove("1v1ChangeGeneral");
    } else {
        QStringList list = player->tag["1v1Arrange"].toStringList();
        if (player->getAI())
            new_general = list.first();
        else
            new_general = room->askForGeneral(player, list);
        list.removeOne(new_general);
        player->tag["1v1Arrange"] = QVariant::fromValue(list);
    }

    if (player->getPhase() != Player::NotActive)
        player->changePhase(player->getPhase(), Player::NotActive);

    room->revivePlayer(player);
    room->changeHero(player, new_general, true, true);

    const General *general = player->getGeneral();
    Q_ASSERT(general != NULL);

    QStringList kingdoms = general->getKingdoms().split("+");
    if (kingdoms.length() > 1) {
        kingdoms.removeOne("god");
        room->setPlayerProperty(player, "kingdom", room->askForKingdom(player, general->objectName() + "_ChooseKingdom"));
    } else {
        if (general->getKingdom() == "god")
            room->setPlayerProperty(player, "kingdom", room->askForKingdom(player));
    }

    room->addPlayerHistory(player, ".");

    //if (player->getKingdom() != player->getGeneral()->getKingdom())
        //room->setPlayerProperty(player, "kingdom", player->getGeneral()->getKingdom());

    QList<ServerPlayer *> notified = classical ? room->getOtherPlayers(player, true) : room->getPlayers();
    room->doBroadcastNotify(notified, QSanProtocol::S_COMMAND_REVEAL_GENERAL, JsonArray() << player->objectName() << new_general);

    if (!player->faceUp())
        player->turnOver();

    if (player->isChained())
        room->setPlayerChained(player);

    player->obtainEquipArea();
    player->obtainJudgeArea();

    room->setTag("FirstRound", true); //For Manjuan
    int draw_num = classical ? 4 : player->getMaxHp();
    QVariant data = draw_num;
    room->getThread()->trigger(DrawInitialCards, room, player, data);
    draw_num = data.toInt();
    try {
        player->drawCards(draw_num);
        room->setTag("FirstRound", false);
        QList<int> hands = player->handCards();
        room->setPlayerProperty(player, "InitialHandCards", IntList2StringList(hands).join("+"));
    }
    catch (TriggerEvent triggerEvent) {
        if (triggerEvent == TurnBroken || triggerEvent == StageChange)
            room->setTag("FirstRound", false);
        throw triggerEvent;
    }
    QVariant _drawnum = draw_num;
    room->getThread()->trigger(AfterDrawInitialCards, room, player, _drawnum);
}

void GameRule::changeGeneralXMode(ServerPlayer *player) const
{
    Config.AIDelay = Config.OriginAIDelay;

    Room *room = player->getRoom();
    ServerPlayer *leader = player->tag["XModeLeader"].value<ServerPlayer *>();
    Q_ASSERT(leader);
    QStringList backup = leader->tag["XModeBackup"].toStringList();
    QString general_name = room->askForGeneral(leader, backup);
    if (backup.contains(general_name))
        backup.removeOne(general_name);
    else
        backup.takeFirst();
    leader->tag["XModeBackup"] = QVariant::fromValue(backup);

    if (player->getPhase() != Player::NotActive)
        player->changePhase(player->getPhase(), Player::NotActive);

    room->revivePlayer(player);
    room->changeHero(player, general_name, true, true);

    const General *general = player->getGeneral();
    Q_ASSERT(general != NULL);

    QStringList kingdoms = general->getKingdoms().split("+");
    if (kingdoms.length() > 1) {
        kingdoms.removeOne("god");
        room->setPlayerProperty(player, "kingdom", room->askForKingdom(player, general->objectName() + "_ChooseKingdom"));
    } else {
        if (general->getKingdom() == "god")
            room->setPlayerProperty(player, "kingdom", room->askForKingdom(player));
    }

    room->addPlayerHistory(player, ".");

    //if (player->getKingdom() != player->getGeneral()->getKingdom())
        //room->setPlayerProperty(player, "kingdom", player->getGeneral()->getKingdom());

    if (!player->faceUp())
        player->turnOver();

    if (player->isChained())
        room->setPlayerChained(player);

    player->obtainEquipArea();
    player->obtainJudgeArea();

    room->setTag("FirstRound", true); //For Manjuan
    QVariant data(4);
    room->getThread()->trigger(DrawInitialCards, room, player, data);
    int num = data.toInt();
    try {
        player->drawCards(num);
        room->setTag("FirstRound", false);
        QList<int> hands = player->handCards();
        room->setPlayerProperty(player, "InitialHandCards", IntList2StringList(hands).join("+"));
    }
    catch (TriggerEvent triggerEvent) {
        if (triggerEvent == TurnBroken || triggerEvent == StageChange)
            room->setTag("FirstRound", false);
        throw triggerEvent;
    }

    QVariant _num = num;
    room->getThread()->trigger(AfterDrawInitialCards, room, player, _num);
}

void GameRule::changeGeneralBossMode(ServerPlayer *player, Room *room) const
{
    Config.AIDelay = Config.OriginAIDelay;

    QString general;
    int level = room->getTag("BossModeLevel").toInt();
    room->doBroadcastNotify(QSanProtocol::S_COMMAND_UPDATE_BOSS_LEVEL, QVariant(level));
    if (level <= Config.BossLevel - 1) {
        QStringList boss_generals = Config.BossGenerals.at(level).split("+");
		if (Config.value("BossYanluo", false).toBool()){
			boss_generals.clear();
			if (level==1)
				boss_generals << "yl_chujiang" << "yl_songdi" << "yl_wuguan" << "yl_yanluo";
			else if (level==2)
				boss_generals << "yl_biancheng" << "yl_taishan" << "yl_dushi" << "yl_pingdeng";
			else if (level==3){
				boss_generals << "yl_zhuanlun";
			}
		}
        if (Config.value("OptionalBoss", false).toBool())
            general = room->askForGeneral(player, boss_generals);
        else
            general = boss_generals.at(qrand() % boss_generals.length());
    } else
        general = (qrand() % 2 == 0) ? "sujiang" : "sujiangf";

    if (player->getPhase() != Player::NotActive)
        player->changePhase(player->getPhase(), Player::NotActive);

    room->revivePlayer(player);
    room->changeHero(player, general, true, true);
    room->setPlayerMark(player, "BossMode_Boss", 1);
    int actualmaxhp = player->getMaxHp();
    if (level >= Config.BossLevel)
        actualmaxhp = level * 5 + 5;
	if (!Config.value("BossYanluo", false).toBool()){
		int difficulty = Config.value("BossModeDifficulty", 0).toInt();
		if ((difficulty & (1 << BMDDecMaxHp)) > 0) {
			if (level == 1) actualmaxhp -= 2;
			else if (level == 2) actualmaxhp -= 4;
			else if (level>0) actualmaxhp -= 5;
		}
	}
    if (actualmaxhp != player->getMaxHp()) {
        player->setProperty("maxhp", actualmaxhp);
        player->setProperty("hp", actualmaxhp);
        room->broadcastProperty(player, "maxhp");
        room->broadcastProperty(player, "hp");
    }
    if (level >= Config.BossLevel)
        acquireBossSkills(player, level);
    room->addPlayerHistory(player, ".");

    if (player->getKingdom() != player->getGeneral()->getKingdom())
        room->setPlayerProperty(player, "kingdom", player->getGeneral()->getKingdom());

    if (!player->faceUp()) player->turnOver();
    if (player->isChained()) room->setPlayerChained(player);

    room->setTag("FirstRound", true); //For Manjuan
    QVariant data(4);
    room->getThread()->trigger(DrawInitialCards, room, player, data);
    int num = data.toInt();
    try {
        player->drawCards(num);
        room->setTag("FirstRound", false);
        QList<int> hands = player->handCards();
        room->setPlayerProperty(player, "InitialHandCards", IntList2StringList(hands).join("+"));
    }
    catch (TriggerEvent triggerEvent) {
        if (triggerEvent == TurnBroken || triggerEvent == StageChange)
            room->setTag("FirstRound", false);
        throw triggerEvent;
    }
    room->getThread()->trigger(AfterDrawInitialCards, room, player, data);
	if (Config.value("BossYanluo", false).toBool()){
		foreach (ServerPlayer *p, room->getAlivePlayers())
			room->getThread()->trigger(GameStart, room, p);
	}
}

void GameRule::acquireBossSkills(ServerPlayer *player, int level) const
{
    QStringList skills = Config.BossEndlessSkills;
    int num = qBound(qMin(5, skills.length()), 5 + level - Config.BossLevel, qMin(10, skills.length()));
    for (int i = 0; i < num; i++) {
        QString skill = skills.at(qrand() % skills.length());
        skills.removeOne(skill);
        if (skill.contains("+")) {
            QStringList subskills = skill.split("+");
            skill = subskills.at(qrand() % subskills.length());
        }
        player->getRoom()->acquireSkill(player, skill);
    }
}

void GameRule::doBossModeDifficultySettings(ServerPlayer *lord) const
{
    Room *room = lord->getRoom();
    QList<ServerPlayer *> unions = room->getOtherPlayers(lord, true);
    int difficulty = Config.value("BossModeDifficulty", 0).toInt();
    if ((difficulty & (1 << BMDRevive)) > 0) {
        foreach (ServerPlayer *p, unions) {
            if (p->isDead() && p->getMaxHp() > 0) {
                room->revivePlayer(p, true);
                room->addPlayerHistory(p, ".");
                if (!p->faceUp())
                    p->turnOver();
                if (p->isChained())
                    room->setPlayerChained(p);
                p->setProperty("hp", qMin(p->getMaxHp(), 4));
                room->broadcastProperty(p, "hp");
                QStringList acquired = p->tag["BossModeAcquiredSkills"].toStringList();
                foreach (QString skillname, acquired) {
                    if (p->hasSkill(skillname, true))
                        acquired.removeOne(skillname);
                }
                p->tag["BossModeAcquiredSkills"] = QVariant::fromValue(acquired);
                if (!acquired.isEmpty())
                    room->handleAcquireDetachSkills(p, acquired, true);
                foreach (const Skill *skill, p->getSkillList()) {
                    //if (skill->getFrequency() == Skill::Limited && !skill->getLimitMark().isEmpty())
                    if (skill->isLimitedSkill() && !skill->getLimitMark().isEmpty())
                        room->setPlayerMark(p, skill->getLimitMark(), 1);
                }
            }
        }
    }
    if ((difficulty & (1 << BMDRecover)) > 0) {
        foreach (ServerPlayer *p, unions) {
            if (p->isAlive() && p->isWounded()) {
                p->setProperty("hp", p->getMaxHp());
                room->broadcastProperty(p, "hp");
            }
        }
    }
    if ((difficulty & (1 << BMDDraw)) > 0) {
        foreach (ServerPlayer *p, unions) {
            if (p->isAlive() && p->getHandcardNum() < 4) {
                room->setTag("FirstRound", true); //For Manjuan
                try {
                    p->drawCards(4 - p->getHandcardNum());
                    room->setTag("FirstRound", false);
                }
                catch (TriggerEvent triggerEvent) {
                    if (triggerEvent == TurnBroken || triggerEvent == StageChange)
                        room->setTag("FirstRound", false);
                    throw triggerEvent;
                }
            }
        }
    }
    if ((difficulty & (1 << BMDReward)) > 0) {
        foreach (ServerPlayer *p, unions) {
            if (p->isAlive()) {
                room->setTag("FirstRound", true); //For Manjuan
                try {
                    p->drawCards(2);
                    room->setTag("FirstRound", false);
                }
                catch (TriggerEvent triggerEvent) {
                    if (triggerEvent == TurnBroken || triggerEvent == StageChange)
                        room->setTag("FirstRound", false);
                    throw triggerEvent;
                }
            }
        }
    }
    if (Config.value("BossModeExp", false).toBool()) {
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            if (p->isLord() || p->isDead()) continue;

            QMap<QString, int> exp_map;
            while (true) {
                QStringList choices;
                QStringList allchoices;
                int exp = p->getMark("@bossExp");
                int level = room->getTag("BossModeLevel").toInt();
                exp_map["drawcard"] = 20 * level;
                exp_map["recover"] = 30 * level;
                exp_map["maxhp"] = p->getMaxHp() * 10 * level;
                exp_map["recovermaxhp"] = (20 + p->getMaxHp() * 10) * level;
                foreach (QString c, exp_map.keys()) {
                    allchoices << QString("[%1]|%2").arg(exp_map[c]).arg(c);
                    if (exp >= exp_map[c] && (c != "recover" || p->isWounded()))
                        choices << QString("[%1]|%2").arg(exp_map[c]).arg(c);
                }

                QStringList acquired = p->tag["BossModeAcquiredSkills"].toStringList();
                foreach (QString a, acquired) {
                    if (!p->getAcquiredSkills().contains(a))
                        acquired.removeOne(a);
                }
                int len = qMin(4, acquired.length() + 1);
                foreach (QString skillname, Config.BossExpSkills.keys()) {
                    int cost = Config.BossExpSkills[skillname] * len;
                    allchoices << QString("[%1]||%2").arg(cost).arg(skillname);
                    if (p->hasSkill(skillname, true)) continue;
                    if (exp >= cost)
                        choices << QString("[%1]||%2").arg(cost).arg(skillname);
                }
                if (choices.isEmpty()) break;
                allchoices << "cancel";
                choices << "cancel";
                ServerPlayer *choiceplayer = p;
                if (!p->isOnline()) {
                    foreach (ServerPlayer *cp, room->getPlayers()) {
                        if (!cp->isLord() && cp->isOnline()) {
                            choiceplayer = cp;
                            break;
                        }
                    }
                }
                room->setPlayerProperty(choiceplayer, "bossmodeexp", p->objectName());
                room->setPlayerProperty(choiceplayer, "bossmodeacquiredskills", acquired.join("+"));
                room->setPlayerProperty(choiceplayer, "bossmodeexpallchoices", allchoices.join("+"));
                QString choice = room->askForChoice(choiceplayer, "BossModeExpStore", choices.join("+"));
                if (choice == "cancel") {
                    break;
                } else if (choice.contains("||")) { // skill
                    QStringList skilllist;
                    QString skillattach = choice.split("|").last();
                    if (acquired.length() == 4) {
                        QString skilldetach = room->askForChoice(choiceplayer, "BossModeExpStoreSkillDetach", acquired.join("+"));
                        skilllist << "-" + skilldetach;
                        acquired.removeOne(skilldetach);
                    }
                    skilllist.append(skillattach);
                    acquired.append(skillattach);
                    p->tag["BossModeAcquiredSkills"] = QVariant::fromValue(acquired);
                    int cost = choice.split("]").first().mid(1).toInt();

                    LogMessage log;
                    log.type = "#UseExpPoint";
                    log.from = p;
                    log.arg = QString::number(cost);
                    log.arg2 = "BossModeExpStore:acquireskill";
                    room->sendLog(log);

                    room->removePlayerMark(p, "@bossExp", cost);
                    room->handleAcquireDetachSkills(p, skilllist, true);
                } else {
                    QString type = choice.split("|").last();
                    int cost = choice.split("]").first().mid(1).toInt();
                    room->removePlayerMark(p, "@bossExp", cost);

                    LogMessage log;
                    log.type = "#UseExpPoint";
                    log.from = p;
                    log.arg = QString::number(cost);
                    log.arg2 = "BossModeExpStore:" + type;
                    room->sendLog(log);

                    if (type == "drawcard") {
                        room->setTag("FirstRound", true); //For Manjuan
                        try {
                            p->drawCards(1);
                            room->setTag("FirstRound", false);
                        }
                        catch (TriggerEvent triggerEvent) {
                            if (triggerEvent == TurnBroken || triggerEvent == StageChange)
                                room->setTag("FirstRound", false);
                            throw triggerEvent;
                        }
                    } else {
                        int maxhp = p->getMaxHp();
                        int hp = p->getHp();
                        if (type.contains("maxhp")) {
                            p->setProperty("maxhp", maxhp + 1);
                            room->broadcastProperty(p, "maxhp");
                        }
                        if (type.contains("recover")) {
                            p->setProperty("hp", hp + 1);
                            room->broadcastProperty(p, "hp");
                        }

                        LogMessage log2;
                        log2.type = "#GetHp";
                        log2.from = p;
                        log2.arg = QString::number(p->getHp());
                        log2.arg2 = QString::number(p->getMaxHp());
                        room->sendLog(log2);
                    }
                }
            }
        }
    }
}

void GameRule::rewardAndPunish(ServerPlayer *killer, ServerPlayer *victim) const
{
    Room *room = victim->getRoom();

    if (room->getMode() == "03_1v2") {
        if (victim->getRole() == "rebel") {
            foreach (ServerPlayer *p, room->getOtherPlayers(victim)) {
                if (p->isAlive() && p->getRole() == "rebel") {
                    QString choices = "draw";
                    if (p->isWounded())
                        choices = choices + "+recover";
                    choices = choices + "+cancel";
                    QString choice = room->askForChoice(p, "doudizhu", choices);
                    if (choice == "cancel") continue;
                    if (choice == "draw")
                        p->drawCards(2, "doudizhu");
                    else
                       room->recover(p, RecoverStruct("doudizhu"));
                }
            }
        }
        return;
    } else if (room->getMode() == "04_2v2") {
        foreach (ServerPlayer *p, room->getOtherPlayers(victim)) {
            if (p->getRole() == victim->getRole()) {
                p->drawCards(1);
                break;
            }
        }
        return;
    }

    if (killer && killer->isAlive() && victim->getMark("wujieNoRewardAndPunish-Keep") > 0) {
        LogMessage log;
        log.type = "#WujieNoRewardAndPunish";
        log.from = victim;
        log.to << killer;
        log.arg = "wujie";
        room->sendLog(log);
        return;
    }

    if (!killer || killer->isDead() || room->getMode() == "06_XMode" || room->getMode() == "04_boss"
		|| room->getMode() == "06_ol" || room->getMode() == "05_ol" || room->getMode() == "08_defense")
        return;

    if (room->getMode() == "06_3v3") {
        if (Config.value("3v3/OfficialRule", "2013").toString().startsWith("201"))
            killer->drawCards(2, "kill");
        else
            killer->drawCards(3, "kill");
    } else {
        if (victim->getRole() == "rebel" && killer != victim)
            killer->drawCards(3, "kill");
        else if (victim->getRole() == "loyalist" && killer->getRole() == "lord")
            killer->throwAllHandCardsAndEquips();
    }
}

QString GameRule::getWinner(ServerPlayer *victim) const
{
    Room *room = victim->getRoom();
    QString winner;

    if (room->getMode() == "06_3v3") {
        switch (victim->getRoleEnum()) {
        case Player::Lord: winner = "renegade+rebel"; break;
        case Player::Renegade: winner = "lord+loyalist"; break;
        default:
            break;
        }
    } else if (room->getMode() == "06_XMode") {
        QString role = victim->getRole();
        ServerPlayer *leader = victim->tag["XModeLeader"].value<ServerPlayer *>();
        if (leader->tag["XModeBackup"].toStringList().isEmpty()) {
            if (role.startsWith('r'))
                winner = "lord+loyalist";
            else
                winner = "renegade+rebel";
        }
    } else if (room->getMode() == "08_defense" || room->getMode() == "04_2v2") {
        QStringList alive_roles = room->aliveRoles(victim);
        if (!alive_roles.contains("loyalist"))
            winner = "rebel";
        else if (!alive_roles.contains("rebel"))
            winner = "loyalist";
    } else if (Config.EnableHegemony) {
        bool has_anjiang = false, has_diff_kingdoms = false;
        QString init_kingdom;
        foreach (ServerPlayer *p, room->getAlivePlayers()) {
            if (!p->property("basara_generals").toString().isEmpty())
                has_anjiang = true;

            if (init_kingdom.isEmpty())
                init_kingdom = p->getKingdom();
            else if (init_kingdom != p->getKingdom())
                has_diff_kingdoms = true;
        }

        if (!has_anjiang && !has_diff_kingdoms) {
            QStringList winners;
            QString aliveKingdom = room->getAlivePlayers().first()->getKingdom();
            foreach (ServerPlayer *p, room->getPlayers()) {
                if (p->isAlive()) winners << p->objectName();
                if (p->getKingdom() == aliveKingdom) {
                    QStringList generals = p->property("basara_generals").toString().split("+");
                    if (generals.size() && !Config.Enable2ndGeneral) continue;
                    if (generals.size() > 1) continue;

                    //if someone showed his kingdom before death,
                    //he should be considered victorious as well if his kingdom survives
                    winners << p->objectName();
                }
            }
            winner = winners.join("+");
        }
        if (!winner.isNull()) {
            foreach (ServerPlayer *player, room->getAllPlayers()) {
                if (player->getGeneralName() == "anjiang") {
                    QStringList generals = player->property("basara_generals").toString().split("+");
                    room->changePlayerGeneral(player, generals.at(0));

                    room->setPlayerProperty(player, "kingdom", player->getGeneral()->getKingdom());
                    room->setPlayerProperty(player, "role", BasaraMode::getMappedRole(player->getKingdom()));

                    generals.takeFirst();
                    player->setProperty("basara_generals", generals.join("+"));
                    room->notifyProperty(player, player, "basara_generals");
                }
                if (Config.Enable2ndGeneral && player->getGeneral2Name() == "anjiang") {
                    QStringList generals = player->property("basara_generals").toString().split("+");
                    room->changePlayerGeneral2(player, generals.at(0));
                }
            }
        }
    } else {
        QStringList alive_roles = room->aliveRoles(victim);
        switch (victim->getRoleEnum()) {
        case Player::Lord: {
            if (alive_roles.length() == 1 && alive_roles.first() == "renegade")
                winner = room->getAlivePlayers().first()->objectName();
            else
                winner = "rebel";
            break;
        }
        case Player::Loyalist: {
            if (alive_roles.length() == 1 && alive_roles.first() == "renegade")
                winner = room->getAlivePlayers().first()->objectName();
            else {
                if (!alive_roles.contains("lord") && !alive_roles.contains("loyalist") && !alive_roles.contains("renegade"))
                    winner = "rebel";
            }
            break;
        }
        case Player::Rebel: {
            if (alive_roles.length() == 1 && alive_roles.first() == "renegade")
                winner = room->getAlivePlayers().first()->objectName();
            else if (!alive_roles.contains("rebel") && !alive_roles.contains("renegade"))
                winner = "lord+loyalist";
            break;
        }
        case Player::Renegade: {
            if (!alive_roles.contains("rebel") && !alive_roles.contains("renegade"))
                winner = "lord+loyalist";
            break;
        }
        default:
            break;
        }
    }

    return winner;
}

HulaoPassMode::HulaoPassMode(QObject *parent)
    : GameRule(parent)
{
    setObjectName("hulaopass_mode");
    events << HpChanged << StageChange;
}

bool HulaoPassMode::trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
{
    switch (triggerEvent) {
    case StageChange: {
        ServerPlayer *lord = room->getLord();
        room->setPlayerMark(lord, "secondMode", 1);
        QString lvbu = room->askForChoice(lord, "hulaopass_shenlvbu", "bnzs+sgwq");
        if (lvbu == "bnzs")
            room->changeHero(lord, "shenlvbu2", true, true, false, false);
        else
            room->changeHero(lord, "shenlvbu3", true, true, false, false);

        LogMessage log;
        log.type = "$AppendSeparator";
        room->sendLog(log);

        log.type = "#HulaoTransfigure";
        log.arg = "#shenlvbu1";
        log.arg2 = lvbu == "bnzs" ? "#shenlvbu2" : "#shenlvbu3";
        room->sendLog(log);

        //room->doLightbox("$StageChange", 5000);
        if (lvbu == "bnzs")
            room->doSuperLightbox("shenlvbu2", "StageChange");
        else
            room->doSuperLightbox("shenlvbu3", "StageChange");

        QList<const Card *> tricks = lord->getJudgingArea();
        if (!tricks.isEmpty()) {
            DummyCard *dummy = new DummyCard;
            dummy->addSubcards(tricks);
            CardMoveReason reason(CardMoveReason::S_REASON_NATURAL_ENTER, QString());
            room->throwCard(dummy, reason, NULL);
            delete dummy;
        }
        if (!lord->faceUp())
            lord->turnOver();
        if (lord->isChained())
            room->setPlayerChained(lord);
        break;
    }
    case GameReady: {
        // Handle global events
        if (player == NULL) {
            room->setTag("FirstRound", true);
            ServerPlayer *lord = room->getLord();
            lord->drawCards(8);
            foreach (ServerPlayer *player, room->getPlayers()) {
                if (!player->isLord())
                    player->drawCards(player->getSeat() + 1);
            }
            return false;
        }
        break;
    }
    case HpChanged: {
        if (player->isLord() && player->getHp() <= 4 && player->getMark("secondMode") == 0)
            throw StageChange;
        break;
    }
    case GameOverJudge: {
        if (player->isLord())
            room->gameOver("rebel");
        else
            if (room->aliveRoles(player).length() == 1)
                room->gameOver("lord");

        return false;
    }
    case BuryVictim: {
        if (player->hasFlag("actioned")) room->setPlayerFlag(player, "-actioned");

        LogMessage log;
        log.type = "#Reforming";
        log.from = player;
        room->sendLog(log);

        player->bury();
        room->setPlayerProperty(player, "hp", 0);

        foreach (ServerPlayer *p, room->getOtherPlayers(room->getLord())) {
            if (p->isAlive() && p->askForSkillInvoke("draw_1v3"))
                p->drawCards(1, "draw_1v3");
        }

        return false;
    }
    case TurnStart: {
        if (room->getTag("FirstRound").toBool()) {
            room->setTag("FirstRound", false);
            room->setPlayerFlag(player, "Global_FirstRound");
            foreach(ServerPlayer *p, room->getAllPlayers())
                room->getThread()->trigger(GameStart, room, p);
        }

        if (player->isDead()) {
            JsonArray arg;
            arg << QSanProtocol::S_GAME_EVENT_PLAYER_REFORM << player->objectName();
            room->doBroadcastNotify(QSanProtocol::S_COMMAND_LOG_EVENT, arg);

            QString choice = player->isWounded() ? "recover" : "draw";
            if (player->isWounded() && player->getHp() > 0)
                choice = room->askForChoice(player, "Hulaopass", "recover+draw");

            if (choice == "draw") {
                LogMessage log;
                log.type = "#ReformingDraw";
                log.from = player;
                log.arg = "1";
                room->sendLog(log);
                player->drawCards(1, "reform");
            } else {
                LogMessage log;
                log.type = "#ReformingRecover";
                log.from = player;
                log.arg = "1";
                room->sendLog(log);
                room->setPlayerProperty(player, "hp", player->getHp() + 1);
            }

            if (player->getHp() + player->getHandcardNum() == 6) {
                LogMessage log;
                log.type = "#ReformingRevive";
                log.from = player;
                room->sendLog(log);

                room->revivePlayer(player);
            }
        } else {
            LogMessage log;
            log.type = "$AppendSeparator";
            room->sendLog(log);
            room->addPlayerMark(player, "Global_TurnCount");
            if (room->getTag("Global_ExtraTurn" + player->objectName()).toBool()) {
                room->setPlayerMark(player, "@extra_turn", 1);
            } else {
                if ((room->getLord() && player == room->getLord()) || (!room->getLord() && player == room->getAlivePlayers().first())) {
                    int n = room->getTag("TurnLengthCount").toInt();
                    QVariant rsdata = n;
                    if (n > 0) {
                        foreach(ServerPlayer *p, room->getAllPlayers())
                            room->getThread()->trigger(RoundEnd, room, p, rsdata);
                    }
                    room->setTag("TurnLengthCount", n + 1);
                    rsdata = n + 1;
                    room->doBroadcastNotify(QSanProtocol::S_COMMAND_ADD_ROUND, QVariant());
                    foreach (ServerPlayer *p, room->getAllPlayers(true)) {
                        foreach (QString mark, p->getMarkNames()) {
                            if (mark.endsWith("_lun"))
                                room->setPlayerMark(p, mark, 0);
                        }

                        foreach (int id, p->handCards() + p->getEquipsId()) {
                            const Card *c = Sanguosha->getCard(id);
                            foreach (const QString &tip, c->getTips(false)) {
                                if (tip.endsWith("_lun"))
                                    room->setCardTip(id, "-" + tip);
                            }
                        }
                    }
                    foreach(ServerPlayer *p, room->getAllPlayers())
                        room->getThread()->trigger(RoundStart, room, p, rsdata);
                }
            }

            if (player->faceUp()) {
                room->addPlayerMark(player, "Global_TurnCount2");  //这个标记是真正进行的回合数，被翻面了不增加
                QVariant rsdata = room->getTag("TurnLengthCount").toInt();
                room->getThread()->trigger(TurnStarted, room, player, rsdata);
                player->play();
            } else {
                room->removeTag("Global_ExtraTurn" + player->objectName());
                room->setPlayerMark(player, "@extra_turn", 0);
                player->turnOver();
            }
        }

        return false;
    }
    default:
        break;
    }

    return GameRule::trigger(triggerEvent, room, player, data);
}

BasaraMode::BasaraMode(QObject *parent)
    : GameRule(parent)
{
    setObjectName("basara_mode");
    events << EventPhaseStart << DamageInflicted << BeforeGameOverJudge;
}

QString BasaraMode::getMappedRole(const QString &role)
{
    static QMap<QString, QString> roles;
    if (roles.isEmpty()) {
        roles["wei"] = "lord";
        roles["shu"] = "loyalist";
        roles["wu"] = "rebel";
        roles["qun"] = "renegade";
    }
    return roles[role];
}

int BasaraMode::getPriority(TriggerEvent) const
{
    return 15;
}

void BasaraMode::playerShowed(ServerPlayer *player) const
{
    Room *room = player->getRoom();
    QString name = player->property("basara_generals").toString();
    if (name.isEmpty())
        return;
    QStringList names = name.split("+");

    if (Config.EnableHegemony) {
        QMap<QString, int> kingdom_roles;
        foreach(ServerPlayer *p, room->getOtherPlayers(player))
            kingdom_roles[p->getKingdom()]++;

        if (kingdom_roles[Sanguosha->getGeneral(names.first())->getKingdom()] >= Config.value("HegemonyMaxShown", 2).toInt()
            && player->getGeneralName() == "anjiang")
            return;
    }

    QString answer = room->askForChoice(player, "RevealGeneral", "yes+no");
    if (answer == "yes") {
        QString general_name = room->askForGeneral(player, names);

        generalShowed(player, general_name);
        if (Config.EnableHegemony) room->getThread()->trigger(GameOverJudge, room, player);
        playerShowed(player);
    }
}

void BasaraMode::generalShowed(ServerPlayer *player, QString general_name) const
{
    Room *room = player->getRoom();
    QString name = player->property("basara_generals").toString();
    if (name.isEmpty())
        return;
    QStringList names = name.split("+");

    if (player->getGeneralName() == "anjiang") {
        room->changeHero(player, general_name, false, false, false, false);

        const General *general = player->getGeneral();
        Q_ASSERT(general != NULL);

        QStringList kingdoms = general->getKingdoms().split("+");
        if (kingdoms.length() > 1) {
            kingdoms.removeOne("god");
            room->setPlayerProperty(player, "kingdom", room->askForKingdom(player, general->objectName() + "_ChooseKingdom"));
        } else {
            if (general->getKingdom() == "god")
                room->setPlayerProperty(player, "kingdom", room->askForKingdom(player));
        }

        if (Config.EnableHegemony)
            room->setPlayerProperty(player, "role", getMappedRole(player->getKingdom()));
    } else {
        room->changeHero(player, general_name, false, false, true, false);
    }

    names.removeOne(general_name);
    player->setProperty("basara_generals", names.join("+"));
    room->notifyProperty(player, player, "basara_generals");

    LogMessage log;
    log.type = "#BasaraReveal";
    log.from = player;
    log.arg = player->getGeneralName();
    if (player->getGeneral2()) {
        log.type = "#BasaraRevealDual";
        log.arg2 = player->getGeneral2Name();
    }
    room->sendLog(log);
}

bool BasaraMode::trigger(TriggerEvent triggerEvent, Room *room, ServerPlayer *player, QVariant &data) const
{
    // Handle global events
    if (player == NULL) {
        if (triggerEvent == GameReady) {
            if (Config.EnableHegemony)
                room->setTag("SkipNormalDeathProcess", true);
            foreach (ServerPlayer *sp, room->getAlivePlayers()) {
                room->setPlayerProperty(sp, "general", "anjiang");
                sp->setGender(General::Sexless);
                room->setPlayerProperty(sp, "kingdom", "god");

                LogMessage log;
                log.type = "#BasaraGeneralChosen";
                log.arg = sp->property("basara_generals").toString().split("+").first();

                if (Config.Enable2ndGeneral) {
                    room->setPlayerProperty(sp, "general2", "anjiang");
                    log.type = "#BasaraGeneralChosenDual";
                    log.arg2 = sp->property("basara_generals").toString().split("+").last();
                }

                room->sendLog(log, sp);
            }
        }
        return false;
    }

    player->tag["triggerEvent"] = triggerEvent;
    player->tag["triggerEventData"] = data; // For AI

    switch (triggerEvent) {
    case CardEffected: {
        if (player->getPhase() == Player::NotActive) {
            CardEffectStruct ces = data.value<CardEffectStruct>();
            if (ces.card)
                if (ces.card->isKindOf("TrickCard") || ces.card->isKindOf("Slash"))
                    playerShowed(player);

            const ProhibitSkill *prohibit = room->isProhibited(ces.from, ces.to, ces.card);
            if (prohibit) {
                if (prohibit->isVisible() && ces.to->hasSkill(prohibit)) {
                    LogMessage log;
                    log.type = "#SkillAvoid";
                    log.from = ces.to;
                    log.arg = prohibit->objectName();
                    log.arg2 = ces.card != NULL ? ces.card->objectName() : "";
                    room->sendLog(log);

                    room->broadcastSkillInvoke(prohibit->objectName());
                    room->notifySkillInvoked(ces.to, prohibit->objectName());
                } else {
                    const Skill *skill = Sanguosha->getMainSkill(prohibit->objectName());
                    if (skill && skill->isVisible() && ces.to->hasSkill(skill)) {
                        QString skill_name = skill->objectName();
                        LogMessage log;
                        log.type = "#SkillAvoid";
                        log.from = ces.to;
                        log.arg = skill_name;
                        log.arg2 = ces.card != NULL ? ces.card->objectName() : "";
                        room->sendLog(log);

                        room->broadcastSkillInvoke(skill_name);
                        room->notifySkillInvoked(ces.to, skill_name);
                    }

                }

                return true;
            }
        }
        break;
    }
    case EventPhaseStart: {
        if (player->getPhase() == Player::RoundStart)
            playerShowed(player);

        break;
    }
    case DamageInflicted: {
        playerShowed(player);
        break;
    }
    case BeforeGameOverJudge: {
        if (player->getGeneralName() == "anjiang") {
            QStringList generals = player->property("basara_generals").toString().split("+");
            room->changePlayerGeneral(player, generals.at(0));

            room->setPlayerProperty(player, "kingdom", player->getGeneral()->getKingdom());
            if (Config.EnableHegemony)
                room->setPlayerProperty(player, "role", getMappedRole(player->getKingdom()));

            generals.takeFirst();
            player->setProperty("basara_generals", generals.join("+"));
            room->notifyProperty(player, player, "basara_generals");
        }
        if (Config.Enable2ndGeneral && player->getGeneral2Name() == "anjiang") {
            QStringList generals = player->property("basara_generals").toString().split("+");
            room->changePlayerGeneral2(player, generals.at(0));
            player->setProperty("basara_generals", QString());
            room->notifyProperty(player, player, "basara_generals");
        }
        break;
    }
    case BuryVictim: {
        DeathStruct death = data.value<DeathStruct>();
        player->bury();
        if (Config.EnableHegemony) {
            ServerPlayer *killer = death.damage ? death.damage->from : NULL;
            if (killer && killer->getKingdom() != "god") {
                if (killer->getKingdom() == player->getKingdom())
                    killer->throwAllHandCardsAndEquips();
                else if (killer->isAlive())
                    killer->drawCards(3, "kill");
            }
            return true;
        }

        break;
    }
    default:
        break;
    }
    return false;
}

