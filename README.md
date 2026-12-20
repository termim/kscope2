# KScope2

KScope2 is a source-browsing and editing environment for C and C-style languages. It
combines the KDE text editor (Kate) component with Cscope, Ctags and Graphviz:

- Cscope queries: references, definitions, callers, called functions, text, patterns,
  files and including files
- Call trees and call graphs
- Members, parents and children of classes, and class hierarchies, in C++, Java, Python
  and other languages (needs Universal Ctags)
- Projects with a database that is kept up to date while you edit
- An editor with tag lists, bookmarks, a position history and symbol completion
- Make output with links to the errors

![The KScope2 main window with the tag list, an editor, the file list and the query window](doc/en/main_window.png)

The call graph of a function, laid out by Graphviz:

![A call graph in KScope2](doc/en/call_graph.png)

## Requirements

- To build: CMake 3.16, a C++17 compiler, Qt 6.6 (with Qt Svg), KDE Frameworks 6
  (TextEditor, Config, I18n, XmlGui, CoreAddons), Extra CMake Modules
- To run: the SVG plugin of Qt, cscope, ctags (Universal Ctags; Exuberant Ctags works
  without the queries about classes), dot (Graphviz), make

## Packages

The [releases page](https://github.com/termim/kscope2/releases) has packages for Debian
13, Ubuntu 26.04, Fedora 45 and openSUSE Leap 16.0. Each is meant for the version of the
distribution in its name.

## Build and install

    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build
    sudo cmake --install build

More in the file [INSTALL](INSTALL) and in [docs/building.md](docs/building.md).

## Getting started

Start `kscope2` and follow the Welcome message: check the paths of the tools, then create
a project with Project > New Project. The handbook is under Help > KScope2 Handbook; its
pages are also in [doc/en/index.md](doc/en/index.md).

You can also pass a project directory, a cscope.proj file, a cscope.out file or source
files on the command line.

## Coming from KScope 1.6

KScope2 can be installed beside KScope 1.6: its command, package, icon and settings file
have other names.

Projects open with their files and bookmarks, and the settings of KScope 1.6 for KDE 3
are copied on the first start. Saved queries, history pages and call trees are not
restored. The files [ChangeLog](ChangeLog) and [NEWS](NEWS) list what is different.

KScope 1.6.2, the last version for Qt 3 and KDE 3, is kept in the git tag `v1.6.2`.

## Homepage and bug reports

- Homepage: <https://github.com/termim/kscope2>
- Bug reports: <https://github.com/termim/kscope2/issues>

## Licence

The program is under the 2-clause BSD licence (file [LICENSE](LICENSE)), the handbook
under the GNU Free Documentation License, Version 1.1 or any later version (file
[LICENSE.FDL](LICENSE.FDL)). Authors are listed in the file [AUTHORS](AUTHORS).
