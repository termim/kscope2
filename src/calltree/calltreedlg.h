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

#ifndef CALLTREEDLG_H
#define CALLTREEDLG_H

#include <QIcon>
#include <QLoggingCategory>
#include <QWidget>
#include "calltree/graphprefdlg.h"
#include "ui_calltreelayout.h"

class QButtonGroup;

Q_DECLARE_LOGGING_CATEGORY(lcCallTree)

/**
 * Icons for the buttons of call tree dialogues.
 * The application passes them to CallTreeDlg::setIcons(). A null icon leaves
 * the button's text visible.
 */
struct CallTreeIcons
{
	/** The "Call Graph" view button. */
	QIcon graph;

	/** The "Called Functions Tree" view button. */
	QIcon called;

	/** The "Calling Functions Tree" view button. */
	QIcon calling;

	/** The "Save As..." button. */
	QIcon saveAs;

	/** The "Zoom In" button. */
	QIcon zoomIn;

	/** The "Zoom Out" button. */
	QIcon zoomOut;

	/** The "Rotate" button. */
	QIcon rotate;

	/** The "Preferences" button. */
	QIcon pref;
};

/**
 * A multiple-view window showing function call information.
 * The available views are:
 * - Call graph, showing both calling and call functions
 * - Called functions tree
 * - Calling functions tree
 * NOTE: This is class is now derived from QWidget instead of QDialog. This 
 * means that call-trees are independent windows, which can be maximised or
 * minimised.
 * The default view and the button icons are shared by all dialogues; the
 * application sets them through the static setters, and stores settings
 * changes reported by the signals.
 * @author Elad Lahav
 */
class CallTreeDlg : public QWidget, public Ui::CallTreeLayout
{
	Q_OBJECT
	
public: 
	explicit CallTreeDlg(QWidget* pParent = nullptr);
	~CallTreeDlg() override;
	
	void setRoot(const QString&);
	bool load(const QString&, const QString&);
	bool store(const QString&);
	void applyPrefs();
	
	/**
	 * @return	The name of the file that holds this call tree, empty if it was
	 *			neither loaded nor stored
	 */
	QString getFileName() const { return m_sFileName; }

	static void setDefaultView(int);
	static int defaultView();
	static void setIcons(const CallTreeIcons&);
	static const CallTreeIcons& icons();

signals:
	/**
	 * Emitted when the user makes a request to view the contents of a
	 * location in the source code.
	 * This can be the location of a call, the definition of a function,
	 * etc.
	 * @param	sPath	The full path of the file to show
	 * @param	nLine	The line number in this file
	 */
	void lineRequested(const QString& sPath, uint nLine);
	
	/**
	 * Emitted when the user closes the tree view.
	 * The receiver may delete the dialogue, but only after control returns
	 * to the event loop (deleteLater()).
	 * @param	pDlg	This dialogue
	 */
	void closed(CallTreeDlg* pDlg);
	
	/**
	 * Emitted when the user selects a view, which becomes the default view.
	 * @param	nView	The new default view (0 graph, 1 called, 2 calling)
	 */
	void defaultViewChanged(int nView);
	
	/**
	 * Emitted when the user changes the maximal node degree.
	 * @param	nDegree	The new value
	 */
	void maxNodeDegreeChanged(int nDegree);
	
	/**
	 * Emitted when the user rotates the graph.
	 * @param	sOrient	The new orientation
	 */
	void orientationChanged(const QString& sOrient);
	
	/**
	 * Emitted when the user asks to edit the graph colours or fonts.
	 * @param	nPage	The requested preferences page
	 */
	void preferencesRequested(GraphPrefDlg::Page nPage);

protected:
	void showEvent(QShowEvent*) override;
	void closeEvent(QCloseEvent*) override;

protected slots:
	void slotSaveClicked();
	void slotZoomInClicked();
	void slotZoomOutClicked();
	void slotRotateClicked();
	void slotPrefClicked();
	void slotViewChanged(int);
	
private:
	/** Makes the graph, called-tree and calling-tree buttons exclusive (ids
		0, 1, 2 select the matching page of m_pStack). */
	QButtonGroup* m_pViewButtons;

	/** The root function. */
	QString m_sRoot;
	
	/** The name of the file that holds the call tree in the project
		directory, if there is one. */
	QString m_sFileName;
	
	/** The full path of the file on which the call tree was saved 
		(empty if this graph was never stored). */
	QString m_sFilePath;
		
	/** The view to show when the dialogue is first displayed. */
	int m_nDefView;
	
	/** true once the view has been applied, on the first show. */
	bool m_bViewApplied = false;
};

#endif
