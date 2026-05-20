# 高分屏文字超采样(方案 B)

日期:2026-05-16
分支:`worktree-highdpi-ui-scaling`
前置:本设计建立在已完成的「整体等比放大」(approach A)与「平滑缩放」修复之上。

## 问题

approach A 让整个对局场景用 `fitInView` 等比放大铺满高分屏窗口。立绘、背景这类照片放大后变软可接受;但**文字**(武将名、手牌数、技能名等)放大后明显模糊。

根因:游戏把文字先渲染进一张「布局尺寸的小图」(`QGraphicsPixmapItem` 的 pixmap),再随整个场景被 `fitInView` 放大约 2~3 倍。一张固定分辨率的小图被放大,必然糊 —— 平滑缩放只能让它不成方块,无法变清晰。

文字是字体矢量渲染的,本可以在任意尺寸渲染清晰;问题只在于它被过早地栅格化进了小图。

## 方案:文字超采样

不动布局、不动整体放大机制。只改「把文字画成图」这一步:让文字直接渲染进**屏幕实际分辨率级别的高清缓冲**,缓冲逻辑尺寸不变、内部像素数为 S 倍,并标记 `devicePixelRatio = S`。这样产出的图块在场景里占用的逻辑尺寸与位置**完全不变**(布局零改动、零错位风险),但拥有 S 倍真实像素,被整体放大时依然清晰。

### 超采样系数 S

- 全局整数 `S`,启动时按主屏分辨率计算一次:`S = clamp(round(屏宽 / 1280), 1, 3)`。
  - 2560 屏 → S=2,3840 屏 → S=3,≤1920 屏 → S=1。
- 可在 `config.ini` 用键 `UITextSupersample` 覆盖(留逃生口;留空或 0 表示自动)。
- 提供一个全局访问函数(如 `skin-bank` 内的 `int QSanSkinFactory::getTextSupersample()` 或一个自由函数),供文字渲染函数读取。
- S=1 时所有逻辑退化为现状,零行为变化。

### 改动点:`src/ui/skin-bank.cpp` 的 `paintText`

游戏所有「文字 → `QGraphicsPixmapItem` 的 pixmap」都经过这两个函数,**本方案只改它们**:

1. `QSanSimpleTextFont::paintText(QGraphicsPixmapItem *item, QRect pos, align, text)`
2. `QSanShadowTextFont::paintText(QGraphicsPixmapItem *pixmapItem, QRect pos, align, text)`

改法(以 #1 为例):

```cpp
void paintText(QGraphicsPixmapItem *item, QRect pos, align, text) {
    int S = getTextSupersample();
    QPixmap pixmap(pos.size() * S);          // S 倍大的缓冲
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    // 字号、间距、目标矩形都 ×S 渲染(详见下「渲染缩放」)
    paintTextScaled(&painter, QRect(0, 0, pos.width()*S, pos.height()*S), align, text, S);
    pixmap.setDevicePixelRatio(S);            // 逻辑尺寸仍是 pos.size()
    item->setPixmap(pixmap);
    item->setPos(pos.x(), pos.y());           // 位置不变
}
```

`QGraphicsPixmapItem` 持有 `devicePixelRatio = S` 的 pixmap 时,其 `boundingRect` 为 `pixmap.size() / S = pos.size()` —— 与改动前逐像素一致,故布局、对齐、点击区域全部不变。

#2(阴影字体)同理:中间 `QImage` 开 `pos.size()*S`,阴影半径 `m_shadowRadius*S`,`produceShadow` 在 S 倍图上进行,最后 `setDevicePixelRatio(S)`。

### 渲染缩放

文字实际由 `QSanUiUtils::QSanFreeTypeFont::paintQString` 按 `m_fontSize` 像素栅格化字形。要 S 倍清晰,必须让**字号本身**变 S 倍,而非缩放画笔 —— 缩放画笔只会把按原字号栅格化的字形位图再拉大,依旧糊。

因此渲染时需 ×S 的量:`m_fontSize`、`m_spacing`、目标矩形 `pos`、阴影 `m_shadowRadius`。画笔保持单位变换(identity),画进 S 倍缓冲。

实现上抽出一个私有辅助函数承载实际绘制,显式接收已 ×S 的字号 / 间距 / 矩形;原 `paintText(QPainter*)` 与超采样路径都调它,避免改动 `m_fontSize` 成员。

### 覆盖范围

本期(Phase 1)经 `paintText(QGraphicsPixmapItem*)` 路径,覆盖:

- 武将名、小武将名(双将)、屏幕名
- 手牌数
- 技能名、额外技能名

即用户截图圈出的「武将名称 / 手牌数量 / 技能名字」主体文字。

### 不在本期范围(Phase 2,留待"看效果再说")

- 经 `paintText(QPainter*)` 路径、画在调用方自有缓冲上的文字:按钮文字(托管/反选/整理手牌)、卡牌牌面文字、装备点数、提示文字、在线状态、血量溢出数字。
  - 这条路径的目标缓冲(按钮位图、卡牌位图)本身是布局尺寸,需连同各自组件的位图一起超采样,技术手法不同、改动分散,故拆为后续阶段。
- 勾玉等低清图标:原图即低分辨率,非本方案能解决(需更换美术素材)。

### 配套

清晰度与「铺满」现已解耦。把 4 个默认皮肤布局 JSON 的 `maximumSceneSize` 从探索期的 1707×960 改回 **1280×720**(10 人局 1200×900)—— 即用户最满意的「大而满」一档;文字清晰由 S 保证。仓库与部署目录的皮肤文件同步。

## 影响范围与风险

- 仅改 `skin-bank.cpp` 两个 `paintText` 函数 + 一处 S 的初始化 + 一个访问函数;布局数据、消费方代码、整体放大机制均不动。
- 内存:文字图块面积 ×S²(S≤3 → ≤9 倍),但单个文字图块很小,总量可忽略。
- `devicePixelRatio` 是 Qt 5 标准机制,`QGraphicsPixmapItem` 原生支持。
- 窗口缩放跨度极大时,启动期算的 S 可能与实际放大倍数不完全匹配(偏大→多余超采样后被平滑缩小,无害;偏大不足→略软)。本期接受;动态 S 列为未来可选优化。

## 验证

- 构建 x64 Debug。
- 在 2560×1440 屏最大化开一局:武将名、手牌数、技能名应由模糊变锐利;布局、对齐与改动前一致,无错位。
- 对照未覆盖项(按钮文字)确认本期范围:它们仍模糊属预期。
- 缩小窗口:文字不劣化、布局正常。
