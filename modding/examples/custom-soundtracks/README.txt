CUSTOM SOUNDTRACKS
DKR-R Custom Magic Code, version 1.2.0

1. In Installed Mods, import DKR-R-Custom-Soundtracks.nrm.
2. Open Details, approve it and enable it for the next game.
3. Under Soundtrack Settings, choose Courses or Adventure Hubs. Select a
   course or one of the six hubs, including Timber's Island.
4. Browse for one or more songs, preview them and set their volume or loop points.
5. Save Soundtrack Settings. Turn Session Mods on and launch a game.
6. Start a course in Track Select, or enter a course or hub in offline Adventure 1 or 2.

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
assignments as direct Track Select, including local time trials. Bosses,
menus, jingles and custom-track music use their own audio. DKR-R Online,
Speedrunning and replay playback use their normal audio.

Build this example with SDK 2.1 and the usual API 2 workflow. The package
requires soundtrack v1, soundtrack-adventure v1 and soundtrack-hubs v1.
Use Custom Soundtracks 1.1.0 with DKR-R 1.0.18. Upgrade the mod and launcher
together for hub playlists. Existing course playlists carry over.
