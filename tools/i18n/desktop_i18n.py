#!/usr/bin/env python3
#
# desktop_i18n.py - translate the desktop entry and the AppStream metainfo through
# the gettext catalogues of the program.
#
# Usage:
#   python3 -I tools/i18n/desktop_i18n.py extract <output.cpp> <desktop> <metainfo>
#   python3 -I tools/i18n/desktop_i18n.py merge <desktop> <metainfo> <po>...
#   python3 -I tools/i18n/desktop_i18n.py check <desktop> <metainfo> <po>...
#
# Called by tools/i18n/messages.sh. Like KDE's scripty, the translations are written
# into the source files, so the build and the installed files need no gettext.

"""Extract the texts of a desktop entry and a metainfo file, and merge translations.

Usage:
  desktop_i18n.py extract <output.cpp> <desktop-file> <metainfo-file>
  desktop_i18n.py merge   <desktop-file> <metainfo-file> <po-file>...
  desktop_i18n.py check   <desktop-file> <metainfo-file> <po-file>...

Messages:
  desktop   GenericName, Comment and Keywords of [Desktop Entry], context
            "desktop entry <Key>"; Name stays untranslated
  metainfo  <summary> of the component ("AppStream summary"), and every <p> and <li>
            of the component's <description> ("AppStream description"); release
            notes are not translated. The text is whitespace-collapsed.

extract  writes the messages as i18nc() calls for xgettext, each after a comment
         with the file name but no line, as merge moves the lines.
merge    writes Key[lang]= lines and xml:lang elements for every language of the
         given catalogues (po/<lang>/kscope2.po); fuzzy entries are not used. Lines and
         elements of other languages stay as they are.
check    like merge, but changes no file and fails if a file would change.

Exit status: 0 on success, 1 on bad usage, a parse error, a failing msgfmt, or
(check) a file that is out of date.
"""

import difflib
import gettext
import os
import re
import subprocess
import sys
import tempfile
import xml.parsers.expat
from xml.sax.saxutils import escape, unescape

DESKTOP_GROUP = "[Desktop Entry]"
DESKTOP_KEYS = ("GenericName", "Comment", "Keywords")
SUMMARY = "AppStream summary"
DESCRIPTION = "AppStream description"
TAGS = ("summary", "p", "li")


class Error(Exception):
    """A problem with an input file; the message names the file."""


def log(text):
    """Print a result or warning line on stderr."""
    sys.stderr.write("[i18n] %s\n" % text)


def c_escape(text):
    """Return text as the contents of a C string literal."""
    return (text.replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\n")
            .replace("\t", "\\t").replace("\r", "\\r"))


def collapse(text):
    """Return text with every whitespace run replaced by one space, stripped."""
    return " ".join(text.split())


def read(path):
    """Return the contents of a UTF-8 file."""
    with open(path, encoding="utf-8") as f:
        return f.read()


def write(path, text):
    """Replace a file atomically with text."""
    tmp = path + ".tmp"
    with open(tmp, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)
    os.replace(tmp, path)


def desktop_messages(path):
    """Return (line, context, text) for the translatable keys of a desktop entry."""
    messages = []
    group = None
    for number, line in enumerate(read(path).splitlines(), 1):
        if line.startswith("["):
            group = line.strip()
            continue
        key, sep, value = line.partition("=")
        if group == DESKTOP_GROUP and sep and key in DESKTOP_KEYS:
            messages.append((number, "desktop entry " + key, value))
    return messages


def metainfo_messages(path):
    """Return (line, context, text) for the summary and description of a metainfo."""
    messages = []
    stack = []
    current = {"tag": None, "line": 0, "text": []}
    parser = xml.parsers.expat.ParserCreate("UTF-8")

    def collected(name, attrs):
        if name not in TAGS or "xml:lang" in attrs or "releases" in stack:
            return False
        if name == "summary":
            return stack[-1:] == ["component"]
        return any(stack[i] == "description" and stack[i - 1] == "component"
                   for i in range(1, len(stack)))

    def start(name, attrs):
        if current["tag"]:
            raise Error("%s:%d: markup inside <%s> is not supported"
                        % (path, parser.CurrentLineNumber, current["tag"]))
        if collected(name, attrs):
            current.update(tag=name, line=parser.CurrentLineNumber, text=[])
        stack.append(name)

    def end(name):
        stack.pop()
        if current["tag"] == name:
            text = collapse("".join(current["text"]))
            if text:
                context = SUMMARY if name == "summary" else DESCRIPTION
                messages.append((current["line"], context, text))
            current["tag"] = None

    def chars(data):
        if current["tag"]:
            current["text"].append(data)

    parser.StartElementHandler = start
    parser.EndElementHandler = end
    parser.CharacterDataHandler = chars
    try:
        with open(path, "rb") as f:
            parser.ParseFile(f)
    except xml.parsers.expat.ExpatError as err:
        raise Error("%s:%d: %s" % (path, err.lineno,
                                   xml.parsers.expat.ErrorString(err.code)))
    return messages


def extract(output, desktop, metainfo):
    """Write the messages of both files as i18nc() calls to output."""
    lines = []
    for path, messages in ((desktop, desktop_messages(desktop)),
                           (metainfo, metainfo_messages(metainfo))):
        for _, context, text in messages:
            # No line number: the translations written by merge would move it
            lines.append("// i18n: file: %s\n" % path)
            lines.append('i18nc("%s", "%s");\n' % (c_escape(context), c_escape(text)))
    write(output, "".join(lines))


def load_catalogues(po_files, tmpdir):
    """Return {lang: GNUTranslations} for the catalogues, without fuzzy entries."""
    catalogues = {}
    for po in po_files:
        lang = os.path.basename(os.path.dirname(os.path.abspath(po)))
        mo = os.path.join(tmpdir, lang + ".mo")
        result = subprocess.run(["msgfmt", "-o", mo, po], capture_output=True,
                                text=True)
        if result.returncode != 0:
            sys.stderr.write(result.stderr)
            raise Error("%s: msgfmt failed" % po)
        with open(mo, "rb") as f:
            catalogues[lang] = gettext.GNUTranslations(f)
    return catalogues


def translate(catalogue, context, text):
    """Return the translation of a message, or None if there is none."""
    result = catalogue.pgettext(context, text)
    return result if result and result != text else None


def merge_desktop(text, catalogues):
    """Return the desktop entry with the translations; also the number written."""
    langs = sorted(catalogues)
    own = re.compile(r"^(%s)\[(%s)\]=" % ("|".join(DESKTOP_KEYS),
                                         "|".join(map(re.escape, langs))))
    out = []
    count = 0
    group = None
    for line in text.splitlines():
        if line.startswith("["):
            group = line.strip()
        if group == DESKTOP_GROUP and langs and own.match(line):
            continue
        out.append(line)
        key, sep, value = line.partition("=")
        if group != DESKTOP_GROUP or not sep or key not in DESKTOP_KEYS:
            continue
        for lang in langs:
            translation = translate(catalogues[lang], "desktop entry " + key, value)
            if translation is None:
                continue
            if key == "Keywords" and not translation.endswith(";"):
                log("%s: Keywords translation must end with ';', skipped" % lang)
                continue
            out.append("%s[%s]=%s" % (key, lang, translation))
            count += 1
    return "\n".join(out) + "\n", count


def merge_metainfo(path, text, catalogues):
    """Return the metainfo with the translations; also the number written."""
    langs = sorted(catalogues)
    end = text.find("<releases>")
    if end < 0:
        end = len(text)
    head, tail = text[:end], text[end:]
    if langs:
        head = re.sub(r'\n[ \t]*<(summary|p|li) xml:lang="(%s)">.*?</\1>'
                      % "|".join(map(re.escape, langs)), "", head, flags=re.S)

    known = {(context, msg) for _, context, msg in metainfo_messages(path)}
    pieces = []
    count = 0
    pos = 0
    for match in re.finditer(r"^([ \t]*)<(summary|p|li)>(.*?)</\2>", head,
                             flags=re.M | re.S):
        indent, tag = match.group(1), match.group(2)
        msg = collapse(unescape(match.group(3)))
        context = SUMMARY if tag == "summary" else DESCRIPTION
        if (context, msg) not in known:
            raise Error('%s: cannot match "%s"' % (path, msg))
        pieces.append(head[pos:match.end()])
        pos = match.end()
        for lang in langs:
            translation = translate(catalogues[lang], context, msg)
            if translation is not None:
                pieces.append('\n%s<%s xml:lang="%s">%s</%s>'
                              % (indent, tag, lang, escape(translation), tag))
                count += 1
    pieces.append(head[pos:])
    return "".join(pieces) + tail, count


def merge(desktop, metainfo, po_files, check):
    """Merge (or, with check, compare) the translations; return the exit status."""
    status = 0
    with tempfile.TemporaryDirectory() as tmpdir:
        catalogues = load_catalogues(po_files, tmpdir)
        results = [(desktop,) + merge_desktop(read(desktop), catalogues)]
        results.append((metainfo,) + merge_metainfo(metainfo, read(metainfo),
                                                    catalogues))
    for path, new, count in results:
        old = read(path)
        if check:
            if new != old:
                sys.stderr.writelines(difflib.unified_diff(
                    old.splitlines(True), new.splitlines(True), path, path + " (merged)"))
                log("%s is out of date: run tools/i18n/messages.sh merge" % path)
                status = 1
            continue
        if new != old:
            write(path, new)
        log("%s: %d translations" % (path, count))
    return status


def main(argv):
    """Entry point: argv = [mode, arguments...]."""
    usage = ("usage: desktop_i18n.py extract <output.cpp> <desktop> <metainfo>\n"
             "       desktop_i18n.py merge|check <desktop> <metainfo> <po>...\n")
    if len(argv) == 4 and argv[0] == "extract":
        action = lambda: extract(*argv[1:]) or 0
    elif len(argv) >= 4 and argv[0] in ("merge", "check"):
        action = lambda: merge(argv[1], argv[2], argv[3:], argv[0] == "check")
    else:
        sys.stderr.write(usage)
        return 1
    try:
        return action()
    except (Error, OSError) as err:
        sys.stderr.write("desktop_i18n.py: %s\n" % err)
        return 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
