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

// 前置声明 (record.hpp 反向依赖本头, 此处不得包含, 避免循环)
namespace myd { namespace record { class Session; } }

namespace JudgeVerdict
{
	enum Verdict
	{
		OK = 0, TLE_CPU = 1, TLE_WALL = 2, RUN_ERR = 3, MLE = 4, AC = 5, WA = 6, CE = 7,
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

  signals:
	// 单个测试点完成（包含完整的 wallMs）
	void caseFinished(const QString &contestantName, const QString &problemName, int caseIndex,
					  int verdict, double cpuMs, double ojMs, double wallMs, double memMB, int score,
					  const QString &inputFile, const QString &ansFile, const QString &expected, const QString &actual);
	void problemFinished(const QString &contestantName, const QString &problemName);
	void progressTick(int completed, int total);
	
	// 评测结束（统一批量与单文件）
	void batchFinished(bool ok, const QVector<BatchContestantResult> &results, const QString &compileOut);

  private:
	bool ensureWrapper(int core, double cpuLimitMs, double wallLimitMs, size_t memLimitBytes, const QString &exeName, QString &output);
	bool runPrepared(const QString &exeBase, size_t memSoftMB, double &cpuTimeMs, double &wallTimeMs, size_t &peakMem, QString &output, int &verdict);
	static void rewriteSourceStreams(const QString &destCpp, const QString &baseName);
	
	void runContestantProblem(const QString &baseDir, const QString &flags, int coreIdx, const JudgeLimits &limits, 
                              const BatchEvalProblem &prob, const QString &dirPath, const QString &crName, BatchProblemResult &pr, QString &compileOut, 
                              bool *conflictDetected, int &completedTasks, int totalTasks, bool isSingleMode);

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
};

Q_DECLARE_METATYPE(QVector<BatchContestantResult>)
Q_DECLARE_METATYPE(BatchContestantResult)
Q_DECLARE_METATYPE(BatchProblemResult)
Q_DECLARE_METATYPE(TestCaseResult)

#endif // EVALUATOR_HPP
