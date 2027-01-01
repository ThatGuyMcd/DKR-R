# DKR-R Online

Open **DKR-R Online** in the existing launcher. Public/Friends browsing,
Private/Public hosting, Discord sign-in and a total online count sit alongside
the existing lobby controls. The [public lobby guide](PUBLIC_LOBBIES.md) also
explains discovery and player activity on the portal.

Player-hosted races and Adventure support up to eight racers. Minigames use four active seats. A spectator-capable lobby can also have eight spectators. Everyone
needs a complete installation, the same supported ROM revision, compatible
gameplay rules and verified session mods. The expanded protocol requires compatible builds.
Use Compatibility Mode for v1.0.20 or v1.0.21 racers. It supports four racers.
Desktop opens the included compatibility launcher. Choose the same public lobby
number there. Web selects the engine when you choose the room.

In an eight-racer field, the last winner alone picks the next track.
The first pick and vehicle selection work as before. When syncing custom
cars, the launcher checks vehicle packs for the individual karts the host
enabled. Each kart must match the host exactly.
Keep `assets` and private workers with the installation.

## Official or player-hosted?

For a quick race, choose **Open lobbies → Public**, join an official lobby
and select **Ready to Race**. With at least two racers and everyone ready,
the countdown starts automatically. Keep the launcher open while it picks a
route and prepares the game. The official session starts from a completed
save, separate from your own Adventure progress.

For your own rules, custom content or a continuing Online Adventure, host
a lobby. Compatible Windows, Linux and Web Launcher builds share the same
player-hosted codes. Each player supplies the matching US ROM locally.
**Sync with Host** can reuse verified mods already on your device. A changed
or missing package may still need to be downloaded and verified.

## Connect and find a lobby

1. Select your original ROM and local input profile. Your local controller
   mapping is independent of the online player number.
2. Reuse your existing Mod Library Discord account or select **Sign in with
   Discord** in Online. Finish the browser pairing flow or choose
   **Sign in on another device** from Play to use a QR code or link.
3. Connect Online. **Public** lists worldwide public lobbies; **Friends** keeps
   the friend/invitation list. Public cards offer **Request to join** or
   **Spectate**; friend/code joining also has **Racer / Watch Race** selection.
4. Request a place. The host approves ordinary requests. Required mod/code
   consent, preparation and save/compatibility checks finish before admission.

Public discovery and aggregate presence need Discord sign-in. Offline play
does not. Existing private code/friend workflows remain available where their
normal transport/account rules permit. An already running legacy private
lobby is not silently published when the service reconnects: connect first,
then recreate it if you want public hosting.

The count represents distinct connected signed-in accounts across launcher
instances, including players in private rooms anonymously. It is not the
number of racing controller ports or every person playing offline. One account
on several launchers counts once; a crash or sleeping device can remain counted
until its lease expires, normally within 60 seconds. **Disconnect Online**
removes this instance. See [public lobbies and privacy](PUBLIC_LOBBIES.md).

## Public lobbies and changing host

The portal shows public lobbies and recorded player activity. Use the lobby's
measurements to compare hosts. The current host offers ownership to a member,
who accepts before the transfer completes. The original Online save owner
and racer seats remain assigned. Racers can exchange live inputs directly
with host-path recovery. A lobby supports eight racers and eight spectators.

## Profile, pictures and friends

Open **Online Profile** for your shared display name, picture and account
settings. There is one name for Online, friends and the Mod Library. Edit it and
choose **Save profile**. An active lobby keeps its current name until you leave;
failed saves keep your draft so you can retry. Ordinary text fields use a
case-readable font. The Discord username is no longer repeated underneath.

**Change profile picture** previews a PNG or JPG before saving. You can also
choose your Discord image or initials. Picture sharing is optional; friends
and lobby players receive the selected picture only while sharing is enabled.
Sign out and back in once after deploying the profile API to import Discord's
name and image metadata. The launcher offers separate choices for each.

Privacy and Share a friend code sit below the profile header. Account settings
contains **Keep me signed in**, sign-out, privacy information and the existing
confirmed library-account deletion. Reviews and requests stay in the Mod Library.
Deleting the library account does not delete your Discord account or local mods.

The Friends tab uses compact cards with a picture, name, status and actions.
**Add a friend** is above Search. Existing filters and sorting still work.
Lobby player cards offer **Add friend** for eligible players who are not already
friends, including other clients. Requests still need acceptance; sharing a
lobby does not automatically add anyone.

## Joining with mods

**Sync with Host** checks installed files and the
local cache before it requests missing files from the Mod Library. You can
review the selection before downloading. DKR-R verifies file contents before
activating a session profile. If several files fail, the launcher lists them
together. For an unpublished mod, install the matching edition locally or ask
the host to disable it. The host cannot supply an alternative download URL.

Use a player-hosted room for Track Lab races, battles, banana challenges
and egg challenges. Minigames have four players: with five or more racers in
the lobby, racers 1 to 4 play and the others watch that one, then everyone
races again. Official rooms still use the stock game. A boss level,
hub or cutscene can block preparation. Remove the listed entries and retry.
Every racer needs the same release and US revision. A mod with patches for
both revisions still uses one revision per session.

The Session mods dialog separates bytes received from content verified for
play. An interrupted Library download can retry once. If the join fails, use
**Retry Join** or **Copy Join Diagnostics**. Verified files can be reused.
A complete local match skips the Library request. First-time preparation
and a cold restart can take longer than switching characters in the launcher.

During synchronisation, hosts that report progress show who is ready and who
is still loading. Older hosts can show a general wait instead. Only the host
can start the race. Choose **Cancel** to stop waiting. If the lobby is still
open, ready up again when everyone has returned.

You can leave **Keep downloaded mods for offline play** enabled. Matching
installed copies are reused, and missing selected content is kept as
inactive entries after lobby admission. Your existing names, enabled
mods and saves stay as they are. A real content conflict is reported
without replacing the existing files or stopping lobby entry.

In Open Lobbies, **Join as** and **Browse lobbies** sit under your account
on wide windows. **Before you race** sits below **Your online view**. On
narrow windows, the lobby filters remain above the list.

## Host a lobby

**Sync with Host** uses a matching ROM already imported on your device.
Temporary selections and verified cache files stay out of the Play ROM list.

1. Enable the mods you want before hosting. In **Host settings**, choose racer
   capacity, menu ownership, input delay/prediction and spectator support.
2. In **Host / Quick Join**, name the lobby, choose the Online Adventure save
   source and select **Private** or **Public**. Private is the default.
3. Create the lobby. Public rooms appear to other connected launchers. Private
   rooms use the existing friend list/invitations or lobby code.
4. Review pending guests. Friends' valid authenticated invitations retain their
   existing admission behaviour; a public row or ordinary code is not approval.
5. Racers complete preparation and choose **READY TO RACE**. Spectators do not
   take a racing port and do not need to ready as racers.
6. The host can run **Check Rollback connection**, review the Scoreboard, then
   start the synchronised countdown.

The admitted mod catalogue and launch content are frozen for the session. Changing
the mod set requires recreating the lobby. Timing and selected host rules can
be edited as described below. The host guides shared menus until
Player Select by default; online slots receive their correct native players
without remapping physical controllers to local ports.

Online matches use **Rollback**. Older configuration files may call this
`ExperimentalRollback`. Leave the backend selection to the launcher.

The waiting lobby places the save/mod summary under its title and visibility
under the lobby code on wide windows. **Close lobby** removes the hosted room
without restarting the launcher. Your account can stay Online. A crash or lost
connection still uses the directory lease expiry.

## Starting from another app

Pass one of these options without a ROM path. The launcher waits up to
60 seconds for the ROM and connection to be ready.

- `DKR-R --online-host` opens DKR-R Online and presses **CREATE LOBBY** with
  the saved host settings, then copies the new lobby code to the clipboard.
  The launcher keeps it out of the log.
- `DKR-R --online-join XXXXX` opens DKR-R Online and presses **REQUEST TO
  JOIN** with that code.

Replace `XXXXX` with the five-character code. The host still approves a normal
join request. Session checks and mod consent work just as they do in the UI.

### Sharing an invite

**Copy invite link** creates a ten-minute link you can share privately on
Discord or in another chat. Treat it like the lobby code. The link expires
independently of the lobby. Use **Copy code** and Quick Join if the website
doesn't offer the handoff or the device has no registered app.

Opening a link in the desktop launcher requires the companion website and
optional per-user registration. The scripts below live in the repository.
Run the appropriate one with the path to the launcher you intend to keep.

- On Windows, run [Register-OnlineInvites.ps1](../scripts/Register-OnlineInvites.ps1)
  with `-Launcher "C:\Games\DKR-R\DKR-R.exe"`. Use `-Remove` to unregister.
- On Linux, run [register-online-invites.sh](../scripts/register-online-invites.sh)
  with `sh scripts/register-online-invites.sh "/absolute/path/to/DKR-R.AppImage"`.
  Use `--remove` in place of the path to unregister.

The handler passes a `dkrr://join/` link to `--online-invite` and can forward
the request to an open launcher. Re-register if you move the executable.

## Rollback connection Scoreboard

**Check Rollback connection** takes about ten seconds while the lobby is
waiting. Everyone receives the same completed host-measured report, with their
own YOU marker. Select a row for details; controller A opens details and B
closes details before closing the report. The host can rerun the check.

| Score | Estimate |
|---|---|
| 9–10 | Excellent |
| 7–8 | Good |
| 5–6 | Mixed |
| 3–4 | Poor |
| 1–2 | Very poor |
| — | Not rated; insufficient, incompatible or locally overloaded measurement |

The racing grade is the weakest measured remote racer route. Any unrated racer
leaves the racing assessment incomplete. The host's row is a shared estimate,
not a fabricated self-ping score. Spectator playback grades never lower the
racing grade. Role/roster or tested-setting changes make an old report stale.

Grades describe a short network sample, not hardware FPS, checkpoint download
speed or a guarantee against desync. No settings change automatically. Start
with automatic input delay; the prediction window is adjustable from 2–20
frames. Fresh profiles start at 14 frames with Auto delay ON and a one-frame
initial lead; existing saved preferences are kept. A larger window can help
with distant players but costs more memory and can increase replay work. A small
window can run out before actual inputs arrive. Auto delay cannot remove network
propagation time or hide an arbitrary outage.

## Changing host settings while playing

Open **Host settings** in the waiting lobby or the in-game Online overlay.
Edit the draft and press **Apply changes**. Only the current host can apply it;
accepted values are also saved for future lobbies. Loading/return transitions
must finish first. Unsubmitted edits do not affect the session.

| Setting | When it applies |
| --- | --- |
| Prediction window, 2–20 frames | During the current game; existing correction history is retained. |
| Auto/manual input delay, 0–9 frames | During the current game; published inputs and button edges are retained. |
| Allow new spectators | Immediately; current viewers remain connected. |
| Capacity, menu control and replay edits during play | Queued until return to the lobby; the host can cancel them. |
| Development mode | Requires a new lobby with its usual consent/save rules. |

A room created without spectator capability must be recreated before spectators
can be enabled. Reducing the prediction window can hold further prediction while
missing input catches up. It does not reset the race or discard an in-flight
correction. Applying unchanged values preserves Ready status.

## Input delivery and recovery

Analogue values stay current while queued button edges are retained. Automatic
delay uses typical delivery lateness and measured waiting rather than one old
packet; confirmed menu/resource waits are excluded from race-delay feedback.
Clients follow authenticated host progress and recover gradually after hitches.
Short corrections service the connection between steps.

Compatible peers can establish a separate encrypted ICE datagram route for
small racing inputs and repairs. The existing WebRTC path remains the fallback;
setup and lifecycle messages keep their existing delivery. Input queues are
bounded, repair history is batched and old unsent progress reports can be
replaced. Final racing inputs remain immutable. The route is not available on
every network and does not guarantee a particular frame rate or input delay.

## Spectators and player swaps

Turn on **Spectator-capable lobby** before creating the room. Guests choose
**Watch Race**. The host can use **Make spectator / Make racer** while waiting;
making a racer requires a free racing place and clears Ready.

Spectators can view **All splits**, **Follow player** or the **T.T.-style
director**. Original vehicles can use its cinematic view; custom GPU-rendered
cars use safe racer cameras. D-pad left/right changes racer and C-up changes
camera mode. Spectator controls never become racing input.

Racers can offer a place and spectators can request one. The host approves
under **Player swaps**. The handover uses an agreed confirmed checkpoint;
there can be a short pause. The replacement inherits that racer and race
progress, with character/vehicle changes waiting for ordinary selection screens.
The outgoing racer becomes a spectator and is not an input relay.

Joining a running race as a spectator through the directory requires the
separate service flag to be enabled. It still needs a committed match
descriptor, compatible content and checkpoint catch-up. It never enables
late racer entry. A slow spectator is outside racing input/scene agreements
and can request a fresh viewing checkpoint. See [Spectators](SPECTATORS.md).

## Returning, leaving and interruptions

The host can return everyone to the lobby without closing it. The retained
party is advertised again only when the native runtime is genuinely waiting.

A spectator can leave without ending the race. In player-hosted Adventure,
a [CPU can cover a guest's seat](#online-adventure). If a required input
owner cannot be replaced, the session may return to the lobby.

In a lobby with host handover enabled, the host can offer ownership to
another connected player while the room is waiting. The successor must accept
and all connected members must complete the transfer before the next match can
start. The original Online Adventure save stays with its owner. If the current
host leaves or disconnects before the transfer completes, the room closes.

If the directory is unavailable, already admitted native peers can still
ready, check the connection, start, race, return or leave. Discovery and new
admissions recover separately. Reconnecting must not reset an approved long
mod transfer. Changes to privacy, lock, phase, invitation/key or capacity can
revoke admission; an ordinary roster/account refresh does not revoke approved
preparation by itself.

## Mods, saves and achievements

The host is the Mod Master. Its enabled tracks, characters, cars and code
settings form the frozen session identity. Clients review the required set,
approve executable code and consent to preparation. Matching installed data
or verified caches are reused, including locally disabled copies; only missing
payloads need transfer. Downloading, reconstruction against your own ROM and
verification must all finish. Cached names alone do not prove compatibility.

Verified received content can remain as inactive library entries. It does not
replace your offline activation choices. Custom cars are visual replacements
but their catalogue and per-racer choices are part of admitted online state.
No ROM or personal save collection is shared as a mod download.

The host owns persistent online Adventure progress. Continue, copy personal
progress and start fresh remain explicit choices. Clients and spectators use
session-owned copies; they do not overwrite personal Adventure or Controller
Paks. Only confirmed rollback progress can persist. Watching and development
sessions do not award gameplay achievements. See [Saves](SAVES.md),
[Vehicles](VEHICLES.md) and [Magic Codes](MAGIC_CODES.md).

### Eight-player Adventure

Before creating a player-hosted lobby, turn on **Adventure** in **Host
settings**. Set a capacity from two to eight racers, select your Online
Adventure save and choose **Public** or **Private**. All participants need a
matching expanded engine. The host's Adventure rule enables JOINTVENTURE for
the whole group. You do not need to install or enter a separate Magic Code.
In expanded [official lobbies](PUBLIC_LOBBIES.md#starting-an-official-race),
choose Adventure or Tracks after character selection. Official Adventure uses
a fresh, fully unlocked save. It leaves personal campaigns untouched.

- In the hubs, everyone drives. The leader opens doors and triggers events.
  After an ordinary race the best-placed human takes the lead. Any racer
  can collect a world key. The leader's camera follows hub cinematics.
- One racer at a time can talk to Taj. Other players keep driving. Changing
  vehicles affects only the visitor.
- Races fill unused seats with computer drivers. In a boss event with eight
  humans, the last-placed racer drives the boss. Any other human can beat it.
- In battles, egg challenges and banana challenges, the leader and the
  highest-placed remaining drivers take four seats. The rest watch this event.
- With three or more humans, Adventure uses flat water. The separate
  Joint Venture Splitscreen mod stays out of online sessions.

In an eight-human race, all eight seats must finish before progress is
awarded. Boss events and challenges use their own win conditions.
Turn Adventure off for normal Tracks play. Compatibility Mode supports
Tracks only. Local multiplayer retains its existing Adventure rules.

## Local view and presentation

**Your online view** offers **Original split-screen** or **My racer fullscreen**
for eligible races with up to four active views. Each driver chooses their
layout and can adjust local name and position labels, sizes and fading. Shared
menus and results keep their normal layout. In expanded Adventure, each
driver gets their own view in the hubs. When
ownership is incomplete, presentation falls back to the original view.

Input profiles, texture packs, renderer settings and master volume stay local.
Simulation-affecting camera/detail values and admitted code settings cannot
be changed privately. General independent high-LOD/scenery parity is not
qualified by this release. Fullscreen does not remove the work of simulating
other racers. See [Graphics](GRAPHICS.md) and [Sound](SOUND.md).

## Transport, compatibility and support

The website API provides worldwide discovery, account presence and bounded
admission. PeerJS/STUN still establishes the existing direct WebRTC connection;
Rollback carries the match. The website does not relay gameplay frames. There
is no bundled TURN service or universal NAT traversal.

### Online Adventure

If a guest disconnects during a player-hosted Adventure race, a CPU can take
over after the remaining clients agree on a checkpoint. The lap clock keeps
running. The room closes if the host disconnects during play.

To reclaim an eligible seat in a **private Adventure**, sign in with the
same account and rejoin as a [spectator](SPECTATORS.md). If offered, choose
**Rejoin now** or **Return after this race**. Wait for host confirmation
and the agreed handover before driving. Reconnecting alone leaves the CPU
in control. Each departed seat is handled independently.

### Race voice

On desktop, open **Sound > Microphone** to pick a device or use the system
default. Select **Test microphone** and speak. The meter runs for ten seconds
or until you stop it, leave Sound or switch away from the launcher. Test audio
stays on your device and is discarded. Switch to **Listen only** or turn voice
off before testing. Use **Refresh devices** after connecting a headset.
If a saved microphone is missing, select another device before speaking.

Race chat and Proximity work in expanded lobbies, Adventure hubs and races.
Everyone who opts in as a driver can hear you in the waiting lobby, even
in Proximity. A yellow ring around a driver's overhead portrait indicates speech.
Voice pauses during a scene change. A disconnect, a lost microphone or
a change of account can require you to enable your microphone again.

Voice starts off in every expanded room. Choose Race chat or Proximity to
listen. You can mute individual drivers, change volume, or select push to talk
or an open microphone. Use headphones to reduce echo. The Web Launcher asks
for microphone permission only when you choose to speak.

In game, Proximity fades with distance if either driver selects it. Only
current drivers exchange audio. The room forwards short voice
packets to eligible drivers. A busy connection drops audio before adding
more voice traffic. Changing seats or leaving disconnects voice. Check the
microphone indicator after a focus change or a race ends. Game recordings
exclude voice. Compatibility Mode uses the original four-player protocol.

### Vehicle bundles

After you approve a lobby's mod list, the launcher can download a Library
vehicle ZIP once and match individual karts by size and digest. It checks
each required member and the prepared game resources before joining.
A failed check keeps the driver out of the race. Public Lobby 1 stays
stock. Check the room's pack label before joining Public Lobby 2 or 3.
Restrictive firewalls/mobile networks can still block a direct route, and peers
can see each other's public network addresses.

Native X25519 key agreement, XChaCha20-Poly1305 authentication and WebRTC DTLS
protect admitted traffic. Public rows contain no reusable lobby code or
credentials. The native host remains authoritative for controller ports,
roles, lock, mod/save consent, Ready and start.

Admission checks build/protocol, linked replay engine, ROM, Patch Pipeline,
gameplay/Magic Codes, prepared resources, save/checkpoint proof, architecture
and floating-point policy. Matching engine IDs alone do not prove that a mixed
x64/ARM64 session is admitted or hardware-qualified. Do not bypass a mismatch.

For a failure, keep host and client logs from the same attempt, package names,
ROM revision, racer/spectator count, enabled mods, delay/window and exact scene.
Distinguish input waits, replay work, loading and rendering. Remove private
codes, credentials and paths before sharing. [Troubleshooting](TROUBLESHOOTING.md)
lists the relevant recovery steps and log locations.

## Initial startup presentation

Starting from the lobby fades into **Syncing Game / Getting everyone ready...**,
using the circular logo, scrolling clouds and grey caption from offline startup.
The game renderer keeps that screen through initial admission and fades it away
after a real ready presentation. It does not release peers on a timer or show
an invented completion percentage. Open Launcher or Escape/B uses the ordinary
stop/end-match path. Later course transitions keep their existing presentation.
Renderer creation can still cause a brief native window transition before the
UI can draw. See [Launcher](LAUNCHER.md).

### Driver pictures

In expanded races, an available shared profile picture marks each human
driver on the minimap. The same picture appears at the top right of that
driver's character portrait on the Rankings screen. A gold ring marks
your own driver. Unavailable or hidden pictures leave the game artwork
visible. The thumbnail follows the driver occupying the seat, including
a spectator who takes over.

The launcher sends a small copy to the room, including spectators. You
can disable profile picture sharing in your online profile. The Web
Launcher also has a sharing control in the race voice panel. You can
use it with voice off. Pictures stay out of replay data.

### Public lobbies and player-hosted races

Public Lobby 1, Public Lobby 2 and Public Lobby 3 keep their numbers across
mode changes. Each runs one race at a time. Desktop and Web follow
a waiting Compatibility Mode group when the combined group fits and the ROM revisions
match. Once a countdown starts, older clients wait until the current group
releases the lobby. A full group never loses seats to a mode change.

Player-hosted races use the host's connection. Choose **Public** for a
listing or **Private** for code-only access. Set the number of racers and
enable spectators before starting. Expanded racing supports up to eight
racers and eight viewers. These sessions end when the host leaves. They
do not use one of the three official slots.
