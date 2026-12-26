import json
import math
import os
from pathlib import Path
import re
import tempfile
import uuid

from .catalog import N

ID = re.compile(r"[a-z0-9_-]{1,96}\Z")
UID = re.compile(r"[a-zA-Z0-9_-]{1,64}\Z")


def uid():
    return uuid.uuid4().hex


def dump(obj):
    return json.dumps(obj, ensure_ascii=True, indent=2, allow_nan=False) + "\n"


class Project(dict):
    # Never accept an asset root from untrusted JSON.
    origin = None


def read_json(path):
    def unique(pairs):
        result = {}
        for k, v in pairs:
            if k in result:
                raise ValueError("Duplicate JSON key: " + k)
            result[k] = v
        return result

    if Path(path).stat().st_size > 8 * 1024 * 1024:
        raise ValueError("Project exceeds 8 MiB")
    value = json.loads(
        Path(path).read_text(encoding="utf-8-sig"),
        object_pairs_hook=unique,
        parse_constant=lambda v: (_ for _ in ()).throw(ValueError("Non-finite JSON")),
    )
    if isinstance(value, dict) and value.get("format") == "cmclab":
        value = Project(value)
        value.origin = Path(path).absolute()
    return value


def asset(base, relative):
    if not isinstance(relative, str) or not re.fullmatch(r"assets/[A-Za-z0-9_.-]{1,100}", relative) or ".." in relative:
        raise ValueError("Unsafe project asset path")
    target = base / relative
    if target.is_symlink() or target.parent.is_symlink() or not target.resolve().is_relative_to(base.resolve()):
        raise ValueError("Asset escapes project folder")
    return target


def save(path, p):
    import hashlib

    path = Path(path).absolute()
    origin = getattr(p, "origin", None)
    created = []
    try:
        if origin and origin.parent.resolve() != path.parent.resolve():
            remaining = 32 * 1024**2
            for resource in p.get("resources", []):
                old = asset(origin.parent, resource["path"])
                new = asset(path.parent, resource["path"])
                if not old.is_file() or old.stat().st_size > remaining:
                    raise ValueError("Missing or oversized asset " + old.name)
                data = old.read_bytes()
                remaining -= len(data)
                digest = hashlib.sha256(data).hexdigest()
                if remaining < 0 or (resource.get("sha256") and resource["sha256"] != digest):
                    raise ValueError("Changed or oversized asset " + old.name)
                if new == path:
                    raise ValueError("Destination is a project asset")
                new.parent.mkdir(exist_ok=True, parents=True)
                if not new.exists():
                    with new.open("xb") as handle:
                        created.append(new)
                        handle.write(data)
                        handle.flush()
                        os.fsync(handle.fileno())
                if not new.is_file() or new.stat().st_size != len(data) or new.read_bytes() != data:
                    raise ValueError("Destination asset differs " + new.name)
        if isinstance(p, Project) and path.exists():
            if path.is_symlink():
                raise ValueError("Cannot replace linked project")
            backup = path.with_suffix(path.suffix + ".bak")
            if backup.is_symlink():
                raise ValueError("Cannot replace linked backup")
            _atomic(backup, path.read_bytes())
        _atomic(path, dump(p).encode("utf-8"))
    except Exception:
        for file in reversed(created):
            file.unlink(missing_ok=True)
        raise
    if isinstance(p, Project):
        p.origin = path


def _atomic(path, data):
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    fd, tmp = tempfile.mkstemp(prefix=".cmc-", dir=path.parent)
    try:
        with os.fdopen(fd, "wb") as f:
            f.write(data)
            f.flush()
            os.fsync(f.fileno())
        os.replace(tmp, path)
    finally:
        if os.path.exists(tmp):
            os.unlink(tmp)


def blank(name="Untitled Mod", mid=None):
    ident = mid or re.sub("[^a-z0-9_-]+", "_", name.lower()).strip("_")[:96] or "untitled_mod"
    return Project(
        {
            "format": "cmclab",
            "formatVersion": 1,
            "sdk": "2.2",
            "projectId": uid(),
            "metadata": {
                "id": ident,
                "name": name,
                "version": "1.0.0",
                "authors": ["Your name"],
                "description": "",
                "minimumVersion": "1.0.14",
            },
            "target": {
                "api": 2,
                "domain": "simulation",
                "revisions": ["us.v77", "us.v80"],
                "online": "offline-only",
                "development": False,
                "profile": "standard",
            },
            "settings": [],
            "variables": [],
            "graphs": [{"id": "main", "name": "Main Graph", "nodes": [], "edges": []}],
            "resources": [],
            "dependencies": [],
            "tools": {"schema": 2, "title": "Custom Tools", "pages": []},
            "editor": {"activeGraphId": "main", "pan": [0, 0], "zoom": 1},
        }
    )


def make_node(type, x=40, y=40, params=None, literals=None, id=None):
    spec = N[type]
    return {
        "id": id or uid(),
        "type": type,
        "version": 1,
        "x": x,
        "y": y,
        "params": {**{k: v["default"] for k, v in spec["params"].items()}, **(params or {})},
        "literals": literals or {},
    }


def edge(src, port, dst, pin):
    return {"from": src, "out": port, "to": dst, "in": pin}


def num_setting(id, name, default, lo, hi, live=False):
    return {"id": id, "name": name, "kind": "number", "min": lo, "max": hi, "default": default, "live": live}


def finite(v):
    return type(v) in (float, int) and math.isfinite(v)


def safe_id(v):
    return isinstance(v, str) and bool(ID.fullmatch(v))


def templates():
    return [
        {"id": "blank", "name": "Blank Project", "description": "Build from a new event graph.", "mode": "graph"},
        {
            "id": "starting-bananas",
            "name": "Starting Bananas",
            "description": "Race-only roster setup; human, CPU or everyone.",
            "mode": "graph",
        },
        {
            "id": "racer-tuning",
            "name": "Racer Tuning",
            "description": "Adjust native weight, handling, acceleration and speed cap.",
            "mode": "graph",
        },
        {
            "id": "analogue-driving",
            "name": "Analogue Driving",
            "description": "Apply recorded analogue effort caps.",
            "mode": "graph",
        },
        {
            "id": "race-practice",
            "name": "Race Practice Tools",
            "description": "Pause, resume and single step with an isolated development UI.",
            "mode": "graph",
        },
        {
            "id": "hud-text",
            "name": "HUD Text",
            "description": "Draw a short text label in an eligible HUD callback.",
            "mode": "graph",
        },
        {
            "id": "sdk:billboard-plus-plus",
            "name": "Billboard++",
            "description": "Offline Modern graphics with 47 sprite profiles. Pair with a sculpted art pack.",
            "mode": "source",
        },
        *[
            {
                "id": "sdk:" + i,
                "name": n,
                "description": "Original SDK example; opens as source-first, not an editable visual graph.",
                "mode": "source",
            }
            for i, n in [
                ("core-boot", "SDK Core Boot"),
                ("guide-starting-bananas", "SDK Starting Bananas"),
                ("ai-boss-difficulty", "SDK AI & Boss Pace"),
                ("live-ai-difficulty", "SDK Live AI Pace"),
                ("analogue-driving", "SDK Analogue Driving"),
                ("custom-trophy-races", "SDK Custom Trophy Cup"),
                ("custom-soundtracks", "SDK Soundtrack Configuration"),
                ("dev-menu", "SDK Development Menu"),
            ]
        ],
    ]


def new_project(template, name=None):
    if template.startswith("sdk:"):
        p = blank(name or next(t["name"] for t in templates() if t["id"] == template))
        p["mode"] = "source"
        p["example"] = template[4:]
        return p
    t = next((t for t in templates() if t["id"] == template), None)
    if not t:
        raise ValueError("Unknown template")
    p = blank(name or t["name"])
    g = p["graphs"][0]

    def add(t, id, x, y, params=None, literals=None):
        g["nodes"].append(make_node(t, x, y, params, literals, id))
        return id

    def wire(a, b, c, d):
        g["edges"].append(edge(a, b, c, d))

    if template == "blank":
        add("boot", "event", 60, 80)
    elif template == "starting-bananas":
        p["settings"] = [num_setting("bananas", "Starting bananas", 10, 0, 10)]
        add("race_setup", "event", 35, 80)
        add("branch", "guard", 280, 80)
        add("race_scene", "race", 35, 220)
        add("racers", "racers", 510, 80, {"filter": "Human players"})
        add("setting", "value", 280, 320, {"setting": "bananas"})
        add("set_bananas", "set", 760, 80)
        layout = read_json(Path(__file__).resolve().parents[1] / "registry" / "starting-layout.json")
        for node in g["nodes"]:
            point = layout[node["id"]]
            node.update(x=point["x"], y=point["y"])
        for e in [
            ("event", "next", "guard", "in"),
            ("race", "value", "guard", "condition"),
            ("guard", "true", "racers", "in"),
            ("racers", "body", "set", "in"),
            ("racers", "racer", "set", "racer"),
            ("value", "value", "set", "amount"),
        ]:
            wire(*e)
    elif template == "racer-tuning":
        p["settings"] = [
            num_setting("weight", "Weight", 1, 0.1, 4),
            num_setting("handling", "Handling", 1, 0.1, 4),
            num_setting("acceleration", "Acceleration", 1, 0.1, 4),
            num_setting("cap", "Speed cap", 0, 0, 100),
        ]
        add("frame", "event", 25, 70)
        add("branch", "guard", 240, 70)
        add("race_scene", "race", 25, 210)
        add("entities", "each", 450, 70)
        add("tune", "tune", 690, 70)
        wire("event", "next", "guard", "in")
        wire("race", "value", "guard", "condition")
        wire("guard", "true", "each", "in")
        wire("each", "body", "tune", "in")
        wire("each", "handle", "tune", "handle")
        for i, k in enumerate(["weight", "handling", "acceleration", "cap"]):
            add("setting", k, 210 + i % 2 * 225, 280 + i // 2 * 160, {"setting": k})
            wire(k, "value", "tune", k)
    elif template == "analogue-driving":
        add("frame", "event", 60, 80)
        add("analogue", "apply", 340, 80)
        wire("event", "next", "apply", "in")
    elif template == "hud-text":
        # The upper left is reserved for the position counter during races.
        add("hud", "event", 60, 80)
        add("hud_text", "draw", 360, 80, literals={"text": "CMC Lab", "x": 20, "y": 194})
        wire("event", "next", "draw", "in")
    elif template == "race-practice":
        p["target"]["development"] = True
        p["tools"] = {
            "schema": 2,
            "title": "Race Practice Tools",
            "pages": [
                {
                    "id": "practice",
                    "label": "Race controls",
                    "fields": [
                        {"id": "pause", "type": "button", "label": "Pause", "action": 1},
                        {"id": "resume", "type": "button", "label": "Resume", "action": 2},
                        {"id": "step", "type": "button", "label": "Single step", "action": 3},
                    ],
                }
            ],
        }
        add("tool", "event", 30, 80)
        add("tool_action", "action", 30, 230)
        last = "event"
        port = "next"
        for i, n in enumerate(["pause", "resume", "step"], 1):
            add("equal", "eq" + str(i), 280, 220 + (i - 1) * 150, literals={"b": i})
            add("branch", "if" + str(i), 510, 80 + (i - 1) * 150)
            add(n, n, 760, 80 + (i - 1) * 150)
            wire("action", "value", "eq" + str(i), "a")
            wire("eq" + str(i), "value", "if" + str(i), "condition")
            wire(last, port, "if" + str(i), "in")
            wire("if" + str(i), "true", n, "in")
            last = "if" + str(i)
            port = "false"
    return p
