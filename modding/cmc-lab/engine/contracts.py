"""Authoring rules shared by the compiler and local editors."""

import json
import re

from .catalog import N
from .model import UID, dump, edge, finite, make_node, safe_id


def structure(p):
    if (
        not isinstance(p, dict)
        or p.get("format") != "cmclab"
        or p.get("sdk") not in ("2.1", "2.2")
        or type(p.get("formatVersion")) is not int
        or p["formatVersion"] != 1
    ):
        raise ValueError("Unsupported project format. Open this file with a compatible Lab version.")
    if not UID.fullmatch(p.get("projectId", "")):
        raise ValueError("Project identity missing")
    if p.get("mode", "graph") not in ("graph", "source"):
        raise ValueError("Unknown project mode")
    graphs = p.get("graphs")
    if not isinstance(graphs, list) or not 1 <= len(graphs) <= 32:
        raise ValueError("Expected 1–32 graphs")
    ids = set()
    for g in graphs:
        key = g.get("id", "")
        if not isinstance(key, str) or not UID.fullmatch(key) or key in ids or not g.get("name"):
            raise ValueError("Missing or duplicate graph identity")
        ids.add(key)
        if not isinstance(g.get("nodes"), list) or not isinstance(g.get("edges"), list):
            raise ValueError("Each graph needs lists of nodes and wires")
        local = set()
        for n in g["nodes"]:
            if not UID.fullmatch(n.get("id", "")) or n["id"] in local:
                raise ValueError("Invalid or duplicate node ID")
            local.add(n["id"])
            if n.get("type") not in N or type(n.get("version")) is not int or n["version"] != 1:
                raise ValueError("Unknown or unsupported node version: " + str(n.get("type")))
            if not isinstance(n.get("params"), dict) or not isinstance(n.get("literals"), dict):
                raise ValueError("Invalid node data")
        for e in g["edges"]:
            if e.get("from") not in local or e.get("to") not in local:
                raise ValueError("Invalid wire target")
    if p.get("editor", {}).get("activeGraphId") not in ids:
        raise ValueError("Editor references a missing graph")


def version(text):
    if not isinstance(text, str) or len(text) > 64:
        return False
    core, plus, build = text.partition("+")
    core, dash, pre = core.partition("-")
    nums = core.split(".")
    if len(nums) != 3 or not all(re.fullmatch(r"0|[1-9][0-9]{0,4}", x) and int(x) <= 65535 for x in nums):
        return False
    for separator, part in ((dash, pre), (plus, build)):
        if separator and not all(re.fullmatch("[A-Za-z0-9-]+", x) for x in part.split(".")):
            return False
    return not any(s.isdigit() and len(s) > 1 and s.startswith("0") for s in pre.split("."))


def metadata(p, err):
    m = p["metadata"]
    if not version(m.get("version")) or not version(m.get("minimumVersion")):
        err("Use a valid semantic version with components from 0 to 65535")
    seen = set()
    for dep in p.get("dependencies", []):
        base, colon, v = dep.partition(":")
        if not safe_id(base) or (colon and not version(v)):
            err("Invalid dependency ID or version: " + dep)
        elif base == m.get("id") or base in seen:
            err("Self-reference or duplicate dependency: " + base)
        seen.add(base)
    if seen:
        err("Check installed dependencies in the game before launch", severity="warning")

    def check(label, value, limit):
        if not isinstance(value, str):
            err(label + " must be text")
        elif any(ord(c) > 65535 or 0xD800 <= ord(c) <= 0xDFFF or c == "\0" for c in value):
            err(label + " contains a character unsupported by the SDK manifest writer")
        elif len(value.encode()) > limit:
            err(label + " exceeds " + str(limit) + " UTF-8 bytes")

    check("Display name", m.get("name"), 160)
    check("Description", m.get("description"), 4000)
    for author in m.get("authors", []):
        check("Author", author, 160)
    for opt in p.get("settings", []):
        check("Setting name", opt.get("name"), 160)
        for text in opt.get("options", []):
            check("Option label", text, 160)
        if isinstance(opt.get("default"), str):
            check("Option default", opt["default"], 512)


def fields(p):
    for page in p.get("tools", {}).get("pages", []):
        yield from page["fields"]


def layout(p):
    result = {}
    for field in fields(p):
        kind = field["type"]
        if kind in ("text", "button"):
            continue
        start = field.get("argument")
        if type(start) is not int or not 0 <= start < 12:
            raise ValueError("Choose an argument word from 0 to 11 for " + field["id"])
        width = {"vector": 3, "colour": 4, "search": 12 - start}.get(kind, 1)
        if start + width > 12:
            raise ValueError("Argument span exceeds 12 words")
        for i in range(start, start + width):
            if i in result:
                raise ValueError("Overlapping Tools fields at word " + str(i))
            result[i] = kind
    return result


def decode(p, n):
    args = n["params"]
    i = args.get("index", 2)
    word = "cmc_action.arguments[" + str(i) + "]"
    if args.get("encoding") == "Raw word":
        return "((double)(" + word + "))"
    kind = layout(p).get(i)
    if not kind or kind == "search":
        raise ValueError("Choose a bound numeric argument or explicitly read a raw word")
    member = "real" if kind in {"number", "vector", "colour"} else "integer"
    return "((double)((Dkr2Value){.bits=" + word + "})." + member + ")"


def publication(p, value):
    def unique(pairs):
        if len(pairs) != len(dict(pairs)):
            raise ValueError("Duplicate publication key")
        return dict(pairs)

    obj = json.loads(value, object_pairs_hook=unique)
    if not isinstance(obj, dict) or len(obj) > 128 or not p.get("tools", {}).get("pages"):
        raise ValueError("Publish requires a Tools layout and up to 128 values")
    declared = {f["id"] for f in fields(p)}
    visible = {f["visible"] for f in fields(p) if "visible" in f}
    for k, v in obj.items():
        if k not in declared | visible:
            raise ValueError("Undeclared Tools key: " + k)
        if k in visible and not isinstance(v, bool):
            raise ValueError("Visibility requires a boolean")
        if not isinstance(v, (str, bool)) and not (finite(v) and abs(v) <= 1e7):
            raise ValueError("Publish a finite scalar, text or boolean")
    result = json.dumps(obj, separators=(",", ":"), ensure_ascii=True, allow_nan=False)
    if len(result.encode()) > 16384:
        raise ValueError("Encoded Tools publication exceeds 16 KiB")
    return result


def handler(p, action, create=False):
    """Follow the false arm only through recognised Action ID comparisons."""
    if type(action) is not int or not 1 <= action <= 65531:
        raise ValueError("Action ID out of range")
    found = [(g, n) for g in p["graphs"] for n in g["nodes"] if n["type"] == "tool"]
    if not found:
        if not create:
            return None
        g = p["graphs"][0]
        event = make_node("tool", 30, 80)
        g["nodes"].append(event)
    else:
        g, event = found[0]
    by = {n["id"]: n for n in g["nodes"]}
    ins = {(e["to"], e["in"]): e["from"] for e in g["edges"]}
    out = {(e["from"], e["out"]): e["to"] for e in g["edges"]}
    key, port = event["id"], "next"
    seen = set()

    def destination(target):
        return {"graph": g["id"], "node": target}

    while (key, port) in out:
        branch = out[key, port]
        if branch in seen or by[branch]["type"] != "branch":
            return None
        seen.add(branch)
        eq = by.get(ins.get((branch, "condition")), {})
        if eq.get("type") != "equal":
            return None
        match = None
        for a, b in (("a", "b"), ("b", "a")):
            if by.get(ins.get((eq["id"], a)), {}).get("type") != "tool_action":
                continue
            number = by.get(ins.get((eq["id"], b)))
            match = (
                number["params"].get("number")
                if number and number["type"] == "number"
                else None
                if number
                else eq["literals"].get(b)
            )
        if not finite(match):
            return None
        if match == action:
            if (branch, "true") in out:
                return destination(out[branch, "true"])
            key, port = branch, "true"
            break
        key, port = branch, "false"
    if not create:
        return None
    y = max([n["y"] for n in g["nodes"]] + [0]) + 160

    def add(kind, x, dy=0, **literals):
        node = make_node(kind, x, y + dy, literals=literals)
        g["nodes"].append(node)
        return node["id"]

    if port != "true":
        src = next((k for k, n in by.items() if n["type"] == "tool_action"), None) or add("tool_action", 30, 120)
        eq = add("equal", 270, 120, b=action)
        branch = add("branch", 530)
        g["edges"].extend(
            [edge(src, "value", eq, "a"), edge(eq, "value", branch, "condition"), edge(key, port, branch, "in")]
        )
        key, port = branch, "true"
    target = add("log", 790, message="Tools action " + str(action))
    g["edges"].append(edge(key, port, target, "in"))
    return destination(target)


def budgets(p, source_map, err):
    tools = p.get("tools", {})
    has_ui = bool(tools.get("pages"))
    encoded = len(dump(tools).encode()) if has_ui else 0
    if encoded > 256 * 1024:
        err("Tools layout exceeds 256 KiB")
    resources = p.get("resources", [])
    if len(resources) + has_ui + source_map > 256:
        err("Final resource count exceeds 256 including generated files")
    if encoded + sum(r.get("bytes", 0) for r in resources) > 32 * 1024**2:
        err("Final resource total exceeds 32 MiB")
    layout(p)
    for field in fields(p):
        if field["type"] == "button" and not handler(p, field["action"]):
            err("Create a handler for Tools action " + str(field["action"]), pin="action")
        for k in ("min", "max", "default"):
            if (
                k in field
                and field["type"] in {"number", "integer"}
                and not (finite(field[k]) and abs(field[k]) <= 1e7)
            ):
                err("Tool value outside portable bounds")


def workload(event, by, out, profile, err):
    # Count requests separately from measured instruction usage. Mutually
    # exclusive branches use their maximum, sequential paths accumulate.
    def cost(node):
        if not node:
            return 0, 0
        n = by[node]
        typ = n["type"]

        def child(port):
            return cost(out.get((node, port)))

        if typ == "branch":
            return tuple(max(a, b) for a, b in zip(child("true"), child("false")))
        tail = child("next")
        if typ in {"repeat", "racers", "entities", "tool"}:
            times = 8 if typ == "tool" else n["params"]["count" if typ == "repeat" else "limit"]
            body = tail if typ == "tool" else child("body")
            tail = (0, 0) if typ == "tool" else tail
            return tuple(a + times * b for a, b in zip(tail, body))
        if N[typ]["kind"] != "action":
            return tail
        fail = child("error")
        return 1 + max(tail[0], fail[0]), int(typ != "set_variable") + max(tail[1], fail[1])

    actions, calls = cost(event)
    instructions, native = {"compact": (100000, 32), "standard": (200000, 128), "large": (500000, 256)}[profile]
    if actions > instructions or calls > native:
        err(
            f"Estimated worst case {actions} actions and {calls} native calls exceeds {profile} budget. "
            "Reduce loop bounds.",
            event,
        )
    elif actions >= 32:
        err(f"Estimated upper bound {actions} actions and {calls} native calls. Verify in game.", event, "warning")
