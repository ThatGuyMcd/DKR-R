"""Record the actual portable tools and support assets, not system candidates."""

import hashlib
import json
from pathlib import Path
import sys

root = Path(sys.argv[1]).resolve()


def sha(path):
    h = hashlib.sha256()
    with path.open("rb") as f:
        for block in iter(lambda: f.read(1024 * 1024), b""):
            h.update(block)
    return h.hexdigest()


paths = {
    "clang": "tools/llvm/bin/clang.exe",
    "lld": "tools/llvm/bin/ld.lld.exe",
    "modtool": "tools/recomp/RecompModTool.exe",
}
tools = {k: {"path": v, "sha256": sha(root / v)} for k, v in paths.items()}
support = {}
for x in sorted((root / "tools").rglob("*")):
    rel = x.relative_to(root).as_posix()
    if x.is_file() and rel not in paths.values() and x.name != "toolchain.json" and "__pycache__" not in x.parts:
        support[rel] = sha(x)
for must in ("tools/python/python.exe", "tools/llvm/bin/llvm-nm.exe", "tools/llvm/bin/llvm-symbolizer.exe"):
    assert must in support, must
data = {
    "schema": 1,
    "python": "3.12.10",
    "llvm": "18.1.8",
    "recompCommit": "81213c1831fab2521a6a5459c67b63437d67e253",
    "tools": tools,
    "support": support,
}
(root / "tools/toolchain.json").write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8")
print("Pinned", len(tools), "tools and", len(support), "support files")
