/*
 * tst_formwidgets: Qt Test for the custom widgets in the Designer forms:
 * UrlRequester (src/app/urlrequester.cpp) and HistoryCombo (src/app/historycombo.cpp).
 *
 * See docs/forms.md.
 *
 * Copyright (C) 2026 Mikhail Terekhov
 */

#include <pwd.h>
#include <QAbstractItemView>
#include <QAccessible>
#include <QCompleter>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QToolButton>
#include <QtTest>
#include <KLocalizedString>

#include "app/historycombo.h"
#include "app/urlrequester.h"

namespace {

/**
 * A home directory "u" with files and subdirectories, next to a directory "u2".
 * HOME and KSCOPE_TESTDIR point to "u" while the object exists.
 */
class HomeFixture
{
public:
	HomeFixture() : m_home(qgetenv("HOME")), m_sCurrent(QDir::currentPath()) {
		const QDir dir(m_dir.path());
		for (const char* szDir : {"u/alpha/inner", "u/alps", "u/beta",
			"u/.hid/deep", "u2"}) {
			m_bValid = dir.mkpath(QLatin1String(szDir)) && m_bValid;
		}
		for (const char* szFile : {"u/afile", "u/.hfile", "u/alpha/note"}) {
			QFile file(dir.filePath(QLatin1String(szFile)));
			m_bValid = file.open(QIODevice::WriteOnly) && m_bValid;
		}
		qputenv("HOME", QFile::encodeName(home()));
		qputenv("KSCOPE_TESTDIR", QFile::encodeName(home()));
	}

	~HomeFixture() {
		qputenv("HOME", m_home);
		qunsetenv("KSCOPE_TESTDIR");
		QDir::setCurrent(m_sCurrent);
	}

	bool isValid() const { return m_dir.isValid() && m_bValid; }
	QString root() const { return m_dir.path(); }
	QString home() const { return m_dir.filePath(QStringLiteral("u")); }

	/** @return The text with "%R" and "%H" replaced by root() and home() */
	QString fill(QString sText) const {
		return sText.replace(QLatin1String("%R"), root())
			.replace(QLatin1String("%H"), home());
	}

private:
	QTemporaryDir m_dir;
	QByteArray m_home;
	QString m_sCurrent;
	bool m_bValid = true;
};

/** @return The list of the completer, or nullptr if it is not shown */
QAbstractItemView* shownList(const UrlRequester& req)
{
	QCompleter* pCompleter = req.lineEdit()->completer();
	if (pCompleter == nullptr || !pCompleter->popup()->isVisible())
		return nullptr;
	return pCompleter->popup();
}

/** @return The names in the list of the completer; empty if it is not shown */
QStringList offered(const UrlRequester& req)
{
	QStringList slNames;
	if (QAbstractItemView* pList = shownList(req)) {
		for (int i = 0; i < pList->model()->rowCount(); i++)
			slNames << pList->model()->index(i, 0).data().toString();
	}
	return slNames;
}

/** Sends a key to the list if it is shown, as the window system does. */
void press(const UrlRequester& req, Qt::Key key)
{
	QWidget* pTarget = shownList(req);
	QTest::keyClick(pTarget != nullptr ? pTarget : req.lineEdit(), key);
}

/** Types a text, sending each key to the list if it is shown. */
void type(const UrlRequester& req, const QString& sText)
{
	for (const QChar ch : sText) {
		QWidget* pTarget = shownList(req);
		QTest::keyClick(pTarget != nullptr ? pTarget : req.lineEdit(),
			ch.toLatin1());
	}
}

/** A dialogue that Enter accepts, with a path field. */
class PathDialog : public QDialog
{
public:
	PathDialog() {
		QVBoxLayout* pLayout = new QVBoxLayout(this);
		pLayout->addWidget(m_pReq = new UrlRequester(this));
		QPushButton* pOK = new QPushButton(this);
		pLayout->addWidget(pOK);
		pOK->setDefault(true);
		connect(pOK, &QPushButton::clicked, this, &QDialog::accept);
		m_pReq->setFocus();
	}

	UrlRequester* m_pReq;
};

/** Shows a widget and waits until it is active. */
bool activate(QWidget& widget)
{
	widget.show();
	widget.activateWindow();
	return QTest::qWaitForWindowActive(&widget);
}

} // namespace

class TestFormWidgets : public QObject
{
	Q_OBJECT

private slots:
	void initTestCase();
	void expandPath_data();
	void expandPath();
	void urlRequesterApi();
	void tabOrder();
	void completionList_data();
	void completionList();
	void completionNoList_data();
	void completionNoList();
	void completionOfUser();
	void completionNextLevel();
	void completionHidden();
	void completionHiddenVisited();
	void completionOnlyWhileTyping();
	void completionTextReplaced();
	void completionModeChange();
	void completionEnter();
	void completionEscape();
	void completionTab();
	void completionSelected_data();
	void completionSelected();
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
	KLocalizedString::setApplicationDomain("kscope2");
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

	// A screen reader does not call the button only "..."
	QCOMPARE(QAccessible::queryAccessibleInterface(req.button())->text(QAccessible::Name),
		QStringLiteral("Open file dialog"));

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
 * The requester takes part in the tab order of a form.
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

void TestFormWidgets::completionList_data()
{
	QTest::addColumn<int>("mode");
	QTest::addColumn<QString>("sText");
	QTest::addColumn<QStringList>("slOffered");
	QTest::addColumn<QString>("sFirst");

	const int nDir = UrlRequester::Directory;
	const int nFile = UrlRequester::File;
	const QStringList slA = {"alpha", "alps"};

	QTest::newRow("absolute") << nDir << "%H/a" << slA << "%H/alpha";
	QTest::newRow("all") << nDir << "%H/" << QStringList({"alpha", "alps", "beta"})
		<< "%H/alpha";
	QTest::newRow("tilde") << nDir << "~/a" << slA << "~/alpha";
	QTest::newRow("tilde-slash") << nDir << "~/"
		<< QStringList({"alpha", "alps", "beta"}) << "~/alpha";
	QTest::newRow("variable") << nDir << "$KSCOPE_TESTDIR/a" << slA
		<< "$KSCOPE_TESTDIR/alpha";
	QTest::newRow("file-url") << nDir << "file:%H/a" << slA << "%H/alpha";
	QTest::newRow("file-url-slashes") << nDir << "file://%H/a" << slA
		<< "%H/alpha";
	QTest::newRow("dot-dot") << nDir << "%H/../u/a" << slA << "%H/alpha";
	QTest::newRow("double-slash") << nDir << "%H//a" << slA << "%H/alpha";
	QTest::newRow("tilde-dot-dot") << nDir << "~/alps/../a" << slA << "~/alpha";
	QTest::newRow("home-itself") << nDir << "~/../u"
		<< QStringList({"u", "u2"}) << "~";
	QTest::newRow("beside-home") << nDir << "~/../u2" << QStringList({"u2"})
		<< "%R/u2";
	QTest::newRow("hidden") << nDir << "~/." << QStringList({".hid"}) << "~/.hid";
	QTest::newRow("in-hidden") << nDir << "~/.hid/d" << QStringList({"deep"})
		<< "~/.hid/deep";
	QTest::newRow("files") << nFile << "~/a"
		<< QStringList({"alpha", "alps", "afile"}) << "~/alpha";
	QTest::newRow("hidden-files") << nFile << "%H/.h"
		<< QStringList({".hid", ".hfile"}) << "%H/.hid";
}

/**
 * One typed key shows the matching entries, sorted by name. The first choice is
 * written as the path was typed. Only one key is typed, as a directory that is
 * never loaded would go unnoticed with several keys.
 */
void TestFormWidgets::completionList()
{
	QFETCH(int, mode);
	QFETCH(QString, sText);
	QFETCH(QStringList, slOffered);
	QFETCH(QString, sFirst);

	HomeFixture fixture;
	QVERIFY(fixture.isValid());
	UrlRequester req;
	req.setMode(static_cast<UrlRequester::Mode>(mode));
	QVERIFY(activate(req));

	sText = fixture.fill(sText);
	req.setUrl(sText.chopped(1));
	type(req, sText.right(1));
	QTRY_COMPARE(offered(req), slOffered);
	QCOMPARE(req.lineEdit()->text(), sText);

	press(req, Qt::Key_Down);
	QCOMPARE(req.lineEdit()->text(), fixture.fill(sFirst));
}

void TestFormWidgets::completionNoList_data()
{
	QTest::addColumn<QString>("sText");

	QTest::newRow("relative") << "alp";
	QTest::newRow("relative-directory") << "alpha/";
	QTest::newRow("no-match") << "%H/zzz";
	QTest::newRow("missing-directory") << "%H/nope/a";
	QTest::newRow("unknown-user") << "~no_such_user_ks/a";
	QTest::newRow("unset-variable") << "$KSCOPE_NOPE/a";
	QTest::newRow("tilde-only") << "~";
	QTest::newRow("variable-only") << "$KSCOPE_TESTDIR";
}

void TestFormWidgets::completionNoList()
{
	QFETCH(QString, sText);

	HomeFixture fixture;
	QVERIFY(fixture.isValid());
	QVERIFY(QDir::setCurrent(fixture.home()));
	UrlRequester req;
	QVERIFY(req.lineEdit()->completer() != nullptr);
	QVERIFY(activate(req));

	type(req, fixture.fill(sText));
	QTest::qWait(150);
	QCOMPARE(offered(req), QStringList());
	QVERIFY(shownList(req) == nullptr);
}

/**
 * "~user" stays in the chosen path, also if the home directory is "/".
 */
void TestFormWidgets::completionOfUser()
{
	QString sUser, sFirst;
	setpwent();
	while (struct passwd* pPw = getpwent()) {
		const QDir dir(QString::fromLocal8Bit(pPw->pw_dir));
		const QStringList slDirs = dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
		if (dir.isAbsolute() && !slDirs.isEmpty()) {
			sUser = QString::fromLocal8Bit(pPw->pw_name);
			break;
		}
	}
	endpwent();
	if (sUser.isEmpty())
		QSKIP("no user with a readable home directory");

	UrlRequester req;
	req.setMode(UrlRequester::Directory);
	QVERIFY(activate(req));
	req.setUrl("~" + sUser);
	type(req, "/");
	QTRY_VERIFY(!offered(req).isEmpty());
	press(req, Qt::Key_Down);
	sFirst = offered(req).value(0);
	QCOMPARE(req.lineEdit()->text(), "~" + sUser + "/" + sFirst);
}

void TestFormWidgets::completionNextLevel()
{
	HomeFixture fixture;
	QVERIFY(fixture.isValid());
	UrlRequester req;
	QVERIFY(activate(req));

	type(req, "~/alph");
	QTRY_COMPARE(offered(req), QStringList({"alpha"}));
	press(req, Qt::Key_Down);
	type(req, "/");
	QTRY_COMPARE(offered(req), QStringList({"inner", "note"}));
	press(req, Qt::Key_Down);
	QCOMPARE(req.lineEdit()->text(), QString("~/alpha/inner"));
}

/**
 * Hidden entries come and go with a typed dot, although the directory is loaded.
 */
void TestFormWidgets::completionHidden()
{
	HomeFixture fixture;
	QVERIFY(fixture.isValid());
	UrlRequester req;
	QVERIFY(activate(req));

	const QStringList slVisible = {"alpha", "alps", "beta", "afile"};
	type(req, "~/");
	QTRY_COMPARE(offered(req), slVisible);
	type(req, ".");
	QTRY_COMPARE(offered(req), QStringList({".hid", ".hfile"}));
	press(req, Qt::Key_Backspace);
	QTRY_COMPARE(offered(req), slVisible);
}

/**
 * A hidden directory that was completed itself is hidden again afterwards.
 */
void TestFormWidgets::completionHiddenVisited()
{
	HomeFixture fixture;
	QVERIFY(fixture.isValid());
	UrlRequester req;
	req.setMode(UrlRequester::Directory);
	QVERIFY(activate(req));

	type(req, "~/.hid/");
	QTRY_COMPARE(offered(req), QStringList({"deep"}));
	for (int i = 0; i < 5; i++)
		press(req, Qt::Key_Backspace);
	QCOMPARE(req.lineEdit()->text(), QString("~/"));
	QTRY_COMPARE(offered(req), QStringList({"alpha", "alps", "beta"}));
	QTest::qWait(100);
	QCOMPARE(offered(req), QStringList({"alpha", "alps", "beta"}));
}

/**
 * Neither a text set by the program nor a directory that is loaded after the
 * focus has left opens the list, and a closed list stays closed.
 */
void TestFormWidgets::completionOnlyWhileTyping()
{
	HomeFixture fixture;
	QVERIFY(fixture.isValid());
	QWidget form;
	UrlRequester req(&form);
	QLineEdit other(&form);
	QVERIFY(req.lineEdit()->completer() != nullptr);
	req.setFocus();
	QVERIFY(activate(form));
	QVERIFY(req.lineEdit()->hasFocus());

	req.setUrl(fixture.home() + "/a");
	QTest::qWait(150);
	QVERIFY(shownList(req) == nullptr);

	// A directory that is not loaded yet in both cases
	for (const QString& sText : {fixture.home() + "/", QString("~/alpha/")}) {
		req.setFocus();
		req.setUrl(sText.chopped(1));
		QTest::keyClick(req.lineEdit(), '/');
		other.setFocus();
		QTest::qWait(150);
		QVERIFY2(shownList(req) == nullptr, qPrintable(sText));
	}

	req.setFocus();
	req.setUrl("~");
	type(req, "/");
	QTRY_VERIFY(shownList(req) != nullptr);
	press(req, Qt::Key_Escape);
	QVERIFY(shownList(req) == nullptr);
	QVERIFY(QDir(fixture.home()).mkdir("later"));
	QTest::qWait(300);
	QVERIFY(shownList(req) == nullptr);
}

/**
 * The list does not open if the program replaces the text while the directory is
 * being loaded.
 */
void TestFormWidgets::completionTextReplaced()
{
	HomeFixture fixture;
	QVERIFY(fixture.isValid());
	UrlRequester req;
	QVERIFY(activate(req));

	req.setUrl("~");
	type(req, "/");
	QVERIFY(shownList(req) == nullptr);
	req.setUrl("/changed");
	QTest::qWait(150);
	QVERIFY(shownList(req) == nullptr);
	QCOMPARE(req.lineEdit()->text(), QString("/changed"));
}

void TestFormWidgets::completionModeChange()
{
	HomeFixture fixture;
	QVERIFY(fixture.isValid());
	UrlRequester req;
	QVERIFY(activate(req));

	type(req, "~/af");
	QTRY_COMPARE(offered(req), QStringList({"afile"}));
	press(req, Qt::Key_Escape);

	req.setMode(UrlRequester::Directory);
	req.setUrl("~/");
	type(req, "a");
	QTRY_COMPARE(offered(req), QStringList({"alpha", "alps"}));
}

/**
 * Enter in the list does not accept the dialogue, whether or not an entry is
 * highlighted. Without a list it does, as before.
 */
void TestFormWidgets::completionEnter()
{
	HomeFixture fixture;
	QVERIFY(fixture.isValid());
	PathDialog dlg;
	QVERIFY(activate(dlg));
	QSignalSpy spyAccepted(&dlg, &QDialog::accepted);
	const UrlRequester& req = *dlg.m_pReq;

	type(req, "~/a");
	QTRY_VERIFY(shownList(req) != nullptr);
	press(req, Qt::Key_Return);
	QVERIFY(shownList(req) == nullptr);
	QCOMPARE(req.lineEdit()->text(), QString("~/a"));

	type(req, "l");
	QTRY_VERIFY(shownList(req) != nullptr);
	press(req, Qt::Key_Down);
	press(req, Qt::Key_Return);
	QVERIFY(shownList(req) == nullptr);
	QTest::qWait(50);
	QCOMPARE(req.lineEdit()->text(), QString("~/alpha"));
	QVERIFY(dlg.isVisible());
	QCOMPARE(spyAccepted.size(), 0);

	press(req, Qt::Key_Return);
	QCOMPARE(spyAccepted.size(), 1);
}

/**
 * Escape closes the list only and keeps a highlighted path.
 */
void TestFormWidgets::completionEscape()
{
	HomeFixture fixture;
	QVERIFY(fixture.isValid());
	PathDialog dlg;
	QVERIFY(activate(dlg));
	const UrlRequester& req = *dlg.m_pReq;
	QSignalSpy spySelected(&req, &UrlRequester::urlSelected);

	type(req, "~/a");
	QTRY_VERIFY(shownList(req) != nullptr);
	press(req, Qt::Key_Down);
	QCOMPARE(req.lineEdit()->text(), QString("~/alpha"));
	press(req, Qt::Key_Escape);
	QVERIFY(shownList(req) == nullptr);
	QVERIFY(dlg.isVisible());
	QCOMPARE(req.lineEdit()->text(), QString("~/alpha"));
	QTest::qWait(50);
	QCOMPARE(spySelected.size(), 0);
}

/**
 * Tab moves on to the same widget (the button of the field) with and without a
 * list, and keeps a highlighted path.
 */
void TestFormWidgets::completionTab()
{
	HomeFixture fixture;
	QVERIFY(fixture.isValid());
	PathDialog dlg;
	QVERIFY(activate(dlg));
	const UrlRequester& req = *dlg.m_pReq;
	QSignalSpy spySelected(&req, &UrlRequester::urlSelected);

	QVERIFY(req.lineEdit()->hasFocus());
	press(req, Qt::Key_Tab);
	QWidget* pNext = QApplication::focusWidget();
	QVERIFY(pNext != nullptr);
	QVERIFY(pNext != req.lineEdit());

	dlg.m_pReq->setFocus();
	type(req, "~/a");
	QTRY_VERIFY(shownList(req) != nullptr);
	press(req, Qt::Key_Down);
	press(req, Qt::Key_Tab);
	QVERIFY(shownList(req) == nullptr);
	QCOMPARE(QApplication::focusWidget(), pNext);
	QCOMPARE(req.lineEdit()->text(), QString("~/alpha"));
	QTest::qWait(50);
	QCOMPARE(spySelected.size(), 0);
}

void TestFormWidgets::completionSelected_data()
{
	QTest::addColumn<int>("mode");
	QTest::addColumn<QString>("sText");
	QTest::addColumn<QString>("sChosen");
	QTest::addColumn<bool>("bSelected");

	QTest::newRow("directory") << int(UrlRequester::Directory) << "~/alp"
		<< "~/alpha" << true;
	QTest::newRow("file") << int(UrlRequester::File) << "~/af" << "~/afile" << true;
	QTest::newRow("directory, mode File") << int(UrlRequester::File) << "~/alp"
		<< "~/alpha" << false;
}

/**
 * Choosing an entry of the kind of the mode is reported once, with the expanded
 * path. The text is set by then, so that a slot can change it.
 */
void TestFormWidgets::completionSelected()
{
	QFETCH(int, mode);
	QFETCH(QString, sText);
	QFETCH(QString, sChosen);
	QFETCH(bool, bSelected);

	HomeFixture fixture;
	QVERIFY(fixture.isValid());
	PathDialog dlg;
	UrlRequester& req = *dlg.m_pReq;
	req.setMode(static_cast<UrlRequester::Mode>(mode));
	QVERIFY(activate(dlg));

	QString sSeen;
	QSignalSpy spySelected(&req, &UrlRequester::urlSelected);
	connect(&req, &UrlRequester::urlSelected, &req, [&] {
		sSeen = req.lineEdit()->text();
		req.setUrl("changed");
	});

	type(req, sText);
	QTRY_VERIFY(shownList(req) != nullptr);
	press(req, Qt::Key_Down);
	QCOMPARE(spySelected.size(), 0);
	press(req, Qt::Key_Return);
	QTest::qWait(50);

	QCOMPARE(spySelected.size(), bSelected ? 1 : 0);
	if (bSelected) {
		QCOMPARE(spySelected.at(0).at(0).toString(),
			UrlRequester::expandPath(sChosen));
		QCOMPARE(sSeen, sChosen);
		QCOMPARE(req.lineEdit()->text(), QString("changed"));
	}
	else {
		QCOMPARE(req.lineEdit()->text(), sChosen);
	}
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
 * box nor replace it by an item that differs in case only.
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
