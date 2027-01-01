# Contributing to DKR-R

## The pattern

First-party code lives in `runtime-recomp/`, `modding/` and `scripts/` and is
edited in place. Third-party code is changed only through `patches/manifest.json`
patch sets against `extern/`. Nothing stages, copies, string-replaces or swaps
first-party sources at configure time. Register guest hooks in
[`hooks.toml`](runtime-recomp/guest-hooks/hooks.toml) and symbol tables in
[`runtime-recomp/symbols/`](runtime-recomp/symbols/). See [the project rules](AGENTS.md)
for the two owned payload stages. Never edit generated functions directly.

The pattern guard (`scripts/pattern_guard.py`), the local hooks and the
required CI checks all enforce this, so a change that breaks it fails before it
can merge.

Keep website source, server implementations and deployment files outside
this repository. The [pattern guard baseline](architecture/pattern-guard-baseline.txt)
must stay empty.

## Local setup

You need Git and Python 3.11 or newer. `Setup-macOS.sh`, `Setup-Linux.sh` and
`Setup-Windows.cmd` install the git hooks after the prerequisite checks (pass
`--skip-hooks` to opt out), or run `python3 scripts/bootstrap_hooks.py`
directly. With a global `core.hooksPath`, git won't run the repository's hooks,
and the bootstrap prints how to opt this checkout in. Then:

```sh
python3 scripts/check.py               # pattern guard, tooling, metadata and asset checks
python3 scripts/check.py --suite all   # everything CI runs that needs no ROM
```

On Windows use `python` in place of `python3`. See `docs/DEVELOPMENT.md` for
host builds and tests.

## Lint and format

| Area | Tool | Config |
|---|---|---|
| Python | ruff (`E`, `F`, `W`, `I`) | `pyproject.toml` |
| Python types | pyright, strict on new tooling scripts | `pyproject.toml` |
| C/C++ format | clang-format 18 | `.clang-format` |
| C/C++ lint | clang-tidy 18 | `.clang-tidy` |
| C/C++ warnings | `dkr_enable_warnings(<target>)` | `runtime-recomp/cmake/Warnings.cmake` |
| CMake | gersemi | `.gersemirc` |
| Shell | shfmt, shellcheck | `.editorconfig` |
| Workflows | actionlint, zizmor | `.github/workflows/` |

clang-format, clang-tidy and the sanitizer build all use LLVM 18. Bump them
together or not at all, since two majors format the same file differently.

Existing code is grandfathered, not exempt. `pyproject.toml` carries a
generated per-file baseline of the ruff rules each existing file still trips.
New files get no entry, and the baseline only shrinks. Don't hand-edit it to
make a new finding go away; fix the code. clang-tidy runs on the lines you
changed, so untouched legacy code doesn't block you.

## Adding a feature

1. Work in the relevant first-party [module](runtime-recomp/README.md#source-map).
2. Register new sources and test targets in the appropriate CMake files.
   Use the existing [test helpers](runtime-recomp/cmake/ProjectTests.cmake)
   when the target has the same setup.
3. Register settings, launcher pages and owned services in their registries
   instead of patching literals.
4. Add tests under `runtime-recomp/tests/`.
5. Fill in the PR template, including the platforms you built.

## Fixing a dependency

1. Keep the pinned checkouts under `extern/` untouched.
2. Prepare a unified diff against the pinned revision and store the
   `*.patch` file under `patches/<dependency>/`.
3. Register the patch and its SHA-256 in [the manifest](patches/manifest.json).
4. Run `python3 scripts/apply_dependency_patches.py --check` to validate
   the ordered patch stack against the available checkouts.

## Changing online behaviour

For a cross-play breaking change, both owners must approve the deliberate
edit to [the identity header](runtime-recomp/src/game/netplay/legacy_identity.hpp).
Follow the [online identity guide](docs/contracts/ONLINE_IDENTITY.md).
Package version, network release and simulation identity are separate.

## Review and merging

`main` and `release/*` are covered by a repository ruleset; the intended
settings are in `.github/ruleset-main.json`:

- Changes go through a pull request. The repository admin can bypass this for a
  hotfix push; the ruleset log records it.
- The required checks are `lint`, `linux`, `macos (macos-15)`,
  `macos (macos-15-intel)`, `windows`, `asset-scan`, `dependency-lock`,
  `tooling` and `workflow-lint`. Skipping local hooks with `--no-verify`
  changes nothing about mergeability.
- No approval is required. The required checks are the gate.
- Force-pushes and branch deletion are blocked.

See [the development guide](docs/DEVELOPMENT.md) for the local checks.

## Release

Build release packages locally from the reviewed source and prepared
inputs. Follow [Releasing DKR-R](docs/RELEASING.md) for validation,
signing and draft preparation.
