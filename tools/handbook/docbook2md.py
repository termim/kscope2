#!/usr/bin/env python3
#
# docbook2md.py - convert the KScope 1.6.2 DocBook handbook (KDE DTD variant) into
# Markdown pages, one page per chapter file plus index.md.
#
# Usage:
#   python3 -I tools/handbook/docbook2md.py <docbook-dir> <output-dir>
#
# A one-shot conversion tool: the DocBook sources are kept in tag v1.6.2, the
# Markdown pages in doc/en/ are maintained by hand afterwards. Re-running it on the
# 1.6.2 sources reproduces the pages as they were before the hand edits.

"""Convert the KScope DocBook handbook into Markdown.

Usage: docbook2md.py <docbook-dir> <output-dir>

Reads <docbook-dir>/index.docbook and the chapter files it includes through
SYSTEM entities. Writes <output-dir>/index.md and one <chapter-file>.md per
chapter file (same base name). Every DocBook element of the handbook is mapped;
an unknown element, an unknown entity or an unresolved link target is an error
(exit 1, nothing written). VERBOSE=1 prints element counts.
"""

import collections
import os
import re
import sys
import xml.etree.ElementTree as ET

LICENCE_DOC = ("This documentation is licensed under the terms of the GNU Free "
               "Documentation License.")
LICENCE_PROG = ("This program is licensed under the terms of the BSD licence "
                "(see the file COPYING).")
ENTITIES = {
    "kapp": "KScope",
    "kscope": "KScope",
    "kate": "Kate",
    "language": "en",
    "FDLNotice": LICENCE_DOC,
    "underFDL": "<para>" + LICENCE_DOC + "</para>",
    "underBSDLicense": "<para>" + LICENCE_PROG + "</para>",
}
XML_ENTITIES = {"amp", "lt", "gt", "quot", "apos"}

SECTIONS = {"sect1": 1, "sect2": 2, "sect3": 3}
BLOCKS = {"para", "itemizedlist", "orderedlist", "variablelist", "note", "warning",
          "screenshot", "mediaobject", "sect1", "sect2", "sect3"}
DROPPED = {"screeninfo", "keyword", "keywordset"}
BOLD = {"guilabel", "guibutton", "guimenu", "guisubmenu", "guimenuitem"}
CODE = {"filename", "option", "userinput", "symbol", "command"}
PLAIN = {"application", "action", "phrase", "email", "year"}

ELEMENT_COUNT = collections.Counter()


class ConvertError(Exception):
    """A conversion error: message names the file and the problem."""


def preprocess(path, text, chapter_entities):
    """Strip declarations and comments, replace entities; return parseable XML."""
    text = re.sub(r"<\?xml[^>]*\?>", "", text)
    text = re.sub(r"<!--.*?-->", "", text, flags=re.S)
    text = re.sub(r"<!DOCTYPE[^\[>]*(\[.*?\])?\s*>", "", text, flags=re.S)

    def entity(match):
        name = match.group(1)
        if name in XML_ENTITIES:
            return match.group(0)
        if name in chapter_entities:
            return '<chapterref file="%s"/>' % chapter_entities[name]
        if name in ENTITIES:
            return ENTITIES[name]
        raise ConvertError("%s: unknown entity &%s;" % (path, name))

    return re.sub(r"&([A-Za-z][A-Za-z0-9._-]*);", entity, text)


def parse(path, chapter_entities):
    """Parse one DocBook file into an ElementTree root (wrapped in <root>)."""
    with open(path, encoding="utf-8") as f:
        text = preprocess(path, f.read(), chapter_entities)
    try:
        return ET.fromstring("<root>" + text + "</root>")
    except ET.ParseError as err:
        raise ConvertError("%s: %s" % (path, err))


def collapse(text):
    """Collapse whitespace runs to one space."""
    return re.sub(r"\s+", " ", text)


def escape(text):
    """Escape Markdown syntax characters in plain text."""
    text = re.sub(r"([\\*_`\[\]<])", r"\\\1", text)
    return text


def plain(elem):
    """Plain text of an element (for headings and slugs)."""
    return collapse("".join(elem.itertext())).strip()


def slug(text):
    """GitHub-style heading anchor."""
    text = re.sub(r"[^\w\- ]", "", text.lower())
    return text.replace(" ", "-")


class Converter:
    """Holds the id map and renders elements of one page at a time."""

    def __init__(self, source_dir):
        self.source_dir = source_dir
        self.ids = {}          # id -> (page, anchor)
        self.page = None       # page being rendered
        self.file = None       # source file being rendered

    # ---- pass 1 -----------------------------------------------------------------
    def collect_ids(self, elem, page, anchors, heading_slug=None):
        """Record every id with the anchor of its section heading."""
        if elem.tag in SECTIONS or elem.tag == "chapter":
            title = elem.find("title")
            text = plain(title) if title is not None else ""
            base = slug(text)
            anchors[base] += 1
            heading_slug = base if anchors[base] == 1 else "%s-%d" % (base, anchors[base] - 1)
        if "id" in elem.attrib:
            self.ids[elem.attrib["id"]] = (page, heading_slug or "")
        for child in elem:
            self.collect_ids(child, page, anchors, heading_slug)

    # ---- inline -------------------------------------------------------------------
    def inline(self, elem):
        """Render an inline element (with its children, without its tail)."""
        tag = elem.tag
        ELEMENT_COUNT[tag] += 1
        if tag in DROPPED:
            return ""
        if tag == "menuchoice":
            names, shortcut = [], ""
            for child in elem:
                ELEMENT_COUNT[child.tag] += 1
                if child.tag == "shortcut":
                    shortcut = self.content(child).strip()
                elif child.tag in ("guimenu", "guisubmenu", "guimenuitem"):
                    names.append(collapse(self.content(child)).strip())
                else:
                    self.fail("unexpected <%s> in <menuchoice>" % child.tag)
            text = "**%s**" % " → ".join(names)
            return text + (" (%s)" % shortcut if shortcut else "")
        if tag == "keycombo":
            return "+".join(collapse(self.content(k)).strip() for k in elem)
        if tag == "keycap":
            return collapse(self.content(elem)).strip()
        if tag == "shortcut":
            return self.content(elem)
        if tag in BOLD:
            return "**%s**" % collapse(self.content(elem)).strip()
        if tag in CODE:
            return "`%s`" % collapse("".join(elem.itertext())).strip()
        if tag in PLAIN:
            return self.content(elem)
        if tag == "emphasis":
            return "*%s*" % collapse(self.content(elem)).strip()
        if tag == "ulink":
            text = collapse(self.content(elem)).strip() or elem.attrib["url"]
            return "[%s](%s)" % (text, elem.attrib["url"])
        if tag == "link":
            target = elem.attrib.get("linkend", "")
            if target not in self.ids:
                self.fail("unresolved link target '%s'" % target)
            page, anchor = self.ids[target]
            href = ("" if page == self.page else page) + ("#" + anchor if anchor else "")
            return "[%s](%s)" % (collapse(self.content(elem)).strip(), href or page)
        self.fail("unknown inline element <%s>" % tag)

    def content(self, elem):
        """Render the text and inline children of an element."""
        parts = [escape(elem.text or "")]
        for child in elem:
            if child.tag in BLOCKS:
                self.fail("block <%s> inside inline <%s>" % (child.tag, elem.tag))
            parts.append(self.inline(child))
            parts.append(escape(child.tail or ""))
        return "".join(parts)

    # ---- blocks -------------------------------------------------------------------
    def blocks(self, elem):
        """Render the children of a block container; return a list of blocks.

        Each block is a list of lines. Text mixed with block children (a <para>
        holding a list) is split into paragraphs around the blocks.
        """
        result, buf = [], [escape(elem.text or "")]

        def flush():
            text = collapse("".join(buf)).strip()
            if text:
                result.append([text])
            buf[:] = []

        for child in elem:
            if child.tag in BLOCKS or child.tag in ("title", "chapterref"):
                flush()
                result.extend(self.block(child))
            else:
                buf.append(self.inline(child))
            buf.append(escape(child.tail or ""))
        flush()
        return result

    def block(self, elem):
        """Render one block element; return a list of blocks."""
        tag = elem.tag
        ELEMENT_COUNT[tag] += 1
        if tag == "para":
            return self.blocks(elem)
        if tag in SECTIONS:
            out = []
            for child in elem:
                if child.tag == "title":
                    ELEMENT_COUNT["title"] += 1
                    level = SECTIONS[tag]
                    out.append(["#" * level + " " + collapse(self.content(child)).strip()])
                else:
                    out.extend(self.block_or_inline(child))
            return out
        if tag in ("itemizedlist", "orderedlist"):
            items = []
            for n, item in enumerate(elem, 1):
                if item.tag != "listitem":
                    self.fail("unexpected <%s> in <%s>" % (item.tag, tag))
                ELEMENT_COUNT["listitem"] += 1
                marker = "- " if tag == "itemizedlist" else "%d. " % n
                items.append(self.list_item(marker, self.blocks(item)))
            return [self.join_items(items)]
        if tag == "variablelist":
            items = []
            for entry in elem:
                if entry.tag != "varlistentry":
                    self.fail("unexpected <%s> in <variablelist>" % entry.tag)
                ELEMENT_COUNT["varlistentry"] += 1
                term = entry.find("term")
                item = entry.find("listitem")
                if term is None or item is None:
                    self.fail("<varlistentry> without <term> or <listitem>")
                ELEMENT_COUNT["term"] += 1
                ELEMENT_COUNT["listitem"] += 1
                text = collapse(self.content(term)).strip()
                if "**" not in text:
                    text = "**%s**" % text
                items.append(self.list_item("- ", [[text]] + self.blocks(item)))
            return [self.join_items(items)]
        if tag in ("note", "warning"):
            label = "**Note:** " if tag == "note" else "**Warning:** "
            out = []
            for i, blk in enumerate(self.blocks(elem)):
                lines = list(blk)
                if i == 0:
                    lines[0] = label + lines[0]
                out.append(["> " + line if line else ">" for line in lines])
            return out
        if tag in ("screenshot", "mediaobject"):
            data = elem.find(".//imagedata")
            if data is None:
                self.fail("<%s> without <imagedata>" % tag)
            phrase = elem.find(".//textobject/phrase")
            alt = plain(phrase) if phrase is not None else ""
            for sub in elem.iter():
                ELEMENT_COUNT[sub.tag] += 1
            return [["![%s](%s)" % (escape(alt), data.attrib["fileref"])]]
        if tag == "chapterref":
            return [["@chapterref:" + elem.attrib["file"]]]
        if tag in DROPPED:
            return []
        self.fail("unknown block element <%s>" % tag)

    def block_or_inline(self, elem):
        """Render a section child: blocks, or a stray inline as its own paragraph."""
        if elem.tag in BLOCKS or elem.tag in DROPPED:
            return self.block(elem)
        text = collapse(self.inline(elem) + escape(elem.tail or "")).strip()
        return [[text]] if text else []

    @staticmethod
    def list_item(marker, blocks):
        """Indent the blocks of one list item under its marker."""
        lines, pad = [], " " * len(marker)
        for i, blk in enumerate(blocks):
            if i > 0:
                lines.append("")
            for j, line in enumerate(blk):
                if i == 0 and j == 0:
                    lines.append(marker + line)
                else:
                    lines.append(pad + line if line else "")
        return lines

    @staticmethod
    def join_items(items):
        """Join list items into one block (loose list when items have paragraphs)."""
        loose = any("" in item for item in items)
        lines = []
        for i, item in enumerate(items):
            if i > 0 and loose:
                lines.append("")
            lines.extend(item)
        return lines

    def fail(self, message):
        raise ConvertError("%s: %s" % (self.file, message))

    # ---- pages ----------------------------------------------------------------------
    def render_page(self, page, file, roots):
        """Render the top-level elements of one source file to Markdown text."""
        self.page, self.file = page, file
        blocks = []
        for elem in roots:
            blocks.extend(self.block_or_inline(elem))
        return "\n\n".join("\n".join(b) for b in blocks) + "\n"


def chapter_entity_map(index_path):
    """Return {entity name: base name} for the SYSTEM entities of index.docbook."""
    with open(index_path, encoding="utf-8") as f:
        text = f.read()
    return {m.group(1): os.path.splitext(m.group(2))[0]
            for m in re.finditer(r'<!ENTITY\s+([\w-]+)\s+SYSTEM\s+"([^"]+)"', text)}


def convert(source_dir, output_dir):
    """Convert the handbook; return {output file name: text}."""
    index_path = os.path.join(source_dir, "index.docbook")
    entities = chapter_entity_map(index_path)
    conv = Converter(source_dir)

    index_root = parse(index_path, entities)
    book = index_root.find("book")
    chapters = {}
    for base in entities.values():
        chapters[base] = parse(os.path.join(source_dir, base + ".docbook"), {})

    # Pass 1: ids. Chapters of the book are headings of index.md (## level).
    anchors = collections.Counter()
    anchors[slug("The KScope Handbook")] += 1
    for chapter in book.findall("chapter"):
        conv.collect_ids(chapter, "index.md", anchors)
    for base, root in chapters.items():
        page_anchors = collections.Counter()
        for elem in root:
            conv.collect_ids(elem, base + ".md", page_anchors)

    pages = {}
    for base, root in chapters.items():
        pages[base + ".md"] = conv.render_page(base + ".md", base + ".docbook", list(root))

    # index.md: title, author, abstract, chapters with links, credits.
    conv.page, conv.file = "index.md", "index.docbook"
    info = book.find("bookinfo")
    out = ["# " + plain(info.find("title"))]
    author = info.find("authorgroup/author")
    name = " ".join(x for x in (plain(author.find("firstname")), plain(author.find("surname"))) if x)
    email = plain(author.find(".//email"))
    out.append("%s (%s)" % (name, email))
    copyright_ = info.find("copyright")
    out.append("Copyright %s %s" % (plain(copyright_.find("year")), plain(copyright_.find("holder"))))
    for blk in conv.blocks(info.find("abstract")):
        out.append("\n".join(blk))
    out.append(escape(LICENCE_DOC))
    for chapter in book.findall("chapter"):
        title = collapse(conv.content(chapter.find("title"))).strip()
        out.append("## " + title)
        links, rest = [], []
        for child in chapter:
            if child.tag == "title":
                continue
            if child.tag == "chapterref":
                base = child.attrib["file"]
                first = next(iter(chapters[base]))
                links.append("- [%s](%s.md)" % (plain(first.find("title")), base))
            else:
                rest.extend(conv.block_or_inline(child))
        if links:
            out.append("\n".join(links))
        out.extend("\n".join(b) for b in rest)
    pages["index.md"] = "\n\n".join(out) + "\n"
    return pages


def main(argv):
    """Entry point: argv = [docbook-dir, output-dir]."""
    if len(argv) != 2:
        sys.stderr.write("usage: docbook2md.py <docbook-dir> <output-dir>\n")
        return 1
    source_dir, output_dir = argv
    try:
        pages = convert(source_dir, output_dir)
    except (ConvertError, OSError) as err:
        sys.stderr.write("docbook2md: %s\n" % err)
        return 1
    os.makedirs(output_dir, exist_ok=True)
    for name, text in pages.items():
        with open(os.path.join(output_dir, name + ".tmp"), "w", encoding="utf-8",
                  newline="\n") as f:
            f.write(text)
    for name, text in sorted(pages.items()):
        os.replace(os.path.join(output_dir, name + ".tmp"), os.path.join(output_dir, name))
        sys.stderr.write("docbook2md: wrote %s (%d lines)\n" % (name, text.count("\n")))
    if os.environ.get("VERBOSE") == "1":
        for tag, count in sorted(ELEMENT_COUNT.items()):
            sys.stderr.write("docbook2md: <%s> %d\n" % (tag, count))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
