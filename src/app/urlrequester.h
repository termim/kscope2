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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AS IS'' AND ANY EXPRESS OR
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

#ifndef URLREQUESTER_H
#define URLREQUESTER_H

#include <QLoggingCategory>
#include <QString>
#include <QWidget>

class QLineEdit;
class QToolButton;
class PathCompleter;

Q_DECLARE_LOGGING_CATEGORY(lcUrlRequester)

/**
 * A line edit with a button that opens a file or directory dialog. While a path
 * is typed, a list offers the matching entries of the directory.
 * url() expands a leading "~", "~user", "$VAR" or "file:".
 * @author Mikhail Terekhov
 */
class UrlRequester : public QWidget
{
	Q_OBJECT

public:
	/** The kind of path the dialog selects. */
	enum Mode { File, Directory };

	explicit UrlRequester(QWidget* pParent = nullptr);

	QString url() const;
	void setUrl(const QString& sUrl);

	/** @return The kind of path the dialog selects */
	Mode mode() const { return m_mode; }
	void setMode(Mode mode);

	/** @return The name filter of the file dialog */
	QString filter() const { return m_sFilter; }
	void setFilter(const QString& sFilter);

	/** @return The line edit holding the text */
	QLineEdit* lineEdit() const { return m_pEdit; }

	/** @return The button that opens the dialog */
	QToolButton* button() const { return m_pButton; }

	static QString expandPath(const QString& sText);

public slots:
	void selectUrl(const QString& sUrl);

signals:
	/**
	 * Emitted when the text of the line edit changes.
	 * @param	sText	The new text, as typed (not expanded)
	 */
	void textChanged(const QString& sText);

	/**
	 * Emitted when a path is selected through the dialog (or selectUrl()), or when
	 * an entry of the completion list is chosen that is of the kind of the mode.
	 * @param	sUrl	The selected path
	 */
	void urlSelected(const QString& sUrl);

private slots:
	void slotOpenDialog();
	void slotPathCompleted(const QString& sText);

private:
	/** The line edit holding the path. */
	QLineEdit* m_pEdit;

	/** Offers paths while typing in the line edit. */
	PathCompleter* m_pCompleter;

	/** The button that opens the dialog. */
	QToolButton* m_pButton;

	/** Whether the dialog selects files or directories. */
	Mode m_mode;

	/** The name filter of the file dialog (Qt syntax). */
	QString m_sFilter;
};

#endif
