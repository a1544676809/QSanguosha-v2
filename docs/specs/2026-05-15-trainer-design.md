# QSanguosha-v2 神经网络训练器设计

**日期**:2026-05-15
**状态**:Draft / 待评审
**作者**:mutoe \<mutoe@foxmail.com\> (与 Claude Code 协作)
**实现里程碑**:v1(本文档范围)
**关联**:[本仓 CLAUDE.md](../../CLAUDE.md)、[MTSanguosha M9 路线图参考](../../../MTSanguosha/MTSanguosha/docs/ROADMAP.md)

---

## 0. 给后续会话的快速 onboarding

本 spec 为引入 **AI/NN 训练能力**到本仓的设计文档。读者(包括未来某次 Claude 会话被重新唤起做实施)只需读完本节即可建立全局认知,后续章节按需展开。

**这要做的事**:在 QSanguosha-v2 仓库内**新增一个独立 binary** `qsanguosha-trainer.exe`,跑 SmartAI 自对战采集 (state, action) 数据,落到磁盘;同时支持加载 ONNX 模型评估。Python 训练侧(PyTorch)拿数据训一个神经网络模型,导出为 `.onnx`,再扔回 trainer 评估。完整闭环。**主 `QSanguosha.exe` 玩家路径一字节不变**。

**这不要做的事**(v1 明确不含,见 §11):MCTS 树搜索、多 worker 并行、强化学习自对战、非身份局模式、Snapshot 启发式过滤等。

**用户的角色 / Claude 的角色**:用户主导项目方向、负责 C++/Qt 侧 review。**ML / NN 相关的 Python 代码主要由 Claude Code 实现**,用户不持有 ML 专业知识。这意味着:
1. 本 spec 中所有 ML 术语首次出现给出一句话解释,完整 ML 术语表见 §13
2. 实施 plan 与代码注释要让用户在不读模型内部的情况下能验证"是否成功"
3. 技术选型时,Claude 应**主动呈现选项**(成熟方案 vs 新潮方案):各自的差别、优势、社区普遍选择,由用户做决定。不预设"保守优先",新潮方案如果有清晰理由也可选——重要的是用户在知情前提下选,而非 Claude 替选

---

## 1. 背景与动机

### 1.1 现状

QSan 当前 AI 由 `src/server/ai.cpp` 中 `LuaAI` 类桥接到 `lua/ai/smart-ai.lua`(~7400 行启发式)。架构上 `Room::askFor*` 检测到 `player->getAI()` 即直接调 AI,跳过 `Protocol` socket——已为"内存自对战"留下天然路径。

`smart-ai.lua` 经过多年实战调优,在 5-10 人身份局达到中-高水平,但:
- 启发式策略难以持续超越——加新技能要在多个全局表注册回调,维护成本高
- 缺乏量化评估手段,作者很难判断改动让 AI 变强还是变弱
- 跟现代 NN 方案(AlphaZero / OpenAI Five 风格)相比,在长程战略与对手建模上有明显差距

### 1.2 目标

为本仓引入 NN 训练能力,作为长期 AI 路线的基础设施。**v1 仅做基础设施**——能采数据、能训出模型、能评估,不追求 v1 的 NN 必须超越 SmartAI。后续 v2/v3 在此基础上演进架构与训练方法,逐步追上并超过 SmartAI。

### 1.3 非目标

- **不替换 SmartAI**——SmartAI 仍是默认 AI,NN 是额外可选项
- **不改变玩家可见行为**——玩家路径(GUI / -server)不感知训练设施存在
- **不引入 GPL 不兼容的依赖**——所有新依赖许可证须与 GPL-3.0 兼容

---

## 2. 范围

### 2.1 v1 范围内

| 项 | 说明 |
|---|---|
| 独立 binary `qsanguosha-trainer.exe` | sibling exe,不污染主 exe |
| 自对战采数据 | SmartAI vs SmartAI,落 JSONL.gz + SQLite manifest |
| ONNX 模型推理 | OnnxAI 子类,加载 `.onnx` 参与对局 |
| NN-vs-SmartAI 评估 | 胜率 + Wilson 95% 置信区间 |
| Schema 自动派生 | 启用的 packs → 自动算出 NN 输入/输出维度 |
| 身份局 2-10 人 + variant_mix | 一个模型通吃所有变体 |
| Set Transformer 训练侧 | PyTorch 实现,模仿学习(behavior cloning) |
| 8 个标准 / 军争 / 风火林山 / yjcm 包 | 见 §6.1 |

### 2.2 v1 不在范围

| 项 | 推迟到 |
|---|---|
| MCTS 树搜索 | v2+ |
| 多 worker 并行 self-play | v1.1 |
| 强化学习(RL)自对战微调 | v2+ |
| Snapshot 启发式过滤 | v1.1 |
| `Room::enumerateLegalActions` 引擎驱动 forced 判断 | v1.1+ |
| 非身份局模式(1v1 / 2v2 / 3v3 / 国战 / 虎牢关 / KOF) | 各自独立 milestone |
| 暗将 / 双武 | v1.x finetune |
| 加新 pack 流程(head expansion) | 实际加包时 |

---

## 3. 架构总览

### 3.1 进程拓扑

```
┌─────────────────────────────────────────────────────────────────┐
│ 玩家路径(不变)                                                   │
│   QSanguosha.exe                                                 │
│   └─ GUI / -server / -manual                                     │
└─────────────────────────────────────────────────────────────────┘

┌─────────────────────────────────────────────────────────────────┐
│ 训练路径(新增)                                                   │
│                                                                  │
│   tools/training/run-selfplay.ps1   ←─ 启动入口                 │
│              │                                                   │
│              │ spawn 1 worker (v1) / N workers (v1.1)            │
│              ▼                                                   │
│   qsanguosha-trainer.exe selfplay -c config.json --seed S       │
│              │                                                   │
│              │ writes                                            │
│              ▼                                                   │
│   episodes/run_xxx/shard_NNNN.jsonl.gz                           │
│   episodes/run_xxx/manifest.sqlite                               │
│              │                                                   │
│              │ read by                                           │
│              ▼                                                   │
│   tools/training/preprocess.py                                   │
│              │                                                   │
│              │ writes                                            │
│              ▼                                                   │
│   dataset/train_*.parquet                                        │
│              │                                                   │
│              │ read by                                           │
│              ▼                                                   │
│   tools/training/train.py  (PyTorch)                             │
│              │                                                   │
│              │ writes                                            │
│              ▼                                                   │
│   models/policy_v1.onnx                                          │
│              │                                                   │
│              │ loaded by                                         │
│              ▼                                                   │
│   qsanguosha-trainer.exe evaluate -c eval.json --model v1.onnx  │
└─────────────────────────────────────────────────────────────────┘
```

四个独立进程边界,只通过文件系统通信。任何一边可独立重启。文件就是接口契约,详见 §7。

### 3.2 Sibling exe 与共享代码

```
QSanguosha.pro              ── 主 exe,玩家用
trainer/trainer.pro         ── trainer exe,只编 contributor 用
engine.pri                  ── 两边 include 的共享源文件清单
```

**`engine.pri` 内容**:Engine + Server + Lua 桥接 + SWIG wrapper 等"非 GUI"源文件清单。

**`QSanguosha.pro` 改动**:把原本散在 `SOURCES`/`HEADERS` 的 engine/server/lua 行抽到 `engine.pri`,主 .pro 改成 `include(engine.pri)` + UI/dialog 部分。**对外行为零改变**。

**`trainer/trainer.pro`**:`include(../engine.pri)` + trainer 自身源文件 + 链 ONNX Runtime + 不链 QtWidgets。

**输出**:任何"发布给玩家"的 build,只 zip `QSanguosha.exe` + 资源,不打 trainer——`trainer/trainer.pro` 是独立子项目,不构建就不存在产物。trainer 是 contributor 自行 `cd trainer && qmake && make` 出来的开发工具。

### 3.3 与 Engine 的耦合面

trainer 需要拦截 `Room::askFor*` 取得 (state, action) pair。本节描述的 Room signals 注入:

- `src/server/room.h` 加几个 `signals:` 声明
- `src/server/room.cpp` 在关键 askFor 函数体内加对应 `emit` 调用

> **补充(2026-05-15)**:本 spec 初稿曾称 Room signals 是"唯一对原仓的侵入"。实际 P1 build-system 阶段发现引擎层弥散依赖 QtWidgets,trainer 无法不链 widgets 构建,衍生出独立的"引擎 GUI 解耦"子项目——见 [`engine-gui-decouple-design`](2026-05-15-engine-gui-decouple-design.md)。该解耦是比 signals 注入大得多的改动,但属纯改善、上游友好,先于本节的 signals 注入完成。

需要的信号(草拟,实施 plan 阶段细化):
```cpp
signals:
    void aboutToAskForUseCard(ServerPlayer *who, const QString &pattern,
                              const QString &prompt, bool optional);
    void aboutToAskForResponse(ServerPlayer *who, const QString &pattern,
                               const QString &prompt, bool optional);
    void aboutToAskForChoice(ServerPlayer *who, const QString &skill_name,
                             const QStringList &choices);
    void aboutToAskForSinglePeach(ServerPlayer *dying, ServerPlayer *who);
    void aboutToAskForGuanxing(ServerPlayer *who, const QList<int> &cards);
    void aboutToAskForNullification(const QString &trick_name,
                                    ServerPlayer *from, ServerPlayer *to);
    void aboutToAskForCardChosen(ServerPlayer *who, ServerPlayer *target,
                                 const QString &flags, const QString &reason);
    void gameFinishedWithRoles(const QMap<QString, QString> &outcomes);  // seat → role+result
```

**主 exe 不订阅这些信号 = 零开销**(Qt 信号槽未连接时只是几条函数返回)。

trainer 在 `EpisodeRecorder::attachRoom(Room*)` 里 connect 全部信号,记录决策点。

**上游 PR 时**这部分需要正面解释:additive 改动、零行为变化、为社区可选的训练设施服务。

---

## 4. Trainer 内部组件

源码布局(预估文件大小):

```
trainer/
├── trainer.pro                       # qmake 子项目
├── main.cpp                          # CLI 入口 + 子命令路由 (~80 行)
├── cli/
│   ├── selfplay_cmd.{h,cpp}          # `selfplay` 子命令 (~150 行)
│   ├── evaluate_cmd.{h,cpp}          # `evaluate` 子命令 (~120 行)
│   ├── dump_schema_cmd.{h,cpp}       # `dump-schema` 子命令 (~50 行)
│   └── interactive_editor.{h,cpp}    # -i 交互式 config 编辑器 (~250 行)
├── config/
│   ├── config.{h,cpp}                # base + override + flag merge + 校验 (~300 行)
│   ├── cli_override.{h,cpp}          # --set / 命名 flag 解析 + 应用到 JsonObject (~150 行)
│   └── variant_sampler.{h,cpp}       # variant_mix 加权采样 (~80 行)
├── schema/
│   ├── schema_builder.{h,cpp}        # 从 Engine 派生 schema (~250 行)
│   └── schema.{h,cpp}                # schema 数据结构 + JSON 序列化 (~150 行)
├── mode/
│   ├── game_mode_adapter.h           # 接口
│   └── identity_mode.{h,cpp}         # 身份局实现 (~200 行)
├── ai/
│   ├── onnx_ai.{h,cpp}               # OnnxAI : TrustAI (~300 行)
│   ├── action_encoder.{h,cpp}        # state↔tensor / logits↔action (~400 行)
│   └── onnx_session.{h,cpp}          # ONNX Runtime 包装 (~150 行)
├── selfplay/
│   ├── selfplay_loop.{h,cpp}         # 一局对战编排 (~250 行)
│   └── episode_recorder.{h,cpp}      # askFor* hook + 落 record (~300 行)
├── storage/
│   ├── snapshot_writer.{h,cpp}       # JSONL.gz shard 写入 + rotate (~200 行)
│   └── manifest_store.{h,cpp}        # SQLite 元数据 (~150 行)
└── eval/
    └── result_evaluator.{h,cpp}      # Wilson CI / 胜率统计 (~120 行)
```

**预估总量**:~3000 行 C++,分布在 ~25 个文件,**每个文件不超过 400 行**(Claude 一次能完整看到)。

### 4.1 三个子命令

```powershell
# 子命令 1:跑 self-play 采数据
qsanguosha-trainer.exe selfplay -c configs/standard_8p.json --seed 42 [--worker-id 0]

# 子命令 2:评估某个训练好的模型
qsanguosha-trainer.exe evaluate -c configs/eval.json --model models/v1.onnx

# 子命令 3:dump 当前 config 派生出来的 schema(debug 用,不跑游戏)
qsanguosha-trainer.exe dump-schema -c configs/standard_8p.json --output schema.json
```

**三个子命令的职责**:

- **`selfplay`** —— 写数据。跑 N 局 SmartAI 自对战,落 JSONL.gz + manifest.sqlite。
- **`evaluate`** —— 测模型。加载 `.onnx` 跑 NN-vs-SmartAI,输出胜率 + Wilson CI,不写训练数据。
- **`dump-schema`** —— 看映射,**唯一不跑游戏的命令**。只跑 `SchemaBuilder`(遍历启用的 packs → 派生 card/general/skill registry + action_space 维度 + feature_layout + schema_hash),写 `schema.json` 后退出。

`dump-schema` 存在的四个理由:

1. **Python 训练侧建网络要先知道维度**:`train.py` 构造 NN 必须知道输入向量长度与动作空间大小,这两个数字在 `schema.json` 里。训练前 `dump-schema` 一下即可,不必为一个数字跑几千局 self-play。
2. **Debug 模型加载失败**:`OnnxAI` 校验 schema_hash 不匹配时,`dump-schema` 看当前 config 派生的 hash,与模型同名 `.schema.json` 一比即知是包配错还是模型旧了。
3. **评估"加某个包 schema 涨多少"**:两个 config 各 `dump-schema` 一次,diff `action_space.size`,无需训练。
4. **CI / append-only 纪律检查**(见 §12 风险对策):每次的 `schema_<hash>.json` commit 进 git;加新 pack 的 PR 跑 `dump-schema` diff 旧 schema,确认新内容只追加、老 ID 未重排——这是 head expansion 能复用旧权重的纪律检查点。

`selfplay` 也会顺带写一份 schema.json 作副产物,但它接着跑游戏;`dump-schema` 是"只要 schema、别跑游戏"的快捷方式。

#### 4.1.1 CLI 配置覆盖(避免每次手改 config.json)

所有子命令支持 **base config + CLI 覆盖** 的组合,参考 Hydra / OmegaConf 的设计:

**优先级**(后写覆盖前写):
```
base.json  <  后续 -c 文件  <  --set 路径=值  <  命名 flag
```

**用法示例**:

```powershell
# (1) 命名 flag 覆盖最常用字段
qsanguosha-trainer.exe selfplay -c configs/standard_8p.json `
    --n-episodes 5000 `
    --seed 42 `
    --output-dir runs/test_a

# (2) --set 通用覆盖任意嵌套字段(支持 dot notation + array index + JSON literal)
qsanguosha-trainer.exe selfplay -c configs/standard_8p.json `
    --set packs='["standard","wind"]' `
    --set 'compression.level=6' `
    --set 'variant_mix[3].weight=0.5'

# (3) 多 config 叠加(基础 + 局部覆盖)
qsanguosha-trainer.exe selfplay -c base.json -c overrides/quick_test.json

# (4) 三种混用
qsanguosha-trainer.exe selfplay -c base.json -c overrides/eight_player_only.json `
    --set 'shard_size=100' `
    --n-episodes 200 --seed 1
```

**支持的命名 flag**(跨三个子命令通用):
- `--seed N`
- `--n-episodes N`
- `--output-dir PATH`
- `--worker-id N`(selfplay 专用)
- `--model PATH`(evaluate 专用)
- `--output PATH`(dump-schema 专用)

**启动时打印 effective config**(防"改了什么 vs 实际跑了什么"踩坑):

```
[effective config after CLI overrides]
{
  "mode": "identity",
  "n_episodes": 5000,    # ← from --n-episodes
  "seed": 42,            # ← from --seed
  "packs": ["standard"], # ← from base.json
  ...
}
```

**`--dry-run`**:仅 merge + 打印 effective config + 校验,不跑游戏。用于"我这条命令最终配置长啥样"的快速验证。

#### 4.1.2 交互式 config 编辑器(`--interactive` / `-i`)

避免每次手敲 `--set` 一长串或编辑 JSON——三个子命令都支持交互模式。**显式 opt-in**(避免脚本意外阻塞):

```powershell
qsanguosha-trainer.exe selfplay -c configs/standard_8p.json -i
```

界面**全中文**(纯 stdin/stdout,无新依赖,跨平台)。注意:JSON 字段名(`n_episodes` 等)保持英文——那是配置文件实际的 key,中文仅作显示标签:

```
已加载配置:configs/standard_8p.json

=== 配置编辑器 ===
 1) mode               游戏模式      : identity
 2) n_episodes         对局数        : 10000
 3) seed               随机种子      : 42
 4) shard_size         分片大小      : 1000
 5) output_dir         输出目录      : runs/default
 6) packs              启用扩展包    : [standard, maneuvering, wind, ...] (共 8 个)
 7) variant_mix        人数变体      : 8 种变体,权重合计 1.00         → 子菜单
 8) ai_assignment_default  默认 AI   : smart
 9) compression        压缩设置      : gzip / 等级 1                  → 子菜单
10) snapshot_filter    快照过滤      : false

[数字] 编辑字段   [s] 保存到文件   [r] 开始运行   [d] 试运行   [q] 退出
> 2
n_episodes(对局数,整数,当前=10000,范围=[1, 10000000]):5000
✓ 已更新

> 7
=== variant_mix 人数变体(8 种) ===
 1) 5 人   身份=1主+1忠+2反+1内   权重=0.20
 2) 6 人   身份=1主+1忠+3反+1内   权重=0.10
 ...
[数字] 编辑   [a] 新增   [d] 删除   [n] 归一化权重   [b] 返回上级
> b

> s
保存到:configs/run_2026_05_15_test_a.json
✓ 已保存(3 个字段与 base.json 不同)

> r
开始运行? [Y/n]:y
[开始 self-play,第 1/5000 局 ...]
```

**功能要点**:

- **全中文界面**:菜单、提示、校验报错、确认对话一律中文;仅 JSON 字段名(key)保留英文
- **`s` 保存到文件**:把交互式编辑结果存成新 JSON,**把临时 session 沉淀成可复现 config**——交互式与 CLI/JSON 路线的桥梁
- **`d` 试运行**:打印 effective config + 校验,不跑
- **编辑时即时校验**:`n_episodes:-5` → `❌ 必须 ≥ 1`,要求重输
- **子菜单复用 menu controller**:packs / variant_mix / compression 等复合字段递归编辑
- **与 CLI override 兼容**:`--n-episodes 5000 -i` 进入交互前 n_episodes 已是 5000(显示为当前值);交互式编辑视为"最高优先级 override"

**优先级链(完整)**:
```
base.json  <  后续 -c  <  --set  <  命名 flag  <  交互式编辑
```

**实施 ~250 行**,新组件 `cli/interactive_editor.{h,cpp}`,纯 std::cin/std::cout。

### 4.2 关键依赖关系

```
                  ┌─────────────────────────┐
                  │   main / cli sub-cmds   │
                  └────┬───────────┬────────┘
                       │           │
                ┌──────▼──┐    ┌──▼─────┐
                │ Config  │    │ Schema │
                └────┬────┘    │Builder │
                     │         └───┬────┘
                     │             │
        ┌────────────▼────────────▼──────────┐
        │  SelfPlayLoop / EvaluateLoop       │
        │   ├─ uses GameModeAdapter          │
        │   ├─ creates LuaAI / OnnxAI        │
        │   ├─ subscribes EpisodeRecorder    │
        │   └─ calls Room::run()             │
        └────────────┬───────────────────────┘
                     │
            ┌────────▼─────────┐
            │ SnapshotWriter   │
            │ ManifestStore    │
            └──────────────────┘

        ┌──────────────────────────┐
        │  QSan Engine + Room +    │  ← 来自 engine.pri,本 spec 范围内仅
        │  ServerPlayer + LuaAI    │    新增 Room signals,无其他改动
        └──────────────────────────┘
```

### 4.3 各组件职责一句话

| 组件 | 职责 |
|---|---|
| `ConfigLoader` | 解析 base config(JSON)+ 后续 -c 文件 + `--set` + 命名 flag,按优先级 merge,校验 effective config,打印到 stdout(详见 §4.1.1) |
| `SchemaBuilder` | 启动时遍历 `Engine.packages` 派生 card/general/skill/action registry,算 hash |
| `VariantSampler` | 每局开始按 weight 抽一个 variant,决定 n_players + role 分布 |
| `IdentityModeAdapter` | `setupRoom`(发身份/选将)+ `isGameOver` + `computeRewards` |
| `OnnxAI` | TrustAI 子类;ONNX 推理获 logits → ActionEncoder 解码合法动作 |
| `ActionEncoder` | 双向:state → tensor(推理时)/ Room askFor 上下文 → action_id(落库时) |
| `OnnxSession` | ONNX Runtime C API 薄包装,负责 session 生命周期 + dynamic shape 推理 |
| `EpisodeRecorder` | 订阅 Room 信号 + 维护 in-memory episode 缓冲 + 局终交给 SnapshotWriter |
| `SnapshotWriter` | 按 N 局/shard 流式 gzip,rotate JSONL.gz |
| `ManifestStore` | SQLite:每局一行 (game_id, started, ended, variant, outcome_json, shard, byte_offset) |
| `ResultEvaluator` | 累计胜率 + Wilson CI + 写 runs.sqlite + 控制台报告 |

---

## 5. 依赖

### 5.1 新增运行时依赖

**ONNX Runtime**(C API):
- 来源:微软官方预编译 release(<https://github.com/microsoft/onnxruntime/releases>)
- 许可:MIT(GPL-3.0 兼容,可向上游贡献)
- 大小:~30 MB lib + headers
- 放置:`lib/win/onnxruntime/`(参照现有 `lib/win/MinGW64/` 风格)
- **不进入主 exe** —— 仅 `trainer.pro` 链接

### 5.2 新增编译时依赖

**Qt SQL** (`QT += sql`,driver: `QSQLITE`):
- Qt 5.x 自带 `QSQLITE` driver,无新外部依赖
- 仅 `trainer.pro` 启用,主 .pro 不变

### 5.3 Python 侧依赖

`tools/training/requirements.txt`(供 contributor 自行 `pip install`):
```
torch>=2.0
pandas>=2.0
pyarrow>=14
numpy>=1.24
onnx>=1.15
```

不写到主 .pro 任何地方,不影响 C++ 构建。

---

## 6. Schema 派生与 Pack 配置

### 6.1 v1 初始 packs

```json
"packs": ["standard", "maneuvering", "wind", "fire", "thicket", "mountain", "yjcm", "yjcm2012"]
```

包名对应 `src/package/` 下文件名(去掉 `-cards` / `-generals` 后缀)与 `Engine` 内部注册名。

### 6.2 派生流程

`SchemaBuilder` 启动时:

1. 调 `Sanguosha->getPackage(pack_name)` 取每个启用的 Package 对象
2. 遍历 `Package::cards`、`Package::generals`、`Package::related_skills`,按字典序排序
3. 给每张牌 / 武将 / 技能分配 **递增整数 ID**,**append-only**(老 ID 永不重排)
4. 派生 `action_space_size`:`{pass, use_card_X_target_Y, respond_card_X, choose_option_K}` 全枚举
5. 派生 `feature_vector_size`:见 §7.3
6. 算所有 registry 内容的 SHA256 取前 16 hex,作为 `schema_hash`
7. 写 `schema_<hash>.json`

**ID append-only 纪律**:加新 pack 时,新增内容的 ID 一律追加到现有最大 ID 之后,旧 ID 位置不变。这是 head expansion(术语见 §13)能复用旧 NN 权重的前提。

### 6.3 schema_<hash>.json 内容

```json
{
  "schema_version": 1,
  "schema_hash": "a1b2c3d4e5f60718",
  "generated_at": "2026-05-15T10:30:00Z",
  "packs": ["standard", ...],
  "card_registry": {
    "0": {"name": "sha", "suit": "club", "number": 7, "type": "basic", "pack": "standard"},
    "1": {"name": "shan", "suit": "heart", "number": 2, "type": "basic", "pack": "standard"},
    ...
  },
  "general_registry": {
    "0": {"name": "caocao", "kingdom": "wei", "max_hp": 4, "gender": "male", "pack": "standard"},
    ...
  },
  "skill_registry": {
    "0": {"name": "jianxiong", "owner_general": 0, "type": "triggered", "pack": "standard"},
    ...
  },
  "action_space": {
    "size": 1024,
    "encoding": "categorical",
    "ids": [
      {"id": 0, "verb": "pass"},
      {"id": 1, "verb": "use_card", "card_id": 0, "target_relative_seat": 0},
      ...
    ]
  },
  "feature_layout": {
    "per_player_size": 128,
    "global_size": 64,
    "fields": [...]   // 详见 §7.3
  }
}
```

### 6.4 `.onnx` 与 schema 绑定

每个 `.onnx` 模型文件**必须同目录有同名 `.schema.json`**(例:`v1.onnx` + `v1.schema.json`)。OnnxAI 加载时:
1. 读 `.schema.json` 取出 `schema_hash`
2. 与当前 trainer 启动时派生的 schema hash 比对
3. 不一致则**拒绝加载并报错**——避免"用对的模型读错的数据"

---

## 7. 数据契约

### 7.1 Snapshot JSONL 格式

每条记录(JSON 一行,文件 gzip 压缩):

```json
{
  "schema_version": 1,
  "schema_hash": "a1b2c3d4e5f60718",
  "game_id": "uuid-...",
  "decision_id": 42,
  "actor_seat": 3,
  "askfor": {
    "type": "askForResponse",
    "pattern": ".|.|.|hand|jink",
    "prompt": "@askfor-jink",
    "optional": false
  },
  "state": {
    "phase": "play",
    "current_player_seat": 3,
    "deck_top_5": [card_id, ...],
    "deck_size": 87,
    "discard_pile_size": 21,
    "players": [
      {
        "seat": 0,
        "general_id": 5,
        "role": "lord",
        "hp": 3,
        "max_hp": 4,
        "alive": true,
        "handcards": [card_id, ...],
        "equips": {"weapon": card_id, "armor": null, "horse_plus": null, "horse_minus": null},
        "judging_zone": [card_id, ...],
        "marks": {"@mark_name": count, ...},
        "skills_active": ["skill_id", ...]
      },
      ... // 共 n_players 个
    ]
  },
  "action": {
    "verb": "use_card",
    "card_id": 17,
    "subcards": [],            // 视为技下的子牌组合
    "target_seats": [5]
  }
}
```

每局结束追加一条 `outcome` 类型记录:
```json
{
  "schema_version": 1,
  "game_id": "uuid-...",
  "decision_id": null,
  "type": "outcome",
  "winners_seats": [0, 1],
  "winners_role": "loyalist",
  "rewards": {"0": 1.0, "1": 1.0, "2": -1.0, ...}
}
```

### 7.2 SQLite manifest schema

```sql
CREATE TABLE episodes (
    game_id          TEXT PRIMARY KEY,
    run_id           TEXT NOT NULL,
    schema_hash      TEXT NOT NULL,
    started_at       TIMESTAMP NOT NULL,
    ended_at         TIMESTAMP,
    n_players        INTEGER,
    role_distribution JSON,
    n_decisions      INTEGER,
    outcome_role     TEXT,        -- 'lord' / 'rebel' / 'renegade' / 'loyalist'
    outcome_json     JSON,
    shard_file       TEXT,
    byte_offset      INTEGER,
    byte_length      INTEGER
);

CREATE INDEX idx_run_role ON episodes(run_id, outcome_role);
CREATE INDEX idx_schema   ON episodes(schema_hash);

CREATE TABLE runs (
    run_id           TEXT PRIMARY KEY,
    config_json      JSON NOT NULL,
    config_hash      TEXT NOT NULL,
    started_at       TIMESTAMP NOT NULL,
    ended_at         TIMESTAMP,
    n_episodes_target INTEGER,
    n_episodes_done   INTEGER,
    seed             INTEGER,
    trainer_version  TEXT
);
```

### 7.3 Feature Layout(NN 输入)

NN 输入张量布局,**每个 player 一个 token**(用于 Set Transformer):

```
per_player_token = concat(
    one_hot(general_id, |generals|),       # ~|generals| 维
    one_hot(role, 4),                       # lord/loyal/rebel/renegade,可掩盖
    normalized(hp / max_hp),                # 1 维
    normalized(max_hp),                     # 1 维
    bag_of_cards(handcards, |cards|),       # |cards| 维(每张牌一个 0/1 计数)
    bag_of_cards(equips_weapon),            # |cards| 维
    bag_of_cards(equips_armor),             # |cards| 维
    bag_of_cards(equips_horse_plus),        # |cards| 维
    bag_of_cards(equips_horse_minus),       # |cards| 维
    bag_of_cards(judging_zone),             # |cards| 维
    bag_of_skills(active_skills),           # |skills| 维
    seat_position_relative,                 # 1 维(相对 actor)
    distance_to_actor,                      # 1 维
    is_actor_self,                          # 1 维(0/1)
    is_alive,                               # 1 维
)
```

全局信息单独一个"global token":

```
global_token = concat(
    bag_of_cards(deck_top_5),
    normalized(deck_size),
    normalized(discard_pile_size),
    one_hot(phase, 7),
    variant_descriptor: [n_players, n_lord, n_loyal, n_rebel, n_renegade],
    pack_mask: bit_vector(|pack_universe|),
    schema_version,
)
```

实际维度由 `SchemaBuilder` 派生,代码与 schema_<hash>.json 中 `feature_layout` 字段一致。**模型文件、preprocess.py、action_encoder.cpp 三处必须始终引用同一份 schema**——schema_hash 校验是保险栓。

### 7.4 Action Space(NN 输出)

参考 §6.3 `action_space.ids`。NN 输出为 logits 向量,长度 = action_space.size。

OnnxAI 推理流程:
1. ActionEncoder 把当前 state 编码成 tensor
2. OnnxSession 推理获得 logits
3. ActionEncoder 根据当前 askFor 上下文构造 **legal action mask**(把不合法的 action 位置 logits 设为 -inf)
4. 在 mask 后的 logits 上 sample 或 argmax(评估时 argmax,RL 自对战时 sample,v1 默认 argmax)
5. 解码回 Room 期望的 `Card *` / `QString` 等具体类型

---

## 8. Python 侧

### 8.1 `tools/training/preprocess.py`(~50 行)

输入:`episodes/run_xxx/manifest.sqlite` + `*.jsonl.gz`
输出:`dataset/train.parquet` + `dataset/val.parquet`

职责:
1. 按 `manifest.sqlite` 选要训的 game_id 集合(含按 outcome_role / variant 切片能力)
2. 按 byte_offset 从对应 .jsonl.gz 拉记录
3. 上帝视角 state → 投影成 N 份 actor-view obs(每个 actor 一份)
4. 每条 (obs, action_taken_by_this_actor_when_active, reward_for_this_actor) 写一行 Parquet
5. 80/20 切 train / val

**关键**:perspective 投影逻辑写在 Python 不写在 C++,迭代成本低。

### 8.2 `tools/training/train.py`(~250 行)

参数化 config:
```yaml
hidden_dim: 256
n_attention_heads: 4
n_layers: 3
batch_size: 256
lr: 3e-4
n_epochs: 50
schema_path: episodes/run_xxx/schema_a1b2c3d4.json
data_path: dataset/
output_dir: checkpoints/
```

流程:
1. 读 schema 决定 input/output 维度
2. 实例化 Set Transformer model
3. PyTorch DataLoader 流式读 Parquet
4. cross-entropy loss(行为克隆)
5. 每 epoch 末跑一次 validation + sanity check(见 §10.2)
6. 保存 checkpoint;最佳 val loss 的 checkpoint 导 ONNX

### 8.3 `tools/training/export_onnx.py`(~40 行)

PyTorch checkpoint → ONNX,**dynamic axes 配置 players 维度可变**:
```python
torch.onnx.export(
    model, dummy_inputs,
    "v1.onnx",
    input_names=["per_player_tokens", "global_token", "action_mask"],
    output_names=["action_logits"],
    dynamic_axes={"per_player_tokens": {0: "n_players"}}
)
```

同时 dump 同名 `.schema.json`(从训练时用的 schema 拷过来)。

### 8.4 包装脚本 `tools/training/run-selfplay.ps1`

```powershell
# 启动单 worker self-play
param([string]$Config = "configs/standard_8p.json",
      [int]$Seed = 42)

$ErrorActionPreference = "Stop"
$exe = "build_mingw\debug\qsanguosha-trainer.exe"  # 或 release
& $exe selfplay -c $Config --seed $Seed
```

对应的 `run-selfplay.sh`(Linux/macOS contributor 用)同等内容。

---

## 9. Configuration JSON Schema

### 9.1 `selfplay` config 示例

```json
{
  "mode": "identity",
  "packs": ["standard", "maneuvering", "wind", "fire", "thicket", "mountain", "yjcm", "yjcm2012"],
  "variant_mix": [
    {"n_players": 5,  "roles": {"lord":1,"loyal":1,"rebel":2,"renegade":1}, "weight": 0.20},
    {"n_players": 6,  "roles": {"lord":1,"loyal":1,"rebel":3,"renegade":1}, "weight": 0.10},
    {"n_players": 7,  "roles": {"lord":1,"loyal":2,"rebel":3,"renegade":1}, "weight": 0.10},
    {"n_players": 8,  "roles": {"lord":1,"loyal":2,"rebel":4,"renegade":1}, "weight": 0.20},
    {"n_players": 9,  "roles": {"lord":1,"loyal":2,"rebel":5,"renegade":1}, "weight": 0.10},
    {"n_players": 10, "roles": {"lord":1,"loyal":3,"rebel":4,"renegade":2}, "weight": 0.10},
    {"n_players": 10, "roles": {"lord":1,"loyal":3,"rebel":5,"renegade":1}, "weight": 0.10},
    {"n_players": 10, "roles": {"lord":1,"loyal":3,"rebel":6,"renegade":0}, "weight": 0.10}
  ],
  "n_episodes": 10000,
  "ai_assignment_default": "smart",
  "output_dir": "episodes/run_2026_05_15_001",
  "shard_size": 1000,
  "compression": {"format": "gzip", "level": 1},
  "snapshot_filter": false
}
```

### 9.2 `evaluate` config 示例

```json
{
  "mode": "identity",
  "packs": [...],
  "variant_mix": [...],
  "n_episodes": 1000,
  "ai_assignment_pattern": "single_nn_seat_random",
  "ai_assignment_default": "smart",
  "model_path": "models/v1.onnx"
}
```

`ai_assignment_pattern` 支持的预定义模式:
- `"all_smart"`:全 SmartAI baseline 测试
- `"all_nn"`:NN-vs-NN(v2 RL self-play 用)
- `"single_nn_seat_random"`:每局随机 1 个座位是 NN,其余 SmartAI(评估推荐)
- `"single_nn_seat_K"`:固定 K 号座位是 NN(变体均衡评估)

**evaluate 模式下的 variant_mix**:`variant_mix` 字段在 evaluate 中仍生效——按 weight 抽 variant 决定每局怎么发。如果只想评估单一 variant,把对应 variant 的 `weight` 设 1.0、其余设 0 即可。这样**同一份 config 可以同时驱动训练数据采集与评估**,避免维护两套对齐困难的 config。

### 9.3 v1 边界检查

trainer 启动时校验:
- `mode` 必须是 `"identity"`(v1 只支持身份局)
- 每个 `packs` 元素必须在 Engine 已加载的包中
- `variant_mix` 权重必须求和 ≈ 1.0(±0.01 tolerance)
- 每个 variant 的 `roles` 数加 lord 必须等于 `n_players`
- 每个 variant 的 `n_players` 必须 ∈ [2, 10]

不满足直接 fatal 退出,不要 silent fix。

---

## 10. 验证与成功标准

### 10.1 v1 验收(必须全部满足)

| 验收项 | 检验手段 |
|---|---|
| 主 `QSanguosha.exe` 行为零变化 | 现有 GUI / -server / -manual 路径手测 + 可复现的 smoke test(后续 plan 阶段定) |
| `qsanguosha-trainer.exe selfplay` 能跑通 100 局不崩溃 | 直接跑 |
| 输出 JSONL.gz + manifest.sqlite 文件完整 | manifest.sqlite 中 episodes 数 == 100;每条记录 byte_offset 能正确 seek 到 JSONL.gz |
| `dump-schema` 输出的 schema_hash 在同 config 下稳定 | 多次跑结果 byte-equal |
| `evaluate` 能加载 .onnx 跑通 100 局 | 用 stub model(随机初始化)即可,先验证 pipeline |
| Python preprocess.py 把 100 局 → Parquet | 抽样 5 行人工 review 字段对得上 |
| Python train.py 跑 1 epoch loss 下降 | 训练初始 loss > 训练末 loss(即使绝对值不达标) |
| `evaluate` 得到的胜率有 Wilson CI 输出 | 控制台 print 包含 `[X.X%, Y.Y%]` 格式 |

### 10.2 自动化合理性检查(train.py 内置)

每次训练完毕自动跑,**用户不需要读模型代码即可判断"训练是否真的有效"**:

```python
# train.py 内部
def sanity_check(trained_model, eval_episodes=200):
    win_trust   = simulate("trust",   n=eval_episodes)  # TrustAI:QSan 现成的最弱 baseline
    win_smart   = simulate("smart",   n=eval_episodes)
    win_trained = simulate(trained_model, n=eval_episodes)

    print(f"TrustAI win rate:      {win_trust:.1%}   (rule-of-thumb floor)")
    print(f"SmartAI win rate:      {win_smart:.1%}   (teacher baseline)")
    print(f"Trained NN win rate:   {win_trained:.1%}")

    assert win_trained > win_trust * 1.3, \
        "❌ NN 没学到东西,pipeline 有 bug。检查:数据格式 / loss 函数 / 模型输出 / action_mask"
    print("✅ NN 显著强于 TrustAI,pipeline 通了")

    if win_trained > win_smart * 0.8:
        print("🎉 NN 接近 teacher 水平(SmartAI 80%+)")
    elif win_trained > win_smart * 0.5:
        print("⚠️ NN 仅达 teacher 50-80%,可能需要更多数据 / epoch")
    else:
        print("⚠️ NN 远弱于 teacher,可能存在欠拟合或数据问题")
```

注:
- `simulate(...)` 实际通过 `subprocess.run(["qsanguosha-trainer", "evaluate", ...])` 调用,**Python 不直接跑游戏**
- 用 **TrustAI 而非纯随机 AI 作为下限基线**——TrustAI 是 QSan 现有最弱启发式(`src/server/ai.cpp`),无需额外实现。NN 训练正常时应能显著超过它(TrustAI 大约就是"挂机模式"的水平)
- 不专门实现 RandomAI:多写一个 AI 子类没必要,且 random 在合法 mask 下表现可能高于纯随机直觉(因为 mask 已经排除了非法动作)

### 10.3 v1 不要求

- NN 必须超过 SmartAI(那是 v2/v3 目标)
- 训练时间 < 某阈值(不卡时间)
- 模型大小 < 某阈值
- 跑通 10 万局(100 局即可验证 pipeline)

---

## 11. 未来工作(明文 out-of-scope)

| 项 | 推迟到 | 备注 |
|---|---|---|
| 多 worker 并行 self-play | v1.1 | 需先审 `Sanguosha` 单例 + `qrand()` 全局种子 |
| Snapshot 启发式过滤 | v1.1 | 先靠 Python 离线分析"哪些是 forced",验证后下推 |
| 后台写线程 | v1.1 | snapshot_writer.cpp 先留接口,实施单线程 |
| `Room::enumerateLegalActions` | v1.1+ | 引擎驱动 forced 判断,需把 askFor 内部合法性检查抽出 |
| RL 自对战微调 | v2 | PPO / A2C,需先做 reward shaping |
| MCTS 树搜索 | v2+ | 需 deterministic Room 状态克隆 |
| Set Transformer → 更大模型 | v2 | 视 v1 训练效果决定 |
| 暗将 / 双武 finetune | v1.x | 同 schema 加 obs mask |
| 1v1 / 2v2 / 3v3 / 国战 / 虎牢关 / KOF | 各自独立 milestone | 奖励结构不同,独立模型 |
| 加新 pack 流程文档(head expansion) | 实际加包时 | 流程已在本 spec §6 锚定,执行细节按需补 |

---

## 12. 风险与对策

| 风险 | 影响 | 对策 |
|---|---|---|
| ID append-only 纪律被破坏 | 老模型权重错位失效 | (1) `SchemaBuilder` 内置 ID 排序检验 (2) v1 起把每次派生的 schema_<hash>.json check in 到 git,做权威参照 (3) 加新 pack 的 PR 必须附"schema diff 报告"显示只有追加 |
| Set Transformer 训练不收敛 | v1 验收失败 | (1) 自动化 sanity check 早发现早回滚 (2) 起步用极小数据(1000 局)/ 极小模型(1 层 / 64 dim)快速验证 pipeline (3) Claude 直接 debug:loss 曲线、梯度范数、attention 模式可视化 |
| Python contributor 缺失 | trainer C++ 写完没 train.py 配合 | 不再是风险——v1 Python 侧由 Claude 实现,user 验证;不依赖外部 contributor |
| 上游不接受 Room signals 改动 | 整个方案受阻 | (1) 先发 RFC issue 讨论 (2) 备选方案:在主 .pro 加 `CONFIG+=trainer_hooks` 开关,默认关,只在编 trainer 时启用 |
| ONNX Runtime 在 MinGW 下链接问题 | trainer 编不出来 | (1) 优先用官方 Windows MinGW 预编译 release (2) 若官方无 MinGW 版,降级用 onnxruntime 静态库 + 自编 (3) 终极退路:推迟 ONNX 推理到 v1.1,v1 仅做 self-play 数据导出 |
| 2-4 人局 SmartAI 质量太差导致 NN 学到坏策略 | NN 在低人数表现差 | (1) variant_mix 默认 weight 偏向 5-10p (2) v1 文档明确"2-4p experimental" (3) Python preprocess 提供按 n_players 切片能力,用户可只训 5-10p 子集 |
| schema_hash 变动导致旧数据失效 | 加任何新 pack 都重新跑 self-play | 部分缓解:Python preprocess 支持"读老 schema 数据 + 转新 schema 兼容子集",但**无 1:1 兼容**——这是 head expansion 路线的固有约束 |

---

## 13. 术语表

| 术语 | 解释 |
|---|---|
| **NN** (Neural Network) | 神经网络,一种机器学习模型,由若干"层"组成,每层做矩阵乘+激活函数 |
| **MLP** (Multi-Layer Perceptron) | 最简单的 NN,几层全连接层堆叠。1980 年代技术,小、快、笨 |
| **Transformer** | 2017 年发明的 NN 架构,核心是 attention 机制。现代主流大模型(ChatGPT/Claude/etc.)的基础 |
| **Set Transformer** | Transformer 的变种,处理"无序集合"输入。**让一个模型同时支持 2-10 玩家的关键** |
| **Attention** | NN 中的一种机制,让模型每个位置能"看到"其他位置并加权,学位置间的关系 |
| **Logits** | NN 最后一层的原始输出(未经 softmax),通常代表"每个候选选项的得分" |
| **Embedding** | 把离散符号(卡牌 id / 武将 id 等)映射到稠密向量,模型通过它表示"这是什么牌"的语义 |
| **Action Space** | 模型可选动作的集合。本项目 ~1024 维,每个 action 对应一种"出/响应/选择"的具体操作 |
| **Action Mask** | 对每个决策点,把不合法的 action 位置 logits 设为 -inf 强制 NN 不选,确保 NN 输出始终合法 |
| **BC** (Behavior Cloning) / 模仿学习 | 让 NN 学"在 state X 时,teacher 选了 action A",训练目标 = 模仿 teacher。v1 用此 |
| **RL** (Reinforcement Learning) / 强化学习 | NN 通过自己尝试 + 环境反馈 reward 学习,不需要 teacher。v2+ 用 |
| **Self-play** | NN 跟自己(或自己旧版本)对战采集数据,RL 标准做法 |
| **Teacher** | 模仿学习中被模仿的"老师"。本项目 v1 teacher = SmartAI |
| **PPO / A2C** | 两种主流 RL 算法。v2 候选 |
| **MCTS** (Monte Carlo Tree Search) | 蒙特卡洛树搜索,在决策时模拟若干步推算最优动作。AlphaGo 风格 |
| **ELO** | 棋类用的等级分,用来量化 AI 强度。+200 ELO ≈ 65% 胜率优势 |
| **Wilson CI** | 二项分布胜率的统计置信区间,比朴素 ±1σ 在小样本下更准 |
| **ONNX** | Open Neural Network Exchange,一种跨框架的 NN 模型文件格式。PyTorch 训练 → 导出 .onnx → C++ 用 ONNX Runtime 推理 |
| **Head Expansion** | NN 模型扩词表的标准技巧——加新卡牌 / 新武将时,embedding 表追加新行,policy head 追加新列,其余权重原样复用,finetune 几个 epoch 即可 |
| **Finetune** / 微调 | 在已训好的模型基础上继续训少量 epoch 适应新数据,不从零开始 |
| **Checkpoint** | 训练过程中保存的模型权重快照 |
| **Epoch** | 训练数据被完整过一遍称一个 epoch |
| **Loss** | 训练时用来量化"NN 输出与目标差多远"的标量,目标是最小化它 |
| **Cross-Entropy Loss** | 分类任务的标准 loss 函数,用于"NN 应该选 action A 但选了 B" 的惩罚计算 |
| **Adam** | PyTorch 默认优化器,几乎所有现代 NN 训练都用它 |
| **Set Transformer 之于 MLP** | 对变长输入(2-10 玩家),Set Transformer 原生支持,MLP 必须 zero-pad 到固定长度 + 加 mask 告诉模型 padding 位是假的——MLP 浪费 ~30% 模型容量学"忽略 padding" |
| **Pack Mask** | 输入特征中的一段 bit vector,告诉 NN "本局启用了哪些扩展包"。同一个模型推理时切 mask 即可适应不同包组合 |
| **Sanity Check** | 自动化的"训练是否真的有效"基线测试,常见做法:训练后跑评估,胜率必须显著高于随机基线 |

---

## 14. 实施路径建议(供 writing-plans 参考)

建议拆成约 8 个 sub-plan,顺序大致:

1. **build system 重构**:抽 `engine.pri`,主 `.pro` 改 include,trainer.pro 占位空跑
2. **Engine signals 注入**:Room.h/cpp 加 8 个 signals + emit
3. **基础组件**:Config / SchemaBuilder / Schema / VariantSampler
4. **存储层**:SnapshotWriter / ManifestStore + 单元测试
5. **mode + selfplay loop**:IdentityModeAdapter + SelfPlayLoop + EpisodeRecorder
6. **CLI + selfplay 子命令端到端**:能跑 100 局产出文件(还没 ONNX)
7. **ONNX 集成**:OnnxSession / ActionEncoder / OnnxAI + evaluate 子命令
8. **Python 侧**:preprocess.py + train.py(Set Transformer + behavior cloning)+ export_onnx.py + sanity check

每个 sub-plan 独立 PR-able。

---

## 15. v1 之后的演进路线

§11 表把每个 out-of-scope 项标了"推迟到哪个版本",此节把这些项**重新组织成完整里程碑**,让"v1 之后做什么"有清晰路径。**这是建议性而非约束性**——v1 完成后视实际效果与时间预算微调。

### v1.1 — 基础设施补齐(承接 v1,无新功能)

**目的**:把 v1 留下的"先做单线程 / 全记录" 的简化决策升级为生产级。

| 项 | 来自 | 验收 |
|---|---|---|
| 多 worker 并行 self-play | §11 | 4 worker 跑 100 局无数据损坏,manifest 合并正确 |
| 后台写线程(snapshot 写入与游戏线程解耦) | §12 风险 | trainer 总开销从 +15% 降到 +5% |
| Snapshot 启发式过滤 | §11 | 基于 v1 全记录数据离线分析,启用后数据量减 ~10% 训练效果不降 |
| `Room::enumerateLegalActions` 引擎驱动 forced 判断 | §11 | 替代 Python 启发式 |

**预估周期**:1-2 个月。

### v1.2 — 第一版稳定 baseline 模型

**目的**:完成"训出能用的 NN" 这一可量化里程碑。v1 只验证 pipeline,v1.2 验证模型本身。

- 10 万局规模数据集
- 训出 NN-v1.onnx,与 SmartAI 量化对比(目标 ±50 ELO)
- 引入 SP / OL / 神话再临 等热门 packs(用 head expansion finetune)
- 完整 README:数据下载链接、训练命令、复现步骤
- **训练时按 epoch 5/20/50 各导出一份 checkpoint .onnx**(为 v1.3 多 checkpoint 难度方案备料)

**预估周期**:2-3 个月(主要在调超参 + 训练时间)。

### v1.3 — 主程序 NN AI 集成(玩家可用)

**目的**:**让玩家在主 GUI 里能选 NN AI 进入实战**。v1.2 之前 NN 只活在 trainer 进程里;v1.3 完成后才真正接通"训练成果 → 玩家"这条路径。

**前置依赖**:v1.2(没模型谈不上集成)。**不阻塞 v2**——v2 训出新模型自动可被 v1.3 UI 加载。

| 项 | 实现 | 验收 |
|---|---|---|
| `OnnxAI` 移到 engine.pri 共享层 | 从 trainer/ 提到 src/server/onnx_ai.{h,cpp},engine.pri 加 SOURCES,trainer.pro 不再独占 | 主 exe / trainer exe 均能 link |
| 主 exe 链 ONNX Runtime | QSanguosha.pro 加 ONNX Runtime lib path,deploy 脚本拷 DLL,release zip 大小 +30MB | release zip 完整可启动 |
| `models/` 目录扫描 | 启动时扫 `models/*.onnx`,同名 `.schema.json` 校验通过才列出 | 投放/移除 .onnx 即时反映 UI |
| **难度方案 1:温度 sampling** | OnnxAI 加 `setTemperature(double)`,推理时 `logits / T`;预设三档(简单 T=2.0 / 普通 T=1.0 / 困难 T=0.1) | 同模型不同 T 下 NN-vs-SmartAI 胜率单调变化 |
| **难度方案 2:多 checkpoint** | UI 选 easy/medium/hard 加载对应 .onnx(基于 v1.2 备料的三个 checkpoint) | 三个 checkpoint 的胜率呈梯度 |
| 难度二维选择 UI | 6 档预设(3 checkpoint × 2 温度档),或拆"模型 + 温度滑块"两栏 | 视 UI 容量在 plan 阶段定 |
| Connection dialog / 房间设置加"AI 类型"下拉 | TrustAI / SmartAI / NN-{model_name}-{difficulty} | 玩家可逐座位配置 AI 类型 |

**预估周期**:1-2 个月(主要在 UI 与 deploy 调试)。

### v2 — 超越 SmartAI(RL 自对战)

**目的**:让 NN 真正强于 teacher。

- RL 算法(PPO 或 A2C)框架接入
- NN-vs-NN self-play 数据循环
- Reward shaping(身份局如何定义中间奖励)
- 模型规模升级(更大 Set Transformer 或加 value head)
- 目标:NN 比 SmartAI 强 **+200 ELO**(经典定义:65% 胜率)

**预估周期**:4-6 个月。**这是项目第一个"AI 真的变强了" 的 milestone**。

### v2.x — 模式扩展(并行子里程碑)

**目的**:让 NN 覆盖身份局之外的常见模式。每个子项独立,可并行也可串行。

| 子里程碑 | 训练策略 | 备注 |
|---|---|---|
| v2.1 暗将 / 双武 | 同 schema + obs mask,从 v2 模型 finetune | 1-2 周/项 |
| v2.2 1v1 / 2v2 / 3v3 | 独立模型,backbone 可从 v2 init | 2-4 周/项 |
| v2.3 虎牢关 / KOF | 独立模型,奖励结构特殊 | 3-4 周/项 |

### v3 — 高级技术 + 完整覆盖

**目的**:技术栈升级 + 覆盖最后的复杂模式。

- **MCTS 接入**:NN policy + value 作 MCTS prior,MCTS 做搜索 → AlphaZero 风格
- **国战**:完全独立模型(势力系统、明暗将、合纵)
- **可解释性 / 教学辅助**:NN 决策的事后解释,作复盘工具
- **LLM 解说**(可选):接 LLM 把 NN 行动序列翻译成自然语言战报

**预估周期**:不规划具体时间,看 v2 完成后实际状态决定。

### 路线图视图

```
v1 (本 spec)                  ←── 你在这里
  └─ pipeline 通,trainer 能跑 self-play 与 evaluate

v1.1 基础设施补齐
  └─ 多 worker / 后台写线程 / 启发式过滤

v1.2 第一版 baseline 模型
  └─ 10 万局 / NN ±50 ELO of SmartAI / 扩 packs / 备多 checkpoint

v1.3 主程序 NN AI 集成 ★ 玩家首次可用 NN
  └─ 主 exe 链 ONNX / UI AI 选择 / 温度 + checkpoint 二维难度

v2 RL 自对战
  └─ NN > SmartAI +200 ELO

v2.x 模式扩展(并行子项,与 v3 不冲突)
  ├─ v2.1 暗将 / 双武
  ├─ v2.2 1v1 / 2v2 / 3v3
  └─ v2.3 虎牢关 / KOF

v3 高级技术
  ├─ MCTS
  ├─ 国战
  └─ 可解释性 / LLM
```

### 与 §11 表的关系

§11 是"v1 不做什么" 的负面清单(防止 scope 蔓延),§15 是"v1 之后做什么" 的正面规划。两者一对照即可看出每个 out-of-scope 项的归属与依赖。

---

**END OF SPEC**
