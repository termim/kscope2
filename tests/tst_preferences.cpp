/*
 * tst_preferences.cpp - the preferences dialogue (src/config/preferencesdlg.cpp) and
 * its pages: start page, the Apply button, path checks,
 * Defaults, the options page.
 *
 * Valid programme paths are tests/fixtures/fake-ctags.sh and a link named
 * "dot" to tests/fixtures/fake-dot.sh (DotFrontend::verify() wants that
 * exact name). The configuration file is in a temporary directory; KDEHOME
 * points to an empty one.
 *
 * Copyright (C) 2026 Mikhail Terekhov
 */

#include <QApplication>
#include <QDialogButtonBox>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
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
#include "frontends/ctagsfrontend.h"
#include "frontends/dotfrontend.h"

namespace
{

const QString s_sFakeCtags = QStringLiteral(KSCOPE_SOURCE_DIR
	"/tests/fixtures/fake-ctags.sh");

QPushButton* dialogButton(PreferencesDlg& dlg,
	QDialogButtonBox::StandardButton button)
{
	auto* pBox = dlg.findChild<QDialogButtonBox*>();
	return pBox ? pBox->button(button) : nullptr;
}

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
	void invalidPaths_data();
	void invalidPaths();
	void elementLists();
	void defaultsApplied();
	void defaultOptions();
	void optionsPage();
	void toolBarStyle();
	void imageViewer();

private:
	QTemporaryDir m_dir;
	QTemporaryDir m_kdeHome;
	QString m_sDot;
	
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
	
	m_sDot = m_dir.filePath(QStringLiteral("dot"));
	QVERIFY2(QFile::link(QStringLiteral(KSCOPE_SOURCE_DIR
		"/tests/fixtures/fake-dot.sh"), m_sDot),
		"cannot create the dot link");
	QVERIFY(CtagsFrontend::verify(s_sFakeCtags));
	QVERIFY(DotFrontend::verify(m_sDot));
}

void TestPreferences::init()
{
	QFile::remove(m_dir.filePath(QStringLiteral("kscoperc")));
	Config().setFilePath(m_dir.filePath(QStringLiteral("kscoperc")));
	Config().load();
	Config().setCtagsPath(s_sFakeCtags);
	Config().setDotPath(m_sDot);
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

void TestPreferences::invalidPaths_data()
{
	QTest::addColumn<QString>("sCtags");
	QTest::addColumn<QString>("sDot");
	QTest::addColumn<QString>("sError");
	
	// An empty path stands for the valid one
	const QString sCtagsError = QStringLiteral(
		"Ctags cannot be found in the given path");
	const QString sDotError = QStringLiteral(
		"Dot cannot be found in the given path");
	QTest::newRow("no ctags") << "/nonexistent/ctags" << "" << sCtagsError;
	QTest::newRow("other name") << "/bin/true" << "" << sCtagsError;
	QTest::newRow("no dot") << "" << "/nonexistent/dot" << sDotError;
	QTest::newRow("not named dot") << "" << QStringLiteral(KSCOPE_SOURCE_DIR
		"/tests/fixtures/fake-dot.sh") << sDotError;
}

/**
 * A wrong Ctags or Dot path is reported, and nothing is applied.
 */
void TestPreferences::invalidPaths()
{
	QFETCH(QString, sCtags);
	QFETCH(QString, sDot);
	QFETCH(QString, sError);
	PreferencesDlg dlg(PreferencesDlg::Options);
	QSignalSpy spy(&dlg, &PreferencesDlg::applyPref);
	auto* pFrontend = dlg.findChild<PrefFrontend*>();
	QStringList slTexts;
	
	QVERIFY(pFrontend);
	dlg.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dlg));
	if (!sCtags.isEmpty())
		pFrontend->m_pCtagsURL->lineEdit()->setText(sCtags);
	if (!sDot.isEmpty())
		pFrontend->m_pDotURL->lineEdit()->setText(sDot);
	dlg.findChild<PrefOpt*>()->m_pReadOnlyCheck->setChecked(true);
	
	QTimer* pTimer = startBoxHandler(&slTexts);
	dialogButton(dlg, QDialogButtonBox::Ok)->click();
	pTimer->stop();
	delete pTimer;
	
	QCOMPARE(slTexts, QStringList{sError});
	QVERIFY(dlg.isVisible());
	QCOMPARE(spy.count(), 0);
	QCOMPARE(Config().getCtagsPath(), s_sFakeCtags);
	QCOMPARE(Config().getDotPath(), m_sDot);
	QVERIFY(!Config().getReadOnlyMode());
	QCOMPARE(dlg.currentPage(), PreferencesDlg::Frontend);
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
	// The defaults (/usr/bin/ctags, /usr/bin/dot) may be missing here; then
	// applying them fails the path check after the question
	const bool bToolsOk =
		CtagsFrontend::verify(QStringLiteral("/usr/bin/ctags")) &&
		DotFrontend::verify(QStringLiteral("/usr/bin/dot"));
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
	
	QCOMPARE(slTexts.size(), bToolsOk ? 1 : 2);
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
