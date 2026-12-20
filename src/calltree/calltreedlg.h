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
#include "calltree/savedtreedlg.h"
#include "ui_calltreelayout.h"

class QButtonGroup;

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
 * The default view and the button icons are shared by all dialogues; the
 * application sets them through the static setters, and stores settings
 * changes reported by the signals.
 * @author Elad Lahav
 */
class CallTreeDlg : public SavedTreeDlg, public Ui::CallTreeLayout
{
	Q_OBJECT
	
public: 
	explicit CallTreeDlg(QWidget* pParent = nullptr);
	~CallTreeDlg() override;
	
	void setRoot(const QString&);
	void applyPrefs() override;
	
	static void setDefaultView(int);
	static int defaultView();
	static void setIcons(const CallTreeIcons&);
	static const CallTreeIcons& icons();

signals:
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
	 * Emitted when the user asks to edit the graph font.
	 */
	void fontsRequested();

protected:
	void showEvent(QShowEvent*) override;
	QString fileFormat() const override;
	bool readContents(const QJsonObject&) override;
	QJsonObject contents() const override;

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

	/** The view to show when the dialogue is first displayed. */
	int m_nDefView;
	
	/** true once the view has been applied, on the first show. */
	bool m_bViewApplied = false;
};

#endif
