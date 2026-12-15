# KScope 1.6.2 reference build

A container that builds **this source tree, unmodified**, on its original platform, so
the 1.6.2 behavior can be observed directly and compared with the Qt 6 port.

## Outcome

| Attempt                                | Result                                             |
|----------------------------------------|----------------------------------------------------|
| A: build this tree on Debian 5 "lenny" | **Works.** Builds, installs and starts under Xvfb  |
| A2: lenny's packaged `kscope 1.6.2-1`  | Not needed; the package is available as a fallback |
| B: Trinity (TDE) packaged KScope       | Not attempted (A succeeded)                        |

The only build issue was a missing link dependency: `-lkateinterfaces`
(`src/Makefile.am`) is provided by `kdebase-dev` in KDE 3, not by `kdelibs4-dev`. No
source change was needed.

## Environment

| Component  | Version in the image                                 |
|------------|------------------------------------------------------|
| Base image | `debian/eol:lenny` (Debian 5.0.10), pinned by digest |
| KDE        | 3.5.10 (`kdelibs4-dev`, `kdebase-dev`)               |
| Qt         | 3.3.8b (`libqt3-mt-dev`)                             |
| Compiler   | gcc/g++ 4.3.2                                        |
| cscope     | 15.6                                                 |
| ctags      | Exuberant Ctags 5.7                                  |
| Graphviz   | 2.20.2                                               |
| make       | GNU Make 3.81                                        |
| X          | Xvfb + x11vnc for headless use                       |

Packages come from `archive.debian.org`. The archive's signing keys have expired, so the
Dockerfile installs with `--force-yes` and `Acquire::Check-Valid-Until=false`. Do not
reuse this pattern for anything other than a local, offline reference.

## Build

From the repository root:

```sh
tools/reference/run.sh --build
```

The image is built from the pristine 1.6.2 source, the local git tag `v1.6.2` (commit
`d18840c`), not from the working tree: the port removed the autotools files that the
1.6.2 build needs. `run.sh --build` extracts `git archive v1.6.2` into a temporary
directory, copies the Dockerfile next to it and runs `docker build` there. The tag is not
pushed; in a fresh clone create it first with `git tag v1.6.2 d18840c` (`run.sh` exits
with code 2 and prints this command when the tag is missing).

Inside the image the tree is configured with
`./configure --prefix=/usr --with-qt-dir=/usr/share/qt3` and installed to `/usr`, so KDE
finds `kscope_config`, `kscopeui.rc` and the icons under `/usr/share/apps/kscope/`.

## Run

```sh
tools/reference/run.sh            # on the host X display (may need: xhost +local:)
tools/reference/run.sh --vnc      # headless: connect a VNC viewer to localhost:5900
tools/reference/run.sh --shell    # bash in the container
```

The repository is mounted at `/repo`; the baseline sample is at
`/repo/tests/baseline/sample`. KScope's settings (`/root/.kde`) persist in the Docker
volume `kscope-reference-home`. Remove the volume to start from default settings:
`docker volume rm kscope-reference-home`.

## Known differences from a native 2008 install

- Runs as root in a container. The KDE session is minimal (no window manager under
  `--vnc`; windows open undecorated at the top-left).
- Fonts are the X core fonts from `xfonts-base`, so the default fonts and graph node
  sizes differ from a typical KDE desktop of that time.
- No KDE desktop services beyond what `kdeinit` starts on demand (for example, there
  is no Konqueror for "open with" actions).

## 2008-era tool fixtures

`tests/baseline/fixtures-2008/` was produced by running the same capture script inside
this image (the image ID is recorded in its `VERSIONS` file). This step mounts the
**working tree**, not the 1.6.2 tag; that still works after the port because it only uses
`tests/` and `src/kscope_config`:

```sh
docker run --rm --user "$(id -u):$(id -g)" -v "$PWD":/repo \
    -e REFERENCE_IMAGE="kscope-reference:1.6.2 <image id>" \
    kscope-reference:1.6.2 \
    sh /repo/tests/baseline/capture-fixtures.sh /repo/tests/baseline/fixtures-2008
```

This set is frozen; `check-fixtures.sh` does not compare it. Notable differences from the
current-tool set in `tests/baseline/fixtures/`:

| Area   | 2008 tools                                                                | Current tools                                                                         |
|--------|---------------------------------------------------------------------------|---------------------------------------------------------------------------------------|
| cscope | 15.6; `cscope: N lines` header with `-v`                                  | 15.9; identical query output                                                          |
| ctags  | Exuberant 5.7; no extra fields, no warnings                               | Universal 6.1; adds `typeref:` fields, warns that the `l` label kind letter is reused |
| make   | 3.81: ``Entering directory `…'`` (backtick)                               | 4.4: `Entering directory '…'` (straight quote), which `RE_ENTER_DIR` does not match   |
| gcc    | 4.3: one line per diagnostic                                              | 14: adds source and caret lines                                                       |
| config | The `kscope_config` of 1.6.2 prints its debug prefixes (see `formats.md`) | The port's script prints bare values                                                  |

### Saved project (`fixtures-2008/saved/`)

A project directory written by KScope 1.6.2 itself, with a session: the query pages
"References to `log_msg`" and "Definition of `log_msg`" and the history page, all locked;
`log.c` and `main.c` open; and a call graph dialogue for `run_app` with both call trees.
The tests `querywidget`, `calltree` and `parity` load these files.

| File                                               | Content                                  |
|----------------------------------------------------|------------------------------------------|
| `cscope.proj`, `cscope.files`                      | The project, its `[Session]`, file list  |
| `References_to_log_msg1`, `Definition_of_log_msg1` | Query pages                              |
| `History_1`                                        | Position history page                    |
| `run_app1`                                         | Called tree, calling tree and call graph |

The container's sample path is replaced by `$SAMPLE`; the database (`cscope*.out`) is
left out. To capture the files again, work under `/root`: it is the only directory that
survives the container, because `run.sh` uses `--rm`.

1. In `tools/reference/run.sh --shell`, run
   `cp -r /repo/tests/baseline/sample /root/kscope-sample`.
2. Start KScope with `tools/reference/run.sh` and create a project: name `baseline`, path
   `/root`, source root `/root/kscope-sample`. Add all 8 files with Tree...
3. Run "References to `log_msg`" and lock the page. Run "Definition of `log_msg`" and lock
   it, then lock the page "History 1".
4. Open `main.c` from the file list and click on `run_app` in line 19. Choose Cscope >
   Call Graph..., and in the graph choose Called Functions > Show for `run_app`. Expand
   `process_items` in the called tree, look at the calling tree, and return to the graph.
5. Project > Close Project writes the files to `/root/baseline`.
6. In `run.sh --shell`, copy every file except `cscope*.out` with
   `sed 's|/root/kscope-sample|$SAMPLE|g'` to `/repo/tests/baseline/fixtures-2008/saved/`,
   and run `chown -R <uid>:<gid>` on it, because the container runs as root.

Reopening the project in 1.6.2 sorts loaded query pages and call trees by function, in the
order of the locale (the container has only `C`). It also shows the `Encoder` bug from
[formats.md](formats.md): `:` in a call's text becomes `1`.

`run.sh --vnc` is not reliable for this: lenny's x11vnc crashes when a client disconnects
or types, and Xvfb starts without a keyboard layout in this image.

## Filling in the checklist

`docs/baseline/checklist.md` has a "Reference result" field for every `BL-NNN` item.
Using `run.sh --vnc` and the sample project, record for each item: `OK` when it matches
"Expected", or a short description of what happened, plus the date. Expected results
that were derived from the code are marked `(code-derived)`; confirm those first.
