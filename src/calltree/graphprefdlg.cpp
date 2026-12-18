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

#include <QSpinBox>
#include "calltree/graphprefdlg.h"

/**
 * Class constructor.
 * @param	nMaxNodeDegree	The current maximal node degree
 * @param	pParent			The parent widget
 */
GraphPrefDlg::GraphPrefDlg(int nMaxNodeDegree, QWidget* pParent) :
	QDialog(pParent)
{
	setupUi(this);
	setModal(true);

	connect(m_pColorButton, &QPushButton::clicked, this,
		&GraphPrefDlg::slotColorClicked);
	connect(m_pFontButton, &QPushButton::clicked, this,
		&GraphPrefDlg::slotFontClicked);

	m_pMaxDegSpin->setValue(nMaxNodeDegree);
}

/**
 * Class destructor.
 */
GraphPrefDlg::~GraphPrefDlg()
{
}

/**
 * @return	The maximal degree value set in the spin box
 */
int GraphPrefDlg::getMaxNodeDegree() const
{
	return m_pMaxDegSpin->value();
}

/**
 * Requests the general preferences dialogue, showing the "Fonts" page.
 * This slot is connected to the clicked() signal of the fonts button.
 */
void GraphPrefDlg::slotFontClicked()
{
	emit preferencesRequested(Fonts);
}

/**
 * Requests the general preferences dialogue, showing the "Colours" page.
 * This slot is connected to the clicked() signal of the colours button.
 */
void GraphPrefDlg::slotColorClicked()
{
	emit preferencesRequested(Colors);
}
