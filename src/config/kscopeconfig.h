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

#ifndef KSCOPECONFIG_H
#define KSCOPECONFIG_H

#include <memory>
#include <QByteArray>
#include <QFont>
#include <QList>
#include <QString>
#include <QStringList>

class KConfig;

typedef QList<int> SPLIT_SIZES;

/**
 * Loads and stores global configuration parameters.
 * The parameters live in the file kscope2rc (KF6 KConfig). By default the file
 * is ~/.config/kscope2rc; on first use, an earlier settings file is copied there
 * (and never changed): ~/.config/kscoperc, or else
 * ~/.kde/share/config/kscoperc of KScope 1.6.
 * The group Colors of older files is neither read nor written: all windows have
 * the colours of the editor theme.
 * @author Elad Lahav
 */
class KScopeConfig
{
public:
	KScopeConfig();
	~KScopeConfig();

	/** GUI elements whose fonts can be set. */
	enum FontElement { FileList = 0, TagList, QueryWindow, Graph,
		LAST_FONT = Graph };
	
	/** Sort order values for the tags list. */
	enum CtagSort { NameAsc = 0, NameDes, LineAsc, LineDes, TypeAsc,
		TypeDes };
	
	/** Types of systems that determine certain aspects in KScope's
		behaviour. 
		For fast systems, certain time-consuming operations, such as
		rebuilding the database, may be performed automatically. Such
		behaviour, however, is not desired on slow systems, in which the user
		should handle such operations manually. */
	enum SysProfile { Fast, Slow };	
		
	/** The different options for a popup menu to be installed in the editor
		parts. */
	enum EditorPopup { Embedded, KScopeOnly };	
	
	/** How the toolbar buttons of the main window look: as set for the
		desktop, with icons only, or with the text beside the icon. */
	enum ToolBarStyle { DesktopDefault, IconsOnly, IconsAndText };
	
	void setFilePath(const QString&);
	QString getFilePath() const;
	static QString defaultFilePath();
	static QString previousFilePath();
	static QString legacyFilePath();
	void load();
	void loadDefault();
	void store();
	bool isFirstTime();
	bool showWelcomeDlg();
	QByteArray getWorkspaceState() const;
	void setWorkspaceState(const QByteArray&);
	
	const QString& getCscopePath() const;
	void setCscopePath(const QString&);
	const QString& getCtagsPath() const;
	void setCtagsPath(const QString&);
	const QString& getDotPath() const;
	void setDotPath(const QString&);
	const QStringList& getRecentProjects() const;
	void addRecentProject(const QString&);
	void removeRecentProject(const QString&);
	bool getShowTagList() const;
	void setShowTagList(bool);
	const SPLIT_SIZES& getEditorSizes() const;
	void setEditorSizes(const SPLIT_SIZES&);
	bool getShowMarkdownPreview() const;
	void setShowMarkdownPreview(bool);
	const SPLIT_SIZES& getMarkdownPreviewSizes() const;
	void setMarkdownPreviewSizes(const SPLIT_SIZES&);
	const QFont& getFont(FontElement) const;
	QString getFontName(FontElement) const;
	void setFont(FontElement, const QFont&);
	CtagSort getCtagSortOrder() const;
	void setCtagSortOrder(CtagSort);
	static void ctagSortToColumn(CtagSort sort, int& nColumn,
		Qt::SortOrder& order);
	static CtagSort columnToCtagSort(int nColumn, Qt::SortOrder order);
	bool getReadOnlyMode() const;
	void setReadOnlyMode(bool);
	bool getLoadLastProj() const;
	void setLoadLastProj(bool);
	bool getAutoTagHl() const;
	void setAutoTagHl(bool);
	bool getUseBriefQueryCaptions() const;
	void setUseBriefQueryCaptions(bool);
	bool getWarnModifiedOnDisk() const;
	void setWarnModifiedOnDisk(bool);
	bool getAutoSortFiles() const;
	void setAutoSortFiles(bool);
	const QString& getExtEditor() const;
	void setExtEditor(const QString&);
	bool useExtEditor() const;
	SysProfile getSysProfile() const;
	void setSysProfile(SysProfile);
	EditorPopup getEditorPopup() const;
	QString getEditorPopupName() const;
	void setEditorPopup(EditorPopup);
	QString getGraphOrientation() const;
	void setGraphOrientation(const QString&);
	int getGraphMaxNodeDegree() const;
	void setGraphMaxNodeDegree(int);
	int getDefGraphView() const;
	void setDefGraphView(int);
	ToolBarStyle getToolBarStyle() const;
	void setToolBarStyle(ToolBarStyle);
	bool getTreeDirsFirst() const;
	void setTreeDirsFirst(bool);
	bool getTreeShowHidden() const;
	void setTreeShowHidden(bool);
	const QString& getImageViewer() const;
	void setImageViewer(const QString&);
	
private:
	/** The configuration file, opened on first use (@see conf()). */
	std::unique_ptr<KConfig> m_pConf;

	/** The configuration file path set by setFilePath(); empty for
		defaultFilePath(). */
	QString m_sFilePath;

	/** A list of previously loaded projects. */
	QStringList m_slProjects;

	/** The main window layout (QMainWindow::saveState() data); outside
		ConfParams, so loadDefault() keeps it. */
	QByteArray m_baWorkspace;

	/** Defines the list of all configurable parameters in KScope.
		The use of a structure helps define default values (@see s_cpDef) */
	struct ConfParams {
		/** The full path of the Cscope executable. */
		QString sCscopePath;
		
		/** The full path of the Ctags executable. */
		QString sCtagsPath;
		
		/** The full path of the Dot executable. */
		QString sDotPath;
		
		/** Whether the tag list should be visible. */
		bool bShowTagList;
		
		/** The widths of the tag list and editor panes inside an editor
			page. */
		SPLIT_SIZES siEditor;
		
		/** Whether the preview of Markdown files should be visible. */
		bool bShowMarkdownPreview;

		/** The widths of the text and the preview of a Markdown file, empty
			for equal widths. */
		SPLIT_SIZES siMarkdownPreview;

		/** Fonts for GUI elements. */
		QFont fonts[LAST_FONT + 1];
		
		/** Sort order of the tag lists. */
		CtagSort ctagSortOrder;
		
		/** Whether KScope should operate in code read-only mode. */
		bool bReadOnlyMode;
		
		/** Whether the last open project should be reloaded on start-up. */
		bool bLoadLastProj;
		
		/** Whether tags should be highlighted based on the current cursor
			position. */
		bool bAutoTagHl;
		
		/** Whether query page captions should use mnemonics for query types,
			instead of the full description. */
		bool bBriefQueryCaptions;
		
		/** Whether the warning should be displayed when file is modified on 
			disk by external process. */
		bool bWarnModifiedOnDisk;
		
		/** Should files be sorted automatically when a project is loaded. */
		bool bAutoSortFiles;
		
		/** A command line pattern for an external editor (in read-only
			mode.)*/
		QString sExtEditor;
		
		/** How KScope should treat time-consuming operations. */
		SysProfile profile;
		
		/** The type of popup menu to use in the embedded editor. */
		EditorPopup popup;
		
		/** The default orientation of call graphs. */
		QString sGraphOrient;
		
		/** Maximal number of called/calling functions per call graph node. */
		int nGraphMaxNodeDegree;
		
		/** Default view for the call graph dialogue. */
		int nDefGraphView;
		
		/** The look of the toolbar buttons in the main window. */
		ToolBarStyle toolBarStyle;
		
		/** Whether the file tree lists directories before files. */
		bool bTreeDirsFirst;
		
		/** Whether the file tree shows hidden files. */
		bool bTreeShowHidden;
		
		/** The program that opens images, empty if none was chosen. This is a
			path or a name, not a command line. */
		QString sImageViewer;
	};

	/** The current configuration parameters */
	ConfParams m_cp;

	/** Holds default values for the configuration parameters */
	static ConfParams s_cpDef;
	
	/** Write font preferences only if modified by the user (keep default
		setting otherwise) */
	bool m_bFontsChanged;

	KConfig* conf();
	void copyEarlierFile(const QString&);
	void loadWorkspaceState();
	static void fillDefaultFonts();
};

extern KScopeConfig& Config();

#endif
