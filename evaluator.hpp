#ifndef EVALUATOR_HPP
#define EVALUATOR_HPP

#include <QString>
#include <QStringList>
#include <QVector>
#include <QTemporaryDir>
#include <functional>
#include <cstddef>

// ==================== 判题结论定义 ====================
// 时间限制模型 (DOMjudge 思路):
//   CPU 软限: wrapper 轮询 Job Object 记账 (JOBOBJECT_BASIC_ACCOUNTING_INFORMATION.TotalUserTime,
//              作业级用户态累计时间), 超限即 TerminateJobObject → TLE_CPU
//   硬时限(墙钟): wrapper 轮询 GetTickCount 墙钟, 超限即 TerminateJobObject → TLE_WALL (防休眠/IO 卡死)
//   内存限制: 运行后比对峰值专用内存 (PeakJobMemoryUsed) > 限制 → MLE
namespace JudgeVerdict
{
	enum Verdict
	{
		OK = 0,		  // 正常完成 (尚未比对答案)
		TLE_CPU = 1,  // 用户态CPU时间超过软时限
		TLE_WALL = 2, // 墙钟超过硬时限
		RUN_ERR = 3,  // 运行层错误 (wrapper 启动失败等)
		MLE = 4,	  // 峰值专用内存超过内存限制
		AC = 5,		  // 答案正确 (比对通过)
		WA = 6,		  // 答案错误 / 缺少输出 / 缺少答案
		CE = 7,		  // 编译错误
	};

	// 判词 → 表格展示用短标签
	QString toString(int verdict);
} // namespace JudgeVerdict

// ==================== 单组测试结果 ====================
struct TestCaseResult
{
	int index = 0;					// 组号 (1..N)
	QString inputFile;				// 输入文件名 (如 aaa-1.in / aaa_2.in)
	QString ansFile;				// 答案文件名 (如 aaa-1.out / aaa_3.out)
	double cpuTimeMs = 0.0;			// 本地用户态 CPU 时间 (ms)
	double ojTimeMs = 0.0;			// 折算 OJ 预估用时 (ms) = cpu × 速度因子
	double wallTimeMs = 0.0;		// 墙钟用时 (ms)
	size_t peakMemBytes = 0;		// 峰值专用内存 (bytes)
	int verdict = JudgeVerdict::OK; // JudgeVerdict
	QString expectedOutput;			// 正解输出 (规范化后, 供评测详情差异比较)
	QString actualOutput;			// 实际输出 (规范化后)
	int multiplier = 1;				// 测试点倍数 (从文件名 *N 解析, 默认 1)
	int weight = 0;					// 测试点权重 (从文件名 @N 解析, 0=未指定, 自动等分)
	int score = 0;					// 该测试点得分 (评测后计算)

	// ---- 窗口/进程标识 (P2 口径修正新增; 供 ETW 按 PID+QPC 窗口切片) ----
	quint32 pid = 0;		// 被测程序 PID (wrapper 回报, 失败为 0)
	quint64 qpcStart = 0;	// 运行窗口起点 (QPC 原始计数, 与 ETW 时间戳同域)
	quint64 qpcEnd = 0;		// 运行窗口终点 (QPC 原始计数)
};

// ==================== 评测限制参数 ====================
struct JudgeLimits
{
	double ojLimitMs = 1000.0; // OJ 标准时限 (参考机刻度, ms)
	double tleHardScale = 1.5; // TLE 硬线比例: 墙钟硬时限 = CPU 软限 × 此值
	size_t memLimitMB = 256;   // 内存软限 (MB), 峰值超过判 MLE
	double memHardScale = 1.5; // MEM 硬线比例: 内存硬杀线 = 软限 × 此值
};

// ==================== 批量评测数据结构 ====================
// 待评测题目 (由 GUI 扫描各选手子目录汇总得到)
struct BatchEvalProblem
{
	QString name; // 题目名称 (源文件基名)
};

// 单题评测结果 (按题目分组, 避免多测试点题目串位)
struct BatchProblemResult
{
	QString problemName;			 // 题目名称
	bool srcFound = true;			 // 选手目录中是否存在该题源文件 (false → 显示"未找到")
	int verdict = JudgeVerdict::OK;	 // 该题总体判定 (全 AC 为 AC, 否则取首个非 AC 判词)
	int acCount = 0;				 // AC 的测试点数
	int totalCount = 0;				 // 测试点总数
	int totalWeightedScore = 0;		// 原始加权总分 (weight 累加, 未配置时为 totalCount)
	int rawScoreSum = 0;				// 原始得分和 (AC 计数或 weighted AC 数)
	int score = 0;					 // 最终百分制得分 (0..100)
	bool scoreError = false;			 // 权重配置错误 (总和 > 100)
	QVector<TestCaseResult> cases;	 // 各测试点详细结果 (供"评测详情"逐行展示)
};

struct BatchContestantResult
{
	QString dirPath;						 // 选手子目录路径
	QString name;							 // 选手名称 (目录名)
	bool found = true;						 // 目录是否存在
	QVector<BatchProblemResult> problems;	 // 与传入题目列表同序
};

// ==================== 编译+运行+判题核心声明 ====================
class EvaluatorCore
{
  public:
	explicit EvaluatorCore(const QString &exeDir);
	~EvaluatorCore();

	// 设置用户指定的编译器路径 (如 "C:/msys64/ucrt64/bin/g++.exe")
	void setCompilerPath(const QString &path);

	// 解析可用的 C++ 编译器（优先用户工具链，回退 PATH 中 g++）
	QString resolveCompiler();

	// 编译 srcPath 到临时目录，产出 <baseName>.exe。
	// 编译前会把复制到临时目录的源码里的文件流名改写为与源文件同名:
	//   aaa.cpp 内 freopen("source.in", ...) → freopen("aaa.in", ...)
	//   aaa.cpp 内 freopen("source.out", ...) → freopen("aaa.out", ...)
	// (当 baseName == "source" 时改写为空操作, 保持旧单样例流程兼容)
	bool compile(const QString &srcPath, const QString &flags, QString &output, const QString &outputBaseName = QString());

	// 用 wrapper 运行 source.exe，测量用户态 CPU 时间与峰值内存，并比对答案 (AC/WA)。
	// limits.ojLimitMs     = OJ 标准时限 (参考机刻度, ms)
	// limits.tleHardScale  = TLE 硬线比例 (墙钟硬时限 = CPU 软限 × 比例)
	// limits.memLimitMB    = 内存软限 (MB)
	// limits.memHardScale  = MEM 硬线比例 (内存硬杀线 = 软限 × 比例)
	// 内部把 OJ 时限换算成本地 CPU 限额: localLimit = ojLimit / speedFactor
	// 输出: cpuTimeMs=用户态CPU时间(ms), wallTimeMs=墙钟时长(ms), peakMem=峰值专用内存
	bool run(int core, const JudgeLimits &limits, double &cpuTimeMs, double &wallTimeMs, size_t &peakMem, QString &output, int &verdict);

	// ---------- 批量评测 ----------
	// 对指定目录下的选手子文件夹进行批量评测。
	// baseDir:         主目录（直接包含选手子文件夹）
	// flags:           编译参数
	// core:            绑核编号（-1 不绑）
	// limits:          评测限制参数
	// problems:        题目列表（已按字母/数字顺序排列），由调用方扫描并传入
	// results:         输出：每位选手的评测结果（按选手目录名排序）
	// compileOut:      输出：综合编译/流程文本
	// calibrationNeeded: 若为 true，每评完一题后重新校准
	// progressCallback: 可选，每评完一题后回调 (problemIdx, totalProblems, completedCases)
	using ProgressCallback = std::function<void(int, int, int)>;
	bool batchEvaluate(const QString &baseDir, const QString &flags, int core, const JudgeLimits &limits,
					   const QVector<BatchEvalProblem> &problems, QVector<BatchContestantResult> &results,
					   QString &compileOut, bool calibrationNeeded, bool *conflictDetected = nullptr,
					   ProgressCallback progressCallback = nullptr);
	// 探测 <base>-N.in / <base>_N.in 与 <base>-N.out / <base>_N.out (N=1..100)。
	// inputFiles/ansFiles 依次存放每组输入/答案的绝对路径; 若某组只有输入没有答案,
	// 对应 ansFiles 为空字符串。返回找到的组数。
	int findTestGroups(const QString &srcPath, QStringList &inputFiles, QStringList &ansFiles) const;

	// 完整多组评测:
	//   1. 编译 (自动把源码文件流改写为与源文件同名)
	//   2. 探测测试组 (aaa-1.in / aaa_2.out, 最多 100 组)
	//   3. 逐组: 复制 aaa-N.in → aaa.in, aaa-N.out → aaa.ans,
	//            运行被评测程序 (读 aaa.in, 写 aaa.out), 与 aaa.ans 比对
	//   4. 汇总成表格输出到 tableText, 每组成绩写入 results
	// compileOut 返回编译过程/结果文本; 返回 false 表示编译失败 (CE)。
	bool evaluateGroups(const QString &srcPath, const QString &flags, int core, const JudgeLimits &limits, QString &compileOut, QString &tableText, QVector<TestCaseResult> &results);

  private:
	// 编译 wrapper (带缓存: 同一实例参数不变时只编译一次)
	// memLimitBytes = 内存硬杀线 (bytes), 传入 JOB_OBJECT_LIMIT_JOB_MEMORY
	bool ensureWrapper(int core, double cpuLimitMs, double wallLimitMs, size_t memLimitBytes, const QString &exeName, QString &output);

	// 运行 <exeBase>.exe (须已 ensureWrapper), 测量 CPU/墙钟/峰值内存, 返回 wrapper 层判词 (0..4)
	// memSoftMB = 内存软限 (MB), 用于结束后判定 MLE
	bool runPrepared(const QString &exeBase, size_t memSoftMB, double &cpuTimeMs, double &wallTimeMs, size_t &peakMem, QString &output, int &verdict);

	// 把 destCpp 内 "source.in"/"source.out" 字符串改写为 "<baseName>.in"/"<baseName>.out"
	static void rewriteSourceStreams(const QString &destCpp, const QString &baseName);

	QString m_exeDir;
	QString m_testDir;
	QString m_compilerPath; // 用户通过 --gcc-path 指定的编译器路径

	// wrapper 缓存
	bool m_wrapperReady;
	int m_wrapperCore;
	double m_wrapperCpuLimitMs;
	double m_wrapperWallLimitMs;
	size_t m_wrapperMemLimitBytes;
	QString m_wrapperExeName;
};

#endif // EVALUATOR_HPP