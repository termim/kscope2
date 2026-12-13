# Stack probe

A throwaway program that checks the Qt 6 + KTextEditor target stack for the KScope port.
It is evidence for [ADR-0001](../../docs/port/adr-0001-target-stack.md), **not** the start
of the real CMake build.

```sh
tools/stack-probe/run-probe.sh               # configure, build, self-test, list libraries
PROBE_DEBUG=1 tools/stack-probe/run-probe.sh # also print the probe's debug log
```

Exit codes: 0 all checks passed, 1 a check failed, 2 a tool is missing or the build
failed. Requirements: CMake, Qt 6 (Core, Widgets), ECM, KF6 TextEditor and Config.

| File                   | Purpose                                                     |
|------------------------|-------------------------------------------------------------|
| `CMakeLists.txt`       | Finds ECM, Qt 6 and KF6; does not use `KDECompilerSettings` |
| `main.cpp`             | Keyword, editor/bookmark and KConfig-vs-QSettings checks    |
| `fixtures/cscope.proj` | KScope 1.6.2 project file with escaping edge cases          |
| `run-probe.sh`         | Build and run script                                        |
| `RESULTS.md`           | Recorded results used by the ADR                            |

The probe binary can also run interactively (`stack-probe --repo .` without
`--self-test`) and shows the editor with the bookmark set.
