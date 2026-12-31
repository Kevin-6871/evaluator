# 更新说明 (2026-12-31) — KJudger 更名, 记录格式 zstd 标准化, P0 新格式与迁移

## 更名与记录格式
- 项目更名 KJudger: 发布产物/MSIX 身份/描述字段全部同步, 远端发布包改名 KJudger.exe
- 记录格式 .mbz 改为 .zstd (标准 zstd 流, 不兼容旧格式, 旧归档不再解压); 结束时自动压缩并删未压缩目录, 缺 libzstd.dll 保留未压缩目录并日志提示
- 构建脚本随附 libzstd.dll 与 testlib.h 进发布目录; 设置→记录管理 双击 .zstd 回放 (自动解压到临时目录)

## 新格式配置 (JSONC)
- 普通题目 problem.jsonc / 批量比赛 test.jsonc: 显式 schema (slug/流名/时限/内存/编译参数/比较模式/测试点 index 与 score/子任务)
- 限制五级继承: 测试点 > 子任务 > 题目 > 比赛根 defaults > 应用全局; 0=不限, 编译参数整串替换
- 分数全程十进制精确有理数 (无浮点累计), 归一化到 100, JSON 报告输出精确值; 显示小数位全局设置 (0-6) 并余数分摊保证合计恰为 100
- 四种比较模式: Strict / IgnoreSpacesPerLine (缺省) / IgnoreWhitespace / testlib; 非 Strict 下 CRLF 与 LF 等价

## testlib checker
- comparisonMode="testlib" 启用: checker 每题每场编译一次跨测试点复用, Job Object 限时 (缺省 1s/512MB)
- 退出码协议 (0=AC/部分分, 3=PE, 4=WA) + "# fraction" 部分分协议; partialScoreTrimming 越界截断开关
- 内置最小 checker 协议 testlib.h, 可经全局设置指定完整版头目录

## 迁移插件 (格式插件契约)
- 首个动态 DLL 插件 mb_format_migrate: 旧格式 (单目录 / test+选手目录) → 新结构, 预览确认后原子提交 (实例锁 + staging + journal 回滚)
- 旧文件名 @权重/*倍率 自动转换为 score; source.in/out 等流名字面量替换带预览; 无法归属数据移入 data/_unmatched/
- 主机仅加载已知插件 (format_plugins\); 未安装时旧项目只读提示

## 评测与操作
- 判题唯一入口 evaluateGroups (配置驱动); 新增判定 PE / SKIP / ABORTED
- "停止评测"按钮: 中止整场, 100ms 分块检查 + Job Object 连带终止全部子进程, 部分结果照常落盘并标记 status=aborted
- 无头入口: QT.exe --eval <jsonc> [--batch] (评测) 与 QT.exe --migrate <旧目录> (脚本/CI 复现); QT.exe --selftest config 内嵌自检
- 导出 JSON 报告 (精确分/子任务/诊断) + HTML 报告新增折叠高级诊断区; 记录 info/detail 扩展 status/configPath/scoreExact/subtask 字段

---
# 更新说明 (2026-12-16)

本次更新覆盖 批量评测模式、评测记录系统、MSIX 打包、计时口径与界面体验 五方面。

## 新功能

### 批量评测模式
- 选择"选手目录"(内含各选手子目录) 后可批量评测多题 × 多选手，异步执行不卡界面，进度实时回传
- 批量结果窗口：选手 × 题目成绩矩阵 + 两级展开逐点明细；评测进行中点开详情即可实时看到判定到达
- 用例名可带 *倍率(>1) / @权重(>0) 规定得分；未显式规定时按均分口径折算 (每测试点 100/测试点数)
- 顶栏"导出"复合按钮：主点击生成 HTML 报告存到记录目录并在文件资源管理器中定位；下拉"另存到…"自选位置

### 评测记录系统
- 每次评测自动存档至 数据根/testresult/<题名>-<随机数>/：info/detail (json+md 双份)、双日志 (base.log 关键 / detail.log 事无巨细带时间戳)、src/ 源码、io/ 逐测试点输入输出与分值
- 批量模式按选手名分层存档并附排名简表
- 结束自动 zstd 压缩为 .zstd 存档 (缺 libzstd.dll 时保留未压缩目录并提示)
- 设置→记录管理：双击条目打开评测详情 (.zstd 自动解压到临时目录)、删除选中 / 清除全部 / 打开记录文件夹

### MSIX 打包
- 一键构建 msix/out/KJudger.msix (清单校验 + 自签证书 + makeappx 打包)，随附安装/信任证书说明
- 数据根编译期开关：MSIX/发布模式写盘落 %LOCALAPPDATA%\<appId>\，便携模式保持原行为

## 修复

- 高 DPI 下勾选框对勾截断：复选框改为自绘 Fluent 指标 (任意缩放完整渲染)，不再强制控件尺寸
- 只读控件 (详情树/记录列表/日志窗/差异分栏) 去除选中与焦点高亮
- TLE 测试点 OJ 时长按时限兜底显示；校准改 QPC 高分辨口径 + 专用高优先级线程
- .zstd 解压/残留目录/detail.json 缺失等多处记录链路问题；libzstd.dll 部署与任意 CWD 运行兼容

## 界面与交互

- 按钮样式统一 (单一生成器)，设置/主窗尺寸优化，"界面美化"复选框置顶左对齐
- 设置新增编译器路径配置 (留空时从 PATH 自动发现，输入框下实时显示 g++ 位置提示)

## 工程与文档

- 源码迁移至 src/ 目录布局；全仓 clang-format 统一 (Allman, Tab=4, CRLF)
- rele-build.ps1 新增 -DataRoot 参数；发布覆盖时保留 testresult/ 评测记录与配置
- AGENTS/CLAUDE 协作文档与 README 同步 (均分口径/记录系统/MSIX/TLE 计时口径/PATH 时序陷阱)
