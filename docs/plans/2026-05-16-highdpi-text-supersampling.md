# 高分屏文字超采样 实现计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 让对局界面的武将名、手牌数、技能名等文字在高分屏整体放大后保持清晰。

**Architecture:** 不动布局、不动整体放大机制。只改 `skin-bank.cpp` 中「文字 → `QGraphicsPixmapItem` 的 pixmap」两个 `paintText` 函数:把文字渲染进 S 倍分辨率的高清缓冲,再给 pixmap 标记 `devicePixelRatio = S`。`QGraphicsPixmapItem` 持有带 DPR 的 pixmap 时,其 `boundingRect` 自动除以 DPR,逻辑尺寸与位置保持不变(布局零改动),但内部像素是 S 倍,被 `fitInView` 放大时依然清晰。

**Tech Stack:** C++ / Qt 5.14 (MinGW),`QGraphicsPixmapItem` + `QPixmap::setDevicePixelRatio`。

**前置说明:** 本计划无自动化测试 —— 项目无测试框架,且「文字是否清晰」是渲染观感,只能靠构建通过 + 肉眼验证。每个代码任务以「增量编译通过」为验证,最终任务由用户在 2560×1440 屏上肉眼确认。

设计依据:`docs/specs/2026-05-16-highdpi-text-supersampling-design.md`。

---

### Task 1: 超采样系数访问函数 `getUITextSupersample()`

提供一个全局函数,返回超采样系数 S(整数,[1,3])。启动时按主屏宽度算一次并缓存;可由 `config.ini` 的 `UITextSupersample` 覆盖。

**Files:**
- Modify: `src/ui/skin-bank.h`(末尾 `#endif` 前加声明)
- Modify: `src/ui/skin-bank.cpp`(加 include + 函数定义)

- [ ] **Step 1: 在 `skin-bank.h` 末尾 `#endif` 前加声明**

文件最后是:
```cpp
#endif
```
改为:
```cpp
// UI 文字超采样系数:文字渲染进 S 倍分辨率的高清缓冲,高分屏整体放大后仍清晰。
// 启动时按主屏宽度算一次(可由 config.ini 的 UITextSupersample 覆盖),取值 [1,3]。
// 详见 docs/specs/2026-05-16-highdpi-text-supersampling-design.md
int getUITextSupersample();

#endif
```

- [ ] **Step 2: 在 `skin-bank.cpp` 顶部补 Qt 头文件**

第 9 行 `//#include "general.h"` 之后加:
```cpp
#include <QGuiApplication>
#include <QScreen>
```
(`settings.h` 已在第 8 行 include,`Config` 可直接用。)

- [ ] **Step 3: 在 `skin-bank.cpp` 第 11 行 `using namespace JsonUtils;` 之后加函数定义**

```cpp

int getUITextSupersample()
{
	static int factor = -1;
	if (factor < 0) {
		int configured = Config.value("UITextSupersample", 0).toInt();
		if (configured > 0) {
			factor = qBound(1, configured, 3);
		} else {
			int screenWidth = 1920;
			if (QGuiApplication::primaryScreen() != nullptr)
				screenWidth = QGuiApplication::primaryScreen()->geometry().width();
			factor = qBound(1, (int)qRound(screenWidth / 1280.0), 3);
		}
	}
	return factor;
}
```

- [ ] **Step 4: 增量编译验证通过**

在 worktree 根目录运行(若 `build-and-deploy.ps1` 不在 worktree,先从主仓库 `F:\Projects\QSanguosha-v2\build-and-deploy.ps1` 复制一份):
```
.\build-and-deploy.ps1 -NoDeploy
```
预期:编译链接成功,exit code 0。此时该函数尚无调用方,GCC 不会对外部链接的自由函数报未使用警告。

- [ ] **Step 5: 提交**

```bash
git add src/ui/skin-bank.h src/ui/skin-bank.cpp
git commit -m "feat: 增加 UI 文字超采样系数 getUITextSupersample()"
```

---

### Task 2: 两个 `paintText(QGraphicsPixmapItem*)` 应用超采样

把文字渲染进 S 倍缓冲并标记 `devicePixelRatio`。两个函数(普通字体、阴影字体)是同一改动模式,合并为一个任务、一次提交。

**Files:**
- Modify: `src/ui/skin-bank.cpp`(`QSanSimpleTextFont::paintText` 与 `QSanShadowTextFont::paintText` 的 `QGraphicsPixmapItem` 重载)

- [ ] **Step 1: 改写 `QSanSimpleTextFont::paintText(QGraphicsPixmapItem*, ...)`**

现有实现:
```cpp
void IQSanComponentSkin::QSanSimpleTextFont::paintText(QGraphicsPixmapItem *item, QRect pos,
	Qt::Alignment align, const QString &text) const
{
	QPixmap pixmap(pos.size());
	pixmap.fill(Qt::transparent);
	QPainter painter(&pixmap);
	paintText(&painter, QRect(0, 0, pos.width(), pos.height()), align, text);
	item->setPixmap(pixmap);
	item->setPos(pos.x(), pos.y());
}
```
替换为:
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

- [ ] **Step 2: 改写 `QSanShadowTextFont::paintText(QGraphicsPixmapItem*, ...)`**

现有实现:
```cpp
void IQSanComponentSkin::QSanShadowTextFont::paintText(QGraphicsPixmapItem *pixmapItem,
	QRect pos,
	Qt::Alignment align,
	const QString &text) const
{
	QImage image(pos.width(), pos.height(), QImage::Format_ARGB32);
	image.fill(Qt::transparent);
	QPainter imagePainter(&image);
	// @todo: currently, we have not considered _m_shadowOffset yet
	QSanSimpleTextFont::paintText(&imagePainter, QRect(m_shadowRadius, m_shadowRadius,
		pos.width() - m_shadowRadius * 2, pos.height() - m_shadowRadius * 2),
		align, text);
	QImage shadow = QSanUiUtils::produceShadow(image, m_shadowColor, m_shadowRadius, m_shadowDecadeFactor);
	// now, overlay foreground on shadow
	QPixmap pixmap = QPixmap::fromImage(shadow);
	QPainter shadowPainter(&pixmap);
	shadowPainter.drawImage(0, 0, image);
	pixmapItem->setPixmap(pixmap);
	pixmapItem->setPos(pos.x(), pos.y());
}
```
替换为:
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

- [ ] **Step 3: 增量编译验证通过**

```
.\build-and-deploy.ps1 -NoDeploy
```
预期:编译链接成功,exit code 0。

- [ ] **Step 4: 提交**

```bash
git add src/ui/skin-bank.cpp
git commit -m "fix: 高分屏下武将名/手牌数/技能名等文字不再模糊"
```

提交信息正文写明:文字经 `paintText(QGraphicsPixmapItem*)` 渲染进 S 倍高清缓冲并标记 devicePixelRatio,逻辑尺寸不变故布局零改动;S 由 `getUITextSupersample()` 按屏幕分辨率决定。

---

### Task 3: 恢复 maximumSceneSize 为 1280,构建部署并由用户验证

清晰度已与「铺满」解耦,把探索期临时调大的 `maximumSceneSize` 改回密度最佳的 1280×720。仓库内 4 个皮肤 JSON 已是 1280(此前已还原),本任务只需修正运行时实际读取的**部署目录**皮肤文件,然后构建部署、肉眼验证。

**Files:**
- Modify(非版本控制,运行时资源):部署目录下 4 个皮肤布局 JSON ——
  `defaultSkin.layout.json`、`defaultSkinAlt.layout.json`、
  `fulldefaultSkin.layout.json`、`fulldefaultSkinAlt.layout.json`

- [ ] **Step 1: 确认仓库内皮肤 JSON 已是 1280**

```bash
grep -h "maximumSceneSize" skins/fulldefaultSkin.layout.json
```
预期输出包含 `"maximumSceneSize": [1280, 720]` 与 `"maximumSceneSize-10player": [1200, 900]`。
若不是,把 4 个 `skins/*default*.layout.json` 改回该值并提交。

- [ ] **Step 2: 把部署目录的皮肤 JSON 改回 1280**

确定本 worktree 的部署目录(`build-and-deploy.ps1` 决定;linked worktree 部署到独立目录)。在该目录的 `skins/` 下,把 4 个 `*default*.layout.json` 里的
`"maximumSceneSize": [1707, 960]` 改回 `"maximumSceneSize": [1280, 720]`,
`"maximumSceneSize-10player": [1600, 1200]` 改回 `"maximumSceneSize-10player": [1200, 900]`。

用保留 CRLF 的方式批量替换(在部署目录的 `skins/` 下):
```
perl -i -pe 's/"maximumSceneSize": \[1707, 960\]/"maximumSceneSize": [1280, 720]/; s/"maximumSceneSize-10player": \[1600, 1200\]/"maximumSceneSize-10player": [1200, 900]/' defaultSkin.layout.json defaultSkinAlt.layout.json fulldefaultSkin.layout.json fulldefaultSkinAlt.layout.json
```
若部署目录的皮肤是从 `QSanguosha-local` 经 junction/hardlink 共享,改任一处即生效。

- [ ] **Step 3: 全量构建并部署**

先确保 worktree 内的 `build-and-deploy.ps1` 是主仓库的最新版(从 `F:\Projects\QSanguosha-v2\build-and-deploy.ps1` 复制),然后:
```
.\build-and-deploy.ps1
```
预期:编译链接成功,exe 部署到本 worktree 的部署目录。

- [ ] **Step 4: 用户肉眼验证**

请用户启动游戏、最大化窗口(2560×1440)开一局,确认:
- 武将名、手牌数、技能名、额外技能名、屏幕名 —— 由模糊变清晰锐利。
- 布局、对齐、点击区域与改动前一致,无错位、无重叠。
- 按钮文字(托管/反选/整理手牌)仍模糊 —— 属本期范围之外的预期结果(Phase 2)。
- 缩小窗口:文字不劣化,布局正常。

- [ ] **Step 5: 收尾**

用户确认通过后,本计划完成。若用户希望继续修按钮/卡牌文字,另起 Phase 2 的设计与计划。

---

## 自查

- **Spec 覆盖:** spec 的「超采样系数 S」→ Task 1;「改动点:paintText」→ Task 2;「配套:maximumSceneSize 改回 1280」→ Task 3;「不在本期范围」(按钮/卡牌文字、图标)→ 未建任务,Task 3 Step 4 显式说明属预期。覆盖完整。
- **占位符:** 无 TBD / TODO / 「类似上文」。每个代码步骤含完整代码。
- **类型一致:** `getUITextSupersample()` 在 Task 1 声明与定义,Task 2 两处调用,签名一致(`int` 无参)。`QSanSimpleTextFont` / `QSanShadowTextFont` 成员名(`m_fontSize` `m_spacing` `m_shadowRadius` `m_shadowColor` `m_shadowDecadeFactor`)与 `skin-bank.h` 一致。
