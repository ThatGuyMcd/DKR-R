"""Run with the standard library and no game files."""

import json
from pathlib import Path
import runpy
import tempfile
import unittest

SDK = Path(__file__).resolve().parents[2] / "modding"
tools = runpy.run_path(str(SDK / "visual_assets.py"))
example = runpy.run_path(str(SDK / "examples/artist-pack/create.py"))


class BillboardTests(unittest.TestCase):
    folder = SDK / "examples/billboard-plus-plus"

    def test_bindings(self):
        rows = json.loads((self.folder / "profiles.json").read_text())["profiles"]
        profiles = {row["source"]: row for row in rows}
        self.assertEqual(len(rows), 47)
        self.assertEqual(len(profiles), 47)
        for shape, name, count in (("wheel", "TYRE", 4), ("fan", "FAN", 2), ("propeller", "PROPELLER", 2)):
            actual = {key: row["phase"] for key, row in profiles.items() if row["shape"] == shape}
            self.assertEqual(actual, {f"ASSET_SPRITE_VEHICLE_PARTS_{name}{n}": n for n in range(count)})
        for name in ("BANANA", "SILVERCOIN", "CHECKPOINTFLAG", "BALLOONSTRING"):
            self.assertEqual(profiles["ASSET_SPRITE_OBJECTS_" + name]["shape"], "relief")
        self.assertEqual(sum(row["shape"] == "balloon" for row in rows), 7)

    def test_sculpted_lods(self):
        author = runpy.run_path(str(self.folder / "sculpt.py"))
        rows = tools["inspect"](author["make"]())["rules"]
        self.assertEqual(len(rows), 39)
        targets = {row["source"] for row in rows}
        self.assertEqual(len(targets), len(rows))
        for key in (
            "SILVERCOIN",
            "CHECKPOINTFLAG",
            "EGG",
            "REEDLEAVES",
            "SPACETREE",
            "ALPINESNOWTREE",
            "SKINNYSNOWTREE",
            "RUBBERSNOWTREE",
            "XMASTREE",
            "BUOY",
            "BANANA",
        ):
            self.assertIn("ASSET_SPRITE_OBJECTS_" + key, targets)
        for row in rows:
            near, far = row["triangles"]
            self.assertTrue(0 < far < near <= 320, row)


class AssetTests(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name) / "test"
        example["generate"](self.root, 32, 8)
        self.file = self.root / "garden.json"
        self.doc = json.loads(self.file.read_text())

    def pack(self):
        self.file.write_text(json.dumps(self.doc))
        return tools["package"](self.file)

    def test_round_trip(self):
        data = self.pack()
        self.assertEqual(data, self.pack())
        info = tools["inspect"](data)
        self.assertEqual(info["textures"], [[32, 32]])
        self.assertEqual([row["triangles"] for row in info["rules"]], [[128, 288], [128, 288], []])
        self.assertEqual(info["rules"][-1]["slot"], 5)

    def test_rejection(self):
        rules = self.doc["rules"]
        for change in [
            {"mesh": "../test2.glb"},
            {"scale": -1},
            {"slot": 2},
            {"source": "BAD"},
            {"position": [1, 2, 3]},
        ]:
            with self.subTest(change=change):
                self.doc["rules"] = [rules[0] | change]
                with self.assertRaises(ValueError):
                    self.pack()
        self.doc["rules"] = [rules[0], rules[0]]
        with self.assertRaises(ValueError):
            self.pack()

    def test_corruption(self):
        data = self.pack()
        for bad in [data[:-16], data[:12], data.replace(b"PNG", b"pnG", 1), data[:-4] + bytes([255]) * 4]:
            with self.assertRaises(ValueError):
                tools["inspect"](bad)

    def test_large_mesh(self):
        (self.root / "near.glb").write_bytes(example["model"]((self.root / "weave.png").read_bytes(), 184))
        result = tools["inspect"](self.pack())
        self.assertEqual(result["rules"][0]["triangles"][0], 67712)

    def test_toggle(self):
        directory = self.root / "mods" / "visual-assets"
        directory.mkdir(parents=True)
        data = self.pack()
        path = directory / "010-study.dkrassets"
        path.write_bytes(data)
        tools["manage"](self.root, "disable", path.name)
        self.assertFalse(path.exists())
        tools["manage"](self.root, "enable", path.name)
        self.assertEqual(path.read_bytes(), data)
        with self.assertRaises(ValueError):
            tools["manage"](self.root, "disable", "../bad.dkrassets")

    def test_both_revisions(self):
        index = json.loads((SDK / "schema/visual-targets.json").read_text())
        profiles = json.loads((SDK / "examples/billboard-plus-plus/profiles.json").read_text())["profiles"]
        self.assertEqual(len({p["source"] for p in profiles}), 47)
        for p in profiles:
            self.assertEqual(p["bindings"], index[p["source"]]["bindings"])
            self.assertEqual(set(p["bindings"]), {"77", "80"})
        self.assertEqual(sorted(p["phase"] for p in profiles if p["shape"] == "wheel"), [0, 1, 2, 3])


if __name__ == "__main__":
    unittest.main()
