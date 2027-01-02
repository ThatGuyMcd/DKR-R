"""Run only trusted SDK validators on disposable vanilla drafts."""

import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
import uuid
import zipfile

LAB = Path(__file__).resolve().parents[2] / "modding" / "cmc-lab"


class CreatorCommands(unittest.TestCase):
    def setUp(self):
        root = tempfile.TemporaryDirectory(prefix="cmc draft ")
        self.addCleanup(root.cleanup)
        self.home = Path(root.name).resolve()
        self.base = self.home / "cmc-lab"
        self.folder = self.base / "projects" / "project-sample"
        self.folder.mkdir(parents=True)
        self.project = self.folder / "sample.cmclab"
        self.original = (LAB / "templates" / "blank.cmclab").read_bytes()
        self.project.write_bytes(self.original)

    def invoke(self, action, key="sample", folder=None):
        fresh = folder is None
        if fresh:
            folder = self.base / "jobs" / uuid.uuid4().hex
            folder.mkdir(parents=True)
        run = subprocess.run(
            [sys.executable, "-I", "-B", str(LAB / "launcher.py"), action, str(self.home), key, folder.name],
            cwd=self.folder,
            capture_output=True,
            timeout=30,
            check=False,
        )
        response = json.loads(run.stdout)
        if fresh:
            self.assertEqual(json.loads((folder / "result.json").read_text(encoding="ascii")), response)
        return response, folder

    def test_starters(self):
        for path in (LAB / "templates").glob("*.cmclab"):
            with self.subTest(starter=path.name):
                before = path.read_bytes()
                self.project.write_bytes(before)
                report, job = self.invoke("source")
                self.assertEqual(report["status"], "exported", report)
                with zipfile.ZipFile(job / "source.zip") as z:
                    self.assertIsNone(z.testzip())
                    self.assertIn("mod.toml", z.namelist())
                self.assertEqual(before, self.project.read_bytes())

    def test_visual_request_with_native_lock(self):
        folder = self.base / "jobs" / uuid.uuid4().hex
        folder.mkdir(parents=True)
        (folder / "visual.json").write_text("{}", encoding="ascii")
        lock = folder / "visual.json.lock"
        lock.write_bytes(b"unexpected")
        self.assertEqual(self.invoke("visual", folder=folder)[0]["status"], "failed")
        self.assertFalse((folder / "result.json").exists())
        lock.write_bytes(b"")
        self.assertEqual(self.invoke("check", folder=folder)[0]["status"], "failed")
        self.assertFalse((folder / "result.json").exists())
        # The invalid request should now reach validation and produce a receipt.
        report, _ = self.invoke("visual", folder=folder)
        self.assertEqual(report["status"], "failed")
        self.assertEqual(json.loads((folder / "result.json").read_bytes()), report)
        self.assertEqual(lock.read_bytes(), b"")

    def test_diagnostics(self):
        for section, value in [
            ("dependencies", ["bad id"]),
            ("target", {"api": 999}),
            ("resources", [{"id": "hidden", "path": "../secret"}]),
        ]:
            with self.subTest(section=section):
                data = json.loads(self.original)
                data[section] = value
                self.project.write_text(json.dumps(data), encoding="utf8")
                result, job = self.invoke("source")
                self.assertIn(result["status"], ("invalid", "failed"))
                self.assertFalse((job / "source.zip").exists())

    def test_rejects_reuse_and_external_paths(self):
        report, folder = self.invoke("check")
        self.assertEqual("checked", report["status"])
        previous = (folder / "result.json").read_bytes()
        self.assertEqual(self.invoke("source", folder=folder)[0]["status"], "failed")
        self.assertEqual((folder / "result.json").read_bytes(), previous)
        self.assertEqual(self.invoke("source", key="../sample")[0]["status"], "failed")
        self.assertEqual(self.invoke("run")[0]["status"], "failed")
        self.assertEqual(self.original, self.project.read_bytes())


if __name__ == "__main__":
    unittest.main()
