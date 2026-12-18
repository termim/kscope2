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
   pass the values to static setters of the classes. They run at start-up.
2. When the user applies the preferences, `PreferencesDlg` writes them to `Config()` and
   emits `applyPref()`. `KScope::slotApplyPref()` runs the two functions again and updates
   the open views.
3. When the user changes a setting elsewhere, such as the sort order of the tag list, the
   view emits a signal and `KScope` stores the value.

This keeps the views and front-ends independent, and their tests need no configuration
file. `KScopeConfig::store()` writes the file when the main window is closed.

## Values

The values are read and written with the typed functions of KConfig; see
[Value rules](formats.md#value-rules). Two kinds of values are checked: a number that
stands for no option, such as `CtagSortOrder=17`, and a colour that cannot be used. Both
give the default and a warning.

`syncConfig()` in `src/config/configutil.h` writes a file to disk. It hides that the
function of KConfig for this has another name since version 6.33. `Project` uses it, too.

## Preferences dialogue

`PreferencesDlg` is a `QDialog` with a list of four pages: `PrefFrontend` (Programmes),
`PrefColor`, `PrefFont` and `PrefOpt` (Options).

- OK and Apply first check the paths of Ctags and Dot. If one is wrong, a message is shown
  and the dialogue stays open on the Programmes page. `KScope` checks Cscope after the
  dialogue was closed.
- Defaults asks for confirmation, loads the defaults into all pages and applies them at
  once.
- Guess on the Programmes page finds the tools with the `kscope_config` script. The page
  says so if the script cannot be started.

## Logging

| Category              | Messages                                                               |
|-----------------------|------------------------------------------------------------------------|
| `kscope.config`       | File opened, loaded, stored and copied; invalid values; write failures |
| `kscope.config.prefs` | Pages applied, failed path checks, defaults restored                   |

## Tests

| Test           | Source                       | Checks                                                                                                                     |
|----------------|------------------------------|----------------------------------------------------------------------------------------------------------------------------|
| `kscopeconfig` | `tests/tst_kscopeconfig.cpp` | Native values, files of KScope 1.6, defaults, recent projects, fonts, invalid numbers, copying the old file, window layout |
| `preferences`  | `tests/tst_preferences.cpp`  | Start page, Apply, path checks, colour and font lists, Defaults, options                                                   |

`tests/fixtures/kscoperc/` has four cases in the same layout as the
[project fixtures](project.md#tests): `cases/<case>.in` describes the settings,
`kde3/<case>/kscoperc` is the file that KScope 1.6.2 wrote for them, and `kde3/<case>.out`
the values that it read back. The last two cannot be generated again without KScope 1.6.2,
so do not change them. `native/<case>.out` replaces `kde3/<case>.out` for a case with odd
values, which KF6 KConfig reads in another way than KDE 3 did.

The tests use Qt's test paths and an empty `KDEHOME`, and never touch `~/.config` or
`~/.kde`.

## See also

- [File formats and tools](formats.md): all groups, keys and defaults
- [Main window](main-window.md#saved-state): the window layout
- [Forms and dialogs](forms.md): the forms of the pages
