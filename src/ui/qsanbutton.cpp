#include "qsanbutton.h"
//#include "clientplayer.h"
//#include "skin-bank.h"
#include "engine.h"
#include "roomscene.h"
#include "settings.h"
#include "fpscounter.h"

QSanButton::QSanButton(QGraphicsItem *parent) : QGraphicsObject(parent)
{
    _m_state = S_STATE_UP;
    _m_style = S_STYLE_PUSH;
    _m_mouseEntered = false;
    setSize(QSize(0, 0));
    setAcceptHoverEvents(true);
    setAcceptedMouseButtons(Qt::LeftButton);
}

QSanButton::QSanButton(const QString &groupName, const QString &buttonName, QGraphicsItem *parent)
    : QGraphicsObject(parent)
{
    _m_state = S_STATE_UP;
    _m_style = S_STYLE_PUSH;
    _m_groupName = groupName;
    _m_buttonName = buttonName;
    _m_mouseEntered = false;

    for (int i = 0; i < (int)S_NUM_BUTTON_STATES; i++)
        _m_bgPixmap[i] = G_ROOM_SKIN.getButtonPixmap(groupName, buttonName, (QSanButton::ButtonState)i);
    // 取逻辑尺寸(物理像素 ÷ devicePixelRatio):@2x 素材物理 140×140、逻辑 70×70,
    // 占位须按逻辑算。随后调 setRect 的按钮会被布局表尺寸覆盖,这里只对不调
    // setRect、直接吃素材尺寸的按钮(如录像回放键)起作用。
    setSize(_m_bgPixmap[0].size() / _m_bgPixmap[0].devicePixelRatio());

    setAcceptHoverEvents(true);
    setAcceptedMouseButtons(Qt::LeftButton);
}

void QSanButton::click()
{
    if (isEnabled())
        _onMouseClick(true);
}

bool QSanButton::isMouseInside() const
{
    QGraphicsScene *scenePtr = scene();
    if (nullptr == scenePtr) {
        return false;
    }

    QPoint cursorPos = QCursor::pos();
    foreach (QGraphicsView *view, scenePtr->views()) {
        QPointF pos = mapFromScene(view->mapToScene(view->mapFromGlobal(cursorPos)));
        if (_isMouseInside(pos)) {
            return true;
        }
    }

    return false;
}

QRectF QSanButton::boundingRect() const
{
    return QRectF(0, 0, _m_size.width(), _m_size.height());
}

void QSanButton::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *)
{
    // 按素材的「逻辑尺寸」绘制:drawPixmap 会按 pixmap 的 devicePixelRatio,把
    // @2x 素材自动画成一半的物理大小,落点、占位与 1x 完全一致,只是更清晰。
    // 不能缩进 boundingRect —— 平台按钮(确定/取消等)的弯月美术本就画得比
    // 点击热区大、故意超出热区,缩进热区会压扁变形。
    const QPixmap &pm = _m_bgPixmap[(int)_m_state];
    if (pm.isNull())
        return;
    painter->setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter->drawPixmap(0, 0, pm);
}

void QSanButton::setSize(QSize newSize)
{
    _m_size = newSize;
    if (_m_size.width() == 0 || _m_size.height() == 0) {
        _m_mask = QRegion();
        return;
    }
    Q_ASSERT(!_m_bgPixmap[0].isNull());
    QPixmap pixmap = _m_bgPixmap[0];
    _m_mask = QRegion(QBitmap::fromPixmap(pixmap.mask().scaled(newSize)));
}

void QSanButton::setRect(QRect rect)
{
    setSize(rect.size());
    setPos(rect.topLeft());
}

void QSanButton::setStyle(ButtonStyle style)
{
    _m_style = style;
}

void QSanButton::setEnabled(bool enabled)
{
    bool changed = (enabled != isEnabled());
    if (!changed) return;
    if (enabled) {
        setState(S_STATE_UP);
        _m_mouseEntered = false;
    }
    QGraphicsObject::setEnabled(enabled);
    if (!enabled) setState(S_STATE_DISABLED);
    update();
    emit enable_changed();
}

void QSanButton::setState(QSanButton::ButtonState state)
{
    if (this->_m_state != state) {
        this->_m_state = state;
        update();
    }
}

bool QSanButton::insideButton(QPointF pos) const
{
    return _m_mask.contains(QPoint(pos.x(), pos.y()));
}

void QSanButton::hoverEnterEvent(QGraphicsSceneHoverEvent *event)
{
    if (_m_state == S_STATE_DISABLED) return;
    QPointF point = event->pos();
    if (_m_mouseEntered || !insideButton(point)) return; // fake event;

    Q_ASSERT(_m_state != S_STATE_HOVER);
    _m_mouseEntered = true;
    if (_m_state == S_STATE_UP)
        setState(S_STATE_HOVER);
}

void QSanButton::hoverLeaveEvent(QGraphicsSceneHoverEvent *)
{
    if (_m_state == S_STATE_DISABLED) return;
    if (!_m_mouseEntered) return;

    Q_ASSERT(_m_state != S_STATE_DISABLED);
    if (_m_state == S_STATE_HOVER)
        setState(S_STATE_UP);
    _m_mouseEntered = false;
}

void QSanButton::hoverMoveEvent(QGraphicsSceneHoverEvent *event)
{
    QPointF point = event->pos();
    if (insideButton(point)) {
        if (!_m_mouseEntered) hoverEnterEvent(event);
    } else {
        if (_m_mouseEntered) hoverLeaveEvent(event);
    }
}

void QSanButton::mousePressEvent(QGraphicsSceneMouseEvent *event)
{
    QPointF point = event->pos();
    if (!insideButton(point)) return;

    Q_ASSERT(_m_state != S_STATE_DISABLED);
    if (_m_style == S_STYLE_TOGGLE) return;
    setState(S_STATE_DOWN);
}

void QSanButton::_onMouseClick(bool inside)
{
    if (_m_style == S_STYLE_PUSH)
        setState(S_STATE_UP);
    else if (_m_style == S_STYLE_TOGGLE) {
        if (_m_state == S_STATE_HOVER)
            _m_state = S_STATE_UP; // temporarily set, do not use setState!

        if (_m_state == S_STATE_DOWN && inside)
            setState(S_STATE_UP);
        else if (_m_state == S_STATE_UP && inside)
            setState(S_STATE_DOWN);
    }
    update();

    if (inside) emit clicked();
}

void QSanButton::mouseReleaseEvent(QGraphicsSceneMouseEvent *event)
{
    Q_ASSERT(_m_state != S_STATE_DISABLED);
    QPointF point = event->pos();
    bool inside = insideButton(point);
    _onMouseClick(inside);
}

bool QSanButton::isDown()
{
    return (_m_state == S_STATE_DOWN);
}

void QSanButton::redraw()
{
    for (int i = 0; i < (int)S_NUM_BUTTON_STATES; ++i)
        _m_bgPixmap[i] = G_ROOM_SKIN.getButtonPixmap(_m_groupName, _m_buttonName, (QSanButton::ButtonState)i);

    // 与构造函数一致:取逻辑尺寸(物理 ÷ dpr),@2x 素材才不会把按钮撑成 2 倍。
    setSize(_m_bgPixmap[0].size() / _m_bgPixmap[0].devicePixelRatio());
}

QSanSkillButton::QSanSkillButton(QGraphicsItem *parent)
    : QSanButton(parent)
{
    _m_groupName = QSanRoomSkin::S_SKIN_KEY_BUTTON_SKILL;
    _m_emitActivateSignal = false;
    _m_emitDeactivateSignal = false;
    _m_canEnable = true;
    _m_canDisable = true;
    _m_skill = nullptr;
    _m_viewAsSkill = nullptr;
    connect(this, SIGNAL(clicked()), this, SLOT(onMouseClick()));
    _m_skill = nullptr;
}

void QSanSkillButton::_setSkillType(SkillType type)
{
    _m_skillType = type;
}

void QSanSkillButton::onMouseClick()
{
    if (_m_skill == nullptr) return;
    if ((_m_style == S_STYLE_TOGGLE && isDown() && _m_emitActivateSignal) || _m_style == S_STYLE_PUSH) {
        emit skill_activated();
        emit skill_activated(_m_skill);
    } else if (!isDown() && _m_emitDeactivateSignal) {
        emit skill_deactivated();
        emit skill_deactivated(_m_skill);
    }
}

void QSanSkillButton::setSkill(const Skill *skill)
{
	Q_ASSERT(skill != nullptr);
    if(!skill) return;
    _m_skill = skill;
    // This is a nasty trick because the server side decides to choose a nasty design
    // such that sometimes the actual viewas skill is nested inside a trigger skill.
    // Since the trigger skill is not relevant, we flatten it before we create the button.
    _m_viewAsSkill = ViewAsSkill::parseViewAsSkill(skill);

    Skill::Frequency freq = skill->getFrequency(Self);
    if (freq == Skill::Frequent
	|| (freq == Skill::NotFrequent && skill->inherits("TriggerSkill")
		&& _m_viewAsSkill == nullptr && !Self->hasEquipSkill(skill->objectName()))) {
        setStyle(QSanButton::S_STYLE_TOGGLE);
        setState(freq == Skill::Frequent ? QSanButton::S_STATE_DOWN : QSanButton::S_STATE_UP);
        if (skill->isChangeSkill()) {
            //setState(QSanButton::S_STATE_HOVER);
            _setSkillType(QSanInvokeSkillButton::S_SKILL_CHANGE);
        } else if (skill->isLimitedSkill()) {
            _setSkillType(QSanInvokeSkillButton::S_SKILL_ONEOFF_SPELL);
        } else {
            _setSkillType(QSanInvokeSkillButton::S_SKILL_FREQUENT);
        }
        _m_emitDeactivateSignal = false;
        _m_emitActivateSignal = false;
        _m_canDisable = false;
        _m_canEnable = true;
    } else if (freq == Skill::Limited || freq == Skill::NotFrequent) {
        if (skill->isChangeSkill()) {
            //setState(QSanButton::S_STATE_HOVER);
            _setSkillType(QSanInvokeSkillButton::S_SKILL_CHANGE);
        } else {
            setState(QSanButton::S_STATE_DISABLED);
            if (skill->isAttachedLordSkill())
                _setSkillType(QSanInvokeSkillButton::S_SKILL_ATTACHEDLORD);
            //else if (freq == Skill::Limited)
            else if (skill->isLimitedSkill())
                _setSkillType(QSanInvokeSkillButton::S_SKILL_ONEOFF_SPELL);
            else
                _setSkillType(QSanInvokeSkillButton::S_SKILL_PROACTIVE);
        }
        setStyle(QSanButton::S_STYLE_TOGGLE);
        _m_emitDeactivateSignal = true;
        _m_emitActivateSignal = true;
        _m_canDisable = true;
        _m_canEnable = true;
    } else if (freq == Skill::Wake) {
        if (skill->isChangeSkill()) {
            //setState(QSanButton::S_STATE_HOVER);
            _setSkillType(QSanInvokeSkillButton::S_SKILL_CHANGE);
        } else {
            setState(QSanButton::S_STATE_DISABLED);
            _setSkillType(QSanInvokeSkillButton::S_SKILL_AWAKEN);
        }
        setStyle(QSanButton::S_STYLE_PUSH);
        _m_emitDeactivateSignal = false;
        _m_emitActivateSignal = false;
        _m_canEnable = true;
        _m_canDisable = true;
    /*} else if (freq == Skill::Change) {
         setStyle(QSanButton::S_STYLE_TOGGLE);
         setState(QSanButton::S_STATE_HOVER);
         _setSkillType(QSanInvokeSkillButton::S_SKILL_CHANGE);
         _m_emitDeactivateSignal = true;
         _m_emitActivateSignal = true;
         _m_canDisable = true;
         _m_canEnable = true;*/
    } else if (freq == Skill::Compulsory || freq == Skill::NotCompulsory) { // we have to set it in such way for WeiDi
        if (skill->isChangeSkill()) {
            //setState(QSanButton::S_STATE_HOVER);
            _setSkillType(QSanInvokeSkillButton::S_SKILL_CHANGE);
        } else if (skill->isLimitedSkill()) {
            _setSkillType(QSanInvokeSkillButton::S_SKILL_ONEOFF_SPELL);
            setStyle(QSanButton::S_STYLE_TOGGLE);
        } else {
            setState(QSanButton::S_STATE_UP);
            _setSkillType(QSanInvokeSkillButton::S_SKILL_COMPULSORY);
        }
        setStyle(QSanButton::S_STYLE_PUSH);
        _m_emitDeactivateSignal = false;
        _m_emitActivateSignal = false;
        _m_canDisable = true;
        _m_canEnable = true;
    } else
		Q_ASSERT(false);

    setToolTip(skill->getDescription(Self));

    Q_ASSERT((int)_m_skillType <= 6 && _m_state <= 3);
    _repaint();
}

void QSanInvokeSkillButton::_repaint()
{
    // 文字超采样:按钮位图重建为 s 倍分辨率缓冲(标 devicePixelRatio=s,逻辑尺寸不变),
    // 底图放大铺入(偏软,可接受),技能名经 paintTextToQPixmap 按 s 倍渲染后合成。
    const int s = getUITextSupersample();
    for (int i = 0; i < (int)S_NUM_BUTTON_STATES; i++) {
        QPixmap bg = G_ROOM_SKIN.getSkillButtonPixmap((ButtonState)i, _m_skillType, _m_enumWidth);
        Q_ASSERT(!bg.isNull());
        // bg 可能是 @2x 素材(dpr=2):.size() 是物理像素,缓冲与占位都要用逻辑尺寸,
        // 否则技能按钮会被画成 2 倍宽、2 倍高。
        const QSize bgLogical = bg.size() / bg.devicePixelRatio();
        QPixmap big(bgLogical * s);
        big.fill(Qt::transparent);
        big.setDevicePixelRatio(s);
        QPainter painter(&big);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.drawPixmap(QRect(QPoint(0, 0), bgLogical), bg);
        const IQSanComponentSkin::QSanShadowTextFont &font = G_DASHBOARD_LAYOUT.getSkillTextFont((ButtonState)i, _m_skillType, _m_enumWidth);
        QString skillName = Sanguosha->translate(_m_skill->objectName());
        if (_m_enumWidth != S_WIDTH_WIDE) skillName = skillName.left(4);
        QRect textArea = (ButtonState)i == S_STATE_DOWN ? G_DASHBOARD_LAYOUT.m_skillTextAreaDown[_m_enumWidth] :
            G_DASHBOARD_LAYOUT.m_skillTextArea[_m_enumWidth];
        // 字数超过 textArea 容纳上限时把字宽压一下,避免「制霸拼点」这种 4 字附属
        // 主公技在 MED 宽按钮(textArea 44px)里把末字「点」剪掉。其他 ≤3 字的
        // 按钮自然宽度未超 textArea,不会走这条分支,视觉不变。
        IQSanComponentSkin::QSanShadowTextFont fitFont = font;
        const int nChars = skillName.length();
        if (nChars > 0) {
            const int natural = (fitFont.m_fontSize.width() + fitFont.m_spacing) * nChars - fitFont.m_spacing;
            if (natural > textArea.width())
                fitFont.m_fontSize.setWidth(qMax(1, (textArea.width() - fitFont.m_spacing * (nChars - 1)) / nChars));
        }
        painter.drawPixmap(textArea.topLeft(), fitFont.paintTextToQPixmap(textArea.size(), Qt::AlignCenter, skillName));
        _m_bgPixmap[i] = big;
    }
    setSize(_m_bgPixmap[0].size() / s);
}

void QSanInvokeSkillButton::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *)
{
    FpsCounters::paintQSanInvokeSkillButton.fetch_add(1, std::memory_order_relaxed);
    FpsCounters::paintTotalInstrumented.fetch_add(1, std::memory_order_relaxed);
    FpsPaintTimer _fpst(FpsCounters::nsQSanInvokeSkillButton);
    // 父类 QSanButton::paint 这里开了 SmoothPixmapTransform,本类重写漏了 ——
    // 视口非整数倍缩放(fitInView)时,位图按默认最近邻采样,缩放后边缘锯齿/发沙。
    painter->setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter->drawPixmap(0, 0, _m_bgPixmap[(int)_m_state]);
    if (_m_skillType == S_SKILL_ATTACHEDLORD) {
        int nline = _m_skill->objectName().indexOf("-");
        if (nline == -1)
            nline = _m_skill->objectName().indexOf("_");
        QString engskillname = _m_skill->objectName().left(nline);
        QString generalName = "";

        foreach (const Player* p, Self->getSiblings()) {
            const General* general = p->getGeneral();
            if (general->hasSkill(engskillname)) {
                generalName = general->objectName();
                break;
            } else {
                if (general->hasSkill("weidi") && Self->isLord() && Self->hasSkill(engskillname)) {
                    generalName = general->objectName();
                    break;
                }
                if (general->hasSkill("weiwudi_guixin") && p->hasSkill(engskillname)) {
                    generalName = general->objectName();
                    break;
                }

            }
            if (p->getGeneral2()) {
                const General* general2 = p->getGeneral2();
                if (general2->hasSkill(engskillname)) {
                    generalName = general2->objectName();
                    break;
                } else {
                    if (general2->hasSkill("weidi") && Self->isLord() && Self->hasSkill(engskillname)) {
                        generalName = general2->objectName();
                        break;
                    }
                    if (general2->hasSkill("weiwudi_guixin") && p->hasSkill(engskillname)) {
                        generalName = general2->objectName();
                        break;
                    }
                }
            }
        }
        if (generalName == "")
            return;
        QString path = G_ROOM_SKIN.getButtonPixmapPath(G_ROOM_SKIN.S_SKIN_KEY_BUTTON_SKILL, getSkillTypeString(_m_skillType), _m_state);
        int n = path.lastIndexOf("/");
        path = path.left(n + 1) + generalName + ".png";
        QPixmap pixmap = G_ROOM_SKIN.getPixmapFromFileName(path);
        if (pixmap.isNull())
            return;
        // 主公立绘叠在按钮上方:必须按「逻辑尺寸」算高度差和绘制尺寸。
        // - pixmap 若来自 @2x 素材,size() 是物理像素、dpr=2,逻辑尺寸 = size()/dpr。
        // - _m_bgPixmap 在 _repaint 里以 supersample 倍率重建(dpr=s),同理。
        // 旧实现直接用 pixmap.width()/height() 当逻辑像素 → 立绘按物理像素铺,@2x 下
        // 整体被放成 2× 大小,把上方进度条/名字带都顶了。
        const QSize portrait = pixmap.size() / pixmap.devicePixelRatio();
        const QSize bgLogical = _m_bgPixmap[(int)_m_state].size()
            / _m_bgPixmap[(int)_m_state].devicePixelRatio();
        const int h = portrait.height() - bgLogical.height();
        painter->drawPixmap(0, -h, portrait.width(), portrait.height(), pixmap);
    }
}

QSanSkillButton *QSanInvokeSkillDock::addSkillButtonByName(const QString &skillName)
{
    //Q_ASSERT(getSkillButtonByName(skillName) == nullptr);
    QSanInvokeSkillButton *button = new QSanInvokeSkillButton(this);
    button->setObjectName(skillName);
    button->setSkill(Sanguosha->getSkill(skillName));
    connect(button, SIGNAL(skill_activated(const Skill *)), this, SIGNAL(skill_activated(const Skill *)));
    connect(button, SIGNAL(skill_deactivated(const Skill *)), this, SIGNAL(skill_deactivated(const Skill *)));
    _m_buttons.append(button);
    update();
    return button;
}

int QSanInvokeSkillDock::width() const
{
    return _m_width;
}

int QSanInvokeSkillDock::height() const
{
    return _m_buttons.length() / 3 * G_DASHBOARD_LAYOUT.m_skillButtonsSize[0].height();
}

void QSanInvokeSkillDock::setWidth(int width)
{
    _m_width = width;
}

void QSanInvokeSkillDock::update()
{
    if (!_m_buttons.isEmpty()) {
        QList<QSanInvokeSkillButton *> regular_buttons, lordskill_buttons/*, all_buttons*/;
        foreach (QSanInvokeSkillButton *btn, _m_buttons) {
            if (btn->getSkill()->shouldBeVisible(Self)) {
                btn->setVisible(true);
            } else {
                btn->setVisible(false);
                continue;
            }
            if (btn->getSkill()->isAttachedLordSkill())
                lordskill_buttons << btn;
            else
                regular_buttons << btn;
        }
        //all_buttons = regular_buttons + lordskill_buttons;

        int numButtons = regular_buttons.length();
        int lordskillNum = lordskill_buttons.length();
        //Q_ASSERT(lordskillNum <= 6); // HuangTian, ZhiBa and XianSi
        int rows = (numButtons == 0) ? 0 : (numButtons - 1) / 2 + 1;
        int rowH = G_DASHBOARD_LAYOUT.m_skillButtonsSize[0].height();
        int *btnNum = new int[rows + lordskillNum + 2 + 1]; // we allocate one more row in case we need it.
        int remainingBtns = numButtons;
        for (int i = 0; i < rows; i++) {
            btnNum[i] = qMin(2, remainingBtns);
            remainingBtns -= 2;
        }/*
		if (lordskillNum > 3) {
			int half = lordskillNum / 2;
			btnNum[rows] = half;
			btnNum[rows + 1] = lordskillNum - half;
		} else if (lordskillNum > 0) {
			btnNum[rows] = lordskillNum;
		}*/
        if (lordskillNum > 0) {
            for (int k = 0; k < lordskillNum; k++) {
                btnNum[rows + k] = 2;
            }
        }/*
        if (rows >= 2) {// If the buttons in rows are 3, 1, then balance them to 2, 2
            if (btnNum[rows - 1] == 1 && btnNum[rows - 2] == 3) {
				btnNum[rows - 1] = 2;
				btnNum[rows - 2] = 2;
            }
		} else if (rows == 1 && btnNum[0] == 3 && lordskillNum == 0) {
            btnNum[0] = 2;
            btnNum[1] = 1;
            rows = 2;
		}*/

        int m = 0;/*
		int x_ls = 0;
		if (lordskillNum > 0) x_ls++;
		if (lordskillNum > 3) x_ls++;
		for (int i = 0; i < rows + x_ls; i++) {
			int rowTop = (RoomSceneInstance->m_skillButtonSank) ? (-rowH - 2 * (rows + x_ls - i - 1)) :
				((-rows - x_ls + i) * rowH);
			int btnWidth = _m_width / btnNum[i];
			for (int j = 0; j < btnNum[i]; j++) {
				QSanInvokeSkillButton *button = all_buttons[m++];
				button->setButtonWidth((QSanInvokeSkillButton::SkillButtonWidth)(btnNum[i] - 1));
				button->setPos(btnWidth * j, rowTop);
			}
		}*/
        for (int i = 0; i < rows; i++) {
            int btnWidth = _m_width / btnNum[i];
            int rowTop = (RoomSceneInstance->m_skillButtonSank) ? (-rowH - 2 * (rows - i - 1)) : ((-rows + i) * rowH);
            for (int j = 0; j < btnNum[i]; j++) {
                QSanInvokeSkillButton *button = regular_buttons[m++];
                button->setButtonWidth((QSanInvokeSkillButton::SkillButtonWidth)(btnNum[i] - 1));
                button->setPos(btnWidth * j, rowTop);
            }
        }
        int m1 = 0;
        int btnWidth1 = _m_width / 2;
        int rowTop1 = G_DASHBOARD_LAYOUT.m_confirmButtonArea.top() - 2.6*G_DASHBOARD_LAYOUT.m_confirmButtonArea.height();
        int rowLeft1 = G_DASHBOARD_LAYOUT.m_confirmButtonArea.left() - 2.4*G_DASHBOARD_LAYOUT.m_confirmButtonArea.width();
        for (int i = 0; i < lordskillNum; i++) {
            QSanInvokeSkillButton *button = lordskill_buttons[m1++];
            button->setButtonWidth((QSanInvokeSkillButton::SkillButtonWidth)(1));
            button->setPos(rowLeft1 - btnWidth1 * i, rowTop1);
        }
        delete[] btnNum;
    }
    QGraphicsObject::update();
}

QSanInvokeSkillButton *QSanInvokeSkillDock::getSkillButtonByName(const QString &skillName) const
{
    foreach (QSanInvokeSkillButton *button, _m_buttons) {
        if (button->objectName() == skillName)
            return button;
    }
    return nullptr;
}

// ============================ QSanTextButton ============================

// 把文字画成「描边 + 竖向渐变填充」的金属字 —— 还原原素材里烤进 PNG 的金属浮雕效果。
// 用 QPainterPath 矢量绘制,经 QGraphicsScene 缩放后依旧清晰。
static void paintMetalText(QPainter *painter, const QRectF &rect, const QFont &font,
                           const QString &text, const QGradientStops &fillStops,
                           const QColor &outline, qreal outlineWidth)
{
    // text 含 '\n' 时按多行处理:各行字形水平居中、按行高竖直堆叠
    //(「取消托管」激活态文字即用 2×2 两行排进圆形托管按钮)。
    const QStringList lines = text.split(QLatin1Char('\n'));
    if (lines.isEmpty())
        return;
    const qreal lineH = QFontMetricsF(font).height();
    QPainterPath path;
    for (int i = 0; i < lines.size(); ++i) {
        QPainterPath lp;
        lp.addText(0, 0, font, lines.at(i));
        const QRectF lb = lp.boundingRect();
        if (lb.isEmpty())
            continue;
        lp.translate(-lb.center().x(), i * lineH);
        path.addPath(lp);
    }
    QRectF pb = path.boundingRect();
    if (pb.isEmpty())
        return;
    // 把整块字形包围盒精确居中到按钮矩形。
    path.translate(rect.center().x() - pb.center().x(),
                   rect.center().y() - pb.center().y());
    pb = path.boundingRect();

    QLinearGradient grad(pb.left(), pb.top(), pb.left(), pb.bottom());
    grad.setStops(fillStops);

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    if (outlineWidth > 0.0) {
        // 描边宽度取 2 倍:一半被填充盖住、一半露在字形外,得到干净的描边。
        painter->setBrush(Qt::NoBrush);
        painter->setPen(QPen(outline, outlineWidth * 2.0,
                             Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter->drawPath(path);
    }
    painter->setPen(Qt::NoPen);
    painter->setBrush(grad);
    painter->drawPath(path);
    painter->restore();
}

// RoundOrange 橙球矢量按钮(托管)的定位微调:直径,以及球体左上角相对布局表
// trustButtonArea 左上角的偏移。仪表盘上的圆形凹槽位置与原 platter/trust 素材
// 并不完全一致,经实机逐步校准;要再调大小/位置,改这两个常量即可。
static const int    S_ROUND_ORANGE_DIAM = 30;
static const QPoint S_ROUND_ORANGE_OFFSET(6, -3);

QSanTextButton::QSanTextButton(const QString &label, Theme theme, QGraphicsItem *parent)
    : QSanButton(parent), _m_label(label), _m_theme(theme)
{
    // _m_label / _m_theme 必须在 setSize 之前赋值 —— _computeSize() 会用到它们。
    setSize(_computeSize());
    // 让 Qt 在设备像素分辨率自动缓存矢量绘制结果:paint() 仍走原矢量逻辑,
    // 但 Qt 把第一次的输出 blit 缓存,后续 paint 直接复用;视图缩放(窗口
    // 最大化等)时 Qt 自动按新分辨率重建,不糊;状态/文字变化时调 update()
    // 自动失效。比手撸 QPixmap 缓存稳:精度跟设备一致,QPainterPath::addText
    // 那 1.7ms/次 的代价只在内容变化时付。
    setCacheMode(QGraphicsItem::DeviceCoordinateCache);
}

QFont QSanTextButton::_labelFont() const
{
    // 隶书 —— 复用游戏启动时注册的字体族。font/simli.ttf 注册后的族名是中文「隶书」,
    // 不是「SimLi」,直接写族名匹配不上;Config.TinyFont 的 family 已由 Settings::init()
    // 设成该注册族,取之最稳妥。
    QFont f = Config.TinyFont;
    int px = (_m_theme == RoundOrange) ? 13 : 18;
    // 圆形托管按钮切到「取消\n托管」2×2 排布时,字号收小才塞得进 30px 橙球。
    if (_m_theme == RoundOrange && _currentLabel().contains(QLatin1Char('\n')))
        px = 10;
    f.setPixelSize(px);
    f.setStyleStrategy(QFont::PreferAntialias);
    return f;
}

QSize QSanTextButton::_computeSize() const
{
    if (_m_theme == RoundOrange)
        // 直径取微调常量;位置由 setRect 按 trustButtonArea + 偏移定位。
        return QSize(S_ROUND_ORANGE_DIAM, S_ROUND_ORANGE_DIAM);
    // DarkPlate:宽 = 文字宽 + 左右各 11px(含 3px 边框);高固定 26px(贴原素材)。
    // 切换式按钮按原文字与激活态文字中较宽者算,避免切换后文字溢出。
    QFontMetrics fm(_labelFont());
    int w = fm.horizontalAdvance(_m_label);
    if (!_m_toggledLabel.isEmpty())
        w = qMax(w, fm.horizontalAdvance(_m_toggledLabel));
    w += 2 * 11;
    return QSize(qMax(w, 40), 26);
}

QString QSanTextButton::_currentLabel() const
{
    // 切换式按钮处于激活态(S_STATE_DOWN)时显示替代文字。
    if (!_m_toggledLabel.isEmpty() && _m_style == S_STYLE_TOGGLE && _m_state == S_STATE_DOWN)
        return _m_toggledLabel;
    return _m_label;
}

void QSanTextButton::setToggledLabel(const QString &label)
{
    _m_toggledLabel = label;
    setSize(_computeSize());   // 宽度需重新容纳较宽的那种文字
    update();
}

void QSanTextButton::setRect(QRect rect)
{
    if (_m_theme == RoundOrange) {
        // 橙球直径取微调常量,左上角 = trustButtonArea 左上角 + 微调偏移。
        // 旧实现把 trustButtonArea 的 36×35 当球径、又居中,都让球偏出仪表盘凹槽。
        setSize(QSize(S_ROUND_ORANGE_DIAM, S_ROUND_ORANGE_DIAM));
        setPos(rect.topLeft() + S_ROUND_ORANGE_OFFSET);
        return;
    }
    QSanButton::setRect(rect);
}

void QSanTextButton::setSize(QSize size)
{
    // 重写基类版本:基类从图片素材的 alpha mask 推命中区,矢量按钮没有素材。
    _m_size = size;
    if (size.width() <= 0 || size.height() <= 0) {
        _m_mask = QRegion();
        return;
    }
    if (_m_theme == RoundOrange)
        _m_mask = QRegion(0, 0, size.width(), size.height(), QRegion::Ellipse);
    else
        _m_mask = QRegion(0, 0, size.width(), size.height());
}

void QSanTextButton::redraw()
{
    // 矢量按钮无图片素材可重载(换肤回调);重画一次即可。
    update();
}

void QSanTextButton::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *)
{
    FpsCounters::paintQSanTextButton.fetch_add(1, std::memory_order_relaxed);
    FpsCounters::paintTotalInstrumented.fetch_add(1, std::memory_order_relaxed);
    FpsPaintTimer _fpst(FpsCounters::nsQSanTextButton);
    int s = (int)_m_state;   // 0=up 1=hover 2=down 3=disabled
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setRenderHint(QPainter::TextAntialiasing, true);
    QRectF r = boundingRect();
    if (r.isEmpty())
        return;

    if (_m_theme == RoundOrange) {
        // 橙色球体 —— 暗色外环 + 立体光照的橙色球面 + 金色金属隶书字。
        // 球体颜色取自 image/system/button/platter/trust/*.png 逐像素采样。
        static const QColor cen[4] = { QColor("#f0a24a"), QColor("#ffb058"),
                                       QColor("#d68f3e"), QColor("#a4937a") };
        static const QColor mid[4] = { QColor("#c5763a"), QColor("#d4843f"),
                                       QColor("#aa6030"), QColor("#80735b") };
        static const QColor rim[4] = { QColor("#341a08"), QColor("#3a1e0b"),
                                       QColor("#260f04"), QColor("#2c261f") };
        painter->setPen(Qt::NoPen);
        painter->setBrush(rim[s]);                      // 暗色外环
        painter->drawEllipse(r);
        QRectF orb = r.adjusted(1.6, 1.6, -1.6, -1.6);  // 球面,焦点偏上模拟高光
        QRadialGradient g(orb.center().x(), orb.center().y() - orb.height() * 0.16,
                          orb.width() * 0.62);
        g.setColorAt(0.0, cen[s]);
        g.setColorAt(0.6, mid[s]);
        g.setColorAt(1.0, mid[s].darker(155));
        painter->setBrush(g);
        painter->drawEllipse(orb);
        // 文字仿「反选」按钮:同一套金色金属渐变 + 深色描边。暗红字压在橙球上
        // 对比度太低看不清,金字配深描边在橙底上清晰得多;禁用态转灰。
        QGradientStops stops;
        if (s == 3) {
            stops << QGradientStop(0.0, QColor("#dedede")) << QGradientStop(1.0, QColor("#8a8378"));
        } else {
            stops << QGradientStop(0.0, QColor("#f7f5f4"))
                  << QGradientStop(0.42, QColor("#efe6d0"))
                  << QGradientStop(0.60, QColor("#d8bc83"))
                  << QGradientStop(0.76, QColor("#c3953e"))
                  << QGradientStop(1.0, QColor("#bb8a37"));
        }
        paintMetalText(painter, r, _labelFont(), _currentLabel(), stops,
                       QColor(13, 8, 4, 240), 1.2);
        return;
    }

    // DarkPlate / DarkPlateRed —— 3 层边框(暗 / 亮 / 暗)+ 棕色竖向渐变填充。
    // 颜色取自 image/system/button/handcard/*/normal.png 逐像素采样。
    static const QColor o0[4] = { QColor("#0b0807"), QColor("#0d0a08"),
                                  QColor("#070504"), QColor("#0a0807") };  // 外暗框
    static const QColor o1[4] = { QColor("#6e6256"), QColor("#7d7062"),
                                  QColor("#52483f"), QColor("#4a443c") };  // 亮边
    static const QColor o2[4] = { QColor("#161009"), QColor("#1b140c"),
                                  QColor("#100b07"), QColor("#13100b") };  // 内暗框
    static const QColor ftop[4] = { QColor("#5a3c2b"), QColor("#6a4833"),
                                    QColor("#3f2a1f"), QColor("#3a2c23") };  // 填充顶
    static const QColor fmid[4] = { QColor("#41291f"), QColor("#4e3326"),
                                    QColor("#2e1d16"), QColor("#2c211a") };  // 填充中
    static const QColor fbot[4] = { QColor("#321f18"), QColor("#3c2820"),
                                    QColor("#241710"), QColor("#241b15") };  // 填充底

    const qreal rad = 6.0;
    painter->setPen(Qt::NoPen);
    painter->setBrush(o0[s]);
    painter->drawRoundedRect(r, rad, rad);
    painter->setBrush(o1[s]);
    painter->drawRoundedRect(r.adjusted(1, 1, -1, -1), rad - 1, rad - 1);
    painter->setBrush(o2[s]);
    painter->drawRoundedRect(r.adjusted(2, 2, -2, -2), rad - 2, rad - 2);
    QRectF fillR = r.adjusted(3, 3, -3, -3);
    QLinearGradient fg(fillR.left(), fillR.top(), fillR.left(), fillR.bottom());
    fg.setColorAt(0.0, ftop[s]);
    fg.setColorAt(0.5, fmid[s]);
    fg.setColorAt(1.0, fbot[s]);
    painter->setBrush(fg);
    painter->drawRoundedRect(fillR, rad - 3, rad - 3);

    // 金属字:DarkPlate 金色、DarkPlateRed 红色、禁用态灰色。竖向渐变取自原素材采样。
    QGradientStops stops;
    if (s == 3) {
        stops << QGradientStop(0.0, QColor("#dedede")) << QGradientStop(1.0, QColor("#8a8378"));
    } else if (_m_theme == DarkPlateRed) {
        stops << QGradientStop(0.0, QColor("#ffffff"))
              << QGradientStop(0.34, QColor("#ffe2e2"))
              << QGradientStop(0.62, QColor("#ffbdbd"))
              << QGradientStop(1.0, QColor("#ff7979"));
    } else {
        stops << QGradientStop(0.0, QColor("#f7f5f4"))
              << QGradientStop(0.42, QColor("#efe6d0"))
              << QGradientStop(0.60, QColor("#d8bc83"))
              << QGradientStop(0.76, QColor("#c3953e"))
              << QGradientStop(1.0, QColor("#bb8a37"));
    }
    paintMetalText(painter, r, _labelFont(), _currentLabel(), stops,
                   QColor(13, 8, 4, 240), 1.2);
}

