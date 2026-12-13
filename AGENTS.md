# claude.md — 协作风格记录

本文件记录本仓库（MB 评测器 / OJ Evaluator）的开发约定，供后续 AI 协作会话遵守。**修改任何代码前先读本文件。**

## 项目概述

- Qt6 的 Windows 本地 C++ OJ 评测器：对单个 C++ 源文件做**多组数据评测**（探测 `aaa-N.in/.out` 或 `aaa_N.in/.out`，N=1..100），逐组输出 CPU/OJ 用时、峰值内存与 AC/WA/TLE/MLE 判定，自适应宽度表格汇总 + 综合评价。
- 双时限模型（DOMjudge 思路）：CPU 软限看作业级用户态累计时间（wrapper 轮询 `JobObjectBasicAccountingInformation.TotalUserTime`），硬时限看墙钟（wrapper 轮询墙钟，超限 `TerminateJobObject` 防卡死）；内存用 Job Object 峰值专用内存。
- 参考机因子 `refFactor = IPC × GHz`，经 4 域校准得到速度因子，把本地 CPU 时间折算 OJ 预估用时。

## 目录与文件职责

| 路径                       | 职责                                                                                                                                                                                                                                     |
| ------------------------ | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `src/main.cpp`           | 全部 GUI：CustomLineEdit / CardWidget / SettingsDialog（设置子窗）/ DiffWindow（差异窗口）/ CaseListDialog（测试点列表）/ BatchResultsDialog（批量详情，顶栏右上角「导出」按钮生成自包含 HTML 报告：汇总矩阵 + 分选手明细，浅色调，`buildHtmlReport` 为文件级静态函数）/ MicaWindow（主窗，Mica + 半透卡片）、热键、设置持久化 |
| `src/evaluator.cpp/.hpp` | 编译/运行/判题核心（评价与 GUI 完全解耦）；`TestCaseResult` 含 `expectedOutput/actualOutput`（供差异比较）；通过 Qt 信号向 GUI 推送结果（LemonLime 风格）                                                                                                                      |
| `src/md.cpp/.hpp`        | `myd::OJTimer` 校准、CPU/内存计时、速度因子（校准实测 = 专用高优先级线程 + 绑核(未指定时默认核 0) + QPC 高分辨口径 + 机器级预热 + 多时长中位数；`GetThreadTimes` 节拍口径仅兜底；`OJTimerResult.highResTiming` 标记实际口径）                                                                            |
| `src/difftool.cpp/.hpp`  | 按词 LCS 差异算法（`difftool::computeDiff`），纯 QtCore 可单测                                                                                                                                                                                      |
| `TODO.txt`               | 用户用于记录自己的想法，**与任何会话无关**，也不要读取或遵循                                                                                                                                                                                                       |
| `QT.pro`                 | qmake 工程文件（SOURCES/HEADERS 同步维护）                                                                                                                                                                                                       |
| `agent-use/`             | **git 忽略**的开发工作区：独立 selftest 工具、单测、日志、临时产物
| msix/                | **MSIX 打包**：AppxManifest.xml + Qt6 package.xml + 图标 Assets/ + 一键 uild-msix.ps1（产物 out/MB.Evaluator.msix，git 忽略） |
| src/paths.hpp        | MSIX 可写路径统一入口 myd::writableDataRoot()（容器内重定向 %LOCALAPPDATA%\<appId>，非打包保持原行为） |                                                                                                                                                                                             |
| `rele/`                  | **git 忽略**的发布暂存目录（windeployqt 产物）                                                                                                                                                                                                      |

## 构建

### MSVC 发布构建（推荐）

使用项目根目录的 `rele-build.ps1` 脚本，通过 PowerShell 7（`pwsh`）执行。

**必需参数：**

- `-OutputDir <绝对路径>` 显式指定发布目录（必须为绝对路径）。

**可选参数：**

- `-VerboseLog` 开启详细日志（显示外部命令输出，便于排查问题）。

**命令示例：**

```powershell
# 基本用法（必须指定输出目录）
pwsh -Command "cd c:\Users\shaog\Desktop\mycpp\QT; .\rele-build.ps1 -OutputDir 'c:\Users\shaog\Desktop\mycpp\QT-rele'"

# 带详细日志
pwsh -Command "cd c:\Users\shaog\Desktop\mycpp\QT; .\rele-build.ps1 -OutputDir 'c:\Users\shaog\Desktop\mycpp\QT-rele' -VerboseLog"
```

**目录路径规范：**

- `OutputDir` 必须为绝对路径，相对路径会导致部署步骤失败。
- 发布目录会被清空重建，请勿指向含重要数据的目录。
- 默认配置：工作目录 `C:\Users\shaog\Desktop\mycpp\QT`，Qt MSVC 工具链 `C:\Qt\6.11.2\msvc2022_64`，MSVC 构建工具根目录 `C:\BuildTools`。

**构建流程：**

1. 自动初始化 MSVC 开发环境（通过 `devcmd.ps1` 或 `vcvars64.bat`）。
2. 清理旧构建目录（`build_release`）和发布目录。
3. 执行 `qmake` + `jom/nmake` 编译 Release 版本。
4. 调用 `windeployqt` 部署 Qt 运行时及平台插件到发布目录。
5. 清理临时构建目录。

**常见错误处理：**

- `Missing ')' in function parameter list`：PowerShell 5.x 无法正确解析 UTF-8 BOM 脚本，请改用 `pwsh`。
- `未找到 qmake.exe`：检查 `rele-build.ps1` 中 `$ToolchainDir` 配置是否正确。
- `nmake 失败`：检查 MSVC 构建工具是否已安装（`C:\BuildTools`）。
- `C2248: cannot access private member`：成员函数定义在 `private:` 之后，需移至 `public:` 区。

### MinGW 开发构建

直接调用 g++（仅用于本地快速迭代，非发布流程）：

```powershell
$env:PATH = "E:\Appk\msys64\ucrt64\bin;" + $env:PATH
E:\Appk\msys64\ucrt64\bin\g++.exe -std=c++17 -I"C:\Qt\6.11.2\mingw_64\include\QtWidgets" -I"C:\Qt\6.11.2\mingw_64\include\QtCore" -I"C:\Qt\6.11.2\mingw_64\include\QtGui" -I"C:\Qt\6.11.2\mingw_64\include" -L"C:\Qt\6.11.2\mingw_64\lib" -Wl,-subsystem,windows -o QT.exe main.cpp evaluator.cpp difftool.cpp md.cpp -lQt6Widgets -lQt6Gui -lQt6Core -ldwmapi -lpsapi -luser32 -ladvapi32 -lole32 -lshell32
```

- **坑**：持久终端里 PATH 若丢失 `E:\Appk\msys64\ucrt64\bin`，g++ 会无输出地返回 1（加载不到随附 DLL）；编译前确保该路径在 PATH。

- 独立 selftest.exe：**必须** **`-static`**，仅链接 Qt6Core；随包不可有其他 MinGW 运行时 DLL（详见 agent-use/selftest-package）

- 工程有 `Q_OBJECT`/moc 需求（`EvaluatorCore` 继承 `QObject`），新增源文件记得同步加进 `QT.pro`。

- 远端仓库有自动action,当用户需要远端构建时推送新的tag以触发

- 调用任何工具需要重定向输出或需要辅助的运行脚本时堆在agent-use目录,并定期去除其中无用的

## MSIX 打包（msix/）

将本工程打包为 MSIX 容器应用（供 Store / `Add-AppxPackage` / 企业分发）。**所有路径均已 MSIX 安全化**，无需改动业务代码。

### 目录

| 路径 | 职责 |
| --- | --- |
| `msix/AppxManifest.xml` | MSIX 应用清单（Identity/Properties/VisualElements/`runFullTrust`+`filesystem` 受限能力） |
| `msix/package.xml` | Qt6 框架清单（MSIX.Framework 类型，声明随包 Qt DLL + 平台插件） |
| `msix/Assets/` | 应用图标（40/44/50/150/310 PNG + `app.ico`），由 `agent-use/imgen` 生成 |
| `msix/build-msix.ps1` | 一键构建：qmake(MSVC)+nmake → windeployqt → makeappx pack；`-SkipBuild` 跳过编译 |
| `msix/out/MB.Evaluator.msix` | 最终产物（git 忽略，每次重建） |

### 构建

```powershell
# 完整构建（含编译，输出 msix\out\MB.Evaluator.msix）
pwsh -NoProfile -File msix\build-msix.ps1
# 仅打包现有部署产物（快）
pwsh -NoProfile -File msix\build-msix.ps1 -SkipBuild
```

- 部署暂存目录为 `agent-use\msix-deploy`（可写、离线/沙箱安全，**不再依赖 `rele/`**）；makeappx 取 Windows Kits 10 x64 中最高兼容版本（优先 10.0.22621）。
- 清单按 v10.0.22621 makeappx 校验口径编写：`Package` 必含 `<Dependencies><TargetDeviceFamily>`；`VisualElements` 用 `Square150x150Logo`+`Square44x44Logo`（**不含** legacy `Logo`、不含 `Wide310x150Logo`）；受限能力 `filesystem` 走 `rescap:` 命名空间。换 makeappx 版本若报 schema 错，按上述口径调整。

### MSIX 可写路径（`src/paths.hpp`）

容器内应用安装目录**只读**，故 `myd::writableDataRoot()` 统一入口：检测到 MSIX（`EXTENDED_PLUGIN_DLLS` 环境变量存在）且 `%LOCALAPPDATA%\<appId>` 可写时返回该目录，否则返回空串（非打包运行保持原应用目录/当前目录行为不变）。调用点：
- 评测工作目录 / wrapper / 日志（`evaluator.cpp::makeWorkDir`、`main.cpp::initLog`）
- 便携配置 `mboj_config.json`（`main.cpp::settingsPortablePath`）
- HTML 报告导出默认目录（`main.cpp`）

### 已知限制（打包运行外部编译器）

MSIX 容器默认**禁止创建外部进程**。应用内置的 Qt toolchain g++ / 系统 g++ 在容器内无法直接运行；如需容器内编译，须额外授予 `runFullTrust`（已声明）并由用户/企业策略放行，**否则该应用不能通过 Store 审核**（Store 不接受 runFullTrust + 任意子进程）。本地 OJ 评测器主要场景为单机非容器运行，故默认打包保留 `runFullTrust` 能力、不内置编译器；内置 `toolchain/` 仅当随包分发且用户已放行子进程时才可用。

## 代码风格

- **注释与用户可见文本全部用简体中文**；源码 UTF-8（无 BOM）；文件以 CRLF结尾。(如果遇到带有bom的文件要格式化为不带bom的)
- 缩进按文件风格：allman (全部独占)
- 命名：
  - 成员变量 `m_` 前缀（含类内函数与 lambda 捕获）
  - 类大驼峰、函数小驼峰；枚举常量大写下划线；常量 `k` 前缀
  - 命名空间 `myd::`、`difftool::`、`JudgeVerdict::`
- GUI 约定：子窗口非模态 + 仅关闭按钮（`Qt::Dialog | Qt::WindowCloseButtonHint`）+ `WA_DeleteOnClose`，与「设置」同等地位；窗口标题用 `QStringLiteral`；tooltip 用悬停说明。
- 判题结果顺序化：`evaluateGroups` 是唯一判题入口；输出采集后 `.trimmed()` 再比对（AC 判定即等文本）。

## 前后端架构（LemonLime 风格）

- `EvaluatorCore` 继承 `QObject`，运行在独立 `QThread` 中。
- 信号接口（均通过 `Qt::QueuedConnection` 跨线程安全传递）：
  - `caseFinished(name, problem, caseIdx, verdict, cpuMs, ojMs, memMB, score)` — 每个测试点完成
  - `problemFinished(name, problem)` — 每题完成
  - `progressTick(completed, total)` — 进度 tick（题数）
  - `batchFinished(ok, results, compileOut)` — 全部完成（results 按值传递）
- GUI 在 `onCaseFinished` 中维护 `m_batchWorkResults`（仅 GUI 线程访问），`batchFinished` 时一次性替换 `m_batchResults`，避免线程竞争。
- 题目行判定在 `onCaseFinished` 中按**首非 AC 口径**实时计算（与核心端 `runContestantProblem` 完全一致：全 AC 显示 AC，否则显示首个非 AC 判定 WA/TLE/…），保证评测过程中 WA/TLE 等标志随逐点到达即时显示，而非"完成后才显示"。
- 批量详情弹窗（`BatchResultsDialog`）支持 `refresh()` 增量更新；顶栏右上角「导出」按钮生成自包含 HTML 报告（汇总矩阵 + 分选手明细，浅色调）。
- **得分显示门控**：用例名含 `*倍率(>1)` 或 `@权重(>0)` 才视为"显式规定得分"；否则 HTML 报告与详情树均不显示"得分"列（`hasExplicitScore`）。
- 测试点按**自然序**排序（`evaluator.cpp` 的 `naturalIndex`：取最后一个 `-`/`_` 后的数字段，忽略尾部 `*N/@N` 分值标记）。
- `testcases/batch_samples` 夹具含**输入驱动的忙碌预热**（各测试点约 20~45ms 且互不相同，用于让 CPU/OJ/墙钟计时可观测——亚毫秒程序会被系统时钟节拍量化为 0）；调整夹具时保持 OJ 折算后远低于默认 1000ms 时限。
- `testcases/batch_samples` 含 **tle 时限夹具**（`test/tle-1` 毫秒级 AC; `test/tle-2` n=500000000 → 5×10⁹ 轮忙碌必超墙钟硬限 → TLE-WALL，仅 bob 提供 tle.cpp，其余选手"未找到"）：用于验证评测过程中 TLE 等非 AC 判定随测试点完成即时到达详情弹窗（核心端 `caseFinished` 对全部判定 AC/WA/TLE/MLE/RE 同一出口；GUI 侧 `onCaseFinished` 对题目行按首非 AC 口径实时更新；完整日志 `[实时 HH:mm:ss.zzz]` 行带时间戳可核对到达时刻）。无头探针 `agent-use/batch_probe2.cpp` 断言 TLE 的 caseFinished 早于 batchFinished 到达且矩阵 20/20。
- **TLE 兜底口径**：TLE-WALL/TLE-CPU 测试点的 OJ 时长按 `max(CPU 折算值, OJ 时限)` 兜底（`runContestantProblem`，`qMax` 于 `limits.ojLimitMs`）——TLE 按定义参考机用时 ≥ 时限；若程序阻塞/休眠（用户态 CPU < 系统节拍，CPU 列如实记 0.0），纯折算 OJ=0 与 TLE 语义矛盾。CPU 列保留实测值（0.0 = 该程序当期真实未烧用户态 CPU）。

## 测试与验证（每次改动必做）

1. 语法检查 + 完整链接（见构建命令）。
2. difftool 逻辑已用 `agent-use/difftool_test.cpp` 覆盖（相同/单词变更/删行/全异/空串/混合，6 例全过）。
3. GUI 冒烟：`Start-Process QT.exe`，4 秒后仍存活即通过（平台插件需 `QT_PLUGIN_PATH=<Qt>/plugins`）。
4. selftest：纯净 PATH 下 `agent-use/selftest-package/selftest.exe --self-contained` 应 13/13、退出码 0。
5. 静态链接验证：`objdump -p` 看 `DLL Name`，selftest.exe 应仅有 Qt6Core.dll + 系统 UCRT。

## Git / 协作约定

- 提交信息用中文、UTF-8、单行、以动作类型开头（feat:/refactor:/fix:）。
- 提交前 `git add -A -- <具体路径>`；**默认只本地提交，不自动 push**——用户明确要求推送时才 push。
- 不入库：`agent-use/`、`rele/`、`mboj_config.json`、`evaluator_work_*`（已在 .gitignore）。
- `QT.exe-win64.zip` 是入库资产；版本更替后更新并提交。

## 环境

- 平台：Windows 11；终端：PowerShell 或 PWSH（**持久会话**）。
- Qt 预编译版（MSVC）：`C:\Qt\6.11.2\msvc2022_64`（推荐，用于发布构建）。
- Qt 预编译版（MinGW）：`C:\Qt\6.11.2\mingw_64`（动态库，无静态 Qt——Qt6Core.dll 无法内嵌进 exe）。
- g++：`E:\Appk\msys64\ucrt64\bin\g++.exe`（MSYS2 ucrt64，gcc 16.1）；发布用 ucrt64 g++ 链接 mingw\_64 的 Qt 库，经验证可用。
- **坑**：持久终端里 PATH 若丢失 `E:\Appk\msys64\ucrt64\bin`，g++ 会无输出地返回 1（加载不到随附 DLL）；编译前确保该路径在 PATH。
- **坑（PATH 运行时序）**：脚本/探针的运行时 PATH 若把 `C:\Qt\6.11.2\mingw_64\bin` 排在 `E:\Appk\msys64\ucrt64\bin` **之前**，g++(gcc16) 驱动与 cc1plus 会优先加载 Qt 附带 gcc13 运行时 DLL，协议不匹配导致 g++ **静默非零退出** → 所有可编译夹具被误判 CE（曾使批量探针 0 个 caseFinished、判定矩阵全崩）。顺序务必 `E:\Appk\msys64\ucrt64\bin;C:\Qt\6.11.2\mingw_64\bin`。
- **永远使用中文回答**


