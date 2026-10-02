#include <QApplication>
#include <QMainWindow>
#include <QPushButton>
#include <QLineEdit>
#include <QLabel>
#include <QTextEdit>
#include <QFileDialog>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QWidget>
#include <QFrame>
#include <QShowEvent>
#include <QFontMetrics>
#include <QEvent>
#include <QColor>
#include <QPalette>
#include <QProcess>
#include <QDir>
#include <QFileInfo>
#include <QTextStream>
#include <QPainter>
#include <QPainterPath>
#include <QTemporaryDir>
#include <QScrollBar>
#include <QStandardPaths>
#include <QJsonDocument>
#include <QJsonObject>
#include <QDateTime>
#include <QDialog>
#include <QGroupBox>
#include <QFormLayout>
#include <QDoubleSpinBox>
#include <QKeySequenceEdit>
#include <QShortcut>
#include <QCheckBox>
#include <QSlider>
#include <QListWidget>
#include <QStackedWidget>
#include <QSplitter>
#include <QMessageBox>
#include <QHeaderView>
#include <QTableWidget>
#include <QThread>
#include <QAbstractItemView>
#include <QToolButton>
#include <QMenu>
#include <QRandomGenerator>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QComboBox>
#include <QGroupBox>
#include <QScrollArea>
#include <QSet>

#ifdef Q_OS_WIN
#include <windows.h>
#include <dwmapi.h>
#include <winreg.h>
#endif

#include "md.hpp"
#include "evaluator.hpp"
#include "difftool.hpp"

// 判词 → GUI 显示标签: OK (未评测/跳过) 一律不显示 "OK", 用 "—" 占位
static QString verdictLabel(int verdict)
{
	return (verdict == JudgeVerdict::OK) ? QStringLiteral("—") : JudgeVerdict::toString(verdict);
}


// ==================== 1. DPI 自适应文本框 ====================
class CustomLineEdit : public QLineEdit
{
  public:
	explicit CustomLineEdit(QWidget *parent = nullptr) : QLineEdit(parent)
	{
		updateHeight();
	}
  protected:
	void changeEvent(QEvent *e) override
	{
		if (e->type() == QEvent::FontChange)
		{
			updateHeight();
		}
		QLineEdit::changeEvent(e);
	}
  private:
	void updateHeight()
	{
		QFontMetrics fm(font());
		setFixedHeight(fm.height() + 6);
	}
};

// ==================== 2. 原生绘制的半透卡片 ====================
class CardWidget : public QFrame
{
  public:
	using QFrame::QFrame;
  protected:
	void paintEvent(QPaintEvent *event) override
	{
		Q_UNUSED(event);
		QPainter painter(this);
		painter.setRenderHint(QPainter::Antialiasing);
		bool darkMode = false;
#ifdef Q_OS_WIN
		DWORD value = 1;
		if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"AppsUseLightTheme", RRF_RT_DWORD, NULL, &value, NULL) == ERROR_SUCCESS)
		{
			darkMode = (value == 0);
		}
#endif
		QColor bgColor = darkMode ? QColor(32, 32, 32, 128) : QColor(255, 255, 255, 128);
		QColor borderColor = darkMode ? QColor(80, 80, 80, 128) : QColor(180, 180, 180, 128);
		QPainterPath path;
		path.addRoundedRect(rect().adjusted(0, 0, 0, 0), 6, 6);
		painter.fillPath(path, bgColor);
		painter.setPen(borderColor);
		painter.drawPath(path);
	}
};

// ==================== 3. 应用设置 (跨重启持久化: ./ 优先, AppData 回退, 双写同步) ====================
struct SettingsData
{
	double refFactor = 3.0;	   // 参考机因子 IPC×GHz (参考指令数 = 因子 × 1e8)
	double tleHardScale = 1.5; // TLE 硬线比例 (墙钟 = CPU 软限 × 此值)
	double memHardScale = 1.5; // MEM 硬线比例 (内存硬杀线 = 软限 × 此值)
	QString runHotkey = "F5";
	QString browseHotkey = "Ctrl+O";
	QString settingsHotkey = "Ctrl+,";
};

static QString settingsPortablePath()
{
	return QDir::currentPath() + "/mboj_config.json";
}
static QString settingsAppDataPath()
{
	return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/mboj_config.json";
}

static double settingsSavedAtOf(const QString &path)
{
	QFile f(path);
	if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
		return -1.0;
	QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
	f.close();
	if (!doc.isObject())
		return -1.0;
	return doc.object().value("savedAt").toDouble(-1.0);
}

static SettingsData loadSettings()
{
	SettingsData d;
	QStringList cands;
	const QString p = settingsPortablePath();
	const QString a = settingsAppDataPath();
	if (QFileInfo::exists(p))
		cands << p;
	if (QFileInfo::exists(a))
		cands << a;
	QString best;
	double bestT = -1.0;
	for (const QString &c : cands)
	{
		const double t = settingsSavedAtOf(c);
		if (t > bestT)
		{
			bestT = t;
			best = c;
		}
	}
	if (best.isEmpty())
		return d;
	QFile f(best);
	if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
		return d;
	QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
	f.close();
	d.refFactor = o.value("refFactor").toDouble(3.0);
	d.tleHardScale = o.value("tleHardScale").toDouble(1.5);
	d.memHardScale = o.value("memHardScale").toDouble(1.5);
	d.runHotkey = o.value("runHotkey").toString("F5");
	d.browseHotkey = o.value("browseHotkey").toString("Ctrl+O");
	d.settingsHotkey = o.value("settingsHotkey").toString("Ctrl+,");
	if (d.refFactor <= 0.0)
		d.refFactor = 3.0;
	if (d.tleHardScale <= 0.0)
		d.tleHardScale = 1.5;
	if (d.memHardScale <= 0.0)
		d.memHardScale = 1.5;
	return d;
}

static void saveSettings(const SettingsData &d)
{
	QJsonObject o;
	o["refFactor"] = d.refFactor;
	o["tleHardScale"] = d.tleHardScale;
	o["memHardScale"] = d.memHardScale;
	o["runHotkey"] = d.runHotkey;
	o["browseHotkey"] = d.browseHotkey;
	o["settingsHotkey"] = d.settingsHotkey;
	o["savedAt"] = (double)QDateTime::currentMSecsSinceEpoch();
	const QByteArray ba = QJsonDocument(o).toJson(QJsonDocument::Indented);

	// 主写 ./ ; 失败回退 AppData
	bool primaryOk = false;
	QFile pf(settingsPortablePath());
	if (pf.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate))
	{
		pf.write(ba);
		pf.close();
		primaryOk = true;
	}
	if (!primaryOk)
	{
		QFile af(settingsAppDataPath());
		QDir().mkpath(QFileInfo(settingsAppDataPath()).absolutePath());
		if (af.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate))
		{
			af.write(ba);
			af.close();
		}
	}
	else
	{
		// 双写镜像, 保证只读目录下次启动也能读到最新值
		QFile af(settingsAppDataPath());
		QDir().mkpath(QFileInfo(settingsAppDataPath()).absolutePath());
		if (af.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate))
		{
			af.write(ba);
			af.close();
		}
	}
}

// ==================== 5. 设置子窗口 (仅关闭按钮, 固定大小, 非模态) ====================
class SettingsDialog : public QDialog
{
  public:
	explicit SettingsDialog(SettingsData *data, QWidget *parent = nullptr) : QDialog(parent), m_data(data)
	{
		setWindowTitle("设置");
		setWindowFlags(Qt::Dialog | Qt::WindowCloseButtonHint);
		setWindowModality(Qt::NonModal);

		QVBoxLayout *root = new QVBoxLayout(this);
		root->setContentsMargins(10, 10, 10, 8);
		root->setSpacing(6);

		// 现代风格: 左侧导航 + 右侧内容
		QHBoxLayout *body = new QHBoxLayout();
		body->setSpacing(8);
		m_navList = new QListWidget(this);
		m_navList->setFixedWidth(140);
		m_navList->addItem("评测参数");
		m_navList->addItem("热键");
		body->addWidget(m_navList);

		m_stack = new QStackedWidget(this);
		QWidget *page1 = new QWidget(this);
		QFormLayout *f1 = new QFormLayout(page1);
		f1->setContentsMargins(8, 6, 8, 6);
		m_refFactorSpin = new QDoubleSpinBox(page1);
		m_refFactorSpin->setRange(0.1, 100.0);
		m_refFactorSpin->setDecimals(2);
		m_refFactorSpin->setValue(m_data->refFactor);
		f1->addRow("参考机因子 (IPC×GHz):", m_refFactorSpin);
		m_tleHardSpin = new QDoubleSpinBox(page1);
		m_tleHardSpin->setRange(0.1, 10.0);
		m_tleHardSpin->setDecimals(2);
		m_tleHardSpin->setValue(m_data->tleHardScale);
		f1->addRow("TLE 硬线比例:", m_tleHardSpin);
		m_memHardSpin = new QDoubleSpinBox(page1);
		m_memHardSpin->setRange(0.1, 10.0);
		m_memHardSpin->setDecimals(2);
		m_memHardSpin->setValue(m_data->memHardScale);
		f1->addRow("MEM 硬线比例:", m_memHardSpin);
		m_stack->addWidget(page1);

		QWidget *page2 = new QWidget(this);
		QFormLayout *f2 = new QFormLayout(page2);
		f2->setContentsMargins(8, 6, 8, 6);
		m_runHotEdit = new QKeySequenceEdit(page2);
		m_runHotEdit->setKeySequence(QKeySequence(m_data->runHotkey));
		f2->addRow("开始评测:", m_runHotEdit);
		m_browseHotEdit = new QKeySequenceEdit(page2);
		m_browseHotEdit->setKeySequence(QKeySequence(m_data->browseHotkey));
		f2->addRow("浏览文件:", m_browseHotEdit);
		m_settingsHotEdit = new QKeySequenceEdit(page2);
		m_settingsHotEdit->setKeySequence(QKeySequence(m_data->settingsHotkey));
		f2->addRow("打开设置:", m_settingsHotEdit);
		m_stack->addWidget(page2);

		body->addWidget(m_stack, 1);
		root->addLayout(body);

		QHBoxLayout *btns = new QHBoxLayout();
		QPushButton *defBtn = new QPushButton("恢复默认", this);
		QPushButton *closeBtn = new QPushButton("关闭", this);
		btns->addWidget(defBtn);
		btns->addStretch();
		btns->addWidget(closeBtn);
		root->addLayout(btns);

		setFixedSize(640, 380);
		m_navList->setCurrentRow(0);
		connect(m_navList, &QListWidget::currentRowChanged, m_stack, &QStackedWidget::setCurrentIndex);
		connect(defBtn, &QPushButton::clicked, this,
				[this]()
				{
					SettingsData d;
					m_refFactorSpin->setValue(d.refFactor);
					m_tleHardSpin->setValue(d.tleHardScale);
					m_memHardSpin->setValue(d.memHardScale);
					m_runHotEdit->setKeySequence(QKeySequence(d.runHotkey));
					m_browseHotEdit->setKeySequence(QKeySequence(d.browseHotkey));
					m_settingsHotEdit->setKeySequence(QKeySequence(d.settingsHotkey));
				});
		connect(closeBtn, &QPushButton::clicked, this,
				[this]()
				{
					commit();
					done(QDialog::Accepted);
				});
	}

	void commit()
	{
		m_data->refFactor = m_refFactorSpin->value();
		m_data->tleHardScale = m_tleHardSpin->value();
		m_data->memHardScale = m_memHardSpin->value();
		m_data->runHotkey = m_runHotEdit->keySequence().toString();
		m_data->browseHotkey = m_browseHotEdit->keySequence().toString();
		m_data->settingsHotkey = m_settingsHotEdit->keySequence().toString();
		if (m_data->runHotkey.isEmpty())
			m_data->runHotkey = "F5";
		if (m_data->browseHotkey.isEmpty())
			m_data->browseHotkey = "Ctrl+O";
		if (m_data->settingsHotkey.isEmpty())
			m_data->settingsHotkey = "Ctrl+,";
		saveSettings(*m_data);
	}

  protected:
	void reject() override
	{
		commit();
		QDialog::reject();
	}

  private:
	SettingsData *m_data;
	QListWidget *m_navList;
	QStackedWidget *m_stack;
	QDoubleSpinBox *m_refFactorSpin;
	QDoubleSpinBox *m_tleHardSpin;
	QDoubleSpinBox *m_memHardSpin;
	QKeySequenceEdit *m_runHotEdit;
	QKeySequenceEdit *m_browseHotEdit;
	QKeySequenceEdit *m_settingsHotEdit;
};
// ==================== 6. Mica 核心窗口 ====================
// ==================== 5b. 差异比较窗口 (仿 VS Code, 左正解/右实际, 按词红绿) ====================
class DiffWindow : public QDialog
{
  public:
	explicit DiffWindow(const QString &title, const QString &expected, const QString &actual, const QString &meta = QString(), QWidget *parent = nullptr) : QDialog(parent)
	{
		setWindowTitle(title);
		setWindowFlags(Qt::Dialog | Qt::WindowCloseButtonHint);
		setWindowModality(Qt::NonModal);
		setAttribute(Qt::WA_DeleteOnClose);
		resize(1000, 620);

		QVBoxLayout *v = new QVBoxLayout(this);
		QString legendText = meta.isEmpty() ? QString("红 = 正解独有 · 绿 = 实际独有") : meta + "　　红 = 正解独有 · 绿 = 实际独有";
		QLabel *legend = new QLabel(legendText, this);
		legend->setStyleSheet("color:#888;");
		v->addWidget(legend);

		QVector<difftool::DiffRun> leftRuns, rightRuns;
		difftool::computeDiff(expected, actual, &leftRuns, &rightRuns);

		QSplitter *split = new QSplitter(this);
		split->addWidget(makePane(QStringLiteral("正解输出"), leftRuns, false));
		split->addWidget(makePane(QStringLiteral("实际输出"), rightRuns, true));
		split->setSizes({480, 480});
		v->addWidget(split, 1);
	}

  private:
	// 生成带标题的单侧输出窗格; isRight=true 用绿色(新增), false 用红色(被删)
	static QTextEdit *makePane(const QString &caption, const QVector<difftool::DiffRun> &runs, bool isRight)
	{
		QWidget *box = new QWidget;
		QVBoxLayout *bl = new QVBoxLayout(box);
		bl->setContentsMargins(0, 0, 0, 0);
		bl->setSpacing(2);
		QLabel *cap = new QLabel(caption, box);
		cap->setStyleSheet("font-weight:bold;");
		QTextEdit *te = new QTextEdit(box);
		te->setReadOnly(true);
		te->setLineWrapMode(QTextEdit::NoWrap);
		// 不覆盖字体: 跟随应用全局字号 (系统字号, 主窗等宽字体 Cascadia Code/Consolas)
		bl->addWidget(cap);
		bl->addWidget(te, 1);

		QTextCharFormat plain, del, add;
		del.setBackground(QColor(255, 214, 214)); // 红底
		del.setForeground(QColor(150, 20, 20));
		add.setBackground(QColor(206, 240, 210)); // 绿底
		add.setForeground(QColor(20, 90, 40));
		QTextCursor cur(te->document());
		for (const difftool::DiffRun &r : runs)
		{
			if (isRight ? r.added : r.removed)
				cur.insertText(r.text, isRight ? add : del);
			else
				cur.insertText(r.text, plain);
		}
		return te;
	}
};

// ==================== 5c. 测试点列表窗口 (点开→差异窗口) ====================
class CaseListDialog : public QDialog
{
  public:
	explicit CaseListDialog(const QString &caseName, const QVector<TestCaseResult> &results, QWidget *parent = nullptr) : QDialog(parent), m_results(results)
	{
		setWindowTitle(QStringLiteral("评测详情 — ") + caseName);
		setWindowFlags(Qt::Dialog | Qt::WindowCloseButtonHint);
		setWindowModality(Qt::NonModal);
		setAttribute(Qt::WA_DeleteOnClose);
		resize(680, 440);

		QVBoxLayout *v = new QVBoxLayout(this);
		QLabel *hint = new QLabel(QString("共 %1 个测试点, 单击任意行查看正解/实际输出差异").arg(results.size()), this);
		hint->setStyleSheet("color:#888;");
		v->addWidget(hint);

		// 真表格列: 编号 / 子任务 / CPU时间 / OI时间 / 内存 / 状态 / 得分
		m_table = new QTableWidget(results.size(), 7, this);
		m_table->setHorizontalHeaderLabels({QStringLiteral("编号"), QStringLiteral("子任务"), QStringLiteral("CPU时间(ms)"), QStringLiteral("OI时间(ms)"), QStringLiteral("内存(MB)"), QStringLiteral("状态"), QStringLiteral("得分")});
		m_table->verticalHeader()->setVisible(false);
		m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
		m_table->setSelectionMode(QAbstractItemView::NoSelection); // 不保留蓝色选中驻留标记
		m_table->setAlternatingRowColors(true);
		m_table->horizontalHeader()->setStretchLastSection(false);
		m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
		m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch); // 子任务列自动占满
		m_table->setColumnWidth(0, 50);				// 编号
		m_table->setColumnWidth(2, 90);			// CPU时间
		m_table->setColumnWidth(3, 90);			// OI时间
		m_table->setColumnWidth(4, 80);			// 内存
		m_table->setColumnWidth(5, 56);			// 状态
		m_table->setColumnWidth(6, 56);			// 得分

		for (int i = 0; i < results.size(); ++i)
		{
			const TestCaseResult &r = results[i];
			QString statusStr;
			QColor c(120, 120, 120);
			if (r.verdict == JudgeVerdict::OK && r.score == 0 && r.index > 0)
			{
				statusStr = "WJ";
				c = QColor(160, 160, 160);
			}
			else
			{
				statusStr = verdictLabel(r.verdict);
				switch (r.verdict)
				{
					case JudgeVerdict::AC:
						c = QColor(0, 130, 60);
						break;
					case JudgeVerdict::WA:
						c = QColor(200, 40, 40);
						break;
					case JudgeVerdict::TLE_CPU:
					case JudgeVerdict::TLE_WALL:
					case JudgeVerdict::MLE:
						c = QColor(200, 120, 20);
						break;
					default:
						break;
				}
			}
			QTableWidgetItem *idxItem = new QTableWidgetItem(QString::number(r.index));
			idxItem->setData(Qt::UserRole, r.index);
			idxItem->setTextAlignment(Qt::AlignCenter | Qt::AlignVCenter);
			QTableWidgetItem *subItem = new QTableWidgetItem(QString()); // 子任务预留
			subItem->setTextAlignment(Qt::AlignLeft | Qt::AlignVCenter);
			QTableWidgetItem *cpuItem = new QTableWidgetItem(QString("%1").arg(r.cpuTimeMs, 0, 'f', 1));
			cpuItem->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
			QTableWidgetItem *ojItem = new QTableWidgetItem(QString("%1").arg(r.ojTimeMs, 0, 'f', 1));
			ojItem->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
			QTableWidgetItem *memItem = new QTableWidgetItem(QString("%1").arg(r.peakMemBytes / 1048576.0, 0, 'f', 1));
			memItem->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
			QTableWidgetItem *verdictItem = new QTableWidgetItem(statusStr);
			verdictItem->setForeground(c);
			verdictItem->setTextAlignment(Qt::AlignCenter | Qt::AlignVCenter);
			int sc = r.score > 0 ? r.score : (r.verdict == JudgeVerdict::AC ? 100 : 0);
			QTableWidgetItem *scoreItem = new QTableWidgetItem(r.score > 0 ? QString::number(r.score) : QString());
			scoreItem->setTextAlignment(Qt::AlignCenter | Qt::AlignVCenter);
			if (r.verdict == JudgeVerdict::AC)
				scoreItem->setForeground(QColor(0, 130, 60));
			m_table->setItem(i, 0, idxItem);
			m_table->setItem(i, 1, subItem);
			m_table->setItem(i, 2, cpuItem);
			m_table->setItem(i, 3, ojItem);
			m_table->setItem(i, 4, memItem);
			m_table->setItem(i, 5, verdictItem);
			m_table->setItem(i, 6, scoreItem);
		}
		connect(m_table, &QTableWidget::cellClicked, this,
				[this](int row, int)
				{
					if (row < 0 || row >= m_table->rowCount())
						return;
					QTableWidgetItem *it = m_table->item(row, 0);
					if (!it)
						return;
					const int idx = it->data(Qt::UserRole).toInt();
					for (const TestCaseResult &r : m_results)
					{
						if (r.index != idx)
							continue;
						const QString title = QString("测试点 %1 — %2 [%3]").arg(r.index).arg(r.inputFile).arg(verdictLabel(r.verdict));
						const QString meta = QString("OJ %1 ms · 峰值 %2 MB · CPU %3 ms · 得分 %4").arg(r.ojTimeMs, 0, 'f', 1).arg(r.peakMemBytes / 1048576.0, 0, 'f', 1).arg(r.cpuTimeMs, 0, 'f', 1).arg(r.score);
						DiffWindow *w = new DiffWindow(title, r.expectedOutput, r.actualOutput, meta, this);
						w->show();
					}
				});
		v->addWidget(m_table, 1);
	}

  private:
	QVector<TestCaseResult> m_results;
	QTableWidget *m_table;
};

// ==================== 批量评测结果窗口 ====================
class BatchResultsDialog : public QDialog
{
  public:
	explicit BatchResultsDialog(const QString &title, const QVector<BatchContestantResult> &contestants, QWidget *parent = nullptr)
		: QDialog(parent), m_contestants(contestants)
	{
		setWindowTitle(title);
		setWindowFlags(Qt::Dialog | Qt::WindowCloseButtonHint);
		setWindowModality(Qt::NonModal);
		setAttribute(Qt::WA_DeleteOnClose);
		resize(820, 620);

		QVBoxLayout *v = new QVBoxLayout(this);
		v->setContentsMargins(8, 8, 8, 6);
		v->setSpacing(4);

		m_progressLabel = new QLabel(this);
		m_progressLabel->setStyleSheet("color:#888;");
		v->addWidget(m_progressLabel);

		m_tree = new QTreeWidget(this);
		m_tree->header()->setVisible(false);
		m_tree->setHeaderLabels({QStringLiteral("选手 / 题目")});
		m_tree->setEditTriggers(QAbstractItemView::NoEditTriggers);
		m_tree->setSelectionMode(QAbstractItemView::NoSelection);
		m_tree->setColumnWidth(0, 460);

		// 填充树: 选手 → 各题目 (默认展开选手, 折叠题目)
		for (int ci = 0; ci < contestants.size(); ++ci)
		{
			const BatchContestantResult &cr = contestants[ci];
			QTreeWidgetItem *contItem = new QTreeWidgetItem(m_tree);
			contItem->setText(0, cr.name);
			contItem->setData(0, Qt::UserRole, ci);

			if (!cr.found)
			{
				QTreeWidgetItem *missItem = new QTreeWidgetItem(contItem);
				missItem->setText(0, QStringLiteral("  [目录不存在]"));
				missItem->setForeground(0, QColor(160, 160, 160));
				continue;
			}

			for (int pi = 0; pi < cr.problems.size(); ++pi)
			{
				const BatchProblemResult &pr = cr.problems[pi];
				QTreeWidgetItem *probItem = new QTreeWidgetItem(contItem);
				probItem->setData(0, Qt::UserRole, pi);

				if (!pr.srcFound)
				{
					probItem->setText(0, QStringLiteral("  %1: 未找到").arg(pr.problemName));
					probItem->setForeground(0, QColor(160, 160, 160));
					continue;
				}

				QString scoreStr = pr.scoreError ? " [测试点编制错误]"
												 : QString("  得分 %1%").arg(pr.score);
				probItem->setText(0, QStringLiteral("  %1: %2%3")
										 .arg(pr.problemName, JudgeVerdict::toString(pr.verdict), scoreStr));
				probItem->setForeground(0, verdictColor(pr.verdict));

				// 内联详情表格 (默认折叠, 展开题目时显示)
				QTableWidget *tbl = new QTableWidget(pr.cases.size(), 7, this);
				tbl->setHorizontalHeaderLabels({QStringLiteral("编号"), QStringLiteral("子任务"), QStringLiteral("CPU(ms)"), QStringLiteral("OI(ms)"), QStringLiteral("内存(MB)"), QStringLiteral("状态"), QStringLiteral("得分")});
				tbl->verticalHeader()->setVisible(false);
				tbl->setEditTriggers(QAbstractItemView::NoEditTriggers);
				tbl->setSelectionMode(QAbstractItemView::NoSelection);
				tbl->horizontalHeader()->setStretchLastSection(true);
				tbl->setColumnWidth(0, 48);
				tbl->setColumnWidth(2, 72);
				tbl->setColumnWidth(3, 72);
				tbl->setColumnWidth(4, 72);
				tbl->setColumnWidth(5, 54);
				tbl->setColumnWidth(6, 50);
				tbl->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
				for (int ti = 0; ti < pr.cases.size(); ++ti)
				{
					const TestCaseResult &r = pr.cases[ti];
					QString statusStr = verdictLabel(r.verdict);
					QColor sc = verdictColor(r.verdict);
					for (int col = 0; col < 7; ++col)
					{
						QTableWidgetItem *it = new QTableWidgetItem();
						switch (col)
						{
							case 0: it->setText(QString::number(r.index)); break;
							case 1: it->setText(QString()); break;
							case 2: it->setText(QString("%1").arg(r.cpuTimeMs, 0, 'f', 1)); break;
							case 3: it->setText(QString("%1").arg(r.ojTimeMs, 0, 'f', 1)); break;
							case 4: it->setText(QString("%1").arg(r.peakMemBytes / 1048576.0, 0, 'f', 1)); break;
							case 5: it->setText(statusStr); break;
							case 6: it->setText(r.score > 0 ? QString::number(r.score) : QString()); break;
						}
						it->setTextAlignment(Qt::AlignCenter | Qt::AlignVCenter);
						if (col == 5 || col == 6)
							it->setForeground(sc);
						tbl->setItem(ti, col, it);
					}
				}
				probItem->setExpanded(false); // 默认折叠
				m_tree->setItemWidget(probItem, 0, tbl);
				// 点击表格行 → 打开与普通模式相同的 DiffWindow
				connect(tbl, &QTableWidget::cellClicked, this,
						[this, tbl, ci, pi](int row, int)
						{
							if (row < 0 || row >= tbl->rowCount())
								return;
							if (ci < 0 || ci >= (int)m_contestants.size())
								return;
							const BatchContestantResult &cr = m_contestants[ci];
							if (pi < 0 || pi >= (int)cr.problems.size())
								return;
							const BatchProblemResult &pr = cr.problems[pi];
							if (row >= (int)pr.cases.size())
								return;
							const TestCaseResult &r = pr.cases[row];
							const QString title = QString("测试点 %1 — %2 [%3]").arg(r.index).arg(r.inputFile).arg(verdictLabel(r.verdict));
							const QString meta = QString("OJ %1 ms · 峰值 %2 MB · CPU %3 ms · 得分 %4")
													 .arg(r.ojTimeMs, 0, 'f', 1)
													 .arg(r.peakMemBytes / 1048576.0, 0, 'f', 1)
													 .arg(r.cpuTimeMs, 0, 'f', 1)
													 .arg(r.score);
							auto *w = new DiffWindow(title, r.expectedOutput, r.actualOutput, meta, this);
							w->show();
						});
			}
		}
		m_tree->expandAll(); // 选手节点默认展开

		connect(m_tree, &QTreeWidget::itemExpanded, this,
				[this](QTreeWidgetItem *item)
				{
					if (!item || !item->parent())
						return;
					int pi = item->data(0, Qt::UserRole).toInt();
					if (pi < 0)
						return;
					int ci = item->parent()->data(0, Qt::UserRole).toInt();
					if (ci < 0 || ci >= (int)m_contestants.size())
						return;
					const BatchContestantResult &cr = m_contestants[ci];
					if (pi >= (int)cr.problems.size() || !cr.problems[pi].srcFound)
						return;
					const BatchProblemResult &pr = cr.problems[pi];
					QTableWidget *tbl = qobject_cast<QTableWidget *>(m_tree->itemWidget(item, 0));
					if (!tbl)
						return;
					if (tbl->rowCount() != pr.cases.size())
						rebuildInlineTable(item, pr, ci, pi);
					else
					{
						for (int ti = 0; ti < pr.cases.size(); ++ti)
						{
							const TestCaseResult &r = pr.cases[ti];
							QTableWidgetItem *vItem = tbl->item(ti, 5);
							if (vItem)
							{
								vItem->setText(verdictLabel(r.verdict));
								vItem->setForeground(verdictColor(r.verdict));
							}
							QTableWidgetItem *sItem = tbl->item(ti, 6);
							if (sItem && r.score > 0)
							{
								sItem->setText(QString::number(r.score));
								sItem->setForeground(verdictColor(r.verdict));
							}
						}
					}
				});

		updateProgressLabel();
		v->addWidget(m_tree, 1);
	}

	// 外部调用: 刷新进度标签
	void setProgress(int completed, int total)
	{
		m_completedCases = completed;
		m_totalCases = total;
		updateProgressLabel();
	}

  private:
	static QColor verdictColor(int verdict)
	{
		switch (verdict)
		{
			case JudgeVerdict::AC:
				return QColor(0, 130, 60);
			case JudgeVerdict::WA:
				return QColor(200, 40, 40);
			case JudgeVerdict::TLE_CPU:
			case JudgeVerdict::TLE_WALL:
			case JudgeVerdict::MLE:
				return QColor(200, 120, 20);
			case JudgeVerdict::CE:
				return QColor(180, 80, 20);
			default:
				return QColor(120, 120, 120);
		}
	}

	void updateProgressLabel()
	{
		if (m_totalCases <= 0)
		{
			m_progressLabel->setText(QStringLiteral("共 %1 位选手").arg(m_contestants.size()));
		}
		else
		{
			m_progressLabel->setText(QStringLiteral("已完整 %1/%2 测试点  |  共 %3 位选手")
											 .arg(m_completedCases)
											 .arg(m_totalCases)
											 .arg(m_contestants.size()));
		}
	}

	void rebuildInlineTable(QTreeWidgetItem *probItem, const BatchProblemResult &pr, int ci, int pi)
	{
		QTableWidget *oldTbl = qobject_cast<QTableWidget *>(m_tree->itemWidget(probItem, 0));
		if (oldTbl)
		{
			m_tree->removeItemWidget(probItem, 0);
			oldTbl->deleteLater();
		}
		QTableWidget *tbl = new QTableWidget(pr.cases.size(), 7, this);
		tbl->setHorizontalHeaderLabels({QStringLiteral("编号"), QStringLiteral("子任务"), QStringLiteral("CPU(ms)"), QStringLiteral("OI(ms)"), QStringLiteral("内存(MB)"), QStringLiteral("状态"), QStringLiteral("得分")});
		tbl->verticalHeader()->setVisible(false);
		tbl->setEditTriggers(QAbstractItemView::NoEditTriggers);
		tbl->setSelectionMode(QAbstractItemView::NoSelection);
		tbl->horizontalHeader()->setStretchLastSection(true);
		tbl->setColumnWidth(0, 48);
		tbl->setColumnWidth(2, 72);
		tbl->setColumnWidth(3, 72);
		tbl->setColumnWidth(4, 72);
		tbl->setColumnWidth(5, 54);
		tbl->setColumnWidth(6, 50);
		tbl->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
		for (int ti = 0; ti < pr.cases.size(); ++ti)
		{
			const TestCaseResult &r = pr.cases[ti];
			QString statusStr = verdictLabel(r.verdict);
			QColor sc = verdictColor(r.verdict);
			for (int col = 0; col < 7; ++col)
			{
				QTableWidgetItem *it = new QTableWidgetItem();
				switch (col)
				{
					case 0: it->setText(QString::number(r.index)); break;
					case 1: it->setText(QString()); break;
					case 2: it->setText(QString("%1").arg(r.cpuTimeMs, 0, 'f', 1)); break;
					case 3: it->setText(QString("%1").arg(r.ojTimeMs, 0, 'f', 1)); break;
					case 4: it->setText(QString("%1").arg(r.peakMemBytes / 1048576.0, 0, 'f', 1)); break;
					case 5: it->setText(statusStr); break;
					case 6: it->setText(r.score > 0 ? QString::number(r.score) : QString()); break;
				}
				it->setTextAlignment(Qt::AlignCenter | Qt::AlignVCenter);
				if (col == 5 || col == 6)
					it->setForeground(sc);
				tbl->setItem(ti, col, it);
			}
		}
		m_tree->setItemWidget(probItem, 0, tbl);
		// 记录选手/题目索引供点击处理
		probItem->setData(0, Qt::UserRole + 1, pi);
		connect(tbl, &QTableWidget::cellClicked, this,
				[this, tbl, ci, pi](int row, int)
				{
					if (row < 0 || row >= tbl->rowCount())
						return;
					if (ci < 0 || ci >= (int)m_contestants.size())
						return;
					const BatchContestantResult &cr = m_contestants[ci];
					if (pi < 0 || pi >= (int)cr.problems.size())
						return;
					const BatchProblemResult &pr = cr.problems[pi];
					if (row >= (int)pr.cases.size())
						return;
					const TestCaseResult &r = pr.cases[row];
					const QString title = QString("测试点 %1 — %2 [%3]").arg(r.index).arg(r.inputFile).arg(verdictLabel(r.verdict));
					const QString meta = QString("OJ %1 ms · 峰值 %2 MB · CPU %3 ms · 得分 %4")
											 .arg(r.ojTimeMs, 0, 'f', 1)
											 .arg(r.peakMemBytes / 1048576.0, 0, 'f', 1)
											 .arg(r.cpuTimeMs, 0, 'f', 1)
											 .arg(r.score);
					auto *w = new DiffWindow(title, r.expectedOutput, r.actualOutput, meta, this);
					w->show();
				});
	}

	QVector<BatchContestantResult> m_contestants;
	QTreeWidget *m_tree;
	QLabel *m_progressLabel;
	int m_completedCases = 0;
	int m_totalCases = 0;
};

// ==================== 批量评测异步工作线程 ====================
class BatchEvalWorker : public QObject
{
	Q_OBJECT
  public:
	explicit BatchEvalWorker(EvaluatorCore *core, const QString &baseDir, const QString &flags, int coreId,
							 const JudgeLimits &limits, const QVector<BatchEvalProblem> &problems,
							 bool calibrationNeeded, QObject *parent = nullptr)
		: QObject(parent), m_core(core), m_baseDir(baseDir), m_flags(flags), m_coreId(coreId),
		  m_limits(limits), m_problems(problems), m_calibrationNeeded(calibrationNeeded)
	{
	}

  public slots:
	void run()
	{
		bool ok = m_core->batchEvaluate(m_baseDir, m_flags, m_coreId, m_limits,
										m_problems, m_results, m_output, m_calibrationNeeded,
										&m_conflictDetected,
										[this](int problemIdx, int totalProblems, int completedCases)
										{
											emit progress(problemIdx, totalProblems, completedCases);
										});
		emit finished(ok, m_conflictDetected, m_output, m_results);
	}

  signals:
	void finished(bool ok, bool conflictDetected, const QString &output, const QVector<BatchContestantResult> &results);
	void progress(int problemIdx, int totalProblems, int completedCases);

  private:
	EvaluatorCore *m_core;
	QString m_baseDir;
	QString m_flags;
	int m_coreId;
	JudgeLimits m_limits;
	QVector<BatchEvalProblem> m_problems;
	bool m_calibrationNeeded;
	bool m_conflictDetected = false;
	QString m_output;
	QVector<BatchContestantResult> m_results;
};

// ==================== 6. Mica 核心窗口 ====================
class MicaWindow : public QMainWindow
{
  public:
	MicaWindow(QWidget *parent = nullptr) : QMainWindow(parent)
	{
		setWindowTitle("MB 评测器");
		resize(920, 680);
		setAttribute(Qt::WA_TranslucentBackground);
		setAttribute(Qt::WA_OpaquePaintEvent);
		m_settings = loadSettings();

		QWidget *central = new QWidget(this);
		setCentralWidget(central);
		central->setAttribute(Qt::WA_TranslucentBackground);

		QVBoxLayout *mainLayout = new QVBoxLayout(central);
		mainLayout->setContentsMargins(8, 8, 8, 8);
		mainLayout->setSpacing(4);

		m_cardWidget = new CardWidget(this);
		QVBoxLayout *cardLayout = new QVBoxLayout(m_cardWidget);
		cardLayout->setContentsMargins(10, 8, 10, 8);
		cardLayout->setSpacing(4);

		m_outputEdit = new QTextEdit(this);
		m_outputEdit->setReadOnly(true);
		// 结果区按行滚动 (匹配 Windows 默认 3 行/格)
		m_outputEdit->verticalScrollBar()->setSingleStep(m_outputEdit->fontMetrics().height());

		QHBoxLayout *pathLayout = new QHBoxLayout();
		pathLayout->setSpacing(4);
		QLabel *srcLabel = new QLabel("源文件:", this);
		m_srcLabel = srcLabel;
		pathLayout->addWidget(srcLabel);
		m_filePathEdit = new CustomLineEdit(this);
		m_filePathEdit->setPlaceholderText("请选择 .cpp 源文件");
		m_filePathEdit->setReadOnly(false);
		connect(m_filePathEdit, &CustomLineEdit::editingFinished, this,
				[this]()
				{
					QString text = m_filePathEdit->text().trimmed();
					if (QFileInfo::exists(text))
					{
						m_currentSource = text;
						m_runBtn->setEnabled(true);
					}
				});
		m_browseBtn = new QPushButton("浏览", this);
		m_browseBtn->setToolTip("使用文件资源管理器选择文件.");
		connect(m_browseBtn, &QPushButton::clicked, this,
				[this]()
				{
					QString file = QFileDialog::getOpenFileName(this, "选择 C++ 源文件", "", "C++ 文件 (*.cpp);;所有文件 (*.*)");
					if (!file.isEmpty())
					{
						m_filePathEdit->setText(file);
						m_runBtn->setEnabled(true);
						m_currentSource = file;
					}
				});
		pathLayout->addWidget(m_filePathEdit, 1);
		pathLayout->addWidget(m_browseBtn);

		QHBoxLayout *paramLayout = new QHBoxLayout();
		paramLayout->setSpacing(4);
		QLabel *flagsLabel = new QLabel("编译参数:", this);
		flagsLabel->setToolTip("传给编译器的参数,例如 -std=c++17 -O2 -Wall.");
		m_flagsEdit = new CustomLineEdit(this);
		m_flagsEdit->setText("-std=c++17 -O2 -Wall");
		m_flagsEdit->setToolTip(flagsLabel->toolTip());
		QLabel *coreLabel = new QLabel("核心:", this);
		coreLabel->setToolTip("把被评测程序绑定的 CPU 核心编号.\n"
							  "输入 1~N 对应第 1~N 个逻辑处理器.\n"
							  "-1 = 不绑定,由系统调度.");
		m_coreEdit = new CustomLineEdit(this);
		m_coreEdit->setText("-1");
		m_coreEdit->setFixedWidth(60);
		m_coreEdit->setToolTip(coreLabel->toolTip());
		m_runBtn = new QPushButton("开始评测", this);
		m_runBtn->setToolTip("编译并运行当前 C++ 源文件,自动探测同目录下与源文件同名的测试组\n"
							 "(aaa-N.in / aaa-N.out 或 aaa_N.in / aaa_N.out, N=1..100),\n"
							 "逐个评测并输出汇总表格与综合评价.");
		m_runBtn->setEnabled(false);
		m_settingsBtn = new QPushButton("设置", this);
		m_settingsBtn->setToolTip("打开设置 (参考机因子/硬线比例/热键).");
		connect(m_settingsBtn, &QPushButton::clicked, this, [this]() { openSettings(); });
		connect(m_runBtn, &QPushButton::clicked, this,
				[this]()
				{
					if (m_currentSource.isEmpty())
						return;
					QString flags = m_flagsEdit->text();
					if (flags.isEmpty())
						flags = "-std=c++17 -O2 -Wall";
					int rawCore = m_coreEdit->text().toInt(); // 用户输入:1 起
					int core = rawCore;
					if (core > 0)
						core -= 1; // 内部:0 起
					if (core < -1)
						core = -1;

					m_runBtn->setEnabled(false);
					// 不清屏:保留上次测评结果供对比

					appendOutput("==================== 评测开始 ====================\n");
					appendOutput("文件:" + m_currentSource + "\n");
					appendOutput("编译参数:" + flags + "\n");
					appendOutput("绑核:" + QString(rawCore == -1 ? "不绑(自适应)" : QString::number(rawCore)) + "\t");

					double refFactor = m_refFactorEdit->text().toDouble();
					if (refFactor <= 0.0)
						refFactor = myd::kDefaultRefFactor;
					if (refFactor != m_lastRefFactor)
					{
						refreshCalibration();
					}
					else
					{
						appendOutput(
							QString("速度因子:%1  (参考机 %2 指令/秒)\n").arg(myd::OJTimer::getInstance().getSpeedFactor(), 0, 'f', 4).arg(myd::OJTimer::getInstance().getRefIPS(), 0, 'f', 2));
					}

					JudgeLimits limits;
					limits.ojLimitMs = m_ojLimitEdit->text().toDouble();
					limits.memLimitMB = m_memLimitEdit->text().toULongLong();
					limits.tleHardScale = m_settings.tleHardScale;
					limits.memHardScale = m_settings.memHardScale;
					if (limits.ojLimitMs <= 0.0)
						limits.ojLimitMs = 1000.0;
					if (limits.memLimitMB == 0)
						limits.memLimitMB = 256;
					appendOutput(QString("OJ时限:%1 ms\t内存限制:%2 MB\n").arg(limits.ojLimitMs, 0, 'f', 0).arg(limits.memLimitMB));

					// 多组评测: 探测 aaa-1.in/aaa_2.out 等 (最多 100 组), 逐组运行并汇总表格
					QVector<TestCaseResult> results;
					QString compileOut, tableOut;
					bool evalOk = m_core->evaluateGroups(m_currentSource, flags, core, limits, compileOut, tableOut, results);
					m_lastResults = results;
					m_lastCaseBase = QFileInfo(m_currentSource).baseName();
					m_hasResults = true;
					appendOutput(compileOut);
					if (!evalOk)
					{
						appendOutput("编译错误 (CE)\n");
						m_runBtn->setEnabled(true);
						return;
					}
					appendResultTable(results);

					appendOutput("\n==================== 评测结束 ====================\n\n");
					m_runBtn->setEnabled(true);
				});

		paramLayout->addWidget(flagsLabel);
		paramLayout->addWidget(m_flagsEdit, 1);
		paramLayout->addWidget(coreLabel);
		paramLayout->addWidget(m_coreEdit);
		paramLayout->addStretch();

		QHBoxLayout *limitLayout = new QHBoxLayout();
		limitLayout->setSpacing(4);
		QLabel *limitLabel = new QLabel("OJ时限(ms):", this);
		m_ojLimitEdit = new CustomLineEdit(this);
		m_ojLimitEdit->setText("1000");
		m_ojLimitEdit->setFixedWidth(64);
		QLabel *memLabel = new QLabel("内存(MB):", this);
		m_memLimitEdit = new CustomLineEdit(this);
		m_memLimitEdit->setText("256");
		m_memLimitEdit->setFixedWidth(56);
		QLabel *refLabel = new QLabel("参考机因子:", this);
		m_refFactorEdit = new CustomLineEdit(this);
		m_refFactorEdit->setText("3");
		m_refFactorEdit->setFixedWidth(48);
		m_calibBtn = new QPushButton("重新校准", this);
		connect(m_calibBtn, &QPushButton::clicked, this, [this]() { refreshCalibration(); });
		m_detailBtn = new QPushButton("评测详情", this);
		m_detailBtn->setToolTip("查看最近一次评测各测试点的正解/实际输出差异 (按词红绿).");
		connect(m_detailBtn, &QPushButton::clicked, this, [this]() { openDetails(); });

		// 参数说明 (悬停提示)
		limitLabel->setToolTip("题目标准时限(ms),以参考机刻度计.\n"
							   "本地等效时限 = 时限 / 速度因子,\n"
							   "超过即判 TLE-CPU.");
		memLabel->setToolTip("内存软限(MB). 峰值专用内存超过该值判 MLE.\n"
							 "内存硬杀线 = 软限 × MEM硬线比例(设置中).");
		refLabel->setToolTip("参考机因子 = IPC × GHz, 参考指令数 = 因子 × 1e8 条/秒.\n"
							 "默认 3 (等价 IPC=1 × GHz=3).");
		m_calibBtn->setToolTip("用上方参考机因子重新测量本机 4 个域(整型/浮点/内存/分支)\n"
							   "的指令吞吐并重算综合速度因子.");
		m_ojLimitEdit->setToolTip(limitLabel->toolTip());
		m_memLimitEdit->setToolTip(memLabel->toolTip());
		m_refFactorEdit->setToolTip(refLabel->toolTip());

		limitLayout->addWidget(limitLabel);
		limitLayout->addWidget(m_ojLimitEdit);
		limitLayout->addWidget(memLabel);
		limitLayout->addWidget(m_memLimitEdit);
		limitLayout->addWidget(refLabel);
		limitLayout->addWidget(m_refFactorEdit);
		limitLayout->addStretch();

		// 批量模式文件夹选择行 (默认隐藏, 位于顶部)
		m_batchFolderContainer = new QWidget(this);
		m_batchFolderRow = new QHBoxLayout(m_batchFolderContainer);
		m_batchFolderRow->setContentsMargins(0, 0, 0, 0);
		m_batchFolderRow->setSpacing(4);
		QLabel *batchDirLabel = new QLabel("选手目录:", m_batchFolderContainer);
		batchDirLabel->setToolTip("选择包含多个选手子文件夹的主目录.\n"
								  "子文件夹名即选手名称, 每个选手目录内为结构相同的题目文件集合.");
		m_batchFolderEdit = new CustomLineEdit(m_batchFolderContainer);
		m_batchFolderEdit->setPlaceholderText("请选择包含选手子文件夹的主目录");
		m_batchFolderEdit->setReadOnly(true);
		m_batchFolderEdit->setToolTip(batchDirLabel->toolTip());
		m_batchBrowseBtn = new QPushButton("浏览", m_batchFolderContainer);
		m_batchBrowseBtn->setToolTip("使用文件资源管理器选择选手目录.");
		connect(m_batchBrowseBtn, &QPushButton::clicked, this,
				[this]()
				{
					QString dir = QFileDialog::getExistingDirectory(this, "选择选手目录", "");
					if (!dir.isEmpty())
					{
						m_batchFolderEdit->setText(dir);
						m_batchBaseDir = dir;
						updateBatchRunBtnState();
					}
				});
		m_batchFolderRow->addWidget(batchDirLabel);
		m_batchFolderRow->addWidget(m_batchFolderEdit, 1);
		m_batchFolderRow->addWidget(m_batchBrowseBtn);
		m_batchFolderContainer->setVisible(false);

		cardLayout->addWidget(m_batchFolderContainer);
		cardLayout->addLayout(pathLayout);
		cardLayout->addLayout(paramLayout);
		cardLayout->addLayout(limitLayout);
		cardLayout->addWidget(m_outputEdit, 1);

		// 操作按钮聚拢右下角 (次要动作在左, 主动作在右)
		QHBoxLayout *buttonRow = new QHBoxLayout();
		buttonRow->setSpacing(8);
		buttonRow->addStretch();
		buttonRow->addWidget(m_detailBtn);
		m_modeBtn = new QToolButton(this);
		m_modeBtn->setText("评测模式");
		m_modeBtn->setPopupMode(QToolButton::MenuButtonPopup);
		m_modeBtn->setToolTip("切换评测模式: 普通 / 批量");
		m_modeMenu = new QMenu(this);
		m_modeMenu->addAction("普通", this, [this]() { setMode(false); });
		m_modeMenu->addAction("批量", this, [this]() { setMode(true); });
		m_modeNormal = m_modeMenu->actions().at(0);
		m_modeBatch  = m_modeMenu->actions().at(1);
		m_modeNormal->setCheckable(true);
		m_modeBatch->setCheckable(true);
		updateModeCheckmarks();
		m_modeBtn->setMenu(m_modeMenu);
		// 统一按钮高度
		int btnH = m_runBtn->height();
		m_modeBtn->setFixedHeight(btnH);
		m_calibBtn->setFixedHeight(btnH);
		m_settingsBtn->setFixedHeight(btnH);
		buttonRow->addWidget(m_modeBtn);
		buttonRow->addWidget(m_calibBtn);
		buttonRow->addWidget(m_settingsBtn);
		buttonRow->addWidget(m_runBtn);
		cardLayout->addLayout(buttonRow);
		mainLayout->addWidget(m_cardWidget);

		QString exeDir = QCoreApplication::applicationDirPath();
		m_core = new EvaluatorCore(exeDir);
		applySettings();
		refreshCalibration();
		// 初始化日志文件
		initLog();
	}

	~MicaWindow()
	{
		if (m_logFile)
		{
			m_logFile->close();
			delete m_logFile;
			m_logFile = nullptr;
		}
		delete m_core;
	}

	void initLog()
	{
		if (m_logFile)
		{
			m_logFile->close();
			delete m_logFile;
			m_logFile = nullptr;
		}
		QString workDir = QCoreApplication::applicationDirPath() + "/evaluator_work_" + QString::number(QRandomGenerator::global()->bounded(1000000, 9999999));
		QDir().mkpath(workDir);
		m_logFilePath = workDir + "/record.log";
		m_logFile = new QFile(m_logFilePath);
		m_logFile->open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Append);
	}

  protected:
	bool nativeEvent(const QByteArray &eventType, void *message, qintptr *result) override
	{
#ifdef Q_OS_WIN
		if (eventType == "windows_generic_MSG")
		{
			MSG *msg = reinterpret_cast<MSG *>(message);
			if (msg->message == WM_ERASEBKGND)
			{
				*result = 1;
				return true;
			}
		}
#endif
		return QMainWindow::nativeEvent(eventType, message, result);
	}
	void showEvent(QShowEvent *event) override
	{
		QMainWindow::showEvent(event);
		enableMica();
	}

  private:
	CustomLineEdit *m_filePathEdit;
	QPushButton *m_browseBtn;
	CustomLineEdit *m_flagsEdit;
	CustomLineEdit *m_coreEdit;
	QPushButton *m_runBtn;
	QLabel *m_srcLabel = nullptr;
	CustomLineEdit *m_ojLimitEdit;
	CustomLineEdit *m_memLimitEdit;
	CustomLineEdit *m_refFactorEdit;
	QPushButton *m_calibBtn;
	QPushButton *m_detailBtn;
	QTextEdit *m_outputEdit;
	QPushButton *m_settingsBtn;
	QShortcut *m_runShortcut = nullptr;
	QShortcut *m_browseShortcut = nullptr;
	QShortcut *m_settingsShortcut = nullptr;
	CardWidget *m_cardWidget = nullptr;
	SettingsData m_settings;
	QString m_currentSource;
	double m_lastRefFactor = myd::kDefaultRefFactor;
	QVector<TestCaseResult> m_lastResults; // 最近一次评测的测试点结果 (供评测详情)
	QString m_lastCaseBase;				   // 最近评测源文件基名 (窗口标题用)
	bool m_hasResults = false;			   // 是否已产生评测结果
	EvaluatorCore *m_core;

	bool m_batchMode = false;
	QString m_batchBaseDir;
	QAction *m_modeNormal = nullptr; // 菜单 "普通" 选项 (带 √)
	QAction *m_modeBatch  = nullptr; // 菜单 "批量" 选项 (带 √)
	QVector<BatchEvalProblem> m_batchProblems;
	QVector<BatchContestantResult> m_batchResults;
	BatchResultsDialog *m_batchResultsDialog = nullptr; // 复用已有弹窗, 避免重复创建
	QToolButton *m_modeBtn = nullptr;
	QMenu *m_modeMenu = nullptr;
	QHBoxLayout *m_batchFolderRow = nullptr;
	QWidget *m_batchFolderContainer = nullptr;
	CustomLineEdit *m_batchFolderEdit = nullptr;
	QPushButton *m_batchBrowseBtn = nullptr;

	// 批量评测异步执行
	QThread *m_batchThread = nullptr;
	BatchEvalWorker *m_batchWorker = nullptr;
	QString m_logFilePath;				 // 日志文件路径 evaluator_work_{rand}/record.log
	QFile *m_logFile = nullptr;			 // 日志文件句柄

	void updateBatchRunBtnState()
	{
		m_runBtn->setEnabled(!m_batchBaseDir.isEmpty() && m_batchMode);
	}

	void refreshCalibration()
	{
		double refFactor = m_refFactorEdit->text().toDouble();
		if (refFactor <= 0.0)
			refFactor = myd::kDefaultRefFactor;
		int rawCore = m_coreEdit->text().toInt();
		int core = rawCore;
		if (core > 0)
			core -= 1; // 1起→0起
		if (core < -1)
			core = -1;
		m_lastRefFactor = refFactor;

		appendOutput("==================== CPU校准 ====================\n");
		appendOutput(QString("绑核:%1\n").arg(rawCore < 0 ? "不绑(自适应)" : QString::number(rawCore)));
		myd::OJTimerResult res = myd::OJTimer::getInstance().doCalibrate(core, refFactor);
		appendOutput(QString("参考机因子:%1 (IPC×GHz), 参考指令数 = %2 指令/秒\n").arg(refFactor, 0, 'f', 3).arg(res.refIPS, 0, 'f', 3));
		static const char *const dom[] = {"整型", "浮点", "内存", "分支"};
		for (int d = 0; d < 4; ++d)
		{
			appendOutput(QString("  %1:IPS=%2e9  本地CPU=%3ms  因子=%4\n").arg(dom[d]).arg(res.domainIPS[d] / 1e9, 0, 'f', 4).arg(res.domainCPUMs[d], 0, 'f', 1).arg(res.domainFactor[d], 0, 'f', 4));
		}
		appendOutput(QString("综合速度因子:%1\t").arg(res.speedFactor, 0, 'f', 4));
		appendOutput(QString("校准耗时:%1 ms%2\t").arg(res.calibWallMs, 0, 'f', 0).arg(res.stable ? "" : "  (警告:校准结果异常)"));
		appendOutput(QString("实测综合 IPS:%1e9\t").arg(res.refIPS * res.speedFactor / 1e9, 0, 'f', 4));
		appendOutput("\n==================== 校准结束 ====================\n\n");
	}

	void applySettings()
	{
		applyPaletteTheme(isDarkMode());
		applyShortcuts();
	}

	void applyShortcuts()
	{
		if (!m_runShortcut)
		{
			m_runShortcut = new QShortcut(this);
			connect(m_runShortcut, &QShortcut::activated, this,
					[this]()
					{
						if (m_runBtn->isEnabled())
							m_runBtn->click();
					});
		}
		if (!m_browseShortcut)
		{
			m_browseShortcut = new QShortcut(this);
			connect(m_browseShortcut, &QShortcut::activated, this, [this]() { m_browseBtn->click(); });
		}
		if (!m_settingsShortcut)
		{
			m_settingsShortcut = new QShortcut(this);
			connect(m_settingsShortcut, &QShortcut::activated, this, [this]() { openSettings(); });
		}
		m_runShortcut->setKey(QKeySequence(m_settings.runHotkey));
		m_browseShortcut->setKey(QKeySequence(m_settings.browseHotkey));
		m_settingsShortcut->setKey(QKeySequence(m_settings.settingsHotkey));
	}

	void openSettings()
	{
		SettingsDialog *dlg = new SettingsDialog(&m_settings, this);
		connect(dlg, &QDialog::finished, this, [this](int) { applySettings(); });
		dlg->setAttribute(Qt::WA_DeleteOnClose);
		dlg->show();
	}

	void openDetails()
	{
		if (m_batchMode)
		{
			// 允许在批量评测进行中查看当前结果
			if (m_batchResults.isEmpty() && !m_batchThread)
			{
				QMessageBox::information(this, "评测详情", "尚无批量评测结果。请先点击「批量评测」后再查看详情。");
				return;
			}
			if (m_batchResultsDialog)
			{
				m_batchResultsDialog->close();
				m_batchResultsDialog->deleteLater();
			}
			m_batchResultsDialog = new BatchResultsDialog("批量评测详情", m_batchResults, this);
			m_batchResultsDialog->show();
			return;
		}
		if (!m_hasResults)
		{
			QMessageBox::information(this, "评测详情", "尚无评测结果。请先点击「开始评测」后再查看详情。");
			return;
		}
		if (m_lastResults.isEmpty())
		{
			QMessageBox::information(this, "评测详情", "最近一次评测未产生测试点结果 (可能编译失败或无测试数据)。");
			return;
		}
		CaseListDialog *dlg = new CaseListDialog(m_lastCaseBase, m_lastResults, this);
		dlg->show();
	}

	// 更新模式菜单的 √ 勾选标记
	void updateModeCheckmarks()
	{
		if (m_modeNormal)
			m_modeNormal->setChecked(!m_batchMode);
		if (m_modeBatch)
			m_modeBatch->setChecked(m_batchMode);
	}

	void setMode(bool batch)
	{
		m_batchMode = batch;
		// 切换按钮文本与 tooltip
		if (batch)
		{
			m_runBtn->setText("批量评测");
			m_runBtn->setToolTip("对选手目录下所有子文件夹进行批量评测.\n"
								 "先选择选手主目录，再点击「批量评测」.");
			m_runBtn->setEnabled(!m_batchBaseDir.isEmpty());
			m_srcLabel->setVisible(false);
			m_filePathEdit->setVisible(false);
			m_browseBtn->setVisible(false);
			m_batchFolderContainer->setVisible(batch);
			appendOutput("\n[批量模式]\n");
		}
		else
		{
			m_runBtn->setText("开始评测");
			m_runBtn->setToolTip("编译并运行当前 C++ 源文件,自动探测同目录下与源文件同名的测试组\n"
								 "(aaa-N.in / aaa-N.out 或 aaa_N.in / aaa_N.out, N=1..100),\n"
								 "逐个评测并输出汇总表格与综合评价.");
			m_runBtn->setEnabled(!m_currentSource.isEmpty());
			m_srcLabel->setVisible(true);
			m_filePathEdit->setVisible(true);
			m_browseBtn->setVisible(true);
			m_batchFolderContainer->setVisible(batch);
			appendOutput("\n[普通模式]\n");
		}
		updateModeCheckmarks();
	}

	void runBatchEval()
	{
		// 兼容旧调用: 转发到 startBatchEval
		startBatchEval();
	}

	void startBatchEval()
	{
		if (m_batchBaseDir.isEmpty())
			return;
		// 禁用按钮，防止重复触发
		m_runBtn->setEnabled(false);
		appendOutput("==================== 批量评测开始 ====================\n");
		appendOutput("选手目录:" + m_batchBaseDir + "\n");

		// 从各选手子目录汇总题目名称 (去重后按字母/数字序), 排除 test 目录
		m_batchProblems.clear();
		{
			QDir base(m_batchBaseDir);
			QStringList contestantDirs = base.entryList(QStringList() << "*", QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
			QSet<QString> seenNames;
			for (const QString &dirName : contestantDirs)
			{
				if (dirName.compare("test", Qt::CaseInsensitive) == 0)
					continue; // 共享测试样例目录, 不作为选手
				QDir sub(base.absoluteFilePath(dirName));
				QStringList cppFiles = sub.entryList(QStringList() << "*.cpp", QDir::Files, QDir::Name);
				for (const QString &f : cppFiles)
					seenNames.insert(QFileInfo(f).baseName());
			}
			for (const QString &name : seenNames)
			{
				BatchEvalProblem p;
				p.name = name;
				m_batchProblems.append(p);
			}
		}
		std::sort(m_batchProblems.begin(), m_batchProblems.end(),
				  [](const BatchEvalProblem &a, const BatchEvalProblem &b) { return a.name < b.name; });

		appendOutput(QString("发现 %1 道题目: ").arg(m_batchProblems.size()));
		for (const BatchEvalProblem &p : m_batchProblems)
			appendOutput(p.name + "  ");
		appendOutput("\n");

		QString flags = m_flagsEdit->text();
		if (flags.isEmpty())
			flags = "-std=c++17 -O2 -Wall";
		int rawCore = m_coreEdit->text().toInt();
		int core = rawCore;
		if (core > 0)
			core -= 1;
		if (core < -1)
			core = -1;

		JudgeLimits limits;
		limits.ojLimitMs = m_ojLimitEdit->text().toDouble();
		limits.memLimitMB = m_memLimitEdit->text().toULongLong();
		limits.tleHardScale = m_settings.tleHardScale;
		limits.memHardScale = m_settings.memHardScale;
		if (limits.ojLimitMs <= 0.0)
			limits.ojLimitMs = 1000.0;
		if (limits.memLimitMB == 0)
			limits.memLimitMB = 256;

		// 创建异步工作线程
		if (m_batchThread)
		{
			m_batchThread->quit();
			m_batchThread->wait();
			delete m_batchThread;
			m_batchThread = nullptr;
		}
		if (m_batchWorker)
		{
			m_batchWorker->deleteLater();
			m_batchWorker = nullptr;
		}
		m_batchThread = new QThread(this);
		m_batchWorker = new BatchEvalWorker(m_core, m_batchBaseDir, flags, core, limits, m_batchProblems, true);
		m_batchWorker->moveToThread(m_batchThread);

		connect(m_batchThread, &QThread::finished, m_batchWorker, &QObject::deleteLater);
		connect(m_batchThread, &QThread::started, m_batchWorker, &BatchEvalWorker::run);
		connect(m_batchWorker, &BatchEvalWorker::finished, this, &MicaWindow::onBatchEvalFinished);
		connect(m_batchWorker, &BatchEvalWorker::progress, this, &MicaWindow::onBatchEvalProgress);
		m_batchThread->start();
	}

	void onBatchEvalProgress(int problemIdx, int totalProblems, int completedCases)
	{
		QString progressText = QString("评测中: 题目 %1/%2, 已完成 %3 测试点")
								   .arg(problemIdx)
								   .arg(totalProblems)
								   .arg(completedCases);
		appendOutput("\r" + progressText + "   "); // \r 覆盖上一行进度
		// 同步到已有详情弹窗
		if (m_batchResultsDialog)
			m_batchResultsDialog->setProgress(completedCases, totalProblems * 10);
	}

	void onBatchEvalFinished(bool ok, bool conflictDetected, const QString &output, const QVector<BatchContestantResult> &results)
	{
		// 清除进度行
		appendOutput("\r                                                                    \r");
		appendOutput(output);
		if (conflictDetected)
		{
			appendOutput("错误: 检测到倍率(*)与权重(@)同时作用于同一测试点, 已终止评测\n");
		}
		else if (!ok)
		{
			appendOutput("批量评测失败\n");
		}
		m_batchResults = results;
		m_hasResults = true;
		// 打开/刷新详情弹窗
		if (m_batchResultsDialog)
		{
			m_batchResultsDialog->close();
			m_batchResultsDialog->deleteLater();
		}
		m_batchResultsDialog = new BatchResultsDialog("批量评测详情", m_batchResults, this);
		m_batchResultsDialog->show();
		m_runBtn->setEnabled(!m_batchBaseDir.isEmpty());
	}

	void appendOutput(const QString &text)
	{
		m_outputEdit->moveCursor(QTextCursor::End);
		m_outputEdit->insertPlainText(text);
		m_outputEdit->moveCursor(QTextCursor::End);
		// 同步写入日志文件
		if (m_logFile && m_logFile->isOpen())
		{
			QTextStream out(m_logFile);
			out << text;
			out.flush();
		}
	}

	void appendResultTable(const QVector<TestCaseResult> &results)
	{
		// 评测结果改用 GitHub markdown 风格 HTML 表格, 交给 QTextEdit 富文本渲染:
		// 列宽/边框/对齐全部由布局引擎负责, 彻底摆脱等宽字符手工对齐导致的撕裂
		const bool dark = isDarkMode();
		const QString headBg = dark ? "#2d333b" : "#f6f8fa";
		const QString headText = dark ? "#ffffff" : "#24292f";
		const QString cellBg = "#ffffff";	// 正文统一白底
		const QString cellText = "#24292f"; // 白底上钉死深色文字 (暗色模式文档文字是白色, 必须显式覆盖)
		const QString cGreen = "#1a7f37";	// AC
		const QString cRed = "#cf222e";		// WA
		const QString cPurple = "#8250df";	// RE
		const QString cBlue = "#0969da";	// TLE/MLE/OLE
		const QString cOrange = "#bc4c00";	// CE
		const QString cGray = "#57606a";	// 其它/OK

		auto esc = [](const QString &s)
		{
			QString r = s;
			r.replace("&", "&amp;");
			r.replace("<", "&lt;");
			r.replace(">", "&gt;");
			return r;
		};
		auto vc = [&](int v)
		{
			switch (v)
			{
				case JudgeVerdict::AC:
					return cGreen;
				case JudgeVerdict::WA:
					return cRed;
				case JudgeVerdict::RUN_ERR:
					return cPurple;
				case JudgeVerdict::TLE_CPU:
				case JudgeVerdict::TLE_WALL:
				case JudgeVerdict::MLE:
					return cBlue;
				case JudgeVerdict::CE:
					return cOrange;
				default:
					return cGray;
			}
		};
		auto cell = [&](const QString &txt, const QString &align, const QString &color = QString())
		{
			const QString c = color.isEmpty() ? cellText : color;
			return QString("<td align=\"%1\" style=\"background-color:%2;color:%3;\">%4</td>").arg(align, cellBg, c, esc(txt));
		};

		QString html;
		html += QStringLiteral("<table border=\"1\" cellspacing=\"0\" cellpadding=\"6\">");
		auto th = [&](const QString &t) { return QString("<th style=\"background-color:%1;color:%2;\">%3</th>").arg(headBg, headText, esc(t)); };
		html += QStringLiteral("<tr>") + th("组号") + th("输入文件") + th("答案文件") + th("CPU(ms)") + th("OJ(ms)") + th("墙钟(ms)") + th("内存(MB)") + th("结果") + QStringLiteral("</tr>");
		for (int i = 0; i < results.size(); ++i)
		{
			const TestCaseResult &r = results[i];
			// OK = 正常完成但未比对答案 (未评测/跳过): 不显示 "OK", 用 "—" 占位
			const QString label = verdictLabel(r.verdict);
			html += QStringLiteral("<tr>");
			html += cell(QString::number(r.index), "right");
			html += cell(r.inputFile, "left");
			html += cell(r.ansFile, "left");
			html += cell(QString::number(r.cpuTimeMs, 'f', 3), "right");
			html += cell(QString::number(r.ojTimeMs, 'f', 3), "right");
			html += cell(QString::number(r.wallTimeMs, 'f', 3), "right");
			html += cell(QString::number(r.peakMemBytes / 1048576.0, 'f', 2), "right");
			html += QString("<td align=\"center\" style=\"background-color:%1;color:%2;\"><b>%3</b></td>").arg(cellBg, vc(r.verdict), esc(label));
			html += QStringLiteral("</tr>");
		}
		html += QStringLiteral("</table>");

		m_outputEdit->moveCursor(QTextCursor::End);
		m_outputEdit->insertHtml(html);
		m_outputEdit->moveCursor(QTextCursor::End);
		m_outputEdit->insertPlainText("\n");
		m_outputEdit->moveCursor(QTextCursor::End);
	}

	void applyPaletteTheme(bool darkMode)
	{
		QColor realTextColor = darkMode ? Qt::white : Qt::black;
		QColor placeholderColor = darkMode ? QColor(160, 160, 160) : QColor(100, 100, 100);
		QColor baseInputColor = darkMode ? QColor(32, 32, 32) : Qt::white;

		// 输入框/结果区: 回滚到透明蒙版前的纯色外观 (无 QSS 边框, 无蓝色底边)
		QList<QWidget *> widgets = {m_filePathEdit, m_flagsEdit, m_coreEdit, m_ojLimitEdit, m_memLimitEdit, m_refFactorEdit, m_outputEdit};
		for (QWidget *w : widgets)
		{
			w->setStyleSheet(QString());
			QPalette pal = w->palette();
			pal.setColor(QPalette::Text, realTextColor);
			pal.setColor(QPalette::PlaceholderText, placeholderColor);
			pal.setColor(QPalette::Base, baseInputColor);
			pal.setColor(QPalette::Highlight, QColor(0, 120, 212));
			pal.setColor(QPalette::HighlightedText, Qt::white);
			w->setPalette(pal);
		}
	}

	bool isDarkMode()
	{
#ifdef Q_OS_WIN
		DWORD value = 1;
		DWORD size = sizeof(value);
		if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"AppsUseLightTheme", RRF_RT_DWORD, NULL, &value, &size) == ERROR_SUCCESS)
		{
			return (value == 0);
		}
#endif
		return false;
	}
	void enableMica()
	{
		if (QWidget *c = centralWidget())
			c->setAutoFillBackground(false);
#ifdef Q_OS_WIN
		HWND hwnd = reinterpret_cast<HWND>(this->winId());
		if (!hwnd)
			return;
		MARGINS margins = {-1, -1, -1, -1};
		DwmExtendFrameIntoClientArea(hwnd, &margins);
		int micaType = 2;
		DwmSetWindowAttribute(hwnd, 38, &micaType, sizeof(micaType));
		BOOL useDark = isDarkMode() ? TRUE : FALSE;
		DwmSetWindowAttribute(hwnd, 20, &useDark, sizeof(useDark));
		SetWindowPos(hwnd, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_FRAMECHANGED);
#endif
	}
};

int main(int argc, char *argv[])
{
	QApplication app(argc, argv);

	// 全局字体:Cascadia Code (回退 Consolas → 微软雅黑 UI)
	QFont appFont = app.font();
	appFont.setFamilies({"Cascadia Code", "Consolas", "Microsoft YaHei UI"});
	app.setFont(appFont);

	MicaWindow w;
	w.show();
	return app.exec();
}