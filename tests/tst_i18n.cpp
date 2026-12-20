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


#include <QDialog>
#include <QFile>
#include <QJsonObject>
#include <QMenuBar>
#include <QPointer>
#include <QTemporaryDir>
#include <QtTest>
#include <KConfig>
#include <KConfigGroup>
#include <kconfig_version.h>
#include <KLocalizedString>

#include "app/kscope.h"
#include "frontends/classquery.h"
#include "query/querypage.h"
#include "ui_openprojectlayout.h"

#ifndef KSCOPE_SOURCE_DIR
#error "KSCOPE_SOURCE_DIR must be defined by the build"
#endif
#ifndef KSCOPE_LOCALE_DIR
#error "KSCOPE_LOCALE_DIR must be defined by the build"
#endif

namespace {

/**
 * Undoes the C escapes of a gettext string.
 * @param	sText	The text between the quotes of a msgid/msgstr line
 * @return	The unescaped text
 */
QString unescape(const QString& sText)
{
	QString sResult;

	for (int i = 0; i < sText.size(); i++) {
		if (sText[i] == QLatin1Char('\\') && i + 1 < sText.size()) {
			const char16_t c = sText[++i].unicode();
			sResult += (c == u'n') ? u'\n' : (c == u't') ? u'\t' : c;
		}
		else {
			sResult += sText[i];
		}
	}

	return sResult;
}

/**
 * Looks up the translation of a message in po/<language>/kscope2.po.
 * Only single-line, not fuzzy entries without a context are used, so the test
 * never depends on the exact catalogue layout.
 * @param	sLang	The language directory under po/
 * @param	sMsgId	The English message
 * @return	The translation, or an empty string if there is none
 */
QString catalogueTranslation(const QString& sLang, const QString& sMsgId)
{
	QFile file(QStringLiteral(KSCOPE_SOURCE_DIR "/po/") + sLang +
		QStringLiteral("/kscope2.po"));
	if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
		qWarning() << "cannot read" << file.fileName();
		return QString();
	}

	const QStringList slLines = QString::fromUtf8(file.readAll()).split(
		QLatin1Char('\n'));
	bool bFuzzy = false;
	bool bContext = false;

	for (int i = 0; i < slLines.size(); i++) {
		const QString& sLine = slLines[i];
		if (sLine.isEmpty()) {
			bFuzzy = bContext = false;
		}
		else if (sLine.startsWith(QLatin1String("#,"))) {
			bFuzzy = sLine.contains(QLatin1String("fuzzy"));
		}
		else if (sLine.startsWith(QLatin1String("msgctxt "))) {
			bContext = true;
		}
		else if (sLine.startsWith(QLatin1String("msgid \"")) && !bFuzzy &&
			!bContext && i + 1 < slLines.size() &&
			unescape(sLine.mid(7).chopped(1)) == sMsgId &&
			slLines[i + 1].startsWith(QLatin1String("msgstr \""))) {
			return unescape(slLines[i + 1].mid(8).chopped(1));
		}
	}

	return QString();
}

/**
 * Returns the translation of a message, or skips the calling test.
 * @param	sMsgId	The English message
 */
#define EXPECTED(sVar, sLang, sMsgId) \
	const QString sVar = catalogueTranslation(QStringLiteral(sLang), \
		QStringLiteral(sMsgId)); \
	if (sVar.isEmpty()) \
		QSKIP("no translation for " sMsgId)

/**
 * A query page that shows its file name.
 */
class NamedPage : public QueryPage
{
public:
	using QueryPage::getFileName;
	using QueryPage::readProperties;
};

} // namespace

/**
 * Tests that the kscope2 catalogue reaches i18n(), the forms and the XMLGUI menus.
 */
class TestI18n : public QObject
{
	Q_OBJECT

private slots:
	void initTestCase();
	void domainCompiledIn();
	void catalogueAvailable();
	void sourceString();
	void formString();
	void xmlguiMenu();
	void classPageFileName();
	void russianCatalogue();
	void englishFallback();

private:
	/** Temporary $XDG_CONFIG_HOME. */
	QTemporaryDir m_dirConfig;

	/** Temporary $XDG_DATA_HOME. */
	QTemporaryDir m_dirData;

	/** Temporary $XDG_STATE_HOME. */
	QTemporaryDir m_dirState;

	/** Temporary $XDG_CACHE_HOME. */
	QTemporaryDir m_dirCache;

	/** Temporary $KDEHOME. */
	QTemporaryDir m_dirKdeHome;
};

/**
 * Isolates the user directories and selects Chinese with the catalogue that the
 * build compiled into <build>/locale.
 */
void TestI18n::initTestCase()
{
	QVERIFY(m_dirConfig.isValid());
	QVERIFY(m_dirData.isValid());
	QVERIFY(m_dirState.isValid());
	QVERIFY(m_dirCache.isValid());
	QVERIFY(m_dirKdeHome.isValid());
	qputenv("XDG_CONFIG_HOME", m_dirConfig.path().toLocal8Bit());
	qputenv("XDG_DATA_HOME", m_dirData.path().toLocal8Bit());
	qputenv("XDG_STATE_HOME", m_dirState.path().toLocal8Bit());
	qputenv("XDG_CACHE_HOME", m_dirCache.path().toLocal8Bit());
	qputenv("KDEHOME", m_dirKdeHome.path().toLocal8Bit());
	QCoreApplication::setApplicationName(QStringLiteral("kscope2"));

	// No first-run dialogues; the fake tools answer the Cscope check
	const QString sFixtures = QStringLiteral(KSCOPE_SOURCE_DIR "/tests/fixtures");
	KConfig conf(m_dirConfig.filePath(QStringLiteral("kscope2rc")),
		KConfig::SimpleConfig);
	KConfigGroup grp = conf.group(QStringLiteral("General"));
	grp.writeEntry("FirstTime", false);
	grp.writeEntry("ShowWelcomeDlg", false);
	grp = conf.group(QStringLiteral("Programs"));
	grp.writeEntry("CScope", sFixtures + QStringLiteral("/fake-cscope.sh"));
	grp.writeEntry("CTags", sFixtures + QStringLiteral("/fake-ctags.sh"));
	grp.writeEntry("Dot", sFixtures + QStringLiteral("/fake-dot.sh"));
#if KCONFIG_VERSION >= QT_VERSION_CHECK(6, 33, 0)
	QVERIFY(conf.syncNow());
#else
	QVERIFY(conf.sync());
#endif

	QVERIFY2(QFile::exists(QStringLiteral(KSCOPE_SOURCE_DIR "/po/zh_CN/kscope2.po")),
		"po/zh_CN/kscope2.po is missing");

	KLocalizedString::addDomainLocaleDir("kscope2",
		QStringLiteral(KSCOPE_LOCALE_DIR));
	KLocalizedString::setLanguages({QStringLiteral("zh_CN")});
	qDebug() << "locale dir" << KSCOPE_LOCALE_DIR << "languages"
		<< KLocalizedString::languages();
}

/**
 * The sources are compiled with the kscope2 translation domain.
 */
void TestI18n::domainCompiledIn()
{
	qDebug() << "TRANSLATION_DOMAIN" << TRANSLATION_DOMAIN;
	QCOMPARE(QByteArray(TRANSLATION_DOMAIN), QByteArray("kscope2"));
}

/**
 * The compiled Chinese catalogue is found.
 */
void TestI18n::catalogueAvailable()
{
	const QSet<QString> setLangs =
		KLocalizedString::availableDomainTranslations("kscope2");

	qDebug() << "available translations" << setLangs;
	QVERIFY(setLangs.contains(QStringLiteral("zh_CN")));
}

/**
 * i18n() in the sources is translated.
 */
void TestI18n::sourceString()
{
	EXPECTED(sExpected, "zh_CN", "Call Graph");

	qDebug() << "expected" << sExpected << "actual" << i18n("Call Graph");
	QCOMPARE(i18n("Call Graph"), sExpected);
}

/**
 * The Designer forms (tr2i18n) are translated.
 */
void TestI18n::formString()
{
	EXPECTED(sExpected, "zh_CN", "Open Project");
	QDialog dlg;
	Ui::OpenProjectLayout ui;

	ui.setupUi(&dlg);
	qDebug() << "expected" << sExpected << "actual" << dlg.windowTitle();
	QCOMPARE(dlg.windowTitle(), sExpected);
}

/**
 * The menus of kscopeui.rc are translated.
 */
void TestI18n::xmlguiMenu()
{
	EXPECTED(sExpected, "zh_CN", "&Project");
	QPointer<KScope> w = new KScope();
	QStringList slTexts;
	bool bFound = false;

	const auto listActions = w->menuBar()->actions();
	for (QAction* pAction : listActions) {
		slTexts << pAction->text();
		bFound = bFound || (pAction->text() == sExpected);
	}

	qDebug() << "expected" << sExpected << "menus" << slTexts;
	delete w;
	QVERIFY(bFound);
}

/**
 * The file name of a page with a class query is not translated. The Chinese caption
 * starts with the name of the class, and "History" is the name of history pages.
 */
void TestI18n::classPageFileName()
{
	QTemporaryDir dir;
	NamedPage page;

	QVERIFY(page.readProperties({
		{ QStringLiteral("type"), int(ClassQuery::Members) },
		{ QStringLiteral("text"), QStringLiteral("HistoryView") }
	}));
	QVERIFY(page.getCaption().startsWith(QLatin1String("HistoryView")));
	QCOMPARE(page.getFileName(dir.path()), QStringLiteral("Members_of_HistoryView1"));
}

/**
 * The Russian catalogue is found and used by i18n().
 */
void TestI18n::russianCatalogue()
{
	QVERIFY2(QFile::exists(QStringLiteral(KSCOPE_SOURCE_DIR "/po/ru/kscope2.po")),
		"po/ru/kscope2.po is missing");
	QVERIFY(KLocalizedString::availableDomainTranslations("kscope2")
		.contains(QStringLiteral("ru")));
	EXPECTED(sExpected, "ru", "Call Graph");

	KLocalizedString::setLanguages({QStringLiteral("ru")});
	const QString sActual = i18n("Call Graph");
	KLocalizedString::setLanguages({QStringLiteral("zh_CN")});
	qDebug() << "expected" << sExpected << "actual" << sActual;
	QCOMPARE(sActual, sExpected);
}

/**
 * With English selected the original strings are used.
 */
void TestI18n::englishFallback()
{
	KLocalizedString::setLanguages({QStringLiteral("en_US")});
	qDebug() << "actual" << i18n("Call Graph");
	QCOMPARE(i18n("Call Graph"), QStringLiteral("Call Graph"));
	KLocalizedString::clearLanguages();
}

QTEST_MAIN(TestI18n)

#include "tst_i18n.moc"
