"""Unit test path/manifest resolution using non-executable dummy files; no fake build."""

import os
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

from engine import service
from engine.model import save


class BundleTests(unittest.TestCase):
    def test_bundled_no_fallback_and_tampering(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            tools = root / "tools"
            tools.mkdir()
            entries = {}
            for name in ("clang", "lld", "modtool"):
                f = tools / (name + ".exe")
                f.write_bytes(("dummy-" + name).encode())
                entries[name] = {"path": f.relative_to(root).as_posix(), "sha256": service.sha(f)}
            py = tools / "python" / ("python.exe" if os.name == "nt" else "bin/python3.12")
            py.parent.mkdir(parents=True)
            py.write_bytes(b"test fixture, not executable")
            manifest = tools / "toolchain.json"
            data = {"schema": 1, "tools": entries, "support": {py.relative_to(root).as_posix(): service.sha(py)}}
            save(manifest, data)
            with (
                patch.multiple(service, ROOT=root, BUNDLE=manifest),
                patch.object(service, "sdk_integrity", return_value=70),
                patch.object(service.sys, "executable", str(py)),
            ):
                self.assertTrue(service.doctor()["ready"])
                self.assertEqual(service.doctor()["source"], "bundled")
                with self.assertRaisesRegex(ValueError, "Portable releases"):
                    service.pin("a", "b", "c")
                (tools / "clang.exe").write_bytes(b"changed")
                self.assertFalse(service.doctor()["ready"])
                self.assertIn("Missing or changed bundled file", service.doctor()["tools"]["clang"]["error"])
                (tools / "clang.exe").write_bytes(b"dummy-clang")
                py.write_bytes(b"changed runtime")
                self.assertFalse(service.doctor()["ready"])
                py.write_bytes(b"test fixture, not executable")
                data["tools"]["clang"]["path"] = "../elsewhere.exe"
                save(manifest, data)
                self.assertFalse(service.doctor()["ready"])
                manifest.unlink()
                self.assertFalse(service.doctor()["ready"])


if __name__ == "__main__":
    unittest.main()
