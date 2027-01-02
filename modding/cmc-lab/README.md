# CMC Lab — Custom Magic Code Lab portable release source

### Inside the desktop launcher

Open **Installed Mods → The Lab → CMC Lab**. Start a graph, connect compatible
pins and use Arrange to tidy the layout. Open an SDK 2.2 source project for
the **Code editor** and edit `main.c`. Keep your original 2.1 project by
upgrading a copy. Save and run Checks before testing. Local compilation needs
the packaged tools on supported x64 builds. Review the code and exact build
before approving an offline test. [Agent Mode](../../docs/LAB_AGENT.md) is
optional. The standalone tools below have their own setup.

Windows authoring environment and locally runnable fallback for Diddy Kong Racing Recompiled Modding SDK 2.2.

**CMC Lab 0.3 preview** defaults to the SDK 2.2 preview. Existing 2.1 projects retain their original build target. The Windows portable build uses the WPF editor. The Linux x86-64 AppImage starts the local browser editor and accepts `--cli` to run the shared command line. The browser editor downloads individual project files. Use the native editor or the CLI with a project file on disk for companion asset folders.

## Choose a workspace

Quick Create has six graph starters. Use Visual Graph to connect nodes, Settings to configure the player options and Tools UI to arrange controls. The Library also offers nine SDK examples that preserve their supplied C. Expert Source shows generated files and exports a source ZIP for a separate code editor. Build & Export compiles and inspects an NRM.

Assets works separately from project saves. Select a sprite or model, choose a texture slot and PNG or one to three GLB levels, set the scope, add a rule and check the pack. Export before closing the editor. Place the resulting file in `mods/visual-assets` in the game profile and restart. For Billboard++ use the SDK example with the updated game runtime. The optional sculpted pack overrides matching profiles while installed.

## Portable release builder

The native editor now supports bundled Python and compiler tools automatically.
The release script produces a portable Windows x64 ZIP with CMC-Lab.exe at the
root of its application folder, embedded Python 3.12.10, LLVM 18.1.8, DKR-R's
exact patched N64Recomp tool, SDK 2.2 and all necessary companion files.

**Build-host instructions only:** on a Windows x64 PC or Windows Actions runner
with Visual Studio 2022 C++ and .NET desktop build workloads, .NET Framework
4.7.2 targeting pack, CMake, Git, Python, 7-Zip and internet access, run:

```powershell
.\release\Build-Portable.ps1
```

Or use .github/workflows/cmc-lab-windows.yml in an explicitly authorized GitHub
repository. The script verifies publisher data, compiles the real tools and GUI,
requires the 70 curated nodes to pass actual Clang MIPS syntax checks and all
15 templates to produce real SDK-inspected NRM files, and smoke-tests the
native editor. Only then does it create dist/CMC-Lab-Windows-x64.zip and its
SHA256 checksum. End users extract that ZIP and run CMC-Lab.exe, not the builder.
Requires Windows with .NET Framework 4.7.2+; no separate compiler or Python.

See release/RELEASE-STATUS.md for the scope of local testing. The instructions below also apply to development without a bundle.

## Try it now on Windows

1. Extract the ZIP to a normal writable directory, for example `C:\CMC-Lab`. Do not use a path containing apostrophes, backticks or dollar signs for SDK build staging.
2. Install/provide **Python 3.11 or later** (not included). Python is also required by SDK 2.2 itself.
3. Double-click **Start-Local-Editor.cmd**. It serves the functional visual editor only on 127.0.0.1, opens your ordinary browser, and requires no network service or dependencies beyond Python. Keep the console open while working. Save projects as .cmclab files; the browser remembers a recovery copy on the fixed local origin.
4. Choose a starter graph, change literals or settings, connect pins, validate, open **Expert**, or **Export source ZIP**. These work without a compiler. The browser route is an additional fallback, not the intended native WPF release; native-only resource management and game launch are not exposed in it.
5. To build an actual .nrm, select trusted, matching Clang, LLD and RecompModTool executables in Build. The program records their SHA-256 hashes and rechecks them before every build. The SDK's own unmodified build.py compiles, links, applies relocation corrections, packages, and tools.py inspect checks the returned .nrm. Don't enable an unverified package. A failed build cannot be exported as a successful NRM.

## Native Windows program

The native source project targets C# 7.3, WPF and .NET Framework 4.7.2, x64. You need Visual Studio 2019/2022 Build Tools with MSBuild, .NET desktop build workload, and the 4.7.2 targeting pack. No NuGet dependencies. The .NET desktop app launches the separately supplied Python engine. It isn't a browser wrapper.

- Run **Build-Windows.cmd** (or open CMC-Lab.sln and build Release in Visual Studio).
- After successful compilation, run **Start-CMC-Lab.cmd**. If needed, set CMC_LAB_PYTHON to the full executable path for Python.
- The engine and the SDK must remain beside the bin folder. Do not copy just CMC-Lab.exe out of the installation folder.
- Native smoke tests exercise editor construction, input handling, recovery, relocation and tool action routing. Full interactive playtesting and clean-machine testing remain open.
- The portable Python fallback is provided as a way to use the authoring core now, not to replace the agreed WPF target.

## Working with a graph

Open Graph. Select nodes from the left library, drag their headers, click an output pin then the matching input pin. Gold/cream denotes execution, green numeric values, pink Boolean, purple text, blue scoped racer/handle. Right-click a wire to remove it. Set input literals and parameters in the right inspector. Node outputs must be used within the correct loop body. Branches, bounded loops and pure expressions are validated before source emission. Unreachable execution, incompatible pins, duplicate callbacks, cycles, invalid settings and incorrect domains produce errors. Preview the generated C, mod.toml and dkr.json on Expert.

The authoring core includes 70 curated nodes in 15 subcategories; these include events, flow, arithmetic, Boolean, variables, settings, native roster, bounded typed entity iteration, racer properties, typed edits, racer tuning, ordinary laps, native camera/HUD, logical analogue input, native audio command IDs, owned simulation controls, tool actions, and diagnostics. Tool action projects require isolated development mode and a tools schema. The original SDK's 8 examples are available as source-first templates, preserving their source content rather than pretending to reverse-engineer it into editable graphs. Native music selection nodes only issue SDK native sequence commands; this software does not distribute or reproduce music.

The visual engine intentionally does not offer arbitrary raw addresses, invented engine operations, arbitrary imported node-code templates, separate local presentation VM generation, unreviewed property ranges, or unsupported rendering/VR. SDK sample code is original SDK-provided source. Runtime qualification for all generated variants remains pending.

## Headless build and tests

From the extracted folder, using Python 3.11+:

```
python cmclab.py doctor
python cmclab.py catalog
python cmclab.py new starting-bananas --output MyMod.cmclab
python cmclab.py validate MyMod.cmclab
python cmclab.py preview MyMod.cmclab
python cmclab.py generate MyMod.cmclab MyMod-Source
python cmclab.py pin "C:\LLVM\bin\clang.exe" "C:\LLVM\bin\ld.lld.exe" "C:\DKR-R-Tools\RecompModTool.exe"
python cmclab.py build MyMod.cmclab Builds
python cmclab.py inspect Builds\<build-id>\build\starting_bananas.nrm
python tests/test_engine.py
python tests/test_local.py
```

Paths are examples; explicitly choose trusted, correct versions for your DKR-R build. A build uses a new directory and retains source, log, relocation report and receipt when supplied by the SDK. For optional source maps pass --source-map and provide the corresponding SDK-required LLVM utilities. Inspect first, then use the existing DKR-R MODS / HACKS import and approval flow, enable manually, start a fresh game session, test US v1.0 and v1.1, verify scene guards and failures. Do not change an ordinary save using a development tool.

The tests run offline. When a host 32-bit GCC is available, syntax-check tests compile generated C for type checking with a simulated __mips__ define and attributes ignored; this is **not** MIPS code generation, linking, RecompModTool certification or in-game compatibility. Web endpoint tests exercise the loopback UI's HTTP contract and token enforcement, not a browser-rendered interaction test. See test results in docs.

## Files

- `src/CMC-Lab/` — native WPF source.
- `engine/` — shared graph schema/model, validation, registry, source compiler, SDK delegation and receipts.
- `fallback/`, `local_editor.py` — functional browser-local editor fallback.
- `sdk/DKR-R-Modding-SDK-2.1/` and `sdk/DKR-R-Modding-SDK-2.2/` contain the two verified kits and their licenses.
- `registry/` — node definitions, SDK file hashes and incomplete capability inventory.
- `templates/` — six editable graph projects.
- `tests/` — Automated test cases; coverage includes all 70 node definitions and all 15 templates.
- `docs/` — original handoff, implementation status, evidence, qualification checklist.
- `examples/Starting-Bananas-Generated/` — real generated source (not an NRM).

## Release gate

For current build and gameplay qualification see release/RELEASE-STATUS.md. The expanded SDK 2.2 files retain their verified inventory. Original game data must be supplied separately to the game.
