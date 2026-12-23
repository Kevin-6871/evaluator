#ifndef CONFIG_HPP
#define CONFIG_HPP

#include <QJsonObject>
#include <QVector>
#include "jsonc.hpp"

// ==================== 新格式配置 schema (P0) ====================
// 普通模式 problem.jsonc (单题) / 批量模式 test.jsonc (tasks[] 元素同构, 无 version)。
// 字段语义与缺省值以 docs/format-spec.md 为准; 校验错误携带字段路径 (语法错误由 jsonc 层给行/列)。
namespace myd
{
namespace cfg
{
	// ---------- 精确有理数 (分数全程整数运算, 无浮点累计) ----------
	struct Exact
	{
		qulonglong num = 0;
		qulonglong den = 1; // ≥1, 每次运算后约分

		Exact() {}
		Exact(qulonglong n, qulonglong d = 1); // 构造即约分

		Exact operator+(const Exact &o) const;
		Exact operator*(const Exact &o) const;
		bool operator==(const Exact &o) const;
		bool operator!=(const Exact &o) const;
		bool operator<(const Exact &o) const;
	};
	// 十进制串精确转有理: "12.5"→25/2, "0.1"→1/10; 非法格式 ok=false
	Exact parseDecimal(const QString &s, bool &ok);
	// 最简形式: 有限小数输出精确小数字符串 ("33.3"), 否则 "num/den" ("100/3"); 整数不带小数点
	QString exactToString(const Exact &e);
	// 四舍五入到 decimals 位显示 (10^-P 单位), 整数运算
	qint64 exactToUnits(const Exact &e, int decimals);

	// ---------- 比较模式 ----------
	enum class CompareMode
	{
		Strict,		 // 严格字节 (trimmed 后全等, 现行为)
		IgnoreSpacesPerLine, // 逐行比 token, 保留行数与空行
		IgnoreWhitespace,	 // 忽略全部空白, 仅比 token 顺序
		Testlib,		 // 运行 testlib checker
	};
	CompareMode parseCompareMode(const QString &s, bool &ok); // 固定串, 大小写敏感
	QString compareModeToString(CompareMode m);
	// expected/actual 为已 trimmed 文本; 非 Strict 模式 CRLF 与 LF 等价
	bool outputsEqual(const QString &expected, const QString &actual, CompareMode mode);

	// ---------- 限制 (继承链: 测试点 > 子任务 > 题目 > 比赛根 defaults > 全局) ----------
	// 未设置 = 继承; 显式 0 = 不限; 负数在加载校验时拒绝
	struct LimitsSpec
	{
		bool timeSet = false;
		double timeMs = 0.0;
		bool memSet = false;
		qint64 memMB = 0;
		bool flagsSet = false; // 整串替换更宽配置
		QString flags;
	};

	// ---------- 测试点 / 子任务 / checker ----------
struct TestPoint
{
	int index = 0;
	QString input;		 // 文件名 (不规则名允许)
	QString output;		// 必填; 磁盘缺失时该点运行期 SKIP
	QString scoreText;	 // 原始值 ("" = 省略)
	Exact score;		 // 配置分值 (省略为 0)
	Exact maxScore;		// 归一后该点满分 (setupTaskScores 填充)
	LimitsSpec limits;	 // 测试点级覆盖
};

struct Subtask
{
	int id = 0; // ≥1, 唯一; 0 保留给隐式子任务
	QVector<int> testIndexes;
	bool bundled = false;
	bool bundledSet = false; // false 且 !bundledSet → 缺省回退 (记日志)
	LimitsSpec limits;		// 子任务级覆盖 (继承链第 2 层)
};

	struct CheckerCfg
	{
		QString source = "checker.cpp"; // 文件名 (普通=项目根, 批量=data/<task>/)
		double timeMs = 1000.0;
		qint64 memMB = 512;
		QString flags;				// 缺省空 = 不附加编译参数, 题目级覆盖
		bool trimming = false;		// 缺省 false (越界分率判 PE); 回退记日志
		bool trimmingSet = false;
	};

	struct TaskConfig
	{
		QString title;
		QString slug;
		QString sourceFile; // 空 = <slug>.cpp
		QString inputFile; // P0 必填 (文件流模式), 仅文件名
		QString outputFile;
		LimitsSpec limits; // 题目级
		CompareMode compare = CompareMode::IgnoreSpacesPerLine; // 题目级可选, 无比赛级覆盖
		bool compareSet = false;
		CheckerCfg checker;
		QVector<TestPoint> tests;
		QVector<Subtask> subtasks;

	// 计算字段 (setupTaskScores 填充)
	bool evenScore = false;				// 均分口径 (全省略或全 0)
	qulonglong scaleNum = 1, scaleDen = 1; // 归一系数 100/S (S=100 时 1/1)
	};

	struct ContestantEntry
	{
		QString slug;
	};

	struct ContestConfig
	{
		int version = 1;
		QString title;
		QString slug; // 比赛 slug, 新比赛目录以其命名
		LimitsSpec defaults; // 比赛根 (继承链第 4 层; 不含 comparisonMode)
		QVector<TaskConfig> tasks;
		QVector<ContestantEntry> contestants;
	};

	// ---------- 校验错误 ----------
	struct ValidationError
	{
		QString field; // 字段路径 (如 "tests[2].score"); 语法错误时为空
		QString message;
		int line = 0; // 仅语法错误 (来自 jsonc)
		int col = 0;
	};

	// ---------- 加载与校验 ----------
	struct TaskLoad
	{
		TaskConfig task;
		QVector<ValidationError> errors; // 非空 = 拒绝评测
		int unsupportedVersion = 0;		// >0 = 检测到更高版本 (GUI 可询问仅本次强行解析)
	};
	// 单个 task 对象校验 (批量 tasks[i] 复用, fieldPrefix 如 "tasks[1]" 拼在字段路径前)
	TaskLoad readTaskObject(const QJsonObject &obj, const QString &fieldPrefix);
	// problem.jsonc 根: version + type + 单题
	TaskLoad loadProblemFile(const QString &path);

	struct ContestLoad
	{
		ContestConfig contest;
		QVector<ValidationError> errors;
		int unsupportedVersion = 0;
	};
	ContestLoad loadContestFile(const QString &path);

	// 分值口径归一 (全省略/全 0 → 均分 100/N; 否则按 100/S 缩放, 全程精确):
	// 成功后填 task.evenScore / scale / 各点 score; 配置错误 (部分省略/负分/重复 index) 时填 errors
	void setupTaskScores(TaskConfig &task, QVector<ValidationError> &errors);
	// 归一化日志行 (S≠100 或均分口径时非空, 供双日志/记录)
	QString scoreNormNote(const TaskConfig &task);

	// 继承解析: 测试点 > 子任务 > 题目 > 比赛根 defaults > 全局
	struct ResolvedLimits
	{
		double timeMs = 0.0;
		qint64 memMB = 0;
		QString flags;
	};
	ResolvedLimits resolveLimits(const TestPoint &tp, const Subtask *st, const TaskConfig &task,
								 const LimitsSpec &contestDefaults, const ResolvedLimits &global);

	// 显示舍入余数分配: values 为各点值 (精确), 返回 10^-P 单位的显示值;
	// 先逐值四舍五入, 舍入余数(对 targetUnits)平均分摊, 不可均分的最小单位从 index 较大者起分配
	QVector<qint64> displayAlloc(const QVector<Exact> &values, int decimals, qint64 targetUnits);

	// ---------- slug 规则 ----------
	// 自动生成: 小写化 + 空格/下划线→连字符 + 合并; 名称含非 ASCII 或其他特殊字符 (非 [A-Za-z0-9 _-])
	// 或转换后为空时返回 false, 需手填
	bool slugify(const QString &name, QString &slug);
	bool isValidSlug(const QString &s); // ^[a-z0-9]+(-[a-z0-9]+)*$

	// ---------- 文件名安全 (仅文件名, 禁子目录/绝对路径/..) ----------
	bool isPlainFileName(const QString &s);
} // namespace cfg
} // namespace myd

#endif // CONFIG_HPP
