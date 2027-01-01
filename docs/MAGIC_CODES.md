# Magic Codes and Custom Magic Codes

The original game's Magic Codes and imported **Custom Magic Codes** are two
different things. Original codes keep their normal unlock/gameplay rules.
Custom Magic Codes are executable `.nrm`/`.dkrcode` packages with their own
settings and reviewed game-service access.

Import a package through **Installed Mods > Custom Magic Codes** or the Mod Library.
Open Details, review and approve the exact code edition, save its settings and
enable it for the next game. Only approve code from creators you trust. A data
import does not automatically approve code. Revoking permission disables it.

## Save settings in the launcher

Open **Settings** on an approved code, even if it is disabled. Use
**Changed only** to filter the list, **Review** to check changes and
**Save settings** to keep them. Reopening the panel restores your
selection. Saving the settings leaves a disabled code off.

## Edit a code in game

Open **Options > Magic Codes > View Codes**. Installed Custom Magic Codes
appear below the original codes. Select one and press **A** to open its
settings. **ON** shows a code loaded for this game. **ON NEXT** and **OFF NEXT**
show a change queued for the next game. **LOCKED** codes still need approval
through Installed Mods or a compatible package. Press **B** or choose **Back
to Magic Codes List** to return to the selected code.

You can save Custom Soundtracks playlists from this screen and hear them the
next time you enter the assigned area. Changes to enabled codes and other
package settings take effect when you start the next game. Online and
speedrun sessions keep their approved configuration.

## Modding SDK

[SDK 2.2](../README.md#downloads) supports PNG textures and rigid GLB meshes.
Use [CMC Lab](../modding/cmc-lab/README.md) for authoring tools.

API 2 adds typed racer/object handles, supported live edits and batches, events,
collision queries, checkpoint/route tools, debug drawing, bounded documents,
controller-friendly tool panels and opted-in live settings. API 1 remains
supported; installed API 1 mods do not need a forced conversion.

The SDK is not unrestricted native code or arbitrary ROM execution. Lifecycle,
memory, permissions, budgets and online authority remain enforced. Unsupported
operations need dedicated adapters, not guessed writes into engine internals.
The [Modding Bible](../modding/MODDERS-GUIDE.txt) includes the exact headers.
The SDK 2.1 Custom Soundtracks example uses the existing API 2 capability
query for course, Adventure hub and boss race music.

## Supplied examples

- **Custom Trophy Races:** create cups below Custom Tracks, choose each round's
  track/laps/vehicle, and use lineup or shuffled order. Cups, Lineup and Share
  screens support controller navigation and on-screen text entry. Opening
  Details refreshes the track list. Import/export shares cup definitions,
  not other creators' track assets. Missing tracks still need installing.
- **AI & Boss Difficulty:** tune the supported AI/boss settings. Avoid enabling
  conflicting difficulty mods. The live-settings example is a separate tool.
- **Custom Soundtracks:** choose music for original courses in Track Select
  and offline Adventure 1 and 2. The same assignments cover Silver Coin
  Challenges, Trophy Race legs and supported challenge arenas. Version 1.3.0
  also supports separate playlists for the six Adventure hubs and ten boss
  races, including rematches. See the
  [example setup guide](../modding/examples/custom-soundtracks/README.txt).
- **Dev Menu:** public SDK 2 inspection, watches, supported edits/teleport,
  scene tools, pause/step, routes/checkpoints, debug overlays and development
  documents. It uses isolated development progress, not your normal Adventure.
- **ModernCamera++:** optional local presentation presets and live camera tuning.
  VR is unfinished and is not a supported release feature.

Online Custom Magic Codes require Rollback and the host's
admitted code/settings. Development tools additionally need explicit lobby
consent and host authority. A local setting cannot secretly turn an ordinary
match into a developer session. See [Online](ONLINE_MULTIPLAYER.md).
