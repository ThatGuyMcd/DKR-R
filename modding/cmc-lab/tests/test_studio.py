"""Exercise the editor against the bundled SDK. No ROM or network required."""

import base64
import json
from pathlib import Path
import runpy
import tempfile
import unittest

from engine.artwork import catalogue, compose, export
from engine.compiler import SDK, generate, project_sdk
from engine.model import new_project, read_json, save, templates
from engine.service import verify_kit


class StudioTests(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)
        example = runpy.run_path(str(SDK / "examples/artist-pack/create.py"))
        example["generate"](self.root / "art", 32, 8)
        self.input = self.root / "art"

    def test_starter_wires_and_positions(self):
        layout = json.loads((SDK.parents[1] / "registry/starting-layout.json").read_bytes())
        graph = new_project("starting-bananas")["graphs"][0]
        for node in graph["nodes"]:
            spec = layout[node["id"]]
            for key in ("x", "y", "type"):
                self.assertEqual(node[key], spec[key])
        for edge in graph["edges"]:
            self.assertIn("out/" + edge["out"], layout[edge["from"]]["ports"])
            self.assertIn("in/" + edge["in"], layout[edge["to"]]["ports"])

    def test_hud_starter_avoids_standings_and_keeps_saved_coordinates(self):
        project = new_project("hud-text")
        nodes = project["graphs"][0]["nodes"]
        label = next(n for n in nodes if n["type"] == "hud_text")
        self.assertEqual((label["literals"]["x"], label["literals"]["y"]), (20, 194))
        label["literals"]["y"] = 25
        path = self.root / "hud.cmclab"
        save(path, project)
        self.assertEqual(generate(read_json(path)), generate(project))

    def test_kit_selection(self):
        self.assertEqual(verify_kit("2.1"), 62)
        self.assertEqual(verify_kit("2.2"), 72)
        billboard = SDK / "examples" / "billboard-plus-plus"
        self.assertTrue((billboard / "sculpt.py").is_file())
        self.assertIn('minimum_recomp_version = "1.0.25"', (billboard / "mod.toml").read_text())
        file = self.root / "old.cmclab"
        for t in templates():
            p = new_project(t["id"])
            self.assertEqual(p["sdk"], "2.2")
            if p.get("example") == "billboard-plus-plus":
                self.assertEqual(len(json.loads(generate(p)["profiles.json"])["profiles"]), 47)
                p["sdk"] = "2.1"
                with self.assertRaises(ValueError):
                    generate(p)
                continue
            p["sdk"] = "2.1"
            save(file, p)
            old = read_json(file)
            self.assertTrue(project_sdk(old).name.endswith("2.1"))
            before = generate(old)
            old["sdk"] = "2.2"
            self.assertTrue(project_sdk(old).name.endswith("2.2"))
            self.assertEqual(before, generate(old))
            self.assertEqual(read_json(file)["sdk"], "2.1")

    def test_sculpted(self):
        info, _ = compose({"preset": "sculpted"})
        self.assertEqual(len(info["rules"]), 15)
        for item in info["rules"]:
            near, far = item["triangles"]
            self.assertTrue(0 < far < near <= 320)

    def test_asset_replacements(self):
        tree = "ASSET_SPRITE_OBJECTS_BEACHTREE"
        log = "ASSET_OBJECTMODEL_LOG"
        self.assertEqual(catalogue()[tree], "sprite")
        self.assertEqual(catalogue()[log], "model")
        self.assertFalse(any(k.startswith("ASSET_SPRITE_HUD_") for k in catalogue()))
        rules = [
            dict(
                kind="glb", source=tree, files=["near.glb", "far.glb"], course=5, position=[-969, 51, -7253], scale=120
            ),
            dict(kind="png", source=log, slot=5, files=["weave.png"], course=26),
            dict(kind="glb", source=log, files=["far.glb"], course=19),
            dict(kind="png", source=tree, slot=0, files=["weave.png"], course=3),
        ]

        def request(encode):
            return dict(
                id="lab-swap", rules=[dict(r, files=[encode(self.input / f) for f in r["files"]]) for r in rules]
            )

        native = request(str)
        out = self.root / "study.dkrassets"
        inspected = export(native, out)
        self.assertEqual(len(inspected["rules"]), 4)
        browser, blob = compose(request(lambda f: base64.b64encode(f.read_bytes()).decode()), browser=True)
        self.assertEqual(inspected, browser)
        self.assertEqual(out.read_bytes(), blob)
        with self.assertRaises(FileExistsError):
            export(native, out)
        with self.assertRaises(ValueError):
            compose(native, browser=True)
        rules.append(rules[0])
        with self.assertRaises(ValueError):
            compose(request(str))

    def test_invalid_repaint(self):
        for value in (-1, 128, True):
            job = dict(
                id="bad",
                rules=[
                    dict(kind="png", source="ASSET_OBJECTMODEL_LOG", files=[str(self.input / "weave.png")], slot=value)
                ],
            )
            with self.assertRaises(ValueError):
                compose(job)
        with self.assertRaises(ValueError):
            compose(dict(rules=[]))
