# Qt6 下两类整屏闪烁 + QML overlay 不显示的复盘

写于 2026-05-27,Qt6.11 + Lua 5.4 迁移之后。这次为了解一个"觉醒动画不出来 + 选完武将
整屏闪"反复改坏好几次,把根因和修复方式记下来,避免再走弯路。

## TL;DR — 一句话原因

- **闪烁(A) 觉醒/手气卡前那次**:Qt6 下首次给某 QWidget 挂 `QQuickWidget` 子时,
  父 widget 被升级为「容纳非顶层 native 子窗口」的容器形态,**HWND 重建**,视觉
  上整屏短暂最小化。
- **闪烁(B) 自由选将关闭那次**:`FreeChooseDialog accepted → ChooseGeneralDialog
  accept` 同帧连关两层 modal,底下 MainWindow 在重新 expose 前**空窗一帧黑屏**。
- **觉醒动画播不出来**:`ui-script/Default.qml`(被 `Loader` 加载的子 QML)用了
  `Component.onCompleted` 这种 attached signal,Qt6 + Loader 子 QML 上下文里报
  "Non-existent attached object",**整个 Default.qml 加载 Error**,所有 Timer /
  Component.onCompleted / 动画驱动都不 tick。Qt5 时代隐式可用,Qt6 严了。

三件事互相纠缠 —— "动画不出来"看起来像渲染问题,实际是 QML **加载阶段**就挂了,
但 status 仍报 Ready 误导了诊断。

## 现象 / 修复对照

### 1. QQuickWidget 触发的父 HWND 重建闪烁

**触发场景**:对局里第一次播 `skill=` / `ghost=` 特效(觉醒、技能立绘横幅、幽灵等
所有走 `EmbeddedQmlLoader` 的特效)。也会被进对局时 RoomScene 内任何 native widget
间接触发(沿祖先链反向把 MainWindow 也升级)。

**Qt5 没有**:Qt5 的 QQuickWidget 渲染管线不需要把父 HWND 升级到容器形态。

**修复**:在 MainWindow ctor 末尾给真特效的两条祖先链各挂一个 **1×1 常驻 QQuickWidget**,
永不销毁,保住容器形态:

```cpp
// src/dialog/mainwindow.cpp
auto makeAnchor = [](QWidget *parent, const QString &name) {
    QQuickWidget *anchor = new QQuickWidget(parent);
    anchor->setObjectName(name);
    anchor->resize(1, 1);
    anchor->lower();
    anchor->show();
};
makeAnchor(view, "qquickwidget-anchor-view");        // 防觉醒/特效闪
makeAnchor(this, "qquickwidget-anchor-mainwindow");  // 防进对局闪
```

**两个 anchor 缺一不可**:
- view 上的:特效 overlay 直接挂在 `views().first()`(QGraphicsView)上,这个 anchor
  保证 view 始终是容器形态。
- MainWindow 上的:进对局时 RoomScene 内某些 widget 会变 native,沿祖先链触发
  MainWindow 升级 —— 如果没有这个 anchor,选完武将之后会闪。

**试过但不够的方案**(踩过的坑):
- ❌ `view->setAttribute(Qt::WA_NativeWindow); view->winId()` —— 创建了 native window
  但不是"容纳 native 子窗口的容器"形态,真挂 QQuickWidget 时还会再升级。
- ❌ `QQuickWidget warmup` + `deleteLater()` —— `WA_DontShowOnScreen` 让 QQuickWidget
  从来没真正初始化渲染表面,升级被推迟到对局里第一个真特效。`deleteLater` 一旦
  把唯一子销毁,父可能还会降级回来。
- ❌ 只挂一个 anchor —— 觉醒不闪了但选完武将仍闪,因为 anchor 只保护了 view、
  没保护 MainWindow。

### 2. 两个 modal dialog 同帧关闭闪烁

**触发场景**:`FreeChooseDialog` 选完武将点确定 → 它 emit `accepted` → 信号链触发
外层 `ChooseGeneralDialog::accept()`。两个 dialog 在 **2ms 内**连续关闭,底下
MainWindow 还没来得及 expose,视觉上闪一下黑。普通"三选一头像"的 `ChooseGeneralDialog`
单层关闭不闪。

**修复**:让外层 accept 延一帧:

```cpp
// src/dialog/choosegeneraldialog.cpp
connect(dialog, &QDialog::accepted, this, [this]() {
    QTimer::singleShot(16, this, &QDialog::accept);
});
```

**为什么 `singleShot(16)` 而不是 `singleShot(0)`**:Qt 把 0ms 当"下一个事件循环
迭代",仍在同一渲染帧内,实测仍闪。16ms 约等于一帧(60fps),保证真跨过一帧。

### 3. Qt6 + Loader 子 QML 的 import / API 限制

**`ui-script/Default.qml` 被 `ui-script/animation.qml` 的 `Loader` 加载。** Qt6 下
这个 Loader 子 QML 的上下文比 QQuickWidget 直接加载的根 QML **更严格**:

| 失败写法(Qt5 OK,Qt6 + Loader 子 QML Error) | 替换方案 |
|---|---|
| `import QtQuick 2.4` | `import QtQuick` + `import QtQml` (无版本号) |
| `Component.onCompleted: { ... }` (根 Item 上) | `Timer { interval: 0; running: true; onTriggered: ... }` |
| `easing.type: Easing.OutQuad` (binding 求值时报 ReferenceError) | `easing.type: "OutQuad"` (字符串) |
| `easing.type: 6` (数字 enum) | 字符串形式;数字会报 "Invalid property assignment: unknown enumeration" |

注:**外层 `animation.qml`(QQuickWidget 直接加载的)用 `Component.onCompleted` 和
`Easing.X` 都没问题**。只有它 `Loader` 出来的子 QML 上下文里这些不可用。

最坑的是 `Component.onCompleted` 失败后:
- QML status 仍报 `Ready=1`(不是 Error)
- `mainLoader.statusChanged` 才报 `status=3 (Error)`
- 整个 Default.qml 没实例化,没有任何 Timer / 动画 tick

诊断手段:对 `Loader` 的 `onStatusChanged` 装日志、并用 `qInstallMessageHandler`
全局抓 Qt qDebug/qWarning(QML 加载错误走 qWarning)。

## 调试套路 —— 下次遇到怎么少走弯路

1. **现象是"X 不显示"**:别一上来就改渲染参数。先**抓 QML 加载错误**。
   `qInstallMessageHandler` 把所有 qDebug/qWarning 接到本项目 dbg 日志:

   ```cpp
   static QtMessageHandler g_prev = nullptr;
   static void handler(QtMsgType t, const QMessageLogContext &c, const QString &m) {
       QSG_DBG("qtlog", "[%c] %s", "DIWCF"[t > 4 ? 4 : t], qPrintable(m));
       if (g_prev) g_prev(t, c, m);
   }
   // 在某次性 init 里:
   g_prev = qInstallMessageHandler(handler);
   ```

   QML `Loader` 加载失败会以 `Warning` 级别打印行号/列号 + 原因,直接告诉你哪行挂了。

2. **现象是"整屏闪一下/最小化"**:挂 `qApp->installEventFilter` 监听
   `QEvent::WinIdChange`,把发生 HWND 重建的 widget 类名 + objectName + parent 全
   打出来。如果有 widget 在闪的瞬间 winId 变化 → HWND 重建闪;如果**没有**
   widget winId 变化 → 是别的视觉空窗(比如 modal dialog 连关)。

3. **现象是"以前能用,Qt6 后就不行"**:**别假设是 widget 渲染层面的**。Qt6
   QML 的 import / enum / attached signal 比 Qt5 严了一截,旧 QML 文件在 Qt6 经常
   静默挂(status 还报 Ready)。Loader 加载的子 QML 比顶层 QML 更严。

## 改动一览(2026-05-27 修复 commit 范围)

- `src/dialog/mainwindow.cpp` —— 双 anchor。
- `src/dialog/choosegeneraldialog.cpp` —— FreeChooseDialog → ChooseGeneralDialog
  accept 延 16ms。
- `src/ui/EmbeddedQmlLoader.cpp` —— `setContextProperty("qmlLoader", this)` 提前
  到 setSource 之前,确保 QML 加载阶段能调到 C++ 端 slot。
- `ui-script/Default.qml` —— import 改 / `Component.onCompleted` 替换为
  `Timer interval=0` / `Easing.X` 替换为字符串 / 入场退场对称动画。
- `ui-script/animation.qml` / `StartAnim.qml` / `Animate.qml` —— `import QtQuick 2.x`
  替换为无版本 `import QtQuick` + `import QtQml`。
