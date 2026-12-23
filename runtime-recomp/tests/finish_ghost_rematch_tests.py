"""Play a Time Trial, verify its ghost, and race it using a private ROM and fresh profiles."""

import argparse
import json
from pathlib import Path
import re
import subprocess


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--runtime", type=Path, required=True)
    parser.add_argument("--rom", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    runtime, rom = args.runtime.resolve(strict=True), args.rom.resolve(strict=True)
    root = args.output.resolve()
    root.mkdir(parents=True, exist_ok=False)

    def play(stage, *options):
        profile = root / stage
        with (root / f"{stage}.log").open("wb") as log:
            subprocess.run(
                [runtime, "--rom", rom, "--config", profile, *options, "--timeout", "240"],
                cwd=runtime.parent,
                stdout=log,
                stderr=subprocess.STDOUT,
                timeout=260,
                check=True,
            )

    replay = root / "first.dkrreplay"
    play("record", "--self-test-time-trial", replay)
    # Keep the verified export away from the replay's portable ghost location.
    play("verify", "--verify-time-trial", replay, "--export-time-trial-ghost", root / "verified.dkrghost")
    play("rematch", "--self-test-time-trial", root / "second.dkrreplay", "--time-trial-ghost", replay)
    check_results(root)


def check_results(root):
    replay = root / "first.dkrreplay"
    evidence = replay.read_bytes()
    size = int.from_bytes(evidence[8:12], "little")
    manifest = json.loads(evidence[12 : 12 + size])
    frame_count = manifest["finishTick"]
    graphics = manifest["graphics"]
    assert graphics["version"] == 1 and graphics["width"] > 0 and graphics["height"] > 0
    assert 0 <= graphics["aspect"] <= 8 and 1 <= graphics["water"] <= 5
    assert len(graphics) == 22 and all(type(value) is int for value in graphics.values())
    assert "Replay graphics v1 restored" in (root / "verify/logs/runtime.log").read_text(errors="replace")

    local = (root / "first.dkrreplay.local-ghost").read_bytes()
    portable = (root / "verified.dkrghost").read_bytes()
    assert local.startswith(b"DKRGHOST1") and portable.startswith(b"DKRPGH01")
    pose_bytes = frame_count * 20
    assert pose_bytes > 0 and len(portable) == 136 + pose_bytes
    assert local[-pose_bytes:] == portable[136:]

    # Ghost selection precedes the handoff from stderr to the persistent runtime log.
    log = (root / "rematch.log").read_text(errors="replace") + (root / "rematch/logs/runtime.log").read_text(
        errors="replace"
    )
    assert f"[ghost] loaded {frame_count} cached updates" in log
    assert re.search(r"\[time-trial\] PASS update=\d+ .*Run recorded\.", log)
    assert "Finish, laps and gameplay checkpoints verified." not in log
    objects = re.findall(r"\[ghost\] update=\d+ sample=\d+ object=([\da-f]+) player=([\da-f]+)", log)
    assert any(int(ghost, 16) and int(player, 16) and ghost != player for ghost, player in objects)
    assert json.loads((root / "second.dkrreplay.json").read_text())["ghostTicks"] == manifest["clockTicks"]
    print(f"Verified {frame_count} ghost poses and finished a rematch on US ROM {manifest['rom']}.")


if __name__ == "__main__":
    main()
