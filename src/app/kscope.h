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

#ifndef KSCOPE_H
#define KSCOPE_H

#include <QPointer>
#include <QStringList>
#include <QTimer>
#include <KXmlGuiWindow>
#include "config/kscopeconfig.h"
#include "frontends/basetool.h"
#include "frontends/classindex.h"

class QAction;
class QDockWidget;
class QDropEvent;
class QLabel;
class QMenu;
class KXMLGUIClient;
class ProjectManager;
class EditorTabs;
class FileView;
class FileList;
class QueryWidget;
class EditorManager;
class CscopeTool;
class EditorPage;
class ProgressDlg;
class CscopeMsgDlg;
class MissingFilesDlg;
class DirScanner;
class ScanProgressDlg;
class MakeDlg;
class CallTreeManager;
class KScopeActions;
class HandbookDlg;
class AppTheme;
class EditorTheme;

// moc needs the class itself for the slots with an EditorPage
Q_MOC_INCLUDE("editor/editorpage.h")

/**
 * Defines the main window of KScope.
 * The main window has both UI and functional tasks. As a window, it is
 * composed of three parts:
 * 1. The editing area (EditorTabs - a tab widget with editor pages)
 * 2. The project pane (FileList - listing the files in the project)
 * 3. The query pane (QueryWidget - a tab widget with pages displaying query
 *    results in lists)
 * The main window also maintains the main menu, the toolbar and the status-
 * bar, and is responsible for handling all the actions connected to these
 * bars.
 * As the application's main class, it is responsible for managing projects
 * (using a ProjectManager object) and for running instances of Cscope
 * (through a CscopeTool object).
 * @author Elad Lahav
 */
class KScope : public KXmlGuiWindow
{
	Q_OBJECT

public:
	explicit KScope(QWidget* pParent = nullptr);
	~KScope();

	void openProject(const QString&);
	void openLastProject();
	bool openCscopeOut(const QString&);
	void parseCmdLine(const QStringList& slArgs);
	void verifyCscope();
	
	static QString extEditorCommand(const QString& sTemplate,
		const QString& sFilePath, int nLine);
	static void releaseSharedIcons();
	
public slots:
	void slotClose();

protected:
	bool queryClose() override;
	
private:
	static QList<BaseTool::Result> checkTools();
	void applyBackendSettings(const QList<BaseTool::Result>& listResults);
	void applyPref(const QList<BaseTool::Result>& listResults);
	void applyViewSettings();
	void applyToolBarStyle();
	void applyTreeSettings();
	
	/** The colour theme of the editor, which all windows use. */
	EditorTheme* m_pEditorTheme = nullptr;

	/** Applies the theme to the application. */
	AppTheme* m_pAppTheme = nullptr;

	/** A project manager used to load projects and read their properties. */
	ProjectManager* m_pProjMgr = nullptr;
	
	/** The editors tabbed window. */
	EditorTabs* m_pEditTabs = nullptr;
	
	/** The file selection widget (project file list and OS file system
		tree.) */
	FileView* m_pFileView = nullptr;
	
	/** Pointer to the file list part of the FileView widget. */
	FileList* m_pFileList = nullptr;
	
	/** The query results tabbed window. */
	QueryWidget* m_pQueryWidget = nullptr;
	
	/** A KDE editor part manager, responsible for creating KTextEditor
		parts. */
	EditorManager* m_pEditMgr = nullptr;
	
	/** A Cscope process for building the database. */
	CscopeTool* m_pCscopeBuild = nullptr;

	/** Builds the class data of the project, beside the database. */
	ClassIndex* m_pClassIndex = nullptr;

	/** true if a build of the class data waits for the result of the start-up
		check of the tools, or for a Universal Ctags. */
	bool m_bClassBuild = false;

	/** A timer for rebuilding the database after a file has been saved. */
	QTimer m_timerRebuild;
	
	/** Whether the query window should be hidden after the user selects an
		item. */	
	bool m_bHideQueryOnSelection = false;
	
	/** The file view docking area. */
	QDockWidget* m_pFileViewDock = nullptr;
	
	/** The query window docking area. */
	QDockWidget* m_pQueryDock = nullptr;
	
	/** The permanent status bar label showing the cursor position. */
	QLabel* m_pCursorLabel = nullptr;

	/** Set after the user was told that no editor component is available,
		so that opening several files shows the message only once. */
	bool m_bEditorErrorShown = false;
	
	/** A persistent dialog used to display error messages from Cscope. */
	CscopeMsgDlg* m_pMsgDlg = nullptr;
	
	/** Shows missing files of the project that a Cscope run has reported. */
	MissingFilesDlg* m_pMissingDlg = nullptr;
	
	/** Paths that the current Cscope run could not find, as Cscope prints them. */
	QStringList m_slNotFound;
	
	/** The files in m_pMissingDlg, as they are written in the file list. */
	QStringList m_slMissing;
	
	/** true while a project is opened and its saved session is not restored yet:
		closing the project must not replace this session. */
	bool m_bSessionPending = false;
	
	/** Compares the file list with one directory for Update Directory; null if
		it is not running. */
	DirScanner* m_pDirScan = nullptr;
	
	/** Shows the progress of m_pDirScan; null if it is not running. */
	ScanProgressDlg* m_pDirScanDlg = nullptr;
	
	/** Changes when m_pDirScan is stopped: results and dialogues of an older
		project are ignored. */
	int m_nDirScan = 0;
	
	/** The path of the file currently being edited. */
	QString m_sCurFilePath;
	
	/** The line number of the current cursor position. */
	int m_nCurLine = 0;
	
	/** Creates and maintains call tree dialogues. */
	CallTreeManager* m_pCallTreeMgr = nullptr;
	
	/** A progress dialogue that is displayed when building the database for
		the first time. */
	ProgressDlg* m_pProgressDlg = nullptr;
	
	/** A flag indicating whether the GUI of the embedded editor should be
		merged with that of KScope's. Can be turned off to save time when
		loading/closing a number of editor parts. */
	bool m_bUpdateGUI = true;
	
	/** Set to true when the result of the start-up check of the tools has been
		delivered (verifyCscope()). Until then the database is not built, and
		the messages of unavailable tools wait. */
	bool m_bCscopeVerified = false;

	/** The outcome of the last check of the tools that was applied (at
		start-up, or on OK or Apply in the preferences). */
	QList<BaseTool::Result> m_listToolResults;

	/** true when the first-run preferences have shown the failed tools, so
		that the start-up check opens no second dialogue. */
	bool m_bStartupConfigShown = false;

	/** true while the preferences dialogue is open: the messages of
		unavailable tools wait until it closes. */
	bool m_bConfiguring = false;

	/** true once the message of an unavailable Ctags has been shown (once per
		run). */
	bool m_bCtagsReported = false;

	/** true once the message of an unavailable Dot has been shown (once per
		run). */
	bool m_bDotReported = false;

	/** The tools whose messages wait (bit 1 << BaseTool::Kind). */
	uint m_nPendingTools = 0;
	
	/**
	 * Used to postpone rebuilding of the database, until Cscope is ready.
	 */
	bool m_bRebuildDB = false;
	
	/**
	 * A widget for running make.
	 */
	MakeDlg* m_pMakeDlg = nullptr;
	
	/**
	 * Manages menu and tool-bar commands.
	 */
	KScopeActions* m_pActions = nullptr;
	
	/**
	 * The handbook window, if open (one per main window).
	 */
	QPointer<HandbookDlg> m_pHandbookDlg;
	
	/** The toolbar style applied last. */
	KScopeConfig::ToolBarStyle m_toolBarStyle = KScopeConfig::DesktopDefault;
	
	/** The "Bookmarks" menu in the menu bar. */
	QPointer<QMenu> m_pBookmarksMenu;
	
	/** Separates the entries of the editor from Global Bookmarks. */
	QAction* m_pBookmarksSeparator = nullptr;
	
	/** The entries in the "Bookmarks" menu that belong to the editor. */
	QList<QPointer<QAction>> m_listBookmarkActions;
	
	void initMainWindow();
	void initCscope();
	bool getSymbol(uint&, QString&, bool&, bool bPrompt = true);
	void setSourceRoot(const QString& sRoot);
	EditorPage* addEditor(const QString&s);
	EditorPage* createEditorPage();
	bool showImage(const QString& sPath);
	void openDirectory(const QString& sDir);
	void activateMainWindow();
	void startExtEditor(const QString& sPath, int nLine);
	void dropEditorShortcuts(KXMLGUIClient*);
	void shareConfigureShortcut(KXMLGUIClient*);
	void updateConfigureEditor();
	inline bool isAutoRebuildEnabled();
	void restoreSession();
	void toggleQueryWindow(bool);
	void clearBookmarksMenu();
	bool showHandbook(QWidget*);
	void runPostponedRebuild();
	void rebuildDB();
	void buildDB();
	void buildClassData(const char* szReason);
	bool cscopeReady(const char* szAction);
	bool queryReady(uint nType);
	void runQuery(uint nType, const QString& sSymbol, bool bCase,
		bool bNewPage = false);
	void configure(bool bShowFailures);
	void showPendingToolMessages();
	void checkFileList();
	bool removeMissing(QStringList& slMissing, QWidget* pParent);
	bool addNew(QStringList& slNew, QWidget* pParent);
	void showCscopeMissing();
	void updateMissingDlg();
	void clearCscopeResults();
	static void dropObsolete(const QStringList&, QStringList&, QStringList&);
	void dirScanProgress(int);
	void dirScanDone(const QString&);
	void stopDirScan();
	
	friend class KScopeActions;
	
private slots:
	// Menu actions
	void slotNewFile();
	void slotOpenFile();
	void slotCloseEditor();
	void slotCreateProject();
	void slotOpenProject();
	void slotProjectFiles();
	void slotProjectProps();
	void slotProjectCscopeOut();
	bool slotCloseProject();
	void slotQueryReference();
	void slotNewQuery();
	void slotQueryDefinition();
	void slotQueryCalled();
	void slotQueryCalling();
	void slotQueryText();
	void slotQueryPattern();
	void slotQueryFile();
	void slotQueryIncluding();
	void slotQueryQuickDef();
	void slotCallTree();
	void slotClassMembers();
	void slotClassOwner();
	void slotClassParents();
	void slotClassChildren();
	void slotClassTree();
	void slotRebuildDB();
	void slotHistoryShow();
	void slotQueryFilter();
	void slotConfigure();
	void slotConfigureEditor();
	void slotCloseAllWindows();
	void slotExtEdit();
	void slotCompleteSymbol();
	void slotShowWelcome();
	void slotHelpContents();
	void slotGotoTag();
	void slotProjectMake();
	void slotProjectRemake();
	void slotShowBookmarks();
	void slotFillBookmarksMenu();
	
	// Other slots
	void slotProjectFilesChanged();
	void slotFilesAdded(const QStringList&);
	void slotQuery(uint nType, bool bPrompt, bool bNewPage = false);
	void slotDeleteEditor(EditorPage*);
	void slotChangeEditor(EditorPage*, EditorPage*);
	void slotShowEditor(const QString&, uint);
	void slotOpenFileOrImage(const QString&);
	void slotOpenLink(const QString&);
	void slotImageShown(const QString&);
	void slotShowImage(const QString&);
	void slotOpenImageProgram(const QString&);
	void slotOpenFolder(const QString&);
	void slotUpdateDirectory(const QString&);
	void slotFileOpened(EditorPage*, const QString&);
	void slotFileSaved(const QString&, bool);
	void slotCscopeError(const QString&);
	void slotBuildProgress(int, int);
	void slotBuildInvIndex();
	void slotBuildFinished(uint);
	void slotBuildAborted();
	void slotShowCursorPos(uint, uint);
	void slotQueryShowEditor(const QString&, uint);
	void slotDropEvent(QDropEvent*);
	void slotCscopeVerified();
	void slotToolUnavailable(BaseTool::Kind);
	void slotClassDataNotReady(ClassIndex::Status);
	void slotThemeChanged();
};

#endif
