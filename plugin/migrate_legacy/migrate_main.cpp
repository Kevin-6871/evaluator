// ==================== 旧格式迁移插件 (P0 首个格式插件) ====================
// 契约见 abi.h; 逻辑:
//   单模式: 选旧 .cpp → problem.jsonc + 源/数据改名 (<slug>-<idx>.in/out) + 流名替换
//   批量模式: 选旧目录 (含 test/) → test.jsonc + data/<task>/ + source/<contestant>/
// 原子提交: QLockFile 实例锁 + staging 目录 + journal 逆序回滚。
// slug/分数规则与 src/config 一致 (复用 config.hpp/jsonc.hpp)。
#include "abi.h"
#include "config.hpp"
#include <QApplication>
#include <QCheckBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QLockFile>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QTableWidget>
#include <QTextStream>
#include <QVBoxLayout>
#include <algorithm>

using namespace myd::cfg;

namespace
{
	struct PlanItem
	{
		QString action; // MOVE | COPY | BACKUP_WRITE | RMDIR_OK (信息行)
		QString from;   // 绝对路径
		QString to;	 // 绝对路径 (COPY 目标 / BACKUP_WRITE 文件)
	};

	struct MigrationPlan
	{
		QString mode; // single / batch
		QString projectDir; // 迁移前项目根 (批量提交后可能已改名)
		QString contestSlug;
		QString configRelPath; // problem.jsonc / test.jsonc
		QString configJson;
		QVector<PlanItem> items;
		QString diffText; // 流名替换预览
		QString unmatchedDir; // 空 = 无未匹配处理
		QStringList warnings;
	};

	// 与旧评测器 naturalIndex 相同口径: 最后一个 -/_ 后的数字段
	long long legacyIndex(const QString &baseName)
	{
		int sep = -1;
		for (int i = baseName.size() - 1; i >= 0; --i)
			if (baseName.at(i) == QLatin1Char('-') || baseName.at(i) == QLatin1Char('_')) { sep = i; break; }
		const QString rest = (sep >= 0) ? baseName.mid(sep + 1) : baseName;
		int end = rest.size();
		for (int i = rest.size() - 1; i >= 0; --i)
		{
			const QChar ch = rest.at(i);
			if (ch.isDigit()) continue;
			if (ch == QLatin1Char('*') || ch == QLatin1Char('@')) { end = i; break; }
			break;
		}
		const QString num = rest.left(end);
		if (num.isEmpty() || !num.at(0).isDigit()) return -1;
		return num.toLongLong();
	}

	// 旧 @权重 / *倍率 分值 (冲突 = 致命)
	bool legacyScore(const QString &baseName, QString &scoreText, QString &err)
	{
		int starPos = -1, atPos = -1;
		for (int i = baseName.size() - 1; i >= 0; --i)
		{
			if (baseName.at(i) == QLatin1Char('*') && starPos < 0) starPos = i;
			if (baseName.at(i) == QLatin1Char('@') && atPos < 0) atPos = i;
		}
		if (starPos >= 0 && atPos >= 0)
		{
			err = QStringLiteral("文件 %1 同时含 * 与 @ 分值标记").arg(baseName);
			return false;
		}
		const int pos = qMax(starPos, atPos);
		if (pos < 0) return true; // 无显式分
		QString num;
		for (int i = pos + 1; i < baseName.size() && baseName.at(i).isDigit(); ++i) num += baseName.at(i);
		bool ok = false;
		const long long v = num.toLongLong(&ok);
		if (!ok || v <= 0)
		{
			err = QStringLiteral("文件 %1 分值标记无效").arg(baseName);
			return false;
		}
		scoreText = num;
		return true;
	}

	// 任务前缀: 去掉最后 -/_ 编号段 (aplusb-3.in → aplusb; gcd_3.in → gcd; aplusb.in → aplusb)
	QString legacyTaskPrefix(const QString &baseName)
	{
		for (int i = baseName.size() - 1; i >= 0; --i)
		{
			const QChar ch = baseName.at(i);
			if (ch == QLatin1Char('-') || ch == QLatin1Char('_'))
			{
				bool allDigit = true;
				for (int j = i + 1; j < baseName.size(); ++j)
					if (!baseName.at(j).isDigit()) { allDigit = false; break; }
				if (allDigit && i + 1 < baseName.size()) return baseName.left(i);
				return baseName;
			}
		}
		return baseName;
	}

	QString utf8Arg(const char *s) { return s ? QString::fromUtf8(s) : QString(); }

	void appendPlanJson(QJsonObject &taskObj, const QVector<TestPoint> &tests, bool anyScore)
	{
		QJsonArray arr;
		for (const TestPoint &tp : tests)
		{
			QJsonObject o;
			o["index"] = tp.index;
			o["input"] = tp.input;
			o["output"] = tp.output;
			if (anyScore && !tp.scoreText.isEmpty())
				o["score"] = tp.scoreText.toDouble();
			arr.append(o);
		}
		taskObj["tests"] = arr;
	}

	// ---------- 单模式计划 ----------
	bool buildPlanSingle(const QString &dir, const QString &sourceFile, MigrationPlan &plan, QString &err)
	{
		const QFileInfo sf(sourceFile);
		const QString stem = sf.baseName();
		QString slug;
		const bool autoOk = slugify(stem, slug);
		Q_UNUSED(autoOk);
		if (slug.isEmpty()) slug = stem.toLower(); // 由对话框修正

		// 测试点枚举 (in 文件)
		const QDir d(dir);
		struct CaseFile { long long idx; QString inPath; QString outName; QString scoreText; };
		QVector<CaseFile> cases;
		QHash<long long, int> seenIdx;
		for (const QFileInfo &fi : d.entryInfoList(QStringList() << "*.in", QDir::Files))
		{
			const QString bn = fi.completeBaseName();
			bool ours = (bn == stem);
			if (!ours && (bn.startsWith(stem + QLatin1Char('-')) || bn.startsWith(stem + QLatin1Char('_')))) ours = true;
			if (!ours) continue;
			const long long idx = (bn == stem) ? 1 : legacyIndex(bn);
			if (idx <= 0)
			{
				err = QStringLiteral("无法解析测试点编号: %1").arg(fi.fileName());
				return false;
			}
			if (seenIdx.contains(idx))
			{
				err = QStringLiteral("测试点编号冲突: %1 与 %2").arg(fi.fileName(), d.absoluteFilePath(cases[seenIdx.value(idx)].inPath));
				return false;
			}
			CaseFile c;
			c.idx = idx;
			c.inPath = fi.absoluteFilePath();
			// 答案: .out 优先, 其次 .ans
			const QString stemFull = fi.completeBaseName();
			const QString outName = stemFull + QStringLiteral(".out");
			const QString ansName = stemFull + QStringLiteral(".ans");
			if (QFileInfo::exists(dir + "/" + outName)) c.outName = outName;
			else if (QFileInfo::exists(dir + "/" + ansName)) c.outName = ansName;
			else c.outName = outName; // 答案缺失: 仍写约定名 (运行期 SKIP)
			if (!legacyScore(stemFull, c.scoreText, err)) return false;
			seenIdx.insert(idx, cases.size());
			cases.append(c);
		}
		if (cases.isEmpty())
		{
			err = QStringLiteral("目录下未找到测试数据 (%1-*.in 或 %1.in)").arg(stem);
			return false;
		}
		std::sort(cases.begin(), cases.end(), [](const CaseFile &a, const CaseFile &b) { return a.idx < b.idx; });

		// 分数口径: 全有或全无
		bool anyScore = false, allScore = true;
		for (const CaseFile &c : cases)
			(c.scoreText.isEmpty() ? allScore = false : anyScore = true);
		if (anyScore && !allScore)
		{
			err = QStringLiteral("测试点分数标记不完整 (部分文件带 @/* )");
			return false;
		}

		// 流名替换预览 (源内字面量: "<stem>.in/out" 或 "source.in/out")
		QString srcText;
		{
			QFile f(sourceFile);
			if (f.open(QIODevice::ReadOnly)) srcText = QString::fromUtf8(f.readAll());
		}
		QString newSrc = srcText;
		QString diff;
		const auto replaceLit = [&](const QString &from, const QString &to) {
			if (srcText.contains(from))
			{
				newSrc.replace(from, to);
				diff += QStringLiteral("- %1\n+ %2\n").arg(from, to);
			}
		};
		replaceLit(QStringLiteral("\"%1.in\"").arg(stem), QStringLiteral("\"%1.in\"").arg(slug));
		replaceLit(QStringLiteral("\"%1.out\"").arg(stem), QStringLiteral("\"%1.out\"").arg(slug));
		replaceLit(QStringLiteral("\"source.in\""), QStringLiteral("\"%1.in\"").arg(slug));
		replaceLit(QStringLiteral("\"source.out\""), QStringLiteral("\"%1.out\"").arg(slug));
		if (!diff.isEmpty()) plan.diffText = diff;

		// problem.jsonc
		QJsonObject root;
		root["version"] = 1;
		root["type"] = QStringLiteral("normal");
		root["title"] = stem;
		root["slug"] = slug;
		root["source"] = slug + QStringLiteral(".cpp");
		root["inputFile"] = slug + QStringLiteral(".in");
		root["outputFile"] = slug + QStringLiteral(".out");
		root["comparisonMode"] = QStringLiteral("Strict"); // 保持旧行为 (trimmed 字节比较)
		QJsonObject taskObj = root;
		QVector<TestPoint> tps;
		for (const CaseFile &c : cases)
		{
			TestPoint tp;
			tp.index = (int)c.idx;
			tp.input = QStringLiteral("%1-%2.in").arg(slug).arg(c.idx);
			tp.output = QStringLiteral("%1-%2.out").arg(slug).arg(c.idx);
			tp.scoreText = c.scoreText;
			tps.append(tp);
		}
		appendPlanJson(taskObj, tps, anyScore);
		root["tests"] = taskObj["tests"];
		plan.configJson = QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Indented));
		plan.configRelPath = QStringLiteral("problem.jsonc");
		plan.mode = QStringLiteral("single");
		plan.projectDir = dir;
		plan.contestSlug = slug;

		// 计划项
		if (newSrc != srcText)
			plan.items.append({ QStringLiteral("BACKUP_WRITE"), sourceFile, newSrc });
		else
			plan.items.append({ QStringLiteral("INFO"), sourceFile, QString() });
		if (QFileInfo(sourceFile).fileName() != slug + QStringLiteral(".cpp"))
			plan.items.append({ QStringLiteral("MOVE"), sourceFile, dir + "/" + slug + QStringLiteral(".cpp") });
		for (const CaseFile &c : cases)
		{
			plan.items.append({ QStringLiteral("MOVE"), c.inPath,
								dir + QStringLiteral("/%1-%2.in").arg(slug).arg(c.idx) });
			const QString curOut = dir + "/" + c.outName;
			const QString newOut = dir + QStringLiteral("/%1-%2.out").arg(slug).arg(c.idx);
			if (curOut != newOut && QFileInfo::exists(curOut))
				plan.items.append({ QStringLiteral("MOVE"), curOut, newOut });
		}
		return true;
	}

	// ---------- 批量模式计划 ----------
	bool buildPlanBatch(const QString &dir, MigrationPlan &plan, QString &err,
						QString &contestSlugOut, QHash<QString, QString> &taskSlugOut, QHash<QString, QString> &contestantSlugOut)
	{
		const QDir d(dir);
		const QString testDir = dir + "/test";
		if (!QDir(testDir).exists())
		{
			err = QStringLiteral("未找到 test/ 数据目录 (旧批量结构)");
			return false;
		}
		// 选手: 除 test 外含 .cpp 的子目录
		QStringList contestantDirs;
		QSet<QString> taskNames;
		for (const QFileInfo &sub : d.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot))
		{
			if (sub.fileName().compare(QStringLiteral("test"), Qt::CaseInsensitive) == 0) continue;
			const QStringList cpps = QDir(sub.absoluteFilePath()).entryList(QStringList() << "*.cpp", QDir::Files);
			if (cpps.isEmpty()) continue;
			contestantDirs.append(sub.fileName());
			for (const QString &c : cpps) taskNames.insert(QFileInfo(c).completeBaseName());
		}
		// 数据前缀并集
		for (const QFileInfo &fi : QDir(testDir).entryInfoList(QStringList() << "*.in", QDir::Files))
			taskNames.insert(legacyTaskPrefix(fi.completeBaseName()));
		if (contestantDirs.isEmpty() || taskNames.isEmpty())
		{
			err = QStringLiteral("未发现选手源码或测试数据");
			return false;
		}

		// slug 分配 (冲突 -2/-3; 按旧名排序保证确定性)
		QStringList sortedNames = taskNames.values();
		std::sort(sortedNames.begin(), sortedNames.end());
		QHash<QString, int> used;
		for (const QString &name : sortedNames)
		{
			QString slug;
			if (!slugify(name, slug))
			{
				// 手填在对话框中完成; 此处给占位 (旧名小写化)
				slug = name.toLower();
				QString cleaned;
				for (const QChar ch : slug)
					if (ch.isDigit() || (ch >= QLatin1Char('a') && ch <= QLatin1Char('z'))) cleaned += ch;
				slug = cleaned.isEmpty() ? QStringLiteral("task") : cleaned;
			}
			QString base = slug;
			int n = 2;
			while (used.contains(slug) || taskSlugOut.values().contains(slug))
				slug = base + QStringLiteral("-%1").arg(n++);
			used.insert(slug, 1);
			taskSlugOut.insert(name, slug);
		}
		QStringList sortedContestants = contestantDirs;
		std::sort(sortedContestants.begin(), sortedContestants.end());
		QHash<QString, int> usedC;
		for (const QString &name : sortedContestants)
		{
			QString slug;
			if (!slugify(name, slug))
			{
				slug = name.toLower();
				QString cleaned;
				for (const QChar ch : slug)
					if (ch.isDigit() || (ch >= QLatin1Char('a') && ch <= QLatin1Char('z'))) cleaned += ch;
				slug = cleaned.isEmpty() ? QStringLiteral("player") : cleaned;
			}
			QString base = slug;
			int n = 2;
			while (usedC.contains(slug) || contestantSlugOut.values().contains(slug))
				slug = base + QStringLiteral("-%1").arg(n++);
			usedC.insert(slug, 1);
			contestantSlugOut.insert(name, slug);
		}

		// 比赛 slug = 目录名
		QString cslug;
		slugify(QFileInfo(dir).fileName(), cslug);
		if (cslug.isEmpty()) cslug = QStringLiteral("contest");
		contestSlugOut = cslug;

		// 数据迁移 + 未匹配
		QStringList unmatched;
		QVector<TestPoint> tps; // 按任务分组的容器在下方按任务循环生成
		for (auto it = taskSlugOut.constBegin(); it != taskSlugOut.constEnd(); ++it)
		{
			const QString oldName = it.key();
			const QString slug = it.value();
			plan.items.append({ QStringLiteral("MKDIR"), QString(), dir + QStringLiteral("/data/%1").arg(slug) });
			for (const QFileInfo &fi : QDir(testDir).entryInfoList(QStringList() << "*.in", QDir::Files))
			{
				const QString bn = fi.completeBaseName();
				if (legacyTaskPrefix(bn) != oldName) continue;
				const long long idx = legacyIndex(bn);
				if (idx <= 0)
				{
					err = QStringLiteral("无法解析测试点编号: %1").arg(fi.fileName());
					return false;
				}
				plan.items.append({ QStringLiteral("MOVE"), fi.absoluteFilePath(),
									dir + QStringLiteral("/data/%1/%2-%3.in").arg(slug).arg(slug).arg(idx) });
				QString scoreText;
				if (!legacyScore(bn, scoreText, err)) return false;
				// 答案
				const QString outF = testDir + "/" + bn + ".out";
				const QString ansF = testDir + "/" + bn + ".ans";
				const QString outTarget = dir + QStringLiteral("/data/%1/%2-%3.out").arg(slug).arg(slug).arg(idx);
				if (QFileInfo::exists(outF)) plan.items.append({ QStringLiteral("MOVE"), outF, outTarget });
				else if (QFileInfo::exists(ansF)) plan.items.append({ QStringLiteral("MOVE"), ansF, outTarget });
			}
		}
		for (const QFileInfo &fi : QDir(testDir).entryInfoList(QDir::Files))
		{
			const QString prefix = legacyTaskPrefix(fi.completeBaseName());
			if (!taskNames.contains(prefix)) unmatched.append(fi.absoluteFilePath());
		}
		if (!unmatched.isEmpty())
		{
			plan.unmatchedDir = dir + QStringLiteral("/data/_unmatched");
			plan.warnings << QStringLiteral("%1 个数据文件无法归属题目 (将移入 data/_unmatched/)").arg(unmatched.size());
			for (const QString &u : unmatched)
				plan.items.append({ QStringLiteral("MOVE"), u, plan.unmatchedDir + "/" + QFileInfo(u).fileName() });
		}

		// 选手目录迁移 + 源码改名/流名替换
		for (const QString &oldName : sortedContestants)
		{
			const QString slug = contestantSlugOut.value(oldName);
			const QString srcDirOld = dir + "/" + oldName;
			// 仅预建 source 根 (选手目录由 MOVE 自建; 预建会导致目标已存在而失败)
			plan.items.append({ QStringLiteral("MKDIR"), QString(), dir + QStringLiteral("/source") });
			for (const QFileInfo &fi : QDir(srcDirOld).entryInfoList(QStringList() << "*.cpp", QDir::Files))
			{
				const QString oldTask = fi.completeBaseName();
				const QString newSlug = taskSlugOut.value(oldTask, oldTask.toLower());
				const QString newPath = dir + QStringLiteral("/source/%1/%2.cpp").arg(slug).arg(newSlug);
				QString srcText;
				{
					QFile f(fi.absoluteFilePath());
					if (f.open(QIODevice::ReadOnly)) srcText = QString::fromUtf8(f.readAll());
				}
				QString newSrc = srcText;
				const auto replaceLit = [&](const QString &from, const QString &to) {
					if (srcText.contains(from)) newSrc.replace(from, to);
				};
				replaceLit(QStringLiteral("\"%1.in\"").arg(oldTask), QStringLiteral("\"%1.in\"").arg(newSlug));
				replaceLit(QStringLiteral("\"%1.out\"").arg(oldTask), QStringLiteral("\"%1.out\"").arg(newSlug));
				replaceLit(QStringLiteral("\"source.in\""), QStringLiteral("\"%1.in\"").arg(newSlug));
				replaceLit(QStringLiteral("\"source.out\""), QStringLiteral("\"%1.out\"").arg(newSlug));
				if (newSrc != srcText)
					plan.items.append({ QStringLiteral("BACKUP_WRITE"), fi.absoluteFilePath(), newSrc });
			}
			// 文件处理完毕后再整体移动选手目录 (目录先移会令原文件路径失效)
			plan.items.append({ QStringLiteral("MOVE"), srcDirOld, dir + QStringLiteral("/source/%1").arg(slug) });
			for (const QFileInfo &fi : QDir(srcDirOld).entryInfoList(QStringList() << "*.cpp", QDir::Files))
			{
				const QString oldTask = fi.completeBaseName();
				const QString newSlug = taskSlugOut.value(oldTask, oldTask.toLower());
				const QString newPath = dir + QStringLiteral("/source/%1/%2.cpp").arg(slug).arg(newSlug);
				const QString movedPath = dir + QStringLiteral("/source/%1/%2.cpp").arg(slug).arg(oldTask);
				if (movedPath != newPath)
					plan.items.append({ QStringLiteral("MOVE"), movedPath, newPath });
			}
		}

		// test.jsonc
		QJsonObject root;
		root["version"] = 1;
		root["type"] = QStringLiteral("normal");
		root["title"] = QFileInfo(dir).fileName();
		root["slug"] = cslug;
		QJsonArray tasks;
		for (auto it = taskSlugOut.constBegin(); it != taskSlugOut.constEnd(); ++it)
		{
			const QString oldName = it.key();
			const QString slug = it.value();
			QJsonObject t;
			t["slug"] = slug;
			t["title"] = oldName;
			t["inputFile"] = slug + QStringLiteral(".in");
			t["outputFile"] = slug + QStringLiteral(".out");
			t["comparisonMode"] = QStringLiteral("Strict");
			QVector<TestPoint> tps;
			bool anyScore = false;
			for (const QFileInfo &fi : QDir(testDir).entryInfoList(QStringList() << "*.in", QDir::Files))
			{
				if (legacyTaskPrefix(fi.completeBaseName()) != oldName) continue;
				const long long idx = legacyIndex(fi.completeBaseName());
				QString scoreText;
				legacyScore(fi.completeBaseName(), scoreText, err);
				if (!scoreText.isEmpty()) anyScore = true;
				TestPoint tp;
				tp.index = (int)idx;
				tp.input = QStringLiteral("%1-%2.in").arg(slug).arg(idx);
				tp.output = QStringLiteral("%1-%2.out").arg(slug).arg(idx);
				tp.scoreText = scoreText;
				tps.append(tp);
			}
			std::sort(tps.begin(), tps.end(), [](const TestPoint &a, const TestPoint &b) { return a.index < b.index; });
			appendPlanJson(t, tps, anyScore);
			tasks.append(t);
		}
		root["tasks"] = tasks;
		QJsonArray cs;
		for (const QString &oldName : sortedContestants)
		{
			QJsonObject c;
			c["slug"] = contestantSlugOut.value(oldName);
			cs.append(c);
		}
		root["contestants"] = cs;
		plan.configJson = QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Indented));
		plan.configRelPath = QStringLiteral("test.jsonc");
		plan.mode = QStringLiteral("batch");
		plan.projectDir = dir;
		plan.contestSlug = cslug;
		return true;
	}

	// ---------- 原子提交 (锁 + staging + journal 回滚) ----------
	bool commitPlan(const MigrationPlan &plan, QString &err)
	{
		const QString stage = plan.projectDir + QStringLiteral(".mb_stage");
		QDir(stage).removeRecursively();
		if (!QDir().mkpath(stage))
		{
			err = QStringLiteral("无法创建 staging 目录: %1").arg(stage);
			return false;
		}
		QLockFile lock(plan.projectDir + QStringLiteral("/.mb_migrate.lock"));
		if (!lock.tryLock(0))
		{
			err = QStringLiteral("另一迁移正在进行 (实例锁占用)");
			QDir(stage).removeRecursively();
			return false;
		}
		QString journalPath = stage + QStringLiteral("/journal.txt");
		QStringList journal;
		bool ok = true;
		// RMDIR_OK/MKDIR 信息先行 (目录创建失败即中止)
		for (const PlanItem &it : plan.items)
			if (it.action == QStringLiteral("MKDIR"))
				if (!QDir().mkpath(it.to)) { err = QStringLiteral("无法创建目录: %1").arg(it.to); ok = false; break; }
		if (ok)
		{
			for (const PlanItem &it : plan.items)
			{
				if (it.action == QStringLiteral("MOVE"))
				{
				if (!QDir().rename(it.from, it.to))
					{
						err = QStringLiteral("移动失败: %1 → %2").arg(it.from, it.to);
						ok = false;
						break;
					}
					journal << QStringLiteral("MOVE|%1|%2").arg(it.from, it.to);
				}
				else if (it.action == QStringLiteral("BACKUP_WRITE"))
				{
					const QString backup = stage + QStringLiteral("/orig_") + QString::number(journal.size());
					if (!QFile::copy(it.from, backup))
					{
						err = QStringLiteral("备份失败: %1").arg(it.from);
						ok = false;
						break;
					}
					journal << QStringLiteral("BACKUP|%1|%2").arg(it.from, backup);
					QFile f(it.from);
					if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
					{
						err = QStringLiteral("写入失败: %1").arg(it.from);
						ok = false;
						break;
					}
					f.write(it.to.toUtf8());
					f.close();
				}
			}
		}
		if (ok)
		{
			// 配置文件最后落盘 (成功标志)
			QFile cf(plan.projectDir + "/" + plan.configRelPath);
			if (!cf.open(QIODevice::WriteOnly | QIODevice::Truncate))
			{
				err = QStringLiteral("配置写入失败: %1").arg(plan.configRelPath);
				ok = false;
			}
			else
			{
				cf.write(plan.configJson.toUtf8());
				cf.close();
			}
		}
		if (!ok)
		{
			// 逆序回滚
			for (int i = journal.size() - 1; i >= 0; --i)
			{
				const QStringList parts = journal[i].split(QLatin1Char('|'));
				if (parts.size() < 2) continue;
				if (parts[0] == QStringLiteral("MOVE") && parts.size() == 3)
					QDir().rename(parts[2], parts[1]);
				else if (parts[0] == QStringLiteral("BACKUP") && parts.size() == 3)
				{
					QFile::remove(parts[1]);
					QFile::copy(parts[2], parts[1]);
				}
			}
			QFile::remove(plan.projectDir + "/" + plan.configRelPath);
			QDir(stage).removeRecursively();
			return false;
		}
		QDir(stage).removeRecursively();
		return true;
	}

	// ---------- 预览对话框 ----------
	class MigrateDialog : public QDialog
	{
	  public:
		MigrateDialog(const MigrationPlan &plan, QWidget *parent) : QDialog(parent)
		{
			setWindowTitle(QStringLiteral("迁移预览 - %1 模式").arg(plan.mode == QStringLiteral("batch") ? QStringLiteral("批量") : QStringLiteral("普通")));
			setWindowFlags(Qt::Dialog | Qt::WindowCloseButtonHint);
			setModal(true);
			resize(860, 560);
			auto *v = new QVBoxLayout(this);
			auto *tip = new QLabel(QStringLiteral("确认后按计划原子提交 (失败自动回滚); slug 可在下方表格修正 (仅小写字母/数字/连字符)。"), this);
			v->addWidget(tip);
			m_table = new QTableWidget(plan.items.size(), 2, this);
			m_table->setHorizontalHeaderLabels({ QStringLiteral("迁移动作"), QStringLiteral("说明") });
			m_table->horizontalHeader()->setStretchLastSection(true);
			m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
			for (int i = 0; i < plan.items.size(); ++i)
			{
				const PlanItem &it = plan.items[i];
				QString act, desc;
				if (it.action == QStringLiteral("MOVE"))
				{
					act = QStringLiteral("改名");
					desc = QStringLiteral("%1 → %2").arg(QFileInfo(it.from).absoluteFilePath(), QFileInfo(it.to).absoluteFilePath());
				}
				else if (it.action == QStringLiteral("BACKUP_WRITE"))
				{
					act = QStringLiteral("改写流名");
					desc = QFileInfo(it.from).fileName();
				}
				else if (it.action == QStringLiteral("MKDIR"))
				{
					act = QStringLiteral("建目录");
					desc = it.to;
				}
				else
				{
					act = QStringLiteral("保留");
					desc = QFileInfo(it.from).fileName();
				}
				m_table->setItem(i, 0, new QTableWidgetItem(act));
				m_table->setItem(i, 1, new QTableWidgetItem(desc));
			}
			v->addWidget(m_table, 1);
			if (!plan.diffText.isEmpty())
			{
				v->addWidget(new QLabel(QStringLiteral("源码流名替换预览 (- 旧 → + 新):"), this));
				auto *diff = new QPlainTextEdit(this);
				diff->setPlainText(plan.diffText);
				diff->setReadOnly(true);
				diff->setMaximumHeight(120);
				v->addWidget(diff);
			}
			for (const QString &w : plan.warnings)
				v->addWidget(new QLabel(QStringLiteral("⚠ %1").arg(w), this));
			auto *btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
			btns->button(QDialogButtonBox::Ok)->setText(QStringLiteral("确认迁移"));
			btns->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
			connect(btns, &QDialogButtonBox::accepted, this, &QDialog::accept);
			connect(btns, &QDialogButtonBox::rejected, this, &QDialog::reject);
			v->addWidget(btns);
		}

	  private:
		QTableWidget *m_table = nullptr;
	};
bool writeResult(char *json, int cap, bool migrated, const QString &configPath, const QString &mode, const QString &reason)
{
	QJsonObject o;
	o["migrated"] = migrated;
	o["configPath"] = configPath;
	o["mode"] = mode;
	o["reason"] = reason;
	const QByteArray ba = QJsonDocument(o).toJson(QJsonDocument::Compact);
	if (!json || cap <= 0) return false;
	qsnprintf(json, (size_t)cap, "%s", ba.constData());
	return true;
}
} // namespace
extern "C" {
__declspec(dllexport) int mb_format_plugin_abiversion()
{
	return 1;
}
__declspec(dllexport) const char *mb_format_plugin_name()
{
	return "mb-format-migrate";
}
__declspec(dllexport) int mb_plugin_can_migrate(MbHostContextV1 *ctx, const char *projectDirUtf8, char *errOut, int errCap)
{
	Q_UNUSED(ctx);
	const QString dir = utf8Arg(projectDirUtf8);
	if (QFileInfo::exists(dir + "/problem.jsonc") || QFileInfo::exists(dir + "/test.jsonc"))
	{
		if (errOut && errCap > 0) qsnprintf(errOut, (size_t)errCap, "%s", "已是新格式 (存在 problem.jsonc / test.jsonc)");
		return 0;
	}
	if (QDir(dir + "/test").exists()) return 1;
	const QStringList ins = QDir(dir).entryList(QStringList() << "*.in", QDir::Files);
	const QStringList cpps = QDir(dir).entryList(QStringList() << "*.cpp", QDir::Files);
	if (!ins.isEmpty() && !cpps.isEmpty()) return 1;
	if (errOut && errCap > 0) qsnprintf(errOut, (size_t)errCap, "%s", "未识别旧结构 (无 test/ 数据目录, 或无 .in/.cpp 文件)");
	return 0;
}
__declspec(dllexport) int mb_plugin_interactive_migrate(MbHostContextV1 *ctx, const char *projectDirUtf8, const char *sourceFileUtf8,
														char *resultJson, int jsonCap, char *errOut, int errCap)
{
	const QString dir = utf8Arg(projectDirUtf8);
	const QString sourceFile = utf8Arg(sourceFileUtf8);
	QWidget *parent = ctx ? static_cast<QWidget *>(ctx->parentWindow) : nullptr;
	MigrationPlan plan;
	QString err;
	QHash<QString, QString> taskSlugOut, contestantSlugOut;
	QString contestSlug;
	const bool isBatch = sourceFile.isEmpty();
	if (isBatch)
	{
		if (!buildPlanBatch(dir, plan, err, contestSlug, taskSlugOut, contestantSlugOut))
		{
			if (errOut && errCap > 0) qsnprintf(errOut, (size_t)errCap, "%s", err.toUtf8().constData());
			writeResult(resultJson, jsonCap, false, QString(), QString(), err);
			return 0;
		}
	}
	else
	{
		if (!buildPlanSingle(dir, sourceFile, plan, err))
		{
			if (errOut && errCap > 0) qsnprintf(errOut, (size_t)errCap, "%s", err.toUtf8().constData());
			writeResult(resultJson, jsonCap, false, QString(), QString(), err);
			return 0;
		}
		bool ok = false;
		QString slug = QInputDialog::getText(parent, QStringLiteral("题目 slug"),
			QStringLiteral("任务 slug (小写字母/数字/连字符):"), QLineEdit::Normal, plan.contestSlug, &ok);
		if (!ok || slug.isEmpty()) { writeResult(resultJson, jsonCap, false, QString(), QString(), QStringLiteral("已取消")); return 0; }
		if (!isValidSlug(slug))
		{
			QMessageBox::warning(parent, QStringLiteral("slug 无效"), QStringLiteral("slug 须为小写字母/数字/连字符"));
			writeResult(resultJson, jsonCap, false, QString(), QString(), QStringLiteral("slug 无效"));
			return 0;
		}
		if (slug != plan.contestSlug)
		{
			const QString oldSlug = plan.contestSlug;
			for (PlanItem &it : plan.items) it.to.replace(oldSlug, slug);
			plan.configJson.replace(QStringLiteral("\"slug\": \"%1\"").arg(oldSlug), QStringLiteral("\"slug\": \"%1\"").arg(slug));
			plan.configJson.replace(QStringLiteral("\"source\": \"%1.cpp\"").arg(oldSlug), QStringLiteral("\"source\": \"%1.cpp\"").arg(slug));
			plan.configJson.replace(QStringLiteral("\"inputFile\": \"%1.in\"").arg(oldSlug), QStringLiteral("\"inputFile\": \"%1.in\"").arg(slug));
			plan.configJson.replace(QStringLiteral("\"outputFile\": \"%1.out\"").arg(oldSlug), QStringLiteral("\"outputFile\": \"%1.out\"").arg(slug));
			plan.configJson.replace(QStringLiteral("%1-%2.in").arg(oldSlug), QStringLiteral("%1-%2.in").arg(slug));
			plan.configJson.replace(QStringLiteral("%1-%2.out").arg(oldSlug), QStringLiteral("%1-%2.out").arg(slug));
			plan.contestSlug = slug;
		}
	}
	MigrateDialog dlg(plan, parent);
	if (dlg.exec() != QDialog::Accepted)
	{
		writeResult(resultJson, jsonCap, false, QString(), QString(), QStringLiteral("已取消"));
		return 0;
	}
	QString commitErr;
	if (!commitPlan(plan, commitErr))
	{
		if (errOut && errCap > 0) qsnprintf(errOut, (size_t)errCap, "%s", commitErr.toUtf8().constData());
		writeResult(resultJson, jsonCap, false, QString(), QString(), commitErr);
		return 0;
	}
	writeResult(resultJson, jsonCap, true, dir + "/" + plan.configRelPath, plan.mode, QStringLiteral("迁移完成"));
	return 1;
}

// 非交互迁移 (E2E/脚本): 跳过预览对话框, slug 用自动规则; 返回值同 interactive_migrate
__declspec(dllexport) int mb_plugin_auto_migrate(MbHostContextV1 *ctx, const char *projectDirUtf8, const char *sourceFileUtf8,
												 char *resultJson, int jsonCap, char *errOut, int errCap)
{
	Q_UNUSED(ctx);
	const QString dir = utf8Arg(projectDirUtf8);
	const QString sourceFile = utf8Arg(sourceFileUtf8);
	MigrationPlan plan;
	QString err;
	QHash<QString, QString> taskSlugOut, contestantSlugOut;
	QString contestSlug;
	if (sourceFile.isEmpty())
	{
		if (!buildPlanBatch(dir, plan, err, contestSlug, taskSlugOut, contestantSlugOut))
		{
			if (errOut && errCap > 0) qsnprintf(errOut, (size_t)errCap, "%s", err.toUtf8().constData());
			writeResult(resultJson, jsonCap, false, QString(), QString(), err);
			return 0;
		}
	}
	else
	{
		if (!buildPlanSingle(dir, sourceFile, plan, err))
		{
			if (errOut && errCap > 0) qsnprintf(errOut, (size_t)errCap, "%s", err.toUtf8().constData());
			writeResult(resultJson, jsonCap, false, QString(), QString(), err);
			return 0;
		}
		if (!isValidSlug(plan.contestSlug))
		{
			err = QStringLiteral("无法自动生成 slug, 请用交互迁移手动填写");
			if (errOut && errCap > 0) qsnprintf(errOut, (size_t)errCap, "%s", err.toUtf8().constData());
			writeResult(resultJson, jsonCap, false, QString(), QString(), err);
			return 0;
		}
	}
	QString commitErr;
	if (!commitPlan(plan, commitErr))
	{
		if (errOut && errCap > 0) qsnprintf(errOut, (size_t)errCap, "%s", commitErr.toUtf8().constData());
		writeResult(resultJson, jsonCap, false, QString(), QString(), commitErr);
		return 0;
	}
	writeResult(resultJson, jsonCap, true, dir + "/" + plan.configRelPath, plan.mode, QStringLiteral("迁移完成 (auto)"));
	return 1;
}
} // extern "C"
