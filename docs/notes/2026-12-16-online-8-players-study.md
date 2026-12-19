# Study: 8 online racers, one fullscreen view per player, maximum LOD

Status: study only. No code was changed. Branch `study/online-8-players`, from `main` at `aa1377d`.

Goals:

1. Up to 8 simultaneous online racers, one per machine.
2. Each player sees only their own racer, fullscreen.
3. Multiplayer uses the highest detail instead of the N64's reduced multiplayer detail.
4. Other improvements found while studying the code.

Paths below are relative to the repository root. `decomp/` means `extern/dkr-decomp/src/`; the v80 copy has the same
logic at the lines checked.

## The constraint behind everything: rollback runs the whole game on every machine

Online play uses rollback. Every peer runs the complete retail simulation and checkpoints guest RAM. Peers must
produce identical guest state frame by frame. So any change to what the guest computes must be identical on every
peer. That makes it a session rule, frozen in the session identity, like Magic Codes. A private per-player setting
is not possible for anything the guest computes.

In DKR the render pass runs inside the guest tick and writes checkpointed RAM. Examples:

- Racer LOD selection writes `modelIndex`, `lightFlags` and `texOffset` (`decomp/objects.c:3846-3873`).
- The draw-distance check writes `obj->opacity` (`decomp/tracks.c:2353-2379`).
- Weather and shadows update inside render (`decomp/tracks.c:311`, `392-394`).
- Wave setup seeds the RNG (`decomp/waves.c:296-301`), and waves drive buoyancy (`decomp/racer.c:4383-4392`).
- `rand_range` is called only for humans when there is a single viewport (`decomp/racer.c:4971-4973`).

So "what is drawn" and "what is simulated" are not separated. This one fact decides most of what follows.

## 1. Maximum LOD in multiplayer

### What the original game lowers

| Reduction | When | Where |
|---|---|---|
| Objects flagged `NO_MULTIPLAYER` are freed at load (tree tops, decoration and some interactive actors) | 2+ players | `decomp/objects.c:1377-1388` |
| Object draw distance halved | 4P layout | `decomp/tracks.c:2331-2333` |
| Racer model LOD from a per-layout table, lower for other players' racers | always | `decomp/objects.c:3781-3846` |
| Fast shading instead of "fancy" shading | 2+ players | `decomp/objects.c:3462-3471` |
| Skydome replaced by a gradient | 2+ players | `decomp/tracks.c:374-387` |
| Weather (rain, lens flare) off | 2+ players | `decomp/tracks.c:391-394`, `decomp/weather.c:657,863,884` |
| Procedural waves off | 3-4 players | `decomp/tracks.c:218-225` |
| Particle emitters (spray, drift, dust, boost) thinned | by viewport count | `decomp/racer.c:1608,2155-2195,4955-4982,5155-5216,...` |
| Sound voice limit 8/12/16 | 1P/2P/3-4P | `decomp/game.c:370-376` |
| Collected bananas vanish without animation | 3-4P | `decomp/object_functions.c:4488` |

Track segments are not reduced by player count. BSP traversal does not read the layout.

### What DKR-R already has

- **Offline and local split-screen:** `runtime_enhancements.cpp` hooks:
  - maximum racer LOD (`:387`)
  - draw distance, which undoes the 4P halving (`:444`)
  - keep multiplayer scenery (`:464`)
  - water detail (`:487`)
  - extended frustum (`:585`)
- **Online:** all of those hooks are no-ops. `dkr_apply_maximum_racer_detail` returns early when an online view is
  active (`runtime_enhancements.cpp:392`). The replay engine applies `canonical_identity_hook` to every enhancement
  (`runtime-recomp/tests/replay_probe/probe_native.c:1023-1064`).
- **Online render-only substitutes:**
  - `LocalModelRT64Pass` redraws racers at their highest resident LOD from a read-only RAM copy
    (`local_model_rt64.cpp:221-519`).
  - The local scenery cache redraws freed billboard scenery (`netplay/local_scenery.cpp`, `local_scenery_rt64.cpp`).
  - `docs/GRAPHICS.md:77-82` says the broader online high-LOD work "was rolled back after graphics and performance
    regressions".

### Recommendation: a host rule, "Full detail", not a private setting

The offline hooks were blocked online because each peer could choose differently. If the host chooses once, and the
choice is part of the frozen session identity, every peer runs the same hooked guest. Then the hooks are
deterministic again. The checks already treat gameplay rules and Magic Codes the same way.

- **Restores:** scenery, full draw distance, top racer LOD, skydome, waves in 3-4P, weather and particles. All of
  them, not only the parts that can be drawn outside the guest.
- **Changes gameplay slightly:** waves in 3-4P change buoyancy, and restored interactive scenery has hitboxes. Every
  peer gets the same change, so this is a rule choice, not a desync. Offer it as "Original multiplayer" vs
  "Full detail".
- **Cost:**
  - Replay work per rolled-back frame grows, because the guest builds richer display lists.
  - It needs a protocol bump and a deliberate `legacy_identity.hpp` edit. Per `AGENTS.md`, both owners approve that
    edit, and it ends cross-play with older builds.
  - The canonical replay engine would need a hooked variant of `probe_native.c` instead of the unhooked baseline.
- **Does not need 8 players.** It can ship first for the current 2-4 player online mode.

## 2. One fullscreen view per player

"My racer fullscreen" already exists for 2-4 racers (`docs/ONLINE_MULTIPLAYER.md:267-278`). How it works:

- The guest still builds every split-screen viewport, with all the multiplayer reductions.
- The RT64 pass hides the other viewports with a 0x0 scissor and rewrites the owner's viewport to full 320x240
  (`online_view_rt64.cpp:34-64`, `258-267`).
- Gate: `online_stability/battle_view.hpp:27-73`:
  - 2-4 players only
  - race types normal, Horseshoe Gulch, battle, bananas and eggs
  - no menus, hubs or cutscenes
  - otherwise the original split view

Limits:

- **It shows a 4P image in fullscreen.** With 4 racers you get the 4P LOD table, half draw range, gradient sky and no
  waves. Fullscreen alone does not raise detail; it needs the "Full detail" rule above.
- **It does not save work.** Hidden viewports are still built, decoded and clipped. With 4 players every machine
  builds 4 scenes per frame, and rebuilds them during rollback replay.
- **It does not scale to 8.** The guest supports at most 4 viewports: `gScreenViewports[4]` (`decomp/camera.c:31`)
  and layouts 0..3 (`decomp/camera.c:362-387`). An 8-way split is unplayable anyway, so with 8 players fullscreen is
  the only view.

## 3. Eight online racers

### Network layer: mostly mechanical

- Constants:
  - `kMaximumPlayers = 4` and `kSupportedOnlinePlayers = 4` (`netplay/netplay_types.hpp:50-52`)
  - `RacingPorts = 4` (`party.hpp:11`)
  - `maximum_players = 4` (`rollback_policy.hpp:8`)
  - `kOnlineControllerPorts = 4` (`online_roster_policy.hpp:9`)
  - `kPlayerCount = 4` (`controller_assignment_policy.hpp:11`, `runtime_input.hpp:14`)
- Many `> 4` checks and `0x0F`/`15` masks: `online_input_broker.cpp:29`, `experimental_rollback.hpp:75,241`,
  `netplay_timeline.cpp:52,76`, `experimental_pak.cpp:114`. The masks are already `uint8_t`, so 8 bits fit.
- Lobby UI options `{"2","3","4"}` (`online_stability/host_settings_ui.inl:37`, `runtime_online_ui.inl:1987`), and
  the clamp in `lobby_context.inl:120`.
- Wire layouts sized for 4. These need new encodings and a protocol bump (`kProtocolVersion = 52`):
  - owner-input packet: 53-byte header with 4 receipts (`experimental_owner_inputs.hpp:16-87`)
  - epoch codec (`experimental_epoch.cpp:47`)
  - `LobbyStatePayload::players` (`netplay_protocol.hpp:391`)
  - party codec and handover (`party_codec.cpp`, `session_links/handover_service.inl:87`)
  - peer relay slot rows (`peer_relay/core.cpp:626`)
- The directory rejects `racers > 4` on the client side (`online_directory.cpp:149`). The website/server limit lives
  outside this repo.
- **Party layer:** 12 members already work (4 racers + 8 spectators), so transport and relay plumbing beyond 4
  peers exists. 8 racers + 8 spectators means `MaximumMembers` 16 and scoreboard rows 16 (`scoreboard_wire.inl:4`).
- **Topology:** the racer topology is a star. The host relays final inputs (`experimental_owner_inputs.cpp:157-166`).
  Inputs are 7 bytes, so bandwidth is trivial. The real cost is latency: each client waits for the host to receive
  and forward 7 other inputs, so the worst link sets everyone's prediction.
- **Rollback state:** the snapshot is a full guest RAM image (16 MiB, `netplay/runtime_state.hpp:17`). It does not
  grow with player count. What grows is how often prediction is wrong: 7 remote inputs instead of 3 means more
  rollbacks.

### Guest game: the real work

The race already holds 8 racer objects:

- `gNumRacers = 8` in 1P (`decomp/objects.c:1149`).
- `Settings.racers[8]` (`include/structs.h:370`).
- Racer lists are allocated with 10 entries (`decomp/objects.c:727-729`).

What is limited to 4 is the **human** player:

| Limit | Where | Fix direction |
|---|---|---|
| `playerIndex` 0..3, otherwise AI (-1) | `decomp/racer.c:4035-4043`; spawn writes 4 for non-humans (`decomp/objects.c:1252`) | hook `obj_init_racer` and `track_setup_racers` (already hooked, `guest-hooks/hooks.toml:545`) |
| 3+ players set `gNumRacers = numPlayers` | `decomp/objects.c:1164-1165` | same hook, with 8 humans |
| Controller arrays `[MAXCONTROLLERS=4]` | `decomp/joypad.c:14-19` | all 56 game callers go through 5 functions (`input_held/pressed/released/clamp_stick_x/y`, `decomp/joypad.c:180-215`); hook them to read an 8-pad table that is part of the rollback input section |
| Player cameras 0..3; `set_active_camera(4..7)` falls back to camera 0, which would overwrite player 1's camera every frame | `decomp/camera.c:394-400`; `gCameras[8]` where 4..7 are cutscene copies (`decomp/camera.c:325-339`) | `gCameras` is only touched inside `camera.c` (72 references), so a relocated 8+4 camera bank behind hooked camera functions is contained |
| HUD `gPlayerHud[4]`, fog `gFogData[4]`, menu arrays `[4]` | `decomp/game_ui.c:256`, `decomp/tracks.c:159`, `decomp/menu.c:296-408` | HUD: draw only the local player's HUD natively, or relocate; fog: relocate |
| Audio listeners = first `numCameras` racers | `decomp/audio_spatial.c:181-183` | see "Audio" below |
| Race-end rule counts humans | `decomp/objects.c:6178-6194` | hook or verify with 8 |
| Known bug: `1 - player` when "started by player two" | `decomp/racer.c:4036-4039` | must stay off online |

Rejected shortcut: keep the 4 extra racers as AI and feed them network input. Mechanically possible: hook
`racer_AI_pathing_inputs`. But AI racers keep AI-only physics branches, rubber-banding (`decomp/racer.c:219-420`),
different item, zipper and door handling, and the MP animation behaviour (`decomp/objects.c:1293-1303`). They would
not drive like humans. A real 8-human race needs `playerIndex` 0..7.

### The render problem with 8 humans

All peers must run the same guest, and the guest's render pass writes simulation state. So a peer cannot simply
render only its own camera inside the guest. There are three options:

| Option | Idea | Verdict |
|---|---|---|
| A. 8 guest viewports | Extend layouts to 8, each peer shows its own view (like today's fullscreen) | Correct, but every machine builds 8 scenes per frame, plus replays. The display-list budget (`decomp/thread3_main.c:85-88`, 1369) and `gScreenViewports` would need relocating. Heaviest per frame. |
| B. 1 canonical guest viewport + native view | Guest renders one fixed camera (identical on all peers); each peer draws its own racer's camera natively from a RAM copy | Needs a native renderer for the whole track, not only racers. `LocalModelRT64Pass` covers racers only. Very large. |
| **C. Split render side effects from simulation** | Find every RAM write the guest's render pass makes that feeds the simulation (the list above), and make them view-independent: computed once per frame from a canonical rule, not from the active camera. Then the guest can render only the local player's camera, and replay frames can skip rendering entirely. | **Recommended.** This is research work: it needs a determinism audit. It also makes rollback cheaper for 2-4 players today, because replayed frames would not need display lists at all. |

Option C is the key architectural change. Fullscreen per player then becomes the natural result, not a 0x0-scissor
trick.

### Audio

With fullscreen views, each peer should hear the world from its own racer. Today the listener set is the first
`numCameras` racers, and background engine sounds turn off above 2 cameras (`decomp/audio_vehicle.c:919-921`).
Whether audio state is part of the checkpoint (it is a section of the owned snapshot) decides whether a local
listener can be a presentation choice. This needs checking.

### Character and vehicle selection

The guest's character select is 4-wide: `gCharselectStatus[4]`, `gPlayerSelectVehicle[4]` (`decomp/menu.c`). Proposal:
choose character and vehicle in the native lobby, then write them into `Settings.racers[8]`, which already has 8
entries, before `track_setup_racers`. This avoids widening the guest menus.

## Suggested phases

1. **"Full detail" host rule for 2-4 players.** Identity bump, owner approval, hooked replay engine.
   - Measure replay cost on the lowest supported target (Steam Deck, Android).
   - Smallest step; it answers the LOD request by itself.
2. **Determinism audit of the render pass (option C).** List every guest RAM write under `render_scene` and racer
   LOD selection, and classify each as presentation or simulation. Output: a map like the table in section 1.
   - Prototype "skip display lists on replayed frames" for 2-4 players. It should cut rollback cost.
3. **Offline 8-human prototype on one machine.** No netplay. Scripted inputs for 7 racers:
   - Validate the `obj_init_racer`, `track_setup_racers`, joypad, camera, HUD and fog hooks.
   - Normal races only: no Adventure, battles or challenges (challenges force 4 racers at `decomp/objects.c:1175`;
     arena spawn layouts with 8 racers are unverified).
4. **Netplay 8.** Constants, codecs, protocol bump, directory/server limit, lobby UI, scoreboard and the party member
   limit.
   - Measure rollback frequency with 7 remote inputs over a star topology.
5. **Fullscreen as the only view at 5-8 racers**, built on phase 2.

## Other observations

- The fullscreen gate still has a dead legacy `online_view::plan` that allows only race types 0 and 3
  (`online_view_policy.hpp:43-44`). `focus_plan` overrides it. Worth removing to avoid confusion.
- With fullscreen on, the guest still pays for hidden viewports. Phase 2 removes that cost even before 8 players.
- 3-4P frame cap comes from `LevelHeader.unk4[numberOfPlayers]` (`decomp/game.c:594`, `decomp/video.c:309-323`).
  Check whether the online engine respects it, since it decides the simulation rate in 3-4P.
- The voice limit drops to 8 voices in 1P but 16 in 3-4P (`decomp/game.c:370-376`). A fullscreen peer hears a
  4-player mix. A local audio listener (see "Audio") would make online sound like single player.

## Update: what v1.0.19 changes (origin/main 5d2eee6, read 2026-12-17)

The study above was written against `aa1377d`. v1.0.19 adds official lobbies. What the client code shows:

- **Dedicated, non-playing authority.** In official rooms the party host owns no controller and only routes inputs.
  - Flags: `host_routes_only` and `coordinator` (`party_link.hpp:92-95`).
  - It runs with no display: `host_without_display` (`netplay/experimental_runtime.cpp:476`).
  - It never sends a checkpoint. Every racer builds the same initial world from a completed save and votes with the
    Ready digest (`party_runtime.cpp:1040-1056`).
- **Relay-only routes.** `QuickJoinRelay` adds a TURN server to WebRTC, with `relay_only` forcing every route
  through it (`netplay/quick_join_transport.cpp:976-987`, `netplay/session_transport.hpp:124-131`). This is still
  WebRTC data channels over UDP, so there is no TCP head-of-line blocking.
- **Placement.** The directory places the session for the group, "The server location is chosen for the group"
  (`directory_ui.inl:112`). It also runs the official grid, ready state and clock (`online_directory.cpp:443-449`).
  Where the authority process runs is server-side, outside this repo.
- **Input delay.** The input-delay estimate for a dedicated authority uses sender -> coordinator -> receiver paths
  (`online_stability/coordinator_paths.hpp`, `netplay/direct_session.cpp:6820-6829`).
- **Neutral input for a departed racer.** Racers vote on the seat and frame, then feed neutral input instead of
  ending the race (`party_runtime.cpp:1026-1037`). This has its own version check, `OfficialRollbackVersion = 1`
  (`netplay/legacy_identity.hpp:10`), separate from the player-hosted identities.
- **Cheaper rollback history.**
  - Incremental capture with write tracking (Windows `GetWriteWatch` in `online_stability/tracked_ram.hpp`, byte
    compare on Linux in `compared_ram.hpp`).
  - A pool of full images that avoids a second copy per replay tick (`snapshot_history.hpp`).
- **Unchanged:** `kMaximumPlayers = 4`, `kSupportedOnlinePlayers = 4`, `RacingPorts = 4`, `kProtocolVersion = 52`.
  The official grid parser also rejects more than 4 players (`online_directory.cpp:206`).

Effect on this study:

- **Network:** the 8-racer network risk is lower.
  - The host's home uplink is no longer the star centre.
  - A departed racer no longer ends the race, which matters more with 8.
  - Cheaper snapshots offset the extra rollbacks from 7 remote inputs.
  - Extra 4-limits to change: the official grid parser and the server's grid and placement.
- **Guest work: unchanged.** Every racer still runs the full simulation locally. The authority does not simulate. So
  sections 1-3 still apply: `playerIndex` 0..7, cameras, input, HUD, and render/simulation coupling.
- **New option for the "Full detail" rule:** official rooms already have fixed rules and a separate version gate
  (`OfficialRollbackVersion`). One official room could carry "Full detail" or 8 racers as its fixed rule, without
  touching the player-hosted identities.

## Open questions

- Does the owned replay engine run the render pass on replayed frames? If yes, phase 2 is also a performance fix.
- Is the audio section of the snapshot simulation state or presentation state?
- What is the website/directory server's racer limit? Its source is outside this repo.
- Both owners must approve the identity change for phase 1.
