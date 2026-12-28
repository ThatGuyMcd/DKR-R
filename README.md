<p align="center">
  <img width="100%" alt="DKR-R" src="https://github.com/user-attachments/assets/c913bee2-029c-4e29-9921-0f6abe7a3bf1" />
</p>

<h1 align="center">Diddy Kong Racing Recompiled</h1>

<p align="center">
  <a href="#downloads"><img src="docs/images/button-desktop.svg" width="140" alt="Download for Windows, Linux, Steam Deck or macOS"></a>
  <a href="https://positron-portal.com/dkr-r/play/"><img src="docs/images/button-play.png" width="140" alt="Play in Browser"></a>
  <a href="https://positron-portal.com/dkr-r/#library"><img src="docs/images/button-library.png" width="140" alt="Mod Library"></a>
  <a href="https://discord.com/invite/AMWfXdBjNP"><img src="docs/images/button-discord.png" width="140" alt="Join Discord"></a>
</p>

<h2 align="center">v1.0.26 · Online racing, graphics and sound</h2>

Thanks to everyone who got a group together for eight-player races, tried custom tracks on Steam Deck and told us exactly when things went wrong. The reports about tapping A, missing vehicle textures and struggling to hear each other made a real difference to this update!

**The DKR-R Team**

**Tapping A online.** DKR-R now recognises repeated taps when predicting a remote racer's next input. Your timing still counts. The game also does less work when it has to correct a prediction.

**Hear your friends.** Voice ducking turns the game down while a driver speaks and brings it back up afterwards. Choose **Off**, **Light**, **Normal** or **Strong** in Sound.

**Set up your screen.** Choose **Auto**, **On** or **Off** for V-Sync, move and resize a borderless window, or play fullscreen. My Racer Fullscreen also gets updated lap banners and more consistent vehicle lighting.

<details>
<summary><strong>See all the v1.0.26 fixes and improvements</strong></summary>

### DKR-R Online

- Improved prediction for rapid A tapping. Remote racers can make fewer corrections while you tap, and the game still uses your actual button presses.
- Send queued inputs more efficiently after packet loss and reuse unchanged memory when checking and restoring race state. A long network interruption can still pause the race.
- Reuse validated controller batches, continue sending input during corrections and avoid restoring unchanged snapshot pages.
- Show the app and platform beside supported players in the lobby, including a Steam Deck indicator. These labels are supplied by each client.
- Reposition Lap 2 and Final Lap in My Racer Fullscreen. Keep detailed character and vehicle models consistent during lighting and drawing to reduce flickering and missing textures.
- Apply the selected race camera in the Web Launcher when choosing Tracks with Adventure available.

### Voice and sound

- Choose Off, Light, Normal or Strong for voice ducking. Normal lowers game audio by 70% while another driver speaks and restores it afterwards. Your saved volume and microphone gain stay the same.
- Refill voice playback more regularly at 30 FPS. Match game audio buffering to the device and fade back in after a gap.

### Graphics and controls

- Choose Auto, On or Off for V-Sync in Graphics. Restart the game for a change to take effect. Drivers and desktop compositors may still enforce sync.
- Drag a Windowed Borderless window from the top centre and resize it from an edge or the lower-right grip. Fullscreen Borderless is also available.
- Improve shader preparation, texture pack caching and Vulkan frame delivery. If an animated water replacement is incomplete, use a consistent set of original frames.
- Prepare common CPU raster shaders on a spare Vulkan queue where supported. Avoid competing with gameplay when no spare queue is available.
- Request 1280 x 800 on handhelds using the Quality preset at that window size. Keep existing saved preferences.
- Fix controller focus on Restart and Quit confirmations. Exit ROM returns you to the launcher from offline play. Thanks to ChRoNbOx for the controller contribution.

### Replays and mods

- Respect the HUD setting in Replay Theatre. Watch and Take Over can use eligible local texture packs in Modern mode.
- Reuse replay buffers to reduce allocations during runs. Checkpoint, finish and verification rules stay the same.
- Update the offline Character Select stage for both supported US revisions. Thanks to Banjo and Stasi for the layout work.
- Let compatible desktop visual mods carry their own models in a single .nrm file. Enabling or disabling the mod also controls its bundled models.
- Add track editing, validation, vehicle selection and local course previews for authorised Track Lab administrators. The Blender add-on is still available to everyone.
- Fix a Linux crash when migrating settings for older code mods and guard against invalid Direct3D 12 descriptor writes when allocation fails.

</details>

[Read the v1.0.26 release notes](docs/releases/1.0.26/RELEASE-NOTES.txt)

<h2 align="center">Playing online</h2>

**Join a public lobby.** Lobby 1 uses stock karts. In Lobbies 2 and 3, review the 13 custom karts before downloading them. Select **Join** and ready up once inside the lobby.

**Get a group together.** Open **DKR-R Online → Events** to plan a session, or use **Quick Race** to invite online racers to Lobby 1.

**Talk before the race.** In expanded lobbies, choose **Race chat** or **Proximity**, then **Push to talk** or **Open microphone**. Both modes reach listening drivers in the lobby. Proximity fades with distance in game. A yellow ring around a driver's picture shows who's speaking. Test your microphone in **Sound**.

<h2 align="center">Eight-player racing and Adventure</h2>

**Host a race for up to eight players.** Choose a character and vehicle, race with your own full-screen view and see all eight positions in the results. For minigames, the first four play and the rest watch until the next race. Thanks to [leite-matheus](https://github.com/leite-matheus) for [#229](https://github.com/ThatGuyMcd/DKR-R/pull/229) and [#230](https://github.com/ThatGuyMcd/DKR-R/pull/230).

**Play Adventure together.** In an expanded player-hosted lobby, choose Adventure after character select. Explore the hub with your own camera. The leader opens doors. Ordinary eight-player races wait for everyone to finish, and the best human finisher leads the next event. Share your profile picture to make your racer easier to spot. Choose Race chat or Proximity to use voice.

**Try stereoscopic 3D.** In Modern graphics on Windows and Linux, choose **Side by side** or **Red/cyan** for a local single-player race with hardware rendering. The default is **Off**.

**Choose the right race.** Select **Join**. In expanded official rooms the first racer to join who is still present at launch chooses **Adventure** or **Tracks** in game after character selection. If that racer disconnects before choosing, the next racer in join order takes over. At least two racers must remain. Official Adventure has every door unlocked. Public Lobby 1, 2 and 3 support up to eight racers and eight spectators. Desktop (v1.0.22 through v1.0.26) and the Web Launcher follow older players into four-racer Compatibility Mode when the group fits. A late arrival waits for the next race. You can also host a separate public or private race for up to eight racers and eight spectators. In a full eight-racer field, the last winner picks the next track. In official rooms, if the winner leaves before choosing, the highest remaining finisher takes over. The first pick works as before. Everyone needs the same supported US ROM revision. GameCube adapters can stay plugged in during the countdown.

<p align="center">
  <a href="docs/releases/1.0.22/RELEASE-NOTES.txt">v1.0.22 release notes</a> ·
  <a href="docs/ONLINE_MULTIPLAYER.md#starting-from-another-app">Lobby shortcuts and invites</a> ·
  <a href="CHANGELOG.md">Full changelog</a>
</p>

<h2 align="center"><a name="downloads"></a>Downloads</h2>

**[Download the latest published release](https://github.com/ThatGuyMcd/DKR-R/releases/latest)** for Windows, Linux and Steam Deck. The links below point to v1.0.26 and become available when it is published. The latest signed Mac build is v1.0.22.

| Platform | Download | Getting started |
| --- | :---: | --- |
| Windows x64 | [ZIP v1.0.26](https://github.com/ThatGuyMcd/DKR-R/releases/download/Version1.0.26/DKR-R-1.0.26-Windows-x64.zip) | Extract the entire ZIP and open **DKR-R.exe**. |
| macOS 12+ · Apple silicon | [Mac ZIP v1.0.22](https://github.com/ThatGuyMcd/DKR-R/releases/download/Version1.0.22/DKR-R-1.0.22-macOS-arm64-notarized.zip) | Unzip the download and drag **DKR-R.app** to **Applications**. |
| Linux x64 | [AppImage v1.0.26](https://github.com/ThatGuyMcd/DKR-R/releases/download/Version1.0.26/DKR-R-Version1.0.26-Linux-x86_64.AppImage) | Make the AppImage executable and run it. |
| Linux ARM64 | [AppImage v1.0.26](https://github.com/ThatGuyMcd/DKR-R/releases/download/Version1.0.26/DKR-R-Version1.0.26-Linux-aarch64.AppImage) | For 64-bit ARM Linux. Make the AppImage executable and run it. |
| Steam Deck | [AppImage v1.0.26](https://github.com/ThatGuyMcd/DKR-R/releases/download/Version1.0.26/DKR-R-Version1.0.26-SteamDeck-x86_64.AppImage) | In Desktop Mode, make it executable and add it to Steam as a non-Steam game. |

**Already playing?** On Windows, Linux and Steam Deck, choose **Play → Check for updates**. If you installed through Quiver Launcher, update through Quiver. On Mac, use the **Mac ZIP v1.0.22** above for manual installs and download future releases from GitHub. The separate `-updater.zip` is for the in-game updater.

[v1.0.26 checksums](https://github.com/ThatGuyMcd/DKR-R/releases/download/Version1.0.26/SHA256SUMS.txt) · [Mac checksums (v1.0.22)](https://github.com/ThatGuyMcd/DKR-R/releases/download/Version1.0.22/SHA256SUMS.txt) · [Platform requirements](docs/PLATFORMS.md) · [Updating DKR-R](docs/UPDATES.md) · [Release validation](RELEASE-VALIDATION.md)

<h2 align="center">Getting Started</h2>

**You'll need your own legally obtained Diddy Kong Racing ROM.** DKR-R doesn't include one.

1. Open **Play → Add a ROM…** and select your original **US v1.0** or **US Rev A/v1.1** ROM. **Japan v1.0** is compatible for offline play. On a fresh install, choose **Browse for ROM**.
2. Open **Controls** and pick your controller or keyboard.
3. For your original Adventure, leave **Session Mods** off. Switch it on for Modded Adventure. Each has its own save slots, balloons and unlocks.
4. Hit **Start Casual Gameplay** and you're off!

Press **Esc**, **F1** or **Back/View** on your controller to open the in-game overlay. You can change settings and return to the race from there.

<details>
<summary><strong>Launcher shortcuts and preferences</strong></summary>

- Use the left stick to navigate and the right stick to scroll. The sidebar switch lets you choose between LB/RB and the D-pad.
- **Skip launcher** starts the selected game automatically. Turn it off again in **Play** in the overlay.
- **Language** changes the Launcher and overlay. The game text follows your ROM. The initial eleven language packs are drafts awaiting native-speaker review.
- The Launcher changes colours, decorations and button patterns for seasonal events using your region and local date.

[Launcher guide](docs/LAUNCHER.md) · [Languages](docs/LOCALISATION.md) · [Seasonal themes](docs/LAUNCHER_THEMES.md)

</details>

<h2 align="center">DKR-R Online</h2>

**Fancy a quick race?** Sign in with Discord, open **DKR-R Online → Open lobbies → Public** and join one of the three permanent Official Lobbies. Select **Ready to Race**. Once there are at least two racers and everyone's ready, the countdown starts automatically. Official Lobbies use a completed save, so you can pick a track straight away without changing your own Adventure.

**Joining from a browser?** Check that the online engine and the desktop players use the same network version. [Connection help](docs/PUBLIC_LOBBIES.md#disconnected-after-the-countdown)

**Hosting your own game?** Open **Host / Quick Join**, choose Public or Private and share the code. You can pick your own mods or continue an Online Adventure. **Sync with Host** reuses verified mods you already have. Each player supplies the same supported US ROM revision.

**Cross-play** lets compatible Windows, Linux and Web Launcher players race together using the same lobby codes. **Rollback** predicts missing inputs and corrects the race when they arrive. Your **Friends** list syncs across devices when you sign in with the same account.

<details>
<summary><strong>Racers, spectators and host settings</strong></summary>

- Player-hosted lobbies allow up to eight racers and eight spectators. For a co-op campaign, turn on **Adventure** before hosting. Two to eight racers can explore together on matching expanded builds. The leader opens doors and four racers play each challenge.
- Lobby cards show connection timing. **Check Rollback connection** opens the Scoreboard. Ping describes the connection and can't guarantee a particular frame rate.
- **Host settings → Apply changes** lets the host adjust prediction and input delay during a race. Fresh profiles start with automatic delay and a 14-frame prediction window. Larger windows use more memory and can require more work to correct a frame.
- In a supported waiting lobby, the host can transfer ownership to another connected player. Wait for them to accept and the transfer to finish before leaving.

</details>

[Find a lobby](https://positron-portal.com/dkr-r/#online) · [Online guide](docs/ONLINE_MULTIPLAYER.md) · [Public lobbies](docs/PUBLIC_LOBBIES.md) · [Spectating](docs/SPECTATORS.md)

<h2 align="center">Play Anywhere</h2>

**[Launch DKR-R in your browser](https://positron-portal.com/dkr-r/play/)** and pick your own ROM. It stays on your device. There's nothing to install.

To pick up your Adventure on another device, sign in with the same **Discord** account and enable **Cloud Saves** beside the active save on **both devices**. Let the save finish syncing before you switch. Vanilla and Modded Adventure sync separately.

Playing on a PC without a browser? Choose **Sign in on another device** on the desktop Launcher and scan the QR code with your phone.

[Cloud Saves and Save Manager](docs/SAVES.md) · [Community Hub](https://positron-portal.com/dkr-r/)

<h2 align="center">Graphics &amp; Performance</h2>

Start with **Automatic** in **Graphics**. On desktop you can choose a graphics API even with Accurate selected. To see how your system is doing, turn on the performance overlay under **Graphics → Game display**.

| Mode | What you get |
| --- | --- |
| **Accurate** | Original 4:3 presentation and 30 FPS timing, with up to 4× resolution on supported hardware backends. |
| **Modern** | Widescreen, higher resolutions, frame interpolation, enhanced water, HUD options and CRT filters. |
| **CPU Only Software Rendering** | Accurate at 1× or 2×. Try 1× first if your graphics card struggles to start the game. |
| **GPU Assisted Software Rendering** | Accurate at up to 8× on compatible hardware. The available resolutions depend on your device. |

Windows supports Direct3D 12 and Vulkan and includes the CPU Vulkan driver. On Linux, CPU Only uses Mesa Lavapipe. If it's missing, supported distributions offer **Install CPU Renderer** in the graphics warning.

For analogue triggers, install and enable the **Analogue Acceleration & Braking** Custom Magic Code, then open its **Details** to calibrate them. Rumble and haptic settings are under **Controls → Controller feedback**.

[Graphics guide](docs/GRAPHICS.md) · [Analogue driving](docs/ANALOGUE-DRIVING.md) · [Controller feedback](docs/CONTROLLER_FEEDBACK.md)

<h2 align="center">Modding &amp; Track Lab</h2>

Browse the **[Mod Library](https://positron-portal.com/dkr-r/#library)** for community tracks, characters, vehicles, Magic Codes and HD texture packs. Pick your favourites in **Installed Mods**. Set Graphics to **Modern** for texture replacements.

- **Custom Soundtracks** lets you pick your own music for courses, Adventure hubs and boss races.
- **Custom Magic Codes** can be adjusted in-game under **Options → Magic Codes → View Codes**.
- **[Download Track Lab 0.2.1](https://github.com/ThatGuyMcd/DKR-R/releases/download/Version1.0.26/track_lab.zip)** for Blender 4.2 or later. Choose **Edit → Preferences → Add-ons → Install from Disk**, select `track_lab.zip` without extracting it and enable **Track Lab**. Build a course, check for invisible walls and export a `.dkrmap` for DKR-R.
- **[Modding SDK 2.2](https://github.com/ThatGuyMcd/DKR-R/releases/download/Version1.0.26/DKR-R-Modding-SDK-2.2.zip)** adds support for PNG textures and rigid GLB meshes.
- **[Modding SDK 2.1](https://github.com/ThatGuyMcd/DKR-R/releases/download/Version1.0.26/DKR-R-Modding-SDK-2.1.zip)** supports API 1 and API 2. Share only assets you have permission to distribute and keep original game texture dumps private.

[Modding Bible](modding/MODDERS-GUIDE.txt) · [Track Lab for Blender](tools/blender/README.md) · [Custom Soundtracks](docs/SOUND.md#custom-soundtracks) · [Texture packs](docs/TEXTURE_PACKS.md) · [Vehicles](docs/VEHICLES.md) · [Legacy mods](docs/LEGACY-MODS-BETA.md)

<h2 align="center">Speedrunning &amp; Leaderboards</h2>

**Fancy getting a time on the boards?** Open **Speedrunning & Leaderboards** from Play. Take the guided tour or head straight to **Runs → Run**. Pick a single track or a Full Game category and hit **Start Run**.

Sign in with Discord and choose **Post to Leaderboard** when you finish an eligible personal best. Check **Runs → My Submitted Runs** for progress. **Top Players** shows the overall standings, and **Getting Started** explains how points work.

Just practising? Race your best ghost, watch your inputs in Replay Theatre or pause your own single-track replay and choose **Take the wheel** to try that tricky corner again.

[View the leaderboards](https://positron-portal.com/dkr-r/#leaderboards) · [Speedrunning and Replay Theatre guide](docs/SPEEDRUNNING.md)

<h2 align="center">Compatibility &amp; Troubleshooting</h2>

| If you're having trouble with… | Try this first |
| --- | --- |
| **Selecting a ROM** | US v1.0 and US Rev A/v1.1 support Online and Speedrunning. Japanese v1.0 is offline only. European support remains paused. [Check your ROM](docs/ROM_SETUP.md). |
| **Joining a lobby** | Use matching builds, check the US ROM revision and finish **Sync with Host** before marking yourself ready. |
| **Installing a mod** | Some older `.xdelta` mods need a clean US v1.0 ROM to install. You can keep v1.1 selected for playing. |
| **Missing Adventure progress** | Check **Session Mods** and **Portable mode** before restoring a backup. Portable mode changes the profile location on restart and leaves existing data in place. |
| **Graphics startup** | Copy the adapter, driver and failed stage from Play. On Windows, try Vulkan if Direct3D 12 fails. [Troubleshooting](docs/TROUBLESHOOTING.md) covers driver and renderer checks. |

The [Mac download](#downloads) requires Apple silicon and macOS 12 or later. There are no Intel Mac, Android or iOS packages for v1.0.26.

**About DKR-R → Support** lets you manage optional crash reporting and preview storage cleanup. Raw dumps require separate consent and can contain personal data.

[All guides](docs/README.md) · [Troubleshooting](docs/TROUBLESHOOTING.md) · [Crash reporting](docs/CRASH_REPORTING.md) · [Storage](docs/STORAGE.md)

<h2 align="center">Contributing · Building · Credits</h2>

Thanks to everyone building tracks, sharing mods, testing releases and helping other racers get started!

[Contributing](CONTRIBUTING.md) · [Building DKR-R](docs/BUILDING.md) · [Development](docs/DEVELOPMENT.md) · [Release procedure](docs/RELEASING.md) · [Third-party credits](THIRD_PARTY.md) · [Licence](LICENSE.md) · [Runtime licensing](runtime-recomp/COPYING-NOTICE.md)
