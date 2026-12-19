# Configuration

KScope keeps its global settings in `kscoperc`. `KScopeConfig`
(`src/config/kscopeconfig.h`) reads and writes the file, and `Config()` returns the one
object of the program. The groups and keys are described in
[File formats and tools](formats.md#3-kscoperc-the-global-settings).

## File location

The file is `~/.config/kscoperc` (`QStandardPaths::GenericConfigLocation`). KScope 1.6
used `$KDEHOME/share/config/kscoperc`, where `KDEHOME` is `~/.kde` by default. If only the
old file exists, it is copied once, on the first start, with the message
`migrated settings from ...`. The old file is never changed, so that KScope 1.6 can still
be used beside the new version.

`KScopeConfig::setFilePath()` selects another file, for tests. Nothing is copied to it.

## Settings flow

Only `KScope`, `KScopeActions`, `main.cpp` and the preferences read `Config()`. The other
classes get their settings from `KScope`:

1. `KScope::applyBackendSettings()` and `KScope::applyViewSettings()` read `Config()` and
   pass the values to static setters of the classes. They run at start-up; there
   `KScope::checkTools()` checks the saved program paths first.
2. When the user applies the preferences, `PreferencesDlg` writes them to `Config()` and
   emits `applyPref()`. `KScope::applyPref()` runs the two functions again, with the check
   that the dialogue has just made (`PreferencesDlg::toolResults()`), and updates the open
   views.
3. When the user changes a setting elsewhere, such as the sort order of the tag list, the
   view emits a signal and `KScope` stores the value.

This keeps the views and front-ends independent, and their tests need no configuration
file. `KScopeConfig::store()` writes the file when the main window is closed.

## Values

The values are read and written with the typed functions of KConfig; see
[Value rules](formats.md#value-rules). A number that stands for no option, such as
`CtagSortOrder=17`, gives the default and a warning.

KScope has no colours of its own: all windows use the
[theme of the editor](editor.md#colour-theme). The group `Colors` of older files is
neither read nor written. The groups `KTextEditor *` belong to the editor, which stores
its settings and the theme in the same file.

`syncConfig()` in `src/config/configutil.h` writes a file to disk. It hides that the
function of KConfig for this has another name since version 6.33. `Project` uses it, too.

## Preferences dialogue

`PreferencesDlg` is a `QDialog` with a list of three pages: `PrefFrontend` (Programmes),
`PrefFont` and `PrefOpt` (Options).

- OK and Apply first check Cscope, Ctags and Dot with `PrefFrontend::verifyTools()`
  ([checks](front-ends.md#checks-of-the-tools)). A typed path is checked as it is: if it
  fails, it stays in its field, even when `PATH` has a program that passes (Guess takes
  that one). An empty field is looked up by the names of the tool, and the program found
  goes into it. If a tool fails, nothing is applied and the dialogue stays open on the
  Programmes page. No message box: the text area shows
  the error of each failed tool in red, and its label a red cross
  (`:/kscope/pics/tool_failed.png`) with the tooltip "Not found" or "Could not be
  verified". Editing a field removes its mark and its red line; a check that passes
  removes its mark.
- `showToolFailures()` shows the same marks before the dialogue opens, for the
  [start-up check](main-window.md#checks-of-the-tools). It shows the outcome of that
  check (`BaseTool::Result`, through `PrefFrontend::showResults()`) without checking the
  programs again, and changes no field.
- Defaults asks for confirmation, loads the defaults into all pages and applies them at
  once.
- Guess on the Programmes page checks each tool: the path in its field first, then its
  candidate names in `PATH`. A program that passes goes into the field. The text area
  shows each step of the checks.
- The checks of the dialogue change neither the configuration nor the tools in use:
  Cancel after Guess leaves both as they were.

## Logging

| Category              | Messages                                                               |
|-----------------------|------------------------------------------------------------------------|
| `kscope.config`       | File opened, loaded, stored and copied; invalid values; write failures |
| `kscope.config.prefs` | Pages applied, checks of the tools, replaced paths, defaults restored  |

## Tests

| Test           | Source                       | Checks                                                                                                                                        |
|----------------|------------------------------|-----------------------------------------------------------------------------------------------------------------------------------------------|
| `kscopeconfig` | `tests/tst_kscopeconfig.cpp` | Native values, files of KScope 1.6, unchanged colours, defaults, recent projects, fonts, invalid numbers, copying the old file, window layout |
| `preferences`  | `tests/tst_preferences.cpp`  | Start page, Apply, checks of the tools and their marks, Guess, font list, Defaults, options                                                   |

`tests/fixtures/kscoperc/` has four cases in the same layout as the [project
fixtures](project.md#tests): `cases/<case>.in` describes the settings,
`kde3/<case>/kscoperc` is the file that KScope 1.6.2 wrote for them, and `kde3/<case>.out`
the values that it read back. The last two cannot be generated again without KScope 1.6.2,
so do not change them. Their colours are skipped. `native/<case>.out` replaces
`kde3/<case>.out` for a case with odd values, which KF6 KConfig reads in another way than
KDE 3 did.

The tests use Qt's test paths and an empty `KDEHOME`, and never touch `~/.config` or
`~/.kde`.

## See also

- [File formats and tools](formats.md): all groups, keys and defaults
- [Main window](main-window.md#saved-state): the window layout
- [Forms and dialogs](forms.md): the forms of the pages
