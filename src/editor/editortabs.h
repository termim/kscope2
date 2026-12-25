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

#ifndef EDITORTABS_H
#define EDITORTABS_H

#include <QIcon>
#include <QList>
#include <QLoggingCategory>
#include <QMap>
#include <QPointer>
#include "app/tabwidget.h"
#include "editor/editorpage.h"
#include "project/projectbase.h"

class QAction;
class QMenu;
class QDropEvent;
class QDragEnterEvent;
class QDragMoveEvent;
class QToolButton;
class QueryView;
class TabIcon;

// The signal filesDropped(QDropEvent*) needs the complete type in the moc code, or
// QDropEvent* is an unknown meta type there (QSignalSpy, queued connections).
Q_MOC_INCLUDE(<QDropEvent>)

Q_DECLARE_LOGGING_CATEGORY(lcEditorTabs)

/** Tab icons that KScope passes in. */
struct EditorTabIcons
{
	/** A writable file (file_rw). */
	QIcon rw;

	/** A read-only file or Read-Only Mode (file_ro). */
	QIcon ro;

	/** A modified file (file_save). */
	QIcon save;

	/** The button that shows the preview of Markdown files (preview_show). */
	QIcon previewShow;

	/** The button that hides the preview of Markdown files (preview_hide). */
	QIcon previewHide;
};

typedef QMap<QString, EditorPage*> EditorMap;

/**
 * A tab widget that holds several editor windows.
 * This class provides the main widget in the KScope window. All editors are
 * opened as pages of the tab widgets. Other pages show images; functions for
 * editors leave them out.
 * @author Elad Lahav
 */
class EditorTabs : public TabWidget
{
	Q_OBJECT

public:
	explicit EditorTabs(QWidget* pParent = nullptr);
	~EditorTabs() override;

	static void setIcons(const EditorTabIcons& icons);

	void setWindowMenu(QMenu*);
	void addEditorPage(EditorPage*);
	EditorPage* findEditorPage(const QString&, bool bForceChange = false);
	EditorPage* getCurrentPage();
	bool showImage(const QString& sPath);
	void removeCurrentPage();
	bool removeAllPages();
	void applyPrefs();
	void applyTagListPrefs();
	void getOpenFiles(FileLocationList&);
	void getBookmarks(FileLocationList&);
	void setBookmarks(FileLocationList&);
	void showBookmarks(QueryView*);
	QSize minimumSizeHint() const override;

public slots:
	void slotRemovePage(QWidget*);
	void slotToggleTagList();
	void slotTogglePreview();
	void slotSaveAll();
	void slotGoLeft();
	void slotGoRight();

signals:
	/**
	 * Emitted when the current editor page changes.
	 * @param	pOld	The previous current page
	 * @param	pNew	The new current page
	 */
	void editorChanged(EditorPage* pOld, EditorPage* pNew);

	/**
	 * Emitted when an editor page is closed.
	 * @param	pPage	The removed page
	 */
	void editorRemoved(EditorPage* pPage);

	/**
	 * Indicates that files were dragged and dropped over the tab widget.
	 * @param	pEvent	The drop event information
	 */
	void filesDropped(QDropEvent* pEvent);

	/**
	 * Emitted when View > Toggle Tag List changes the default (KScope
	 * stores it).
	 * @param	bShown	true if tag lists are now shown
	 */
	void tagListShownChanged(bool bShown);

	/**
	 * Emitted when View > Toggle Markdown Preview or the button on a tab changes
	 * the default (KScope stores it).
	 * @param	bShown	true if Markdown files now show their preview
	 */
	void previewShownChanged(bool bShown);

	/**
	 * Emitted when Close All is chosen in the context menu of a tab. The main
	 * window closes the pages, as for Window > Close All.
	 */
	void closeAllRequested();

	/**
	 * Emitted when a tab with an image becomes the current one, after
	 * editorChanged() if an editor was the current page before.
	 * @param	sPath	The full path of the image
	 */
	void imageShown(const QString& sPath);

protected:
	void dragEnterEvent(QDragEnterEvent*) override;
	void dragMoveEvent(QDragMoveEvent*) override;
	void dropEvent(QDropEvent*) override;

private:
	/** Links a file name with an editor page that has this file open. */
	EditorMap m_mapEdit;

	/** We need to keep track of the current page in order to implement the
		editorChanged() signal. */
	EditorPage* m_pCurPage;

	/** The main window's "Window" menu. */
	QMenu* m_pWindowMenu = nullptr;

	/** The file entries added to the window menu (deleted before the menu
		is filled again). */
	QList<QAction*> m_listWindowActions;

	/** The context menu of the tabs. */
	QMenu* m_pTabMenu = nullptr;

	/** The page whose tab was clicked to open the context menu. It may be
		closed while the menu is open. */
	QPointer<QWidget> m_pMenuPage;

	/** Actions of the context menu that need a tab to the left. */
	QList<QAction*> m_listLeftActions;

	/** Actions of the context menu that need a tab to the right. */
	QList<QAction*> m_listRightActions;

	/** Closes all pages but the clicked one. */
	QAction* m_pCloseOthersAction = nullptr;

	/** Saves the clicked page. */
	QAction* m_pSaveAction = nullptr;

	/** Saves the clicked page under another name. */
	QAction* m_pSaveAsAction = nullptr;

	/** Saves all pages. */
	QAction* m_pSaveAllAction = nullptr;

	/** Copies the path of the clicked page. */
	QAction* m_pCopyPathAction = nullptr;

	/** A counter for creating unique tab captions for new files. */
	int m_nNewFiles;

	static EditorTabIcons& icons();

	EditorPage* pageAt(int) const;
	QList<EditorPage*> pages(int nFirst, int nEnd) const;
	QList<QWidget*> tabs(int nFirst, int nEnd) const;
	static QString filePath(const QWidget* pPage);
	void changeCurrentPage(EditorPage* pNewPage);
	static bool anyModified(const QList<EditorPage*>& listPages);
	bool prepareClose(const QList<EditorPage*>& listPages);
	void detachFile(EditorPage*);
	bool removePage(QWidget*, bool);
	void createTabMenu();
	void moveMenuTab(int nTo);
	void closeTabs(const QList<QWidget*>& listTabs);
	QToolButton* previewButton(int nIndex) const;
	void updatePreviewButton(int nIndex);
	void removePreviewButton(int nIndex, QToolButton* pButton);
	void updatePreviewButtons();
	TabIcon* fileIcon(int nIndex) const;
	void setFileIcon(int nIndex, const QIcon& icon);
	void togglePreview(EditorPage* pPage);

private slots:
	void slotCurrentChanged(int);
	void slotCloseRequested(int);
	void slotAttachFile(EditorPage*, const QString&);
	void slotNewFile(EditorPage*);
	void slotFileModified(EditorPage*, bool);
	void slotInitiateDrag(QWidget*);
	void slotFillWindowMenu();
	void slotWindowMenuTriggered(QAction*);
	void slotTabBarMenu(const QPoint&);
	void slotTabMoved(int nFrom, int nTo);
	void slotCopyPath();
};

#endif
