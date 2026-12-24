#!/usr/bin/env python3
#
# check-names.py - check that the program is named KScope2 and kscope2 everywhere.
#
# Usage:
#   tests/check-names.py <source-dir>
#
# Checks that
# - the messages of po/kscope2.pot, the desktop entry, the metainfo, the handbook, the
#   manual page and README.md have "KScope" only where they mean the old program: before
#   a version 1.x, in "older version of KScope", or in EXCEPTIONS;
# - a translation in po/*/kscope2.po has "KScope" only if its message has it;
# - the handbook, the manual page and README.md do not name the old command "kscope";
# - the desktop entry and the metainfo name the program, icon and catalogue "kscope2".
# Problems are printed as "[names] <file>:<line>: <text>".
#
# Exit status: 0 if every check passes, 1 if any fails or on bad usage.

"""Check the visible name and the technical names of the program."""

import ast
import glob
import os
import re
import sys

DESKTOP = os.path.join("src", "io.github.termim.kscope2.desktop")
METAINFO = os.path.join("src", "io.github.termim.kscope2.metainfo.xml")
MAN_PAGE = os.path.join("doc", "man", "kscope2.1")

# Only ASCII characters are part of a word: Chinese text has no space before a name, and
# \b would not find it.
OLD_NAME = re.compile(r"(?<![A-Za-z0-9_])K[Ss]cope(?![A-Za-z0-9_])")
# Not a log category (kscope.*), a path or a part of a longer name
OLD_COMMAND = re.compile(r"(?<![A-Za-z0-9_./-])kscope(?![A-Za-z0-9_-]|\.[A-Za-z*])")
OLD_VERSION = re.compile(r"\s+1\.[0-9]")
OLD_PROGRAM = re.compile(r"older\s+version\s+of\s+$")
# Other passages that mean the old program, with single spaces
EXCEPTIONS = ()

# A change of the font in a manual page, as in \fBkscope2\fR; its letter would otherwise
# look like a part of the name
ROFF_FONT = re.compile(r"\\f(?:\[[^]]*\]|\(..|.)")

# What names the program in the desktop entry and the metainfo, as (file, pattern)
TECHNICAL = (
    (DESKTOP, re.compile(r"^Exec=(\S+)", re.MULTILINE)),
    (DESKTOP, re.compile(r"^Icon=(.*)$", re.MULTILINE)),
    (DESKTOP, re.compile(r"^StartupWMClass=(.*)$", re.MULTILINE)),
    (METAINFO, re.compile(r"<binary>(.*?)</binary>")),
    (METAINFO, re.compile(r'<translation type="gettext">(.*?)</translation>')),
)

PO_LINE = re.compile(r'^(?:(msgctxt|msgid|msgid_plural|msgstr)(?:\[[0-9]+\])? )?(".*")$')


def read(root, name):
    """Return the contents of a UTF-8 file of the source tree."""
    with open(os.path.join(root, name), encoding="utf-8") as f:
        return f.read()


def means_old_program(text, match):
    """Tell whether an old name in a text stands for the program before KScope2."""
    if OLD_VERSION.match(text, match.end()) or OLD_PROGRAM.search(text[:match.start()]):
        return True
    for passage in EXCEPTIONS:
        pattern = re.compile(re.escape(passage).replace(r"\ ", r"\s+"))
        for found in pattern.finditer(text):
            if found.start() <= match.start() and match.end() <= found.end():
                return True
    return False


def old_names(text):
    """Return the matches of the old name that mean this program."""
    return [m for m in OLD_NAME.finditer(text) if not means_old_program(text, m)]


def catalogue(text):
    """Yield (strings) of each entry of a catalogue.

    Each string is (keyword, text, lines): the decoded text, and for each character the
    number of its line in the file.
    """
    entry = []
    for number, line in enumerate(text.split("\n"), 1):
        match = PO_LINE.match(line)
        if match:
            keyword, quoted = match.groups()
            # The escapes of a catalogue are those of C, which Python reads the same
            part = ast.literal_eval(quoted)
            if keyword:
                entry.append([keyword, "", []])
            entry[-1][1] += part
            entry[-1][2].extend([number] * len(part))
        elif not line.strip() and entry:
            yield entry
            entry = []
    if entry:
        yield entry


class Checker:
    """Collects the problems and counts what was checked."""

    def __init__(self, root):
        self.root = root
        self.problems = []
        self.files = 0
        self.messages = 0

    def problem(self, name, number, text):
        """Add a problem in a line of a file."""
        self.problems.append("%s:%d: %s" % (name.replace(os.sep, "/"), number,
                                            " ".join(text.split())))

    def check_text(self, name, command):
        """Check a text file; with command, also for the old command."""
        text = read(self.root, name)
        lines = text.split("\n")
        if name == MAN_PAGE:
            text = ROFF_FONT.sub(lambda match: " " * len(match.group()), text)
        self.files += 1
        matches = old_names(text)
        if command:
            matches += OLD_COMMAND.finditer(text)
        for match in matches:
            number = text.count("\n", 0, match.start()) + 1
            self.problem(name, number, lines[number - 1])

    def check_catalogue(self, name):
        """Check the messages of a template, or the translations of a catalogue."""
        self.files += 1
        template = name.endswith(".pot")
        for entry in catalogue(read(self.root, name)):
            self.messages += 1
            sources = [s for s in entry if s[0] in ("msgid", "msgid_plural")]
            if template:
                checked = [(s, old_names(s[1])) for s in sources]
            elif any(OLD_NAME.search(s[1]) for s in sources):
                continue
            else:
                checked = [(s, OLD_NAME.finditer(s[1])) for s in entry
                           if s[0] == "msgstr"]
            for (_, text, lines), matches in checked:
                for match in matches:
                    self.problem(name, lines[match.start()],
                                 text[max(0, match.start() - 30):match.end() + 30])

    def check_technical(self):
        """Check the names that the desktop uses."""
        for name, pattern in TECHNICAL:
            text = read(self.root, name)
            match = pattern.search(text)
            if not match:
                self.problem(name, 1, "nothing matches %s" % pattern.pattern)
            elif match.group(1) != "kscope2":
                self.problem(name, text.count("\n", 0, match.start()) + 1,
                             match.group(0))


def main(argv):
    """Entry point: argv = [source-dir]."""
    if len(argv) != 1 or not os.path.isdir(argv[0]):
        sys.stderr.write("usage: check-names.py <source-dir>\n")
        return 1
    root = argv[0]
    checker = Checker(root)

    def files(pattern):
        found = sorted(os.path.relpath(p, root)
                       for p in glob.glob(os.path.join(glob.escape(root), pattern)))
        if not found:
            checker.problem(pattern, 1, "no such file")
        return found

    for name in (DESKTOP, METAINFO):
        checker.check_text(name, False)
    for name in files("README.md") + files(os.path.join("doc", "en", "*.md")) + \
            files(MAN_PAGE):
        checker.check_text(name, True)
    for name in files(os.path.join("po", "kscope2.pot")) + \
            files(os.path.join("po", "*", "kscope2.po")):
        checker.check_catalogue(name)
    checker.check_technical()

    for problem in checker.problems:
        print("[names] %s" % problem)
    if checker.problems:
        print("[names] %d problems" % len(checker.problems))
        return 1
    print("[names] %d files and %d messages checked, no old name"
          % (checker.files, checker.messages))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
