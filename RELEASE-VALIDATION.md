# Release validation

## v1.0.21 desktop hotfix

The v1.0.20 Windows and Linux clients could disconnect at the end of the
official lobby countdown on either supported US ROM. In isolated sessions
the coordinator reported different starting game states when a Modern
desktop with **Multiplayer music** on joined an Accurate or browser player.
The fix keeps the official starting state independent of this setting.
Verify that players reach the first confirmed frames with different local
preferences. Also check a player-hosted session and a v1.0.20 client with
the option off. A successful process exit alone does not establish a start.

In isolated Linux tests, ten two- to four-player launches produced 195
matching state samples and no mismatches. Two negative tests reproduced
the refusal with an older Modern client still using Multiplayer music.

Three paired first-join tests used 36 real character patches totalling
44,445,147 bytes and a simulated 50 ms delay on each of 74 requests. Median
Library download and verification time fell from 6.51 s to 2.42 s. Every
file matched its expected digest. Repeat joins made no requests. These
figures exclude game reconstruction and live internet conditions.

The release targets Windows x64 and both Linux architectures. Steam Deck
uses the Linux x86_64 payload. ARM64 checks run under QEMU. No physical
ARM64 or Steam Deck test hardware was available.

## v1.0.20 desktop release

The release targets Windows x64 and Linux x86_64 and aarch64. Steam Deck
uses a byte-identical copy of Linux x86_64. Verify the archive contents,
mod workers, Linux dependencies and Rollback identifiers for each build.
Check the signed updater against the final downloads and exercise upgrades
from v1.0.19 in a separate profile before publishing.

### Gameplay and content checks

The following results come from private trials of the v1.0.20 gameplay code.
They are separate from package verification and live service availability.

| Area | Observed result | Limits |
| --- | --- | --- |
| Lobby start | 60 consecutive starts across three private rooms, with two to four racers. All 1,146 shared game state comparisons matched. | Public rooms were left alone. A separate Linux menu fault did not recur and its cause remains open. |
| Recovery | Host and racer startup failures could return to the same player-hosted room and retry. | Recovery in live Official Lobbies remains unverified. |
| Custom tracks | All ten available Library ZIPs passed local import and cache checks. Interrupted installs recovered in repeated trials. | The trials used a private catalogue. No physical power loss was induced. |
| Legacy content | 62 character packages were checked against both US originals and both selection orders. | Single-edition patches still need the matching original. Other mod types need their own coverage. |
| Custom arenas | Seven Windows/Linux sessions covered four battles and one egg challenge. All 1,177 common state comparisons matched. Two racers reached results and a rematch in Boiler Bay. | No custom banana map was available. Other endings, rematches and all egg objective transitions remain unverified. |
| Cross-play | A private Chrome and Windows race reached completion through three simulated network disruptions. | Production service behaviour and live Discord invitations remain unverified. |
| Platform coverage | Windows, Linux under WSL and a private browser build took part in testing. ARM64 CPU checks use QEMU. | No physical Deck controller or suspend test, native ARM64 GPU test or Mac wake test was available. |

Per-racer status needs a host that supplies progress. Invite links require
the matching site and optional launcher registration. The desktop packages
do not deploy website or coordinator changes. Use Quick Join with a code
when a link is unavailable.

## v1.0.19 desktop release

The release checks cover the Windows x64 ZIP and Linux x86_64 and aarch64
AppImages. Steam Deck uses the Linux x86_64 payload. Compare the Rollback
identities across packages, read each archive back, check both Linux dependency
sets and probe the packaged mod worker. Verify the signed update manifest
against the exact downloads before publishing.

The automated tests cover Rollback scheduling, snapshot recovery, graphics
settings, replay handling and updates. The ARM64 checks use QEMU. These
checks do not establish physical GPU or Steam Deck coverage, or guarantee
network quality in a live race.

## v1.0.18 desktop release

The local release handoff records the exact source commit, per-platform
build and archive checks, updater verification and device coverage. The
Windows ZIP and both Linux AppImages use the same release source and include
the Japanese offline payload. The Steam Deck download uses the same bytes
as the Linux x86_64 AppImage. Consult the handoff evidence for the results,
including which checks ran under emulation. It records captured soundtrack
playback in Adventure test sessions on both US revisions and the fallback
to original music when a configured file is missing.

## v1.0.16 local review

The candidate includes the contributor history through upstream commit 669b916
and the local integration changes. The local release handoff records its exact
commit, build and updater evidence, package hashes and remaining device checks.
Only publish from the approved release commit after the compatibility review,
platform qualification and signature verification are complete.

The checkpoint contract changed upstream. Verify both US revisions and use
matched v1.0.16 packages to test online. Retest replay verification and Cloud
Saves against isolated test storage before drawing conclusions about this build.

## v1.0.15 release preparation — 8 November 2026

This records local preparation since the public `Version1.0.14` release at
`fbae505f9fe2dae63d3a351aa3a82da2b4e7dae1`. No push, tag, upload, draft or
publication is part of this handoff. The external handoff records the exact
local source commit, final package hashes, signatures and detailed evidence.

## Included changes

Online input recovery, reusable rollback checkpoints, buffered confirmed
spectators and live host settings are joined by storage cleanup, the pinned
Play bar and controller fixes, native selected-character labels, the widescreen
initials keyboard, isolated file dialogs and improved crash context. See the
[release notes](docs/PUBLIC-1.0.15-NOTES.txt), [changelog](CHANGELOG.md) and
[documentation review](docs/DOCUMENTATION-1.0.15.md).

Current first-party sources and existing baselined compatibility layers carry
these changes. No protected dependency, RecompiledFuncs, RecompiledPatches or
frozen capsule bytes are edited or repinned. Both ROM revisions and their owned
payloads remain in the checked integration. New owned identities require
matching complete packages. Local preparation is not approval of a cross-play
compatibility-breaking merge; the repository's both-owner rule still applies.

That describes how v1.0.15 was built and validated. The layers and the capsule
have since been folded into first-party source
([migration map](docs/fold-in/MIGRATION.md)); the validation record below is
unchanged.

## Current build and package coverage

The release handoff supplies Windows x64, Linux x86_64, Linux ARM64 and the
exact Linux x86_64 AppImage copied under its Steam Deck name. Its receipts bind
the current source audit and complete allowlisted files, including the new
private file-picker helper. ZIP/AppImage contents are read back against those
receipts. Linux ELF inspection and packaged helper probes are separate checks.
ARM64 checks use QEMU with a target sysroot; they do not qualify a physical GPU,
desktop portal or controller. Platform exclusions remain in [Platforms](docs/PLATFORMS.md).

The separately supplied v1.0.22 Apple silicon build targets macOS 12 or later.
The manual ZIP and the updater ZIP contain the same signed app. Checks covered
the executable signature and code pages, resource hashes, file modes, both
symbolic links and extraction of all 49 entries with the native updater under
Linux. macOS launch and Gatekeeper checks still require a Mac. The shipped
app lacks the updater helper, so future installs are manual.

Fresh Release host runs passed all 172 tests on Windows and all 172 on Linux.
Guard/tooling, metadata, source-asset checks, installed hooks and
document links must all pass before the source is frozen. Final outcomes,
including any failed attempt or rerun, are retained outside the repository.

The reviewed packages passed eight Windows and four AppImage startup cases:
both ROMs, manual and automatic startup, D3D12/Vulkan on Windows and software
Vulkan under WSL. The initial six-second Linux run missed first presentation
in one v1.1 case while the twelve-process lobby ran; it exited cleanly. The
complete rerun allowed fifteen seconds, kept the same presentation checks and
passed all four cases. Both attempts are retained. WSL/software graphics are
not Steam Deck frame-rate qualification.

## Character labels, initials and crash repairs

The selected-character native fixture passed 39,778 checks. A real long-name
Wario package reproduced the missing upper label before the repair and showed
it afterwards. Three fresh WSL software-Vulkan launches exercised eight real
characters, both rows/all four physical stage slots, shoulder browsing and
4:3, 16:9, 16:10 and wide resizing, each stopping cleanly after 90 seconds.
L/R label controls were detected in 48 fixed-size selected-state captures;
this checks the draw path, not OCR of every name. Names and resize layouts
were inspected separately. Rayman displayed a label, but the exact reported
session-dependent Rayman omission was not reproduced. Physical four-controller
visual acceptance remains separate. See the [visibility record](docs/notes/2026-11-08-character-label-visibility.md).

The initials fixture executes freshly generated draw code for both revisions,
all selections, fractional scrolling and three menu heights. It checks glyphs,
SP/DEL/OK, state restoration and unchanged initials/input state. The normal 4:3
clip remains at that aspect. See the [menu record](docs/notes/2026-11-08-menu-ui-repairs.md).

Native crash/picker tests cover fault context and binary identities, redaction,
child crashes, malformed replies, timeout/cancellation, parent lifetime and
Unicode paths. Earlier same-module qualification included real GTK dialogs,
sanitisers and 250 rapid Windows consent toggles. Those earlier checks retain
their original package scope. Private matching symbols are retained separately.

The supplied three archives contained logs/manifests, not actual dumps. Dialog
isolation contains the shell/dialog failure route; the exact original trigger
is unproved. The Windows graphics-startup access violation and Linux gameplay
SIGSEGV remain unresolved. Better fault context is not a claim to fix either.
See [crash reporting](docs/CRASH_REPORTING.md).

## Storage and UI coverage

Startup cleanup runs once per application launch and can continue at background
priority during play. Successful Store installs clean their own verified
outputs without a global rescan. Live online resources retain leases; saves,
ROMs, installed content and current/previous recovery remain protected.
Recognised original dumps older than 30 days require a separate manual choice.
See [Storage](docs/STORAGE.md).

Earlier storage qualification covered retained editions, interrupted retirement,
linked files, Windows paths, leases and actual idle/gameplay checks. Its native
four-racer/eight-viewer baseline exited cleanly with zero racer input waits;
viewers replayed 1,396–3,289 race frames. This was a same-PC pre-menu/crash
build with no added network latency, not the final package bytes.

Play now has initial launch focus without a focus trap, conditional edge-aligned
scrolling, a transparent child and a full-width footer with a narrower centred
button. The left stick excludes the sidebar navigation switch. Session mods
has no tooltip. Save Manager's pending-change bar also reaches the panel edges.
The launcher and overlay share these changes; active-game editing restrictions
are unchanged.

## Earlier online timing qualification

The 7 November mixed-platform run followed the spectator-budget correction.
Resetting its timestamp on every pump had discarded fractional milliseconds;
retaining that time fixes starvation without changing bandwidth/burst limits.
The regression exercises high-frequency pumping, bounded bursts and clock reversal.

A Linux AppImage host, three Windows racers and eight late Windows spectators
completed a same-PC controlled wire test: measured 150/450/750 ms RTT, ±25 ms
jitter per direction, 1% packet loss and 200 ms spikes. One viewer also received
a temporary four-second RTT burst. All 12 exited cleanly; viewers replayed
835–3,041 race frames. Cumulative racing input waits were 0 / 0 / 16.677 /
10.114 ms. Racers had zero spectator-checkpoint waits. Auto delay was ON and
the window was 20, while fresh profiles still default to 14. Independent clock
checks before, twice during and after stayed within 5 ppm; temporary calibration
and scoped shaping were restored afterwards.

These measurements predate the storage/UI/crash follow-ups. They remain useful
coverage of the unchanged online work, not exact-byte qualification of the new
packages, separate-machine WAN testing or controller-to-screen latency.
The external handoff preserves the original results and failed earlier attempts.
A fresh native Windows full-lobby smoke test on the current runtime completed
with four racers and eight late viewers. All 12 exited cleanly, all racers
logged zero racing-input and spectator-checkpoint waits, and viewers replayed
1,627–2,531 race frames. Its package/runtime hashes are retained in the handoff.
This is a same-PC baseline without added latency; it does not replace the
measured mixed-platform wire test. Later package documentation refreshes must
retain the tested executable bytes or repeat runtime qualification.

Live-edit qualification also completed five prediction changes
(14 → 20 → 2 → 20 → 6 → 20), Auto/manual switching, client rejection and queued
cancellation with four racers. Deliberately small windows under high latency
caused waits. This establishes safe live edits, not zero-wait performance.
Earlier [playability](docs/notes/2026-11-04-online-playability.md),
[full-lobby](docs/notes/2026-11-06-full-lobby-playability.md) and
[live-settings](docs/notes/2026-11-07-live-host-settings.md) notes retain their
original private-build scope.

## Remaining acceptance

Physical Steam Deck LCD Wi-Fi in Gaming/Desktop Mode, separate machines/WAN,
physical ARM graphics, four-controller feel, audio and suspend/resume require
device checks. Native tick rate, rendered FPS and input-to-screen latency are
separate measurements. Neither locked 60 FPS nor pause-free play at arbitrary
latency is guaranteed. Confirmed spectators do not supply racing inputs but
still consume bounded host CPU and bandwidth.

The vanilla online car textures/remote wheels remain unresolved. Draft
translations, experimental graphics/haptics and custom battle-map requirements
remain. The read-only GitHub issue snapshot is in the handoff; preparation does
not close reports or claim unrelated fixes.

## Review and update signing

The first main-branch CI push exposed a shallow-checkout configuration problem:
the Repository Safety job could not read the historical blobs used by the pinned
capsule check. Its tooling checkout, the three platform host workflows and the
nightly full sanitizer suite now fetch history. This changes CI configuration,
not runtime code or package executable bytes. The original failure and corrected
CI results are retained separately. The owner published v1.0.15 during this
follow-up: its tag, source ZIP and signed manifest remain bound to the prepared
commit `d2925302d961b46a8492cb3da2169f290ea724b6`. The CI-only main-branch follow-up
does not replace or re-sign those published assets.

The proposed tag is `Version1.0.15`. Commit the complete reviewed source locally
before signing the finished packages with the existing trusted key. The signed
manifest binds that exact commit and package bytes. Verify the signature after
copying and qualify upgrades from the exact public v1.0.14 package: normal,
corrupt-stage rejection, interrupted replacement and legacy-layout migration.
Synthetic profiles are used; real player data is not an update fixture.

Read the handoff's document review, GitHub release text, final validation and
upload list before approving publication. Evidence, profiles, private symbols
and signing material are not public release assets. Previous
[v1.0.14 validation](docs/history/RELEASE-VALIDATION-1.0.14.md) remains available.
