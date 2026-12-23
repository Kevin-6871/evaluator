#ifndef EVALUATOR_HPP
#define EVALUATOR_HPP

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QTemporaryDir>
#include <QFile>
#include <functional>
#include <cstddef>
#include <atomic>
#include <QHash>

// 前置声明 (record.hpp 反向依赖本头, 此处不得包含, 避免循环)
namespace myd { namespace record { class Session; } }

// 新格式配置 (P0): 类型/校验/精确分数/比较模式
#include "config.hpp"

namespace JudgeVerdict
{
	enum Verdict
	{
		OK = 0, TLE_CPU = 1, TLE_WALL = 2, RUN_ERR = 3, MLE = 4, AC = 5, WA = 6, CE = 7,
		PE = 8,	   // 呈现错误 (testlib checker exit 3 / 越界分率 / checker 异常)
		SKIP = 9,	 // 跳过 (答案缺失 / checker 异常后跳过 / 中止后未评)
		ABORTED = 10 // 评测被用户中止 (进行中点)
	};
	QString toString(int verdict);
} // namespace JudgeVerdict

struct TestCaseResult
{
	int index = 0;
	QString inputFile;
	QString ansFile;
	double cpuTimeMs = 0.0;
	double ojTimeMs = 0.0;
	double wallTimeMs = 0.0;
	size_t peakMemBytes = 0;
	int verdict = JudgeVerdict::OK;
	QString expectedOutput;
	QString actualOutput;
	int multiplier = 1;
	int weight = 0;
	int score = 0;
	// 新格式字段
	int subtaskId = 0;			 // 所属子任务 (0 = 隐式)
	QString scoreExact;			 // 该点所得分精确值 ("0"/"50"/"1/3")
	QString maxExact;				// 该点满分归一后精确值
	myd::cfg::Exact earnedVal;		// 所得分精确值 (内部计算用; 与 scoreExact 同值)
	myd::cfg::Exact maxVal;			// 满分精确值 (内部计算用)
	QString partialFraction;		// checker 部分分率十进制串 ("0.5"), 无则空
	QString note;				 // 说明 (答案缺失/checker 异常/中止等)
};

struct JudgeLimits
{
	double ojLimitMs = 1000.0;
	double tleHardScale = 1.5;
	size_t memLimitMB = 256;
	double memHardScale = 1.5;
};

struct BatchEvalProblem
{
	QString name;
};

// 子任务级结果 (新格式)
struct SubtaskResult
{
	int id = 0;
	bool bundled = false;
	QString earnedExact; // 子任务所得分精确值
	QString maxExact;	 // 子任务满分 (其测试点之和)
	QVector<int> pointIndexes;
};

struct BatchProblemResult
{
	QString problemName;
	bool srcFound = true;
	int verdict = JudgeVerdict::OK;
	int acCount = 0;
	int totalCount = 0;
	int totalWeightedScore = 0;
	int rawScoreSum = 0;
	int score = 0;
	bool scoreError = false;
	// 得分口径: 无显式 *倍率(>1)/@权重(>0) 时为均分 (每测试点 = 100/测试点数), 由 computeProblemScore 置位
	bool evenScore = false;
	QVector<TestCaseResult> cases;
	// 新格式字段
	QString scoreExact;			// 题级总分精确值 ("33.3"/"100/3")
	myd::cfg::Exact problemEarnedVal; // 题级总分精确值 (内部计算用)
	QString comparisonModeName; // 比较模式 (Strict/IgnoreSpacesPerLine/IgnoreWhitespace/testlib)
	bool aborted = false;		// 被用户中止 (未评完)
	bool checkerFailed = false; // checker 异常 (剩余点已跳过)
	QVector<SubtaskResult> subtasks;
};

struct BatchContestantResult
{
	QString dirPath;
	QString name;
	bool found = true;
	QVector<BatchProblemResult> problems;
};

class EvaluatorCore : public QObject
{
	Q_OBJECT

  public:
	explicit EvaluatorCore(const QString &exeDir, QObject *parent = nullptr);
	~EvaluatorCore();

	void setCompilerPath(const QString &path);
	QString resolveCompiler();

	bool compile(const QString &srcPath, const QString &flags, QString &output, const QString &outputBaseName = QString());

	// ★ 记录系统接线 (GUI 拥有 Session, 核心仅写入; 详见 record.hpp 线程模型注释)
	void setRecordSession(myd::record::Session *s) { m_record = s; }
	// 探测 Job Object 是否可用 (主进程内试探, 容器策略下 SetInformationJobObject 会失败 → 降级)
	bool probeJobSupport();
	bool jobSupported() const { return m_jobSupported; }
	// 最近一次 wrapper 编译输出 (记录 detail.json 内嵌用)
	QString lastWrapperOut() const { return m_lastWrapperOut; }

	// ★ 批量评测
	bool batchEvaluate(const QString &baseDir, const QString &flags, int core, const JudgeLimits &limits,
					   const QVector<BatchEvalProblem> &problems, QString &compileOut, bool calibrationNeeded, bool *conflictDetected);
					   
	// ★ 单文件评测（完全复用底层处理逻辑）
	bool singleEvaluate(const QString &srcPath, const QString &flags, int core, const JudgeLimits &limits, QString &compileOut);

	// ★ 新格式配置驱动评测 (P0 唯一判题入口; 普通 problem.jsonc / 批量 test.jsonc)
	struct GroupEvalSpec
	{
		QString projectDir;		 // 普通=项目目录; 批量=比赛目录
		QString configPath;		 // 配置文件绝对路径
		QString sourceRoot;		 // 批量: source/ 根 (选手目录层); 普通: 空
		int core = -1;			 // 绑核 (≥0; -1 不绑)
		double globalOjLimitMs = 1000.0; // 全局兜底 (继承链末端)
		qint64 globalMemMB = 256;
		QString globalFlags;		// 全局编译参数 (空 = GUI 默认)
		double tleHardScale = 1.5; // 全局 TLE/MEM 硬线比例
		double memHardScale = 1.5;
		QString testlibDir;		 // testlib.h 目录 (-I; 空 = 由 checker 编译失败提示)
		bool isBatch = false;
	};
	bool evaluateGroups(const GroupEvalSpec &spec, QString &compileOut);

	// 中止: 请求终止整场 (工作线程在检查点响应; 杀当前 wrapper → Job 连带子进程)
	void requestAbort() { m_abortRequested = true; }
	bool abortRequested() const { return m_abortRequested.load(); }

  signals:
	// 单个测试点完成（包含完整的 wallMs）
	void caseFinished(const QString &contestantName, const QString &problemName, int caseIndex,
					  int verdict, double cpuMs, double ojMs, double wallMs, double memMB, int score,
					  const QString &inputFile, const QString &ansFile, const QString &expected, const QString &actual);
	void problemFinished(const QString &contestantName, const QString &problemName);
	void progressTick(int completed, int total);
	
	// 评测结束（统一批量与单文件; aborted = 用户中止整场; 调用方必须传 4 参, 勿用默认参数）
	void batchFinished(bool ok, const QVector<BatchContestantResult> &results, const QString &compileOut, bool aborted);

  private:
	bool ensureWrapper(int core, double cpuLimitMs, double wallLimitMs, size_t memLimitBytes, const QString &exeName, QString &output);
	// 新格式 wrapper: 运行期读 time_args.txt 决定 argv (checker 传参); captureOut=true 时
	// 进程输出落 checker_result.txt; time_result.txt 第 5 字段为进程退出码
	bool ensureWrapper2(int core, double cpuLimitMs, double wallLimitMs, size_t memLimitBytes,
					   const QString &exeName, bool argsMode, bool captureOut, QString &output);
	bool compilePure(const QString &srcPath, const QString &flags, QString &output, const QString &baseName, bool stageHeaders,
					 const QStringList &extraArgs = QStringList());
	bool runPrepared(const QString &exeBase, size_t memSoftMB, double &cpuTimeMs, double &wallTimeMs, size_t &peakMem, QString &output, int &verdict);
	// 带中止检查的运行 (100ms 分块等待; 中止时 kill wrapper → Job KILL_ON_JOB_CLOSE 连杀子进程)
	bool runPreparedAbortable(const QString &exeBase, size_t memSoftMB, double &cpuTimeMs, double &wallTimeMs,
							  size_t &peakMem, QString &output, int &verdict, int &procExitCode, bool &killedByAbort);
	static void rewriteSourceStreams(const QString &destCpp, const QString &baseName);
	
	void runContestantProblem(const QString &baseDir, const QString &flags, int coreIdx, const JudgeLimits &limits, 
                              const BatchEvalProblem &prob, const QString &dirPath, const QString &crName, BatchProblemResult &pr, QString &compileOut, 
                              bool *conflictDetected, int &completedTasks, int totalTasks, bool isSingleMode);
	// 新格式: 单选手 × 单题
	void runGroupTask(const GroupEvalSpec &spec, const myd::cfg::TaskConfig &task, const myd::cfg::LimitsSpec &contestDefaults,
					  const myd::cfg::ResolvedLimits &global, const QHash<QString, QString> &checkerMap, const QString &testlibDir,
					  const QString &srcDir, const QString &contestant,
					  BatchContestantResult &cr, BatchProblemResult &pr, QString &compileOut, int &completed, int total);

	QString m_exeDir;
	QString m_testDir;
	QString m_compilerPath;

	bool m_wrapperReady;
	int m_wrapperCore;
	double m_wrapperCpuLimitMs;
	double m_wrapperWallLimitMs;
	size_t m_wrapperMemLimitBytes;
	QString m_wrapperExeName;
	// Job Object 是否可用 (SetInformationJobObject 失败时置 false, 降级: TLE-WALL 保留, TLE-CPU/MLE 峰值近似)
	bool m_jobSupported = true;
	myd::record::Session *m_record = nullptr; // 记录会话 (GUI 拥有, 仅指针传递, 不析构)
	QString m_lastWrapperOut;                  // 最近一次 wrapper 编译输出
	std::atomic<bool> m_abortRequested{false};  // 中止请求 (GUI 直调 requestAbort, 工作线程检查)
	// 新格式 wrapper 缓存 (与旧 ensureWrapper 独立)
	bool m_wrapper2Ready = false;
	int m_wrapper2Core = -2;
	double m_wrapper2CpuLimitMs = -1.0;
	double m_wrapper2WallLimitMs = -1.0;
	size_t m_wrapper2MemLimitBytes = 0;
	QString m_wrapper2ExeName;
	bool m_wrapper2ArgsMode = false;
	bool m_wrapper2CaptureOut = false;
};

Q_DECLARE_METATYPE(QVector<BatchContestantResult>)
Q_DECLARE_METATYPE(BatchContestantResult)
Q_DECLARE_METATYPE(BatchProblemResult)
Q_DECLARE_METATYPE(TestCaseResult)
Q_DECLARE_METATYPE(SubtaskResult)

#endif // EVALUATOR_HPP
