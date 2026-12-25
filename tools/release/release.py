#!/usr/bin/env python3
#
# release.py - make a release, check its version in all files, and print its notes.
#
# Usage:
#   tools/release/release.py [--root <source-dir>] create [--interval <s>] <version>
#   tools/release/release.py [--root <source-dir>] check [<tag>]
#   tools/release/release.py [--root <source-dir>] notes <version>
#   tools/release/release.py [--root <source-dir>] ci-run <commit>
#
# create updates all files for the version, runs tools/i18n/messages.sh, commits, asks
#        once, pushes main, waits for the CI, pushes the tag, which publishes the release,
#        and waits for the Release workflow. It needs git, gh and gettext. It keeps no
#        state: after an interruption, the same command continues. --interval sets the
#        seconds between two looks at a run (30). See docs/releasing.md.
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
# ci-run prints the id of the CI run of a commit, if it is a push to main that succeeded.
#        The Release workflow publishes the packages of this run.
#
# Messages go to standard error as "[release] ..."; standard output has only the notes or
# the id. KSCOPE_RELEASE_DEBUG=1 also shows each command that is run.
#
# Exit status: 0 on success, 1 if a check or a step fails, the version has no section, the
# answer is no, or on bad usage; 130 after Ctrl+C.

"""Make a release, check its version and print its notes."""

import argparse
import collections
import datetime
import email.utils
import json
import os
import re
import shutil
import signal
import subprocess
import sys
import termios
import textwrap
import time
import xml.etree.ElementTree as ElementTree
from xml.sax.saxutils import escape

CMAKE = "CMakeLists.txt"
CHANGELOG = "ChangeLog"
NEWS = "NEWS"
METAINFO = "src/io.github.termim.kscope2.metainfo.xml"
FEDORA_SPEC = "packaging/fedora/kscope2.spec"
OPENSUSE_SPEC = "packaging/opensuse/kscope2.spec"
OPENSUSE_CHANGES = "packaging/opensuse/kscope2.changes"
ROSA_SPEC = "packaging/rosa/kscope2.spec"
DEBIAN_CHANGELOG = "packaging/debian/changelog"
DESKTOP = "src/io.github.termim.kscope2.desktop"
CATALOGUES = "po"
MESSAGES = "tools/i18n/messages.sh"

REMOTE = "origin"
BRANCH = "main"
CI_WORKFLOW = "ci.yml"
RELEASE_WORKFLOW = "release.yml"
STEPS = 9
# Looks for a run that has not appeared, and failures of gh in a row, before giving up
MAX_LOOKUPS = 10
MAX_FAILURES = 5

# Without leading zeros, as 2.02.0 would be another name of 2.2.0
TAG = re.compile(r"v((?:0|[1-9][0-9]*)(?:\.(?:0|[1-9][0-9]*)){2})")
PROJECT = re.compile(r"^project\(kscope2 VERSION ([0-9.]+)", re.MULTILINE)
SECTION = re.compile(r"^([0-9]+(?:\.[0-9]+)+) \((.*)\)$")
NEWS_TITLE = re.compile(r"^KScope2 ([0-9.]+) \((.*)\)$")
UNRELEASED = "Unreleased"
NEWS_UNRELEASED = "KScope2 " + UNRELEASED
DATE = re.compile(r"([0-9]{1,2})-([A-Z][a-z]{2})-([0-9]{4})")
MONTHS = ("Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov",
          "Dec")
DAYS = ("Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun")
OPEN = "?"
SPEC_VERSION = re.compile(r"^Version:[ \t]*([0-9.]+)[ \t]*$", re.MULTILINE)
SPEC_CHANGE = re.compile(r"^%changelog\n+\* .* ([0-9.]+)-[^\s-]+$", re.MULTILINE)
CHANGES_RULE = re.compile(r"^-{20,}\n", re.MULTILINE)
CHANGES_VERSION = re.compile(r"^- Update to version ([0-9.]+)$", re.MULTILINE)
DEBIAN_ENTRY = re.compile(r"kscope2 \(([0-9.]+)-[0-9]+\) (\S+); ")


class ReleaseError(Exception):
    """A file that cannot be read as expected, or a step that failed."""


def log(message):
    """Print a message on standard error."""
    print("[release] %s" % message, file=sys.stderr, flush=True)


def debug(message):
    """Print a message on standard error if KSCOPE_RELEASE_DEBUG is 1."""
    if os.environ.get("KSCOPE_RELEASE_DEBUG") == "1":
        log("debug: " + message)


def step(number, message):
    """Tell which step of a release starts."""
    log("step %d/%d: %s" % (number, STEPS, message))


def run(root, *command):
    """Run a program in the source tree and return its CompletedProcess."""
    debug("run: " + " ".join(command))
    try:
        result = subprocess.run(command, cwd=root, capture_output=True, encoding="utf-8",
                                errors="replace", check=False)
    except OSError as error:
        raise ReleaseError("%s: %s" % (command[0], error.strerror)) from error
    debug("status %d" % result.returncode)
    return result


def output(root, *command):
    """Run a program that must succeed; return its output without the last line end."""
    result = run(root, *command)
    if result.returncode != 0:
        raise ReleaseError('"%s" failed with status %d: %s' % (
            " ".join(command), result.returncode, result.stderr.strip()))
    return result.stdout.rstrip("\n")


def run_shown(root, *command):
    """Run a program with its output on standard error; return its exit status."""
    debug("run: " + " ".join(command))
    try:
        status = subprocess.run(command, cwd=root, stdout=sys.stderr, check=False).returncode
    except OSError as error:
        raise ReleaseError("%s: %s" % (command[0], error.strerror)) from error
    debug("status %d" % status)
    return status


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
            problems.append('tag "%s" is not v<n>.<n>.<n> without leading zeros' % tag)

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


# --- The files of a new version ------------------------------------------------------------
# What the functions below need: the version, the date in the form of ChangeLog, the time
# with its zone, "<name> <<address>>", and the first paragraph of NEWS
Change = collections.namedtuple("Change", "version date now packager summary")


def numbers(version):
    """Return a version as numbers, to compare it: 2.10.0 is higher than 2.9.0."""
    return [int(n) for n in version.split(".")]


def replace(name, text, pattern, new, expected):
    """Replace the first match of a pattern, whose first group is kept."""
    text, count = re.subn(pattern, lambda match: match.group(1) + new, text, count=1,
                          flags=re.MULTILINE)
    if not count:
        raise ReleaseError("%s: expected %s" % (name, expected))
    return text


def news_summary(text):
    """Return the first paragraph below the title "KScope2 Unreleased" in one line."""
    lines = text.splitlines()
    if not lines or lines[0] != NEWS_UNRELEASED:
        raise ReleaseError('%s: the first line is not "%s"' % (NEWS, NEWS_UNRELEASED))
    if len(lines) < 2 or not re.fullmatch("=+", lines[1]):
        raise ReleaseError('%s: expected a line of "=" below the title' % NEWS)
    paragraph = []
    for line in lines[2:]:
        if line.strip():
            paragraph.append(line.strip())
        elif paragraph:
            break
    if not paragraph:
        raise ReleaseError("%s: no text below the title" % NEWS)
    if any(re.match(r"[-*] ", line) for line in paragraph):
        raise ReleaseError("%s: the first paragraph has a list; it must be a sentence, as it "
                           "becomes the text of the metainfo file" % NEWS)
    return " ".join(paragraph)


def new_cmake(text, change):
    """Return CMakeLists.txt with the new version."""
    return replace(CMAKE, text, r"^(project\(kscope2 VERSION )[0-9.]+", change.version,
                   '"project(kscope2 VERSION <version>"')


def new_changelog(text, change):
    """Return ChangeLog with the version and date instead of "Unreleased"."""
    lines = text.split("\n")
    if lines[0] != UNRELEASED:
        raise ReleaseError('%s: the first line is not "%s"' % (CHANGELOG, UNRELEASED))
    for line in lines[1:]:
        if line.startswith("* "):
            break
        if SECTION.match(line):
            raise ReleaseError('%s: the section "%s" has no entry' % (CHANGELOG, UNRELEASED))
    else:
        raise ReleaseError('%s: the section "%s" has no entry' % (CHANGELOG, UNRELEASED))
    lines[0] = "%s (%s)" % (change.version, change.date)
    return "\n".join(lines)


def new_news(text, change):
    """Return NEWS with the version and date in the title."""
    title = "KScope2 %s (%s)" % (change.version, change.date)
    return "\n".join([title, "=" * len(title)] + text.split("\n")[2:])


def new_metainfo(text, change):
    """Return the metainfo with a new first <release>, laid out like the others."""
    paragraph = textwrap.fill("<p>%s</p>" % escape(change.summary), 82,
                              initial_indent=" " * 8, subsequent_indent=" " * 8,
                              break_long_words=False, break_on_hyphens=False)
    return replace(METAINFO, text, r"^([ \t]*<releases>\n)",
                   '    <release version="%s" date="%s">\n'
                   "      <description>\n%s\n      </description>\n    </release>\n"
                   % (change.version, change.now.date().isoformat(), paragraph),
                   "a line <releases>")


def new_spec(name, text, change):
    """Return a spec with the new version, and the first release of the package."""
    text = replace(name, text, r"^(Version:[ \t]*)[0-9.]+(?=[ \t]*$)", change.version,
                   '"Version: <version>"')
    if name == FEDORA_SPEC:
        text = replace(name, text, r"^(Release:[ \t]*)[0-9]+(?=%\{\?dist\}[ \t]*$)", "1",
                       '"Release: <number>%{?dist}"')
        now = change.now
        text = replace(name, text, r"^(%changelog\n)", "* %s %s %02d %d %s - %s-1\n"
                       "- Update to version %s\n\n" % (
                           DAYS[now.weekday()], MONTHS[now.month - 1], now.day, now.year,
                           change.packager, change.version, change.version),
                       "a line %changelog")
    elif name == ROSA_SPEC:
        text = replace(name, text, r"^(Release:[ \t]*)[0-9]+(?=[ \t]*$)", "1",
                       '"Release: <number>"')
    return text


def new_changes(text, change):
    """Return kscope2.changes with a new first entry; its time is in UTC."""
    if not CHANGES_RULE.match(text):
        raise ReleaseError('%s: expected a line of "-" at the start' % OPENSUSE_CHANGES)
    utc = change.now.astimezone(datetime.timezone.utc)
    return "%s\n%s %s %2d %s UTC %d - %s\n\n- Update to version %s\n\n%s" % (
        "-" * 67, DAYS[utc.weekday()], MONTHS[utc.month - 1], utc.day,
        utc.strftime("%H:%M:%S"), utc.year, change.packager, change.version, text)


def new_debian(text, change):
    """Return debian/changelog with a new first entry."""
    if not DEBIAN_ENTRY.match(text):
        raise ReleaseError('%s: expected "kscope2 (<version>-<revision>) <distribution>; ..."'
                           " in the first line" % DEBIAN_CHANGELOG)
    # format_datetime() has English names in every locale
    return ("kscope2 (%s-1) unstable; urgency=medium\n\n  * New upstream version.\n\n"
            " -- %s  %s\n\n%s" % (change.version, change.packager,
                                 email.utils.format_datetime(change.now), text))


# The files that a new version changes, besides those of messages.sh
UPDATES = (
    (CMAKE, new_cmake),
    (CHANGELOG, new_changelog),
    (NEWS, new_news),
    (METAINFO, new_metainfo),
    (FEDORA_SPEC, lambda text, change: new_spec(FEDORA_SPEC, text, change)),
    (OPENSUSE_SPEC, lambda text, change: new_spec(OPENSUSE_SPEC, text, change)),
    (ROSA_SPEC, lambda text, change: new_spec(ROSA_SPEC, text, change)),
    (OPENSUSE_CHANGES, new_changes),
    (DEBIAN_CHANGELOG, new_debian),
)
# All that the commit of a release may change
CHANGED = tuple(name for name, _ in UPDATES) + (DESKTOP, CATALOGUES)


def new_contents(root, version, now, packager):
    """Return the new contents of all files by name, and the problems; writes nothing."""
    contents, problems = {}, []
    try:
        summary = news_summary(read(root, NEWS))
    except ReleaseError as error:
        problems.append(str(error))
        summary = ""
    date = "%d-%s-%d" % (now.day, MONTHS[now.month - 1], now.year)
    change = Change(version, date, now, packager, summary)
    for name, function in UPDATES:
        if name == NEWS and problems:
            continue
        try:
            contents[name] = function(read(root, name), change)
        except ReleaseError as error:
            problems.append(str(error))
    return contents, problems


def write_files(root, contents, old, new):
    """Write the new contents of the files."""
    for name, text in contents.items():
        try:
            with open(os.path.join(root, name), "w", encoding="utf-8", newline="\n") as f:
                f.write(text)
        except OSError as error:
            raise ReleaseError("%s: %s" % (name, error)) from error
        log("%s: %s -> %s" % (name, old, new))


def update_messages(root):
    """Write the version into the catalogues with the script of this source tree."""
    status = run_shown(root, os.path.join(root, MESSAGES), "extract", "merge")
    if status == 2:
        raise ReleaseError("%s: a tool of gettext is missing, see above" % MESSAGES)
    if status != 0:
        raise ReleaseError("%s failed with status %d" % (MESSAGES, status))


def release_problems(root, version):
    """Return what forbids to publish the files as this version."""
    problems = check(root, "v" + version)
    try:
        notes(root, version)
    except ReleaseError as error:
        problems.append(str(error))
    return problems


# --- The runs of the workflows on GitHub ---------------------------------------------------
def full_id(root, commit):
    """Return the full id of a commit; for an annotated tag, of the commit behind it."""
    return output(root, "git", "rev-parse", "--verify", commit + "^{commit}")


def find_run(root, workflow, commit, ref):
    """Return the newest run of a workflow for the push of a commit, or None.

    commit must be a full id: gh finds nothing for a short one. ref is a branch or tag.
    """
    text = output(root, "gh", "run", "list", "--workflow", workflow, "--commit", commit,
                  "--event", "push", "--branch", ref,
                  "--json", "databaseId,status,conclusion,url")
    try:
        found = max(json.loads(text), key=lambda r: r["databaseId"], default=None)
        if found is not None:
            debug("run %(databaseId)d: %(status)s %(conclusion)s %(url)s" % found)
    except (ValueError, KeyError, TypeError) as error:
        raise ReleaseError("gh run list: unexpected output: %s" % text) from error
    return found


def ci_run(root, commit):
    """Return the id of the successful CI run of a commit on the main branch."""
    commit = full_id(root, commit)
    found = find_run(root, CI_WORKFLOW, commit, BRANCH)
    if found is None:
        raise ReleaseError("no CI run for a push of %s to %s: push the commit to %s, wait "
                           "until the CI passes, then repeat the release run"
                           % (commit, BRANCH, BRANCH))
    log("CI run %(databaseId)d: %(status)s %(conclusion)s %(url)s" % found)
    if found["status"] != "completed":
        raise ReleaseError("the CI of %s is still running: wait until it passes, then repeat "
                           "the release run" % commit)
    if found["conclusion"] != "success":
        raise ReleaseError("the CI of %s did not pass (%s): repeat it with \"gh run rerun %d "
                           "--failed\", then repeat the release run"
                           % (commit, found["conclusion"], found["databaseId"]))
    return found["databaseId"]


# --- create ------------------------------------------------------------------------------
class Problems(ReleaseError):
    """Several problems that are reported together."""

    def __init__(self, problems):
        super().__init__("\n".join(problems))
        self.problems = problems


class Creator:
    """Makes a release. Reads its state from the files, git and GitHub."""

    def __init__(self, root, version, interval):
        self.root = os.path.abspath(root)
        self.version = version
        self.tag = "v" + version
        self.interval = interval

    def git(self, *args):
        """Run git and return its output."""
        return output(self.root, "git", *args)

    def create(self):
        """Do all steps that are left; return the exit status."""
        step(1, "check the state of %s" % self.tag)
        self.check_tools()
        commit = self.tag_on_remote()
        if commit is not None:
            log("%s is on %s: commit %s" % (self.tag, REMOTE, commit))
            return self.finish(commit)

        contents, old = self.check_state()
        if contents:
            self.update(contents, old)
        head = full_id(self.root, "HEAD")
        pushed = head == full_id(self.root, "refs/remotes/%s/%s" % (REMOTE, BRANCH))
        if pushed:
            found = find_run(self.root, CI_WORKFLOW, head, BRANCH)
            if found is not None and found["status"] == "completed":
                self.require_ci(found)
        if not self.ask(head):
            return 1

        if not pushed:
            step(5, "push %s to %s %s" % (head[:10], REMOTE, BRANCH))
            self.push("%s:refs/heads/%s" % (head, BRANCH))
        step(6, "wait for the CI of %s" % head)
        self.require_ci(self.wait(CI_WORKFLOW, head, BRANCH))
        self.push_tag(head)
        return self.finish(head)

    def check_tools(self):
        """Require a usable version, git, and gh with a login."""
        if not TAG.fullmatch(self.tag):
            raise ReleaseError('version "%s" is not <n>.<n>.<n> without leading zeros'
                               % self.version)
        missing = [tool for tool in ("git", "gh") if shutil.which(tool) is None]
        if missing:
            raise Problems(["%s is not installed" % tool for tool in missing])
        result = run(self.root, "gh", "auth", "status")
        if result.returncode != 0:
            raise ReleaseError('gh cannot use GitHub, try "gh auth login": %s'
                               % (result.stderr or result.stdout).strip())

    def tag_on_remote(self):
        """Return the commit of the tag on GitHub, or None."""
        tags = {}
        for line in self.git("ls-remote", "--tags", REMOTE).splitlines():
            commit, _, name = line.partition("\t")
            tags[name] = commit
        name = "refs/tags/" + self.tag
        # An annotated tag has an id of its own; "^{}" marks the commit behind it
        return tags.get(name + "^{}", tags.get(name))

    def check_state(self):
        """Require a state from which a release can go on; changes no file.

        Returns the new contents of the files, empty if they have the version already, and
        the old version.
        """
        problems = []
        branch = run(self.root, "git", "symbolic-ref", "--short", "-q", "HEAD").stdout.strip()
        if branch != BRANCH:
            problems.append("the branch is %s, not %s" % (branch or "detached", BRANCH))
        changed = self.git("status", "--porcelain", "--untracked-files=all")
        if changed:
            problems.append("there are changes that are not committed:\n" + changed)
        self.git("fetch", REMOTE, "+refs/heads/%s:refs/remotes/%s/%s" % (
            BRANCH, REMOTE, BRANCH))
        if run(self.root, "git", "merge-base", "--is-ancestor",
               "refs/remotes/%s/%s" % (REMOTE, BRANCH), "HEAD").returncode != 0:
            problems.append("%s/%s has commits that are not here: pull them first"
                            % (REMOTE, BRANCH))

        old, _ = cmake_version(self.root)
        contents = {}
        if numbers(self.version) < numbers(old):
            problems.append("version %s is lower than %s in %s" % (self.version, old, CMAKE))
        elif self.version == old:
            log("the files have version %s already" % old)
            problems += release_problems(self.root, self.version)
        else:
            try:
                packager = self.packager()
            except ReleaseError as error:
                problems.append(str(error))
                packager = ""
            contents, wrong = new_contents(self.root, self.version,
                                           datetime.datetime.now().astimezone(), packager)
            problems += wrong

        tagged = run(self.root, "git", "rev-parse", "-q", "--verify",
                     "refs/tags/%s^{commit}" % self.tag).stdout.strip()
        if tagged and (contents or tagged != full_id(self.root, "HEAD")):
            problems.append("the local tag %s is on another commit, %s; delete it with "
                            '"git tag -d %s" if it is wrong' % (self.tag, tagged, self.tag))
        if problems:
            raise Problems(problems)
        return contents, old

    def packager(self):
        """Return the user of git as "<name> <<address>>"."""
        values = []
        for key in ("user.name", "user.email"):
            value = run(self.root, "git", "config", key).stdout.strip()
            if not value:
                raise ReleaseError("git has no %s: set it with \"git config\"" % key)
            values.append(value)
        return "%s <%s>" % tuple(values)

    def update(self, contents, old):
        """Write the new version into all files and commit them, or restore the files."""
        before = full_id(self.root, "HEAD")
        try:
            step(2, "update the files to %s" % self.version)
            write_files(self.root, contents, old, self.version)
            update_messages(self.root)
            problems = release_problems(self.root, self.version)
            if problems:
                raise Problems(problems)
            step(3, "commit")
            message = self.commit_message()
            self.git("commit", "-m", message, "--", *CHANGED)
            log("committed %s: %s" % (full_id(self.root, "HEAD")[:10], message))
        except BaseException:
            self.restore(before)
            raise

    def commit_message(self):
        """Return the subject of the release commit."""
        return "chore: release " + self.version

    def restore(self, before):
        """Undo the changes of the files after a failure or Ctrl+C."""
        # A second Ctrl+C must not leave half of the files
        previous = signal.signal(signal.SIGINT, signal.SIG_IGN)
        try:
            if full_id(self.root, "HEAD") != before:
                log("the release commit is made and stays")
                return
            self.git("restore", "--source=HEAD", "--staged", "--worktree", "--", *CHANGED)
            log("all files are restored; there is no commit")
        finally:
            signal.signal(signal.SIGINT, previous)

    def ask(self, head):
        """Ask for the permission to publish; without a clear yes, return False."""
        step(4, "ask for permission")
        commits = self.git("log", "--format=%h %s", "refs/remotes/%s/%s..%s" % (
            REMOTE, BRANCH, head)).splitlines()
        if commits:
            log("commits to push to %s %s:" % (REMOTE, BRANCH))
            for commit in commits:
                log("  " + commit)
        else:
            log("no commits to push: %s is on %s %s" % (head[:10], REMOTE, BRANCH))
        log("If the CI passes, the tag %s is pushed to %s, too." % (self.tag, REMOTE))
        log("The tag publishes the release at once, without another question.")
        answer = ""
        if sys.stdin is None or not sys.stdin.isatty():
            log("standard input is no terminal, so the answer is no")
        else:
            try:
                # What was typed before the question is no answer to it
                termios.tcflush(sys.stdin, termios.TCIFLUSH)
                sys.stderr.write("[release] Push to %s %s and publish %s? [y/N] " % (
                    REMOTE, BRANCH, self.tag))
                sys.stderr.flush()
                answer = sys.stdin.readline()
            except KeyboardInterrupt:
                sys.stderr.write("\n")
        if answer.strip().lower() in ("y", "yes"):
            return True
        self.explain_no(head)
        return False

    def explain_no(self, head):
        """Tell how to go on or back after a no."""
        log("nothing was pushed. To continue, run the same command again")
        for line in self.git("log", "--format=%H %s", "refs/remotes/%s/%s..%s" % (
                REMOTE, BRANCH, head)).splitlines():
            commit, _, subject = line.partition(" ")
            if subject == self.commit_message():
                log("to undo the release commit: " + (
                    "git reset --hard HEAD~1" if commit == head else
                    "git rebase --onto %s~1 %s" % (commit[:10], commit[:10])))

    def push(self, refspec):
        """Push one ref, never with force."""
        status = run_shown(self.root, "git", "push", REMOTE, refspec)
        if status != 0:
            raise ReleaseError("git push %s %s failed with status %d" % (
                REMOTE, refspec, status))

    def wait(self, workflow, commit, ref):
        """Wait until the run of a workflow is completed, and return it."""
        lookups = failures = 0
        shown = None
        while True:
            try:
                found = find_run(self.root, workflow, commit, ref)
                failures = 0
            except ReleaseError as error:
                failures += 1
                if failures > MAX_FAILURES:
                    raise
                log("WARNING: failure %d of at most %d: %s" % (failures, MAX_FAILURES, error))
                time.sleep(self.interval)
                continue
            if found is None:
                lookups += 1
                if lookups >= MAX_LOOKUPS:
                    raise ReleaseError(
                        "no run of %s for %s has appeared; look at the Actions page of the "
                        "repository, then run the same command again" % (workflow, commit))
            else:
                state = (found["databaseId"], found["status"], found["conclusion"])
                if state != shown:
                    log("run %(databaseId)d: %(status)s %(conclusion)s %(url)s" % found)
                    shown = state
                if found["status"] == "completed":
                    return found
            time.sleep(self.interval)

    def require_ci(self, found):
        """Stop if the CI run did not succeed."""
        if found["conclusion"] == "success":
            return
        raise Problems([
            "the CI did not pass (%s): %s" % (found["conclusion"], found["url"]),
            'to repeat it: "gh run rerun %d --failed", then run the same command again'
            % found["databaseId"],
            "to add a fix: commit it, then run the same command again. Its entry in %s goes "
            'into the section %s, not under "%s"' % (CHANGELOG, self.version, UNRELEASED)])

    def push_tag(self, commit):
        """Tag the commit whose CI passed, and push only the tag."""
        step(7, "tag %s as %s" % (commit[:10], self.tag))
        if full_id(self.root, "HEAD") != commit:
            raise ReleaseError("HEAD is no longer %s, whose CI passed; there is no tag"
                               % commit)
        problems = release_problems(self.root, self.version)
        if problems:
            raise Problems(problems)
        name = "refs/tags/" + self.tag
        if run(self.root, "git", "rev-parse", "-q", "--verify", name).returncode != 0:
            self.git("tag", "--no-sign", self.tag, commit)
        elif full_id(self.root, name) != commit:
            raise ReleaseError("the local tag %s is on another commit" % self.tag)
        self.push("%s:%s" % (name, name))

    def finish(self, commit):
        """Wait for the Release workflow of the tag and show the release."""
        step(8, "wait for the Release workflow of %s" % self.tag)
        found = self.wait(RELEASE_WORKFLOW, commit, self.tag)
        if found["conclusion"] != "success":
            raise Problems([
                "the Release workflow did not pass (%s): %s" % (
                    found["conclusion"], found["url"]),
                'to repeat it: "gh run rerun %d --failed", then run the same command again'
                % found["databaseId"],
                "it uses the files of the tag, so a fix of them needs a new version"])
        step(9, "show the release")
        log("published: " + output(self.root, "gh", "release", "view", self.tag,
                                   "--json", "url", "--jq", ".url"))
        return 0


def seconds(text):
    """Return a number of seconds that is not negative, for argparse."""
    value = float(text)
    if not 0 <= value < float("inf"):
        raise ValueError(text)
    return value


def main(argv):
    """Entry point."""
    parser = argparse.ArgumentParser(prog="release.py", description=__doc__)
    parser.add_argument("--root", default=os.path.join(
        os.path.dirname(os.path.abspath(__file__)), "..", ".."),
        help="the source tree (default: the one of this script)")
    commands = parser.add_subparsers(dest="command", required=True)
    command = commands.add_parser("create", help="make a release")
    command.add_argument("--interval", type=seconds, default=30.0,
                         help="seconds between two looks at a run (default: 30)")
    command.add_argument("version")
    command = commands.add_parser("check", help="compare the versions and dates")
    command.add_argument("tag", nargs="?")
    command = commands.add_parser("notes", help="print the notes of a version")
    command.add_argument("version")
    command = commands.add_parser("ci-run", help="print the id of the CI run of a commit")
    command.add_argument("commit")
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
        if args.command == "create":
            return Creator(args.root, args.version, args.interval).create()
        if args.command == "ci-run":
            print(ci_run(args.root, args.commit))
            return 0
        text = notes(args.root, args.version)
    except KeyboardInterrupt:
        log("interrupted; the same command continues")
        return 130
    except Problems as error:
        for problem in error.problems:
            log("ERROR: %s" % problem)
        return 1
    except ReleaseError as error:
        log("ERROR: %s" % error)
        return 1
    sys.stdout.reconfigure(encoding="utf-8")
    sys.stdout.write(text)
    log("notes of %s: %d entries" % (args.version, text.count("\n")))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
