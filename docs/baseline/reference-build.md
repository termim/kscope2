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

| Area   | 2008 tools                                                           | Current tools                                                                         |
|--------|----------------------------------------------------------------------|---------------------------------------------------------------------------------------|
| cscope | 15.6; `cscope: N lines` header with `-v`                             | 15.9; identical query output                                                          |
| ctags  | Exuberant 5.7; no extra fields, no warnings                          | Universal 6.1; adds `typeref:` fields, warns that the `l` label kind letter is reused |
| make   | 3.81: ``Entering directory `…'`` (backtick)                          | 4.4: `Entering directory '…'` (straight quote), which `RE_ENTER_DIR` does not match   |
| gcc    | 4.3: one line per diagnostic                                         | 14: adds source and caret lines                                                       |
| config | `kscope_config` prints its debug prefixes in both (see `formats.md`) |                                                                                       |

### Not yet captured: saved files (`fixtures-2008/saved/`)

Saved query pages and call-tree/graph files can only be produced through the GUI, and
the container has no GUI automation. To capture them manually:

1. `tools/reference/run.sh --vnc` and connect a VNC viewer to `localhost:5900`.
2. Project > New Project: name `baseline`, location `/tmp`, source root
   `/repo/tests/baseline/sample`; add all files.
3. Run "References to `log_msg`" and "Definition of `log_msg`", and lock both pages.
4. Open "Functions called by `run_app`" (called tree), "Functions calling `log_msg`"
   (calling tree) and a call graph for `run_app`; expand a few nodes.
5. Project > Close Project, so the pages and trees are written to `/tmp/baseline/`.
6. `run.sh --shell`, then copy every file from `/tmp/baseline/` except `cscope.*` into
   `/repo/tests/baseline/fixtures-2008/saved/`. Run `chown -R <uid>:<gid>` on it,
   because the container runs as root.

## Filling in the checklist

`docs/baseline/checklist.md` has a "Reference result" field for every `BL-NNN` item.
Using `run.sh --vnc` and the sample project, record for each item: `OK` when it matches
"Expected", or a short description of what happened, plus the date. Expected results
that were derived from the code are marked `(code-derived)`; confirm those first.
