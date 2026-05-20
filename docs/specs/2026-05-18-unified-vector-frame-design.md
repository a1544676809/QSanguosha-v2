# 游戏内「框」统一矢量绘制设计稿

日期:2026-05-18
分支:`worktree-highdpi-ui-scaling`

## 背景与问题

游戏里有一批「框」—— 观星框、五谷丰登框、1v1 对方/本方武将列、1v1·3v3 选将盘,以及通用的
场景内窗口 `Window`(撑起对局提示框、拼点框、6 个主菜单弹窗)。它们的边框、面板、标题栏、
卡槽占位全部画死在位图里(`guanxing-box*.png`、`card-container.png`、`1v1/*.png`、`tip.png`、
`about.png`、`pindian.png` 等)。

这些位图在 4K / 高分屏 / 远程桌面下会糊成马赛克。本分支(highdpi-ui-scaling)已陆续把身份牌、
文字按钮等改为矢量绘制,这批「框」是同一类问题的剩余部分。

之前为观星框生成过 `@2x` 高清位图作为过渡,但位图方案治标不治本(仍有固定分辨率上限、
每种尺寸要单独出图)。本设计改为彻底矢量化。

## 目标

- 把上述所有「框」的外壳(边框 + 面板 + 标题栏 + 空卡槽占位)改为 QPainter 矢量绘制,
  任何分辨率下都清晰。
- 所有框共用同一套边框规格,观感强制一致。
- 观星框的 4 张固定尺寸位图(3/5/7/9 张牌各一张)合并为一个按牌数自适应的框。

## 非目标

- 不改各框内部的内容布局(卡槽怎么排、武将格怎么放)—— 各框差异大,只统一外壳。
- 不动气泡聊天框 `BubbleChatBox`(带尖角、非矩形)、右侧日志 `ClientLogBox`(Qt 文本控件)。
- 不动 `src/dialog/` 下的真·Qt 对话框(连接 / 配置 / 武将一览 / 作弊调试框)—— 它们是
  操作系统级 widget,样式走 QSS,不属于「矢量画框」范畴。
- 不动鸣谢页:它虽是 `Window` 类,但背景是一整幅鸣谢插画(`acknowledgement.png`),
  不是边框,保留原位图行为。

## 视觉风格

边框采用「简约描金双线」风格(经可视化伴侣三方案对比后选定):

- **面板**:深灰竖向渐变(上略亮、下略暗),内侧一圈极淡高光描边。
- **边框**:外圈细金线 → 一道深色凹槽 → 内圈细金线。
- **四角**:L 形金角标。
- **标题栏**(可选):顶部一条深色横条 + 居中金色标题字 + 下沿一条金线;无标题的框不画。
- **空卡槽占位**:深色圆角格 + 居中灰字标签(如「置于顶部的牌」)。

## 改造范围

| 框 | 代码 | 现状位图 | 标题 |
|---|---|---|---|
| 观星框 | `GuanxingBox`(`cardcontainer.{h,cpp}`) | `guanxing-box{,3,7,9}.png` | 请拖动排列卡牌 |
| 五谷丰登框 | `CardContainer`(`cardcontainer.{h,cpp}`) | `card-container.png`(560×346) | 无 |
| 1v1 对方/本方武将 | `KOFOrderBox`(`roomscene.{h,cpp}`) | `1v1/enemy.png`、`self.png`(143×230) | 对方武将 / 本方武将 |
| 1v1·3v3 选将盘 | `selector_box`(`roomscene.cpp` 内裸用) | `1v1/select{,2}.png`、`arrange{,2}.png`、`3v3/select-{warm,cool}.png` | 选择武将 / 分配武将 |
| 通用窗口 | `Window`(`window.{h,cpp}`) | `tip.png`、`about.png`、`pindian.png` | 各窗口自带 |

## 架构

### 新模块:`src/ui/qsan-frame.{h,cpp}`

无状态的「画框」工具,`namespace QSanFrame`,提供:

1. **统一规格常量** —— B 风格边框尺寸:边框带厚度、标题栏高度、内边距、圆角半径、
   角标长度、配色。所有框引用这一套。
2. **`paintFrame(QPainter*, const QRectF &outer, const QString &title = QString())`** ——
   在 `outer` 矩形内画出:深色面板 + 描金双线 + 四角金标 + 可选标题栏。
3. **`paintSlot(QPainter*, const QRectF &slot, const QString &label = QString())`** ——
   画一个深色圆角占位格 + 可选居中灰字标签。
4. **`contentMargins(bool hasTitle) -> QMarginsF`** —— 返回外框到内容区的内缩量
   (边框带 + 内边距,有标题再加标题栏高度),供各框定位内部子项。

### 新部件:`QSanFrameItem`(`qsan-frame.{h,cpp}`)

`class QSanFrameItem : public QSanSelectableItem` —— 一个「会自己画 B 风格边框的方块」。
- 构造时给定外框尺寸 + 可选标题,不加载位图。
- 复用 `QSanSelectableItem` 的 `boundingRect` 与「中心为原点」机制。
- 重写 `paint()` 调用 `QSanFrame::paintFrame`。
- 提供改尺寸的接口(供选将盘在 1v1/3v3 之间切换布局时复用)。
- 专供「本身只是一张框背景图」的场景(选将盘),给散用的框一个承载体。

### 各框接入

继承自有类、本就有绘制逻辑的三个框,直接在自己的 `paint()` 里调 `QSanFrame::paintFrame`,
不动继承结构:

- **`GuanxingBox`**:删除 `GuanxingXBox`,4 框合并为 1。框宽按牌数(`card_ids.length()`)
  算出;布局常量由 `QSanFrame` 规格推导;每次 `doGuanxing` 重设尺寸与「居中」变换。
  `roomscene` 侧:`guanxing_box{3,7,9}` 与 `guanxing_x_box` 合并为单个 `guanxing_box`,
  初始化、布局定位、3 处状态机调用点(`reply`/`clear`)随之简化。
- **`CardContainer`**:`paint()` 改调 `QSanFrame::paintFrame`(无标题),不再加载
  `card-container.png`;外框尺寸沿用 560×346;关闭按钮位置保留。
- **`KOFOrderBox`**:基类是 `QGraphicsPixmapItem`,改为重写 `paint()` 与 `boundingRect()`,
  不再 `setPixmap`;标题按 `self` 取「本方武将 / 对方武将」;3 个武将格位置不变。

只是「一张框背景图」的选将盘,把背景图换成 `QSanFrameItem`:

- **选将盘**:`fillGenerals1v1` / `fillGenerals3v3` / 排列分支里的
  `new QSanSelectableItem(path, true)` 换成 `new QSanFrameItem(size, title)`;
  `selector_box` 字段类型由 `QSanSelectableItem*` 改为 `QSanFrameItem*`
  (`QSanFrameItem` 继承自前者,`hide/setPos/setZValue/setFlag/removeItem/delete` 等
  既有调用不受影响);原先 `selector_box->load(path)` 切换位图处改为切换尺寸。

`Window` 类:

- **`Window`**:不传美术图 path 时走矢量框 —— `paint()` 改调 `QSanFrame::paintFrame`,
  标题由框统一画,原单独的 `titleItem` 文本项取消(避免与框标题重叠);通用背景的
  九宫格机制(`buildBackground`/`outimg`/`bg`)对矢量路径不再需要。`resizeContent`
  仍可用(改尺寸后重画矢量框)。
- 传了美术图 path 的(鸣谢页 `acknowledgement.png`)保留原位图行为。
- 拼点框 `pindian_box` 改为不传 path,走矢量框。

## 风险与注意点

- 观星框合并会改动 `roomscene` 的初始化、布局定位、状态机 3 处调用点;自适应尺寸要求
  每次弹出都重设「居中」变换(`boundingRect` 随牌数变化)。
- `selector_box` 字段类型变更,`roomscene.cpp` 中 5 处使用点需逐一核对(创建、切换、
  两处清理、子项 parent)。
- `Window` 改造影响面广:提示框在对局中常驻、6 个主菜单弹窗复用同一类;标题改由框
  自画后,要确认标题不与内容重叠、弹出缩放动画原点仍正确。
- `KOFOrderBox` 基类 `QGraphicsPixmapItem` 改为自绘,需确认 `killPlayer` 里往 avatar
  叠死亡图标等既有逻辑不受影响。
- 旧位图均为二进制资源、不在 git 内;代码停止加载即可。部署目录里的旧 png(含此前为
  观星框生成的 `@2x`)将成为死文件,可后续清理,不影响运行。

## 验证方式

UI 无自动化测试,沿用项目惯例:每改完一个框即「构建 + 部署 + 实机 RDP 确认」,
确认无误后再提交该步。

## 实施顺序

分步推进,每步独立验证:

1. `qsan-frame` 模块 + `QSanFrameItem`(地基)
2. 观星框(4 框合并;最独立,连地基一起先验)
3. 1v1 对方/本方武将
4. 五谷丰登框
5. 选将盘(1v1 + 3v3)
6. `Window` 类(提示框 + 拼点框 + 6 个弹窗)
