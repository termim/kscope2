# Stack probe results

Recorded 2026-12-12 with `tools/stack-probe/run-probe.sh` on the development host
(Linux, x86_64). Input for [ADR-0001](../../docs/port/adr-0001-target-stack.md).

## Versions

| Component         | Version |
|-------------------|---------|
| Qt                | 6.12.1  |
| KF6 TextEditor    | 6.33.0  |
| KF6 Config        | 6.33.0  |
| ECM               | 6.33.0  |
| Configure + build | 5 s     |

## Self-test

All checks passed (`OK: 0 check(s) failed`, exit 0):

| Check                                               | Result                                                                    |
|-----------------------------------------------------|---------------------------------------------------------------------------|
| `keywords`                                          | Bare `signals:`/`slots:`/`emit` compile and deliver (no `QT_NO_KEYWORDS`) |
| `editor-instance`, `create-document`, `create-view` | `KTextEditor::Editor::instance()` works under `QT_QPA_PLATFORM=offscreen` |
| `open-file`                                         | `tests/baseline/sample/src/main.c` opened (38 lines)                      |
| `cursor`, `line-text`                               | Cursor at line 11, text `log_msg("processing", n);` (sample S05)          |
| `bookmark-mark`                                     | `Document::addMark(10, Bookmark)` read back via `Document::marks()`       |
| `kconfig-value`                                     | All 8 `cscope.proj` values read by KConfig as KScope 1.6.2 wrote them     |

## KConfig vs QSettings on a 1.6.2 `cscope.proj`

Fixture: [`fixtures/cscope.proj`](fixtures/cscope.proj), based on the example in
`docs/baseline/formats.md` §1.

| Group       | Key          | KConfig                                         | QSettings (IniFormat)                          | Same |
|-------------|--------------|-------------------------------------------------|------------------------------------------------|------|
| `<default>` | Version      | `2`                                             | `2` (top-level key)                            | yes  |
| Project     | Name         | `baseline`                                      | `baseline`                                     | yes  |
| Project     | RootPath     | `/home/user/src/my project`                     | `/home/user/src/my project`                    | yes  |
| Project     | CtagsCommand | empty                                           | empty                                          | yes  |
| Project     | FileTypes    | `*.c *.h`                                       | `*.c *.h`                                      | yes  |
| Session     | OpenFiles    | `…/main.c:11:0`, **`/home/user/src/a,b.c:5:2`** | `…/main.c:11:0`, **`/home/user/src/ab.c:5:2`** | NO   |
| Session     | QueryFiles   | `References_to_log_msg1`, `History_1`           | same                                           | yes  |
| Session     | Bookmarks    | `…/main.c:10:0`                                 | same                                           | yes  |

**Finding:** QSettings does not understand KConfig's `\,` escape inside string lists.
It drops the backslash *and* the comma, so `a\,b.c` becomes `ab.c`. Any 1.6.2 project
with a comma in an open-file or bookmark path would be read incorrectly. KF6 KConfig
reads it correctly.

Limits: the fixture is hand-written from `formats.md`. A real `cscope.proj` saved by the
1.6.2 reference build is still pending (see `docs/baseline/reference-build.md`), and
KDE 3's exact list escaping is an open question there. KF6 KConfig agreeing with the
`formats.md` description is strong but not final evidence.

## Libraries

Direct link dependencies (CMake): `Qt6::Widgets`, `KF6::TextEditor`, `KF6::ConfigCore`.

Libraries loaded at run time (`ldd`): **32 KF6** and **13 Qt 6** libraries.

```
KF6: Archive AuthCore BreezeIcons Codecs ColorScheme Completion ConfigCore ConfigGui
     ConfigWidgets CoreAddons Crash GlobalAccel GuiAddons I18n IconThemes IconWidgets
     ItemViews JobWidgets KIOCore KIOGui KIOWidgets Notifications Parts Service Solid
     SonnetCore SonnetUi SyntaxHighlighting TextEditor WidgetsAddons WindowSystem XmlGui
Qt6: Concurrent Core DBus Gui Multimedia Network PrintSupport Qml Svg TextToSpeech
     WaylandClient Widgets Xml
```

**Finding:** linking only `KF6::TextEditor` already loads every framework KScope could
use (Config, XmlGui, I18n, KIO, WidgetsAddons, Completion, IconThemes, ...). Using one of
these directly instead of a Qt replacement adds no package or runtime dependency.

## Build-system findings

- `find_package(KF6 REQUIRED COMPONENTS ...)` needs ECM's find modules:
  `list(APPEND CMAKE_MODULE_PATH ${ECM_MODULE_PATH})` after `find_package(ECM)`.
  Without it CMake fails with "By not providing FindKF6.cmake".
- ECM's `KDECompilerSettings` defines `QT_NO_KEYWORDS`
  (`/usr/share/ECM/kde-modules/KDECompilerSettings.cmake:214`). The probe does not
  include it and compiles KScope-style bare `signals`/`slots`/`emit`; including it would
  break every KScope header that uses them.
- `KTextEditor::Editor` has no `applicationName()`/`aboutData()` accessors in KF6; the
  KDE 3 Kate application-level API is gone.
- Qt logging may go to journald when stderr is not a terminal; set
  `QT_FORCE_STDERR_LOGGING=1` in scripts and tests.
