/*
 * tst_preferences.cpp - the preferences dialogue (src/config/preferencesdlg.cpp) and
 * its pages: start page, the Apply button, the checks of the programmes, Guess,
 * Defaults, the options page.
 *
 * Valid programme paths are the fakes tests/fixtures/fake-cscope.sh,
 * fake-ctags.sh and fake-dot.sh, which pass the checks of the tools. The
 * configuration file is in a temporary directory; KDEHOME points to an empty one.
 *
 * Copyright (C) 2026 Mikhail Terekhov
 */

#include <QApplication>
#include <QLabel>
#include <QTextBlock>
#include <QTextEdit>
#include <QDialogButtonBox>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QTreeWidget>
#include <KLocalizedString>
#include "app/urlrequester.h"
#include "config/kscopeconfig.h"
#include "config/prefcolor.h"
#include "config/preferencesdlg.h"
#include "config/preffont.h"
#include "config/preffrontend.h"
#include "config/prefopt.h"
#include "frontends/basetool.h"
#include "frontends/cscopetool.h"
#include "frontends/ctagstool.h"
#include "frontends/dottool.h"

namespace
{

const QString s_sFakeCscope = QStringLiteral(KSCOPE_SOURCE_DIR
	"/tests/fixtures/fake-cscope.sh");
const QString s_sFakeCtags = QStringLiteral(KSCOPE_SOURCE_DIR
	"/tests/fixtures/fake-ctags.sh");
const QString s_sFakeDot = QStringLiteral(KSCOPE_SOURCE_DIR
	"/tests/fixtures/fake-dot.sh");

/** The fakes in the order of BaseTool::Kind. */
const QStringList s_slFakes = {s_sFakeCscope, s_sFakeCtags, s_sFakeDot};

/** The names that the tools look for in PATH, in the order of BaseTool::Kind. */
const QStringList s_slNames = {"cscope", "ctags", "dot"};

QPushButton* dialogButton(PreferencesDlg& dlg,
	QDialogButtonBox::StandardButton button)
{
	auto* pBox = dlg.findChild<QDialogButtonBox*>();
	return pBox ? pBox->button(button) : nullptr;
}

/**
 * @param	pPage	The programmes page
 * @param	nKind	A tool (BaseTool::Kind)
 * @return	The path field of the tool
 */
UrlRequester* toolField(PrefFrontend* pPage, int nKind)
{
	switch (nKind) {
	case BaseTool::Cscope:
		return pPage->m_pCscopeURL;
	case BaseTool::Ctags:
		return pPage->m_pCtagsURL;
	}

	return pPage->m_pDotURL;
}

/**
 * @param	pPage	The programmes page
 * @param	nKind	A tool (BaseTool::Kind)
 * @return	The mark of the tool's label: its tooltip if the label shows the red
 *			cross, an empty string otherwise
 */
QString toolMark(PrefFrontend* pPage, int nKind)
{
	const QLabel* pLabel = nKind == BaseTool::Cscope ? pPage->textLabel1 :
		nKind == BaseTool::Ctags ? pPage->textLabel2 : pPage->textLabel1_2;

	if (!pLabel->text().contains(QLatin1String("tool_failed.png")))
		return QString();

	return pLabel->toolTip();
}

/**
 * @param	pEdit	A text area
 * @return	Its text in red, a line per fragment
 */
QString redText(const QTextEdit* pEdit)
{
	QString sRed;

	for (QTextBlock block = pEdit->document()->begin(); block.isValid();
		block = block.next()) {
		for (auto itr = block.begin(); !itr.atEnd(); ++itr) {
			const QTextFragment fragment = itr.fragment();
			if (fragment.charFormat().foreground().color() == QColor(Qt::red))
				sRed += fragment.text() + '\n';
		}
	}

	return sRed;
}

/**
 * Sets PATH to an empty directory, so that the tools find no candidates, until it
 * ends. Programmes put into the directory are found.
 */
class EmptyPath
{
public:
	EmptyPath() : m_baOld(qgetenv("PATH"))
	{
		qputenv("PATH", m_dir.path().toLocal8Bit());
	}

	~EmptyPath() { qputenv("PATH", m_baOld); }

	/**
	 * Puts a link to a programme into the directory.
	 * @param	sName	The name of the link
	 * @param	sTarget	The programme
	 * @return	The path of the link, empty on failure
	 */
	QString add(const QString& sName, const QString& sTarget) const
	{
		const QString sPath = m_dir.filePath(sName);
		return QFile::link(sTarget, sPath) ? sPath : QString();
	}

private:
	Q_DISABLE_COPY(EmptyPath)

	/** The directory. */
	QTemporaryDir m_dir;

	/** PATH before. */
	QByteArray m_baOld;
};

} // namespace

class TestPreferences : public QObject
{
	Q_OBJECT

private slots:
	void initTestCase();
	void init();
	void startPage_data();
	void startPage();
	void applyButtonState();
	void toolFailures_data();
	void toolFailures();
	void failedPathKept_data();
	void failedPathKept();
	void emptyFieldFound();
	void markCleared();
	void guessThenCancel();
	void elementLists();
	void defaultsApplied();
	void defaultOptions();
	void optionsPage();
	void toolBarStyle();
	void imageViewer();

private:
	QTemporaryDir m_dir;
	QTemporaryDir m_kdeHome;

	/** A file that is not executable. */
	QString m_sPlain;
	
	/** Compares the Options page with the defaults. */
	void checkDefaultOptions(const PrefOpt* pOpt);
	
	/** Answers message boxes: Yes to a question, closes anything else.
		Collects their texts. */
	QTimer* startBoxHandler(QStringList* pTexts);
};

void TestPreferences::initTestCase()
{
	KLocalizedString::setApplicationDomain("kscope");
	QStandardPaths::setTestModeEnabled(true);
	QVERIFY(m_dir.isValid());
	QVERIFY(m_kdeHome.isValid());
	qputenv("KDEHOME", m_kdeHome.path().toLocal8Bit());

	m_sPlain = m_dir.filePath(QStringLiteral("plain"));
	QFile file(m_sPlain);
	QVERIFY(file.open(QIODevice::WriteOnly));
	file.write("#!/bin/sh\n");
	file.close();
	QVERIFY(file.setPermissions(QFile::ReadOwner | QFile::WriteOwner));
}

void TestPreferences::init()
{
	QFile::remove(m_dir.filePath(QStringLiteral("kscoperc")));
	Config().setFilePath(m_dir.filePath(QStringLiteral("kscoperc")));
	Config().load();
	Config().setCscopePath(s_sFakeCscope);
	Config().setCtagsPath(s_sFakeCtags);
	Config().setDotPath(s_sFakeDot);
}

QTimer* TestPreferences::startBoxHandler(QStringList* pTexts)
{
	auto* pTimer = new QTimer(this);
	
	pTimer->setInterval(50);
	connect(pTimer, &QTimer::timeout, this, [pTexts]() {
		auto* pBox = qobject_cast<QMessageBox*>(
			QApplication::activeModalWidget());
		if (!pBox)
			return;
		*pTexts << pBox->text();
		if (QAbstractButton* pYes = pBox->button(QMessageBox::Yes))
			pYes->click();
		else
			pBox->close();
	});
	pTimer->start();
	return pTimer;
}

void TestPreferences::startPage_data()
{
	QTest::addColumn<int>("nPage");
	QTest::newRow("Frontend") << int(PreferencesDlg::Frontend);
	QTest::newRow("Colors") << int(PreferencesDlg::Colors);
	QTest::newRow("Fonts") << int(PreferencesDlg::Fonts);
	QTest::newRow("Options") << int(PreferencesDlg::Options);
}

void TestPreferences::startPage()
{
	QFETCH(int, nPage);
	PreferencesDlg dlg{PreferencesDlg::Page(nPage)};
	
	QCOMPARE(int(dlg.currentPage()), nPage);
	QCOMPARE(dlg.findChild<QListWidget*>()->currentRow(), nPage);
	QCOMPARE(dlg.findChild<QStackedWidget*>()->currentIndex(), nPage);
	QCOMPARE(dlg.findChild<QListWidget*>()->count(), 4);
}

void TestPreferences::applyButtonState()
{
	PreferencesDlg dlg;
	QSignalSpy spy(&dlg, &PreferencesDlg::applyPref);
	QPushButton* pApply = dialogButton(dlg, QDialogButtonBox::Apply);
	auto* pOpt = dlg.findChild<PrefOpt*>();
	
	QVERIFY(pApply);
	QVERIFY(pOpt);
	QVERIFY(!pApply->isEnabled());
	pOpt->m_pReadOnlyCheck->toggle();
	QVERIFY(pApply->isEnabled());
	
	pApply->click();
	QVERIFY(!pApply->isEnabled());
	QCOMPARE(spy.count(), 1);
	QCOMPARE(Config().getReadOnlyMode(), pOpt->m_pReadOnlyCheck->isChecked());
}

void TestPreferences::toolFailures_data()
{
	QTest::addColumn<QList<int>>("listKinds");
	QTest::addColumn<QString>("sPath");
	QTest::addColumn<QString>("sTip");
	QTest::addColumn<bool>("bApply");

	// "%plain" stands for a file that is not executable
	const QString sNotFound = QStringLiteral("Not found");
	const QString sNotVerified = QStringLiteral("Could not be verified");
	const struct { int nKind; const char* szName; } tools[] = {
		{BaseTool::Cscope, "cscope"}, {BaseTool::Ctags, "ctags"},
		{BaseTool::Dot, "dot"}};
	for (const auto& tool : tools) {
		const QList<int> listKind{tool.nKind};
		QTest::addRow("%s missing", tool.szName) << listKind <<
			QStringLiteral("/nonexistent/%1").arg(QLatin1String(tool.szName)) <<
			sNotFound << false;
		QTest::addRow("%s not executable", tool.szName) << listKind <<
			QStringLiteral("%plain") << sNotFound << false;
		QTest::addRow("%s fails", tool.szName) << listKind <<
			QStringLiteral("/bin/true") << sNotVerified << false;
	}

	QTest::newRow("all missing") << QList<int>{BaseTool::Cscope,
		BaseTool::Ctags, BaseTool::Dot} << QStringLiteral("/nonexistent/tool") <<
		sNotFound << false;
	QTest::newRow("apply") << QList<int>{BaseTool::Ctags} <<
		QStringLiteral("/bin/true") << sNotVerified << true;
}

/**
 * A tool that fails its check keeps the dialogue open on the programmes page: the
 * text area shows the failure in red, the label of the field a red cross with a
 * tooltip. No message box; nothing is applied.
 */
void TestPreferences::toolFailures()
{
	QFETCH(QList<int>, listKinds);
	QFETCH(QString, sPath);
	QFETCH(QString, sTip);
	QFETCH(bool, bApply);
	if (sPath == QLatin1String("%plain"))
		sPath = m_sPlain;

	// No candidate in PATH replaces the wrong path
	const EmptyPath path;
	PreferencesDlg dlg(PreferencesDlg::Options);
	QSignalSpy spy(&dlg, &PreferencesDlg::applyPref);
	auto* pPage = dlg.findChild<PrefFrontend*>();
	QStringList slTexts;
	
	QVERIFY(pPage);
	dlg.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dlg));
	for (int nKind : listKinds)
		toolField(pPage, nKind)->lineEdit()->setText(sPath);
	dlg.findChild<PrefOpt*>()->m_pReadOnlyCheck->setChecked(true);
	
	QTimer* pTimer = startBoxHandler(&slTexts);
	dialogButton(dlg, bApply ? QDialogButtonBox::Apply :
		QDialogButtonBox::Ok)->click();
	pTimer->stop();
	delete pTimer;
	
	QCOMPARE(slTexts, QStringList());
	QVERIFY(dlg.isVisible());
	QCOMPARE(spy.count(), 0);
	QCOMPARE(dlg.currentPage(), PreferencesDlg::Frontend);
	QCOMPARE(Config().getCscopePath(), s_sFakeCscope);
	QCOMPARE(Config().getCtagsPath(), s_sFakeCtags);
	QCOMPARE(Config().getDotPath(), s_sFakeDot);
	QVERIFY(!Config().getReadOnlyMode());
	if (bApply)
		QVERIFY(dialogButton(dlg, QDialogButtonBox::Apply)->isEnabled());

	const QString sRed = redText(pPage->m_pScriptText);
	for (int nKind : {BaseTool::Cscope, BaseTool::Ctags, BaseTool::Dot}) {
		const QString sName = BaseTool::toolName(BaseTool::Kind(nKind));
		const bool bFailed = listKinds.contains(nKind);
		QVERIFY2(sRed.contains(sName) == bFailed, qPrintable(sRed));
		QCOMPARE(toolMark(pPage, nKind), bFailed ? sTip : QString());
		QCOMPARE(toolField(pPage, nKind)->url(), bFailed ? sPath :
			s_slFakes.at(nKind));
	}
}

void TestPreferences::failedPathKept_data()
{
	QTest::addColumn<int>("nButton");

	QTest::newRow("ok") << int(QDialogButtonBox::Ok);
	QTest::newRow("apply") << int(QDialogButtonBox::Apply);
}

/**
 * OK and Apply keep a typed path that fails, also when a passing program is in
 * PATH: the field keeps the text and is marked, nothing is applied and the
 * dialogue stays open.
 */
void TestPreferences::failedPathKept()
{
	QFETCH(int, nButton);
	const EmptyPath path;
	QVERIFY(!path.add(QStringLiteral("cscope"), s_sFakeCscope).isEmpty());
	const QString sSaved = Config().getCscopePath();
	PreferencesDlg dlg;
	QSignalSpy spy(&dlg, &PreferencesDlg::applyPref);
	auto* pPage = dlg.findChild<PrefFrontend*>();
	QStringList slTexts;

	dlg.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dlg));
	pPage->m_pCscopeURL->lineEdit()->setText(QStringLiteral("/nonexistent/cscope"));
	QTimer* pTimer = startBoxHandler(&slTexts);
	dialogButton(dlg, QDialogButtonBox::StandardButton(nButton))->click();
	pTimer->stop();
	delete pTimer;

	QCOMPARE(slTexts, QStringList());
	QVERIFY(dlg.isVisible());
	QCOMPARE(spy.count(), 0);
	QCOMPARE(pPage->m_pCscopeURL->url(), QStringLiteral("/nonexistent/cscope"));
	QCOMPARE(toolMark(pPage, BaseTool::Cscope), QStringLiteral("Not found"));
	const QString sRed = redText(pPage->m_pScriptText);
	QVERIFY2(sRed.contains(QLatin1String("/nonexistent/cscope")), qPrintable(sRed));
	QCOMPARE(Config().getCscopePath(), sSaved);
}

/**
 * OK looks up an empty field in PATH, puts the program found into it and closes.
 */
void TestPreferences::emptyFieldFound()
{
	const EmptyPath path;
	const QString sCandidate = path.add(QStringLiteral("cscope"), s_sFakeCscope);
	QVERIFY(!sCandidate.isEmpty());
	PreferencesDlg dlg;
	QSignalSpy spy(&dlg, &PreferencesDlg::applyPref);
	auto* pPage = dlg.findChild<PrefFrontend*>();

	dlg.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dlg));
	pPage->m_pCscopeURL->lineEdit()->clear();
	dialogButton(dlg, QDialogButtonBox::Ok)->click();

	QVERIFY(!dlg.isVisible());
	QCOMPARE(spy.count(), 1);
	QCOMPARE(pPage->m_pCscopeURL->url(), sCandidate);
	QCOMPARE(Config().getCscopePath(), sCandidate);
}

/**
 * Editing a marked field clears its mark; the marks of the other fields stay.
 */
void TestPreferences::markCleared()
{
	const EmptyPath path;
	PreferencesDlg dlg;
	auto* pPage = dlg.findChild<PrefFrontend*>();

	dlg.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dlg));
	pPage->m_pCtagsURL->lineEdit()->setText(QStringLiteral("/nonexistent/ctags"));
	pPage->m_pDotURL->lineEdit()->setText(QStringLiteral("/nonexistent/dot"));
	dialogButton(dlg, QDialogButtonBox::Ok)->click();
	QVERIFY(dlg.isVisible());
	QCOMPARE(toolMark(pPage, BaseTool::Ctags), QStringLiteral("Not found"));
	QCOMPARE(toolMark(pPage, BaseTool::Dot), QStringLiteral("Not found"));

	QVERIFY(redText(pPage->m_pScriptText).contains(QLatin1String("Ctags:")));

	// The edited field loses its mark and its red line, the other keeps both
	pPage->m_pCtagsURL->lineEdit()->setText(s_sFakeCtags);
	QCOMPARE(toolMark(pPage, BaseTool::Ctags), QString());
	QCOMPARE(toolMark(pPage, BaseTool::Dot), QStringLiteral("Not found"));
	const QString sRed = redText(pPage->m_pScriptText);
	QVERIFY2(!sRed.contains(QLatin1String("Ctags:")), qPrintable(sRed));
	QVERIFY2(sRed.contains(QLatin1String("Dot:")), qPrintable(sRed));

	// A passing check clears the rest
	pPage->m_pDotURL->lineEdit()->setText(s_sFakeDot);
	dialogButton(dlg, QDialogButtonBox::Ok)->click();
	QVERIFY(!dlg.isVisible());
	QCOMPARE(toolMark(pPage, BaseTool::Dot), QString());
}

/**
 * Guess puts the passing programmes into the fields and shows the course of each
 * check; Cancel afterwards changes neither the configuration nor the tools in use.
 */
void TestPreferences::guessThenCancel()
{
	const EmptyPath path;
	const QString sCandidate = path.add(QStringLiteral("ctags"), s_sFakeCtags);
	QVERIFY(!sCandidate.isEmpty());
	const bool bAvailable[] = {BaseTool::isAvailable(BaseTool::Cscope),
		BaseTool::isAvailable(BaseTool::Ctags),
		BaseTool::isAvailable(BaseTool::Dot)};
	BaseTool::setAvailable(BaseTool::Ctags, false);
	const auto guard = qScopeGuard([&bAvailable]() {
		BaseTool::setAvailable(BaseTool::Cscope, bAvailable[0]);
		BaseTool::setAvailable(BaseTool::Ctags, bAvailable[1]);
		BaseTool::setAvailable(BaseTool::Dot, bAvailable[2]);
	});

	PreferencesDlg dlg;
	auto* pPage = dlg.findChild<PrefFrontend*>();
	dlg.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dlg));
	pPage->m_pCtagsURL->lineEdit()->setText(QStringLiteral("/nonexistent/ctags"));
	pPage->m_pGuessButton->click();

	QCOMPARE(pPage->m_pCscopeURL->url(), s_sFakeCscope);
	QCOMPARE(pPage->m_pCtagsURL->url(), sCandidate);
	QCOMPARE(pPage->m_pDotURL->url(), s_sFakeDot);
	const QString sText = pPage->m_pScriptText->toPlainText();
	for (const QString& sLine : {"Cscope passed the check: " + s_sFakeCscope,
		"Ctags passed the check: " + sCandidate,
		"Dot passed the check: " + s_sFakeDot}) {
		QVERIFY2(sText.contains(sLine), qPrintable(sText));
	}
	QVERIFY2(sText.contains(QLatin1String("/nonexistent/ctags")),
		qPrintable(sText));
	QCOMPARE(redText(pPage->m_pScriptText), QString());

	dlg.reject();
	QCOMPARE(Config().getCscopePath(), s_sFakeCscope);
	QCOMPARE(Config().getCtagsPath(), s_sFakeCtags);
	QCOMPARE(Config().getDotPath(), s_sFakeDot);
	QVERIFY(BaseTool::isAvailable(BaseTool::Cscope) == bAvailable[0]);
	QVERIFY(!BaseTool::isAvailable(BaseTool::Ctags));
	QVERIFY(BaseTool::isAvailable(BaseTool::Dot) == bAvailable[2]);
}

/**
 * The colour and font lists are sorted by name and show the names in full.
 */
void TestPreferences::elementLists()
{
	const QStringList slColors = {"Call Graph (Background)",
		"Call Graph (Multi-Call Nodes)", "Call Graph (Nodes)",
		"Call Graph (Text)", "File List (Background)",
		"File List (Foreground)", "Query Window (Background)",
		"Query Window (Foreground)", "Tag List (Background)",
		"Tag List (Foreground)"};
	const QStringList slValues = {"#c0c0c0", "#ff8000", "#c0ff80", "#000000",
		"#ffffff", "#000000", "#ffffff", "#000000", "#ffffff", "#000000"};
	const QStringList slFonts = {"Call Graph", "File List", "Query Page",
		"Tag List"};
	PreferencesDlg dlg(PreferencesDlg::Colors);
	QTreeWidget* pColors = dlg.findChild<PrefColor*>()->m_pList;
	QTreeWidget* pFonts = dlg.findChild<PrefFont*>()->m_pList;
	
	const auto column = [](const QTreeWidget* pList, int nCol) {
		QStringList slTexts;
		for (int i = 0; i < pList->topLevelItemCount(); i++)
			slTexts << pList->topLevelItem(i)->text(nCol);
		return slTexts;
	};
	QCOMPARE(column(pColors, 0), slColors);
	for (int i = 0; i < slValues.size(); i++) {
		QCOMPARE(pColors->topLevelItem(i)->background(1).color().name(),
			slValues.at(i));
	}
	QCOMPARE(column(pFonts, 0), slFonts);
	QCOMPARE(column(pFonts, 1), QStringList(4, QStringLiteral("Sample")));
	
	dlg.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dlg));
	for (QTreeWidget* pList : {pColors, pFonts}) {
		for (int i = 0; i < pList->topLevelItemCount(); i++) {
			const QTreeWidgetItem* pItem = pList->topLevelItem(i);
			QVERIFY2(pList->visualItemRect(pItem).isValid() &&
				pList->columnWidth(0) >=
				pList->fontMetrics().horizontalAdvance(pItem->text(0)),
				qPrintable(pItem->text(0)));
		}
	}
}

void TestPreferences::defaultsApplied()
{
	// The defaults (/usr/bin/cscope, /usr/bin/ctags, /usr/bin/dot) may be missing
	// here; then applying them fails the check of the programmes after the
	// question. No candidate in PATH replaces them.
	const EmptyPath path;
	CscopeTool cscope;
	CtagsTool ctags;
	DotTool dot;
	QStringList slFailed;
	const QList<BaseTool*> listTools = {&cscope, &ctags, &dot};
	for (int i = 0; i < listTools.size(); i++) {
		listTools.at(i)->setPath(QStringLiteral("/usr/bin/") + s_slNames.at(i));
		if (!listTools.at(i)->verify())
			slFailed << BaseTool::toolName(listTools.at(i)->kind());
	}
	const bool bToolsOk = slFailed.isEmpty();
	QStringList slTexts;
	
	Config().setColor(KScopeConfig::GraphBack, QColor(Qt::red));
	Config().setReadOnlyMode(true);
	Config().setLoadLastProj(false);
	Config().setAutoTagHl(false);
	Config().setUseBriefQueryCaptions(true);
	Config().setWarnModifiedOnDisk(false);
	Config().setAutoSortFiles(false);
	Config().setSysProfile(KScopeConfig::Slow);
	Config().setEditorPopup(KScopeConfig::KScopeOnly);
	Config().setToolBarStyle(KScopeConfig::IconsOnly);
	Config().setExtEditor(QStringLiteral("vi"));
	Config().setImageViewer(QStringLiteral("gimp"));
	PreferencesDlg dlg;
	QSignalSpy spy(&dlg, &PreferencesDlg::applyPref);
	dlg.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dlg));
	
	QTimer* pTimer = startBoxHandler(&slTexts);
	dialogButton(dlg, QDialogButtonBox::RestoreDefaults)->click();
	pTimer->stop();
	delete pTimer;
	
	QCOMPARE(slTexts.size(), 1);
	QCOMPARE(slTexts.at(0).simplified(), QStringLiteral("This would reset all "
		"your configuration settings! Continue?"));
	
	// All pages show the defaults
	const auto* pFrontend = dlg.findChild<PrefFrontend*>();
	QCOMPARE(pFrontend->m_pCscopeURL->url(), QStringLiteral("/usr/bin/cscope"));
	QCOMPARE(pFrontend->m_pCtagsURL->url(), QStringLiteral("/usr/bin/ctags"));
	QCOMPARE(pFrontend->m_pDotURL->url(), QStringLiteral("/usr/bin/dot"));
	checkDefaultOptions(dlg.findChild<PrefOpt*>());
	QCOMPARE(Config().getColor(KScopeConfig::GraphBack),
		QColor(0xc0, 0xc0, 0xc0));
	QCOMPARE(dlg.findChild<PrefColor*>()->m_pList->topLevelItemCount(), 10);
	QCOMPARE(dlg.findChild<PrefFont*>()->m_pList->topLevelItemCount(), 4);
	QCOMPARE(spy.count(), bToolsOk ? 1 : 0);
	QCOMPARE(dialogButton(dlg, QDialogButtonBox::Apply)->isEnabled(),
		!bToolsOk);
	const QString sRed = redText(pFrontend->m_pScriptText);
	for (const QString& sName : {"Cscope", "Ctags", "Dot"})
		QVERIFY2(sRed.contains(sName) == slFailed.contains(sName), qPrintable(sRed));
}

void TestPreferences::checkDefaultOptions(const PrefOpt* pOpt)
{
	QCOMPARE(pOpt->m_pExtEditorEdit->text(), QStringLiteral("kate --line %L %F"));
	QVERIFY(pOpt->m_pImageViewerURL->url().isEmpty());
	QVERIFY(!pOpt->m_pReadOnlyCheck->isChecked());
	QVERIFY(pOpt->m_pLastProjCheck->isChecked());
	QVERIFY(pOpt->m_pTagHlCheck->isChecked());
	QVERIFY(!pOpt->m_pBriefQueryCaptCheck->isChecked());
	QVERIFY(pOpt->m_pWarnModifiedOnDiskCheck->isChecked());
	QVERIFY(pOpt->m_pAutoSortCheck->isChecked());
	QCOMPARE(pOpt->m_pSysProfileCB->currentText(), QStringLiteral("Fast"));
	QCOMPARE(pOpt->m_pEditorPopupCB->currentText(), QStringLiteral("Embedded"));
	QCOMPARE(pOpt->m_pToolBarStyleCB->currentText(),
		QStringLiteral("Desktop Default"));
}

/**
 * The Options page of an empty configuration.
 */
void TestPreferences::defaultOptions()
{
	PreferencesDlg dlg(PreferencesDlg::Options);
	
	checkDefaultOptions(dlg.findChild<PrefOpt*>());
}

void TestPreferences::optionsPage()
{
	const QList<QPair<KScopeConfig::SysProfile, KScopeConfig::EditorPopup>>
		values = {
		{ KScopeConfig::Slow, KScopeConfig::KScopeOnly },
		{ KScopeConfig::Fast, KScopeConfig::Embedded }
	};
	
	for (const auto& v : values) {
		Config().setSysProfile(v.first);
		Config().setEditorPopup(v.second);
		PreferencesDlg dlg(PreferencesDlg::Options);
		auto* pOpt = dlg.findChild<PrefOpt*>();
		QCOMPARE(pOpt->m_pSysProfileCB->currentIndex(), int(v.first));
		QCOMPARE(pOpt->m_pEditorPopupCB->currentIndex(), int(v.second));
		
		// Apply the other value of each
		pOpt->m_pSysProfileCB->setCurrentIndex(1 - int(v.first));
		pOpt->m_pEditorPopupCB->setCurrentIndex(1 - int(v.second));
		pOpt->apply();
		QCOMPARE(int(Config().getSysProfile()), 1 - int(v.first));
		QCOMPARE(int(Config().getEditorPopup()), 1 - int(v.second));
	}
}

/**
 * The list "Toolbar Buttons" on the Options page: its entries have the order of
 * KScopeConfig::ToolBarStyle.
 */
void TestPreferences::toolBarStyle()
{
	const QStringList slExpected = {"Desktop Default", "Icons Only",
		"Icons and Text"};
	
	for (int i = 0; i < slExpected.size(); i++) {
		Config().setToolBarStyle(KScopeConfig::ToolBarStyle(i));
		PreferencesDlg dlg(PreferencesDlg::Options);
		auto* pOpt = dlg.findChild<PrefOpt*>();
		QComboBox* pList = pOpt->m_pToolBarStyleCB;
		QStringList slEntries;
		for (int j = 0; j < pList->count(); j++)
			slEntries << pList->itemText(j);
		QCOMPARE(slEntries, slExpected);
		QCOMPARE(pList->currentIndex(), i);
		
		// Apply the next value
		const int nNext = (i + 1) % int(slExpected.size());
		pList->setCurrentIndex(nNext);
		pOpt->apply();
		QCOMPARE(int(Config().getToolBarStyle()), nNext);
		
		QSignalSpy spy(pOpt, &PrefOpt::modified);
		emit pList->activated(nNext);
		QCOMPARE(spy.size(), 1);
	}
}

/**
 * The program for images can be changed and cleared on the Options page.
 */
void TestPreferences::imageViewer()
{
	Config().setImageViewer(QStringLiteral("gimp"));
	PreferencesDlg dlg;
	auto* pField = dlg.findChild<PrefOpt*>()->m_pImageViewerURL;
	QPushButton* pApply = dialogButton(dlg, QDialogButtonBox::Apply);
	QCOMPARE(pField->url(), QStringLiteral("gimp"));
	QVERIFY(!pApply->isEnabled());

	pField->setUrl(QStringLiteral(" ~/bin/view "));
	QVERIFY(pApply->isEnabled());
	pApply->click();
	QCOMPARE(Config().getImageViewer(), QDir::homePath() +
		QStringLiteral("/bin/view"));

	pField->setUrl(QString());
	QVERIFY(pApply->isEnabled());
	pApply->click();
	QVERIFY(Config().getImageViewer().isEmpty());
}

QTEST_MAIN(TestPreferences)

#include "tst_preferences.moc"
