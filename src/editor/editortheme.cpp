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

#include <KConfigGroup>
#include <KSharedConfig>
#include <KSyntaxHighlighting/Theme>
#include <KTextEditor/Editor>
#include "editor/editortheme.h"

Q_LOGGING_CATEGORY(lcEditorTheme, "kscope.editor.theme", QtInfoMsg)

namespace
{

/**
 * Makes a colour of a theme usable for a window. A theme may leave a colour
 * out, or use a transparent one that the editor draws over the background.
 * @param	rgba		The colour of the theme
 * @param	clrBack		The background under a transparent colour
 * @param	clrDefault	The colour to use if the theme has none
 * @return	An opaque colour
 */
QColor opaque(QRgb rgba, const QColor& clrBack, const QColor& clrDefault)
{
	const int nAlpha = qAlpha(rgba);

	if (nAlpha == 0)
		return clrDefault;

	const auto blend = [nAlpha](int nOver, int nUnder) {
		return (nOver * nAlpha + nUnder * (255 - nAlpha)) / 255;
	};
	return QColor(blend(qRed(rgba), clrBack.red()),
		blend(qGreen(rgba), clrBack.green()),
		blend(qBlue(rgba), clrBack.blue()));
}

} // namespace

/**
 * Compares all values, not only the names: the user can edit the colours of a
 * theme, and the automatic selection can give the theme that was chosen before.
 * @param	other	The colours to compare with
 * @return	true if all values are the same
 */
bool ThemeColors::operator==(const ThemeColors& other) const
{
	return sName == other.sName && bAutomatic == other.bAutomatic &&
		clrBack == other.clrBack && clrText == other.clrText &&
		clrCurrentLine == other.clrCurrentLine &&
		clrSelection == other.clrSelection &&
		clrSelectedText == other.clrSelectedText &&
		clrIconBorder == other.clrIconBorder &&
		clrLineNumbers == other.clrLineNumbers &&
		clrSearch == other.clrSearch && clrComment == other.clrComment &&
		clrLink == other.clrLink && clrLinkVisited == other.clrLinkVisited;
}

/**
 * Class constructor.
 * Reads the current theme.
 * @param	pParent	The parent object
 */
EditorTheme::EditorTheme(QObject* pParent) : QObject(pParent),
	m_colors(read())
{
	KTextEditor::Editor* pEditor = KTextEditor::Editor::instance();

	if (pEditor) {
		connect(pEditor, &KTextEditor::Editor::configChanged, this,
			&EditorTheme::slotConfigChanged);
	}

	qCDebug(lcEditorTheme) << "theme at the start:" << m_colors.sName
		<< "automatic:" << m_colors.bAutomatic;
}

/**
 * Class destructor.
 */
EditorTheme::~EditorTheme()
{
}

/**
 * Reads the theme again, without emitting changed().
 * Call this after the palette of the application has changed: with automatic
 * selection KTextEditor has selected another theme then, but tells so later.
 * @return	true if the colours have changed, false otherwise
 */
bool EditorTheme::refresh()
{
	const ThemeColors colors = read();
	const bool bChanged = (colors != m_colors);

	m_colors = colors;
	qCDebug(lcEditorTheme) << "theme read:" << m_colors.sName << "automatic:"
		<< m_colors.bAutomatic << "changed:" << bChanged;
	return bChanged;
}

/**
 * Shows the configuration dialogue of the editor, which has the colour themes.
 * Returns when the dialogue is closed.
 * @param	pParent	The parent widget of the dialogue
 */
void EditorTheme::showConfigDialog(QWidget* pParent)
{
	KTextEditor::Editor* pEditor = KTextEditor::Editor::instance();

	if (!pEditor) {
		qCWarning(lcEditorTheme) << "no KTextEditor implementation available";
		return;
	}

	qCDebug(lcEditorTheme) << "editor configuration opened";
	pEditor->configDialog(pParent);
	qCDebug(lcEditorTheme) << "editor configuration closed";
}

/**
 * Reads the global theme of the editor. The theme chosen for a single view
 * does not matter.
 * @return	The colours; the default ones if there is no valid theme
 */
ThemeColors EditorTheme::read()
{
	const KTextEditor::Editor* pEditor = KTextEditor::Editor::instance();
	ThemeColors colors;

	if (!pEditor) {
		qCWarning(lcEditorTheme) << "no KTextEditor implementation available";
		return colors;
	}

	using KSyntaxHighlighting::Theme;
	const Theme theme = pEditor->theme();
	if (!theme.isValid()) {
		qCWarning(lcEditorTheme) << "the editor has no valid colour theme";
		return colors;
	}

	colors.sName = theme.name();

	// There is no public function for this setting of KTextEditor
	colors.bAutomatic = KSharedConfig::openConfig()->group(
		QStringLiteral("KTextEditor Renderer")).readEntry(
		"Auto Color Theme Selection", true);

	// The other colours are drawn over the background
	colors.clrBack = opaque(theme.editorColor(Theme::BackgroundColor),
		Qt::white, colors.clrBack);
	const auto editorColor = [&](Theme::EditorColorRole role,
		const QColor& clrDefault) {
		return opaque(theme.editorColor(role), colors.clrBack, clrDefault);
	};
	const auto textColor = [&](QRgb rgba, const QColor& clrDefault) {
		return opaque(rgba, colors.clrBack, clrDefault);
	};

	colors.clrText = textColor(theme.textColor(Theme::Normal), colors.clrText);
	colors.clrCurrentLine = editorColor(Theme::CurrentLine, colors.clrBack);
	colors.clrSelection = editorColor(Theme::TextSelection,
		colors.clrSelection);
	colors.clrSelectedText = textColor(theme.selectedTextColor(Theme::Normal),
		colors.clrText);
	colors.clrIconBorder = editorColor(Theme::IconBorder, colors.clrBack);
	colors.clrLineNumbers = editorColor(Theme::LineNumbers, colors.clrText);
	colors.clrSearch = editorColor(Theme::SearchHighlight, colors.clrBack);
	colors.clrComment = textColor(theme.textColor(Theme::Comment),
		colors.clrText);
	colors.clrLink = textColor(theme.textColor(Theme::DataType),
		colors.clrText);
	colors.clrLinkVisited = textColor(theme.textColor(Theme::Function),
		colors.clrText);
	return colors;
}

/**
 * Reads the theme again when the configuration of the editor has changed.
 * This slot is connected to the configChanged() signal of the editor, which is
 * also emitted for other settings, and twice for a new theme.
 */
void EditorTheme::slotConfigChanged()
{
	if (!refresh()) {
		qCDebug(lcEditorTheme) << "configuration changed, theme skipped:"
			<< m_colors.sName;
		return;
	}

	qCDebug(lcEditorTheme) << "configuration changed, new theme:"
		<< m_colors.sName << "automatic:" << m_colors.bAutomatic;
	emit changed();
}
