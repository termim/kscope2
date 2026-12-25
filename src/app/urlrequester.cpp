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

#include <pwd.h>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QIcon>
#include <QLineEdit>
#include <QRegularExpression>
#include <QToolButton>
#include <QUrl>
#include <KLocalizedString>
#include "app/urlrequester.h"
#include "app/pathcompleter.h"

Q_LOGGING_CATEGORY(lcUrlRequester, "kscope.app.urlrequester", QtInfoMsg)

/**
 * Class constructor.
 * Creates the line edit and the dialog button. The default mode selects files.
 * @param	pParent	The parent widget
 */
UrlRequester::UrlRequester(QWidget* pParent) : QWidget(pParent),
	m_mode(File)
{
	QHBoxLayout* pLayout = new QHBoxLayout(this);
	pLayout->setContentsMargins(0, 0, 0, 0);

	m_pEdit = new QLineEdit(this);
	m_pCompleter = new PathCompleter(m_pEdit);
	pLayout->addWidget(m_pEdit, 1);

	m_pButton = new QToolButton(this);
	m_pButton->setIcon(QIcon::fromTheme(QStringLiteral("document-open")));
	m_pButton->setText(QStringLiteral("..."));
	m_pButton->setToolTip(i18n("Open file dialog"));
	// A screen reader would call it "..."
	m_pButton->setAccessibleName(m_pButton->toolTip());
	pLayout->addWidget(m_pButton);

	// Without a focus policy QWidget::setTabOrder() ignores this widget, and
	// the forms lose their tab order
	setFocusPolicy(Qt::StrongFocus);
	setFocusProxy(m_pEdit);

	connect(m_pEdit, &QLineEdit::textChanged, this, &UrlRequester::textChanged);
	connect(m_pButton, &QToolButton::clicked, this,
		&UrlRequester::slotOpenDialog);
	// Queued: the line edit writes the chosen text after a direct slot, and would
	// overwrite a text set by a receiver of urlSelected()
	connect(m_pCompleter, QOverload<const QString&>::of(&QCompleter::activated),
		this, &UrlRequester::slotPathCompleted, Qt::QueuedConnection);
}

/**
 * Returns the path in the line edit, with a leading "~", "~user", "$VAR" or
 * "file:" expanded.
 * @return	The expanded path
 */
QString UrlRequester::url() const
{
	return expandPath(m_pEdit->text());
}

/**
 * Sets the text of the line edit. The text is stored as given; url() expands it.
 * @param	sUrl	The new text
 */
void UrlRequester::setUrl(const QString& sUrl)
{
	m_pEdit->setText(sUrl);
}

/**
 * Selects whether the dialog chooses files or directories. The completion list
 * offers only directories in the mode Directory, and files, too, in the mode File.
 * @param	mode	The new mode
 */
void UrlRequester::setMode(Mode mode)
{
	m_mode = mode;
	m_pCompleter->setDirectoriesOnly(mode == Directory);
	qCDebug(lcUrlRequester) << "mode" << (mode == File ? "file" : "directory");
}

/**
 * Sets the name filter of the file dialog.
 * @param	sFilter	A Qt name filter, such as "cscope.proj" or "*.c *.h"
 */
void UrlRequester::setFilter(const QString& sFilter)
{
	m_sFilter = sFilter;
	qCDebug(lcUrlRequester) << "filter" << sFilter;
}

/**
 * Expands the start of a path.
 * Only the start of the text is expanded, and only once:
 * "file:" URLs become local paths, "~" and "~user" become home directories and
 * "$VAR" becomes the value of a set environment variable. Anything else, an
 * unknown user and an unset variable leave the text unchanged; the text is never
 * trimmed or cleaned.
 * @param	sText	The text to expand
 * @return	The expanded path
 */
QString UrlRequester::expandPath(const QString& sText)
{
	static const QRegularExpression reHome(QStringLiteral("^~([^/]*)(/.*)?$"));
	static const QRegularExpression reVar(
		QStringLiteral("^\\$([A-Za-z_][A-Za-z0-9_]*)(.*)$"),
		QRegularExpression::DotMatchesEverythingOption);

	if (sText.startsWith(QLatin1String("file:"))) {
		QString sPath = QUrl(sText).toLocalFile();
		return sPath.isEmpty() ? sText : sPath;
	}

	QRegularExpressionMatch match = reHome.match(sText);
	if (match.hasMatch()) {
		QString sUser = match.captured(1);
		if (sUser.isEmpty())
			return QDir::homePath() + match.captured(2);

		struct passwd* pPw = getpwnam(sUser.toLocal8Bit().constData());
		if (pPw == nullptr) {
			qCDebug(lcUrlRequester) << "unknown user, not expanded:" << sText;
			return sText;
		}
		return QString::fromLocal8Bit(pPw->pw_dir) + match.captured(2);
	}

	match = reVar.match(sText);
	if (match.hasMatch()) {
		QByteArray name = match.captured(1).toLatin1();
		if (!qEnvironmentVariableIsSet(name.constData())) {
			qCDebug(lcUrlRequester) << "unset variable, not expanded:" << sText;
			return sText;
		}
		return qEnvironmentVariable(name.constData()) + match.captured(2);
	}

	return sText;
}

/**
 * Sets the text and reports it as selected, as if chosen in the dialog.
 * @param	sUrl	The selected path
 */
void UrlRequester::selectUrl(const QString& sUrl)
{
	qCDebug(lcUrlRequester) << "selected" << sUrl;
	setUrl(sUrl);
	emit urlSelected(sUrl);
}

/**
 * Opens the file or directory dialog, starting at the current path (or its
 * directory, or the home directory), and selects the chosen path.
 * This slot is connected to the clicked() signal of the button.
 */
void UrlRequester::slotOpenDialog()
{
	QString sText = m_pEdit->text();
	QFileInfo fi(url());
	QString sStart;

	if (fi.isDir())
		sStart = fi.absoluteFilePath();
	else if (!sText.isEmpty() && fi.absoluteDir().exists())
		sStart = fi.absolutePath();
	else
		sStart = QDir::homePath();

	qCDebug(lcUrlRequester) << "dialog opened, mode"
		<< (m_mode == File ? "file" : "directory") << "start" << sStart;

	QString sResult;
	if (m_mode == File)
		sResult = QFileDialog::getOpenFileName(this, QString(), sStart, m_sFilter);
	else
		sResult = QFileDialog::getExistingDirectory(this, QString(), sStart);

	if (sResult.isEmpty()) {
		qCDebug(lcUrlRequester) << "dialog cancelled";
		return;
	}

	qCDebug(lcUrlRequester) << "dialog result" << sResult;
	selectUrl(sResult);
}

/**
 * Reports a path chosen in the completion list as selected, if it is of the kind
 * of the mode. A directory in the mode File is only a step on the way to a file.
 * This slot is connected to the activated() signal of the completer.
 * @param	sText	The chosen path, as written into the line edit
 */
void UrlRequester::slotPathCompleted(const QString& sText)
{
	const QString sPath = expandPath(sText);
	const QFileInfo fi(sPath);
	const bool bSelected = (m_mode == Directory) ? fi.isDir() :
		(fi.exists() && !fi.isDir());

	qCDebug(lcUrlRequester) << "completion chosen" << sPath << "selected"
		<< bSelected;
	if (bSelected)
		emit urlSelected(sPath);
}
