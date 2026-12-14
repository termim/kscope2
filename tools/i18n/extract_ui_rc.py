#!/usr/bin/env python3
#
# extract_ui_rc.py - write the translatable strings of Qt Designer forms (.ui) and
# KXMLGUI files (.rc) as i18n()/i18nc() calls, so xgettext can extract them.
#
# Usage:
#   python3 -I tools/i18n/extract_ui_rc.py <output.cpp> <input.ui|input.rc>...
#
# Called by tools/i18n/messages.sh. Replaces KDE's extractrc, which is not part of
# the build dependencies.

"""Write the translatable texts of .ui and .rc files as C++ i18n() calls.

Usage: extract_ui_rc.py <output.cpp> <input.ui|input.rc>...

Rules:
  .ui  every <string> element that is not notr="true" and has non-empty text;
       its comment attribute (if any) becomes the context.
  .rc  every <text> element with non-empty text; its context attribute (if any)
       becomes the context.

Each message is written as
    // i18n: file: <input path>:<line>
    i18n("<text>");        or        i18nc("<context>", "<text>");
in input order, duplicates kept (xgettext merges them and keeps every reference).
Exit status: 0 on success, 1 on bad arguments or an XML error (no output written).
"""

import os
import sys
import xml.parsers.expat


def c_escape(text):
    """Return text as the contents of a C string literal."""
    return (text.replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\n")
            .replace("\t", "\\t").replace("\r", "\\r"))


def extract(path):
    """Return (line, context, text) tuples for the translatable texts of one file."""
    if path.endswith(".ui"):
        element, attr = "string", "comment"
    elif path.endswith(".rc"):
        element, attr = "text", "context"
    else:
        raise ValueError("unsupported file type (expected .ui or .rc)")

    messages = []
    state = {"active": False, "line": 0, "context": None, "skip": False, "text": []}
    parser = xml.parsers.expat.ParserCreate("UTF-8")

    def start(name, attrs):
        if name == element:
            state.update(active=True, line=parser.CurrentLineNumber,
                         context=attrs.get(attr) or None,
                         skip=(element == "string" and attrs.get("notr") == "true"),
                         text=[])

    def end(name):
        if name == element and state["active"]:
            text = "".join(state["text"])
            if text and not state["skip"]:
                messages.append((state["line"], state["context"], text))
            state["active"] = False

    def chars(data):
        if state["active"]:
            state["text"].append(data)

    parser.StartElementHandler = start
    parser.EndElementHandler = end
    parser.CharacterDataHandler = chars
    with open(path, "rb") as f:
        parser.ParseFile(f)
    return messages


def main(argv):
    """Entry point: argv = [output, inputs...]."""
    if len(argv) < 2:
        sys.stderr.write("usage: extract_ui_rc.py <output.cpp> <input.ui|input.rc>...\n")
        return 1
    output, inputs = argv[0], argv[1:]
    lines = []
    for path in inputs:
        try:
            messages = extract(path)
        except ValueError as err:
            sys.stderr.write("extract_ui_rc.py: %s: %s\n" % (path, err))
            return 1
        except xml.parsers.expat.ExpatError as err:
            sys.stderr.write("extract_ui_rc.py: %s:%d: %s\n"
                             % (path, err.lineno, xml.parsers.expat.ErrorString(err.code)))
            return 1
        for line, context, text in messages:
            lines.append("// i18n: file: %s:%d\n" % (path, line))
            if context:
                lines.append('i18nc("%s", "%s");\n' % (c_escape(context), c_escape(text)))
            else:
                lines.append('i18n("%s");\n' % c_escape(text))
    tmp = output + ".tmp"
    with open(tmp, "w", encoding="utf-8", newline="\n") as f:
        f.writelines(lines)
    os.replace(tmp, output)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
