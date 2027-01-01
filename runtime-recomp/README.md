# DKR-R native recompilation runtime

## Source map

[Build from source](../docs/BUILDING.md) · [Architecture](../docs/ARCHITECTURE.md) · [Checks](../scripts/README.md) · [Release packages](../docs/BUILDING.md#release-packages)

Start in [src/game](src/game/). The folders below group related features.

| Area | Where to look |
| --- | --- |
| Launcher | [Pages and dialogs](src/game/launcher/), [library](src/game/library_ui/), [Mod Store](src/game/mod_store/), [player stats](src/game/player_stats/) |
| Online | [Lobby](src/game/lobby/), [netplay and spectators](src/game/netplay/), [connection stability](src/game/online_stability/) |
| Driving | [Input](src/game/input/), [camera](src/game/camera/), [HUD](src/game/hud/), [vehicles](src/game/vehicles/) |
| Presentation | [Rendering](src/game/rendering/), [scenery](src/game/scenery/), [water](src/game/water/), [textures](src/game/textures/), [audio](src/game/audio/) |
| Creators | [Track Lab](src/game/track_lab/), [mod support](src/game/mods/), [CMC Lab](../modding/cmc-lab/), [Blender tools](../tools/blender/) |
| Runtime | [Platform support](src/game/platform/), [diagnostics](src/game/diagnostics/), [storage](src/game/storage/), [updates](src/game/updates/) |

Shared entry points, including [game_main.cpp](src/game/game_main.cpp) and
[runtime_ui.cpp](src/game/runtime_ui.cpp), remain at the top of the game folder.
Some paths are part of the online compatibility record or the generated engine
inputs. Check [the identity record](../architecture/online-identity-inputs.json)
and [native boundary](../architecture/owned-native-boundary.toml) before moving them.
Keep dependencies and generated guest functions untouched.

## How the runtime fits together

The runtime combines generated DKR CPU/Rare RSP output, N64ModernRuntime, the F3DDKR/RT64
bridge and the shared launcher/overlay.

Both clean US revisions run in-process in the same application.
The runtime owns input profiles, gyro, controller mapping, scoped saves,
audio/EQ, presentation/HUD, texture priorities, enhanced water, custom tracks/
characters and online admission. Supported desktop builds keep SDL3 input in
a headless private worker; Android uses SDL2 directly.

## Normal and owned execution

The public online mode is Rollback, using the existing internally named
Experimental Rollback owner and isolated full-scene CPU closures for v77/v80.
It restores/replays checkpoints while rendering, confirmed audio and persistence
remain external consumers. Old host-mode enum values are retained privately;
the removed selector does not provide a supported fallback.

Normal generated output alone is not a complete experimental release.
See [Building](../docs/BUILDING.md) for policy composition, both owned outputs
and the integrated feature settings. The backend is in the existing launcher,
not a separate player application.

The native compatibility protocol carries the linked replay-engine identity and prepared mod-resource
proof before admission. The initial checkpoint then compares named canonical
contract fields; never bypass a mismatch to make two platforms connect.
See [Online](../docs/ONLINE_MULTIPLAYER.md) and
[earlier validation records](https://github.com/ThatGuyMcd/DKR-R/blob/6df51d9d1924533e95fa8092358ed4fd001afb5d/RELEASE-VALIDATION.md).

## Reproducible patch boundary

Never hand-edit RT64, N64Recomp, N64ModernRuntime, `RecompiledFuncs` or
`RecompiledPatches`. Use authored policies/fragments and
`patches/manifest.json`, then regenerate into fresh output directories.
Do not remove signature, ABI, manifest or budget gates to make a payload build.

Development commands, tests and release checks are described in
[Development](../docs/DEVELOPMENT.md).
Default wrapper output is `build/dkr-runtime-rt64/bin/Release/DKR-R.exe` on
Windows and `build/dkr-runtime-linux/bin/Release/DKR-R` on Linux.
Custom build directories differ. Linux releases always include an AppImage.

## ROM and save policy

Validate the exact canonical v77/v80 ROM before registration. Byte order is
detected independently of the extension. No ROM is modified or packaged.

The 512-byte EEPROM format is compatible between revisions; that does not
permit sharing writable offline/online routes. Online and development sessions hold separate save owners; ordinary mods
share personal Adventure and older mod-set saves remain recovery copies. See [Saves](../docs/SAVES.md).

Current user instructions are in the [documentation index](../docs/README.md);
licensing requirements remain in [COPYING-NOTICE.md](COPYING-NOTICE.md).
