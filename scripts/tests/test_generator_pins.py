"""The first-party sources the prepare generators pin still match their pins.

scripts/generate_replay_probe.py and scripts/character_portrait_pipeline.py
refuse to run when a pinned runtime source has changed. They only run with the
ROMs, so without this an edit to a pinned file passes CI and breaks the next
prepare. Dependency sources (extern/) are pinned through patches/manifest.json
and are not read here.
"""

import hashlib
from pathlib import Path
import sys
import unittest

ROOT = Path(__file__).parents[2]
sys.path.insert(0, str(ROOT / "scripts"))

import character_portrait_pipeline as portrait  # noqa: E402
import generate_replay_probe as probe  # noqa: E402

# Second reviewed content for a path, not a table of its own.
ALTERNATES = "REVIEWED_MAIN_MERGE_HASH"


def pin_tables():
    return {
        name: table
        for name, table in vars(probe).items()
        if isinstance(table, dict) and table and all(isinstance(key, str) and "/" in key for key in table)
    }


def matches(data, pin):
    # Pins are of LF or of CRLF bytes; a checkout may hold either.
    lf = data.replace(b"\r\n", b"\n")
    return pin in {hashlib.sha256(candidate).hexdigest() for candidate in (data, lf, lf.replace(b"\n", b"\r\n"))}


class GeneratorPins(unittest.TestCase):
    def test_newline_variants_reconstruct_only_the_exact_pinned_bytes(self):
        lf = b"int reviewed = 1;\nint other = 2;\n"
        crlf = lf.replace(b"\n", b"\r\n")
        for pinned in (lf, crlf):
            digest = hashlib.sha256(pinned).hexdigest()
            for checkout in (lf, crlf):
                self.assertEqual(probe.reviewed_bytes(checkout, digest), pinned)
                self.assertIsNone(probe.reviewed_bytes(checkout + b"// changed\n", digest))
                self.assertIsNone(probe.reviewed_bytes(checkout.replace(b"= 1", b"= 3"), digest))

    def assert_pinned(self, path, *pins):
        data = (ROOT / path).read_bytes()
        self.assertTrue(
            any(matches(data, pin) for pin in pins if pin),
            f"{path} no longer matches its pin. Review the change against what the generator does with the file, "
            "then update the pin and prepare from the ROMs to confirm the generator accepts it.",
        )

    def test_owned_engine_generator_pins(self):
        tables = pin_tables()
        alternates = tables.pop(ALTERNATES)
        checked = 0
        for table in tables.values():
            for path, pin in table.items():
                if path.startswith("extern/"):
                    continue
                with self.subTest(path=path):
                    self.assert_pinned(path, pin, alternates.get(path))
                checked += 1
        self.assertGreater(checked, 30)

    def test_full_scene_generator_accepts_the_checked_in_sources(self):
        # The full-scene path checks its own table. An alternate pin used by
        # the input audit must not hide a stale full-scene pin from CI.
        probe.full_scene_native_audit()

    def test_portrait_pipeline_pins(self):
        for name, pin in portrait.NATIVE_FILES.items():
            with self.subTest(path=name):
                self.assert_pinned(portrait.MODS.relative_to(portrait.ROOT) / name, pin)


if __name__ == "__main__":
    unittest.main()
