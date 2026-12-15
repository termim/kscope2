# Configuration & preferences → Qt 6

How the "Configuration & preferences" milestone moved the global settings of 1.6.2
(`KScopeConfig`, the `kscoperc` file) from KDE 3 `KConfig` to KF6 `KConfig`, and the
preferences dialogue from `KDialogBase` to `QDialog`. The file keeps its groups, keys
and values: 1.6.2 and the port read each other's `kscoperc` with the same meaning,
which KDE 3 itself confirms in the reference image.

## Scope

| File                                      | What it is                                                                      |
|-------------------------------------------|---------------------------------------------------------------------------------|
| `src/kde3config.h`, `src/kde3config.cpp`  | `Kde3Config` namespace: KDE 3 value rules on KF6 `KConfigGroup` (new)           |
| `src/kscopeconfig.h`, `.cpp`              | `KScopeConfig` and `Config()`: global settings on KF6 `KConfig`                 |
| `src/preferencesdlg.h`, `.cpp`            | `PreferencesDlg`: `QDialog` with a page list, Defaults/OK/Apply/Cancel          |
| `src/prefcolor.cpp`, `src/preffont.cpp`   | Colour and font pages (`QColorDialog`, `QFontDialog` since the Item views port) |
| `src/preffrontend.cpp`, `src/prefopt.cpp` | Programme paths page (with the `kscope_config` script) and options page         |

All seven sources are in `kscope_ported`: 55 of the 61 `src/*.cpp` files are ported. The
`project` module uses `kde3config.h` too: its former private helpers moved there
(`readKde3List()` → `Kde3Config::readList()`, and so on).

Out of scope: `kscope.cpp` (only its calls into this module changed, see
[Settings flow](#settings-flow); it compiles since the [Main window & actions
port](main-window.md)), `kscopepixmaps.cpp` and `openprojectdlg.cpp`.
`openprojectdlg.cpp` now compiles in the `kscope` target because `kscopeconfig.h` no
longer includes `kdockwidget.h`; it got an explicit `#include <QFileInfo>` that it used
to receive through that header.

## File location and migration

| Version | File                                                              |
|---------|-------------------------------------------------------------------|
| 1.6.2   | `$KDEHOME/share/config/kscoperc` (`KDEHOME` defaults to `~/.kde`) |
| Port    | `~/.config/kscoperc` (`QStandardPaths::GenericConfigLocation`)    |

The port opens the file with `KConfig(path, KConfig::SimpleConfig)` on first use. If
`~/.config/kscoperc` does not exist and the KDE 3 file does, the KDE 3 file is copied
once (info message `migrated settings from ...`). The KDE 3 file is never changed, so
1.6.2 keeps working beside the port. `KScopeConfig::setFilePath()` selects another file
(tests, `cfgtool`); an explicit path is never filled from the KDE 3 file.

## Value rules

`kscoperc` is read and written with the KDE 3 rules through the `Kde3Config` functions.
Lists, booleans and numbers follow the same rules as `cscope.proj`
([project-scanning.md](project-scanning.md#the-cscopeproj-contract)). Each rule below is
taken from the KDE 3 fixtures in `tests/port/fixtures/kscoperc/kde3/`:

| Value                  | Written                                        | Read                                                                                                | Fixture evidence                                      |
|------------------------|------------------------------------------------|-----------------------------------------------------------------------------------------------------|-------------------------------------------------------|
| Colour                 | `R,G,B` (`16,32,48`); `invalid` if invalid     | `#rrggbb` as a colour name; `R,G,B` with non-numbers as 0; missing, no comma or one comma → default | `oddvalues`: `#zzzzzz` and `300,0,0` → invalid colour |
| Font                   | Qt 3 10-field form `family,pt,-1,5,weight,...` | The 10-field form field by field (weight 75 → bold); any other value by Qt 6 `QFont::fromString()`  | `custom`: `TagList=Sans Serif,9,-1,5,75,0,0,0,0,0`    |
| Int list (`Editor`)    | `150,650`; empty list → `Editor=`              | Split as a string list; a non-number item → 0; empty → `200,800`                                    | `oddvalues`: `abc,300` → `0,300`                      |
| String list (`Recent`) | `,` and `\` escaped with `\`                   | KDE 3 list rules; a trailing `,` starts no empty item                                               | `oddvalues`: `a\,b,,c,` → `a,b`, `""`, `c`            |
| Bool                   | `true` / `false`                               | `true`, `on`, `yes` or a non-zero number                                                            | `oddvalues`: `ReadOnlyMode=yes` → true                |
| Int / unsigned         | Decimal                                        | Int: true words → 1; unsigned: a negative or unparsable value → default                             | `GraphMaxNodeDegree=on` → 1; `CtagSortOrder=-1` → 0   |

The Qt 6 weight scale differs from Qt 3; `writeFont()` maps it back (Light 25, Normal 50,
DemiBold 63, Bold 75, Black 87) so that 1.6.2 reads the same weight. Style hints above
the Qt 3 `AnyStyle` (5) are written as 5.

## KDE 3 compatibility tests

| Piece                                         | What it does                                                                                      |
|-----------------------------------------------|---------------------------------------------------------------------------------------------------|
| `tests/port/fixtures/kscoperc/cases/*.in`     | Four cases: `custom`, `defaults`, `empty-programs`, `oddvalues` (raw entries, odd values)         |
| `tests/port/kde3/kde3cfgtool.cpp`, `.sh`      | 1.6.2 `KScopeConfig` code on KDE 3 `KConfig`, built and run in the `kscope-reference:1.6.2` image |
| `tests/port/fixtures/kscoperc/kde3/`          | KDE 3 output: `<case>/kscoperc` (written by KDE 3) and `<case>.out` (KDE 3 read dump)             |
| `tests/port/cfgtool.cpp`, `cfgcase.cpp`       | The port's side: the same case and dump format through the port's `KScopeConfig`                  |
| `tests/port/kde3/check-kscoperc-roundtrip.sh` | CTest `kscoperc-kde3`: the port writes each case, KDE 3 reads it, dump must equal `<case>.out`    |

To regenerate the KDE 3 fixtures after a case change (needs Docker and the reference
image):

```sh
tests/port/kde3/generate-kscoperc-fixtures.sh   # exit 2: Docker or image missing
```

The port read all four KDE 3 files exactly as KDE 3 did, and KDE 3 read all four
port-written files exactly as its own. No difference had to be resolved.

## Workspace state

1.6.2 saved its dock layout with `KDockMainWindow::writeDockConfig()` in group
`Workspace`. Those keys describe KDE 3 dock widgets and cannot be used by Qt 6. The port
stores `QMainWindow::saveState()` base64-encoded under the new key `Workspace/Qt6State`
(`getWorkspaceState()`, `setWorkspaceState()`). The KDE 3 keys are neither read nor
removed, so 1.6.2 still finds its layout. A missing or invalid `Qt6State` gives an
empty state: `KScope` then keeps the default layout (warning
`ignoring invalid workspace state`).

## Preferences dialog

| 1.6.2 (KDE 3)                                                    | Port (Qt 6)                                                                                              |
|------------------------------------------------------------------|----------------------------------------------------------------------------------------------------------|
| `KDialogBase(IconList, ...)`                                     | `QDialog` with a `QListWidget` (page names, 32×32 icons) and a `QStackedWidget`                          |
| `addPage(name, header, icon)`                                    | Private `addPage()`: list item plus the page under a bold header label                                   |
| `Default \| Ok \| Apply \| Cancel` buttons                       | `QDialogButtonBox`: `RestoreDefaults \| Ok \| Apply \| Cancel`; OK is the default button                 |
| `enableButtonApply()`                                            | `button(QDialogButtonBox::Apply)->setEnabled()`                                                          |
| `showPage(nPage)`                                                | `setCurrentRow(nPage)`; `currentPage()` returns the `Page` shown                                         |
| `KMessageBox::error()` / `questionYesNo()`                       | `QMessageBox::critical()` / `QMessageBox::question()`, parented to the dialogue                          |
| `KIconLoader` icons `run`, `colors`, `fonts`, `package_settings` | `QIcon::fromTheme()`: `system-run`, `preferences-desktop-color`, `preferences-desktop-font`, `configure` |
| `SIGNAL`/`SLOT` connects                                         | Pointer-to-member connects                                                                               |

The flow is unchanged: OK and Apply check the Ctags and Dot paths first (Cscope is
checked by `KScope` after the dialogue closes); a bad path shows a message, selects the
Programmes page and keeps the dialogue open. Defaults asks first, then loads the
built-in defaults into every page and applies them at once, as Apply does (BL-150).
The colour and font lists are sorted by name, as 1.6.2's list views were.
The dialogue never writes the file; `KScope` stores it on exit.

## Settings flow

Only the `app` module (`KScope`, `main.cpp`, `kscopeactions.cpp`) and the `config`
module (`KScopeConfig`, the dialogue, the pages) read `Config()`. When the dialogue has
written `Config()`, it emits `applyPref()`; `KScope::slotApplyPref()` passes the new
values to the feature modules through their static setters (`.ai-factory/RULES.md`).

`kscope.cpp` uses this API:

- start-up: `Config().getWorkspaceState()`, then `restoreState()` if not empty (warning
  `cannot restore the saved window layout` on failure, category `kscope.app`);
- exit (`KScope::queryClose()`): `Config().setWorkspaceState(saveState())`, then
  `Config().store()`;
- both preferences connects: `connect(&dlg, &PreferencesDlg::applyPref, this,
  &KScope::slotApplyPref)`.

## Behaviour changes

| #  | Change                                                                                                                                       |
|----|----------------------------------------------------------------------------------------------------------------------------------------------|
| C1 | An out-of-range `CtagSortOrder`, `SystemProfile` or `EditorPopup` falls back to the default with a warning; 1.6.2 kept the meaningless value |
| C2 | If the `kscope_config` script cannot start, the Programmes page says so; 1.6.2 showed nothing and leaked the front-end                       |
| C3 | Defaults no longer adds a second set of rows to the colour and font pages (`load()` clears the list first)                                   |
| C4 | `store()` writes the file at once (`syncNow()`); 1.6.2 relied on `KApplication` writing it at exit                                           |
| C5 | The file is `~/.config/kscoperc`, filled once from the KDE 3 file ([migration](#file-location-and-migration))                                |
| C6 | The KDE 3 window layout is not migrated; the first start of the port uses the default layout ([workspace state](#workspace-state))           |
| C7 | Groups and keys may be in another order in the file; compatibility is at value level, checked by `kscoperc-kde3`                             |
| C8 | Default fonts are `QFontDatabase::systemFont(GeneralFont)` instead of `KGlobalSettings::generalFont()`                                       |
| C9 | Guess fills in plain paths; 1.6.2 put the debug prefixes of the `kscope_config` script in front of the Cscope and Ctags paths                |

## Hand-off to "Main window & actions"

Closed by the [Main window & actions port](main-window.md):

- **Object names.** The docks are named `QueryDock` and `FileViewDock`; the toolbar
  comes from `kscopeui.rc` (`mainToolBar`). `restoreState()` of `Workspace/Qt6State`
  works ([window state](main-window.md#window-state)).
- **KDE 3 window groups.** KF6 `setAutoSaveSettings()` uses the new group
  `[Qt6MainWindow]` in `kscoperc` and keeps the window size, position and state in
  `$XDG_STATE_HOME/kscopestaterc`. The KDE 3 `[MainWindow*]`, toolbar and `[Shortcuts]`
  groups of a migrated file are neither read nor removed, so the 1.6.2 defaults apply
  on the first start ([behaviour changes](main-window.md#behaviour-changes)).
- `main.cpp` and `kscopeactions.cpp` read `Config()`, as the `app` module may.
- First run: `isFirstTime()` and `showWelcomeDlg()` keep their 1.6.2 meaning; the check
  is manual ([start-up](main-window.md#start-up-and-command-line)).

## Logging

| Category              | Level   | Messages                                                                 |
|-----------------------|---------|--------------------------------------------------------------------------|
| `kscope.config`       | debug   | File opened, loaded, stored; workspace state size                        |
| `kscope.config`       | info    | Settings migrated from the KDE 3 file                                    |
| `kscope.config`       | warning | Copy for migration failed, file not written, invalid enum, invalid state |
| `kscope.config.prefs` | debug   | Dialogue opened, each page applied, preferences applied                  |
| `kscope.config.prefs` | info    | Path check failed, defaults restored                                     |
| `kscope.config.prefs` | warning | Invalid start page, `kscope_config` could not be started                 |
| `kscope.app`          | warning | Saved window layout cannot be restored (`kscope.cpp`)                    |

Enable the debug messages with `QT_LOGGING_RULES="kscope.config*.debug=true"`.

## Tests

| CTest test      | File                                          | What it covers                                                                                                                                                                                            |
|-----------------|-----------------------------------------------|-----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------|
| `kscopeconfig`  | `tests/port/tst_kscopeconfig.cpp`             | 12 functions: KDE 3 value helpers, reading the four KDE 3 fixtures, port round trip, defaults, recent list, fonts written only when changed, invalid enums, migration (3 cases), workspace state          |
| `preferences`   | `tests/port/tst_preferences.cpp`              | 7 functions: start page, Apply state, invalid Ctags and Dot paths keep the dialogue open, colour and font lists, Defaults (both when the default tools exist and when not), default options, options page |
| `kscoperc-kde3` | `tests/port/kde3/check-kscoperc-roundtrip.sh` | KDE 3 reads the port's files like its own; skipped without Docker or the reference image                                                                                                                  |

The tests never touch `~/.config` or `~/.kde`: Qt test-mode paths, temporary
directories and `KDEHOME` set to an empty temporary directory.

## See also

- [Project & scanning → Qt 6](project-scanning.md) — the same KDE 3 value rules for
  `cscope.proj`
- [Designer forms → Qt 6](designer-forms.md) — the page forms and `UrlRequester`
- [Building the Qt 6 port](building.md) — tests and the remaining `kscope` failures
- [formats.md §3](../baseline/formats.md#3-global-settings-kapp-config) — groups, keys and
  defaults of `kscoperc`
- [Main window & actions → Qt 6](main-window.md) — window state and the KDE 3 window
  groups
