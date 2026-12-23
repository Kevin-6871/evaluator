# KJudger 新格式配置 (P0 schema)

本文件是 P0 新格式的最小说明: 字段、目录布局、缺省值、迁移规则与常见错误。配置为 JSONC (支持 `//` 注释、`/* */` 块注释与尾逗号)。评测器只读配置, 不写回; 未知字段忽略并记日志。

## 普通题目 (problem.jsonc)

```text
<project>/
  problem.jsonc
  <slug>.cpp            (主源; source 字段可改文件名)
  <slug>.h 等头文件      (同目录依赖会随编译暂存)
  <slug>-<index>.in/.out (测试数据; 文件名以 tests[] 为准)
  checker.cpp           (仅 comparisonMode="testlib")
```

```jsonc
{
  "version": 1,                    // 必填; 当前仅支持 1
  "type": "normal",                // 必填; P0 仅 normal
  "title": "A+B",                  // 可选, 显示名
  "slug": "aplusb",                // 必填; 小写字母/数字/连字符
  "source": "aplusb.cpp",          // 可选; 缺省 <slug>.cpp; 仅文件名
  "inputFile": "aplusb.in",        // 必填; 选手程序读取的流名 (仅文件名)
  "outputFile": "aplusb.out",      // 必填; 选手程序写出的流名 (仅文件名)
  "timeLimitMs": 1000,             // 可选; OJ 时限; 0=不限; 负数无效
  "memoryLimitMB": 256,            // 可选; 0=不限
  "compileFlags": "-std=c++17 -O2",// 可选; 整串替换更宽配置
  "comparisonMode": "IgnoreSpacesPerLine",
  "tests": [
    {
      "index": 1,                  // 必填; 唯一正整数; 允许跳号; 用于排序与子任务引用
      "input": "aplusb-1.in",      // 必填; 仅文件名
      "output": "aplusb-1.out",    // 必填; 磁盘缺失时该点运行期 SKIP (不计分, 不重新归一化)
      "score": 5                   // 可选; 整数/小数/0; 全部填写或全部省略
    }
  ],
  "subtasks": [                    // 可选
    { "id": 1, "tests": [1, 2], "bundledTesting": false }  // id≥1 且唯一; 0 保留给隐式子任务
  ]
}
```

## 批量比赛 (test.jsonc)

```text
<contest>/
  test.jsonc
  data/<task.slug>/        (该题测试数据 + 可选 checker.cpp)
  source/<contestant.slug>/ (该选手各题源码 <task.slug>.cpp + 依赖)
```

根对象: `version`、`type`、`title`、`slug` (比赛 slug)、`defaults` (可选 `{timeLimitMs, memoryLimitMB, compileFlags}`, 继承链第 4 层; 不含 comparisonMode)、`tasks[]` (元素同普通题目, 无 version)、`contestants[]` (`{"slug": ...}`)。

要点:

1. 选手名单是评测依据: 名单目录/源码缺失 → 标记缺失并继续; `source/` 下多余目录 → 忽略并提示。
2. 比赛可保存空 tasks/contestants, 但开始评测时两者必须非空。

## 限制继承

`测试点 > 子任务 > 题目 > 比赛 defaults > 应用全局`。更具体者整体替换 (compileFlags 亦然)。`0` 表示不限; 负数为配置错误。核心绑定、TLE/MEM 硬线比例、参考机因子仅由应用全局设置控制。

## 比较模式 (题目级, 无比赛级覆盖)

1. `Strict`: trimmed 后字节相等 (迁移后的旧行为)。
2. `IgnoreSpacesPerLine` (缺省): 逐行比 token, 保留行数与空行, 行内空格/Tab 数量与位置忽略。
3. `IgnoreWhitespace`: 全部空白忽略, 仅比 token 顺序。
4. `testlib`: 运行该题 checker。

非 Strict 模式下 CRLF 与 LF 等价。

## testlib checker

1. 位置: 普通=项目根 `checker.cpp` (可 `checker.source` 改文件名); 批量=`data/<task.slug>/checker.cpp`。
2. 编译: 每题每次评测一次, 测试点间复用; 缺省不附加编译参数 (可 `checker.compileFlags` 覆盖); 头文件用应用目录内置 `testlib.h` (最小 checker 协议版), 全局设置 "testlib 头目录" 可指定完整版替换。
3. 调用: `checker <input> <output> <answer>`; 限制缺省 1s/512MB (可按题覆盖)。
4. 退出码: `0` = AC (stdout 首行 `# <fraction> <reason>` → 部分分, fraction 属于 [0,1] 精确十进制); `3` = PE; `4` = WA; 其他/超时/崩溃 = checker 异常 (判 PE 并跳过该题剩余测试点)。
5. `partialScoreTrimming` (题目级, 缺省 false): 分率越界判 PE; true 时截断到 [0,1]。

## 分数与子任务

1. `score` 全省略或全 0 → 均分口径 (每点 100/N), 记日志, 不写回配置。
2. 显式分数 → 题级归一化到 100 (S 不为 100 时按比例缩放, 记录归一化前后)。
3. 存储: 能精确表示为有限小数用精确小数, 否则 `"num/den"` (如 `"100/3"`); JSON 报告输出精确值。
4. 显示: 全局设置 "分数显示小数位" (0-6, 缺省 1); 逐点四舍五入后余数平均分摊, 不可均分的最小显示单位从 index 较大者起分配, 保证显示合计恰为 100。
5. 子任务: 分数恒为其测试点分数之和; `bundledTesting: true` 时全部点满分才得分, 否则 0; 未分配点归隐式子任务 0 (恒非捆绑); 捆绑内遇 SKIP → 整捆 0 分。

## 版本与未知字段

`version` 大于 1 → 默认取消评测; GUI 可选择仅本次强行解析 (不保证鲁棒性)。未知字段忽略 (解析时保留原文档, 供后续 GUI 编辑器写回)。"仅文件名"字段禁止 `/`、`\`、`..`、绝对路径。

## 迁移 (旧格式 → 新格式)

1. 普通: 选择旧 `.cpp` → 自动生成 `problem.jsonc`; 主源改名 `<slug>.cpp`; 数据改名 `<slug>-<index>.in/out`; `source.in/out` 或 `<旧stem>.in/out` 流名字面量替换为 `<slug>.in/out` (预览 diff)。
2. 批量: 选择旧目录 (含 `test/`) → 生成 `test.jsonc`、`data/<task.slug>/`、`source/<contestant.slug>/`; 题目 = 选手 .cpp 名与 test/ 数据前缀的并集; 无法归属的数据移入 `data/_unmatched/` (可选拒绝迁移)。
3. 旧文件名 `@N`/`*N` 分值标记转换为 `score` (同点双标 → 迁移终止, 不改动项目)。
4. 迁移预览可确认; 提交为原子操作 (实例锁 + staging + journal 逆序回滚); 迁移后的项目 `comparisonMode` 固定 `Strict` (保持旧行为)。
5. slug 自动生成: 小写化, 空格/下划线/点 → 连字符; 含非 ASCII 或其他特殊字符时需手填。

## 常见错误

| 现象 | 原因 |
| --- | --- |
| tests[].score 必须全部填写或全部省略 | 部分测试点带 score |
| slug 大写校验失败 | slug 含大写或非法字符 |
| 引用了不存在的测试点 index | subtasks.tests 引用错误 |
| 一个测试点至多属于一个显式子任务 | 子任务重叠 |
| 答案文件缺失 (SKIP) | tests[].output 指向的文件不在数据目录 |
| checker 异常 (跳过剩余点) | checker 崩溃/超时/退出码异常 |
| 分率越界 (>1) | checker 部分分 >1 且未开 partialScoreTrimming |
| 配置版本 N 不受支持 | version > 1 (可用 GUI 强行解析) |
