# Reference build

Runs the original KScope 1.6.2, built from the unmodified `v1.6.2` tag of this
repository (create it with `git tag v1.6.2 d18840c` in a fresh clone), on
Debian 5 "lenny" (KDE 3.5, Qt 3.3) in a container.

```sh
tools/reference/run.sh --build    # build the image from tag v1.6.2 (about 2 minutes)
tools/reference/run.sh            # run on the host X display
tools/reference/run.sh --vnc      # run headless; VNC on localhost:5900
tools/reference/run.sh --shell    # shell in the container; repository at /repo
```

| File         | Purpose                                      |
|--------------|----------------------------------------------|
| `Dockerfile` | lenny image, KDE 3 build dependencies, build |
| `run.sh`     | Build/run helper (X11, VNC or shell)         |

The outcome, versions, known differences and the manual steps for capturing saved
files are documented in `docs/baseline/reference-build.md`.
