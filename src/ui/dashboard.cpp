#include "dashboard.h"
#include "engine.h"
//#include "settings.h"
//#include "client.h"
#include "standard.h"
//#include "playercarddialog.h"
#include "roomscene.h"
//#include "wind.h"
//#include "clientplayer.h"
#include "pixmapanimation.h"
#include "timed-progressbar.h"
#include "rolecombobox.h"
#include "serverinfostruct.h"
#include "carditem.h"
#include "aux-skills.h"
#include "sprite.h"
#include "heroskincontainer.h"

#include <QGraphicsTextItem>

// LuaAI 调试器:身份倾向标签的 HTML —— 负数染红,正数/零保持青色。
static QString debugRoleHtml(const QString &guess, int loyalist, int renegade)
{
    auto col = [](int v){ return v < 0 ? QStringLiteral("#ff5555") : QStringLiteral("#66ddff"); };
    return QString("<span style='color:#66ddff'>%1:%2 %3</span>"
                   "<span style='color:%4'>%5</span>"
                   "<span style='color:#66ddff'>/%6</span>"
                   "<span style='color:%7'>%8</span>")
            .arg(QCoreApplication::translate("Dashboard", "Guess"), guess, QCoreApplication::translate("Dashboard", "Loyal"))
            .arg(col(loyalist)).arg(loyalist)
            .arg(QCoreApplication::translate("Dashboard", "Rebel"))
            .arg(col(renegade)).arg(renegade);
}

using namespace QSanProtocol;

Dashboard::Dashboard(QGraphicsPixmapItem *widget)
    : button_widget(widget), selected(nullptr), view_as_skill(nullptr), filter(nullptr)
{
    Q_ASSERT(button_widget);
    _dlayout = &G_DASHBOARD_LAYOUT;
    _m_layout = _dlayout;
    m_player = Self;
    _m_leftFrame = _m_rightFrame = _m_middleFrame = nullptr;
    //_m_rightFrameBg = nullptr;
    animations = new EffectAnimation();
    pending_card = nullptr;
    _m_pile_expanded = QMap<QString, QList<int> >();
    for (int i = 0; i < S_EQUIP_AREA_LENGTH; i++) {
        _m_equipSkillBtns[i] = nullptr;
        _m_isEquipsAnimOn[i] = false;
    }
    // At this stage, we cannot decide the dashboard size yet, the whole
    // point in creating them here is to allow PlayerCardContainer to
    // anchor all controls and widgets to the correct frame.
    //
    // Note that 20 is just a random plug-in so that we can proceed with
    // control creation, the actual width is updated when setWidth() is
    // called by its graphics parent.
    _m_width = G_DASHBOARD_LAYOUT.m_leftWidth + G_DASHBOARD_LAYOUT.m_rightWidth + 20;

    _createLeft();
    _createMiddle();
    _createRight();

    // only do this after you create all frames.
    _createControls();
    _createExtraButtons();

    _m_sort_menu = new QMenu(RoomSceneInstance->mainWindow());
    _m_shefu_menu = new QMenu(RoomSceneInstance->mainWindow());
}

bool Dashboard::isAvatarUnderMouse()
{
    return _m_avatarArea->isUnderMouse();
}

void Dashboard::hideControlButtons()
{
    m_btnReverseSelection->hide();
    m_btnSortHandcard->hide();
    m_btnShefu->hide();
    m_btnRenPile->hide();
}

void Dashboard::showControlButtons()
{
    m_btnReverseSelection->show();
    m_btnSortHandcard->show();
}

void Dashboard::showProgressBar(QSanProtocol::Countdown countdown)
{
    _m_progressBar->setCountdown(countdown);
    connect(_m_progressBar, SIGNAL(timedOut()), this, SIGNAL(progressBarTimedOut()));
    _m_progressBar->show();
}

QGraphicsItem *Dashboard::getMouseClickReceiver()
{
    return _m_rightFrame;
}

void Dashboard::_createLeft()
{
    _paintLeftFrame();

    _m_leftFrame->setZValue(-1); // nobody should be under me.
    _createEquipBorderAnimations();
}

int Dashboard::getButtonWidgetWidth() const
{
    Q_ASSERT(_m_buttonSetBg);
    return _m_buttonSetBg->boundingRect().width();
}

void Dashboard::_createMiddle()
{
    _m_middleFrame = new QGraphicsPixmapItem(_m_groupMain);
    _m_middleFrame->setTransformationMode(Qt::SmoothTransformation);

    _m_middleFrame->setZValue(-1); // nobody should be under me.

    // 底部那排按钮拆成「背景」与「按钮本体」两层,各归各位:
    //  - _m_buttonSetBg(平底盘背景图)留在 _m_middleFrame 下、低 z —— 跟原来
    //    一样压在身份/势力图标等之下,不会盖住它们。
    //  - button_widget(自身不再画背景,只剩 确定/取消/结束/托管 四个按钮)提为
    //    Dashboard 直属子项、z=21,浮在「托管」半透明遮罩(trusting_item/text,
    //    z=19/20)之上 —— 托管时「取消托管」点得到;且不在 _m_groupMain 之下,
    //    阵亡灰色滤镜(见 killPlayer)也不会把这几个按钮一起染灰。
    _m_buttonSetBg = new QGraphicsPixmapItem(_m_middleFrame);
    _m_buttonSetBg->setTransformationMode(Qt::SmoothTransformation);
    _m_buttonSetBg->setPixmap(button_widget->pixmap());
    button_widget->setPixmap(QPixmap());
    button_widget->setFlag(ItemHasNoContents);
    button_widget->setParentItem(this);
    button_widget->setZValue(21);

    trusting_item = new QGraphicsPathItem(this);
    trusting_text = new QGraphicsSimpleTextItem(tr("Trusting ..."), this);

    QBrush trusting_brush(G_DASHBOARD_LAYOUT.m_trustEffectColor);
    trusting_item->setBrush(trusting_brush);
    trusting_item->setOpacity(0.36);
    trusting_item->setZValue(19);

    trusting_text->setFont(Config.BigFont);
    trusting_text->setBrush(Qt::white);
    trusting_text->setZValue(20);

    trusting_item->hide();
    trusting_text->hide();
}

void Dashboard::_adjustComponentZValues(bool killed)
{
    PlayerCardContainer::_adjustComponentZValues(killed);
    // make sure right frame is on top because we have a lot of stuffs
    // attached to it, such as the rolecomboBox, which should not be under
    // middle frame
    _layUnder(_m_rightFrame);
    _layUnder(_m_leftFrame);
    _layUnder(_m_middleFrame);
    // button_widget 不再随 _m_middleFrame 排序 —— 它在 _createMiddle 里已固定为
    // Dashboard 直属子项、z=21,需稳定浮在托管遮罩之上,不能被这里重排下去。
    //_layBetween(_m_rightFrameBg, _m_faceTurnedIcon, _m_equipRegions[4]);
}

int Dashboard::width()
{
    return this->_m_width;
}

void Dashboard::repaintAll(bool all)
{
    // 底盘比 m_buttonSetSize 拓出几 px 贴合 modded 底图;尺寸要与 roomscene.cpp
    // createDashboardButtons 里的 widget 保持一致。
    _m_buttonSetBg->setPixmap(scaledKeepingDpr(
        G_ROOM_SKIN.getPixmap(QSanRoomSkin::S_SKIN_KEY_DASHBOARD_BUTTON_SET_BG),
        G_DASHBOARD_LAYOUT.m_buttonSetSize + QSize(2, 2)));
    RoomSceneInstance->redrawDashboardButtons();

    _paintLeftFrame();
    _paintRightFrame();
    _m_skillDock->update();

    updateScreenName(m_player->screenName());

    PlayerCardContainer::repaintAll(all);
	if(all){
		QList<CardItem *> card_items = _createCards(m_player->handCards());
		for (int i = 0; i < m_handCards.length(); i++)
			delete m_handCards[i];
		m_handCards.clear();
		addHandCards(card_items);
		adjustCards(true);
		_updateFrames();
	}
}

void Dashboard::_createRight()
{
    _m_rightFrame = new QGraphicsPixmapItem(_m_groupMain);
    _m_rightFrame->setTransformationMode(Qt::SmoothTransformation);

    _m_rightFrame->setZValue(-1); // nobody should be under me.
    _m_skillDock = new QSanInvokeSkillDock(_m_rightFrame);

    // 手牌数徽标(背景 + 数字)单独挂这一层。它原本是 _m_rightFrame 的子项,
    // 而 _m_rightFrame 整支都在 _m_groupMain(z=0)之下;手牌 CardItem 却是
    // Dashboard 直属子项、z≈11 —— 子树内部 z 抬不过另一支,于是手牌一多铺到
    // 徽标位置就盖住它。这一层提为 Dashboard 直属子项、z=15,稳压手牌之上
    // (仍低于托管遮罩 z=19 与按钮 z=21)。位置在 _updateFrames() 里跟随
    // _m_rightFrame 同步,徽标自身仍用 m_handCardArea 相对定位、坐标系不变。
    _m_handCardNumLayer = new QGraphicsPixmapItem(this);
    _m_handCardNumLayer->setFlag(ItemHasNoContents);
    _m_handCardNumLayer->setZValue(15);

    // 名字层提为 Dashboard 直属高 z 子项,不进 _m_rightFrame 子树,
    // SentbackEffect 灰雾不会盖住名字与身份;_updateFrames 把它贴到
    // _m_rightFrame 同位置,子项继续用原相对坐标。
    _m_nameplateLayer = new QGraphicsPixmapItem(this);
    _m_nameplateLayer->setFlag(ItemHasNoContents);
    _m_nameplateLayer->setZValue(16);
}

void Dashboard::_updateFrames()
{
    // Here is where we adjust all frames to actual width
    QRect rect = QRect(G_DASHBOARD_LAYOUT.m_leftWidth, 0,
                       this->width() - G_DASHBOARD_LAYOUT.m_rightWidth - G_DASHBOARD_LAYOUT.m_leftWidth, G_DASHBOARD_LAYOUT.m_normalHeight);

    _paintMiddleFrame(rect);
    _m_groupDeath->setPos(rect.x(), rect.y());
    _m_groupDeath->setPixmap(QPixmap(rect.size()));

    QRect rect2 = QRect(0, 0, this->width(), G_DASHBOARD_LAYOUT.m_normalHeight);
    trusting_item->setPos(0, 0);
    trusting_text->setPos((rect2.width() - Config.BigFont.pixelSize() * 4.5) / 2,
                          (rect2.height() - Config.BigFont.pixelSize()) / 2);

    Q_ASSERT(button_widget);
    // 背景与按钮本体分属两个坐标系,但要贴在同一处屏幕位置:
    //  - _m_buttonSetBg 是 _m_middleFrame 的子项,坐标相对 middleFrame;
    //  - button_widget 现为 Dashboard 直属子项,X 要补上 middleFrame 的偏移 rect.x()。
    const qreal btnWidth = getButtonWidgetWidth();
    _m_buttonSetBg->setPos(rect.width() - btnWidth, 1);
    button_widget->setPos(rect.x() + rect.width() - btnWidth, rect.y() + 1);

    /*QRectF btnWidgetRect = button_widget->mapRectToItem(this, button_widget->boundingRect());
    m_btnNoNullification->setPos(btnWidgetRect.left() - m_btnNoNullification->boundingRect().width(),
                                 m_btnNoNullification->boundingRect().height() / 5);
*/
    _paintRightFrame();
    _m_rightFrame->setX(_m_width - G_DASHBOARD_LAYOUT.m_rightWidth);
    _m_rightFrame->moveBy(0, m_middleFrameAndRightFrameHeightDiff);

    // 手牌数徽标层贴在 _m_rightFrame 同一处(徽标以 m_handCardArea 相对此处定位),
    // 再叠一个常量偏移贴合 modded 底图上的手牌数槽。
    // _m_groupMain 恒在 (0,0),故 _m_rightFrame 的 pos 在 Dashboard 坐标系下同值。
    _m_handCardNumLayer->setPos(_m_rightFrame->pos() + QPointF(4, 2));
    _m_nameplateLayer->setPos(_m_rightFrame->pos());

    QPainterPath kingdomColorMaskPath;
    QRectF kingdomColorMaskRect;
    if (_m_kingdomColorMaskIcon) {
        kingdomColorMaskRect = _m_kingdomColorMaskIcon->boundingRect();
        kingdomColorMaskRect = _m_kingdomColorMaskIcon->mapRectToItem(this, kingdomColorMaskRect);
    } else {
        kingdomColorMaskRect = _m_rightFrame->mapRectToItem(this, _dlayout->m_kingdomMaskArea);
    }
    kingdomColorMaskRect.adjust(0, -1, 0, -2);
    kingdomColorMaskPath.addRect(kingdomColorMaskRect);

    QRectF rightFrameRect = _m_rightFrame->boundingRect();
    rightFrameRect = _m_rightFrame->mapRectToItem(this, rightFrameRect);
    QPainterPath rightFramePath;
    rightFramePath.addRect(rightFrameRect);

    QRect leftFrameAndMiddleFrameRect = QRect(0, 0, this->width() - G_DASHBOARD_LAYOUT.m_rightWidth,
                                              G_DASHBOARD_LAYOUT.m_normalHeight);
    rightFramePath.addRect(leftFrameAndMiddleFrameRect);

    trusting_item->setPath(kingdomColorMaskPath.united(rightFramePath));
}

void Dashboard::_paintLeftFrame()
{
    QRect rect = QRect(0, 0, G_DASHBOARD_LAYOUT.m_leftWidth, G_DASHBOARD_LAYOUT.m_normalHeight);
    _paintPixmap(_m_leftFrame, rect, _getPixmap(QSanRoomSkin::S_SKIN_KEY_LEFTFRAME), _m_groupMain);
}

void Dashboard::_paintMiddleFrame(const QRect &rect)
{
    _paintPixmap(_m_middleFrame, rect, _getPixmap(QSanRoomSkin::S_SKIN_KEY_MIDDLEFRAME), _m_groupMain);
}

void Dashboard::_paintRightFrame()
{
    QPixmap rightFramePixmap = _getPixmap(QSanRoomSkin::S_SKIN_KEY_RIGHTFRAME);
    int middleFrameHeight = G_DASHBOARD_LAYOUT.m_normalHeight;
    // rightFramePixmap 可能是 @2x 素材(dpr=2):.height() 是物理像素,布局须用逻辑高度,
    // 否则右侧框(及其下方技能区)会被画成 2 倍高。
    int rightFrameHeight = qRound(rightFramePixmap.height() / rightFramePixmap.devicePixelRatio());
    m_middleFrameAndRightFrameHeightDiff = middleFrameHeight - rightFrameHeight;

    int rightFrameWidth = G_DASHBOARD_LAYOUT.m_rightWidth;

    QRect rect = QRect(_m_width - rightFrameWidth,
                       m_middleFrameAndRightFrameHeightDiff,
                       rightFrameWidth,
                       rightFrameHeight);

    _paintPixmap(_m_rightFrame, QRect(0, 0, rect.width(), rect.height()), rightFramePixmap, _m_groupMain);

    if (Config.value("UseFullSkin", true).toBool()) {
        _m_skillDock->setPos(G_DASHBOARD_LAYOUT.m_skillDockLeftMargin,
                             rightFrameHeight - G_DASHBOARD_LAYOUT.m_skillDockBottomMargin);
        _m_skillDock->setWidth(rightFrameWidth - G_DASHBOARD_LAYOUT.m_skillDockRightMargin);
    } else {
        QRect avatar = G_DASHBOARD_LAYOUT.m_avatarArea;
        _m_skillDock->setPos(avatar.left(), avatar.bottom() + G_DASHBOARD_LAYOUT.m_skillButtonsSize[0].height());
        _m_skillDock->setWidth(avatar.width());
    }
}

void Dashboard::setTrust(bool trust)
{
    trusting_item->setVisible(trust);
    trusting_text->setVisible(trust);
}

void Dashboard::setDebugRoleValue(const QString &guess, int loyalist, int renegade)
{
    if (!_m_debugRoleItem) {
        _m_debugRoleItem = new QGraphicsTextItem(_m_groupMain);
        QFont f; f.setPixelSize(14); f.setBold(true);
        _m_debugRoleItem->setFont(f);
        _m_debugRoleItem->setZValue(20001);
        _m_debugRoleItem->setPos(_dlayout->m_avatarArea.left() + 2, _dlayout->m_avatarArea.top() + 2);
    }
    // 主公身份全场公开,忠值/内值对它没有意义,只显示「主公」。
    if (m_player && m_player->getRole() == "lord")
        _m_debugRoleItem->setHtml(QStringLiteral("<span style='color:#ffcc33'>主公</span>"));
    else
        _m_debugRoleItem->setHtml(debugRoleHtml(guess, loyalist, renegade));
    _m_debugRoleItem->setVisible(true);
}

void Dashboard::killPlayer()
{
    trusting_item->hide();
    trusting_text->hide();
	_m_roleComboBox->fix(m_player->getRole());
	_m_roleComboBox->setEnabled(m_player->property("RestPlayer").toBool());
    _updateDeathIcon();
    _m_saveMeIcon->hide();
    if (_m_votesItem) _m_votesItem->hide();
    if (_m_distanceItem) _m_distanceItem->hide();
    QGraphicsColorizeEffect *effect = new QGraphicsColorizeEffect();
    effect->setColor(_m_layout->m_deathEffectColor);
    effect->setStrength(1.0);
    // 灰色滤镜只染主视觉层 _m_groupMain,不染整块 Dashboard —— 否则会连带把
    // 底部按钮(button_widget)一起染灰,导致阵亡询问「是否立即结束」时确定/
    // 取消按钮变灰看不清。button_widget 已不在 _m_groupMain 之下(见 _createMiddle)。
    _m_groupMain->setGraphicsEffect(effect);
    refresh(true);
	_m_deathIcon->show();
    if (ServerInfo.GameMode == "04_1v3" && !m_player->isLord()) {
        _m_votesGot = 6;
        updateVotes(false);
    }
}

void Dashboard::revivePlayer()
{
    _m_votesGot = 0;
    _m_groupMain->setGraphicsEffect(nullptr);
	_m_roleComboBox->setEnabled(true);
    Q_ASSERT(_m_deathIcon);
    _m_deathIcon->hide();
    refresh();
}

bool Dashboard::_addCardItems(QList<CardItem *> &card_items, const CardsMoveStruct &moveInfo)
{
    if (moveInfo.to_place == Player::PlaceSpecial) {
        foreach(CardItem *card, card_items)
            card->setHomeOpacity(0);
        QPointF center = mapFromItem(_getAvatarParent(), _dlayout->m_avatarArea.center());
        QRectF rect = QRectF(0, 0, _dlayout->m_disperseWidth, 0);
        rect.moveCenter(center);
        _disperseCards(card_items, rect, Qt::AlignCenter, true, false);
        return true;
    }

    if (moveInfo.to_place == Player::PlaceEquip)
        addEquips(card_items);
    else if (moveInfo.to_place == Player::PlaceDelayedTrick)
        addDelayedTricks(card_items);
    else if (moveInfo.to_place == Player::PlaceHand)
        addHandCards(card_items);

    adjustCards(true);
    return false;
}

void Dashboard::addHandCards(QList<CardItem *> &card_items)
{
    foreach(CardItem *card_item, card_items)
        _addHandCard(card_item);
    updateHandcardNum();
}

void Dashboard::_addHandCard(CardItem *card_item, bool prepend, const QString &footnote)
{
	//card_item->setEnabled(ClientInstance->getStatus()==Client::Playing&&card_item->getCard()->isAvailable(m_player));
	card_item->setEnabled(false);

    // 卡可能从 TablePile(1.25 倍)被回收到手牌,scale 需复位,否则手牌也变大。
    card_item->setVisualScale(1.0);
    card_item->setHomeOpacity(1.0);
    card_item->setRotation(0.0);
    card_item->setFlag(ItemIsFocusable);
    //if (Config.EnableSuperDrag)
        card_item->setFlag(ItemIsMovable);

    if (!footnote.isEmpty()) {
        card_item->setFootnote(footnote);
        card_item->showFootnote();
    }
    if (prepend) m_handCards.prepend(card_item);
    else m_handCards.append(card_item);

    connect(card_item, SIGNAL(clicked()), this, SLOT(onCardItemClicked()));
    connect(card_item, SIGNAL(double_clicked()), this, SLOT(onCardItemDoubleClicked()));
    connect(card_item, SIGNAL(thrown()), this, SLOT(onCardItemThrown()));
    connect(card_item, SIGNAL(enter_hover()), this, SLOT(onCardItemHover()));
    connect(card_item, SIGNAL(leave_hover()), this, SLOT(onCardItemLeaveHover()));
}

void Dashboard::selectCard(const QString &pattern, bool forward, bool multiple)
{
    if (!multiple && selected && selected->isSelected())
        selected->clickItem();

    // find all cards that match the card type
    QList<CardItem *> matches;
    foreach (CardItem *card_item, m_handCards) {
        //if (card_item->isEnabled() && (pattern == "." || card_item->getCard()->match(pattern)))
        if (card_item->isEnabled() && (pattern == "." || card_item->getCard()->getClassName().startsWith(pattern)))
            matches << card_item;
    }

    if (matches.isEmpty()) {
        if (!multiple || !selected) {
            unselectAll();
            return;
        }
    }

    int index = matches.indexOf(selected), n = matches.length();
    index = (index + (forward ? 1 : n - 1)) % n;

    CardItem *to_select = matches[index];
    if (!to_select->isSelected())
        to_select->clickItem();
    else if (to_select->isSelected() && (!multiple || (multiple && to_select != selected)))
        to_select->clickItem();
    selected = to_select;

    adjustCards();
}

void Dashboard::selectEquip(int position)
{
    int i = position - 1;
    if (_m_equipCards[i] && _m_equipCards[i]->isMarkable()) {
        _m_equipCards[i]->mark(!_m_equipCards[i]->isMarked());
        update();
    }
}

void Dashboard::selectOnlyCard(bool need_only)
{
    if (selected && selected->isSelected())
        selected->clickItem();

    QList<CardItem *> items;
    foreach (CardItem *card_item, m_handCards) {
        if (card_item->isEnabled()) {
            items << card_item;
            if (need_only&&items.length()>0) {
				unselectAll();
				return;
            }
        }
    }
	if(items.length()>0){
		selected = items.first();
		selected->clickItem();
		adjustCards();
		return;
	}

    QList<int> equip_pos;
    for (int i = 0; i < S_EQUIP_AREA_LENGTH; i++) {
        if (_m_equipCards[i] && _m_equipCards[i]->isMarkable()) {
            equip_pos << i;
            if (need_only && equip_pos.length()>1)
				return;
        }
    }
	if(equip_pos.length()>0){
		int pos = equip_pos.first();
		_m_equipCards[pos]->mark(!_m_equipCards[pos]->isMarked());
		update();
	}
}

const Card *Dashboard::getSelected() const
{
    if (view_as_skill)
        return pending_card;
    else if (selected)
        return selected->getCard();
    return nullptr;
}

void Dashboard::selectCard(CardItem *item, bool isSelected)
{
    if (item->isSelected() == isSelected) return;
    m_mutex.lock();

    item->setSelected(isSelected);
    QPointF newPos = item->homePos();
    newPos.setY(newPos.y() + (isSelected ? 1 : -1) * S_PENDING_OFFSET_Y);
    item->setHomePos(newPos);
    selected = item;

    m_mutex.unlock();
}

void Dashboard::unselectAll(const CardItem *except)
{
    selected = nullptr;

    foreach (CardItem *card_item, m_handCards) {
        if (card_item != except)
            selectCard(card_item, false);
    }

    adjustCards(true);
    for (int i = 0; i < S_EQUIP_AREA_LENGTH; i++) {
        if (_m_equipCards[i] && _m_equipCards[i] != except)
            _m_equipCards[i]->mark(false);
    }
    if (view_as_skill) {
        pendings.clear();
        updatePending();
    }
}

QRectF Dashboard::boundingRect() const
{
    return QRectF(0, 0, _m_width, _m_layout->m_normalHeight);
}

void Dashboard::setWidth(int width)
{
    prepareGeometryChange();
    adjustCards(true);
    _m_width = width;
    _updateFrames();
    _updateDeathIcon();
}

QSanSkillButton *Dashboard::addSkillButton(const QString &skillName)
{
    // if it's a equip skill, add it to equip bar
    _mutexEquipAnim.lock();
    for (int i = 0; i < S_EQUIP_AREA_LENGTH; i++) {
        //if (!_m_equipCards[i]) continue;
        //const EquipCard *equip = qobject_cast<const EquipCard *>(_m_equipCards[i]->getCard()->getRealCard());
        //Q_ASSERT(equip);
        // @todo: we must fix this in the server side - add a skill to the card itself instead
        // of getting it from the engine.
        //const Skill *skill = Sanguosha->getSkill(equip);
        //if (skill && skill->objectName() == skillName) {
        if (_m_equipCards[i] && _m_equipCards[i]->objectName() == skillName) {
            // If there is already a button there, then we haven't removed the last skill before attaching
            // a new one. The server must have sent the requests out of order. So crash.
            Q_ASSERT(_m_equipSkillBtns[i] == nullptr);
            _m_equipSkillBtns[i] = new QSanInvokeSkillButton(this);
            _m_equipSkillBtns[i]->setSkill(Sanguosha->getSkill(skillName));
            _m_equipSkillBtns[i]->setVisible(false);
            _m_equipSkillBtns[i]->setObjectName(skillName);
            connect(_m_equipSkillBtns[i], SIGNAL(clicked()), this, SLOT(_onEquipSelectChanged()));
            connect(_m_equipSkillBtns[i], SIGNAL(enable_changed()), this, SLOT(_onEquipSelectChanged()));
            _mutexEquipAnim.unlock();
            return _m_equipSkillBtns[i];
        }
    }
    _mutexEquipAnim.unlock();/*
#ifndef QT_NO_DEBUG
    const Skill *skill = Sanguosha->getSkill(skillName);
    Q_ASSERT(skill && !skill->inherits("WeaponSkill") && !skill->inherits("ArmorSkill") && !skill->inherits("TreasureSkill"));
#endif*/
    if (skillName == "shefu")
        m_btnShefu->show();
    return _m_skillDock->addSkillButtonByName(skillName);
}

QSanSkillButton *Dashboard::removeSkillButton(const QString &skillName)
{
    _mutexEquipAnim.lock();
    for (int i = 0; i < S_EQUIP_AREA_LENGTH; i++) {
        if (_m_equipSkillBtns[i]&&_m_equipSkillBtns[i]->objectName()==skillName) {
            QSanSkillButton *btn = _m_equipSkillBtns[i];
            _m_equipSkillBtns[i] = nullptr;
			_mutexEquipAnim.unlock();
            return btn;
        }
    }
    _mutexEquipAnim.unlock();
	if (skillName == "shefu")
		m_btnShefu->hide();
	return _m_skillDock->removeSkillButtonByName(skillName);
}

void Dashboard::highlightEquip(QString skillName, bool highlight)
{
    for (int i = 0; i < S_EQUIP_AREA_LENGTH; i++) {
        if (_m_equipCards[i]&&_m_equipCards[i]->objectName()==skillName){
            _setEquipBorderAnimation(i, highlight);
			break;
		}
    }
}

void Dashboard::_createExtraButtons()
{
    m_btnReverseSelection = new QSanTextButton(tr("Reverse select"), QSanTextButton::DarkPlate, this);
    m_btnSortHandcard = new QSanTextButton(tr("Sort handcards"), QSanTextButton::DarkPlate, this);
    // 局部用 QSanTextButton* 持有以调用子类方法;成员仍是基类指针。
    QSanTextButton *btnNoNulli = new QSanTextButton(tr("Ask for Nullification"), QSanTextButton::DarkPlateRed, this);
    btnNoNulli->setStyle(QSanButton::S_STYLE_TOGGLE);
    btnNoNulli->setToggledLabel(tr("Don't ask for Nullification"));
    m_btnNoNullification = btnNoNulli;
    m_btnShefu = new QSanTextButton(tr("Shefu"), QSanTextButton::DarkPlate, this);
    m_btnRenPile = new QSanTextButton(tr("Renpile"), QSanTextButton::DarkPlate, this);
    // @todo: auto hide.
    qreal pos = G_DASHBOARD_LAYOUT.m_leftWidth, height=-m_btnReverseSelection->boundingRect().height();
    m_btnReverseSelection->setPos(pos, height);
    pos += m_btnReverseSelection->boundingRect().right();
    m_btnSortHandcard->setPos(pos, height);
    pos += m_btnSortHandcard->boundingRect().right();
    m_btnNoNullification->setPos(pos, height);
    pos += m_btnNoNullification->boundingRect().right();
    m_btnShefu->setPos(pos, height);
    pos += m_btnShefu->boundingRect().right();
    m_btnRenPile->setPos(pos, height);

    m_btnNoNullification->hide();
    m_btnShefu->hide();
    m_btnRenPile->hide();
    connect(m_btnReverseSelection, SIGNAL(clicked()), this, SLOT(reverseSelection()));
    connect(m_btnSortHandcard, SIGNAL(clicked()), this, SLOT(sortCards()));
    connect(m_btnNoNullification, SIGNAL(clicked()), this, SLOT(cancelNullification()));
    connect(m_btnShefu, SIGNAL(clicked()), this, SLOT(setShefuState()));
    connect(m_btnRenPile, SIGNAL(clicked()), this, SLOT(setRenPileState()));
}

void Dashboard::skillButtonActivated()
{
    QSanSkillButton *button = qobject_cast<QSanSkillButton *>(sender());
    foreach (QSanSkillButton *btn, _m_skillDock->getAllSkillButtons()) {
        if (button == btn) continue;

        if (btn->getViewAsSkill() && btn->isDown())
            btn->setState(QSanButton::S_STATE_UP);
    }

    for (int i = 0; i < S_EQUIP_AREA_LENGTH; i++) {
        if (button == _m_equipSkillBtns[i]) continue;

        if (_m_equipSkillBtns[i])
            _m_equipSkillBtns[i]->setEnabled(false);
    }
}

void Dashboard::skillButtonDeactivated()
{
    foreach (QSanSkillButton *btn, _m_skillDock->getAllSkillButtons()) {
        if (btn->getViewAsSkill() && btn->isDown())
            btn->setState(QSanButton::S_STATE_UP);
    }

    for (int i = 0; i < S_EQUIP_AREA_LENGTH; i++) {
        if (_m_equipSkillBtns[i]) {
            _m_equipSkillBtns[i]->setEnabled(true);
            if (_m_equipSkillBtns[i]->isDown())
                _m_equipSkillBtns[i]->click();
        }
    }
}

void Dashboard::selectAll()
{
    foreach (const QString &pile, m_player->getPileNames()) {
        if (pile == "wooden_ox" || pile.startsWith("&"))
            retractPileCards(pile);
    }
    if (view_as_skill) {
        unselectAll();
        foreach (CardItem *card_item, m_handCards) {
            selectCard(card_item, true);
            pendings << card_item;
        }
        updatePending();
    }
    adjustCards(true);
}

void Dashboard::cardTip(int id)
{
	foreach(CardItem *h, m_handCards){
		if(h->getId()==id){
            QStringList footnotes;
			const Card *card = Sanguosha->getCard(id, false);
            foreach (QString tip, card->getTips())
                footnotes << Sanguosha->translate(tip);
            if (!(card->getSkillName().isEmpty()||Sanguosha->getEngineCard(id)->objectName().contains("_zhizhe_"))) {
				QString info = Sanguosha->translate(card->objectName());
				info.append(Sanguosha->translate(card->getSuitString()));
				info.append(card->getNumberString());
				footnotes << info;
            }
			h->setFootnote(footnotes.join(","));
			h->showFootnote();
		}
	}
}

void Dashboard::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *)
{
    painter->setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
}

void Dashboard::mouseReleaseEvent(QGraphicsSceneMouseEvent *mouseEvent)
{
    PlayerCardContainer::mouseReleaseEvent(mouseEvent);

    int i;
	CardItem *to_select = nullptr;
    for (i = 0; i < S_EQUIP_AREA_LENGTH; i++) {
        if (_m_equipRegions[i]->isUnderMouse()) {
            to_select = _m_equipCards[i];
            break;
        }
    }
    if (!to_select) return;
    if (_m_equipSkillBtns[i] != nullptr && _m_equipSkillBtns[i]->isEnabled())
        _m_equipSkillBtns[i]->click();
    else if (to_select->isMarkable()) {
        // According to the game rule, you cannot select a weapon as a card when
        // you are invoking the skill of that equip. So something must be wrong.
        // Crash.
        Q_ASSERT(_m_equipSkillBtns[i] == nullptr || !_m_equipSkillBtns[i]->isDown());
        to_select->mark(!to_select->isMarked());
        update();
    }
}

void Dashboard::_onEquipSelectChanged()
{
    QSanSkillButton *btn = qobject_cast<QSanSkillButton *>(sender());
    if (btn) {
        for (int i = 0; i < S_EQUIP_AREA_LENGTH; i++) {
            if (_m_equipSkillBtns[i] == btn) {
                _setEquipBorderAnimation(i, btn->isDown());
                break;
            }
        }
    } else {
        CardItem *equip = qobject_cast<CardItem *>(sender());
        // Do not remove this assertion. If equip is nullptr here, some other
        // sources that could select equip has not been considered and must
        // be implemented.
        Q_ASSERT(equip);
        for (int i = 0; i < S_EQUIP_AREA_LENGTH; i++) {
            if (_m_equipCards[i] == equip) {
                _setEquipBorderAnimation(i, equip->isMarked());
                break;
            }
        }
    }
}

void Dashboard::_createEquipBorderAnimations()
{
    for (int i = 0; i < S_EQUIP_AREA_LENGTH; i++) {
        _m_equipBorders[i] = new PixmapAnimation();
        _m_equipBorders[i]->setParentItem(_getEquipParent());
        _m_equipBorders[i]->setPath("image/system/emotion/equipborder/");
        if (!_m_equipBorders[i]->valid()) {
            delete _m_equipBorders[i];
            _m_equipBorders[i] = nullptr;
            continue;
        }
        // 边框位置必须跟着 _equipSlotPos 走,否则选中态不贴合卡牌实际落点
        _m_equipBorders[i]->setPos(_dlayout->m_equipBorderPos + _dlayout->m_equipSelectedOffset + _equipSlotPos(i));
        _m_equipBorders[i]->hide();
    }
}

void Dashboard::_setEquipBorderAnimation(int index, bool turnOn)
{
    _mutexEquipAnim.lock();
    if (_m_isEquipsAnimOn[index] == turnOn) {
        _mutexEquipAnim.unlock();
        return;
    }

    // 终点必须用 _equipSlotPos:不然一激活就漂回 layout 原始 topLeft,取消也回不到对齐位
    QPoint newPos = _equipSlotPos(index);
    if (turnOn) newPos = _dlayout->m_equipSelectedOffset + newPos;

    _m_equipAnim[index]->stop();
    _m_equipAnim[index]->clear();
    QPropertyAnimation *anim = new QPropertyAnimation(_m_equipRegions[index], "pos");
    anim->setEndValue(newPos);
    anim->setDuration(200);
    _m_equipAnim[index]->addAnimation(anim);
    connect(anim, SIGNAL(finished()), anim, SLOT(deleteLater()));
    anim = new QPropertyAnimation(_m_equipRegions[index], "opacity");
    anim->setEndValue(255);
    anim->setDuration(200);
    _m_equipAnim[index]->addAnimation(anim);
    connect(anim, SIGNAL(finished()), anim, SLOT(deleteLater()));
    _m_equipAnim[index]->start();

    Q_ASSERT(_m_equipBorders[index]);
    if (turnOn) {
        _m_equipBorders[index]->show();
        _m_equipBorders[index]->start();
    } else {
        _m_equipBorders[index]->hide();
        _m_equipBorders[index]->stop();
    }

    _m_isEquipsAnimOn[index] = turnOn;
    _mutexEquipAnim.unlock();
}

void Dashboard::sortHandCards(QList<int>hands)
{
	QList<CardItem *>m_hands;
	foreach(int id, hands){
		foreach(CardItem *h, m_handCards){
			if(h->getId()==id)
				m_hands << h;
		}
	}
    if(m_hands.length()!=m_handCards.length()) return;
	m_handCards = m_hands;
	_adjustCards();
}

void Dashboard::adjustCards(bool playAnimation)
{
    _adjustCards();
    foreach(CardItem *card, m_handCards)
        card->goBack(playAnimation);
}

void Dashboard::_adjustCards()
{
    int n = m_handCards.length();
    if (n<1) return;
    int maxCards = Config.MaxCards;
    if (maxCards >= n)
        maxCards = n;
    else if (maxCards <= (n - 1) / 2 + 1)
        maxCards = (n - 1) / 2 + 1;
    QList<CardItem *> row;
    int cardHeight = G_COMMON_LAYOUT.m_cardNormalHeight;
    QSanRoomSkin::DashboardLayout *layout = (QSanRoomSkin::DashboardLayout *)_m_layout;
    int middleWidth = _m_width - layout->m_leftWidth - layout->m_rightWidth - getButtonWidgetWidth();
    // 常量偏移把手牌槽贴到 modded 底图画好的卡槽位置
    QRect rowRect = QRect(layout->m_leftWidth + 4, layout->m_normalHeight - cardHeight + 3, middleWidth, cardHeight);
    for (int i = 0; i < maxCards; i++)
        row.push_back(m_handCards[i]);

    _m_highestZ = n;
    _disperseCards(row, rowRect, Qt::AlignLeft, true, true);

    if(maxCards<n){
		row.clear();
		rowRect.translate(0, 1.5 * S_PENDING_OFFSET_Y);
		for (int i = maxCards; i < n; i++)
			row.push_back(m_handCards[i]);

		_m_highestZ = 0;
		_disperseCards(row, rowRect, Qt::AlignLeft, true, true);
	}

    for (int i = 0; i < n; i++) {
        if (m_handCards[i]->isSelected()) {
            QPointF newPos = m_handCards[i]->homePos();
            newPos.setY(newPos.y() + S_PENDING_OFFSET_Y);
            m_handCards[i]->setHomePos(newPos);
        }
    }
}

int Dashboard::getMiddleWidth()
{
    return _m_width - G_DASHBOARD_LAYOUT.m_leftWidth - G_DASHBOARD_LAYOUT.m_rightWidth;
}

QList<CardItem *> Dashboard::cloneCardItems(QList<int> card_ids)
{
    QList<CardItem *> result;
    foreach (int card_id, card_ids) {
        CardItem *card_item = CardItem::FindItem(m_handCards, card_id);
        CardItem *new_card = _createCard(card_id);
        Q_ASSERT(card_item);
        if (card_item) {
            new_card->setPos(card_item->pos());
            new_card->setHomePos(card_item->homePos());
        }
        result.append(new_card);
    }
    return result;
}

QList<CardItem *> Dashboard::removeHandCards(const QList<int> &card_ids)
{
    QList<CardItem *> result;
    foreach (int card_id, card_ids) {
        CardItem *card_item = CardItem::FindItem(m_handCards, card_id);
        if (card_item == selected) selected = nullptr;
        Q_ASSERT(card_item);
        if (card_item) {
            animations->effectOut(card_item);
            m_handCards.removeOne(card_item);
            card_item->disconnect(this);
            result.append(card_item);
        }
    }
    updateHandcardNum();
    return result;
}

QList<CardItem *> Dashboard::removeCardItems(const QList<int> &card_ids, Player::Place place)
{
    QList<CardItem *> result;
    bool pileNeedAdjust = false;
    if (place == Player::PlaceHand)
        result = removeHandCards(card_ids);
    else if (place == Player::PlaceEquip)
        result = removeEquips(card_ids);
    else if (place == Player::PlaceDelayedTrick)
        result = removeDelayedTricks(card_ids);
    else if (place == Player::PlaceSpecial) {
        foreach (int card_id, card_ids) {
            result.push_back(_createCard(card_id));
			
            foreach (QList<int> expanded, _m_pile_expanded) {
                if (expanded.contains(card_id)) {
                    QString key = _m_pile_expanded.key(expanded);
                    _m_pile_expanded[key].removeOne(card_id);
					
                    CardItem * card_item = CardItem::FindItem(m_handCards, card_id);
                    if (card_item == selected) selected = nullptr;
                    Q_ASSERT(card_item);
                    if (card_item) {
                        m_handCards.removeOne(card_item);
                        card_item->disconnect(this);
                        card_item->deleteLater();
                    }
                    pileNeedAdjust = true;
                }
            }
        }
    } else
        Q_ASSERT(false);
	
    //Q_ASSERT(result.size() == card_ids.size());
    if (place == Player::PlaceHand)
        adjustCards();
    else if (result.size() > 1 || place == Player::PlaceSpecial) {
        QRect rect(0, 0, _dlayout->m_disperseWidth, 0);
        QPointF center(0, 0);
        if (place == Player::PlaceEquip || place == Player::PlaceDelayedTrick) {
            for (int i = 0; i < result.size(); i++)
                center += result[i]->pos();
            center = 1.0 / result.length() * center;
        } else if (place == Player::PlaceSpecial)
            center = mapFromItem(_getAvatarParent(), _dlayout->m_avatarArea.center());
        else
            Q_ASSERT(false);
        rect.moveCenter(center.toPoint());
        _disperseCards(result, rect, Qt::AlignCenter, false, false);
		
        if (pileNeedAdjust)
            adjustCards();
    }
    update();
    return result;
}

void Dashboard::updateAvatar()
{
    PlayerCardContainer::updateAvatar();
    _m_skillDock->update();
}

bool CompareByNumber(const CardItem *a, const CardItem *b)
{
    return Card::CompareByNumber(a->getCard(), b->getCard());
}

bool CompareBySuit(const CardItem *a, const CardItem *b)
{
    return Card::CompareBySuit(a->getCard(), b->getCard());
}

bool CompareByType(const CardItem *a, const CardItem *b)
{
    return Card::CompareByType(a->getCard(), b->getCard());
}

void Dashboard::sortCards()
{
    if (m_handCards.isEmpty()||(m_player&&m_player->property("NotSortHands").toBool())) return;

    QMenu *menu = _m_sort_menu;
    menu->clear();
    menu->setTitle(tr("Sort handcards"));

    QAction *action1 = menu->addAction(tr("Sort by type"));
    action1->setData((int)ByType);

    QAction *action2 = menu->addAction(tr("Sort by suit"));
    action2->setData((int)BySuit);

    QAction *action3 = menu->addAction(tr("Sort by number"));
    action3->setData((int)ByNumber);

    connect(action1, SIGNAL(triggered()), this, SLOT(beginSorting()));
    connect(action2, SIGNAL(triggered()), this, SLOT(beginSorting()));
    connect(action3, SIGNAL(triggered()), this, SLOT(beginSorting()));

    QPointF posf = QCursor::pos();
    menu->popup(QPoint(posf.x(), posf.y()));
}

void Dashboard::beginSorting()
{
    QAction *action = qobject_cast<QAction *>(sender());
    SortType type = ByType;
    if (action)
        type = (SortType)(action->data().toInt());

    switch (type) {
    case ByType: std::sort(m_handCards.begin(), m_handCards.end(), CompareByType); break;
    case BySuit: std::sort(m_handCards.begin(), m_handCards.end(), CompareBySuit); break;
    case ByNumber: std::sort(m_handCards.begin(), m_handCards.end(), CompareByNumber); break;
    default: Q_ASSERT(false);
    }

    adjustCards();
}

void Dashboard::reverseSelection()
{
    if (!view_as_skill) return;

    QList<CardItem *> selected_items;
    foreach(CardItem *item, m_handCards)
        if (item->isSelected()) {
            item->clickItem();
            selected_items << item;
        }
    foreach(CardItem *item, m_handCards)
        if (item->isEnabled() && !selected_items.contains(item))
            item->clickItem();
    adjustCards();
}

void Dashboard::cancelNullification()
{
    ClientInstance->m_noNullificationThisTime = !ClientInstance->m_noNullificationThisTime;
    if (Sanguosha->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_RESPONSE_USE
        && Sanguosha->getCurrentCardUsePattern() == "nullification"
        && RoomSceneInstance->isCancelButtonEnabled()) {
        RoomSceneInstance->doCancelButton();
    }
}

void Dashboard::controlNullificationButton(bool show)
{
    if (ClientInstance->getReplayer()) return;
    // 常驻:开「跳过无效询问」+ Self 自带无懈能力(无懈牌 / 可当无懈用的技能)→ 按钮一直显示,
    // 且按下态跟随「是否已设不询问」、跨锦囊不复位;否则维持「被问时才显示、每次复位为未按下」的旧行为。
    bool persistent = Config.SkipInvalidAsk && m_player && m_player->hasNullification();
    if (persistent) {
        m_btnNoNullification->setState(ClientInstance->m_noNullificationThisTime
                                       ? QSanButton::S_STATE_DOWN : QSanButton::S_STATE_UP);
        m_btnNoNullification->setVisible(true);
    } else {
        m_btnNoNullification->setState(QSanButton::S_STATE_UP);
        m_btnNoNullification->setVisible(show);
    }
}

void Dashboard::setShefuState()
{
    QMenu *menu = _m_shefu_menu;
    menu->clear();
    menu->setTitle(tr("Shefu"));

    foreach (QString mark_name, m_player->getMarkNames()) {
        if (mark_name.startsWith("Shefu_")) {
            int id = m_player->getMark(mark_name) - 1;
            if (id == -1) continue;
            const Card *c = Sanguosha->getCard(id);
            QString card_name = mark_name.mid(6);
            QString name = QString("%1 [%2]").arg(c->getFullName()).arg(Sanguosha->translate(card_name));
            menu->addAction(G_ROOM_SKIN.getCardSuitPixmap(c->getSuit()), name);
        }
    }

    menu->addSeparator();

    QAction *action1 = menu->addAction(tr("Shefu Ask All"));
    action1->setData((int)RoomScene::ShefuAskAll);
    action1->setCheckable(true);
    action1->setChecked(RoomSceneInstance->m_ShefuAskState == RoomScene::ShefuAskAll);

    QAction *action2 = menu->addAction(tr("Shefu Ask Necessary"));
    action2->setData((int)RoomScene::ShefuAskNecessary);
    action2->setCheckable(true);
    action2->setChecked(RoomSceneInstance->m_ShefuAskState == RoomScene::ShefuAskNecessary);

    QAction *action3 = menu->addAction(tr("Shefu Ask None"));
    action3->setData((int)RoomScene::ShefuAskNone);
    action3->setCheckable(true);
    action3->setChecked(RoomSceneInstance->m_ShefuAskState == RoomScene::ShefuAskNone);

    connect(action1, SIGNAL(triggered()), this, SLOT(changeShefuState()));
    connect(action2, SIGNAL(triggered()), this, SLOT(changeShefuState()));
    connect(action3, SIGNAL(triggered()), this, SLOT(changeShefuState()));

    QPointF posf = QCursor::pos();
    menu->popup(QPoint(posf.x(), posf.y()));
}

void Dashboard::changeShefuState()
{
    QAction *action = qobject_cast<QAction *>(sender());
    Q_ASSERT(action);
    RoomSceneInstance->m_ShefuAskState = (RoomScene::ShefuAskState)(action->data().toInt());
}

void Dashboard::setRenPileState()
{
    QPointF posf = QCursor::pos();
    _m_renpile_menu->popup(QPoint(posf.x(), posf.y()));
}

void Dashboard::disableAllCards()
{
    m_mutexEnableCards.lock();
    foreach(CardItem *card_item, m_handCards)
        card_item->setEnabled(false);
    m_mutexEnableCards.unlock();
}

void Dashboard::enableCards()
{
    m_mutexEnableCards.lock();
    foreach (const QString &pile, m_player->getPileNames()) {
        if (pile == "wooden_ox" || pile.startsWith("&"))
            expandPileCards(pile);
    }
    foreach(CardItem *card_item, m_handCards)
        card_item->setEnabled(card_item->getCard()->isAvailable(m_player));/*
    for (int i = 0; i < S_EQUIP_AREA_LENGTH; i++) {
        if (_m_equipCards[i]&&_m_equipSkillBtns[i]) {
            const ViewAsSkill*vs = Sanguosha->getViewAsSkill(_m_equipCards[i]->objectName());
			_m_equipCards[i]->setMarkable(vs&&vs->isEnabledAtPlay(m_player));
            _m_equipCards[i]->setEnabled(_m_equipCards[i]->isMarkable());
			_m_equipSkillBtns[i]->setEnabled(_m_equipCards[i]->isMarkable());

			if(_m_equipCards[i]->isMarkable())
                _m_equipRegions[i]->setOpacity(1.0);
			else
                _m_equipRegions[i]->setOpacity(0.7);
        }
    }*/
    m_mutexEnableCards.unlock();
}

void Dashboard::enableAllCards()
{
    m_mutexEnableCards.lock();
    foreach(CardItem *card_item, m_handCards)
        card_item->setEnabled(true);
    m_mutexEnableCards.unlock();
}

void Dashboard::startPending(const ViewAsSkill *skill)
{
    m_mutexEnableCards.lock();
    view_as_skill = skill;
    pendings.clear();
    unselectAll();

    bool expand = (skill && skill->isResponseOrUse());
    if (!expand && skill && skill->inherits("ResponseSkill")) {
        const ResponseSkill *resp_skill = qobject_cast<const ResponseSkill *>(skill);
        expand = resp_skill->getRequest() == Card::MethodResponse || resp_skill->getRequest() == Card::MethodUse;
    }

    retractAllSkillPileCards();
	foreach (const QString &pile, m_player->getPileNames()) {
		if (pile == "wooden_ox" || pile.startsWith("&")){
			if(expand) expandPileCards(pile);
			else retractPileCards(pile);
		}
	}

    if (skill && !skill->getExpandPile().isEmpty()) {
        foreach(const QString &pile_name, skill->getExpandPile().split(",")) {
            if (expand&&(pile_name == "wooden_ox" || pile_name.startsWith("&"))) continue;
            expandPileCards(pile_name);
        }
    }
    for (int i = 0; i < S_EQUIP_AREA_LENGTH; i++) {
        if (_m_equipCards[i] != nullptr)
            connect(_m_equipCards[i], SIGNAL(mark_changed()), this, SLOT(onMarkChanged()));
    }

    updatePending();
    m_mutexEnableCards.unlock();
}

void Dashboard::stopPending()
{
    m_mutexEnableCards.lock();
    if (view_as_skill) {
        if (view_as_skill->objectName().contains("guhuo")) {
            foreach(CardItem *item, m_handCards)
                item->hideFootnote();
        } 
        if (!view_as_skill->getExpandPile().isEmpty()) {
            foreach (const QString &pile_name, view_as_skill->getExpandPile().split(","))
                retractPileCards(pile_name);
        }
    }
    view_as_skill = nullptr;
    pending_card = nullptr;
    foreach (const QString &pile, m_player->getPileNames()) {
        if (pile == "wooden_ox" || pile.startsWith("&"))
            retractPileCards(pile);
    }
    emit card_selected(nullptr);

    foreach (CardItem *item, m_handCards) {
        item->setEnabled(false);
        animations->effectOut(item);
    }

    for (int i = 0; i < S_EQUIP_AREA_LENGTH; i++) {
        if (_m_equipCards[i]) {
            _m_equipCards[i]->mark(false);
            _m_equipCards[i]->setMarkable(false);
            _m_equipRegions[i]->setOpacity(1.0);
            _m_equipCards[i]->setEnabled(false);
            disconnect(_m_equipCards[i], SIGNAL(mark_changed()));
        }
    }
    pendings.clear();
    adjustCards(true);
    m_mutexEnableCards.unlock();
}

void Dashboard::expandPileCards(const QString &pile_name)
{
    if (_m_pile_expanded.contains(pile_name)) return;
    //_m_pile_expanded << pile_name;
    QString new_name = pile_name;
    QList<int> pile;

    if (new_name.startsWith("/")) {
        new_name = new_name.mid(1);

        QString equip = new_name.split("/").first();

        foreach(const Player *p, m_player->getAliveSiblings()) {
            foreach (const Card *card, p->getEquips()) {
                if (card->isKindOf(equip.toStdString().c_str()))
                    pile << card->getId();
            }
        }
        new_name = new_name.split("/").last();
    } else if (new_name.startsWith("%")) {
        new_name = new_name.mid(1);
        foreach(const Player *p, m_player->getAliveSiblings())
            pile += p->getPile(new_name);
    } else
        pile = m_player->getPile(new_name);
    if (pile.isEmpty()) return;
    QList<CardItem *> card_items = _createCards(pile);
    foreach (CardItem *card_item, card_items) {
        card_item->setPos(mapFromScene(card_item->scenePos()));
        card_item->setParentItem(this);
        _addHandCard(card_item, true, Sanguosha->translate(new_name));
    }
    adjustCards();
    _playMoveCardsAnimation(card_items, false);
    update();
    _m_pile_expanded[pile_name] = pile;
}

void Dashboard::retractPileCards(const QString &pile_name)
{
    foreach (int id, _m_pile_expanded.value(pile_name)) {
        CardItem *card_item = CardItem::FindItem(m_handCards, id);
        if (card_item == selected) selected = nullptr;
        Q_ASSERT(card_item);
        if (card_item) {
            m_handCards.removeOne(card_item);
            card_item->disconnect(this);
            delete card_item;
        }
    }
    _m_pile_expanded.remove(pile_name);
    adjustCards();
    update();
}

void Dashboard::retractAllSkillPileCards()
{
    foreach (const QString &pileName, _m_pile_expanded.keys()) {
        //if (pileName == "wooden_ox" || pileName.startsWith("&"))
            retractPileCards(pileName);
    }
}

void Dashboard::onCardItemClicked()
{
    CardItem *card_item = qobject_cast<CardItem *>(sender());
    if (!card_item) return;

    if (view_as_skill) {
        if (card_item->isSelected()) {
            selectCard(card_item, false);
            pendings.removeOne(card_item);
        } else {
            if (view_as_skill->inherits("OneCardViewAsSkill"))
                unselectAll();
            selectCard(card_item, true);
            pendings << card_item;
        }

        updatePending();
    } else {
        if (card_item->isSelected()) {
            unselectAll();
            emit card_selected(nullptr);
        } else {
            unselectAll();
            selectCard(card_item, true);
            selected = card_item;

            emit card_selected(selected->getCard());
        }
    }
}

void Dashboard::updatePending()
{
    if (!view_as_skill) return;
    QList<const Card *> cards, pended;
    foreach(CardItem *item, pendings)
        cards.append(item->getCard());

    if (!view_as_skill->inherits("OneCardViewAsSkill"))
        pended = cards;
    foreach (CardItem *item, m_handCards) {
        if (!item->isSelected() || pendings.isEmpty())
            item->setEnabled(view_as_skill->viewFilter(pended,item->getCard()));
        if (!item->isEnabled())
            animations->effectOut(item);
    }

    for (int i = 0; i < S_EQUIP_AREA_LENGTH; i++) {
        if (_m_equipCards[i]) {
            if(!_m_equipCards[i]->isMarked())
				_m_equipCards[i]->setMarkable(view_as_skill->viewFilter(pended,_m_equipCards[i]->getCard()));

			if(_m_equipCards[i]->isMarkable()||(_m_equipSkillBtns[i]&&_m_equipSkillBtns[i]->isEnabled()))
                _m_equipRegions[i]->setOpacity(1.0);
			else
                _m_equipRegions[i]->setOpacity(0.7);
        }
    }

    const Card *new_pending_card = view_as_skill->viewAs(cards);
    if (pending_card != new_pending_card) {
        if (pending_card && !pending_card->parent() && pending_card->isVirtualCard())
            delete pending_card;/*
        if (view_as_skill->objectName().contains("guhuo")&&new_pending_card
            && Sanguosha->getCurrentCardUseReason() == CardUseStruct::CARD_USE_REASON_PLAY) {
            foreach (CardItem *item, m_handCards) {
                if (item->getCard() == cards.first()) {
					item->hideFootnote();
                    const SkillCard *guhuo = qobject_cast<const SkillCard *>(new_pending_card);
                    item->setFootnote(Sanguosha->translate(guhuo->getUserString()));
                    item->showFootnote();
                }
            }
        }*/
        pending_card = new_pending_card;
        emit card_selected(pending_card);
    }
}

void Dashboard::clearPendings()
{
    selected = nullptr;
    foreach(CardItem *item, m_handCards)
        selectCard(item, false);
    pendings.clear();
}

void Dashboard::onCardItemDoubleClicked()
{
    if (!Config.EnableDoubleClick) return;
    CardItem *card_item = qobject_cast<CardItem *>(sender());
    if (card_item) {
        if (!view_as_skill) selected = card_item;
        animations->effectOut(card_item);
        emit card_to_use();
    }
}

void Dashboard::onCardItemThrown()
{
    CardItem *card_item = qobject_cast<CardItem *>(sender());
    if (card_item) {
        if (!view_as_skill) selected = card_item;
        emit card_to_use();
    }
}

void Dashboard::onCardItemHover()
{
    QGraphicsItem *card_item = qobject_cast<QGraphicsItem *>(sender());
    if (!card_item) return;

    animations->emphasize(card_item);
}

void Dashboard::onCardItemLeaveHover()
{
    QGraphicsItem *card_item = qobject_cast<QGraphicsItem *>(sender());
    if (!card_item) return;

    animations->effectOut(card_item);
}

void Dashboard::onMarkChanged()
{
    CardItem *card_item = qobject_cast<CardItem *>(sender());

    Q_ASSERT(card_item->isEquipped());

    if (card_item) {
        if (card_item->isMarked()) {
            if (!pendings.contains(card_item)) {
                if (view_as_skill && view_as_skill->inherits("OneCardViewAsSkill"))
                    unselectAll(card_item);
                pendings.append(card_item);
            }
        } else
            pendings.removeOne(card_item);

        updatePending();
    }
}

const ViewAsSkill *Dashboard::currentSkill() const
{
    return view_as_skill;
}

const Card *Dashboard::pendingCard() const
{
    return pending_card;
}

QPointF Dashboard::getHeroSkinContainerPosition() const
{
    QRectF avatarParentRect = _m_rightFrame->sceneBoundingRect();
    QRectF heroSkinContainerRect = (m_primaryHeroSkinContainer != NULL)
        ? m_primaryHeroSkinContainer->boundingRect()
        : m_secondaryHeroSkinContainer->boundingRect();;
    return QPointF(avatarParentRect.left() - heroSkinContainerRect.width() - 120,
        avatarParentRect.bottom() - heroSkinContainerRect.height() - 5);
}

