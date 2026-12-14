/*
 * tst_preferences.cpp - the preferences dialogue (src/preferencesdlg.cpp) and
 * its pages after the Qt 6 port: start page, the Apply button, path checks,
 * Defaults, the options page.
 *
 * Valid programme paths are tests/port/fixtures/fake-ctags.sh and a link named
 * "dot" to tests/port/fixtures/fake-dot.sh (DotFrontend::verify() wants that
 * exact name). The configuration file is in a temporary directory; KDEHOME
 * points to an empty one.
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
#include "ctagsfrontend.h"
#include "dotfrontend.h"
#include "kscopeconfig.h"
#include "preferencesdlg.h"
#include "prefcolor.h"
#include "preffont.h"
#include "preffrontend.h"
#include "prefopt.h"
#include "urlrequester.h"

namespace
{

const QString s_sFakeCtags = QStringLiteral(KSCOPE_SOURCE_DIR
	"/tests/port/fixtures/fake-ctags.sh");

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
	void invalidCtagsPath();
	void defaultsApplied();
	void optionsPage();

private:
	QTemporaryDir m_dir;
	QTemporaryDir m_kdeHome;
	QString m_sDot;
	
	/** Answers message boxes: Yes to a question, closes anything else. */
	QTimer* startBoxHandler(int* pBoxes);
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
		"/tests/port/fixtures/fake-dot.sh"), m_sDot),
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

QTimer* TestPreferences::startBoxHandler(int* pBoxes)
{
	auto* pTimer = new QTimer(this);
	
	pTimer->setInterval(50);
	connect(pTimer, &QTimer::timeout, this, [pBoxes]() {
		auto* pBox = qobject_cast<QMessageBox*>(
			QApplication::activeModalWidget());
		if (!pBox)
			return;
		(*pBoxes)++;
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

void TestPreferences::invalidCtagsPath()
{
	PreferencesDlg dlg;
	QSignalSpy spy(&dlg, &PreferencesDlg::applyPref);
	auto* pFrontend = dlg.findChild<PrefFrontend*>();
	int nBoxes = 0;
	
	QVERIFY(pFrontend);
	dlg.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dlg));
	pFrontend->m_pCtagsURL->lineEdit()->setText(
		QStringLiteral("/nonexistent/ctags"));
	
	QTimer* pTimer = startBoxHandler(&nBoxes);
	dialogButton(dlg, QDialogButtonBox::Ok)->click();
	pTimer->stop();
	delete pTimer;
	
	QCOMPARE(nBoxes, 1);
	QVERIFY(dlg.isVisible());
	QCOMPARE(spy.count(), 0);
	QCOMPARE(Config().getCtagsPath(), s_sFakeCtags);
	QCOMPARE(dlg.currentPage(), PreferencesDlg::Frontend);
}

void TestPreferences::defaultsApplied()
{
	// The defaults (/usr/bin/ctags, /usr/bin/dot) may be missing here; then
	// applying them fails the path check after the question
	const bool bToolsOk =
		CtagsFrontend::verify(QStringLiteral("/usr/bin/ctags")) &&
		DotFrontend::verify(QStringLiteral("/usr/bin/dot"));
	int nBoxes = 0;
	
	Config().setColor(KScopeConfig::GraphBack, QColor(Qt::red));
	PreferencesDlg dlg;
	QSignalSpy spy(&dlg, &PreferencesDlg::applyPref);
	dlg.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dlg));
	
	QTimer* pTimer = startBoxHandler(&nBoxes);
	dialogButton(dlg, QDialogButtonBox::RestoreDefaults)->click();
	pTimer->stop();
	delete pTimer;
	
	QCOMPARE(nBoxes, bToolsOk ? 1 : 2);
	QCOMPARE(Config().getColor(KScopeConfig::GraphBack),
		QColor(0xc0, 0xc0, 0xc0));
	QCOMPARE(dlg.findChild<PrefColor*>()->m_pList->topLevelItemCount(), 10);
	QCOMPARE(dlg.findChild<PrefFont*>()->m_pList->topLevelItemCount(), 4);
	QCOMPARE(spy.count(), bToolsOk ? 1 : 0);
	QCOMPARE(dialogButton(dlg, QDialogButtonBox::Apply)->isEnabled(),
		!bToolsOk);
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

QTEST_MAIN(TestPreferences)

#include "tst_preferences.moc"
