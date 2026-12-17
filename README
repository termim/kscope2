KScope
======

KScope is a source-browsing and editing environment for C and C-style languages. It
combines the KDE text editor (Kate) component with Cscope, Ctags and Graphviz:

- Cscope queries: references, definitions, callers, called functions, text, patterns,
  files and including files
- Call trees and call graphs
- Projects with a database that is kept up to date while you edit
- An editor with tag lists, bookmarks, a position history and symbol completion
- Make output with links to the errors

Requirements
------------

To build:   CMake 3.16, a C++17 compiler, Qt 6.6, KDE Frameworks 6 (TextEditor, Config,
            I18n, XmlGui, CoreAddons), Extra CMake Modules
To run:     cscope, ctags (Exuberant or Universal Ctags), dot (Graphviz), make

Build and install
-----------------

    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build
    sudo cmake --install build

More in the file INSTALL and in docs/building.md.

Getting started
---------------

Start "kscope" and follow the Welcome message: check the paths of the tools, then create
a project with Project > New Project. The handbook is under Help > KScope Handbook; its
pages are also in doc/en/index.md.

You can also pass a project directory, a cscope.proj file, a cscope.out file or source
files on the command line.

Coming from KScope 1.6
----------------------

Projects open with their files and bookmarks, and the settings are copied on the first
start. Saved queries, history pages and call trees are not restored. The files ChangeLog
and NEWS list what is different.

KScope 1.6.2, the last version for Qt 3 and KDE 3, is kept in the git tag v1.6.2.

Homepage and bug reports
------------------------

    https://github.com/termim/kscope2
    https://github.com/termim/kscope2/issues

Licence
-------

The program is under the 2-clause BSD licence (file LICENSE), the handbook under the GNU
Free Documentation License. Authors are listed in the file AUTHORS.
