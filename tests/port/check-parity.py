#!/usr/bin/env python3
#
# check-parity.py - check the parity results of the Qt 6 port.
#
# Usage:
#   tests/port/check-parity.py [--release] <source-root>
#
#   --release  also fail while an item is "open" or "failed"
#
# Compares docs/port/parity-results.md with docs/baseline/checklist.md: every BL-NNN
# item has exactly one row with the checklist's title, the method and the result are
# known values, every named test function (`tst_file::function`) exists in
# tests/port/, a finished row has evidence, a "fixed" row names its regression test, a
# "deliberate" row links to the documented change, and a row checked on 1.6.2 has a
# "Reference result" in the checklist.
# Problems are printed as "[parity] <item or file>: <problem>".
#
# Exit status: 0 if every check passes, 1 if any fails or on bad usage.

"""Check docs/port/parity-results.md against the 1.6.2 behaviour checklist."""

import collections
import os
import re
import sys

CHECKLIST = os.path.join("docs", "baseline", "checklist.md")
RESULTS = os.path.join("docs", "port", "parity-results.md")
TESTS = os.path.join("tests", "port")

ITEM = re.compile(r"^### (BL-\d{3}) (.*)$")
SECTION = re.compile(r"^#{1,3} ")
REFERENCE = "- Reference result:"
ROW = re.compile(r"^\| *(BL-\d+) *\|")
TEST_NAME = re.compile(r"`(tst_\w+)::(\w+)`")
LINK = re.compile(r"\[[^\]]+\]\(([^)\s#]+)(?:#[^)\s]*)?\)")

METHODS = ("test", "gui", "test+gui")
RESULT_VALUES = ("open", "ok", "deliberate", "fixed", "failed")
UNFINISHED = ("open", "failed")
COLUMNS = 6


def read_lines(path):
    """Return the lines of a UTF-8 text file."""
    with open(path, encoding="utf-8") as f:
        return f.read().split("\n")


def read_checklist(lines):
    """Return {item: (title, has_reference_result)} in checklist order."""
    items = collections.OrderedDict()
    current = None
    in_reference = False
    for line in lines:
        match = ITEM.match(line)
        if match:
            current = match.group(1)
            items[current] = (match.group(2), False)
            in_reference = False
            continue
        if SECTION.match(line):
            current = None
        if current is None:
            continue
        text = line
        if line.startswith(REFERENCE):
            in_reference = True
            text = line[len(REFERENCE):]
        if in_reference and text.strip():
            items[current] = (items[current][0], True)
    return items


def has_test(root, name, function, cache):
    """Tell whether tests/port/<name>.cpp defines the test function."""
    if name not in cache:
        path = os.path.join(root, TESTS, name + ".cpp")
        cache[name] = "\n".join(read_lines(path)) if os.path.isfile(path) else ""
    return re.search(r"^void \w+::%s\(\)" % re.escape(function), cache[name],
                     re.M) is not None


def check_row(root, cells, items, cache):
    """Return the problems of one table row."""
    item, title, method, evidence, reference, result = cells
    problems = []
    if item not in items:
        return ["not in the checklist"]
    if title != items[item][0]:
        problems.append("title differs from the checklist")
    if method not in METHODS:
        problems.append("unknown method '%s'" % method)
    if result not in RESULT_VALUES:
        problems.append("unknown result '%s'" % result)
    if reference not in ("yes", "no"):
        problems.append("the 1.6.2 column must be yes or no, not '%s'" % reference)
    if reference == "yes" and not items[item][1]:
        problems.append("checked on 1.6.2, but its Reference result is empty")

    tests = TEST_NAME.findall(evidence)
    for name, function in tests:
        if not has_test(root, name, function, cache):
            problems.append("no test function %s::%s" % (name, function))
    if result not in UNFINISHED:
        if not evidence:
            problems.append("result '%s' without evidence" % result)
        elif not tests and (method.startswith("test") or result == "fixed"):
            problems.append("no test function named")
    if result == "deliberate":
        links = LINK.findall(evidence)
        if not links:
            problems.append("deliberate, but no link to the documented change")
        for target in links:
            path = os.path.join(root, os.path.dirname(RESULTS), target)
            if not os.path.isfile(path):
                problems.append("missing link target %s" % target)
    return problems


def main(argv):
    """Entry point: argv = [--release] <source-root>."""
    release = "--release" in argv
    paths = [arg for arg in argv if arg != "--release"]
    if len(paths) != 1 or not os.path.isfile(os.path.join(paths[0], CHECKLIST)):
        sys.stderr.write("usage: check-parity.py [--release] <source-root>\n")
        return 1
    root = paths[0]
    if not os.path.isfile(os.path.join(root, RESULTS)):
        print("[parity] %s: file not found" % RESULTS)
        return 1

    items = read_checklist(read_lines(os.path.join(root, CHECKLIST)))
    problems, seen, counts, cache = [], collections.Counter(), collections.Counter(), {}
    for number, line in enumerate(read_lines(os.path.join(root, RESULTS)), 1):
        match = ROW.match(line)
        if not match:
            continue
        cells = [cell.strip() for cell in line.strip().strip("|").split("|")]
        item = match.group(1)
        seen[item] += 1
        if len(cells) != COLUMNS:
            problems.append("%s (line %d): %d columns instead of %d"
                            % (item, number, len(cells), COLUMNS))
            continue
        counts[cells[-1]] += 1
        problems += ["%s: %s" % (item, text)
                     for text in check_row(root, cells, items, cache)]
        if release and cells[-1] in UNFINISHED:
            problems.append("%s: still '%s'" % (item, cells[-1]))

    problems += ["%s: no row" % item for item in items if seen[item] == 0]
    problems += ["%s: %d rows" % (item, n) for item, n in seen.items() if n > 1]

    for problem in problems:
        print("[parity] %s" % problem)
    print("[parity] %d items: %s" % (len(items), ", ".join(
        "%d %s" % (counts[value], value) for value in RESULT_VALUES)))
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
