# 高分屏对局界面整体等比放大

日期:2026-05-16
分支:`worktree-highdpi-ui-scaling`

## 问题

对局界面是一个 `QGraphicsScene`(`RoomScene`),其中武将框、手牌、弃牌区、聊天框等元素的尺寸都是写死的像素值(存于 `skins/*.layout.json`)。

`src/dialog/mainwindow.cpp` 的 `FitView::resizeEvent` 根据窗口大小有两条路径:

- 窗口 ≤ `minimumSceneSize`(默认皮肤 1130×650):整个场景等比缩放铺满窗口。
- 窗口 > `minimumSceneSize`:`resetTransform()`,按 1:1 原始像素绘制。

在 4K / 高分屏上窗口远大于 1130×650,所有元素保持"为 1130 宽设计的小尺寸"原样绘制,布局函数只是把它们摊开到大画布上 —— 结果是 UI 偏小、中央留有大片空白。界面只会"缩小适应",不会"放大适应"。

## 方案:整体等比放大(方案 A)

在 `RoomScene::adjustItems()` 中增加一条与现有"窗口太小则放大场景"对称的逻辑:**窗口大于"设计上限"时,把场景的逻辑尺寸按窗口宽高比缩小到上限以内**。

随后 `FitView::resizeEvent` 中现成的 `fitInView(..., KeepAspectRatio)` 分支会自动接管,把缩小后的场景等比放大铺满窗口。由于缩小时保持了窗口的宽高比,场景与窗口宽高比一致 —— 不会出现黑边,是纯粹的整体等比放大。

取舍:卡牌 / 头像是位图,放大约 1.8~2 倍后会略微发虚(有 `SmoothTransformation` + 抗锯齿,不至于马赛克;文字为矢量绘制,放大后依然清晰)。用户已确认先按此方案出一版看实际效果。

## 改动点

### 1. `RoomScene::adjustItems()`(`src/ui/roomscene.cpp`,约第 895 行)

把原先只处理"窗口 < `minSize`"的 `if` 块,改写为统一的"双边夹取"逻辑:求一个作用于窗口尺寸的缩放系数 `scale`,使场景逻辑尺寸落在 `[minSize, maxSize]` 内,并保持窗口宽高比。

```cpp
{
    double w = displayRegion.width(), h = displayRegion.height();
    double sMin = qMax(minSize.width()/w, minSize.height()/h); // 不低于下限所需
    double scale = qMax(sMin, 1.0);
    if (maxSize.isValid()) {
        double sMax = qMin(maxSize.width()/w, maxSize.height()/h); // 不超上限所容
        scale = qMax(sMin, qMin(1.0, sMax));
    }
    if (scale != 1.0 || displayRegion.left() != 0 || displayRegion.top() != 0) {
        displayRegion.setLeft(0); displayRegion.setTop(0);
        displayRegion.setRight(scale*w);
        displayRegion.setBottom(scale*h);
        setSceneRect(displayRegion);
    }
}
```

- 窗口尺寸在 `[min,max]` 之间:`sMin ≤ 1 ≤ sMax` → `scale == 1`,场景 = 窗口,1:1 绘制(原有行为)。
- 窗口大于 `maxSize`:`scale = sMax < 1`,缩小场景 → `fitInView` 再等比放大铺满。
- 窗口小于 `minSize`:`scale = sMin > 1`,放大场景 → `fitInView` 再等比缩小(原有行为)。
- 两约束冲突(窗口宽高比过于极端,如超宽屏):`sMax < sMin`,取 `sMin` —— **下限优先**,宁可一个维度略超上限(密度稍低)也不把布局压到 `minSize` 以下导致挤压 / 裁切。

`maxSize.isValid()` 守卫:未填 `maximumSceneSize` 的皮肤(紧凑皮肤等)`m_maximumSceneSize` 为默认 `QSize(-1,-1)`,`isValid()` 为 false,此时 `scale = qMax(sMin, 1.0)` 即只保留下限,行为与改动前完全一致。

### 2. 默认皮肤布局 JSON 新增 `maximumSceneSize`

`maximumSceneSize` / `maximumSceneSize-10player` 字段已被 `skin-bank.cpp:811-813` 读入 `m_maximumSceneSize` / `m_maximumSceneSize10Player`,默认皮肤只是未填写,因此无需改加载器代码。

在以下 4 个文件的 `minimumSceneSize` 旁新增(起步值):

- `skins/fulldefaultSkin.layout.json`
- `skins/fulldefaultSkinAlt.layout.json`
- `skins/defaultSkin.layout.json`
- `skins/defaultSkinAlt.layout.json`

```jsonc
"maximumSceneSize": [1280, 720],       // 超过此逻辑尺寸则整体等比放大
"maximumSceneSize-10player": [1200, 900],
```

`maximumSceneSize`(1280×720)≥ `minimumSceneSize`(1130×650),10 人局同理。此值是唯一可调参数:调大 → UI 略小、更清晰;调小 → UI 更大、更糊。

## 范围与影响

- 仅影响对局界面 `RoomScene`。主菜单 `StartScene` 本就走 `fitInView`,不受影响。
- 紧凑皮肤(`compact*`)无 `maximumSceneSize`,行为不变。
- 默认皮肤的 `maximumSceneSize` 不触发任何皮肤切换 —— `adjustItems` 的换肤逻辑已被改为始终保持默认皮肤,该字段仅供本方案的放大判断使用。

## 验证

- 构建 x64 Debug(`.\build-and-deploy.ps1`)。
- 在 4K / 高分屏窗口最大化下开一局:UI 应放大铺满窗口,中央无大片空白,四周无黑边。
- 把窗口缩到小于 1130×650:仍能等比缩小铺满(原有行为不回归)。
- 把窗口拖成很扁 / 很窄的极端宽高比:布局不被压扁、不裁切(下限优先生效)。
- 10 人局(国战 / 大型模式)同样铺满。
