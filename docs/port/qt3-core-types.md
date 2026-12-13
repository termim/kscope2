# Qt 3 core types → Qt 6

How the "Qt core types port" milestone replaced KScope 1.6.2's Qt 3 core APIs, and the
rules to keep following in later milestones. Qt 3 **widgets** (`QListView`, `QCanvas`,
`QPopupMenu`, ...) and KDE 3 APIs are not covered here; they belong to their own
milestones (see [the KDE 3 API inventory](kde-api-inventory.md)).

## Checking for leftovers

```sh
tests/port/check-qt3-core.sh            # every remaining hit, with a replacement hint
tests/port/check-qt3-core.sh --summary  # counts per pattern
```

Exit code 0 means no Qt 3 core API is left in `src/`. The patterns live in
`tests/port/qt3-core-apis.txt` (`<grep -E pattern> => <hint>`); CTest runs the check as
`qt3-core-apis`. On the 1.6.2 sources it reports 172 hits; on the port, 0.

Only names that exist **solely** in Qt 3 are scanned. Names that also exist in Qt 6
(`.find(`, `.remove(`, `.name()`, `.contains(`) cannot be told apart by `grep` and were
reviewed by hand, by receiver type.

## Mapping

| Qt 3                                          | Qt 6                                               | Notes                                                                                                                       |
|-----------------------------------------------|----------------------------------------------------|-----------------------------------------------------------------------------------------------------------------------------|
| `QString::null` (assign/return)               | `QString()`                                        |                                                                                                                             |
| `s == QString::null`, `s != QString::null`    | `s.isNull()`, `!s.isNull()`                        | Qt 6 compares null and empty as equal; `readLine()` loops depend on the difference                                          |
| `latin1()`                                    | `toLatin1()`                                       | Returns a temporary `QByteArray`: keep it in a named local when a `const char*` must outlive the expression                 |
| `QString::find`, `findRev`                    | `indexOf`, `lastIndexOf`                           | Only on `QString` receivers                                                                                                 |
| `QStringList::split(sep, str)`                | `str.split(sep, Qt::SkipEmptyParts)`               | Qt 3 dropped empty parts by default; argument order changed                                                                 |
| `stripWhiteSpace()`                           | `trimmed()`                                        | See "Known 1.6.2 quirks"                                                                                                    |
| `QString::sprintf(fmt, ...)`                  | `QString::asprintf(fmt, ...)`                      | For `i18n()` formats: `qUtf8Printable(i18n("...%d..."))`, keeping the existing translations                                 |
| `QTextOStream(&s) << ...`                     | `QTextStream(&s) << ...`                           |                                                                                                                             |
| bare `endl`                                   | `Qt::endl`                                         |                                                                                                                             |
| `QDict<T>`, `QDictIterator`                   | `QHash<QString, T*>`, range-for / iterators        | No KScope `QDict` was case-insensitive                                                                                      |
| `QPtrList<T>`, `QValueList<T>`                | `QList<T*>`, `QList<T>`                            |                                                                                                                             |
| `QMemArray<T*>`                               | `QList<T*>`                                        | `resize(n, QGArray::SpeedOptim)` → `resize(n)`                                                                              |
| `QStack<T>` (Qt 3: stores `T*`)               | `QStack<T*>`                                       | Qt 6 `QStack` stores values and asserts on empty `pop()`/`top()`; `dotparse.ypp` uses helpers returning `nullptr` like Qt 3 |
| `qHeapSort(list)`                             | `std::sort(list.begin(), list.end())`              |                                                                                                                             |
| `setAutoDelete(true)`                         | `qDeleteAll()` / `delete` at the owning sites      | See "Ownership"                                                                                                             |
| `QRegExp`                                     | `QRegularExpression`                               | See "Regular expressions"                                                                                                   |
| `IO_ReadOnly`, `IO_WriteOnly`, ...            | `QIODevice::ReadOnly`, `WriteOnly`, ...            |                                                                                                                             |
| `QFile::setName`, `name()`                    | `setFileName`, `fileName()`                        |                                                                                                                             |
| `QDir::cleanDirPath`, `absPath()`             | `QDir::cleanPath`, `absolutePath()`                |                                                                                                                             |
| `QFileInfo::dirPath(true)` / `dirPath()`      | `absolutePath()` / `path()`                        |                                                                                                                             |
| `QFileInfo::absFilePath()`                    | `absoluteFilePath()`                               |                                                                                                                             |
| `QDir::mkdir(name, false)`, `cd(name, false)` | `mkdir(name)`, `cd(name)`                          |                                                                                                                             |
| `QTextCodec` (make output)                    | `QStringDecoder(QStringDecoder::System)`           | Keeps locale decoding of compiler output                                                                                    |
| `QCustomEvent`                                | `QEvent` subclass, `QEvent::Type(6924)`            | `DirScanEvent` keeps its 1.6.2 ID; the QThread redesign is in "Project & scanning"                                          |
| `QTimer::start(ms, true)`                     | `setSingleShot(true); start(ms)`                   |                                                                                                                             |
| `s.at(0)` / `s[0]` on a possibly empty string | `s.startsWith(c)` or an explicit `isEmpty()` check | Qt 3 returned a null char; Qt 6 asserts                                                                                     |

## Ownership

Every Qt 3 container that had `setAutoDelete(true)` owned its items. Each one is now
marked with the comment `// owns its items (was auto-delete in 1.6.2)` and deletes items
explicitly where Qt 3 did it implicitly:

| Container                                        | Deleted in                                                                        |
|--------------------------------------------------|-----------------------------------------------------------------------------------|
| `CallTreeManager::m_lstDialogs`                  | destructor, `closeAll()`, `loadOpenDialogs()` (failed load), `slotRemoveDialog()` |
| local `fll` in `EditorTabs::showBookmarks()`     | before each `clear()`                                                             |
| `GraphNode::m_dictOutEdges`                      | destructor, `removeOutEdges()`, `removeInEdges()` (via the head node)             |
| `GraphWidget::m_dictNodes`                       | destructor, `removeDisconnected()`, `slotRemoveNode()`                            |
| `Project::Session::fllOpenFiles`, `fllBookmarks` | new `~Session()` (both sessions in 1.6.2 set auto-delete)                         |

`Session` must not be copied (it would double-delete); it is only passed by reference.

## Regular expressions

| Site                                                                | Kind                           | Notes                                                                                                      |                                                                                |
| ---------------------------------------------------                 | ------------------------------ | -------                                                                                                    |                                                                                |
| `makefrontend.cpp` `RE_FILE_LINE`, `RE_ENTER_DIR`, `RE_EXIT_DIR`    | unanchored, `static const`     | Pattern text unchanged; `RE_ENTER_DIR` still needs make's backtick quoting (fixed in "Tool backends port") |                                                                                |
| `newprojectdlg.cpp` file-type check                                 | anchored (was `exactMatch`)    | `QRegularExpression::anchoredPattern()`                                                                    |                                                                                |
| `projectfilesdlg.cpp` filter, `searchresultsdlg.cpp` simple pattern | wildcard, unanchored           | `wildcardToRegularExpression(..., UnanchoredWildcardConversion \                                           | NonPathWildcardConversion)`, so `*` also matches `/` as in Qt 3 (needs Qt 6.6) |
| `searchresultsdlg.cpp` plain text / regexp                          | escaped / raw                  | `CaseInsensitiveOption` when the user unchecks case sensitivity                                            |                                                                                |
| `symbolcompletion`, `symboldlg`                                     | unanchored                     | `capturedTexts().first()` → `captured(0)`                                                                  |                                                                                |

The make regexes were checked against every line of
`tests/baseline/fixtures/make/broken.out`, comparing old and new behavior. In
`QRegularExpression`, `.` still matches `\r`, so CRLF output behaves as before.

## Behavior differences to know about

- **Text encoding:** Qt 6 `QTextStream` reads and writes UTF-8 by default; Qt 3 used the
  locale's encoding. Files KScope writes (`cscope.files`, saved queries, call trees) are
  identical on UTF-8 locales and differ only for non-ASCII paths on non-UTF-8 locales.
- **Stream buffering:** `Project::storeFileList()` and `addFile()` now call `flush()`
  before closing the file, because Qt 6 `QTextStream` buffers its output.
- **Hash order:** `QHash` iterates in a different order than `QDict`. Saved and exported
  call graphs list nodes and edges in a different order (same content), and
  `GraphNode::getFirstNeighbour()` may pick a different neighbour first.
- **Duplicate keys:** `QDict::insert` kept duplicate keys, `QHash::insert` replaces.
  This matters only if a `cscope.files` lists the same path twice
  (`ProjectFilesDlg::addItem`); the file now appears once.

## Encoder

`src/encoder.cpp` (hex encoding of call text in saved call-tree files) is the first
fully ported file. It compiles in the `kscope_ported` library and has a Qt Test
(`tests/port/tst_encoder.cpp`, CTest `encoder`).

- **Fixed:** 1.6.2 decoded the hex digit `A` as 17 (`HEX_TO_CHAR` used `> 'A'`). Saved
  files containing a byte with an `A` nibble (`:` is 0x3A) were read back wrongly; the
  port reads them correctly.
- **Kept:** for bytes ≥ 0x80, `encode()` shifts a signed `char` and writes `/` instead of
  the hex digit `F`. `decode()` reverses it, so round trips work but the text is not
  standard hex. The test records this with `QEXPECT_FAIL`.

## Known 1.6.2 quirks kept

- `newprojectdlg.cpp` and `searchresultsdlg.cpp` called `stripWhiteSpace()` without
  using the result, so the text was never trimmed. The port keeps that behavior (the
  statements are replaced by a comment); trimming would be a deliberate behavior fix.

## See also

- [Building the Qt 6 port](building.md): the `kscope_ported` library and the tests
- [KDE 3 API inventory](kde-api-inventory.md): the APIs still to port
- [Formats](../baseline/formats.md): saved-file formats the port must keep reading
