#ifndef JSONC_HPP
#define JSONC_HPP

#include <QJsonDocument>
#include <QString>

// ==================== JSONC 读取 (注释 + 尾逗号) ====================
// 两遍处理: 1) 字符串感知地剥离 // 与 /* */ 注释 (替换为空格, 保留换行, 长度不变);
// 2) 删除尾逗号 (, 后仅剩空白且遇 } / ] 时)。剥离保持 1:1 长度, 使解析错误偏移
// 可直接映射回原文行/列。字段级校验在 config 层进行 (行/列用于语法错误)。
namespace myd
{
namespace jsonc
{
	struct ParseResult
	{
		bool ok = false;
		QJsonDocument doc;			// 解析出的文档 (ok=true 时可用)
		QString error;			 // 错误说明; 空 = 无错误
		int line = 0;			 // 1 起, 仅语法错误有意义
		int col = 0;
	};

	// text 可为 JSON 或 JSONC (注释/尾逗号)
	ParseResult parse(const QString &text);
	// 读文件; 读失败时 ok=false 且 error 为读盘原因
	ParseResult parseFile(const QString &path);
} // namespace jsonc
} // namespace myd

#endif // JSONC_HPP
