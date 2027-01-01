# Online identity

## Releasing a compatible update

Change `VERSION` for a new package. Keep the root `NETWORK_COMPATIBILITY`
at `1.0.22` while releases can play together. CMake reads this one-line
`major.minor.patch` value for public room listings, invitations and the
release component of the peer fingerprint. Package labels and build numbers
remain independent. Neither a package version nor a CMake cache override
changes the network release.

The network pin remains `1.0.22` in the v1.0.29 package. It identifies the
expanded room family. Peers must also agree on the protocol and the
[rollback contract](#owned-rollback-contracts) for their ROM revision.
The separate four-player client handles [Compatibility Mode](../PUBLIC_LOBBIES.md).

For an incompatible release, coordinate the new pin with the directory,
official coordinators and web launcher. Drain the previous official grids
before switching them. Check a compatible join and a mismatched rejection
on both US revisions. Update the pinned test in
`runtime-recomp/tests/online_identity_tests.py` and run
`python scripts/check.py --suite guard,tooling`. The pin does not replace
protocol, game, mod, patch or owned-engine checks.

## Owned rollback contracts

Before two players' engines run a rollback match, they compare the owned
rollback contract of the ROM revision they share. If the contracts differ,
the lobby refuses the peer even when the network pins match. In particular,
the v1.0.29 Adventure contracts differ from v1.0.28.

The official-lobby protocol has a separate version check
(`OfficialRollbackVersion` in `legacy_identity.hpp`). It covers agreement
on neutral input for a departed racer. Version 3 carries the official Game
Select successor at the agreed disconnect frame, the active seats and owner
on each release, and the owner and vacant ports with each spectator frame. Character Select and Game Select wait
for confirmed inputs. With one driver left the session closes. Ordinary
parties keep owner zero and their existing packet format. This leaves the shared US simulation
identities below in place for ordinary player-hosted sessions.

| Revision | Define | Contract |
|---|---|---|
| US v1.0 (v77) | `DKR_OWNED_BUILD_ID_V77` | `b2c466f3e39d1caa4946e5b93736574db11845737638a3869ca6f51efcc10a9a` |
| US v1.1 (v80) | `DKR_OWNED_BUILD_ID_V80` | `e908efa0bbb39d905c39e454e11de3b78c43f07a48616e334a881e0378d779c8` |

Both owners approved a separate v1.0.29 contract for Adventure. The retained
vehicle roster and human key contact rule change simulated state. All peers
must use a matching engine. The eight-human boss rule stays in force.
After a hosted Adventure departure, the last intact input cursor and its
proof must agree. The inactive controller changes over to computer driving
after the prediction window. A scene transition carries committed losses
into the next epoch. Spectator frame bit 7 of the scene byte indicates one
following physical-port mask when there is no official Game Select owner.
It never grants control, changes a roster lease or moves the session save.

Both owners approved first-racer control of Game Select for the three official
rooms. The launch policy includes the first remaining racer's one-based port.
Only Game Select uses this port. Character selection and track winner rules
remain independent. The previous v77 and v80 contracts were
509d1dc18c69e4308d3b576fd8346fe45b6190c15a44e211962bfd0da9c964fc and
3228c2c71043b7091c1f32d65040b3d5117fcc529f2b3c5c63730f1a2e16e8dc.

## Where they live

`runtime-recomp/src/game/netplay/legacy_identity.hpp` is the only place they
change. `cmake/OnlineIdentity.cmake` reads them into the compile definitions
`netplay/experimental_owned_registry.cpp` returns. A build without the Rev A
engine offers no v80 contract.

The owned engine identity a lobby manifest carries (`owned_engine_hash`,
`experimental::runtime_engine_identity`) is sha256 of the owned adapter
identity followed by four frozen digests, `DKR_LEGACY_ENGINE_SALT_1` to `_4`
in the same header.

The rollback test frontend (`DKR-R-RollbackTest`, not shipped) negotiates
`sha256("v77:<v77>|v80:<v80>")` of the same two values.

## Finishing Adventure races

An ordinary race with eight human drivers waits for the last driver before
awarding progress and returning to the hub. Smaller groups, challenges and
boss races keep their previous rules. This supersedes the private first-win
Adventure test build on both ROM revisions. In hosted Adventure a confirmed
replacement continues to count towards the race finish. Its original player
can resume on a confirmed lease transition. Stock CPU opponents keep their
usual finish rules.

## Provenance

For each revision the first private Adventure candidate used
`sha256("<v1.0.28 contract>|adventure-party-v29")`. Hash that lowercase
hexadecimal result again with the suffix `|taj-model-cache-v1`. This
separates peers with the stock Adventure checkpoint cache from the earlier
candidate. Stock Adventure preserves the original model indices and moves the
table into 100 reserved cells so Taj can create a vehicle before retiring the
old one. ModWorld keeps its own asset namespace.
For the next private candidate hash that result again with
`|adventure-driver-lease-v1`. This separates the new checkpointed driver
bindings, finish decisions and confirmed handbacks from older simulations.
For the Taj visitor change, hash that lowercase hexadecimal result once more
with the suffix `|adventure-taj-visitor-v1`. This separates peers using a
single leader's inputs from peers with a checkpointed visitor, lease,
dialogue camera and vehicle transition.
The joint candidate hashes the visitor result with the suffix
`|adventure-portrait-bindings-v1` to include the new owned guest hooks for
the hub leader and Trophy rows on both US revisions.
The private replacement-clock candidate hashes each lowercase hexadecimal
portrait contract with the suffix `|adventure-replacement-clock-v1`. A CPU
driving for a departed player now accrues time in that racer's lap counters.
The next private candidate hashes each lowercase hexadecimal clock contract
with `|adventure-replacement-splits-v1`. The crossing tick belongs to the
old lap. The replacement advances the split index after AI movement, so
drivers returning on a later lap keep their completed splits.
The clock contracts were
`44547efa2f2b12152ee8b0760de6c35471443a631cc0d71044bd322b9d2fb24f` (v77)
and `967101753d776598d489ece0ddb672e06c1b8307e1b8efa27fb7ff16e8101bed` (v80).
The portrait contracts were
`08421a64d579c5a05a9581cb480533b0dd23773ed82b621b6f8615bc24f33322` (v77)
and `567c48de5b3a240e432b8ab7627ca98a57a85a667f6fef144476451701f694a4` (v80).
The preceding v1.0.28 values were
`826e882f2f2f7551673016269dc2e5a290e37db1845522c81564be4f23f41849` (v77)
and `2a501f3d67aa0460c131c5b102f678d96cd8489d6f055c80b379b70aa939ef50` (v80).

For each revision the v1.0.28 contract was
`sha256("<previous contract>|official-game-select-first-racer-v1")`.
Use the lowercase hexadecimal string from the previous build. Bits 3 through
6 in the launch policy encode the one-based port. Zero preserves ordinary
controls in player-hosted games. The same policy byte is included in the
launch hash for racers, spectators and rollback.

The preceding contracts were `sha256("<previous contract>|jointventure-eight-finish-all-v2")` for each
revision. `jointventure-eight-finish-all-v2` is JOINTVENTURE (magic code 24) for 2 to 8
online racers ([design note](../notes/2026-12-21-jointventure-eight.md)): a
launch with the code constructs the eight-racer guest block for any number of
racers, and its Adventure runs every human in the hubs, eight racers in races,
four seats in challenges and everyone against the bosses, with the lead
following the places. Two-player Adventure changes too (both drive the hubs and
race the bosses), so this is a break for every JOINTVENTURE session; sessions
without the code simulate as before. It is meant for v1.0.22, on top of the
winner-track contracts below, and **awaits both owners' approval** in its pull
request. The previous (winner-track) contracts were
`d7455fd29621b7c5f18c680c28e56720dacd5c6414f3dfb9fdf328908ca99c58` (v77) and
`ba67597a0432c75dfb83446cd08950046c5630ef8f62b4fc39c79478c8326783` (v80).

Both owners approved the winner-selection contracts on 22 December 2026.
For each revision compute SHA-256 of the previous finish-all hexadecimal
contract followed by `|eight-racers-winner-track-v1`. An eight-human result
records the winning port in the checkpoint. Only that port controls the
next track cursor. Opening a new lobby, picking vehicles, character select
and Classic retain their former controls.

Both owners approved the finish-all contracts on 21 December 2026, as confirmed by
the maintainer. Eight human drivers must now all finish their laps before
the race ends. Previous builds assigned the last place when seven finished.
The two builds cannot simulate the end of the same eight-player race.

Use `sha256("<eight-racers-v2 contract>|eight-racers-finish-all-v1")` with the
previous lowercase hexadecimal string for each revision.

- v77 used `6c0c082755763fe6bc3c981a1c1b02cd0d791839145c673e36c5bd25e2f14487`
- v80 used `c34be1012b62ff062520c084ec88dc295414ec2d14ae0b6b92e9822e0485dab0`

The previous contracts were `sha256("<previous contract>|full-detail-v2|eight-racers-v2")`
for each revision. Both changes alter what peers simulate:

- `full-detail-v2` is the host rule "Full detail" (rule flag bit 16, launch
  policy bit 1). When it is on, every peer simulates with the single-player
  racer detail, draw distance and object set, and with the single-player chase
  camera distance, height and angle. When it is off the simulation is as before.
- `eight-racers-v2` is online races with 5 to 8 racers: the checkpointed
  eight-racer guest block, eight human racers in a race, character select for
  eight, and the wire layouts of protocol 53 (lobby roster, owner inputs,
  admission, party and input-delay messages). Version 2 also covers what 5 to 8
  racers gained afterwards: results and rankings for all of them, rumble, fog
  zones and custom cars for players 5 to 8, minigames that players 5 to 8
  watch, and the reworked number signs. All of it lives in the same guest block.

`eight-racers-v1` was approved by both owners on 2026-12-18, as reported by
leite-matheus. It was on `main` from that day but never in a release. Version 2
**awaits both owners' approval** on its pull request; builds of the two
versions simulate different memory with 5 to 8 racers and refuse each other.
Sessions with 2 to 4 racers simulate the same in both. `OfficialRollbackVersion` stays 1: the official rooms' own
protocol did not change here. The previous contracts were
`5e4546d1209d785da50787207228884e02a47a6a8aad06838c3df1243dd321d4` (v77) and
`a52b30e2761b60e7526296858cf858478244b1d6308b63174c9e5310f1d9d57b` (v80).
See the [design note](../notes/2026-12-18-online-8p-phases-d-e-plan.md).

Those were `sha256("<v1.0.15 contract>|checkpoints-127-v1")` for each
revision. The checkpoint pool grew from 60 to 127 entries
(`instructionPatches` in both recomp policies), which moves every guest
allocation after it, so a build with it and a build without it simulate
different memory. Steve Whittaker approved the change on 17 November 2026; no
release had shipped from this tree since v1.0.15. The v1.0.15 contracts were
`e5c8df41e92c766cb46d137111a289793308e398033127160ff321ff4672a4bf` (v77) and
`a9a0d18fccc59d42aaa8b9cd6fdee50c22fa0699283eee8087a82f99ac85ef80` (v80).

The four engine salts are still the shipped v1.0.15 values. Before this change
the header held the shipped v1.0.15 values: both contracts and all four engine
salts, which v1.0.14 and v1.0.15 changed. They were read from the official
v1.0.15 Windows, Linux x86_64 and ARM64 runtimes without running them; Steam
Deck has the same published hash as Linux x86_64. Steve Whittaker approved
adopting them on 13 November 2026. See the
[verification record](https://github.com/ThatGuyMcd/DKR-R/blob/6df51d9d1924533e95fa8092358ed4fd001afb5d/docs/notes/2026-11-13-fold-v1015.md).

Before that the header held the shipped v1.0.12 contracts, which both owners
approved on 31 October 2026
([record](https://github.com/ThatGuyMcd/DKR-R/blob/6df51d9d1924533e95fa8092358ed4fd001afb5d/docs/notes/2026-10-31-v1012-identity-proposal.md)), with the v1.0.11
salts. The historical fold-equivalence record still describes its original
v1.0.11 checkpoint.


v1.0.11 derived each value at configure time from a sha256 chain over the
owned engine's generated and authored sources (`cmake/OwnedContentIdentity.cmake`,
with the release layers' ledgers). The fold reference's configure of tag
`Version1.0.11` produced the historical v1.0.11 values
(`generated/memory-stability/contracts.json`, docs/fold-in/REFERENCE.md),
using the owned, generated and code-policy inputs that reproduce the shipped
binaries. The values were also recomputed from `6bdbcde` and `5cab242` with
`base_id.py` and `chain.py`, with the same result.

The chain no longer runs. Sources now change without changing the contract.
Change the contract on purpose, by editing `legacy_identity.hpp` and this
table together, when a change breaks compatibility with older peers.

## The input record

`architecture/online-identity-inputs.json` is the lock on everything that can
change what peers simulate: the generated guest code, the owned engine's
sources and the online wire behaviour (`globs`), the sha256 of each matching
file, and the contract they were recorded against (`identity`, from
`legacy_identity.hpp`). `scripts/identity_guard.py check` runs in the guard
suite and fails when a file differs from its digest.

Each input carries the reason it last changed, next to its digest:

```json
"scripts/gen_guest_symbols.py": {
  "sha256": "…",
  "reason": "Type the names default for pyright; generated headers are byte-identical"
}
```

Record a change with one of:

- `python3 scripts/identity_guard.py update --compatible "why old and new peers stay compatible"`
  when `legacy_identity.hpp` is unchanged. It re-records the inputs that changed
  and writes your reason on those, and only those. It refuses when the contract
  changed.
- `python3 scripts/identity_guard.py update` after bumping `legacy_identity.hpp`
  (and the table above). Each changed input gets "online identity changed to
  <new identity>". It refuses while the contract is unchanged.

A reason is replaced when its input changes again, and an input nobody touched
keeps its old reason, so the record reads as "why each file last changed". The
reviewer's diff shows the new reason on every changed digest; in CI,
`identity_guard.py check --against <base>` fails a PR where a digest changed
and its reason did not (a hand-edited hash, or a merge that dropped one).

Two branches that change different inputs touch different entries, so they
merge without a conflict and `check` passes on the merge without re-running
`update`. A conflict means both changed the same input, or both edited
`identity`; resolve it by taking one side and running `update` again for
your change.

## 1.0.22 optional voice and scheduling

The expanded winner-selection identity remains in force. Position samples
are taken after a tick and consumed on confirmation. They are excluded
from guest memory, input prediction, state hashes and replay data. A peer
can ignore the optional party extension without affecting game progress.
Catch-up changes the wall-clock budget for running outstanding ticks and
the renderer can omit a presentation under load. All simulation steps
still run. Classic uses its own runtime and original four-player identity.
