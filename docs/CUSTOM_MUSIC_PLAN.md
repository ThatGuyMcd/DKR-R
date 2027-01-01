# Music for custom courses

Choose the music in the [Blender add-on](../tools/blender/README.md#use).
Use a recording for a finished mix, or a MIDI file for the game's instruments.
For personal music replacements, see [Custom Soundtracks](SOUND.md#custom-soundtracks).

## Recorded music

Package an MP3 or WAV with the course. The game uses a silent stock sequence
to drive playback. Keep the carrier sequence in the manifest and the course
header in sync. Set loop points in sample frames. An end of zero means the
end of the recording.

For the final lap, `speedup` raises both tempo and pitch. Use `constant` to
leave the recording alone. For a faster offline lap at the original pitch,
add `"offlineFinalLap": "stretch112"` after export. Reapply this option
after re-exporting. If preparation finishes too late, playback continues
at normal speed for that race.

## MIDI

The exporter converts a Standard MIDI File into a native sequence and uses
the stock instrument bank. Check how the instruments, loop and tempo sound
in a race. Distribute only music you have permission to share.

See the [manifest and validation examples](CUSTOM_TRACKS.md) for both formats.
Keep each music file inside the course directory. A replacement file needs
matching size, digest and recording information. Re-export before testing.

[Original design notes](https://github.com/ThatGuyMcd/DKR-R/blob/6df51d9d1924533e95fa8092358ed4fd001afb5d/docs/CUSTOM_MUSIC_PLAN.md)
