#include "jsonc.hpp"
#include <QFile>

namespace myd
{
namespace jsonc
{
namespace
{
	// 第 1 遍: 剥离注释。字符串内原样保留; 字符串外 // 到行尾, /* */ 到闭合。
	// 注释字符替换为空格 (换行保留), 输出与输入等长 → 错误偏移可映射回原文。
	QString stripComments(const QString &src)
	{
		QString out;
		out.reserve(src.size());
		const int n = src.size();
		bool inStr = false;
		bool esc = false;
		for (int i = 0; i < n; ++i)
		{
			const QChar ch = src.at(i);
			if (inStr)
			{
				out += ch;
				if (esc) { esc = false; continue; }
				if (ch == QLatin1Char('\\')) esc = true;
				else if (ch == QLatin1Char('"')) inStr = false;
				continue;
			}
			if (ch == QLatin1Char('"'))
			{
				inStr = true; out += ch; continue;
			}
			if (ch == QLatin1Char('/') && i + 1 < n)
			{
				const QChar nx = src.at(i + 1);
				if (nx == QLatin1Char('/'))
				{
					// 行尾注释 → 空格, 保留换行符
					out += QLatin1Char(' ');
					i++;
					while (i + 1 < n && src.at(i + 1) != QLatin1Char('\n'))
					{
						out += QLatin1Char(' '); i++;
					}
					continue;
				}
				if (nx == QLatin1Char('*'))
				{
					out += QLatin1Char(' ');
					out += QLatin1Char(' ');
					i += 2;
					while (i < n)
					{
						if (src.at(i) == QLatin1Char('*') && i + 1 < n && src.at(i + 1) == QLatin1Char('/'))
						{
							out += QLatin1Char(' ');
							out += QLatin1Char(' ');
							i += 2;
							break;
						}
						// 保留换行 (行/列映射), 其余替换空格
						out += (src.at(i) == QLatin1Char('\n')) ? src.at(i) : QLatin1Char(' ');
						i++;
					}
					continue; // 未闭合 /* 时剩余字符已逐位替换, 循环自然结束
				}
			}
			out += ch;
		}
		return out;
	}

	// 第 2 遍: 去尾逗号。, 之后 (跳过空白) 遇 } 或 ] 时删掉该逗号 (替换空格)。
	QString stripTrailingCommas(const QString &src)
	{
		QString out;
		out.reserve(src.size());
		const int n = src.size();
		bool inStr = false;
		bool esc = false;
		for (int i = 0; i < n; ++i)
		{
			const QChar ch = src.at(i);
			if (inStr)
			{
				out += ch;
				if (esc) { esc = false; continue; }
				if (ch == QLatin1Char('\\')) esc = true;
				else if (ch == QLatin1Char('"')) inStr = false;
				continue;
			}
			if (ch == QLatin1Char('"'))
			{
				inStr = true; out += ch; continue;
			}
			if (ch == QLatin1Char(','))
			{
				int j = i + 1;
				while (j < n)
				{
					const QChar c2 = src.at(j);
					if (c2.isSpace()) { j++; continue; }
					break;
				}
				if (j < n && (src.at(j) == QLatin1Char('}') || src.at(j) == QLatin1Char(']')))
				{
					out += QLatin1Char(' '); // 删除尾逗号
					continue;
				}
			}
			out += ch;
		}
		return out;
	}

	// 偏移 → (1 起) 行/列
	void offsetToLineCol(const QString &text, int offset, int &line, int &col)
	{
		line = 1; col = offset + 1;
		for (int i = 0; i < offset && i < text.size(); ++i)
			if (text.at(i) == QLatin1Char('\n')) { line++; col = 1; }
	}
} // namespace

ParseResult parse(const QString &text)
{
	ParseResult r;
	const QString stripped = stripTrailingCommas(stripComments(text));
	QJsonParseError pe;
	r.doc = QJsonDocument::fromJson(stripped.toUtf8(), &pe);
	if (pe.error == QJsonParseError::NoError)
	{
		if (!r.doc.isObject())
		{
			r.error = QStringLiteral("配置根对象必须是 JSON 对象 {} (得到 %1)").arg(r.doc.isNull() ? QStringLiteral("无效值") : r.doc.isArray() ? QStringLiteral("数组") : QStringLiteral("标量"));
			offsetToLineCol(stripped, 0, r.line, r.col);
			return r;
		}
		r.ok = true;
		return r;
	}
	r.error = pe.errorString();
	offsetToLineCol(stripped, pe.offset, r.line, r.col);
	return r;
}

ParseResult parseFile(const QString &path)
{
	ParseResult r;
	QFile f(path);
	if (!f.open(QIODevice::ReadOnly))
	{
		r.error = QStringLiteral("无法读取文件: %1").arg(f.errorString());
		return r;
	}
	r = parse(QString::fromUtf8(f.readAll()));
	return r;
}

} // namespace jsonc
} // namespace myd
