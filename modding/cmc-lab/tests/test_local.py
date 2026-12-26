"""Exercise loopback UI HTTP contract (not a rendered browser interaction test)."""

import base64
import io
import json
from pathlib import Path
import re
import subprocess
import sys
import unittest
import urllib.request
import zipfile

ROOT = Path(__file__).resolve().parents[1]


class LocalTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.proc = subprocess.Popen(
            [sys.executable, str(ROOT / "local_editor.py"), "--port", "0", "--no-browser"],
            cwd=ROOT,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
        )
        line = cls.proc.stdout.readline()
        cls.base = re.search(r"http://127\.0\.0\.1:\d+", line).group()
        cls.html = urllib.request.urlopen(cls.base).read().decode()
        cls.token = re.search(r'name="cmc-token" content="([^"]+)"', cls.html).group(1)

    @classmethod
    def tearDownClass(cls):
        cls.proc.terminate()
        cls.proc.communicate(timeout=10)

    def api(self, cmd, payload={}):
        req = urllib.request.Request(
            self.base + "/api/" + cmd,
            data=json.dumps(payload).encode(),
            headers={"Content-Type": "application/json", "X-CMC-Token": self.token, "Origin": self.base},
        )
        return json.load(urllib.request.urlopen(req))

    def test_all(self):
        self.assertIn("CMC LAB", self.html)
        self.assertIn("drawWires", urllib.request.urlopen(self.base + "/app.js").read().decode())
        self.assertIn(".graph", urllib.request.urlopen(self.base + "/style.css").read().decode())
        cat = self.api("catalog")
        self.assertEqual(len(cat["nodes"]), 70)
        p = self.api("new", {"template": "starting-bananas"})
        self.assertFalse(any(i["severity"] == "error" for i in self.api("validate", {"project": p})["issues"]))
        f = self.api("preview", {"project": p})["files"]
        self.assertIn("dkr_racer_set", f["main.c"])
        exp = self.api("export-source", {"project": p})
        z = zipfile.ZipFile(io.BytesIO(base64.b64decode(exp["data"])))
        self.assertIn("mod.toml", z.namelist())
        d = self.api("doctor")
        self.assertIn("ready", d)

    def test_action_route_round_trip(self):
        project = self.api("new", {"template": "blank"})
        self.assertEqual(self.api("open", {"project": project})["project"], project)
        result = self.api("handler", {"project": project, "action": 4, "create": True})
        found = self.api("handler", {"project": result["project"], "action": 4})
        self.assertEqual(found["node"], result["node"])
        self.assertEqual(found["graph"], result["graph"])
        self.assertEqual(found["project"], result["project"])
        project["graphs"][0].pop("id")
        with self.assertRaises(urllib.error.HTTPError) as ctx:
            self.api("open", {"project": project})
        self.assertEqual(ctx.exception.code, 400)
        ctx.exception.close()

    def test_unauthorized(self):
        req = urllib.request.Request(
            self.base + "/api/catalog", data=b"{}", headers={"Content-Type": "application/json"}
        )
        with self.assertRaises(urllib.error.HTTPError) as ctx:
            urllib.request.urlopen(req)
        self.assertEqual(ctx.exception.code, 403)
        ctx.exception.close()


if __name__ == "__main__":
    unittest.main(verbosity=2)
