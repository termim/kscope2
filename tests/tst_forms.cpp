/*
 * tst_forms: Qt Test for the Designer forms. Sets up every form that
 * has no custom widget, checks its key widgets and the connections kept in the
 * forms, and exercises the simple dialogs: NewProjectDlg (with AutoCompletionDlg), SearchResultsDlg,
 * ScanProgressDlg, CscopeMsgDlg, WelcomeDlg, ImageViewerDlg, UpdateDirDlg,
 * LoadErrorDlg, MissingFilesDlg, FileQuestionDlg and the path field of OpenProjectDlg.
 *
 * See docs/forms.md.
 *
 * Copyright (C) 2026 Mikhail Terekhov
 */

#include <functional>
#include <memory>
#include <QAbstractItemView>
#include <QAccessible>
#include <QApplication>
#include <QCompleter>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QListWidget>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>
#include <QtTest>
#include <KLocalizedString>

#include "app/historycombo.h"
#include "app/imageviewerdlg.h"
#include "app/loaderrordlg.h"
#include "app/urlrequester.h"
#include "app/welcomedlg.h"
#include "calltree/calltreedlg.h"
#include "calltree/graphprefdlg.h"
#include "frontends/classquery.h"
#include "frontends/cscopetool.h"
#include "make/findbar.h"
#include "make/makedlg.h"
#include "project/filequestiondlg.h"
#include "project/missingfilesdlg.h"
#include "project/newprojectdlg.h"
#include "project/openprojectdlg.h"
#include "project/scanprogressdlg.h"
#include "project/updatedirdlg.h"
#include "query/cscopemsgdlg.h"
#include "query/queryview.h"
#include "query/searchresultsdlg.h"
#include "query/symboldlg.h"

#include "ui_autocompletionlayout.h"
#include "ui_classtreelayout.h"
#include "ui_cscopemsglayout.h"
#include "ui_filequestionlayout.h"
#include "ui_findbarlayout.h"
#include "ui_graphpreflayout.h"
#include "ui_imageviewerlayout.h"
#include "ui_loaderrorlayout.h"
#include "ui_missingfileslayout.h"
#include "ui_newprojectlayout.h"
#include "ui_openprojectlayout.h"
#include "ui_preffontlayout.h"
#include "ui_preffrontendlayout.h"
#include "ui_prefoptlayout.h"
#include "ui_projectfileslayout.h"
#include "ui_scanprogresslayout.h"
#include "ui_searchresultslayout.h"
#include "ui_symbollayout.h"
#include "ui_updatedirlayout.h"
#include "ui_welcomelayout.h"

using FormFactory = std::function<QWidget*()>;
Q_DECLARE_METATYPE(FormFactory)

namespace {

// Builds the form F on a new widget of class Base
template <class Base, class F>
FormFactory form()
{
	return [] {
		Base* pWidget = new Base();
		F ui;
		ui.setupUi(pWidget);
		return static_cast<QWidget*>(pWidget);
	};
}

// Closes the modal window (a message box) opened by the next blocking call
void closeNextModal()
{
	QTimer::singleShot(0, [] {
		if (QWidget* pWidget = QApplication::activeModalWidget())
			pWidget->close();
	});
}

// Creates a file with some contents
bool createFile(const QString& sPath)
{
	QFile file(sPath);

	return file.open(QIODevice::WriteOnly) && file.write("x") == 1;
}

// Returns the texts of all rows
QStringList rowTexts(const QListWidget* pList)
{
	QStringList slTexts;

	for (int i = 0; i < pList->count(); i++)
		slTexts << pList->item(i)->text();
	return slTexts;
}

// Returns true if a checkbox is drawn for the row
bool hasCheckBox(const QListWidgetItem* pItem)
{
	return pItem->data(Qt::CheckStateRole).isValid() &&
		(pItem->flags() & Qt::ItemIsUserCheckable);
}

// Returns the child of pParent named sName if it is of class sClass
QWidget* child(QWidget* pParent, const char* szName, const char* szClass)
{
	QWidget* pChild = pParent->findChild<QWidget*>(QLatin1String(szName));
	if (pChild == nullptr || !pChild->inherits(szClass))
		return nullptr;
	return pChild;
}

int countItems(QListWidget* pList, const QString& sText)
{
	return pList->findItems(sText,
		Qt::MatchExactly | Qt::MatchCaseSensitive).size();
}

} // namespace

class TestForms : public QObject
{
	Q_OBJECT

private slots:
	void initTestCase();
	void setupAll_data();
	void setupAll();
	void symbolTypes();
	void keptConnections();
	void newProjectDefaults();
	void newProjectTextFits();
	void newProjectRoundTrip();
	void newProjectTypes();
	void newProjectProperties();
	void newProjectAccept();
	void openProjectPath_data();
	void openProjectPath();
	void openProjectTyped();
	void searchResultsPersist();
	void searchResultsWidgets();
	void searchResultsEdited();
	void searchResultsInvalid();
	void searchResultsHistory();
	void findBarWidgets();
	void makeShortcutLetters();
	void buttonNames();
	void scanProgress();
	void cscopeMsg();
	void missingFiles();
	void fileQuestion();
	void welcome();
	void imageViewerDialog();
	void updateDirDialog_data();
	void updateDirDialog();
	void loadErrorDetails();
	void loadErrorText();
	void loadErrorDelete();
	void loadErrorBlocked();
	void loadErrorEnter();
};

void TestForms::initTestCase()
{
	KLocalizedString::setApplicationDomain("kscope2");
}

void TestForms::setupAll_data()
{
	QTest::addColumn<FormFactory>("factory");
	QTest::addColumn<QString>("formClass");
	// "name:Class" pairs that must exist
	QTest::addColumn<QStringList>("keyWidgets");

	QTest::newRow("autocompletion")
		<< form<QDialog, Ui::AutoCompletionLayout>() << "AutoCompletionLayout"
		<< QStringList({"m_pMinCharsSpin:QSpinBox", "m_pOKButton:QPushButton"});
	QTest::newRow("classtree")
		<< form<QWidget, Ui::ClassTreeLayout>() << "ClassTreeLayout"
		<< QStringList({"m_pChildrenButton:QToolButton",
			"m_pParentsButton:QToolButton", "m_pChildrenWidget:TreeWidget",
			"m_pParentsWidget:TreeWidget"});
	QTest::newRow("cscopemsg")
		<< form<QDialog, Ui::CscopeMsgLayout>() << "CscopeMsgLayout"
		<< QStringList({"m_pMsgText:QPlainTextEdit",
			"m_pCloseButton:QPushButton"});
	QTest::newRow("filequestion")
		<< form<QDialog, Ui::FileQuestionLayout>() << "FileQuestionLayout"
		<< QStringList({"m_pTextLabel:QLabel", "m_pFilesText:QPlainTextEdit",
			"m_pDetailsButton:QPushButton", "m_pYesButton:QPushButton",
			"m_pNoButton:QPushButton"});
	QTest::newRow("findbar")
		<< form<QWidget, Ui::FindBarLayout>() << "FindBarLayout"
		<< QStringList({"m_pFindEdit:QLineEdit", "m_pResultLabel:QLabel",
			"m_pPrevButton:QPushButton", "m_pNextButton:QPushButton",
			"m_pCaseCheck:QCheckBox", "m_pCloseButton:QToolButton"});
	QTest::newRow("graphpref")
		<< form<QDialog, Ui::GraphPrefLayout>() << "GraphPrefLayout"
		<< QStringList({"m_pMaxDegSpin:QSpinBox"});
	QTest::newRow("imageviewer")
		<< form<QDialog, Ui::ImageViewerLayout>() << "ImageViewerLayout"
		<< QStringList({"m_pProgramURL:UrlRequester",
			"m_pOKButton:QPushButton"});
	QTest::newRow("loaderror")
		<< form<QDialog, Ui::LoadErrorLayout>() << "LoadErrorLayout"
		<< QStringList({"m_pTextLabel:QLabel", "m_pFileList:QListWidget",
			"m_pDetailsButton:QPushButton", "m_pDeleteButton:QPushButton",
			"m_pCloseButton:QPushButton"});
	QTest::newRow("missingfiles")
		<< form<QDialog, Ui::MissingFilesLayout>() << "MissingFilesLayout"
		<< QStringList({"m_pFilesText:QPlainTextEdit",
			"m_pRemoveButton:QPushButton", "m_pAddButton:QPushButton",
			"m_pCloseButton:QPushButton"});
	QTest::newRow("newproject")
		<< form<QDialog, Ui::NewProjectLayout>() << "NewProjectLayout"
		<< QStringList({"m_pTypesList:QListWidget",
			"m_pAvailTypesList:QListWidget", "m_pPathRequester:UrlRequester",
			"m_pSrcRootRequester:UrlRequester",
			"m_pCtagsCmdEdit:QPlainTextEdit", "m_pDetailsPage:QWidget",
			"m_pFileTypesPage:QWidget", "m_pOptionsPage:QWidget",
			"m_pAdvancedPage:QWidget"});
	QTest::newRow("openproject")
		<< form<QDialog, Ui::OpenProjectLayout>() << "OpenProjectLayout"
		<< QStringList({"m_pRecentList:QListWidget",
			"m_pProjPathRequester:UrlRequester"});
	QTest::newRow("preffont")
		<< form<QWidget, Ui::PrefFontLayout>() << "PrefFontLayout"
		<< QStringList({"m_pList:QTreeWidget"});
	QTest::newRow("preffrontend")
		<< form<QWidget, Ui::PrefFrontendLayout>() << "PrefFrontendLayout"
		<< QStringList({"m_pCscopeURL:UrlRequester", "m_pCtagsURL:UrlRequester",
			"m_pDotURL:UrlRequester", "m_pScriptText:QTextEdit"});
	QTest::newRow("prefopt")
		<< form<QWidget, Ui::PrefOptLayout>() << "PrefOptLayout"
		<< QStringList({"m_pExtEditorEdit:QLineEdit",
			"m_pImageViewerURL:UrlRequester"});
	QTest::newRow("projectfiles")
		<< form<QDialog, Ui::ProjectFilesLayout>() << "ProjectFilesLayout"
		<< QStringList({"m_pFileList:QTreeWidget",
			"m_pUpdateButton:QPushButton"});
	QTest::newRow("scanprogress")
		<< form<QDialog, Ui::ScanProgressLayout>() << "ScanProgressLayout"
		<< QStringList({"m_pText:QLabel", "m_pCancelButton:QPushButton"});
	QTest::newRow("searchresults")
		<< form<QDialog, Ui::SearchResultsLayout>() << "SearchResultsLayout"
		<< QStringList({"m_pColumnCB:QComboBox", "m_pSearchHC:HistoryCombo"});
	QTest::newRow("symbol")
		<< form<QDialog, Ui::SymbolLayout>() << "SymbolLayout"
		<< QStringList({"m_pSymbolHC:HistoryCombo", "m_pHintList:QTreeWidget",
			"m_pHintGroup:QGroupBox"});
	QTest::newRow("updatedir")
		<< form<QDialog, Ui::UpdateDirLayout>() << "UpdateDirLayout"
		<< QStringList({"m_pNewList:QListWidget", "m_pMissingList:QListWidget",
			"m_pOKButton:QPushButton"});
	QTest::newRow("welcome")
		<< form<QDialog, Ui::WelcomeLayout>() << "WelcomeLayout"
		<< QStringList({"m_pBrowser:QTextBrowser",
			"m_pCloseButton:QPushButton"});
}

void TestForms::setupAll()
{
	QFETCH(FormFactory, factory);
	QFETCH(QString, formClass);
	QFETCH(QStringList, keyWidgets);

	std::unique_ptr<QWidget> pForm(factory());
	QCOMPARE(pForm->objectName(), formClass);

	// No Qt 3 or KDE 3 class name anywhere in the widget tree
	static const QRegularExpression reOld("^(Q3|K[A-Z])");
	const QList<QWidget*> listChildren = pForm->findChildren<QWidget*>();
	for (QWidget* pChild : listChildren) {
		const QString sClass = QLatin1String(pChild->metaObject()->className());
		QVERIFY2(!reOld.match(sClass).hasMatch(), qPrintable(sClass));
	}

	for (const QString& sKey : keyWidgets) {
		const QByteArray name = sKey.section(':', 0, 0).toLatin1();
		const QByteArray cls = sKey.section(':', 1, 1).toLatin1();
		QVERIFY2(child(pForm.get(), name.constData(), cls.constData()),
			qPrintable(sKey));
	}

	if (formClass == "PrefFontLayout") {
		auto* pList = pForm->findChild<QTreeWidget*>("m_pList");
		QCOMPARE(pList->columnCount(), 2);
	}
	if (formClass == "WelcomeLayout") {
		auto* pBrowser = pForm->findChild<QTextBrowser*>("m_pBrowser");
		QVERIFY(!pBrowser->toPlainText().isEmpty());
	}
}

/**
 * The query type of each entry in the query dialogue, and which of them search for
 * sub-strings.
 */
void TestForms::symbolTypes()
{
	const QList<uint> listTypes = { CscopeTool::Reference, CscopeTool::Definition,
		CscopeTool::Called, CscopeTool::Calling, CscopeTool::Text,
		CscopeTool::Pattern, CscopeTool::FileName, CscopeTool::Including,
		CscopeTool::None, ClassQuery::Members, ClassQuery::Owner,
		ClassQuery::Parents, ClassQuery::Children, CscopeTool::None };
	SymbolDlg dlg;

	dlg.setSymbol(QStringLiteral("foo"));
	dlg.m_pSubStringCheck->setChecked(true);
	for (int i = 0; i < listTypes.size(); i++) {
		const bool bClass = i >= SymbolDlg::ClassMembers;

		QCOMPARE(SymbolDlg::getQueryType(i), listTypes.at(i));
		dlg.setType(i);
		QCOMPARE(dlg.m_pSubStringCheck->isEnabled(), !bClass);
		QCOMPARE(dlg.getSymbol(), bClass ? QStringLiteral("foo") :
			QStringLiteral(".*foo.*"));
		QVERIFY(dlg.m_pCaseCheck->isEnabled());
	}
}

void TestForms::keptConnections()
{
	QDialog dlg;
	Ui::NewProjectLayout ui;
	ui.setupUi(&dlg);

	ui.m_pAutoRebuildCheck->setChecked(true);
	QVERIFY(ui.m_pAutoRebuildSpin->isEnabled());
	QVERIFY(ui.m_pAutoRebuildLabel->isEnabled());
	ui.m_pAutoRebuildCheck->setChecked(false);
	QVERIFY(!ui.m_pAutoRebuildSpin->isEnabled());
	QVERIFY(!ui.m_pAutoRebuildLabel->isEnabled());

	ui.m_pHiddenDirCheck->setChecked(false);
	QVERIFY(ui.m_pPathRequester->isEnabled());
	ui.m_pHiddenDirCheck->setChecked(true);
	QVERIFY(!ui.m_pPathRequester->isEnabled());
}

/**
 * The pages, texts and defaults of a new project, with the Fast and the Slow
 * system profile.
 */
void TestForms::newProjectDefaults()
{
	const auto texts = [](const QListWidget* pList) {
		QStringList slTexts;
		for (int i = 0; i < pList->count(); i++)
			slTexts << pList->item(i)->text();
		return slTexts;
	};

	NewProjectDlg dlg(true);
	QCOMPARE(dlg.windowTitle(), QString("Create Project"));
	QStringList slPages;
	for (int i = 0; i < dlg.tabWidget2->count(); i++)
		slPages << dlg.tabWidget2->tabText(i).remove('&');
	QCOMPARE(slPages, QStringList({"Details", "File Types", "Options",
		"Advanced"}));
	QCOMPARE(dlg.m_pCreateButton->text().remove('&'), QString("Create"));
	QCOMPARE(dlg.m_pCancelButton->text().remove('&'), QString("Cancel"));

	QVERIFY(dlg.m_pNameEdit->text().isEmpty());
	QVERIFY(dlg.m_pPathRequester->url().isEmpty());
	QVERIFY(!dlg.m_pHiddenDirCheck->isChecked());
	QCOMPARE(dlg.m_pSrcRootRequester->url(), QDir::homePath());
	QCOMPARE(texts(dlg.m_pTypesList), QStringList({"*.c", "*.h"}));
	QCOMPARE(texts(dlg.m_pAvailTypesList), QStringList({"*.c", "*.h", "*.l",
		"*.y", "*.S", "*.cc", "*.cpp", "*.cxx", "*.C", "*.hh", "*.hpp",
		"*.hxx", "*.H"}));

	QVERIFY(!dlg.m_pKernelCheck->isChecked());
	QVERIFY(dlg.m_pInvCheck->isChecked());
	QVERIFY(!dlg.m_pNoCompCheck->isChecked());
	QVERIFY(!dlg.m_pSlowPathCheck->isChecked());
	QVERIFY(dlg.m_pAutoRebuildCheck->isChecked());
	QCOMPARE(dlg.m_pAutoRebuildSpin->value(), 10);
	QVERIFY(dlg.m_pACCheck->isChecked());
	QVERIFY(dlg.m_pACButton->isEnabled());
	QVERIFY(!dlg.m_pTabWidthCheck->isChecked());

	// Shows and stores an empty ctags command for a new project
	QVERIFY(dlg.m_pCtagsCmdEdit->toPlainText().isEmpty());

	// Options... next to the auto-completion check box
	int nMinChars = -1, nDelay = -1, nMaxEntries = -1;
	QString sTitle;
	QTimer::singleShot(0, &dlg, [&]() {
		auto* pDlg = qobject_cast<AutoCompletionDlg*>(
			QApplication::activeModalWidget());
		if (pDlg == nullptr)
			return;

		sTitle = pDlg->windowTitle();
		nMinChars = pDlg->m_pMinCharsSpin->value();
		nDelay = pDlg->m_pDelaySpin->value();
		nMaxEntries = pDlg->m_pMaxEntriesSpin->value();
		pDlg->reject();
	});
	dlg.m_pACButton->click();
	QCOMPARE(sTitle, QString("Auto-Completion Properties"));
	QCOMPARE(nMinChars, 3);
	QCOMPARE(nDelay, 500);
	QCOMPARE(nMaxEntries, 100);

	ProjectBase::setFastProfileDefaults(false);
	NewProjectDlg dlgSlow(true);
	ProjectBase::setFastProfileDefaults(true);
	QVERIFY(!dlgSlow.m_pAutoRebuildCheck->isChecked());
	QVERIFY(!dlgSlow.m_pACCheck->isChecked());
}

/**
 * The explanation on the Details page is shown in full, also with a font
 * larger than the usual 10 points.
 */
void TestForms::newProjectTextFits()
{
	NewProjectDlg dlg(true);
	QFont font = dlg.font();
	font.setPointSize(11);
	dlg.setFont(font);
	dlg.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dlg));

	const QLabel* pLabel = dlg.textLabel1_3;
	const int nNeeded = pLabel->heightForWidth(pLabel->width());
	QVERIFY2(pLabel->height() >= nNeeded, qPrintable(QStringLiteral(
		"height %1, needed %2").arg(pLabel->height()).arg(nNeeded)));
}

void TestForms::newProjectRoundTrip()
{
	ProjectBase::Options opt;
	opt.sSrcRootPath = QDir(QDir::tempPath()).absolutePath();
	opt.slFileTypes = QStringList({"*.c", "*.y"});
	opt.bKernel = true;
	opt.bInvIndex = true;
	opt.bNoCompress = true;
	opt.bSlowPathDef = true;
	opt.nAutoRebuildTime = 30;
	opt.bACEnabled = true;
	opt.nACMinChars = 4;
	opt.nACDelay = 600;
	opt.nACMaxEntries = 77;
	opt.nTabWidth = 4;
	opt.sCtagsCmd = "--a --b";

	NewProjectDlg dlg(true);
	// The new-project dialog starts with the default types; start empty
	dlg.m_pTypesList->clear();
	dlg.setProperties("p", "/tmp/x", opt);

	// The file types are collected when the dialog is accepted
	static_cast<QDialog&>(dlg).accept();
	QCOMPARE(dlg.result(), int(QDialog::Accepted));

	ProjectBase::Options res;
	dlg.getOptions(res);
	QCOMPARE(dlg.getName(), QString("p"));
	QCOMPARE(res.sSrcRootPath, opt.sSrcRootPath);
	QCOMPARE(res.slFileTypes, opt.slFileTypes);
	QCOMPARE(res.bKernel, opt.bKernel);
	QCOMPARE(res.bInvIndex, opt.bInvIndex);
	QCOMPARE(res.bNoCompress, opt.bNoCompress);
	QCOMPARE(res.bSlowPathDef, opt.bSlowPathDef);
	QCOMPARE(res.nAutoRebuildTime, opt.nAutoRebuildTime);
	QCOMPARE(res.bACEnabled, opt.bACEnabled);
	QCOMPARE(res.nACMinChars, opt.nACMinChars);
	QCOMPARE(res.nACDelay, opt.nACDelay);
	QCOMPARE(res.nACMaxEntries, opt.nACMaxEntries);
	QCOMPARE(res.nTabWidth, opt.nTabWidth);
	QCOMPARE(res.sCtagsCmd, opt.sCtagsCmd);
}

void TestForms::newProjectTypes()
{
	NewProjectDlg dlg(true);

	// Add a type: once, and the edit box is cleared
	dlg.m_pTypesEdit->setText("*.zz");
	dlg.m_pAddButton->click();
	QCOMPARE(countItems(dlg.m_pTypesList, "*.zz"), 1);
	QVERIFY(dlg.m_pTypesEdit->text().isEmpty());
	dlg.m_pTypesEdit->setText("*.zz");
	dlg.m_pAddButton->click();
	QCOMPARE(countItems(dlg.m_pTypesList, "*.zz"), 1);

	// An invalid type is rejected with a message box
	dlg.m_pTypesEdit->setText("a b");
	closeNextModal();
	dlg.m_pAddButton->click();
	QCOMPARE(countItems(dlg.m_pTypesList, "a b"), 0);

	// Removing a type moves it to the list of available types
	QListWidgetItem* pItem = dlg.m_pTypesList->findItems("*.zz",
		Qt::MatchExactly).value(0);
	QVERIFY(pItem != nullptr);
	dlg.m_pTypesList->setCurrentItem(pItem);
	dlg.m_pRemoveButton->click();
	QCOMPARE(countItems(dlg.m_pTypesList, "*.zz"), 0);
	QCOMPARE(countItems(dlg.m_pAvailTypesList, "*.zz"), 1);

	// Selecting an available type copies it to the edit box
	QVERIFY(dlg.m_pAvailTypesList->count() > 1);
	dlg.m_pAvailTypesList->setCurrentRow(1);
	QCOMPARE(dlg.m_pTypesEdit->text(), dlg.m_pAvailTypesList->item(1)->text());
	dlg.m_pAvailTypesList->setCurrentRow(0);
	QCOMPARE(dlg.m_pTypesEdit->text(), dlg.m_pAvailTypesList->item(0)->text());
}

void TestForms::newProjectProperties()
{
	NewProjectDlg dlg(false);
	QCOMPARE(dlg.windowTitle(), i18n("Project Properties"));
	QVERIFY(!dlg.m_pNameEdit->isEnabled());
	QVERIFY(!dlg.m_pPathRequester->isEnabled());
	QCOMPARE(dlg.m_pCreateButton->text(), i18n("OK"));
}

void TestForms::newProjectAccept()
{
	{
		// A name with whitespace is rejected; the dialog stays open
		NewProjectDlg dlg(true);
		dlg.m_pNameEdit->setText("a b");
		closeNextModal();
		static_cast<QDialog&>(dlg).accept();
		QVERIFY(dlg.result() != QDialog::Accepted);
	}
	{
		// A missing source root of a new project becomes the home directory
		NewProjectDlg dlg(true);
		dlg.m_pNameEdit->setText("ok");
		dlg.m_pSrcRootRequester->setUrl("/no/such/dir");
		static_cast<QDialog&>(dlg).accept();
		QCOMPARE(dlg.result(), int(QDialog::Accepted));
		ProjectBase::Options opt;
		dlg.getOptions(opt);
		QCOMPARE(opt.sSrcRootPath, QDir::homePath());

		// The dialog may be shown again, with the text as entered
		QCOMPARE(dlg.m_pSrcRootRequester->url(), QString("/no/such/dir"));
	}
	{
		// That of an existing project becomes "/"
		NewProjectDlg dlg(false);
		dlg.m_pSrcRootRequester->setUrl("/no/such/dir");
		static_cast<QDialog&>(dlg).accept();
		QCOMPARE(dlg.result(), int(QDialog::Accepted));
		QCOMPARE(dlg.m_pSrcRootRequester->url(), QString("/"));
	}
	{
		// A hidden project directory goes below the source root
		NewProjectDlg dlg(true);
		dlg.m_pSrcRootRequester->setUrl("/tmp/sr");
		dlg.m_pHiddenDirCheck->setChecked(true);
		QCOMPARE(dlg.getPath(), QString("/tmp/sr/.cscope"));
	}
}

void TestForms::openProjectPath_data()
{
	QTest::addColumn<QString>("sTyped");
	QTest::addColumn<int>("nKey");
	QTest::addColumn<QString>("sText");
	QTest::addColumn<QString>("sPath");

	// The text stays as it is if the choice is not confirmed with Enter
	QTest::newRow("project file, Enter") << "/proj/cscope.p" << int(Qt::Key_Return)
		<< "/proj" << "/proj";
	QTest::newRow("project file, Tab") << "/proj/cscope.p" << int(Qt::Key_Tab)
		<< "/proj/cscope.proj" << "/proj";
	QTest::newRow("project file, Escape") << "/proj/cscope.p"
		<< int(Qt::Key_Escape) << "/proj/cscope.proj" << "/proj";
	QTest::newRow("directory") << "/pro" << int(Qt::Key_Return)
		<< "/proj" << "/proj";
	QTest::newRow("database") << "/proj/cscope.o" << int(Qt::Key_Return)
		<< "/proj/cscope.out" << "/proj/cscope.out";
}

/**
 * A cscope.proj file chosen in the completion list stands for its directory.
 * Directories and cscope.out files stay as they are.
 */
void TestForms::openProjectPath()
{
	QFETCH(QString, sTyped);
	QFETCH(int, nKey);
	QFETCH(QString, sText);
	QFETCH(QString, sPath);

	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	const QString sRoot = dir.path();
	QVERIFY(QDir(sRoot).mkdir("proj"));
	QVERIFY(QFile::copy(QFINDTESTDATA("fixtures/saved-1.6/cscope.proj"),
		sRoot + "/proj/cscope.proj"));
	QFile fileOut(sRoot + "/proj/cscope.out");
	QVERIFY(fileOut.open(QIODevice::WriteOnly));
	fileOut.close();

	OpenProjectDlg dlg({});
	dlg.show();
	dlg.activateWindow();
	QVERIFY(QTest::qWaitForWindowActive(&dlg));
	QLineEdit* pEdit = dlg.m_pProjPathRequester->lineEdit();
	pEdit->setFocus();

	dlg.m_pProjPathRequester->setUrl(sRoot + sTyped.chopped(1));
	QTest::keyClick(pEdit, sTyped.back().toLatin1());
	QAbstractItemView* pList = pEdit->completer()->popup();
	QTRY_VERIFY(pList->isVisible());
	QTest::keyClick(pList, Qt::Key_Down);
	QTest::keyClick(pList, static_cast<Qt::Key>(nKey));
	QVERIFY(!pList->isVisible());

	// The choice is reported later
	QTest::qWait(50);
	QCOMPARE(pEdit->text(), sRoot + sText);
	QCOMPARE(dlg.getPath(), sRoot + sPath);
	QVERIFY(dlg.isVisible());
}

/**
 * A path typed by hand, which need not exist.
 */
void TestForms::openProjectTyped()
{
	OpenProjectDlg dlg({});
	const auto path = [&dlg](const QString& sText) {
		dlg.m_pProjPathRequester->setUrl(sText);
		return dlg.getPath();
	};

	QCOMPARE(path("/a/proj/cscope.proj"), QString("/a/proj"));
	QCOMPARE(path("~/proj/cscope.proj"), QDir::homePath() + "/proj");
	QCOMPARE(path("/cscope.proj"), QString("/"));
	QCOMPARE(path("/a/proj"), QString("/a/proj"));
	QCOMPARE(path("/a/proj/cscope.out"), QString("/a/proj/cscope.out"));
	QCOMPARE(path("/a/my.cscope.proj"), QString("/a/my.cscope.proj"));
	QCOMPARE(path(""), QString());

	// The start of the text stays as typed
	dlg.m_pProjPathRequester->selectUrl("~/proj/cscope.proj");
	QCOMPARE(dlg.m_pProjPathRequester->lineEdit()->text(), QString("~/proj"));
}

void TestForms::searchResultsPersist()
{
	{
		SearchResultsDlg dlg;
		dlg.m_pRegExpRadio->setChecked(true);
		dlg.m_pCaseSenCheck->setChecked(false);
		dlg.m_pNegateCheck->setChecked(true);
		dlg.m_pSearchHC->setCurrentText("x");
		static_cast<QDialog&>(dlg).accept();
		QCOMPARE(dlg.result(), int(QDialog::Accepted));
	}
	{
		// The next dialog shows the last settings
		SearchResultsDlg dlg;
		QVERIFY(dlg.m_pRegExpRadio->isChecked());
		QVERIFY(!dlg.m_pCaseSenCheck->isChecked());
		QVERIFY(dlg.m_pNegateCheck->isChecked());
		QVERIFY(dlg.isNegated());

		dlg.m_pSearchHC->setCurrentText("a.b");
		QRegularExpression re;
		dlg.getPattern(re);
		QCOMPARE(re.pattern(), QString("a.b"));
		QVERIFY(re.patternOptions() & QRegularExpression::CaseInsensitiveOption);

		dlg.setColumn(2);
		QCOMPARE(dlg.getColumn(), 2);
	}
	{
		// An empty search text rejects the dialog
		SearchResultsDlg dlg;
		dlg.m_pSearchHC->clearEditText();
		static_cast<QDialog&>(dlg).accept();
		QCOMPARE(dlg.result(), int(QDialog::Rejected));
	}
	{
		// Restore the defaults for other tests
		SearchResultsDlg dlg;
		dlg.m_pTextRadio->setChecked(true);
		dlg.m_pCaseSenCheck->setChecked(true);
		dlg.m_pNegateCheck->setChecked(false);
		dlg.m_pSearchHC->setCurrentText("x");
		static_cast<QDialog&>(dlg).accept();
		QCOMPARE(dlg.result(), int(QDialog::Accepted));
	}
}

/**
 * The texts of the filter dialogue, and its list of columns.
 */
void TestForms::searchResultsWidgets()
{
	SearchResultsDlg dlg;
	const auto enabled = [&dlg]() {
		QString sResult;
		for (int i = 0; i < dlg.m_pColumnCB->count(); i++) {
			sResult += (dlg.m_pColumnCB->model()->index(i, 0).flags() &
				Qt::ItemIsEnabled) ? '1' : '0';
		}
		return sResult;
	};

	QCOMPARE(dlg.textLabel1->text(), QString("Search In Columns:"));
	QCOMPARE(dlg.m_pColumnCB->itemText(QueryView::AllColumns), QString("All"));
	QCOMPARE(dlg.m_pColumnCB->count(), QueryView::AllColumns + 1);

	const QList<std::pair<QWidget*, QString>> listToolTips = {
		{dlg.m_pSearchHC, "Show only the rows that contain this text"},
		{dlg.m_pColumnCB,
			"The column to search; All searches every visible column"},
		{dlg.m_pTextRadio, "Search for the text exactly as typed"},
		{dlg.m_pRegExpRadio,
			"Search with a regular expression, such as ^src/.*\\.c$"},
		{dlg.m_pSimpRegExpRadio,
			"Search with wildcards: * for any text, ? for one character"},
		{dlg.m_pCaseSenCheck, "Tell upper and lower case apart"},
		{dlg.m_pNegateCheck, "Hide the matching rows and show all others"},
		{dlg.m_pOKButton, "Keep the filter"},
		{dlg.m_pCancelButton, "Close without this filter"}};
	for (const auto& [pWidget, sToolTip] : listToolTips)
		QCOMPARE(pWidget->toolTip(), sToolTip);

	// Any number that is not a column stands for All
	for (int nCol : {0, 1, 2, 3, 4, -1, 5}) {
		dlg.setColumn(nCol);
		QCOMPARE(dlg.getColumn(), nCol < 0 ? 4 : qMin(nCol, 4));
	}

	QCOMPARE(enabled(), QString("11111"));
	dlg.setColumns("Class", {0});
	QCOMPARE(dlg.m_pColumnCB->itemText(0), QString("Class"));
	QCOMPARE(enabled(), QString("01111"));
	dlg.setColumn(0);
	QCOMPARE(dlg.getColumn(), int(QueryView::AllColumns));
	dlg.setColumn(1);
	QCOMPARE(dlg.getColumn(), 1);
}

/**
 * Quick changes are reported once, when they have stopped.
 */
void TestForms::searchResultsEdited()
{
	SearchResultsDlg dlg;
	QSignalSpy spy(&dlg, &SearchResultsDlg::edited);

	dlg.setColumn(1);
	QTest::qWait(200);
	QCOMPARE(spy.count(), 0);

	QTest::keyClicks(dlg.m_pSearchHC->lineEdit(), "abc");
	QCOMPARE(spy.count(), 0);
	QTRY_COMPARE(spy.count(), 1);
	QTest::qWait(200);
	QCOMPARE(spy.count(), 1);

	// Type, case, negate and column, one after the other
	const QList<std::function<void()>> listChanges = {
		[&]() { dlg.m_pRegExpRadio->setChecked(true); },
		[&]() { dlg.m_pCaseSenCheck->toggle(); },
		[&]() { dlg.m_pNegateCheck->toggle(); },
		[&]() { dlg.m_pColumnCB->setCurrentIndex(3); }};
	for (const auto& change : listChanges) {
		spy.clear();
		change();
		QTRY_COMPARE(spy.count(), 1);
	}

	// Closing the dialogue drops a change that was not reported yet
	spy.clear();
	QTest::keyClicks(dlg.m_pSearchHC->lineEdit(), "d");
	dlg.reject();
	QTest::qWait(200);
	QCOMPARE(spy.count(), 0);
}

/**
 * An invalid pattern disables OK, and the field shows the error.
 */
void TestForms::searchResultsInvalid()
{
	SearchResultsDlg dlg;
	QSignalSpy spy(&dlg, &SearchResultsDlg::edited);
	const QString sToolTip = dlg.m_pSearchHC->toolTip();
	auto* pError = dlg.findChild<QAction*>("error_action");

	QVERIFY(pError);
	QVERIFY(!pError->icon().isNull());
	QVERIFY(!pError->isVisible());
	dlg.m_pTextRadio->setChecked(true);
	dlg.m_pSearchHC->setCurrentText("(");
	QVERIFY(dlg.m_pOKButton->isEnabled());
	QTRY_COMPARE(spy.count(), 1);
	QVERIFY(dlg.filter().has_value());

	dlg.m_pRegExpRadio->setChecked(true);
	QVERIFY(!dlg.m_pOKButton->isEnabled());
	QVERIFY(pError->isVisible());
	QCOMPARE(dlg.m_pSearchHC->toolTip(),
		QRegularExpression("(").errorString());
	QVERIFY(!dlg.filter().has_value());
	static_cast<QDialog&>(dlg).accept();
	QCOMPARE(dlg.result(), int(QDialog::Rejected));
	QTest::qWait(200);
	QCOMPARE(spy.count(), 1);

	dlg.m_pSearchHC->setCurrentText("(a)");
	QVERIFY(dlg.m_pOKButton->isEnabled());
	QVERIFY(!pError->isVisible());
	QCOMPARE(dlg.m_pSearchHC->toolTip(), sToolTip);
	QTRY_COMPARE(spy.count(), 2);
}

/**
 * The texts of earlier searches: only OK with a text adds one.
 */
void TestForms::searchResultsHistory()
{
	const auto history = []() {
		return SearchResultsDlg().m_pSearchHC->historyItems();
	};
	const auto search = [&history](const QString& sText, bool bOK) {
		SearchResultsDlg dlg;
		dlg.m_pTextRadio->setChecked(true);
		dlg.m_pSearchHC->setCurrentText(sText);
		(bOK ? dlg.m_pOKButton : dlg.m_pCancelButton)->click();
		return history();
	};

	SearchResultsDlg::resetHistory();
	QCOMPARE(search("one", true), QStringList("one"));
	QCOMPARE(search("(", true), (QStringList{"(", "one"}));
	QCOMPARE(search("two", false), (QStringList{"(", "one"}));
	QCOMPARE(search("", true), (QStringList{"(", "one"}));
	QCOMPARE(search("one", true), (QStringList{"one", "("}));
	QCOMPARE(search(" One ", true), (QStringList{" One ", "one", "("}));

	SearchResultsDlg dlg;
	QSignalSpy spy(&dlg, &SearchResultsDlg::edited);
	QCOMPARE(dlg.m_pSearchHC->currentText(), QString());
	QVERIFY(!dlg.m_pSearchHC->duplicatesEnabled());
	QTest::qWait(200);
	QCOMPARE(spy.count(), 0);

	// Choosing an entry, one that is no regular expression too
	dlg.m_pSearchHC->setCurrentIndex(1);
	QCOMPARE(dlg.m_pSearchHC->currentText(), QString("one"));
	QTRY_COMPARE(spy.count(), 1);
	dlg.m_pRegExpRadio->setChecked(true);
	QTRY_COMPARE(spy.count(), 2);
	dlg.m_pSearchHC->setCurrentIndex(2);
	QVERIFY(!dlg.m_pOKButton->isEnabled());
	dlg.m_pTextRadio->setChecked(true);
	QTRY_COMPARE(spy.count(), 3);

	// The clear button empties the field, not the history
	QLineEdit* pEdit = dlg.m_pSearchHC->lineEdit();
	QVERIFY(pEdit->isClearButtonEnabled());
	dlg.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dlg));
	auto* pClear = pEdit->findChild<QAction*>("_q_qlineeditclearaction");
	QVERIFY(pClear);
	QToolButton* pClearButton = nullptr;
	for (QObject* pObj : pClear->associatedObjects()) {
		if (auto* pButton = qobject_cast<QToolButton*>(pObj))
			pClearButton = pButton;
	}
	QVERIFY(pClearButton);
	pClearButton->click();
	QCOMPARE(pEdit->text(), QString());
	QTRY_COMPARE(spy.count(), 4);
	QCOMPARE(dlg.m_pSearchHC->count(), 3);

	// No report after OK, though the history has changed
	dlg.m_pSearchHC->setCurrentText("one");
	dlg.m_pOKButton->click();
	QCOMPARE(dlg.filter()->re.pattern(), QString("one"));
	QTest::qWait(200);
	QCOMPARE(spy.count(), 4);
	QCOMPARE(history(), (QStringList{"one", " One ", "("}));

	SearchResultsDlg::resetHistory();
	QCOMPARE(history(), QStringList());
}

/**
 * The tooltips of the find bar.
 */
void TestForms::findBarWidgets()
{
	FindBar bar;
	const QList<std::pair<QWidget*, QString>> listToolTips = {
		{bar.m_pFindEdit, "The text to find in the output"},
		{bar.m_pResultLabel, "The output does not contain this text"},
		{bar.m_pPrevButton, "Go to the previous match"},
		{bar.m_pNextButton, "Go to the next match"},
		{bar.m_pCaseCheck, "Tell upper and lower case apart"},
		{bar.m_pCloseButton, "Close the find bar"}};

	for (const auto& [pWidget, sToolTip] : listToolTips)
		QCOMPARE(pWidget->toolTip(), sToolTip);
	QVERIFY(bar.isHidden());
	QVERIFY(!bar.m_pCloseButton->icon().isNull());
	QVERIFY(!bar.m_pCaseCheck->isChecked());
	QCOMPARE(bar.m_pFindLabel->buddy(), bar.m_pFindEdit);
}

/**
 * No shortcut letter is used twice in the Make window with its find bar.
 */
void TestForms::makeShortcutLetters()
{
	MakeDlg dlg;
	QStringList slKeys;

	for (const QWidget* pWidget : dlg.findChildren<QWidget*>()) {
		QString sText;
		if (auto* pButton = qobject_cast<const QAbstractButton*>(pWidget))
			sText = pButton->text();
		else if (auto* pLabel = qobject_cast<const QLabel*>(pWidget))
			sText = pLabel->text();
		slKeys << QKeySequence::mnemonic(sText).toString();
	}
	for (int i = 0; i < dlg.tabWidget2->count(); i++)
		slKeys << QKeySequence::mnemonic(dlg.tabWidget2->tabText(i)).toString();
	slKeys.removeAll(QString());
	slKeys.sort();

	QCOMPARE(slKeys, (QStringList{"Alt+C", "Alt+F", "Alt+M", "Alt+N", "Alt+P",
		"Alt+S", "Alt+T", "Alt+X"}));
}

/**
 * Buttons that show only an icon or "..." have a name for screen readers.
 */
void TestForms::buttonNames()
{
	CallTreeDlg dlgTree;
	GraphPrefDlg dlgPref(10);
	FindBar bar;
	const QList<std::pair<QWidget*, QString>> listNames = {
		{dlgTree.m_pGraphButton, "Call Graph"},
		{dlgTree.m_pCalledButton, "Called Functions Tree"},
		{dlgTree.m_pCallingButton, "Calling Functions Tree"},
		{dlgTree.m_pSaveButton, "Save As..."},
		{dlgTree.m_pZoomInButton, "Zoom In"},
		{dlgTree.m_pZoomOutButton, "Zoom Out"},
		{dlgTree.m_pRotateButton, "Rotate"},
		{dlgTree.m_pPrefButton, "Preferences"},
		{dlgPref.m_pFontButton, "Choose the font"},
		{bar.m_pCloseButton, "Close the find bar"}};

	for (const auto& [pWidget, sName] : listNames) {
		QAccessibleInterface* pAccessible =
			QAccessible::queryAccessibleInterface(pWidget);
		QVERIFY(pAccessible != nullptr);
		QVERIFY2(pAccessible->text(QAccessible::Name) == sName,
			qPrintable(pWidget->objectName() + ": " +
				pAccessible->text(QAccessible::Name)));
	}
}

void TestForms::scanProgress()
{
	ScanProgressDlg dlg;
	const QString sInitial = dlg.m_pText->text();

	// The text changes only after more than 100 new files
	dlg.addFiles(50);
	QCOMPARE(dlg.m_pText->text(), sInitial);
	dlg.addFiles(60);
	QCOMPARE(dlg.m_pText->text(),
		QString::asprintf(qUtf8Printable(i18n("Scanned %d files...")), 110));

	QSignalSpy spy(&dlg, &ScanProgressDlg::cancelled);
	dlg.m_pCancelButton->click();
	QCOMPARE(spy.count(), 1);
}

void TestForms::cscopeMsg()
{
	CscopeMsgDlg dlg;
	dlg.addText("one");
	dlg.addText("two");
	QVERIFY(dlg.isVisible());
	QCOMPARE(dlg.m_pMsgText->toPlainText(), QString("one\ntwo"));

	// Close keeps the messages until the next build
	dlg.m_pCloseButton->click();
	QVERIFY(!dlg.isVisible());
	dlg.addText("three");
	QVERIFY(dlg.isVisible());
	QCOMPARE(dlg.m_pMsgText->toPlainText(), QString("one\ntwo\nthree"));

	dlg.clear();
	QVERIFY(!dlg.isVisible());
	QVERIFY(dlg.m_pMsgText->toPlainText().isEmpty());

	// The window must not take the focus while the user types
	QVERIFY(dlg.testAttribute(Qt::WA_ShowWithoutActivating));
}

// The text is drawn from the current lists, and the buttons only emit signals
void TestForms::missingFiles()
{
	MissingFilesDlg dlg(MissingFilesDlg::ProjectCheck);
	const auto shown = [](const MissingFilesDlg& dlg, bool bRemove, bool bAdd) {
		return dlg.m_pRemoveButton->isVisibleTo(&dlg) == bRemove &&
			dlg.m_pAddButton->isVisibleTo(&dlg) == bAdd;
	};
	QCOMPARE(dlg.windowTitle(), QString("New or Missing Files Found"));

	// Enter must not change the project
	QVERIFY(!dlg.m_pRemoveButton->autoDefault());
	QVERIFY(!dlg.m_pAddButton->autoDefault());
	QVERIFY(dlg.m_pCloseButton->isDefault());
	QVERIFY(dlg.m_pFilesText->isReadOnly());

	// A hidden dialogue stays hidden
	dlg.setFiles("p", "/r", {"/r/a.c", "/other/b.c"}, {"/r/s/n.c"});
	QVERIFY(!dlg.isVisible());
	QCOMPARE(dlg.m_pFilesText->toPlainText(), QString("2 files of the project "
		"\"p\" do not exist in /r:\na.c\n/other/b.c\n\nOne new source file in /r "
		"is not in the project \"p\":\ns/n.c"));
	QVERIFY(shown(dlg, true, true));

	dlg.show();
	QSignalSpy spyRemove(&dlg, &MissingFilesDlg::removeMissingRequested);
	QSignalSpy spyAdd(&dlg, &MissingFilesDlg::addNewRequested);
	dlg.m_pRemoveButton->click();
	QCOMPARE(spyRemove.count(), 1);
	QCOMPARE(spyAdd.count(), 0);
	dlg.m_pAddButton->click();
	QCOMPARE(spyRemove.count(), 1);
	QCOMPARE(spyAdd.count(), 1);
	QVERIFY(dlg.isVisible());
	QVERIFY(shown(dlg, true, true));

	// Only one kind is left: the text is replaced
	dlg.setFiles("p", "/r", {}, {"/r/m.c", "/r/n.c"});
	QCOMPARE(dlg.m_pFilesText->toPlainText(), QString("2 new source files in /r "
		"are not in the project \"p\":\nm.c\nn.c"));
	QVERIFY(shown(dlg, false, true));
	dlg.setFiles("p", "/r", {"/r/a.c"});
	QCOMPARE(dlg.m_pFilesText->toPlainText(), QString("One file of the project "
		"\"p\" does not exist in /r:\na.c"));
	QVERIFY(shown(dlg, true, false));
	QVERIFY(dlg.isVisible());

	// Nothing is left
	dlg.setFiles("p", "/r", {});
	QVERIFY(!dlg.isVisible());
	QVERIFY(dlg.m_pFilesText->toPlainText().isEmpty());
	QVERIFY(shown(dlg, false, false));

	// Close and Esc
	dlg.setFiles("p", "/r", {"/r/a.c"});
	dlg.show();
	dlg.m_pCloseButton->click();
	QVERIFY(!dlg.isVisible());
	dlg.show();
	QTest::keyClick(&dlg, Qt::Key_Escape);
	QVERIFY(!dlg.isVisible());
	QCOMPARE(spyRemove.count(), 1);

	// Cscope does not look for new files
	MissingFilesDlg dlgCscope(MissingFilesDlg::CscopeRun);
	QCOMPARE(dlgCscope.windowTitle(), QString("Missing Files Found"));
	dlgCscope.setFiles("p", "/r", {"/r/a.c"}, {"/r/n.c"});
	QVERIFY(shown(dlgCscope, true, false));
	QVERIFY(!dlgCscope.m_pFilesText->toPlainText().contains("n.c"));
}

// The files are behind Show Details, and the dialogue can be resized
void TestForms::fileQuestion()
{
	for (bool bDefaultYes : { false, true }) {
		FileQuestionDlg dlg("Add them?", {"/r/a.c", "/r/b.c"}, bDefaultYes);
		QCOMPARE(dlg.windowTitle(), QString("Question"));
		QCOMPARE(dlg.m_pTextLabel->text(), QString("Add them?"));
		QCOMPARE(dlg.m_pFilesText->toPlainText(), QString("/r/a.c\n/r/b.c"));
		QVERIFY(dlg.m_pFilesText->isReadOnly());
		QCOMPARE(dlg.m_pYesButton->isDefault(), bDefaultYes);
		QCOMPARE(dlg.m_pNoButton->isDefault(), !bDefaultYes);
		QVERIFY(!dlg.m_pDetailsButton->autoDefault());
		QVERIFY(dlg.isSizeGripEnabled());

		dlg.show();
		QVERIFY(!dlg.m_pFilesText->isVisible());
		dlg.m_pDetailsButton->click();
		QVERIFY(dlg.m_pFilesText->isVisible());
		QCOMPARE(dlg.m_pDetailsButton->text(), QString("Hide Details..."));
		const QSize size = dlg.size() + QSize(150, 150);
		dlg.resize(size);
		QCOMPARE(dlg.size(), size);
		dlg.m_pDetailsButton->click();
		QVERIFY(!dlg.m_pFilesText->isVisible());
		QCOMPARE(dlg.m_pDetailsButton->text(), QString("Show Details..."));

		// Enter gives the default answer
		QTest::keyClick(&dlg, Qt::Key_Return);
		QCOMPARE(dlg.result(), bDefaultYes ? int(QDialog::Accepted) :
			int(QDialog::Rejected));
	}

	FileQuestionDlg dlg("Remove them?", {"/r/a.c"}, false);
	dlg.show();
	dlg.m_pYesButton->click();
	QCOMPARE(dlg.result(), int(QDialog::Accepted));
	dlg.show();
	dlg.m_pNoButton->click();
	QCOMPARE(dlg.result(), int(QDialog::Rejected));
}

void TestForms::welcome()
{
	// The message has the colours of the application
	const auto guard = qScopeGuard([]() {
		QApplication::setPalette(QPalette());
	});
	QPalette pal = QApplication::palette();
	pal.setColor(QPalette::Base, QColor(0x10, 0x10, 0x10));
	pal.setColor(QPalette::Text, QColor(0xf0, 0xf0, 0xf0));
	QApplication::setPalette(pal);

	WelcomeDlg dlg;
	QCOMPARE(dlg.m_pBrowser->palette().color(QPalette::Base),
		pal.color(QPalette::Base));
	QCOMPARE(dlg.m_pBrowser->palette().color(QPalette::Text),
		pal.color(QPalette::Text));
	QVERIFY(dlg.m_pBrowser->toPlainText().startsWith(
		QStringLiteral("Welcome to KScope2!")));
	dlg.m_pCloseButton->click();
	QCOMPARE(dlg.result(), int(QDialog::Accepted));
}

/**
 * The question for the image program accepts one program, without spaces around
 * it.
 */
void TestForms::imageViewerDialog()
{
	ImageViewerDlg dlgOld(QStringLiteral("/opt/my viewer/view"));
	QCOMPARE(dlgOld.getProgram(), QStringLiteral("/opt/my viewer/view"));
	QVERIFY(dlgOld.m_pOKButton->isEnabled());

	ImageViewerDlg dlg{QString()};
	QVERIFY(!dlg.m_pOKButton->isEnabled());
	dlg.m_pProgramURL->setUrl(QStringLiteral("  "));
	QVERIFY(!dlg.m_pOKButton->isEnabled());
	dlg.m_pProgramURL->setUrl(QStringLiteral(" gimp "));
	QVERIFY(dlg.m_pOKButton->isEnabled());
	QCOMPARE(dlg.getProgram(), QStringLiteral("gimp"));
	dlg.m_pProgramURL->setUrl(QStringLiteral(" ~/bin/view "));
	QCOMPARE(dlg.getProgram(), QDir::homePath() + QStringLiteral("/bin/view"));

	dlg.m_pOKButton->click();
	QCOMPARE(dlg.result(), int(QDialog::Accepted));
	dlgOld.show();
	dlgOld.m_pCancelButton->click();
	QCOMPARE(dlgOld.result(), int(QDialog::Rejected));
	QVERIFY(!dlgOld.isVisible());
}

void TestForms::updateDirDialog_data()
{
	QTest::addColumn<QStringList>("slNew");
	QTest::addColumn<QStringList>("slMissing");
	QTest::addColumn<QString>("sNewTitle");
	QTest::addColumn<QString>("sMissingTitle");

	const QStringList slNew{"/r/s/b.c", "/r/s/a.c"};
	const QStringList slMissing{"/r/s/gone.c"};
	const QString sAdd2 = "Add 2 new files to the project";
	const QString sRemove1 = "Remove one missing file from the project";
	QTest::newRow("both") << slNew << slMissing << sAdd2 << sRemove1;
	QTest::newRow("new") << slNew << QStringList() << sAdd2 << QString();
	QTest::newRow("missing") << QStringList() << slMissing << QString()
		<< sRemove1;
	QTest::newRow("other numbers") << QStringList{"/r/s/a.c"}
		<< QStringList{"/r/s/x.c", "/other/y.c"}
		<< "Add one new file to the project"
		<< "Remove 2 missing files from the project";
}

/**
 * The dialogue shows the groups that have files. At first, only new files are
 * chosen, as a missing file may be on a disk that is not mounted.
 */
void TestForms::updateDirDialog()
{
	QFETCH(QStringList, slNew);
	QFETCH(QStringList, slMissing);
	QFETCH(QString, sNewTitle);
	QFETCH(QString, sMissingTitle);
	const bool bNew = !slNew.isEmpty();
	const bool bMissing = !slMissing.isEmpty();
	const auto texts = [](const QListWidget* pList) {
		QStringList slTexts;
		for (int i = 0; i < pList->count(); i++)
			slTexts << pList->item(i)->text();
		return slTexts;
	};

	UpdateDirDlg dlg("/r/s", "/r", slNew, slMissing);
	QVERIFY(dlg.m_pDirLabel->text().contains("/r/s"));
	QCOMPARE(dlg.m_pNewGroup->isVisibleTo(&dlg), bNew);
	QCOMPARE(dlg.m_pMissingGroup->isVisibleTo(&dlg), bMissing);
	if (bNew)
		QCOMPARE(dlg.m_pNewGroup->title(), sNewTitle);
	if (bMissing)
		QCOMPARE(dlg.m_pMissingGroup->title(), sMissingTitle);
	QCOMPARE(texts(dlg.m_pNewList), QStringList(slNew).replaceInStrings("/r/",
		""));
	QCOMPARE(texts(dlg.m_pMissingList), QStringList(slMissing)
		.replaceInStrings("/r/", ""));

	QCOMPARE(dlg.addNew(), bNew);
	QVERIFY(!dlg.removeMissing());
	QCOMPARE(dlg.m_pOKButton->isEnabled(), bNew);

	// A long list can be scrolled before its group is checked
	dlg.show();
	QVERIFY(dlg.m_pNewList->isEnabled());
	QVERIFY(dlg.m_pMissingList->isEnabled());

	dlg.m_pMissingGroup->setChecked(true);
	QCOMPARE(dlg.removeMissing(), bMissing);
	QVERIFY(dlg.m_pOKButton->isEnabled());
	dlg.m_pNewGroup->setChecked(false);
	QVERIFY(!dlg.addNew());
	QCOMPARE(dlg.m_pOKButton->isEnabled(), bMissing);
	dlg.m_pMissingGroup->setChecked(false);
	QVERIFY(!dlg.m_pOKButton->isEnabled());
	QVERIFY(dlg.m_pNewList->isEnabled());
	QVERIFY(dlg.m_pMissingList->isEnabled());

	dlg.m_pCancelButton->click();
	QVERIFY(!dlg.isVisible());
	QCOMPARE(dlg.result(), int(QDialog::Rejected));
}

/**
 * The details show the list above the buttons and the button that deletes files.
 * The dialogue grows and shrinks with them, and the checks are kept.
 */
void TestForms::loadErrorDetails()
{
	QTemporaryDir dir;
	const QStringList slFiles{"a1", "b1", "c1", "d1", "e1"};
	QVERIFY(dir.isValid());
	for (const QString& sFile : slFiles)
		QVERIFY(createFile(dir.filePath(sFile)));

	LoadErrorDlg dlg(dir.path(), slFiles);
	dlg.show();
	QVERIFY(!dlg.m_pFileList->isVisible());
	QVERIFY(!dlg.m_pDeleteButton->isVisible());
	QVERIFY(dlg.m_pCloseButton->hasFocus() ||
		dlg.focusWidget() == dlg.m_pCloseButton);
	QCOMPARE(rowTexts(dlg.m_pFileList), slFiles);
	for (int i = 0; i < slFiles.size(); i++) {
		QVERIFY(hasCheckBox(dlg.m_pFileList->item(i)));
		QCOMPARE(dlg.m_pFileList->item(i)->checkState(), Qt::Unchecked);
	}
	const int nHeight = dlg.height();

	dlg.m_pDetailsButton->click();
	QCoreApplication::processEvents();
	QVERIFY(dlg.m_pFileList->isVisible());
	QVERIFY(dlg.m_pDeleteButton->isVisible());
	QVERIFY(!dlg.m_pDeleteButton->isEnabled());
	QCOMPARE(dlg.m_pDetailsButton->text(), QStringLiteral("Hide Details..."));
	QVERIFY(dlg.height() > nHeight);
	QVERIFY(dlg.m_pFileList->viewport()->height() >=
		4 * dlg.m_pFileList->sizeHintForRow(0));
	QVERIFY(dlg.m_pTextLabel->geometry().bottom() <
		dlg.m_pFileList->geometry().top());
	QVERIFY(dlg.m_pFileList->geometry().bottom() <
		dlg.m_pDeleteButton->geometry().top());

	// The button follows the checks
	dlg.m_pFileList->item(1)->setCheckState(Qt::Checked);
	QVERIFY(dlg.m_pDeleteButton->isEnabled());
	dlg.m_pFileList->item(1)->setCheckState(Qt::Unchecked);
	QVERIFY(!dlg.m_pDeleteButton->isEnabled());
	dlg.m_pFileList->item(1)->setCheckState(Qt::Checked);

	dlg.resize(700, 600);
	dlg.m_pDetailsButton->click();
	QCoreApplication::processEvents();
	QVERIFY(!dlg.m_pFileList->isVisible());
	QVERIFY(!dlg.m_pDeleteButton->isVisible());
	QCOMPARE(dlg.m_pDetailsButton->text(), QStringLiteral("Show Details..."));
	QCOMPARE(dlg.height(), nHeight);
	QCOMPARE(dlg.m_pFileList->item(1)->checkState(), Qt::Checked);

	dlg.m_pCloseButton->click();
	QVERIFY(!dlg.isVisible());
	for (const QString& sFile : slFiles)
		QVERIFY(QFile::exists(dir.filePath(sFile)));
}

/**
 * The title, and the text for one and for several files.
 */
void TestForms::loadErrorText()
{
	LoadErrorDlg dlgOne("/no/such/project", {"a1"});
	QCOMPARE(dlgOne.windowTitle(), QStringLiteral("Load Pages Error"));
	QCOMPARE(dlgOne.m_pTextLabel->text(), QStringLiteral("1 saved query page or "
		"call tree could not be restored. It was saved by an older version of "
		"KScope, is damaged, or cannot be read."));
	QVERIFY(!dlgOne.m_pIconLabel->pixmap().isNull());

	LoadErrorDlg dlgTwo("/no/such/project", {"a1", "b1"});
	QCOMPARE(dlgTwo.m_pTextLabel->text(), QStringLiteral("2 saved query pages "
		"or call trees could not be restored. They were saved by an older "
		"version of KScope, are damaged, or cannot be read."));
}

/**
 * Only the checked files are deleted, also one that is already gone. The
 * dialogue stays open.
 */
void TestForms::loadErrorDelete()
{
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	const QStringList slFiles{"a1", "b1", "c1"};
	for (const QString& sFile : slFiles)
		QVERIFY(createFile(dir.filePath(sFile)));

	LoadErrorDlg dlg(dir.path(), slFiles);
	const QString sText = dlg.m_pTextLabel->text();
	dlg.show();
	dlg.m_pDetailsButton->click();
	dlg.m_pFileList->item(0)->setCheckState(Qt::Checked);
	dlg.m_pFileList->item(2)->setCheckState(Qt::Checked);
	QVERIFY(QFile::remove(dir.filePath("c1")));
	dlg.m_pDeleteButton->click();

	QCOMPARE(rowTexts(dlg.m_pFileList), QStringList{"b1"});
	QVERIFY(!QFile::exists(dir.filePath("a1")));
	QVERIFY(QFile::exists(dir.filePath("b1")));
	QVERIFY(dlg.isVisible());
	QVERIFY(!dlg.m_pDeleteButton->isEnabled());
	QCOMPARE(dlg.m_pTextLabel->text(), sText);

	dlg.m_pFileList->item(0)->setCheckState(Qt::Checked);
	dlg.m_pDeleteButton->click();
	QCOMPARE(dlg.m_pFileList->count(), 0);
	QVERIFY(!QFile::exists(dir.filePath("b1")));
	QVERIFY(dlg.isVisible());
	QVERIFY(!dlg.m_pDeleteButton->isEnabled());
}

/**
 * A file that cannot be deleted has no checkbox and shows the reason, also if
 * this turns out only when it should be deleted.
 */
void TestForms::loadErrorBlocked()
{
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	QVERIFY(createFile(dir.filePath("cscope.proj")));
	QVERIFY(createFile(dir.filePath("dir1")));

	LoadErrorDlg dlg(dir.path(), {"cscope.proj", "dir1"});
	dlg.show();
	dlg.m_pDetailsButton->click();
	QCOMPARE(dlg.m_pFileList->item(0)->text(),
		QStringLiteral("cscope.proj (used by the project)"));
	QVERIFY(!hasCheckBox(dlg.m_pFileList->item(0)));

	// The system does not delete a directory as a file
	QListWidgetItem* pItem = dlg.m_pFileList->item(1);
	QVERIFY(hasCheckBox(pItem));
	pItem->setCheckState(Qt::Checked);
	QVERIFY(QFile::remove(dir.filePath("dir1")));
	QVERIFY(QDir(dir.path()).mkdir("dir1"));
	QTest::ignoreMessage(QtWarningMsg, QRegularExpression("cannot delete"));
	dlg.m_pDeleteButton->click();
	QCOMPARE(dlg.m_pFileList->count(), 2);
	QVERIFY(!hasCheckBox(pItem));
	QVERIFY2(QRegularExpression("^dir1 \\(.+\\)$").match(pItem->text())
		.hasMatch(), qPrintable(pItem->text()));
	QVERIFY(!pItem->text().contains("permissions problem"));
	QVERIFY(!dlg.m_pDeleteButton->isEnabled());

	// Permissions
	QVERIFY(createFile(dir.filePath("a1")));
	QVERIFY(createFile(dir.filePath("b1")));
	QVERIFY(QFile::setPermissions(dir.filePath("b1"), QFile::WriteOwner));
	if (QFileInfo(dir.filePath("b1")).isReadable())
		QSKIP("The user can read every file");

	LoadErrorDlg dlgPerm(dir.path(), {"a1", "b1"});
	QListWidgetItem* pAllowed = dlgPerm.m_pFileList->item(0);
	QVERIFY(hasCheckBox(pAllowed));
	QCOMPARE(dlgPerm.m_pFileList->item(1)->text(),
		QStringLiteral("b1 (permissions problem)"));
	QVERIFY(!hasCheckBox(dlgPerm.m_pFileList->item(1)));

	pAllowed->setCheckState(Qt::Checked);
	const QFile::Permissions perms = QFile::permissions(dir.path());
	QVERIFY(QFile::setPermissions(dir.path(),
		QFile::ReadOwner | QFile::ExeOwner));
	QTest::ignoreMessage(QtWarningMsg,
		QRegularExpression("not deleted, no permission"));
	dlgPerm.m_pDeleteButton->click();
	QVERIFY(QFile::setPermissions(dir.path(), perms));
	QCOMPARE(pAllowed->text(), QStringLiteral("a1 (permissions problem)"));
	QVERIFY(!hasCheckBox(pAllowed));
	QVERIFY(!dlgPerm.m_pDeleteButton->isEnabled());
	QVERIFY(QFile::exists(dir.filePath("a1")));
}

/**
 * Enter closes the dialogue and never deletes a file.
 */
void TestForms::loadErrorEnter()
{
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	QVERIFY(createFile(dir.filePath("a1")));

	LoadErrorDlg dlg(dir.path(), {"a1"});
	dlg.show();
	QTest::keyClick(dlg.focusWidget(), Qt::Key_Return);
	QVERIFY(!dlg.isVisible());

	dlg.show();
	dlg.m_pDetailsButton->click();
	dlg.m_pFileList->setFocus();
	dlg.m_pFileList->setCurrentRow(0);
	QTest::keyClick(dlg.m_pFileList, Qt::Key_Space);
	QCOMPARE(dlg.m_pFileList->item(0)->checkState(), Qt::Checked);
	QTest::keyClick(dlg.m_pFileList, Qt::Key_Return);
	QVERIFY(!dlg.isVisible());
	QVERIFY(QFile::exists(dir.filePath("a1")));
}

QTEST_MAIN(TestForms)
#include "tst_forms.moc"
