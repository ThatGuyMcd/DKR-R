"""Isolated, one-shot adapter for the desktop CMC Lab editor."""

import json
import os
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parent


def local(base, name):
    path = base / name
    if path.is_symlink() or path.resolve() != path:
        raise ValueError("Choose an ordinary local project and job directory")
    return path


def visual_export(draft, project, work):
    from engine import artwork, service

    if draft["sdk"] != "2.2" or draft.get("mode") == "source":
        raise ValueError("Choose a graph project targeting SDK 2.2")
    request = local(work, "visual.json")
    if not request.is_file() or request.stat().st_size > 4096:
        raise ValueError("Choose a file and a visual target")
    rule = service.read_json(request)
    path = rule["path"]
    asset = service.asset(project.parent, path)
    declared = next((item for item in draft.get("resources", []) if item["path"] == path), None)
    if (
        not declared
        or not asset.is_file()
        or asset.stat().st_size > 32 << 20
        or service.sha(asset) != declared["sha256"]
    ):
        raise ValueError("Include the original artwork in Files and save the project first")
    kind = asset.suffix.lower()[1:]
    source = rule["source"]
    target = artwork.catalogue().get(source)
    sprite = target == "sprite" and source.startswith("ASSET_SPRITE_OBJECTS_")
    if not (target == "model" or (sprite and kind == "glb")) or kind not in ("png", "glb"):
        raise ValueError("Choose a model for a PNG, or a model or object sprite for a rigid GLB")
    entry = {"source": source, "files": [str(asset)], "kind": kind, "course": rule.get("course", -1)}
    if "position" in rule:
        entry["position"] = rule["position"]
    if kind == "png":
        entry["slot"] = rule["slot"]
    else:
        entry["scale"] = rule["scale"]
    report = artwork.export({"id": draft["metadata"]["id"], "rules": [entry]}, work / "visual.dkrassets")
    return {"status": "visual", "file": "visual.dkrassets", "sha256": report["sha256"], "bytes": report["bytes"]}


def dispatch(action, root, key, work):
    if action not in {"check", "source", "build", "visual"}:
        raise ValueError("Unknown creator action")
    if not re.fullmatch(r"[A-Za-z0-9_-]{1,64}", key):
        raise ValueError("Invalid project or job name")
    folder = local(local(root, "projects"), "project-" + key)
    project = local(folder, key + ".cmclab")
    if not project.is_file() or project.stat().st_size > 8 * 1024 * 1024:
        raise ValueError("Choose a saved draft up to 8 MiB")

    # Import the installed engine under -I. No project module is ever imported.
    from engine import service

    draft = service.read_json(project)
    service.project_sdk(draft)
    service.verify_kit(draft["sdk"])
    if action == "visual":
        return visual_export(draft, project, work)
    issues = service.validate(draft)
    invalid = any(item["severity"] == "error" for item in issues)
    if not invalid:
        for item in draft.get("resources", []):
            asset = service.asset(project.parent, item["path"])
            if not asset.is_file() or asset.stat().st_size > 32 * 1024 * 1024:
                raise ValueError("Missing or oversized project resource " + item["path"])
            if item.get("sha256") and service.sha(asset) != item["sha256"]:
                raise ValueError("Changed project resource " + item["path"])
    result = {"issues": issues[:80], "total": len(issues), "status": "checked"}
    if invalid:
        return dict(result, status="invalid")
    if action == "check":
        return result
    if action == "source":
        service.export_source(draft, project, work / "source.zip")
        return dict(result, status="exported", file="source.zip")

    if not service.BUNDLE.is_file():
        raise ValueError("Install the matching creator tools to build packages.")
    status = service.doctor()
    if status["source"] != "bundled" or not status["ready"]:
        raise ValueError("Creator tools unavailable. " + " / ".join(status["errors"]))
    receipt = service.build(draft, project, work, cancel=work / "cancel")
    if receipt["status"] != "inspected":
        raise ValueError(receipt.get("error") or "Build failed. See the job log.")
    package = service.export_package(Path(receipt["path"]) / "receipt.json", work / (key + ".nrm"))
    return dict(result, status="inspected", file=key + ".nrm", sha256=package["sha256"])


def main():
    try:
        if len(sys.argv) != 5 or not sys.flags.isolated:
            raise ValueError("Use the launcher's isolated creator command")
        sys.path.insert(0, str(ROOT))
        os.environ["CMC_LAB_CONFIG"] = str(ROOT / "tools" / "toolchain.json")
        action, profile, key, job = sys.argv[1:]
        home = Path(profile)
        if not home.is_absolute() or not re.fullmatch(r"[a-f0-9]{32}", job):
            raise ValueError("Invalid job location")
        root = local(home.resolve(strict=True), "cmc-lab")
        directory = local(local(root, "jobs"), job)
        expected = {"visual.json"} if action == "visual" else set()
        if action == "visual":
            # The native atomic writer leaves its empty lock beside the request.
            lock = local(directory, "visual.json.lock")
            if lock.is_file() and lock.stat().st_size == 0:
                expected.add(lock.name)
        if not directory.is_dir() or {entry.name for entry in directory.iterdir()} != expected:
            raise ValueError("Use a fresh job directory")
        if sys.platform.startswith("linux"):
            import resource

            # Inherit limits in the isolated SDK session, including its compiler.
            for kind, cap in ((resource.RLIMIT_AS, 2 * 1024**3), (resource.RLIMIT_CPU, 240)):
                _, hard = resource.getrlimit(kind)
                bound = cap if hard == resource.RLIM_INFINITY else min(cap, hard)
                resource.setrlimit(kind, (bound, bound))
        try:
            result = dispatch(action, root, key, directory)
        except Exception as exc:
            result = {"status": "failed", "error": str(exc)[:2048]}
        encoded = json.dumps(result, ensure_ascii=True, allow_nan=False)
        with (directory / "result.json").open("x", encoding="ascii") as stream:
            stream.write(encoded)
    except Exception as exc:
        result = {"status": "failed", "error": str(exc)[:2048]}
    if sys.stdout is not None:
        print(json.dumps(result, ensure_ascii=True, allow_nan=False))
    return 1 if result["status"] == "failed" else 0


if __name__ == "__main__":
    sys.exit(main())
