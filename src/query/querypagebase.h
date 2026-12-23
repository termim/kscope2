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

#ifndef QUERYPAGEBASE_H
#define QUERYPAGEBASE_H

#include <QJsonArray>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QWidget>
#include "app/listprefs.h"

class FilterButton;
class QueryView;

Q_DECLARE_LOGGING_CATEGORY(lcQueryPage)

/**
 * Defines a page in a QueryWidget's tab widget.
 * This is a abstract base class for QueryPage and HistoryPage. It defines
 * the common behaviour for all pages, which includes appearance, display
 * of tab text, page locking, storage and retrieval of information to
 * and from files and basic navigation.
 * Each page embeds a list widget derived from QueryView. The actual type
 * of widget is defined by the different page classes.
 * @author Elad Lahav
 */
class QueryPageBase : public QWidget
{
Q_OBJECT
public:
	explicit QueryPageBase(QWidget* pParent = nullptr);
	~QueryPageBase();

	static void setDefaultPrefs(const ListPrefs& prefs);

	void applyPrefs();
	bool load(const QString&, const QString&);
	bool save(const QString&, QString&);
	void selectNext();
	void selectPrev();
	FilterButton* createFilterButton();
	void filter();
	void showAll();
	
	/**
	 * Determines whether this page can be locked.
	 * Can be used by inheriting classes to define non-lockable pages.
	 * @return	Always true
	 */
	virtual bool canLock() { return true; }
	
	/**
	 * Locks or unlocks this page.
	 * @param	bLocked	true to lock the page, false to unlock it.
	 */
	void setLocked(bool bLocked) { m_bLocked = bLocked; }
	
	/**
	 * Determines whether this page is locked.
	 * @return	true if the page is locked, false otherwise
	 */
	bool isLocked() { return m_bLocked; }
	
	/**
	 * @return	The name of the file that holds this page, empty if the page was
	 *			neither loaded nor saved
	 */
	const QString& fileName() const { return m_sFileName; }
	
	/**
	 * Determines whether this page should be saved when the project is closed.
	 * By default, pages are saved if and only if they are locked.
	 * @return	true to save the page, false otherwise
	 */
	virtual bool shouldSave() const { return m_bLocked; };
	
	/**
	 * Constructs a caption for this page.
	 * The caption appears in the page's tab button and as the page's
	 * tooltip.
	 * @param	bBrief	true to generate a brief caption, false otherwise
	 * @return	The page's title
	 */
	virtual QString getCaption(bool bBrief = false) const = 0;
	
signals:
	/**
	 * Emitted when a record is selected in the view widget.
	 * @param	sFile	The "File" field of the selected record
	 * @param	nLine	The "Line" field of the selected record
	 */
	void lineRequested(const QString& sFile, uint nLine);

protected:
	/** The embedded list. */
	QueryView* m_pView;
	
	/** Indicates whether this page is locked. A locked page is never
		overriden by new data, and is also saved to a disc file when the
		session is closed. */
	bool m_bLocked;

	/** The name of the file that holds this page in the project directory, if
		there is one. */
	QString m_sFileName;

	void setView(QueryView* pView);

	/**
	 * @return	The format of the files that hold pages of this type
	 */
	virtual QString getFormat() const = 0;
	
	virtual void addRecords(const QJsonArray& arrRecords);
	
	/**
	 * Finds a name for a new file to store this page.
	 * The name is not used by any file in the project's directory.
	 * @param	sProjPath	The project's directory
	 * @return	The name of the file, or an empty string if there is nothing to
	 *			store
	 */
	virtual QString getFileName(const QString& sProjPath) const = 0;
	
	/**
	 * Reads the properties of a stored page, other than its records.
	 * The page must not change if this function fails.
	 * @param	obj	The contents of the page file
	 * @return	true if the object has all required properties, false otherwise
	 */
	virtual bool readProperties(const QJsonObject& obj) = 0;
	
	/**
	 * Stores the properties of the page, other than its records.
	 * @param	obj	The object to add the properties to
	 */
	virtual void writeProperties(QJsonObject& obj) const = 0;

private:
	static ListPrefs& defaultPrefs();
};

#endif
