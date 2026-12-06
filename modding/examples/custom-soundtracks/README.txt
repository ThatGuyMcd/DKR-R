CUSTOM SOUNDTRACKS
DKR-R Custom Magic Code, version 1.3.0

1. In Installed Mods, import DKR-R-Custom-Soundtracks.nrm.
2. Open Details, approve it and enable it for the next game.
3. Under Soundtrack Settings, choose Courses, Adventure Hubs or Boss Races.
   Each boss encounter has its own playlist, including the four rematches
   and both Wizpig races.
4. Browse for one or more songs, preview them and set their volume or loop points.
5. Save Soundtrack Settings. Turn Session Mods on and launch a game.
6. Start a course in Track Select or play offline Adventure or Adventure 2.

MP3 and uncompressed WAV import without an external tool. For OGG, FLAC,
AAC/M4A or WMA, select a local FFmpeg executable that supports the format
and includes the libmp3lame encoder. Conversion happens at import. The game
plays a managed local copy and uses original music if the copy is missing
or cannot be decoded. The preview plays up to 20 seconds.

Shuffle picks a song for each new race or visit to a hub. Retrying a race
keeps the same song. Hubs play their original music while a file loads.
If shuffle
is off, the first assigned song plays. Use Move up to change the first song.
A loop end of zero means the end of the file. With looping off, the song plays
once. Final lap speed-up uses the game's original tempo cue.

The mod works with both US ROM revisions and uses your existing assignments
from the launcher's local profile. Offline Adventure races, Silver Coin
Challenges, Trophy Race legs and supported challenge arenas use the same
assignments as direct Track Select, including local time trials. Boss
music starts after the countdown. Introductions, jingles and result music
use the original audio, as do menus, Taj's challenges and custom tracks. DKR-R Online,
Speedrunning and replay playback use their normal audio.

Build this example with SDK 2.1 and the usual API 2 workflow. The package
requires version 1 of soundtrack, soundtrack-adventure, soundtrack-hubs
and soundtrack-bosses. Use Custom Soundtracks 1.1.0 with DKR-R 1.0.18,
or 1.2.0 with DKR-R 1.0.19 Playtest 1. Existing playlists carry over.
