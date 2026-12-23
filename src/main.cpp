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
#include <QDesktopServices>
#include <QUrl>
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
#include <QJsonArray>
#include <QDateTime>
#include <QDialog>
#include <QGroupBox>
#include <QFormLayout>
#include <QDoubleSpinBox>
#include <QKeySequenceEdit>
#include <QShortcut>
#include <QCheckBox>
#include <QStyle>
#include <QSlider>
#include <QListWidget>
#include "selftest.hpp"
#include "plugin.hpp"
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
#include <memory>

#ifdef Q_OS_WIN
#include <windows.h>
#include <dwmapi.h>
#include <winreg.h>
#endif

#include "md.hpp"
#include "paths.hpp"
#include "record.hpp"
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

// 统一按钮创建: 所有命令按钮共用同一最小宽度与外观, 避免同类按钮出现多种样子
static QPushButton *makeBtn(const QString &text, QWidget *parent)
{
	QPushButton *b = new QPushButton(text, parent);
	b->setMinimumWidth(80);
	b->setFocusPolicy(Qt::NoFocus);
	return b;
}

// 去除只读视图选中高亮: 选中背景透明、文字保持原色, 观感与未选中一致 (主题切换后需重调)
static void stripSelectionHighlight(QWidget *w)
{
	if (!w) return;
	QPalette pal = qApp->palette();
	pal.setColor(QPalette::Highlight, Qt::transparent);
	pal.setColor(QPalette::HighlightedText, pal.color(QPalette::Text));
	w->setPalette(pal);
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
	QString compilerPath; // 编译器 (g++) 路径; 空 = 走 PATH 探测, 找不到则评测时报错提示在此指定
	int scoreDecimals = 1; // 分数显示小数位 (0-6); 评测结果与报告共用
	QString testlibHeaderDir; // testlib.h 目录; 空 = 应用目录内置 (third_party 随发布部署)
};

// MSIX 容器内应用目录与当前目录均不可写, 便携配置改放数据根目录
static QString settingsPortablePath() { return (myd::writableDataRoot().isEmpty() ? QDir::currentPath() : myd::writableDataRoot()) + "/kjudger_config.json"; }
static QString settingsAppDataPath() { return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/kjudger_config.json"; }
static QString settingsLegacyPortablePath() { return (myd::writableDataRoot().isEmpty() ? QDir::currentPath() : myd::writableDataRoot()) + "/mboj_config.json"; }
static QString settingsLegacyAppDataPath() { return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/mboj_config.json"; }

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
	if (cands.isEmpty()) { // 一次性迁移: 新文件名均无配置时回退旧版 mboj_config.json
		if (QFileInfo::exists(settingsLegacyPortablePath())) cands << settingsLegacyPortablePath();
		if (QFileInfo::exists(settingsLegacyAppDataPath())) cands << settingsLegacyAppDataPath();
	}
	QString best; double bestT = -1.0;
	for (const QString &c : cands) { const double t = settingsSavedAtOf(c); if (t > bestT) { bestT = t; best = c; } }
	if (best.isEmpty()) return d;
	QFile f(best); if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return d;
	QJsonObject o = QJsonDocument::fromJson(f.readAll()).object(); f.close();
	d.refFactor = o.value("refFactor").toDouble(3.0); d.tleHardScale = o.value("tleHardScale").toDouble(1.5); d.memHardScale = o.value("memHardScale").toDouble(1.5);
	d.runHotkey = o.value("runHotkey").toString("F5"); d.browseHotkey = o.value("browseHotkey").toString("Ctrl+O"); d.settingsHotkey = o.value("settingsHotkey").toString("Ctrl+,");
	d.enableCardUI = o.value("enableCardUI").toBool(true);
	d.compilerPath = o.value("compilerPath").toString();
	d.scoreDecimals = o.value("scoreDecimals").toInt(1);
	d.testlibHeaderDir = o.value("testlibHeaderDir").toString();
	if (d.refFactor <= 0.0) d.refFactor = 3.0; if (d.tleHardScale <= 0.0) d.tleHardScale = 1.5; if (d.memHardScale <= 0.0) d.memHardScale = 1.5;
	if (d.scoreDecimals < 0 || d.scoreDecimals > 6) d.scoreDecimals = 1;
	return d;
}

static void saveSettings(const SettingsData &d) {
	QJsonObject o;
	o["refFactor"] = d.refFactor; o["tleHardScale"] = d.tleHardScale; o["memHardScale"] = d.memHardScale;
	o["runHotkey"] = d.runHotkey; o["browseHotkey"] = d.browseHotkey; o["settingsHotkey"] = d.settingsHotkey;
	o["enableCardUI"] = d.enableCardUI;
	o["compilerPath"] = d.compilerPath;
	o["scoreDecimals"] = d.scoreDecimals;
	o["testlibHeaderDir"] = d.testlibHeaderDir;
	o["savedAt"] = (double)QDateTime::currentMSecsSinceEpoch();
	const QByteArray ba = QJsonDocument(o).toJson(QJsonDocument::Indented);
	bool primaryOk = false;
	QFile pf(settingsPortablePath()); if (pf.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) { pf.write(ba); pf.close(); primaryOk = true; }
	if (!primaryOk) { QFile af(settingsAppDataPath()); QDir().mkpath(QFileInfo(settingsAppDataPath()).absolutePath()); if (af.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) { af.write(ba); af.close(); } }
	else { QFile af(settingsAppDataPath()); QDir().mkpath(QFileInfo(settingsAppDataPath()).absolutePath()); if (af.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) { af.write(ba); af.close(); } }
	// 迁移收尾: 新文件名写入成功后清理旧版配置文件 (一次性)
	QFile::remove(settingsLegacyPortablePath());
	QFile::remove(settingsLegacyAppDataPath());
}


// Fluent 风格复选框: 指标区自绘 (√ 任意 DPI 都完整画在盒内), 控件本身不指定尺寸, sizeHint 走平台默认
class CardCheckBox : public QCheckBox
{
  public:
	using QCheckBox::QCheckBox;
	void paintEvent(QPaintEvent *e) override {
		Q_UNUSED(e);
		QPainter p(this);
		p.setRenderHint(QPainter::Antialiasing);
		const int S = qMax(12, QApplication::style()->pixelMetric(QStyle::PM_IndicatorWidth, nullptr, this));
		const int r = qMax(3, S / 3);
		const QRect box(2, (height() - S) / 2, S, S);
		const bool dark = isSystemDarkMode();
		if (isChecked()) {
			const QColor fill = dark ? QColor(0x4C, 0xC2, 0xFF) : QColor(0, 120, 212);
			const QColor chk = dark ? QColor(0x20, 0x20, 0x20) : QColor(255, 255, 255);
			p.setPen(Qt::NoPen);
			p.setBrush(fill);
			p.drawRoundedRect(box, r, r);
			QPen pen(chk, qMax(1.5, S / 8.0));
			pen.setCapStyle(Qt::RoundCap);
			pen.setJoinStyle(Qt::RoundJoin);
			p.setPen(pen);
			QPainterPath path;
			path.moveTo(box.left() + 0.25 * S, box.top() + 0.55 * S);
			path.lineTo(box.left() + 0.45 * S, box.top() + 0.72 * S);
			path.lineTo(box.left() + 0.78 * S, box.top() + 0.28 * S);
			p.drawPath(path);
		} else {
			const QColor border = dark ? QColor(255, 255, 255, 160) : QColor(96, 96, 96);
			QPen pen(border, qMax(1.0, S / 16.0));
			p.setPen(pen);
			p.setBrush(Qt::NoBrush);
			p.drawRoundedRect(box.adjusted(1, 1, -1, -1), r, r);
		}
		const int tx = box.right() + qMax(4, S / 4);
		p.setPen(palette().color(QPalette::WindowText));
		p.drawText(QRect(tx, 0, width() - tx, height()), Qt::AlignVCenter | Qt::AlignLeft, text());
	}
};

class SettingsDialog : public MicaDialog {
  public:
	explicit SettingsDialog(SettingsData *data, QWidget *parent = nullptr) : MicaDialog(parent), m_data(data) {
		m_initialData = *data; 
		setWindowTitle("设置"); setWindowFlags(Qt::Dialog | Qt::WindowCloseButtonHint); setWindowModality(Qt::NonModal);
		QVBoxLayout *root = new QVBoxLayout(this); 
		root->setContentsMargins(0, 0, 10, 10);
		root->setSpacing(6);
		
		QHBoxLayout *body = new QHBoxLayout(); body->setSpacing(8);
		m_navList = new QListWidget(this); m_navList->addItem("评测参数"); m_navList->addItem("界面美化"); m_navList->addItem("热键"); m_navList->addItem("记录管理");
		m_navList->setFrameShape(QFrame::NoFrame);
		// QListWidget 默认 sizeHint 过大, 会把内容列挤到窗口右缘导致复选框文字截断: 按内容 (最宽导航项文字) 设上限
		m_navList->setMaximumWidth(QFontMetrics(m_navList->font()).horizontalAdvance(QStringLiteral("记录管理")) + 60);
		body->addWidget(m_navList);
		
		m_stack = new QStackedWidget(this);
		QWidget *page1 = new QWidget(this); QFormLayout *f1 = new QFormLayout(page1); f1->setContentsMargins(8, 6, 8, 6);
		m_refFactorSpin = new QDoubleSpinBox(page1); m_refFactorSpin->setRange(0.1, 100.0); m_refFactorSpin->setDecimals(2); m_refFactorSpin->setValue(m_data->refFactor); f1->addRow("参考机因子 (IPC×GHz):", m_refFactorSpin);
		m_tleHardSpin = new QDoubleSpinBox(page1); m_tleHardSpin->setRange(0.1, 10.0); m_tleHardSpin->setDecimals(2); m_tleHardSpin->setValue(m_data->tleHardScale); f1->addRow("TLE 硬线比例:", m_tleHardSpin);
		m_memHardSpin = new QDoubleSpinBox(page1); m_memHardSpin->setRange(0.1, 10.0); m_memHardSpin->setDecimals(2); m_memHardSpin->setValue(m_data->memHardScale); f1->addRow("MEM 硬线比例:", m_memHardSpin);
		// 编译器路径行: 输入框 + 浏览 (过滤 g++*.exe); 留空则评测时走 PATH 探测
		m_compilerPathEdit = new QLineEdit(page1); m_compilerPathEdit->setText(m_data->compilerPath); m_compilerPathEdit->setPlaceholderText("留空时从PATH中发现");
		QPushButton *compBrowseBtn = makeBtn("浏览", page1);
		connect(compBrowseBtn, &QPushButton::clicked, this, [this]() {
			const QString file = QFileDialog::getOpenFileName(this, "选择 g++ 编译器", QCoreApplication::applicationDirPath(), "g++ (g++*.exe);;所有文件 (*.*)");
			if (!file.isEmpty()) m_compilerPathEdit->setText(file);
		});
		QHBoxLayout *compRow = new QHBoxLayout(); compRow->addWidget(m_compilerPathEdit, 1); compRow->addWidget(compBrowseBtn);
		f1->addRow("编译器路径:", compRow);
		// 新格式评测设置: 分数显示小数位 + testlib 头目录 (checker 编译 -I; 空 = 应用目录内置)
		m_scoreDecimalsSpin = new QSpinBox(page1); m_scoreDecimalsSpin->setRange(0, 6); m_scoreDecimalsSpin->setValue(m_data->scoreDecimals);
		f1->addRow("分数显示小数位:", m_scoreDecimalsSpin);
		m_testlibDirEdit = new QLineEdit(page1); m_testlibDirEdit->setText(m_data->testlibHeaderDir); m_testlibDirEdit->setPlaceholderText("空 = 应用目录内置 testlib.h");
		f1->addRow("testlib 头目录:", m_testlibDirEdit);
		QLabel *gppHint = new QLabel(page1);
		const auto updateGppHint = [this, gppHint]() {
			const QString t = m_compilerPathEdit->text().trimmed();
			if (!t.isEmpty()) { gppHint->setText(QStringLiteral("g++位置：") + t); return; }
			const QString found = QStandardPaths::findExecutable("g++.exe");
			gppHint->setText(found.isEmpty() ? QStringLiteral("g++位置：未在 PATH 中发现") : QStringLiteral("g++位置：") + found);
		};
		updateGppHint();
		f1->addRow("", gppHint);
		connect(m_compilerPathEdit, &QLineEdit::textChanged, this, updateGppHint);
		m_stack->addWidget(page1);
		
		QWidget *page2 = new QWidget(this); QVBoxLayout *f2 = new QVBoxLayout(page2); f2->setContentsMargins(8, 6, 8, 6);
		QHBoxLayout *cbRow = new QHBoxLayout();
		cbRow->addWidget(new QLabel("界面美化:", page2));
		m_enableCardUI = new CardCheckBox("启用卡片背景 (关闭直接透出 Mica)", page2);
		m_enableCardUI->setChecked(m_data->enableCardUI);
		cbRow->addWidget(m_enableCardUI);
		cbRow->addStretch(1);
		f2->addLayout(cbRow);
		f2->addStretch(1); // 尾部吸收剩余垂直空间, 复选框行保持自然顶部位置
		m_stack->addWidget(page2);

		QWidget *page3 = new QWidget(this); QFormLayout *f3 = new QFormLayout(page3); f3->setContentsMargins(8, 6, 8, 6);
		m_runHotEdit = new QKeySequenceEdit(page3); m_runHotEdit->setKeySequence(QKeySequence(m_data->runHotkey)); f3->addRow("开始评测:", m_runHotEdit);
		m_browseHotEdit = new QKeySequenceEdit(page3); m_browseHotEdit->setKeySequence(QKeySequence(m_data->browseHotkey)); f3->addRow("浏览文件:", m_browseHotEdit);
		m_settingsHotEdit = new QKeySequenceEdit(page3); m_settingsHotEdit->setKeySequence(QKeySequence(m_data->settingsHotkey)); f3->addRow("打开设置:", m_settingsHotEdit);
		m_stack->addWidget(page3);

		// 页面 4: 记录管理 (枚举 testresult/*, 删除/清除, 打开记录文件夹)
		QWidget *page4 = new QWidget(this); QVBoxLayout *f4 = new QVBoxLayout(page4); f4->setContentsMargins(8, 6, 8, 6);
		QLabel *archTip = new QLabel(QStringLiteral("双击打开评测详情; .zstd 会先解压到临时目录再重建。"), page4); f4->addWidget(archTip);
		m_archiveList = new QListWidget(page4); m_archiveList->setFrameShape(QFrame::NoFrame);
		f4->addWidget(m_archiveList, 1);
		stripSelectionHighlight(m_archiveList); // 只读展示: 去掉选中高亮
		m_archiveList->setFocusPolicy(Qt::NoFocus); // 只读展示: 无焦点高亮
		QHBoxLayout *archBtns = new QHBoxLayout();
		QPushButton *delBtn = makeBtn("删除选中", page4);
		QPushButton *clearBtn = makeBtn("清除全部", page4);
		QPushButton *openDirBtn = makeBtn("打开记录文件夹", page4);
		archBtns->addWidget(delBtn); archBtns->addWidget(clearBtn); archBtns->addStretch(); archBtns->addWidget(openDirBtn);
		f4->addLayout(archBtns);
		m_stack->addWidget(page4);
		refreshArchiveList();
		connect(delBtn, &QPushButton::clicked, this, [this]() { deleteSelectedArchive(); });
		connect(m_archiveList, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *it) { Q_UNUSED(it); openSelectedArchiveDetail(); });
		connect(clearBtn, &QPushButton::clicked, this, [this]() { clearAllArchivesConfirm(); });
		connect(openDirBtn, &QPushButton::clicked, this, []() { const QString root = myd::record::testresultRoot(); if (!root.isEmpty()) QDesktopServices::openUrl(QUrl::fromLocalFile(root)); });
		
		body->addWidget(m_stack, 1); root->addLayout(body);
		
		QHBoxLayout *btns = new QHBoxLayout(); 
		QPushButton *defBtn = makeBtn("恢复默认", this); 
		QPushButton *saveBtn = makeBtn("保存", this);
		QPushButton *cancelBtn = makeBtn("取消", this);
		QPushButton *applyBtn = makeBtn("应用", this);
		
		btns->addWidget(defBtn); btns->addStretch(); 
		btns->addWidget(saveBtn); btns->addWidget(cancelBtn); btns->addWidget(applyBtn);
		root->addLayout(btns);
		
		const QSize sz = sizeHint(); resize(qMax(880, sz.width()), qMax(620, sz.height())); m_navList->setCurrentRow(0);
		connect(m_navList, &QListWidget::currentRowChanged, m_stack, &QStackedWidget::setCurrentIndex);
		connect(defBtn, &QPushButton::clicked, this, [this]() {
			SettingsData d; m_refFactorSpin->setValue(d.refFactor); m_tleHardSpin->setValue(d.tleHardScale); m_memHardSpin->setValue(d.memHardScale);
			m_scoreDecimalsSpin->setValue(d.scoreDecimals); m_testlibDirEdit->setText(d.testlibHeaderDir);
			m_runHotEdit->setKeySequence(QKeySequence(d.runHotkey)); m_browseHotEdit->setKeySequence(QKeySequence(d.browseHotkey)); m_settingsHotEdit->setKeySequence(QKeySequence(d.settingsHotkey));
			m_enableCardUI->setChecked(d.enableCardUI);
			m_compilerPathEdit->setText(d.compilerPath);
		});
		connect(saveBtn, &QPushButton::clicked, this, [this]() { commit(); done(QDialog::Accepted); });
		connect(applyBtn, &QPushButton::clicked, this, [this]() { commit(); });
		connect(cancelBtn, &QPushButton::clicked, this, [this]() { *m_data = m_initialData; done(QDialog::Rejected); });
	}
	void showEvent(QShowEvent *e) override { MicaDialog::showEvent(e); applyNoHighlight(); }
	void commit() {
		m_data->refFactor = m_refFactorSpin->value(); m_data->tleHardScale = m_tleHardSpin->value(); m_data->memHardScale = m_memHardSpin->value();
		m_data->runHotkey = m_runHotEdit->keySequence().toString(); m_data->browseHotkey = m_browseHotEdit->keySequence().toString(); m_data->settingsHotkey = m_settingsHotEdit->keySequence().toString();
		m_data->enableCardUI = m_enableCardUI->isChecked();
		m_data->compilerPath = m_compilerPathEdit->text().trimmed();
		m_data->scoreDecimals = m_scoreDecimalsSpin->value();
		m_data->testlibHeaderDir = m_testlibDirEdit->text().trimmed();
		if (m_data->runHotkey.isEmpty()) m_data->runHotkey = "F5"; if (m_data->browseHotkey.isEmpty()) m_data->browseHotkey = "Ctrl+O"; if (m_data->settingsHotkey.isEmpty()) m_data->settingsHotkey = "Ctrl+,";
		saveSettings(*m_data);
	}
	// 记录管理: 刷新列表 (显示 名称 | 模式 | 状态), 每项存路径于 UserRole
	void applyNoHighlight() { stripSelectionHighlight(m_archiveList); }
	void refreshArchiveList() {
		if (!m_archiveList) return;
		m_archiveList->clear();
		const QVector<myd::record::ArchiveEntry> es = myd::record::enumerateArchives();
		for (const myd::record::ArchiveEntry &e : es) {
			QListWidgetItem *it = new QListWidgetItem(QStringLiteral("%1   [%2] %3").arg(e.name).arg(e.mode == "batch" ? "批量" : "普通").arg(e.status));
			it->setData(Qt::UserRole, e.path);
			it->setData(Qt::UserRole + 1, e.isZstd);
			m_archiveList->addItem(it);
		}
		if (m_archiveList->count() == 0) {
			QListWidgetItem *none = new QListWidgetItem(QStringLiteral("(无记录)"));
			none->setFlags(Qt::NoItemFlags);
			m_archiveList->addItem(none);
		}
	}
	void deleteSelectedArchive() {
		QListWidgetItem *it = m_archiveList->currentItem();
		if (!it || !(it->flags() & Qt::ItemIsEnabled)) return;
		const QString path = it->data(Qt::UserRole).toString();
		if (QMessageBox::question(this, "删除记录", QStringLiteral("确定删除记录 “%1” 吗?").arg(QFileInfo(path).fileName()), QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes) {
			if (myd::record::deleteArchive(path)) refreshArchiveList();
		}
	}
	void clearAllArchivesConfirm() {
		if (myd::record::enumerateArchives().isEmpty()) return;
		if (QMessageBox::question(this, "清除全部记录", QStringLiteral("确定清除全部评测记录吗? 此操作不可撤销。"), QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes) {
			myd::record::clearAllArchives(); refreshArchiveList();
		}
	}
  protected:
	void reject() override { *m_data = m_initialData; QDialog::reject(); }
  private:
	SettingsData *m_data; SettingsData m_initialData;
	QListWidget *m_navList; QStackedWidget *m_stack;
	QDoubleSpinBox *m_refFactorSpin, *m_tleHardSpin, *m_memHardSpin;
	QKeySequenceEdit *m_runHotEdit, *m_browseHotEdit, *m_settingsHotEdit;
	QCheckBox *m_enableCardUI;
	QLineEdit *m_compilerPathEdit; QListWidget *m_archiveList;
	QSpinBox *m_scoreDecimalsSpin = nullptr; QLineEdit *m_testlibDirEdit = nullptr;
	void openSelectedArchiveDetail();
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
		m_leftPane = makePane(QStringLiteral("正解输出"), leftRuns, false); m_rightPane = makePane(QStringLiteral("实际输出"), rightRuns, true);
		split->addWidget(m_leftPane); split->addWidget(m_rightPane);
		stripSelectionHighlight(m_leftPane); stripSelectionHighlight(m_rightPane);
		m_leftPane->setFocusPolicy(Qt::NoFocus); m_rightPane->setFocusPolicy(Qt::NoFocus); // 只读展示: 无焦点高亮
		split->setSizes({480, 480}); v->addWidget(split, 1);
	}
	void applyNoHighlight() { stripSelectionHighlight(m_leftPane); stripSelectionHighlight(m_rightPane); }
	void showEvent(QShowEvent *e) override { MicaDialog::showEvent(e); applyNoHighlight(); }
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
	QTextEdit *m_leftPane = nullptr; QTextEdit *m_rightPane = nullptr;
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

// 是否均分口径 (无显式 *倍率(>1)/@权重(>0) 且有测试点): 每测试点 = 100/测试点数
static bool isEvenScore(const BatchProblemResult &pr) { return pr.totalCount > 0 && !pr.scoreError && !hasExplicitScore(pr); }

// 单测试点得分显示: 均分口径 → 100/N (一位小数, AC 才给分); 加权口径 → 整型 tc.score
static QString caseScoreText(const BatchProblemResult &pr, const TestCaseResult &tc) {
	if (isEvenScore(pr)) {
		const double share = 100.0 / (double)pr.totalCount;
		return (tc.verdict == JudgeVerdict::AC) ? QString::number(share, 'f', 1) : QStringLiteral("0.0");
	}
	return (tc.score > 0) ? QString::number(tc.score) : QString();
}

// 题目级摘要文本 (与详情树 refresh() 的展示逻辑保持一致)
static QString problemSummaryCell(const BatchProblemResult &pr) {
	bool isWJ = (pr.verdict == JudgeVerdict::OK && pr.totalCount == 0 && !pr.scoreError);
	if (!pr.srcFound) return "源码未找到";
	if (isWJ) return "WJ";
	if (pr.scoreError) return "测试点编制错误";
	if (pr.verdict == JudgeVerdict::CE) return "CE";
	// 得分常显 (均分口径加 "均分" 标注, 加权口径加 "加权" 标注); 无测试点时不附得分
	if (pr.totalCount == 0) return JudgeVerdict::toString(pr.verdict);
	const QString scoreTag = isEvenScore(pr) ? QStringLiteral("均分") : QStringLiteral("加权");
	return JudgeVerdict::toString(pr.verdict) + QStringLiteral(" · ") + QString::number(pr.score) + QStringLiteral(" (") + scoreTag + QStringLiteral(")");
}

// JSON 报告 (P0): 机器可读全文, 精确分以字符串保留 ("33.3"/"100/3"); 诊断取自记录 info/detail
static QByteArray buildJsonReport(const QVector<BatchContestantResult> &contestants, const QString &statusText, const QString &recordDir)
{
	QJsonObject o;
	o["version"] = 1;
	o["title"] = statusText;
	QJsonObject info;
	{
		QFile f(recordDir + "info.json");
		if (f.open(QIODevice::ReadOnly))
		{
			info = QJsonDocument::fromJson(f.readAll()).object();
			f.close();
		}
	}
	QJsonObject detail;
	{
		QFile f(recordDir + "detail.json");
		if (f.open(QIODevice::ReadOnly))
		{
			detail = QJsonDocument::fromJson(f.readAll()).object();
			f.close();
		}
	}
	for (const char *k : { "mode", "status", "testName", "startTime", "configPath", "scoreMode" })
		if (info.contains(QLatin1String(k))) o[QLatin1String(k)] = info.value(QLatin1String(k));
	QJsonObject diag;
	diag["speedFactor"] = info.value("speedFactor");
	diag["jobSupported"] = info.value("jobSupported");
	diag["compileOut"] = detail.value("compileOut");
	diag["wrapperOut"] = detail.value("wrapperOut");
	o["diagnostics"] = diag;

	QJsonArray resArr;
	for (const BatchContestantResult &cr : contestants)
	{
		QJsonObject cj;
		cj["name"] = cr.name;
		cj["found"] = cr.found;
		QJsonArray pl;
		for (const BatchProblemResult &pr : cr.problems)
		{
			QJsonObject pj;
			pj["problem"] = pr.problemName;
			pj["verdict"] = JudgeVerdict::toString(pr.verdict);
			pj["score"] = pr.score;
			if (!pr.scoreExact.isEmpty()) pj["scoreExact"] = pr.scoreExact;
			if (!pr.comparisonModeName.isEmpty()) pj["comparisonMode"] = pr.comparisonModeName;
			if (pr.aborted) pj["aborted"] = true;
			if (pr.checkerFailed) pj["checkerFailed"] = true;
			if (!pr.subtasks.isEmpty())
			{
				QJsonArray subs;
				for (const SubtaskResult &st : pr.subtasks)
				{
					QJsonObject sj;
					sj["id"] = st.id;
					sj["bundled"] = st.bundled;
					sj["earnedExact"] = st.earnedExact;
					sj["maxExact"] = st.maxExact;
					QJsonArray pts;
					for (int idx : st.pointIndexes) pts.append(idx);
					sj["points"] = pts;
					subs.append(sj);
				}
				pj["subtasks"] = subs;
			}
			QJsonArray cs;
			for (const TestCaseResult &tc : pr.cases)
			{
				QJsonObject tj;
				tj["index"] = tc.index;
				tj["verdict"] = JudgeVerdict::toString(tc.verdict);
				tj["cpuMs"] = tc.cpuTimeMs;
				tj["ojMs"] = tc.ojTimeMs;
				tj["wallMs"] = tc.wallTimeMs;
				tj["memMB"] = tc.peakMemBytes / 1048576.0;
				tj["score"] = tc.score;
				tj["inputFile"] = tc.inputFile;
				tj["ansFile"] = tc.ansFile;
				if (!tc.scoreExact.isEmpty()) tj["scoreExact"] = tc.scoreExact;
				if (!tc.maxExact.isEmpty()) tj["maxExact"] = tc.maxExact;
				if (!tc.partialFraction.isEmpty()) tj["partialFraction"] = tc.partialFraction;
				if (tc.subtaskId > 0) tj["subtask"] = tc.subtaskId;
				if (!tc.note.isEmpty()) tj["note"] = tc.note;
				cs.append(tj);
			}
			pj["cases"] = cs;
			pl.append(pj);
		}
		cj["problems"] = pl;
		resArr.append(cj);
	}
	o["results"] = resArr;
	return QJsonDocument(o).toJson(QJsonDocument::Indented);
}

// 生成自包含 HTML 报告 (浅色调、可打印、浏览器直接打开)
static QString buildHtmlReport(const QString &title, const QVector<BatchContestantResult> &contestants, const QString &statusText, const QString &recordDir = QString()) {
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
			const bool showScore = pr.totalCount > 0; // 得分常显 (均分口径不再隐藏), 无测试点才省列
			const int cols = showScore ? 8 : 7;
			const QString scoreHead = showScore ? QString("<th>得分%1</th>").arg(isEvenScore(pr) ? QStringLiteral(" (均分)") : QStringLiteral(" (加权)")) : QString();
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
						.arg(scoreHead);
			for (const TestCaseResult &tc : pr.cases) {
				const QString vcls = verdictCssClass(tc.verdict);
				out += QString("<tr><td>%1</td><td>%2</td><td class=\"num\">%3</td><td class=\"num\">%4</td><td class=\"num\">%5</td><td class=\"num\">%6</td><td class=\"%7\">%8</td>%9</tr>\n")
							.arg(QString::number(tc.index), htmlEscape(tc.inputFile),
							 QString::number(tc.cpuTimeMs, 'f', 1), QString::number(tc.ojTimeMs, 'f', 1),
							 QString::number(tc.wallTimeMs, 'f', 1), QString::number(tc.peakMemBytes / 1048576.0, 'f', 1),
							 vcls, verdictLabel(tc.verdict),
							 showScore ? QString("<td class=\"num\">%1</td>").arg(caseScoreText(pr, tc)) : QString());
			}
			out += "</table>\n";
		}
	}

	// 高级诊断折叠区 (P0): 编译/wrapper 输出与评测环境, 默认收起; 不含原始 IO 正文
	QString diagHtml;
	if (!recordDir.isEmpty())
	{
		QFile df(recordDir + "detail.json");
		if (df.open(QIODevice::ReadOnly))
		{
			const QJsonObject d = QJsonDocument::fromJson(df.readAll()).object();
			df.close();
			const auto esc = [](const QString &s) { return QString(s).toHtmlEscaped(); };
			diagHtml += QStringLiteral("<p>speedFactor: %1 · jobSupported: %2 · status: %3</p>\n")
				.arg(esc(QString::number(d.value("speedFactor").toDouble()))).arg(d.value("jobSupported").toBool() ? "yes" : "no").arg(esc(d.value("status").toString()));
			const auto block = [&](const char *key, const QString &label) {
				const QString v = d.value(QLatin1String(key)).toString();
				if (!v.isEmpty()) diagHtml += QStringLiteral("<h4>%1</h4><pre>%2</pre>\n").arg(label, esc(v.left(20000)));
			};
			block("compileOut", QStringLiteral("编译输出"));
			block("wrapperOut", QStringLiteral("wrapper 输出"));
		}
	}
	if (!diagHtml.isEmpty())
		out += QStringLiteral("<details class=\"diag\"><summary>高级诊断 (点击展开)</summary>\n%1</details>\n").arg(diagHtml);
	out += "<footer>由 KJudger生成 · OJ(ms) 为参考机折算预估用时 · 判定: AC 正确 / WA 答案错误 / TLE-CPU CPU超时 / TLE-WALL 墙钟超时 / MLE 内存超限 / CE 编译错误 / RE 运行错误</footer>\n";
	out += "</body>\n</html>\n";
	return out;
}

class BatchResultsDialog : public MicaDialog {
  public:
	explicit BatchResultsDialog(const QString &title, const QVector<BatchContestantResult> &contestants, QWidget *parent = nullptr, const QString &recordDir = QString())
		: MicaDialog(parent), m_contestants(contestants), m_recordDir(recordDir) {
		setWindowTitle(title); setWindowFlags(Qt::Dialog | Qt::WindowCloseButtonHint); setWindowModality(Qt::NonModal); setAttribute(Qt::WA_DeleteOnClose); resize(960, 620);
		bool isDark = isSystemDarkMode();

		QVBoxLayout *v = new QVBoxLayout(this); v->setContentsMargins(8, 8, 8, 6); v->setSpacing(4);
		// 顶栏: 进度/状态标签靠左, "导出" 按钮靠右 (右上角)
		QHBoxLayout *topRow = new QHBoxLayout(); topRow->setContentsMargins(0, 0, 0, 0); topRow->setSpacing(4);
		m_progressLabel = new QLabel(this);
		// 复合导出按钮: 主点击 = 默认保存到记录目录 (result.html) 并定位高亮; 右侧下拉 = 另存到自定义位置
		m_exportBtn = new QToolButton(this);
		m_exportBtn->setText("导出");
		m_exportBtn->setToolTip("主点击: 保存到记录目录并在文件资源管理器中定位; 下拉: 另存到自定义位置");
		m_exportBtn->setFocusPolicy(Qt::NoFocus);
		m_exportBtn->setMinimumWidth(70);
		m_exportBtn->setPopupMode(QToolButton::MenuButtonPopup);
		QMenu *exportMenu = new QMenu(this);
		QAction *asAct = exportMenu->addAction("另存到… (自定义位置)");
		QAction *asJsonAct = exportMenu->addAction("另存 JSON 到… (自定义位置)");
		m_exportBtn->setMenu(exportMenu);
		connect(m_exportBtn, &QToolButton::clicked, this, &BatchResultsDialog::saveToRecord);
		connect(asAct, &QAction::triggered, this, &BatchResultsDialog::exportReport);
		connect(asJsonAct, &QAction::triggered, this, &BatchResultsDialog::exportJson);
		m_exportBtn->setEnabled(false); // 无记录目录时禁用主点击 (见 setRecordDir / refresh)
		if (!m_recordDir.isEmpty()) m_exportBtn->setEnabled(true);
		topRow->addWidget(m_progressLabel, 1); topRow->addWidget(m_exportBtn);
		v->addLayout(topRow);

		m_tree = new QTreeWidget(this);
		m_tree->setColumnCount(7);
		m_tree->setHeaderLabels({"选手 / 题目 / 测试点", "CPU(ms)", "OJ(ms)", "墙钟(ms)", "内存(MB)", "状态", "得分"});
		m_tree->setEditTriggers(QAbstractItemView::NoEditTriggers);
		m_tree->setSelectionMode(QAbstractItemView::SingleSelection);
		stripSelectionHighlight(m_tree); // 只读展示: 去掉选中高亮
		m_tree->setFocusPolicy(Qt::NoFocus); // 只读展示: 无焦点高亮
		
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
	// 设置记录目录 (主窗在 record::begin 后调用, 使主点击导出可用)
	void setRecordDir(const QString &dir) { m_recordDir = dir; m_exportBtn->setEnabled(!dir.isEmpty()); }
	void applyNoHighlight() { stripSelectionHighlight(m_tree); } // 主题切换后重剥, 防止选中态文字色残留
	void showEvent(QShowEvent *e) override { MicaDialog::showEvent(e); applyNoHighlight(); }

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
					// 得分常显 (均分口径加 "均分" 标注); 无测试点时不附
					const bool even = isEvenScore(pr);
					if (pr.totalCount > 0) probText += QString(" (%1)%2").arg(pr.score).arg(even ? " 均分" : "");
					probItem->setText(5, JudgeVerdict::toString(pr.verdict));
					probItem->setText(6, pr.totalCount > 0 ? QString::number(pr.score) : "");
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
					// 逐点得分常显 (均分口径 = 100/N 小数; 加权口径 = 整型分值)
					caseItem->setText(6, caseScoreText(pr, r));
					QColor cSc = verdictColor(r.verdict, isDark);
					caseItem->setForeground(5, cSc); caseItem->setForeground(6, cSc);
					
					for(int col=0; col<7; ++col) caseItem->setTextAlignment(col, Qt::AlignLeft | Qt::AlignVCenter);
					
					// ★ 将完整的 TestCaseResult 绑定到节点上，点击时直接读取，绝对防错位
					caseItem->setData(0, Qt::UserRole + 1, QVariant::fromValue(r));
				}
			}
		}
		// 得分列常显 (均分口径不再整列隐藏)
		m_tree->showColumn(6);
		updateProgressLabel();
	}

  private:
	void updateProgressLabel() { if (m_totalCases <= 0) m_progressLabel->setText(QStringLiteral("共 %1 位选手").arg(m_contestants.size())); else m_progressLabel->setText(QStringLiteral("已完整 %1/%2 测试点  |  共 %3 位选手").arg(m_completedCases).arg(m_totalCases).arg(m_contestants.size())); }

	// 复合导出主点击: 生成 result.html 到记录目录, 并在文件资源管理器定位高亮 (已压缩时目录已删, 此入口不适用)
	void saveToRecord() {
		if (m_contestants.isEmpty()) { QMessageBox::information(this, "导出", "尚无评测内容可导出。"); return; }
		if (m_recordDir.isEmpty()) { QMessageBox::information(this, "导出", "无关联记录目录, 请使用下拉菜单「另存到…」。"); return; }
		const QString htmlPath = m_recordDir + "result.html";
		QFile f(htmlPath);
		if (!f.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) { QMessageBox::critical(this, "导出", "无法写入记录目录:\n" + htmlPath); return; }
		QTextStream ts(&f);
		ts << buildHtmlReport(windowTitle(), m_contestants, m_progressLabel ? m_progressLabel->text() : QString(), m_recordDir);
		f.close();
		// JSON 报告同步落盘 (result.json, 与 result.html 同源)
		QFile jf(m_recordDir + "result.json");
		if (jf.open(QIODevice::WriteOnly | QIODevice::Truncate))
		{
			jf.write(buildJsonReport(m_contestants, m_progressLabel ? m_progressLabel->text() : QString(), m_recordDir));
			jf.close();
		}
		QProcess::startDetached(QStringLiteral("explorer.exe"), QStringList() << QStringLiteral("/select,") << QDir::toNativeSeparators(htmlPath));
	}

	// 导出当前详情 (m_contestants 为 refresh() 同步的最新快照, 评测中导出即为进行中的快照) 为 HTML 报告
	void exportReport() {
		if (m_contestants.isEmpty()) { QMessageBox::information(this, "导出", "尚无评测内容可导出。"); return; }
		const QString defName = QStringLiteral("评测详情报告_") + QDateTime::currentDateTime().toString("yyyyMMdd_hhmmss") + QStringLiteral(".html");
		// MSIX 容器内当前目录不可写, 导出默认目录改放数据根目录
		const QString exportDir = myd::writableDataRoot().isEmpty() ? QDir::currentPath() : myd::writableDataRoot();
		const QString chosen = QFileDialog::getSaveFileName(this, "导出 HTML 报告", exportDir + "/" + defName, "HTML 报告 (*.html)");
		if (chosen.isEmpty()) return;
		QFile f(chosen);
		if (!f.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
			QMessageBox::critical(this, "导出", "无法写入文件:\n" + chosen);
			return;
		}
		QTextStream ts(&f);
		ts << buildHtmlReport(windowTitle(), m_contestants, m_progressLabel ? m_progressLabel->text() : QString(), m_recordDir);
		f.close();
		QMessageBox::information(this, "导出", "导出成功:\n" + chosen);
	}

	// 导出 JSON 报告 (P0): 机器可读全文 + 精确分数值
	void exportJson() {
		if (m_contestants.isEmpty()) { QMessageBox::information(this, "导出", "尚无评测内容可导出。"); return; }
		const QString defName = QStringLiteral("评测报告_") + QDateTime::currentDateTime().toString("yyyyMMdd_hhmmss") + QStringLiteral(".json");
		const QString exportDir = myd::writableDataRoot().isEmpty() ? QDir::currentPath() : myd::writableDataRoot();
		const QString chosen = QFileDialog::getSaveFileName(this, "导出 JSON 报告", exportDir + "/" + defName, "JSON 报告 (*.json)");
		if (chosen.isEmpty()) return;
		QFile f(chosen);
		if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
			QMessageBox::critical(this, "导出", "无法写入文件:\n" + chosen);
			return;
		}
		f.write(buildJsonReport(m_contestants, m_progressLabel ? m_progressLabel->text() : QString(), m_recordDir));
		f.close();
		QMessageBox::information(this, "导出", "导出成功:\n" + chosen);
	}

	QVector<BatchContestantResult> m_contestants; QTreeWidget *m_tree; QLabel *m_progressLabel; QToolButton *m_exportBtn; QString m_recordDir; int m_completedCases = 0; int m_totalCases = 0;
};

// ==================== 设置-记录管理: 打开记录详情/报告 (复用 BatchResultsDialog) ====================
void SettingsDialog::openSelectedArchiveDetail()
{
	QListWidgetItem *it = m_archiveList->currentItem();
	if (!it || !(it->flags() & Qt::ItemIsEnabled)) return;
	const QString path = it->data(Qt::UserRole).toString();
	if (path.isEmpty()) return;
	const bool isZstd = it->data(Qt::UserRole + 1).toBool();
	QString recordDir = path;
	QString tempDir;
	if (isZstd) {
		recordDir = myd::record::openArchive(path, QStringLiteral("kj_archive"));
		if (recordDir.isEmpty()) { QMessageBox::warning(this, "打开归档", "归档损坏或缺少 zstd, 无法解压。"); return; }
		tempDir = QFileInfo(recordDir).absolutePath();
	}
	const QVector<BatchContestantResult> results = myd::record::loadDetail(recordDir);
	if (results.isEmpty()) {
		if (!tempDir.isEmpty()) QDir(tempDir).removeRecursively();
		QMessageBox::information(this, "打开详情", "该记录无可重建的评测详情 (detail.json 缺失或为空)。");
		return;
	}
	BatchResultsDialog *dlg = new BatchResultsDialog(QStringLiteral("评测详情 (存档)"), results, this, recordDir);
	connect(dlg, &QObject::destroyed, this, [tempDir]() { if (!tempDir.isEmpty()) QDir(tempDir).removeRecursively(); });
	dlg->show();
}



// ==================== 记录收尾 worker (独立 QThread, 不阻塞 batchFinished) ====================
// 在 GUI 线程收到 batchFinished 后由 MicaWindow 创建并 moveToThread; run() 在工作线程执行
// record::finish (落定数据文件) + record::compressToZstd (zstd 压缩), 结果存入成员,
// 经 QThread::finished (GUI 线程) 读回。纯 QObject, 无 Q_OBJECT, 避免新增 moc 目标。
class RecordCompressor : public QObject {
  public:
	RecordCompressor(myd::record::Session *s, const QVector<BatchContestantResult> &results,
					 const QString &compileOut, const QString &wrapperOut)
		: m_s(s), m_results(results), m_compileOut(compileOut), m_wrapperOut(wrapperOut) {}
	void run() {
		if (!m_s) { m_compressedOk = false; QThread::currentThread()->quit(); return; }
		myd::record::finish(*m_s, m_results, m_compileOut, m_wrapperOut);
		m_archive = myd::record::compressToZstd(*m_s);
		m_recordDir = m_s->root();
		m_compressedOk = !m_archive.isEmpty();
		QThread::currentThread()->quit();
	}
	QString recordDir() const { return m_recordDir; }
	QString archive() const { return m_archive; }
	bool compressedOk() const { return m_compressedOk; }
  private:
	myd::record::Session *m_s = nullptr;
	QVector<BatchContestantResult> m_results;
	QString m_compileOut, m_wrapperOut;
	QString m_recordDir, m_archive;
	bool m_compressedOk = false;
};

class MicaWindow : public QMainWindow {
  public:
	MicaWindow(QWidget *parent = nullptr) : QMainWindow(parent) {
		setWindowTitle("KJudger"); resize(1100, 800); setAttribute(Qt::WA_TranslucentBackground); setAttribute(Qt::WA_OpaquePaintEvent, false); m_settings = loadSettings();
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
		m_briefLog->setFocusPolicy(Qt::NoFocus); m_fullLog->setFocusPolicy(Qt::NoFocus); // 只读日志: 无焦点高亮
		
		m_logTabs->addTab(m_briefLog, "运行日志");
		m_logTabs->addTab(m_fullLog, "完整日志");

		QHBoxLayout *pathLayout = new QHBoxLayout(); pathLayout->setSpacing(4); QLabel *srcLabel = new QLabel("源文件:", this); m_srcLabel = srcLabel; pathLayout->addWidget(srcLabel);
		m_filePathEdit = new CustomLineEdit(this); m_filePathEdit->setPlaceholderText("请选择 .cpp 源文件"); m_filePathEdit->setReadOnly(false);
		connect(m_filePathEdit, &CustomLineEdit::editingFinished, this, [this]() { QString text = m_filePathEdit->text().trimmed(); if (QFileInfo::exists(text)) { m_currentSource = text; m_runBtn->setEnabled(true); } });
		m_browseBtn = makeBtn("浏览", this); m_browseBtn->setToolTip("使用文件资源管理器选择文件.");
		connect(m_browseBtn, &QPushButton::clicked, this, [this]() {
			// 新格式优先: problem.jsonc; 旧 .cpp 触发迁移检测 (P0: 迁移插件后续阶段, 先只读)
			QString file = QFileDialog::getOpenFileName(this, "选择题目配置或源文件", "", "题目配置 (problem.jsonc);;C++ 源文件 (legacy, 需迁移) (*.cpp);;所有文件 (*.*)");
			if (file.isEmpty()) return;
			m_filePathEdit->setText(file);
			if (file.endsWith(QStringLiteral(".jsonc"), Qt::CaseInsensitive))
			{
				m_currentConfig = file; m_configIsBatch = false; m_currentSource.clear(); m_runBtn->setEnabled(true);
				appendBriefOutput(QStringLiteral("已加载新格式题目: %1\n").arg(file));
				return;
			}
			const QString projDir = QFileInfo(file).absolutePath();
			const QString cfg = projDir + "/problem.jsonc";
			if (QFileInfo::exists(cfg))
			{
				m_currentConfig = cfg; m_configIsBatch = false; m_currentSource.clear(); m_runBtn->setEnabled(true);
				appendBriefOutput(QStringLiteral("检测到同目录新格式配置: %1\n").arg(cfg));
				return;
			}
			m_currentConfig.clear(); m_currentSource = file; m_runBtn->setEnabled(false);
			appendBriefOutput(QStringLiteral("旧格式普通项目: 触发迁移预览...\n"));
			const QString migratedCfg = tryMigrateLegacy(projDir, file);
			if (!migratedCfg.isEmpty())
			{
				m_currentConfig = migratedCfg; m_configIsBatch = false; m_currentSource.clear();
				m_filePathEdit->setText(migratedCfg);
				m_runBtn->setEnabled(true);
				return;
			}
			appendBriefOutput(QStringLiteral("迁移取消/不可用, 旧项目仅只读查看\n"));
		});
		pathLayout->addWidget(m_filePathEdit, 1); pathLayout->addWidget(m_browseBtn);

		QHBoxLayout *paramLayout = new QHBoxLayout(); paramLayout->setSpacing(4);
		QLabel *flagsLabel = new QLabel("编译参数:", this); flagsLabel->setToolTip("传给编译器的参数,例如 -std=c++17 -O2 -Wall.");
		m_flagsEdit = new CustomLineEdit(this); m_flagsEdit->setText("-std=c++17 -O2 -Wall"); m_flagsEdit->setToolTip(flagsLabel->toolTip());
		QLabel *coreLabel = new QLabel("核心:", this); coreLabel->setToolTip("把被评测程序绑定的 CPU 核心编号.");
		m_coreEdit = new CustomLineEdit(this); m_coreEdit->setText("-1"); m_coreEdit->setFixedWidth(60); m_coreEdit->setToolTip(coreLabel->toolTip());
		m_runBtn = makeBtn("开始评测", this); m_runBtn->setEnabled(false); m_settingsBtn = makeBtn("设置", this);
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
		m_calibBtn = makeBtn("重新校准", this); connect(m_calibBtn, &QPushButton::clicked, this, [this]() { refreshCalibration(); });
		m_detailBtn = makeBtn("评测详情", this); connect(m_detailBtn, &QPushButton::clicked, this, [this]() { openDetails(); });
		m_stopBtn = makeBtn("停止评测", this); m_stopBtn->setEnabled(false);
		connect(m_stopBtn, &QPushButton::clicked, this, [this]() {
			if (m_activeCore) { appendBriefOutput("请求中止评测...\n"); m_activeCore->requestAbort(); }
		});
		limitLayout->addWidget(limitLabel); limitLayout->addWidget(m_ojLimitEdit); limitLayout->addWidget(memLabel); limitLayout->addWidget(m_memLimitEdit); limitLayout->addWidget(refLabel); limitLayout->addWidget(m_refFactorEdit); limitLayout->addStretch();

		m_batchFolderContainer = new QWidget(this); m_batchFolderRow = new QHBoxLayout(m_batchFolderContainer); m_batchFolderRow->setContentsMargins(0, 0, 0, 0); m_batchFolderRow->setSpacing(4);
		QLabel *batchDirLabel = new QLabel("选手目录:", m_batchFolderContainer);
		m_batchFolderEdit = new CustomLineEdit(m_batchFolderContainer); m_batchFolderEdit->setPlaceholderText("请选择包含选手子文件夹的主目录"); m_batchFolderEdit->setReadOnly(true);
		m_batchBrowseBtn = makeBtn("浏览", m_batchFolderContainer);
		connect(m_batchBrowseBtn, &QPushButton::clicked, this, [this]() {
			QString dir = QFileDialog::getExistingDirectory(this, "选择比赛目录 (含 test.jsonc) 或旧批量目录", "");
			if (dir.isEmpty()) return;
			m_batchFolderEdit->setText(dir);
			const QString cfg = dir + "/test.jsonc";
			if (QFileInfo::exists(cfg))
			{
				m_currentConfig = cfg; m_configIsBatch = true; m_currentSource.clear(); m_batchBaseDir = dir; m_runBtn->setEnabled(true);
				appendBriefOutput(QStringLiteral("已加载新格式比赛: %1\n").arg(cfg));
			}
			else
			{
				m_currentConfig.clear(); m_configIsBatch = false; m_batchBaseDir = dir; m_runBtn->setEnabled(false);
				appendBriefOutput(QStringLiteral("旧格式批量项目: 触发迁移预览...\n"));
				const QString cfg = tryMigrateLegacy(dir, QString());
				if (!cfg.isEmpty())
				{
					m_currentConfig = cfg; m_configIsBatch = true; m_batchBaseDir = QFileInfo(cfg).absolutePath();
					m_batchFolderEdit->setText(m_batchBaseDir);
					m_runBtn->setEnabled(true);
					return;
				}
				appendBriefOutput(QStringLiteral("迁移取消/不可用, 旧项目仅只读查看\n"));
			}
		});
		m_batchFolderRow->addWidget(batchDirLabel); m_batchFolderRow->addWidget(m_batchFolderEdit, 1); m_batchFolderRow->addWidget(m_batchBrowseBtn); m_batchFolderContainer->setVisible(false);

		cardLayout->addWidget(m_batchFolderContainer); cardLayout->addLayout(pathLayout); cardLayout->addLayout(paramLayout); cardLayout->addLayout(limitLayout); 
		cardLayout->addWidget(m_logTabs, 1);

		QHBoxLayout *buttonRow = new QHBoxLayout(); buttonRow->setSpacing(8); buttonRow->addWidget(m_stopBtn); buttonRow->addStretch(); buttonRow->addWidget(m_detailBtn);
		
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

		buttonRow->addWidget(m_modeCombo); buttonRow->addWidget(m_calibBtn); buttonRow->addWidget(m_settingsBtn); buttonRow->addWidget(m_runBtn);
		cardLayout->addLayout(buttonRow); mainLayout->addWidget(m_cardWidget);

		QString exeDir = QCoreApplication::applicationDirPath(); m_core = new EvaluatorCore(exeDir);
		applySettings(); refreshCalibration(); initLog();
	}

	~MicaWindow() { 
		if (m_batchResultsDialog) m_batchResultsDialog->deleteLater(); 
		if (m_singleThread) { m_singleThread->quit(); m_singleThread->wait(); delete m_singleThread; }
		if (m_batchThread) { m_batchThread->quit(); m_batchThread->wait(); delete m_batchThread; }
		// 收尾压缩 worker 与记录会话/双日志
		if (m_recordCompressorThread) { m_recordCompressorThread->quit(); m_recordCompressorThread->wait(3000); delete m_recordCompressorThread; m_recordCompressorThread = nullptr; }
		if (m_recordCompressor) { delete m_recordCompressor; m_recordCompressor = nullptr; }
		closeRecordLogs();
		m_recordSession.reset();
		delete m_core; 
	}

	// 日志改由记录系统 (openRecordLogs/closeRecordLogs) 在每次评测时落到记录目录的 base.log/detail.log;
	// 旧的 evaluator_work/record.log 机制弃用, 此处保留空实现以兼容构造调用。
	void initLog() {}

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
	QPushButton *m_stopBtn = nullptr;
	
	QTabWidget *m_logTabs = nullptr; QTextEdit *m_briefLog = nullptr; QTextEdit *m_fullLog = nullptr;

	QShortcut *m_runShortcut = nullptr; QShortcut *m_browseShortcut = nullptr; QShortcut *m_settingsShortcut = nullptr;
	CardWidget *m_cardWidget = nullptr; SettingsData m_settings; QString m_currentSource; double m_lastRefFactor = myd::kDefaultRefFactor;
	QVector<TestCaseResult> m_lastResults; QString m_lastCaseBase; bool m_hasResults = false; EvaluatorCore *m_core;

	bool m_batchMode = false; QString m_batchBaseDir;
	QString m_currentConfig; // 新格式配置 (problem.jsonc / test.jsonc) 绝对路径; 空 = 未加载新格式项目
	bool m_configIsBatch = false; // m_currentConfig 是否批量比赛配置 (跨模式防误启用)
	QVector<BatchEvalProblem> m_batchProblems; QVector<BatchContestantResult> m_batchResults; QVector<BatchContestantResult> m_batchWorkResults;
	BatchResultsDialog *m_batchResultsDialog = nullptr; QComboBox *m_modeCombo = nullptr;
	QHBoxLayout *m_batchFolderRow = nullptr; QWidget *m_batchFolderContainer = nullptr; CustomLineEdit *m_batchFolderEdit = nullptr; QPushButton *m_batchBrowseBtn = nullptr;

	QThread *m_singleThread = nullptr; EvaluatorCore *m_singleCore = nullptr;
	QThread *m_batchThread = nullptr; EvaluatorCore *m_batchCore = nullptr; 
	EvaluatorCore *m_activeCore = nullptr; // 当前评测所用的核心 (取 lastWrapperOut 用)
	// 记录系统: 会话 (GUI 拥有) + 双日志文件 (GUI 独占写) + 收尾 worker
	std::unique_ptr<myd::record::Session> m_recordSession;
	QFile *m_baseLogFile = nullptr; QFile *m_detailLogFile = nullptr;
	RecordCompressor *m_recordCompressor = nullptr; QThread *m_recordCompressorThread = nullptr;

	void updateBatchRunBtnState() { m_runBtn->setEnabled(!m_currentConfig.isEmpty() && m_configIsBatch && m_batchMode); }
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
		stripSelectionHighlight(m_briefLog); stripSelectionHighlight(m_fullLog);
		for (QWidget *w : qApp->topLevelWidgets()) {
			if (w->inherits("MicaWindow") || w->inherits("MicaDialog")) applyMicaToWindow(w, isSystemDarkMode());
		// 对话框级重剥在各自 showEvent 完成; 此处仅重剥主窗日志 (对话框类无 Q_OBJECT, 不走 qobject_cast)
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

	// 旧格式项目迁移 (P0 格式插件): 调用已知迁移插件, 预览确认后原子提交
	// 返回生成的配置路径 (空 = 未迁移); sourceFile 空 = 批量模式
	QString tryMigrateLegacy(const QString &dir, const QString &sourceFile)
	{
		myd::plugin::MigratePlugin p;
		if (!myd::plugin::loadMigratePlugin(p))
		{
			QMessageBox::information(this, QStringLiteral("迁移插件"), p.error);
			return QString();
		}
		myd::plugin::HostContextV1 ctx;
		ctx.parentWindow = this;
		char errBuf[1024] = { 0 };
		char jsonBuf[8192] = { 0 };
		if (!p.interactiveMigrate(&ctx, dir.toUtf8().constData(), sourceFile.isEmpty() ? "" : sourceFile.toUtf8().constData(),
								  jsonBuf, (int)sizeof(jsonBuf), errBuf, (int)sizeof(errBuf)))
		{
			const QString msg = QString::fromUtf8(errBuf);
			if (!msg.isEmpty()) appendBriefOutput(QStringLiteral("迁移未完成: %1\n").arg(msg));
			return QString();
		}
		const QJsonObject o = QJsonDocument::fromJson(QByteArray(jsonBuf)).object();
		const QString cfg = o.value("configPath").toString();
		if (cfg.isEmpty()) return QString();
		appendBriefOutput(QStringLiteral("迁移完成: %1\n").arg(cfg));
		return cfg;
	}
	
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
		// 新格式: 运行前已按名单预构建 m_batchWorkResults; 旧目录枚举路径已随 legacy 直评移除
		m_batchResults = m_batchWorkResults;
	}

	void setMode(bool batch) {
		m_batchMode = batch;
		if (batch) { m_runBtn->setText("批量评测"); m_runBtn->setEnabled(!m_currentConfig.isEmpty() && m_configIsBatch); m_srcLabel->setVisible(false); m_filePathEdit->setVisible(false); m_browseBtn->setVisible(false); m_batchFolderContainer->setVisible(batch); appendBriefOutput("切换到批量模式\n"); }
		else { m_runBtn->setText("开始评测"); m_runBtn->setEnabled(!m_currentSource.isEmpty() || (!m_currentConfig.isEmpty() && !m_configIsBatch)); m_srcLabel->setVisible(true); m_filePathEdit->setVisible(true); m_browseBtn->setVisible(true); m_batchFolderContainer->setVisible(batch); appendBriefOutput("切换到普通模式\n"); }
	}

	// ==================== 记录系统 (会话 + 双日志 + 收尾 worker) ====================
	// 建记录会话并注入核心/双日志 (在 GUI 线程、moveToThread 之前调用)
	void setupRecord(myd::record::Mode mode, const QString &testName, const QString &sourceDir, const QStringList &contestants, const QString &flags, EvaluatorCore *core) {
		// 收尾上一场的压缩 worker (避免 use-after-free), 再释放旧会话
		if (m_recordCompressorThread) { m_recordCompressorThread->quit(); m_recordCompressorThread->wait(5000); delete m_recordCompressorThread; m_recordCompressorThread = nullptr; }
		if (m_recordCompressor) { delete m_recordCompressor; m_recordCompressor = nullptr; }
		m_recordSession.reset();
		closeRecordLogs();

		core->setCompilerPath(m_settings.compilerPath);
		const bool jobOk = core->probeJobSupport();
		const double sf = myd::OJTimer::getInstance().getSpeedFactor();
		m_recordSession = std::make_unique<myd::record::Session>(
			myd::record::begin(mode, testName, sourceDir, contestants, QStringLiteral("g++"), sf, jobOk, flags));
		m_recordSession->m_meta.configPath = m_currentConfig; // 新格式配置路径 (旧格式为空)
		core->setRecordSession(m_recordSession.get());
		openRecordLogs(m_recordSession->root());
		appendBriefOutput(QString("记录开始 | 模式: %1 | 测试名: %2\n").arg(mode == myd::record::Mode::Batch ? "批量" : "普通").arg(m_recordSession->meta().testName));
		if (!jobOk)
			appendFullLog("[提示] Job 对象不可用 (降级): TLE-CPU/MLE 峰值为 GetProcessMemoryInfo 近似值, TLE-WALL 保留\n");
	}

	// 打开记录目录内双日志 (GUI 独占写): base.log=关键事件, detail.log=事无巨细 (均 Truncate 新记录)
	void openRecordLogs(const QString &recordRoot) {
		if (recordRoot.isEmpty()) return;
		if (m_baseLogFile) { m_baseLogFile->close(); delete m_baseLogFile; m_baseLogFile = nullptr; }
		if (m_detailLogFile) { m_detailLogFile->close(); delete m_detailLogFile; m_detailLogFile = nullptr; }
		m_baseLogFile = new QFile(recordRoot + "base.log");
		m_baseLogFile->open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate);
		m_detailLogFile = new QFile(recordRoot + "detail.log");
		m_detailLogFile->open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate);
	}
	void closeRecordLogs() {
		if (m_baseLogFile) { m_baseLogFile->close(); delete m_baseLogFile; m_baseLogFile = nullptr; }
		if (m_detailLogFile) { m_detailLogFile->close(); delete m_detailLogFile; m_detailLogFile = nullptr; }
	}

	// 收尾 worker 完成 (GUI 线程): 记"记录已存档/未压缩"日志行, 写双日志收尾行, 释放会话
	void onRecordReady(const QString &recordDir, const QString &archivePath, bool compressedOk) {
		appendBriefOutput(compressedOk ? QString("记录已存档: %1\n").arg(archivePath) : QString("记录未压缩 (缺 zstd, 保留原目录): %1\n").arg(recordDir));
		if (m_detailLogFile && m_detailLogFile->isOpen())
		{
			QTextStream ts(m_detailLogFile);
			ts << "[" << QDateTime::currentDateTime().toString("HH:mm:ss.zzz") << "] 记录结束 | 存档: " << (compressedOk ? archivePath : "(未压缩)") << "\n";
			ts.flush();
		}
		if (m_baseLogFile && m_baseLogFile->isOpen())
		{
			QTextStream ts(m_baseLogFile);
			ts << "记录结束 | " << QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss") << " | " << (compressedOk ? "已压缩" : "未压缩") << "\n";
			ts.flush();
		}
		closeRecordLogs();
		// compressToZstd 已删除未压缩目录但 base.log/detail.log 被日志句柄占用未能删除; 句柄释放后再清理一次
		if (compressedOk && !recordDir.isEmpty())
		{
			QDir(recordDir).removeRecursively();
		}
		m_recordSession.reset();
	}


	void startSingleEval() {
		// 新格式配置驱动 (P0 唯一判题入口; 旧格式项目需先迁移, 见浏览逻辑提示)
		if (m_currentConfig.isEmpty())
		{
			appendBriefOutput("未加载新格式题目配置 (problem.jsonc)。旧格式项目需先经迁移插件生成配置 (P0 后续阶段)。\n");
			return;
		}
		QString flags = m_flagsEdit->text(); if (flags.isEmpty()) flags = "-std=c++17 -O2 -Wall";
		int rawCore = m_coreEdit->text().toInt(); int core = rawCore; if (core > 0) core -= 1; if (core < -1) core = -1;
		
		m_runBtn->setEnabled(false); m_stopBtn->setEnabled(true);
		appendBriefOutput("开始评测...\n");
		
		double refFactor = m_refFactorEdit->text().toDouble(); if (refFactor <= 0.0) refFactor = myd::kDefaultRefFactor;
		if (refFactor != m_lastRefFactor) { refreshCalibration(); } 

		JudgeLimits limits; limits.ojLimitMs = m_ojLimitEdit->text().toDouble(); limits.memLimitMB = m_memLimitEdit->text().toULongLong();
		limits.tleHardScale = m_settings.tleHardScale; limits.memHardScale = m_settings.memHardScale;
		if (limits.ojLimitMs <= 0.0) limits.ojLimitMs = 1000.0; if (limits.memLimitMB == 0) limits.memLimitMB = 256;

		m_batchResults.clear();
		BatchContestantResult cr; cr.dirPath = QFileInfo(m_currentConfig).absolutePath(); cr.name = "Single"; cr.found = true;
		m_batchResults.append(cr);
		m_batchWorkResults = m_batchResults;

		if (m_singleThread) { m_singleThread->quit(); m_singleThread->wait(); delete m_singleThread; m_singleThread = nullptr; }
		if (m_singleCore) { m_singleCore->deleteLater(); m_singleCore = nullptr; }
		
		m_singleThread = new QThread(this);
		m_singleCore = new EvaluatorCore(QCoreApplication::applicationDirPath());
		// 记录系统: 建会话 + 注入核心 + 开双日志 (在 moveToThread 前, GUI 线程完成)
		const QString projDir = QFileInfo(m_currentConfig).absolutePath();
		setupRecord(myd::record::Mode::Single, QDir(projDir).dirName(), projDir, QStringList(), flags, m_singleCore);
		m_activeCore = m_singleCore;
		m_singleCore->moveToThread(m_singleThread);

		if (m_batchResultsDialog) { m_batchResultsDialog->close(); m_batchResultsDialog = nullptr; }
		m_batchResultsDialog = new BatchResultsDialog(QStringLiteral("评测详情 - %1").arg(QDir(projDir).dirName()), m_batchWorkResults, this, m_recordSession ? m_recordSession->root() : QString());
		connect(m_batchResultsDialog, &BatchResultsDialog::destroyed, this, [this]() { m_batchResultsDialog = nullptr; });
		m_batchResultsDialog->show();
		
		connect(m_singleThread, &QThread::finished, m_singleCore, &QObject::deleteLater);
		connect(m_singleThread, &QThread::started, m_singleCore, [this, core, limits, flags]() {
			QString compileOut;
			EvaluatorCore::GroupEvalSpec spec;
			spec.projectDir = QFileInfo(m_currentConfig).absolutePath();
			spec.configPath = m_currentConfig;
			spec.core = core;
			spec.globalOjLimitMs = limits.ojLimitMs;
			spec.globalMemMB = limits.memLimitMB;
			spec.globalFlags = flags;
			spec.tleHardScale = m_settings.tleHardScale;
			spec.memHardScale = m_settings.memHardScale;
			spec.testlibDir = m_settings.testlibHeaderDir.isEmpty() ? QCoreApplication::applicationDirPath() : m_settings.testlibHeaderDir;
			spec.isBatch = false;
			m_singleCore->evaluateGroups(spec, compileOut);
		});
		
		connect(m_singleCore, &EvaluatorCore::caseFinished, this, &MicaWindow::onCaseFinished, Qt::QueuedConnection);
		connect(m_singleCore, &EvaluatorCore::problemFinished, this, &MicaWindow::onProblemFinished, Qt::QueuedConnection);
		connect(m_singleCore, &EvaluatorCore::progressTick, this, &MicaWindow::onProgressTick, Qt::QueuedConnection);
		connect(m_singleCore, &EvaluatorCore::batchFinished, this, &MicaWindow::onBatchFinished, Qt::QueuedConnection);
		
		m_singleThread->start();
	}

	void startBatchEval() {
		// 新格式比赛配置驱动 (P0 唯一判题入口)
		if (m_currentConfig.isEmpty())
		{
			appendBriefOutput("未加载新格式比赛配置 (test.jsonc)。旧格式批量项目需先经迁移插件 (P0 后续阶段)。\n");
			return;
		}
		m_runBtn->setEnabled(false); m_stopBtn->setEnabled(true); appendBriefOutput("开始批量评测...\n");
		m_batchProblems.clear();

		QString flags = m_flagsEdit->text(); if (flags.isEmpty()) flags = "-std=c++17 -O2 -Wall";
		int rawCore = m_coreEdit->text().toInt(); int core = rawCore; if (core > 0) core -= 1; if (core < -1) core = -1;
		JudgeLimits limits; limits.ojLimitMs = m_ojLimitEdit->text().toDouble(); limits.memLimitMB = m_memLimitEdit->text().toULongLong();
		limits.tleHardScale = m_settings.tleHardScale; limits.memHardScale = m_settings.memHardScale;
		if (limits.ojLimitMs <= 0.0) limits.ojLimitMs = 1000.0; if (limits.memLimitMB == 0) limits.memLimitMB = 256;

		if (m_batchThread) { m_batchThread->quit(); m_batchThread->wait(); delete m_batchThread; m_batchThread = nullptr; }
		if (m_batchCore) { m_batchCore->deleteLater(); m_batchCore = nullptr; }
		m_batchThread = new QThread(this); m_batchCore = new EvaluatorCore(QCoreApplication::applicationDirPath());

		// 记录系统: 批量会话 + 整拷各选手源目录 (moveToThread 前, GUI 线程完成)
		QStringList contestantNames;
		QStringList taskSlugs;
		{
			const myd::cfg::ContestLoad cl = myd::cfg::loadContestFile(m_currentConfig);
			for (const myd::cfg::ContestantEntry &c : cl.contest.contestants) contestantNames.append(c.slug);
			for (const myd::cfg::TaskConfig &t : cl.contest.tasks) taskSlugs.append(t.slug);
		}
		const QString projDir = QFileInfo(m_currentConfig).absolutePath();
		const QString srcRoot = projDir + "/source";
		setupRecord(myd::record::Mode::Batch, QStringLiteral("batch_") + QDateTime::currentDateTime().toString("yyyyMMdd_hhmmss"), QString(), contestantNames, flags, m_batchCore);
		if (m_recordSession) {
			for (const QString &dn : contestantNames)
				myd::record::copyContestantSource(*m_recordSession, dn, srcRoot + "/" + dn);
		}
		m_activeCore = m_batchCore;
		m_batchCore->moveToThread(m_batchThread);

		connect(m_batchThread, &QThread::finished, m_batchCore, &QObject::deleteLater);
		connect(m_batchThread, &QThread::started, m_batchCore, [this, core, limits, flags]() {
			QString compileOut;
			EvaluatorCore::GroupEvalSpec spec;
			spec.projectDir = QFileInfo(m_currentConfig).absolutePath();
			spec.configPath = m_currentConfig;
			spec.sourceRoot = spec.projectDir + "/source";
			spec.core = core;
			spec.globalOjLimitMs = limits.ojLimitMs;
			spec.globalMemMB = limits.memLimitMB;
			spec.globalFlags = flags;
			spec.tleHardScale = m_settings.tleHardScale;
			spec.memHardScale = m_settings.memHardScale;
			spec.testlibDir = m_settings.testlibHeaderDir.isEmpty() ? QCoreApplication::applicationDirPath() : m_settings.testlibHeaderDir;
			spec.isBatch = true;
			m_batchCore->evaluateGroups(spec, compileOut);
		});
		
		connect(m_batchCore, &EvaluatorCore::caseFinished, this, &MicaWindow::onCaseFinished, Qt::QueuedConnection);
		connect(m_batchCore, &EvaluatorCore::problemFinished, this, &MicaWindow::onProblemFinished, Qt::QueuedConnection);
		connect(m_batchCore, &EvaluatorCore::progressTick, this, &MicaWindow::onProgressTick, Qt::QueuedConnection);
		connect(m_batchCore, &EvaluatorCore::batchFinished, this, &MicaWindow::onBatchFinished, Qt::QueuedConnection);
		
		m_batchWorkResults.clear();
		for (const QString &slug : contestantNames)
		{
			BatchContestantResult cr; cr.dirPath = srcRoot + "/" + slug; cr.name = slug; cr.found = true;
			cr.problems.resize(taskSlugs.size());
			for (int i = 0; i < taskSlugs.size(); ++i) { cr.problems[i].problemName = taskSlugs[i]; cr.problems[i].srcFound = true; cr.problems[i].verdict = JudgeVerdict::OK; cr.problems[i].totalCount = 0; }
			m_batchWorkResults.append(cr);
		}
		
		if (m_batchResultsDialog) { m_batchResultsDialog->close(); m_batchResultsDialog = nullptr; }
		m_batchResultsDialog = new BatchResultsDialog("批量评测详情", m_batchWorkResults, this, m_recordSession ? m_recordSession->root() : QString());
		connect(m_batchResultsDialog, &BatchResultsDialog::destroyed, this, [this]() { m_batchResultsDialog = nullptr; });
		m_batchResultsDialog->show();

		m_batchThread->start();
	}

	void onCaseFinished(const QString &contestantName, const QString &problemName, int caseIndex, int verdict, double cpuMs, double ojMs, double wallMs, double memMB, int score, const QString &inputFile, const QString &ansFile, const QString &expected, const QString &actual) {
		QString scoreText; // 逐点得分显示 (均分=100/N 一位小数; 加权=整型), 命中 pr 后计算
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
				// 逐点得分显示文本 (均分口径 = 100/N 一位小数, 加权口径 = 整型分值)
				if (isEvenScore(pr)) {
					const double share = pr.totalCount > 0 ? 100.0 / (double)pr.totalCount : 0.0;
					scoreText = (verdict == JudgeVerdict::AC) ? QString::number(share, 'f', 1) : QStringLiteral("0.0");
				} else {
					scoreText = (score > 0) ? QString::number(score) : QString();
				}
				
				goto case_done;
			}
		}
	case_done:
		appendBriefOutput(QString("%1 %2 T%3: %4 | 得分: %5 | OJ: %6ms\n").arg(contestantName).arg(problemName).arg(caseIndex+1).arg(JudgeVerdict::toString(verdict)).arg(scoreText).arg(ojMs, 0, 'f', 1));
		// [实时] 标记: 本行在测试点完成的瞬间打印 (任意判定 AC/WA/TLE/MLE/RE 均如此),
		// 时间戳用于核对"判定随测试点到达即时传输, 而非评测结束才显示"
		appendFullLog(QString("[实时 %1] %2 测试点 %3 → %4 | CPU: %5ms | 墙钟: %6ms | 内存: %7MB | 得分: %8\n")
			.arg(QDateTime::currentDateTime().toString("HH:mm:ss.zzz"))
			.arg(contestantName, problemName)
			.arg(caseIndex+1).arg(JudgeVerdict::toString(verdict))
			.arg(cpuMs, 0, 'f', 1).arg(wallMs, 0, 'f', 1).arg(memMB, 0, 'f', 1).arg(scoreText));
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
	
	void onBatchFinished(bool ok, const QVector<BatchContestantResult> &results, const QString &output, bool aborted) {
		Q_UNUSED(ok);
		m_stopBtn->setEnabled(false);
		// 中止状态写入记录 (RecordCompressor 收尾前)
		if (m_recordSession && aborted)
			m_recordSession->m_meta.status = QStringLiteral("aborted");
		appendBriefOutput(aborted ? "评测已中止 (部分结果已保存)。\n" : "评测已结束。\n");
		appendFullLog(aborted ? "==================== 评测已中止 ====================\n" : "==================== 评测结束 ====================\n");
		appendFullLog(output);
		
		m_batchResults = results; m_batchWorkResults.clear(); m_hasResults = true;
		if (m_batchResultsDialog) { m_batchResultsDialog->refresh(m_batchResults); m_batchResultsDialog->setProgressLabel(QStringLiteral("评测完成 ✓")); }
		else { m_batchResultsDialog = new BatchResultsDialog("评测详情", m_batchResults, this); connect(m_batchResultsDialog, &BatchResultsDialog::destroyed, this, [this]() { m_batchResultsDialog = nullptr; }); m_batchResultsDialog->show(); }
		m_runBtn->setEnabled(!m_currentConfig.isEmpty() || !m_currentSource.isEmpty());

		// 收尾: 独立 QThread worker 做 record::finish + compressToZstd (不阻塞详情弹窗)
		if (m_recordSession) {
			const QString wrapperOut = m_activeCore ? m_activeCore->lastWrapperOut() : QString();
			m_recordCompressor = new RecordCompressor(m_recordSession.get(), results, output, wrapperOut);
			m_recordCompressorThread = new QThread(this);
			m_recordCompressor->moveToThread(m_recordCompressorThread);
			connect(m_recordCompressorThread, &QThread::started, m_recordCompressor, [this]() { if (m_recordCompressor) m_recordCompressor->run(); });
			connect(m_recordCompressorThread, &QThread::finished, this, [this]() {
				if (m_recordCompressor) {
					onRecordReady(m_recordCompressor->recordDir(), m_recordCompressor->archive(), m_recordCompressor->compressedOk());
					delete m_recordCompressor; m_recordCompressor = nullptr;
				}
				m_recordCompressorThread->deleteLater(); m_recordCompressorThread = nullptr;
			});
			m_recordCompressorThread->start();
		}
	}

	void appendBriefOutput(const QString &text) {
		m_briefLog->moveCursor(QTextCursor::End);
		m_briefLog->insertPlainText(text);
		m_briefLog->moveCursor(QTextCursor::End);
		// 双日志: 关键事件同步落 base.log (记录目录内)
		if (m_baseLogFile && m_baseLogFile->isOpen()) { QTextStream out(m_baseLogFile); out << text; out.flush(); }
	}
	
	void appendFullLog(const QString &text) {
		m_fullLog->moveCursor(QTextCursor::End);
		m_fullLog->insertPlainText(text);
		m_fullLog->moveCursor(QTextCursor::End);
		// 双日志: 事无巨细同步落 detail.log (记录目录内)
		if (m_detailLogFile && m_detailLogFile->isOpen()) { QTextStream out(m_detailLogFile); out << text; out.flush(); }
	}

	void enableMica() {
		if (QWidget *c = centralWidget()) c->setAutoFillBackground(false);
		applyMicaToWindow(this, isSystemDarkMode());
	}
};



int main(int argc, char *argv[])
{
	// 隐藏自检入口: QT.exe --selftest config (纯函数断言; 结果写 stderr + <应用目录>\selftest_result.txt)
	{
		QStringList args;
		for (int i = 1; i < argc; ++i) args.append(QString::fromLocal8Bit(argv[i]));
		const int si = args.indexOf(QStringLiteral("--selftest"));
		if (si >= 0 && si + 1 < argc)
		{
			QString details;
			const int fails = myd::runSelfTest(args.at(si + 1), details);
			QTextStream err(stderr);
			err << details;
			err.flush();
			// 无 QCoreApplication 实例前 applicationDirPath 为空, 结果文件落当前目录 (验证时 CWD=应用目录)
			QString resDir = QCoreApplication::applicationDirPath();
			if (resDir.isEmpty()) resDir = QDir::currentPath();
			QFile outF(resDir + "/selftest_result.txt");
			if (outF.open(QIODevice::WriteOnly | QIODevice::Truncate))
			{
				QTextStream ts(&outF);
				ts << details;
				ts.flush();
				outF.close();
			}
			return fails == 0 ? 0 : 1;
		}
	}
	// 无头评测入口: QT.exe --eval <problem.jsonc|test.jsonc> [--batch]
	// (E2E 验证/脚本复现; 跳过记录系统与校准, 结果摘要写 stderr, 退出码 0/1)
	{
		QStringList args;
		for (int i = 1; i < argc; ++i) args.append(QString::fromLocal8Bit(argv[i]));
		const int ei = args.indexOf(QStringLiteral("--eval"));
		if (ei >= 0 && ei + 1 < args.size())
		{
		const QString cfgPath = args.at(ei + 1);
		const bool batchEval = args.contains(QStringLiteral("--batch"));
		if (!QFileInfo::exists(cfgPath))
			{
				fprintf(stderr, "config not found: %s\n", cfgPath.toUtf8().constData());
				return 1;
			}
			// 无头模式自建 QCoreApplication (applicationDirPath 需要实例)
			QCoreApplication headlessApp(argc, argv);
			const SettingsData headlessSettings = loadSettings();
			EvaluatorCore core(QFileInfo(QString::fromLocal8Bit(argv[0])).absolutePath());
			core.setCompilerPath(headlessSettings.compilerPath);
			core.probeJobSupport();
			EvaluatorCore::GroupEvalSpec spec;
			spec.projectDir = QFileInfo(cfgPath).absolutePath();
			spec.configPath = cfgPath;
			spec.sourceRoot = spec.projectDir + "/source";
			spec.core = -1;
			spec.globalOjLimitMs = 1000.0;
			spec.globalMemMB = 256;
			spec.globalFlags = QStringLiteral("-std=c++17 -O2");
			spec.tleHardScale = 1.5;
			spec.memHardScale = 1.5;
			spec.testlibDir = QFileInfo(QString::fromLocal8Bit(argv[0])).absolutePath();
			spec.isBatch = batchEval;
			QString out;
			QObject::connect(&core, &EvaluatorCore::caseFinished, &core, [](const QString &cn, const QString &pn, int ci, int v,
				double, double, double, double, int, const QString &, const QString &, const QString &, const QString &) {
				fprintf(stderr, "  [point] %s %s #%d -> %s\n", cn.toUtf8().constData(), pn.toUtf8().constData(), ci + 1, JudgeVerdict::toString(v).toUtf8().constData());
			}, Qt::DirectConnection);
			// 无头记录 (E2E 验证 info/status/case 新字段与 .zstd 归档)
			QVector<BatchContestantResult> evalResults;
			bool evalAborted = false;
			QObject::connect(&core, &EvaluatorCore::batchFinished, &core, [&](bool, const QVector<BatchContestantResult> &r,
				const QString &, bool ab) {
				evalResults = r;
				evalAborted = ab;
			}, Qt::DirectConnection);
			myd::record::Session *rec = nullptr;
			{
				QStringList recContestants;
				if (batchEval)
				{
					const myd::cfg::ContestLoad cl = myd::cfg::loadContestFile(cfgPath);
					for (const myd::cfg::ContestantEntry &c : cl.contest.contestants) recContestants.append(c.slug);
				}
				const QString recName = batchEval
					? (QStringLiteral("batch_") + QDateTime::currentDateTime().toString("yyyyMMdd_hhmmss"))
					: QDir(spec.projectDir).dirName();
				rec = new myd::record::Session(myd::record::begin(batchEval ? myd::record::Mode::Batch : myd::record::Mode::Single,
					recName, batchEval ? QString() : spec.projectDir, recContestants, spec.globalFlags, 1.0, core.jobSupported(), spec.globalFlags));
				rec->m_meta.configPath = cfgPath;
				core.setRecordSession(rec);
				if (batchEval)
					for (const QString &slug : recContestants)
						myd::record::copyContestantSource(*rec, slug, spec.sourceRoot + "/" + slug);
			}
			const bool okEval = core.evaluateGroups(spec, out);
			if (rec)
			{
				rec->m_meta.status = evalAborted ? QStringLiteral("aborted") : QStringLiteral("completed");
				myd::record::finish(*rec, evalResults, out, core.lastWrapperOut());
				const QString archive = myd::record::compressToZstd(*rec);
				fprintf(stderr, "%s\n", archive.isEmpty() ? QStringLiteral("记录未压缩 (缺 zstd): %1").arg(rec->root()).toUtf8().constData()
					: QStringLiteral("记录已存档: %1").arg(archive).toUtf8().constData());
				delete rec;
			}
			fprintf(stderr, "%s", out.toUtf8().constData());
			return okEval ? 0 : 1;
		}
	}
	// 无头迁移入口: QT.exe --migrate <旧目录> [旧.cpp] (非交互; E2E/脚本复现)
	{
		QStringList args;
		for (int i = 1; i < argc; ++i) args.append(QString::fromLocal8Bit(argv[i]));
		const int mi = args.indexOf(QStringLiteral("--migrate"));
		if (mi >= 0 && mi + 1 < args.size())
		{
		const QString migDir = args.at(mi + 1);
		const QString migSource = (mi + 2 < args.size()) ? args.at(mi + 2) : QString();
		QCoreApplication headlessApp(argc, argv);
		myd::plugin::MigratePlugin p;
			if (!myd::plugin::loadMigratePlugin(p))
			{
				fprintf(stderr, "%s\n", p.error.toUtf8().constData());
				return 1;
			}
			myd::plugin::HostContextV1 ctx;
			char errBuf[1024] = { 0 };
			char jsonBuf[8192] = { 0 };
			const auto autoFn = (myd::plugin::FnAutoMigrate)p.library.resolve("mb_plugin_auto_migrate");
			if (!autoFn)
			{
				fprintf(stderr, "插件缺 mb_plugin_auto_migrate 导出\n");
				return 1;
			}
			const int rc = autoFn(&ctx, migDir.toUtf8().constData(), migSource.isEmpty() ? "" : migSource.toUtf8().constData(),
								  jsonBuf, (int)sizeof(jsonBuf), errBuf, (int)sizeof(errBuf));
			fprintf(stderr, "%s\n%s\n", jsonBuf, errBuf);
			return rc == 1 ? 0 : 1;
		}
	}
	QApplication app(argc, argv);
	registerBatchEvalMetaTypes();
	QFont appFont = app.font(); appFont.setFamilies({"Cascadia Code", "Consolas", "Microsoft YaHei UI"}); app.setFont(appFont);
	MicaWindow w; w.show();
	return app.exec();
}
