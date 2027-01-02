"""CMC Lab package inputs and kit integrity rules, independent of platform packaging."""

import json
from pathlib import Path
import re
import shutil
from typing import cast

from release_common import ROOT, sha

LAB_ROOT = ROOT / "modding/cmc-lab"
LAB_KITS = {"2.1": "sdk-files.json", "2.2": "sdk-2.2-files.json"}


def lab_inventory(version: str) -> dict[str, object]:
    return json.loads((LAB_ROOT / "registry" / LAB_KITS[version]).read_text(encoding="utf-8"))


def resource(source: Path, dest: Path, name: str, digest: str | None = None) -> Path:
    if not re.fullmatch(r"[A-Za-z0-9_./+-]+", name) or any(p in ("", ".", "..") for p in name.split("/")):
        raise ValueError("Invalid CMC Lab resource path")
    path = source / name
    if path.resolve(strict=True) != source.resolve(strict=True) / name or not path.is_file():
        raise ValueError("Unexpected CMC Lab input link or directory: " + name)
    target = dest / name
    if target.exists() or target.is_symlink():
        raise ValueError("Duplicate CMC Lab resource: " + name)
    target.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(path, target)
    if digest is not None and sha(target) != digest:
        raise ValueError("CMC Lab integrity failure: " + name)
    return target


def install_tools(root: Path, expected: str, lab: Path, windows: bool) -> list[Path]:
    """Accept only a separately reviewed tool manifest and its enumerated files."""
    if (lab / "tools").exists() or (lab / "tools").is_symlink():
        raise ValueError("Expected an empty CMC Lab tool destination")
    manifest = resource(root, lab, "tools/toolchain.json", expected)
    data = json.loads(manifest.read_text(encoding="utf-8"))
    suffix = ".exe" if windows else ""
    python = "tools/python/python.exe" if windows else "tools/python/bin/python3.12"
    executables = {
        "clang": "tools/llvm/bin/clang" + suffix,
        "lld": "tools/llvm/bin/ld.lld" + suffix,
        "modtool": "tools/recomp/RecompModTool" + suffix,
    }
    raw_support = data.get("support")
    if data.get("schema") != 1 or not isinstance(raw_support, dict) or set(data.get("tools", {})) != set(executables):
        raise ValueError("Incomplete CMC Lab tool inventory")
    support = cast(dict[str, object], raw_support)
    required = {python, "tools/llvm/bin/llvm-nm" + suffix, "tools/llvm/bin/llvm-symbolizer" + suffix}
    if windows:
        required.update({"tools/python/python312._pth", "tools/python/python312.zip"})
    if not required.issubset(support) or not any(name.startswith("tools/licenses/") for name in support):
        raise ValueError("Missing CMC Lab runtime dependencies or notices")
    files = dict(support)
    for tool, path in executables.items():
        entry = data["tools"][tool]
        if entry["path"] != path or path in files:
            raise ValueError("Invalid CMC Lab tool location")
        files[path] = entry["sha256"]
    for name, digest in files.items():
        if not name.startswith(("tools/python/", "tools/llvm/", "tools/recomp/", "tools/licenses/")):
            raise ValueError("Unexpected CMC Lab distribution file")
        if not isinstance(digest, str) or not re.fullmatch("[a-f0-9]{64}", digest):
            raise ValueError("Invalid CMC Lab tool digest")
        resource(root, lab, name, digest)
    return [lab / name for name in (python, *executables.values())]


def cmc_lab(assets: Path) -> None:
    """Package the editor's installed resources, never a developer's project or toolchain."""
    target = assets / "cmc-lab"
    if assets.is_symlink() or target.exists() or target.is_symlink():
        raise ValueError("Expected a fresh CMC Lab resource directory")

    resource(LAB_ROOT, target, "launcher.py")
    for module in ("__init__", "artwork", "catalog", "compiler", "contracts", "model", "service"):
        resource(LAB_ROOT, target, f"engine/{module}.py")
    for registry in ("nodes.json", "starting-layout.json", *LAB_KITS.values()):
        resource(LAB_ROOT, target, "registry/" + registry)
    for template in ("analogue-driving", "blank", "hud-text", "race-practice", "racer-tuning", "starting-bananas"):
        resource(LAB_ROOT, target, f"templates/{template}.cmclab")
    for kit in LAB_KITS:
        for name, digest in lab_inventory(kit).items():
            if not isinstance(digest, str) or not re.fullmatch("[a-f0-9]{64}", digest):
                raise ValueError("Invalid CMC Lab SDK digest")
            resource(LAB_ROOT, target, f"sdk/DKR-R-Modding-SDK-{kit}/{name}", digest)


def sdk_manual(name: str, path: Path) -> bool:
    # Each kit's own manual is required by verify_kit. No general HTML exemption.
    for kit in LAB_KITS:
        manual = f"assets/cmc-lab/sdk/DKR-R-Modding-SDK-{kit}/MODDERS-GUIDE.html"
        if name in (manual, "usr/bin/" + manual):
            return sha(path) == lab_inventory(kit)["MODDERS-GUIDE.html"]
    return False
