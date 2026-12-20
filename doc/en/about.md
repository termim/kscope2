# About KScope2

KScope2 is a KDE-based source-editing environment for C and C-style languages. Primarily, it is a front-end to the veteran [Cscope](http://cscope.sourceforge.net), a source-code browser originally developed at Bell Labs. Cscope works by parsing a set of source files, creating a cross-reference database, and allowing the user to query this database. KScope2 extends the feature-set of Cscope with a contemporary user interface, editor integration, project management capabilities, multiple query result windows, call trees and graphs, and more.

KScope2 implements (almost) all of Cscope's query types. Among these are:

- Browse for all references to a symbol;
- Get the global definition of a symbol;
- Find all functions calling to or called by a function;
- Find a text string or an EGrep pattern;
- and more.

The main purpose of KScope2 is to provide developers with a rich environment for code editing and analysis. It is specifically geared towards large projects, with thousands of source files and millions of lines of code. Many traditional C/C++ IDEs do not scale well to handle projects of this magnitude, either because they do not provide adequate tools for understanding the code base, or because they are unable to efficiently digest that much information. By using Cscope as its underlying engine, KScope2 can easily handle projects such as the [Linux kernel](http://www.kernel.org), [WINE](http://www.winehq.org), [PostgreSQL](http://www.postgresql.org), etc.

> **Note:** It has been reported by some users that KScope2 can be successfully used for C++ development. Nonetheless, KScope2 is mainly a tool for developing in pure C (either ANSI or K&R style). Most C++ features will not be recognised by the cross-reference generator.

KScope2 is a part of an ongoing effort to expand the range of open source applications. It could not have been created without the previous work of many devoted developers. KScope2 is therefore freely distributed, along with its source code, for the benefit of the open source community. I hope it can be of use to others, and I would appreciate any help in the form of bug reports or improvement suggestions.
