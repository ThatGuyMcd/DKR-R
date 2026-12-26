"""Write original test geometry and a 2K texture, using only the standard library."""

import argparse
import json
import math
from pathlib import Path
import struct
import zlib


def texture(width):
    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data))

    # A woven stripe pattern with narrow gold threads to check the actual UV resolution.
    raw = bytearray()
    colors = [(47, 114, 105), (62, 151, 113), (168, 201, 103), (244, 195, 89), (229, 98, 48), (161, 60, 49)]
    for y in range(width):
        raw.append(0)
        row = bytearray()
        for x in range(min(width, 256)):
            a = (x + round(16 * math.sin(y / 46))) % 256
            color = colors[(a // 64 + y // 128) % len(colors)]
            if a % 64 < 4 or y % 128 < 3:
                color = (254, 228, 143)
            boost = 9 if (x // 4 + y // 4) % 2 else -10
            row.extend(min(255, k + boost) for k in color)
        raw.extend((row * ((width + 255) // 256))[: 3 * width])
    return (
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", struct.pack(">IIBBBBB", width, width, 8, 2, 0, 0, 0))
        + chunk(b"IDAT", zlib.compress(raw))
        + chunk(b"IEND", b"")
    )


def model(png, n):
    # A coiled, asymmetric garden sculpture. The narrow tip curves to one
    # side so a camera orbit makes its orientation easy to check.
    doc = {
        "asset": {"version": "2.0"},
        "scene": 0,
        "scenes": [{"nodes": [0]}],
        "nodes": [{"mesh": 0}],
        "bufferViews": [],
        "accessors": [],
        "materials": [{"name": "Weave", "pbrMetallicRoughness": {"baseColorTexture": {"index": 0}}}],
        "textures": [{"source": 0}],
    }
    blob = bytearray()

    def add(data):
        blob.extend(bytes(-len(blob) % 4))
        doc["bufferViews"].append({"buffer": 0, "byteOffset": len(blob), "byteLength": len(data)})
        blob.extend(data)
        return len(doc["bufferViews"]) - 1

    def accessor(values, form, shape):
        data = b"".join(struct.pack("<" + form, *v) for v in values)
        desc = {
            "bufferView": add(data),
            "componentType": 5125 if form == "I" else 5126,
            "count": len(values),
            "type": shape,
        }
        if shape == "VEC3":
            desc.update(min=list(map(min, zip(*values))), max=list(map(max, zip(*values))))
        doc["accessors"].append(desc)
        return len(doc["accessors"]) - 1

    positions, uv, normals, indices = [], [], [], []
    for i in range(n + 1):
        t = i / n
        for j in range(n + 1):
            a = math.tau * j / n
            r = (0.06 + 0.40 * math.sin(math.pi * t) ** 0.65) * (1 + 0.11 * math.cos(a * 6 + 12 * t))
            positions.append((r * math.cos(a) + 0.18 * t**3, t, r * math.sin(a)))
            uv.append((j / n, 1 - t))
            normals.append((math.cos(a), 2 * t - 1, math.sin(a)))
            if i < n and j < n:
                k = i * (n + 1) + j
                indices.extend((x,) for x in (k, k + n + 1, k + 1, k + 1, k + n + 1, k + n + 2))
    attrs = {
        "POSITION": accessor(positions, "fff", "VEC3"),
        "TEXCOORD_0": accessor(uv, "ff", "VEC2"),
        "NORMAL": accessor(normals, "fff", "VEC3"),
    }
    doc["meshes"] = [
        {"primitives": [{"attributes": attrs, "indices": accessor(indices, "I", "SCALAR"), "material": 0}]}
    ]
    doc["images"] = [{"bufferView": add(png), "mimeType": "image/png"}]
    doc["buffers"] = [{"byteLength": len(blob)}]
    blob.extend(bytes(-len(blob) % 4))
    header = json.dumps(doc, separators=(",", ":")).encode()
    header += b" " * (-len(header) % 4)
    return (
        struct.pack("<4sIII4s", b"glTF", 2, 28 + len(header) + len(blob), len(header), b"JSON")
        + header
        + struct.pack("<I4s", len(blob), b"BIN\0")
        + blob
    )


def generate(root, size=2048, segments=100):
    root.mkdir(parents=True, exist_ok=False)
    png = texture(size)
    (root / "weave.png").write_bytes(png)
    (root / "near.glb").write_bytes(model(png, segments))
    (root / "far.glb").write_bytes(model(png, 12))
    doc = {
        "schema": 1,
        "id": "garden-study",
        "version": "1.0.0",
        "rules": [
            {"source": "ASSET_OBJECTMODEL_LOG", "mesh": ["near.glb", "far.glb"], "scale": 265, "course": 19},
            {
                "source": "ASSET_SPRITE_OBJECTS_BEACHTREE",
                "course": 5,
                "position": [-969, 51, -7253],
                "mesh": ["near.glb", "far.glb"],
                "scale": 120,
            },
            {"source": "ASSET_OBJECTMODEL_LOG", "course": 26, "slot": 5, "texture": "weave.png"},
        ],
    }
    (root / "garden.json").write_text(json.dumps(doc, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("directory", type=Path)
    generate(p.parse_args().directory)
