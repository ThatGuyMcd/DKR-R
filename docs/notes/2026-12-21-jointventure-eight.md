# JOINTVENTURE for 2 to 8 online racers

Magic code 24 (JOINTVENTURE) is retail's two-player Adventure. Online, through
the owned rollback engine (Experimental Rollback), it now plays with 2 to 8
racers, and every peer sees its own racer full screen. Same-PC play is unchanged.

Online, the group plays Adventure when the host creates the lobby with the
**Adventure** rule (Online settings, next to Full detail; Experimental Rollback
only). Nobody needs the magic code: every peer adds magic code 24 to the lobby's
frozen codes when it builds the world (`jointventure::session_magic_codes`), so
it is the same on all of them, and after character select Game Select offers
Adventure. Without the rule a lobby is a Tracks lobby exactly as before this
branch: its codes are its own, and character select goes straight to track
select. A lobby whose own Magic Codes hold JOINTVENTURE still works as in
retail. Same-PC play and the other online engines still need the code.

Why a lobby rule: the choice has to be made before the world is built (the code
is part of the frozen session codes, and the block is constructed at launch),
every peer must agree on it, and the host already picks create-time rules the
same way (Full detail). It is carried like Full detail: `Rules::adventure`,
lobby rule flag 32 and launch policy bit 4. Off keeps every wire byte and hash
of earlier builds; a build without it refuses an Adventure lobby instead of
desyncing. The lobby keeps refusing more than two racers with JOINTVENTURE
(code or rule) unless it uses Experimental Rollback.

## Rules

Decided with the project owner on 2026-12-21.

- **Hubs:** every human drives. Only the lead, Settings.racers slot 0, takes
  exits and opens doors, keys, triggers and info points. Taj, T.T. and golden
  balloons already answer to player 1 in retail.
- **Races:** always 8 racers, the humans plus computer racers. Everyone drives
  the vehicle the hub chose, as in retail's two-player Adventure.
- **Challenges** (battle, bananas, eggs): 4 seats. The lead and the best placed
  play, and the others watch that one. Any human who wins it wins the challenge;
  retail only looked at its players 1 and 2.
- **Bosses:** everyone races.
  - With 7 or fewer humans, the computer boss takes the next racer slot.
  - With 8 humans there is no slot left, so the last placed human drives the
    boss vehicle. Track Lab's Vehicle Override shows a human can drive one: the
    racer update picks the routine by vehicle and gives it the racer's input.
  - That human drops the boss's hazards at the arena's hazard triggers like the
    computer boss.
  - The boss is beaten when any human who is not driving it finishes ahead of it.
- **Lead:** after every event the humans are reordered by place, so the best
  placed leads. Whole Settings.racers rows move with their ports. Retail's
  two-player swap is the two-racer case of this.
- **JointAdventure++:** the community "Joint Venture Splitscreen" code mod
  (`dkr_jointventure_splitscreen`) is left out of online sessions, because this
  replaces it. Offline it still loads.

## How

Everything is in the checkpointed eight-racer guest block, from offset 0x4000
(`DKR_EIGHT_JV_*` in `runtime-recomp/src/game/netplay/eight_racer_block.h`).
A launch with magic code 24 constructs the block for any number of racers.
Pure decisions are in `runtime-recomp/src/game/netplay/jointventure_policy.hpp`
(unit tests: `DKRJointVenturePolicyTests`). The hooks are in
`runtime-recomp/tests/replay_probe/probe_jointventure.cpp` and
`guest-hooks/hooks.toml` (`owned-jv-*`).

- `init_track` decides the JOINTVENTURE level (hub, race, challenge, boss) and
  gives it 2 to 4 canonical viewports. With 3 or more humans, wave water is off,
  as in retail's 3 and 4 player modes.
- `track_setup_racers`:
  - **Counts:** numPlayers (stack word 0x144), gNumRacers and the viewport
    layout are set right after retail chose its own.
  - **Slot 4:** a human in Settings slot 4 is carried as entry player index 8,
    because 4 means "computer racer" there.
  - **Boss vehicles:** in a boss arena, humans after the first take the ordinary
    vehicle path and get the arena's player vehicle.
  - **Start points:** hubs and boss arenas author fewer points than racers.
    Missing ones are a two-wide grid behind point 0, and the boss keeps its own
    point 1.
- **Controls:** `input_*` reads the controller of `ports[slot]`. Ports 5 to 8 read
  the block's pads. The two-player swap of controller IDs and the "player 2 in
  control" renumbering are off.
- **Menus:** with 3 or more players, character select pretends two, so Game
  Select offers Adventure. Tracks and Back give the real count back.
- **Hub objects:** a hub or boss arena keeps all its NO_MULTIPLAYER objects, as
  with one player: actors and the decorative scenery (trees, plants) with its
  collision. Four canonical viewports of eight racers plus that scenery
  overflowed retail's display list (Timber's Island, 11168 of 11000 commands),
  and growing the list left custom characters short of pool memory. Nobody sees
  the canonical picture of a JOINTVENTURE level, so its render leaves out the
  decorative objects retail prunes in multiplayer (OBJ_FLAGS_UNK_0080 for the
  length of render_scene, `dkr_probe_jv_canonical_hide/show`). The own view
  starts from the render entry state and draws them.
- **Own view:** the local presentation pass runs for every JOINTVENTURE level
  and maps the peer's port to its slot. In-level cutscenes (a boss's intro and
  its win or lose scene, Taj appearing) keep it: a racer in slots 1 to 4 shows
  its viewport's cutscene camera full screen, racers 5 to 8 the lead's. When the
  canonical render runs past the observation budget (8192 events: four
  viewports of eight racers in a busy hub), the rest of the tick is collected
  from render entry, so the divider is still removed from the own view. Racer names follow the port, and silver
  coins are hidden from whoever took them. Rumble goes to the slot's port.
- **Results:** after an Adventure race, postrace_load, postrace_viewport and
  the cup rankings take retail's one-player layout, so all eight rows show.
  Inside them `is_in_two_player_adventure` answers FALSE. Every human's row is
  highlighted, and every human is marked as a player in the rankings.
- **Hub message boxes** (a locked door's "NO ENTRY"): while one shows, retail
  freezes every racer and only player 1's A closes it. Here any human's A
  closes it. A box still open when a level loads is closed through retail's own
  close path, so none follows anyone into a race. Followers cannot open door
  boxes (lead-only objects).
- **Silver coins:** with 3 or more humans the collected bits live in the block,
  because retail's coin state and visibility flags have room for two players.

## Identity

`legacy_identity.hpp` contracts are `sha256("<previous>|jointventure-eight-v1")`.
This needs both owners' approval before merge. Two-player JOINTVENTURE sessions
change as well, because both players now drive the hubs and race the bosses.

## Not covered

- The legacy (non-owned) online path keeps retail's two-player Adventure. The
  lobby refuses more than two racers with JOINTVENTURE unless the room uses
  Experimental Rollback.
- With 3 or more humans, wave water is flat, in the hubs too.

## Offline: "Full detail in split screen"

Same branch, separate from JOINTVENTURE. A Modern-profile graphics option in
Vehicles & scenery, saved as `modern_split_screen_full_detail`. It is
device-local and offline only: off whenever a netplay session or view is active,
so online simulation and identity are untouched. In local 2-4 player split screen
it turns on at once:

- maximum vehicle detail;
- the hub, track, boss and minigame scenery (NO_MULTIPLAYER objects such as palm
  trees);
- the skydome in every viewport. A funcs-payload hook (`split-screen-full-detail-sky`)
  makes render_scene take the one-player sky path; levels without a skydome keep
  the gradient.

Weather stays off in split screen, because its state is global. The code is in
`runtime_enhancements.cpp`. `DKR_CHECK_MIRROR_PORTS=2..4` (offline self-test only)
plugs in ports 2 to N mirroring port 1, so one keyboard can join and drive split
screen for screenshots. Retail has no split-screen hub (two-player Adventure's hub
has one racer), so there is no hub shot for this option.

## Online: the host "Full detail" rule also draws the sky

With the host rule "Full detail" on (lobby rule_flags bit 16), every canonical
split viewport (online 2-4 racers) draws the level's skydome like one player,
instead of the multiplayer gradient. Own views (5-8 racers, My racer) already
took the one-player sky. It is a host rule, so it is the same on every peer, and
it falls under this branch's identity change. The hook is `owned-full-detail-sky`
in `probe_jointventure.cpp`. It shares its anchor with the offline option: offline
reads the private setting, online reads the host rule. `skydome_render` moves
the skydome object to each viewport's camera, which is hashed guest state but
the same on every peer. Weather stays off.

## Status (2026-12-21)

All of the above is written; nothing is committed.

- **Unit tests:** `DKRJointVenturePolicyTests` passes.
- **Hooks:** every hook applies once to both revisions.
- **Build:** MSVC with the owned engine (`build/jv8-rt64`) passes.
- **Checks:** `check.py --suite guard,tooling` passes except `test_package_ios`,
  which needs a symlink privilege this machine lacks.

Combined pass: runs are in `build/jv8-runs/<name>`, screenshots in
`<name>-shots`. The self-test needs a loopback PeerJS signaller on
127.0.0.1:18791, and in the self-test ICE binds 127.0.0.1.

| Run | Peers | What | Identical hashes |
|---|---|---|---|
| jv2-race | 2 | hub, Dino Domain, Ancient Lake, finish, lead reorder, retry | 415/415 (earlier build) |
| jv8-race | 8 | the same; every hub own view, 8 humans racing, reorder | 407/407 |
| jv3-race | 3 | the same; a human won, balloon scene, back to the hubs | 412/412 |
| jv2-mini | 2 | Fire Mountain egg challenge, 4 racers, finished | 397/397 |
| jv8-mini | 8 | the same; 4 seated, ports without a seat watch | 425/425 |
| jv2-boss | 2 | Tricky intro, both humans race Tricky, lose scene, hub | 414/414 |
| jv8-boss | 8 | 7 humans and port 8 driving Tricky (it won), hub | 441/441 |
| fd2 | 2 | Tracks with host Full detail: split screen, skydome, trees | 297/297 |
| fd4 | 4 | the same in four viewports | 316/316 |

Offline "Full detail in split screen": `build/jv8-runs/split-shots/compare_p2.png`
and `compare_p4.png` (on: skydome in every viewport; off: gradient).

Open:

- **Results screen not captured.** Human wins take the balloon scene, so the
  8-row layout is written but not yet seen.
- **Divider cross in 8-racer hubs.** After a race, own views in an 8-racer hub
  sometimes show the 4-player divider cross with black areas (jv8-race-shots,
  peer 0 from 260 s on).
- **Door boxes.** No door box survived into a race in any run. Whether a
  follower can open one was not singled out.
- **Self-test artifact.** After the route, the autopilot parks on the race
  door's vehicle screen or against walls.

## Round 2 (2026-12-21)

Asked for by the owner after round 1. All six items were written before one
combined build and test pass; that pass found three more problems, fixed in
one go before a second pass of the JOINTVENTURE runs.

1. **Divider cross and black areas in 8-racer hubs after a race.** Two causes.
   - The cross: the canonical four-viewport render of the busy hub ran past the
     8192 draw observations, so the tick's later observations were lost, the
     divider's among them, and the own view kept the divider. The rest of the
     tick is now collected from render entry (`probe_eight.cpp` render_end;
     logged once per level). First pass: cross gone (jv8-race).
   - The black areas: hubs have fewer start points than racers, and the extra
     racers were put on a grid behind the entrance point. A hub entrance is a
     door the racers drive out of, so they started inside the door and its
     walls, with the camera in the void beyond. A hub's grid now goes ahead of
     the point (`grid_point(..., ahead)`); boss arenas keep theirs behind.
2. **Boss cutscenes split in four.** The own view now covers in-level cutscenes
   (`local_pass_eligible`, `cutscene_view_slot`). First pass, jv8-boss: Tricky's
   intro and the lose scene are full screen on every peer, racers 5 to 8 seeing
   the lead's camera.
3. **Hub scenery.** Kept in the world; only the canonical render leaves it out.
   First pass: Timber's Island with its palm trees in 8-racer own views.
4. **Results screen.** Staged by a second race on a cleared course (the silver
   coin race): a human first without eight coins gets the results, not a
   balloon. First pass: not reached. After the reorder the lead was another
   port, and the self-test only confirmed the race door's vehicle screen from
   the host's port, so it waited there; and the lead drove out of the hub before
   the route's next exit. Now every port confirms that screen and the route is
   `12,5,5/12,5` with `DKR_OWNED_CHECK_JV_AFTER=150`.
5. **JOINTVENTURE only in Adventure.** The host's Adventure rule (see top).
6. **Follower at a locked door.** `DKR_OWNED_CHECK_JV_DOOR=1` (self-test only).
   The first version moved racers in front of a door; all three peers stopped
   right after entering the first hub, so it was replaced. Now nothing moves: in
   the hub of the route's first exit (Dino Domain) the lead waits 600 frames
   while the followers, who start ahead of it, drive into its locked door. Then
   the lead drives into it, and port 2 taps A. Logs
   `[check][jointventure][door]` and `[jointventure][textbox]`.

Status (after commit 4556794):

- Second pass on the fixed build, identical hashes on every peer: jv8-race
  561, jv3-race 593, jv8-boss 412, jv2-race 416, jv2-mini 396. No divider
  cross or black area in any own view (screenshot scan).
- Tracks and Full detail lobbies (first round-2 build): fd2 297, fd4 316, tr2
  237, tr8 292; character select goes straight to track select, no
  JOINTVENTURE.
- Results screen: the re-race of a cleared course did not finish. After the
  reorder each self-test port steered the racer of the same index, not its own
  slot, so it drove the wrong way. The self-test now maps each port to its slot
  (`probe_driver.cpp` scene_view). `DKR_OWNED_CHECK_JV_LOSE=1` (self-test
  only) also lets every human wait the first 1800 frames of an Adventure race,
  so with three humans the computer racers win and the results screen shows.
  Eight humans have no computer racer, so a human always wins the first race;
  their results screen only shows on a re-race (route `12,5,5/12,5`).
- Door check: the self-test check used guest-memory macros in the native
  pre-tick hook and every peer stopped on its first hub tick. It now runs from
  the first exit object's loop of the tick.

Later in round 2 (uncommitted, on top of 4556794):

- **Banked own views (racers 5 to 8) lost blocks of a hub** (rectangular black
  areas, jv8-mini before the fix, peer 5 at 140 s). A banked camera's
  cameraSegmentID is not kept current and render_scene culls the level by it;
  the own view of a banked racer now uses -1 (every segment the frustum allows).
- **"NO ENTRY" box over a whole race** (the owner's earlier report, seen again in
  jv3-lose). When the lead leaves through the race door, the door's box can open
  while the vehicle screen still updates the hub. The vehicle screen closes the
  message but never closes its dialogue window, which then drew the text over
  the race. At level load the window is now closed too
  (`gDialogueBoxBackground[1]`, and `gNeedToCloseDialogueBox` with the message),
  and a message box is never kept in a race.
- **Black screen at the race door** (the owner saw it in jv8-hub). Burst
  screenshots (`build/jv8-runs/jv8-hub-burst`, every ~0.3 s) show two things:
  - Timber's Island to Dino Domain: retail's level fade, about 1 s of black on
    every peer. Normal.
  - Dino Domain to the race: the door fade (`transition_render`, one full-screen
    fill) was drawn under the last scissor of the frame, canonical viewport 1's
    top-left quarter. Every own view faded only that quarter for about 1 s, then
    cut to black for one frame and into the race. Hook `owned-jv-fade` puts a
    full-screen scissor before the fade.
- **Results screen** seen with three humans (jv3-lose, `DKR_OWNED_CHECK_JV_LOSE=1`):
  `jv3-lose-shots/peer0_232s.png` shows RACE ORDER with all eight racers. Eight
  humans: not seen; a human always wins the first race, and the re-race of a
  cleared course does not fit the self-test's 600 s limit.
- **Self-test fixes:** each port's autopilot drives its own slot after the
  reorder; the door check runs inside the guest tick (it crashed every peer when
  it read the guest from the native pre-tick hook).

Final round-2 pass on the build with every fix above: jv8-hub (burst) 233
identical hashes on 8 peers, the race door now fades the whole screen for every
own view (no black quarter); jv3-lose 326 identical on 3 peers, no "NO ENTRY"
box in the race, the results screen opens; `check.py --suite guard,tooling`
passes except `test_package_ios` (symlink privilege); unit tests pass.
