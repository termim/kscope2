# Quick Start

This section provides information for the impatient user who would like to start using KScope2 right away. While using KScope2 should be straight-forward for anyone who has ever used similar tools in the past, and is familiar with KDE applications, there are, nonetheless, some points that require attention. Even if you do not have the time or patience to browse through this entire manual, please make sure to read at least this section.

## Configure Paths

KScope2 needs to be informed of the absolute paths to several executables, including Cscope, Ctags and (optionally) Dot. These can be configured in the **Programmes** page of the main configuration dialogue. See [The Configuration Dialogue](config_dlg.md#the-configuration-dialogue) section for more information.

> **Warning:** KScope2 will not work properly if these paths are not configured correctly!

## Create a Project

While KScope2 can be used to edit individual files, most of its browsing, analysis and editing features will not be available outside of a project. A project is a set of source files for which KScope2 creates a cross-reference database, the key to most of KScope2's capabilities. See [Creating a New Project](projects.md#creating-a-new-project) for detailed instructions.

## Populate the Project

As mentioned above, a project is associated with a set of source files. These need to be added to the project, before any useful work can be done. Files can be added (or removed) using the [Project Files](projects.md#adding-and-removing-project-files) dialogue.

## Browse and Edit Files

Once a project has been defined, KScope2 is ready for use. You can now open files for viewing and editing, and use the query system for browsing and analysing the project's code base. See the rest of this manual for more information.

## Find the Cause of a Problem

KScope2 can print detailed messages about what it does, which help to find the cause of a
problem and are useful in a bug report. They are off by default. To turn them on, start
KScope2 from a terminal with the environment variable `QT_LOGGING_RULES`:

```sh
QT_LOGGING_RULES="kscope.*.debug=true" kscope2
```

The messages can contain file names and parts of your source code. Check them before you
send them to anyone.
