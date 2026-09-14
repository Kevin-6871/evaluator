# claude.md — 协作风格记录

本文件记录本仓库（MB 评测器 / OJ Evaluator）的开发约定，供后续 AI 协作会话遵守。**修改任何代码前先读本文件。**

## 项目概述
- Qt6 的 Windows 本地 C++ OJ 评测器：对单个 C++ 源文件做**多组数据评测**（探测 `aaa-N.in/.out` 或 `aaa_N.in/.out`，N=1..100），逐组输出 CPU/OJ 用时、峰值内存与 AC/WA/TLE/MLE 判定，自适应宽度表格汇总 + 综合评价。
- 双时限模型（DOMjudge 思路）：CPU 软限看作业级用户态累计时间（wrapper 轮询 `JobObjectBasicAccountingInformation.TotalUserTime`），硬时限看墙钟（wrapper 轮询墙钟，超限 `TerminateJobObject` 防卡死）；内存用 Job Object 峰值专用内存。
- 参考机因子 `refFactor = IPC × GHz`，经 4 域校准得到速度因子，把本地 CPU 时间折算 OJ 预估用时。

## 目录与文件职责
| 路径 | 职责 |
| --- | --- |
| `main.cpp` | 全部 GUI：CustomLineEdit / CardWidget / SettingsDialog（设置子窗）/ DiffWindow（差异窗口）/ CaseListDialog（测试点列表）/ MicaWindow（主窗，Mica + 半透卡片）、热键、设置持久化 |
| `evaluator.cpp/.hpp` | 编译/运行/判题核心（评价与 GUI 完全解耦）；`TestCaseResult` 含 `expectedOutput/actualOutput`（供差异比较） |
| `md.cpp/.hpp` | `myd::OJTimer` 校准、CPU/内存计时、速度因子 |
| `difftool.cpp/.hpp` | 按词 LCS 差异算法（`difftool::computeDiff`），纯 QtCore 可单测 |
| `QT.pro` | qmake 工程文件（SOURCES/HEADERS 同步维护） |
| `agent-use/` | **git 忽略**的开发工作区：独立 selftest 工具、单测、日志、临时产物 |
| `rele/` | **git 忽略**的发布暂存目录（windeployqt 产物） |
| `QT.exe-win64.zip` | 入库的发布压缩包（随版本更替，构建后更新并提交） |

## 构建
- 主程序直接 g++ 链接（第三方/内部一致用这条，**发布也用它**）：
  - g++ `-std=c++17 -O2 -Wall -DWIN32 -DUNICODE -D_UNICODE -DQT_WIDGETS_LIB -DQT_GUI_LIB -DQT_CORE_LIB`
  - include: `-I. -I<Qt>/include -I<Qt>/include/QtWidgets -I<Qt>/include/QtGui -I<Qt>/include/QtCore -I<Qt>/mkspecs/win32-g++`
  - link: `-lQt6Widgets -lQt6Gui -lQt6Core -ldwmapi -lpsapi -lshell32 -luser32 -ladvapi32 -lole32`（GUI 加 `-mwindows`）
  - Qt 库：`C:/Qt/6.11.2/mingw_64`；编译器：`E:/Appk/msys64/ucrt64/bin/g++.exe`
- 发布打包：`windeployqt rele/QT/QT.exe --release --compiler-runtime --no-translations` → `Compress-Archive rele/QT/* QT.exe-win64.zip`
- 独立 selftest.exe：**必须 `-static`**，仅链接 Qt6Core；随包不可有其他 MinGW 运行时 DLL（详见 agent-use/selftest-package）
- 工程没有 `Q_OBJECT`/moc 需求；新增源文件记得同步加进 `QT.pro`。

## 代码风格
- **注释与用户可见文本全部用简体中文**；源码 UTF-8（无 BOM）；文件以 CRLF。
- 缩进按文件既有风格，**不得重构改掉**：
  - `main.cpp` / `difftool.cpp` / 所有 `.hpp`：Tab 缩进（界面类体内 2 级 Tab，成员函数内再 1 级）
  - `evaluator.cpp`：**无前导缩进**的扁平风格（函数体行顶格），新增代码保持
- 命名：
  - 成员变量 `m_` 前缀（含类内函数与 lambda 捕获）
  - 类大驼峰、函数小驼峰；枚举常量大写下划线；常量 `k` 前缀
  - 命名空间 `myd::`、`difftool::`、`JudgeVerdict::`
- GUI 约定：子窗口非模态 + 仅关闭按钮（`Qt::Dialog | Qt::WindowCloseButtonHint`）+ `WA_DeleteOnClose`，与「设置」同等地位；窗口标题用 `QStringLiteral`；tooltip 用悬停说明。
- 判题结果顺序化：`evaluateGroups` 是唯一判题入口；输出采集后 `.trimmed()` 再比对（AC 判定即等文本）。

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
- 平台：Windows 11；终端：PowerShell（**持久会话**）。
- Qt 预编译版：`C:\Qt\6.11.2\mingw_64`（动态库，无静态 Qt——Qt6Core.dll 无法内嵌进 exe）。
- g++：`E:\Appk\msys64\ucrt64\bin\g++.exe`（MSYS2 ucrt64，gcc 16.1）；发布用 ucrt64 g++ 链接 mingw_64 的 Qt 库，经验证可用。
- **坑**：持久终端里 PATH 若丢失 `E:\Appk\msys64\ucrt64\bin`，g++ 会无输出地返回 1（加载不到随附 DLL）；编译前确保该路径在 PATH。