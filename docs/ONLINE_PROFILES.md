# Online profiles, pictures and remembered sign-in

Online and the Mod Library use the same Discord account and display name.
Open **DKR-R Online → Online Profile**, edit the name and choose **Save profile**.
The same name appears to friends and in the Mod Library. An active lobby keeps
its current name until you leave. A failed save keeps your draft for retrying.

## Player Stats

Open **Play → My Game → Player Stats → Privacy** to change your choices.
The launcher asks when it loads your stats settings after Discord sign-in, including
on the first launch for existing accounts that have not reviewed them on this device.
Choose directly in the prompt, open Privacy, decline all or ask again next time.
While review is pending this device pauses signed-in stats collection and reporting.

| Choice | What it does and why |
| --- | --- |
| Track on this device | Builds your local history of active time by day and mode (offline, hosted or public), finishes and wins. Pauses, spectating and replays are excluded. |
| Sync privately | Combines your activity across devices. DKR-R receives your account ID, play intervals by day and mode, finish timestamps and whether you won. Turning sync off leaves earlier history intact. |
| Community totals | Uses synced playtime to show how much the community plays. Only combined totals for groups of at least five are shown. |
| Share my platform | Sends device type, operating system and client for charts showing which platforms people use. Your latest setup counts for 30 days. |

Tracking is set per device. The other choices apply across your account. Guest
activity stays local. Player Stats does not collect real names, email addresses
or Discord messages. Discord profile imports are a separate choice.

## Pictures and friends

**Change profile picture** lets you preview a PNG or JPG, use your Discord image
or return to initials. **Save Picture** applies the selected picture and sharing
choice. Sharing is optional. Other players only receive the selected picture
when sharing is enabled; the original file and its metadata are not uploaded.

Discord sign-in offers separate choices for importing its display name and
image. Sign out and back in once if the account predates the profile API update.
The Friends tab uses compact cards, with **Add a friend** above Search. You can
also send requests from eligible lobby player cards. The other player still
needs to accept the request.

## Staying signed in on Steam Deck

Enable **Keep me signed in** before signing in. Linux uses a desktop keyring
where available. If there is no keyring, the launcher can keep the device
credential in your profile using owner-only file permissions. This works in
Gaming Mode and Desktop Mode when they use the same application profile.
Protect that profile like a remembered login. Turning remembering off removes
the saved credential. Windows continues to use DPAPI.

After upgrading from session-only sign-in, sign out and sign in once to save
the device. A different Linux user or portable profile has separate storage.
