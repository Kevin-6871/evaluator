#include "record.hpp"
#include "paths.hpp"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QStandardPaths>
#include <QDateTime>
#include <QRandomGenerator>
#include <QProcess>
#include <QCoreApplication>
#include <QSaveFile>
#include <cstring>
#include <algorithm>
#ifdef Q_OS_WIN
#include <windows.h>
#include <psapi.h>
#endif

namespace myd
{
namespace record
{

namespace
{
	// 6 位随机数 (记录目录后缀, 避免同名覆盖)
	QString sixDigitRand()
	{
		return QString::number(QRandomGenerator::global()->bounded(100000, 1000000), 10).right(6);
	}

	// 生成 batch_<yyyyMMdd_hhmmss> 形式的批量测试名
	QString batchTestName()
	{
		return QStringLiteral("batch_") + QDateTime::currentDateTime().toString("yyyyMMdd_hhmmss");
	}

	// 数据根 -> testresult/ 根
	QString testresultRootImpl()
	{
		QString root;
		const QString dataRoot = myd::writableDataRoot();
		if (!dataRoot.isEmpty())
			root = dataRoot;
		else if (QCoreApplication::instance())
			root = QCoreApplication::applicationDirPath() + "/";
		else
			root = QDir::currentPath() + "/";
		const QString tr = root + "testresult/";
		QDir().mkpath(tr);
		return tr;
	}

	// io/ 下测试点文件前缀: <题名>-<序号> (批量模式套一层选手名)
	QString ioCaseStem(const RecordMeta &meta, const QString &contestant, const QString &problem, int idx)
	{
		QString base;
		if (meta.mode == Mode::Batch)
			base = contestant + "/" + problem + "-" + QString::number(idx);
		else
			base = problem + "-" + QString::number(idx);
		return base;
	}

	// 截断长文本 (detail.json 内嵌 compileOut/wrapperOut 用), 超限加 "…(见 detail.log)"
	QString truncateForJson(const QString &s, int maxBytes = 5120)
	{
		if (s.size() <= maxBytes)
			return s;
		return QString(s.left(maxBytes)) + QString(QStringLiteral("…(见 detail.log)"));
	}

	// 字符串判定 -> 数值判定 (loadDetail 反序列化用)
	int verdictFromStr(const QString &s)
	{
		if (s == "AC")
			return JudgeVerdict::AC;
		if (s == "WA")
			return JudgeVerdict::WA;
		if (s == "TLE-CPU")
			return JudgeVerdict::TLE_CPU;
		if (s == "TLE-WALL")
			return JudgeVerdict::TLE_WALL;
		if (s == "MLE")
			return JudgeVerdict::MLE;
		if (s == "RE")
			return JudgeVerdict::RUN_ERR;
		if (s == "CE")
			return JudgeVerdict::CE;
		return JudgeVerdict::OK;
	}
} // namespace

// ==================== Session ====================
// 双日志 (base.log/detail.log) 由 GUI 线程独占写 (见 MicaWindow::appendBriefOutput/appendFullLog),
// Session 只提供 baseLogPath()/detailLogPath() 路径, 不持有日志句柄。

Session::~Session() {}

Session begin(Mode mode, const QString &testNameIn, const QString &sourceDirToCopy, const QStringList &contestantNames,
			  const QString &compileCmd, double speedFactor, bool jobSupported, const QString &flags)
{
	Session s;
	s.m_meta.mode = mode;
	const QString testName = (mode == Mode::Batch) ? batchTestName() : (testNameIn.isEmpty() ? QStringLiteral("single") : testNameIn);
	s.m_meta.testName = testName;
	s.m_meta.contestantNames = contestantNames;
	s.m_meta.compileCmd = compileCmd;
	s.m_meta.speedFactor = speedFactor;
	s.m_meta.jobSupported = jobSupported;
	s.m_meta.startTime = QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss");

	const QString root = testresultRoot();
	const QString dirName = testName + "-" + sixDigitRand();
	s.m_root = root + dirName + "/";
	s.m_meta.dir = s.m_root;

	// 基础子目录
	QDir().mkpath(s.m_root + "io/");
	if (mode == Mode::Batch)
	{
		// 选手目录逐个拷 (由 copyContestantSource 补充), 这里先占位
	}
	else
	{
		// 普通模式: 整拷源文件所在目录 -> src/
		if (!sourceDirToCopy.isEmpty())
		{
			QDir().mkpath(s.m_root + "src/");
			QDir sd(sourceDirToCopy);
			if (sd.exists())
			{
				const QStringList files = sd.entryList(QDir::Files | QDir::NoDotAndDotDot);
				for (const QString &fn : files)
				{
					const QFileInfo fi(sd.absoluteFilePath(fn));
					// 只拷源相关 (跳过 .exe/.o/.in/.out 产物, 保留 .cpp/.h/.c/.cc 及同目录数据)
					if (fi.suffix().toLower() == "exe" || fi.suffix().toLower() == "o")
						continue;
					QFile::copy(fi.absoluteFilePath(), s.m_root + "src/" + fn);
				}
			}
		}
	}

	// 预建 info.json (finish 时覆写完整字段)
	{
		QJsonObject o;
		o["mode"] = (mode == Mode::Batch) ? "batch" : "single";
		o["testName"] = testName;
		o["startTime"] = s.m_meta.startTime;
		o["compileCmd"] = compileCmd + " " + flags;
		o["speedFactor"] = speedFactor;
		o["jobSupported"] = jobSupported;
		QJsonArray carr;
		for (const QString &c : contestantNames)
			carr.append(c);
		o["contestants"] = carr;
		QFile f(s.m_root + "info.json");
		if (f.open(QIODevice::WriteOnly | QIODevice::Text))
		{
			f.write(QJsonDocument(o).toJson(QJsonDocument::Compact));
			f.close();
		}
	}

	return s;
}

void copyContestantSource(Session &s, const QString &contestant, const QString &contestantDir)
{
	QDir().mkpath(s.m_root + "src/" + contestant + "/");
	QDir cd(contestantDir);
	if (!cd.exists())
		return;
	const QStringList files = cd.entryList(QDir::Files | QDir::NoDotAndDotDot);
	for (const QString &fn : files)
	{
		const QFileInfo fi(cd.absoluteFilePath(fn));
		if (fi.suffix().toLower() == "exe" || fi.suffix().toLower() == "o")
			continue;
		QFile::copy(fi.absoluteFilePath(), s.m_root + "src/" + contestant + "/" + fn);
	}
}

void Session::writeCase(const QString &contestant, const QString &problem, const RecordCaseMeta &cm,
						const QString &inputText, const QString &expectedText, const QString &actualText)
{
	const QString stem = ioCaseStem(m_meta, contestant, problem, cm.idx);
	const QString ioDir = m_root + "io/" + (m_meta.mode == Mode::Batch ? contestant + "/" : QString());
	QDir().mkpath(ioDir);
	const QString expInPath = ioDir + stem + ".expected.in";
	const QString expOutPath = ioDir + stem + ".expected.out";
	const QString actOutPath = ioDir + stem + ".actual.out";
	const QString caseJsonPath = ioDir + stem + ".case.json";
	const QString caseMdPath = ioDir + stem + ".case.md";

	// 预期输入 (若有, 从 case 已拷到工作目录的 <problem>.in 读取; 此处直接用 expectedText 对应的输入)
	// inputText=预期输入全文, expectedText=预期输出全文, actualText=实际输出全文 (均已 trimmed)
	{
		// 预期输入
		QFile i(expInPath);
		if (i.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate))
		{
			i.write(inputText.toUtf8());
			i.close();
		}
		// 预期输出
		QFile f(expOutPath);
		if (f.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate))
		{
			f.write(expectedText.toUtf8());
			f.close();
		}
		// 实际输出
		QFile a(actOutPath);
		if (a.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate))
		{
			a.write(actualText.toUtf8());
			a.close();
		}
	}

	// case.json (该测试点分值 + 所在 task + 判定/用时)
	{
		QJsonObject o;
		o["idx"] = cm.idx;
		o["problem"] = problem;
		o["contestant"] = (m_meta.mode == Mode::Batch) ? contestant : QStringLiteral("Single");
		o["verdict"] = JudgeVerdict::toString(cm.verdict);
		o["cpuMs"] = cm.cpuMs;
		o["ojMs"] = cm.ojMs;
		o["wallMs"] = cm.wallMs;
		o["memMB"] = cm.memMB;
		o["score"] = cm.score;
		o["weight"] = cm.weight;
		o["multiplier"] = cm.multiplier;
		o["inputFile"] = cm.inputFile;
		// 新格式字段 (P0)
		if (!cm.scoreExact.isEmpty()) o["scoreExact"] = cm.scoreExact;
		if (!cm.maxExact.isEmpty()) o["maxExact"] = cm.maxExact;
		if (!cm.partialFraction.isEmpty()) o["partialFraction"] = cm.partialFraction;
		if (cm.subtaskId > 0) o["subtask"] = cm.subtaskId;
		if (!cm.note.isEmpty()) o["note"] = cm.note;
		o["expectedPath"] = (m_meta.mode == Mode::Batch) ? (QStringLiteral("io/") + contestant + "/" + stem + ".expected.out") : (QStringLiteral("io/") + stem + ".expected.out");
		o["actualPath"] = (m_meta.mode == Mode::Batch) ? (QStringLiteral("io/") + contestant + "/" + stem + ".actual.out") : (QStringLiteral("io/") + stem + ".actual.out");
		QFile f(caseJsonPath);
		if (f.open(QIODevice::WriteOnly | QIODevice::Text))
		{
			f.write(QJsonDocument(o).toJson(QJsonDocument::Indented));
			f.close();
		}
	}

	// case.md (该测试点分值 + 所在 task, 人类可读)
	{
		QString md = QString("# 测试点 %1 — %2\n\n").arg(problem).arg(cm.idx);
		md += QString("- 选手: %1\n").arg(m_meta.mode == Mode::Batch ? contestant : QStringLiteral("Single"));
		md += QString("- 输入文件: %1\n").arg(cm.inputFile);
		md += QString("- 判定: %1\n").arg(JudgeVerdict::toString(cm.verdict));
		md += QString("- 分值: %1 (倍率 %2, 权重 %3)\n").arg(cm.score).arg(cm.multiplier).arg(cm.weight);
		if (!cm.scoreExact.isEmpty())
			md += QString("- 精确分: %1 / 满分 %2\n").arg(cm.scoreExact, cm.maxExact.isEmpty() ? QStringLiteral("?") : cm.maxExact);
		if (!cm.partialFraction.isEmpty())
			md += QString("- checker 部分分率: %1\n").arg(cm.partialFraction);
		if (!cm.note.isEmpty())
			md += QString("- 说明: %1\n").arg(cm.note);
		md += QString("- CPU: %1 ms | OJ: %2 ms | 墙钟: %3 ms | 内存: %4 MB\n\n")
			   .arg(cm.cpuMs, 0, 'f', 1).arg(cm.ojMs, 0, 'f', 1).arg(cm.wallMs, 0, 'f', 1).arg(cm.memMB, 0, 'f', 1);
		md += QStringLiteral("## 预期输出\n\n");
		if (expectedText.isEmpty())
			md += QStringLiteral("(缺)\n");
		else
			md += "```\n" + expectedText + (expectedText.endsWith("\n") ? QString() : "\n") + "```\n\n";
		md += QStringLiteral("## 实际输出\n\n");
		if (actualText.isEmpty())
			md += QStringLiteral("(无输出)\n");
		else
			md += "```\n" + actualText + (actualText.endsWith("\n") ? QString() : "\n") + "```\n";
		QFile f(caseMdPath);
		if (f.open(QIODevice::WriteOnly | QIODevice::Text))
		{
			f.write(md.toUtf8());
			f.close();
		}
	}

	// 记录到 m_cases (finish 写 detail.json 用)
	RecordCaseMeta copy = cm;
	copy.expectedPath = (m_meta.mode == Mode::Batch) ? (QStringLiteral("io/") + contestant + "/" + stem + ".expected.out") : (QStringLiteral("io/") + stem + ".expected.out");
	copy.actualPath = (m_meta.mode == Mode::Batch) ? (QStringLiteral("io/") + contestant + "/" + stem + ".actual.out") : (QStringLiteral("io/") + stem + ".actual.out");
	copy.caseJsonPath = (m_meta.mode == Mode::Batch) ? (QStringLiteral("io/") + contestant + "/" + stem + ".case.json") : (QStringLiteral("io/") + stem + ".case.json");
	copy.caseMdPath = (m_meta.mode == Mode::Batch) ? (QStringLiteral("io/") + contestant + "/" + stem + ".case.md") : (QStringLiteral("io/") + stem + ".case.md");
	m_cases.append(copy);
	m_caseOwners.append(contestant + "/" + problem);
}
void finish(Session &s, const QVector<BatchContestantResult> &results, const QString &compileOut, const QString &wrapperOut)
{
	RecordMeta meta = s.meta(); // 拷贝一份, 便于按 results 修正 scoreMode/compileOk 后落定

	// 得分口径: 任一题目为加权 (有显式 *倍率(>1)/@权重(>0)) 则整场按加权, 否则均分
	bool anyWeighted = false;
	// 编译是否成功: 无题目处于 CE 且 (批量) 所有选手目录存在
	bool compileOk = true;
	for (const BatchContestantResult &cr : results)
	{
		if (!cr.found) { compileOk = false; continue; }
		for (const BatchProblemResult &pr : cr.problems)
		{
			if (pr.verdict == JudgeVerdict::CE) compileOk = false;
			if (!pr.evenScore) anyWeighted = true;
		}
	}
	meta.scoreMode = anyWeighted ? ScoreMode::Weighted : ScoreMode::Even;
	meta.compileOk = compileOk;

	// detail.json: case 正文不内嵌, 只引用 io/ 路径; compileOut/wrapperOut 内嵌 (超长截断)
	{
		QJsonObject o;
		o["mode"] = (meta.mode == Mode::Batch) ? "batch" : "single";
		o["testName"] = meta.testName;
		o["startTime"] = meta.startTime;
		o["compileCmd"] = meta.compileCmd;
		o["speedFactor"] = meta.speedFactor;
		o["jobSupported"] = meta.jobSupported;
		o["scoreMode"] = (meta.scoreMode == ScoreMode::Weighted) ? "weighted" : "even";
		o["compileOut"] = truncateForJson(compileOut);
		o["wrapperOut"] = truncateForJson(wrapperOut);
		// 新格式: 中止状态 + 配置路径 (旧格式留空)
		if (!meta.status.isEmpty()) o["status"] = meta.status;
		if (!meta.configPath.isEmpty()) o["configPath"] = meta.configPath;

		QJsonArray contestantsArr;
		for (const BatchContestantResult &cr : results)
		{
			QJsonObject cobj;
			cobj["name"] = cr.name;
			cobj["found"] = cr.found;
			QJsonArray probs;
			for (const BatchProblemResult &pr : cr.problems)
			{
				QJsonObject pobj;
				pobj["problem"] = pr.problemName;
				pobj["srcFound"] = pr.srcFound;
				pobj["verdict"] = JudgeVerdict::toString(pr.verdict);
				pobj["acCount"] = pr.acCount;
				pobj["totalCount"] = pr.totalCount;
				pobj["score"] = pr.score;
				if (!pr.scoreExact.isEmpty()) pobj["scoreExact"] = pr.scoreExact;
				if (!pr.comparisonModeName.isEmpty()) pobj["comparisonMode"] = pr.comparisonModeName;
				if (pr.aborted) pobj["aborted"] = true;
				if (pr.checkerFailed) pobj["checkerFailed"] = true;
				if (!pr.subtasks.isEmpty())
				{
					QJsonArray subs;
					for (const SubtaskResult &st : pr.subtasks)
					{
						QJsonObject sj;
						sj["id"] = st.id;
						sj["bundled"] = st.bundled;
						sj["earnedExact"] = st.earnedExact;
						sj["maxExact"] = st.maxExact;
						QJsonArray pts;
						for (int idx : st.pointIndexes) pts.append(idx);
						sj["points"] = pts;
						subs.append(sj);
					}
					pobj["subtasks"] = subs;
				}
				pobj["scoreMode"] = (meta.scoreMode == ScoreMode::Weighted) ? "weighted" : "even";
				pobj["totalWeightedScore"] = pr.totalWeightedScore;
				pobj["rawScoreSum"] = pr.rawScoreSum;
				QJsonArray casesArr;
				for (const TestCaseResult &tc : pr.cases)
				{
					QJsonObject tj;
					const QString stem = ioCaseStem(meta, cr.name, pr.problemName, tc.index);
					tj["idx"] = tc.index;
					tj["verdict"] = JudgeVerdict::toString(tc.verdict);
					tj["cpuMs"] = tc.cpuTimeMs;
					tj["ojMs"] = tc.ojTimeMs;
					tj["wallMs"] = tc.wallTimeMs;
					tj["memMB"] = tc.peakMemBytes / 1048576.0;
					tj["score"] = tc.score;
					tj["weight"] = tc.weight;
					tj["multiplier"] = tc.multiplier;
					tj["inputFile"] = tc.inputFile;
					if (!tc.scoreExact.isEmpty()) tj["scoreExact"] = tc.scoreExact;
					if (!tc.maxExact.isEmpty()) tj["maxExact"] = tc.maxExact;
					if (!tc.partialFraction.isEmpty()) tj["partialFraction"] = tc.partialFraction;
					if (tc.subtaskId > 0) tj["subtask"] = tc.subtaskId;
					if (!tc.note.isEmpty()) tj["note"] = tc.note;
					// 引用 io/ 相对路径, 不内嵌正文
					const QString ioRel = (meta.mode == Mode::Batch) ? (QStringLiteral("io/") + cr.name + "/" + stem) : (QStringLiteral("io/") + stem);
					tj["expectedPath"] = ioRel + ".expected.out";
					tj["actualPath"] = ioRel + ".actual.out";
					casesArr.append(tj);
				}
				pobj["cases"] = casesArr;
				probs.append(pobj);
			}
			cobj["problems"] = probs;
			contestantsArr.append(cobj);
		}
		o["contestants"] = contestantsArr;

		QFile f(s.m_root + "detail.json");
		if (f.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
			f.write(QJsonDocument(o).toJson(QJsonDocument::Indented));
			f.close();
		} else {
			QString errMsg = QString(" [finish failed] detail.json open error: %1\n").arg(f.errorString());
			QFile df(s.m_root + "detail.log");
			if (df.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
				QTextStream ts(&df);
				ts << QDateTime::currentDateTime().toString("HH:mm:ss.zzz") << errMsg;
				df.close();
			} else {
				QFile bf(s.m_root + "base.log");
				if (bf.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
					QTextStream ts(&bf);
					ts << QDateTime::currentDateTime().toString("HH:mm:ss.zzz") << errMsg;
					bf.close();
				}
			}
		}
	}

	// ranking.md (批量模式: 排名简表, 头部)
	if (meta.mode == Mode::Batch)
	{
		// 每题得分求和, 排名
		struct Row { QString name; int total; int totalCases; int acCases; };
	 QVector<Row> rows;
		for (const BatchContestantResult &cr : results)
		{
			Row r; r.name = cr.name; r.total = 0; r.totalCases = 0; r.acCases = 0;
			for (const BatchProblemResult &pr : cr.problems)
			{
				r.totalCases += pr.totalCount;
				r.acCases += pr.acCount;
				if (!pr.scoreError && pr.srcFound)
					r.total += pr.score;
			}
			rows.append(r);
		}
		std::sort(rows.begin(), rows.end(), [](const Row &a, const Row &b) {
			if (a.total != b.total) return a.total > b.total;
			if (a.acCases != b.acCases) return a.acCases > b.acCases;
			return a.name < b.name;
		});
		QString md = QString("# 排名简表\n\n");
		md += QString("| 排名 | 选手 | 总分 | 通过测试点 |\n");
		md += QString("| --- | --- | --- | --- |\n");
		for (int i = 0; i < (int)rows.size(); ++i)
		{
			const Row &r = rows[i];
			md += QString("| %1 | %2 | %3 | %4/%5 |\n").arg(i + 1).arg(r.name).arg(r.total).arg(r.acCases).arg(r.totalCases);
		}
		if (meta.scoreMode == ScoreMode::Even)
			md += QString("\n> 得分口径: 均分 (每测试点 = 100/测试点数)\n");
		else
			md += QString("\n> 得分口径: 加权 (倍率/权重)\n");
		QFile f(s.m_root + "ranking.md");
		if (f.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate))
		{
			f.write(md.toUtf8());
			f.close();
		}
	}

	// info.md / info.json 完整落定
	{
		QJsonObject o;
		o["mode"] = (meta.mode == Mode::Batch) ? "batch" : "single";
		o["testName"] = meta.testName;
		o["startTime"] = meta.startTime;
		o["finishTime"] = QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss");
		o["compileCmd"] = meta.compileCmd;
		o["compileOk"] = meta.compileOk;
		o["speedFactor"] = meta.speedFactor;
		o["jobSupported"] = meta.jobSupported;
		o["scoreMode"] = (meta.scoreMode == ScoreMode::Weighted) ? "weighted" : "even";
		if (!meta.status.isEmpty()) o["status"] = meta.status;
		if (!meta.configPath.isEmpty()) o["configPath"] = meta.configPath;
		QJsonArray carr;
		for (const QString &c : meta.contestantNames)
			carr.append(c);
		o["contestants"] = carr;
		// 每题最终得分 (普通模式即该题)
		QJsonArray resArr;
		for (const BatchContestantResult &cr : results)
		{
			QJsonObject cj;
			cj["name"] = cr.name;
			QJsonArray pl;
			for (const BatchProblemResult &pr : cr.problems)
			{
				QJsonObject pj;
				pj["problem"] = pr.problemName;
				pj["verdict"] = JudgeVerdict::toString(pr.verdict);
				pj["score"] = pr.score;
				pj["acCount"] = pr.acCount;
				pj["totalCount"] = pr.totalCount;
				pl.append(pj);
			}
			cj["problems"] = pl;
			resArr.append(cj);
		}
		o["results"] = resArr;
		QFile f(s.m_root + "info.json");
		if (f.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate))
		{
			f.write(QJsonDocument(o).toJson(QJsonDocument::Indented));
			f.close();
		}

		// info.md (人类可读)
		QString md = QString("# 评测记录信息\n\n");
		md += QString("- 测试名: %1\n").arg(meta.testName);
		md += QString("- 模式: %1\n").arg(meta.mode == Mode::Batch ? "批量/详细" : "普通");
		md += QString("- 开始时间: %1\n").arg(meta.startTime);
		md += QString("- 结束时间: %1\n").arg(QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss"));
		md += QString("- 编译命令: %1 %2\n").arg(meta.compileCmd).arg(meta.compileCmd.isEmpty() ? QString() : QString());
		md += QString("- 编译: %1\n").arg(meta.compileOk ? "成功" : "失败/未记录");
		md += QString("- 速度因子: %1\n").arg(meta.speedFactor, 0, 'f', 4);
		md += QString("- Job 对象: %1\n").arg(meta.jobSupported ? "可用" : "不可用 (降级)");
		md += QString("- 得分口径: %1\n\n").arg(meta.scoreMode == ScoreMode::Weighted ? "加权 (倍率/权重)" : "均分 (100/测试点数)");
		md += QStringLiteral("## 选手\n\n");
		for (const BatchContestantResult &cr : results)
		{
			md += QString("### %1\n\n").arg(cr.name);
			if (!cr.found)
			{
				md += QStringLiteral("目录不存在\n\n");
				continue;
			}
			for (const BatchProblemResult &pr : cr.problems)
			{
				md += QString("- %1: %2 (得分 %3, 通过 %4/%5)\n").arg(pr.problemName).arg(JudgeVerdict::toString(pr.verdict)).arg(pr.score).arg(pr.acCount).arg(pr.totalCount);
			}
			md += "\n";
		}
		QFile imd(s.m_root + "info.md");
		if (imd.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate))
		{
			imd.write(md.toUtf8());
			imd.close();
		}
	}

	// detail.md (评测详情: 表 + 可能报错)
	{
		QString md = QString("# 评测详情\n\n");
		md += QString("- 测试名: %1 · 口径: %2\n\n").arg(meta.testName).arg(meta.scoreMode == ScoreMode::Weighted ? "加权" : "均分");
		if (!compileOut.trimmed().isEmpty())
		{
			md += QStringLiteral("## 编译/运行日志\n\n");
			md += "```\n" + compileOut.trimmed() + "\n```\n\n";
		}
		if (!wrapperOut.trimmed().isEmpty())
		{
			md += QStringLiteral("## Wrapper 日志\n\n");
			md += "```\n" + wrapperOut.trimmed() + "\n```\n\n";
		}
		if (meta.jobSupported == false)
		{
			md += QString("> 提示: 当前环境 Job 对象不可用, TLE-CPU/MLE 峰值为近似值 (GetProcessMemoryInfo)。\n\n");
		}
		for (const BatchContestantResult &cr : results)
		{
			md += QString("## 选手: %1\n\n").arg(cr.name);
			if (!cr.found)
			{
				md += QStringLiteral("目录不存在\n\n");
				continue;
			}
			for (const BatchProblemResult &pr : cr.problems)
			{
				md += QString("### %1 — %2 (得分 %3)\n\n").arg(pr.problemName).arg(JudgeVerdict::toString(pr.verdict)).arg(pr.score);
				if (pr.cases.isEmpty())
				{
					md += QStringLiteral("无测试样例\n\n");
					continue;
				}
				md += QStringLiteral("| 测试点 | 输入 | CPU(ms) | OJ(ms) | 墙钟(ms) | 内存(MB) | 状态 | 得分 |\n");
				md += QStringLiteral("| --- | --- | --- | --- | --- | --- | --- | --- |\n");
				for (const TestCaseResult &tc : pr.cases)
				{
					md += QString("| %1 | %2 | %3 | %4 | %5 | %6 | %7 | %8 |\n")
						   .arg(tc.index).arg(tc.inputFile).arg(tc.cpuTimeMs, 0, 'f', 1).arg(tc.ojTimeMs, 0, 'f', 1).arg(tc.wallTimeMs, 0, 'f', 1).arg(tc.peakMemBytes / 1048576.0, 0, 'f', 1).arg(JudgeVerdict::toString(tc.verdict)).arg(tc.score);
				}
				md += "\n";
			}
		}
		QFile f(s.m_root + "detail.md");
		if (f.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate))
		{
			f.write(md.toUtf8());
			f.close();
		}
	}

	// 双日志的"记录结束"行由 GUI 线程在收尾 worker 完成后统一写 (保持日志单写者),
	// 本函数只落定数据文件 (detail.json / ranking.md / info.* / detail.md)。
}

#ifdef Q_OS_WIN
	// 动态加载 zstd (D1): MSVC 侧无导入库, MinGW 侧 Qt 目录已含 DLL。
	// 缺失时 compressToZstd 返回空串 (不压缩, 保留原目录)。
	struct ZstdLoader
	{
		HMODULE h = nullptr;
		using ZSTD_compressBound_fn = size_t (*)(size_t);
		using ZSTD_compress_fn = size_t (*)(void *dst, size_t dstCap, const void *src, size_t srcSize, int level);
		using ZSTD_decompress_fn = size_t (*)(void *dst, size_t dstCap, const void *src, size_t srcSize);
		ZSTD_compressBound_fn bound = nullptr;
		ZSTD_compress_fn compress = nullptr;
		ZSTD_decompress_fn decompress = nullptr;
		bool load()
		{
			// 搜索顺序: 应用目录 -> PATH -> %LOCALAPPDATA%\<appId>\bin -> 系统
			const QStringList cand = [this]() {
				QStringList l;
				if (QCoreApplication::instance())
					l << QCoreApplication::applicationDirPath() + "/libzstd.dll";
				l << QDir::currentPath() + "/libzstd.dll"; // 用户可能在任意目录下双击运行，DLL 可能在当前目录
				l << QStringLiteral("libzstd.dll"); // 交给 LoadLibrary 默认搜索 (PATH/系统)
				const QString local = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/libzstd.dll";
				l << local;
				return l;
			}();
			for (const QString &c : cand)
			{
				h = LoadLibraryW(reinterpret_cast<const wchar_t *>(c.utf16()));
				if (h)
				{
					bound = reinterpret_cast<ZSTD_compressBound_fn>(GetProcAddress(h, "ZSTD_compressBound"));
					compress = reinterpret_cast<ZSTD_compress_fn>(GetProcAddress(h, "ZSTD_compress"));
					decompress = reinterpret_cast<ZSTD_decompress_fn>(GetProcAddress(h, "ZSTD_decompress"));
					if (bound && compress)
						return true;
					FreeLibrary(h);
					h = nullptr;
				}
			}
			return false;
		}
	};

	QString compressToZstd(Session &s)
	{
		const QString dir = s.root(); // 形如 <数据根>/testresult/<testName>-<rand>/ (注意行尾勿加反斜杠, 否则 // 注释吞掉下一行)
		const QString base = dir.left(dir.size() - 1); // 去掉结尾 /
		const QString zstdPath = base + ".zstd";
	// Binary 4-byte int32 writer (must match openArchive's binary read)
	auto appendI32 = [](QByteArray &b, qint32 v)
	{
		QByteArray chunk(4, Qt::Uninitialized);
		memcpy(chunk.data(), &v, 4);
		b.append(chunk);
	};


		// 收集目录内全部文件 (相对路径), 排除 .zstd 与 result.html (D3)
		QStringList relPaths;
		{
			QDir d(dir);
			const QFileInfoList entries = d.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
			QList<QString> toVisit;
			for (const QFileInfo &e : entries)
			{
				const QString rel = e.fileName();
				if (e.isDir())
					toVisit.append(rel + "/");
				else
				{
					if (e.fileName().endsWith(".zstd"))
						continue;
					// result.html 不进 .zstd (D3), 但保留在目录内
					if (e.fileName() == "result.html")
						continue;
					relPaths.append(rel);
				}
			}
			// 递归收集子目录文件
			for (const QString &subdirRel : toVisit)
			{
				QDir sd(dir + subdirRel.left(subdirRel.size() - 1));
				const QFileInfoList subFiles = sd.entryInfoList(QDir::Files, QDir::Name);
				for (const QFileInfo &sf : subFiles)
					relPaths.append(subdirRel + sf.fileName());
			}
		}

		ZstdLoader z;
		if (!z.load())
			return QString(); // 缺 DLL: 不压缩, 保留原目录

		// 关键数据文件缺失说明 finish() 未落定 (detail.json 未写), 不应压缩进 .zstd;
		// 保留原目录供排查, 避免产生"只有日志无详情"的损坏归档。
		if (!QFileInfo::exists(dir + "detail.json"))
			return QString();

		// 打包: 标准 zstd 流 (每文件: 相对路径 + 大小 + 内容), 无自定义头

		QByteArray stream;
		for (const QString &rel : relPaths)
		{
			QFile f(dir + rel);
			if (!f.open(QIODevice::ReadOnly))
				continue;
			const QByteArray data = f.readAll();
			f.close();
			const QByteArray relBa = rel.toUtf8();
			appendI32(stream, relBa.size());
			stream += relBa;
			appendI32(stream, data.size());
			stream += data;
		}

		const size_t bound = z.bound(stream.size());
		QByteArray comp((int)bound, '\0');
		const size_t n = z.compress(comp.data(), comp.size(), stream.constData(), stream.size(), 3);
		if (n == 0 || n > (size_t)comp.size())
			return QString(); // 压缩失败, 保留原目录
		comp = comp.left((int)n);

		// 写 .zstd = 标准 zstd 流 (压缩后直接写入, 无自定义头)
		QFile outF(zstdPath);
		if (!outF.open(QIODevice::WriteOnly | QIODevice::Truncate))
			return QString();
		outF.write(comp);
		outF.close();

		// 成功: 删除未压缩目录; 若导出过 result.html (不进 .zstd), 保留为 .zstd 并排同级文件
		const QString resultHtml = dir + "result.html";
		if (QFileInfo::exists(resultHtml))
		{
			// <base>.zstd 的 <base>.result.html 并排保留 (供存档管理"打开报告")
			const QString keepPath = base + ".result.html";
			QFile::remove(keepPath); // 先清旧, 再拷 (QFile::copy 不覆盖已存在文件)
			QFile::copy(resultHtml, keepPath);
		}
		QDir(dir).removeRecursively();
		return zstdPath;
	}

	QString openArchive(const QString &zstdPath, const QString &tempRootPrefix)
	{
		if (zstdPath.isEmpty() || !QFileInfo::exists(zstdPath))
			return QString();
		QFile f(zstdPath);
		if (!f.open(QIODevice::ReadOnly))
			return QString();
		const QByteArray all = f.readAll();
		f.close();

		// 校验标准 zstd 流魔数, 旧自定义头格式不兼容
		static const unsigned char zstdMagic[4] = { 0x28, 0xb5, 0x2f, 0xfd };
		if (all.size() < 4 || memcmp(all.constData(), zstdMagic, 4) != 0)
			return QString(); // 非标准 zstd 流
		const QByteArray zstdStream = all;

		ZstdLoader z;
		if (!z.load())
			return QString();
		if (!z.decompress)
			return QString();
		// 解压上界: 压缩流大小 × 8 + 余量 (记录多为文本, 放大比远小于 8)
		const size_t maxOut = (size_t)zstdStream.size() * 8 + 65536;
		QByteArray raw((int)maxOut, '\0');
		const size_t dec = z.decompress(raw.data(), raw.size(), zstdStream.constData(), zstdStream.size());

		if (dec == 0 || dec > (size_t)raw.size())
			return QString();
		raw = raw.left((int)dec);

		// 解析自描述条目 (每文件: 相对路径长度 + 相对路径 + 内容长度 + 内容)
		const QString outDir = QCoreApplication::applicationDirPath() + "/kj_extract_" + QString::number(QRandomGenerator::global()->bounded(100000, 999999));
		const bool mk1 = QDir().mkpath(outDir);
		int p = 0;
		while (p + 4 <= (int)raw.size())
		{
			if (p + 4 > (int)raw.size())
				break;
			qint32 relLen;
			memcpy(&relLen, raw.constData() + p, 4);
			p += 4;
			if (relLen <= 0 || p + (int)relLen > (int)raw.size())
				break;
			const QString rel = QString::fromUtf8(raw.constData() + p, (int)relLen);
			p += relLen;
			if (p + 4 > (int)raw.size())
				break;
			qint32 dataLen;
			memcpy(&dataLen, raw.constData() + p, 4);
			p += 4;
			if (dataLen < 0 || p + dataLen > (int)raw.size())
				break;
			const QString filePath = outDir + "/" + rel;
			QDir().mkpath(QFileInfo(filePath).absolutePath());
			QFile of(filePath);
			if (of.open(QIODevice::WriteOnly | QIODevice::Truncate))
			{
				of.write(raw.constData() + p, dataLen);
				of.close();
			}
			p += dataLen;
		}
		return outDir + "/";
	}

#else
	// 非 Windows: zstd 压缩不可用, 返回空串 (保留未压缩目录)
	QString compressToZstd(Session &) { return QString(); }
	QString openArchive(const QString &, const QString &) { return QString(); }
#endif

	QString testresultRoot() { return testresultRootImpl(); }

	QVector<ArchiveEntry> enumerateArchives()
	{
		QVector<ArchiveEntry> out;
		const QString tr = testresultRootImpl();
		QDir d(tr);
		if (!d.exists())
			return out;
	// 记录以两种形态存在: 未压缩 = 目录; 已压缩 = 并排 .zstd (+ 可选 .result.html)。
	// 只枚举 目录 与 .zstd 文件; 跳过 .result.html 等其他文件。
	const QFileInfoList entries = d.entryInfoList(QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot, QDir::Name);
		for (const QFileInfo &e : entries)
		{
			if (e.fileName() == "." || e.fileName() == "..")
				continue;
		if (e.isFile() && !e.fileName().endsWith(".zstd"))
			continue; // .result.html / 杂散文件不是独立记录
			ArchiveEntry a;
			a.path = e.absoluteFilePath();
			a.name = e.fileName();
			a.isZstd = e.fileName().endsWith(".zstd");
			if (a.isZstd)
			{
				a.status = "已压缩";
			// .zstd 的 mode 无法从并排文件读 (detail.json 在包内), 置空; 打开时按内容重建
			}
			else
			{
				// 残留空目录 (压缩后 removeRecursively 未能删除被占用的日志) 既无 detail.json 也无 info.json 时跳过,
				// 否则用户双击残留目录报"detail.json 缺失"
				if (!QFileInfo::exists(e.absoluteFilePath() + "/detail.json")
					&& !QFileInfo::exists(e.absoluteFilePath() + "/info.json"))
					continue;
				a.status = "未压缩";
			// 读 info.json 的 mode/time
			const QString infoPath = e.absoluteFilePath() + "/info.json";
			if (QFileInfo::exists(infoPath))
			{
				QFile f(infoPath);
				if (f.open(QIODevice::ReadOnly))
				{
					QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
					a.mode = o.value("mode").toString("single");
					a.time = o.value("startTime").toString();
					f.close();
				}
			}
			}
			out.append(a);
		}
		std::sort(out.begin(), out.end(), [](const ArchiveEntry &x, const ArchiveEntry &y) { return x.name < y.name; });
		return out;
	}

	QStringList listArchives()
	{
		QVector<ArchiveEntry> es = enumerateArchives();
		QStringList ls;
		for (const ArchiveEntry &e : es)
			ls << e.path;
		return ls;
	}

	bool deleteArchive(const QString &path)
	{
		QFileInfo fi(path);
		if (fi.isDir())
			return QDir(fi.absoluteFilePath()).removeRecursively();
		bool ok = QFile::remove(fi.absoluteFilePath());
		// .zstd 的并排 result.html 同步删除
		if (fi.fileName().endsWith(".zstd"))
			QFile::remove(fi.absoluteFilePath().left(fi.absoluteFilePath().size() - 5) + ".result.html");
		return ok;
	}

	bool clearAllArchives()
	{
		const QString tr = testresultRootImpl();
		QDir d(tr);
		if (!d.exists())
			return true;
		const QFileInfoList entries = d.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot);
		for (const QFileInfo &e : entries)
		{
			if (e.isDir())
				QDir(e.absoluteFilePath()).removeRecursively();
			else
				QFile::remove(e.absoluteFilePath());
		}
		return true;
	}

	QVector<BatchContestantResult> loadDetail(const QString &recordDir)
	{
		QVector<BatchContestantResult> out;
		const QString dj = recordDir + "/detail.json";
		if (!QFileInfo::exists(dj))
			return out;
		QFile f(dj);
		if (!f.open(QIODevice::ReadOnly))
			return out;
		const QJsonObject root = QJsonDocument::fromJson(f.readAll()).object();
		f.close();

		const QJsonArray carr = root.value("contestants").toArray();
		for (const QJsonValue &cv : carr)
		{
			const QJsonObject cobj = cv.toObject();
			BatchContestantResult cr;
			cr.name = cobj.value("name").toString();
			cr.found = cobj.value("found").toBool(true);
			cr.dirPath = recordDir + "/src/" + cr.name;
			const QJsonArray parr = cobj.value("problems").toArray();
			for (const QJsonValue &pv : parr)
			{
				const QJsonObject pobj = pv.toObject();
				BatchProblemResult pr;
				pr.problemName = pobj.value("problem").toString();
				pr.srcFound = pobj.value("srcFound").toBool(true);
				pr.verdict = verdictFromStr(pobj.value("verdict").toString());
				pr.acCount = pobj.value("acCount").toInt();
				pr.totalCount = pobj.value("totalCount").toInt();
				pr.score = pobj.value("score").toInt();
				pr.totalWeightedScore = pobj.value("totalWeightedScore").toInt();
				pr.rawScoreSum = pobj.value("rawScoreSum").toInt();
				const QJsonArray casesArr = pobj.value("cases").toArray();
				for (const QJsonValue &kv : casesArr)
				{
					const QJsonObject kj = kv.toObject();
					TestCaseResult tc;
					tc.index = kj.value("idx").toInt();
					tc.verdict = verdictFromStr(kj.value("verdict").toString());
					tc.cpuTimeMs = kj.value("cpuMs").toDouble();
					tc.ojTimeMs = kj.value("ojMs").toDouble();
					tc.wallTimeMs = kj.value("wallMs").toDouble();
					tc.peakMemBytes = (size_t)(kj.value("memMB").toDouble() * 1048576.0);
					tc.score = kj.value("score").toInt();
					tc.weight = kj.value("weight").toInt();
					tc.multiplier = kj.value("multiplier").toInt(1);
					tc.inputFile = kj.value("inputFile").toString();
					// 引用 io/ 文件, 缺 expected.out 显示 "(缺)"
					const QString expPath = kj.value("expectedPath").toString();
					const QString actPath = kj.value("actualPath").toString();
					QString expText, actText;
					if (!expPath.isEmpty() && QFileInfo::exists(recordDir + "/" + expPath))
					{
						QFile ef(recordDir + "/" + expPath);
						if (ef.open(QIODevice::ReadOnly)) { expText = ef.readAll(); ef.close(); }
					}
					if (!actPath.isEmpty() && QFileInfo::exists(recordDir + "/" + actPath))
					{
						QFile af(recordDir + "/" + actPath);
						if (af.open(QIODevice::ReadOnly)) { actText = af.readAll(); af.close(); }
					}
					tc.expectedOutput = expText;
					tc.actualOutput = actText;
					if (expText.isEmpty())
						tc.ansFile = QStringLiteral("(缺)");
					pr.cases.append(tc);
				}
				cr.problems.append(pr);
			}
			out.append(cr);
		}
		return out;
	}

} // namespace record
} // namespace myd
