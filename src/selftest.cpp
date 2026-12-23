#include "selftest.hpp"
#include "config.hpp"
#include <QTemporaryDir>
#include <QFile>
#include <QJsonArray>

namespace myd
{
namespace
{
	int g_pass = 0;
	int g_fail = 0;
	QString g_details;

	void check(bool cond, const QString &what)
	{
		if (cond) { g_pass++; return; }
		g_fail++;
		g_details += QStringLiteral("FAIL %1\n").arg(what);
	}

	void checkEq(const QString &a, const QString &b, const QString &what)
	{
		if (a == b) { g_pass++; return; }
		g_fail++;
		g_details += QStringLiteral("FAIL %1: '%2' != '%3'\n").arg(what, a, b);
	}

	using namespace myd::cfg;

	void suiteConfig()
	{
		// ---------- JSONC ----------
		{
			auto r = jsonc::parse(QStringLiteral("{ \"a\": 1, }\n{ }"));
			check(!r.ok, QStringLiteral("jsonc: 两个根对象须报语法错误(带行/列)"));
			check(r.line >= 1, QStringLiteral("jsonc: 错误行号 ≥1"));
		}
		{
			const QString text = QStringLiteral(
				"{\n"
				"  // 行注释 \" 引号\n"
				"  \"k\": \"v // 不是注释 /* 也不是\", /* 块注释\n跨行 */\n"
				"  \"arr\": [1, 2, 3,],\n"
				"}");
			auto r = jsonc::parse(text);
			check(r.ok, QStringLiteral("jsonc: 注释+尾逗号解析成功"));
			check(r.doc.object().value("k").toString() == "v // 不是注释 /* 也不是",
				  QStringLiteral("jsonc: 字符串内 /* 与 // 不受注释剥离影响"));
			check(r.doc.object().value("arr").toArray().size() == 3,
				  QStringLiteral("jsonc: 尾逗号删除后数组完整"));
		}
		{
			auto r = jsonc::parse(QStringLiteral("[1,2]"));
			check(!r.ok, QStringLiteral("jsonc: 根非对象须拒绝"));
		}

	
		// ---------- Exact ----------
		{
			bool ok = false;
			{ Exact e = parseDecimal(QStringLiteral("12.5"), ok); check(e.num == 25 && e.den == 2, QStringLiteral("Exact: 12.5 = 25/2")); }
				{ Exact e = parseDecimal(QStringLiteral("0.1"), ok); check(e.num == 1 && e.den == 10, QStringLiteral("Exact: 0.1 = 1/10")); }
				{ Exact e = parseDecimal(QStringLiteral("100"), ok); check(e.num == 100 && e.den == 1, QStringLiteral("Exact: 100")); }
				{ bool ok2 = true; parseDecimal(QStringLiteral("1/2"), ok2); check(!ok2, QStringLiteral("Exact: 分数串拒绝")); }
				{ bool ok2 = true; parseDecimal(QStringLiteral("-1"), ok2); check(!ok2, QStringLiteral("Exact: 负号拒绝")); }
				checkEq(exactToString(Exact(33)), QStringLiteral("33"), QStringLiteral("Exact: 整数显示"));
				checkEq(exactToString(Exact(100, 3)), QStringLiteral("100/3"), QStringLiteral("Exact: infinite decimal shown as fraction"));
				checkEq(exactToString(Exact(333, 10)), QStringLiteral("33.3"), QStringLiteral("Exact: finite decimal exact"));
				checkEq(exactToString(Exact(1, 2)), QStringLiteral("0.5"), QStringLiteral("Exact: 0.5"));
				{ Exact c = Exact(100, 1) * Exact(1, 3); check(c.num == 100 && c.den == 3, QStringLiteral("Exact: 乘法约分")); }
		}

		// ---------- 分值归一 ----------
		{
			TaskConfig t;
			t.tests = { TestPoint{1, "a-1.in", "a-1.out", "", Exact(0), Exact(0), {}},
						TestPoint{2, "a-2.in", "a-2.out", "", Exact(0), Exact(0), {}},
						TestPoint{3, "a-3.in", "a-3.out", "", Exact(0), Exact(0), {}} };
			QVector<ValidationError> errs;
			setupTaskScores(t, errs);
			check(errs.isEmpty(), QStringLiteral("Scores: 全省略无错"));
			check(t.evenScore, QStringLiteral("Scores: 全省略 → 均分口径"));
			check(t.tests[0].maxScore == Exact(100, 3), QStringLiteral("Scores: 均分 100/3"));
			check(!scoreNormNote(t).isEmpty(), QStringLiteral("Scores: 均分记日志说明"));
		}
		{
			TaskConfig t;
			t.tests = { TestPoint{1, "a-1.in", "a-1.out", "30", Exact(30), Exact(0), {}},
						TestPoint{2, "a-2.in", "a-2.out", "30", Exact(30), Exact(0), {}},
						TestPoint{3, "a-3.in", "a-3.out", "40", Exact(40), Exact(0), {}} };
			QVector<ValidationError> errs;
			setupTaskScores(t, errs);
			check(errs.isEmpty(), QStringLiteral("Scores: 30+30+40 无错"));
			check(!t.evenScore, QStringLiteral("Scores: 显式分数非均分口径"));
			check(t.scaleNum == 1 && t.scaleDen == 1, QStringLiteral("Scores: S=100 恒等"));
			check(t.tests[2].maxScore == Exact(40), QStringLiteral("Scores: 恒等下 40 保持"));
		}
		{
			TaskConfig t;
			t.tests = { TestPoint{1, "a-1.in", "a-1.out", "100", Exact(100), Exact(0), {}},
						TestPoint{2, "a-2.in", "a-2.out", "100", Exact(100), Exact(0), {}} };
			QVector<ValidationError> errs;
			setupTaskScores(t, errs);
			check(errs.isEmpty(), QStringLiteral("Scores: S=200 无错"));
			check(t.scaleNum == 1 && t.scaleDen == 2, QStringLiteral("Scores: 200 → 比例 1/2"));
			check(t.tests[0].maxScore == Exact(50), QStringLiteral("Scores: 100×1/2=50"));
			check(!scoreNormNote(t).isEmpty(), QStringLiteral("Scores: 归一化记日志"));
		}
		{
			TaskConfig t;
			t.tests = { TestPoint{1, "a-1.in", "a-1.out", "10", Exact(10), Exact(0), {}},
						TestPoint{2, "a-2.in", "a-2.out", "", Exact(0), Exact(0), {}} };
			QVector<ValidationError> errs;
			setupTaskScores(t, errs);
			check(!errs.isEmpty(), QStringLiteral("Scores: 部分省略 = 配置错误"));
		}
		{
			TaskConfig t;
			t.tests = { TestPoint{1, "a-1.in", "a-1.out", "0", Exact(0), Exact(0), {}},
						TestPoint{2, "a-2.in", "a-2.out", "0", Exact(0), Exact(0), {}} };
			QVector<ValidationError> errs;
			setupTaskScores(t, errs);
			check(errs.isEmpty() && t.evenScore, QStringLiteral("Scores: 全 0 → 均分口径"));
			check(t.tests[0].maxScore == Exact(50), QStringLiteral("Scores: 均分 50/50"));
		}

	
		// ---------- 显示余数分配 ----------
		{
			QVector<Exact> v{ Exact(100, 3), Exact(100, 3), Exact(100, 3) };
			auto out = displayAlloc(v, 1, 1000);
			check(out.size() == 3 && out[0] == 333 && out[1] == 333 && out[2] == 334,
				  QStringLiteral("Display: 33.3×3 余 0.1 给最大 index"));
		}
		{
			QVector<Exact> v{ Exact(34, 10), Exact(34, 10), Exact(34, 10) };
			auto out = displayAlloc(v, 1, 100);
			check(out[0] == 33 && out[1] == 33 && out[2] == 34,
				  QStringLiteral("Display: 负余数对称分配"));
		}
		{
			QVector<Exact> v{ Exact(30), Exact(30), Exact(40) };
			auto out = displayAlloc(v, 0, 100);
			check(out[0] == 30 && out[1] == 30 && out[2] == 40,
				  QStringLiteral("Display: 无余数原样"));
		}

	
		// ---------- 限制继承链 ----------
		{
			ResolvedLimits g;
			g.timeMs = 1000; g.memMB = 256; g.flags = "-O2";
			LimitsSpec cd;
			cd.timeSet = true; cd.timeMs = 2000;
			TaskConfig t;
			t.limits.memSet = true; t.limits.memMB = 512;
			Subtask st;
			st.limits.memSet = true; st.limits.memMB = 128;
			TestPoint tp;
			tp.limits.timeSet = true; tp.limits.timeMs = 0;
			tp.limits.flagsSet = true; tp.limits.flags = "-O3";
			auto r = resolveLimits(tp, &st, t, cd, g);
			check(r.timeMs == 0.0, QStringLiteral("Limits: 测试点 0(不限) 覆盖"));
			check(r.memMB == 128, QStringLiteral("Limits: 子任务 > 题目"));
			check(r.flags == "-O3", QStringLiteral("Limits: 测试点 flags 整串替换"));
			TestPoint tp2;
			auto r2 = resolveLimits(tp2, &st, t, cd, g);
			check(r2.timeMs == 2000, QStringLiteral("Limits: 比赛根 defaults 生效"));
			check(r2.memMB == 128, QStringLiteral("Limits: 缺省层层继承"));
			check(r2.flags == "-O2", QStringLiteral("Limits: 回落到全局"));
		}

	
		// ---------- 比较模式 ----------
		{
			check(outputsEqual(QStringLiteral("a b"), QStringLiteral("a b"), CompareMode::Strict), QStringLiteral("Compare: Strict 相等"));
			check(!outputsEqual(QStringLiteral("a  b"), QStringLiteral("a b"), CompareMode::Strict), QStringLiteral("Compare: Strict 空格数敏感"));
			check(outputsEqual(QStringLiteral("1  2\t3\n4\n"), QStringLiteral("1 2 3\n4\n"), CompareMode::IgnoreSpacesPerLine),
				  QStringLiteral("Compare: 逐行 token 忽略行内空白"));
			check(!outputsEqual(QStringLiteral("1\n\n3"), QStringLiteral("1 \n3"), CompareMode::IgnoreSpacesPerLine),
				  QStringLiteral("Compare: 空行保留(行数须一致)"));
			check(outputsEqual(QStringLiteral("a\r\nb"), QStringLiteral("a\nb"), CompareMode::IgnoreSpacesPerLine),
				  QStringLiteral("Compare: CRLF ≡ LF"));
			check(outputsEqual(QStringLiteral("1 2\n3"), QStringLiteral("1\t2\t3"), CompareMode::IgnoreWhitespace),
				  QStringLiteral("Compare: 全空白忽略 token 序"));
			check(!outputsEqual(QStringLiteral("1\n2"), QStringLiteral("12"), CompareMode::IgnoreWhitespace),
				  QStringLiteral("Compare: token 边界不可模糊"));
			bool ok = false;
			check(parseCompareMode(QStringLiteral("Strict"), ok) == CompareMode::Strict && ok, QStringLiteral("Compare: 模式解析"));
			check(parseCompareMode(QStringLiteral("testlib"), ok) == CompareMode::Testlib, QStringLiteral("Compare: testlib 解析"));
			ok = false;
			parseCompareMode(QStringLiteral("strict"), ok);
			check(!ok, QStringLiteral("Compare: 大小写敏感"));
		}

	
		// ---------- slug / 文件名 ----------
		{
			QString s;
			check(slugify(QStringLiteral("AplusB"), s) && s == "aplusb", QStringLiteral("Slug: 大写自动小写"));
			check(slugify(QStringLiteral("my test_x"), s) && s == "my-test-x", QStringLiteral("Slug: 空格/下划线→连字符"));
			check(!slugify(QStringLiteral("A+B"), s), QStringLiteral("Slug: 特殊字符须手填"));
			check(!slugify(QString::fromUtf8("\xE4\xB8\xAD\xE6\x96\x87"), s), QStringLiteral("Slug: 非 ASCII 须手填"));
			check(isValidSlug("aplusb") && isValidSlug("a-1"), QStringLiteral("Slug: 合法"));
			check(!isValidSlug("AplusB") && !isValidSlug("a--b") && !isValidSlug("-a") && !isValidSlug("a-") && !isValidSlug(""),
				  QStringLiteral("Slug: 非法拒绝"));
			check(isPlainFileName("a.in"), QStringLiteral("FileName: 普通"));
			check(!isPlainFileName("sub/a.in") && !isPlainFileName("..\\\\x") && !isPlainFileName("C:/x") && !isPlainFileName(""),
				  QStringLiteral("FileName: 路径拒绝"));
		}

	
		// ---------- 配置文件加载 ----------
		{
			QTemporaryDir tmp;
			const QString path = tmp.filePath("problem.jsonc");
			{
				QFile f(path);
				f.open(QIODevice::WriteOnly);
				f.write(QByteArray(
					"{\n"
					"  // 普通题目\n"
					"  \"version\": 1,\n"
					"  \"type\": \"normal\",\n"
					"  \"title\": \"A+B\",\n"
					"  \"slug\": \"aplusb\",\n"
					"  \"inputFile\": \"aplusb.in\",\n"
					"  \"outputFile\": \"aplusb.out\",\n"
					"  \"timeLimitMs\": 1000,\n"
					"  \"comparisonMode\": \"Strict\",\n"
					"  \"tests\": [\n"
					"    { \"index\": 1, \"input\": \"aplusb-1.in\", \"output\": \"aplusb-1.out\", \"score\": 5 },\n"
					"    { \"index\": 2, \"input\": \"aplusb-2.in\", \"output\": \"aplusb-2.out\", \"score\": 5, },\n"
					"  ],\n"
					"  \"subtasks\": [\n"
					"    { \"id\": 1, \"tests\": [1, 2], \"bundledTesting\": true },\n"
					"  ],\n"
					"}\n").data());
				f.close();
			}
			TaskLoad r = loadProblemFile(path);
			check(r.errors.isEmpty() && r.unsupportedVersion == 0, QStringLiteral("Load: 合法 problem.jsonc"));
			check(r.task.slug == "aplusb" && r.task.compare == CompareMode::Strict, QStringLiteral("Load: 字段读取"));
			check(r.task.tests.size() == 2 && r.task.tests[0].score == Exact(5), QStringLiteral("Load: 测试点+分数"));
			check(r.task.subtasks.size() == 1 && r.task.subtasks[0].bundled && r.task.subtasks[0].bundledSet,
				  QStringLiteral("Load: 子任务+捆绑"));
			QVector<ValidationError> errs;
			setupTaskScores(r.task, errs);
			// S=10 → 比例 100/10=10 (每点 5×10=50, 合计 100)
			check(errs.isEmpty(), QStringLiteral("Load: 校验无错误"));
			check(!r.task.evenScore, QStringLiteral("Load: 显式分数非均分口径"));
			check(r.task.scaleNum == 10 && r.task.scaleDen == 1,
				  QStringLiteral("Load: S=10 → 比例 10 (scaleNum/Den=%1/%2)").arg(r.task.scaleNum).arg(r.task.scaleDen));
			check(r.task.tests[0].maxScore == Exact(50), QStringLiteral("Load: 每点 50"));

			// 大写 slug 拒绝
			const QString p2 = tmp.filePath("bad1.jsonc");
			{ QFile f(p2); f.open(QIODevice::WriteOnly); f.write("{\"version\":1,\"type\":\"normal\",\"slug\":\"AplusB\",\"inputFile\":\"a.in\",\"outputFile\":\"a.out\",\"tests\":[{\"index\":1,\"input\":\"a-1.in\",\"output\":\"a-1.out\"}]}"); f.close(); }
			TaskLoad r2 = loadProblemFile(p2);
			check(!r2.errors.isEmpty() && r2.errors.first().field == "slug", QStringLiteral("Load: 大写 slug 拒绝(带字段路径)"));

			// 高版本: 不报错, 记 unsupportedVersion (GUI 询问仅本次强行解析)
			const QString p4 = tmp.filePath("v2.jsonc");
			{ QFile f(p4); f.open(QIODevice::WriteOnly); f.write("{\"version\":2,\"type\":\"normal\",\"slug\":\"a\",\"inputFile\":\"a.in\",\"outputFile\":\"a.out\",\"tests\":[{\"index\":1,\"input\":\"a-1.in\",\"output\":\"a-1.out\"}]}"); f.close(); }
			TaskLoad r4 = loadProblemFile(p4);
			check(r4.errors.isEmpty() && r4.unsupportedVersion == 2, QStringLiteral("Load: version 2 → 标记而非报错"));

			// 批量
			const QString p5 = tmp.filePath("test.jsonc");
			{ QFile f(p5); f.open(QIODevice::WriteOnly); f.write(
				"{\"version\":1,\"type\":\"normal\",\"title\":\"cup\",\"slug\":\"cup\",\"defaults\":{\"timeLimitMs\":2000},\n"
				"\"tasks\":[{\"slug\":\"a\",\"inputFile\":\"a.in\",\"outputFile\":\"a.out\",\"tests\":[{\"index\":1,\"input\":\"a-1.in\",\"output\":\"a-1.out\",\"score\":50},{\"index\":2,\"input\":\"a-2.in\",\"output\":\"a-2.out\",\"score\":50}]}],\n"
				"\"contestants\":[{\"slug\":\"alice\"},{\"slug\":\"bob\"}]}"); f.close(); }
			ContestLoad rc = loadContestFile(p5);
			check(rc.errors.isEmpty(), QStringLiteral("Load: 合法 test.jsonc"));
			check(rc.contest.contestants.size() == 2 && rc.contest.defaults.timeMs == 2000, QStringLiteral("Load: 选手+defaults"));

			// 批量: 选手 slug 重复
			const QString p6 = tmp.filePath("test2.jsonc");
			{ QFile f(p6); f.open(QIODevice::WriteOnly); f.write(
				"{\"version\":1,\"type\":\"normal\",\"slug\":\"cup\",\"tasks\":[],\"contestants\":[{\"slug\":\"alice\"},{\"slug\":\"alice\"}]}"); f.close(); }
			ContestLoad r6 = loadContestFile(p6);
			check(!r6.errors.isEmpty(), QStringLiteral("Load: 选手 slug 重复拒绝 (tasks 允许空, 评测期才强制非空)"));
		}
	}
} // namespace

int runSelfTest(const QString &suite, QString &details)
{
	g_pass = 0; g_fail = 0; g_details.clear();
	if (suite == QLatin1String("config"))
	{
		suiteConfig();
	}
	else
	{
		details = QStringLiteral("未知套件: %1 (当前可用: config)\n").arg(suite);
		return 1;
	}
	details += QStringLiteral("selftest[%1]: %2 通过, %3 失败\n").arg(suite).arg(g_pass).arg(g_fail);
	if (g_fail > 0)
		details += g_details;
	return g_fail;
}
} // namespace myd
