# 文字按钮改用矢量绘制(反选 / 整理手牌 / 托管 等)

日期:2026-05-16
分支:`worktree-highdpi-ui-scaling`
前置:本设计承接「高分屏文字超采样」与「文字显示改善」—— 那两份设计稿把
`2026-05-16-text-display-improvement-design.md` 里「按钮文字(托管/反选/整理手牌)」
明确列为 Phase 2 遗留项。本设计补这个坑。

## 背景

对局界面里有一类小按钮 —— 手牌区上方的「反选」「整理手牌」「询问无懈可击」
「设伏」「忍堆」,以及出牌区的「托管」 —— 它们目前是**纯图片素材**:每个按钮
4 张状态 PNG(`normal` / `hover` / `down` / `disabled`),**边框、底色、文字
全部烤进 PNG**。

整体等比放大铺满高分屏后,这些 PNG 被 `fitInView` 放大约 2~3 倍,边框和文字一起
变模糊 —— 一张定分辨率位图被放大,必然糊。

与「武将名/手牌数」那类文字不同,这些按钮的文字没有独立的字体渲染路径可走;
要让它们清晰,只能把整个按钮(框 + 字)改成**矢量绘制**:绘制直接落在场景画笔上,
经 `fitInView` 缩放时按最终设备尺寸重新栅格化,天然清晰。

## 现状:按钮如何工作

`QSanButton`(`src/ui/qsanbutton.{h,cpp}`)是这些按钮的基类:

- 构造 `QSanButton(groupName, buttonName, parent)` 时,用
  `G_ROOM_SKIN.getButtonPixmap(group, name, state)` 把 4 张状态 PNG 读进
  `_m_bgPixmap[S_NUM_BUTTON_STATES]`。
- `setSize()` 从 `_m_bgPixmap[0]` 取尺寸,并用 PNG 的 alpha mask 缩放出命中区
  `_m_mask`(点击只在不透明像素内生效)。
- `paint()` 就一句 `painter->drawPixmap(0, 0, _m_bgPixmap[_m_state])`。
- `redraw()` 换肤时重新读 PNG。

涉及的按钮(共 6 个):

| 按钮 | 构造 | 文件:行 | 样式 |
|---|---|---|---|
| 反选 | `QSanButton("handcard","reverse-selection")` | `dashboard.cpp:559` | 深色圆角矩形 |
| 整理手牌 | `QSanButton("handcard","sort")` | `dashboard.cpp:560` | 深色圆角矩形 |
| 询问无懈可击 | `QSanButton("handcard","nullification")` | `dashboard.cpp:561` | 深色圆角矩形,TOGGLE |
| 设伏 | `QSanButton("handcard","shefu")` | `dashboard.cpp:563` | 深色圆角矩形 |
| 忍堆 | `QSanButton("handcard","ren_pile")` | `dashboard.cpp:564` | 深色圆角矩形(当前缺 PNG) |
| 托管 | `QSanButton("platter","trust")` | `roomscene.cpp:776` | 圆形橙色,TOGGLE |

handcard 五个按钮的布局是**代码排版**(`dashboard.cpp:566-575`):从
`m_leftWidth` 起,按各自 `boundingRect()` 宽度依次右移堆叠 —— 即按钮宽度由
自身尺寸决定。托管按钮走布局 JSON 的固定矩形 `m_trustButtonArea`
(`setRect`,`roomscene.cpp:778`)。

现有 PNG 实测尺寸:handcard 按钮高均 26px,宽随字数(反选 58、整理手牌 78、
询问无懈可击 131、设伏 58);托管 31×31 圆形。`ren_pile` 在资源目录里**没有
对应 PNG 文件夹** —— 现状是个隐藏的坏按钮,改造后顺带补全。

`getButtonPixmap` 等图片管线还服务大量别的按钮(技能按钮、确定/取消、卡牌容器
关闭按钮等),本设计**不动**它们。

## 方案:新增 `QSanTextButton` 子类,矢量重绘这 6 个按钮

### 为什么是新子类

考虑过三条路:

1. **新建 `QSanTextButton : QSanButton` 子类**(本方案)—— 只重写绘制与尺寸,
   基类仅把 `setSize`/`redraw` 补上 `virtual`(行为不变),所有仍用 PNG 的按钮
   零改动,职责隔离干净。
2. 给 `QSanButton` 加「文字模式」开关,`paint()` 内分支 —— 少一个文件,但把
   「图片按钮」与「矢量按钮」两种职责塞进同一个类,后续易乱。
3. 仍走 PNG 管线,启动时把按钮画进 pixmap —— 本质仍是「定尺寸位图被放大」,
   不叠超采样照样糊,没真正做到矢量绘制。排除。

选方案 1。

### 新类 `QSanTextButton`

新增到 `src/ui/qsanbutton.{h,cpp}`,`public QSanButton`。

**主题(theme)**:只两种,硬编码,不做通用换肤系统(YAGNI):

- `DarkPlate` —— 深色圆角矩形(handcard 五个按钮)。
- `RoundOrange` —— 圆形橙色(托管按钮)。

**构造**:`QSanTextButton(const QString &label, Theme theme, QGraphicsItem *parent)`

- 保存 `label`(显示文字)与 `theme`。
- `_m_bgPixmap` 留空(4 个 null pixmap),由重写的 `paint()` 接管,永不绘制它们。
- 按主题算默认尺寸并调 `setSize()`:
  - `DarkPlate`:高 26px;宽 = `QFontMetrics` 量出的文字宽 + 左右内边距(预留
    `2 * 8px`,验证阶段微调)。即原本靠 PNG 尺寸,现改为按文字算 —— 各语言文本
    长度不同也能自适应。
  - `RoundOrange`:31×31 方形(实际画成内切圆)。
- 调用方仍可事后用 `setSize()` / `setRect()` 覆盖(托管按钮即如此 —— 它的尺寸
  以布局 JSON 的 `m_trustButtonArea` 为准)。

**重写 `setSize(QSize)`**:基类版本里有 `Q_ASSERT(!_m_bgPixmap[0].isNull())`,
对矢量按钮必然触发。重写为:只设 `_m_size`,并按主题构造命中区 `_m_mask` ——
`DarkPlate` 用矩形 `QRegion(0,0,w,h)`,`RoundOrange` 用椭圆
`QRegion(0,0,w,h, QRegion::Ellipse)`。不碰 `_m_bgPixmap`。基类的命中检测
(`insideButton` / hover / press 全部走 `_m_mask`)因此原样可用,无需再改。
注:基类 `setSize`、`redraw` 当前非虚函数,需补 `virtual` —— `setRect()` 内部
调 `setSize()`,只有虚分发才能进子类版本。补 `virtual` 对现有调用方行为零影响。

**重写 `paint(QPainter*, ...)`**:按 `theme` + 当前 `_m_state` 矢量绘制。
开 `QPainter::Antialiasing`。

- `DarkPlate`:
  - `drawRoundedRect` 圆角矩形(圆角半径约 4px),深色填充 + 细描边。
  - `up` / `hover` / `down` / `disabled` 四态的填充色、描边色、文字色各一组 ——
    取值从现有 PNG **取样**,尽量贴原观感(`hover` 文字提亮,`down` 略下陷/变色,
    `disabled` 整体压暗)。具体色值由实现计划列出,验证阶段微调。
  - `drawText` 居中绘制 `label`。
- `RoundOrange`:
  - `drawEllipse` 内切圆,橙色径向渐变(`QRadialGradient`)+ 描边,模拟凸起感;
    `down` 时渐变压暗、模拟按下。
  - `drawText` 居中绘制 `label`。

文字字体随本 PR 已统一的 UI 字体方向,用**微软雅黑**(加粗),字号按按钮高度
取(`DarkPlate` 约 12px,验证阶段微调)。`paint()` 直接画在场景画笔上,文字与
图形都是矢量图元,经 `fitInView` 缩放按最终尺寸重栅格化 —— 清晰由此保证。

**重写 `redraw()`**:换肤回调。矢量按钮无 PNG 素材可重载,重写为空实现
(或保留按当前 `label` 重算尺寸的能力,实现计划定)。

### 接入改动

**`dashboard.cpp:559-564`** —— 五处 `new QSanButton("handcard", ...)` 换成
`new QSanTextButton(label, QSanTextButton::DarkPlate, this)`:

| 成员 | label(译文) |
|---|---|
| `m_btnReverseSelection` | 反选 |
| `m_btnSortHandcard` | 整理手牌 |
| `m_btnNoNullification` | 询问无懈可击 |
| `m_btnShefu` | 设伏 |
| `m_btnRenPile` | 忍堆 |

`m_btnNoNullification` 仍 `setStyle(S_STYLE_TOGGLE)`;`566-584` 那段按
`boundingRect()` 堆叠的布局代码、各 `connect` 全部不变 —— `QSanTextButton` 的
`boundingRect()` 走基类(返回 `_m_size`),宽度照样可被布局读到。

**`roomscene.cpp:776`** —— `trust_button` 换成
`new QSanTextButton(label「托管」, QSanTextButton::RoundOrange, widget)`;
`setStyle(S_STYLE_TOGGLE)`、`setRect(m_trustButtonArea)`、各 `connect` 不变。
（`tr()` 的源串用英文键还是中文,与现有 `.ts` 约定保持一致,由实现计划定。)

**按钮文字**:这 6 个按钮文字原先烤在 PNG 里,代码中没有对应字符串。改造后由
调用方把中文标签直接传给 `QSanTextButton` 构造函数。用 `tr("反选")` 这类**中文串
作源串**的写法:`builds/sanguosha.ts` 里无对应条目时 `tr()` 原样返回源串,即显示
该中文 —— **无需改 `.ts`**(`mainwindowserverlist.cpp` 已有此用法,UTF-8 源文件、
MinGW 编译均无碍)。原 PNG 本就只有中文、无可译性,此处不损失任何东西;`tr()` 的
壳也为日后真要做翻译留了口。成员变量的标识符不变。

### 旧素材处置

改完后 `image/system/button/handcard/*` 与 `image/system/button/platter/trust/*`
下的 PNG 不再被任何代码引用。**保留不删** —— 删它们要动 modded 部署目录,且
留着便于回退,无引用的素材不占运行成本。`getButtonPixmap` / `getButtonPixmapPath`
等函数其它按钮仍在用,不动。

## 布局与行为不变保证

- handcard 五按钮:逻辑高度仍 26px,宽度由文字算出(与原 PNG 接近,略有出入);
  它们处在手牌区上方一段空区域、按宽度顺次堆叠,宽度小幅变化不影响其它组件。
- 托管按钮:尺寸完全由布局 JSON 的 `m_trustButtonArea` 决定,与改动前逐像素一致。
- 四种状态(up/hover/down/disabled)、TOGGLE 行为、点击区域、各信号槽连接均不变 ——
  改的只是「按钮长什么样、怎么画出来」。

## 不在本期范围

- 确定 / 取消 / 弃牌(`platter` 组)等装饰性卷轴造型按钮:它们是带美术花纹的
  异形按钮,不属「文字 + 框」这类,矢量复现代价高,保持 PNG。
- 技能按钮(`QSanInvokeSkillButton`)、卡牌容器关闭按钮等其它 PNG 按钮:不动。
- 美术位图素材本身的清晰度(技能按钮底纹等):仍由用户另行用 ComfyUI 超分解决,
  与本设计解耦。

## 影响范围与风险

- 新增:`QSanTextButton` 类(`qsanbutton.{h,cpp}`),约一个 `paint()` +
  一个 `setSize()` + 构造。
- 改动:`dashboard.cpp` 5 行替换、`roomscene.cpp` 1 行替换;基类 `QSanButton` 的
  `setSize`/`redraw` 补 `virtual`(行为不变,为子类多态铺路)。图片管线、布局数据、
  `.ts` 翻译文件均不动。
- 风险点:四态色值取样若不准,按钮观感会与原先有偏差 —— 靠验证阶段肉眼比对、
  微调色值收敛。圆角半径、内边距、字号同样验证期微调。
- 风险点:`QSanTextButton` 不重写 `boundingRect()`(用基类),须确保构造时
  `setSize()` 已正确设好 `_m_size`,否则布局堆叠读到 0 宽。实现计划在构造末尾
  显式 `setSize`。

## 验证

项目无自动化测试,「按钮是否清晰、四态是否正常、布局是否错位」是渲染观感,
只能靠构建通过 + 肉眼确认。

- 构建 x64 Release,部署。
- 2560×1440 屏最大化开一局,逐项确认:
  - 反选、整理手牌、托管 —— 由模糊变锐利,文字边框都清晰。
  - 鼠标悬停 / 按下 / 禁用三态切换正常,与原观感接近。
  - 询问无懈可击、托管的 TOGGLE 行为(按下保持)正常。
  - 设伏 / 忍堆在对应武将出场时显示正常(忍堆原先缺素材,现应正常显示)。
  - 按钮位置、点击区域与改动前一致,无错位、无重叠。
- 缩小窗口:按钮不劣化,布局正常。
