# KJudger (OJ Evaluator)

<p align="center"><b>基于 Qt6 的 Windows 本地 C++ OJ 评测器</b>：多组数据评测 · 批量选手评测 · 评测记录存档 · Job Object 双时限判题</p>

<p align="center">
  <a href="LICENSE"><img src="https://img.shields.io/badge/License-MIT-blue.svg" alt="License: MIT"></a>
  <a href=".github/workflows/main.yml"><img src="https://github.com/Kevin-6871/evaluator/actions/workflows/main.yml/badge.svg" alt="Windows Build &amp; Release"></a>
  <img src="https://img.shields.io/badge/Platform-Windows-0078D4.svg" alt="Platform: Windows">
  <img src="https://img.shields.io/badge/Qt-6+-41CD95.svg" alt="Qt 6+">
  <img src="https://img.shields.io/badge/C++-17-005C9F.svg" alt="C++17">
</p>

KJudger对单个 C++ 源文件（或批量选手目录）执行多组数据评测：逐测试点输出 CPU/OJ 用时、峰值内存与 AC/WA/TLE/MLE 判定，以自适应表格汇总并给出综合评价；评测结果自动存档（zstd 压缩 `.zstd`）并可双击回放；支持 MSIX 容器化分发。

## 目录

- [特性](#特性)
- [快速开始](#快速开始)
- [使用](#使用)
- [评测记录系统](#评测记录系统)
- [判定与计时模型](#判定与计时模型)
- [MSIX 打包](#msix-打包)
- [构建](#构建)
- [目录结构](#目录结构)
- [测试与验证](#测试与验证)
- [远端发布](#远端发布)
- [更新说明](#更新说明)

## 特性

- **多组数据评测**：自动探测 `aaa-1.in/.out` 或 `aaa_2.in/.out`（`-`/`_` 混用，最多 100 组）；`aaa.cpp` 内 `freopen("source.in"/"source.out")` 自动改写为同名文件。
- **批量选手模式**：选择选手目录（各选手子目录 × 多题）批量评测，成绩矩阵 + 两级展开逐点明细，评测进行中即可打开详情看判定实时到达。
- **低开销双时限**（DOMjudge 思路）：CPU 软限 = Job Object 作业级用户态累计时间（`TotalUserTime` 轮询）；墙钟硬限兜底（防休眠/IO 卡死），超限 `TerminateJobObject`。
- **内存动态限制**：`JOB_OBJECT_LIMIT_JOB_MEMORY` 硬线动态约束，峰值经 `PeakJobMemoryUsed` 一次性测量判 MLE。
- **参考机折算**：`refFactor = IPC × GHz`（默认 3），经整型/浮点/内存/分支 4 域 QPC 校准得速度因子，本地 CPU 时间折算 OJ 预估用时。
- **得分口径**：用例名可带 `*倍率(>1)` / `@权重(>0)` 显式规定得分；未规定时按均分口径（每测试点 `100/测试点数`），详情与报告标注"(均分)"。
- **评测记录系统**：逐评测自动存档（info/detail 双格式 + 双日志 + 源码 + 逐点输入输出），zstd 压缩 `.zstd`，设置内记录管理双击回放。
- **差异比较**：评测详情 → 单测试点左右分栏，按词对齐 LCS 着色（正解独有红 / 实际独有绿）。
- **Mica 界面**：Windows 11 Mica 背景 + 半透卡片，浅色/深色自适应；高 DPI 下自绘 Fluent 控件完整渲染。
- **独立 selftest**：静态链接内嵌用例的 `selftest.exe` 可脱离 GUI 回归全链路。

## 快速开始

前置：Windows 10/11、Qt 6 (Widgets)、MSVC 2022 构建工具（或 MinGW）、可用的 g++。

```powershell
# 一键发布构建（MSVC + windeployqt，输出到指定目录）
pwsh -NoProfile -File rele-build.ps1 -OutputDir '<绝对路径发布目录>' -DataRoot local

# 启动
QT.exe
```

1. 选择 `.cpp` 源文件（普通模式）或选手目录（批量模式）。
2. 设置 OJ 时限 / 内存软限（编译参数、绑核可选）。
3. 点「开始评测」（热键 F5），查看逐点表格与综合评价。

测试数据与源文件同目录：

```
aaa.cpp
aaa-1.in   aaa-1.out
aaa-2.in   aaa_2.out      # 支持 - 与 _ 混用
...
aaa-100.in aaa_100.out    # 最多 100 组
```

仓库内 `testcases/` 提供完整夹具：`AplusB`（普通）、`batch_samples`（批量 + TLE 时限夹具）、`Gcd` / `TimeLimit` / `MemLimit` / `SleepTest` / `CompileError` / `WrongAns` 及 `_100`/`_Multi` 变体。

## 使用

### 设置（Ctrl+, 或「设置」按钮）

| 页 | 内容 |
| --- | --- |
| 评测参数 | 参考机因子、TLE/MEM 硬线比例、**编译器路径**（留空时从 PATH 自动发现 g++.exe，输入框下实时显示发现位置） |
| 界面美化 | 卡片背景开关（关闭直接透出 Mica） |
| 热键 | 开始评测 (F5) / 浏览文件 (Ctrl+O) / 打开设置 (Ctrl+,) |
| 记录管理 | 枚举 `testresult/*`：双击打开评测详情（`.zstd` 自动解压到临时目录）、删除选中 / 清除全部 / 打开记录文件夹 |

配置持久化到 `./kjudger_config.json`（当前目录不可写时回退 `%AppData%`，双写镜像、取较新者同步）。

### 评测详情与差异

「评测详情」→ 测试点列表（序号 / 文件名 / 判定 / OJ 用时 / 峰值内存 / 得分）→ 单击任一点弹出左右分栏差异窗口：左正解、右实际，等宽不换行，按词着色。

### 批量模式与导出

批量模式选择选手目录后逐「选手 × 题」评测；批量结果窗口右上角「导出」为复合按钮——主点击把 HTML 报告（汇总矩阵 + 分选手明细）生成到记录目录并在资源管理器中定位，下拉「另存到…」自选位置。

### 新格式配置与迁移 (P0)

新格式以 JSONC 描述题目与比赛：普通模式选 `problem.jsonc`（题内含测试点 index/score、子任务、比较模式、checker），批量模式选 `test.jsonc`（比赛根 defaults + tasks[] + contestants[] 名单制）。资源限制五级继承（测试点 > 子任务 > 题目 > 比赛 defaults > 全局），分数为十进制精确值并归一化到 100。比较模式：`Strict` / `IgnoreSpacesPerLine`（缺省）/ `IgnoreWhitespace` / `testlib`（checker 协议 + `# fraction` 部分分）。评测中可随时「停止评测」中止整场（终止全部子进程，部分结果照常落盘）。旧格式项目在浏览时自动触发迁移预览（首个格式插件），确认后原子迁移为新结构。完整字段表见 [docs/format-spec.md](docs/format-spec.md)；脚本化入口：`QT.exe --eval <配置> [--batch]`、`QT.exe --migrate <旧目录>`、`QT.exe --selftest config`。

## 评测记录系统

每次评测（普通 / 批量）在 **数据根** `/testresult/<题名>-<6位随机>/` 自动存档：

```
testresult/
├─ aplusb-459224/            # 普通模式: <源文件baseName>-<随机>
   ├─ info.json / info.md    # 测试文件名/位置/时间/编译参数/得分等
   ├─ detail.json / detail.md# 评测详情 (case 正文只引 io/ 相对路径)
   ├─ base.log               # 关键事件日志 (单行 | 连接)
   ├─ detail.log             # 事无巨细日志 (带 [HH:mm:ss.zzz] 时间戳)
   ├─ src/                   # 源文件 (批量: src/<选手名>/)
   ├─ io/                    # 逐测试点 expected.in/expected.out/actual.out + case.json/case.md
   ├─ ranking.md             # 仅批量模式: 排名简表
└─ aplusb-459224.zstd           # 结束时 zstd 压缩 (标准 zstd 流, 不兼容旧格式); 成功后删未压缩目录
```

- 批量模式题名 `batch_<yyyyMMdd_hhmmss>`，`io/` 按选手名套层、测试点文件名前加题名；普通/批量结构不混用，回放按 `info.json.mode` 分发。
- 运行目录缺少 `libzstd.dll` 时不产 `.zstd`，保留未压缩目录并日志提示（构建脚本已自动随附 DLL）。

## 判定与计时模型

| 判定 | 口径 |
| --- | --- |
| AC / WA | 输出采集后 `.trimmed()` 与标准答案文本比对 |
| TLE-CPU | 作业级用户态累计 CPU ≥ OJ 时限折算软限（到点即杀） |
| TLE-WALL | 墙钟 ≥ CPU 软限 × TLE 硬线比例（默认 1.5，捕获休眠/IO 卡死） |
| MLE | 峰值专用内存 > 内存软限（另受软限 × MEM 硬线比例硬线约束） |
| CE | 编译失败（编译输出进入详情与日志） |

- **TLE 兜底口径**：TLE-WALL/TLE-CPU 测试点 OJ 时长按 `max(CPU 折算值, OJ 时限)` 兜底（TLE 按定义参考机用时 ≥ 时限）；CPU 列保留实测值。
- **题目行实时判定**：逐点首非 AC 口径（全 AC 显示 AC，否则显示首个非 AC 判定），评测过程中即时刷新。

## MSIX 打包

`msix/` 提供容器化分发链路（清单 `runFullTrust` + `filesystem` 受限能力）：

```powershell
pwsh -NoProfile -File msix\build-msix.ps1        # 完整构建 (固定 DATA_ROOT=appdata)
pwsh -NoProfile -File msix\build-msix.ps1 -SkipBuild
```

- 产物 `msix/out/KJudger.msix`（自签证书存 `msix/certs/`）；安装 `Add-AppxPackage -ForceApplicationShutdown <msix>` 并信任证书。
- 容器内写盘重定向 `%LOCALAPPDATA%\<appId>\`（`testresult/` 与 `kjudger_config.json`）；安装目录只读。
- 已知限制：MSIX 默认禁止创建外部进程，容器内运行外部 g++ 需 `runFullTrust` 放行且不符合 Store 审核；单机非容器场景无碍。

## 构建

```powershell
# 推荐: 一键脚本 (自动初始化 MSVC 环境, 清理重建, windeployqt 部署, 随附 libzstd.dll)
#   -DataRoot local(默认): 数据写应用目录/当前目录 (便携链路)
#   -DataRoot appdata    : 数据写 %LOCALAPPDATA%\<appId> (MSIX/发布链路)
pwsh -NoProfile -File rele-build.ps1 -OutputDir '<绝对路径>' -DataRoot local -VerboseLog
```

- 远端 CI：推 `v*` tag（或 workflow_dispatch）触发 MSVC 2022 + Qt 6.8.2 构建，产出 `KJudger.exe` 的 zip/7z 与 GitHub Release（正文读仓库根 `explain.txt`）。
- 本地 MinGW 快速迭代：g++ 直接编译 `src/` 下各模块（详见 AGENTS.md「构建」节）。

## 目录结构

```
src/                  源码 (UTF-8 无 BOM, CRLF, Tab 缩进, myd:: 命名空间)
  main.cpp            全部 GUI: 主窗/设置/批量详情/差异窗/记录管理/热键/Mica
  evaluator.cpp/.hpp  编译/运行/判题核心 (Job Object 双时限, 信号驱动, 与 GUI 解耦)
  md.cpp/.hpp         OJTimer 4 域校准 (QPC 高分辨 + 专用高优先级线程 + 绑核)
  difftool.cpp/.hpp   按词 LCS 差异算法 (纯 QtCore 可单测)
  record.cpp/.hpp     评测记录系统 (testresult 布局 / .zstd 压缩 / 回放)
  pipe_protocol.cpp   评测子进程通讯协议
  paths.hpp           可写路径统一入口 (MSIX 容器重定向 %LOCALAPPDATA%\<appId>)
QT.pro                qmake 工程
rele-build.ps1        一键发布构建 (-DataRoot 开关)
msix/                 MSIX 打包 (AppxManifest + build-msix.ps1, 产物 out/ git 忽略)
testcases/            评测夹具 (AplusB / batch_samples / Gcd / TimeLimit / ...)
agent-use/            开发期辅助 (git 忽略: 探针/selftest/构建脚本)
AGENTS.md / CLAUDE.md 协作文档 (修改代码前先读)
```

## 测试与验证

每次改动必过矩阵：

1. MSVC 发布构建（`rele-build.ps1`）通过；
2. difftool 逻辑 6 例全过（`agent-use/difftool_test.cpp`）；
3. GUI 冒烟：启动 `QT.exe` 4 秒存活（`QT_PLUGIN_PATH` 指 Qt plugins）；
4. `agent-use/selftest-package/selftest.exe --self-contained` 纯净 PATH 下 13/13；
5. `objdump -p` 静态链接验证（仅 Qt6Core + 系统 UCRT）。

批量 TLE 实时到达回归：`agent-use/batch_probe2.cpp` 断言 TLE 的 `caseFinished` 早于 `batchFinished`。

## 远端发布

```powershell
git tag v1.x.x
git push origin v1.x.x        # 触发 Windows Build & Release, 自动建 GitHub Release
```

Release 正文取仓库根 `explain.txt`（发布前更新）。

## 更新说明

见 [RELEASE_NOTES.md](RELEASE_NOTES.md)；协作约定（构建细节/测试矩阵/陷阱记录）见 [AGENTS.md](AGENTS.md)。

## License

[MIT](LICENSE) © Kevin-6871
