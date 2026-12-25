#!/usr/bin/env python3
#
# release.py - check the version of a release in all files, and print its notes.
#
# Usage:
#   tools/release/release.py [--root <source-dir>] check [<tag>]
#   tools/release/release.py [--root <source-dir>] notes <version>
#
# check  compares the version and date in CMakeLists.txt (version only), the first
#        section of ChangeLog, NEWS and the newest <release> of the metainfo file. With a
#        tag, v<n>.<n>.<n>, the version must also be that of the tag, and every file must
#        have a date. Without a tag, a date may still be open, as in "2.1.0 (?)", and the
#        changes since the last release may be under "Unreleased": in ChangeLog, the first
#        section with a version is then compared; NEWS with the title "KScope2 Unreleased"
#        is not. With a tag, "Unreleased" is an error.
#        Of the files in packaging/, it compares only the versions, as their dates are
#        those of the packages: the "Version:" of the three specs, the first entry of the
#        %changelog for Fedora, the line "- Update to version <version>" in the first entry
#        of kscope2.changes, and the first line of debian/changelog, where UNRELEASED
#        stands for an open date.
# notes  prints the section of ChangeLog for this version as Markdown, with one line for
#        each entry, as GitHub shows every line break.
#
# Messages go to standard error as "[release] ..."; standard output has only the notes.
#
# Exit status: 0 on success, 1 if a check fails, the version has no section, or on bad
# usage.

"""Check the version of a release and print its notes."""

import argparse
import datetime
import os
import re
import sys
import xml.etree.ElementTree as ElementTree

CMAKE = "CMakeLists.txt"
CHANGELOG = "ChangeLog"
NEWS = "NEWS"
METAINFO = "src/io.github.termim.kscope2.metainfo.xml"
FEDORA_SPEC = "packaging/fedora/kscope2.spec"
OPENSUSE_SPEC = "packaging/opensuse/kscope2.spec"
OPENSUSE_CHANGES = "packaging/opensuse/kscope2.changes"
ROSA_SPEC = "packaging/rosa/kscope2.spec"
DEBIAN_CHANGELOG = "packaging/debian/changelog"

TAG = re.compile(r"v([0-9]+\.[0-9]+\.[0-9]+)")
PROJECT = re.compile(r"^project\(kscope2 VERSION ([0-9.]+)", re.MULTILINE)
SECTION = re.compile(r"^([0-9]+(?:\.[0-9]+)+) \((.*)\)$")
NEWS_TITLE = re.compile(r"^KScope2 ([0-9.]+) \((.*)\)$")
UNRELEASED = "Unreleased"
NEWS_UNRELEASED = "KScope2 " + UNRELEASED
DATE = re.compile(r"([0-9]{1,2})-([A-Z][a-z]{2})-([0-9]{4})")
MONTHS = ("Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov",
          "Dec")
OPEN = "?"
SPEC_VERSION = re.compile(r"^Version:[ \t]*([0-9.]+)[ \t]*$", re.MULTILINE)
SPEC_CHANGE = re.compile(r"^%changelog\n+\* .* ([0-9.]+)-[^\s-]+$", re.MULTILINE)
CHANGES_RULE = re.compile(r"^-{20,}\n", re.MULTILINE)
CHANGES_VERSION = re.compile(r"^- Update to version ([0-9.]+)$", re.MULTILINE)
DEBIAN_ENTRY = re.compile(r"kscope2 \(([0-9.]+)-[0-9]+\) (\S+); ")


class ReleaseError(Exception):
    """A file that cannot be read as expected."""


def log(message):
    """Print a message on standard error."""
    print("[release] %s" % message, file=sys.stderr)


def read(root, name):
    """Return the contents of a UTF-8 file of the source tree."""
    try:
        with open(os.path.join(root, name), encoding="utf-8") as f:
            return f.read()
    except (OSError, UnicodeDecodeError) as error:
        raise ReleaseError("%s: %s" % (name, error)) from error


def parse_date(text):
    """Return the date in "15-Dec-2026" or "2026-12-15"; None if it is still open.

    Month names are always English, whatever the locale is.
    """
    if text in (OPEN, "", None):
        return None
    match = DATE.fullmatch(text)
    try:
        if match and match.group(2) in MONTHS:
            return datetime.date(int(match.group(3)), MONTHS.index(match.group(2)) + 1,
                                 int(match.group(1)))
        if re.fullmatch(r"[0-9]{4}-[0-9]{2}-[0-9]{2}", text):
            return datetime.date.fromisoformat(text)
    except ValueError:
        pass
    raise ReleaseError('invalid date "%s"' % text)


def cmake_version(root):
    """Return the version of project() and no date text."""
    match = PROJECT.search(read(root, CMAKE))
    if not match:
        raise ReleaseError("%s: no project(kscope2 VERSION ...)" % CMAKE)
    return match.group(1), None


def changelog_version(root):
    """Return the version and date text of the first section."""
    for line in read(root, CHANGELOG).splitlines():
        match = SECTION.match(line)
        if match:
            return match.groups()
    raise ReleaseError("%s: no section" % CHANGELOG)


def news_version(root):
    """Return the version and date text of the title; no version if it is unreleased."""
    lines = read(root, NEWS).splitlines()
    if lines and lines[0] == NEWS_UNRELEASED:
        return None, None
    match = NEWS_TITLE.match(lines[0]) if lines else None
    if not match:
        raise ReleaseError('%s: the first line is not "KScope2 <version> (<date>)"' % NEWS)
    return match.groups()


def metainfo_version(root):
    """Return the version and date text of the release with the highest version."""
    try:
        releases = ElementTree.fromstring(read(root, METAINFO)).findall("releases/release")
        newest = max(releases, key=lambda r: [int(n) for n in r.get("version").split(".")])
    except (ElementTree.ParseError, ValueError, AttributeError) as error:
        raise ReleaseError("%s: no usable <release>: %s" % (METAINFO, error)) from error
    return newest.get("version"), newest.get("date", OPEN)


def spec_version(root, name):
    """Return the "Version:" of a spec and no date text."""
    match = SPEC_VERSION.search(read(root, name))
    if not match:
        raise ReleaseError('%s: no "Version: <version>"' % name)
    return match.group(1), None


def spec_change_version(root):
    """Return the version of the first entry in the %changelog for Fedora."""
    match = SPEC_CHANGE.search(read(root, FEDORA_SPEC))
    if not match:
        raise ReleaseError('%s: the %%changelog does not start with '
                           '"* <date> <packager> - <version>-<release>"' % FEDORA_SPEC)
    return match.group(1), None


def changes_version(root):
    """Return the version of the first entry in kscope2.changes."""
    entries = CHANGES_RULE.split(read(root, OPENSUSE_CHANGES))
    match = CHANGES_VERSION.search(entries[1]) if len(entries) > 1 else None
    if not match:
        raise ReleaseError('%s: no "- Update to version <version>" in the first entry'
                           % OPENSUSE_CHANGES)
    return match.group(1), None


def debian_version(root):
    """Return the version of debian/changelog; the date is open while UNRELEASED."""
    match = DEBIAN_ENTRY.match(read(root, DEBIAN_CHANGELOG))
    if not match:
        raise ReleaseError('%s: the first line is not "kscope2 (<version>-<revision>) '
                           '<distribution>; ..."' % DEBIAN_CHANGELOG)
    return match.group(1), OPEN if match.group(2) == "UNRELEASED" else None


def has_unreleased(root, name):
    """Tell whether a file has the heading for changes without a version."""
    heading = {CHANGELOG: UNRELEASED, NEWS: NEWS_UNRELEASED}.get(name)
    return heading is not None and heading in read(root, name).splitlines()


# The files that name the version, and how it is read from them
SOURCES = (
    (CMAKE, cmake_version),
    (CHANGELOG, changelog_version),
    (NEWS, news_version),
    (METAINFO, metainfo_version),
    (FEDORA_SPEC, lambda root: spec_version(root, FEDORA_SPEC)),
    (FEDORA_SPEC + " %changelog", spec_change_version),
    (OPENSUSE_SPEC, lambda root: spec_version(root, OPENSUSE_SPEC)),
    (OPENSUSE_CHANGES, changes_version),
    (ROSA_SPEC, lambda root: spec_version(root, ROSA_SPEC)),
    (DEBIAN_CHANGELOG, debian_version),
)


def check(root, tag):
    """Compare all files, with a tag if it is not None; return the list of problems."""
    problems, versions, dates = [], {}, {}

    if tag is not None:
        match = TAG.fullmatch(tag)
        if match:
            versions["tag"] = match.group(1)
        else:
            problems.append('tag "%s" is not v<n>.<n>.<n>' % tag)

    for name, function in SOURCES:
        try:
            version, text = function(root)
            unreleased = has_unreleased(root, name)
        except ReleaseError as error:
            problems.append(str(error))
            continue
        if unreleased and tag is not None:
            problems.append('%s: the section "%s" has no version yet' % (name, UNRELEASED))
        if version is None:
            log("%s: %s" % (name, UNRELEASED))
            continue
        versions[name] = version
        log("%s: %sversion %s%s" % (name, UNRELEASED + ", then " if unreleased else "",
                                    version, "" if text is None else ", date %s" % text))
        if text is None:
            continue
        try:
            date = parse_date(text)
        except ReleaseError as error:
            problems.append("%s: %s" % (name, error))
            continue
        if date is not None:
            dates[name] = date
        elif tag is not None:
            problems.append("%s: the date is still open" % name)

    for what, values in (("versions", versions), ("dates", dates)):
        if len(set(values.values())) > 1:
            problems.append("different %s: %s" % (what, ", ".join(
                "%s in %s" % (value, name) if name != "tag" else "%s in the tag" % value
                for name, value in values.items())))
    return problems


def notes(root, version):
    """Return the section of a version as Markdown."""
    entries, found = [], False
    for line in read(root, CHANGELOG).splitlines():
        match = SECTION.match(line)
        if match or line == UNRELEASED:
            if found:
                break
            found = match is not None and match.group(1) == version
        elif found and line.startswith("* "):
            entries.append(line[2:].strip())
        elif found and line.strip():
            if not entries:
                raise ReleaseError("%s: section %s does not start with an entry"
                                   % (CHANGELOG, version))
            entries[-1] += " " + line.strip()
    if not found:
        raise ReleaseError("%s: no section for version %s" % (CHANGELOG, version))
    if not entries:
        raise ReleaseError("%s: section %s is empty" % (CHANGELOG, version))
    # Plain text: no HTML tags and no emphasis
    return "".join("* %s\n" % re.sub(r"([\\<*`])", r"\\\1", entry) for entry in entries)


def main(argv):
    """Entry point."""
    parser = argparse.ArgumentParser(prog="release.py", description=__doc__)
    parser.add_argument("--root", default=os.path.join(
        os.path.dirname(os.path.abspath(__file__)), "..", ".."),
        help="the source tree (default: the one of this script)")
    commands = parser.add_subparsers(dest="command", required=True)
    command = commands.add_parser("check", help="compare the versions and dates")
    command.add_argument("tag", nargs="?")
    command = commands.add_parser("notes", help="print the notes of a version")
    command.add_argument("version")
    try:
        args = parser.parse_args(argv)
    except SystemExit as stop:
        return 1 if stop.code else 0

    if args.command == "check":
        problems = check(args.root, args.tag)
        for problem in problems:
            log("ERROR: %s" % problem)
        if not problems:
            log("all versions and dates agree")
        return 1 if problems else 0

    try:
        text = notes(args.root, args.version)
    except ReleaseError as error:
        log("ERROR: %s" % error)
        return 1
    sys.stdout.reconfigure(encoding="utf-8")
    sys.stdout.write(text)
    log("notes of %s: %d entries" % (args.version, text.count("\n")))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
