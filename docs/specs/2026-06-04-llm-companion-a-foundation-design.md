# LLM 陪伴层 · 子项目 A:LLM 接入层(地基)设计

> 状态:设计定稿,待实现
> 日期:2026-06-04
> 范围:仅子项目 A。C/B/D 各有独立 spec,本文不展开。

## 0. 整体蓝图与本子项目定位

给游戏接入**可选的 LLM / TTS 陪伴层**:用户配置第三方兼容 OpenAI 格式的 LLM
(官方 / 中转站 / 本地皆可),让 AI 角色"活起来"会临场说话,并可教玩家打牌。
整套拆成 4 个能独立开发的子项目,排好依赖顺序、一片一片走 spec→实现:

| 子项目 | 作用 | 依赖 |
|--------|------|------|
| **A. LLM 接入层** | OpenAI 兼容异步 client + 设置项 + 嘴炮调度器(本文) | 无,地基 |
| **B. TTS 接入层** | GPT-SoVITS client + 武将→音色映射 | 无,地基 |
| **C. 动态 AI 嘴炮** | 替换/增强 chat-ai.lua,临场生成台词 | A(+B 可选) |
| **D. 语音陪练/教学** | 自然语言讲解出牌,挂 OnnxAI 量化输出 | A、OnnxAI(+B 可选) |

建造顺序:**A → C → B(给 C 配音)→ D**。A 既是地基,也一次性把整套系统最硬的
工程问题(异步不阻塞 + selfplay 隔离)解决掉,C/B/D 之后都往 A 的调度器上挂。

**本子项目 A 的收尾标准**:地基 + 一个最小真用例。即"配置项 + 异步 client +
嘴炮调度器"做扎实,并顺手把 C 的最小切片(AI 各种决策临场嘴炮)预支进来当验证,
使 A 结束时就能在真牌局里看到效果。

## 1. 贯穿全系统的硬约束(A 阶段必须定死)

1. **异步、绝不阻塞牌局**:LLM 调用是秒级网络往返,绝不能卡在 AI 所在的
   `RoomThread`(同步游戏循环,无 Qt 事件循环)里等。
2. **selfplay / NN 训练时彻底关闭**:`-selftest` 下一次 LLM 都不发,保持确定性 +
   满速,训练数据分布完全不受影响。与既有"OnnxAI 改动必须 if 分支化、LuaAI /
   selfplay 路径一字不动"同源纪律。
3. **跨线程只走 `QueuedConnection`**:绕开 `room.cpp` 已知的跨线程 `setProperty`
   雷区。LuaAI 既有 `player:speak` 路径一字不动,嘴炮只是"多一条 if 分支"。

## 2. 关键技术背景

- `RoomThread::run()`(`src/server/roomthread.cpp:536`)是从头跑到尾的**同步**
  游戏循环,**没有 Qt 事件循环**。Qt 异步网络(`QNetworkAccessManager`)依赖事件
  循环投递完成信号,**故 LLM 请求不能在该线程直接发起**。
- 主线程(GUI `QApplication` / 无头 `-server` 的 `QCoreApplication`)有事件循环;
  单机模式下服务端内嵌在 GUI 进程,主线程随处可用。
- 项目已用 `QNetworkAccessManager`(服务器列表),异步 HTTP **无需引入新库**。
- AI 说话现状:`lua/ai/chat-ai.lua`(约 900 行)按游戏事件触发,从手写句库随机抽句
  `player:speak()`;经 `Room::speakCommand`(`src/server/room.cpp:3726`)广播冒泡。
- 嘴炮天然护栏:`AIChat()` 已要求 `GetCurrentAIDelay()>0`,selftest 下 AIDelay=0
  本就进不来;A 再加一道硬判断作双保险。

## 3. 架构:方案 1「发射后不管 + 主线程调度器」

```
[RoomThread / chat-ai.lua 触发点]
   sgs.RequestBanter(player, scene, ctx)   // 塞队列即返回,零等待、不阻塞
        │  QMetaObject::invokeMethod(Qt::QueuedConnection)
        ▼
[主线程 · LLMBanterGovernor]  闸门:单飞 + 冷却
        │  放行 → 组 prompt
        ▼
[主线程 · LLMClient]  异步 POST {base_url}/chat/completions(带超时)
        │  finished(text)
        ▼
[LLMBanterGovernor]  记完成时刻(冷却起算)→ 清洗输出
        │  QMetaObject::invokeMethod(room, Qt::QueuedConnection)
        ▼
[RoomThread / Room]  player->speak(text) 广播冒泡
```

被否决的备选:
- **方案 2(AI 线程就地等)**:在 RoomThread 开临时事件循环等结果——会卡住 AI
  回合、拖慢整局、更易撞跨线程雷。否决。
- **方案 3(独立子进程 sidecar)**:对 A 太重。思路保留到 B(GPT-SoVITS 本就是
  独立服务,届时天然适配)。

## 4. 组件

### 4.1 配置项(`Settings`,UI 在 `ConfigDialog` 新增"AI 智能"页)

| 字段 | 含义 | 默认 |
|------|------|------|
| `EnableLLM` | LLM 总开关(地基级,关则 C/B/D 全不动) | 关 |
| `LLMBaseUrl` | OpenAI 兼容地址,如 `https://api.openai.com/v1` | 空 |
| `LLMApiKey` | 密钥(本地接入可留空) | 空 |
| `LLMModel` | 模型名,如 `gpt-4o-mini` / 本地模型名 | 空 |
| `EnableLLMBanter` | AI 嘴炮开关(C 的功能开关,挂在总开关下) | 关 |
| `LLMBanterCooldownSec` | 冷却秒数 | 5 |
| `LLMTimeoutSec` | 单次请求超时秒数 | 10 |

- 配置页底部「测试连接」按钮:填好地址/密钥/模型后点击,异步发一句 "ping",
  返回内容弹在按钮旁。这是 A"地基已通"的自证手段,也复用 `LLMClient`。
- 安全:`QSettings` 明文存(注册表/ini),密钥不加密。单机游戏可接受,配置页标
  一行小字"仅本机明文保存"。不另起加密工程。

### 4.2 嘴炮调度器 `LLMBanterGovernor`(主线程常驻 QObject)

核心是一个**闸门**(非队列;过时嘴炮无价值,挡掉即丢):

- 收到触发(携 player + scene + ctx)时判断:**当前无在飞请求** 且
  **距上次输出完成 ≥ `LLMBanterCooldownSec`** → 放行,组 prompt 发起 LLM 请求;
  否则**直接丢弃,不排队**。
- 请求返回 → 记"完成时刻"(冷却从此刻起算)→ 清洗输出 → 投回 Room 线程 speak。
- `EnableLLM` 或 `EnableLLMBanter` 为关、或处于 `-selftest`/`BenchmarkSeed!=0`
  → 闸门**永久不放行**。

### 4.3 LLM client `LLMClient`(主线程,包 `QNetworkAccessManager`)

- 标准 OpenAI 协议:`POST {base_url}/chat/completions`,头
  `Authorization: Bearer {key}`,体 `{model, messages, max_tokens, temperature,
  stream:false}`,解析 `choices[0].message.content`。
- `stream:false`(A 阶段一次性取够用;D 的打字机效果再加 streaming)。
- 自带超时(`LLMTimeoutSec` 到点 abort),失败发"失败信号"由上层兜底。
- **纯地基,与"嘴炮"无关**:「测试连接」按钮、以后的陪练 D 共用此 client。

## 5. Lua ↔ C++ 接口

不动原句库,在 `chat-ai.lua` **所有现有 `player:speak` 触发点**多挂一条可选路径:

```lua
-- 触发点处新增(伪码):
if sgs.RequestBanter then
    sgs.RequestBanter(player, scene, ctx)   -- 塞进闸门,立即返回,不阻塞
end
-- 原 player:speak(随机句) 作为兜底保留(见 §7)
```

- `sgs.RequestBanter(player, scene, ctx)`:SWIG 暴露的 C++ 函数,**只把请求投到
  主线程调度器就立即返回**,Lua 端零等待。内部走 `QMetaObject::invokeMethod
  (..., Qt::QueuedConnection)`。
- `scene`:短标签(如 `use_slash` / `dying_beg_peach` / `judge_zap`)。
- `ctx`:**只含公共信息白名单**(见 §6)。

触发点撒得广没关系——闸门负责防刷屏,撒得越广闸门价值越大。

## 6. prompt 与防身份泄露

**铁律:context 只用公共信息**——牌桌上任何旁观者都能看到的台面事实
(各家血量、装备、判定区、弃牌堆、手牌**数量**、出牌指向、已亮武将),
**绝不碰任何暗信息**(身份忠/反/内、手牌**内容**、暗将)。

- 实现上 `RequestBanter` 组 ctx 时用**白名单**:只允许公共字段进入,默认啥都不给。
  比"逐项判断该滤掉什么"更安全、更简单。
- 泄露风险归零:公共信息按定义不含秘密,LLM 拿到的全是台面上的,怎么说都漏不了底。
- 代价(可接受):AI 无法拿自己底牌诈唬("猜猜我有没有闪"这类基于暗手牌的台词
  消失),嘴炮变"旁观者视角能说的话"。换 100% 不漏底 + 实现干净,值。

prompt 结构:
- **system**:固定模板——"你在玩三国杀,用毒舌玩梗的口吻说一句不超过约 30 字的
  临场话"(字数上限设为可调常量,默认 30),从 `chat-ai.lua` 提炼若干句作 few-shot
  锁定中二/玩梗味,带入当前武将人设(武将名/性别,均公共)。
- **user**:把 `scene` + 公共 `ctx` 拼成一句局面描述。
- **输出清洗**:截断超长、去掉模型可能带的引号/解释性前缀;空结果当失败处理。

## 7. 错误兜底与降级

嘴炮是锦上添花,绝不能因它出问题:

- LLM 超时 / 报错 / 返回空 → **静默放弃这一句**(不弹错误、不卡游戏)。
- **不回退原句库**(选项 a):这次就不说话。风格统一、实现最简单,失败本就少见。
  (备选 b「回退随机句」已否决:会让 LLM 味与句库味混着出现。)

## 8. selfplay / 线程隔离(代码硬护栏,非测试)

- `-selftest` / `BenchmarkSeed!=0` 下闸门**永久关闭**,零 LLM 请求——自对战保持
  确定性 + 满速,NN 训练数据分布完全不受影响。
- 双保险:既有 `AIChat()` 的 `GetCurrentAIDelay()>0` 天然挡住 selftest;调度器
  入口再加一道 selftest/benchmark 硬判断。
- 所有跨线程交互只走 `QueuedConnection`;LuaAI 既有路径一字不动,嘴炮仅"多一条
  if 分支",原 `player:speak` 逻辑原样保留。

## 9. 验收(实战手动,不加自动化测试)

按项目惯例,AI/玩法类改动靠实战手动验收,不堆 per-function 单测;本子项目由用户
在实战中自测。

验收画面:
- 开一局人机,填好本地 / 官方 LLM 配置 → 打几回合,AI **偶尔冒出贴当前局面的
  临场嘴炮**,**不刷屏**(5s 冷却肉眼可验)、**不卡顿**(节奏照常)。
- 关掉 `EnableLLMBanter` → 立刻回到原句库随机行为,一字不差。
- 「测试连接」按钮:本地模型 + 官方各测一次连接通。

正确性底线(非新增测试,沿用既有自对战):固定种子 `-selftest` 仍逐局 bit-exact
不变,证明嘴炮未污染确定性路径。

## 10. 不在 A 范围内(留给后续子项目)

- C 的完整化(更丰富的 scene/ctx、人设细化、风格调参)。
- B(TTS / GPT-SoVITS 配音)。
- D(语音陪练、OnnxAI 量化输出接入、streaming 打字机、防胡说护栏)。
- 联机多人下"谁的机器调 LLM"的语义(A 以单机 / 内嵌服务端为准)。
