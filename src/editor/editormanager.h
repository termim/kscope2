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

#ifndef EDITORMANAGER_H
#define EDITORMANAGER_H

#include <QList>
#include <QLoggingCategory>
#include <QObject>
#include <QPointer>

namespace KTextEditor { class Document; }

Q_DECLARE_LOGGING_CATEGORY(lcEditorManager)

/**
 * Creates text editor documents, used to open source files.
 * Documents come from the KTextEditor 6 editor singleton. The manager keeps
 * track of the documents it created, so that settings can be applied to all
 * of them.
 * @author Elad Lahav
 */
class EditorManager : public QObject
{
	Q_OBJECT

public:
	explicit EditorManager(QObject* pParent = nullptr);
	~EditorManager() override;

	KTextEditor::Document* add();
	void remove(KTextEditor::Document*);
	void applyPrefs();

	static void setWarnModifiedOnDisk(bool bWarn);
	static bool isWarnModifiedOnDisk();

private:
	/** Documents created by add() and not yet removed. */
	QList<QPointer<KTextEditor::Document>> m_listDocs;

	static bool& warnModifiedOnDisk();
};

#endif
