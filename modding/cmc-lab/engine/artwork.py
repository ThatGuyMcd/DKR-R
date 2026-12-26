"""Offline asset authoring through the pinned SDK. Web clients submit bytes only."""

import base64
import hashlib
import json
import math
from pathlib import Path
import re
import runpy
import tempfile

from .compiler import SDK
from .service import ROOT, verify_kit

PREVIEW = ROOT / "fallback" / "preview"


def catalogue():
    data = json.loads((SDK / "schema/visual-targets.json").read_bytes())
    return {
        key: value["kind"] for key, value in data.items() if not re.match(r"^ASSET_SPRITE_(HUD|MENU|MINIMAP)_", key)
    }


def compose(request, *, browser=False):
    verify_kit("2.2")
    sdk = runpy.run_path(str(SDK / "visual_assets.py"))
    if request.get("preset") == "sculpted":
        pack = (PREVIEW / "Billboard-Sculpted.dkrassets").read_bytes()
    else:
        entries = request["rules"]
        if not isinstance(entries, list) or not 1 <= len(entries) <= 128:
            raise ValueError("Choose 1 to 128 replacements")
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            rules = []
            remaining = 128 << 20
            for i, entry in enumerate(entries):
                row = {"source": entry["source"], "course": entry.get("course", -1)}
                if entry.get("position"):
                    row["position"] = entry["position"]
                texture = entry["kind"] == "png"
                if not texture and entry["kind"] != "glb":
                    raise ValueError("Use a PNG repaint or a rigid GLB model")
                files = entry["files"]
                if not isinstance(files, list) or not 1 <= len(files) <= (1 if texture else 3):
                    raise ValueError("Select one texture or up to three model detail levels")
                names = []
                for j, item in enumerate(files):
                    if browser:
                        if not isinstance(item, str):
                            raise ValueError("Upload artwork data")
                        data = base64.b64decode(item, validate=True)
                    else:
                        f = Path(item)
                        if not f.is_file() or f.suffix.lower() != "." + entry["kind"] or f.stat().st_size > remaining:
                            raise ValueError("Missing or oversized artwork: " + f.name)
                        data = f.read_bytes()
                    remaining -= len(data)
                    if remaining < 0:
                        raise ValueError("Source files exceed 128 MiB")
                    name = f"art-{i}-{j}." + entry["kind"]
                    (root / name).write_bytes(data)
                    names.append(name)
                if texture:
                    slot = entry.get("slot", 0)
                    if type(slot) is not int or not 0 <= slot < 128:
                        raise ValueError("Choose a texture slot from 0 to 127")
                    row.update(slot=slot, texture=names[0])
                else:
                    pivot = entry.get("pivot", [0, 0, 0])
                    scale = entry.get("scale", 1)
                    if (
                        len(pivot) != 3
                        or not all(type(x) in (int, float) and math.isfinite(x) for x in [*pivot, scale])
                        or scale <= 0
                    ):
                        raise ValueError("Use three finite pivot coordinates and a positive scale")
                    row.update(mesh=names, pivot=pivot, scale=scale)
                rules.append(row)
            path = root / "art.json"
            path.write_text(
                json.dumps(dict(schema=1, id=request["id"], version="1.0.0", rules=rules), allow_nan=False),
                encoding="utf8",
            )
            pack = sdk["package"](path)
    report = sdk["inspect"](pack)
    report.update(bytes=len(pack), sha256=hashlib.sha256(pack).hexdigest())
    return report, pack


def export(request, output=None):
    report, pack = compose(request)
    if output:
        dest = Path(output)
        if dest.suffix.lower() != ".dkrassets":
            raise ValueError("Choose a .dkrassets filename")
        with dest.open("xb") as f:
            f.write(pack)
    return report
