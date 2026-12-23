#include "config.hpp"
#include <QJsonArray>
#include <QJsonValue>
#include <algorithm>
#include <QChar>
#include <QHash>
#include <QSet>
#include <QLocale>

namespace myd
{
namespace cfg
{
// ---------- 精确有理数 ----------
static qulonglong gcdU(qulonglong a, qulonglong b)
{
	while (b) { qulonglong t = a % b; a = b; b = t; }
	return a ? a : 1ULL;
}

Exact::Exact(qulonglong n, qulonglong d)
{
	if (d == 0) d = 1;
	qulonglong g = gcdU(n, d);
	num = n / g;
	den = d / g;
}

Exact Exact::operator+(const Exact &o) const
{
	// 分母均 ≤ 10^18, 分数已约分且量级为分值, qulonglong 足够
	return Exact(num * o.den + o.num * den, den * o.den);
}

Exact Exact::operator*(const Exact &o) const
{
	return Exact(num * o.num, den * o.den);
}

bool Exact::operator==(const Exact &o) const { return num * o.den == o.num * den; }
bool Exact::operator!=(const Exact &o) const { return !(*this == o); }
bool Exact::operator<(const Exact &o) const { return num * o.den < o.num * den; }

namespace
{
	// 10^k (k ≤ 18 足够显示精度)
	qulonglong pow10(int k)
	{
		qulonglong v = 1;
		for (int i = 0; i < k; ++i) v *= 10;
		return v;
	}
} // namespace

Exact parseDecimal(const QString &s, bool &ok)
{
	ok = false;
	// 形态: 整数 或 整数.小数 (十进制), 拒绝负号/科学计数/分数串; 精确转 num/den
	const int n = s.size();
	if (n == 0) return Exact(0);
	int i = 0;
	qulonglong intPart = 0;
	while (i < n && s.at(i).isDigit())
	{
		intPart = intPart * 10 + (s.at(i).unicode() - L'0');
		i++;
	}
	if (i == n)
	{
		ok = true;
		return Exact(intPart);
	}
	if (s.at(i) != QLatin1Char('.')) return Exact(0);
	i++;
	qulonglong fracPart = 0;
	int digits = 0;
	while (i < n && s.at(i).isDigit())
	{
		fracPart = fracPart * 10 + (s.at(i).unicode() - L'0');
		digits++;
		i++;
	}
	if (i != n || digits == 0) return Exact(0);
	// 12.5 → 125/10 → 约分 25/2
	ok = true;
	return Exact(intPart * pow10(digits) + fracPart, pow10(digits));
}

QString exactToString(const Exact &e)
{
	if (e.den == 1)
		return QString::number(e.num);
	// 有限小数判定: 约分后 den 只含因子 2/5 → 展开精确小数字串 (去尾零); 否则 "num/den"
	qulonglong d = e.den;
	int k = 0;
	while (d % 2 == 0 || d % 5 == 0)
	{
		if (d % 2 == 0) d /= 2;
		else d /= 5;
		k++;
	}
	if (d != 1)
		return QString("%1/%2").arg(QString::number(e.num), QString::number(e.den));
	const qulonglong p = pow10(k);
	const qulonglong q = e.num * p / e.den; // 整除 (den | 10^k)
	QString frac = QString::number(q % p).rightJustified(k, QLatin1Char('0'));
	frac.remove(QChar('0')); // 去尾零 (k 为精确位数, 尾零必可全去或保留)
	if (frac.isEmpty())
		return QString::number(q / p);
	return QString::number(q / p) + QLatin1Char('.') + frac;
}

qint64 exactToUnits(const Exact &e, int decimals)
{
	const qulonglong p = pow10(decimals);
	// round(num*p / den) 整数四舍五入: (2*num*p + den) / (2*den)
	return static_cast<qint64>((2 * e.num * p + e.den) / (2 * e.den));
}

// ---------- 比较模式 ----------
CompareMode parseCompareMode(const QString &s, bool &ok)
{
	ok = false;
	if (s == QLatin1String("Strict")) { ok = true; return CompareMode::Strict; }
	if (s == QLatin1String("IgnoreSpacesPerLine")) { ok = true; return CompareMode::IgnoreSpacesPerLine; }
	if (s == QLatin1String("IgnoreWhitespace")) { ok = true; return CompareMode::IgnoreWhitespace; }
	if (s == QLatin1String("testlib")) { ok = true; return CompareMode::Testlib; }
	return CompareMode::Strict;
}

QString compareModeToString(CompareMode m)
{
	switch (m)
	{
		case CompareMode::Strict: return QStringLiteral("Strict");
		case CompareMode::IgnoreSpacesPerLine: return QStringLiteral("IgnoreSpacesPerLine");
		case CompareMode::IgnoreWhitespace: return QStringLiteral("IgnoreWhitespace");
		case CompareMode::Testlib: return QStringLiteral("testlib");
	}
	return QStringLiteral("Strict");
}

namespace
{
	// CRLF/CR → LF (非严格模式 CRLF 与 LF 等价)
	QString normLf(const QString &s)
	{
		QString r;
		r.reserve(s.size());
		for (int i = 0; i < s.size(); ++i)
		{
			if (s.at(i) == QLatin1Char('\r'))
			{
				r += QLatin1Char('\n');
				if (i + 1 < s.size() && s.at(i + 1) == QLatin1Char('\n')) i++;
				continue;
			}
			r += s.at(i);
		}
		return r;
	}

	// 按"非空格非 Tab 的最长段"切词 (一个词 = 一个 token)
	void tokenize(const QString &s, QVector<QString> &out)
	{
		int i = 0;
		while (i < s.size())
		{
			const QChar c = s.at(i);
			if (c == QLatin1Char(' ') || c == QLatin1Char('\t')) { i++; continue; }
			int j = i;
			while (j < s.size() && s.at(j) != QLatin1Char(' ') && s.at(j) != QLatin1Char('\t')) j++;
			out += s.mid(i, j - i);
			i = j;
		}
	}
} // namespace

bool outputsEqual(const QString &expected, const QString &actual, CompareMode mode)
{
	switch (mode)
	{
	case CompareMode::Strict:
		return expected == actual; // 调用方传入已 trimmed 文本
	case CompareMode::IgnoreSpacesPerLine:
	{
		// 逐行比 token; 保留行数与空行 (仅空格/Tab 的行 ≡ 空行)
		QStringList le = normLf(expected).split(QLatin1Char('\n'));
		QStringList la = normLf(actual).split(QLatin1Char('\n'));
		// 尾部换行等价: 去一个末尾空行
		if (le.last().isEmpty()) le.removeLast();
		if (la.last().isEmpty()) la.removeLast();
		if (le.size() != la.size()) return false;
		for (int i = 0; i < le.size(); ++i)
		{
			QVector<QString> te, ta;
			tokenize(le.at(i), te);
			tokenize(la.at(i), ta);
			if (te != ta) return false;
		}
		return true;
	}
case CompareMode::IgnoreWhitespace:
	{
		// 忽略空格/Tab/CR/LF, 仅比 token 顺序 (换行先行替换为空格)
		QString te2 = normLf(expected);
		QString ta2 = normLf(actual);
		te2.replace(QLatin1Char('\n'), QLatin1Char(' '));
		ta2.replace(QLatin1Char('\n'), QLatin1Char(' '));
		QVector<QString> te, ta;
		tokenize(te2, te);
		tokenize(ta2, ta);
		return te == ta;
	}
	case CompareMode::Testlib:
		return false; // 不走文本比较, 由 checker 判定
	}
	return false;
}

// ---------- slug / 文件名 ----------
bool isValidSlug(const QString &s)
{
	// ^[a-z0-9]+(-[a-z0-9]+)*$
	if (s.isEmpty()) return false;
	for (int i = 0; i < s.size(); ++i)
	{
		const QChar c = s.at(i);
		if (c == QLatin1Char('-'))
		{
			if (i == 0 || i + 1 == s.size()) return false; // 前导/尾随连字符
			if (s.at(i - 1) == QLatin1Char('-')) return false; // 连续连字符
			if (!s.at(i + 1).isLower() && !s.at(i + 1).isDigit()) return false;
			continue;
		}
		if (!(c.isLower() || c.isDigit())) return false;
	}
	return true;
}

bool slugify(const QString &name, QString &slug)
{
	slug.clear();
	// 非 ASCII 或其他特殊字符 (非 [A-Za-z0-9 空格 _ -]) → 不自动生成, 手填
	for (int i = 0; i < name.size(); ++i)
	{
		const QChar c = name.at(i);
		if (!(c.isLetterOrNumber() || c == QLatin1Char(' ') || c == QLatin1Char('_') || c == QLatin1Char('-') || c == QLatin1Char('.')))
			return false;
		if (c.unicode() > 127) return false;
	}
	QString r = name.toLower();
	r.replace(QLatin1Char(' '), QLatin1Char('-'));
	r.replace(QLatin1Char('_'), QLatin1Char('-'));
	r.replace(QLatin1Char('.'), QLatin1Char('-'));
	while (r.contains(QStringLiteral("--"))) r.replace(QStringLiteral("--"), QStringLiteral("-"));
	while (r.startsWith(QLatin1Char('-'))) r.remove(0, 1);
	while (r.endsWith(QLatin1Char('-'))) r.chop(1);
	if (r.isEmpty()) return false;
	slug = r;
	return true;
}

bool isPlainFileName(const QString &s)
{
	if (s.isEmpty()) return false;
	if (s.contains(QLatin1String("/")) || s.contains(QLatin1String("\\"))) return false;
	if (s.contains(QLatin1String(".."))) return false;
	if (s.at(0) == QLatin1Char(':') || s.at(0) == QLatin1Char('<')) return false; // 驱动/UNC 前缀
	return true;
}

// ---------- 限制继承解析 ----------
namespace
{
	void applySpec(QString &flags, const LimitsSpec &s)
	{
		if (s.flagsSet) flags = s.flags;
	}
	void applySpec(double &timeMs, const LimitsSpec &s)
	{
		if (s.timeSet) timeMs = s.timeMs;
	}
	void applySpec(qint64 &memMB, const LimitsSpec &s)
	{
		if (s.memSet) memMB = s.memMB;
	}
} // namespace

ResolvedLimits resolveLimits(const TestPoint &tp, const Subtask *st, const TaskConfig &task,
							 const LimitsSpec &contestDefaults, const ResolvedLimits &global)
{
	// 全局 < 比赛根 defaults < 题目 < 子任务 < 测试点; 更具体者整体替换
	ResolvedLimits r = global;
	applySpec(r.flags, contestDefaults);
	applySpec(r.timeMs, contestDefaults);
	applySpec(r.memMB, contestDefaults);
	applySpec(r.flags, task.limits);
	applySpec(r.timeMs, task.limits);
	applySpec(r.memMB, task.limits);
	if (st)
	{
		applySpec(r.flags, st->limits);
		applySpec(r.timeMs, st->limits);
		applySpec(r.memMB, st->limits);
	}
	applySpec(r.flags, tp.limits);
	applySpec(r.timeMs, tp.limits);
	applySpec(r.memMB, tp.limits);
	return r;
}

// ---------- 分值口径归一 (全程精确) ----------
void setupTaskScores(TaskConfig &task, QVector<ValidationError> &errors)
{
	const int n = task.tests.size();
	if (n == 0) return;
	int hasScore = 0;
	bool allZero = true;
	for (const TestPoint &tp : task.tests)
	{
		if (!tp.scoreText.isEmpty())
		{
			hasScore++;
			if (tp.score != Exact(0)) allZero = false;
		}
	}
	task.evenScore = (hasScore == 0 || allZero);
	if (task.evenScore)
	{
		// 均分口径: 每点 100/n (不写回配置)
		for (TestPoint &tp : task.tests) tp.maxScore = Exact(100, (qulonglong)n);
		task.scaleNum = 1; task.scaleDen = 1;
		return;
	}
	if (hasScore < n)
	{
		ValidationError e;
		e.field = QStringLiteral("tests[].score");
		e.message = QStringLiteral("测试点分数必须全部填写或全部省略 (部分省略为配置错误)");
		errors.append(e);
		return;
	}
	Exact sum(0);
	for (const TestPoint &tp : task.tests) sum = sum + tp.score;
	// 归一系数 = 100/S; S == 100 时恒等
	task.scaleNum = 100 * sum.den;
	task.scaleDen = sum.num;
	{
		const qulonglong g = gcdU(task.scaleNum, task.scaleDen);
		task.scaleNum /= g;
		task.scaleDen /= g;
	}
	for (TestPoint &tp : task.tests)
		tp.maxScore = tp.score * Exact(task.scaleNum, task.scaleDen);
}

QString scoreNormNote(const TaskConfig &task)
{
	if (task.evenScore && !task.tests.isEmpty())
		return QStringLiteral("均分口径: 每测试点 %1").arg(exactToString(Exact(100, (qulonglong)task.tests.size())));
	if (task.scaleNum != 1 || task.scaleDen != 1)
		return QStringLiteral("分数归一化: 配置总分 %1 → 100 (比例 %2)")
			.arg(exactToString(Exact(task.scaleDen, task.scaleNum)), exactToString(Exact(task.scaleNum, task.scaleDen)));
	return QString();
}

// ---------- 显示舍入余数分配 ----------
QVector<qint64> displayAlloc(const QVector<Exact> &values, int decimals, qint64 targetUnits)
{
	const int n = values.size();
	if (n == 0) return QVector<qint64>();
	QVector<qint64> out;
	out.reserve(n);
	qint64 used = 0;
	for (int i = 0; i < n; ++i)
	{
		const qint64 u = exactToUnits(values.at(i), decimals);
		out.append(u);
		used += u;
	}
	// 余数 (10^-P 单位): 平均分摊, 不可均分的最小单位从 index 较大者起分配
	qint64 residual = targetUnits - used;
	qint64 q = (residual >= 0) ? residual / n : -(( -residual + n - 1) / n); // floor(residual/n)
	qint64 rem = residual - q * n; // 0 ≤ rem < n
	for (int i = 0; i < n; ++i) out[i] += q;
	for (int i = n - 1; rem > 0 && i >= 0; --i, --rem) out[i] += 1;
	return out;
}

// ---------- 加载与校验 ----------
namespace
{
	void err(QVector<ValidationError> &v, const QString &field, const QString &msg)
	{
		ValidationError e;
		e.field = field;
		e.message = msg;
		v.append(e);
	}

	// 可选限制字段: timeLimitMs / memoryLimitMB / compileFlags
	void readLimits(const QJsonObject &obj, const QString &prefix, LimitsSpec &out, QVector<ValidationError> &errors)
	{
		if (obj.contains(QLatin1String("timeLimitMs")))
		{
			const QJsonValue v = obj.value(QLatin1String("timeLimitMs"));
			if (!v.isDouble()) { err(errors, prefix + QStringLiteral("timeLimitMs"), QStringLiteral("必须为数字")); return; }
			const double d = v.toDouble();
			if (d < 0.0) { err(errors, prefix + QStringLiteral("timeLimitMs"), QStringLiteral("不允许负数 (0 表示不限)")); return; }
			out.timeSet = true; out.timeMs = d;
		}
		if (obj.contains(QLatin1String("memoryLimitMB")))
		{
			const QJsonValue v = obj.value(QLatin1String("memoryLimitMB"));
			if (!v.isDouble()) { err(errors, prefix + QStringLiteral("memoryLimitMB"), QStringLiteral("必须为整数")); return; }
			const double d = v.toDouble();
			if (d < 0.0 || d != qRound(d)) { err(errors, prefix + QStringLiteral("memoryLimitMB"), QStringLiteral("必须为非负整数 (0 表示不限)")); return; }
			out.memSet = true; out.memMB = (qint64)d;
		}
		if (obj.contains(QLatin1String("compileFlags")))
		{
			const QJsonValue v = obj.value(QLatin1String("compileFlags"));
			if (!v.isString()) { err(errors, prefix + QStringLiteral("compileFlags"), QStringLiteral("必须为字符串")); return; }
			out.flagsSet = true; out.flags = v.toString();
		}
	}

	// 可选 checker 对象
	void readChecker(const QJsonObject &obj, const QString &prefix, CheckerCfg &out, QVector<ValidationError> &errors)
	{
		if (!obj.contains(QLatin1String("checker"))) return;
		const QJsonValue v = obj.value(QLatin1String("checker"));
		if (!v.isObject()) { err(errors, prefix + QStringLiteral("checker"), QStringLiteral("必须为对象")); return; }
		const QJsonObject c = v.toObject();
		if (c.contains(QLatin1String("source")))
		{
			const QJsonValue s = c.value(QLatin1String("source"));
			if (!s.isString() || !isPlainFileName(s.toString()))
			{ err(errors, prefix + QStringLiteral("checker.source"), QStringLiteral("仅允许文件名")); return; }
			out.source = s.toString();
		}
		if (c.contains(QLatin1String("timeLimitMs")))
		{
			const QJsonValue s = c.value(QLatin1String("timeLimitMs"));
			if (!s.isDouble() || s.toDouble() < 0.0) { err(errors, prefix + QStringLiteral("checker.timeLimitMs"), QStringLiteral("必须为 ≥0 的数字")); return; }
			out.timeMs = s.toDouble();
		}
		if (c.contains(QLatin1String("memoryLimitMB")))
		{
			const QJsonValue s = c.value(QLatin1String("memoryLimitMB"));
			if (!s.isDouble() || s.toDouble() < 0.0 || s.toDouble() != qRound(s.toDouble()))
			{ err(errors, prefix + QStringLiteral("checker.memoryLimitMB"), QStringLiteral("必须为非负整数")); return; }
			out.memMB = (qint64)s.toDouble();
		}
		if (c.contains(QLatin1String("compileFlags")))
		{
			const QJsonValue s = c.value(QLatin1String("compileFlags"));
			if (!s.isString()) { err(errors, prefix + QStringLiteral("checker.compileFlags"), QStringLiteral("必须为字符串")); return; }
			out.flags = s.toString();
		}
		if (c.contains(QLatin1String("partialScoreTrimming")))
		{
			const QJsonValue s = c.value(QLatin1String("partialScoreTrimming"));
			if (!s.isBool()) { err(errors, prefix + QStringLiteral("checker.partialScoreTrimming"), QStringLiteral("必须为布尔")); return; }
			out.trimming = s.toBool();
			out.trimmingSet = true;
		}
	}

	void readTaskLimitsAndMisc(const QJsonObject &obj, const QString &prefix, TaskConfig &task, QVector<ValidationError> &errors)
	{
		readLimits(obj, prefix, task.limits, errors);
		if (obj.contains(QLatin1String("comparisonMode")))
		{
			const QJsonValue v = obj.value(QLatin1String("comparisonMode"));
			if (!v.isString()) { err(errors, prefix + QStringLiteral("comparisonMode"), QStringLiteral("必须为字符串")); return; }
			bool ok = false;
			task.compare = parseCompareMode(v.toString(), ok);
			if (!ok) err(errors, prefix + QStringLiteral("comparisonMode"), QStringLiteral("取值须为 Strict / IgnoreSpacesPerLine / IgnoreWhitespace / testlib"));
			task.compareSet = ok;
		}
		readChecker(obj, prefix, task.checker, errors);
	}

	void readTests(const QJsonObject &obj, const QString &prefix, TaskConfig &task, QVector<ValidationError> &errors)
	{
		if (!obj.contains(QLatin1String("tests")))
		{
			err(errors, prefix + QStringLiteral("tests"), QStringLiteral("必填 (非空数组)"));
			return;
		}
		const QJsonValue v = obj.value(QLatin1String("tests"));
		if (!v.isArray()) { err(errors, prefix + QStringLiteral("tests"), QStringLiteral("必须为数组")); return; }
		const QJsonArray arr = v.toArray();
		if (arr.isEmpty()) { err(errors, prefix + QStringLiteral("tests"), QStringLiteral("不能为空")); return; }
		QSet<int> usedIdx;
		for (int i = 0; i < arr.size(); ++i)
		{
			const QString p = prefix + QStringLiteral("tests[%1]").arg(i);
			const QJsonValue ev = arr.at(i);
			if (!ev.isObject()) { err(errors, p, QStringLiteral("必须为对象")); continue; }
			const QJsonObject o = ev.toObject();
			TestPoint tp;
			// index: 必填正整数, 唯一
			if (!o.contains(QLatin1String("index"))) { err(errors, p + QStringLiteral(".index"), QStringLiteral("必填 (唯一正整数)")); continue; }
			const QJsonValue iv = o.value(QLatin1String("index"));
			if (!iv.isDouble() || iv.toDouble() < 1.0 || iv.toDouble() != qRound(iv.toDouble()))
			{ err(errors, p + QStringLiteral(".index"), QStringLiteral("必须为 ≥1 的整数")); continue; }
			tp.index = (int)iv.toDouble();
			if (usedIdx.contains(tp.index)) { err(errors, p + QStringLiteral(".index"), QStringLiteral("index 重复: %1").arg(tp.index)); continue; }
			usedIdx.insert(tp.index);
			// input / output: 必填, 仅文件名
			for (const char *key : { "input", "output" })
			{
				const QString kf = QLatin1String(key);
				if (!o.contains(kf)) { err(errors, p + QStringLiteral(".%1").arg(kf), QStringLiteral("必填")); continue; }
				const QJsonValue fv = o.value(kf);
				if (!fv.isString() || !isPlainFileName(fv.toString()))
				{ err(errors, p + QStringLiteral(".%1").arg(kf), QStringLiteral("仅允许文件名 (不允许子目录或绝对路径)")); }
				else if (kf == "input") tp.input = fv.toString();
				else tp.output = fv.toString();
			}
			// score: 可选, 整数/小数/0, 拒绝分数串
			if (o.contains(QLatin1String("score")))
			{
				const QJsonValue sv = o.value(QLatin1String("score"));
				if (sv.isDouble())
				{
					if (sv.toDouble() < 0.0) { err(errors, p + QStringLiteral(".score"), QStringLiteral("不允许负数")); }
					else
					{
						// 十进制精确解析 (整数或 12.5 形态)
						bool ok = false;
						// 17 位有效数字往返保真, C 区域无千分位
						const QString numStr = QLocale(QLocale::C).toString(sv.toDouble(), 'g', 17);
						tp.score = parseDecimal(numStr, ok);
						if (!ok) err(errors, p + QStringLiteral(".score"), QStringLiteral("接受整数或小数, 不接受分数形式"));
						tp.scoreText = numStr; // QJsonValue::toString 对数字返回空串, 用格式化十进制串
					}
				}
				else if (sv.isString())
				{
					bool ok = false;
					tp.score = parseDecimal(sv.toString(), ok);
					if (sv.toString().contains(QLatin1Char('-'))) ok = false;
					if (!ok) err(errors, p + QStringLiteral(".score"), QStringLiteral("接受整数或十进制小数, 不接受分数形式"));
					tp.scoreText = sv.toString();
				}
				else err(errors, p + QStringLiteral(".score"), QStringLiteral("必须为数字"));
			}
			// 测试点级限制
			readLimits(o, p + QStringLiteral(".limit"), tp.limits, errors);
			task.tests.append(tp);
		}
	}

	void readSubtasks(const QJsonObject &obj, const QString &prefix, TaskConfig &task, QVector<ValidationError> &errors)
	{
		if (!obj.contains(QLatin1String("subtasks"))) return;
		const QJsonValue v = obj.value(QLatin1String("subtasks"));
		if (!v.isArray()) { err(errors, prefix + QStringLiteral("subtasks"), QStringLiteral("必须为数组")); return; }
		const QJsonArray arr = v.toArray();
		QSet<int> ids;
		QHash<int, int> owner; // 测试点 index → 所属子任务 id
		QSet<int> knownIdx;
		for (const TestPoint &tp : task.tests) knownIdx.insert(tp.index);
		for (int i = 0; i < arr.size(); ++i)
		{
			const QString p = prefix + QStringLiteral("subtasks[%1]").arg(i);
			const QJsonValue ev = arr.at(i);
			if (!ev.isObject()) { err(errors, p, QStringLiteral("必须为对象")); continue; }
			const QJsonObject o = ev.toObject();
			Subtask st;
			if (!o.contains(QLatin1String("id"))) { err(errors, p + QStringLiteral(".id"), QStringLiteral("必填")); continue; }
			const QJsonValue iv = o.value(QLatin1String("id"));
			if (!iv.isDouble() || iv.toDouble() < 1.0 || iv.toDouble() != qRound(iv.toDouble()))
			{ err(errors, p + QStringLiteral(".id"), QStringLiteral("必须为 ≥1 的整数 (0 保留给隐式子任务)")); continue; }
			st.id = (int)iv.toDouble();
			if (ids.contains(st.id)) { err(errors, p + QStringLiteral(".id"), QStringLiteral("id 重复: %1").arg(st.id)); continue; }
			ids.insert(st.id);
			if (!o.contains(QLatin1String("tests"))) { err(errors, p + QStringLiteral(".tests"), QStringLiteral("必填 (index 数组)")); continue; }
			const QJsonValue tv = o.value(QLatin1String("tests"));
			if (!tv.isArray()) { err(errors, p + QStringLiteral(".tests"), QStringLiteral("必须为数组")); continue; }
			const QJsonArray tarr = tv.toArray();
			if (tarr.isEmpty()) { err(errors, p + QStringLiteral(".tests"), QStringLiteral("不能为空")); continue; }
			for (const QJsonValue &tv2 : tarr)
			{
				if (!tv2.isDouble() || tv2.toDouble() != qRound(tv2.toDouble()) || tv2.toDouble() < 1.0)
				{ err(errors, p + QStringLiteral(".tests"), QStringLiteral("元素必须为测试点 index (≥1 整数)")); continue; }
				const int idx = (int)tv2.toDouble();
				if (!knownIdx.contains(idx)) { err(errors, p + QStringLiteral(".tests"), QStringLiteral("引用了不存在的测试点 index: %1").arg(idx)); continue; }
				if (owner.contains(idx)) { err(errors, p + QStringLiteral(".tests"), QStringLiteral("测试点 %1 已属于子任务 %2, 一个测试点至多属于一个显式子任务").arg(idx).arg(owner.value(idx))); continue; }
				owner.insert(idx, st.id);
				st.testIndexes.append(idx);
			}
			if (o.contains(QLatin1String("bundledTesting")))
			{
				const QJsonValue bv = o.value(QLatin1String("bundledTesting"));
				if (!bv.isBool()) { err(errors, p + QStringLiteral(".bundledTesting"), QStringLiteral("必须为布尔")); continue; }
				st.bundled = bv.toBool();
				st.bundledSet = true;
			}
			readLimits(o, p + QStringLiteral(".limit"), st.limits, errors);
			task.subtasks.append(st);
		}
	}
} // namespace

TaskLoad readTaskObject(const QJsonObject &obj, const QString &fieldPrefix)
{
	TaskLoad r;
	auto &t = r.task;
	auto &errors = r.errors;
	const QString P = fieldPrefix;

	// slug: 必填, 合法
	if (!obj.contains(QLatin1String("slug")))
		err(errors, P + QStringLiteral("slug"), QStringLiteral("必填"));
	else
	{
		const QJsonValue sv = obj.value(QLatin1String("slug"));
		if (!sv.isString() || !isValidSlug(sv.toString()))
			err(errors, P + QStringLiteral("slug"), QStringLiteral("须为小写字母/数字/连字符 (大写校验失败)"));
		else t.slug = sv.toString();
	}
	// title / source
	if (obj.contains(QLatin1String("title")))
		t.title = obj.value(QLatin1String("title")).toString();
	if (obj.contains(QLatin1String("source")))
	{
		const QJsonValue sv = obj.value(QLatin1String("source"));
		if (!sv.isString() || !isPlainFileName(sv.toString()))
			err(errors, P + QStringLiteral("source"), QStringLiteral("仅允许文件名"));
		else t.sourceFile = sv.toString();
	}
	if (t.sourceFile.isEmpty()) t.sourceFile = t.slug + QStringLiteral(".cpp");
	// inputFile / outputFile: P0 文件流模式必填
	for (const char *key : { "inputFile", "outputFile" })
	{
		const QString kf = QLatin1String(key);
		if (!obj.contains(kf))
		{
			err(errors, P + kf, QStringLiteral("必填 (文件流名, 仅文件名)"));
			continue;
		}
		const QJsonValue fv = obj.value(kf);
		if (!fv.isString() || !isPlainFileName(fv.toString()))
			err(errors, P + kf, QStringLiteral("仅允许文件名 (不允许子目录或绝对路径)"));
		else if (kf == "inputFile") t.inputFile = fv.toString();
		else t.outputFile = fv.toString();
	}

	readTaskLimitsAndMisc(obj, P, t, errors);
	readTests(obj, P, t, errors);
	readSubtasks(obj, P, t, errors);
	return r;
}

namespace
{
	// 根级 version + type 检查; 填 unsupportedVersion / errors
	void readVersionType(const QJsonObject &root, QVector<ValidationError> &errors, int &unsupported)
	{
		if (!root.contains(QLatin1String("version")))
			err(errors, QStringLiteral("version"), QStringLiteral("必填"));
		else
		{
			const QJsonValue v = root.value(QLatin1String("version"));
			if (!v.isDouble() || v.toDouble() < 1.0 || v.toDouble() != qRound(v.toDouble()))
			{ err(errors, QStringLiteral("version"), QStringLiteral("必须为 ≥1 的整数")); return; }
			const int ver = (int)v.toDouble();
			if (ver > 1) unsupported = ver; // 未知(更高)版本: 由调用方决定是否仅本次强行解析
		}
		if (!root.contains(QLatin1String("type")))
			err(errors, QStringLiteral("type"), QStringLiteral("必填"));
		else
		{
			const QJsonValue v = root.value(QLatin1String("type"));
			if (!v.isString() || v.toString() != QLatin1String("normal"))
				err(errors, QStringLiteral("type"), QStringLiteral("P0 仅支持 normal (遇到其他题型将取消评测)"));
		}
	}
} // namespace

TaskLoad loadProblemFile(const QString &path)
{
	TaskLoad r;
	jsonc::ParseResult pr = jsonc::parseFile(path);
	if (!pr.ok)
	{
		ValidationError e;
		e.message = pr.error;
		e.line = pr.line;
		e.col = pr.col;
		r.errors.append(e);
		return r;
	}
	const QJsonObject root = pr.doc.object();
	readVersionType(root, r.errors, r.unsupportedVersion);
	// 根对象即 task 对象 (+version/type); 强行解析高版本时仍按同构读取
	const TaskLoad inner = readTaskObject(root, QString());
	r.task = inner.task;
	r.errors += inner.errors;
	return r;
}

ContestLoad loadContestFile(const QString &path)
{
	ContestLoad r;
	jsonc::ParseResult pr = jsonc::parseFile(path);
	if (!pr.ok)
	{
		ValidationError e;
		e.message = pr.error;
		e.line = pr.line;
		e.col = pr.col;
		r.errors.append(e);
		return r;
	}
	const QJsonObject root = pr.doc.object();
	readVersionType(root, r.errors, r.unsupportedVersion);
	auto &c = r.contest;
	if (root.contains(QLatin1String("title")))
		c.title = root.value(QLatin1String("title")).toString();
	if (root.contains(QLatin1String("slug")))
	{
		const QJsonValue sv = root.value(QLatin1String("slug"));
		if (!sv.isString() || !isValidSlug(sv.toString()))
			err(r.errors, QStringLiteral("slug"), QStringLiteral("比赛 slug 须为小写字母/数字/连字符"));
		else c.slug = sv.toString();
	}
	else err(r.errors, QStringLiteral("slug"), QStringLiteral("必填"));
	// defaults: 比赛根 (继承链第 4 层)
	if (root.contains(QLatin1String("defaults")))
	{
		const QJsonValue dv = root.value(QLatin1String("defaults"));
		if (!dv.isObject())
			err(r.errors, QStringLiteral("defaults"), QStringLiteral("必须为对象"));
		else readLimits(dv.toObject(), QStringLiteral("defaults."), c.defaults, r.errors);
	}
	// tasks
	if (!root.contains(QLatin1String("tasks")))
		err(r.errors, QStringLiteral("tasks"), QStringLiteral("必填"));
	else
	{
		const QJsonValue tv = root.value(QLatin1String("tasks"));
		if (!tv.isArray()) err(r.errors, QStringLiteral("tasks"), QStringLiteral("必须为数组"));
		else
		{
			const QJsonArray tarr = tv.toArray();
			QSet<QString> slugs;
			for (int i = 0; i < tarr.size(); ++i)
			{
				const QString p = QStringLiteral("tasks[%1]").arg(i);
				if (!tarr.at(i).isObject()) { err(r.errors, p, QStringLiteral("必须为对象")); continue; }
				TaskLoad tl = readTaskObject(tarr.at(i).toObject(), p);
			if (!tl.task.slug.isEmpty() && slugs.contains(tl.task.slug))
			{
				err(r.errors, p + QStringLiteral(".slug"), QStringLiteral("slug 重复: %1").arg(tl.task.slug));
			}
			else slugs.insert(tl.task.slug);
				c.tasks.append(tl.task);
				r.errors += tl.errors;
			}
		}
	}
	// contestants: 名单为评测依据
	if (!root.contains(QLatin1String("contestants")))
		err(r.errors, QStringLiteral("contestants"), QStringLiteral("必填"));
	else
	{
		const QJsonValue cv = root.value(QLatin1String("contestants"));
		if (!cv.isArray()) err(r.errors, QStringLiteral("contestants"), QStringLiteral("必须为数组"));
		else
		{
			const QJsonArray carr = cv.toArray();
			QSet<QString> seen;
			for (int i = 0; i < carr.size(); ++i)
			{
				const QString p = QStringLiteral("contestants[%1]").arg(i);
				if (!carr.at(i).isObject()) { err(r.errors, p, QStringLiteral("必须为对象 {\"slug\": ...}")); continue; }
				const QJsonObject o = carr.at(i).toObject();
				const QJsonValue sv = o.value(QLatin1String("slug"));
				if (!sv.isString() || !isValidSlug(sv.toString()))
				{ err(r.errors, p + QStringLiteral(".slug"), QStringLiteral("选手 slug 必填且须为小写字母/数字/连字符")); continue; }
			if (seen.contains(sv.toString()))
			{
				err(r.errors, p + QStringLiteral(".slug"), QStringLiteral("选手 slug 重复: %1").arg(sv.toString()));
				continue;
			}
			seen.insert(sv.toString());
				ContestantEntry ce;
				ce.slug = sv.toString();
				c.contestants.append(ce);
			}
		}
	}
	return r;
}

} // namespace cfg
} // namespace myd
