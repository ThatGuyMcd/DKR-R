"""Local client for DKR-R Agent Mode. Paste the invitation only at the hidden prompt."""

import argparse
import getpass
import json
import os
import re
import secrets
import socket
import sys


class Client:
    def __init__(self, ticket):
        if not re.fullmatch(r"[0-9a-f]{32}\.[0-9a-f]{32}", ticket):
            raise ValueError("Copy a fresh invitation from the editor.")
        address, key = ticket.split(".")
        name = "dkrr-lab-" + address
        if os.name == "nt":
            self.channel = open("\\\\.\\pipe\\" + name, "r+b", buffering=0)
            self.send, self.receive = self.channel.write, self.channel.read
        else:
            self.channel = socket.socket(socket.AF_UNIX, socket.SOCK_SEQPACKET)
            self.channel.settimeout(100)
            self.channel.connect("\0" + name)
            self.send, self.receive = self.channel.send, self.channel.recv
        code = 100000 + secrets.randbelow(900000)
        print(f"Compare {code} in the open editor before choosing Allow edits.", file=sys.stderr, flush=True)
        self.state = self.exchange({"v": 1, "key": key, "code": code})
        if self.state["status"] != "ready":
            raise ValueError("Pairing failed.")

    def exchange(self, data):
        raw = json.dumps(data, allow_nan=False).encode()
        if len(raw) > 4096 or self.send(raw) != len(raw):
            raise ValueError("Command too large or incomplete.")
        result = self.receive(4096)
        if not result:
            raise ConnectionError("Session ended.")
        return json.loads(result)

    def request(self, action, args=None):
        old = self.state
        next_step = old["step"] + 1
        reply = self.exchange(
            {
                "v": 1,
                "project": old["project"],
                "editor": old["editor"],
                "step": next_step,
                "revision": old["revision"],
                "action": action,
                "args": {} if args is None else args,
            }
        )
        if reply["project"] != old["project"] or reply["step"] != next_step or reply["editor"] != old["editor"]:
            raise ValueError("Unexpected reply.")
        self.state = reply
        return reply


def graph_demo(run, snap):
    # Start only from the editor's empty SDK draft. Never replace an authored graph.
    if snap["nodes"] != 1 or snap["graphs"] != 1 or snap["edges"] or snap["settingCount"] or snap["variables"]:
        raise ValueError("Use a new Start from scratch project for this demo.")
    event = run("snapshot", {"collection": "nodes", "index": 0})
    if event["type"] != "boot" or event["id"] != "event":
        raise ValueError("Choose Start from scratch.")
    run("node.remove", {"id": "event"})
    run("setting.add", {"id": "bananas", "min": 0, "max": 10, "value": 7})
    for kind, x, y in [
        ("race_setup", 35, 80),
        ("race_scene", 35, 240),
        ("branch", 280, 80),
        ("racers", 520, 80),
        ("setting", 280, 320),
        ("set_bananas", 765, 80),
    ]:
        run("node.add", {"type": kind, "x": x, "y": y})
    run("node.param", {"id": "setting", "key": "setting", "value": "bananas"})
    run("node.param", {"id": "racers", "key": "filter", "value": "Human players"})
    for source, out, target, pin in [
        ("race_setup", "next", "branch", "in"),
        ("race_scene", "value", "branch", "condition"),
        ("branch", "true", "racers", "in"),
        ("racers", "body", "set_bananas", "in"),
        ("racers", "racer", "set_bananas", "racer"),
        ("setting", "value", "set_bananas", "amount"),
    ]:
        run("wire.connect", {"from": source, "out": out, "to": target, "in": pin})


def scenery_demo(run, snap):
    if not snap["points"] or snap["copies"]:
        raise ValueError("Use a new First lap track for this demo.")
    point = run("snapshot", {"collection": "points", "index": 0})
    x, y, z = point["position"]
    x += point["width"] * 0.5 + 220
    first = run("scene.place", {"starter": snap["starters"].index("Palm"), "position": [x, y, z]})["selected"]
    run("scene.edit", {"index": first, "rotation": [0, 35, 0], "scale": [1.35, 1.35, 1.35]})
    run("scene.duplicate", {"index": first, "position": [x, y, z + 320]})
    run("scene.place", {"starter": snap["starters"].index("Boulder"), "position": [x - 90, y, z + 160]})
    run("scene.edit", {"index": 2, "scale": [1.5, 1.1, 1.5]})


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--stdin", action="store_true", help="Receive the ticket from a private pipe.")
    parser.add_argument("--demo", action="store_true", help="Change one setting or road point, undo and redo.")
    parser.add_argument(
        "--build-demo", action="store_true", help="Construct a graph or landscape in a fresh draft. No compilation."
    )
    opts = parser.parse_args()
    if opts.stdin and sys.stdin.isatty():
        parser.error("Use the hidden prompt at a terminal.")
    client = Client((sys.stdin.readline() if opts.stdin else getpass.getpass("Invitation: ")).strip())

    def run(action, args=None):
        reply = client.request(action, args)
        print(json.dumps(reply), flush=True)
        if (opts.demo or opts.build_demo) and reply["status"] == "rejected":
            raise ValueError(reply["reason"])
        return reply.get("snapshot")

    try:
        snap = run("discover")
        if opts.demo or opts.build_demo:
            if opts.build_demo:
                demo = graph_demo if client.state["editor"] == "cmc" else scenery_demo
                demo(run, snap)
            elif client.state["editor"] == "track" and "track.nudge" in snap["actions"]:
                run("track.nudge", {"point": snap["point"], "axis": "y", "delta": 80 if snap["y"] <= 29920 else -80})
            elif snap.get("settings"):
                s = snap["settings"][0]
                value = (
                    7
                    if s["min"] <= 7 <= s["max"] and s["value"] != 7
                    else s["min"]
                    if s["value"] != s["min"]
                    else s["max"]
                )
                run("cmc.setting", {"index": s["index"], "value": value})
            else:
                raise ValueError("Open an editable route or a graph with a numeric option.")
            run("undo")
            run("redo")
            print("Review the draft in the editor. Take Over to finish.", file=sys.stderr, flush=True)
            client.receive(4096)
        else:
            for line in sys.stdin:
                command = json.loads(line)
                run(command["action"], command.get("args"))
    finally:
        client.channel.close()


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, KeyError, TypeError) as exc:
        sys.exit(str(exc))
