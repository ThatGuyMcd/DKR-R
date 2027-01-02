# DKR-R changelog

## 1.0.30

[Release notes](docs/releases/1.0.30/RELEASE-NOTES.txt)

### The Lab and launcher navigation

- **Added The Lab.** Open **Installed Mods → The Lab** for Track Lab and CMC Lab. Both are built into the desktop launcher. Character Lab is marked TBC and is not available yet.
- **Changed the Play tabs.** The first tab is now **Home**. **Startup** still controls how the game opens.
- **Changed both editors** to use the launcher's tabs, title fonts, buttons, popups and confirmation windows. Track Lab's tools, keyboard and race dialogs now follow the same style.
- **Fixed controller focus** when returning from CMC Lab and cancelling an unsaved-changes prompt. The default keeps your work open.

### Track Lab roads and shortcuts

- **Fixed Add Bend.** Insert bends into an existing road. If a connection prevents a change, the editor explains which branch you need to move or extend.
- **Added alternative routes.** Split from the main road and rejoin it farther along. Move the split and rejoin points from Connections.
- **Added independent shortcut editing.** Add and remove intermediate points, reposition bends, smooth the route, vary the width and height along the branch and choose its surface and texture.
- **Fixed missing shortcut walls.** Barriers now follow the branch and leave openings at the split and rejoin.
- **Added per-lap AI choices.** On supported offline roads, each CPU can reconsider the route each lap. Set the preference, difficulty and eligible vehicles. Speed, traffic and skill affect the choice.
- **Changed route checks** to account for scaled scenery, starting positions and the last segment back to the first gate. Review the paired gates in AI. Automatic route choices have restrictions on loops, manual lines and imported meshes.

### Track Lab scenes and scenery

- **Added whole-scene OBJ import.** Select one Wavefront OBJ or a ZIP containing one OBJ. Track Lab reads its MTL and relative texture paths, combines objects into one editable mesh and shows a material preview before creating a project.
- **Added a native file picker** alongside **Browse in Track Lab**. Open **How to import a scene** for export settings, folder layout and limits. Fixed a crash when opening the picker from that guide.
- **Added diffuse and opacity maps** from PNG, JPEG, BMP and TGA files. Track Lab creates game tiles and keeps HD artwork alongside the project. Keep that art folder. Normals are recalculated and custom shaders do not transfer.
- **Added a racing-line import option.** A closed OBJ line can supply the route. Otherwise, adjust the provisional gates in AI. Set driving surfaces in Mesh and starting positions in Objects.
- **Import limits** are 24,576 triangles, 255 material and surface combinations and 4,096 pixels per image.
- **Added six scenery starters** to the existing six. Look for Reed fan, Jetty post, Sun arch, Fir, Shore lantern and Course flag. Filter recent placements and favourites together.
- **Added static GLB geometry and UV import** to Model Studio. Reuse a saved model in another course as a separate copy.
- **Changed controller editing** so you can frame, turn and scale selected scenery from the cursor and undo placement changes.

### Included Magic Codes

- **Added Included Magic Codes** to Track Lab. Select compatible packages, review the versions and settings and export the course and its codes together in one ZIP.
- **Added archive checks** for missing or unexpected files, package sizes, hashes, dependencies, conflicts and game compatibility. Existing courses without bundled code remain supported.
- **Added Review and race a bundled ZIP.** Review each code and approve one offline race. Cancel is the default. You do not have to install or enable the codes separately.
- **Isolated the race** from your normal mod selection and save profile. Afterward, return to the same launcher and play a regular course without the bundled effects. This approval covers offline play only.

### CMC Lab projects and code

- **Added a desktop workspace** for Custom Magic Codes. Start with a blank project, a visual template such as Starting Bananas or an SDK source example.
- **Added local project management.** Name, reopen, copy and recover drafts. The editor checks for newer changes before overwriting a project and keeps a backup.
- **Changed new projects to SDK 2.2.** Existing SDK 2.1 projects retain their target. Choose **Create SDK 2.2 copy** to upgrade without replacing the original.
- **Added a Code editor.** Open an SDK 2.2 source project to edit and save `main.c` directly. Files also shows the example's supporting text and project resources.
- **Added resource management.** Include or remove local assets, check their hashes and see how much space is left. Export editable projects with their referenced artwork or export a source ZIP.
- **Added visual packs.** Choose a PNG or rigid GLB, browse supported visual targets and export a `.dkrassets` pack. Limit a rule to a course or a specific sprite position.
- **Added local builds and inspections** on supported Windows and Linux x64 packages. Check the project, inspect the resulting `.nrm` and decide whether to trust that exact build for an offline test. ARM64 does not include the local compiler kit.
- **Fixed test feedback.** The result opens at the top, long messages wrap, duplicate guidance is removed and the full launch log is available in the details.

### CMC Lab graph editing

- **Added a zoomable graph** with connected blocks, coloured headers, typed inputs and outputs, a searchable palette and a selected-block inspector.
- **Added guided connections.** Start at an output and choose a compatible input with the pointer or controller. Occupied or incompatible inputs explain why the connection failed.
- **Added Arrange** to lay out blocks in dependency order. Undo restores their positions without changing the wires.
- **Added numeric variables** with reader and writer blocks, editable values and renaming. Copy blocks and undo or redo graph edits.
- **Added beginner labels** and an **Advanced labels** switch. Development-only actions are identified separately from ordinary project actions.
- **Added Check for errors → Go to block** so you can jump directly to the problem and recheck the correction.
- **Fixed layout jitter** when scrollbars appear, clipped palette rows, narrow input fields and lost focus after closing the keyboard or returning from a dialog.

### Agent Mode

- **Added optional local pairing** for one open project. Copy lab-specific instructions, add your request at the end and give them to a trusted local agent. Compare the six digits before allowing edits.
- **Track Lab** can show an agent editing road points, placing and transforming scenery, working on mesh geometry and changing gameplay objects.
- **CMC Lab** can show an agent creating blocks, connecting wires, editing variables and settings and preparing source changes.
- **Added an activity history, pause, undo and Take Over.** Mesh and source editing have separate permissions. A review request hands control back to you. Saving, exporting, compiling and running code still require player action.

### Mod Library and Installed Mods

- **Fixed one-click installation.** Install now continues from download to installation even if you leave the Mod Library page. Keep the launcher open while it finishes.
- **Fixed missing texture packs.** Installed packs remain visible when Accurate graphics are selected.
- **Added a renderer warning.** Enabling a texture pack in Accurate offers to switch to Modern. A red reminder above the active save label on Play explains why an enabled pack is not visible in game.
- **Fixed the warning title** so it fits the modal.
- **Fixed Magic Code settings** losing fractional values while dragging a slider. Returning to an editor restores the recent field and scroll position for that package.
- **Fixed search and section scrolling.** A short list or an empty search no longer moves the previous long list back to the top when cleared.
- **Fixed SDK shortcut editing.** Back cancels key capture before leaving the dialog. Closing the dialog returns focus to the invoking control. Tool actions stay reachable when tabs or notices wrap.

### Player Stats and privacy

- **Added a sharing prompt** after Discord sign-in. Already signed in? It appears when the launcher first loads your preferences on this device if you have not reviewed them.
- **Choose directly in the prompt.** Save your choices, decline all tracking and sharing, ask again next time or open **Play → My Game → Player Stats → Privacy**. Return there to change your choices later.
- **Local tracking** builds your personal history of active time by day and mode, finishes and wins. Pauses, replays and spectating are excluded.
- **Private sync** combines that history across devices using your account ID, play intervals, mode, finish timestamps and win results. Turning sync off retains earlier history.
- **Community totals** show combined playtime for groups of at least five. **Platform sharing** uses device type, operating system and client to show which platforms people use. Your latest setup counts for 30 days.
- **Guest activity stays local.** Player Stats does not collect real names, email addresses or Discord messages. Profile imports are a separate choice.
- **Fixed Player Stats captions** drifting out of alignment across different window widths.

### Multiplayer and spectating

- **Fixed occupied Adventure seat swaps.** A spectator can take an offered seat and return it to the original racer. A voluntary swap is handled separately from returning to a CPU-controlled seat.
- **Fixed a handover failure** when the updated roster reached peers before the final swap instruction. Stale or mismatched proposals are still rejected.
- **Fixed spectator catch-up** dropping an active checkpoint when scene requests cross. Passive viewers can finish receiving confirmed Trophy standings while the next scene loads.
- **Changed Adventure indicators.** Replacement drivers now appear in the right place on the minimap and Trophy results. Personal camera labels stay clear of the leader portrait.
- **Fixed two-player challenge HUDs.** Portraits and counters stay inside the shared display, including the egg challenge.

### Graphics, sound and saves

- **Added Launcher Scaling Adjustment** in Graphics. Use automatic scaling, adjust the percentage yourself or reset it. Game resolution and HUD scaling remain separate.
- **Fixed Windows DPI awareness** in both the launcher and runtime. Per-monitor scaling avoids Windows stretching a low-resolution picture on high-DPI screens. See [#250](https://github.com/ThatGuyMcd/DKR-R/issues/250).
- **Fixed stale shadow history** after camera cuts and kept the original car-loop camera aligned in both stereo views.
- **Changed 1% low FPS reporting** to use the time between completed presentations.
- **Reduced the first achievement popup hitch** by preparing the desktop overlay earlier and reusing it instead of rebuilding the font atlas each time.
- **Improved audio recovery.** Sample-rate conversion retains its fractional position. A rejected audio submission resets the unheard samples and restarts the fade.
- **Changed save handling** so checking write permission does not wait on backup disk activity. Diagnostics distinguish successful writes from deferred, suppressed and rejected attempts.

### Updates and platform support

- **Changed Windows updates.** Failed preparation clears only the current attempt's staging files. The updater retires the old managed `Classic` folder. If unrelated files remain it preserves them in `backup`, choosing a numbered name if necessary.
- **Changed Classic packaging.** The verified four-player engine now ships inside the application resources. It still runs separately from expanded multiplayer. The launcher checks the room, account, ROM and content again before joining or retrying.
- **Changed Android graphics handling.** Enhanced-water ray queries are disabled on affected devices and invalid Vulkan pipeline bindings are skipped. This release does not include an Android download.
- **Changed macOS build checks** to validate both supplied game payloads and their policies before configuration. The desktop downloads above cover Windows, Linux and Steam Deck.
- **Updated the repository** with consolidated source and test fixtures, platform guides, release documentation and checks for the editor resources, privacy choices, spectator handovers and updater migration.

### Web Launcher

The [Web Launcher](https://positron-portal.com/dkr-r/play/) is maintained and deployed separately. Installing this desktop release does not update the website. Track Lab and CMC Lab are desktop editors.

## 1.0.29

[Release notes](docs/releases/1.0.29/RELEASE-NOTES.txt) · [Track Lab guide](docs/TRACK_LAB.md)

### Multiplayer

- Let each Adventure player choose a vehicle at Taj while the rest of the party keeps driving. Accept world keys from any racer and use the leader's camera during hub cinematics.
- Keep individual view preferences with up to four active views. Assign the boss to the last-placed human only in an eight-human field.
- Transfer a disconnected guest's racer to the CPU after the remaining players agree on a checkpoint. Preserve lap times and suppress a second starting signal on handover.
- Offer eligible returning players a choice of rejoining immediately or after the race in private Adventure. Losing the host still ends the session.
- Improve spectator playback during catch-up and retain continuous spectator feeds where possible during a seat change.
- Require matching v1.0.29 expanded clients and US game revisions.

### Launcher and graphics

- Add Player Stats with local activity and separate choices for account sync, community totals and platform sharing.
- Add scenery placement, 3D model creation, UV editing, vertex painting and per-camera billboards to the [desktop Track Lab](docs/TRACK_LAB.md). Resolve supported ROM sprites locally during races and replays.
- Let players dismiss failed downloads, collapse texture filters and review changed Custom Magic Code settings. Restore keyboard focus when reopening a code.
- Require a fresh 800 ms hold on B or Escape to cancel startup. Exclude known non-Valve controllers from the Steam Deck gyro fallback.
- Improve offline Modern rendering of mesh-only Tune-Up profiles, foliage, translucent materials and compatible custom vehicle parts.

## 1.0.28

[Release notes](docs/releases/1.0.28/RELEASE-NOTES.txt)

- Introduced the redesigned launcher, opened desktop Track Lab to players and updated fullscreen, startup and multiplayer rendering.
- Improved handling of interrupted Windows updates and temporarily locked files.

## 1.0.27

[Release notes](https://github.com/ThatGuyMcd/DKR-R/blob/6df51d9d1924533e95fa8092358ed4fd001afb5d/docs/releases/1.0.27/RELEASE-NOTES.txt)

- Restore the previous Linux Vulkan path and keep streamed texture metadata consistent with the selected image.
- Give animated sprites and active water frames priority in the existing cache. Recover HD water sooner after eviction.
- Keep water replacements available even when the pack omits some frames.

## 1.0.26

[Release notes](https://github.com/ThatGuyMcd/DKR-R/blob/6df51d9d1924533e95fa8092358ed4fd001afb5d/docs/releases/1.0.26/RELEASE-NOTES.txt)

- Reduce repeated rollback work during rapid A tapping and improve input delivery after packet loss.
- Show platform badges in lobbies and adjust lap banners and lighting in My Racer Fullscreen.
- Add voice ducking, improve audio buffering and fade playback back in after interruptions.
- Add V-Sync controls and Windowed Borderless, improve shader preparation and cache texture replacements.
- Restore controller focus in confirmation menus and return to the launcher with Exit ROM during offline play.
- Respect replay HUD settings, reuse replay buffers and support bundled model assets in compatible code mods.
- Guard Direct3D 12 descriptor allocation failures and fix Linux migration of legacy mod settings.

## 1.0.25

[Release notes](https://github.com/ThatGuyMcd/DKR-R/blob/6df51d9d1924533e95fa8092358ed4fd001afb5d/docs/releases/1.0.25/RELEASE-NOTES.txt)

- Import PNG textures and rigid GLB meshes in the SDK 2.2 visual assets preview.
- Restore the lateral position of a collapsed stock wheel during drawing when the other mounts agree.
- Retry unanswered initial lobby offers and improve automatic input timing during race starts and rollback.
- Restore local multiplayer music in public races without changing shared game state.
- Discard rejected display lists, bound transient buffers and stop on failed GPU uploads.
- Reserve more texture memory headroom and avoid worker wake-ups for small uploads.
- Reuse equivalent shader variants and respect CPU affinity when sizing renderer workers.
- Reuse live split rows, refine presentation timing and fit the initial window to smaller displays.

## 1.0.24

[Release notes](https://github.com/ThatGuyMcd/DKR-R/blob/6df51d9d1924533e95fa8092358ed4fd001afb5d/docs/releases/1.0.24/RELEASE-NOTES.txt)

- Use a temporary Memory Pak at startup in expanded public lobbies so
  different controller settings no longer cause a Memory Pak mismatch.
- Show pending public joins in the desktop launcher with a cancel option
  and a timeout for unacknowledged requests.

## 1.0.23

[Release notes](https://github.com/ThatGuyMcd/DKR-R/blob/6df51d9d1924533e95fa8092358ed4fd001afb5d/docs/releases/1.0.23/RELEASE-NOTES.txt)

- Talk in expanded lobbies and keep chatting in game. A yellow ring around
  a driver's overhead picture shows when they're speaking.
- Keep public lobbies running when a join is cancelled during admission.

- Review the 13 custom karts before joining or spectating in Public Lobby 2
  or 3. Choose whether to keep a copy for offline play.
- Join public lobbies directly after any pack review. Ready up in the lobby.
  The service gives active connections more time to finish setup.
- Public Lobby 1 stays stock. Network compatibility with v1.0.22 is unchanged.
- Open Events beside Overlays in DKR-R Online to schedule sessions,
  RSVP, comment and get reminders. Quick Race
  sends a joinable alert to other signed-in players.
- Share time-limited Desktop and Web invites. Discord activity is opt-in.
- Choose Adventure or Tracks in game in expanded player-hosted rooms.
- Improve vehicle shadows on both US revisions. Apply the Side B Speedway
  handling fix automatically during ordinary offline play.
- Smooth online minimap badges and load the achievement sound asynchronously.

## 1.0.22

[Release notes](https://github.com/ThatGuyMcd/DKR-R/blob/6df51d9d1924533e95fa8092358ed4fd001afb5d/docs/releases/1.0.22/RELEASE-NOTES.txt)

- On desktop, choose a microphone in Sound and test its level privately for
  ten seconds. The meter sends no audio to other players.
- Race Voice fits under Lobby Chat. Each eligible public room has its own
  Compatibility Mode switch beside Join or below it in narrow windows.
- Quitting during the seven seconds after a Time Trial finish now saves
  exactly one input per completed update so the recording can be replayed.

Desktop and Web support expanded public lobbies and four-player Compatibility Mode for v1.0.20 and v1.0.21. Linux and Steam Deck include both modes in one AppImage.

- All three public lobbies use one Join button. In expanded play, choose
  Adventure or Tracks after character select. All doors are unlocked.
  Personal Adventure files stay separate.
- Each of the three public lobbies runs one race at a time. Older players
  can join a four-player game without interrupting an expanded race in progress.
  Player-hosted races can be listed publicly or joined with a private code.
- Thanks to leite-matheus, a player can now host an online JOINTVENTURE
  Adventure with two to eight drivers using matching expanded builds.
  Each driver has their own hub camera. The best finisher leads the next
  event. With eight humans, the last driver pilots the boss. Four drivers
  play each battle, egg or banana challenge while the others watch.
- In expanded races, a spectator and a connected driver can choose
  each other within 20 seconds to trade places. Both stay in the race.
  The driver becomes a spectator after everyone confirms the same frame.
  A vacant seat stays reserved during the reconnect window.
- Windows and Linux have optional stereoscopic 3D in Modern graphics
  for local single-player hardware rendering. Choose Side by side for
  a compatible display or Red/cyan for glasses. Adjust separation and
  convergence to taste. Rendering two views increases GPU load. Menus,
  online play, split screen and replay exports remain in 2D.
- Ordinary Adventure races with eight human drivers wait for all eight
  to finish before the award and return to the hub. Boss races and
  challenges keep their own win conditions.
- Fit to Window now places the race timer, counters and hub portrait
  inside each driver's own fullscreen view, keeping their proportions.
- In expanded Tracks and Adventure, shared profile pictures appear beside
  on-screen driver names, including in the hub. Drivers can use Race chat
  or Proximity in Adventure. Voice starts off.
- Public Lobby 1 stays stock. Expanded Lobbies 2 and 3 offer the approved
  13-kart pack for review. The Library checks this pack first and verifies
  each selected kart. Compatibility Mode uses stock rooms.
- Importing guest achievements needs your confirmation. A synced reset
  keeps your saves and blocks old device progress from returning.
- Desktop skips obsolete framebuffer snapshots when changing scene size.
- Host / Quick Join uses your profile name. Sign in with Discord to sync
  your achievements. You can import your own device badges and reset
  synced progress independently of your saves.
- Players can share individual public runs from the website leaderboard.
- Shared driver pictures appear on the minimap in expanded races and as
  small bubbles on the upper right of the Rankings portraits. Your own
  picture has a gold ring. Hidden or unavailable pictures use game artwork.
- Added optional voice for drivers in expanded races. Choose Race chat or
  Proximity, listen only, hold a key or controller button to talk, or enable
  an open microphone. You can adjust the volume or mute individual racers.
  Voice starts off. It stays out of replays and four-player compatibility sessions.
- Sync with Host now checks Library bundles for individual custom karts in
  expanded play and Compatibility Mode. Each selected kart and the prepared
  game resources must match. You can decline before downloading.
- Public Lobby 1 stays stock. Lobbies 2 and 3 can offer a curated pack in
  expanded mode. Check the pack label before joining.
- During busy frames, the launcher can skip a picture to give the simulation
  time to catch up. It still processes each game update.
- Improved validation of stock minimap markers during online play (#231).
- Imported music can keep its pitch when the final lap speeds up in offline
  races. The mixer falls back if a recording cannot be prepared (#232).
- Added an optional Top Four portrait display for offline racing (#233).
- Updated renderer build support, including the CMake prerequisite in #226.
- In a full eight-racer field, the last race winner controls the next track
  choice. The first selection and each driver's vehicle controls are unchanged.
- All eight human racers can finish before the results screen. The separate
  display camera and reduced copying keep simulation work off the display path.
- Spectators can watch an ongoing expanded session and request an open seat.
  A seat change waits for a safe handover. It does not restart the race.
- Sync with Host checks vehicle packs for the exact enabled cars. A pack
  can supply multiple karts in one download. Matching cached files are reused.
- The lobby keeps the connection active while it verifies and prepares mods.
  Character downloads run in parallel with a shared transfer budget.
- Full Game recordings include graphics settings for replay verification.
  New video captures move the input display and continue for about five
  seconds after the finish. The extra time does not change the leaderboard.
- The Mod Library website now lets you share a published race, lap or Full
  Game result by link. Standings are refreshed when the link opens.

- Race with up to eight players in player-hosted lobbies. With five or more, everyone sees their own racer full screen, with the single-player HUD and minimap.
- All eight players pick a character, modded ones included, and a vehicle. The game waits until everyone has confirmed. Rankings list every player.
- Minigames keep four players. Players 5 to 8 watch that one and race again after it.
- Added **Full detail**, a host rule that gives every racer the single-player models, scenery, draw distance and chase camera.
- **My racer fullscreen** now shows the other racers' names, uses the single-player HUD and copies far less memory per frame.
- Results, cup standings and the next race retain racers five through eight.
- GameCube adapters no longer cause mismatched starting states when desktop and browser players race together.

Thanks to leite-matheus for [#229](https://github.com/ThatGuyMcd/DKR-R/pull/229) and [#230](https://github.com/ThatGuyMcd/DKR-R/pull/230).

## 1.0.21

[Release notes](https://github.com/ThatGuyMcd/DKR-R/blob/6df51d9d1924533e95fa8092358ed4fd001afb5d/docs/releases/1.0.21/RELEASE-NOTES.txt) · [Joining an official race](docs/PUBLIC_LOBBIES.md#starting-an-official-race)

- Fixed an official lobby disconnect after the countdown when desktop and Web Launcher players started with different multiplayer music settings. Player-hosted games still follow the host's preference.
- Separated the network version from the package number. Compatible releases beginning with v1.0.20 can play together.
- Download up to four missing Library files in parallel, share verified progress with the host and log catalogue and transfer times. Continue checking every payload against the host's selection.

## 1.0.20

[Installation and patch notes](https://github.com/ThatGuyMcd/DKR-R/blob/6df51d9d1924533e95fa8092358ed4fd001afb5d/docs/releases/1.0.20/RELEASE-NOTES.txt) · [Online setup and invites](docs/ONLINE_MULTIPLAYER.md#starting-from-another-app)

### From Ready to Race to the starting line

- Fixed a crash that could happen when the game sent a command to a stopped audio voice before it had played its first sound. The fix covers both US revisions in ordinary play and Rollback.
- Rollback keeps audio in step during startup. Each player now starts the renderer once, after the game captures a local startup checkpoint. This removes the duplicate graphics setup we saw on Linux.
- While you wait for the host to start the game, you can see each racer's name, seat and **Ready** or **Loading** status when the host supplies progress. Hosts without that support show a general wait. You can still choose **Cancel**.
- Failed connections are cleared before you join again or create a lobby. If a start fails in a player-hosted room that stays open, you can retry there once everyone returns. Late or duplicate start messages can't restart the old attempt. The game also handles a stop request arriving as players return to the lobby.

### Sync with Host and the Mod Library

- Review the selection before downloading. **Sync with Host** rechecks installed mods and the local session cache. A complete match skips the Library request. Missing public releases come from the Mod Library, so the host no longer has to upload those files.
- DKR-R checks the downloaded archive and then verifies the content prepared for play. Progress separates data received from files that have passed verification. An interrupted Library download can retry once. Completed, verified items can be reused on the next attempt.
- If several mods fail, the launcher shows them together in a scrollable list. For a private or unlisted mod, install the exact release locally or ask the host to disable it. You can keep downloaded mods for offline play. New copies start disabled.
- Preparing a hosted game checks several cached files at a time. Changing characters can reuse verified music for unchanged tracks. A first launch or restart still needs more work.
- Updated the download consent prompt in all 11 launcher languages.

### Track imports, Magic Codes and custom arenas

- Closing the launcher or starting the game waits for active import dialogs to finish. Library and manual track installs take turns so they can't replace the same folder at once.
- If an interrupted update leaves a track missing, the next scan can restore its last valid copy. DKR-R cleans up abandoned extraction folders and reports malformed track descriptions as import errors.
- You can import a Track Lab ZIP containing a complete `.dkrmap` folder. Keep the manifest and the assets it references together.
- Offline Magic Codes can read a catalogue containing both races and arenas without losing course IDs. Trophy cups still use races only.
- Player-hosted lobbies can prepare Track Lab battles, banana challenges and egg challenges. The launcher lists incompatible boss levels and other unsupported scenes together so you can turn them off. Official Lobbies keep the stock game.
- Legacy mod authors can put matching patches under `us.v77/` and `us.v80/` in one ZIP. The installer checks the US originals you've added in Play and prefers US v1.0 if both are available. A single-edition patch still needs the original its author used. The launcher tells you when you need to add it.

### Joining friends from another app

- `DKR-R --online-host` creates a lobby using your saved settings and copies the code. `DKR-R --online-join XXXXX` requests a place using a five-character code. Use one option at a time without a ROM argument. The launcher waits up to 60 seconds for the connection and ROM to be ready. Normal approval and mod checks still apply.
- **Copy invite link** creates a ten-minute link to share privately in Discord or another chat. Opening it in DKR-R needs the companion website and optional desktop registration. The handler can pass the request to a launcher that's already open. The lobby code continues to work separately.

### Controllers, Linux and display

- Switch Pro and Joy-Con face buttons now follow the printed Nintendo letters across SDL2 and SDL3. N64 and GameCube mappings keep their existing behaviour.
- Resizing the window updates the HUD even when the overlay is closed. The macOS source also refreshes controller input and focus after wake.
- On Linux, Automatic graphics can choose CPU Only before starting the renderer when Vulkan reports only software devices.
- Startup logs distinguish waiting for other racers from a lost connection and record retries, cancellations and rejected controller input. Repeated ROM cache messages are quieter. Linux crash reports include the signal code, thread name and executable offsets to help narrow down faults. If the system lacks the usual stack-reading call, the reporter can still check a small part of its own stack for possible callers without logging raw stack data.

### Release engineering and contributor notes

- Added both US audio fixes through the guest hook pipeline. The existing Rollback compatibility identifiers are unchanged. The launcher still checks the selected revision, mod contents and rules before admission.
- Added a test controller for arena sessions and coverage for stopped audio voices, interrupted track replacement, catalogue handling, invitations, controller labels, connection recovery, Library sync and Linux crash context. The Windows updater tests retry writing temporary fixtures if the launcher is still releasing them.
- Updated the GitHub homepage, including the four navigation buttons, the download table and the Japanese offline compatibility wording. Refreshed platform, controller, Online, update and troubleshooting guides, the packaged README and Linux release metadata. Modding SDK 2.1 is unchanged.
- See [earlier validation records](https://github.com/ThatGuyMcd/DKR-R/blob/6df51d9d1924533e95fa8092358ed4fd001afb5d/RELEASE-VALIDATION.md) for what was exercised and the remaining device and arena coverage.

Thanks to **donkeyhigh** for the host and join options in [#222](https://github.com/ThatGuyMcd/DKR-R/pull/222) and **actuallyitsnathaniel** for the controller, wake and HUD work in [#87](https://github.com/ThatGuyMcd/DKR-R/pull/87) and [#88](https://github.com/ThatGuyMcd/DKR-R/pull/88). We've adapted those contributions for this release.

## 1.0.19

### DKR-R Online

- Join three official lobbies under **Open lobbies → Public**. Ready racers enter a countdown for server selection and startup. Official sessions start with a completed save and leave personal Adventure slots alone.
- Use the same player-hosted lobby codes and Rollback sessions across compatible desktop and Web Launcher clients. Sync friends through the signed-in account and reuse verified local content during **Sync with Host**.
- Improve input sampling when a correction spans the next input deadline. Reuse validated audio work and avoid redundant presentation after a rewind.
- Reduce snapshot copying on Windows and Linux. Linux can track modified memory pages on supported systems and falls back to a full comparison when needed.

### Graphics

- Offer **CPU Only Software Rendering** at 1× or 2× and **GPU Assisted Software Rendering** at up to 8× on compatible devices. Both use Accurate mode. Hardware Accurate supports up to 4×.
- Bundle the Windows CPU Vulkan driver. On Linux, detect missing Mesa Lavapipe support and offer installation help where available.
- Find the performance overlay under **Graphics → Game display** in both modes.
- Fix an Intel Iris Xe Vulkan crash during the enhanced-water title sequence. Reuse graphics pipelines and prepare texture replacements in the background.

### Launcher, texture packs and Replay Theatre

- Fix Rice texture imports to Windows paths containing non-ASCII characters.
- Reuse ROM checks in the launcher, improve Play layout spacing and centre the Speedrunning welcome window.
- Compress and write replay snapshots in the background, reuse buffers during playback and trim repeated save and audio work.

### Authoring and builds

- [Track Lab 0.2.1](tools/blender/CHANGELOG.md) adds a collision view, face controls and a check for geometry that could create invisible walls.
- The macOS build workflow verifies a pinned ccache download. This release provides Windows and Linux downloads, including Steam Deck.

See the [release notes](https://github.com/ThatGuyMcd/DKR-R/blob/6df51d9d1924533e95fa8092358ed4fd001afb5d/docs/releases/1.0.19/RELEASE-NOTES.txt) for installation and compatibility.

## 1.0.18

- Open installed Custom Magic Codes from the in-game Magic Codes List. See which codes are active and edit their settings without leaving the game.
- Keep Adventure boss playlists attached to the race entered through the boss door, including when the introduction plays first or the song loads after the race music starts.
- Add Custom Soundtracks 1.3.0 for original courses in Track Select and offline Adventure and Adventure 2. Course playlists also work in Silver Coin Challenges, Trophy Race legs and supported challenge arenas.
- Choose separate playlists for Timber's Island, all five world hubs, and ten boss races, including the four rematches and both Wizpig races.
- Update the Modding SDK to 2.1 with the Custom Soundtracks source and guide. Retain API 1 and API 2 compatibility.
- Race your personal-best ghost or the run you just finished from the Time Trial finish card, and watch the lap you lost most time on.
- Take the wheel from a paused replay for unranked practice against your recorded ghost.
- Complete controller-first ROM setup and sign in with Discord on another device.
- Show actionable graphics startup errors with detected hardware, the startup stage and copyable details. Check framebuffer upload, handle Direct3D 12 allocation failures safely, and protect texture replacement references and presentation state.
- Check CPU support before starting the x64 signal processor and validate SDL3 input state before reading it.
- Play the Japanese v1.0 ROM offline. Keep European play paused and preserve its files. Keep host-sync ROM copies out of Play.
- Retry older Full Game replays at their first gameplay checkpoint.
- List custom challenge arenas in Track Select and give them a Track Lab preview flight.

See the [release notes](https://github.com/ThatGuyMcd/DKR-R/blob/6df51d9d1924533e95fa8092358ed4fd001afb5d/docs/releases/1.0.18/RELEASE-NOTES.txt) for details.

## 1.0.17 — 2026-11-28

- Add Casual Gameplay and Speedrunning launch actions side by side, plus Discord sign-in and a persistent session option.
- Add the Speedrunning guide, guided tour, scoring explanation and personal standings. Show eligible PB and posting actions in Last Run immediately.
- Add Full Game Replay Theatre controls and input display. Start either replay type after a short buffer and prepare frames as needed for seeking.
- Recover from an online checkpoint crash, report graphics launch failures in the Launcher and fix Direct3D sprite seams.
- Fix Linux AppImage update restarts and make Quiver-managed installations update through Quiver.
- Accept ranked submissions from compatible ports. Restore verification compatibility for older All Trophy Races recordings.
- Add the community homepage, news moderation and search, expanded profiles, mobile navigation and optional push notifications.
- Add public MP4 downloads, video queue progress and ETA, and improve the website online count on mobile.
- Expand tooling tests and static analysis coverage.

See the [release notes](https://github.com/ThatGuyMcd/DKR-R/blob/6df51d9d1924533e95fa8092358ed4fd001afb5d/docs/releases/1.0.17/RELEASE-NOTES.txt) for details.

## 1.0.17 playtest 7 — 2026-11-28

- Watch Full Game runs with the Replay Theatre controls, controller input viewer and split markers.
- Start single-track and Full Game replays after a short buffer. Seek ahead as frames become available or back to cached frames.
- Allow ranked submissions from compatible macOS, iOS, Android and Linux ARM64 ports.

## 1.0.17 playtest 6 — 2026-11-27

- Sign in with Discord from the Play tab and choose whether to stay logged in.
- See your Discord picture, display name and ID next to the launch settings.

## 1.0.17 playtest 5 — 2026-11-27

- Fix the Linux AppImage restart during an in-app update.
- Direct Quiver-managed installations to the update in Quiver Launcher.
- Include the release tag in Linux asset names so Quiver replaces older AppImages.

## 1.0.17 playtest 4 — 2026-11-27

- Offer the Speedrunning tour from the first-visit welcome.
- Add Discord sign-in and personal leaderboard stats to Getting Started.
- Move the points explanation into Getting Started.

## 1.0.17 playtest 3 — 2026-11-27

- Add a getting-started guide and a guided tour to Speedrunning.
- Refresh Last Run after a recording finishes so the personal-best badge and posting action appear when eligible.

## 1.0.17 playtest 2 — 2026-11-27

- Put Start Casual Gameplay and Speedrunning & Leaderboards together in the pinned Play bar.

## 1.0.17 playtest 1 — 2026-11-26

- Recover safely from invalid racer checkpoint distances during online races.
- Check graphics compatibility on Play and keep the Launcher available when graphics startup fails.

## 1.0.16

- Add Speedrunning, ranked verification, replay theatre, prepared ghosts,
  automatic splits, overall standings, record history, review and hosted videos.
- Add public lobbies and portal activity. Improve direct inputs, host handover,
  spectator recovery and rollback presentation.
- Add independent Cloud Saves, the save indicator and a redesigned Save Manager.
- Add Badge Gallery, compact Play settings and Speedrunning loading transitions.
- Integrate contributor work on custom levels, checkpoint capacity, controllers,
  water, road wheels, relay, build tooling and tests.
- Allow rollback self-tests to race a Track Lab course and report the number
  of checkpoints loaded.
- See the [release notes](https://github.com/ThatGuyMcd/DKR-R/blob/6df51d9d1924533e95fa8092358ed4fd001afb5d/docs/releases/1.0.16/RELEASE-NOTES.txt) for details.

## 1.0.16 playtest 5 — 2026-11-25

- Browse Achievements in the Badge Gallery with search, filters and individual
  badge details.
- Use the standard launcher tabs in Save Manager. Progress shows every editing
  tool, including the Max Out actions. Files groups transfer and recovery tools.

## 1.0.16 playtest 4 — 2026-11-25

- Put Adventure slots beside the editor in Save Manager for both Vanilla and
  Modded saves. Keep Progress, Unlocks, Records and Files in a single workspace.
- Keep Apply Changes and Discard Changes visible while the editor scrolls.
  Vanilla and Modded saves keep separate drafts, backups and Cloud Saves slots.

## 1.0.16 playtest 3 — 2026-11-24

- Give Speedrunning Options its own tab under Runs. Arrange related settings
  across the available width and show HUD changes over an Ancient Lake
  gameplay screenshot.
- Enable Cloud Saves for signed-in players. The Play tab can turn sync on or
  off beside the active save. Select the cloud icon to sync and check its status.
- Use the cloud save when devices diverge and keep the replaced copy in local
  save history. A device can upload progress made from the current cloud save.
- Refresh Cloud Saves before a new Online lobby chooses its save. Sync again
  when returning to the launcher, including hosted progress in an open lobby.
- Show a brief Saving Progress indicator after a game save. Send changes to
  cloud-synced saves in the background once the local write succeeds.
- Give Session Mods its own Adventure save and sync it separately from Vanilla.
  Existing Adventure progress stays in the Vanilla save.

## 1.0.16 playtest 1 — 2026-11-17

- Bring our online work onto the latest contributor code. Keep the upstream
  source layout, cross-platform compatibility checks, relay support, shutdown
  fixes, settings work and Track Lab improvements.
- Send racers' inputs directly to one another when that route is available.
  Keep the host route for recovery. Spectators stay outside the racing input
  path, including in a full lobby with four racers and eight spectators.
- Show a suggested host from measured connections. Let the host offer ownership
  to another member without closing the lobby. The new host must accept, and
  every member must finish the transfer before the next game starts. Controller
  seats and the original online save owner stay the same.
- Keep usable pictures during ordinary rollback corrections and measure input
  lateness against forward progress. Auto delay also takes replay cost into
  account, to avoid repeatedly removing the delay that a slower machine needs.
- Mark window-matched resolution as recommended. Keep explicit rendering
  preferences and the existing launcher layout.
- Keep the Linux Wayland fallback and package closure checks. Fix Windows test
  portability for long cache paths, separate temporary drives and path separators.

## 1.0.15 — 2026-11-08

- Replace the added Player Select footer with native colourful names for selected
  custom characters. Upper-row names sit above their heads and lower-row names
  below their feet. Support up to four players and shared selections. Bound
  long names and model projections to their stage slots so labels do not randomly
  disappear while browsing or between launches.
- Extend the new-save initials keyboard's drawing area across widescreen views.
  Selection, initials and save handling keep their existing behaviour.
- Remove the extra opaque background inside Play so it matches the shared panel.
- Isolate Windows and Linux open/save/folder dialogs in a private helper. A
  dialog crash, failed response or timeout now returns an error instead of taking
  down the game process. Keep Unicode paths, cancellation and owned-file cleanup.
  The Linux helper uses the host GTK/GIO stack without changing the game's loader.
- Improve crash diagnostics with fault addresses, instruction offsets and
  matching binary identities. Preserve useful offsets during log redaction and
  fix a Windows race when saving crash-report consent. The supplied graphics
  startup and Linux gameplay crashes remain unresolved; these changes improve
  diagnosis and dialog containment rather than claiming to fix every crash.

- Fix getting stuck on Start Game when navigating Play with a controller. Show
  its scrollbar only when needed, against the panel edge. Keep the left stick
  out of the sidebar navigation switch, remove the Session Mods tooltip and
  extend the Save Manager draft bar to the panel edges.

- Keep Start Game visible in a compact bar at the bottom of Play while the
  settings and Community Spotlight scroll above it. The footer fills the panel
  edges, with a narrower, centred button. Select it when Play opens
  with a ready ROM. The launcher and in-game overlay share the same layout.

- Tidy each successful Mod Library install as soon as it finishes. Verify the
  installed copy before clearing its download and preparation files; keep saved
  editions and recovery backups. This only checks the completed package and
  works independently of the once-per-launch cleanup setting.

- Run automatic cleanup once per application launch. Artwork and install events
  no longer schedule repeated checks. Cleanup continues during gameplay using
  low-priority, paced work and interruptible checksum reads. Active online files
  stay pinned while unrelated cleanup continues; progress retains cleared totals.

- Added background storage maintenance and shared About/Support storage controls.
  Verified installed downloads, redundant preparation, stale owned staging and
  bounded artwork/online caches no longer accumulate indefinitely. Current and
  previous mod recovery, saves, ROMs and installed content are protected. Manual
  controls preview cleanup, trim unreferenced history and remove old original
  crash dumps. See [storage](docs/STORAGE.md) for retention and recovery rules.

- Keep fractional elapsed time in the shared spectator transfer budget. Frequent
  network-pump calls no longer discard refill credit; bandwidth/burst limits
  stay unchanged. Added a high-frequency pumping regression check.

- Hosts can edit settings from the open lobby and in-game overlay. Prediction
  window and automatic/manual input delay update during the current game while
  retaining existing rollback history and immutable inputs. New spectator joins
  can be closed without removing existing viewers. Player capacity, menu control
  and replay changes made during play apply on return to the lobby; development
  mode keeps its existing new-lobby consent and save requirements.
- Spectators buffer confirmed playback, pipeline history
  independently of acknowledgements and share a bounded background allowance.
  Late spectator checkpoints copy the retained confirmed frontier without
  suppressing live racing ticks. Qualification is recorded in the playtest notes.
  Fresh snapshots preserve existing viewers' history; normal shutdown no longer
  reports a send-queue failure when it races a final simulation pulse.
- Prevent an idle secure WebSocket ping from re-entering the TLS send lock and
  hanging connection shutdown. Keep ping/pong and dead-connection detection.
- Capture rollback checkpoints into reusable full-image
  slots within the existing memory budget, avoiding repeated delta construction
  and full-state copies. Large state contracts keep the bounded paged fallback.
- Auto client pacing uses authenticated host simulation progress independently
  of changing input lead, including fresh reports that the host is holding still.
- Negotiate a bounded ICE datagram route for sealed racing
  inputs and repairs, with the existing WebRTC path retained as fallback. Keep
  delayed heartbeat probes long enough to measure round trips over one second.
- Correct client clock drift gradually after a hitch,
  bound unsent live input, batch historical repairs and replace obsolete
  progress/receipt reports without changing immutable input history.
- Fresh profiles use Auto input delay with a one-frame starting lead and a
  fourteen-frame prediction window. Saved host preferences are preserved.
- Keep analogue stick/pedal values fresh while retaining
  queued button edges, reject isolated delivery outliers in Auto delay, and avoid
  treating confirmed menu/resource waits as race input-delay feedback.
- Service short rollback replays in bounded slices and record separate executed
  tick costs, replay work, network, confirmation, presentation and scene waits.
- The reported missing vanilla online car textures and other racers' road wheels
  remain under investigation. Network waits are reduced, not eliminated; physical
  Steam Deck Wi-Fi and separate-machine acceptance remain necessary. See the
  release validation record for exact final-build coverage.

## 1.0.14 — 2026-11-04

- Manual Play now fades into the shared Starting Game screen with inline mod
  preparation. Initial online verification uses the same logo/clouds/caption
  presentation in the game renderer, fading away after the first ready frame.

- Linux launchers now request GPU acceleration by default, with separate SDL
  launcher and Vulkan game windows at renderer handoff. Accelerated launchers
  bypass CPU panel rasterisation; failures retain a logged software fallback.

- Added one-time, saved consent for automatic crash reports with a shared
  About/Support switch, redacted log snapshots, separately opted-in raw dumps,
  bounded offline retries and a private Discord relay. Uploads pause during
  gameplay; disabling reporting removes unsent reports and retains originals.
  Privacy copy explains that redaction and memory dumps cannot guarantee anonymity.

- Replaced automatic startup's plain screen with the circular Recompiled logo,
  scrolling launcher clouds and an intro-style translucent caption. Mod launch
  preparation appears inline, with measured batch progress and a compact Open
  Launcher button; cancellation and actionable error recovery are retained.

- Added aspect-specific render resolutions, including rendering above the monitor's
  resolution, with shared camera/HUD handling and migration of older settings.
- Added a saved Session mods switch in Play. Vanilla sessions bypass installed
  content without changing individual selections; running sessions stay frozen.
- Added bounded KDE/system regional-format fallback for seasonal themes when
  Steam Deck Gaming Mode supplies a generic C locale.

- Added a saved Skip launcher option below Portable mode, editable in the
  in-game Play overlay. Automatic startup keeps normal mod/save preparation
  and returns to the launcher on missing content or preparation failures.
  Sidebar navigation now has a centred switch with LB/RB and D-pad icons;
  only the selected icons glow yellow.

- Fixed the native road-wheel lighting path for custom racers using the
  original car. The four tyre sprites follow the racer's light and physical
  orientation, with scoped colour restoration and unchanged transparency.

- Fixed custom-car lighting: prepared surface normals and per-racer light
  samples now drive shading and environmental colour in every view. Texture
  tiling preserves interpolated normals; fog stays separate from opacity.
  Existing packages, seating, wheel animation and vehicle physics are kept.

- Added a saved Language dropdown below Portable mode in Play, shared by the
  launcher and in-game overlay. Automatic follows the system UI language;
  explicit choices apply immediately without changing ROM language, regional
  holidays, controller bindings, mods or the online session. Initial Latin and
  Cyrillic translations are test drafts awaiting native-speaker review.

- Fixed controller navigation in both sidebar modes: the left stick moves
  between page elements and the right stick scrolls, in the launcher and overlay.
  Modal dialogs keep their own scrolling and gameplay/capture inputs stay separate.
- Matched the Search, Status and Sort controls across Tracks, Characters,
  Custom Magic Codes and Vehicles. Vehicles now has On/Off filtering and name
  sorting. Duplicate review sits in a padded results row below the search.
- Moved Mod Library keyboard buttons beside their textboxes, including searches,
  reviews, comments and submission forms, in the launcher and overlay.
- Matched the launcher and in-game overlay pages, including Play, About and
  full-width Installed Mods. Unavailable actions stay locked while playing.
- Kept the legacy ROM notice above Spotlight in Textures too, and aligned
  Import Mods with the Library's orange header buttons.
- Centred Ready to race and added a labelled save indicator for vanilla,
  modded and online progress. The overlay identifies the running session's save.
- Added a saved sidebar navigation switch for LB / RB or D-pad. D-pad sidebar
  mode leaves the stick to navigate the page on the right.
- Added seasonal hover patterns and brought the corner decorations to the
  overlay, keeping the existing automatic region and calendar detection.

- Removed Browse and Inspect from Mod Library. The grid is now its only browse
  view, with search, keyboard and sorting controls aligned in one row.
- Centred the sidebar's page buttons and anchored Restart and Exit at the bottom.
  Renamed Mods / Hacks to Installed Mods in the launcher and in-game overlay.
- Removed the Texture Packs and Texture Dumping disclosures. Both sections now
  show their controls as soon as Textures is opened.
- Added a holiday greeting between Play and Check for updates when a calendar
  event is active. It follows the automatic regional theme.
- Replaced the seasonal corner icons with the approved rendered artwork.
  The atlas is loaded once per launcher renderer, with no live 3D rendering.
- Made launcher themes follow the computer's region and local date. Removed
  Launcher appearance from About; old manual theme choices no longer override it.
- Matched Controls' five section tabs to My mods, including the lettering,
  selected state, controller focus and wrapping on smaller screens.
- Shortened Mod Library cards, with two-line titles and up to six per row.
- Moved Achievements and Save Manager from the sidebar into Play, using orange
  buttons at the bottom of the ROM area. Both remain available in the overlay.
- Moved Community Spotlight above Ready to Race and rounded the artwork itself.
- Kept Spotlight above every Mod Library page's tabs, with full-width pages
  and smaller cards matching My mods. Refresh and Website use orange signs.
- Moved Textures into Mods / Hacks between Magic Codes and Track Lab.
- Shortened enabled mod card labels to ON.
- Tidied up Play so the ROM and offline launch options share one card.
- Added the website's rotating featured mods to Play and Mods / Hacks.
- Added page and section fades throughout the launcher, including vehicles.
- Matched Mod Library's heading and section buttons to the rest of the launcher.
- Added per-player controller feedback settings, finite left/right tests and
  output diagnostics. Enhanced feedback adds separate racing effects, optional
  DualSense resistance/lights and touch shortcuts. Native Deck patterns and
  USB waveform haptics are opt-in experiments for this test build.
- Fixed a launcher crash when opening Mods / Hacks after moving Mod Library
  to the sidebar. The tab drawing loop now uses the actual number of tabs.
- Mod Library now has its own sidebar button above Mods / Hacks in the launcher
  and in-game overlay. Renamed Mod Store to Mod Library; the mods are free.
- Moved the analogue driving bindings, live input bars and calibration into
  the Custom Magic Code's Details. Pick your local player there. Existing
  settings are kept, including when using an online session copy.
- Removed the duplicate CRT filter section from Textures. All its controls
  are in Graphics > HUD & effects, with your existing settings kept.
- Added seasonal launcher themes using the original clouds, with larger corner
  icons and subtle effects. Themes follow your computer's region and local date.
- Added an optional Analogue Acceleration & Braking mod. RT and LT can now
  control how much accelerator and brake you use, with separate bindings,
  calibration and live input bars for each player. Works online too.
- Added Look behind to Graphics, with a controller binding in Controls.
  It works offline and online without ModernCamera++.
- Added the full CRT filter controls to Graphics > HUD & effects.
- Made DKR colours much brighter. The turquoise water now stands out more,
  while reflections and the Current HD option keep their existing settings.
- Added a DKR colours water style with brighter turquoise water and softer
  highlights. Full HD reflections stay in place. Current HD is still available
  in the water settings, and reflection quality stays separate from the style.
- Added a ROM requirement notice to Mods/Hacks and the Mod Library. Some legacy
  .xdelta mods need US v1.0 to install; v1.1 can stay selected for playing.
- The Mod Library is now available in the in-game overlay too.
  Downloads queue for the launcher so installed mods stay fixed while playing.
- Added the website's download counters and comments to the Mod Library. Players
  can post, edit, delete and report comments using the same Discord account.
  Star ratings and reviews stay separate. Launcher download attempts now count
  towards the same totals, without counting cached files or retrying resumes twice.
- Fixed water asset lookups rebuilding when rollback corrects a frame. Real
  track changes, texture pack changes and missing texture recovery still work.
- Fixed stale water selections surviving a texture cache being recreated at
  the same address after leaving a session.
- Fixed idle overlay refreshes being queued between fresh online race frames.
- Online races retain the last completed GPU picture if the next target is
  unavailable, instead of flashing an unfinished native framebuffer image.
  Owned presents use their own captured targets rather than newer shared history.
- Bound the current fullscreen policy to the compiled renderer, including
  battles and minigames. Shared menus and cutscenes keep their normal view.
- Added online frame timings and fullscreen diagnostics without GPU drains.
- Prepared matching Windows x64 and Linux x86_64 AppImage v1.0.14 Beta 2 builds.
- Added companion-download search, persistent download badges, player comments,
  a 30-second featured-mod carousel and launcher-style fades to the mod website.
- Moved the connection check and invite buttons to the right of the lobby.
- Everyone can see their own ping and the other players' ping to the host.
  Readings update live, include selected proxy routes and clear when stale.
- Prepared matching Windows x64 and Linux x86_64 AppImage v1.0.14 Beta 1 builds.
- Reworked Dynamic Input Delay to favour more responsive controls. Delay is
  adjusted per player using actual input delivery and correction cost. Cheap
  rollback no longer keeps the whole lobby at a higher input delay.
- Added input response timings to help separate buffering, simulation work
  and renderer submission when checking online performance.
- Fixed profile pictures flickering back to initials when the image cache fills.
  Ready pictures no longer draw the initial underneath, including when dimmed.
  Compatibility Mode client cards also resolve the right picture and friend controls.
- Fixed client lobby cards staying on Checking Route. Route labels now use the
  host's current player slots when the lobby payload has no peer IDs.
- Tidied the chat entry so the keyboard button sits beside the message box.
  In-game chat stays hidden until a message arrives or the chat key is pressed.
  Recent messages disappear after eight seconds, with a small key hint.
- Fixed closing the Linux launcher while its update check is still starting.
  Background update work now finishes before process-wide TLS cleanup.
- Fixed online startup recovery when a client misses the final start message.
  Verified clients can receive early input while they wait for the release.
- Fixed live input getting held behind old queued work. Proxy routes now give
  gameplay its own bounded turns and fall back when useful delivery stops,
  even if the connection still answers ping checks.
- Dynamic Input Delay now measures how long input is blocked, including when
  the game is waiting at the same frame. Connection recovery stays separate.
- Session mod downloads use measured progress to adjust their transfer window
  and retry timing. Larger preparation batches share verified ROM data where
  there is enough RAM and disk space. Existing cache reuse stays in place.
- A different version of an installed Track Lab course can be kept as an
  inactive copy without replacing the user's existing course.
- Bounded repeated rendering diagnostics and added per-player input progress
  to the logs to make any remaining connection stalls easier to track down.
- Added lobby text chat beside the player cards and a compact in-game feed.
  Racers and spectators share the same conversation. Includes an on-screen
  keyboard, a changeable chat key, local mute controls and delivery retries.
- Lobby player cards now show Direct or Via the other player's name, with live
  updates for the host and clients when a connection route changes.
- Fixed the proxy test build closing before the launcher opens. Added a startup
  regression check that also covers closing the application.
- Added optional one-hop proxy connections. The host can allow them, players
  can volunteer their device, and the launcher measures each route before using
  it. Direct connections stay available if the proxy stops helping.
- Connection diagnostics now show direct and proxy timings. Dynamic Input Delay
  uses the selected route's full round trip.
- Fixed vanilla online Track Select stopping when no custom track menu is active.
- Other lobby members can see players downloading and preparing session mods.
- Dynamic Input Delay keeps checking racing connections during gameplay. Manual
  delay is still available when it is switched off.
- Fullscreen racer view now supports Battle, Treasure and Eggs minigames too.
- Profile pictures and lobby friend links now finish syncing while you are in
  a lobby. Failed background saves retry, and renewed friend links are refreshed.
- Keep the account's saved picture and sharing choice when linking a launcher.

## v1.0.12 Release Build — 26 October 2026

I've focused on modded lobby joining and made the Online menus easier to use.

- More capacity for session mods and the initial checkpoint, fewer chunk flushes,
  a bounded prepared-content cache and clearer join timings.
- Fixed newer character/vehicle menu callbacks being refused online. Reliable
  racing input has its own lane, with the existing repair and ownership checks.
- Closing a lobby immediately retires its directory entry while keeping Online
  connected. Terminal connection failures also retire the hosted entry.
- Character portraits, compact friend cards, Add a friend above Search and
  friend requests from eligible lobby player cards.
- A shared profile header and display name for Online, friends and the Mod Store.
  Custom PNG/JPG pictures, optional Discord name/image import and picture sharing.
- Tidier lobby summary/visibility controls and account settings, with readable
  name fields and no duplicate Discord username or review/request buttons.
- Linux/Steam Deck remembered sign-in when a desktop keyring is unavailable.
- Live offline FOV adjustment, including paused races, with the corrected guest
  register handling. Existing online restrictions stay.
- Windows updater log handoff and better session diagnostics.
- Fixed installed Store mods returning to Needs Attention after restarting.
  Existing completed entries are recovered without downloading them again.
- Integrated the patch guardrail setup and follow-ups from PRs #76–#78. The full
  source consolidation remains separate.
- Updated current guides and prepared Windows x64, both Linux AppImages and the
  matching Steam Deck download with signed update metadata. No Android/Apple build.

The earlier memory, HUD, water, custom-car and spectator fixes stay. Saves, mods
and settings can stay too. Everyone in a lobby needs the complete v1.0.12 package.

## 1.0.11 — 25 October 2026

This update is mainly about the memory issues and missing HUD elements
people have reported. I've kept the launcher design and the v1.0.10
Online fixes in place.

- Added expansion RAM headroom to the normal game heap, keeping its upper guard.
- Added safer allocation failure handling and useful HUD memory diagnostics.
- Protected graphics data before it waits in the game scheduler.
- Kept queued water animations consistent, with bounded cache recovery.
- Added the larger textures and explicit driver seating in updated .dkrkart cars.
- Updated the guides, Windows/Linux builds and signed auto update files.

Windows x64, Linux x86_64/ARM64 and Steam Deck are included. Android,
macOS and iOS are skipped. Saves and installed mods can stay.


## 1.0.10 — 25 October 2026

This update is mainly about Online stability. I've kept the current launcher
design and brought the accepted playtest.4 fixes into the release.

- Fixed modded lobby preparation getting stuck and improved verified cache reuse.
- Added clearer join progress, Retry Join and Copy Join Diagnostics.
- Fixed races failing to start when spectators were in the lobby.
- Fixed spectators getting a black screen and no audio during custom races.
- Fixed matching downloaded mods conflicting with existing offline copies.
- Tidied up Open Lobbies, keeping more space for the lobby list.
- Kept the earlier Track Select custom-music fix and existing online safeguards.
- Updated the guides, Windows/Linux packages and signed updater metadata.

Windows x64, Linux x86_64/ARM64 and Steam Deck are included. Android is no
longer supported; no new macOS/iOS downloads are included. Use matching
complete v1.0.10 packages for Online. Saves and installed mods can stay.


## 1.0.9 — 24 October 2026

- Add worldwide Public/Friends lobby browsing, distinct signed-in account counts,
  shared Discord sign-in and Private/Public hosting to the existing launcher.
- Keep private rooms out of public lists; preserve host approval, friend/code
  admission, role/capacity checks and verified mod/save preparation.
- Add the private website/API directory for discovery and admission. Existing
  peer transport/Rollback runs gameplay; FTP mod uploading is unchanged.
- Retain up to four racers/eight spectators, spectator cameras and confirmed
  host-approved swaps. Running-spectator directory entry is separately gated.
- Offer Rollback as the public host mode, removing the old backend selector.
- Add the shared connection Scoreboard with separate racer/spectator grades.
- Retain countdown/start, checkpoint-clock, party departure and lobby-return
  repairs; preserve approved preparation across benign account/roster refreshes.
- Add custom .dkrkart cars, native Track Select picking, CPU choices, reviewed
  seating/wheel/LOD handling and Store Vehicles installation/update/repair.
  Hover/plane exports remain reserved; custom cars do not change handling.
- Add 94 local achievements, explicit existing-progress recognition, pinned
  goals and safe progress import/export, without account synchronisation.
- Add installed-content texture export, live capture, dump browsing and starter
  replacement packs, preserving edited Working files on re-export.
- Retain SDK 2/API 1 compatibility, shared personal saves, isolated online/dev
  progress, Camera++, previous presentation fixes and the Windows memory fix.
- Retain merged upstream track-ID safety/failure-safe imports, saved graphics
  preset display and reviewed TLS integration.
- Preserve website batch entry, image clear/reset, five automatic upload retries,
  FTP file usage filters and the Vehicles label with stored category ID `legacy`.
- Rebuild Windows x64, both Linux AppImages, Steam Deck and Android ARM64. APK
  versionCode is 1090001 with the original signing identity. Linux ABI requirements
  are GLIBC 2.38 and GLIBCXX_3.4.32. New Apple packages were not built in this pass.
- Refresh current guides and release/signing instructions; preserve dated records
  and separate static build verification from physical-device acceptance.

## 1.0.8 — 20 October 2026

- Fix Windows startup committing the 4 GiB guard/address reservation.
- Commit only the existing 512 MiB usable RDRAM; leave 3.5 GiB guarded.
- Log the failed allocation phase, Windows error, requested sizes and memory
  availability instead of the old generic allocation message.
- Preserve the accepted 1.0.7 water/source composition, saves, SDK and mods.
- Rebuild Windows, Linux x86_64/ARM64, Steam Deck and Android ARM64.
- Keep the existing Android signing identity and use version code 1080001.

## 1.0.7 — 20 October 2026

Back up your data and keep the complete package together when updating.
Everyone in an online lobby needs a matching compatible release.

A. CUSTOM MAGIC CODES AND SDK
  1. Import executable Custom Magic Codes through Mods / Hacks as .nrm packages.
  2. Explicit code permission, enabled state and per-package generated settings.
  3. Supported native hooks/calls, typed game services and execution budgets.
  4. Deterministic host-owned settings and code-mod admission online.
  5. API 2 is additive; existing API 1 mods are not forcibly converted.
  6. SDK 2 module/capability queries, stable handles and stale-scene rejection.
  7. Entity/racer inspection, typed/batched edits and supported overrides.
  8. Scene/lap/checkpoint/item/result events and explicit queue overflow.
  9. Static ray/sphere collision queries and route/checkpoint inspection/editing.
 10. Supported scene/weather/audio/race operations with lifecycle/authority gates.
 11. Published controller-friendly tools UI, ordered actions and live settings.
 12. Opted-in cross-mod setting changes, not unrestricted control over other mods.
 13. Read-only symbol/memory inspection within the admitted contract.
 14. Debug lines/boxes/labels, bounded documents/workspaces and source maps.
 15. Scaffolding, package inspection and relocation-safe authoring tools.
 16. Corrected local/split relocation handling and Dev Menu startup/save seeding.
 17. Separate SDK ZIP and one current Modding Bible in TXT, HTML and PDF.
 18. Clear limits: not arbitrary host code, private engine writes or unrestricted
     ROM execution. Unsupported operations remain unavailable, not guessed.

B. EXAMPLE MODS AND CUSTOM TROPHY RACES
 19. Custom cups below Custom Tracks, without replacing stock trophies.
 20. Six-column custom-track rows, custom cup rows and named validation errors.
 21. Choice of tracks, per-round laps/vehicle and ordered/shuffled lineups.
 22. Cups / full-width Lineup / Share screens, single-line round controls.
 23. Controller navigation, on-screen text entry, bounded nested modals/buttons.
 24. Automatic track-catalogue refresh when opening the mod's details.
 25. Data-only cup import/export/sharing; receiving a cup does not invent or
     automatically install missing track assets or grant code permission.
 26. AI & Boss Difficulty sample, plus the separately scoped live SDK 2 example.
 27. Dev Menu: inspect/watch entities and resources, edit supported racer values,
     teleport, tools pause/step, scene controls, route/geometry inspection,
     debug overlays, supported documents/workspaces and opted-in live settings.
 28. Development saves remain isolated. Normal online lobbies do not silently
     become developer sessions; host authority and participant consent apply.
 29. Package conflicts/permissions, lifecycle limits and unsupported tools are
     explained in the Bible rather than promising that literally anything works.

C. MOD STORE AND INSTALLATION MANAGEMENT
 30. Built-in catalogue with both grid/browse and detailed browse-and-inspect views.
 31. Item images/details, categories, searching/filtering and download progress.
 32. Discord account flow, reviews and requests, with role-gated catalogue tools.
     These features use the deployed website backend; its role checks still apply.
 33. One Install action performs automatic verification; no redundant verify click.
 34. Correct direct-package retrieval instead of installing an HTML error page.
 35. Friendly installed mod/texture names instead of the temporary name "package".
 36. Persistent installation receipts for tracks, characters, code and textures.
 37. Installed/Update/Repair state reflects owned content, not download history.
 38. Distinguish exact duplicate evidence from a possible same-name match.
 39. Replace/reinstall, separate copies where supported, editions where identity
     cannot safely be duplicated, and explicit cancel/remove choices.
 40. Update selected/all, skip/pin options, preserved compatible settings and
     reapproval when executable code changes; no silent mod-code activation.
 41. Recoverable background installation with durable transaction journals,
     per-library protection, retained previous editions and startup recovery.
 42. Faster protection of retired whole legacy groups without weakening backups.
 43. Correct canonical managed paths, Unicode and extended Windows ZIP paths.
 44. Complete track extraction including declared music and HD assets.
 45. Nested single-course ZIP discovery fixes the Mario Circuit edge case;
     ambiguous multi-course archives are refused rather than selected randomly.
 46. Exact directory ownership/duplicate-ID handling and stable Installed status.
 47. Viewport-bounded dialogs, reachable cancel, wider keyboard buttons and
     tidier installed/update/account/review/request/moderation layouts.

D. SAVES AND SAVE MANAGER
 48. One personal offline Adventure with ordinary track/character/gameplay mods;
     changing a mod list no longer switches personal save ownership.
 49. Preserve old mod-set saves and migration copies; explicit recovery selection,
     not an automatic merge or deletion of competing progress.
 50. Fixed stock EEPROM layout when added .dkrmap courses extend asset tables.
     Initials/balloon data must not be reinterpreted through a larger course count.
 51. Added-course records use a versioned companion keyed by course/vehicle,
     not extra fields jammed into the 512-byte stock EEPROM.
 52. Save Manager's current personal/online/recovery/Pak views and real targets.
 53. Max Out Entire Save, selected-Adventure completion and shared unlock actions
     commit after confirmation, preserve initials/records and verify the write.
 54. Manual edits use Apply; stale drafts cannot overwrite newer disk progress.
 55. Background save jobs, launch/write fencing, checksum-aware imports and
     recoverable multi-file transfers with old bundle compatibility.
 56. One persistent host online Adventure, Continue default, explicit copy/fresh
     choices and separate client session copies. No personal client overwrite.
 57. Confirmed-only rollback record publication, not speculative persistence.
 58. Development sandboxes seed missing progress from the saved personal file;
     existing sandboxes require explicit refresh. Explain why Dev Menu can show
     different progress, without restoring the old mod-list save-swapping story.
 59. Portable mode remains a different data location, not automatic migration.

E. ONLINE, CONTENT AND PRESENTATION
 60. OS-line-ending-independent replay identity and earlier linked-engine checks.
 61. Prepared playable-resource proofs and component-specific startup failures.
 62. .dkrmap audio/deep-path preparation and native-track admission corrections.
 63. Custom Magic Code backend/launch-state, argument-memory and state-handoff fixes.
 64. Big Donut and Moon Station object-map loading fixes without opening real-ROM DMA.
 65. On/off state for modern .dkrmap cards, not only legacy imports.
 66. My racer fullscreen and local view choices for eligible experimental races.
 67. Native divider removal, full-height sky, offline-style HUD/minimap positioning.
 68. Human display names plus race positions, label sizing/fading and the black-box fix.
 69. PR #60 Quick Join callback/transport and reviewed libjuice callback corrections.
 70. Custom portrait extraction/differences and in-world portraits for Fire Mountain
     and Smokey Castle, including the subsequent crash correction.

Independent online maximum-LOD/scenery parity is not qualified for this
release. The accepted rendering paths and fullscreen HUD/nameplates stay.

F. CAMERA, WATER, CREDITS AND PERFORMANCE
 71. Optional ModernCamera++ importable package, presets, local profiles, input
     bindings and live F7 tuning, with native scripted-scene fallbacks.
 72. Camera++ private renderer ownership and corrected vehicle-shadow interpolation.
 73. Replaces the older camera route with an optional importable package. Camera++ is not automatically enabled or a required gameplay mod.
 74. PC OpenXR work is incomplete. VR, standalone Quest and headset compatibility are not release features.
 75. Lighter cached nearby lava glow, independently switchable from water effects.
 76. Hot yellow-white/orange-red pulses, not black; subtle capped surrounding glow.
 77. Original-water river/waterfall interpolation when enhanced optics are off.
 78. Correct source-frame flow/wrap history across fullscreen/windowed presentation.
 79. Owner-accepted transparent HD water family loading and coherent promotion.
 80. Border-free spinning-logo picture, readable rounded translucent copyright
     plaque, original font and RECOMPILED BY THATGUYMCD! line, higher-FOV sky coverage.
 81. Full-width Start menu character-name travel with original proportions.
 82. Full-frame credits, moving original-font text, lower sky and edge-covering fades.
 83. Credits crash correction: native vertical readback bounds, not negative overscan.
 84. Native GPU allocation validation/guarded mip fallback and replacement-cache headroom.
 85. First surgical performance pass: reused flow storage, larger-table texture
     indexing, CPU mip scratch, exact checkpoint reserve and monotonic presentation.
 86. Optional diagnostic launch/logging. No measured FPS gain is claimed without
     comparable owner captures; deeper GPU/scheduler work is not completed.
 87. Withdrawn atmosphere preview: no new volumetric/dynamic lighting/shadow system
     is advertised. Stock effects and the existing water/lava path remain.

G. LAUNCHER, APPLICATION UPDATES AND CONTRIBUTOR WORK
 88. Shorter consistent launcher/overlay wording and tidier mod cards/dialogs.
 89. Removed unnecessary Save Location/connection/reflection disclosures and
     reorganised support summary/credits with compact support actions.
 90. Hide lobby code for streaming; Copy still provides the invitation code.
 91. Startup and Play-tab application update checks, consent, signed verified
     platform packages, recovery and preserved user data.
 92. One public Windows DKR-R.exe; private runtime/helpers remain in libexec/dkr-r.
 93. PR #60 nightly/sanitizer/stress/cache tooling is retained, along with earlier
     merged CI, platform, Track Lab and test-isolation contributions. PR #49-#59
     work already shipped in 1.0.6 is carried forward, not counted as new here.


## Earlier development records

This is the player-facing release history. Current instructions live in the
[documentation index](docs/README.md); dated investigations retain the findings
and limitations of the build they describe.

## 1.0.7 beta 5 — 17 October 2026

- Add renderer-owned maximum racer detail for Auto / Experimental Rollback,
  independent on every device. Keep separate animated vertices and materials,
  bounded optional work and an original-mesh fallback; do not redraw the world.
- Extend supported live scenery models and billboards using local distance
  and coverage settings, alongside the retained retail scenery cache. Share
  the controls between launcher and overlay. Terrain and procedural wave-grid
  allocation remain shared; this is not an unrestricted world redraw.
- Correct Modern four-player object ranges and retain eligible noninteractive
  local multiplayer scenery when requested, without changing time trials.
- Carry forward beta 4's online mod, Track Select and startup corrections.
  Windows x64 and Linux x86_64 AppImage only. Every peer needs beta 5.
  Gameplay acceptance remains with the maintainer.

## 1.0.7 beta 4 — 16 October 2026

- Fix the Custom Magic Code argument bridge for online Track Select previews.
  Preserve the loader's separate stack without opening private engine memory
  to mods. Code errors now identify the package, callback, PC and memory read.
- 17 October follow-up: fix the online startup crash with Custom Magic Codes
  by capturing their state before the original game memory is released. Fix
  modern tracks rejected at valid odd geometry offsets; retain all source and
  destination bounds and real-ROM DMA rules. Both peers need this correction.
- 17 October correction: fix downloaded .dkrmap music validation in deep Windows
  cache paths and prepare native tracks without the legacy ROM importer.
  Preserve verification, installed-file reuse and recoverable cache refresh.
- Fix Custom Magic Code admission reading a joining client's default backend
  before the host's room rules arrive. Keep host and final launch restrictions.
- Fix Big Donut / Moon Station's valid non-8-byte-aligned compressed object-map
  loads in offline and owned online asset bridges, without loosening real-ROM
  DMA, bounds or completion-queue checks. No track re-import is required.
- Offer a cup-preserving update for the two exact withdrawn Trophy Races sample
  packages, improve named cup/track errors and retain failure-stage diagnostics.
  Validate shared-recording metadata per course; hash PCM without copying a
  whole extra song. Use the same corrected package on every online device.
- Add missing On/Off switches for normal .dkrmap imports, not just tracks kept
  from Online. Save local choices across refresh/restart without editing packs.
  Share the controls between launcher and overlay, including track Details.
- Withdraw the Online graphics-parity redraw that caused race-rendering
  corruption. Restore the corrected beta 3 rendering path and decoder bounds.
- Keep the working fullscreen, sky, divider, offline-style HUD and player-name
  corrections. The new Online racer LOD and extended mesh/object range work
  is deferred; offline settings and the existing scenery cache are unchanged.
- Windows x64 and Linux x86_64 AppImage correction only. Compilation and
  static inspection are separate from maintainer gameplay acceptance.

## 1.0.7 beta 3 — 16 October 2026

- Correction rebuild: suppress native divider/coverage fills in local
  fullscreen, repair two-player sky coverage, restore offline-style HUD
  positioning/sizing and keep the minimap/racer markers together. Correct
  reversed nameplate combiner words responsible for black label rectangles.
  Use the corrected package on every online device, not a mixture of beta 3 builds.
- Add **Your online view** to DKR-R Online in the launcher and overlay. Choose
  Original split-screen or My racer fullscreen independently on each device.
  This is built in; no Custom Magic Code package is required.
- Expand the admitted local owner's race camera using a full viewport, signed
  clipping and separate HUD placement, without changing player counts, input
  routing, cameras, AI, audio or authoritative race state. Unknown/shared scenes,
  menus, results and two-player Adventure hubs retain the original layout.
- Add depth-tested names and live race positions above other human racers,
  with position-only/off choices and 75–150% label sizing. AI markers stay native.
  Text tiles are cached, distance-faded and isolated from the game's textures.
- Support these presentation options through Auto / Experimental Rollback on
  both US ROM revisions. Local settings never enter host rules, mod settings or
  checkpoints. Matching beta 3 replay engines are required across the lobby.
- Android versionCode is 1070009. Gameplay, controller and online acceptance
  remain with the maintainer; compilation/package inspection do not replace it.

## 1.0.7 beta 2 — 16 October 2026

- Add Custom Magic Codes API 1: portable guest C packages, explicit code
  approval, generated settings, eligible native hooks/calls, typed game services
  and frozen host-owned online configuration through Experimental Rollback.
- Include separately importable Custom Trophy Races 1.0.2 and AI & Boss
  Difficulty 1.0.0. Custom cups use their own Track Select rows after six-column
  custom tracks; the original trophies stay available.
- Give the trophy editor Cups, full-width Lineup and Share screens, controller
  shortcuts, on-screen text entry, automatic track refresh and data-only cup
  import/export. Custom Magic Code cards share the track/character layout.
- Fix right-edge overflow in nested cup dialogs: hide the shared text field's
  internal ImGui label so it cannot push the keyboard beyond its row. Bound
  dropdowns and their choice rows to the current content area.
- Add the full Modders Guide to Custom Magic Code Creation, all public API
  declarations, source examples and a navigable offline HTML edition in the SDK.
- Package label v1.0.7 beta 2 uses 1.0.7+beta.2 internally to retain compatibility
  with the working code packages' minimum 1.0.7 requirement. Android versionCode
  is 1070007. Build/package inspection is not gameplay/device acceptance.

- Withdraw the atmosphere preview: remove its dynamic lighting, shadow maps,
  enhanced/volumetric fog, light shafts and settings from the launcher, overlay
  and Track Lab. Keep the original lighting, fog and shadows, and the existing
  enhanced water/lava effects.

## 1.0.7 initial release candidate — 15 October 2026 (historical)

### Online

- Make replay-engine identities independent of Windows/Linux text line endings.
  Identical generated code no longer looks like a different engine just because
  it was generated on another operating system. Real content changes still fail
  the compatibility check.
- Compare the linked replay-engine identity during lobby admission, including
  packages with the same public version label but different replay code.
- Bind the prepared mod-resource fingerprint into the lobby and launch proof.
  A downloaded source manifest alone no longer counts as a playable resource
  match. Installed verified sources and immutable preparation caches are reused.
- Startup exchanges explicit engine, ROM, resource, schema, checkpoint-size,
  launch, save and epoch fields. A rejection names the component and records
  both identities in the logs. Bounds, authentication, checkpoint integrity,
  save isolation and the normal Loaded/Start gate remain enforced.
- Protocol 50 and mod-transfer protocol 3 require matching 1.0.7 peers.
- PR #60 fixes repeated/missed Quick Join channel-open callbacks and adds
  type-correct libjuice hash callbacks through the reviewed dependency pipeline.
- Add a remembered Hide/Show lobby-code control for streaming. This hides the
  displayed code, not host approval or the value copied for an invited friend.

### Launcher, updates and graphics

- Add background startup update checks and a manual check in Play. About DKR-R
  contains update preferences, download/install controls and recovery status.
  Only signed metadata and verified platform packages may be installed, with
  user approval. Published 1.0.6 needs a manual upgrade to obtain the updater.
- Windows uses one public DKR-R.exe, with runtime/helpers stored privately in
  libexec/dkr-r. Linux retains AppImage updates; Android uses its installer and
  retains the existing application/signing identity.
- Shorten launcher/overlay help, warnings and modals while keeping actionable
  failure reasons. Remove the Connection Details and Reflection Details sections.
- Replace ray-traced surrounding lava lighting with bounded cached scenery
  glow. No per-frame lighting rays or extra GPU lighting pass are needed.
  Old ray-lighting preferences migrate to the lightweight mode. The glow is
  independent of lava surface detail and hardware reflections.
- Lava pulses between yellow-white and orange-red without fading to black.
  Nearby light is subtler, with lower gain, reach and caps even at high settings.
- PR #60 adds nightly sanitizer/stress workflows, compact dependency caches,
  CI summaries and developer documentation.

See [earlier validation records](https://github.com/ThatGuyMcd/DKR-R/blob/6df51d9d1924533e95fa8092358ed4fd001afb5d/RELEASE-VALIDATION.md) for checks and outstanding
physical-device/WAN acceptance. Compilation is not a claim of universal
cross-platform determinism or performance.

## 1.0.6 — 12 October 2026

There's more in this update than the new lava! These changes are compared
against the published 1.0.5 source. Existing custom characters, online mod
sharing, texture priorities and save protection are carried forward.

### Water, waterfalls and lava

- Additional enhanced-water stability, scratch-allocation, viewport and MSAA
  protections address effect popping and the Whale Bay Track Select crash.
  Hardware-scene failures retain screen-space reflections where available;
  the UI reports the active method and bounded allocation fallback status.
- New water presets: Original, Performance, Balanced, High and Custom.
  Reflection, wake and spray detail can be set separately. Appearance controls
  cover reflection strength/range, roughness, ripples, foam, wakes, clarity,
  refraction, waterfall detail and RGB tint, with reset controls and optional
  bounded GPU timing logs. These do not change race physics or the selected
  game resolution, MSAA, FPS target or reflection method.
- Waterfalls/fountains use a continuous flowing material, preserve authored
  alpha/fog, and have reflection opacity masks and corrected UV interpolation.
  Authored mapping keeps joined river sheets aligned; Snowflake Mountain's
  river follows the retail scroll direction without reversing vertical falls.

### Play, Track Select and presentation

- Play has a **Skip intro logos** tickbox with Start menu and Character select
  destinations. Start menu keeps its original first sequence, music and reveal
  timing. Both choices are offline-only; online and direct-track startup stay intact.
- Enhanced lava now casts optional ray-tested, pulsating diffuse light onto nearby
  geometry. RTX lava lighting settings control intensity, pulse strength, speed
  and range. A separate tickbox disables only surrounding lighting. Performance,
  Balanced and High lighting quality use quarter-, half- and full-resolution
  lighting buffers; the final game image stays at the selected resolution.
  The surface has rough hot-rock islands, raised-looking ridges and molten cracks
  without adding tessellation or extra ray queries. Unsupported GPUs retain emissive lava.
- Skip intro restores the title music-change/fade boundary before the original
  Start menu initializes. Character select and online startup remain unchanged.
- Every custom track row has a header and cycles through six supplied backgrounds.
  Scrolling back to Future Fun Land restores its own original art.
  The Windows correction routes these draws through the current background
  callback, avoiding the stale menu list that could cover or erase the previews.
- Track Select previews, names and arrows now stay attached to their frames
  when scrolling on wider screens. Signed drawing and a separate bounded cell
  table remove the old 4:3 cut-off without stretching frames or loading extra
  cinematic scenes. The Windows follow-up keeps widened drawing clips separate
  from native framebuffer sizing, preventing the brief horizontal stretching
  of images, arrows and text during scrolling. Full-screen confirmation zoom
  remains unchanged.
- Golden Balloon and Wave Race credits now share the compact name-and-link
  layout used by the other technology credits, with their acknowledgements retained.
- Custom `.dkrmap` 3D/2D textures and sprites share boot-owned namespaces with
  character artwork. Asset-table scans use exact available lengths instead of
  truncating large libraries at 4,096 words. Signed ID/offset, monotonic-table
  and allocation checks reject invalid data rather than guessing or overrunning RAM.
- Offline authored tracks can use the vehicles their headers allow without
  writing fake Adventure progress to the save. Online retains its existing gate.
- Track Lab export generates a looping preview flight when a race/boss track
  has none. Generate Preview Flight creates editable nodes and preserves
  manually authored flights. Validation warns about forced-vehicle race starts.
- Modern camera keeps up better in sustained corners and at speed, smooths
  drift transitions, revises wall-hit recovery and no longer rolls in corners
  by default. Version-2 tuning migration preserves changed preferences.

### Stability and platforms

- F3DDKR graphics commands are checked before fetch, including counted lists,
  out-of-range targets, incomplete packets and loops. Shared command budgets
  prevent malformed lists from running indefinitely.
- All changes merged into main through PRs #51–#59 are integrated, including HLE
  bounds protection, setup/test improvements, session fixture safety, Blender work
  and the iOS source port. Apple binaries are not supplied in this build pass.
- Windows, Linux x86_64, Linux ARM64, Steam Deck and Android use version 1.0.6.
  Android build code is 1060002; it retains the existing app ID and signing identity
  for upgrades. ARM, Android and SteamOS still need physical-device qualification.

- macOS source changes retain the original app artwork, Retina icon support,
  memory-aware online cache sizing, prerequisite checks, concurrent-build locks
  and packaging validation. The iOS sideload source port adds Metal/touch,
  document import, lifecycle and device-only IPA checks. No Apple binary is
  supplied in this release pass; its platform limitations remain documented.

### Developer tooling

- Repeatable regression/performance harness with private retail CPU routes,
  ROM-free checkpoint benchmarks, same-machine baselines, deterministic
  fingerprints and HTML/JSON/JUnit reports with retained attempt logs.

- Fast ROM-free contributor checks, Debug host presets, editor compilation
  databases and the same preset commands in CI.
- Worktree-safe source/dependency paths and incremental generation that keeps
  unchanged output timestamps.
- One checked dependency patch implementation across platforms, non-mutating
  validation, explicit repair, and safer nested dependency preparation.
- More discoverable tests, isolated temporary fixtures, accurate Blender skips
  and failure reporting, and retained CI diagnostics.
- Opt-in Linux packaging, automation-friendly Windows launchers, and source/
  Track Lab archives published only after successful creation and validation.
- Release-mode assertions remain enabled in tests. Direct-session fixtures
  avoid live-worker races; friend-delivery fixtures atomically claim their own
  temporary directories for concurrent runs rather than sharing clock names.
- Windows/Linux/macOS CI gains checked compiler/dependency caches and retained
  test summaries. Android/iOS compilation CI checks platform adapters; it does
  not substitute for complete APK/IPA builds or device gameplay. Workflow
  lint/security checks use pinned, checksum-verified tools and read-only tokens.

## 1.0.5 Public Build — 10 October 2026

There's been a lot added since the earlier releases! This update brings the
current local work together with contributor PRs
[#49](https://github.com/ThatGuyMcd/DKR-R/pull/49) and
[#50](https://github.com/ThatGuyMcd/DKR-R/pull/50).
These contributions are integrated in this source branch; this entry does not
claim the branch has already been pushed or the PRs closed on GitHub.

### Launcher and controls

- Shared launcher/overlay styling, more consistent spacing, readable text and
  backgrounds, and better use of available width.
- ROM selection restored in Play, portable-mode control and startup window mode
  following the selected graphics setting.
- Textures separated from Mods / Hacks. Mod libraries use searchable/filterable
  cards, with details, hide/restore, removal and duplicate review.
- Bulk re-preparation of retained legacy patch sources in Help & imports.
- SDL2/SDL3 controller ownership, hot-plug and discovery fixes, including work
  to avoid periodic controller-discovery stalls.
- Android's separate port adds a mobile menu, finger scrolling and editable
  N64-style touch-control groups. Hardware performance remains under review.

### Tracks and characters

- Additive legacy tracks with wooden-frame previews beneath the original worlds.
  Fresh Track Select entry starts at Dino Domain.
- Four visible custom actors on the original Player Select stage, with L/R
  browsing that skips characters displayed in other custom slots.
- A much larger enabled character roster, bounded by presentation identities
  and memory budgets rather than the previous two/16-character limits.
- Custom AI selections in eligible races and scoped custom portraits/voices
  wherever the mod actually supplies replacements.
- Reviewed native behaviour adapters for racer parameters, object-header data
  and known executable changes. Unknown code still requires a dedicated adapter.
- Track Lab geometry, textures, minimaps, music, waterfalls and HD pack workflows.
  Contributor texture cleanup uses recoverable multi-file replacement.

### Online play

- Auto defaults to genuine Experimental Rollback; Host Prediction and Strict
  Input Sync remain selectable in the same launcher.
- Experimental play follows the normal game boot/menu flow and supports the
  admitted US v1.0/v1.1 payloads, rather than forcing a single test track.
- Checkpoint, input scheduling, scene transitions, Track Select, finish/boss
  handling, resource lifetime and disconnect-return fixes.
- Host-managed mods with client consent, local content reuse, missing-payload
  transfer, host/client progress and offline retention of verified downloads.
- Separate online EEPROM/Pak ownership and confirmed persistence, protecting
  personal offline progress.
- Some simulation-affecting visual settings and independent sound-category
  mixing remain restricted in Experimental Rollback. It is still experimental.

### Presentation and performance

- Grouped one/two-player HUD placement without horizontally stretching artwork.
  The accepted three/four-player HUD remains separate; the HUD editor is disabled.
- Finish interpolation and the timing of the return to 4:3 during frame zoom-out.
- Camera near-plane/clipping work and ultrawide sky-motion corrections.
- Water draw, matching and scrolling-wrap improvements.
- Optional enhanced water, screen-space reflections and experimental hardware
  ray queries, with aspect-ratio, budget, lifetime and performance fixes.
- Bounded renderer workers, owned rendering snapshots, pacing and allocation
  work; fixes for audio dropouts and unsafe custom-model lifetime.
- Optional offline Modern camera with an F7 tuning panel, contributed in PR #50.
- macOS source/build support and setup/lifecycle improvements from PR #49.
- Runtime log history, more useful diagnostics and package/worker checks.

### Delivery and limitations

This delivery contains Windows x64, Linux x64 AppImage and the Track Lab addon.
It does not replace the separate Android/ARM previews or claim a newly tested
macOS release. Automated checks cover compilation, policies, runtime ownership
and package contents; real gameplay, WAN routes and hardware still need testing.
See [earlier validation records](https://github.com/ThatGuyMcd/DKR-R/blob/6df51d9d1924533e95fa8092358ed4fd001afb5d/RELEASE-VALIDATION.md) for the recorded results.

## Earlier releases

The previous README recorded these highlights. They are retained as release
history, not as current instructions or a guarantee that every device was tested.

### 1.0.4

The earlier documented Windows/Linux release included both supported US ROM
revisions, Accurate/Modern presentation, controller profiles, gyro, audio/EQ,
Save Manager, Magic Codes, texture packs, CRT filters and support tools.
Its detailed qualification remains in [earlier validation records](https://github.com/ThatGuyMcd/DKR-R/blob/6df51d9d1924533e95fa8092358ed4fd001afb5d/RELEASE-VALIDATION.md).

### 1.0.2

Stability and performance fixes.

### 1.0.1

- Shadow/vehicle-prop, texture-alignment and widescreen black-bar fixes.
- Extended controller compatibility, SDL2/SDL3 and native Steam Deck gyro.
- Launcher/overlay improvements and per-vehicle control inversion.
- Two-player online play and shared two-player Adventure routing.
- Quick Join, authenticated friend invitations and synchronised startup.
- Performance work and an audio-overflow crash correction.

### Original release

Accurate 4:3/30 FPS and optional Modern widescreen/interpolated presentation,
local multiplayer controls, audio settings, saves, Controller Paks and renderer
enhancements formed the starting point. The current guides describe how those
features work now.
