/***************************************************************************
 *
 * Copyright (C) 2005 Elad Lahav (elad_lahav@users.sourceforge.net)
 * Copyright (C) 2026 Mikhail Terekhov
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
 * OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
 * IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT
 * NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 * DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 * THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
 * THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 *
 ***************************************************************************/

#include <QAction>
#include <QDesktopServices>
#include <QDir>
#include <QDockWidget>
#include <QDropEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QLoggingCategory>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QProcess>
#include <QSet>
#include <QStatusBar>
#include <QTextStream>
#include <QUrl>
#include <KActionCollection>
#include <KConfig>
#include <KConfigGroup>
#include <KLocalizedString>
#include <KShell>
#include <KToolBar>
#include <KXMLGUIClient>
#include <KXMLGUIFactory>
#include <KTextEditor/View>
#include "app/kscope.h"
#include "app/apptheme.h"
#include "app/handbookdlg.h"
#include "app/imageviewerdlg.h"
#include "app/kscopeactions.h"
#include "app/kscopepixmaps.h"
#include "app/listprefs.h"
#include "app/loaderrordlg.h"
#include "app/progressdlg.h"
#include "app/welcomedlg.h"
#include "calltree/calltreedlg.h"
#include "calltree/calltreemanager.h"
#include "calltree/classtreedlg.h"
#include "calltree/graphwidget.h"
#include "config/kscopeconfig.h"
#include "config/preferencesdlg.h"
#include "editor/bookmarksdlg.h"
#include "editor/ctagslist.h"
#include "editor/editormanager.h"
#include "editor/editortabs.h"
#include "editor/editortheme.h"
#include "editor/symbolcompletion.h"
#include "frontends/classquery.h"
#include "frontends/cscopetool.h"
#include "frontends/ctagstool.h"
#include "frontends/datafiles.h"
#include "frontends/dottool.h"
#include "make/makedlg.h"
#include "project/dirscanner.h"
#include "project/filelist.h"
#include "project/fileview.h"
#include "project/imagefile.h"
#include "project/missingfilesdlg.h"
#include "project/newprojectdlg.h"
#include "project/openprojectdlg.h"
#include "project/projectfilesdlg.h"
#include "project/projectmanager.h"
#include "project/scanprogressdlg.h"
#include "project/updatedirdlg.h"
#include "query/cscopemsgdlg.h"
#include "query/filterbutton.h"
#include "query/querypage.h"
#include "query/querypagebase.h"
#include "query/queryviewdlg.h"
#include "query/queryviewdriver.h"
#include "query/querywidget.h"
#include "query/searchresultsdlg.h"
#include "query/symboldlg.h"

Q_LOGGING_CATEGORY(lcApp, "kscope.app", QtInfoMsg)

namespace
{

/**
 * Gives the buttons of a toolbar the look set for the desktop.
 * KToolBar has no function for this: applySettings() ignores a missing entry
 * once a style was set. But saveSettings() writes no entry for the default
 * style, so the styles are tried until this is the case.
 * @param	pBar	The toolbar
 */
void resetToolBarStyle(KToolBar* pBar)
{
	KConfig conf(QString(), KConfig::SimpleConfig); // In memory only
	KConfigGroup grp = conf.group(QStringLiteral("ToolBar"));

	for (Qt::ToolButtonStyle style : {Qt::ToolButtonTextBesideIcon,
		Qt::ToolButtonIconOnly, Qt::ToolButtonTextUnderIcon,
		Qt::ToolButtonTextOnly}) {
		pBar->setToolButtonStyle(style);
		pBar->saveSettings(grp);
		if (!grp.hasKey("ToolButtonStyle"))
			return;
	}

	qCWarning(lcApp) << "no default style found for toolbar"
		<< pBar->objectName();
	pBar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
}

} // namespace

/**
 * Class constructor.
 * @param	pParent	The parent widget
 */
KScope::KScope(QWidget* pParent) : KXmlGuiWindow(pParent)
{
	QString sPath;

	// Load configuration
	Config().load();
	
	// KDE Frameworks restore the look of each toolbar, so it is only applied
	// when the setting changes
	m_toolBarStyle = Config().getToolBarStyle();
	
	// The tool back-ends do not read the configuration themselves; the tools
	// are checked here, once
	applyBackendSettings(checkTools());

	// A tool that has not passed its check is not run; tell the user (queued:
	// the refusal may come from inside a tool's run)
	BaseTool::setUnavailableHandler([this](BaseTool::Kind kind) {
		QMetaObject::invokeMethod(this, [this, kind]() {
			slotToolUnavailable(kind);
		}, Qt::QueuedConnection);
	});

	// So does a class query without class data
	ClassIndex::setNotReadyHandler([this](ClassIndex::Status status) {
		QMetaObject::invokeMethod(this, [this, status]() {
			slotClassDataNotReady(status);
		}, Qt::QueuedConnection);
	});

	// Use the theme of the editor for all windows. Not before the settings were
	// loaded: those of an earlier version are only copied if there is no kscope2rc
	// yet, which KTextEditor may write.
	m_pEditorTheme = new EditorTheme(this);
	m_pAppTheme = new AppTheme();
	m_pAppTheme->apply(m_pEditorTheme->colors());
	connect(m_pEditorTheme, &EditorTheme::changed, this,
		&KScope::slotThemeChanged);
	qCDebug(lcApp) << "theme at the start:" << m_pEditorTheme->colors().sName;

	// The item views do not read the configuration, either
	applyViewSettings();

	// Initialise the icon manager
	Pixmaps().init();
	
	// The icon of this window and of all dialogues
	QApplication::setWindowIcon(KScopePixmaps::getAppIcon());

	// Icons for the editor tabs
	TabWidget::setListIcon(GET_ICON(TabList));
	EditorTabs::setIcons({GET_ICON(TabRW), GET_ICON(TabRO), GET_ICON(TabSave),
		GET_ICON(PreviewShow), GET_ICON(PreviewHide)});
	QueryWidget::setTabIcons(GET_ICON(TabUnlocked), GET_ICON(TabLocked));
	FilterButton::setIcons(GET_ICON(Filter), GET_ICON(FilterClear));
	MakeDlg::setFindIcon(GET_ICON(Find));
	
	// Create the main child widgets
	m_pEditTabs = new EditorTabs(this);
	m_pQueryWidget = new QueryWidget(this);
	m_pFileView = new FileView(this);
	m_pFileList = m_pFileView->getFileList();
	m_pMsgDlg = new CscopeMsgDlg(this);
	
	// Opens after each build that reports missing files, also while the user
	// types: the keys must not go to its buttons
	m_pMissingDlg = new MissingFilesDlg(MissingFilesDlg::CscopeRun, this);
	m_pMissingDlg->setAttribute(Qt::WA_ShowWithoutActivating);
	connect(m_pMissingDlg, &MissingFilesDlg::removeMissingRequested, this,
		[this]() {
			if (removeMissing(m_slMissing, m_pMissingDlg))
				slotProjectFilesChanged();
			updateMissingDlg();
		});
	
	// Dock the query window at the bottom and the file view on the right of
	// the editors. The object names identify the docks in saveState().
	m_pQueryDock = new QDockWidget(i18n("Query Window"), this);
	m_pQueryDock->setObjectName(QStringLiteral("QueryDock"));
	m_pQueryDock->setWidget(m_pQueryWidget);
	addDockWidget(Qt::BottomDockWidgetArea, m_pQueryDock);
	m_pFileViewDock = new QDockWidget(i18n("Project Files"), this);
	m_pFileViewDock->setObjectName(QStringLiteral("FileViewDock"));
	m_pFileViewDock->setWidget(m_pFileView);
	addDockWidget(Qt::RightDockWidgetArea, m_pFileViewDock);
	setCentralWidget(m_pEditTabs);

	// Connect menu and toolbar items with the object's slots
	m_pActions = new KScopeActions(this);
	m_pActions->init();
	m_pActions->slotEnableProjectActions(false);
	
	// Show a toolbar show/hide menu
	setStandardToolBarMenuEnabled(true);
	
	// Create the initial GUI (no active part)
	createGUI(QStringLiteral("kscopeui.rc"));
	qCDebug(lcApp) << "GUI created; actions:" << actionCollection()->count();
	
	// Help > KScope Handbook: show the Markdown handbook (there is no DocTools
	// handbook, so KF6's help:/kscope would fail)
	QAction* pHelp = actionCollection()->action(QStringLiteral("help_contents"));
	if (pHelp) {
		disconnect(pHelp, &QAction::triggered, nullptr, nullptr);
		connect(pHelp, &QAction::triggered, this, &KScope::slotHelpContents);
	}
	else {
		qCWarning(lcApp) << "help_contents action not found";
	}
	
	// Store main window settings when closed. The group is not one of
	// KScope 1.6, whose window and toolbar groups are not used. Applied before
	// initMainWindow(), so the saved dock layout is restored last.
	setAutoSaveSettings(QStringLiteral("Qt6MainWindow"), true);
	
	// Create all child widgets
	initMainWindow();

	// Create control objects
	m_pProjMgr = new ProjectManager();
	m_pEditMgr = new EditorManager(this);
	m_pCallTreeMgr = new CallTreeManager(this);

	// The user did not ask for the class data, so a failed build is no message box
	m_pClassIndex = new ClassIndex();
	connect(m_pClassIndex, &Frontend::error, this, [this](const QString& sMsg) {
		qCWarning(lcApp) << "class data:" << sMsg;
		statusBar()->showMessage(sMsg, 5000);
	});

	// Pass the icons to the views
	QList<QIcon> listIcons;
	for (int i = KScopePixmaps::SymFunc; i <= KScopePixmaps::SymUnknown; i++)
		listIcons.append(QIcon(Pixmaps().getPixmap((KScopePixmaps::PixName)i)));
	CtagsList::setTypeIcons(listIcons);
	m_pFileView->setTabIcons(GET_ICON(TabFileList), GET_ICON(TabFileTree));
	applyTreeSettings();
	CallTreeDlg::setIcons({GET_ICON(CallGraph), GET_ICON(CalledTree),
		GET_ICON(CallingTree), GET_ICON(ButtonSaveAs), GET_ICON(ButtonZoomIn),
		GET_ICON(ButtonZoomOut), GET_ICON(ButtonRotate), GET_ICON(ButtonPref)});
	
	// Open a file for editing when selected in the project's file list. The
	// file tree also shows images
	connect(m_pFileView, &FileView::fileRequested, this,
		&KScope::slotShowEditor);
	connect(m_pFileView, &FileView::treeFileRequested, this,
		&KScope::slotOpenFileOrImage);

	// Commands in the menu of the file tree
	connect(m_pFileView, &FileView::imageRequested, this,
		&KScope::slotShowImage);
	connect(m_pFileView, &FileView::sourceRequested, this,
		[this](const QString& sFile) { slotShowEditor(sFile, 0); });
	connect(m_pFileView, &FileView::imageProgramRequested, this,
		&KScope::slotOpenImageProgram);
	connect(m_pFileView, &FileView::extEditorRequested, this,
		[this](const QString& sFile) { startExtEditor(sFile, 1); });
	connect(m_pFileView, &FileView::folderRequested, this,
		&KScope::slotOpenFolder);
	connect(m_pFileView, &FileView::updateDirRequested, this,
		&KScope::slotUpdateDirectory);

	// Store the options chosen in the menu of the file tree
	connect(m_pFileView, &FileView::dirsFirstChanged, this,
		[](bool bDirsFirst) { Config().setTreeDirsFirst(bDirsFirst); });
	connect(m_pFileView, &FileView::hiddenShownChanged, this,
		[](bool bShown) { Config().setTreeShowHidden(bShown); });

	// Delete an editor page object after it is removed
	connect(m_pEditTabs, &EditorTabs::editorRemoved, this,
		&KScope::slotDeleteEditor);
	
	connect(m_pEditTabs, &EditorTabs::filesDropped, this,
		&KScope::slotDropEvent);

	// Close All in the menu of a tab is the same as Window > Close All
	connect(m_pEditTabs, &EditorTabs::closeAllRequested, this,
		&KScope::slotCloseAllWindows);

	// Set an editor as the active part whenever its owner tab is selected
	connect(m_pEditTabs, &EditorTabs::editorChanged, this,
		&KScope::slotChangeEditor);
	connect(m_pEditTabs, &EditorTabs::imageShown, this,
		&KScope::slotImageShown);

	// Store the tag list visibility toggled in the editor tabs (the
	// editor classes do not write the configuration themselves)
	connect(m_pEditTabs, &EditorTabs::tagListShownChanged, this,
		[](bool bShown) { Config().setShowTagList(bShown); });
	connect(m_pEditTabs, &EditorTabs::previewShownChanged, this,
		[this](bool bShown) {
			Config().setShowMarkdownPreview(bShown);
			m_pActions->setPreviewShown(bShown);
		});

	// Display a file at a specific line when selected in a query list
	connect(m_pQueryWidget, &QueryWidget::lineRequested, this,
		&KScope::slotQueryShowEditor);
	
	// Display the symbol dialogue when the user requests a new query page
	connect(m_pQueryWidget, &QueryWidget::newQuery, this, &KScope::slotNewQuery);

	// Rebuild the project database after a certain time period has elapsed
	// since the last save
	connect(&m_timerRebuild, &QTimer::timeout, this, &KScope::rebuildDB);

	// Display a file at a specific line when selected in a call tree dialogue
	connect(m_pCallTreeMgr, &CallTreeManager::lineRequested, this,
		&KScope::slotQueryShowEditor);
	
	// Store call graph settings changed in a call tree dialogue (the
	// call graph classes do not write the configuration themselves)
	connect(m_pCallTreeMgr, &CallTreeManager::defaultViewChanged, this,
		[](int nView) { Config().setDefGraphView(nView); });
	connect(m_pCallTreeMgr, &CallTreeManager::maxNodeDegreeChanged, this,
		[](int nDegree) { Config().setGraphMaxNodeDegree(nDegree); });
	connect(m_pCallTreeMgr, &CallTreeManager::orientationChanged, this,
		[](const QString& sOrient) { Config().setGraphOrientation(sOrient); });
	
	// Show the fonts preferences page requested by the graph preferences
	// dialogue
	connect(m_pCallTreeMgr, &CallTreeManager::fontsRequested, this,
		[this]() {
			PreferencesDlg dlg(PreferencesDlg::Fonts);
			connect(&dlg, &PreferencesDlg::applyPref, this,
				[this, &dlg]() { applyPref(dlg.toolResults()); });
			dlg.exec();
		});
	

	// Initialise arrow head drawing
	GraphWidget::setArrowInfo(20, 15);
	
	// Use a maximised window the first time
	if (Config().isFirstTime())
		showMaximized();

	// Show the Welcome message
	if (Config().showWelcomeDlg()) {
		show();
		slotShowWelcome();
	}

	// If this is the first time the user has launched KScope, prompt him/her
	// to configure the global parameters; the dialogue shows the tools that
	// failed their check, so the start-up check opens no second one
	if (Config().isFirstTime()) {
		m_bStartupConfigShown = true;
		configure(true);
	}
}

/**
 * Releases the icons and pixmaps shared by all windows.
 * They are held in function-local statics, which would otherwise be
 * destroyed after QApplication; Qt does not support destroying pixmap data
 * without a QGuiApplication. Call this before the application object goes
 * away (main() does so after the event loop). The next KScope window sets
 * them up again.
 */
void KScope::releaseSharedIcons()
{
	TabWidget::setListIcon(QIcon());
	EditorTabs::setIcons({});
	QueryWidget::setTabIcons(QIcon(), QIcon());
	FilterButton::setIcons(QIcon(), QIcon());
	MakeDlg::setFindIcon(QIcon());
	CtagsList::setTypeIcons({});
	CallTreeDlg::setIcons({});
	Pixmaps().release();
	qCDebug(lcApp) << "shared icons released";
}

/**
 * Class destructor.
 */
KScope::~KScope()
{
	BaseTool::setUnavailableHandler(nullptr);
	ClassIndex::setNotReadyHandler(nullptr);
	stopDirScan();
	delete m_pCallTreeMgr;
	delete m_pEditMgr;
	delete m_pCscopeBuild;
	delete m_pClassIndex;
	ClassIndex::setProject(QString(), false);
	delete m_pProjMgr;
	
	if (m_pMakeDlg != nullptr)
		delete m_pMakeDlg;

	// Restores the colours of the desktop
	delete m_pAppTheme;
}

/**
 * Positions child widgets into their docking stations, and performs some
 * other main window initialisation.
 */
void KScope::initMainWindow()
{
	QMenu* pMenu;
	
	// Create the status bar
	m_pCursorLabel = new QLabel(i18n(" Line: N/A Col: N/A "), this);
	statusBar()->addPermanentWidget(m_pCursorLabel);
	
	// Associate the "Window" menu with the editor tabs widget
	pMenu = qobject_cast<QMenu*>(guiFactory()->container(
		QStringLiteral("window"), this));
	if (pMenu == nullptr)
		qCWarning(lcApp) << "XMLGUI container missing:" << "window";
	m_pEditTabs->setWindowMenu(pMenu);

	// The "Bookmarks" menu gets the entries of the current editor each time it
	// is opened. Qt hides the separator while there are none.
	m_pBookmarksMenu = qobject_cast<QMenu*>(guiFactory()->container(
		QStringLiteral("bookmarks_menu"), this));
	if (m_pBookmarksMenu) {
		m_pBookmarksSeparator = m_pBookmarksMenu->insertSeparator(
			actionCollection()->action(QStringLiteral("go_bookmarks")));
		connect(m_pBookmarksMenu, &QMenu::aboutToShow, this,
			&KScope::slotFillBookmarksMenu);
	}
	else {
		qCWarning(lcApp) << "XMLGUI container missing:" << "bookmarks_menu";
	}

	// Associate the "Query" popup menu with the query widget
	pMenu = qobject_cast<QMenu*>(guiFactory()->container(
		QStringLiteral("query_popup"), this));
	if (pMenu == nullptr)
		qCWarning(lcApp) << "XMLGUI container missing:" << "query_popup";
	m_pQueryWidget->setPageMenu(pMenu, m_pActions->getLockAction());
	
	// Restore the dock layout saved by a previous session, if any
	const QByteArray baState = Config().getWorkspaceState();
	if (baState.isEmpty()) {
		resizeDocks({m_pQueryDock}, {220}, Qt::Vertical);
		resizeDocks({m_pFileViewDock}, {260}, Qt::Horizontal);
		qCDebug(lcApp) << "default dock layout";
	}
	else if (!restoreState(baState)) {
		qCWarning(lcApp) << "cannot restore the saved window layout";
	}
	else {
		qCDebug(lcApp) << "dock layout restored";
	}
	
	m_bHideQueryOnSelection = m_pQueryDock->isHidden();
	m_pActions->initLayoutActions();
}

/**
 * Handles the "File->Quit" command. Closes the main window, which terminates
 * the application.
 */
void KScope::slotClose()
{
	// Destroy the main window
	close();
}

/**
 * Called when a request has been issued to close the main window.
 * Tries to close the active project.
 * @return	true if the main window can be closed, false otherwise
 */
bool KScope::queryClose()
{
	bool bResult;

	m_bUpdateGUI = false;
	bResult = slotCloseProject();
	m_bUpdateGUI = true;

	// Save the dock layout and the configuration while the window still
	// exists
	if (bResult) {
		Config().setWorkspaceState(saveState());
		Config().store();
	}
	
	qCDebug(lcApp) << "close requested; accepted:" << bResult;
	return bResult;
}

/**
 * Handles the "Project->New..." command.
 * Prompts the user for the name and folder for the project, and then creates
 * the project.
 */
void KScope::slotCreateProject()
{
	NewProjectDlg dlg(true, this);
	ProjectBase::Options opt;
	QString sProjPath;
	QString sError;
	
	// Prompt the user to close any active projects
	if (m_pProjMgr->curProject()) {
		if (QMessageBox::question(this, i18n("KScope2"),
			i18n("The current project needs to be closed before a new one is"
			" created.\nWould you like to close it now?")) != 
			QMessageBox::Yes) {
			return;
		}
		
		// Try to close the project.
		if (!slotCloseProject())
			return;
	}
	
	// Display the "New Project" dialog. If the project cannot be created, the
	// dialog is shown again with its values
	while (dlg.exec() == QDialog::Accepted) {
		bool bResult = true;
		
		dlg.getOptions(opt);
		sProjPath = dlg.getExistingProject();
		if (sProjPath.isEmpty()) {
			bResult = m_pProjMgr->create(dlg.getName(), dlg.getPath(), opt,
				sProjPath, &sError);
		}
		else {
			// The user prefers the project that exists in the chosen directory
			qCDebug(lcApp) << "using the existing project" << sProjPath
				<< "action" << dlg.getExistingAction();
			if (dlg.getExistingAction() != NewProjectDlg::OpenExisting) {
				bResult = ProjectManager::repair(sProjPath, dlg.getName(), opt,
					dlg.getExistingAction() == NewProjectDlg::RepairExisting,
					&sError);
			}
		}
		
		if (bResult) {
			openProject(sProjPath);
			return;
		}

		qCDebug(lcApp) << "project not created, back to the dialog";
		QMessageBox::critical(this, i18n("KScope2"), sError);
	}
}

/**
 * Handles the "Project->Open..." command.
 * Prompts the user for a project file ("cscope.proj"), and opens the
 * selected project.
 */
void KScope::slotOpenProject()
{
	OpenProjectDlg dlg(Config().getRecentProjects(), this);
	QString sPath;
	
	// The dialogue does not write the configuration itself
	connect(&dlg, &OpenProjectDlg::recentProjectRemoved, this,
		[](const QString& sRemoved) { Config().removeRecentProject(sRemoved); });
	
	if (dlg.exec() == QDialog::Rejected)
		return;

	sPath = dlg.getPath();
	
	// Check if the path refers to a permanent or temporary project
	if (QFileInfo(sPath).isDir())
		openProject(sPath);
	else
		openCscopeOut(sPath);
}

/**
 * Handles the "Project->Add/Remove Files..." command.
 * Opens the project's files dialog, which allows the user to add and remove
 * source files.
 */
void KScope::slotProjectFiles()
{
	ProjectBase* pProj;
	
	// A project must be open
	pProj = m_pProjMgr->curProject();
	if (!pProj)
		return;

	// Cannot update the file list of a temporary project
	if (pProj->isTemporary()) {
		QMessageBox::critical(this, i18n("KScope2"), i18n("The Add/Remove Files dialogue is not "
				"available for temporary projects."));
		return;
	}

	// The dialogue works on a copy of the file list, and would overwrite changes
	// made by Update Directory while it is open
	stopDirScan();

	// Display the files dialog
	ProjectFilesDlg dlg((Project*)pProj, this);
	if (dlg.exec() != QDialog::Accepted)
		return;
	
	// Update the project's file list
	if (pProj->storeFileList(&dlg))
		slotProjectFilesChanged();
}

/**
 * Handles the "Project->Properties..." command.
 * Opens the project's properties dialog, which allows the user to change
 * some attributes of the current project.
 * source files.
 */
void KScope::slotProjectProps()
{
	ProjectBase* pProj;
	ProjectBase::Options opt;
	
	// A project must be open
	pProj = m_pProjMgr->curProject();
	if (!pProj)
		return;

	// No properties for a temporary project
	if (pProj->isTemporary()) {
		QMessageBox::critical(this, i18n("KScope2"), i18n("The Project Properties dialogue is not "
			"available for temporary projects."));
		return;
	}
	
	// Create the properties dialog
	NewProjectDlg dlg(false, this);
	pProj->getOptions(opt);
	dlg.setProperties(pProj->getName(), pProj->getPath(), opt);
		
	// Display the properties dialog
	if (dlg.exec() != QDialog::Accepted)
		return;

	// Set new properties
	const QString sOldRoot = pProj->getSourceRoot();
	const QString sOldTypes = pProj->getFileTypes();
	const QString sOldCtagsCmd = opt.sCtagsCmd;
	dlg.getOptions(opt);
	pProj->setOptions(opt);
	
	// The missing and new files were found with the old settings
	if (pProj->getSourceRoot() != sOldRoot ||
		pProj->getFileTypes() != sOldTypes) {
		stopDirScan();
	}
	if (pProj->getSourceRoot() != sOldRoot)
		clearCscopeResults();
	
	// Reset the CscopeTool class and the builder object
	initCscope();
	
	// Set auto-completion parameters
	SymbolCompletion::initAutoCompletion(opt.bACEnabled, opt.nACMinChars,
		opt.nACDelay, opt.nACMaxEntries);
	
	// Set per-project command-line arguments for Ctags
	CtagsTool::setExtraArgs(opt.sCtagsCmd);
	
	// They also tell which files belong to which language
	if (opt.sCtagsCmd != sOldCtagsCmd)
		buildClassData("new ctags command");
	
	// Set the source root
	setSourceRoot(pProj->getSourceRoot());
}

/**
 * Handles the "Cscope->Open Cscope.out..." menu command.
 * Prompts the user for a Cscope.out file, and, if successful, opens a new
 * session for working with this file.
 */
void KScope::slotProjectCscopeOut()
{
	QString sFilePath;
	
	// Prompt for a Cscope.out file
	sFilePath = QFileDialog::getOpenFileName(this, i18n("Open Cscope.out"));
	if (sFilePath.isEmpty())
		return;

	// Open a temporary project
	openCscopeOut(sFilePath);	
}

/**
 * Handles the "Cscope->References..." menu command.
 * Prompts the user for a symbol name, and initiates a query to find all 
 * references to that symbol.
 */
void KScope::slotQueryReference()
{
	slotQuery(SymbolDlg::Reference, true);
}

/**
 * Handles the "New" command of the query page menu.
 * Prompts the user for a query, and runs it on a new page.
 */
void KScope::slotNewQuery()
{
	slotQuery(SymbolDlg::Reference, true, true);
}

/**
 * Handles the "Cscope->Definition..." menu command.
 * Prompts the user for a symbol name, and initiates a query to find the 
 * global definition of that symbol.
 */
void KScope::slotQueryDefinition()
{
	slotQuery(SymbolDlg::Definition, true);
}

/**
 * Handles the "Cscope->Called Functions..." menu command.
 * Prompts the user for a function name, and initiates a query to find all 
 * function calls from that function.
 */
void KScope::slotQueryCalled()
{
	slotQuery(SymbolDlg::Called, true);
}

/**
 * Handles the "Cscope->Calling Functions..." menu command.
 * Prompts the user for a function name, and initiates a query to find all 
 * functions calling that function.
 */
void KScope::slotQueryCalling()
{
	slotQuery(SymbolDlg::Calling, true);
}

/**
 * Handles the "Cscope->Find Text..." menu command.
 * Prompts the user for a string, and initiates a query to find all
occurances 
 * of that string.
 */
void KScope::slotQueryText()
{
	slotQuery(SymbolDlg::Text, true);
}

/**
 * Handles the "Cscope->Find EGrep Pattern..." menu command.
 * Prompts the user for a regular expression, and initiates a query to find 
 * all strings matching that pattern.
 */
void KScope::slotQueryPattern()
{
	slotQuery(SymbolDlg::Pattern, true);
}

/**
 * Handles the "Cscope->Find File..." menu command.
 * Prompts the user for a file name, and initiates a query to find all files
 * having that name.
 */
void KScope::slotQueryFile()
{
	slotQuery(SymbolDlg::FileName, true);
}

/**
 * Handles the "Cscope->Find Including Files..." menu command.
 * Prompts the user for a file name, and initiates a query to find all files
 * having an '#include' directive to that file.
 */
void KScope::slotQueryIncluding()
{
	slotQuery(SymbolDlg::Including, true);
}

/**
 * Handles the "Cscope->Quick Definition" menu command.
 * Initiates a query to find the global definition of the symbol currently
 * selected or under the cursor. The user is prompted only if no symbol can
 * be found. If the user then chooses another type, that query runs as usual.
 */
void KScope::slotQueryQuickDef()
{
	QString sSymbol;
	QueryViewDlg* pDlg;
	uint nType;
	bool bCase = true;
	
	// Get the requested symbol and query type
	if (!cscopeReady("quick definition"))
		return;

	nType = SymbolDlg::Definition;
	if (!getSymbol(nType, sSymbol, bCase, false))
		return;
		
	if (nType != SymbolDlg::Definition) {
		qCDebug(lcApp) << "quick definition: other type chosen:" << nType;
		runQuery(nType, sSymbol, bCase);
		return;
	}

	// Create a modeless query view dialogue
	pDlg = new QueryViewDlg(QueryViewDlg::DestroyOnSelect, this);
	
	// Display a line when it is selected in the dialogue
	connect(pDlg, &QueryViewDlg::lineRequested, this, &KScope::slotShowEditor);
		
	// Start the query
	pDlg->query(nType, sSymbol);
}

/**
 * Handles the "Cscope->Call Tree..." menu command.
 * Displays a tree of functions calling the requested function.
 */
void KScope::slotCallTree()
{
	slotQuery(SymbolDlg::CallTree, true);
}

/**
 * Handles the "Cscope->Classes->Members..." menu command.
 * Prompts the user for the name of a class, and initiates a query to find
 * its members.
 */
void KScope::slotClassMembers()
{
	slotQuery(SymbolDlg::ClassMembers, true);
}

/**
 * Handles the "Cscope->Classes->Class of Member..." menu command.
 * Prompts the user for the name of a member, and initiates a query to
 * find the classes that have it.
 */
void KScope::slotClassOwner()
{
	slotQuery(SymbolDlg::MemberOwner, true);
}

/**
 * Handles the "Cscope->Classes->Parents..." menu command.
 * Prompts the user for the name of a class, and initiates a query to find
 * the classes it inherits from directly.
 */
void KScope::slotClassParents()
{
	slotQuery(SymbolDlg::ClassParents, true);
}

/**
 * Handles the "Cscope->Classes->Children..." menu command.
 * Prompts the user for the name of a class, and initiates a query to find
 * the classes that inherit from it directly.
 */
void KScope::slotClassChildren()
{
	slotQuery(SymbolDlg::ClassChildren, true);
}

/**
 * Handles the "Cscope->Classes->Class Hierarchy..." menu command.
 * Prompts the user for the name of a class, and shows a window with its children
 * and parents.
 */
void KScope::slotClassTree()
{
	slotQuery(SymbolDlg::ClassTree, true);
}

/**
 * Handles the "Cscope->Rebuild Database..." command.
 * Rebuilds Cscope's database and the class data for the current project. Tells the
 * user if Cscope has not passed its check; the class data does not need it.
 */
void KScope::slotRebuildDB()
{
	buildClassData("user");
	if (!cscopeReady("rebuild"))
		return;

	buildDB();
}

/**
 * Rebuilds the database for the automatic callers: the rebuild timer, a changed
 * file list, the opening of a project and a saved file. If Cscope has not passed
 * its check, the build is skipped silently and waits for the next successful
 * check (runPostponedRebuild()). The check comes before anything is shown or
 * cleared: a refused build reports no progress and never ends.
 * The class data does not need Cscope, and is built in any case.
 */
void KScope::rebuildDB()
{
	buildClassData("automatic");
	if (!BaseTool::isAvailable(BaseTool::Cscope)) {
		qCDebug(lcApp) << "automatic build skipped: Cscope has not passed its check";
		m_bRebuildDB = true;
		return;
	}

	buildDB();
}

/**
 * Builds the database of the current project: with a progress dialogue for the
 * first build, in the status bar otherwise.
 */
void KScope::buildDB()
{
	ProjectBase* pProj;
	
	pProj = m_pProjMgr->curProject();
	if (!pProj)
		return;
	
	if (!pProj->dbExists()) {
		m_pProgressDlg = new ProgressDlg(i18n("KScope2"), i18n("Please wait "
			"while KScope2 builds the database"), this);
		m_pProgressDlg->setValue(0);
	}
	
	// The windows show the results of the last run only
	m_slNotFound.clear();
	m_pMsgDlg->clear();
	m_pCscopeBuild->rebuild();
}

/**
 * Builds the class data of the current project in the background, if Ctags can do
 * it (@see ClassIndex::build()). Waits for the end of the start-up check of the
 * tools, and for a Universal Ctags in the preferences. Never shows a message box.
 * @param	szReason	Why the data is built, for the log
 */
void KScope::buildClassData(const char* szReason)
{
	ProjectBase* pProj;
	FileListCollector files;

	pProj = m_pProjMgr->curProject();
	if (!pProj || pProj->isTemporary()) {
		qCDebug(lcApp) << "class data not built, no own project:" << szReason;
		return;
	}

	if (!m_bCscopeVerified) {
		qCDebug(lcApp) << "class data waits for the check of the tools:" << szReason;
		m_bClassBuild = true;
		return;
	}

	// Old data would stay in use if this build was forgotten
	if (!BaseTool::isAvailable(BaseTool::Ctags) || !CtagsTool::hasClassData()) {
		qCDebug(lcApp) << "class data waits for Universal Ctags:" << szReason;
		m_bClassBuild = true;
		return;
	}

	m_bClassBuild = false;
	if (!pProj->loadFileList(&files)) {
		qCWarning(lcApp) << "class data not built, no file list:" << szReason;
		return;
	}

	const bool bStarted = m_pClassIndex->build(pProj->getPath(), files.m_slFiles);
	qCDebug(lcApp) << "class data:" << szReason << "started:" << bStarted;
}

/**
 * Handles the "Settings->Configure KScope..." command.
 * Displays the prferences dialog, which allows the user to set different
 * configuration parameters for KScope.
 */
void KScope::slotConfigure()
{
	configure(false);
}

/**
 * Shows the preferences dialogue. OK and Apply check the tools and apply the
 * preferences (applyPref()). The messages of unavailable tools that arrive
 * while the dialogue is open are shown after it closes.
 * @param	bShowFailures	true to open the dialogue on the tools that failed
 *							their check, marked (start-up and first run)
 */
void KScope::configure(bool bShowFailures)
{
	PreferencesDlg dlg;

	// Apply the preferences if either the "Apply" or the "OK" buttons are
	// clicked
	connect(&dlg, &PreferencesDlg::applyPref, this,
		[this, &dlg]() { applyPref(dlg.toolResults()); });

	qCDebug(lcApp) << "preferences, failed tools shown:" << bShowFailures;
	if (bShowFailures)
		dlg.showToolFailures(m_listToolResults);

	m_bConfiguring = true;
	dlg.exec();
	m_bConfiguring = false;
	showPendingToolMessages();
}

/**
 * Refreshes the file list when files are added to or removed from a project,
 * and rebuilds the Cscope database.
 * This slot is attached to the fileListChanged() signal emitted by 
 * the ProjectManager object.
 */
void KScope::slotProjectFilesChanged()
{
	QStringList slArgs;
	
	// Refresh the file list
	m_pFileList->setUpdatesEnabled(false);
	m_pFileList->clear();
	m_pProjMgr->curProject()->loadFileList(m_pFileList);
	m_pFileList->setUpdatesEnabled(true);
	
	// Files that are not listed any more are not missing
	if (!m_slMissing.isEmpty()) {
		FileListCollector files;
		QStringList slNew;
		if (m_pProjMgr->curProject()->loadFileList(&files))
			dropObsolete(files.m_slFiles, m_slMissing, slNew);
		updateMissingDlg();
	}
	
	// Rebuild the symbol database
	if (isAutoRebuildEnabled())
		rebuildDB();
}

/**
 * Adds a list of files to the current project.
 * This slot is connected to the filesAdded() signal of the ProjectManager
 * object. Once files are added to the project, they are also added to the
 * file list, and the project's database is rebuilt.
 * @param	slFiles	The list of file paths added to the project
 */
void KScope::slotFilesAdded(const QStringList& slFiles)
{
	QStringList::const_iterator itr;

	// Add the file paths to the project's file list
	for (itr = slFiles.begin(); itr != slFiles.end(); ++itr)
		m_pFileList->addItem(*itr);
	
	// Rebuild the database
	if (isAutoRebuildEnabled())
		rebuildDB();
}

/**
 * Promts the user for a symbol, an starts a new query: of Cscope, or of the class
 * data, which does not need Cscope.
 * @param	nType	The numeric query type code
 * @param	bPrompt	true to always prompt for a symbol, false to try to
 * 					obtain the symbol automatically
 * @param	bNewPage	true to show the results on a new page
 */
void KScope::slotQuery(uint nType, bool bPrompt, bool bNewPage)
{
	QString sSymbol;
	bool bCase = true;
	
	// Ask for no symbol if the query cannot run
	if (!queryReady(nType))
		return;

	// Get the requested symbol and query type
	if (getSymbol(nType, sSymbol, bCase, bPrompt))
		runQuery(nType, sSymbol, bCase, bNewPage);
}

/**
 * Starts a query, or opens a window with a call tree or a class hierarchy.
 * @param	nType	The type chosen in the symbol dialogue (@see SymbolDlg)
 * @param	sSymbol	The symbol
 * @param	bCase	true for a case-sensitive query, false otherwise
 * @param	bNewPage	true to show the results on a new page. The windows need none
 */
void KScope::runQuery(uint nType, const QString& sSymbol, bool bCase, bool bNewPage)
{
	CallTreeDlg* pCallTreeDlg;

	// The user may have chosen a type with another source
	if (!queryReady(nType))
		return;

	if (nType == SymbolDlg::CallTree) {
		// Create and display a call tree dialogue
		pCallTreeDlg = m_pCallTreeMgr->addDialog();
		pCallTreeDlg->setRoot(sSymbol);
		pCallTreeDlg->show();
	}
	else if (nType == SymbolDlg::ClassTree) {
		ClassTreeDlg* pClassTreeDlg = m_pCallTreeMgr->addClassDialog();
		pClassTreeDlg->setRoot(sSymbol, bCase);
		pClassTreeDlg->show();
	}
	else {
		// Run the requested query
		nType = SymbolDlg::getQueryType(nType);
		qCDebug(lcApp) << "run query, type" << nType << "new page:" << bNewPage;
		if (bNewPage)
			m_pQueryWidget->addQueryPage();
		m_pQueryWidget->initQuery(nType, sSymbol, bCase);
		
		// Ensure Query Window is visible
		toggleQueryWindow(true);	
	}
}

/**
 * Opens a project.
 * If another project is currently active, it is closed first.
 * Works in steps, each of which starts after the one before has ended: compares
 * the file list with the disk, restores the session, and rebuilds the database.
 * The dialogues of the first two steps block the main window.
 * @param	sDir	The directory of the project to open.
 */
void KScope::openProject(const QString& sDir)
{
	QString sProjDir;
	QString sError;
	ProjectBase* pProj;
	QStringList slQueryFiles;
	QStringList slCallTreeFiles;
	QStringList slArgs;
	ProjectBase::Options opt;
	
	// Close the current project (may return false if the user clicks on the
	// "Cancel" button while prompted to save a file)
	if (!slotCloseProject())
		return;

	// Open the project in the project manager
	sProjDir = QDir::cleanPath(sDir);
	if (!m_pProjMgr->open(sProjDir, &sError)) {
		if (!sError.isEmpty())
			QMessageBox::critical(this, i18n("KScope2"), sError);
		return;
	}
	
	// Add to the list of recently opened projects
	Config().addRecentProject(sProjDir);
	
	// Change main window title
	pProj = m_pProjMgr->curProject();
	setCaption(pProj->getName());

	// Set the root of the file tree and of the shown paths
	setSourceRoot(pProj->getSourceRoot());
	
	// Initialise Cscope and create a builder object
	initCscope();
	
	// Set auto-completion parameters
	pProj->getOptions(opt);
	SymbolCompletion::initAutoCompletion(opt.bACEnabled, opt.nACMinChars,
		opt.nACDelay, opt.nACMaxEntries);
	
	// Set per-project command-line arguments for Ctags
	CtagsTool::setExtraArgs(opt.sCtagsCmd);
	
	// Create an initial query page
	m_pQueryWidget->addQueryPage();
	
	// Enable project-related actions
	m_pActions->slotEnableProjectActions(true);
	m_pFileView->setUpdateEnabled(true);
	
	// If this is a new project (i.e., no source files are yet included), 
	// display the project files dialogue
	if (pProj->isEmpty()) {
		slotProjectFiles();
		return;
	}
	
	// 1. Compare the file list with the disk
	qCDebug(lcApp) << "opening, step 1: check of the file list";
	m_bSessionPending = true;
	checkFileList();
	
	// The end of a desktop session closes the project even if a dialogue is open
	if (m_pProjMgr->curProject() != pProj) {
		qCDebug(lcApp) << "opening stopped: project closed";
		return;
	}
	
	// 2. Fill the file list with all files in the project, and restore the last
	// session
	qCDebug(lcApp) << "opening, step 2: session";
	m_pFileList->setUpdatesEnabled(false);
	pProj->loadFileList(m_pFileList);
	m_pFileList->setUpdatesEnabled(true);
	restoreSession();
	if (m_pProjMgr->curProject() != pProj) {
		qCDebug(lcApp) << "opening stopped: project closed";
		return;
	}
	
	// 3. Rebuild the cross-reference database
	if (!isAutoRebuildEnabled()) {
		qCDebug(lcApp) << "opening, step 3: automatic rebuilding is off";

		// A project of an older KScope has no class data yet
		if (!QFile::exists(ClassIndex::filePath(pProj->getPath())))
			buildClassData("missing when the project was opened");
		return;
	}
	
	// If Cscope installation was not yet verified, postpone the build process
	if (!m_bCscopeVerified) {
		qCDebug(lcApp) << "opening, step 3: build waits for the verification";
		m_bRebuildDB = true;
		buildClassData("project opened");
		return;
	}
	
	qCDebug(lcApp) << "opening, step 3: build";
	rebuildDB();
}

/**
 * Opens a temporary project for a Cscope.out file.
 * @param	sFilePath	The full path of the Cscope.out file
 * @return	true if successful, false otherwise
 */
bool KScope::openCscopeOut(const QString& sFilePath)
{
	ProjectBase* pProj;
	QString sError;
	
	// Close the current project (may return false if the user clicks on the
	// "Cancel" button while prompted to save a file)
	if (!slotCloseProject())
		return false;

	// Open a temporary project for this cscope.out file (no message on
	// failure)
	if (!m_pProjMgr->openCscopeOut(sFilePath, &sError)) {
		if (!sError.isEmpty())
			QMessageBox::critical(this, i18n("KScope2"), sError);
		return false;
	}
	
	// Add to the list of recently opened projects
	Config().addRecentProject(sFilePath);
	
	// Change main window title
	pProj = m_pProjMgr->curProject();
	setCaption(pProj->getName());
	
	// Set the root of the file tree and of the shown paths
	setSourceRoot(pProj->getSourceRoot());
	
	// Initialise Cscope and create a builder object
	initCscope();
	
	// Create an initial query page
	m_pQueryWidget->addQueryPage();
	
	// Enable project-related actions
	m_pActions->slotEnableProjectActions(true);
	
	// Fill the file list with all files in the project. 
	m_pFileList->setUpdatesEnabled(false);
	pProj->loadFileList(m_pFileList);
	m_pFileList->setUpdatesEnabled(true);
	
	return true;
}

/**
 * Opens the most recently used project.
 * This method is called when KScope starts, but only if the relevant 
 * configuration flag (Reload Last Project) is set.
 */
void KScope::openLastProject()
{
	const QStringList slProjects = Config().getRecentProjects();
	QString sPath;
	
	if (slProjects.empty())
		return;
		
	// Get the project's path
	sPath = *slProjects.begin();

	// Check if the path refers to a temporary project
	if (!QFileInfo(sPath).isDir()) {
		openCscopeOut(sPath);
		return;
	}

	openProject(sPath);
}

/**
 * Reopens all files which were open when the project was last closed.
 * In order to reduce the time required by this operation, the GUI of all
 * but the last editor part is not merged with that of the main window.
 * A dialogue names the saved query pages and trees that cannot be read,
 * and can delete their files.
 */
void KScope::restoreSession()
{
	ProjectBase* pProj;
	Project::Session sess;
	EditorPage* pPage;
	
	// A session is available for persistent projects only
	pProj = m_pProjMgr->curProject();
	if (!pProj || pProj->isTemporary())
		return;
	
	// All FileLocation objects are deleted by ~Session()
	
	// Load the session
	((Project*)pProj)->loadSession(sess);
	
	// Do not update the GUI when loading the editor parts of the initially
	// hidden windows
	m_bUpdateGUI = false;
	
	for (FileLocation* pLoc : std::as_const(sess.fllOpenFiles)) {
		if (QFile::exists(pLoc->m_sPath)) {
			pPage = addEditor(pLoc->m_sPath);
			if (pPage != nullptr)
				pPage->setCursorPos(pLoc->m_nLine, pLoc->m_nCol);
		}
	}
	
	// Merge the GUI of the visible editor part
	m_bUpdateGUI = true;

	// Set the active editor (or choose a default one)
	// (a session without open files has no default)
	if (m_pEditTabs->findEditorPage(sess.sLastFile, true) == nullptr &&
		!sess.fllOpenFiles.isEmpty()) {
		m_pEditTabs->findEditorPage(sess.fllOpenFiles.last()->m_sPath, true);
	}
	
	qCDebug(lcApp) << "session restored; open files:" << sess.fllOpenFiles.size();
	
	// Reload bookmarks
	m_pEditTabs->setBookmarks(sess.fllBookmarks);	
	
	// Load previously stored queries, call trees and class trees
	const QStringList slBadPages = m_pQueryWidget->loadPages(pProj->getPath(),
		sess.slQueryFiles);
	const QStringList slBadTrees = m_pCallTreeMgr->loadOpenDialogs(
		pProj->getPath(), sess.slCallTreeFiles);
	const QStringList slBadClasses = m_pCallTreeMgr->loadClassDialogs(
		pProj->getPath(), sess.slClassTreeFiles);
	QStringList slUnreadable;
	for (const QString& sName : slBadPages + slBadTrees + slBadClasses) {
		// A file in more than one list was loaded if one of them does not report
		// it. The user must not delete it
		if ((sess.slQueryFiles.contains(sName) && !slBadPages.contains(sName)) ||
			(sess.slCallTreeFiles.contains(sName) &&
			!slBadTrees.contains(sName)) ||
			(sess.slClassTreeFiles.contains(sName) &&
			!slBadClasses.contains(sName))) {
			qCDebug(lcApp) << "not reported, as it was loaded:" << sName;
			continue;
		}

		slUnreadable += sName;
	}

	// From now on, closing the project stores its session again
	m_bSessionPending = false;

	slUnreadable.removeDuplicates();
	if (slUnreadable.isEmpty())
		return;
	
	// The next session does not list these files: this is the only message
	qCWarning(lcApp) << "saved pages not restored:" << slUnreadable.size()
		<< slUnreadable;
	LoadErrorDlg dlg(pProj->getPath(), slUnreadable, this);
	dlg.exec();
}

/**
 * Shows or hides the query dock window.
 * This function is only called internally, not as a result of a user's
 * workspace action (e.g., clicking the "Show/Hide Query Window" toolbar
 * button). Therefore it does not reflect the user's preference, which is
 * kept through the m_bHideQueryOnSelection variable.
 * @param	bShow	true to show the window, false to hide it
 */
void KScope::toggleQueryWindow(bool bShow)
{
	// Remember the user's preferences
	if (bShow)
		m_bHideQueryOnSelection = m_pQueryDock->isHidden();
	else
		m_bHideQueryOnSelection = false;
	
	// Change the visibility state of the widget (the menu command follows)
	m_pQueryDock->setVisible(bShow);
	qCDebug(lcApp) << "query window" << bShow << "hide on selection"
		<< m_bHideQueryOnSelection;
}

/**
 * Parses the positional command-line arguments.
 * The command line may contain one of the following options:
 * 1. A project file (named cscope.proj)
 * 2. A Cscope cross-reference database
 * 3. A list of source files
 * @param	slArgs	The positional command-line arguments
 */
void KScope::parseCmdLine(const QStringList& slArgs)
{
	QFileInfo fi;

	// Loop over all arguments
	for (const QString& sArg : slArgs) {
		// Verify the argument is a file or directory name
		fi.setFile(sArg);
		if (!fi.exists()) {
			qCWarning(lcApp) << "ignoring missing argument" << sArg;
			continue;
		}
		
		// Relative paths refer to the current directory of this process only,
		// but the path of a database is stored for the next start
		const QString sPath = QDir::cleanPath(fi.absoluteFilePath());
		qCDebug(lcApp) << "command-line argument" << sArg << "path" << sPath;
			
		// Handle the current argument
		if (fi.isFile()) {
			if (fi.fileName() == "cscope.proj") {
				// Open a project file
				openProject(fi.absolutePath());
				return;
			} else if (openCscopeOut(sPath)) {
				// Opened the file as a cross-reference database
				return;
			} else {
				// Assume this is a source file
				slotShowEditor(sPath, 0);
			}
		} else if (fi.isDir()) {
			// Treat the given path as a project directory
			openProject(sPath);
			return;
		}
	}
}

/**
 * Delivers the result of the start-up check of the tools, which the constructor
 * has made (checkTools()): shows the progress in the status bar, and
 * the result through slotCscopeVerified(), from the event loop.
 * main() calls it after the project given on the command line was opened.
 */
void KScope::verifyCscope()
{
	statusBar()->showMessage(i18n("Verifying Cscope installation..."));
	QMetaObject::invokeMethod(this, &KScope::slotCscopeVerified,
		Qt::QueuedConnection);
}

/**
 * Initialises the CscopeTool class with the current project arguments,
 * and creates an object used for rebuilding the symbol database.
 */
void KScope::initCscope()
{
	ProjectBase* pProj;
	
	// Delete the current object, if one exists
	if (m_pCscopeBuild)
		delete m_pCscopeBuild;

	// Initialise CscopeTool
	pProj = m_pProjMgr->curProject();
	CscopeTool::init(pProj->getPath(), pProj->getArgs());
	ClassIndex::setProject(pProj->getPath(), pProj->isTemporary());

	// Create a persistent Cscope process
	m_pCscopeBuild = new CscopeTool();

	// Show build progress information in the main status bar
	connect(m_pCscopeBuild, &CscopeTool::progress, this,
		&KScope::slotBuildProgress);
	connect(m_pCscopeBuild, &CscopeTool::buildInvIndex, this,
		&KScope::slotBuildInvIndex);
	connect(m_pCscopeBuild, &CscopeTool::finished, this,
		&KScope::slotBuildFinished);
	connect(m_pCscopeBuild, &CscopeTool::aborted, this,
		&KScope::slotBuildAborted);

	// Collect missing files until the end of the build
	connect(m_pCscopeBuild, &CscopeTool::fileNotFound, this,
		[this](const QString& sPath) { m_slNotFound.append(sPath); });

	// Show errors in a modeless dialogue
	connect(m_pCscopeBuild, &CscopeTool::error, this,
		&KScope::slotCscopeError);
}

/**
 * Closes the active project.
 * Closing a project involves closing all of the editor windows (prompting
 * the user for unsaved changes); terminating the Cscope process; and further
 * clean-up of the project's data.
 */
bool KScope::slotCloseProject()
{
	ProjectBase* pProj;
	Project::Session sess;
	
	// Do nothing if no project is open
	pProj = m_pProjMgr->curProject();
	if (!pProj)
		return true;
	
	// All FileLocation objects are deleted by ~Session()
	
	// Close all open editor pages
	if (m_pEditTabs->count() > 0) {
		// Save session information for persistent projects
		if (!pProj->isTemporary()) {
			// Images are not part of the session
			if (EditorPage* pPage = m_pEditTabs->getCurrentPage())
				sess.sLastFile = pPage->getFilePath();
			m_pEditTabs->getOpenFiles(sess.fllOpenFiles);
			m_pEditTabs->getBookmarks(sess.fllBookmarks);
		}
		
		if (!m_pEditTabs->removeAllPages())
			return false;
	}
	
	// The files that were found belong to this project
	stopDirScan();
	
	// So does a build that has not started yet
	m_timerRebuild.stop();
	m_bRebuildDB = false;
	m_bClassBuild = false;
	m_pClassIndex->cancel();
	
	// A session that was not restored yet stays as it is: the windows are empty
	const bool bStoreSession = !pProj->isTemporary() && !m_bSessionPending;
	if (m_bSessionPending)
		qCDebug(lcApp) << "session not stored, as it was not restored yet";
	m_bSessionPending = false;
	
	// The windows with the results of cscope belong to this project, too
	clearCscopeResults();

	// Disable project-related actions
	m_pActions->slotEnableProjectActions(false);
	m_pFileView->setUpdateEnabled(false);
	
	// Destroy the make dialogue
	if (m_pMakeDlg != nullptr) {
		// Save session information for persistent projects
		if (!pProj->isTemporary()) {
			sess.sMakeCmd = m_pMakeDlg->getCommand();
			sess.sMakeRoot = m_pMakeDlg->getDir();
		}
		
		delete m_pMakeDlg;
		m_pMakeDlg = nullptr;
	}
	
	// Save session information for persistent projects
	if (bStoreSession) {
		m_pQueryWidget->savePages(pProj->getPath(), sess.slQueryFiles);
		m_pCallTreeMgr->saveOpenDialogs(pProj->getPath(), sess.slCallTreeFiles);
		m_pCallTreeMgr->saveClassDialogs(pProj->getPath(),
			sess.slClassTreeFiles);
	}
		
	// Close all query pages, call trees and class trees
	m_pQueryWidget->slotCloseAll();
	m_pCallTreeMgr->closeAll();
	
	// Store session information for persistent projects
	if (bStoreSession)
		((Project*)pProj)->storeSession(sess);
	
	// Close the project in the project manager, and terminate the Cscope
	// process
	m_pProjMgr->close();
	delete m_pCscopeBuild;
	m_pCscopeBuild = nullptr;
	ClassIndex::setProject(QString(), false);
	setCaption(QString());

	// Clear the contents of the file list
	m_pFileView->clear();
	setSourceRoot(QString());

	// Reset queried symbols history
	SymbolDlg::resetHistory();
	SearchResultsDlg::resetHistory();
	
    // Remove any remaining status bar messages
    statusBar()->showMessage("");
    
	return true;
}

/**
 * Handles the "Edit->Edit in External Editor" menu command.
 * Invokes an external editor for the current file and line number.
 */
void KScope::slotExtEdit()
{
	startExtEditor(m_sCurFilePath, m_nCurLine);
}

/**
 * Starts the external editor.
 * @param	sPath	The path of the file to edit
 * @param	nLine	The line for the cursor, starting at 1
 */
void KScope::startExtEditor(const QString& sPath, int nLine)
{
	// Create the command line for the external editor	
	const QString sCmdLine = extEditorCommand(Config().getExtEditor(), sPath,
		nLine);
	
	// Run the external editor through the shell
	if (!QProcess::startDetached(QStringLiteral("/bin/sh"),
		{QStringLiteral("-c"), sCmdLine})) {
		qCWarning(lcApp) << "cannot start the external editor:" << sCmdLine;
		return;
	}
	
	qCDebug(lcApp) << "external editor started:" << sCmdLine;
}

/**
 * Builds the shell command line that runs the external editor.
 * %F in the template is replaced by the file path, quoted for the shell, and
 * %L by the line number. Quoting keeps a path with spaces or shell syntax
 * (such as $(...) or ;) a single argument instead of running it as a
 * command. The template is scanned once, so a %L or %F inside the inserted path is kept as it is.
 * @param	sTemplate	The configured external editor command
 * @param	sFilePath	The path of the file to edit
 * @param	nLine		The line number of the cursor
 * @return	The command line, for /bin/sh -c
 */
QString KScope::extEditorCommand(const QString& sTemplate,
	const QString& sFilePath, int nLine)
{
	QString sCmdLine;
	qsizetype i;
	
	sCmdLine.reserve(sTemplate.size() + sFilePath.size());
	for (i = 0; i < sTemplate.size(); i++) {
		if (sTemplate[i] == QLatin1Char('%') && i + 1 < sTemplate.size()) {
			if (sTemplate[i + 1] == QLatin1Char('F')) {
				sCmdLine += KShell::quoteArg(sFilePath);
				i++;
				continue;
			}
			
			if (sTemplate[i + 1] == QLatin1Char('L')) {
				sCmdLine += QString::number(nLine);
				i++;
				continue;
			}
		}
		
		sCmdLine += sTemplate[i];
	}
	
	return sCmdLine;
}

/**
 * Handles the "Edit->Complete Symbol" menu command.
 * Creates a list of possible completions for the symbol currently under the
 * cursor.
 */
void KScope::slotCompleteSymbol()
{
	EditorPage* pPage;
	
	pPage = m_pEditTabs->getCurrentPage();
	if (pPage != nullptr && cscopeReady("symbol completion"))
		pPage->slotCompleteSymbol();
}

/**
 * Handles the "Help->Show Welcome Message..." menu command.
 * Displays the "Welcome" dialogue.
 */
void KScope::slotShowWelcome()
{
	WelcomeDlg dlg;

	// The message is modal, so a handbook window opened from it can only be
	// used as its child
	connect(&dlg, &WelcomeDlg::handbookRequested, this,
		[this, &dlg](const QString& sPage) {
			if (showHandbook(&dlg))
				m_pHandbookDlg->showPage(sPage);
		});
	dlg.exec();

	// Keep the handbook open after the message is closed
	if (m_pHandbookDlg && m_pHandbookDlg->isVisible())
		showHandbook(this);
}

/**
 * Handles the "Help->KScope Handbook" menu command.
 */
void KScope::slotHelpContents()
{
	showHandbook(this);
}

/**
 * Shows the installed Markdown handbook in a HandbookDlg window; an open window
 * is raised instead of creating a second one. If the handbook is not installed,
 * a message box names the directories that were searched.
 * @param	pParent	The window the handbook belongs to
 * @return	true if the handbook is shown, false if it is not installed
 */
bool KScope::showHandbook(QWidget* pParent)
{
	if (m_pHandbookDlg) {
		if (m_pHandbookDlg->parentWidget() != pParent) {
			const QPoint ptPos = m_pHandbookDlg->pos();
			m_pHandbookDlg->setParent(pParent, m_pHandbookDlg->windowFlags());
			m_pHandbookDlg->move(ptPos);
		}

		m_pHandbookDlg->show();
		m_pHandbookDlg->raise();
		m_pHandbookDlg->activateWindow();
		return true;
	}

	QString sIndex = HandbookDlg::locateIndex();
	if (sIndex.isEmpty()) {
		QMessageBox::warning(pParent, i18n("KScope2 Handbook"),
			i18n("The KScope2 handbook is not installed.\nIt is searched for as "
				"kscope2/handbook/index.md in:\n%1",
				DataFiles::directories().join(QLatin1Char('\n'))));
		return false;
	}

	m_pHandbookDlg = new HandbookDlg(sIndex, pParent);
	m_pHandbookDlg->show();
	qCDebug(lcApp) << "handbook opened:" << sIndex;
	return true;
}

/**
 * Handles the "Edit->Go To Tag" menu command.
 * Sets the cursor to the edit box of the current tag list.
 */
void KScope::slotGotoTag()
{
	EditorPage* pPage;
	
	pPage = m_pEditTabs->getCurrentPage();
	if (pPage)
		pPage->setTagListFocus();
}

/**
 * Ends the start-up check of the tools (see verifyCscope()): builds a database
 * that waited for it, and opens the preferences on the tools that failed, unless
 * the first-run preferences have shown them already. Then shows the messages of
 * tools that were refused before.
 */
void KScope::slotCscopeVerified()
{
	bool bFailed = false;

	statusBar()->showMessage(i18n("Verifying Cscope installation...Done"), 3000);
	m_bCscopeVerified = true;

	for (BaseTool::Kind kind : {BaseTool::Cscope, BaseTool::Ctags,
		BaseTool::Dot}) {
		const bool bAvailable = BaseTool::isAvailable(kind);
		qCDebug(lcApp) << "start-up check:" << BaseTool::toolName(kind)
			<< (bAvailable ? "passed" : "failed");
		bFailed = bFailed || !bAvailable;
	}

	// Build the database, if required
	if (BaseTool::isAvailable(BaseTool::Cscope))
		runPostponedRebuild();
	else if (m_bRebuildDB)
		qCDebug(lcApp) << "postponed build skipped: Cscope has not passed its check";

	// The class data, unless the build above has started it already
	if (m_bClassBuild)
		buildClassData("tools checked");

	if (bFailed && !m_bStartupConfigShown) {
		configure(true);
		return;
	}

	showPendingToolMessages();
}

/**
 * Tells the user that a tool has not passed its check, so the action that needed
 * it did not run. Cscope is reported each time, Ctags and Dot once per run (their
 * runs are not started by the user). The message waits while the preferences are
 * open and until the start-up check has ended.
 * This slot is called (queued) by the handler of BaseTool.
 * @param	kind	The tool that was refused
 */
void KScope::slotToolUnavailable(BaseTool::Kind kind)
{
	QString sMsg;

	if ((kind == BaseTool::Ctags && m_bCtagsReported) ||
		(kind == BaseTool::Dot && m_bDotReported)) {
		return;
	}

	if (m_bConfiguring || !m_bCscopeVerified) {
		qCDebug(lcApp) << "message waits:" << BaseTool::toolName(kind);
		m_nPendingTools |= 1u << kind;
		return;
	}

	switch (kind) {
	case BaseTool::Cscope:
		sMsg = i18n("Configure Cscope first: Settings > Configure KScope2 > "
			"Programmes.");
		break;

	case BaseTool::Ctags:
		m_bCtagsReported = true;
		sMsg = i18n("Configure Ctags first: Settings > Configure KScope2 > "
			"Programmes.");
		break;

	case BaseTool::Dot:
		m_bDotReported = true;
		sMsg = i18n("Configure Dot first: Settings > Configure KScope2 > "
			"Programmes.");
		break;
	}

	QMessageBox::warning(this, i18n("KScope2"), sMsg);
}

/**
 * Tells the user why a class query did not run.
 * This slot is called (queued) by the handler of ClassIndex, once for each query.
 * @param	status	What is missing
 */
void KScope::slotClassDataNotReady(ClassIndex::Status status)
{
	QString sMsg;

	switch (status) {
	case ClassIndex::Ready:
		return;

	case ClassIndex::NoCtags:
		sMsg = i18n("Configure Ctags first: Settings > Configure KScope2 > "
			"Programmes.");
		break;

	case ClassIndex::OldCtags:
		sMsg = i18n("Queries about classes need Universal Ctags. Select it in "
			"Settings > Configure KScope2 > Programmes.");
		break;

	case ClassIndex::NoData:
		sMsg = i18n("This project has no class data yet. Build it with Cscope > "
			"Rebuild database.");
		break;

	case ClassIndex::Building:
		sMsg = i18n("The class data of this project is being built. Try again in a "
			"moment.");
		break;

	case ClassIndex::Temporary:
		sMsg = i18n("There is no class data for a project that was opened from a "
			"cscope.out file.");
		break;
	}

	qCDebug(lcApp) << "class query refused:" << status;
	QMessageBox::warning(this, i18n("KScope2"), sMsg);
}

/**
 * Shows the messages of the tools that were refused while the messages had to
 * wait (see slotToolUnavailable()). A tool that has passed a check since then,
 * such as one fixed in the preferences, gets no message.
 */
void KScope::showPendingToolMessages()
{
	const uint nPending = m_nPendingTools;

	m_nPendingTools = 0;
	for (BaseTool::Kind kind : {BaseTool::Cscope, BaseTool::Ctags,
		BaseTool::Dot}) {
		if (!(nPending & (1u << kind)))
			continue;

		if (BaseTool::isAvailable(kind)) {
			qCDebug(lcApp) << "waiting message dropped, the tool works now:"
				<< BaseTool::toolName(kind);
			continue;
		}

		slotToolUnavailable(kind);
	}
}

/**
 * Checks whether Cscope may run for an action of the user. If not, the user is
 * told (through the handler of BaseTool) and the action must not run.
 * @param	szAction	The action, for the log
 * @return	true if Cscope has passed its check, false otherwise
 */
bool KScope::cscopeReady(const char* szAction)
{
	if (BaseTool::ensureAvailable(BaseTool::Cscope))
		return true;

	qCWarning(lcApp) << "action refused, Cscope has not passed its check:"
		<< szAction;
	return false;
}

/**
 * Checks whether a query of the user can run. If not, the user is told, and
 * nothing must change.
 * @param	nType	The type of the query (@see SymbolDlg)
 * @return	true if Cscope or the class data, whichever the query needs, is
 *			available, false otherwise
 */
bool KScope::queryReady(uint nType)
{
	qCDebug(lcApp) << "query requested, type" << nType;
	
	// The hierarchy is no query itself, but runs these
	const uint nQueryType = nType == SymbolDlg::ClassTree ?
		uint(ClassQuery::Children) : SymbolDlg::getQueryType(nType);
	if (QueryViewDriver::ensureSource(nQueryType))
		return true;

	qCWarning(lcApp) << "query refused, type" << nType;
	return false;
}

/**
 * Builds the database if that had to wait for the verification of Cscope.
 */
void KScope::runPostponedRebuild()
{
	if (!m_bRebuildDB)
		return;

	m_bRebuildDB = false;
	rebuildDB();
}

/**
 * Handles the "Project->Make..." menu command.
 * Displays the make dialogue.
 */
void KScope::slotProjectMake()
{
	QString sCmd, sDir;
	
	// Create the make dialogue, if it does not exist
	if (m_pMakeDlg == nullptr) {
		// Create the dialogue
		m_pMakeDlg = new MakeDlg();
		
		// Set make parameters for this project
		m_pProjMgr->curProject()->getMakeParams(sCmd, sDir);
		m_pMakeDlg->setCommand(sCmd);
		m_pMakeDlg->setDir(sDir);
		
		// Show the relevant source location when an error link is clicked
		connect(m_pMakeDlg, &MakeDlg::fileRequested, this,
			&KScope::slotShowEditor);
		
		// Show the dialogue
		m_pMakeDlg->show();
	}
	else if (m_pMakeDlg->isVisible()) {
		// The dialogue exists, and is visible, just raise it
		m_pMakeDlg->raise();
		m_pMakeDlg->activateWindow();
	}
	else {
		// The dialogue exists but is closed, show it
		m_pMakeDlg->show();
	}
}

/**
 * Handles the "Project->Remake..." menu command.
 * Displays the make dialogue and runs the make command.
 */
void KScope::slotProjectRemake()
{
	// Make sure the make dialogue exists and is displayed
	slotProjectMake();
	
	// Run the make command
	m_pMakeDlg->slotMake();
}

/**
 * Takes the entries of the editor out of the "Bookmarks" menu.
 * They belong to the editor, so none is deleted.
 */
void KScope::clearBookmarksMenu()
{
	if (!m_pBookmarksMenu)
		return;

	for (const QPointer<QAction>& pAction : std::as_const(m_listBookmarkActions)) {
		if (pAction)
			m_pBookmarksMenu->removeAction(pAction);
	}
	m_listBookmarkActions.clear();
}

/**
 * Fills the "Bookmarks" menu with the commands and bookmarks of the current
 * editor, if any, when the menu is about to be shown.
 * The menu is not cleared when it is closed: a desktop with a global menu bar
 * may run the chosen entry after that.
 */
void KScope::slotFillBookmarksMenu()
{
	if (!m_pBookmarksMenu)
		return;

	// Must come first: the editor deletes old entries when asked for new ones
	clearBookmarksMenu();

	EditorPage* pPage = m_pEditTabs->getCurrentPage();
	if (pPage == nullptr)
		return;

	const QList<QAction*> listActions = pPage->getBookmarkActions();
	for (QAction* pAction : listActions) {
		m_pBookmarksMenu->insertAction(m_pBookmarksSeparator, pAction);
		m_listBookmarkActions.append(pAction);
	}
	qCDebug(lcApp) << "bookmarks menu filled:" << listActions.size()
		<< "editor entries";
}

/**
 * Handles the "Bookmarks->Global Bookmarks" menu command.
 * Displays a dialogue with the set of all bookmarks currently set in this
 * project.
 */
void KScope::slotShowBookmarks()
{
	BookmarksDlg dlg;
	QString sPath;
	uint nLine;
	
	// Load the bookmark list
	m_pEditTabs->showBookmarks(dlg.getView());
	
	// Show the dialogue
	if (dlg.exec() != QDialog::Accepted)
		return;
	
	// Go to the selected bookmark
	dlg.getBookmark(sPath, nLine);
	slotShowEditor(sPath, nLine);
}

/**
 * Prompts the user for a symbol to query.
 * Shows a dialog with a line edit widget, where the user can enter a symbol
 * on which to query Cscope. The meaning of the symbol depends on the type of
 * query.
 * @param	nType	The requested type of query (may be changed in the
 *					dialogue)
 * @param	sSymbol	Holds the requested symbol, upon successful return
 * @param	bPrompt	If false, the user is prompted only if a symbol cannot be
 *					determined automatically
 * @return	true if the user hs enetered a symbol, false otherwise
 */
bool KScope::getSymbol(uint& nType, QString& sSymbol, bool& bCase,
	bool bPrompt)
{
	EditorPage* pPage;
	QString sSuggested;
	
	// Set the currently selected text, if any
	if ((pPage = m_pEditTabs->getCurrentPage()) != nullptr)
		sSuggested = pPage->getSuggestedText();

	// Return if a symbol was found, and prompting is turned off
	if (!sSuggested.isEmpty() && !bPrompt) {
		sSymbol = sSuggested;
		return true;
	}
	
	// Show the symbol dialogue
	sSymbol = SymbolDlg::promptSymbol(this, nType, sSuggested, bCase);

	// Cannot accept empty strings
	if (sSymbol.isEmpty())
		return false;
	
	return true;
}

/**
 * Sets the source root in all widgets that show files: the file tree, and the
 * lists that show paths relative to the root.
 * @param	sRoot	The source root of the project, or an empty string if no
 *					project is open
 */
void KScope::setSourceRoot(const QString& sRoot)
{
	qCDebug(lcApp) << "source root:" << sRoot;
	m_pFileView->setRoot(sRoot);
	QueryView::setSourceRoot(sRoot);
}

/**
 * Opens a file in a new editor tab.
 * If an editor page already exists for the requested file, it is selected.
 * Otherwise, a new page is created, and the requested file is loaded.
 * @param	sFilePath	The path of the file to open
 * @return	A pointer to the found or newly created editor page
 */
EditorPage* KScope::addEditor(const QString& sFilePath)
{
	EditorPage* pPage;
	QString sAbsFilePath;
	ProjectBase* pProj;
	
	// If the file name is given using a relative path, we need to convert
	// it to an absolute one. Editors are found by comparing paths, so clean
	// absolute paths, too
	pProj = m_pProjMgr->curProject();
	sAbsFilePath = QDir::cleanPath(pProj ?
		ProjectBase::absolutePath(sFilePath, pProj->getSourceRoot()) :
		sFilePath);
	if (!sFilePath.startsWith('/')) {
		qCDebug(lcApp) << "relative path" << sFilePath << "resolved to"
			<< sAbsFilePath;
	}
	
	// Do not open a new editor if one exists for this file
	pPage = m_pEditTabs->findEditorPage(sAbsFilePath);
	if (pPage != nullptr)
		return pPage;

	// Create a new page
	pPage = createEditorPage();	
	if (pPage == nullptr) {
		qCWarning(lcApp) << "no editor page for" << sAbsFilePath;
		return nullptr;
	}
				
	// Open the requested file
	pPage->open(sAbsFilePath);
	
	return pPage;
}

/**
 * Creates a new editor page, and adds it to the editors tab widget.
 * @return	A pointer to the new page
 */
EditorPage* KScope::createEditorPage()
{
	KTextEditor::Document* pDoc;
	EditorPage* pPage;
	QMenu* pMenu;
	ProjectBase* pProj;
	
	// Load a new document part
	pDoc = m_pEditMgr->add();
	if (pDoc == nullptr) {
		// Tell the user once; the reason is logged by the editor manager
		if (!m_bEditorErrorShown) {
			m_bEditorErrorShown = true;
			QMessageBox::critical(this, i18n("KScope2"),
				i18n("Files cannot be opened: no text editor component "
				"is available.\nPlease check the KTextEditor (Kate) "
				"installation."));
		}
		
		return nullptr;
	}

	// Create the new editor page
	pMenu = qobject_cast<QMenu*>(guiFactory()->container(
		Config().getEditorPopupName(), this));
	if (pMenu == nullptr) {
		qCWarning(lcApp) << "XMLGUI container missing:"
			<< Config().getEditorPopupName();
	}
	pPage = new EditorPage(pDoc, pMenu, m_pEditTabs);
	m_pEditTabs->addEditorPage(pPage);

	// Show the file's path in the main title
	connect(pPage, &EditorPage::fileOpened, this, &KScope::slotFileOpened);

	// Show cursor position in the status bar. A page that is not the current
	// one reports its position, too, when its file is saved
	connect(pPage, &EditorPage::cursorPosChanged, this,
		[this, pPage](uint nLine, uint nCol) {
			if (pPage == m_pEditTabs->getCurrentPage())
				slotShowCursorPos(nLine, nCol);
		});
	
	// Rebuild the database after a file has changed
	connect(pPage, &EditorPage::fileSaved, this, &KScope::slotFileSaved);

	// Store the tag list sort order and width chosen in this editor
	connect(pPage, &EditorPage::tagSortOrderChanged, this,
		[](int nColumn, Qt::SortOrder order) {
			Config().setCtagSortOrder(
				KScopeConfig::columnToCtagSort(nColumn, order));
		});
	connect(pPage, &EditorPage::layoutSizesChanged, this,
		[](const QList<int>& listSizes) { Config().setEditorSizes(listSizes); });
	connect(pPage, &EditorPage::previewSizesChanged, this,
		[](const QList<int>& listSizes) {
			Config().setMarkdownPreviewSizes(listSizes);
		});

	// Follow links in the preview. The preview must finish handling the click
	// first, as another tab becomes the current one
	connect(pPage, &EditorPage::linkRequested, this, &KScope::slotOpenLink,
		Qt::QueuedConnection);
	
	// Handle file drops
	connect(pPage, &EditorPage::filesDropped, this, &KScope::slotDropEvent);

	// Apply per-project configuration
	pProj = m_pProjMgr->curProject();
	if (pProj && pProj->getTabWidth() > 0)
		pPage->setTabWidth(pProj->getTabWidth());
	
	return pPage;
}
	
/**
 * @return	true if database auto-rebuild is enabled for the current project,
 *			false otherwise
 */
inline bool KScope::isAutoRebuildEnabled()
{
	ProjectBase* pProj;
	
	pProj = m_pProjMgr->curProject();
	return (pProj && pProj->getAutoRebuildTime() >= 0);
}

/**
 * Deletes an editor page after it has been removed.
 * The document object associated with the page is removed from the part 
 * manager, and the view object is removed from the GUI manager.
 * This slot is connected to the editorRemoved() signal of the EditorTabs 
 * object.
 * @param	pPage	The editor page to delete
 */
void KScope::slotDeleteEditor(EditorPage* pPage)
{
	guiFactory()->removeClient(pPage->getView());
	m_pEditMgr->remove(pPage->getDocument());
	delete pPage;
	updateConfigureEditor();
}

/**
 * Removes from the actions of an editor the shortcuts that KScope uses.
 * Two enabled actions with the same shortcut are ambiguous, and neither of them
 * runs. The editor's actions keep their menu entries.
 * @param	pClient	The GUI client of the editor, already added to the factory
 */
void KScope::dropEditorShortcuts(KXMLGUIClient* pClient)
{
	QSet<QKeySequence> setKeys;
	
	for (const QAction* pAction : actionCollection()->actions()) {
		for (const QKeySequence& key : pAction->shortcuts())
			setKeys.insert(key);
	}
	
	for (QAction* pAction : pClient->actionCollection()->actions()) {
		QList<QKeySequence> listKeys = pAction->shortcuts();
		const qsizetype nRemoved = listKeys.removeIf(
			[&setKeys](const QKeySequence& key) {
				return setKeys.contains(key);
			});
		if (nRemoved > 0) {
			qCDebug(lcApp) << "editor action" << pAction->objectName()
				<< "loses a shortcut used by KScope; left:" << listKeys;
			pAction->setShortcuts(listKeys);
		}
	}
	
	// Parts of the editor can be clients of their own
	for (KXMLGUIClient* pChild : pClient->childClients())
		dropEditorShortcuts(pChild);
}

/**
 * Gives the "Configure Editor" command of an editor the shortcut that the user
 * has set for the one of KScope, which is hidden while the menus of the editor
 * are merged. Hidden commands do not react to their shortcuts.
 * @param	pClient	The GUI client of the editor, after dropEditorShortcuts()
 */
void KScope::shareConfigureShortcut(KXMLGUIClient* pClient)
{
	const QAction* pOwn = actionCollection()->action(
		QStringLiteral("options_configure_editor"));
	QAction* pEditor = pClient->actionCollection()->action(
		QStringLiteral("set_confdlg"));

	if (pOwn == nullptr || pEditor == nullptr) {
		qCWarning(lcApp) << "no command to configure the editor";
		return;
	}
	if (pOwn->shortcuts().isEmpty())
		return;

	pEditor->setShortcuts(pOwn->shortcuts() + pEditor->shortcuts());
	qCDebug(lcApp) << "shortcuts to configure the editor:"
		<< pEditor->shortcuts();
}

/**
 * Shows the "Configure Editor" command of KScope if the menus of no editor are
 * merged, which have their own one: there is no current editor, or its menus are
 * not merged yet (m_bUpdateGUI).
 */
void KScope::updateConfigureEditor()
{
	EditorPage* pPage = m_pEditTabs->getCurrentPage();

	m_pActions->showConfigureEditor(pPage == nullptr ||
		!guiFactory()->clients().contains(pPage->getView()));
}

/**
 * Sets an editor part as active when its owner tab is chosen.
 * Whenever a different editor tab is chosen, its editor part should become
 * the active part. This means that this part's GUI is merged with the
 * application's, and that it responds to actions.
 * @param	pOldPage	The editor page that has ceased to be active
 * @param	pNewPage	The newly chosen editor page
 */
void KScope::slotChangeEditor(EditorPage* pOldPage, EditorPage* pNewPage)
{
	KXMLGUIFactory* pFactory = guiFactory();
	
	// The menu must not hold entries of an editor that is not the current one
	clearBookmarksMenu();
	
	// Remove the current GUI
	if (pOldPage)
		pFactory->removeClient(pOldPage->getView());

	// Create the GUI of the new editor
	if (m_bUpdateGUI && pNewPage) {
		pFactory->addClient(pNewPage->getView());
		dropEditorShortcuts(pNewPage->getView());
		shareConfigureShortcut(pNewPage->getView());
		m_sCurFilePath = pNewPage->getFilePath();
		setCaption(m_pProjMgr->getProjName() + " - " + m_sCurFilePath);
	}
	
	// Enable/disable file-related actions, if necessary
	if (pOldPage && !pNewPage)
		m_pActions->slotEnableFileActions(false);
	else if (!pOldPage && pNewPage) {
		m_pActions->slotEnableFileActions(true);
		m_pActions->enableExtEditor(Config().useExtEditor());
	}
	updateConfigureEditor();
}

/**
 * Opens an editor for the given file and sets the cursor to the beginning of 
 * the requested line.
 * @param	sFilePath	The full path of the file to open for editing
 * @param	nLine		The number of the line on which to position the
 *						cursor, or 0 to maintain the cursor in its current
 *						position (which does not affect the position history)
 */
void KScope::slotShowEditor(const QString& sFilePath, uint nLine)
{
	EditorPage* pPage;

	// Save current position in the position history
	if (nLine != 0 && (pPage = m_pEditTabs->getCurrentPage())) {
		m_pQueryWidget->addHistoryRecord(m_sCurFilePath, m_nCurLine,
			pPage->getLineContents(m_nCurLine));
	}
	
	// Open the requested file (or select an already-open editor page)
	pPage = addEditor(sFilePath);
	if (pPage == nullptr)
		return;
	
	activateMainWindow();
	
	if (nLine != 0) {
		// Set the cursor to the requested line
		pPage->slotGotoLine(nLine);
	
		// Add the new position to the position history
		m_pQueryWidget->addHistoryRecord(m_sCurFilePath, m_nCurLine,
			pPage->getLineContents(m_nCurLine));
	}
}

/**
 * Makes sure that the main window is visible.
 */
void KScope::activateMainWindow()
{
	raise();
	setWindowState((windowState() & ~Qt::WindowMinimized) | Qt::WindowActive);
	activateWindow();
}

/**
 * Shows an image, read only, in a tab beside the editors.
 * @param	sPath	The full path of the image
 * @return	true if successful, false if the image cannot be read
 */
bool KScope::showImage(const QString& sPath)
{
	if (!m_pEditTabs->showImage(QDir::cleanPath(sPath)))
		return false;

	activateMainWindow();
	return true;
}

/**
 * Shows a file as an image if possible, and opens an editor otherwise.
 * This slot is connected to the treeFileRequested() signal of the file view.
 * @param	sPath	The full path of the file
 */
void KScope::slotOpenFileOrImage(const QString& sPath)
{
	if (ImageFile::canShow(sPath) && showImage(sPath)) {
		qCDebug(lcApp) << "opened as an image:" << sPath;
		return;
	}

	qCDebug(lcApp) << "opened in an editor:" << sPath;
	slotShowEditor(sPath, 0);
}

/**
 * Opens the target of a link in the preview of a Markdown file: a file in a tab,
 * and a directory in the file browser of the desktop.
 * @param	sPath	The full path of the file or directory
 */
void KScope::slotOpenLink(const QString& sPath)
{
	const QFileInfo fi(sPath);

	qCDebug(lcApp) << "link requested:" << sPath;
	if (fi.isDir()) {
		openDirectory(fi.absoluteFilePath());
	}
	else if (fi.exists()) {
		slotOpenFileOrImage(sPath);
	}
	else {
		qCWarning(lcApp) << "the target of a link does not exist:" << sPath;
		QMessageBox::warning(this, i18n("KScope2"),
			i18n("The file %1 does not exist.", sPath));
	}
}

/**
 * Shows an image, or a message if it cannot be read.
 * @param	sPath	The full path of the image
 */
void KScope::slotShowImage(const QString& sPath)
{
	if (!showImage(sPath)) {
		QMessageBox::critical(this, i18n("KScope2"),
			i18n("The image cannot be shown: %1", sPath));
	}
}

/**
 * Opens an image in the program that the user has chosen.
 * If there is none, or if it does not start, the user is asked for a program. It
 * is remembered once it has started. No shell is used, so a path with special
 * characters is safe, and a failed start is noticed.
 * @param	sPath	The full path of the image
 */
void KScope::slotOpenImageProgram(const QString& sPath)
{
	QString sProgram = Config().getImageViewer();
	bool bAsk = sProgram.isEmpty();

	while (true) {
		if (bAsk) {
			ImageViewerDlg dlg(sProgram, this);
			if (dlg.exec() != QDialog::Accepted)
				return;

			sProgram = dlg.getProgram();
		}

		if (QProcess::startDetached(sProgram, {sPath})) {
			qCDebug(lcApp) << "image program started:" << sProgram << sPath;
			Config().setImageViewer(sProgram);
			return;
		}

		qCWarning(lcApp) << "cannot start the image program:" << sProgram;
		QMessageBox::critical(this, i18n("KScope2"),
			i18n("Cannot start the program %1.", sProgram));
		bAsk = true;
	}
}

/**
 * Shows the folder of a file in the file browser of the desktop.
 * @param	sPath	The full path of the file
 */
void KScope::slotOpenFolder(const QString& sPath)
{
	openDirectory(QFileInfo(sPath).absolutePath());
}

/**
 * Shows a directory in the file browser of the desktop, or a message if this
 * fails.
 * @param	sDir	The full path of the directory
 */
void KScope::openDirectory(const QString& sDir)
{
	qCDebug(lcApp) << "opening folder" << sDir;
	if (!QDesktopServices::openUrl(QUrl::fromLocalFile(sDir))) {
		qCWarning(lcApp) << "cannot open folder" << sDir;
		QMessageBox::warning(this, i18n("KScope2"),
			i18n("Cannot open the folder %1.", sDir));
	}
}

/**
 * Updates the window title and the status bar when a tab with an image becomes
 * the current one. The path and line of the last editor are kept: an editor
 * reports its position again when it is selected.
 * @param	sPath	The full path of the image
 */
void KScope::slotImageShown(const QString& sPath)
{
	if (!m_bUpdateGUI)
		return;

	setCaption(m_pProjMgr->getProjName() + " - " + sPath);
	m_pCursorLabel->setText(i18n(" Line: N/A Col: N/A "));
}

/**
 * A wrapper around slotShowEditor, that enables auto-hiding of the query
 * widget after a query result has been chosen.
 * This slot is connected to the lineRequested() signal emitted by a QueryPage
 * object.
 * @param	sFilePath	The full path of the file to open for editing
 * @param	nLine		The number of the line on which to position the cursor
 */
void KScope::slotQueryShowEditor(const QString& sFilePath, uint nLine)
{
	// Hide the query window, if it was hidden before a query was initiated
	if (m_bHideQueryOnSelection)
		toggleQueryWindow(false);
	
	// Open an editor at the requested line
	slotShowEditor(sFilePath, nLine);
}

/**
 * Handles the "Go->Position History" menu command.
 * Ensures that the query window is visible, and selects the active history
 * page.
 */
void KScope::slotHistoryShow()
{
	toggleQueryWindow(true);
	m_pQueryWidget->selectActiveHistory();
}

/**
 * Handles the "Filter..." command of the query page menu.
 * Its shortcut also works while the query window is hidden, so the window is shown
 * first. A visible window is left alone, as toggleQueryWindow() would change whether it
 * is hidden after a selection.
 */
void KScope::slotQueryFilter()
{
	qCDebug(lcApp) << "filter query page, window hidden:"
		<< m_pQueryDock->isHidden();
	if (m_pQueryDock->isHidden())
		toggleQueryWindow(true);
	m_pQueryWidget->slotFilterCurrent();
}

/**
 * Handles the "File->New" menu command.
 * Creates an editor page for a new unnamed file.
 */
void KScope::slotNewFile()
{
	EditorPage* pPage;

	// Create the new editor page
	pPage = createEditorPage();
	if (pPage == nullptr) {
		qCWarning(lcApp) << "no editor page for a new file";
		return;
	}
	
	// Mark the page as containing a new file
	pPage->setNewFile();
}

/**
 * Handles the "File->Open" menu command.
 * Prompts the user for file names, and opens each file in a new editor page, or
 * shows it as an image.
 */
void KScope::slotOpenFile()
{
	ProjectBase* pProj;
	QStringList slFiles;
	QStringList::Iterator itr;
	
	// Prompt the user for the file(s) to open.
	pProj = m_pProjMgr->curProject();
	slFiles = QFileDialog::getOpenFileNames(this, i18n("Open Files"),
		pProj ? pProj->getSourceRoot() : QString());
	
	// Open all selected files.
	for (itr = slFiles.begin(); itr != slFiles.end(); ++itr) {
		if (!(*itr).isEmpty())
			slotOpenFileOrImage(*itr);
	}
}

/**
 * Handles the "File->Close" menu command.
 * Closes the currently active editor page.
 */
void KScope::slotCloseEditor()
{
	m_pEditTabs->removeCurrentPage();
}

/**
 * Handles the "Window->Close All" menu command.
 * Closes all open editor pages.
 */
void KScope::slotCloseAllWindows()
{
	m_bUpdateGUI = false;
	m_pEditTabs->removeAllPages();
	m_bUpdateGUI = true;
}

/**
 * Displays error messages from a Cscope process.
 * This slot is connected to the progress() signal emitted by the any
 * Cscope process.
 * @param	sMsg	The error message
 */
void KScope::slotCscopeError(const QString& sMsg)
{
	m_pMsgDlg->addText(sMsg);
}

/**
 * Reports progress information from the Cscope process responsible for
 * rebuilding the cross-reference database.
 * This slot is connected to the progress() signal emitted by the builder
 * process.
 * Progress information is displayed in the status bar.
 * @param	nFiles	The number of files scanned
 * @param	nTotal	The total number of files in the project
 */
void KScope::slotBuildProgress(int nFiles, int nTotal)
{
	QString sMsg;
	
	// Use the progress dialogue, if it exists (first time builds)
	if (m_pProgressDlg) {
		m_pProgressDlg->setValue((nFiles * 100) / nTotal);
		return;
	}
	
	// Show progress information
	sMsg = i18n("Rebuilding the cross reference database...") + " " +
		QString::number((nFiles * 100) / nTotal) + "%";
	statusBar()->showMessage(sMsg);
}

/**
 * Reports to the user that Cscope has started building the inverted index.
 * This slot is connected to the buildInvIndex() signal emitted by the 
 * builder process.
 */
void KScope::slotBuildInvIndex()
{
	if (m_pProgressDlg) {
		m_pProgressDlg->setLabelText(i18n("Please wait while KScope2 builds the "
			"inverted index"));
		m_pProgressDlg->setIdle();
		return;
	}
	
	statusBar()->showMessage(i18n("Rebuilding inverted index..."));
}

/**
 * Informs the user the database rebuild process has finished.
 * This slot is connected to the finished() signal emitted by the builder
 * process.
 */
void KScope::slotBuildFinished(uint)
{
	// Delete the progress dialogue, if it exists (first time builds)
	if (m_pProgressDlg) {
		delete m_pProgressDlg;
		m_pProgressDlg = nullptr;
		showCscopeMissing();
		return;
	}
	
	// Show a message in the status bar
	statusBar()->showMessage(i18n("Rebuilding the cross reference database..."
		"Done!"), 3000);
	showCscopeMissing();
}

/**
 * Shows the files that the last Cscope run could not find. Files of the project
 * that do not exist are listed in a window that can remove them. All others, such
 * as files that cannot be read, are shown in the words of Cscope.
 */
void KScope::showCscopeMissing()
{
	ProjectBase* pProj = m_pProjMgr->curProject();
	FileListCollector files;
	QStringList slUnmatched;
	
	// The end of a build that was killed to start it again: the list belongs to
	// the new one
	if (!pProj || m_pCscopeBuild->isRunning())
		return;
	
	m_slMissing.clear();
	if (!m_slNotFound.isEmpty()) {
		// The list of a temporary project cannot be changed
		if (!pProj->isTemporary())
			pProj->loadFileList(&files);
		m_slMissing = DirScanner::missingEntries(files.m_slFiles, m_slNotFound,
			pProj->getPath(), pProj->getSourceRoot(), &slUnmatched);
	}
	
	qCDebug(lcApp) << "cscope run: files not found" << m_slNotFound.count()
		<< "missing" << m_slMissing.count() << "unmatched"
		<< slUnmatched.count();
	
	if (!slUnmatched.isEmpty()) {
		QStringList slLines;
		for (const QString& sPath : std::as_const(slUnmatched))
			slLines << CscopeTool::notFoundMessage(sPath);
		m_pMsgDlg->addText(slLines.join('\n'));
	}
	
	// Closes the window if there are no files
	updateMissingDlg();
	if (!m_slMissing.isEmpty())
		m_pMissingDlg->show();
}

/**
 * Draws the window with the missing files of the last Cscope run again. Closes it
 * if no files are left, but does not show it.
 */
void KScope::updateMissingDlg()
{
	ProjectBase* pProj = m_pProjMgr->curProject();
	
	m_pMissingDlg->setFiles(m_pProjMgr->getProjName(),
		pProj ? pProj->getSourceRoot() : QString(), m_slMissing);
}

/**
 * Drops the results of the last Cscope run, and closes the windows that show them.
 */
void KScope::clearCscopeResults()
{
	m_slNotFound.clear();
	m_slMissing.clear();
	updateMissingDlg();
	m_pMsgDlg->clear();
}

/**
 * Called if the build process failed to complete.
 * This slot is connected to the aborted() signal emitted by the builder
 * process.
 */
void KScope::slotBuildAborted()
{
	// Delete the progress dialogue, if it exists (first time builds)
	if (m_pProgressDlg) {
		delete m_pProgressDlg;
		m_pProgressDlg = nullptr;
	
		// Display a failure message
		QMessageBox::critical(this, i18n("KScope2"), i18n("The database could not be built.\n"
			"Cross-reference information will not be available for this "
			"project.\n"
			"Please ensure that the Cscope parameters were correctly "
			"entered in the \"Settings\" dialogue."));		
		return;
	}
	
	// Show a message in the status bar
	statusBar()->showMessage(i18n("Rebuilding the cross reference database..."
		"Failed"), 3000);	
}

/**
 * Checks the three tools with the saved paths: a saved path is used as it is, an
 * empty one is looked up by the tool's names. The path found is not saved.
 * @return	The outcome, one per tool in the order of BaseTool::Kind
 */
QList<BaseTool::Result> KScope::checkTools()
{
	CscopeTool cscope;
	CtagsTool ctags;
	DotTool dot;
	QList<BaseTool::Result> listResults;

	const auto check = [&listResults](BaseTool& tool, const QString& sSaved) {
		tool.setPath(sSaved);
		tool.verify();
		listResults << tool.result();
	};

	check(cscope, Config().getCscopePath());
	check(ctags, Config().getCtagsPath());
	check(dot, Config().getDotPath());
	return listResults;
}

/**
 * Passes configuration values to modules that do not read the configuration
 * themselves: the checked program paths, availability and Cscope options to the
 * tool back-ends, and the system profile used for new-project defaults.
 * A tool that failed keeps its path (the saved one), and is not available.
 * @param	listResults	The outcome of a check of the tools (checkTools(), or the
 *						one of the preferences), one per tool
 */
void KScope::applyBackendSettings(const QList<BaseTool::Result>& listResults)
{
	for (const BaseTool::Result& res : listResults) {
		const bool bPassed = res.status == BaseTool::Verified;

		BaseTool::setAvailable(res.kind, bPassed);
		qCDebug(lcApp) << "tool check:" << BaseTool::toolName(res.kind) << "->"
			<< (bPassed ? res.sPath : res.sError);
		switch (res.kind) {
		case BaseTool::Cscope:
			CscopeTool::setProgramPath(res.sPath);
			if (bPassed)
				CscopeTool::setSupArgs(res.nSupArgs);
			break;

		case BaseTool::Ctags:
			CtagsTool::setProgramPath(res.sPath);
			CtagsTool::setClassData(bPassed && res.bClassData);
			break;

		case BaseTool::Dot:
			DotTool::setProgramPath(res.sPath);
			break;
		}
	}
	m_listToolResults = listResults;

	ProjectBase::setFastProfileDefaults(
		Config().getSysProfile() == KScopeConfig::Fast);
}

/**
 * Passes configuration values to the item views, which do not read the
 * configuration themselves: fonts, the file list auto-sort flag, the tag list
 * sort order, the system profile, the call graph settings and the editor
 * settings. The colours are those of the editor theme.
 */
void KScope::applyViewSettings()
{
	const ThemeColors& colors = m_pEditorTheme->colors();
	int nColumn;
	Qt::SortOrder order;

	::FileList::setDefaultPrefs(AppTheme::listPrefs(colors,
		Config().getFont(KScopeConfig::FileList)));
	::FileList::setAutoSortFiles(Config().getAutoSortFiles());
	CtagsList::setDefaultPrefs(AppTheme::listPrefs(colors,
		Config().getFont(KScopeConfig::TagList)));
	KScopeConfig::ctagSortToColumn(Config().getCtagSortOrder(), nColumn, order);
	CtagsList::setDefaultSortOrder(nColumn, order);
	QueryPageBase::setDefaultPrefs(AppTheme::listPrefs(colors,
		Config().getFont(KScopeConfig::QueryWindow)));
	QueryWidget::setBriefCaptions(Config().getUseBriefQueryCaptions());
	SymbolDlg::setFastProfile(Config().getSysProfile() == KScopeConfig::Fast);
	GraphWidget::setDefaultPrefs(AppTheme::graphPrefs(colors,
		Config().getFont(KScopeConfig::Graph)));
	GraphWidget::setOrientation(Config().getGraphOrientation());
	GraphWidget::setMaxNodeDegree(Config().getGraphMaxNodeDegree());
	CallTreeDlg::setDefaultView(Config().getDefGraphView());
	EditorPage::setDefaultPrefs({Config().getReadOnlyMode(),
		Config().getAutoTagHl()});
	EditorPage::setDefaultLayout(Config().getShowTagList(),
		Config().getEditorSizes());
	EditorPage::setDefaultPreview(Config().getShowMarkdownPreview(),
		Config().getMarkdownPreviewSizes());
	EditorManager::setWarnModifiedOnDisk(Config().getWarnModifiedOnDisk());
}

/**
 * Passes the options of the file tree to the file view, which does not read the
 * configuration itself.
 */
void KScope::applyTreeSettings()
{
	m_pFileView->setDirsFirst(Config().getTreeDirsFirst());
	m_pFileView->setShowHidden(Config().getTreeShowHidden());
	m_pFileView->setExtEditorEnabled(Config().useExtEditor());
}

/**
 * Changes the buttons of all toolbars, if the setting has changed since the
 * last time. Otherwise the toolbars are left alone: the user can give a single
 * toolbar another look by right-clicking it.
 */
void KScope::applyToolBarStyle()
{
	if (Config().getToolBarStyle() == m_toolBarStyle)
		return;

	m_toolBarStyle = Config().getToolBarStyle();
	const QList<KToolBar*> listBars = toolBars();
	for (KToolBar* pBar : listBars) {
		switch (m_toolBarStyle) {
		case KScopeConfig::DesktopDefault:
			resetToolBarStyle(pBar);
			break;

		case KScopeConfig::IconsOnly:
			pBar->setToolButtonStyle(Qt::ToolButtonIconOnly);
			break;

		case KScopeConfig::IconsAndText:
			pBar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
			break;
		}
	}

	// KDE Frameworks save the toolbars before the window closes. Store the
	// setting now, too, so that they still agree after a crash.
	setSettingsDirty();
	Config().store();
	qCDebug(lcApp) << "toolbar style" << m_toolBarStyle << "applied to"
		<< listBars.size() << "toolbars";
}

/**
 * Applies the selected user preferences once the "Apply" or "OK" buttons in
 * the preferences dialog is clicked.
 * @param	listResults	The check of the programmes that the dialogue has made
 *						before (PreferencesDlg::toolResults())
 */
void KScope::applyPref(const QList<BaseTool::Result>& listResults)
{
	// Program paths and the system profile may have changed; the dialogue has
	// checked the programmes already
	applyBackendSettings(listResults);

	// A build that waited for a passing Cscope can run now
	if (m_bCscopeVerified && BaseTool::isAvailable(BaseTool::Cscope))
		runPostponedRebuild();

	// The preferences may have brought a Universal Ctags
	if (m_bCscopeVerified &&
		(m_bClassBuild || ClassIndex::status() == ClassIndex::NoData)) {
		buildClassData("preferences applied");
	}

	// So may the fonts and sort settings of the item views
	applyViewSettings();
	
	m_pQueryWidget->applyPrefs();
	m_pFileList->applyPrefs();
	m_pEditTabs->applyPrefs();
	m_pEditMgr->applyPrefs();

	// The defaults also reset the layout of the editor pages. The others follow
	// when they become the current one
	m_pActions->initLayoutActions();
	if (EditorPage* pPage = m_pEditTabs->getCurrentPage())
		pPage->applyDefaultLayout();

	// Enable/disable the external editor menu item. It needs a current editor:
	// an image may be shown
	m_pActions->enableExtEditor(Config().useExtEditor() &&
		m_pEditTabs->getCurrentPage() != nullptr);

	applyToolBarStyle();
	applyTreeSettings();
}

/**
 * Handles the "Settings->Configure Editor..." menu command of KScope, which is
 * shown while no editor offers the same one.
 */
void KScope::slotConfigureEditor()
{
	qCDebug(lcApp) << "editor configuration without an editor";
	m_pEditorTheme->showConfigDialog(this);
}

/**
 * Gives all windows the new theme of the editor.
 * This slot is connected to the changed() signal of the EditorTheme object. The
 * settings have not changed, so the tools are not checked again.
 */
void KScope::slotThemeChanged()
{
	m_pAppTheme->apply(m_pEditorTheme->colors());

	// With automatic selection the editor has selected a theme for the colours
	// of the old one; now that those of the desktop are back, it has another
	m_pEditorTheme->refresh();
	qCDebug(lcApp) << "theme changed:" << m_pEditorTheme->colors().sName
		<< "automatic:" << m_pEditorTheme->colors().bAutomatic;

	applyViewSettings();
	m_pQueryWidget->applyPrefs();
	m_pFileList->applyPrefs();
	m_pEditTabs->applyTagListPrefs();
	m_pCallTreeMgr->applyPrefs();
}

/**
 * Displays the current cursor position, whenever it is moved by the user.
 * This slot is connected to the cursorPosChanged() signal emitted by an
 * EditorPage object.
 * @param	nLine	The new line number
 * @param	nCol	The new column number
 */
void KScope::slotShowCursorPos(uint nLine, uint nCol)
{
	QString sText;
	
	/* Show the line and column numbers. */
	QTextStream(&sText) << " Line: " << nLine << " Col: " << nCol << " ";
	m_pCursorLabel->setText(sText);
	
	/* Store the current line. */
	m_nCurLine = nLine;
}

/**
 * Stores the path of a newly opened file.
 * This slot is connected to the fileOpened() signal emitted by an
 * EditorPage object. A saved file emits it, too, even if its page is not the
 * current one; the current file must not change then.
 * @param	pPage		The page that shows the file
 * @param	sFilePath	The full path of the opened file
 */
void KScope::slotFileOpened(EditorPage* pPage, const QString& sFilePath)
{
	if (pPage != m_pEditTabs->getCurrentPage()) {
		qCDebug(lcApp) << "file opened or saved in the background:"
			<< sFilePath;
		return;
	}

	m_sCurFilePath = sFilePath;
	setCaption(m_pProjMgr->getProjName() + " - " + m_sCurFilePath);
}

/**
 * Compares the file list of the project with the disk, and shows the missing and
 * the new files in a modal dialogue.
 * Returns when the comparison has ended and the dialogue is closed. The comparison
 * runs in a thread; if it takes longer, a window with a Cancel button is shown.
 * New files are not searched if the source root contains the home directory, as
 * this could take very long.
 */
void KScope::checkFileList()
{
	/** The time before the progress window appears, in milliseconds. */
	const int PROGRESS_DELAY = 250;
	
	ProjectBase* pProj;
	FileListCollector files;
	QString sFilter;
	
	pProj = m_pProjMgr->curProject();
	if (!pProj || pProj->isTemporary() || !pProj->loadFileList(&files))
		return;
	
	// A path that is listed twice should be reported once
	files.m_slFiles.removeDuplicates();
	
	const QString sName = m_pProjMgr->getProjName();
	const QString sRoot = pProj->getSourceRoot();
	if (ProjectBase::containsHome(sRoot))
		qCDebug(lcApp) << "file check: new files not searched";
	else
		sFilter = pProj->getFileTypes();
	
	qCDebug(lcApp) << "file check started: root" << sRoot << "types" << sFilter
		<< "listed" << files.m_slFiles.count();
	
	// The scanner is deleted first, as its thread sends signals to the window.
	// A check reports only new files as progress, so no number is shown
	ScanProgressDlg dlgProgress(this);
	DirScanner scanner;
	dlgProgress.m_pText->setText(i18n("Looking for missing and new files..."));
	connect(&dlgProgress, &ScanProgressDlg::cancelled, &scanner,
		&DirScanner::cancel, Qt::DirectConnection);
	connect(&dlgProgress, &QDialog::rejected, &scanner, &DirScanner::cancel,
		Qt::DirectConnection);
	connect(&scanner, &DirScanner::scanDone, &dlgProgress, &QDialog::accept,
		Qt::QueuedConnection);
	scanner.check(pProj->getPath(), sRoot, sFilter, files.m_slFiles);
	
	// Small projects need no window
	if (!scanner.wait(PROGRESS_DELAY)) {
		qCDebug(lcApp) << "file check: progress shown";
		dlgProgress.exec();
		scanner.wait();
	}
	
	if (m_pProjMgr->curProject() != pProj)
		return;
	
	if (scanner.wasCancelled()) {
		qCDebug(lcApp) << "file check cancelled";
		return;
	}
	
	QStringList slMissing = scanner.getMissing();
	QStringList slNew = scanner.getFiles();
	qCDebug(lcApp) << "file check done: missing" << slMissing.count()
		<< "new" << slNew.count();
	if (slMissing.isEmpty() && slNew.isEmpty())
		return;
	
	// The buttons change only the file list, as the build follows later. The
	// dialogue closes when no files are left
	MissingFilesDlg dlg(MissingFilesDlg::ProjectCheck, this);
	const auto showFiles = [&]() {
		dlg.setFiles(sName, sRoot, slMissing, slNew);
	};
	connect(&dlg, &MissingFilesDlg::removeMissingRequested, this, [&]() {
		removeMissing(slMissing, &dlg);
		showFiles();
	});
	connect(&dlg, &MissingFilesDlg::addNewRequested, this, [&]() {
		addNew(slNew, &dlg);
		showFiles();
	});
	showFiles();
	dlg.exec();
	qCDebug(lcApp) << "file check closed: missing" << slMissing.count() << "new"
		<< slNew.count();
}

/**
 * Drops found files that a newer file list has made obsolete: missing files that
 * are not listed any more, and new files that are listed now.
 * @param	slListed	The current file list
 * @param	slMissing	The missing files
 * @param	slNew		The new files
 */
void KScope::dropObsolete(const QStringList& slListed, QStringList& slMissing,
	QStringList& slNew)
{
	const QSet<QString> setListed(slListed.begin(), slListed.end());
	
	slMissing.removeIf([&setListed](const QString& sFile) {
		return !setListed.contains(sFile);
	});
	slNew.removeIf([&setListed](const QString& sFile) {
		return setListed.contains(sFile);
	});
}

/**
 * Removes missing files from the project, after a question. Does not rebuild the
 * database.
 * @param	slMissing	The missing files, as they are listed. Those that exist again
 *						and those that were removed are dropped; after a failure, the
 *						user can try again
 * @param	pParent		The parent widget of the messages
 * @return	true if files were removed, false otherwise
 */
bool KScope::removeMissing(QStringList& slMissing, QWidget* pParent)
{
	ProjectBase* pProj;
	FileListCollector files;
	QString sText;
	
	pProj = m_pProjMgr->curProject();
	if (!pProj || pProj->isTemporary() || slMissing.isEmpty())
		return false;
	
	// Files may be back since the check, for example after mounting a disk
	slMissing.removeIf([pProj](const QString& sFile) {
		return !DirScanner::isMissing(sFile, pProj->getPath(),
			pProj->getSourceRoot());
	});
	if (slMissing.isEmpty()) {
		qCDebug(lcApp) << "missing files exist again";
		statusBar()->showMessage(i18n("The missing files exist again"), 3000);
		return false;
	}
	
	// A build that ends while the question is open can replace the list. Only
	// the files of the question may be removed
	const QStringList slRemove = slMissing;
	
	sText = i18np("Would you like to remove the missing file from the project?",
		"Would you like to remove %1 missing files from the project?",
		slRemove.count());
	pProj->loadFileList(&files);
	files.m_slFiles.removeDuplicates();
	if (slRemove.count() == files.m_slFiles.count()) {
		sText += '\n' + i18n("None of the files of the project was found. Please "
			"check first that the disk with the files is available.");
	}
	
	// The project may be closed while the question is open
	if (QMessageBox::question(pParent, i18n("KScope2"), sText,
		QMessageBox::Yes | QMessageBox::No, QMessageBox::No) !=
		QMessageBox::Yes || m_pProjMgr->curProject() != pProj) {
		return false;
	}
	
	if (!static_cast<Project*>(pProj)->updateFileList(slRemove, {})) {
		qCWarning(lcApp) << "cannot remove missing files";
		QMessageBox::critical(pParent, i18n("KScope2"),
			i18n("Failed to write the file list."));
		return false;
	}
	
	const QSet<QString> setRemoved(slRemove.begin(), slRemove.end());
	slMissing.removeIf([&setRemoved](const QString& sFile) {
		return setRemoved.contains(sFile);
	});
	qCDebug(lcApp) << "missing files removed:" << slRemove.count();
	return true;
}

/**
 * Adds new files to the project. Asks no question, as a dialogue shows the files.
 * Does not rebuild the database.
 * @param	slNew	The paths of the files. Empty afterwards; after a failure, the
 *					user can try again
 * @param	pParent	The parent widget of the messages
 * @return	true if files were added, false otherwise
 */
bool KScope::addNew(QStringList& slNew, QWidget* pParent)
{
	ProjectBase* pProj;
	
	pProj = m_pProjMgr->curProject();
	if (!pProj || pProj->isTemporary() || slNew.isEmpty())
		return false;
	
	if (!static_cast<Project*>(pProj)->updateFileList({}, slNew)) {
		qCWarning(lcApp) << "cannot add new files";
		QMessageBox::critical(pParent, i18n("KScope2"),
			i18n("Failed to write the file list."));
		return false;
	}
	
	qCDebug(lcApp) << "new files added:" << slNew.count();
	slNew.clear();
	return true;
}

/**
 * Sets a timer for rebuilding the database after a file has been saved.
 * This slot is connected to the fileSaved() signal emitted by an EditorPage
 * object.
 * The time period before rebuilding is determined on a per-project basis.
 * @param	sPath	The full path of the modified file that caused this event
 * @param	bIsNew	true if this is a new file, false otherwise
 */
void KScope::slotFileSaved(const QString& sPath, bool bIsNew)
{
	ProjectBase* pProj;
	int nTime;
	
	pProj = m_pProjMgr->curProject();
	if (!pProj)
		return;
	
	// Prompt the user to add this file to the current project
	if (bIsNew && !pProj->isTemporary()) {
		if (QMessageBox::question(this, i18n("KScope2"),
			i18n("Whould you like to add this file to the active project?")) == 
				  QMessageBox::Yes) {
			
			// Add the path to the 'cscope.files' file
			if (!static_cast<Project*>(pProj)->addFile(sPath)) {
				QMessageBox::critical(this, i18n("KScope2"), i18n("Failed to write the file list."));
				return;
			}
			
			// Add the path to the file list widget
			m_pFileList->addItem(sPath);
			
			// Rebuild immediately
			rebuildDB();
			return;
		}
	}
	
	// Get the project's auto-rebuild time
	nTime = pProj->getAutoRebuildTime();
	
	// Do nothing if the time is set to -1
	if (nTime == -1)
		return;
		
	// Check if the file is included in the project (external files should
	// not trigger the timer)
	if (!m_pFileList->findFile(sPath))
		return;
	
	// Rebuild immediately for a time set to 0
	if (nTime == 0) {
		rebuildDB();
		return;
	}

	// Reset the rebuild timer
	m_timerRebuild.setSingleShot(true);
	m_timerRebuild.start(nTime * 1000);
}

/**
 * Handles file drops inside the editors tab widget.
 * Opens all files dropped over the widget.
 * @param	pEvent	Pointer to an object containing the list of dropped files
 */
void KScope::slotDropEvent(QDropEvent* pEvent)
{
	const QMimeData* pData = pEvent->mimeData();
	
	// Only URL lists can be opened
	if (pData == nullptr || !pData->hasUrls())
		return;
		
	// Open all local files in the list
	for (const QUrl& url : pData->urls()) {
		if (url.isLocalFile())
			addEditor(url.toLocalFile());
		else
			qCDebug(lcApp) << "ignoring non-local drop" << url;
	}
}

/**
 * Compares the file list of the project with a directory and its
 * sub-directories, on a thread of its own.
 * This slot is connected to the updateDirRequested() signal of the file tree. It
 * does nothing while another directory is compared.
 * @param	sDir	The full path of the directory
 */
void KScope::slotUpdateDirectory(const QString& sDir)
{
	ProjectBase* pProj;
	FileListCollector files;
	
	pProj = m_pProjMgr->curProject();
	if (!pProj || pProj->isTemporary() || m_pDirScan != nullptr)
		return;
	
	if (!pProj->loadFileList(&files)) {
		qCWarning(lcApp) << "cannot read the file list of" << pProj->getPath();
		QMessageBox::critical(this, i18n("KScope2"),
			i18n("Failed to read the file list."));
		return;
	}
	
	// A path that is listed twice should be reported once
	files.m_slFiles.removeDuplicates();
	
	qCDebug(lcApp) << "update of directory started:" << sDir << "listed"
		<< files.m_slFiles.count();
	
	// Queued signals of a scanner that was stopped are ignored
	m_pDirScan = new DirScanner(this);
	connect(m_pDirScan, &DirScanner::progress, this,
		[this, nId = m_nDirScan](int nFiles) {
			if (nId == m_nDirScan)
				dirScanProgress(nFiles);
		}, Qt::QueuedConnection);
	connect(m_pDirScan, &DirScanner::scanDone, this,
		[this, sDir, nId = m_nDirScan]() {
			if (nId == m_nDirScan)
				dirScanDone(sDir);
		}, Qt::QueuedConnection);
	m_pDirScan->check(pProj->getPath(), pProj->getSourceRoot(),
		pProj->getFileTypes(), files.m_slFiles, sDir);
}

/**
 * Shows the progress of the search for Update Directory.
 * @param	nFiles	The number of files found in the last scanned directory
 */
void KScope::dirScanProgress(int nFiles)
{
	if (m_pDirScanDlg == nullptr) {
		m_pDirScanDlg = new ScanProgressDlg(this);
		connect(m_pDirScanDlg, &ScanProgressDlg::cancelled, m_pDirScan,
			&DirScanner::cancel, Qt::DirectConnection);
		
		// Closing the window or pressing Escape
		connect(m_pDirScanDlg, &QDialog::rejected, m_pDirScan,
			&DirScanner::cancel, Qt::DirectConnection);
		m_pDirScanDlg->show();
	}
	
	m_pDirScanDlg->addFiles(nFiles);
}

/**
 * Shows the new and the missing files of a directory, and changes the project as
 * the user decides.
 * @param	sDir	The full path of the directory
 */
void KScope::dirScanDone(const QString& sDir)
{
	ProjectBase* pProj = m_pProjMgr->curProject();
	FileListCollector files;
	
	// The signal is the last action of the thread: wait for it to exit
	m_pDirScan->wait();
	const bool bCancelled = m_pDirScan->wasCancelled();
	QStringList slMissing = m_pDirScan->getMissing();
	QStringList slNew = m_pDirScan->getFiles();
	delete m_pDirScanDlg;
	m_pDirScanDlg = nullptr;
	m_pDirScan->deleteLater();
	m_pDirScan = nullptr;
	
	if (bCancelled) {
		qCDebug(lcApp) << "update of directory cancelled";
		return;
	}
	
	// The list may have changed in the meantime
	if (pProj->loadFileList(&files))
		dropObsolete(files.m_slFiles, slMissing, slNew);
	
	qCDebug(lcApp) << "directory compared: missing" << slMissing.count()
		<< "new" << slNew.count();
	if (slMissing.isEmpty() && slNew.isEmpty()) {
		QMessageBox::information(this, i18n("KScope2"),
			i18n("No new or missing files"));
		return;
	}
	
	// The project may be closed while the dialogue is open
	const int nId = m_nDirScan;
	UpdateDirDlg dlg(sDir, pProj->getSourceRoot(), slNew, slMissing, this);
	if (dlg.exec() != QDialog::Accepted || nId != m_nDirScan)
		return;
	
	if (!dlg.addNew())
		slNew.clear();
	if (dlg.removeMissing()) {
		// Files may be back since the search, for example after mounting a disk
		slMissing.removeIf([pProj](const QString& sFile) {
			return !DirScanner::isMissing(sFile, pProj->getPath(),
				pProj->getSourceRoot());
		});
		if (slMissing.isEmpty()) {
			statusBar()->showMessage(i18n("The missing files exist again"),
				3000);
		}
	}
	else {
		slMissing.clear();
	}
	
	qCDebug(lcApp) << "update of directory: remove" << slMissing.count()
		<< "add" << slNew.count();
	if (slMissing.isEmpty() && slNew.isEmpty())
		return;
	
	if (!static_cast<Project*>(pProj)->updateFileList(slMissing, slNew)) {
		qCWarning(lcApp) << "cannot update the file list from" << sDir;
		QMessageBox::critical(this, i18n("KScope2"),
			i18n("Failed to write the file list."));
		return;
	}
	
	slotProjectFilesChanged();
}

/**
 * Stops a running search for Update Directory, and drops its results.
 */
void KScope::stopDirScan()
{
	if (m_pDirScan)
		qCDebug(lcApp) << "update of directory stopped";
	
	// The destructor of the scanner cancels the thread and waits for it
	m_nDirScan++;
	delete m_pDirScan;
	m_pDirScan = nullptr;
	delete m_pDirScanDlg;
	m_pDirScanDlg = nullptr;
}
