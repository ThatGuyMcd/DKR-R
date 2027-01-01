# Maintaining the migrated build

The [original investigation](https://github.com/ThatGuyMcd/DKR-R/blob/6df51d9d1924533e95fa8092358ed4fd001afb5d/docs/fold-in/open-items.md)
preserves the open questions, superseded commands and evidence from the migration.
Consult [Development](../DEVELOPMENT.md) for current checks.

## Prepared inputs (B8a)

Use [Building](../BUILDING.md) for setup. The save-layout and character-portrait
stages are the two named exceptions in [AGENTS.md](../../AGENTS.md). Supply
ordinary and owned inputs separately. Neither the host tests nor a compile
without generated payloads qualify an actual game build.

## Platform checks

The Windows and Android workflows compile game code without private payloads.
The manual [source checkpoint](REFERENCE.md) applies to the historical merge.
See [online identity](../contracts/ONLINE_IDENTITY.md) before changing shared
gameplay inputs. Keep device results separate from build evidence.
