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
#include "paths.hpp"
#include "record.hpp"
#include <QRegularExpression>


namespace JudgeVerdict
{
	QString toString(int verdict)
	{
		switch (verdict)
		{
			case JudgeVerdict::AC: return "AC";
		case JudgeVerdict::WA: return "WA";
		case JudgeVerdict::TLE_CPU: return "TLE-CPU";
		case JudgeVerdict::TLE_WALL: return "TLE-WALL";
		case JudgeVerdict::MLE: return "MLE";
		case JudgeVerdict::RUN_ERR: return "RE";
		case JudgeVerdict::CE: return "CE";
		case JudgeVerdict::PE: return "PE";
		case JudgeVerdict::SKIP: return "SKIP";
		case JudgeVerdict::ABORTED: return "中止";
		case JudgeVerdict::OK:
		default: return "OK";
		}
	}
}

namespace {
struct StemMeta { int multiplier = 1; int weight = 0; bool hasConflict = false; };

StemMeta parseStemMeta(const QString &stem)
{
	StemMeta m; int n = stem.size(); bool hasStar = false, hasAt = false;
	for (int i = n - 1; i >= 0; --i) {
		if (stem[i] == '*') {
			hasStar = true; QString numStr;
			for (int j = i + 1; j < n && stem[j].isDigit(); ++j) numStr += stem[j];
			if (!numStr.isEmpty() && numStr.toInt() > 0) m.multiplier = numStr.toInt();
		} else if (stem[i] == '@') {
			hasAt = true; QString numStr;
			for (int j = i + 1; j < n && stem[j].isDigit(); ++j) numStr += stem[j];
			if (!numStr.isEmpty() && numStr.toInt() > 0) m.weight = numStr.toInt();
		} else if (!stem[i].isDigit() && !stem[i].isLetter() && stem[i] != '-' && stem[i] != '_' && stem[i] != '.') break;
	}
	m.hasConflict = hasStar && hasAt; return m;
}

// 测试点自然序索引: 取最后一个 -/_ 之后的数字段 (忽略尾部 *N/@N 分值标记),
// 无数字段返回 -1。保证 1, 2, ..., 100 的顺序 (字典序下 10 会排在 2 前)
static long long naturalIndex(const QString &baseName)
{
	int sep = -1;
	for (int i = baseName.size() - 1; i >= 0; --i)
	{
		if (baseName[i] == QLatin1Char('-') || baseName[i] == QLatin1Char('_'))
		{
			sep = i;
			break;
		}
	}
	QString rest = (sep >= 0) ? baseName.mid(sep + 1) : baseName;
	// 去掉尾部 *N / @N 分值标记 (它们不是测试点编号的一部分)
	int end = rest.size();
	for (int i = rest.size() - 1; i >= 0; --i)
	{
		const QChar ch = rest[i];
		if (ch.isDigit())
			continue;
		if (ch == QLatin1Char('*') || ch == QLatin1Char('@'))
			end = i;
		break;
	}
	rest = rest.left(end);
	if (rest.isEmpty() || !rest.at(0).isDigit())
		return -1;
	return rest.toLongLong();
}

void computeProblemScore(BatchProblemResult &pr)
{
	if (pr.cases.isEmpty()) { pr.totalWeightedScore = 0; pr.rawScoreSum = 0; pr.score = 0; pr.scoreError = false; pr.evenScore = true; return; }
	int totalWeighted = 0; int rawSum = 0;
	bool hasExplicit = false;
	for (const TestCaseResult &r : pr.cases) {
		int w = r.weight > 0 ? r.weight : r.multiplier;
		totalWeighted += w; if (r.verdict == JudgeVerdict::AC) rawSum += w;
		if (r.weight > 0 || r.multiplier > 1) hasExplicit = true;
	}
	pr.totalWeightedScore = totalWeighted; pr.rawScoreSum = rawSum;
	if (!hasExplicit) {
		// 均分口径: 无显式 *倍率(>1)/@权重(>0) → 每测试点 = 100/测试点数, 题级 = 过点数 × (100/总点数)
		int ac = 0; for (const TestCaseResult &r : pr.cases) if (r.verdict == JudgeVerdict::AC) ac++;
		pr.evenScore = true; pr.scoreError = false;
		pr.score = qRound((double)ac * 100.0 / (double)pr.cases.size());
	} else {
		// 加权口径: 用例名显式规定得分
		pr.evenScore = false;
		if (totalWeighted > 100 || totalWeighted == 0) { pr.scoreError = true; pr.score = 0; }
		else { pr.scoreError = false; pr.score = qRound((double)rawSum * 100.0 / (double)totalWeighted); }
	}
}
} // namespace

static QString makeWorkDir()
{
	const QString suffix = QString::number(QDateTime::currentMSecsSinceEpoch() % 1000000000) + "_" + QString::number(QRandomGenerator::global()->bounded(1000000));
	// 优先可写目录: MSIX 容器内应用目录只读, 工作目录改放 %LOCALAPPDATA%\<appId>\
	// (myd::writableDataRoot() 仅在检测到 MSIX 容器时返回非空, 否则空串)
	const QString dataRoot = myd::writableDataRoot();
	if (!dataRoot.isEmpty()) {
		const QString local = dataRoot + "kjudger_work_" + suffix;
		if (QDir().mkpath(local)) {
			QFile probe(local + "/.w");
			if (probe.open(QIODevice::WriteOnly)) {
				probe.close();
				QFile::remove(local + "/.w");
				return local + "/";
			}
		}
	}
	if (QCoreApplication::instance()) {
		const QString local = QCoreApplication::applicationDirPath() + "/kjudger_work_" + suffix;
		if (QDir().mkpath(local)) {
			QFile probe(local + "/.w");
			if (probe.open(QIODevice::WriteOnly)) {
				probe.close();
				QFile::remove(local + "/.w");
				return local + "/";
			}
		}
	}
	{
		const QString appData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/kjudger_work_" + suffix;
		if (QDir().mkpath(appData)) return appData + "/";
	}
	const QString tmp = QDir::tempPath() + "/kjudger_fallback/"; QDir().mkpath(tmp); return tmp;
}

EvaluatorCore::EvaluatorCore(const QString &exeDir, QObject *parent) : QObject(parent), m_exeDir(exeDir), m_testDir(makeWorkDir()), m_wrapperReady(false), m_wrapperCore(-2), m_wrapperCpuLimitMs(-1.0), m_wrapperWallLimitMs(-1.0) {}
void EvaluatorCore::setCompilerPath(const QString &path) { m_compilerPath = path; }
EvaluatorCore::~EvaluatorCore() { QDir(m_testDir).removeRecursively(); }

QString EvaluatorCore::resolveCompiler()
{
	if (!m_compilerPath.isEmpty()) {
		QString fullPath = m_compilerPath;
		if (!fullPath.endsWith(".exe", Qt::CaseInsensitive)) {
			if (!fullPath.endsWith('/') && !fullPath.endsWith('\\')) fullPath += '/';
			fullPath += "g++.exe";
		}
		if (QFileInfo::exists(fullPath)) return fullPath;
	}
#ifdef Q_OS_WIN
	const QString fromPath = QStandardPaths::findExecutable("g++.exe"); if (!fromPath.isEmpty()) return fromPath;
#endif
	// 找不到时返回空串 (不崩溃): 调用方 compile() 处报 "未找到 g++, 请在设置中指定路径"
	return QString();
}

void EvaluatorCore::rewriteSourceStreams(const QString &destCpp, const QString &baseName)
{
	QFile f(destCpp); if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return;
	QString text = QString::fromUtf8(f.readAll()); f.close();
	const QString newIn = "\"" + baseName + ".in\""; const QString newOut = "\"" + baseName + ".out\"";
	bool changed = false;
	if (text.contains("\"source.in\"")) { text.replace("\"source.in\"", newIn); changed = true; }
	if (text.contains("\"source.out\"")) { text.replace("\"source.out\"", newOut); changed = true; }
	if (!changed) return;
	QFile w(destCpp); if (!w.open(QIODevice::WriteOnly | QIODevice::Text)) return; w.write(text.toUtf8()); w.close();
}

bool EvaluatorCore::compile(const QString &srcPath, const QString &flags, QString &output, const QString &outputBaseName)
{
	QFileInfo fi(srcPath); QString baseName = outputBaseName.isEmpty() ? fi.baseName() : outputBaseName; QString destCpp = m_testDir + baseName + ".cpp";
	if (QFileInfo(srcPath).canonicalFilePath() != QFileInfo(destCpp).canonicalFilePath()) { QFile::remove(destCpp); QFile::copy(srcPath, destCpp); }
	rewriteSourceStreams(destCpp, baseName);
	if (baseName == "source") {
		QString dir = fi.absolutePath(); QString userBaseName = fi.baseName();
		QFile::copy(dir + "/" + userBaseName + ".in", m_testDir + "source.in"); QFile::copy(dir + "/" + userBaseName + ".out", m_testDir + "source.ans");
	}
	QString destExe = m_testDir + baseName + ".exe"; QStringList args;
	if (!flags.isEmpty()) args << flags.split(" ", Qt::SkipEmptyParts);
	args << destCpp << "-o" << destExe;
	QString compiler = resolveCompiler(); output += "编译命令: " + compiler + " " + args.join(" ") + "\n";
	if (compiler.isEmpty()) { output += "未找到 g++, 请在设置中指定路径\n"; return false; }
	QProcess proc; proc.setWorkingDirectory(m_testDir); QProcessEnvironment penv = QProcessEnvironment::systemEnvironment(); penv.insert("TMP", m_testDir); penv.insert("TEMP", m_testDir); penv.insert("TMPDIR", m_testDir); proc.setProcessEnvironment(penv); proc.start(compiler, args);
	if (!proc.waitForFinished(-1)) { output += QString("编译失败: 无法启动编译器 \"%1\" (%2)\n").arg(compiler, proc.errorString()); return false; }
	output += proc.readAllStandardOutput() + proc.readAllStandardError();
	if (proc.exitStatus() == QProcess::CrashExit) { output += "编译失败: 编译器异常退出\n"; return false; }
	return (proc.exitCode() == 0);
}

#ifdef Q_OS_WIN
// 在主进程内试探 Job Object 是否可用: 容器策略 (如 MSIX 未放行 runFullTrust) 下
// CreateJobObjectW / SetInformationJobObject 会失败 → 置 m_jobSupported=false (降级: TLE-WALL 保留,
// TLE-CPU/MLE 峰值由 GetProcessMemoryInfo 近似). 本地非打包恒 true。
bool EvaluatorCore::probeJobSupport()
{
	HANDLE job = CreateJobObjectW(nullptr, nullptr);
	if (!job) { m_jobSupported = false; return false; }
	JOBOBJECT_EXTENDED_LIMIT_INFORMATION jeli = {};
	jeli.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
	BOOL ok = SetInformationJobObject(job, JobObjectExtendedLimitInformation, &jeli, sizeof(jeli));
	CloseHandle(job);
	m_jobSupported = (ok != FALSE);
	return m_jobSupported;
}
#else
bool EvaluatorCore::probeJobSupport() { m_jobSupported = true; return true; }
#endif

bool EvaluatorCore::ensureWrapper(int core, double cpuLimitMs, double wallLimitMs, size_t memLimitBytes, const QString &exeName, QString &output)
{
	if (m_wrapperReady && m_wrapperCore == core && m_wrapperCpuLimitMs == cpuLimitMs && m_wrapperWallLimitMs == wallLimitMs && m_wrapperMemLimitBytes == memLimitBytes && m_wrapperExeName == exeName) return true;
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
    
    if (cpuLimitMs > 0.0) { 
        jeli.BasicLimitInformation.LimitFlags |= JOB_OBJECT_LIMIT_JOB_TIME; 
        jeli.BasicLimitInformation.PerJobUserTimeLimit.QuadPart = (long long)(cpuLimitMs * 10000.0); 
    }
    if (memLimitBytes > 0) { 
        jeli.BasicLimitInformation.LimitFlags |= JOB_OBJECT_LIMIT_JOB_MEMORY; 
        jeli.JobMemoryLimit = (SIZE_T)memLimitBytes; 
    }
    if (job) SetInformationJobObject(job, JobObjectExtendedLimitInformation, &jeli, sizeof(jeli));
    
    DWORD flags = CREATE_SUSPENDED;
    if (!CreateProcess(NULL, cmd, NULL, NULL, FALSE, flags, NULL, NULL, &si, &pi)) { 
        if (job) CloseHandle(job); 
        return 1; 
    }
    
    if (job) AssignProcessToJobObject(job, pi.hProcess);
    if (core >= 0) SetThreadAffinityMask(pi.hThread, 1ULL << core);
    ResumeThread(pi.hThread); 
    CloseHandle(pi.hThread);

    // 记录开始墙钟时间
    ULONGLONG runStart = GetTickCount64();
    int verdict = 0;
    double wallMs = 0.0;

    // 系统级阻塞等待，不消耗 CPU
    DWORD waitMs = (wallLimitMs > 0.0) ? (DWORD)wallLimitMs : INFINITE;
    DWORD waitResult = WaitForSingleObject(pi.hProcess, waitMs);
    
    // 获取最终墙钟时间
    ULONGLONG runEnd = GetTickCount64();
    wallMs = (double)(runEnd - runStart);

    if (waitResult == WAIT_TIMEOUT) {
        // 墙钟超时，手动杀作业
        if (job) TerminateJobObject(job, 1);
        verdict = 2; // TLE_WALL
        WaitForSingleObject(pi.hProcess, INFINITE);
    } else {
        // 进程正常退出，检查是否为 CPU 超时被系统杀
        // 如果进程被系统强行终止，退出码通常为 0 或其它，可以通过 Job Object 确认
        // 为了严谨，直接查询 TotalUserTime 判断
        if (cpuLimitMs > 0.0 && job) {
            JOBOBJECT_BASIC_ACCOUNTING_INFORMATION bai = {};
            if (QueryInformationJobObject(job, JobObjectBasicAccountingInformation, &bai, sizeof(bai), NULL)) {
                ULARGE_INTEGER tr; tr.LowPart = bai.TotalUserTime.LowPart; tr.HighPart = bai.TotalUserTime.HighPart;
                double totalUserMs = tr.QuadPart / 10000.0;
                if (totalUserMs >= cpuLimitMs) {
                    verdict = 1; // TLE_CPU
                }
            }
        }
    }

    CloseHandle(pi.hProcess);

    double t = 0.0;
    unsigned long long m = 0;
    if (job) {
        JOBOBJECT_BASIC_ACCOUNTING_INFORMATION bai = {};
        if (QueryInformationJobObject(job, JobObjectBasicAccountingInformation, &bai, sizeof(bai), NULL)) {
            ULARGE_INTEGER tr; tr.LowPart = bai.TotalUserTime.LowPart; tr.HighPart = bai.TotalUserTime.HighPart;
            t = tr.QuadPart / 10000.0;
        }
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION jinfo = {};
        if (QueryInformationJobObject(job, JobObjectExtendedLimitInformation, &jinfo, sizeof(jinfo), NULL)) {
            m = (unsigned long long)jinfo.PeakJobMemoryUsed;
        }
        CloseHandle(job);
    }

    FILE* f = fopen("time_result.txt", "w");
    if (f) { 
        fprintf(f, "%.3f %.3f %llu %d", t, wallMs, m, verdict); 
        fclose(f); 
    }
    return 0;
})").arg(core).arg(QString::number(cpuLimitMs, 'f', 3)).arg(QString::number(wallLimitMs, 'f', 3)).arg((qulonglong)memLimitBytes).arg(exeName);

	QFile wrapperFile(m_testDir + "wrapper.cpp");
	if (!wrapperFile.open(QIODevice::WriteOnly | QIODevice::Text)) { output += "无法写入包装程序源文件\n"; return false; }
	QTextStream out(&wrapperFile); out << wrapperCode; wrapperFile.close();
	QString compileOut;
	if (!compile(m_testDir + "wrapper.cpp", QStringLiteral("-static"), compileOut, "wrapper")) { output += "包装程序编译失败:\n" + compileOut; return false; }
	m_wrapperReady = true; m_wrapperCore = core; m_wrapperCpuLimitMs = cpuLimitMs; m_wrapperWallLimitMs = wallLimitMs; m_wrapperMemLimitBytes = memLimitBytes; m_wrapperExeName = exeName;
	return true;
}

bool EvaluatorCore::runPrepared(const QString &exeBase, size_t memSoftMB, double &cpuTimeMs, double &wallTimeMs, size_t &peakMem, QString &output, int &verdict)
{
	Q_UNUSED(exeBase); 
	verdict = JudgeVerdict::RUN_ERR; wallTimeMs = 0.0;
	QProcess proc; proc.setWorkingDirectory(m_testDir); 
	proc.setStandardOutputFile(QProcess::nullDevice()); 
	proc.setStandardErrorFile(QProcess::nullDevice());
	
	proc.start(m_testDir + "wrapper.exe");

	if (!proc.waitForFinished(-1)) { output += "运行评测进程失败 (子进程启动失败或中断).\n系统报告: " + QString::number(proc.error()) + " " + proc.errorString() + "\n"; return false; }
	if (proc.exitCode() != 0) { output += "评测子进程异常退出, 退出码: " + QString::number(proc.exitCode()) + "\n"; return false; }

	QFile resultFile(m_testDir + "time_result.txt");
	if (!resultFile.open(QIODevice::ReadOnly | QIODevice::Text)) { output += "错误: 找不到 time_result.txt\n"; return false; }
	QTextStream in(&resultFile); double t = 0; double wall = 0; unsigned long long m = 0; int v = 0;
	in >> t >> wall >> m >> v;
	cpuTimeMs = t; wallTimeMs = wall; peakMem = (size_t)m; verdict = (v >= JudgeVerdict::OK && v <= JudgeVerdict::RUN_ERR) ? v : JudgeVerdict::RUN_ERR;
	resultFile.close();

	const size_t memLimitBytes = (memSoftMB > 0) ? (size_t)memSoftMB * 1024ull * 1024ull : 0;
	if (memLimitBytes > 0 && peakMem > memLimitBytes && verdict == JudgeVerdict::OK) verdict = JudgeVerdict::MLE;

	if (verdict == JudgeVerdict::TLE_CPU) output += "时间超限 (TLE-CPU)\n";
	else if (verdict == JudgeVerdict::TLE_WALL) output += "时间超限 (TLE-WALL)\n";
	else if (verdict == JudgeVerdict::MLE) output += "内存超限 (MLE)\n";
	else if (verdict == JudgeVerdict::RUN_ERR) output += "运行错误 (RE)\n";

	return true;
}

void EvaluatorCore::runContestantProblem(const QString &baseDir, const QString &flags, int coreIdx, const JudgeLimits &limits, 
                                         const BatchEvalProblem &prob, const QString &dirPath, const QString &crName, BatchProblemResult &pr, QString &compileOut, 
                                         bool *conflictDetected, int &completedTasks, int totalTasks, bool isSingleMode)
{
    bool wrapperTried = false, wrapperOk = false;
    const QString srcPath = dirPath + "/" + prob.name + ".cpp";
    if (!QFileInfo::exists(srcPath)) {
        pr.srcFound = false; pr.verdict = JudgeVerdict::OK; compileOut += QString("  未找到源文件\n");
        completedTasks++; emit problemFinished(crName, prob.name); emit progressTick(completedTasks, totalTasks); return;
    }

    QString singleCompileOut;
    if (!compile(srcPath, flags, singleCompileOut, prob.name)) {
        pr.srcFound = true; pr.verdict = JudgeVerdict::CE; compileOut += singleCompileOut + QString("  CE\n");
        completedTasks++; emit problemFinished(crName, prob.name); emit progressTick(completedTasks, totalTasks); return;
    }

    QStringList testIns, testOuts;
    auto gatherSamples = [&](const QString &testDir) {
        QDir td(testDir); if (!td.exists()) return;
        const QStringList pats = {prob.name + "-*.in", prob.name + "_*.in"};
        QStringList inFiles = td.entryList(pats, QDir::Files | QDir::NoDotAndDotDot, QDir::Name);
        
        if (inFiles.isEmpty()) {
            QString singleIn = prob.name + ".in";
            if (QFile::exists(td.absoluteFilePath(singleIn))) inFiles.append(singleIn);
        }
        
        for (const QString &f : inFiles) {
            const QFileInfo fi(f); const QString stem = fi.completeBaseName();
            testIns.append(td.absoluteFilePath(f));
            QString ansPath = td.absoluteFilePath(stem + ".out"); 
            if (!QFile::exists(ansPath)) ansPath.clear();
            testOuts.append(ansPath);
        }
    };
    
    QString testPath = isSingleMode ? dirPath : (baseDir + "/test");
    gatherSamples(testPath);
    
    if (testIns.isEmpty()) {
        pr.verdict = JudgeVerdict::OK; compileOut += QString("  无测试样例\n");
        completedTasks++; emit problemFinished(crName, prob.name); emit progressTick(completedTasks, totalTasks); return;
    }
    // 自然序: 按测试点数字编号排序 (字典序会让 10 排在 2 前, 测试点序号即会错位)
    const auto naturalCmp = [](const QString &pathA, const QString &pathB) {
        const QString baseA = QFileInfo(pathA).completeBaseName();
        const QString baseB = QFileInfo(pathB).completeBaseName();
        const long long ia = naturalIndex(baseA);
        const long long ib = naturalIndex(baseB);
        if (ia >= 0 && ib >= 0 && ia != ib)
            return ia < ib;
        return baseA < baseB;
    };
    std::sort(testIns.begin(), testIns.end(), naturalCmp);
    std::sort(testOuts.begin(), testOuts.end(), naturalCmp);

    QVector<StemMeta> caseMeta; caseMeta.reserve(testIns.size());
    for (int ti2 = 0; ti2 < testIns.size(); ++ti2) caseMeta.append(parseStemMeta(QFileInfo(testIns[ti2]).completeBaseName()));
    bool hasConflict = false;
    for (int ti2 = 0; ti2 < (int)caseMeta.size(); ++ti2) {
        if (caseMeta[ti2].hasConflict) {
            hasConflict = true; if (conflictDetected) *conflictDetected = true;
            compileOut += QString("  错误: 测试点文件 '%1' 同时包含倍率(*)和权重(@)\n").arg(QFileInfo(testIns[ti2]).fileName());
        }
    }
    if (hasConflict) return;

    QString wrapperOut;
    double speedFactor = myd::OJTimer::getInstance().getSpeedFactor(); if (speedFactor <= 0.0) speedFactor = 1.0;
    double localCpuLimitMs = (limits.ojLimitMs <= 0.0) ? 0.0 : (limits.ojLimitMs / speedFactor);
    double wallLimitMs = (localCpuLimitMs <= 0.0) ? 0.0 : (localCpuLimitMs * (limits.tleHardScale > 0.0 ? limits.tleHardScale : 1.0));
    size_t memHardBytes = (limits.memLimitMB > 0) ? (size_t)((double)limits.memLimitMB * 1024.0 * 1024.0 * (limits.memHardScale > 0.0 ? limits.memHardScale : 1.0)) : 0;

    wrapperOk = ensureWrapper(coreIdx, localCpuLimitMs, wallLimitMs, memHardBytes, prob.name + ".exe", wrapperOut);
    if (!wrapperOut.isEmpty()) m_lastWrapperOut = wrapperOut; // 记录 wrapper 编译输出 (供 detail.json 内嵌)
    
    if (!wrapperOk) {
        pr.verdict = JudgeVerdict::RUN_ERR; compileOut += QString("  wrapper 编译失败\n");
        completedTasks++; emit problemFinished(crName, prob.name); emit progressTick(completedTasks, totalTasks); return;
    }

    for (int ti = 0; ti < testIns.size(); ++ti) {
        TestCaseResult r; r.index = ti + 1; r.inputFile = QFileInfo(testIns[ti]).fileName(); r.ansFile = testOuts[ti].isEmpty() ? QStringLiteral("(缺)") : QFileInfo(testOuts[ti]).fileName();
        r.multiplier = caseMeta[ti].multiplier; r.weight = caseMeta[ti].weight;

        QFile::remove(m_testDir + prob.name + ".in"); QFile::remove(m_testDir + prob.name + ".out"); QFile::remove(m_testDir + prob.name + ".ans");
        if (!testOuts[ti].isEmpty()) { QFile::copy(testOuts[ti], m_testDir + prob.name + ".ans"); QFile::copy(testIns[ti], m_testDir + prob.name + ".in"); }
        else QFile::copy(testIns[ti], m_testDir + prob.name + ".in");

        double cpuMs = 0.0, wallMs = 0.0; size_t peakMem = 0; QString runOutput; int v = JudgeVerdict::OK;
        runPrepared(prob.name, limits.memLimitMB, cpuMs, wallMs, peakMem, runOutput, v);

        r.cpuTimeMs = cpuMs; r.wallTimeMs = wallMs; r.peakMemBytes = peakMem; r.ojTimeMs = myd::OJTimer::getInstance().toOJTime(cpuMs);
        
        QString actualText, expectedText;
        QFile outFile(m_testDir + prob.name + ".out");
        if (outFile.open(QIODevice::ReadOnly | QIODevice::Text)) { actualText = outFile.readAll().trimmed(); outFile.close(); }
        if (!testOuts[ti].isEmpty()) {
            QFile ansFile(testOuts[ti]);
            if (ansFile.open(QIODevice::ReadOnly | QIODevice::Text)) { expectedText = ansFile.readAll().trimmed(); ansFile.close(); }
        }

        if (v == JudgeVerdict::OK) r.verdict = (actualText == expectedText) ? JudgeVerdict::AC : JudgeVerdict::WA;
        else r.verdict = v;
        // TLE 兜底口径: TLE 测试点按定义"参考机用时 ≥ OJ 时限"。
        // 若程序在超时窗口内处于阻塞/休眠 (用户态 CPU 时间 < 系统节拍而记 0),
        // 纯按 CPU 折算的 OJ 预估会变成 0.0, 与 TLE 语义矛盾且误导;
        // 故 OJ 时间统一按 OJ 时限兜底取大 (CPU 列仍保留实测值)。
        if (r.verdict == JudgeVerdict::TLE_WALL || r.verdict == JudgeVerdict::TLE_CPU)
            r.ojTimeMs = qMax(r.ojTimeMs, limits.ojLimitMs);
        r.actualOutput = actualText; r.expectedOutput = expectedText;
        
        int w = r.weight > 0 ? r.weight : r.multiplier;
        r.score = (r.verdict == JudgeVerdict::AC) ? w : 0;
        pr.cases.append(r);
        
        // ★ 记录系统: 逐点流式写 io/ (工作线程, 小写快)。预期输入从原始 .in 读取 (不 trimmed, 原样存档)。
        if (m_record) {
            myd::record::RecordCaseMeta cm;
            cm.idx = r.index; cm.verdict = r.verdict; cm.cpuMs = r.cpuTimeMs; cm.ojMs = r.ojTimeMs;
            cm.wallMs = r.wallTimeMs; cm.memMB = static_cast<double>(r.peakMemBytes) / 1048576.0;
            cm.score = r.score; cm.weight = r.weight; cm.multiplier = r.multiplier;
            cm.inputFile = r.inputFile;
            QString inputText;
            { QFile inF(testIns[ti]); if (inF.open(QIODevice::ReadOnly)) { inputText = inF.readAll(); inF.close(); } }
            m_record->writeCase(crName, prob.name, cm, inputText, expectedText, actualText);
        }
        emit caseFinished(crName, prob.name, ti, r.verdict, r.cpuTimeMs, r.ojTimeMs, r.wallTimeMs, 
            static_cast<double>(r.peakMemBytes) / 1048576.0, r.score, 
            r.inputFile, r.ansFile, r.expectedOutput, r.actualOutput);
    }

    int firstNonAc = JudgeVerdict::OK;
    for (const TestCaseResult &r2 : pr.cases) { if (r2.verdict == JudgeVerdict::AC) pr.acCount++; else if (firstNonAc == JudgeVerdict::OK) firstNonAc = r2.verdict; }
    pr.totalCount = pr.cases.size();
    pr.verdict = (pr.acCount == pr.totalCount && pr.totalCount > 0) ? JudgeVerdict::AC : firstNonAc;
    computeProblemScore(pr);
    if (pr.scoreError) compileOut += QString("  %1: %2  [测试点编制错误]\n").arg(crName, JudgeVerdict::toString(pr.verdict));
    else if (pr.evenScore && pr.totalCount > 0)
        compileOut += QString("  %1: %2  本题得分: %3/100 (均分, 每测试点 %4)\n").arg(crName).arg(JudgeVerdict::toString(pr.verdict)).arg(pr.score).arg(100.0 / (double)pr.totalCount, 0, 'f', 1);
    else
        compileOut += QString("  %1: %2  得分 %3\n").arg(crName, JudgeVerdict::toString(pr.verdict)).arg(pr.score);
    
    completedTasks++;
    emit problemFinished(crName, prob.name); 
    emit progressTick(completedTasks, totalTasks);
}

bool EvaluatorCore::batchEvaluate(const QString &baseDir, const QString &flags, int coreIdx, const JudgeLimits &limits,
								  const QVector<BatchEvalProblem> &problems, QString &compileOut, bool calibrationNeeded, bool *conflictDetected)
{
	Q_UNUSED(calibrationNeeded);
	compileOut.clear(); if (conflictDetected) *conflictDetected = false;
	QDir base(baseDir);
	if (!base.exists()) { compileOut = "错误: 主目录不存在。\n"; emit batchFinished(false, {}, compileOut, false); return false; }
	
	QStringList dirEntries = base.entryList(QStringList() << "*", QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
	std::sort(dirEntries.begin(), dirEntries.end());
	QVector<BatchContestantResult> contestants;
	contestants.reserve(dirEntries.size());
	
	for (const QString &dirName : dirEntries) {
		if (dirName.compare("test", Qt::CaseInsensitive) == 0) continue;
		BatchContestantResult cr; cr.dirPath = baseDir + "/" + dirName; cr.name = dirName; cr.found = QFileInfo(cr.dirPath).isDir();
		cr.problems.resize(problems.size());
		for (int i = 0; i < problems.size(); ++i) cr.problems[i].problemName = problems[i].name;
		contestants.append(cr);
	}
	compileOut += QString("批量评测开始，选手数: %1，题目数: %2\n\n").arg(contestants.size()).arg(problems.size());

	int totalTasks = contestants.size() * problems.size();
	int completedTasks = 0;

	for (int ci = 0; ci < contestants.size(); ++ci) {
		BatchContestantResult &cr = contestants[ci];
		if (!cr.found) { completedTasks += problems.size(); emit progressTick(completedTasks, totalTasks); continue; }

		for (int pi = 0; pi < problems.size(); ++pi) {
			runContestantProblem(baseDir, flags, coreIdx, limits, problems[pi], cr.dirPath, cr.name, cr.problems[pi], compileOut, conflictDetected, completedTasks, totalTasks, false);
			if (conflictDetected && *conflictDetected) {
				emit batchFinished(false, contestants, compileOut, false);
				return false;
			}
		}
	}

	compileOut += "\n==================== 批量评测结束 ====================\n";
	emit batchFinished(true, contestants, compileOut, false);
	return true;
}

bool EvaluatorCore::singleEvaluate(const QString &srcPath, const QString &flags, int coreIdx, const JudgeLimits &limits, QString &compileOut)
{
	compileOut.clear();
	QFileInfo fi(srcPath);
	QString dirPath = fi.absolutePath();
	QString baseName = fi.baseName();

	BatchEvalProblem prob; prob.name = baseName;
	BatchContestantResult cr; cr.dirPath = dirPath; cr.name = "Single"; cr.found = true;
	cr.problems.resize(1); cr.problems[0].problemName = baseName; cr.problems[0].srcFound = true; cr.problems[0].verdict = JudgeVerdict::OK;

	int completedTasks = 0, totalTasks = 1;
	bool conflictDetected = false;
	
	compileOut += QString("单文件评测开始，题目: %1\n\n").arg(baseName);
	runContestantProblem(dirPath, flags, coreIdx, limits, prob, dirPath, cr.name, cr.problems[0], compileOut, &conflictDetected, completedTasks, totalTasks, true);
	if (conflictDetected) { emit batchFinished(false, {cr}, compileOut, false); return false; }
	compileOut += "\n==================== 单文件评测结束 ====================\n";
	
	QVector<BatchContestantResult> contestants; contestants.append(cr);
	emit batchFinished(true, contestants, compileOut, false);
	return true;
}

// ==================== 新格式配置驱动评测 (P0) ====================

bool EvaluatorCore::compilePure(const QString &srcPath, const QString &flags, QString &output, const QString &baseName, bool stageHeaders,
								const QStringList &extraArgs)
{
	QFileInfo fi(srcPath);
	const QString destCpp = m_testDir + baseName + ".cpp";
	if (QFileInfo(srcPath).canonicalFilePath() != QFileInfo(destCpp).canonicalFilePath())
	{
		QFile::remove(destCpp);
		if (!QFile::copy(srcPath, destCpp)) { output += "源文件拷贝失败: " + srcPath + "\n"; return false; }
	}
	if (stageHeaders)
	{
		// 同目录依赖头文件一并暂存 (新格式 "其他依赖文件")
		const QDir srcDir(fi.absolutePath());
		for (const QString &h : srcDir.entryList(QStringList() << "*.h" << "*.hpp" << "*.hh" << "*.hxx", QDir::Files))
			if (!QFile::copy(srcDir.absoluteFilePath(h), m_testDir + h))
				output += QString("依赖文件拷贝失败: %1\n").arg(h);
	}
	const QString destExe = m_testDir + baseName + ".exe";
	QStringList args;
	if (!flags.isEmpty()) args << flags.split(" ", Qt::SkipEmptyParts);
	args << destCpp << "-o" << destExe;
	for (const QString &ea : extraArgs) args << ea;
	QString compiler = resolveCompiler();
	output += "编译命令: " + compiler + " " + args.join(" ") + "\n";
	if (compiler.isEmpty()) { output += "未找到 g++, 请在设置中指定路径\n"; return false; }
	QProcess proc;
	proc.setWorkingDirectory(m_testDir);
	QProcessEnvironment penv = QProcessEnvironment::systemEnvironment();
	penv.insert("TMP", m_testDir);
	penv.insert("TEMP", m_testDir);
	penv.insert("TMPDIR", m_testDir);
	proc.setProcessEnvironment(penv);
	proc.start(compiler, args);
	if (!proc.waitForFinished(-1)) { output += "无法启动编译器\n"; return false; }
	output += proc.readAllStandardOutput() + proc.readAllStandardError();
	if (proc.exitStatus() == QProcess::CrashExit) { output += "编译器异常退出\n"; return false; }
	return proc.exitCode() == 0;
}

bool EvaluatorCore::ensureWrapper2(int core, double cpuLimitMs, double wallLimitMs, size_t memLimitBytes,
								   const QString &exeName, bool argsMode, bool captureOut, QString &output)
{
	if (m_wrapper2Ready && m_wrapper2Core == core && m_wrapper2CpuLimitMs == cpuLimitMs && m_wrapper2WallLimitMs == wallLimitMs
		&& m_wrapper2MemLimitBytes == memLimitBytes && m_wrapper2ExeName == exeName && m_wrapper2ArgsMode == argsMode
		&& m_wrapper2CaptureOut == captureOut)
		return true;
	// 与旧 wrapper 的差异:
	//  1) argv 由 time_args.txt 运行时提供 (checker 传 输入/选手输出/答案; 用户程序留空)
	//  2) captureOut 时进程 stdout/stderr 重定向到 checker_result.txt
	//  3) time_result.txt 第 5 字段 = 子进程退出码
	const QString wrapperCode = QString(R"(
#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>
#include <cstdio>
#include <cstring>

int main() {
    int core = [[CORE]];
    double cpuLimitMs = [[CPU]];
    double wallLimitMs = [[WALL]];
    unsigned long long memLimitBytes = [[MEM]];
    const char *exeName = "[[EXE]]";

    char args[2048] = {0};
    if ([[ARGSMODE]]) {
        FILE *af = fopen("time_args.txt", "r");
        if (af) {
            if (fgets(args, sizeof(args) - 1, af)) {
                int al = (int)strlen(args);
                while (al > 0 && (args[al - 1] == '\n' || args[al - 1] == '\r')) args[--al] = 0;
            }
            fclose(af);
        }
    }

    STARTUPINFO si = { sizeof(si) };
    PROCESS_INFORMATION pi = {};
    HANDLE outH = INVALID_HANDLE_VALUE;
    if ([[CAPTURE]]) {
        SECURITY_ATTRIBUTES sa = { sizeof(sa), NULL, TRUE };
        outH = CreateFileA("checker_result.txt", GENERIC_WRITE, FILE_SHARE_READ, &sa, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (outH != INVALID_HANDLE_VALUE) {
            si.hStdOutput = outH;
            si.hStdError = outH;
            si.dwFlags |= STARTF_USESTDHANDLES;
        }
    }

    char cmd[4096];
    _snprintf(cmd, sizeof(cmd), "%s", exeName);
    if (args[0]) {
        strcat_s(cmd, sizeof(cmd), " ");
        strcat_s(cmd, sizeof(cmd), args);
    }

    HANDLE job = CreateJobObjectW(NULL, NULL);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION jeli = {};
    jeli.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (cpuLimitMs > 0.0) {
        jeli.BasicLimitInformation.LimitFlags |= JOB_OBJECT_LIMIT_JOB_TIME;
        jeli.BasicLimitInformation.PerJobUserTimeLimit.QuadPart = (long long)(cpuLimitMs * 10000.0);
    }
    if (memLimitBytes > 0) {
        jeli.BasicLimitInformation.LimitFlags |= JOB_OBJECT_LIMIT_JOB_MEMORY;
        jeli.JobMemoryLimit = (SIZE_T)memLimitBytes;
    }
    if (job) SetInformationJobObject(job, JobObjectExtendedLimitInformation, &jeli, sizeof(jeli));

    STARTUPINFO siFix = si;
    if (!CreateProcessA(NULL, cmd, NULL, NULL, si.dwFlags ? TRUE : FALSE, CREATE_SUSPENDED, NULL, NULL, &siFix, &pi)) {
        if (job) CloseHandle(job);
        return 1;
    }

    if (job) AssignProcessToJobObject(job, pi.hProcess);
    if (core >= 0) SetThreadAffinityMask(pi.hThread, 1ULL << core);
    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);

    ULONGLONG runStart = GetTickCount64();
    int verdict = 0;
    double wallMs = 0.0;
    DWORD waitMs = (wallLimitMs > 0.0) ? (DWORD)wallLimitMs : INFINITE;
    DWORD waitResult = WaitForSingleObject(pi.hProcess, waitMs);
    ULONGLONG runEnd = GetTickCount64();
    wallMs = (double)(runEnd - runStart);

    DWORD exitCode = 0xFFFF;
    if (waitResult == WAIT_TIMEOUT) {
        if (job) TerminateJobObject(job, 1);
        verdict = 2; // TLE_WALL
        WaitForSingleObject(pi.hProcess, INFINITE);
        GetExitCodeProcess(pi.hProcess, &exitCode);
    } else {
        GetExitCodeProcess(pi.hProcess, &exitCode);
        if (cpuLimitMs > 0.0 && job) {
            JOBOBJECT_BASIC_ACCOUNTING_INFORMATION bai = {};
            if (QueryInformationJobObject(job, JobObjectBasicAccountingInformation, &bai, sizeof(bai), NULL)) {
                ULARGE_INTEGER tr; tr.LowPart = bai.TotalUserTime.LowPart; tr.HighPart = bai.TotalUserTime.HighPart;
                if ((double)tr.QuadPart / 10000.0 >= cpuLimitMs) verdict = 1; // TLE_CPU
            }
        }
    }

    CloseHandle(pi.hProcess);

    double t = 0.0;
    unsigned long long m = 0;
    if (job) {
        JOBOBJECT_BASIC_ACCOUNTING_INFORMATION bai = {};
        if (QueryInformationJobObject(job, JobObjectBasicAccountingInformation, &bai, sizeof(bai), NULL)) {
            ULARGE_INTEGER tr; tr.LowPart = bai.TotalUserTime.LowPart; tr.HighPart = bai.TotalUserTime.HighPart;
            t = (double)tr.QuadPart / 10000.0;
        }
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION jinfo = {};
        if (QueryInformationJobObject(job, JobObjectExtendedLimitInformation, &jinfo, sizeof(jinfo), NULL))
            m = (unsigned long long)jinfo.PeakJobMemoryUsed;
        // 硬限内存超限 → MLE (软限由核心侧按 memSoft 判定)
        if (memLimitBytes > 0 && m > memLimitBytes && verdict == 0) verdict = 4;
        CloseHandle(job);
    }

    FILE *f = fopen("time_result.txt", "w");
    if (f) {
        fprintf(f, "%.3f %.3f %llu %d %d", t, wallMs, m, verdict, exitCode);
        fclose(f);
    }
    return 0;
})");
	// 哨兵 token 替换 (避免 C 源码中的 % 与 Qt arg 占位符冲突)
	QString wc = wrapperCode;
	wc.replace(QStringLiteral("[[CORE]]"), QString::number(core));
	wc.replace(QStringLiteral("[[CPU]]"), QString::number(cpuLimitMs, 'f', 3));
	wc.replace(QStringLiteral("[[WALL]]"), QString::number(wallLimitMs, 'f', 3));
	wc.replace(QStringLiteral("[[MEM]]"), QString::number((qulonglong)memLimitBytes));
	wc.replace(QStringLiteral("[[EXE]]"), exeName);
	wc.replace(QStringLiteral("[[ARGSMODE]]"), argsMode ? QStringLiteral("1") : QStringLiteral("0"));
	wc.replace(QStringLiteral("[[CAPTURE]]"), captureOut ? QStringLiteral("1") : QStringLiteral("0"));
	const QString wrapperFile = m_testDir + "wrapper2.cpp";
	QFile wf(wrapperFile);
	if (!wf.open(QIODevice::WriteOnly | QIODevice::Text)) { output += "无法写入 wrapper2 源文件\n"; return false; }
	QTextStream wts(&wf);
	wts << wc;
	wf.close();
	QString co;
	if (!compile(wrapperFile, QStringLiteral("-static"), co, "wrapper2"))
	{
		output += "wrapper2 编译失败:\n" + co;
		return false;
	}
	m_wrapper2Ready = true;
	m_wrapper2Core = core;
	m_wrapper2CpuLimitMs = cpuLimitMs;
	m_wrapper2WallLimitMs = wallLimitMs;
	m_wrapper2MemLimitBytes = memLimitBytes;
	m_wrapper2ExeName = exeName;
	m_wrapper2ArgsMode = argsMode;
	m_wrapper2CaptureOut = captureOut;
	return true;
}

bool EvaluatorCore::runPreparedAbortable(const QString &exeBase, size_t memSoftMB, double &cpuTimeMs, double &wallTimeMs,
										 size_t &peakMem, QString &output, int &verdict, int &procExitCode, bool &killedByAbort)
{
	// exeBase: 用户程序 <slug>.exe 或 checker.exe (wrapper2 按编译时绑定的 exeName 启动)
	Q_UNUSED(exeBase);
	verdict = JudgeVerdict::RUN_ERR;
	procExitCode = -1;
	killedByAbort = false;
	cpuTimeMs = 0;
	wallTimeMs = 0;
	peakMem = 0;
	QFile::remove(m_testDir + "time_result.txt");
	QProcess proc;
	proc.setWorkingDirectory(m_testDir);
	proc.setStandardOutputFile(QProcess::nullDevice());
	proc.setStandardErrorFile(QProcess::nullDevice());
	proc.start(m_testDir + "wrapper2.exe");

	// 100ms 分块等待: 期间检查中止请求 → kill wrapper (Job KILL_ON_JOB_CLOSE 连杀子进程)
	bool finished = false;
	while (!finished)
	{
		if (m_abortRequested.load())
		{
			proc.kill();
			proc.waitForFinished(5000);
			killedByAbort = true;
			verdict = JudgeVerdict::ABORTED;
			break;
		}
		finished = proc.waitForFinished(100);
	}
	if (!killedByAbort)
	{
		if (proc.exitCode() != 0)
		{
			output += "评测子进程异常退出, 退出码: " + QString::number(proc.exitCode()) + "\n";
			verdict = JudgeVerdict::RUN_ERR;
		}
		else
		{
			// wrapper 正常结束, 读计时与判定
			QFile resultFile(m_testDir + "time_result.txt");
			if (!resultFile.open(QIODevice::ReadOnly | QIODevice::Text))
			{
				output += "错误: 找不到 time_result.txt\n";
				verdict = JudgeVerdict::RUN_ERR;
				return true;
			}
			QTextStream in(&resultFile);
			double t = 0, wall = 0, memv = 0;
			int v = 0, x = 0;
			// wrapper2 输出: cpu wall mem verdict exitCode (5 字段)
			in >> t >> wall >> memv >> v >> x;
			cpuTimeMs = t;
			wallTimeMs = wall;
			peakMem = (size_t)memv;
			procExitCode = x;
			verdict = (v >= JudgeVerdict::OK && v <= JudgeVerdict::RUN_ERR) ? v : JudgeVerdict::RUN_ERR;
		}
	}
	else
	{
		// 被中止: wrapper 已杀, 子进程随 Job 消亡; 计时取已知值 (0)
		verdict = JudgeVerdict::ABORTED;
	}

	const size_t memLimitBytes = (memSoftMB > 0) ? (size_t)memSoftMB * 1024ull * 1024ull : 0;
	if (memLimitBytes > 0 && peakMem > memLimitBytes && verdict == JudgeVerdict::OK)
		verdict = JudgeVerdict::MLE;

	if (verdict == JudgeVerdict::TLE_CPU || verdict == JudgeVerdict::TLE_WALL) output += "时间超限 (TLE)\n";
	else if (verdict == JudgeVerdict::MLE) output += "内存超限 (MLE)\n";
	else if (verdict == JudgeVerdict::RUN_ERR) output += "运行错误 (RE)\n";
	else if (verdict == JudgeVerdict::ABORTED) output += "评测已中止\n";
	return true;
}

namespace
{
	// 评测上下文 (跨选手共享: checker 预编译结果等)
	struct GroupCtx
	{
		const EvaluatorCore::GroupEvalSpec *spec = nullptr;
		myd::cfg::ResolvedLimits global;				// 全局兜底 (继承链末端)
		QHash<QString, QString> checkerExe;			 // task slug → checker exe 路径; "(missing)"/"(compile failed)" = 不可用
		QString testlibDir;							 // testlib.h 所在目录 (-I)
	};

	QString checkerReason(const QString &checkerOut)
	{
		// checker 输出首行 (去 # 前缀) 作为原因; 截断防刷屏
		QString r = checkerOut.section(QLatin1Char('\n'), 0, 0).trimmed();
		if (r.startsWith(QLatin1Char('#'))) r = r.mid(1).trimmed();
		if (r.size() > 120) r = r.left(120) + "...";
		return r;
	}
} // namespace

void EvaluatorCore::runGroupTask(const GroupEvalSpec &spec, const myd::cfg::TaskConfig &task, const myd::cfg::LimitsSpec &contestDefaults,
								 const myd::cfg::ResolvedLimits &global, const QHash<QString, QString> &checkerMap, const QString &testlibDir,
								 const QString &srcDir, const QString &contestant,
								 BatchContestantResult &cr, BatchProblemResult &pr, QString &compileOut, int &completed, int total)
{
	pr.problemName = task.slug;
	pr.comparisonModeName = myd::cfg::compareModeToString(task.compare);
	const QString dataDir = spec.isBatch ? (spec.projectDir + "/data/" + task.slug) : spec.projectDir;
	const QString srcPath = srcDir + "/" + task.sourceFile;

	if (!QFileInfo::exists(srcPath))
	{
		pr.srcFound = false;
		compileOut += QString("  %1 [%2] 缺少源文件 %3, 记缺失\n").arg(contestant, task.slug, task.sourceFile);
		completed++;
		emit problemFinished(contestant, task.slug);
		emit progressTick(completed, total);
		return;
	}

	// 子任务归属: index → 显式子任务 id (无则 0 隐式)
	QHash<int, int> subtaskOf;
	for (const myd::cfg::Subtask &st : task.subtasks)
		for (int idx : st.testIndexes) subtaskOf.insert(idx, st.id);

	// 有效编译参数缓存 (flags → exe 基名; 测试点级 flags 覆盖时逐点重编译)
	QHash<QString, QString> flagExe;
	QString baseExe = task.slug;

	double speedFactor = myd::OJTimer::getInstance().getSpeedFactor();
	if (speedFactor <= 0.0) speedFactor = 1.0;

	bool checkerBroken = false;
	for (const myd::cfg::TestPoint &tp : task.tests)
	{
		if (m_abortRequested.load())
		{
			// 剩余点记中止 (不运行)
			TestCaseResult r;
			r.index = tp.index;
			r.inputFile = tp.input;
			r.ansFile = tp.output;
			r.verdict = JudgeVerdict::ABORTED;
			r.subtaskId = subtaskOf.value(tp.index, 0);
			r.maxExact = myd::cfg::exactToString(tp.maxScore);
			r.scoreExact = QStringLiteral("0");
			r.earnedVal = myd::cfg::Exact(0);
			r.maxVal = tp.maxScore;
			r.note = QStringLiteral("评测被中止");
			pr.cases.append(r);
			continue;
		}

		// 有效限制 (测试点 > 子任务 > 题目 > 比赛根 > 全局)
		const myd::cfg::Subtask *st = nullptr;
		const int stId = subtaskOf.value(tp.index, 0);
		if (stId > 0)
			for (const myd::cfg::Subtask &s2 : task.subtasks)
				if (s2.id == stId) { st = &s2; break; }
		const myd::cfg::ResolvedLimits eff = myd::cfg::resolveLimits(tp, st, task, contestDefaults, global);
		const double localCpu = (eff.timeMs <= 0.0) ? 0.0 : (eff.timeMs / speedFactor);
		const double wallLimit = (localCpu <= 0.0) ? 0.0 : localCpu * (spec.tleHardScale > 0.0 ? spec.tleHardScale : 1.0);
		const size_t memHard = (eff.memMB > 0) ? (size_t)((double)eff.memMB * 1048576.0 * (spec.memHardScale > 0.0 ? spec.memHardScale : 1.0)) : 0;

		TestCaseResult r;
		r.index = tp.index;
		r.inputFile = tp.input;
		r.ansFile = tp.output;
		r.subtaskId = stId;
		r.maxExact = myd::cfg::exactToString(tp.maxScore);

		const QString ansPath = dataDir + "/" + tp.output;
		const QString inPath = dataDir + "/" + tp.input;
		if (!QFileInfo::exists(ansPath))
		{
			// 答案缺失: 该点跳过, 不计分, 不重新归一化
			r.verdict = JudgeVerdict::SKIP;
			r.scoreExact = QStringLiteral("0");
			r.note = QStringLiteral("答案文件缺失 (%1)").arg(tp.output);
			compileOut += QString("  [%2] 测试点 %1 跳过: 答案缺失\n").arg(tp.index).arg(task.slug);
			pr.cases.append(r);
			completed++;
			emit caseFinished(contestant, task.slug, tp.index - 1, r.verdict, 0, 0, 0, 0, 0, r.inputFile, r.ansFile, QString(), QString());
			emit progressTick(completed, total);
			continue;
		}

		// 编译 (有效 flags 变化时重编译; 竞态安全: 本函数在工作线程独占)
		const QString flagsKey = eff.flags;
		if (!flagExe.contains(flagsKey))
		{
			// 编译失败也入缓存 (空值 = 该 flags 下不可编译), 避免逐点重复编译
			const QString exeName = flagExe.isEmpty() ? baseExe : baseExe + QString("_%1").arg(flagExe.size() + 1);
			QString co;
			if (!compilePure(srcPath, flagsKey, co, exeName, true))
			{
				flagExe.insert(flagsKey, QString());
				r.verdict = JudgeVerdict::CE;
				compileOut += co + QString("  %1 [%2] CE\n").arg(contestant, task.slug);
				pr.cases.append(r);
				completed++;
				emit caseFinished(contestant, task.slug, tp.index - 1, JudgeVerdict::CE, 0, 0, 0, 0, 0, r.inputFile, r.ansFile, QString(), QString());
				emit progressTick(completed, total);
				continue;
			}
			flagExe.insert(flagsKey, exeName);
		}
		const QString exeName = flagExe.value(flagsKey);
		if (exeName.isEmpty())
		{
			r.verdict = JudgeVerdict::CE;
			pr.cases.append(r);
			completed++;
			emit caseFinished(contestant, task.slug, tp.index - 1, JudgeVerdict::CE, 0, 0, 0, 0, 0, r.inputFile, r.ansFile, QString(), QString());
			emit progressTick(completed, total);
			continue;
		}

		// 用户程序 wrapper (限制变化时重编译 wrapper)
		QString wrapperOut;
		if (!ensureWrapper2(spec.core, localCpu, wallLimit, memHard, exeName + ".exe", false, false, wrapperOut))
		{
			if (!wrapperOut.isEmpty()) m_lastWrapperOut = wrapperOut;
			compileOut += wrapperOut;
			r.verdict = JudgeVerdict::RUN_ERR;
			compileOut += QString("  %1 [%2] wrapper 编译失败\n").arg(contestant, task.slug);
			pr.cases.append(r);
			completed++;
			emit progressTick(completed, total);
			continue;
		}
		if (!wrapperOut.isEmpty()) m_lastWrapperOut = wrapperOut;

		// 暂存输入 (按配置声明的流名), 清理上一点输出
		QFile::remove(m_testDir + task.inputFile);
		QFile::remove(m_testDir + task.outputFile);
		if (!QFile::copy(inPath, m_testDir + task.inputFile))
		{
			r.verdict = JudgeVerdict::SKIP;
			r.note = QStringLiteral("输入文件缺失 (%1)").arg(tp.input);
			r.scoreExact = QStringLiteral("0");
			pr.cases.append(r);
			emit caseFinished(contestant, task.slug, tp.index - 1, r.verdict, 0, 0, 0, 0, 0, r.inputFile, r.ansFile, QString(), QString());
			completed++;
			emit progressTick(completed, total);
			continue;
		}

		int v = JudgeVerdict::OK, procExit = -1;
		bool killed = false;
		double cpuMs = 0, wallMs = 0;
		size_t peakMem = 0;
		QString runOut;
		runPreparedAbortable(exeName, eff.memMB > 0 ? (size_t)eff.memMB : 0, cpuMs, wallMs, peakMem, runOut, v, procExit, killed);
		compileOut += runOut;

		r.cpuTimeMs = cpuMs;
		r.wallTimeMs = wallMs;
		r.peakMemBytes = peakMem;
		r.verdict = v;
		r.ojTimeMs = myd::OJTimer::getInstance().toOJTime(cpuMs);

		QString actualText, expectedText;
		{
			QFile of(m_testDir + task.outputFile);
			if (of.open(QIODevice::ReadOnly | QIODevice::Text)) { actualText = of.readAll().trimmed(); of.close(); }
			QFile af(ansPath);
			if (af.open(QIODevice::ReadOnly | QIODevice::Text)) { expectedText = af.readAll().trimmed(); af.close(); }
		}
		r.expectedOutput = expectedText;
		r.actualOutput = actualText;

		if (v == JudgeVerdict::OK && !killed)
		{
			if (task.compare == myd::cfg::CompareMode::Testlib)
			{
				// testlib checker: 传输入/选手输出/答案 (绝对路径), 输出捕获解析
				Q_UNUSED(testlibDir);
				const QString chk = checkerMap.value(task.slug);
				if (chk.isEmpty() || chk.startsWith(QStringLiteral("(")))
				{
					r.verdict = JudgeVerdict::PE;
					r.note = QStringLiteral("checker 不可用 (%1)").arg(chk.isEmpty() ? QStringLiteral("未编译") : chk);
					checkerBroken = true;
				}
				else
				{
					const QString argsLine = QString("\"%1\" \"%2\" \"%3\"").arg(inPath, m_testDir + task.outputFile, ansPath);
					QFile argsF(m_testDir + "time_args.txt");
					if (argsF.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate))
					{
						QTextStream ats(&argsF);
						ats << argsLine << "\n";
						ats.flush();
					}
					const QString chkExeName = QFileInfo(chk).fileName();
					const double chkCpu = (task.checker.timeMs <= 0.0) ? 0.0 : task.checker.timeMs / speedFactor;
					const double chkWall = (chkCpu <= 0.0) ? 0.0 : chkCpu * (spec.tleHardScale > 0.0 ? spec.tleHardScale : 1.0);
					const size_t chkMem = (task.checker.memMB > 0) ? (size_t)((double)task.checker.memMB * 1048576.0 * (spec.memHardScale > 0.0 ? spec.memHardScale : 1.0)) : 0;
					QString chkOut;
					if (!ensureWrapper2(spec.core, chkCpu, chkWall, chkMem, chkExeName, true, true, chkOut))
					{
						if (!chkOut.isEmpty()) m_lastWrapperOut = chkOut;
						r.verdict = JudgeVerdict::PE;
						r.note = QStringLiteral("checker wrapper 编译失败");
						checkerBroken = true;
					}
					else
					{
						int cv = JudgeVerdict::OK, cExit = -1;
						bool cKilled = false;
						double cCpu = 0, cWall = 0;
						size_t cMem = 0;
						QString cRun;
						runPreparedAbortable(QStringLiteral("checker"), task.checker.memMB > 0 ? (size_t)task.checker.memMB : 0, cCpu, cWall, cMem, cRun, cv, cExit, cKilled);
						if (cKilled)
						{
							r.verdict = JudgeVerdict::ABORTED;
						}
						else if (cv == JudgeVerdict::TLE_CPU || cv == JudgeVerdict::TLE_WALL || cv == JudgeVerdict::MLE || cv == JudgeVerdict::RUN_ERR)
						{
							r.verdict = JudgeVerdict::PE;
							r.note = QStringLiteral("checker 异常 (%1)").arg(JudgeVerdict::toString(cv));
							checkerBroken = true;
						}
						else
						{
							QString chkText;
							{
								QFile cf(m_testDir + "checker_result.txt");
								if (cf.open(QIODevice::ReadOnly | QIODevice::Text)) chkText = cf.readAll().trimmed();
							}
							if (cExit == 0)
							{
								QString fracStr;
								for (const QString &ln : chkText.split(QLatin1Char('\n')))
								{
									const QString t2 = ln.trimmed();
									if (t2.startsWith(QLatin1Char('#')))
									{
										const QStringList parts = t2.mid(1).trimmed().split(QRegularExpression("\\s+"));
										if (!parts.isEmpty()) fracStr = parts.first();
										break;
									}
								}
								if (fracStr.isEmpty())
								{
									r.verdict = JudgeVerdict::AC; // 满分
								}
								else
								{
									bool fok = false;
									const myd::cfg::Exact frac = myd::cfg::parseDecimal(fracStr, fok);
									const myd::cfg::Exact one(1), zero(0);
									if (!fok || frac < zero)
									{
										r.verdict = JudgeVerdict::PE;
										r.note = QStringLiteral("checker 分率不可解析: %1").arg(fracStr);
									}
									else if (one < frac)
									{
										if (task.checker.trimming)
										{
											r.partialFraction = QStringLiteral("1");
											r.verdict = JudgeVerdict::AC;
											r.note = QStringLiteral("分率越界已截断 (原 %1)").arg(fracStr);
										}
										else
										{
											r.verdict = JudgeVerdict::PE;
											r.note = QStringLiteral("分率越界 (>1): %1").arg(fracStr);
										}
									}
									else
									{
										r.partialFraction = fracStr;
										if (frac == one)
										{
											r.verdict = JudgeVerdict::AC;
											r.partialFraction.clear();
										}
										else
										{
											r.verdict = JudgeVerdict::WA;
											r.note = QStringLiteral("部分分 %1: %2").arg(fracStr, checkerReason(chkText));
										}
									}
								}
							}
							else if (cExit == 3)
							{
								r.verdict = JudgeVerdict::PE;
								r.note = checkerReason(chkText);
							}
							else if (cExit == 4)
							{
								r.verdict = JudgeVerdict::WA;
								r.note = checkerReason(chkText);
							}
							else
							{
								r.verdict = JudgeVerdict::PE;
								r.note = QStringLiteral("checker 退出码 %1").arg(cExit);
								checkerBroken = true;
							}
						}
					}
				}
			}
			else
			{
				r.verdict = myd::cfg::outputsEqual(expectedText, actualText, task.compare) ? JudgeVerdict::AC : JudgeVerdict::WA;
			}
		}

		// TLE 兜底口径: OJ 用时 ≥ 该点有效 OJ 时限
		if (r.verdict == JudgeVerdict::TLE_WALL || r.verdict == JudgeVerdict::TLE_CPU)
			r.ojTimeMs = qMax(r.ojTimeMs, eff.timeMs);

		// 精确分: earned = maxScore × fraction (AC=1; 部分分=frac; 其余=0)
		{
			myd::cfg::Exact frac(1);
			if (r.verdict == JudgeVerdict::AC)
				frac = myd::cfg::Exact(1);
			else if (!r.partialFraction.isEmpty())
			{
				bool fok = false;
				frac = myd::cfg::parseDecimal(r.partialFraction, fok);
				if (!fok) frac = myd::cfg::Exact(0);
			}
			else frac = myd::cfg::Exact(0);
			const myd::cfg::Exact earned = tp.maxScore * frac;
			r.scoreExact = myd::cfg::exactToString(earned);
			r.earnedVal = earned;
			r.maxVal = tp.maxScore;
		}
		const int earnedInt = (int)qRound(r.earnedVal.num * 1.0 / (double)r.earnedVal.den);
		r.score = earnedInt; // int 近似分 (详情/记录兼容; 精确值见 scoreExact)

		// checker 异常: 跳过该题剩余测试点 (其他题继续)
		if (checkerBroken && task.compare == myd::cfg::CompareMode::Testlib)
			break;

		pr.cases.append(r);

		// 记录系统: 逐点流式写 io/
		if (m_record)
		{
			myd::record::RecordCaseMeta cm;
			cm.idx = tp.index;
			cm.verdict = r.verdict;
			cm.cpuMs = r.cpuTimeMs;
			cm.ojMs = r.ojTimeMs;
			cm.wallMs = r.wallTimeMs;
			cm.memMB = (double)r.peakMemBytes / 1048576.0;
			cm.score = earnedInt;
			cm.inputFile = r.inputFile;
			// 新格式字段 (精确分/部分分/子任务/说明)
			cm.scoreExact = r.scoreExact;
			cm.maxExact = r.maxExact;
			cm.partialFraction = r.partialFraction;
			cm.subtaskId = r.subtaskId;
			cm.note = r.note;
			QString inputText;
			{
				QFile inF(inPath);
				if (inF.open(QIODevice::ReadOnly)) { inputText = inF.readAll(); inF.close(); }
			}
			m_record->writeCase(contestant, task.slug, cm, inputText, expectedText, actualText);
		}
		emit caseFinished(contestant, task.slug, tp.index - 1, r.verdict, r.cpuTimeMs, r.ojTimeMs, r.wallTimeMs,
			(double)r.peakMemBytes / 1048576.0, earnedInt,
			r.inputFile, r.ansFile, r.expectedOutput, r.actualOutput);
		completed++;
		emit progressTick(completed, total);
	}

	// checker 异常 → 剩余点补 SKIP 记录
	if (checkerBroken && task.compare == myd::cfg::CompareMode::Testlib)
	{
		pr.checkerFailed = true;
		QSet<int> done;
		for (const TestCaseResult &r2 : pr.cases) done.insert(r2.index);
		for (const myd::cfg::TestPoint &tp : task.tests)
		{
			if (done.contains(tp.index)) continue;
			TestCaseResult r;
			r.index = tp.index;
			r.inputFile = tp.input;
			r.ansFile = tp.output;
			r.verdict = JudgeVerdict::SKIP;
			r.subtaskId = subtaskOf.value(tp.index, 0);
			r.maxExact = myd::cfg::exactToString(tp.maxScore);
			r.scoreExact = QStringLiteral("0");
			r.earnedVal = myd::cfg::Exact(0);
			r.maxVal = tp.maxScore;
			r.note = QStringLiteral("checker 异常, 跳过");
			pr.cases.append(r);
		}
		compileOut += QString("  %1 [%2] checker 异常, 剩余测试点跳过\n").arg(contestant, task.slug);
	}

	if (m_abortRequested.load())
		pr.aborted = true;

	// 子任务结果 + 题级精确总分
	{
		// 归属: 显式子任务 → 测试点; 隐式 0 → 其余
		QHash<int, QVector<int>> members;
		for (const myd::cfg::Subtask &st : task.subtasks)
			members.insert(st.id, st.testIndexes);
		QVector<int> implicit;
		for (const myd::cfg::TestPoint &tp : task.tests)
			if (!members.contains(tp.index) && subtaskOf.value(tp.index, 0) == 0) implicit.append(tp.index);
		if (!implicit.isEmpty()) members.insert(0, implicit);
		// index → case
		QHash<int, const TestCaseResult *> byIdx;
		for (const TestCaseResult &r2 : pr.cases) byIdx.insert(r2.index, &r2);

		myd::cfg::Exact totalEarned(0);
		QList<int> ids = members.keys();
		std::sort(ids.begin(), ids.end());
		for (int sid : ids)
		{
			SubtaskResult sr;
			sr.id = sid;
			sr.pointIndexes = members.value(sid);
			myd::cfg::Exact maxSum(0), earnedSum(0);
			bool bundled = false, allFull = true;
			if (sid > 0)
				for (const myd::cfg::Subtask &st : task.subtasks)
					if (st.id == sid) { bundled = st.bundled; break; }
			sr.bundled = bundled;
			for (int idx : sr.pointIndexes)
			{
				const TestCaseResult *rc = byIdx.value(idx, nullptr);
				for (const myd::cfg::TestPoint &tp : task.tests)
					if (tp.index == idx) { maxSum = maxSum + tp.maxScore; break; }
				if (!rc) { allFull = false; continue; }
				earnedSum = earnedSum + rc->earnedVal;
				const bool isFull = (rc->verdict == JudgeVerdict::AC);
				if (!isFull || rc->verdict == JudgeVerdict::SKIP) allFull = false;
			}
			sr.maxExact = myd::cfg::exactToString(maxSum);
			// 捆绑: 全点满分才给子任务总分, 否则 0; 非捆绑: 逐点所得之和
			if (bundled)
				earnedSum = allFull ? maxSum : myd::cfg::Exact(0);
			sr.earnedExact = myd::cfg::exactToString(earnedSum);
			pr.subtasks.append(sr);
			totalEarned = totalEarned + earnedSum;
		}
		pr.scoreExact = myd::cfg::exactToString(totalEarned);
		pr.problemEarnedVal = totalEarned;
	}

	// 判定 (首非 AC 口径; 全 AC → AC; 中止 → ABORTED)
	{
		int firstNonAc = JudgeVerdict::OK;
		int acCount = 0;
		for (const TestCaseResult &r2 : pr.cases)
		{
			if (r2.verdict == JudgeVerdict::AC) acCount++;
			else if (firstNonAc == JudgeVerdict::OK) firstNonAc = r2.verdict;
		}
		pr.acCount = acCount;
		pr.totalCount = pr.cases.size();
		pr.verdict = pr.aborted ? JudgeVerdict::ABORTED
			: ((acCount == pr.totalCount && pr.totalCount > 0) ? JudgeVerdict::AC
			   : (firstNonAc == JudgeVerdict::OK ? JudgeVerdict::OK : firstNonAc));
	}
	pr.score = (int)qRound(pr.problemEarnedVal.num * 1.0 / (double)pr.problemEarnedVal.den);
	pr.evenScore = task.evenScore;

	QString head = pr.aborted ? QStringLiteral("已中止") : JudgeVerdict::toString(pr.verdict);
	compileOut += QString("  %1 [%2] %3 得分 %4 / 100 (%5)%6\n")
		.arg(contestant, task.slug, head, pr.scoreExact, pr.comparisonModeName,
			 task.evenScore ? QStringLiteral(" 均分口径") : QString());
	completed++;
	emit problemFinished(contestant, task.slug);
	emit progressTick(completed, total);
}

bool EvaluatorCore::evaluateGroups(const GroupEvalSpec &spec, QString &compileOut)
{
	compileOut.clear();
	m_abortRequested = false;

	QVector<myd::cfg::TaskConfig> tasks;
	QVector<myd::cfg::ContestantEntry> contestants;
	myd::cfg::LimitsSpec contestDefaults;
	QString globalFlags = spec.globalFlags;
	if (globalFlags.isEmpty()) globalFlags = QStringLiteral("-std=c++17 -O2 -Wall");

	// ---------- 配置加载与校验 ----------
	if (!spec.isBatch)
	{
		const myd::cfg::TaskLoad tl = myd::cfg::loadProblemFile(spec.configPath);
		if (!tl.errors.isEmpty())
		{
			for (const myd::cfg::ValidationError &e : tl.errors)
				compileOut += QStringLiteral("配置错误 %1: %2\n").arg(e.field.isEmpty() ? QStringLiteral("(语法)") : e.field, e.message);
			emit batchFinished(false, {}, compileOut, false);
			return false;
		}
		if (tl.unsupportedVersion > 1)
		{
			compileOut += QStringLiteral("配置版本 %1 不受支持 (当前支持 1), 已取消评测\n").arg(tl.unsupportedVersion);
			emit batchFinished(false, {}, compileOut, false);
			return false;
		}
		tasks.append(tl.task);
		compileOut += QStringLiteral("新格式普通项目: %1 (slug %2)\n").arg(QFileInfo(spec.configPath).absolutePath(), tl.task.slug);
	}
	else
	{
		const myd::cfg::ContestLoad cl = myd::cfg::loadContestFile(spec.configPath);
		if (!cl.errors.isEmpty())
		{
			for (const myd::cfg::ValidationError &e : cl.errors)
				compileOut += QStringLiteral("配置错误 %1: %2\n").arg(e.field.isEmpty() ? QStringLiteral("(语法)") : e.field, e.message);
			emit batchFinished(false, {}, compileOut, false);
			return false;
		}
		if (cl.unsupportedVersion > 1)
		{
			compileOut += QStringLiteral("配置版本 %1 不受支持 (当前支持 1), 已取消整场评测\n").arg(cl.unsupportedVersion);
			emit batchFinished(false, {}, compileOut, false);
			return false;
		}
		tasks = cl.contest.tasks;
		contestants = cl.contest.contestants;
		contestDefaults = cl.contest.defaults;
		if (tasks.isEmpty() || contestants.isEmpty())
		{
			compileOut += QStringLiteral("任务清单或选手清单为空, 无法开始评测 (比赛 %1)\n").arg(cl.contest.slug);
			emit batchFinished(false, {}, compileOut, false);
			return false;
		}
		compileOut += QStringLiteral("新格式批量比赛: %1 (选手 %2, 题目 %3)\n")
			.arg(cl.contest.slug).arg(contestants.size()).arg(tasks.size());
		// 名单为评测依据: 磁盘多余目录提示
		const QDir srcRoot(spec.sourceRoot);
		QSet<QString> roster;
		for (const myd::cfg::ContestantEntry &c : contestants) roster.insert(c.slug);
		for (const QString &d : srcRoot.entryList(QDir::Dirs | QDir::NoDotAndDotDot))
			if (!roster.contains(d))
				compileOut += QStringLiteral("提示: 多余选手目录 '%1' 不在名单中, 已忽略\n").arg(d);
	}

	// ---------- 分值归一 (精确) ----------
	for (myd::cfg::TaskConfig &t : tasks)
	{
		QVector<myd::cfg::ValidationError> se;
		myd::cfg::setupTaskScores(t, se);
		if (!se.isEmpty())
		{
			for (const myd::cfg::ValidationError &e : se)
				compileOut += QStringLiteral("题目 %1 配置错误 %2: %3\n").arg(t.slug, e.field, e.message);
			compileOut += QStringLiteral("评测已取消\n");
			emit batchFinished(false, {}, compileOut, false);
			return false;
		}
		const QString note = myd::cfg::scoreNormNote(t);
		if (!note.isEmpty())
			compileOut += QStringLiteral("题目 %1: %2\n").arg(t.slug, note);
	}

	// ---------- checker 预编译 (批: 跨选手复用) ----------
	QHash<QString, QString> checkerMap;
	QString testlibDir = spec.testlibDir;
	for (const myd::cfg::TaskConfig &t : tasks)
	{
		if (t.compare != myd::cfg::CompareMode::Testlib) continue;
		const QString chkDir = spec.isBatch ? (spec.projectDir + "/data/" + t.slug) : spec.projectDir;
		const QString chkSrc = chkDir + "/" + t.checker.source;
		if (!QFileInfo::exists(chkSrc))
		{
			checkerMap.insert(t.slug, QStringLiteral("(missing)"));
			compileOut += QStringLiteral("checker 缺失: %1 (题目 %2 将取消)\n").arg(chkSrc, t.slug);
			continue;
		}
		const QString flags = t.checker.flags;
		const QString exeBase = QStringLiteral("checker_%1").arg(t.slug);
		QString co;
		QStringList extraArgs;
		if (!testlibDir.isEmpty()) extraArgs << QStringLiteral("-I") << testlibDir;
		if (!compilePure(chkSrc, flags, co, exeBase, true, extraArgs))
		{
			checkerMap.insert(t.slug, QStringLiteral("(compile failed)"));
			compileOut += QStringLiteral("checker 编译失败 (%1):\n%2").arg(t.slug, co);
			continue;
		}
		checkerMap.insert(t.slug, m_testDir + exeBase + ".exe");
		compileOut += QStringLiteral("checker 就绪: %1\n").arg(t.slug);
	}

	// ---------- 选手列表 ----------
	QVector<BatchContestantResult> results;
	int totalTasks = 0;
	if (spec.isBatch)
	{
		for (const myd::cfg::ContestantEntry &c : contestants)
		{
			BatchContestantResult cr;
			cr.name = c.slug;
			cr.dirPath = spec.sourceRoot + "/" + c.slug;
			cr.found = QDir(cr.dirPath).exists();
			cr.problems.resize(tasks.size());
			for (int i = 0; i < tasks.size(); ++i) cr.problems[i].problemName = tasks[i].slug;
			results.append(cr);
		}
		totalTasks = results.size() * tasks.size();
	}
	else
	{
		BatchContestantResult cr;
		cr.name = QStringLiteral("Single");
		cr.dirPath = spec.projectDir;
		cr.found = true;
		cr.problems.resize(1);
		cr.problems[0].problemName = tasks[0].slug;
		results.append(cr);
		totalTasks = 1;
	}

	myd::cfg::ResolvedLimits global;
	global.timeMs = spec.globalOjLimitMs;
	global.memMB = spec.globalMemMB;
	global.flags = globalFlags;

	compileOut += QStringLiteral("\n评测开始: %1 选手 × %2 题\n\n").arg(results.size()).arg(tasks.size());
	int completed = 0;
	bool aborted = false;

	for (int ci = 0; ci < results.size(); ++ci)
	{
		BatchContestantResult &cr = results[ci];
		if (!cr.found)
		{
			compileOut += QStringLiteral("选手目录缺失: %1 (记缺失并继续)\n").arg(cr.name);
			for (BatchProblemResult &bp : cr.problems) bp.srcFound = false;
			completed += tasks.size();
			emit progressTick(completed, totalTasks);
			continue;
		}
		for (int ti = 0; ti < tasks.size(); ++ti)
		{
			if (m_abortRequested.load()) { aborted = true; }
			if (aborted)
			{
				// 剩余选手×题: 标记未评 (中止)
				BatchProblemResult &bp = cr.problems[ti];
				bp.problemName = tasks[ti].slug;
				bp.aborted = true;
				bp.verdict = JudgeVerdict::ABORTED;
				bp.comparisonModeName = myd::cfg::compareModeToString(tasks[ti].compare);
				continue;
			}
			runGroupTask(spec, tasks[ti], contestDefaults, global, checkerMap, testlibDir,
						 cr.dirPath, cr.name, cr, cr.problems[ti], compileOut, completed, totalTasks);
			if (m_abortRequested.load()) aborted = true;
		}
	}

	compileOut += aborted
		? QStringLiteral("\n============ 评测已中止 (部分结果已保存) ============\n")
		: QStringLiteral("\n============ 评测结束 ============\n");
	emit batchFinished(!aborted, results, compileOut, aborted);
	return !aborted;
}
