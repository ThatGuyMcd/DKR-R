# Render-pass guest RAM audit (presentation vs simulation)

Status: research note for the 8-racer study (`2026-12-16-online-8-players-study.md`, "Suggested phases" item 2).
Paths: `decomp/` = `extern/dkr-decomp/src/` at the pinned commit `06cf09b` (US v77 source; v80 has the same logic).
`probe/` = `runtime-recomp/tests/replay_probe/` (the owned online engine sources).

Question: which guest RAM writes made while the game draws a frame are later read by simulation? If a write is
pure presentation, peers may render different cameras (or skip rendering on replayed frames) without desyncing. If
simulation reads it, the write must stay identical on every peer.

Method: every write reachable from `render_scene` (`decomp/tracks.c:285`) was listed, then every reader outside the
render pass was found by grepping the whole tree. The critical rows were re-read by hand (quoted lines below).

## Where the render pass runs

- `mode_game` runs `obj_update(updateRate)` (`decomp/thread3_main.c:448`), then `gParticlePtrList_flush`,
  `ainode_update` and `render_scene(..., updateRate)` (`:468-470`). Menus with a 3D scene do the same
  (`update_menu_scene`, `:914-917`). So **simulation of frame N+1 reads what render of frame N wrote**.
- `render_scene` also runs while paused. Waves, fog and texture animation then get `tempUpdateRate = 0`, but
  `shadow_update`, `ttcam_update`, `initialise_player_viewport_vars` and `hud_render_player` still get the real
  `updateRate`.
- Once per frame, before the viewport loop: `waves_update` (`tracks.c:309`), `shadow_update` (`:311`), colour cycles
  and pulsing lights (`:312-319`), sky UV and texture animation (`:328-336`), `rain_fog` / `update_fog` (`:353-354`),
  `scroll_particle_textures` (`:355`), `track_tex_anim` (`:357`).
- Per viewport (`tracks.c:359`, `numViewports = cam_set_layout(gScenePlayerViewports)` at `:302`):
  `set_active_camera(id)` (`:371`), frustum, sky, `initialise_player_viewport_vars` -> BSP, objects, waves,
  weather only with one viewport (`:392-394`), lens flare, `hud_render_player(..., get_racer_object_by_port(id))`
  (`:397`). 3P adds a fourth TT-camera pass (`:401-439`). `gShadowHeapFlip` toggles after the loop (`:444`).

## Answer to the study's open questions

### Does the owned replay engine run the render pass on replayed frames?

**Yes.** The production online tick is `dkr_probe_mode_component_tick` (`probe/probe_component.c:202`, selected at
`probe/probe_driver.cpp:764-767` when `mode_phases_`). It calls the retail `mode_game` (`probe_component.c:82-83`),
which runs `render_scene` and builds every display list into checkpointed guest heaps. It resets the display-list
and vertex/triangle heap cursors first (`:53-61`). No GPU task is submitted during a replay tick, but the CPU cost of
building all viewports is paid on every rolled-back frame.

The project already knew part of this answer: the narrower `dkr_probe_water_component_tick` path
(`probe_component.c:102-152`) runs only the "simulation-relevant phases" of `render_scene` (waves, shadows, colour
cycles, pulsing light, fog, particle texture scroll, track texture animation, shadow heap flip). It omits the
camera, object, HUD and weather passes. The audit below shows that this omission is **not** safe in general:
`sort_objects_by_dist`, `racer->unk201`, `gHudRaceStart`, `curVertData`/`modelIndex` and several RNG draws are
simulation state written by exactly those omitted passes.

So "skip display lists on replayed frames" is a real performance win, but not a free one. It needs the canonical
shim described in "What a render-free replay tick must still do".

### Is the audio section of the snapshot simulation state?

**Yes, in the owned engine.** The retail audio CPU (`__clearAudioDMA`, `alAudioFrame`, the sound queue) runs
synchronously against the same private guest RAM (`probe/probe_audio.c:10-35`, second context registered at
`probe_driver.cpp:151-170`). The checkpoint carries `ComponentAudio` (rate, remainders, the 4 KiB RSP DMEM, 8
guards; `probe_driver.cpp:67-72`, appended to the snapshot at `:420-421`). Simulation reads audio state:

- HUD RNG draws are gated by `gRaceStartSoundMask == NULL` and `gHUDVoiceSoundMask == 0`
  (`decomp/game_ui.c:1912`, `1621`, `1634`, `1656`); the audio code clears those handles when a voice ends.
- Spatial sound handles are stored in racer/object fields and re-checked by update code.

So the listener set (`decomp/audio_spatial.c:181-183`) cannot become a per-peer choice inside the guest. A local
listener must be a native re-spatialisation of the confirmed audio event stream, outside the checkpointed state.

## Findings

### A. Simulation state that depends on the active camera (breaks if peers render different views)

| State | Written in render | Read by simulation | Effect |
|---|---|---|---|
| **`gObjPtrList` order** | `sort_objects_by_dist` bubble-sorts the live object list by distance to the active camera, once per viewport; the last viewport wins (`objects.c:4530-4561`, called at `tracks.c:1768` with the range from `get_first_active_object`) | `obj_update` iterates `gObjPtrList[gObjectListStart..gObjectCount)` in list order (`objects.c:2862-2888`), also weapons (`:2903-2909`), particles (`:2912-2917`), lights; `process_object_interactions` builds `gCollisionObjects` in list order and caps it at 20 (`objects.c:4582-4642`) | Order of per-object `rand_range` draws, spawn order and interaction resolution. **Critical.** |
| `obj->distanceToCamera` | same function, `objects.c:4535-4540`; for `HEADER_FLAGS_UNK_0080` it does `+= -16000.0f` on every pass, so it accumulates per viewport | `racer.c:4637-4641`, `8948-8950` (position arrow scale/visibility), `vehicle_tricky.c:397` -> `racer->transparency` | Presentation in effect, but the RAM diverges. |
| **`racer->unk201 = 30`** ("seen recently") | `set_temp_model_transforms`, every racer draw (`objects.c:3761`) | decremented at `racer.c:4203-4206`; `update_AI_racer` runs full pathing/physics only when `unk201 != 0` (`racer.c:8719-8753`), else the cheap path `func_8005B818` (`:8872`); `func_80042D20` rolls the AI balloon upgrade only when `unk201 == 0` (`racer.c:340`); emitters at `racer.c:2203`, `3362`, `6410` | AI physics and RNG depend on which racers some viewport drew. **Critical.** |
| **`gHudRaceStart`** | `hud_render_player`, only for the racer with `playerIndex == PLAYER_ONE`, after the HUD bounce (`game_ui.c:775-783`) | `race_starting()` gates `gEventCountdown -= updateRate` (`objects.c:2832`), also `racer.c:7665`, `audio_vehicle.c:425`, `553` | A peer that never draws the P1 HUD never starts the countdown. **Critical.** |
| `gActiveCameraID` | `set_active_camera` (`camera.c:394-400`) via `tracks.c:371`, `409`, `437`; left on the last viewport | `obj_loop_weather` -> `get_current_viewport()` picks the racer that drives `weather_set` (`object_functions.c:5762`); racers reset it at `racer.c:4279` (objects run before racers) | Weather/lightning frequency, then RNG. |
| `obj->modelIndex` (racer LOD) | `objects.c:3846`, from `distanceToCamera`, `cam_get_viewport_layout()*10` and `get_current_viewport() != playerIndex` (`:3780-3787`) | egg drop attach point `racer.c:6955-6966`; `func_80061C0C` via `update_carpet` (`object_models.c:957-964`, `racer.c:4010`) | Egg position, carpet animation clamp. |
| `obj->curVertData` + model-instance animation state | `objects.c:3452`, `3465`, `3482`; `obj_animate` (asm) from `objects.c:3454`; `animUpdateTimer` `:3477-3479` | egg drop (`racer.c:6960-6964`); dino whale collision spheres `func_80016748` (`objects.c:4990-5003`); Wizpig ship laser spawn (`object_functions.c:1919-1922`) | Vertex positions are refreshed only when drawn, from the drawn LOD. |
| `gCurrentRNGSeed` (HUD) | `hud_race_start` per viewport (`game_ui.c:1920-1927`), `hud_wrong_way` (`:2461-2464`), TT voice lines (`:1622-1664`) | every simulation `rand_range` | RNG draw count depends on which HUDs are drawn and on audio handles. |
| `gCurrentRNGSeed` (rain) | `rain_render_splashes` (`weather.c:948-993`), `rain_lightning` (`:1049`); one viewport only, uses port 0's racer | every simulation `rand_range` | 1P-only, but camera/port dependent. |
| `gCurrentRNGSeed` (object texture blink) | `render_3d_model` -> `obj_tex_animate` (`objects.c:3486-3488`, `3000`) -> `tex_animate_texture` `rand_range(0, 1000)` (`textures_sprites.c:1629`) for batches with the random-blink flag | every simulation `rand_range` | Only when that object is drawn. Asset coverage unknown. |
| `obj->shading->unk0` | `shadow_generate` (`tracks.c:3634`), `func_8002DE30` (`:3521`), 1P fade by `get_distance_to_active_camera` (`:3400`, `3423`) | `racer->lightFlags` NIGHT (`objects.c:3847`) -> `set_racer_tail_lights` (`racer.c:4684-4702`); particle brightness at spawn (`particles.c:1226`, `1363`, `1478`) | Cosmetic in effect, but racer/particle RAM diverges. |
| Racer `trans.x/y/z` float round trips | car bob add/subtract (`objects.c:3875-3877`, `3914-3916`), tumble (`:3721`, `:3735`) | all racer physics | `(p + d) - d` is not exact in IEEE floats near binade edges. Low frequency, but real. |

### B. Simulation state written only by render, camera-independent (breaks if a replay skips render)

| State | Written in render | Read by simulation |
|---|---|---|
| Wave height state (`gWaveHeightIndices`, `gWaveController.magnitude`, `gWavePowerDivisor`, generator timers) | `waves_update` (`waves.c:772-779`, `870-874`, `2589`) from `tracks.c:309` | `func_800BB2F4` via `get_level_segment_waves` -> racer buoyancy (`racer.c:4373`, `4385-4389`), `racer.c:8789`, `object_functions.c:1378`, `3140`, `4442`, `5242`; `obj_wave_height` (`waves.c:2241`) for logs |
| `gCurrentRNGSeed` (track texture animation) | `tex_animate_texture` from `track_tex_anim` (`tracks.c:1306-1309`) and the flashy sky (`:335`); runs even while paused | every simulation `rand_range` |
| `gObjPtrList` active/inactive partition, `gFirstActiveObjectId` | `get_first_active_object` (`objects.c:4365-4380`, called at `tracks.c:1740`) | `obj_update` order |
| `gFogData[]` (switch timers, `fogChanger`) | `update_fog` (`tracks.c:4310-4322`), `set_fog` via `rain_fog` | `obj_loop_fogchanger` (`tracks.c:4381-4424`), `get_fog_settings` callers |
| Shadow/lighting double buffer (`gShadowHeapFlip`) | `tracks.c:444` | shadow meshes rebuilt next frame |

The owned engine's water-component tick already replays this group (`probe_component.c:102-152`), which confirms the
classification.

### C. Low-risk simulation rows

| State | Note |
|---|---|
| `D_8011D308`, `gTrackWaves`, `D_8011D128` from `get_level_segment_waves` via `weather.c:952` | Read by `get_wave_properties` (`object_functions.c:246`); human racers refresh it first at `racer.c:4373`. |
| Lightning `transition_begin` and `sound_play` (`weather.c:1038-1047`) | Timing depends on the RNG rows above. |

### D. Presentation only (no simulation reader found)

| State | Writer | Why it is safe |
|---|---|---|
| `obj->opacity` (draw-range fade) | `check_if_in_draw_range` (`tracks.c:2353-2379`), bomb explosion (`objects.c:3326-3328`) | The only simulation readers are Taj and the golden balloon (`object_functions.c:2917-3019`, `3454-3484`), and those behaviours are excluded from the write (`tracks.c:2373-2376`). Other readers are render code. |
| Frustum planes, scene camera globals, perspective/view matrices, viewport stack | `tracks.c:2242-2245`, `1675-1688`, `camera.c:885-942` | render only |
| Collision candidates from `void_check` | `tracks.c:1122` -> `generate_collision_candidates` | every simulation user regenerates them first (`racer.c:6685`, `6870`, ...) |
| Wave visibility, wave vertices/UVs | `waves.c:405-912` | render only |
| Shadow heap and scratch, shadow/water-effect mesh ranges | `tracks.c:3253-4222` | render only |
| Skydome position, lens flare, snow, weather camera | `tracks.c:1652`, `weather.c:414-468`, `780-789` | render/audio only |
| Vertex colours, envmap UVs, fancy vs fast shading (`objects.c:3456-3472`) | `obj_shade_fancy` / `obj_shade_fast` | colours only, never collision xyz |
| `racer->lightFlags`, batch `texOffset`, door numbers, wheel facing (`properties.common.unk0`), held egg lerp, `racer->headAngle = 0` | `objects.c:3498-3914` | read by update code, but the outputs are only drawn |
| HUD timers, minimap, `indicator_timer` | `game_ui.c` | HUD only |

Even the presentation rows make whole-RAM images differ between peers that draw different views. Any checkpoint hash
or cross-check would have to exclude them, or they must be rendered identically.

## Update code that reads the viewport layout or player count

These are not render writes, but they read `gViewportLayout`, which **render** sets (`cam_set_layout` at
`tracks.c:302`; `gNumViewports = layout + 1` at `racer.c:4148`), or the player count. Any 8-human or
fullscreen-only mode must decide them as a shared rule:

- Gameplay: AI banana target (`racer.c:811`), AI egg choice (`racer.c:1128`), RNG draws for humans only with one
  viewport (`racer.c:4971-4982`), `obj_loop_banana` frees collected bananas at 3+ players (`object_functions.c:4488`),
  `obj_loop_scenery` RNG with 1 player (`:155-165`), fish freed with 2+ viewports (`:1533`), `NO_MULTIPLAYER` objects
  freed at load (`objects.c:1377-1388`), camera-animation objects spawned per viewport (`objects.c:8625-8628`).
- Particles (RNG and object slots): `racer.c:1608`, `2155-2195`, `2817`, `3343`, `4955-4970`, `5155-5219`, `5439`,
  `5695`, `5858`, `6539`; `object_functions.c:2342`, `4776`, `5120`, `6349`.
- Audio: `objects.c:5899`, `audio_spatial.c:181`.

## What a render-free replay tick must still do

To skip display lists on replayed frames (and later let each peer draw only its own camera), the tick must reproduce
every row of groups A and B without building display lists:

1. Run group B exactly as today's water-component tick does (waves, shadows, colour cycles, fog, texture animation,
   shadow flip), in retail order.
2. For group A, define a **canonical camera set**: the cameras every peer would have rendered under the session rule
   (today: all split-screen viewports in order). For each canonical viewport, in order:
   - `set_active_camera`, `get_first_active_object`, `sort_objects_by_dist`;
   - the visibility filter of `render_level_geometry_and_objects` (`tracks.c:1771-1851`) to decide which racers get
     `unk201 = 30` and which objects get `curVertData` / `obj_animate` / `modelIndex` refreshed and their texture
     blink RNG draw;
   - the car-bob and tumble float round trips for the same racers;
   - `hud_render_player`'s state side: `gHudRaceStart`, the race-start and wrong-way RNG draws.
3. Leave `gActiveCameraID` on the last canonical viewport.

That is most of the CPU walk of `render_scene` minus the GBI emission. A cheaper but invasive alternative is to make
the group A rows view-independent by rule (hooks that pin the sort to a canonical camera, set `unk201` from the
canonical set, refresh `curVertData` in update code, start the countdown from simulation), which changes the
retail simulation and therefore needs a protocol/identity bump.

For 5-8 racers (study option C) the canonical camera set cannot be "all viewports": the guest has 4. The rule would be
"no player camera": sort by a fixed point (or not at all), refresh `unk201` for every racer, derive LOD and vertex
data from a fixed LOD, start the countdown from the HUD state machine without drawing. Each peer then draws its own
fullscreen view from a presentation-only pass whose side effects are discarded (snapshot/restore of the group A and D
rows around the local draw, or a native renderer).

## Open items

- `RENDER_UNK_0800000` (random blink) coverage per object model: instrument `tex_animate_texture` to count hits.
- Whether every caller of `cam_get_active_camera*` in update code (`racer.c:4081`, `4280`, `4370`,
  `objects.c:6460`, `9001`, `9030`, `9263`, `9459`, `9974`) sets the camera first.
- Whether the held egg's `trans` (render lerp, `objects.c:3612-3614`) is read by `process_object_interactions`
  (`objects.c:4616`, `4647`) while held.
- `func_80016748` reads `curVertData` of the drawn `modelIndex` but the model of `modelInstances[0]`; harmless only
  for single-model objects.
