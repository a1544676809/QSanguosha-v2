# 测试体系设计 spec

> 状态:已定稿(2026-05-17 brainstorm)
> 关联:`docs/specs/2026-05-15-engine-gui-decouple-design.md`(本测试体系护住其 Plan B 成果)、
> `docs/specs/2026-05-15-trainer-design.md`(trainer P1 / `engine.pri`)。

## 1. 背景与目标

`worktree-trainer-p1-build-system` 分支累积了 trainer P1(`engine.pri` 抽取、trainer sibling exe 骨架)
与引擎 GUI 解耦(Plan A 结构解耦 + Plan B `getDialog` 描述符化)两块工作,共 26+ 个提交,
准备整体并入 `doom`。

仓库**当前零测试设施** —— 没有 `tests/` 工程、没有 QtTest 配置。在把这批重构并入 `doom` 之前,
需要先立一个测试体系,既给已完成的解耦工作上回归护栏,也为后续工作(trainer P2)留下可扩展的测试基座。

**目标**:

1. 立一个标准的 QtTest 单元测试工程,护住 GUI 解耦 Plan B 的描述符化成果。
2. 把已有的 `-selftest` 无头自对战冒烟测试包装成可自动化的「5 人局跑 3 场不崩溃」检查。
3. 二者就绪、跑绿后,把整个分支并入 `doom`。

## 2. 范围

**做**:

- 新建 `tests/` QtTest 单元测试工程,测 `Skill::dialogInfo()` 描述符正确性。
- 新建 `scripts/run-selfplay-test.ps1`,以子进程方式跑自对战测试。
- 给 `-selftest` 加可选 mode 参数,使其能跑 5 人局。
- CLAUDE.md 补测试章节。

**不做**:

- 不追求引擎纯逻辑的大面积单元测试覆盖。QSanguosha 引擎高度耦合(全局单例 `Sanguosha`、
  `Room` 自带线程、对象所有权跨 C++/Lua/信号槽),真正可独立单测的纯函数不多。本期单测
  **聚焦解耦工作产出的、自带边界的单元**(`SkillDialogInfo` 描述符),不铺开。
- 不动 README(用户决定)。
- 不在本 spec 固化 `doom` 合并机制(ff / no-ff / squash);留到合并时与用户定。
- 不引入 CI。「自动化测试」指可一条命令跑、出退出码的形态,不含 CI 流水线搭建。

## 3. 架构总览

测试体系分两块,**快测与慢测分离**(方案 B):

| 块 | 形态 | 性质 | 跑法 |
|----|------|------|------|
| 单元测试 | QtTest 工程 `tests/` | 毫秒级、纯净、自洽 | `qsanguosha-tests.exe` |
| 自对战测试 | PowerShell 脚本 + 游戏 exe 子进程 | 几分钟、依赖 modded 资源 | `scripts/run-selfplay-test.ps1` |

二者性质差异大(运行时长、环境依赖),硬塞一个二进制里每次跑都被慢测拖累,故分开,各管一摊:
单元测试开发期随手跑、秒级反馈;自对战测试合并 `doom` 前跑一次。

## 4. 组件一:`tests/` QtTest 单元测试工程

### 4.1 工程文件 `tests/tests.pro`

与 `trainer/trainer.pro` 同构:

- `include($$PWD/../engine.pri)` —— 复用引擎层共享文件清单。
- `QT = core gui network sql testlib` —— 引入 QtTest(`testlib`),**不链 QtWidgets**。
- 走 headless 构建:复用 trainer 既有的门控宏 `QSAN_TRAINER_BUILD`
  (`src/pch.h` 已据它走 QtGui 分支、不拉 QtWidgets/Qml;测试 exe 直接沿用,
  不另造新宏)。
- crash handler:引擎层 `recorder.cpp` 引用其符号,需与 trainer.pro 一样编入
  `src/util/crashhandler.cpp` 并注入 `QSG_BUILD_ID` 宏(参见 `trainer.pro` 既有写法)。
- 产物固定 `DESTDIR = $$PWD/build`,即 `tests/build/qsanguosha-tests.exe`。

**为何不链 QtWidgets**:单测只读 `Skill::dialogInfo()` 返回的纯数据结构 `SkillDialogInfo`
(`{QString type; QString param;}`,定义于 `src/core/skill.h`,无 Qt GUI 依赖),
不调 `SkillDialogRegistry::dialogFor()`(那才需要 QtWidgets 造 `QDialog`)。

### 4.2 运行环境

测试 exe 跑在**仓库根目录**,使用仓库自带的 `lua/`。

单测只构造 `Engine`、枚举技能、读描述符,**从不开 `Room`、不跑 AI**,因此碰不到
「仓库 `lua/` 运行期 GC 崩溃」这一已知上游缺陷(该缺陷需 AI 真正运行才触发,
见解耦 spec 的发现 2)。单测因此自洽,不依赖部署好的 modded 资源目录。

### 4.3 测试类 `TestSkillDialogDescriptor`

单一 QObject 测试类(QtTest 宏),配套一个 `QTEST_MAIN` 风格入口。三个测试函数:

1. **`engineConstructs()`** —— 构造 `Engine`,断言武将数 `> 0`。冒烟测试,
   顺带护住 trainer P1 的 `engine.pri` 抽取(若文件清单漏文件,引擎多半构造失败或缺内容)。

2. **`dialogDescriptorTypes()`** —— 数据驱动测试(`QTest::addColumn` / `addRow`)。
   一张「技能名 → 应有 type」对照表,**覆盖 Plan B 迁出的每个对话框类各取一个代表 C++ 技能**
   (如 guhuo / juguan / tiansuan 等;具体技能名在实施计划阶段按 `skilldialogregistry.cpp`
   的 type 列表逐一确定)。逐行断言
   `Sanguosha->getSkill(技能名)->dialogInfo().type == 预期 type`。

   **此为核心测试**:`-dialogcheck` 自检只验「`dialogFor()` 不返回 null」,
   不验 type 是否正确 —— 某技能描述符 type 从 `"guhuo"` 误改成 `"juguan"`,
   两者都能造出对话框,`-dialogcheck` 抓不到。本测试把已知技能钉死到其应有 type,
   正好补这个回归缺口。

3. **`nonDialogSkillHasEmptyType()`** —— 抽几个普通的、本就无对话框的技能,
   断言其 `dialogInfo().type` 为空字符串。防「描述符被误塞 type」的反向回归。

### 4.4 跑法与产物

`qsanguosha-tests.exe` 直接运行,输出 QtTest 标准报告;全过退出码 0,有失败非 0。

## 5. 组件二:自对战子进程测试

### 5.1 `-selftest` 改动:支持指定人数

现状:`runSelfTest(int gameCount)` 内写死 `mode = "08p"`(8 人身份局)。

改为 `runSelfTest(int gameCount, const QString &mode)`;`src/main.cpp` 的 CLI 解析
扩展为 `-selftest [N] [mode]`。**默认值仍为 `08p`**(不改现有行为),自对战脚本显式传 `05p`。

`"05p"` 模式已在引擎注册(`engine.cpp` `modes["05p"]`),`Room` 按 `player_count`
自动补满机器人,无需额外改动。

### 5.2 `scripts/run-selfplay-test.ps1`

自对战自动化测试本体。流程:

1. 定位构建好的 `QSanguosha.exe`(优先 `build_mingw_x64/release/`,回退到 worktree 部署目录)。
2. 以子进程启动 `QSanguosha.exe -selftest 3 05p`,**工作目录设为 modded 资源目录**
   (`e:\games\QSanguosha-local__trainer-p1-build-system` 或经 `build-config.ini` /
   参数得到的等价目录)。此处真开 `Room`、真跑 AI,仓库 `lua/` 会撞 GC 崩溃,
   必须用 modded `lua/`。
3. 等子进程结束,断言退出码 0,打印 pass/fail 摘要。
4. 子进程崩溃(非 0 退出 / 崩溃)不会带崩脚本本身 —— 这正是「子进程方式」的价值:
   崩溃隔离,且与将来 trainer 多进程 worker 思路一致。

参数从简:默认 5 人局 3 场。可保留少量可选参数(如 `-Games`、`-Mode`、exe/cwd 路径覆盖),
但不堆开关。

### 5.3 为何 3 场安全

`runOneGame` 每局 `new Room` 从不释放(`~Room` 删运行中的 `RoomThread` 会触发 QThread
致命错误,原设计故意泄漏)。已知单进程连跑约 16 局后撞堆损坏 fail-fast(实测 game 16)。
本测试只跑 3 场,远在上限内,单进程安全。海量对局是 trainer P2 的多进程 worker 的事,不在本期。

## 6. 收尾

- **CLAUDE.md**:在构建章节补一节,说明 `tests/` 工程的构建与运行、`run-selfplay-test.ps1` 的用法。
- **合并 `doom`**:单测跑绿、自对战脚本通过后执行。合并机制(ff / no-ff / squash)
  到合并时与用户敲定,不在本 spec 固化。
- README 不动。

## 7. 文件清单

**新增**:

- `tests/tests.pro` —— QtTest 单元测试工程文件。
- `tests/test_skill_dialog_descriptor.cpp` —— `TestSkillDialogDescriptor` 测试类 + QtTest 入口。
- `scripts/run-selfplay-test.ps1` —— 自对战子进程测试脚本。

**修改**:

- `src/selftest.h` / `src/selftest.cpp` —— `runSelfTest` 增 `mode` 参数。
- `src/main.cpp` —— `-selftest` CLI 解析支持 `[mode]`。
- `CLAUDE.md` —— 新增测试章节。

## 8. 验收标准

- `tests/tests.pro` 能独立 `qmake && make`,产出 `tests/build/qsanguosha-tests.exe`。
- `qsanguosha-tests.exe` 在仓库根运行,三个测试函数全过,退出码 0。
- `dialogDescriptorTypes()` 对照表覆盖 `skilldialogregistry.cpp` 中每个对话框 type 至少一个代表技能。
- `QSanguosha.exe -selftest 3 05p` 能跑(5 人局连跑 3 场),正常结束退出码 0。
- `scripts/run-selfplay-test.ps1` 跑一次能拉起子进程、判定退出码、打印 pass/fail。
- 故意改坏一个技能的描述符 type,`dialogDescriptorTypes()` 能测出失败(验证测试有效性)。
- CLAUDE.md 记录两套测试的构建与运行方式。

## 9. 风险与约束

- **单测 exe 需 `lua/` 等资源**:跑在仓库根即可(repo 自带);因不跑 AI,repo lua 的 GC bug 不触发。
- **自对战测试非自洽**:依赖部署好的 modded 资源目录(repo lua 跑 AI 会崩)。脚本须能定位该目录,
  定位不到则明确报错,不静默失败。
- **对照表维护成本**:`dialogDescriptorTypes()` 的「技能名 → type」表是手工维护的,
  日后新增对话框类型需同步加行。可接受 —— 这正是回归护栏的作用点。
