"""Curated node catalogue. User project files cannot supply executable templates."""

N = {}


def node(
    id,
    name,
    category,
    kind,
    ins=(),
    outs=(),
    params=None,
    requires=None,
    phases=None,
    domain="simulation",
    dev=False,
    help="",
    systems=(),
):
    N[id] = dict(
        id=id,
        name=name,
        category=category,
        kind=kind,
        inputs=dict(ins),
        outputs=dict(outs),
        params=params or {},
        requires=requires or {},
        phases=phases or [],
        domain=domain,
        development=dev,
        help=help,
        systems=list(systems),
    )


def s(default, kind="text", **kw):
    return dict(default=default, type=kind, **kw)


def event(i, n, phase, cb, req=None, dev=False):
    node(
        i,
        n,
        "Events",
        "event",
        outs=[("next", "exec")],
        params={},
        requires=req or {},
        phases=[phase],
        dev=dev,
        help="SDK callback: " + cb,
    )


event("boot", "On Boot", "boot", "on_boot")
event("frame", "On Frame", "tick", "on_frame", {"game-events": 1})
event("frame_end", "After Frame", "tick", "on_frame_end", {"game-events": 1})
event("race_setup", "After Roster Setup", "roster", "after_track_setup_racers", {"game": 1})
event("hud", "After HUD Element Draw", "draw", "after_hud_element_render", {"game": 1, "hud": 1})
event("tool", "On Tool Action", "tool", "on_tool", {"tools-ui2": 2}, True)


def val(id, name, category, ins=(), out="number", params=None, req=None, phases=None, help=""):
    node(id, name, category, "value", ins, [("value", out)], params, req, phases, help=help)


def act(id, name, cat, ins=(), params=None, req=None, phases=None, dev=False, help="", systems=()):
    node(
        id,
        name,
        cat,
        "action",
        [("in", "exec"), *ins],
        [("next", "exec"), ("error", "exec")],
        params,
        req,
        phases,
        dev=dev,
        help=help,
        systems=systems,
    )


def flow(id, name, ins, outs, params=None, req=None, phases=None, help=""):
    node(id, name, "Flow & Logic", "flow", [("in", "exec"), *ins], outs, params, req, phases, help=help)


val("number", "Number", "Settings & Values", params={"number": s(0, "number", min=-1000000, max=1000000)})
val("boolean", "Boolean", "Settings & Values", out="bool", params={"value": s(True, "bool")})
val("text", "Text", "Settings & Values", out="text", params={"text": s("Hello DKR-R", "text", maxLength=160)})
val(
    "setting",
    "Get numeric / enum setting",
    "Settings & Values",
    params={"setting": s("value", "setting")},
    req={"settings": 1},
    help="Reads the frozen launch option or its opted-in live override.",
)
val("variable", "Get variable", "Variables", params={"id": s("variable", "variable")})
for i, name in [
    ("add", "Add"),
    ("sub", "Subtract"),
    ("mul", "Multiply"),
    ("div", "Divide (zero-safe)"),
    ("min", "Minimum"),
    ("max", "Maximum"),
]:
    val(i, name, "Math", [("a", "number"), ("b", "number")])
for i, name in [("greater", "Greater than"), ("less", "Less than"), ("equal", "Equal")]:
    val(i, name, "Math", [("a", "number"), ("b", "number")], out="bool")
for i, name in [("and", "AND"), ("or", "OR")]:
    val(i, name, "Flow & Logic", [("a", "bool"), ("b", "bool")], out="bool")
val("not", "NOT", "Flow & Logic", [("a", "bool")], out="bool")
val(
    "race_scene",
    "Is Ordinary Race Scene?",
    "Racing",
    out="bool",
    req={"game": 1},
    phases=["roster", "tick"],
    help="Reviewed gGameMode / level-header guard from the SDK AI pace example; excludes demos and time trial.",
)
val("racer_count", "Current Racer Count", "Racers & AI", req={"racers": 1}, phases=["roster", "tick"])
flow("branch", "Branch", [("condition", "bool")], [("true", "exec"), ("false", "exec")])
flow(
    "repeat",
    "Repeat (bounded)",
    [],
    [("body", "exec"), ("next", "exec"), ("index", "number")],
    {"count": s(3, "int", min=1, max=16)},
)
flow(
    "racers",
    "For Each Racer",
    [],
    [("body", "exec"), ("next", "exec"), ("racer", "racer")],
    {
        "filter": s("Everyone", "enum", choices=["Everyone", "Human players", "CPU racers"]),
        "limit": s(8, "int", min=1, max=8),
    },
    {"racers": 1, "game": 1},
    ["roster", "tick"],
    "Native roster; handles are local to the body. Finished racers skipped.",
)
flow(
    "entities",
    "For Each Entity",
    [],
    [("body", "exec"), ("next", "exec"), ("handle", "handle")],
    {"filter": s("Racers", "enum", choices=["Racers", "All entities"]), "limit": s(8, "int", min=1, max=32)},
    {"entities2": 2},
    ["tick", "tool"],
    "Acquires fresh lifetime-checked entities; bounded single page.",
)
for i, n in [
    ("racer_speed", "Racer Speed"),
    ("racer_bananas", "Racer Bananas"),
    ("racer_player", "Racer Player"),
    ("racer_lap", "Racer Lap"),
    ("racer_place", "Racer Place"),
    ("racer_vehicle", "Racer Vehicle"),
    ("racer_x", "Racer X"),
    ("racer_y", "Racer Y"),
    ("racer_z", "Racer Z"),
]:
    val(i, n, "Racers & AI", [("racer", "racer")], req={"racers": 1}, phases=["roster", "tick"])
val(
    "tool_argument",
    "Read Action Argument",
    "Tools UI",
    params={"index": s(2, "int", min=0, max=11), "encoding": s("Auto", "enum", choices=["Auto", "Raw word"])},
    req={"tools-ui2": 2},
    phases=["tool"],
)
val("tool_action", "Action ID", "Tools UI", req={"tools-ui2": 2}, phases=["tool"])
act(
    "log",
    "Log Message",
    "Diagnostics",
    [("message", "text")],
    phases=["boot", "tick", "roster", "tool"],
    help="Queues a bounded log message.",
)
act("set_variable", "Set Variable", "Variables", [("value", "number")], {"id": s("variable", "variable")})
act(
    "set_bananas",
    "Set Bananas (roster)",
    "Racers & AI",
    [("racer", "racer"), ("amount", "number")],
    req={"racers": 1},
    phases=["roster", "tick"],
    systems=["starting-bananas"],
    help="Whole bananas from 0 to 99. The starter option defaults to 0–10.",
)
act(
    "set_speed",
    "Set Racer Speed",
    "Vehicles & Physics",
    [("racer", "racer"), ("speed", "number")],
    req={"racers": 1},
    phases=["tick"],
    help="Finite native forward speed; range limited to ±100.",
)
act(
    "edit_bananas",
    "Set Bananas (typed)",
    "Racers & AI",
    [("handle", "handle"), ("amount", "number")],
    req={"entities2": 2, "transactions2": 2},
    phases=["tick", "tool"],
    help="Whole bananas from 0 to 99. The starter option defaults to 0–10.",
)
act(
    "edit_speed",
    "Set Speed (typed)",
    "Vehicles & Physics",
    [("handle", "handle"), ("speed", "number")],
    req={"entities2": 2, "transactions2": 2},
    phases=["tick", "tool"],
)
act(
    "edit_ai_skill",
    "Set AI Skill (typed)",
    "Racers & AI",
    [("handle", "handle"), ("skill", "number")],
    req={"entities2": 2, "transactions2": 2},
    phases=["tick", "tool"],
    help="Host validates native range; conservative 0..10 bound.",
)
act(
    "tune",
    "Tune Racer",
    "Vehicles & Physics",
    [("handle", "handle"), ("weight", "number"), ("handling", "number"), ("acceleration", "number"), ("cap", "number")],
    req={"entities2": 2, "racer-tuning2": 2},
    phases=["tick", "tool"],
    systems=["racer-tuning"],
    help="Finite factors 0.1–4 and cap 0–100; host rejects unavailable vehicle paths.",
)
act(
    "freeze_cpus",
    "Freeze / Resume CPUs",
    "Racers & AI",
    [("enabled", "bool")],
    req={"racer-tuning2": 2},
    phases=["tool"],
    dev=True,
)
act(
    "analogue",
    "Apply Analogue Driving",
    "Input",
    req={"analogue-driving": 1},
    phases=["tick"],
    help="Uses recorded calibrated logical triggers for up to four local players.",
)
act(
    "camera_boom",
    "Camera Boom",
    "Camera & HUD",
    [("index", "number"), ("distance", "number")],
    req={"cameras": 1},
    phases=["tick"],
    help="Native camera API, not separate presentation/VR.",
)
act(
    "camera_shake",
    "Camera Shake",
    "Camera & HUD",
    [("index", "number"), ("amount", "number")],
    req={"cameras": 1},
    phases=["tick"],
)
act(
    "hud_text",
    "Draw HUD Text",
    "Camera & HUD",
    [("text", "text"), ("x", "number"), ("y", "number")],
    params={"font": s(0, "int", min=0, max=16)},
    req={"hud": 1},
    phases=["draw"],
    help="ASCII only, eligible native HUD draw phase; host may reject unloaded font.",
)
act("sound", "Play Native Sound ID", "Audio", [("id", "number")], req={"audio": 1}, phases=["tick"])
act("music", "Select Native Sequence ID", "Audio", [("id", "number")], req={"audio": 1}, phases=["tick"])
act("stop_music", "Stop Native Music", "Audio", req={"audio": 1}, phases=["tick"])
act("fade_music", "Fade Native Music", "Audio", [("value", "number")], req={"audio": 1}, phases=["tick"])
act(
    "race_laps",
    "Set Ordinary Race Laps",
    "Racing",
    [("laps", "number")],
    req={"operations2": 2, "track-tools2": 2},
    phases=["tick", "tool"],
    systems=["race-laps"],
    help="0 resets; 1–3 only, host validates ordinary first lap.",
)
act(
    "teleport",
    "Teleport Entity",
    "Track & Collision",
    [("handle", "handle"), ("x", "number"), ("y", "number"), ("z", "number")],
    req={"operations2": 2, "entities2": 2},
    phases=["tool"],
    dev=True,
)
act(
    "restart_scene",
    "Restart Scene",
    "Track & Collision",
    [("entrance", "number")],
    req={"operations2": 2},
    phases=["tool"],
    dev=True,
)
act(
    "pause",
    "Pause Gameplay",
    "Development Tools",
    req={"simulation2": 2},
    phases=["tool"],
    dev=True,
    systems=["simulation"],
)
act(
    "resume",
    "Resume Gameplay",
    "Development Tools",
    req={"simulation2": 2},
    phases=["tool"],
    dev=True,
    systems=["simulation"],
)
act(
    "step",
    "Single Step",
    "Development Tools",
    req={"simulation2": 2},
    phases=["tool"],
    dev=True,
    systems=["simulation"],
)
act(
    "timestep",
    "Set Gameplay Timestep",
    "Development Tools",
    [("units", "number")],
    req={"simulation2": 2},
    phases=["tool"],
    dev=True,
    systems=["simulation"],
)
act(
    "set_live",
    "Set Live Option",
    "Settings & Values",
    [("value", "number")],
    {"setting": s("value", "setting")},
    {"live-settings2": 2},
    ["tick", "tool"],
)
act(
    "reset_live",
    "Reset Live Option",
    "Settings & Values",
    params={"setting": s("value", "setting")},
    req={"live-settings2": 2},
    phases=["tick", "tool"],
)
act(
    "publish",
    "Publish Tool Values JSON",
    "Tools UI",
    params={"json": s('{"status":"Ready"}', "json")},
    req={"tools-ui2": 2},
    phases=["tool", "tick"],
    dev=True,
)
act(
    "debug_clear",
    "Clear Local Debug Overlay",
    "Diagnostics",
    req={"presentation2": 2},
    phases=["tool", "tick"],
    dev=True,
)
act(
    "reset_tune",
    "Reset All Owned Tuning",
    "Vehicles & Physics",
    req={"racer-tuning2": 2},
    phases=["tool", "tick"],
    systems=["racer-tuning"],
)
act(
    "reset_overrides",
    "Clear Owned Overrides",
    "Development Tools",
    req={"overrides2": 2},
    phases=["tool", "tick"],
    dev=True,
)
CALLBACKS = {
    "boot": "on_boot",
    "frame": "on_frame",
    "frame_end": "on_frame_end",
    "race_setup": "after_track_setup_racers",
    "hud": "after_hud_element_render",
    "tool": "on_tool",
}

# These operations are unconditional; do not advertise an error edge that cannot fire.
for _id in ("log", "set_variable"):
    N[_id]["outputs"].pop("error", None)
