/***************************************************************************
 *
 * Copyright (C) 2005 Elad Lahav (elad_lahav@users.sourceforge.net)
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

#include <QButtonGroup>
#include <QCloseEvent>
#include <QFile>
#include <QFileDialog>
#include <QSaveFile>
#include <QShowEvent>
#include <QStackedWidget>
#include <QTextStream>
#include <QToolButton>
#include <KLocalizedString>
#include "calltreedlg.h"
#include "graphwidget.h"
#include "treewidget.h"
#include "graphprefdlg.h"
#include "sessionfile.h"

Q_LOGGING_CATEGORY(lcCallTree, "kscope.calltree.dlg", QtInfoMsg)

/** The currently supported version of saved call-tree files. */
#define FILE_VERSION		5

/**
 * @return	The default view shared by all dialogues (writable)
 */
static int& sharedDefaultView()
{
	static int nView = 0;
	return nView;
}

/**
 * @return	The button icons shared by all dialogues (writable)
 */
static CallTreeIcons& sharedIcons()
{
	static CallTreeIcons icons;
	return icons;
}

/**
 * Class constructor.
 * The dialogue is a separate window with the usual title bar buttons. It is not
 * deleted when closed: the owner deletes it after the closed() signal.
 * @param	pParent	The parent widget
 */
CallTreeDlg::CallTreeDlg(QWidget* pParent) : QWidget(pParent, Qt::Window)
{
	setupUi(this);

	// The view buttons select one of the pages of the stack; their ids are
	// the page numbers
	m_pViewButtons = new QButtonGroup(this);
	m_pViewButtons->setExclusive(true);
	m_pViewButtons->addButton(m_pGraphButton, 0);
	m_pViewButtons->addButton(m_pCalledButton, 1);
	m_pViewButtons->addButton(m_pCallingButton, 2);
	connect(m_pViewButtons, &QButtonGroup::idClicked, this,
		&CallTreeDlg::slotViewChanged);
	connect(m_pViewButtons, &QButtonGroup::idClicked, m_pStack,
		&QStackedWidget::setCurrentIndex);

	// Toolbar buttons
	connect(m_pSaveButton, &QToolButton::clicked, this,
		&CallTreeDlg::slotSaveClicked);
	connect(m_pZoomInButton, &QToolButton::clicked, this,
		&CallTreeDlg::slotZoomInClicked);
	connect(m_pZoomOutButton, &QToolButton::clicked, this,
		&CallTreeDlg::slotZoomOutClicked);
	connect(m_pRotateButton, &QToolButton::clicked, this,
		&CallTreeDlg::slotRotateClicked);
	connect(m_pPrefButton, &QToolButton::clicked, this,
		&CallTreeDlg::slotPrefClicked);

	// Set button icons
	const CallTreeIcons& ic = icons();
	m_pCalledButton->setIcon(ic.called);
	m_pCallingButton->setIcon(ic.calling);
	m_pGraphButton->setIcon(ic.graph);
	m_pSaveButton->setIcon(ic.saveAs);
	m_pZoomInButton->setIcon(ic.zoomIn);
	m_pZoomOutButton->setIcon(ic.zoomOut);
	m_pRotateButton->setIcon(ic.rotate);
	m_pPrefButton->setIcon(ic.pref);
	
	// Open the location of a call
	connect(m_pGraphWidget, &GraphWidget::lineRequested, this,
		&CallTreeDlg::lineRequested);
	connect(m_pCalledWidget, &TreeWidget::lineRequested, this,
		&CallTreeDlg::lineRequested);
	connect(m_pCallingWidget, &TreeWidget::lineRequested, this,
		&CallTreeDlg::lineRequested);
	
	// Report rotations, so the orientation can be stored
	connect(m_pGraphWidget, &GraphWidget::orientationChanged, this,
		&CallTreeDlg::orientationChanged);
	
	m_pCallingWidget->setMode(TreeWidget::Calling);
	
	// Get the default view (load() may override it)
	m_nDefView = defaultView();
}

/**
 * Class destructor.
 */
CallTreeDlg::~CallTreeDlg()
{
}

/**
 * @param	sFunc	The function to use as the root of the call tree
 */
void CallTreeDlg::setRoot(const QString& sFunc)
{
	m_sRoot = sFunc;
	
	// Set the root item in all views
	m_pGraphWidget->setRoot(sFunc);
	m_pCalledWidget->setRoot(sFunc);
	m_pCallingWidget->setRoot(sFunc);
}

/**
 * Sets the view shown by new dialogues.
 * @param	nView	The view (0 graph, 1 called tree, 2 calling tree); other
 *					values are ignored
 */
void CallTreeDlg::setDefaultView(int nView)
{
	if (nView < 0 || nView > 2) {
		qCWarning(lcCallTree) << "invalid default view" << nView;
		return;
	}
	
	sharedDefaultView() = nView;
}

/**
 * @return	The view shown by new dialogues
 */
int CallTreeDlg::defaultView()
{
	return sharedDefaultView();
}

/**
 * Sets the button icons of new dialogues.
 * @param	icons	The icons to use
 */
void CallTreeDlg::setIcons(const CallTreeIcons& icons)
{
	sharedIcons() = icons;
}

/**
 * @return	The button icons of new dialogues
 */
const CallTreeIcons& CallTreeDlg::icons()
{
	return sharedIcons();
}

/**
 * Selects the default view when the dialogue is first displayed.
 * @param	pEvent	Information on the show event
 */
void CallTreeDlg::showEvent(QShowEvent* pEvent)
{
	if (!pEvent->spontaneous() && !m_bViewApplied) {
		m_pViewButtons->button(m_nDefView)->setChecked(true);
		m_pStack->setCurrentIndex(m_nDefView);
		slotViewChanged(m_nDefView);
		m_bViewApplied = true;
	}
	
	QWidget::showEvent(pEvent);
}

/**
 * Informs the call tree manager that this object should be removed from the
 * list of call tree dialogues.
 * The close event is received when the dialogue is explicitly closed by the
 * user. This dialogue will not appear when the project is reopened, and it
 * is therefore safe to delete the graph file at this point.
 * @param	pEvent	Information on the closing event 
 */
void CallTreeDlg::closeEvent(QCloseEvent* pEvent)
{
	if (!m_sFilePath.isEmpty()) {
		qCDebug(lcCallTree) << "removing" << m_sFilePath;
		QFile::remove(m_sFilePath);
	}
		
	emit closed(this);
	QWidget::closeEvent(pEvent);
}

extern void yyinit(CallTreeDlg*, FILE*);
extern int yyparse();

/**
 * Restores a call tree from the given call tree file.
 * The file is kept until the user closes the dialogue.
 * @param	sProjPath	The full path of the project directory
 * @param	sFileName	The name of the call tree file to load
 * @return	true if successful, false otherwise
 */
bool CallTreeDlg::load(const QString& sProjPath, const QString& sFileName)
{
	QString sPath;
	FILE* pFile;
	int nVersion, nView, nResult;
	
	// The name comes from the project file
	if (!SessionFile::isValidName(sFileName))
		return false;
	
	// Create the full path name
	sPath = sProjPath + "/" + sFileName;
	
	// Open the file for reading
	pFile = fopen(QFile::encodeName(sPath).constData(), "r");
	if (pFile == nullptr) {
		qCWarning(lcCallTree) << "cannot open" << sPath;
		return false;
	}
		
	// Check file version
	if ((fscanf(pFile, "VERSION=%d\n", &nVersion) != 1) || 
		(nVersion != FILE_VERSION)) {
		qCWarning(lcCallTree) << "unsupported version in" << sPath;
		fclose(pFile);
		return false;
	}
		
	// Get default view
	if ((fscanf(pFile, "View=%d\n", &nView) == 1) &&
		(nView >= 0) &&
		(nView <= 2)) {
		m_nDefView = nView;
	}
	
	// Read the call trees and the graph stored on this file
	yyinit(this, pFile);
	nResult = yyparse();
		 
	// Close the file
	fclose(pFile);
	
	// Check the result returned by the parser
	if (nResult != 0) {
		qCWarning(lcCallTree) << "cannot parse" << sPath;
		return false;
	}
	
	// Store the file name
	m_sFileName = sFileName;
	m_sFilePath = sPath;
	
	qCDebug(lcCallTree) << "loaded" << sPath << "view" << m_nDefView
		<< "nodes" << m_pGraphWidget->getNodes().size();
	
	// Draw the graph
	m_pGraphWidget->draw();
	return true;
}

/**
 * Writes the contents of the call tree dialog to a call tree file.
 * This method is called for call trees before the owner project is
 * closed. A call tree that has a file uses it again. If writing fails, the
 * previous contents of the file are kept.
 * @param	sProjPath	The full path of the project directory
 * @return	true if successful, false otherwise
 */
bool CallTreeDlg::store(const QString& sProjPath)
{
	QString sFileName, sPath;
	int nView;
	
	// Get the file name to use
	sFileName = m_sFileName;
	if (sFileName.isEmpty())
		sFileName = SessionFile::freeName(sProjPath, m_sRoot);
	else
		qCDebug(lcCallTree) << "file name used again:" << sFileName;
	
	// Open a file for writing (create if necessary)
	sPath = sProjPath + "/" + sFileName;
	QSaveFile file(sPath);
	if (!file.open(QIODevice::WriteOnly)) {
		qCWarning(lcCallTree) << "cannot write" << sPath << file.errorString();
		return false;
	}
	
	QTextStream str(&file);
		
	// Write header (a dialogue that was never shown has no checked view
	// button: store the view it would show)
	nView = m_pViewButtons->checkedId();
	if (nView < 0)
		nView = m_nDefView;
	str << "VERSION=" << FILE_VERSION << "\n";
	str << "View=" << nView << "\n";
	
	// Save the contents of all widgets
	m_pCalledWidget->save(str);
	m_pCallingWidget->save(str);
	m_pGraphWidget->save(str);
	
	// Replace the previous file only if everything was written
	str.flush();
	if (str.status() != QTextStream::Ok || !file.commit()) {
		qCWarning(lcCallTree) << "cannot write" << sPath << file.errorString();
		return false;
	}
	
	m_sFileName = sFileName;
	m_sFilePath = sPath;
	qCDebug(lcCallTree) << "stored" << sPath;
	return true;
}

/**
 * Saves the graph to a dot file.
 * The user is prompted for a name to use for the file, and then graph
 * widget writes its information to this file (using the dot language).
 * This slot is connected to the clicked() signal of the "Save As..." button.
 */
void CallTreeDlg::slotSaveClicked()
{
	QString sFile;
	
	// Prompt the user for a file name
	sFile = QFileDialog::getSaveFileName(this);
	
	// Save the graph to a file (unless the user did not give a file name)
	if (!sFile.isEmpty()) {
		qCDebug(lcCallTree) << "export to" << sFile;
		m_pGraphWidget->save(sFile);
	}
}

/**
 * Increases the zoom factor of the graph.
 * This slot is connected to the clicked() signal of the "Zoom In" button.
 */
void CallTreeDlg::slotZoomInClicked()
{
	m_pGraphWidget->zoom(true);
	m_pGraphWidget->draw();
}

/**
 * Decreases the zoom factor of the graph.
 * This slot is connected to the clicked() signal of the "Zoom Out" button.
 */
void CallTreeDlg::slotZoomOutClicked()
{
	m_pGraphWidget->zoom(false);
	m_pGraphWidget->draw();
}

/**
 * Changes the graph's layout direction.
 * This slot is connected to the clicked() signal of the "Rotate" button.
 */
void CallTreeDlg::slotRotateClicked()
{
	m_pGraphWidget->rotate();
	m_pGraphWidget->draw();
}

/**
 * Opens the call graph preferences dialogue.
 * Requests for the colours and fonts pages are forwarded through
 * preferencesRequested(); a new maximal node degree is reported through
 * maxNodeDegreeChanged().
 * This slot is connected to the clicked() signal of the "Preferences" button.
 */
void CallTreeDlg::slotPrefClicked()
{
	GraphPrefDlg dlg(GraphWidget::maxNodeDegree(), this);
	int nMaxNodeDegree;
	
	connect(&dlg, &GraphPrefDlg::preferencesRequested, this,
		&CallTreeDlg::preferencesRequested);
	
	if (dlg.exec() != QDialog::Accepted)
		return;
		
	nMaxNodeDegree = dlg.getMaxNodeDegree();
	GraphWidget::setMaxNodeDegree(nMaxNodeDegree);
	qCDebug(lcCallTree) << "max node degree" << nMaxNodeDegree;
	emit maxNodeDegreeChanged(nMaxNodeDegree);
}

/**
 * Prepares the selected view.
 * This slot is called when the user chooses a different view through the
 * toggle buttons in the dialogue's toolbar.
 * @param	nView	Identifies the selected view
 */
void CallTreeDlg::slotViewChanged(int nView)
{
	switch (nView) {
	case 0:
		// Call graph
		setWindowTitle(i18n("Call Graph"));
		m_pGraphGroup->setEnabled(true);
		m_pHelpLabel->setText(i18n("Right-click a function node or an arrow "
			"head for more options."));
		break;
		
	case 1:
		// Called functions tree
		setWindowTitle(i18n("Called Functions Tree"));
		m_pGraphGroup->setEnabled(false);
		m_pHelpLabel->setText(i18n("Right-click a tree item for more "
			"options."));
		m_pCalledWidget->queryRoot();
		break;
		
	case 2:
		// Calling functions tree
		setWindowTitle(i18n("Calling Functions Tree"));
		m_pGraphGroup->setEnabled(false);
		m_pHelpLabel->setText(i18n("Right-click a tree item for more "
			"options."));
		m_pCallingWidget->queryRoot();
		break;
	}
	
	qCDebug(lcCallTree) << "view" << nView;
	setDefaultView(nView);
	emit defaultViewChanged(nView);
}
