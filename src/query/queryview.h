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

#ifndef QUERYVIEW_H
#define QUERYVIEW_H

#include <QJsonObject>
#include <QLoggingCategory>
#include <QTreeWidget>

class QueryResultsMenu;

Q_DECLARE_LOGGING_CATEGORY(lcQueryView)

/**
 * Items in a query view.
 * Sorts query results numerically by line number; items with equal sort keys
 * keep their insertion order. Also provides a tool-tip with the absolute path
 * of the file.
 * @author Elad Lahav
 */
class QueryViewItem : public QTreeWidgetItem
{
public:
	QueryViewItem(const QStringList& slTexts, int nLineCol, quint64 nIndex);

	bool operator<(const QTreeWidgetItem& other) const override;
	QVariant data(int nCol, int nRole) const override;

private:
	/** The index of the column holding the line numbers. */
	int m_nLineCol;

	/** Insertion order, used to keep equal items in a stable order. */
	quint64 m_nIndex;
};

/**
 * A list view widget for displaying locations in the source code. Each record
 * (list item) represents a single line of code.
 * The main purpose of this class is for showing query results (@see
 * QueryViewDriver), but is can also serve as a base class for any widget
 * which needs to refer to locations in the source code (@see
 * HistoryView).
 * The view has 4 columns, for showing the function name, file path, line
 * number and line text of a code location. Paths under the source root are shown
 * relative to it, but the items keep the paths as they were added.
 * The widget owns a popup menu which allows users to copy information
 * from records, filter records, and more.
 * @author Elad Lahav
 */
class QueryView : public QTreeWidget
{
	Q_OBJECT

public:
	explicit QueryView(QWidget* pParent = nullptr);
	~QueryView();

	/** What the first column shows. */
	enum NameKind { Function, Class, Member };

	static NameKind nameKind(uint nType);
	void setNameKind(NameKind kind);

	static void setSourceRoot(const QString& sRoot);
	static const QString& getSourceRoot();

	virtual QTreeWidgetItem* addRecord(const QString&, const QString&,
		const QString&, const QString&, QTreeWidgetItem* pParent = nullptr);
	QTreeWidgetItem* addJsonRecord(const QJsonObject& obj,
		QTreeWidgetItem* pParent = nullptr);
	static QJsonObject toJsonRecord(const QTreeWidgetItem* pItem);
	virtual void select(QTreeWidgetItem*);
	virtual void selectNext();
	virtual void selectPrev();
	virtual void queryProgress();
	virtual void queryFinished(uint, QTreeWidgetItem* pParent = nullptr);
	void suspendSorting();

	/**
	 * Provides an iterator over the visible top-level query results.
	 * @author Elad Lahav
	 */
	class Iterator
	{
	public:
		/**
		 * Default constructor (the iterator is at the end of the list).
		 */
		Iterator() : m_pView(nullptr), m_nIndex(0) {}

		/**
		 * @return	true if the iterator points _beyond_ the end of the list,
		 *			false otherwise
		 */
		bool isEOF() { return item() == nullptr; }

		void next();

		QString getFunc();
		QString getFile();
		QString getLine();
		QString getText();

	private:
		/** The view over whose items the iterator moves. */
		const QueryView* m_pView;

		/** The index of the current top-level item. */
		int m_nIndex;

		/**
		 * Private constructor used to return initialised iterators.
		 * This constructor can only be called from within QueryView.
		 * @param	pView	The view to iterate over
		 * @param	nIndex	The initial top-level index
		 */
		Iterator(const QueryView* pView, int nIndex) :
			m_pView(pView), m_nIndex(nIndex) {}

		QTreeWidgetItem* item() const;

		friend class QueryView;
	};

	Iterator getIterator();

signals:
	/**
	 * Notifies the owner widget that it needs to be visible since some
	 * information is available to display.
	 * This information may be an advancement of the progress bar,
	 * availability of query results, etc.
	 */
	void needToShow();

	/**
	 * Emitted when a list record is selected.
	 * Selection is done by either double-clicking a query or by highlighting
	 * it and then pressing the ENTER key.
	 * @param	sFile	The "File" field of the selected record
	 * @param	nLine	The "Line" field of the selected record
	 */
	void lineRequested(const QString& sFile, uint nLine);

public slots:
	virtual void slotRecordSelected(QTreeWidgetItem*);
	virtual void slotFindDef(const QString&);
	virtual void slotCopy(QTreeWidgetItem*, int);
	virtual void slotFilter(int);
	virtual void slotShowAll();
	virtual void slotRemoveItem(QTreeWidgetItem*);

protected:
	/** A popup-menu for manipulating query result items. */
	QueryResultsMenu* m_pQueryMenu;

	QueryViewItem* newItem(const QString&, const QString&, const QString&,
		const QString&);
	void setSortable(bool bSortable);

private:
	static QString& sourceRoot();

	/** Insertion counter for new items (see QueryViewItem). */
	quint64 m_nNextIndex;

	/** false if the user may not sort the view (see setSortable()). */
	bool m_bSortable;

	/** What the first column shows (see setNameKind()). */
	NameKind m_nameKind;

private slots:
	void slotContextMenu(const QPoint&);
	void slotHeaderClicked(int);
};

#endif
