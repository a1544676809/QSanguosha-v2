# 右侧信息栏文字清晰度优化设计稿

日期:2026-05-20
分支:worktree-highdpi-ui-scaling

## 问题

右侧信息栏的日志面板字体有明显锯齿感。聊天记录框、聊天输入框结构相同,有同样毛病。

### 根因

日志面板 `ClientLogBox` 是一个真正的 `QTextEdit` 控件,通过 `QGraphicsProxyWidget`
嵌入游戏场景,且背景透明。整个游戏画面的工作方式是「在一个缩小的场景里搭好,再用
`fitInView` 等比放大铺满窗口」(高分屏适配)。

文字进入这条放大流程有两种方式,清晰度天差地别:

- **直接用 `QPainter::drawText` 绘制的文字**(武将名、血量、「摸牌堆」计数等):
  放大变换作用时,Qt 按**最终目标尺寸重新光栅化字形** → 抗锯齿按最终边缘计算 → 清晰。
- **嵌入 `QGraphicsProxyWidget` 的透明文本控件**(日志/聊天):透明 + 被缩放的代理
  控件,Qt 先把控件按**它自身的逻辑像素分辨率**渲染到一张离屏图,再把整张离屏图
  放大贴上去。被放大的是**已经光栅化死的像素**,矢量轮廓信息在光栅化那一刻已丢失
  → 边缘被拉伸 → 锯齿。

即:别处的字是「先放大再写字」,日志/聊天面板是「先写字再放大」,后者必然产生锯齿。

### 缩放链

- `sceneScale ≤ 1`:场景按缩小尺寸搭建;视图 `fitInView` 整体放大 `colMag = 1/sceneScale` 倍。
- 右侧信息栏额外把放大封顶在 1.5x:`colK = colMag>1.5 ? 1.5/colMag : 1.0`,
  各控件 `setScale(colK)`、尺寸设成 `占位/colK`。
- 净结果:嵌入控件的逻辑像素在屏幕上被放大 `colVisMag = colK·colMag = min(colMag, 1.5)` 倍。
  文字就是在这一步被位图拉伸出锯齿。

## 目标

让 `log_box`、`chat_box`、`chat_edit` 三个嵌入控件按**屏幕真实分辨率**光栅化文字,
使其文字清晰度与游戏内其他文字一致。占位尺寸、文字视觉大小、滚动/换行/自适应等
现有行为全部保持不变。

`chat_widget`(发送/表情按钮)是自绘图元、本就清晰,不在改动范围内。

## 方案 A:三个量同步换算

让代理控件的「逻辑像素」与「屏幕像素」一一对应,文字便直接在最终尺寸上光栅化。

对 `log_box / chat_box / chat_edit` 三个控件:

| 项 | 现状 | 改为 | 作用 |
|----|------|------|------|
| 代理 `setScale` | `colK` | `sceneScale` | 让控件逻辑像素 ↔ 屏幕像素 1:1 |
| 控件 `resize` | `占位 / colK` | `占位 / sceneScale` | 控件按屏幕真实像素数渲染 |
| 控件字体 | 构造时一次性设定、固定 | 基准字号 × `colVisMag`,随窗口缩放动态更新 | 屏幕上字的视觉大小不变 |

### 推导

设某控件在场景坐标里应占的矩形为 `F`(占位,本设计不改变它)。

- 现状:控件逻辑尺寸 `F/colK`,`setScale(colK)` → 场景占位 `(F/colK)·colK = F` ✓
  屏幕上控件像素 = `F/colK · colK · colMag = F·colMag`,但逻辑像素只有 `F/colK`,
  逻辑像素 : 屏幕像素 = `colK·colMag = colVisMag`(> 1)→ 位图被放大。
- 方案 A:控件逻辑尺寸 `F/sceneScale = F·colMag`,`setScale(sceneScale)`
  → 场景占位 `F·colMag·sceneScale = F` ✓(占位不变)
  逻辑像素 `F·colMag` 与屏幕像素 `F·colMag` 相等 → **1:1,文字直接在屏幕分辨率上光栅化**。

### 字体倍率

控件逻辑尺寸变大后,若字号不变,文字在控件中占比变小,屏幕上会显得变小。为保持
视觉大小不变,字号需乘以 `colVisMag`:

- 现状屏幕文字大小 = `基准字号 · colK · colMag = 基准字号 · colVisMag`
- 方案 A 屏幕文字大小 = `(基准字号·colVisMag) · sceneScale · colMag = 基准字号·colVisMag` ✓

其中 `colVisMag = colK·colMag = min(colMag, 1.5)`。

### 退化校验

`sceneScale == 1`(普通屏、无放大)时:`colMag = 1`、`colK = 1`、`colVisMag = 1`,
三个量分别退化为 `setScale(1)`、`resize(占位)`、`基准字号` —— 与改动前完全一致,
**零行为变化、零回归**。

## 配套:滚动条

`qss/scroll.qss` 中滚动条尺寸是写死的 px(`width: 10px`、`margin: 21px`、
`min-height: 20px`、`height: 20px` 等)。控件渲染分辨率提高后,固定 px 的滚动条
在屏幕上会显得变细。配套处理:把 qss 中的 px 数值按 `colVisMag` 等比放大后再套用,
滚动条视觉大小保持不变。`log_box`、`chat_box` 各有一条竖向滚动条,均需处理。

## 涉及代码

- `src/ui/roomscene.cpp` `adjustItems()`(约 1003–1011 行):
  - 计算 `colVisMag`;
  - `log_box / chat_box / chat_edit` 三控件的 `setScale`、`resize` 改用新换算;
  - 动态套用缩放后的字体与滚动条 qss。
- `src/ui/roomscene.cpp` `setChatBoxVisible()`(约 5482–5496 行):
  聊天框开合时 `log_box` resize 的除数由 `colK`(`m_infoColScale`)改为 `sceneScale`。
- 字体工具:新增一个按倍率缩放 `QFont` 的小工具函数(`pointSizeF` 优先,否则
  `pixelSize`);三控件在创建后各捕获一份「基准字体」存为 `RoomScene` 成员,
  `adjustItems` 中动态套用。
- 滚动条 qss 工具:新增一个把 qss 文本中 `px` 数值按倍率缩放的小工具函数;
  qss 的载入改为可重复套用(随缩放刷新),不再只在构造时载一次。
- `src/ui/clientlogbox.cpp` / `.h` `ClientLogBox`:构造函数现在一次性设字体 +
  载 scroll.qss;小幅重构,使「基准字体」可被 `RoomScene` 取到、scroll.qss
  可被重复套用(例如把字体基准暴露为方法/成员,qss 套用抽成可外部调用的方法)。

## 不变 / 已评估

- 日志行 HTML 里的 `margin:1px 2px` 在屏幕上会从约 1.5px 缩到 1px,差约半个像素、
  肉眼无感,不处理。
- 离屏渲染缓冲面积最多增大约 2.25x(`colMag` 最大约 2,面积按平方),对这么小的
  面板性能影响可忽略。
- 滚动、换行、自适应窗口大小等行为不受影响 —— 场景占位尺寸 `F` 始终不变。
- `chat_widget`(发送/表情按钮)是自绘图元,本就按目标尺寸绘制、已清晰,不改动。
