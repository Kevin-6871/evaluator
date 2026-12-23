#ifndef RECORD_HPP
#define RECORD_HPP

#include <QString>
#include <QStringList>
#include <QVector>
#include <QFile>
#include <QTextStream>
#include "evaluator.hpp"

// ==================== 评测记录系统 (testresult/) ====================
// 纯 QtCore 命名空间, 无 Q_OBJECT, 可在任意线程调用。
//
// 目录布局 (<数据根>/testresult/<testName>-<6位随机>/):
//   普通模式 (mode="single"):
//     info.json / info.md / detail.json / detail.md
//     base.log / detail.log
//     src/            该源文件同目录的全部源文件 (非题目文件也整拷)
//     io/<题>-<idx>.expected.in / .expected.out / .actual.out
//     io/<题>-<idx>.case.json / <题>-<idx>.case.md
//     (若导出过) result.html
//     <testName>.zstd  (评测完成后压缩, 仅含 io/src/info/detail/双 log, 不含 result.html)
//   批量/详细模式 (mode="batch"):
//     info.json / info.md / detail.json / detail.md / ranking.md
//     base.log / detail.log
//     src/<人名>/     每选手整目录全部源文件
//     io/<人名>/<题>-<idx>.expected.in / .expected.out / .actual.out
//     io/<人名>/<题>-<idx>.case.json / <题>-<idx>.case.md
//     (若导出过) result.html
//     <testName>.zstd
//
// 线程模型: begin/finish/writeCase 在 EvaluatorCore 工作线程或 GUI 线程调用均可;
// compressToZstd 较重, 建议 GUI 线程收到 batchFinished 后起独立 QThread worker 执行。

namespace myd
{
namespace record
{

	enum class Mode
	{
		Single = 0, // 普通模式: 单源文件评测
		Batch = 1	// 批量/详细模式: 多选手 × 多题
	};

	// 得分口径: 无显式倍率/权重时, 每测试点 = 100/测试点数 (均分)
	enum class ScoreMode
	{
		Even = 0,	 // 均分口径
		Weighted = 1 // 加权口径 (用例名含 *倍率(>1) 或 @权重(>0))
	};

	// 单条测试点记录 (工作线程逐点流式写入 io/ 用)
	struct RecordCaseMeta
	{
		int idx = 0;							// 测试点序号 (从 1 起)
		int verdict = JudgeVerdict::OK;		// 判定
		double cpuMs = 0.0;
		double ojMs = 0.0;
		double wallMs = 0.0;
		double memMB = 0.0;
		int score = 0;							// 该测试点分值 (加权口径下为 weight/multiplier; 均分口径下由 finish 统一折算)
		int weight = 0;
		int multiplier = 1;
		QString inputFile;					 // 输入文件名 (如 aplusb-1.in)
		// 新格式字段 (P0)
		QString scoreExact;					 // 所得分精确值 ("33.3"/"100/3")
		QString maxExact;					 // 满分精确值
		QString partialFraction;			 // checker 部分分率 ("0.5"), 无则空
		int subtaskId = 0;					 // 所属子任务 (0=隐式)
		QString note;						 // 说明 (答案缺失/checker 异常/中止等)
		QString expectedPath;				 // io/ 下预期输出相对路径 (相对记录根)
		QString actualPath;					 // io/ 下实际输出相对路径 (相对记录根)
		QString caseJsonPath;				 // io/ 下 case.json 相对路径
		QString caseMdPath;					 // io/ 下 case.md 相对路径
	};

	// 一次记录会话的元数据 (begin 时建立, finish 时落定 info.json)
	struct RecordMeta
	{
		Mode mode = Mode::Single;
		QString testName;					 // 目录名去掉随机后缀 (普通=源文件baseName, 批量=batch_<yyyyMMdd_hhmmss>)
		QString dir;							// 记录目录绝对路径 (含随机后缀)
		QStringList contestantNames;		 // 批量模式选手名 (普通模式为空)
		QString compileCmd;				 // 编译命令 (供 info.md)
		bool compileOk = false;
		QString compileOut;					 // 编译/运行输出全文 (finish 时内嵌 detail.json, 超长截断)
		QString wrapperOut;					 // wrapper 编译输出 (finish 时内嵌, 通常短)
		double speedFactor = 1.0;
		bool jobSupported = true;			 // Job Object 是否可用 (false=降级)
		ScoreMode scoreMode = ScoreMode::Even;
		QString startTime;					// yyyy-MM-dd HH:mm:ss
		QString status;					 // completed / aborted (新格式评测中止; 空=旧口径按 completed)
		QString configPath;					 // 新格式配置文件路径 (旧格式为空)
	};

	// 一个"记录会话" (begin 返回句柄, 供 writeCase/finish 使用)
	class Session
	{
	  public:
		~Session();
		bool valid() const { return !m_root.isEmpty(); }
		const RecordMeta &meta() const { return m_meta; }
		QString root() const { return m_root; } // 记录根目录绝对路径
		QString baseLogPath() const { return m_root + "base.log"; }
		QString detailLogPath() const { return m_root + "detail.log"; }
		// GUI 线程独占写双日志 (appendBriefOutput → base.log, appendFullLog → detail.log)
		// 这里只提供路径; 文件由 GUI 打开/写/关闭, 避免跨线程 QFile 竞争。

		// 工作线程逐点流式写 io/ (小写, 快)。input/expected/actual 为文件全文 (已 trimmed)。
		// 写 <题>-<idx>.expected.in / .expected.out / .actual.out + .case.json / .case.md。
		void writeCase(const QString &contestant, const QString &problem, const RecordCaseMeta &cm,
					   const QString &inputText, const QString &expectedText, const QString &actualText);

		RecordMeta m_meta;
		QString m_root;
		QVector<RecordCaseMeta> m_cases;	// finish 时写 detail.json 用
		QVector<QString> m_caseOwners;		// 与 m_cases 对应: "<contestant>/<problem>"
	};

	// 建立记录会话: 建目录 + 拷源 + 预建 info.json (双日志文件由 GUI 打开/写/关)。
	// sourceDirCopy: 普通模式传源文件所在目录 (整目录拷到 src/); 批量模式选手目录由 copyContestantSource 逐个处理。
	Session begin(Mode mode, const QString &testName, const QString &sourceDirToCopy, const QStringList &contestantNames,
				  const QString &compileCmd, double speedFactor, bool jobSupported, const QString &flags);

	// 把某选手整个目录 (批量) 拷到 src/<人名>/; 普通模式在 begin 的 sourceDirToCopy 已整拷。
	void copyContestantSource(Session &s, const QString &contestant, const QString &contestantDir);

	// 落定: 写 detail.json / ranking.md(批量) / info.json / info.md / detail.md (双日志由 GUI 独占写, 不在此关闭)。
	// 在 GUI 线程收尾 worker 中调用 (results 已完整)。
	void finish(Session &s, const QVector<BatchContestantResult> &results, const QString &compileOut, const QString &wrapperOut);

	// 压缩记录目录为 <testName>.zstd (标准 zstd 流, 不兼容旧格式)。成功返回 .zstd 路径并删除未压缩目录;
	// 失败 (缺 libzstd.dll 等) 返回空串并保留原目录。
	QString compressToZstd(Session &s);

	// 解压 .zstd 到临时目录, 返回目录路径 (调用方负责清理; 传空 archivePath 返回空串)。
	QString openArchive(const QString &zstdPath, const QString &tempRootPrefix);

	// 从 (解压后的) 记录目录重建结果 (按 info.json.mode 分发)。缺 expected.out 显示 "(缺)"。
	QVector<BatchContestantResult> loadDetail(const QString &recordDir);

	// 存档管理: 枚举 <数据根>/testresult/* (未压缩目录与 .zstd), 删除/清除。
	struct ArchiveEntry
	{
		QString name;	 // 显示名 (testName-123456 / 目录名)
		QString path;	 // 绝对路径
		bool isZstd;	 // true=.zstd 归档, false=未压缩目录
		QString mode;	 // single/batch
		QString time;	 // 生成时间 (来自 info.json, 读不到则空)
		QString status; // "已压缩"/"未压缩"/"归档损坏"
	};
	QStringList listArchives();				 // 返回路径列表
	QVector<ArchiveEntry> enumerateArchives();	// 返回结构化条目 (设置页/存档管理复用)
	bool deleteArchive(const QString &path);	 // 删除单个 (目录或 .zstd)
	bool clearAllArchives();					// 清除全部 testresult/*
	QString testresultRoot();					// <数据根>/testresult/

} // namespace record
} // namespace myd

#endif // RECORD_HPP
