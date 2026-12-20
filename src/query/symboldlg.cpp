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

#include <QCheckBox>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QLoggingCategory>
#include <QPushButton>
#include <QRadioButton>
#include <QTreeWidget>
#include <KLocalizedString>
#include "query/symboldlg.h"
#include "app/historycombo.h"
#include "frontends/classquery.h"
#include "frontends/cscopetool.h"

Q_LOGGING_CATEGORY(lcSymbolDlg, "kscope.query.symbol", QtInfoMsg)

QStringList SymbolDlg::s_slHistory;

/**
 * Class constructor.
 * @param	pParent	Parent widget
 */
SymbolDlg::SymbolDlg(QWidget* pParent) : QDialog(pParent),
	// The progress object keeps a pointer to the hint list, so the form is
	// built first
	m_progress([this]() { setupUi(this); return m_pHintList; }())
{
	setModal(true);

	// Create a persistent Cscope process
	m_pCscope = new CscopeTool();
	
	// Initialise the hint list (hidden by default)
	m_pHintList->setColumnCount(1);
	m_pHintList->setHeaderLabels(QStringList() << i18n("Suggested Symbols"));
	m_pHintList->setRootIsDecorated(false);
	m_pHintList->hide();
	m_pHintGroup->hide();
	m_pBeginWithRadio->toggle();
	adjustSize();
	
	// Close the dialogue when either the "OK" or "Cancel" button are clicked
	connect(m_pOKButton, &QPushButton::clicked, this, &QDialog::accept);
	connect(m_pCancelButton, &QPushButton::clicked, this, &QDialog::reject);
	
	// Run a symbol completion query when the "Hint" button is clicked
	connect(m_pHintButton, &QPushButton::clicked, this,
		&SymbolDlg::slotHintClicked);
	
	// Add results to the hint list
	connect(m_pCscope, &Frontend::dataReady, this,
		&SymbolDlg::slotHintDataReady);

	// Set hint button availability based on the type of query
	connect(m_pTypeCombo, &QComboBox::activated, this,
		&SymbolDlg::slotTypeChanged);
		
	// Selecting an item in the hint list sets it as the current text	
	connect(m_pHintList, &QTreeWidget::currentItemChanged, this,
		&SymbolDlg::slotHintItemSelected);
	
	// Double-clicking an item in the hint list accepts that item as the
	// result of the query (i.e., the item is selcted and the dialogue is
	// closed)
	connect(m_pHintList, &QTreeWidget::itemDoubleClicked, this,
		&QDialog::accept);
		
	// Refresh the hint list when the hint options change
	connect(m_pBeginWithRadio, &QRadioButton::toggled, this,
		&SymbolDlg::slotHintOptionChanged);
	connect(m_pContainRadio, &QRadioButton::toggled, this,
		&SymbolDlg::slotHintOptionChanged);
		
	// Show hint query progress information
	connect(m_pCscope, &Frontend::progress, this,
		&SymbolDlg::slotHintProgress);
	connect(m_pCscope, &Frontend::finished, this,
		&SymbolDlg::slotHintFinished);
}

/**
 * Class destructor.
 */
SymbolDlg::~SymbolDlg()
{
	delete m_pCscope;
}

/**
 * Displays the requested type of query in the type combo-box.
 * @param	nType	The requested type
 */
void SymbolDlg::setType(uint nType)
{
	m_pTypeCombo->setCurrentIndex(nType);
	slotTypeChanged(nType);
}

/**
 * Suggests a symbol. The text is selected, so that typing replaces it.
 * @param	sSymbol	The initial text of the combo-box
 */
void SymbolDlg::setSymbol(const QString& sSymbol)
{
	m_pSymbolHC->setCurrentText(sSymbol);
	m_pSymbolHC->lineEdit()->selectAll();
}

/**
 * @param	slSymHistory	A list of previously queried symbols
 */
void SymbolDlg::setHistory(QStringList& slSymHistory)
{
	m_pSymbolHC->setHistoryItems(slSymHistory);
}

/**
 * @return	The current text of the symbol combo-box
 */
QString SymbolDlg::getSymbol() const
{
	QString sResult;
	
	sResult = m_pSymbolHC->currentText().trimmed();
	if (m_pSubStringCheck->isEnabled() && m_pSubStringCheck->isChecked())
		sResult = ".*" + sResult + ".*";
		
	return sResult;
}

/**
 * @return	The type of query requested by the user
 * @note	The returned value does not conform to the type used for running
 * 			Cscope queries. Use getQueryType() to translate between these
 *			values.
 */
uint SymbolDlg::getType() const
{
	return m_pTypeCombo->currentIndex();
}

/**
 * @return	true for a case-sensitive query, false if the user checked the
 *			"Case Insensitive" box
 */
bool SymbolDlg::getCase() const
{
	return !m_pCaseCheck->isChecked();
}

/**
 * A convinience static function for creating and showing SymbolDlg dialogue.
 * @param	pParent		The parent widget
 * @param	nType		The type of query requested by the user (may be
 *						changed in the dialogue)
 * @param	sSymbol		The initial text of the combo-box
 * @return	The text entered by the user in the symbol combo-box, or an empty
 *			string if the dialogue was cancelled
 */
QString SymbolDlg::promptSymbol(QWidget* pParent, uint& nType, 
	const QString& sSymbol, bool& bCase)
{
	SymbolDlg dlg(pParent);
	
	// Initialise the dialogue
	dlg.setType(nType);
	dlg.setHistory(s_slHistory);
	dlg.setSymbol(sSymbol);
	
	// Display the dialogue
	if (dlg.exec() != QDialog::Accepted)
		return "";
	
	// Return the text entered by the user
	nType = dlg.getType();
	qCDebug(lcSymbolDlg) << "type chosen:" << nType;
	bCase = dlg.getCase();
	dlg.m_pSymbolHC->addToHistory(dlg.getSymbol());
	s_slHistory = dlg.m_pSymbolHC->historyItems();
	return dlg.getSymbol();
}

/**
 * @param	nType	A type of this dialogue
 * @return	true for the queries about classes and the class hierarchy, false for
 *			those of Cscope
 */
bool SymbolDlg::isClassEntry(uint nType)
{
	return nType >= ClassMembers && nType <= ClassTree;
}

/**
 * Translates a symbol dialogue type into a query type (@see CscopeTool,
 * ClassQuery).
 * @param	nType	The type to translate
 * @return	A query type matching the symbol dialogue type
 */
uint SymbolDlg::getQueryType(uint nType)
{
	if (nType == CallTree || nType == ClassTree)
		return CscopeTool::None;
		
	if (isClassEntry(nType))
		return ClassQuery::Members + (nType - ClassMembers);
		
	if (nType <= Text)
		return nType;
		
	return nType + 1;
}

/**
 * Runs a symbol definition query, looking for symbols starting with the
 * currently entered text.
 * If the hint list is not visible, it is shown first.
 * This slot is connected to the clicked() signal of the "Hint" button.
 */
void SymbolDlg::slotHintClicked()
{
	QString sText, sRegExp;
	
	// Show the hint list if necessary
	if (!m_pHintList->isVisible()) {
		m_pHintList->show();
		m_pHintGroup->show();
		adjustSize();
	}
	
	// Clear the previous contents
	m_pHintList->clear();
	
	// Get the currently entered text (must have at least one character)
	sText = m_pSymbolHC->currentText().trimmed();
	if (sText.isEmpty())
		return;

	// Create the regular expression
	if (m_pBeginWithRadio->isChecked())
		sRegExp = sText + "[a-zA-Z0-9_]*";
	else	
		sRegExp = "[a-zA-Z0-9_]*" + sText + "[a-zA-Z0-9_]*";
	
	m_reHint.setPattern(sRegExp);
	qCDebug(lcSymbolDlg) << "hint query started:" << sRegExp << "mode"
		<< (m_pBeginWithRadio->isChecked() ? "begin-with" : "contains");

	// Run a Cscope symbol definition query using a regular expression
	m_pCscope->query(CscopeTool::Definition, sRegExp);
}

/**
 * Called when a new record is ready to be added to the hint list.
 * NOTE: Cscope 15.5 has a bug where the "function" field of the record
 * displays the regular expression instead of the matched symbol name. For
 * this reason, we need to extract the symbol from the "Text" field.
 * @param	pToken	The head of the record's token list
 */
void SymbolDlg::slotHintDataReady(FrontendToken* pToken)
{
	QString sText;
	QRegularExpressionMatch match;

	// Get the line text
	pToken = pToken->getNext()->getNext()->getNext();
	sText = pToken->getData();

	// Find the symbol within the line
	match = m_reHint.match(sText);
	if (!match.hasMatch())
		return;
	
	// Find the symbol within the list, if found - do not add
	if (!m_pHintList->findItems(match.captured(0), Qt::MatchExactly |
		Qt::MatchCaseSensitive, 0).isEmpty()) {
		qCDebug(lcSymbolDlg) << "hint skipped as duplicate:" << match.captured(0);
		return;
	}

	// Add a list item
	qCDebug(lcSymbolDlg) << "hint added:" << match.captured(0);
	m_pHintList->addTopLevelItem(new QTreeWidgetItem(QStringList()
		<< match.captured(0)));

}

/**
 * Sets the text of a selected hint list item as the current text of the
 * symbol combo-box. 
 * This slot is connected to the doubleClicked() signal of the hint list-view.
 * @param	pItem	The clicked list item
 */
void SymbolDlg::slotHintItemSelected(QTreeWidgetItem* pItem)
{
	// Clearing the list makes no item current
	if (pItem == nullptr)
		return;

	m_pSymbolHC->setCurrentText(pItem->text(0));
}

/**
 * Refreshes the hint list based on the newly selected option.
 * This slot is connected to the toggled() signal of the hint options radio
 * buttons.
 * NOTE: The list is only refreshed if the system profile is set to Fast, and if
 * the type of query has hints.
 * @param	bOn	true if the button was toggled on
 */
void SymbolDlg::slotHintOptionChanged(bool bOn)
{
	if (bOn && fastProfile() && m_pHintButton->isEnabled())
		slotHintClicked();
}

/**
 * @return	The system profile flag (true for Fast, the default)
 */
bool& SymbolDlg::fastProfile()
{
	static bool bFast = true;

	return bFast;
}

/**
 * Sets the system profile used by symbol dialogues.
 * With the Fast profile, changing the hint option re-runs the hint query.
 * @param	bFast	true for the Fast profile, false for Slow
 */
void SymbolDlg::setFastProfile(bool bFast)
{
	fastProfile() = bFast;
}

/**
 * Display a progress bar while the hint query is working.
 * This slot is connected to the progress() signal emitted by the Cscope
 * frontend object.
 * @param	nProgress	Progress value
 * @param	nTotal		The final expected value
 */
void SymbolDlg::slotHintProgress(int nProgress, int nTotal)
{
	m_progress.setProgress(nProgress, nTotal);
}

/**
 * Destroys all progress information widget when the query process terminates.
 * This slot is connected to the finished() signal emitted by the Cscope
 * process.
 */
void SymbolDlg::slotHintFinished(uint /* ignored */)
{
	m_progress.finished();
}

/**
 * Enables/disables the hint button and the sub-string search, based on the newly
 * selected type. Both are done by Cscope, which the queries about classes do not
 * use.
 * This slot is connected to the activated() signal of the type combo-box.
 * @param	nType	The newly selected type
 */
void SymbolDlg::slotTypeChanged(int nType)
{
	const bool bClass = isClassEntry(nType);

	m_pHintButton->setEnabled(nType != FileName && nType != Including && !bClass);
	m_pSubStringCheck->setEnabled(!bClass);
}

