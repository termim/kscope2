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

#include <KTextEditor/Document>
#include <KTextEditor/Editor>
#include "editor/editormanager.h"

Q_LOGGING_CATEGORY(lcEditorManager, "kscope.editor.manager", QtInfoMsg)

/**
 * Class constructor.
 * @param	pParent	The parent object
 */
EditorManager::EditorManager(QObject* pParent) : QObject(pParent)
{
}

/**
 * Class destructor.
 * The documents are children of the manager, and are deleted with it.
 */
EditorManager::~EditorManager()
{
}

/**
 * Creates a new document.
 * The document is parented to the manager, and gets the current
 * "warn when modified on disk" setting.
 * @return	A pointer to the new document, or nullptr on failure
 */
KTextEditor::Document* EditorManager::add()
{
	KTextEditor::Editor* pEditor;
	KTextEditor::Document* pDoc;

	// Get the editor implementation
	pEditor = KTextEditor::Editor::instance();
	if (!pEditor) {
		qCWarning(lcEditorManager) << "no KTextEditor implementation available";
		return nullptr;
	}

	// Create the document
	pDoc = pEditor->createDocument(this);
	if (!pDoc) {
		qCWarning(lcEditorManager) << "KTextEditor failed to create a document";
		return nullptr;
	}

	// Older versions of KTextEditor ignore the parent given to createDocument()
	if (pDoc->parent() != this) {
		qCDebug(lcEditorManager) << "document without parent, set to the manager";
		pDoc->setParent(this);
	}

	pDoc->setModifiedOnDiskWarning(warnModifiedOnDisk());
	m_listDocs.append(pDoc);
	qCDebug(lcEditorManager) << "document created; open documents:"
		<< m_listDocs.count();
	return pDoc;
}

/**
 * Deletes a document.
 * Deleting the document also deletes its views.
 * @param	pDoc	The document to remove
 */
void EditorManager::remove(KTextEditor::Document* pDoc)
{
	if (!pDoc)
		return;

	m_listDocs.removeAll(pDoc);
	delete pDoc;
	qCDebug(lcEditorManager) << "document removed; open documents:"
		<< m_listDocs.count();
}

/**
 * Applies the user preferences.
 * Determines if KTextEditor warns the user in case the currently edited
 * file is modified outside KScope. The setting is applied to every open
 * document.
 */
void EditorManager::applyPrefs()
{
	int nDocs = 0;

	for (const QPointer<KTextEditor::Document>& pDoc : std::as_const(m_listDocs)) {
		if (!pDoc)
			continue;

		pDoc->setModifiedOnDiskWarning(warnModifiedOnDisk());
		nDocs++;
	}

	qCDebug(lcEditorManager) << "modified-on-disk warning applied to"
		<< nDocs << "documents";
}

/**
 * Sets the "warn when modified on disk" flag for new and existing documents.
 * Existing documents are updated by applyPrefs().
 * @param	bWarn	true to warn the user, false otherwise
 */
void EditorManager::setWarnModifiedOnDisk(bool bWarn)
{
	warnModifiedOnDisk() = bWarn;
	qCDebug(lcEditorManager) << "warn modified on disk:" << bWarn;
}

/**
 * @return	true if documents warn when their file is modified on disk
 */
bool EditorManager::isWarnModifiedOnDisk()
{
	return warnModifiedOnDisk();
}

/**
 * Provides storage for the "warn when modified on disk" flag.
 * @return	A reference to the shared flag (default true)
 */
bool& EditorManager::warnModifiedOnDisk()
{
	static bool bWarn = true;
	return bWarn;
}
