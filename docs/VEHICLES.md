# Custom vehicles

DKR-R supports custom **cars** from Syeo's `.dkrkart` exports, either directly
or inside a ZIP. `.dkrhover` and `.dkrplane` are reserved for future formats;
custom hovercrafts and planes are not supported by this release.

## Install and choose a car

1. Use **Installed Mods → Import mods → Custom vehicles**, or install a car from
   the Mod Library's **Vehicles** category.
2. Enable the imported entries under **Vehicles**.
3. Start **Track Select**, choose a character and the native Car vehicle type.
4. Scroll between **Vanilla** and enabled custom cars. Left/right changes car,
   A confirms and B goes back. Each player keeps their own choice; duplicates
   across racers are allowed.

Vanilla uses the existing vehicle for your chosen character. Custom cars change
vehicle visuals only; they do not supply a driver or new physics, collision,
handling or voices. Adventure does not use custom cars. Unsupported character
exports retain Vanilla safely rather than hiding guessed model geometry.

The importer recognises an identical `.dkrkart` inside a ZIP or on its own,
so importing both forms creates just one installation.

Custom cars follow the racer's lighting, including wheel orientation,
environment colour and brightness. Each detail level uses its own geometry
for normals. Larger texture tiles preserve the lighting across seams. Existing
cars work without re-exporting.

Diagnostic logs contain `[custom-vehicles][lighting]` with the racer, view,
LOD and captured light values. Lighting samples travel with that draw's
commands, so the decoder cannot pick up a later racer's or view's globals.
These test builds have new compatibility IDs from the existing vehicle
adapter ledger; use matching builds for online tests.

Enabled cars can be chosen for CPUs in Track Select. A CPU keeps its choice for
that race and can have another on the next race. This changes appearance, not
character difficulty or handling. Custom CPU characters are a separate option.

## Updated vehicle exports

Syeo's `original-resolution-v1` cars are supported, including
Brute v2. Import the original `.dkrkart`; you do not need to rename it or
shrink its images. Larger PNGs are prepared as small material tiles once
during import, keeping their original pixels and the native memory limits.
This can add triangles. Exports exceeding the preparation budget still
receive an error rather than raising the renderer limits.

The explicit revision 1 driver seating contract uses raw native model
anchors. Older exports keep their existing placement rules. Source files,
archive hashes and installed copies are not rewritten by this support.

Disabled boost anchors use the native effect position. Enabled custom
boost anchors and unknown explicit revisions are not supported yet and
are rejected with a specific error. Custom hovercrafts and planes remain
unsupported.

## Online and managed installations

The host's enabled car catalogue is frozen for the lobby. Clients reuse exact
installed exports or prepare missing packages through normal consent and
verification. Per-racer choices are agreed Rollback state, not local texture
preferences. Recreate the lobby after changing its enabled catalogue.

Store-managed cars use installation receipts and the normal Update / Repair,
duplicate and recoverable transaction flows. Keep receipts and retained editions
when diagnosing an interrupted install. A same-name file is not proof of identity.

The website and launcher display **Vehicles**. Explicit historical ROM patch files retain their separate importer route.

See [mods and installation](MOD_LIBRARY.md), and [Online](ONLINE_MULTIPLAYER.md).
