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
		const QString local = dataRoot + "evaluator_work_" + suffix;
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
		const QString local = QCoreApplication::applicationDirPath() + "/evaluator_work_" + suffix;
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
		const QString appData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/evaluator_work_" + suffix;
		if (QDir().mkpath(appData)) return appData + "/";
	}
	const QString tmp = QDir::tempPath() + "/evaluator_fallback/"; QDir().mkpath(tmp); return tmp;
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
	if (!base.exists()) { compileOut = "错误: 主目录不存在。\n"; emit batchFinished(false, {}, compileOut); return false; }
	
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
				emit batchFinished(false, contestants, compileOut);
				return false;
			}
		}
	}

	compileOut += "\n==================== 批量评测结束 ====================\n";
	emit batchFinished(true, contestants, compileOut);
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
	if (conflictDetected) { emit batchFinished(false, {cr}, compileOut); return false; }
	compileOut += "\n==================== 单文件评测结束 ====================\n";
	
	QVector<BatchContestantResult> contestants; contestants.append(cr);
	emit batchFinished(true, contestants, compileOut);
	return true;
}
