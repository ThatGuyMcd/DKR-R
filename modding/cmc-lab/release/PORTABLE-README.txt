CMC LAB — CUSTOM MAGIC CODE LAB
================================
0.3 preview for Windows x64 with SDK 2.2 and compatibility for SDK 2.1

1. Extract the entire ZIP to a normal folder.
2. Open CMC-Lab.exe. Do not move the EXE away from its companion folders.
3. Choose a starter project, add and connect nodes, then click Build .NRM.
4. Export the inspected package to your DKR-R mod folder using the game's
   normal mod installation workflow. The game and game data are NOT bundled.

Expert Source lets you inspect files, copy text and export a source ZIP.
Use Assets to choose a target and add a PNG or GLB replacement. Check and
export the queue before closing. Saved projects exclude the artwork queue.
Place exported packs in mods/visual-assets under the game profile, then
restart in offline Modern mode. Remove the pack to restore normal rules.

No Python, LLVM, RecompModTool, Visual Studio or editor installation is needed.
Requires Windows 10/11 x64 with .NET Framework 4.7.2 or later (typically
already present). All tools run locally; no mod creation service is required.

The release is unsigned unless the publisher signs it separately. Use a
trusted distribution and verify its SHA-256. Do not bypass OS warnings for
downloads you cannot verify.

The Build screen checks the bundled tools and supplied SDK for integrity.
If a tool is missing or altered, extract a fresh copy of the release rather
than replacing individual files. For build errors, inspect the build log.
Build results and recovery files are under Local AppData\CMC Lab.

70 curated graph nodes, six visual starter templates, nine source-first SDK
examples. Source-first examples preserve their supplied C; they are not
editable visual graphs. Graphs presently generate offline-only API 2
simulation mods. Runtime game compatibility is not established by package
inspection. Test every mod in a separate DKR-R installation before sharing.

Third-party notices are under licenses/ and sdk/; no ROM or game assets
are included. BUILD-ACCEPTANCE.json and native-smoke.txt record build-time
qualification, not an in-game compatibility claim.
