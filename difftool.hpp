#ifndef DIFFTOOL_HPP
#define DIFFTOOL_HPP

#include <QString>
#include <QVector>

// ==================== 按"词"的差异比较 (仿 VS Code) ====================
// 供评测详情左右窗格着色: 左窗格(正解)中被删除的词标红, 右窗格(实际)中新增的词标绿。
// 与 GUI 解耦, 便于独立测试。
namespace difftool {

// 一段保真文本流 (含原样空白/换行)
struct DiffRun {
	QString text;            // 原文片段 (含空白/换行)
	bool removed = false;    // 左(正解)窗格: 该词仅正解存在(被删) → 红
	bool added   = false;    // 右(实际)窗格: 该词仅实际存在(新增) → 绿
};

// 计算 expected/actual 的按词差异, 生成左/右两路带标记的文本流。
// 自动裁剪前后公共前缀/后缀; 中间差异区过大时降级为整段染色(红/绿), 保证 O(n·m) 有界。
void computeDiff(const QString &expected, const QString &actual,
				 QVector<DiffRun> *leftRuns, QVector<DiffRun> *rightRuns);

} // namespace difftool

#endif // DIFFTOOL_HPP
