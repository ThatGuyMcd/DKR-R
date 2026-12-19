# Online 8 racers: plan for phases D and E

Status: plan, with what was built so far in "What was built". Follows `2026-12-16-online-8-players-study.md` (the study) and
`2026-12-17-render-pass-ram-audit.md` (the audit). Phases B (offline eight-human prototype) and C ("Full detail"
host rule) are implemented in the same worktree; this note is what D and E still need, and why they cannot ship
separately.

## Phase B result (offline prototype), for reference

`--experimental-eight-humans all` on a Fossil Canyon header clone (auto boot, scratch `--config`): `track_setup_racers`
built 8 racers with playerIndex 0..7, all 8 driven by the autopilot, 3 laps, `gRaceFinishTriggered` set, RACE ORDER
with 8 characters and the post-race menu shown. In several runs one racer finished "on lap 2": that is the retail
rule, not a prototype bug. `race_check_finish` ends the race once `numHumanRacers >= 2 && numFinishedRacers >=
gNumRacers - 1` (`decomp/objects.c:6450-6451`) and then marks every unfinished racer finished in last place
(`:6453-6468`), exactly as it does for the last of 2-4 humans today. With 8 humans the race ends when 7 have
crossed the line.

## Why D needs E

The guest has 4 viewports (`gScreenViewports[4]`, layouts 0..3). In an 8-racer session, racers 5..8 have no
viewport at all: today's "My racer fullscreen" (`online_view_rt64.cpp`) only re-maps one of the 4 split viewports
to full screen. So a netplay-8 build without a new presentation path gives half the players no picture. D and E have
to land together, or D has to be limited to 5..8 racers that are spectating their own racer through a native camera
(not acceptable as a product).

## Phase D: what changes

### Guest path (from phase B, moved into the owned payload)

Phase B's hooks are `funcs`-only and keep their state natively. Online, that state is rollback state:

| Phase B state | Online home |
|---|---|
| 8-pad table (`eight_humans/runtime.cpp` `RaceState::pads`) | Inputs already arrive per frame from the rollback input section; only `previous` (for pressed/released) is state. Put `held/previous` for players 5..8 in a reserved guest RAM block inside the 16 MiB checkpoint (`netplay/runtime_state.hpp`), written by the owned input stage (`probe_component.c:69`, `probe_input.c:90`), read by the `input_*` hooks. |
| Camera bank for players 5..8 (`BankedCamera`) | Same reserved block (4 x (2 x 0x44 + 1) bytes). Native memory is not restored by rollback. |
| `g_race.active`, `menu_players` | A word in the same block, set by the `track_setup_racers` hook from the launch descriptor, not from a local switch. |

The hooks then gain `payloads = ["funcs", "owned"]`. The reserved block needs an owner: the extended region below
the mod heap is checkpointed (`kRollbackMemoryBytes = 16 MiB`), so a fixed, documented slice there (registered the
way other owned services are) is the natural place. Characters and vehicles for racers 5..8 come from the native
lobby (study, "Character and vehicle selection"), written into `Settings.racers[8]` before `track_setup_racers`.

### Network layer inventory (counted on 2026-12-18)

- `kMaximumPlayers` is used 131 times; `kSupportedOnlinePlayers`, `RacingPorts`, `kOnlineControllerPorts`,
  `kPlayerCount` 61 times; `> 4` / `0x0F` / `15U` masks 18 times under `netplay/`, `party*`, `online_stability/`.
- Owned engine: `for (p = 0; p < 4; ...)` in `probe_component.c:69`, `probe_input.c:90`, `probe_native.c:1470`,
  `1482`, `probe_pak_retail.c:24`, `probe_driver.cpp:698`, `712`, `3026`, `probe_input.cpp:98`; the roster guard
  `count < 1 || count > 4` at `probe_driver.cpp:147`; `owner_mask` is already a word.
- Wire layouts with 4 fixed rows (need versioned encodings): owner-input packet (`experimental_owner_inputs.hpp`,
  53-byte header with 4 receipts), epoch codec (`experimental_epoch.cpp:47`), `LobbyStatePayload::players`
  (`netplay_protocol.hpp:391`), party codec and handover (`party_codec.cpp`, `session_links/handover_service.inl`),
  peer relay rows (`peer_relay/core.cpp:626`), scoreboard rows (`scoreboard_wire.inl:4`), `MaximumMembers` 12 -> 16.
- `kProtocolVersion` 52 -> 53 with a changelog line ("v53 carries up to eight racers; older peers cannot parse
  the widened rows").
- Lobby UI: player options `{"2","3","4"}` (`online_stability/host_settings_ui.inl:37`, `runtime_online_ui.inl`),
  clamp in `lobby_context.inl:120`, `plan_host_settings` (`maximum_players > 4`).
- Official grid parser: `online_directory.cpp:206` rejects more than 4 players; `:149` rejects `racers > 4`.

### Server-side (outside this repo)

- Directory/website: allow `racers` 5..8 for player-hosted rooms (today `online_directory.cpp:149` mirrors a 4
  limit).
- Official lobbies: the coordinator's grid size, ready state and placement must accept 8 seats; the neutral-input
  vote for a departed racer must cover seats 5..8. Any change to what official rooms simulate goes through
  `OfficialRollbackVersion` (see TODO(identity) in the phase report).

## Phase E: fullscreen-only presentation for 5..8 racers

Goal: each peer draws only its own racer's camera, full screen, while every peer's guest state stays identical.
The audit lists what the render pass writes that simulation reads. The design below is a "canonical render
shim" that reproduces those writes without depending on which camera a peer draws.

### Rule: a fixed canonical camera set

The guest renders (for simulation purposes) a fixed, peer-independent list of cameras: the first
`min(4, racers)` player cameras in port order, exactly like today's split screen. For 5..8 racers this is still
4 cameras (ports 0..3); it does not grow with the racer count. Every peer runs this canonical pass; no peer's
display depends on it.

### Shim, per frame, in retail order (`render_scene`, `decomp/tracks.c:285`)

1. Camera-independent phases exactly as the owned water-component tick already runs them
   (`probe_component.c:102-152`): `waves_update`, `shadow_update`, colour cycles, pulsing light, `update_fog`,
   `scroll_particle_textures`, `track_tex_anim` (its RNG draw included), `gShadowHeapFlip` toggle.
2. For each canonical camera, in order:
   - `set_active_camera(i)`, `get_first_active_object` (partition swap), then
     **`sort_objects_by_dist` against that canonical camera**. This is the key point: `gObjPtrList` order decides
     `obj_update` order (`decomp/objects.c:2862-2888`), the 20-entry `gCollisionObjects` cap
     (`objects.c:4582-4642`) and every per-object RNG draw. The sort must use the canonical camera and the
     canonical number of passes (the `HEADER_FLAGS_UNK_0080` branch adds -16000 per pass, `objects.c:4538`), never
     the camera a peer displays.
   - the visibility filter of `render_level_geometry_and_objects` (`tracks.c:1771-1851`) to choose which racers get
     `unk201 = 30` and which objects refresh `modelIndex` / `curVertData` / `obj_animate` and draw their texture
     blink RNG; the car-bob and tumble float round trips for the same racers.
   - `hud_render_player`'s state side for that camera's racer: `gHudRaceStart` (gates the countdown,
     `objects.c:2832`) and the race-start / wrong-way RNG draws.
3. Leave `gActiveCameraID` on the last canonical camera (read by `obj_loop_weather`).

Steps 2-3 are the same CPU walk as today minus GBI emission; the cheapest correct implementation is to keep
running retail `render_scene` with the canonical camera set but point the display-list cursors at a scratch heap
that is reset every tick (the owned engine already resets `gCurrDisplayList` per tick, `probe_component.c:53-61`).
That keeps all side effects bit-identical to today's 4-viewport race and costs no new guest hooks.

### Local presentation pass

After the canonical tick, each peer renders its own racer's camera:

- Snapshot the audit's group A and D rows that a render pass touches (object list order and partition,
  `distanceToCamera`, `unk201`, `modelIndex`, `curVertData` and model-instance animation state, racer
  `trans`, shading, opacity, RNG seed, HUD timers, camera globals), run retail `render_scene` with one viewport
  bound to the local racer's banked camera, submit that display list, then restore the snapshot. Nothing it wrote
  survives into the next simulation tick, and replayed ticks never run it.
- Racers 5..8 use their banked camera (phase B bank, moved into checkpointed RAM in phase D) by swapping it into
  slot 0 for the local pass, the same trick phase B uses during `update_player_racer`.
- Viewport: the local pass uses the 1P layout (full screen, 1P LOD table, skydome, weather), so with the
  "Full detail" rule a 5..8-racer session looks like single player. Without the rule, keep the 4P layout values so
  the picture matches what the simulation assumed.

Cost: one canonical pass (no GBI, scratch heap) plus one presentation pass per rendered frame; replayed frames
pay only the canonical pass. For 2-4 racers this is also the "skip display lists on replayed frames" optimisation
from the study.

### Audio

The audit shows the owned engine's audio CPU and DSP state are checkpointed and gate HUD RNG draws, so the
listener set (`audio_spatial.c:181-183`) cannot become local inside the guest. A local listener for racers 5..8
must re-spatialise the confirmed audio event stream natively.

## What was built (2026-12-18)

### Step 1: checkpointed block and owned hooks (done)

- `runtime-recomp/tests/replay_probe/probe_eight.{h,cpp}`: the owned variants of the phase B hooks. Their state is
  in a 1 KiB block at guest `0x80F50000`, inside the checkpointed 16 MiB image, just below the owned engine's
  private Controller Pak names at `0x80F60000`. Layout is in `probe_eight.h`.
- `guest-hooks/hooks.toml`: `owned-eight-*` hooks (`payloads = ["owned"]`) call
  `dkr_experimental_v{revision}_eight_*`, the per-revision names, so both linked owned engines stay separate.
- `probe_driver.cpp`: a normal boot with more than 4 racers constructs the block (it must be all zero, or the
  world is refused) and every restore validates it. A 2-4 racer world never constructs or writes the block, so its
  guest RAM is byte-identical to builds without the feature. Every hook returns at once in that case.
- Verified: 2-peer self-test, 89/89 state hashes identical; 4-peer, 97/97 identical; the offline phase B race still
  builds 8 humans and finishes.
- Self-test runs are not reproducible run to run (inputs follow wall-clock timing), so "same hash as the previous
  build" cannot be shown by comparing two self-test runs; that needs a recorded-input replay harness.

### Step 2: measured, blocked on a contract decision

`owned-render-profile` (`hooks.toml`) times retail `render_scene` in every owned tick (`[rollback][timing]
stage=render-pass`, `DKR_ROLLBACK_PROFILE=1`). Self-tests on this machine (all peers on one CPU):

| Peers | guest-tick mean | render-pass mean | render share | ticks / confirmed frames |
|---|---|---|---|---|
| 2 | 3.46 ms | 2.32 ms | 67% | 2578 / 1519 |
| 4 | 7.68 ms | 5.79 ms | 75% | 2873 / 1832 |

Roughly 40% of owned ticks are speculative or replayed (the tick count also includes pre-race menu ticks, so this is an upper bound), and the render pass is two thirds or more of each tick. Not
emitting display lists on replayed frames is worth a lot.

It cannot be bit-identical to today, though. The rollback checkpoint and the cross-peer state hash cover the
whole 16 MiB image (`experimental_checkpoint_hash.cpp`), and that includes the guest display-list, vertex and
matrix heaps. A replayed frame that skips emission leaves different bytes in those heaps than a peer that did
not replay the frame. Retail never clears the unused tail of a heap, so the difference can persist until a longer
list overwrites it. Any skipping therefore needs one of:

1. Declare the display-list, vertex, triangle and matrix heaps presentation-only, and exclude them from the
   state hash. Their contents are never read by simulation (audit, group D). This changes the hash contract, so old
   and new peers disagree on hashes: it is a TODO(identity) change.
2. Keep the hash, but have the shim reproduce the exact bytes. That means running the emission, so nothing is
   saved.

Option 1 is the only way to get the speed-up. Only one owner approved it, on 2026-12-18. It was then parked: it is
not implemented, and the identity change below does not cover it.

A further finding for that work: the display-list cursors and the render pointer globals (`gCurrDisplayList`,
`gGameCurrMatrix`, `gGameCurrVertexList`, `gGameCurrTriList`, `gTrackDL` and similar) live outside the heaps and
hold end-of-list pointers when a tick ends. A replayed tick that skips emission leaves different values there than
a peer that ran the same frame forward, and those values are part of every checkpoint. Excluding only the heap
ranges is not enough: these pointer globals must also be normalised or excluded, or the skip must still advance
every cursor by the bytes it would have written. The scramble test (random bytes in excluded ranges on each peer)
is the check that the simulation never reads any of them.

### Step 3: local presentation pass (done)

`probe_eight.cpp` (`render_begin`/`render_end` on the `owned-render-profile` hook) and the presentation wiring:

1. On ticks that advance the newest frame (`online_presentation::presentation_tick`, set in
   `experimental_rollback.cpp`; replays never pay), with the "My racer" layout and a normal race in split
   screen, the canonical `render_scene` runs first and its results stand.
2. Guest RAM (the retail 8 MiB) and every native the render pass touches (draw observations and scopes in
   `probe_native.c`/`probe_presentation.c`, the checkpointed native state, the object-effect count, the audio
   queue guards) go back to the render entry.
3. The local racer's camera, cutscene camera, zoom, port, fog, per-player HUD and playerIndex are swapped into
   slot 0, `gScenePlayerViewports` is set to one viewport, and `render_scene` runs again from a zeroed game-thread
   stack (step 3b below lists every variable and the HUD rebuild).
4. That RAM image is kept, and RAM and natives return to the canonical end. The tick continues byte for byte as
   without the pass.
5. The presented frame is the local image plus every byte the rest of the tick wrote (diff against the canonical
   end), with the unused tail of the local list filled with G_SPNOOP and the split-screen divider's fill
   rectangles dropped. Its observations are the local pass's plus the rest of the tick's. (Step 3b: the local
   output now goes to the other frame slot's heaps, called from the presented list.)

Bugs found while building it:
- A copied `recomp_context` keeps `f_odd` pointing into the original context, so the nested render wrote odd
  float registers of the interrupted tick. That caused NaN assertions in `func_80026430` (exit code 3, or a hidden
  assertion dialog that froze the peer) and a real desync at frame 180 (exit code 5). Fixed by repointing `f_odd`.
- A black stripe across the middle of the screen: the rest of the tick still draws the 2P divider
  (`divider_draw`) into the presented list. Fixed by dropping the G_FILLRECT commands between the
  `DKR_OWNED_ONLINE_DIVIDER_BEGIN/END` observations.
- Zeroing 16 KiB below sp overran the 8 KiB game-thread stack into globals (invalid-guest-address); the zeroing is
  now bounded to `gThread3Stack`.

Verified: 2 peers, 77/77 state hashes identical with each peer drawing its own racer full screen (98/98 with the
split screen); 4 peers, 68/68 identical. Screenshots in `build/st3-2p-shots` and `build/st3-4p-shots` show each peer
full screen on its own racer, with no divider stripe in a 2-second burst during the race.

First cost: render-pass mean 12.8 ms with the local pass against 2.7 ms without it (2 peers on one machine), mostly
four 8 MiB copies per presented tick plus the second render.

### Step 3b: HUD, detail and cost fixes (done)

HUD. The local view now draws the HUD a 1P race draws for that racer:
- Existing re-anchoring code was checked first. `online_view_rt64.cpp` focus mode moves split-screen HUD widgets by
  the `ONLINE_HUD_WIDGET` deltas (`hud_layout_policy.hpp`, `hud_reference_layout.hpp`), and only when the frame is a
  split layout with every view marked (`plan.eligible`). The local pass draws one full-screen viewport, so that plan
  never applies, and it could only move widgets, not change their sprites or sizes. The resolution and aspect handling
  in `runtime_hud_layout.cpp` still applies to the local frame unchanged, because it sees an ordinary 1P frame.
- So the HUD is rebuilt guest-side from the game's own tables (`hud_as_single_player`): the local player's
  `gPlayerHud` entry goes to slot 0; each preset element is moved back by exactly the 2P/4P preset offset that
  `hud_init_element` applied (texture vs non-texture rules, left/right and top/bottom), keeping its animation offset;
  the multiplayer sprite swaps (small numbers, separator, `HUD_ASSET_4`, `HUD_ASSET_18`) and the 0.75/0.6 scale
  factors are undone, and 3-4P small LAP/GO/WRONG WAY/FINISH sprites get their 1P sprite and scale back.
  `gHUDNumPlayers` = 1P and `gNumActivePlayers` = 1 (cached by `hud_init`; it picks the big race-timer font and the 1P
  banana/lap layout). GO/READY that retail had already hidden (x <= -200) stay hidden.
- The shared HUD (minimap, race-wide text) is drawn by `hud_render_general` inside the local pass, so it is the 1P
  version (minimap bottom right); the rest of the tick's multiplayer copy is cut from the presented list using the
  `dkr_probe_hud_general_range` observation.

Detail. Variables the local pass changes before its render, all inside the snapshot window (RAM returns to the
canonical end byte for byte, checked by the state hashes below):
- `gCameras` slot 0 <-> port, cutscene slot 4 <-> 4+port, `gCameraZoomLevels` [0] <-> [port];
- `gRacersByPort` [0] <-> [port], and the two racers' `playerIndex` (local = 0, player 1 = port);
- `gFogData` [0] <-> [port]; `gPlayerHud` [0] <-> [port] plus the HUD element edits above; `gHUDNumPlayers`,
  `gNumActivePlayers`;
- `gScenePlayerViewports` = 0, so `render_scene` takes its own 1P paths: 1P racer LOD table, no draw-distance
  halving, skydome, weather, lens flare;
- the game-thread stack below sp is zeroed (bounded to `gThread3Stack`);
- the four render cursors point at the other frame slot's heaps.
Natives touched by the render (draw observations, scopes, checkpointed native state, audio guards) are saved and
restored around it.

Room for the local output: the pass draws into the display-list, matrix, vertex and triangle heaps of the other frame
slot (`gDisplayLists[1 - gSPTaskNum & 1]` and friends). That slot holds the previous frame, already presented, so the
pass can fill a whole retail heap; RAM returns to the canonical end afterwards. The presented list calls the local
list (`gSPDisplayList`) where the canonical world began and no-ops the canonical world. The scissor-view fallback
remains only for a missing heap pointer; it never happened in any run (`skipped=0` on every peer).

What still differs from offline 1P on the same track with Full detail off (side-by-side image in
`build/evidence-8p/step3b/side-by-side-ancient-lake.png`): scenery objects flagged NO_MULTIPLAYER (palm trees,
plants) are freed at level load in every multiplayer race, and the chase camera uses the multiplayer distance and
height. Both are simulation state; step 3c moves them under the Full detail rule. Particles follow the canonical
player count.

Cost. The snapshots now use `TrackedRam` (Windows write watch): `mirror` copies only pages written since the last
copy, `rewind` writes back only pages written since the snapshot, and the presented image is rebuilt from the pages
the local pass and the rest of the tick changed. Render-pass stage (`DKR_ROLLBACK_PROFILE=1`, all render passes of the
run, one machine):

| run | before mean / p95 | after mean / p95 |
| --- | --- | --- |
| 2 peers, My racer | 12.8 ms / 33 ms | 3.1-3.2 ms / 5.5 ms |
| 2 peers, My racer, Full detail | | 3.2 ms / 5.5-6 ms |
| 4 peers, My racer | 20.9 ms / 50 ms | 5.3-5.9 ms / 10 ms |
| 4 peers, My racer, Full detail | | 5.7-6.4 ms / 11-12 ms |
| 2 peers, split screen (baseline) | 2.7 ms | |

The stage mean covers every render pass of the run, replays included. Per presented pass (2 peers): canonical render
about 1.8 ms, local render about 1.9 ms, all snapshot/restore/compose work about 0.8 ms together. 4 peers: canonical
3.8-4.2, local 2.4-2.6, copies about 1.4. The remaining cost is the second render itself.

Verified (identical state hashes on every peer, `DKR_OWNED_CHECK_VERIFY=1`, final build): 2 peers 94/94, Full detail
89/89; 4 peers 103/103, Full detail 98/98. Screenshots of every peer in a 4-peer run, the 2-peer runs and timing logs:
`build/evidence-8p/step3b`.

Step 4 is described below.

### Step 3c: Full detail covers objects and the chase camera (done)

The user decided the "Full detail" host rule also gives every peer the 1P object set and the 1P chase camera. Both
change simulation, identically on every peer, only while the rule is on:
- Objects: `dkr_probe_full_detail_hook` handles `dkr_keep_local_multiplayer_scenery` (track_setup_racers'
  NO_MULTIPLAYER pruning, objects.c:1384) by clearing the flag for every object in track and boss races. The
  NO_TIME_TRIAL gate is unchanged. On Ancient Lake that keeps 23 objects: 22 scenery (palm trees, plants) and the
  dinosaur (`BHV_DINO_WHALE`). The earlier filter (sprites with behaviour 0) kept none of them.
- Camera: hooks `owned-full-detail-camera-{car,hovercraft,plane,loop}` call `dkr_probe_full_detail_camera` right
  after each chase camera's `cam_get_viewport_layout()` and return the 1P layout when the rule is on. Those functions
  use the value only to pick distance, height and angle.
- Limits (diagnostics `[rollback][world-load]`, sampled at every render entry): in-race object count about 212-218
  with the rule on against 160-168 off (4 and 2 peers); the run-wide peak, 336 of 512 slots, is the same with the rule
  on and off, so it comes from outside the race. Main pool: peak 867 of 1600 slots, at least 4.27 MB free, largest
  free block 4.06 MB. No allocation failure (`owned-allocation-failure-report` on `mempool_slot_find`) and no
  `[memory][safety]` report in any run.
- Verified, My racer on: 2 peers rule on 94/94, off 89/89; 4 peers rule on 103/103, off 98/98 identical state
  hashes. Side-by-side against offline 1P: `build/evidence-8p/step3b/side-by-side-ancient-lake-fd2.png` (racer size,
  camera framing and palm trees now match); 4-peer screenshots in `build/evidence-8p/step3c`.

### Step 4: 5 to 8 online racers (stages 1 and 2 done)

Limits. `kMaximumPlayers` and `kSupportedOnlinePlayers` are 8; `supported_players(mode)` keeps every mode except
Experimental rollback at 4. The default lobby size stays 4. `RacingPorts` 8, party members 16 (8 racers, 8 watchers).
The lobby lists, ready count, countdown and launch count up to 8. The directory parser accepts 8; the server does not
offer it yet. `kProtocolVersion` is 53. Also versioned: owner inputs (5), admission (5), network prefix (2), party
codec (4), session links (3), input-delay reports (2).

Owned engine. The guest keeps four controller ports (`owner_mask` is at most 15); `racer_mask_` covers all racers for
input dependencies. Inputs of racers 5 to 8 go into the checkpointed block before each tick (`dkr_probe_eight_pads`),
including the previous frame for button edges. `track_setup_racers` sets up 8 humans; characters the menu did not ask
for are made distinct. The block counts admitted races.

View. With 5 or more racers the local pass always runs (no split screen). Racers 5 to 8 have banked cameras in the
block, which the pass copies and never writes: the block is above the 8 MiB the pass snapshots. Their HUD animation
state lives outside the guest, presentation only, and restarts with each race.

Rumble, fog zones and custom vehicles of racers 5 to 8 (`tests/replay_probe/probe_extras.cpp`,
`eight_humans/race_extras.hpp`, hooks `owned-eight-rumble-*`, `owned-eight-fog-*`, `owned-eight-vehicle-picker`;
written 2026-12-19, not run yet). Retail keeps rumble and fog in arrays of four, so the block has rows for racers 5 to
8 that follow the same rules inside the guest tick. The own view shows its racer's fog row. Motor commands join the
confirmed journal with channels 4 to 7. The custom-vehicle picker (`vehicle_world.cpp`, checkpoint schema 6) asks
everyone who races; its input for racers 5 to 8 comes from the block. No network message changes: choices are made from
the players' inputs, and the car files were already transferred to every member.

Fixed on the way: the race timer's last digit stayed 0 online for racers 1 to 4. Retail advances it each time the
timer is drawn; the multiplayer pass never draws the timer and the local pass is undone, so it never advanced. The
pass now carries the digit. This was our bug (step 3), not retail or netplay behaviour.

### Step 4, stage 3: character select for eight (done)

Files: `netplay/eight_racer_block.h` (block layout), `tests/replay_probe/probe_select.cpp`, `probe_signs.cpp`,
`eight_humans/number_signs.hpp`, hooks `owned-eight-select-*`. The retail screen stays. Its arrays hold four players, so
the checkpointed block holds eight-wide copies, and players 1 to 4 are mirrored back.

- Signs 5 to 8 are guest textures in the block: the pixels once, and a header with load commands for each sign size. They
  do not depend on the format of the model's own signs. The importer (`validate_stage`) only admits characters whose
  four signs match retail in id, size, format and pixels. The 24 prepared on the test PC all do; 7 of them store the
  signs with two frames. The 16 rows that map models to players now drop the one unused longest, because browsing more
  characters than that could leave players 5 to 8 with 1 to 4 (found by reading the code, not seen in game).
- Cursors may share a character until someone confirms it: a fresh save has exactly eight characters, so nobody could
  move otherwise. A confirmed character is refused with the horn. Retail is stricter (a cursor cannot even enter an
  occupied character), so with 2 to 4 players two racers never confirm the same one either. The Double Vision code
  lifts the rule in both cases.
- "N OF 8 CONFIRMED" shows until everyone has confirmed. Nobody is timed out: as with 2 to 4 players, the screen waits,
  and B only takes a confirmation back.
- A racer who drops out: after 10 seconds without traffic the host ends the match and everyone returns to the lobby.
- Modded characters work for players 5 to 8 (character menu, stage signs, roster, checkpoint schema 3).

## Identity edit (applied)

Approved by both owners on 2026-12-18, as reported by leite-matheus, and applied on top of the v1.0.20 preparation:

- `DKR_LEGACY_OWNED_BUILD_ID_V77` / `_V80` are `sha256("<previous value>|full-detail-v2|eight-racers-v1")`. The values
  and what each suffix covers are in `docs/contracts/ONLINE_IDENTITY.md`. The engine salts did not change.
- `kProtocolVersion` is 53.
- `OfficialRollbackVersion` stays 1. Whether official rooms carry Full detail or 8 racers is not settled.

What the suffixes stand for:
- `full-detail-v2`: the host rule "Full detail" (Rules::full_detail, rule flag bit 16, launch policy bit) and
  everything it changes in simulation when on: 1P racer LOD (except the time-trial ghost), no 4-viewport halving of
  object draw distance, the 1P object set (no object freed for the NO_MULTIPLAYER header flag in track and boss
  races), and the 1P chase-camera distance, height and angle for every port (`update_camera_car`, `_hovercraft`,
  `_plane`, `_loop`). With the rule off, simulation is as before.
- `eight-racers-v1` (step 4): 5..8 racers, widened wire layouts, protocol v53.

TODO(identity): step 2, if it is ever built, needs its own suffix and both owners' approval
(`presentation-heaps-unhashed-v1`: display-list, matrix, vertex and triangle heaps of both frame slots and the render
cursor globals left out of the state hash, no display lists from replayed ticks).

A build with another protocol is refused with a reason on both sides. The host answers a join in the joiner's protocol
version, and a client recognises a refusal sent in another version (`foreign_join_answer`). Before this, each side
dropped the other's datagrams unread and the joiner timed out after 20 seconds.

## Order of work

1. Reserved checkpointed block + owned-payload variants of the phase B hooks (still 4 racers): proves the state
   moves into rollback without changing 2-4 player behaviour.
2. Canonical shim with scratch display lists for replayed frames (2-4 racers): measurable rollback speed-up,
   no wire change.
3. Local presentation pass with snapshot/restore (2-4 racers, replaces the 0x0 scissor trick).
4. Widen wire layouts, protocol v53, lobby UI and directory limits; racers 5..8 use the banked cameras.
