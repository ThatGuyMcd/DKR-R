# Track Lab for Blender

Use Blender to build a course and export it to DKR-R. For scenery you can
place and edit inside the launcher, see [desktop Track Lab](TRACK_LAB.md).

1. Get the [Blender add-on](../README.md#downloads) and follow the
   [installation instructions](../tools/blender/README.md#install).
2. Follow the [authoring guide](../tools/blender/README.md#use) for the road,
   collision, checkpoints, start positions, artwork, minimap and music.
   [Battle maps](../tools/blender/README.md#battle-course-authoring-limits)
   also need the correct objects and connected AI paths.
3. Export the course as a `.dkrmap`. If the exporter creates an HD texture ZIP
   beside it, keep the two together and import their parent folder through
   [Installed Mods](MOD_LIBRARY.md#track-and-character-imports).
4. Check the grid, drive a lap and confirm the checkpoints, minimap and
   finish line work before sharing the course.

## For contributors

The [add-on README](../tools/blender/README.md) covers the file layout,
[tests](../tools/blender/README.md#tests) and catalogue generation.
Use the [course format](CUSTOM_TRACKS.md) for the runtime contract and the
[add-on changelog](../tools/blender/CHANGELOG.md) for version history.

[Original design notes](https://github.com/ThatGuyMcd/DKR-R/blob/6df51d9d1924533e95fa8092358ed4fd001afb5d/docs/BLENDER_ADDON_PLAN.md)
