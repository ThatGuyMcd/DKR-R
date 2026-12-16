"""Gate for the rule that finds faces the game stretches into invisible walls.

**A curb is a low wall.** A steep strip three units tall - the height that put
invisible walls across a custom Starfish Island - is reported, and so is one
looking down. A tall wall and a flat floor are not.

**A sliver is caught by its sharpest corner**, and the threshold is the
author's: the same triangle passes at a looser setting.

**A triangle with no area is reported on its own**, never as a wall or a
sliver, because it has no plane to be either.

Run with any Python 3.8+; it does not need Blender.

    python tools/blender/tests/test_collision_risk.py
"""

from __future__ import annotations

import os
import sys

_HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(_HERE))

from track_lab import collision_risk as risk  # noqa: E402

FAILURES = []


def check(condition, message):
    if condition:
        print("  ok   %s" % message)
    else:
        print("  FAIL %s" % message)
        FAILURES.append(message)
    return condition


def test_low_walls():
    print("low walls")
    curb = ((0, 0, 0), (50, 0, 0), (50, 0, 3))
    check(risk.LOW_WALL in risk.triangle_risks(*curb),
          "a curb three units tall is a low wall")
    upside_down = ((0, 0, 3), (50, 0, 3), (50, 0, 0))
    check(risk.LOW_WALL in risk.triangle_risks(*upside_down),
          "and so is the same face wound the other way")
    house = ((0, 0, 0), (40, 0, 0), (40, 0, 60))
    check(risk.LOW_WALL not in risk.triangle_risks(*house),
          "a wall sixty units tall is not")
    check(risk.LOW_WALL in risk.triangle_risks(*house, max_wall_height=80.0),
          "unless the author raises the height")
    floor = ((0, 0, 0), (40, 0, 0), (0, 40, 0))
    check(risk.triangle_risks(*floor) == (),
          "a flat floor triangle is safe")
    ramp = ((0, 0, 0), (40, 0, 0), (0, 40, 2))
    check(risk.LOW_WALL not in risk.triangle_risks(*ramp),
          "a gentle ramp is not a wall however low")


def test_slivers():
    print("slivers")
    needle = ((0, 0, 0), (400, 0, 0), (200, 10, 0))
    angle = risk.smallest_angle(*needle)
    check(2.0 < angle < 3.5, "the needle's sharpest corner is ~2.9 degrees "
          "(got %.2f)" % angle)
    check(risk.SLIVER in risk.triangle_risks(*needle),
          "so it is a sliver at the default 5 degrees")
    check(risk.SLIVER not in risk.triangle_risks(*needle, min_angle=2.0),
          "and not at 2 degrees")
    equilateral = ((0, 0, 0), (10, 0, 0), (5, 8.660254, 0))
    check(abs(risk.smallest_angle(*equilateral) - 60.0) < 1e-3,
          "an equilateral triangle's corners are 60 degrees")


def test_degenerate():
    print("no area")
    line = ((0, 0, 0), (10, 0, 0), (30, 0, 0))
    check(risk.triangle_risks(*line) == (risk.DEGENERATE,),
          "corners in a line are reported as no area and nothing else")
    point = ((5, 5, 5), (5, 5, 5), (5, 5, 5))
    check(risk.triangle_risks(*point) == (risk.DEGENERATE,),
          "and so are three corners in one place")
    check(risk.smallest_angle(*point) == 0.0,
          "a collapsed triangle's sharpest corner is zero")


def test_find_risks():
    print("find_risks")
    triangles = [
        ((0, 0, 0), (40, 0, 0), (0, 40, 0)),        # floor
        ((0, 0, 0), (50, 0, 0), (50, 0, 3)),        # curb, also a sliver
        ((0, 0, 0), (10, 0, 0), (30, 0, 0)),        # no area
    ]
    found = dict(risk.find_risks(triangles))
    check(sorted(found) == [1, 2], "the curb and the line are found, the floor "
          "is not (got %r)" % sorted(found))
    check(set(found[1]) == {risk.LOW_WALL, risk.SLIVER},
          "the curb is both a low wall and a sliver")
    only_walls = dict(risk.find_risks(triangles, reasons=[risk.LOW_WALL]))
    check(sorted(only_walls) == [1] and only_walls[1] == (risk.LOW_WALL,),
          "asking for low walls only reports the curb, as a low wall only")


def main():
    test_low_walls()
    test_slivers()
    test_degenerate()
    test_find_risks()
    print()
    if FAILURES:
        print("FAIL: %d check(s)" % len(FAILURES))
        for line in FAILURES:
            print("  " + line)
        return 1
    print("PASS: collision risk")
    return 0


if __name__ == "__main__":
    sys.exit(main())
