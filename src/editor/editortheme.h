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

#ifndef EDITORTHEME_H
#define EDITORTHEME_H

#include <QColor>
#include <QLoggingCategory>
#include <QObject>
#include <QString>

class QWidget;

Q_DECLARE_LOGGING_CATEGORY(lcEditorTheme)

/**
 * The colours of the editor theme that the windows of KScope use.
 * The default values are used if there is no valid theme.
 */
struct ThemeColors
{
	/** The name of the theme, empty if there is none. */
	QString sName;

	/** true if the editor selects the theme that fits the desktop colours,
		false if the user has chosen one. */
	bool bAutomatic = true;

	/** The background of the text. */
	QColor clrBack = Qt::white;

	/** Normal text. */
	QColor clrText = Qt::black;

	/** The background of the line with the cursor. */
	QColor clrCurrentLine = QColor(0xf0, 0xf0, 0xf0);

	/** The background of selected text. */
	QColor clrSelection = QColor(0x94, 0xca, 0xef);

	/** Selected normal text. */
	QColor clrSelectedText = Qt::black;

	/** The background of the border with the line numbers. */
	QColor clrIconBorder = QColor(0xf0, 0xf0, 0xf0);

	/** The line numbers. */
	QColor clrLineNumbers = QColor(0xa0, 0xa0, 0xa0);

	/** The background of text that was found by a search. */
	QColor clrSearch = QColor(0xff, 0xff, 0x00);

	/** Comments. */
	QColor clrComment = QColor(0x89, 0x88, 0x87);

	/** Links (text style DataType). */
	QColor clrLink = QColor(0x00, 0x57, 0xae);

	/** Visited links (text style Function). */
	QColor clrLinkVisited = QColor(0x64, 0x4a, 0x9b);

	bool operator==(const ThemeColors& other) const;
	bool operator!=(const ThemeColors& other) const { return !(*this == other); }
};

/**
 * Reads the colour theme of the editor, and tells when it changes.
 * KTextEditor stores and restores the theme itself. This class only reads it,
 * and is the only one that asks KTextEditor for it.
 * @author Mikhail Terekhov
 */
class EditorTheme : public QObject
{
	Q_OBJECT

public:
	explicit EditorTheme(QObject* pParent = nullptr);
	~EditorTheme() override;

	/**
	 * @return	The colours that were read last
	 */
	const ThemeColors& colors() const { return m_colors; }

	bool refresh();
	void showConfigDialog(QWidget* pParent);

signals:
	/**
	 * Emitted when the theme, its colours or the automatic selection has
	 * changed.
	 */
	void changed();

private:
	/** The colours that were read last. */
	ThemeColors m_colors;

	static ThemeColors read();

private slots:
	void slotConfigChanged();
};

#endif
