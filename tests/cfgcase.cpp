/*
 * cfgcase.cpp - test cases and dumps of the KScope configuration file
 * (kscoperc), see cfgcase.h.
 *
 * Copyright (C) 2026 Mikhail Terekhov
 */

#include <QColor>
#include <QFile>
#include <QFont>
#include <QTextStream>
#include <KConfig>
#include <KConfigGroup>
#include "cfgcase.h"
#include "config/configutil.h"
#include "config/kscopeconfig.h"

namespace
{

/** Colour keys, in KScopeConfig::ColorElement order. */
const char* const s_aszColors[] = {
	"FileListFore", "FileListBack", "TagListFore", "TagListBack",
	"QueryListFore", "QueryListBack", "GraphBack", "GraphNode", "GraphText",
	"GraphMultiCall"
};

/** Font keys, in KScopeConfig::FontElement order. */
const char* const s_aszFonts[] = { "FileList", "TagList", "QueryList", "Graph" };

/** Keys of the Options group, in the order of KScopeConfig::store(). */
const char* const s_aszOptions[] = {
	"CtagSortOrder", "ReadOnlyMode", "LoadLastProj", "AutoTagHl",
	"BriefQueryCaptions", "WarnModifiedOnDisk", "AutoSortFiles",
	"ExternalEditor", "SystemProfile", "EditorPopup", "GraphOrientation",
	"GraphMaxNodeDegree", "DefGraphView"
};

int findKey(const char* const* ppKeys, int nCount, const QString& sKey)
{
	for (int i = 0; i < nCount; i++) {
		if (sKey == QLatin1String(ppKeys[i]))
			return i;
	}
	return -1;
}

bool setOption(KScopeConfig& conf, const QString& sKey, const QString& sVal)
{
	bool b = (sVal == QLatin1String("1"));

	if (sKey == QLatin1String("CtagSortOrder"))
		conf.setCtagSortOrder(KScopeConfig::CtagSort(sVal.toUInt()));
	else if (sKey == QLatin1String("ReadOnlyMode"))
		conf.setReadOnlyMode(b);
	else if (sKey == QLatin1String("LoadLastProj"))
		conf.setLoadLastProj(b);
	else if (sKey == QLatin1String("AutoTagHl"))
		conf.setAutoTagHl(b);
	else if (sKey == QLatin1String("BriefQueryCaptions"))
		conf.setUseBriefQueryCaptions(b);
	else if (sKey == QLatin1String("WarnModifiedOnDisk"))
		conf.setWarnModifiedOnDisk(b);
	else if (sKey == QLatin1String("AutoSortFiles"))
		conf.setAutoSortFiles(b);
	else if (sKey == QLatin1String("ExternalEditor"))
		conf.setExtEditor(sVal);
	else if (sKey == QLatin1String("SystemProfile"))
		conf.setSysProfile(KScopeConfig::SysProfile(sVal.toUInt()));
	else if (sKey == QLatin1String("EditorPopup"))
		conf.setEditorPopup(KScopeConfig::EditorPopup(sVal.toUInt()));
	else if (sKey == QLatin1String("GraphOrientation"))
		conf.setGraphOrientation(sVal);
	else if (sKey == QLatin1String("GraphMaxNodeDegree"))
		conf.setGraphMaxNodeDegree(sVal.toInt());
	else if (sKey == QLatin1String("DefGraphView"))
		conf.setDefGraphView(sVal.toInt());
	else
		return false;

	return true;
}

QString flag(bool b)
{
	return b ? QStringLiteral("1") : QStringLiteral("0");
}

QString optionValue(const KScopeConfig& conf, const QString& sKey)
{
	if (sKey == QLatin1String("CtagSortOrder"))
		return QString::number(uint(conf.getCtagSortOrder()));
	if (sKey == QLatin1String("ReadOnlyMode"))
		return flag(conf.getReadOnlyMode());
	if (sKey == QLatin1String("LoadLastProj"))
		return flag(conf.getLoadLastProj());
	if (sKey == QLatin1String("AutoTagHl"))
		return flag(conf.getAutoTagHl());
	if (sKey == QLatin1String("BriefQueryCaptions"))
		return flag(conf.getUseBriefQueryCaptions());
	if (sKey == QLatin1String("WarnModifiedOnDisk"))
		return flag(conf.getWarnModifiedOnDisk());
	if (sKey == QLatin1String("AutoSortFiles"))
		return flag(conf.getAutoSortFiles());
	if (sKey == QLatin1String("ExternalEditor"))
		return CfgCase::escapeValue(conf.getExtEditor());
	if (sKey == QLatin1String("SystemProfile"))
		return QString::number(uint(conf.getSysProfile()));
	if (sKey == QLatin1String("EditorPopup"))
		return QString::number(uint(conf.getEditorPopup()));
	if (sKey == QLatin1String("GraphOrientation"))
		return CfgCase::escapeValue(conf.getGraphOrientation());
	if (sKey == QLatin1String("GraphMaxNodeDegree"))
		return QString::number(conf.getGraphMaxNodeDegree());
	if (sKey == QLatin1String("DefGraphView"))
		return QString::number(conf.getDefGraphView());
	return QString();
}

QString colorValue(const QColor& clr)
{
	if (!clr.isValid())
		return QStringLiteral("invalid");
	return clr.name(QColor::HexRgb);
}

} // namespace

namespace CfgCase
{

/**
 * Escapes a value for a case or dump line: backslash, newline, tab, and
 * leading/trailing spaces (as \s).
 */
QString escapeValue(const QString& s)
{
	QString r;
	int n = s.length();
	int nLead = 0, nTrail = 0;

	while (nLead < n && s[nLead] == QLatin1Char(' '))
		nLead++;
	while (nTrail < n - nLead && s[n - 1 - nTrail] == QLatin1Char(' '))
		nTrail++;

	for (int i = 0; i < n; i++) {
		QChar c = s[i];
		if (c == QLatin1Char('\\'))
			r += QLatin1String("\\\\");
		else if (c == QLatin1Char('\n'))
			r += QLatin1String("\\n");
		else if (c == QLatin1Char('\t'))
			r += QLatin1String("\\t");
		else if (c == QLatin1Char(' ') && (i < nLead || i >= n - nTrail))
			r += QLatin1String("\\s");
		else
			r += c;
	}
	return r;
}

/**
 * Reverses escapeValue().
 */
QString unescapeValue(const QString& s)
{
	QString r;
	int n = s.length();

	for (int i = 0; i < n; i++) {
		if (s[i] != QLatin1Char('\\') || i + 1 >= n) {
			r += s[i];
			continue;
		}
		QChar c = s[++i];
		if (c == QLatin1Char('n'))
			r += QLatin1Char('\n');
		else if (c == QLatin1Char('t'))
			r += QLatin1Char('\t');
		else if (c == QLatin1Char('s'))
			r += QLatin1Char(' ');
		else
			r += c;
	}
	return r;
}

/**
 * Applies a case file to a configuration object through its public setters.
 * @param	sCaseFile	The case file
 * @param	conf		The configuration object
 * @param	slRaw		Receives the raw entries as "Group/Key=value"
 * @param	pError		Receives the error message, may be null
 * @return	true if successful, false for an unreadable file or a bad line
 */
bool apply(const QString& sCaseFile, KScopeConfig& conf, QStringList& slRaw,
	QString* pError)
{
	QFile file(sCaseFile);
	QStringList slRecent;
	QString sLine;

	if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
		if (pError)
			*pError = QStringLiteral("cannot read ") + sCaseFile;
		return false;
	}

	QTextStream str(&file);
	while (str.readLineInto(&sLine)) {
		if (sLine.trimmed().isEmpty() || sLine.startsWith(QLatin1Char('#')))
			continue;

		int nEq = sLine.indexOf(QLatin1Char('='));
		bool bOk = (nEq >= 0);
		QString sKey = sLine.left(nEq);
		QString sVal = unescapeValue(sLine.mid(nEq + 1));

		if (!bOk)
			;
		else if (sKey == QLatin1String("cscope"))
			conf.setCscopePath(sVal);
		else if (sKey == QLatin1String("ctags"))
			conf.setCtagsPath(sVal);
		else if (sKey == QLatin1String("dot"))
			conf.setDotPath(sVal);
		else if (sKey == QLatin1String("showtaglist"))
			conf.setShowTagList(sVal == QLatin1String("1"));
		else if (sKey == QLatin1String("editor")) {
			SPLIT_SIZES si;
			const QStringList sl = sVal.split(QLatin1Char(','),
				Qt::SkipEmptyParts);
			for (const QString& s : sl)
				si.append(s.toInt());
			conf.setEditorSizes(si);
		}
		else if (sKey == QLatin1String("recent[]"))
			slRecent.append(sVal);
		else if (sKey.startsWith(QLatin1String("color."))) {
			int i = findKey(s_aszColors, KScopeConfig::LAST_COLOR + 1,
				sKey.mid(6));
			bOk = (i >= 0);
			if (bOk)
				conf.setColor(KScopeConfig::ColorElement(i),
					QColor::fromString(sVal));
		}
		else if (sKey.startsWith(QLatin1String("font."))) {
			int i = findKey(s_aszFonts, KScopeConfig::LAST_FONT + 1,
				sKey.mid(5));
			QStringList sl = sVal.split(QLatin1Char('|'));
			bOk = (i >= 0 && sl.count() == 4);
			if (bOk) {
				QFont font(sl[0]);
				font.setPointSize(sl[1].toInt());
				font.setBold(sl[2] == QLatin1String("1"));
				font.setItalic(sl[3] == QLatin1String("1"));
				conf.setFont(KScopeConfig::FontElement(i), font);
			}
		}
		else if (sKey.startsWith(QLatin1String("opt.")))
			bOk = setOption(conf, sKey.mid(4), sVal);
		else if (sKey.startsWith(QLatin1String("raw.")))
			slRaw.append(sKey.mid(4) + QLatin1Char('=') + sVal);
		else
			bOk = false;

		if (!bOk) {
			if (pError)
				*pError = QStringLiteral("bad line: ") + sLine;
			return false;
		}
	}

	// addRecentProject() prepends: add the oldest first
	for (int i = slRecent.count() - 1; i >= 0; i--)
		conf.addRecentProject(slRecent[i]);

	return true;
}

/**
 * Writes raw entries ("Group/Key=value", from apply()) to a file.
 * @param	sFile	The configuration file
 * @param	slRaw	The entries
 * @param	pError	Receives the error message, may be null
 * @return	true if successful, false otherwise
 */
bool writeRaw(const QString& sFile, const QStringList& slRaw, QString* pError)
{
	if (slRaw.isEmpty())
		return true;

	KConfig conf(sFile, KConfig::SimpleConfig);
	for (const QString& sEntry : slRaw) {
		int nEq = sEntry.indexOf(QLatin1Char('='));
		QString sGK = sEntry.left(nEq);
		int nSlash = sGK.lastIndexOf(QLatin1Char('/'));
		KConfigGroup grp = conf.group(sGK.left(nSlash));
		grp.writeEntry(sGK.mid(nSlash + 1).toUtf8().constData(),
			sEntry.mid(nEq + 1));
	}

	if (!syncConfig(&conf)) {
		if (pError)
			*pError = QStringLiteral("cannot write ") + sFile;
		return false;
	}
	return true;
}

/**
 * Finds the expected dump of a case.
 * @param	sFixtures	The directory of the fixtures
 * @param	sCase		The name of the case
 * @return	native/<case>.out if it exists, kde3/<case>.out otherwise
 */
QString expectedPath(const QString& sFixtures, const QString& sCase)
{
	const QString sNative = sFixtures + QStringLiteral("/native/") + sCase +
		QStringLiteral(".out");
	
	if (QFile::exists(sNative))
		return sNative;
	
	return sFixtures + QStringLiteral("/kde3/") + sCase +
		QStringLiteral(".out");
}

/**
 * Dumps a loaded configuration in the format of the KDE 3 dumps.
 * @param	conf	The configuration object (loaded from sFile)
 * @param	sFile	The configuration file (to tell default fonts)
 * @return	The dump
 */
QString dump(KScopeConfig& conf, const QString& sFile)
{
	QString s;
	QStringList slSizes;
	KConfig file(sFile, KConfig::SimpleConfig);
	KConfigGroup grpFonts = file.group(QStringLiteral("Fonts"));
	int i;

	s += QStringLiteral("cscope=") + escapeValue(conf.getCscopePath()) + '\n';
	s += QStringLiteral("ctags=") + escapeValue(conf.getCtagsPath()) + '\n';
	s += QStringLiteral("dot=") + escapeValue(conf.getDotPath()) + '\n';
	s += QStringLiteral("showtaglist=") + flag(conf.getShowTagList()) + '\n';

	for (int n : conf.getEditorSizes())
		slSizes.append(QString::number(n));
	s += QStringLiteral("editor=") + slSizes.join(QLatin1Char(',')) + '\n';

	s += QStringLiteral("recent.count=") +
		QString::number(conf.getRecentProjects().count()) + '\n';
	for (const QString& sProj : conf.getRecentProjects())
		s += QStringLiteral("recent[]=") + escapeValue(sProj) + '\n';

	for (i = 0; i <= KScopeConfig::LAST_COLOR; i++) {
		s += QStringLiteral("color.") + QLatin1String(s_aszColors[i]) + '=' +
			colorValue(conf.getColor(KScopeConfig::ColorElement(i))) + '\n';
	}

	for (i = 0; i <= KScopeConfig::LAST_FONT; i++) {
		const QFont& font = conf.getFont(KScopeConfig::FontElement(i));
		s += QStringLiteral("font.") + QLatin1String(s_aszFonts[i]) + '=';
		if (!grpFonts.hasKey(s_aszFonts[i]))
			s += QStringLiteral("default\n");
		else
			s += escapeValue(font.family()) + '|' +
				QString::number(font.pointSize()) + '|' + flag(font.bold()) +
				'|' + flag(font.italic()) + '\n';
	}

	for (const char* pKey : s_aszOptions) {
		s += QStringLiteral("opt.") + QLatin1String(pKey) + '=' +
			optionValue(conf, QLatin1String(pKey)) + '\n';
	}

	s += QStringLiteral("firsttime=") + flag(conf.isFirstTime()) + '\n';
	s += QStringLiteral("showwelcomedlg=") + flag(conf.showWelcomeDlg()) + '\n';
	return s;
}

} // namespace CfgCase
