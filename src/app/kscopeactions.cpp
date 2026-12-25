/***************************************************************************
 *
 * Copyright (C) 2007 Elad Lahav (elad_lahav@users.sourceforge.net)
 * Copyright (C) 2026 Mikhail Terekhov
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 
 * 1. Redistributions of source code must retain the above copyright
 *    notice, m_pWindow list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, m_pWindow list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AS IS'' AND ANY EXPRESS OR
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
#include <QDockWidget>
#include <QIcon>
#include <QKeySequence>
#include <QLoggingCategory>
#include <KActionCollection>
#include <KLocalizedString>
#include <KStandardAction>
#include <KToggleAction>
#include <KXMLGUIFactory>
#include "app/kscopeactions.h"
#include "app/kscope.h"
#include "app/kscopepixmaps.h"
#include "config/kscopeconfig.h"
#include "editor/editortabs.h"
#include "project/filelist.h"
#include "query/querywidget.h"

Q_LOGGING_CATEGORY(lcActions, "kscope.app.actions", QtInfoMsg)

/**
 * Class constructor.
 * @param	pWindow	The main window, which owns the actions
 */
KScopeActions::KScopeActions(KScope* pWindow) : QObject(pWindow),
		m_pWindow(pWindow),
		m_pCollection(pWindow->actionCollection())
{
}

/**
 * Class destructor.
 */
KScopeActions::~KScopeActions()
{
}

/**
 * Creates the window's actions and connects them with the members that
 * handle them.
 * The docks, the editor tabs, the query widget and the file list must exist
 * before this is called.
 */
void KScopeActions::init()
{
	QAction* pAction;
	
	// Standard actions (File and Settings menus)
	KStandardAction::openNew(m_pWindow, &KScope::slotNewFile, m_pCollection);
	KStandardAction::open(m_pWindow, &KScope::slotOpenFile, m_pCollection);
	KStandardAction::close(m_pWindow, &KScope::slotCloseEditor, m_pCollection);
	KStandardAction::quit(m_pWindow, &KScope::slotClose, m_pCollection);
	KStandardAction::preferences(m_pWindow, &KScope::slotConfigure,
		m_pCollection);
	KStandardAction::keyBindings(m_pWindow->guiFactory(),
		&KXMLGUIFactory::showConfigureShortcutsDialog, m_pCollection);

	// The current editor has the same entry: see showConfigureEditor()
	m_pConfEditorAction = addAction(i18n("Configure &Editor..."),
		i18n("Set up the editor and choose the colour theme of all windows"),
		"preferences-other", nullptr, "options_configure_editor", Group::None);
	connect(m_pConfEditorAction, &QAction::triggered, m_pWindow,
		&KScope::slotConfigureEditor);

	pAction = addAction(i18n("Go to File List"),
		i18n("Move the focus to the file list of the project"),
		nullptr, "Ctrl+Shift+O", "file_open_file_from_list", Group::Project);
	connect(pAction, &QAction::triggered, m_pWindow->m_pFileList,
		&FileList::slotSetFocus);

	pAction = addAction(i18n("Save Al&l"),
		i18n("Save all modified files"),
		"document-save-all", "Ctrl+L", "file_save_all", Group::None);
	connect(pAction, &QAction::triggered, m_pWindow->m_pEditTabs,
		&EditorTabs::slotSaveAll);

	m_pExtEditAction = addAction(i18n("Edit in E&xternal Editor"),
		i18n("Open the current file at the cursor line in the external editor"),
		nullptr, "Ctrl+E", "edit_external_editor", Group::File);
	connect(m_pExtEditAction, &QAction::triggered, m_pWindow, &KScope::slotExtEdit);

	pAction = addAction(i18n("Go To Tag"),
		i18n("Move the focus to the tag list of the current file"),
		nullptr, "Ctrl+Shift+T", "edit_goto_tag", Group::File);
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotGotoTag);

	pAction = addAction(i18n("Complete Symbol"),
		i18n("List the symbols that complete the text left of the cursor"),
		nullptr, "Ctrl+Space", "edit_comp_symbol", Group::File);
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotCompleteSymbol);

	pAction = addAction(i18n("&New Project..."),
		i18n("Create a new project"),
		nullptr, nullptr, "project_new", Group::None);
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotCreateProject);

	pAction = addAction(i18n("&Open Project..."),
		i18n("Open an existing project"),
		"project-open", nullptr, "project_open", Group::None);
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotOpenProject);

	pAction = addAction(i18n("Open &Cscope.out..."),
		i18n("Open a cscope.out database as a temporary project"),
		nullptr, nullptr, "project_cscope_out", Group::None);
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotProjectCscopeOut);

	pAction = addAction(i18n("Add/Remove &Files..."),
		i18n("Add source files to the project or remove them"),
		nullptr, nullptr, "project_add_rem_files", Group::Project);
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotProjectFiles);

	pAction = addAction(i18n("&Properties..."),
		i18n("Show and change the properties of the project"),
		nullptr, nullptr, "project_properties", Group::Project);
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotProjectProps);

	pAction = addAction(i18n("&Make Project"),
		i18n("Open the Build dialogue to build the project"),
		"run-build", "Ctrl+M", "project_make", Group::Project);
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotProjectMake);

	pAction = addAction(i18n("&Remake Project"),
		i18n("Build the project again with the last command"),
		"run-build-clean", "Ctrl+Shift+M", "project_remake", Group::Project);
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotProjectRemake);

	pAction = addAction(i18n("&Close Project"),
		i18n("Close the project and all its editor windows"),
		"project-development-close", nullptr, "project_close", Group::Project);
	connect(pAction, &QAction::triggered, m_pWindow,
		[this]() { m_pWindow->slotCloseProject(); });

	pAction = addAction(i18n("&References..."),
		i18n("Find all references to a symbol"),
		nullptr, "Ctrl+0", "cscope_references", Group::Project);
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotQueryReference);

	pAction = addAction(i18n("&Definition..."),
		i18n("Find the global definition of a symbol"),
		nullptr, "Ctrl+1", "cscope_definition", Group::Project);
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotQueryDefinition);

	pAction = addAction(i18n("&Called Functions..."),
		i18n("Find the functions called by a function"),
		nullptr, "Ctrl+2", "cscope_called", Group::Project);
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotQueryCalled);

	pAction = addAction(i18n("C&alling Functions..."),
		i18n("Find the functions that call a function"),
		nullptr, "Ctrl+3", "cscope_calling", Group::Project);
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotQueryCalling);

	pAction = addAction(i18n("Find &Text..."),
		i18n("Find all occurrences of a text"),
		nullptr, "Ctrl+4", "cscope_text", Group::Project);
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotQueryText);

	pAction = addAction(i18n("Find &EGrep Pattern..."),
		i18n("Find all text that matches an egrep pattern"),
		nullptr, "Ctrl+5", "cscope_pattern", Group::Project);
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotQueryPattern);

	pAction = addAction(i18n("Find &File..."),
		i18n("Find files by name"),
		nullptr, "Ctrl+7", "cscope_file", Group::Project);
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotQueryFile);

	pAction = addAction(i18n("&Including Files..."),
		i18n("Find the files that include a file"),
		nullptr, "Ctrl+8", "cscope_including", Group::Project);
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotQueryIncluding);

	pAction = addAction(i18n("&Quick Definition"),
		i18n("Find the definition of the symbol under the cursor"),
		nullptr, "Ctrl+]", "cscope_quick_def", Group::Project);
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotQueryQuickDef);

	pAction = addAction(i18n("Call &Graph..."),
		i18n("Show the call graph of a function"),
		nullptr, "Ctrl+\\", "cscope_call_tree", Group::Project);
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotCallTree);

	pAction = addAction(i18n("&Members..."),
		i18n("Find the members of a class"),
		nullptr, nullptr, "class_members", Group::Project);
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotClassMembers);

	pAction = addAction(i18n("&Class of Member..."),
		i18n("Find the class that has a member"),
		nullptr, nullptr, "class_owner", Group::Project);
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotClassOwner);

	pAction = addAction(i18n("&Parents..."),
		i18n("Find the classes that a class inherits from"),
		nullptr, nullptr, "class_parents", Group::Project);
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotClassParents);

	pAction = addAction(i18n("C&hildren..."),
		i18n("Find the classes that inherit from a class"),
		nullptr, nullptr, "class_children", Group::Project);
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotClassChildren);

	pAction = addAction(i18n("Class Hierarch&y..."),
		i18n("Show the children and parents of a class as a tree"),
		nullptr, nullptr, "class_tree", Group::Project);
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotClassTree);

	pAction = addAction(i18n("Re&build database"),
		i18n("Rebuild the cscope database of the project"),
		"view-refresh", nullptr, "cscope_rebuild", Group::Project);
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotRebuildDB);

	pAction = addAction(i18n("P&revious Result"),
		i18n("Go to the previous result of the current query"),
		"go-up", "Alt+Up", "go_prev_result", Group::Project);
	connect(pAction, &QAction::triggered, m_pWindow->m_pQueryWidget,
		&QueryWidget::slotPrevResult);

	pAction = addAction(i18n("N&ext Result"),
		i18n("Go to the next result of the current query"),
		"go-down", "Alt+Down", "go_next_result", Group::Project);
	connect(pAction, &QAction::triggered, m_pWindow->m_pQueryWidget,
		&QueryWidget::slotNextResult);

	pAction = addAction(i18n("&Previous Position"),
		i18n("Go back to the previous position in the history"),
		"go-previous", "Alt+Left", "go_prev_pos", Group::None);
	connect(pAction, &QAction::triggered, m_pWindow->m_pQueryWidget,
		&QueryWidget::slotHistoryPrev);

	pAction = addAction(i18n("&Next Position"),
		i18n("Go forward to the next position in the history"),
		"go-next", "Alt+Right", "go_next_pos", Group::None);
	connect(pAction, &QAction::triggered, m_pWindow->m_pQueryWidget,
		&QueryWidget::slotHistoryNext);

	pAction = addAction(i18n("Position &History"),
		i18n("Show the position history in the query window"),
		"view-history", "Ctrl+H", "go_history", Group::None);
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotHistoryShow);

	pAction = addAction(i18n("&Global Bookmarks"),
		i18n("Show the bookmarks of all open files"),
		nullptr, "Ctrl+Shift+G", "go_bookmarks", Group::None);
	pAction->setIcon(GET_ICON(Bookmarks));
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotShowBookmarks);

	m_pToggleTagListAction = addAction(i18n("Toggle Tag List"),
		i18n("Show or hide the tag lists of the editors"),
		"view-list-details", "Ctrl+'", "view_toggle_tag_list", Group::None, true);
	connect(m_pToggleTagListAction, &QAction::triggered, m_pWindow->m_pEditTabs,
		&EditorTabs::slotToggleTagList);

	m_pTogglePreviewAction = addAction(i18n("Toggle Markdown Preview"),
		i18n("Show or hide the preview of Markdown files"),
		nullptr, "Ctrl+,", "view_toggle_markdown_preview", Group::None, true);
	m_pTogglePreviewAction->setIcon(GET_ICON(PreviewShow));
	connect(m_pTogglePreviewAction, &QAction::triggered, m_pWindow->m_pEditTabs,
		&EditorTabs::slotTogglePreview);

	pAction = addAction(i18n("Close &All"),
		i18n("Close all editor windows"),
		"window-close", nullptr, "window_close_all", Group::None);
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotCloseAllWindows);

	pAction = addAction(i18n("Go &Left"),
		i18n("Go to the editor tab on the left"),
		"go-previous", "Alt+Shift+Left", "window_go_left", Group::None);
	connect(pAction, &QAction::triggered, m_pWindow->m_pEditTabs,
		&EditorTabs::slotGoLeft);

	pAction = addAction(i18n("Go &Right"),
		i18n("Go to the editor tab on the right"),
		"go-next", "Alt+Shift+Right", "window_go_right", Group::None);
	connect(pAction, &QAction::triggered, m_pWindow->m_pEditTabs,
		&EditorTabs::slotGoRight);

	pAction = addAction(i18n("Show &Welcome Message..."),
		i18n("Show the welcome message of the first start"),
		nullptr, nullptr, "help_welcome", Group::None);
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotShowWelcome);

	pAction = addAction(i18n("&New"),
		i18n("Start a new query on a new page"),
		"document-new", nullptr, "query_new", Group::Project);
	connect(pAction, &QAction::triggered, m_pWindow->m_pQueryWidget,
		&QueryWidget::slotNewQueryPage);

	pAction = addAction(i18n("&Refresh"),
		i18n("Run the query of the current page again"),
		"view-refresh", nullptr, "query_refresh", Group::Project);
	connect(pAction, &QAction::triggered, m_pWindow->m_pQueryWidget,
		&QueryWidget::slotRefreshCurrent);

	m_pLockAction = addAction(i18n("&Lock/Unlock"),
		i18n("Lock the current query page"),
		"object-locked", nullptr, "query_toggle_locked", Group::Project, true);
	connect(m_pLockAction, &QAction::triggered, m_pWindow->m_pQueryWidget,
		qOverload<>(&QueryWidget::slotLockCurrent));
	connect(m_pLockAction, &QAction::toggled, this,
		&KScopeActions::slotUpdateLockToolTip);

	pAction = addAction(i18n("&Filter..."),
		i18n("Show only some results of the current query page"),
		nullptr, "Ctrl+Shift+F", "query_filter", Group::Project);
	pAction->setIcon(GET_ICON(Filter));
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotQueryFilter);

	pAction = addAction(i18n("&Show All"),
		i18n("Remove the filters of the current query page"),
		nullptr, nullptr, "query_show_all", Group::Project);
	connect(pAction, &QAction::triggered, m_pWindow->m_pQueryWidget,
		&QueryWidget::slotShowAllCurrent);

	pAction = addAction(i18n("&Close"),
		i18n("Close the current query page"),
		"tab-close", nullptr, "query_close", Group::Project);
	connect(pAction, &QAction::triggered, m_pWindow->m_pQueryWidget,
		&QueryWidget::slotCloseCurrent);

	// Dock toggles follow the docks' visibility (closing a dock unchecks them)
	addDockToggle(m_pWindow->m_pFileViewDock->toggleViewAction(),
		i18n("Toggle File List"),
		i18n("Show or hide the file list of the project"),
		"view-split-left-right", "Ctrl+/", "view_toggle_filelist_dock");
	addDockToggle(m_pWindow->m_pQueryDock->toggleViewAction(),
		i18n("Toggle Query Window"),
		i18n("Show or hide the query window"),
		"view-split-top-bottom", "Ctrl+.", "view_toggle_query_dock");
	
	m_pExtEditAction->setEnabled(Config().useExtEditor());
	qCDebug(lcActions) << "actions created:" << m_pCollection->count();
}

/**
 * Sets the state of toggle actions that reflect the window layout.
 * The dock toggles follow the docks, so only the toggles of the tag list and the
 * Markdown preview are set.
 */
void KScopeActions::initLayoutActions()
{
	m_pToggleTagListAction->setChecked(Config().getShowTagList());
	setPreviewShown(Config().getShowMarkdownPreview());
}

/**
 * Sets the check mark of "Toggle Markdown Preview", after a button on an editor tab has
 * changed the setting, too.
 * @param	bShown	true if Markdown files show their preview
 */
void KScopeActions::setPreviewShown(bool bShown)
{
	// The action reacts to triggered(), which setChecked() does not emit
	m_pTogglePreviewAction->setChecked(bShown);
	qCDebug(lcActions) << "preview shown:" << bShown;
}

/**
 * Shows or hides the "Configure Editor" command of KScope. The menus of an
 * editor have the same command, so the one of KScope is only needed without them.
 * @param	bShow	true to show the command, false to hide it
 */
void KScopeActions::showConfigureEditor(bool bShow)
{
	m_pConfEditorAction->setVisible(bShow);
}

/**
 * Enables/disables the "Edit in External Editor" command.
 * @param	bEnable	true to enable the command, false to disable it
 */
void KScopeActions::enableExtEditor(bool bEnable)
{
	m_pExtEditAction->setEnabled(bEnable);
}
 
/**
 * Enables/disables all actions related to open projects.
 * This slot should be called whenever a project is opened or closed.
 * @param	bEnable	true to enable actions, false to disable
 */
void KScopeActions::slotEnableProjectActions(bool bEnable)
{
	qCDebug(lcActions) << "project actions" << bEnable;
	emit toggleProject(bEnable);
}
 
/**
 * Enables/disables all actions related to open files.
 * This slot should be called the first file is opened, or when the last one
 * is closed.
 * @param	bEnable	true to enable actions, false to disable
 */
void KScopeActions::slotEnableFileActions(bool bEnable)
{
	qCDebug(lcActions) << "file actions" << bEnable;
	emit toggleFile(bEnable);
}

/**
 * Sets the tooltip of the lock action to what a click will do.
 * This slot is connected to the toggled() signal of the lock action, which
 * the query window also sets when the current page changes.
 * @param	bLocked	true if the current query page is locked
 */
void KScopeActions::slotUpdateLockToolTip(bool bLocked)
{
	m_pLockAction->setToolTip(bLocked ?
		i18n("Unlock the current query page") :
		i18n("Lock the current query page"));
	qCDebug(lcActions) << "lock tooltip, locked:" << bLocked;
}

/**
 * Creates a new action and adds it to the window's action collection.
 * @param	sText		The text to display in the menu item
 * @param	sToolTip	The tooltip: what the action does, without the shortcut
 * @param	szIcon		Optional theme icon name (nullptr for none)
 * @param	szShortcut	Optional default key sequence (nullptr for none)
 * @param	szName		The XML entry corresponding to the action
 * @param	group		The group whose signal enables/disables the action
 * @param	bToggle		true to create a checkable (toggle) action
 * @return	The newly created action object
 */
QAction* KScopeActions::addAction(const QString& sText, const QString& sToolTip,
	const char* szIcon, const char* szShortcut, const char* szName, Group group,
	bool bToggle)
{
	QAction* pAction;
	
	if (bToggle)
		pAction = new KToggleAction(sText, this);
	else
		pAction = new QAction(sText, this);
	
	addToCollection(pAction, sToolTip, szIcon, szShortcut, szName);
	
	// Enable/disable with the action's group
	if (group == Group::Project)
		connect(this, &KScopeActions::toggleProject, pAction, &QAction::setEnabled);
	else if (group == Group::File)
		connect(this, &KScopeActions::toggleFile, pAction, &QAction::setEnabled);
	
	return pAction;
}

/**
 * Registers a dock's toggle-view action under a KScope action name.
 * The explicit tooltip stays when the dock changes its title, which resets the
 * text of the action.
 * @param	pAction		The dock's toggleViewAction()
 * @param	sText		The text to display in the menu item
 * @param	sToolTip	The tooltip: what the action does, without the shortcut
 * @param	szIcon		Theme icon name
 * @param	szShortcut	Default key sequence
 * @param	szName		The XML entry corresponding to the action
 */
void KScopeActions::addDockToggle(QAction* pAction, const QString& sText,
	const QString& sToolTip, const char* szIcon, const char* szShortcut,
	const char* szName)
{
	// The text first, so that the collection sees the final one
	pAction->setText(sText);
	addToCollection(pAction, sToolTip, szIcon, szShortcut, szName);
}

/**
 * Gives an action its tooltip and icon, and adds it to the window's action
 * collection with its default shortcut.
 * @param	pAction		The action to add
 * @param	sToolTip	The tooltip: what the action does, without the shortcut
 * @param	szIcon		Optional theme icon name (nullptr for none)
 * @param	szShortcut	Optional default key sequence (nullptr for none)
 * @param	szName		The XML entry corresponding to the action
 */
void KScopeActions::addToCollection(QAction* pAction, const QString& sToolTip,
	const char* szIcon, const char* szShortcut, const char* szName)
{
	if (sToolTip.isEmpty())
		qCWarning(lcActions) << "action without tooltip:" << szName;
	
	pAction->setToolTip(sToolTip);
	if (szIcon != nullptr)
		pAction->setIcon(QIcon::fromTheme(QLatin1String(szIcon)));
	
	m_pCollection->addAction(QLatin1String(szName), pAction);
	if (szShortcut != nullptr) {
		KActionCollection::setDefaultShortcut(pAction,
			QKeySequence(QLatin1String(szShortcut)));
	}
	
	qCDebug(lcActions) << "action" << szName << szShortcut << "tooltip:" << sToolTip;
}
