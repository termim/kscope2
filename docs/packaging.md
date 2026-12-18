# Translations and packaging

## Translations

KScope uses gettext catalogues through KI18n.

| Path                          | What it is                                                             |
|-------------------------------|------------------------------------------------------------------------|
| `po/kscope.pot`               | The template with all strings                                          |
| `po/<lang>/kscope.po`         | The catalogue of a language; so far only `zh_CN`                       |
| `tools/i18n/messages.sh`      | Extracts the strings, merges and checks the catalogues                 |
| `tools/i18n/extract_ui_rc.py` | Used by `messages.sh` for the strings of `.ui` files and `kscopeui.rc` |

After changing a string, update the template and the catalogues, then translate:

```sh
tools/i18n/messages.sh extract merge
$EDITOR po/zh_CN/kscope.po                    # translate, remove the "fuzzy" flags
msgfmt --check --statistics -o /dev/null po/zh_CN/kscope.po
tools/i18n/messages.sh check
```

To add a language:

```sh
mkdir po/<lang>
msginit -i po/kscope.pot -l <lang> -o po/<lang>/kscope.po
```

`ki18n_install(po)` finds the new directory when CMake runs again. `VERBOSE=1` makes
`messages.sh` print each command.

- Strings in the code use `i18n()`, those in forms `tr2i18n()`. `src/CMakeLists.txt`
  defines the catalogue name with `TRANSLATION_DOMAIN`, so the tests use it, too.
- The Chinese catalogue has 353 translated, 31 fuzzy and 44 untranslated messages.
- To try a catalogue without installing it, use the build directory:
  `XDG_DATA_DIRS=build:/usr/share LANGUAGE=zh_CN build/src/kscope`

## Handbook

The handbook is a set of Markdown pages with screenshots in `doc/en/`; `index.md` is the
contents page. Help > KScope Handbook (F1) shows it in `HandbookDlg`
(`src/app/handbookdlg.h`), so KDE's help centre is not needed.

- The pages are looked up as `doc/kscope/handbook/index.md` in the
  [data directories](front-ends.md#data-files). If they are missing, a message lists the
  directories.
- `KScope` connects the standard Help action to the viewer right after `createGUI()`.
- The links of the Welcome message have addresses such as `help:/kscope/projects.html`.
  `WelcomeDlg::handbookPage()` finds the page for each, so that the translations of the
  message stay valid.
- Qt's Markdown viewer ignores anchors: a link to a section opens the top of its page.
- The screenshots show the Breeze style and the sample project in `tests/tooldata/sample`,
  without window frames.
- The viewer logs to the category `kscope.app.handbook`.

## Desktop entry and metainfo

The application id is `io.github.termim.kscope2`. It names the desktop entry and the
AppStream metainfo file in `src/`, and `main.cpp` sets it as the desktop file name, so
that Wayland compositors show the right icon. The id comes from the GitHub repository
`termim/kscope2`. It must not change after a release: pinned launchers and software
centres would take KScope for another program. `org.kde` is not used, as KScope is not a
KDE project. The developer id in the metainfo file, `net.sourceforge.kscope`, stands for
the original author.

The component name is `kscope`: it names `kscoperc`, `kscopestaterc`, the catalogue and
the XMLGUI directory.

The metainfo file has no screenshots, because they need public addresses.

## Installed files

`cmake --install build --prefix <prefix>` installs exactly these files:

| File                                                   | Source                                                           |
|--------------------------------------------------------|------------------------------------------------------------------|
| `bin/kscope`                                           | The program                                                      |
| `share/applications/io.github.termim.kscope2.desktop`  | `src/io.github.termim.kscope2.desktop`                           |
| `share/metainfo/io.github.termim.kscope2.metainfo.xml` | `src/io.github.termim.kscope2.metainfo.xml`                      |
| `share/icons/hicolor/{16x16,32x32}/apps/kscope.png`    | `src/images/16-apps-kscope.png`, `src/images/32-apps-kscope.png` |
| `share/kscope/kscope_config`                           | `src/kscope_config`                                              |
| `share/locale/<lang>/LC_MESSAGES/kscope.mo`            | `po/<lang>/kscope.po`                                            |
| `share/doc/kscope/handbook/`                           | `doc/en/*.md`, `doc/en/*.png`                                    |

`kscopeui.rc` and KScope's own pictures are embedded in the program and not installed. The
two icon files are both embedded, for the windows, and installed, for the desktop entry.

The icon rules of ECM also update the time stamp of the icon directory of the configured
prefix. If `--prefix` names another directory, this can print
`cmake -E touch: failed to update "/usr/share/icons/hicolor"`. The installation is
complete in spite of this message.

At run time KScope needs cscope. ctags is needed for the tag list, dot for call graphs and
make for Project > Make. Images are read by the image plugins of Qt: SVG files need the
SVG plugin, and further plugins add further formats. Without a plugin, the files open in
the editor.

## Tests

| Test             | What it checks                                                                    |
|------------------|-----------------------------------------------------------------------------------|
| `i18n-catalog`   | `tools/i18n/messages.sh check`: the template is current, every catalogue compiles |
| `i18n`           | The Chinese catalogue is used by code, forms and menus                            |
| `desktop-file`   | `desktop-file-validate` prints nothing                                            |
| `appstream`      | `appstreamcli validate --no-net` passes                                           |
| `handbook-links` | Links, anchors and pictures of the handbook                                       |
| `install-layout` | The installed files are those listed above                                        |

All tests run with `LANGUAGE=en_US`, so that an installed catalogue does not translate the
strings that they compare.

## See also

- [Building and testing](building.md): build, options, version number
- [Main window](main-window.md): start-up and the Help menu
- [Forms and dialogs](forms.md): strings of the forms
