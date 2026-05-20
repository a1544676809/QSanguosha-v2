# 文字显示改善:UI 字体改用微软雅黑 + Phase 2 文字清晰化

日期:2026-05-16
分支:`worktree-highdpi-ui-scaling`
前置:Phase 1「高分屏文字超采样」已完成。

> **实施修订(2026-05-16)**:Part A 原设计为「打包思源黑体随游戏分发」,实现时改用 Windows 系统自带的**微软雅黑(msyh)** —— 省去随游戏多带数 MB 字体文件与 OFL 许可证管理,代价是字体不可随游戏重分发、非 Windows 平台无此字体(对面向 Windows 的三国杀可接受)。下文 Part A 已按微软雅黑方案改写。此外字体切换范围实现时从「8 个皮肤 JSON 的对局内文字」扩展到了右侧日志框、计时器、各对话框等剩余 UI 文字。

## 背景

高分屏整体放大后,Phase 1 已让经 `paintText(QGraphicsPixmapItem*)` 渲染的文字(武将名、手牌数、屏幕名、头像上的技能名等)变清晰。

仍有两个遗留问题:

1. **另一条文字路径仍模糊** —— 经 `paintText(QPainter*)` 渲染、文字直接画在「组件自有位图/画笔」上的文字(dashboard 技能按钮名、卡牌打出/使用描述、装备点数、血量数字、在线状态、场景提示)没被 Phase 1 覆盖,放大后仍糊。
2. **字体观感** —— 部分 UI 正文用宋体/黑体/Arial 渲染,小字在屏幕上不够清爽。

本设计解决这两点,分两部分:A 切换字体,B 把剩余 6 处文字超采样。两部分相互独立,合并为一份 spec 与一份实现计划。

---

## Part A:字体切换 —— 微软雅黑

### 现状:字体系统如何工作

皮肤布局 JSON(`skins/*default*.layout.json`)里每个字体项的第一个元素是字体名,例如 `"cardFootnoteFont": ["SimSun", ...]`。

`skin-bank.cpp` 的 `tryParse` 拿这个名字交给 `QSanFreeTypeFont::loadFont` → `resolveFont`(`ui-utils.cpp`):

- 若该字符串本身是个存在的文件路径,直接用;
- 否则按 `<名字>.ttf`、`<名字>.ttc` 在「系统字体目录 → 当前目录 → `./font`」依次查找。

游戏目前已在 `font/` 目录打包 `simsun.ttf`(宋体)、`simkai.ttf`(楷体)、`simli.ttf`(隶书)、`wenq.ttf`(方正隶变)、`DroidSansFallback.ttf`。文字最终由 FreeType 用**单个** face 栅格化 —— 没有缺字回退链。

### 方案:UI 正文改用系统自带的微软雅黑

- **不打包字体文件**:UI 正文字体名直接指向 `msyh`(微软雅黑)。微软雅黑是 Windows 系统字体,`resolveFont` 按裸名即可在系统字体目录命中,无需把字体文件放进 `font/`,也不涉及字体许可证。
  - 取舍:原设计选思源黑体,是因其 SIL OFL 协议允许随游戏分发、且跨平台。改用微软雅黑是为省去数 MB 字体文件与许可证管理 —— 三国杀面向 Windows,Win10/11 默认带微软雅黑,实际可用性无差别;非 Windows 平台才会无此字体。
- **切换字体名**:改全部 8 个皮肤 JSON —— default 系列(`defaultSkin`、`defaultSkinAlt`、`fulldefaultSkin`、`fulldefaultSkinAlt`)与 compact 系列(`compactSkin`、`compactSkinAlt`、`fullcompactSkin`、`fullcompactSkinAlt`)。把下列 UI 正文类字体项的字体名改为 `msyh`。每个键在一个 JSON 内可能出现多次(common / photo / dashboard / wide-narrow 等多套布局),需全部覆盖;不同皮肤里同一键现用字体不一(SimSun / SimHei / Arial / DroidSansFallback),一律改指微软雅黑。
- **右侧日志框等剩余文字**:对局右侧日志框、聊天框是 `QTextEdit`,字体由 `Config.UIFont`(`settings.cpp`)决定,一并改为微软雅黑并调小字号配合高分屏;摸牌堆信息、计时器、各对话框文字同样统一为微软雅黑。
- **清理废弃字体文件**:切换后 `SimSun` 不再被任何皮肤引用,`font/simsun.ttf` 删除;`font/wenq.ttf`(方正隶变)经核实当前已无任何皮肤或代码引用,是遗留死文件,一并删除。保留 `simli.ttf`(隶书,武将名/技能名 + `DefaultFontPath`)、`simkai.ttf`(楷体,技能按钮)、`DroidSansFallback.ttf`(代码中 `QFont` 仍引用)。仓库与运行时部署目录两边同步删。

#### 切换为微软雅黑的字体

| JSON 键 | 现字体 | 用途 |
|---|---|---|
| `cardFootnoteFont` | SimSun 宋体 | 卡牌"打出/使用"描述、应变注记 |
| `promptInfoFont` | SimHei 黑体 | 场景提示信息 |
| `magatamaFont`(6 项,对应 `m_hpFont`) | — | 勾玉区血量数字 |
| `equipPointFontBlack` / `equipPointFontRed` / `equipPointFont` | Arial | 装备栏点数 |
| `handCardFont` | Arial | 手牌数 |
| `screenNameFont` | SimSun 宋体 | 玩家昵称 |
| `onlineStatusFont` | SimSun 宋体 | 头像在线状态/"托管"等 |

#### 保留原字体(不切换)

| JSON 键 | 字体 | 原因 |
|---|---|---|
| `avatarNameFont` / `smallAvatarNameFont` | SimLi 隶书 | 武将名 —— 三国杀标志性风格 |
| `skillNameFont` | SimLi 隶书 | 头像上的技能名 |
| `extraSkillFont` | SimLi 隶书 | 额外技能名 |
| `textFont`(对应 `m_skillTextFonts`) | simkai 楷体 | dashboard 技能按钮上的技能名 |

注:经核实,dashboard 右下角技能按钮文字用的是 `textFont`(楷体),并非隶书;隶书是头像上的 `skillNameFont`。两者都属"技能名",均保留装饰字体不换。

卡牌牌面的点数/花色是皮肤位图素材(非字体渲染),不在字体切换范围。

- **不做缺字回退**:微软雅黑覆盖完整简体中文字符集(GB18030),三国杀的武将名/技能名/描述它全有,回退几乎永不触发。真做 per-glyph 回退需改 `paintQString` 渲染代码,本期不做;若日后发现具体缺字再单独处理。

字体项里的字号、字重、间距、阴影等参数保持不变;切换后若小字观感需要,字号在验证阶段微调。

---

## Part B:Phase 2 —— 6 处文字超采样清晰化

### 原理(承接 Phase 1)

Phase 1 把文字渲进「S 倍分辨率的高清缓冲」、给 pixmap 标 `devicePixelRatio = S`,逻辑尺寸不变、内部像素 S 倍,整体放大后依然清晰。S 由 `getUITextSupersample()` 按屏幕分辨率给出([1,3])。

Phase 1 只改了 `paintText(QGraphicsPixmapItem*)`。Phase 2 处理另一条路径 `paintText(QPainter*)` 的 6 处消费点。

### 共用函数

在 `skin-bank` 为字体类新增一个共用函数:给定逻辑尺寸、对齐、文本,返回一张**透明、内部 S 倍像素、已标 `devicePixelRatio = S`** 的 pixmap,文字按 S 倍字号渲染其中。普通字体与阴影字体各一版(阴影字体的阴影半径同步 ×S)。函数签名细节由实现计划定。

S=1 时退化为现状,零行为变化。

### 6 处消费点

经 `paintText(QPainter*)` 的全部 6 处,按渲染方式分两类:

**类别一 —— 文字烤进「缓存位图/图像」,之后再整体绘制**

| 位置 | 文件 | 缓存目标 | 内容 |
|---|---|---|---|
| 技能按钮 | `qsanbutton.cpp` `QSanInvokeSkillButton::_repaint` | `_m_bgPixmap[i]`(4 个状态) | 技能名 |
| 卡牌描述 | `carditem.cpp` `setFootnote` / `setYingbiannote` | `_m_footnoteImage` / `_m_yingbiannoteImage`(QImage) | 打出/使用描述、应变注记 |
| 装备图标 | `generic-cardcontainer-ui.cpp` `_getEquipPixmap` | 局部 `equipIcon`(QPixmap,返回值) | 装备点数 |
| 在线状态 | `photo.cpp` `refresh` | 局部 `image`(QImage)→ pixmap | 在线状态文字 |

改法:把缓存目标重建为 S 倍尺寸 —— 美术底图按 S 倍放大铺入(用 `SmoothPixmapTransform`,放大后偏软,可接受),文字经共用函数按 S 倍渲染并合成。pixmap 标 `devicePixelRatio = S` / QImage 直接放大像素,使其逻辑尺寸与改动前一致。
需逐处审查「该缓存位图尺寸被谁消费」,把按 `.size()` 取尺寸的地方改为取设备无关尺寸(除以 S),保证组件大小、点击区不变。例如技能按钮的 `setSize(_m_bgPixmap[0].size())`。

**类别二 —— 组件 `paint()` 实时绘制时,文字直接画在场景画笔上**

| 位置 | 文件 | 内容 |
|---|---|---|
| 血量数字 | `magatamas-item.cpp` `paint` | HP / 最大 HP 数字 |
| 场景提示 | `roomscene.cpp` `PromptInfoItem::paint` | 提示信息文字 |

改法:用共用函数把文字渲成 S 倍 DPR 高清 pixmap,再 `painter->drawPixmap(逻辑位置, 该pixmap)`。组件 `paint()` 直接画在场景画笔上、最终在屏幕分辨率栅格化,S 倍 pixmap 因此保持清晰。

### 布局不变保证

两类改法都满足:文字图块/组件的**逻辑尺寸、位置、点击区域与改动前逐像素一致** —— 仅内部像素变 S 倍。布局数据(皮肤 JSON 的区域坐标)、消费方代码均不改坐标。

---

## 不在本期范围

- 美术位图素材本身的清晰度(技能按钮底纹、卡牌底图、勾玉图标等低分辨率素材):放大后仍偏软。用户将另行用 ComfyUI 超分素材解决,与本设计解耦。
- 缺字回退渲染(per-glyph fallback):见 Part A 说明,本期不做。
- `Engine::~Engine` → `lua_close` 关闭时的 double-delete 崩溃:已有 bug,与本设计无关,不处理。

## 影响范围与风险

- **Part A**:改 8 个皮肤 JSON 的字体名 + 删除 2 个废弃字体文件(`simsun.ttf`、`wenq.ttf`);另把右侧日志框/对话框文字字体(`settings.cpp` 的 `UIFont`)改为微软雅黑。不打包新字体文件,不涉及字体许可证。仓库与运行时部署目录的皮肤/字体文件需同步。
- **Part B**:`skin-bank` 新增共用函数;6 个文件各自小改(`qsanbutton.cpp`、`carditem.cpp`、`generic-cardcontainer-ui.cpp`、`magatamas-item.cpp`、`photo.cpp`、`roomscene.cpp`)。布局数据、坐标不动。
- 内存:文字/缓存图块面积 ×S²(S≤3),单块都很小,总量可忽略。
- 风险点:类别一的「缓存位图尺寸被消费」审查若有遗漏,会导致对应组件尺寸错位 —— 实现计划逐处列明,验证阶段肉眼核对。

## 验证

项目无自动化测试,「文字是否清晰、字体是否正确、布局是否错位」是渲染观感,只能靠构建通过 + 肉眼确认。

- 构建 x64 Debug,部署。
- 2560×1440 屏最大化开一局,逐项确认:
  - 技能按钮名、卡牌打出/使用描述、装备点数、血量数字、在线状态、场景提示 —— 由模糊变锐利。
  - 上述 UI 正文显示为微软雅黑;武将名、技能名仍为隶书/楷体。
  - 布局、对齐、点击区域与改动前一致,无错位、无重叠。
- 缩小窗口:文字不劣化,布局正常。
