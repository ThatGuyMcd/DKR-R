"""Saved cases from the Lab 0.2 audit, asserted in the required direction."""

import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

from test_engine import errors, generate, sample, stage
import tomllib

# isort: split

from engine.compiler import validate
from engine.model import edge, make_node, new_project, read_json, save


class Audit(unittest.TestCase):
    def test_r01_banana_range(self):
        for kind in ("set_bananas", "edit_bananas"):
            p = sample(kind)
            node = next(n for n in p["graphs"][0]["nodes"] if n["type"] == kind)
            for amount in (0, 10, 11, 25, 99):
                node["literals"]["amount"] = amount
                self.assertIn(", 0, 99)", generate(p)["main.c"])
            for amount in (-1, 1.5, 100):
                node["literals"]["amount"] = amount
                self.assertTrue(any(e.get("pin") == "amount" for e in errors(p)))
        p = new_project("starting-bananas")
        p["settings"][0].update(default=25, max=99)
        self.assertFalse(errors(p))
        p["settings"][0]["max"] = 100
        self.assertTrue(errors(p))

    def test_r02_handlers(self):
        p = new_project("race-practice")
        fields = p["tools"]["pages"][0]["fields"]
        fields.append(dict(id="extra", type="button", label="Fourth", action=4))
        self.assertTrue(errors(p))
        from engine.contracts import handler

        dest = handler(p, 4, True)
        self.assertEqual(dest, handler(p, 4))
        self.assertIn("4.0", generate(p)["main.c"])
        self.assertFalse(errors(p))

    def test_r03_argument_layout(self):
        for kind, member in (("number", "real"), ("integer", "integer"), ("vector", "real"), ("colour", "real")):
            p = sample("tool_argument")
            fields = p["tools"]["pages"][0]["fields"]
            fields[-1].update(type=kind, min=-3, max=3, default=1)
            self.assertIn(")." + member, generate(p)["main.c"])
            fields.append(dict(fields[-1], id="conflict"))
            self.assertTrue(errors(p))
            fields.pop()
            fields.pop()
            self.assertTrue(errors(p))
            next(n for n in p["graphs"][0]["nodes"] if n["type"] == "tool_argument")["params"]["encoding"] = "Raw word"
            self.assertFalse(errors(p))

    def test_r04_publish(self):
        p = sample("publish")
        self.assertFalse(errors(p))
        n = next(n for n in p["graphs"][0]["nodes"] if n["type"] == "publish")
        for value in [
            '{"missing":1}',
            '{"status":NaN}',
            '{"status":1,"status":2}',
            json.dumps({"status": "漢" * 3000}, ensure_ascii=False),
        ]:
            n["params"]["json"] = value
            self.assertTrue(errors(p))
        n["params"]["json"] = '{"status":"ok"}'
        p["tools"]["pages"] = []
        self.assertTrue(errors(p))

    def test_r05_resource_budget(self):
        p = new_project("race-practice")
        p["resources"] = [dict(id=f"r{i}", path=f"assets/a{i}") for i in range(255)]
        self.assertFalse(errors(p))
        self.assertTrue(any(e["severity"] == "error" for e in validate(p, source_map=True)))
        p["resources"].append(dict(id="too_many", path="assets/overflow"))
        self.assertTrue(errors(p))

    def test_r06_r07_dependencies(self):
        p = new_project("blank")
        for deps in [
            [p["metadata"]["id"] + ":1.0.0"],
            ["other:1.0.0", "other:1.1.0"],
            ["bad id"],
            ["bad:01.0.0"],
            ["bad:65536.0.0"],
            ["bad:1.0.0-01"],
        ]:
            p["dependencies"] = deps
            self.assertTrue(errors(p), deps)
        p["dependencies"] = ["other:1.2.3-beta.1+test"]
        self.assertFalse(errors(p))

    def test_r08_toml(self):
        p = new_project("blank")
        p["metadata"]["name"] = "Café 漢字"
        self.assertEqual(tomllib.loads(generate(p)["mod.toml"])["manifest"]["display_name"], "Café 漢字")
        for name in ("🚀", "é" * 81):
            p["metadata"]["name"] = name
            self.assertTrue(errors(p))

    def test_r09_graph_structure(self):
        for bad in ("missing", "duplicate", "older", "dangling"):
            p = new_project("blank")
            g = p["graphs"][0]
            if bad == "missing":
                del g["id"]
            if bad == "duplicate":
                p["graphs"].append(g.copy())
            if bad == "older":
                g["nodes"][0]["version"] = 0
            if bad == "dangling":
                p["editor"]["activeGraphId"] = "unknown"
            self.assertTrue(errors(p))
            with self.assertRaises(ValueError):
                generate(p)

    def test_r10_locations(self):
        for template in ("starting-bananas", "race-practice"):
            p = new_project(template)
            output = generate(p)
            lines = output["main.c"].splitlines()
            mapping = json.loads(output["node-source-map.json"])
            for n in p["graphs"][0]["nodes"]:
                item = mapping["main:" + n["id"]]
                if "uses" in item:
                    for site in item["uses"]:
                        self.assertTrue(site["pin"])
                        self.assertTrue(lines[site["start"] - 1].strip())
                else:
                    self.assertIn("/* node " + n["id"] + " :", lines[item["start"] - 1])
            if template == "race-practice":
                self.assertEqual(len(mapping["main:action"]["uses"]), 3)

    def test_r11_loop_cost(self):
        p = new_project("blank")
        g = p["graphs"][0]
        last, port = "event", "next"
        for i in range(5):
            key = "loop" + str(i)
            g["nodes"].append(make_node("repeat", params={"count": 16}, id=key))
            g["edges"].append(edge(last, port, key, "in"))
            last, port = key, "body"
        g["nodes"].append(make_node("log", literals={"message": "x"}, id="end"))
        g["edges"].append(edge(last, port, "end", "in"))
        self.assertTrue(errors(p))

    def test_r12_unused(self):
        p = new_project("blank")
        before = generate(p)
        p["graphs"][0]["nodes"].append(make_node("racer_count", id="aaa"))
        self.assertEqual(before, generate(p))
        self.assertTrue(any("Unused" in e["message"] for e in validate(p)))

    def test_r13_move_and_rollback(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            a, b = root / "a/test.cmclab", root / "b/test.cmclab"
            p = new_project("blank")
            p["resources"] = [dict(id="txt", path="assets/test.txt")]
            original = a.parent / "assets/test.txt"
            copy = b.parent / "assets/test.txt"
            original.parent.mkdir(parents=True)
            original.write_text("one")
            save(a, p)
            p = read_json(a)
            copy.parent.mkdir(parents=True)
            copy.write_text("two")
            with self.assertRaises(ValueError):
                save(b, p)
            self.assertEqual(copy.read_text(), "two")
            copy.unlink()
            with patch("engine.model.os.replace", side_effect=OSError("disk full")):
                with self.assertRaises(OSError):
                    save(b, p)
            self.assertFalse(copy.exists())
            self.assertEqual(original.read_text(), "one")
            save(b, p)
            a.parent.rename(root / "unavailable")
            stage(read_json(b), b, root / "staged")
            self.assertEqual((root / "staged/assets/test.txt").read_text(), "one")
