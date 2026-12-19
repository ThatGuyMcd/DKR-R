#!/usr/bin/env python3
"""The owned rollback contracts stay frozen at the approved values: the
configure emits exactly those, the contract doc records them, and no source
hash chain feeds them again."""

from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
RUNTIME = ROOT / "runtime-recomp"
HEADER = RUNTIME / "src/game/netplay/legacy_identity.hpp"
DOC = ROOT / "docs/contracts/ONLINE_IDENTITY.md"
# sha256("<shipped v1.0.15 value>|checkpoints-127-v1"); the v1.0.15 values are
# in docs/notes/2026-11-13-fold-v1015.md and the derivation in
# docs/contracts/ONLINE_IDENTITY.md.
CONTRACTS = {
    "77": "5e4546d1209d785da50787207228884e02a47a6a8aad06838c3df1243dd321d4",
    "80": "a52b30e2761b60e7526296858cf858478244b1d6308b63174c9e5310f1d9d57b",
}
# The digests v1.0.15 appended to the owned adapter identity, in order
# (experimental_runtime.cpp runtime_engine_identity).
ENGINE_SALTS = (
    "5b174d993b686bc965a25b30d2469716c129e701b0f46d5aadd1d771cb7e3056",
    "213eec0456be89e847a29a8952914eb374976aacf95f18c90ab37479dd9245b3",
    "e1f2ebf647cdbe03052096f099ed26c2f35a4656c3c749031c81390781a4fedc",
    "731559cac6456c0b54894752e473a258bd0883d947b86003067c86be508ff055",
)


class OnlineIdentityTests(unittest.TestCase):
    def test_runtime_uses_separate_network_and_package_versions(self):
        cmake = (RUNTIME / "CMakeLists.txt").read_text(encoding="utf-8")
        self.assertIn('dkr_read_network_compatibility("${CMAKE_CURRENT_LIST_DIR}/../NETWORK_COMPATIBILITY")', cmake)
        self.assertIn('DKR_RELEASE_VERSION="${DKR_RELEASE_VERSION}"', cmake)
        self.assertIn('DKR_NETWORK_RELEASE_VERSION="${DKR_NETWORK_RELEASE_VERSION}"', cmake)
        self.assertEqual((ROOT / "NETWORK_COMPATIBILITY").read_text(encoding="ascii").strip(), "1.0.20")

    def network_release(self, pin):
        with tempfile.TemporaryDirectory() as scratch:
            script = Path(scratch) / "release.cmake"
            script.write_text(
                "cmake_minimum_required(VERSION 3.24)\n"
                f'include("{(RUNTIME / "cmake/NetworkCompatibility.cmake").as_posix()}")\n'
                f'dkr_read_network_compatibility("{pin.as_posix()}")\n'
                'message("package=${DKR_RELEASE_VERSION} network=${DKR_NETWORK_RELEASE_VERSION}")\n',
                encoding="utf-8",
            )
            return subprocess.run(
                ["cmake", "-DDKR_RELEASE_VERSION=1.0.21-rc2", "-DDKR_NETWORK_RELEASE_VERSION=9.9.9", "-P", str(script)],
                capture_output=True,
                text=True,
            )

    @unittest.skipUnless(shutil.which("cmake"), "needs cmake")
    def test_future_package_and_stale_cache_do_not_change_network_release(self):
        done = self.network_release(ROOT / "NETWORK_COMPATIBILITY")
        self.assertEqual(done.returncode, 0, done.stderr)
        self.assertIn("package=1.0.21-rc2 network=1.0.20", done.stderr)

    @unittest.skipUnless(shutil.which("cmake"), "needs cmake")
    def test_network_release_requires_a_single_numeric_version(self):
        with tempfile.TemporaryDirectory() as scratch:
            pin = Path(scratch) / "NETWORK_COMPATIBILITY"
            self.assertNotEqual(self.network_release(pin).returncode, 0)
            for invalid in (
                b"",
                b"v1.0.20",
                b"01.0.20",
                b"1.0",
                b"1.0.20-rc1",
                b"1.0.20 ",
                b"1.0.20\n1.0.21",
                b"1.0.20\x00",
                b"1.0." + b"9" * 42,
            ):
                with self.subTest(invalid=invalid):
                    pin.write_bytes(invalid)
                    self.assertNotEqual(self.network_release(pin).returncode, 0)
            for ending in (b"", b"\n", b"\r\n"):
                with self.subTest(ending=ending):
                    pin.write_bytes(b"2.10.0" + ending)
                    done = self.network_release(pin)
                    self.assertEqual(done.returncode, 0, done.stderr)
                    self.assertIn("network=2.10.0", done.stderr)

    def test_header_holds_the_approved_contracts(self):
        text = HEADER.read_text(encoding="utf-8")
        for revision, value in CONTRACTS.items():
            with self.subTest(revision=revision):
                found = re.findall(rf'^#define DKR_LEGACY_OWNED_BUILD_ID_V{revision} "([0-9a-f]+)"$', text, re.M)
                self.assertEqual(found, [value])

    def test_header_holds_the_shipped_engine_salts(self):
        text = HEADER.read_text(encoding="utf-8")
        found = re.findall(r'^#define DKR_LEGACY_ENGINE_SALT_(\d) "([0-9a-f]+)"$', text, re.M)
        self.assertEqual(found, [(str(i), salt) for i, salt in enumerate(ENGINE_SALTS, 1)])

    def test_engine_salts_are_defined_only_in_the_header(self):
        # Each salt value appears in source only in legacy_identity.hpp, and the
        # engine identity appends all four by name, in order.
        offenders = []
        for path in sorted(RUNTIME.rglob("*")):
            if path == HEADER or not path.is_file() or path.suffix not in (".c", ".cc", ".cpp", ".h", ".hpp", ".inl"):
                continue
            text = path.read_text(encoding="utf-8", errors="replace")
            offenders += [f"{path.relative_to(ROOT)}: {salt[:12]}" for salt in ENGINE_SALTS if salt in text]
        self.assertEqual(offenders, [])
        runtime = (RUNTIME / "src/game/netplay/experimental_runtime.cpp").read_text(encoding="utf-8")
        # The runtime and a ROM-free authority both use this same implementation.
        self.assertIn("owned_engine_identity(owned_adapter_identity(r), digest)", runtime)
        self.assertNotIn("DKR_LEGACY_ENGINE_SALT_", runtime)
        header = HEADER.read_text(encoding="utf-8")
        uses = re.findall(r"base\s*\+=\s*(DKR_LEGACY_ENGINE_SALT_\d);", header)
        self.assertEqual(uses, [f"DKR_LEGACY_ENGINE_SALT_{i}" for i in range(1, 5)])

    @unittest.skipUnless(shutil.which("cmake"), "needs cmake")
    def test_configure_emits_the_approved_contracts(self):
        with tempfile.TemporaryDirectory() as scratch:
            script = Path(scratch) / "emit.cmake"
            script.write_text(
                f'set(CMAKE_CURRENT_LIST_DIR "{(RUNTIME / "cmake").as_posix()}")\n'
                f'include("{(RUNTIME / "cmake/OnlineIdentity.cmake").as_posix()}")\n'
                'message("V77=${DKR_OWNED_BUILD_ID_V77}")\nmessage("V80=${DKR_OWNED_BUILD_ID_V80}")\n',
                encoding="utf-8",
            )
            done = subprocess.run(["cmake", "-P", str(script)], capture_output=True, text=True, check=True)
        emitted = dict(re.findall(r"^V(77|80)=(\S*)$", done.stderr, re.M))
        self.assertEqual(emitted, CONTRACTS)

    def test_contract_doc_matches(self):
        text = DOC.read_text(encoding="utf-8")
        for revision, value in CONTRACTS.items():
            with self.subTest(revision=revision):
                self.assertRegex(text, rf"\| `DKR_OWNED_BUILD_ID_V{revision}` \| `{value}` \|")

    def test_only_online_identity_cmake_writes_the_contracts(self):
        # A bare DKR_OWNED_BUILD_ID_V77/V80 word in a CMake command is the
        # variable being written (set, string(SHA256 ...), file(SHA256 ...),
        # list, ...); reads are ${...} and compile definitions are NAME=.
        # Only OnlineIdentity.cmake may write them, so no glob or file hash
        # can feed them again. Clearing v80 without the Rev A engine is the
        # one exception.
        written = re.compile(r"(?<![{\w])DKR_OWNED_BUILD_ID_V(?:77|80|\$\{\w+\})(?![\w}=])")
        command = re.compile(r"\b(\w+)\s*\(((?:[^()]|\([^()]*\))*)\)")
        allowed = RUNTIME / "cmake/OnlineIdentity.cmake"
        offenders = []
        for path in sorted([*RUNTIME.rglob("*.cmake"), *RUNTIME.rglob("CMakeLists.txt")]):
            if path == allowed:
                continue
            for match in command.finditer(path.read_text(encoding="utf-8", errors="replace")):
                args = " ".join(match.group(2).split())
                if written.search(args) and f"{match.group(1)}({args})" != 'set(DKR_OWNED_BUILD_ID_V80 "")':
                    offenders.append(f"{path.relative_to(ROOT)}: {match.group(1)}({args[:100]})")
        self.assertEqual(offenders, [])

    def test_no_source_hash_feeds_the_contracts(self):
        cmake = (RUNTIME / "CMakeLists.txt").read_text(encoding="utf-8")
        self.assertNotIn("string(SHA256 DKR_OWNED_BUILD_ID_V", cmake)
        self.assertNotIn("dkr_owned_content_identity(", cmake)
        self.assertIn("include(cmake/OnlineIdentity.cmake)", cmake)


if __name__ == "__main__":
    unittest.main()
