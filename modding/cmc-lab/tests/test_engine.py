import copy
import json
import pathlib
import shutil
import subprocess
import sys
import tempfile
import unittest
import zipfile

import tomllib

ROOT = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))

# Load the selected editor tree, including staged release builds.
from engine.catalog import N  # noqa: E402
from engine.compiler import SDK, generate, validate  # noqa: E402
from engine.model import blank, edge, make_node, new_project, num_setting, read_json, save, templates  # noqa: E402
from engine.service import build, doctor, export_source, sdk_integrity, sha  # noqa: E402
from engine.service import stage as stage  # noqa: E402


def errors(p):
    return [x for x in validate(p) if x["severity"] == "error"]


def compiled(files):
    if sys.platform == "win32" or not shutil.which("gcc"):
        return
    with tempfile.TemporaryDirectory() as tmp:
        f = pathlib.Path(tmp) / "main.c"
        f.write_text(files["main.c"])
        r = subprocess.run(
            [
                "gcc",
                "-m32",
                "-D__mips__",
                "-fsyntax-only",
                "-Wno-attributes",
                "-Wall",
                "-Wextra",
                "-Werror",
                "-I",
                str(SDK / "include"),
                str(f),
            ],
            capture_output=True,
            text=True,
        )
        if r.returncode:
            raise AssertionError(r.stderr)


def sample(typ):
    p = blank("Test " + typ)
    g = p["graphs"][0]
    d = N[typ]
    p["target"]["development"] = True
    p["settings"] = [num_setting("value", "Value", 2, 0, 10, True)]
    p["variables"] = [{"id": "variable", "default": 1}]
    p["tools"] = {
        "schema": 2,
        "title": "Test",
        "pages": [{"id": "main", "label": "Main", "fields": [{"id": "status", "type": "text", "label": "Status"}]}],
    }
    if typ == "tool_argument":
        p["tools"]["pages"][0]["fields"].append(
            dict(id="amount", label="Amount", type="number", argument=2, min=-2, max=2, default=1.5)
        )

    def add(t, id, lit=None):
        g["nodes"].append(make_node(t, 0, 0, literals=lit, id=id))

    def wire(a, o, b, i):
        g["edges"].append(edge(a, o, b, i))

    if d["kind"] == "event":
        add(typ, "event")
        return p
    phase = d["phases"][0] if d["phases"] else "tick"
    if typ in ("tool_argument", "tool_action"):
        phase = "tool"
    phase_map = {"boot": "boot", "tick": "frame", "roster": "race_setup", "tool": "tool", "draw": "hud"}
    add(phase_map[phase], "event")
    last = "event"
    port = "next"
    if "racer" in d["inputs"].values():
        add("racers", "each")
        wire(last, port, "each", "in")
        last = "each"
        port = "body"
    if "handle" in d["inputs"].values():
        add("entities", "each")
        wire(last, port, "each", "in")
        last = "each"
        port = "body"
    literals = {
        k: 2 if t == "number" else True if t == "bool" else "Text"
        for k, t in d["inputs"].items()
        if t in ("number", "bool", "text")
    }
    add(typ, "tested", literals)
    for k, t in d["inputs"].items():
        if t in ("racer", "handle"):
            wire("each", t, "tested", k)
    if d["kind"] != "value":
        wire(last, port, "tested", "in")
    else:
        ot = d["outputs"]["value"]
        if ot == "bool":
            sink = "branch"
            pin_ = "condition"
        elif ot == "text":
            sink = "log"
            pin_ = "message"
        else:
            sink = "set_variable"
            pin_ = "value"
        add(sink, "sink")
        wire(last, port, "sink", "in")
        wire("tested", "value", "sink", pin_)
    return p


class EngineTests(unittest.TestCase):
    def test_sdk_integrity(self):
        self.assertGreaterEqual(sdk_integrity(), 60)

    def test_templates(self):
        for t in templates():
            with self.subTest(t=t["id"]):
                p = new_project(t["id"])
                self.assertFalse(errors(p))
                f = generate(p)
                self.assertIn("main.c", f)
                tomllib.loads(f["mod.toml"])
                json.loads(f["dkr.json"])
                if t["mode"] == "graph":
                    compiled(f)

    def test_every_curated_node(self):
        for t in N:
            with self.subTest(node=t):
                p = sample(t)
                self.assertFalse(errors(p), errors(p))
                compiled(generate(p))

    def test_deterministic_layout(self):
        p = new_project("starting-bananas")
        q = copy.deepcopy(p)
        for n in q["graphs"][0]["nodes"]:
            n["x"] += 20
            n["y"] += 60
        self.assertEqual(generate(p), generate(q))

    def test_mismatch(self):
        p = new_project("starting-bananas")
        p["graphs"][0]["edges"].append(edge("event", "next", "set", "amount"))
        self.assertTrue(errors(p))

    def test_scope(self):
        p = new_project("starting-bananas")
        g = p["graphs"][0]
        g["edges"] = [e for e in g["edges"] if not (e["from"] == "racers" and e["out"] == "body")]
        g["edges"].append(edge("racers", "next", "set", "in"))
        self.assertTrue(any("Scoped" in e["message"] for e in errors(p)))

    def test_invalid_domain(self):
        p = new_project("starting-bananas")
        p["target"]["domain"] = "presentation"
        self.assertTrue(errors(p))

    def test_unknown_nodes(self):
        p = new_project("blank")
        p["graphs"][0]["nodes"][0]["type"] = "unknown"
        self.assertTrue(errors(p))

    def test_invalid_setting(self):
        p = new_project("starting-bananas")
        p["settings"][0]["default"] = 11
        self.assertTrue(errors(p))

    def test_graph_cycle(self):
        p = new_project("starting-bananas")
        p["graphs"][0]["edges"].append(edge("set", "next", "guard", "in"))
        self.assertTrue(errors(p))

    def test_tool_action_id(self):
        p = new_project("race-practice")
        p["tools"]["pages"][0]["fields"][0]["action"] = 65532
        self.assertTrue(errors(p))

    def test_source_exact(self):
        for t in templates():
            if t["mode"] == "source":
                p = new_project(t["id"])
                f = generate(p)
                ex = SDK / "examples" / p["example"]
                for k, v in f.items():
                    self.assertEqual(v, (ex / k).read_text(encoding="utf8"))

    def test_exports(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp = pathlib.Path(tmp)
            p = new_project("starting-bananas")
            proj = tmp / "p.cmclab"
            save(proj, p)
            out = tmp / "out.zip"
            r = export_source(p, proj, out)
            self.assertEqual(r["sha256"], sha(out))
            with zipfile.ZipFile(out) as z:
                self.assertIn("main.c", z.namelist())
                self.assertNotIn("mod_binary.bin", z.namelist())

    def test_missing_tools(self):
        if doctor()["ready"]:
            self.skipTest("Toolchain actually configured")
        with tempfile.TemporaryDirectory() as tmp:
            tmp = pathlib.Path(tmp)
            p = new_project("starting-bananas")
            proj = tmp / "p.cmclab"
            save(proj, p)
            r = build(p, proj, tmp / "builds")
            self.assertEqual(r["status"], "failed")
            self.assertNotIn("package", r)
            self.assertIn("Toolchain unavailable", r["error"])
            self.assertTrue((pathlib.Path(r["path"]) / "source" / "mod.toml").is_file())

    def test_invalid_metadata(self):
        p = new_project("blank")
        p["metadata"]["id"] = "../not-safe"
        self.assertTrue(errors(p))

    def test_invalid_resources(self):
        p = new_project("blank")
        p["resources"] = [{"id": "bad", "path": "../file"}]
        self.assertTrue(errors(p))

    def test_local_main_source(self):
        draft = new_project("sdk:guide-starting-bananas")
        original = generate(draft)
        edited = original["main.c"].replace("value + 0.5", "value + 0.25")
        self.assertNotEqual(edited, original["main.c"])
        draft["mainSource"] = edited
        with tempfile.TemporaryDirectory() as tmp:
            path = pathlib.Path(tmp) / "local.cmclab"
            save(path, draft)
            restored = read_json(path)
            self.assertEqual(generate(restored), dict(original, **{"main.c": edited}))
            archive = path.with_suffix(".zip")
            export_source(restored, path, archive)
            with zipfile.ZipFile(archive) as package:
                self.assertEqual(package.read("main.c").decode(), edited)
        for invalid in [False, None, "x" * 262145, "x\0y"]:
            self.assertTrue(errors(dict(draft, mainSource=invalid)))
        self.assertTrue(errors(dict(draft, sdk="2.1")))
        self.assertTrue(errors(dict(draft, mode="graph")))
        del draft["mainSource"]
        self.assertEqual(generate(draft), original)

    def test_atomic_save(self):
        with tempfile.TemporaryDirectory() as tmp:
            f = pathlib.Path(tmp) / "p.cmclab"
            p = new_project("blank")
            save(f, p)
            self.assertEqual(read_json(f), p)


if __name__ == "__main__":
    unittest.main(verbosity=2)
