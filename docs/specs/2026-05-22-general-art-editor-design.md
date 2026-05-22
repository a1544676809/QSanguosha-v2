# 武将编辑器设计稿

- **状态**:Draft
- **作者**:mutoe + Claude
- **日期**:2026-05-22
- **关联**:
  - 头脑风暴归档 → `docs/plans/2026-05-22-general-editor-brainstorm-archive.md`
  - 可视化 mockup → `.superpowers/brainstorm/16436-1779455600/content/`(`editor-v8-contextual-preview.html` / `skill-tab-v2.html` / `template-pool-tab-v7.html`)

---

## 1. 概览

QSanguosha-v2 当前的武将艺术资源散落在多个目录:
- `image/generals/full/`、`image/generals/kof/`、`image/generals/card/`、`image/generals/small/`、`image/generals/tiny/` 等 8 个尺寸预切图
- `image/mark/*.png` 文字标记
- `lang/zh_CN/Package/*.lua` 武将名 + 描述 + 台词
- `image/generals/avatar/` 装备/小框头像

每新增一个武将,作者得手工导出 8 张图、配 mark PNG、改 Lua 翻译表,工作量大且尺寸不一致。本设计稿提出一个统一的「**单原图 + 数据驱动**」方案:每位武将只需 1 张全身原图,所有 UI 槽位的展示形态由 JSON 描述的 crop / 标记 / cardLayout 等生成,新建一个 GUI **武将编辑器**集中管理这些数据,玩家与 DIY 作者可视化编辑后导出可分享的资源包。

## 2. 现状与问题

**现状**(本地 modded 部署目录 `e:\games\QSanguosha-local\`):
- 武将立绘按 8 种尺寸预切,源图丢失后无法重切,皮肤分辨率受限于原始切图
- 文字标记走 `image/mark/@xxx.png`,加新标记必须改 C++ / Lua 引用路径(`src/core/general.cpp:258` 等)
- 武将名/技能名翻译散在十几个 `lang/zh_CN/Package/*.lua` 文件里,无统一编辑入口
- 老的 `src/dialog/cardeditor.cpp` 只管单张卡牌前景合成,不覆盖立绘 + 翻译 + 标记
- ~1800 个 modded 武将多数没标准化的元数据,选将分配时会出现 `engine.cpp:1475` 的 Q_ASSERT 风险(已 clamp 兜底)

**主要问题**:
1. **资源膨胀** —— 同一张原画存了 8 份不同尺寸
2. **改动成本高** —— 加一种新标记或调整 photo 副位置都要碰 C++
3. **编辑门槛高** —— DIY 作者要懂 Lua + 切图 + 改翻译表才能加新将
4. **国际化薄弱** —— 翻译跟数据强耦合,加新语言只能新建 lang 目录复制全套

## 3. 目标与非目标

**目标**:
- 每个武将只维护 1 张全身原图 + 1 个 JSON 数据文件
- 所有 UI 槽位(dashboard / photo / KOF / card / tiny / 装备小头像)由 JSON crop 区域 + 全局公式自动生成
- 文字标记走「模板背景 + 标签文字 + 计数」数据描述,不再有硬编码 PNG 路径
- 立绘上的动态效果(大雾 / 暴怒💢 / 中毒)走 sprite-sheet + JSON 参数
- 提供一个 Qt 编辑器,4 个 tab(武将 / 技能 / 判定区卡牌 / 模板池),所见即所得
- i18n 内嵌每个数据文件,不再依赖外部 lang 文件
- 兼容现有引擎:新系统加载失败时回退老路径,逐步迁移
- Qt5 / Qt6 都能跑,但数据模型为 Qt6 未来扩展(WebM with alpha / QML ShaderEffect)留扩展位

**非目标**(本期不做):
- 不替换 `cardeditor.cpp`,老编辑器保留,只负责 SP 卡牌 / 自定义牌的卡面合成数值字段
- 不重写引擎触发系统(`RoomThread`、`TriggerSkill`)
- 不改协议层(`src/core/protocol.cpp`)
- 不为延时锦囊以外的卡牌(杀/闪/桃)新增"贴脸标记"
- 不强制 ~1800 个 modded 武将立刻迁移(走兜底路径,逐步配置)

## 4. 整体架构

```
┌─────────────────────────────────────────────────────────────┐
│                    GeneralEditor (Qt Widget)                 │
│  ┌─────────┬─────────┬──────────────┬──────────┐            │
│  │ 武将    │ 技能    │ 判定区卡牌    │ 模板池   │  顶级 tab  │
│  └─────────┴─────────┴──────────────┴──────────┘            │
│         ↕                                                    │
│   读写 JSON 数据                                              │
└─────────────────────────────────────────────────────────────┘
                       ↕
┌─────────────────────────────────────────────────────────────┐
│              GeneralMetaRegistry (引擎核心)                   │
│  - 启动时扫描 data/generals/*.json、data/skills/*.json...     │
│  - 内存索引:general_id → meta;skill_id → meta                 │
│  - 提供查询 API 给 ArtRenderer / 标记渲染 / UI                  │
└─────────────────────────────────────────────────────────────┘
                       ↕
┌────────────────────────┬────────────────────────────────────┐
│   ArtRenderer          │   MarkRenderer                     │
│   - 按 crop 公式从原图  │   - counter (外侧)                 │
│     生成 8 种规格 pixmap│   - overlay (立绘内,positions 数组)│
│   - 缓存到 SkinBank    │   - 监听 game state 更新计数        │
└────────────────────────┴────────────────────────────────────┘
                       ↕
                  QGraphicsScene (photo / dashboard / card UI)
```

**3 个新组件**:
- `GeneralEditor`(`src/dialog/general-editor.cpp`):Qt Designer 风格的多 tab 主窗口,基于 QGraphicsScene + Qt Widgets,沿用 `cardeditor.cpp` 的交互模式
- `GeneralMetaRegistry`(`src/core/general-meta.cpp`):启动期加载所有 JSON,提供 const 查询接口
- `ArtRenderer`(`src/ui/art-renderer.cpp`):根据 crop 数据 + 缩放需求,从原图实时切+缓存 QPixmap

**改造点(不新建组件)**:
- `SkinBank::getGeneralPixmap`(`src/ui/skin-bank.cpp:373-383`)新增 fast-path:若 `GeneralMetaRegistry.has(name)`,走 ArtRenderer;否则保留老 fullskin 路径作兜底
- `clientplayer.cpp:272-281`、`generic-cardcontainer-ui.cpp:425-473` 标记渲染替换成走 `MarkRenderer`

## 5. 数据模型

### 5.1 文件布局

```
data/
├── generals/                    # 每位武将一个 JSON
│   ├── caocao.json
│   ├── zhugeliang.json
│   ├── yanliangwenchou.json    # 联合武将,独立 JSON
│   └── ...
├── skills/                      # 每个技能一个 JSON
│   ├── jianxiong.json
│   ├── qixing.json
│   ├── baonu.json
│   └── ...
├── cards/                       # 判定区卡牌(延时锦囊)的标记配置
│   ├── indulgence.json         # 乐不思蜀
│   ├── supply-shortage.json    # 兵粮寸断
│   └── lightning.json          # 闪电
├── templates/                   # 标记模板池
│   ├── mark-backgrounds.json   # A 类背景模板元数据(PNG 走 image/fullskin/marks/)
│   ├── overlays.json           # B 类立绘叠层 sprite sheet 元数据
│   └── fonts.json              # 字体注册表
└── global.json                  # 全局参考框 + 自动定位公式
```

资源 PNG 不入 git(部署目录里):
- `image/fullskin/generals/full/<name>.png` —— 单原图
- `image/fullskin/marks/templates/<id>.png` —— 标记背景模板
- `image/fullskin/marks/overlays/<id>.png` —— 立绘叠层 sprite sheet

### 5.2 `data/generals/<name>.json` —— 武将数据

```json
{
  "id": "zhugeliang",
  "fullArt": "image/fullskin/generals/full/zhugeliang.png",
  "originalSize": [530, 750],
  "isCompound": false,
  "rules": {
    "kingdom": "shu",
    "hp": 3,
    "gender": "male",
    "skills": ["qixing", "kuanggu", "guanxing"]
  },
  "crops": {
    "face": { "cx": 0.34, "cy": 0.21, "size": 0.19 },
    "kof": null,
    "photoSecondary": null,
    "card": null
  },
  "cardLayout": {
    "kingdomIcon": { "x": 0.05, "y": 0.05, "size": 0.12 },
    "hpRow": { "x": 0.88, "y": 0.05, "vertical": true },
    "nameLabel": { "x": 0.5, "y": 0.92, "anchor": "center", "fontId": "general-name" },
    "skillBox": null
  },
  "i18n": {
    "zh_CN": {
      "name": "诸葛亮",
      "title": "卧龙",
      "illustrator": "DH",
      "voice": {
        "death": "悠悠苍天，何薄于我！",
        "win": ["天下大势，浩浩汤汤..."]
      }
    },
    "en_US": { "name": "Zhuge Liang", "title": "Sleeping Dragon" }
  }
}
```

**字段说明**:
- `crops.*` 为 null 时使用 `global.json` 里相对 face 的自动公式;非 null 时按本武将自定义值覆盖
- `crops.face` 是**主锚点**(归一化 0..1),编辑器只让用户直接拖 face,其他 crop 自动算出
- `isCompound: true` 时(联合武将如颜良文丑),kof / photoSecondary 走"半幅 + 斜切羽化"渲染,见 5.7
- `cardLayout.*Box: null` 时使用全局默认值

### 5.3 `data/skills/<id>.json` —— 技能数据

```json
{
  "id": "qixing",
  "package": "wind",
  "skillType": "PhaseChangeSkill",
  "frequency": "Compulsory",
  "isLocked": true,
  "isLord": false,
  "isAwaken": false,
  "i18n": {
    "zh_CN": {
      "name": "七星",
      "description": "游戏开始时，你将牌堆顶的七张牌置于武将牌上，称为\"星\"。...",
      "audioLines": ["七星耀，破苍穹！", "天命有归，七星不灭。"]
    }
  },
  "marks": [
    {
      "key": "@qixing",
      "countSource": "@qixing",
      "modes": {
        "counter": {
          "enabled": true,
          "template": "circle-starry",
          "label": "星",
          "labelLayout": "h",
          "labelSpacing": 0,
          "labelColor": "#f8e878",
          "anchor": "photo-left"
        },
        "overlay": { "enabled": false }
      }
    }
  ]
}
```

### 5.4 标记数据模型(统一规范)

每个标记由两个**独立可启用**的渲染模式构成。两者共享 `countSource`,但渲染逻辑互不耦合(v7 的核心决定):

```json
{
  "key": "@baonu",
  "countSource": "@baonu",
  "modes": {
    "counter": {           // A 模式:外侧
      "enabled": true,
      "template": "circle-fury",
      "label": "怒",
      "labelLayout": "h",
      "labelSpacing": 2,
      "labelColor": "#ff8060",
      "anchor": "photo-left"
    },
    "overlay": {           // B 模式:立绘内,positions 统一表达
      "enabled": true,
      "source": {
        "type": "sprite-sheet",
        "file": "image/fullskin/marks/overlays/anger.png",
        "frames": 8,
        "frameSize": [128, 128],
        "fps": 12
      },
      "blend": "normal",
      "opacity": 0.95,
      "positions": [
        { "x": 0.50, "y": 0.15 },
        { "x": 0.30, "y": 0.22 },
        { "x": 0.70, "y": 0.22 },
        { "x": 0.25, "y": 0.42 },
        { "x": 0.75, "y": 0.42 },
        { "x": 0.50, "y": 0.55 }
      ],
      "positionMode": "ordered",
      "wobble": true
    }
  }
}
```

**关键规则**:
- `counter` 始终显示精确总数(N 不受 stack max 限制)
- `overlay.positions = [{fullbleed:true}]` 表达"大雾/烈焰"那种铺满效果
- `overlay.positions = [N 个坐标]` + `countSource` 表达"暴怒💢"那种多点散布,实际渲染数 = `min(count, positions.length)`
- `overlay.positions` 1 项 + 无 `countSource` = 静态立绘叠层(如闪电的 1 个⚡顶部图标)
- `source.type` 留扩展位:Qt6 后可接 `"webm"`(VP9 alpha)、`"shader"`(QML ShaderEffect)

### 5.5 `data/cards/<id>.json` —— 延时锦囊数据

```json
{
  "id": "indulgence",
  "cardRef": "cards/indulgence",
  "i18n": { "zh_CN": { "name": "乐不思蜀" } },
  "marks": [
    {
      "key": "@indulgence",
      "modes": {
        "counter": {
          "enabled": true,
          "template": "scroll-paper",
          "label": "乐",
          "anchor": "photo-left"
        },
        "overlay": {
          "enabled": true,
          "source": { "type": "sprite-sheet", "file": "image/fullskin/marks/overlays/leshu-aura.png", "frames": 1 },
          "blend": "screen",
          "opacity": 0.25,
          "positions": [{ "fullbleed": true }]
        }
      }
    }
  ]
}
```

延时锦囊与技能共用同一套 `marks` 结构。`cards/<id>.json` 不重复定义牌效果(suit/number 仍在 cardeditor 那边),只描述"它贴在目标 photo 上长什么样"。

### 5.6 `data/templates/*.json` —— 模板池

**mark-backgrounds.json**(A 类计数背景):
```json
{
  "templates": [
    { "id": "circle-starry", "file": "image/fullskin/marks/templates/circle-starry.png", "defaultSize": [48,48], "textSafeArea": 0.8 },
    { "id": "shield-gold", "file": "image/fullskin/marks/templates/shield-gold.png", "defaultSize": [52,56], "textSafeArea": 0.7 },
    { "id": "circle-fury", "file": "image/fullskin/marks/templates/circle-fury.png", "defaultSize": [48,48], "textSafeArea": 0.8 }
  ]
}
```

**overlays.json**(B 类立绘叠层 sprite sheet):
```json
{
  "templates": [
    { "id": "fog-thick", "file": "image/fullskin/marks/overlays/fog.png", "frames": 16, "frameSize": [256,256], "fps": 10, "defaultBlend": "screen", "defaultOpacity": 0.45 },
    { "id": "sprite-anger", "file": "image/fullskin/marks/overlays/anger.png", "frames": 8, "frameSize": [128,128], "fps": 12 }
  ]
}
```

**fonts.json**(字体注册):
```json
{
  "fonts": [
    { "id": "mark-label", "family": "FZShuTi", "size": 14, "fallback": ["Noto Sans CJK SC", "sans-serif"] },
    { "id": "mark-count", "family": "Arial Bold", "size": 10, "fallback": ["DejaVu Sans", "sans-serif"] },
    { "id": "general-name", "family": "FZHuangCao", "size": 13, "fallback": ["Noto Serif CJK SC", "serif"] },
    { "id": "skill-name", "family": "FZLiShu", "size": 11, "fallback": ["Noto Serif CJK SC", "serif"] }
  ]
}
```

### 5.7 `data/global.json` —— 全局参考框与公式

```json
{
  "faceReference": { "cx": 0.34, "cy": 0.21, "size": 0.19 },
  "autoPositioning": {
    "kof": {
      "formula": "x = face.cx - 0.18, y = face.cy - 0.12, w = 0.36, h = 0.78",
      "compoundHalf": { "half": "left", "diagonalSeam": true, "featherPx": 12 }
    },
    "photoSecondary": {
      "formula": "x = face.cx - 0.32, y = face.cy - 0.08, w = 0.64, h = 0.34",
      "compoundHalf": { "half": "top", "diagonalSeam": true, "featherPx": 12 }
    },
    "tiny": { "formula": "x = face.cx - face.size/2, y = face.cy - face.size/2, w = h = face.size" },
    "card": { "formula": "x = 0, y = 0, w = 1, h = 0.71" }
  }
}
```

**联合武将合成**(`isCompound: true`,半幅 + 斜切羽化):
- KOF / photoSecondary 各只切 0.5 宽 / 0.5 高
- 两个半幅在显示时按 `compoundHalf.diagonalSeam` 沿对角线 + alpha 羽化 `featherPx` 像素融合
- 由 `ArtRenderer::compositeCompound(...)` 完成,详见 6.1

## 6. 渲染管线

### 6.1 立绘 crop 渲染(`ArtRenderer`)

启动期惰性、按需 crop:
1. `SkinBank::getGeneralPixmap(name, size)` 调用 `ArtRenderer::request(name, slot)`
2. ArtRenderer 查 `GeneralMetaRegistry.get(name)`,拿 `fullArt` 路径 + `crops.<slot>` 或全局公式
3. 计算归一化 → 像素坐标,`QImage::copy(rect)` 得到 sub-image
4. 缩放到目标 `QSize`(`SmoothTransformation`)
5. 缓存到 `QPixmapCache`,key = `"art:<name>:<slot>:<W>x<H>"`,后续命中直接返回

**联合武将**:
- ArtRenderer 检测 `isCompound`,对 KOF / photoSecondary 切两块半幅(left / right 或 top / bottom)
- `QPainter::CompositionMode_SourceOver` + 沿对角线的 alpha 遮罩(`QLinearGradient` 做羽化)
- 合成结果写一次缓存

### 6.2 标记渲染(`MarkRenderer`)

每个玩家 photo 持有一组 `MarkInstance`(对应该玩家当前激活的所有 `@xxx` 标记)。每帧:
1. 遍历该玩家所有标记的 `marks[].modes`
2. **counter 模式** → 渲染到 photo 外侧的 `QGraphicsItem`(独立于 photo 内层),text 用 `fonts.json` 中 `mark-label` + `mark-count` 字体绘制
3. **overlay 模式** → 在 photo 内层创建 `QGraphicsItem`,按 `positions` 循环画 sub-rect
   - sprite-sheet:每帧根据 `frames` + `fps` 算 `currentFrame = (msec * fps / 1000) % frames`,从图集取对应 sub-rect
   - blend mode 通过 `QPainter::setCompositionMode` 映射(`screen` → `CompositionMode_Screen` 等)
4. `wobble: true` 时给每个 instance 加 `QPropertyAnimation` 微旋转 + 透明度脉动

### 6.3 渲染层序(从底向上)

```
1. photo-art             (立绘原图)
2. overlay [multiply]    (中毒/淤血)
3. overlay [screen]      (大雾/烈焰)
4. overlay [normal]      (暴怒💢、闪电⚡)
5. photo-name + hp-bar   (UI 信息层)
6. counter marks         (外侧,在 photo 框外,永不被 overlay 遮挡)
```

延时锦囊(乐/兵/闪)走同一套,只是数据来自 `data/cards/` 而非 `data/skills/`。

## 7. 编辑器 UI

4 个顶级 tab,基于 `QTabWidget` + `QGraphicsScene` + `QStackedWidget`,沿用 cardeditor 的交互模式。

### 7.1 武将 tab

封盘版本见 `editor-v8-contextual-preview.html`,4 栏布局:
1. **武将列表** —— 按 package 分组、可搜索、显示标(配置完成度)
2. **原图 + crop 编辑** —— 主画布显示 fullArt,叠加标准 face 参考框(虚线)+ 当前武将 face 框(实线),用户拖 face 时其他 crop 自动算出但可独立覆盖
3. **属性 + i18n** —— rules(势力/血量/性别/技能 ID 列表)+ 多语言标签(名/title/插画师/台词)
4. **预览栏** —— face / kof / photoSecondary / tiny / card 各自一个预览框,顶部带 game UI chrome(血量/装备/势力图标)

### 7.2 技能 tab

见 `skill-tab-v2.html`,4 栏:
1. **技能列表** —— 按 package,角标"标"表示配了 mark
2. **属性 + i18n** —— skillType / frequency / 锁定/主公/觉醒 + 名/描述/台词
3. **标记配置列表** —— 该技能下所有标记(可多个)
4. **标记样式编辑 + 实时预览** —— 选中标记的 counter / overlay 双开关 + 各自子配置 + 96px 大图预览 + photo 上下文预览

### 7.3 判定区卡牌 tab

UI 形态跟技能 tab 一致,只是数据来自 `data/cards/`:
- 列表:延时锦囊 + 未来可能的"贴脸装备"
- 编辑:cardRef(只读)+ i18n + marks(跟技能完全同结构)

### 7.4 模板池 tab

见 `template-pool-tab-v7.html`,左右两栏:
- **左 · 资产库**:
  - 标记模板池:A 计数模板(背景 PNG)+ B 立绘叠层(sprite sheet),tab 切换
  - 字体注册表
- **右 · 全局参考框 + 武将实时预览**:
  - 武将下拉 + 图层开关(face / kof / photoSecondary / overlay)
  - 画布上叠加各 crop 框,拖参考框参数实时联动
  - 底部:选中武将的 card 渲染 + photo + 该武将所有技能/卡牌标记的合成效果
  - 自动定位公式表(可编辑系数)

## 8. Qt5 / Qt6 兼容

**当前阶段(Qt5.14)**:
- 整套渲染走 `QPainter` + `QGraphicsScene`,Qt5/6 等价
- sprite-sheet 是默认且唯一的 overlay 来源类型
- `overlay.source.type` 字段固定为 `"sprite-sheet"`,加载器只识别这一种

**Qt6 升级后(参考 `worktree-qt6-spike`)**:
- `source.type` 可扩展为 `"webm"`(QMediaPlayer + FFmpeg backend,VP9 alpha,文件小 5-10×)
- `source.type` 可扩展为 `"shader"`(嵌 QQuickWidget + ShaderEffect,GPU 程序化雾效)
- 其他字段(`blend` / `opacity` / `positions`)三种类型共用
- 加载器多两个分支,数据格式向前兼容

## 9. 工程化

### 9.1 旧系统下线

- **`UseFullSkin` 开关移除**:`src/dialog/configdialog.cpp:29-31, 160`、`src/ui/skin-bank.cpp:1133-1136`、`src/ui/roomscene.cpp:939-942`、`src/ui/dashboard.cpp:291-299` 等分支统一删除,新系统直接接管。
- **`image/generals/{kof,small,tiny,card,...}` 预切图目录**:迁移完成后从部署目录移除,只保留 `image/fullskin/generals/full/`。
- **`image/mark/*.png`**:迁移到 `image/fullskin/marks/templates/`,旧路径在引擎里保留兜底(`general.cpp:258` 类硬编码引用通过 GeneralMetaRegistry 重定向)。

### 9.2 modded ~1800 武将迁移

- 启动期 GeneralMetaRegistry 加载完 `data/generals/*.json` 后,扫描引擎 `engine->getAllGenerals()` 列表中**未在 JSON 里**的武将
- 对这些武将走兜底:
  - `fullArt` = 原 `image/generals/full/<name>.png`(若存在)否则 `image/generals/full/anjiang.png`
  - `crops` 全为 null → 全部走 global.json 默认公式
  - `i18n.zh_CN.name` 从 `lang/zh_CN/Package/*.lua` 旧翻译表读
- 提供一个**批量初始化脚本**(`scripts/init-general-meta.ps1`),把这些兜底数据持久化成最简 JSON 文件,作者后续可逐个细化

### 9.3 cardeditor 共存

- `src/dialog/cardeditor.cpp` 保留,只用于:
  - 自定义 SP 卡牌的卡面合成(suit / number / 卡牌图案)
  - 临时卡牌设计原型
- 新编辑器接管:
  - 所有武将的 cardLayout(在 `data/generals/<name>.json` 中)
  - 所有技能 / 延时锦囊的标记
- 两者通过共用 fullArt + skill ID 关联

### 9.4 GUI 入口

主菜单"功能" 子菜单加 **「武将编辑器」** 入口(就在「卡牌编辑器」旁边)。

## 10. 测试策略

- **单元测试**:`tst_general_meta_registry`(JSON parse round-trip)、`tst_art_renderer`(已知原图 + crop → 像素 hash)、`tst_mark_renderer`(counter / overlay 渲染快照)
- **集成测试**:启动游戏 → 加载所有 JSON → 选 5 个代表性武将(普通/联合/未配置兜底)→ 进入对局 → 截图比对
- **DIY 工作流测试**:导入一个外部 zip(含 fullArt + JSON),验证编辑器导入 + 立刻可用
- **回归**:`scripts/build.ps1 -Deploy -Run` 跑通,核心场景(选将 / dashboard / KOF / 卡牌界面 / 技能触发 + 标记显示)无视觉退化

## 11. 开放问题与默认决议

| # | 问题 | 默认决议 |
|---|------|---------|
| 1 | face 参考框默认值 | `cx=0.34, cy=0.21, size=0.19`(基于现有 dashboard 134×134 face 框估算)。后续看实际效果可调 |
| 2 | cardeditor 共存策略 | 老编辑器保留,职责限定为 SP 卡牌/自定义卡面合成;武将艺术 + cardLayout 由新编辑器接管(见 9.3) |
| 3 | ~1800 modded 武将迁移 UI | 启动期走兜底,提供 `scripts/init-general-meta.ps1` 批量产出兜底 JSON。编辑器不强制提示"必须配置" |
| 4 | 字体回退 | 默认 fallback 链 `Noto Sans CJK SC` / `Noto Serif CJK SC` / `sans-serif` / `serif`;不打包字体进部署,依赖系统 |
| 5 | cardLayout i18n 支持 | **不**按语言独立配置;若中英文宽度差异显著,语言切换时自动按 `fontMetrics` 计算位置微调 |
| 6 | 顶级 tab 是否合并"判定区卡牌"到技能 tab | **独立 tab**。技能与延时锦囊在数据形态上一致但 UI 入口分开,降低认知负担 |

## 12. 实现里程碑(粗略,后续 writing-plans 细化)

1. **M1 数据基础**:`GeneralMetaRegistry` + JSON schema + 5 个手工配好的代表性武将(曹操/诸葛亮/吕布/颜良文丑/神贾诩)+ 兜底加载链
2. **M2 渲染管线**:`ArtRenderer` + 联合武将合成 + 老 `SkinBank` 接入 + 关掉 `UseFullSkin` 开关
3. **M3 标记渲染**:`MarkRenderer` counter + overlay,替换现有 `clientplayer.cpp` / `generic-cardcontainer-ui.cpp` 标记路径
4. **M4 编辑器骨架**:`GeneralEditor` 主窗口 + 武将 tab(只读浏览模式)
5. **M5 编辑器编辑**:武将 tab 可拖 face 编辑、属性编辑、保存写回 JSON
6. **M6 技能 / 判定区卡牌 / 模板池 tab**:剩余 3 个 tab
7. **M7 工具脚本**:`init-general-meta.ps1`、导入导出 zip 包
8. **M8 老资源清理**:删除冗余预切图目录,关闭旧路径
