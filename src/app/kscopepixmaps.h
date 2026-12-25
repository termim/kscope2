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

#ifndef KSCOPEPIXMAPS_H
#define KSCOPEPIXMAPS_H

#include <QIcon>
#include <QPixmap>
#include <QString>

#define GET_ICON(_icon) \
	Pixmaps().getIcon(KScopePixmaps::_icon)

/**
 * Handles all pixmaps and icons required by KScope.
 * Pixmaps are embedded: their pixels are given by static two-dimensional
 * arrays. Icons are KScope's own pictures (SVG files in the Qt resources under
 * :/kscope/pics/) or come from the icon theme (QIcon::fromTheme()). They are
 * drawn at the size and the scale of the screen at which they are shown.
 * Qt needs its SVG plugin to draw KScope's own pictures.
 * The application uses a single global instance of this class.
 * @author Elad Lahav
 */

class KScopePixmaps
{
public: 
	KScopePixmaps();
	~KScopePixmaps();

	/** Identifiers for embedded pixmaps. */
	enum PixName { SymFunc, SymVar, SymStruct, SymMacro, SymMember, SymEnum,
		SymEnumerator, SymTypedef, SymLabel, SymInclude, SymUnknown,
		PIX_ARRAY_SIZE };
		
	/** Identifiers for icons. */
	enum LoadPixName { TabUnlocked, TabLocked, Bookmarks, TabRW, TabRO, 
		TabSave, TabFileList, TabFileTree, TabList, ButtonSaveAs, ButtonZoomIn,
		ButtonZoomOut, ButtonRotate, ButtonPref, CalledTree,
		CallingTree, CallGraph, Filter, FilterClear, Find,
		PreviewShow, PreviewHide };
	
	void init();
	void release();
	const QPixmap& getPixmap(PixName name) const;
	QIcon getIcon(LoadPixName name) const;
	static QIcon getAppIcon();
	
private:
	/** An array of pointers to the embedded pixmaps (null before init()). */
	QPixmap** m_pPixArray = nullptr;

	static QIcon load(const QString& sName, int nSize);
	static void checkSvgPlugin();
};

extern KScopePixmaps& Pixmaps();

#endif
