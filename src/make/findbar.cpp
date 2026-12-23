/***************************************************************************
 *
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

#include <QKeyEvent>
#include <QLoggingCategory>
#include <QScrollBar>
#include <QShortcut>
#include <QStyle>
#include <QTextBlock>
#include <QTextBrowser>
#include <QTextCursor>
#include "make/findbar.h"

Q_LOGGING_CATEGORY(lcFindBar, "kscope.make.findbar", QtInfoMsg)

namespace
{
/** Time between the last change of the text and the search, in milliseconds. */
const int TYPE_DELAY = 150;

/** The share of the selection colour in the background of a match. */
const qreal MATCH_COLOUR = 0.35;

/**
 * Mixes two colours.
 * @param	clr1	The first colour
 * @param	clr2	The second colour
 * @param	dShare	The share of the first colour, from 0 to 1
 * @return	The new colour
 */
QColor mixColours(const QColor& clr1, const QColor& clr2, qreal dShare)
{
	return QColor::fromRgbF(clr1.redF() * dShare + clr2.redF() * (1 - dShare),
		clr1.greenF() * dShare + clr2.greenF() * (1 - dShare),
		clr1.blueF() * dShare + clr2.blueF() * (1 - dShare));
}
}

/**
 * Class constructor.
 * @param	pParent	The parent widget
 */
FindBar::FindBar(QWidget* pParent) : QWidget(pParent)
{
	setupUi(this);
	m_pResultLabel->hide();
	m_pPrevButton->setEnabled(false);
	m_pNextButton->setEnabled(false);
	m_pCloseButton->setIcon(style()->standardIcon(QStyle::SP_TitleBarCloseButton,
		nullptr, this));
	hide();

	m_typeTimer.setSingleShot(true);
	m_typeTimer.setInterval(TYPE_DELAY);
	connect(&m_typeTimer, &QTimer::timeout, this, &FindBar::search);
	m_updateTimer.setSingleShot(true);
	m_updateTimer.setInterval(0);
	connect(&m_updateTimer, &QTimer::timeout, this, &FindBar::highlight);

	connect(m_pFindEdit, &QLineEdit::textChanged, this, &FindBar::slotTextChanged);
	connect(m_pCaseCheck, &QCheckBox::toggled, this, &FindBar::slotTextChanged);
	connect(m_pPrevButton, &QPushButton::clicked, this, [this]() { goTo(true); });
	connect(m_pNextButton, &QPushButton::clicked, this, [this]() { goTo(false); });
	connect(m_pCloseButton, &QToolButton::clicked, this, &FindBar::closeBar);

	// Tell Shift+Enter from Enter
	m_pFindEdit->installEventFilter(this);
}

/**
 * Sets the text browser to search. Must be called once, before the bar is opened.
 * @param	pOutput	The text browser, on the same page as this bar
 */
void FindBar::setOutput(QTextBrowser* pOutput)
{
	m_pOutput = pOutput;
	connect(pOutput, &QTextBrowser::textChanged, this, &FindBar::slotOutputChanged);
	connect(pOutput->verticalScrollBar(), &QScrollBar::valueChanged, this,
		&FindBar::slotOutputChanged);
	pOutput->viewport()->installEventFilter(this);

	m_pEscape = new QShortcut(QKeySequence(Qt::Key_Escape), pOutput->parentWidget(),
		this, &FindBar::closeBar, Qt::WidgetWithChildrenShortcut);
	m_pEscape->setEnabled(false);
}

/**
 * Shows the bar, and lets the user type.
 * Text that is selected within one line of the output becomes the text to find.
 */
void FindBar::openBar()
{
	const bool bWasOpen = !isHidden();

	// The match of the old text must not replace a text that was typed just now
	if (m_typeTimer.isActive())
		search();

	QString sSelected = m_pOutput->textCursor().selectedText();

	show();
	m_pEscape->setEnabled(true);

	// Lines are separated by special characters here. The current match is selected, too,
	// but the case that the user has typed should stay
	sSelected.replace(QChar::Nbsp, ' ');
	const bool bUse = !sSelected.isEmpty() &&
		!sSelected.contains(QChar::ParagraphSeparator) &&
		!sSelected.contains(QChar::LineSeparator) &&
		sSelected.compare(m_pFindEdit->text(), m_pCaseCheck->isChecked() ?
		Qt::CaseSensitive : Qt::CaseInsensitive) != 0;
	qCDebug(lcFindBar) << "opened, was open:" << bWasOpen << "use selection:" << bUse;
	if (bUse)
		m_pFindEdit->setText(sSelected);
	else if (!bWasOpen)
		slotTextChanged();

	// Nobody is typing yet
	if (m_typeTimer.isActive())
		search();

	m_pFindEdit->setFocus();
	m_pFindEdit->selectAll();
}

/**
 * Hides the bar, removes the highlights and moves the focus to the output.
 * The current match stays selected.
 */
void FindBar::closeBar()
{
	qCDebug(lcFindBar) << "closed";

	// The selection stays, so it has to fit the text when the bar is opened again
	if (m_typeTimer.isActive())
		search();

	m_updateTimer.stop();
	m_pEscape->setEnabled(false);
	hide();
	m_pOutput->setExtraSelections({});
	m_pOutput->setFocus();
}

/**
 * Handles Enter and Shift+Enter in the text field, and a new size of the output.
 * @param	pObj	The text field or the viewport of the output
 * @param	pEvent	The event
 * @return	true if the event was handled
 */
bool FindBar::eventFilter(QObject* pObj, QEvent* pEvent)
{
	if (pObj == m_pFindEdit && pEvent->type() == QEvent::KeyPress) {
		const auto* pKey = static_cast<QKeyEvent*>(pEvent);

		if (pKey->key() == Qt::Key_Return || pKey->key() == Qt::Key_Enter) {
			goTo(pKey->modifiers().testFlag(Qt::ShiftModifier));
			return true;
		}
	}
	else if (pObj != m_pFindEdit && pEvent->type() == QEvent::Resize) {
		slotOutputChanged();
	}

	return QWidget::eventFilter(pObj, pEvent);
}

/**
 * Gives the highlights the colours of a new palette.
 * @param	pEvent	The event
 */
void FindBar::changeEvent(QEvent* pEvent)
{
	QWidget::changeEvent(pEvent);

	if (pEvent->type() == QEvent::PaletteChange && m_pOutput != nullptr)
		slotOutputChanged();
}

/**
 * Goes to the first match from the start of the current one, and highlights the others.
 * Long output takes a while to search, so this waits until the user stops typing.
 */
void FindBar::search()
{
	m_typeTimer.stop();
	find(false, true);
	highlight();
}

/**
 * Handles the commands for the next and the previous match.
 * @param	bBackward	true to search towards the start
 */
void FindBar::goTo(bool bBackward)
{
	// The user has not waited for the match of the new text
	if (m_typeTimer.isActive())
		search();

	find(bBackward);
}

/**
 * Selects the next or previous match. The search goes on at the other end of the
 * output.
 * @param	bBackward		true to search towards the start
 * @param	bFromCurrent	true if the current match may be found again, as while the
 *							user types more letters
 */
void FindBar::find(bool bBackward, bool bFromCurrent)
{
	const QString sText = m_pFindEdit->text();
	QTextDocument* pDoc = m_pOutput->document();
	QTextCursor cursor = m_pOutput->textCursor();
	QTextDocument::FindFlags flags;

	if (sText.isEmpty())
		return;

	if (bBackward)
		flags |= QTextDocument::FindBackward;
	if (m_pCaseCheck->isChecked())
		flags |= QTextDocument::FindCaseSensitively;
	if (bFromCurrent)
		cursor.setPosition(cursor.selectionStart());

	QTextCursor match = pDoc->find(sText, cursor, flags);

	// A search from the start has seen everything
	const bool bWrap = match.isNull() && (bBackward || cursor.position() > 0);
	if (bWrap) {
		QTextCursor start(pDoc);
		if (bBackward)
			start.movePosition(QTextCursor::End);
		match = pDoc->find(sText, start, flags);
	}

	qCDebug(lcFindBar) << "find: text length" << sText.size() << "case sensitive"
		<< m_pCaseCheck->isChecked() << "backward" << bBackward << "wrapped" << bWrap
		<< "found" << !match.isNull();
	if (!match.isNull()) {
		m_pOutput->setTextCursor(match);
	}
	else if (m_pOutput->textCursor().hasSelection()) {
		// The selection would look like a match
		cursor.setPosition(cursor.selectionStart());
		m_pOutput->setTextCursor(cursor);
	}
	showFound(!match.isNull());
}

/**
 * Shows or hides the message "No matches".
 * @param	bFound	true if there is a match, or no text to find
 */
void FindBar::showFound(bool bFound)
{
	m_nSearched = m_pOutput->document()->characterCount();
	m_pResultLabel->setVisible(!bFound);
}

/**
 * Shows or removes the message "No matches" after new output. Only the part that is new
 * since the last search is searched.
 */
void FindBar::checkNewOutput()
{
	QTextDocument* pDoc = m_pOutput->document();
	const int nLength = pDoc->characterCount();

	if (nLength == m_nSearched)
		return;

	// The last line may have become longer
	const int nStart = pDoc->findBlock(qMax(0, m_nSearched - 1)).position();
	const QTextCursor match = pDoc->find(m_pFindEdit->text(), qMax(0, nStart),
		m_pCaseCheck->isChecked() ? QTextDocument::FindCaseSensitively :
		QTextDocument::FindFlags());
	showFound(!match.isNull());
}

/**
 * Highlights all matches in the visible lines of the output.
 */
void FindBar::highlight()
{
	QList<QTextEdit::ExtraSelection> listMatches;
	const QString sText = m_pFindEdit->text();
	const Qt::CaseSensitivity cs = m_pCaseCheck->isChecked() ? Qt::CaseSensitive :
		Qt::CaseInsensitive;

	if (isHidden())
		return;

	if (!sText.isEmpty()) {
		const QRect rect = m_pOutput->viewport()->rect();
		const QTextBlock blockEnd = m_pOutput->cursorForPosition(rect.bottomRight())
			.block().next();
		const QPalette pal = m_pOutput->palette();
		QTextEdit::ExtraSelection match;

		// Only the background, so that links keep their colour
		match.format.setBackground(mixColours(pal.color(QPalette::Highlight),
			pal.color(QPalette::Base), MATCH_COLOUR));
		for (QTextBlock block = m_pOutput->cursorForPosition(rect.topLeft()).block();
			block.isValid() && block != blockEnd; block = block.next()) {
			// As QTextDocument::find() does
			const QString sLine = block.text().replace(QChar::Nbsp, ' ');

			for (qsizetype nPos = sLine.indexOf(sText, 0, cs); nPos >= 0;
				nPos = sLine.indexOf(sText, nPos + sText.size(), cs)) {
				match.cursor = QTextCursor(block);
				match.cursor.setPosition(block.position() + int(nPos));
				match.cursor.setPosition(block.position() + int(nPos + sText.size()),
					QTextCursor::KeepAnchor);
				listMatches.append(match);
			}
		}

		if (!m_pResultLabel->isHidden() || m_nSearched == 0)
			checkNewOutput();
	}

	qCDebug(lcFindBar) << "highlights:" << listMatches.size();
	m_pOutput->setExtraSelections(listMatches);
}

/**
 * Plans a new search when the text or Case Sensitive has changed.
 */
void FindBar::slotTextChanged()
{
	const bool bText = !m_pFindEdit->text().isEmpty();

	m_pPrevButton->setEnabled(bText);
	m_pNextButton->setEnabled(bText);
	if (!bText)
		showFound(true);

	// The search renews the highlights
	m_updateTimer.stop();
	m_typeTimer.start();
}

/**
 * Plans new highlights when other lines or other colours are shown.
 */
void FindBar::slotOutputChanged()
{
	// Another run of make starts with an empty output
	if (m_pOutput->document()->characterCount() < m_nSearched)
		m_nSearched = 0;

	if (!isHidden() && !m_typeTimer.isActive())
		m_updateTimer.start();
}
