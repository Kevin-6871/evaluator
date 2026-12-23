# AGENTS — KJudger 协作约定

**改代码前先读本文档。** 原则：本文档只记录"无法用命令重新获取"的信息——约定、口径、陷阱、用户习惯；目录结构、命令参数、提交风格等一律现查（`ls src/`、`Get-Content rele-build.ps1`、`git log`），不在此复述，避免文档漂移。

## 项目一句话

Qt6 Windows 本地 C++ OJ 评测器：多组/批量数据评测，Job Object 双时限判题（CPU 软限 + 墙钟硬限），参考机因子折算 OJ 用时，结果自动存档（zstd `.zstd`），可打 MSIX。

## 用户习惯（协作风格）

- 指令是简短中文短语 + 截图；期望端到端执行：诊断 → 修复 → 用**用户的精确输入/截图场景**验证 → 构建冒烟 → 本地提交。不停在解释层面。
- 截图可能来自旧构建：先核 exe 时间戳再判断，必要时自己启动新构建截屏对比，别假设。
- 设计/实现决策自主闭环，不反复请示；只在关键节点汇报。"尽快完成，不要有多余的验证" = 小改动一轮构建 + 一次冒烟即提交。
- 验证以用户真实场景为准（`testcases/AplusB` 单评、`testcases/batch_samples` 批量含 TLE 夹具），改完在同一输入上复验。
- UI 改动尽量走布局默认位置与控件默认尺寸，不显式指定大小；同种控件全局统一样式。
- 提交：中文单行、类型前缀（feat:/fix:/docs:，前缀可看 `git log`），`git add -A -- <具体路径>`；**默认只本地提交，用户明说才 push**。
- 文档维护原则同本文档头部：可命令复现的信息不记录；发现过期条目随手删。

## 代码约定

- 注释与用户可见文本：简体中文；源码 UTF-8 无 BOM（遇 BOM 文件去 BOM）、CRLF、Allman 独占行；clang-format 已统一（Tab=4，见 .clang-format）。
- 成员 `m_` 前缀；类大驼峰、函数小驼峰、枚举大写下划线、常量 `k`；命名空间 `myd::` / `difftool::` / `JudgeVerdict::`。
- 子窗口：非模态 + 仅关闭按钮（`Qt::Dialog | WindowCloseButtonHint`）+ `WA_DeleteOnClose`；按钮统一走 `makeBtn()`。
- 判题唯一入口 `evaluateGroups`；输出采集后 `.trimmed()` 比对（AC 即等文本）。
- 新增源文件同步 `QT.pro`（工程有 moc 需求）。

## 口径（改代码必须遵守）

- **线程模型（LemonLime 风格）**：`EvaluatorCore` 在独立 `QThread`，信号跨线程队列传递；GUI 在 `onCaseFinished` 积累工作结果，`onBatchFinished` 一次性替换，避免竞争。
- **题目行实时判定 = 首非 AC 口径**：全 AC 显示 AC，否则显示首个非 AC（核心端与 GUI 侧一致），保证评测中判定即时可见。
- **得分**：用例名 `*倍率(>1)`/`@权重(>0)` 为显式得分；无显式规定 → 均分口径 `100/测试点数`，详情/报告标注"(均分)"。
- **TLE 兜底**：TLE 点 OJ 时长按 `max(CPU 折算, OJ 时限)`；CPU 列保留实测（阻塞程序记 0）。
- **测试点自然序**：取最后一个 `-`/`_` 后数字段，忽略尾部 `*N/@N`。
- **批量夹具**：`batch_samples` 输入驱动忙碌预热（各点 20~45ms 互不相同，保证计时可观测）；TLE 点为输入驱动超时；调整时保持 OJ 折算后远低于默认 1000ms。
- **记录系统**：普通 `testresult/<源文件baseName>-<随机>/`，批量 `batch_<yyyyMMdd_hhmmss>/`（选手套层、排名简表）；info/detail 各 json+md 双份，双日志（base 关键 / detail 事无巨细带时间戳，均单行 `|` 连接）；结束 zstd 压缩 `.zstd`（标准 zstd 流，DLL 缺失则保留未压缩目录）；回放按 `info.json.mode` 分发。
- **校准**：4 域 QPC（专用高优先级线程 + 默认绑核 0 + 机器级预热 + 多时长中位数）；`GetThreadTimes` 仅兜底。

## 环境与陷阱

- 发布构建：`pwsh -File rele-build.ps1 -OutputDir <绝对路径> -DataRoot local|appdata`（参数/流程读脚本头部）。MSIX：`msix/build-msix.ps1`（固定 appdata）。
- 工具链：Qt `C:\Qt\6.11.2`（msvc2022_64 发布 / mingw_64 开发）、MSVC `C:\BuildTools`、g++ `E:\Appk\msys64\ucrt64\bin`。
- **PATH 运行时序（高频坑）**：运行时 PATH 必须 `E:\Appk\msys64\ucrt64\bin` 排在 `C:\Qt\6.11.2\mingw_64\bin` 之前，否则 g++ 驱动误载 Qt 附带的旧 gcc 运行时 DLL → g++ 静默非零退出 → 全部夹具误判 CE。
- **启动阻塞属正常**：主窗 show 前会跑一次 CPU 校准（数秒~1 分钟），启动探测/截屏验证要等窗口真实出现（EnumWindows 轮询），不是卡死。
- **MSIX 容器**：安装目录只读，写盘走 `src/paths.hpp` 统一入口（容器内重定向 `%LOCALAPPDATA%\<appId>\`）；容器默认禁外部进程，内置 toolchain 仅当用户放行 runFullTrust 时可用，故默认不内置编译器。
- **Windows 编辑可靠性**：apply_patch 对 Tab+中文上下文常失配——批量改走 agent-use/ 下 PS 脚本（UTF-8 无 BOM 写回）；pwsh here-string 不能嵌套 here-string；给 PowerShell 5.1 的脚本避免 CJK 字面量（GBK 误读），用 `[char]0xXXXX` 拼接；`[char]0x2500` 才是 `─`。
- GUI 冒烟：`QT_PLUGIN_PATH=C:\Qt\6.11.2\msvc2022_64\plugins`，启动 4 秒存活即过。

## 文档指针

README（项目说明/构建/发布）· RELEASE_NOTES.md（更新说明）· explain.txt（远端 GitHub Release 正文，tag 触发时由 action 读取）· msix/ 与 agent-use/（各自目录自解释，agent-use git 忽略，辅助脚本堆那里并定期清理）
