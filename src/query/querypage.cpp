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

#include <KLocalizedString>
#include "query/querypage.h"
#include "frontends/classquery.h"
#include "frontends/sessionfile.h"
#include "query/queryview.h"
#include "query/queryviewdriver.h"

const char* QUERY_TYPES[][2] = {
	{ "References to ", "REF " },
	{ "Definition of ", "DEF " },
	{ "Functions called by ", "<-- " },
	{ "Functions calling ", "-->" },
	{ "Search for ", "TXT " },
	{ "", "" },
	{ "EGrep Search for ", "GRP " },
	{ "Files named ", "FIL " },
	{ "Files #including ", "INC " },
	{ "Query", "Query" }
};

namespace {

/** The start of the file names of class queries, from ClassQuery::Members on. Not
	translated: in some languages the name of the class comes first, and a name that
	starts with "History" belongs to a history page. */
const char* const CLASS_FILE_NAMES[] = {
	"Members of ", "Class of ", "Parents of ", "Children of "
};

/**
 * @param	nType	The type of a class query (ClassQuery::Type)
 * @param	sText	Its text
 * @param	bBrief	true for the shortened version
 * @return	The caption of a page with this query
 */
QString classCaption(uint nType, const QString& sText, bool bBrief)
{
	switch (nType) {
	case ClassQuery::Members:
		return bBrief ? i18nc("Brief caption of a class query", "MEM %1", sText) :
			i18n("Members of %1", sText);

	case ClassQuery::Owner:
		return bBrief ? i18nc("Brief caption of a class query", "CLS %1", sText) :
			i18n("Class of %1", sText);

	case ClassQuery::Parents:
		return bBrief ? i18nc("Brief caption of a class query", "PAR %1", sText) :
			i18n("Parents of %1", sText);

	default:
		return bBrief ? i18nc("Brief caption of a class query", "CHD %1", sText) :
			i18n("Children of %1", sText);
	}
}

} // namespace

/**
 * Class constructor.
 * @param	pParent	The parent widget
 */
QueryPage::QueryPage(QWidget* pParent) :
	QueryPageBase(pParent),
	m_nType(CscopeTool::None),
	m_bCase(true)
{
	// Create the view (also sets colours and font)
	setView(new QueryView(this));
	m_pDriver = new QueryViewDriver(m_pView, this);

	connect(m_pView, &QueryView::lineRequested, this,
		&QueryPageBase::lineRequested);
}

/**
 * Class destructor.
 */
QueryPage::~QueryPage()
{
}

/**
 * Runs a query, using the current page to display the results.
 * @param	nType	The type of the query
 * @param	sText	The text of the query
 * @param	bCase		true for case-sensitive queries, false otherwise
 */
void QueryPage::query(uint nType, const QString& sText, bool bCase)
{
	qCDebug(lcQueryPage) << "query type" << nType << "text" << sText;
	m_nType = nType;
	m_sText = sText;
	m_bCase = bCase;
	m_sName = getCaption();
	
	m_pDriver->query(nType, sText, bCase);
}

/**
 * Re-runs the last query. The filters of the view stay.
 */
void QueryPage::refresh()
{
	qCDebug(lcQueryPage) << "refresh" << m_sName;

	// Keep the old results if the query cannot run
	if (!m_sText.isEmpty() && !QueryViewDriver::ensureSource(m_nType)) {
		qCDebug(lcQueryPage) << "refresh refused, results kept:" << m_sName;
		return;
	}

	m_pView->clear();
	if (!m_sText.isEmpty())
		m_pDriver->query(m_nType, m_sText, m_bCase);
}

/**
 * Resets the query page by deleting all records and filters.
 * The page gets a new file when it is saved, as its contents have nothing to
 * do with the previous one.
 */
void QueryPage::clear()
{
	m_pView->clear();
	m_pView->clearFilters();
	m_pView->setNameKind(QueryView::Function);
	m_nType = CscopeTool::None;
	m_sText = QString();
	m_sName = QString();
	m_sFileName = QString();
}

/**
 * @return	true if a query is currently running in this page, false otherwise
 */
bool QueryPage::isRunning()
{
	return m_pDriver->isRunning();
}

/** 
 * Constructs a caption for this page, based on the query's type and text.
 * @param	bBrief	true to use a shortened version of the caption, false
 *					(default) for the full version
 * @return	The caption for this page
 */
QString QueryPage::getCaption(bool bBrief) const
{
	if (ClassQuery::isClassType(m_nType))
		return classCaption(m_nType, m_sText, bBrief);

	return QString(QUERY_TYPES[m_nType][bBrief ? 1 : 0] + m_sText);
}

/**
 * @return	The format of the files that hold query pages
 */
QString QueryPage::getFormat() const
{
	return QStringLiteral("kscope-query");
}

/**
 * Creates a unique file name for saving the contents of the query page.
 * @param	sProjPath	The full path of the project directory
 * @return	The unique file name to use
 */
QString QueryPage::getFileName(const QString& sProjPath) const
{
	// Do nothing if not initialised
	if (m_sName.isEmpty())
		return QString();
	
	const QString sName = ClassQuery::isClassType(m_nType) ?
		QLatin1String(CLASS_FILE_NAMES[m_nType - ClassQuery::Members]) + m_sText :
		m_sName;
	return SessionFile::freeName(sProjPath, sName);
}

/**
 * Reads the query of a stored page.
 * The page changes only if the query is good.
 * @param	obj	The contents of the page file
 * @return	true if successful, false if the type of the query is unknown or its
 *			text is empty
 */
bool QueryPage::readProperties(const QJsonObject& obj)
{
	const int nType = obj[QLatin1String("type")].toInt(-1);
	const QString sText = obj[QLatin1String("text")].toString();
	
	// The numbers are those of CscopeTool::QueryType, which has no 5, and of
	// ClassQuery::Type
	const bool bCscope = nType >= 0 && nType < CscopeTool::None && nType != 5;
	const bool bClass = nType >= 0 && ClassQuery::isClassType(nType);
	if ((!bCscope && !bClass) || sText.isEmpty())
		return false;
	
	m_pView->setNameKind(QueryView::nameKind(nType));
	m_nType = nType;
	m_sText = sText;
	m_bCase = obj[QLatin1String("caseSensitive")].toBool(true);
	m_sName = getCaption();
	return true;
}

/**
 * Stores the query of the page.
 * @param	obj	The object to add the query to
 */
void QueryPage::writeProperties(QJsonObject& obj) const
{
	obj[QLatin1String("type")] = int(m_nType);
	obj[QLatin1String("text")] = m_sText;
	obj[QLatin1String("caseSensitive")] = m_bCase;
}
