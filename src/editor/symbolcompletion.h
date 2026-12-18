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

#ifndef SYMBOLCOMPLETION_H
#define SYMBOLCOMPLETION_H

#include <QList>
#include <QLoggingCategory>
#include <QRegularExpression>
#include <QStringList>
#include <KTextEditor/CodeCompletionModel>
#include <KTextEditor/CodeCompletionModelControllerInterface>
#include "frontends/cscopefrontend.h"

class QTimer;
namespace KTextEditor { class View; }

Q_DECLARE_LOGGING_CATEGORY(lcCompletion)

/**
 * This class executes symbol definition queries based on symbol prefixes.
 * The results are displayed as symbol completion lists, using the
 * KTextEditor completion widget.
 * The model is not registered with the view: KTextEditor never starts it on
 * its own. Instead, the list is shown with View::startCompletion() once the
 * Cscope query finishes.
 * @author Albert Yosher
 */
class SymbolCompletion : public KTextEditor::CodeCompletionModel,
	public KTextEditor::CodeCompletionModelControllerInterface
{
	Q_OBJECT
	Q_INTERFACES(KTextEditor::CodeCompletionModelControllerInterface)

public:
	/**
	 * A pure-virtual class that allows a SymbolCompletion object access to
	 * text-editing objects.
	 * Classes that wish to utilise SymbolCompletion need to inplement this
	 * interface.
	 * @author Albert Yosher
	 */
	struct Interface
	{
		/**
	 	 * Class destructor.
	 	 * NOTE: A virtual destructor is required by GCC 4.0
		 */
		virtual ~Interface() {}

		/**
		 * Returns the word currently under the editing cursor.
		 * Symbol completion will be provided for this word only if the cursor
		 * is positioned at the end of this word.
		 * @param	pPosInWord	Set this value to the offset in the word on
		 * 						which the cursor is positioned
		 */
		virtual QString getWordUnderCursor(uint* pPosInWord) = 0;

		/**
		 * Returns the view in which the completion list is displayed.
		 * @return	The view that shows the completion list, or nullptr
		 */
		virtual KTextEditor::View* getCompletionView() = 0;
	};

	explicit SymbolCompletion(SymbolCompletion::Interface*,
		QObject* pParent = nullptr);
	~SymbolCompletion() override;

	void abort();
	QStringList entryTexts() const;

	/**
	 * @return	true if the current list holds a single message instead of
	 *			completion entries
	 */
	bool isMessage() const { return m_bMessage; }

	static void initAutoCompletion(bool, uint, uint, uint);

	QVariant data(const QModelIndex& index, int nRole) const override;
	void executeCompletionItem(KTextEditor::View* pView,
		const KTextEditor::Range& word,
		const QModelIndex& index) const override;
	bool shouldStartCompletion(KTextEditor::View* pView,
		const QString& sInserted, bool bUserInsertion,
		const KTextEditor::Cursor& position) override;
	QString filterString(KTextEditor::View* pView,
		const KTextEditor::Range& range,
		const KTextEditor::Cursor& position) override;
	bool shouldHideItemsWithEqualNames() const override;

public slots:
	void slotComplete();
	void slotAutoComplete();

signals:
	/**
	 * Emitted after the completion list was handed to the view.
	 * @param	nEntries	The number of list entries (1 for a message)
	 */
	void completionShown(int nEntries);

private:
	/**
	 * Symbol completion entry object, used in the completion list.
	 * Implements the operator required for sorting the completion list.
	 * @author Albert Yosher
	 */
	struct Entry
	{
		/** The symbol (or the message text). */
		QString sText;

		/** The Cscope line text in which the symbol was found. */
		QString sComment;

		/**
		 * Determines whether a given entry is greater than this one.
		 * @param	other	The entry to compare with
		 * @return	true if this entry sorts before the given one
		 */
		bool operator<(const Entry& other) const {
			return sText < other.sText;
		}
	};

	/** Editor object for which symbol completion is provided. */
	Interface* m_pEditor;

	/** Cscope process used to run completion queries. */
	CscopeFrontend* m_pCscope;

	/** The prefix used for the current query. */
	QString m_sPrefix;

	/** A list of possible completions for the given prefix. */
	QList<Entry> m_listEntries;

	/** true if the list holds a single, non-insertable message. */
	bool m_bMessage = false;

	/** The maximal number of completions to accept. */
	uint m_nMaxEntries = 1000;

	/** Regular expression for extracting a symbol out of Cscope's text field.
		NOTE: This member is required due to a bug in Cscope that renders the
		symbol field useless. */
	QRegularExpression m_reSymbol;

	/** Auto-completion timer. */
	QTimer* m_pAutoCompTimer;

	/** Auto-completion flag */
	bool m_bAutoCompletion = false;

	void complete(const QString&, int nMaxEntries = 1000);
	void filterEntries();
	void makeErrMsg(const QString&);
	void showList();

	/** true if auto-completion is enabled, false otherwise. */
	static bool s_bACEnabled;

	/** The minimum number of characters a symbol must have for
		auto-completion. */
	static uint s_nACMinChars;

	/** The interval between the time slotAutoComplete() is called and the
		time the completion process begins (in milliseconds). */
	static uint s_nACDelay;

	/** The maximal number of entries for auto-completion. */
	static uint s_nACMaxEntries;

private slots:
	void slotAutoCompleteTimeout();
	void slotAddEntry(FrontendToken*);
	void slotQueryFinished(uint);
};

#endif
