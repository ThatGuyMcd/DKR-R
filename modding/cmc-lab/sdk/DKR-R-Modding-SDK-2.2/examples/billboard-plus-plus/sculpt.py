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


def make():
    targets = json.loads(sdk.TARGETS.read_text())
    blob = bytearray()
    doc = dict(schema=1, id="billboard-sculpted", version="0.2.0", images={}, rules=[])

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
