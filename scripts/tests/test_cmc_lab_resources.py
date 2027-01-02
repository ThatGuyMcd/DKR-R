"""The installed editor needs both complete SDKs, without local authoring data."""

import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).parents[1] / "release"))
import cmc_resources  # noqa: E402
import package_release as package  # noqa: E402


class LabResources(unittest.TestCase):
    def test_legacy_update_path_budget(self):
        package.check_windows_staging({"assets/cmc.dkrpack": {}, "a" * 59: {}})
        for name in (
            "a" * 60,
            "a" * 58 + "\U0001f3c1",
            "assets/cmc-lab/tools/llvm/lib/clang/18/include/openmp_wrappers/__clang_openmp_device_functions.h",
        ):
            with self.subTest(name=name), self.assertRaisesRegex(ValueError, "staging path"):
                package.check_windows_staging({name: {}})

    def test_desktop_layouts(self):
        for prefix in ("", "usr/bin/"):
            with self.subTest(prefix=prefix), tempfile.TemporaryDirectory() as tmp:
                root = Path(tmp)
                assets = root / prefix / "assets"
                package.cmc_lab(assets)
                files = package.scan(root)
                lab = prefix + "assets/cmc-lab/"
                self.assertIn(lab + "engine/service.py", files)
                self.assertIn(lab + "launcher.py", files)
                self.assertIn(lab + "registry/nodes.json", files)
                self.assertNotIn(lab + "cmclab.py", files)
                self.assertEqual(sum(f.endswith(".cmclab") for f in files), 6)
                self.assertFalse(any("/tools/" in f or "toolchain.json" in f for f in files))
                for version, count in (("2.1", 62), ("2.2", 72)):
                    kit = lab + f"sdk/DKR-R-Modding-SDK-{version}/"
                    self.assertEqual(sum(f.startswith(kit) for f in files), count)
                    for name, digest in cmc_resources.lab_inventory(version).items():
                        self.assertEqual(files[kit + name]["sha256"], digest)
                with self.assertRaises(ValueError):
                    package.cmc_lab(assets)
                extra = assets / "unlisted.html"
                extra.write_text("unexpected")
                with self.assertRaises(ValueError):
                    package.scan(root)
                extra.unlink()
                (root / lab / "sdk/DKR-R-Modding-SDK-2.2/MODDERS-GUIDE.html").write_text("modified")
                with self.assertRaises(ValueError):
                    package.scan(root)

    def test_explicit_toolchain_only(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            files = {
                "clang": "tools/llvm/bin/clang",
                "lld": "tools/llvm/bin/ld.lld",
                "modtool": "tools/recomp/RecompModTool",
            }
            helpers = (
                "tools/python/bin/python3.12",
                "tools/llvm/bin/llvm-nm",
                "tools/llvm/bin/llvm-symbolizer",
                "tools/licenses/notice.txt",
            )
            for name in (*files.values(), *helpers):
                (root / name).parent.mkdir(parents=True, exist_ok=True)
                (root / name).write_text(name, encoding="ascii")
            manifest = root / "tools/toolchain.json"
            data = {
                "schema": 1,
                "tools": {k: {"path": v, "sha256": package.sha(root / v)} for k, v in files.items()},
                "support": {v: package.sha(root / v) for v in helpers},
            }
            manifest.write_text(json.dumps(data), encoding="ascii")
            (root / "tools/extra.txt").write_text("private")
            digest = package.sha(manifest)
            dest = root / "clean"
            self.assertEqual(len(cmc_resources.install_tools(root, digest, dest, False)), 4)
            self.assertFalse((dest / "tools/extra.txt").exists())
            with self.assertRaises(ValueError):
                cmc_resources.install_tools(root, "0" * 64, root / "mismatch", False)
            with self.assertRaises(ValueError):
                cmc_resources.install_tools(root, digest, root / "platform", True)
            (root / files["lld"]).write_text("modified")
            with self.assertRaises(ValueError):
                cmc_resources.install_tools(root, digest, root / "changed", False)
            data["support"]["../unlisted"] = "0" * 64
            manifest.write_text(json.dumps(data), encoding="ascii")
            with self.assertRaises(ValueError):
                cmc_resources.install_tools(root, package.sha(manifest), root / "outside", False)

    def test_reject_invalid_kit_entries(self):
        for name in ("../outside", "/absolute", "C:/outside", "build.py"):
            with self.subTest(name=name), tempfile.TemporaryDirectory() as tmp:
                with patch.object(cmc_resources, "lab_inventory", return_value={name: "0" * 64}):
                    with self.assertRaises(ValueError):
                        package.cmc_lab(Path(tmp) / "assets")
