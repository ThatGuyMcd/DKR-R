"""Faces the game will stretch into invisible walls.

The game decides whether a racer hit a triangle by testing the point against
the triangle's three edge planes, each with four units of slack
(``resolve_collisions``, ``src/hasm/collision.c``). Two shapes of triangle turn
that slack into collision far outside the triangle:

* **A low wall.** A strip a few units tall - a curb, a step, the side of a
  pavement - has corners closer together than the three units the exporter
  treats as one point when it pairs each edge with its neighbour
  (``level_model_layout.EDGE_TOLERANCE``). The bottom edge gets paired with the
  top of the pavement, its edge plane comes out leaning the wrong way, and the
  wall reaches across the road with no end. On a custom Starfish Island these
  made 94 of the 105 unbounded walls.
* **A sliver.** At a corner of angle ``a`` the four units of slack push the
  corner out by ``4 / sin(a / 2)``: about 90 units at 5 degrees, 900 at half a
  degree. A long thin wall becomes a much longer one.

A triangle with no area has no plane at all and is listed as well, because it
says the mesh is not what its author thinks.

Everything here is pure Python on Blender-space (Z-up) corners, so the rule is
tested without Blender. Only faces that collide matter: a face marked No
Collision is never a candidate, which is why marking one is the fix.
"""

from __future__ import annotations

import math
from typing import Iterable, Sequence, Tuple

#: ``resolve_collisions`` treats a triangle whose normal has less than this
#: upward component as a wall: it stops the racer instead of lifting it.
WALL_NORMAL = 0.45

#: Default height under which a wall counts as low. One unit above the
#: exporter's three-unit corner tolerance, so a wall that tall is caught too.
LOW_WALL_HEIGHT = 4.0

#: Default smallest corner angle, in degrees, before a triangle is a sliver.
SLIVER_ANGLE = 5.0

#: Twice an area below this is no area: the corners are in a line.
_ZERO = 1e-6

LOW_WALL = "low_wall"
SLIVER = "sliver"
DEGENERATE = "degenerate"
REASONS = (LOW_WALL, SLIVER, DEGENERATE)

Vector = Sequence[float]


def _sub(a: Vector, b: Vector) -> Tuple[float, float, float]:
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def _cross(a: Vector, b: Vector) -> Tuple[float, float, float]:
    return (a[1] * b[2] - a[2] * b[1],
            a[2] * b[0] - a[0] * b[2],
            a[0] * b[1] - a[1] * b[0])


def _length(a: Vector) -> float:
    return math.sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2])


def smallest_angle(a: Vector, b: Vector, c: Vector) -> float:
    """The triangle's sharpest corner, in degrees. Zero for a collapsed one."""
    corners = (a, b, c)
    angles = []
    for index in range(3):
        here = corners[index]
        one = _sub(corners[(index + 1) % 3], here)
        two = _sub(corners[(index + 2) % 3], here)
        lengths = _length(one) * _length(two)
        if lengths <= 0.0:
            return 0.0
        cosine = (one[0] * two[0] + one[1] * two[1] + one[2] * two[2]) / lengths
        angles.append(math.degrees(math.acos(max(-1.0, min(1.0, cosine)))))
    return min(angles)


def triangle_risks(a: Vector, b: Vector, c: Vector,
                   max_wall_height: float = LOW_WALL_HEIGHT,
                   min_angle: float = SLIVER_ANGLE) -> Tuple[str, ...]:
    """Why this triangle, if it collides, can become an invisible wall.

    ``a``, ``b`` and ``c`` are Blender-space corners, Z up, in game units. The
    answer is a tuple drawn from :data:`REASONS`, empty for a safe triangle.
    """
    normal = _cross(_sub(b, a), _sub(c, a))
    doubled_area = _length(normal)
    if doubled_area < _ZERO:
        return (DEGENERATE,)

    reasons = []
    upward = normal[2] / doubled_area
    height = max(a[2], b[2], c[2]) - min(a[2], b[2], c[2])
    # Steep both ways: a face looking down is just as much a wall, but a flat
    # ceiling has no height and is not what this is about.
    if abs(upward) < WALL_NORMAL and height <= max_wall_height:
        reasons.append(LOW_WALL)
    if smallest_angle(a, b, c) < min_angle:
        reasons.append(SLIVER)
    return tuple(reasons)


def find_risks(triangles: Iterable[Tuple[Vector, Vector, Vector]],
               max_wall_height: float = LOW_WALL_HEIGHT,
               min_angle: float = SLIVER_ANGLE,
               reasons: Iterable[str] = REASONS):
    """``[(index, reasons), ...]`` for every triangle with a wanted reason."""
    wanted = set(reasons)
    found = []
    for index, (a, b, c) in enumerate(triangles):
        hits = tuple(reason for reason in triangle_risks(
            a, b, c, max_wall_height, min_angle) if reason in wanted)
        if hits:
            found.append((index, hits))
    return found
