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
#include <QTabWidget>

#ifdef Q_OS_WIN
#include <windows.h>
#include <dwmapi.h>
#include <winreg.h>
#endif

#include "md.hpp"
#include "evaluator.hpp"
#include "difftool.hpp"

// ==================== Mica 支持 ====================
static bool isSystemDarkMode()
{
#ifdef Q_OS_WIN
	DWORD value = 1; DWORD size = sizeof(value);
	if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"AppsUseLightTheme", RRF_RT_DWORD, NULL, &value, &size) == ERROR_SUCCESS) return (value == 0);
#endif
	return false;
}

static void applyMicaToWindow(QWidget *w, bool dark)
{
#ifdef Q_OS_WIN
	HWND hwnd = reinterpret_cast<HWND>(w->winId());
	if (!hwnd) return;
	BOOL useDark = dark ? TRUE : FALSE;
	DwmSetWindowAttribute(hwnd, 20, &useDark, sizeof(useDark));
	int micaType = 2;
	DwmSetWindowAttribute(hwnd, 38, &micaType, sizeof(micaType));
	MARGINS margins = {-1, -1, -1, -1};
	DwmExtendFrameIntoClientArea(hwnd, &margins);
#endif
}

class MicaDialog : public QDialog
{
  public:
	explicit MicaDialog(QWidget *parent = nullptr) : QDialog(parent)
	{
		setAttribute(Qt::WA_TranslucentBackground);
		setAttribute(Qt::WA_OpaquePaintEvent, false);
	}
  protected:
	void showEvent(QShowEvent *event) override { QDialog::showEvent(event); applyMicaToWindow(this, isSystemDarkMode()); }
	bool nativeEvent(const QByteArray &eventType, void *message, qintptr *result) override {
#ifdef Q_OS_WIN
		if (eventType == "windows_generic_MSG") { MSG *msg = reinterpret_cast<MSG *>(message); if (msg->message == WM_ERASEBKGND) { *result = 1; return true; } }
#endif
		return QDialog::nativeEvent(eventType, message, result);
	}
};

static void registerBatchEvalMetaTypes()
{
	qRegisterMetaType<BatchContestantResult>("BatchContestantResult");
	qRegisterMetaType<BatchProblemResult>("BatchProblemResult");
	qRegisterMetaType<TestCaseResult>("TestCaseResult");
	qRegisterMetaType<QVector<BatchContestantResult>>("QVector<BatchContestantResult>");
	qRegisterMetaType<QVector<BatchProblemResult>>("QVector<BatchProblemResult>");
	qRegisterMetaType<QVector<TestCaseResult>>("QVector<TestCaseResult>");
}

static QString verdictLabel(int verdict) { return (verdict == JudgeVerdict::OK) ? QStringLiteral("—") : JudgeVerdict::toString(verdict); }

static QColor verdictColor(int verdict, bool isDark)
{
	if (isDark) {
		switch (verdict) {
			case JudgeVerdict::AC: return QColor(100, 220, 100);
			case JudgeVerdict::WA: return QColor(255, 100, 100);
			case JudgeVerdict::TLE_CPU: case JudgeVerdict::TLE_WALL: case JudgeVerdict::MLE: return QColor(255, 180, 80);
			case JudgeVerdict::CE: return QColor(255, 140, 60);
			default: return QColor(180, 180, 180);
		}
	} else {
		switch (verdict) {
			case JudgeVerdict::AC: return QColor(0, 130, 60);
			case JudgeVerdict::WA: return QColor(200, 40, 40);
			case JudgeVerdict::TLE_CPU: case JudgeVerdict::TLE_WALL: case JudgeVerdict::MLE: return QColor(200, 120, 20);
			case JudgeVerdict::CE: return QColor(180, 80, 20);
			default: return QColor(120, 120, 120);
		}
	}
}

static void applyGlobalPalette(bool dark)
{
	QPalette pal;
	if (dark) {
		pal.setColor(QPalette::Window, Qt::transparent);
		pal.setColor(QPalette::WindowText, Qt::white);
		pal.setColor(QPalette::Base, Qt::transparent); 
		pal.setColor(QPalette::AlternateBase, QColor(50, 50, 50, 100));
		pal.setColor(QPalette::ToolTipBase, QColor(45, 45, 45));
		pal.setColor(QPalette::ToolTipText, Qt::white);
		pal.setColor(QPalette::Text, Qt::white);
		pal.setColor(QPalette::Button, QColor(50, 50, 50));
		pal.setColor(QPalette::ButtonText, Qt::white);
		pal.setColor(QPalette::BrightText, Qt::red);
		pal.setColor(QPalette::Link, QColor(0, 120, 212));
		pal.setColor(QPalette::Highlight, QColor(0, 120, 212));
		pal.setColor(QPalette::HighlightedText, Qt::white);
		pal.setColor(QPalette::Light, QColor(80, 80, 80));
		pal.setColor(QPalette::Midlight, QColor(65, 65, 65));
		pal.setColor(QPalette::Mid, QColor(50, 50, 50));
		pal.setColor(QPalette::Dark, QColor(40, 40, 40));
		pal.setColor(QPalette::Shadow, QColor(20, 20, 20));
	} else {
		pal.setColor(QPalette::Window, Qt::transparent);
		pal.setColor(QPalette::WindowText, Qt::black);
		pal.setColor(QPalette::Base, Qt::transparent);
		pal.setColor(QPalette::AlternateBase, QColor(245, 245, 245, 100));
		pal.setColor(QPalette::ToolTipBase, QColor(255, 255, 225));
		pal.setColor(QPalette::ToolTipText, Qt::black);
		pal.setColor(QPalette::Text, Qt::black);
		pal.setColor(QPalette::Button, QColor(240, 240, 240));
		pal.setColor(QPalette::ButtonText, Qt::black);
		pal.setColor(QPalette::BrightText, Qt::red);
		pal.setColor(QPalette::Link, QColor(0, 120, 212));
		pal.setColor(QPalette::Highlight, QColor(0, 120, 212));
		pal.setColor(QPalette::HighlightedText, Qt::white);
		pal.setColor(QPalette::Light, Qt::white);
		pal.setColor(QPalette::Midlight, QColor(225, 225, 225));
		pal.setColor(QPalette::Mid, QColor(200, 200, 200));
		pal.setColor(QPalette::Dark, QColor(160, 160, 160));
		pal.setColor(QPalette::Shadow, QColor(100, 100, 100));
	}
	qApp->setPalette(pal);
}

class CustomLineEdit : public QLineEdit
{
  public:
	explicit CustomLineEdit(QWidget *parent = nullptr) : QLineEdit(parent) { updateHeight(); }
  protected:
	void changeEvent(QEvent *e) override { if (e->type() == QEvent::FontChange) updateHeight(); QLineEdit::changeEvent(e); }
  private:
	void updateHeight() { QFontMetrics fm(font()); setFixedHeight(fm.height() + 6); }
};

class CardWidget : public QFrame
{
  public:
	bool enabled = true;
	using QFrame::QFrame;
  protected:
	void paintEvent(QPaintEvent *event) override {
		if (!enabled) return; 
		Q_UNUSED(event);
		QPainter painter(this); painter.setRenderHint(QPainter::Antialiasing);
		if (isSystemDarkMode()) {
			painter.setPen(QColor(80, 80, 80, 100));
			QPainterPath path; path.addRoundedRect(rect().adjusted(1, 1, -1, -1), 8, 8);
			painter.drawPath(path);
		} else {
			QColor bgColor(255, 255, 255, 200);
			QColor borderColor(200, 200, 200);
			QPainterPath path; path.addRoundedRect(rect().adjusted(1, 1, -1, -1), 8, 8);
			painter.fillPath(path, bgColor); painter.setPen(borderColor); painter.drawPath(path);
		}
	}
};

struct SettingsData {
	double refFactor = 3.0; double tleHardScale = 1.5; double memHardScale = 1.5;
	QString runHotkey = "F5"; QString browseHotkey = "Ctrl+O"; QString settingsHotkey = "Ctrl+,";
	bool enableCardUI = true;
};

static QString settingsPortablePath() { return QDir::currentPath() + "/mboj_config.json"; }
static QString settingsAppDataPath() { return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/mboj_config.json"; }

static double settingsSavedAtOf(const QString &path) {
	QFile f(path); if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return -1.0;
	QJsonDocument doc = QJsonDocument::fromJson(f.readAll()); f.close();
	if (!doc.isObject()) return -1.0;
	return doc.object().value("savedAt").toDouble(-1.0);
}

static SettingsData loadSettings() {
	SettingsData d; QStringList cands;
	if (QFileInfo::exists(settingsPortablePath())) cands << settingsPortablePath();
	if (QFileInfo::exists(settingsAppDataPath())) cands << settingsAppDataPath();
	QString best; double bestT = -1.0;
	for (const QString &c : cands) { const double t = settingsSavedAtOf(c); if (t > bestT) { bestT = t; best = c; } }
	if (best.isEmpty()) return d;
	QFile f(best); if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return d;
	QJsonObject o = QJsonDocument::fromJson(f.readAll()).object(); f.close();
	d.refFactor = o.value("refFactor").toDouble(3.0); d.tleHardScale = o.value("tleHardScale").toDouble(1.5); d.memHardScale = o.value("memHardScale").toDouble(1.5);
	d.runHotkey = o.value("runHotkey").toString("F5"); d.browseHotkey = o.value("browseHotkey").toString("Ctrl+O"); d.settingsHotkey = o.value("settingsHotkey").toString("Ctrl+,");
	d.enableCardUI = o.value("enableCardUI").toBool(true);
	if (d.refFactor <= 0.0) d.refFactor = 3.0; if (d.tleHardScale <= 0.0) d.tleHardScale = 1.5; if (d.memHardScale <= 0.0) d.memHardScale = 1.5;
	return d;
}

static void saveSettings(const SettingsData &d) {
	QJsonObject o;
	o["refFactor"] = d.refFactor; o["tleHardScale"] = d.tleHardScale; o["memHardScale"] = d.memHardScale;
	o["runHotkey"] = d.runHotkey; o["browseHotkey"] = d.browseHotkey; o["settingsHotkey"] = d.settingsHotkey;
	o["enableCardUI"] = d.enableCardUI;
	o["savedAt"] = (double)QDateTime::currentMSecsSinceEpoch();
	const QByteArray ba = QJsonDocument(o).toJson(QJsonDocument::Indented);
	bool primaryOk = false;
	QFile pf(settingsPortablePath()); if (pf.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) { pf.write(ba); pf.close(); primaryOk = true; }
	if (!primaryOk) { QFile af(settingsAppDataPath()); QDir().mkpath(QFileInfo(settingsAppDataPath()).absolutePath()); if (af.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) { af.write(ba); af.close(); } }
	else { QFile af(settingsAppDataPath()); QDir().mkpath(QFileInfo(settingsAppDataPath()).absolutePath()); if (af.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) { af.write(ba); af.close(); } }
}

class SettingsDialog : public MicaDialog {
  public:
	explicit SettingsDialog(SettingsData *data, QWidget *parent = nullptr) : MicaDialog(parent), m_data(data) {
		m_initialData = *data; 
		setWindowTitle("设置"); setWindowFlags(Qt::Dialog | Qt::WindowCloseButtonHint); setWindowModality(Qt::NonModal);
		QVBoxLayout *root = new QVBoxLayout(this); 
		root->setContentsMargins(0, 0, 10, 10);
		root->setSpacing(6);
		
		QHBoxLayout *body = new QHBoxLayout(); body->setSpacing(8);
		m_navList = new QListWidget(this); m_navList->setFixedWidth(140); m_navList->addItem("评测参数"); m_navList->addItem("界面美化"); m_navList->addItem("热键"); 
		m_navList->setFrameShape(QFrame::NoFrame);
		body->addWidget(m_navList);
		
		m_stack = new QStackedWidget(this);
		QWidget *page1 = new QWidget(this); QFormLayout *f1 = new QFormLayout(page1); f1->setContentsMargins(8, 6, 8, 6);
		m_refFactorSpin = new QDoubleSpinBox(page1); m_refFactorSpin->setRange(0.1, 100.0); m_refFactorSpin->setDecimals(2); m_refFactorSpin->setValue(m_data->refFactor); f1->addRow("参考机因子 (IPC×GHz):", m_refFactorSpin);
		m_tleHardSpin = new QDoubleSpinBox(page1); m_tleHardSpin->setRange(0.1, 10.0); m_tleHardSpin->setDecimals(2); m_tleHardSpin->setValue(m_data->tleHardScale); f1->addRow("TLE 硬线比例:", m_tleHardSpin);
		m_memHardSpin = new QDoubleSpinBox(page1); m_memHardSpin->setRange(0.1, 10.0); m_memHardSpin->setDecimals(2); m_memHardSpin->setValue(m_data->memHardScale); f1->addRow("MEM 硬线比例:", m_memHardSpin);
		m_stack->addWidget(page1);
		
		QWidget *page2 = new QWidget(this); QFormLayout *f2 = new QFormLayout(page2); f2->setContentsMargins(8, 6, 8, 6);
		m_enableCardUI = new QCheckBox("启用卡片背景 (关闭直接透出 Mica)", page2);
		m_enableCardUI->setChecked(m_data->enableCardUI);
		f2->addRow("界面美化:", m_enableCardUI);
		m_stack->addWidget(page2);

		QWidget *page3 = new QWidget(this); QFormLayout *f3 = new QFormLayout(page3); f3->setContentsMargins(8, 6, 8, 6);
		m_runHotEdit = new QKeySequenceEdit(page3); m_runHotEdit->setKeySequence(QKeySequence(m_data->runHotkey)); f3->addRow("开始评测:", m_runHotEdit);
		m_browseHotEdit = new QKeySequenceEdit(page3); m_browseHotEdit->setKeySequence(QKeySequence(m_data->browseHotkey)); f3->addRow("浏览文件:", m_browseHotEdit);
		m_settingsHotEdit = new QKeySequenceEdit(page3); m_settingsHotEdit->setKeySequence(QKeySequence(m_data->settingsHotkey)); f3->addRow("打开设置:", m_settingsHotEdit);
		m_stack->addWidget(page3);
		
		body->addWidget(m_stack, 1); root->addLayout(body);
		
		QHBoxLayout *btns = new QHBoxLayout(); 
		QPushButton *defBtn = new QPushButton("恢复默认", this); 
		QPushButton *saveBtn = new QPushButton("保存", this);
		QPushButton *cancelBtn = new QPushButton("取消", this);
		QPushButton *applyBtn = new QPushButton("应用", this);

		defBtn->setMinimumWidth(80); saveBtn->setMinimumWidth(80);
		cancelBtn->setMinimumWidth(80); applyBtn->setMinimumWidth(80);
		
		btns->addWidget(defBtn); btns->addStretch(); 
		btns->addWidget(saveBtn); btns->addWidget(cancelBtn); btns->addWidget(applyBtn);
		root->addLayout(btns);
		
		setFixedSize(640, 380); m_navList->setCurrentRow(0);
		connect(m_navList, &QListWidget::currentRowChanged, m_stack, &QStackedWidget::setCurrentIndex);
		connect(defBtn, &QPushButton::clicked, this, [this]() {
			SettingsData d; m_refFactorSpin->setValue(d.refFactor); m_tleHardSpin->setValue(d.tleHardScale); m_memHardSpin->setValue(d.memHardScale);
			m_runHotEdit->setKeySequence(QKeySequence(d.runHotkey)); m_browseHotEdit->setKeySequence(QKeySequence(d.browseHotkey)); m_settingsHotEdit->setKeySequence(QKeySequence(d.settingsHotkey));
			m_enableCardUI->setChecked(d.enableCardUI);
		});
		connect(saveBtn, &QPushButton::clicked, this, [this]() { commit(); done(QDialog::Accepted); });
		connect(applyBtn, &QPushButton::clicked, this, [this]() { commit(); });
		connect(cancelBtn, &QPushButton::clicked, this, [this]() { *m_data = m_initialData; done(QDialog::Rejected); });
	}
	void commit() {
		m_data->refFactor = m_refFactorSpin->value(); m_data->tleHardScale = m_tleHardSpin->value(); m_data->memHardScale = m_memHardSpin->value();
		m_data->runHotkey = m_runHotEdit->keySequence().toString(); m_data->browseHotkey = m_browseHotEdit->keySequence().toString(); m_data->settingsHotkey = m_settingsHotEdit->keySequence().toString();
		m_data->enableCardUI = m_enableCardUI->isChecked();
		if (m_data->runHotkey.isEmpty()) m_data->runHotkey = "F5"; if (m_data->browseHotkey.isEmpty()) m_data->browseHotkey = "Ctrl+O"; if (m_data->settingsHotkey.isEmpty()) m_data->settingsHotkey = "Ctrl+,";
		saveSettings(*m_data);
	}
  protected:
	void reject() override { *m_data = m_initialData; QDialog::reject(); }
  private:
	SettingsData *m_data; SettingsData m_initialData;
	QListWidget *m_navList; QStackedWidget *m_stack;
	QDoubleSpinBox *m_refFactorSpin, *m_tleHardSpin, *m_memHardSpin;
	QKeySequenceEdit *m_runHotEdit, *m_browseHotEdit, *m_settingsHotEdit;
	QCheckBox *m_enableCardUI;
};

class DiffWindow : public MicaDialog {
  public:
	explicit DiffWindow(const QString &title, const QString &expected, const QString &actual, const QString &meta = QString(), QWidget *parent = nullptr) : MicaDialog(parent) {
		setWindowTitle(title); setWindowFlags(Qt::Dialog | Qt::WindowCloseButtonHint); setWindowModality(Qt::NonModal); setAttribute(Qt::WA_DeleteOnClose);
		resize(1000, 620);
		QVBoxLayout *v = new QVBoxLayout(this);
		QString legendText = meta.isEmpty() ? QString("红 = 正解独有 · 绿 = 实际独有") : meta + "　　红 = 正解独有 · 绿 = 实际独有";
		QLabel *legend = new QLabel(legendText, this); v->addWidget(legend);
		QVector<difftool::DiffRun> leftRuns, rightRuns; difftool::computeDiff(expected, actual, &leftRuns, &rightRuns);
		QSplitter *split = new QSplitter(this);
		split->addWidget(makePane(QStringLiteral("正解输出"), leftRuns, false)); split->addWidget(makePane(QStringLiteral("实际输出"), rightRuns, true));
		split->setSizes({480, 480}); v->addWidget(split, 1);
	}
  private:
	static QTextEdit *makePane(const QString &caption, const QVector<difftool::DiffRun> &runs, bool isRight) {
		QWidget *box = new QWidget; QVBoxLayout *bl = new QVBoxLayout(box); bl->setContentsMargins(0, 0, 0, 0); bl->setSpacing(2);
		QLabel *cap = new QLabel(caption, box); QFont f = cap->font(); f.setBold(true); cap->setFont(f);
		QTextEdit *te = new QTextEdit(box); te->setReadOnly(true); te->setLineWrapMode(QTextEdit::NoWrap);
		bl->addWidget(cap); bl->addWidget(te, 1);
		QTextCharFormat plain, del, add; del.setBackground(QColor(255, 214, 214)); del.setForeground(QColor(150, 20, 20)); add.setBackground(QColor(206, 240, 210)); add.setForeground(QColor(20, 90, 40));
		QTextCursor cur(te->document());
		for (const difftool::DiffRun &r : runs) { if (isRight ? r.added : r.removed) cur.insertText(r.text, isRight ? add : del); else cur.insertText(r.text, plain); }
		return te;
	}
};

// ==================== 批量详情 → HTML 报告 ====================
static QString htmlEscape(const QString &s) {
	QString o = s;
	o.replace('&', "&amp;"); o.replace('<', "&lt;"); o.replace('>', "&gt;"); o.replace('"', "&quot;");
	return o;
}

// 判定结果 → CSS 类 (报告配色固定浅色, 与系统深浅模式无关)
static QString verdictCssClass(int verdict) {
	switch (verdict) {
		case JudgeVerdict::AC: return "ac";
		case JudgeVerdict::WA: return "wa";
		case JudgeVerdict::TLE_CPU: case JudgeVerdict::TLE_WALL: return "tle";
		case JudgeVerdict::MLE: return "mle";
		case JudgeVerdict::CE: return "ce";
		case JudgeVerdict::RUN_ERR: return "re";
		default: return "dim";
	}
}

// 该题是否在用例名中显式规定得分 (*倍率>1 或 @权重>0); 否则不显示"得分"
static bool hasExplicitScore(const BatchProblemResult &pr) {
	for (const TestCaseResult &c : pr.cases)
		if (c.weight > 0 || c.multiplier > 1)
			return true;
	return false;
}

// 题目级摘要文本 (与详情树 refresh() 的展示逻辑保持一致)
static QString problemSummaryCell(const BatchProblemResult &pr) {
	bool isWJ = (pr.verdict == JudgeVerdict::OK && pr.totalCount == 0 && !pr.scoreError);
	if (!pr.srcFound) return "源码未找到";
	if (isWJ) return "WJ";
	if (pr.scoreError) return "测试点编制错误";
	if (pr.verdict == JudgeVerdict::CE) return "CE";
	// 未在用例名规定得分时不显示"· 分值"
	return JudgeVerdict::toString(pr.verdict) + (hasExplicitScore(pr) ? " · " + QString::number(pr.score) : QString());
}

// 生成自包含 HTML 报告 (浅色调、可打印、浏览器直接打开)
static QString buildHtmlReport(const QString &title, const QVector<BatchContestantResult> &contestants, const QString &statusText) {
	int problemCount = 0;
	for (const BatchContestantResult &cr : contestants) { if ((int)cr.problems.size() > problemCount) problemCount = (int)cr.problems.size(); }

	QString out;
	out += "<!DOCTYPE html>\n<html lang=\"zh-CN\">\n<head>\n<meta charset=\"utf-8\">\n";
	out += QString("<title>%1</title>\n").arg(htmlEscape(title));
	out += "<style>\n"
		   "body{font-family:'Microsoft YaHei UI','Segoe UI',sans-serif;background:#fafafa;color:#1c1c1c;margin:0;padding:24px;}\n"
		   "h1{font-size:22px;margin:0 0 4px;}\n"
		   "h2{font-size:16px;margin:28px 0 6px;border-bottom:2px solid #e0e0e0;padding-bottom:4px;}\n"
		   ".meta{color:#666;font-size:13px;margin-bottom:18px;}\n"
		   "table{border-collapse:collapse;margin:10px 0 20px;font-size:13px;background:#fff;}\n"
		   "th,td{border:1px solid #d9d9d9;padding:4px 10px;text-align:left;white-space:nowrap;}\n"
		   "th{background:#f0f0f0;}\n"
		   "td.num{text-align:right;font-family:Consolas,monospace;}\n"
		   "tr.probline td{background:#f7f7f7;font-weight:bold;}\n"
		   ".ac{color:#1a7f37;font-weight:bold;}.wa{color:#c0392b;font-weight:bold;}\n"
		   ".tle,.mle{color:#d68910;font-weight:bold;}.ce{color:#a04000;font-weight:bold;}\n"
		   ".re{color:#8e44ad;font-weight:bold;}.dim{color:#888;}\n"
		   "footer{margin-top:28px;color:#999;font-size:12px;}\n"
		   "</style>\n</head>\n<body>\n";
	out += QString("<h1>%1</h1>\n").arg(htmlEscape(title));
	out += QString("<p class=\"meta\">生成时间: %1 · 状态: %2 · 选手 %3 人 · 题目 %4 道</p>\n")
		   .arg(QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss"), htmlEscape(statusText), QString::number(contestants.size()), QString::number(problemCount));

	// 汇总表: 选手 × 题目
	if (problemCount > 0) {
		out += "<h2>结果汇总</h2>\n<table>\n<tr><th>选手</th>";
		if (contestants.size() > 0)
			for (int pi = 0; pi < problemCount; ++pi) {
				QString pname;
				for (const BatchContestantResult &cr : contestants) { if ((int)cr.problems.size() > pi) { pname = cr.problems[pi].problemName; break; } }
				out += QString("<th>%1</th>").arg(htmlEscape(pname));
			}
		out += "</tr>\n";
		for (const BatchContestantResult &cr : contestants) {
			out += QString("<tr><td><b>%1</b></td>").arg(htmlEscape(cr.name));
			if (!cr.found) {
				out += QString("<td colspan=\"%1\" class=\"dim\">目录不存在</td>").arg(problemCount);
			} else {
				for (int pi = 0; pi < (int)cr.problems.size(); ++pi) {
					const BatchProblemResult &pr = cr.problems[pi];
					const QString cls = (!pr.srcFound) ? "dim" : verdictCssClass(pr.verdict);
					out += QString("<td class=\"%1\">%2</td>").arg(cls).arg(htmlEscape(problemSummaryCell(pr)));
				}
				if ((int)cr.problems.size() < problemCount)
					out += QString("<td colspan=\"%1\"></td>").arg(problemCount - (int)cr.problems.size());
			}
			out += "</tr>\n";
		}
		out += "</table>\n";
	}

	// 每位选手的明细 (按题目分组的小表)
	for (const BatchContestantResult &cr : contestants) {
		out += QString("<h2>选手: %1</h2>\n").arg(htmlEscape(cr.name));
		if (!cr.found) { out += "<p class=\"dim\">目录不存在</p>\n"; continue; }
		for (const BatchProblemResult &pr : cr.problems) {
			const bool showScore = hasExplicitScore(pr); // 未在用例名规定得分时不显示"得分"列
			const int cols = showScore ? 8 : 7;
			if (pr.cases.isEmpty()) {
				out += "<table>\n"
					   + QString("<tr class=\"probline\"><td colspan=\"%1\">%2 — <span class=\"%3\">%4</span></td></tr>\n")
							.arg(cols).arg(htmlEscape(pr.problemName)).arg(pr.srcFound ? verdictCssClass(pr.verdict) : "dim").arg(htmlEscape(problemSummaryCell(pr)))
					   + "</table>\n";
				continue;
			}
			out += "<table>\n";
			out += QString("<tr class=\"probline\"><td colspan=\"%1\">%2 — <span class=\"%3\">%4</span> (%5/%6 通过)</td></tr>\n")
						.arg(cols).arg(htmlEscape(pr.problemName)).arg(verdictCssClass(pr.verdict)).arg(htmlEscape(problemSummaryCell(pr)))
						.arg(QString::number(pr.acCount)).arg(QString::number(pr.totalCount));
			out += QString("<tr><th>测试点</th><th>输入文件</th><th>CPU(ms)</th><th>OJ(ms)</th><th>墙钟(ms)</th><th>内存(MB)</th><th>状态</th>%1</tr>\n")
						.arg(showScore ? "<th>得分</th>" : QString());
			for (const TestCaseResult &tc : pr.cases) {
				const QString vcls = verdictCssClass(tc.verdict);
				out += QString("<tr><td>%1</td><td>%2</td><td class=\"num\">%3</td><td class=\"num\">%4</td><td class=\"num\">%5</td><td class=\"num\">%6</td><td class=\"%7\">%8</td>%9</tr>\n")
							.arg(QString::number(tc.index), htmlEscape(tc.inputFile),
							 QString::number(tc.cpuTimeMs, 'f', 1), QString::number(tc.ojTimeMs, 'f', 1),
							 QString::number(tc.wallTimeMs, 'f', 1), QString::number(tc.peakMemBytes / 1048576.0, 'f', 1),
							 vcls, verdictLabel(tc.verdict),
							 showScore ? QString("<td class=\"num\">%1</td>").arg(tc.score > 0 ? QString::number(tc.score) : QString()) : QString());
			}
			out += "</table>\n";
		}
	}

	out += "<footer>由 MB 评测器生成 · OJ(ms) 为参考机折算预估用时 · 判定: AC 正确 / WA 答案错误 / TLE-CPU CPU超时 / TLE-WALL 墙钟超时 / MLE 内存超限 / CE 编译错误 / RE 运行错误</footer>\n";
	out += "</body>\n</html>\n";
	return out;
}

class BatchResultsDialog : public MicaDialog {
  public:
	explicit BatchResultsDialog(const QString &title, const QVector<BatchContestantResult> &contestants, QWidget *parent = nullptr) : MicaDialog(parent), m_contestants(contestants) {
		setWindowTitle(title); setWindowFlags(Qt::Dialog | Qt::WindowCloseButtonHint); setWindowModality(Qt::NonModal); setAttribute(Qt::WA_DeleteOnClose); resize(960, 620);
		bool isDark = isSystemDarkMode();

		QVBoxLayout *v = new QVBoxLayout(this); v->setContentsMargins(8, 8, 8, 6); v->setSpacing(4);
		// 顶栏: 进度/状态标签靠左, "导出" 按钮靠右 (右上角)
		QHBoxLayout *topRow = new QHBoxLayout(); topRow->setContentsMargins(0, 0, 0, 0); topRow->setSpacing(4);
		m_progressLabel = new QLabel(this);
		m_exportBtn = new QPushButton("导出", this);
		m_exportBtn->setToolTip("将当前评测详情导出为 HTML 报告文件");
		m_exportBtn->setMinimumWidth(70);
		connect(m_exportBtn, &QPushButton::clicked, this, &BatchResultsDialog::exportReport);
		topRow->addWidget(m_progressLabel, 1); topRow->addWidget(m_exportBtn);
		v->addLayout(topRow);

		m_tree = new QTreeWidget(this);
		m_tree->setColumnCount(7);
		m_tree->setHeaderLabels({"选手 / 题目 / 测试点", "CPU(ms)", "OJ(ms)", "墙钟(ms)", "内存(MB)", "状态", "得分"});
		m_tree->setEditTriggers(QAbstractItemView::NoEditTriggers);
		m_tree->setSelectionMode(QAbstractItemView::SingleSelection);
		
		// ★ 题目列增宽，得分列减宽
		m_tree->setColumnWidth(0, 360); 
		m_tree->setColumnWidth(1, 100); 
		m_tree->setColumnWidth(2, 100); 
		m_tree->setColumnWidth(3, 100); 
		m_tree->setColumnWidth(4, 100); 
		m_tree->setColumnWidth(5, 100); 
		m_tree->setColumnWidth(6, 40);

		for (int ci = 0; ci < contestants.size(); ++ci) {
			const BatchContestantResult &cr = contestants[ci];
			QTreeWidgetItem *contItem = new QTreeWidgetItem(m_tree);
			contItem->setText(0, cr.name); contItem->setData(0, Qt::UserRole, ci); contItem->setExpanded(true);
			QFont font = contItem->font(0); font.setBold(true); contItem->setFont(0, font);

			if (!cr.found) { QTreeWidgetItem *missItem = new QTreeWidgetItem(contItem); missItem->setText(0, "  [目录不存在]"); missItem->setForeground(0, isDark ? QColor(150,150,150) : QColor(160, 160, 160)); continue; }

			for (int pi = 0; pi < (int)cr.problems.size(); ++pi) {
				QTreeWidgetItem *probItem = new QTreeWidgetItem(contItem); probItem->setData(0, Qt::UserRole, pi); probItem->setExpanded(false);
			}
		}
		refresh(contestants);

		// ★ 终极防错位：直接从节点绑定的数据中读取 TestCaseResult
		connect(m_tree, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem *item, int) {
			if (!item) return;
			QVariant var = item->data(0, Qt::UserRole + 1);
			if (var.isValid() && var.canConvert<TestCaseResult>()) {
				TestCaseResult r = var.value<TestCaseResult>();
				const QString title = QString("测试点 %1 — %2 [%3]").arg(r.index).arg(r.inputFile).arg(verdictLabel(r.verdict));
				const QString meta = QString("OJ %1 ms · 峰值 %2 MB · CPU %3 ms · 得分 %4").arg(r.ojTimeMs, 0, 'f', 1).arg(r.peakMemBytes / 1048576.0, 0, 'f', 1).arg(r.cpuTimeMs, 0, 'f', 1).arg(r.score);
				auto *w = new DiffWindow(title, r.expectedOutput, r.actualOutput, meta, this); w->show();
			}
		});
		updateProgressLabel(); v->addWidget(m_tree, 1);
	}

	void setProgress(int completed, int total) { m_completedCases = completed; m_totalCases = total; updateProgressLabel(); }
	void setProgressLabel(const QString &text) { if (m_progressLabel) m_progressLabel->setText(text); }

	void refresh(const QVector<BatchContestantResult> &contestants) {
		m_contestants = contestants; if (contestants.isEmpty()) return;
		bool isDark = isSystemDarkMode();
		for (int ci = 0; ci < m_tree->topLevelItemCount(); ++ci) {
			QTreeWidgetItem *contItem = m_tree->topLevelItem(ci); if (ci >= contestants.size()) break;
			const BatchContestantResult &cr = contestants[ci];
			for (int pi = 0; pi < contItem->childCount(); ++pi) {
				QTreeWidgetItem *probItem = contItem->child(pi); if (pi >= cr.problems.size()) break;
				const BatchProblemResult &pr = cr.problems[pi];

				bool isWJ = (pr.verdict == JudgeVerdict::OK && pr.totalCount == 0 && !pr.scoreError);
				QString probText = "  " + pr.problemName;
				
				if (!pr.srcFound) { probText += ": 未找到"; probItem->setText(5, "未找到"); }
				else if (isWJ) { probText += ": WJ"; probItem->setText(5, "WJ"); }
				else if (pr.scoreError) { probText += ": " + JudgeVerdict::toString(pr.verdict) + " [测试点编制错误]"; probItem->setText(5, JudgeVerdict::toString(pr.verdict)); }
				else if (pr.verdict == JudgeVerdict::CE) { probText += ": CE"; probItem->setText(5, "CE"); }
				else {
					const bool showScore = hasExplicitScore(pr); // 未在用例名规定得分时不显示得分
					if (showScore) probText += QString(" (%1)").arg(pr.score);
					probItem->setText(5, JudgeVerdict::toString(pr.verdict));
					probItem->setText(6, showScore ? QString::number(pr.score) : "");
				}
				probItem->setText(0, probText);
				
				QColor sc = isWJ || !pr.srcFound ? (isDark ? QColor(150,150,150) : QColor(140, 140, 140)) : verdictColor(pr.verdict, isDark);
				probItem->setForeground(0, sc); probItem->setForeground(5, sc); probItem->setForeground(6, sc);
				probItem->setTextAlignment(0, Qt::AlignLeft | Qt::AlignVCenter);
				probItem->setTextAlignment(5, Qt::AlignLeft | Qt::AlignVCenter);
				probItem->setTextAlignment(6, Qt::AlignLeft | Qt::AlignVCenter);

				if (!pr.srcFound || pr.verdict == JudgeVerdict::CE || isWJ || pr.scoreError || pr.totalCount == 0) {
					probItem->setChildIndicatorPolicy(QTreeWidgetItem::DontShowIndicator); continue;
				} else probItem->setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);

				while (probItem->childCount() < pr.cases.size()) {
					QTreeWidgetItem *caseItem = new QTreeWidgetItem(probItem);
				}
				while (probItem->childCount() > pr.cases.size()) {
					delete probItem->takeChild(probItem->childCount() - 1);
				}
				for (int ti = 0; ti < pr.cases.size(); ++ti) {
					const TestCaseResult &r = pr.cases[ti];
					QTreeWidgetItem *caseItem = probItem->child(ti);
					caseItem->setText(0, "    测试点 " + QString::number(r.index));
					caseItem->setText(1, QString("%1").arg(r.cpuTimeMs, 0, 'f', 1));
					caseItem->setText(2, QString("%1").arg(r.ojTimeMs, 0, 'f', 1));
					caseItem->setText(3, QString("%1").arg(r.wallTimeMs, 0, 'f', 1));
					caseItem->setText(4, QString("%1").arg(r.peakMemBytes / 1048576.0, 0, 'f', 1));
					caseItem->setText(5, verdictLabel(r.verdict));
					// 未在用例名规定得分时不显示逐点得分
					caseItem->setText(6, hasExplicitScore(pr) ? (r.score > 0 ? QString::number(r.score) : "") : "");
					QColor cSc = verdictColor(r.verdict, isDark);
					caseItem->setForeground(5, cSc); caseItem->setForeground(6, cSc);
					
					for(int col=0; col<7; ++col) caseItem->setTextAlignment(col, Qt::AlignLeft | Qt::AlignVCenter);
					
					// ★ 将完整的 TestCaseResult 绑定到节点上，点击时直接读取，绝对防错位
					caseItem->setData(0, Qt::UserRole + 1, QVariant::fromValue(r));
				}
			}
		}
		// 无任何题目在用例名规定得分时, 整列隐藏"得分"
		bool anyExplicit = false;
		for (const BatchContestantResult &cr : contestants)
			for (const BatchProblemResult &pr : cr.problems)
				if (hasExplicitScore(pr)) { anyExplicit = true; break; }
		if (anyExplicit) m_tree->showColumn(6); else m_tree->hideColumn(6);
		updateProgressLabel();
	}

  private:
	void updateProgressLabel() { if (m_totalCases <= 0) m_progressLabel->setText(QStringLiteral("共 %1 位选手").arg(m_contestants.size())); else m_progressLabel->setText(QStringLiteral("已完整 %1/%2 测试点  |  共 %3 位选手").arg(m_completedCases).arg(m_totalCases).arg(m_contestants.size())); }

	// 导出当前详情 (m_contestants 为 refresh() 同步的最新快照, 评测中导出即为进行中的快照) 为 HTML 报告
	void exportReport() {
		if (m_contestants.isEmpty()) { QMessageBox::information(this, "导出", "尚无评测内容可导出。"); return; }
		const QString defName = QStringLiteral("评测详情报告_") + QDateTime::currentDateTime().toString("yyyyMMdd_hhmmss") + QStringLiteral(".html");
		const QString chosen = QFileDialog::getSaveFileName(this, "导出 HTML 报告", QDir::currentPath() + "/" + defName, "HTML 报告 (*.html)");
		if (chosen.isEmpty()) return;
		QFile f(chosen);
		if (!f.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
			QMessageBox::critical(this, "导出", "无法写入文件:\n" + chosen);
			return;
		}
		QTextStream ts(&f);
		ts << buildHtmlReport(windowTitle(), m_contestants, m_progressLabel ? m_progressLabel->text() : QString());
		f.close();
		QMessageBox::information(this, "导出", "导出成功:\n" + chosen);
	}

	QVector<BatchContestantResult> m_contestants; QTreeWidget *m_tree; QLabel *m_progressLabel; QPushButton *m_exportBtn; int m_completedCases = 0; int m_totalCases = 0;
};

class MicaWindow : public QMainWindow {
  public:
	MicaWindow(QWidget *parent = nullptr) : QMainWindow(parent) {
		setWindowTitle("MB 评测器"); resize(920, 680); setAttribute(Qt::WA_TranslucentBackground); setAttribute(Qt::WA_OpaquePaintEvent, false); m_settings = loadSettings();
		QWidget *central = new QWidget(this); setCentralWidget(central); 
		central->setAttribute(Qt::WA_TranslucentBackground);
		central->setAutoFillBackground(false);
		
		QVBoxLayout *mainLayout = new QVBoxLayout(central); mainLayout->setContentsMargins(8, 8, 8, 8); mainLayout->setSpacing(4);
		
		m_cardWidget = new CardWidget(this); 
		m_cardWidget->setAttribute(Qt::WA_TranslucentBackground);
		m_cardWidget->setAutoFillBackground(false);
		QVBoxLayout *cardLayout = new QVBoxLayout(m_cardWidget); cardLayout->setContentsMargins(10, 8, 10, 8); cardLayout->setSpacing(4);
		
		m_logTabs = new QTabWidget(this);
		m_logTabs->setAttribute(Qt::WA_TranslucentBackground);
		m_logTabs->setAutoFillBackground(false);
		
		m_briefLog = new QTextEdit(this); m_briefLog->setReadOnly(true); m_briefLog->setLineWrapMode(QTextEdit::NoWrap);
		m_briefLog->setAttribute(Qt::WA_TranslucentBackground);
		m_briefLog->setAutoFillBackground(false);
		
		m_fullLog = new QTextEdit(this); m_fullLog->setReadOnly(true); m_fullLog->setLineWrapMode(QTextEdit::NoWrap);
		m_fullLog->setAttribute(Qt::WA_TranslucentBackground);
		m_fullLog->setAutoFillBackground(false);
		
		m_logTabs->addTab(m_briefLog, "运行日志");
		m_logTabs->addTab(m_fullLog, "完整日志");

		QHBoxLayout *pathLayout = new QHBoxLayout(); pathLayout->setSpacing(4); QLabel *srcLabel = new QLabel("源文件:", this); m_srcLabel = srcLabel; pathLayout->addWidget(srcLabel);
		m_filePathEdit = new CustomLineEdit(this); m_filePathEdit->setPlaceholderText("请选择 .cpp 源文件"); m_filePathEdit->setReadOnly(false);
		connect(m_filePathEdit, &CustomLineEdit::editingFinished, this, [this]() { QString text = m_filePathEdit->text().trimmed(); if (QFileInfo::exists(text)) { m_currentSource = text; m_runBtn->setEnabled(true); } });
		m_browseBtn = new QPushButton("浏览", this); m_browseBtn->setToolTip("使用文件资源管理器选择文件.");
		connect(m_browseBtn, &QPushButton::clicked, this, [this]() { QString file = QFileDialog::getOpenFileName(this, "选择 C++ 源文件", "", "C++ 文件 (*.cpp);;所有文件 (*.*)"); if (!file.isEmpty()) { m_filePathEdit->setText(file); m_runBtn->setEnabled(true); m_currentSource = file; } });
		pathLayout->addWidget(m_filePathEdit, 1); pathLayout->addWidget(m_browseBtn);

		QHBoxLayout *paramLayout = new QHBoxLayout(); paramLayout->setSpacing(4);
		QLabel *flagsLabel = new QLabel("编译参数:", this); flagsLabel->setToolTip("传给编译器的参数,例如 -std=c++17 -O2 -Wall.");
		m_flagsEdit = new CustomLineEdit(this); m_flagsEdit->setText("-std=c++17 -O2 -Wall"); m_flagsEdit->setToolTip(flagsLabel->toolTip());
		QLabel *coreLabel = new QLabel("核心:", this); coreLabel->setToolTip("把被评测程序绑定的 CPU 核心编号.");
		m_coreEdit = new CustomLineEdit(this); m_coreEdit->setText("-1"); m_coreEdit->setFixedWidth(60); m_coreEdit->setToolTip(coreLabel->toolTip());
		m_runBtn = new QPushButton("开始评测", this); m_runBtn->setEnabled(false); m_settingsBtn = new QPushButton("设置", this);
		connect(m_settingsBtn, &QPushButton::clicked, this, [this]() { openSettings(); });
		
		connect(m_runBtn, &QPushButton::clicked, this, [this]() {
			if (m_batchMode) { startBatchEval(); return; }
			startSingleEval();
		});
		paramLayout->addWidget(flagsLabel); paramLayout->addWidget(m_flagsEdit, 1); paramLayout->addWidget(coreLabel); paramLayout->addWidget(m_coreEdit); paramLayout->addStretch();

		QHBoxLayout *limitLayout = new QHBoxLayout(); limitLayout->setSpacing(4);
		QLabel *limitLabel = new QLabel("OJ时限(ms):", this); m_ojLimitEdit = new CustomLineEdit(this); m_ojLimitEdit->setText("1000"); m_ojLimitEdit->setFixedWidth(64);
		QLabel *memLabel = new QLabel("内存(MB):", this); m_memLimitEdit = new CustomLineEdit(this); m_memLimitEdit->setText("256"); m_memLimitEdit->setFixedWidth(56);
		QLabel *refLabel = new QLabel("参考机因子:", this); m_refFactorEdit = new CustomLineEdit(this); m_refFactorEdit->setText("3"); m_refFactorEdit->setFixedWidth(48);
		m_calibBtn = new QPushButton("重新校准", this); connect(m_calibBtn, &QPushButton::clicked, this, [this]() { refreshCalibration(); });
		m_detailBtn = new QPushButton("评测详情", this); connect(m_detailBtn, &QPushButton::clicked, this, [this]() { openDetails(); });
		limitLayout->addWidget(limitLabel); limitLayout->addWidget(m_ojLimitEdit); limitLayout->addWidget(memLabel); limitLayout->addWidget(m_memLimitEdit); limitLayout->addWidget(refLabel); limitLayout->addWidget(m_refFactorEdit); limitLayout->addStretch();

		m_batchFolderContainer = new QWidget(this); m_batchFolderRow = new QHBoxLayout(m_batchFolderContainer); m_batchFolderRow->setContentsMargins(0, 0, 0, 0); m_batchFolderRow->setSpacing(4);
		QLabel *batchDirLabel = new QLabel("选手目录:", m_batchFolderContainer);
		m_batchFolderEdit = new CustomLineEdit(m_batchFolderContainer); m_batchFolderEdit->setPlaceholderText("请选择包含选手子文件夹的主目录"); m_batchFolderEdit->setReadOnly(true);
		m_batchBrowseBtn = new QPushButton("浏览", m_batchFolderContainer);
		connect(m_batchBrowseBtn, &QPushButton::clicked, this, [this]() { QString dir = QFileDialog::getExistingDirectory(this, "选择选手目录", ""); if (!dir.isEmpty()) { m_batchFolderEdit->setText(dir); m_batchBaseDir = dir; updateBatchRunBtnState(); } });
		m_batchFolderRow->addWidget(batchDirLabel); m_batchFolderRow->addWidget(m_batchFolderEdit, 1); m_batchFolderRow->addWidget(m_batchBrowseBtn); m_batchFolderContainer->setVisible(false);

		cardLayout->addWidget(m_batchFolderContainer); cardLayout->addLayout(pathLayout); cardLayout->addLayout(paramLayout); cardLayout->addLayout(limitLayout); 
		cardLayout->addWidget(m_logTabs, 1);

		QHBoxLayout *buttonRow = new QHBoxLayout(); buttonRow->setSpacing(8); buttonRow->addStretch(); buttonRow->addWidget(m_detailBtn);
		
		m_modeCombo = new QComboBox(this);
		m_modeCombo->addItem("普通模式");
		m_modeCombo->addItem("批量模式");
		m_modeCombo->setCurrentIndex(0);
		connect(m_modeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int idx) { setMode(idx == 1); });
		
		m_modeCombo->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
		m_calibBtn->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
		m_settingsBtn->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
		m_runBtn->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
		m_browseBtn->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
		m_detailBtn->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
		m_batchBrowseBtn->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);

		m_modeCombo->setMinimumWidth(120);
		m_calibBtn->setMinimumWidth(90);
		m_settingsBtn->setMinimumWidth(70);
		m_runBtn->setMinimumWidth(90);

		buttonRow->addWidget(m_modeCombo); buttonRow->addWidget(m_calibBtn); buttonRow->addWidget(m_settingsBtn); buttonRow->addWidget(m_runBtn);
		cardLayout->addLayout(buttonRow); mainLayout->addWidget(m_cardWidget);

		QString exeDir = QCoreApplication::applicationDirPath(); m_core = new EvaluatorCore(exeDir);
		applySettings(); refreshCalibration(); initLog();
	}

	~MicaWindow() { 
		if (m_batchResultsDialog) m_batchResultsDialog->deleteLater(); 
		if (m_singleThread) { m_singleThread->quit(); m_singleThread->wait(); delete m_singleThread; }
		if (m_batchThread) { m_batchThread->quit(); m_batchThread->wait(); delete m_batchThread; }
		if (m_logFile) { m_logFile->close(); delete m_logFile; m_logFile = nullptr; } 
		delete m_core; 
	}

	void initLog() { if (m_logFile) { m_logFile->close(); delete m_logFile; m_logFile = nullptr; } QString workDir = QCoreApplication::applicationDirPath() + "/evaluator_work_" + QString::number(QRandomGenerator::global()->bounded(1000000, 9999999)); QDir().mkpath(workDir); m_logFilePath = workDir + "/record.log"; m_logFile = new QFile(m_logFilePath); if (!m_logFile->open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Append)) { delete m_logFile; m_logFile = nullptr; } }

  protected:
	bool nativeEvent(const QByteArray &eventType, void *message, qintptr *result) override {
#ifdef Q_OS_WIN
		if (eventType == "windows_generic_MSG") { MSG *msg = reinterpret_cast<MSG *>(message); if (msg->message == WM_ERASEBKGND) { *result = 1; return true; } }
#endif
		return QMainWindow::nativeEvent(eventType, message, result);
	}
	void showEvent(QShowEvent *event) override { QMainWindow::showEvent(event); enableMica(); }
	
	void changeEvent(QEvent *event) override {
		if (event->type() == QEvent::ThemeChange || event->type() == QEvent::StyleChange) applySettings();
		QMainWindow::changeEvent(event);
	}

  private:
	CustomLineEdit *m_filePathEdit; QPushButton *m_browseBtn; CustomLineEdit *m_flagsEdit; CustomLineEdit *m_coreEdit; QPushButton *m_runBtn; QLabel *m_srcLabel = nullptr;
	CustomLineEdit *m_ojLimitEdit; CustomLineEdit *m_memLimitEdit; CustomLineEdit *m_refFactorEdit; QPushButton *m_calibBtn; QPushButton *m_detailBtn; QPushButton *m_settingsBtn;
	
	QTabWidget *m_logTabs = nullptr; QTextEdit *m_briefLog = nullptr; QTextEdit *m_fullLog = nullptr;

	QShortcut *m_runShortcut = nullptr; QShortcut *m_browseShortcut = nullptr; QShortcut *m_settingsShortcut = nullptr;
	CardWidget *m_cardWidget = nullptr; SettingsData m_settings; QString m_currentSource; double m_lastRefFactor = myd::kDefaultRefFactor;
	QVector<TestCaseResult> m_lastResults; QString m_lastCaseBase; bool m_hasResults = false; EvaluatorCore *m_core;

	bool m_batchMode = false; QString m_batchBaseDir;
	QVector<BatchEvalProblem> m_batchProblems; QVector<BatchContestantResult> m_batchResults; QVector<BatchContestantResult> m_batchWorkResults;
	BatchResultsDialog *m_batchResultsDialog = nullptr; QComboBox *m_modeCombo = nullptr;
	QHBoxLayout *m_batchFolderRow = nullptr; QWidget *m_batchFolderContainer = nullptr; CustomLineEdit *m_batchFolderEdit = nullptr; QPushButton *m_batchBrowseBtn = nullptr;

	QThread *m_singleThread = nullptr; EvaluatorCore *m_singleCore = nullptr;
	QThread *m_batchThread = nullptr; EvaluatorCore *m_batchCore = nullptr; 
	QString m_logFilePath; QFile *m_logFile = nullptr;

	void updateBatchRunBtnState() { m_runBtn->setEnabled(!m_batchBaseDir.isEmpty() && m_batchMode); }
	void refreshCalibration() {
		double refFactor = m_refFactorEdit->text().toDouble(); if (refFactor <= 0.0) refFactor = myd::kDefaultRefFactor;
		int rawCore = m_coreEdit->text().toInt(); int core = rawCore; if (core > 0) core -= 1; if (core < -1) core = -1; m_lastRefFactor = refFactor;
		appendBriefOutput("==================== CPU校准 ====================\n");
		appendBriefOutput("校准中(需数秒)...\n");

		myd::OJTimerResult res = myd::OJTimer::getInstance().doCalibrate(core, refFactor);

		appendBriefOutput(QString("校准完成: 综合速度因子 %1%2\n").arg(res.speedFactor, 0, 'f', 4).arg(res.stable ? "" : "  (警告:校准异常)"));

		QString logStr;
		logStr += QString("==================== CPU校准 ====================\n");
		logStr += QString("参考机因子:%1 (IPC×GHz), 参考指令数 = %2 指令/秒\n").arg(refFactor, 0, 'f', 3).arg(res.refIPS, 0, 'f', 3);
		logStr += QString("计时口径:%1\n").arg(res.highResTiming ? QStringLiteral("QPC 高分辨 (专用高优先级线程)") : QStringLiteral("系统时钟节拍 (兜底)"));
		static const char *const dom[] = {"整型", "浮点", "内存", "分支"};
		for (int d = 0; d < 4; ++d) {
			logStr += QString("  %1:IPS=%2e9  本地CPU=%3ms  因子=%4%5\n").arg(dom[d]).arg(res.domainIPS[d] / 1e9, 0, 'f', 4).arg(res.domainCPUMs[d], 0, 'f', 1).arg(res.domainFactor[d], 0, 'f', 4).arg(res.domainFactor[d] > 0.0 ? "" : QStringLiteral("  [该域无效]"));
		}
		logStr += QString("综合速度因子:%1\t").arg(res.speedFactor, 0, 'f', 4);
		logStr += QString("校准耗时:%1 ms%2\t").arg(res.calibWallMs, 0, 'f', 0).arg(res.stable ? "" : "  (警告:校准异常)");
		logStr += QString("实测综合 IPS:%1e9\t").arg(res.refIPS * res.speedFactor / 1e9, 0, 'f', 4);
		logStr += "\n==================== 校准结束 ====================\n\n";

		appendFullLog(logStr);
	}
	
	void applySettings() { 
		m_cardWidget->enabled = m_settings.enableCardUI; m_cardWidget->update();
		applyGlobalPalette(isSystemDarkMode());
		for (QWidget *w : qApp->topLevelWidgets()) {
			if (w->inherits("MicaWindow") || w->inherits("MicaDialog")) applyMicaToWindow(w, isSystemDarkMode());
			w->update();
		}
		applyShortcuts(); enableMica();
	}
	
	void applyShortcuts() {
		if (!m_runShortcut) { m_runShortcut = new QShortcut(this); connect(m_runShortcut, &QShortcut::activated, this, [this]() { if (m_runBtn->isEnabled()) m_runBtn->click(); }); }
		if (!m_browseShortcut) { m_browseShortcut = new QShortcut(this); connect(m_browseShortcut, &QShortcut::activated, this, [this]() { m_browseBtn->click(); }); }
		if (!m_settingsShortcut) { m_settingsShortcut = new QShortcut(this); connect(m_settingsShortcut, &QShortcut::activated, this, [this]() { openSettings(); }); }
		m_runShortcut->setKey(QKeySequence(m_settings.runHotkey)); m_browseShortcut->setKey(QKeySequence(m_settings.browseHotkey)); m_settingsShortcut->setKey(QKeySequence(m_settings.settingsHotkey));
	}
	
	void openSettings() { SettingsDialog *dlg = new SettingsDialog(&m_settings, this); connect(dlg, &QDialog::finished, this, [this](int) { applySettings(); }); dlg->setAttribute(Qt::WA_DeleteOnClose); dlg->show(); }
	
	void openDetails() {
		if (m_batchResultsDialog) { m_batchResultsDialog->show(); m_batchResultsDialog->raise(); m_batchResultsDialog->activateWindow(); return; }
		if (!m_batchResults.isEmpty() || !m_batchBaseDir.isEmpty() || !m_currentSource.isEmpty()) {
			QVector<BatchContestantResult> initialResults;
			if (m_batchMode) {
				initialResults = m_batchResults;
				if (initialResults.isEmpty()) { initDummyResults(); initialResults = m_batchResults; }
			} else {
				initialResults = m_batchResults; 
			}
			m_batchResultsDialog = new BatchResultsDialog("评测详情", initialResults, this);
			connect(m_batchResultsDialog, &BatchResultsDialog::destroyed, this, [this]() { m_batchResultsDialog = nullptr; });
			if (m_singleThread || m_batchThread) m_batchResultsDialog->setProgressLabel(QStringLiteral("评测进行中, 结果将实时同步…"));
			m_batchResultsDialog->show();
		} else {
			QMessageBox::information(this, "评测详情", "尚无评测结果。请先点击「开始评测」后再查看详情。");
		}
	}

	void initDummyResults() {
		m_batchResults.clear();
		QDir base(m_batchBaseDir); QStringList dirs = base.entryList(QStringList() << "*", QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
		for (const QString &dirName : dirs) { 
			if (dirName.compare("test", Qt::CaseInsensitive) == 0) continue; 
			BatchContestantResult cr; cr.dirPath = m_batchBaseDir + "/" + dirName; cr.name = dirName; cr.found = true; cr.problems.resize(m_batchProblems.size()); 
			for (int i = 0; i < m_batchProblems.size(); ++i) { cr.problems[i].problemName = m_batchProblems[i].name; cr.problems[i].srcFound = true; cr.problems[i].verdict = JudgeVerdict::OK; cr.problems[i].totalCount = 0; } 
			m_batchResults.append(cr); 
		}
	}

	void setMode(bool batch) {
		m_batchMode = batch;
		if (batch) { m_runBtn->setText("批量评测"); m_runBtn->setEnabled(!m_batchBaseDir.isEmpty()); m_srcLabel->setVisible(false); m_filePathEdit->setVisible(false); m_browseBtn->setVisible(false); m_batchFolderContainer->setVisible(batch); appendBriefOutput("切换到批量模式\n"); }
		else { m_runBtn->setText("开始评测"); m_runBtn->setEnabled(!m_currentSource.isEmpty()); m_srcLabel->setVisible(true); m_filePathEdit->setVisible(true); m_browseBtn->setVisible(true); m_batchFolderContainer->setVisible(batch); appendBriefOutput("切换到普通模式\n"); }
	}

	void startSingleEval() {
		if (m_currentSource.isEmpty()) return;
		QString flags = m_flagsEdit->text(); if (flags.isEmpty()) flags = "-std=c++17 -O2 -Wall";
		int rawCore = m_coreEdit->text().toInt(); int core = rawCore; if (core > 0) core -= 1; if (core < -1) core = -1;
		
		m_runBtn->setEnabled(false);
		appendBriefOutput("开始评测...\n");
		
		double refFactor = m_refFactorEdit->text().toDouble(); if (refFactor <= 0.0) refFactor = myd::kDefaultRefFactor;
		if (refFactor != m_lastRefFactor) { refreshCalibration(); } 

		JudgeLimits limits; limits.ojLimitMs = m_ojLimitEdit->text().toDouble(); limits.memLimitMB = m_memLimitEdit->text().toULongLong();
		limits.tleHardScale = m_settings.tleHardScale; limits.memHardScale = m_settings.memHardScale;
		if (limits.ojLimitMs <= 0.0) limits.ojLimitMs = 1000.0; if (limits.memLimitMB == 0) limits.memLimitMB = 256;

		m_batchProblems.clear();
		BatchEvalProblem p; p.name = QFileInfo(m_currentSource).baseName(); m_batchProblems.append(p);
		
		m_batchResults.clear();
		BatchContestantResult cr; cr.dirPath = QFileInfo(m_currentSource).absolutePath(); cr.name = "Single"; cr.found = true;
		cr.problems.resize(1); cr.problems[0].problemName = p.name; cr.problems[0].srcFound = true; cr.problems[0].verdict = JudgeVerdict::OK;
		m_batchResults.append(cr);
		m_batchWorkResults = m_batchResults;

		if (m_batchResultsDialog) { m_batchResultsDialog->close(); m_batchResultsDialog = nullptr; }
		m_batchResultsDialog = new BatchResultsDialog("评测详情 - " + p.name, m_batchWorkResults, this);
		connect(m_batchResultsDialog, &BatchResultsDialog::destroyed, this, [this]() { m_batchResultsDialog = nullptr; });
		m_batchResultsDialog->show();

		if (m_singleThread) { m_singleThread->quit(); m_singleThread->wait(); delete m_singleThread; m_singleThread = nullptr; }
		if (m_singleCore) { m_singleCore->deleteLater(); m_singleCore = nullptr; }
		
		m_singleThread = new QThread(this);
		m_singleCore = new EvaluatorCore(QCoreApplication::applicationDirPath());
		m_singleCore->moveToThread(m_singleThread);
		
		connect(m_singleThread, &QThread::finished, m_singleCore, &QObject::deleteLater);
		connect(m_singleThread, &QThread::started, m_singleCore, [this, core, limits, flags]() {
			QString compileOut;
			m_singleCore->singleEvaluate(m_currentSource, flags, core, limits, compileOut);
		});
		
		connect(m_singleCore, &EvaluatorCore::caseFinished, this, &MicaWindow::onCaseFinished, Qt::QueuedConnection);
		connect(m_singleCore, &EvaluatorCore::problemFinished, this, &MicaWindow::onProblemFinished, Qt::QueuedConnection);
		connect(m_singleCore, &EvaluatorCore::progressTick, this, &MicaWindow::onProgressTick, Qt::QueuedConnection);
		connect(m_singleCore, &EvaluatorCore::batchFinished, this, &MicaWindow::onBatchFinished, Qt::QueuedConnection);
		
		m_singleThread->start();
	}

	void startBatchEval() {
		if (m_batchBaseDir.isEmpty()) return;
		m_runBtn->setEnabled(false); appendBriefOutput("开始批量评测...\n");
		m_batchProblems.clear();
		{ QDir base(m_batchBaseDir); QStringList contestantDirs = base.entryList(QStringList() << "*", QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name); QSet<QString> seenNames;
		  for (const QString &dirName : contestantDirs) { if (dirName.compare("test", Qt::CaseInsensitive) == 0) continue; QDir sub(base.absoluteFilePath(dirName)); QStringList cppFiles = sub.entryList(QStringList() << "*.cpp", QDir::Files, QDir::Name); for (const QString &f : cppFiles) seenNames.insert(QFileInfo(f).baseName()); }
		  for (const QString &name : seenNames) { BatchEvalProblem p; p.name = name; m_batchProblems.append(p); } }
		std::sort(m_batchProblems.begin(), m_batchProblems.end(), [](const BatchEvalProblem &a, const BatchEvalProblem &b) { return a.name < b.name; });
		if (m_batchProblems.isEmpty()) { appendBriefOutput("错误: 未发现任何 .cpp 题目。\n"); m_runBtn->setEnabled(true); return; }

		QString flags = m_flagsEdit->text(); if (flags.isEmpty()) flags = "-std=c++17 -O2 -Wall";
		int rawCore = m_coreEdit->text().toInt(); int core = rawCore; if (core > 0) core -= 1; if (core < -1) core = -1;
		JudgeLimits limits; limits.ojLimitMs = m_ojLimitEdit->text().toDouble(); limits.memLimitMB = m_memLimitEdit->text().toULongLong();
		limits.tleHardScale = m_settings.tleHardScale; limits.memHardScale = m_settings.memHardScale;
		if (limits.ojLimitMs <= 0.0) limits.ojLimitMs = 1000.0; if (limits.memLimitMB == 0) limits.memLimitMB = 256;

		if (m_batchThread) { m_batchThread->quit(); m_batchThread->wait(); delete m_batchThread; m_batchThread = nullptr; }
		if (m_batchCore) { m_batchCore->deleteLater(); m_batchCore = nullptr; }
		m_batchThread = new QThread(this); m_batchCore = new EvaluatorCore(QCoreApplication::applicationDirPath()); m_batchCore->moveToThread(m_batchThread);

		connect(m_batchThread, &QThread::finished, m_batchCore, &QObject::deleteLater);
		connect(m_batchThread, &QThread::started, m_batchCore, [this, core, limits]() {
			QString flags = m_flagsEdit->text(); if (flags.isEmpty()) flags = "-std=c++17 -O2 -Wall";
			bool conflictDetected = false; QString compileOut;
			m_batchCore->batchEvaluate(m_batchBaseDir, flags, core, limits, m_batchProblems, compileOut, true, &conflictDetected);
		});
		
		connect(m_batchCore, &EvaluatorCore::caseFinished, this, &MicaWindow::onCaseFinished, Qt::QueuedConnection);
		connect(m_batchCore, &EvaluatorCore::problemFinished, this, &MicaWindow::onProblemFinished, Qt::QueuedConnection);
		connect(m_batchCore, &EvaluatorCore::progressTick, this, &MicaWindow::onProgressTick, Qt::QueuedConnection);
		connect(m_batchCore, &EvaluatorCore::batchFinished, this, &MicaWindow::onBatchFinished, Qt::QueuedConnection);
		
		m_batchWorkResults.clear();
		{ QDir base(m_batchBaseDir); QStringList dirs = base.entryList(QStringList() << "*", QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
		  for (const QString &dirName : dirs) { if (dirName.compare("test", Qt::CaseInsensitive) == 0) continue; BatchContestantResult cr; cr.dirPath = m_batchBaseDir + "/" + dirName; cr.name = dirName; cr.found = true; cr.problems.resize(m_batchProblems.size()); for (int i = 0; i < m_batchProblems.size(); ++i) { cr.problems[i].problemName = m_batchProblems[i].name; cr.problems[i].srcFound = true; cr.problems[i].verdict = JudgeVerdict::OK; cr.problems[i].totalCount = 0; } m_batchWorkResults.append(cr); } }
		
		if (m_batchResultsDialog) { m_batchResultsDialog->close(); m_batchResultsDialog = nullptr; }
		m_batchResultsDialog = new BatchResultsDialog("批量评测详情", m_batchWorkResults, this);
		connect(m_batchResultsDialog, &BatchResultsDialog::destroyed, this, [this]() { m_batchResultsDialog = nullptr; });
		m_batchResultsDialog->show();

		m_batchThread->start();
	}

	void onCaseFinished(const QString &contestantName, const QString &problemName, int caseIndex, int verdict, double cpuMs, double ojMs, double wallMs, double memMB, int score, const QString &inputFile, const QString &ansFile, const QString &expected, const QString &actual) {
		for (int ci = 0; ci < (int)m_batchWorkResults.size(); ++ci) {
			if (m_batchWorkResults[ci].name != contestantName) continue;
			auto &cr = m_batchWorkResults[ci];
			for (int pi = 0; pi < (int)cr.problems.size(); ++pi) {
				if (cr.problems[pi].problemName != problemName) continue;
				auto &pr = cr.problems[pi];
				if ((int)pr.cases.size() <= caseIndex) pr.cases.resize(caseIndex + 1);
				TestCaseResult &r = pr.cases[caseIndex];
				r.index = caseIndex + 1; r.verdict = verdict; r.cpuTimeMs = cpuMs; r.ojTimeMs = ojMs; r.wallTimeMs = wallMs; r.peakMemBytes = static_cast<size_t>(memMB * 1048576.0); r.score = score;
				r.inputFile = inputFile; r.ansFile = ansFile; r.expectedOutput = expected; r.actualOutput = actual;
				
				pr.totalCount = pr.cases.size(); pr.acCount = 0;
				int firstNonAc = JudgeVerdict::OK;
				for (const auto &tr : pr.cases) {
					if (tr.verdict == JudgeVerdict::AC) pr.acCount++;
					else if (firstNonAc == JudgeVerdict::OK) firstNonAc = tr.verdict;
				}
				// 与核心端 (runContestantProblem) 同一口径: 全 AC 才显示 AC,
				// 否则显示首个非 AC 判定 (WA/TLE/MLE/RE...), 保证评测过程中
				// 题目行的判定标志与逐点同步更新, 而非"完成后才显示"
				pr.verdict = (pr.acCount == pr.totalCount && pr.totalCount > 0) ? JudgeVerdict::AC : firstNonAc;
				
				int w = r.weight > 0 ? r.weight : r.multiplier;
				pr.totalWeightedScore += w;
				if (r.verdict == JudgeVerdict::AC) pr.rawScoreSum += w;
				if (pr.totalWeightedScore > 0) pr.score = qRound((double)pr.rawScoreSum * 100.0 / pr.totalWeightedScore);
				
				goto case_done;
			}
		}
	case_done:
		appendBriefOutput(QString("%1 %2 T%3:%4\n").arg(contestantName).arg(problemName).arg(caseIndex+1).arg(JudgeVerdict::toString(verdict)));
		// [实时] 标记: 本行在测试点完成的瞬间打印 (任意判定 AC/WA/TLE/MLE/RE 均如此),
		// 时间戳用于核对"判定随测试点到达即时传输, 而非评测结束才显示"
		appendFullLog(QString("[实时 %1] %2 测试点 %3 → %4 | CPU: %5ms | 墙钟: %6ms | 内存: %7MB | 得分: %8\n")
			.arg(QDateTime::currentDateTime().toString("HH:mm:ss.zzz"))
			.arg(contestantName, problemName)
			.arg(caseIndex+1).arg(JudgeVerdict::toString(verdict))
			.arg(cpuMs, 0, 'f', 1).arg(wallMs, 0, 'f', 1).arg(memMB, 0, 'f', 1).arg(score));
		if (m_batchResultsDialog) m_batchResultsDialog->refresh(m_batchWorkResults);
	}

	void onProblemFinished(const QString &contestantName, const QString &problemName) { 
		appendBriefOutput(QString("题目完成: %1 / %2\n").arg(contestantName, problemName)); 
		appendFullLog(QString("题目 [%1] 完成选手 [%2] 的评测\n").arg(problemName, contestantName));
	}
	
	void onProgressTick(int completed, int total) { 
		if (m_batchResultsDialog) m_batchResultsDialog->setProgress(completed, total); 
		appendFullLog(QString("[进度] 已完成 %1/%2\n").arg(completed).arg(total));
	}
	
	void onBatchFinished(bool ok, const QVector<BatchContestantResult> &results, const QString &output) {
		Q_UNUSED(ok);
		appendBriefOutput("评测已结束。\n");
		appendFullLog("==================== 评测结束 ====================\n");
		appendFullLog(output);
		
		m_batchResults = results; m_batchWorkResults.clear(); m_hasResults = true;
		if (m_batchResultsDialog) { m_batchResultsDialog->refresh(m_batchResults); m_batchResultsDialog->setProgressLabel(QStringLiteral("评测完成 ✓")); }
		else { m_batchResultsDialog = new BatchResultsDialog("评测详情", m_batchResults, this); connect(m_batchResultsDialog, &BatchResultsDialog::destroyed, this, [this]() { m_batchResultsDialog = nullptr; }); m_batchResultsDialog->show(); }
		m_runBtn->setEnabled(!m_batchBaseDir.isEmpty() || !m_currentSource.isEmpty());
	}

	void appendBriefOutput(const QString &text) {
		m_briefLog->moveCursor(QTextCursor::End);
		m_briefLog->insertPlainText(text);
		m_briefLog->moveCursor(QTextCursor::End);
	}
	
	void appendFullLog(const QString &text) {
		m_fullLog->moveCursor(QTextCursor::End);
		m_fullLog->insertPlainText(text);
		m_fullLog->moveCursor(QTextCursor::End);
		if (m_logFile && m_logFile->isOpen()) { QTextStream out(m_logFile); out << text; out.flush(); }
	}

	void enableMica() {
		if (QWidget *c = centralWidget()) c->setAutoFillBackground(false);
		applyMicaToWindow(this, isSystemDarkMode());
	}
};

int main(int argc, char *argv[])
{
	QApplication app(argc, argv);
	registerBatchEvalMetaTypes();
	QFont appFont = app.font(); appFont.setFamilies({"Cascadia Code", "Consolas", "Microsoft YaHei UI"}); app.setFont(appFont);
	MicaWindow w; w.show();
	return app.exec();
}