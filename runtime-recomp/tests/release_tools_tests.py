#!/usr/bin/env python3
"""scripts/release/: finalize.py refuses a release unless every required check
ran and passed and none is pending (the real registry has none pending, so it
finalizes once every gate passed); the package checks catch pre-release
labels; the release steps read their version from VERSION."""

import contextlib
import io
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import textwrap
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "scripts/release"))
import check_docs  # noqa: E402
import evidence  # noqa: E402
import finalize  # noqa: E402
import lock_inputs  # noqa: E402
import package_release  # noqa: E402
import qualify_updates  # noqa: E402
import release_common  # noqa: E402


def junit(cases):
    """A CTest JUnit file: (name, labels, outcome) per test."""
    rows = []
    for name, labels, outcome in cases:
        body = f'<properties><property name="cmake_labels" value="{";".join(labels)}"/></properties>'
        status = {"passed": "run", "failed": "fail", "skipped": "notrun"}[outcome]
        extra = {"passed": "", "failed": "<failure/>", "skipped": "<skipped/>"}[outcome]
        rows.append(f'<testcase name="{name}" status="{status}">{body}{extra}</testcase>')
    return f'<?xml version="1.0"?><testsuite>{"".join(rows)}</testsuite>'


class RequiredChecksTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)

    def registry(self, text):
        path = self.root / "required_checks.toml"
        path.write_text(textwrap.dedent(text))
        return finalize.registry(path)

    def runs(self, cases):
        path = self.root / "ctest.xml"
        path.write_text(junit(cases))
        results = finalize.ctest_results(path)
        return {platform: results for platform in finalize.PLATFORMS}

    def test_the_real_registry_has_nothing_pending_and_finalizes_when_every_check_passed(self):
        checks = finalize.registry()
        self.assertEqual([c.id for c in checks if c.pending], [])
        with contextlib.redirect_stdout(io.StringIO()):
            self.assertEqual(finalize.main(["--check-registry"]), 0)
        everything = [(c.test or f"{c.label}-test", [c.label] if c.label else [], "passed") for c in checks]
        report = finalize.verify_checks(checks, self.runs(everything))
        tests = {c.id: c.test for c in checks}
        self.assertEqual(tests["vehicle-original-textures"], "DKRVehicleOriginalAudit")
        self.assertEqual(tests["vehicle-original-textures-before"], "DKRVehicleOriginalBeforeChecks")
        self.assertEqual(set(report), set(finalize.PLATFORMS))
        missing = [case for case in everything if case[0] != "DKRVehicleOriginalAudit"]
        with self.assertRaisesRegex(finalize.FinalizeError, "vehicle-original-textures did not run"):
            finalize.verify_checks(checks, self.runs(missing))

    def test_a_missing_or_failed_check_fails(self):
        checks = self.registry(
            """
            [[check]]
            id = "runtime"
            ctest_label = "runtime"
            why = "w"
            [[check]]
            id = "one"
            ctest_test = "DKROne"
            why = "w"
            """
        )
        with self.assertRaisesRegex(finalize.FinalizeError, "one did not run"):
            finalize.verify_checks(checks, self.runs([("DKRA", ["runtime"], "passed")]))
        with self.assertRaisesRegex(finalize.FinalizeError, "runtime has tests that didn't pass: DKRB"):
            finalize.verify_checks(
                checks,
                self.runs([("DKRA", ["runtime"], "passed"), ("DKRB", ["runtime"], "failed"), ("DKROne", [], "passed")]),
            )
        with self.assertRaisesRegex(finalize.FinalizeError, "didn't pass: DKROne"):
            finalize.verify_checks(checks, self.runs([("DKRA", ["runtime"], "passed"), ("DKROne", [], "skipped")]))

    def test_a_pending_check_fails_even_when_everything_else_passed(self):
        checks = self.registry(
            """
            [[check]]
            id = "runtime"
            ctest_label = "runtime"
            why = "w"
            [[check]]
            id = "fixture"
            ctest_test = "DKRFixture"
            why = "the old fixture"
            pending = "C5"
            """
        )
        with self.assertRaisesRegex(finalize.FinalizeError, r"still pending.*\n  fixture \(C5\): the old fixture"):
            finalize.verify_checks(checks, self.runs([("DKRA", ["runtime"], "passed"), ("DKRFixture", [], "passed")]))

    def test_all_checks_passed_and_none_pending_succeeds(self):
        checks = self.registry(
            """
            [[check]]
            id = "runtime"
            ctest_label = "runtime"
            why = "w"
            """
        )
        report = finalize.verify_checks(checks, self.runs([("DKRA", ["host", "runtime"], "passed")]))
        self.assertEqual(report["windows"], {"runtime": 1})

    def test_an_entry_needs_exactly_one_selector(self):
        with self.assertRaisesRegex(finalize.FinalizeError, "exactly one"):
            self.registry('[[check]]\nid = "x"\nwhy = "w"\n')


class PackageCheckTests(unittest.TestCase):
    def test_prerelease_labels_are_found_in_narrow_and_wide_text(self):
        for label in ("1.0.7+beta.10", "1.0.10-vehicle-playtest.3", "1.0.16-playtest.1", "1.0.16-beta.2"):
            for data in (b"\0x" + label.encode() + b"\0", b"\0" + label.encode("utf-16-le")):
                with self.subTest(label=label, wide=len(data) > 20):
                    self.assertIsNotNone(package_release.prerelease_label(data))
        self.assertIsNone(package_release.prerelease_label(b"DKR-R 1.0.11 Release Build\0"))

    def test_versioned_source_directories_are_ignored(self):
        for path in ("/build/DKR-R-1.0.16-playtest.1/src/game.cpp", r"C:\build\1.0.16-playtest.1\game.cpp"):
            for encoding in ("utf-8", "utf-16-le"):
                self.assertIsNone(package_release.prerelease_label(path.encode(encoding)))

    def test_current_playtest_does_not_hide_other_prerelease_labels(self):
        current = "1.0.16-playtest.1"
        for encoding in ("utf-8", "utf-16-le"):
            self.assertIsNone(package_release.prerelease_label(current.encode(encoding), current))
            for stale in ("1.0.15-playtest.1", "1.0.16-playtest.10", "1.0.16-beta.2"):
                self.assertEqual(
                    package_release.prerelease_label((current + "\0" + stale).encode(encoding), current), stale
                )

    def test_the_runtime_must_carry_both_contracts(self):
        data = b"".join(package_release.FEATURES)
        with self.assertRaisesRegex(ValueError, "Rollback contract"):
            package_release.features(data)
        ids = release_common.contracts()
        self.assertEqual(set(ids), {"77", "80"})
        self.assertEqual(package_release.features(data + b"".join(v.encode() for v in ids.values())), ids)


class ReleaseIdentityTests(unittest.TestCase):
    def test_names_follow_the_version_file(self):
        v = (ROOT / "VERSION").read_text().strip()
        self.assertEqual(release_common.version(), v)
        self.assertEqual(release_common.tag(), "Version" + v)
        self.assertEqual(release_common.packages()["windows-x64"][2], f"DKR-R-{v}-Windows-x64.zip")
        self.assertTrue((release_common.release_docs() / "RELEASE-NOTES.txt").is_file())

    def test_handoff_uses_the_current_release_documents(self):
        notes = release_common.release_docs() / "RELEASE-NOTES.txt"
        documents = finalize.handoff_documents()
        self.assertEqual(documents["RELEASE-NOTES.txt"], notes)
        self.assertEqual(documents[f"DKR-R-v{release_common.version()}-Changelog.txt"], notes)
        self.assertEqual(documents["README.txt"], ROOT / "packaging/RELEASE-README.md")
        self.assertEqual(documents["UPDATER.txt"], ROOT / "docs/UPDATES.md")
        for name, source in documents.items():
            with self.subTest(name=name):
                self.assertIn(release_common.version(), source.read_text(encoding="utf-8"))

    def test_missing_document_leaves_no_partial_handoff(self):
        with tempfile.TemporaryDirectory() as folder:
            work = Path(folder)
            output = work / "handoff"
            with patch.object(finalize, "handoff_documents", return_value={"README.txt": work / "missing.md"}):
                with self.assertRaisesRegex(finalize.FinalizeError, "missing.md"):
                    finalize.finalize(work, output)
            self.assertFalse(output.exists())

    def test_qualify_updates_refuses_a_package_that_differs_from_its_receipt(self):
        with tempfile.TemporaryDirectory() as temp:
            previous = Path(temp) / "DKR-R-1.0.10-Windows-x64.zip"
            previous.write_bytes(b"zip")
            receipt = Path(temp) / "receipt.json"
            artifact = {"name": previous.name, "sha256": "0" * 64}
            receipt.write_text(json.dumps({"version": "1.0.10", "platform": "windows", "artifact": artifact}))
            err = io.StringIO()
            with contextlib.redirect_stderr(err):
                status = qualify_updates.main(["--previous", str(previous), "--previous-receipt", str(receipt)])
        self.assertEqual(status, 1)
        self.assertIn("differs from its receipt", err.getvalue())

    def test_doc_dispositions(self):
        v = release_common.version()
        self.assertEqual(check_docs.disposition(f"docs/releases/{v}/RELEASE-NOTES.txt", set()), "release-notes")
        self.assertEqual(check_docs.disposition("docs/BUILDING.md", {"docs/BUILDING.md"}), "updated-current-document")
        self.assertEqual(check_docs.disposition("docs/releases/1.0.0/X.md", set()), "historical-record-preserved")

    def test_changed_archives_preserve_old_links_and_current_links_still_fail(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            archive = "docs/releases/1.0.0/old.md"
            current = "docs/current.md"
            for name in (archive, current):
                (root / name).parent.mkdir(parents=True, exist_ok=True)
                (root / name).write_text("[missing](missing.md)\n")
            output = root / "evidence"
            with (
                patch.object(check_docs, "ROOT", root),
                patch.object(check_docs, "files", return_value=[archive, current]),
                patch.object(check_docs, "changed_since", return_value={archive, current}),
                contextlib.redirect_stdout(io.StringIO()),
            ):
                self.assertEqual(check_docs.main(["--since", "previous", "--evidence", str(output)]), 1)
            report = json.loads((output / "DOCUMENTATION-CHECKS.json").read_text())
            self.assertEqual(report["broken_links"], [{"path": current, "link": "missing.md"}])
            self.assertEqual(report["dispositions"]["historical-record-preserved"], 1)


class InputLockTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)

    def tree(self, name, files):
        base = self.root / name
        for relative, data in files.items():
            (base / relative).parent.mkdir(parents=True, exist_ok=True)
            (base / relative).write_bytes(data)
        return base

    def test_line_endings_and_provenance_do_not_count(self):
        lf = self.tree("lf", {"funcs_0.c": b"int a;\nint b;\n", "sub/x.h": b"#pragma once\n", "manifest.json": b"{}"})
        crlf = self.tree(
            "crlf", {"funcs_0.c": b"int a;\r\nint b;\r\n", "sub/x.h": b"#pragma once\r\n", "manifest.json": b"[1]"}
        )
        self.assertEqual(lock_inputs.digest(lf), lock_inputs.digest(crlf))
        changed = self.tree("changed", {"funcs_0.c": b"int a;\nint c;\n", "sub/x.h": b"#pragma once\n"})
        self.assertNotEqual(lock_inputs.digest(lf), lock_inputs.digest(changed))
        raw = self.tree("raw", {"blob.bin": b"a\r\n"})
        raw_lf = self.tree("raw-lf", {"blob.bin": b"a\n"})
        self.assertNotEqual(lock_inputs.digest(raw), lock_inputs.digest(raw_lf), "non-text files hash raw")
        renamed = self.tree("renamed", {"funcs_1.c": b"int a;\nint b;\n", "sub/x.h": b"#pragma once\n"})
        self.assertNotEqual(lock_inputs.digest(lf), lock_inputs.digest(renamed))

    @unittest.skipUnless(shutil.which("cmake"), "needs cmake")
    def test_cmake_computes_the_same_digest(self):
        base = self.tree("in", {"b.c": b"int b;\r\n", "a/z.h": b"x\n", "a/y.toml": b"path", "blob.bin": b"a\r\nb"})
        script = self.root / "digest.cmake"
        script.write_text(
            f'include("{(ROOT / "runtime-recomp/cmake/BuildInputs.cmake").as_posix()}")\n'
            f'dkr_input_digest(d "{base.as_posix()}")\nmessage("DIGEST=${{d}}")\n'
        )
        done = subprocess.run(["cmake", "-P", str(script)], capture_output=True, text=True, check=True)
        self.assertIn(f"DIGEST={lock_inputs.digest(base)}", done.stderr)

    def test_the_lock_names_every_prepared_input(self):
        lock = json.loads(lock_inputs.LOCK.read_text())
        self.assertEqual(sorted(lock["inputs"]), sorted(lock_inputs.INPUTS + lock_inputs.POLICIES))
        self.assertEqual(set(lock["pins"]), {"n64recomp", "dkr-decomp"})


class EvidenceTests(unittest.TestCase):
    def test_codemodel_uses_release_configuration(self):
        with tempfile.TemporaryDirectory() as tmp:
            build = Path(tmp)
            reply = build / ".cmake/api/v1/reply"
            reply.mkdir(parents=True)
            model = {
                "paths": {"source": str(build)},
                "configurations": [
                    {"name": "Debug", "targets": [{"jsonFile": "debug.json"}]},
                    {"name": "Release", "targets": [{"jsonFile": "release.json"}]},
                ],
            }
            (reply / "index-probe.json").write_text(json.dumps({"reply": {"codemodel-v2": {"jsonFile": "model.json"}}}))
            (reply / "model.json").write_text(json.dumps(model))
            for config in ("debug", "release"):
                target = {
                    "name": "Game",
                    "sources": [{"path": "game.cpp", "compileGroupIndex": 0}],
                    "compileGroups": [{"language": "CXX", "defines": [{"define": config.upper()}]}],
                }
                (reply / f"{config}.json").write_text(json.dumps(target))
            norm = evidence.Paths(build, build / "prepared")
            expected = {"Game": {"sources": {"$BUILD/game.cpp": ["CXX", "RELEASE"]}}}
            self.assertEqual(evidence.codemodel(build, norm), expected)
            model["configurations"].pop()
            (reply / "model.json").write_text(json.dumps(model))
            with self.assertRaisesRegex(SystemExit, "no Release configuration"):
                evidence.codemodel(build, norm)

    def test_machine_paths_become_placeholders(self):
        norm = evidence.Paths(Path("/work/tree/build/release-linux"), Path("/work/tree/build/prepared"))
        self.assertEqual(norm("/work/tree/build/prepared/owned-v77/x.c"), "$PREPARED/owned-v77/x.c")
        self.assertEqual(norm("/work/tree/build/release-linux/gen.c"), "$BUILD/gen.c")

    def test_compare_finds_source_identity_and_commit_differences(self):
        base = {
            "version": "1", "tag": "Version1", "commit": "c", "identity": {"A": "1"}, "inputs": {"locked": {}},
            "targets": {"T": {"sources": {"$ROOT/a.cpp": ["CXX", "X=1"]}}},
        }  # fmt: skip
        same = json.loads(json.dumps(base))
        self.assertEqual(evidence.compare(base, same, False), [])
        other = json.loads(json.dumps(base))
        other["targets"]["T"]["sources"]["$ROOT/a.cpp"] = ["CXX", "X=2"]
        other["identity"] = {"A": "2"}
        other["commit"] = "d"
        problems = evidence.compare(base, other, False)
        self.assertIn("identity differs", problems)
        self.assertIn("commit differs", problems)
        self.assertIn("T: $ROOT/a.cpp: language or definitions differ", problems)
        self.assertNotIn("commit differs", evidence.compare(base, other, True))


class TagTests(unittest.TestCase):
    def test_the_tag_must_be_version_of_version(self):
        script = ROOT / "scripts/validate_release_metadata.py"
        v = release_common.version()
        ok = subprocess.run([sys.executable, str(script), "--tag", f"Version{v}"], capture_output=True, text=True)
        self.assertEqual(ok.returncode, 0, ok.stderr)
        bad = subprocess.run([sys.executable, str(script), "--tag", f"v{v}"], capture_output=True, text=True)
        self.assertNotEqual(bad.returncode, 0)
        self.assertIn("doesn't match VERSION", bad.stderr)


class LockCoverageTests(unittest.TestCase):
    """Nothing the lock leaves out (provenance JSON/TOML) is a real input."""

    MANIFESTS = ("manifest", "primary_manifest", "rev_a_manifest", "DKR_OWNED_MANIFEST")

    def cmake_sources(self):
        files = sorted((ROOT / "runtime-recomp/cmake").glob("*.cmake")) + [ROOT / "runtime-recomp/CMakeLists.txt"]
        return {path: path.read_text(encoding="utf-8") for path in files}

    def test_every_manifest_field_the_configure_reads_is_locked(self):
        locked = {f.lstrip("#") for fields in lock_inputs.CONFIGURE_FIELDS.values() for f in fields}
        pattern = re.compile(
            r'string\(\s*JSON\s+\w+(?:\s+ERROR_VARIABLE\s+\w+)?\s+(?:GET|LENGTH)\s+"\$\{(\w+)\}"\s+(\$\{\w+\}|\w+)'
        )
        read: set[str] = set()
        for path, text in self.cmake_sources().items():
            for variable, field in pattern.findall(text):
                if variable in self.MANIFESTS:
                    read.add(field)
        # ExperimentalOwnedGame.cmake loops over a field list.
        loop = re.search(
            r"foreach\(\s*field\s+([\w\s]+?)\)",
            self.cmake_sources()[ROOT / "runtime-recomp/cmake/ExperimentalOwnedGame.cmake"],
        )
        self.assertIsNotNone(loop)
        read |= set(loop.group(1).split())
        read.discard("${field}")
        self.assertTrue(read)
        self.assertEqual(read - locked, set())

    def test_no_provenance_file_is_configured_into_the_build(self):
        offenders = [
            f"{path.name}: {line.strip()}"
            for path, text in self.cmake_sources().items()
            for line in text.splitlines()
            if "configure_file(" in line and re.search(r"\.(json|toml)\b", line)
        ]
        self.assertEqual(offenders, [])

    @unittest.skipUnless(any((ROOT / "build").glob("release-*/.cmake/api/v1/reply")), "needs a release build")
    def test_a_release_build_reads_no_unlocked_provenance(self):
        build = sorted((ROOT / "build").glob("release-*/.cmake/api/v1/reply"))[0].parents[3]
        cache = (build / "CMakeCache.txt").read_text(errors="replace")
        prepared = Path(re.search(r"^DKR_PREPARED_DIR:PATH=(.*)$", cache, re.M).group(1))
        excluded = lambda p: Path(p).suffix in lock_inputs.PROVENANCE and Path(p).is_relative_to(prepared)  # noqa: E731
        reply = build / ".cmake/api/v1/reply"
        index = json.loads(sorted(reply.glob("index-*.json"))[-1].read_text())
        model = json.loads((reply / index["reply"]["codemodel-v2"]["jsonFile"]).read_text())
        compiled = [
            source["path"]
            for entry in model["configurations"][0]["targets"]
            for source in json.loads((reply / entry["jsonFile"]).read_text()).get("sources", [])
        ]
        self.assertEqual([p for p in compiled if excluded(p)], [])
        if shutil.which("ninja") and (build / "build.ninja").is_file():
            deps = subprocess.run(["ninja", "-C", str(build), "-t", "deps"], capture_output=True, text=True).stdout
            self.assertEqual([line.strip() for line in deps.splitlines() if excluded(line.strip())], [])
        files = index["reply"].get("cmakeFiles-v1")
        if files:
            inputs = json.loads((reply / files["jsonFile"]).read_text())["inputs"]
            read = {Path(i["path"]).name for i in inputs if excluded(i["path"])}
            # The configure reads these: the policies are locked, the manifests'
            # fields are (the test above), and prepared.json is only tested
            # for existence (PreparedInputs.cmake).
            self.assertLessEqual(read, {"manifest.json", "v77.toml", "v80.toml", "prepared.json"})


if __name__ == "__main__":
    unittest.main()
