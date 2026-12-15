/*
 * tst_formwidgets: Qt Test for the Qt-only widgets that replace KDE 3 widgets in the
 * Designer forms: UrlRequester (src/urlrequester.cpp, for KURLRequester) and
 * HistoryCombo (src/historycombo.cpp, for KHistoryCombo). The expected values are
 * the KDE 3.5 behaviour measured in the reference image (tools/reference).
 *
 * See docs/port/designer-forms.md.
 */

#include <pwd.h>
#include <QLineEdit>
#include <QSignalSpy>
#include <QtTest>
#include <KLocalizedString>

#include "historycombo.h"
#include "urlrequester.h"

class TestFormWidgets : public QObject
{
	Q_OBJECT

private slots:
	void initTestCase();
	void expandPath_data();
	void expandPath();
	void urlRequesterApi();
	void tabOrder();
	void historyDefaults();
	void historyAdd();
	void historyDedupFirst();
	void historyLimit();
	void historySet();
	void historyReturnPressed();
	void historyKeepsTypedText_data();
	void historyKeepsTypedText();
};

void TestFormWidgets::initTestCase()
{
	KLocalizedString::setApplicationDomain("kscope");
	qputenv("HOME", "/home/kstest");
	qunsetenv("KSCOPE_NOPE");
}

void TestFormWidgets::expandPath_data()
{
	QTest::addColumn<QString>("input");
	QTest::addColumn<QString>("expected");

	struct passwd* pPw = getpwnam("root");
	QVERIFY(pPw != nullptr);
	const QString sRootHome = QString::fromLocal8Bit(pPw->pw_dir);

	QTest::newRow("tilde-path") << "~/x" << "/home/kstest/x";
	QTest::newRow("tilde") << "~" << "/home/kstest";
	QTest::newRow("tilde-user") << "~root/x" << sRootHome + "/x";
	QTest::newRow("tilde-unknown-user") << "~no_such_user_ks/x"
		<< "~no_such_user_ks/x";
	QTest::newRow("var-path") << "$HOME/y" << "/home/kstest/y";
	QTest::newRow("var") << "$HOME" << "/home/kstest";
	QTest::newRow("var-braces") << "${HOME}/z" << "${HOME}/z";
	QTest::newRow("var-unset") << "$KSCOPE_NOPE/x" << "$KSCOPE_NOPE/x";
	QTest::newRow("var-not-leading") << "a/$HOME/b" << "a/$HOME/b";
	QTest::newRow("tilde-not-leading") << "/x/~/y" << "/x/~/y";
	QTest::newRow("file-url") << "file:/etc/d" << "/etc/d";
	QTest::newRow("file-url-slashes") << "file:///etc/e" << "/etc/e";
	QTest::newRow("no-clean") << "/a//b/" << "/a//b/";
	QTest::newRow("relative") << "rel/c" << "rel/c";
	QTest::newRow("no-trim") << "  sp " << "  sp ";
	QTest::newRow("empty") << "" << "";
}

void TestFormWidgets::expandPath()
{
	QFETCH(QString, input);
	QFETCH(QString, expected);

	QCOMPARE(UrlRequester::expandPath(input), expected);
}

void TestFormWidgets::urlRequesterApi()
{
	UrlRequester req;
	QCOMPARE(req.mode(), UrlRequester::File);

	QSignalSpy spyText(&req, &UrlRequester::textChanged);
	req.setUrl("~/a");
	QCOMPARE(req.lineEdit()->text(), QString("~/a"));
	QCOMPARE(req.url(), QString("/home/kstest/a"));
	QCOMPARE(spyText.count(), 1);
	QCOMPARE(spyText.at(0).at(0).toString(), QString("~/a"));

	QSignalSpy spySelected(&req, &UrlRequester::urlSelected);
	req.selectUrl("/tmp");
	QCOMPARE(spySelected.count(), 1);
	QCOMPARE(spySelected.at(0).at(0).toString(), QString("/tmp"));
	QCOMPARE(req.lineEdit()->text(), QString("/tmp"));

	req.setMode(UrlRequester::Directory);
	QCOMPARE(req.mode(), UrlRequester::Directory);
	req.setFilter("cscope.proj");
	QCOMPARE(req.filter(), QString("cscope.proj"));
}

/**
 * The requester takes part in the tab order of a form (BL-130).
 */
void TestFormWidgets::tabOrder()
{
	QWidget form;
	QLineEdit second(&form);
	UrlRequester first(&form);
	QWidget::setTabOrder(&first, &second);
	form.show();
	form.activateWindow();
	QVERIFY(QTest::qWaitForWindowActive(&form));
	QCOMPARE(QApplication::focusWidget(), first.lineEdit());
}

void TestFormWidgets::historyDefaults()
{
	HistoryCombo combo;
	QCOMPARE(combo.maxCount(), 50);
	QVERIFY(combo.isEditable());
	QVERIFY(combo.duplicatesEnabled());
	QCOMPARE(combo.insertPolicy(), QComboBox::NoInsert);
}

void TestFormWidgets::historyAdd()
{
	HistoryCombo combo;
	combo.addToHistory("a");
	combo.addToHistory("b");
	combo.addToHistory("a");
	combo.addToHistory("");
	QCOMPARE(combo.historyItems(), QStringList({"a", "b", "a"}));
	QCOMPARE(combo.currentText(), QString("a"));

	combo.setDuplicatesEnabled(false);
	combo.addToHistory("b");
	QCOMPARE(combo.historyItems(), QStringList({"b", "a", "a"}));
}

void TestFormWidgets::historyDedupFirst()
{
	HistoryCombo combo;
	combo.setHistoryItems({"a", "b", "a", "c"});
	combo.setDuplicatesEnabled(false);
	combo.addToHistory("a");
	QCOMPARE(combo.historyItems(), QStringList({"a", "b", "a", "c"}));
}

void TestFormWidgets::historyLimit()
{
	HistoryCombo combo;
	for (int i = 0; i < 55; i++)
		combo.addToHistory(QString("n%1").arg(i));

	QCOMPARE(combo.count(), 50);
	QCOMPARE(combo.itemText(0), QString("n54"));
	QCOMPARE(combo.itemText(49), QString("n5"));
}

void TestFormWidgets::historySet()
{
	HistoryCombo combo;
	combo.setHistoryItems({"x", "y", "x", "z"});
	QCOMPARE(combo.historyItems(), QStringList({"x", "y", "x", "z"}));
	QVERIFY(combo.currentText().isEmpty());

	QStringList slItems;
	for (int i = 0; i < 60; i++)
		slItems.append(QString("s%1").arg(i));
	combo.setHistoryItems(slItems);
	QCOMPARE(combo.count(), 50);
	QCOMPARE(combo.itemText(0), QString("s10"));
	QCOMPARE(combo.itemText(49), QString("s59"));

	const QStringList slBefore = combo.historyItems();
	combo.setCurrentText("typed");
	QCOMPARE(combo.currentText(), QString("typed"));
	QCOMPARE(combo.historyItems(), slBefore);
}

void TestFormWidgets::historyReturnPressed()
{
	// Key events reach the combo box (its line edit's focus proxy), which
	// forwards them to the line edit
	HistoryCombo combo;
	QCOMPARE(combo.lineEdit()->focusProxy(), &combo);
	QSignalSpy spy(&combo, &HistoryCombo::returnPressed);
	QTest::keyClick(&combo, Qt::Key_Return);
	QCOMPARE(spy.count(), 1);
}

void TestFormWidgets::historyKeepsTypedText_data()
{
	QTest::addColumn<QString>("sTyped");

	QTest::newRow("other case") << "Count_Items";
	QTest::newRow("prefix") << "count";
	QTest::newRow("prefix, other case") << "COUNT";
	QTest::newRow("same") << "count_items";
}

/**
 * Typed text is used as it is: the history must neither complete it in the
 * box nor replace it by an item that differs in case only (BL-057).
 */
void TestFormWidgets::historyKeepsTypedText()
{
	QFETCH(QString, sTyped);
	HistoryCombo combo;
	combo.setDuplicatesEnabled(false);
	combo.setHistoryItems({"count_items", "log_msg"});
	combo.show();
	QVERIFY(QTest::qWaitForWindowExposed(&combo));

	QTest::keyClicks(&combo, sTyped);
	QCOMPARE(combo.currentText(), sTyped);
	QTest::keyClick(&combo, Qt::Key_Return);
	QCOMPARE(combo.currentText(), sTyped);

	// Leaving the box does not change it either
	combo.lineEdit()->setModified(true);
	emit combo.lineEdit()->editingFinished();
	QCOMPARE(combo.currentText(), sTyped);
	QCOMPARE(combo.historyItems(), (QStringList{"count_items", "log_msg"}));
}

QTEST_MAIN(TestFormWidgets)
#include "tst_formwidgets.moc"
