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

#include <QDir>
#include <QMessageBox>
#include <QRegularExpression>
#include <KLocalizedString>
#include "project/newprojectdlg.h"
#include "project/projectmanager.h"

/**
 * Class constructor.
 * @param	bNewProj	true to create a new project dialog, false to display
 *						the properties of an existing project
 * @param	pParent		The parent widget
 */
NewProjectDlg::NewProjectDlg(bool bNewProj, QWidget* pParent) :
	QDialog(pParent),
	m_bNewProj(bNewProj)
{
	ProjectBase::Options opt;

	setupUi(this);
	qCDebug(lcProject) << "project dialog," << (bNewProj ? "new" : "properties");

	// Create the auto-completion sub-dialogue
	m_pAutoCompDlg = new AutoCompletionDlg(this);
	
	// Restrict the path requester to existing directories.
	m_pPathRequester->setMode(UrlRequester::Directory);
	m_pSrcRootRequester->setMode(UrlRequester::Directory);
	
	// Set up the Create/Cancel buttons
	connect(m_pCreateButton, &QPushButton::clicked, this, &NewProjectDlg::accept);
	connect(m_pCancelButton, &QPushButton::clicked, this, &QDialog::reject);

	// Show the auto-completion properties dialogue
	connect(m_pACButton, &QPushButton::clicked, m_pAutoCompDlg,
		&AutoCompletionDlg::exec);

	// Manage the list of file types
	connect(m_pAddButton, &QPushButton::clicked, this,
		&NewProjectDlg::slotAddType);
	connect(m_pRemoveButton, &QPushButton::clicked, this,
		&NewProjectDlg::slotRemoveType);
	connect(m_pAvailTypesList, &QListWidget::currentTextChanged, this,
		&NewProjectDlg::slotAvailTypesChanged);
		
	// Perform actions specific to the type of dialog (new project or
	// project properties)
	if (bNewProj) {
		// Set default project properties. The sources are more likely to be
		// in the home directory than anywhere in the file system
		ProjectBase::getDefOptions(opt);
		opt.sSrcRootPath = QDir::homePath();
		qCDebug(lcProject) << "default source root" << opt.sSrcRootPath;
		setProperties("", "", opt);
	}
	else {
		// Give appropriate titles to the dialog and the accept button
		setWindowTitle(i18n("Project Properties"));
		m_pCreateButton->setText(i18n("OK"));
		
		// Disable the non-relevant widgets
		m_pNameEdit->setEnabled(false);
		m_pPathRequester->setEnabled(false);
	}
}

/**
 * Class destructor.
 */
NewProjectDlg::~NewProjectDlg()
{
}

/**
 * Configures the dialog's widget to display the properties of the current
 * project.
 * @param	sName	The project's name
 * @param	sPath	The project's path
 * @param	opt		Project parameters configurable in this dialogue
 */
void NewProjectDlg::setProperties(const QString& sName, const QString& sPath,
	const ProjectBase::Options& opt)
{
	QStringList::ConstIterator itr;
	
	// Set values for current project
	m_pNameEdit->setText(sName);
	m_pPathRequester->setUrl(sPath);
	m_pSrcRootRequester->setUrl(opt.sSrcRootPath);
	m_pKernelCheck->setChecked(opt.bKernel);
	m_pInvCheck->setChecked(opt.bInvIndex);
	m_pNoCompCheck->setChecked(opt.bNoCompress);
	m_pSlowPathCheck->setChecked(opt.bSlowPathDef);
	
	if (opt.nAutoRebuildTime >= 0) {
		m_pAutoRebuildCheck->setChecked(true);
		m_pAutoRebuildSpin->setValue(opt.nAutoRebuildTime);
	}

	if (opt.bACEnabled) {
		m_pACCheck->setChecked(true);
	}
	
	if (opt.nTabWidth > 0) {
		m_pTabWidthCheck->setChecked(true);
		m_pTabWidthSpin->setValue(opt.nTabWidth);
	}
	
	// Initialise the auto-completion sub-dialogue
	m_pAutoCompDlg->m_nMinChars = opt.nACMinChars;
	m_pAutoCompDlg->m_nDelay = opt.nACDelay;
	m_pAutoCompDlg->m_nMaxEntries = opt.nACMaxEntries;
	
	// Add type strings to the types list box
	for (itr = opt.slFileTypes.begin(); itr != opt.slFileTypes.end(); ++itr)
		m_pTypesList->addItem(*itr);
	
	m_pCtagsCmdEdit->setPlainText(opt.sCtagsCmd);
}

/**
 * Retrieves the text entered by the user in the dialog's "Project Name" edit
 * box.
 * @return	The name of the new project
 */
QString NewProjectDlg::getName()
{
	return m_pNameEdit->text();
}

/**
 * Retrieves the text entered by the user in the dialog's "Project Path" edit
 * box.
 * Note that the chosen path will be the parent of the new project's
 * directory, created under it using the project's name.
 * @return	The full path of the parent directory for the new project
 */
QString NewProjectDlg::getPath()
{
	if (m_pHiddenDirCheck->isChecked())
		return getSrcRoot() + "/.cscope";
	
	return m_pPathRequester->url();
}

/**
 * @return	The source root chosen by accept(), or the text in the dialog before
 *			that
 */
QString NewProjectDlg::getSrcRoot() const
{
	return m_sSrcRoot.isEmpty() ? m_pSrcRootRequester->url() : m_sSrcRoot;
}

/**
 * Fills a structure with all user-configured project options.
 * @param	opt	The structure to fill
 */
void NewProjectDlg::getOptions(ProjectBase::Options& opt)
{
	opt.sSrcRootPath = getSrcRoot();
	opt.slFileTypes = m_slTypes;
	opt.bKernel = m_pKernelCheck->isChecked();
	opt.bInvIndex = m_pInvCheck->isChecked();
	opt.bNoCompress = m_pNoCompCheck->isChecked();
	opt.bSlowPathDef = m_pSlowPathCheck->isChecked();
		
	if (m_pAutoRebuildCheck->isChecked())
		opt.nAutoRebuildTime = m_pAutoRebuildSpin->value();
	else
		opt.nAutoRebuildTime = -1;
		
	if (m_pTabWidthCheck->isChecked())
		opt.nTabWidth = m_pTabWidthSpin->value();
	else
		opt.nTabWidth = 0;
		
	opt.bACEnabled = m_pACCheck->isChecked();
	opt.nACMinChars = m_pAutoCompDlg->m_nMinChars;
	opt.nACDelay = m_pAutoCompDlg->m_nDelay;
	opt.nACMaxEntries = m_pAutoCompDlg->m_nMaxEntries;
	
	opt.sCtagsCmd = m_pCtagsCmdEdit->toPlainText();
}

/**
 * Asks what to do with the existing project in the chosen directory: open it
 * or, if this is not possible, repair or re-create it.
 * @return	true to use this project, false to return to the dialog
 */
bool NewProjectDlg::askExisting()
{
	if (ProjectManager::canOpen(m_sExistingProj)) {
		m_existingAction = OpenExisting;
		return QMessageBox::question(this, i18n("KScope2"), i18n("The directory "
			"%1 already contains a project.\nWould you like to open this "
			"project instead?", m_sExistingProj)) == QMessageBox::Yes;
	}
	
	QMessageBox box(QMessageBox::Warning, i18n("KScope2"), i18n("The directory "
		"%1 already contains a project, but its project file (cscope.proj) is "
		"damaged or not compatible with this version of KScope2.\nWould you like "
		"to repair or re-create it?", m_sExistingProj), QMessageBox::Cancel, this);
	box.setInformativeText(i18n("Repair keeps the settings found in the file, and "
		"takes only missing ones from the New Project dialogue. Re-create takes "
		"all settings from the dialogue.\nBoth keep the list of source files and "
		"a backup of the old project file."));
	QPushButton* pRepair = box.addButton(i18n("&Repair"),
		QMessageBox::AcceptRole);
	QPushButton* pRecreate = box.addButton(i18n("Re-&create"),
		QMessageBox::AcceptRole);
	box.setDefaultButton(pRepair);
	box.exec();
	
	if (box.clickedButton() == pRepair)
		m_existingAction = RepairExisting;
	else if (box.clickedButton() == pRecreate)
		m_existingAction = RecreateExisting;
	else
		return false;
	
	return true;
}

/**
 * Ends the dialog after the user has clicked the "OK" button.
 * If the directory of a new project already holds a project, asks whether to
 * use that one instead. The dialog stays open if the user does not want this.
 */
void NewProjectDlg::accept()
{
	int i, nCount;
	
	// Validate the name of a new project
	if (m_bNewProj) {
		// The whole name must match
		QRegularExpression re(
			QRegularExpression::anchoredPattern("[^ \\t\\n]+"));
		if (!re.match(m_pNameEdit->text()).hasMatch()) {
			qCDebug(lcProject) << "rejected project name"
				<< m_pNameEdit->text();
			QMessageBox::critical(this, i18n("Error"), i18n("Project names "
				"must not contain whitespace."));
			return;
		}
	}
	
	// Clean-up the source root. A missing directory is replaced by the default
	QDir dir(m_pSrcRootRequester->url());
	if (dir.exists()) {
		m_sSrcRoot = dir.absolutePath();
	}
	else {
		m_sSrcRoot = m_bNewProj ? QDir::homePath() : QString("/");
		qCDebug(lcProject) << "missing source root" << dir.path()
			<< "replaced by" << m_sSrcRoot;
	}

	// The dialog for a new project may be shown again: keep the text as entered
	if (!m_bNewProj)
		m_pSrcRootRequester->setUrl(m_sSrcRoot);

	// Offer to open a project that exists in the chosen directory. The source
	// root must be final, as it may contain this directory
	if (m_bNewProj) {
		m_sExistingProj = ProjectManager::findProject(getName(), getPath());
		if (!m_sExistingProj.isEmpty()) {
			qCDebug(lcProject) << "project exists in" << m_sExistingProj;
			if (!askExisting()) {
				qCDebug(lcProject) << "back to the new project dialog";
				m_sExistingProj.clear();
				return;
			}
		}
	}

	// Fill the string list with all file types (the dialog may be shown again)
	m_slTypes.clear();
	nCount = (int)m_pTypesList->count();
	for (i = 0; i < nCount; i++)
		m_slTypes.append(m_pTypesList->item(i)->text());

	qCDebug(lcProject) << "project dialog accepted, name" << getName()
		<< "path" << getPath();

	// Close the dialog
	QDialog::accept();
}

/**
 * Adds the the file type string in the edit-box to the list of project types.
 * This slot is called when the "Add.." button is clicked.
 */
void NewProjectDlg::slotAddType()
{
	QString sType;
		
	// Try the custom type edit-box first.
	sType = m_pTypesEdit->text();
	if (sType.isEmpty())
		return;

	// Validate the type string
	QRegularExpression reg("[ \\t\\n\\|\\\\\\/]");
	if (sType.contains(reg)) {
		qCDebug(lcProject) << "rejected file type" << sType;
		QMessageBox::critical(this, i18n("Error"),
			i18n("This is not a valid file type!"));
		return;
	}

	// Do not add an existing type.
	if (!m_pTypesList->findItems(sType,
		Qt::MatchExactly | Qt::MatchCaseSensitive).isEmpty()) {
		return;
	}

	// Add the file type to the list
	m_pTypesList->addItem(sType);
	m_pTypesEdit->clear();
	qCDebug(lcProject) << "file type added" << sType << "count"
		<< m_pTypesList->count();
}

/**
 * Removes the selected item from the list of file types.
 * This slot is called when the "Remove" button is clicked.
 */
void NewProjectDlg::slotRemoveType()
{
	int nItem;
	QString sType;
	
	// Verify an item is selected
	nItem = m_pTypesList->currentRow();
	if (nItem == -1)
		return;

	// Remove the selected item
	sType = m_pTypesList->currentItem()->text();
	delete m_pTypesList->takeItem(nItem);
	qCDebug(lcProject) << "file type removed" << sType << "count"
		<< m_pTypesList->count();
	
	// Add to the list of available types.
	if (m_pAvailTypesList->findItems(sType,
		Qt::MatchExactly | Qt::MatchCaseSensitive).isEmpty()) {
		m_pAvailTypesList->addItem(sType);
	}

}

/**
 * Changes the text in the types edit-box to reflect the current selection in
 * the list of available types.
 * This slot is called whenever a new item is highlighted in the list of
 * available types.
 * @param	sType	The newly selected type
 */
void NewProjectDlg::slotAvailTypesChanged(const QString& sType)
{
	m_pTypesEdit->setText(sType);
}

/**
 * Class constructor.
 * @param	pParent		The parent widget
 */
AutoCompletionDlg::AutoCompletionDlg(QWidget* pParent) : QDialog(pParent)
{
	setupUi(this);

	connect(m_pOKButton, &QPushButton::clicked, this, &AutoCompletionDlg::accept);
	connect(m_pCancelButton, &QPushButton::clicked, this, &QDialog::reject);
}

/**
 * Class destructor.
 */
AutoCompletionDlg::~AutoCompletionDlg()
{
}

/**
 * Displays the dialogue, and waits for either the "OK" or "Cancel" button to
 * be clicked.
 * Before the dialogue is displayed, the stored values are set to the widgets.
 * @return	The dialogue's termination code
 */
int AutoCompletionDlg::exec()
{
	// Set current values
	m_pMinCharsSpin->setValue(m_nMinChars);
	m_pDelaySpin->setValue(m_nDelay);
	m_pMaxEntriesSpin->setValue(m_nMaxEntries);

	// Show the dialogue
	return QDialog::exec();
}

/**
 * Stores the values set by the user in the dialogue widgets, and terminates
 * the dialogue.
 * This slot is connected to the clicked() signal of the "OK" button.
 */
void AutoCompletionDlg::accept()
{
	// Store widget values
	m_nMinChars = m_pMinCharsSpin->value();
	m_nDelay = m_pDelaySpin->value();
	m_nMaxEntries = m_pMaxEntriesSpin->value();
	
	// Close the dialogue, indicating acceptance
	QDialog::accept();
}

