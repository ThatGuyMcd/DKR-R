# DKR-R documentation

[Get DKR-R](../README.md#downloads) · [Latest changes](releases/1.0.29/RELEASE-NOTES.txt) · [Previous release](releases/1.0.28/RELEASE-NOTES.txt) · [History](#historical-records)

## Playing and settings

| Guide | What it covers |
|---|---|
| [Getting started](../README.md) | Downloads, ROM import and the main features. |
| [Launcher and overlay](LAUNCHER.md) | Startup, Player Stats, downloads and session settings. |
| [ROM setup](ROM_SETUP.md) | Supported original revisions, hashes and byte orders. |
| [Graphics and camera](GRAPHICS.md) | Presentation, scenery, HUD, camera and optional water/reflections. |
| [HUD layouts](HUD-WORKSHOP.md) | Grouped 4:3/Fit to window; disabled editor and separate 3/4-player layouts. |
| [Sound](SOUND.md) | Volume, EQ, Custom Soundtracks, multiplayer music and rollback mixing. |
| [Controls](CONTROLLERS.md) | Profiles, N64 setup, SDL2/SDL3, gyro and Android touch groups. |
| [Saves and portable mode](SAVES.md) | Offline/online/modded storage, recovery and profile switching. |
| [Application updates](UPDATES.md) | GitHub checks, signed packages, installation, backups and publishing. |
| [Speedrunning](SPEEDRUNNING.md) | Starting runs, Replay Theatre and submissions. |
| [Storage cleanup](STORAGE.md) | Once-per-launch background maintenance, install cleanup, retained recovery and cache limits. |
| [Crash reporting](CRASH_REPORTING.md) | Consent, queued reports, native fault context, file dialogs and unresolved crashes. |
| [Texture packs](TEXTURE_PACKS.md) | Imports, priorities, track-owned HD packs and texture export/capture. |
| [Custom tracks and characters](MOD_LIBRARY.md) | Legacy imports, roster browsing, AI, adapters and mod management. |
| [Magic Codes](MAGIC_CODES.md) | Launch selection, online rules and one-shot actions. |
| [DKR-R Online](ONLINE_MULTIPLAYER.md) | Official lobbies, player-hosted races, Rollback, Scoreboard, session mods and saves. |
| [Rollback self-test](ROLLBACK-SELF-TEST.md) | Running an automated online race on one machine or two, its logs and switches. |
| [Cross-architecture play](CROSS-ARCHITECTURE.md) | Which CPU architectures may race each other, the evidence, and how to check another. |
| [Public lobbies](PUBLIC_LOBBIES.md) | Shared Discord sign-in, Public/Friends, account count and directory privacy. |
| [Profiles, pictures and sign-in](ONLINE_PROFILES.md) | Shared names, friend cards, Steam Deck persistence and the matching API deployment. |
| [Spectators](SPECTATORS.md) | Watching, cameras, host-approved swaps and late-join gates. |
| [Vehicles](VEHICLES.md) | Custom .dkrkart cars, native selection and managed Store installations. |
| [Achievements](ACHIEVEMENTS.md) | 94 local goals, recognition, notifications and progress protection. |
| [Troubleshooting](TROUBLESHOOTING.md) | Failures, recurring player issues, support exports and the correct runtime logs. |
| [Platform support](PLATFORMS.md) | Current packages, Linux requirements and source port coverage. |

## Track Lab and development

- [Build scenery and edit models in the desktop Track Lab](TRACK_LAB.md).
- [CMC Lab](../modding/cmc-lab/README.md) for creating and testing Custom Magic Codes.
- [Modders Guide to Custom Magic Code Creation](../modding/MODDERS-GUIDE.txt):
  complete API 1/API 2 authoring book, settings, native hooks, trophies and online rules.
  The packaged SDK also includes a navigable HTML edition with the full headers.
- [Custom Magic Codes SDK](../modding/SDK.txt) and
  [player guide](../modding/USER-GUIDE.txt).
- [Track Lab for Blender](BLENDER_ADDON_PLAN.md) and
  [music for custom courses](CUSTOM_MUSIC_PLAN.md).
- [Custom track format](CUSTOM_TRACKS.md), [level model format](LEVEL_MODEL_FORMAT.md)
  and [object map format](LEVEL_OBJECT_MAP_FORMAT.md).
- [Building](BUILDING.md), [macOS kit](../packaging/MACOS-BUILD-README.md)
  and [development checklist](DEVELOPMENT.md).
- [Architecture](ARCHITECTURE.md), [native runtime](../runtime-recomp/README.md),
  [F3DDKR bridge](F3DDKR.md) and [renderer ownership](RENDER_SNAPSHOT_ARCHITECTURE.md).
- [Legacy test suite](../runtime-recomp/tests/legacy_mods/README.md).
- [Regression and performance harness](REGRESSION.md): repeatable runtime checks,
  private CPU replay routes, checkpoint benchmarks and baseline reports.
- [Reviewed legacy behaviour evidence](https://github.com/ThatGuyMcd/DKR-R/blob/6df51d9d1924533e95fa8092358ed4fd001afb5d/docs/LEGACY-BEHAVIOUR-20261010.txt).
  Exact corpus coverage is not blanket permission to execute unknown mod code.
- [Asset policy](ASSET_POLICY.md), [controller database provenance](../assets/controllers/README.md)
  and [CRT asset provenance](../assets/filters/README.md).

## Controls and presentation

- [Analogue driving](ANALOGUE-DRIVING.md) and [controller feedback](CONTROLLER_FEEDBACK.md).
- [Launcher themes](LAUNCHER_THEMES.md) and [languages](LOCALISATION.md).
- [Crash reports](CRASH_REPORTING.md) and [updates](UPDATES.md).

## Releases and credits

- [Changelog](../CHANGELOG.md), [release procedure](RELEASING.md) and [earlier validation records](https://github.com/ThatGuyMcd/DKR-R/blob/6df51d9d1924533e95fa8092358ed4fd001afb5d/RELEASE-VALIDATION.md).
- [Packaged readme template](../packaging/RELEASE-README.md).
- [Third-party credits](../THIRD_PARTY.md), [project licence](../LICENSE.md)
  and [runtime licensing notice](../runtime-recomp/COPYING-NOTICE.md).

## Current code-mod API

Use the [SDK guide](../modding/MODDERS-GUIDE.txt) and the headers for your project's SDK version.
[Original modding proposal](https://github.com/ThatGuyMcd/DKR-R/blob/6df51d9d1924533e95fa8092358ed4fd001afb5d/docs/MODDING_ARCHITECTURE.md).

## Historical records

The linked archive preserves the original reports, commands and test results for the versions they describe.
Use the guides above for current setup.

- [Early online stability report](https://github.com/ThatGuyMcd/DKR-R/blob/6df51d9d1924533e95fa8092358ed4fd001afb5d/docs/ONLINE-STABILITY.md) and [legacy import report](https://github.com/ThatGuyMcd/DKR-R/blob/6df51d9d1924533e95fa8092358ed4fd001afb5d/docs/LEGACY-MOD-COMPATIBILITY-BETA7.md).
- [Earlier release files and playtests](https://github.com/ThatGuyMcd/DKR-R/tree/6df51d9d1924533e95fa8092358ed4fd001afb5d/docs/releases) and [early public notes](https://github.com/ThatGuyMcd/DKR-R/tree/6df51d9d1924533e95fa8092358ed4fd001afb5d/docs).
- [Investigation reports by topic](https://github.com/ThatGuyMcd/DKR-R/blob/6df51d9d1924533e95fa8092358ed4fd001afb5d/docs/README.md#historical-records) and [the full report directory](https://github.com/ThatGuyMcd/DKR-R/tree/6df51d9d1924533e95fa8092358ed4fd001afb5d/docs/history).
- [Current development notes](notes/). To reproduce a historic package, use its original release tag and packaging scripts.
- [Earlier engineering notes](https://github.com/ThatGuyMcd/DKR-R/tree/6df51d9d1924533e95fa8092358ed4fd001afb5d/docs/notes) and [the v1.0.25 frame pacing investigation](https://github.com/ThatGuyMcd/DKR-R/blob/6df51d9d1924533e95fa8092358ed4fd001afb5d/docs/PERFORMANCE-1.0.25.md).
- [Original launcher icon artwork](https://github.com/ThatGuyMcd/DKR-R/tree/6df51d9d1924533e95fa8092358ed4fd001afb5d/assets/ui/Icons) including POOTERMAN's icon.
- [Original minimap design](https://github.com/ThatGuyMcd/DKR-R/blob/6df51d9d1924533e95fa8092358ed4fd001afb5d/docs/CUSTOM_MINIMAP_PLAN.md).
- [Local scenery status](https://github.com/ThatGuyMcd/DKR-R/blob/6df51d9d1924533e95fa8092358ed4fd001afb5d/docs/EXPERIMENTAL-LOCAL-SCENERY-STATUS-20261003.txt) and [controller investigation](https://github.com/ThatGuyMcd/DKR-R/blob/6df51d9d1924533e95fa8092358ed4fd001afb5d/docs/CONTROLLER-STUTTER-AND-LAUNCHER-OPTIONS-20261004.txt).
- [Legacy test milestones](../runtime-recomp/tests/legacy_mods/HISTORY.md) and [contributor report on retail AI](notes/RELATORIO_IA_BOTS.md).

## Keeping the docs current

A feature change needs its current guide, changelog and affected package notes
updated together. Check menu names, defaults, revision/platform gates and known
limits against source. Preserve licences and dated evidence rather than changing
old test results to look current. See [Development](DEVELOPMENT.md).
