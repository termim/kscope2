#!/usr/bin/env python3
#
# check-handbook.py - check the Markdown handbook in doc/en/.
#
# Usage:
#   tests/port/check-handbook.py <handbook-dir>
#
# Checks that every local link and image points to an existing file (and, with an
# anchor, to a heading of that file), that index.md links every other page, that
# every PNG is shown by some page, and that no DocBook markup is left over.
# Problems are printed as "[handbook] <file>:<line>: <problem>".
#
# Exit status: 0 if every check passes, 1 if any fails or on bad usage.

"""Check the links, anchors, images and markup of the Markdown handbook."""

import collections
import os
import re
import sys

LINK = re.compile(r"(!?)\[(.*?)\]\(([^)\s]+)\)")
HEADING = re.compile(r"^#{1,6} (.*)$")
DOCBOOK = re.compile(r"</?(para|sect[123]|guimenu|menuchoice|listitem)\b|&(kapp|kscope|kate);")
EXTERNAL = ("http://", "https://", "mailto:")


def slug(text):
    """GitHub-style anchor of a heading (as written by docbook2md.py)."""
    text = re.sub(r"[^\w\- ]", "", text.lower())
    return text.replace(" ", "-")


def heading_anchors(lines):
    """Return the set of anchors of the headings in a page."""
    seen = collections.Counter()
    anchors = set()
    for line in lines:
        match = HEADING.match(line)
        if not match:
            continue
        text = re.sub(r"[*`\\]", "", match.group(1))
        base = slug(text)
        anchors.add(base if seen[base] == 0 else "%s-%d" % (base, seen[base]))
        seen[base] += 1
    return anchors


def main(argv):
    """Entry point: argv = [handbook-dir]."""
    if len(argv) != 1 or not os.path.isdir(argv[0]):
        sys.stderr.write("usage: check-handbook.py <handbook-dir>\n")
        return 1
    root = argv[0]
    pages = sorted(f for f in os.listdir(root) if f.endswith(".md"))
    images = sorted(f for f in os.listdir(root) if f.endswith(".png"))
    text = {}
    for page in pages:
        with open(os.path.join(root, page), encoding="utf-8") as f:
            text[page] = f.read().split("\n")
    anchors = {page: heading_anchors(lines) for page, lines in text.items()}

    problems, links, shown, from_index = [], 0, set(), set()
    for page in pages:
        for number, line in enumerate(text[page], 1):
            where = "%s:%d" % (page, number)
            if DOCBOOK.search(line):
                problems.append("%s: DocBook markup left over" % where)
            for match in LINK.finditer(line):
                target = match.group(3)
                if target.startswith(EXTERNAL):
                    continue
                links += 1
                path, _, anchor = target.partition("#")
                path = path or page
                if not os.path.isfile(os.path.join(root, path)):
                    problems.append("%s: missing target %s" % (where, target))
                    continue
                if match.group(1):
                    shown.add(path)
                if page == "index.md":
                    from_index.add(path)
                if anchor and anchor not in anchors.get(path, set()):
                    problems.append("%s: no heading for anchor %s" % (where, target))

    for page in pages:
        if page != "index.md" and page not in from_index:
            problems.append("index.md:0: page %s is not linked" % page)
    for image in images:
        if image not in shown:
            problems.append("%s:0: image is not shown by any page" % image)

    for problem in problems:
        print("[handbook] %s" % problem)
    if problems:
        return 1
    print("[handbook] %d pages, %d links, %d images OK" % (len(pages), links, len(images)))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
