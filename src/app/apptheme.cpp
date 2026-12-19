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

#include <algorithm>
#include <cmath>
#include <QApplication>
#include <QFile>
#include <QVariant>
#include <KConfig>
#include <KConfigGroup>
#include "app/apptheme.h"
#include "app/listprefs.h"
#include "calltree/graphwidget.h"
#include "config/configutil.h"
#include "editor/editortheme.h"

Q_LOGGING_CATEGORY(lcAppTheme, "kscope.app.theme", QtInfoMsg)

namespace
{

/** The property of the application in which KDE looks for a colour scheme. */
const char SCHEME_PROPERTY[] = "KDE_COLOR_SCHEME_PATH";

/** The smallest contrast of readable text (WCAG 2, level AA). */
const double MIN_CONTRAST = 4.5;

/**
 * @param	clr	A colour
 * @return	Its relative luminance as defined by WCAG 2, from 0 to 1
 */
double luminance(const QColor& clr)
{
	const auto linear = [](double d) {
		return d <= 0.03928 ? d / 12.92 : std::pow((d + 0.055) / 1.055, 2.4);
	};

	return 0.2126 * linear(clr.redF()) + 0.7152 * linear(clr.greenF()) +
		0.0722 * linear(clr.blueF());
}

/**
 * Finds a fill colour on which text can be read: the given one, or the first
 * mixture with the background that is good enough.
 * @param	clrFill	The preferred colour
 * @param	colors	The text and background colours
 * @return	The colour to use; the background if no mixture is good enough
 */
QColor readableFill(const QColor& clrFill, const ThemeColors& colors)
{
	const int STEPS = 10;

	for (int i = 0; i < STEPS; i++) {
		const auto mix = [i](int nFill, int nBack) {
			return (nFill * (STEPS - i) + nBack * i) / STEPS;
		};
		const QColor clr(mix(clrFill.red(), colors.clrBack.red()),
			mix(clrFill.green(), colors.clrBack.green()),
			mix(clrFill.blue(), colors.clrBack.blue()));

		if (AppTheme::contrast(colors.clrText, clr) >= MIN_CONTRAST) {
			if (i > 0) {
				qCDebug(lcAppTheme) << "fill colour" << clrFill.name()
					<< "corrected to" << clr.name();
			}
			return clr;
		}
	}

	qCDebug(lcAppTheme) << "fill colour" << clrFill.name()
		<< "replaced by the background" << colors.clrBack.name();
	return colors.clrBack;
}

/**
 * Finds a colour for selected text that can be read: the one of the theme, or
 * the text or background colour, whichever has more contrast.
 * @param	colors	The colours of the theme
 * @return	The colour to use
 */
QColor readableSelectedText(const ThemeColors& colors)
{
	if (AppTheme::contrast(colors.clrSelectedText, colors.clrSelection) >=
		MIN_CONTRAST) {
		return colors.clrSelectedText;
	}

	const QColor clr =
		AppTheme::contrast(colors.clrText, colors.clrSelection) >=
		AppTheme::contrast(colors.clrBack, colors.clrSelection) ?
		colors.clrText : colors.clrBack;
	qCDebug(lcAppTheme) << "selected text" << colors.clrSelectedText.name()
		<< "corrected to" << clr.name();
	return clr;
}

} // namespace

/**
 * Class destructor.
 * Restores the colours of the desktop, as the colour scheme file is deleted.
 */
AppTheme::~AppTheme()
{
	restore();
}

/**
 * Applies a theme to the whole application. With automatic selection the
 * colours of the desktop are restored instead; KTextEditor then selects its
 * theme again, which fits them.
 * @param	colors	The colours of the theme
 */
void AppTheme::apply(const ThemeColors& colors)
{
	if (colors.bAutomatic) {
		restore();
		return;
	}

	const QString sOldFile = m_sSchemeFile;
	m_sSchemeFile = writeScheme(colors);

	// Widgets read the colour scheme when the palette changes, so the property
	// must be set first
	qApp->setProperty(SCHEME_PROPERTY, m_sSchemeFile.isEmpty() ? QVariant() :
		QVariant(m_sSchemeFile));
	QApplication::setPalette(palette(colors));
	m_bApplied = true;

	if (!sOldFile.isEmpty())
		QFile::remove(sOldFile);

	qCDebug(lcAppTheme) << "theme applied:" << colors.sName << "scheme"
		<< m_sSchemeFile;
}

/**
 * Returns to the colours of the desktop, if a theme is applied.
 */
void AppTheme::restore()
{
	if (!m_bApplied)
		return;

	m_bApplied = false;
	if (qApp) {
		qApp->setProperty(SCHEME_PROPERTY, QVariant());
		QApplication::setPalette(QPalette());
	}

	if (!m_sSchemeFile.isEmpty())
		QFile::remove(m_sSchemeFile);
	m_sSchemeFile.clear();
	qCDebug(lcAppTheme) << "colours of the desktop restored";
}

/**
 * Writes a KDE colour scheme with the colours of a theme.
 * Each scheme gets a new file, also for the same theme: KConfig keeps the
 * contents of a file that it has read under this name.
 * @param	colors	The colours of the theme
 * @return	The path of the file, empty if it could not be written
 */
QString AppTheme::writeScheme(const ThemeColors& colors)
{
	if (!m_pDir)
		m_pDir = std::make_unique<QTemporaryDir>();
	if (!m_pDir->isValid()) {
		qCWarning(lcAppTheme) << "no directory for the colour scheme:"
			<< m_pDir->errorString();
		return QString();
	}

	const QPalette pal = palette(colors);
	const QString sFile = m_pDir->filePath(
		QStringLiteral("theme-%1.colors").arg(++m_nSchemes));
	KConfig conf(sFile, KConfig::SimpleConfig);
	const auto writeGroup = [&](const char* szName, const QColor& clrBack,
		const QColor& clrAlternate, const QColor& clrText,
		const QColor& clrInactive) {
		KConfigGroup grp = conf.group(QLatin1String("Colors:") +
			QLatin1String(szName));
		grp.writeEntry("BackgroundNormal", clrBack);
		grp.writeEntry("BackgroundAlternate", clrAlternate);
		grp.writeEntry("ForegroundNormal", clrText);
		grp.writeEntry("ForegroundInactive", clrInactive);
		grp.writeEntry("ForegroundLink", colors.clrLink);
		grp.writeEntry("ForegroundVisited", colors.clrLinkVisited);
		grp.writeEntry("DecorationFocus", colors.clrSelection);
		grp.writeEntry("DecorationHover", colors.clrSelection);
	};

	for (const char* szName : {"Window", "Button", "Header", "Tooltip",
		"Complementary"}) {
		writeGroup(szName, pal.color(QPalette::Window), colors.clrCurrentLine,
			colors.clrText, colors.clrComment);
	}
	writeGroup("View", colors.clrBack, colors.clrCurrentLine, colors.clrText,
		colors.clrComment);
	const QColor clrSelected = pal.color(QPalette::HighlightedText);
	writeGroup("Selection", colors.clrSelection, colors.clrSelection,
		clrSelected, clrSelected);

	if (!syncConfig(&conf)) {
		qCWarning(lcAppTheme) << "cannot write" << sFile;
		return QString();
	}

	qCDebug(lcAppTheme) << "colour scheme written:" << sFile;
	return sFile;
}

/**
 * Builds a palette from a theme. The text can be read on all backgrounds, as
 * far as the colours of the theme allow it.
 * @param	colors	The colours of the theme
 * @return	The palette
 */
QPalette AppTheme::palette(const ThemeColors& colors)
{
	const QColor clrWindow = readableFill(colors.clrIconBorder, colors);
	QPalette pal(clrWindow); // Also computes the colours of frames

	pal.setColor(QPalette::Window, clrWindow);
	pal.setColor(QPalette::Button, clrWindow);
	pal.setColor(QPalette::ToolTipBase, clrWindow);
	pal.setColor(QPalette::Base, colors.clrBack);
	pal.setColor(QPalette::AlternateBase, colors.clrCurrentLine);
	pal.setColor(QPalette::Highlight, colors.clrSelection);
	pal.setColor(QPalette::HighlightedText, readableSelectedText(colors));
	// Progress bars; black or white if it is left out
	pal.setColor(QPalette::Accent, colors.clrSelection);
	for (QPalette::ColorRole role : {QPalette::Text, QPalette::WindowText,
		QPalette::ButtonText}) {
		pal.setColor(role, colors.clrText);
		pal.setColor(QPalette::Disabled, role, colors.clrLineNumbers);
	}
	pal.setColor(QPalette::ToolTipText, colors.clrText);
	pal.setColor(QPalette::PlaceholderText, colors.clrComment);
	pal.setColor(QPalette::Link, colors.clrLink);
	pal.setColor(QPalette::LinkVisited, colors.clrLinkVisited);
	return pal;
}

/**
 * @param	colors	The colours of the theme
 * @param	font	The font of the list
 * @return	The look of a list
 */
ListPrefs AppTheme::listPrefs(const ThemeColors& colors, const QFont& font)
{
	ListPrefs prefs;

	prefs.clrFore = colors.clrText;
	prefs.clrBack = colors.clrBack;
	prefs.font = font;
	return prefs;
}

/**
 * @param	colors	The colours of the theme
 * @param	font	The font of the nodes
 * @return	The look of call graphs
 */
GraphPrefs AppTheme::graphPrefs(const ThemeColors& colors, const QFont& font)
{
	GraphPrefs prefs;

	prefs.clrBack = colors.clrBack;
	prefs.clrNode = readableFill(colors.clrIconBorder, colors);
	prefs.clrMultiCall = readableFill(colors.clrSearch, colors);
	prefs.clrText = colors.clrText;
	prefs.clrLine = colors.clrText;
	prefs.font = font;
	return prefs;
}

/**
 * Computes the contrast of two colours as defined by WCAG 2.
 * @param	clr1	A colour
 * @param	clr2	The other colour
 * @return	The contrast, from 1 (the same luminance) to 21 (black and white)
 */
double AppTheme::contrast(const QColor& clr1, const QColor& clr2)
{
	const double d1 = luminance(clr1);
	const double d2 = luminance(clr2);

	return (std::max(d1, d2) + 0.05) / (std::min(d1, d2) + 0.05);
}
