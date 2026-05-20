# 文字显示改善 实现计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 把对局界面剩余 6 处文字做超采样使其高分屏下清晰,并把 UI 正文与日志字体统一切换为系统自带的微软雅黑。

**Architecture:** Part B 把 Phase 1 的「文字渲进 S 倍 DPR 高清缓冲」机制抽成共用函数 `paintTextToQPixmap`,6 处经 `paintText(QPainter*)` 的消费点改为:缓存位图类重建为 S 倍缓冲后合成,实时绘制类把文字渲成 S 倍 pixmap 再 `drawPixmap`。Part A 把 8 个皮肤布局 JSON 的 UI 正文字体名改为系统自带的微软雅黑(msyh),不打包字体文件。

**Tech Stack:** C++ / Qt 5.14 (MinGW),`QPixmap::setDevicePixelRatio`;皮肤布局 JSON;FreeType 字体。

**前置说明:** 项目无自动化测试框架,「文字是否清晰、布局是否错位」是渲染观感,只能靠增量编译通过 + 肉眼验证。每个代码任务以「增量编译 exit 0」为验证,最终任务由用户在 2560×1440 屏肉眼确认。设计依据:`docs/specs/2026-05-16-text-display-improvement-design.md`。

**构建命令:** 在 worktree 根目录 `.\build-and-deploy.ps1 -NoDeploy`(增量编译不部署)。预期末尾出现 `Built: <字节数> ...` 且无 `error:`。

> **实施修订(2026-05-16)**:Part A 实现时把字体从思源黑体改为 Windows 系统自带的微软雅黑(`msyh`),不再打包字体文件与 OFL 许可证 —— 下文 Part A 各步骤中「打包思源黑体到 `font/`」相关操作已不适用;「替换皮肤 JSON 字体名」步骤仍适用,只是目标字体名为 `msyh`。字体切换范围实现时也扩展到了右侧日志框与各对话框文字。详见设计稿同名「实施修订」一节。

---

### Task 1:共用函数 `paintTextToQPixmap`

把 Phase 1 在 `paintText(QGraphicsPixmapItem*)` 里的超采样逻辑抽成返回「S 倍 DPR 高清 pixmap」的共用函数,供 Part B 六处复用;原 `paintText(QGraphicsPixmapItem*)` 改为调它(纯重构,行为不变)。

**Files:**
- Modify: `src/ui/skin-bank.h`(`QSanSimpleTextFont`、`QSanShadowTextFont` 各加一个方法声明)
- Modify: `src/ui/skin-bank.cpp`(加两个函数定义,重写两个 `paintText(QGraphicsPixmapItem*)`)

- [ ] **Step 1: 在 `skin-bank.h` 给 `QSanSimpleTextFont` 加声明**

把(约第 29 行)这一行:
```cpp
        void paintText(QGraphicsPixmapItem *item, QRect pos, Qt::Alignment align, const QString &text) const;
```
改为:
```cpp
        void paintText(QGraphicsPixmapItem *item, QRect pos, Qt::Alignment align, const QString &text) const;
        // 把文字渲染成一张透明、内部 S 倍像素、已标 devicePixelRatio=S 的高清 pixmap。
        // 逻辑尺寸为入参 size;Part B 各处经 paintText(QPainter*) 的文字超采样统一调它。
        QPixmap paintTextToQPixmap(QSize size, Qt::Alignment align, const QString &text) const;
```

- [ ] **Step 2: 在 `skin-bank.h` 给 `QSanShadowTextFont` 加声明**

把(约第 46 行)这一行:
```cpp
        void paintText(QGraphicsPixmapItem *item, QRect pos, Qt::Alignment align, const QString &text) const;
```
改为:
```cpp
        void paintText(QGraphicsPixmapItem *item, QRect pos, Qt::Alignment align, const QString &text) const;
        QPixmap paintTextToQPixmap(QSize size, Qt::Alignment align, const QString &text) const;
```

- [ ] **Step 3: 在 `skin-bank.cpp` 重写 `QSanSimpleTextFont::paintText(QGraphicsPixmapItem*)`**

现有实现:
```cpp
void IQSanComponentSkin::QSanSimpleTextFont::paintText(QGraphicsPixmapItem *item, QRect pos,
	Qt::Alignment align, const QString &text) const
{
	// 文字超采样:渲染进 s 倍分辨率的缓冲再标记 devicePixelRatio,
	// 图块逻辑尺寸/位置不变,高分屏整体放大后文字依然清晰。
	const int s = getUITextSupersample();
	QSanSimpleTextFont big(*this);
	big.m_fontSize = QSize(m_fontSize.width() * s, m_fontSize.height() * s);
	big.m_spacing = m_spacing * s;

	QPixmap pixmap(pos.size() * s);
	pixmap.fill(Qt::transparent);
	QPainter painter(&pixmap);
	big.paintText(&painter, QRect(0, 0, pos.width() * s, pos.height() * s), align, text);
	pixmap.setDevicePixelRatio(s);
	item->setPixmap(pixmap);
	item->setPos(pos.x(), pos.y());
}
```
替换为:
```cpp
QPixmap IQSanComponentSkin::QSanSimpleTextFont::paintTextToQPixmap(QSize size,
	Qt::Alignment align, const QString &text) const
{
	// 文字超采样:渲染进 s 倍分辨率的缓冲再标记 devicePixelRatio,
	// 图块逻辑尺寸不变,高分屏整体放大后文字依然清晰。
	const int s = getUITextSupersample();
	QSanSimpleTextFont big(*this);
	big.m_fontSize = QSize(m_fontSize.width() * s, m_fontSize.height() * s);
	big.m_spacing = m_spacing * s;

	QPixmap pixmap(size * s);
	pixmap.fill(Qt::transparent);
	QPainter painter(&pixmap);
	big.paintText(&painter, QRect(0, 0, size.width() * s, size.height() * s), align, text);
	pixmap.setDevicePixelRatio(s);
	return pixmap;
}

void IQSanComponentSkin::QSanSimpleTextFont::paintText(QGraphicsPixmapItem *item, QRect pos,
	Qt::Alignment align, const QString &text) const
{
	item->setPixmap(paintTextToQPixmap(pos.size(), align, text));
	item->setPos(pos.x(), pos.y());
}
```

- [ ] **Step 4: 在 `skin-bank.cpp` 重写 `QSanShadowTextFont::paintText(QGraphicsPixmapItem*)`**

现有实现:
```cpp
void IQSanComponentSkin::QSanShadowTextFont::paintText(QGraphicsPixmapItem *pixmapItem,
	QRect pos,
	Qt::Alignment align,
	const QString &text) const
{
	// 文字超采样:见 QSanSimpleTextFont::paintText 的说明。阴影半径同样 ×s,
	// 使阴影按比例放大。
	const int s = getUITextSupersample();
	QSanShadowTextFont big(*this);
	big.m_fontSize = QSize(m_fontSize.width() * s, m_fontSize.height() * s);
	big.m_spacing = m_spacing * s;
	big.m_shadowRadius = m_shadowRadius * s;

	const int w = pos.width() * s;
	const int h = pos.height() * s;
	QImage image(w, h, QImage::Format_ARGB32);
	image.fill(Qt::transparent);
	QPainter imagePainter(&image);
	// @todo: currently, we have not considered _m_shadowOffset yet
	big.QSanSimpleTextFont::paintText(&imagePainter, QRect(big.m_shadowRadius, big.m_shadowRadius,
		w - big.m_shadowRadius * 2, h - big.m_shadowRadius * 2),
		align, text);
	QImage shadow = QSanUiUtils::produceShadow(image, m_shadowColor, big.m_shadowRadius, m_shadowDecadeFactor);
	// now, overlay foreground on shadow
	QPixmap pixmap = QPixmap::fromImage(shadow);
	QPainter shadowPainter(&pixmap);
	shadowPainter.drawImage(0, 0, image);
	pixmap.setDevicePixelRatio(s);
	pixmapItem->setPixmap(pixmap);
	pixmapItem->setPos(pos.x(), pos.y());
}
```
替换为:
```cpp
QPixmap IQSanComponentSkin::QSanShadowTextFont::paintTextToQPixmap(QSize size,
	Qt::Alignment align, const QString &text) const
{
	// 文字超采样:见 QSanSimpleTextFont::paintTextToQPixmap。阴影半径同样 ×s。
	const int s = getUITextSupersample();
	QSanShadowTextFont big(*this);
	big.m_fontSize = QSize(m_fontSize.width() * s, m_fontSize.height() * s);
	big.m_spacing = m_spacing * s;
	big.m_shadowRadius = m_shadowRadius * s;

	const int w = size.width() * s;
	const int h = size.height() * s;
	QImage image(w, h, QImage::Format_ARGB32);
	image.fill(Qt::transparent);
	QPainter imagePainter(&image);
	// @todo: currently, we have not considered _m_shadowOffset yet
	big.QSanSimpleTextFont::paintText(&imagePainter, QRect(big.m_shadowRadius, big.m_shadowRadius,
		w - big.m_shadowRadius * 2, h - big.m_shadowRadius * 2),
		align, text);
	QImage shadow = QSanUiUtils::produceShadow(image, m_shadowColor, big.m_shadowRadius, m_shadowDecadeFactor);
	// now, overlay foreground on shadow
	QPixmap pixmap = QPixmap::fromImage(shadow);
	QPainter shadowPainter(&pixmap);
	shadowPainter.drawImage(0, 0, image);
	pixmap.setDevicePixelRatio(s);
	return pixmap;
}

void IQSanComponentSkin::QSanShadowTextFont::paintText(QGraphicsPixmapItem *pixmapItem,
	QRect pos,
	Qt::Alignment align,
	const QString &text) const
{
	pixmapItem->setPixmap(paintTextToQPixmap(pos.size(), align, text));
	pixmapItem->setPos(pos.x(), pos.y());
}
```

- [ ] **Step 5: 增量编译验证**

Run: `.\build-and-deploy.ps1 -NoDeploy`
Expected: 末尾出现 `Built: <字节数> ...`,无 `error:`,exit 0。

- [ ] **Step 6: 提交**

```bash
git add src/ui/skin-bank.h src/ui/skin-bank.cpp
git commit -m "refactor: 抽出文字超采样共用函数 paintTextToQPixmap"
```

---

### Task 2:技能按钮文字超采样

dashboard 右下角技能按钮的技能名经 `paintText(QPainter*)` 烤进按钮背景位图 `_m_bgPixmap[i]`。把该缓存位图重建为 S 倍 DPR 缓冲。

**Files:**
- Modify: `src/ui/qsanbutton.cpp`(`QSanInvokeSkillButton::_repaint`,约 324-340 行)

- [ ] **Step 1: 重写 `QSanInvokeSkillButton::_repaint`**

现有实现:
```cpp
void QSanInvokeSkillButton::_repaint()
{
    for (int i = 0; i < (int)S_NUM_BUTTON_STATES; i++) {
        _m_bgPixmap[i] = G_ROOM_SKIN.getSkillButtonPixmap((ButtonState)i, _m_skillType, _m_enumWidth);
        Q_ASSERT(!_m_bgPixmap[i].isNull());
        const IQSanComponentSkin::QSanShadowTextFont &font = G_DASHBOARD_LAYOUT.getSkillTextFont((ButtonState)i, _m_skillType, _m_enumWidth);
        QPainter painter(&_m_bgPixmap[i]);
        QString skillName = Sanguosha->translate(_m_skill->objectName());
        if (_m_enumWidth != S_WIDTH_WIDE) skillName = skillName.left(4);
        font.paintText(&painter,
            (ButtonState)i == S_STATE_DOWN ? G_DASHBOARD_LAYOUT.m_skillTextAreaDown[_m_enumWidth] :
            G_DASHBOARD_LAYOUT.m_skillTextArea[_m_enumWidth],
            Qt::AlignCenter, skillName);

    }
    setSize(_m_bgPixmap[0].size());
}
```
替换为:
```cpp
void QSanInvokeSkillButton::_repaint()
{
    // 文字超采样:按钮位图重建为 s 倍分辨率缓冲(标 devicePixelRatio=s,逻辑尺寸不变),
    // 底图放大铺入(偏软,可接受),技能名经 paintTextToQPixmap 按 s 倍渲染后合成。
    const int s = getUITextSupersample();
    for (int i = 0; i < (int)S_NUM_BUTTON_STATES; i++) {
        QPixmap bg = G_ROOM_SKIN.getSkillButtonPixmap((ButtonState)i, _m_skillType, _m_enumWidth);
        Q_ASSERT(!bg.isNull());
        QPixmap big(bg.size() * s);
        big.fill(Qt::transparent);
        big.setDevicePixelRatio(s);
        QPainter painter(&big);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.drawPixmap(QRect(QPoint(0, 0), bg.size()), bg);
        const IQSanComponentSkin::QSanShadowTextFont &font = G_DASHBOARD_LAYOUT.getSkillTextFont((ButtonState)i, _m_skillType, _m_enumWidth);
        QString skillName = Sanguosha->translate(_m_skill->objectName());
        if (_m_enumWidth != S_WIDTH_WIDE) skillName = skillName.left(4);
        QRect textArea = (ButtonState)i == S_STATE_DOWN ? G_DASHBOARD_LAYOUT.m_skillTextAreaDown[_m_enumWidth] :
            G_DASHBOARD_LAYOUT.m_skillTextArea[_m_enumWidth];
        painter.drawPixmap(textArea.topLeft(), font.paintTextToQPixmap(textArea.size(), Qt::AlignCenter, skillName));
        _m_bgPixmap[i] = big;
    }
    setSize(_m_bgPixmap[0].size() / s);
}
```

说明:`big` 先标 `devicePixelRatio=s`,之后 `QPainter` 在其上以**逻辑坐标**作画,Qt 自动映射到 s 倍设备像素 —— 底图 `drawPixmap(逻辑矩形, bg)` 被放大,文字 pixmap(本身 DPR=s)`drawPixmap(逻辑点, ...)` 与缓冲同 DPR、设备像素 1:1 拷入,保持清晰。`_m_bgPixmap[0].size()` 是设备尺寸(s 倍),除以 s 得逻辑尺寸(= 原 `bg.size()`),`setSize` 用它保证按钮占位不变。

- [ ] **Step 2: 增量编译验证**

Run: `.\build-and-deploy.ps1 -NoDeploy`
Expected: `Built: ...`,无 `error:`。

- [ ] **Step 3: 提交**

```bash
git add src/ui/qsanbutton.cpp
git commit -m "fix: 高分屏下技能按钮文字不再模糊"
```

---

### Task 3:卡牌描述文字超采样

卡牌"打出/使用"描述与应变注记经 `paintText(QPainter*)` 渲进 `_m_footnoteImage` / `_m_yingbiannoteImage`。改为用 `paintTextToQPixmap` 产出 S 倍图像。

**Files:**
- Modify: `src/ui/carditem.cpp`(`CardItem::setFootnote`、`CardItem::setYingbiannote`,约 330-352 行)

- [ ] **Step 1: 重写 `CardItem::setFootnote`**

现有实现:
```cpp
void CardItem::setFootnote(const QString &desc)
{
    const IQSanComponentSkin::QSanShadowTextFont &font = G_COMMON_LAYOUT.m_cardFootnoteFont;
    QRect rect = G_COMMON_LAYOUT.m_cardFootnoteArea;
    rect.moveTopLeft(QPoint(0, 0));
    _m_footnoteImage = QImage(rect.size(), QImage::Format_ARGB32);
    _m_footnoteImage.fill(Qt::transparent);
    QPainter painter(&_m_footnoteImage);
    font.paintText(&painter, QRect(QPoint(0, 0), rect.size()),
        (Qt::AlignmentFlag)((int)Qt::AlignHCenter | Qt::AlignBottom | Qt::TextWrapAnywhere), desc);
}
```
替换为:
```cpp
void CardItem::setFootnote(const QString &desc)
{
    // 文字超采样:_m_footnoteImage 改由 paintTextToQPixmap 产出 s 倍像素的图像;
    // paint() 用 drawImage(目标矩形, image) 绘制,目标矩形显式给定,s 倍像素在终端
    // 设备分辨率采样后保持清晰。
    const IQSanComponentSkin::QSanShadowTextFont &font = G_COMMON_LAYOUT.m_cardFootnoteFont;
    QRect rect = G_COMMON_LAYOUT.m_cardFootnoteArea;
    rect.moveTopLeft(QPoint(0, 0));
    _m_footnoteImage = font.paintTextToQPixmap(rect.size(),
        (Qt::AlignmentFlag)((int)Qt::AlignHCenter | Qt::AlignBottom | Qt::TextWrapAnywhere), desc).toImage();
}
```

- [ ] **Step 2: 重写 `CardItem::setYingbiannote`**

现有实现:
```cpp
void CardItem::setYingbiannote(const QString &desc)
{
    const IQSanComponentSkin::QSanShadowTextFont &font = G_COMMON_LAYOUT.m_cardFootnoteFont;
    QRect rect = G_COMMON_LAYOUT.m_cardYingbianArea;
    rect.moveTopLeft(QPoint(0, 0));
    _m_yingbiannoteImage = QImage(rect.size(), QImage::Format_ARGB32);
    _m_yingbiannoteImage.fill(Qt::transparent);
    QPainter painter(&_m_yingbiannoteImage);
    font.paintText(&painter, QRect(QPoint(0, 0), rect.size()),
        (Qt::AlignmentFlag)((int)Qt::AlignHCenter | Qt::AlignBottom | Qt::TextWrapAnywhere), desc);
}
```
替换为:
```cpp
void CardItem::setYingbiannote(const QString &desc)
{
    // 文字超采样:同 setFootnote。
    const IQSanComponentSkin::QSanShadowTextFont &font = G_COMMON_LAYOUT.m_cardFootnoteFont;
    QRect rect = G_COMMON_LAYOUT.m_cardYingbianArea;
    rect.moveTopLeft(QPoint(0, 0));
    _m_yingbiannoteImage = font.paintTextToQPixmap(rect.size(),
        (Qt::AlignmentFlag)((int)Qt::AlignHCenter | Qt::AlignBottom | Qt::TextWrapAnywhere), desc).toImage();
}
```

- [ ] **Step 3: 增量编译验证**

Run: `.\build-and-deploy.ps1 -NoDeploy`
Expected: `Built: ...`,无 `error:`。

- [ ] **Step 4: 提交**

```bash
git add src/ui/carditem.cpp
git commit -m "fix: 高分屏下卡牌打出/使用描述文字不再模糊"
```

---

### Task 4:装备点数文字超采样

装备栏图标 `_getEquipPixmap` 在 `equipIcon` 上画图标/花色/点数,点数经 `paintText(QPainter*)`。把 `equipIcon` 重建为 S 倍 DPR 缓冲;并修正一处按设备尺寸 `setFixedSize` 的调用方。

**Files:**
- Modify: `src/ui/generic-cardcontainer-ui.cpp`(`_getEquipPixmap` 约 732-774 行;`setFixedSize` 约 809 行)

- [ ] **Step 1: 重写 `PlayerCardContainer::_getEquipPixmap`**

现有实现:
```cpp
QPixmap PlayerCardContainer::_getEquipPixmap(const Card *equip, const QString &arg)
{
    QPixmap equipIcon(_m_layout->m_equipAreas[0].size());
    equipIcon.fill(Qt::transparent);
    QPainter painter(&equipIcon);
	if(equip){
		const Card *realCard = Sanguosha->getEngineCard(equip->getEffectiveId());
		if (realCard->objectName().contains("_zhizhe_")) realCard = equip;
		// icon / background
		QRect imageArea = _m_layout->m_equipImageArea;
		QRect suitArea = _m_layout->m_equipSuitArea;
		QRect pointArea = _m_layout->m_equipPointArea;
		if (equip->isKindOf("Horse")){
			imageArea = _m_layout->m_horseImageArea;
			suitArea = _m_layout->m_horseSuitArea;
			pointArea = _m_layout->m_horsePointArea;
		}
		painter.drawPixmap(imageArea, _getPixmap(QSanRoomSkin::S_SKIN_KEY_EQUIP_ICON, equip->objectName()));
		// equip suit
		painter.drawPixmap(suitArea, G_ROOM_SKIN.getCardSuitPixmap(equip->getSuit()));
		// equip point
		if (realCard->isRed())
			_m_layout->m_equipPointFontRed.paintText(&painter, pointArea, Qt::AlignLeft | Qt::AlignCenter, equip->getNumberString());
		else
			_m_layout->m_equipPointFontBlack.paintText(&painter, pointArea, Qt::AlignLeft | Qt::AlignCenter, equip->getNumberString());
	}else if(!arg.isEmpty()){
		// icon / background
		QRect imageArea = _m_layout->m_equipImageArea;
		QRect suitArea = _m_layout->m_equipSuitArea;
		QRect pointArea = _m_layout->m_equipPointArea;
		if (arg.contains("2")||arg.contains("3")){
			imageArea = _m_layout->m_horseImageArea;
			suitArea = _m_layout->m_horseSuitArea;
			pointArea = _m_layout->m_horsePointArea;
		}
		painter.drawPixmap(imageArea, _getPixmap(QSanRoomSkin::S_SKIN_KEY_EQUIP_ICON, arg));
		// equip suit
		painter.drawPixmap(suitArea, G_ROOM_SKIN.getCardSuitPixmap(Card::NoSuit));
		// equip point
		_m_layout->m_equipPointFontBlack.paintText(&painter, pointArea, Qt::AlignLeft | Qt::AlignVCenter, "");
	}
    return equipIcon;
}
```
替换为:
```cpp
QPixmap PlayerCardContainer::_getEquipPixmap(const Card *equip, const QString &arg)
{
    // 文字超采样:equipIcon 重建为 s 倍 DPR 缓冲,图标/花色放大铺入,点数经
    // paintTextToQPixmap 按 s 倍渲染。逻辑尺寸 = m_equipAreas[0].size() 不变。
    const int s = getUITextSupersample();
    QPixmap equipIcon(_m_layout->m_equipAreas[0].size() * s);
    equipIcon.fill(Qt::transparent);
    equipIcon.setDevicePixelRatio(s);
    QPainter painter(&equipIcon);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
	if(equip){
		const Card *realCard = Sanguosha->getEngineCard(equip->getEffectiveId());
		if (realCard->objectName().contains("_zhizhe_")) realCard = equip;
		// icon / background
		QRect imageArea = _m_layout->m_equipImageArea;
		QRect suitArea = _m_layout->m_equipSuitArea;
		QRect pointArea = _m_layout->m_equipPointArea;
		if (equip->isKindOf("Horse")){
			imageArea = _m_layout->m_horseImageArea;
			suitArea = _m_layout->m_horseSuitArea;
			pointArea = _m_layout->m_horsePointArea;
		}
		painter.drawPixmap(imageArea, _getPixmap(QSanRoomSkin::S_SKIN_KEY_EQUIP_ICON, equip->objectName()));
		// equip suit
		painter.drawPixmap(suitArea, G_ROOM_SKIN.getCardSuitPixmap(equip->getSuit()));
		// equip point
		if (realCard->isRed())
			painter.drawPixmap(pointArea.topLeft(), _m_layout->m_equipPointFontRed.paintTextToQPixmap(pointArea.size(), Qt::AlignLeft | Qt::AlignCenter, equip->getNumberString()));
		else
			painter.drawPixmap(pointArea.topLeft(), _m_layout->m_equipPointFontBlack.paintTextToQPixmap(pointArea.size(), Qt::AlignLeft | Qt::AlignCenter, equip->getNumberString()));
	}else if(!arg.isEmpty()){
		// icon / background
		QRect imageArea = _m_layout->m_equipImageArea;
		QRect suitArea = _m_layout->m_equipSuitArea;
		QRect pointArea = _m_layout->m_equipPointArea;
		if (arg.contains("2")||arg.contains("3")){
			imageArea = _m_layout->m_horseImageArea;
			suitArea = _m_layout->m_horseSuitArea;
			pointArea = _m_layout->m_horsePointArea;
		}
		painter.drawPixmap(imageArea, _getPixmap(QSanRoomSkin::S_SKIN_KEY_EQUIP_ICON, arg));
		// equip suit
		painter.drawPixmap(suitArea, G_ROOM_SKIN.getCardSuitPixmap(Card::NoSuit));
	}
    return equipIcon;
}
```
(注:原最后一处画空字符串点数 `paintText(&painter, pointArea, ..., "")` 渲染内容为空,删除该无效调用。)

- [ ] **Step 2: 修正 `setFixedSize` 用设备尺寸的问题**

约第 807-809 行现为:
```cpp
        QPixmap pixmap = _getEquipPixmap(card);
        _m_equipLabel[index]->setPixmap(pixmap);
        _m_equipLabel[index]->setFixedSize(pixmap.size());
```
`_getEquipPixmap` 现返回 DPR=s 的 pixmap,`pixmap.size()` 是设备尺寸(s 倍)。改为按逻辑尺寸:
```cpp
        QPixmap pixmap = _getEquipPixmap(card);
        _m_equipLabel[index]->setPixmap(pixmap);
        _m_equipLabel[index]->setFixedSize(pixmap.size() / getUITextSupersample());
```

- [ ] **Step 3: 增量编译验证**

Run: `.\build-and-deploy.ps1 -NoDeploy`
Expected: `Built: ...`,无 `error:`。

- [ ] **Step 4: 提交**

```bash
git add src/ui/generic-cardcontainer-ui.cpp
git commit -m "fix: 高分屏下装备栏点数文字不再模糊"
```

---

### Task 5:在线状态文字超采样 + `_paintPixmap` DPR 适配

头像在线状态文字经 `paintText(QPainter*)` 渲进局部 `image`,再经 `_paintPixmap` 上屏。`_paintPixmap` 在尺寸不等时会 `pixmap.scaled(rect.size())` —— 会把超采样像素缩掉。先让 `_paintPixmap` 识别 `devicePixelRatio`,再把在线状态文字超采样。

**Files:**
- Modify: `src/ui/generic-cardcontainer-ui.cpp`(`_paintPixmap` 四参版,约 146-157 行)
- Modify: `src/ui/photo.cpp`(`Photo::refresh`,约 69-80 行)

- [ ] **Step 1: 让 `_paintPixmap` 识别 devicePixelRatio**

现有实现:
```cpp
void PlayerCardContainer::_paintPixmap(QGraphicsPixmapItem *&item, const QRect &rect,
    const QPixmap &pixmap, QGraphicsItem *parent)
{
    if (item == nullptr) {
        item = new QGraphicsPixmapItem(parent);
        item->setTransformationMode(Qt::SmoothTransformation);
    }
    item->setPos(rect.x(), rect.y());
    if (pixmap.size() == rect.size()) item->setPixmap(pixmap);
    else item->setPixmap(pixmap.scaled(rect.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
    item->setParentItem(parent);
}
```
替换为:
```cpp
void PlayerCardContainer::_paintPixmap(QGraphicsPixmapItem *&item, const QRect &rect,
    const QPixmap &pixmap, QGraphicsItem *parent)
{
    if (item == nullptr) {
        item = new QGraphicsPixmapItem(parent);
        item->setTransformationMode(Qt::SmoothTransformation);
    }
    item->setPos(rect.x(), rect.y());
    // pixmap 可能带 devicePixelRatio(高分屏文字超采样):按逻辑尺寸与 rect 比较,
    // 一致则直接用,避免把超采样像素 scaled 掉。DPR=1 时与原行为完全一致。
    const int dpr = (int)pixmap.devicePixelRatio();
    if (pixmap.size() == rect.size() * dpr) item->setPixmap(pixmap);
    else item->setPixmap(pixmap.scaled(rect.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
    item->setParentItem(parent);
}
```

- [ ] **Step 2: 重写 `Photo::refresh` 里在线状态文字的绘制**

现有实现(`else` 分支内,约 69-80 行):
```cpp
	}else{
		QRect rect = G_PHOTO_LAYOUT.m_onlineStatusArea;
        QImage image(rect.size(), QImage::Format_ARGB32);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        painter.fillRect(QRect(0, 0, rect.width(), rect.height()), G_PHOTO_LAYOUT.m_onlineStatusBgColor);
        G_PHOTO_LAYOUT.m_onlineStatusFont.paintText(&painter, QRect(QPoint(0, 0), rect.size()), Qt::AlignCenter, Sanguosha->translate(m_player->getState()));
        QPixmap pixmap = QPixmap::fromImage(image);
        _paintPixmap(_m_onlineStatusItem, rect, pixmap, _m_groupMain);
        _layBetween(_m_onlineStatusItem, _m_mainFrame, _m_chainIcon);
        if (!_m_onlineStatusItem->isVisible()) _m_onlineStatusItem->show();
	}
```
替换为:
```cpp
	}else{
		QRect rect = G_PHOTO_LAYOUT.m_onlineStatusArea;
        // 文字超采样:在 s 倍 DPR 缓冲上画底色与文字,逻辑尺寸 = rect.size() 不变。
        const int s = getUITextSupersample();
        QPixmap pixmap(rect.size() * s);
        pixmap.fill(Qt::transparent);
        pixmap.setDevicePixelRatio(s);
        QPainter painter(&pixmap);
        painter.fillRect(QRect(0, 0, rect.width(), rect.height()), G_PHOTO_LAYOUT.m_onlineStatusBgColor);
        painter.drawPixmap(QPoint(0, 0), G_PHOTO_LAYOUT.m_onlineStatusFont.paintTextToQPixmap(rect.size(), Qt::AlignCenter, Sanguosha->translate(m_player->getState())));
        _paintPixmap(_m_onlineStatusItem, rect, pixmap, _m_groupMain);
        _layBetween(_m_onlineStatusItem, _m_mainFrame, _m_chainIcon);
        if (!_m_onlineStatusItem->isVisible()) _m_onlineStatusItem->show();
	}
```

- [ ] **Step 3: 增量编译验证**

Run: `.\build-and-deploy.ps1 -NoDeploy`
Expected: `Built: ...`,无 `error:`。

- [ ] **Step 4: 提交**

```bash
git add src/ui/generic-cardcontainer-ui.cpp src/ui/photo.cpp
git commit -m "fix: 高分屏下头像在线状态文字不再模糊"
```

---

### Task 6:血量数字与场景提示文字超采样

血量数字(`magatamas-item.cpp`)与场景提示(`roomscene.cpp`)的文字在组件 `paint()` 里经 `paintText(QPainter*)` 直接画在场景画笔上。改为把文字渲成 S 倍 DPR pixmap 再 `drawPixmap`。

**Files:**
- Modify: `src/ui/magatamas-item.cpp`(`paint`,约 205-209 行)
- Modify: `src/ui/roomscene.cpp`(`PromptInfoItem::paint`,约 5472-5473 行)

- [ ] **Step 1: 重写 `magatamas-item.cpp` 的血量数字绘制**

现有实现(约 205-209 行):
```cpp
        G_COMMON_LAYOUT.m_hpFont[imageIndex].paintText(painter, rect, Qt::AlignCenter, QString::number(m_hp));
        rect.translate(xStep, yStep);
        G_COMMON_LAYOUT.m_hpFont[imageIndex].paintText(painter, rect, Qt::AlignCenter, "/");
        rect.translate(xStep, yStep);
        G_COMMON_LAYOUT.m_hpFont[imageIndex].paintText(painter, rect, Qt::AlignCenter, QString::number(m_maxHp));
```
替换为:
```cpp
        // 文字超采样:把数字渲成 s 倍 DPR pixmap 再 drawPixmap,场景整体放大后仍清晰。
        painter->drawPixmap(rect.topLeft(), G_COMMON_LAYOUT.m_hpFont[imageIndex].paintTextToQPixmap(rect.size(), Qt::AlignCenter, QString::number(m_hp)));
        rect.translate(xStep, yStep);
        painter->drawPixmap(rect.topLeft(), G_COMMON_LAYOUT.m_hpFont[imageIndex].paintTextToQPixmap(rect.size(), Qt::AlignCenter, "/"));
        rect.translate(xStep, yStep);
        painter->drawPixmap(rect.topLeft(), G_COMMON_LAYOUT.m_hpFont[imageIndex].paintTextToQPixmap(rect.size(), Qt::AlignCenter, QString::number(m_maxHp)));
```

- [ ] **Step 2: 重写 `roomscene.cpp` `PromptInfoItem::paint` 的提示文字绘制**

现有实现(约 5472-5473 行):
```cpp
			G_COMMON_LAYOUT.m_promptInfoFont.paintText(painter,boundingRect().toRect(),
				(Qt::AlignmentFlag)((int)Qt::AlignHCenter | Qt::AlignBottom | Qt::TextWrapAnywhere),text);
```
替换为:
```cpp
			// 文字超采样:把提示文字渲成 s 倍 DPR pixmap 再 drawPixmap。
			QRect promptRect = boundingRect().toRect();
			painter->drawPixmap(promptRect.topLeft(), G_COMMON_LAYOUT.m_promptInfoFont.paintTextToQPixmap(promptRect.size(),
				(Qt::AlignmentFlag)((int)Qt::AlignHCenter | Qt::AlignBottom | Qt::TextWrapAnywhere), text));
```

- [ ] **Step 3: 增量编译验证**

Run: `.\build-and-deploy.ps1 -NoDeploy`
Expected: `Built: ...`,无 `error:`。

- [ ] **Step 4: 提交**

```bash
git add src/ui/magatamas-item.cpp src/ui/roomscene.cpp
git commit -m "fix: 高分屏下血量数字与场景提示文字不再模糊"
```

---

### Task 7:获取思源黑体并部署字体文件

把思源黑体字体文件放进运行时 `font/` 目录,删除废弃的 `simsun.ttf`、`wenq.ttf`。`font/` 不在 git 跟踪范围,本任务全是部署目录操作,无提交。

部署目录的 `font/` 经 junction 共享自 `e:\games\QSanguosha-local\font` —— 直接操作该目录。

**Files:**
- 运行时(非 git):`e:\games\QSanguosha-local\font\`

- [ ] **Step 1: 获取思源黑体字体文件**

获取 Noto Sans SC(思源黑体简体中文版)Regular 字重的字体文件(`.ttf` 或 `.otf` 均可 —— FreeType 按文件内容识别格式,不看扩展名)。

来源任选:
- Google Fonts「Noto Sans SC」(<https://fonts.google.com/noto/specimen/Noto+Sans+SC>);
- GitHub `notofonts/noto-cjk` 的 release;
- 由用户直接提供一个思源黑体 / Source Han Sans SC Regular 文件。

把取得的文件存为 `e:\games\QSanguosha-local\font\NotoSansSC-Regular.ttf`(无论原始格式,统一用这个文件名)。

- [ ] **Step 2: 放入 OFL 许可证**

把该字体的 SIL Open Font License 文本存为 `e:\games\QSanguosha-local\font\NotoSansSC-OFL.txt`(OFL 协议要求随字体保留许可证)。

- [ ] **Step 3: 删除废弃字体文件**

```powershell
Remove-Item 'e:\games\QSanguosha-local\font\simsun.ttf' -ErrorAction SilentlyContinue
Remove-Item 'e:\games\QSanguosha-local\font\wenq.ttf'   -ErrorAction SilentlyContinue
```
(`simsun.ttf` 在 Task 8/9 切换后无引用;`wenq.ttf` 当前已无任何引用。)

- [ ] **Step 4: 校验**

```powershell
Get-ChildItem 'e:\games\QSanguosha-local\font\' | Select-Object Name
```
Expected: 含 `NotoSansSC-Regular.ttf`、`NotoSansSC-OFL.txt`、`simli.ttf`、`simkai.ttf`、`DroidSansFallback.ttf`;不含 `simsun.ttf`、`wenq.ttf`。

---

### Task 8:仓库皮肤 JSON 切换字体名

把 8 个仓库皮肤布局 JSON 里 UI 正文类字体项的字体名改指向 `font/NotoSansSC-Regular.ttf`。

**Files:**
- Create: `tools/switch-ui-font.py`(一次性脚本,可不入 git)
- Modify: `skins/defaultSkin.layout.json`、`skins/defaultSkinAlt.layout.json`、`skins/fulldefaultSkin.layout.json`、`skins/fulldefaultSkinAlt.layout.json`、`skins/compactSkin.layout.json`、`skins/compactSkinAlt.layout.json`、`skins/fullcompactSkin.layout.json`、`skins/fullcompactSkinAlt.layout.json`

- [ ] **Step 1: 写字体切换脚本 `tools/switch-ui-font.py`**

```python
import re, sys

# UI 正文类字体键:把每个键字体数组的第一个元素(字体名)改指向思源黑体。
# 武将名/技能名相关键(avatarNameFont/skillNameFont/extraSkillFont/textFont)不在此列,保留原字体。
KEYS = ["cardFootnoteFont", "promptInfoFont", "handCardFont",
        "equipPointFont", "equipPointFontBlack", "equipPointFontRed",
        "screenNameFont", "onlineStatusFont"]
NEW = '"font/NotoSansSC-Regular.ttf"'

def replace_magatama(text):
    # magatamaFont 是数组套数组,逐个子数组的字体名替换。
    i = text.find('"magatamaFont"')
    if i < 0:
        return text
    j = text.find('[', i)
    depth = 0
    k = j
    while k < len(text):
        if text[k] == '[':
            depth += 1
        elif text[k] == ']':
            depth -= 1
            if depth == 0:
                break
        k += 1
    block = text[j:k + 1]
    block = re.sub(r'(\[\s*)"[^"]*"', r'\1' + NEW, block)
    return text[:j] + block + text[k + 1:]

for path in sys.argv[1:]:
    with open(path, "r", encoding="utf-8", newline="") as f:
        text = f.read()
    for key in KEYS:
        text = re.sub(r'("' + re.escape(key) + r'"\s*:\s*\[\s*)"[^"]*"', r'\1' + NEW, text)
    text = replace_magatama(text)
    with open(path, "w", encoding="utf-8", newline="") as f:
        f.write(text)
    print("updated", path)
```

- [ ] **Step 2: 对 8 个仓库皮肤 JSON 跑脚本**

在 worktree 根目录:
```
python tools/switch-ui-font.py skins/defaultSkin.layout.json skins/defaultSkinAlt.layout.json skins/fulldefaultSkin.layout.json skins/fulldefaultSkinAlt.layout.json skins/compactSkin.layout.json skins/compactSkinAlt.layout.json skins/fullcompactSkin.layout.json skins/fullcompactSkinAlt.layout.json
```
Expected: 8 行 `updated skins/...`。

- [ ] **Step 3: 校验切换结果**

```
git --no-pager diff --stat skins/
```
Expected: 8 个文件均有改动。再抽查:
```
git --no-pager grep -n "NotoSansSC-Regular" -- skins/fulldefaultSkin.layout.json
```
Expected: `cardFootnoteFont`、`promptInfoFont`、`handCardFont`、`equipPointFont*`、`screenNameFont`、`onlineStatusFont` 等行的字体名已是 `font/NotoSansSC-Regular.ttf`;`avatarNameFont`、`skillNameFont`、`extraSkillFont`、`textFont` 不变(仍 SimLi/simkai)。

- [ ] **Step 4: 提交**

```bash
git add skins/defaultSkin.layout.json skins/defaultSkinAlt.layout.json skins/fulldefaultSkin.layout.json skins/fulldefaultSkinAlt.layout.json skins/compactSkin.layout.json skins/compactSkinAlt.layout.json skins/fullcompactSkin.layout.json skins/fullcompactSkinAlt.layout.json
git commit -m "feat: UI 正文字体切换为思源黑体"
```

正文(body)写明:8 个皮肤的 UI 正文类字体(卡牌描述/提示/手牌数/装备点数/血量数字/屏幕名/在线状态)改指向打包进 font/ 的思源黑体;武将名、技能名保留隶书/楷体。

---

### Task 9:部署目录皮肤 JSON 同步切换

运行时跑的是部署目录里的 modded 皮肤(独立于仓库皮肤),需同样切换字体名,游戏才看得到效果。modded 皮肤的字体键名与仓库一致,复用 Task 8 的脚本。

部署目录:`e:\games\QSanguosha-local__highdpi-ui-scaling\skins\`(本 worktree 的隔离部署目录,皮肤为真实复制,独立)。

**Files:**
- 运行时(非 git):部署目录下 8 个 `*.layout.json`

- [ ] **Step 1: 对部署目录 8 个皮肤 JSON 跑脚本**

在 worktree 根目录:
```
python tools/switch-ui-font.py "e:/games/QSanguosha-local__highdpi-ui-scaling/skins/defaultSkin.layout.json" "e:/games/QSanguosha-local__highdpi-ui-scaling/skins/defaultSkinAlt.layout.json" "e:/games/QSanguosha-local__highdpi-ui-scaling/skins/fulldefaultSkin.layout.json" "e:/games/QSanguosha-local__highdpi-ui-scaling/skins/fulldefaultSkinAlt.layout.json" "e:/games/QSanguosha-local__highdpi-ui-scaling/skins/compactSkin.layout.json" "e:/games/QSanguosha-local__highdpi-ui-scaling/skins/compactSkinAlt.layout.json" "e:/games/QSanguosha-local__highdpi-ui-scaling/skins/fullcompactSkin.layout.json" "e:/games/QSanguosha-local__highdpi-ui-scaling/skins/fullcompactSkinAlt.layout.json"
```
Expected: 8 行 `updated ...`。若某皮肤文件不存在则跳过该文件参数。

- [ ] **Step 2: 校验**

```
grep -l "NotoSansSC-Regular" "e:/games/QSanguosha-local__highdpi-ui-scaling/skins/"*.layout.json
```
Expected: 列出 8 个文件。

---

### Task 10:全量构建部署 + 用户验证

**Files:** 无(构建部署 + 验证)

- [ ] **Step 1: 确保 build-and-deploy.ps1 为主仓库最新版**

worktree 内的 `build-and-deploy.ps1` 是 gitignore 的本地脚本,需与主仓库 `F:\Projects\QSanguosha-v2\build-and-deploy.ps1` 一致(主仓库版已移除会破坏 modded lua 的脚本 overlay)。在 worktree 根目录:
```
cp /f/Projects/QSanguosha-v2/build-and-deploy.ps1 build-and-deploy.ps1
```

- [ ] **Step 2: 全量构建并部署**

```
.\build-and-deploy.ps1
```
Expected: 编译链接成功,`Deployed -> e:\games\QSanguosha-local__highdpi-ui-scaling\QSanguosha.exe`。

- [ ] **Step 3: 用户肉眼验证**

请用户启动 `e:\games\QSanguosha-local__highdpi-ui-scaling\QSanguosha.exe`,最大化窗口(2560×1440)开一局,确认:
- **清晰度**:技能按钮名、卡牌打出/使用描述、装备点数、血量数字、在线状态/托管、场景提示 —— 由模糊变锐利。
- **字体**:上述 UI 正文显示为思源黑体(无衬线黑体);武将名、技能名仍为隶书/楷体。
- **布局**:技能按钮、装备栏、勾玉区、卡牌、提示等大小/对齐/点击区与改动前一致,无错位、无重叠、无缺字。
- 缩小窗口:文字不劣化,布局正常。

- [ ] **Step 4: 收尾**

用户确认通过后,本计划完成。Phase 1 + Phase 2 合计覆盖对局界面经两条 `paintText` 路径的全部文字。美术位图素材的清晰度由用户用 ComfyUI 超分单独处理,不在本计划范围。

---

## 自查

- **Spec 覆盖:** spec Part A「打包思源黑体 + 切换字体名 + 清理废弃字体」→ Task 7/8/9;Part B「共用函数」→ Task 1,「6 处消费点」→ Task 2(技能按钮)/3(卡牌描述)/4(装备点数)/5(在线状态)/6(血量数字+场景提示);「布局不变保证」→ 各任务用 DPR 标记 + `deviceIndependentSize`/`/s` 修正消费方尺寸;「验证」→ Task 10。覆盖完整。
- **占位符:** 无 TBD/TODO;每个代码步骤含完整替换代码;Task 7 字体获取给了多个具体来源 + 用户提供兜底。
- **类型一致:** `paintTextToQPixmap(QSize, Qt::Alignment, const QString&) const` 返回 `QPixmap` —— Task 1 在两个字体类声明与定义,Task 2-6 共 9 处调用签名一致。`getUITextSupersample()`(Phase 1 已加)在 Task 2/4/5 调用。消费方尺寸修正:Task 2 `setSize(size()/s)`、Task 4 `setFixedSize(size()/getUITextSupersample())`、Task 5 `_paintPixmap` 按 `* dpr` 比较。
