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

#include <algorithm>
#include <QTimer>
#include <KLocalizedString>
#include <KTextEditor/Document>
#include <KTextEditor/View>
#include "editor/symbolcompletion.h"

Q_LOGGING_CATEGORY(lcCompletion, "kscope.editor.completion", QtInfoMsg)

bool SymbolCompletion::s_bACEnabled = false;
uint SymbolCompletion::s_nACMinChars = 0;
uint SymbolCompletion::s_nACDelay = 0;
uint SymbolCompletion::s_nACMaxEntries = 0;

/**
 * Class constructor.
 * @param	pEditor	The editor object for which symbol completion is required
 * @param	pParent	Parent object
 */
SymbolCompletion::SymbolCompletion(SymbolCompletion::Interface* pEditor,
	QObject* pParent) :
	KTextEditor::CodeCompletionModel(pParent),
	m_pEditor(pEditor)
{
	// Initialise member objects
	m_pCscope = new CscopeTool();
	m_pAutoCompTimer = new QTimer(this);
	m_pAutoCompTimer->setSingleShot(true);

	// Add entries to the completion list when they are available
	connect(m_pCscope, &CscopeTool::dataReady, this,
		&SymbolCompletion::slotAddEntry);

	// Show the completion list when the query finishes
	connect(m_pCscope, &CscopeTool::finished, this,
		&SymbolCompletion::slotQueryFinished);

	// Initiate automatic symbol completion when timer expires
	connect(m_pAutoCompTimer, &QTimer::timeout, this,
		&SymbolCompletion::slotAutoCompleteTimeout);
}

/**
 * Class destructor.
 */
SymbolCompletion::~SymbolCompletion()
{
	delete m_pCscope;
}

/**
 * Stops a completion process.
 * This includes killing a running query, and stoping the auto-completion
 * timer.
 */
void SymbolCompletion::abort()
{
	if (m_pCscope->isRunning()) {
		m_pCscope->kill();
		qCDebug(lcCompletion) << "query aborted";
	}

	if (m_pAutoCompTimer->isActive()) {
		m_pAutoCompTimer->stop();
		qCDebug(lcCompletion) << "auto-completion cancelled";
	}
}

/**
 * Returns the texts of the current completion list.
 * @return	The text of every entry, in list order
 */
QStringList SymbolCompletion::entryTexts() const
{
	QStringList slTexts;

	for (const Entry& entry : m_listEntries)
		slTexts.append(entry.sText);

	return slTexts;
}

/**
 * Configures auto-completion parameters.
 * @param	bEnabled	true to enable auto-completion, false otherwise
 * @param	nMinChars	Minimal number of characters a symbol needs to start
 *						auto-completion
 * @param	nDelay		Auto-completion time interval (in milliseconds)
 * @param	nMaxEntries	The maximal number of completion entries
 */
void SymbolCompletion::initAutoCompletion(bool bEnabled, uint nMinChars,
	uint nDelay, uint nMaxEntries)
{
	s_bACEnabled = bEnabled;
	s_nACMinChars = nMinChars;
	s_nACDelay = nDelay;
	s_nACMaxEntries = nMaxEntries;

	qCDebug(lcCompletion) << "auto-completion: enabled" << bEnabled
		<< "min chars" << nMinChars << "delay" << nDelay
		<< "max entries" << nMaxEntries;
}

/**
 * Starts a completion process immediately for the symbol currently under the
 * cursor in the editor object.
 * Symbol completion is only available if the cursor is positioned at the end
 * of the symbol.
 */
void SymbolCompletion::slotComplete()
{
	QString sSymbol;
	uint nPosInWord = 0;

	// Read the symbol currently under the cursor
	sSymbol = m_pEditor->getWordUnderCursor(&nPosInWord);

	// The completion was triggered by user
	m_bAutoCompletion = false;

	// start completion process, prefix is only on the left from the cursor
	complete(sSymbol.left(nPosInWord));
}

/**
 * Initiates an auto-completion timer.
 * When the timer times-out, is starts the symbol completion process.
 */
void SymbolCompletion::slotAutoComplete()
{
	if (s_bACEnabled)
		m_pAutoCompTimer->start((int)s_nACDelay);
}

/**
 * Creates a list of possible completions to the symbol currently being
 * edited.
 * @param	sPrefix		The symbol to complete
 * @param	nMaxEntries	The maximal number of entries to display
 */
void SymbolCompletion::complete(const QString& sPrefix, int nMaxEntries)
{
	// Create a regular expression to extract symbol names from the query
	// results
	m_reSymbol.setPattern(sPrefix + "[a-zA-Z0-9_]*");

	// If the new prefix is itself a prefix of the old one, we only need to
	// filter the current entries
	if (!m_sPrefix.isEmpty() && sPrefix.startsWith(m_sPrefix)) {
		qCDebug(lcCompletion) << "filtering: prefix" << sPrefix
			<< "extends" << m_sPrefix;
		filterEntries();
		m_sPrefix = sPrefix;
		slotQueryFinished(0);
		return;
	}

	// Prepare member variables
	m_sPrefix = sPrefix;
	m_nMaxEntries = nMaxEntries;
	m_listEntries.clear();
	m_bMessage = false;

	// Run the code-completion query
	qCDebug(lcCompletion) << "query: prefix" << sPrefix << "max" << nMaxEntries
		<< "auto" << m_bAutoCompletion;
	m_pCscope->query(CscopeTool::Definition, sPrefix + ".*");
}

/**
 * Removes from the current completion list all symbols that do not match
 * the current regular expression.
 * This function is used to aviod requerying the database on certain
 * situations.
 */
void SymbolCompletion::filterEntries()
{
	m_listEntries.removeIf([this](const Entry& entry) {
		return !m_reSymbol.match(entry.sText).hasMatch();
	});
}

/**
 * Conevrts the completion list into a single-entry one, containing the given
 * message.
 * @param	sMsg	The text of the message to include in the list.
 */
void SymbolCompletion::makeErrMsg(const QString& sMsg)
{
	// Replace the list with the message item, which is not insertable
	m_listEntries.clear();
	m_listEntries.append({sMsg, QString()});
	m_bMessage = true;

	// Make sure a new completion request will start a new query
	m_sPrefix.clear();
}

/**
 * Creates a new entry in the list when a query record is available.
 * This slot is connected to the dataReady() signal of the CscopeTool
 * object.
 * @param	pToken	Points to the head of a record's linked-list
 */
void SymbolCompletion::slotAddEntry(FrontendToken* pToken)
{
	QString sText;
	QRegularExpressionMatch match;

	// Do not add entries beyond the requested limit
	if (m_listEntries.count() > (int)m_nMaxEntries)
		return;

	// Get the line text
	pToken = pToken->getNext()->getNext()->getNext();
	sText = pToken->getData();

	// Find the symbol within the line
	match = m_reSymbol.match(sText);
	if (!match.hasMatch())
		return;

	// Add the new entry to the completion list
	m_listEntries.append({match.captured(0), sText});
}

/**
 * Displays a code completion list, based on the results of the last query.
 * @param	nRecords	(ingnored)
 */
void SymbolCompletion::slotQueryFinished(uint /* nRecords */)
{
	int nCount;

	// Get the number of entries
	nCount = m_listEntries.count();
	qCDebug(lcCompletion) << "query finished:" << nCount << "entries";

	// Do not show the box the only completion option is the prefix itself
	if (m_bAutoCompletion && (nCount == 1) &&
		(m_listEntries.first().sText == m_sPrefix)) {
		qCDebug(lcCompletion) << "only the prefix itself: no list";
		return;
	}

	// Check the number of entries in the list
	if (nCount == 0) {
		// No completion options, display an appropriate message
		makeErrMsg(i18n("No matching completion found..."));
	}
	else if (nCount > (int)m_nMaxEntries) {
		// The query has resulted in too many entries, display an
		// appropriate message
		makeErrMsg(i18n("Too many options..."));
	}
	else {
		// Sort the entries, and make sure they are unique
		std::stable_sort(m_listEntries.begin(), m_listEntries.end());
		auto itrEnd = std::unique(m_listEntries.begin(), m_listEntries.end(),
			[](const Entry& a, const Entry& b) { return a.sText == b.sText; });
		m_listEntries.erase(itrEnd, m_listEntries.end());
		m_bMessage = false;
	}

	// Display the completion list
	showList();
}

/**
 * Hands the current list to the editor view's completion widget.
 * The completion range covers the prefix to the left of the cursor (empty for
 * a message).
 */
void SymbolCompletion::showList()
{
	KTextEditor::View* pView = m_pEditor->getCompletionView();
	if (!pView) {
		qCWarning(lcCompletion) << "no view to show the completion list";
		return;
	}

	if (pView->isCompletionActive())
		pView->abortCompletion();

	beginResetModel();
	setRowCount(m_listEntries.count());
	endResetModel();

	const KTextEditor::Cursor cur = pView->cursorPosition();
	const int nStart = qMax(0, cur.column() - (int)m_sPrefix.length());
	pView->startCompletion(KTextEditor::Range(cur.line(), nStart, cur.line(),
		cur.column()), this);

	qCDebug(lcCompletion) << "list shown:" << m_listEntries.count()
		<< "entries, message" << m_bMessage;
	emit completionShown(m_listEntries.count());
}

/**
 * Provides the data of a completion list entry.
 * The symbol is shown in the Name column, the Cscope line text in the Postfix
 * column. A message only has a Name.
 * @param	index	The entry and column
 * @param	nRole	The requested role
 * @return	The data, or an invalid value
 */
QVariant SymbolCompletion::data(const QModelIndex& index, int nRole) const
{
	if (!index.isValid() || index.parent().isValid())
		return QVariant();

	if (index.row() < 0 || index.row() >= m_listEntries.count())
		return QVariant();

	if (nRole != Qt::DisplayRole)
		return QVariant();

	const Entry& entry = m_listEntries.at(index.row());
	if (index.column() == Name)
		return entry.sText;

	if (index.column() == Postfix && !m_bMessage)
		return entry.sComment;

	return QVariant();
}

/**
 * Inserts the selected symbol in place of the typed prefix.
 * A message entry inserts nothing.
 * @param	pView	The view showing the completion list
 * @param	word	The range of the completed prefix
 * @param	index	The selected entry
 */
void SymbolCompletion::executeCompletionItem(KTextEditor::View* pView,
	const KTextEditor::Range& word, const QModelIndex& index) const
{
	if (m_bMessage || index.row() < 0 || index.row() >= m_listEntries.count()) {
		qCDebug(lcCompletion) << "message entry: nothing inserted";
		return;
	}

	const QString& sSymbol = m_listEntries.at(index.row()).sText;
	pView->document()->replaceText(word, sSymbol);
	qCDebug(lcCompletion) << "inserted" << sSymbol;
}

/**
 * Prevents KTextEditor from starting this model on its own.
 * @return	false, always
 */
bool SymbolCompletion::shouldStartCompletion(KTextEditor::View* /* pView */,
	const QString& /* sInserted */, bool /* bUserInsertion */,
	const KTextEditor::Cursor& /* position */)
{
	return false;
}

/**
 * Returns the text used to filter the list while the user types.
 * Messages are never filtered away.
 * @param	pView		The view showing the completion list
 * @param	range		The completion range
 * @param	position	The cursor position
 * @return	The filter text
 */
QString SymbolCompletion::filterString(KTextEditor::View* pView,
	const KTextEditor::Range& range, const KTextEditor::Cursor& position)
{
	if (m_bMessage)
		return QString();

	return KTextEditor::CodeCompletionModelControllerInterface::filterString(
		pView, range, position);
}

/**
 * Keeps entries with equal names in the list (duplicates are removed when
 * the query finishes).
 * @return	false, always
 */
bool SymbolCompletion::shouldHideItemsWithEqualNames() const
{
	return false;
}

/**
 * Checks if the current symbol is eligible for auto-completion, and if so,
 * starts the completion process.
 * Auto-completion is performed for symbols that have the required minimal
 * number of entries, and the cursor is positioned at the end of the word.
 * This slot is connected to the timeout() signal of the auto-completion
 * timer.
 */
void SymbolCompletion::slotAutoCompleteTimeout()
{
	QString sPrefix;
	uint nPosInWord = 0, nLength;

	// Typing does not ask for Cscope: skipped silently
	if (!BaseTool::isAvailable(BaseTool::Cscope)) {
		qCDebug(lcCompletion) << "auto-completion skipped: Cscope has not passed"
			" its check";
		return;
	}

	// Read the symbol currently under the cursor
	sPrefix = m_pEditor->getWordUnderCursor(&nPosInWord);
	nLength = sPrefix.length();

	// Check conditions, and start the completion process
	if ((nLength >= s_nACMinChars) && (nPosInWord == nLength)) {
		qCDebug(lcCompletion) << "auto-completion for" << sPrefix;

		// The completion was triggered by auto-completion
		m_bAutoCompletion = true;
		complete(sPrefix, s_nACMaxEntries);
	}
	else {
		qCDebug(lcCompletion) << "auto-completion skipped for" << sPrefix
			<< "(length" << nLength << "position" << nPosInWord << ")";
	}
}
