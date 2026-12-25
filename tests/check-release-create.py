#!/usr/bin/env python3
#
# check-release-create.py - test the commands "create" and "ci-run" of release.py.
#
# Usage:
#   tests/check-release-create.py <source-dir>
#
# Makes releases in a temporary git repository with copies of the real files, a bare
# repository as "origin", and small scripts instead of gh and messages.sh. A pseudo
# terminal gives the answers and Ctrl+C. Uses neither the network nor the settings of the
# user.
#
# Exit status: 0 if every test passes, 1 if one fails or on bad usage, 2 if git is not
# installed (CTest reports the test as skipped).

"""Test the commands "create" and "ci-run" of tools/release/release.py."""

import collections
import datetime
import json
import os
import pty
import re
import shutil
import subprocess
import sys
import tempfile
import time
import unittest
import xml.etree.ElementTree as ElementTree

SOURCE = None
METAINFO = "src/io.github.termim.kscope2.metainfo.xml"
DESKTOP = "src/io.github.termim.kscope2.desktop"
FEDORA_SPEC = "packaging/fedora/kscope2.spec"
OPENSUSE_SPEC = "packaging/opensuse/kscope2.spec"
OPENSUSE_CHANGES = "packaging/opensuse/kscope2.changes"
ROSA_SPEC = "packaging/rosa/kscope2.spec"
DEBIAN_CHANGELOG = "packaging/debian/changelog"
TEMPLATE = "po/kscope2.pot"
MESSAGES = "tools/i18n/messages.sh"
FILES = ("CMakeLists.txt", "ChangeLog", "NEWS", METAINFO, DESKTOP, FEDORA_SPEC,
         OPENSUSE_SPEC, OPENSUSE_CHANGES, ROSA_SPEC, DEBIAN_CHANGELOG, TEMPLATE)

PACKAGER = "Test Packager <packager@example.org>"
QUESTION = "? [y/N] "
CTRL_C = "\x03"
LIMIT = 60

# Answers like gh, from the lists "ci" and "release" of the file gh.json: each call takes
# the next element, and the last one stays. An element is "fail" or a list of runs.
FAKE_GH = r'''#!%s
import json, os, sys
base = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
args = sys.argv[1:]
with open(os.path.join(base, "gh.log"), "a") as f:
    f.write(json.dumps(args) + "\n")
with open(os.path.join(base, "gh.json")) as f:
    state = json.load(f)
if args[:2] == ["auth", "status"]:
    if not state["login"]:
        sys.exit("You are not logged into any GitHub hosts.")
elif args[:2] == ["release", "view"]:
    print("https://example.org/releases/" + args[2])
elif args[:2] == ["run", "list"]:
    options = dict(zip(args[2::2], args[3::2]))
    assert options["--event"] == "push"
    steps = state[{"ci.yml": "ci", "release.yml": "release"}[options["--workflow"]]]
    step = steps.pop(0) if len(steps) > 1 else steps[0]
    with open(os.path.join(base, "gh.json"), "w") as f:
        json.dump(state, f)
    if step == "fail":
        sys.exit("error connecting to api.github.com")
    print(json.dumps([
        {key: run[key] for key in options["--json"].split(",")} for run in step
        if run["branch"] == options["--branch"] and len(options["--commit"]) == 40
        and run.get("commit") in (None, options["--commit"])]))
else:
    sys.exit("unexpected arguments: %%s" %% args)
'''

# Writes the version into the template, then does what the file "messages" says
FAKE_MESSAGES = r'''#!/bin/sh
cd "$(dirname "$0")/../.." || exit 1
[ "$*" = "extract merge" ] || exit 1
sed -n 's/^project(kscope2 VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt > po/kscope2.pot
case "$(cat ../messages)" in
fail) exit 1 ;;
missing) exit 2 ;;
wait) echo "messages.sh waits" >&2; sleep 60 ;;
esac
'''

Result = collections.namedtuple("Result", "returncode stdout stderr")


def run(branch, status="completed", conclusion="success", number=1, commit=None):
    """Return a run of a workflow for gh.json."""
    return {"databaseId": number, "status": status, "url": "https://example.org/%d" % number,
            "conclusion": conclusion if status == "completed" else "", "branch": branch,
            "commit": commit}


def read(path):
    """Return the contents of a UTF-8 file."""
    with open(path, encoding="utf-8") as f:
        return f.read()


def write(path, text):
    """Write a UTF-8 file."""
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8") as f:
        f.write(text)


class ReleaseTest(unittest.TestCase):
    """A repository that is ready for the release NEW; each test gets a copy."""

    @classmethod
    def setUpClass(cls):
        cls.template = tempfile.TemporaryDirectory()
        base = cls.template.name
        for name in FILES:
            write(os.path.join(base, "tree", name), read(os.path.join(SOURCE, name)))
        cls.old = re.search(r"^project\(kscope2 VERSION ([0-9.]+)", read(
            os.path.join(base, "tree", "CMakeLists.txt")), re.MULTILINE).group(1)
        major = int(cls.old.split(".")[0]) + 1
        cls.new = "%d.9.0" % major
        cls.later = "%d.10.0" % major
        for path, text in ((os.path.join("bin", "gh"), FAKE_GH % sys.executable),
                           (os.path.join("tree", MESSAGES), FAKE_MESSAGES)):
            write(os.path.join(base, path), text)
            os.chmod(os.path.join(base, path), 0o755)
        write(os.path.join(base, "messages"), "")
        write(os.path.join(base, "home", ".gitconfig"),
              "[user]\n\tname = Test Packager\n\temail = packager@example.org\n")

    @classmethod
    def tearDownClass(cls):
        cls.template.cleanup()

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.base = os.path.join(self.tmp.name, "base")
        shutil.copytree(self.template.name, self.base)
        self.root = os.path.join(self.base, "tree")
        self.env = {name: value for name, value in os.environ.items()
                    if not name.startswith(("GIT_", "GH_", "KSCOPE_", "XDG_"))}
        self.env.update({
            "HOME": os.path.join(self.base, "home"), "GIT_CONFIG_NOSYSTEM": "1",
            "GIT_CONFIG_GLOBAL": os.path.join(self.base, "home", ".gitconfig"),
            "PATH": os.path.join(self.base, "bin") + os.pathsep + os.environ["PATH"]})
        self.answers()
        self.git("init", "-q", "--bare", "-b", "main", os.path.join(self.base, "origin"))
        self.git("init", "-q", "-b", "main")
        self.git("remote", "add", "origin", os.path.join(self.base, "origin"))
        self.unreleased()
        self.commit("start")
        self.git("push", "-q", "origin", "main")

    # --- Helpers ---------------------------------------------------------------------------
    def git(self, *args, cwd=None):
        """Run git in the tree and return its output."""
        result = subprocess.run(["git"] + list(args), cwd=cwd or self.root, env=self.env,
                                capture_output=True, encoding="utf-8", check=False)
        self.assertEqual(result.returncode, 0, "git %s: %s" % (args, result.stderr))
        return result.stdout.strip()

    def commit(self, message):
        """Commit all changes and return the id."""
        self.git("add", "-A")
        self.git("commit", "-q", "--allow-empty", "-m", message)
        return self.head()

    def head(self):
        """Return the id of HEAD."""
        return self.git("rev-parse", "HEAD")

    def origin(self):
        """Return {ref: id} of the refs of origin."""
        lines = self.git("for-each-ref", "--format=%(refname) %(objectname)",
                         cwd=os.path.join(self.base, "origin")).splitlines()
        return dict(line.split() for line in lines)

    def origin_tag(self, version=None):
        """Return the id of the tag of a version on origin, or None."""
        return self.origin().get("refs/tags/v" + (version or self.new))

    def path(self, name):
        """Return the path of a file in the tree."""
        return os.path.join(self.root, name)

    def text(self, name):
        """Return the contents of a file in the tree."""
        return read(self.path(name))

    def change(self, name, pattern, text):
        """Replace the first match of a pattern in a file."""
        new, count = re.subn(pattern, lambda match: text, self.text(name), count=1,
                             flags=re.MULTILINE)
        self.assertEqual(count, 1, "%s: %s" % (name, pattern))
        write(self.path(name), new)

    def unreleased(self, entries="* New: One\n  and more\n* Fixed: Two\n",
                   news="Files with <a> & b\nare shown.\n\n- More\n"):
        """Write the texts of the next release; the real files may have some or not."""
        changelog = re.sub(r"\AUnreleased\n.*?(?=^[0-9])", "", self.text("ChangeLog"),
                           flags=re.DOTALL | re.MULTILINE)
        write(self.path("ChangeLog"), "Unreleased\n\n%s\n%s" % (entries, changelog))
        write(self.path("NEWS"), "KScope2 Unreleased\n==================\n\n" + news)

    def answers(self, ci=None, release=None, login=True):
        """Set the answers of gh; by default, all runs succeed."""
        tags = [run("v" + version, number=2) for version in (self.new, self.later)]
        write(os.path.join(self.base, "gh.json"), json.dumps({
            "login": login, "ci": ci or [[run("main")]], "release": release or [tags]}))

    def gh_calls(self):
        """Return the argument lists of all calls of gh."""
        path = os.path.join(self.base, "gh.log")
        return [json.loads(line) for line in read(path).splitlines()]

    def command(self, *args):
        """Return the command line of release.py for the tree."""
        return [sys.executable, "-B", os.path.join(SOURCE, "tools", "release", "release.py"),
                "--root", self.root] + list(args)

    def release(self, *args, stdin=subprocess.DEVNULL, text=None):
        """Run release.py without a terminal."""
        options = {"input": text} if text is not None else {"stdin": stdin}
        result = subprocess.run(self.command(*args), env=self.env, capture_output=True,
                                encoding="utf-8", check=False, timeout=LIMIT, **options)
        return Result(result.returncode, result.stdout, result.stderr)

    def create(self, answer="y\n", version=None, typed="", then=()):
        """Run "create" on a terminal and type the answer to the question.

        typed is there from the start; then has pairs of a text to wait for and an input.
        """
        inputs = [(QUESTION, answer)] + list(then) if answer else list(then)
        paths = [os.path.join(self.base, name) for name in ("stdout", "stderr")]
        for path in paths:
            write(path, "")
        command = self.command("create", "--interval", "0", version or self.new)
        pid, terminal = pty.fork()
        if pid == 0:
            try:
                for number, path in enumerate(paths, 1):
                    os.dup2(os.open(path, os.O_WRONLY | os.O_APPEND), number)
                os.execve(command[0], command, self.env)
            finally:
                os._exit(127)
        try:
            os.write(terminal, typed.encode())
            deadline = time.monotonic() + LIMIT
            while True:
                done, status = os.waitpid(pid, os.WNOHANG)
                if done:
                    break
                if inputs and inputs[0][0] in read(paths[1]):
                    os.write(terminal, inputs.pop(0)[1].encode())
                if time.monotonic() > deadline:
                    os.kill(pid, 9)
                    os.waitpid(pid, 0)
                    self.fail("time limit: " + read(paths[1]))
                time.sleep(0.01)
        finally:
            os.close(terminal)
        return Result(os.waitstatus_to_exitcode(status), read(paths[0]), read(paths[1]))

    def state(self):
        """Return all that a refused release must not change."""
        return (self.head(), self.git("status", "--porcelain"), self.git("tag"),
                self.git("diff", "HEAD"), self.origin())

    def assert_published(self, result, version=None):
        """Expect a complete release of HEAD."""
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout, "")
        self.assertIn("published: https://example.org/releases/v" + (version or self.new),
                      result.stderr)
        self.assertEqual(self.origin()["refs/heads/main"], self.head())
        self.assertEqual(self.origin_tag(version), self.head())
        self.assertEqual(self.git("status", "--porcelain"), "")

    def assert_refused(self, messages, before, result=None):
        """Expect a stop without a question, with the messages and without a change."""
        result = result or self.create()
        self.assertEqual(result.returncode, 1, result.stderr)
        for message in messages:
            self.assertIn(message, result.stderr)
        self.assertNotIn(QUESTION, result.stderr)
        self.assertEqual(self.state(), before, result.stderr)


class FilesTest(ReleaseTest):
    """What the release commit changes."""

    def test_all_files(self):
        for name, pattern, text in (
                (FEDORA_SPEC, r"^Release:.*$", "Release:        3%{?dist}"),
                (ROSA_SPEC, r"^Release:.*$", "Release:\t4")):
            self.change(name, pattern, text)
        before = self.commit("later packages")
        leap = self.text(OPENSUSE_SPEC)
        old = {name: self.text(name) for name in FILES}
        self.assert_published(self.create())

        self.assertEqual(self.git("log", "-1", "--format=%B"), "chore: release " + self.new)
        self.assertEqual(self.git("rev-parse", "HEAD~1"), before)
        self.assertEqual(
            sorted(self.git("diff", "--name-only", "HEAD~1").splitlines()),
            sorted(name for name in FILES if name != DESKTOP))

        title, _, rest = self.text("ChangeLog").partition("\n")
        match = re.fullmatch(re.escape(self.new) + r" \(([0-9]+)-([A-Z][a-z]{2})-([0-9]{4})\)",
                             title)
        self.assertTrue(match, title)
        self.assertEqual(rest, old["ChangeLog"].partition("\n")[2])
        day, month, year = match.groups()
        date = "%s-%s-%s" % (day, month, year)
        months = "Jan Feb Mar Apr May Jun Jul Aug Sep Oct Nov Dec".split()
        iso = datetime.date(int(year), months.index(month) + 1, int(day))
        weekday = "Mon Tue Wed Thu Fri Sat Sun".split()[iso.weekday()]

        news = "KScope2 %s (%s)" % (self.new, date)
        self.assertEqual(self.text("NEWS").splitlines(), [news, "=" * len(news)]
                         + old["NEWS"].splitlines()[2:])
        self.assertIn("project(kscope2 VERSION %s " % self.new, self.text("CMakeLists.txt"))

        releases = ElementTree.fromstring(self.text(METAINFO)).findall("releases/release")
        self.assertEqual(releases[0].attrib, {"version": self.new, "date": iso.isoformat()})
        self.assertEqual(releases[0].find("description/p").text,
                         "Files with <a> & b are shown.")
        self.assertEqual(releases[1].get("version"), self.old)
        self.assertIn("  <releases>\n"
                      '    <release version="%s" date="%s">\n'
                      "      <description>\n"
                      "        <p>Files with &lt;a&gt; &amp; b are shown.</p>\n"
                      "      </description>\n"
                      "    </release>\n"
                      '    <release version="%s"' % (self.new, iso, self.old),
                      self.text(METAINFO))

        fedora = self.text(FEDORA_SPEC)
        self.assertIn("\nVersion:        %s\nRelease:        1%%{?dist}\n" % self.new, fedora)
        self.assertIn("\n%%changelog\n* %s %s %02d %s %s - %s-1\n- Update to version %s\n\n* "
                      % (weekday, month, int(day), year, PACKAGER, self.new, self.new), fedora)
        self.assertIn("\nVersion:\t%s\nRelease:\t1\n" % self.new, self.text(ROSA_SPEC))
        self.assertEqual(self.text(OPENSUSE_SPEC), leap.replace(
            "Version:        " + self.old, "Version:        " + self.new))

        self.assertRegex(self.text(OPENSUSE_CHANGES), re.compile(
            r"\A-{67}\n[A-Z][a-z]{2} [A-Z][a-z]{2} [ 0-9]\d \d\d:\d\d:\d\d UTC \d{4} - %s\n\n"
            r"- Update to version %s\n\n%s\Z" % (re.escape(PACKAGER), re.escape(self.new),
                                               re.escape(old[OPENSUSE_CHANGES]))))
        self.assertRegex(self.text(DEBIAN_CHANGELOG), re.compile(
            r"\Akscope2 \(%s-1\) unstable; urgency=medium\n\n  \* New upstream version\.\n\n"
            r" -- %s  %s, %02d %s %s \d\d:\d\d:\d\d [+-]\d{4}\n\n%s\Z" % (
                re.escape(self.new), re.escape(PACKAGER), weekday, int(day), month, year,
                re.escape(old[DEBIAN_CHANGELOG]))))
        self.assertEqual(self.text(TEMPLATE), self.new + "\n")

    def test_long_paragraph(self):
        words = "Every word of this well-known sentence stays in the text. " * 5
        self.unreleased(news=words + "\n")
        self.commit("texts")
        self.assert_published(self.create())
        release = ElementTree.fromstring(self.text(METAINFO)).find("releases/release")
        self.assertEqual(" ".join(release.find("description/p").text.split()), words.strip())
        lines = self.text(METAINFO).partition("<releases>")[2].partition("</release>")[0]
        self.assertLessEqual(max(map(len, lines.splitlines())), 82)

    def test_other_locale(self):
        self.env.update({"LC_ALL": "ru_RU.UTF-8", "LANG": "ru_RU.UTF-8", "LANGUAGE": "ru"})
        self.assert_published(self.create())
        for name in ("ChangeLog", "NEWS", DEBIAN_CHANGELOG):
            self.assertTrue(self.text(name).partition("\n\n")[0].isascii(), name)

    def test_second_release(self):
        """From x.9.0 to x.10.0, which is lower as a text."""
        self.assert_published(self.create())
        first = self.head()
        self.unreleased("* New: Three\n", "Next.\n")
        self.commit("next")
        self.assert_published(self.create(version=self.later), self.later)
        self.assertEqual(self.origin_tag(self.new), first)
        self.assertEqual(self.release("notes", self.later).stdout, "* New: Three\n")
        self.assert_refused(["version %s is lower than %s" % (
            self.new.replace(".9.0", ".9.5"), self.later)], self.state(),
            self.create(version=self.new.replace(".9.0", ".9.5")))


class StatesTest(ReleaseTest):
    """The states from which "create" goes on."""

    def test_tag_on_origin(self):
        """Whatever the tree looks like, it only waits for the Release run."""
        self.assert_published(self.create())
        tag = self.head()
        self.answers(ci=["fail"], release=[[run("v" + self.new, commit=tag)]])
        later = self.commit("not pushed")
        write(self.path("NEWS"), "changed\n")
        self.git("checkout", "-q", "-b", "other")
        before = self.state()
        result = self.create()
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertNotIn(QUESTION, result.stderr)
        self.assertIn("published: ", result.stderr)
        self.assertEqual(self.state(), before)
        self.assertNotIn(later, self.origin().values())

    def test_annotated_tag_on_origin(self):
        self.git("tag", "-a", "-m", "text", "v" + self.new)
        self.git("push", "-q", "origin", "v" + self.new)
        self.answers(release=[[run("v" + self.new, commit=self.head())]])
        before = self.state()
        result = self.create()
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(self.state(), before)

    def test_similar_tags_on_origin(self):
        self.git("tag", "old/v" + self.new)
        self.git("tag", "v%s.1" % self.new)
        self.git("push", "-q", "origin", "--tags")
        self.assert_published(self.create())

    def test_steps_and_question(self):
        result = self.create()
        self.assert_published(result)
        numbers = re.findall(r"\[release\] step (\d)/9: ", result.stderr)
        self.assertEqual(numbers, list("123456789"))
        question = result.stderr.partition("step 4/9")[2].partition(QUESTION)[0]
        for text in ("commits to push to origin main:", "chore: release " + self.new,
                     "the tag v%s is pushed to origin, too" % self.new,
                     "publishes the release at once"):
            self.assertIn(text, question)
        self.assertNotIn("step 5/9", question)

    def test_lightweight_tag_in_spite_of_settings(self):
        self.git("config", "tag.gpgSign", "true")
        self.assert_published(self.create())

    def test_release_commit_not_pushed(self):
        self.assertEqual(self.create("n\n").returncode, 1)
        commit = self.head()
        self.assert_published(self.create())
        self.assertEqual(self.head(), commit)

    def test_later_commits_on_the_release_commit(self):
        self.create("n\n")
        self.commit("fix: something")
        result = self.create()
        self.assert_published(result)
        self.assertIn("fix: something\n", result.stderr)

    def test_ci_failed_then_fixed(self):
        self.answers(ci=[[run("main", conclusion="failure")]])
        self.assertEqual(self.create().returncode, 1)
        self.assertIsNone(self.origin_tag())
        pushed = self.head()
        self.commit("fix: the build")
        self.answers(ci=[[run("main", conclusion="failure", commit=pushed),
                          run("main", number=2, commit=self.head())]])
        self.assert_published(self.create())

    def test_pushed_with_ci(self):
        """Running, not started and passed: each run asks once."""
        for ci in ([[run("main", "in_progress")], [run("main")]], [[], [], [run("main")]],
                   [[run("main")]]):
            with self.subTest(ci=ci):
                self.setUp()
                self.create("n\n")
                self.git("push", "-q", "origin", "main")
                self.answers(ci=ci)
                result = self.create()
                self.assert_published(result)
                self.assertEqual(result.stderr.count(QUESTION), 1)
                self.assertIn("no commits to push", result.stderr)

    def test_pushed_and_ci_failed(self):
        self.create("n\n")
        self.git("push", "-q", "origin", "main")
        for conclusion in ("failure", "cancelled", "timed_out"):
            with self.subTest(conclusion=conclusion):
                self.answers(ci=[[run("main", conclusion=conclusion, number=7)]])
                self.assert_refused(["the CI did not pass (%s)" % conclusion,
                                     "gh run rerun 7 --failed", "to add a fix"], self.state())

    def test_newest_run_counts(self):
        self.create("n\n")
        self.git("push", "-q", "origin", "main")
        self.answers(ci=[[run("main", conclusion="cancelled"), run("main", number=2)]])
        self.assert_published(self.create())

    def test_local_tag(self):
        self.create("n\n")
        self.git("tag", "v" + self.new)
        self.assert_published(self.create())

    def test_unreleased_entry_after_the_release_commit(self):
        self.create("n\n")
        self.change("ChangeLog", r"\A", "Unreleased\n\n* Fixed: Late\n\n")
        self.commit("fix: late")
        self.assert_refused(['ChangeLog: the section "Unreleased" has no version yet'],
                            self.state())

    def test_bad_notes_after_the_release_commit(self):
        self.create("n\n")
        self.change("ChangeLog", r"^\* New: One$", "Text\n* New: One")
        self.commit("docs: text")
        self.assert_refused(["does not start with an entry"], self.state())

    def test_different_versions_after_the_release_commit(self):
        self.create("n\n")
        self.change(ROSA_SPEC, r"^Version:.*$", "Version: 0.1")
        self.commit("wrong")
        self.assert_refused(["different versions"], self.state())


class RefusalsTest(ReleaseTest):
    """States that stop before any change."""

    def test_wrong_branch(self):
        self.git("checkout", "-q", "-b", "other")
        self.assert_refused(["the branch is other, not main"], self.state())
        self.git("checkout", "-q", "--detach")
        self.assert_refused(["the branch is detached, not main"], self.state())

    def test_changed_and_untracked_files(self):
        write(self.path("new.txt"), "")
        self.assert_refused(["not committed", "new.txt"], self.state())
        os.remove(self.path("new.txt"))
        self.change("NEWS", "shown", "seen")
        self.assert_refused(["not committed", "NEWS"], self.state())

    def test_behind_origin(self):
        self.commit("of somebody else")
        self.git("push", "-q", "origin", "main")
        self.git("reset", "-q", "--hard", "HEAD~1")
        self.assert_refused(["has commits that are not here"], self.state())

    def test_versions(self):
        for version, message in (("1.2", "is not <n>.<n>.<n>"), ("v9.9.9", "is not <n>"),
                                 ("9.9.9-rc1", "is not <n>"), ("0.9.9", "is lower than"),
                                 ("09.9.9", "leading zeros"), ("9.09.9", "leading zeros"),
                                 ("9.9.00", "leading zeros")):
            with self.subTest(version=version):
                self.assert_refused([message], self.state(), self.create(version=version))

    def test_texts(self):
        for entries, news, message in (
                ("", "Text.\n", 'ChangeLog: the section "Unreleased" has no entry'),
                ("* New: One\n", "", "NEWS: no text below the title"),
                ("* New: One\n", "- One\n- Two\n", "NEWS: the first paragraph has a list"),
                ("* New: One\n", "Text:\n- One\n", "NEWS: the first paragraph has a list")):
            with self.subTest(message=message):
                self.unreleased(entries, news)
                self.commit("texts")
                self.assert_refused([message], self.state())

    def test_text_above_the_first_entry(self):
        """Only notes() finds this, after the files are written."""
        self.unreleased("Text\n* New: One\n")
        self.commit("texts")
        self.assert_refused(["does not start with an entry", "all files are restored"],
                            self.state())

    def test_no_unreleased(self):
        self.change("ChangeLog", r"\AUnreleased$", "%s (?)" % self.old)
        self.change("NEWS", r"\A.*$", "KScope2 %s (?)" % self.old)
        self.commit("texts")
        self.assert_refused(['ChangeLog: the first line is not "Unreleased"',
                             'NEWS: the first line is not "KScope2 Unreleased"'], self.state())

    def test_unexpected_form_of_a_file(self):
        self.change(ROSA_SPEC, r"^Release:.*$", "Release: %{rel}")
        self.change(METAINFO, r"^ *<releases>$", "<releases><!-- -->")
        self.commit("forms")
        self.assert_refused(["%s: expected" % ROSA_SPEC, "%s: expected" % METAINFO],
                            self.state())

    def test_no_login(self):
        self.answers(login=False)
        self.assert_refused(["gh auth login"], self.state())

    def test_no_user(self):
        write(os.path.join(self.base, "home", ".gitconfig"), "[user]\n\tname = A\n")
        self.assert_refused(["git has no user.email"], self.state())

    def test_foreign_tag(self):
        self.git("tag", "v" + self.new)
        self.assert_refused(["the local tag v%s is on another commit" % self.new],
                            self.state())
        self.git("tag", "-d", "v" + self.new)
        self.create("n\n")
        self.git("tag", "v" + self.new, "HEAD~1")
        self.assert_refused(["the local tag v%s is on another commit" % self.new],
                            self.state())

    def test_all_problems_at_once(self):
        self.unreleased("", "")
        self.commit("texts")
        self.git("checkout", "-q", "-b", "other")
        write(self.path("new.txt"), "")
        self.assert_refused(["the branch is other", "new.txt", "has no entry", "no text"],
                            self.state())


class PermissionTest(ReleaseTest):
    """Only a clear yes pushes."""

    def assert_kept(self, result, before):
        """Expect a commit that is not pushed, and the way on and back."""
        self.assertEqual(result.returncode, 1, result.stderr)
        self.assertEqual(self.origin(), before)
        self.assertEqual(self.git("tag"), "")
        self.assertEqual(self.git("log", "-1", "--format=%s"), "chore: release " + self.new)
        self.assertEqual(self.git("status", "--porcelain"), "")
        self.assertIn("run the same command again", result.stderr)
        self.assertIn("git reset --hard HEAD~1", result.stderr)

    def test_no(self):
        for answer in ("n\n", "\n", "yes please\n", "\x04", CTRL_C):
            with self.subTest(answer=answer):
                self.setUp()
                before = self.origin()
                self.assert_kept(self.create(answer), before)

    def test_yes(self):
        for answer in ("yes\n", "Y\n"):
            with self.subTest(answer=answer):
                self.setUp()
                self.assert_published(self.create(answer))

    def test_typed_before_the_question(self):
        before = self.origin()
        self.assert_kept(self.create("\n", typed="y\n"), before)

    def test_no_terminal(self):
        for text in (None, "y\n"):
            with self.subTest(text=text):
                self.setUp()
                before = self.origin()
                result = self.release("create", "--interval", "0", self.new, text=text)
                self.assert_kept(result, before)
                self.assertIn("no terminal", result.stderr)

    def test_undo_below_later_commits(self):
        self.create("n\n")
        commit = self.head()[:10]
        self.commit("fix: later")
        result = self.create("n\n")
        self.assertIn("git rebase --onto %s~1 %s" % (commit, commit), result.stderr)


class FailuresTest(ReleaseTest):
    """Failures and Ctrl+C on the way."""

    def messages(self, mode):
        """Set what the script for the catalogues does."""
        write(os.path.join(self.base, "messages"), mode)

    def test_messages_fail(self):
        for mode, message in (("fail", "failed with status 1"),
                              ("missing", "a tool of gettext is missing")):
            with self.subTest(mode=mode):
                self.messages(mode)
                self.assert_refused([message, "all files are restored"], self.state())

    def test_commit_fails(self):
        hook = os.path.join(self.root, ".git", "hooks", "pre-commit")
        write(hook, "#!/bin/sh\necho refused >&2\nexit 1\n")
        os.chmod(hook, 0o755)
        self.assert_refused(["refused", "all files are restored"], self.state())

    def test_interrupted_update(self):
        self.messages("wait")
        before = self.state()
        result = self.create(None, then=[("messages.sh waits", CTRL_C)])
        self.assertEqual(result.returncode, 130, result.stderr)
        self.assertIn("all files are restored", result.stderr)
        self.assertEqual(self.state(), before)

    def test_interrupted_wait(self):
        self.answers(ci=[[run("main", "in_progress")]])
        before = self.state()
        self.create("n\n")
        self.git("push", "-q", "origin", "main")
        result = self.create(then=[("in_progress", CTRL_C)])
        self.assertEqual(result.returncode, 130, result.stderr)
        self.assertIn("the same command continues", result.stderr)
        self.assertNotEqual(self.head(), before[0])
        self.assertIsNone(self.origin_tag())
        self.answers()
        self.assert_published(self.create())

    def test_ci_does_not_pass(self):
        for conclusion in ("failure", "cancelled", "skipped"):
            with self.subTest(conclusion=conclusion):
                self.setUp()
                self.answers(ci=[[], [run("main", "queued")], [run("main", "in_progress")],
                                 [run("main", conclusion=conclusion)]])
                result = self.create()
                self.assertEqual(result.returncode, 1, result.stderr)
                self.assertIn("gh run rerun 1 --failed", result.stderr)
                self.assertEqual(result.stderr.count("run 1: in_progress"), 1)
                self.assertEqual(self.origin()["refs/heads/main"], self.head())
                self.assertIsNone(self.origin_tag())
                self.assertEqual(self.git("tag"), "")

    def test_no_run_appears(self):
        self.answers(ci=[[run("feature")]])
        result = self.create()
        self.assertEqual(result.returncode, 1, result.stderr)
        self.assertIn("no run of ci.yml", result.stderr)
        self.assertEqual(sum(call[:2] == ["run", "list"] for call in self.gh_calls()), 10)
        self.assertIsNone(self.origin_tag())

    def test_gh_fails_for_a_while(self):
        self.answers(ci=["fail"] * 2 + [[run("main", "queued")]] + ["fail"] * 5
                     + [[run("main")]])
        self.assert_published(self.create())

    def test_gh_keeps_failing(self):
        self.answers(ci=["fail"])
        result = self.create()
        self.assertEqual(result.returncode, 1, result.stderr)
        self.assertIn("error connecting to api.github.com", result.stderr)
        self.assertIsNone(self.origin_tag())

    def test_push_rejected(self):
        hook = os.path.join(self.base, "origin", "hooks", "pre-receive")
        write(hook, "#!/bin/sh\nexit 1\n")
        os.chmod(hook, 0o755)
        before = self.origin()
        result = self.create()
        self.assertEqual(result.returncode, 1, result.stderr)
        self.assertIn("git push origin", result.stderr)
        self.assertEqual(self.origin(), before)
        os.remove(hook)
        self.assert_published(self.create())

    def test_release_fails(self):
        self.answers(release=[[run("v" + self.new, conclusion="failure", number=5)]])
        result = self.create()
        self.assertEqual(result.returncode, 1, result.stderr)
        self.assertIn("gh run rerun 5 --failed", result.stderr)
        self.assertNotIn("published", result.stderr)
        self.answers()
        self.assert_published(self.create())


class CiRunTest(ReleaseTest):
    """The command for the Release workflow."""

    def assert_none(self, message):
        """Expect no id and a message."""
        result = self.release("ci-run", "HEAD")
        self.assertEqual(result.returncode, 1, result.stderr)
        self.assertEqual(result.stdout, "")
        self.assertIn(message, result.stderr)

    def test_success(self):
        self.answers(ci=[[run("main", conclusion="failure", commit=self.head()),
                          run("main", number=42, commit=self.head())]])
        self.git("tag", "-a", "-m", "text", "annotated")
        for commit in ("HEAD", self.head()[:8], "annotated"):
            with self.subTest(commit=commit):
                result = self.release("ci-run", commit)
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertEqual(result.stdout, "42\n")
                self.assertIn("https://example.org/42", result.stderr)

    def test_others(self):
        for ci, message in (
                ([], "no CI run"), ([run("feature")], "no CI run"),
                ([run("main", "in_progress")], "still running"),
                ([run("main", conclusion="failure")], "did not pass (failure)"),
                ([run("main", conclusion="cancelled")], "did not pass (cancelled)"),
                ("fail", "error connecting to api.github.com")):
            with self.subTest(message=message):
                self.answers(ci=[ci])
                self.assert_none(message)

    def test_unknown_commit(self):
        result = self.release("ci-run", "unknown")
        self.assertEqual((result.returncode, result.stdout), (1, ""))

    def test_debug(self):
        self.assertNotIn("debug:", self.release("ci-run", "HEAD").stderr)
        self.env["KSCOPE_RELEASE_DEBUG"] = "1"
        self.assertIn("debug: run: gh run list", self.release("ci-run", "HEAD").stderr)


if __name__ == "__main__":
    if len(sys.argv) != 2 or not os.path.isdir(sys.argv[1]):
        sys.stderr.write("usage: check-release-create.py <source-dir>\n")
        sys.exit(1)
    if shutil.which("git") is None:
        sys.stderr.write("[release] missing tool: git\n")
        sys.exit(2)
    SOURCE = os.path.abspath(sys.argv.pop())
    unittest.main()
