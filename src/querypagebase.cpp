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

#include <QFile>
#include <QHBoxLayout>
#include <QSaveFile>
#include <QTextStream>
#include <QTreeWidgetItemIterator>
#include "querypagebase.h"
#include "queryview.h"
#include "sessionfile.h"

Q_LOGGING_CATEGORY(lcQueryPage, "kscope.query.page", QtInfoMsg)

#define FILE_VERSION	"VERSION=2"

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
 * Restores a locked query from the given query file.
 * The file stays, so that the page is not lost if the program ends without
 * saving it again (@see QueryWidget::savePages()).
 * @param	sProjPath	The full path of the project directory
 * @param	sFileName	The name of the query file to load
 * @return	true if successful, false otherwise
 */
bool QueryPageBase::load(const QString& sProjPath, const QString& sFileName)
{
	QString sTemp, sFile, sFunc, sLine, sText;
	int nState, nRecords;

	// The name comes from the project file
	if (!SessionFile::isValidName(sFileName))
		return false;

	// Try to open the query file for reading
	QFile file(sProjPath + "/" + sFileName);
	if (!file.open(QIODevice::ReadOnly)) {
		qCWarning(lcQueryPage) << "load: cannot open" << file.fileName()
			<< file.errorString();
		return false;
	}
	
	QTextStream str(&file);
	
	// Make sure the file's version is correct
	sTemp = str.readLine();
	if (sTemp != FILE_VERSION) {
		qCWarning(lcQueryPage) << "load: version mismatch in"
			<< file.fileName();
		return false;
	}

	// Try to read the file header
	if (!readHeader(str)) {
		qCWarning(lcQueryPage) << "load: bad header in" << file.fileName();
		return false;
	}

	// Read query records
	sTemp = str.readLine();
	nState = 0;
	nRecords = 0;
	while (!sTemp.isNull()) {
		switch (nState) {
		// File path
		case 0:
			sFile = sTemp;
			break;
			
		// Function name
		case 1:
			sFunc = sTemp;
			break;
			
		// Line number
		case 2:
			sLine = sTemp;
			break;
			
		// Text string
		case 3:
			sText = sTemp;
			addRecord(sFile, sFunc, sLine, sText);
			nRecords++;
			break;
		}
		
		nState = (nState + 1) % 4;
		sTemp = str.readLine();
	}
	
	m_sFileName = sFileName;
	qCDebug(lcQueryPage) << "loaded" << sFileName << "records:" << nRecords;

	return true;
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
	int nRecords;

	// Get the file name to use
	sFileName = m_sFileName;
	if (sFileName.isEmpty())
		sFileName = getFileName(sProjPath);
	else
		qCDebug(lcQueryPage) << "file name used again:" << sFileName;
	
	if (sFileName.isEmpty())
		return false;

	// Open the query file for writing
	QSaveFile file(sProjPath + "/" + sFileName);
	if (!file.open(QIODevice::WriteOnly)) {
		qCWarning(lcQueryPage) << "save: cannot open" << file.fileName()
			<< file.errorString();
		return false;
	}

	QTextStream str(&file);
	
	// Write the version string
	str << FILE_VERSION << "\n";
	
	writeHeader(str);
		
	// Write all records, hidden ones included, in display order
	nRecords = 0;
	for (QTreeWidgetItemIterator itr(m_pView); *itr; ++itr) {
		str << (*itr)->text(0) << "\n"
			<< (*itr)->text(1) << "\n"
			<< (*itr)->text(2) << "\n"
			<< (*itr)->text(3) << "\n";
		nRecords++;
	}

	// Replace the previous file only if everything was written
	str.flush();
	if (str.status() != QTextStream::Ok || !file.commit()) {
		qCWarning(lcQueryPage) << "save: cannot write" << file.fileName()
			<< file.errorString();
		return false;
	}

	m_sFileName = sFileName;
	qCDebug(lcQueryPage) << "saved" << sFileName << "records:" << nRecords;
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

