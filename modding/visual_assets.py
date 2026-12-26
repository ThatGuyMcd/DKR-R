#!/usr/bin/env python3
"""Build and inspect DKR-R visual asset packs, using only Python 3.11+."""

import argparse
import hashlib
import json
import math
from pathlib import Path
import re
import struct
import sys
import zlib

LIMIT = 128 << 20
MAGIC = b"DKRART01"
TARGETS = Path(__file__).parent / "schema" / "visual-targets.json"


def check(ok, reason):
    if not ok:
        raise ValueError(reason)


def unique(pairs):
    obj = {}
    for key, value in pairs:
        check(key not in obj, f"duplicate field {key}")
        obj[key] = value
    return obj


def read(path):
    check(path.is_file() and path.stat().st_size <= LIMIT, f"missing or oversized file {path}")
    return path.read_bytes()


def parse(data):
    return json.loads(data, object_pairs_hook=unique)


def png(data):
    check(data[:8] == b"\x89PNG\r\n\x1a\n" and len(data) >= 45, "expected PNG")
    at = 8
    image = bytearray()
    while at < len(data):
        size, tag = struct.unpack_from(">I4s", data, at)
        end = at + 8 + size
        check(
            end + 4 <= len(data) and zlib.crc32(data[at + 4 : end]) == struct.unpack_from(">I", data, end)[0],
            "invalid PNG chunk",
        )
        if at == 8:
            check(tag == b"IHDR" and size == 13, "bad PNG header")
            width, height, depth, mode, compression, filters, interlace = struct.unpack_from(">IIBBBBB", data, at + 8)
            check(
                0 < width <= 4096
                and 0 < height <= 4096
                and depth == 8
                and mode in (2, 6)
                and not (compression or filters or interlace),
                "use non-interlaced RGB/RGBA8 PNG up to 4096 square",
            )
        elif tag == b"IDAT":
            image += data[at + 8 : end]
        elif tag == b"IEND":
            check(end + 4 == len(data) and not size, "bad PNG trailer")
        else:
            check(tag not in (b"IHDR", b"acTL", b"fdAT"), "duplicate or animated PNG")
        at = end + 4
    stride = 1 + width * (4 if mode == 6 else 3)
    z = zlib.decompressobj()
    pixels = z.decompress(image, height * stride + 1)
    check(
        tag == b"IEND"
        and z.eof
        and not z.unused_data
        and len(pixels) == height * stride
        and max(pixels[::stride]) <= 4,
        "invalid PNG pixels",
    )
    return width, height


def at(seq, index):
    check(type(index) is int and 0 <= index < len(seq), "invalid glTF index")
    return seq[index]


class Glb:
    def __init__(self, data):
        check(struct.unpack_from("<4sII", data) == (b"glTF", 2, len(data)), "expected a glTF 2.0 GLB")
        n, kind = struct.unpack_from("<I4s", data, 12)
        check(kind == b"JSON" and n % 4 == 0 and n <= 4 << 20, "invalid GLB JSON")
        self.doc = d = parse(data[20 : 20 + n])
        size, kind = struct.unpack_from("<I4s", data, 20 + n)
        self.buf = memoryview(data)[28 + n :]
        check(kind == b"BIN\0" and len(self.buf) == size and size % 4 == 0, "invalid GLB BIN")
        check(
            d["asset"]["version"] == "2.0" and not d.get("extensionsRequired"),
            "unsupported required glTF extension or version",
        )
        check(
            len(d["buffers"]) == 1 and "uri" not in d["buffers"][0] and 0 <= size - d["buffers"][0]["byteLength"] <= 3,
            "embed one binary buffer",
        )
        check(not d.get("skins") and not d.get("animations"), "export a rigid pose for schema 1")
        self.buf = self.buf[: d["buffers"][0]["byteLength"]]

    def view(self, index):
        v = at(self.doc["bufferViews"], index)
        start, size = v.get("byteOffset", 0), v["byteLength"]
        check(v["buffer"] == 0 and start >= 0 and size > 0 and start + size <= len(self.buf), "invalid buffer view")
        return self.buf[start : start + size], v.get("byteStride")

    def accessor(self, index, shape):
        a = at(self.doc["accessors"], index)
        check(a["type"] == shape and "sparse" not in a and not a.get("normalized"), "use plain glTF accessors")
        buf, stride = self.view(a["bufferView"])
        fmt = {"SCALAR": {5121: "B", 5123: "H", 5125: "I"}, "VEC2": {5126: "ff"}, "VEC3": {5126: "fff"}}[shape].get(
            a["componentType"]
        )
        check(fmt, "use float32 attributes and unsigned integer indices")
        st = struct.Struct("<" + fmt)
        stride = stride or st.size
        offset, n = a.get("byteOffset", 0), a["count"]
        check(
            0 < n <= (393216 if shape == "SCALAR" else 131072)
            and stride >= st.size
            and stride <= 252
            and offset >= 0
            and offset + (n - 1) * stride + st.size <= len(buf),
            "out of bounds accessor or mesh over budget",
        )
        return [st.unpack_from(buf, offset + i * stride) for i in range(n)]

    def meshes(self):
        d = self.doc
        roots = at(d["scenes"], d.get("scene", 0))["nodes"]
        seen = set()

        def visit(idx):
            check(idx not in seen and len(seen) < 256, "cyclic, reused or oversized scene")
            seen.add(idx)
            node = at(d["nodes"], idx)
            for k, default in [
                ("rotation", [0, 0, 0, 1]),
                ("translation", [0, 0, 0]),
                ("scale", [1, 1, 1]),
                ("matrix", [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1]),
            ]:
                check(node.get(k, default) == default, "apply object transforms in Blender before export")
            if "mesh" in node:
                yield from at(d["meshes"], node["mesh"])["primitives"]
            for child in node.get("children", []):
                yield from visit(child)

        for index in roots:
            yield from visit(index)

    def material(self, prim):
        d = self.doc
        mat = at(d["materials"], prim["material"]) if "material" in prim else {}
        check(mat.get("alphaMode", "OPAQUE") in ("OPAQUE", "MASK"), "blended materials require a later renderer")
        base = mat.get("pbrMetallicRoughness", {}).get("baseColorTexture")
        image = None
        if base is not None:
            check(base.get("texCoord", 0) == 0 and not base.get("extensions"), "use UV0 without transforms")
            tex = at(d["textures"], base["index"])
            item = at(d["images"], tex["source"])
            check(item.get("mimeType") == "image/png" and "uri" not in item, "embed PNG base colours")
            image = bytes(self.view(item["bufferView"])[0])
        return mat.get("name", "default"), image


def package(manifest):
    root = manifest.resolve().parent

    def local(name):
        f = (root / name).resolve()
        check(f.is_relative_to(root) and not Path(name).is_absolute(), "keep artwork inside the project")
        return read(f)

    doc = parse(read(manifest))
    check(
        doc["schema"] == 1 and re.fullmatch("[a-z0-9_.-]{1,64}", doc["id"]) and 0 < len(doc["rules"]) <= 128,
        "invalid schema, ID or rule count",
    )
    targets = parse(read(TARGETS))
    blob = bytearray()
    output = {"schema": 1, "id": doc["id"], "version": doc["version"], "images": {}, "rules": []}

    def append(data):
        offset = len(blob)
        check(offset + len(data) < LIMIT, "pack exceeds 128 MiB")
        blob.extend(data)
        return [offset, len(data)]

    def store(data):
        digest = hashlib.sha256(data).hexdigest()
        if digest not in output["images"]:
            w, h = png(data)
            output["images"][digest] = [*append(data), w, h]
            check(
                sum(x[2] * x[3] * 4 for x in output["images"].values()) <= 128 << 20 and len(output["images"]) <= 128,
                "decoded texture budget exceeded",
            )
        return digest

    seen = set()
    for rule in doc["rules"]:
        key = rule["source"]
        check(key in targets, "unknown target " + key)
        ref = targets[key]
        check(not re.search("^ASSET_SPRITE_(HUD|MENU|MINIMAP)_", key), "interface sprites are excluded")
        course = rule.get("course", -1)
        place = rule.get("position", [])
        check(
            type(course) is int
            and -1 <= course <= 255
            and (
                not place
                or (
                    course >= 0
                    and ref["kind"] == "sprite"
                    and len(place) == 3
                    and all(type(x) is int and -32768 <= x <= 32767 for x in place)
                )
            ),
            "position requires a course and three signed world coordinates on a sprite",
        )
        slot = rule.get("slot", -1)
        check(type(slot) is int and -1 <= slot < 128, "invalid material slot")
        identity = (key, course, tuple(place), slot)
        check(identity not in seen, "ambiguous duplicate rule")
        seen.add(identity)
        item = {"source": key, **ref, "course": course, "position": place, "slot": slot, "lods": []}
        if "texture" in rule:
            check(slot >= 0 and "mesh" not in rule, "a repaint needs a native slot and no mesh")
            item["texture"] = store(local(rule["texture"]))
        else:
            check(slot == -1, "a model swap owns the whole mesh")
            meshes = rule["mesh"]
            if isinstance(meshes, str):
                meshes = [meshes]
            check(1 <= len(meshes) <= 3, "supply one to three LODs, nearest first")
            scale = float(rule.get("scale", 1))
            pivot = rule.get("pivot", [0, 0, 0])
            check(math.isfinite(scale) and 0 < scale <= 10000 and len(pivot) == 3, "invalid scale or pivot")
            for name in meshes:
                glb = Glb(local(name))
                groups = []
                count = 0
                for prim in glb.meshes():
                    check(prim.get("mode", 4) == 4 and not prim.get("targets"), "use rigid triangle lists")
                    slotname, image = glb.material(prim)
                    override = rule.get("materials", {}).get(slotname)
                    if override:
                        image = local(override)
                    check(image is not None, f"{slotname} needs an embedded PNG or a material override")
                    image = store(image)
                    attrs = prim["attributes"]
                    pos = glb.accessor(attrs["POSITION"], "VEC3")
                    uv = glb.accessor(attrs["TEXCOORD_0"], "VEC2")
                    norm = glb.accessor(attrs["NORMAL"], "VEC3") if "NORMAL" in attrs else [(0, 1, 0)] * len(pos)
                    idx = (
                        [x[0] for x in glb.accessor(prim["indices"], "SCALAR")]
                        if "indices" in prim
                        else list(range(len(pos)))
                    )
                    check(
                        len(pos) == len(uv) == len(norm) and 0 < len(idx) and len(idx) % 3 == 0 and max(idx) < len(pos),
                        "invalid vertex stream or index",
                    )
                    count += len(idx) // 3
                    check(count <= 131072 and len(groups) < 64, "LOD exceeds triangle or material budget")
                    verts = bytearray()
                    for point, st, normal in zip(pos, uv, norm):
                        xyz = [(a - b) * scale for a, b in zip(point, pivot)]
                        check(
                            all(math.isfinite(x) and abs(x) <= 32767 for x in xyz)
                            and all(0 <= x <= 1 for x in st)
                            and all(math.isfinite(x) for x in normal),
                            "invalid coordinates, use UVs within [0,1]",
                        )
                        shade = round(205 + 50 * max(-1, min(1, normal[1])))
                        verts.extend(struct.pack("<5fI", *xyz, *st, shade))
                    check(
                        all(len(set(idx[i : i + 3])) == 3 for i in range(0, len(idx), 3)), "degenerate triangle indices"
                    )
                    groups.append(
                        {
                            "vertices": append(verts),
                            "indices": append(struct.pack("<%dI" % len(idx), *idx)),
                            "name": slotname,
                            "texture": image,
                        }
                    )
                check(groups, "empty mesh")
                item["lods"].append(groups)
        output["rules"].append(item)
    head = json.dumps(output, allow_nan=False, separators=(",", ":")).encode()
    check(len(head) <= 1 << 20 and len(head) + len(blob) + 12 <= LIMIT, "pack limit")
    return MAGIC + struct.pack("<I", len(head)) + head + blob


def inspect(data):
    check(data[:8] == MAGIC, "unexpected file type")
    n = struct.unpack_from("<I", data, 8)[0]
    check(n <= 1 << 20 and 12 + n <= len(data), "manifest exceeds pack bounds")
    doc = parse(data[12 : 12 + n])
    check(
        doc["schema"] == 1 and 1 <= len(doc["rules"]) <= 128 and 1 <= len(doc["images"]) <= 128,
        "invalid pack schema or count",
    )
    targets = parse(read(TARGETS))
    body = memoryview(data)[12 + n :]

    def span(v):
        start, length = v[:2]
        check(0 <= start < len(body) and 0 < length <= len(body) - start, "invalid span")
        return body[start : start + length]

    for digest, v in doc["images"].items():
        image = bytes(span(v))
        check(hashlib.sha256(image).hexdigest() == digest and list(png(image)) == v[2:], "invalid image binding")
    rows = []
    for rule in doc["rules"]:
        target = targets.get(rule["source"])
        check(
            target and rule["bindings"] == target["bindings"] and rule["kind"] == target["kind"],
            "unknown source binding",
        )
        if rule["slot"] >= 0:
            check(not rule["lods"] and rule["texture"] in doc["images"], "invalid material override")
        else:
            check(rule["slot"] == -1 and 1 <= len(rule["lods"]) <= 3, "invalid mesh LODs")
        counts = []
        for lod in rule["lods"]:
            check(1 <= len(lod) <= 64, "invalid material count")
            tris = 0
            for group in lod:
                iv = span(group["indices"])
                vv = span(group["vertices"])
                check(
                    group["texture"] in doc["images"]
                    and len(iv) % 12 == len(vv) % 24 == 0
                    and max(i[0] for i in struct.iter_unpack("<I", iv)) < len(vv) // 24,
                    "invalid geometry",
                )
                tris += len(iv) // 12
            check(tris <= 131072, "LOD triangle limit")
            counts.append(tris)
        rows.append({"source": rule["source"], "triangles": counts, "slot": rule["slot"]})
    return {
        "id": doc["id"],
        "version": doc["version"],
        "rules": rows,
        "textures": [v[2:] for v in doc["images"].values()],
    }


def manage(config, cmd, name=None):
    folder = config / "mods" / "visual-assets"
    check(not folder.is_symlink(), "refusing a linked pack folder")
    if cmd == "list":
        if not folder.exists():
            return
        for path in sorted(folder.iterdir()):
            if path.is_file() and not path.is_symlink() and path.name.endswith((".dkrassets", ".dkrassets.disabled")):
                print("disabled" if path.suffix == ".disabled" else "enabled", path.name)
        return
    check(
        name and Path(name).name == name and name.endswith(".dkrassets"),
        "use the installed filename, without .disabled",
    )
    enabled = folder / name
    disabled = enabled.with_suffix(".dkrassets.disabled")
    src, dst = (disabled, enabled) if cmd == "enable" else (enabled, disabled)
    check(
        src.is_file() and not src.is_symlink() and not dst.exists() and not dst.is_symlink(),
        "check the filename and current state",
    )
    if cmd == "enable":
        inspect(read(src))
    src.rename(dst)
    print(dst)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    sub = p.add_subparsers(dest="cmd", required=True)
    sub.add_parser("find").add_argument("term", nargs="?", default="")
    for op in ["pack", "validate", "inspect", "install"]:
        parser = sub.add_parser(op)
        parser.add_argument("file", type=Path)
        if op == "pack":
            parser.add_argument("output", type=Path)
        if op == "install":
            parser.add_argument("config", type=Path)
            parser.add_argument("--priority", type=int, default=10)
    for op in ("enable", "disable", "list"):
        parser = sub.add_parser(op)
        parser.add_argument("config", type=Path)
        if op != "list":
            parser.add_argument("name")
    args = p.parse_args()
    if args.cmd in ("enable", "disable", "list"):
        return manage(args.config, args.cmd, getattr(args, "name", None))
    if args.cmd == "find":
        for k, v in parse(read(TARGETS)).items():
            if args.term.upper() in k:
                print(k, v["kind"], *(str(rev) + "=" + str(pair[0]) for rev, pair in v["bindings"].items()))
        return
    data = package(args.file) if args.cmd in ("pack", "validate") else read(args.file)
    info = inspect(data)
    print(json.dumps(info, indent=2))
    if args.cmd == "install":
        check(1 <= args.priority <= 999 and re.fullmatch("[a-z0-9_.-]{1,64}", info["id"]), "invalid priority or id")
        args.output = args.config / "mods" / "visual-assets" / ("%03d-%s.dkrassets" % (args.priority, info["id"]))
    if args.cmd in ("pack", "install"):
        path = args.output
        check(path.suffix == ".dkrassets", "expected .dkrassets output")
        path.parent.mkdir(parents=True, exist_ok=True)
        with path.open("xb") as f:
            f.write(data)
        print(path)


if __name__ == "__main__":
    try:
        main()
    except (ValueError, KeyError, IndexError, TypeError, OverflowError, struct.error, zlib.error, OSError) as ex:
        sys.exit("visual-assets error - " + str(ex))
