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

- The pages are looked up as `kscope2/handbook/index.md` in the
  [data directories](front-ends.md#data-files). If they are missing, a message lists the
  directories.
- They are not installed in `share/doc`, as Debian forbids that a program needs files
  there. The link `share/doc/kscope2/manual` leads to them. It is not named `handbook`:
  the packages of 2.0.0 have a directory of that name, and neither rpm nor dpkg replaces a
  directory by a link.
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
| `share/kscope2/handbook/`                              | `doc/en/*.md`, `doc/en/*.png`                                 |
| `share/doc/kscope2/manual`                             | A link to `share/kscope2/handbook`                            |
| `share/doc/kscope2/{AUTHORS,LICENSE,LICENSE.FDL}`      | The files of the same name; `LICENSE.FDL` is for the handbook |
| `share/man/man1/kscope2.1`                             | `doc/man/kscope2.1`                                           |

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

`packaging/` has the files from which the distributions build their packages. The CI and
the releases use the same files.

| System             | Files                           | Made for a release                          |
|--------------------|---------------------------------|---------------------------------------------|
| Debian 13          | `packaging/debian/`             | `kscope2_<version>-1~deb13_amd64.deb`       |
| Ubuntu 26.04       | `packaging/debian/`             | `kscope2_<version>-1~ubuntu26.04_amd64.deb` |
| Fedora 45          | `packaging/fedora/kscope2.spec` | `kscope2-<version>-0.fc45.x86_64.rpm`       |
| openSUSE Leap 16.0 | `packaging/opensuse/`           | `kscope2-<version>-bp160.0.x86_64.rpm`      |
| ROSA 13            | `packaging/rosa/kscope2.spec`   | `kscope2-<version>-0-rosa13.x86_64.rpm`     |

A package is meant for the version of the distribution in its name. Another version can
have other versions of the libraries, and the package may then not install.

- **Release.** The files have the plain release that a distribution wants: `2.1.0-1`, on
  Leap `0`, which the Open Build Service replaces. `tools/ci/build.sh` changes it in its
  own copy, so that a package of the same version from the distribution itself is newer
  than ours. The names of the downloads on GitHub have `.` instead of `~`, as GitHub can
  rename files with special characters.
- **Source rpms.** A release has one for each rpm system, named like the package with
  `src` instead of `x86_64`. It has the spec with the changed release, and the sources.
  See [Building from a source rpm](#building-from-a-source-rpm).
- **Dependencies.** The files declare all that is needed to build and test, and the CI
  installs only that. The libraries that the program needs are found by
  `dpkg-shlibdeps` and `rpmbuild`. cscope and the SVG plugin of Qt are required. The
  linked library `Qt6::Svg` does not bring the plugin on every system, so the files name
  its package: `qt6-svg-plugins` on Debian and Ubuntu, `qt6-qtsvg` on Fedora, `libQt6Svg6`
  on Leap. On ROSA, the package of the library has it.
- **Recommended packages** are ctags, Graphviz, make and the Breeze icons. On openSUSE,
  zypper installs them only with `--recommends`.
- **ctags on Leap.** The package recommends `universal-ctags` or `ctags`. These two cannot
  be installed together, and other packages, such as `gdb`, bring in `ctags`. It serves
  the tag lists, but the queries about classes need `universal-ctags`: remove `ctags` and
  install `universal-ctags` instead.
- **cscope on ROSA** is in the repository `contrib`. The package `rosa-repos-contrib`
  adds it.
- **Tests.** Every package runs the tests while it is built, one at a time, except those
  with the label `tools`, which compare the output of exact versions of the tools. The
  macros of Fedora and Leap switch the tests off, so their specs switch them on again. On
  Debian, `rules` gives the tests a home directory, as a builder may have none.
- **Documents.** The packages compress the manual page. The rpm files have the licences in
  `share/licenses/kscope2` and add `ChangeLog` and `NEWS`; on Leap, the documents and the
  link `manual` are in `share/doc/packages/kscope2`. In the deb files, `copyright`
  replaces the licences.
- **Linters.** `rpmlint` or `lintian` checks each package in the CI, and an error fails
  the build. Two findings on Leap are accepted, each with its reason: one in
  `packaging/opensuse/kscope2-rpmlintrc`, and one in `tools/ci/build.sh`, as it concerns
  only our own builds.
- The packages are not signed.

Remove a test package `kscope` 2.0.0, from before the program was named KScope2, before
you install `kscope2`: both have the same desktop entry and metainfo file. Such a package
was never released, so `kscope2` does not declare that it replaces one.

### Building from a source rpm

Install the build dependencies first:

| System        | Command                                                                                                |
|---------------|--------------------------------------------------------------------------------------------------------|
| Fedora        | `sudo dnf builddep <file>.src.rpm`                                                                     |
| ROSA          | The same, after `sudo dnf install rosa-repos-contrib "dnf-command(builddep)"`                          |
| openSUSE Leap | `sudo zypper install` with the names that `rpm -qp --requires <file>.src.rpm` prints, except `rpmlib(` |

Then build the package as a normal user. It also runs the tests:

```sh
rpmbuild --rebuild <file>.src.rpm
```

- The source archive in it has the same name as that of the release, but another checksum:
  `build.sh` packs the sources itself, without the hidden files at the top.
- `kscope2.changes` and `kscope2-rpmlintrc` for openSUSE are not in the source rpm, as the
  spec does not name them. They are in `packaging/opensuse/`.

### Sending the files to a distribution

The repository of each distribution gets a copy. Change the files here first, so that the
CI tests them, and then copy them:

| Distribution   | What to copy                       | To change in the copy                                            |
|----------------|------------------------------------|------------------------------------------------------------------|
| Fedora         | `packaging/fedora/kscope2.spec`    | `%changelog`: the release and its date                           |
| openSUSE       | All files in `packaging/opensuse/` | Nothing; new entries in `kscope2.changes` come first             |
| ROSA           | `packaging/rosa/kscope2.spec`      | Nothing; it belongs in `contrib`, as cscope is there             |
| Debian, Ubuntu | `packaging/debian/` as `debian/`   | `changelog`: the distribution, and the bug number of the request |

The specs take the sources from `kscope2-<version>.tar.gz` of the release on GitHub.
`packaging/debian/watch` finds the archive that GitHub makes from the tag instead. It has
the same files, but its checksum can differ from the one in
`kscope2-<version>.tar.gz.sha256`.

## Continuous integration

`.github/workflows/ci.yml` runs on GitHub for every push to a branch and every pull
request. Each of the five systems has one job. It checks out the sources on the runner of
GitHub and mounts them into a container with the image of the distribution, which builds
the package and runs its tests. A second, fresh container then installs the package with
its dependencies, checks it and removes it again, without waiting for the other systems.
If the image cannot be downloaded, the job tries again, up to five times. The steps are
scripts in `tools/ci/`:

| Script             | What it does                                                                                                   |
|--------------------|----------------------------------------------------------------------------------------------------------------|
| `install-deps.sh`  | Installs the tools for packaging and the build dependencies declared in `packaging/`                           |
| `build.sh`         | Builds the package, and the source rpm, from a source archive and runs the linter; a skipped test is a failure |
| `check-package.sh` | Installs a package, checks it, starts the program, removes the package                                         |
| `run-local.sh`     | Runs all of this in Docker, for the images given or all five                                                   |
| `common.sh`        | Functions of the other scripts: the system, downloads with a time limit                                        |

Run `tools/ci/run-local.sh` before a push to find failures early. The results are in
`build/ci/<image>/`. `KSCOPE_CI_JOBS` limits the number of compilers, and
`KSCOPE_CI_DOCKER_ARGS` passes further arguments to `docker run`. The compilers of Fedora
and ROSA optimise while linking and need more memory; with too many of them at once, the
computer runs out of it:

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
3. Set the version in the packaging files:
   - `Version:` in the three specs, and a new first entry in the `%changelog` for Fedora
   - `Release:` back to `1` in the specs for Fedora and ROSA, if it was higher
   - `packaging/opensuse/kscope2.changes`: a new first entry with the line
     `- Update to version <version>`
   - `packaging/debian/changelog`: a new first entry. `UNRELEASED` stands for an open
     date; write `unstable` instead for the release. The revision starts at `-1` again
4. Run `tools/i18n/messages.sh extract merge`, as the catalogues name the version.
5. Build and run all tests. `tools/release/release.py check v<version>` also checks that
   no date is open.
6. Commit, push the branch, and wait until the CI passes.
7. Create the tag `v<version>`, such as `v2.0.0`, on this commit, and push the tag.

`.github/workflows/release.yml` then checks the version in all files again, runs the CI,
and publishes the release on GitHub: the sources as `kscope2-<version>.tar.gz`, the five
packages and the three source rpms. Each of these files has a checksum file with the same
name and `.sha256` at the end. The text of the release is the section of `ChangeLog`, as
`tools/release/release.py notes <version>` prints it. If a step fails, nothing is
published.

To check a download, put its checksum file into the same directory:

```sh
sha256sum --check <file>.sha256
```

## Tests

| Test             | What it checks                                                                                                                 |
|------------------|--------------------------------------------------------------------------------------------------------------------------------|
| `i18n-catalog`   | `tools/i18n/messages.sh check`: the template is current, every catalogue compiles                                              |
| `i18n-tools`     | Translation tools: `init`, `stats`, desktop entry and metainfo                                                                 |
| `i18n`           | The Chinese catalogue is used by code, forms and menus; the Russian one is found                                               |
| `desktop-file`   | `desktop-file-validate` prints nothing                                                                                         |
| `appstream`      | `appstreamcli validate --no-net` passes                                                                                        |
| `handbook-links` | Links, anchors and pictures of the handbook                                                                                    |
| `readme-links`   | Links and screenshots of `README.md`                                                                                           |
| `names`          | `check-names.py`: no old name of the program in the messages, the handbook, the manual page, `README.md` and the desktop files |
| `man-page`       | `check-man.sh`: groff formats the manual page without messages, and its options are those of the program                       |
| `install-layout` | The installed files are those listed above                                                                                     |
| `release`        | `release.py`; the version is the same in all files, and so is the date, except in `packaging/`                                 |

All tests run with `LANGUAGE=en_US`, so that an installed catalogue does not translate the
strings that they compare.

## See also

- [Building and testing](building.md): build, options, version number
- [Main window](main-window.md): start-up and the Help menu
- [Forms and dialogs](forms.md): strings of the forms
