#include "evaluator.hpp"

#include <algorithm>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QTextStream>
#include <QDateTime>
#include <QCoreApplication>
#include <QRandomGenerator>
#include <QStandardPaths>

#include "md.hpp"

// 工具链候选路径：优先用户环境的 llvm-mingw，找不到时回退到 PATH 中的 g++
#ifdef Q_OS_WIN
static const char *const COMPILER_CANDIDATES[] = {
	"C:/Qt/Tools/llvm-mingw1706_64/bin/g++.exe",
	"C:/Qt/Tools/mingw1310_64/bin/g++.exe",
	"C:/Qt/Tools/mingw810_64/bin/g++.exe",
};
#endif

// ==================== 判词 → 短标签 ====================
namespace JudgeVerdict
{
	QString toString(int verdict)
	{
		switch (verdict)
		{
			case JudgeVerdict::AC:
				return "AC";
			case JudgeVerdict::WA:
				return "WA";
			case JudgeVerdict::TLE_CPU:
				return "TLE-CPU";
			case JudgeVerdict::TLE_WALL:
				return "TLE-WALL";
			case JudgeVerdict::MLE:
				return "MLE";
			case JudgeVerdict::RUN_ERR:
				return "RE";
			case JudgeVerdict::CE:
				return "CE";
			case JudgeVerdict::OK:
			default:
				return "OK";
		}
	}
} // namespace JudgeVerdict

namespace {

// 从测试点文件基名中解析 *N (倍数) 和 @N (权重) 后缀
// 例如 "aplusb-1*3" → {multiplier=3, weight=0}
//         "aplusb-3@25" → {multiplier=1, weight=25}
//         无后缀 → {multiplier=1, weight=0}
struct StemMeta
{
	int multiplier = 1;
	int weight = 0;
	bool hasConflict = false; // *N 与 @N 同时出现 → 互斥
};

StemMeta parseStemMeta(const QString &stem)
{
	StemMeta m;
	int n = stem.size();
	bool hasStar = false, hasAt = false;
	for (int i = n - 1; i >= 0; --i)
	{
		if (stem[i] == '*')
		{
			hasStar = true;
			QString numStr;
			for (int j = i + 1; j < n && stem[j].isDigit(); ++j)
				numStr += stem[j];
			if (!numStr.isEmpty() && numStr.toInt() > 0)
				m.multiplier = numStr.toInt();
		}
		else if (stem[i] == '@')
		{
			hasAt = true;
			QString numStr;
			for (int j = i + 1; j < n && stem[j].isDigit(); ++j)
				numStr += stem[j];
			if (!numStr.isEmpty() && numStr.toInt() > 0)
				m.weight = numStr.toInt();
		}
		else if (!stem[i].isDigit() && !stem[i].isLetter() && stem[i] != '-' && stem[i] != '_' && stem[i] != '.')
		{
			break;
		}
	}
	m.hasConflict = hasStar && hasAt; // 倍率与权重同时存在 → 互斥冲突
	return m;
}

// 计算批量评测中每题的分数 (百分制)
void computeProblemScore(BatchProblemResult &pr)
{
	if (pr.cases.isEmpty())
	{
		pr.totalWeightedScore = 0;
		pr.rawScoreSum = 0;
		pr.score = 0;
		pr.scoreError = false;
		return;
	}
	int totalWeighted = 0;
	int rawSum = 0;
	for (const TestCaseResult &r : pr.cases)
	{
		int w = r.weight > 0 ? r.weight : r.multiplier;
		totalWeighted += w;
		if (r.verdict == JudgeVerdict::AC)
			rawSum += w;
	}
	pr.totalWeightedScore = totalWeighted;
	pr.rawScoreSum = rawSum;
	if (totalWeighted > 100)
	{
		pr.scoreError = true;
		pr.score = 0;
	}
	else if (totalWeighted == 0)
	{
		pr.scoreError = true;
		pr.score = 0;
	}
	else
	{
		pr.scoreError = false;
		pr.score = qRound((double)rawSum * 100.0 / (double)totalWeighted);
	}
}

} // namespace

// ==================== 表格自适应宽度工具 ====================
namespace
{

	// 计算字符串在等宽字体下的显示列宽 (CJK/全角字符按 2 列计)
	int displayWidth(const QString &s)
	{
		int w = 0;
		for (const QChar &c : s)
		{
			const ushort u = c.unicode();
			if ((u >= 0x1100 && u <= 0x115F) || (u >= 0x2E80 && u <= 0x303E) || (u >= 0x3041 && u <= 0x33FF) || (u >= 0x3400 && u <= 0x4DBF) || (u >= 0x4E00 && u <= 0x9FFF) ||
				(u >= 0xA000 && u <= 0xA4CF) || (u >= 0xAC00 && u <= 0xD7A3) || (u >= 0xF900 && u <= 0xFAFF) || (u >= 0xFE30 && u <= 0xFE4F) || (u >= 0xFF00 && u <= 0xFF60) ||
				(u >= 0xFFE0 && u <= 0xFFE6))
				w += 2;
			else
				w += 1;
		}
		return w;
	}

	// 把字符串填充到指定显示宽度 (rightAlign=true 右对齐, 否则左对齐)
	QString padTo(const QString &s, int width, bool rightAlign)
	{
		int w = displayWidth(s);
		if (w >= width)
			return s;
		const QString pad(width - w, QLatin1Char(' '));
		return rightAlign ? pad + s : s + pad;
	}

	// 生成自适应宽度的评测结果表格 (盒式边框, 等宽字体下对齐无撕裂)
	QString buildResultTable(const QVector<TestCaseResult> &results)
	{
		const int cols = 8;
		QStringList header;
		header << "组号"
			   << "输入文件"
			   << "答案文件"
			   << "CPU(ms)"
			   << "OJ(ms)"
			   << "墙钟(ms)"
			   << "内存(MB)"
			   << "结果";
		const bool rightAlign[cols] = {true, false, false, true, true, true, true, false};

		QVector<QStringList> grid;
		grid.append(header);
		for (const TestCaseResult &r : results)
		{
			QStringList row;
			row << QString::number(r.index) << r.inputFile << r.ansFile << QString::number(r.cpuTimeMs, 'f', 3) << QString::number(r.ojTimeMs, 'f', 3) << QString::number(r.wallTimeMs, 'f', 3)
				<< QString::number(r.peakMemBytes / (1024.0 * 1024.0), 'f', 2) << JudgeVerdict::toString(r.verdict);
			grid.append(row);
		}

		QVector<int> widths(cols, 2);
		for (int c = 0; c < cols; ++c)
		{
			int w = 2;
			for (const QStringList &row : grid)
				w = qMax(w, displayWidth(row[c]));
			widths[c] = w;
		}

		// 数据行: │ + 每格 [空格+内容(补宽W)+空格] + │ ; 净宽 = W+2
		const auto dataLine = [&](const QStringList &row)
		{
			QString line = "│";
			for (int c = 0; c < cols; ++c)
				line += " " + padTo(row[c], widths[c], rightAlign[c]) + " │";
			return line;
		};
		// 分隔线: 角/交叉字符 + 每格 (W+2) 个 ─ ; 与数据行总宽一致
		const auto borderLine = [&](const QString &l, const QString &x, const QString &r)
		{
			QString line = l;
			for (int c = 0; c < cols; ++c)
			{
				if (c > 0)
					line += x;
				line += QString(widths[c] + 2, QChar(0x2500));
			}
			return line + r;
		};

		QString out;
		out += borderLine("┌", "┬", "┐") + "\n";
		out += dataLine(grid[0]) + "\n";
		out += borderLine("├", "┼", "┤") + "\n";
		for (int i = 1; i < grid.size(); ++i)
			out += dataLine(grid[i]) + "\n";
		out += borderLine("└", "┴", "┘") + "\n";
		return out;
	}

} // anonymous namespace

// 评测工作目录: 与设置持久化同一"双思路", 优先当前目录 ./evaluator_work_XXXX, 不可写回退 AppData, 最后回退系统临时目录
static QString makeWorkDir()
{
	const QString suffix = QString::number(QDateTime::currentMSecsSinceEpoch() % 1000000000) + "_" + QString::number(QRandomGenerator::global()->bounded(1000000));
	{
		if (QCoreApplication::instance())
		{
			const QString local = QCoreApplication::applicationDirPath() + "/evaluator_work_" + suffix;
			if (QDir().mkpath(local))
			{
				QFile probe(local + "/.w");
				if (probe.open(QIODevice::WriteOnly))
				{
					probe.close();
					QFile::remove(local + "/.w");
					return local + "/";
				}
			}
		}
	}
	{
		const QString appData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/evaluator_work_" + suffix;
		if (QDir().mkpath(appData))
			return appData + "/";
	}
	const QString tmp = QDir::tempPath() + "/evaluator_fallback/";
	QDir().mkpath(tmp);
	return tmp;
}

EvaluatorCore::EvaluatorCore(const QString &exeDir) : m_exeDir(exeDir), m_testDir(makeWorkDir()), m_wrapperReady(false), m_wrapperCore(-2), m_wrapperCpuLimitMs(-1.0), m_wrapperWallLimitMs(-1.0)
{
}

void EvaluatorCore::setCompilerPath(const QString &path)
{
	m_compilerPath = path;
}

EvaluatorCore::~EvaluatorCore()
{
	QDir(m_testDir).removeRecursively();
}

QString EvaluatorCore::resolveCompiler()
{
	// 0) 用户通过 --gcc-path 显式指定的编译器路径 (最高优先)
	if (!m_compilerPath.isEmpty())
	{
		QString fullPath = m_compilerPath;
		// 如果传入的是目录而非完整 exe 路径，自动补全 g++.exe
		if (!fullPath.endsWith(".exe", Qt::CaseInsensitive))
		{
			if (!fullPath.endsWith('/') && !fullPath.endsWith('\\'))
				fullPath += '/';
			fullPath += "g++.exe";
		}
		if (QFileInfo::exists(fullPath))
			return fullPath;
	}
#ifdef Q_OS_WIN
	// 1) 便携: 与可执行文件同级的 toolchain/bin/g++.exe (README 约定, 次高优先)
	if (QCoreApplication::instance())
	{
		const QString bundled = QCoreApplication::applicationDirPath() + "/toolchain/bin/g++.exe";
		if (QFileInfo::exists(bundled))
			return bundled;
	}
	// 2) 用户环境里 Qt 自带的工具链候选
	for (const char *cand : COMPILER_CANDIDATES)
	{
		if (QFileInfo::exists(cand))
			return QString::fromLocal8Bit(cand);
	}
	// 3) PATH 中真实搜索 g++.exe → 返回绝对路径。
	//    不能只返回裸名 "g++": GUI 程序继承的是系统/用户注册的环境 PATH,
	//    终端会话里临时加的路径不会继承; 且裸名经 CreateProcess 搜索顺序解析,
	//    失败时无法确定具体用了哪个编译器。
	const QString fromPath = QStandardPaths::findExecutable("g++.exe");
	if (!fromPath.isEmpty())
		return fromPath;
#endif
	// 4) 最后手段: 裸名, 交由系统按 PATH 解析
	return QString("g++");
}

// ==================== 源码文件流改写 ====================
// aaa.cpp 内 freopen("source.in", ...) → freopen("aaa.in", ...)
//            freopen("source.out", ...) → freopen("aaa.out", ...)
void EvaluatorCore::rewriteSourceStreams(const QString &destCpp, const QString &baseName)
{
	QFile f(destCpp);
	if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
		return;
	QString text = QString::fromUtf8(f.readAll());
	f.close();

	const QString newIn = "\"" + baseName + ".in\"";
	const QString newOut = "\"" + baseName + ".out\"";
	bool changed = false;
	if (text.contains("\"source.in\""))
	{
		text.replace("\"source.in\"", newIn);
		changed = true;
	}
	if (text.contains("\"source.out\""))
	{
		text.replace("\"source.out\"", newOut);
		changed = true;
	}
	if (!changed)
		return;

	QFile w(destCpp);
	if (!w.open(QIODevice::WriteOnly | QIODevice::Text))
		return;
	w.write(text.toUtf8());
	w.close();
}

bool EvaluatorCore::compile(const QString &srcPath, const QString &flags, QString &output, const QString &outputBaseName)
{
	QFileInfo fi(srcPath);
	QString baseName = outputBaseName.isEmpty() ? fi.baseName() : outputBaseName;

	QString destCpp = m_testDir + baseName + ".cpp";

	if (QFileInfo(srcPath).canonicalFilePath() != QFileInfo(destCpp).canonicalFilePath())
	{
		QFile::remove(destCpp);
		QFile::copy(srcPath, destCpp);
	}

	// 把被评测程序内部的文件流名改为与文件名相同 (source.in/out → baseName.in/out)
	rewriteSourceStreams(destCpp, baseName);

	if (baseName == "source")
	{
		QString dir = fi.absolutePath();
		QString userBaseName = fi.baseName();
		QFile::copy(dir + "/" + userBaseName + ".in", m_testDir + "source.in");
		QFile::copy(dir + "/" + userBaseName + ".out", m_testDir + "source.ans");
	}

	QString destExe = m_testDir + baseName + ".exe";
	QStringList args;
	if (!flags.isEmpty())
	{
		args << flags.split(" ", Qt::SkipEmptyParts);
	}
	args << destCpp;
	args << "-o";
	args << destExe;

	QString compiler = resolveCompiler();
	output += "编译命令: " + compiler + " " + args.join(" ") + "\n";

	QProcess proc;
	proc.setWorkingDirectory(m_testDir);
	proc.start(compiler, args);
	if (!proc.waitForFinished(-1))
	{
		// 启动失败 (典型: 候选都不存在且 PATH 里也没有 g++) —— 必须显式报错, 不能当作编译成功
		output += QString("编译失败: 无法启动编译器 \"%1\" (%2)\n").arg(compiler, proc.errorString());
		output += "请将 g++ 加入系统 PATH, 或在程序同级放置 toolchain/bin/g++.exe\n";
		return false;
	}
	QString stdOut = proc.readAllStandardOutput();
	QString stdErr = proc.readAllStandardError();
	output += stdOut + stdErr;

	if (proc.exitStatus() == QProcess::CrashExit)
	{
		output += "编译失败: 编译器异常退出\n";
		return false;
	}
	return (proc.exitCode() == 0);
}
// ==================== wrapper 编译 (带缓存) ====================
bool EvaluatorCore::ensureWrapper(int core, double cpuLimitMs, double wallLimitMs, size_t memLimitBytes, const QString &exeName, QString &output)
{
	if (m_wrapperReady && m_wrapperCore == core && m_wrapperCpuLimitMs == cpuLimitMs && m_wrapperWallLimitMs == wallLimitMs && m_wrapperMemLimitBytes == memLimitBytes && m_wrapperExeName == exeName)
	{
		return true;
	}

	QString wrapperCode = QString(R"(
#include <windows.h>
#include <cstdio>
int main() {
int core = %1;
double cpuLimitMs = %2;
double wallLimitMs = %3;
unsigned long long memLimitBytes = %4;
char cmd[] = "%5";

STARTUPINFO si = { sizeof(si) };
PROCESS_INFORMATION pi = {};
HANDLE job = CreateJobObjectW(NULL, NULL);
JOBOBJECT_EXTENDED_LIMIT_INFORMATION jeli = {};
jeli.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;

// CPU 软限 -> 作业级用户态累计时间硬限 (JOB_OBJECT_LIMIT_JOB_TIME)
// 注意: PerJobUserTimeLimit 是"追加"语义, 系统会把已累计时间加到限制上
if (cpuLimitMs > 0.0) {
    jeli.BasicLimitInformation.LimitFlags |= JOB_OBJECT_LIMIT_JOB_TIME;
    jeli.BasicLimitInformation.PerJobUserTimeLimit.QuadPart = (long long)(cpuLimitMs * 10000.0);
}
// 内存硬杀线 (零开销, OS 级提交内存上限)
if (memLimitBytes > 0) {
    jeli.BasicLimitInformation.LimitFlags |= JOB_OBJECT_LIMIT_JOB_MEMORY;
    jeli.JobMemoryLimit = (SIZE_T)memLimitBytes;
}
BOOL setOk = FALSE;
if (job)
    setOk = SetInformationJobObject(job, JobObjectExtendedLimitInformation, &jeli, sizeof(jeli));

DWORD flags = CREATE_SUSPENDED;
if (!CreateProcess(NULL, cmd, NULL, NULL, FALSE, flags, NULL, NULL, &si, &pi)) {
    FILE* f = fopen("time_result.txt", "w");
    if (f) { fprintf(f, "0.000 0.000 0 3"); fclose(f); }
    if (job) CloseHandle(job);
    return 1;
}

BOOL asgOk = FALSE;
if (job) asgOk = AssignProcessToJobObject(job, pi.hProcess);
if (core >= 0) {
    SetThreadAffinityMask(pi.hThread, 1ULL << core);
}
ResumeThread(pi.hThread);
CloseHandle(pi.hThread);

// ---- 低开销轮询执行 ----
// TLE_CPU: 轮询 JOBOBJECT_BASIC_ACCOUNTING_INFORMATION.TotalUserTime, 超限即判定
// TLE_WALL: 轮询 GetTickCount 墙钟, 超限即判定
// 内存:   JOB_OBJECT_LIMIT_JOB_MEMORY 由 OS 限制提交内存 (无轮询)
// 两类超时均由 wrapper 主动 TerminateJobObject 终止作业
DWORD runStart = GetTickCount();
int verdict = 0;
double t = 0.0;
double wallMs = 0.0;

while (true) {
    DWORD waitResult = WaitForSingleObject(pi.hProcess, 0);
    if (waitResult == WAIT_OBJECT_0) {
        // 进程自然退出
        break;
    }

    // 墙钟检查 (轮询, 无阻塞等待)
    wallMs = (double)(DWORD)(GetTickCount() - runStart);
    if (wallLimitMs > 0.0 && wallMs >= wallLimitMs) {
        if (job) TerminateJobObject(job, 1);
        verdict = 2;  // TLE_WALL
        break;
    }

    // CPU 时间检查 (作业级用户态累计时间, 100ns 单位) —— 读取 Job Object 记账
    if (cpuLimitMs > 0.0 && job) {
        JOBOBJECT_BASIC_ACCOUNTING_INFORMATION bai = {};
        if (QueryInformationJobObject(job, JobObjectBasicAccountingInformation,
            &bai, sizeof(bai), NULL)) {
            ULARGE_INTEGER tr;
            tr.LowPart = bai.TotalUserTime.LowPart;
            tr.HighPart = bai.TotalUserTime.HighPart;
            t = tr.QuadPart / 10000.0;  // 100ns -> ms
            if (t >= cpuLimitMs) {
                if (job) TerminateJobObject(job, 1);
                verdict = 1;  // TLE_CPU
                break;
            }
        }
    }

    Sleep(25);  // 低开销轮询间隔
}

// 进程若仍在运行 (因超时被 TerminateJobObject), 等待其彻底退出
if (WaitForSingleObject(pi.hProcess, 5000) == WAIT_TIMEOUT) {
    WaitForSingleObject(pi.hProcess, INFINITE);   // 极端兜底
}

// 最终用户态时间: 优先读 Job Object 记账 (含所有子进程), 失败回退 GetProcessTimes
if (job) {
    JOBOBJECT_BASIC_ACCOUNTING_INFORMATION bai = {};
    if (QueryInformationJobObject(job, JobObjectBasicAccountingInformation,
        &bai, sizeof(bai), NULL)) {
        ULARGE_INTEGER tr;
        tr.LowPart = bai.TotalUserTime.LowPart;
        tr.HighPart = bai.TotalUserTime.HighPart;
        t = tr.QuadPart / 10000.0;
    }
}
if (t == 0.0) {
    FILETIME c, e, k, u;
    if (GetProcessTimes(pi.hProcess, &c, &e, &k, &u)) {
        ULARGE_INTEGER tr;
        tr.LowPart = u.dwLowDateTime;
        tr.HighPart = u.dwHighDateTime;
        t = tr.QuadPart / 10000.0;
    }
}

// TLE_CPU 优先: 用户态已超 CPU 软限即改判 TLE_CPU (即使墙钟先到)
if (cpuLimitMs > 0.0 && t >= cpuLimitMs && verdict != 1)
    verdict = 1;

CloseHandle(pi.hProcess);

unsigned long long m = 0;
if (job) {
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION jinfo = {};
    if (QueryInformationJobObject(job, JobObjectExtendedLimitInformation,
        &jinfo, sizeof(jinfo), NULL))
        m = (unsigned long long)jinfo.PeakJobMemoryUsed;
    CloseHandle(job);
}

FILE* f = fopen("time_result.txt", "w");
if (f) {
    fprintf(f, "%.3f %.3f %llu %d", t, wallMs, m, verdict);
    fclose(f);
}
return 0;
})")
							  .arg(core)
							  .arg(QString::number(cpuLimitMs, 'f', 3))
							  .arg(QString::number(wallLimitMs, 'f', 3))
							  .arg((qulonglong)memLimitBytes)
							  .arg(exeName);

	QFile wrapperFile(m_testDir + "wrapper.cpp");
	if (!wrapperFile.open(QIODevice::WriteOnly | QIODevice::Text))
	{
		output += "无法写入包装程序源文件\n";
		return false;
	}
	QTextStream out(&wrapperFile);
	out << wrapperCode;
	wrapperFile.close();

	QString compileOut;
	if (!compile(m_testDir + "wrapper.cpp", QStringLiteral("-static"), compileOut, "wrapper"))
	{
		output += "包装程序编译失败:\n" + compileOut;
		return false;
	}

	m_wrapperReady = true;
	m_wrapperCore = core;
	m_wrapperCpuLimitMs = cpuLimitMs;
	m_wrapperWallLimitMs = wallLimitMs;
	m_wrapperMemLimitBytes = memLimitBytes;
	m_wrapperExeName = exeName;
	return true;
}
// ==================== 批量评测 ====================
bool EvaluatorCore::batchEvaluate(const QString &baseDir, const QString &flags, int core, const JudgeLimits &limits,
								  const QVector<BatchEvalProblem> &problems, QVector<BatchContestantResult> &results,
								  QString &compileOut, bool calibrationNeeded, bool *conflictDetected,
								  ProgressCallback progressCallback)
{
	results.clear();
	compileOut.clear();
	if (conflictDetected)
		*conflictDetected = false;

	QDir base(baseDir);
	if (!base.exists())
	{
		compileOut = "错误: 主目录不存在。\n";
		return false;
	}
	// 只取直接子目录作为选手，按字母/数字顺序排序
	QStringList dirEntries = base.entryList(QStringList() << "*", QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
	std::sort(dirEntries.begin(), dirEntries.end());

	// 初始化每位选手的结果容器 (每个选手持有与题目列表同序的题目结果)
	QVector<BatchContestantResult> contestants;
	contestants.reserve(dirEntries.size());
	for (const QString &dirName : dirEntries)
	{
		if (dirName.compare("test", Qt::CaseInsensitive) == 0)
			continue; // 共享测试样例目录, 不作为选手
		BatchContestantResult cr;
		cr.dirPath = baseDir + "/" + dirName;
		cr.name = dirName;
		cr.found = QFileInfo(cr.dirPath).isDir();
		cr.problems.resize(problems.size());
		for (int i = 0; i < problems.size(); ++i)
			cr.problems[i].problemName = problems[i].name;
		contestants.append(cr);
	}

	compileOut += QString("批量评测开始，选手数: %1，题目数: %2\n\n").arg(contestants.size()).arg(problems.size());

	// 本地时限换算
	double speedFactor = myd::OJTimer::getInstance().getSpeedFactor();
	if (speedFactor <= 0.0)
		speedFactor = 1.0;
	const double localCpuLimitMs = (limits.ojLimitMs <= 0.0) ? 0.0 : (limits.ojLimitMs / speedFactor);
	const double wallLimitMs = (localCpuLimitMs <= 0.0) ? 0.0 : (localCpuLimitMs * (limits.tleHardScale > 0.0 ? limits.tleHardScale : 1.0));
	const size_t memHardBytes = (limits.memLimitMB > 0) ? (size_t)((double)limits.memLimitMB * 1024.0 * 1024.0 * (limits.memHardScale > 0.0 ? limits.memHardScale : 1.0)) : 0;

	// 按题目顺序依次评测, 每完成一题校准一次
	for (int pi = 0; pi < problems.size(); ++pi)
	{
		const BatchEvalProblem &prob = problems[pi];
		compileOut += QString("\n---------- 题目 [%1] ----------\n").arg(prob.name);

		// wrapper 对该题目只需编译一次 (同一 limits)
		bool wrapperTried = false;
		bool wrapperOk = false;

		for (int ci = 0; ci < contestants.size(); ++ci)
		{
			BatchContestantResult &cr = contestants[ci];
			BatchProblemResult &pr = cr.problems[pi];
			if (!cr.found)
				continue;

			const QString srcPath = cr.dirPath + "/" + prob.name + ".cpp";
			if (!QFileInfo::exists(srcPath))
			{
				pr.srcFound = false;
				pr.verdict = JudgeVerdict::OK;
				compileOut += QString("  %1: 未找到源文件\n").arg(cr.name);
				continue;
			}

			// 编译该选手该题
			QString singleCompileOut;
			if (!compile(srcPath, flags, singleCompileOut, prob.name))
			{
				pr.srcFound = true;
				pr.verdict = JudgeVerdict::CE;
				compileOut += QString("  %1: CE\n").arg(cr.name);
				continue;
			}

			// 准备测试样例: 统一从主目录下 test/ 读取
			// 命名规范 <题目名>-N.in / <题目名>_N.in, 配对同名 .out
			QStringList testIns, testOuts;
			auto gatherSamples = [&](const QString &testDir)
			{
				QDir td(testDir);
				if (!td.exists())
					return;
				const QStringList pats = {prob.name + "-*.in", prob.name + "_*.in"};
				QStringList inFiles = td.entryList(pats, QDir::Files | QDir::NoDotAndDotDot, QDir::Name);
				// 按编号 N 自然序排序 (避免 prob-10 排在 prob-2 前)
				auto numOf = [](const QString &fileName)
				{
					const QString stem = QFileInfo(fileName).completeBaseName();
					int pos = -1;
					for (int i = stem.size() - 1; i >= 0; --i)
					{
						if (stem[i].isDigit())
							continue;
						pos = i;
						break;
					}
					return stem.mid(pos + 1).toInt();
				};
				std::sort(inFiles.begin(), inFiles.end(), [&](const QString &a, const QString &b) { return numOf(a) < numOf(b); });
				for (const QString &c : inFiles)
				{
					testIns << td.absoluteFilePath(c);
					const QString outCand = QFileInfo(c).completeBaseName() + ".out";
					testOuts << (QFileInfo::exists(td.absoluteFilePath(outCand)) ? td.absoluteFilePath(outCand) : QString());
				}
			};
			gatherSamples(baseDir + "/test");
			if (testIns.isEmpty())
			{
				pr.verdict = JudgeVerdict::OK;
				compileOut += QString("  %1: 无测试数据\n").arg(cr.name);
				continue;
			}
			// 解析各测试点文件名中的 *N / @N 元数据
			QVector<StemMeta> caseMeta;
			caseMeta.reserve(testIns.size());
			for (int ti = 0; ti < testIns.size(); ++ti)
				caseMeta.append(parseStemMeta(QFileInfo(testIns[ti]).completeBaseName()));
			// 检查倍率与权重互斥冲突
			for (int ti = 0; ti < (int)caseMeta.size(); ++ti)
			{
				if (caseMeta[ti].hasConflict)
				{
					if (conflictDetected)
						*conflictDetected = true;
					compileOut += QString("错误: 测试点文件 '%1' 同时包含倍率(*)和权重(@), 两者不可共存\n")
										  .arg(QFileInfo(testIns[ti]).fileName());
					return false;
				}
			}

			if (!wrapperTried)
			{
				wrapperTried = true;
				QString wrapperOut;
				wrapperOk = ensureWrapper(core, localCpuLimitMs, wallLimitMs, memHardBytes, prob.name + ".exe", wrapperOut);
			}
			if (!wrapperOk)
			{
				pr.verdict = JudgeVerdict::RUN_ERR;
				compileOut += QString("  %1: wrapper 编译失败\n").arg(cr.name);
				continue;
			}

			// 逐组评测
			for (int ti = 0; ti < testIns.size(); ++ti)
			{
				TestCaseResult r;
				r.index = ti + 1;
				r.inputFile = QFileInfo(testIns[ti]).fileName();
				r.ansFile = testOuts[ti].isEmpty() ? QStringLiteral("(缺)") : QFileInfo(testOuts[ti]).fileName();
				r.multiplier = caseMeta[ti].multiplier;
				r.weight = caseMeta[ti].weight;

				// 放置本组输入/答案到工作目录
				QFile::remove(m_testDir + prob.name + ".in");
				QFile::remove(m_testDir + prob.name + ".out");
				QFile::remove(m_testDir + prob.name + ".ans");
				QFile::copy(testIns[ti], m_testDir + prob.name + ".in");
				if (!testOuts[ti].isEmpty())
					QFile::copy(testOuts[ti], m_testDir + prob.name + ".ans");

				QString runOut;
				int v = JudgeVerdict::RUN_ERR;
				bool ok = runPrepared(prob.name, limits.memLimitMB, r.cpuTimeMs, r.wallTimeMs, r.peakMemBytes, runOut, v);
				r.ojTimeMs = myd::OJTimer::getInstance().toOJTime(r.cpuTimeMs);

				if (!ok)
				{
					r.verdict = JudgeVerdict::RUN_ERR;
				}
				else if (v == JudgeVerdict::OK)
				{
					QFile outF(m_testDir + prob.name + ".out");
					QFile ansF(m_testDir + prob.name + ".ans");
					QString outText, ansText;
					if (!outF.exists())
					{
						r.verdict = JudgeVerdict::WA;
					}
					else if (testOuts[ti].isEmpty() || !ansF.exists())
					{
						r.verdict = JudgeVerdict::WA;
					}
					else if (outF.open(QIODevice::ReadOnly | QIODevice::Text) && ansF.open(QIODevice::ReadOnly | QIODevice::Text))
					{
						QTextStream os(&outF);
						QTextStream as(&ansF);
						outText = os.readAll().trimmed();
						ansText = as.readAll().trimmed();
						r.verdict = (outText == ansText) ? JudgeVerdict::AC : JudgeVerdict::WA;
					}
					else
					{
						r.verdict = JudgeVerdict::WA;
					}
					r.actualOutput = outText;
					r.expectedOutput = ansText;
				}
				else
				{
					r.verdict = v;
				}
				pr.cases.append(r);
			}

			// 统计该题得分与总体判定
			int firstNonAc = JudgeVerdict::OK;
			for (const TestCaseResult &r : pr.cases)
			{
				if (r.verdict == JudgeVerdict::AC)
					pr.acCount++;
				else if (firstNonAc == JudgeVerdict::OK)
					firstNonAc = r.verdict;
			}
			pr.totalCount = pr.cases.size();
			pr.verdict = (pr.acCount == pr.totalCount && pr.totalCount > 0) ? JudgeVerdict::AC : firstNonAc;
			computeProblemScore(pr);
			if (pr.scoreError)
				compileOut += QString("  %1: %2  [测试点编制错误]\n").arg(cr.name, JudgeVerdict::toString(pr.verdict));
			else
				compileOut += QString("  %1: %2  得分 %3\n").arg(cr.name, JudgeVerdict::toString(pr.verdict)).arg(pr.score);
		}
		results = contestants;

		// 每完成一道题目后自动校准
		if (calibrationNeeded)
		{
			(void)myd::OJTimer::getInstance().doCalibrate(core, 3.0);
			compileOut += QString("  [校准完成]\n");
		}

		// 进度回调: 统计已完成测试点并通知主线程
		{
			int done = 0;
			for (const auto &cr : contestants)
				for (const auto &pr : cr.problems)
					done += (int)pr.cases.size();
			if (progressCallback)
				progressCallback(pi + 1, problems.size(), done);
		}
	}
	results = contestants;
	compileOut += "\n==================== 批量评测结束 ====================\n";
	return true;
}
// ==================== 运行 <exeBase>.exe 并测量 ====================
bool EvaluatorCore::runPrepared(const QString &exeBase, size_t memSoftMB, double &cpuTimeMs, double &wallTimeMs, size_t &peakMem, QString &output, int &verdict)
{
	verdict = JudgeVerdict::RUN_ERR;
	wallTimeMs = 0.0;

	QProcess proc;
	proc.setWorkingDirectory(m_testDir);
	proc.setStandardOutputFile(QProcess::nullDevice());
	proc.setStandardErrorFile(QProcess::nullDevice());
	proc.start(m_testDir + "wrapper.exe");

	// 【核心调试】捕获底层运行失败的原因
	if (!proc.waitForFinished(-1))
	{
		QString errorInfo = QString("QProcess::ProcessError: %1\n详细错误描述: %2").arg(proc.error()).arg(proc.errorString());
		QString stderrMsg = QString::fromLocal8Bit(proc.readAllStandardError());

		output += "运行评测进程失败 (子进程启动失败或中断).\n";
		output += "系统报告: " + errorInfo + "\n";
		if (!stderrMsg.isEmpty())
		{
			output += "程序底层报错信息 (stderr):\n" + stderrMsg + "\n";
		}
		return false;
	}

	if (proc.exitCode() != 0)
	{
		output += "评测子进程 (wrapper.exe) 异常退出, 退出码: " + QString::number(proc.exitCode()) + "\n";
		QString stderrMsg = QString::fromLocal8Bit(proc.readAllStandardError());
		if (!stderrMsg.isEmpty())
		{
			output += "程序报错信息 (stderr):\n" + stderrMsg + "\n";
		}
		return false;
	}

	QFile resultFile(m_testDir + "time_result.txt");
	if (!resultFile.open(QIODevice::ReadOnly | QIODevice::Text))
	{
		output += "错误: 找不到 time_result.txt, 评测可能因为路径或环境中断.\n";
		QString stderrMsg = QString::fromLocal8Bit(proc.readAllStandardError());
		if (!stderrMsg.isEmpty())
		{
			output += "程序底层输出:\n" + stderrMsg + "\n";
		}
		return false;
	}
	QTextStream in(&resultFile);
	double t = 0;
	double wall = 0;
	unsigned long long m = 0;
	int v = 0;
	in >> t >> wall >> m >> v;
	cpuTimeMs = t;
	wallTimeMs = wall;
	peakMem = (size_t)m;
	verdict = (v >= JudgeVerdict::OK && v <= JudgeVerdict::RUN_ERR) ? v : JudgeVerdict::RUN_ERR;
	resultFile.close();

	// 内存限制 (测量口径): 峰值专用内存超过限制即 MLE
	const size_t memLimitBytes = (memSoftMB > 0) ? (size_t)memSoftMB * 1024ull * 1024ull : 0;
	if (memLimitBytes > 0 && peakMem > memLimitBytes && verdict == JudgeVerdict::OK)
		verdict = JudgeVerdict::MLE;

	if (verdict == JudgeVerdict::TLE_CPU)
		output += "时间超限 (TLE-CPU)\n";
	else if (verdict == JudgeVerdict::TLE_WALL)
		output += "时间超限 (TLE-WALL)\n";
	else if (verdict == JudgeVerdict::MLE)
		output += "内存超限 (MLE)\n";
	else if (verdict == JudgeVerdict::RUN_ERR)
		output += "运行错误 (RE)\n";

	return true;
}
// ==================== 旧单样例接口 (保持兼容, 供 selftest 使用) ====================
bool EvaluatorCore::run(int core, const JudgeLimits &limits, double &cpuTimeMs, double &wallTimeMs, size_t &peakMem, QString &output, int &verdict)
{
	verdict = JudgeVerdict::RUN_ERR;
	wallTimeMs = 0.0;

	// OJ 时限 → 本地 CPU 限额: 快机(因子>1)本地限额小, 慢机限额大
	double speedFactor = 1.0;
	{
		const myd::OJTimer &tj = myd::OJTimer::getInstance();
		double f = tj.getSpeedFactor();
		if (f > 0.0)
			speedFactor = f;
	}
	const double localCpuLimitMs = (limits.ojLimitMs <= 0.0) ? 0.0 : (limits.ojLimitMs / speedFactor);
	const double wallLimitMs = (localCpuLimitMs <= 0.0) ? 0.0 : (localCpuLimitMs * (limits.tleHardScale > 0.0 ? limits.tleHardScale : 1.0));
	const size_t memHardBytes = (limits.memLimitMB > 0) ? (size_t)((double)limits.memLimitMB * 1024.0 * 1024.0 * (limits.memHardScale > 0.0 ? limits.memHardScale : 1.0)) : 0;

	if (!ensureWrapper(core, localCpuLimitMs, wallLimitMs, memHardBytes, QStringLiteral("source.exe"), output))
		return false;

	if (!runPrepared(QStringLiteral("source"), limits.memLimitMB, cpuTimeMs, wallTimeMs, peakMem, output, verdict))
		return false;

	QFile outFile(m_testDir + "source.out");
	QFile ansFile(m_testDir + "source.ans");
	if (!outFile.exists())
	{
		output += "警告: 程序未生成输出文件\n";
		return true;
	}
	if (!ansFile.exists())
	{
		output += "警告: 缺少标准答案文件\n";
		return true;
	}
	if (outFile.open(QIODevice::ReadOnly | QIODevice::Text) && ansFile.open(QIODevice::ReadOnly | QIODevice::Text))
	{
		QTextStream outStream(&outFile);
		QTextStream ansStream(&ansFile);
		QString outText = outStream.readAll().trimmed();
		QString ansText = ansStream.readAll().trimmed();
		if (outText == ansText)
			output += "答案正确 (AC)\n";
		else
			output += "答案错误 (WA)\n";
	}

	return true;
}
// ==================== 多组探测 ====================
// 探测 <base>-N.in / <base>_N.in 与 <base>-N.out / <base>_N.out, N=1..100
int EvaluatorCore::findTestGroups(const QString &srcPath, QStringList &inputFiles, QStringList &ansFiles) const
{
	inputFiles.clear();
	ansFiles.clear();

	QFileInfo fi(srcPath);
	const QString base = fi.baseName();
	const QString dir = fi.absolutePath();

	for (int i = 1; i <= 100; ++i)
	{
		const QString num = QString::number(i);
		QString inPath;
		// 输入: aaa-i.in 或 aaa_i.in
		{
			const QString cand1 = dir + "/" + base + "-" + num + ".in";
			const QString cand2 = dir + "/" + base + "_" + num + ".in";
			if (QFileInfo::exists(cand1))
				inPath = cand1;
			else if (QFileInfo::exists(cand2))
				inPath = cand2;
		}
		if (inPath.isEmpty())
			continue; // 该组无输入, 跳过 (允许编号不连续)

		QString ansPath;
		{
			const QString cand1 = dir + "/" + base + "-" + num + ".out";
			const QString cand2 = dir + "/" + base + "_" + num + ".out";
			if (QFileInfo::exists(cand1))
				ansPath = cand1;
			else if (QFileInfo::exists(cand2))
				ansPath = cand2;
		}

		inputFiles << inPath;
		ansFiles << ansPath; // 可能为空
	}
	return inputFiles.size();
}
// ==================== 多组完整评测 ====================
bool EvaluatorCore::evaluateGroups(const QString &srcPath, const QString &flags, int core, const JudgeLimits &limits, QString &compileOut, QString &tableText, QVector<TestCaseResult> &results)
{
	results.clear();
	compileOut.clear();
	tableText.clear();

	QFileInfo fi(srcPath);
	const QString base = fi.baseName();

	// 1. 编译 (内部把 source.in/out 改写为 base.in/out)
	if (!compile(srcPath, flags, compileOut, base))
	{
		tableText = "编译错误 (CE)\n";
		return false;
	}
	compileOut += "编译成功\n";

	// 2. 探测测试组
	QStringList ins, ans;
	int n = findTestGroups(srcPath, ins, ans);
	if (n == 0)
	{
		// 兼容未编号的单样例: 目录下 aaa.in / aaa.out 视为 1 组
		QString singleIn = fi.absolutePath() + "/" + base + ".in";
		QString singleAns = fi.absolutePath() + "/" + base + ".out";
		if (QFileInfo::exists(singleIn) && QFileInfo::exists(singleAns))
		{
			ins << singleIn;
			ans << singleAns;
			n = 1;
		}
		else
		{
			tableText += "未找到任何测试数据组。\n";
			tableText += "请将与源文件同名的数据按 aaa-N.in / aaa-N.out (或 aaa_N.in / aaa_N.out) 命名,\n";
			tableText += "放在源文件同目录下 (N=1..100, 最多 100 组)。\n";
			tableText += "综合评价: 未评测 (无测试数据)\n";
			return true;
		}
	}

	// 3. 本地时限换算 + wrapper 编译一次
	double speedFactor = 1.0;
	{
		const myd::OJTimer &tj = myd::OJTimer::getInstance();
		double f = tj.getSpeedFactor();
		if (f > 0.0)
			speedFactor = f;
	}
	const double localCpuLimitMs = (limits.ojLimitMs <= 0.0) ? 0.0 : (limits.ojLimitMs / speedFactor);
	const double wallLimitMs = (localCpuLimitMs <= 0.0) ? 0.0 : (localCpuLimitMs * (limits.tleHardScale > 0.0 ? limits.tleHardScale : 1.0));
	const size_t memHardBytes = (limits.memLimitMB > 0) ? (size_t)((double)limits.memLimitMB * 1024.0 * 1024.0 * (limits.memHardScale > 0.0 ? limits.memHardScale : 1.0)) : 0;

	QString wrapperOut;
	if (!ensureWrapper(core, localCpuLimitMs, wallLimitMs, memHardBytes, base + ".exe", wrapperOut))
	{
		compileOut += wrapperOut;
		tableText = "包装程序编译失败, 无法评测\n";
		return false;
	}

	// 4. 逐组评测
	int ac = 0, wa = 0, tle = 0, mle = 0, re = 0, noans = 0;
	for (int i = 0; i < n; ++i)
	{
		TestCaseResult r;
		r.index = i + 1;
		r.inputFile = QFileInfo(ins[i]).fileName();
		r.ansFile = ans[i].isEmpty() ? QString("(缺)") : QFileInfo(ans[i]).fileName();

		// 放置本组输入/答案: aaa-N.in → aaa.in, aaa-N.out → aaa.ans
		QFile::remove(m_testDir + base + ".in");
		QFile::remove(m_testDir + base + ".out");
		QFile::remove(m_testDir + base + ".ans");
		QFile::copy(ins[i], m_testDir + base + ".in");
		if (!ans[i].isEmpty())
			QFile::copy(ans[i], m_testDir + base + ".ans");

		// 运行被评测程序 (读 aaa.in, 写 aaa.out)
		QString runOut;
		int v = JudgeVerdict::RUN_ERR;
		bool ok = runPrepared(base, limits.memLimitMB, r.cpuTimeMs, r.wallTimeMs, r.peakMemBytes, runOut, v);

		r.ojTimeMs = myd::OJTimer::getInstance().toOJTime(r.cpuTimeMs);

		if (!ok)
		{
			r.verdict = JudgeVerdict::RUN_ERR;
		}
		else if (v == JudgeVerdict::OK)
		{
			// 答案比对 (同时采集正解/实际输出, 供 GUI 评测详情差异比较)
			QFile outF(m_testDir + base + ".out");
			QFile ansF(m_testDir + base + ".ans");
			QString outText, ansText;
			if (!outF.exists())
			{
				r.verdict = JudgeVerdict::WA; // 无输出
			}
			else if (ans[i].isEmpty() || !ansF.exists())
			{
				r.verdict = JudgeVerdict::WA; // 缺答案
				noans++;
			}
			else if (outF.open(QIODevice::ReadOnly | QIODevice::Text) && ansF.open(QIODevice::ReadOnly | QIODevice::Text))
			{
				QTextStream os(&outF);
				QTextStream as(&ansF);
				outText = os.readAll().trimmed();
				ansText = as.readAll().trimmed();
				r.verdict = (outText == ansText) ? JudgeVerdict::AC : JudgeVerdict::WA;
			}
			else
			{
				r.verdict = JudgeVerdict::WA;
			}
			r.actualOutput = outText;
			r.expectedOutput = ansText;
		}
		else
		{
			r.verdict = v; // TLE_CPU / TLE_WALL / MLE / RUN_ERR
		}

		switch (r.verdict)
		{
			case JudgeVerdict::AC:
				ac++;
				break;
			case JudgeVerdict::WA:
				wa++;
				break;
			case JudgeVerdict::TLE_CPU:
			case JudgeVerdict::TLE_WALL:
				tle++;
				break;
			case JudgeVerdict::MLE:
				mle++;
				break;
			case JudgeVerdict::RUN_ERR:
				re++;
				break;
			default:
				break;
		}

		// 非 AC 时附带本组运行诊断 (时间/内存超限等)
		if (r.verdict != JudgeVerdict::AC && !runOut.trimmed().isEmpty())
			tableText += QString("  测试点 %1: %2").arg(r.index).arg(runOut.trimmed()) + "\n";

		results.append(r);
	}

	// 5. 表格输出 (自适应列宽)
	tableText += "========== 评测结果 ==========\n";
	tableText += QString("共 %1 组测试数据\n").arg(n);
	tableText += buildResultTable(results);
	// 6. 汇总 + 综合评价
	double totalCpu = 0.0, totalOj = 0.0;
	for (const TestCaseResult &r : results)
	{
		totalCpu += r.cpuTimeMs;
		totalOj += r.ojTimeMs;
	}
	tableText += QString("AC:%1  WA:%2  TLE:%3  MLE:%4  RE:%5  缺答案:%6\n").arg(ac).arg(wa).arg(tle).arg(mle).arg(re).arg(noans);
	tableText += QString("总 CPU:%1 ms    总 OJ 预估:%2 ms\n").arg(totalCpu, 0, 'f', 1).arg(totalOj, 0, 'f', 1);
	tableText += QString("通过率: %1/%2 = %3%\n").arg(ac).arg(n).arg(n > 0 ? (double)ac / n * 100.0 : 0.0, 0, 'f', 1);

	if (ac == n)
	{
		tableText += "综合评价: 全部通过 (AC)\n";
	}
	else
	{
		QStringList reasons;
		if (wa > 0)
			reasons << QString("答案错误(WA)%1组").arg(wa);
		if (tle > 0)
			reasons << QString("时间超限(TLE)%1组").arg(tle);
		if (noans > 0)
			reasons << QString("缺答案%1组").arg(noans);
		if (mle > 0)
			reasons << QString("内存超限(MLE)%1组").arg(mle);
		if (re > 0)
			reasons << QString("运行错误(RE)%1组").arg(re);
		tableText += QString("综合评价: 部分通过 (AC %1/%2) — %3\n").arg(ac).arg(n).arg(reasons.isEmpty() ? QString("未通过") : reasons.join(", "));
	}

	return true;
}
