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

#include <QLabel>
#include <QLineEdit>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextEdit>
#include <KLocalizedString>
#include "config/preffrontend.h"
#include "app/urlrequester.h"
#include "config/kscopeconfig.h"
#include "config/preferencesdlg.h"
#include "frontends/cscopetool.h"
#include "frontends/ctagstool.h"
#include "frontends/dottool.h"

namespace
{

/** The tools in the order of the fields. */
const BaseTool::Kind s_kinds[] = {BaseTool::Cscope, BaseTool::Ctags,
	BaseTool::Dot};

} // namespace

/**
 * Class constructor.
 * @param	pParent	The parent widget
 */
PrefFrontend::PrefFrontend(QWidget* pParent) : QWidget(pParent)
{
	setupUi(this);

	// The marks of failed tools are added to these texts
	for (BaseTool::Kind kind : s_kinds)
		m_slLabelTexts << toolLabel(kind)->text();

	// Set initial values
	load();

	// Look for the programmes, also in the user's PATH
	connect(m_pGuessButton, &QPushButton::clicked, this,
		&PrefFrontend::slotGuessPaths);
		
	// Emit the modified() signal when a new path is set; an edited field
	// loses its mark and its error
	for (BaseTool::Kind kind : s_kinds) {
		connect(toolField(kind), &UrlRequester::textChanged, this,
			&PrefFrontend::modified);
		connect(toolField(kind), &UrlRequester::textChanged, this,
			[this, kind]() { removeFailure(kind); });
	}
}

/**
 * Class destructor.
 */
PrefFrontend::~PrefFrontend()
{
}

/**
 * Reads the current settings from the configuration object, and applies them
 * the the page's widget.
 */
void PrefFrontend::load()
{
	m_pCscopeURL->lineEdit()->setText(Config().getCscopePath());
	m_pCtagsURL->lineEdit()->setText(Config().getCtagsPath());
	m_pDotURL->lineEdit()->setText(Config().getDotPath());
}

/**
 * Commits settings changes to the configuration object.
 */
void PrefFrontend::apply()
{
	Config().setCscopePath(m_pCscopeURL->url());
	Config().setCtagsPath(m_pCtagsURL->url());
	Config().setDotPath(m_pDotURL->url());
}

/**
 * Checks the programmes of the three fields. A tool that fails is marked: a red
 * cross with a tooltip on its label, its error in red in the text area; a tool
 * that passes loses its mark. The text area shows only the failures.
 * A path that the user has typed is checked as it is: if it fails, it stays in
 * its field, marked, even when PATH has a programme that would pass (Guess takes
 * that one). Only an empty field is looked up by the names of the tool, and the
 * programme found goes into it.
 * @return	true if all three tools passed, false otherwise
 */
bool PrefFrontend::verifyTools()
{
	QStringList slFailed;

	m_pScriptText->clear();
	m_listResults.clear();
	for (BaseTool::Kind kind : s_kinds) {
		const QString sName = BaseTool::toolName(kind);
		UrlRequester* pField = toolField(kind);
		const QString sGiven = pField->url();
		const std::unique_ptr<BaseTool> pTool = newTool(kind);

		pTool->setPath(sGiven);
		pTool->setSearchCandidates(false);
		const bool bPassed = pTool->verify();
		m_listResults << pTool->result();
		if (!bPassed) {
			qCDebug(lcPrefs) << sName << "failed:" << pTool->verifyError();
			slFailed << sName;
			showFailure(m_listResults.last());
			continue;
		}

		qCDebug(lcPrefs) << sName << "passed:" << pTool->path();
		if (pTool->path() != sGiven) {
			qCDebug(lcPrefs) << sName << "empty field filled:" << pTool->path();
			pField->lineEdit()->setText(pTool->path());
		}
		clearMark(kind);
	}

	if (!slFailed.isEmpty())
		qCWarning(lcPrefs) << "programmes failed their check:" << slFailed;
	return slFailed.isEmpty();
}

/**
 * Shows the outcome of a check made elsewhere, as verifyTools() would, without
 * checking the programmes again: the tools that failed are marked. The fields
 * must hold the paths that were checked.
 * @param	listResults	The outcome, one per tool
 */
void PrefFrontend::showResults(const QList<BaseTool::Result>& listResults)
{
	m_pScriptText->clear();
	for (const BaseTool::Result& res : listResults) {
		if (res.status == BaseTool::Verified)
			clearMark(res.kind);
		else
			showFailure(res);
	}
	qCDebug(lcPrefs) << "results shown for" << listResults.size() << "tools";
}

/**
 * Looks for the three programmes: the path in each field first, then the
 * candidate names in the user's PATH. Shows the course of each check; a
 * programme that passes goes into its field.
 */
void PrefFrontend::slotGuessPaths()
{
	m_pScriptText->clear();
	for (BaseTool::Kind kind : s_kinds) {
		const QString sName = BaseTool::toolName(kind);
		UrlRequester* pField = toolField(kind);
		const std::unique_ptr<BaseTool> pTool = newTool(kind);

		pTool->setPath(pField->url());
		pTool->setSearchCandidates(true);
		const bool bPassed = pTool->verify();
		for (const QString& sLine : pTool->report())
			addLine(sLine);

		if (!bPassed) {
			qCDebug(lcPrefs) << "guess:" << sName << "failed:"
				<< pTool->verifyError();
			showFailure(pTool->result());
			continue;
		}

		qCDebug(lcPrefs) << "guess:" << sName << "found" << pTool->path();
		pField->lineEdit()->setText(pTool->path());
		clearMark(kind);
	}
}

/**
 * @param	kind	A tool
 * @return	A new object of the tool's class, for its check
 */
std::unique_ptr<BaseTool> PrefFrontend::newTool(BaseTool::Kind kind)
{
	switch (kind) {
	case BaseTool::Cscope:
		return std::make_unique<CscopeTool>();
	case BaseTool::Ctags:
		return std::make_unique<CtagsTool>();
	case BaseTool::Dot:
		break;
	}

	return std::make_unique<DotTool>();
}

/**
 * @param	kind	A tool
 * @return	The label of its field
 */
QLabel* PrefFrontend::toolLabel(BaseTool::Kind kind) const
{
	switch (kind) {
	case BaseTool::Cscope:
		return textLabel1;
	case BaseTool::Ctags:
		return textLabel2;
	case BaseTool::Dot:
		break;
	}

	return textLabel1_2;
}

/**
 * @param	kind	A tool
 * @return	Its path field
 */
UrlRequester* PrefFrontend::toolField(BaseTool::Kind kind) const
{
	switch (kind) {
	case BaseTool::Cscope:
		return m_pCscopeURL;
	case BaseTool::Ctags:
		return m_pCtagsURL;
	case BaseTool::Dot:
		break;
	}

	return m_pDotURL;
}

/**
 * Puts a red cross before the label of a tool that failed its check; its
 * tooltip tells why.
 * @param	kind	The tool
 * @param	status	The result of its check (NotFound or NotVerified)
 */
void PrefFrontend::markTool(BaseTool::Kind kind, BaseTool::Status status)
{
	QLabel* pLabel = toolLabel(kind);

	pLabel->setTextFormat(Qt::RichText);
	pLabel->setText(QStringLiteral("<img src=\":/kscope/pics/tool_failed.svg\" "
		"width=\"16\" height=\"16\">&nbsp;") +
		m_slLabelTexts.at(kind).toHtmlEscaped());
	pLabel->setToolTip(status == BaseTool::NotFound ? i18n("Not found") :
		i18n("Could not be verified"));
}

/**
 * Removes the mark of a tool (see markTool()).
 * @param	kind	The tool
 */
void PrefFrontend::clearMark(BaseTool::Kind kind)
{
	QLabel* pLabel = toolLabel(kind);

	if (pLabel->toolTip().isEmpty())
		return;

	pLabel->setTextFormat(Qt::AutoText);
	pLabel->setText(m_slLabelTexts.at(kind));
	pLabel->setToolTip(QString());
}

/**
 * Shows a tool that failed its check: marks it and adds its error in red.
 * @param	res	The outcome of its check
 */
void PrefFrontend::showFailure(const BaseTool::Result& res)
{
	markTool(res.kind, res.status);
	addLine(i18n("%1: %2", BaseTool::toolName(res.kind), res.sError), res.kind);
}

/**
 * Removes the mark of a tool and its error (see showFailure()), when its field
 * is edited. The other lines stay.
 * @param	kind	The tool
 */
void PrefFrontend::removeFailure(BaseTool::Kind kind)
{
	QList<std::pair<QString, int>> listLines;
	bool bFound = false;

	clearMark(kind);

	// Keep the other lines, with their colours
	for (QTextBlock block = m_pScriptText->document()->begin(); block.isValid();
		block = block.next()) {
		if (block.userState() == int(kind))
			bFound = true;
		else
			listLines.append({block.text(), block.userState()});
	}
	if (!bFound)
		return;

	m_pScriptText->clear();
	for (const auto& line : std::as_const(listLines))
		addLine(line.first, line.second);
	qCDebug(lcPrefs) << BaseTool::toolName(kind) << "error removed after an edit";
}

/**
 * Adds a line to the text area.
 * @param	sLine		The text
 * @param	nFailedKind	(Optional) The tool whose error the line is, shown in
 *						red; -1 (default) for a line in the normal colour
 */
void PrefFrontend::addLine(const QString& sLine, int nFailedKind)
{
	QTextCursor cursor(m_pScriptText->document());
	QTextCharFormat format;

	if (nFailedKind >= 0)
		format.setForeground(QColor(Qt::red));

	cursor.movePosition(QTextCursor::End);
	if (!m_pScriptText->document()->isEmpty())
		cursor.insertBlock(QTextBlockFormat(), format);
	cursor.insertText(sLine, format);
	cursor.block().setUserState(nFailedKind);
}
