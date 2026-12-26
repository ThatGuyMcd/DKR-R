#!/usr/bin/env python3
"""CMC Lab headless interface. Both desktop and fallback use this engine."""

import argparse
import sys

from engine import artwork
from engine.catalog import N
from engine.compiler import generate, validate
from engine.contracts import handler, structure
from engine.model import dump, new_project, read_json, save, templates
from engine.service import build, doctor, export_package, export_source, inspect, pin, revision, stage


def main():
    p = argparse.ArgumentParser(description=__doc__)
    s = p.add_subparsers(dest="command", required=True)
    s.add_parser("catalog")
    s.add_parser("doctor")
    x = s.add_parser("art")
    x.add_argument("job")
    x.add_argument("--output")
    x = s.add_parser("pin")
    for k in ("clang", "lld", "modtool"):
        x.add_argument(k)
    x = s.add_parser("new")
    x.add_argument("template")
    x.add_argument("--name")
    x.add_argument("--output")
    for c in ("open", "save-as", "handler", "revision", "validate", "preview", "generate", "build", "export-source"):
        x = s.add_parser(c)
        x.add_argument("project")
        if c == "handler":
            x.add_argument("action", type=int)
            x.add_argument("--create", action="store_true")
        if c == "save-as":
            x.add_argument("output")
        if c == "build":
            x.add_argument("--cancel")
        if c == "revision":
            x.add_argument("--source-map", action="store_true")
        if c in ("generate", "build", "export-source"):
            x.add_argument("output")
        if c == "build":
            x.add_argument("--source-map", action="store_true")
    x = s.add_parser("inspect")
    x.add_argument("nrm")
    x = s.add_parser("export-package")
    x.add_argument("receipt")
    x.add_argument("output")
    a = p.parse_args()
    c = a.command
    if c == "catalog":
        return {"nodes": list(N.values()), "templates": templates(), "assets": artwork.catalogue()}
    if c == "art":
        return artwork.export(read_json(a.job), a.output)
    if c == "doctor":
        return doctor()
    if c == "pin":
        return pin(a.clang, a.lld, a.modtool)
    if c == "new":
        r = new_project(a.template, a.name)
        if a.output:
            save(a.output, r)
        return r
    if c == "inspect":
        return inspect(a.nrm)
    if c == "export-package":
        return export_package(a.receipt, a.output)
    data = read_json(a.project)
    if c == "open":
        structure(data)
        return data
    if c == "save-as":
        structure(data)
        save(a.output, data)
        return {"path": a.output}
    if c == "handler":
        target = handler(data, a.action, a.create)
        if not target:
            raise ValueError("Cannot route this button. Check the On Tool Action branch chain.")
        return {"project": data, **target}
    if c == "revision":
        return {"revision": revision(data, a.project, a.source_map)}
    if c == "validate":
        return {"issues": validate(data)}
    if c == "preview":
        return {"files": generate(data)}
    if c == "generate":
        return {"files": list(stage(data, a.project, a.output))}
    if c == "build":
        return build(data, a.project, a.output, a.source_map, a.cancel)
    if c == "export-source":
        return export_source(data, a.project, a.output)


if __name__ == "__main__":
    try:
        print(dump(main()))
    except Exception as e:
        print(dump({"error": str(e)}))
        sys.exit(1)
