#include "difftool.hpp"

#include <QList>
#include <QtGlobal>

namespace difftool
{

	namespace
	{

		// 把文本切成 [词][空白] 交替序列 (换行也在"空白"内)
		struct Token
		{
			QString text;
			bool isWord; // 非空白为"词"; 空白为分隔符, 不参与比对, 保持原样
		};

		QList<Token> tokenize(const QString &text)
		{
			QList<Token> out;
			QString cur;
			bool curWord = false;
			for (QChar ch : text)
			{
				const bool isWord = !ch.isSpace();
				if (cur.isEmpty())
				{
					cur = QString(ch);
					curWord = isWord;
				}
				else if (isWord == curWord)
				{
					cur += ch; // 同类: 继续累积
				}
				else
				{
					out.append(Token{cur, curWord});
					cur = QString(ch);
					curWord = isWord;
				}
			}
			if (!cur.isEmpty())
				out.append(Token{cur, curWord});
			return out;
		}

		// 标准 LCS 标记: a[i]/b[j] 在公共子序列中 → 1。返回 false 表示超规模降级。
		bool lcsMark(const QVector<QString> &a, const QVector<QString> &b, QVector<char> *markA, QVector<char> *markB)
		{
			const int n = a.size(), m = b.size();
			if (n == 0 || m == 0)
			{
				markA->fill(0, n);
				markB->fill(0, m);
				return true;
			}
			const long long cells = (long long)(n + 1) * (m + 1);
			if (cells > 6000000LL)
				return false; // 保护: ~24MB 上限
			const int W = m + 1;
			QVector<int> dp((int)cells, 0);
			for (int i = 1; i <= n; ++i)
			{
				const int row = i * W, prow = (i - 1) * W;
				const QString &ai = a[i - 1];
				for (int j = 1; j <= m; ++j)
				{
					const int idx = row + j;
					if (ai == b[j - 1])
						dp[idx] = dp[prow + j - 1] + 1;
					else
						dp[idx] = qMax(dp[prow + j], dp[row + j - 1]);
				}
			}
			markA->fill(0, n);
			markB->fill(0, m);
			int i = n, j = m;
			while (i > 0 && j > 0)
			{
				const int row = i * W;
				if (a[i - 1] == b[j - 1])
				{
					(*markA)[i - 1] = 1;
					(*markB)[j - 1] = 1;
					--i;
					--j;
				}
				else if (dp[(i - 1) * W + j] >= dp[row + j - 1])
				{
					--i;
				}
				else
				{
					--j;
				}
			}
			return true;
		}

	} // namespace

	void computeDiff(const QString &expected, const QString &actual, QVector<DiffRun> *leftRuns, QVector<DiffRun> *rightRuns)
	{
		leftRuns->clear();
		rightRuns->clear();
		const QList<Token> tA = tokenize(expected);
		const QList<Token> tB = tokenize(actual);

		QVector<QString> wA, wB;
		for (const Token &t : tA)
			if (t.isWord)
				wA.append(t.text);
		for (const Token &t : tB)
			if (t.isWord)
				wB.append(t.text);

		// 裁掉公共前缀/后缀, 缩小 LCS 规模 (AC 场景一步到位)
		int pre = 0, sufA = wA.size(), sufB = wB.size();
		const int commonMax = qMin(wA.size(), wB.size());
		while (pre < commonMax && wA[pre] == wB[pre])
			++pre;
		while (sufA - 1 >= pre && sufB - 1 >= pre && wA[sufA - 1] == wB[sufB - 1])
		{
			--sufA;
			--sufB;
		}

		QVector<char> markA, markB;
		const bool ok = lcsMark(wA.mid(pre, sufA - pre), wB.mid(pre, sufB - pre), &markA, &markB);

		// 全序列标记: 0=未覆盖, 1=公共(LCS), 2=改变(红/绿)
		QVector<char> ma(wA.size(), 0), mb(wB.size(), 0);
		for (int k = 0; k < pre; ++k)
		{
			ma[k] = 1;
			mb[k] = 1;
		}
		for (int k = sufA; k < wA.size(); ++k)
			ma[k] = 1;
		for (int k = sufB; k < wB.size(); ++k)
			mb[k] = 1;
		if (ok)
		{
			for (int k = 0; k < markA.size(); ++k)
				ma[pre + k] = markA[k] ? 1 : 2;
			for (int k = 0; k < markB.size(); ++k)
				mb[pre + k] = markB[k] ? 1 : 2;
		}
		else
		{
			for (int k = pre; k < sufA; ++k)
				ma[k] = 2;
			for (int k = pre; k < sufB; ++k)
				mb[k] = 2;
		}

		// 重建左(正解)流
		int wi = 0;
		for (const Token &t : tA)
		{
			if (!t.isWord)
			{
				leftRuns->append(DiffRun{t.text, false, false});
				continue;
			}
			const int st = (wi < wA.size()) ? ma[wi] : 1;
			++wi;
			leftRuns->append(DiffRun{t.text, st == 2, false});
		}
		// 重建右(实际)流
		wi = 0;
		for (const Token &t : tB)
		{
			if (!t.isWord)
			{
				rightRuns->append(DiffRun{t.text, false, false});
				continue;
			}
			const int st = (wi < wB.size()) ? mb[wi] : 1;
			++wi;
			rightRuns->append(DiffRun{t.text, false, st == 2});
		}
	}

} // namespace difftool
