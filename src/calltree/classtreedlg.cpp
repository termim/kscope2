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

#include <QButtonGroup>
#include <QShowEvent>
#include <QStackedWidget>
#include <QToolButton>
#include <KLocalizedString>
#include "calltree/classtreedlg.h"
#include "calltree/treewidget.h"

Q_LOGGING_CATEGORY(lcClassTree, "kscope.calltree.classtree", QtInfoMsg)

namespace
{
/** The format of the files that hold class trees. */
const QLatin1String FILE_FORMAT("kscope-classtree");

/** The keys of a class tree file. */
const QLatin1String VIEW_KEY("view");
const QLatin1String CHILDREN_KEY("children");
const QLatin1String PARENTS_KEY("parents");
const QLatin1String CASE_KEY("caseSensitive");
}

/**
 * Class constructor.
 * @param	pParent	The parent widget
 */
ClassTreeDlg::ClassTreeDlg(QWidget* pParent) : SavedTreeDlg(pParent)
{
	setupUi(this);

	// The view buttons select one of the pages of the stack
	m_pViewButtons = new QButtonGroup(this);
	m_pViewButtons->setExclusive(true);
	m_pViewButtons->addButton(m_pChildrenButton, Children);
	m_pViewButtons->addButton(m_pParentsButton, Parents);
	m_pChildrenButton->setChecked(true);
	m_pStack->setCurrentIndex(Children);
	connect(m_pViewButtons, &QButtonGroup::idClicked, this,
		&ClassTreeDlg::slotViewChanged);

	// Open the definition of a class
	connect(m_pChildrenWidget, &TreeWidget::lineRequested, this,
		&ClassTreeDlg::lineRequested);
	connect(m_pParentsWidget, &TreeWidget::lineRequested, this,
		&ClassTreeDlg::lineRequested);

	m_pChildrenWidget->setMode(TreeWidget::Children);
	m_pParentsWidget->setMode(TreeWidget::Parents);
}

/**
 * Class destructor.
 */
ClassTreeDlg::~ClassTreeDlg()
{
}

/**
 * @param	sClass	The class to use as the root of both views, as the user wrote it
 * @param	bCase	true if the case of this text matters, false otherwise
 */
void ClassTreeDlg::setRoot(const QString& sClass, bool bCase)
{
	qCDebug(lcClassTree) << "root" << sClass << "case" << bCase;
	setRootCase(bCase);
	m_sRoot = sClass;
	m_pChildrenWidget->setRoot(sClass);
	m_pParentsWidget->setRoot(sClass);
	showTitle();
}

/**
 * @param	bCase	true if the case of the root matters, false otherwise
 */
void ClassTreeDlg::setRootCase(bool bCase)
{
	m_bCase = bCase;
	m_pChildrenWidget->setRootCase(bCase);
	m_pParentsWidget->setRootCase(bCase);
}

/**
 * The views use the palette and the fonts of the application, so there is nothing
 * to apply.
 */
void ClassTreeDlg::applyPrefs()
{
	qCDebug(lcClassTree) << "no own settings to apply";
}

/**
 * @return	The format of the files that hold class trees
 */
QString ClassTreeDlg::fileFormat() const
{
	return FILE_FORMAT;
}

/**
 * Restores the window from the contents of its file.
 * @param	obj	The contents
 * @return	true if successful, false if they are bad
 */
bool ClassTreeDlg::readContents(const QJsonObject& obj)
{
	const QJsonValue valChildren = obj.value(CHILDREN_KEY);
	const QJsonValue valParents = obj.value(PARENTS_KEY);

	// A window without a class would be of no use
	if (!valChildren.isArray() || !valParents.isArray() ||
		!m_pChildrenWidget->fromJson(valChildren.toArray()) ||
		!m_pParentsWidget->fromJson(valParents.toArray()) ||
		m_pChildrenWidget->topLevelItem(0) == nullptr ||
		m_pParentsWidget->topLevelItem(0) == nullptr) {
		qCWarning(lcClassTree) << "load: bad class tree";
		return false;
	}

	m_sRoot = m_pChildrenWidget->topLevelItem(0)->text(0);
	setRootCase(obj.value(CASE_KEY).toBool(true));
	const int nView = obj.value(VIEW_KEY).toInt() == Parents ? Parents : Children;
	m_pViewButtons->button(nView)->setChecked(true);
	m_pStack->setCurrentIndex(nView);
	showTitle();

	// The trees show what was saved. An unknown level is queried when the user
	// opens it, not while the project opens
	m_bShown = true;
	qCDebug(lcClassTree) << "class tree read, root" << m_sRoot << "view" << nView;
	return true;
}

/**
 * @return	The contents of the window, for its file
 */
QJsonObject ClassTreeDlg::contents() const
{
	QJsonObject obj;

	obj[VIEW_KEY] = m_pViewButtons->checkedId();
	obj[CASE_KEY] = m_bCase;
	obj[CHILDREN_KEY] = m_pChildrenWidget->toJson();
	obj[PARENTS_KEY] = m_pParentsWidget->toJson();
	qCDebug(lcClassTree) << "class tree written, root" << m_sRoot;
	return obj;
}

/**
 * Queries the first view when a new window is first displayed.
 * @param	pEvent	Information on the show event
 */
void ClassTreeDlg::showEvent(QShowEvent* pEvent)
{
	if (!pEvent->spontaneous() && !m_bShown) {
		m_bShown = true;
		slotViewChanged(m_pViewButtons->checkedId());
	}

	SavedTreeDlg::showEvent(pEvent);
}

/**
 * Shows the class and the view in the title bar.
 */
void ClassTreeDlg::showTitle()
{
	if (m_pViewButtons->checkedId() == Parents)
		setWindowTitle(i18n("Parents of %1", m_sRoot));
	else
		setWindowTitle(i18n("Children of %1", m_sRoot));
}

/**
 * Shows a view, and queries its root if that was not done before.
 * This slot is called when the user clicks one of the buttons.
 * @param	nView	The view (@see View)
 */
void ClassTreeDlg::slotViewChanged(int nView)
{
	qCDebug(lcClassTree) << "view" << nView;
	m_pStack->setCurrentIndex(nView);
	showTitle();
	if (nView == Parents)
		m_pParentsWidget->queryRoot();
	else
		m_pChildrenWidget->queryRoot();
}
