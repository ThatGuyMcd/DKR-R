# Changelog

Each section is the release notes of that version: the Track Lab repository
releases the version `track_lab/blender_manifest.toml` names, with its section
from this file. Bump the version in the manifest and in `bl_info`
(`track_lab/__init__.py`), and add the section here, in the same commit.

## 0.2.1

Collision gets its own tools, so invisible walls can be found and fixed in
Blender before a race finds them.

**Needs** Blender 4.2 or newer, and DKR-R 1.0.18 or newer, as 0.2.0 does.

- **Collision tools** in Geometry. **Solid** and **No Collision** set whether
  racers hit the selected faces, with no attribute to type into, and move the
  faces to the material for their kind. **Select Collision Risks** selects the
  colliding faces the game can stretch into invisible walls: low walls such as
  curbs (3 units tall is below the exporter's corner tolerance), sliver
  triangles and faces with no area. **Collision View** colours the track grey
  where it collides and green where it does not. The panel counts both.

## 0.2.0

Battle, Bananas, Eggs, hubs and boss races become playable modes, not just
races.

**Needs** Blender 4.2 or newer, and DKR-R 1.0.18 or newer. DKR-R 1.0.16 and
1.0.17 load the 127 checkpoints and the hub links, but do not list custom
challenge arenas in Track Select.

- **Up to 127 checkpoints per vehicle set**, up from 60, for finer control of
  the AI racing line. The limit is the runtime's: a DKR-R build carrying the
  raised checkpoint table loads 127; older DKR-R builds and original hardware
  still load only the first 60 placed. Validation reports a set past 127 as an
  error and one past 60 as a warning, and the AI Racers panel says the same.
- **Mode Checklist** under Level Type, for Battle, Bananas, Eggs, Hub and Boss
  Race. It lists what each mode needs to play: start ring, AI graph,
  treasure chests, Coin Creators, egg nests and Head-For Points, exits and
  their destinations, the boss's checkpoints. Each row says why it matters
  and, where it can, has a button that adds it: chests, flags and Head-For
  Points are placed per racer with the racer filled in. Validate reports the
  same rows, so a battle arena with no AI graph ("AI racers will not move") or
  an egg arena with no Egg Creator now stops the export.
- **AI Node Graph is enabled** for Battle, Bananas and hubs, and for a race
  that has a loop-de-loop. New **Tag Destinations** gives the nodes nearest
  the weapon balloons and the chests the destination classes the arena AI
  looks for. Add Branch no longer resets every node's elevation and
  destination class to the branch's.
- **Weapon nodes for arena bots.** Battle and Bananas bots never look at a
  balloon: they drive the AI node graph to nodes of destination class 1. With
  the new *Auto Weapon Node* (Place, on by default), placing a weapon balloon
  there also places a class-1 node on it, parented so it moves with the
  balloon, and links it to the two nearest graph nodes within 1,500 units -
  or, with no graph yet, AI Line From Curve keeps it and links it once the
  graph is drawn. *Link Nodes* / *Unlink Nodes* join or split two selected
  nodes both ways, and *Link Weapon Nodes* joins any left loose.
- **Show AI Graph** overlay in AI Node Graph: every link, weapon nodes ringed
  in their balloon's colour with a 50-unit reach circle (green with a balloon
  inside, red and labelled when not), bank nodes in their racer's colour,
  optional node ids. Select a node for a heat map out from it, by steps or by
  distance, with unreachable parts in grey, and the dashed route a bot without
  a weapon drives from there. DKR Object says what a node is for, lists its
  links and selects a weapon node's balloon.
- The Mode Checklist and Validate warn about a weapon node with no balloon
  within 100 units or no link to the graph, and Tag Destinations warns when a
  balloon is more than 50 units from the node it tagged.
- **Hub exits to other custom tracks.** In DKR Object, *Leads to* picks a
  retail level or a custom track by id. The export writes a placeholder and
  a `levelLinks` entry in the manifest, and DKR-R fills in the track's level
  id when the hub loads (docs/CUSTOM_TRACKS.md, *Hub doors*).
  The exporter refuses a link whose offset is outside the object map (below
  `0x3000`) and an exit destination outside level ids 0 to 127; Validate
  reports the same. Links are resolved offline only.
- **Preview flight for challenge arenas.** An arena has no racer line, so
  export loops the camera around the area its AI nodes, weapon balloons,
  start points, eggs and bananas cover, looking in at the middle. DKR-R lists
  custom Battle, Bananas and Eggs arenas in Track Select and flies that loop
  behind the menu. For a challenge, *Generate Preview Flight* sits in the
  Track panel.
- **Vertex Paint reaches the export.** Painting the baked colour layer used
  to change only the viewport; the exporter now writes it, and a mesh without
  a baked layer exports its active colour layer.
- A `.blend` that was moved or shared finds its base model beside it, instead
  of looking only at the absolute path it was saved with.
- A few raw fields now have names: an AI node's destination class, a
  Head-For Point's kind and racer, and the racer a chest or flag belongs to.

## 0.1.0

The first release of Track Lab.

**Needs** Blender 4.2 or newer, and a DKR-R build newer than 1.0.5 Beta 12:
tracks with their own music or minimap do not play correctly on Beta 12 or
older.

- **Game assets from your ROM.** One click extracts the artwork, textures and
  retail tracks from a clean USA 1.0 or 1.1 ROM - no decomp needed.
- **Start from a retail track or from scratch.** Import any of the 65 retail
  levels with its objects, AI and textured geometry, or build the track from
  your own mesh. The Level Type decides what can be placed and what
  validation asks for.
- **Edit the geometry.** Reshape, add and remove faces; segments and vertex
  colours survive Merge by Distance.
- **Texture it.** Any texture in the ROM, or a picture of your own, with
  transparency and an HD copy the game uses in Modern presentation.
- **Water.** Waves the way the game simulates them, and waterfalls with
  scrolling water.
- **Objects.** Place objects and items with click-to-place and snapping, edit
  their fields, generate the start grid and renumber the checkpoints.
- **AI racers.** See the lines the bots drive and set the track's difficulty.
- **Skybox.** Pick any of the game's 18 domes and preview it in the viewport.
- **Minimap.** Draw it from the track or the AI path, in standard and HD.
- **Music.** Use a game song, your own MP3 or WAV, or a MIDI file converted
  into a native song.
- **Validate and package.** Checks the rules of the track's level type, then
  exports a `.dkrmap` for DKR-R's `custom-tracks/` folder.
