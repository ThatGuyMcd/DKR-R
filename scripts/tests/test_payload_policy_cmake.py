"""PayloadPolicy.cmake: dual-revision and single-revision payload selection."""

from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

MODULE = Path(__file__).parents[2] / "runtime-recomp/cmake/PayloadPolicy.cmake"


@unittest.skipUnless(shutil.which("cmake"), "cmake not installed")
class PayloadPolicy(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name).resolve()
        self.source = self.root / "source"
        self.build = self.root / "build-tree"
        self.source.mkdir()
        (self.source / "CMakeLists.txt").write_text(
            "cmake_minimum_required(VERSION 3.20)\nproject(payload_policy NONE)\n"
            "set(DKR_RUNTIME_BUILD_GENERATED ON CACHE BOOL \"\")\n"
            f'include("{MODULE.as_posix()}")\n'
            "dkr_validate_payload_selection()\n"
        )

    def configure(self, *definitions):
        return subprocess.run(
            ["cmake", "-S", str(self.source), "-B", str(self.build), *[f"-D{d}" for d in definitions]],
            capture_output=True,
            text=True,
            check=False,
        )

    def assertAccepted(self, *definitions):
        done = self.configure(*definitions)
        self.assertEqual(done.returncode, 0, done.stderr)

    def assertRejected(self, expected, *definitions):
        done = self.configure(*definitions)
        self.assertNotEqual(done.returncode, 0)
        self.assertIn(expected, done.stderr)

    def test_single_primary_needs_only_its_own_payload(self):
        self.assertAccepted("DKR_PRIMARY_REVISION=80", f"DKR_GENERATED_SOURCE_V80={self.root / 'v80'}")

    def test_single_primary_without_its_payload_is_rejected(self):
        self.assertRejected("requires DKR_GENERATED_SOURCE_V80", "DKR_PRIMARY_REVISION=80")

    def test_dual_build_still_requires_both_payloads(self):
        self.assertRejected("DKR_GENERATED_SOURCE_V77", f"DKR_GENERATED_SOURCE_V80={self.root / 'v80'}")

    def test_dual_build_rejects_a_missing_v80(self):
        self.assertRejected("DKR_GENERATED_SOURCE_V80", f"DKR_GENERATED_SOURCE_V77={self.root / 'v77'}")

    def test_dual_build_accepts_two_distinct_directories(self):
        self.assertAccepted(f"DKR_GENERATED_SOURCE_V77={self.root / 'v77'}", f"DKR_GENERATED_SOURCE_V80={self.root / 'v80'}")

    def test_dual_build_rejects_one_directory_for_both(self):
        shared = self.root / "shared"
        self.assertRejected(
            "different generated source",
            f"DKR_GENERATED_SOURCE_V77={shared}",
            f"DKR_GENERATED_SOURCE_V80={shared}",
        )

    def test_unknown_primary_revision_is_rejected(self):
        self.assertRejected("must be empty, 77 or 80", "DKR_PRIMARY_REVISION=81")

    def test_a_build_without_generated_code_skips_the_policy(self):
        self.assertAccepted("DKR_RUNTIME_BUILD_GENERATED=OFF")


if __name__ == "__main__":
    unittest.main()
