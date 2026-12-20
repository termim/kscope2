/*
 * tst_theme: Qt Test for the colour theme of the windows:
 * EditorTheme (reads the theme of KTextEditor and reports changes) and
 * AppTheme (palette, KDE colour scheme, colours of lists and call graphs).
 *
 * The themes are chosen through the real configuration page of KTextEditor.
 * KTextEditor stores them in kscope2rc; XDG_CONFIG_HOME is a temporary
 * directory. The test mode of QStandardPaths is not used, as KTextEditor
 * takes another file then.
 *
 * Copyright (C) 2026 Mikhail Terekhov
 */

#include <QApplication>
#include <QFile>
#include <QPalette>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>
#include <KConfig>
#include <KConfigGroup>
#include <KSharedConfig>
#include <KTextEditor/Editor>
#include <algorithm>
#include <memory>

#include "app/apptheme.h"
#include "app/listprefs.h"
#include "calltree/graphwidget.h"
#include "config/configutil.h"
#include "editor/editortheme.h"
#include "themepage.h"

namespace {

const char SCHEME_PROPERTY[] = "KDE_COLOR_SCHEME_PATH";

/** The smallest contrast of readable text. */
const double MIN_CONTRAST = 4.5;

/**
 * @return	A stored setting of the theme, read from the file
 */
QString storedEntry(const char* szKey)
{
	KConfig conf(qEnvironmentVariable("XDG_CONFIG_HOME") +
		QStringLiteral("/kscope2rc"), KConfig::SimpleConfig);
	return conf.group(QStringLiteral("KTextEditor Renderer")).readEntry(szKey,
		QString());
}

QString schemeFile()
{
	return qApp->property(SCHEME_PROPERTY).toString();
}

/**
 * @return	The colours of a dark theme that the user has chosen
 */
ThemeColors darkColors()
{
	ThemeColors colors;

	colors.sName = QStringLiteral("Test");
	colors.bAutomatic = false;
	colors.clrBack = QColor(0x10, 0x10, 0x10);
	colors.clrText = QColor(0xf0, 0xf0, 0xf0);
	colors.clrCurrentLine = QColor(0x20, 0x20, 0x20);
	colors.clrSelection = QColor(0x20, 0x40, 0x80);
	colors.clrSelectedText = QColor(0xff, 0xff, 0xff);
	colors.clrIconBorder = QColor(0x28, 0x28, 0x30);
	colors.clrLineNumbers = QColor(0x80, 0x80, 0x80);
	colors.clrSearch = QColor(0x50, 0x40, 0x00);
	colors.clrComment = QColor(0x90, 0xa0, 0x90);
	colors.clrLink = QColor(0x60, 0xc0, 0xff);
	colors.clrLinkVisited = QColor(0xc0, 0x90, 0xff);
	return colors;
}

} // namespace

class TestTheme : public QObject
{
	Q_OBJECT

private slots:
	void initTestCase();
	void storedTheme();
	void themeChanged();
	void backToAutomatic();
	void desktopRestored();
	void paletteRoles();
	void schemeContents();
	void schemeFiles();
	void readableCorrections();
	void allThemesReadable();

private:
	/** XDG_CONFIG_HOME: kscope2rc. */
	QTemporaryDir m_dirConfig;
};

/**
 * Stores a theme before KTextEditor reads its configuration.
 */
void TestTheme::initTestCase()
{
	QVERIFY(m_dirConfig.isValid());
	qputenv("XDG_CONFIG_HOME", m_dirConfig.path().toLocal8Bit());
	QCoreApplication::setApplicationName(QStringLiteral("kscope2"));

	KConfig conf(m_dirConfig.filePath(QStringLiteral("kscope2rc")),
		KConfig::SimpleConfig);
	KConfigGroup grp = conf.group(QStringLiteral("KTextEditor Renderer"));
	grp.writeEntry("Auto Color Theme Selection", false);
	grp.writeEntry("Color Theme", "Breeze Dark");
	QVERIFY(syncConfig(&conf));
}

/**
 * The theme of the last session is used at the start. This must be the first
 * test.
 */
void TestTheme::storedTheme()
{
	const EditorTheme theme;

	QCOMPARE(theme.colors().sName, QStringLiteral("Breeze Dark"));
	QVERIFY(!theme.colors().bAutomatic);
	QVERIFY(theme.colors().clrBack.lightness() <
		theme.colors().clrText.lightness());
}

/**
 * A new theme is reported once and stored. The same theme again is not
 * reported, although the editor says that its configuration has changed.
 */
void TestTheme::themeChanged()
{
	EditorTheme theme;
	QSignalSpy spy(&theme, &EditorTheme::changed);

	QVERIFY(chooseTheme(QStringLiteral("Dracula")));
	QCOMPARE(spy.size(), 1);
	QCOMPARE(theme.colors().sName, QStringLiteral("Dracula"));
	QVERIFY(!theme.colors().bAutomatic);
	QCOMPARE(storedEntry("Color Theme"), QStringLiteral("Dracula"));
	QCOMPARE(storedEntry("Auto Color Theme Selection"),
		QStringLiteral("false"));

	// Choosing it again may change nothing at all, so ask the editor to report
	QSignalSpy spyConfig(KTextEditor::Editor::instance(),
		&KTextEditor::Editor::configChanged);
	QApplication::setPalette(QPalette(Qt::darkGray));
	QTRY_VERIFY(!spyConfig.isEmpty());
	QCOMPARE(spy.size(), 1);
	QVERIFY(!theme.refresh());
	QApplication::setPalette(QPalette());
}

/**
 * With automatic selection the colours of the desktop return. The editor first
 * selects a theme for the dark palette, and another one when the palette of the
 * desktop is back.
 */
void TestTheme::backToAutomatic()
{
	const QColor clrDesktop = QApplication::palette().color(QPalette::Base);
	EditorTheme theme;
	AppTheme app;

	QVERIFY(chooseTheme(QStringLiteral("Dracula")));
	app.apply(theme.colors());
	QVERIFY(!schemeFile().isEmpty());
	QCOMPARE(QApplication::palette().color(QPalette::Base),
		theme.colors().clrBack);
	QVERIFY(clrDesktop != theme.colors().clrBack);

	QVERIFY(chooseTheme(QString()));
	QVERIFY(theme.colors().bAutomatic);
	app.apply(theme.colors());
	QVERIFY(schemeFile().isEmpty());
	QCOMPARE(QApplication::palette().color(QPalette::Base), clrDesktop);

	// The desktop of the offscreen platform is light
	QVERIFY(clrDesktop.lightness() > 128);
	theme.refresh();
	QVERIFY(theme.colors().bAutomatic);
	QVERIFY2(theme.colors().clrBack.lightness() > 128,
		qPrintable(theme.colors().sName));

	// The colours of the desktop stay
	app.apply(theme.colors());
	QVERIFY(schemeFile().isEmpty());
	QCOMPARE(QApplication::palette().color(QPalette::Base), clrDesktop);
}

/**
 * The colours of the desktop return with the object, which the next main window
 * relies on.
 */
void TestTheme::desktopRestored()
{
	const QPalette palDesktop = QApplication::palette();
	QString sFile;

	{
		AppTheme app;
		app.apply(darkColors());
		sFile = schemeFile();
		QVERIFY(QFile::exists(sFile));
		QCOMPARE(QApplication::palette().color(QPalette::Base),
			darkColors().clrBack);
	}
	QVERIFY(!qApp->property(SCHEME_PROPERTY).isValid());
	QVERIFY(!QFile::exists(sFile));
	QCOMPARE(QApplication::palette(), palDesktop);
}

/**
 * Each role of the palette has the right colour of the theme.
 */
void TestTheme::paletteRoles()
{
	const ThemeColors colors = darkColors();
	const QPalette pal = AppTheme::palette(colors);

	for (QPalette::ColorGroup group : {QPalette::Active, QPalette::Inactive,
		QPalette::Disabled}) {
		QCOMPARE(pal.color(group, QPalette::Base), colors.clrBack);
		QCOMPARE(pal.color(group, QPalette::Window), colors.clrIconBorder);
		QCOMPARE(pal.color(group, QPalette::Button), colors.clrIconBorder);
		QCOMPARE(pal.color(group, QPalette::ToolTipBase), colors.clrIconBorder);
		QCOMPARE(pal.color(group, QPalette::ToolTipText), colors.clrText);
		QCOMPARE(pal.color(group, QPalette::AlternateBase),
			colors.clrCurrentLine);
		QCOMPARE(pal.color(group, QPalette::Highlight), colors.clrSelection);
		QCOMPARE(pal.color(group, QPalette::Accent), colors.clrSelection);
		QCOMPARE(pal.color(group, QPalette::HighlightedText),
			colors.clrSelectedText);
		QCOMPARE(pal.color(group, QPalette::PlaceholderText),
			colors.clrComment);
		QCOMPARE(pal.color(group, QPalette::Link), colors.clrLink);
		QCOMPARE(pal.color(group, QPalette::LinkVisited),
			colors.clrLinkVisited);

		const QColor& clrText = group == QPalette::Disabled ?
			colors.clrLineNumbers : colors.clrText;
		QCOMPARE(pal.color(group, QPalette::Text), clrText);
		QCOMPARE(pal.color(group, QPalette::WindowText), clrText);
		QCOMPARE(pal.color(group, QPalette::ButtonText), clrText);
	}

	const QFont font(QStringLiteral("Serif"), 17);
	const ListPrefs list = AppTheme::listPrefs(colors, font);
	QCOMPARE(list.clrFore, colors.clrText);
	QCOMPARE(list.clrBack, colors.clrBack);
	QCOMPARE(list.font, font);

	const GraphPrefs graph = AppTheme::graphPrefs(colors, font);
	QCOMPARE(graph.clrBack, colors.clrBack);
	QCOMPARE(graph.clrNode, colors.clrIconBorder);
	QCOMPARE(graph.clrMultiCall, colors.clrSearch);
	QCOMPARE(graph.clrText, colors.clrText);
	QCOMPARE(graph.clrLine, colors.clrText);
	QCOMPARE(graph.font, font);
}

/**
 * The colour scheme has the colours of the palette.
 */
void TestTheme::schemeContents()
{
	const ThemeColors colors = darkColors();
	AppTheme app;
	app.apply(colors);

	const KConfig conf(schemeFile(), KConfig::SimpleConfig);
	const auto entry = [&conf](const char* szGroup, const char* szKey) {
		return conf.group(QLatin1String(szGroup)).readEntry(szKey, QColor());
	};
	for (const char* szGroup : {"Colors:Window", "Colors:Button",
		"Colors:Header", "Colors:Tooltip", "Colors:Complementary"}) {
		QCOMPARE(entry(szGroup, "BackgroundNormal"), colors.clrIconBorder);
		QCOMPARE(entry(szGroup, "ForegroundNormal"), colors.clrText);
	}
	QCOMPARE(entry("Colors:View", "BackgroundNormal"), colors.clrBack);
	QCOMPARE(entry("Colors:View", "BackgroundAlternate"),
		colors.clrCurrentLine);
	QCOMPARE(entry("Colors:View", "ForegroundNormal"), colors.clrText);
	QCOMPARE(entry("Colors:View", "ForegroundInactive"), colors.clrComment);
	QCOMPARE(entry("Colors:View", "DecorationFocus"), colors.clrSelection);
	QCOMPARE(entry("Colors:View", "DecorationHover"), colors.clrSelection);
	QCOMPARE(entry("Colors:Selection", "BackgroundNormal"),
		colors.clrSelection);
	QCOMPARE(entry("Colors:Selection", "ForegroundNormal"),
		colors.clrSelectedText);
}

/**
 * A theme whose colours were edited keeps its name. Its new colours must not be
 * hidden by the old scheme, which KConfig keeps while somebody uses it.
 */
void TestTheme::schemeFiles()
{
	ThemeColors colors = darkColors();
	AppTheme app;
	const auto windowColour = [](const KSharedConfig::Ptr& pConf) {
		return pConf->group(QStringLiteral("Colors:Window")).readEntry(
			"BackgroundNormal", QColor());
	};

	app.apply(colors);
	const QString sFirst = schemeFile();
	const KSharedConfig::Ptr pFirst = KSharedConfig::openConfig(sFirst);
	QCOMPARE(windowColour(pFirst), colors.clrIconBorder);

	colors.clrIconBorder = QColor(0x30, 0x20, 0x20);
	app.apply(colors);
	const QString sSecond = schemeFile();
	QVERIFY(sSecond != sFirst);
	QCOMPARE(windowColour(KSharedConfig::openConfig(sSecond)),
		colors.clrIconBorder);
	QVERIFY(!QFile::exists(sFirst));
	QVERIFY(QFile::exists(sSecond));
}

/**
 * Colours on which text cannot be read are corrected.
 */
void TestTheme::readableCorrections()
{
	QVERIFY(qAbs(AppTheme::contrast(Qt::black, Qt::white) - 21.0) < 0.01);
	QVERIFY(qAbs(AppTheme::contrast(Qt::red, Qt::red) - 1.0) < 0.01);

	ThemeColors colors = darkColors();
	colors.clrSelectedText = colors.clrSelection;
	colors.clrSearch = QColor(0xff, 0xff, 0x00);
	colors.clrIconBorder = colors.clrText;
	const QPalette pal = AppTheme::palette(colors);
	const GraphPrefs graph = AppTheme::graphPrefs(colors, QFont());

	QCOMPARE(pal.color(QPalette::HighlightedText), colors.clrText);
	for (const QColor& clr : {pal.color(QPalette::Window), graph.clrNode,
		graph.clrMultiCall}) {
		QVERIFY2(AppTheme::contrast(colors.clrText, clr) >= MIN_CONTRAST,
			qPrintable(clr.name()));
	}

	// Not more than needed: the colour can still be recognised
	QVERIFY(graph.clrMultiCall != colors.clrBack);
	QVERIFY(graph.clrMultiCall.blue() < graph.clrMultiCall.red());

	// A theme without contrast gets its background
	colors.clrText = colors.clrBack;
	colors.clrIconBorder = QColor(0x18, 0x18, 0x18);
	QCOMPARE(AppTheme::graphPrefs(colors, QFont()).clrNode, colors.clrBack);
}

/**
 * Text can be read with all themes of the installed KTextEditor.
 */
void TestTheme::allThemesReadable()
{
	QStringList slNames;
	{
		const std::unique_ptr<KTextEditor::ConfigPage> pPage = themePage();
		QVERIFY(pPage);
		const QComboBox* pBox = themeBox(pPage.get());
		for (int i = 1; i < pBox->count(); i++) {
			const QString sName = pBox->itemData(i).toString();
			if (!sName.isEmpty()) // The separator
				slNames << sName;
		}
	}
	qInfo() << "themes:" << slNames;
	QVERIFY(slNames.size() > 1);

	EditorTheme theme;
	for (const QString& sName : std::as_const(slNames)) {
		QVERIFY2(chooseTheme(sName), qPrintable(sName));
		const ThemeColors& colors = theme.colors();
		QCOMPARE(colors.sName, sName);

		const double dText = AppTheme::contrast(colors.clrText, colors.clrBack);
		if (dText < MIN_CONTRAST) {
			qInfo() << "little contrast in the theme itself:" << sName << dText;
			continue;
		}

		const QPalette pal = AppTheme::palette(colors);
		const GraphPrefs graph = AppTheme::graphPrefs(colors, QFont());
		for (const QColor& clr : {pal.color(QPalette::Window), graph.clrNode,
			graph.clrMultiCall}) {
			QVERIFY2(AppTheme::contrast(colors.clrText, clr) >= MIN_CONTRAST,
				qPrintable(sName + QLatin1Char(' ') + clr.name()));
		}

		// The best of text and background, where neither reaches the limit
		const double dSelected = AppTheme::contrast(
			pal.color(QPalette::HighlightedText), colors.clrSelection);
		const double dBest = std::max(
			AppTheme::contrast(colors.clrText, colors.clrSelection),
			AppTheme::contrast(colors.clrBack, colors.clrSelection));
		QVERIFY2(dSelected >= std::min(MIN_CONTRAST, dBest),
			qPrintable(QStringLiteral("%1: selection %2").arg(sName,
				QString::number(dSelected))));
	}
}

QTEST_MAIN(TestTheme)
#include "tst_theme.moc"
