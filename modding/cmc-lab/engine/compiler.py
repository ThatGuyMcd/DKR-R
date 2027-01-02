"""Validation and deterministic C lowering for authored graphs (no user code interpolation)."""

import json
from pathlib import Path
import re

import tomllib

from . import contracts
from .catalog import CALLBACKS, N
from .model import UID, dump, finite, safe_id

KITS = {v: Path(__file__).resolve().parents[1] / "sdk" / ("DKR-R-Modding-SDK-" + v) for v in ("2.1", "2.2")}
SDK = KITS["2.2"]


def project_sdk(p):
    if p.get("sdk") not in KITS:
        raise ValueError("Select a supported SDK")
    return KITS[p["sdk"]]


EVENTS = set(CALLBACKS)
EXAMPLES = {p.name for p in (SDK / "examples").iterdir() if (p / "mod.toml").is_file()}


def cstr(v):  # UTF-8 bytes with unambiguous fixed-width octal escapes
    return (
        '"' + "".join(chr(b) if 32 <= b < 127 and b not in (34, 92) else "\\%03o" % b for b in v.encode("utf8")) + '"'
    )


def cnum(v):
    return repr(float(v))


def toml(v):
    return json.dumps(v, ensure_ascii=True, allow_nan=False)


def validate_tools(p, err):
    tools = p.get("tools", {})
    pages = tools.get("pages", [])
    if not pages:
        return
    if tools.get("schema") != 2 or len(pages) > 16:
        err("Tools UI must use schema 2 and 1–16 pages")
    if not p["target"].get("development"):
        err("Tools UI requires an isolated development project")
    if not isinstance(tools.get("title"), str) or len(tools["title"].encode()) > 160:
        err("Invalid Tools UI title")
    pageids = set()
    total = 0
    actionids = set()
    types = {
        "text",
        "button",
        "number",
        "integer",
        "toggle",
        "enum",
        "vector",
        "colour",
        "search",
        "table",
        "inspector",
        "diagnostics",
        "authority",
        "console",
        "document",
        "camera",
        "debug",
        "reload",
    }
    # Named widgets require specific reviewed metadata / action adapters; do not emit them yet.
    supported = {"text", "button", "number", "integer", "toggle", "enum", "search", "vector", "colour"}
    for page in pages:
        if not safe_id(page.get("id")) or page["id"] in pageids:
            err("Invalid/duplicate Tools page ID")
            continue
        pageids.add(page["id"])
        if not isinstance(page.get("label"), str) or len(page["label"].encode()) > 80:
            err("Invalid Tools page label")
        fields = page.get("fields", [])
        total += len(fields)
        ids = set()
        for f in fields:
            kind = f.get("type")
            fid = f.get("id")
            if not safe_id(fid) or fid in ids:
                err("Invalid/duplicate Tools field ID")
                continue
            ids.add(fid)
            if kind not in types or kind not in supported:
                err("Tools field is not yet a reviewed visual adapter: " + str(kind))
            if not isinstance(f.get("label"), str) or len(f["label"].encode()) > 160:
                err("Invalid Tools field label")
            if kind == "button":
                a = f.get("action")
                if type(a) is not int or not 1 <= a <= 65531 or a in actionids:
                    err("Action IDs must be unique integers 1–65531")
                else:
                    actionids.add(a)
            if "argument" in f and (type(f["argument"]) is not int or not 0 <= f["argument"] <= 11):
                err("Tool argument must be 0–11")
            if kind in {"number", "integer"}:
                vals = [f.get(k) for k in ("min", "max", "default")]
                if not all(finite(x) for x in vals) or not vals[0] <= vals[2] <= vals[1]:
                    err("Tool numeric bounds/default invalid")
                elif kind == "integer" and not all(type(v) is int for v in vals):
                    err("Integer field must use integer bounds/default")
            if kind == "vector" and ("argument" not in f or f["argument"] > 9):
                err("Vector needs three author argument words, start 0–9")
            if kind == "colour" and ("argument" not in f or f["argument"] > 8):
                err("Colour needs a reviewed argument layout; choose 0–8")
            if kind == "enum":
                choices = f.get("choices", [])
                default = f.get("default")
                if (
                    not isinstance(choices, list)
                    or not 1 <= len(choices) <= 128
                    or not all(isinstance(i, str) and len(i.encode()) <= 160 for i in choices)
                    or type(default) is not int
                    or not 0 <= default < len(choices)
                ):
                    err("Tool enum invalid")
    if total > 256:
        err("Tools UI exceeds 256 fields")
    if actionids and not any(n.get("type") == "tool" for g in p["graphs"] for n in g["nodes"]):
        err("Tool buttons need an On Tool Action graph")


def validate(p, source_map=False, _analysis=None):
    issues = []
    graph = None

    def err(m, n=None, severity="error", pin=None):
        issues.append(
            dict(
                severity=severity,
                message=m,
                node=n,
                graph=graph,
                pin=pin,
                code="input" if pin else "graph" if graph else "project",
                remedy="Check the highlighted input and reconnect it." if pin else m,
            )
        )

    try:
        contracts.structure(p)
        if "mainSource" in p:
            text = p["mainSource"]
            if p.get("sdk") != "2.2" or p.get("mode") != "source":
                err("Editing main.c requires an SDK 2.2 source project")
            elif not isinstance(text, str) or "\0" in text or len(text.encode("utf8")) > 256 * 1024:
                err("main.c must be UTF-8 text up to 256 KiB without null bytes")
            elif p.get("example") in EXAMPLES and not (SDK / "examples" / p["example"] / "main.c").is_file():
                err("The installed example has no main.c")
        if p.get("mode") == "source":
            if (
                p.get("example") not in EXAMPLES
                or not (project_sdk(p) / "examples" / p["example"] / "mod.toml").is_file()
            ):
                err("Source example is not in the original SDK")
            else:
                err(
                    "Source-first example is an explicit trusted build; graph validation not applicable",
                    severity="warning",
                )
            return issues
        m = p["metadata"]
        t = p["target"]
        contracts.metadata(p, err)
        if not safe_id(m.get("id")):
            err("Package ID must be portable lowercase, 1–96 characters")
        if not isinstance(m.get("name"), str) or not m["name"].strip() or len(m["name"]) > 160:
            err("Enter a display name (1–160 characters)")
        if (
            not isinstance(m.get("authors"), list)
            or not m["authors"]
            or not all(isinstance(a, str) and a.strip() and len(a) < 161 for a in m["authors"])
        ):
            err("An author name is required")
        if not isinstance(m.get("description"), str) or len(m["description"]) > 4000:
            err("Description must be text up to 4000 characters")
        if not re.fullmatch(r"\d+\.\d+\.\d+", str(m.get("minimumVersion"))):
            err("Minimum DKR-R version must be x.y.z")
        elif tuple(map(int, m["minimumVersion"].split("."))) < (1, 0, 14):
            err("Use at least DKR-R 1.0.14 for graph API 2 until older editions are qualified")
        deps = p.get("dependencies", [])
        if not isinstance(deps, list) or len(deps) > 128 or not all(isinstance(d, str) and len(d) <= 200 for d in deps):
            err("Invalid dependency list")
        if t.get("api") != 2 or t.get("domain") != "simulation":
            err("Visual engine supports portable API 2 simulation only; presentation has a separate SDK contract")
        if t.get("online") != "offline-only":
            err("Graph projects are offline-only until separately qualified")
        if t.get("profile") not in ("compact", "standard", "large"):
            err("Unknown profile")
        rev = t.get("revisions")
        if (
            not isinstance(rev, list)
            or not 1 <= len(rev) <= 2
            or len(set(rev)) != len(rev)
            or any(x not in ("us.v77", "us.v80") for x in rev)
        ):
            err("Select supported unique ROM revisions")
        if type(t.get("development")) is not bool:
            err("Development must be true or false")
        ss = {}
        vs = {}
        for setting in p.get("settings", []):
            k = setting.get("id")
            kind = setting.get("kind")
            if not safe_id(k) or k in ss:
                err("Invalid or duplicate setting ID")
                continue
            ss[k] = setting
            if not isinstance(setting.get("name"), str) or not setting["name"].strip():
                err("Setting requires a name: " + k)
            if kind == "number":
                a, b, c = (setting.get(x) for x in ("min", "max", "default"))
                if not all(finite(v) and abs(v) <= 1000000 for v in (a, b, c)) or not a <= c <= b:
                    err("Invalid numeric setting bounds: " + k)
            elif kind == "enum":
                vals = setting.get("options", [])
                if (
                    not isinstance(vals, list)
                    or not 1 <= len(vals) <= 128
                    or not all(isinstance(v, str) and v and len(v) <= 160 for v in vals)
                    or len(set(vals)) != len(vals)
                    or setting.get("default") not in vals
                ):
                    err("Invalid enum setting: " + k)
            elif kind == "string":
                if not isinstance(setting.get("default"), str) or len(setting["default"].encode()) > 4095:
                    err("Invalid string setting: " + k)
                if setting.get("live"):
                    err("String settings cannot be live")
            else:
                err("Unknown setting kind: " + k)
        if len(ss) > 128:
            err("At most 128 settings")
        for v in p.get("variables", []):
            k = v.get("id")
            if not safe_id(k) or k in vs or not finite(v.get("default")):
                err("Invalid/duplicate numeric variable")
                continue
            vs[k] = v
        if len(vs) > 128:
            err("At most 128 variables")
        validate_tools(p, err)
        contracts.budgets(p, source_map, err)
        all_events = set()
        graphs = p.get("graphs", [])
        if not 1 <= len(graphs) <= 32:
            err("Project requires 1–32 graphs")
        for g in graphs:
            graph = g["id"]
            nodes = g["nodes"]
            edges = g["edges"]
            by = {}
            incoming = {}
            out_exec = {}
            if len(nodes) > 500 or len(edges) > 2000:
                err("Graph exceeds node/wire budget")
                continue
            for n in nodes:
                k = n.get("id")
                typ = n.get("type")
                if not isinstance(k, str) or not UID.fullmatch(k) or k in by:
                    err("Invalid or duplicate node ID", k)
                    continue
                by[k] = n
                if typ not in N or n.get("version") != 1:
                    err("Unknown or unsupported node version: " + str(typ), k)
                    continue
                d = N[typ]
                params = n.get("params", {})
                if d["development"] and not t.get("development"):
                    err("Enable isolated development mode for " + d["name"], k)
                for pk, defn in d["params"].items():
                    value = params.get(pk, defn["default"])
                    kind = defn["type"]
                    if kind in ("number", "int") and (
                        not finite(value)
                        or not defn.get("min", -1e6) <= value <= defn.get("max", 1e6)
                        or kind == "int"
                        and type(value) is not int
                    ):
                        err("Invalid " + pk, k)
                    if kind == "bool" and type(value) is not bool:
                        err("Invalid boolean " + pk, k)
                    if kind == "text" and (
                        not isinstance(value, str) or len(value.encode()) > defn.get("maxLength", 512)
                    ):
                        err("Invalid text " + pk, k)
                    if kind == "enum" and value not in defn["choices"]:
                        err("Unknown choice " + pk, k)
                    if kind == "setting" and (value not in ss or ss[value]["kind"] == "string"):
                        err("Choose existing numeric/enum setting", k)
                    if typ in ("set_live", "reset_live") and value in ss and not ss[value].get("live"):
                        err("Setting must opt into live changes", k)
                    if kind == "variable" and value not in vs:
                        err("Choose an existing variable", k)
                    if kind == "json":
                        try:
                            contracts.publication(p, value)
                        except ValueError as ex:
                            err(str(ex), k, pin=pk)
                if typ == "tool_argument":
                    try:
                        contracts.decode(p, n)
                    except ValueError as ex:
                        err(str(ex), k, pin="index")
                if not all(finite(n.get(c)) and abs(n[c]) <= 100000 for c in ("x", "y")):
                    err("Invalid node position", k)
                if typ in EVENTS:
                    if typ in all_events:
                        err("Duplicate callback across graphs: " + typ, k)
                    all_events.add(typ)
            if len(by) != len(nodes) or any(n.get("type") not in N for n in nodes):
                continue
            for e in edges:
                a, b = e.get("from"), e.get("to")
                o, i = e.get("out"), e.get("in")
                if a not in by or b not in by or a == b:
                    err("Invalid wire target")
                    continue
                da = N[by[a]["type"]]
                db = N[by[b]["type"]]
                ta = da["outputs"].get(o)
                tb = db["inputs"].get(i)
                if ta is None or tb is None or ta != tb:
                    err("Incompatible wire: " + str(ta) + " to " + str(tb), b)
                    continue
                if (b, i) in incoming:
                    err("Only one wire per input", b)
                    continue
                incoming[b, i] = (a, o)
                if ta == "exec":
                    if (a, o) in out_exec:
                        err("Execution output must have one target; use Branch", a)
                    out_exec[a, o] = b
            vis = set()
            used = set()
            steps = [0]
            data_steps = [0]

            def data_input(k, port, scope, phase, stack):
                data_steps[0] += 1
                if data_steps[0] > 10000:
                    err("Expression expansion exceeds budget", k)
                    return
                n = by[k]
                d = N[n["type"]]
                typ = d["inputs"][port]
                link = incoming.get((k, port))
                if port == "amount" and n["type"] in ("set_bananas", "edit_bananas"):
                    source = by[link[0]] if link else n
                    values = []
                    if not link:
                        values = [n["literals"].get(port)]
                    elif source["type"] == "number":
                        values = [source["params"].get("number", 0)]
                    elif source["type"] == "setting":
                        option = ss.get(source["params"].get("setting"), {})
                        if option.get("kind") == "number":
                            values = [option.get(f) for f in ("min", "max", "default")]
                    if any(not finite(v) or not 0 <= v <= 99 or int(v) != v for v in values):
                        err("Choose whole bananas in the range 0–99", k, pin=port)
                if link:
                    a, o = link
                    src = N[by[a]["type"]]
                    if (a, o) in scope:
                        return
                    if src["kind"] != "value":
                        err("Scoped pin must be used within its loop body", k)
                        return
                    if a in stack or len(stack) > 64:
                        err("Data cycle or excessive graph depth", a)
                        return
                    used.add(a)
                    if src["phases"] and phase not in src["phases"]:
                        err(src["name"] + " not valid in " + phase, a)
                    for i in src["inputs"]:
                        data_input(a, i, scope, phase, stack | {a})
                else:
                    v = n.get("literals", {}).get(port)
                    good = (
                        typ == "number"
                        and finite(v)
                        and abs(v) <= 1e6
                        or typ == "bool"
                        and type(v) is bool
                        or typ == "text"
                        and isinstance(v, str)
                        and len(v.encode()) <= 160
                    )
                    if not good:
                        err("Connect or set input '" + port + "' (" + typ + ")", k, pin=port)
                    if (
                        n["type"] == "hud_text"
                        and port == "text"
                        and isinstance(v, str)
                        and (not v.isascii() or any(ord(c) < 32 or ord(c) > 126 for c in v))
                    ):
                        err("HUD requires printable ASCII", k)

            def walk(k, scope, phase, path):
                steps[0] += 1
                if k in path or len(path) > 64 or steps[0] > 1500:
                    err("Execution cycle or graph too deep", k)
                    return
                if k in vis:
                    err("Execution fan-in is not supported; use separate branches", k)
                    return
                vis.add(k)
                n = by[k]
                d = N[n["type"]]
                if d["kind"] == "value":
                    err("Value in execution chain", k)
                    return
                if d["phases"] and phase not in d["phases"]:
                    err(d["name"] + " not valid in " + phase, k)
                for inp, kind in d["inputs"].items():
                    if kind != "exec":
                        data_input(k, inp, scope, phase, set())
                for o, kind in d["outputs"].items():
                    if kind != "exec":
                        continue
                    nxt = out_exec.get((k, o))
                    if nxt:
                        ext = (
                            scope | {(k, q) for q, ty in d["outputs"].items() if ty != "exec"} if o == "body" else scope
                        )
                        walk(nxt, ext, phase, path | {k})

            for k, n in by.items():
                if n["type"] in EVENTS:
                    walk(k, set(), N[n["type"]]["phases"][0], set())
            for k, n in by.items():
                if N[n["type"]]["kind"] == "value":
                    if k not in used:
                        err("Unused value node", k, "warning")
                elif k not in vis:
                    err("Unreachable execution node", k)
            if _analysis is not None:
                _analysis[graph] = vis | used
            if not any(i["severity"] == "error" for i in issues):
                for event in by:
                    if by[event]["type"] in EVENTS:
                        contracts.workload(event, by, out_exec, t["profile"], err)
            if any(n["type"] == "hud_text" for n in nodes):
                # Only literal or text literal nodes accepted to keep ASCII guarantee.
                for n in nodes:
                    if n["type"] == "hud_text":
                        link = incoming.get((n["id"], "text"))
                        if link and (
                            by[link[0]]["type"] != "text"
                            or not by[link[0]]["params"]["text"].isascii()
                            or not all(32 <= ord(c) < 127 for c in by[link[0]]["params"]["text"])
                        ):
                            err("HUD text must come from printable ASCII Text node", n["id"])
        graph = None
        if not all_events:
            err("Add at least one event node")
        if "tool" in all_events and not p.get("tools", {}).get("pages"):
            err("On Tool Action requires a declared Tools UI page")
        if any(s.get("live") for s in ss.values()) and t.get("api") != 2:
            err("Live option requires API 2")
        if p.get("resources"):
            paths = set()
            if len(p["resources"]) > 256:
                err("Resource count exceeds 256")
            # Resource imports staged by service; only safe ASCII portable names.
            seen = set()
            for r in p["resources"]:
                if not safe_id(r.get("id")) or r["id"] in seen or r["id"] in ("tools-ui", "source-map"):
                    err("Duplicate/reserved resource ID")
                seen.add(r.get("id"))
                if (
                    not isinstance(r.get("path"), str)
                    or not re.fullmatch(r"assets/[A-Za-z0-9_.-]{1,100}", r["path"])
                    or ".." in r["path"]
                ):
                    err("Resource path must be assets/portable-file")
                elif r["path"].lower() in paths:
                    err("Resource path is duplicated")
                else:
                    paths.add(r["path"].lower())
        err("Runtime qualification pending; build and test in DKR-R", severity="warning")
    except (KeyError, TypeError, ValueError, AttributeError, OverflowError, RecursionError) as ex:
        err("Malformed project: " + str(ex))
    return issues


def generate(p):
    reached = {}
    issues = validate(p, _analysis=reached)
    if any(x["severity"] == "error" for x in issues):
        raise ValueError("Validation failed: " + "; ".join(x["message"] for x in issues if x["severity"] == "error"))
    if p.get("mode") == "source":
        files = {
            f.relative_to(project_sdk(p) / "examples" / p["example"]).as_posix(): f.read_text(encoding="utf8")
            for f in (project_sdk(p) / "examples" / p["example"]).rglob("*")
            if f.is_file() and f.suffix not in (".pyc", ".py")
        }
        if "mainSource" in p:
            files["main.c"] = p["mainSource"]
        return files
    m = p["metadata"]
    t = p["target"]
    opts = {s["id"]: s for s in p.get("settings", [])}
    req = {"core": 1}
    systems = set()
    maplines = {}
    lines = [
        "/* Generated by CMC Lab. Edit the graph, not this file. */",
        "#include <dkr/game.h>",
        "#include <dkr/development.h>",
    ]
    # Header functions use weak imports; SDK linker strips unused ones. Include only needed headers.
    p = {
        **p,
        "graphs": [
            {
                **g,
                "nodes": [n for n in g["nodes"] if n["id"] in reached[g["id"]]],
                "edges": [e for e in g["edges"] if e["from"] in reached[g["id"]] and e["to"] in reached[g["id"]]],
            }
            for g in p["graphs"]
        ],
    }
    alltypes = {n["type"] for g in p["graphs"] for n in g["nodes"]}
    if "analogue" in alltypes:
        lines.append("#include <dkr/driving.h>")
    for g in p["graphs"]:
        for n in g["nodes"]:
            d = N[n["type"]]
            req.update(d["requires"])
            systems.update(d["systems"])
    if p.get("settings"):
        req["settings"] = 1
    live = [s["id"] for s in opts.values() if s.get("live")]
    if live:
        req["live-settings2"] = 2
    if p.get("tools", {}).get("pages"):
        req["tools-ui2"] = 2
    lines.extend(
        [
            "",
            "static inline __attribute__((unused)) double cmc_bound(double x, double lo, double hi) {"
            " return !(x >= lo) ? lo : x > hi ? hi : x; }",
            "static inline __attribute__((unused)) double cmc_div(double a, double b) {"
            " return b == 0.0 ? 0.0 : a / b; }",
            "static inline __attribute__((unused)) double cmc_min(double a, double b) { return a < b ? a : b; }",
            "static inline __attribute__((unused)) double cmc_max(double a, double b) { return a > b ? a : b; }",
        ]
    )
    if "race_scene" in alltypes:
        lines += [
            "",
            "/* Race-only guard adapted from the supplied SDK AI pace example. */",
            "static int cmc_race_scene(void) {",
            '    DkrS32* mode = dkr_game_symbol("gGameMode");',
            '    unsigned char** level = dkr_game_symbol("gCurrentLevelHeader");',
            '    unsigned char* tt = dkr_game_symbol("gIsTimeTrial");',
            "    if (!mode || *mode != 0 || !level || !tt || *tt) return 0;",
            "    DkrU32 addr = (DkrU32)*level;",
            "    if (addr < 0x80000400U || (addr & 3U) || addr > 0x80800000U - 0x50U) return 0;",
            "    unsigned race = (*level)[0x4c];",
            "    return race == 0 || race == 3 || race == 8;",
            "}",
        ]
    vars = {v["id"]: "cmc_var_" + str(i) for i, v in enumerate(p.get("variables", []))}
    for v in p.get("variables", []):
        lines.append("static double " + vars[v["id"]] + " __attribute__((unused)) = " + cnum(v["default"]) + ";")
    nodecount = 0
    for g in p["graphs"]:
        by = {n["id"]: n for n in g["nodes"]}
        ins = {(e["to"], e["in"]): (e["from"], e["out"]) for e in g["edges"]}
        ex = {
            (e["from"], e["out"]): e["to"]
            for e in g["edges"]
            if N[by[e["from"]]["type"]]["outputs"][e["out"]] == "exec"
        }
        names = {k: "n" + str(nodecount + i) for i, k in enumerate(sorted(by))}
        nodecount += len(by)

        def param(k, n):
            return by[k].get("params", {}).get(n, N[by[k]["type"]]["params"][n]["default"])

        def inp(k, i, scope):
            if (k, i) in ins:
                a, o = ins[k, i]
                if (a, o) in scope:
                    return scope[a, o]
                key = g["id"] + ":" + a
                site = {"start": len(lines) + 1, "owner": k, "pin": i}
                entry = maplines.setdefault(key, {"file": "main.c", "start": site["start"], "uses": []})
                entry["uses"].append(site)
                entry["end"] = site["start"]
                return val(a, scope)
            typ = N[by[k]["type"]]["inputs"][i]
            v = by[k]["literals"][i]
            return cnum(v) if typ == "number" else "1" if typ == "bool" and v else "0" if typ == "bool" else cstr(v)

        def val(k, scope):
            ty = by[k]["type"]

            def input_value(i):
                return inp(k, i, scope)

            if ty == "number":
                return cnum(param(k, "number"))
            if ty == "boolean":
                return str(int(param(k, "value")))
            if ty == "text":
                return cstr(param(k, "text"))
            if ty == "setting":
                return "dkr_setting_number(" + cstr(param(k, "setting")) + ")"
            if ty == "variable":
                return vars[param(k, "id")]
            if ty == "race_scene":
                return "cmc_race_scene()"
            if ty == "racer_count":
                return "((double)dkr_racer_count())"
            if ty == "tool_argument":
                return contracts.decode(p, by[k])
            if ty == "tool_action":
                return "(double)cmc_action.action"
            if ty.startswith("racer_"):
                field = {
                    "racer_speed": "speed",
                    "racer_bananas": "bananas",
                    "racer_player": "player",
                    "racer_lap": "lap",
                    "racer_place": "position",
                    "racer_vehicle": "vehicle",
                    "racer_x": "x",
                    "racer_y": "y",
                    "racer_z": "z",
                }[ty]
                return "((double)" + input_value("racer") + "_state." + field + ")"
            if ty in ("add", "sub", "mul", "greater", "less", "equal", "and", "or"):
                op = {
                    "add": "+",
                    "sub": "-",
                    "mul": "*",
                    "greater": ">",
                    "less": "<",
                    "equal": "==",
                    "and": "&&",
                    "or": "||",
                }[ty]
                return "(" + input_value("a") + " " + op + " " + input_value("b") + ")"
            if ty in ("div", "min", "max"):
                return "cmc_" + ty + "(" + input_value("a") + ", " + input_value("b") + ")"
            if ty == "not":
                return "(!" + input_value("a") + ")"
            raise ValueError("Unimplemented value " + ty)

        def emit(k, scope, indent):
            n = by[k]
            ty = n["type"]
            name = names[k]
            pad = "    " * indent
            start = len(lines) + 1

            def line(s):
                lines.append(pad + s)

            def go(port, newscope=scope, extra=0):
                if (k, port) in ex:
                    emit(ex[k, port], newscope, indent + extra)

            def input_value(p):
                return inp(k, p, scope)

            def B(p, lo, hi):
                return "cmc_bound(" + input_value(p) + ", " + str(lo) + ", " + str(hi) + ")"

            line("/* node " + k + " : " + ty + " */")
            if ty in EVENTS:
                if ty == "tool":
                    line("Dkr2Action cmc_action;")
                    line("for (unsigned cmc_command = 0; cmc_command < 8; ++cmc_command) {")
                    line("    if (dkr2_action_next(&cmc_action) != DKR2_OK) break;")
                    go("next", scope, 1)
                    line("}")
                else:
                    go("next")
            elif ty == "branch":
                line("if (" + input_value("condition") + ") {")
                go("true", scope, 1)
                line("} else {")
                go("false", scope, 1)
                line("}")
            elif ty == "repeat":
                line("for (unsigned " + name + " = 0; " + name + " < " + str(param(k, "count")) + "; ++" + name + ") {")
                go("body", {**scope, (k, "index"): "((double)" + name + ")"}, 1)
                line("}")
                go("next")
            elif ty == "racers":
                line(
                    "for (DkrU32 "
                    + name
                    + " = 0; "
                    + name
                    + " < dkr_racer_count() && "
                    + name
                    + " < "
                    + str(param(k, "limit"))
                    + "U; ++"
                    + name
                    + ") {"
                )
                line("    DkrRacerState " + name + "_state;")
                line(
                    "    if (!dkr_racer_get("
                    + name
                    + ", &"
                    + name
                    + "_state) || "
                    + name
                    + "_state.finished) continue;"
                )
                if param(k, "filter") == "Human players":
                    line("    if (" + name + "_state.player < 0) continue;")
                if param(k, "filter") == "CPU racers":
                    line("    if (" + name + "_state.player >= 0) continue;")
                go("body", {**scope, (k, "racer"): name}, 1)
                line("}")
                go("next")
            elif ty == "entities":
                limit = str(param(k, "limit"))
                line("Dkr2Entity " + name + "_list[" + limit + "];")
                line("for (unsigned i=0;i<" + limit + "U;++i) " + name + "_list[i].size=sizeof(Dkr2Entity);")
                line(
                    "int "
                    + name
                    + "_count=dkr2_entities("
                    + ("DKR2_ENTITIES_RACERS" if param(k, "filter") == "Racers" else "0")
                    + ", "
                    + name
                    + "_list, "
                    + limit
                    + "U);"
                )
                line(
                    "for (int "
                    + name
                    + "=0; "
                    + name
                    + "<"
                    + name
                    + "_count && "
                    + name
                    + "<"
                    + limit
                    + "; ++"
                    + name
                    + ") {"
                )
                go("body", {**scope, (k, "handle"): name + "_list[" + name + "].handle"}, 1)
                line("}")
                go("next")
            else:
                success = "1"
                if ty == "log":
                    line("dkr_log(" + input_value("message") + ");")
                elif ty == "set_variable":
                    line(vars[param(k, "id")] + " = " + B("value", -1000000, 1000000) + ";")
                elif ty == "set_bananas":
                    success = (
                        "dkr_racer_set("
                        + input_value("racer")
                        + ", DKR_RACER_BANANAS, (DkrU32)"
                        + B("amount", 0, 99)
                        + ") != 0"
                    )
                elif ty == "set_speed":
                    success = (
                        "dkr_racer_set("
                        + input_value("racer")
                        + ", DKR_RACER_SPEED, dkr_float_bits((float)"
                        + B("speed", -100, 100)
                        + ")) != 0"
                    )
                elif ty in ("edit_bananas", "edit_speed", "edit_ai_skill"):
                    prop, mem, port, lo, hi = {
                        "edit_bananas": ("DKR2_RACER_BANANAS", "integer", "amount", 0, 99),
                        "edit_speed": ("DKR2_RACER_SPEED", "real", "speed", -100, 100),
                        "edit_ai_skill": ("DKR2_RACER_AI_SKILL", "integer", "skill", 0, 10),
                    }[ty]
                    cast = "float" if mem == "real" else "int"
                    line(
                        "Dkr2Edit "
                        + name
                        + "_edit = {"
                        + input_value("handle")
                        + ", "
                        + prop
                        + ", {."
                        + mem
                        + "=("
                        + cast
                        + ")"
                        + B(port, lo, hi)
                        + "}};"
                    )
                    success = "dkr2_edit(&" + name + "_edit, 1) == DKR2_OK"
                elif ty == "tune":
                    line(
                        "Dkr2Tune "
                        + name
                        + "_tune={.size=sizeof(Dkr2Tune),.handle="
                        + input_value("handle")
                        + ",.weight=(float)"
                        + B("weight", 0.1, 4)
                        + ",.handling=(float)"
                        + B("handling", 0.1, 4)
                        + ",.acceleration=(float)"
                        + B("acceleration", 0.1, 4)
                        + ",.speed_cap=(float)"
                        + B("cap", 0, 100)
                        + ",.mask=15};"
                    )
                    success = "dkr2_tune(&" + name + "_tune)==DKR2_OK"
                elif ty == "reset_tune":
                    line("Dkr2Tune " + name + "_reset={.size=sizeof(Dkr2Tune)};")
                    success = "dkr2_tune(&" + name + "_reset)==DKR2_OK"
                elif ty == "reset_overrides":
                    success = "dkr2_override(0,0)==DKR2_OK"
                elif ty == "freeze_cpus":
                    success = "dkr2_freeze_cpus((unsigned)(" + input_value("enabled") + "))==DKR2_OK"
                elif ty == "analogue":
                    line("int " + name + "_ok=1;")
                    line("for (DkrU32 player=0; player<4; ++player) {")
                    line("    DkrDrivingInput sample;")
                    line(
                        "    if (dkr2_driving_input(player,&sample)==0 && (sample.flags&1) "
                        "&& dkr2_driving_apply(player)!=0) " + name + "_ok=0;"
                    )
                    line("}")
                    success = name + "_ok"
                elif ty in ("camera_boom", "camera_shake"):
                    prop = "DKR_CAMERA_BOOM" if ty == "camera_boom" else "DKR_CAMERA_SHAKE"
                    prt = "distance" if ty == "camera_boom" else "amount"
                    success = (
                        "dkr_camera_set((DkrU32)"
                        + B("index", 0, 3)
                        + ", "
                        + prop
                        + ", dkr_float_bits((float)"
                        + B(prt, 0, 1000)
                        + ")) != 0"
                    )
                elif ty == "hud_text":
                    line(
                        "DkrHudText "
                        + name
                        + "_text={DKR_TEXT_HUD,"
                        + str(param(k, "font"))
                        + ",(DkrS32)"
                        + B("x", -4096, 4096)
                        + ",(DkrS32)"
                        + B("y", -4096, 4096)
                        + ",0xffffffffU,0,"
                        + input_value("text")
                        + "};"
                    )
                    success = "dkr_hud_text(&" + name + "_text)!=0"
                elif ty in ("sound", "music", "stop_music", "fade_music"):
                    op = {
                        "sound": "DKR_AUDIO_SOUND",
                        "music": "DKR_AUDIO_MUSIC",
                        "stop_music": "DKR_AUDIO_STOP_MUSIC",
                        "fade_music": "DKR_AUDIO_FADE_MUSIC",
                    }[ty]
                    v = (
                        "0"
                        if ty == "stop_music"
                        else B("value", -4096, 4096)
                        if ty == "fade_music"
                        else B("id", 0, 65535)
                    )
                    success = "dkr_audio_command(" + op + ",(DkrS32)" + v + ")!=0"
                elif ty in ("race_laps", "teleport", "restart_scene"):
                    if ty == "race_laps":
                        op = "DKR2_SET_RACE_LAPS"
                        values = "(unsigned)" + B("laps", 0, 3)
                    elif ty == "restart_scene":
                        op = "DKR2_RESTART_SCENE"
                        values = "0,(unsigned)" + B("entrance", 0, 15)
                    else:
                        op = "DKR2_TELEPORT"
                        h = input_value("handle")
                        values = (
                            h
                            + ".slot,"
                            + h
                            + ".generation,"
                            + ",".join("dkr_float_bits((float)" + B(x, -1e6, 1e6) + ")" for x in ("x", "y", "z"))
                        )
                    line("unsigned " + name + "_args[16]={" + values + "}, " + name + "_out[16]={0};")
                    success = (
                        "dkr2_operation_available("
                        + op
                        + ") && dkr2_operation("
                        + op
                        + ","
                        + name
                        + "_args,"
                        + name
                        + "_out)==DKR2_OK"
                    )
                elif ty in ("pause", "resume", "step", "timestep"):
                    op = {"pause": 1, "resume": 0, "step": 2, "timestep": 3}[ty]
                    v = "(unsigned)" + B("units", 1, 4) if ty == "timestep" else "0"
                    success = "dkr2_control(" + str(op) + "," + v + ")==DKR2_OK"
                elif ty in ("set_live", "reset_live"):
                    setting = param(k, "setting")
                    if ty == "reset_live":
                        success = "dkr2_setting_reset(" + cstr(setting) + ")==DKR2_OK"
                    else:
                        opt = opts[setting]
                        if opt["kind"] == "enum":
                            v = ".bits=(unsigned)" + B("value", 0, len(opt["options"]) - 1)
                        else:
                            v = ".real=(float)" + B("value", opt["min"], opt["max"])
                        line("Dkr2Value " + name + "_value={" + v + "};")
                        success = "dkr2_setting_set(" + cstr(setting) + ",&" + name + "_value)==DKR2_OK"
                elif ty == "publish":
                    content = contracts.publication(p, param(k, "json"))
                    success = "dkr2_ui_publish(" + cstr(content) + "," + str(len(content.encode())) + ")==DKR2_OK"
                elif ty == "debug_clear":
                    success = "dkr2_debug(0,0)==DKR2_OK"
                else:
                    raise ValueError("Not implemented " + ty)
                if success == "1":
                    go("next")
                else:
                    line("if (" + success + ") {")
                    go("next", scope, 1)
                    line("} else {")
                    if (k, "error") in ex:
                        go("error", scope, 1)
                    elif ty in ("step", "pause", "resume", "publish", "timestep"):
                        line('    dkr_log("Tool operation rejected or unavailable: ' + ty + '");')
                    else:
                        line("    /* Rejected or unavailable: no assumed success. */")
                    line("}")
            maplines[g["id"] + ":" + k] = {"file": "main.c", "start": start, "end": len(lines)}

        for k, n in sorted(by.items()):
            if n["type"] in EVENTS:
                lines.append("")
                lines.append("DKR_CALLBACK(" + CALLBACKS[n["type"]] + ") void cmc_" + names[k] + "(void) {")
                emit(k, {}, 1)
                lines.append("}")
    manifest = [
        "[manifest]",
        "id = " + toml(m["id"]),
        "version = " + toml(m["version"]),
        "display_name = " + toml(m["name"]),
        "description = " + toml(m["description"]),
        "authors = " + toml(m["authors"]),
        'game_id = "dkr"',
        "minimum_recomp_version = " + toml(m["minimumVersion"]),
        "dependencies = " + toml(p.get("dependencies", [])),
    ]
    for s in p.get("settings", []):
        manifest.extend(
            [
                "",
                "[[manifest.config_options]]",
                "id = " + toml(s["id"]),
                "name = " + toml(s["name"]),
                "type = " + toml(s["kind"].capitalize()),
            ]
        )
        for k in ("default", "min", "max", "options"):
            if k in s:
                manifest.append(
                    k + " = " + toml(float(s[k]) if s["kind"] == "number" and k in ("default", "min", "max") else s[k])
                )
    manifest += ["", "[build]", 'sources = ["main.c"]']
    meta = {
        "schema": 1,
        "api": 2,
        "activation": "restart",
        "online": "offline-only",
        "revisions": t["revisions"],
        "development": t["development"],
        "profile": t["profile"],
        "requires": dict(sorted(req.items())),
    }
    if systems:
        meta["systems"] = sorted(systems)
    if live:
        meta["live_options"] = live
    if p.get("resources"):
        meta["resources"] = {r["id"]: r["path"] for r in p["resources"]}
    result = {
        "main.c": "\n".join(lines) + "\n",
        "mod.toml": "\n".join(manifest) + "\n",
        "node-source-map.json": dump(maplines),
    }
    if p.get("tools", {}).get("pages"):
        meta.setdefault("resources", {})["tools-ui"] = "tools.json"
        result["tools.json"] = dump(p["tools"])
    result["dkr.json"] = dump(meta)
    tomllib.loads(result["mod.toml"])
    return result
