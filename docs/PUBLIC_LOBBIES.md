# Public lobbies and online presence

Use **DKR-R Online** to connect, browse **Public / Friends** and host
a **Private / Public** lobby. These are additions to the existing launcher
layout. No website frontend or new standalone account is required.

## Starting an official race

1. Choose a supported US ROM and assign a local controller or keyboard.
2. Sign in and open **DKR-R Online → Open lobbies → Public**. Select one
   of the three official lobbies and join as a racer.
3. Check your connection and select **Ready to Race**. Once at least two
   racers are present and all racers are ready, the countdown starts.
   Stay connected through route selection and game preparation.

Select **Join** in any of the three official rooms. After character
selection, the group chooses **Adventure** or **Tracks** on the in-game
Game Select screen. To start a four-racer session with older clients,
check **Compatibility Mode** before joining an empty room. Compatibility Mode uses Tracks.
Official Adventure uses a fresh copy of the fully unlocked official save.
It never loads a personal campaign or writes to it.

Public Lobby 1 always uses stock
content. Lobbies 2 and 3 allow approved packs when available. To choose
your own mods, share a join code or continue an Adventure, open
**Host / Quick Join**.

In expanded mode you can watch a race in progress if a spectator place
is open. To exchange places, the driver offers their seat to the viewer
and the viewer requests that driver's seat within 20 seconds. Keep playing
until the handover completes. The outgoing driver stays to watch. If a
driver disconnected, their seat must first clear the reconnect window.
A pending request alone never displaces a connected driver.
Signed-in Friends lists sync across devices. You can use the same account
in the desktop and Web Launchers.

## Sign in once

Choose **Sign in with Discord** and complete the normal browser pairing flow.
An existing Mod Library sign-in is shared with Online. Signing out or switching
accounts updates both uses. Local play and achievements do not need sign-in.

Enable **Keep me signed in** before signing in. Windows uses DPAPI. Linux uses
the desktop keyring where available. Without one, including Steam Deck Gaming
Mode, the launcher offers device storage in your profile with owner-only file
permissions. It contains a remembered sign-in credential, so keep that profile
private. Turning remembering off removes the saved sign-in. After upgrading a
session-only installation, sign out and sign in once to save this device.

## Disconnected after the countdown

Check the room mode and US ROM revision. Desktop and Web support
expanded rooms with eight racers and eight spectators. Compatibility Mode lets up
to four racers play with v1.0.20 and v1.0.21 clients. Each lobby number runs one race at a
time. An older client waits during an expanded countdown or race. When a
waiting group fits the four-player limit, the launcher can follow it automatically. You
can also select Compatibility Mode in an empty room. On desktop the bundled launcher
opens the selected lobby. Reopen the main launcher to return to expanded mode. Linux
and Steam Deck AppImages include both modes.

A GameCube adapter can stay connected. During online startup the game now
keeps local Controller Pak and rumble hardware out of the shared state.

## Public and private rooms

**Public** shows advertised public rooms from the shared worldwide service.
Use **Request to join** for a racing place or **Spectate** where available.
The existing friend/code join controls also offer Racer / Watch Race. Available
places are checked again by the service and native host; selecting a card is
not a reserved controller port or permission to skip approval.

Hosting defaults to **Private**. Private rooms are absent from the public list
and use the existing friend/invitation or lobby-code route. Valid friend invite
capabilities retain their normal admission behaviour. Ordinary code requests
still need host approval. Hide the displayed code while streaming.

**Appear offline** hides friend presence and changes public hosting to private.
It is not the aggregate-count disconnect control. **Disconnect Online** removes
this launcher instance from service presence. Blocking, declining, locking a
room or changing visibility must not be bypassed by a cached public listing.

An existing private lobby created while the service was unavailable remains
private under its original native workflow. Connect first, then recreate that
room to publish it. Existing peers do not acquire new account identities silently.

## What the online total means

The total counts connected authenticated accounts, including private rooms
without listing them. Several instances of one account count once, with a
maximum of five connected instances per account. It does not count every
offline player, connected controller or spectator separately from their account.

Heartbeats run about every 20 seconds. A clean disconnect removes presence;
a crashed or sleeping launcher can remain visible for up to the 60-second
lease. Counts/listings can therefore lag briefly. Reconnect rather than making
duplicate rooms if your connection drops.

## Discovery and gameplay have separate jobs

The existing authenticated library API supplies account authority to one
worldwide directory. The directory keeps presence, public summaries, room
visibility and short admission reservations. Public summaries exclude reusable
codes, tokens, account identifiers and transport addresses.

In player-hosted games the host checks capacity, role, approval, exact
content, saves, Ready and start. Admitted peers can remain connected during
a directory outage that prevents new joins. Official lobbies coordinate
the session centrally. In both cases, each racer's client runs the game and
handles Rollback locally.

Approved preparation can outlast a directory reservation without restarting a
long mod transfer. Real authorization changes, including locking, privacy or
starting, can revoke unused/obsolete admission. Benign account refresh and
roster notifications do not revoke approved work by themselves.

### Room packs and race voice

Public Lobby 1 stays stock. Public Lobbies 2 and 3 can list a curated
vehicle pack in expanded mode. Choose a room, review its exact requirements
and approve Sync with Host to download missing karts. If a pack changes
while you are joining, refresh the list and check the new selection.
For a race without mods, choose Public Lobby 1.

Driver voice is opt-in for expanded races. See the
[voice and vehicle options](ONLINE_MULTIPLAYER.md#race-voice).

The launcher starts an isolated four-player engine for compatible Classic rooms.
The release stores this engine in `tracks.dkrpack` and verifies the packaged
files before use. Keep the package intact. A four-seat expanded room still uses
the expanded rules and cannot join a Classic session.
