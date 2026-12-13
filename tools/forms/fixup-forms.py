#!/usr/bin/env python3
#
# fixup-forms.py - turn a Qt 4 form produced by "uic3 -convert" from a KScope 1.6.2
# Qt 3 Designer form into a Qt 6 form without Qt 3 or KDE classes.
#
# Usage:
#   python3 -I tools/forms/fixup-forms.py <in.ui> <out.ui> <original-basename>
#
# Called by tools/forms/convert-qt3-forms.sh for every form.

"""Post-process one uic3-converted KScope form into the Qt 6 .ui format.

Usage: fixup-forms.py <in.ui> <out.ui> <original-basename>

<original-basename> is the name of the 1.6.2 form (for example welcomedlg.ui);
it selects the per-file rules (object renames, the welcome form class).

The rules, applied in order:
  1. Qt 3 / KDE widget classes -> Qt 6 classes or KScope replacement widgets.
  2. Properties the new classes do not have are removed.
  3. The Qt 3 WordBreak alignment flag becomes the wordWrap property.
  4. Duplicate object names get unique names.
  5. The welcome form class becomes WelcomeLayout.
  6. Custom widget entries are cleaned up; HistoryCombo/UrlRequester are added.
  7. <includes>, <images>, <pixmapfunction> and <slots> are removed.
  8. Only accept/reject/close and setEnabled/setDisabled connections are kept;
     every removed connection is printed ("<basename>: moved to code: ...").

The output depends only on the input: the same input gives byte-identical output.
"""

import sys
import xml.etree.ElementTree as ET

# Rule 1: widget classes. Q3TextEdit is decided per widget (see map_text_edit).
CLASS_MAP = {
	"Q3ListView": "QTreeWidget",
	"Q3ListBox": "QListWidget",
	"Q3GroupBox": "QGroupBox",
	"Q3ButtonGroup": "QGroupBox",
	"Q3WidgetStack": "QStackedWidget",
	"KTextBrowser": "QTextBrowser",
	"KFileTreeView": "QTreeView",
	"KHistoryCombo": "HistoryCombo",
	"KURLRequester": "UrlRequester",
}

# Rule 2: properties removed, by resulting class.
DROPPED_PROPERTIES = {
	"QGroupBox": {"frameShape", "frameShadow", "lineWidth", "exclusive",
		"radioButtonExclusive"},
	"QTreeWidget": {"resizeMode"},
	"QPlainTextEdit": {"textFormat", "autoFormatting"},
	"QTextEdit": {"textFormat", "autoFormatting"},
	"QTextBrowser": {"paletteBackgroundColor", "textFormat"},
	"HistoryCombo": {"insertionPolicy"},
}

# Column properties of Q3ListView that QTreeWidget columns do not have.
DROPPED_COLUMN_PROPERTIES = {"clickable", "resizable"}

# Rule 4: (file, old name) -> new names for the 1st, 2nd, ... occurrence.
RENAMES = {
	("calltreelayout.ui", "WStackPage"):
		["m_pGraphPage", "m_pCalledPage", "m_pCallingPage"],
	("fileviewlayout.ui", "tab"): ["m_pFileListPage", "m_pFileTreePage"],
	("makelayout.ui", "tab"): ["m_pOutputPage", "m_pErrorsPage"],
	("newprojectlayout.ui", "tab"): ["m_pDetailsPage", "m_pFileTypesPage"],
	("newprojectlayout.ui", "TabPage"): ["m_pOptionsPage", "m_pAdvancedPage"],
}

WELCOME_FORM = "welcomedlg.ui"
WELCOME_CLASS = "WelcomeLayout"

# Rule 6: custom widgets added for the new KScope widgets: (class, extends, header).
NEW_CUSTOM_WIDGETS = [
	("HistoryCombo", "QComboBox", "historycombo.h"),
	("UrlRequester", "QWidget", "urlrequester.h"),
]
CUSTOM_WIDGET_DROPPED_CHILDREN = {"pixmap", "sizehint", "sizepolicy"}

# Rule 7: top-level elements removed.
REMOVED_TOP_LEVEL = {"includes", "images", "pixmapfunction", "slots"}

# Rule 8: connections that stay in the form.
KEPT_CONNECTIONS = {
	("clicked()", "accept()"),
	("clicked()", "reject()"),
	("clicked()", "close()"),
	("toggled(bool)", "setEnabled(bool)"),
	("toggled(bool)", "setDisabled(bool)"),
}


def find_property(elem, name):
	"""Return the direct <property name=...> child of elem, or None."""
	for prop in elem.findall("property"):
		if prop.get("name") == name:
			return prop
	return None


def remove_property(elem, name):
	"""Remove the direct <property name=...> child of elem, if any."""
	prop = find_property(elem, name)
	if prop is not None:
		elem.remove(prop)


def add_bool_property(elem, name, value):
	"""Set a <property name=...><bool>value</bool></property> on elem."""
	prop = find_property(elem, name)
	if prop is None:
		prop = ET.SubElement(elem, "property", {"name": name})
	for child in list(prop):
		prop.remove(child)
	ET.SubElement(prop, "bool").text = "true" if value else "false"


def map_text_edit(widget):
	"""Return the Qt 6 class for a Q3TextEdit: plain text or rich text."""
	prop = find_property(widget, "textFormat")
	if prop is not None:
		enum = prop.find("enum")
		if enum is not None and enum.text == "Qt::PlainText":
			return "QPlainTextEdit"
	return "QTextEdit"


def convert_widget_classes(root, used_new):
	"""Rules 1 and 2: rename widget classes and drop unsupported properties."""
	for widget in root.iter("widget"):
		old = widget.get("class")
		if old == "Q3TextEdit":
			new = map_text_edit(widget)
		else:
			new = CLASS_MAP.get(old, old)
		if new == old:
			continue
		widget.set("class", new)
		if new in ("HistoryCombo", "UrlRequester"):
			used_new.add(new)

		# A Q3ButtonGroup without a frame becomes a flat group box.
		if old == "Q3ButtonGroup":
			shape = find_property(widget, "frameShape")
			enum = shape.find("enum") if shape is not None else None
			if enum is not None and enum.text and enum.text.endswith("NoFrame"):
				add_bool_property(widget, "flat", True)

		for name in DROPPED_PROPERTIES.get(new, ()):
			remove_property(widget, name)

		if new == "QTreeWidget":
			for column in widget.findall("column"):
				for name in DROPPED_COLUMN_PROPERTIES:
					remove_property(column, name)


def convert_word_break(root):
	"""Rule 3: WordBreak in an alignment set becomes wordWrap=true."""
	for widget in root.iter("widget"):
		prop = find_property(widget, "alignment")
		if prop is None:
			continue
		flags = prop.find("set")
		if flags is None or not flags.text:
			continue
		parts = flags.text.split("|")
		if "WordBreak" not in parts:
			continue
		flags.text = "|".join(p for p in parts if p != "WordBreak")
		add_bool_property(widget, "wordWrap", True)


def rename_duplicates(root, basename):
	"""Rule 4: give duplicate object names their fixed unique names."""
	for (form, old), new_names in RENAMES.items():
		if form != basename:
			continue
		matches = [w for w in root.iter("widget") if w.get("name") == old]
		if len(matches) != len(new_names):
			raise SystemExit("%s: expected %d widgets named %s, found %d"
				% (basename, len(new_names), old, len(matches)))
		for widget, name in zip(matches, new_names):
			widget.set("name", name)


def rename_welcome(root, basename):
	"""Rule 5: the welcome form class becomes WelcomeLayout."""
	if basename != WELCOME_FORM:
		return
	top = root.find("widget")
	old = top.get("name")
	root.find("class").text = WELCOME_CLASS
	top.set("name", WELCOME_CLASS)
	for tag in ("sender", "receiver"):
		for elem in root.iter(tag):
			if elem.text == old:
				elem.text = WELCOME_CLASS


def fix_custom_widgets(root, used_new):
	"""Rule 6: clean existing custom widget entries and add the new widgets."""
	mapped = set(CLASS_MAP)
	cws = root.find("customwidgets")
	if cws is not None:
		for cw in list(cws):
			cls = cw.find("class")
			if cls is not None and cls.text in mapped:
				cws.remove(cw)
				continue
			for child in list(cw):
				if child.tag in CUSTOM_WIDGET_DROPPED_CHILDREN:
					cw.remove(child)
			if cw.find("extends") is None:
				ext = ET.Element("extends")
				ext.text = "QWidget"
				cw.insert(1, ext)

	needed = [entry for entry in NEW_CUSTOM_WIDGETS if entry[0] in used_new]
	if needed and cws is None:
		cws = ET.Element("customwidgets")
		# Place the new section right after the top-level widget (and
		# <layoutdefault>, when present), like Designer does.
		children = list(root)
		pos = children.index(root.find("widget")) + 1
		if pos < len(children) and children[pos].tag == "layoutdefault":
			pos += 1
		root.insert(pos, cws)
	for cls, extends, header in needed:
		cw = ET.SubElement(cws, "customwidget")
		ET.SubElement(cw, "class").text = cls
		ET.SubElement(cw, "extends").text = extends
		ET.SubElement(cw, "header", {"location": "local"}).text = header

	if cws is not None and len(cws) == 0:
		root.remove(cws)


def remove_top_level(root):
	"""Rule 7: drop includes, images, pixmapfunction and slots."""
	for child in list(root):
		if child.tag in REMOVED_TOP_LEVEL:
			root.remove(child)


def filter_connections(root, basename):
	"""Rule 8: keep simple dialog connections, report the others."""
	conns = root.find("connections")
	if conns is None:
		return
	for conn in list(conns):
		signal = conn.findtext("signal")
		slot = conn.findtext("slot")
		if (signal, slot) in KEPT_CONNECTIONS:
			continue
		print("%s: moved to code: %s.%s -> %s.%s" % (basename,
			conn.findtext("sender"), signal, conn.findtext("receiver"), slot))
		conns.remove(conn)
	if len(conns) == 0:
		root.remove(conns)


def main(argv):
	"""Convert argv[1] into argv[2]; argv[3] is the original form name."""
	if len(argv) != 4:
		sys.stderr.write("usage: fixup-forms.py <in.ui> <out.ui> "
			"<original-basename>\n")
		return 1
	src, dst, basename = argv[1], argv[2], argv[3]

	tree = ET.parse(src)
	root = tree.getroot()
	used_new = set()

	convert_widget_classes(root, used_new)
	convert_word_break(root)
	rename_duplicates(root, basename)
	rename_welcome(root, basename)
	fix_custom_widgets(root, used_new)
	remove_top_level(root)
	filter_connections(root, basename)

	ET.indent(tree, space=" ")
	tree.write(dst, encoding="UTF-8", xml_declaration=True)
	with open(dst, "a", encoding="UTF-8") as out:
		out.write("\n")
	return 0


if __name__ == "__main__":
	sys.exit(main(sys.argv))
