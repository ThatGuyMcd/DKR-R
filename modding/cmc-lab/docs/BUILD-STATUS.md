> Historical engineering-preview report. For current portable packaging status, see ../release/RELEASE-STATUS.md.

# CMC Lab — implementation checkpoint and completion gates

Status: **0.1 engineering preview / partial implementation**, 24 December 2026. All unchecked gates are blockers to claiming 1.0. Toolchain/runtime gates cannot be completed in the supplied Linux environment. The original plan is retained unchanged. A secondary Python loopback editor was added to make authoring usable without a Windows compiler; the agreed native WPF target remains in the package. Most backend logic is Python to share it between the WPF host, fallback and the original Python SDK builder rather than duplicate it in C#.

| WP | Implemented evidence | Remaining gate |
|---|---|---|
| W00 | Solution, SDK expanded unchanged, verified file fingerprint list, catalog and status | Confirm owner tool versions and Windows host; dependency provenance record |
| W01 | Explicit tool pinning, SHA-256 checks, original build.py invocation, original tools.py inspect, build failure receipt | **Blocked: Clang/LLD/RecompModTool unavailable.** Verify matched binaries and run all eight actual SDK example builds. |
| W02 | Versioned JSON model, atomic CLI save, native project open/save/backup and recovery, browser recovery, graph/edge model, history | Formal full JSON schema/migrations, project ZIP import/export, robust resource migration, native recovery tests |
| W03 | 70 curated node definitions, API requirements, phase constraints, public import inventory | Review exact property reflection tables; full adapter/coverage metadata and registry conformance |
| W04 | Typed graph lowering, scoped loops, branches, literal expressions, settings, metadata, deterministic layout-independent output, node source maps; host syntax checks | **Blocked: genuine MIPS compile/link/package; runtime verification** |
| W05 | Native WPF source shell + functional local UI using navy/teal/gold theme | Native Windows MSBuild and DPI/layout test, browser-render and interaction test |
| W06 | Canvas nodes, click-to-connect pins, wires, dragging, search, zoom, deletion, undo/redo, multiple graphs, property editing | Keyboard-only path, functions/macros, multiselect, minimap and comments, stress/500-node interaction, real browser/WPF UI QA |
| W07 | Settable metadata, settings and variables, native resource import and hashed staging, manifest generation and settings preview (fallback) | Full resource ZIP import/export and relocation, validation of cross-file schema variants; actual in-game settings |
| W08 | Build state, isolated source/build directories, real SDK call, receipts and inspection, source ZIP, inspected artifact export, native manual game launching | Pinned toolchain proof; cancellation/streamed logs and history UI; source-map tool qualification; actual compile and in-game testing |
| W09 | Six editable starters; eight unmodified source-first SDK examples; offline validation/export | Clean Windows MVP packaging and true .nrm builds. AI pace and trophy preserved as source examples rather than visual equivalents |
| W10 | Selected gameplay/tuning, typed edits, native input/HUD/audio, scene/dev controls, bounded entity enumeration | Full N01-N18 coverage still incomplete: presentation VM, event queue, full property/collision/catalogue/documents, resource APIs, approved expert adapters, dedicated racing/reload/advanced paths |
| W11 | Generic basic schema-2 designer, action IDs, action branch template, generation and validation | Full preview/controller navigation, all widgets, argument metadata, real game renderer and host action tests |
| W12 | Read-only generated source viewer, SDK source-first examples, source export, searchable local library | Editable isolated expert helpers, source-first arbitrary project import, macros/functions, reusable packs, package inspector UI |
| W13 | Source ZIP, Windows scripts and local fallback, test suite, license and original SDK | Windows app compilation, portable signed/redistributable dependency bundle, clean VM test, stress/accessibility/negative imports |
| W14 | 17 offline engine test cases (all curated node syntax subtests and all 14 templates), 2 loopback endpoint test cases, results included | All original plan acceptance tests, runtime tests both revisions, genuinely inspected generated NRMs, release executable and version 1.0 QA |
| W15 | Manual native app launch and existing standard .nrm workflow | Separate owner-approved engine diagnostics/hot reload and Mod Library publishing. Not implemented or authorised in this checkpoint |

### Reproducible evidence

- Run `python tests/test_engine.py` and `python tests/test_local.py`.
- Engine tests: 17 passed, including 70 distinct node-lowering syntax subtests and 14 starter/source example subtests. GCC O32-like host syntax check only, **not MIPS compilation**.
- Loopback tests: 2 passed, including token rejection and genuine API source ZIP output.
- `node --check fallback/app.js` passed JavaScript syntax.
- SDK expanded integrity: 62 files hashed.
- An attempted starting-bananas SDK build returned a truthful failure receipt after successful validation and source staging. No package was emitted. See evidence for exact error.
- Native WPF source has NOT been compiled. Local HTML interface has NOT been visually rendered in this environment. Both require interaction QA.
- Current platform cannot report or guarantee the user's credit consumption. Work is consolidated into a single handoff to minimize repeated setup and rework.

### Next agent / owner Windows checklist

1. Supply exact matching trusted clang.exe, ld.lld.exe and RecompModTool.exe, plus Python 3.11+ and .NET Framework 4.7.2 Windows build environment.
2. Run Build-Windows.cmd. Fix any native compilation or WPF runtime errors using the included source. Test visual editor against screenshots/requirements.
3. Pin toolchain. Build original core-boot, original guide-starting-bananas and generated Starting Bananas. Verify dkr.json, package digests, relocation report and tools.py inspect.
4. Use an owner-supplied legitimate ROM and matching DKR-R installation; import and approve only the intended package. Test race mode with human/CPU, menu/demo/hub/TT excluded, values min/max, both supported revisions. Record runtime qualification.
5. Run all eight SDK fixture builds, curated generated templates, positive/negative graph cases, clean Windows install and controller UI. Expand W10–W12 coverage against the supplied public headers, rather than inventing adapters.
6. Bundle verified redistributable compiler/Python/tool binaries with licenses and pin configuration; test on clean Windows with no dependencies installed.
7. Only then call the package a precompiled 1.0 release.
