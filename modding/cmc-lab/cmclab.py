#!/usr/bin/env python3
"""CMC Lab headless interface. Both desktop and fallback use this engine."""
import argparse,json,sys
from pathlib import Path
from engine.model import read_json,save,new_project,templates,make_node,dump
from engine.catalog import N
from engine.compiler import validate,generate
from engine.service import doctor,pin,build,stage,export_source,inspect,export_package
def main():
    p=argparse.ArgumentParser(description=__doc__);s=p.add_subparsers(dest="command",required=True)
    s.add_parser("catalog");s.add_parser("doctor")
    x=s.add_parser("pin")
    for k in ("clang","lld","modtool"):x.add_argument(k)
    x=s.add_parser("new");x.add_argument("template");x.add_argument("--name");x.add_argument("--output")
    for c in ("validate","preview","generate","build","export-source"):
        x=s.add_parser(c);x.add_argument("project")
        if c in ("generate","build","export-source"):x.add_argument("output")
        if c=="build":x.add_argument("--source-map",action="store_true")
    x=s.add_parser("inspect");x.add_argument("nrm")
    x=s.add_parser("export-package");x.add_argument("receipt");x.add_argument("output")
    a=p.parse_args();c=a.command
    if c=="catalog":return {"nodes":list(N.values()),"templates":templates()}
    if c=="doctor":return doctor()
    if c=="pin":return pin(a.clang,a.lld,a.modtool)
    if c=="new":
        r=new_project(a.template,a.name)
        if a.output:save(a.output,r)
        return r
    if c=="inspect":return inspect(a.nrm)
    if c=="export-package":return export_package(a.receipt,a.output)
    data=read_json(a.project)
    if c=="validate":return {"issues":validate(data)}
    if c=="preview":return {"files":generate(data)}
    if c=="generate":return {"files":list(stage(data,a.project,a.output))}
    if c=="build":return build(data,a.project,a.output,a.source_map)
    if c=="export-source":return export_source(data,a.project,a.output)
if __name__=="__main__":
    try:print(dump(main()))
    except Exception as e:print(dump({"error":str(e)}));sys.exit(1)
