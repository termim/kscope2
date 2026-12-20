#!/usr/bin/env python3
#
# check-i18n-tools.py - test the translation tools in tools/i18n/.
#
# Usage:
#   tests/check-i18n-tools.py <source-dir>
#
# Tests desktop_i18n.py (extract, merge, check) with the files in
# tests/fixtures/i18n/, and the init, stats and check modes of messages.sh on a copy
# of the source tree in a temporary directory. The source tree is never changed.
#
# Exit status: 0 if every test passes, 1 if one fails or on bad usage, 2 if a
# gettext tool is missing (CTest reports the test as skipped).

"""Test tools/i18n/desktop_i18n.py and the init/stats modes of messages.sh."""

import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest

sys.dont_write_bytecode = True  # no __pycache__ in the source tree

SOURCE = None
TOOLS = ("msgfmt", "msginit", "msgmerge", "xgettext", "msgcat", "msgattrib")
FIXTURES = ("test.desktop", "test.metainfo.xml", os.path.join("de", "kscope2.po"))
STATS = re.compile(r"^(?P<lang>\S+): (?P<t>\d+) translated, (?P<f>\d+) fuzzy, "
                   r"(?P<u>\d+) untranslated \((?P<p>\d+)%\)$")


def run(args, cwd):
    """Run a command; return the CompletedProcess with text output."""
    return subprocess.run(args, cwd=cwd, capture_output=True, text=True)


def read(path):
    """Return the contents of a UTF-8 file."""
    with open(path, encoding="utf-8") as f:
        return f.read()


class DesktopI18nTest(unittest.TestCase):
    """desktop_i18n.py on the fixture desktop entry, metainfo and catalogue."""

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.dir = self.tmp.name
        fixtures = os.path.join(SOURCE, "tests", "fixtures", "i18n")
        for name in FIXTURES:
            os.makedirs(os.path.dirname(os.path.join(self.dir, name)), exist_ok=True)
            shutil.copy(os.path.join(fixtures, name), os.path.join(self.dir, name))

    def tearDown(self):
        self.tmp.cleanup()

    def helper(self, *args):
        """Run desktop_i18n.py with the given arguments in the temporary directory."""
        script = os.path.join(SOURCE, "tools", "i18n", "desktop_i18n.py")
        return run([sys.executable, "-I", script] + list(args), self.dir)

    def merge(self):
        result = self.helper("merge", "test.desktop", "test.metainfo.xml", "de/kscope2.po")
        self.assertEqual(result.returncode, 0, result.stderr)
        return result

    def test_extract(self):
        result = self.helper("extract", "out.cpp", "test.desktop", "test.metainfo.xml")
        self.assertEqual(result.returncode, 0, result.stderr)
        lines = read(os.path.join(self.dir, "out.cpp")).splitlines()
        calls = [line for line in lines if not line.startswith("//")]
        self.assertEqual(calls, [
            'i18nc("desktop entry GenericName", "Source editor");',
            'i18nc("desktop entry Comment", "Edits sources");',
            'i18nc("desktop entry Keywords", "source;editor;");',
            'i18nc("AppStream summary", "Edits sources");',
            'i18nc("AppStream description", "Test edits sources of C & C++ projects.");',
            'i18nc("AppStream description", "Queries");',
            'i18nc("AppStream description", "Call graphs");',
        ])
        # No line numbers: the translations written by merge would move them
        comments = [line for line in lines if line.startswith("//")]
        self.assertEqual(comments, ["// i18n: file: test.desktop"] * 3 +
                         ["// i18n: file: test.metainfo.xml"] * 4)

    def test_merge(self):
        self.merge()
        desktop = read(os.path.join(self.dir, "test.desktop"))
        self.assertIn("GenericName=Source editor\nGenericName[de]=Quelltexteditor\n"
                      "GenericName[fr]=Editeur\n", desktop)
        self.assertNotIn("Comment[de]", desktop)
        self.assertNotIn("Keywords[de]", desktop)

        metainfo = read(os.path.join(self.dir, "test.metainfo.xml"))
        self.assertIn('  <summary>Edits sources</summary>\n'
                      '  <summary xml:lang="de">Bearbeitet Quelltexte</summary>\n',
                      metainfo)
        self.assertIn('    projects.</p>\n'
                      '    <p xml:lang="de">Test bearbeitet Quelltexte von C- &amp; '
                      'C++-Projekten.</p>\n', metainfo)
        self.assertIn('      <li>Queries</li>\n'
                      '      <li xml:lang="de">Abfragen</li>\n'
                      '      <li>Call graphs</li>\n    </ul>', metainfo)
        original = read(os.path.join(SOURCE, "tests", "fixtures", "i18n",
                                     "test.metainfo.xml"))
        self.assertEqual(metainfo[metainfo.index("<releases>"):],
                         original[original.index("<releases>"):])

    def test_merge_idempotent(self):
        self.merge()
        first = [read(os.path.join(self.dir, n)) for n in FIXTURES[:2]]
        self.merge()
        second = [read(os.path.join(self.dir, n)) for n in FIXTURES[:2]]
        self.assertEqual(first, second)

    def test_check(self):
        self.merge()
        args = ("check", "test.desktop", "test.metainfo.xml", "de/kscope2.po")
        result = self.helper(*args)
        self.assertEqual(result.returncode, 0, result.stderr)

        po = os.path.join(self.dir, "de", "kscope2.po")
        with open(po, "w", encoding="utf-8") as f:
            f.write(read(os.path.join(SOURCE, "tests", "fixtures", "i18n", "de",
                                      "kscope2.po")).replace("Abfragen", "Anfragen"))
        before = [read(os.path.join(self.dir, n)) for n in FIXTURES[:2]]
        result = self.helper(*args)
        self.assertEqual(result.returncode, 1)
        self.assertIn("run tools/i18n/messages.sh merge", result.stderr)
        self.assertEqual(before, [read(os.path.join(self.dir, n)) for n in FIXTURES[:2]])

    def test_keywords_without_semicolon(self):
        result = self.merge()
        self.assertIn("de: Keywords translation must end with ';'", result.stderr)

    def test_validators(self):
        self.merge()
        if shutil.which("desktop-file-validate"):
            result = run(["desktop-file-validate", "test.desktop"], self.dir)
            self.assertEqual((result.returncode, result.stdout + result.stderr), (0, ""))
        if shutil.which("appstreamcli"):
            result = run(["appstreamcli", "validate", "--no-net", "test.metainfo.xml"],
                         self.dir)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        if not (shutil.which("desktop-file-validate") or shutil.which("appstreamcli")):
            self.skipTest("no validator installed")

    def test_bad_usage(self):
        self.assertEqual(self.helper().returncode, 1)
        self.assertEqual(self.helper("merge").returncode, 1)


class MessagesShTest(unittest.TestCase):
    """The init, stats and check modes of messages.sh on a copy of the tree."""

    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.tree = cls.tmp.name
        shutil.copy(os.path.join(SOURCE, "CMakeLists.txt"), cls.tree)
        for name in (os.path.join("tools", "i18n"), "po", "src"):
            shutil.copytree(os.path.join(SOURCE, name), os.path.join(cls.tree, name),
                            ignore=shutil.ignore_patterns("images", "__pycache__"))

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def messages(self, *args):
        script = os.path.join(self.tree, "tools", "i18n", "messages.sh")
        return run(["bash", script] + list(args), self.tree)

    def po_dirs(self):
        return sorted(os.listdir(os.path.join(self.tree, "po")))

    def test_init(self):
        result = self.messages("init", "de")
        try:
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertIn("created po/de/kscope2.po", result.stderr)
            text = read(os.path.join(self.tree, "po", "de", "kscope2.po"))
            self.assertIn('"Language: de\\n"', text)
            self.assertIn("charset=UTF-8", text)
            self.assertIn('"Plural-Forms:', text)
            check = run(["msgfmt", "--check", "-o", os.devnull, "po/de/kscope2.po"],
                        self.tree)
            self.assertEqual(check.returncode, 0, check.stderr)
        finally:
            shutil.rmtree(os.path.join(self.tree, "po", "de"), ignore_errors=True)

    def test_init_existing(self):
        path = os.path.join(self.tree, "po", "zh_CN", "kscope2.po")
        before = read(path)
        result = self.messages("init", "zh_CN")
        self.assertEqual(result.returncode, 1)
        self.assertIn("po/zh_CN/kscope2.po exists", result.stderr)
        self.assertEqual(read(path), before)

    def test_init_bad_name(self):
        before = self.po_dirs()
        for args in (("init", "../x"), ("init", "DE"), ("init",), ("init", "de", "stats")):
            result = self.messages(*args)
            self.assertEqual(result.returncode, 1, args)
            self.assertEqual(self.po_dirs(), before, args)

    def test_stats(self):
        result = self.messages("stats")
        self.assertEqual(result.returncode, 0, result.stderr)
        lines = result.stdout.splitlines()
        matches = [STATS.match(line) for line in lines]
        self.assertTrue(all(matches), lines)
        langs = [m.group("lang") for m in matches]
        self.assertEqual(langs, sorted(langs))
        self.assertIn("zh_CN", langs)
        pot = read(os.path.join(self.tree, "po", "kscope2.pot"))
        total = len(re.findall(r"^msgid ", pot, re.M)) - 1
        for m in matches:
            self.assertEqual(int(m.group("t")) + int(m.group("f")) + int(m.group("u")),
                             total, m.group(0))

    def test_check_includes_desktop(self):
        path = os.path.join(self.tree, "src", "io.github.termim.kscope2.desktop")
        before = read(path)
        try:
            # At the end, so that the line numbers in the template stay the same
            with open(path, "w", encoding="utf-8") as f:
                f.write(before + "Comment[zh_CN]=X\n")
            result = self.messages("check")
            self.assertEqual(result.returncode, 1)
            self.assertIn("desktop entry or metainfo out of date", result.stderr)
        finally:
            with open(path, "w", encoding="utf-8") as f:
                f.write(before)


def main(argv):
    """Entry point: argv = [program, source-dir]."""
    global SOURCE
    if len(argv) != 2:
        sys.stderr.write("usage: check-i18n-tools.py <source-dir>\n")
        return 1
    for tool in TOOLS:
        if not shutil.which(tool):
            print("[i18n-tools] missing tool: %s" % tool)
            return 2
    SOURCE = os.path.abspath(argv[1])
    result = unittest.main(argv=[argv[0]], exit=False, verbosity=2).result
    return 0 if result.wasSuccessful() else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv))
