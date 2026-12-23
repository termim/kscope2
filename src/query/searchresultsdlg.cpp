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

#include <QAction>
#include <QLineEdit>
#include <QLoggingCategory>
#include <QSignalBlocker>
#include <QStandardItemModel>
#include "query/searchresultsdlg.h"
#include "query/queryview.h"

Q_LOGGING_CATEGORY(lcSearchResults, "kscope.query.searchresults", QtInfoMsg)

int SearchResultsDlg::s_nType = PlainText;
bool SearchResultsDlg::s_bCaseSensitive = true;
bool SearchResultsDlg::s_bNegate = false;
QStringList SearchResultsDlg::s_slHistory;

/** The time in ms between the last change and the edited() signal. */
#define EDIT_DELAY 150

/**
 * Class constructor.
 * @param	pParent	The parent widget
 */
SearchResultsDlg::SearchResultsDlg(QWidget* pParent) : QDialog(pParent)
{
	setupUi(this);
	setModal(true);

	// Offer the texts of earlier searches, but start with an empty field
	m_pSearchHC->setDuplicatesEnabled(false);
	m_pSearchHC->setHistoryItems(s_slHistory);
	qCDebug(lcSearchResults) << "history entries" << s_slHistory.size();

	QLineEdit* pEdit = m_pSearchHC->lineEdit();
	pEdit->setClearButtonEnabled(true);
	m_pErrorAction = pEdit->addAction(
		QIcon(QStringLiteral(":/kscope/pics/tool_failed.svg")),
		QLineEdit::TrailingPosition);
	m_pErrorAction->setObjectName("error_action");
	m_pErrorAction->setVisible(false);
	m_sToolTip = m_pSearchHC->toolTip();

	// Select the last selected type radio button
	switch (s_nType) {
	case PlainText:
		m_pTextRadio->setChecked(true);
		break;
		
	case RegExp:
		m_pRegExpRadio->setChecked(true);
		break;
		
	case SimpRegExp:
		m_pSimpRegExpRadio->setChecked(true);
		break;
	}

	// Set the default value of the check-boxes
	m_pCaseSenCheck->setChecked(s_bCaseSensitive);
	m_pNegateCheck->setChecked(s_bNegate);
		
	// Terminate the dialogue when either the "OK" or "Cancel" buttons are
	// clicked
	connect(m_pOKButton, &QPushButton::clicked, this, &SearchResultsDlg::accept);
	connect(m_pCancelButton, &QPushButton::clicked, this, &QDialog::reject);

	// Tell about changes when the user stops typing
	m_timer.setSingleShot(true);
	m_timer.setInterval(EDIT_DELAY);
	connect(&m_timer, &QTimer::timeout, this, &SearchResultsDlg::edited);
	connect(m_pSearchHC, &QComboBox::editTextChanged, this,
		&SearchResultsDlg::slotChanged);
	connect(m_pColumnCB, &QComboBox::currentIndexChanged, this,
		&SearchResultsDlg::slotChanged);
	for (QAbstractButton* pButton : std::initializer_list<QAbstractButton*>{
		m_pTextRadio, m_pRegExpRadio, m_pSimpRegExpRadio, m_pCaseSenCheck,
		m_pNegateCheck}) {
		connect(pButton, &QAbstractButton::toggled, this,
			&SearchResultsDlg::slotChanged);
	}
}

/**
 * Class destructor.
 */
SearchResultsDlg::~SearchResultsDlg()
{
}

/**
 * Fits the list of columns to those of a view.
 * @param	sFirst		The title of the first column
 * @param	listHidden	The columns that the view does not show
 */
void SearchResultsDlg::setColumns(const QString& sFirst,
	const QList<int>& listHidden)
{
	auto* pModel = qobject_cast<QStandardItemModel*>(m_pColumnCB->model());

	m_pColumnCB->setItemText(0, sFirst);
	if (pModel == nullptr) {
		qCWarning(lcSearchResults) << "hidden columns cannot be disabled";
		return;
	}

	for (int nCol = 0; nCol < QueryView::AllColumns; nCol++)
		pModel->item(nCol)->setEnabled(!listHidden.contains(nCol));
}

/**
 * Determines the default column on which to search.
 * The column's name appears in the column combo-box.
 * @param	nCol	The column. All is selected instead of one that does not
 *					exist or is not shown
 */
void SearchResultsDlg::setColumn(int nCol)
{
	// Only changes by the user are reported
	const QSignalBlocker blocker(m_pColumnCB);
	const bool bUsable = nCol >= 0 && nCol < QueryView::AllColumns &&
		(m_pColumnCB->model()->index(nCol, 0).flags() & Qt::ItemIsEnabled);

	m_pColumnCB->setCurrentIndex(bUsable ? nCol : QueryView::AllColumns);
}

/**
 * @return	The selected column on which to perform the search, or
 *			QueryView::AllColumns
 */
int SearchResultsDlg::getColumn()
{
	return m_pColumnCB->currentIndex();
}

/**
 * @return	The type of search that is selected now
 */
int SearchResultsDlg::searchType() const
{
	if (m_pRegExpRadio->isChecked())
		return RegExp;

	return m_pSimpRegExpRadio->isChecked() ? SimpRegExp : PlainText;
}

/**
 * Creates a regular expression based on the given pattern and type of search.
 * @param	re	A regular expression object to set
 */
void SearchResultsDlg::getPattern(QRegularExpression& re)
{
	QString sPattern;
	
	sPattern = m_pSearchHC->currentText();
	
	// Create the regular expression
	switch (searchType()) {
	case PlainText:
		re.setPattern(QRegularExpression::escape(sPattern));
		break;
		
	case RegExp:
		re.setPattern(sPattern);
		break;
	
	case SimpRegExp:
		// Wildcard, matched anywhere in the text; '*' also matches '/'
		re.setPattern(QRegularExpression::wildcardToRegularExpression(sPattern,
			QRegularExpression::UnanchoredWildcardConversion |
			QRegularExpression::NonPathWildcardConversion));
		break;
	}
	
	// Set the case-(in)sensitive parameter
	re.setPatternOptions(m_pCaseSenCheck->isChecked() ?
		QRegularExpression::NoPatternOption :
		QRegularExpression::CaseInsensitiveOption);
}

/**
 * @return	The filter that the widgets describe now, or nothing if the text is
 *			empty or the pattern is invalid
 */
std::optional<QueryFilter> SearchResultsDlg::filter()
{
	QueryFilter filter;

	if (m_pSearchHC->currentText().isEmpty())
		return std::nullopt;

	getPattern(filter.re);
	if (!filter.re.isValid())
		return std::nullopt;

	filter.nCol = getColumn();
	filter.bNegate = isNegated();
	return filter;
}

/**
 * Forgets the texts of earlier searches, as they belong to a project.
 */
void SearchResultsDlg::resetHistory()
{
	qCDebug(lcSearchResults) << "history emptied:" << s_slHistory.size();
	s_slHistory.clear();
}

/**
 * Checks the pattern after a change, and starts the timer of the edited() signal.
 * An invalid pattern disables the OK button, and the text field shows the error.
 */
void SearchResultsDlg::slotChanged()
{
	QRegularExpression re;

	getPattern(re);
	const bool bValid = re.isValid();
	const QString sToolTip = bValid ? m_sToolTip : re.errorString();

	qCDebug(lcSearchResults) << "changed: column" << getColumn() << "type"
		<< searchType() << "case sensitive" << m_pCaseSenCheck->isChecked()
		<< "negate" << isNegated() << "valid" << bValid << "text length"
		<< m_pSearchHC->currentText().size();

	m_pOKButton->setEnabled(bValid);
	m_pErrorAction->setVisible(!bValid);
	m_pErrorAction->setToolTip(sToolTip);
	m_pSearchHC->setToolTip(sToolTip);

	if (bValid)
		m_timer.start();
	else
		m_timer.stop();
}

/**
 * Reads user values from the widgets, and closes the dialogue.
 * This slot is connected to the clicked() signal emitted by the "OK" button.
 */
void SearchResultsDlg::accept()
{
	const QString sText = m_pSearchHC->currentText();
	QRegularExpression re;

	getPattern(re);
	if (!re.isValid()) {
		qCDebug(lcSearchResults) << "accept refused, invalid pattern";
		return;
	}

	// Store the search parameters for the next invocation
	s_nType = searchType();
	s_bCaseSensitive = m_pCaseSenCheck->isChecked();
	s_bNegate = m_pNegateCheck->isChecked();
	qCDebug(lcSearchResults) << "accept, type" << s_nType << "case sensitive"
		<< s_bCaseSensitive << "negate" << s_bNegate << "empty text"
		<< sText.isEmpty();
	if (sText.isEmpty()) {
		QDialog::reject();
		return;
	}

	m_pSearchHC->addToHistory(sText);
	s_slHistory = m_pSearchHC->historyItems();

	// Close the dialogue
	QDialog::accept();
}

/**
 * Closes the dialogue. Changes are not reported any more: the owner reads the
 * result itself, and storing the text in the history can count as a change.
 * @param	nResult	The result code
 */
void SearchResultsDlg::done(int nResult)
{
	m_timer.stop();
	QDialog::done(nResult);
}
