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

**不用**:在主仓库(主 worktree)直接开发 —— 主 worktree 部署到配置的部署目录本身,
行为照旧,不需要本技能。

## 工作流总览

1. **创建** worktree(`git worktree add`)
2. **补齐** gitignore 不带过去的文件 ← 最容易漏、漏了就构建失败
3. **构建与测试**(`scripts\build.ps1`,自动隔离)
4. **用完清理**(删 worktree + 分支 + 部署目录)

下面把每步的命令写全。把 `<名>` 替换成功能短名(见"命名"一节),`<分支>` 替换成分支名。

## 1. 创建 worktree

worktree 统一建在仓库根的 `.claude\worktrees\` 下(`.claude\worktrees\` 已 gitignore,
把 worktree 放这儿不会污染主仓库的 git 状态):

```powershell
# 先 cd 到主仓库根(包含 QSanguosha.pro 的目录),再:
git worktree add .claude\worktrees\<名> -b <分支>
```

也可以用 `superpowers:using-git-worktrees` 技能来建,它处理 git 机制更稳;建完后仍需走
下面第 2 步的项目专属补齐。

### 命名

worktree 的**文件夹名**会被 `build.ps1` 直接拿去拼部署目录 `<部署目录>__<文件夹名>`。所以:

- 用**短的、纯 ASCII、文件系统安全**的名字(脚本会把非法字符替换成 `_`,但干净的名字更好认)。
- 跟功能挂钩,例如功能"结算界面重做" → 文件夹 `victory-redesign`,部署目录就是
  `<DeployDir>__victory-redesign`(其中 `<DeployDir>` 是 `build-config.ini` 配的部署
  目录),一眼能对上。
- 现有 worktree 的分支命名惯例是 `worktree-<名>`(如文件夹 `game-record-p1` 配分支
  `worktree-game-record-p1`),沿用即可,但分支名不影响部署目录,松一点也行。

## 2. 补齐 gitignore 不带过去的文件 ← 关键步骤

`git worktree add` **不会**带过去这两样(都 gitignore),少了就出问题:

| 文件/目录 | 少了会怎样 |
|---|---|
| `tools\swig\` | 构建报错 `No rule to make target 'swig/sanguosha_wrap.cxx'` —— swig 跑不了,wrapper 生成不出来 |
| `CLAUDE.local.md` | Claude 在该 worktree 的会话里缺本机路径/构建/modded 等上下文 |

建完 worktree 立刻补齐(`<名>` 换成上一步的文件夹名;在主仓库根下执行):

```powershell
$main = (git rev-parse --show-toplevel) -replace '/', '\'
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
cd .claude\worktrees\<名>     # 从主仓库根进 worktree
.\scripts\build.ps1 -Qmake -Deploy        # 首次:全量构建 + 首次初始化部署目录 + 部署
```

之后日常增量构建直接:

```powershell
.\scripts\build.ps1 -Deploy               # 增量构建 + 部署
.\scripts\build.ps1 -Deploy -Run          # 编完起游戏
```

脚本会自动:

- 打印 `部署: <DeployDir>__<名>`,确认部署去向。
- 首次:把资源目录的内容铺进 worktree 部署目录 —— 资源子目录 junction 共享、
  config.ini 真实复制、`dmp/record` 等运行时目录新建空的,exe 真实复制。junction
  不占额外空间。
- 只杀**本 worktree 部署目录下**的游戏/调试器进程,不碰其它 worktree 正在跑的游戏。

常用参数(可组合):`-Run` 编完起游戏、`-Gdb` gdb 启动、`-Config Debug`、`-Arch x86`、
`-Clean` 清 PCH、`-DeployTag foo` 强制部署到 `<部署目录>__foo`。

> 注意 `build.ps1` 默认 **Release、不部署**,要测就得显式 `-Deploy`。

## 4. 用完清理

worktree 用完(功能合并/废弃)后要清三样,否则部署目录一直堆。

> **⚠ 在主 worktree 的会话里执行,别在被清的 worktree 自己里跑。** Windows 不允许
> 删除「正被某进程当作 cwd 的目录」,而 Claude Code 会话的 cwd 是启动时钉死的 ——
> 在被清 worktree 内的会话里跑 `git worktree remove`,会因 Permission denied 失败、
> 留下空骨架目录(git 元数据已注销、磁盘还在)。要么开主 worktree 的新会话清,
> 要么人工 cd 出去再清(普通 shell 可以,Claude Code 会话不行)。

> **⚠ 别用 `Remove-Item $deploy -Recurse -Force`。** 部署目录里 image/audio/font/diy
> 这些是 **junction(目录符号链接)** 指向共享资源源目录;PowerShell `-Recurse` 会
> 顺着 junction 删**源目录**的真实内容,把所有 worktree 的资源都连累。必须先用
> `cmd /c rmdir` 把每个 junction 拆掉(只删链接),再 `Remove-Item` 剩下的非链接内容。
> (DLL 是 hardlink,与 junction 不同,删 hardlink 不会影响源 —— 容易跟 junction 混淆。)

```powershell
# 在主仓库根执行;<DeployDir> 是 build-config.ini 配的部署目录。
$cfg = @{}; Get-Content build-config.ini | ForEach-Object {
    if($_ -match '^\s*(\w+)\s*=\s*(.+?)\s*$'){ $cfg[$matches[1]] = $matches[2] }
}
$deploy = "$($cfg['DeployDir'])__<名>"

# 先确保该 worktree 的游戏没在跑
Get-Process QSanguosha -ErrorAction SilentlyContinue |
    Where-Object { $_.Path -like "$deploy\*" } | Stop-Process -Force

# 删 worktree(git 元数据 + 工作树文件;有未提交改动加 --force)
git worktree remove .claude\worktrees\<名>
git branch -d <分支>      # 删分支(没合并到当前 HEAD 的用 -D)

# 删部署目录(junction-safe):先拆顶层 junction,再 Remove 剩余
if(Test-Path $deploy){
    Get-ChildItem $deploy -Force | Where-Object {
        $_.Attributes -band [IO.FileAttributes]::ReparsePoint
    } | ForEach-Object {
        cmd /c rmdir """$($_.FullName)""" 2>&1 | Out-Null  # 只删 junction 链接,不动源
    }
    Remove-Item $deploy -Recurse -Force                      # 此时已无 junction,安全
}
```

## 边角:新增 Qt 模块后游戏起不来

如果某 worktree 在 `.pro` 里 `QT += xxx` 新增了 Qt 模块,它的 exe 会依赖资源目录里
还没有的新 DLL,worktree 部署目录里的游戏会启动失败。处理:往**资源目录**跑一次
`windeployqt` 补全新 DLL —— 资源目录多出新 DLL 后,下次任意 worktree 跑
`build.ps1 -Deploy` 时,部署目录初始化的「缺啥补啥」会自动把新 DLL 链接进去。

## 边角:Qt 插件 ABI 不匹配 / Qt5 残留(modded 资源目录的祖传坑)

**适用场景**:新机器初始化时;或拿到一份从历史 modded build 复制来的 `ResourceDir`,
里头还有 Qt5 时代的 DLL/插件,跟当前的 Qt6 exe 不兼容。

**症状**:跑 `build.ps1 -Deploy -Run` 后游戏出弹窗 `This application failed to start
because no Qt platform plugin could be initialized`,或主菜单背景图(JPG)/工具栏图标
(SVG)不显示,或某些插件目录里的 DLL 加载失败(看 `dmp/` 崩溃报告)。

**根因**:modded build 自带的 plugins 是 Qt5.14.2 的(`Qt5Core.dll` 等也在 `ResourceDir`
根),配套自家 exe 能跑;一旦 `build.ps1` 用 `QtRoot`(本机 Qt6 安装)编出来的
Qt6 exe 覆盖 modded exe,Qt6 exe 加载到 Qt5 插件 → ABI 不匹配。还有些子系统
(bearer / sceneparsers / geometryloaders / renderplugins / gamepads)Qt6 已经移除,
对应 Qt5 插件目录留在 deploy 里也没用,纯垃圾。

**一次性全量清理 + 替换**(做完整机受益,所有 worktree 通过 junction 自动跟着修好):

```powershell
# 解析 build-config.ini(在仓库根)
$cfg = @{}; Get-Content build-config.ini | ForEach-Object {
    if($_ -match '^\s*(\w+)\s*=\s*(.+?)\s*$'){ $cfg[$matches[1]] = $matches[2] }
}
$main = $cfg['ResourceDir']
# 自动找到 Qt6 plugins 目录(QtRoot 下结构通常是 <ver>\<mingw>\plugins)
$src = (Get-ChildItem "$($cfg['QtRoot'])\*\*\plugins" -Directory -EA 0 | Select-Object -First 1).FullName

# 1) 删根目录的 Qt5*.dll(Qt5 时代核心 + 周边,Qt6 exe 不加载)
Get-ChildItem $main -Filter 'Qt5*.dll' -File -Force -EA 0 | Remove-Item -Force

# 2) 删 Qt6 已废弃的子系统目录(这些目录通常不是 junction,但保险起见 ReparsePoint 判断)
foreach($sub in 'bearer','gamepads','geometryloaders','renderplugins','sceneparsers'){
    $p = Join-Path $main $sub
    if(-not (Test-Path $p)){ continue }
    if(((Get-Item $p -Force).Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0){
        cmd /c rmdir """$p""" 2>&1 | Out-Null   # junction 走 cmd 拆链接
    } else { Remove-Item $p -Recurse -Force }
}

# 3) 删杂物
Remove-Item "$main\platforms\qwindows.dll.bak" -Force -EA 0
Remove-Item "$main\styles\QSanguosha.exe" -Force -EA 0  # modded 误打包的 stray exe

# 4) 把当前 Qt6 plugins 覆盖到 deploy(替换 Qt5 残留;styles/sqldrivers 也别忘)
foreach($d in 'platforms','imageformats','iconengines','styles','sqldrivers'){
    $srcDir = Join-Path $src $d
    $dstDir = Join-Path $main $d
    if(-not (Test-Path $srcDir) -or -not (Test-Path $dstDir)){ continue }
    Get-ChildItem $dstDir -Filter '*.dll' -File -Force -EA 0 | Remove-Item -Force
    Copy-Item "$srcDir\*.dll" "$dstDir\" -Force
}
```

**验证**:残留 Qt5* 文件应为空,关键插件 FileVersion 应是 Qt6:

```powershell
"== 残留 Qt5* =="
Get-ChildItem $main -Recurse -Force -EA 0 | Where-Object { $_.Name -match '(?i)qt5' } | Select-Object -ExpandProperty FullName
"== 关键插件版本 =="
foreach($p in "$main\platforms\qwindows.dll","$main\styles\qmodernwindowsstyle.dll","$main\sqldrivers\qsqlite.dll"){
    if(Test-Path $p){ "{0,-50} {1}" -f (Split-Path $p -Leaf),(Get-Item $p).VersionInfo.FileVersion }
}
```

> 未来再换 Qt 版本(Qt6 → Qt7 之类)这个坑会重新出现:新 Qt 的插件 build key 又跟
> 当前主 deploy 的不同,需要再做一次同款全量替换(主要是把上面脚本里的 plugins 替换
> 那段重跑一遍;清 Qt5 残留只做一次即可,后续无新增)。
