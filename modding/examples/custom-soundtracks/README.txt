CUSTOM SOUNDTRACKS
DKR-R Custom Magic Code, version 1.1.0

1. In Installed Mods, import DKR-R-Custom-Soundtracks.nrm.
2. Open Details, approve it and enable it for the next game.
3. Choose a World and Course in Vanilla Track Music Manager.
4. Browse for one or more songs, preview them and set their volume or loop points.
5. Save Soundtrack Settings. Turn Session Mods on and launch a game.
6. Start a course in Track Select or race it in offline Adventure 1 or 2.

MP3 and uncompressed WAV import without an external tool. For OGG, FLAC,
AAC/M4A or WMA, select a local FFmpeg executable that supports the format
and includes the libmp3lame encoder. Conversion happens at import. The game
plays a managed local copy and uses original race music if the copy is missing
or cannot be decoded. The preview plays up to 20 seconds.

Shuffle picks a song for each new race and keeps that song on retry. If shuffle
is off, the first assigned song plays. Use Move up to change the first song.
A loop end of zero means the end of the file. With looping off, the song plays
once. Final lap speed-up uses the game's original tempo cue.

The mod works with both US ROM revisions and uses your existing assignments
from the launcher's local profile. Offline Adventure races, Silver Coin
Challenges, Trophy Race legs and supported challenge arenas use the same
assignments as direct Track Select, including local time trials. Hubs, bosses,
menus, jingles and custom-track music use their own audio. DKR-R Online,
Speedrunning and replay playback use their normal audio.

Build this example with SDK 2.1 and the usual API 2 workflow. The package
requires soundtrack v1 and soundtrack-adventure v1. An older runtime with
only soundtrack v1 can continue to use Custom Soundtracks 1.0.0.
