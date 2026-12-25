/*
 * tst_application: end-to-end Qt Test of the KScope main window on the sample
 * project (tests/tooldata/sample) with the real cscope, ctags and dot. Source lines
 * are compared with the sample files themselves.
 *
 * Each test works on its own copy of the sample. The configuration and the KF6
 * window state live in temporary XDG directories. The debug output of KScope is
 * printed on request only, for example with QT_LOGGING_RULES="kscope.*.debug=true".
 *
 * Copyright (C) 2026 Mikhail Terekhov
 */

#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QDockWidget>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileDialog>
#include <QFontDatabase>
#include <QFontDialog>
#include <QDialogButtonBox>
#include <QCompleter>
#include <QDesktopServices>
#include <QCloseEvent>
#include <QIcon>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QRadioButton>
#include <QScopeGuard>
#include <QSemaphore>
#include <QScrollBar>
#include <QSignalSpy>
#include <QSplitter>
#include <QStandardPaths>
#include <QStatusBar>
#include <QStyledItemDelegate>
#include <QTabBar>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextBrowser>
#include <QTimer>
#include <QToolButton>
#include <QTreeView>
#include <QTreeWidget>
#include <QtTest>
#include <KActionCollection>
#include <KConfig>
#include <KConfigGroup>
#include <kconfig_version.h>
#include <KLocalizedString>
#include <KSharedConfig>
#include <KTextEditor/Document>
#include <KTextEditor/View>
#include <KToolBar>
#include <KXMLGUIFactory>
#include <KSyntaxHighlighting/Theme>
#include <functional>
#include <memory>
#include <vector>

#include "app/historycombo.h"
#include "app/imageviewerdlg.h"
#include "app/kscope.h"
#include "app/loaderrordlg.h"
#include "app/progressdlg.h"
#include "app/urlrequester.h"
#include "app/welcomedlg.h"
#include "calltree/calltreedlg.h"
#include "calltree/calltreemanager.h"
#include "calltree/classtreedlg.h"
#include "calltree/graphedge.h"
#include "calltree/graphnode.h"
#include "calltree/graphprefdlg.h"
#include "calltree/graphwidget.h"
#include "calltree/treewidget.h"
#include "config/kscopeconfig.h"
#include "config/preferencesdlg.h"
#include "config/preffont.h"
#include "config/preffrontend.h"
#include "config/prefopt.h"
#include "editor/bookmarksdlg.h"
#include "editor/ctagslist.h"
#include "editor/editorpage.h"
#include "editor/editortabs.h"
#include "editor/imagepage.h"
#include "editor/markdownpreview.h"
#include "frontends/basetool.h"
#include "frontends/classindex.h"
#include "frontends/classquery.h"
#include "frontends/cscopetool.h"
#include "frontends/ctagstool.h"
#include "frontends/dottool.h"
#include "make/findbar.h"
#include "make/makedlg.h"
#include "project/dirscanner.h"
#include "project/filelist.h"
#include "project/filequestiondlg.h"
#include "project/fileview.h"
#include "project/missingfilesdlg.h"
#include "project/newprojectdlg.h"
#include "project/openprojectdlg.h"
#include "project/project.h"
#include "project/projectfilesdlg.h"
#include "project/projectmanager.h"
#include "project/scanprogressdlg.h"
#include "project/updatedirdlg.h"
#include "query/cscopemsgdlg.h"
#include "query/filterbutton.h"
#include "query/querypage.h"
#include "query/queryresultsmenu.h"
#include "query/queryview.h"
#include "query/queryviewdlg.h"
#include "query/querywidget.h"
#include "query/searchresultsdlg.h"
#include "query/symboldlg.h"
#include "themepage.h"

#ifndef KSCOPE_SOURCE_DIR
#error "KSCOPE_SOURCE_DIR must be defined by the build"
#endif

namespace {

const QString s_sSourceDir = QStringLiteral(KSCOPE_SOURCE_DIR);

/** Time limit for a database build or a query, in milliseconds. */
const int TIMEOUT = 20000;

/** The sources of the sample project, relative to its root. */
const QStringList s_slSources = {"include/config.h", "include/shapes.h",
	"include/util.h", "src/main.c", "src/shapes.c", "src/util/broken.c",
	"src/util/log.c", "src/util/strutil.c"};

/** One query record: function, file relative to the root, line and text. */
typedef QStringList Record;

/**
 * @param	sPath	The path of a text file
 * @return	The contents of the file, empty if it cannot be read
 */
QString readFile(const QString& sPath)
{
	QFile file(sPath);

	if (!file.open(QIODevice::ReadOnly))
		return QString();

	return QString::fromUtf8(file.readAll());
}

/**
 * Writes a configuration to disk (KConfig::sync() is deprecated in 6.33).
 * @param	conf	The configuration
 * @return	true if successful
 */
bool syncConfig(KConfig& conf)
{
#if KCONFIG_VERSION >= QT_VERSION_CHECK(6, 33, 0)
	return conf.syncNow();
#else
	return conf.sync();
#endif
}

/**
 * Prints the version line of a tool.
 * @param	sPath	The program
 * @param	sArg	The option that prints the version
 */
void printVersion(const QString& sPath, const QString& sArg)
{
	QProcess proc;

	proc.setProcessChannelMode(QProcess::MergedChannels);
	proc.start(sPath, {sArg});
	proc.waitForFinished(5000);
	qInfo("%s: %s", qPrintable(sPath),
		proc.readAll().split('\n').constFirst().constData());
}

/**
 * Waits for a modal dialogue and then works with it. The function must close
 * the dialogue; if it does not (a failed check, for example) the dialogue is
 * rejected, so that no test hangs.
 * @param	pContext	An object living as long as the calling test function
 * @param	fn			Called with the dialogue, inside its event loop
 */
template<class Dialog, class Function>
void onDialog(QObject* pContext, Function fn)
{
	const int MAX_TRIES = 1500;
	QTimer* pTimer = new QTimer(pContext);
	auto pTries = std::make_shared<int>(0);

	pTimer->setInterval(10);
	QObject::connect(pTimer, &QTimer::timeout, pTimer,
		[pTimer, pTries, fn]() {
		QPointer<Dialog> pDlg = qobject_cast<Dialog*>(
			QApplication::activeModalWidget());
		if (pDlg == nullptr) {
			if (++*pTries < MAX_TRIES)
				return;

			QTest::qFail("the expected dialogue did not appear", __FILE__,
				__LINE__);
		}

		pTimer->stop();
		pTimer->deleteLater();
		if (pDlg == nullptr)
			return;

		fn(pDlg.data());
		if (pDlg != nullptr && pDlg->isVisible()) {
			QTest::qFail("the dialogue was left open", __FILE__, __LINE__);
			static_cast<QDialog*>(pDlg.data())->reject();
		}
	});
	pTimer->start();
}

/**
 * Closes modal windows that should not appear, so that a test fails instead of
 * waiting for them.
 */
class ModalGuard : public QTimer
{
public:
	ModalGuard()
	{
		callOnTimeout([this]() {
			if (QWidget* pWidget = QApplication::activeModalWidget()) {
				m_slSeen << QString::fromLatin1(
					pWidget->metaObject()->className());
				pWidget->close();
			}
		});
		start(20);
	}

	/** The classes of the windows that were closed. */
	QStringList m_slSeen;
};

/**
 * Answers the next message box by clicking one of its buttons.
 * @param	pContext	An object living as long as the calling test function
 * @param	button		The standard button to click
 * @param	pText		Receives the text of the message box
 */
void answerMessageBox(QObject* pContext, QMessageBox::StandardButton button,
	QString* pText)
{
	onDialog<QMessageBox>(pContext, [button, pText](QMessageBox* pBox) {
		*pText = pBox->text();
		pBox->button(button)->click();
	});
}

/**
 * As answerMessageBox(), for a question about a list of files (FileQuestionDlg).
 * @param	pContext	An object living as long as the calling test function
 * @param	button		QMessageBox::Yes or QMessageBox::No
 * @param	pText		Receives the question
 * @param	pDetails	Receives the files
 */
void answerFileQuestion(QObject* pContext, QMessageBox::StandardButton button,
	QString* pText, QString* pDetails)
{
	onDialog<FileQuestionDlg>(pContext, [=](FileQuestionDlg* pDlg) {
		*pText = pDlg->m_pTextLabel->text();
		*pDetails = pDlg->m_pFilesText->toPlainText();
		(button == QMessageBox::Yes ? pDlg->m_pYesButton :
			pDlg->m_pNoButton)->click();
	});
}

/**
 * Closes the next dialogue on saved pages that were not restored. The project waits
 * for it, so this must be called before the project is opened.
 * @param	pContext	An object living as long as the calling test function
 * @param	pText		Receives the text of the dialogue
 * @param	pFiles		Receives the rows of its list
 * @param	pCheckable	Receives the number of rows that can be checked
 */
void closeLoadError(QObject* pContext, QString* pText, QStringList* pFiles,
	int* pCheckable)
{
	onDialog<LoadErrorDlg>(pContext, [=](LoadErrorDlg* pDlg) {
		*pCheckable = 0;
		for (int i = 0; i < pDlg->m_pFileList->count(); i++) {
			const QListWidgetItem* pItem = pDlg->m_pFileList->item(i);
			*pFiles << pItem->text();
			if (pItem->data(Qt::CheckStateRole).isValid())
				(*pCheckable)++;
		}

		*pText = pDlg->m_pTextLabel->text();
		pDlg->m_pCloseButton->click();
	});
}

/**
 * @param	pDlg	A window with missing or new files
 * @return	Its visible buttons for files: "", "remove", "add" or "remove add"
 */
QString fileButtons(const MissingFilesDlg* pDlg)
{
	QStringList slButtons;

	if (pDlg->m_pRemoveButton->isVisibleTo(pDlg))
		slButtons << QStringLiteral("remove");
	if (pDlg->m_pAddButton->isVisibleTo(pDlg))
		slButtons << QStringLiteral("add");

	return slButtons.join(' ');
}

/**
 * Closes the next window with the result of the project check, without changes. The
 * project waits for it, so this must be called before the project is opened.
 * @param	pContext	An object living as long as the calling test function
 * @param	pText		If not null, receives the text of the window
 * @param	pButtons	If not null, receives its buttons (@see fileButtons())
 */
void closeFileCheck(QObject* pContext, QString* pText = nullptr,
	QString* pButtons = nullptr)
{
	onDialog<MissingFilesDlg>(pContext, [=](MissingFilesDlg* pDlg) {
		QCOMPARE(pDlg->windowTitle(),
			QStringLiteral("New or Missing Files Found"));
		if (pText != nullptr)
			*pText = pDlg->m_pFilesText->toPlainText();
		if (pButtons != nullptr)
			*pButtons = fileButtons(pDlg);
		pDlg->m_pCloseButton->click();
	});
}

/** Holds the thread of a scanner (see holdScanner()). */
QSemaphore s_semScanner;

/** The message handler before holdScanner() was installed. */
QtMessageHandler s_oldHandler = nullptr;

/**
 * A message handler that holds the thread of a scanner at each of its messages,
 * until s_semScanner is released.
 */
void holdScanner(QtMsgType type, const QMessageLogContext& context,
	const QString& sMsg)
{
	if (qstrcmp(context.category, "kscope.project.scan") == 0 &&
		!QThread::isMainThread()) {
		s_semScanner.acquire();
	}

	s_oldHandler(type, context, sMsg);
}

/**
 * @param	pDlg	The Project Files dialogue
 * @return	The files in its list, sorted
 */
QStringList shownFiles(const ProjectFilesDlg* pDlg)
{
	QStringList slFiles;

	for (int i = 0; i < pDlg->m_pFileList->topLevelItemCount(); i++)
		slFiles << pDlg->m_pFileList->topLevelItem(i)->text(0);

	slFiles.sort();
	return slFiles;
}

/**
 * Creates an empty file and the directories above it.
 * @param	sPath	The path of the file
 * @return	true if successful
 */
bool createFile(const QString& sPath)
{
	QFile file(sPath);

	return QDir().mkpath(QFileInfo(sPath).absolutePath()) &&
		file.open(QIODevice::WriteOnly);
}

/**
 * Writes a text file.
 * @param	sPath	The path of the file
 * @param	szText	The text
 * @return	true if successful
 */
bool writeText(const QString& sPath, const char* szText)
{
	QFile file(sPath);

	return file.open(QIODevice::WriteOnly) && file.write(szText) > 0;
}

/**
 * Writes a picture of 40 x 30 in the format given by the suffix.
 * @param	sPath	The path of the file
 * @return	true if successful
 */
bool saveImage(const QString& sPath)
{
	QImage image(40, 30, QImage::Format_RGB32);

	// Many colours, so that half of a PNG file does not hold the whole picture
	for (int y = 0; y < image.height(); y++) {
		for (int x = 0; x < image.width(); x++)
			image.setPixelColor(x, y, QColor(x * 6, y * 8, (x * y) % 256));
	}

	return image.save(sPath);
}

/**
 * Selects a path in the next file dialogue.
 * @param	pContext	An object living as long as the calling test function
 * @param	sPath		The file or directory to select
 * @param	pStart		If not null, receives the initial directory
 */
void chooseFile(QObject* pContext, const QString& sPath,
	QString* pStart = nullptr)
{
	onDialog<QFileDialog>(pContext, [sPath, pStart](QFileDialog* pDlg) {
		if (pStart != nullptr)
			*pStart = pDlg->directory().absolutePath();

		// The name field completes a typed name in the directory of the
		// dialogue: a file with the same name there, such as a cscope.out in
		// the home directory, would be selected, too
		pDlg->setDirectory(QFileInfo(sPath).absolutePath());

		// selectFile() leaves the name alone while it has the focus. A file
		// selected in the list, such as the old name in Save As, would win
		// over the name
		for (const char* szView : {"listView", "treeView"}) {
			pDlg->findChild<QAbstractItemView*>(QLatin1String(szView))
				->clearSelection();
		}
		pDlg->findChild<QLineEdit*>(QStringLiteral("fileNameEdit"))
			->setText(sPath);
		QCOMPARE(pDlg->selectedFiles(), QStringList{sPath});
		static_cast<QDialog*>(pDlg)->accept();
	});
}

/**
 * @param	pMenu	A menu
 * @param	bEnabled	true to leave out the disabled entries
 * @return	The texts of the entries without mnemonics and separators
 */
QStringList menuTexts(const QMenu* pMenu, bool bEnabled = false)
{
	QStringList slTexts;

	for (const QAction* pAction : pMenu->actions()) {
		if (!pAction->isSeparator() && (!bEnabled || pAction->isEnabled()))
			slTexts << pAction->text().remove('&');
	}

	return slTexts;
}

/**
 * Chooses an entry of an open menu by its text.
 * @param	pMenu	The menu
 * @param	sText	The text of the entry, without mnemonics
 * @return	true if the entry exists and is enabled
 */
bool chooseEntry(QMenu* pMenu, const QString& sText)
{
	for (QAction* pAction : pMenu->actions()) {
		if (pAction->text().remove('&') != sText)
			continue;

		pMenu->close();
		if (!pAction->isEnabled())
			return false;

		pAction->trigger();
		return true;
	}

	return false;
}

/**
 * KDE adds shortcut markers to the titles ("Q&uery") some time after a window
 * was shown.
 * @param	pTabs	A tab widget
 * @param	nTab	The index of a tab
 * @return	The title of the tab without a shortcut marker
 */
QString tabTitle(const QTabWidget* pTabs, int nTab)
{
	return KLocalizedString::removeAcceleratorMarker(pTabs->tabText(nTab));
}

/**
 * @param	pTabs	A tab widget
 * @return	The texts of its tabs, in their order
 */
QStringList tabOrder(const QTabWidget* pTabs)
{
	QStringList slTexts;

	for (int i = 0; i < pTabs->count(); i++)
		slTexts << tabTitle(pTabs, i);

	return slTexts;
}

/**
 * Chooses an entry of the context menu of an editor tab.
 * @param	pTabs	The editor tabs
 * @param	nTab	The index of the tab
 * @param	szName	The object name of the action
 * @return	true if the action exists and is enabled
 */
bool tabAction(EditorTabs* pTabs, int nTab, const char* szName)
{
	QTabBar* pBar = pTabs->tabBar();

	emit pBar->customContextMenuRequested(pBar->tabRect(nTab).center());
	auto* pMenu = pTabs->findChild<QMenu*>(QStringLiteral("tab_menu"));
	if (pMenu == nullptr || !pMenu->isVisible())
		return false;

	pMenu->close();
	auto* pAction = pMenu->findChild<QAction*>(QLatin1String(szName));
	if (pAction == nullptr || !pAction->isEnabled())
		return false;

	pAction->trigger();
	return true;
}

/**
 * Fills in the next query dialogue and presses Enter.
 * @param	pContext	An object living as long as the calling test function
 * @param	sSymbol		The symbol to type
 */
void askQuery(QObject* pContext, const QString& sSymbol)
{
	onDialog<SymbolDlg>(pContext, [sSymbol](SymbolDlg* pDlg) {
		QTest::keyClicks(pDlg->m_pSymbolHC, sSymbol);
		QTest::keyClick(pDlg->m_pSymbolHC, Qt::Key_Return);
	});
}

/**
 * @param	pParent	A tree item
 * @return	Its children as "function line", in display order
 */
QStringList childTexts(const QTreeWidgetItem* pParent)
{
	QStringList slTexts;

	for (int i = 0; i < pParent->childCount(); i++) {
		slTexts << pParent->child(i)->text(0) + ' ' +
			pParent->child(i)->text(2);
	}

	return slTexts;
}

/**
 * Expands an item of a call tree and waits for its query.
 * @param	pItem	The item
 * @return	The children (@see childTexts())
 */
QStringList expandNode(QTreeWidgetItem* pItem)
{
	QTreeWidget* pTree = pItem->treeWidget();

	// The tree is disabled while it runs a query
	pTree->expandItem(pItem);
	if (!QTest::qWaitFor([pTree]() { return pTree->isEnabled(); }, TIMEOUT))
		return {QStringLiteral("timeout")};

	return childTexts(pItem);
}

/**
 * Chooses an entry of a graph menu after a right-click.
 * @param	pGraph		The graph
 * @param	ptScene		The position to click, in scene coordinates
 * @param	szMenu		The object name of the menu that should open
 * @param	szAction	The object name of the entry
 * @return	true if successful
 */
bool graphMenu(GraphWidget* pGraph, const QPointF& ptScene, const char* szMenu,
	const char* szAction)
{
	QMenu* pMenu = pGraph->findChild<QMenu*>(QLatin1String(szMenu));

	pGraph->ensureVisible(QRectF(ptScene, QSizeF(1, 1)));
	QTest::mouseClick(pGraph->viewport(), Qt::RightButton, {},
		pGraph->mapFromScene(ptScene));
	if (!QTest::qWaitFor([pMenu]() { return pMenu->isVisible(); }))
		return false;

	QAction* pAction = pMenu->findChild<QAction*>(QLatin1String(szAction));
	pMenu->close();
	if (pAction == nullptr)
		return false;

	pAction->trigger();
	return true;
}

/**
 * Chooses an entry of a node's menu.
 * @param	pGraph		The graph
 * @param	sFunc		The function
 * @param	szAction	The object name of the entry
 * @param	szMenu		The object name of the menu
 * @return	true if successful
 */
bool nodeMenu(GraphWidget* pGraph, const QString& sFunc, const char* szAction,
	const char* szMenu = "graphNodeMenu")
{
	GraphNode* pNode = pGraph->getNodes().value(sFunc);

	return pNode != nullptr &&
		graphMenu(pGraph, pNode->rect().center(), szMenu, szAction);
}

/**
 * As nodeMenu(), then waits until the graph was drawn again.
 */
bool nodeMenuDraw(GraphWidget* pGraph, const QString& sFunc,
	const char* szAction, const char* szMenu = "graphNodeMenu")
{
	QSignalSpy spy(pGraph, &GraphWidget::drawn);

	return nodeMenu(pGraph, sFunc, szAction, szMenu) &&
		(spy.count() > 0 || spy.wait(TIMEOUT));
}

/**
 * @param	pGraph	A graph
 * @return	Its edges as "caller callee line", sorted
 */
QStringList graphEdges(const GraphWidget* pGraph)
{
	QStringList slEdges;

	for (GraphNode* pNode : pGraph->getNodes()) {
		const auto& dictEdges = pNode->getOutEdges();
		for (auto itr = dictEdges.constBegin(); itr != dictEdges.constEnd();
			++itr) {
			slEdges << QStringLiteral("%1 %2 %3").arg(pNode->getFunc(),
				itr.key()).arg((*itr)->getLine());
		}
	}

	slEdges.sort();
	return slEdges;
}

/**
 * @param	pList	A list
 * @return	The texts of its visible columns that do not fit, as "column: text"
 */
QStringList cutTexts(QTreeWidget* pList)
{
	QStringList slCut;

	for (QTreeWidgetItemIterator itr(pList); *itr != nullptr; ++itr) {
		for (int i = 0; i < pList->columnCount(); i++) {
			const QModelIndex index = pList->indexFromItem(*itr, i);
			const auto* pDelegate = qobject_cast<QStyledItemDelegate*>(
				pList->itemDelegateForIndex(index));

			// The painted text: query views shorten the stored file paths
			const QString sShown = pDelegate ? pDelegate->displayText(
				(*itr)->text(i), pList->locale()) : (*itr)->text(i);
			if (!pList->isColumnHidden(i) && pList->visualRect(index).width() <
				pList->fontMetrics().horizontalAdvance(sShown)) {
				slCut << QString::number(i) + QStringLiteral(": ") + sShown;
			}
		}
	}

	return slCut;
}

/**
 * Double-clicks a list entry: a press, a release and the double click.
 * @param	pView	The list or tree
 * @param	index	The entry
 */
void doubleClick(QAbstractItemView* pView, const QModelIndex& index)
{
	pView->scrollTo(index);
	const QPoint pt = pView->visualRect(index).center();

	QTest::mouseClick(pView->viewport(), Qt::LeftButton, {}, pt);
	QTest::mouseDClick(pView->viewport(), Qt::LeftButton, {}, pt);
}

/**
 * Double-clicks the first entry of a list with the given text.
 * @param	pList	The list
 * @param	sText	The text
 * @param	nCol	The column that holds the text
 * @return	true if there is such an entry
 */
bool doubleClickText(QTreeWidget* pList, const QString& sText, int nCol)
{
	const QList<QTreeWidgetItem*> listItems = pList->findItems(sText,
		Qt::MatchExactly, nCol);

	if (listItems.isEmpty())
		return false;

	// The first visible column, as a hidden one has no rectangle
	const int nFirst = pList->isColumnHidden(0) ? 1 : 0;
	doubleClick(pList, pList->indexFromItem(listItems.at(0), nFirst));
	return true;
}

/**
 * @param	pList	A tag list
 * @return	Its entries as "name line type", in display order
 */
QStringList tagTexts(CtagsList* pList)
{
	QStringList slTags;

	for (int i = 0; i < pList->getList()->topLevelItemCount(); i++) {
		const QTreeWidgetItem* pItem = pList->getList()->topLevelItem(i);
		slTags << QStringLiteral("%1 %2 %3").arg(pItem->text(0),
			pItem->text(1), pItem->text(2));
	}

	return slTags;
}

/**
 * Changes the Options page in Settings > Configure KScope and presses OK.
 * @param	pContext	An object living as long as the calling test function
 * @param	pAction		The action that opens the dialogue
 * @param	fn			Called with the page
 */
template<class Function>
void setOptions(QObject* pContext, QAction* pAction, Function fn)
{
	onDialog<PreferencesDlg>(pContext, [fn](PreferencesDlg* pDlg) {
		fn(pDlg->findChild<PrefOpt*>());
		pDlg->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)
			->click();
	});
	pAction->trigger();
}

/**
 * Writes a program that stores its arguments, one per line, in a file.
 * @param	sPath	The path of the program
 * @param	sOut	The path of the file that it writes
 * @return	true if successful
 */
bool createViewer(const QString& sPath, const QString& sOut)
{
	QFile file(sPath);

	if (!QDir().mkpath(QFileInfo(sPath).absolutePath()) ||
		!file.open(QIODevice::WriteOnly)) {
		return false;
	}

	// The file appears only when it is complete
	file.write(QStringLiteral("#!/bin/sh\nprintf '%s\\n' \"$@\" > '%1.tmp'\n"
		"mv '%1.tmp' '%1'\n").arg(sOut).toLocal8Bit());
	file.close();
	return file.setPermissions(QFile::ReadOwner | QFile::WriteOwner |
		QFile::ExeOwner);
}

/**
 * Receives the addresses that are passed to the desktop.
 */
class UrlReceiver : public QObject
{
	Q_OBJECT

public:
	QList<QUrl> m_listUrls;

public slots:
	void openUrl(const QUrl& url) { m_listUrls << url; }
};

/**
 * Passes a fixed list of files to Project::storeFileList().
 */
class ListSource : public FileListSource
{
public:
	explicit ListSource(const QStringList& slFiles) : m_slFiles(slFiles) {}

	bool firstItem(QString& sFile) override
	{
		m_nNext = 0;
		return nextItem(sFile);
	}

	bool nextItem(QString& sFile) override
	{
		if (m_nNext >= m_slFiles.size())
			return false;

		sFile = m_slFiles.at(m_nNext++);
		return true;
	}

private:
	QStringList m_slFiles;
	int m_nNext = 0;
};

/**
 * Closes the modal windows that appear while it runs, and records them: a message
 * box as its text, any other window as its class name.
 */
class ModalRecorder : public QTimer
{
public:
	ModalRecorder()
	{
		callOnTimeout([this]() {
			QWidget* pWidget = QApplication::activeModalWidget();
			if (pWidget == nullptr)
				return;

			if (auto* pBox = qobject_cast<QMessageBox*>(pWidget)) {
				m_slSeen << pBox->text();
			}
			else {
				m_slSeen << QString::fromLatin1(
					pWidget->metaObject()->className());
			}
			if (m_fnInspect)
				m_fnInspect(pWidget);
			pWidget->close();
		});
		start(10);
	}

	/** The recorded windows, in the order they appeared. */
	QStringList m_slSeen;

	/** Called (if set) with each window before it is closed. */
	std::function<void(QWidget*)> m_fnInspect;
};

/**
 * What the programmes page of a preferences dialogue shows about the tools.
 */
struct ToolMarks
{
	/** The current page. */
	int nPage = -1;

	/** For each tool (BaseTool::Kind): the tooltip of the red cross on its
		label, an empty string without the cross. */
	QStringList slTips;

	/** For each tool: the text of its field. */
	QStringList slFields;

	/** The text in red in the text area. */
	QString sRed;

	/**
	 * Reads the marks of a preferences dialogue.
	 * @param	pWidget	The dialogue
	 */
	void read(QWidget* pWidget)
	{
		auto* pDlg = qobject_cast<PreferencesDlg*>(pWidget);
		if (pDlg == nullptr)
			return;

		auto* pPage = pDlg->findChild<PrefFrontend*>();
		nPage = pDlg->currentPage();
		slTips.clear();
		slFields.clear();
		for (const QLabel* pLabel : {pPage->textLabel1, pPage->textLabel2,
			pPage->textLabel1_2}) {
			slTips << (pLabel->text().contains(QLatin1String("tool_failed.svg")) ?
				pLabel->toolTip() : QString());
		}
		for (const UrlRequester* pField : {pPage->m_pCscopeURL,
			pPage->m_pCtagsURL, pPage->m_pDotURL}) {
			slFields << pField->url();
		}

		sRed.clear();
		for (QTextBlock block = pPage->m_pScriptText->document()->begin();
			block.isValid(); block = block.next()) {
			for (auto itr = block.begin(); !itr.atEnd(); ++itr) {
				const QTextFragment fragment = itr.fragment();
				if (fragment.charFormat().foreground().color() ==
					QColor(Qt::red)) {
					sRed += fragment.text() + '\n';
				}
			}
		}
	}
};

/**
 * Saves another program path for a tool, as the preferences would, and restores
 * the old one when it ends.
 */
class ToolPath
{
public:
	ToolPath(BaseTool::Kind kind, const QString& sPath) :
		m_kind(kind), m_sOld(get(kind))
	{
		set(kind, sPath);
	}

	~ToolPath()
	{
		set(m_kind, m_sOld);
		BaseTool::setAvailable(m_kind, true);
	}

private:
	Q_DISABLE_COPY(ToolPath)

	/**
	 * @param	kind	The tool
	 * @return	Its saved program path
	 */
	static QString get(BaseTool::Kind kind)
	{
		switch (kind) {
		case BaseTool::Cscope:
			return Config().getCscopePath();
		case BaseTool::Ctags:
			return Config().getCtagsPath();
		case BaseTool::Dot:
			break;
		}

		return Config().getDotPath();
	}

	/**
	 * Saves the program path of a tool and gives it to the tool's class.
	 * @param	kind	The tool
	 * @param	sPath	The path
	 */
	static void set(BaseTool::Kind kind, const QString& sPath)
	{
		switch (kind) {
		case BaseTool::Cscope:
			Config().setCscopePath(sPath);
			CscopeTool::setProgramPath(sPath);
			break;
		case BaseTool::Ctags:
			Config().setCtagsPath(sPath);
			CtagsTool::setProgramPath(sPath);
			break;
		case BaseTool::Dot:
			Config().setDotPath(sPath);
			DotTool::setProgramPath(sPath);
			break;
		}

		Config().store();
	}

	/** The tool. */
	BaseTool::Kind m_kind;

	/** Its path before. */
	QString m_sOld;
};

/**
 * Makes a tool unavailable, as a failed check would, until it ends.
 */
class ToolOff
{
public:
	explicit ToolOff(BaseTool::Kind kind) : m_kind(kind)
	{
		BaseTool::setAvailable(kind, false);
	}

	~ToolOff() { BaseTool::setAvailable(m_kind, true); }

private:
	Q_DISABLE_COPY(ToolOff)

	/** The tool. */
	BaseTool::Kind m_kind;
};

/**
 * Writes a program that counts its runs, one line each in <name>.count, and then
 * runs another program.
 * @param	sDir	The directory of the program and its count
 * @param	sName	The file name
 * @param	sReal	The program that does the work
 * @return	The path of the program
 */
QString writeCounting(const QString& sDir, const QString& sName,
	const QString& sReal)
{
	const QString sPath = sDir + QLatin1Char('/') + sName;
	QFile file(sPath);

	if (!file.open(QIODevice::WriteOnly))
		return QString();
	file.write(QStringLiteral("#!/bin/sh\necho run >> '%1.count'\nexec '%2' \"$@\"\n")
		.arg(sPath, sReal).toLocal8Bit());
	file.close();
	file.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
	return sPath;
}

/**
 * @param	sProgram	A program written by writeCounting()
 * @return	The number of its runs
 */
int countedRuns(const QString& sProgram)
{
	QFile file(sProgram + QStringLiteral(".count"));

	if (!file.open(QIODevice::ReadOnly))
		return 0;
	return file.readAll().count('\n');
}

/**
 * @param	szTool	"Cscope", "Ctags" or "Dot"
 * @return	The message that an unavailable tool shows
 */
QString configureFirst(const char* szTool)
{
	return QStringLiteral("Configure %1 first: Settings > Configure KScope2 > "
		"Programmes.").arg(QLatin1String(szTool));
}

/**
 * @return	The number of call lists (QueryViewDlg) that are shown
 */
int shownCallLists()
{
	int nCount = 0;

	for (const QWidget* pWidget : QApplication::topLevelWidgets())
		nCount += qobject_cast<const QueryViewDlg*>(pWidget) != nullptr &&
			pWidget->isVisible();

	return nCount;
}

/**
 * A copy of the sample with a project in <root>/.cscope, and a main
 * window working on it.
 */
class Sandbox
{
public:
	~Sandbox() { delete m_pWindow; }

	bool copySample();
	bool copyMakefiles();
	bool create();
	bool createClasses();
	bool useSavedProject();
	bool openWindow();
	bool openProject();
	bool closeProject();
	bool waitBuilt();
	bool waitClasses();
	bool waitChecked();
	bool setProjectEntry(const char* szKey, const QString& sValue);
	bool query(uint nType, const QString& sText, bool bCase = true);
	bool waitQuery();
	bool openAt(const QString& sFile, uint nLine, uint nCol);
	QMenu* resultMenu(int nRow, int nCol);

	QString path(const QString& sFile) const { return m_sRoot + '/' + sFile; }
	QString root() const { return m_sRoot; }
	QString projDir() const { return path(QStringLiteral(".cscope")); }
	QStringList paths(const QStringList& slFiles) const;
	QStringList storedFiles() const;
	QStringList listedFiles() const;
	QString sourceLine(const QString& sFile, int nLine) const;
	KConfigGroup session();

	QAction* action(const char* szName) const
	{
		return m_pWindow->actionCollection()->action(QLatin1String(szName));
	}

	QueryWidget* queries() const { return m_pWindow->findChild<QueryWidget*>(); }
	QTabWidget* queryTabs() const { return queries()->m_pQueryTabs; }
	CscopeMsgDlg* messages() const
	{
		return m_pWindow->findChild<CscopeMsgDlg*>();
	}
	QString messageText() const
	{
		return messages()->m_pMsgText->toPlainText();
	}
	/** The window with missing files that cscope has reported. */
	MissingFilesDlg* missing() const
	{
		return m_pWindow->findChild<MissingFilesDlg*>();
	}
	EditorTabs* editors() const { return m_pWindow->findChild<EditorTabs*>(); }
	QueryView* view(int nTab) const
	{
		return queryTabs()->widget(nTab)->findChild<QueryView*>();
	}
	QueryView* currentView() const { return view(queryTabs()->currentIndex()); }
	int findTab(const QString& sCaption) const;
	QList<Record> records(const QueryView* pView) const;
	QString cursor() const;
	QStringList bookmarks() const;
	QWidget* editorFocus() const;
	QString positionText() const;
	QString tabText() const;
	QStringList treeRoots() const;
	QModelIndex treeIndex(const QString& sFile) const;
	bool activateInTree(const QString& sFile) const;
	bool treeAction(const QString& sFile, const char* szName) const;
	QList<CallTreeDlg*> callTrees() const;
	CallTreeDlg* callTree(QObject* pContext, const QString& sFunc);
	MakeDlg* makeWindow();

	/** The main window. */
	KScope* m_pWindow = nullptr;

private:
	QTemporaryDir m_dir;
	QString m_sRoot;
	std::unique_ptr<KConfig> m_pProjConf;

	bool createProject(const QStringList& slFiles);
};

/**
 * Copies the sample, without a project.
 * @return	true if successful
 */
bool Sandbox::copySample()
{
	const QString sSample = s_sSourceDir +
		QStringLiteral("/tests/tooldata/sample/");

	m_sRoot = QDir(m_dir.path()).canonicalPath() + QStringLiteral("/root");
	for (const QString& sFile : s_slSources) {
		if (!QDir().mkpath(QFileInfo(path(sFile)).absolutePath()) ||
			!QFile::copy(sSample + sFile, path(sFile))) {
			return false;
		}
	}

	return true;
}

/**
 * Copies the makefiles of the sample, which are no part of the project.
 * @return	true if successful
 */
bool Sandbox::copyMakefiles()
{
	const QString sSample = s_sSourceDir +
		QStringLiteral("/tests/tooldata/sample/");

	for (const char* szFile : {"Makefile", "src/util/Makefile"}) {
		const QString sFile = QLatin1String(szFile);
		if (!QFile::copy(sSample + sFile, path(sFile)))
			return false;
	}

	return true;
}

/**
 * Shows the Make window with Ctrl+M.
 * @return	The window, nullptr if it did not open
 */
MakeDlg* Sandbox::makeWindow()
{
	m_pWindow->activateWindow();
	if (!QTest::qWaitForWindowActive(m_pWindow))
		return nullptr;

	QTest::keyClick(m_pWindow, Qt::Key_M, Qt::ControlModifier);
	for (QWidget* pWidget : QApplication::topLevelWidgets()) {
		auto* pDlg = qobject_cast<MakeDlg*>(pWidget);
		if (pDlg != nullptr && pDlg->isVisible())
			return QTest::qWaitForWindowExposed(pDlg) ? pDlg : nullptr;
	}

	return nullptr;
}

/**
 * @param	slFiles	Files of the sample, relative to the root
 * @return	Their absolute paths
 */
QStringList Sandbox::paths(const QStringList& slFiles) const
{
	QStringList slPaths;

	for (const QString& sFile : slFiles)
		slPaths << path(sFile);

	return slPaths;
}

/**
 * @return	The lines of cscope.files, sorted
 */
QStringList Sandbox::storedFiles() const
{
	QStringList slFiles = readFile(projDir() + QStringLiteral("/cscope.files"))
		.split('\n', Qt::SkipEmptyParts);

	slFiles.sort();
	return slFiles;
}

/**
 * @return	The Path column of the project file list, sorted
 */
QStringList Sandbox::listedFiles() const
{
	const QTreeWidget* pList = m_pWindow->findChild<FileList*>()->getList();
	QStringList slFiles;

	for (int i = 0; i < pList->topLevelItemCount(); i++)
		slFiles << pList->topLevelItem(i)->text(2);

	slFiles.sort();
	return slFiles;
}

/**
 * Copies the sample and creates the project with all its files.
 * @return	true if successful
 */
bool Sandbox::create()
{
	return copySample() && createProject(s_slSources);
}

/**
 * Copies the C++ classes of tests/tooldata/classes instead of the sample, and
 * creates a project with them.
 * @return	true if successful
 */
bool Sandbox::createClasses()
{
	const QStringList slFiles = {"using.cpp", "zoo.cpp", "zoo.h"};

	m_sRoot = QDir(m_dir.path()).canonicalPath() + QStringLiteral("/root");
	if (!QDir().mkpath(m_sRoot))
		return false;

	for (const QString& sFile : slFiles) {
		if (!QFile::copy(s_sSourceDir + QStringLiteral("/tests/tooldata/classes/") +
			sFile, path(sFile))) {
			return false;
		}
	}

	return createProject(slFiles);
}

/**
 * Creates the project with files that exist.
 * @param	slFiles	The files, relative to the root
 * @return	true if successful
 */
bool Sandbox::createProject(const QStringList& slFiles)
{
	ProjectManager mgr;
	ProjectBase::Options opt;
	QString sProjDir, sError;

	ProjectBase::getDefOptions(opt);
	opt.sSrcRootPath = m_sRoot;
	if (!mgr.create(QStringLiteral("sample"), projDir(), opt, sProjDir,
		&sError) || !mgr.open(sProjDir, &sError)) {
		qWarning("cannot create the project: %s", qPrintable(sError));
		return false;
	}

	ListSource source(paths(slFiles));
	const bool bStored = mgr.curProject()->storeFileList(&source);
	mgr.close();
	return bStored;
}

/**
 * Replaces the project by the one that KScope 1.6.2 saved for the sample, with
 * its session (tests/fixtures/saved-1.6).
 * @return	true if successful
 */
bool Sandbox::useSavedProject()
{
	const QDir dirSaved(s_sSourceDir +
		QStringLiteral("/tests/fixtures/saved-1.6"));
	const QStringList slFiles = dirSaved.entryList(QDir::Files);

	if (!QDir(projDir()).removeRecursively() || !QDir().mkpath(projDir()))
		return false;

	for (const QString& sFile : slFiles) {
		QFile file(projDir() + '/' + sFile);
		if (!file.open(QIODevice::WriteOnly))
			return false;

		file.write(readFile(dirSaved.filePath(sFile)).replace(
			QLatin1String("$SAMPLE"), m_sRoot).toUtf8());
	}

	return !slFiles.isEmpty();
}

/**
 * Replaces the main window by a new one and waits for the Cscope check.
 * @return	true if successful
 */
bool Sandbox::openWindow()
{
	delete m_pWindow;
	m_pWindow = new KScope();
	m_pWindow->resize(1280, 900);
	m_pWindow->show();
	if (!QTest::qWaitForWindowExposed(m_pWindow))
		return false;

	m_pWindow->verifyCscope();
	return QTest::qWaitFor([this]() {
		return m_pWindow->statusBar()->currentMessage().endsWith(
			QLatin1String("installation...Done"));
	}, TIMEOUT);
}

/**
 * Opens the project and waits until its database is up to date.
 * @return	true if successful
 */
bool Sandbox::openProject()
{
	m_pWindow->openProject(projDir());
	return waitBuilt();
}

/**
 * Closes the project with Project > Close Project.
 * @return	true if no project is open afterwards
 */
bool Sandbox::closeProject()
{
	action("project_close")->trigger();
	return !action("project_close")->isEnabled();
}

/**
 * Waits for the end of a database build. The first build shows a progress
 * dialogue, which is deleted at the end; later ones report in the status bar.
 * @return	true if the build ended in time
 */
bool Sandbox::waitBuilt()
{
	const bool bFirst = m_pWindow->findChild<ProgressDlg*>() != nullptr;

	return QTest::qWaitFor([this, bFirst]() {
		if (bFirst) {
			return m_pWindow->findChild<ProgressDlg*>() == nullptr &&
				QFile::exists(projDir() + QStringLiteral("/cscope.out"));
		}

		return m_pWindow->statusBar()->currentMessage().endsWith(
			QLatin1String("database...Done!"));
	}, TIMEOUT);
}

/**
 * Waits for the end of the first build of the class data.
 * @return	true if there is class data and no unfinished file
 */
bool Sandbox::waitClasses()
{
	const QString sFile = ClassIndex::filePath(projDir());

	return QTest::qWaitFor([&sFile]() {
		return QFile::exists(sFile) && !QFile::exists(sFile + ".new");
	}, TIMEOUT);
}

/**
 * Waits for the end of the comparison of the file list with a directory. The
 * scanner is a child of the window only while it runs.
 * @return	true if no comparison runs
 */
bool Sandbox::waitChecked()
{
	return QTest::qWaitFor([this]() {
		return m_pWindow->findChild<DirScanner*>(QString(),
			Qt::FindDirectChildrenOnly) == nullptr;
	}, TIMEOUT);
}

/**
 * Changes an entry of the closed project.
 * @param	szKey	The key in the group "Project" of cscope.proj
 * @param	sValue	The new value
 * @return	true if successful
 */
bool Sandbox::setProjectEntry(const char* szKey, const QString& sValue)
{
	KConfig conf(projDir() + QStringLiteral("/cscope.proj"),
		KConfig::SimpleConfig);

	conf.group(QStringLiteral("Project")).writeEntry(szKey, sValue);
	return syncConfig(conf);
}

/**
 * Runs a query in the query window and waits for its end.
 * @param	nType	The query type
 * @param	sText	The query text
 * @param	bCase	true for a case-sensitive query
 * @return	true if the query ended in time
 */
bool Sandbox::query(uint nType, const QString& sText, bool bCase)
{
	queries()->initQuery(nType, sText, bCase);
	return waitQuery();
}

/**
 * Waits for the end of the query on the current page.
 * @return	true if the query ended in time
 */
bool Sandbox::waitQuery()
{
	// A single result opens an editor, but keeps the query page current
	auto* pPage = qobject_cast<QueryPage*>(queryTabs()->currentWidget());
	if (pPage == nullptr)
		return false;

	return QTest::qWaitFor([pPage]() {
		return !pPage->isRunning() &&
			pPage->findChild<QueryView*>()->topLevelItemCount() > 0;
	}, TIMEOUT);
}

/**
 * Opens a file from the file list and places the cursor.
 * @param	sFile	A file of the sample, relative to the root
 * @param	nLine	The line, starting at 1
 * @param	nCol	The column, starting at 1
 * @return	true if successful
 */
bool Sandbox::openAt(const QString& sFile, uint nLine, uint nCol)
{
	emit m_pWindow->findChild<FileList*>()->fileRequested(path(sFile), 0);
	EditorPage* pPage = editors()->findEditorPage(path(sFile));
	if (pPage == nullptr || !QTest::qWaitFor([pPage]() {
		return pPage->getDocument()->lines() > 5;
	})) {
		return false;
	}

	return pPage->setCursorPos(nLine, nCol);
}

/**
 * Right-clicks a cell of the current query page.
 * @param	nRow	The row
 * @param	nCol	The column
 * @return	The context menu, which is open
 */
QMenu* Sandbox::resultMenu(int nRow, int nCol)
{
	QueryView* pView = currentView();
	const QRect rect = pView->visualRect(pView->model()->index(nRow, nCol));

	emit pView->customContextMenuRequested(rect.topLeft() + QPoint(2, 2));
	return pView->findChild<QueryResultsMenu*>();
}

/**
 * @param	sFile	A file of the sample, relative to the root
 * @param	nLine	A line number, starting at 1
 * @return	The line without white space at its ends
 */
QString Sandbox::sourceLine(const QString& sFile, int nLine) const
{
	return readFile(path(sFile)).split('\n').value(nLine - 1).trimmed();
}

/**
 * @return	The [Session] group of cscope.proj, read again from disk
 */
KConfigGroup Sandbox::session()
{
	m_pProjConf = std::make_unique<KConfig>(projDir() +
		QStringLiteral("/cscope.proj"), KConfig::SimpleConfig);
	return m_pProjConf->group(QStringLiteral("Session"));
}

/**
 * @param	sCaption	A full page caption
 * @return	The index of the query page with this caption, -1 if none
 */
int Sandbox::findTab(const QString& sCaption) const
{
	for (int i = 0; i < queryTabs()->count(); i++) {
		if (tabTitle(queryTabs(), i) == sCaption)
			return i;
	}

	return -1;
}

/**
 * @param	pView	A list of query results
 * @return	The records in display order, with paths relative to the root
 */
QList<Record> Sandbox::records(const QueryView* pView) const
{
	QList<Record> listRecords;

	for (int i = 0; i < pView->topLevelItemCount(); i++) {
		const QTreeWidgetItem* pItem = pView->topLevelItem(i);
		QString sFile = pItem->text(1);

		if (sFile.startsWith(m_sRoot + '/'))
			sFile.remove(0, m_sRoot.size() + 1);

		listRecords << Record{pItem->text(0), sFile, pItem->text(2),
			pItem->text(3)};
	}

	return listRecords;
}

/**
 * @return	The position in the current editor as "file:line:column", with the
 *			path relative to the root; empty if no editor is open
 */
QString Sandbox::cursor() const
{
	EditorPage* pPage = editors()->getCurrentPage();
	uint nLine = 0, nCol = 0;

	if (pPage == nullptr || !pPage->getCursorPos(nLine, nCol))
		return QString();

	return QStringLiteral("%1:%2:%3").arg(
		pPage->getFilePath().mid(m_sRoot.size() + 1)).arg(nLine).arg(nCol);
}

/**
 * @return	The bookmarks of all editors as "path:line:column", as a project file
 *			stores them (full path, lines from 0), sorted
 */
QStringList Sandbox::bookmarks() const
{
	FileLocationList fllMarks;
	QStringList slMarks;

	editors()->getBookmarks(fllMarks);
	for (const FileLocation* pLoc : std::as_const(fllMarks)) {
		slMarks << QStringLiteral("%1:%2:%3").arg(pLoc->m_sPath)
			.arg(pLoc->m_nLine).arg(pLoc->m_nCol);
	}
	qDeleteAll(fllMarks);
	slMarks.sort();
	return slMarks;
}

/**
 * Moves the focus to the current editor.
 * @return	The widget that gets the keys
 */
QWidget* Sandbox::editorFocus() const
{
	QWidget* pWidget = editors()->getCurrentPage()->getView()->focusProxy();

	m_pWindow->activateWindow();
	pWidget->setFocus();
	return QTest::qWaitFor([pWidget]() { return pWidget->hasFocus(); }) ?
		pWidget : nullptr;
}

/**
 * @return	The cursor position shown in the status bar
 */
QString Sandbox::positionText() const
{
	for (const QLabel* pLabel :
		m_pWindow->statusBar()->findChildren<QLabel*>()) {
		if (pLabel->text().contains(QLatin1String("Line:")))
			return pLabel->text();
	}

	return QString();
}

/**
 * @return	The caption of the current editor tab
 */
QString Sandbox::tabText() const
{
	return tabTitle(editors(), editors()->currentIndex());
}

/**
 * @return	The names of the top-level nodes of the file tree
 */
QStringList Sandbox::treeRoots() const
{
	const auto* pTree = m_pWindow->findChild<QTreeView*>(
		QStringLiteral("m_pFileTree"));
	const QAbstractItemModel* pModel = pTree->model();
	QStringList slNames;

	for (int i = 0; i < pModel->rowCount(pTree->rootIndex()); i++)
		slNames << pModel->index(i, 0, pTree->rootIndex()).data().toString();

	return slNames;
}

/**
 * Shows the file tree and opens the directories that lead to a file.
 * @param	sFile	The path of the file, relative to the root
 * @return	The index of the file in the tree, invalid if it does not appear
 */
QModelIndex Sandbox::treeIndex(const QString& sFile) const
{
	auto* pFiles = m_pWindow->findChild<FileView*>();
	QTreeView* pTree = pFiles->m_pFileTree;
	const QAbstractItemModel* pModel = pTree->model();
	const QStringList slNames = (QFileInfo(m_sRoot).fileName() + '/' + sFile)
		.split('/');
	QPersistentModelIndex index = pTree->rootIndex();

	pFiles->m_pTabWidget->setCurrentWidget(pFiles->m_pFileTreePage);
	for (const QString& sName : slNames) {
		const QPersistentModelIndex parent = index;
		if (parent != pTree->rootIndex())
			pTree->expand(parent);

		if (!QTest::qWaitFor([&]() {
			for (int i = 0; i < pModel->rowCount(parent); i++) {
				index = pModel->index(i, 0, parent);
				if (index.data().toString() == sName)
					return true;
			}
			return false;
		})) {
			qWarning("not in the file tree: %s", qPrintable(sName));
			return QModelIndex();
		}
	}

	return index;
}

/**
 * Double-clicks a file in the file tree.
 * @param	sFile	The path of the file, relative to the root
 * @return	true if the file is in the tree
 */
bool Sandbox::activateInTree(const QString& sFile) const
{
	const QModelIndex index = treeIndex(sFile);

	if (!index.isValid())
		return false;

	doubleClick(m_pWindow->findChild<FileView*>()->m_pFileTree, index);
	return true;
}

/**
 * Chooses an entry of the context menu of the file tree.
 * @param	sFile	The path of the clicked file, relative to the root
 * @param	szName	The object name of the action
 * @return	true if the file is in the tree and the entry is shown and enabled
 */
bool Sandbox::treeAction(const QString& sFile, const char* szName) const
{
	const QModelIndex index = treeIndex(sFile);
	auto* pView = m_pWindow->findChild<FileView*>();
	QTreeView* pTree = pView->m_pFileTree;

	if (!index.isValid())
		return false;

	pTree->scrollTo(index);
	emit pTree->customContextMenuRequested(pTree->visualRect(index).center());
	auto* pMenu = pView->findChild<QMenu*>(QStringLiteral("tree_menu"));
	if (pMenu == nullptr || !pMenu->isVisible())
		return false;

	pMenu->close();
	auto* pAction = pMenu->findChild<QAction*>(QLatin1String(szName));
	if (pAction == nullptr || !pAction->isVisible() || !pAction->isEnabled())
		return false;

	pAction->trigger();
	return true;
}

/**
 * @return	The visible call tree dialogues
 */
QList<CallTreeDlg*> Sandbox::callTrees() const
{
	QList<CallTreeDlg*> listDialogs;

	for (QWidget* pWidget : QApplication::topLevelWidgets()) {
		auto* pDlg = qobject_cast<CallTreeDlg*>(pWidget);
		if (pDlg != nullptr && pDlg->isVisible())
			listDialogs << pDlg;
	}

	return listDialogs;
}

/**
 * Opens a call graph with Cscope > Call Graph.
 * @param	pContext	An object living as long as the calling test function
 * @param	sFunc		The function
 * @return	The new dialogue, nullptr if none was opened
 */
CallTreeDlg* Sandbox::callTree(QObject* pContext, const QString& sFunc)
{
	const QList<CallTreeDlg*> listOld = callTrees();

	askQuery(pContext, sFunc);
	action("cscope_call_tree")->trigger();
	for (CallTreeDlg* pDlg : callTrees()) {
		if (!listOld.contains(pDlg))
			return QTest::qWaitForWindowExposed(pDlg) ? pDlg : nullptr;
	}

	return nullptr;
}

} // namespace

/**
 * Tests the main window on the sample project.
 */
class TestApplication : public QObject
{
	Q_OBJECT

private slots:
	void initTestCase();
	void init();
	void databaseBuild();
	void windowIcons();
	void queryRecords_data();
	void queryRecords();
	void openResult();
	void queryDialog();
	void queryHints();
	void queryHistory();
	void quickDefinition();
	void classQueries();
	void classTypeChanged();
	void classRefused();
	void classWithoutCscope();
	void classDataRebuilt();
	void classDataFirstBuild();
	void classDataPostponed();
	void classDataClosed();
	void classDataFails();
	void classDataProperties();
	void classTree();
	void classTreeRestored();
	void classTreeDamaged();
	void classTreeTheme();
	void editorMenu();
	void emptyResults();
	void resultKeys();
	void queryPages();
	void queryRefresh();
	void resultMenus();
	void resultFilter();
	void filterHistory();
	void filterTabMenu();
	void filterShortcut();
	void queryWindowHides();
	void callGraphWindow();
	void calledTree();
	void callingAndRecursiveTrees();
	void callTreeRestored();
	void unusualNamesRestored();
	void callGraph();
	void callGraphList();
	void callGraphLimit();
	void callGraphZoomRotate();
	void columnsFit();
	void editorShortcuts();
	void fileListOpensFiles();
	void fileTreeOpensFiles();
	void fileTreeOptionsRemembered();
	void imageFromTree();
	void imageStatus();
	void imageFromOpenDialog();
	void imageNotShown();
	void imageElsewhere();
	void imageAndSession();
	void treeExternalEditor();
	void treeImageCommands();
	void treeImageProgram();
	void treeImageProgramFails();
	void treeImageProgramCancelled();
	void treeOpenFolder();
	void updateDirectory();
	void updateDirectoryDefault();
	void updateDirectoryCancelled();
	void updateDirectoryNothing();
	void updateDirectoryClosed();
	void updateDirectoryFails();
	void updateDirectoryReturned();
	void updateDirectoryTemporary();
	void updateDirectoryProjectFiles();
	void updateDirectoryProgressClosed();
	void updateDirectoryNoList();
	void tagLists();
	void tagListSettings();
	void previewSettings();
	void previewLinks();
	void previewFolderFailed();
	void previewDefaults();
	void previewButtonWindow();
	void previewNarrowWindow();
	void manualCompletion();
	void automaticCompletion();
	void globalBookmarks();
	void bookmarksMenu();
	void positionHistory();
	void readOnlyMode();
	void unsavedChanges();
	void modifiedOnDisk();
	void externalEditor();
	void windowMenu();
	void openFileDialog();
	void projectTabWidth();
	void makeProject();
	void makeErrors();
	void makeFilterFind();
	void makeStop();
	void makeHistory();
	void firstRun();
	void cscopeVerification();
	void startupFailures_data();
	void startupFailures();
	void startupEmptyPath();
	void firstRunWithoutDot();
	void startupRestoredFile();
	void startupFixedInDialog();
	void startupChecksOnce();
	void okChecksOnce();
	void cscopeUnavailableActions();
	void cscopeUnavailableQueries();
	void cscopeUnavailableLists();
	void cscopeSkippedRebuild();
	void cscopeUnavailableNoDatabase();
	void ctagsUnavailable();
	void dotUnavailable();
	void queryFonts();
	void themeChange();
	void themeOfNextWindow();
	void themeOfMakeWindow();
	void themeOfOneEditor();
	void configureEditorEntry();
	void unsortedFileList();
	void slowProfile();
	void editorPopupMenu();
	void dockLayoutRestored();
	void centralMinimumWidth();
	void centralMinimumHeight();
	void lockedPageRestored();
	void movedTabs();
	void backgroundSave();
	void sessionRestored();
	void sessionMissingFiles();
	void sessionLeftovers();
	void makeSettingsRestored();
	void lastProject();
	void commandLine();
	void relativeArguments();
	void temporaryProject();
	void projectOf162();
	void damagedPageReported();
	void pageListedTwice();
	void createHiddenProject();
	void createNamedProject();
	void createInExistingDir();
	void createExistingProject();
	void createBrokenProject();
	void projectFilesDialog();
	void projectFilesUpdate();
	void projectFilesQuestionSize();
	void fileCheckNothing();
	void fileCheckBadPages();
	void fileCheckNew();
	void fileCheckMissing();
	void fileCheckBoth();
	void fileCheckBack();
	void fileCheckAllGone();
	void fileCheckNoBuild();
	void fileCheckHome();
	void fileCheckFails();
	void fileCheckCancelled();
	void fileCheckSessionKept();
	void fileCheckLeft();
	void cscopeMissing();
	void cscopeUnreadable();
	void fileCheckChanged();
	void fileCheckProperties();
	void closeProjectActions();
	void openProjectDialog();
	void projectProperties();
	void databaseOptions();
	void autoRebuild();
	void plannedBuildDropped();
	void newFileAdded();
	void openCscopeOutDialog();
	void incompatibleVersion();
	void historyPages();
	void toolBarStyle();

private:
	/** XDG_CONFIG_HOME, XDG_DATA_HOME, XDG_STATE_HOME, XDG_CACHE_HOME and
		KDEHOME are sub-directories of it. */
	QTemporaryDir m_dirHome;
};

/**
 * Restores the settings that tests change, which all tests share: a new main
 * window reads them from the configuration file.
 */
void TestApplication::init()
{
	Config().load();
	Config().setDefGraphView(0);
	Config().setGraphMaxNodeDegree(10);
	Config().setGraphOrientation(QStringLiteral("TB"));
	Config().setCtagSortOrder(KScopeConfig::NameAsc);
	Config().setShowTagList(true);
	Config().setEditorSizes({200, 800});
	Config().setShowMarkdownPreview(false);
	Config().setMarkdownPreviewSizes({});
	Config().setReadOnlyMode(false);
	Config().setWarnModifiedOnDisk(true);
	Config().setExtEditor(QStringLiteral("kate --line %L %F"));
	Config().setAutoSortFiles(true);
	Config().setSysProfile(KScopeConfig::Fast);
	ProjectBase::setFastProfileDefaults(true);
	Config().setEditorPopup(KScopeConfig::Embedded);
	Config().setFont(KScopeConfig::QueryWindow,
		QFontDatabase::systemFont(QFontDatabase::GeneralFont));
	Config().setWorkspaceState(QByteArray());
	Config().setToolBarStyle(KScopeConfig::DesktopDefault);
	Config().setTreeDirsFirst(true);
	Config().setTreeShowHidden(false);
	Config().setImageViewer(QString());
	Config().setUseBriefQueryCaptions(false);
	Config().store();

	// KDE Frameworks store the look of each toolbar
	KSharedConfig::Ptr pConf = KSharedConfig::openConfig();
	pConf->deleteGroup(QStringLiteral("Qt6MainWindow"));
#if KCONFIG_VERSION >= QT_VERSION_CHECK(6, 33, 0)
	QVERIFY(pConf->syncNow());
#else
	QVERIFY(pConf->sync());
#endif

	// The theme of the editor, which is the one of all windows
	if (!pConf->group(QStringLiteral("KTextEditor Renderer")).readEntry(
		"Auto Color Theme Selection", true)) {
		QVERIFY(chooseTheme(QString()));
	}
}

/**
 * Finds the tools, and writes a configuration that uses them and opens no
 * first-run dialogue.
 */
void TestApplication::initTestCase()
{
	// If make starts the tests, the make of the tests would print "Entering directory"
	for (const char* szVar : {"MAKELEVEL", "MAKEFLAGS", "MFLAGS"})
		qunsetenv(szVar);

	const QString sCscope = QStandardPaths::findExecutable(
		QStringLiteral("cscope"));
	const QString sCtags = QStandardPaths::findExecutable(
		QStringLiteral("ctags"));
	const QString sDot = QStandardPaths::findExecutable(QStringLiteral("dot"));

	if (sCscope.isEmpty())
		QSKIP("cscope not installed");
	if (sCtags.isEmpty())
		QSKIP("ctags not installed");

	printVersion(sCscope, QStringLiteral("-V"));
	printVersion(sCtags, QStringLiteral("--version"));
	if (sDot.isEmpty())
		qInfo("dot: not installed");
	else
		printVersion(sDot, QStringLiteral("-V"));

	QVERIFY(m_dirHome.isValid());
	for (const char* szVar : {"XDG_CONFIG_HOME", "XDG_DATA_HOME",
		"XDG_STATE_HOME", "XDG_CACHE_HOME", "KDEHOME"}) {
		const QString sDir = m_dirHome.filePath(QLatin1String(szVar));
		QVERIFY(QDir().mkpath(sDir));
		qputenv(szVar, sDir.toLocal8Bit());
	}

	// Some tests close the main window
	QApplication::setQuitOnLastWindowClosed(false);

	// The dialogues must be widgets that the tests can find
	QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);

	QCoreApplication::setApplicationName(QStringLiteral("kscope2"));
	KLocalizedString::setApplicationDomain("kscope2");

	KConfig conf(m_dirHome.filePath(QStringLiteral("XDG_CONFIG_HOME/kscope2rc")),
		KConfig::SimpleConfig);
	KConfigGroup grp = conf.group(QStringLiteral("General"));
	grp.writeEntry("FirstTime", false);
	grp.writeEntry("ShowWelcomeDlg", false);
	grp = conf.group(QStringLiteral("Programs"));
	grp.writeEntry("CScope", sCscope);
	grp.writeEntry("CTags", sCtags);
	// A failed check at start-up would open the preferences in every test; the
	// tests that draw graphs are skipped without dot
	grp.writeEntry("Dot", sDot.isEmpty() ? s_sSourceDir +
		QStringLiteral("/tests/fixtures/fake-dot.sh") : sDot);
	QVERIFY(syncConfig(conf));
}

/**
 * The first build shows a progress dialogue without a cancel button, a later
 * one reports in the status bar.
 */
void TestApplication::databaseBuild()
{
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());

	// No database yet
	box.m_pWindow->openProject(box.projDir());
	QVERIFY(box.m_pWindow->windowTitle().startsWith(QLatin1String("sample")));
	auto* pProgress = box.m_pWindow->findChild<ProgressDlg*>();
	QVERIFY(pProgress != nullptr);
	QCOMPARE(pProgress->labelText(),
		QStringLiteral("Please wait while KScope2 builds the database"));
	QVERIFY(pProgress->findChildren<QPushButton*>().isEmpty());

	// Stock cscope does not announce this phase (tst_frontends checks the
	// signal with recorded output)
	QVERIFY(QMetaObject::invokeMethod(box.m_pWindow, "slotBuildInvIndex"));
	QCOMPARE(pProgress->labelText(), QStringLiteral(
		"Please wait while KScope2 builds the inverted index"));
	QVERIFY(box.waitBuilt());
	for (const char* szFile : {"cscope.out", "cscope.in.out", "cscope.po.out"}) {
		QVERIFY2(QFile::exists(box.projDir() + '/' + QLatin1String(szFile)),
			szFile);
	}

	// Rebuild the existing database
	QSignalSpy spy(box.m_pWindow->statusBar(), &QStatusBar::messageChanged);
	box.action("cscope_rebuild")->trigger();
	QVERIFY(box.m_pWindow->findChild<ProgressDlg*>() == nullptr);
	QVERIFY(box.waitBuilt());

	QStringList slMessages;
	for (const QList<QVariant>& args : std::as_const(spy))
		slMessages << args.at(0).toString();
	QVERIFY2(QRegularExpression(QStringLiteral(
		"^Rebuilding the cross reference database\\.\\.\\. \\d+%$"))
		.match(slMessages.value(0)).hasMatch(), qPrintable(slMessages.join('|')));
	QCOMPARE(slMessages.last(),
		QStringLiteral("Rebuilding the cross reference database...Done!"));
	QVERIFY(QMetaObject::invokeMethod(box.m_pWindow, "slotBuildInvIndex"));
	QCOMPARE(box.m_pWindow->statusBar()->currentMessage(),
		QStringLiteral("Rebuilding inverted index..."));
}

/**
 * The main window, the dialogues and message boxes have KScope's icon, also if
 * it is not installed in the icon theme.
 */
void TestApplication::windowIcons()
{
	const QIcon iconOld = QApplication::windowIcon();
	const auto restore = qScopeGuard([&]() {
		QApplication::setWindowIcon(iconOld);
	});
	QApplication::setWindowIcon(QIcon());
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());

	NewProjectDlg dlg(true, box.m_pWindow);
	QMessageBox msg(box.m_pWindow);
	QFileDialog file(box.m_pWindow);
	ProgressDlg progress(QString(), QString(), box.m_pWindow);
	QDialog alone;
	for (const QWidget* pWidget : std::initializer_list<const QWidget*>{
		box.m_pWindow, &dlg, &msg, &file, &progress, &alone}) {
		for (int nSize : {16, 32}) {
			const QImage expected = QIcon(s_sSourceDir + QStringLiteral(
				"/src/images/sc-apps-kscope2.svg")).pixmap(
				QSize(nSize, nSize), 1.0).toImage();
			QVERIFY(!expected.isNull());
			const QImage image = pWidget->windowIcon().pixmap(
				QSize(nSize, nSize), 1.0).toImage();
			// Pixmaps hold premultiplied colours
			QVERIFY2(image.convertToFormat(QImage::Format_ARGB32_Premultiplied) ==
				expected.convertToFormat(QImage::Format_ARGB32_Premultiplied),
				qPrintable(QStringLiteral("%1, size %2, icon size %3").arg(
				QString::fromLatin1(pWidget->metaObject()->className())).arg(
				nSize).arg(image.width())));
		}
	}
}

/**
 * Queries of every type with the expected records. The text
 * of a record is the source line, unless the third field gives another one.
 */
void TestApplication::queryRecords_data()
{
	QTest::addColumn<uint>("nType");
	QTest::addColumn<QString>("sText");
	QTest::addColumn<bool>("bCase");
	QTest::addColumn<QString>("sCaption");
	// "function file:line[ text]"
	QTest::addColumn<QStringList>("slExpected");

	QTest::newRow("references") << uint(CscopeTool::Reference)
		<< "log_msg" << true << "References to log_msg"
		<< QStringList{"<global> include/util.h:5",
			"process_items src/main.c:11", "process_items src/main.c:14",
			"process_items src/main.c:15", "run_app src/main.c:28",
			"run_app src/main.c:29", "run_app src/main.c:30",
			"log_msg src/util/log.c:7"};
	QTest::newRow("definition") << uint(CscopeTool::Definition)
		<< "log_msg" << true << "Definition of log_msg"
		<< QStringList{"log_msg src/util/log.c:7"};
	QTest::newRow("called") << uint(CscopeTool::Called)
		<< "process_items" << true << "Functions called by process_items"
		<< QStringList{"log_msg src/main.c:11", "compute_area src/main.c:13",
			"log_msg src/main.c:14", "log_msg src/main.c:15"};
	QTest::newRow("calling") << uint(CscopeTool::Calling)
		<< "log_msg" << true << "Functions calling log_msg"
		<< QStringList{"process_items src/main.c:11",
			"process_items src/main.c:14", "process_items src/main.c:15",
			"run_app src/main.c:28", "run_app src/main.c:29",
			"run_app src/main.c:30"};
	QTest::newRow("text") << uint(CscopeTool::Text)
		<< "KSCOPE_BASELINE_MARKER" << true
		<< "Search for KSCOPE_BASELINE_MARKER"
		<< QStringList{"<unknown> include/config.h:7"};
	QTest::newRow("macro references") << uint(CscopeTool::Reference)
		<< "BASELINE_MARKER" << true << "References to BASELINE_MARKER"
		<< QStringList{"<global> include/config.h:7",
			"process_items src/main.c:15"};
	QTest::newRow("pattern") << uint(CscopeTool::Pattern)
		<< "is_(even|odd)" << true << "EGrep Search for is_(even|odd)"
		<< QStringList{"<unknown> include/shapes.h:18",
			"<unknown> include/shapes.h:19", "<unknown> src/main.c:30",
			"<unknown> src/shapes.c:29", "<unknown> src/shapes.c:30",
			"<unknown> src/shapes.c:32", "<unknown> src/shapes.c:35",
			"<unknown> src/shapes.c:37"};
	QTest::newRow("file") << uint(CscopeTool::FileName)
		<< "log.c" << true << "Files named log.c"
		<< QStringList{"<unknown> src/util/log.c:1 <unknown>"};
	QTest::newRow("files") << uint(CscopeTool::FileName)
		<< "util" << true << "Files named util"
		<< QStringList{"<unknown> include/util.h:1 <unknown>",
			"<unknown> src/util/broken.c:1 <unknown>",
			"<unknown> src/util/log.c:1 <unknown>",
			"<unknown> src/util/strutil.c:1 <unknown>"};
	QTest::newRow("util.h") << uint(CscopeTool::Including)
		<< "util.h" << true << "Files #including util.h"
		<< QStringList{"<global> src/main.c:5", "<global> src/util/broken.c:2",
			"<global> src/util/log.c:5", "<global> src/util/strutil.c:3"};
	QTest::newRow("config.h") << uint(CscopeTool::Including)
		<< "config.h" << true << "Files #including config.h"
		<< QStringList{"<global> include/shapes.h:5", "<global> src/main.c:3"};
	QTest::newRow("shapes.h") << uint(CscopeTool::Including)
		<< "shapes.h" << true << "Files #including shapes.h"
		<< QStringList{"<global> src/main.c:4", "<global> src/shapes.c:2"};
	QTest::newRow("macro definition") << uint(CscopeTool::Definition)
		<< "SQUARE" << true << "Definition of SQUARE"
		<< QStringList{"SQUARE include/config.h:6"};
	QTest::newRow("macro references") << uint(CscopeTool::Reference)
		<< "SQUARE" << true << "References to SQUARE"
		<< QStringList{"<global> include/config.h:6",
			"square_area src/shapes.c:8"};
	QTest::newRow("typedef") << uint(CscopeTool::Definition)
		<< "area_fn" << true << "Definition of area_fn"
		<< QStringList{"area_fn include/shapes.h:12"};
	QTest::newRow("struct") << uint(CscopeTool::Definition)
		<< "shape" << true << "Definition of shape"
		<< QStringList{"shape include/shapes.h:7", "shape include/shapes.h:12"};
	QTest::newRow("function pointer") << uint(CscopeTool::Called)
		<< "compute_area" << true << "Functions called by compute_area"
		<< QStringList{"fn src/shapes.c:20"};
	QTest::newRow("table") << uint(CscopeTool::Reference)
		<< "area_table" << true << "References to area_table"
		<< QStringList{"<global> src/shapes.c:4", "compute_area src/shapes.c:18"};
	QTest::newRow("non-ASCII line") << uint(CscopeTool::Text)
		<< "Non-ASCII" << true << "Search for Non-ASCII"
		<< QStringList{"<unknown> src/util/log.c:2"};
	QTest::newRow("case-sensitive") << uint(CscopeTool::Definition)
		<< "count_items" << true << "Definition of count_items"
		<< QStringList{"count_items src/util/strutil.c:5"};
	QTest::newRow("case-insensitive") << uint(CscopeTool::Definition)
		<< "count_items" << false << "Definition of count_items"
		<< QStringList{"count_items src/util/strutil.c:5",
			"count_items src/util/strutil.c:16"};
}

/**
 * A query shows its caption and exactly the expected records, in cscope's
 * order. A single record is opened in an editor at once.
 */
void TestApplication::queryRecords()
{
	QFETCH(uint, nType);
	QFETCH(QString, sText);
	QFETCH(bool, bCase);
	QFETCH(QString, sCaption);
	QFETCH(QStringList, slExpected);
	static const QRegularExpression reRecord(
		QStringLiteral("^(\\S+) (\\S+):(\\d+)(?: (.*))?$"));
	Sandbox box;
	QList<Record> listExpected;

	QVERIFY(box.create());
	for (const QString& sRecord : std::as_const(slExpected)) {
		const QRegularExpressionMatch m = reRecord.match(sRecord);
		QVERIFY2(m.hasMatch(), qPrintable(sRecord));
		const QString sLineText = m.hasCaptured(4) ? m.captured(4) :
			box.sourceLine(m.captured(2), m.captured(3).toInt());
		listExpected << Record{m.captured(1), m.captured(2), m.captured(3),
			sLineText};
	}

	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.query(nType, sText, bCase));
	QCOMPARE(tabTitle(box.queryTabs(), box.queryTabs()->currentIndex()),
		sCaption);
	QCOMPARE(box.records(box.currentView()), listExpected);

	if (listExpected.size() > 1) {
		QCOMPARE(box.editors()->count(), 0);
		return;
	}

	const Record& rec = listExpected.constFirst();
	QTRY_COMPARE(box.cursor(), rec.at(1) + ':' + rec.at(2) + ":1");
}

/**
 * A double click and Enter open a record, reuse the editor and add history
 * records.
 */
void TestApplication::openResult()
{
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.query(CscopeTool::Reference, QStringLiteral("log_msg")));

	QueryView* pView = box.currentView();
	QTreeWidgetItem* pItem = pView->topLevelItem(4);
	QCOMPARE(pItem->text(2), QStringLiteral("28"));
	const QPoint pt = pView->visualItemRect(pItem).center();
	QTest::mouseClick(pView->viewport(), Qt::LeftButton, {}, pt);
	QTest::mouseDClick(pView->viewport(), Qt::LeftButton, {}, pt);
	QTRY_COMPARE(box.cursor(), QStringLiteral("src/main.c:28:1"));

	pItem = pView->topLevelItem(2);
	QCOMPARE(pItem->text(2), QStringLiteral("14"));
	pView->setCurrentItem(pItem);
	QTest::keyClick(pView, Qt::Key_Return);
	QTRY_COMPARE(box.cursor(), QStringLiteral("src/main.c:14:1"));
	QCOMPARE(box.editors()->count(), 1);

	// Newest on top
	const int nHistory = box.findTab(QStringLiteral("History 1"));
	QVERIFY(nHistory >= 0);
	QCOMPARE(box.records(box.view(nHistory)), (QList<Record>{
		{"", "src/main.c", "14", box.sourceLine("src/main.c", 14)},
		{"", "src/main.c", "28", box.sourceLine("src/main.c", 28)}}));
}

/**
 * The query dialogue: contents, suggested symbol, empty symbol, Enter and the
 * sub-string option.
 */
void TestApplication::queryDialog()
{
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.openAt("src/main.c", 11, 12));

	onDialog<SymbolDlg>(&context, [](SymbolDlg* pDlg) {
		QStringList slTypes;
		for (int i = 0; i < pDlg->m_pTypeCombo->count(); i++)
			slTypes << pDlg->m_pTypeCombo->itemText(i);

		QCOMPARE(pDlg->windowTitle(), QStringLiteral("KScope2 Query"));
		QCOMPARE(slTypes, (QStringList{"References to", "Definition of",
			"Functions called by", "Functions calling", "Find text",
			"Find EGrep pattern", "Find file", "Files #including",
			"Call graph for", "Members of class", "Class of member",
			"Parents of class", "Children of class", "Class hierarchy of"}));
		QCOMPARE(pDlg->m_pTypeCombo->currentText(),
			QStringLiteral("Definition of"));
		QCOMPARE(pDlg->m_pSymbolHC->currentText(), QStringLiteral("log_msg"));
		// Typing replaces the suggestion
		QCOMPARE(pDlg->m_pSymbolHC->lineEdit()->selectedText(),
			QStringLiteral("log_msg"));
		QTRY_VERIFY(pDlg->m_pSymbolHC->hasFocus());
		QCOMPARE(pDlg->m_pSubStringCheck->text().remove('&'),
			QStringLiteral("Search for a Sub-String"));
		QCOMPARE(pDlg->m_pCaseCheck->text(), QStringLiteral("Case Insensitive"));
		QVERIFY(!pDlg->m_pSubStringCheck->isChecked());
		QVERIFY(!pDlg->m_pCaseCheck->isChecked());
		QVERIFY(pDlg->m_pOKButton->isVisible());
		QVERIFY(pDlg->m_pHintButton->isVisible());
		QVERIFY(pDlg->m_pCancelButton->isVisible());
		QVERIFY(!pDlg->m_pHintList->isVisible());
		QVERIFY(!pDlg->m_pHintGroup->isVisible());

		// Nothing to query
		pDlg->m_pSymbolHC->setCurrentText(QString());
		pDlg->m_pOKButton->click();
	});
	box.action("cscope_definition")->trigger();
	QCOMPARE(box.queryTabs()->count(), 1);
	QCOMPARE(box.currentView()->topLevelItemCount(), 0);

	// The pattern is put around the text twice
	onDialog<SymbolDlg>(&context, [](SymbolDlg* pDlg) {
		pDlg->m_pSymbolHC->setCurrentText(QStringLiteral("area"));
		pDlg->m_pSubStringCheck->setChecked(true);
		pDlg->m_pOKButton->click();
	});
	box.action("cscope_definition")->trigger();
	QVERIFY(box.waitQuery());
	QCOMPARE(tabTitle(box.queryTabs(), box.queryTabs()->currentIndex()),
		QStringLiteral("Definition of .*.*area.*.*"));

	QStringList slFound;
	for (const Record& rec : box.records(box.currentView()))
		slFound << rec.at(0) + ' ' + rec.at(1) + ':' + rec.at(2);
	QCOMPARE(slFound, (QStringList{".*.*area.*.* include/shapes.h:12",
		".*.*area.*.* src/shapes.c:4", ".*.*area.*.* src/shapes.c:6",
		".*.*area.*.* src/shapes.c:11", ".*.*area.*.* src/shapes.c:16"}));
}

/**
 * The Hint button lists symbols, which can be chosen with the mouse.
 */
void TestApplication::queryHints()
{
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());

	const auto hints = [](const SymbolDlg* pDlg) {
		QStringList slHints;
		for (int i = 0; i < pDlg->m_pHintList->topLevelItemCount(); i++)
			slHints << pDlg->m_pHintList->topLevelItem(i)->text(0);
		slHints.sort();
		return slHints;
	};

	onDialog<SymbolDlg>(&context, [hints](SymbolDlg* pDlg) {
		QTreeWidget* pList = pDlg->m_pHintList;
		QTest::keyClicks(pDlg->m_pSymbolHC, QStringLiteral("is_"));
		pDlg->m_pHintButton->click();
		QVERIFY(pList->isVisible());
		QVERIFY(pDlg->m_pHintGroup->isVisible());
		QCOMPARE(pDlg->m_pHintGroup->title(), QStringLiteral("Hint Options"));
		QCOMPARE(pList->headerItem()->text(0),
			QStringLiteral("Suggested Symbols"));
		QCOMPARE(pDlg->m_pBeginWithRadio->text().remove('&'),
			QStringLiteral("Symbols Beginning With..."));
		QCOMPARE(pDlg->m_pContainRadio->text().remove('&'),
			QStringLiteral("Symbols Containing..."));
		QTRY_COMPARE(hints(pDlg), (QStringList{"is_even", "is_odd"}));

		// The Fast profile repeats the hint when its option changes
		pDlg->m_pSymbolHC->setCurrentText(QStringLiteral("area"));
		pDlg->m_pContainRadio->click();
		QTRY_COMPARE(hints(pDlg), (QStringList{"area_fn", "compute_area",
			"rect_area", "square_area"}));

		// No hints for files and classes
		const QStringList slNoHint = {"Find file", "Files #including",
			"Members of class", "Class of member", "Parents of class",
			"Children of class", "Class hierarchy of"};
		for (int i = 0; i < pDlg->m_pTypeCombo->count(); i++) {
			pDlg->m_pTypeCombo->setCurrentIndex(i);
			emit pDlg->m_pTypeCombo->activated(i);
			QCOMPARE(pDlg->m_pHintButton->isEnabled(),
				!slNoHint.contains(pDlg->m_pTypeCombo->itemText(i)));
		}
		pDlg->setType(SymbolDlg::Definition);

		// A click copies the symbol, a double click accepts it
		const auto items = pList->findItems(QStringLiteral("rect_area"),
			Qt::MatchExactly);
		QCOMPARE(items.size(), 1);
		const QPoint pt = pList->visualItemRect(items.at(0)).center();
		QTest::mouseClick(pList->viewport(), Qt::LeftButton, {}, pt);
		QCOMPARE(pDlg->m_pSymbolHC->currentText(), QStringLiteral("rect_area"));
		QVERIFY(pDlg->isVisible());
		QTest::mouseDClick(pList->viewport(), Qt::LeftButton, {}, pt);
	});
	box.action("cscope_definition")->trigger();
	QVERIFY(box.waitQuery());
	QTRY_COMPARE(box.cursor(), QStringLiteral("src/shapes.c:11:1"));
}

/**
 * All query types share the symbol history, which ends with the project. A
 * symbol that differs from an older one in case only is queried as typed.
 */
void TestApplication::queryHistory()
{
	Sandbox box;
	QObject context;
	QStringList slHistory;
	SymbolDlg::resetHistory();
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());

	const auto readHistory = [&]() {
		onDialog<SymbolDlg>(&context, [&slHistory](SymbolDlg* pDlg) {
			slHistory = pDlg->m_pSymbolHC->historyItems();
			pDlg->m_pCancelButton->click();
		});
		box.action("cscope_text")->trigger();
	};

	askQuery(&context, QStringLiteral("log_msg"));
	box.action("cscope_references")->trigger();
	QVERIFY(box.waitQuery());
	askQuery(&context, QStringLiteral("count_items"));
	box.action("cscope_calling")->trigger();
	QVERIFY(box.waitQuery());
	readHistory();
	QCOMPARE(slHistory, (QStringList{"count_items", "log_msg"}));

	// Two different functions of the sample
	askQuery(&context, QStringLiteral("Count_Items"));
	box.action("cscope_references")->trigger();
	QVERIFY(box.waitQuery());
	QCOMPARE(tabTitle(box.queryTabs(), box.queryTabs()->currentIndex()),
		QStringLiteral("References to Count_Items"));

	QVERIFY(box.closeProject());
	QVERIFY(box.openProject());
	readHistory();
	QCOMPARE(slHistory, QStringList());
}

/**
 * Quick Definition opens a single result at once, shows several in a dialogue
 * and asks only if there is no symbol.
 */
void TestApplication::quickDefinition()
{
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	const int nPages = box.queryTabs()->count();

	QVERIFY(box.openAt("src/main.c", 28, 12));
	QTest::keyClick(box.m_pWindow, Qt::Key_BracketRight, Qt::ControlModifier);
	QTRY_COMPARE(box.cursor(), QStringLiteral("src/util/log.c:7:1"));
	QVERIFY(QApplication::activeModalWidget() == nullptr);
	QCOMPARE(box.findTab(QStringLiteral("Definition of log_msg")), -1);

	// The query dialogue, for an empty line
	bool bAsked = false;
	QVERIFY(box.openAt("src/main.c", 10, 1));
	onDialog<SymbolDlg>(&context, [&bAsked](SymbolDlg* pDlg) {
		bAsked = true;
		QVERIFY(pDlg->m_pSymbolHC->currentText().isEmpty());
		pDlg->m_pCancelButton->click();
	});
	QTest::keyClick(box.m_pWindow, Qt::Key_BracketRight, Qt::ControlModifier);
	QVERIFY(bAsked);

	// Another type that is chosen there runs as from the menu
	if (CtagsTool::hasClassData()) {
		QVERIFY(box.waitClasses());
		QVERIFY(box.openAt("src/main.c", 10, 1));
		onDialog<SymbolDlg>(&context, [](SymbolDlg* pDlg) {
			pDlg->setType(SymbolDlg::ClassMembers);
			pDlg->m_pSymbolHC->setCurrentText(QStringLiteral("shape"));
			pDlg->m_pOKButton->click();
		});
		box.action("cscope_quick_def")->trigger();
		QVERIFY(box.waitQuery());
		const int nTab = box.findTab(QStringLiteral("Members of shape"));
		QVERIFY(nTab >= 0);
		QVERIFY(box.view(nTab)->topLevelItemCount() > 1);
	}

	// "shape" has two definitions: "static int process_items(const struct shape"
	QVERIFY(box.openAt("src/main.c", 7, 41));
	QPointer<QueryViewDlg> pResults;
	onDialog<QueryViewDlg>(&context, [&pResults](QueryViewDlg* pDlg) {
		pResults = pDlg;
		QCOMPARE(pDlg->m_pView->topLevelItemCount(), 2);
		pDlg->m_pView->setCurrentItem(pDlg->m_pView->topLevelItem(0));
		QTest::keyClick(pDlg->m_pView, Qt::Key_Return);
	});
	box.action("cscope_quick_def")->trigger();
	QTRY_COMPARE(box.cursor(), QStringLiteral("include/shapes.h:7:1"));
	QTRY_VERIFY(pResults.isNull());

	// Only the history page is new
	QCOMPARE(box.queryTabs()->count(), nPages + 1);
	QVERIFY(box.queryTabs()->widget(nPages)->inherits("HistoryPage"));
}

/** Skips a test of the class data without Universal Ctags. */
#define SKIP_WITHOUT_CLASS_DATA() \
	do { \
		CtagsTool ctags; \
		ctags.verify(); \
		if (!ctags.result().bClassData) \
			QSKIP("Universal Ctags not installed"); \
	} while (false)

/**
 * The class queries with the name under the cursor: the results, and the jump to a
 * single one.
 */
void TestApplication::classQueries()
{
	SKIP_WITHOUT_CLASS_DATA();
	Sandbox box;
	QObject context;
	QVERIFY(box.createClasses());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.waitClasses());

	const auto run = [&](const char* szAction, const QString& sType,
		const QString& sSymbol) {
		onDialog<SymbolDlg>(&context, [sType, sSymbol](SymbolDlg* pDlg) {
			QCOMPARE(pDlg->m_pTypeCombo->currentText(), sType);
			QCOMPARE(pDlg->m_pSymbolHC->currentText(), sSymbol);
			QVERIFY(!pDlg->m_pHintButton->isEnabled());
			QVERIFY(!pDlg->m_pSubStringCheck->isEnabled());
			pDlg->m_pOKButton->click();
		});
		box.action(szAction)->trigger();
		return box.waitQuery();
	};
	const auto names = [&]() {
		QStringList slNames;
		for (const Record& rec : box.records(box.currentView()))
			slNames << rec.at(0) + ' ' + rec.at(1) + ':' + rec.at(2);
		return slNames;
	};

	// "class Walker"
	QVERIFY(box.openAt("zoo.h", 62, 8));
	QVERIFY(run("class_children", QStringLiteral("Children of class"),
		QStringLiteral("Walker")));
	QCOMPARE(tabTitle(box.queryTabs(), box.queryTabs()->currentIndex()),
		QStringLiteral("Children of Walker"));
	QCOMPARE(names(), (QStringList{"zoo::Dog zoo.h:68", "zoo::Register zoo.h:86"}));

	// "class Table"
	QVERIFY(box.openAt("zoo.h", 17, 8));
	QVERIFY(run("class_members", QStringLiteral("Members of class"),
		QStringLiteral("Table")));
	QCOMPARE(box.records(box.currentView()), (QList<Record>{
		{"find", "zoo.h", "20", box.sourceLine("zoo.h", 20)},
		{"m_last", "zoo.h", "21", box.sourceLine("zoo.h", 21)}}));
	box.currentView()->setCurrentItem(box.currentView()->topLevelItem(1));
	QTest::keyClick(box.currentView(), Qt::Key_Return);
	QTRY_COMPARE(box.cursor(), QStringLiteral("zoo.h:21:1"));

	// "void slotBark()", declared in one class
	QVERIFY(box.openAt("zoo.h", 73, 15));
	QVERIFY(run("class_owner", QStringLiteral("Class of member"),
		QStringLiteral("slotBark")));
	QCOMPARE(names(), QStringList{"zoo::Dog zoo.h:73"});

	// "class Puppy" has one parent
	QVERIFY(box.openAt("zoo.h", 80, 8));
	QVERIFY(run("class_parents", QStringLiteral("Parents of class"),
		QStringLiteral("Puppy")));
	QTRY_COMPARE(box.cursor(), QStringLiteral("zoo.h:68:1"));
}

/**
 * The user can choose a class query after opening the dialogue for another one; case
 * can be ignored.
 */
void TestApplication::classTypeChanged()
{
	SKIP_WITHOUT_CLASS_DATA();
	Sandbox box;
	QObject context;
	QVERIFY(box.createClasses());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.waitClasses());

	onDialog<SymbolDlg>(&context, [](SymbolDlg* pDlg) {
		pDlg->setType(SymbolDlg::ClassMembers);
		pDlg->m_pSymbolHC->setCurrentText(QStringLiteral("TABLE"));
		pDlg->m_pCaseCheck->setChecked(true);
		pDlg->m_pOKButton->click();
	});
	box.action("cscope_references")->trigger();
	QVERIFY(box.waitQuery());
	QCOMPARE(tabTitle(box.queryTabs(), box.queryTabs()->currentIndex()),
		QStringLiteral("Members of TABLE"));
	QCOMPARE(box.currentView()->topLevelItemCount(), 2);
}

/**
 * Without class data, the actions show one message that tells why, and neither the
 * dialogue nor a page.
 */
void TestApplication::classRefused()
{
	SKIP_WITHOUT_CLASS_DATA();
	Sandbox box;
	QVERIFY(box.createClasses());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.waitClasses());
	const QString sFile = ClassIndex::filePath(box.projDir());
	const int nPages = box.queryTabs()->count();

	ModalRecorder recorder;
	QStringList slExpected;
	const auto refused = [&](const char* szAction, const QString& sText) {
		slExpected << sText;
		box.action(szAction)->trigger();
		if (!QTest::qWaitFor([&]() {
			return recorder.m_slSeen.size() >= slExpected.size();
		})) {
			return QStringLiteral("no message");
		}
		QTest::qWait(100);
		return recorder.m_slSeen == slExpected ? QString() :
			recorder.m_slSeen.join('|');
	};

	{
		const ToolOff off(BaseTool::Ctags);
		QCOMPARE(refused("class_members", configureFirst("Ctags")), QString());
		QCOMPARE(refused("class_owner", configureFirst("Ctags")), QString());
	}

	CtagsTool::setClassData(false);
	QCOMPARE(refused("class_parents", QStringLiteral("Queries about classes need "
		"Universal Ctags. Select it in Settings > Configure KScope2 > "
		"Programmes.")), QString());
	CtagsTool::setClassData(true);

	QVERIFY(QFile::remove(sFile));
	QCOMPARE(refused("class_children", QStringLiteral("This project has no class "
		"data yet. Build it with Cscope > Rebuild database.")), QString());

	// A build that does not end
	const QString sHanging = box.path(QStringLiteral("hanging"));
	QFile file(sHanging);
	QVERIFY(file.open(QIODevice::WriteOnly));
	file.write("#!/bin/sh\nexec sleep 60\n");
	file.close();
	QVERIFY(file.setPermissions(QFile::ReadOwner | QFile::WriteOwner |
		QFile::ExeOwner));
	{
		CtagsTool::setProgramPath(sHanging);
		box.action("cscope_rebuild")->trigger();
		QCOMPARE(refused("class_members", QStringLiteral("The class data of this "
			"project is being built. Try again in a moment.")), QString());
		CtagsTool::setProgramPath(Config().getCtagsPath());
	}

	QVERIFY(box.waitBuilt());
	QCOMPARE(box.queryTabs()->count(), nPages);
	QVERIFY(box.closeProject());

	QVERIFY(box.m_pWindow->openCscopeOut(box.projDir() +
		QStringLiteral("/cscope.out")));
	QCOMPARE(refused("class_members", QStringLiteral("There is no class data for a "
		"project that was opened from a cscope.out file.")), QString());
	QCOMPARE(box.queryTabs()->count(), 1);
}

/**
 * Without Cscope, class queries work and the class data is still built. A query of
 * Cscope that is chosen in the dialogue is refused, without a page.
 */
void TestApplication::classWithoutCscope()
{
	SKIP_WITHOUT_CLASS_DATA();
	Sandbox box;
	QObject context;
	QVERIFY(box.createClasses());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.waitClasses());
	const ToolOff off(BaseTool::Cscope);

	askQuery(&context, QStringLiteral("Walker"));
	box.action("class_children")->trigger();
	QVERIFY(box.waitQuery());
	QCOMPARE(box.currentView()->topLevelItemCount(), 2);

	QString sText;
	onDialog<SymbolDlg>(&context, [&](SymbolDlg* pDlg) {
		pDlg->m_pSymbolHC->setCurrentText(QStringLiteral("feed"));
		pDlg->setType(SymbolDlg::Definition);
		pDlg->m_pOKButton->click();
		answerMessageBox(&context, QMessageBox::Ok, &sText);
	});
	box.action("class_children")->trigger();
	QTRY_COMPARE(sText, configureFirst("Cscope"));
	QCOMPARE(box.currentView()->topLevelItemCount(), 2);

	QVERIFY(QFile::remove(ClassIndex::filePath(box.projDir())));
	sText.clear();
	answerMessageBox(&context, QMessageBox::Ok, &sText);
	box.action("cscope_rebuild")->trigger();
	QTRY_COMPARE(sText, configureFirst("Cscope"));
	QVERIFY(box.waitClasses());
}

/**
 * A rebuild finds the classes of a changed file.
 */
void TestApplication::classDataRebuilt()
{
	SKIP_WITHOUT_CLASS_DATA();
	Sandbox box;
	QVERIFY(box.createClasses());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.waitClasses());

	QFile file(box.path(QStringLiteral("zoo.cpp")));
	QVERIFY(file.open(QIODevice::Append));
	file.write("class Kitten : public zoo::Animal {};\n");
	file.close();
	box.action("cscope_rebuild")->trigger();
	QTRY_VERIFY_WITH_TIMEOUT(readFile(ClassIndex::filePath(box.projDir()))
		.contains(QLatin1String("Kitten")), TIMEOUT);

	QVERIFY(box.query(ClassQuery::Children, QStringLiteral("zoo::Animal")));
	QStringList slNames;
	for (const Record& rec : box.records(box.currentView()))
		slNames << rec.at(0);
	slNames.sort();
	QCOMPARE(slNames, (QStringList{"Kitten", "Sheep", "zoo::Dog"}));
}

/**
 * A project without class data gets it when it is opened, also without automatic
 * rebuilding, and existing data stays then. Data that Ctags could not build comes
 * after OK in the preferences.
 */
void TestApplication::classDataFirstBuild()
{
	SKIP_WITHOUT_CLASS_DATA();
	Sandbox box;
	QObject context;
	QVERIFY(box.createClasses());
	QVERIFY(box.setProjectEntry("AutoRebuildTime", QStringLiteral("-1")));
	const QString sFile = ClassIndex::filePath(box.projDir());

	QVERIFY(box.openWindow());
	box.m_pWindow->openProject(box.projDir());
	QVERIFY(box.waitClasses());
	QVERIFY(!QFile::exists(box.projDir() + QStringLiteral("/cscope.out")));
	QVERIFY(box.closeProject());

	QFile file(sFile);
	QVERIFY(file.open(QIODevice::WriteOnly));
	file.write("old");
	file.close();
	box.m_pWindow->openProject(box.projDir());
	QTest::qWait(300);
	QCOMPARE(readFile(sFile), QStringLiteral("old"));
	QVERIFY(box.closeProject());
	QVERIFY(QFile::remove(sFile));

	// An Exuberant Ctags builds nothing, and no message appears
	CtagsTool::setClassData(false);
	{
		ModalRecorder recorder;
		box.m_pWindow->openProject(box.projDir());
		QTest::qWait(300);
		QVERIFY(!QFile::exists(sFile));
		QCOMPARE(recorder.m_slSeen, QStringList());
	}
	onDialog<PreferencesDlg>(&context, [](PreferencesDlg* pDlg) {
		pDlg->accept();
	});
	box.action("options_configure")->trigger();
	QVERIFY(box.waitClasses());
}

/**
 * A build that had to wait for a Universal Ctags is made up for after OK in the
 * preferences, also if there is old data.
 */
void TestApplication::classDataPostponed()
{
	SKIP_WITHOUT_CLASS_DATA();
	Sandbox box;
	QObject context;
	QVERIFY(box.createClasses());
	const QString sFile = ClassIndex::filePath(box.projDir());
	QFile file(sFile);
	QVERIFY(file.open(QIODevice::WriteOnly));
	file.write("old");
	file.close();

	QVERIFY(box.openWindow());
	CtagsTool::setClassData(false);
	QVERIFY(box.openProject());
	QCOMPARE(readFile(sFile), QStringLiteral("old"));
	onDialog<PreferencesDlg>(&context, [](PreferencesDlg* pDlg) {
		pDlg->accept();
	});
	box.action("options_configure")->trigger();
	QTRY_VERIFY_WITH_TIMEOUT(readFile(sFile).contains(
		QLatin1String("language:C++")), TIMEOUT);
}

/**
 * Closing the project stops a build at once and removes the unfinished file, as
 * closing the window does. A build that waits for the check of the tools is dropped.
 */
void TestApplication::classDataClosed()
{
	SKIP_WITHOUT_CLASS_DATA();
	Sandbox box;
	QVERIFY(box.createClasses());
	const QString sFile = ClassIndex::filePath(box.projDir());
	const QString sHanging = box.path(QStringLiteral("hanging"));
	QFile file(sHanging);
	QVERIFY(file.open(QIODevice::WriteOnly));
	file.write("#!/bin/sh\necho half > cscope.tags.new\nexec sleep 60\n");
	file.close();
	QVERIFY(file.setPermissions(QFile::ReadOwner | QFile::WriteOwner |
		QFile::ExeOwner));

	QVERIFY(box.openWindow());
	CtagsTool::setProgramPath(sHanging);
	const auto guard = qScopeGuard([]() {
		CtagsTool::setProgramPath(Config().getCtagsPath());
	});
	QVERIFY(box.openProject());
	QTRY_VERIFY(QFile::exists(sFile + ".new"));
	QElapsedTimer timer;
	timer.start();
	QVERIFY(box.closeProject());
	QVERIFY2(timer.elapsed() < 2000, qPrintable(QString::number(timer.elapsed())));
	QVERIFY(!QFile::exists(sFile + ".new"));
	QVERIFY(!QFile::exists(sFile));

	// The window is deleted with the project open
	QVERIFY(box.openProject());
	QTRY_VERIFY(QFile::exists(sFile + ".new"));
	delete box.m_pWindow;
	box.m_pWindow = nullptr;
	QVERIFY(!QFile::exists(sFile + ".new"));

	// The result of the check arrives after the project was closed
	CtagsTool::setProgramPath(Config().getCtagsPath());
	box.m_pWindow = new KScope();
	box.m_pWindow->show();
	box.m_pWindow->openProject(box.projDir());
	box.m_pWindow->verifyCscope();
	QVERIFY(box.closeProject());
	QTRY_VERIFY(box.m_pWindow->statusBar()->currentMessage().endsWith(
		QLatin1String("installation...Done")));
	QTest::qWait(300);
	QVERIFY(!QFile::exists(sFile));
}

/**
 * A build that fails shows a line in the status bar and no message box.
 */
void TestApplication::classDataFails()
{
	SKIP_WITHOUT_CLASS_DATA();
	Sandbox box;
	QVERIFY(box.createClasses());
	QVERIFY(box.setProjectEntry("AutoRebuildTime", QStringLiteral("-1")));
	QVERIFY(box.openWindow());
	CtagsTool::setProgramPath(QStringLiteral("/bin/false"));
	const auto guard = qScopeGuard([]() {
		CtagsTool::setProgramPath(Config().getCtagsPath());
	});
	ModalRecorder recorder;

	box.m_pWindow->openProject(box.projDir());
	QTRY_COMPARE(box.m_pWindow->statusBar()->currentMessage(),
		QStringLiteral("The class data could not be built"));
	QCOMPARE(recorder.m_slSeen, QStringList());
}

/**
 * A new Ctags command in the project properties builds the class data again, as it
 * can tell which files belong to which language.
 */
void TestApplication::classDataProperties()
{
	SKIP_WITHOUT_CLASS_DATA();
	Sandbox box;
	QObject context;
	QVERIFY(box.createClasses());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.waitClasses());
	const QString sFile = ClassIndex::filePath(box.projDir());
	QVERIFY(readFile(sFile).contains(QLatin1String("language:C++")));

	onDialog<NewProjectDlg>(&context, [](NewProjectDlg* pDlg) {
		pDlg->m_pCtagsCmdEdit->setPlainText(
			QStringLiteral("--langmap=c++:.none --langmap=c:.h.cpp"));
		pDlg->m_pCreateButton->click();
	});
	box.action("project_properties")->trigger();
	QTRY_VERIFY_WITH_TIMEOUT(!readFile(sFile).contains(
		QLatin1String("language:C++\t")), TIMEOUT);
}

/**
 * @return	The visible windows with class hierarchies
 */
static QList<ClassTreeDlg*> classTrees()
{
	QList<ClassTreeDlg*> listDialogs;

	for (QWidget* pWidget : QApplication::topLevelWidgets()) {
		auto* pDlg = qobject_cast<ClassTreeDlg*>(pWidget);
		if (pDlg != nullptr && pDlg->isVisible())
			listDialogs << pDlg;
	}

	return listDialogs;
}

/**
 * Cscope > Classes > Class Hierarchy opens a window, also without Cscope, and a
 * double click in it goes to the class. Without class data, there is only a message.
 */
void TestApplication::classTree()
{
	SKIP_WITHOUT_CLASS_DATA();
	Sandbox box;
	QObject context;
	QVERIFY(box.createClasses());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.waitClasses());
	const int nPages = box.queryTabs()->count();
	const ToolOff off(BaseTool::Cscope);

	// "class Walker"
	QVERIFY(box.openAt("zoo.h", 62, 8));
	onDialog<SymbolDlg>(&context, [](SymbolDlg* pDlg) {
		QCOMPARE(pDlg->m_pTypeCombo->currentText(),
			QStringLiteral("Class hierarchy of"));
		QCOMPARE(pDlg->m_pSymbolHC->currentText(), QStringLiteral("Walker"));
		QVERIFY(!pDlg->m_pHintButton->isEnabled());
		pDlg->m_pOKButton->click();
	});
	box.action("class_tree")->trigger();
	QCOMPARE(classTrees().size(), 1);
	QCOMPARE(box.queryTabs()->count(), nPages);
	TreeWidget* pTree = classTrees().at(0)->m_pChildrenWidget;
	QTRY_VERIFY(pTree->isEnabled());
	QStringList slNames = childTexts(pTree->topLevelItem(0));
	slNames.sort();
	QCOMPARE(slNames, (QStringList{"zoo::Dog 68", "zoo::Register 86"}));

	pTree->setCurrentItem(pTree->topLevelItem(0)->child(1));
	QTest::keyClick(pTree, Qt::Key_Return);
	QTRY_COMPARE(box.cursor(), QStringLiteral("zoo.h:86:1"));

	// "Case Insensitive" counts for the hierarchy, too
	classTrees().at(0)->close();
	QTRY_VERIFY(classTrees().isEmpty());
	onDialog<SymbolDlg>(&context, [](SymbolDlg* pDlg) {
		pDlg->m_pSymbolHC->setEditText(QStringLiteral("WALKER"));
		pDlg->m_pCaseCheck->setChecked(true);
		pDlg->m_pOKButton->click();
	});
	box.action("class_tree")->trigger();
	QCOMPARE(classTrees().size(), 1);
	pTree = classTrees().at(0)->m_pChildrenWidget;
	QTRY_COMPARE(pTree->topLevelItem(0)->childCount(), 2);

	QVERIFY(QFile::remove(ClassIndex::filePath(box.projDir())));
	ModalRecorder recorder;
	box.action("class_tree")->trigger();
	QTRY_COMPARE(recorder.m_slSeen, QStringList{"This project has no class data yet. "
		"Build it with Cscope > Rebuild database."});
	QCOMPARE(classTrees().size(), 1);
}

/**
 * An open class hierarchy comes back with the project, in a list of its own. After
 * it was closed, the project file is as it was before.
 */
void TestApplication::classTreeRestored()
{
	SKIP_WITHOUT_CLASS_DATA();
	Sandbox box;
	QObject context;
	QVERIFY(box.createClasses());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.waitClasses());
	QVERIFY(box.closeProject());
	QVERIFY(!box.session().hasKey("ClassTreeFiles"));

	QVERIFY(box.openProject());
	askQuery(&context, QStringLiteral("zoo::Puppy"));
	box.action("class_tree")->trigger();
	QCOMPARE(classTrees().size(), 1);
	classTrees().at(0)->m_pParentsButton->click();
	QTRY_VERIFY(classTrees().at(0)->m_pParentsWidget->isEnabled());
	QVERIFY(box.closeProject());
	QVERIFY(classTrees().isEmpty());
	QCOMPARE(box.session().readEntry("ClassTreeFiles", QStringList()),
		QStringList{"zoo__Puppy1"});
	QCOMPARE(box.session().readEntry("CallTreeFiles", QStringList()),
		QStringList());

	QVERIFY(box.openProject());
	QCOMPARE(classTrees().size(), 1);
	QPointer<ClassTreeDlg> pDlg = classTrees().at(0);
	QCOMPARE(pDlg->windowTitle(), QStringLiteral("Parents of zoo::Puppy"));
	QCOMPARE(childTexts(pDlg->m_pParentsWidget->topLevelItem(0)),
		QStringList{"zoo::Dog 68"});
	pDlg->close();
	QTRY_VERIFY(pDlg.isNull());
	QVERIFY(!QFile::exists(box.projDir() + QStringLiteral("/zoo__Puppy1")));
	QVERIFY(box.closeProject());
	QVERIFY(!box.session().hasKey("ClassTreeFiles"));
}

/**
 * A damaged class hierarchy is reported like other saved pages.
 */
void TestApplication::classTreeDamaged()
{
	Sandbox box;
	QObject context;
	QString sText;
	QStringList slFiles;
	int nCheckable = 0;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.closeProject());

	QFile file(box.projDir() + QStringLiteral("/Dog1"));
	QVERIFY(file.open(QIODevice::WriteOnly));
	file.write("{\"format\":");
	file.close();
	KConfigGroup grp = box.session();
	grp.writeEntry("ClassTreeFiles", QStringList{"Dog1"});
	QVERIFY(syncConfig(*grp.config()));

	closeLoadError(&context, &sText, &slFiles, &nCheckable);
	QVERIFY(box.openProject());
	QCOMPARE(slFiles, QStringList{"Dog1"});
	QVERIFY(classTrees().isEmpty());
	QVERIFY(box.closeProject());
	QVERIFY(!box.session().hasKey("ClassTreeFiles"));
}

/**
 * Open class hierarchies follow the theme of the editor.
 */
void TestApplication::classTreeTheme()
{
	SKIP_WITHOUT_CLASS_DATA();
	Sandbox box;
	QObject context;
	QVERIFY(box.createClasses());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.waitClasses());
	askQuery(&context, QStringLiteral("Dog"));
	box.action("class_tree")->trigger();
	QCOMPARE(classTrees().size(), 1);

	QVERIFY(chooseTheme(QStringLiteral("Dracula")));
	const QColor clrBase = QColor::fromRgb(KTextEditor::Editor::instance()->theme()
		.editorColor(KSyntaxHighlighting::Theme::BackgroundColor));
	for (const TreeWidget* pTree : {classTrees().at(0)->m_pChildrenWidget,
		classTrees().at(0)->m_pParentsWidget}) {
		QTRY_COMPARE(pTree->palette().color(QPalette::Base), clrBase);
	}
}

/**
 * The editor's context menu offers all queries; selected text goes before the
 * word under the cursor.
 */
void TestApplication::editorMenu()
{
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.openAt("src/main.c", 28, 12));

	KTextEditor::View* pView = box.editors()->getCurrentPage()->getView();
	QMenu* pMenu = pView->contextMenu();
	QVERIFY(pMenu != nullptr);
	const QStringList slEntries = menuTexts(pMenu);
	QVERIFY2(slEntries.contains(QLatin1String("Cscope")) &&
		slEntries.contains(QLatin1String("Edit in External Editor")) &&
		slEntries.contains(QLatin1String("Close")),
		qPrintable(slEntries.join('|')));

	QMenu* pCscope = nullptr;
	for (const QAction* pAction : pMenu->actions()) {
		if (pAction->text().remove('&') == QLatin1String("Cscope"))
			pCscope = pAction->menu();
	}
	QVERIFY(pCscope != nullptr);
	QCOMPARE(menuTexts(pCscope, true), (QStringList{"References...",
		"Definition...", "Called Functions...", "Calling Functions...",
		"Find Text...", "Find EGrep Pattern...", "Find File...",
		"Including Files...", "Quick Definition", "Call Graph...", "Classes"}));

	const int nWord = pView->document()->line(27)
		.indexOf(QLatin1String("count_items"));
	pView->setSelection(KTextEditor::Range(27, nWord, 27, nWord + 11));
	QString sSymbol;
	onDialog<SymbolDlg>(&context, [&sSymbol](SymbolDlg* pDlg) {
		sSymbol = pDlg->m_pSymbolHC->currentText();
		pDlg->m_pCancelButton->click();
	});
	QVERIFY(chooseEntry(pCscope, QStringLiteral("Definition...")));
	QCOMPARE(sSymbol, QStringLiteral("count_items"));
}

/**
 * A query without a result shows one row that opens nothing; cscope
 * does not find non-ASCII text.
 */
void TestApplication::emptyResults()
{
	const QList<Record> listNone = {{"No results", "", "", ""}};
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());

	QVERIFY(box.query(CscopeTool::Definition,
		QStringLiteral("no_such_symbol")));
	QCOMPARE(box.records(box.currentView()), listNone);
	box.currentView()->setCurrentItem(box.currentView()->topLevelItem(0));
	QTest::keyClick(box.currentView(), Qt::Key_Return);
	QCOMPARE(box.editors()->count(), 0);

	// Depends on the cscope version: no result, or the right line
	QVERIFY(box.query(CscopeTool::Text, QStringLiteral("Grüße")));
	QCOMPARE(tabTitle(box.queryTabs(), box.queryTabs()->currentIndex()),
		QStringLiteral("Search for Grüße"));
	const QList<Record> listFound = box.records(box.currentView());
	if (listFound != listNone) {
		QCOMPARE(listFound, (QList<Record>{{"<unknown>", "src/util/log.c", "2",
			box.sourceLine("src/util/log.c", 2)}}));
	}
}

/**
 * Alt+Down and Alt+Up walk through the results, also from the editor that the
 * first one opens. The Line column is right-aligned.
 */
void TestApplication::resultKeys()
{
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.query(CscopeTool::Reference, QStringLiteral("log_msg")));

	const QueryView* pView = box.currentView();
	for (int i = 0; i < pView->topLevelItemCount(); i++) {
		QVERIFY(pView->topLevelItem(i)->textAlignment(2) & Qt::AlignRight);
		QVERIFY(!(pView->topLevelItem(i)->textAlignment(1) & Qt::AlignRight));
	}

	const auto press = [&box](Qt::Key key) {
		QWidget* pFocus = QApplication::focusWidget();
		QTest::keyClick(pFocus != nullptr ? pFocus : box.m_pWindow, key,
			Qt::AltModifier);
	};
	for (const char* szCursor : {"include/util.h:5:1", "src/main.c:11:1",
		"src/main.c:14:1"}) {
		press(Qt::Key_Down);
		QTRY_COMPARE(box.cursor(), QLatin1String(szCursor));
	}
	press(Qt::Key_Up);
	QTRY_COMPARE(box.cursor(), QStringLiteral("src/main.c:11:1"));
	press(Qt::Key_Up);
	press(Qt::Key_Up);
	QTRY_COMPARE(box.cursor(), QStringLiteral("include/util.h:5:1"));
	for (int i = 0; i < 10; i++)
		press(Qt::Key_Down);
	QTRY_COMPARE(box.cursor(), QStringLiteral("src/util/log.c:7:1"));
}

/**
 * A query reuses an unlocked page and spares a locked one; new and closed
 * pages.
 */
void TestApplication::queryPages()
{
	Sandbox box;
	QObject context;
	QString sText;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QTabWidget* pTabs = box.queryTabs();
	QAction* pLock = box.action("query_toggle_locked");
	const auto current = [pTabs]() {
		return tabTitle(pTabs, pTabs->currentIndex());
	};

	// The same tab
	QCOMPARE(pTabs->count(), 1);
	QCOMPARE(tabTitle(pTabs, 0), QStringLiteral("Query"));
	QVERIFY(box.query(CscopeTool::Reference, QStringLiteral("log_msg")));
	QVERIFY(box.query(CscopeTool::Reference, QStringLiteral("factorial")));
	QCOMPARE(pTabs->count(), 1);
	QCOMPARE(tabTitle(pTabs, 0), QStringLiteral("References to factorial"));
	QStringList slFound;
	for (const Record& rec : box.records(box.view(0)))
		slFound << rec.at(0) + ' ' + rec.at(1) + ':' + rec.at(2);
	QCOMPARE(slFound, (QStringList{"unknown include/shapes.h:17",
		"run_app src/main.c:29", "factorial src/shapes.c:24",
		"factorial src/shapes.c:26"}));

	// A locked page stays
	pLock->trigger();
	QVERIFY(pLock->isChecked());
	QVERIFY(box.query(CscopeTool::Definition, QStringLiteral("run_app")));
	QTRY_COMPARE(box.cursor(), QStringLiteral("src/main.c:19:1"));
	QCOMPARE(current(), QStringLiteral("Definition of run_app"));
	QVERIFY(!pLock->isChecked());
	const int nLocked = box.findTab(QStringLiteral("References to factorial"));
	QVERIFY(nLocked >= 0);
	pTabs->setCurrentIndex(nLocked);
	QVERIFY(pLock->isChecked());
	pLock->trigger();
	QVERIFY(!pLock->isChecked());
	QVERIFY(!qobject_cast<QueryPageBase*>(pTabs->widget(nLocked))->isLocked());

	// New asks for a query. Cancel changes nothing
	int nCount = pTabs->count();
	bool bAsked = false;
	onDialog<SymbolDlg>(&context, [&](SymbolDlg* pDlg) {
		bAsked = true;
		QCOMPARE(pDlg->m_pTypeCombo->currentText(),
			QStringLiteral("References to"));
		pDlg->m_pCancelButton->click();
	});
	box.action("query_new")->trigger();
	QVERIFY(bAsked);
	QCOMPARE(pTabs->count(), nCount);
	QCOMPARE(current(), QStringLiteral("References to factorial"));

	// The query gets a new page, though the current one is not locked
	askQuery(&context, QStringLiteral("log_msg"));
	box.action("query_new")->trigger();
	QVERIFY(box.waitQuery());
	QCOMPARE(pTabs->count(), nCount + 1);
	QCOMPARE(current(), QStringLiteral("References to log_msg"));
	QCOMPARE(box.currentView()->topLevelItemCount(), 8);
	QVERIFY(box.findTab(QStringLiteral("References to factorial")) >= 0);

	// The menu of a tab selects the tab
	const int nTab = box.findTab(QStringLiteral("References to factorial"));
	QVERIFY(nTab != pTabs->currentIndex());
	QStringList slEntries;
	QTimer::singleShot(100, &context, [&slEntries]() {
		auto* pMenu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
		if (pMenu != nullptr) {
			slEntries = menuTexts(pMenu, true);
			pMenu->close();
		}
	});
	emit pTabs->tabBar()->customContextMenuRequested(
		pTabs->tabBar()->tabRect(nTab).center());
	QCOMPARE(slEntries, (QStringList{"New", "Refresh", "Lock/Unlock",
		"Filter...", "Show All", "Close"}));
	QCOMPARE(pTabs->currentIndex(), nTab);

	// Closing: no question, then the question for a locked page
	nCount = pTabs->count();
	emit pTabs->tabCloseRequested(box.findTab(
		QStringLiteral("References to log_msg")));
	QCOMPARE(pTabs->count(), nCount - 1);
	pTabs->setCurrentIndex(box.findTab(
		QStringLiteral("References to factorial")));
	pLock->trigger();
	answerMessageBox(&context, QMessageBox::No, &sText);
	box.action("query_close")->trigger();
	QCOMPARE(sText, QStringLiteral(
		"You about about to close a locked page.\nAre you sure?"));
	QCOMPARE(pTabs->count(), nCount - 1);
	answerMessageBox(&context, QMessageBox::Yes, &sText);
	box.action("query_close")->trigger();
	QCOMPARE(pTabs->count(), nCount - 2);
	QCOMPARE(box.findTab(QStringLiteral("References to factorial")), -1);

	// A call tree has its own window and needs no page
	nCount = pTabs->count();
	onDialog<SymbolDlg>(&context, [](SymbolDlg* pDlg) {
		pDlg->setType(SymbolDlg::CallTree);
		pDlg->m_pSymbolHC->setCurrentText(QStringLiteral("run_app"));
		pDlg->m_pOKButton->click();
	});
	box.action("query_new")->trigger();
	QCOMPARE(box.callTrees().size(), 1);
	QCOMPARE(pTabs->count(), nCount);
}

/**
 * Refresh runs the query of a page again and brings back removed
 * records.
 */
void TestApplication::queryRefresh()
{
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());

	// A page without a query
	box.action("query_refresh")->trigger();
	QCOMPARE(box.currentView()->topLevelItemCount(), 0);

	QVERIFY(box.query(CscopeTool::Reference, QStringLiteral("log_msg")));
	QCOMPARE(box.currentView()->topLevelItem(5)->text(2), QStringLiteral("29"));
	QVERIFY(chooseEntry(box.resultMenu(5, 0), QStringLiteral("Remove Item")));
	QCOMPARE(box.currentView()->topLevelItemCount(), 7);
	for (const Record& rec : box.records(box.currentView()))
		QVERIFY(rec.at(2) != QLatin1String("29"));
	box.action("query_refresh")->trigger();
	QVERIFY(box.waitQuery());
	QCOMPARE(box.currentView()->topLevelItemCount(), 8);

	QVERIFY(box.query(CscopeTool::Calling, QStringLiteral("log_msg")));
	QCOMPARE(box.currentView()->topLevelItemCount(), 6);

	// cscope compares whole seconds
	QTest::qWait(1100);
	const QString sMain = box.path(QStringLiteral("src/main.c"));
	QString sSource = readFile(sMain);
	QFile file(sMain);
	QVERIFY(file.open(QIODevice::WriteOnly));
	file.write(sSource.replace(QLatin1String("\treturn run_app()"),
		QLatin1String("\tlog_msg(\"x\", 1);\n\treturn run_app()")).toUtf8());
	file.close();
	box.action("cscope_rebuild")->trigger();
	QVERIFY(box.waitBuilt());
	box.action("query_refresh")->trigger();
	QVERIFY(box.waitQuery());
	const QList<Record> listRecords = box.records(box.currentView());
	QCOMPARE(listRecords.size(), 7);
	QVERIFY(listRecords.contains(Record{"main", "src/main.c", "36",
		"log_msg(\"x\", 1);"}));
}

/**
 * The context menu of a result: entries, Copy, Find Definition and View Source.
 */
void TestApplication::resultMenus()
{
	const QStringList slCopy = {"Copy Function", "Copy File",
		"Copy Line Number", "Copy Text"};
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.query(CscopeTool::Reference, QStringLiteral("log_msg")));

	// Row 4 is in run_app(), row 0 is <global>
	const QTreeWidgetItem* pItem = box.currentView()->topLevelItem(4);
	QCOMPARE(pItem->text(0), QStringLiteral("run_app"));
	for (int nCol = 0; nCol < 4; nCol++) {
		QMenu* pMenu = box.resultMenu(4, nCol);
		QVERIFY(pMenu->isVisible());
		QCOMPARE(menuTexts(pMenu), (QStringList{"View Source",
			"Find Definition", slCopy.at(nCol), "Filter...", "Show All",
			"Remove Item"}));
		QCOMPARE(menuTexts(pMenu, true).contains(
			QLatin1String("Find Definition")), nCol == 0);
		QVERIFY(chooseEntry(pMenu, slCopy.at(nCol)));
		QCOMPARE(QApplication::clipboard()->text(), pItem->text(nCol));
	}
	QVERIFY(!chooseEntry(box.resultMenu(0, 0),
		QStringLiteral("Find Definition")));

	QVERIFY(chooseEntry(box.resultMenu(4, 0), QStringLiteral("View Source")));
	QTRY_COMPARE(box.cursor(), QStringLiteral("src/main.c:28:1"));
	QVERIFY(chooseEntry(box.resultMenu(4, 0),
		QStringLiteral("Find Definition")));
	QTRY_COMPARE(box.cursor(), QStringLiteral("src/main.c:19:1"));
	QVERIFY(QApplication::activeModalWidget() == nullptr);
}

/**
 * Filters hide rows, work on the visible rows only, and can be negated.
 */
void TestApplication::resultFilter()
{
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.query(CscopeTool::Reference, QStringLiteral("log_msg")));
	QueryView* pView = box.currentView();

	const auto visible = [&]() {
		const QList<Record> listRecords = box.records(pView);
		QStringList slVisible;
		for (int i = 0; i < listRecords.size(); i++) {
			if (!pView->topLevelItem(i)->isHidden()) {
				slVisible << listRecords.at(i).at(1) + ':' +
					listRecords.at(i).at(2);
			}
		}
		return slVisible;
	};
	const QStringList slAll = visible();
	const QStringList slUtil = {"include/util.h:5", "src/util/log.c:7"};
	QStringList slMain = slAll;
	slMain.removeAll(slUtil.at(0));
	slMain.removeAll(slUtil.at(1));
	QCOMPARE(slAll.size(), 8);
	QCOMPARE(slMain.size(), 6);

	// The root may hold the searched text, so use "/util"
	onDialog<SearchResultsDlg>(&context, [](SearchResultsDlg* pDlg) {
		QStringList slColumns;
		for (int i = 0; i < pDlg->m_pColumnCB->count(); i++)
			slColumns << pDlg->m_pColumnCB->itemText(i);

		QCOMPARE(pDlg->windowTitle(), QStringLiteral("Filter Query Results"));
		QCOMPARE(slColumns, (QStringList{"Function", "File", "Line", "Text",
			"All"}));
		QCOMPARE(pDlg->m_pColumnCB->currentText(), QStringLiteral("File"));
		QCOMPARE(pDlg->m_pRegExpRadio->text().remove('&'),
			QStringLiteral("RegExp"));
		QCOMPARE(pDlg->m_pSimpRegExpRadio->text(),
			QStringLiteral("Simplified RegExp"));
		pDlg->m_pTextRadio->setChecked(true);
		pDlg->m_pCaseSenCheck->setChecked(true);
		pDlg->m_pNegateCheck->setChecked(false);
		pDlg->m_pSearchHC->setCurrentText(QStringLiteral("/util"));
		pDlg->m_pOKButton->click();
	});
	QVERIFY(chooseEntry(box.resultMenu(0, 1), QStringLiteral("Filter...")));
	QCOMPARE(visible(), slUtil);

	// On the rows that are left
	onDialog<SearchResultsDlg>(&context, [](SearchResultsDlg* pDlg) {
		QCOMPARE(pDlg->m_pColumnCB->currentText(), QStringLiteral("Function"));
		pDlg->m_pRegExpRadio->setChecked(true);
		pDlg->m_pSearchHC->setCurrentText(QStringLiteral("^run"));
		pDlg->m_pOKButton->click();
	});
	QVERIFY(chooseEntry(box.resultMenu(0, 0), QStringLiteral("Filter...")));
	QCOMPARE(visible(), QStringList());
	pView->slotShowAll();
	QCOMPARE(visible(), slAll);

	// An empty pattern changes nothing; the type is remembered
	onDialog<SearchResultsDlg>(&context, [](SearchResultsDlg* pDlg) {
		QVERIFY(pDlg->m_pRegExpRadio->isChecked());
		pDlg->m_pOKButton->click();
	});
	QVERIFY(chooseEntry(box.resultMenu(0, 1), QStringLiteral("Filter...")));
	QCOMPARE(visible(), slAll);

	onDialog<SearchResultsDlg>(&context, [](SearchResultsDlg* pDlg) {
		pDlg->m_pTextRadio->setChecked(true);
		pDlg->m_pNegateCheck->setChecked(true);
		pDlg->m_pSearchHC->setCurrentText(QStringLiteral("/util"));
		pDlg->m_pOKButton->click();
	});
	QVERIFY(chooseEntry(box.resultMenu(0, 1), QStringLiteral("Filter...")));
	QCOMPARE(visible(), slMain);
	QVERIFY(chooseEntry(box.resultMenu(1, 1), QStringLiteral("Show All")));
	QCOMPARE(visible(), slAll);
}

/**
 * The filter dialogue offers the texts of earlier filters, until the project is
 * closed.
 */
void TestApplication::filterHistory()
{
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());

	// Other tests leave their texts
	SearchResultsDlg::resetHistory();
	const auto filter = [&](const QString& sText) {
		QStringList slHistory;
		onDialog<SearchResultsDlg>(&context, [&](SearchResultsDlg* pDlg) {
			slHistory = pDlg->m_pSearchHC->historyItems();
			pDlg->m_pTextRadio->setChecked(true);
			pDlg->m_pNegateCheck->setChecked(false);
			pDlg->m_pSearchHC->setCurrentText(sText);
			pDlg->m_pOKButton->click();
		});
		if (!chooseEntry(box.resultMenu(0, 1), QStringLiteral("Filter...")))
			return QStringList("no menu");
		return slHistory;
	};

	QVERIFY(box.openProject());
	QVERIFY(box.query(CscopeTool::Reference, QStringLiteral("log_msg")));
	QCOMPARE(filter(QStringLiteral("src")), QStringList());
	QCOMPARE(filter(QStringLiteral("main")), QStringList("src"));
	box.currentView()->slotShowAll();
	QCOMPARE(filter(QStringLiteral("util")), (QStringList{"main", "src"}));

	box.action("project_close")->trigger();
	QVERIFY(box.openProject());
	QVERIFY(box.query(CscopeTool::Reference, QStringLiteral("log_msg")));
	QCOMPARE(filter(QStringLiteral("src")), QStringList());
}

/**
 * The menu of a query tab filters its page. Refresh keeps the filter, and a new query
 * on the page removes it.
 */
void TestApplication::filterTabMenu()
{
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.query(CscopeTool::Reference, QStringLiteral("log_msg")));
	auto* pMenu = qobject_cast<QMenu*>(box.m_pWindow->guiFactory()->container(
		QStringLiteral("query_popup"), box.m_pWindow));
	QVERIFY(pMenu != nullptr);
	QTabBar* pBar = box.queryTabs()->tabBar();
	auto* pButton = pBar->findChild<FilterButton*>();
	QVERIFY(pButton != nullptr);
	const auto shown = [&box]() {
		const QueryView* pView = box.currentView();
		int nShown = 0;
		for (int i = 0; i < pView->topLevelItemCount(); i++)
			nShown += !pView->topLevelItem(i)->isHidden();
		return nShown;
	};
	const auto choose = [&](const QString& sEntry) {
		bool bChosen = false;
		QTimer::singleShot(50, &context, [&]() {
			bChosen = pMenu->isVisible() && chooseEntry(pMenu, sEntry);
			pMenu->close();
		});
		emit pBar->customContextMenuRequested(pBar->tabRect(0).center());
		return bChosen;
	};

	QCOMPARE(shown(), 8);
	onDialog<SearchResultsDlg>(&context, [](SearchResultsDlg* pDlg) {
		QCOMPARE(pDlg->m_pColumnCB->currentText(), QStringLiteral("All"));
		pDlg->m_pTextRadio->setChecked(true);
		pDlg->m_pCaseSenCheck->setChecked(true);
		pDlg->m_pNegateCheck->setChecked(false);
		pDlg->m_pSearchHC->setCurrentText(QStringLiteral("src/util"));
		pDlg->m_pOKButton->click();
	});
	QVERIFY(choose(QStringLiteral("Filter...")));
	QCOMPARE(shown(), 1);
	QCOMPARE(pButton->toolTip(), QStringLiteral("Remove the filter"));

	box.action("query_refresh")->trigger();
	QVERIFY(box.waitQuery());
	QCOMPARE(box.currentView()->topLevelItemCount(), 8);
	QCOMPARE(shown(), 1);
	QVERIFY(choose(QStringLiteral("Show All")));
	QCOMPARE(shown(), 8);
	QCOMPARE(pButton->toolTip(), QStringLiteral("Filter the results"));

	// The button does the same
	onDialog<SearchResultsDlg>(&context, [](SearchResultsDlg* pDlg) {
		pDlg->m_pSearchHC->setCurrentText(QStringLiteral("src/util"));
		pDlg->m_pOKButton->click();
	});
	QTest::mouseClick(pButton, Qt::LeftButton);
	QCOMPARE(shown(), 1);

	QVERIFY(box.query(CscopeTool::Reference, QStringLiteral("shape_area")));
	QCOMPARE(box.queryTabs()->count(), 1);
	QCOMPARE(shown(), box.currentView()->topLevelItemCount());
	QCOMPARE(pButton->toolTip(), QStringLiteral("Filter the results"));
}

/**
 * Ctrl+Shift+F filters the current query page wherever the focus is, and shows a
 * hidden query window first.
 */
void TestApplication::filterShortcut()
{
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	const auto* pDock = box.m_pWindow->findChild<QDockWidget*>(
		QStringLiteral("QueryDock"));
	QSignalSpy spy(box.action("query_filter"), &QAction::triggered);
	const auto press = [&](QWidget* pWidget) {
		const qsizetype nCount = spy.count();
		box.m_pWindow->activateWindow();
		if (!QTest::qWaitForWindowActive(box.m_pWindow))
			return false;

		QTest::keyClick(pWidget, Qt::Key_F, Qt::ControlModifier |
			Qt::ShiftModifier);
		return spy.count() == nCount + 1;
	};
	const auto filter = [&](const QString& sText) {
		onDialog<SearchResultsDlg>(&context, [sText](SearchResultsDlg* pDlg) {
			QCOMPARE(pDlg->m_pColumnCB->currentText(), QStringLiteral("All"));
			pDlg->m_pTextRadio->setChecked(true);
			pDlg->m_pNegateCheck->setChecked(false);
			pDlg->m_pSearchHC->setCurrentText(sText);
			pDlg->m_pOKButton->click();
		});
	};
	const auto shown = [&box]() {
		const QueryView* pView = box.currentView();
		int nShown = 0;
		for (int i = 0; i < pView->topLevelItemCount(); i++)
			nShown += !pView->topLevelItem(i)->isHidden();
		return nShown;
	};

	// Without a project and without a page
	{
		ModalGuard guard;
		box.m_pWindow->activateWindow();
		QVERIFY(QTest::qWaitForWindowActive(box.m_pWindow));
		QVERIFY(!box.action("query_filter")->isEnabled());
		QVERIFY(!press(box.m_pWindow));
		QTest::qWait(100);
		QVERIFY(box.openProject());
		box.queries()->slotCloseAll();
		QVERIFY(press(box.m_pWindow));
		QTest::qWait(100);
		QCOMPARE(guard.m_slSeen, QStringList());
	}

	QVERIFY(box.openAt("src/main.c", 1, 1));
	QVERIFY(box.query(CscopeTool::Reference, QStringLiteral("log_msg")));
	QVERIFY(pDock->isVisible());
	QWidget* pEditor = box.editorFocus();
	QVERIFY(pEditor != nullptr);
	filter(QStringLiteral("src/"));
	QVERIFY(press(pEditor));
	QCOMPARE(shown(), 7);

	// On top of a filter
	pEditor = box.editorFocus();
	QVERIFY(pEditor != nullptr);
	filter(QStringLiteral("util"));
	QVERIFY(press(pEditor));
	QCOMPARE(shown(), 1);
	const auto choose = [&box]() {
		QueryView* pView = box.currentView();
		for (int i = 0; i < pView->topLevelItemCount(); i++) {
			if (!pView->topLevelItem(i)->isHidden()) {
				pView->setCurrentItem(pView->topLevelItem(i));
				break;
			}
		}
		QTest::keyClick(pView, Qt::Key_Return);
	};
	choose();
	QTRY_COMPARE(box.cursor(), QStringLiteral("src/util/log.c:7:1"));
	QVERIFY(pDock->isVisible());

	// A hidden window appears, and hides again after a selection
	box.currentView()->slotShowAll();
	box.action("view_toggle_query_dock")->trigger();
	QVERIFY(!pDock->isVisible());
	pEditor = box.editorFocus();
	QVERIFY(pEditor != nullptr);
	filter(QStringLiteral("util"));
	QVERIFY(press(pEditor));
	QVERIFY(pDock->isVisible());
	QCOMPARE(shown(), 2);

	// The filter of a visible window does not change that
	filter(QStringLiteral("src/"));
	QVERIFY(press(box.m_pWindow));
	QVERIFY(pDock->isVisible());
	QCOMPARE(shown(), 1);
	choose();
	QTRY_VERIFY(!pDock->isVisible());
}

/**
 * A hidden query window is shown for a query and hidden again when a record
 * is chosen; a visible one stays.
 */
void TestApplication::queryWindowHides()
{
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	const auto* pDock = box.m_pWindow->findChild<QDockWidget*>(
		QStringLiteral("QueryDock"));
	const auto choose = [&box](int nRow) {
		QueryView* pView = box.currentView();
		pView->setCurrentItem(pView->topLevelItem(nRow));
		QTest::keyClick(pView, Qt::Key_Return);
	};

	for (bool bVisible : {true, false}) {
		if (!bVisible)
			box.action("view_toggle_query_dock")->trigger();
		QCOMPARE(pDock->isVisible(), bVisible);

		askQuery(&context, QStringLiteral("log_msg"));
		box.action("cscope_references")->trigger();
		QVERIFY(pDock->isVisible());
		QVERIFY(box.waitQuery());
		QVERIFY(pDock->isVisible());
		choose(bVisible ? 4 : 2);
		QTRY_COMPARE(box.cursor(), QLatin1String(
			bVisible ? "src/main.c:28:1" : "src/main.c:14:1"));
		QCOMPARE(pDock->isVisible(), bVisible);
		QCOMPARE(box.action("view_toggle_query_dock")->isChecked(), bVisible);
	}
}

/**
 * Cscope > Call Graph opens a separate window, which can be closed; a new one
 * shows the view used last, also after a restart.
 */
void TestApplication::callGraphWindow()
{
	const QString sTreeHelp = QStringLiteral(
		"Right-click a tree item for more options.");
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());

	onDialog<SymbolDlg>(&context, [](SymbolDlg* pDlg) {
		QCOMPARE(pDlg->m_pTypeCombo->currentText(),
			QStringLiteral("Call graph for"));
		QTest::keyClicks(pDlg->m_pSymbolHC, QStringLiteral("run_app"));
		QTest::keyClick(pDlg->m_pSymbolHC, Qt::Key_Return);
	});
	box.action("cscope_call_tree")->trigger();
	QCOMPARE(box.callTrees().size(), 1);
	QPointer<CallTreeDlg> pDlg = box.callTrees().at(0);
	QVERIFY(pDlg->isWindow());
	QVERIFY(!pDlg->isModal());
	for (Qt::WindowType hint : {Qt::WindowTitleHint,
		Qt::WindowMinimizeButtonHint, Qt::WindowMaximizeButtonHint,
		Qt::WindowCloseButtonHint}) {
		QVERIFY2(pDlg->windowFlags().testFlag(hint),
			qPrintable(QString::number(hint, 16)));
	}

	QVERIFY(pDlg->m_pGraphButton->isChecked());
	QCOMPARE(pDlg->windowTitle(), QStringLiteral("Call Graph"));
	QVERIFY(pDlg->m_pGraphGroup->isEnabled());
	QCOMPARE(pDlg->m_pHelpLabel->text(), QStringLiteral("Right-click a "
		"function node or an arrow head for more options."));
	pDlg->m_pCalledButton->click();
	QCOMPARE(pDlg->windowTitle(), QStringLiteral("Called Functions Tree"));
	QVERIFY(!pDlg->m_pGraphGroup->isEnabled());
	QCOMPARE(pDlg->m_pHelpLabel->text(), sTreeHelp);
	pDlg->m_pCallingButton->click();
	QCOMPARE(pDlg->windowTitle(), QStringLiteral("Calling Functions Tree"));
	QVERIFY(!pDlg->m_pGraphGroup->isEnabled());
	QCOMPARE(pDlg->m_pHelpLabel->text(), sTreeHelp);
	pDlg->close();
	QTRY_VERIFY(pDlg.isNull());

	for (bool bRestart : {false, true}) {
		if (bRestart) {
			// The new window must read the view from the file
			QVERIFY(box.m_pWindow->close());
			Config().setDefGraphView(0);
			CallTreeDlg::setDefaultView(0);
			QVERIFY(box.openWindow());
			QVERIFY(box.openProject());
		}

		pDlg = box.callTree(&context, QStringLiteral("main"));
		QVERIFY(pDlg != nullptr);
		QVERIFY(pDlg->m_pCallingButton->isChecked());
		QCOMPARE(pDlg->m_pStack->currentIndex(), 2);
		pDlg->close();
		QTRY_VERIFY(pDlg.isNull());
	}
}

/**
 * The called functions tree: order of the children, expanding, leaves, opening
 * a call and the context menu.
 */
void TestApplication::calledTree()
{
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	CallTreeDlg* pDlg = box.callTree(&context, QStringLiteral("run_app"));
	QVERIFY(pDlg != nullptr);
	pDlg->m_pCalledButton->click();

	QTreeWidget* pTree = pDlg->m_pCalledWidget;
	QCOMPARE(pTree->topLevelItemCount(), 1);
	QTreeWidgetItem* pRoot = pTree->topLevelItem(0);
	QCOMPARE(pRoot->text(0), QStringLiteral("run_app"));
	QTRY_VERIFY(pTree->isEnabled());
	QVERIFY(pRoot->isExpanded());
	QCOMPARE(childTexts(pRoot), (QStringList{"str_reverse 27", "log_msg 28",
		"count_items 28", "Count_Items 28", "log_msg 29", "factorial 29",
		"log_msg 30", "is_even 30", "process_items 31"}));
	QCOMPARE(pRoot->child(0)->text(1), box.path("src/main.c"));
	QCOMPARE(pRoot->child(0)->text(3), box.sourceLine("src/main.c", 27));
	QStringList slHeader;
	for (int i = 0; i < pTree->columnCount(); i++)
		slHeader << pTree->headerItem()->text(i);
	QCOMPARE(slHeader, (QStringList{"Function", "File", "Line", "Text"}));

	QTreeWidgetItem* pProcess = pRoot->child(8);
	QCOMPARE(expandNode(pProcess), (QStringList{"log_msg 11",
		"compute_area 13", "log_msg 14", "log_msg 15"}));
	QCOMPARE(expandNode(pProcess->child(1)), QStringList{"fn 20"});
	QCOMPARE(pProcess->child(1)->child(0)->text(1), box.path("src/shapes.c"));
	QTRY_COMPARE(cutTexts(pTree), QStringList());

	// A leaf loses its marker; a queried node is not queried again
	QTreeWidgetItem* pLeaf = pRoot->child(2);
	QCOMPARE(pLeaf->childIndicatorPolicy(), QTreeWidgetItem::ShowIndicator);
	QCOMPARE(expandNode(pLeaf), QStringList());
	QCOMPARE(pLeaf->childIndicatorPolicy(),
		QTreeWidgetItem::DontShowIndicator);
	pTree->collapseItem(pProcess);
	pTree->expandItem(pProcess);
	QVERIFY(pTree->isEnabled());

	// Double-click and Enter open the call, and do not collapse the node
	pTree->scrollToItem(pProcess);
	const QPoint ptItem = pTree->visualRect(
		pTree->indexFromItem(pProcess, 0)).center();
	QTest::mouseClick(pTree->viewport(), Qt::LeftButton, {}, ptItem);
	QTest::mouseDClick(pTree->viewport(), Qt::LeftButton, {}, ptItem);
	QTRY_COMPARE(box.cursor(), QStringLiteral("src/main.c:31:1"));
	QVERIFY(pProcess->isExpanded());
	pTree->setCurrentItem(pRoot->child(5));
	QTest::keyClick(pTree, Qt::Key_Return);
	QTRY_COMPARE(box.cursor(), QStringLiteral("src/main.c:29:1"));
	QStringList slHistory;
	for (int i = 0; i < box.queryTabs()->count(); i++) {
		if (box.queryTabs()->widget(i)->inherits("HistoryPage")) {
			for (const Record& rec : box.records(box.view(i)))
				slHistory << rec.at(1) + ':' + rec.at(2);
		}
	}
	QVERIFY2(slHistory.contains(QLatin1String("src/main.c:31")) &&
		slHistory.contains(QLatin1String("src/main.c:29")),
		qPrintable(slHistory.join(' ')));

	const auto menu = [pTree](QTreeWidgetItem* pItem) {
		pTree->scrollToItem(pItem);
		emit pTree->customContextMenuRequested(
			pTree->visualItemRect(pItem).topLeft() + QPoint(2, 2));
		return pTree->findChild<QueryResultsMenu*>();
	};
	QCOMPARE(menuTexts(menu(pRoot->child(5))), (QStringList{"View Source",
		"Find Definition", "Copy Function", "Filter...", "Show All",
		"Remove Item"}));
	QVERIFY(chooseEntry(menu(pRoot->child(5)),
		QStringLiteral("Copy Function")));
	QCOMPARE(QApplication::clipboard()->text(), QStringLiteral("factorial"));

	// A filter works on the top level, which is the root
	for (const char* szPattern : {"run_app", "factorial"}) {
		onDialog<SearchResultsDlg>(&context, [szPattern](
			SearchResultsDlg* pFilterDlg) {
			pFilterDlg->m_pTextRadio->setChecked(true);
			pFilterDlg->m_pNegateCheck->setChecked(false);
			pFilterDlg->m_pSearchHC->setCurrentText(QLatin1String(szPattern));
			pFilterDlg->m_pOKButton->click();
		});
		QVERIFY(chooseEntry(menu(pRoot->child(5)),
			QStringLiteral("Filter...")));
		QCOMPARE(pRoot->isHidden(), szPattern[0] == 'f');
		QVERIFY(!pRoot->child(0)->isHidden());
	}
	static_cast<QueryView*>(pTree)->slotShowAll();
	QVERIFY(!pRoot->isHidden());

	pDlg->m_pGraphButton->click();
}

/**
 * The calling functions tree, and trees of recursive functions.
 */
void TestApplication::callingAndRecursiveTrees()
{
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());

	CallTreeDlg* pDlg = box.callTree(&context, QStringLiteral("log_msg"));
	QVERIFY(pDlg != nullptr);
	pDlg->m_pCallingButton->click();
	QTreeWidget* pTree = pDlg->m_pCallingWidget;
	QTRY_VERIFY(pTree->isEnabled());
	QTreeWidgetItem* pItem = pTree->topLevelItem(0);
	QCOMPARE(childTexts(pItem), (QStringList{"process_items 11",
		"process_items 14", "process_items 15", "run_app 28", "run_app 29",
		"run_app 30"}));
	pItem = pItem->child(3);
	QCOMPARE(expandNode(pItem), QStringList{"main 36"});
	pItem = pItem->child(0);
	QCOMPARE(expandNode(pItem), QStringList());
	QCOMPARE(pItem->childIndicatorPolicy(),
		QTreeWidgetItem::DontShowIndicator);

	const struct { const char* szRoot; QStringList slLevels; } trees[] = {
		{"factorial", {"factorial 26", "factorial 26", "factorial 26",
			"factorial 26"}},
		{"is_even", {"is_odd 32", "is_even 37", "is_odd 32", "is_even 37"}}};
	for (const auto& tree : trees) {
		pDlg = box.callTree(&context, QLatin1String(tree.szRoot));
		QVERIFY(pDlg != nullptr);
		if (!pDlg->m_pCalledButton->isChecked())
			pDlg->m_pCalledButton->click();
		pItem = pDlg->m_pCalledWidget->topLevelItem(0);
		for (const QString& sLevel : tree.slLevels) {
			QTRY_VERIFY(pDlg->m_pCalledWidget->isEnabled());
			QCOMPARE(expandNode(pItem), QStringList{sLevel});
			pItem = pItem->child(0);
		}
	}

	pDlg->m_pGraphButton->click();
}

/**
 * A call tree is stored when the project is closed and comes back with its
 * view and expanded nodes; closing it deletes its file.
 */
void TestApplication::callTreeRestored()
{
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	CallTreeDlg* pDlg = box.callTree(&context, QStringLiteral("run_app"));
	QVERIFY(pDlg != nullptr);
	pDlg->m_pCalledButton->click();
	QTRY_VERIFY(pDlg->m_pCalledWidget->isEnabled());
	QCOMPARE(expandNode(pDlg->m_pCalledWidget->topLevelItem(0)->child(8))
		.size(), 4);
	QVERIFY(box.closeProject());
	const QString sFile = QStringLiteral("run_app1");
	QVERIFY(box.callTrees().isEmpty());

	const QString sPath = box.projDir() + '/' + sFile;
	const QJsonObject obj = QJsonDocument::fromJson(
		readFile(sPath).toUtf8()).object();
	QCOMPARE(obj["format"].toString(), QStringLiteral("kscope-calltree"));
	QCOMPARE(obj["view"].toInt(-1), 1);
	QCOMPARE(obj["called"].toArray().size(), 1 + 9 + 4);
	QCOMPARE(obj["calling"].toArray().size(), 1);
	QVERIFY(obj["graph"].isObject());
	QCOMPARE(box.session().readEntry("CallTreeFiles", QStringList()),
		QStringList{sFile});

	QVERIFY(box.openProject());
	QCOMPARE(box.callTrees().size(), 1);
	QPointer<CallTreeDlg> pLoaded = box.callTrees().at(0);
	QCOMPARE(pLoaded->windowTitle(), QStringLiteral("Called Functions Tree"));
	const QTreeWidgetItem* pRoot = pLoaded->m_pCalledWidget->topLevelItem(0);
	QCOMPARE(pRoot->text(0), QStringLiteral("run_app"));
	QVERIFY(pRoot->isExpanded());
	QCOMPARE(pRoot->childCount(), 9);
	// Loaded trees are sorted by function
	const QTreeWidgetItem* pProcess = nullptr;
	for (int i = 0; i < pRoot->childCount(); i++) {
		if (pRoot->child(i)->text(0) == QLatin1String("process_items"))
			pProcess = pRoot->child(i);
	}
	QVERIFY(pProcess != nullptr);
	QVERIFY(pProcess->isExpanded());
	QStringList slChildren = childTexts(pProcess);
	slChildren.sort();
	QCOMPARE(slChildren, (QStringList{"compute_area 13", "log_msg 11",
		"log_msg 14", "log_msg 15"}));
	QTRY_COMPARE(cutTexts(pLoaded->m_pCalledWidget), QStringList());

	pLoaded->m_pGraphButton->click();
	QVERIFY(QFile::exists(sPath));
	pLoaded->close();
	QVERIFY(!QFile::exists(sPath));
	QTRY_VERIFY(pLoaded.isNull());
}

/**
 * A locked query and a call graph come back in a new window if their texts are
 * neither file names nor C identifiers.
 */
void TestApplication::unusualNamesRestored()
{
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.query(CscopeTool::Text, QStringLiteral("a/b")));
	box.queries()->slotLockCurrent(true);
	CallTreeDlg* pDlg = box.m_pWindow->findChild<CallTreeManager*>()
		->addDialog();
	pDlg->setRoot(QStringLiteral("<global>"));
	pDlg->m_pGraphWidget->addCall({"<global>", "Foo::bar",
		box.path("src/main.c"), "5", "x"});
	pDlg->show();

	QVERIFY(box.closeProject());
	QCOMPARE(box.session().readEntry("QueryFiles", QStringList()),
		QStringList{"Search_for_a_b1"});
	QCOMPARE(box.session().readEntry("CallTreeFiles", QStringList()),
		QStringList{"_global_1"});

	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	const int nTab = box.findTab(QStringLiteral("Search for a/b"));
	QVERIFY(nTab >= 0);
	QVERIFY(qobject_cast<QueryPageBase*>(box.queryTabs()->widget(nTab))
		->isLocked());
	QCOMPARE(box.callTrees().size(), 1);
	const auto& dictNodes = box.callTrees().at(0)->m_pGraphWidget->getNodes();
	QCOMPARE(dictNodes.size(), 2);
	QVERIFY(dictNodes.contains(QStringLiteral("<global>")));
	QVERIFY(dictNodes.contains(QStringLiteral("Foo::bar")));
}

/**
 * The call graph with the real dot: first node, called functions, opening a
 * call, a cycle, Find Definition and Remove.
 */
void TestApplication::callGraph()
{
	if (QStandardPaths::findExecutable(QStringLiteral("dot")).isEmpty())
		QSKIP("dot not installed");

	const QStringList slRunApp = {"run_app Count_Items 28",
		"run_app count_items 28", "run_app factorial 29", "run_app is_even 30",
		"run_app log_msg 30", "run_app process_items 31",
		"run_app str_reverse 27"};
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	CallTreeDlg* pDlg = box.callTree(&context, QStringLiteral("run_app"));
	QVERIFY(pDlg != nullptr);
	GraphWidget* pGraph = pDlg->m_pGraphWidget;
	const auto node = [pGraph](const char* szFunc) {
		return pGraph->getNodes().value(QLatin1String(szFunc));
	};

	QCOMPARE(pGraph->getNodes().keys(), QStringList{"run_app"});
	QTRY_VERIFY(node("run_app")->isVisible() && pGraph->updatesEnabled());
	QCOMPARE(node("run_app")->brush().color(),
		GraphWidget::defaultPrefs().clrNode);
	QCOMPARE(pGraph->backgroundBrush().color(),
		GraphWidget::defaultPrefs().clrBack);
	QStringList slMenu;
	for (const QAction* pAction : pGraph->findChild<QMenu*>(
		QStringLiteral("graphNodeMenu"))->actions()) {
		slMenu << (pAction->isSeparator() ? QStringLiteral("# ") : QString()) +
			pAction->text();
	}
	QCOMPARE(slMenu, (QStringList{"# Called Functions", "Show",
		"List/Filter...", "Hide", "# Calling Functions", "Show",
		"List/Filter...", "Hide", "# This Function", "Find Definition",
		"Remove"}));

	// One edge per pair, with the last call
	QVERIFY(nodeMenuDraw(pGraph, QStringLiteral("run_app"), "showCalled"));
	QCOMPARE(graphEdges(pGraph), slRunApp);
	QCOMPARE(pGraph->getNodes().size(), 8);
	GraphEdge* pEdge = node("run_app")->getOutEdges().value(
		QStringLiteral("log_msg"));
	QCOMPARE(pEdge->getTip(), box.sourceLine("src/main.c", 30) +
		QStringLiteral("<br><i>") + box.path("src/main.c") +
		QStringLiteral("</i>:30"));
	QVERIFY(graphMenu(pGraph, QRectF(pEdge->tipRect()).center(),
		"graphEdgeMenu", "openCall"));
	QTRY_COMPARE(box.cursor(), QStringLiteral("src/main.c:30:1"));

	QVERIFY(nodeMenuDraw(pGraph, QStringLiteral("is_even"), "showCalled"));
	QVERIFY(nodeMenuDraw(pGraph, QStringLiteral("is_odd"), "showCalled"));
	QCOMPARE(graphEdges(pGraph), QStringList({"is_even is_odd 32",
		"is_odd is_even 37"}) + slRunApp);
	QCOMPARE(pGraph->getNodes().size(), 9);

	QVERIFY(nodeMenu(pGraph, QStringLiteral("log_msg"), "findDef"));
	QTRY_COMPARE(box.cursor(), QStringLiteral("src/util/log.c:7:1"));
	QVERIFY(QApplication::activeModalWidget() == nullptr);
	QVERIFY(nodeMenuDraw(pGraph, QStringLiteral("count_items"), "removeNode"));
	QVERIFY(node("count_items") == nullptr);
	QCOMPARE(pGraph->getNodes().size(), 8);
	QVERIFY(!graphEdges(pGraph).contains(slRunApp.at(1)));
}

/**
 * List/Filter replaces the calls in the graph by the listed ones; Cancel
 * changes nothing.
 */
void TestApplication::callGraphList()
{
	if (QStandardPaths::findExecutable(QStringLiteral("dot")).isEmpty())
		QSKIP("dot not installed");

	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	CallTreeDlg* pDlg = box.callTree(&context, QStringLiteral("run_app"));
	QVERIFY(pDlg != nullptr);
	GraphWidget* pGraph = pDlg->m_pGraphWidget;
	QTRY_VERIFY(pGraph->updatesEnabled());

	for (bool bAccept : {false, true}) {
		onDialog<QueryViewDlg>(&context, [bAccept](QueryViewDlg* pListDlg) {
			QueryView* pView = pListDlg->m_pView;
			QTRY_COMPARE(pView->topLevelItemCount(), 9);
			QTRY_VERIFY(pView->isEnabled());
			QCOMPARE(pView->topLevelItem(0)->text(0),
				QStringLiteral("str_reverse"));
			pView->slotRemoveItem(pView->topLevelItem(0));
			(bAccept ? pListDlg->buttonOk : pListDlg->buttonCancel)->click();
		});
		if (bAccept) {
			QVERIFY(nodeMenuDraw(pGraph, QStringLiteral("run_app"),
				"listCalled"));
		}
		else {
			QVERIFY(nodeMenu(pGraph, QStringLiteral("run_app"), "listCalled"));
			QCOMPARE(pGraph->getNodes().size(), 1);
		}
	}

	QCOMPARE(graphEdges(pGraph), (QStringList{"run_app Count_Items 28",
		"run_app count_items 28", "run_app factorial 29", "run_app is_even 30",
		"run_app log_msg 30", "run_app process_items 31"}));
	QCOMPARE(pGraph->getNodes().size(), 7);
}

/**
 * The graph preferences, which survive a restart, and the node that stands
 * for too many calls.
 */
void TestApplication::callGraphLimit()
{
	if (QStandardPaths::findExecutable(QStringLiteral("dot")).isEmpty())
		QSKIP("dot not installed");

	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	CallTreeDlg* pDlg = box.callTree(&context, QStringLiteral("process_items"));
	QVERIFY(pDlg != nullptr);

	onDialog<GraphPrefDlg>(&context, [&context](GraphPrefDlg* pPrefDlg) {
		QCOMPARE(pPrefDlg->windowTitle(),
			QStringLiteral("Call Graph Preferences"));
		QCOMPARE(pPrefDlg->m_pMaxDegSpin->value(), 10);
		int nPage = -1;
		onDialog<PreferencesDlg>(&context, [&nPage](PreferencesDlg* p) {
			nPage = p->currentPage();
			p->reject();
		});
		pPrefDlg->m_pFontButton->click();
		QCOMPARE(nPage, int(PreferencesDlg::Fonts));

		pPrefDlg->m_pMaxDegSpin->setValue(2);
		pPrefDlg->accept();
	});
	pDlg->m_pPrefButton->click();

	// The new limit is read from the file after a restart
	QVERIFY(box.m_pWindow->close());
	Config().setGraphMaxNodeDegree(10);
	GraphWidget::setMaxNodeDegree(10);
	QVERIFY(box.openWindow());
	QCOMPARE(GraphWidget::maxNodeDegree(), 2);

	// Cscope reports the number of records in verbose mode only, which the
	// check at start-up enables
	QVERIFY(box.openProject());
	QCOMPARE(box.callTrees().size(), 1);
	GraphWidget* pGraph = box.callTrees().at(0)->m_pGraphWidget;
	QTRY_VERIFY(pGraph->updatesEnabled());

	QString sText;
	answerMessageBox(&context, QMessageBox::Ok, &sText);
	QVERIFY(nodeMenuDraw(pGraph, QStringLiteral("process_items"),
		"showCalled"));
	QCOMPARE(sText.simplified(), QStringLiteral("The query produced too many "
		"results. A multiple-call node will appear in the graph instead. "
		"Hint: The maximum number of in/out edges can be adjusted by clicking "
		"the dialogue's \"Preferences\" button"));
	QCOMPARE(pGraph->getNodes().size(), 2);
	const GraphNode* pRoot = pGraph->getNodes().value(
		QStringLiteral("process_items"));
	QCOMPARE(const_cast<GraphNode*>(pRoot)->getOutEdges().size(), 1);
	const QString sMulti = const_cast<GraphNode*>(pRoot)->getOutEdges()
		.constBegin().key();
	QVERIFY(pGraph->getNodes().value(sMulti)->isMultiCall());
	QTRY_VERIFY(pGraph->updatesEnabled());
	QCOMPARE(pGraph->getNodes().value(sMulti)->brush().color(),
		GraphWidget::defaultPrefs().clrMultiCall);

	onDialog<QueryViewDlg>(&context, [](QueryViewDlg* pListDlg) {
		QTRY_COMPARE(pListDlg->m_pView->topLevelItemCount(), 4);
		QTRY_VERIFY(pListDlg->m_pView->isEnabled());
		pListDlg->buttonCancel->click();
	});
	QVERIFY(nodeMenu(pGraph, sMulti, "multiCallList", "graphMultiCallMenu"));
	QVERIFY(nodeMenuDraw(pGraph, sMulti, "multiCallRemove",
		"graphMultiCallMenu"));
	QCOMPARE(pGraph->getNodes().keys(), QStringList{"process_items"});
}

/**
 * The zoom and rotate buttons; the orientation survives a restart.
 */
void TestApplication::callGraphZoomRotate()
{
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	CallTreeDlg* pDlg = box.callTree(&context, QStringLiteral("run_app"));
	QVERIFY(pDlg != nullptr);
	GraphWidget* pGraph = pDlg->m_pGraphWidget;

	pDlg->m_pZoomInButton->click();
	pDlg->m_pZoomInButton->click();
	QCOMPARE(pGraph->getZoom(), 4.0);
	pDlg->m_pZoomOutButton->click();
	QCOMPARE(pGraph->getZoom(), 2.0);
	QCOMPARE(pGraph->transform().m11(), 2.0);
	QCOMPARE(GraphWidget::orientation(), QStringLiteral("TB"));
	for (const char* szDir : {"LR", "BT", "RL", "TB", "LR"}) {
		pDlg->m_pRotateButton->click();
		QCOMPARE(GraphWidget::orientation(), QLatin1String(szDir));
	}

	QVERIFY(box.m_pWindow->close());
	Config().setGraphOrientation(QStringLiteral("TB"));
	GraphWidget::setOrientation(QStringLiteral("TB"));
	QVERIFY(box.openWindow());
	QCOMPARE(GraphWidget::orientation(), QStringLiteral("LR"));
}

/**
 * List columns are as wide as their contents: query results, the
 * file list, the tag list and the Project Files dialogue.
 */
void TestApplication::columnsFit()
{
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.query(CscopeTool::Reference, QStringLiteral("log_msg")));
	QTRY_COMPARE(cutTexts(box.currentView()), QStringList());
	QTRY_COMPARE(cutTexts(box.m_pWindow->findChild<FileList*>()->getList()),
		QStringList());

	QVERIFY(box.openAt("src/main.c", 1, 1));
	QTreeWidget* pTags = box.editors()->getCurrentPage()
		->findChild<CtagsList*>()->getList();
	QTRY_VERIFY(pTags->topLevelItemCount() > 0);
	QTRY_COMPARE(cutTexts(pTags), QStringList());

	onDialog<ProjectFilesDlg>(&context, [](ProjectFilesDlg* pDlg) {
		QCOMPARE(pDlg->m_pFileList->topLevelItemCount(), s_slSources.size());
		QTRY_COMPARE(cutTexts(pDlg->m_pFileList), QStringList());
		pDlg->reject();
	});
	box.action("project_add_rem_files")->trigger();
}

/**
 * The embedded editor takes no shortcut away from KScope: a shared one would
 * run neither action.
 */
void TestApplication::editorShortcuts()
{
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.openAt("src/main.c", 1, 1));

	const QList<QAction*> listOwn = box.m_pWindow->actionCollection()->actions();
	QSet<QKeySequence> setOwn;
	for (const QAction* pAction : listOwn) {
		for (const QKeySequence& key : pAction->shortcuts())
			setOwn << key;
	}
	QVERIFY(setOwn.contains(QKeySequence(QStringLiteral("Ctrl+8"))));
	QStringList slShared;
	for (const QAction* pAction : box.m_pWindow->findChildren<QAction*>()) {
		for (const QKeySequence& key : pAction->shortcuts()) {
			if (setOwn.contains(key) &&
				!listOwn.contains(const_cast<QAction*>(pAction)))
				slShared << pAction->objectName() + ' ' + key.toString();
		}
	}
	QCOMPARE(slShared, QStringList());

	QWidget* pView = box.editors()->getCurrentPage()->getView()->focusProxy();
	QVERIFY(pView != nullptr);
	box.m_pWindow->activateWindow();
	pView->setFocus();
	QTRY_VERIFY(pView->hasFocus());
	QString sType;
	onDialog<SymbolDlg>(&context, [&sType](SymbolDlg* pDlg) {
		sType = pDlg->m_pTypeCombo->currentText();
		pDlg->reject();
	});
	QTest::keyClick(pView, Qt::Key_8, Qt::ControlModifier);
	QCOMPARE(sType, QStringLiteral("Files #including"));

	box.m_pWindow->activateWindow();
	pView->setFocus();
	QTRY_VERIFY(pView->hasFocus());
	QTest::keyClick(pView, Qt::Key_O, Qt::ControlModifier | Qt::ShiftModifier);
	QTRY_VERIFY(box.m_pWindow->findChild<FileList*>()->isAncestorOf(
		QApplication::focusWidget()));
}

/**
 * Files open from the file list with a double click, the Enter key and the
 * search box; the window shows the file and the cursor position.
 */
void TestApplication::fileListOpensFiles()
{
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QCOMPARE(box.positionText(), QStringLiteral(" Line: N/A Col: N/A "));

	FileList* pFiles = box.m_pWindow->findChild<FileList*>();
	QTreeWidget* pList = pFiles->getList();
	QVERIFY(doubleClickText(pList, QStringLiteral("main.c"), 1));
	QTRY_COMPARE(box.cursor(), QStringLiteral("src/main.c:1:1"));
	QCOMPARE(box.tabText(), QStringLiteral("main.c"));
	QCOMPARE(box.editors()->tabToolTip(0), box.path("src/main.c"));
	QVERIFY2(box.m_pWindow->windowTitle().startsWith(
		QStringLiteral("sample - ") + box.path("src/main.c")),
		qPrintable(box.m_pWindow->windowTitle()));

	pList->setFocus();
	pList->setCurrentItem(pList->findItems(QStringLiteral("log.c"),
		Qt::MatchExactly, 1).value(0));
	QTest::keyClick(pList, Qt::Key_Return);
	QTRY_COMPARE(box.cursor(), QStringLiteral("src/util/log.c:1:1"));
	QCOMPARE(box.editors()->count(), 2);

	// An open file is activated
	QVERIFY(doubleClickText(pList, QStringLiteral("main.c"), 1));
	QTRY_COMPARE(box.tabText(), QStringLiteral("main.c"));
	QCOMPARE(box.editors()->count(), 2);

	// The search box: prefix matches, then Enter
	box.action("file_open_file_from_list")->trigger();
	auto* pEdit = pFiles->findChild<QLineEdit*>();
	QTRY_VERIFY(pEdit->hasFocus());
	QTest::keyClicks(pEdit, QStringLiteral("s"));
	const auto current = [pList]() { return pList->currentItem()->text(1); };
	const QStringList slMatches = {"shapes.c", "shapes.h", "strutil.c"};
	QVERIFY2(slMatches.contains(current()), qPrintable(current()));
	QStringList slSeen;
	for (int i = 0; i < 8; i++)
		QTest::keyClick(pEdit, Qt::Key_Up);
	for (int i = 0; i < 8; i++) {
		slSeen << current();
		QTest::keyClick(pEdit, Qt::Key_Down);
	}
	slSeen.removeDuplicates();
	slSeen.sort();
	QCOMPARE(slSeen, slMatches);
	QTest::keyClicks(pEdit, QStringLiteral("tr"));
	QCOMPARE(current(), QStringLiteral("strutil.c"));
	QTest::keyClick(pEdit, Qt::Key_Return);
	QTRY_COMPARE(box.cursor(), QStringLiteral("src/util/strutil.c:1:1"));
	QCOMPARE(pEdit->text(), QString());

	// The cursor position
	QVERIFY(box.openAt("src/main.c", 28, 5));
	QCOMPARE(box.positionText(), QStringLiteral(" Line: 28 Col: 5 "));
	QTest::keyClick(box.editorFocus(), Qt::Key_Down);
	QTRY_COMPARE(box.positionText(), QStringLiteral(" Line: 29 Col: 5 "));
}

/**
 * A double click in the file tree opens the file.
 */
void TestApplication::fileTreeOpensFiles()
{
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());

	QVERIFY(box.activateInTree(QStringLiteral("src/util/log.c")));
	QCOMPARE(box.treeRoots(), QStringList{"root"});
	QTRY_COMPARE(box.cursor(), QStringLiteral("src/util/log.c:1:1"));
}

/**
 * The options in the menu of the file tree apply to the next window, too.
 */
void TestApplication::fileTreeOptionsRemembered()
{
	const auto option = [](const Sandbox& box, const char* szName) {
		return box.m_pWindow->findChild<QAction*>(QLatin1String(szName));
	};

	{
		Sandbox box;
		QVERIFY(box.create());
		QVERIFY(box.openWindow());
		QVERIFY(option(box, "tree_dirs_first")->isChecked());
		QVERIFY(!option(box, "tree_show_hidden")->isChecked());
		option(box, "tree_dirs_first")->trigger();
		option(box, "tree_show_hidden")->trigger();
		QVERIFY(box.m_pWindow->close());
	}

	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(!option(box, "tree_dirs_first")->isChecked());
	QVERIFY(option(box, "tree_show_hidden")->isChecked());
}

/**
 * Images that are activated in the file tree are shown in tabs. Commands that
 * need an editor are disabled meanwhile.
 */
void TestApplication::imageFromTree()
{
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(saveImage(box.path("logo.png")));
	QVERIFY(saveImage(box.path("icon.xpm")));
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());

	for (const char* szFile : {"logo.png", "icon.xpm"}) {
		const QString sFile = QLatin1String(szFile);
		QVERIFY(box.openAt("src/main.c", 28, 1));
		QVERIFY(box.action("edit_external_editor")->isEnabled());

		QVERIFY(box.activateInTree(sFile));
		QVERIFY(qobject_cast<ImagePage*>(box.editors()->currentWidget()));
		QCOMPARE(box.tabText(), sFile);
		QVERIFY2(box.m_pWindow->windowTitle().contains(box.path(sFile)),
			qPrintable(box.m_pWindow->windowTitle()));
		QVERIFY(!box.action("edit_external_editor")->isEnabled());
	}
	QCOMPARE(box.editors()->count(), 3);

	QVERIFY(box.openAt("src/main.c", 28, 1));
	QVERIFY(box.action("edit_external_editor")->isEnabled());
}

/**
 * The status bar shows no cursor position for an image, and the external editor
 * cannot be started with the last file instead.
 */
void TestApplication::imageStatus()
{
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(saveImage(box.path("logo.png")));
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());

	QVERIFY(box.openAt("src/main.c", 28, 1));
	QTRY_COMPARE(box.positionText(), QStringLiteral(" Line: 28 Col: 1 "));
	QWidget* pEditor = box.editors()->currentWidget();
	QVERIFY(box.activateInTree("logo.png"));
	QCOMPARE(box.positionText(), QStringLiteral(" Line: N/A Col: N/A "));

	setOptions(&context, box.action("options_configure"), [](PrefOpt* pPage) {
		pPage->m_pBriefQueryCaptCheck->toggle();
	});
	QVERIFY(!box.action("edit_external_editor")->isEnabled());

	box.editors()->setCurrentWidget(pEditor);
	QCOMPARE(box.positionText(), QStringLiteral(" Line: 28 Col: 1 "));
	QVERIFY(box.action("edit_external_editor")->isEnabled());

	// Coming back from an image does not enable a missing external editor
	setOptions(&context, box.action("options_configure"), [](PrefOpt* pPage) {
		pPage->m_pExtEditorEdit->clear();
	});
	QVERIFY(!box.action("edit_external_editor")->isEnabled());
	QVERIFY(box.activateInTree("logo.png"));
	box.editors()->setCurrentWidget(pEditor);
	QVERIFY(!box.action("edit_external_editor")->isEnabled());
}

/**
 * File > Open shows images, too.
 */
void TestApplication::imageFromOpenDialog()
{
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(saveImage(box.path("logo.png")));
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());

	chooseFile(&context, box.path("logo.png"));
	box.action("file_open")->trigger();
	QCOMPARE(box.editors()->count(), 1);
	QVERIFY(qobject_cast<ImagePage*>(box.editors()->currentWidget()));
	QCOMPARE(box.editors()->tabToolTip(0), box.path("logo.png"));
}

/**
 * Images that Qt cannot read are opened in the editor, without a message.
 */
void TestApplication::imageNotShown()
{
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(createFile(box.path("empty.png")));
	QVERIFY(saveImage(box.path("cut.png")));
	QVERIFY(QFile::resize(box.path("cut.png"),
		QFileInfo(box.path("cut.png")).size() / 2));
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());

	ModalGuard guard;
	int nFiles = 0;
	for (const char* szFile : {"empty.png", "cut.png"}) {
		const QString sFile = QLatin1String(szFile);
		QVERIFY(box.activateInTree(sFile));
		QCOMPARE(box.editors()->count(), ++nFiles);
		QVERIFY(box.editors()->getCurrentPage() != nullptr);
		QTRY_COMPARE(box.tabText(), sFile);
		QCOMPARE(guard.m_slSeen, QStringList());
	}
}

/**
 * The file list and drops open images in the editor.
 */
void TestApplication::imageElsewhere()
{
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(saveImage(box.path("icon.xpm")));
	QVERIFY(saveImage(box.path("drop.xpm")));
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());

	emit box.m_pWindow->findChild<FileList*>()->fileRequested(
		box.path("icon.xpm"), 0);
	QCOMPARE(box.editors()->count(), 1);
	QVERIFY(box.editors()->findEditorPage(box.path("icon.xpm")) != nullptr);

	QMimeData data;
	data.setUrls({QUrl::fromLocalFile(box.path("drop.xpm"))});
	QDropEvent event(QPointF(5, 5), Qt::CopyAction, &data, Qt::LeftButton, {});
	emit box.editors()->filesDropped(&event);
	QCOMPARE(box.editors()->count(), 2);
	QVERIFY(box.editors()->findEditorPage(box.path("drop.xpm")) != nullptr);
}

/**
 * A project can be closed while it shows an image. The image is not opened
 * again with the project.
 */
void TestApplication::imageAndSession()
{
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(saveImage(box.path("logo.png")));
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());

	QVERIFY(box.openAt("src/main.c", 28, 1));
	QVERIFY(box.activateInTree("logo.png"));
	QCOMPARE(box.editors()->count(), 2);
	QVERIFY(box.closeProject());
	QCOMPARE(box.editors()->count(), 0);
	QVERIFY(box.openProject());
	QCOMPARE(box.editors()->count(), 1);
	QTRY_COMPARE(box.cursor(), QStringLiteral("src/main.c:28:1"));

	// Without an editor
	box.action("window_close_all")->trigger();
	QCOMPARE(box.editors()->count(), 0);
	QVERIFY(box.activateInTree("logo.png"));
	QCOMPARE(box.editors()->count(), 1);
	QVERIFY(box.closeProject());
	QVERIFY(box.openProject());
	QCOMPARE(box.editors()->count(), 0);
}

/**
 * The menu of the file tree opens a file in the external editor.
 */
void TestApplication::treeExternalEditor()
{
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	const QString sOut = box.path("ext.txt");

	setOptions(&context, box.action("options_configure"),
		[sOut](PrefOpt* pPage) {
			pPage->m_pExtEditorEdit->setText(
				QStringLiteral("sh -c 'echo %F:%L > ") + sOut + '\'');
		});
	QVERIFY(box.treeAction("src/main.c", "tree_ext_editor"));
	QTRY_COMPARE(readFile(sOut), box.path("src/main.c") + ":1\n");
	QCOMPARE(box.editors()->count(), 0);

	setOptions(&context, box.action("options_configure"), [](PrefOpt* pPage) {
		pPage->m_pExtEditorEdit->clear();
	});
	QVERIFY(!box.treeAction("src/main.c", "tree_ext_editor"));
}

/**
 * An image can be edited and shown at the same time. Showing a damaged one
 * reports an error.
 */
void TestApplication::treeImageCommands()
{
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(saveImage(box.path("icon.xpm")));
	QVERIFY(saveImage(box.path("cut.png")));
	QVERIFY(QFile::resize(box.path("cut.png"),
		QFileInfo(box.path("cut.png")).size() / 2));
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());

	QVERIFY(box.treeAction("icon.xpm", "tree_edit_source"));
	QCOMPARE(box.editors()->count(), 1);
	QVERIFY(box.editors()->getCurrentPage() != nullptr);
	QVERIFY(box.treeAction("icon.xpm", "tree_show_image"));
	QCOMPARE(box.editors()->count(), 2);
	QVERIFY(qobject_cast<ImagePage*>(box.editors()->currentWidget()));

	QString sText;
	answerMessageBox(&context, QMessageBox::Ok, &sText);
	QVERIFY(box.treeAction("cut.png", "tree_show_image"));
	QCOMPARE(sText, "The image cannot be shown: " + box.path("cut.png"));
	QCOMPARE(box.editors()->count(), 2);
}

/**
 * KScope asks once which program opens images. The program gets the path as one
 * argument.
 */
void TestApplication::treeImageProgram()
{
	Sandbox box;
	QObject context;
	const QString sImage = QStringLiteral("my $(logo); 'x'.png");
	QVERIFY(box.create());
	QVERIFY(saveImage(box.path(sImage)));
	const QString sOut = box.path("viewer.txt");
	const QString sViewer = box.path("my tools/viewer");
	QVERIFY(createViewer(sViewer, sOut));
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());

	onDialog<ImageViewerDlg>(&context, [sViewer](ImageViewerDlg* pDlg) {
		QVERIFY(pDlg->getProgram().isEmpty());
		pDlg->m_pProgramURL->setUrl(sViewer);
		pDlg->m_pOKButton->click();
	});
	QVERIFY(box.treeAction(sImage, "tree_image_viewer"));
	QTRY_COMPARE(readFile(sOut), box.path(sImage) + '\n');
	QCOMPARE(Config().getImageViewer(), sViewer);

	// The second time, KScope does not ask
	ModalGuard guard;
	QVERIFY(QFile::remove(sOut));
	QVERIFY(box.treeAction(sImage, "tree_image_viewer"));
	QTRY_COMPARE(readFile(sOut), box.path(sImage) + '\n');
	QCOMPARE(guard.m_slSeen, QStringList());
	QCOMPARE(box.editors()->count(), 0);
}

/**
 * If the stored program does not start, KScope says so and asks again.
 */
void TestApplication::treeImageProgramFails()
{
	Sandbox box;
	QObject context;
	const QString sBad = QStringLiteral("/no/such/program");
	QVERIFY(box.create());
	QVERIFY(saveImage(box.path("logo.png")));
	const QString sOut = box.path("viewer.txt");
	const QString sViewer = box.path("tools/viewer");
	QVERIFY(createViewer(sViewer, sOut));
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	Config().setImageViewer(sBad);

	// Cancel
	QString sText, sShown;
	answerMessageBox(&context, QMessageBox::Ok, &sText);
	onDialog<ImageViewerDlg>(&context, [&sShown](ImageViewerDlg* pDlg) {
		sShown = pDlg->getProgram();
		pDlg->m_pCancelButton->click();
	});
	QVERIFY(box.treeAction("logo.png", "tree_image_viewer"));
	QCOMPARE(sText, "Cannot start the program " + sBad + '.');
	QCOMPARE(sShown, sBad);
	QCOMPARE(Config().getImageViewer(), sBad);

	// Another program
	answerMessageBox(&context, QMessageBox::Ok, &sText);
	onDialog<ImageViewerDlg>(&context, [sViewer](ImageViewerDlg* pDlg) {
		pDlg->m_pProgramURL->setUrl(sViewer);
		pDlg->m_pOKButton->click();
	});
	QVERIFY(box.treeAction("logo.png", "tree_image_viewer"));
	QTRY_COMPARE(readFile(sOut), box.path("logo.png") + '\n');
	QCOMPARE(Config().getImageViewer(), sViewer);
}

/**
 * Cancelling the question for the program does nothing.
 */
void TestApplication::treeImageProgramCancelled()
{
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(saveImage(box.path("logo.png")));
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());

	bool bAsked = false;
	onDialog<ImageViewerDlg>(&context, [&bAsked](ImageViewerDlg* pDlg) {
		bAsked = true;
		pDlg->m_pCancelButton->click();
	});
	QVERIFY(box.treeAction("logo.png", "tree_image_viewer"));
	QVERIFY(bAsked);
	QVERIFY(Config().getImageViewer().isEmpty());
	QCOMPARE(box.editors()->count(), 0);
}

/**
 * The folder of a file is opened by the desktop.
 */
void TestApplication::treeOpenFolder()
{
	Sandbox box;
	UrlReceiver receiver;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());

	QDesktopServices::setUrlHandler(QStringLiteral("file"), &receiver,
		"openUrl");
	const auto guard = qScopeGuard([]() {
		QDesktopServices::unsetUrlHandler(QStringLiteral("file"));
	});
	QVERIFY(box.treeAction("src/util/log.c", "tree_open_folder"));
	QCOMPARE(receiver.m_listUrls,
		QList<QUrl>{QUrl::fromLocalFile(box.path("src/util"))});
}

/**
 * Update Directory shows the new and the missing files of one folder, and changes
 * the project after OK.
 */
void TestApplication::updateDirectory()
{
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.waitChecked());
	QVERIFY(createFile(box.path("src/util/new.c")));
	QVERIFY(createFile(box.path("include/new.h")));
	QVERIFY(QFile::remove(box.path("src/util/log.c")));
	QVERIFY(QFile::remove(box.path("src/shapes.c")));

	bool bDone = false;
	onDialog<UpdateDirDlg>(&context, [&](UpdateDirDlg* pDlg) {
		QCOMPARE(pDlg->m_pNewList->count(), 1);
		QCOMPARE(pDlg->m_pNewList->item(0)->text(), "src/util/new.c");
		QCOMPARE(pDlg->m_pMissingList->count(), 1);
		QCOMPARE(pDlg->m_pMissingList->item(0)->text(), "src/util/log.c");
		pDlg->m_pMissingGroup->setChecked(true);
		box.m_pWindow->statusBar()->clearMessage();
		bDone = true;
		pDlg->m_pOKButton->click();
	});
	QVERIFY(box.treeAction("src/util", "tree_update_dir"));
	QTRY_VERIFY(bDone);
	QVERIFY(box.waitBuilt());

	QStringList slExpected = box.paths(s_slSources);
	slExpected.removeOne(box.path("src/util/log.c"));
	slExpected << box.path("src/util/new.c");
	slExpected.sort();
	QCOMPARE(box.storedFiles(), slExpected);
	QVERIFY(box.listedFiles().contains("src/util/new.c"));
	QVERIFY(!box.listedFiles().contains("src/util/log.c"));
	QVERIFY(box.listedFiles().contains("src/shapes.c"));
}

/**
 * At first only the new files are chosen, so OK keeps the missing ones.
 */
void TestApplication::updateDirectoryDefault()
{
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.waitChecked());
	const QString sNew = box.path("src/util/new.c");
	QVERIFY(createFile(sNew));
	QVERIFY(QFile::remove(box.path("src/util/log.c")));

	onDialog<UpdateDirDlg>(&context, [](UpdateDirDlg* pDlg) {
		pDlg->m_pOKButton->click();
	});
	QVERIFY(box.treeAction("src/util", "tree_update_dir"));
	QStringList slExpected = box.paths(s_slSources) << sNew;
	slExpected.sort();
	QTRY_COMPARE(box.storedFiles(), slExpected);
}

/**
 * Cancel changes nothing.
 */
void TestApplication::updateDirectoryCancelled()
{
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.waitChecked());
	const QString sList = box.projDir() + QStringLiteral("/cscope.files");
	const QString sBefore = readFile(sList);
	QVERIFY(createFile(box.path("src/util/new.c")));
	QVERIFY(QFile::remove(box.path("src/util/log.c")));

	bool bDone = false;
	onDialog<UpdateDirDlg>(&context, [&bDone](UpdateDirDlg* pDlg) {
		pDlg->m_pMissingGroup->setChecked(true);
		bDone = true;
		pDlg->m_pCancelButton->click();
	});
	QVERIFY(box.treeAction("src/util", "tree_update_dir"));
	QTRY_VERIFY(bDone);
	QTest::qWait(50);
	QCOMPARE(readFile(sList), sBefore);
}

/**
 * Without new and missing files there is only a message, whatever happened in
 * other folders.
 */
void TestApplication::updateDirectoryNothing()
{
	Sandbox box;
	QObject context;
	QString sText;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.waitChecked());
	const QStringList slBefore = box.storedFiles();
	QVERIFY(createFile(box.path("src/new.c")));
	QVERIFY(QFile::remove(box.path("src/shapes.c")));

	answerMessageBox(&context, QMessageBox::Ok, &sText);
	QVERIFY(box.treeAction("include", "tree_update_dir"));
	QTRY_COMPARE(sText, QStringLiteral("No new or missing files"));
	QCOMPARE(box.storedFiles(), slBefore);
}

/**
 * Closing the project stops the search, and no result reaches the next project.
 */
void TestApplication::updateDirectoryClosed()
{
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.waitChecked());
	for (int i = 0; i < 300; i++)
		QVERIFY(createFile(box.path(QStringLiteral("src/d%1/x.c").arg(i))));

	// No events are processed before the project is closed
	ModalGuard guard;
	QVERIFY(box.treeAction("src", "tree_update_dir"));
	QVERIFY(box.m_pWindow->findChild<DirScanner*>(QString(),
		Qt::FindDirectChildrenOnly) != nullptr);
	QVERIFY(box.closeProject());
	QVERIFY(box.m_pWindow->findChild<DirScanner*>(QString(),
		Qt::FindDirectChildrenOnly) == nullptr);

	// The check of the opened project finds the files
	QObject context;
	guard.stop();
	closeFileCheck(&context);
	box.m_pWindow->openProject(box.projDir());
	guard.start();
	QTest::qWait(300);
	QCOMPARE(guard.m_slSeen, QStringList());
	QVERIFY(box.m_pWindow->findChild<ScanProgressDlg*>() == nullptr);
	QCOMPARE(box.storedFiles(), box.paths(s_slSources));

	// Deleting the window stops the search, too
	QVERIFY(box.treeAction("src", "tree_update_dir"));
	delete box.m_pWindow;
	box.m_pWindow = nullptr;
	QTest::qWait(100);
}

/**
 * A message tells that the list cannot be written.
 */
void TestApplication::updateDirectoryFails()
{
	Sandbox box;
	QObject context;
	QString sText;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.waitChecked());
	QVERIFY(createFile(box.path("src/util/new.c")));

	// A directory, so that it fails for root
	const QString sList = box.projDir() + QStringLiteral("/cscope.files");
	onDialog<UpdateDirDlg>(&context, [&](UpdateDirDlg* pDlg) {
		QVERIFY(QFile::remove(sList));
		QVERIFY(QDir().mkdir(sList));
		answerMessageBox(&context, QMessageBox::Ok, &sText);
		pDlg->m_pOKButton->click();
	});
	QVERIFY(box.treeAction("src/util", "tree_update_dir"));
	QTRY_COMPARE(sText, QStringLiteral("Failed to write the file list."));
}

/**
 * A missing file that is back before OK stays in the project.
 */
void TestApplication::updateDirectoryReturned()
{
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.waitChecked());
	const QString sList = box.projDir() + QStringLiteral("/cscope.files");
	const QString sBefore = readFile(sList);
	const QString sLog = box.path("src/util/log.c");
	QVERIFY(QFile::remove(sLog));

	onDialog<UpdateDirDlg>(&context, [sLog](UpdateDirDlg* pDlg) {
		QVERIFY(createFile(sLog));
		pDlg->m_pMissingGroup->setChecked(true);
		pDlg->m_pOKButton->click();
	});
	QVERIFY(box.treeAction("src/util", "tree_update_dir"));
	QTRY_COMPARE(box.m_pWindow->statusBar()->currentMessage(),
		QStringLiteral("The missing files exist again"));
	QCOMPARE(readFile(sList), sBefore);
}

/**
 * The file list of a temporary project cannot be changed.
 */
void TestApplication::updateDirectoryTemporary()
{
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.waitChecked());
	const auto* pAction = box.m_pWindow->findChild<QAction*>(
		QStringLiteral("tree_update_dir"));
	QVERIFY(pAction != nullptr);
	QVERIFY(pAction->isEnabled());

	QVERIFY(box.closeProject());
	QVERIFY(!pAction->isEnabled());
	QVERIFY(box.m_pWindow->openCscopeOut(box.projDir() +
		QStringLiteral("/cscope.out")));
	QVERIFY(!pAction->isEnabled());
	QVERIFY(box.closeProject());
	box.m_pWindow->openProject(box.projDir());
	QVERIFY(pAction->isEnabled());
	QVERIFY(box.waitChecked());
}

/**
 * Add/Remove Files stops the search. Otherwise its OK would write the old list
 * over the changes of Update Directory.
 */
void TestApplication::updateDirectoryProjectFiles()
{
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.waitChecked());
	QVERIFY(createFile(box.path("src/util/new.c")));
	QVERIFY(box.treeAction("src/util", "tree_update_dir"));

	onDialog<ProjectFilesDlg>(&context, [&box](ProjectFilesDlg* pDlg) {
		QVERIFY(box.m_pWindow->findChild<DirScanner*>(QString(),
			Qt::FindDirectChildrenOnly) == nullptr);
		pDlg->m_pCancelButton->click();
	});
	box.action("project_add_rem_files")->trigger();

	ModalGuard guard;
	QTest::qWait(200);
	QCOMPARE(guard.m_slSeen, QStringList());
	QCOMPARE(box.storedFiles(), box.paths(s_slSources));
}

/**
 * Closing the progress window cancels the search, as its button does.
 */
void TestApplication::updateDirectoryProgressClosed()
{
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.waitChecked());
	for (int i = 0; i < 300; i++)
		QVERIFY(createFile(box.path(QStringLiteral("src/d%1/x.c").arg(i))));
	QVERIFY(box.treeAction("src", "tree_update_dir"));

	// Hold the thread after its next directory
	QSemaphore sem;
	auto* pScanner = box.m_pWindow->findChild<DirScanner*>(QString(),
		Qt::FindDirectChildrenOnly);
	QVERIFY(pScanner != nullptr);
	const auto release = qScopeGuard([&sem]() { sem.release(1000); });
	connect(pScanner, &DirScanner::progress, pScanner,
		[&sem]() { sem.acquire(); }, Qt::DirectConnection);

	ModalGuard guard;
	QTRY_VERIFY(box.m_pWindow->findChild<ScanProgressDlg*>() != nullptr);
	QVERIFY(!pScanner->wasCancelled());
	box.m_pWindow->findChild<ScanProgressDlg*>()->close();
	QVERIFY(pScanner->wasCancelled());

	sem.release(1000);
	QVERIFY(box.waitChecked());
	QTest::qWait(50);
	QCOMPARE(guard.m_slSeen, QStringList());
	QVERIFY(box.m_pWindow->findChild<ScanProgressDlg*>() == nullptr);
	QCOMPARE(box.storedFiles(), box.paths(s_slSources));
}

/**
 * A message tells that the list cannot be read.
 */
void TestApplication::updateDirectoryNoList()
{
	Sandbox box;
	QObject context;
	QString sText;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.waitChecked());
	QVERIFY(QFile::remove(box.projDir() + QStringLiteral("/cscope.files")));

	answerMessageBox(&context, QMessageBox::Ok, &sText);
	QVERIFY(box.treeAction("src/util", "tree_update_dir"));
	QTRY_COMPARE(sText, QStringLiteral("Failed to read the file list."));
}

/**
 * The tag list shows the symbols of the file, leads to them and follows the
 * file when it is saved.
 */
void TestApplication::tagLists()
{
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());

	QVERIFY(box.openAt("src/shapes.c", 1, 1));
	CtagsList* pShapes = box.editors()->getCurrentPage()->getTagList();
	QTRY_COMPARE(tagTexts(pShapes), QStringList({"area_table 4 Variable",
		"compute_area 16 Function", "factorial 24 Function",
		"is_even 30 Function", "is_odd 35 Function", "rect_area 11 Function",
		"square_area 6 Function"}));

	QVERIFY(box.openAt("src/main.c", 1, 1));
	CtagsList* pTags = box.editors()->getCurrentPage()->getTagList();
	QTRY_COMPARE(tagTexts(pTags), QStringList({"main 34 Function",
		"process_items 7 Function", "run_app 19 Function"}));
	QTreeWidget* pList = pTags->getList();
	QStringList slHeader;
	for (int i = 0; i < pList->columnCount(); i++)
		slHeader << pList->headerItem()->text(i);
	QCOMPARE(slHeader, QStringList({"Name", "Line", "Type"}));
	QString sTip;
	QVERIFY(pTags->getTip(pList->topLevelItem(2), sTip));
	QCOMPARE(sTip, QStringLiteral("Type: <b>Function</b><br>Name: "
		"<b>run_app</b><br>Line: <b>19</b>"));
	QTreeWidget* pShapeList = pShapes->getList();
	QVERIFY(pShapeList->topLevelItem(0)->icon(0).cacheKey() !=
		pShapeList->topLevelItem(1)->icon(0).cacheKey());

	QVERIFY(doubleClickText(pList, QStringLiteral("run_app"), 0));
	QCOMPARE(box.cursor(), QStringLiteral("src/main.c:19:1"));
	QTest::keyClick(box.editorFocus(), Qt::Key_T,
		Qt::ControlModifier | Qt::ShiftModifier);
	auto* pEdit = pTags->findChild<QLineEdit*>();
	QTRY_VERIFY(pEdit->hasFocus());
	QTest::keyClicks(pEdit, QStringLiteral("pro"));
	QTest::keyClick(pEdit, Qt::Key_Return);
	QCOMPARE(box.cursor(), QStringLiteral("src/main.c:7:1"));

	EditorPage* pPage = box.editors()->getCurrentPage();
	pPage->getDocument()->insertLine(0, QStringLiteral("int added;"));
	pPage->save();
	QTRY_VERIFY(tagTexts(pTags).contains(QStringLiteral("added 1 Variable")));
	QVERIFY(tagTexts(pTags).contains(QStringLiteral("run_app 20 Function")));
}

/**
 * The sort order and the visibility of the tag list apply to other editors
 * and after a restart.
 */
void TestApplication::tagListSettings()
{
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	const auto tags = [&box]() {
		return box.editors()->getCurrentPage()->getTagList();
	};

	QVERIFY(box.openAt("src/main.c", 1, 1));
	QTRY_COMPARE(tagTexts(tags()).size(), 3);
	QHeaderView* pHeader = tags()->getList()->header();
	QTest::mouseClick(pHeader->viewport(), Qt::LeftButton, {},
		QPoint(pHeader->sectionViewportPosition(1) + 8, pHeader->height() / 2));
	QVERIFY(pHeader->isSortIndicatorShown());
	QCOMPARE(pHeader->sortIndicatorSection(), 1);
	const QStringList slMain = {"process_items 7 Function",
		"run_app 19 Function", "main 34 Function"};
	QCOMPARE(tagTexts(tags()), slMain);
	QVERIFY(box.openAt("src/shapes.c", 1, 1));
	QTRY_COMPARE(tagTexts(tags()).value(6), QStringLiteral("is_odd 35 Function"));
	QCOMPARE(tagTexts(tags()).constFirst(),
		QStringLiteral("area_table 4 Variable"));

	QVERIFY(tags()->isVisible());
	QTest::keyClick(box.editorFocus(), Qt::Key_Apostrophe, Qt::ControlModifier);
	QTRY_VERIFY(!tags()->isVisible());
	QVERIFY(!box.action("view_toggle_tag_list")->isChecked());
	QVERIFY(box.openAt("src/main.c", 1, 1));
	QVERIFY(!tags()->isVisible());

	// A new window, as after a restart
	QVERIFY(box.closeProject());
	Config().store();
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.openAt("src/main.c", 1, 1));
	QVERIFY(!tags()->isVisible());
	QVERIFY(!box.action("view_toggle_tag_list")->isChecked());
	box.action("view_toggle_tag_list")->trigger();
	QVERIFY(tags()->isVisible());
	QTRY_COMPARE(tagTexts(tags()), slMain);
}

/**
 * View > Toggle Markdown Preview applies to all Markdown files, and is remembered
 * with the width of the preview.
 */
void TestApplication::previewSettings()
{
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(writeText(box.path("notes.md"), "# Notes\n\n\n\n\n\n\n"));
	QVERIFY(writeText(box.path("other.md"), "# Other\n\n\n\n\n\n\n"));
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	const auto preview = [&box]() {
		return box.editors()->getCurrentPage()->getPreview();
	};

	QVERIFY(box.openAt("notes.md", 1, 1));
	QVERIFY(!box.action("view_toggle_markdown_preview")->isChecked());
	QVERIFY(preview() == nullptr);
	box.action("view_toggle_markdown_preview")->trigger();
	QVERIFY(preview() && preview()->isVisible());
	QCOMPARE(preview()->toPlainText(), QStringLiteral("Notes"));
	QVERIFY(Config().getShowMarkdownPreview());
	QVERIFY(Config().getMarkdownPreviewSizes().isEmpty());

	// The other tabs follow
	QVERIFY(box.openAt("src/main.c", 1, 1));
	QVERIFY(preview() == nullptr);
	QVERIFY(box.openAt("other.md", 1, 1));
	QVERIFY(preview() && preview()->isVisible());

	// Another width
	auto* pSplit = qobject_cast<QSplitter*>(preview()->parentWidget());
	QVERIFY(pSplit);
	QWidget* pHandle = pSplit->handle(1);
	const QPoint pos = pHandle->rect().center();
	QTest::mousePress(pHandle, Qt::LeftButton, Qt::NoModifier, pos);
	QMouseEvent event(QEvent::MouseMove, pos - QPoint(50, 0),
		pHandle->mapToGlobal(pos - QPoint(50, 0)), Qt::NoButton, Qt::LeftButton,
		Qt::NoModifier);
	QApplication::sendEvent(pHandle, &event);
	QTest::mouseRelease(pHandle, Qt::LeftButton, Qt::NoModifier, pos);
	const QList<int> listSizes = pSplit->sizes();
	QCOMPARE(Config().getMarkdownPreviewSizes(), listSizes);
	QVERIFY(listSizes.at(1) > listSizes.at(0));

	// A new window, as after a restart
	QVERIFY(box.closeProject());
	Config().store();
	Config().load();
	QVERIFY(box.openWindow());
	QVERIFY(box.action("view_toggle_markdown_preview")->isChecked());
	QVERIFY(box.openProject());
	QVERIFY(box.openAt("notes.md", 1, 1));
	QVERIFY(preview() && preview()->isVisible());
	QTRY_VERIFY(qAbs(qobject_cast<QSplitter*>(preview()->parentWidget())
		->sizes().at(1) - listSizes.at(1)) <= 2);
	box.action("view_toggle_markdown_preview")->trigger();
	QVERIFY(!preview()->isVisible());
	QVERIFY(!Config().getShowMarkdownPreview());
}

/**
 * Links in the preview open files in tabs and folders in the file browser of the
 * desktop. There is a message only if the target does not exist.
 */
void TestApplication::previewLinks()
{
	Sandbox box;
	QObject context;
	UrlReceiver receiver;
	QString sText;
	QVERIFY(box.create());
	QVERIFY(saveImage(box.path("logo.png")));
	QVERIFY(writeText(box.path("notes.md"), "[main](src/main.c)\n\n\n\n\n\n\n"));
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	box.action("view_toggle_markdown_preview")->trigger();
	QVERIFY(box.openAt("notes.md", 1, 1));
	EditorPage* pPage = box.editors()->getCurrentPage();
	const auto click = [&box, pPage](const char* szUrl) {
		box.editors()->setCurrentWidget(pPage);
		emit pPage->getPreview()->anchorClicked(QUrl(QLatin1String(szUrl)));
	};

	click("src/main.c");
	QCOMPARE(box.editors()->currentWidget(), pPage);
	QTRY_COMPARE(box.tabText(), QStringLiteral("main.c"));
	click("logo.png");
	QTRY_VERIFY(qobject_cast<ImagePage*>(box.editors()->currentWidget()));
	QCOMPARE(box.editors()->count(), 3);

	QDesktopServices::setUrlHandler(QStringLiteral("file"), &receiver,
		"openUrl");
	const auto guard = qScopeGuard([]() {
		QDesktopServices::unsetUrlHandler(QStringLiteral("file"));
	});
	for (const char* szUrl : {"src/util", "src/util/"}) {
		receiver.m_listUrls.clear();
		click(szUrl);
		QTRY_COMPARE(receiver.m_listUrls.size(), 1);
		QCOMPARE(QDir::cleanPath(receiver.m_listUrls.constFirst().toLocalFile()),
			box.path("src/util"));
	}

	answerMessageBox(&context, QMessageBox::Ok, &sText);
	click("missing.md");
	QTRY_VERIFY(!sText.isEmpty());
	QVERIFY2(sText.contains(box.path("missing.md")), qPrintable(sText));
	QCOMPARE(box.editors()->count(), 3);
}

/**
 * A folder that cannot be opened from a link in the preview gives a message.
 */
void TestApplication::previewFolderFailed()
{
	Sandbox box;
	QObject context;
	UrlReceiver receiver;
	QString sText;
	QVERIFY(box.create());
	QVERIFY(writeText(box.path("notes.md"), "[util](src/util)\n\n\n\n\n\n\n"));
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	box.action("view_toggle_markdown_preview")->trigger();
	QVERIFY(box.openAt("notes.md", 1, 1));
	EditorPage* pPage = box.editors()->getCurrentPage();

	// QDesktopServices::openUrl() fails without this slot, and starts no file browser
	QDesktopServices::setUrlHandler(QStringLiteral("file"), &receiver,
		"noSuchSlot");
	const auto guard = qScopeGuard([]() {
		QDesktopServices::unsetUrlHandler(QStringLiteral("file"));
	});

	answerMessageBox(&context, QMessageBox::Ok, &sText);
	emit pPage->getPreview()->anchorClicked(QUrl(QStringLiteral("src/util")));
	QTRY_VERIFY(!sText.isEmpty());
	QCOMPARE(sText, QStringLiteral("Cannot open the folder %1.").arg(
		box.path("src/util")));
	QCOMPARE(box.editors()->currentWidget(), pPage);
	QCOMPARE(box.editors()->count(), 1);
}

/**
 * Defaults in the preferences hide the preview and bring back the tag list. The
 * check marks of both commands agree.
 */
void TestApplication::previewDefaults()
{
	Sandbox box;
	QObject context;
	QString sText;
	QVERIFY(box.create());
	QVERIFY(writeText(box.path("notes.md"), "# Notes\n\n\n\n\n\n\n"));
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());

	// The defaults replace the program paths
	const ToolPath cscope(BaseTool::Cscope, Config().getCscopePath());
	const ToolPath ctags(BaseTool::Ctags, Config().getCtagsPath());
	const ToolPath dot(BaseTool::Dot, Config().getDotPath());

	QVERIFY(box.openAt("notes.md", 1, 1));
	QAction* pPreview = box.action("view_toggle_markdown_preview");
	QAction* pTagList = box.action("view_toggle_tag_list");
	EditorPage* pPage = box.editors()->getCurrentPage();
	pPreview->trigger();
	pTagList->trigger();
	QVERIFY(pPage->getPreview() && pPage->getPreview()->isVisible());
	QVERIFY(!pPage->getTagList()->isVisible());

	onDialog<PreferencesDlg>(&context, [&context, &sText](PreferencesDlg* pDlg) {
		auto* pButtons = pDlg->findChild<QDialogButtonBox*>();
		answerMessageBox(&context, QMessageBox::Yes, &sText);
		pButtons->button(QDialogButtonBox::RestoreDefaults)->click();
		pButtons->button(QDialogButtonBox::Cancel)->click();
	});
	box.action("options_configure")->trigger();
	QVERIFY(!sText.isEmpty());

	QVERIFY(!pPage->getPreview()->isVisible());
	QVERIFY(!pPreview->isChecked());
	QVERIFY(pTagList->isChecked());
	QVERIFY(pPage->getTagList()->isVisible());
	QTRY_VERIFY2(qAbs(pPage->getTagList()->width() - 200) <= 5,
		qPrintable(QString::number(pPage->getTagList()->width())));

	pPreview->trigger();
	QVERIFY(pPreview->isChecked());
	QVERIFY(pPage->getPreview()->isVisible());
	pTagList->trigger();
	QVERIFY(!pTagList->isChecked());
	QVERIFY(!pPage->getTagList()->isVisible());
}

/**
 * Ctrl+, and the button on the tab change the same setting as the menu entry, and its
 * check mark follows.
 */
void TestApplication::previewButtonWindow()
{
	Sandbox box;
	QObject context;
	QString sText;
	QVERIFY(box.create());
	QVERIFY(writeText(box.path("notes.md"), "# Notes\n\n\n\n\n\n\n"));
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());

	// The defaults replace the program paths
	const ToolPath cscope(BaseTool::Cscope, Config().getCscopePath());
	const ToolPath ctags(BaseTool::Ctags, Config().getCtagsPath());
	const ToolPath dot(BaseTool::Dot, Config().getDotPath());

	QVERIFY(box.openAt("notes.md", 1, 1));
	EditorPage* pPage = box.editors()->getCurrentPage();
	const QString sDocument = pPage->getDocument()->text();
	const QAction* pAction = box.action("view_toggle_markdown_preview");
	auto* pButton = box.editors()->tabBar()->findChild<QToolButton*>(
		QStringLiteral("preview_button"));
	QVERIFY(pButton && pButton->isVisible());
	QVERIFY(!pButton->icon().isNull());
	QCOMPARE(pButton->toolTip(), QStringLiteral("Show the preview"));

	const auto pressKey = [&box]() {
		box.m_pWindow->activateWindow();
		QWidget* pView =
			box.editors()->getCurrentPage()->getView()->focusProxy();
		pView->setFocus();
		QTRY_VERIFY(pView->hasFocus());
		QTest::keyClick(pView, Qt::Key_Comma, Qt::ControlModifier);
	};
	const auto checkShown = [&](bool bShown) {
		QCOMPARE(pPage->getPreview() && pPage->getPreview()->isVisible(), bShown);
		QCOMPARE(pAction->isChecked(), bShown);
		QCOMPARE(Config().getShowMarkdownPreview(), bShown);
		QCOMPARE(pButton->toolTip(), bShown ? QStringLiteral("Hide the preview") :
			QStringLiteral("Show the preview"));
	};

	pressKey();
	checkShown(true);
	if (QTest::currentTestFailed())
		return;

	QTest::mouseClick(pButton, Qt::LeftButton);
	checkShown(false);
	if (QTest::currentTestFailed())
		return;

	// Once is enough, as the menu entry knows the state
	pressKey();
	checkShown(true);
	if (QTest::currentTestFailed())
		return;

	QCOMPARE(pPage->getDocument()->text(), sDocument);
	QVERIFY(!pPage->isModified());

	onDialog<PreferencesDlg>(&context, [&context, &sText](PreferencesDlg* pDlg) {
		auto* pButtons = pDlg->findChild<QDialogButtonBox*>();
		answerMessageBox(&context, QMessageBox::Yes, &sText);
		pButtons->button(QDialogButtonBox::RestoreDefaults)->click();
		pButtons->button(QDialogButtonBox::Cancel)->click();
	});
	box.action("options_configure")->trigger();
	QVERIFY(!sText.isEmpty());
	checkShown(false);
}

/**
 * In a narrow window, the preview takes room from the tag list, but its stored width
 * stays.
 */
void TestApplication::previewNarrowWindow()
{
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(writeText(box.path("notes.md"), "# Notes\n\n\n\n\n\n\n"));
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.openAt("src/main.c", 1, 1));
	box.m_pWindow->resize(box.m_pWindow->minimumSizeHint().width(), 900);
	QTest::qWait(100);
	Config().setEditorSizes({200, 800});
	EditorPage::setDefaultLayout(true, {200, 800});

	box.action("view_toggle_markdown_preview")->trigger();
	QVERIFY(box.openAt("notes.md", 1, 1));
	QVERIFY(box.editors()->getCurrentPage()->getPreview()->isVisible());
	QTest::qWait(100);
	const int nTagList = box.editors()->getCurrentPage()->getTagList()->width();
	QVERIFY2(nTagList < 200, qPrintable(QString::number(nTagList)));
	QCOMPARE(Config().getEditorSizes(), QList<int>({200, 800}));
	box.action("view_toggle_markdown_preview")->trigger();
	QTest::qWait(100);
	QCOMPARE(Config().getEditorSizes(), QList<int>({200, 800}));
}

/**
 * Ctrl+Space completes the symbol; Enter takes the entry and Esc leaves the
 * text alone. The case of the prefix counts.
 */
void TestApplication::manualCompletion()
{
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.openAt("src/main.c", 36, 32));

	KTextEditor::View* pView = box.editors()->getCurrentPage()->getView();
	auto* pCompletion = box.editors()->getCurrentPage()
		->findChild<SymbolCompletion*>();
	const QString sLine = pView->document()->line(35);
	const auto complete = [&](const QString& sText) {
		pView->setCursorPosition({35, int(pView->document()->line(35).size())});
		QWidget* pFocus = box.editorFocus();
		QTest::keyClicks(pFocus, sText);
		QSignalSpy spy(pCompletion, &SymbolCompletion::completionShown);
		QTest::keyClick(pFocus, Qt::Key_Space, Qt::ControlModifier);
		return (spy.count() > 0 || spy.wait(TIMEOUT)) &&
			pView->isCompletionActive();
	};

	QVERIFY(complete(QStringLiteral(" log_")));
	QCOMPARE(pCompletion->entryTexts(), QStringList{"log_msg"});
	// Right after the list appears, KTextEditor still starts a new line
	QTest::qWait(1000);
	QTest::keyClick(QApplication::focusWidget(), Qt::Key_Return);
	QTRY_COMPARE(pView->document()->line(35), sLine + " log_msg");
	QCOMPARE(pView->document()->lines(), 38);

	QVERIFY(complete(QStringLiteral(" count")));
	QCOMPARE(pCompletion->entryTexts(), QStringList{"count_items"});
	QTest::qWait(100);
	QTest::keyClick(QApplication::focusWidget(), Qt::Key_Escape);
	QTRY_VERIFY(!pView->isCompletionActive());
	QCOMPARE(pView->document()->line(35), sLine + " log_msg count");
	pView->document()->setModified(false);
}

/**
 * The completion list appears while typing, but not for a short prefix, inside
 * a word or after the cursor moved.
 */
void TestApplication::automaticCompletion()
{
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.openAt("src/main.c", 36, 1));

	KTextEditor::View* pView = box.editors()->getCurrentPage()->getView();
	auto* pCompletion = box.editors()->getCurrentPage()
		->findChild<SymbolCompletion*>();
	QSignalSpy spy(pCompletion, &SymbolCompletion::completionShown);
	const auto type = [&](const QString& sLine, int nCol, const QString& sText) {
		pView->document()->replaceText(pView->document()->documentRange(), sLine);
		pView->setCursorPosition({0, nCol});
		QTest::qWait(700);
		spy.clear();
		QTest::keyClicks(box.editorFocus(), sText);
	};

	type(QString(), 0, QStringLiteral("fa"));
	QVERIFY(!spy.wait(1000));
	type(QStringLiteral("fxyz"), 1, QStringLiteral("act"));
	QVERIFY(!spy.wait(1000));
	type(QString(), 0, QStringLiteral("fact"));
	QTest::keyClick(box.editorFocus(), Qt::Key_Left);
	QVERIFY(!spy.wait(1000));
	type(QString(), 0, QStringLiteral("fact"));
	QElapsedTimer timer;
	timer.start();
	QVERIFY(spy.wait(TIMEOUT));
	QVERIFY2(timer.elapsed() >= 400, qPrintable(QString::number(timer.elapsed())));
	QCOMPARE(pCompletion->entryTexts(), QStringList{"factorial"});
	pView->document()->setModified(false);
}

/**
 * Bookmarks > Global Bookmarks lists the bookmarks of all editors and leads to them.
 */
void TestApplication::globalBookmarks()
{
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.openAt("src/main.c", 19, 1));
	QTest::keyClick(box.editorFocus(), Qt::Key_B, Qt::ControlModifier);
	QVERIFY(box.openAt("src/util/log.c", 7, 1));
	QTest::keyClick(box.editorFocus(), Qt::Key_B, Qt::ControlModifier);
	QVERIFY(box.openAt("src/main.c", 1, 1));

	onDialog<BookmarksDlg>(&context, [&box](BookmarksDlg* pDlg) {
		QCOMPARE(pDlg->windowTitle(), QStringLiteral("Global Bookmarks"));
		QCOMPARE(box.records(pDlg->getView()), QList<Record>({
			{"", "src/main.c", "19", "static int run_app(void)"},
			{"", "src/util/log.c", "7",
				"void log_msg(const char *msg, int value)"}}));
		QVERIFY(pDlg->getView()->isColumnHidden(0));
		QVERIFY(doubleClickText(pDlg->getView(), QStringLiteral("7"), 2));
	});
	QTest::keyClick(box.editorFocus(), Qt::Key_G,
		Qt::ControlModifier | Qt::ShiftModifier);
	QTRY_COMPARE(box.cursor(), QStringLiteral("src/util/log.c:7:1"));

	onDialog<BookmarksDlg>(&context, [](BookmarksDlg* pDlg) {
		QueryView* pView = pDlg->getView();
		emit pView->customContextMenuRequested(
			pView->visualRect(pView->model()->index(0, 1)).center());
		auto* pMenu = pView->findChild<QueryResultsMenu*>();
		QVERIFY(pMenu->isVisible());
		const QStringList slTexts = menuTexts(pMenu);
		pMenu->close();
		QVERIFY2(slTexts.contains(QStringLiteral("View Source")),
			qPrintable(slTexts.join(',')));
		pDlg->m_pCloseButton->click();
	});
	box.action("go_bookmarks")->trigger();
	QCOMPARE(box.cursor(), QStringLiteral("src/util/log.c:7:1"));
}

/**
 * The Bookmarks menu shows the commands and bookmarks of the current editor and
 * the global bookmarks; without a file only the latter.
 */
void TestApplication::bookmarksMenu()
{
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());

	const auto menu = [&box](const char* szTitle) -> QMenu* {
		for (const QAction* pAction : box.m_pWindow->menuBar()->actions()) {
			if (pAction->text().remove('&') == QLatin1String(szTitle))
				return pAction->menu();
		}
		return nullptr;
	};
	// Opens the menu. Entries for a bookmark are cut to the line number.
	const auto entries = [&menu](const char* szTitle) {
		QMenu* pMenu = menu(szTitle);
		if (pMenu == nullptr)
			return QStringList{"no such menu"};
		pMenu->popup(QPoint(0, 0));
		QStringList slTexts = menuTexts(pMenu);
		pMenu->close();
		for (QString& sText : slTexts) {
			if (sText.at(0).isDigit())
				sText = sText.section(' ', 0, 0);
			else if (sText == QLatin1String("Set Bookmark"))
				sText = QStringLiteral("Toggle Bookmark"); // older KTextEditor
		}
		return slTexts;
	};
	const auto toggle = [&box]() {
		QTest::keyClick(box.editorFocus(), Qt::Key_B, Qt::ControlModifier);
	};
	const auto bookmarks = [&box]() {
		FileLocationList fll;
		box.editors()->getCurrentPage()->getBookmarks(fll);
		const qsizetype nCount = fll.size();
		qDeleteAll(fll);
		return nCount;
	};
	const auto otherMenus = [&box, &entries]() {
		const QStringList slGo = entries("Go");
		return !slGo.contains(QLatin1String("Bookmarks")) &&
			!slGo.contains(QLatin1String("Global Bookmarks")) &&
			menuTexts(box.editors()->getCurrentPage()->getView()
			->contextMenu()).contains(QLatin1String("Bookmarks"));
	};
	const QStringList slGlobal = {"Global Bookmarks"};
	QCOMPARE(entries("Bookmarks"), slGlobal);

	// The shortcut works before the menu was opened
	QVERIFY(box.openAt("src/main.c", 19, 1));
	toggle();
	QCOMPARE(bookmarks(), 1);
	QCOMPARE(entries("Bookmarks"), (QStringList{"Toggle Bookmark",
		"Clear All Bookmarks", "19", "Global Bookmarks"}));
	QVERIFY(otherMenus());

	// Another file: the entries of the first one leave the menu at once
	QVERIFY(box.openAt("src/util/log.c", 7, 1));
	QCOMPARE(menuTexts(menu("Bookmarks")), slGlobal);
	toggle();
	QVERIFY(box.openAt("src/util/log.c", 3, 1));
	toggle();
	const QStringList slEntries = entries("Bookmarks");
	QVERIFY2(slEntries.contains(QLatin1String("3")) &&
		slEntries.contains(QLatin1String("7")) &&
		!slEntries.contains(QLatin1String("19")) &&
		slEntries.last() == slGlobal.first(),
		qPrintable(slEntries.join('|')));
	QVERIFY(otherMenus());

	QTest::keyClick(box.editorFocus(), Qt::Key_PageDown, Qt::AltModifier);
	QTRY_COMPARE(box.cursor(), QStringLiteral("src/util/log.c:7:1"));
	QTest::keyClick(box.editorFocus(), Qt::Key_PageUp, Qt::AltModifier);
	QTRY_COMPARE(box.cursor(), QStringLiteral("src/util/log.c:3:1"));

	QMenu* pMenu = menu("Bookmarks");
	pMenu->popup(QPoint(0, 0));
	for (QAction* pAction : pMenu->actions()) {
		if (pAction->text().remove('&').startsWith(QLatin1String("7 "))) {
			pMenu->close();
			pAction->trigger();
			break;
		}
	}
	QTRY_COMPARE(box.cursor(), QStringLiteral("src/util/log.c:7:1"));

	// The shortcut works in the remaining file after the other one was closed
	box.action("file_close")->trigger();
	QTRY_COMPARE(box.cursor(), QStringLiteral("src/main.c:19:1"));
	toggle();
	QCOMPARE(bookmarks(), 0);
	QCOMPARE(entries("Bookmarks"), (QStringList{"Toggle Bookmark",
		"Clear All Bookmarks", "Global Bookmarks"}));

	box.action("file_close")->trigger();
	QTRY_VERIFY(box.editors()->getCurrentPage() == nullptr);
	QCOMPARE(entries("Bookmarks"), slGlobal);
}

/**
 * The setting for the toolbar buttons changes all toolbars, but only when its
 * value changes: the look given to a single toolbar is kept until then.
 */
void TestApplication::toolBarStyle()
{
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());

	const auto styles = [&box]() {
		QList<int> listStyles;
		for (const KToolBar* pBar : box.m_pWindow->toolBars())
			listStyles << pBar->toolButtonStyle();
		return listStyles;
	};
	const auto restart = [&box]() {
		return box.m_pWindow->close() && box.openWindow();
	};
	const auto choose = [&box, &context](const char* szEntry) {
		setOptions(&context, box.action("options_configure"),
			[szEntry](PrefOpt* pPage) {
				pPage->m_pToolBarStyleCB->setCurrentText(
					QLatin1String(szEntry));
			});
	};
	const QList<int> listDefault = styles();
	const QList<int> listIcons(5, Qt::ToolButtonIconOnly);
	QCOMPARE(listDefault.size(), 5);

	choose("Icons Only");
	QCOMPARE(styles(), listIcons);
	QVERIFY(restart());
	QCOMPARE(styles(), listIcons);

	// A right-click changes one toolbar. Another change in the preferences
	// keeps it.
	const QString sBar = QStringLiteral("projectToolBar");
	KToolBar* pBar = box.m_pWindow->toolBar(sBar);
	QList<int> listSingle = listIcons;
	listSingle[box.m_pWindow->toolBars().indexOf(pBar)] =
		Qt::ToolButtonTextUnderIcon;
	pBar->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
	pBar->setIconSize(QSize(32, 32));
	box.m_pWindow->setSettingsDirty();
	setOptions(&context, box.action("options_configure"), [](PrefOpt* pPage) {
		pPage->m_pReadOnlyCheck->toggle();
	});
	QCOMPARE(styles(), listSingle);
	QVERIFY(restart());
	QCOMPARE(styles(), listSingle);

	choose("Icons and Text");
	QCOMPARE(styles(), QList<int>(5, Qt::ToolButtonTextBesideIcon));
	choose("Icons Only");
	QCOMPARE(styles(), listIcons);
	choose("Desktop Default");
	QCOMPARE(styles(), listDefault);
	QVERIFY(restart());
	QCOMPARE(styles(), listDefault);
	QCOMPARE(box.m_pWindow->toolBar(sBar)->iconSize(), QSize(32, 32));

	// After a crash, the setting still agrees with the toolbars
	choose("Icons Only");
	Config().load();
	QVERIFY(box.openWindow());
	QCOMPARE(styles(), listIcons);
	QCOMPARE(Config().getToolBarStyle(), KScopeConfig::IconsOnly);
	choose("Desktop Default");
	QCOMPARE(styles(), listDefault);
}

/**
 * Jumps fill the position history; Alt+Left and Alt+Right move in it, and a
 * jump from an older position drops the newer ones.
 */
void TestApplication::positionHistory()
{
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.openAt("src/main.c", 11, 1));
	QCOMPARE(box.findTab(QStringLiteral("History 1")), -1);

	const Record recLog = {"", "src/util/log.c", "7",
		"void log_msg(const char *msg, int value)"};
	const Record recCall = {"", "src/main.c", "11",
		"log_msg(\"processing\", n);"};
	askQuery(&context, QStringLiteral("log_msg"));
	QTest::keyClick(box.editorFocus(), Qt::Key_1, Qt::ControlModifier);
	QTRY_COMPARE(box.cursor(), QStringLiteral("src/util/log.c:7:1"));
	const int nTab = box.findTab(QStringLiteral("History 1"));
	QVERIFY(nTab >= 0);
	QueryView* pHistory = box.view(nTab);
	QCOMPARE(box.records(pHistory), QList<Record>({recLog, recCall}));
	QVERIFY(pHistory->isColumnHidden(0));
	const auto current = [pHistory]() {
		return pHistory->indexOfTopLevelItem(pHistory->currentItem());
	};

	QTest::keyClick(box.editorFocus(), Qt::Key_Left, Qt::AltModifier);
	QTRY_COMPARE(box.cursor(), QStringLiteral("src/main.c:11:1"));
	QCOMPARE(current(), 1);
	QTest::keyClick(box.editorFocus(), Qt::Key_Right, Qt::AltModifier);
	QTRY_COMPARE(box.cursor(), QStringLiteral("src/util/log.c:7:1"));
	QCOMPARE(current(), 0);
	QCOMPARE(box.records(pHistory), QList<Record>({recLog, recCall}));

	box.action("view_toggle_query_dock")->trigger();
	QTRY_VERIFY(!box.queries()->isVisible());
	QTest::keyClick(box.editorFocus(), Qt::Key_H, Qt::ControlModifier);
	QTRY_VERIFY(box.queries()->isVisible());
	QCOMPARE(box.queryTabs()->currentIndex(), nTab);
	QVERIFY(doubleClickText(pHistory, QStringLiteral("11"), 2));
	QTRY_COMPARE(box.cursor(), QStringLiteral("src/main.c:11:1"));
	QCOMPARE(box.records(pHistory), QList<Record>({recLog, recCall}));

	askQuery(&context, QStringLiteral("run_app"));
	QTest::keyClick(box.editorFocus(), Qt::Key_1, Qt::ControlModifier);
	QTRY_COMPARE(box.cursor(), QStringLiteral("src/main.c:19:1"));
	QCOMPARE(box.records(pHistory), QList<Record>({{"", "src/main.c", "19",
		"static int run_app(void)"}, recCall}));
}

/**
 * A locked history page is left alone, and only one page is unlocked.
 * Runs last: the numbers of later pages depend on the order in
 * which these are deleted.
 */
void TestApplication::historyPages()
{
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.openAt("src/main.c", 11, 1));
	const auto jump = [&box](const QString& sFunc) {
		return box.query(CscopeTool::Definition, sFunc);
	};
	const auto isLocked = [&box](int nTab) {
		return qobject_cast<QueryPageBase*>(box.queryTabs()->widget(nTab))
			->isLocked();
	};

	QVERIFY(jump(QStringLiteral("log_msg")));
	QTRY_COMPARE(box.cursor(), QStringLiteral("src/util/log.c:7:1"));
	const int nFirst = box.findTab(QStringLiteral("History 1"));
	QVERIFY(nFirst >= 0);
	const QList<Record> listFirst = box.records(box.view(nFirst));
	box.queryTabs()->setCurrentIndex(nFirst);
	box.action("query_toggle_locked")->trigger();
	QVERIFY(isLocked(nFirst));

	QVERIFY(jump(QStringLiteral("run_app")));
	QTRY_COMPARE(box.cursor(), QStringLiteral("src/main.c:19:1"));
	const int nSecond = box.findTab(QStringLiteral("History 2"));
	QVERIFY(nSecond >= 0);
	QCOMPARE(box.records(box.view(nFirst)), listFirst);
	QCOMPARE(box.view(nSecond)->topLevelItemCount(), 2);
	QVERIFY(!isLocked(nSecond));

	box.queryTabs()->setCurrentIndex(nFirst);
	box.action("query_toggle_locked")->trigger();
	QVERIFY(!isLocked(nFirst));
	QVERIFY(isLocked(nSecond));
	QVERIFY(jump(QStringLiteral("factorial")));
	QTRY_COMPARE(box.cursor(), QStringLiteral("src/shapes.c:24:1"));
	QCOMPARE(box.view(nFirst)->topLevelItem(0)->text(2), QStringLiteral("24"));
	QCOMPARE(box.view(nSecond)->topLevelItemCount(), 2);

	QVERIFY(box.closeProject());
	QCOMPARE(box.session().readEntry("QueryFiles", QStringList()),
		QStringList{"History_2"});
	QVERIFY(QFile::exists(box.projDir() + QStringLiteral("/History_2")));
}

/**
 * Read-Only Mode changes the open editors and their tabs. Other preferences keep
 * a file read-only that the user has locked in the editor.
 */
void TestApplication::readOnlyMode()
{
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.openAt("src/main.c", 1, 1));
	const auto setMode = [&](bool bOn) {
		setOptions(&context, box.action("options_configure"),
			[bOn](PrefOpt* pPage) { pPage->m_pReadOnlyCheck->setChecked(bOn); });
	};
	const auto icon = [&box]() {
		return box.editors()->tabIcon(0).pixmap(16).toImage();
	};
	KTextEditor::Document* pDoc = box.editors()->getCurrentPage()->getDocument();
	const QString sText = pDoc->text();
	const QImage imgWritable = icon();

	setMode(true);
	QVERIFY(!pDoc->isReadWrite());
	QVERIFY(icon() != imgWritable);
	QTest::keyClicks(box.editorFocus(), QStringLiteral("x"));
	QCOMPARE(pDoc->text(), sText);
	QVERIFY(box.action("edit_external_editor")->isEnabled());

	setMode(false);
	QVERIFY(pDoc->isReadWrite());
	QCOMPARE(icon(), imgWritable);
	QTest::keyClicks(box.editorFocus(), QStringLiteral("x"));
	QCOMPARE(pDoc->text(), 'x' + sText);
	pDoc->setModified(false);

	pDoc->setReadWrite(false);
	setOptions(&context, box.action("options_configure"),
		[](PrefOpt* pPage) { pPage->m_pTagHlCheck->toggle(); });
	QVERIFY(!pDoc->isReadWrite());
}

/**
 * Closing modified files asks; Cancel keeps the project and the editors open.
 */
void TestApplication::unsavedChanges()
{
	Sandbox box;
	QObject context;
	QString sText;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	const QString sFile = box.path("src/main.c");
	const QString sOld = readFile(sFile);
	const auto change = [&box]() {
		if (!box.openAt("src/main.c", 1, 1))
			return false;
		QTest::keyClicks(box.editorFocus(), QStringLiteral(" "));
		return box.editors()->getCurrentPage()->isModified();
	};

	QVERIFY(change());
	answerMessageBox(&context, QMessageBox::Cancel, &sText);
	QVERIFY(!box.closeProject());
	QCOMPARE(sText, QStringLiteral("Some files contain unsaved changes.\n"
		"Would you like to save these files?"));
	QCOMPARE(box.editors()->count(), 1);
	QVERIFY(box.editors()->getCurrentPage()->isModified());
	QCOMPARE(box.listedFiles().size(), 8);

	answerMessageBox(&context, QMessageBox::No, &sText);
	box.action("window_close_all")->trigger();
	QCOMPARE(box.editors()->count(), 0);
	QCOMPARE(readFile(sFile), sOld);

	QVERIFY(change());
	answerMessageBox(&context, QMessageBox::Yes, &sText);
	QVERIFY(box.closeProject());
	QCOMPARE(readFile(sFile), ' ' + sOld);
}

/**
 * The editor warns about a file changed by another program when it gets the
 * focus back, unless the option is off.
 */
void TestApplication::modifiedOnDisk()
{
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	const auto messages = [&box]() {
		int nCount = 0;
		for (const QWidget* pWidget :
			box.editors()->getCurrentPage()->findChildren<QWidget*>()) {
			nCount += pWidget->inherits("KMessageWidget") &&
				pWidget->isVisible();
		}
		return nCount;
	};
	// KDirWatch compares times in whole seconds: it misses a change that is made in
	// the same second as the previous one, here the creation of the file
	const auto append = [](const QString& sPath) {
		const QFileInfo info(sPath);
		const qint64 nNext = 1000 * (1 + qMax(info.lastModified(),
			info.metadataChangeTime()).toSecsSinceEpoch());
		// The file system's clock can be a few milliseconds behind
		if (!QTest::qWaitFor([nNext]() {
			return QDateTime::currentMSecsSinceEpoch() > nNext + 50;
		})) {
			return false;
		}
		QFile file(sPath);
		return file.open(QIODevice::Append) && file.write("\n") == 1;
	};

	QVERIFY(box.openAt("src/util/log.c", 1, 1));
	QCOMPARE(messages(), 0);
	QTest::qWait(200);
	QSignalSpy spy(box.editors()->getCurrentPage()->getDocument(),
		&KTextEditor::Document::modifiedOnDisk);
	box.m_pWindow->findChild<FileList*>()->slotSetFocus();
	QVERIFY(append(box.path("src/util/log.c")));
	QVERIFY(spy.wait(TIMEOUT));
	QVERIFY(box.editorFocus() != nullptr);
	QTRY_COMPARE(messages(), 1);

	setOptions(&context, box.action("options_configure"), [](PrefOpt* pPage) {
		pPage->m_pWarnModifiedOnDiskCheck->setChecked(false);
	});
	QVERIFY(box.openAt("src/main.c", 1, 1));
	QTest::qWait(200);
	QSignalSpy spyMain(box.editors()->getCurrentPage()->getDocument(),
		&KTextEditor::Document::modifiedOnDisk);
	box.m_pWindow->findChild<FileList*>()->slotSetFocus();
	QVERIFY(append(box.path("src/main.c")));
	QVERIFY(spyMain.wait(TIMEOUT));
	QVERIFY(box.editorFocus() != nullptr);
	QTest::qWait(1000);
	QCOMPARE(messages(), 0);
}

/**
 * Ctrl+E runs the configured command on the current line; an empty command
 * disables the action.
 */
void TestApplication::externalEditor()
{
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	const QString sOut = box.path("ext.txt");
	const auto setEditor = [&](const QString& sCommand) {
		setOptions(&context, box.action("options_configure"),
			[sCommand](PrefOpt* pPage) {
				QCOMPARE(pPage->m_pExtEditorEdit->text().isEmpty(), false);
				pPage->m_pExtEditorEdit->setText(sCommand);
			});
	};

	setEditor(QStringLiteral("sh -c 'echo %F:%L > ") + sOut + '\'');
	QVERIFY(box.openAt("src/main.c", 28, 1));
	QTest::keyClick(box.editorFocus(), Qt::Key_E, Qt::ControlModifier);
	QTRY_COMPARE(readFile(sOut), box.path("src/main.c") + ":28\n");

	setEditor(QString());
	QVERIFY(!box.action("edit_external_editor")->isEnabled());
	QVERIFY(QFile::remove(sOut));
	QTest::keyClick(box.editorFocus(), Qt::Key_E, Qt::ControlModifier);
	QTest::qWait(300);
	QVERIFY(!QFile::exists(sOut));
}

/**
 * The Window menu lists the open files; keys select the neighbouring tab and
 * close the editor.
 */
void TestApplication::windowMenu()
{
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	for (const char* szFile : {"src/main.c", "src/shapes.c", "src/util/log.c"})
		QVERIFY(box.openAt(QLatin1String(szFile), 1, 1));

	QMenu* pMenu = nullptr;
	for (QAction* pAction : box.m_pWindow->menuBar()->actions()) {
		if (pAction->text().remove('&') == QLatin1String("Window"))
			pMenu = pAction->menu();
	}
	QVERIFY(pMenu != nullptr);
	const QStringList slExpected = {"Close All", "Go Left", "Go Right",
		"0 main.c", "1 shapes.c", "2 log.c"};
	for (int i = 0; i < 2; i++) {
		pMenu->popup(QPoint(0, 0));
		QCOMPARE(menuTexts(pMenu), slExpected);
		QVERIFY(chooseEntry(pMenu, QStringLiteral("1 shapes.c")));
		QCOMPARE(box.tabText(), QStringLiteral("shapes.c"));
	}

	const Qt::KeyboardModifiers mods = Qt::AltModifier | Qt::ShiftModifier;
	QTest::keyClick(box.editorFocus(), Qt::Key_Left, mods);
	QCOMPARE(box.tabText(), QStringLiteral("main.c"));
	QTest::keyClick(box.editorFocus(), Qt::Key_Right, mods);
	QTest::keyClick(box.editorFocus(), Qt::Key_Right, mods);
	QCOMPARE(box.tabText(), QStringLiteral("log.c"));
	QTest::keyClick(box.editorFocus(), Qt::Key_W, Qt::ControlModifier);
	QTRY_COMPARE(box.editors()->count(), 2);
	QCOMPARE(box.tabText(), QStringLiteral("shapes.c"));
	QVERIFY(box.editors()->tabsClosable());
}

/**
 * File > Open starts in the source root and opens several files.
 */
void TestApplication::openFileDialog()
{
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QFile file(box.path("Makefile"));
	QVERIFY(file.open(QIODevice::WriteOnly));
	QVERIFY(file.write("all:\n\ttrue\n") > 0);
	file.close();

	onDialog<QFileDialog>(&context, [&box](QFileDialog* pDlg) {
		QCOMPARE(pDlg->directory().absolutePath(), box.root());
		QCOMPARE(pDlg->fileMode(), QFileDialog::ExistingFiles);
		pDlg->findChild<QLineEdit*>(QStringLiteral("fileNameEdit"))->setText(
			QStringLiteral("\"Makefile\" \"src/main.c\""));
		static_cast<QDialog*>(pDlg)->accept();
	});
	box.action("file_open")->trigger();
	QTRY_COMPARE(box.editors()->count(), 2);
	QCOMPARE(box.editors()->tabToolTip(0), box.path("Makefile"));
	QCOMPARE(box.editors()->tabToolTip(1), box.path("src/main.c"));
}

/**
 * The tab width of the project applies to new editors, and jumps still reach
 * the start of the line.
 */
void TestApplication::projectTabWidth()
{
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	onDialog<NewProjectDlg>(&context, [](NewProjectDlg* pDlg) {
		pDlg->m_pTabWidthCheck->setChecked(true);
		pDlg->m_pTabWidthSpin->setValue(2);
		pDlg->m_pCreateButton->click();
	});
	box.action("project_properties")->trigger();

	QVERIFY(box.openAt("src/shapes.c", 8, 1));
	EditorPage* pPage = box.editors()->getCurrentPage();
	QCOMPARE(pPage->getDocument()->configValue(QStringLiteral("tab-width"))
		.toInt(), 2);
	QTest::keyClick(box.editorFocus(), Qt::Key_Right);
	QTRY_COMPARE(box.positionText(), QStringLiteral(" Line: 8 Col: 3 "));
	QVERIFY(box.query(CscopeTool::Definition, QStringLiteral("factorial")));
	QTRY_COMPARE(box.cursor(), QStringLiteral("src/shapes.c:24:1"));
}

/**
 * Project > Make Project builds in the source root; the buttons follow the
 * process.
 */
void TestApplication::makeProject()
{
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(box.copyMakefiles());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());

	MakeDlg* pDlg = box.makeWindow();
	QVERIFY(pDlg != nullptr);
	QVERIFY(!pDlg->isModal());
	QVERIFY(pDlg->windowTitle().startsWith(QStringLiteral("KScope2 - Make")));
	QCOMPARE(pDlg->getDir(), box.root());
	QCOMPARE(pDlg->getCommand(), QStringLiteral("make"));
	QVERIFY(!pDlg->m_pStopButton->isEnabled());

	// The focus starts in the directory field and Tab reaches the command. No widget
	// has the focus before the window is the active one
	QTRY_VERIFY(pDlg->isActiveWindow());
	QVERIFY(pDlg->m_pRootURL->isAncestorOf(pDlg->focusWidget()));
	for (int i = 0; i < 2 && !pDlg->m_pCommandHistory->hasFocus(); i++)
		QTest::keyClick(pDlg->focusWidget(), Qt::Key_Tab);
	QTRY_VERIFY(pDlg->m_pCommandHistory->hasFocus());

	pDlg->m_pMakeButton->click();
	QVERIFY(!pDlg->m_pMakeButton->isEnabled());
	QVERIFY(pDlg->m_pStopButton->isEnabled());
	QTRY_VERIFY_WITH_TIMEOUT(pDlg->m_pMakeButton->isEnabled(), TIMEOUT);
	QVERIFY(!pDlg->m_pStopButton->isEnabled());
	const QStringList slLines = pDlg->m_pOutputBrowser->toPlainText()
		.split('\n');
	QVERIFY2(slLines.constFirst().contains(QStringLiteral("-o sample")),
		qPrintable(slLines.constFirst()));
	QCOMPARE(slLines.constLast(), QStringLiteral("Success"));
	QVERIFY(pDlg->m_pOutputBrowser->toHtml().contains(
		QStringLiteral("color:#008000")));
	QVERIFY(QFile::exists(box.path("sample")));

	pDlg->m_pCloseButton->click();
	QVERIFY(!pDlg->isVisible());
}

/**
 * A failing build shows links and a list of errors that lead to the source;
 * Ctrl+Shift+M runs it again.
 */
void TestApplication::makeErrors()
{
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(box.copyMakefiles());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.openAt("src/main.c", 1, 1));

	MakeDlg* pDlg = box.makeWindow();
	QVERIFY(pDlg != nullptr);
	const auto run = [pDlg]() {
		return QTest::qWaitFor([pDlg]() {
			return pDlg->m_pMakeButton->isEnabled(); }, TIMEOUT);
	};
	QTextBrowser* pOutput = pDlg->m_pOutputBrowser;
	pDlg->m_pCommandHistory->setCurrentText(QStringLiteral("make broken"));
	// The combo box has the focus and passes the keys on to its line edit
	QTest::keyClick(pDlg->m_pCommandHistory, Qt::Key_Return);
	QVERIFY(run());
	const QStringList slLines = pOutput->toPlainText().split('\n');
	QCOMPARE(slLines.constLast(), QStringLiteral("Error"));
	QVERIFY(pOutput->toHtml().contains(QStringLiteral("color:#ff0000")));

	// One row for every link
	QStringList slLinks;
	int nLinkPos = -1;
	bool bBoldEnter = false, bBoldLeave = false;
	for (QTextBlock block = pOutput->document()->begin(); block.isValid();
		block = block.next()) {
		for (auto itr = block.begin(); !itr.atEnd(); ++itr) {
			const QTextFragment frag = itr.fragment();
			const bool bBold = frag.charFormat().fontWeight() >= QFont::Bold;
			bBoldEnter |= bBold && frag.text() == QLatin1String(
				"Entering directory");
			bBoldLeave |= bBold && frag.text() == QLatin1String(
				"Leaving directory");
			if (!frag.charFormat().isAnchor())
				continue;
			slLinks << frag.charFormat().anchorHref();
			if (nLinkPos < 0 && frag.text() == QLatin1String("broken.c:8"))
				nLinkPos = frag.position();
		}
	}
	QVERIFY(bBoldEnter);
	QVERIFY(bBoldLeave);
	QVERIFY(nLinkPos >= 0);
	const QString sBroken = box.path("src/util/broken.c");
	QVERIFY(slLinks.contains(sBroken + "&8"));
	QVERIFY(slLinks.contains(sBroken + "&6"));
	QStringList slRows;
	QString sError, sWarning;
	QueryView* pErrors = pDlg->m_pErrorView;
	for (int i = 0; i < pErrors->topLevelItemCount(); i++) {
		const QTreeWidgetItem* pItem = pErrors->topLevelItem(i);
		slRows << pItem->text(1) + '&' + pItem->text(2);
		if (pItem->text(2) == QLatin1String("8") && sError.isEmpty())
			sError = pItem->text(3);
		if (pItem->text(2) == QLatin1String("6") && sWarning.isEmpty())
			sWarning = pItem->text(3);
	}
	slRows.sort();
	slLinks.sort();
	QCOMPARE(slRows, slLinks);
	QVERIFY2(sError.contains(QStringLiteral("undeclared_symbol")),
		qPrintable(sError));
	QVERIFY2(sWarning.contains(QStringLiteral("unused_variable")),
		qPrintable(sWarning));

	// Click the link, then double-click the warning
	QTextCursor cursor(pOutput->document());
	cursor.setPosition(nLinkPos + 2);
	pOutput->setTextCursor(cursor);
	const QPoint ptLink = pOutput->cursorRect().center();
	QTest::mouseMove(pOutput->viewport(), ptLink);
	QTest::mouseClick(pOutput->viewport(), Qt::LeftButton, {}, ptLink);
	QTRY_COMPARE(box.cursor(), QStringLiteral("src/util/broken.c:8:1"));
	pDlg->findChild<QTabWidget*>()->setCurrentWidget(pDlg->m_pErrorsPage);
	QVERIFY(doubleClickText(pErrors, QStringLiteral("6"), 2));
	QTRY_COMPARE(box.cursor(), QStringLiteral("src/util/broken.c:6:1"));

	// The quotes of the compiler survive (UTF-8 bytes in the output)
	const QString sQuoted = QStringLiteral("error: \u2018x\u2019");
	pDlg->m_pCommandHistory->setCurrentText(QStringLiteral(
		"printf 'a.c:1:\\040error:\\040\\342\\200\\230x\\342\\200\\231\\n'"));
	pDlg->m_pMakeButton->click();
	QVERIFY(run());
	QCOMPARE(pErrors->topLevelItemCount(), 1);
	QCOMPARE(pErrors->topLevelItem(0)->text(3), sQuoted);
	QVERIFY(pOutput->toPlainText().startsWith("a.c:1: " + sQuoted));

	// So do angle brackets and several spaces
	pDlg->m_pCommandHistory->setCurrentText(QStringLiteral(
		"printf 'a.c:1:\\040vector<int>\\040\\040bad\\n'"));
	pDlg->m_pMakeButton->click();
	QVERIFY(run());
	QCOMPARE(pErrors->topLevelItemCount(), 1);
	QCOMPARE(pErrors->topLevelItem(0)->text(3),
		QStringLiteral("vector<int>  bad"));
	QCOMPARE(pOutput->toPlainText(),
		QStringLiteral("a.c:1: vector<int>  bad\nSuccess"));

	// Recorded output looks as it was printed, with each caret in its place.
	// The line that leaves a directory names the one known to KScope
	const QString sRecorded = s_sSourceDir +
		QStringLiteral("/tests/tooldata/fixtures/make/broken.out");
	QFile file(sRecorded);
	QVERIFY(file.open(QIODevice::ReadOnly));
	QStringList slRecorded = QString::fromUtf8(file.readAll()).trimmed()
		.split('\n');
	QCOMPARE(slRecorded.filter(QStringLiteral("^")).size(), 3);
	const qsizetype nLeave = slRecorded.indexOf(
		QStringLiteral("make[1]: Leaving directory '$SAMPLE/src/util'"));
	QVERIFY(nLeave >= 0);
	slRecorded[nLeave] = QStringLiteral("Leaving directory ") + box.root();
	slRecorded << QStringLiteral("Success");
	pDlg->m_pCommandHistory->setCurrentText("cat '" + sRecorded + '\'');
	pDlg->m_pMakeButton->click();
	QVERIFY(run());
	QCOMPARE(pOutput->toPlainText().split('\n'), slRecorded);

	// Remake
	pDlg->m_pCommandHistory->setCurrentText(QStringLiteral("make broken"));
	pDlg->close();
	pOutput->clear();
	QTest::keyClick(box.editorFocus(), Qt::Key_M,
		Qt::ControlModifier | Qt::ShiftModifier);
	QVERIFY(pDlg->isVisible());
	QVERIFY(!pDlg->m_pMakeButton->isEnabled());
	QCOMPARE(pDlg->getCommand(), QStringLiteral("make broken"));
	QCOMPARE(pDlg->getDir(), box.root());
	QVERIFY(run());
	QVERIFY(pOutput->toPlainText().endsWith(QStringLiteral("Error")));
	QCOMPARE(pErrors->topLevelItemCount(), slRows.size());
}

/**
 * The errors of a real build can be filtered, also in the next run, and its output can
 * be searched.
 */
void TestApplication::makeFilterFind()
{
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(box.copyMakefiles());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	MakeDlg* pDlg = box.makeWindow();
	QVERIFY(pDlg != nullptr);
	QTabWidget* pTabs = pDlg->tabWidget2;
	const auto run = [pDlg]() {
		pDlg->m_pMakeButton->click();
		return QTest::qWaitFor([pDlg]() {
			return pDlg->m_pMakeButton->isEnabled(); }, TIMEOUT);
	};
	const auto shown = [pDlg]() {
		QStringList slRows;
		for (int i = 0; i < pDlg->m_pErrorView->topLevelItemCount(); i++) {
			const QTreeWidgetItem* pItem = pDlg->m_pErrorView->topLevelItem(i);
			if (!pItem->isHidden())
				slRows << pItem->text(3);
		}
		return slRows;
	};
	const auto press = [pDlg](Qt::KeyboardModifiers mods) {
		pDlg->activateWindow();
		QVERIFY(QTest::qWaitForWindowActive(pDlg));
		QTest::keyClick(pDlg, Qt::Key_F, mods);
	};

	pDlg->m_pCommandHistory->setCurrentText(QStringLiteral("make broken"));
	QVERIFY(run());
	const QStringList slAll = shown();
	const QStringList slUnused = slAll.filter(QStringLiteral("unused_variable"));
	QVERIFY2(!slUnused.isEmpty() && slUnused.size() < slAll.size(),
		qPrintable(slAll.join('\n')));

	pTabs->setCurrentWidget(pDlg->m_pErrorsPage);
	onDialog<SearchResultsDlg>(&context, [](SearchResultsDlg* pFilter) {
		pFilter->m_pTextRadio->setChecked(true);
		pFilter->m_pNegateCheck->setChecked(false);
		pFilter->m_pSearchHC->setCurrentText(QStringLiteral("unused_variable"));
		pFilter->m_pOKButton->click();
	});
	press(Qt::ControlModifier | Qt::ShiftModifier);
	QCOMPARE(shown(), slUnused);
	QVERIFY(run());
	QCOMPARE(pDlg->m_pErrorView->topLevelItemCount(), slAll.size());
	QCOMPARE(shown(), slUnused);

	// Find in the output
	press(Qt::ControlModifier);
	QCOMPARE(pTabs->currentWidget(), pDlg->m_pOutputPage);
	QTRY_VERIFY(pDlg->m_pFindBar->m_pFindEdit->hasFocus());
	QTest::keyClicks(pDlg->m_pFindBar->m_pFindEdit,
		QStringLiteral("undeclared_symbol"));
	QTextBrowser* pOutput = pDlg->m_pOutputBrowser;
	QTRY_COMPARE(pOutput->textCursor().selectedText(),
		QStringLiteral("undeclared_symbol"));
	const int nFirst = pOutput->textCursor().position();
	QTRY_VERIFY(!pOutput->extraSelections().isEmpty());
	QTest::keyClick(pDlg->m_pFindBar->m_pFindEdit, Qt::Key_Return);
	QVERIFY(pOutput->textCursor().position() > nFirst);
	QCOMPARE(pOutput->textCursor().selectedText(),
		QStringLiteral("undeclared_symbol"));
}

/**
 * Stop kills the process; closing the window while it runs asks.
 */
void TestApplication::makeStop()
{
	Sandbox box;
	QObject context;
	QString sText;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	MakeDlg* pDlg = box.makeWindow();
	QVERIFY(pDlg != nullptr);
	const auto isRunning = [pDlg]() { return pDlg->m_pStopButton->isEnabled(); };

	pDlg->m_pCommandHistory->setCurrentText(QStringLiteral("sleep 30"));
	pDlg->m_pMakeButton->click();
	QVERIFY(isRunning());
	QTest::qWait(200);
	pDlg->m_pStopButton->click();
	QTRY_VERIFY(!isRunning());
	QCOMPARE(pDlg->m_pOutputBrowser->toPlainText(), QStringLiteral("Error"));

	pDlg->m_pMakeButton->click();
	answerMessageBox(&context, QMessageBox::Cancel, &sText);
	pDlg->close();
	QCOMPARE(sText, QStringLiteral(
		"A make process is running. Would you like to stop it first?"));
	QVERIFY(pDlg->isVisible());
	QVERIFY(isRunning());

	answerMessageBox(&context, QMessageBox::No, &sText);
	pDlg->close();
	QVERIFY(!pDlg->isVisible());
	QTest::qWait(200);
	QVERIFY(isRunning());

	QCOMPARE(box.makeWindow(), pDlg);
	answerMessageBox(&context, QMessageBox::Yes, &sText);
	pDlg->close();
	QVERIFY(!pDlg->isVisible());
	QTRY_VERIFY(!isRunning());
}

/**
 * The Command box keeps every command once and offers matching ones while
 * typing, without changing the text.
 */
void TestApplication::makeHistory()
{
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(box.copyMakefiles());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	MakeDlg* pDlg = box.makeWindow();
	QVERIFY(pDlg != nullptr);
	HistoryCombo* pCombo = pDlg->m_pCommandHistory;
	for (const char* szCommand : {"make", "make broken", "make"}) {
		pCombo->setCurrentText(QLatin1String(szCommand));
		pDlg->m_pMakeButton->click();
		QTRY_VERIFY_WITH_TIMEOUT(pDlg->m_pMakeButton->isEnabled(), TIMEOUT);
	}
	QCOMPARE(pCombo->historyItems(), QStringList({"make", "make broken"}));

	pDlg->activateWindow();
	QLineEdit* pEdit = pCombo->lineEdit();
	pCombo->setFocus();
	QTRY_VERIFY(pCombo->hasFocus());
	pEdit->selectAll();
	QTest::keyClicks(pCombo, QStringLiteral("make b"));
	QVERIFY(pCombo->completer() != nullptr);
	QAbstractItemView* pPopup = pCombo->completer()->popup();
	QTRY_VERIFY(pPopup->isVisible());
	QCOMPARE(pPopup->model()->rowCount(), 1);
	QCOMPARE(pPopup->model()->index(0, 0).data().toString(),
		QStringLiteral("make broken"));
	QCOMPARE(pCombo->currentText(), QStringLiteral("make b"));
	QTest::keyClick(pPopup, Qt::Key_Down);
	QCOMPARE(pCombo->currentText(), QStringLiteral("make broken"));

	// Enter takes the entry and starts the command once (a second start
	// would report an error)
	QSignalSpy spyReturn(pCombo, &HistoryCombo::returnPressed);
	QTest::keyClick(pPopup, Qt::Key_Return);
	QCOMPARE(spyReturn.count(), 1);
	QVERIFY(!pPopup->isVisible());
	QVERIFY(!pDlg->m_pMakeButton->isEnabled());
	QTRY_VERIFY_WITH_TIMEOUT(pDlg->m_pMakeButton->isEnabled(), TIMEOUT);
	QCOMPARE(pCombo->historyItems(), QStringList({"make broken", "make"}));

	// The case matters
	pEdit->selectAll();
	QTest::keyClicks(pCombo, QStringLiteral("M"));
	QCOMPARE(pCombo->currentText(), QStringLiteral("M"));
	QVERIFY(!pPopup->isVisible());
}

/**
 * Without a configuration file, the window opens maximised, the Welcome message
 * is shown and then the preferences, where Guess finds the tools; the next
 * start shows neither.
 */
void TestApplication::firstRun()
{
	// Guess takes the first name of Ctags that is installed
	QString sCtags;
	for (const QString& sName : CtagsTool().candidates()) {
		sCtags = QStandardPaths::findExecutable(sName);
		if (!sCtags.isEmpty())
			break;
	}
	const QString sTools = Config().getCscopePath() + '|' + sCtags + '|' +
		Config().getDotPath();
	QTemporaryDir dirConf;
	QObject context;
	QStringList slShown;
	QString sPaths, sScript;

	const QString sFile = Config().getFilePath();
	Config().setFilePath(dirConf.filePath(QStringLiteral("kscoperc")));
	const auto guard = qScopeGuard([&sFile]() {
		Config().setFilePath(sFile);
		Config().load();
	});

	onDialog<WelcomeDlg>(&context, [&](WelcomeDlg* pDlg) {
		slShown << QStringLiteral("welcome");
		for (const QWidget* pWidget : QApplication::topLevelWidgets()) {
			if (qobject_cast<const KScope*>(pWidget) != nullptr &&
				pWidget->isMaximized()) {
				slShown << QStringLiteral("maximised");
			}
		}

		onDialog<PreferencesDlg>(&context, [&](PreferencesDlg* pPrefDlg) {
			slShown << QStringLiteral("preferences");
			auto* pPage = pPrefDlg->findChild<PrefFrontend*>();
			QCOMPARE(pPrefDlg->currentPage(), PreferencesDlg::Frontend);
			QVERIFY(pPage->m_pCscopeURL->url().isEmpty());
			QVERIFY(pPage->m_pCtagsURL->url().isEmpty());
			QVERIFY(pPage->m_pDotURL->url().isEmpty());

			pPage->m_pGuessButton->click();
			sPaths = pPage->m_pCscopeURL->url() + '|' +
				pPage->m_pCtagsURL->url() + '|' + pPage->m_pDotURL->url();
			sScript = pPage->m_pScriptText->toPlainText();
			pPrefDlg->reject();
		});
		pDlg->m_pCloseButton->click();
	});
	QPointer<KScope> pWindow = new KScope();
	QVERIFY(pWindow->close());
	QTRY_VERIFY(pWindow.isNull());
	QCOMPARE(slShown, (QStringList{"welcome", "maximised", "preferences"}));

	const QStringList slTools = sTools.split('|');
	if (QStandardPaths::findExecutable(QStringLiteral("dot")).isEmpty())
		QSKIP("dot not installed");
	QCOMPARE(sPaths, sTools);
	// The course of each check, with the version of Cscope
	for (int i = 0; i < slTools.size(); i++) {
		const QString sLine = BaseTool::toolName(BaseTool::Kind(i)) +
			QStringLiteral(" passed the check: ") + slTools.at(i);
		QVERIFY2(sScript.contains(sLine), qPrintable(sScript));
	}
	QVERIFY2(sScript.contains(QLatin1String("version 15.")), qPrintable(sScript));

	// A dialogue would block the constructor
	int nDialogs = 0;
	QTimer timer;
	connect(&timer, &QTimer::timeout, &context, [&nDialogs]() {
		if (auto* pDlg = qobject_cast<QDialog*>(
			QApplication::activeModalWidget())) {
			nDialogs++;
			pDlg->reject();
		}
	});
	timer.start(10);
	delete new KScope();
	QCOMPARE(nDialogs, 0);
}

/**
 * First run with dot missing: one preferences dialogue, which shows Dot as not
 * found; the check at start-up opens no second one.
 */
void TestApplication::firstRunWithoutDot()
{
	const QString sCscope = QStandardPaths::findExecutable(QStringLiteral("cscope"));
	const QString sCtags = QStandardPaths::findExecutable(QStringLiteral("ctags"));
	QTemporaryDir dirConf, dirBin;
	QVERIFY(QFile::link(sCscope, dirBin.filePath(QStringLiteral("cscope"))));
	QVERIFY(QFile::link(sCtags, dirBin.filePath(QStringLiteral("ctags"))));
	const QByteArray baPath = qgetenv("PATH");
	const QString sFile = Config().getFilePath();
	const auto guard = qScopeGuard([&baPath, &sFile]() {
		qputenv("PATH", baPath);
		Config().setFilePath(sFile);
		Config().load();
	});
	qputenv("PATH", dirBin.path().toLocal8Bit());
	Config().setFilePath(dirConf.filePath(QStringLiteral("kscoperc")));

	ModalRecorder recorder;
	ToolMarks marks;
	recorder.m_fnInspect = [&marks](QWidget* pWidget) { marks.read(pWidget); };
	QPointer<KScope> pWindow = new KScope();
	pWindow->verifyCscope();
	QTRY_VERIFY_WITH_TIMEOUT(pWindow->statusBar()->currentMessage().endsWith(
		QLatin1String("installation...Done")), TIMEOUT);
	QTest::qWait(300);
	QCOMPARE(recorder.m_slSeen, (QStringList{"WelcomeDlg", "PreferencesDlg"}));
	QCOMPARE(marks.nPage, int(PreferencesDlg::Frontend));
	QCOMPARE(marks.slTips, (QStringList{QString(), QString(), "Not found"}));
	QVERIFY2(marks.sRed.contains(QLatin1String("Dot")), qPrintable(marks.sRed));
	QVERIFY(!BaseTool::isAvailable(BaseTool::Dot));

	QVERIFY(pWindow->close());
	QTRY_VERIFY(pWindow.isNull());
}

/**
 * Start-up with a wrong Cscope path: no message box, the preferences open once;
 * after Cancel KScope runs without Cscope.
 */
void TestApplication::cscopeVerification()
{
	Sandbox box;
	QVERIFY(box.create());
	const ToolPath path(BaseTool::Cscope, QStringLiteral("/no/such/cscope"));
	ModalRecorder recorder;

	box.m_pWindow = new KScope();
	box.m_pWindow->show();
	QVERIFY(QTest::qWaitForWindowExposed(box.m_pWindow));
	box.m_pWindow->verifyCscope();
	QCOMPARE(box.m_pWindow->statusBar()->currentMessage(),
		QStringLiteral("Verifying Cscope installation..."));
	QTRY_COMPARE(recorder.m_slSeen, QStringList{"PreferencesDlg"});
	QTest::qWait(300);
	QCOMPARE(recorder.m_slSeen, QStringList{"PreferencesDlg"});
	QVERIFY(!BaseTool::isAvailable(BaseTool::Cscope));
	QVERIFY(BaseTool::isAvailable(BaseTool::Ctags));
	QVERIFY(BaseTool::isAvailable(BaseTool::Dot));

	// KScope still runs: the project opens, without a database
	box.m_pWindow->openProject(box.projDir());
	QVERIFY(box.m_pWindow->windowTitle().startsWith(QLatin1String("sample")));
	QVERIFY(box.waitChecked());
	QTest::qWait(300);
	QVERIFY(box.m_pWindow->findChild<ProgressDlg*>() == nullptr);
	QVERIFY(!QFile::exists(box.projDir() + QStringLiteral("/cscope.out")));
	QCOMPARE(recorder.m_slSeen, QStringList{"PreferencesDlg"});
}

void TestApplication::startupFailures_data()
{
	QTest::addColumn<QList<int>>("listFailed");

	QTest::newRow("ctags") << QList<int>{BaseTool::Ctags};
	QTest::newRow("dot") << QList<int>{BaseTool::Dot};
	QTest::newRow("all") << QList<int>{BaseTool::Cscope, BaseTool::Ctags,
		BaseTool::Dot};
}

/**
 * Start-up with wrong program paths: no message box, the preferences open once,
 * and only the failed tools are unavailable.
 */
void TestApplication::startupFailures()
{
	QFETCH(QList<int>, listFailed);
	Sandbox box;
	QVERIFY(box.create());
	std::vector<std::unique_ptr<ToolPath>> vecPaths;
	for (int nKind : listFailed) {
		vecPaths.push_back(std::make_unique<ToolPath>(BaseTool::Kind(nKind),
			QStringLiteral("/no/such/tool")));
	}
	ModalRecorder recorder;
	ToolMarks marks;
	recorder.m_fnInspect = [&marks](QWidget* pWidget) { marks.read(pWidget); };

	box.m_pWindow = new KScope();
	box.m_pWindow->show();
	QVERIFY(QTest::qWaitForWindowExposed(box.m_pWindow));
	box.m_pWindow->verifyCscope();
	QTRY_COMPARE(recorder.m_slSeen, QStringList{"PreferencesDlg"});
	QTest::qWait(300);
	QCOMPARE(recorder.m_slSeen, QStringList{"PreferencesDlg"});

	// The dialogue showed the failed tools; the fields hold the saved paths
	QCOMPARE(marks.nPage, int(PreferencesDlg::Frontend));
	for (int nKind : {BaseTool::Cscope, BaseTool::Ctags, BaseTool::Dot}) {
		const bool bFailed = listFailed.contains(nKind);
		const QString sName = BaseTool::toolName(BaseTool::Kind(nKind));
		QVERIFY2(BaseTool::isAvailable(BaseTool::Kind(nKind)) != bFailed,
			qPrintable(sName));
		QCOMPARE(marks.slTips.value(nKind), bFailed ?
			QStringLiteral("Not found") : QString());
		QVERIFY2(marks.sRed.contains(sName) == bFailed, qPrintable(marks.sRed));
		if (bFailed)
			QCOMPARE(marks.slFields.value(nKind), QStringLiteral("/no/such/tool"));
	}
}

/**
 * Start-up with an empty saved Cscope path, whose candidate in PATH passes, and a
 * wrong Ctags path: Cscope is available and not marked, its field stays empty.
 */
void TestApplication::startupEmptyPath()
{
	QTemporaryDir dirBin;
	QVERIFY(QFile::link(s_sSourceDir +
		QStringLiteral("/tests/fixtures/fake-cscope.sh"),
		dirBin.filePath(QStringLiteral("cscope"))));
	const QByteArray baPath = qgetenv("PATH");
	const auto guard = qScopeGuard([&baPath]() { qputenv("PATH", baPath); });
	qputenv("PATH", dirBin.path().toLocal8Bit());

	Sandbox box;
	QVERIFY(box.create());
	const ToolPath pathCscope(BaseTool::Cscope, QString());
	const ToolPath pathCtags(BaseTool::Ctags, QStringLiteral("/no/such/ctags"));
	ModalRecorder recorder;
	ToolMarks marks;
	recorder.m_fnInspect = [&marks](QWidget* pWidget) { marks.read(pWidget); };

	box.m_pWindow = new KScope();
	box.m_pWindow->show();
	QVERIFY(QTest::qWaitForWindowExposed(box.m_pWindow));
	box.m_pWindow->verifyCscope();
	QTRY_COMPARE(recorder.m_slSeen, QStringList{"PreferencesDlg"});
	QVERIFY(BaseTool::isAvailable(BaseTool::Cscope));
	QVERIFY(!BaseTool::isAvailable(BaseTool::Ctags));
	QCOMPARE(marks.slTips, (QStringList{QString(), "Not found", QString()}));
	QCOMPARE(marks.slFields.value(BaseTool::Cscope), QString());
	QVERIFY2(!marks.sRed.contains(QLatin1String("Cscope")), qPrintable(marks.sRed));
}

/**
 * Start-up with a wrong Ctags path and a project that restores an open file: the
 * preferences come first, the Ctags message once after them.
 */
void TestApplication::startupRestoredFile()
{
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.openAt("src/main.c", 1, 1));
	QVERIFY(box.closeProject());
	delete box.m_pWindow;
	box.m_pWindow = nullptr;

	const ToolPath path(BaseTool::Ctags, QStringLiteral("/no/such/ctags"));
	ModalRecorder recorder;

	// As in main(): the project opens before the check of the tools ends
	box.m_pWindow = new KScope();
	box.m_pWindow->show();
	QVERIFY(QTest::qWaitForWindowExposed(box.m_pWindow));
	box.m_pWindow->openProject(box.projDir());
	box.m_pWindow->verifyCscope();
	QTRY_COMPARE(recorder.m_slSeen.size(), 2);
	QTest::qWait(300);
	QCOMPARE(recorder.m_slSeen, (QStringList{"PreferencesDlg",
		configureFirst("Ctags")}));
	EditorPage* pPage = box.editors()->findEditorPage(
		box.path(QStringLiteral("src/main.c")));
	QVERIFY(pPage != nullptr);
	QCOMPARE(tagTexts(pPage->getTagList()), QStringList());
}

/**
 * Start-up with a wrong Ctags path and a restored file, and the path fixed in the
 * preferences: no Ctags message after them, as Ctags works now.
 */
void TestApplication::startupFixedInDialog()
{
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.openAt("src/main.c", 1, 1));
	QVERIFY(box.closeProject());
	delete box.m_pWindow;
	box.m_pWindow = nullptr;

	const QString sCtags = Config().getCtagsPath();
	const ToolPath path(BaseTool::Ctags, QStringLiteral("/no/such/ctags"));
	ModalRecorder recorder;
	recorder.m_fnInspect = [&sCtags](QWidget* pWidget) {
		if (auto* pDlg = qobject_cast<PreferencesDlg*>(pWidget)) {
			pDlg->findChild<PrefFrontend*>()->m_pCtagsURL->lineEdit()->setText(
				sCtags);
			pDlg->accept();
		}
	};

	box.m_pWindow = new KScope();
	box.m_pWindow->show();
	QVERIFY(QTest::qWaitForWindowExposed(box.m_pWindow));
	box.m_pWindow->openProject(box.projDir());
	box.m_pWindow->verifyCscope();
	QTRY_COMPARE(recorder.m_slSeen, QStringList{"PreferencesDlg"});
	QTest::qWait(300);
	QCOMPARE(recorder.m_slSeen, QStringList{"PreferencesDlg"});
	QVERIFY(BaseTool::isAvailable(BaseTool::Ctags));
}

/**
 * Start-up with a failed tool: the programs are checked once, and the preferences
 * show the result of that check.
 */
void TestApplication::startupChecksOnce()
{
	QTemporaryDir dirBin;
	const QString sCscope = writeCounting(dirBin.path(), QStringLiteral("cscope"),
		Config().getCscopePath());
	const QString sCtags = writeCounting(dirBin.path(), QStringLiteral("ctags"),
		Config().getCtagsPath());
	Sandbox box;
	QVERIFY(box.create());
	const ToolPath pathCscope(BaseTool::Cscope, sCscope);
	const ToolPath pathCtags(BaseTool::Ctags, sCtags);
	const ToolPath pathDot(BaseTool::Dot, QStringLiteral("/no/such/dot"));
	ModalRecorder recorder;
	ToolMarks marks;
	recorder.m_fnInspect = [&marks](QWidget* pWidget) { marks.read(pWidget); };

	box.m_pWindow = new KScope();
	box.m_pWindow->show();
	QVERIFY(QTest::qWaitForWindowExposed(box.m_pWindow));
	box.m_pWindow->verifyCscope();
	QTRY_COMPARE(recorder.m_slSeen, QStringList{"PreferencesDlg"});

	// -V and -h of cscope, --help of ctags
	QCOMPARE(countedRuns(sCscope), 2);
	QCOMPARE(countedRuns(sCtags), 1);
	QCOMPARE(marks.slTips, (QStringList{QString(), QString(), "Not found"}));
	QVERIFY2(marks.sRed.contains(QLatin1String("Dot:")), qPrintable(marks.sRed));
	QCOMPARE(marks.slFields.value(BaseTool::Dot), QStringLiteral("/no/such/dot"));
}

/**
 * OK in the preferences checks each program once; the tools in use are those of
 * that check.
 */
void TestApplication::okChecksOnce()
{
	QTemporaryDir dirBin;
	const QString sCscope = writeCounting(dirBin.path(), QStringLiteral("cscope"),
		Config().getCscopePath());
	const QString sCtags = writeCounting(dirBin.path(), QStringLiteral("ctags"),
		Config().getCtagsPath());
	const QString sDot = writeCounting(dirBin.path(), QStringLiteral("dot"),
		Config().getDotPath());
	Sandbox box;
	QVERIFY(box.create());
	const ToolPath pathCscope(BaseTool::Cscope, sCscope);
	const ToolPath pathCtags(BaseTool::Ctags, sCtags);
	const ToolPath pathDot(BaseTool::Dot, sDot);
	QVERIFY(box.openWindow());
	for (const QString& sProgram : {sCscope, sCtags, sDot})
		QFile::remove(sProgram + QStringLiteral(".count"));

	ModalRecorder recorder;
	recorder.m_fnInspect = [](QWidget* pWidget) {
		if (auto* pDlg = qobject_cast<PreferencesDlg*>(pWidget))
			pDlg->accept();
	};
	box.action("options_configure")->trigger();
	QCOMPARE(recorder.m_slSeen, QStringList{"PreferencesDlg"});
	QCOMPARE(countedRuns(sCscope), 2);
	QCOMPARE(countedRuns(sCtags), 1);
	QCOMPARE(countedRuns(sDot), 1);
	for (BaseTool::Kind kind : {BaseTool::Cscope, BaseTool::Ctags, BaseTool::Dot})
		QVERIFY2(BaseTool::isAvailable(kind), qPrintable(BaseTool::toolName(kind)));
}

/**
 * With Cscope unavailable, the actions of the user show a message and ask for no
 * symbol; a saved file starts no build.
 */
void TestApplication::cscopeUnavailableActions()
{
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(box.setProjectEntry("AutoRebuildTime", QStringLiteral("0")));
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.openAt("src/main.c", 28, 12));
	const ToolOff off(BaseTool::Cscope);
	ModalRecorder recorder;
	QStringList slExpected;

	for (const char* szAction : {"cscope_definition", "cscope_quick_def",
		"cscope_rebuild", "edit_comp_symbol"}) {
		box.action(szAction)->trigger();
		slExpected << configureFirst("Cscope");
		QTRY_VERIFY2(recorder.m_slSeen.size() >= slExpected.size(), szAction);
		QTest::qWait(100);
		QVERIFY2(recorder.m_slSeen == slExpected,
			qPrintable(szAction + QStringLiteral(": ") +
			recorder.m_slSeen.join('|')));
		QCOMPARE(shownCallLists(), 0);
	}
	QVERIFY(box.m_pWindow->findChild<ProgressDlg*>() == nullptr);

	// The automatic build after a save is skipped silently
	QSignalSpy spy(box.m_pWindow->statusBar(), &QStatusBar::messageChanged);
	EditorPage* pPage = box.editors()->getCurrentPage();
	pPage->getDocument()->insertLine(0, QString());
	pPage->save();
	QTest::qWait(1500);
	QCOMPARE(recorder.m_slSeen, slExpected);
	for (const QList<QVariant>& args : std::as_const(spy)) {
		const QString sMsg = args.at(0).toString();
		QVERIFY2(!sMsg.startsWith(QLatin1String("Rebuilding")),
			qPrintable(sMsg));
	}
}

/**
 * With Cscope unavailable, the queries that do not pass through the check of the
 * main window are refused: Refresh keeps the results, a call graph and a call tree
 * stay as they are; the tree node is queried after the preferences fixed Cscope.
 */
void TestApplication::cscopeUnavailableQueries()
{
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.query(CscopeTool::Reference, QStringLiteral("log_msg")));
	auto* pPage = qobject_cast<QueryPage*>(box.queryTabs()->currentWidget());
	QueryView* pView = box.currentView();
	const QList<Record> listOld = box.records(pView);

	CallTreeDlg* pGraphDlg = box.callTree(&context, QStringLiteral("run_app"));
	QVERIFY(pGraphDlg != nullptr);
	GraphWidget* pGraph = pGraphDlg->m_pGraphWidget;
	QTRY_VERIFY(pGraph->updatesEnabled());

	CallTreeDlg* pTreeDlg = box.callTree(&context,
		QStringLiteral("process_items"));
	QVERIFY(pTreeDlg != nullptr);
	pTreeDlg->m_pCalledButton->click();
	QTreeWidget* pTree = pTreeDlg->m_pCalledWidget;
	QTRY_VERIFY(pTree->isEnabled());
	QTreeWidgetItem* pNode = pTree->topLevelItem(0)->child(1);
	QCOMPARE(pNode->text(0), QStringLiteral("compute_area"));

	auto pOff = std::make_unique<ToolOff>(BaseTool::Cscope);
	auto pRecorder = std::make_unique<ModalRecorder>();
	QStringList slExpected;

	// Refresh keeps the old results
	box.queryTabs()->setCurrentWidget(pPage);
	box.action("query_refresh")->trigger();
	slExpected << configureFirst("Cscope");
	QTRY_COMPARE(pRecorder->m_slSeen, slExpected);
	QCOMPARE(box.records(pView), listOld);
	QVERIFY(pView->isEnabled());
	QVERIFY(!pPage->isRunning());

	// No "too many results" and no multiple-call node
	QVERIFY(nodeMenu(pGraph, QStringLiteral("run_app"), "showCalled"));
	slExpected << configureFirst("Cscope");
	QTRY_VERIFY(pRecorder->m_slSeen.size() >= slExpected.size());
	QTest::qWait(300);
	QCOMPARE(pRecorder->m_slSeen, slExpected);
	QCOMPARE(pGraph->getNodes().keys(), QStringList{"run_app"});

	// No child, and no "No results"
	pTree->expandItem(pNode);
	slExpected << configureFirst("Cscope");
	QTRY_VERIFY(pRecorder->m_slSeen.size() >= slExpected.size());
	QTest::qWait(300);
	QCOMPARE(pRecorder->m_slSeen, slExpected);
	QCOMPARE(pNode->childCount(), 0);
	QVERIFY(pTree->isEnabled());
	pTree->collapseItem(pNode);

	// OK with a passing Cscope
	pRecorder.reset();
	pOff.reset();
	BaseTool::setAvailable(BaseTool::Cscope, false);
	onDialog<PreferencesDlg>(&context, [](PreferencesDlg* pDlg) {
		pDlg->accept();
	});
	box.action("options_configure")->trigger();
	QTRY_VERIFY(BaseTool::isAvailable(BaseTool::Cscope));
	QCOMPARE(expandNode(pNode), QStringList{"fn 20"});
}

/**
 * With Cscope unavailable, the entries that open a call list show a message and no
 * list: in the menus of a graph node and of a multiple-call node, and Find
 * Definition of a query result.
 */
void TestApplication::cscopeUnavailableLists()
{
	if (QStandardPaths::findExecutable(QStringLiteral("dot")).isEmpty())
		QSKIP("dot not installed");

	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.query(CscopeTool::Reference, QStringLiteral("log_msg")));
	QCOMPARE(box.currentView()->topLevelItem(4)->text(0),
		QStringLiteral("run_app"));

	const int nDegree = GraphWidget::maxNodeDegree();
	const auto guard = qScopeGuard([nDegree]() {
		GraphWidget::setMaxNodeDegree(nDegree);
	});
	GraphWidget::setMaxNodeDegree(2);
	CallTreeDlg* pDlg = box.callTree(&context, QStringLiteral("process_items"));
	QVERIFY(pDlg != nullptr);
	GraphWidget* pGraph = pDlg->m_pGraphWidget;
	QTRY_VERIFY(pGraph->updatesEnabled());
	QString sText;
	answerMessageBox(&context, QMessageBox::Ok, &sText);
	QVERIFY(nodeMenuDraw(pGraph, QStringLiteral("process_items"),
		"showCalled"));
	QTRY_VERIFY(!sText.isEmpty());
	QTRY_VERIFY(pGraph->updatesEnabled());
	QString sMulti;
	for (GraphNode* pNode : pGraph->getNodes()) {
		if (pNode->isMultiCall())
			sMulti = pNode->getFunc();
	}
	QVERIFY(!sMulti.isEmpty());

	const ToolOff off(BaseTool::Cscope);
	ModalRecorder recorder;
	QStringList slExpected;
	const auto check = [&](const char* szWhat) {
		slExpected << configureFirst("Cscope");
		if (!QTest::qWaitFor([&]() {
			return recorder.m_slSeen.size() >= slExpected.size();
		})) {
			return QStringLiteral("%1: no message").arg(QLatin1String(szWhat));
		}

		QTest::qWait(200);
		if (recorder.m_slSeen != slExpected || shownCallLists() != 0) {
			return QStringLiteral("%1: %2, %3 lists").arg(QLatin1String(szWhat),
				recorder.m_slSeen.join('|')).arg(shownCallLists());
		}

		return QString();
	};

	for (const char* szAction : {"listCalled", "listCalling", "findDef"}) {
		QVERIFY(nodeMenu(pGraph, QStringLiteral("process_items"), szAction));
		const QString sError = check(szAction);
		QVERIFY2(sError.isEmpty(), qPrintable(sError));
	}

	QVERIFY(nodeMenu(pGraph, sMulti, "multiCallList", "graphMultiCallMenu"));
	QString sError = check("multiCallList");
	QVERIFY2(sError.isEmpty(), qPrintable(sError));

	QVERIFY(chooseEntry(box.resultMenu(4, 0),
		QStringLiteral("Find Definition")));
	sError = check("Find Definition");
	QVERIFY2(sError.isEmpty(), qPrintable(sError));
}

/**
 * An automatic build that is skipped while Cscope is unavailable runs after OK in
 * the preferences, with a passing Cscope.
 */
void TestApplication::cscopeSkippedRebuild()
{
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(box.setProjectEntry("AutoRebuildTime", QStringLiteral("0")));
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.openAt("src/main.c", 1, 1));
	QSignalSpy spy(box.m_pWindow->statusBar(), &QStatusBar::messageChanged);
	const auto rebuilds = [&spy]() {
		int nCount = 0;
		for (const QList<QVariant>& args : std::as_const(spy)) {
			nCount += args.at(0).toString().endsWith(
				QLatin1String("database...Done!"));
		}
		return nCount;
	};

	// cscope compares whole seconds
	QTest::qWait(1100);
	BaseTool::setAvailable(BaseTool::Cscope, false);
	const auto guard = qScopeGuard([]() {
		BaseTool::setAvailable(BaseTool::Cscope, true);
	});
	{
		ModalRecorder recorder;
		EditorPage* pPage = box.editors()->getCurrentPage();
		pPage->getDocument()->insertLine(0, QString());
		pPage->save();
		QTest::qWait(1000);
		QCOMPARE(recorder.m_slSeen, QStringList());
		QCOMPARE(rebuilds(), 0);
	}

	onDialog<PreferencesDlg>(&context, [](PreferencesDlg* pDlg) {
		pDlg->accept();
	});
	box.action("options_configure")->trigger();
	QTRY_COMPARE(rebuilds(), 1);
	QTest::qWait(1000);
	QCOMPARE(rebuilds(), 1);

	// The database knows the new line
	QVERIFY(box.query(CscopeTool::Definition, QStringLiteral("run_app")));
	QCOMPARE(box.currentView()->topLevelItem(0)->text(2), QStringLiteral("20"));
}

/**
 * With Cscope unavailable and no database, an automatic build opens no progress
 * dialogue and keeps the messages of the last build.
 */
void TestApplication::cscopeUnavailableNoDatabase()
{
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(box.setProjectEntry("AutoRebuildTime", QStringLiteral("0")));
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.openAt("src/main.c", 1, 1));
	box.messages()->addText(QStringLiteral("cscope: a message of the last build"));
	const QString sMessages = box.messageText();

	for (const char* szFile : {"cscope.out", "cscope.in.out", "cscope.po.out"})
		QFile::remove(box.projDir() + '/' + QLatin1String(szFile));

	const ToolOff off(BaseTool::Cscope);
	ModalRecorder recorder;
	EditorPage* pPage = box.editors()->getCurrentPage();
	pPage->getDocument()->insertLine(0, QString());
	pPage->save();
	QTest::qWait(1000);
	QVERIFY(box.m_pWindow->findChild<ProgressDlg*>() == nullptr);
	QCOMPARE(box.messageText(), sMessages);
	QCOMPARE(recorder.m_slSeen, QStringList());

	// The same when the project opens
	QVERIFY(box.closeProject());
	box.m_pWindow->openProject(box.projDir());
	QVERIFY(box.waitChecked());
	QTest::qWait(500);
	QVERIFY(box.m_pWindow->findChild<ProgressDlg*>() == nullptr);
	QCOMPARE(recorder.m_slSeen, QStringList());
}

/**
 * With Ctags unavailable, two opened files show its message once, and their tag
 * lists stay empty.
 */
void TestApplication::ctagsUnavailable()
{
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	const ToolOff off(BaseTool::Ctags);
	ModalRecorder recorder;

	QVERIFY(box.openAt("src/main.c", 1, 1));
	CtagsList* pMain = box.editors()->getCurrentPage()->getTagList();
	QVERIFY(box.openAt("src/shapes.c", 1, 1));
	CtagsList* pShapes = box.editors()->getCurrentPage()->getTagList();
	QTRY_COMPARE(recorder.m_slSeen, QStringList{configureFirst("Ctags")});
	QTest::qWait(500);
	QCOMPARE(recorder.m_slSeen, QStringList{configureFirst("Ctags")});
	QCOMPARE(tagTexts(pMain), QStringList());
	QCOMPARE(tagTexts(pShapes), QStringList());
}

/**
 * With Dot unavailable, two call graphs show its message once.
 */
void TestApplication::dotUnavailable()
{
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	const ToolOff off(BaseTool::Dot);
	ModalRecorder recorder;

	// Without the symbol prompt, which the recorder would close
	auto* pManager = box.m_pWindow->findChild<CallTreeManager*>();
	for (const char* szFunc : {"run_app", "log_msg"}) {
		CallTreeDlg* pDlg = pManager->addDialog();
		pDlg->setRoot(QLatin1String(szFunc));
		pDlg->show();
		QTRY_COMPARE(recorder.m_slSeen, QStringList{configureFirst("Dot")});
	}
	QTest::qWait(500);
	QCOMPARE(recorder.m_slSeen, QStringList{configureFirst("Dot")});
}

/**
 * A new font of the query window applies to the open query and history pages.
 */
void TestApplication::queryFonts()
{
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.query(CscopeTool::Definition, QStringLiteral("main")));
	QVERIFY(box.openAt("src/main.c", 3, 1));
	QVERIFY(box.openAt("src/main.c", 28, 1));
	QCOMPARE(box.queryTabs()->count(), 2);

	QFont font = box.view(0)->font();
	font.setPointSize(font.pointSize() + 6);
	onDialog<PreferencesDlg>(&context, [&](PreferencesDlg* pDlg) {
		auto* pPages = pDlg->findChild<QListWidget*>();
		QTreeWidget* pFonts = pDlg->findChild<PrefFont*>()->m_pList;

		pPages->setCurrentRow(PreferencesDlg::Fonts);
		onDialog<QFontDialog>(&context, [&font](QFontDialog* pFontDlg) {
			pFontDlg->setCurrentFont(font);
			static_cast<QDialog*>(pFontDlg)->accept();
		});
		QVERIFY(doubleClickText(pFonts, QStringLiteral("Query Page"), 0));

		// Apply is enough
		pDlg->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Apply)
			->click();
		for (int i = 0; i < 2; i++)
			QCOMPARE(box.view(i)->font().pointSize(), font.pointSize());
		pDlg->reject();
	});
	box.action("options_configure")->trigger();
	QCOMPARE(box.view(0)->font().pointSize(), font.pointSize());
}

/**
 * Another theme of the editor reaches all open windows and those that are opened
 * afterwards. With automatic selection the colours of the desktop return.
 */
void TestApplication::themeChange()
{
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.query(CscopeTool::Definition, QStringLiteral("main")));
	QVERIFY(box.openAt("src/main.c", 3, 1));
	CallTreeDlg* pDlg = box.callTree(&context, QStringLiteral("run_app"));
	QVERIFY(pDlg != nullptr);
	QTRY_VERIFY(pDlg->m_pGraphWidget->updatesEnabled());

	// The backgrounds of all views, by name
	const auto colours = [&]() {
		const auto base = [](const QWidget* pWidget) {
			return pWidget->palette().color(QPalette::Base).name();
		};
		QMap<QString, QString> map;
		map.insert("application",
			QApplication::palette().color(QPalette::Base).name());
		for (int i = 0; i < box.queryTabs()->count(); i++)
			map.insert(QStringLiteral("query %1").arg(i), base(box.view(i)));
		map.insert("file list",
			base(box.m_pWindow->findChild<FileList*>()->getList()));
		for (const char* szFile : {"src/main.c", "src/util/log.c"}) {
			EditorPage* pPage = box.editors()->findEditorPage(
				box.path(szFile));
			if (pPage != nullptr) {
				map.insert(QStringLiteral("tags of ") + szFile,
					base(pPage->findChild<CtagsList*>()->getList()));
			}
		}
		map.insert("graph",
			pDlg->m_pGraphWidget->backgroundBrush().color().name());
		return map;
	};
	const auto differing = [&colours](const QString& sColour) {
		QStringList sl;
		const QMap<QString, QString> map = colours();
		for (auto itr = map.begin(); itr != map.end(); ++itr) {
			if (itr.value() != sColour)
				sl << itr.key() + ' ' + itr.value();
		}
		return sl;
	};
	const auto themeColour = []() {
		return QColor::fromRgb(KTextEditor::Editor::instance()->theme()
			.editorColor(KSyntaxHighlighting::Theme::BackgroundColor)).name();
	};
	const QPalette palDesktop = QApplication::palette();

	QVERIFY(chooseTheme(QStringLiteral("Dracula")));
	const QString sDark = themeColour();
	QTRY_COMPARE(differing(sDark), QStringList());
	const GraphNode* pNode = pDlg->m_pGraphWidget->getNodes().value(
		QStringLiteral("run_app"));
	QCOMPARE(pNode->brush().color(), GraphWidget::defaultPrefs().clrNode);
	QCOMPARE(pNode->textColor(), QApplication::palette().color(QPalette::Text));
	QVERIFY(!qApp->property("KDE_COLOR_SCHEME_PATH").toString().isEmpty());

	// New pages
	box.queries()->slotLockCurrent(true);
	QVERIFY(box.query(CscopeTool::Definition, QStringLiteral("run_app")));
	QVERIFY(box.openAt("src/util/log.c", 3, 1));
	QVERIFY(box.queryTabs()->count() > 1);
	QCOMPARE(colours().size(), box.queryTabs()->count() + 5);
	QCOMPARE(differing(sDark), QStringList());

	// The views have the colours of the theme for this desktop, which may differ
	// from the palette of the desktop
	QVERIFY(chooseTheme(QString()));
	QTRY_COMPARE(QApplication::palette(), palDesktop);
	QVERIFY(!qApp->property("KDE_COLOR_SCHEME_PATH").isValid());
	QVERIFY(QColor(themeColour()).lightness() > 128);
	const QString sDesktop = palDesktop.color(QPalette::Base).name();
	QStringList slExpected;
	if (themeColour() != sDesktop)
		slExpected << QStringLiteral("application ") + sDesktop;
	QCOMPARE(differing(themeColour()), slExpected);
}

/**
 * The chosen theme is there when the next window opens. When it changes, the tabs
 * of modified files keep their icon, and locked files stay locked.
 */
void TestApplication::themeOfNextWindow()
{
	Sandbox box;
	QVERIFY(box.create());
	const QString sDesktop = QApplication::palette().color(QPalette::Base)
		.name();
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.openAt("src/main.c", 3, 1));
	EditorPage* pPage = box.editors()->findEditorPage(box.path("src/main.c"));
	QVERIFY(pPage->getDocument()->insertText({0, 0}, QStringLiteral("x")));
	const qint64 nIcon = box.editors()->tabIcon(0).cacheKey();

	// The user has locked the file with the command of the editor
	pPage->getDocument()->setReadWrite(false);

	QVERIFY(chooseTheme(QStringLiteral("Dracula")));
	QTRY_VERIFY(QApplication::palette().color(QPalette::Base).name() !=
		sDesktop);
	const QString sDark = QApplication::palette().color(QPalette::Base).name();
	QCOMPARE(box.editors()->tabIcon(0).cacheKey(), nIcon);
	QVERIFY(!pPage->getDocument()->isReadWrite());

	// New preferences keep the icon, too
	box.editors()->applyPrefs();
	QCOMPARE(box.editors()->tabIcon(0).cacheKey(), nIcon);

	// Without a window the application has the colours of the desktop
	delete box.m_pWindow;
	box.m_pWindow = nullptr;
	QCOMPARE(QApplication::palette().color(QPalette::Base).name(), sDesktop);

	QVERIFY(box.openWindow());
	QCOMPARE(QApplication::palette().color(QPalette::Base).name(), sDark);
	QCOMPARE(box.m_pWindow->findChild<FileList*>()->getList()->palette()
		.color(QPalette::Base).name(), sDark);
}

/**
 * Another theme reaches the links and the result in the Make window, which can
 * stay open. The output itself and its position stay.
 */
void TestApplication::themeOfMakeWindow()
{
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(box.copyMakefiles());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	MakeDlg* pDlg = box.makeWindow();
	QVERIFY(pDlg != nullptr);
	QTextBrowser* pOutput = pDlg->m_pOutputBrowser;

	const auto run = [pDlg](const QString& sCmd) {
		pDlg->m_pCommandHistory->setCurrentText(sCmd);
		pDlg->m_pMakeButton->click();
		return QTest::qWaitFor([pDlg]() {
			return pDlg->m_pMakeButton->isEnabled(); }, TIMEOUT);
	};
	const auto linkColours = [pOutput]() {
		QSet<QString> set;
		for (QTextBlock block = pOutput->document()->begin(); block.isValid();
			block = block.next()) {
			for (auto itr = block.begin(); !itr.atEnd(); ++itr) {
				const QTextCharFormat fmt = itr.fragment().charFormat();
				if (fmt.isAnchor())
					set += fmt.foreground().color().name();
			}
		}
		return set;
	};
	const auto paletteLink = []() {
		return QSet<QString>{QApplication::palette().color(QPalette::Link)
			.name()};
	};
	const auto resultColour = [pOutput]() {
		return pOutput->document()->lastBlock().begin().fragment().charFormat()
			.foreground().color().name();
	};

	QVERIFY(run(QStringLiteral("make broken")));
	const QString sText = pOutput->toPlainText();
	QVERIFY(sText.endsWith(QLatin1String("Error")));
	QCOMPARE(linkColours(), paletteLink());
	QCOMPARE(resultColour(), QStringLiteral("#ff0000"));
	pOutput->verticalScrollBar()->setValue(
		pOutput->verticalScrollBar()->maximum() / 2);
	const int nPos = pOutput->verticalScrollBar()->value();

	const QSet<QString> setDesktop = paletteLink();
	QVERIFY(chooseTheme(QStringLiteral("Dracula")));
	QTRY_VERIFY(paletteLink() != setDesktop);
	QTRY_COMPARE(linkColours(), paletteLink());
	QCOMPARE(resultColour(), QStringLiteral("#ff8080"));
	QCOMPARE(pOutput->toPlainText(), sText);
	QCOMPARE(pOutput->verticalScrollBar()->value(), nPos);

	// The other result, in a build that starts with the dark theme
	QVERIFY(run(QStringLiteral("make")));
	QVERIFY(pOutput->toPlainText().endsWith(QLatin1String("Success")));
	QCOMPARE(resultColour(), QStringLiteral("#60c060"));
	QVERIFY(chooseTheme(QString()));
	QTRY_COMPARE(paletteLink(), setDesktop);
	QTRY_COMPARE(resultColour(), QStringLiteral("#008000"));
}

/**
 * The theme that the menu of one editor sets is for this editor only.
 */
void TestApplication::themeOfOneEditor()
{
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.openAt("src/util/log.c", 3, 1));
	QVERIFY(box.openAt("src/main.c", 3, 1));
	KTextEditor::View* pOther = box.editors()->findEditorPage(
		box.path("src/util/log.c"))->getView();
	KTextEditor::View* pView = box.editors()->findEditorPage(
		box.path("src/main.c"))->getView();
	const QString sGlobal = KTextEditor::Editor::instance()->theme().name();
	const QPalette pal = QApplication::palette();

	QAction* pMenuAction = pView->actionCollection()->action(
		QStringLiteral("view_schemas"));
	QVERIFY(pMenuAction != nullptr && pMenuAction->menu() != nullptr);
	emit pMenuAction->menu()->aboutToShow();
	QAction* pDracula = nullptr;
	for (QAction* pAction : pMenuAction->menu()->actions()) {
		if (pAction->data().toString() == QLatin1String("Dracula"))
			pDracula = pAction;
	}
	QVERIFY(pDracula != nullptr);
	pDracula->trigger();
	QCOMPARE(pView->theme().name(), QStringLiteral("Dracula"));

	// KTextEditor reports changes later
	QTest::qWait(100);
	QCOMPARE(pOther->theme().name(), sGlobal);
	QCOMPARE(KTextEditor::Editor::instance()->theme().name(), sGlobal);
	QCOMPARE(QApplication::palette(), pal);
	QVERIFY(!qApp->property("KDE_COLOR_SCHEME_PATH").isValid());
}

/**
 * The Settings menu always has one entry to configure the editor: that of the
 * current editor, or that of KScope if there is none.
 */
void TestApplication::configureEditorEntry()
{
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(saveImage(box.path("logo.png")));
	QVERIFY(box.openWindow());
	const auto entries = [&box]() {
		QStringList slNames;
		auto* pMenu = qobject_cast<QMenu*>(box.m_pWindow->guiFactory()
			->container(QStringLiteral("settings"), box.m_pWindow));
		for (const QAction* pAction : pMenu->actions()) {
			if (pAction->isVisible() && pAction->text().remove('&').startsWith(
				QLatin1String("Configure Editor"))) {
				slNames << pAction->objectName();
			}
		}
		return slNames;
	};
	const QStringList slOwn{"options_configure_editor"};
	const QStringList slEditor{"set_confdlg"};

	// No project, no file
	QCOMPARE(entries(), slOwn);
	bool bShown = false;
	onDialog<QDialog>(&context, [&bShown](QDialog* pDlg) {
		bShown = !pDlg->findChildren<KTextEditor::ConfigPage*>().isEmpty();
		pDlg->reject();
	});
	box.action("options_configure_editor")->trigger();
	QVERIFY(bShown);

	QVERIFY(box.openProject());
	QCOMPARE(entries(), slOwn);
	QVERIFY(box.openAt("src/main.c", 3, 1));
	QCOMPARE(entries(), slEditor);
	QVERIFY(box.openAt("src/util/log.c", 3, 1));
	QCOMPARE(entries(), slEditor);

	// An image has no menus
	QVERIFY(box.activateInTree("logo.png"));
	QCOMPARE(entries(), slOwn);
	QVERIFY(box.openAt("src/main.c", 3, 1));
	QCOMPARE(entries(), slEditor);

	// The session of the project opens the files again
	QVERIFY(box.closeProject());
	QCOMPARE(entries(), slOwn);
	QVERIFY(box.openProject());
	QCOMPARE(box.editors()->count() > 1, true);
	QCOMPARE(entries(), slEditor);
	box.action("window_close_all")->trigger();
	QCOMPARE(box.editors()->count(), 0);
	QCOMPARE(entries(), slOwn);

	// Closing the last file
	QVERIFY(box.openAt("src/main.c", 3, 1));
	QCOMPARE(entries(), slEditor);
	box.action("file_close")->trigger();
	QCOMPARE(entries(), slOwn);

	// A shortcut of the user opens the dialogue with and without an editor
	const auto shownByKey = [&]() {
		bShown = false;
		onDialog<QDialog>(&context, [&bShown](QDialog* pDlg) {
			bShown = !pDlg->findChildren<KTextEditor::ConfigPage*>().isEmpty();
			pDlg->reject();
		});
		QWidget* pTarget = box.m_pWindow;
		box.m_pWindow->activateWindow();
		if (!QTest::qWaitForWindowActive(box.m_pWindow))
			return false;
		if (box.editors()->getCurrentPage() != nullptr)
			pTarget = box.editorFocus();
		QTest::keyClick(pTarget, Qt::Key_J,
			Qt::ControlModifier | Qt::AltModifier);
		return bShown;
	};
	box.action("options_configure_editor")->setShortcut(
		QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_J));
	QVERIFY(shownByKey());
	QVERIFY(box.openAt("src/main.c", 3, 1));
	QCOMPARE(entries(), slEditor);
	QVERIFY(shownByKey());
	QVERIFY(box.openAt("src/util/log.c", 3, 1));
	QVERIFY(shownByKey());
	QVERIFY(box.openAt("src/main.c", 3, 1));
	QVERIFY(shownByKey());
	box.action("window_close_all")->trigger();
	QCOMPARE(entries(), slOwn);
	QVERIFY(shownByKey());
}

/**
 * Without sorting, the file list shows the order of cscope.files after a
 * restart.
 */
void TestApplication::unsortedFileList()
{
	Sandbox box;
	QObject context;
	QVERIFY(box.create());

	// An order that is sorted neither way
	QStringList slFiles = box.paths(s_slSources);
	slFiles.swapItemsAt(0, 5);
	slFiles.swapItemsAt(2, 7);
	QFile file(box.projDir() + QStringLiteral("/cscope.files"));
	QVERIFY(file.open(QIODevice::WriteOnly));
	file.write(slFiles.join('\n').toUtf8() + '\n');
	file.close();

	const auto names = [&box]() {
		const QTreeWidget* pList = box.m_pWindow->findChild<FileList*>()
			->getList();
		QStringList slNames;
		for (int i = 0; i < pList->topLevelItemCount(); i++)
			slNames << pList->topLevelItem(i)->text(1);
		return slNames;
	};
	QStringList slStored;
	for (const QString& sPath : slFiles)
		slStored << QFileInfo(sPath).fileName();
	QStringList slSorted = slStored;
	slSorted.sort();

	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QCOMPARE(names(), slSorted);

	setOptions(&context, box.action("options_configure"), [](PrefOpt* pOpt) {
		pOpt->m_pAutoSortCheck->setChecked(false);
	});
	QVERIFY(box.m_pWindow->close());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QCOMPARE(names(), slStored);
}

/**
 * The Slow profile turns off the automatic features of new projects and the
 * repeated hints (queryHints() has the Fast profile).
 */
void TestApplication::slowProfile()
{
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());

	QList<bool> listChecked;
	const auto newProject = [&]() {
		onDialog<NewProjectDlg>(&context, [&](NewProjectDlg* pDlg) {
			listChecked << pDlg->m_pAutoRebuildCheck->isChecked()
				<< pDlg->m_pACCheck->isChecked();
			pDlg->reject();
		});
		box.action("project_new")->trigger();
	};
	newProject();
	setOptions(&context, box.action("options_configure"), [](PrefOpt* pOpt) {
		pOpt->m_pSysProfileCB->setCurrentIndex(1);
	});
	newProject();
	QCOMPARE(listChecked, (QList<bool>{true, true, false, false}));

	QVERIFY(box.openProject());
	onDialog<SymbolDlg>(&context, [](SymbolDlg* pDlg) {
		QTreeWidget* pList = pDlg->m_pHintList;
		QTest::keyClicks(pDlg->m_pSymbolHC, QStringLiteral("area"));
		pDlg->m_pHintButton->click();
		QTRY_COMPARE(pList->topLevelItemCount(), 1);
		pDlg->m_pContainRadio->click();
		QTest::qWait(1000);
		QCOMPARE(pList->topLevelItemCount(), 1);
		pDlg->m_pHintButton->click();
		QTRY_COMPARE(pList->topLevelItemCount(), 4);
		pDlg->reject();
	});
	box.action("cscope_definition")->trigger();
}

/**
 * The KScope Only menu has no entries of the editor; open editors keep their
 * menu (editorMenu() has the Embedded menu).
 */
void TestApplication::editorPopupMenu()
{
	const QStringList slKScope = {"References...", "Definition...",
		"Called Functions...", "Calling Functions...", "Find Text...",
		"Find EGrep Pattern...", "Find File...", "Including Files...",
		"Quick Definition", "Call Graph...", "Classes", "Edit in External Editor",
		"Close"};
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.openAt("src/main.c", 28, 12));
	KTextEditor::View* pOld = box.editors()->getCurrentPage()->getView();
	QVERIFY(menuTexts(pOld->contextMenu()).contains(QLatin1String("Cscope")));

	setOptions(&context, box.action("options_configure"), [](PrefOpt* pOpt) {
		pOpt->m_pEditorPopupCB->setCurrentIndex(1);
	});
	QVERIFY(box.openAt("src/shapes.c", 4, 1));
	KTextEditor::View* pNew = box.editors()->getCurrentPage()->getView();
	QCOMPARE(menuTexts(pNew->contextMenu()), slKScope);
	QVERIFY(menuTexts(pOld->contextMenu()).contains(QLatin1String("Cscope")));
}

/**
 * A hidden file list and the size of the query window survive a restart.
 */
void TestApplication::dockLayoutRestored()
{
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	const auto dock = [&box](const char* szName) {
		return box.m_pWindow->findChild<QDockWidget*>(QLatin1String(szName));
	};

	const int nOld = dock("QueryDock")->height();
	box.action("view_toggle_filelist_dock")->trigger();
	QVERIFY(!dock("FileViewDock")->isVisible());
	box.m_pWindow->resizeDocks({dock("QueryDock")}, {nOld + 120},
		Qt::Vertical);
	QTRY_VERIFY(dock("QueryDock")->height() > nOld + 100);
	const int nNew = dock("QueryDock")->height();

	QVERIFY(box.m_pWindow->close());
	QVERIFY(box.openWindow());
	QVERIFY(!dock("FileViewDock")->isVisible());
	QVERIFY(!box.action("view_toggle_filelist_dock")->isChecked());
	QTRY_COMPARE(dock("QueryDock")->height(), nNew);
}

/**
 * The docked windows leave room for the editors, with and without open files.
 */
void TestApplication::centralMinimumWidth()
{
	const int MIN_EDITOR = 200;
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	box.m_pWindow->resize(1000, 700);
	QDockWidget* pDock = box.m_pWindow->findChild<QDockWidget*>(
		QStringLiteral("FileViewDock"));
	QVERIFY(pDock);
	pDock->show();
	EditorTabs* pTabs = box.m_pWindow->findChild<EditorTabs*>();
	QVERIFY(pTabs);

	QCOMPARE(pTabs->count(), 0);
	box.m_pWindow->resizeDocks({pDock}, {5000}, Qt::Horizontal);
	QCoreApplication::processEvents();
	QVERIFY2(pTabs->width() >= MIN_EDITOR,
		qPrintable(QString::number(pTabs->width())));

	box.m_pWindow->parseCmdLine({box.path(s_slSources.first())});
	QTRY_COMPARE(pTabs->count(), 1);
	box.m_pWindow->resizeDocks({pDock}, {5000}, Qt::Horizontal);
	QCoreApplication::processEvents();
	const KTextEditor::View* pView =
		pTabs->findChild<KTextEditor::View*>();
	QVERIFY(pView);
	QVERIFY2(pView->width() >= MIN_EDITOR,
		qPrintable(QString::number(pView->width())));
}

/**
 * The query window leaves room for some lines of the editors and of the tag
 * list, with and without open files.
 */
void TestApplication::centralMinimumHeight()
{
	const int MIN_LINES = 5;
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	box.m_pWindow->resize(1000, 800);
	QDockWidget* pDock = box.m_pWindow->findChild<QDockWidget*>(
		QStringLiteral("QueryDock"));
	QVERIFY(pDock);
	pDock->show();
	EditorTabs* pTabs = box.m_pWindow->findChild<EditorTabs*>();
	QVERIFY(pTabs);

	// The file list would keep the height of the editors beside it
	QDockWidget* pFileDock = box.m_pWindow->findChild<QDockWidget*>(
		QStringLiteral("FileViewDock"));
	QVERIFY(pFileDock);
	pFileDock->hide();
	const int nMin = MIN_LINES * pTabs->fontMetrics().lineSpacing();

	QCOMPARE(pTabs->count(), 0);
	box.m_pWindow->resizeDocks({pDock}, {5000}, Qt::Vertical);
	QCoreApplication::processEvents();
	const int nEmpty = pTabs->height();

	box.m_pWindow->parseCmdLine({box.path(s_slSources.first())});
	QTRY_COMPARE(pTabs->count(), 1);
	box.m_pWindow->resizeDocks({pDock}, {5000}, Qt::Vertical);
	QCoreApplication::processEvents();
	const KTextEditor::View* pView =
		pTabs->findChild<KTextEditor::View*>();
	QVERIFY(pView);
	const int nText = pView->textAreaRect().height();
	const int nList = pTabs->findChild<CtagsList*>()->height();
	const QByteArray baSizes = QStringLiteral("empty %1, text %2, tag list %3, "
		"needed %4").arg(nEmpty).arg(nText).arg(nList).arg(nMin).toUtf8();
	QVERIFY2(nEmpty >= nMin, baSizes.constData());
	QVERIFY2(nText >= nMin, baSizes.constData());
	QVERIFY2(nList >= nMin, baSizes.constData());

	// The tag list would keep the height of the editor, too
	pTabs->slotToggleTagList();
	const auto restore = qScopeGuard([pTabs]() { pTabs->slotToggleTagList(); });
	QCoreApplication::processEvents();
	box.m_pWindow->resizeDocks({pDock}, {5000}, Qt::Vertical);
	QCoreApplication::processEvents();
	QVERIFY2(pView->textAreaRect().height() >= nMin, qPrintable(
		QString::number(pView->textAreaRect().height())));
}

/**
 * A locked query page is stored when the project is closed and comes back
 * locked; an unlocked one does not.
 */
void TestApplication::lockedPageRestored()
{
	const QString sCaption = QStringLiteral("References to log_msg");
	const QString sFile = QStringLiteral("References_to_log_msg1");
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());

	QVERIFY(box.query(CscopeTool::Reference, QStringLiteral("log_msg")));
	const QList<Record> listRecords = box.records(box.currentView());
	QCOMPARE(listRecords.size(), 8);
	box.queries()->slotLockCurrent(true);
	QVERIFY(box.query(CscopeTool::Definition, QStringLiteral("count_items")));
	QVERIFY(box.findTab(sCaption) >= 0);
	QVERIFY(box.closeProject());
	QCOMPARE(box.queryTabs()->count(), 0);

	const QJsonObject obj = QJsonDocument::fromJson(
		readFile(box.projDir() + '/' + sFile).toUtf8()).object();
	QCOMPARE(obj["format"].toString(), QStringLiteral("kscope-query"));
	QCOMPARE(obj["type"].toInt(-1), 0);
	QCOMPARE(obj["text"].toString(), QStringLiteral("log_msg"));
	QCOMPARE(obj["records"].toArray().size(), 8);
	QCOMPARE(box.session().readEntry("QueryFiles", QStringList()),
		QStringList{sFile});

	QVERIFY(box.openProject());
	const int nTab = box.findTab(sCaption);
	QVERIFY(nTab >= 0);
	QVERIFY(qobject_cast<QueryPageBase*>(box.queryTabs()->widget(nTab))
		->isLocked());
	QCOMPARE(box.findTab(QStringLiteral("Definition of count_items")), -1);
	QVERIFY(QFile::exists(box.projDir() + '/' + sFile));

	// The page is sorted after loading
	QList<Record> listLoaded = box.records(box.view(nTab));
	QList<Record> listSaved = listRecords;
	std::sort(listLoaded.begin(), listLoaded.end());
	std::sort(listSaved.begin(), listSaved.end());
	QCOMPARE(listLoaded, listSaved);
}

/**
 * Tabs moved by their menu keep the focus in the editor, and the project
 * keeps their order. Close All works from a tab, too.
 */
void TestApplication::movedTabs()
{
	Sandbox box;
	QObject context;
	QString sText;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	for (const char* szFile : {"src/main.c", "src/util/log.c", "src/shapes.c"})
		QVERIFY(box.openAt(QLatin1String(szFile), 1, 1));
	box.m_pWindow->activateWindow();
	QVERIFY(QTest::qWaitForWindowActive(box.m_pWindow));

	// Typing goes on in the moved file. Sandbox::editorFocus() would set the
	// focus itself
	EditorPage* pShapes = box.editors()->getCurrentPage();
	QVERIFY(tabAction(box.editors(), 2, "tab_move_first"));
	QCOMPARE(tabOrder(box.editors()), (QStringList{"shapes.c", "main.c",
		"log.c"}));
	QWidget* pFocus = QApplication::focusWidget();
	QVERIFY(pShapes->isAncestorOf(pFocus));
	QTest::keyClicks(pFocus, QStringLiteral(" "));
	QVERIFY(pShapes->isModified());

	const QStringList slOrder = {"shapes.c", "log.c", "main.c"};
	QVERIFY(tabAction(box.editors(), 1, "tab_move_right"));
	QCOMPARE(tabOrder(box.editors()), slOrder);

	// A new window, as after a restart
	answerMessageBox(&context, QMessageBox::No, &sText);
	QVERIFY(box.closeProject());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QTRY_COMPARE(tabOrder(box.editors()), slOrder);
	QCOMPARE(box.editors()->currentIndex(), 0);

	QVERIFY(tabAction(box.editors(), 2, "tab_close_left"));
	QCOMPARE(tabOrder(box.editors()), QStringList{"main.c"});
	QCOMPARE(box.editors()->getCurrentPage()->getFilePath(),
		box.path("src/main.c"));

	QVERIFY(tabAction(box.editors(), 0, "tab_close_all"));
	QCOMPARE(box.editors()->count(), 0);
	QMenu* pBookmarks = nullptr;
	for (const QAction* pAction : box.m_pWindow->menuBar()->actions()) {
		if (pAction->text().remove('&') == QLatin1String("Bookmarks"))
			pBookmarks = pAction->menu();
	}
	QVERIFY(pBookmarks);
	QCOMPARE(menuTexts(pBookmarks), QStringList{"Global Bookmarks"});
}

/**
 * Saving a file that is not the current one, from the menu of its tab, leaves
 * the title and the cursor position of the current file alone.
 */
void TestApplication::backgroundSave()
{
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.openAt("src/main.c", 19, 1));
	EditorPage* pMain = box.editors()->getCurrentPage();
	QVERIFY(box.openAt("src/util/log.c", 7, 1));
	const QString sPosition = box.positionText();
	const QString sTitle = box.m_pWindow->windowTitle();
	QVERIFY2(sTitle.endsWith(box.path("src/util/log.c")), qPrintable(sTitle));
	QVERIFY2(sPosition.contains(QLatin1String("Line: 7")), qPrintable(sPosition));

	QSignalSpy spy(pMain, &EditorPage::fileOpened);
	pMain->getDocument()->insertText(KTextEditor::Cursor(0, 0),
		QStringLiteral(" "));
	QVERIFY(tabAction(box.editors(), 0, "tab_save"));
	QTRY_COMPARE(spy.count(), 1);
	QVERIFY(readFile(box.path("src/main.c")).startsWith(' '));
	QCOMPARE(box.m_pWindow->windowTitle(), sTitle);
	QCOMPARE(box.positionText(), sPosition);

	chooseFile(&context, box.path("src/copy.c"));
	QVERIFY(tabAction(box.editors(), 0, "tab_save_as"));
	QTRY_COMPARE(spy.count(), 2);
	QCOMPARE(tabTitle(box.editors(), 0), QStringLiteral("copy.c"));
	QCOMPARE(box.m_pWindow->windowTitle(), sTitle);
	QCOMPARE(box.positionText(), sPosition);

	// The current file: the title follows
	const auto title = [&box]() { return box.m_pWindow->windowTitle(); };
	box.editors()->setCurrentIndex(0);
	QVERIFY2(title().endsWith(box.path("src/copy.c")), qPrintable(title()));
	QVERIFY(box.positionText() != sPosition);
	chooseFile(&context, box.path("src/copy2.c"));
	QVERIFY(tabAction(box.editors(), 0, "tab_save_as"));
	QTRY_COMPARE(spy.count(), 3);
	QVERIFY2(title().endsWith(box.path("src/copy2.c")), qPrintable(title()));

	QVERIFY(tabAction(box.editors(), 0, "tab_copy_path"));
	QCOMPARE(QApplication::clipboard()->text(), box.path("src/copy2.c"));
}

/**
 * Open files with their cursors, the active file, bookmarks, a locked history
 * page and an open call graph are restored by a new window.
 */
void TestApplication::sessionRestored()
{
	const struct { const char* szFile; uint nLine; uint nCol; } files[] = {
		{"src/main.c", 28, 5}, {"src/util/log.c", 7, 1}, {"src/shapes.c", 24, 1}};
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());

	// Two jumps fill the history page; then place the cursors
	QVERIFY(box.query(CscopeTool::Definition, QStringLiteral("log_msg")));
	QTRY_COMPARE(box.cursor(), QStringLiteral("src/util/log.c:7:1"));
	QVERIFY(box.query(CscopeTool::Definition, QStringLiteral("run_app")));
	QTRY_COMPARE(box.cursor(), QStringLiteral("src/main.c:19:1"));
	const int nHistory = box.findTab(QStringLiteral("History 1"));
	QVERIFY(nHistory >= 0);
	QList<Record> listHistory = box.records(box.view(nHistory));
	QCOMPARE(listHistory.size(), 2);
	box.queryTabs()->setCurrentIndex(nHistory);
	box.queries()->slotLockCurrent(true);

	QStringList slOpen;
	emit box.m_pWindow->findChild<FileList*>()->fileRequested(
		box.path(QStringLiteral("src/shapes.c")), 0);
	QTRY_COMPARE(box.editors()->count(), 3);
	for (const auto& file : files) {
		EditorPage* pPage = box.editors()->findEditorPage(
			box.path(QLatin1String(file.szFile)));
		QVERIFY2(pPage != nullptr, file.szFile);
		QTRY_VERIFY(pPage->getDocument()->lines() > 5);
		QVERIFY(pPage->setCursorPos(file.nLine, file.nCol));
		uint nLine = 0, nCol = 0;
		QVERIFY(pPage->getCursorPos(nLine, nCol));
		slOpen << QStringLiteral("%1:%2:%3").arg(
			box.path(QLatin1String(file.szFile))).arg(nLine).arg(nCol);
	}
	const QString sCursor = box.cursor();
	QCOMPARE(sCursor, QStringLiteral("src/shapes.c:24:1"));

	// Bookmarks are stored with 0-based lines
	const QStringList slMarks = {box.path("src/main.c") + ":18:0",
		box.path("src/util/log.c") + ":6:0"};
	FileLocationList fllMarks;
	fllMarks << new FileLocation(box.path("src/main.c"), 18, 0)
		<< new FileLocation(box.path("src/util/log.c"), 6, 0);
	box.editors()->setBookmarks(fllMarks);
	qDeleteAll(fllMarks);

	CallTreeDlg* pGraph = box.m_pWindow->findChild<CallTreeManager*>()
		->addDialog();
	pGraph->setRoot(QStringLiteral("run_app"));
	pGraph->show();

	QVERIFY(box.closeProject());
	QCOMPARE(box.editors()->count(), 0);
	const KConfigGroup grp = box.session();
	QStringList slStored = grp.readEntry("OpenFiles", QStringList());
	slStored.sort();
	slOpen.sort();
	QCOMPARE(slStored, slOpen);
	QCOMPARE(grp.readEntry("LastOpenFile", QString()), box.path("src/shapes.c"));
	QStringList slStoredMarks = grp.readEntry("Bookmarks", QStringList());
	slStoredMarks.sort();
	QCOMPARE(slStoredMarks, slMarks);
	QCOMPARE(grp.readEntry("QueryFiles", QStringList()), QStringList{"History_1"});
	const QStringList slGraphs = grp.readEntry("CallTreeFiles", QStringList());
	QCOMPARE(slGraphs.size(), 1);
	QVERIFY(QFile::exists(box.projDir() + '/' + slGraphs.at(0)));

	// A new window, as after a restart
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QCOMPARE(box.editors()->count(), 3);
	QTRY_COMPARE(box.cursor(), sCursor);
	QCOMPARE(box.bookmarks(), slMarks);
	QObject context;
	onDialog<BookmarksDlg>(&context, [&box](BookmarksDlg* pDlg) {
		QList<Record> listMarks = box.records(pDlg->getView());
		std::sort(listMarks.begin(), listMarks.end());
		QCOMPARE(listMarks, QList<Record>({
			{"", "src/main.c", "19", "static int run_app(void)"},
			{"", "src/util/log.c", "7",
				"void log_msg(const char *msg, int value)"}}));
		pDlg->m_pCloseButton->click();
	});
	box.action("go_bookmarks")->trigger();

	const int nRestored = box.findTab(QStringLiteral("History 1"));
	QVERIFY(nRestored >= 0);
	QVERIFY(qobject_cast<QueryPageBase*>(box.queryTabs()->widget(nRestored))
		->isLocked());
	QList<Record> listRestored = box.records(box.view(nRestored));
	std::sort(listRestored.begin(), listRestored.end());
	std::sort(listHistory.begin(), listHistory.end());
	QCOMPARE(listRestored, listHistory);
	QVERIFY(QFile::exists(box.projDir() + QStringLiteral("/History_1")));

	int nGraphs = 0;
	for (QWidget* pWidget : QApplication::topLevelWidgets()) {
		auto* pDlg = qobject_cast<CallTreeDlg*>(pWidget);
		if (pDlg != nullptr && pDlg->isVisible()) {
			nGraphs++;
			QCOMPARE(pDlg->getFileName(), slGraphs.at(0));
		}
	}
	QCOMPARE(nGraphs, 1);

	// The other cursors
	for (const auto& file : files) {
		QVERIFY(box.editors()->findEditorPage(
			box.path(QLatin1String(file.szFile))) != nullptr);
		QTRY_COMPARE(box.cursor(), QStringLiteral("%1:%2:%3").arg(
			QLatin1String(file.szFile)).arg(file.nLine).arg(file.nCol));
	}
}

/**
 * Files of a session that no longer exist are skipped; without the last active
 * file, the last one of the list becomes active.
 */
void TestApplication::sessionMissingFiles()
{
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.openAt("src/main.c", 28, 5));
	QVERIFY(box.openAt("src/util/log.c", 7, 1));
	QVERIFY(box.openAt("src/shapes.c", 24, 1));
	QVERIFY(box.closeProject());
	const QStringList slOpen = box.session().readEntry("OpenFiles",
		QStringList());
	QCOMPARE(slOpen.size(), 3);

	// Of the remaining files, the one that comes last in the list
	QStringList slLeft = slOpen.filter(QRegularExpression(
		QStringLiteral("/(main|log)\\.c:")));
	QCOMPARE(slLeft.size(), 2);
	QVERIFY2(slOpen.constLast() == slLeft.constLast() ||
		slOpen.constLast().contains(QLatin1String("shapes.c")),
		qPrintable(slOpen.join(' ')));
	QVERIFY(QFile::remove(box.path("src/shapes.c")));

	QObject context;
	QVERIFY(box.openWindow());
	closeFileCheck(&context);
	QVERIFY(box.openProject());
	QCOMPARE(box.editors()->count(), 2);
	QVERIFY(box.editors()->findEditorPage(box.path("src/shapes.c")) == nullptr);
	QTRY_COMPARE(box.root() + '/' + box.cursor(), slLeft.constLast());
}

/**
 * An unlocked history page, an unlocked query page and a closed call graph do
 * not come back.
 */
void TestApplication::sessionLeftovers()
{
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.openAt("src/main.c", 11, 1));
	QVERIFY(box.query(CscopeTool::Definition, QStringLiteral("log_msg")));
	QTRY_COMPARE(box.cursor(), QStringLiteral("src/util/log.c:7:1"));
	QVERIFY(box.findTab(QStringLiteral("History 1")) >= 0);

	CallTreeDlg* pGraph = box.m_pWindow->findChild<CallTreeManager*>()
		->addDialog();
	pGraph->setRoot(QStringLiteral("run_app"));
	pGraph->show();
	QCOMPARE(box.callTrees().size(), 1);
	pGraph->close();
	QTRY_COMPARE(box.callTrees().size(), 0);

	// The build of the class data adds a file
	if (CtagsTool::hasClassData())
		QVERIFY(box.waitClasses());
	const QStringList slFilesBefore = QDir(box.projDir()).entryList(QDir::Files);

	QVERIFY(box.closeProject());
	QCOMPARE(box.session().readEntry("QueryFiles", QStringList()),
		QStringList());
	QCOMPARE(box.session().readEntry("CallTreeFiles", QStringList()),
		QStringList());
	QCOMPARE(QDir(box.projDir()).entryList(QDir::Files), slFilesBefore);

	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QCOMPARE(box.editors()->count(), 2);
	QCOMPARE(box.queryTabs()->count(), 1);
	QCOMPARE(tabTitle(box.queryTabs(), 0), QStringLiteral("Query"));
	QCOMPARE(box.callTrees().size(), 0);
}

/**
 * The Make window opens with the command and the directory of the last session;
 * a session without the window keeps them.
 */
void TestApplication::makeSettingsRestored()
{
	const QString sCommand = QStringLiteral("make broken");
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(box.copyMakefiles());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	MakeDlg* pDlg = box.makeWindow();
	QVERIFY(pDlg != nullptr);
	pDlg->m_pCommandHistory->setCurrentText(sCommand);
	pDlg->m_pMakeButton->click();
	QTRY_VERIFY_WITH_TIMEOUT(pDlg->m_pMakeButton->isEnabled(), TIMEOUT);
	pDlg->m_pCloseButton->click();

	// The second session does not open the window
	for (int i = 0; i < 2; i++) {
		QVERIFY(box.closeProject());
		QCOMPARE(box.session().readEntry("MakeCommand", QString()), sCommand);
		QCOMPARE(box.session().readEntry("MakeRoot", QString()), box.root());
		QVERIFY(box.openWindow());
		QVERIFY(box.openProject());
	}

	pDlg = box.makeWindow();
	QVERIFY(pDlg != nullptr);
	QCOMPARE(pDlg->getCommand(), sCommand);
	QCOMPARE(pDlg->getDir(), box.root());
}

/**
 * The first recent project opens again after a restart, also if it is a
 * cscope.out file (main() checks the option).
 */
void TestApplication::lastProject()
{
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(Config().getLoadLastProj());

	// Quit with the project open
	const auto restart = [&box]() {
		const bool bClosed = box.m_pWindow->close();
		QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
		box.m_pWindow = nullptr;
		Config().load();
		return bClosed && box.openWindow();
	};
	QVERIFY(restart());
	QCOMPARE(Config().getRecentProjects().value(0), box.projDir());
	box.m_pWindow->openLastProject();
	QVERIFY(box.waitBuilt());
	QVERIFY2(box.m_pWindow->windowTitle().startsWith(QLatin1String("sample")),
		qPrintable(box.m_pWindow->windowTitle()));

	const QString sDb = box.projDir() + QStringLiteral("/cscope.out");
	QVERIFY(box.m_pWindow->openCscopeOut(sDb));
	QVERIFY(restart());
	QCOMPARE(Config().getRecentProjects().value(0), sDb);
	box.m_pWindow->openLastProject();
	QVERIFY2(box.m_pWindow->windowTitle().startsWith(sDb),
		qPrintable(box.m_pWindow->windowTitle()));
}

/**
 * The command line opens a project directory, a cscope.proj file, a cscope.out
 * file or a source file; missing files are skipped.
 */
void TestApplication::commandLine()
{
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	const QString sMissing = box.path(QStringLiteral("missing.c"));
	const QString sDb = box.projDir() + QStringLiteral("/cscope.out");

	for (const QString& sArg : {box.projDir(),
		box.projDir() + QStringLiteral("/cscope.proj")}) {
		QTest::ignoreMessage(QtWarningMsg,
			QRegularExpression(QStringLiteral("ignoring missing argument")));
		box.m_pWindow->parseCmdLine({sMissing, sArg});
		QVERIFY(box.waitBuilt());
		QVERIFY2(box.m_pWindow->windowTitle().startsWith(
			QLatin1String("sample")), qPrintable(sArg));
		QVERIFY(box.openWindow());
	}

	box.m_pWindow->parseCmdLine({sDb});
	QVERIFY2(box.m_pWindow->windowTitle().startsWith(sDb),
		qPrintable(box.m_pWindow->windowTitle()));
	QVERIFY(box.openWindow());

	QTest::ignoreMessage(QtWarningMsg,
		QRegularExpression(QStringLiteral("not a cscope.out file")));
	box.m_pWindow->parseCmdLine({box.path(QStringLiteral("src/main.c"))});
	QCOMPARE(box.editors()->count(), 1);
	QCOMPARE(box.editors()->getCurrentPage()->getFilePath(),
		box.path(QStringLiteral("src/main.c")));
	QVERIFY(!box.action("project_close")->isEnabled());
}

/**
 * Relative arguments refer to the working directory: an editor gets the full
 * path, and a cscope.out file is found again from another directory.
 */
void TestApplication::relativeArguments()
{
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.closeProject());

	const QString sOldDir = QDir::currentPath();
	const auto restore = qScopeGuard([&sOldDir]() {
		QDir::setCurrent(sOldDir);
	});
	QVERIFY(QDir::setCurrent(box.path(QStringLiteral("include"))));
	QTest::ignoreMessage(QtWarningMsg,
		QRegularExpression(QStringLiteral("not a cscope.out file")));
	box.m_pWindow->parseCmdLine({QStringLiteral("../src/main.c")});
	QCOMPARE(box.editors()->count(), 1);
	QCOMPARE(box.editors()->getCurrentPage()->getFilePath(),
		box.path(QStringLiteral("src/main.c")));

	QVERIFY(box.openWindow());
	box.m_pWindow->parseCmdLine({QStringLiteral("../.cscope/cscope.out")});
	QCOMPARE(Config().getRecentProjects().value(0),
		box.projDir() + QStringLiteral("/cscope.out"));
	QVERIFY(box.closeProject());
	QVERIFY(QDir::setCurrent(sOldDir));
	box.m_pWindow->openLastProject();
	QVERIFY(box.action("project_close")->isEnabled());
}

/**
 * A cscope.out file opens as a temporary project: queries work, the project
 * dialogues are refused, and no session is kept.
 */
void TestApplication::temporaryProject()
{
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.closeProject());

	const QString sDb = box.projDir() + QStringLiteral("/cscope.out");
	const QString sProjFile = box.projDir() + QStringLiteral("/cscope.proj");
	const QString sProjBefore = readFile(sProjFile);
	const QStringList slFilesBefore = QDir(box.projDir()).entryList(QDir::Files);
	QVERIFY(box.m_pWindow->openCscopeOut(sDb));
	QVERIFY2(box.m_pWindow->windowTitle().startsWith(sDb),
		qPrintable(box.m_pWindow->windowTitle()));
	QCOMPARE(box.m_pWindow->findChild<FileList*>()->getList()
		->topLevelItemCount(), s_slSources.size());

	QVERIFY(box.query(CscopeTool::Definition, QStringLiteral("log_msg")));
	QCOMPARE(box.records(box.currentView()), (QList<Record>{{"log_msg",
		"src/util/log.c", "7", box.sourceLine("src/util/log.c", 7)}}));
	QTRY_COMPARE(box.cursor(), QStringLiteral("src/util/log.c:7:1"));

	QObject context;
	QString sText;
	answerMessageBox(&context, QMessageBox::Ok, &sText);
	box.action("project_add_rem_files")->trigger();
	QCOMPARE(sText.simplified(), QStringLiteral("The Add/Remove Files dialogue "
		"is not available for temporary projects."));
	sText.clear();
	answerMessageBox(&context, QMessageBox::Ok, &sText);
	box.action("project_properties")->trigger();
	QCOMPARE(sText.simplified(), QStringLiteral("The Project Properties "
		"dialogue is not available for temporary projects."));

	// Neither the editor nor the locked page comes back
	box.queries()->slotLockCurrent(true);
	QVERIFY(box.closeProject());
	QCOMPARE(readFile(sProjFile), sProjBefore);
	QCOMPARE(QDir(box.projDir()).entryList(QDir::Files), slFilesBefore);
	QVERIFY(box.m_pWindow->openCscopeOut(sDb));
	QCOMPARE(box.editors()->count(), 0);
	QCOMPARE(box.queryTabs()->count(), 1);
	QCOMPARE(tabTitle(box.queryTabs(), 0), QStringLiteral("Query"));
}

/**
 * A project written by KScope 1.6.2 opens with its files, cursors and
 * bookmarks. Its saved pages and call trees are not restored, which one dialogue
 * tells, but can be queried again.
 */
void TestApplication::projectOf162()
{
	const QStringList slPages = {"References_to_log_msg1",
		"Definition_of_log_msg1", "History_1", "run_app1"};
	Sandbox box;
	QString sText;
	QStringList slFiles;
	int nCheckable = 0;
	QVERIFY(box.create());
	QVERIFY(box.useSavedProject());

	// The saved project has no bookmarks: add some to the copy, as 1.6.2 wrote
	// them (see tests/fixtures/project/kde3/session)
	const QStringList slMarks = {box.path("src/main.c") + ":18:0",
		box.path("src/util/log.c") + ":6:0"};
	QString sProj = readFile(box.projDir() + "/cscope.proj");
	QCOMPARE(sProj.count(QLatin1String("\nBookmarks=\n")), 1);
	sProj.replace(QLatin1String("\nBookmarks=\n"),
		"\nBookmarks=" + slMarks.join(',') + '\n');
	QFile fileProj(box.projDir() + "/cscope.proj");
	QVERIFY(fileProj.open(QIODevice::WriteOnly));
	QCOMPARE(fileProj.write(sProj.toUtf8()), sProj.toUtf8().size());
	fileProj.close();

	QObject context;
	QVERIFY(box.openWindow());
	closeLoadError(&context, &sText, &slFiles, &nCheckable);
	QVERIFY(box.openProject());
	QVERIFY2(sText.startsWith(QLatin1String("4 saved query pages or call trees "
		"could not be restored.")), qPrintable(sText));
	QStringList slExpected = slPages;
	slFiles.sort();
	slExpected.sort();
	QCOMPARE(slFiles, slExpected);
	QCOMPARE(nCheckable, 4);
	QVERIFY(box.m_pWindow->windowTitle().startsWith(
		QLatin1String("baseline")));
	QCOMPARE(box.m_pWindow->findChild<FileList*>()->getList()
		->topLevelItemCount(), s_slSources.size());

	QCOMPARE(box.editors()->count(), 2);
	QTRY_COMPARE(box.cursor(), QStringLiteral("src/main.c:19:16"));
	QVERIFY(box.editors()->findEditorPage(box.path("src/util/log.c"), true)
		!= nullptr);
	QTRY_COMPARE(box.cursor(), QStringLiteral("src/util/log.c:7:1"));
	QCOMPARE(box.bookmarks(), slMarks);

	// An empty query page and an empty history page
	QCOMPARE(box.queryTabs()->count(), 2);
	QCOMPARE(tabTitle(box.queryTabs(), 0), QStringLiteral("Query"));
	QVERIFY(box.findTab(QStringLiteral("History 1")) >= 0);
	for (int i = 0; i < 2; i++) {
		QVERIFY(!qobject_cast<QueryPageBase*>(box.queryTabs()->widget(i))
			->isLocked());
		QCOMPARE(box.view(i)->topLevelItemCount(), 0);
	}
	QVERIFY(box.query(CscopeTool::Reference, QStringLiteral("log_msg")));
	QCOMPARE(box.records(box.currentView()).size(), 8);

	QVERIFY(box.callTrees().isEmpty());

	// The files stay, and the next session does not list them
	QVERIFY(box.closeProject());
	for (const QString& sFile : slPages) {
		const QString sSaved = readFile(s_sSourceDir +
			QStringLiteral("/tests/fixtures/saved-1.6/") + sFile);
		QCOMPARE(readFile(box.projDir() + '/' + sFile),
			QString(sSaved).replace(QLatin1String("$SAMPLE"), box.root()));
	}
	QVERIFY(box.openProject());
	QVERIFY(box.m_pWindow->findChildren<LoadErrorDlg*>().isEmpty());
}

/**
 * A damaged page is reported when the project is opened. A new project and a
 * page whose file is missing give no message. The dialogue can delete the
 * damaged file, and the same query can be saved again.
 */
void TestApplication::damagedPageReported()
{
	const QString sFile = QStringLiteral("Definition_of_log_msg1");
	Sandbox box;
	QObject context;
	QString sText;
	QStringList slFiles;
	int nCheckable = 0;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	const auto messages = [&box]() {
		return box.m_pWindow->findChildren<LoadErrorDlg*>().size();
	};
	QCOMPARE(messages(), 0);

	// Stores the locked page with the project
	const auto storePage = [&box]() {
		const bool bQueried = box.query(CscopeTool::Definition,
			QStringLiteral("log_msg"));
		box.queries()->slotLockCurrent(true);
		return bQueried && box.closeProject();
	};
	QVERIFY(storePage());
	const QString sPath = box.projDir() + '/' + sFile;
	QVERIFY(QFile::remove(sPath));
	QVERIFY(box.openProject());
	QCOMPARE(messages(), 0);

	QVERIFY(storePage());
	QVERIFY(QFile::resize(sPath, 50));
	closeLoadError(&context, &sText, &slFiles, &nCheckable);
	QVERIFY(box.openProject());
	QVERIFY2(sText.startsWith(QLatin1String("1 saved query page or call tree "
		"could not be restored.")), qPrintable(sText));
	QCOMPARE(slFiles, QStringList{sFile});
	QCOMPARE(nCheckable, 1);
	QCOMPARE(QFileInfo(sPath).size(), 50);

	QCOMPARE(messages(), 0);

	// The damaged file is still there, so a new page gets another name
	QVERIFY(storePage());
	QCOMPARE(box.session().readEntry("QueryFiles", QStringList()),
		QStringList{"Definition_of_log_msg2"});
	const QString sPath2 = box.projDir() + "/Definition_of_log_msg2";
	QVERIFY(QFile::resize(sPath2, 50));
	onDialog<LoadErrorDlg>(&context, [](LoadErrorDlg* pDlg) {
		pDlg->m_pDetailsButton->click();
		pDlg->m_pFileList->item(0)->setCheckState(Qt::Checked);
		pDlg->m_pDeleteButton->click();
		QCOMPARE(pDlg->m_pFileList->count(), 0);
		QVERIFY(pDlg->isVisible());
		pDlg->m_pCloseButton->click();
	});
	QVERIFY(box.openProject());
	QVERIFY(!QFile::exists(sPath2));
	QVERIFY(box.closeProject());
	QVERIFY(box.openProject());
	QCOMPARE(messages(), 0);

	// The name is free again
	QVERIFY(storePage());
	QCOMPARE(box.session().readEntry("QueryFiles", QStringList()),
		QStringList{"Definition_of_log_msg2"});
	QVERIFY(box.openProject());
	QCOMPARE(messages(), 0);
	QVERIFY(box.findTab(QStringLiteral("Definition of log_msg")) >= 0);
}

/**
 * A file that is listed as a query page, a call tree and a class tree is reported
 * only if none could load it, and only once.
 */
void TestApplication::pageListedTwice()
{
	const QString sFile = QStringLiteral("Definition_of_log_msg1");
	Sandbox box;
	QObject context;
	QString sText;
	QStringList slFiles;
	int nCheckable = 0;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.query(CscopeTool::Definition, QStringLiteral("log_msg")));
	box.queries()->slotLockCurrent(true);
	QVERIFY(box.closeProject());

	const auto listTwice = [&box, &sFile]() {
		KConfigGroup grp = box.session();
		grp.writeEntry("QueryFiles", QStringList{sFile, sFile});
		grp.writeEntry("CallTreeFiles", QStringList{sFile});
		grp.writeEntry("ClassTreeFiles", QStringList{sFile});
		return syncConfig(*grp.config());
	};
	QVERIFY(listTwice());
	QVERIFY(box.openProject());
	QVERIFY(box.m_pWindow->findChildren<LoadErrorDlg*>().isEmpty());
	QVERIFY(box.findTab(QStringLiteral("Definition of log_msg")) >= 0);
	QVERIFY(box.callTrees().isEmpty());
	QVERIFY(box.closeProject());

	QVERIFY(QFile::resize(box.projDir() + '/' + sFile, 50));
	QVERIFY(listTwice());
	closeLoadError(&context, &sText, &slFiles, &nCheckable);
	QVERIFY(box.openProject());
	QVERIFY2(sText.startsWith(QLatin1Char('1')), qPrintable(sText));
	QCOMPARE(slFiles, QStringList{sFile});
}

/**
 * Project > New Project with a hidden folder: the project file, the window and
 * the Project Files dialogue of the empty project, where Files and Tree add
 * the sources.
 */
void TestApplication::createHiddenProject()
{
	Sandbox box;
	QObject context;
	QString sQuestion, sStart;
	QVERIFY(box.copySample());
	QVERIFY(box.openWindow());

	onDialog<NewProjectDlg>(&context, [&](NewProjectDlg* pDlg) {
		pDlg->m_pNameEdit->setText(QStringLiteral("sample"));
		pDlg->m_pPathRequester->setUrl(QStringLiteral("/no/such/directory"));
		pDlg->m_pHiddenDirCheck->setChecked(true);
		pDlg->m_pSrcRootRequester->setUrl(box.root());
		pDlg->m_pCreateButton->click();
	});
	onDialog<ProjectFilesDlg>(&context, [&](ProjectFilesDlg* pDlg) {
		QCOMPARE(pDlg->windowTitle(), QStringLiteral("Project Files"));
		QCOMPARE(pDlg->m_pFileList->topLevelItemCount(), 0);
		QVERIFY(box.m_pWindow->windowTitle().startsWith(
			QLatin1String("sample")));
		QCOMPARE(box.queryTabs()->count(), 1);
		QCOMPARE(tabTitle(box.queryTabs(), 0), QStringLiteral("Query"));
		QCOMPARE(box.view(0)->topLevelItemCount(), 0);
		QTRY_COMPARE(box.treeRoots(), QStringList{"root"});

		chooseFile(&context, box.path("include/util.h"), &sStart);
		pDlg->m_pAddFilesButton->click();
		QCOMPARE(sStart, box.root());
		QCOMPARE(pDlg->m_pFileList->topLevelItemCount(), 1);
		QCOMPARE(pDlg->m_pFileList->topLevelItem(0)->text(0),
			box.path("include/util.h"));

		// A listed file is not added twice
		chooseFile(&context, box.path("include/util.h"));
		pDlg->m_pAddFilesButton->click();
		QCOMPARE(pDlg->m_pFileList->topLevelItemCount(), 1);

		// The scan skips it, too
		chooseFile(&context, box.root(), &sStart);
		answerMessageBox(&context, QMessageBox::Yes, &sQuestion);
		pDlg->m_pAddTreeButton->click();
		QTRY_COMPARE(pDlg->m_pFileList->topLevelItemCount(), 8);
		QCOMPARE(sStart, box.root());
		QCOMPARE(sQuestion, QStringLiteral(
			"Would you like to add 7 files to your project?"));
		pDlg->m_pOKButton->click();
	});
	box.action("project_new")->trigger();
	QVERIFY(box.waitBuilt());
	QCOMPARE(box.storedFiles(), box.paths(s_slSources));
	QCOMPARE(box.listedFiles().size(), 8);
	QVERIFY(box.closeProject());

	KConfig conf(box.projDir() + QStringLiteral("/cscope.proj"),
		KConfig::SimpleConfig);
	QCOMPARE(KConfigGroup(&conf, QString()).readEntry("Version", QString()),
		QStringLiteral("2"));
	const QMap<QString, QString> mapProject = {{"Name", "sample"},
		{"RootPath", box.root()}, {"FileTypes", "*.c *.h"},
		{"Kernel", "false"}, {"InvIndex", "true"}, {"NoCompress", "false"},
		{"SlowPathDef", "false"}, {"AutoRebuildTime", "10"},
		{"TabWidth", "0"}, {"CtagsCommand", ""}};
	QCOMPARE(conf.group(QStringLiteral("Project")).entryMap(), mapProject);
	const QMap<QString, QString> mapCompletion = {{"Enabled", "true"},
		{"MinChars", "3"}, {"Delay", "500"}, {"MaxEntries", "100"}};
	QCOMPARE(conf.group(QStringLiteral("AutoCompletion")).entryMap(),
		mapCompletion);
}

/**
 * A project in a named directory, the question about the open project, and the
 * errors for a bad name and a directory that cannot be created.
 */
void TestApplication::createNamedProject()
{
	const QString sQuestion = QStringLiteral("The current project needs to be "
		"closed before a new one is created. Would you like to close it now?");
	Sandbox box;
	QTemporaryDir dirParent;
	QObject context;
	QString sText;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());

	onDialog<NewProjectDlg>(&context, [&](NewProjectDlg* pDlg) {
		pDlg->m_pPathRequester->setUrl(dirParent.path());
		pDlg->m_pSrcRootRequester->setUrl(box.root());

		pDlg->m_pNameEdit->setText(QStringLiteral("my project"));
		answerMessageBox(&context, QMessageBox::Ok, &sText);
		pDlg->m_pCreateButton->click();
		QCOMPARE(sText, QStringLiteral(
			"Project names must not contain whitespace."));
		QVERIFY(pDlg->isVisible());

		pDlg->m_pNameEdit->setText(QStringLiteral("sample2"));
		pDlg->m_pCreateButton->click();
	});
	onDialog<ProjectFilesDlg>(&context, [](ProjectFilesDlg* pDlg) {
		pDlg->m_pCancelButton->click();
	});
	box.action("project_new")->trigger();
	QVERIFY(QFile::exists(dirParent.filePath(
		QStringLiteral("sample2/cscope.proj"))));
	QVERIFY(box.m_pWindow->windowTitle().startsWith(QLatin1String("sample2")));

	// No keeps the project open
	answerMessageBox(&context, QMessageBox::No, &sText);
	box.action("project_new")->trigger();
	QCOMPARE(sText.simplified(), sQuestion);
	QVERIFY(QApplication::activeModalWidget() == nullptr);
	QVERIFY(box.m_pWindow->windowTitle().startsWith(QLatin1String("sample2")));

	// Yes closes it; a file with the name of the project is an error, after
	// which the dialogue returns with its values
	QString sError;
	bool bReturned = false;
	QVERIFY(createFile(dirParent.filePath(QStringLiteral("plain"))));
	answerMessageBox(&context, QMessageBox::Yes, &sText);
	onDialog<NewProjectDlg>(&context, [&](NewProjectDlg* pDlg) {
		QVERIFY(!box.action("project_close")->isEnabled());
		pDlg->m_pNameEdit->setText(QStringLiteral("plain"));
		pDlg->m_pPathRequester->setUrl(dirParent.path());
		pDlg->m_pSrcRootRequester->setUrl(box.root());
		pDlg->m_pTypesEdit->setText(QStringLiteral("*.y"));
		pDlg->m_pAddButton->click();
		onDialog<QMessageBox>(&context, [&](QMessageBox* pBox) {
			sError = pBox->text();
			onDialog<NewProjectDlg>(&context, [&](NewProjectDlg* pAgain) {
				bReturned = true;
				QCOMPARE(pAgain->m_pNameEdit->text(), QStringLiteral("plain"));
				QCOMPARE(pAgain->m_pPathRequester->url(), dirParent.path());
				QCOMPARE(pAgain->m_pSrcRootRequester->url(), box.root());
				QCOMPARE(pAgain->m_pTypesList->count(), 3);
				pAgain->m_pNameEdit->setText(QStringLiteral("plain2"));
				onDialog<ProjectFilesDlg>(&context, [](ProjectFilesDlg* pFiles) {
					pFiles->m_pCancelButton->click();
				});
				pAgain->m_pCreateButton->click();
			});
			pBox->button(QMessageBox::Ok)->click();
		});
		pDlg->m_pCreateButton->click();
	});
	box.action("project_new")->trigger();
	QCOMPARE(sError, QStringLiteral("Failed to create the project directory "
		"(%1/plain)").arg(QDir(dirParent.path()).canonicalPath()));
	QVERIFY(bReturned);
	QVERIFY(box.m_pWindow->windowTitle().startsWith(QLatin1String("plain2")));

	// The file types are stored once
	KConfig conf(dirParent.filePath(QStringLiteral("plain2/cscope.proj")),
		KConfig::SimpleConfig);
	QCOMPARE(conf.group(QStringLiteral("Project")).readEntry("FileTypes",
		QString()), QStringLiteral("*.c *.h *.y"));
}

/**
 * New Project in an existing directory without a project: its files stay, and
 * an existing file list becomes the list of the project.
 */
void TestApplication::createInExistingDir()
{
	Sandbox box;
	QTemporaryDir dirParent;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	const QString sDir = dirParent.filePath(QStringLiteral("import"));
	QVERIFY(QDir().mkdir(sDir));
	QVERIFY(createFile(sDir + QStringLiteral("/notes.txt")));
	const QString sList = sDir + QStringLiteral("/cscope.files");
	QVERIFY(QFile::copy(box.projDir() + QStringLiteral("/cscope.files"), sList));
	const QString sStored = readFile(sList);

	onDialog<NewProjectDlg>(&context, [&](NewProjectDlg* pDlg) {
		pDlg->m_pNameEdit->setText(QStringLiteral("import"));
		pDlg->m_pPathRequester->setUrl(dirParent.path());
		pDlg->m_pSrcRootRequester->setUrl(box.root());
		pDlg->m_pCreateButton->click();
	});
	box.action("project_new")->trigger();
	QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(sDir + QStringLiteral("/cscope.out")) &&
		box.m_pWindow->findChild<ProgressDlg*>() == nullptr, TIMEOUT);
	QVERIFY(box.m_pWindow->windowTitle().startsWith(QLatin1String("import")));
	QVERIFY(QFile::exists(sDir + QStringLiteral("/cscope.proj")));
	QVERIFY(QFile::exists(sDir + QStringLiteral("/notes.txt")));
	QCOMPARE(readFile(sList), sStored);
	QCOMPARE(box.listedFiles().size(), s_slSources.size());
}

/**
 * New Project for a directory that holds a project already: Yes opens that
 * project, and No returns to the dialogue, which keeps the values.
 */
void TestApplication::createExistingProject()
{
	const QString sQuestion = QStringLiteral("The directory %1 already contains "
		"a project. Would you like to open this project instead?");
	Sandbox box;
	QTemporaryDir dirParent;
	QObject context;
	QString sText;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	const QString sProjFile = box.projDir() + QStringLiteral("/cscope.proj");
	const QString sStored = readFile(sProjFile);

	// A hidden directory: No, then Yes
	onDialog<NewProjectDlg>(&context, [&](NewProjectDlg* pDlg) {
		pDlg->m_pNameEdit->setText(QStringLiteral("other"));
		pDlg->m_pHiddenDirCheck->setChecked(true);
		pDlg->m_pSrcRootRequester->setUrl(box.root());
		answerMessageBox(&context, QMessageBox::No, &sText);
		pDlg->m_pCreateButton->click();
		QCOMPARE(sText.simplified(), sQuestion.arg(box.projDir()));
		QVERIFY(pDlg->isVisible());
		QCOMPARE(pDlg->m_pNameEdit->text(), QStringLiteral("other"));
		QVERIFY(pDlg->m_pHiddenDirCheck->isChecked());
		QCOMPARE(pDlg->m_pSrcRootRequester->url(), box.root());

		answerMessageBox(&context, QMessageBox::Yes, &sText);
		pDlg->m_pCreateButton->click();
		QVERIFY(!pDlg->isVisible());
	});
	box.action("project_new")->trigger();
	QVERIFY(box.waitBuilt());
	QVERIFY(box.m_pWindow->windowTitle().startsWith(QLatin1String("sample")));
	QCOMPARE(box.storedFiles(), box.paths(s_slSources));
	QCOMPARE(readFile(sProjFile), sStored);
	QVERIFY(box.closeProject());

	// A named directory: No, then another name
	const QString sNamed = QDir(dirParent.path()).canonicalPath() +
		QStringLiteral("/sample2");
	QVERIFY(QDir().mkdir(sNamed));
	QVERIFY(QFile::copy(sProjFile, sNamed + QStringLiteral("/cscope.proj")));
	onDialog<NewProjectDlg>(&context, [&](NewProjectDlg* pDlg) {
		pDlg->m_pNameEdit->setText(QStringLiteral("sample2"));
		pDlg->m_pPathRequester->setUrl(dirParent.path());
		pDlg->m_pSrcRootRequester->setUrl(box.root());
		answerMessageBox(&context, QMessageBox::No, &sText);
		pDlg->m_pCreateButton->click();
		QCOMPARE(sText.simplified(), sQuestion.arg(sNamed));
		QVERIFY(pDlg->isVisible());

		// The project directory as the path
		pDlg->m_pPathRequester->setUrl(sNamed);
		pDlg->m_pNameEdit->setText(QStringLiteral("other"));
		sText.clear();
		answerMessageBox(&context, QMessageBox::No, &sText);
		pDlg->m_pCreateButton->click();
		QCOMPARE(sText.simplified(), sQuestion.arg(sNamed));
		QVERIFY(pDlg->isVisible());
		QVERIFY(!QFile::exists(sNamed + QStringLiteral("/other")));

		pDlg->m_pPathRequester->setUrl(dirParent.path());
		pDlg->m_pNameEdit->setText(QStringLiteral("sample3"));
		pDlg->m_pCreateButton->click();
	});
	onDialog<ProjectFilesDlg>(&context, [](ProjectFilesDlg* pDlg) {
		pDlg->m_pCancelButton->click();
	});
	box.action("project_new")->trigger();
	QVERIFY(box.m_pWindow->windowTitle().startsWith(QLatin1String("sample3")));

	// The file types are stored once
	KConfig conf(dirParent.filePath(QStringLiteral("sample3/cscope.proj")),
		KConfig::SimpleConfig);
	QCOMPARE(conf.group(QStringLiteral("Project")).readEntry("FileTypes",
		QString()), QStringLiteral("*.c *.h"));
}

/**
 * New Project for a directory with a project that cannot be opened: Cancel
 * returns to the dialogue, Repair keeps the settings in the file, and
 * Re-create takes those of the dialogue. The file list and a copy of the old
 * file stay.
 */
void TestApplication::createBrokenProject()
{
	const QByteArray baBroken("Version=1\n\n[Project]\nName=old\nTabWidth=3\n");
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	const QString sProjFile = box.projDir() + QStringLiteral("/cscope.proj");
	const QString sList = box.projDir() + QStringLiteral("/cscope.files");
	const QString sListed = readFile(sList);
	const auto breakProject = [&]() {
		QFile file(sProjFile);
		return file.open(QIODevice::WriteOnly | QIODevice::Truncate) &&
			file.write(baBroken) == baBroken.size();
	};
	const auto answer = [&](const QString& sButton) {
		onDialog<QMessageBox>(&context, [sButton](QMessageBox* pBox) {
			for (QAbstractButton* pButton : pBox->buttons()) {
				if (pButton->text().remove('&') == sButton) {
					pButton->click();
					return;
				}
			}
			QTest::qFail(qPrintable(QStringLiteral("no button %1 in: %2").arg(
				sButton, pBox->text())), __FILE__, __LINE__);
			pBox->reject();
		});
	};
	const auto fill = [&](NewProjectDlg* pDlg) {
		pDlg->m_pNameEdit->setText(QStringLiteral("fresh"));
		pDlg->m_pHiddenDirCheck->setChecked(true);
		pDlg->m_pSrcRootRequester->setUrl(box.root());
	};

	// Cancel changes nothing; then Repair
	QVERIFY(breakProject());
	onDialog<NewProjectDlg>(&context, [&](NewProjectDlg* pDlg) {
		fill(pDlg);
		answer(QStringLiteral("Cancel"));
		pDlg->m_pCreateButton->click();
		QVERIFY(pDlg->isVisible());
		QCOMPARE(pDlg->m_pNameEdit->text(), QStringLiteral("fresh"));
		QCOMPARE(readFile(sProjFile), QString::fromLatin1(baBroken));

		answer(QStringLiteral("Repair"));
		pDlg->m_pCreateButton->click();
	});
	box.action("project_new")->trigger();
	QVERIFY(box.waitBuilt());
	QVERIFY(box.m_pWindow->windowTitle().startsWith(QLatin1String("old")));
	QCOMPARE(readFile(sList), sListed);
	QCOMPARE(readFile(sProjFile + QStringLiteral(".bak")),
		QString::fromLatin1(baBroken));
	QVERIFY(box.closeProject());
	QVERIFY(readFile(sProjFile).contains(QLatin1String("TabWidth=3\n")));

	// Re-create
	QVERIFY(breakProject());
	onDialog<NewProjectDlg>(&context, [&](NewProjectDlg* pDlg) {
		fill(pDlg);
		answer(QStringLiteral("Re-create"));
		pDlg->m_pCreateButton->click();
	});
	box.action("project_new")->trigger();
	QVERIFY(box.m_pWindow->windowTitle().startsWith(QLatin1String("fresh")));
	QCOMPARE(box.listedFiles().size(), s_slSources.size());
	QCOMPARE(readFile(sList), sListed);
	QVERIFY(readFile(sProjFile).contains(QLatin1String("TabWidth=0\n")));
	QCOMPARE(readFile(sProjFile + QStringLiteral(".bak2")),
		QString::fromLatin1(baBroken));
}

/**
 * Removing and adding files of an open project, with Cancel and OK.
 */
void TestApplication::projectFilesDialog()
{
	Sandbox box;
	QObject context;
	QString sText;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	const QStringList slListed = box.listedFiles();
	QStringList slRest = s_slSources;
	slRest.removeAll(QStringLiteral("src/util/broken.c"));

	const auto removeBroken = [&](ProjectFilesDlg* pDlg) {
		pDlg->m_pFileList->findItems(box.path("src/util/broken.c"),
			Qt::MatchExactly).value(0)->setSelected(true);
		answerMessageBox(&context, QMessageBox::Yes, &sText);
		pDlg->m_pRemSelButton->click();
		QCOMPARE(sText, QStringLiteral("Are you sure you want to remove the "
			"selected files from the project?"));
		QCOMPARE(shownFiles(pDlg), box.paths(slRest));
	};

	// Cancel changes nothing
	onDialog<ProjectFilesDlg>(&context, [&](ProjectFilesDlg* pDlg) {
		QCOMPARE(shownFiles(pDlg), box.paths(s_slSources));
		removeBroken(pDlg);
		pDlg->m_pCancelButton->click();
	});
	box.action("project_add_rem_files")->trigger();
	QCOMPARE(box.storedFiles(), box.paths(s_slSources));
	QCOMPARE(box.listedFiles(), slListed);

	// OK stores the list and rebuilds the database
	onDialog<ProjectFilesDlg>(&context, [&](ProjectFilesDlg* pDlg) {
		removeBroken(pDlg);
		pDlg->m_pOKButton->click();
	});
	box.action("project_add_rem_files")->trigger();
	QVERIFY(box.waitBuilt());
	QCOMPARE(box.storedFiles(), box.paths(slRest));
	QStringList slListedRest = slListed;
	slListedRest.removeAll(QStringLiteral("src/util/broken.c"));
	QCOMPARE(slListedRest.size(), 7);
	QCOMPARE(box.listedFiles(), slListedRest);

	// Directory removes and adds without sub-directories, Tree with them
	const QStringList slHeaders = s_slSources.mid(0, 3);
	onDialog<ProjectFilesDlg>(&context, [&](ProjectFilesDlg* pDlg) {
		chooseFile(&context, box.path("src"));
		answerMessageBox(&context, QMessageBox::No, &sText);
		pDlg->m_pRemDirButton->click();
		QCOMPARE(sText, QStringLiteral("Are you sure you want to remove the "
			"selected directory from the project?"));
		QCOMPARE(shownFiles(pDlg), box.paths(slRest));

		chooseFile(&context, box.path("src"));
		answerMessageBox(&context, QMessageBox::Yes, &sText);
		pDlg->m_pRemDirButton->click();
		QCOMPARE(shownFiles(pDlg), box.paths(slHeaders + QStringList{
			"src/util/log.c", "src/util/strutil.c"}));

		chooseFile(&context, box.path("src"));
		answerMessageBox(&context, QMessageBox::Yes, &sText);
		pDlg->m_pRemTreeButton->click();
		QCOMPARE(sText, QStringLiteral("Are you sure you want to remove all "
			"files in the selected tree from the project?"));
		QCOMPARE(shownFiles(pDlg), box.paths(slHeaders));

		chooseFile(&context, box.path("src"));
		answerMessageBox(&context, QMessageBox::Yes, &sText);
		pDlg->m_pAddDirButton->click();
		QTRY_COMPARE(shownFiles(pDlg), box.paths(slHeaders + QStringList{
			"src/main.c", "src/shapes.c"}));
		QCOMPARE(sText, QStringLiteral(
			"Would you like to add 2 files to your project?"));

		// No sources directly in the root
		sText.clear();
		chooseFile(&context, box.root());
		answerMessageBox(&context, QMessageBox::Ok, &sText);
		pDlg->m_pAddDirButton->click();
		QTRY_COMPARE(sText, QStringLiteral("No files were found"));
		pDlg->m_pCancelButton->click();
	});
	box.action("project_add_rem_files")->trigger();
	QCOMPARE(box.storedFiles(), box.paths(slRest));
}

/**
 * Both questions of Update can be made larger, so that a long list of files can be
 * read. Esc answers No.
 */
void TestApplication::projectFilesQuestionSize()
{
	Sandbox box;
	QObject context;
	QStringList slTexts, slShown;
	QList<QSize> listBefore, listAfter;
	QVERIFY(box.create());
	const QString sBroken = box.path("src/util/broken.c");
	const QString sNew = box.path("src/new.c");
	QVERIFY(QFile::remove(sBroken));
	QVERIFY(createFile(sNew));
	QVERIFY(box.openWindow());
	closeFileCheck(&context);
	QVERIFY(box.openProject());

	onDialog<ProjectFilesDlg>(&context, [&](ProjectFilesDlg* pDlg) {
		// The questions are the next modal windows, after the search of Update
		QPointer<QDialog> pLast;
		QTimer* pTimer = new QTimer(pDlg);
		pTimer->start(10);
		connect(pTimer, &QTimer::timeout, pDlg, [&, pDlg, pTimer]() {
			FileQuestionDlg* pQuestion = qobject_cast<FileQuestionDlg*>(
				QApplication::activeModalWidget());
			if (pQuestion == nullptr || pQuestion == pLast)
				return;

			pLast = pQuestion;
			slTexts << pQuestion->m_pTextLabel->text();
			pQuestion->m_pDetailsButton->click();
			QCoreApplication::processEvents();
			listBefore << pQuestion->size();
			pQuestion->resize(listBefore.constLast() + QSize(200, 200));
			QCoreApplication::processEvents();
			listAfter << pQuestion->size();

			// The second question does not change the list either
			if (slTexts.size() == 1) {
				QTest::keyClick(pQuestion, Qt::Key_Escape);
				return;
			}
			pTimer->stop();
			pQuestion->reject();
		});
		pDlg->m_pUpdateButton->click();
		QTRY_VERIFY(!pTimer->isActive());
		slShown = shownFiles(pDlg);
		pDlg->m_pCancelButton->click();
	});
	box.action("project_add_rem_files")->trigger();

	QCOMPARE(slTexts.size(), 2);
	QVERIFY2(slTexts.at(0).startsWith(QLatin1String("1 file of the project does "
		"not exist")), qPrintable(slTexts.at(0)));
	QVERIFY2(slTexts.at(1).startsWith(QLatin1String("One new source file")),
		qPrintable(slTexts.at(1)));
	for (int i = 0; i < 2; i++)
		QCOMPARE(listAfter.at(i), listBefore.at(i) + QSize(200, 200));
	QVERIFY(slShown.contains(sBroken));
	QVERIFY(!slShown.contains(sNew));
}

/**
 * Update in the Project Files dialogue: the questions about missing and new
 * files, with No and Yes, and Cancel and OK of the dialogue.
 */
void TestApplication::projectFilesUpdate()
{
	Sandbox box;
	QObject context;
	QString sText, sDetails, sText2, sDetails2;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());

	// Nothing changed on the disk
	onDialog<ProjectFilesDlg>(&context, [&](ProjectFilesDlg* pDlg) {
		answerMessageBox(&context, QMessageBox::Ok, &sText);
		pDlg->m_pUpdateButton->click();
		QTRY_COMPARE(sText, QStringLiteral("The file list is up to date."));
		pDlg->m_pCancelButton->click();
	});
	box.action("project_add_rem_files")->trigger();

	// *.C is another type than *.c
	const QString sBroken = box.path("src/util/broken.c");
	const QString sNew = box.path("src/new.c");
	QVERIFY(QFile::remove(sBroken));
	QVERIFY(createFile(sNew));
	QVERIFY(createFile(box.path("src/upper.C")));
	QVERIFY(createFile(box.path("src/notes.txt")));
	QStringList slUpdated = box.paths(s_slSources);
	slUpdated.removeAll(sBroken);
	slUpdated << sNew;
	slUpdated.sort();

	// The second question follows the first one
	const auto update = [&](ProjectFilesDlg* pDlg,
		QMessageBox::StandardButton button) {
		sText2.clear();
		onDialog<FileQuestionDlg>(&context, [&, button](FileQuestionDlg* pBox) {
			sText = pBox->m_pTextLabel->text();
			sDetails = pBox->m_pFilesText->toPlainText();
			QVERIFY(pBox->m_pNoButton->isDefault());
			QVERIFY(!pBox->m_pYesButton->isDefault());
			answerFileQuestion(&context, button, &sText2, &sDetails2);
			(button == QMessageBox::Yes ? pBox->m_pYesButton :
				pBox->m_pNoButton)->click();
		});
		pDlg->m_pUpdateButton->click();
		QTRY_VERIFY(!sText2.isEmpty());
	};

	onDialog<ProjectFilesDlg>(&context, [&](ProjectFilesDlg* pDlg) {
		update(pDlg, QMessageBox::No);
		QCOMPARE(sText, QStringLiteral("1 file of the project does not exist "
			"any more. Would you like to remove it from the project?"));
		QCOMPARE(sDetails, sBroken);
		QCOMPARE(sText2, QStringLiteral("One new source file was found. Would "
			"you like to add it to the project?"));
		QCOMPARE(sDetails2, sNew);
		QCOMPARE(shownFiles(pDlg), box.paths(s_slSources));

		update(pDlg, QMessageBox::Yes);
		QCOMPARE(shownFiles(pDlg), slUpdated);
		pDlg->m_pCancelButton->click();
	});
	box.action("project_add_rem_files")->trigger();
	QCOMPARE(box.storedFiles(), box.paths(s_slSources));

	onDialog<ProjectFilesDlg>(&context, [&](ProjectFilesDlg* pDlg) {
		update(pDlg, QMessageBox::Yes);
		pDlg->m_pOKButton->click();
	});
	box.action("project_add_rem_files")->trigger();
	QVERIFY(box.waitBuilt());
	QCOMPARE(box.storedFiles(), slUpdated);
	QVERIFY(box.listedFiles().contains(QStringLiteral("src/new.c")));
	QVERIFY(!box.listedFiles().contains(QStringLiteral("src/util/broken.c")));
}

/**
 * No window opens if the file list is in step with the disk, also for a project
 * of KScope 1.6.2.
 */
void TestApplication::fileCheckNothing()
{
	Sandbox box;
	QObject context;
	QString sText;
	QStringList slFiles;
	int nCheckable = 0;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	{
		ModalGuard guard;
		box.m_pWindow->openProject(box.projDir());
		QCOMPARE(guard.m_slSeen, QStringList());
	}
	QVERIFY(box.waitBuilt());
	QVERIFY(!box.messages()->isVisible());
	QVERIFY(!box.missing()->isVisible());

	// The dialogue about the pages of 1.6.2 is another one
	QVERIFY(box.closeProject());
	QVERIFY(box.useSavedProject());
	closeLoadError(&context, &sText, &slFiles, &nCheckable);
	QVERIFY(box.openProject());
	QCOMPARE(slFiles.size(), 4);
	QVERIFY2(!box.messages()->isVisible(), qPrintable(box.messageText()));
	QVERIFY(!box.missing()->isVisible());
}

/**
 * New files and pages that cannot be loaded at the same time: the dialogues open
 * one after the other, and the database is built after both.
 */
void TestApplication::fileCheckBadPages()
{
	Sandbox box;
	QObject context;
	bool bFiles = false, bPages = false;
	QVERIFY(box.create());
	QVERIFY(box.useSavedProject());
	QVERIFY(createFile(box.path("src/new.c")));
	QVERIFY(box.openWindow());
	const auto built = [&box]() {
		return box.m_pWindow->findChild<ProgressDlg*>() != nullptr ||
			QFile::exists(box.projDir() + QStringLiteral("/cscope.out"));
	};

	onDialog<MissingFilesDlg>(&context, [&](MissingFilesDlg* pDlg) {
		// Nothing of the next steps happens while the dialogue is open
		QTest::qWait(200);
		QVERIFY(box.m_pWindow->findChild<LoadErrorDlg*>() == nullptr);
		QCOMPARE(box.editors()->count(), 0);
		QCOMPARE(box.listedFiles(), QStringList());
		QVERIFY(!built());
		bFiles = true;

		onDialog<LoadErrorDlg>(&context, [&](LoadErrorDlg* pErrorDlg) {
			QTest::qWait(200);
			QVERIFY(bFiles);
			QCOMPARE(box.editors()->count(), 2);
			QCOMPARE(box.listedFiles().size(), s_slSources.size());
			QVERIFY(!built());
			bPages = true;
			pErrorDlg->m_pCloseButton->click();
		});
		pDlg->m_pCloseButton->click();
	});
	box.m_pWindow->openProject(box.projDir());
	QVERIFY(bFiles);
	QVERIFY(bPages);
	QVERIFY(built());
	QVERIFY(box.waitBuilt());
	QVERIFY(!box.missing()->isVisible());
}

/**
 * New files: only those with a file type of the project are reported, and Add
 * New Files adds them. The window closes when nothing is left.
 */
void TestApplication::fileCheckNew()
{
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	const QString sNew = box.path("src/new.c");
	QStringList slExpected = box.paths(s_slSources) << sNew;
	slExpected.sort();
	QVERIFY(createFile(sNew));
	QVERIFY(createFile(box.path("src/upper.C")));
	QVERIFY(createFile(box.path("src/notes.txt")));
	QVERIFY(box.openWindow());

	onDialog<MissingFilesDlg>(&context, [&](MissingFilesDlg* pDlg) {
		QVERIFY(pDlg->isModal());
		QCOMPARE(pDlg->m_pFilesText->toPlainText(), QStringLiteral("One new "
			"source file in %1 is not in the project \"sample\":\nsrc/new.c")
			.arg(box.root()));
		QCOMPARE(fileButtons(pDlg), QStringLiteral("add"));
		pDlg->m_pAddButton->click();
		QVERIFY(!pDlg->isVisible());
		QCOMPARE(box.storedFiles(), slExpected);
	});
	QVERIFY(box.openProject());
	QCOMPARE(box.storedFiles(), slExpected);
	QVERIFY(box.listedFiles().contains(QStringLiteral("src/new.c")));
}

/**
 * Missing files: Remove Missing Files asks first, and keeps the options in the
 * file list.
 */
void TestApplication::fileCheckMissing()
{
	Sandbox box;
	QObject context;
	QString sText;
	QVERIFY(box.create());
	const QString sList = box.projDir() + QStringLiteral("/cscope.files");
	const QString sBroken = box.path("src/util/broken.c");
	const QString sStored = readFile(sList);
	{
		QFile file(sList);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write("-k\n" + sStored.toUtf8());
	}
	QVERIFY(QFile::remove(sBroken));
	QVERIFY(box.openWindow());

	onDialog<MissingFilesDlg>(&context, [&](MissingFilesDlg* pDlg) {
		QCOMPARE(pDlg->m_pFilesText->toPlainText(), QStringLiteral("One file of "
			"the project \"sample\" does not exist in %1:\nsrc/util/broken.c")
			.arg(box.root()));
		QCOMPARE(fileButtons(pDlg), QStringLiteral("remove"));

		onDialog<QMessageBox>(&context, [&sText](QMessageBox* pBox) {
			sText = pBox->text();
			QCOMPARE(pBox->defaultButton(), pBox->button(QMessageBox::No));
			pBox->button(QMessageBox::No)->click();
		});
		pDlg->m_pRemoveButton->click();
		QCOMPARE(sText, QStringLiteral("Would you like to remove the missing "
			"file from the project?"));
		QCOMPARE(readFile(sList), QStringLiteral("-k\n") + sStored);
		QVERIFY(pDlg->isVisible());
		QCOMPARE(fileButtons(pDlg), QStringLiteral("remove"));

		answerMessageBox(&context, QMessageBox::Yes, &sText);
		pDlg->m_pRemoveButton->click();
		QVERIFY(!pDlg->isVisible());
	});
	QVERIFY(box.openProject());
	QCOMPARE(readFile(sList), QStringLiteral("-k\n") +
		QString(sStored).remove(sBroken + '\n'));
	QCOMPARE(box.listedFiles().size(), s_slSources.size() - 1);
	QVERIFY(!box.listedFiles().contains(QStringLiteral("src/util/broken.c")));
	QVERIFY(!box.missing()->isVisible());

	// The problem is solved
	QVERIFY(box.closeProject());
	ModalGuard guard;
	QVERIFY(box.openProject());
	QCOMPARE(guard.m_slSeen, QStringList());
	QVERIFY2(!box.messages()->isVisible(), qPrintable(box.messageText()));
}

/**
 * Missing and new files: each button does its part, and one build follows.
 */
void TestApplication::fileCheckBoth()
{
	Sandbox box;
	QObject context;
	QString sText;
	QVERIFY(box.create());
	const QString sBroken = box.path("src/util/broken.c");
	const QString sNew = box.path("src/new.c");
	QVERIFY(QFile::remove(sBroken));
	QVERIFY(createFile(sNew));
	QVERIFY(box.openWindow());

	QSignalSpy spy(box.m_pWindow->statusBar(), &QStatusBar::messageChanged);
	const auto started = [&box]() {
		return box.m_pWindow->findChild<ProgressDlg*>() != nullptr ||
			QFile::exists(box.projDir() + QStringLiteral("/cscope.out"));
	};
	onDialog<MissingFilesDlg>(&context, [&](MissingFilesDlg* pDlg) {
		QCOMPARE(fileButtons(pDlg), QStringLiteral("remove add"));
		QCOMPARE(pDlg->m_pFilesText->toPlainText(), QStringLiteral("One file of "
			"the project \"sample\" does not exist in %1:\nsrc/util/broken.c\n\n"
			"One new source file in %1 is not in the project \"sample\":\n"
			"src/new.c").arg(box.root()));

		pDlg->m_pAddButton->click();
		QVERIFY(pDlg->isVisible());
		QCOMPARE(fileButtons(pDlg), QStringLiteral("remove"));
		QVERIFY(!pDlg->m_pFilesText->toPlainText().contains(
			QLatin1String("new.c")));
		QVERIFY(box.storedFiles().contains(sNew));
		QVERIFY(box.storedFiles().contains(sBroken));
		QTest::qWait(200);
		QVERIFY(!started());

		answerMessageBox(&context, QMessageBox::Yes, &sText);
		pDlg->m_pRemoveButton->click();
		QVERIFY(!pDlg->isVisible());
		QVERIFY(!box.storedFiles().contains(sBroken));
		QVERIFY(!started());
	});
	box.m_pWindow->openProject(box.projDir());
	QVERIFY(started());
	QVERIFY(box.waitBuilt());
	QVERIFY(!box.missing()->isVisible());

	// A second build would report in the status bar
	QTest::qWait(300);
	for (const QList<QVariant>& args : std::as_const(spy)) {
		const QString sMsg = args.at(0).toString();
		QVERIFY2(!sMsg.startsWith(QLatin1String("Rebuilding")),
			qPrintable(sMsg));
	}
}

/**
 * A missing file that is back is not removed.
 */
void TestApplication::fileCheckBack()
{
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	const QString sBroken = box.path("src/util/broken.c");
	QVERIFY(QFile::remove(sBroken));
	QVERIFY(box.openWindow());

	onDialog<MissingFilesDlg>(&context, [&](MissingFilesDlg* pDlg) {
		QVERIFY(createFile(sBroken));
		pDlg->m_pRemoveButton->click();
		QCOMPARE(box.m_pWindow->statusBar()->currentMessage(),
			QStringLiteral("The missing files exist again"));
		QVERIFY(!pDlg->isVisible());
	});
	QVERIFY(box.openProject());
	QCOMPARE(box.storedFiles(), box.paths(s_slSources));
	QVERIFY(!box.missing()->isVisible());
}

/**
 * If no file of the project is found, the question has a warning.
 */
void TestApplication::fileCheckAllGone()
{
	Sandbox box;
	QObject context;
	QString sText;
	QVERIFY(box.create());
	QVERIFY(box.setProjectEntry("AutoRebuildTime", QStringLiteral("-1")));
	for (const char* szDir : {"include", "src"}) {
		QVERIFY(QDir().rename(box.path(QLatin1String(szDir)),
			box.root() + '-' + QLatin1String(szDir)));
	}
	QVERIFY(box.openWindow());

	onDialog<MissingFilesDlg>(&context, [&](MissingFilesDlg* pDlg) {
		QCOMPARE(fileButtons(pDlg), QStringLiteral("remove"));
		QVERIFY(pDlg->m_pFilesText->toPlainText().startsWith(QStringLiteral(
			"8 files of the project \"sample\" do not exist in %1:")
			.arg(box.root())));

		onDialog<QMessageBox>(&context, [&sText](QMessageBox* pBox) {
			sText = pBox->text();
			QCOMPARE(pBox->defaultButton(), pBox->button(QMessageBox::No));
			pBox->button(QMessageBox::No)->click();
		});
		pDlg->m_pRemoveButton->click();
		pDlg->m_pCloseButton->click();
	});
	box.m_pWindow->openProject(box.projDir());
	QCOMPARE(sText, QStringLiteral("Would you like to remove 8 missing files "
		"from the project?\nNone of the files of the project was found. Please "
		"check first that the disk with the files is available."));
	QCOMPARE(box.storedFiles(), box.paths(s_slSources));
}

/**
 * Without automatic rebuilding cscope does not run, also after a change, but the
 * files are checked. A missing file outside the source root is shown with its
 * absolute path.
 */
void TestApplication::fileCheckNoBuild()
{
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(box.setProjectEntry("AutoRebuildTime", QStringLiteral("-1")));
	QVERIFY(QFile::remove(box.path("src/util/broken.c")));
	QVERIFY(createFile(box.path("src/new.c")));
	{
		QFile file(box.projDir() + QStringLiteral("/cscope.files"));
		QVERIFY(file.open(QIODevice::Append));
		file.write("/nowhere/gone.c\n");
	}
	QVERIFY(box.openWindow());

	onDialog<MissingFilesDlg>(&context, [&](MissingFilesDlg* pDlg) {
		pDlg->m_pAddButton->click();
		QCOMPARE(pDlg->m_pFilesText->toPlainText(), QStringLiteral("2 files of "
			"the project \"sample\" do not exist in %1:\nsrc/util/broken.c\n"
			"/nowhere/gone.c").arg(box.root()));
		QCOMPARE(fileButtons(pDlg), QStringLiteral("remove"));
		pDlg->m_pCloseButton->click();
	});
	box.m_pWindow->openProject(box.projDir());
	QVERIFY(box.storedFiles().contains(box.path("src/new.c")));
	QTest::qWait(300);
	QVERIFY(box.m_pWindow->findChild<ProgressDlg*>() == nullptr);
	QVERIFY(!QFile::exists(box.projDir() + QStringLiteral("/cscope.out")));
	QVERIFY(!box.missing()->isVisible());
}

/**
 * New files are not searched in a source root that contains the home directory.
 */
void TestApplication::fileCheckHome()
{
	Sandbox box;
	QObject context;
	QString sText, sButtons;
	QVERIFY(box.create());
	QVERIFY(QFile::remove(box.path("src/util/broken.c")));
	QVERIFY(createFile(box.path("src/new.c")));

	const QByteArray oldHome = qgetenv("HOME");
	const auto restore = qScopeGuard([&oldHome]() { qputenv("HOME", oldHome); });
	qputenv("HOME", QFile::encodeName(box.path("src")));

	QVERIFY(box.openWindow());
	closeFileCheck(&context, &sText, &sButtons);
	QVERIFY(box.openProject());
	QCOMPARE(sButtons, QStringLiteral("remove"));
	QVERIFY(sText.contains(QLatin1String("broken.c")));
	QVERIFY(!sText.contains(QLatin1String("new.c")));
}

/**
 * A file list that cannot be written gives a message, and the user can try
 * again.
 */
void TestApplication::fileCheckFails()
{
	Sandbox box;
	QObject context;
	QString sText;
	QVERIFY(box.create());
	QVERIFY(createFile(box.path("src/new.c")));
	QVERIFY(box.openWindow());

	const QString sList = box.projDir() + QStringLiteral("/cscope.files");
	const QString sSaved = sList + QStringLiteral(".saved");
	onDialog<MissingFilesDlg>(&context, [&](MissingFilesDlg* pDlg) {
		// A directory, so that it fails for root
		QVERIFY(QFile::rename(sList, sSaved));
		QVERIFY(QDir().mkdir(sList));
		answerMessageBox(&context, QMessageBox::Ok, &sText);
		pDlg->m_pAddButton->click();
		QCOMPARE(sText, QStringLiteral("Failed to write the file list."));
		QVERIFY(pDlg->isVisible());
		QCOMPARE(fileButtons(pDlg), QStringLiteral("add"));

		QVERIFY(QDir().rmdir(sList));
		QVERIFY(QFile::rename(sSaved, sList));
		pDlg->m_pAddButton->click();
		QVERIFY(!pDlg->isVisible());
	});
	QVERIFY(box.openProject());
	QVERIFY(box.storedFiles().contains(box.path("src/new.c")));
}

/**
 * Cancel in the progress window drops the results of the check; the session and
 * the build follow.
 */
void TestApplication::fileCheckCancelled()
{
	Sandbox box;
	QObject context;
	bool bShown = false;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.openAt("src/main.c", 11, 1));
	QVERIFY(box.closeProject());
	QVERIFY(createFile(box.path("src/new.c")));

	// Hold the thread at its first message, so that the window appears on a fast
	// disk, too
	while (s_semScanner.tryAcquire()) {
	}
	s_oldHandler = qInstallMessageHandler(holdScanner);
	QLoggingCategory::setFilterRules(
		QStringLiteral("kscope.project.scan.debug=true"));
	const auto restore = qScopeGuard([]() {
		s_semScanner.release(10000);
		qInstallMessageHandler(s_oldHandler);
		QLoggingCategory::setFilterRules(QString());
	});

	onDialog<ScanProgressDlg>(&context, [&](ScanProgressDlg* pDlg) {
		bShown = true;
		QVERIFY(pDlg->isModal());
		QCOMPARE(pDlg->m_pText->text(),
			QStringLiteral("Looking for missing and new files..."));
		QCOMPARE(box.editors()->count(), 0);
		pDlg->m_pCancelButton->click();
		s_semScanner.release(10000);
		QTRY_VERIFY(!pDlg->isVisible());

		// No other window follows
		QVERIFY(box.m_pWindow->findChildren<MissingFilesDlg*>().size() == 1);
	});
	QVERIFY(box.openProject());
	QVERIFY(bShown);
	QCOMPARE(box.editors()->count(), 1);
	QCOMPARE(box.storedFiles(), box.paths(s_slSources));
	QVERIFY(!box.missing()->isVisible());
}

/**
 * The end of a desktop session can close the project before its session was
 * restored. The saved session must stay.
 */
void TestApplication::fileCheckSessionKept()
{
	const QString sPage = QStringLiteral("Definition_of_log_msg1");
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.openAt("src/main.c", 11, 1));
	box.editors()->getCurrentPage()->getDocument()->addMark(17,
		KTextEditor::Document::markType01);
	QVERIFY(box.query(CscopeTool::Definition, QStringLiteral("log_msg")));
	box.queries()->slotLockCurrent(true);
	QVERIFY(box.closeProject());

	const QString sProjFile = box.projDir() + QStringLiteral("/cscope.proj");
	const QString sSession = readFile(sProjFile);
	const QString sSavedPage = readFile(box.projDir() + '/' + sPage);
	const QStringList slOpen = box.session().readEntry("OpenFiles",
		QStringList());
	QVERIFY(!slOpen.isEmpty());
	QCOMPARE(box.session().readEntry("Bookmarks", QStringList()).size(), 1);
	QCOMPARE(box.session().readEntry("QueryFiles", QStringList()),
		QStringList{sPage});
	QVERIFY(!sSavedPage.isEmpty());
	QVERIFY(createFile(box.path("src/new.c")));

	// close() would also delete the window, which still opens the project
	onDialog<MissingFilesDlg>(&context, [&](MissingFilesDlg* pDlg) {
		QCloseEvent event;
		QApplication::sendEvent(box.m_pWindow, &event);
		QVERIFY(event.isAccepted());
		QVERIFY(!box.action("project_close")->isEnabled());

		// The buttons have no project to change
		pDlg->m_pAddButton->click();
		pDlg->m_pCloseButton->click();
	});
	box.m_pWindow->openProject(box.projDir());
	QVERIFY(!box.action("project_close")->isEnabled());
	QCOMPARE(box.editors()->count(), 0);
	QCOMPARE(readFile(sProjFile), sSession);
	QCOMPARE(readFile(box.projDir() + '/' + sPage), sSavedPage);
	QCOMPARE(box.storedFiles(), box.paths(s_slSources));

	// The next opening restores the session, and closing stores it again
	closeFileCheck(&context);
	QVERIFY(box.openProject());
	QCOMPARE(box.editors()->count(), slOpen.size());
	QCOMPARE(box.bookmarks().size(), 1);
	QVERIFY(box.findTab(QStringLiteral("Definition of log_msg")) >= 0);
	box.action("window_close_all")->trigger();
	QCOMPARE(box.editors()->count(), 0);
	QVERIFY(box.closeProject());
	QCOMPARE(box.session().readEntry("QueryFiles", QStringList()),
		QStringList{sPage});
}

/**
 * Missing files that stay in the project: the window with the messages of cscope
 * about them opens after each build, also after the user has closed it.
 */
void TestApplication::fileCheckLeft()
{
	Sandbox box;
	QObject context;
	QString sText;
	QVERIFY(box.create());
	QVERIFY(box.setProjectEntry("AutoRebuildTime", QStringLiteral("0")));
	QVERIFY(QFile::remove(box.path("src/util/broken.c")));
	QVERIFY(box.openWindow());
	closeFileCheck(&context, &sText);
	QVERIFY(box.openProject());

	const auto shown = [&]() {
		return box.missing()->isVisible() && fileButtons(box.missing()) ==
			QLatin1String("remove") &&
			box.missing()->m_pFilesText->toPlainText() == sText;
	};
	QVERIFY(shown());
	QVERIFY(!box.missing()->isModal());
	QVERIFY(box.missing()->testAttribute(Qt::WA_ShowWithoutActivating));
	QCOMPARE(box.missing()->windowTitle(),
		QStringLiteral("Missing Files Found"));
	QVERIFY2(!box.messages()->isVisible(), qPrintable(box.messageText()));

	// Rebuild Database
	box.missing()->m_pCloseButton->click();
	QVERIFY(!box.missing()->isVisible());
	box.action("cscope_rebuild")->trigger();
	QVERIFY(box.waitBuilt());
	QVERIFY(shown());

	// A saved file
	box.missing()->m_pCloseButton->click();
	QVERIFY(box.openAt("src/main.c", 11, 1));
	box.m_pWindow->statusBar()->clearMessage();
	EditorPage* pPage = box.editors()->getCurrentPage();
	pPage->getDocument()->insertLine(0, QString());
	pPage->save();
	QVERIFY(box.waitBuilt());
	QVERIFY(shown());

	// The database is built again before the last build has ended
	box.action("cscope_rebuild")->trigger();
	box.action("cscope_rebuild")->trigger();
	QVERIFY(box.waitBuilt());
	QTRY_VERIFY(shown());
	QTest::qWait(200);
	QVERIFY(shown());
}

/**
 * A file that is deleted while the project is open: the window opens after the next
 * build, and Remove Missing Files solves the problem.
 */
void TestApplication::cscopeMissing()
{
	Sandbox box;
	QObject context;
	QString sText;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(!box.missing()->isVisible());

	const QString sBroken = box.path("src/util/broken.c");
	const auto rebuild = [&box]() {
		box.action("cscope_rebuild")->trigger();
		return box.waitBuilt();
	};
	QVERIFY(QFile::remove(sBroken));
	QVERIFY(rebuild());
	QVERIFY(box.missing()->isVisible());
	QCOMPARE(box.missing()->m_pFilesText->toPlainText(), QStringLiteral("One "
		"file of the project \"sample\" does not exist in %1:\n"
		"src/util/broken.c").arg(box.root()));
	QVERIFY2(!box.messages()->isVisible(), qPrintable(box.messageText()));

	// The file is back
	QVERIFY(createFile(sBroken));
	box.missing()->m_pRemoveButton->click();
	QCOMPARE(box.m_pWindow->statusBar()->currentMessage(),
		QStringLiteral("The missing files exist again"));
	QVERIFY(!box.missing()->isVisible());
	QCOMPARE(box.storedFiles(), box.paths(s_slSources));

	QVERIFY(QFile::remove(sBroken));
	QVERIFY(rebuild());
	QVERIFY(box.missing()->isVisible());
	answerMessageBox(&context, QMessageBox::Yes, &sText);
	box.missing()->m_pRemoveButton->click();
	QCOMPARE(sText, QStringLiteral("Would you like to remove the missing file "
		"from the project?"));
	QVERIFY(!box.missing()->isVisible());
	QVERIFY(!box.storedFiles().contains(sBroken));
	QVERIFY(!box.listedFiles().contains(QStringLiteral("src/util/broken.c")));

	// The build that follows finds all files
	QVERIFY(box.waitBuilt());
	QVERIFY(!box.missing()->isVisible());
	QVERIFY(rebuild());
	QVERIFY(!box.missing()->isVisible());
}

/**
 * Cscope "cannot find" a file that it cannot read. This is a message like others,
 * since the file must not be removed from the project.
 */
void TestApplication::cscopeUnreadable()
{
	Sandbox box;
	QVERIFY(box.create());
	const QString sBroken = box.path("src/util/broken.c");
	QVERIFY(QFile::setPermissions(sBroken, QFileDevice::Permissions()));
	if (QFile(sBroken).open(QIODevice::ReadOnly))
		QSKIP("permissions do not apply to this user");

	// While the project opens
	QVERIFY(box.openWindow());
	{
		ModalGuard guard;
		box.m_pWindow->openProject(box.projDir());
		QVERIFY(!guard.m_slSeen.contains(QLatin1String("MissingFilesDlg")));
	}
	QVERIFY(box.waitBuilt());
	const QString sMsg = QStringLiteral("cscope: cannot find file ") + sBroken;
	QVERIFY(box.messages()->isVisible());
	QCOMPARE(box.messageText(), sMsg);
	QVERIFY(!box.missing()->isVisible());

	// The next build replaces the message
	box.messages()->m_pCloseButton->click();
	QVERIFY(!box.messages()->isVisible());
	box.action("cscope_rebuild")->trigger();
	QVERIFY(box.waitBuilt());
	QVERIFY(box.messages()->isVisible());
	QCOMPARE(box.messageText(), sMsg);

	QVERIFY(QFile::setPermissions(sBroken, QFile::ReadOwner | QFile::WriteOwner));
	box.action("cscope_rebuild")->trigger();
	QVERIFY(box.waitBuilt());
	QVERIFY2(!box.messages()->isVisible(), qPrintable(box.messageText()));
	QCOMPARE(box.messageText(), QString());
}

/**
 * Missing files that are removed from the list in another way vanish from the
 * window.
 */
void TestApplication::fileCheckChanged()
{
	Sandbox box;
	QObject context;
	QString sText, sDetails;
	QVERIFY(box.create());
	QVERIFY(box.setProjectEntry("AutoRebuildTime", QStringLiteral("-1")));
	const QString sBroken = box.path("src/util/broken.c");
	const QString sString = box.path("src/util/strutil.c");
	QVERIFY(box.openWindow());
	box.m_pWindow->openProject(box.projDir());
	QVERIFY(QFile::remove(sBroken));
	QVERIFY(QFile::remove(sString));
	box.action("cscope_rebuild")->trigger();
	QVERIFY(box.waitBuilt());
	QVERIFY(box.missing()->isVisible());
	QVERIFY(box.missing()->m_pFilesText->toPlainText().endsWith(
		QLatin1String(":\nsrc/util/broken.c\nsrc/util/strutil.c")));

	// One of them
	const QString sList = box.projDir() + QStringLiteral("/cscope.files");
	const QString sStored = readFile(sList);
	{
		QFile file(sList);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(QString(sStored).remove(sBroken + '\n').toUtf8());
	}
	QVERIFY(QMetaObject::invokeMethod(box.m_pWindow, "slotProjectFilesChanged"));
	QVERIFY(box.missing()->isVisible());
	QVERIFY(box.missing()->m_pFilesText->toPlainText().endsWith(
		QLatin1String(":\nsrc/util/strutil.c")));

	// The other one, in the Project Files dialogue
	onDialog<ProjectFilesDlg>(&context, [&](ProjectFilesDlg* pDlg) {
		answerFileQuestion(&context, QMessageBox::Yes, &sText, &sDetails);
		pDlg->m_pUpdateButton->click();
		QTRY_COMPARE(sDetails, sString);
		pDlg->m_pOKButton->click();
	});
	box.action("project_add_rem_files")->trigger();
	QVERIFY(!box.storedFiles().contains(sString));
	QVERIFY(!box.missing()->isVisible());
}

/**
 * The windows with the results of cscope close and are emptied with the project,
 * and if its source root changes. Other properties do not matter.
 */
void TestApplication::fileCheckProperties()
{
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(QFile::remove(box.path("src/util/broken.c")));
	QVERIFY(box.openWindow());

	const auto visible = [&box]() {
		return box.missing()->isVisible() && box.messages()->isVisible();
	};
	const auto cleared = [&box]() {
		return !box.missing()->isVisible() && !box.messages()->isVisible() &&
			box.missing()->m_pFilesText->toPlainText().isEmpty() &&
			box.messageText().isEmpty();
	};

	closeFileCheck(&context);
	QVERIFY(box.openProject());
	box.messages()->addText(QStringLiteral("a message"));
	QVERIFY(visible());
	onDialog<NewProjectDlg>(&context, [](NewProjectDlg* pDlg) {
		pDlg->m_pAutoRebuildSpin->setValue(5);
		pDlg->m_pCreateButton->click();
	});
	box.action("project_properties")->trigger();
	QVERIFY(visible());

	QVERIFY(box.closeProject());
	QVERIFY(cleared());

	closeFileCheck(&context);
	QVERIFY(box.openProject());
	box.messages()->addText(QStringLiteral("a message"));
	QVERIFY(visible());
	onDialog<NewProjectDlg>(&context, [&](NewProjectDlg* pDlg) {
		pDlg->m_pSrcRootRequester->setUrl(box.path("include"));
		pDlg->m_pCreateButton->click();
	});
	box.action("project_properties")->trigger();
	QVERIFY(cleared());
	QCOMPARE(box.storedFiles(), box.paths(s_slSources));
}

/**
 * Closing a project empties the window and disables the project actions.
 */
void TestApplication::closeProjectActions()
{
	const QList<const char*> listProject = {"project_add_rem_files",
		"project_properties", "project_make", "project_remake",
		"project_close", "cscope_rebuild", "cscope_references",
		"cscope_definition", "cscope_called", "cscope_calling", "cscope_text",
		"cscope_pattern", "cscope_file", "cscope_including",
		"cscope_quick_def", "cscope_call_tree", "class_members", "class_owner",
		"class_parents", "class_children", "class_tree",
		"file_open_file_from_list",
		"go_prev_result", "go_next_result", "query_new", "query_refresh",
		"query_toggle_locked", "query_filter", "query_show_all", "query_close"};
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	for (const char* szName : listProject)
		QVERIFY2(box.action(szName)->isEnabled(), szName);

	emit box.m_pWindow->findChild<FileList*>()->fileRequested(
		box.path(QStringLiteral("src/main.c")), 0);
	QTRY_COMPARE(box.editors()->count(), 1);
	QPointer<CallTreeDlg> pGraph = box.m_pWindow->findChild<CallTreeManager*>()
		->addDialog();
	pGraph->setRoot(QStringLiteral("run_app"));
	pGraph->show();

	QVERIFY(box.closeProject());
	QCOMPARE(box.editors()->count(), 0);
	QCOMPARE(box.queryTabs()->count(), 0);
	QTRY_VERIFY(pGraph == nullptr || !pGraph->isVisible());
	QVERIFY(box.listedFiles().isEmpty());
	QVERIFY2(!box.m_pWindow->windowTitle().contains(QLatin1String("sample")),
		qPrintable(box.m_pWindow->windowTitle()));
	QCOMPARE(box.session().readEntry("LastOpenFile", QString()),
		box.path("src/main.c"));
	for (const char* szName : listProject)
		QVERIFY2(!box.action(szName)->isEnabled(), szName);
	for (const char* szName : {"project_new", "project_open",
		"project_cscope_out"}) {
		QVERIFY2(box.action(szName)->isEnabled(), szName);
	}
}

/**
 * The Open Project dialogue: recent projects with the last one first, a single
 * and a double click, picking cscope.proj, and Remove, which is kept after
 * Cancel and a restart.
 */
void TestApplication::openProjectDialog()
{
	Sandbox box, box2;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(box2.create());
	QVERIFY(box.openWindow());

	const auto recent = [](const OpenProjectDlg* pDlg) {
		QStringList slPaths;
		for (int i = 0; i < pDlg->m_pRecentList->count(); i++)
			slPaths << pDlg->m_pRecentList->item(i)->text();
		return slPaths;
	};

	// The first project is opened again: it moves to the top
	for (const QString& sDir : {box.projDir(), box2.projDir(), box.projDir()}) {
		box.m_pWindow->openProject(sDir);
		QTRY_VERIFY(box.m_pWindow->findChild<ProgressDlg*>() == nullptr);
	}
	QVERIFY(box.closeProject());

	onDialog<OpenProjectDlg>(&context, [&](OpenProjectDlg* pDlg) {
		QCOMPARE(pDlg->windowTitle(), QStringLiteral("Open Project"));
		const QStringList slRecent = recent(pDlg);
		QCOMPARE(slRecent.mid(0, 2), (QStringList{box.projDir(),
			box2.projDir()}));
		QCOMPARE(slRecent.count(box.projDir()), 1);

		// Pick a project file
		QCOMPARE(pDlg->m_pProjPathRequester->filter(),
			QStringLiteral("cscope.proj"));
		QString sStart;
		chooseFile(&context, box2.projDir() + QStringLiteral("/cscope.proj"),
			&sStart);
		pDlg->m_pProjPathRequester->findChild<QToolButton*>()->click();
		QCOMPARE(pDlg->getPath(), box2.projDir());

		// One click copies the path, a double click opens the project
		const QPoint pt = pDlg->m_pRecentList->visualItemRect(
			pDlg->m_pRecentList->item(0)).center();
		QTest::mouseClick(pDlg->m_pRecentList->viewport(), Qt::LeftButton, {},
			pt);
		QVERIFY(pDlg->isVisible());
		QCOMPARE(pDlg->getPath(), box.projDir());
		QTest::mouseDClick(pDlg->m_pRecentList->viewport(), Qt::LeftButton, {},
			pt);
	});
	box.action("project_open")->trigger();
	QVERIFY(box.action("project_close")->isEnabled());
	QCOMPARE(box.listedFiles().size(), 8);

	onDialog<OpenProjectDlg>(&context, [&](OpenProjectDlg* pDlg) {
		pDlg->m_pRecentList->setCurrentRow(1);
		QCOMPARE(pDlg->m_pRecentList->currentItem()->text(), box2.projDir());
		pDlg->m_pRemoveButton->click();
		pDlg->m_pCancelButton->click();
	});
	box.action("project_open")->trigger();
	QVERIFY(box.action("project_close")->isEnabled());

	// Closing the window writes the configuration, a new one reads it
	QVERIFY(box.m_pWindow->close());
	KConfig conf(m_dirHome.filePath(QStringLiteral("XDG_CONFIG_HOME/kscope2rc")),
		KConfig::SimpleConfig);
	const QString sStored = conf.group(QStringLiteral("Projects"))
		.readEntry("Recent", QString());
	QVERIFY2(sStored.startsWith(box.projDir()), qPrintable(sStored));
	QVERIFY(!sStored.contains(box2.projDir()));
	// close() deletes the window (Qt::WA_DeleteOnClose)
	QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
	box.m_pWindow = nullptr;
	QVERIFY(box.openWindow());
	onDialog<OpenProjectDlg>(&context, [&](OpenProjectDlg* pDlg) {
		QCOMPARE(recent(pDlg).value(0), box.projDir());
		QVERIFY(!recent(pDlg).contains(box2.projDir()));
		pDlg->m_pCancelButton->click();
	});
	box.action("project_open")->trigger();
}

/**
 * Project > Properties stores a new refresh time and shows it again, without a
 * rebuild.
 */
void TestApplication::projectProperties()
{
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());

	QSignalSpy spy(box.m_pWindow->statusBar(), &QStatusBar::messageChanged);
	onDialog<NewProjectDlg>(&context, [&](NewProjectDlg* pDlg) {
		QCOMPARE(pDlg->windowTitle(), QStringLiteral("Project Properties"));
		QCOMPARE(pDlg->m_pCreateButton->text(), QStringLiteral("OK"));
		QCOMPARE(pDlg->m_pNameEdit->text(), QStringLiteral("sample"));
		QVERIFY(!pDlg->m_pNameEdit->isEnabled());
		QVERIFY(!pDlg->m_pPathRequester->isEnabled());
		QCOMPARE(pDlg->m_pSrcRootRequester->url(), box.root());
		QCOMPARE(pDlg->m_pAutoRebuildSpin->value(), 10);
		pDlg->m_pAutoRebuildSpin->setValue(5);
		pDlg->m_pCreateButton->click();
	});
	box.action("project_properties")->trigger();
	QTest::qWait(300);
	QVERIFY(spy.isEmpty());

	onDialog<NewProjectDlg>(&context, [&](NewProjectDlg* pDlg) {
		QCOMPARE(pDlg->m_pAutoRebuildSpin->value(), 5);
		pDlg->m_pCancelButton->click();
	});
	box.action("project_properties")->trigger();

	QVERIFY(box.closeProject());
	KConfig conf(box.projDir() + QStringLiteral("/cscope.proj"),
		KConfig::SimpleConfig);
	QCOMPARE(conf.group(QStringLiteral("Project")).readEntry("AutoRebuildTime",
		QString()), QStringLiteral("5"));
}

/**
 * The cscope options of the project change the rebuilt database: -k, -c, -D
 * and -q with the messages of cscope.
 */
void TestApplication::databaseOptions()
{
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());

	const QString sDb = box.projDir() + QStringLiteral("/cscope.out");
	const auto header = [&sDb]() {
		QFile file(sDb);
		return file.open(QIODevice::ReadOnly) ? file.readLine() : QByteArray();
	};
	const auto rebuildWith = [&](QCheckBox* NewProjectDlg::* pCheck, bool bOn) {
		onDialog<NewProjectDlg>(&context, [pCheck, bOn](NewProjectDlg* pDlg) {
			(pDlg->*pCheck)->setChecked(bOn);
			pDlg->m_pCreateButton->click();
		});
		box.action("project_properties")->trigger();
		box.action("cscope_rebuild")->trigger();
		return box.waitBuilt();
	};
	const auto checkDefinition = [&box]() {
		return box.query(CscopeTool::Definition, QStringLiteral("log_msg"))
			&& box.records(box.currentView()) == QList<Record>{{"log_msg",
			"src/util/log.c", "7", box.sourceLine("src/util/log.c", 7)}};
	};

	// Kernel: system headers are ignored. EOF is defined in stdio.h itself; printf can
	// be in a directory for one architecture, where cscope does not look.
	if (QFile::exists(QStringLiteral("/usr/include/stdio.h"))) {
		QVERIFY(box.query(CscopeTool::Definition, QStringLiteral("EOF")));
		QVERIFY(box.currentView()->topLevelItem(0)->text(1).startsWith(
			QLatin1String("/usr/include/")));
	}
	QVERIFY(rebuildWith(&NewProjectDlg::m_pKernelCheck, true));
	QVERIFY(box.query(CscopeTool::Definition, QStringLiteral("EOF")));
	QCOMPARE(box.currentView()->topLevelItemCount(), 1);
	QCOMPARE(box.currentView()->topLevelItem(0)->text(0),
		QStringLiteral("No results"));
	QVERIFY(checkDefinition());

	// No compression
	QVERIFY(!header().contains(" -c"));
	QVERIFY(rebuildWith(&NewProjectDlg::m_pNoCompCheck, true));
	QVERIFY2(header().contains(" -c"), header().constData());
	QVERIFY(readFile(sDb).contains(QLatin1String("log_msg")));
	QVERIFY(checkDefinition());

	// Slow path definitions: no effect with a stock cscope
	QVERIFY(rebuildWith(&NewProjectDlg::m_pSlowPathCheck, true));
	QVERIFY(checkDefinition());

	// No inverted index: cscope removes the files and says so
	const QString sInverted = box.projDir() + QStringLiteral("/cscope.in.out");
	const QString sPostings = box.projDir() + QStringLiteral("/cscope.po.out");
	QVERIFY(QFile::exists(sInverted));
	QVERIFY(QFile::exists(sPostings));
	QVERIFY(rebuildWith(&NewProjectDlg::m_pInvCheck, false));
	QVERIFY(!QFile::exists(sInverted));
	QVERIFY(!QFile::exists(sPostings));
	auto* pMsg = box.m_pWindow->findChild<CscopeMsgDlg*>();
	QVERIFY(pMsg != nullptr);
	QTRY_VERIFY(pMsg->isVisible());
	QVERIFY(!pMsg->isModal());
	QCOMPARE(pMsg->windowTitle(), QStringLiteral("Cscope Error Messages"));
	const QString sMsg = pMsg->m_pMsgText->toPlainText();
	QVERIFY2(sMsg.contains(QLatin1String("-q option mismatch")),
		qPrintable(sMsg));
	QVERIFY2(sMsg.contains(QLatin1String("removed files cscope.in.out and "
		"cscope.po.out")), qPrintable(sMsg));
	QVERIFY(!box.missing()->isVisible());
	QVERIFY(checkDefinition());

	// The window shows the messages of the last build only
	box.action("cscope_rebuild")->trigger();
	QVERIFY(box.waitBuilt());
	QVERIFY2(!pMsg->isVisible(), qPrintable(box.messageText()));
	QCOMPARE(box.messageText(), QString());
}

/**
 * Saving a project file rebuilds the database after the refresh time, and at
 * once for a time of 0; other files do not.
 */
void TestApplication::autoRebuild()
{
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());

	const auto setTime = [&](int nTime) {
		onDialog<NewProjectDlg>(&context, [nTime](NewProjectDlg* pDlg) {
			pDlg->m_pAutoRebuildSpin->setValue(nTime);
			pDlg->m_pCreateButton->click();
		});
		box.action("project_properties")->trigger();
	};
	const auto open = [&box](const QString& sPath) {
		emit box.m_pWindow->findChild<FileList*>()->fileRequested(sPath, 0);
		return QTest::qWaitFor([&box, &sPath]() {
			EditorPage* pPage = box.editors()->getCurrentPage();
			return pPage != nullptr && pPage->getFilePath() == sPath &&
				pPage->getDocument()->lines() > 1;
		});
	};
	const auto change = [&box]() {
		EditorPage* pPage = box.editors()->getCurrentPage();
		pPage->getDocument()->insertLine(0, QString());
		pPage->save();
	};

	setTime(1);
	QVERIFY(open(box.path("src/util/log.c")));
	QSignalSpy spy(box.m_pWindow->statusBar(), &QStatusBar::messageChanged);
	const auto rebuilds = [&spy]() {
		int nCount = 0;
		for (const QList<QVariant>& args : std::as_const(spy)) {
			nCount += args.at(0).toString().endsWith(
				QLatin1String("database...Done!"));
		}
		return nCount;
	};

	// cscope compares whole seconds: it ignores a change in the second of the
	// previous build
	QTest::qWait(1100);

	// The second save restarts the timer
	QElapsedTimer timer;
	change();
	QTest::qWait(600);
	timer.start();
	change();
	QTest::qWait(600);
	QCOMPARE(rebuilds(), 0);
	QTRY_COMPARE(rebuilds(), 1);
	QVERIFY2(timer.elapsed() >= 950, qPrintable(QString::number(timer.elapsed())));
	QTest::qWait(1300);
	QCOMPARE(rebuilds(), 1);

	// The database knows the new line
	QVERIFY(box.query(CscopeTool::Definition, QStringLiteral("log_msg")));
	QCOMPARE(box.currentView()->topLevelItem(0)->text(2), QStringLiteral("9"));

	// A file outside the project
	QTemporaryDir dirOther;
	const QString sOther = QDir(dirOther.path()).canonicalPath() +
		QStringLiteral("/other.c");
	QVERIFY(QFile::copy(box.path("src/util/log.c"), sOther));
	QVERIFY(open(sOther));
	change();
	QTest::qWait(1500);
	QCOMPARE(rebuilds(), 1);

	setTime(0);
	QVERIFY(open(box.path("src/main.c")));
	timer.start();
	change();
	QTRY_COMPARE_WITH_TIMEOUT(rebuilds(), 2, 900);
}

/**
 * Closing a project drops a build that was planned for it: after a saved file, and
 * while Cscope was not verified yet.
 */
void TestApplication::plannedBuildDropped()
{
	Sandbox box;
	QVERIFY(box.create());
	QVERIFY(box.setProjectEntry("AutoRebuildTime", QStringLiteral("1")));
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.openAt("src/main.c", 11, 1));
	EditorPage* pPage = box.editors()->getCurrentPage();
	pPage->getDocument()->insertLine(0, QString());
	pPage->save();
	QVERIFY(box.closeProject());

	QVERIFY(box.setProjectEntry("AutoRebuildTime", QStringLiteral("-1")));
	QSignalSpy spy(box.m_pWindow->statusBar(), &QStatusBar::messageChanged);
	box.m_pWindow->openProject(box.projDir());
	QTest::qWait(1500);
	for (const QList<QVariant>& args : std::as_const(spy)) {
		const QString sMsg = args.at(0).toString();
		QVERIFY2(!sMsg.startsWith(QLatin1String("Rebuilding")),
			qPrintable(sMsg));
	}
	QVERIFY(box.closeProject());

	// The first project waits for the verification, the second needs no build
	Sandbox box2;
	QVERIFY(box2.create());
	box2.m_pWindow = new KScope();
	box2.m_pWindow->show();
	QVERIFY(QTest::qWaitForWindowExposed(box2.m_pWindow));
	box2.m_pWindow->openProject(box2.projDir());
	QVERIFY(box2.closeProject());
	QVERIFY(box2.setProjectEntry("AutoRebuildTime", QStringLiteral("-1")));
	box2.m_pWindow->openProject(box2.projDir());
	box2.m_pWindow->verifyCscope();
	QTRY_VERIFY_WITH_TIMEOUT(box2.m_pWindow->statusBar()->currentMessage()
		.endsWith(QLatin1String("installation...Done")), TIMEOUT);
	QTest::qWait(200);
	QVERIFY(box2.m_pWindow->findChild<ProgressDlg*>() == nullptr);
	QVERIFY(!QFile::exists(box2.projDir() + QStringLiteral("/cscope.out")));
}

/**
 * File > New: the caption of the new file, and the question whether to add the
 * saved file to the project.
 */
void TestApplication::newFileAdded()
{
	const QString sQuestion = QStringLiteral(
		"Whould you like to add this file to the active project?");
	Sandbox box;
	QObject context;
	QString sText;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());

	const auto saveNew = [&](const QString& sFile) {
		box.action("file_new")->trigger();
		KTextEditor::Document* pDoc = box.editors()->getCurrentPage()
			->getDocument();
		pDoc->setText(QStringLiteral("int extra;\n"));
		return pDoc->saveAs(QUrl::fromLocalFile(box.path(sFile)));
	};

	box.action("file_new")->trigger();
	const int nTab = box.editors()->currentIndex();
	QCOMPARE(tabTitle(box.editors(), nTab), QStringLiteral("Untitled 1"));
	QCOMPARE(box.editors()->tabToolTip(nTab), QStringLiteral("New unsaved file"));
	box.action("file_close")->trigger();
	QCOMPARE(box.editors()->count(), 0);

	// No leaves the project as it is
	answerMessageBox(&context, QMessageBox::No, &sText);
	QVERIFY(saveNew(QStringLiteral("src/util/unused.c")));
	QTRY_COMPARE(sText, sQuestion);
	QCOMPARE(box.storedFiles(), box.paths(s_slSources));

	// Yes adds it to the list and to the database
	sText.clear();
	answerMessageBox(&context, QMessageBox::Yes, &sText);
	QVERIFY(saveNew(QStringLiteral("src/util/extra.c")));
	QTRY_COMPARE(sText, sQuestion);
	QVERIFY(box.waitBuilt());
	QStringList slExpected = box.paths(s_slSources);
	slExpected << box.path("src/util/extra.c");
	slExpected.sort();
	QCOMPARE(box.storedFiles(), slExpected);
	QVERIFY(box.listedFiles().contains(QStringLiteral("src/util/extra.c")));
	const int nExtra = box.editors()->currentIndex();
	QCOMPARE(tabTitle(box.editors(), nExtra), QStringLiteral("extra.c"));
	QVERIFY(box.query(CscopeTool::Definition, QStringLiteral("extra")));
	QCOMPARE(box.records(box.currentView()), (QList<Record>{{"extra",
		"src/util/extra.c", "1", "int extra;"}}));

	// A list that cannot be written (a directory, so that it fails for root)
	const QString sList = box.projDir() + QStringLiteral("/cscope.files");
	QVERIFY(QFile::remove(sList));
	QVERIFY(QDir().mkdir(sList));
	QString sError;
	onDialog<QMessageBox>(&context, [&](QMessageBox* pBox) {
		answerMessageBox(&context, QMessageBox::Ok, &sError);
		pBox->button(QMessageBox::Yes)->click();
	});
	QVERIFY(saveNew(QStringLiteral("src/util/more.c")));
	QTRY_COMPARE(sError, QStringLiteral("Failed to write the file list."));
}

/**
 * Project > Open Cscope.out, and the file in the list of recent projects.
 */
void TestApplication::openCscopeOutDialog()
{
	Sandbox box;
	QObject context;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());
	QVERIFY(box.openProject());
	QVERIFY(box.closeProject());

	const QString sDb = box.projDir() + QStringLiteral("/cscope.out");
	chooseFile(&context, sDb);
	box.action("project_cscope_out")->trigger();
	QVERIFY2(box.m_pWindow->windowTitle().startsWith(sDb),
		qPrintable(box.m_pWindow->windowTitle()));
	QTRY_COMPARE(box.treeRoots(), QStringList{".cscope"});
	QVERIFY(box.closeProject());

	onDialog<OpenProjectDlg>(&context, [&](OpenProjectDlg* pDlg) {
		QCOMPARE(pDlg->m_pRecentList->item(0)->text(), sDb);
		pDlg->m_pRecentList->setCurrentRow(0);
		pDlg->m_pOpenButton->click();
	});
	box.action("project_open")->trigger();
	QVERIFY(box.m_pWindow->windowTitle().startsWith(sDb));
	QCOMPARE(box.listedFiles().size(), 8);
}

/**
 * A project file of another version is refused.
 */
void TestApplication::incompatibleVersion()
{
	Sandbox box;
	QObject context;
	QString sText;
	QVERIFY(box.create());
	QVERIFY(box.openWindow());

	const QString sPath = box.projDir() + QStringLiteral("/cscope.proj");
	QString sProj = readFile(sPath);
	QVERIFY(sProj.contains(QLatin1String("Version=2")));
	QFile file(sPath);
	QVERIFY(file.open(QIODevice::WriteOnly));
	file.write(sProj.replace(QLatin1String("Version=2"),
		QLatin1String("Version=1")).toUtf8());
	file.close();

	answerMessageBox(&context, QMessageBox::Ok, &sText);
	box.m_pWindow->openProject(box.projDir());
	QCOMPARE(sText.simplified(), QStringLiteral("Your project is not compatible "
		"with this version of KScope2. Please re-create the project."));
	QVERIFY(!box.action("project_close")->isEnabled());
}

QTEST_MAIN(TestApplication)

#include "tst_application.moc"
