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
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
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

#ifndef KSCOPEACTIONS_H
#define KSCOPEACTIONS_H

#include <QObject>
#include <QString>

class QAction;
class KActionCollection;
class KScope;

/**
 * A helper class for managing KScope's menu commands.
 * Creates the window's actions in its KActionCollection, under the names used
 * by kscopeui.rc.
 * @author	Elad Lahav
 */
class KScopeActions : public QObject
{
	Q_OBJECT
	
public:
	explicit KScopeActions(KScope* pWindow);
	~KScopeActions();
	
	void init();
	void initLayoutActions();
	void setPreviewShown(bool bShown);
	void showConfigureEditor(bool bShow);
	void enableExtEditor(bool);
	
	/**
	 * @return	The "Lock/Unlock" toggle action of the query page menu
	 */
	QAction* getLockAction() const { return m_pLockAction; }
	
public slots:
	void slotEnableProjectActions(bool);
	void slotEnableFileActions(bool);
	
signals:
	/**
	 * Enables or disables the actions that need an open project.
	 * @param	bEnable	true to enable, false to disable
	 */
	void toggleProject(bool bEnable);
	
	/**
	 * Enables or disables the actions that need an open file.
	 * @param	bEnable	true to enable, false to disable
	 */
	void toggleFile(bool bEnable);
	
private:
	/** Groups of actions enabled and disabled together. */
	enum class Group : quint8 { None, Project, File };
	
	/** The main window. */
	KScope* m_pWindow = nullptr;
	
	/** The window's action collection. */
	KActionCollection* m_pCollection = nullptr;
	
	/** A toggle menu item for locking/unlocking query pages. */
	QAction* m_pLockAction = nullptr;

	/** The "Configure Editor" menu command of KScope. */
	QAction* m_pConfEditorAction = nullptr;

	/** The "Edit in External Editor" menu command. */
	QAction* m_pExtEditAction = nullptr;
	
	/** The "Show/Hide Tag List" menu command. */
	QAction* m_pToggleTagListAction = nullptr;
	
	/** The "Toggle Markdown Preview" menu command. */
	QAction* m_pTogglePreviewAction = nullptr;

	QAction* addAction(const QString& sText, const QString& sToolTip,
		const char* szIcon, const char* szShortcut, const char* szName,
		Group group, bool bToggle = false);
	void addDockToggle(QAction* pAction, const QString& sText,
		const QString& sToolTip, const char* szIcon, const char* szShortcut,
		const char* szName);
	void addToCollection(QAction* pAction, const QString& sToolTip,
		const char* szIcon, const char* szShortcut, const char* szName);

private slots:
	/** Sets the tooltip of the lock action to what a click will do. */
	void slotUpdateLockToolTip(bool bLocked);
};

#endif
