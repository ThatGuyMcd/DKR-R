# Sound settings

Use **Sound** to set the overall volume and balance the parts of the game.
Master, Music, Sound effects, Vehicles and Nature & ambience have separate
controls, with EQ presets and bass/mid/treble adjustment.

**Multiplayer music** keeps music on for three/four-player scenes where the
original game would silence it. Modern audio settings do not speed up the
original audio clock.

## Online differences

Master volume remains local and live in Rollback. Individual category mixing
still uses the authored mix there; saved category preferences remain available
offline. The old online backend selector is no longer offered in v1.0.14. A separate output
category mixer is deferred, not silently claimed complete.

Confirmed audio is kept separate from replay. Correcting old inputs must not
play the same event twice or write speculative save/audio state as confirmed
progress.

## Custom music and voices

Custom characters use replacement selection and race cues when their patch
actually supplies them. A missing or unchanged cue still uses the donor's
sound; DKR-R cannot invent a voice that isn't in the mod.

Track Lab supports a track's own MP3/WAV music and converted MIDI/native
sequences. Keep custom music with its matching track package.
See [custom tracks](CUSTOM_TRACKS.md) and [legacy mods](LEGACY-MODS-BETA.md).

## Custom Soundtracks

Import **Custom Soundtracks 1.3.0** through **Installed Mods > Custom Magic
Codes**, open **Details**, then approve and enable it. Under **Soundtrack
Settings**, choose **Courses**, **Adventure Hubs** or **Boss Races**.
Select a location, add songs and save. Start the game with **Session Mods** enabled. Course playlists
work in Track Select and offline Adventure 1 and 2 on both US ROM revisions.
Set a separate playlist for Timber's Island, each world hub and all ten
boss encounters, including rematches and both Wizpig races. During play, you
can also edit playlists from **Options > Magic Codes > View Codes > Custom
Soundtracks**. Saved changes apply when you next enter the area.
Use DKR-R 1.0.18 or later with Custom Soundtracks 1.3.0. Existing playlists carry over.

MP3 and uncompressed WAV import directly. Other supported formats need
FFmpeg at import. Shuffle picks one song per race or hub visit and
keeps the same song on a race retry. If the file is missing or invalid,
the game plays its original music. Adventure hubs and boss races switch to
your song when it finishes loading. Boss intros, result cues, jingles and track-supplied music
keep their own audio. Online, Speedrunning and replays use their usual mix.
See the [example guide](../modding/examples/custom-soundtracks/README.txt).

## If music disappears

Check Master/Music, multiplayer music and any custom-track music first.
Note whether effects/voices still play, where the music stopped and whether it
returns at the title menu or on another track. Attach the relevant runtime
log, not just the next clean launch. Use
**About DKR-R → Support summary → Open logs**.

Audio lifetime and restart fixes are included in 1.0.5, but a new dropout still
needs its own evidence. Avoid deleting settings or saves as a first step.
