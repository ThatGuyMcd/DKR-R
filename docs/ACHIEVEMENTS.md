# Achievements

Open **Achievements** to browse 94 goals. Sign in with Discord in DKR-R
to sync your personal collection on Desktop and Web. Earned badges and the
highest progress for each goal are combined across devices. The earliest
known unlock time wins. Your pinned goal, notification settings and
Adventure saves stay separate. Sync retries automatically after interruptions.
This does not submit times, verify records or connect to RetroAchievements.

Signed-out play keeps its own local collection. To add progress that belongs
to you, open **Achievements > Settings > Import device achievements** on
Desktop or use the import option on Web and confirm. Shared devices never
add these badges to another account automatically. Signing out returns to
the local collection. The signed-out reset applies only to that collection.

To start over on every linked device, open **Achievements > Settings** on
Desktop or **Achievements** on Web. Choose **Reset synced achievements**
and confirm while online. Devices discard progress from before the reset
on their next sync. Adventure saves, exported files and signed-out badges
are unaffected. Wait for confirmation before playing again.

The objectives cover 20 T.T. times, 20 developer times, 20 Adventure Two
silver-coin races, five fully upgraded power-ups, ten five-balloon character
challenges and 19 adventure/key/trophy/boss/collection goals. Objectives are
inspired by Delmaru's original DKR achievement set; implementation, wording,
badges and sound are DKR-R work, without RetroAchievements integration.

## Browse and configure

Search, filter by category/status and sort the list. Pin an unfinished goal to
keep it visible during play. Controller A opens an entry, B returns and LB/RB
changes status filters. Search has an on-screen keyboard.

Settings controls notification position, size, duration, sound and motion.
Earned goals show a rounded notification and optional chime.

The Badge Gallery presents your collection in a grid. Search by goal, filter
by category or status, and sort by collection order, recent unlocks or progress.
Open a badge for its criteria and pin it to track the goal. **Settings** contains
notification controls and collection backup and recovery.

## Progress and existing saves

Signed-out desktop progress lives in `achievements/progress-v1.json` in your active user-data
folder, separately from Adventure EEPROM. Updating DKR-R, changing ordinary
mods or deleting an Adventure does not automatically reset the collection.
Backups are separate. Import/export uses `DKR-R-Achievements.json`; importing
merges earned achievements rather than deleting your own.

Load an existing Adventure, then use **Recognise existing progress** if you want
provable save milestones credited. Recognised entries are labelled. Time
trials, power-ups and five-balloon session challenges still need qualifying
gameplay. Max Out Save does not itself generate unlocks.

T.T./developer goals need the specified original, three-lap, non-mirrored Time
Trial and vehicle, using the race timer rather than presentation FPS. Silver
coins need eight coins and first place in the same original Adventure Two race.
Trophies require gold. Balloon goals belong to one adventure/session, not totals
combined across save slots or five previously loaded balloons.

Cosmetic mods can retain eligible goals; custom courses/cups do not replace
original-course requirements. Custom character models retain their base driver's
gameplay identity. Multiplayer item goals count local human racers. Rollback
uses confirmed observations. Spectator viewing and development tools do not
award gameplay achievements.

Tracking observes game state without editing the save. Progress writes are
atomic with backups; storage failures appear on the page while play can continue.
Portable mode selects a different profile and therefore a different local
collection. See [Saves and data locations](SAVES.md).
