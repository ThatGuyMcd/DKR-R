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
| Last verified | 2026-11-29 |
| Repository | `D:\Personal\C++\dkr-n64recomp` |
| Branch | `switch-port` (rebased on `main` at `2bf9099`) |
| Project version | `1.0.15` (`VERSION`) |
| Target | Nintendo Switch homebrew, installable `DKR-R.nro` |
| Toolchain | devkitA64 r30-1 / GCC 16.1.0 / libnx 4.12.0 / switch-tools 1.13.1 |
| Build host | Windows + Ninja; WSL2/Ubuntu for the existing prepare pipeline |
| Current milestone | **M2 — DONE; M1 device checklist closed 2026-11-29. Next: M3 (frame-time pass), M4 packaging/docs** |
| Phase 1 verdict | RT64 Vulkan renders DKR over nxvk through a full 1080p docked race; saves persist across relaunch and redeploy; frame-time work moves to M3 |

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
| M1 - Runtime link without a GPU | **DONE** | aarch64 `DKR-R.nro` links and boots; device checklist closed 2026-11-29 (ROM load, save/reload across relaunch and redeploy, audio, controllers) |
| M2 — Renderer (RT64 + nxvk) | **DONE** | RT64 renders over nxvk: docked 1080p race played, handheld 720p, widescreen, overlay/input, pipeline cache; NXVK smoke NROs kept as diagnostics rather than a gate |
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

### M1 — Runtime link without a GPU — DONE (device checklist closed 2026-11-29)

**Goal:** `DKRPortGame` links for aarch64 and reaches the game with the null
renderer, SDL2 audio/input, and a save file. No Vulkan.

**Exit criteria:**

- [x] `cmake --preset switch` configures with `DKR_RUNTIME_BUILD_RT64=OFF`.
- [x] `DKRPortGame` links for aarch64 with no Vulkan symbols.
- [x] `__SWITCH__` entry branch in `game_main.cpp`.
- [x] Save directory under the app's SD path, with rotation.
- [x] Device checklist recorded: ROM load, EEPROM save/reload, audio,
      controller mapping. Closed on 2026-11-29. ROM load, audio and controller
      mapping were observed during the M2 sessions; the session balloon
      persisted across a relaunch **and** an NRO redeploy. The earlier
      "new deploy forgets the save" was the Switch commit path failing on
      `fsync`/rename, fixed in `3d253b4`.
- [x] Guard suite passes.

**What landed (2026-11-22, this session):**

*Step 1 — CrashReports/libcurl.* `src/game/crash_reports/transport.cpp` keeps
its 503 transport for `__SWITCH__`; `cmake/CrashReports.cmake` no longer runs
`find_package(CURL)` on Switch; the Mod Store's HTTPS backend answers the
gated-feature error (`mod_store.cpp`) and the product no longer links libcurl
(`CMakeLists.txt`). The `switch` preset now sets `DKR_RUNTIME_BUILD_RT64=OFF`,
so M1 never reaches `FindNXVK.cmake` (nxvk stays an M2 gate). Configure exit 0.

*Step 2 — RT64-off core.* `game_main.cpp` includes `achievements.hpp` and
`camera_runtime.hpp` without the renderer and gates only the texture-pack
snapshot; `mod_store_names.cpp` keeps its RT64 texture half behind
`DKR_RUNTIME_HAS_RT64`; `mod_store/overlay_images.cpp` is RT64-only;
`runtime_texture_packs_absent.cpp` answers the Mod Store with a gated-feature
error; `tests/stb_image_provider.c` now also provides `stb_image_write`;
`runtime_code_mods.cpp` references only the linked revision's dispatch table.
The generated payload was fine all along.

*Step 3 — Switch product wiring.*
- `runtime-recomp/CMakeLists.txt`: Switch finds SDL2 in module mode (the
  portlib's `SDL2Config.cmake` hard-codes `/opt/devkitpro`), links
  `SDL2::SDL2` plus `EGL glapi drm_nouveau` (devkitPro's SDL2 is built against
  switch-mesa; M2 must not mix this with nxvk), adds `src/switch/` sources and
  the `src/switch/include` `sys/mman.h` shim, and keeps the V77 payload default
  empty when `RecompiledFuncs` is absent (a second configure of a v80-only
  bundle used to drop the prepared kernels).
- New first-party sources: `src/switch/switch_platform.cpp/.h` (boot marker,
  firmware/memory diagnostics, Horizon-aware `ensure_directories`),
  `switch_compat.c` (`mmap`/`munmap`/`mprotect`/`getpagesize` over
  `aligned_alloc`, `flock`, `geteuid`, `_getentropy_r`, `quick_exit`),
  `switch_threads.cpp` (Horizon priority mapping; no thread-name API).
- `game_main.cpp`: fixed `sdmc:/switch/DKR-R` profile and `dkr.z64` ROM,
  lexical (not `weakly_canonical`) config path, no update lock / execv /
  signal handler, boot markers, and an exception type when `what()` is empty.
- `save_storage.hpp`: `sdmc:` paths stay absolute-in-namespace (no POSIX
  `absolute()`), `ENODEV` counts as "absent", directory fsync is skipped on
  the SD card, and directories are created component-wise (`mkdir` on `sdmc:`
  is invalid).
- `achievements.cpp`: Switch rotates the backup with `rename` instead of the
  `copy_file` that ends in `fchmod`.
- `switch/cmake/make-nacp.cmake`: pinned title id `0100000000D4B100`; without
  it Eden rejects the NACP `.nro` with "Error while loading ROM!".
- Dependency patches (registered in `patches/manifest.json`):
  `0030` 64 MiB RDRAM/address space on Switch (Horizon commits eagerly),
  `0031` `quick_exit`/`WindowHandle`/concurrentqueue POSIX paths for Switch,
  `0032` no dynamic loader (data-only `.nrm` mods; native mod code gated).

**Verified evidence (2026-11-22, this session):**

```text
cmake --preset switch --fresh                  -> exit 0 (from switch/)
cmake --build build/switch --target DKRPortGame -> exit 0
  bin/Release/DKR-R.elf  260,239,016 B, ELF64 AArch64, no vk*/nxvk symbols
cmake --build build/switch --target DKRPortGame_nro -> exit 0
  build/switch/DKR-R.nro 15,116,485 B
  sha256 77a85278dd24b4ee30f42fcb2916d3ed3065b7aca3f8166eaec9cda1653d67cb
  header "NRO0" at 0x10
cmake --build build\dkr-runtime-probe --config Release --target DKRPortGame
  -> exit 0 (RT64-off desktop probe still links)
python scripts\check.py --suite guard            -> exit 0
python scripts\check.py --suite guard,tooling    -> only the unrelated
  scripts/tests/test_package_ios.py zip-mode failure
```

Eden v0.2.1 smoke of `build/switch/DKR-R.nro` (firmware 22.0.0, applet type 0,
ROM copied to `%APPDATA%\Eden\sdmc\switch\DKR-R\dkr.z64`; run for 30 s then
stopped). `sdmc:/switch/DKR-R/logs/runtime.log` recorded:

```text
[boot][rom] validated and registered
[boot][input] connected controller=Switch Controller player=1..4
[boot][platform] SDL linked=2.0.14 controllers=4 (no game window in this build)
[legacy][launch] Custom mods ready
[save][scope] online=0 host=0 lease=held immutable-route=1
[save][selected] owner=personal path=sdmc:/switch/DKR-R/saves/dkr.us.v77.bin
[boot] runtime initialized; waiting for first safe VI state
[boot] VI initialized; starting recompiled DKR entrypoint
[boot][audio] device opened requested=48000 actual=48000 ... channels=2
[boot][audio] device opened requested=22050 actual=22050 ... channels=2
[memory][primary-pool] end=0x807E0000 mapped=67108864
[boot][vi] present=1620
[boot][gfx] display-list=776 ucode=0x800DAEE0 data=0x80227D00 size=656
```

Files created on the emulated SD card: `logs/runtime.log`,
`save-migration-v1/manifest.json`, `saves/dkr.us.v77.bin.lock`,
`controller-pak-1.mpk` (32 KiB). The recompiled game runs headless with the
null renderer: VI presents and display lists advance for the whole run.

**Findings / rulings:**

- The `-Wl,--wrap=pthread_create/--wrap=pthread_detach` experiment crashed the
  NRO before `main` in Eden (no marker, no log). Worker stacks therefore stay
  at the libnx default in M1; revisit stack sizing and core placement in M3.
- Eden rejects an NRO whose NACP has no title id ("Error while loading ROM!").
  The pinned id fixes the product `.nro`; a NONACP `elf2nro` copy was the
  fallback used while bisecting.
- The `/sdmc:` fallback is fixed. `magic_code_library`'s root and
  `online::check_storage` no longer route mount-rooted paths through POSIX
  `std::filesystem::absolute`, and the device name is not queried as a
  directory. The final Eden run has no `[camera++][fallback]` and no
  "No such device" line (VI present=1560, display-list=778).
- Strict `-std=c++20` hides newlib's POSIX/GNU declarations
  (`fileno`, `fdopen`, `putc_unlocked`); `SwitchPlatform.cmake` defines
  `_GNU_SOURCE`.
- `AppletType_Application` is 0 in libnx 4.12, so `__nx_applet_type` in BSS is
  correct; Eden reports "applet type 0".
- **Ruling (owner, 2026-11-25): park the M1 device checklist.** It is
  mandatory, not waived: ROM load, EEPROM save/reload, audio and controller
  mapping must be observed on a console before M4 packaging and release
  sign-off. M2 may start because the link/boot evidence is complete and no
  console is reachable. Cost if wrong: a device-only save/audio/input
  regression surfaces later and blocks release until fixed (the M2 NXVK
  ladder needs the same console, so the observation naturally happens there).

**Start order for the remainder:** device checklist when a console is
reachable (`nxlink -r 3 build\switch\DKR-R.nro`, ROM on
`sdmc:/switch/DKR-R/dkr.z64`), then hand the branch to M2 (nxvk + renderer).
### M2 - Renderer (RT64 Vulkan over nxvk) - DONE (2026-11-29)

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

- [x] `scripts/Build-NXVK.ps1` installs `nxvk.pc` + archives.
- [x] NXVK ladder on device. **Downscoped by the owner on 2026-11-29:** the
      game itself exercises the same features end to end, so the smoke NROs
      are kept as diagnostics instead of a release gate. `nvk_vi_swapchain`
      passed on 2026-11-28; the remaining NROs are built and ready if a
      rendering bug needs isolating.
- [x] `FindNXVK.cmake` links `nxvk::nxvk`.
- [x] A DKR menu and a race render on device. A full race was played on
      2026-11-29, docked at 1080p.
- [x] Dock/undock is stable. Handheld 720p and docked 1080p were both used
      across sessions, including the swapchain rebuild, and the race ran after
      the transition.
- [x] Guard suite passes.

**Current state (2026-11-29): M2 is done.** The renderer runs on hardware over
nxvk through a complete race at 1920x1080 docked, with 1280x720 handheld,
widescreen Modern/16:9, the overlay, controller input and the persisted
pipeline cache.

Known limitation, carried into M3: frame drops in the overworld overview and at
the start of a race. The pipeline cache is persisted at
`sdmc:/switch/DKR-R/pipeline-cache`, so repeat runs should hitch less, but the
cause is not yet measured — it could be NAK pipeline compilation, 1080p fill
cost, or CPU work. M3's performance pass owns that.

**Hardware bring-up (2026-11-27/28).** First console sessions, each finding
fixed in the M2 branch:

- **No physical device.** NVK's instance was created but
  `vkEnumeratePhysicalDevices` returned 0. Firmware 23.0.1 denies
  `svcGetSystemInfo` memory counters to applets, so the first-party `sysconf`
  returned 0 pages and NVK's `os_get_gpu_heap_size` failed. `sysconf` now falls
  back to the 3 GiB value nxvk's own smoke shim validates. RT64 then reported
  `vendor=4318 device=NVIDIA Tegra X1 (NVK gm20b)` and presented.
- **NXVK smoke evidence.** `nvk_vi_swapchain.nro` (built from `extern/nxvk`)
  reported `device 'NVIDIA Tegra X1 (NVK gm20b)' api=1.4.354`,
  `vkCreateViSurfaceNN -> 0`, `vkCreateSwapchainKHR -> 0`, 300/300 frames and
  `PASSED` on the same console. This covers the VI-surface step only; the full
  ladder is still pending.
- **Overlay invisible.** With no SDL window, RT64's ImGui never received an
  `io.DisplaySize`, so the overlay captured input into a 0x0 UI.
  `patches/rt64/0028-switch-imgui-display-size.patch` drives it from the
  swapchain size and guards the null-window event path.
- **No input after the renderer came up.** `poll_input` required
  `SDL_WINDOW_INPUT_FOCUS` from the null SDL window; the Switch applet now
  treats itself as permanently focused.
- **Resolution.** The VI window is set with `nwindowSetDimensions`:
  1280x720 handheld/tabletop, 1920x1080 docked. A once-per-second
  `appletGetOperationMode` check rebuilds the swapchain at a safe present
  boundary.
- **Widescreen bars and sky corners.** Modern + 16:9 (settings
  `presentation_profile=1`, `display_aspect=4`, `display_height=0`) removes the
  side bars. The remaining black sky corners were `ExpandedCoverScale()`
  returning 1 on Switch because it queried a null SDL window; it now uses the
  VI target size, restoring skydome cover.
- **Controls.** UI navigation is label-based (A confirm, B back); new Switch
  defaults map N64 A to physical A and N64 B to physical B. Existing settings
  files with `player*.controller_binding.*` still override the defaults and
  can be changed in Controls or the ini.
- **Credits.** Intro plaque now reads `RECOMPILED BY THATGUYMCD!` and
  `PORTED BY VAMIDI`.

Current artifact: `build/switch/DKR-R.nro` 35,641,541 B, sha256
`c191256436d1275c97af44c9a2d8bac079de20fa4647844e010fe9f9fb13ba1d` (save
commit fix included).

**Session handover (2026-11-25) — M2 build-side work, completed 2026-11-26.**

The M1 product was `build/switch/DKR-R.nro` (15,116,485 B, RT64 OFF). The M2
session kept the v80 payload (`build/prepared`, `prepared.json` revisions
`[80]`) and did not run the prepare pipeline.

*Step 1 — nxvk installed.* `scripts/Build-NXVK.ps1` had never been exercised on
Windows and needed three fixes before it could run: the `nxvk-cross` named
volume was passed without `-v`, the CRLF checkout made bash reject
`set -o pipefail`, and the packaging here-string embedded CRLF. Docker Desktop
was started, `nxvk` built, and the portlib was installed:

```text
C:\devkitPro\portlibs\switch\lib\pkgconfig\nxvk.pc   (prefix C:/devkitPro/portlibs/switch, Version 26.2.2)
C:\devkitPro\portlibs\switch\lib\libnvk.a            5,314,104 B
C:\devkitPro\portlibs\switch\lib\libnvk_support.a    43,065,254 B
```

The AR dry-run distro cache means `-SkipImage` is enough for reruns; a full run
uses the cached image.

*Step 2 — nxvk wired.* `find_package(NXVK REQUIRED)` runs before
`add_subdirectory(rt64)`; `plume` links `nxvk::nxvk` (PUBLIC) and defines
`VK_USE_PLATFORM_VI_NN`. `FindNXVK.cmake` now preserves the `.pc` link order
(`--whole-archive`, `--start-group`, `-u vk_icdGetInstanceProcAddr`) instead of
splitting flags from libraries. Configure log: `-- NXVK 26.2.2 from
C:/devkitPro/portlibs/switch`.

*Step 3 — nfd unblocked.* `patches/nfd/0002-switch-file-dialog.patch`
(sha256 in `patches/manifest.json`) adds a `PLATFORM_SWITCH` branch that takes
first-party `runtime-recomp/src/switch/switch_file_dialog.cpp`; every dialog
call returns `NFD_ERROR` (the console has no window manager). Configure log:
`nfd Platform: PLATFORM_SWITCH`.

*Step 4 — SDL2 split from switch-mesa.* `EGL glapi drm_nouveau` are gone from
the link. `src/switch/switch_egl_stubs.c` satisfies the 21 `egl*` entry points
devkitPro's SDL2 archive references, and SDL video is not initialised on Switch
(`sdl_flags` drops `SDL_INIT_VIDEO`). ELF check: no `glapi`, `drm_nouveau` or
`libEGL` symbols; `vk_icdGetInstanceProcAddr` and `vkCreateViSurfaceNN` are
present.

*Step 5 — window + renderer.* `src/switch/switch_rt64_window.cpp` replaces
`rt64_application_window.cpp` (the Android pattern) and uses
`nwindowGetDefault()` with a 60 Hz VI rate. `rt64_renderer.cpp` gained a
`__SWITCH__` branch (VI window, `sdmc:/switch/DKR-R/rt64` data path, VI
dimensions, no SDL window queries). Third-party changes are manifest patches,
platform-guarded so other targets are unchanged:
`patches/plume/0005-switch-vulkan-window.patch` (`RenderWindow = NWindow*`,
`vkCreateViSurfaceNN`, `volkInitializeCustom(vk_icdGetInstanceProcAddr)`,
`R8G8B8A8_UNORM` format fallback, unbounded `maxImageCount`, RGBA alpha
fallbacks, VI usage-flag masking, `nwindowGetDimensions`, pipeline-cache
create/save), `patches/plume`/`patches/rt64` companions below, and the staged
`patches/switch/plume-pipeline-cache.patch` which composes on the performance
scope wrapper and routes pipeline creation through `device->pipelineCache`.

*Step 6 — shaders.* `HostShaders.cmake` selects the host `dxc.exe`;
`patches/rt64/0023-switch-host-file-to-c.patch` makes RT64's `file_to_c` an
imported host tool, built once by `switch/host-tools` (Visual Studio) at
configure time. The build produced 56 `*.spirv.c` shader blobs under
`build/switch/src/shaders` and no DXIL blobs. A runtime pipeline cache is
persisted at `sdmc:/switch/DKR-R/rt64/pipeline-cache`; cache-hit logging is a
device observation.

*Additional platform guards required to reach a link (all first-party or
manifest patches):* `patches/rt64/0022` (`R8G8B8A8_UNORM` VI pipeline),
`0024` (`rt64_thread` `__SWITCH__` no-ops), `0025` (SDL2 module mode for RT64 —
devkitPro's toolchain prefers a config package that hard-codes `/opt/devkitpro`),
`0026` (SDL 2.0.14 `SDL_GetWindowSizeInPixels`), `switch_compat.c` gaps
(`getuid`/`getgid`/`getegid`, `openat`/`unlinkat`/`fstatat`/`dirfd`,
`posix_memalign`, `sysconf`, `waitpid`, `getpwuid_r`, `pthread_sigmask`,
`dlopen`/`dlsym`, `timegm`, regex refusal), `switch/include/dlfcn.h`,
`sdl_compat.h` (SDL 2.0.14 → later APIs), `switch_sdl_render_stubs.cpp`
(launcher software renderer, never run on Horizon), and the
`DKR_LOCAL_MODEL_DETAIL` guard for the v80-only bundle.

**Verified evidence (2026-11-26, this session):**

```text
powershell -File scripts\Build-NXVK.ps1 -SkipImage   -> exit 0
  nxvk.pc Version 26.2.2; libnvk.a 5,314,104 B; libnvk_support.a 43,065,254 B
cmake --preset switch-scaffold --fresh (switch/)     -> exit 0 (RT64 OFF regression)
python scripts\apply_dependency_patches.py --repair  -> exit 0
cmake --preset switch --fresh (switch/)              -> exit 0
  -- NXVK 26.2.2 from C:/devkitPro/portlibs/switch
  nfd Platform: PLATFORM_SWITCH
cmake --build build/switch --target DKRPortGame_nro  -> exit 0
  build/switch/DKR-R.nro        35,637,445 B
  build/switch/bin/Release/DKR-R.elf 472,254,520 B
  sha256(DKR-R.nro) 0cf86e4421a1ed8b5672177a11ef66a7e40226e2c480fb2525af43e4ce8e2519
  nm: vk_icdGetInstanceProcAddr, vkCreateViSurfaceNN, nvk_* present;
      glapi/drm_nouveau/libEGL absent; 56 *.spirv.c, 0 *.dxil.c
python scripts\check.py --suite guard                -> exit 0
python scripts\check.py --suite guard,tooling        -> only the unrelated
  scripts/tests/test_package_ios.py zip-mode failure (438 != 493)
```

**Remaining start order (device only):**

1. Run the NXVK ladder on a console (`nvk_tri`, `nvk_scene`, `nvk_multi`,
   `nvk_textures`, `nvk_cubemap`, `nvk_vi_swapchain`, `nvk_zcull`,
   `nvk_desc_flush`) and record failures verbatim.
2. Boot `build/switch/DKR-R.nro` with `sdmc:/switch/DKR-R/dkr.z64`; confirm the
   RT64 menu and a race render, the pipeline cache message, and 640x480 then
   720p.
3. Dock/undock during a race; confirm no crash or leak.
4. Close the parked M1 checklist (ROM load, EEPROM save/reload, audio,
   controller mapping) in the same console session.

**Findings / rulings:**

- **Ruling (2026-11-26): platform-guarded manifest patches instead of a
  `patches/switch/` stage for RT64/plume.** The plan named staged `patches/switch/`
  changes; the build needs the same edits in the pinned sources, and the Android
  precedent uses staging because its patches compose on generated sources. The
  Switch edits are inert outside `__SWITCH__`, so manifest patches keep one
  source of truth (with `0022`–`0026` for RT64 and `0005` for plume).
  `patches/switch/plume-pipeline-cache.patch` *is* staged because it must compose
  on `performance-vulkan-measurements`. Cost if wrong: a future platform edit to
  the same lines conflicts in the patch stack rather than in a build stage.
- **Ruling (2026-11-26): no RomFS shader payload.** RT64 already embeds host
  `dxc` SPIR-V into the executable at build time (56 blobs); the only runtime
  cache is the device pipeline cache. Packaging a duplicate shader cache in
  RomFS would add a second, unverified source. Cost if wrong: a future device
  shader-cache preload has to be added inside RT64's cache loader instead.
- **Finding: v80-only bundles do not define `DKR_LOCAL_MODEL_DETAIL`.** The
  detail kernel requires both revisions' generated outputs; `rt64_renderer.cpp`
  used the pass outside the guard. The use is now guarded (pointer stays null);
  desktop two-revision builds are unchanged.
- **Finding: devkitPro SDL2 is 2.0.14.** RT64's SDL-renderer ImGui backend needs
  2.0.17+ and the switch portlib has no `SDL_RenderGeometry`. The backend and
  launcher software path are replaced by no-op stubs on Switch; the in-game
  overlay still renders through RT64/plume.
- **Finding: `Contrib/implot` and `contrib/volk` are RT64 submodules.** They
  cannot be patched through the RT64 manifest. `timegm` is provided by
  `switch_compat.c` with a forced-include declaration, and volk's loader probe
  is satisfied by a first-party `<dlfcn.h>` shim plus `volkInitializeCustom`.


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

**Current state:** next after M2 (done 2026-11-29). The first known M3 item is
the measured frame-time work: drops in the overworld overview and at the start
of a race, docked at 1080p.

**Tasks:**

- Frame-time pass. Measure the overview/race-start drops before changing
  anything; separate NAK pipeline-compilation hitches (persisted cache) from
  1080p fill cost and CPU work.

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

1. **The console is reachable (2026-11-28/29)** — Homebrew Menu with sys-ftpd
   on `192.168.0.245:5000`; the NRO, ROM, assets and settings are deployed. The
   address has changed once after a Wi-Fi reconnect, so discover the port-5000
   host again if FTP times out. A race was played docked at 1080p, and the M1
   device checklist is closed: ROM load, audio, controllers, and a session
   balloon that survived a relaunch and an NRO redeploy.
2. **NXVK ladder is downscoped, not run** — `nvk_vi_swapchain` passed on
   2026-11-28. On 2026-11-29 the owner ruled that in-game integration (a full
   race) covers the remaining features, so `nvk_tri`, `nvk_scene`, `nvk_multi`,
   `nvk_textures`, `nvk_cubemap`, `nvk_zcull` and `nvk_desc_flush` stay as
   diagnostics for isolating future bugs. Build them with
   `switch/build/build-nro.sh` from the `nxvk-cross` volume when needed.
3. **Worker-stack wrap is unsafe** — `-Wl,--wrap=pthread_create` (1 MiB stacks)
   crashed the NRO before `main` in Eden (no boot marker, no runtime log).
   M1 keeps libnx defaults; stack sizing, core placement and detach handling
   move to the M3 perf pass. RT64's worker threads also keep libnx defaults.
4. **Switch no longer links switch-mesa** — the 21 `egl*` entry points in
   devkitPro's SDL2 archive are satisfied by `src/switch/switch_egl_stubs.c`,
   and SDL video is not initialised (`SDL_INIT_VIDEO` dropped for Switch). The
   ELF has nxvk and no `glapi`/`drm_nouveau`/`libEGL`. The launcher's software
   renderer needs SDL 2.0.17+, so it is replaced by no-op stubs on Switch.
5. **Pushed** — `switch-port` is force-pushed with lease to
   `origin/switch-port` at `c44a149` (2026-11-28), after the rebase onto
   `main@2bf9099`. `.opencode/` is untracked local tooling and is not part of
   the port.

## Immediate next actions

Ordered so each step produces evidence for the ledger.

1. **M2 and the M1 device checklist are closed (2026-11-29).** RT64 presented
   over nxvk through a full race docked at 1080p, with handheld 720p, widescreen,
   overlay/input and the persisted pipeline cache. Save/reload now survives both
   relaunch and NRO redeploy. The NXVK ladder is downscoped to diagnostics.
2. **Frame-time pass (M3, first item).** Measure the overworld-overview and
   race-start drops before changing anything; separate NAK pipeline compilation
   from 1080p fill cost and CPU work.
3. **Renderer follow-ups only if device logs demand them.** The build uses
   RT64 over nxvk with `R8G8B8A8_UNORM`, VI surface capabilities and a persisted
   pipeline cache; do not re-open nfd/SDL2/EGL work unless a device log shows a
   regression.
4. **Boot the parked M0 hello once.** `nxlink -r 3
   build\switch-scaffold\dkr-switch-hello.nro` on the next console session; it is
   the one M0 device item still unrecorded.
5. **Qualify and package (M3 → M4).**
   Gameplay checklist, the performance pass (worker stacks, core placement),
   packaging script, `docs/SWITCH.md`, device acceptance checklist appended to
   `RELEASE-VALIDATION.md`, CI check.
6. **Rider pass (M5).**
   Toolchain profile, deploy run configuration, docs.
## Verification commands

```powershell
# Toolchain / scaffold (run both from switch/)
cmake --preset switch-scaffold --fresh           # configure (exit 0)
cmake --build ../build/switch-scaffold --target DKRSwitchHello      # ELF only
cmake --build ../build/switch-scaffold --target DKRSwitchHello_nro  # .nro
# -> build/switch-scaffold/dkr-switch-hello.nro

# Full product configure (RT64 on over nxvk)
cmake --preset switch --fresh                   # run in switch/, exit 0
# the preset sets DKR_PRIMARY_REVISION=80, DKR_RUNTIME_BUILD_RT64=ON and
# resolves DKR_GENERATED_SOURCE_V80=build/prepared/generated-v80
cmake --build ../build/switch --target DKRPortGame_nro
# -> build/switch/DKR-R.nro (35,637,445 B) and bin/Release/DKR-R.elf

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
| 2026-11-22 | M1 (runtime link, no GPU): gated CrashReports/libcurl and the Mod Store HTTPS backend off for Switch; made the RT64-off core compile (achievement/camera includes, RT64-gated overlay/mod-store-name halves, absent texture-pack + stb_image_write providers, revision-guarded dispatch table); wired DKRPortGame (SDL2 module mode, sdmc:-aware mmap/compat shims, Switch entry/ROM/config/save/audio/input, NACP title id); added dependency patches 0030-0032 (64 MiB RDRAM, Switch platform headers, no dynamic loader). cmake --preset switch --fresh exit 0, DKR-R.nro 15,116,485 B links with no Vulkan symbols, Eden v0.2.1 boots to the recompiled game (VI present=1620, display-list=776, audio at 48 kHz/22.05 kHz, save files on sdmc). Guard green; tooling fails only the unrelated 	est_package_ios. Device checklist and the unsafe pthread-stack wrap stay open. |
| 2026-11-20 | Removed the `handover/` pack. The milestone session protocol and the corrected M1/M2 prerequisites now live only in this file. |
| 2026-11-22 | M1 follow-up: removed the last /sdmc: path bug. mods::code::Library roots and online::check_storage now use the mount-aware normalization instead of POSIX std::filesystem::absolute, and the sdmc: device component is never queried as a directory. Eden run: no [camera++][fallback], no No such device; VI present=1560, display-list=778. Native RT64-off probe still links; guard green. |
| 2026-11-25 | Owner ruling: park the M1 device checklist (ROM load, EEPROM save/reload, audio, controller mapping). It stays mandatory, not waived: it must be observed before M4 release sign-off, and the M2 NXVK ladder needs the same console. M1 is recorded DONE on emulator evidence and M2 is AUTHORISED. |
| 2026-11-25 | M2 handover for a fresh session: branch state (994228a), current product/evidence, the four build gates (nxvk install + wiring, nfd, SDL2/EGL split, preset flip), the window/renderer/shaders work, the NXVK ladder, and the parked M1 checklist tied to the same console. |
| 2026-11-26 | M2 build side complete: fixed `scripts/Build-NXVK.ps1` (missing `-v`, CRLF stage scripts, CRLF packaging heredoc) and installed nxvk 26.2.2; wired `find_package(NXVK)`/`nxvk::nxvk` with ordered `.pc` flags; added `patches/nfd/0002-switch-file-dialog.patch`; replaced switch-mesa EGL with first-party stubs and dropped SDL video; added `switch_rt64_window.cpp`, the `rt64_renderer` `__SWITCH__` branch, plume/RT64 manifest patches (`RenderWindow=NWindow*`, `vkCreateViSurfaceNN`, volk custom ICD, RGBA8, VI caps/alpha/usage, pipeline cache, host `file_to_c`, SDL 2.0.14 shims) and the staged `patches/switch/plume-pipeline-cache.patch`; added libnx/newlib gap fillers (`openat`, `fstatat`, `posix_memalign`, `sysconf`, `timegm`, `dlopen` shim, etc.). `cmake --preset switch --fresh` exit 0; `DKR-R.nro` 35,637,445 B, ELF has nxvk and no switch-mesa. Guard green; tooling fails only the unrelated `test_package_ios`. Device ladder/menu/race/dock remain blocked (no console) and stay unticked. |
| 2026-11-28 | Hardware bring-up: RT64 presents over nxvk on the console (firmware 23.0.1, applet mode). Fixed the `sysconf`/NVK heap enumeration (firmware denies `svcGetSystemInfo` counters), gave ImGui a swapchain-derived `DisplaySize` (patch 0028), forced applet focus so pad input reaches the game, set 1280x720/1920x1080 VI targets with swapchain rebuild on mode change, restored skydome cover via the VI size (`ExpandedCoverScale`), added label-based A/B defaults and UI navigation, and corrected the intro credits (`RECOMPILED BY THATGUYMCD!`, `PORTED BY VAMIDI`). Widescreen Modern/16:9 on SD. `nvk_vi_swapchain` passed on device; the rest of the ladder, a race, and dock/undock are still pending. Artifact 35,641,541 B, sha256 `076057b2…`. |
| 2026-11-28 | Rebased `switch-port` onto the owner's updated `main` (`2bf9099`, post-fork merge). Current work committed as `f3fa435`. Guard green. |
| 2026-11-29 | M2 device sign-off: a full race played docked at 1080p, after handheld 720p, so the swapchain rebuild and dock/undock path are exercised. Owner downscoped the NXVK ladder to diagnostics (in-game integration covers the same features; `nvk_vi_swapchain` remains the only smoke NRO run). M2 marked DONE. Known M3 item: frame drops in the overworld overview and race start at 1080p, cause unmeasured (pipeline compilation vs fill cost vs CPU). M1 save/audio still open. |
| 2026-11-29 | Save bug fixed (`3d253b4`): Horizon's SD devoptab may not implement `fsync`, and `fsdev` rename refuses to replace an existing file, so every EEPROM commit after the first was refused while progress lived only in RAM. The writer now tolerates `ENOSYS`/`EINVAL`/`ENOTSUP` and retries rename after removing the target, with the `.bak` copy already written. Device evidence: a session balloon survived relaunch and an NRO redeploy; the 512-byte save hash was identical before/after the deploy (`5A730B1A…`). M1 device checklist closed (ROM load, save/reload, audio, controllers). |
