# First-party source migration

From the project root, use [the current source map](../../runtime-recomp/README.md#source-map)
and [architecture guide](../ARCHITECTURE.md). Edit first-party modules directly.
Only registered third-party changes belong under `patches/`.

## Historical fold checkpoint

The migration compared compiler-selected Linux source with the v1.0.11 build.
The manual **Historical fold checkpoint** workflow checks the original revision.
Run `python3 scripts/fold/current_main.py` on the fold merge `4e70f15f` to
reproduce it. The snapshot tracks include names and tokens across 736 source
dependencies. It ignores formatting. Subsequent source changes will differ.

Use [contributor checks](../DEVELOPMENT.md) for new changes. A source comparison
alone cannot establish binary or cross-platform equivalence.

## Original records

- [Method, inputs, comparison limits and signing evidence](https://github.com/ThatGuyMcd/DKR-R/blob/6df51d9d1924533e95fa8092358ed4fd001afb5d/docs/fold-in/REFERENCE.md)
- [Migration map](https://github.com/ThatGuyMcd/DKR-R/blob/6df51d9d1924533e95fa8092358ed4fd001afb5d/docs/fold-in/MIGRATION.md)
- [Formatting proof](https://github.com/ThatGuyMcd/DKR-R/blob/6df51d9d1924533e95fa8092358ed4fd001afb5d/docs/fold-in/B9-format-proof.json)
- [Launcher text review](https://github.com/ThatGuyMcd/DKR-R/blob/6df51d9d1924533e95fa8092358ed4fd001afb5d/docs/fold-in/launcher-copy-review.md)
- [Maintainer decisions and open items](open-items.md)
