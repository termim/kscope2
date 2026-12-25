# Releases

One command makes a release: `tools/release/release.py create <version>`. It changes the
version in all files, pushes, waits for the CI, and publishes the packages that the CI
has tested.

## Release notes

A change that users or packagers would notice adds an entry under `Unreleased` in
`ChangeLog`, in the same commit.

The two files have different readers:

| File        | What it has                                                | Used for                                                                   |
|-------------|------------------------------------------------------------|----------------------------------------------------------------------------|
| `ChangeLog` | One entry for each change, of all versions                 | The text of the release on GitHub                                          |
| `NEWS`      | A short text for users, only about the changes that matter | The first paragraph becomes the description of the release in the metainfo |

The first change after a release adds the section to `ChangeLog`, above that of the last
version. An entry starts with `* New:`, `* Changed:` or `* Fixed:`, and further lines are
indented by two spaces:

```
Unreleased

* New: The query window can do something new, which needs a longer text and
  a second line
* Fixed: Something was wrong

2.2.0 (24-Dec-2026)
```

`NEWS` is about one version only. Write its new text at any time before the release, in
place of the old one, with this title:

```
KScope2 Unreleased
==================

The query window can do something new.

- Details, as a list.
```

The first paragraph must be a sentence and not a list. Software centres show it.

`release.py create` puts the version and date in place of both headings, and stops if one
of the texts is missing. Until then, `release.py check` compares the last version in
`ChangeLog` with the other files, and leaves out `NEWS`.

## What a release changes

`create` changes these files, and commits them as `chore: release <version>`:

| File                                        | Change                                                                        |
|---------------------------------------------|-------------------------------------------------------------------------------|
| `CMakeLists.txt`                            | The version in `project()`                                                    |
| `ChangeLog`                                 | `Unreleased` becomes `<version> (<date>)`, such as `2.2.0 (24-Dec-2026)`      |
| `NEWS`                                      | The version and date in the title                                             |
| `src/io.github.termim.kscope2.metainfo.xml` | A new first `<release>` with the first paragraph of `NEWS`                    |
| The three specs in `packaging/`             | `Version:`; on Fedora and ROSA, also `Release:` back to `1`                   |
| `packaging/fedora/kscope2.spec`             | A new first entry in the `%changelog`                                         |
| `packaging/opensuse/kscope2.changes`        | A new first entry                                                             |
| `packaging/debian/changelog`                | A new first entry with the revision `-1`                                      |
| `po/`                                       | The version in the template; `tools/i18n/messages.sh extract merge` does this |

The entries for the packages only say that the version is new. The packager in them is the
user of git (`user.name` and `user.email`).

## Making a release

You need:

- The branch `main` with all changes committed, and nothing on GitHub that you do not have
- The texts in `ChangeLog` and `NEWS`
- git, the tools of gettext, and `gh`, the command line program of GitHub, after
  `gh auth login`
- Passing tests. `create` does not run them; the CI does after the push. Run them before,
  as in [Building and testing](building.md#tests), to find failures early

Then run:

```sh
tools/release/release.py create 2.3.0
```

It does these steps:

1. Checks the state, and reports all problems at once
2. Updates the files, and checks that they agree
3. Commits them
4. Lists the commits to push, and **asks for permission**
5. Pushes `main`
6. Waits until the CI has passed for exactly this commit
7. Tags this commit as `v<version>`, and pushes the tag
8. Waits for the Release workflow, which publishes the release
9. Prints the address of the release

The question in step 4 is the only one. A yes allows the push of `main` **and** of the
tag, and the tag publishes the release at once. Only `y` or `yes` is a yes. After any
other answer, or without a terminal, nothing is pushed, and `create` prints how to
continue and how to undo the commit.

The CI usually takes about a quarter of an hour, but sometimes much longer. `create` looks
every 30 seconds; `--interval` changes that. It never pushes with force.
`KSCOPE_RELEASE_DEBUG=1` shows each command that it runs.

## If something stops

`create` keeps no state. It reads from the files, git and GitHub what is done already, so
**run the same command again** to continue. It asks again if there is still something to
push or to tag.

| What happened                                                    | What to do                                                                                                                                                                                                          |
|------------------------------------------------------------------|---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------|
| A failure or Ctrl+C before the commit                            | Nothing: `create` has restored all files                                                                                                                                                                            |
| Ctrl+C while it waits, or no connection                          | Run the command again                                                                                                                                                                                               |
| The CI failed for a reason outside of KScope2                    | `gh run rerun <id> --failed`, then run the command again                                                                                                                                                            |
| The CI failed because of a fault, or you find one before the tag | Commit a fix on `main`, then run the command again. It tags the fix, not the release commit                                                                                                                         |
| The CI was cancelled                                             | If somebody pushed to `main` during the wait: pull, then run the command again. Otherwise as for a failure                                                                                                          |
| The Release workflow failed                                      | `gh run rerun <id> --failed`, then run the command again. Nothing is published before its last step                                                                                                                 |
| The Release workflow finds no CI run that passed                 | Its message says why. If the CI can still pass for this commit, wait for it or repeat it, then repeat the Release run. If the commit was not the last one of a push to `main`, it has no CI run: make a new version |
| The CI run is older than 30 days                                 | GitHub no longer repeats it, but its packages can still be published                                                                                                                                                |
| The CI run is older than 90 days                                 | GitHub has deleted its packages: make a new version                                                                                                                                                                 |

The entry in `ChangeLog` for a fix after the release commit goes into the section of the
new version. `create` does not go on while there is an entry under `Unreleased`, as the
text of the release would lack it.

The Release workflow uses the files of the tag, also when it is repeated. A fault in the
workflow itself therefore needs a new version.

## By hand

`create` only saves work. The same steps without it:

1. Change the files in [the table above](#what-a-release-changes), and run
   `tools/i18n/messages.sh extract merge`.
2. Check them: `tools/release/release.py check v<version>` and
   `tools/release/release.py notes <version>`.
3. Commit, and push `main`. The release commit must be the last one of the push, as the CI
   runs only for that one.
4. Wait until the CI has passed. `tools/release/release.py ci-run HEAD` then prints the id
   of the run.
5. `git tag v<version>`, and `git push origin v<version>`. This publishes the release.

## What is published

`.github/workflows/release.yml` starts when the tag is pushed. It checks the version in
all files again, looks for the CI run of the same commit on `main`, and publishes the
packages of this run. It does not build them a second time. Without a CI run that passed,
it stops.

The release has the sources as `kscope2-<version>.tar.gz`, the
[five packages](packaging.md#packages) and the three source rpms. Each of these files has
a checksum file with the same name and `.sha256` at the end. The text of the release is
the section of `ChangeLog`. If a step fails, nothing is published.

To check a download, put its checksum file into the same directory:

```sh
sha256sum --check <file>.sha256
```

## Commands of release.py

| Command                         | What it does                                                                               |
|---------------------------------|--------------------------------------------------------------------------------------------|
| `release.py create <version>`   | Makes a release, or continues one                                                          |
| `release.py check [v<version>]` | Compares the versions and dates in all files; with a tag, none may be open or `Unreleased` |
| `release.py notes <version>`    | Prints the section of `ChangeLog` as Markdown                                              |
| `release.py ci-run <commit>`    | Prints the id of the CI run for the push of a commit to `main`, if it passed               |

The exit status is 0 on success, 1 after a failure or a no, and 130 after Ctrl+C. The
tests `release` and `release-create` cover the commands.

## See also

- [Translations and packaging](packaging.md): packages, CI
- [Building and testing](building.md): build, tests
