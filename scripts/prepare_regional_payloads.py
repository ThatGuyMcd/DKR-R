#!/usr/bin/env python3
"""Prepare an offline CPU payload using a matching regional decomp ELF.

The US 1.1 N64Recomp configuration is the checked patch policy produced by
compose_payloads.py. Port its hooks against the pinned regional executable,
then ask N64Recomp to generate a separate payload. The original translated
sources and the decomp checkouts are never edited by this step.
"""

from __future__ import annotations

import argparse
from collections import defaultdict
from difflib import SequenceMatcher
import hashlib
from pathlib import Path
import re
import struct
import subprocess

import tomllib

from compose_legacy_mod_policy import elf_functions, elf_sections
from generate_recomp_config import toml_string
from generate_revision_policy import read_symbols

SOURCE = "us.v80"
REGIONS = ("jpn.v79", "pal.v80")
CODE_SHA256 = {
    SOURCE: "5f8b62a6d04e97ea64b34d27a927f901ce2ccb89c73c979aeff82d68f82a00cc",
    "jpn.v79": "8fe8d4c058e42e10aaeb8e644b63176611a675c74ca5e807df4b5a338ebdfe9c",
    "pal.v80": "82d82af38db5bce65b3e06ebc78fde62fea0d23648803eea4da5112de5f3fde0",
}


def checked_sections(elf: Path, region: str) -> list[tuple[int, bytes]]:
    sections = elf_sections(elf)
    digest = hashlib.sha256()
    for address, data in sections:
        digest.update(struct.pack(">II", address, len(data)))
        digest.update(data)
    if digest.hexdigest() != CODE_SHA256[region]:
        raise ValueError(f"{region} executable sections differ from the verified retail build")
    return sections


def words(sections: list[tuple[int, bytes]], begin: int, size: int) -> list[int]:
    for address, data in sections:
        offset = begin - address
        if 0 <= offset and offset + size <= len(data):
            return list(struct.unpack_from(f">{size // 4}I", data, offset))
    raise ValueError(f"Function at {begin:#x} is outside the executable sections")


def instruction_shape(word: int) -> int:
    # Ignore relocated jump destinations and regional immediates used to
    # address data. Keep the opcode and register operands of other instructions.
    opcode = word >> 26
    if opcode in (2, 3):
        return word & 0xFC000000
    if opcode in (1, 4, 5, 6, 7, 9, 15) or opcode >= 32:
        return word & 0xFFFF0000
    return word


def regional_site(name: str, offset: int, kind: str, region: str, source: list[int], target: list[int]) -> int | None:
    if region == "jpn.v79":
        if name == "menu_track_select_init" and kind == "hook" and source[offset] == 0x03E00008:
            # The same exit hook moves before the Japanese epilogue's return.
            if target[-2] != 0x03E00008:
                raise ValueError("Unexpected Japanese Track Select return")
            return len(target) - 2
        if name == "render_text_string" and kind == "hook" and offset * 4 in (0x670, 0x720):
            # These paired signed-glyph hooks are specific to the original
            # English renderer. Preserve the Japanese glyph path.
            return None
        if name == "trackmenu_render_2D" and kind == "instruction" and offset * 4 == 0x304:
            # The second signed-image culling branch is different in Japan.
            # Keep the retail branch in the regional renderer.
            return None
    if kind == "hook" and offset == 0:
        return 0
    left = [instruction_shape(word) for word in source]
    right = [instruction_shape(word) for word in target]
    if left == right:
        return offset
    for match in SequenceMatcher(None, left, right, autojunk=False).get_matching_blocks():
        if match.a <= offset < match.a + match.size:
            return match.b + offset - match.a
    raise ValueError(f"{region}: patch site {name}+{offset * 4:#x} requires review")


def prepare(args: argparse.Namespace) -> Path:
    cfg = tomllib.loads(args.us_config.read_text(encoding="utf-8"))
    source_elf = args.us_elf
    source_code = checked_sections(source_elf, SOURCE)
    region_code = checked_sections(args.elf, args.region)
    verification = args.decomp / f"ver/verification/dkr.{args.region}.sha1"
    if hashlib.sha1(args.rom.read_bytes()).hexdigest() != verification.read_text().split()[0]:
        raise ValueError(f"{args.region} ROM does not match the upstream retail checksum")

    source = elf_functions(source_elf, (0, 1, 2))
    target = elf_functions(args.elf, (0, 1, 2))
    symbol_dir = args.decomp / "ver/symbols"
    named_source, _ = read_symbols(symbol_dir / f"symbol_addrs.{SOURCE}.txt")
    named_target, _ = read_symbols(symbol_dir / f"symbol_addrs.{args.region}.txt")
    by_address: dict[int, list[str]] = defaultdict(list)
    for name, address in named_source.items():
        by_address[address].append(name)

    def map_data(match: re.Match[str]) -> str:
        address = int(match[0], 16)
        matches = {named_target[name] for name in by_address[address] if name in named_target}
        if not matches:
            # Two transition-table members share the base symbol, at +4.
            matches = {
                named_target[name] + 4
                for name in by_address[address - 4]
                if "transition" in name.lower() and name in named_target
            }
        if len(matches) != 1:
            raise ValueError(f"{args.region}: missing or ambiguous data symbol at {address:#x}")
        return f"0x{matches.pop():08X}"

    output = args.output / args.region
    functions = output / "RecompiledFuncs"
    functions.mkdir(parents=True, exist_ok=True)
    manual_functions = []
    for function in cfg["input"]["manual_funcs"]:
        name, address, size = function["name"], function["vram"], function["size"]
        if name == "__scMain":
            # The static scheduler callback precedes the named retrace handler.
            relative = named_source["__scHandleRetrace"] - address
            destination = named_target["__scHandleRetrace"] - relative
        else:
            destination = named_target[name]
        source[name] = {(address, size)}
        target[name] = {(destination, size)}
        manual_functions.append(
            f"{{ name = {toml_string(name)}, section = {toml_string(function['section'])}, "
            f"vram = {destination:#x}, size = {size:#x} }}"
        )

    lines = [
        "[input]",
        f"entrypoint = {named_target['mainproc']:#x}",
        f"elf_path = {toml_string(args.elf.as_posix())}",
        f"rom_file_path = {toml_string(args.rom.as_posix())}",
        f"output_func_path = {toml_string(functions.as_posix())}",
        f"manual_funcs = [{', '.join(manual_functions)}]",
        'function_sizes = [{ name = "sins_s16", size = 0x5C }]',
        "",
        "[patches]",
    ]
    patches = cfg["patches"]
    for key in ("stubs", "renamed", "ignored"):
        lines.append(f"{key} = [{', '.join(toml_string(name) for name in patches[key])}]")

    for kind, field in (("hook", "before_vram"), ("instruction", "vram")):
        for patch in patches[kind]:
            name = patch["func"]
            ((begin, size),) = source[name]
            ((target_begin, target_size),) = target[name]
            offset = patch[field] - begin
            if not 0 <= offset < size or offset % 4:
                raise ValueError(f"Invalid US patch site in {name}")
            index = regional_site(
                name,
                offset // 4,
                kind,
                args.region,
                words(source_code, begin, size),
                words(region_code, target_begin, target_size),
            )
            if index is None:
                continue
            lines.extend(("", f"[[patches.{kind}]]", f"func = {toml_string(name)}"))
            lines.append(f"{field} = {target_begin + index * 4:#x}")
            if kind == "hook":
                hook = re.sub(r"0x80[0-9a-fA-F]{6}", map_data, patch["text"])
                lines.append(f"text = {toml_string(hook)}")
            else:
                lines.append(f"value = {patch['value']:#x}")

    config = output / "regional.toml"
    config.write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")
    log = output / "n64recomp.log"
    with log.open("w", encoding="utf-8") as report:
        result = subprocess.run(
            [str(args.recompiler), str(config)], stdout=report, stderr=subprocess.STDOUT, check=False
        )
    if result.returncode:
        raise ValueError(f"N64Recomp failed for {args.region}. See {log}")
    return functions


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--region", choices=REGIONS, required=True)
    for argument in ("us-config", "us-elf", "decomp", "elf", "rom", "output", "recompiler"):
        parser.add_argument(f"--{argument}", required=True, type=lambda path: Path(path).resolve())
    try:
        print(prepare(parser.parse_args()))
    except (KeyError, OSError, ValueError) as error:
        parser.exit(1, f"Regional payload: {error}\n")


if __name__ == "__main__":
    main()
