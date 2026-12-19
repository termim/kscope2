#!/usr/bin/env python3
#
# check-readme.py - check README.md, the landing page of the source tree.
#
# Usage:
#   tests/check-readme.py <source-dir>
#
# Checks that README.md exists and the plain-text README does not, that every local
# link and picture points to an existing file in the source tree (and, with an
# anchor, to a heading of that Markdown file), and that README.md shows at least one
# screenshot, all of them PNG files of the handbook in doc/en/.
# Problems are printed as "[readme] <file>:<line>: <problem>".
#
# Exit status: 0 if every check passes, 1 if any fails or on bad usage.

"""Check the links and screenshots of README.md."""

import importlib.util
import os
import sys

README = "README.md"
PLAIN = "README"
PICTURES = "doc/en/"


def load_handbook_check():
    """Return tests/check-handbook.py as a module (LINK, EXTERNAL, heading_anchors)."""
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "check-handbook.py")
    sys.dont_write_bytecode = True  # no __pycache__ in the source tree
    spec = importlib.util.spec_from_file_location("check_handbook", path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def read_lines(path):
    """Return the lines of a UTF-8 text file."""
    with open(path, encoding="utf-8") as f:
        return f.read().split("\n")


def report(problems):
    """Print the problems, one per line."""
    for problem in problems:
        print("[readme] %s" % problem)


def main(argv):
    """Entry point: argv = [source-dir]."""
    if len(argv) != 1 or not os.path.isdir(argv[0]):
        sys.stderr.write("usage: check-readme.py <source-dir>\n")
        return 1
    root = argv[0]
    handbook = load_handbook_check()
    problems, links, pictures = [], 0, 0

    if os.path.exists(os.path.join(root, PLAIN)):
        problems.append("README:0: the plain-text README is still present; "
                        "only README.md is kept")
    if not os.path.isfile(os.path.join(root, README)):
        problems.append("README.md:0: missing")
        report(problems)
        return 1

    for number, line in enumerate(read_lines(os.path.join(root, README)), 1):
        where = "README.md:%d" % number
        for match in handbook.LINK.finditer(line):
            target = match.group(3)
            if target.startswith(handbook.EXTERNAL):
                continue
            links += 1
            path, _, anchor = target.partition("#")
            rel = os.path.normpath(path or README)
            if os.path.isabs(rel) or rel == ".." or rel.startswith(".." + os.sep):
                problems.append("%s: target outside the source tree %s" % (where, target))
                continue
            if not os.path.isfile(os.path.join(root, rel)):
                problems.append("%s: missing target %s" % (where, target))
                continue
            if match.group(1):
                pictures += 1
                if not (rel.replace(os.sep, "/").startswith(PICTURES)
                        and rel.endswith(".png")):
                    problems.append("%s: picture %s is not a PNG of the handbook in "
                                    "doc/en/" % (where, target))
            if not anchor:
                continue
            if not rel.endswith(".md"):
                problems.append("%s: anchor on a file that is not Markdown %s"
                                % (where, target))
            elif anchor not in handbook.heading_anchors(read_lines(os.path.join(root, rel))):
                problems.append("%s: no heading for anchor %s" % (where, target))

    if pictures == 0:
        problems.append("README.md:0: shows no screenshot")

    report(problems)
    if problems:
        return 1
    print("[readme] %d links, %d pictures OK" % (links, pictures))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
