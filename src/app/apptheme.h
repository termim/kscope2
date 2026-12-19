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

#ifndef APPTHEME_H
#define APPTHEME_H

#include <memory>
#include <QColor>
#include <QLoggingCategory>
#include <QPalette>
#include <QString>
#include <QTemporaryDir>

class QFont;
struct GraphPrefs;
struct ListPrefs;
struct ThemeColors;

Q_DECLARE_LOGGING_CATEGORY(lcAppTheme)

/**
 * Gives the whole application the colours of the editor theme.
 * A theme that the user has chosen sets the palette of the application and a
 * KDE colour scheme, which the Breeze style uses for menu bars and toolbars.
 * With automatic selection the application keeps the colours of the desktop.
 * The object must live as long as the windows: it owns the file of the colour
 * scheme, and its destructor restores the colours of the desktop.
 * @author Mikhail Terekhov
 */
class AppTheme
{
public:
	AppTheme() = default;
	~AppTheme();

	AppTheme(const AppTheme&) = delete;
	AppTheme& operator=(const AppTheme&) = delete;

	void apply(const ThemeColors& colors);

	static QPalette palette(const ThemeColors& colors);
	static ListPrefs listPrefs(const ThemeColors& colors, const QFont& font);
	static GraphPrefs graphPrefs(const ThemeColors& colors, const QFont& font);
	static double contrast(const QColor& clr1, const QColor& clr2);

private:
	/** Holds the colour scheme file; created with the first one. */
	std::unique_ptr<QTemporaryDir> m_pDir;

	/** The path of the current colour scheme file, empty if there is none. */
	QString m_sSchemeFile;

	/** The number of colour scheme files written so far. */
	int m_nSchemes = 0;

	/** true if a theme is applied, false for the colours of the desktop. */
	bool m_bApplied = false;

	void restore();
	QString writeScheme(const ThemeColors& colors);
};

#endif
