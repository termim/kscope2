# Translations

KScope2 uses gettext catalogues through KI18n. Each language has one catalogue,
`po/<lang>/kscope2.po`. The template `po/kscope2.pot` holds the messages of the program,
of its forms and menus, and the texts of the desktop entry and the AppStream metainfo.
`tools/i18n/messages.sh` keeps the template and the catalogues up to date.

## Tools

| Tool                 | Used for                                                 |
|----------------------|----------------------------------------------------------|
| `xgettext`, `msgcat` | Extracting the messages into the template                |
| `msgmerge`           | Bringing the catalogues up to date with the template     |
| `msginit`            | Creating the catalogue of a new language                 |
| `msgfmt`             | Checking the catalogues and building the `.mo` files     |
| `python3`            | Extracting from forms, menus, desktop entry and metainfo |
| Lokalize, Poedit     | Translating; optional, any text editor works too         |

The first four rows come with gettext.

## Add a language

```sh
tools/i18n/messages.sh init <lang>
```

`<lang>` is a language code such as `de`, a language with a country such as `pt_BR`, or a
language with a script such as `sr@latin`. `init` creates `po/<lang>/kscope2.po` from the
template, with the plural forms of the language, and refuses a catalogue that exists.

Then:

1. Fill in `Language-Team` and `Last-Translator` in the header of the catalogue.
2. Translate the messages. `NAME OF TRANSLATORS` and `EMAIL OF TRANSLATORS` take the
   names and e-mail addresses shown in Help > About KScope2, separated by commas.
3. Run `cmake -B build`: `ki18n_install(po)` finds the new directory only when CMake runs
   again. The build then compiles the catalogue.
4. Run `tools/i18n/messages.sh merge check`, so that the desktop entry and the metainfo
   get the new language too.

## Update a translation

After a change of the messages in the code, the template and all catalogues are updated
together:

```sh
tools/i18n/messages.sh extract merge
```

`merge` marks changed messages as fuzzy and adds new ones untranslated. Translate them,
remove the `fuzzy` flags and the `#|` lines with the old text, then run:

```sh
tools/i18n/messages.sh merge check stats
```

Fuzzy messages are not used by the program; it shows the English text instead.

## Rules

- Keep the placeholders `%1`, `%2`, `%d` and their meaning; their order may change.
- `&` marks the shortcut letter. Choose a letter that no other entry of the same menu or
  dialogue uses. Languages without Latin letters may append it in brackets, as KDE's
  Chinese catalogues do: `书签(&B)`.
- Keep `...` at the end of entries that open a dialogue, and keep the HTML markup of
  rich texts.
- Translate all plural forms of messages with a plural; the header of the catalogue
  defines how many there are.
- The `Keywords` of the desktop entry are a list separated by `;` and must end with `;`.
  Keep the English keywords and add the translated ones; otherwise `merge` skips the
  translation and prints a warning.
- Do not translate the names of programs and formats: KScope2, Cscope, Ctags, Graphviz,
  dot, make, Kate, EGrep.

`messages.sh check` runs `msgfmt --check --check-accelerators='&'` on every catalogue, so
it finds broken placeholders, plural forms and doubled shortcut marks.

## Desktop entry and metainfo

`messages.sh merge` writes the translations of the desktop entry as `Key[lang]=` lines
and those of the metainfo as elements with `xml:lang` into
`src/io.github.termim.kscope2.desktop` and `src/io.github.termim.kscope2.metainfo.xml`.
Do not edit these lines by hand: the next `merge` replaces them, and `check` fails while
they differ from the catalogues. Lines of languages without a catalogue, such as
`GenericName[fr]`, are left as they are. The release notes of the metainfo are not
translated.

## Try a translation

A built catalogue can be tried without installing it:

```sh
XDG_DATA_DIRS=build:/usr/share LANGUAGE=<lang> build/src/kscope2
```

## State of the catalogues

`tools/i18n/messages.sh stats` prints, for each language, the number of translated, fuzzy
and untranslated messages.
