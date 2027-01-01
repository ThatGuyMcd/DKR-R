# Releasing DKR-R

Use a signed, annotated tag named `Version<VERSION>` on the reviewed
`main` commit. Read the version from [VERSION](../VERSION). Build locally
with the matching prepared inputs and keep the working tree clean.
Tagging does not build the packages or publish a release.

Run `python scripts/release/finalize.py --check-registry` to find pending
entries in [the registry](../scripts/release/required_checks.toml). The
finalizer separately checks the actual results for every platform.

## Before tagging

1. Update `VERSION`, the release entry in
   [AppStream metadata](../packaging/linux/dkr-port.appdata.xml) and
   `docs/releases/<VERSION>/RELEASE-NOTES.txt`. Review the
   [package README](../packaging/RELEASE-README.md) and
   [updater guide](UPDATES.md) for the new version. The handoff copies
   those two guides to `README.txt` and `UPDATER.txt`. No per-version copies
   are needed. Merge the reviewed changes after CI passes.
2. Tag the merge commit and push the tag:

       tag="Version$(cat VERSION)"
       git tag -s -a "$tag" -m "DKR-R $(cat VERSION)"
       git push origin "$tag"

   Before publishing, verify that the tag matches VERSION and run the guard,
   tooling and required release checks. The release finalizer refuses pending
   checks.

## Build each platform

On each build machine (Windows x64, Linux x86_64, Linux ARM64; macOS is
built separately, below), from a clean checkout of the tag:

1. Prepare: `Prepare-DKR-Runtime.cmd -RomV77 <US 1.0> -RomV80 <US Rev A> -BuildRenderer`
   on Windows, `bash scripts/Prepare-DKR-Runtime-macOS.sh --rom-v77 ... --rom-v80 ...`
   elsewhere. It ends with `scripts/prepare_payloads.py`, which writes
   `build/prepared`.
2. Build and test:

       python scripts/release/build.py --platform windows|linux --record <work>/<windows|linux|arm64>

   It checks `build/prepared` against `runtime-recomp/build-inputs.lock.json`,
   configures `release-<platform>` (runtime-recomp/CMakePresets.json), builds
   and runs the tests into `<work>/<platform>/ctest.xml`. The configure
   verifies the inputs again (`DKR_VERIFY_BUILD_INPUTS`).
3. Package and inspect (`--help` lists each script's inputs):

       python scripts/release/package_release.py windows|linux --compiled build/release-<platform>/bin/Release ... --output <work>/packages/<windows|linux|arm64>
       python scripts/release/probe_worker.py --worker <packaged DKR-R-ModWorker> --output <work>/<platform>/packaged-worker-probe
       python scripts/release/inspect_elf.py --tree <AppDir> --arch x86_64|aarch64 --output <work>/<platform>/elf-inspection.json

4. Record the evidence:

       python scripts/release/evidence.py write --record <work>/<platform> --output <work>/<platform>/RELEASE-EVIDENCE.json

   `evidence.py compare A B` checks two builds of the same tag (yours and a
   second machine's) compiled the same sources with the same definitions,
   identity constants and inputs.

## Hand off, sign and seal

    python scripts/release/check_docs.py --since Version<previous> --evidence <work>/evidence
    python scripts/release/finalize.py --work <work> --output <handoff>
    python scripts/release/update_assets.py sign --packages <handoff> --output <handoff> --commit <tag commit> --private-key <key>
    python scripts/release/qualify_updates.py --previous <previous Windows zip> --previous-receipt <its BUILD-RECEIPT.json> -- --case normal ...
    python scripts/release/seal.py --work <work> --output <handoff>

Run `qualify_updates.py` for each case (`normal`, `corrupt-stage`,
`interrupted`, `migrate-layout`) with the updater test arguments, writing
`<work>/windows/updater-<case>.log`. Keep the private key outside the
repository and the release folders. Then follow `<handoff>/UPLOAD.txt`:
draft the GitHub release at the tag, upload, verify the hashes, publish.

## macOS

`./Build-macOS.sh --rom-v77 ... --rom-v80 ... --notarize` builds from
`build/prepared` and writes the notarised package. To build and record
evidence using the release preset, run `build.py --platform macos`. Both
paths enable integrated rollback. The update manifest covers Windows and
Linux. See [cross-architecture play](CROSS-ARCHITECTURE.md) for test results.

## When the pins move

Changing N64Recomp, the decomp or the generator can change the prepared inputs.
Prepare from the pinned ROMs, check the change is the one you meant, then
relock in the same PR:

    python scripts/release/lock_inputs.py write

## Tools

The lint and format tools are pinned in `.github/lint-tools.txt`; formatting
is `python scripts/format_sources.py --write` (a pinned image, so it gives
the same output everywhere). Compilers: Visual Studio 2022 on Windows, the
distribution GCC (glibc 2.38 or newer) on Linux, Xcode on macOS.
