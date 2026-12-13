/*
 * stack-probe: throwaway check of the Qt 6 + KTextEditor target stack.
 * See docs/port/adr-0001-target-stack.md and tools/stack-probe/README.md.
 *
 * Checks:
 *   1. KScope-style bare signals/slots/emit keywords compile and work (QT_NO_KEYWORDS
 *      must not be defined).
 *   2. A KTextEditor document opens a baseline sample file, the cursor moves to line 11,
 *      and a bookmark mark is added and read back (KF6 merged MarkInterface into
 *      Document).
 *   3. A KScope 1.6.2 cscope.proj is read with KConfig and with QSettings(IniFormat);
 *      KConfig must return the 1.6.2 values, QSettings differences are reported.
 *
 * Usage: stack-probe [--self-test] [--file PATH] [--config PATH]
 * Logging: QT_LOGGING_RULES="kscope.probe.debug=true" for step-by-step output.
 */

#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QMainWindow>
#include <QSettings>
#include <QTimer>
#include <QUrl>

#include <KConfig>
#include <KConfigGroup>
#include <KTextEditor/Document>
#include <KTextEditor/Editor>
#include <KTextEditor/View>

#include <cstdio>

Q_LOGGING_CATEGORY(lcProbe, "kscope.probe", QtInfoMsg)

#ifdef QT_NO_KEYWORDS
#error "QT_NO_KEYWORDS is defined: KScope's bare signals/slots/emit would not compile"
#endif

namespace {

int g_failures = 0;

void check(bool ok, const char *name, const QString &detail = QString())
{
	if (ok) {
		qCInfo(lcProbe) << "PASS" << name << detail;
		std::printf("PASS %s %s\n", name, qPrintable(detail));
		return;
	}
	++g_failures;
	qCCritical(lcProbe) << "FAIL" << name << detail;
	std::printf("FAIL %s %s\n", name, qPrintable(detail));
}

// Mirrors KScope's style: bare Qt keywords, as in src/frontend.h.
class KeywordProbe : public QObject
{
	Q_OBJECT

public:
	void fire(int n) { emit fired(n); }

	int m_nReceived = 0;

signals:
	void fired(int n);

public slots:
	void onFired(int n) { m_nReceived = n; }
};

void checkKeywords()
{
	qCDebug(lcProbe) << "checkKeywords: start";
	KeywordProbe probe;
	QObject::connect(&probe, &KeywordProbe::fired, &probe, &KeywordProbe::onFired);
	probe.fire(42);
	check(probe.m_nReceived == 42, "keywords",
		QStringLiteral("signals/slots/emit delivered %1").arg(probe.m_nReceived));
}

void checkEditor(QMainWindow &window, const QString &filePath)
{
	qCDebug(lcProbe) << "checkEditor: start, file" << filePath;
	KTextEditor::Editor *editor = KTextEditor::Editor::instance();
	check(editor != nullptr, "editor-instance");
	if (!editor)
		return;
	qCDebug(lcProbe) << "editor instance" << static_cast<void *>(editor);

	KTextEditor::Document *doc = editor->createDocument(&window);
	check(doc != nullptr, "create-document");
	if (!doc)
		return;

	const bool opened = doc->openUrl(QUrl::fromLocalFile(filePath));
	qCDebug(lcProbe) << "openUrl returned" << opened << "lines" << doc->lines();
	check(opened && doc->lines() >= 11, "open-file",
		QStringLiteral("%1 (%2 lines)").arg(filePath).arg(doc->lines()));
	if (!opened)
		return;

	KTextEditor::View *view = doc->createView(&window);
	window.setCentralWidget(view);
	check(view != nullptr, "create-view");

	// Line 11 of the sample is log_msg("processing", n); (S05); 0-based line 10.
	const int line = 10;
	view->setCursorPosition(KTextEditor::Cursor(line, 0));
	qCDebug(lcProbe) << "cursor now at" << view->cursorPosition().line();
	check(view->cursorPosition().line() == line, "cursor",
		QStringLiteral("line %1").arg(view->cursorPosition().line() + 1));
	check(doc->line(line).contains(QLatin1String("log_msg(\"processing\"")), "line-text",
		doc->line(line).trimmed());

	doc->addMark(line, KTextEditor::Document::Bookmark);
	const auto marks = doc->marks();
	const bool hasMark = marks.contains(line)
		&& (marks.value(line)->type & KTextEditor::Document::Bookmark);
	qCDebug(lcProbe) << "marks:" << marks.size();
	check(hasMark, "bookmark-mark", QStringLiteral("line %1").arg(line + 1));
}

struct Expected {
	const char *group;   // nullptr = default group
	const char *key;
	bool isList;
	QStringList value;
};

void checkConfig(const QString &configPath)
{
	qCDebug(lcProbe) << "checkConfig: start, file" << configPath;
	const QString root = QStringLiteral("/home/user/src/my project");
	const QList<Expected> expected = {
		{ nullptr, "Version", false, { QStringLiteral("2") } },
		{ "Project", "Name", false, { QStringLiteral("baseline") } },
		{ "Project", "RootPath", false, { root } },
		{ "Project", "CtagsCommand", false, { QString() } },
		{ "Project", "FileTypes", false, { QStringLiteral("*.c *.h") } },
		{ "Session", "OpenFiles", true,
			{ root + QStringLiteral("/src/main.c:11:0"),
			  QStringLiteral("/home/user/src/a,b.c:5:2") } },
		{ "Session", "QueryFiles", true,
			{ QStringLiteral("References_to_log_msg1"), QStringLiteral("History_1") } },
		{ "Session", "Bookmarks", true, { root + QStringLiteral("/src/main.c:10:0") } },
	};

	KConfig kconfig(configPath, KConfig::SimpleConfig);
	QSettings qsettings(configPath, QSettings::IniFormat);
	qCDebug(lcProbe) << "QSettings status" << qsettings.status();

	std::printf("\n%-14s %-13s %-40s %-40s %s\n", "group", "key", "KConfig", "QSettings",
		"same");
	for (const Expected &e : expected) {
		const QString group = e.group ? QString::fromLatin1(e.group) : QString();
		KConfigGroup kgroup = kconfig.group(group);
		const QStringList kvalue = e.isList
			? kgroup.readEntry(e.key, QStringList())
			: QStringList { kgroup.readEntry(e.key, QStringLiteral("<missing>")) };

		// QSettings exposes keys before the first [section] as top-level keys.
		const QString qkey = e.group
			? group + QLatin1Char('/') + QString::fromLatin1(e.key)
			: QString::fromLatin1(e.key);
		const QVariant qraw = qsettings.value(qkey,
			QStringLiteral("<missing>"));
		const QStringList qvalue = e.isList ? qraw.toStringList()
			: QStringList { qraw.toString() };

		const bool kOk = (kvalue == e.value);
		const bool same = (kvalue == qvalue);
		qCDebug(lcProbe) << group << e.key << "KConfig" << kvalue << "QSettings" << qvalue;
		if (!same)
			qCWarning(lcProbe) << "KConfig/QSettings differ for" << group << e.key
				<< kvalue << "vs" << qvalue;
		std::printf("%-14s %-13s %-40s %-40s %s\n",
			qPrintable(e.group ? group : QStringLiteral("<default>")), e.key,
			qPrintable(kvalue.join(QLatin1String(" | "))),
			qPrintable(qvalue.join(QLatin1String(" | "))), same ? "yes" : "NO");
		check(kOk, "kconfig-value",
			QStringLiteral("%1/%2 = %3").arg(e.group ? group : QStringLiteral("<default>"),
				QString::fromLatin1(e.key), kvalue.join(QLatin1String(" | "))));
	}
}

} // namespace

int main(int argc, char **argv)
{
	QApplication app(argc, argv);
	QCoreApplication::setApplicationName(QStringLiteral("stack-probe"));

	QCommandLineParser parser;
	parser.addHelpOption();
	QCommandLineOption selfTest(QStringLiteral("self-test"),
		QStringLiteral("Run all checks and exit (0 = pass, 1 = a check failed)."));
	QCommandLineOption fileOpt(QStringLiteral("file"),
		QStringLiteral("Source file to open (relative to the repository root)."),
		QStringLiteral("path"), QStringLiteral("tests/baseline/sample/src/main.c"));
	QCommandLineOption configOpt(QStringLiteral("config"),
		QStringLiteral("cscope.proj to read (relative to the repository root)."),
		QStringLiteral("path"), QStringLiteral("tools/stack-probe/fixtures/cscope.proj"));
	QCommandLineOption rootOpt(QStringLiteral("repo"),
		QStringLiteral("Repository root (default: current directory)."),
		QStringLiteral("path"), QDir::currentPath());
	parser.addOptions({ selfTest, fileOpt, configOpt, rootOpt });
	parser.process(app);

	const QDir repo(parser.value(rootOpt));
	const QString filePath = repo.absoluteFilePath(parser.value(fileOpt));
	const QString configPath = repo.absoluteFilePath(parser.value(configOpt));
	qCDebug(lcProbe) << "repo" << repo.absolutePath() << "file" << filePath
		<< "config" << configPath;

	if (!QFileInfo::exists(filePath) || !QFileInfo::exists(configPath)) {
		qCCritical(lcProbe) << "input missing:" << filePath << configPath;
		std::fprintf(stderr, "stack-probe: input file missing (use --repo)\n");
		return 2;
	}

	QMainWindow window;
	window.resize(900, 600);

	checkKeywords();
	checkEditor(window, filePath);
	checkConfig(configPath);

	std::printf("\n%s: %d check(s) failed\n", g_failures ? "FAIL" : "OK", g_failures);
	if (parser.isSet(selfTest)) {
		qCDebug(lcProbe) << "self-test finished, failures" << g_failures;
		return g_failures ? 1 : 0;
	}

	window.setWindowTitle(QStringLiteral("stack-probe"));
	window.show();
	return app.exec();
}

#include "main.moc"
