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

#include <QHBoxLayout>
#include <QTreeWidgetItemIterator>
#include "query/querypagebase.h"
#include "frontends/sessionfile.h"
#include "query/filterbutton.h"
#include "query/queryview.h"
#include <algorithm>

Q_LOGGING_CATEGORY(lcQueryPage, "kscope.query.page", QtInfoMsg)

namespace
{
/** The key of the records in a page file. */
const QLatin1String RECORDS_KEY("records");
}

/**
 * Class constructor.
 * The page lays out its view (see setView()) as a QHBox did, without
 * margins.
 * @param	pParent	The parent widget
 */
QueryPageBase::QueryPageBase(QWidget* pParent) :
	QWidget(pParent),
	m_pView(nullptr),
	m_bLocked(false)
{
	QHBoxLayout* pLayout;

	pLayout = new QHBoxLayout(this);
	pLayout->setContentsMargins(0, 0, 0, 0);
	pLayout->setSpacing(0);
}

/**
 * Class destructor.
 */
QueryPageBase::~QueryPageBase()
{
}

/**
 * @return	The colours and font used by query and history pages (the query
 *			window preferences, set by KScope)
 */
ListPrefs& QueryPageBase::defaultPrefs()
{
	static ListPrefs prefs;

	return prefs;
}

/**
 * Sets the colours and font of query and history pages.
 * Pages created afterwards use them at once; existing pages use them after
 * applyPrefs().
 * @param	prefs	The query window colours and font
 */
void QueryPageBase::setDefaultPrefs(const ListPrefs& prefs)
{
	qCDebug(lcQueryPage) << "default prefs set: fore" << prefs.clrFore.name()
		<< "back" << prefs.clrBack.name() << "font" << prefs.font.toString();
	defaultPrefs() = prefs;
}

/**
 * Sets the list's colours and font, according the user's preferences.
 */
void QueryPageBase::applyPrefs()
{
	if (m_pView == nullptr)
		return;

	qCDebug(lcQueryPage) << metaObject()->className() << "prefs applied";
	applyListPrefs(m_pView, defaultPrefs());
}

/**
 * Sets the view embedded in the page.
 * Called once by the constructors of inheriting classes.
 * @param	pView	The view (a child of this page)
 */
void QueryPageBase::setView(QueryView* pView)
{
	m_pView = pView;
	layout()->addWidget(pView);
	qCDebug(lcQueryPage) << "page created:" << metaObject()->className();
	applyPrefs();
}

/**
 * Creates a button that filters the records of this page, for the page's tab.
 * @return	The new button, without a parent
 */
FilterButton* QueryPageBase::createFilterButton()
{
	return new FilterButton(m_pView);
}

/**
 * Lets the user filter the records of this page. All columns are searched, unless the
 * user chooses another one.
 */
void QueryPageBase::filter()
{
	m_pView->slotFilter(QueryView::AllColumns);
}

/**
 * Removes all filters of this page.
 */
void QueryPageBase::showAll()
{
	m_pView->slotShowAll();
}

/**
 * Restores a locked page from the given file.
 * The page does not change if the file cannot be loaded.
 * The file stays, so that the page is not lost if the program ends without
 * saving it again (@see QueryWidget::savePages()).
 * @param	sProjPath	The full path of the project directory
 * @param	sFileName	The name of the query file to load
 * @return	true if successful, false otherwise
 */
bool QueryPageBase::load(const QString& sProjPath, const QString& sFileName)
{
	QJsonObject obj;

	// The name comes from the project file
	if (!SessionFile::isValidName(sFileName))
		return false;

	const QString sPath = sProjPath + "/" + sFileName;
	if (!SessionFile::read(sPath, getFormat(), obj))
		return false;

	// Check the records first, so that a bad file does not change the page
	const QJsonValue valRecords = obj.value(RECORDS_KEY);
	const QJsonArray arrRecords = valRecords.toArray();
	const bool bObjects = std::all_of(arrRecords.begin(), arrRecords.end(),
		[](const QJsonValue& val) { return val.isObject(); });
	if (!bObjects || !(valRecords.isArray() || valRecords.isUndefined())) {
		qCWarning(lcQueryPage) << "load: bad records in" << sPath;
		return false;
	}

	if (!readProperties(obj)) {
		qCWarning(lcQueryPage) << "load: bad query in" << sPath;
		return false;
	}

	addRecords(arrRecords);
	m_sFileName = sFileName;
	qCDebug(lcQueryPage) << "loaded" << sFileName << "records:"
		<< arrRecords.size();

	return true;
}

/**
 * Adds the records of a stored page to the embedded view.
 * @param	arrRecords	The records, in the order in which they were displayed
 */
void QueryPageBase::addRecords(const QJsonArray& arrRecords)
{
	for (const QJsonValue& val : arrRecords) {
		QTreeWidgetItem* pItem = m_pView->addJsonRecord(val.toObject());

		// Only the "No results" item has no location
		if (pItem->text(1).isEmpty() && pItem->text(2).isEmpty())
			QueryView::markNoResults(pItem);
	}
}

/**
 * Writes the contents of the page to a file.
 * This method is called for pages that should be stored before the owner 
 * project is closed (@see shouldSave()). A page that has a file uses it again.
 * If writing fails, the previous contents of the file are kept.
 * @param	sProjPath	The full path of the project directory
 * @param	sFileName	Holds the file name to which the page was saved, upon
 *						return
 * @return	true if successful, false otherwise
 */
bool QueryPageBase::save(const QString& sProjPath, QString& sFileName)
{
	QJsonObject obj;
	QJsonArray arrRecords;

	// Get the file name to use
	sFileName = m_sFileName;
	if (sFileName.isEmpty())
		sFileName = getFileName(sProjPath);
	else
		qCDebug(lcQueryPage) << "file name used again:" << sFileName;
	
	if (sFileName.isEmpty())
		return false;

	// Write all records, hidden ones included, in display order
	writeProperties(obj);
	for (QTreeWidgetItemIterator itr(m_pView); *itr; ++itr)
		arrRecords.append(QueryView::toJsonRecord(*itr));
	
	obj[RECORDS_KEY] = arrRecords;
	if (!SessionFile::write(sProjPath + "/" + sFileName, getFormat(), obj))
		return false;

	m_sFileName = sFileName;
	qCDebug(lcQueryPage) << "saved" << sFileName << "records:"
		<< arrRecords.size();
	return true;
}

/**
 * Selects the next record in the view.
 */
void QueryPageBase::selectNext()
{
	m_pView->selectNext();
}

/**
 * Selects the previous record in the view.
 */
void QueryPageBase::selectPrev()
{
	m_pView->selectPrev();
}

