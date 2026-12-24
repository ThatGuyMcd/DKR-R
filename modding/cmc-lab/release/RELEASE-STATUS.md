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
  the 14 templates compiled/linked/packaged/inspected/exported, source map exercised
  on starter project, native WPF construction/tab and graph smoke test. Evidence
  collected before packaging; a failure prevents creation/upload of the release ZIP.
- End-user README and checksum.

## Confirmed locally

20 unit/integration tests passed on Linux. The engine's 70-node target-shaped
host GCC syntax checks, template generation, project validation, SDK input
integrity, local editor API, source export and bundled-manifest tamper/missing
file tests passed. The workflow YAML parsed. DKR-R patch hashes verified.

## Not yet confirmed

- Windows native app compilation or startup.
- Download, verification, extraction, compilation and redistribution layout of
  actual Windows runtime tools, or the PowerShell release script on Windows.
- Actual MIPS compile/link/relocations/RecompModTool packaging and SDK inspection.
- Real DKR-R gameplay compatibility, online qualification, clean VM smoke test,
  code signing, or full post-preview development-plan completion.

The Linux host has no Windows compiler/WPF stack, and no Clang/LLD or matching
RecompModTool. This source ZIP contains no precompiled Windows EXE and no
compiler executables. It is a build-host package, NOT an end-user binary.
The next required action is to execute the release gate on an authorized
Windows runner and resolve any failures before distributing the result.
If successful, provide the actual ZIP and checksum. Then separately manually
test representative NRM builds in DKR-R with lawfully supplied game data.
