# ROM setup

Add your own original ROM in **Play → Add a ROM…**. The **Game ROM** dropdown
keeps the installed choices and selects the native revision automatically.

On a new profile, choose **Browse for ROM**. In the game’s file browser, use
the D-pad or left stick to move and A/Cross to select. **Locations** lists common
folders and drives. **Up one level** opens the parent folder. B/Circle returns to
the previous location, or closes the browser when you first open it. Escape and
**Cancel** close it from anywhere. If a file is rejected, the browser explains
why and lets you choose another. **System file picker** opens your desktop dialog.

Both of these clean US revisions support offline play, Online and Speedrunning
after byte-order normalisation.

| Original ROM | SHA-1 |
|---|---|
| US v1.0/v77 | `0cb115d8716dbbc2922fda38e533b9fe63bb9670` |
| US Rev A/v1.1/v80 | `6d96743d46f8c0cd0edb0ec5600b003c89b93755` |

`.z64`, `.v64` and `.n64` byte orders are recognised from the header, not
the extension. Swapped inputs get a verified private big-endian cache;
the original file is never modified or distributed.

Both CPU payloads run inside the same application, frontend and runtime.
Players never choose a separate engine executable. Validation happens before
registration and renderer/audio startup.

Import a legacy patch through Installed Mods, not by selecting its patched ROM
as the game. Xdelta decoding requires the exact original source revision, even
when prepared content can later target both supported engines.
The clean Japanese v1.0 ROM is also supported for offline play in the desktop
release packages. It has separate local Adventure and Controller Pak saves.
Online, Speedrunning, regional Cloud Saves and US-only Custom Magic Codes are
unavailable on that ROM. European v1.1 play is paused while PAL timing and
HUD support are refined. Existing European ROM and save files are preserved.

For development, keep each revision's ELF/ROM/generated files in separate
local build directories and use [Building](BUILDING.md).
For rejection/recovery, see [troubleshooting](TROUBLESHOOTING.md).

Some legacy `.xdelta` mods require clean **US v1.0** to install. This applies
to Mod Library installations and manual imports. Add that source ROM once
in Play; v1.1 can remain selected for playing compatible prepared mods. The
application does not bundle revision-conversion game data or reconstruct an
arbitrary patch from the wrong source revision.
