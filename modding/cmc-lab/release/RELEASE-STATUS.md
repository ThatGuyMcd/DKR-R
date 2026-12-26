# CMC Lab portable release readiness

## Delivered in this source revision

- Native .NET Framework 4.7.2 / C# 7.3 / WPF x64 editor source.
- Automatic relative-path discovery of embedded Python 3.12.10 and bundled toolchain.
- Bundled tool manifest: checks SDK, executables and companion file SHA-256 digests;
  rejects missing, altered or out-of-root selected files; no silent system fallback.
- Developer-mode manual pinning remains separate.
- Optional diagnostic source maps in Build.
- Reproducible Windows host packaging script with verified LLVM 18.1.8 x64 release
  download; Python 3.12.10 publisher Sigstore verification; N64Recomp build at
  81213c1831fab2521a6a5459c67b63437d67e253 with all three original DKR-R patches
  (each hash verified against DKR-R's dependency lock).
- Official LLVM license notices at llvmorg-18.1.8, SDK license, Python and N64Recomp
  license copying, and selected app-local Microsoft VC++ runtime redistributables.
- Windows Actions workflow to build without changing DKR-R main; not deployed.
- Release gate: real MIPS syntax check across 70 curated graph nodes, every one of
  the 15 templates compiled/linked/packaged/inspected/exported, source map exercised
  on starter project, native WPF construction/tab and graph smoke test. Evidence
  collected before packaging; a failure prevents creation/upload of the release ZIP.
- End-user README and checksum.

## Local 0.3 preview qualification

Both builds target SDK 2.2 and preserve the 2.1 target for older projects. Run
the editor tests, the native smoke test, and release/qualify.py against each
staged tree. Check all 70 nodes and 15 exports. Test PNG and GLB export separately
from .NRM builds. The game must include the new visual profile support. Before
public release verify the artwork and typography licenses, complete the game
matrix, check clean machines, and sign release artifacts.

## Historical 0.2 preview qualification

The Windows portable candidate uses the recovered, integrity-checked tool
bundle and a fresh native build. The Linux AppImage uses the loopback
editor and CLI on Ubuntu 24.04 x86-64. Both target the supplied SDK 2.1.
Run release/qualify.py against each staged tree before distribution. It
checks 70 curated nodes against the MIPS compiler and builds, inspects and
exports all 14 templates. Windows additionally runs the WPF smoke test.

The automated checks cover the 13 original audit findings. They do not
establish race behaviour, multiplayer compatibility or clean-machine
portability. The game runtime matrix, full interactive testing and signing
remain open. The original SDK and application redesign are outside this
correctness pass.
