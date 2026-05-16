---
name: qsanguosha-worktree-dev
description: >-
  QSanguosha-v2 多 worktree 并行开发的完整工作流 —— 创建隔离 worktree、补齐 git worktree
  add 不会带过去的 gitignore 文件(CLAUDE.local.md / tools/swig)、构建测试、用完清理
  部署目录。当用户提到要在新 worktree 里开发某个功能、想并行开发多个功能、
  为某功能新建 worktree、新 worktree 构建报错(尤其找不到 swig/sanguosha_wrap.cxx)、
  或要收尾/清理一个用完的 worktree 时,务必使用本技能。即使用户只说"新开一个分支干活"
  而没明说 worktree,只要意图是隔离开发也应使用。
---

# QSanguosha-v2 多 worktree 并行开发

## 这个技能解决什么

在多个 git worktree 里**并行开发不同功能**时,每个 worktree 都要 build + deploy 才能测。
`scripts\build.ps1` 已经解决了**运行时隔离** —— 它按当前 worktree 自动派生独立部署
目录(`<部署目录>__<worktree文件夹名>`),并且只杀本 worktree 自己的游戏/调试器进程,
worktree 之间互不干扰。

但 **worktree 本身的搭建有坑**:`git worktree add` 只检出 git 跟踪的文件,有两个
gitignore 文件不会带过去 —— 少了它们,要么构建直接失败,要么 Claude 在那个 worktree
里缺少本机上下文。本技能就是把"建 → 补 → 测 → 清"这套流程固化下来,避免每次踩坑。

> `build.ps1` 本身**已入库**(在 `scripts\`),`git worktree add` 会带过去;
> 配置文件 `build-config.ini` 虽 gitignore,但脚本始终去**主 worktree 根**读它,
> 一份配置服务所有 worktree —— 这两样都不用手动补。

## 何时用 / 不用

**用**:新建 worktree 做某功能、并行开发、worktree 首次构建失败、清理用完的 worktree。

**不用**:在主仓库(`F:\Projects\QSanguosha-v2`)直接开发 —— 主 worktree 部署到配置的
部署目录本身,行为照旧,不需要本技能。

## 工作流总览

1. **创建** worktree(`git worktree add`)
2. **补齐** gitignore 不带过去的文件 ← 最容易漏、漏了就构建失败
3. **构建与测试**(`scripts\build.ps1`,自动隔离)
4. **用完清理**(删 worktree + 分支 + 部署目录)

下面把每步的命令写全。把 `<名>` 替换成功能短名(见"命名"一节),`<分支>` 替换成分支名。

## 1. 创建 worktree

worktree 统一建在 `F:\Projects\QSanguosha-v2\.claude\worktrees\` 下(`.claude\worktrees\`
已 gitignore,把 worktree 放这儿不会污染主仓库的 git 状态):

```powershell
cd F:\Projects\QSanguosha-v2
git worktree add .claude\worktrees\<名> -b <分支>
```

也可以用 `superpowers:using-git-worktrees` 技能来建,它处理 git 机制更稳;建完后仍需走
下面第 2 步的项目专属补齐。

### 命名

worktree 的**文件夹名**会被 `build.ps1` 直接拿去拼部署目录 `<部署目录>__<文件夹名>`。所以:

- 用**短的、纯 ASCII、文件系统安全**的名字(脚本会把非法字符替换成 `_`,但干净的名字更好认)。
- 跟功能挂钩,例如功能"结算界面重做" → 文件夹 `victory-redesign`,部署目录就是
  `QSanguosha-local__victory-redesign`,一眼能对上。
- 现有 worktree 的分支命名惯例是 `worktree-<名>`(如文件夹 `game-record-p1` 配分支
  `worktree-game-record-p1`),沿用即可,但分支名不影响部署目录,松一点也行。

## 2. 补齐 gitignore 不带过去的文件 ← 关键步骤

`git worktree add` **不会**带过去这两样(都 gitignore),少了就出问题:

| 文件/目录 | 少了会怎样 |
|---|---|
| `tools\swig\` | 构建报错 `No rule to make target 'swig/sanguosha_wrap.cxx'` —— swig 跑不了,wrapper 生成不出来 |
| `CLAUDE.local.md` | Claude 在该 worktree 的会话里缺本机路径/构建/modded 等上下文 |

建完 worktree 立刻补齐(`<名>` 换成上一步的文件夹名):

```powershell
$main = 'F:\Projects\QSanguosha-v2'
$wt   = "$main\.claude\worktrees\<名>"
Copy-Item "$main\tools\swig" "$wt\tools\swig" -Recurse
Copy-Item "$main\CLAUDE.local.md" $wt\
```

> 只需 `tools\swig\` —— 构建只用到 `tools\swig\swig.exe`。`tools\` 下的 `msys2_deps*`
> 是抽 DLL 用的缓存,日常构建不需要,不必拷。
>
> 构建脚本 `scripts\build.ps1` 已入库,worktree 自带;`build-config.ini` 脚本会去主
> worktree 根读 —— 都不用补。

## 3. 构建与测试

进到 worktree 跑构建脚本。**首次必须带 `-Qmake`**(新 worktree 没有构建目录,要先 qmake
并生成 swig wrapper);要部署测试就加 `-Deploy`(`build.ps1` 默认**不部署**):

```powershell
cd F:\Projects\QSanguosha-v2\.claude\worktrees\<名>
.\scripts\build.ps1 -Qmake -Deploy        # 首次:全量构建 + 首次初始化部署目录 + 部署
```

之后日常增量构建直接:

```powershell
.\scripts\build.ps1 -Deploy               # 增量构建 + 部署
.\scripts\build.ps1 -Deploy -Run          # 编完起游戏
```

脚本会自动:

- 打印 `部署: ...QSanguosha-local__<名>`,确认部署去向。
- 首次:把资源目录的内容铺进 worktree 部署目录 —— 资源子目录 junction 共享、
  config.ini 真实复制、`dmp/record` 等运行时目录新建空的,exe 真实复制。junction
  不占额外空间。
- 只杀**本 worktree 部署目录下**的游戏/调试器进程,不碰其它 worktree 正在跑的游戏。

常用参数(可组合):`-Run` 编完起游戏、`-Gdb` gdb 启动、`-Config Debug`、`-Arch x86`、
`-Clean` 清 PCH、`-DeployTag foo` 强制部署到 `<部署目录>__foo`。

> 注意 `build.ps1` 默认 **Release、不部署**,要测就得显式 `-Deploy`。

## 4. 用完清理

worktree 用完(功能合并/废弃)后要清三样,否则部署目录一直堆:

```powershell
cd F:\Projects\QSanguosha-v2
# 先确保该 worktree 的游戏没在跑
Get-Process QSanguosha -ErrorAction SilentlyContinue |
    Where-Object { $_.Path -like 'e:\games\QSanguosha-local__<名>\*' } | Stop-Process -Force
git worktree remove .claude\worktrees\<名>          # 删 worktree(有改动加 --force)
git branch -d <分支>                                 # 删分支(没合并的用 -D)
Remove-Item e:\games\QSanguosha-local__<名> -Recurse -Force   # 删独立部署目录
```

部署目录里的资源是 junction、DLL 是 hardlink,删它**不会**动到资源目录的真实文件,放心删。

## 边角:新增 Qt 模块后游戏起不来

如果某 worktree 在 `.pro` 里 `QT += xxx` 新增了 Qt 模块,它的 exe 会依赖资源目录里
还没有的新 DLL,worktree 部署目录里的游戏会启动失败。处理:往**资源目录**跑一次
`windeployqt` 补全新 DLL —— 资源目录多出新 DLL 后,下次任意 worktree 跑
`build.ps1 -Deploy` 时,部署目录初始化的「缺啥补啥」会自动把新 DLL 链接进去。
