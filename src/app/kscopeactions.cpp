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

	pAction = addAction(i18n("Go to File List"), nullptr, "Ctrl+Shift+O",
		"file_open_file_from_list", Group::Project);
	connect(pAction, &QAction::triggered, m_pWindow->m_pFileList,
		&FileList::slotSetFocus);

	pAction = addAction(i18n("Save Al&l"), "document-save-all", "Ctrl+L",
		"file_save_all", Group::None);
	connect(pAction, &QAction::triggered, m_pWindow->m_pEditTabs,
		&EditorTabs::slotSaveAll);

	m_pExtEditAction = addAction(i18n("Edit in E&xternal Editor"), nullptr, "Ctrl+E",
		"edit_external_editor", Group::File);
	connect(m_pExtEditAction, &QAction::triggered, m_pWindow, &KScope::slotExtEdit);

	pAction = addAction(i18n("Go To Tag"), nullptr, "Ctrl+Shift+T",
		"edit_goto_tag", Group::File);
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotGotoTag);

	pAction = addAction(i18n("Complete Symbol"), nullptr, "Ctrl+Space",
		"edit_comp_symbol", Group::File);
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotCompleteSymbol);

	pAction = addAction(i18n("&New Project..."), nullptr, nullptr,
		"project_new", Group::None);
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotCreateProject);

	pAction = addAction(i18n("&Open Project..."), "project-open", nullptr,
		"project_open", Group::None);
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotOpenProject);

	pAction = addAction(i18n("Open &Cscope.out..."), nullptr, nullptr,
		"project_cscope_out", Group::None);
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotProjectCscopeOut);

	pAction = addAction(i18n("Add/Remove &Files..."), nullptr, nullptr,
		"project_add_rem_files", Group::Project);
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotProjectFiles);

	pAction = addAction(i18n("&Properties..."), nullptr, nullptr,
		"project_properties", Group::Project);
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotProjectProps);

	pAction = addAction(i18n("&Make Project"), "run-build", "Ctrl+M",
		"project_make", Group::Project);
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotProjectMake);

	pAction = addAction(i18n("&Remake Project"), "run-build-clean", "Ctrl+Shift+M",
		"project_remake", Group::Project);
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotProjectRemake);

	pAction = addAction(i18n("&Close Project"), "project-development-close", nullptr,
		"project_close", Group::Project);
	connect(pAction, &QAction::triggered, m_pWindow,
		[this]() { m_pWindow->slotCloseProject(); });

	pAction = addAction(i18n("&References..."), nullptr, "Ctrl+0",
		"cscope_references", Group::Project);
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotQueryReference);

	pAction = addAction(i18n("&Definition..."), nullptr, "Ctrl+1",
		"cscope_definition", Group::Project);
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotQueryDefinition);

	pAction = addAction(i18n("&Called Functions..."), nullptr, "Ctrl+2",
		"cscope_called", Group::Project);
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotQueryCalled);

	pAction = addAction(i18n("C&alling Functions..."), nullptr, "Ctrl+3",
		"cscope_calling", Group::Project);
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotQueryCalling);

	pAction = addAction(i18n("Find &Text..."), nullptr, "Ctrl+4",
		"cscope_text", Group::Project);
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotQueryText);

	pAction = addAction(i18n("Find &EGrep Pattern..."), nullptr, "Ctrl+5",
		"cscope_pattern", Group::Project);
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotQueryPattern);

	pAction = addAction(i18n("Find &File..."), nullptr, "Ctrl+7",
		"cscope_file", Group::Project);
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotQueryFile);

	pAction = addAction(i18n("&Including Files..."), nullptr, "Ctrl+8",
		"cscope_including", Group::Project);
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotQueryIncluding);

	pAction = addAction(i18n("&Quick Definition"), nullptr, "Ctrl+]",
		"cscope_quick_def", Group::Project);
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotQueryQuickDef);

	pAction = addAction(i18n("Call &Graph..."), nullptr, "Ctrl+\\",
		"cscope_call_tree", Group::Project);
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotCallTree);

	pAction = addAction(i18n("Re&build database"), "view-refresh", nullptr,
		"cscope_rebuild", Group::Project);
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotRebuildDB);

	pAction = addAction(i18n("P&revious Result"), "go-up", "Alt+Up",
		"go_prev_result", Group::Project);
	connect(pAction, &QAction::triggered, m_pWindow->m_pQueryWidget,
		&QueryWidget::slotPrevResult);

	pAction = addAction(i18n("N&ext Result"), "go-down", "Alt+Down",
		"go_next_result", Group::Project);
	connect(pAction, &QAction::triggered, m_pWindow->m_pQueryWidget,
		&QueryWidget::slotNextResult);

	pAction = addAction(i18n("&Previous Position"), "go-previous", "Alt+Left",
		"go_prev_pos", Group::None);
	connect(pAction, &QAction::triggered, m_pWindow->m_pQueryWidget,
		&QueryWidget::slotHistoryPrev);

	pAction = addAction(i18n("&Next Position"), "go-next", "Alt+Right",
		"go_next_pos", Group::None);
	connect(pAction, &QAction::triggered, m_pWindow->m_pQueryWidget,
		&QueryWidget::slotHistoryNext);

	pAction = addAction(i18n("Position &History"), "view-history", "Ctrl+H",
		"go_history", Group::None);
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotHistoryShow);

	pAction = addAction(i18n("&Global Bookmarks"), "bookmarks", "Ctrl+Shift+G",
		"go_bookmarks", Group::None);
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotShowBookmarks);

	m_pToggleTagListAction = addAction(i18n("Toggle Tag List"), "view-list-details", "Ctrl+'",
		"view_toggle_tag_list", Group::None, true);
	connect(m_pToggleTagListAction, &QAction::triggered, m_pWindow->m_pEditTabs,
		&EditorTabs::slotToggleTagList);

	pAction = addAction(i18n("Close &All"), "window-close", nullptr,
		"window_close_all", Group::None);
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotCloseAllWindows);

	pAction = addAction(i18n("Go &Left"), "go-previous", "Alt+Shift+Left",
		"window_go_left", Group::None);
	connect(pAction, &QAction::triggered, m_pWindow->m_pEditTabs,
		&EditorTabs::slotGoLeft);

	pAction = addAction(i18n("Go &Right"), "go-next", "Alt+Shift+Right",
		"window_go_right", Group::None);
	connect(pAction, &QAction::triggered, m_pWindow->m_pEditTabs,
		&EditorTabs::slotGoRight);

	pAction = addAction(i18n("Show &Welcome Message..."), nullptr, nullptr,
		"help_welcome", Group::None);
	connect(pAction, &QAction::triggered, m_pWindow, &KScope::slotShowWelcome);

	pAction = addAction(i18n("&New"), "document-new", nullptr,
		"query_new", Group::Project);
	connect(pAction, &QAction::triggered, m_pWindow->m_pQueryWidget,
		&QueryWidget::slotNewQueryPage);

	pAction = addAction(i18n("&Refresh"), "view-refresh", nullptr,
		"query_refresh", Group::Project);
	connect(pAction, &QAction::triggered, m_pWindow->m_pQueryWidget,
		&QueryWidget::slotRefreshCurrent);

	m_pLockAction = addAction(i18n("&Lock/Unlock"), "object-locked", nullptr,
		"query_toggle_locked", Group::Project, true);
	connect(m_pLockAction, &QAction::triggered, m_pWindow->m_pQueryWidget,
		qOverload<>(&QueryWidget::slotLockCurrent));

	pAction = addAction(i18n("&Close"), "tab-close", nullptr,
		"query_close", Group::Project);
	connect(pAction, &QAction::triggered, m_pWindow->m_pQueryWidget,
		&QueryWidget::slotCloseCurrent);

	// Dock toggles follow the docks' visibility (closing a dock unchecks them)
	addDockToggle(m_pWindow->m_pFileViewDock->toggleViewAction(),
		i18n("Toggle File List"), "view-split-left-right", "Ctrl+/",
		"view_toggle_filelist_dock");
	addDockToggle(m_pWindow->m_pQueryDock->toggleViewAction(),
		i18n("Toggle Query Window"), "view-split-top-bottom", "Ctrl+.",
		"view_toggle_query_dock");
	
	m_pExtEditAction->setEnabled(Config().useExtEditor());
	qCDebug(lcActions) << "actions created:" << m_pCollection->count();
}

/**
 * Sets the state of toggle actions that reflect the window layout.
 * The dock toggles follow the docks, so only the tag list toggle is set.
 */
void KScopeActions::initLayoutActions()
{
	m_pToggleTagListAction->setChecked(Config().getShowTagList());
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
 * Creates a new action and adds it to the window's action collection.
 * @param	sText		The text to display in the menu item
 * @param	szIcon		Optional theme icon name (nullptr for none)
 * @param	szShortcut	Optional default key sequence (nullptr for none)
 * @param	szName		The XML entry corresponding to the action
 * @param	group		The group whose signal enables/disables the action
 * @param	bToggle		true to create a checkable (toggle) action
 * @return	The newly created action object
 */
QAction* KScopeActions::addAction(const QString& sText, const char* szIcon,
	const char* szShortcut, const char* szName, Group group, bool bToggle)
{
	QAction* pAction;
	
	if (bToggle)
		pAction = new KToggleAction(sText, this);
	else
		pAction = new QAction(sText, this);
	
	if (szIcon != nullptr)
		pAction->setIcon(QIcon::fromTheme(QLatin1String(szIcon)));
	
	m_pCollection->addAction(QLatin1String(szName), pAction);
	if (szShortcut != nullptr) {
		KActionCollection::setDefaultShortcut(pAction,
			QKeySequence(QLatin1String(szShortcut)));
	}
	
	// Enable/disable with the action's group
	if (group == Group::Project)
		connect(this, &KScopeActions::toggleProject, pAction, &QAction::setEnabled);
	else if (group == Group::File)
		connect(this, &KScopeActions::toggleFile, pAction, &QAction::setEnabled);
	
	qCDebug(lcActions) << "action" << szName << szShortcut;
	return pAction;
}

/**
 * Registers a dock's toggle-view action under a KScope action name.
 * @param	pAction		The dock's toggleViewAction()
 * @param	sText		The text to display in the menu item
 * @param	szIcon		Theme icon name
 * @param	szShortcut	Default key sequence
 * @param	szName		The XML entry corresponding to the action
 */
void KScopeActions::addDockToggle(QAction* pAction, const QString& sText,
	const char* szIcon, const char* szShortcut, const char* szName)
{
	pAction->setText(sText);
	pAction->setIcon(QIcon::fromTheme(QLatin1String(szIcon)));
	m_pCollection->addAction(QLatin1String(szName), pAction);
	KActionCollection::setDefaultShortcut(pAction,
		QKeySequence(QLatin1String(szShortcut)));
	qCDebug(lcActions) << "dock toggle" << szName << szShortcut;
}
