/***************************************************************************
 *
 * Copyright (C) 2006 Elad Lahav (elad_lahav@users.sourceforge.net)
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

#include <QCloseEvent>
#include <QCompleter>
#include <QEvent>
#include <QFontDatabase>
#include <QLoggingCategory>
#include <QMessageBox>
#include <QTextBlock>
#include <QTextBrowser>
#include <QTextCursor>
#include <KLocalizedString>
#include "make/makedlg.h"
#include "app/historycombo.h"
#include "app/urlrequester.h"
#include "frontends/makefrontend.h"
#include "query/queryview.h"

Q_LOGGING_CATEGORY(lcMake, "kscope.make", QtInfoMsg)

/**
 * Class constructor.
 * The dialogue is a separate window with the usual title bar buttons.
 * @param	pParent	The parent widget
 */
MakeDlg::MakeDlg(QWidget* pParent) : QWidget(pParent, Qt::Window)
{
	setupUi(this);

	// Run or stop the make command
	connect(m_pMakeButton, &QPushButton::clicked, this, &MakeDlg::slotMake);
	connect(m_pStopButton, &QPushButton::clicked, this, &MakeDlg::slotStop);
	connect(m_pCommandHistory, &HistoryCombo::returnPressed, this,
		&MakeDlg::slotMake);

	// Show the output like a terminal, so that the carets of compilers are below
	// the text they point to
	const QFont font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
	qCDebug(lcMake) << "output font:" << font.family() << font.pointSize();
	m_pOutputBrowser->setFont(font);
	m_pErrorView->setFont(font);

	// Don't show the "Function" column
	m_pErrorView->setColumnHidden(0, true);
	
	// Create a new make front-end
	m_pMake = new MakeFrontend();
	connect(m_pMake, &Frontend::dataReady, this, &MakeDlg::slotShowOutput);
	connect(m_pMake, &Frontend::finished, this, &MakeDlg::slotFinished);
	connect(m_pMake, &MakeFrontend::error, this, &MakeDlg::slotAddError);
	
	// The Root URL control should browse directories
	m_pRootURL->setMode(UrlRequester::Directory);
	
	// Handle URL links in the browser
	m_pOutputBrowser->setOpenLinks(false);
	connect(m_pOutputBrowser, &QTextBrowser::anchorClicked, this,
		[this](const QUrl& url) { slotBrowserClicked(url.toString()); });
		
	// Handle selections in the error view
	connect(m_pErrorView, &QueryView::lineRequested, this,
		&MakeDlg::fileRequested);
		
	// Do not allow duplicates in the command history
	m_pCommandHistory->setDuplicatesEnabled(false);
	
	// Offer matching commands of the history in a list while typing; the
	// typed text only changes when an entry is chosen
	QCompleter* pCompleter = new QCompleter(m_pCommandHistory->model(), this);
	pCompleter->setCompletionMode(QCompleter::PopupCompletion);
	pCompleter->setCaseSensitivity(Qt::CaseSensitive);
	m_pCommandHistory->setCompleter(pCompleter);
}

/**
 * Class destructor.
 */
MakeDlg::~ MakeDlg()
{
	delete m_pMake;
}

/**
 * @return	The currently set make command
 */
QString MakeDlg::getCommand() const
{
	return m_pCommandHistory->currentText();
}

/**
 * @param	sCmd	The new make command to use
 */
void MakeDlg::setCommand(const QString& sCmd)
{
	m_pCommandHistory->setCurrentText(sCmd);
	m_pCommandHistory->addToHistory(sCmd);
}

/**
 * @return	The directory in which to run the make command
 */
QString MakeDlg::getDir() const
{
	return m_pRootURL->url();
}

/**
 * @param	sURL	The new root directory to use
 */
void MakeDlg::setDir(const QString& sURL)
{
	m_pRootURL->setUrl(sURL);
}

/**
 * Overrides the default close behaviour.
 * Makes sure that a window is not closed while a make process is running,
 * unless the user explicitly requests it. In this case, the make process
 * is killed.
 * @param	pEvent	The close event descriptor
 */
void MakeDlg::closeEvent(QCloseEvent* pEvent)
{
	// Check if a process is currently running
	if (m_pMake->isRunning()) {
		// Prompt the user
		switch (QMessageBox::question(this, i18n("Close Make Window"),
			i18n("A make process is running. Would you like to stop it first?"),
			QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel,
			QMessageBox::Yes)) {
		case QMessageBox::Yes:
			// Stop the process first
			qCDebug(lcMake) << "close prompt: stop the make process";
			m_pMake->kill();
			break;

		case QMessageBox::No:
			// Do nothing
			qCDebug(lcMake) << "close prompt: keep the make process";
			break;

		default:
			// Abort closing
			qCDebug(lcMake) << "close prompt: cancelled";
			pEvent->ignore();
			return;
		}
	}
	
	QWidget::closeEvent(pEvent);
}

/**
 * Gives the output the new colours when the palette has changed, for example
 * with another theme.
 * @param	pEvent	The event
 */
void MakeDlg::changeEvent(QEvent* pEvent)
{
	QWidget::changeEvent(pEvent);

	// The front-end is created after the widgets of the form
	if (pEvent->type() == QEvent::PaletteChange && m_pMake != nullptr)
		recolorOutput();
}

/**
 * Finds the colour of the result line.
 * The usual green and red are hard to read on a dark background.
 * @param	nState	SuccessState or ErrorState
 * @return	The colour for the current background
 */
QColor MakeDlg::resultColor(int nState) const
{
	const bool bDark = palette().color(QPalette::Base).lightness() < 128;

	if (nState == SuccessState)
		return bDark ? QColor(0x60, 0xc0, 0x60) : QColor(0x00, 0x80, 0x00);
	return bDark ? QColor(0xff, 0x80, 0x80) : QColor(0xff, 0x00, 0x00);
}

/**
 * Colours the links and the result in the output again: the browser gives them
 * a fixed colour when the text is added. Everything else follows the palette.
 */
void MakeDlg::recolorOutput()
{
	struct Part
	{
		int nPos;
		int nLength;
		QColor clr;
	};
	QList<Part> listParts;
	QTextDocument* pDoc = m_pOutputBrowser->document();

	// Collect the parts first, as new colours can merge the fragments
	for (QTextBlock block = pDoc->begin(); block.isValid();
		block = block.next()) {
		const int nState = block.userState();
		const bool bResult = nState == SuccessState || nState == ErrorState;

		for (auto itr = block.begin(); !itr.atEnd(); ++itr) {
			const QTextFragment frag = itr.fragment();
			if (bResult || frag.charFormat().isAnchor()) {
				listParts.append({frag.position(), frag.length(), bResult ?
					resultColor(nState) : palette().color(QPalette::Link)});
			}
		}
	}

	QTextCursor cursor(pDoc);
	cursor.beginEditBlock();
	for (const Part& part : std::as_const(listParts)) {
		QTextCharFormat fmt;

		fmt.setForeground(part.clr);
		cursor.setPosition(part.nPos);
		cursor.setPosition(part.nPos + part.nLength, QTextCursor::KeepAnchor);
		cursor.mergeCharFormat(fmt);
	}
	cursor.endEditBlock();

	qCDebug(lcMake) << "colours applied to" << listParts.size()
		<< "links and results";
}

/**
 * Starts a make process using the user-supplied command.
 * This slot is connected to the clicked() signal of the "Make" button.
 */
void MakeDlg::slotMake()
{
	QString sCommand;
	
	// Clear the current contents
	m_pOutputBrowser->clear();
	m_pErrorView->clear();
	
	// Run the make command
	sCommand = m_pCommandHistory->currentText();
	qCDebug(lcMake) << "make started:" << sCommand << "in" << m_pRootURL->url();
	if (!m_pMake->run("make", sCommand.split(" ", Qt::SkipEmptyParts),
		m_pRootURL->url())) {
		qCWarning(lcMake) << "make failed to run:" << m_pMake->getRunError();
		QMessageBox::critical(this, i18n("Error"), m_pMake->getRunError());
		return;
	}
		
	// Add the command to the command history
	m_pCommandHistory->addToHistory(sCommand);
		
	// Disbale the make button
	m_pMakeButton->setEnabled(false);
	m_pStopButton->setEnabled(true);
}

/**
 * Terminates the current make process.
 * This slot is connected to the clicked() signal of the stop button.
 */
void MakeDlg::slotStop()
{
	m_pMake->kill();
}

/**
 * Displays the parsed output, as generated by the MakeFrontend object.
 * This slot is connected to the dataReady() signal of the make front-end.
 * @param	pToken	Holds the parsed data
 */
void MakeDlg::slotShowOutput(FrontendToken* pToken)
{
	// The front-end has already decoded the text with the locale encoding,
	// which keeps the unicode quote characters of GCC, and turned it into HTML.
	// HTML would merge the spaces that align a caret with the line above it
	m_pOutputBrowser->append("<span style=\"white-space: pre-wrap\">" +
		pToken->getData() + "</span>");
}

/**
 * Displays the results of the make command.
 * This slot is connected to the finished() signal of the make front-end.
 */
void MakeDlg::slotFinished(uint)
{
	const bool bSuccess = (m_pMake->exitStatus() == QProcess::NormalExit) &&
		(m_pMake->exitCode() == 0);

	qCDebug(lcMake) << "make finished, exit code" << m_pMake->exitCode()
		<< m_pMake->exitStatus();

	// Add "Success" or "Error" at the end of the output
	const ResultState state = bSuccess ? SuccessState : ErrorState;
	m_pOutputBrowser->append(QStringLiteral("<font color=\"%1\"><b>%2</b></font>")
		.arg(resultColor(state).name(), bSuccess ? QStringLiteral("Success") :
		QStringLiteral("Error")));
	m_pOutputBrowser->document()->lastBlock().setUserState(state);
	
	// Re-enable the "Make" button
	m_pMakeButton->setEnabled(true);
	m_pStopButton->setEnabled(false);
}

/**
 * Emits the fileRequested() signal when a browser link is clicked.
 * This slot is called when a link in the output browser is clicked
 * (anchorClicked() signal).
 * @param	sURL	The requested URL
 */
void MakeDlg::slotBrowserClicked(const QString& sURL)
{
	QString sFile;
	QString sLine;
	
	// Extract the file name and the line number from the URL. The path may
	// contain an ampersand, too
	sFile = sURL.section('&', 0, -2);
	sLine = sURL.section('&', -1);
	
	// Add root path for relative paths
	if (!sFile.startsWith("/"))
		sFile = m_pRootURL->url() + "/" + sFile;
	
	// Emit the signal
	emit fileRequested(sFile, sLine.toUInt());
}

/**
 * Show an error/warning on a deidicated list.
 * This slot is connected to the error() signal of the make front-end.
 * @param	sFile	The file name containing the error/warning
 * @param	sLine	The line number
 * @param	sText	An explanation of the error
 */
void MakeDlg::slotAddError(const QString& sFile, const QString& sLine,
	const QString& sText)
{
	qCDebug(lcMake) << "error record added:" << sFile << sLine;
	m_pErrorView->addRecord("", sFile, sLine, sText);
}

