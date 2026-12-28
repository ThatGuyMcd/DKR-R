"""Author original low-poly scenery and pickup meshes for the visual asset loader.

Run explicitly to write the optional art pack. No game image or asset dump
is read. Measurements are the sprite envelopes in native model units.
"""

import hashlib
import json
from math import atan2, cos, exp, hypot, pi, sin, tau
from pathlib import Path
import struct
import sys
import zlib

ROOT = Path(__file__).resolve().parent
sys.path.insert(0, str(ROOT.parents[1]))
import visual_assets as sdk  # noqa: E402


def rgb(hex_value):
    return tuple(bytes.fromhex(hex_value))


def tint(c, gain, light=0):
    return tuple(max(0, min(255, round(v * gain + light))) for v in c)


def paint(pixel, width=64, height=32):
    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data))

    rows = bytearray()
    for y in range(height):
        rows.append(0)
        for x in range(width):
            rows.extend(pixel(x / (width - 1), y / (height - 1)))
            rows.append(255)
    header = struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b"")


def star(x, y):
    angle = (atan2(x, y) + pi / 5) % (tau / 5) - pi / 5
    return hypot(x, y) * (cos(angle) + 2.14 * abs(sin(angle))) < 1


def balloon_art(name):
    colours = {
        "BOOST": "1235ea",
        "MISSLE": "ff221a",
        "TRAP": "26cf24",
        "SHIELD": "cf12dd",
        "MAGNET": "ff4642",
        "GOLD": "ffc12c",
        "SILVER": "c4edf7",
    }
    base = rgb(colours[name])
    stripes = list(map(rgb, ("28d8ff", "2d45f7", "ff2534", "ffda19", "32e23e", "0794c1")))

    def texel(u, v):
        a, b = tau * u, pi * v
        x, y, z = sin(a) * sin(b), cos(b), cos(a) * sin(b)
        c = base
        if name == "MAGNET":
            wave = v - 0.055 * sin(5 * a)
            c = stripes[min(5, max(0, int(6 * wave)))]
        elif name == "GOLD":
            zig = abs((u * 8) % 1 - 0.5) * 2
            if abs(v - 0.51 - 0.15 * (zig - 0.5)) < 0.047 or abs(v - 0.35) < 0.072 * max(0, 1 - 1.6 * zig):
                c = rgb("3427bd")
        elif name == "SILVER":
            q = int(v * 10)
            c = tint(base, 0.65 + 0.31 * ((int(u * 20 + q * 0.5) + q) % 2), 20 + 36 * sin(5 * a + b * 3))
        else:
            # Two staggered rows leave enough room to read the colour at race speed.
            for row, center in enumerate((0.39, 0.685)):
                dx = ((u * 4 + row * 0.5 + 0.21) % 1 - 0.5) / 0.455
                dy = (center - v) / 0.218
                if star(dx, dy):
                    c = rgb("ffe724")
                    break
        diffuse = 0.91 + 0.16 * y - 0.15 * x + 0.07 * z
        shine = max(0, -0.44 * x + 0.58 * y + 0.68 * z) ** 23
        rim = max(0, 0.76 * x + 0.32 * y - 0.56 * z) ** 22
        return tint(c, diffuse, 267 * shine + 128 * rim + 26 * max(0, -y))

    return paint(texel, 256, 128), base


def foliage_art(u, v, pine):
    # Periodic, staggered tips around each ring. Keep veins broad enough
    # to survive mip filtering when several crowns share the screen.
    rows = 2 if pine else 4
    angle = (6 if pine else 9) * u
    light = 0.0
    for row in range(rows):
        x = 2 * ((angle + row * 0.5) % 1) - 1
        tip = (row + 1.32 - abs(x) ** 1.5 * 0.55) / rows
        if v < tip:
            t = min(1.0, (tip - v) * rows)
            light = 0.35 + 0.64 * (1 - abs(x)) + 0.27 * sin(pi * t) - 0.31 * t
            light += 0.21 * exp(-120 * x * x)
            break
    gloss = 27 * exp(-80 * (v - 0.32) ** 2) * max(0, 1 - abs(x))
    return tint(rgb("75d019" if pine else "92e928"), max(0.21, light) * (1.19 - 0.45 * v), gloss)


class Model:
    def __init__(self):
        self.groups = {}

    def add(self, mat, points, indices):
        verts, faces = self.groups.setdefault(mat, ([], []))
        off = len(verts)
        verts.extend(points)
        faces.extend(off + i for i in indices)

    def lathe(self, mat, center, rings, sides, scallop=0):
        x, y, z = center
        points = []
        faces = []
        prev = 0
        for j, (r, h, v) in enumerate(rings):
            start = len(points)
            for i in range(sides + 1):
                u = i / sides
                a = u * tau
                depth = 1 - scallop * (i % 2)
                points.append(
                    (x + r * sin(a) * depth, y + h, z + r * cos(a) * depth, u, v, round(225 - 23 * sin(a) + 7 * cos(a)))
                )
                if j and i:
                    p, q = prev + i - 1, start + i - 1
                    if rings[j - 1][0]:
                        faces.extend((p, p + 1, q))
                    if r:
                        faces.extend((q, p + 1, q + 1))
            prev = start
        self.add(mat, points, faces)

    def bead(self, mat, center, size, sides=5):
        self.lathe(
            mat,
            center,
            [(0, size, 0), (size * 0.92, size * 0.28, 0.36), (size * 0.83, -size * 0.53, 0.72), (0, -size, 1)],
            sides,
        )

    def leaf(self, mat, base, a, width, length, rise, droop, segments):
        points = []
        faces = []
        for j in range(segments + 1):
            t = j / segments
            reach = length * t
            half = width * (0.065 + 0.94 * sin(pi * t) ** 0.72)
            for k in (-1, 0, 1):
                across = k * half + 0.05 * length * sin(t * pi)
                y = rise * t + droop * 4 * t * (1 - t) + (0.32 * half if k == 0 else 0)
                x = base[0] + reach * cos(a) - across * sin(a)
                z = base[2] + reach * sin(a) + across * cos(a)
                points.append((x, base[1] + y, z, (k + 1) * 0.5, t, int(190 + 50 * t - 10 * k)))
                if k != -1 and j:
                    q = len(points) - 1
                    faces.extend((q - 4, q - 3, q - 1, q - 1, q - 3, q))
        self.add(mat, points, faces)


def balloon(name, far):
    m = Model()
    n = 8 if far else 12
    metal = name in ("GOLD", "SILVER")
    top = 71 if name in ("BOOST", "GOLD", "SILVER") else 73
    h = 46
    # Split just the UV seam, repeat the first sample at one full turn.
    rings = []
    for j in range(7 if far else 9):
        t = j / (6 if far else 8)
        r = 19.7 * sin(pi * t) * (1 + 0.15 * cos(pi * t)) if 0 < t < 1 else 0
        rings.append((r, h * (cos(pi * t) - 1) * 0.5, t))
    m.lathe(name, (1, top, 0), rings, n)
    m.lathe(
        name + "-tie",
        (1, top - h + 1, 0),
        [(0, 0.6, 0), (2, 0, 0.2), (1.1, -1.6, 0.6), (3.2, -3.6, 0.9), (0, -3.6, 1)],
        5,
    )
    if not metal:
        # A thin three-sided curved cord, visible from all directions.
        for j in range(4):
            a, b = sin(j * 2.4), sin((j + 1) * 2.4)
            pts = []
            for k, offset in enumerate((a, b)):
                for i in range(3):
                    pts.append(
                        (
                            1 + offset + 0.52 * cos(tau * i / 3),
                            top - h - 2.6 - 5 * (j + k),
                            0.52 * sin(tau * i / 3),
                            0.5,
                            0.5,
                            229,
                        )
                    )
            m.add(
                "string",
                pts,
                [v for i in range(3) for v in (i, (i + 1) % 3, i + 3, i + 3, (i + 1) % 3, 3 + (i + 1) % 3)],
            )
    return m


# Original draw envelopes. Crown-only sprites already sit on a level trunk.
PLANTS = {
    "BEACHTREE": (-6, 116, 33),
    "PALMTREETOP": (-10, 63, 62),
    "PALMTREETOPCHEA": (-23, 14, 35),
    "PALMPLANT": (2, 68, 43),
    "BLUEBERRYBUSH": (0, 112, 59),
    "FIRTREE": (-3, 107, 37),
    "RUBBERTREE": (-3, 114, 43),
    "SMARTIETREE": (-5, 115, 41),
}


def plant(name, far):
    m = Model()
    foot, top, r = PLANTS[name]
    h = top - foot
    n = 6 if far else 8
    if name in ("RUBBERTREE", "SMARTIETREE", "FIRTREE", "BEACHTREE"):
        m.lathe("bark", (0, foot, 0), [(r * 0.105, 0, 1), (r * 0.081, h * 0.4, 0.5), (r * 0.059, h * 0.78, 0)], n)
    if name == "FIRTREE":
        for j in range(3):
            y = foot + h * (0.17 + 0.213 * j)
            width = r * (1 - 0.21 * j)
            m.lathe(
                "pine",
                (0, y, 0),
                [(0, min(0.41 * h, top - y), 0), (width * 0.52, 0.16 * h, 0.54), (width, 0, 0.95), (0, 1, 1)],
                8 if far else 12,
                0.22,
            )
    elif name in ("RUBBERTREE", "SMARTIETREE"):
        for j in range(5):
            a = tau * j / 5
            m.bead("crown", (0.50 * r * cos(a), top - 0.94 * r, 0.5 * r * sin(a)), 0.55 * r, 4 if far else 6)
        m.bead("crown", (0, top - 0.63 * r, 0), 0.63 * r, 6)
    elif name in ("BLUEBERRYBUSH", "PALMPLANT"):
        for row, (count, reach, rise, arch) in enumerate(
            ((7, 0.98, 0.08, 0.32), (6, 0.77, 0.42, 0.39), (4, 0.33, 0.98, 0.08))
        ):
            for i in range(count):
                a = tau * i / count + row * 1.53
                m.leaf(
                    "leaf",
                    (0, foot, 0),
                    a,
                    r * (0.18 if row == 0 else 0.155),
                    reach * r,
                    rise * h,
                    arch * h,
                    2 if far else 3,
                )
        if name == "BLUEBERRYBUSH":
            for i in range(5):
                a = tau * i / 5
                m.bead(
                    "berry",
                    (0.29 * r * cos(a), foot + h * (0.67 + 0.057 * sin(2 * a)), 0.29 * r * sin(a)),
                    r * 0.13,
                    4 if far else 5,
                )
    else:
        depth = h * 0.51 if name == "BEACHTREE" else h
        base = top - depth * 0.57
        for row, (count, reach, rise, bend) in enumerate(
            ((7, 0.97, -0.35, 0.29), (6, 0.90, 0.09, 0.21), (4, 0.38, 0.55, 0.08))
        ):
            for i in range(count):
                a = tau * (i + row * 0.57) / count
                m.leaf("leaf", (0, base, 0), a, r * 0.208, reach * r, rise * depth, bend * depth, 2 if far else 3)
        for i in range(3):
            a = tau * i / 3
            m.bead("fruit", (0.15 * r * cos(a), base - 0.07 * depth, 0.15 * r * sin(a)), 0.15 * r, 4 if far else 5)
    return m


WINTER = {"ALPINESNOWTREE": 38, "SKINNYSNOWTREE": 31, "RUBBERSNOWTREE": 37, "XMASTREE": 37}
OBJECTS = (
    "BUOY",
    "BANANA",
    "SNOWMAN",
    "SNOWMANTOPHAT",
    "BELL",
    "BOMB",
    "LAMPPOST",
    "WHITEBUTTERCUP",
    "YELLOWBUTTERCUP",
    "BLUEBUTTERCUP",
    "YELLOWBELLFLOWER",
    "WATERLILY",
)


def winter_tree(name, far):
    m = Model()
    r = WINTER[name]
    n = 6 if far else 8 if name == "XMASTREE" else 10
    m.lathe("bark", (0, -4, 0), [(3, 80, 0), (5, 0, 1)], n)
    if name == "RUBBERSNOWTREE":
        for i in range(5):
            a = tau * i / 5
            m.bead("crown", (18 * cos(a), 76, 18 * sin(a)), 21, n // 2)
            m.bead("frost", (18 * cos(a), 85, 18 * sin(a)), 20, n // 2)
        m.bead("frost", (0, 94, 0), 21, n)
        return m
    festive = name == "XMASTREE"
    for j in range(3):
        y = 14 + 25 * j
        w = r * (1 - 0.21 * j)
        h = (39 if festive else 50) if j == 2 else 42
        m.lathe("pine", (0, y, 0), [(0, h, 0), (w * 0.5, 15, 0.55), (w, 0, 1), (0, 1, 1)], n, 0.14)
        if festive:
            for i in range(4 if far else 5):
                a = tau * i / (4 if far else 5) + j
                m.bead(("scarlet", "gold", "berry")[(i + j) % 3], (0.75 * w * sin(a), y + 5, 0.75 * w * cos(a)), 3.2, 3)
        else:
            m.lathe("frost", (0, y + 1, 0), [(0, h, 0), (w * 0.57, 16, 0.6), (0.8 * w, 9, 1), (0, 12, 1)], n, 0.12)
    if festive:
        # Two-sided raised star with a visible ridge.
        points = [(0, 106, z, 0.5, 0.5, 255) for z in (-3, 3)]
        faces = []
        for i in range(10):
            a, radius = i * pi / 5, 7 if i % 2 == 0 else 3.5
            points.append((radius * sin(a), 106 + radius * cos(a), 0, 0.5, i % 2, 240 if i % 2 else 210))
            j = 2 + (i + 1) % 10
            faces.extend((0, 2 + i, j, 1, j, 2 + i))
        m.add("gold", points, faces)
    return m


def buoy_paint(u, v):
    # The eyes and mouth follow the sphere instead of floating on a flat card.
    angle = tau * u
    x, y, z = sin(angle) * sin(pi * v), cos(pi * v), cos(angle) * sin(pi * v)
    shade = 0.92 + 0.19 * y - 0.1 * x
    gleam = 125 * exp(-65 * ((x + 0.47) ** 2 + (y - 0.67) ** 2))
    orange = tint(rgb("ff810c"), shade, gleam)
    if z < 0:
        return orange
    if ((abs(x) - 0.26) / 0.094) ** 2 + ((y - 0.2) / 0.216) ** 2 < 1:
        return rgb("fff7d7") if hypot(abs(x) - 0.28, y - 0.295) < 0.041 else rgb("24151b")
    if (abs(x) <= 0.59 and abs(y + 0.456 - 0.92 * x * x) < 0.057) or hypot(abs(x) - 0.59, y + 0.136) < 0.058:
        return rgb("34131b")
    return orange


def prop(name, far):
    m = Model()
    n = 5 if far else 7 if name.startswith("SNOWMAN") else 10

    def turn(mat, *rings):
        m.lathe(mat, (0, 0, 0), [(r, h, i / (len(rings) - 1)) for i, (r, h) in enumerate(rings)], n)

    if name == "BANANA":
        # A curved, ridged fruit. Keep the stem and tip in the sprite envelope.
        path = [(-8, 58, 1), (-4, 52, 2), (-3, 47, 3), (3, 39, 6), (5, 31, 7), (3, 23, 6), (-4, 16, 4), (-12, 11, 1)]
        for j, (x, y, r) in enumerate(path[:-1]):
            points, faces = [], []
            for k in (j, j + 1):
                x, y, r = path[k]
                left, right = path[max(0, k - 1)], path[min(k + 1, len(path) - 1)]
                dx, dy = right[0] - left[0], right[1] - left[1]
                for i in range(n + 1):
                    a = tau * i / n
                    t = r * cos(a) / hypot(dx, dy)
                    points.append((x - dy * t, y + dx * t, r * sin(a), i / n, k / 7, round(223 + 27 * cos(a))))
                    if k != j and i:
                        faces.extend((i - 1, i, n + i, n + i, i, n + 1 + i))
            m.add("bark" if j == 0 else "peel", points, faces)
        m.bead("bark", (-12, 11, 0), 1.6, 4)
    elif name == "BUOY":
        bands = 6 if far else 10
        rings = [
            (15 * sin(pi * j / bands) if 0 < j < bands else 0, 15 * cos(pi * j / bands), j / bands)
            for j in range(bands + 1)
        ]
        m.lathe("buoy", (-0.5, 3, 0), rings, 10 if far else 16)
    elif name.startswith("SNOWMAN"):
        m.bead("frost", (0, 30, 0), 30, n)
        m.bead("frost", (0, 64, 0), 23, n)
        m.bead("frost", (0, 88, 0), 18, n)
        turn("scarlet", (14, 78), (20, 74), (19, 69))
        for side in (-1, 1):
            m.bead("coal", (side * 6, 92, 15), 2, 4)
            m.bead("scarlet", (side * 23, 60, 0), 7, 4)
        for y in (61, 51):
            m.bead("coal", (0, y, 21), 2, 4)
        m.bead("fruit", (0, 86, 18), 4, 5)
        if name.endswith("TOPHAT"):
            turn("coal", (0, 114), (13, 114), (12, 99), (21, 99), (21, 97), (0, 97))
            turn("scarlet", (12.6, 104), (12.3, 100))
    elif name == "BELL":
        turn("gold", (0, 12), (3, 12), (4, 8), (9, 6), (11, -3), (15, -9), (13, -10), (0, 3))
        m.bead("gold", (0, -11, 0), 4, n)
    elif name == "BOMB":
        m.bead("coal", (0, 7, 0), 17, n)
        turn("bark", (2, 30), (2, 22))
        m.bead("fruit", (0, 29, 0), 3, 5)
    elif name == "LAMPPOST":
        turn("coal", (0, 86), (3, 86), (3, 14), (7, 8), (7, 1), (0, 1))
        turn("gold", (11, 104), (7, 85))
        turn("coal", (0, 114), (15, 103), (0, 103))
        turn("coal", (9, 86), (5, 82))
    else:
        lily = name == "WATERLILY"
        if lily:
            turn("pine", (0, 21), (26, 19), (24, 16), (0, 16))
        else:
            turn("pine", (1.5, 39), (2, 0))
            for angle in (0, pi):
                m.leaf("leaf", (0, 9, 0), angle, 6, 21, 15, 4, 3)
        mat = "frost" if name.startswith("WHITE") or lily else "berry" if name.startswith("BLUE") else "gold"
        y = 20 if lily else 39
        if name == "YELLOWBELLFLOWER":
            turn("gold", (17, 55), (10, 46), (6, 37), (0, 34))
            turn("fruit", (0, 38), (7, 46), (16, 55))
            for i in range(5):
                m.leaf(mat, (0, 45, 0), tau * i / 5, 7, 24, 8, 5, 2 if far else 4)
            m.bead("fruit", (0, 50, 0), 4, 5)
            return m
        for i in range(6):
            m.leaf(mat, (0, y, 0), tau * i / 6, 9, 25, 22 if lily else 10, 3, 3 if far else 5)
        m.bead("fruit", (0, y + 5, 0), 8, n)
    return m


EXTRAS = (
    "EGG",
    "BALLOONSTRING",
    "SPACETREE",
    "SILVERCOIN",
    "CHECKPOINTFLAG",
    "REEDNOLEAF",
    "REEDLEAVES",
    "READONELEAF",
)


def shell_art(u, v):
    a, b = tau * u, pi * v
    x, y, z = sin(a) * sin(b), cos(b), cos(a) * sin(b)
    col = rgb("eab6ff")
    for i in range(14):
        latitude = 0.53 + i // 5 * 0.92
        longitude = (i % 5 + 0.6 * (i // 5)) * tau / 5
        dot = y * cos(latitude) + sin(latitude) * (x * sin(longitude) + z * cos(longitude))
        if dot > (0.965 if i % 3 else 0.938):
            col = rgb("42d6fb" if i % 2 else "9876ea")
            break
    return tint(col, 0.84 + 0.18 * y - 0.08 * x, 120 * exp(-32 * ((y - 0.43) ** 2 + (x + 0.42) ** 2)) * max(z, 0))


def extras(name, far):
    m = Model()
    n = 6 if far else 10
    if name == "EGG":
        rings = []
        for j in range(n + 1):
            v = j / n
            radius = 15.2 * sin(pi * v) * (1 - 0.19 * cos(pi * v)) if 0 < j < n else 0
            rings.append((radius, 19 * cos(pi * v), v))
        m.lathe("shell", (0, 0, 0), rings, 10 if far else 16)
    elif name == "SILVERCOIN":
        # Recessed faces, a raised lip and a separate fluted cylindrical edge.
        count = 12 if far else 22
        for side in (-1, 1):
            verts = [(0, 23, side * 2.3, 0.5, 0.5, 255)]
            faces = []
            for i in range(count + 1):
                a = tau * i / count
                x, y = 15.3 * cos(a), 15.3 * sin(a)
                verts.append((x, 23 + y, side * 2.3, 0.5 + side * x / 39, 0.5 - y / 36, 255))
                if i:
                    faces.extend((0, i, i + 1))
            m.add("stock-coin-face", verts, faces)
        verts, faces = [], []
        for row, (r, z) in enumerate(((15, -2.3), (16, -3.1), (18, -2), (18, 2), (16, 3.1), (15, 2.3))):
            for i in range(count + 1):
                a = tau * i / count
                verts.append((r * cos(a), 23 + r * sin(a), z, i / count, row / 5, round(207 + 40 * sin(a))))
                if row and i:
                    j = len(verts) - 1
                    faces.extend((j - count - 2, j - count - 1, j, j - count - 2, j, j - 1))
        m.add("edge", verts, faces)
    elif name == "CHECKPOINTFLAG":
        m.lathe("gold", (-13.5, 5, 0), [(0, 35, 0), (1, 35, 0.1), (1, 0, 1)], n)
        m.bead("gold", (-13.5, 39, 0), 1.65, n)
        verts, faces = [], []
        steps = 6 if far else 12
        for j in range(5):
            for i in range(steps + 1):
                u, v = i / steps, j / 4
                wave = sin(tau * (u - 0.075 * v))
                verts.append(
                    (
                        -13 + 36 * u,
                        37 - 26 * v - 4 * u + 1.35 * wave,
                        4.8 * wave,
                        (4 + 28 * u) / 39,
                        (5 + 26 * v) / 36,
                        round(212 + 39 * cos(tau * u)),
                    )
                )
                if i and j:
                    k = len(verts) - 1
                    faces.extend((k - steps - 2, k - steps - 1, k, k - steps - 2, k, k - 1))
        m.add("stock-checkpoint-flag", verts, faces)
    elif name == "BALLOONSTRING":
        points, faces = [], []
        for j in range(n + 1):
            t = j / n
            for i in range(5):
                a = tau * i / 4
                points.append((1.8 * sin(tau * t) + 0.52 * cos(a), 1 - 30 * t, 0.52 * sin(a), i / 4, t, 218))
                if i and j:
                    k = len(points) - 1
                    faces.extend((k - 6, k - 5, k, k - 6, k, k - 1))
        m.add("string", points, faces)
    elif name == "SPACETREE":
        # The odd half-width crown sits to the left of its anchor on the level trunk.
        cx = -31
        m.lathe("jade", (cx, 58, 0), [(2, 42, 0), (3, 10, 0.7), (8, 1, 1), (0, 0, 1)], n)
        sides = 4 if far else 6
        for j in range(4):
            a = j * tau / 4 + 0.51
            dx, dz = sin(a), cos(a)
            height = 83 + 4 * j
            m.leaf("jade", (cx, 67, 0), pi / 2 - a, 3.4, 20, height - 67, -2, 3)
            center = (cx + dx * 20, height, dz * 20)
            # Build a tilted trumpet around its own axis, then move it onto a branch.
            bud = Model()
            bud.lathe("orbit", (0, 0, 0), [(0, 3, 0), (5, 3, 0.42), (10, 5, 0.78), (11, 3, 0.92), (3, -5, 1)], sides)
            for mat, (verts, faces) in bud.groups.items():
                m.add(
                    mat,
                    [
                        (
                            center[0] + dz * x + dx * (0.8 * y - 0.6 * z),
                            height + 0.6 * y + 0.8 * z,
                            center[2] - dx * x + dz * (0.8 * y - 0.6 * z),
                            u,
                            v,
                            c,
                        )
                        for x, y, z, u, v, c in verts
                    ],
                    faces,
                )
        m.lathe("orbit", (cx, 99, 0), [(0, 16, 0), (9, 14, 0.45), (14, 13, 0.8), (10, 6, 0.95), (0, 0, 1)], sides)
    else:
        leaves = {"REEDNOLEAF": 0, "REEDLEAVES": 4, "READONELEAF": 1}[name]
        height = {"REEDNOLEAF": 111, "REEDLEAVES": 103, "READONELEAF": 111}[name]
        m.lathe("stem", (0, 0, 0), [(2.5, height - 34, 0), (3.2, 1, 1)], n)
        m.lathe("seed", (0, height, 0), [(0, 0, 0), (5, -3, 0.1), (6, -11, 0.31), (5, -34, 0.87), (0, -38, 1)], n)
        for j in range(leaves):
            m.leaf("leaf", (0, 4 + 5 * j, 0), pi + j * 2.4, 7, 22 - j * 1.6, 91 - 9 * j, 6, 4 if far else 7)
        for radius in (13, 20):
            m.lathe("ripple", (0, 0, 0), [(radius - 1, 0.4, 0), (radius + 1, 0.4, 1)], 8 if far else 14)
    return m


def make():
    targets = json.loads(sdk.TARGETS.read_text())
    blob = bytearray()
    doc = dict(schema=1, id="billboard-sculpted", version="0.2.4", images={}, rules=[])

    def put(data):
        offset = len(blob)
        blob.extend(data)
        return [offset, len(data)]

    mats = {}

    def material(name, data):
        key = hashlib.sha256(data).hexdigest()
        mats[name] = key
        if key not in doc["images"]:
            doc["images"][key] = [*put(data), *sdk.png(data)]

    material("string", paint(lambda u, v: (251, 232, 190), 8, 8))
    material(
        "leaf",
        paint(
            lambda u, v: tint(
                rgb("72e51d"),
                0.51 + 0.42 * v + 0.24 * sin(u * pi) + 0.10 * cos(56 * v + 13 * abs(u - 0.5)),
                68 * exp(-500 * (u - 0.5) ** 2),
            ),
            64,
            64,
        ),
    )
    material(
        "bark",
        paint(
            lambda u, v: tint(rgb("c07425"), 1 + 0.12 * cos(v * 112 + 2 * sin(tau * 3 * u)) + 0.20 * cos(4 * tau * u)),
            32,
            64,
        ),
    )
    material("buoy", paint(buoy_paint, 256, 128))
    material("pine", paint(lambda u, v: foliage_art(u, v, True), 128, 64))
    material("crown", paint(lambda u, v: foliage_art(u, v, False), 128, 64))
    for name, c in [("berry", "1762fa"), ("fruit", "ffc025")]:
        material(
            name,
            paint(
                lambda u, v: tint(
                    rgb(c),
                    1.27 - 0.85 * v + 0.09 * sin(8 * tau * u + 4 * v),
                    183 * exp(-115 * ((u - 0.36) ** 2 + (v - 0.25) ** 2)),
                )
            ),
        )

    def add(key, models):
        item = dict(source=key, kind="sprite", bindings=targets[key]["bindings"], slot=-1, lods=[])
        for model in models:
            groups = []
            for mat, (verts, faces) in model.groups.items():
                groups.append(
                    dict(
                        name=mat,
                        texture=mats[mat],
                        vertices=put(b"".join(struct.pack("<5fI", *v) for v in verts)),
                        indices=put(struct.pack(f"<{len(faces)}I", *faces)),
                    )
                )
            item["lods"].append(groups)
        doc["rules"].append(item)

    for name in ("BOOST", "MISSLE", "TRAP", "SHIELD", "MAGNET", "GOLD", "SILVER"):
        art, c = balloon_art(name)
        material(name, art)
        tie = c if name in ("SILVER", "GOLD") else rgb("ffe545")
        material(name + "-tie", paint(lambda u, v: tint(tie, 1.26 - 0.41 * v), 8, 8))
        add("ASSET_SPRITE_OBJECTS_BALLOON" + name, [balloon(name, far) for far in (False, True)])
    for name in PLANTS:
        add("ASSET_SPRITE_OBJECTS_" + name, [plant(name, far) for far in (False, True)])
    for name, code in [
        ("frost", "ecfbff"),
        ("gold", "ffbf23"),
        ("scarlet", "e42531"),
        ("coal", "303654"),
        ("peel", "ffdf24"),
    ]:
        material(name, paint(lambda u, v: tint(rgb(code), 1.1 - 0.28 * v + 0.07 * cos(6 * tau * u)), 32, 32))
    material("shell", paint(shell_art, 192, 96))
    # Neutral fallbacks for readers without a game. Resolve the emblems at load.
    material("stock-coin-face", paint(lambda u, v: rgb("c5defa"), 8, 8))
    material("stock-checkpoint-flag", paint(lambda u, v: rgb("da242f"), 8, 8))
    material(
        "edge",
        paint(lambda u, v: tint(rgb("cedfff"), 0.9 + 0.14 * cos(44 * tau * u) + 0.22 * sin(5 * pi * v)), 256, 32),
    )
    material(
        "orbit",
        paint(
            lambda u, v: tint(
                rgb("d43ffd" if v < 0.25 else "46eed1" if v < 0.52 else "1858c3" if v < 0.68 else "40d962"),
                0.91 + 0.12 * cos(4 * tau * u),
            ),
            64,
            64,
        ),
    )
    for name, code in (("jade", "12b388"), ("stem", "efc448"), ("seed", "d97d28"), ("ripple", "79c8e4")):
        material(
            name,
            paint(
                lambda u, v: tint(
                    rgb(code), 1.08 - 0.28 * v + 0.08 * sin(5 * tau * u), 64 * exp(-40 * (u - 0.16) ** 2)
                ),
                64,
                32,
            ),
        )
    for names, build in ((WINTER, winter_tree), (OBJECTS, prop), (EXTRAS, extras)):
        for name in names:
            prefix = "ASSET_SPRITE_FLOWERS_" if name.endswith(("CUP", "FLOWER", "LILY")) else "ASSET_SPRITE_OBJECTS_"
            add(prefix + name, [build(name, far) for far in (False, True)])
    head = json.dumps(doc, separators=(",", ":"), allow_nan=False).encode()
    pack = sdk.MAGIC + struct.pack("<I", len(head)) + head + blob
    report = sdk.inspect(pack)
    for row in report["rules"]:
        near, far = row["triangles"]
        if not 0 < far <= near <= 320:
            raise ValueError(row)
    return pack


if __name__ == "__main__":
    Path(sys.argv[1]).write_bytes(make())
