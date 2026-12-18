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

#include <QCheckBox>
#include <QComboBox>
#include <QLineEdit>
#include "config/prefopt.h"
#include "config/kscopeconfig.h"

/**
 * Class constructor.
 * @param	pParent	The parent widget
 */
PrefOpt::PrefOpt(QWidget* pParent) : QWidget(pParent)
{
	setupUi(this);

	// Set initial values
	load();
		
	// Emit the "modified" signal whenever any of the widgets changes its
	// its. This will notify the parent dialogue to enable its "Apply"
	// button
	connect(m_pReadOnlyCheck, &QCheckBox::toggled, this, &PrefOpt::modified);
	connect(m_pLastProjCheck, &QCheckBox::toggled, this, &PrefOpt::modified);
	connect(m_pTagHlCheck, &QCheckBox::toggled, this, &PrefOpt::modified);
	connect(m_pBriefQueryCaptCheck, &QCheckBox::toggled, this,
		&PrefOpt::modified);
	connect(m_pWarnModifiedOnDiskCheck, &QCheckBox::toggled, this,
		&PrefOpt::modified);
	connect(m_pAutoSortCheck, &QCheckBox::toggled, this, &PrefOpt::modified);
	connect(m_pExtEditorEdit, &QLineEdit::textChanged, this,
		&PrefOpt::modified);
	connect(m_pImageViewerURL, &UrlRequester::textChanged, this,
		&PrefOpt::modified);
	connect(m_pSysProfileCB, &QComboBox::activated, this, &PrefOpt::modified);
	connect(m_pEditorPopupCB, &QComboBox::activated, this, &PrefOpt::modified);
	connect(m_pToolBarStyleCB, &QComboBox::activated, this, &PrefOpt::modified);
}

/**
 * Class destructor.
 */
PrefOpt::~PrefOpt()
{
}

/**
 * Reads the current settings from the configuration object, and applies them
 * the the page's widget.
 */
void PrefOpt::load()
{
	m_pReadOnlyCheck->setChecked(Config().getReadOnlyMode());
	m_pLastProjCheck->setChecked(Config().getLoadLastProj());
	m_pTagHlCheck->setChecked(Config().getAutoTagHl());
	m_pBriefQueryCaptCheck->setChecked(Config().getUseBriefQueryCaptions());
	m_pWarnModifiedOnDiskCheck->setChecked(Config().getWarnModifiedOnDisk());
	m_pAutoSortCheck->setChecked(Config().getAutoSortFiles());
	m_pExtEditorEdit->setText(Config().getExtEditor());
	m_pImageViewerURL->setUrl(Config().getImageViewer());
	
	switch (Config().getSysProfile()) {
	case KScopeConfig::Fast:
		m_pSysProfileCB->setCurrentIndex(0);
		break;
		
	case KScopeConfig::Slow:
		m_pSysProfileCB->setCurrentIndex(1);
		break;
	}
	
	switch (Config().getEditorPopup()) {
	case KScopeConfig::Embedded:
		m_pEditorPopupCB->setCurrentIndex(0);
		break;
		
	case KScopeConfig::KScopeOnly:
		m_pEditorPopupCB->setCurrentIndex(1);
		break;
	}		
	
	// The entries have the order of KScopeConfig::ToolBarStyle
	m_pToolBarStyleCB->setCurrentIndex(Config().getToolBarStyle());
}

/**
 * Commits settings changes to the configuration object.
 */
void PrefOpt::apply()
{
	Config().setReadOnlyMode(m_pReadOnlyCheck->isChecked());
	Config().setLoadLastProj(m_pLastProjCheck->isChecked());
	Config().setAutoTagHl(m_pTagHlCheck->isChecked());
	Config().setUseBriefQueryCaptions(m_pBriefQueryCaptCheck->isChecked());
	Config().setWarnModifiedOnDisk(m_pWarnModifiedOnDiskCheck->isChecked());
	Config().setAutoSortFiles(m_pAutoSortCheck->isChecked());
	Config().setExtEditor(m_pExtEditorEdit->text());
	
	// The program is started without a shell, which would expand "~"
	Config().setImageViewer(UrlRequester::expandPath(
		m_pImageViewerURL->lineEdit()->text().trimmed()));
	
	switch (m_pSysProfileCB->currentIndex()) {
	case 0 :
		Config().setSysProfile(KScopeConfig::Fast);
		break;
		 
	case 1:
		Config().setSysProfile(KScopeConfig::Slow);
		break;
	}
	
	switch (m_pEditorPopupCB->currentIndex()) {
	case 0:
		Config().setEditorPopup(KScopeConfig::Embedded);
		break;
		
	case 1:
		Config().setEditorPopup(KScopeConfig::KScopeOnly);
		break;
	}
	
	Config().setToolBarStyle(
		KScopeConfig::ToolBarStyle(m_pToolBarStyleCB->currentIndex()));
}

