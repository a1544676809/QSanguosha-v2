# 阶段指示器矢量化设计稿

日期:2026-05-18
分支:`worktree-highdpi-ui-scaling`

## 背景与问题

游戏里每位玩家的当前回合阶段由一条紫色横幅指示(「出牌阶段」「摸牌阶段」等)。
横幅是位图:`image/system/phase/<阶段>.png`,共 7 张(`round_start`/`start`/
`judge`/`draw`/`play`/`discard`/`finish`),每张仅 209×20(@2x 版 418×40),
内容是 **紫底 + 白色书法字**。

`PlayerCardContainer::updatePhase()`(`src/ui/generic-cardcontainer-ui.cpp`)通过
`S_SKIN_KEY_PHASE` 加载对应 png,再由 `_paintPixmap` 拉伸进布局区 `m_phaseArea`。
仪表盘(本方)的 `m_phaseArea` 很宽,209→数百像素的横向拉伸把这条小图糊成马赛克。
同一段代码也被其他玩家头像复用(小尺寸,糊得轻些)。

本分支(highdpi-ui-scaling)正逐项把 UI 元素改为矢量绘制,这条横幅是剩余项之一。

## 目标

- 阶段横幅改为矢量绘制,任意宽度下文字与底色都清晰。
- 视觉忠于原版:同样的紫色、同样两端不均匀渐淡的柔和横条。

## 非目标

- 不改阶段切换的触发逻辑,不改 `m_phaseArea` 的布局位置与尺寸。
- 不改其他玩家头像上阶段标的位置 —— 它与仪表盘共用 `updatePhase()`,会一并受益,
  但不为它单独做布局调整。

## 方案

横幅由两层合成:**底**(位图遮罩 + 矢量渐变)与**字**(矢量书法字)。

### 底 —— 位图 alpha 遮罩 + 矢量按阶段填色

两端那段不均匀的渐淡 + 辉光,用矢量数学复刻很繁琐;直接借现成位图的 alpha 形状:

1. 取 `image/system/phase/mask.png`(由原 `play@2x.png` 重命名而来,418×40)作为
   **共用遮罩**。只用它的 alpha 通道 ——7 个阶段横幅形状完全一致(仅底色与文字不同),
   共用一张即可。
2. 在目标矩形上先画一道**矢量竖向渐变**(基色按阶段查表,见下;竖向上下略加明暗差
   做出体积感),再以遮罩按 `QPainter::CompositionMode_DestinationIn` 裁形。
3. 结果:形状(含两端不均匀渐淡)来自位图,颜色是矢量平滑渐变 —— 无色带。遮罩是
   软边,被横向拉伸时模糊不可察觉(软边糊在软边上看不出)。

7 个阶段共用同一张遮罩,底色由下表(扫描各阶段 @2x 图体部得出)区分:

| 阶段 | 基色 RGB |
|---|---|
| round_start | 196,139,85(米黄) |
| start | 85,183,170(青绿) |
| judge | 114,130,40(橄榄绿) |
| draw | 49,74,176(蓝) |
| play | 120,34,192(紫) |
| discard | 153,0,0(暗红) |
| finish | 112,112,112(灰) |

### 字 —— 矢量书法字

阶段名用 **隶书**(`font/simli.ttf`,部署目录已带、引擎已按家族名「隶书」注册,
与技能名特效同字体)由 `QPainter::drawText` 居中绘制,字号取目标矩形高度的固定比例。

阶段 → 文字映射(均为 4 字,逐张核对原 png 文字得出):

| `Player::Phase` | 阶段 png | 文字 |
|---|---|---|
| RoundStart | round_start | 回合开始 |
| Start | start | 准备阶段 |
| Judge | judge | 判定阶段 |
| Draw | draw | 摸牌阶段 |
| Play | play | 出牌阶段 |
| Discard | discard | 弃牌阶段 |
| Finish | finish | 结束阶段 |

引擎无现成的阶段名翻译键,这 7 个串在 `phase-banner.cpp` 内硬编码成一张表(按
`Player::Phase` 枚举值索引)。它们是固定 UI 文案、不随扩展变化,硬编码即可。

### 已知小瑕疵:字影

`mask.png`(原 `play@2x.png`)的白字烤在紫底里,该处 alpha 偏高。拿整图 alpha 当遮罩,横幅中央会
留一小片**略微更实的「字影」**(「出牌阶段」轮廓)。7 个阶段名都是 4 字、与「出牌
阶段」等宽居中,新的矢量字不透明地画在中央正好盖住字影。实现后若实测仍露边,再
做处理(预处理掉字影另存遮罩等)——先按最简方案走。

## 改造范围

| 文件 | 改动 |
|---|---|
| `src/ui/phase-banner.{h,cpp}` | **新增。** 无状态绘制辅助:`paintPhaseBanner(QPainter*, const QRectF&, int phase)` —— 画遮罩裁形的矢量底 + 隶书阶段名。 |
| `src/ui/generic-cardcontainer-ui.cpp` | `updatePhase()`:不再 `_getPixmap`+`_paintPixmap` 拉伸位图,改为按 `phaseArea` 尺寸 ×超采样系数 渲染一张 QPixmap(调 `paintPhaseBanner`),设到现有的 `_m_phaseIcon`(`QGraphicsPixmapItem`),开 `SmoothTransformation`。 |
| `QSanguosha.pro` | `SOURCES`/`HEADERS` 注册新文件。 |

`_m_phaseIcon` 类型不变(仍是 `QGraphicsPixmapItem`)。渲染到超采样位图再交给
`QGraphicsPixmapItem` + `SmoothTransformation`,是本分支既有矢量化元素(文字按钮等)
的统一做法 —— 场景被 `fitInView` 缩放时依旧清晰。`updatePhase()` 只在换阶段时调用,
重绘开销可忽略。

旧的 7 张 phase png(round_start/start/judge/draw/play/discard/finish 各 @1x/@2x)
停止加载;其中 `play@2x.png` 重命名为 `mask.png` 留作遮罩,其余已删除。

## 验证方式

UI 无自动化测试,沿用项目惯例:构建 + 部署 + 实机确认 —— 开一局,逐个阶段观察本方
仪表盘横幅(宽)与其他玩家头像阶段标(小)是否文字清晰、底色与原版一致、无明显字影。

## 实施顺序

1. 新增 `phase-banner.{h,cpp}` 绘制辅助,`.pro` 注册。
2. `updatePhase()` 接入,改为矢量渲染。
3. 构建 + 部署 + 实机验证。
