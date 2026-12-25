#!/usr/bin/env python3
#
# check-release.py - test tools/release/release.py and the versions of this source tree.
#
# Usage:
#   tests/check-release.py <source-dir>
#
# Checks that the files of the source tree agree about the version, then runs release.py
# on changed copies of these files in a temporary directory.
#
# Exit status: 0 if every test passes, 1 if one fails or on bad usage.

"""Test tools/release/release.py."""

import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest

SOURCE = None
METAINFO = os.path.join("src", "io.github.termim.kscope2.metainfo.xml")
FEDORA_SPEC = os.path.join("packaging", "fedora", "kscope2.spec")
OPENSUSE_SPEC = os.path.join("packaging", "opensuse", "kscope2.spec")
OPENSUSE_CHANGES = os.path.join("packaging", "opensuse", "kscope2.changes")
ROSA_SPEC = os.path.join("packaging", "rosa", "kscope2.spec")
DEBIAN_CHANGELOG = os.path.join("packaging", "debian", "changelog")
FILES = ("CMakeLists.txt", "ChangeLog", "NEWS", METAINFO, FEDORA_SPEC, OPENSUSE_SPEC,
         OPENSUSE_CHANGES, ROSA_SPEC, DEBIAN_CHANGELOG)


def release(*args, root=None):
    """Run release.py on a source tree; return the CompletedProcess with text output."""
    return subprocess.run(
        [sys.executable, "-B", os.path.join(SOURCE, "tools", "release", "release.py"),
         "--root", root or SOURCE] + list(args),
        capture_output=True, encoding="utf-8")


class SourceTreeTest(unittest.TestCase):
    """The real files."""

    def test_versions_agree(self):
        result = release("check")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout, "")

    def test_notes_of_2_0_0(self):
        result = release("notes", "2.0.0")
        self.assertEqual(result.returncode, 0, result.stderr)
        lines = result.stdout.splitlines()
        self.assertTrue(all(line.startswith("* ") for line in lines))
        self.assertEqual(lines[0], "* New: KScope2 runs on Qt 6 and KDE Frameworks 6, with "
                         "the KTextEditor component as its editor. The versions for KDE 3 "
                         "end with 1.6.2")


class ChangedTreeTest(unittest.TestCase):
    """Copies of the files, set to version 3.1.4 of 5 March 2027."""

    # The line above each entry of kscope2.changes
    RULE = "-" * 67 + "\n"

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = self.tmp.name
        for name in FILES:
            os.makedirs(os.path.dirname(os.path.join(self.root, name)), exist_ok=True)
            shutil.copy(os.path.join(SOURCE, name), os.path.join(self.root, name))
        self.change("CMakeLists.txt", r"^project\(kscope2 VERSION [0-9.]+",
                    "project(kscope2 VERSION 3.1.4")
        self.change("ChangeLog", r"\A.*\n",
                    "3.1.4 (5-Mar-2027)\n\n* New: One <b> and *.c\n  and more\n"
                    "* Fixed: Two\n\n3.0.0 (1-Jan-2027)\n")
        self.change("NEWS", r"\A.*\n", "KScope2 3.1.4 (5-Mar-2027)\n")
        self.change(METAINFO, r"<releases>",
                    '<releases><release version="3.1.4" date="2027-03-05"/>')
        for name in (FEDORA_SPEC, OPENSUSE_SPEC, ROSA_SPEC):
            self.change(name, r"^Version:.*$", "Version:\t3.1.4")
        self.change(FEDORA_SPEC, r"^%changelog$",
                    "%changelog\n* Fri Mar 05 2027 A-B C <a-b@example.org> - 3.1.4-1\n- New\n")
        self.change(OPENSUSE_CHANGES, r"\A", self.RULE + "Fri Mar  5 10:00:00 UTC 2027 - A\n"
                    "\n- Update to version 3.1.4\n  * New\n\n")
        self.change(DEBIAN_CHANGELOG, r"\A", "kscope2 (3.1.4-1) unstable; urgency=medium\n"
                    "\n  * New.\n\n -- A <a@example.org>  Fri, 05 Mar 2027 10:00:00 +0000\n\n")

    def tearDown(self):
        self.tmp.cleanup()

    def change(self, name, pattern, text):
        """Replace the only match of a pattern in a file."""
        path = os.path.join(self.root, name)
        with open(path, encoding="utf-8") as f:
            old = f.read()
        new, count = re.subn(pattern, lambda match: text, old, flags=re.MULTILINE)
        self.assertEqual(count, 1, "%s: %s" % (name, pattern))
        with open(path, "w", encoding="utf-8") as f:
            f.write(new)

    def check_fails(self, args, *messages):
        """Expect that "check" fails and reports all the messages."""
        result = release("check", *args, root=self.root)
        self.assertEqual(result.returncode, 1, result.stderr)
        for message in messages:
            self.assertIn(message, result.stderr)

    def check_passes(self, *args):
        """Expect that "check" passes."""
        result = release("check", *args, root=self.root)
        self.assertEqual(result.returncode, 0, result.stderr)

    def test_complete_release(self):
        self.check_passes()
        self.check_passes("v3.1.4")

    def test_invalid_tags(self):
        for tag in ("v3.1", "3.1.4", "v3.1.4-rc1", "v3.1.4\n", "v3.1.4.0", "v3.01.4", ""):
            with self.subTest(tag=tag):
                self.check_fails([tag], "is not v<n>.<n>.<n>")

    def test_tag_of_another_version(self):
        self.check_fails(["v3.1.5"], "3.1.5 in the tag", "3.1.4 in NEWS")

    def test_each_file_is_compared(self):
        changes = {"CMakeLists.txt": r"VERSION 3\.1\.4", "ChangeLog": r"\A3\.1\.4",
                   "NEWS": r"\AKScope2 3\.1\.4", METAINFO: r'version="3\.1\.4"',
                   OPENSUSE_SPEC: r"^Version:\t3\.1\.4", ROSA_SPEC: r"^Version:\t3\.1\.4",
                   OPENSUSE_CHANGES: r"^- Update to version 3\.1\.4",
                   DEBIAN_CHANGELOG: r"\Akscope2 \(3\.1\.4"}
        for name, pattern in changes.items():
            with self.subTest(name=name):
                text = re.sub(r"\\A|\^|\\(?!t)", "", pattern).replace("\\t", "\t")
                self.change(name, pattern, text.replace("3.1.4", "3.1.5"))
                self.check_fails([], "different versions", "3.1.5 in " + name.replace(
                    os.sep, "/"))
                self.change(name, pattern.replace("4", "5"), text)
                self.check_passes()

    def test_both_versions_of_the_fedora_spec(self):
        self.change(FEDORA_SPEC, r"^Version:.*$", "Version: 3.1.5")
        self.check_fails([], "3.1.5 in packaging/fedora/kscope2.spec",
                         "3.1.4 in packaging/fedora/kscope2.spec %changelog")
        self.change(FEDORA_SPEC, r"^Version:.*$", "Version: 3.1.4")
        self.change(FEDORA_SPEC, r"3\.1\.4-1$", "3.1.5-1")
        self.check_fails([], "3.1.4 in packaging/fedora/kscope2.spec",
                         "3.1.5 in packaging/fedora/kscope2.spec %changelog")

    def test_later_release_of_a_package(self):
        self.change(FEDORA_SPEC, r"3\.1\.4-1$", "3.1.4-2")
        self.change(DEBIAN_CHANGELOG, r"\Akscope2 \(3\.1\.4-1\)", "kscope2 (3.1.4-2)")
        self.check_passes("v3.1.4")

    def test_debian_revision_of_a_distribution(self):
        # tools/ci/build.sh adds the suffix in its own copy, and accepts only a number
        for revision in ("2~deb13", "1.1", "1ubuntu1"):
            with self.subTest(revision=revision):
                self.change(DEBIAN_CHANGELOG, r"\Akscope2 \(3\.1\.4-[^)]+\)",
                            "kscope2 (3.1.4-%s)" % revision)
                self.check_fails([], "packaging/debian/changelog: the first line is not")

    def test_malformed_packaging_files(self):
        self.change(ROSA_SPEC, r"^Version:.*$", "Version: %{version}")
        self.change(FEDORA_SPEC, r"3\.1\.4-1$", "3.1.4")
        self.change(OPENSUSE_CHANGES, r"^- Update to version 3\.1\.4$", "- Update")
        self.change(DEBIAN_CHANGELOG, r"\A.*$", "kscope2 (3.1.4) unstable; urgency=medium")
        self.check_fails(["v3.1.4"], 'packaging/rosa/kscope2.spec: no "Version:',
                         "packaging/fedora/kscope2.spec: the %changelog does not start",
                         "packaging/opensuse/kscope2.changes: no",
                         "packaging/debian/changelog: the first line is not")

    def test_missing_packaging_file(self):
        os.remove(os.path.join(self.root, OPENSUSE_CHANGES))
        self.check_fails([], "packaging/opensuse/kscope2.changes: ")

    def test_unreleased_debian_package(self):
        self.change(DEBIAN_CHANGELOG, r"\Akscope2 \(3\.1\.4-1\) unstable; ",
                    "kscope2 (3.1.4-1) UNRELEASED; ")
        self.check_passes()
        self.check_fails(["v3.1.4"], "packaging/debian/changelog: the date is still open")

    def test_open_date(self):
        self.change("ChangeLog", r"\A.*$", "3.1.4 (?)")
        self.check_passes()
        self.check_fails(["v3.1.4"], "ChangeLog: the date is still open")
        self.change("NEWS", r"\A.*$", "KScope2 3.1.4 (?)")
        self.check_passes()
        self.check_fails(["v3.1.4"], "ChangeLog: the date is still open",
                         "NEWS: the date is still open")

    def unreleased(self, name, entries="* New: Three\n\n"):
        """Put a section "Unreleased" at the start of ChangeLog or NEWS."""
        if name == "ChangeLog":
            self.change(name, r"\A", "Unreleased\n\n" + entries)
        else:
            self.change(name, r"\A.*\n", "KScope2 Unreleased\n")

    def test_unreleased_changelog(self):
        self.unreleased("ChangeLog")
        result = release("check", root=self.root)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("ChangeLog: Unreleased, then version 3.1.4, date 5-Mar-2027",
                      result.stderr)
        self.assertIn("NEWS: version 3.1.4", result.stderr)
        self.check_fails(["v3.1.4"],
                         'ChangeLog: the section "Unreleased" has no version yet')

    def test_unreleased_news(self):
        self.unreleased("NEWS")
        result = release("check", root=self.root)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("[release] NEWS: Unreleased\n", result.stderr)
        self.check_fails(["v3.1.4"], 'NEWS: the section "Unreleased" has no version yet')

    def test_unreleased_in_both(self):
        self.unreleased("ChangeLog")
        self.unreleased("NEWS")
        self.check_passes()
        self.check_fails(["v3.1.4"],
                         'ChangeLog: the section "Unreleased" has no version yet',
                         'NEWS: the section "Unreleased" has no version yet')

    def test_unreleased_without_entries(self):
        self.unreleased("ChangeLog", "")
        self.check_passes()
        self.check_fails(["v3.1.4"],
                         'ChangeLog: the section "Unreleased" has no version yet')

    def test_unreleased_does_not_hide_differences(self):
        self.unreleased("ChangeLog")
        self.change("ChangeLog", r"^3\.1\.4 ", "3.1.5 ")
        self.check_fails([], "different versions", "3.1.5 in ChangeLog")

    def test_notes_below_unreleased(self):
        self.unreleased("ChangeLog")
        result = release("notes", "3.1.4", root=self.root)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout,
                         "* New: One \\<b> and \\*.c and more\n* Fixed: Two\n")
        self.assertEqual(release("notes", "Unreleased", root=self.root).returncode, 1)

    def test_missing_date(self):
        self.change("NEWS", r"\A.*$", "KScope2 3.1.4")
        self.check_fails([], "NEWS: the first line is not")
        self.check_fails(["v3.1.4"], "NEWS: the first line is not")

    def test_different_dates(self):
        self.change("NEWS", r"\A.*$", "KScope2 3.1.4 (6-Mar-2027)")
        for args in ([], ["v3.1.4"]):
            self.check_fails(args, "different dates", "2027-03-06 in NEWS",
                             "2027-03-05 in ChangeLog")

    def test_invalid_date(self):
        self.change("NEWS", r"\A.*$", "KScope2 3.1.4 (31-Feb-2027)")
        self.check_fails([], 'NEWS: invalid date "31-Feb-2027"')

    def test_all_problems_at_once(self):
        self.change("ChangeLog", r"\A.*$", "3.1.5 (?)")
        self.change("NEWS", r"\A.*$", "KScope2 3.1.4 (6-Mar-2027)")
        self.change(ROSA_SPEC, r"^Version:.*$", "Version: 3.1.6")
        self.change(DEBIAN_CHANGELOG, r"\Akscope2 \(3\.1\.4-1\) unstable; ",
                    "kscope2 (3.1.4-1) UNRELEASED; ")
        self.check_fails(["v3.1"], "is not v<n>.<n>.<n>", "ChangeLog: the date is still open",
                         "packaging/debian/changelog: the date is still open",
                         "different versions", "3.1.6 in packaging/rosa/kscope2.spec",
                         "different dates")

    def test_notes(self):
        result = release("notes", "3.1.4", root=self.root)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout,
                         "* New: One \\<b> and \\*.c and more\n* Fixed: Two\n")

    def test_notes_of_old_versions(self):
        with open(os.path.join(self.root, "ChangeLog"), "a", encoding="utf-8") as f:
            f.write("\n2.9.1 (9-Jan-2026)\n\n* New: Three\n* Fixed: Four\n"
                    "\n0.1 (3-Jul-2025)\n* First release\n* Last line\n")
        result = release("notes", "2.9.1", root=self.root)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout, "* New: Three\n* Fixed: Four\n")

        # The last section of the file, without an empty line after its title
        result = release("notes", "0.1", root=self.root)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout, "* First release\n* Last line\n")

    def test_notes_of_unknown_version(self):
        for version in ("3.1.5", "3.1", "3x1x4"):
            with self.subTest(version=version):
                result = release("notes", version, root=self.root)
                self.assertEqual(result.returncode, 1)
                self.assertEqual(result.stdout, "")
                self.assertIn("no section for version", result.stderr)


if __name__ == "__main__":
    if len(sys.argv) != 2 or not os.path.isdir(sys.argv[1]):
        sys.stderr.write("usage: check-release.py <source-dir>\n")
        sys.exit(1)
    SOURCE = os.path.abspath(sys.argv.pop())
    unittest.main()
