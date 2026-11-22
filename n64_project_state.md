# DKR-R → Nintendo Switch Port — Project State

Living status ledger for porting the recompiled Diddy Kong Racing runtime to
Nintendo Switch with devkitPro / devkitA64 + libnx.

This file is the at-a-glance state. The authoritative approved plan is:

- `C:\Users\Valencio Hoffman\.plannotator\plans\dkr-r-nintendo-switch-port-dev-2026-10-17-approved.md`

The older execution ledger at
`.superpowers/sdd/dkr-r-nintendo-switch-port-dev-2026-10-17-approved/progress.md`
is superseded by this file. Update this file, not that one.

The milestone plan, per-area work and session boundaries all live in this file
(see [Milestones](#milestones)). One milestone is worked per session; do not
start a milestone before its predecessor has recorded evidence.

## Snapshot

| Field | Value |
|---|---|
| Last verified | 2026-11-22 |
| Repository | `D:\Personal\C++\dkr-n64recomp` |
| Branch | `switch-port` (rebased on `main` after the post-fold `upstream/main` merge, `8c742a0`) |
| Project version | `1.0.15` (`VERSION`) |
| Target | Nintendo Switch homebrew, installable `DKR-R.nro` |
| Toolchain | devkitA64 r30-1 / GCC 16.1.0 / libnx 4.12.0 / switch-tools 1.13.1 |
| Build host | Windows + Ninja; WSL2/Ubuntu for the existing prepare pipeline |
| Current milestone | **M0 — BLOCKED (on-device hello only); M1 authorised — start in a fresh session** |
| Phase 1 verdict | Not playable; no game `.nro` built yet |

### Post-fold rebase (2026-11-20)

The branch now sits on the completed fold instead of the v1.0.7 beta 2 tree.

- `main` merged `upstream/main` (`53a78c3`, v1.0.15); `switch-port` was rebased
  onto that merge (`8c742a0`). One conflict, in
  `runtime-recomp/CMakeLists.txt`: the fold's `PreparedInputs.cmake` /
  `BuildInputs.cmake` includes and formatting were kept, and the
  `if(DKR_SWITCH) include(cmake/SwitchPlatform.cmake)` branch was re-added.
- `cmake --preset switch-scaffold --fresh` configures green against the folded
  tree (`build/switch-scaffold`, 2026-11-20). The cache still records
  `DKR_SWITCH=ON`, `DKR_SWITCH_HAS_EXCEPTIONS=1`, `DKR_SWITCH_HAS_RTTI=1`, and
  the `DKRSwitchHello` target is generated.
- `DKRSwitchHello` failed to compile directly after the rebase with the five
  libnx 4.x API errors recorded under M0. Fixed on 2026-11-20; the target now
  compiles and links clean (see the M0 evidence below).
- The fold replaced the first-party patch layers with source and left
  `architecture/pattern-guard-baseline.txt` empty. The old per-area issue pack
  was removed with `handover/`; this file is now the only sequencing source.
  RT64, plume and nxvk remain third-party pins; first-party Switch code belongs
  in `switch/` and `runtime-recomp/src/switch/`.

Status legend: `DONE` = exit criteria met and evidence recorded ·
`IN PROGRESS` = work landed, criteria not met · `BLOCKED` = waiting on a
dependency/decision · `NOT STARTED` · `DEFERRED` = out of phase 1.

## Status at a glance

| Milestone | Status | One-line state |
|---|---|---|
| M0 — Scaffolding | **BLOCKED** | build, v80 payload and emulator smoke done; on-device hello parked; owner authorised M1 (2026-11-22) |
| M1 — Runtime link without a GPU | **AUTHORISED** | start here; v80 payload prepared; switch configure stops at CrashReports/libcurl; RT64-off core does not compile yet |
| M2 — Renderer (RT64 + nxvk) | **NOT STARTED** | nxvk checkout present but not built/installed; no Switch window source |
| M3 — Gameplay qualification | **NOT STARTED** | Depends on M1/M2 |
| M4 — Packaging + docs | **NOT STARTED** | No `docs/SWITCH.md`, no `Package-Switch.ps1` |
| M5 — Rider readiness | **NOT STARTED** | `compile_commands.json` + deploy target exist; Rider profile/docs absent |
| M6 — Stretch (netplay, legacy mods, gyro) | **DEFERRED** | Separate plans after phase 1 |

## Phase 1 scope

### Goals

- New `switch/` CMake wrapper over `runtime-recomp/CMakeLists.txt`, configured
  with the devkitA64 toolchain, producing an installable `DKR-R.nro`.
- Offline single-player first: launcher, both US ROM revisions, rendering,
  audio, controller input, persistent saves.
- Renderer: RT64 Vulkan backend through the **nxvk** portlib (Mesa NVK for
  Tegra X1). RT64 HLSL shaders precompiled on the host and shipped in RomFS.
- All RT64 adjustments go through the project's `dkr_stage_patch` pipeline
  under `patches/switch/`; never hand-edit pinned `extern/` dependencies.

### Non-goals / gated off in phase 1

- Quick Join / WebRTC netplay (`libdatachannel`, `libjuice`, `usrsctp`).
- Legacy mod subprocess worker (homebrew has no subprocess model; iOS precedent).
- Experimental Rollback and the qualification executables.
- Automatic updater (stubbed to a clear "not supported on Switch" error).
- Gyro, Android-style mobile UI.

### Definition of done (phase 1)

- `cmake --preset switch` + build produces
  `build/switch/.../DKR-R.nro` with zero edits to `extern/`.
- Desktop presets and existing platform builds are unaffected (all Switch
  behavior behind `DKR_SWITCH`).
- On device: boots to launcher, imports the Switch revision (US Rev A/v1.1,
  v80), plays offline with
  audio + controller + persistent saves.
- Netplay/mod/rollback features report unsupported instead of crashing.
- The `switch/` project opens in JetBrains Rider, configures/builds with the
  devkitA64 profile, and can build-and-deploy a `.nro`.

## Verified environment (2026-11-03)

From `dkp-pacman -Q` and tool invocations on this machine:

| Component | Version |
|---|---|
| devkitA64 | r30-1 |
| devkitA64 GCC | 16.1.0-1 |
| devkitA64 newlib | 4.6.0.20260123-4 |
| libnx | 4.12.0-1 |
| switch-tools | 1.13.1-1 |
| switch-cmake | 1.5.2-1 |
| switch-sdl2 | 2.0.14-1 |
| switch-libzstd | 1.5.7-1 |
| switch-mbedtls | 2.28.10-1 |
| switch-zlib | 1.2.11-3 |
| switch-libexpat | 2.2.5-3 |
| CMake | 4.4.3 |
| Ninja | 1.13.2 |
| Docker | Required only for `scripts/Build-NXVK.ps1` |

Environment variables: `DEVKITPRO=C:\devkitPro`, `DEVKITA64=C:\devkitPro\devkitA64`.

Not yet satisfied:

- `C:\devkitPro\portlibs\switch\lib\pkgconfig\nxvk.pc` is **absent** — nxvk has
  not been built/installed by `scripts/Build-NXVK.ps1`.
- `runtime-recomp/RecompiledFuncs` is **absent** — generated CPU/RSP payloads
  have not been produced for this checkout.
- No on-device validation has been performed from this host.

## Dependency triage

| Dependency | Switch plan | Current state |
|---|---|---|
| monocypher, gekkonet, hlslpp | Compile as-is | Present in `extern/` |
| zstd | `switch-libzstd` portlib | Installed |
| mbedtls | portlib or vendored static | Installed (2.28.10) |
| SDL2 | devkitPro portlib, in-process input/audio | Installed (2.0.14) |
| RT64 + plume | Vulkan backend; host-side shader precompile | `extern/rt64` present; not wired for Switch |
| nxvk (new) | Pinned `c3abea1efde44027b7e3e20b48eb55beeecd5ab4`; static portlib | Lock entry added (uncommitted); checkout present; **not built** |
| libdatachannel / libjuice / usrsctp | Gated OFF phase 1 | Present but unused |
| nativefiledialog-extended | Not available; use SD-card path + existing import flow | Android precedent exists |
| dkr-decomp, N64Recomp | Host-side only | Present; generation pipeline unchanged |
| sljit (RSP JIT) | aarch64 supported; keep interpreter fallback | Present; unverified on Switch |

## Architecture

### New Switch-owned files (already scaffolded)

```
switch/
  CMakeLists.txt                 # project(DKRSwitch), hello target, add_subdirectory(../runtime-recomp)
  CMakePresets.json              # switch-base, switch-scaffold, switch
  cmake/SwitchToolchain.cmake    # devkitA64 + switch.specs; exceptions/RTTI preserved
  cmake/deploy-nro.cmake         # FTP push to a console (sys-ftpd :5000)
  cmake/make-nacp.cmake          # NACP from nro/app.nacp.template
  nro/app.nacp.template          # display title/author/version
  src/hello.c                    # toolchain verification artifact
runtime-recomp/
  cmake/SwitchPlatform.cmake     # forced option gates, module path, dxc host shader hook
  cmake/switch/FindSDL2.cmake    # reads portlibs directly (Windows pkg-config wrapper issue)
  cmake/switch/FindNXVK.cmake    # parses nxvk.pc; imported nxvk::nxvk target
  cmake/switch/HostShaders.cmake # host dxc path for HLSL → SPIR-V
  src/switch/switch_main.cpp     # __nx_applet_type=Application; NVK env acknowledgement
  src/switch/switch_update_http.cpp # updater stub (unsupported on Switch)
scripts/Build-NXVK.ps1           # Docker cross-build + portlib install
```

### Still missing (from the approved plan)

```
runtime-recomp/src/switch/switch_platform.cpp/.hpp   # diagnostics, memory trim, build identity
runtime-recomp/src/switch/switch_rt64_window.cpp     # replacement for rt64_application_window.cpp
runtime-recomp/src/switch/switch_compat.c            # newlib gaps
patches/switch/*.patch                               # staged RT64/plume adjustments
Build-Switch.ps1                                     # prepare → configure → build → elf2nro
scripts/Package-Switch.ps1                           # RomFS staging + naming
docs/SWITCH.md                                       # build + device validation guide
```

### Existing-project edits still required

`runtime-recomp/CMakeLists.txt` currently has only two Switch branches:

1. `if(IOS OR DKR_SWITCH)` → force `BUILD_TESTING=OFF` (line 60).
2. `if(DKR_SWITCH)` → include `cmake/SwitchPlatform.cmake` (line 126).

Still needed (mirroring the Android/iOS branches):

- Force `DKR_RUNTIME_BUILD_SDL3_INPUT_HOST=OFF`.
- Gate `DKR_NETPLAY_WEBRTC`, `DKRLegacyModWorker`, `DKR_EXPERIMENTAL_RACE_TEST`,
  and qualification executables OFF on Switch.
- `DKRPortGame` branch: add `src/switch/` sources, link `SDL2::SDL2`, `nxvk`,
  libnx; swap `rt64_application_window.cpp` → `switch_rt64_window.cpp`
  (Android pattern is at lines 405–430).
- `game_main.cpp`: `#elif defined(__SWITCH__)` entry branch.
- `rt64_renderer.cpp`: `__SWITCH__` native-window branch from SDL2 WM info
  (mirror the `__ANDROID__` branch).
- Keep `DKR_RUNTIME_BUILD_RT64=ON` with the Vulkan renderer path.

## Milestones

### Session protocol

One milestone per session. The sessions share one checkout, so run one at a
time. Do not start a milestone until its predecessor is `DONE` with recorded
evidence.

Every session:

- works on `switch-port` and keeps Switch behaviour behind `DKR_SWITCH`;
- never edits `extern/` in place (third-party fixes are `patches/<dep>/` plus a
  `patches/manifest.json` entry; first-party changes go in source);
- records evidence (command, path, log, error), never "works";
- runs `python scripts/check.py --suite guard` before reporting done, and
  `--suite guard,tooling` after touching scripts or CMake;
- ticks a device-only criterion only after an on-device observation.

Reference material, read-only and outside this repository:
`D:\Personal\C++\DK64Recomp-NX` — a shipped Switch port of a Rainchus-lineage
N64 recompilation with a different renderer. Read its `switch/` layer for
platform behaviour, not for game or renderer code. It is GPL-3.0; do not copy
code from it without deciding the licence deliberately.

### M0 — Scaffolding — BLOCKED (on-device hello only; build, payload and emulator smoke done)

**Goal:** `switch/` configures under the devkitA64 toolchain; a hello `.nro`
boots on device; the existing host prepare pipeline still runs unchanged.

**Exit criteria:**

- [x] `switch-scaffold` configure succeeds and both exceptions/RTTI checks pass.
- [x] `DKRSwitchHello` builds and produces `dkr-switch-hello.nro`.
- [ ] The `.nro` boots on a homebrew-capable Switch and prints the banner.
      **Blocked**: no console reachable from this host (probes below).
- [x] Host prepare produces the ELF + N64Recomp payload the Switch build links
      (US Rev A/v80) + the RSP. Produced 2026-11-21; see the evidence below.
- [x] Scaffolding is committed on `switch-port` (see changelog).

**Verified evidence (2026-11-20/21, this session):**

*Configure and build.* Run from `switch/`:

```text
cmake --preset switch-scaffold --fresh          -> exit 0
  Build files have been written to: D:/Personal/C++/dkr-n64recomp/build/switch-scaffold
cmake --build ../build/switch-scaffold --target DKRSwitchHello      -> exit 0
  [1/3] Building C object CMakeFiles/DKRSwitchHello.dir/src/hello.o
  [2/3] Linking C executable DKRSwitchHello.elf
cmake --build ../build/switch-scaffold --target DKRSwitchHello_nro  -> exit 0
  [1/2] Building NRO executable target DKRSwitchHello_nro
```

- `build/switch-scaffold/CMakeCache.txt` still records `DKR_SWITCH:BOOL=ON`,
  `DKR_SWITCH_HAS_EXCEPTIONS=1`, `DKR_SWITCH_HAS_RTTI=1`.
- Artifact: `D:\Personal\C++\dkr-n64recomp\build\switch-scaffold\dkr-switch-hello.nro`,
  198,853 bytes, 2026-11-20 15:22:04. Header magic `NRO0` at offset 0x10.
- `DKRSwitchHello.elf`: `ELF64`, `Machine: AArch64`, `Type: DYN`.
- Target naming: `DKRSwitchHello` builds only the ELF; the `elf2nro` step is the
  `DKRSwitchHello_nro` target. The previous ledger instruction implied the ELF
  target also produced the `.nro`; it does not.
- Build log (`%TEMP%\dkr-hello-build.log`) has no warning or error lines.

*libnx 4.12 API fixes in `switch/src/hello.c`* (the five recorded errors are
gone): `consoleInit(NULL)`, `padConfigureInput(1, HidNpadStyleSet_NpadStandard)`
plus `PadState pad` / `padInitializeDefault(&pad)` / `padUpdate(&pad)` /
`padGetButtonsDown(&pad)`, `HidNpadButton_Plus | HidNpadButton_Minus`,
`svcSleepThread(...)` instead of `napms`, plus `armGetSystemTick*`,
`hosversionGet`/`HOSVER_*` and `appletGetAppletType` in the banner. The banner
still exits on `+`/`-` or after five seconds and keeps
`__nx_applet_type = AppletType_Application` (the weak symbol libnx reads for
title-mode memory).

*Device boot — not performed; console not reachable.* Probes from this host:

```text
Get-PnpDevice -PresentOnly | ? FriendlyName -match 'Nintendo|Switch'
  -> no Nintendo/Switch USB device (only PCIe "Switch Port" and Hyper-V matches)
arp -a                        -> only 192.168.0.1/.54/.73/.107/.114/.160/.184/.188/.243
TCP connect :5000 (sys-ftpd) on each of those hosts -> none open
nxlink.exe -r 3 build\switch-scaffold\dkr-switch-hello.nro
  -> "pinging switch" / "No response from Switch!" (exit 1)
nxlink.exe -a 192.168.0.255 -r 3 <same nro>
  -> "Connection to 192.168.0.255 failed" (exit 1)
```

*Emulator smoke (2026-11-22) — evidence for the toolchain, not the device
criterion.* Eden v0.2.1 (Vulkan/NVIDIA, docked) loaded
`build\switch-scaffold\dkr-switch-hello.nro`
(sha256 `572ee55ba568a698f793bd399f0d86ca2e77694aa97abde63e1df2bb107f3aaa`)
and displayed:

```text
DKR-R Switch scaffolding OK
built Nov 20 2026 15:21:57
firmware 22.0.0, applet type 0 (0 = Application/title)
Press + or - to exit (auto-exit in 5s).
alive 1s
```

That proves devkitA64 → switch.specs → elf2nro → libnx init → console output on
an emulated Horizon, and that the NRO requests Application (title) mode. It does
not exercise Horizon memory/title budgets, VI, or NVK, so the on-device criterion
below stays open.

What is missing: a powered-on homebrew-capable console on `192.168.0.0/24`
running the Homebrew Menu in **title mode** with the netloader (`nxlink`)
listener, or its IPv4 address for the `dkr-switch-deploy` FTP path
(`sys-ftpd`, port 5000). No SD/removable volume is mounted either
(`Get-Volume` lists only `Fixed` drives), so there is no card path to copy to.
Nothing was copied to a console.

*Host prepare pipeline — not run; input missing.* State of the checkout:

```text
build/generated                     absent
build/prepared                      absent
build/decomp                        absent
runtime-recomp/RecompiledFuncs      absent
runtime-recomp/RecompiledRSP        present (tracked aspMain.cpp, 74,624 B)
```

ROM dumps found and their SHA-1 (the gate in `scripts/compose_payloads.py`):

| File | Size | SHA-1 | Verdict |
|---|---|---|---|
| `C:\Users\Valencio Hoffman\Downloads\DKR-R-1.0.6-Windows-x64\Diddy Kong Racing (USA) (En,Fr) (Rev 1).z64` | 12,582,912 | `6d96743d46f8c0cd0edb0ec5600b003c89b93755` | retail US Rev A/v1.1 (**v80**) — the Switch primary |
| `...\Diddy Kong Racing (Europe) (En,Fr,De) (Rev 1).z64` | 12,582,912 | `b7f628073237b3d211d40406aa0884ff8fdd70d5` | Europe dump; not a supported US revision |
| US v1.0 (**v77**) | — | expected `0cb115d8716dbbc2922fda38e533b9fe63bb9670` | **not present**; desktop-only under the scope decision |

The v80 dump is also what the runtime itself will identify. `rom_revision.cpp`
classifies a ROM by `XXH3_64bits` over the canonical image; computed with the
vendored `extern/n64-modern-runtime/thirdparty/xxHash`:

```text
usa rev1: B55D4348B9AB07F5   == kUsV80Xxh3 (rom_revision.hpp)
header: entry 0x80100400, name "Diddy Kong Racing   ", game code NDYE, revision byte 1
```

Searches: `D:\Personal\C++` (depth 5) and `Downloads`/`Documents`/`Desktop`
(depth 3) for `*.z64/*.v64/*.n64`; a `D:\` search (depth 6) timed out at 180 s
after finding only `D:\Personal\C++\quest64\yoshi_story.z64`. No US v1.0 dump.

The v77 gate would reject the Europe dump (read-only failure; it exits before
creating any target), kept as the reason a v77 payload cannot be fabricated:

```text
python scripts\compose_payloads.py rom --revision 77 "<Europe Rev 1>.z64" build\decomp\v77\baseroms\baserom.us.v77.z64
compose_payloads: ...\Diddy Kong Racing (Europe) (En,Fr,De) (Rev 1).z64:
  SHA-1 b7f628073237b3d211d40406aa0884ff8fdd70d5,
  expected 0cb115d8716dbbc2922fda38e533b9fe63bb9670 (US v77)
exit 1; build/decomp was not created
```

Pipeline prerequisites that are already in place, and what is not:

- WSL2 is installed (`Default Version: 2`, distro `Ubuntu`); Ubuntu has
  `python3 3.12.3`, `cmake`, `ninja`, `rsync`. `mips-linux-gnu-ld` is absent and
  the pipeline installs `binutils-mips-linux-gnu` via `sudo apt-get` unless
  `-SkipApt` is passed with the packages pre-installed.
- `extern/dkr-decomp` is at the pinned `06cf09bab2e0a5f210d2a14a25cdf22c3c5b18c6`
  with a clean worktree; its tool submodules are uninitialised (the pipeline
  runs `git submodule update --init --recursive`).
- `build/runtime-tools/n64recomp` is absent (the pipeline configures and builds
  `N64RecompCLI`/`RSPRecomp` there).
- RSP input gate: `runtime-recomp/RecompiledRSP/aspMain.cpp` has
  `sha256 aa0f579e12b10eb7…` (LF) and the pinned `ba5cef9b93a5d0df…` (CRLF)
  admitted by the newline-equivalence check in
  `scripts/generate_replay_probe.py:audio_rsp_payload`, so the RSP payload
  passes its content check without modification.
- Host compatibility fixes made this session. The script hard-coded the
  `Visual Studio 17 2022` generator; this host has only Visual Studio 18 2026,
  so `cmake -G "Visual Studio 17 2022"` failed with `could not find any
  instance of Visual Studio`. `Get-VsGenerator` now selects the installed C++
  toolset and `Get-NativeCMake` accepts any reported VS generator. Verified by
  resolving `Visual Studio 18 2026` (toolset 18.10.12224.181) and building the
  tools with it: `N64Recomp.exe` 719,360 B and `RSPRecomp.exe` 425,984 B in
  `%TEMP%\n64recomp-vs18-test\Release`. Two tooling tests were Windows-only and
  are fixed (`str(path)` → `as_posix()` in `dkr_json_schema_tests.py`;
  `newline="\n"` in `tidy_changed_tests.py`).
- Suite state: `--suite guard` green. `--suite tooling` now fails only
  `scripts/tests/test_package_ios.py` (`test_archive_layout_and_executable_mode`:
  zip mode `0o666` vs expected `0o755`), which is unrelated to this work and
  untouched (CI runs it on Linux).
- WSL `sudo` requires a password on this host, so the pipeline's apt step
  (`binutils-mips-linux-gnu`, `clang`, `lld`, …) must be run once by the
  operator; the pipeline can then run with `-SkipApt`.
- Dependency checkouts the pipeline will clone if absent:
  `extern/libdatachannel`, `extern/sdl3`, `extern/sdl2` (rt64, gekkonet,
  monocypher, mbedtls and n64-modern-runtime are already present).

*Scope decision (2026-11-20): the Switch build links US Rev A/v1.1 (v80) as its
primary revision.* Only that dump is available and it is the newer revision.
The runtime source supports this without a platform branch: `DKR_PRIMARY_REVISION`
(`runtime-recomp/cmake/PayloadPolicy.cmake`) names the single payload to compile
as the primary symbol set, and `switch/CMakePresets.json` sets it to `80`.
Desktop presets leave it empty and keep both revisions when both are prepared.
Collateral: the executable now rejects a v1.0 ROM with
`The selected ROM revision has no linked CPU payload.` (a v80 ROM is verified
below), and the M3 criterion "both US revisions playable" applies to desktop
only; the Switch product is v80.

Implementation landed with this decision:

- `runtime-recomp/cmake/PayloadPolicy.cmake` — validates empty/77/80, requires
  the named revision's source, keeps the distinct-directory rule for dual
  builds. `scripts/tests/test_payload_policy_cmake.py` covers all eight cases
  (8/8 passing).
- `runtime-recomp/CMakeLists.txt` — `DKR_PRIMARY_REVISION` cache variable,
  conditional payload targets, symbol map only for the dual build, conditional
  link list, and the revision compile definitions on `DKRPortGameCore`.
- `runtime-recomp/src/game/game_payload.cpp` — the revision that is not linked
  answers with a zeroed record, so `RegisterGame` reports "no linked CPU
  payload" instead of failing the link.
- `switch/CMakePresets.json` — `DKR_PRIMARY_REVISION: "80"`.
- `scripts/Prepare-DKR-Runtime.ps1` — `-Revisions 77|80` (default both); a
  single revision resolves one ROM, builds one decomp ELF, composes one payload
  and calls `prepare_payloads.py --input <rev> …`.

- Prepare-pipeline host fixes after the first end-to-end attempt:
  `-Distro` (this host's default WSL distro is `docker-desktop`, so bare
  `wsl.exe` translated to `/mnt/host/d/…`); CRLF normalisation of the WSL build
  copy (the decomp checkout has `core.autocrlf=true`; 1,358 CRLF lines in
  `exceptasm.s`); an HTTPS build of the decomp's pinned binutils 2.46 (its
  script uses `ftp://ftp.gnu.org:21`, blocked here; distro binutils 2.42 fails
  to link an IDO object with `bad value`); and newline-equivalent admission for
  the pinned audio symbol maps and RSP headers (`reviewed_bytes` /
  `pinned_newline_form`; the emitted bytes are the pinned ones, so
  `identity_guard.py update --compatible` records no identity change).
  `PreparedInputs.cmake` now defaults the v77 artifacts only when
  `generated-v77` exists, and `Camera.cmake` builds only the prepared scene
  kernels, so a v80-only bundle configures.

*Host prepare — succeeded (2026-11-21).* Command (from the repo root):

```powershell
powershell -ExecutionPolicy Bypass -File scripts\Prepare-DKR-Runtime.ps1 `
  -Revisions 80 `
  -RomV80 "C:\Users\Valencio Hoffman\Downloads\DKR-R-1.0.6-Windows-x64\Diddy Kong Racing (USA) (En,Fr) (Rev 1).z64" `
  -SkipApt -SkipProbe
```

Result: exit 0, `[OK] Payloads ready …`, `Generated function files (US v80): 45`.

| Artifact | Path | Evidence |
|---|---|---|
| decomp ELF | `build\decomp\v80\build\dkr.us.v80.elf` | 12,255,376 B |
| raw N64Recomp | `build\generated\v80\RecompiledFuncs` | 40 files, 20.3 MB |
| prepared CPU payload | `build\prepared\generated-v80` | 45 files, 20.2 MB |
| prepared marker | `build\prepared\prepared.json` | `{"schema": 1, "revisions": [80]}` |
| state | `runtime-recomp\resolved-runtime-dependencies.json` | revisions `[80]`, `generatedFunctionFiles: 45`, `runtimeProbeBuilt: false` |
| RSP | `runtime-recomp\RecompiledRSP` | `aspMain.cpp` present, hash gate passes |

The bundle also holds `owned-v80`, `model-v80`, `camera-kernel-v80` and
`fixtures-v80`. No v77 directories were produced (desktop-only under the
decision).

*Switch configure after preparing.* `cmake --preset switch --fresh` now passes
the payload gate and `build\switch\CMakeCache.txt` records
`DKR_GENERATED_SOURCE_V80:PATH=…\build\prepared\generated-v80` and
`DKR_PRIMARY_REVISION:STRING=80`; it stops at the next real blocker,
`Could NOT find CURL (missing: CURL_LIBRARY CURL_INCLUDE_DIR)` from
`cmake/CrashReports.cmake` (M1 wiring).

*Native probe.* The probe target compiles and archives the generated v80 code:
`build\dkr-runtime-probe\Release\DKRRecompiledFuncsV80.lib`, 8,031,134 B,
exit 0, and the probe configure is exit 0 with `DKR_PRIMARY_REVISION=80`. The
full `DKRRuntimeProbe` build does not complete because
`DKR_RUNTIME_BUILD_RT64=OFF` leaves pre-existing runtime TUs unbuildable:
`mod_store_names.cpp`/`overlay_images.cpp` include `common/rt64_filesystem.h`
and `hle/rt64_application.h`, and `game_main.cpp` misses `camera::`,
`texture_packs::` and `achievements::` declarations. That is the same M1 wiring
the Switch build needs, not a payload problem.

**Remaining work (ordered):**

1. On-device hello boot remains open. The owner authorised starting M1 on
   2026-11-22 with this criterion parked; record it as soon as a console is
   reachable. Do not redo the build or payload work.

**Notes / rulings from the prior run:**

- `switch_compat.c` is deferred until the link actually reports missing newlib
  symbols (newlib 4.6 likely already provides `getrandom`, `posix_memalign`,
  `sysconf`).
- `FindSDL2` / `FindNXVK` parse `.pc` files directly because devkitPro's
  `aarch64-none-elf-pkg-config` is a bash wrapper on Windows and cannot be
  executed by CMake.
- Platform sources live under `runtime-recomp/src/switch/` (not `switch/src/`)
  to mirror `src/android/` and keep the `DKRPortGame` source list local.
- nxvk is GPL-2.0-or-later + Mesa licenses; static linking makes the combined
  `.nro` GPL-encumbered for recipients. `docs/SWITCH.md` and `THIRD_PARTY.md`
  must carry the notice (M4).

### M1 — Runtime link without a GPU — AUTHORISED, NOT STARTED (start here)

**Goal:** `DKRPortGame` links for aarch64 and reaches the game with the null
renderer, SDL2 audio/input, and a save file. No Vulkan.

**Platform prerequisites** (from the reference port; expect to need each):

- 64 MB address-space reservation instead of 512 GB / 4 GB in
  `librecomp/include/librecomp/addresses.hpp`; Horizon commits memory eagerly.
- Thread shims: 1 MiB stacks via `-Wl,--wrap=pthread_create`, `pthread_detach`
  no-op, core placement (main + SDL audio on 0, game/VI/timer/RSP on 1,
  graphics on 2), ultramodern priority mapping.
- `mmap`/`munmap`/`mprotect`/`getpagesize` over `aligned_alloc`.
- Save rotation with remove/rename; `std::filesystem::copy_file` ends in
  `fchmod`, which the SD driver rejects.
- `quick_exit` → `_Exit`; reset the mod context before `_exit`.
- `__SWITCH__` in the concurrentqueue semaphore path and `WindowHandle`.
- Decide mods: gate `LiveRecomp` out of the link, or add the libnx `Jit` and
  sljit configuration it needs. The RSP is statically recompiled; sljit is only
  for mods.
- SDL2 built for Switch without OpenGL/EGL (or unused EGL entry points stubbed).
  devkitPro's SDL2 portlib hardcodes `-lEGL -lglapi -ldrm_nouveau` for
  switch-mesa and must not be mixed with nxvk.
- No launcher without RT64: `runtime_ui.cpp` is only in the
  `DKR_RUNTIME_BUILD_RT64` source list and `game_main.cpp` gates
  `run_startup_screen`. Use a fixed ROM path under `sdmc:/switch/DKR-R/`.

**Exit criteria:**

- [ ] `cmake --preset switch` configures with `DKR_RUNTIME_BUILD_RT64=OFF`.
- [ ] `DKRPortGame` links for aarch64 with no Vulkan symbols.
- [ ] `__SWITCH__` entry branch in `game_main.cpp`.
- [ ] Save directory under the app's savedata/SD path, with rotation.
- [ ] Device checklist recorded: ROM load, EEPROM save/reload, audio,
  controller mapping.
- [ ] Guard suite passes.

**Current state (2026-11-22 handover):** M1 is authorised with M0's on-device
hello parked. The v80-only generated build already works host-side:

- Payload prepared: `build/prepared/generated-v80` (45 files) plus
  `owned-v80`, `model-v80`, `camera-kernel-v80`, `fixtures-v80`; raw N64Recomp
  in `build/generated/v80/RecompiledFuncs`. `prepared.json` is
  `{"schema":1,"revisions":[80]}`. The command is in
  [Verification commands](#verification-commands).
- `cmake --preset switch --fresh` passes the payload gate
  (`DKR_GENERATED_SOURCE_V80=…\build\prepared\generated-v80`,
  `DKR_PRIMARY_REVISION=80`) and stops at
  `Could NOT find CURL (missing: CURL_LIBRARY CURL_INCLUDE_DIR)` from
  `cmake/CrashReports.cmake`.
- The generated payload compiles natively:
  `build\dkr-runtime-probe\Release\DKRRecompiledFuncsV80.lib`, 8,031,134 B.
- With `DKR_RUNTIME_BUILD_RT64=OFF` the rest of the core does not compile yet:
  `mod_store_names.cpp` and `mod_store/overlay_images.cpp` include RT64 headers
  (`common/rt64_filesystem.h`, `hle/rt64_application.h`), and `game_main.cpp`
  needs `camera::reset`, `texture_packs::snapshot`, `achievements::begin`.
- Switch sources present: `src/switch/switch_main.cpp`,
  `src/switch/switch_update_http.cpp`. Missing: `switch_platform.cpp`,
  `switch_compat.c`, the `game_main.cpp` entry branch, save/audio/input paths,
  and the `DKRPortGame` source/link branch.
- Docker Desktop is stopped; nxvk is M2, so it is not needed yet.
- The M0 hello `.nro` runs in Eden v0.2.1 (firmware 22.0.0, applet type 0), so
  the emulator can smoke-test M1 without waiting for a console.

**Start order (each step produces evidence):**

1. Gate CrashReports/libcurl off under `DKR_SWITCH` (or add `switch-curl`) until
   `cmake --preset switch --fresh` reaches `FindNXVK.cmake`.
2. With `DKR_RUNTIME_BUILD_RT64=OFF`, make the core compile: gate or port the
   mod-store TUs and restore the `game_main.cpp` camera/texture_packs/
   achievements references. The probe build is the fast feedback loop:

   ```powershell
   cmake -S runtime-recomp -B build\dkr-runtime-probe -G "Visual Studio 18 2026" -A x64 `
     "-DDKRPORT_ROOT=$PWD" -DDKR_RUNTIME_BUILD_GENERATED=ON -DDKR_RUNTIME_BUILD_RT64=OFF `
     -DDKR_PRIMARY_REVISION=80
   cmake --build build\dkr-runtime-probe --config Release --parallel 8
   ```

3. Add the Switch sources/entry/save/audio/input branches to `DKRPortGame`.
4. Link natively first, then
   `cmake --build ../build/switch --target DKRPortGame_nro` (from `switch/`).
5. Emulator smoke, then the device checklist.

**Superseded evidence (kept for context):** `cmake --preset switch` used to
fail on an empty `DKR_GENERATED_SOURCE_V80`; that gate now passes with the
prepared bundle.

### M2 — Renderer (RT64 Vulkan over nxvk) — NOT STARTED

**Goal:** RT64 Vulkan presents through nxvk. Shaders are not compiled on
device: host `dxc` embeds SPIR-V at build time and `re-spirv` specialises it on
the CPU at runtime. First rendered menu and race.

**Tasks, in order:**

- Build NXVK (`scripts/Build-NXVK.ps1`) and run its own smoke ladder on device:
  `nvk_tri`, `nvk_scene`, `nvk_multi`, `nvk_textures`, `nvk_cubemap`,
  `nvk_vi_swapchain`, plus `nvk_zcull` and `nvk_desc_flush`.
- Patch plume: `volkInitializeCustom(vk_icdGetInstanceProcAddr)` instead of
  `volkInitialize`; `VK_NN_VI_SURFACE_EXTENSION_NAME`; `RenderWindow` =
  `NWindow*`; surface via `vkCreateViSurfaceNN`; `nwindowGetDimensions`.
- Presentation format `R8G8B8A8_UNORM` for the swapchain and the final VI
  pipeline (the Android RGBA patch is the precedent). Port the generic half of
  `patches/android/vulkan-surface-capabilities.patch`: `maxImageCount == 0` is
  unbounded, alpha fallback, required usage flags.
- Persist a `VkPipelineCache` so NAK compilation does not hitch on every start.
- `switch_rt64_window.cpp` replaces `rt64_application_window.cpp` (Android
  pattern). The native window is `nwindowGetDefault()`; SDL has no Switch WM
  info.
- First frame at 640x480, then 720p. Dock/undock must not crash or leak.

**Exit criteria:**

- [ ] `scripts/Build-NXVK.ps1` installs `nxvk.pc` + archives.
- [ ] NXVK ladder passes on device (list failures, do not hide them).
- [ ] `FindNXVK.cmake` links `nxvk::nxvk`.
- [ ] A DKR menu and a race render on device.
- [ ] Dock/undock is stable.
- [ ] Guard suite passes.

**Current state:** scaffolding only.

- `FindNXVK.cmake` and `HostShaders.cmake` exist.
- `extern/nxvk` is checked out at `c3abea1efde` (VERSION `26.2.2`).
- `nxvk.pc` is not installed, so the full `switch` preset would fail at the
  nxvk lookup after the generated-source gate is fixed.
- No `switch_rt64_window.cpp`, no plume Switch patches.

### M3 — Gameplay qualification — NOT STARTED

**Goal:** Both revisions playable; launcher↔game flow; widescreen/HUD/graphics
presets; Joy-Con/Pro Controller mapping; memory ceilings; cortex-a57 perf pass.

**Exit criteria:**

- [ ] Both US revisions reach gameplay (desktop); the Switch product is US Rev
      A/v80 only under the 2026-11-20 scope decision.
- [ ] Launcher and game flow work without host-only helpers.
- [ ] Controller mapping is complete and documented.
- [ ] Texture-cache/memory-pressure trim modeled on Android.
- [ ] Docked/handheld resolution presets documented and tested.
- [ ] Perf pass: applet heap sizing, optional clock boost, track benchmarks.

**Current state:** not started; depends on M1 + M2.

**Tasks:**

- Launcher and import UX. The launcher is SDL_Renderer + ImGui; use the software
  renderer unless measurement says otherwise. `runtime_ui.cpp` is only compiled
  with RT64 today — decouple it or add it explicitly for Switch. ROM import is
  NFD-based; write an NFD backend over `sdmc:` or scan a fixed folder.
- Controller mapping for Joy-Con and Pro Controller; decide SDL2
  gamecontroller vs a libnx `pad` backend.
- Memory: texture-cache ceilings modelled on Android, applet heap, title-mode
  launch.
- Performance: apm performance configuration, core placement, resolution
  presets (handheld 720p, docked 1080p, lower internal for heavy scenes).
- Lifecycle: background/resume, dock/undock, clean exit to the Homebrew Menu.

### M4 — Packaging + docs — NOT STARTED

**Goal:** Reproducible package + documentation + CI host-compile check.

**Exit criteria:**

- [ ] `scripts/Package-Switch.ps1` produces
      `DKR-R-<version>-Switch.nro` with RomFS (shader cache, notices,
      `dkr-release.json`).
- [ ] NACP version derives from `VERSION`.
- [ ] `docs/SWITCH.md` covers build, deploy, device validation, nxvk licensing.
- [ ] Device acceptance checklist appended in the style of
      `RELEASE-VALIDATION.md`.
- [ ] Nightly CI host-compile check follows the existing workflow pattern.

**Licensing:** NXVK's new files are GPL-2.0-or-later; the combined `.nro` is
GPL-3.0 because the runtime already links GPL-3.0 N64ModernRuntime. State the
source-availability obligation in `docs/SWITCH.md` and `THIRD_PARTY.md`.

**Current state:** not started. `build/switch-scaffold/dkr-release.json` exists
as a scaffold artifact only; there is no packaging script or Switch doc.

### M5 — JetBrains Rider readiness — NOT STARTED

**Goal:** Make `switch/` first-class in Rider.

**Exit criteria:**

- [ ] `switch/CMakeLists.txt` + `CMakePresets.json` are discovered by Rider.
- [ ] A Rider toolchain profile points at `switch/cmake/SwitchToolchain.cmake`.
- [ ] `CMAKE_EXPORT_COMPILE_COMMANDS=ON` is set in the preset (already true in
      `switch-base`).
- [ ] `dkr-switch-deploy` custom target pushes the `.nro` over FTP/SMB (target
      exists; untested).
- [ ] Host-only presets are not attempted by the IDE.
- [ ] CMake cache regenerates cleanly after toolchain changes.
- [ ] Rider setup documented in `docs/SWITCH.md`.

**Current state:** partial. `compile_commands.json` is generated for the
scaffold, and `switch/CMakeLists.txt` defines `dkr-switch-deploy`; no Rider
profile or documentation exists.

### M6 — Stretch — DEFERRED

Separate plans after phase 1:

- Netplay feasibility spike (mbedtls + gekkonet local rollback first; Quick
  Join/WebRTC later).
- Legacy mod import without a subprocess.
- Gyro.

## Active blockers and findings

1. **No homebrew console reachable (M0 device criterion, parked)** — no Nintendo
   USB device, no `sys-ftpd` on port 5000 on the nine ARP hosts, and `nxlink`
   broadcast/targeted retries get no response (2026-11-20). Needs the console on
   `192.168.0.0/24`, in the Homebrew Menu (title mode) with the netloader, or
   its IP for the FTP deploy path. The owner parked this on 2026-11-22 so M1 can
   proceed; the emulator run is smoke evidence only.
2. **Switch configure stops at libcurl/CrashReports** — after the payload gate,
   `cmake --preset switch --fresh` fails with
   `Could NOT find CURL (missing: CURL_LIBRARY CURL_INCLUDE_DIR)` from
   `cmake/CrashReports.cmake`. Decide `switch-curl` or gate CrashReports off on
   Switch (M1). `FindNXVK.cmake` is the next gate after that.
3. **RT64-off runtime TUs do not build (probe finding)** — with
   `DKR_RUNTIME_BUILD_RT64=OFF`, `mod_store_names.cpp`/`overlay_images.cpp`
   include RT64 headers and `game_main.cpp` misses `camera::`/`texture_packs::`/
   `achievements::` declarations. The generated payload itself builds
   (`DKRRecompiledFuncsV80.lib`, 8,031,134 B). M1 must make the RT64-off core
   compile, for the Switch build and the probe.
4. **nxvk is not installed** — the checkout exists but no portlib, so the gate
   after CrashReports will fail at `FindNXVK.cmake`'s `nxvk.pc` check.
5. **Switch game branch is not wired** — only `BUILD_TESTING` and the
   `SwitchPlatform.cmake` include are gated; `DKRPortGame` has no Switch
   sources or links.
6. **Committed locally, not pushed** — the libnx fix, the v80-primary path, the
   prepare-pipeline host fixes and this ledger are local commits on
   `switch-port`; `git push` is rejected by GitHub with no cached credential.
   `.opencode/` is untracked local tooling and is not part of the port.

## Immediate next actions

Ordered so each step produces evidence for the ledger.

1. **Start M1 in a fresh session.** Follow the M1 "Start order": CrashReports/
   libcurl, the RT64-off core, then the Switch sources/entry/link. The v80
   payload and prepared bundle are already in `build/`.
2. **On-device hello check (M0, open, whenever a console appears).**
   `nxlink -r 3 build\switch-scaffold\dkr-switch-hello.nro` or copy it to
   `sd:/switch/`; record firmware, applet type and the banner. Parked by the
   owner on 2026-11-22 so M1 can proceed.
3. **Build nxvk (M2 prerequisite).** Start Docker Desktop, then
   `scripts/Build-NXVK.ps1`; confirm
   `C:\devkitPro\portlibs\switch\lib\pkgconfig\nxvk.pc` and `libnvk*.a` exist.
4. **Renderer bring-up (M2).**
   Add `switch_rt64_window.cpp`, the `rt64_renderer.cpp` window branch, and the
   staged `patches/switch/` changes; package the host shader cache; run the
   Vulkan probe on device before full RT64.
5. **Qualify and package (M3 → M4).**
   Gameplay checklist, memory/perf pass, packaging script, `docs/SWITCH.md`,
   CI check.
6. **Rider pass (M5).**
   Toolchain profile, deploy run configuration, docs.

## Verification commands

```powershell
# Toolchain / scaffold (run both from switch/)
cmake --preset switch-scaffold --fresh           # configure (exit 0)
cmake --build ../build/switch-scaffold --target DKRSwitchHello      # ELF only
cmake --build ../build/switch-scaffold --target DKRSwitchHello_nro  # .nro
# -> build/switch-scaffold/dkr-switch-hello.nro

# Full product configure (payload gate now passes; stops at CrashReports/libcurl)
cmake --preset switch --fresh                   # run in switch/
# the preset sets DKR_PRIMARY_REVISION=80 and resolves
# DKR_GENERATED_SOURCE_V80=build/prepared/generated-v80

# Host prepare for the Switch build (verified 2026-11-21, exit 0)
powershell -ExecutionPolicy Bypass -File scripts\Prepare-DKR-Runtime.ps1 `
  -Revisions 80 `
  -RomV80 "<USA Rev 1>.z64" `
  -SkipApt -SkipProbe
# -> build/generated/v80/RecompiledFuncs (40 files, 20.3 MB)
# -> build/prepared/generated-v80 (45 files, 20.2 MB)
# -> runtime-recomp/resolved-runtime-dependencies.json

# Payload-policy unit tests (no payload needed)
python scripts\tests\test_payload_policy_cmake.py

# Hello deploy to a console running the netloader (Homebrew Menu, title mode)
C:\devkitPro\tools\bin\nxlink.exe -r 3 build\switch-scaffold\dkr-switch-hello.nro

# nxvk portlib
powershell -ExecutionPolicy Bypass -File scripts/Build-NXVK.ps1
Test-Path C:\devkitPro\portlibs\switch\lib\pkgconfig\nxvk.pc

# Deploy the game (once a .nro exists and sys-ftpd is running)
cmake --build build/switch --target dkr-switch-deploy
```

Note: presets use `binaryDir = ${sourceDir}/../build/${presetName}`, so run
CMake from the `switch/` directory (or pass `--preset` with the right source
dir).

## Risks and mitigations

| Risk | Mitigation |
|---|---|
| RT64 ↔ nxvk feature fit (compute, storage buffers, float formats on GM20B) | Probe target first; M1 before M2; fall back to reduced RT64 features if needed |
| No dxcompiler on aarch64 | Host dxc precompile into RT64 shader cache in RomFS; verify cache hits on device |
| Stock Switch CMake disables exceptions/RTTI | `SwitchToolchain.cmake` preserves them; `SwitchPlatform.cmake` asserts both at configure |
| newlib gaps | Add `switch_compat.c` only for symbols the link actually misses |
| Applet heap ~1.8 GB vs texture/upscaler budgets | Android-style memory-pressure ceilings; document docked/handheld presets |
| JIT executable memory (sljit RSP) | Homebrew allows it; keep interpreted RSP fallback selectable |
| GPL-2.0+ nxvk statically linked | SWITCH.md + THIRD_PARTY.md notices; treat combined `.nro` as GPL-encumbered |
| ROM/asset policy | No ROM or extracted Nintendo/Rare assets in the repo or package |
| Uncommitted scaffolding | M0 scaffolding committed on `switch-port` (2026-11-20, local only); keep M1 wiring on top of that commit |

## Ledger protocol

When updating this file:

1. Change `Last verified` and the affected milestone's status.
2. Record **evidence** (command, artifact path, error text), not just "done".
3. Keep exit criteria as checkboxes; tick only with evidence.
4. Add a row to the changelog below.
5. Never mark a device-only criterion done without an on-device observation.

## Changelog

| Date | Change |
|---|---|
| 2026-11-03 | Created this ledger. Verified environment, scaffold configure, hello build failure, missing generated payloads, missing nxvk portlib, uncommitted branch state. |
| 2026-11-03 | Added the `handover/` issue pack: 21 per-area issues (SW-001…SW-021) plus index and template. |
| 2026-11-20 | Rebased `switch-port` onto the post-fold `main` (v1.0.15, `8c742a0`). Re-verified scaffold configure, Switch markers and the unchanged hello failure. Recorded that the fold invalidated the old `patches/switch/` staging assumptions. |
| 2026-11-20 | M0 session: ported `switch/src/hello.c` to libnx 4.12 and built `build/switch-scaffold/dkr-switch-hello.nro` (198,853 B, ELF64/AArch64). Device boot blocked (no console reachable: no USB device, no `:5000`, `nxlink` no response). Prepare pipeline blocked (US v1.0/v77 dump absent; US Rev A/v80 dump verified by SHA-1). Guard suite passes. Committed locally; push blocked by GitHub auth. |
| 2026-11-20 | Prepare-pipeline host fixes: select the installed Visual Studio generator (VS 18 2026 here; VS 17 hard-coding failed), and make `dkr_json_schema_tests`/`tidy_changed_tests` host-neutral. `N64RecompCLI`/`RSPRecomp` verified building under VS 18. Tooling suite now fails only the unrelated `test_package_ios` zip-mode assertion. |
| 2026-11-20 | Scope decision: Switch links US Rev A/v1.1 (v80) as the primary payload (`DKR_PRIMARY_REVISION=80`). Landed `PayloadPolicy.cmake`, conditional payload targets/link, absent-revision stub in `game_payload.cpp`, `-Revisions` in `Prepare-DKR-Runtime.ps1`, and an 8-case CMake policy test. v80 ROM confirmed by SHA-1 and by the runtime's XXH3 (`B55D4348B9AB07F5`). v77 is desktop-only and no longer a Switch blocker; the remaining prepare blocker is the WSL apt step. |
| 2026-11-21 | Prepared the v80 payload end to end: `Prepare-DKR-Runtime.ps1 -Revisions 80 … -SkipApt -SkipProbe` exit 0, decomp ELF 12,255,376 B, raw payload 40 files/20.3 MB, prepared bundle 45 files/20.2 MB, `prepared.json` revisions `[80]`. Fixed the host chain (`-Distro`, CRLF build tree, HTTPS binutils 2.46, newline-equivalent pin gates) and made `PreparedInputs`/`Camera.cmake` follow a single-revision bundle. `DKRRecompiledFuncsV80.lib` builds (8,031,134 B); the full probe and the Switch configure stop at pre-existing RT64-off TUs and CrashReports/libcurl (M1). Guard green; tooling fails only `test_package_ios`. |
| 2026-11-22 | Emulator smoke: Eden v0.2.1 (Vulkan, firmware 22.0.0) runs `dkr-switch-hello.nro`; banner shows `applet type 0 (Application/title)` and `alive 1s`. Recorded as toolchain evidence only; the on-device M0 criterion remains open. |
| 2026-11-22 | Owner authorised M1 with M0's on-device hello parked. Ledger set up as the M1 handover: v80 payload/prepared bundle, configure stopping at CrashReports/libcurl, the RT64-off core TUs, missing Switch sources, and the "Start order" for a fresh session. |
| 2026-11-20 | Removed the `handover/` pack. The milestone session protocol and the corrected M1/M2 prerequisites now live only in this file. |
