"""Release acceptance: real MIPS builds, target syntax and package export."""

import os
from pathlib import Path
import subprocess
import sys

root = Path(sys.argv[1]).resolve()
evidence = Path(sys.argv[2]).resolve()
source = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(root), str(source / "tests")]
# Load the selected editor tree, including staged release builds.
from engine.catalog import N  # noqa: E402
from engine.compiler import SDK, generate  # noqa: E402
from engine.model import new_project, save, templates  # noqa: E402
from engine.service import build, doctor, export_package, sha  # noqa: E402
from test_engine import sample  # noqa: E402

evidence.mkdir(parents=True, exist_ok=True)
status = doctor()
save(evidence / "toolchain.json", status)
if not status["ready"] or status["source"] != "bundled":
    raise SystemExit("Bundled toolchain failed verification: " + str(status["errors"]))
conf = status["tools"]
# Explicitly use tools from the release, even on a development runner with other compilers.
env = os.environ.copy()
env["PATH"] = str(Path(conf["clang"]["path"]).parent) + os.pathsep + env.get("PATH", "")
exe = ".exe" if os.name == "nt" else ""
helpers = [(name, str(root / "tools/llvm/bin" / (name + exe))) for name in ("llvm-nm", "llvm-symbolizer")]
for name, path in [(k, v["path"]) for k, v in conf.items() if k != "modtool"] + helpers:
    proc = subprocess.run([path, "--version"], capture_output=True, text=True, check=True, env=env)
    (evidence / (name + "-version.txt")).write_text(proc.stdout + proc.stderr, encoding="utf-8")
syntax = evidence / "syntax"
syntax.mkdir(exist_ok=True)
for i, t in enumerate(N):
    src = syntax / (t + ".c")
    src.write_text(generate(sample(t))["main.c"], encoding="utf-8")
    cmd = [
        conf["clang"]["path"],
        "--target=mips-unknown-none",
        "-march=mips2",
        "-mabi=32",
        "-mno-abicalls",
        "-fno-pic",
        "-G0",
        "-mfp32",
        "-mno-odd-spreg",
        "-ffreestanding",
        "-fno-builtin",
        "-fno-stack-protector",
        "-ffp-contract=off",
        "-Wall",
        "-Wextra",
        "-Werror",
        "-fsyntax-only",
        "-I" + str(SDK / "include"),
        str(src),
    ]
    result = subprocess.run(cmd, capture_output=True, text=True, env=env)
    if result.returncode:
        (syntax / (t + ".log")).write_text(result.stdout + result.stderr, encoding="utf-8")
        raise SystemExit("MIPS syntax failed: " + t)
print(f"PASS: {len(N)} curated nodes, real Clang MIPS syntax", flush=True)
results = []
for t in templates():
    print("Building " + t["id"], flush=True)
    p = new_project(t["id"])
    folder = evidence / "templates" / t["id"].replace(":", "-")
    folder.mkdir(parents=True, exist_ok=True)
    f = folder / "project.cmclab"
    save(f, p)
    # Source mapping exercises both bundled LLVM inspection helpers.
    r = build(p, f, folder / "runs", source_map=t["id"] == "starting-bananas")
    results.append(
        {
            "id": t["id"],
            "status": r["status"],
            "packageHash": r.get("package", {}).get("sha256"),
            "receipt": str(Path(r["path"]) / "receipt.json"),
        }
    )
    save(evidence / "template-results.json", results)
    if r["status"] != "inspected":
        raise SystemExit(t["id"] + ": " + r.get("error", "") + "\n" + r.get("log", ""))
    dest = folder / (Path(r["package"]["path"]).name)
    export_package(Path(r["path"]) / "receipt.json", dest)
    assert sha(dest) == r["package"]["sha256"]
save(
    evidence / "acceptance.json",
    {
        "status": "passed",
        "templates": len(results),
        "mipsNodeSyntax": len(N),
        "runtime": "not tested; DKR-R and lawful game data required for gameplay validation",
    },
)
print("PASS: all templates compiled, linked, packaged, inspected and exported.")
