#!/usr/bin/env python3
"""Resolve the offline-only regional address tables against the pinned decomp."""

from __future__ import annotations

import argparse
from pathlib import Path
import re

from gen_guest_symbols import DECOMP_LINE, SPECS, Request, SymbolError, load

REGIONAL_TABLES = {"jpn.v79": "kJpnV79", "pal.v80": "kPalV80"}


def regional_tables(request: Request, dependencies: Path) -> tuple[str, str]:
    # Additional retail versions use the upstream names, including the aliases
    # for unnamed data (the D_ names are stable across the upstream tables).
    declaration = re.search(r"inline constexpr AddressTable kUsV77\{.*?\n\};", request.template, re.S)
    if declaration is None:
        raise SymbolError(f"{request.header}: missing regional table template")
    memory = ["#pragma once", "#include <cstdint>", "namespace dkr::runtime::revision_addresses {"]
    bodies = ["#pragma once", '#include "revision_symbols.hpp"', "namespace dkr::runtime::revision_addresses {"]
    for revision, identifier in REGIONAL_TABLES.items():
        symbol_file = dependencies / f"dkr-decomp/ver/symbols/symbol_addrs.{revision}.txt"
        addresses: dict[str, list[int]] = {}
        for name, value in DECOMP_LINE.findall(symbol_file.read_text(encoding="utf-8")):
            addresses.setdefault(name, []).append(int(value, 16))

        def replace(match: re.Match[str]) -> str:
            name = match[1]
            symbol = request.names.get(name, {}).get("77", name)
            values = addresses.get(symbol, [])
            if len(values) != 1:
                raise SymbolError(f"{request.header}: {symbol} has {len(values)} addresses in {revision}")
            return f"0x{values[0]:08X}U"

        body = re.sub(r"@([A-Za-z_][A-Za-z0-9_]*):77@", replace, declaration[0])
        bodies.append(body.replace("kUsV77", identifier, 1))
        (pools,) = addresses["gMemoryPools"]
        (queue,) = addresses["gFreeQueue"]
        (count,) = addresses["gFreeQueueCount"]
        (timer,) = addresses["gFreeQueueTimer"]
        if (queue - pools, count - queue, timer - count) != (72, 2048, 4):
            raise SymbolError(f"{revision}: incompatible memory pool and deferred-free layout")
        memory.append(f"inline constexpr std::uint32_t {identifier}MemoryPools = 0x{pools:08X}U;")
        if revision == "pal.v80":
            (tv_type,) = addresses["osTvType"]
            bodies.append(f"inline constexpr std::uint32_t kPalTvType = 0x{tv_type:08X}U;")
    bodies.append("}\n")
    memory.append("}\n")
    return "\n\n".join(bodies), "\n".join(memory)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--dependencies", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()
    try:
        tables, memory = regional_tables(load(SPECS / "revision_addresses.toml"), args.dependencies)
        args.output.parent.mkdir(parents=True, exist_ok=True)
        for path, content in ((args.output, tables), (args.output.with_name("regional_memory_symbols.hpp"), memory)):
            if not path.exists() or path.read_text(encoding="utf-8") != content:
                path.write_text(content, encoding="utf-8", newline="\n")
    except (KeyError, OSError, ValueError, SymbolError) as error:
        parser.exit(1, f"Regional symbols: {error}\n")


if __name__ == "__main__":
    main()
