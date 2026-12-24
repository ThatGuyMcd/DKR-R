# CMC Lab — Custom Magic Code Lab
## Complete implementation specification and AI-agent handoff

**Target:** DKR-R Modding SDK 2.1 | **Revision:** 1.0 | **Prepared:** 24 December 2026  
**Application:** Standalone offline-first Windows desktop visual modding studio  
**Visual reference:** https://positron-portal.com/dkr-r/#library (live Community Hub / Mod Library inspected 24 December 2026)

**Deliverable status:** This is a development specification and visual design, not a compiled application. Mockups illustrate intended end states; example build and test states in the mockups are simulated. All functionality must be implemented and verified by the building agent.

---

## 0. Instructions to the implementation agent

You are building **CMC Lab**, not another game, not a web-only demonstration, and not a new mod loader. Make it possible for a person with no C/C++ knowledge to create, configure, test and export a real DKR-R Custom Magic Code. Ship a usable Windows application and its source, automated tests, offline toolchain and manuals.

Use this specification and the supplied mockups as the implementation contract. The user's original SDK archive, not this plan's paraphrases, is authoritative for ABI details, capabilities, callback names, field bounds, manifest syntax, supported engine versions and revision-specific data.

### Inputs
- **DKR-R-Modding-SDK-2.1.zip** included unchanged in the handoff ZIP; expected SHA-256: `e460ef2a581038c4a39b2678b90809e7368f9628130f17ffbfd488c0a15016ea`.
- This Markdown file, `CMC-Lab-Visual-Mockups.html`, and the numbered reference PNGs under `mockups/`.
- A current compatible DKR-R build, legitimate test assets/ROM supplied by the owner, and the matching pinned N64Recomp/RecompModTool build or its source. Request those only when necessary; never distribute a ROM, proprietary game assets, private saves or protected music with CMC Lab.
- Read: `SDK.txt`, `USER-GUIDE.txt`, `MODDERS-GUIDE.txt`, all public headers, `schema/dkr.schema.json`, build scripts and every SDK example. Inspect the actual current game source/launcher interface before proposing optional integration changes.

### Operating rules
1. Start with the build proof, not the polished editor. Establish a vertical slice from graph to compiled and inspected .nrm, then scale.
2. Pin every tool and dependency. Preserve the SDK compiler flags, linker and relocation corrections. Do not replace the native loader, relax package checks, bypass approval, assume unverified signatures, or modify the SDK unless a confirmed defect warrants a separately reviewed patch.
3. Keep the original SDK in a versioned read-only folder; write generated files/builds outside it. The app must never edit another mod, user's saves or installed ROM without an explicit supported workflow.
4. Follow ordered work packages W00–W15. For each: record evidence, tests, artifacts, unresolved items and status in `docs/BUILD-STATUS.md`. Commit coherent increments. Stop claiming a feature works when a test has not run.
5. Build an actual editor. No fake compilation, inert controls, fabricated compiler logs, placeholders presented as supported nodes, or output .nrm renamed from JSON. Features dependent on missing engine support remain visibly unavailable, with the reason.
6. When a task can be tested offline, do so before requiring the user to test. Do not stall all development because DKR-R runtime testing is unavailable: complete static and build tests, label runtime qualification pending, and provide a reproducible tester checklist.
7. Prefer one authoritative schema/registry and one code-generation pipeline. Do not duplicate logic across editor modes or write different code generators per template. Test all public SDK wrappers via a coverage manifest.
8. Target C# 7.3 / .NET Framework **4.7.2** (do not silently upgrade). Use MSBuild on Windows. Cross-platform guest output is mandated; Linux/macOS authoring is a separate future decision.
9. Preserve user projects and undo history. Never overwrite successful artifacts with a failed build. Do not run or auto-import untrusted custom node packs, arbitrary project code or guest mods on open. Require explicit consent for expert source, build and import actions. Keep ordinary mods offline-only by default until eligible deterministic compatibility is reviewed.
10. No external service or internet connection required for core authoring/building after installation. Library publishing, updates and optional package discovery may use network only by user action.

---

## 1. Product definition and release targets

### 1.1 Primary workflow
A new author installs or extracts CMC Lab, checks that SDK 2.1 is ready, creates a project from a curated template or blank graph, selects nodes from a searchable palette, connects execution/data pins, edits exposed settings, validates the mod, presses **Build .NRM**, and imports the resulting standard package into DKR-R via its existing MODS / HACKS workflow. With a compatible install selected they can launch DKR-R for manual import and testing. No separate CMC Lab runtime, dependency or mandatory Lab-specific mod in the game.

### 1.2 Three creation modes (one project model)
- **Quick Create:** a wizard/template editor with labelled controls and plain-English explanations. Users choose affected racers, limits and behaviour and the wizard creates a normal visual graph. Changes are editable in Graph Mode. Quick mode is a view of a recognised template; if arbitrary edits break its recipe, retain the graph and show the reason rather than overwrite it.
- **Visual Graph:** events, branching, typed values, bounded loops, function graphs, reusable macros, variables, SDK nodes, setting references, run status.
- **Expert Source:** generated C/C++ source is read-only by default, browsable with node links and export. User-written C/C++ helpers are isolated in explicit custom-function modules with declared signatures, capabilities, provenance and review. A separate source-first project can build existing user-owned SDK projects; it does not pretend arbitrary C/C++ or .nrm binaries can be converted back into an editable graph. Do not alter generated source in place.

### 1.3 Releases and decision gates
| Release | Minimum contents | Exit condition |
|---|---|---|
| Engineering POC | pinned tools, headless graph model, one starting-bananas graph, generation, real build, package inspection | fixture .nrm is inspected; source and metadata match SDK semantics |
| MVP / 0.1 | project shell, graph editor, core events/logic/racers/settings, basic templates, build output, source view, manual test workflow | user can create/export useful mod from a clean Windows install, no coding |
| Public beta / 0.5 | extended nodes, UI designer, project assets, user-defined functions, SDK diagnostics, compatibility reports, docs, robust recovery, portable distribution | all supported categories have nodes or explicit coverage gaps; clean VM/revision test matrix |
| 1.0 | complete reviewed SDK coverage, template/node pack interchange, reliable first-run, install/update/export, expert modes, accessibility, performance and full manuals | release-gating criteria in §12; no known critical issues, unsupported engine features clearly labelled |
| Optional integration / 1.x | negotiated live link with DKR-R, precise telemetry/tracing, mod library submission helpers | separate engine/website approval, backwards compatibility, normal saves and authority unaltered |

Do not make the optional integration a blocker for the standalone 1.0 release. Deliver each earlier gate as a runnable increment. Estimates are engineering sequencing, not promises about calendar time.

### 1.4 Non-goals and engine restrictions
- Not a Track Lab replacement, ROM editor, asset extractor, general trainer or proprietary game recreation; no game art or code beyond the owner-supplied SDK.
- SDK 2.1 cannot promise unlimited racers, arbitrary character/vehicle switching, full mesh/material/route-topology editing, unrestricted spawning, a new renderer, arbitrary audio mixing, VR or stereoscopic rendering. Expose these only as explicitly unavailable future capability proposals until the owner approves dedicated engine adapters.
- Camera++ has a separate presentation contract: exactly one `on_presentation` callback; additional gameplay imports/hooks/raw references are forbidden. Keep camera presentation projects distinct from simulation projects.
- Native racer roster at most 8; local human inputs at most 4. Generic coordinates, vehicle/character/lap/checkpoint identity and certain object fields are read-only; use reviewed typed operations for movement and checkpoints. Respect scene lifetime, native ownership and existing systems.
- An NRM is trusted executable guest code. Static inspection is not security certification, race correctness or online qualification. The builder and inspector never execute DKR-R.

---

## 2. SDK facts, source-of-truth inventory and build contract

SDK version 2.1 is the authoring bundle; executable API can be **1 or 2**. `dkr.json.schema` remains integer **1** for either API, and each required capability has its own version. Standard new graph projects use portable API 2 and can require retained version-1 modules. Do not indiscriminately upgrade old packages. Both `us.v77` (US v1.0) and `us.v80` (US v1.1) are supported by portable packages; actual test evidence is separate. SDK examples specify different minimum DKR-R versions; analogue driving requires compatible v1.0.14 editions per SDK documentation. Select minimum app version from **verified** capability metadata and source, not from the SDK version string or current website version.

### 2.1 SDK files and ownership
| File(s) | Application use |
|---|---|
| `build.py` | Authoritative compile/link/package orchestration; input project, new output dir, pinned tool path, selected Clang/LLD, optional source map/reference kit |
| `relocations.py` | Preserve linked ELF addends and fix/verify relocation compatibility; retain relocation-report.json |
| `tools.py` | Scaffold, inspect and source-map commands; use for golden build fixtures and packages |
| `runtime.c`, `mod.ld`, `reference-sdk-only.toml` | SDK runtime/linking; use unmodified unless separately approved |
| `include/dkr/magic_codes.h` | Core, settings, logging, resources, RNG, game calls, eligible hooks, racing/trophies; named APIs |
| `include/dkr/game.h` | API 1 racer/object/camera/input/collision/HUD/audio services and types |
| `include/dkr/development.h/.hpp` | API 2 typed reflection, handles, edits, events, tuning, operations, tools UI, documents, catalogues, development controls |
| `include/dkr/presentation.h` | Separate local camera presentation contract and math wrappers |
| `include/dkr/driving.h` | API 2 additive analogue-driving 1; logical recorded accelerator/brake samples |
| `include/dkr/json.h`, `json_read.h` | Bounded JSON helpers for typed tool publishing, canonical data and documents |
| `schema/dkr.schema.json` | Metadata validation (cross-file constraints also required) |
| `reference-us-v77/`, `reference-us-v80/` | Pinned expert revision-specific reference kits and receipts; no arbitrary raw-address beginner nodes |
| `examples/*` | Eight golden references for real behaviour and packaging, see §10 |
| `LICENSE.txt` | MIT for supplied SDK; retain notices, verify redistribution licenses for every external executable/font/dependency |

### 2.2 Build service
SDK archive does **not** contain compiler binaries. Obtain Python 3.11+, compatible Clang with MIPS target, LLD, pinned RecompModTool corresponding to owner's N64Recomp build, llvm-nm and llvm-symbolizer if source mapping. Verify hashes/versions/licenses and real builds before promising a bundled Windows kit. Prefer native Windows x64; where upstream tooling has PowerShell ZIP behaviour use SDK restrictions, safe path handling and test spaces/non-ASCII paths. WSL may be a development fallback, not a mandatory requirement for ordinary users.

Use `build.py` (not a speculative reimplementation):
```text
python tools.py new --id cmc_lab_smoke --output <new-project-dir>
python build.py <project-dir> --output <new-build-dir> --mod-tool <pinned-RecompModTool> --clang <pinned-clang> --lld <pinned-ld.lld> --source-map
python tools.py inspect <new-build-dir>/cmc_lab_smoke.nrm
```
Set pinned executable PATH for optional symbolizer tools. If unavailable, surface diagnostic and build without source map only by explicit selection; never fake debug symbols. SDK output is big-endian MIPS O32 guest code, not x64/ARM host binaries. Original build flags include MIPS target, no PIC, freestanding, no stack protector, no fast contraction, optimized, warning-as-error and relocation preservation. Keep them. Every build runs in a unique clean directory and is cancellable via controlled child-process management. Pass arguments safely without shell interpolation; capture stdout/stderr asynchronously with progress. Do not invoke arbitrary command lines from project files.

### 2.3 Correct .nrm package contents
`mod.json`, `mod_syms.bin`, `mod_binary.bin`, `dkr.json`, declared immutable resources, optional source-map resource. Inspect after compilation and report digest, manifest ID/version/name, API, capabilities, revisions, online/development policy, section/relocation counts and size. Retain matching generated source, ELF, map, full build log and relocation report locally. Do not use stale output if compilation fails; export only the selected verified build with its hash. Export source ZIP separately (user-owned resources only).

### 2.4 Hard limits to encode (validate against the actual guide)
- Profiles: compact 32 KiB heap / 100k callback instructions / 32 native calls; standard 64 KiB / 200k / 128; large 256 KiB / 500k / 256. Combined runtime request ceiling 2M instructions, 1024 native calls, 8 MiB resident mod budget; other active mods may consume this. Estimates and static budgets are not a promise of live fuel.
- 512 handles per owner; enumerate up to 64 results per request; 32 unique edits per atomic batch; 32 persistent property overrides; up to 32 reviewed tool-owned scenery spawns; 32 event records per owner; overflow is explicit. No unbounded per-frame loops.
- 16 Tools UI pages, 256 total fields, 128 published top-level values, 128 table rows, 16 KiB UI payload; 12,000-byte document payload, 4096-byte read chunks; up to 64 debug primitives; 128 live options; 12 author action argument words (final word is host-owned).
- Package limits per SDK: 32 MiB compressed / 64 MiB expanded, 512 archive members; build-time declared resources up to 256 and 32 MiB total; use schema and SDK validation. Bound strings, numbers, IDs (portable lowercase), paths, resource counts, graph complexity, structure and versions.
- Named modules/versions, minimum app version, exclusive systems, dependency resolution, profile and revision consistency are metadata constraints; active game scene and module availability must be checked at runtime.

---

## 3. Technical architecture (implementation decisions)

Use a standalone Windows x64 WPF desktop application, .NET Framework 4.7.2, C# 7.3, MVVM, no required web service or WebView. It is a design preference based on owner's platform; an alternative requires approval, not a silent migration. A minimal custom WPF graph canvas (World -> View transform; shapes drawn efficiently, virtualised panels) provides predictable control. Prefer dependable version-pinned NuGet dependencies compatible with .NET Framework 4.7.2, or small built-in implementations; optional syntax highlighting dependency is not core. No dependency on Unity/Unreal.

```text
CMC-Lab.sln
src/
  CmcLab.App/           WPF views, MVVM, routes, theme, accessibility
  CmcLab.Core/          project model, IDs, graph, commands, persistence, migrations
  CmcLab.Registry/      typed node definitions, SDK mapping, template/node packs
  CmcLab.Compiler/      validation, graph IR, C generation, manifest/resource writer
  CmcLab.Build/         pinned toolchain, process execution, logs, inspection, exports
  CmcLab.Cli/           headless validate/generate/build/inspect for tests and CI
  CmcLab.Integration/   optional game discovery/import launcher, isolated adapters
tests/
  CmcLab.Core.Tests/    serialization, graph, undo, migration
  CmcLab.Compiler.Tests/ golden source, validation, metadata, determinism
  CmcLab.Build.Tests/   genuine SDK fixtures, toolchain/outputs/packaging
  CmcLab.App.Tests/     interaction scenarios, keyboard navigation, smoke
sdk/2.1/                immutable SDK + manifest/hashes/licenses
toolchain/<id>/         pinned distributable tools + licenses
registry/2.1/           core.json, categories, curated adapters, coverage.json
templates/              .cmclab starter projects + readmes
docs/                   user/developer/SDK guides, status, issue list
installer/              portable ZIP, optional installer, dependency checks
```

**Dependency direction:** App -> Core/Registry/Compiler/Build; Build -> Compiler/Core; Compiler -> Core/Registry; Core independent of WPF; CLI uses same libraries, not UI automation. Graph rendering never owns project semantics. Validation service shared across editor, CLI and export. Game integration may use build output but compiler must not depend on game process. Registry packs are declarative by default and never run host code.

### 3.1 Project storage
Use a versioned, human-readable `.cmclab` JSON document plus project-relative managed `assets/`, optional expert `src/`, and per-project build history under an explicitly chosen workspace. A portable project ZIP interchange contains the .cmclab and declared files; imported packages are staged, validated and presented for review. No arbitrary extraction paths, symlinks, absolute paths, reserved filenames, duplicate keys or executable files auto-run. Preserve unknown forward-compatible metadata where safe; newer incompatible versions open read-only with explanation. Stable UUIDs for graph/node/variable/setting IDs, stable lowercase IDs for actual manifest and settings keys. Distinguish name, identity and version.

Minimum shape (illustrative, agent defines JSON Schema):
```json
{
  "format": "cmclab", "formatVersion": 1, "sdk": "2.1",
  "projectId": "9a02df97-891b-4e4b-86ef-8510a43d95c4",
  "metadata": {"id":"fruit_start", "name":"Starting Bananas", "version":"1.0.0", "authors":["Author"], "description":"Starting bananas for selected racers."},
  "target": {"api":2, "domain":"simulation", "revisions":["us.v77","us.v80"], "online":"offline-only", "development":false, "profile":"standard"},
  "settings": [{"id":"bananas", "name":"Starting bananas", "kind":"number", "min":0, "max":10, "default":5, "live":false}],
  "variables": [], "graphs": [], "resources": [], "dependencies": [],
  "requiredNodePacks": [], "editor": {"activeGraphId":null, "pan":[0,0], "zoom":1}
}
```
Graphs contain node instance IDs, stable registry node type ID + version, coordinates, pin literals, comments, edges referencing node/pin IDs, and semantic function/event IDs. UI positions/comments/pan/zoom must not affect generated code or deterministic manifest. Store only project-relative resource path and content hash, never host absolute path, credentials or ROM bytes. Atomic save via temp+replace and recovery backups; autosave to separate recovery path, recover with user choice; undo/redo transactions for multi-select/multi-edge edits, bounded history. Open, Save, Save As, Duplicate (explicitly regenerate package ID if intended), import project, export project ZIP, recent projects, delete only after confirmation.

### 3.2 Node registry contract
Maintain a versioned registry curated from public headers + guide + example sources. Generate candidate lists from declarations to catch omissions, but **never** automatically expose arbitrary symbols as safe nodes. Each entry:
- Stable ID, version, name/category, search keywords, beginner/expert visibility, description, examples, links to SDK header and guide, supported domain/phase/context.
- Pins: execution/data, direction, type, optional/default, min/max/unit, multiplicity, enum values, world/scene handle lifetime, failure path.
- Lowering kind: pure expression, SDK adapter, branch, bounded loop, state, event, named hook, resource/schema adapter; curated code-generation template with typed placeholders (not user string interpolation).
- Requirements (named module and version, API, min app version if known), exclusive systems, revision restrictions, read vs write, deterministic/online policy, development requirement, cost guidance, error mapping, supported scene/vehicle conditions.
- Status: implemented/tested-static, tested-runtime with evidence, conditional, expert-only, not exposed (protected/unsupported with reason). Provide exact coverage.json keyed by public symbol/operation/property and tested package, not marketing node counts.

Example (abbreviated):
```json
{"id":"racer.set_bananas","version":1,"name":"Set Bananas","category":"Racers",
 "domain":"simulation","phase":["tick"],"requires":{"core":1,"entities2":2,"transactions2":2},
 "pins":[{"id":"in","type":"exec","dir":"in"},{"id":"racer","type":"racer_handle","dir":"in"},{"id":"amount","type":"int","dir":"in"},{"id":"ok","type":"exec","dir":"out"},{"id":"error","type":"exec","dir":"out"},{"id":"status","type":"status","dir":"out"}],
 "lowering":"sdk2_racer_bananas_edit", "bounds":"query verified reflection", "status":"candidate"}
```
A candidate is not visible as supported before adapter/tests exist. Add a safe high-level node when combining typed calls improves usability; avoid misleading "God mode" claims. Specialised templates may claim systems (e.g. ai-pace or race-laps) based on their actual behaviour, not every incidental field read.

---

## 4. Graph editor and compiler semantics

### 4.1 Canvas interactions
- Event graph tabs + named function graphs; project tree for Graphs, Functions, Variables, Settings, Resources.
- Search nodes by plain-English words, API symbol, category and aliases; keyboard-add or drag into canvas. Right-click canvas gives contextual palette; drag from pin filters compatible inputs/outputs. Node docs show what it does, legitimate contexts, caps, success/errors, cost and example.
- Infinite-feeling canvas with bounded coordinates, pan (middle/space drag), wheel zoom around pointer (25–200%), snap toggle, box selection, drag multi-selection, minimap, fit-to-selection, zoom-to-diagnostic, tidy layout, comments/groups, reroute points, copy/paste/duplicate/delete, undo/redo, search graph, breadcrumbs.
- Execution pins use solid cream triangle/flow; data pins distinct types: integer gold, float teal, boolean coral, string purple, entity blue, vector mint, status amber. Shape/icons and labels supplement colour. Wires show direction, hover highlight, invalid drop explains why before committing; input cardinality enforced, no silent replacement.
- Selected node inspector has inline title, real typed fields, validation, help, required capability, source link and phase restrictions. Error list click centres corresponding node. Zoom, pan and graph tabs are persistable preferences not code.
- Make UI scale cleanly at 1280x800 minimum, 1440x900 preferred and 1920x1080. Panels resizable/collapsible; keyboard traversable; no continuous animation in canvas. Render only visible nodes/wires and batch layout/changes. Preserve operation responsiveness with 500-node graph acceptance test.

### 4.2 Semantics (not just drawing nodes)
Execution edges and data dependencies separate. One event handler graph entry maps to an exact supported callback or reviewed event-dispatch adapter. In event queue paths explicitly subscribe/drain bounded number, handle overflow, and evaluate event data in deterministic tick context. Multiple graph handlers merge deterministically or reject duplicate entry as appropriate. Distinct graph domains:
- **Simulation:** deterministic lifecycle/gameplay state; only allowed tick/phase operations; private state and RNG rewind with engine. Timers expressed in deterministic ticks/logic units, not wall time; outputs do not depend on local UI, physical controller polling, clock, file IO or network.
- **Presentation:** isolated local camera project, separate supported callbacks and imports; no gameplay writes. Native HUD draw nodes use their eligible HUD draw phase rather than pretending presentation camera imports are compatible.
- **Development tools:** explicit development flag where needed, isolated saves/approvals, host-authorised shared commands and on_tool action path even during pause; copies for presentation. UI action ID mapping and scene authority validated.

Typed ports: bool, signed/unsigned int, float, enum, string, vector3, colour, angle16, status, racer/entity handle, typed event and approved resource/catalogue identity, bounded lists. Distinguish bool false from status OK (0); integer versus IEEE bits; native speed units not m/s, angles converted by explicit node. Explicit conversions with range checks, no silent narrowing or stale handle coercion. Track validity and scope, reacquire on scene transitions, expiry on despawn and failed status. Pure nodes evaluate as required, side-effect nodes execute once in flow; order stable. Branch requires bool, loops need compile-time upper bound or proven bounded iteration with guarded break; no arbitrary exec cycles, recursive functions, infinite event feedback or host threads. Prevent use-before-definition on branch joins; explicit merge/default, variable with lifetime (callback, instance/state, scene), recorded initialization; function parameters and return types; reject recursion and ambiguous ownership.

### 4.3 Compiler pipeline
1. Freeze project snapshot (including registry version/digests) for build; validate project schema, metadata, paths, graph IDs, unknown node versions, resource sizes.
2. Resolve nodes/adapters -> typed intermediate representation (IR), execution DAG/structured bounded loops, data dependency checks, function order and variable initialization.
3. Validate reachable nodes, type/multiplicity/units, phase, domain, SDK API/revisions, capabilities, authority, exclusive systems, budgets; differentiate errors from warnings. Detect dead nodes, ambiguous branch flow, conflicting writes, unguarded status, stale handle use and excessive work. Determinism analysis only marks eligible graphs, not guarantees runtime or online support.
4. Lower to readable deterministic C (initial preference) or reviewed freestanding C++ helper; generate sanitised stable symbols, use SDK headers and adapters, explicit checked status, `size=sizeof(...)`, finite/range-clamped or rejected values, correct record layouts, bounded loops and private checkpointed state. String literal escaping, no raw user text as code. Curated template expansion only; user expert code separate and trusted. Prefer reviewed typed APIs, not writing arbitrary guest memory.
5. Generate `mod.toml` manifest/config_options, `dkr.json` schema 1, optional tools.json schema 2, canonical resources and `node-source-map.json` build-side mapping (node ID -> generated file/line range/function). Choose required modules union, correct versions, min app version, conflicts, systems, revisions, development/online/profile and live settings. Preserve API 1 if project requests it and compatible node set.
6. Validate against SDK rules + cross-file invariants. Then run pinned build.py and inspector. Source-map support gives callback entry mapping, not exact runtime failing instruction/node. Map compiler diagnostics to node and pin precisely where generated lines permit; runtime callback fault link is approximate unless explicit instrumentation was added and verified.
7. Store result receipts and output; no export on failure. Produce reproducible output by stable ordering/names, canonical JSON/TOML, fixed SDK input, build metadata, no host paths in published resources; compare hashes on identical builds, explain any tool nondeterminism rather than fake equality.

### 4.4 Error/validation UX
Show plain-language diagnostic + severity/code + node/graph + SDK status + resolution; details toggle for C line and command. DKR2_INVALID, STALE, PHASE, AUTHORITY, UNAVAILABLE, BUDGET, CONFLICT and RELOAD mapped to actionable messages. Failed SDK action routes through Error pin (or reviewed default abort/log); no hidden success. Inspector can reveal incompatible node categories with disabled reasons. Validation checks local and selected mod metadata, not the entire runtime; final compatibility requires actual loader and tests.

---

## 5. SDK node coverage roadmap (agent's registry backlog)

Every category below must be reviewed. Implement high-level safe nodes first, then typed wrappers with failure paths. Capture the exact public symbol, named capability version, field flags/range, callback phase, required profile and supported scenes in coverage.json. Include candidate, conditional, expert-only and protected/unsupported outcomes. Do not claim every available game symbol is a safe public SDK operation.

| ID | Category / planned node families | SDK source / particular rules |
|---|---|---|
| N01 | Boot, frame, frame end, scene lifecycle, racer spawned/despawned, lap/checkpoint/item/result change, development tool action, live setting change | magic_codes.h / development.h; callbacks verify exact names/order; events2 bounded queue, overflow; on_tool while paused |
| N02 | Variables, literals, arithmetic, comparisons, boolean, select, switch, branch, sequence, bounded for/foreach, function, break, tick delay, vector/math, status | deterministic private state; bounded operations, conversion and no cycles; random via SDK RNG |
| N03 | Get current racers/objects, select player/CPU/all/vehicle, find by logical identity, handle validity, read state, inspect properties | game.h/racers/objects, entities2/reflection2/catalogues2; 64 per page; generation lifetime, no stale index caching |
| N04 | Racer speed/lateral speed, bananas, item/ammo/level, boost/shield/type/ticks, skill, throttle/brake/buoyancy, read player/character/vehicle/lap/place/checkpoint/finish | transactions2; typed property ranges/flags; read-only identity where required, atomic edit and override caps, unavailability |
| N05 | Racer tuning: weight/handling/acceleration factor, speed cap/reset, CPU freeze, AI and boss pace templates | racer-tuning2; factors 0.1–4, cap 0 or up to 100 native units; boss acceleration unsupported where noted; scene resets, exclusive provider |
| N06 | Get logical input, button pressed/held/released, stick, analogue levels/apply reviewed effort caps | input v1, analogue-driving 1 API2; 0..255 recorded samples, compatible v1.0.14, human control restrictions, no physical poll in simulation |
| N07 | Position/rotation/scale/opacity/velocity, shading/light/trigger read or supported edit; safe teleport, reviewed scenery clone/delete owned spawn | operations2 & transactions2/overrides2; generic position read-only, teleport native bookkeeping; no arbitrary object free/spawn |
| N08 | Ordinary race laps, logical course selection, restart/warp/return menu, custom cups, extended lap adapter | operations2; 1..3 ordinary laps before lap completion, conflict rules; trophies/racing API1 example owns extended 8x100 timing and bounds; native TT disabled for extended laps |
| N09 | Course/character/cup catalogues, scene rules, checkpoint routes/edit+rebuild, segments, triangles, AI links, anchors/triggers, ray/sphere/floor queries | track-tools2/catalogues2/collision2 + collision v1; no mesh rewrite or topology edits, bounded probes/status, actual catalogue identities |
| N10 | Native fog, initialized weather, native shading, scene support | operations2/overrides2; no new rain resources in dry scene, native shading not RTX/dynamic renderer |
| N11 | Play available game sound/music command, stop/fade, soundtrack configuration template | audio v1/operations2; initialized native bank IDs only, launcher owns custom soundtrack assignments; no arbitrary playback API or asset redistribution |
| N12 | HUD text + placement under allowed HUD draw hook; local debug line/box/label; presentation camera snapshot/input/pose/query/math; separate camera tools handoff | hud v1; ASCII bounds; presentation.h/local contract, approved presentation2 tools; no gameplay writes during draw, no second render/VR |
| N13 | Setting number/enum/string, defaults, option/schema generation, live number/enum set/reset, opt-in cross-mod live setting | settings v1, live-settings2; only opted-in eligible Number/Enum; Strings/resources/deps frozen; cross-mod edits authorised development, reset semantics |
| N14 | UI pages and fields, action event, publish copied values/status, field visibility, table/inspector, confirm buttons, built-in diagnostics/authority/document/camera/debug/reload widgets | tools-ui2; immutable tools.json schema 2; 16 KiB, action IDs and bounded args, phase/ownership/required modules |
| N15 | Development pause/resume/single step/timestep, diagnostics, scoped documents publish/read/accept, debug overlays, supported offline reload | simulation2/documents2/presentation2/reload2; explicit development/save scope; documented limits; instruction-only offline compatibility |
| N16 | Resource size/read, admitted canonical data, JSON helpers, catalogue query, SDK capability/version, log, bounded allocation/free where necessary | resources/core; declared resources only; no host file/process/network access; private allocation expert/managed helpers |
| N17 | Dependencies, exported functions/events, eligible before_/after_ hooks, reviewed named symbols/context/calls, expert C/C++ adapter extensions | magic_codes.h/guide; trusted optional expert mode, exact signatures and revisions, capability checks and exclusive systems; no access to protected scheduler, renderer, device, loader or arbitrary external processes/memory |
| N18 | Data & compatibility workflows: custom node packs, source-first existing projects, manifest/revision/ownership inspection, imports/exports | SDK build/inspect/schema, safe project formats; .nrm binary inspection only, don't promise decompilation |

### Adapter authoring process
For each N-family:
1. Read precise header, guide and relevant example; add registry entry and a brief human explanation.
2. Implement checked adapter and one golden generator fixture (correct ABI/import/module/version for API).
3. Add positive and negative graph validation tests; compile real fixture and inspect. Add edge cases for statuses, stale handles, wrong phase/scene, invalid values, bounded loop/errors.
4. For runtime-capable hardware/ROM/test game, test expected gameplay in both revisions as applicable, plus safe restart and interaction with known ownership. Record evidence. If unable to run, mark static only; never assert game works.
5. Expose in beginner/visual/expert palette only after correct level of review. Update templates and docs.

---

## 6. Designers and resources

### 6.1 Project Settings and mod identity
Editable mod display name, immutable-on-release ID (change warning), semver, authors, short/long description, compatible revisions, author metadata, min app version, dependency version list, conflicting mods, system claims, target domain, profile, API, development flag, online policy. Automatically calculate requirements from graph + reviewed overrides. Display effective declaration and reason per node. Expose actual SDK support instead of estimated universal compatibility. Preview generated metadata/source on demand.

### 6.2 Settings Designer
Create/reorder/rename/duplicate/remove settings; referential checks and explicit replacement when a referenced ID changes. Types are SDK manifest Number/Enum/String: map checkbox/toggle to a two-option enum (not an invented native Boolean schema), number sliders with valid finite min/max/default, bounds/step for authoring preview, enum unique choices and legal default, string default length. UI text/labels and stable IDs; display control as it will be supported by actual launcher, distinguish mock preview from exact production renderer. Drag setting reference into graph. Default values validated live. API2 eligible number/enum live opt-in requires live-settings2 and dkr.json live_options; if user selects String or resource changes, disable live with explanation. Preview updates graph defaults and metadata only; changing preview does not alter a running game. Offer restore defaults, test invalid values, split editor/live preview, generate manifest and check IDs.

### 6.3 In-game Tools UI Designer
This is separate from launcher config_options. Compose supported schema 2 generic pages and controls: text, button, number, integer, toggle, enum, vector, colour, search, table, inspector and approved built-in diagnostics/authority/console/document/camera/debug/reload widgets. Left palette/pages, centre simulated device preview, right properties for stable IDs, labels, limits, help, readonly, visible, confirm, argument index, action ID, widget-specific capability. Drag/drop, keyboard reorder, page management, linked action graph, preview with keyboard/controller focus test, validate 1–16 pages / 256 fields, 1..65531 action IDs, 12 author args, field uniqueness/visibility/references, copied JSON value types/limits. Generate immutable tools.json schema 2 and resource mapping. Compile actions to approved on_tool/tick owner callbacks; use actual host controller-friendly renderer, no arbitrary ImGui code or host device access.

### 6.4 Resources / catalogues / documents
Import explicitly chosen user assets (JSON and any SDK-supported resource format); inspect type/content/hash/size, ID/path, duplicate names, description, usage, replace/remove with graph reference checks. No embedded original copyrighted game assets, ROMs, private saves/logs, fetched protected music or undeclared external resources. Package only necessary declared immutable resources. Source or ZIP import has safe extraction and review. Course/character lists use logical identities from available approved catalogue or typed user-provided IDs, not guessed row numbers. Provide offline editable catalogue placeholders (unverified ID indicator) when game not connected. Documents are scoped API2 bounded .dkrdev imports/exports via game UI and review; never export live game RAM or overwrite installed tracks/save.

### 6.5 Expert, custom reusable functions and node packs
- Function graphs are first-class typed input/output graphs, nonrecursive; can be packaged as declarative node packs with version, license, description, dependencies, SDK requirement, docs/thumbnail and hash. Import preview shows node list, version conflicts, source, trust status; no executable host plugins.
- Optional expert-only source helper module is not arbitrary code generation from unescaped strings. It is explicitly authored guest C or freestanding C++ with review and declared function signature/phase/capability/system ownership; compile only on explicit user action and preserve SDK trust/approval.
- Source-first mode imports reviewed user-owned SDK project files with metadata and resources; validates, builds and shows source. No decompiler or automatic C-to-graph promise. Existing NRM import is inspection only using tools.py; show identity/origin/manifest/capability/size/hash and cannot infer original graph.
- Editor includes readable generated source with line->node navigation, source export, find and compare last snapshot, code editor for explicitly permitted separate helpers. Never silently overwrite user helper code on generation.

---

## 7. Visual design and application screens

### 7.1 Look and feel
Derive design from owner's live DKR-R Community Hub and Mod Library: dark navy backdrop, deep blue panels, thin teal-blue borders, saturated turquoise card gradients, cream headings, yellow/gold CTA, warm orange selected/alert accents, muted aqua/steel text and a subtle gold/blue racing stripe under the header. The observed website uses a playful racing-style heading font and sky imagery around community panels. Adapt it for professional work: small, lively uppercase title treatment; readable Segoe UI or similar for dense controls; keep any decorative racing/sky details only on landing/template areas, never behind graph text. Mockups use original typography approximations and abstract racing-style graphic shapes, not copied game screenshots/logos or external fonts. Owner may supply approved branded assets later. Do not copy Community Hub navigation 1:1: desktop-specific navigation/actions are required.

Approximate tokens (sampled visually, intentionally adapted):
| Token | Hex | Use |
|---|---|---|
| Shell | #081b28 | title/navigation/footer |
| Background | #0b1f2e | content |
| Panel | #102c3c | sidebar/card |
| Canvas | #091d29 | graph grid field |
| Border | #315164 | panel outlines |
| Teal gradient | #166789 -> #0b4059 | category tiles |
| Accent | #ffc76c | primary action, active focus |
| Cream | #fff2c7 | display headings |
| Text | #e7f0f4 | body |
| Muted | #a3becb | help/status |
| Orange | #ee6a3b | selected tag / alert |
| Success | #67d6b5 | validation |
| Danger | #ff8584 | error + icon |

4/8 px spacing grid; 8-12 px radius panels, 4-6 px controls and graph nodes; 13–14 px density for editing, 15–16 px body, 26–36 hero headings. 1px outlines, subtle shadows, high contrast. Gold is reserved for primary action/current focus. No clutter or decorative badges that don't convey status. Dark-first, optional high contrast (keyboard focus and readable text). Icons via consistent license-compliant vector library; node pin colour + labels/shape. User-selectable zoom and text sizing. Preserve naming and actions across views.

### 7.2 Screen map
Refer to numbered PNGs and navigable HTML. Mockups are concept screens with demo data. All real actions require actual handlers.

| Screen | Key content and actions | Reference |
|---|---|---|
| Home / Project Hub | New/Open projects, Quick Create, templates, SDK health, recent projects and help | 01-home.png |
| Visual Graph | global Build/Test/Export, graph tabs, searchable library, node/function/variable project tree, large canvas, properties, minimap, validator/status | 02-graph.png |
| Settings Designer | list/reorder, property editor, interactive launcher preview, live eligibility + linked variable | 03-settings.png |
| Tools UI Designer | pages, control palette, editor/preview, bound field/action properties, action graph | 04-tools.png |
| Build & Export | validation, toolchain health, actual logs, compatibility, build history, NRM/project/source export, manual test actions | 05-build.png |
| Node & Template Library | category tiles/search/tag filters, node docs, coverage/status, starter templates, installed packs | 06-library.png |
| Expert / Diagnostics | generated source with selected node mapping; SDK requirements, source/metadata, optional diagnostic and manual testing panel | 07-expert.png |

First-run/setup dialog: detect bundled toolchain and verify checksums, show SDK version, selected game folder optional, project workspace, ready/error instructions; no sign-in. New project wizard: Blank / Template / Camera presentation / Development tools / Expert source, identity and compatible target, project folder, one-click create. Main nav has Home, Graph, Settings, Tools UI, Library, Build, Expert. Toolbar contextual global save, undo, redo, Validate/Build/Test/Export (disabled when unavailable, tooltips explain). App status bar shows SDK/API, target, saved state, validation, toolchain, zoom when relevant.

Additional dialogs accessible from screens: project metadata & compatibility, node pack import details, resource manager, code source import/export, project recovery, installation diagnostics, settings/preferences, SDK release picker, about/licenses, docs. Node errors centre node and show remedy. Avoid cramped modal chains and a hidden command console.

---

## 8. Build, test and integration workflows

### 8.1 Build and export state machine
Idle -> Validating -> Generating -> Compiling -> Linking -> Packaging/Relocations -> Inspecting -> Succeeded / Failed / Cancelled. UI displays true stage based on captured SDK output or labelled operation; don't fake percent. Stream logs, clear errors, copy, export log (scrub local private data), open generated source at diagnostic. Disable overlapping builds or queue an explicit snapshot. Cancel gracefully; after cancellation output is not marked complete. Re-run produces new directory. Build receipts include SDK/tool versions/hashes, project digest, timestamp, output path, NRM digest/size, static inspection metadata, warnings; references exact snapshot. Export enabled only for successful inspected selected build. Destination file picker, overwrite confirmation. Old successful build remains labelled as old and exportable only by explicitly selecting it, not mistaken for current graph.

### 8.2 DKR-R test workflow, no required engine changes
Initially locate chosen DKR-R executable/folder via file picker, validate version by documented local metadata if available (otherwise user selects/marks unknown). Launch only explicitly; open output folder or copy chosen NRM to user-approved location where appropriate; manual MODS / HACKS import, Details review/approval, enable, fresh game. Never write assumed private mod directories, bypass trust, auto-enable unreviewed code, alter ordinary saves or use undocumented launch flags. Show test checklist: selected compatible engine/API/revisions, backup / development save when appropriate, confirm active mod/version, correct scene, expected effect, restart/disable, evidence/logs.

Existing SDK supports live setting overrides, tools UI diagnostics, development saves, docs, and restricted **offline instruction-only** reload for compatible API 2 development mods with matching schema/metadata/layouts/imports/hooks/resources etc. Label reload eligibility conservatively; user explicitly imports & approves incoming edition through host UI. Resource/settings/layout changes may require restart; no live replacement online. Do not market host-side full graph stepping unless implemented in an approved integration.

### 8.3 Optional DKR-R integration (separate project / gate)
After standalone public beta, owner approves contract and game repo work. Verify existing launcher API/CLI/IPC (none promised by the provided SDK). If absent, propose explicit local protocol with version negotiation, user starts session, local-only boundary, read-only telemetry of allowed diagnostic snapshots; development commands remain within existing game authority/capability/save rules. No arbitrary host process or RAM access. Source-level graph tracing would need reviewed optional instrumentation (node IDs, deterministic semantics, bounded ring, diagnostics outside game decisions). Old apps still work with manual workflow. Never treat an editor button as proof game accepted or executed code. Require opt-in development mode and user approval for test imports; no original saves or online live code replacement.

### 8.4 Online and compatibility
Default offline-only; deterministic flag only if graph domains and node registry rules allow, user confirms and runtime evidence supports it; display static eligibility separately from verified online. For authorised development shared actions, existing Rollback host mode/Development lobby, matching editions, consent, host and scene generation rules apply. Do not change engine identity or admission. Check known mod dependencies/claims from inspected selected packages; unknown conditions are warnings, not false green ticks. Distinguish normal gameplay API2 package from development tool (dev flag changes save/admission). In ordinary game modes protected progress remains host-owned.

### 8.5 Community publishing (optional website integration)
Provide local export wizard from 1.0: display name, ID, semver, author, description, tags, screenshots supplied by user, SDK min, target revisions, dependencies, online/development qualifications, NRM checksum and source/project zip. Preview mod card matching Library. Initially **Open Mod Library** and user manually submits through existing review process. Later owner approves official endpoint/auth/schema for templates/custom node packs and submissions. Don't invent endpoints, use admin/moderator credentials, automate moderation, publish automatically, or couple editor/build to remote availability. Import/download packages explicitly; show provenance/licensing/trust. Existing website branding remains consistent; no website changes in MVP.

---

## 9. Implementation work packages in dependency order

Use one task record per W-package and separate acceptance checks for all N-families. Work in vertical slices; no work package marked done without cited tests. If an implementation agent is restarted, read BUILD-STATUS and last completed checks rather than rebuilding solved areas. Sequential order is intended; independent UI artwork/docs/tests may be worked alongside stable schemas without breaking dependencies.

| WP | Dependencies | Deliverable and acceptance gate |
|---|---|---|
| W00 Repository + input audit | none | Create repo, solution, pin .NET/C#, README, SDK fingerprint, tool manifest, dependency/license ledger, status/test matrix. Read entire SDK. Record real engine/tool versions & missing inputs. No invented external tool version. |
| W01 Toolchain proof | W00 | Pin portable Python, LLVM, actual RecompModTool; verify hashes, licenses, process wrapper. Run original core-boot and starting-bananas builds, tools.inspect; capture outputs/digests. On clean host missing dependency -> actionable repair screen, not a false success. |
| W02 Core project model | W00 | Versioned JSON Schema, serializers/migrations/atomic save/recovery, graph/edge/ID types, undo command model, resources/dependencies, CLI project load. Round-trip tests, unknown node/version and corrupt-project cases. |
| W03 Registry foundations | W02 + SDK audit | Registry schema, typed pins, capabilities/domain/phase metadata, coverage inventory all public headers/operations, core N01/N02/N03/N04/N13 subset. Registry parser/validator. Candidate nodes hidden until tests. |
| W04 Graph compiler vertical slice | W01,W02,W03 | Build typed event/flow/setting/racer nodes to C, mod.toml,dkr.json; CLI validate/generate/build/inspect; starting-bananas example with race-only guard, deterministic source mapping, valid NRM. Positive, invalid type, phase, stale handle path, finite/range, branch and bounds tests. |
| W05 Visual shell | W02,W04 | Mod Library-inspired WPF theme, Home/Quick Create/New/Open, main toolbar and project navigation, first-run toolchain check; graph generated via actual W04 path, no fake buttons. Layout inspect at 1280x800, 1440x900, high DPI. |
| W06 Full graph workspace | W03,W04,W05 | Canvas pins/wires, search/filter, drag/drop, context palette, tabs/functions, undo/redo, copy/paste, pan/zoom, multiselect, diagnostics navigation, properties/doc linking. Keyboard path supports creating sample graph without mouse; responsive 500-node graph tested. |
| W07 Settings + resources | W04,W06 | Full settings designer with live eligibility and real manifest output, metadata/project settings, resource manager ZIP staging. Graph reference checks. Positive/negative manifest/schema tests, export source. |
| W08 Compiler/build UX | W01,W04,W05,W07 | State machine, cancellation, real async logs, inspection receipts, current/stale build distinction, export NRM/source/project, game-location/manual test checklist, errors map to graph. Cancel and build failure preserves prior export; success hash matches file. |
| W09 Core templates/release MVP | W06,W07,W08 | Tested Quick Create/blank, Starting Bananas/AI Pace/simple HUD and safe tuning templates (mark scene limits). Manual QA on clean Windows without tool installs. MVP packaged with docs/tests; runtime results or pending clearly recorded. |
| W10 Extended SDK nodes | W09 | N01–N18 adapter coverage, typed operations/reflection, racing/trophy, catalogue/collision/environment/audio/analogue input/camera; separate domain support; guarded expert paths. Every registry entry has test/evidence or blocked reason, no fake calls. |
| W11 Tools UI Designer | W07,W10 core service | Generate real schema2, pages/fields/actions/published values, preview/simulator with explicit demo state; Dev Menu-derived fixture (not a duplicate app UI); docs, tool authority and save policy. Limits and invalid action tests, game acceptance pending if unavailable. |
| W12 Expert + reusable content | W10,W11 | Expert generated code viewer, custom guest helper, source-first import, typed functions/macros, node-pack project export/import, docs and library screen, package inspect/read-only. Conformance, trust preview, migration tests. |
| W13 Distribution + QA | W08–W12 | Offline portable Windows x64 ZIP + optional signed installer only when signing available, licenses/checksums, repair/uninstall preserves projects, on both clean and existing installs. Stress/accessibility/negative import/build tests. No dependencies downloaded silently; test no network. |
| W14 1.0 acceptance + release | W13 | Complete matrix in §12, 8 SDK fixtures plus generated equivalents selected by coverage, runtime smoke per revision with owner test assets, documentation, demo projects, known limitations, build artifact/digest, no unresolved critical problems. |
| W15 Optional ecosystem integration | W14, owner approval | Propose and implement versioned game diagnostics/development integration and Mod Library publishing workflow after contracts confirmed; existing manual build/export continues unchanged; separate regression suite. |

### 9.1 Agent execution pattern (for every task)
- Read relevant source; state acceptance tests first; implement smallest working change; add unit/negative tests and genuine builds where applicable; inspect UI where changed; fix before commit.
- Commit format `Wxx: <functional outcome>`; include test results and exact commands in BUILD-STATUS. Put logs/digests in evidence directory and retain build outputs outside source control; no ROM/private data or binary bloat.
- A work package is not complete simply because code exists or a screenshot looks correct. If Windows runtime/DKR-R unavailable, mark that gate pending; never replace genuine tests with mocked success.
- Keep user updates tied to working deliverable milestones. At end, provide installer/portable zip, source zip/repo, test report, docs, compatibility matrix and missing test requirements. Ask for user decision only for genuinely external blockers, policy-changing engine integration or uncertain requirements.

---

## 10. SDK examples converted into regression fixtures and templates

All eight shipped examples compile unchanged against pinned SDK before any generator claims. Use them as references, not unverified copy/paste. Teach beginners with generated, explained graphs and limits; keep native complex flows as reviewed recipe adapters where arbitrary graph construction could break invariants.

| SDK example | Regression | CMC Lab reference template / target |
|---|---|---|
| core-boot | Minimal boot log, API/metadata | Hello CMC Lab, beginner |
| guide-starting-bananas | Settings + roster-setup native hook | Start Bananas; narrower real-race/human-vs-CPU guard, number + enum + optional label; both revisions |
| ai-boss-difficulty | Native AI pacing and per-boss rules | AI/Boss Pace with documented range; claim ai-pace |
| live-ai-difficulty | API2 opted-in live numbers | Live AI pace; development edit flow, no co-enable with original ai-pace owner |
| analogue-driving | API2 analogue-driving 1 | Recorded analog input and native caps; compatible v1.0.14, launcher bindings |
| custom-trophy-races | API1 extended lap timing + native flow | Cup Builder, ordered logical courses, reviewed extended adapter; conflict with ordinary lap override; no native TT for extended laps |
| custom-soundtracks | SDK metadata/catalogue capability template | Course/hub/boss soundtrack configuration via existing launcher; user supplies authorised audio, no invented guest playback API |
| dev-menu | API2 tools JSON, actions/capabilities/isolated development | Tools Designer, development settings+telemetry/doc/route examples; do not auto-enable |

Additional starter templates only after adapter tests: simple speed cap/handling, CPU tuning, timed boost rule, race-rule presets, valid HUD text, Camera presentation (separate), fog and eligible weather, checkpoint query/editor (development), debug collision probe, custom Settings, custom Tools UI and reusable Function Pack. Introduce tutorials editing each template visually and verifying expected results. Do not market a speed-class multiplier that implies arbitrary native race physics unless the adapter is reviewed.

---

## 11. Test strategy and dependency/quality controls

### 11.1 Automated
- Unit: types, graph connection direction and cardinality, type conversion, branch joins, bounds/unbounded cycles, use-before-init, stable IDs, schemas, undo/redo transaction, deterministic code generation ignoring UI position, metadata API/module versions, resource/path budget, tool status.
- Golden: compare generated C/TOML/JSON/resources to approved fixture; compile using real SDK tools, run tools.inspect and assert IDs/version/modules/revisions/sections/relocations/hash. Test both API1 and API2 packages where applicable; separate presentation contract. Source map match node and actual callback entry (not exact runtime instruction).
- Negative: stale handle and unavailable scene adapters fail safely; protected/unknown nodes rejected; invalid phases; overflow/loop bounds; unsupported live option; duplicate setting/manifest/resource IDs; malformed project JSON, oversized/invalid archive, path escape and mismatched reference receipt; wrong SDK/tool version; cancel/timeouts/missing executable; broken compiles do not export yesterday's build. Test no project mutation on failure.
- Integration: compile unchanged eight examples; generated representative projects from every N-family or mark explicit unsupported/unavailable; repeated identical input build, verify digest or document nondeterminism. Build with spaces and unusual supported paths, non-ASCII real paths where tools support; explicit actionable diagnostics otherwise. Test optional source map and all profiles; validate cap limits.
- UI: create/open/autosave/restore; node palette search; keyboard and mouse graph interactions, invalid wire, undo/redo, graph pan/zoom minimap; centre diagnostic; settings preview and linked variable; tool pages/add/rename/drag/confirm, Build/Browse/Export; cancel, no overlapping builds; DPI and window resize. All menus, shortcuts and commands functional, no dummy content advertised.
- Performance: set baseline Windows reference hardware and test 500-node graph pan/zoom/validation, 1000-node load/save, large permitted but bounded resources and 20 successive builds. Initially target interactive pan/zoom ~60 fps on reference hardware, validation under 500 ms for typical 100 nodes, no UI freezing during compile, track measurements and regressions; optimise before promising. No unbounded memory accumulation.

### 11.2 Manual runtime and release QA
Test in owner's legitimate DKR-R environment, separate development saves where needed:
- Windows clean VM offline first launch, SDK/toolchain verifies and genuine NRM builds (no Python/LLVM/WSL install). Verify portable paths/repair and license display.
- US v1.0 and v1.1 compatible app editions: import, Details approval, enable, launch fresh scene, verify defined results, disable/restart and normal gameplay restored. Test humans/CPU filters, event ordering, scene unload/reacquire, boss and vehicle restrictions, setting bounds, unavailable weather, standard racing, trophy flow, HUD and camera presentation.
- API1 unchanged examples, API2 settings/tuning/events/operations/tools and analogue input version support, explicit development save isolation. Runtime diagnostics status/errors; no unsafe game calls; budget behaviour and ownership/conflicts. Include offline native reload only for verified compatible dev builds; rejection tested for incompatible resource/layout.
- Online only when owner supplies matching compatible test peers and consent: deterministic reviewed normal mods, Development lobby commands with authority and matching edition, rollback/replay, disconnect/reconnect, no achievement/progress side effects. No live code replace online. If no test peers, mark not online-qualified; default exports offline-only.
- Cross-platform NRM import on available supported DKR-R platforms (Windows/Linux/Android where supported) uses same guest code; record actual tests independently rather than assume. CMC Lab editor itself Windows initial release.
- Check gallery/templates no protected assets/music, all examples use synthetic metadata/creator resources only.

### 11.3 Evidence format
`docs/BUILD-STATUS.md`: W-ID, feature IDs, current status, commits, commands, actual results, artifacts/digests and unresolved follow-ups. `coverage.json`: every public API/operation/property/family, entry ID/domain/API/module/version, implementation status, tests/exact paths, runtime platform/revision evidence or unavailable reason. `test-report.md`: automated totals, skipped vs failed, environment/versions, reproduction steps, remaining risks. No simulated build logs in product documentation unless explicitly labelled mock data.

---

## 12. Definition of done (release gate)

- [ ] App starts from clean offline Windows install/portable archive, no user-installed SDK dependency.
- [ ] SDK fingerprint, tool versions/receipts/licenses verified; true compiler pipeline works.
- [ ] From scratch, beginner can create graph with event + typed racer filter + setting + write + error handling, validate, build real .nrm, inspect and export. A second unrelated template verifies reusable compiler, not hardcoded one mod.
- [ ] Complete Visual Graph interactions, settings designer, tools designer, resource manager, project storage/autosave/recovery, generated source view, trusted expert helpers, template/node-pack management, manual test workflow.
- [ ] Registry coverage audited against all supplied public headers; intentional gaps and engine dependencies documented. No unsupported or protected functions labelled working.
- [ ] Approved templates tested against SDK semantics; both APIs and revisions handled accurately. Metadata/capability/profile/revision/development/online compatibility based on real declarations, not guesses.
- [ ] NRM builds reproducible where tooling permits; inspection required, failed/cancelled build not current; source/resource exports correct and no ROM/secret/unauthorised content.
- [ ] Automated tests pass, UI/keyboard/high DPI/performance reviewed, no unresolved critical bugs, manual runtime evidence accurately labelled. If no game/ROM, deliver development build with explicit pending runtime qualification, not certified 1.0.
- [ ] Portable distribution, source, sample projects, manual, quick-start, SDK node reference, release notes, test matrix, SHA-256 checksums, known limitations and support path ready.
- [ ] Optional website/app integration does not block release and does not alter existing systems without owner approval.

---

## 13. Build-agent first prompt (copy into a coding agent)

> Implement CMC Lab end to end using the attached SDK 2.1, this specification and visual mockups. Build a standalone Windows desktop app in C# 7.3 / WPF / .NET Framework 4.7.2, with real SDK-compatible .nrm generation, not a frontend demo. Start with W00–W04 and prove a graphical project model can produce a real inspected package via the pinned SDK builder, then implement W05–W15 in order. Use the Mod Library-inspired UI design and stable typed node registry/IR. Never invent SDK capabilities, rely on unsupported raw memory, patch game protection, fake compilation, or claim untested runtime features. Explicitly mark conditional or unavailable operations. Keep the SDK untouched, retain hashes/licenses, use safe staging and build snapshots, and update docs/BUILD-STATUS.md and coverage.json after each increment. Build and test every feature, use the supplied SDK examples as golden references, and create distributable Windows portable releases. Ask only for real missing inputs such as the exact RecompModTool build, DKR-R repository access for approved optional integration, or legitimate in-game test assets. Ship the application, source, templates, full documentation, evidence and clearly labelled limitations. Prioritise real working functionality and robust user experience over screenshots alone.

---

## 14. Sources and assumptions

- The owner-supplied SDK 2.1 zip, its headers, scripts, example projects and Modding Bible were inspected. No CMC Lab implementation, compiler qualification, redistribution review or game runtime testing was performed when writing this plan.
- The live public DKR-R Community Hub / Mod Library at https://positron-portal.com/dkr-r/#library was visually inspected for style; UI palette and heading treatment are approximate adaptations, not extracted site CSS or official branding assets.
- WPF/.NET Framework 4.7.2 and Windows-first are recommended implementation decisions, a portable project model and `.cmclab` format are proposed. Confirm exact target app revision and pinned external tool versions in W00–W01.
- Mockups show illustrative example projects and diagnostic states. No functionality is implied by their controls. In the actual application, every enabled action must be implemented and tested.
- Optional live-link or submission features depend on reviewed engine/website interfaces and owner approval; standalone mod authoring does not require those changes.

**End of specification.**
