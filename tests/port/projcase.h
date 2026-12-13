/*
 * projcase.h - test cases and dumps of KScope project files (cscope.proj).
 *
 * The same formats are implemented for KDE 3 by tests/port/kde3/kde3projtool.cpp,
 * so that files and dumps can be compared between KScope 1.6.2 and the port.
 *
 * Case file (tests/port/fixtures/project/cases/<case>.in, UTF-8): one
 * "key=value" per line; blank lines and lines starting with '#' are ignored.
 * Values are escaped: \\ backslash, \n newline, \t tab, \s space. Keys:
 *   version=<uint>          Version in the group without a name (default 2)
 *   name=<string>           Project/Name (no line: no Name key)
 *   options=yes|no          write all options with the project's writer
 *   opt.<field>=<value>     ProjectBase::Options field; bools true/false;
 *                           opt.slFileTypes[] repeated; opt.sCtagsCmd may be
 *                           @DEF_CTAGS_COMMAND. Unset fields keep the "Fast"
 *                           profile defaults with an empty ctags command.
 *   session=yes|no          write the session with the project's writer
 *   sess.OpenFiles[], sess.Bookmarks[] (path:line:col), sess.QueryFiles[],
 *   sess.CallTreeFiles[], sess.sLastFile, sess.sMakeCmd, sess.sMakeRoot
 *   raw.<Group>/<Key>=<string>  plain string entry, written last
 * options=yes and session=yes need version 2 and a name.
 *
 * Dump (output of reading a project directory): "open=error" alone, or
 * "open=ok" followed by the name, the raw FileTypes string, every option and
 * every session value in a fixed order; lists as "<name>.count=N" plus N
 * "<name>[]=" lines; values escaped as above (\s only at the start or end).
 */

#ifndef PROJCASE_H
#define PROJCASE_H

#include <QList>
#include <QPair>
#include <QString>
#include <QStringList>
#include "projectbase.h"

struct ProjCase
{
	uint nVersion = 2;
	bool bHasName = false;
	QString sName;
	bool bOptions = false;
	ProjectBase::Options opt;
	bool bSession = false;
	QStringList slOpenFiles;
	QStringList slBookmarks;
	QString sLastFile;
	QStringList slQueryFiles;
	QStringList slCallTreeFiles;
	QString sMakeCmd;
	QString sMakeRoot;
	/** ("Group/Key", value) pairs */
	QList<QPair<QString, QString>> raw;
};

QString escapeValue(const QString& s);
QString unescapeValue(const QString& s);
bool parseCase(const QString& sPath, ProjCase& c, QString* pError);
bool writeCase(const ProjCase& c, const QString& sDir, QString* pError);
QString dumpProject(const QString& sDir);

#endif
