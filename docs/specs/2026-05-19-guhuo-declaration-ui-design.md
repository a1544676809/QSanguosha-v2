# 蛊惑「声明牌」可视化设计

> 状态:设计定稿,待实现。

## 背景与目标

于吉发动蛊惑(神于吉 `guhuo`、旧于吉 `nosguhuo`、OL于吉 `olguhuo`)时,目前只在
日志框里记一行「声明为 X」。声明与亮牌缺少醒目的画面表现,玩家容易错过。

本设计在不改动任何结算规则的前提下,为三种蛊惑加一套共用的中央「声明牌」UI:

1. 于吉声明后,屏幕中央出现一张**牌背**,标注「于吉 发动蛊惑 / 声明为 X」。
2. 询问质疑期间,声明牌一直挂在中央(谁质疑/放过仍走现有头像表情气泡)。
3. 结算结束、亮出真牌那一刻,声明牌**翻转**显示真牌牌面 —— 无论质疑成败都翻开。
4. 停留约 2 秒后淡出收起。

**明确不做**:不改三种蛊惑各自的询问范围与结算规则(神于吉首个质疑者即中断;
旧/OL于吉问遍全场)。本次纯 UI。

## 三种蛊惑的规则差异(仅供参考,本次不改)

| | 神于吉 `guhuo` | 旧于吉 `nosguhuo` | OL于吉 `olguhuo` |
|---|---|---|---|
| 源文件 | `src/package/wind.cpp` | `src/package/wind.cpp` | `src/package/ol-strengthen.cpp` |
| 询问范围 | 首个质疑者即中断 | 问遍全场 | 问遍全场 |
| 成功条件 | 声明为真 | 声明为真且♥红桃 | 声明为真 |
| 共用流程骨架 | 声明 → 询问循环 → `$GuhuoResult` 日志亮真牌 → 结算 | 同左 | 同左 |

三者结算函数 `GuhuoCard::guhuo()` / `NosGuhuoCard::nosguhuo()` / `OLGuhuoCard::olguhuo()`
流程骨架一致,声明牌 UI 完全共用,只在这三个函数里各挂广播点。

## 架构

服务端在结算函数里广播「展示/翻开/收起」三个时点;客户端用一个矢量绘制的
`GuhuoBox` 图元在场景中央呈现。

```
服务端 xxxguhuo()                          客户端
  ├ 声明后、询问前  ──S_COMMAND_SHOW_GUHUO("declare")──▶ GuhuoBox 显示牌背+声明文字
  ├ 询问循环(阻塞,逐人 askForChoice)        (声明牌挂着不动)
  ├ $GuhuoResult 日志 ─S_COMMAND_SHOW_GUHUO("reveal")─▶ GuhuoBox 翻转→真牌牌面
  ├ thread->delay(2000)
  └ 收尾            ──S_COMMAND_SHOW_GUHUO("clear")──▶  GuhuoBox 淡出隐藏
```

结算函数 `xxxguhuo()` 同时被「出牌」(`validate()`)与「响应」(`validateInResponse()`,
如濒死用蛊惑求桃)两条路径调用。广播点挂在 `xxxguhuo()` 内部,两条路径自动都覆盖。

## 组件

### 1. 协议 — `src/core/protocol.h`

`CommandType` 枚举末尾新增 `S_COMMAND_SHOW_GUHUO`。这是单向通知(server→client),
不需要 request/response 配对。

消息体 `JsonArray`,4 元素:`[phase, yuji_objectName, declared_name, real_card_id]`

- `phase`:`"declare"` / `"reveal"` / `"clear"`
- `yuji_objectName`:于吉的 objectName,用于框顶标题取译名
- `declared_name`:声明的牌名(`user_string`,如 `"slash"` / `"peach"` / `"peach+analeptic"`)
- `real_card_id`:真牌 id;`declare`/`clear` 阶段填 `-1`,`reveal` 阶段填 `subcards.first()`

### 2. 服务端 — `Room::showGuhuoBox(...)`

`src/server/room.{h,cpp}` 新增辅助函数,封装 `doBroadcastNotify(S_COMMAND_SHOW_GUHUO, ...)`:

```cpp
void showGuhuoBox(const QString &phase, ServerPlayer *yuji,
                  const QString &declared, int real_id);
```

三处结算函数各加调用:
- `GuhuoCard::guhuo()`(wind.cpp):函数开头(`setTag` 后)发 `declare`;`$GuhuoResult`
  日志后发 `reveal` + `delay(2000)` + `clear`。
- `NosGuhuoCard::nosguhuo()`(wind.cpp):同上。
- `OLGuhuoCard::olguhuo()`(ol-strengthen.cpp):同上。

声明牌名取各函数已有的 `user_string`。

### 3. 客户端 — `Client::showGuhuo(...)`

`src/client/client.{h,cpp}`:
- `m_callbacks[S_COMMAND_SHOW_GUHUO] = &Client::showGuhuo;`(单向通知,放 `m_callbacks`)
- `showGuhuo` 解析 `JsonArray`,`emit guhuoBox(phase, yuji, declared, real_id)`。
- 新增信号 `void guhuoBox(QString phase, QString yuji, QString declared, int real_id);`

### 4. UI — `src/ui/guhuo-box.{h,cpp}`(新文件)

`GuhuoBox : public QSanSelectableItem`,矢量绘制,复用本 worktree 已有的 `QSanFrame`
风格(与新做的观星框 `GuanxingBox` 一致):

- **框体**:`QSanFrame` 半透明深底 + 暖米色三线立体边,框顶标题
  「<于吉译名> 发动蛊惑」。
- **牌位**:框内一张卡牌大小的区域。
  - `declare` 阶段:画牌背 + 牌面叠字「声明为【<译名>】」。
  - `reveal` 阶段:翻转后显示真牌牌面(复用 `CardItem` 或直接画牌图)。
- **翻转动画**:水平方向 scale-X 1→0 换面 0→1,约 250ms。
- **位置**:`m_tableCenterPos`(与 `guanxing_box`、`card_container` 同),`zValue` 21。
- 纯展示,不接受鼠标交互(不挡点击)。

公开槽 `void doGuhuoBox(QString phase, QString yuji, QString declared, int real_id)`:
- `declare`:置标题与声明文字,显示牌背,`show()`。
- `reveal`:播翻转动画,换成真牌牌面。
- `clear`:淡出后 `hide()`。

### 5. RoomScene 接线 — `src/ui/roomscene.{h,cpp}`

仿 `guanxing_box` 的初始化:`new GuhuoBox` → `hide()` → `setZValue` → `addItem` →
`connect(ClientInstance, SIGNAL(guhuoBox(...)), guhuo_box, SLOT(doGuhuoBox(...)))`;
在 `setPos(m_tableCenterPos)` 那处一并定位。

### 6. 构建 — `QSanguosha.pro`

`SOURCES += src/ui/guhuo-box.cpp`、`HEADERS += src/ui/guhuo-box.h`。新增源文件需
`build.ps1 -Qmake`。

### 7. 翻译 — `builds/sanguosha.ts`

新增框内文案字符串:`%1 发动蛊惑`、`声明为【%1】`。牌名译名走 `Sanguosha->translate`。

## 声明牌名的呈现

`user_string` 可能的取值与显示:
- `"slash"` / `"normal_slash"` → 「杀」
- `"peach+analeptic"`(濒死求桃/酒)→ 「桃/酒」
- `"peach"`、`"ex_nihilo"`、具体牌名 → 各自译名

`GuhuoBox` 内做一个小映射:含 `slash` 归「杀」,`peach+analeptic` 归「桃/酒」,
其余 `Sanguosha->translate(name)`。

## 边界情况

- **响应语境**:濒死用蛊惑求桃、响应杀出闪等走 `validateInResponse()`,同样调
  `xxxguhuo()`,广播点在内部,自动覆盖。
- **真牌 id**:恒为 `subcards.first()`(蛊惑只用一张手牌)。
- **框不挡交互**:`GuhuoBox` 不处理鼠标事件,询问质疑的选择框/按钮照常可点。
- **无 GUI 模式**:server-only 无客户端,`doBroadcastNotify` 无副作用。

## 测试(手动)

部署后实机验证:
1. 神于吉发动蛊惑 → 中央出现牌背 +「声明为【杀】」→ 询问结束翻出真牌 → 2 秒后消失。
2. 旧于吉、OL于吉 同样验证(三者共用 UI,差别只在结算规则)。
3. 濒死状态用蛊惑求桃(响应语境)→ 声明牌同样出现并翻开。
4. 翻转动画流畅,框体在 4K 下清晰(矢量绘制)。
