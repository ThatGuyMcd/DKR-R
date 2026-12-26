"""Native execution of generated callbacks against deterministic host doubles."""

import json
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import unittest

from test_engine import edge, generate, make_node, new_project, save, stage

# isort: split

from engine.contracts import handler
from engine.service import build, revision

MOCK = """
#include <assert.h>
#include <string.h>
#define DKR_CALLBACK(name)
#define DKR2_OK 0
typedef union { float real; int integer; unsigned bits; } Dkr2Value;
typedef struct { unsigned owner,id,action,arguments[13]; } Dkr2Action;
static Dkr2Action command;
static int paused, steps, rejected, handled, waiting, unavailable;
static int dkr2_control(unsigned op,unsigned arg) {
    if(op==2) { if(!paused){ ++rejected; return -5; } ++steps; }
    else paused=op;
    return 0;
}
static int dkr2_action_next(Dkr2Action* out) {
    if(!waiting) return -5;
    *out=command; --waiting; return 0;
}
static void dkr_log(const char *message) {
    if(!strcmp(message,"Tools action 4"))++handled; else ++unavailable;
}
"""


CC = shutil.which("cc") or shutil.which("clang")


class Execution(unittest.TestCase):
    @unittest.skipUnless(CC, "requires a native C compiler")
    def test_command_drain_and_values(self):
        p = new_project("race-practice")
        fields = p["tools"]["pages"][0]["fields"]
        fields.extend(
            [
                dict(id="extra", type="button", action=4, label="Extra"),
                dict(id="factor", type="number", min=-5, max=5, default=0, argument=2, label="Factor"),
                dict(id="signed", type="integer", min=-5, max=5, default=0, argument=3, label="Count"),
            ]
        )
        dest = handler(p, 4, True)["node"]
        p["variables"] = [dict(id="a", default=0), dict(id="b", default=0)]
        graph = p["graphs"][0]
        for i, name in enumerate(("a", "b")):
            graph["nodes"].extend(
                [
                    make_node("tool_argument", params={"index": i + 2}, id=name),
                    make_node("set_variable", params={"id": name}, id="set" + name),
                ]
            )
            graph["edges"].extend([edge(dest, "next", "set" + name, "in"), edge(name, "value", "set" + name, "value")])
            dest = "set" + name
        c = generate(p)["main.c"]
        callback = re.search(r"DKR_CALLBACK\(on_tool\) void (\w+)", c)[1]
        run = """
static void send(unsigned action) { command.action=action; waiting=1; CALLBACK(); }
int main(void) {
    send(3); assert(rejected==1 && steps==0 && unavailable==1);
    send(1); send(3); assert(paused && steps==1);
    send(2); assert(!paused);
    command.arguments[2]=((Dkr2Value){.real=1.5f}).bits;
    command.arguments[3]=((Dkr2Value){.integer=-1}).bits;
    send(4); assert(handled==1 && cmc_var_0==1.5 && cmc_var_1==-1);
    command.arguments[2]=0; command.arguments[3]=0;
    send(4); assert(handled==2 && cmc_var_0==0 && cmc_var_1==0);
    waiting=10; CALLBACK(); assert(waiting==2 && handled==10);
}
""".replace("CALLBACK", callback)
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "dkr").mkdir()
            (root / "dkr/game.h").write_text(MOCK)
            (root / "dkr/development.h").write_text("")
            (root / "main.c").write_text(c + run)
            exe = root / ("actions.exe" if sys.platform == "win32" else "actions")
            subprocess.run([CC, "-std=c11", "-I", tmp, str(root / "main.c"), "-o", str(exe)], check=True)
            subprocess.run([str(exe)], timeout=5, check=True)

    def test_revision_and_stale_asset(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            p = new_project("starting-bananas")
            path = root / "project.cmclab"
            (root / "assets").mkdir()
            asset = root / "assets/input"
            asset.write_bytes(b"one")
            p["resources"] = [dict(id="input", path="assets/input")]
            save(path, p)
            old = revision(p, path)
            p["graphs"][0]["nodes"][0]["x"] += 20
            self.assertEqual(old, revision(p, path))
            self.assertNotEqual(old, revision(p, path, True))
            asset.write_bytes(b"two")
            self.assertNotEqual(old, revision(p, path))
            p["resources"][0]["sha256"] = "0" * 64
            with self.assertRaises(ValueError):
                stage(p, path, root / "new")

    def test_cancel_and_failed_receipts(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            flag = root / "cancel"
            flag.touch()
            p = new_project("blank")
            r = build(p, root / "p.cmclab", root, cancel=flag)
            self.assertEqual(r["status"], "cancelled")
            p["metadata"]["id"] = "../"
            fail = build(p, root / "p.cmclab", root)
            self.assertEqual(fail["status"], "failed")
            self.assertIn("portable", fail["log"])
            self.assertIn("issues", fail)
            for receipt in (r, fail):
                self.assertNotIn("package", receipt)
                self.assertEqual(receipt["id"], json.loads((Path(receipt["path"]) / "receipt.json").read_text())["id"])
