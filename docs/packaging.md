# Translations and packaging

## Translations

KScope2 uses gettext catalogues through KI18n.

| Path                          | What it is                                                             |
|-------------------------------|------------------------------------------------------------------------|
| `po/kscope2.pot`              | The template with all strings                                          |
| `po/<lang>/kscope2.po`        | The catalogue of a language: `zh_CN`, `ru`                             |
| `tools/i18n/messages.sh`      | Extracts the strings; creates, merges, checks and counts catalogues    |
| `tools/i18n/extract_ui_rc.py` | Used by `messages.sh` for the strings of `.ui` files and `kscopeui.rc` |
| `tools/i18n/desktop_i18n.py`  | Used by `messages.sh` for the desktop entry and the metainfo           |

[Translations](translations.md) describes how to add and update a language.
`ki18n_install(po)` builds and installs every catalogue. `VERBOSE=1` makes `messages.sh`
print each command.

- Strings in the code use `i18n()`, those in forms `tr2i18n()`. `src/CMakeLists.txt`
  defines the catalogue name with `TRANSLATION_DOMAIN`, so the tests use it, too.

## Handbook

The handbook is a set of Markdown pages with screenshots in `doc/en/`; `index.md` is the
contents page. Help > KScope2 Handbook (F1) shows it in `HandbookDlg`
(`src/app/handbookdlg.h`), so KDE's help centre is not needed.

- The pages are looked up as `doc/kscope2/handbook/index.md` in the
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
centres would take KScope2 for another program. `org.kde` is not used, as KScope2 is not a
KDE project. The developer id in the metainfo file, `net.sourceforge.kscope`, stands for
the original author.

The component name is `kscope2`: it names `kscope2rc`, `kscope2staterc`, the catalogue
and the XMLGUI directory. The program, the package and the icon have this name, too. It is
not `kscope`, as packages of KScope 1.6 still have that name, and files such as
`bin/kscope`. No file is shared with them, so both programs can be installed.
Names that only developers see, such as the classes, `kscopeui.rc` and the log categories
`kscope.*`, stay as they were.

The metainfo file has no screenshots, because they need public addresses.

## Installed files

`cmake --install build --prefix <prefix>` installs exactly these files:

| File                                                   | Source                                                        |
|--------------------------------------------------------|---------------------------------------------------------------|
| `bin/kscope2`                                          | The program                                                   |
| `share/applications/io.github.termim.kscope2.desktop`  | `src/io.github.termim.kscope2.desktop`                        |
| `share/metainfo/io.github.termim.kscope2.metainfo.xml` | `src/io.github.termim.kscope2.metainfo.xml`                   |
| `share/icons/hicolor/scalable/apps/kscope2.svg`        | `src/images/sc-apps-kscope2.svg`                              |
| `share/locale/<lang>/LC_MESSAGES/kscope2.mo`           | `po/<lang>/kscope2.po`                                        |
| `share/doc/kscope2/handbook/`                          | `doc/en/*.md`, `doc/en/*.png`                                 |
| `share/doc/kscope2/{AUTHORS,LICENSE,LICENSE.FDL}`      | The files of the same name; `LICENSE.FDL` is for the handbook |

`kscopeui.rc` and KScope2's own pictures are embedded in the program and not installed.
The application icon is both embedded, for the windows, and installed, for the desktop
entry.

The icon rules of ECM also update the time stamp of the icon directory of the configured
prefix. If `--prefix` names another directory, this can print
`cmake -E touch: failed to update "/usr/share/icons/hicolor"`. The installation is
complete in spite of this message.

At run time KScope2 needs cscope and the SVG plugin of Qt, which draws KScope2's own
pictures. ctags is needed for the tag list, dot for call graphs and make for Project >
Make. Images are read by the image plugins of Qt, and further plugins add further formats.
Without a plugin, the files open in the editor. The other icons of menus and toolbars come
from the icon theme; without a theme such as Breeze, some buttons have no icon.

## Packages

`cpack`, run in the build directory, makes a package for the system that it runs on.
`cmake/Packaging.cmake` reads `/etc/os-release` and presets the kind of package and the
release suffix. On other systems nothing is preset: `cpack -G DEB` or `cpack -G RPM`
chooses.

| System             | Package                                    |
|--------------------|--------------------------------------------|
| Debian 13          | `kscope2_<version>-1deb13_amd64.deb`       |
| Ubuntu 26.04       | `kscope2_<version>-1ubuntu26.04_amd64.deb` |
| Fedora 45          | `kscope2-<version>-1.fc45.x86_64.rpm`      |
| openSUSE Leap 16.0 | `kscope2-<version>-1.lp160.x86_64.rpm`     |

A package is meant for the version of the distribution in its name. Another version can
have other versions of the libraries, and the package may then not install.

Remove a test package `kscope` 2.0.0, from before the program was named KScope2, before
you install `kscope2`: both have the same desktop entry and metainfo file. Such a package
was never released, so `kscope2` does not declare that it replaces one.

- The libraries that the program needs are found by `dpkg-shlibdeps` and `rpmbuild`.
  cscope and the SVG plugin of Qt are required. The linked library `Qt6::Svg` does not
  bring the plugin on every system, so `cmake/Packaging.cmake` names its package:
  `qt6-svg-plugins` on Debian and Ubuntu, `qt6-qtsvg` on Fedora, `libQt6Svg6` on Leap.
- Ctags, Graphviz, make and the Breeze icons are recommended. On openSUSE, zypper installs
  recommended packages only with `--recommends`.
- On Leap the package recommends `universal-ctags` or `ctags`. These two cannot be
  installed together, and other packages, such as `gdb`, bring in `ctags`. It serves the
  tag lists, but the queries about classes need `universal-ctags`: remove `ctags` and
  install `universal-ctags` instead.
- The deb has the file `LICENSE` a second time as `copyright`, where Debian expects it
  (`cmake/DebianCopyright.cmake`).
- The packages are not signed.

## Continuous integration

`.github/workflows/ci.yml` runs on GitHub for every push to a branch and every pull
request. For each of the four systems, one job builds, tests and packages KScope2 in the
image of the distribution. A second job installs the package in a fresh image, checks it
and removes it again. The steps are scripts in `tools/ci/`:

| Script             | What it does                                                                  |
|--------------------|-------------------------------------------------------------------------------|
| `install-deps.sh`  | Installs the packages for building and testing                                |
| `build.sh`         | Builds, tests and packages a copy of the sources; a skipped test is a failure |
| `check-package.sh` | Installs a package, checks it, starts the program, removes the package        |
| `run-local.sh`     | Runs all of this in Docker, for the images given or all four                  |
| `common.sh`        | Functions of the other scripts: the system, downloads with a time limit       |

Run `tools/ci/run-local.sh` before a push to find failures early. The results are in
`build/ci/<image>/`. `KSCOPE_CI_JOBS` limits the number of compilers, and
`KSCOPE_CI_DOCKER_ARGS` passes further arguments to `docker run`:

```sh
KSCOPE_CI_JOBS=3 KSCOPE_CI_DOCKER_ARGS="--memory 3g" tools/ci/run-local.sh debian:13
```

The tests run one at a time. If a test may be skipped on purpose, add it with the reason
to `KNOWN_SKIPS` in `build.sh`.

To support another version of a distribution, change the image in `ci.yml`, in
`run-local.sh` and in the tables above and in [Building and testing](building.md).

## Making a release

Pushing a version tag publishes the release at once, so do all other steps first:

1. Set the version in `project()` in `CMakeLists.txt`.
2. Write the version and the date into the first section of `ChangeLog`, the title of
   `NEWS`, and a new `<release>` in `src/io.github.termim.kscope2.metainfo.xml`. While
   the date is not known, `ChangeLog` and `NEWS` can have `(?)`.
3. Run `tools/i18n/messages.sh extract merge`, as the catalogues name the version.
4. Build and run all tests. `tools/release/release.py check v<version>` also checks that
   no date is open.
5. Commit, push the branch, and wait until the CI passes.
6. Create the tag `v<version>`, such as `v2.0.0`, on this commit, and push the tag.

`.github/workflows/release.yml` then checks the version in all files again, runs the CI,
and publishes the release on GitHub: the sources as `kscope2-<version>.tar.gz`, the four
packages, and `SHA256SUMS`. The text of the release is the section of `ChangeLog`, as
`tools/release/release.py notes <version>` prints it. If a step fails, nothing is
published.

## Tests

| Test             | What it checks                                                                                                |
|------------------|---------------------------------------------------------------------------------------------------------------|
| `i18n-catalog`   | `tools/i18n/messages.sh check`: the template is current, every catalogue compiles                             |
| `i18n-tools`     | Translation tools: `init`, `stats`, desktop entry and metainfo                                                |
| `i18n`           | The Chinese catalogue is used by code, forms and menus; the Russian one is found                              |
| `desktop-file`   | `desktop-file-validate` prints nothing                                                                        |
| `appstream`      | `appstreamcli validate --no-net` passes                                                                       |
| `handbook-links` | Links, anchors and pictures of the handbook                                                                   |
| `readme-links`   | Links and screenshots of `README.md`                                                                          |
| `names`          | `check-names.py`: no old name of the program in the messages, the handbook, `README.md` and the desktop files |
| `install-layout` | The installed files are those listed above                                                                    |
| `release`        | `release.py`; the version and date are the same in all files                                                  |

All tests run with `LANGUAGE=en_US`, so that an installed catalogue does not translate the
strings that they compare.

## See also

- [Building and testing](building.md): build, options, version number
- [Main window](main-window.md): start-up and the Help menu
- [Forms and dialogs](forms.md): strings of the forms
