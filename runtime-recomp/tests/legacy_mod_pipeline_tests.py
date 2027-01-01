"""Synthetic Patch Pipeline guards; no private ROMs, generated C or submodules edited."""

import copy
import hashlib
import importlib.util
import json
from pathlib import Path
import re
import struct
import unittest
from unittest.mock import patch

from source_text import Source

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location("legacy_compose", ROOT / "scripts/compose_legacy_mod_policy.py")
compose = importlib.util.module_from_spec(spec)
spec.loader.exec_module(compose)
spec = importlib.util.spec_from_file_location(
    "legacy_presentation", ROOT / "scripts/legacy_character_presentation_policy.py"
)
presentation = importlib.util.module_from_spec(spec)
spec.loader.exec_module(presentation)


class PipelineTests(unittest.TestCase):
    def test_spawn_asset_type_is_hash_pinned_and_branch_scoped(self):
        import sys

        with patch.object(sys, "path", [str(ROOT / "scripts"), *sys.path]):
            import legacy_spawn_asset_type_policy as spawn

        class Elf:
            def read_bytes(self):
                return b"isolated trophy signpost fixture"

        elf = Elf()
        pc = 0x8000ED8C
        for rev in ("us.v77", "us.v80"):
            base = {"functionHooks": [], "instructionPatches": []}
            symbols = {"spawn_object": {(0x8000EA54, 0xBDC)}}
            sections = [(pc, struct.pack(">I", 0xA246003A))]
            with self.assertRaises(ValueError):
                spawn.compose_spawn_asset_type(base, elf, rev)
            with (
                patch.object(spawn, "reviewed_revision", return_value=rev),
                patch.object(spawn, "elf_sections", return_value=sections),
                patch.object(spawn, "elf_functions", return_value=symbols),
            ):
                result = spawn.compose_spawn_asset_type(base, elf, rev)
                self.assertEqual(base, {"functionHooks": [], "instructionPatches": []})
                self.assertEqual(len(result["functionHooks"]), 1)
                self.assertEqual(result["instructionPatches"], [])
                hook = result["functionHooks"][0]
                self.assertEqual(int(hook["beforeVram"], 0), pc)
                self.assertIn("MEM_W(0x64, ctx->r29)", hook["text"])
                self.assertIn("MEM_B(0x53, MEM_W(0x40, ctx->r18))", hook["text"])
                self.assertEqual(result, spawn.compose_spawn_asset_type(result, elf, rev))
                conflicting_result = copy.deepcopy(result)
                conflicting_result["instructionPatches"].append({"vram": hex(pc), "value": "0x0"})
                with self.assertRaises(ValueError):
                    spawn.compose_spawn_asset_type(conflicting_result, elf, rev)
                with patch.object(spawn, "elf_sections", return_value=[(pc, struct.pack(">I", 0xA246003B))]):
                    with self.assertRaises(ValueError):
                        spawn.compose_spawn_asset_type(base, elf, rev)
                for bad_symbols in (
                    {"spawn_object": set()},
                    {"spawn_object": {(pc, 4), (pc + 4, 4)}},
                    {"spawn_object": {(pc + 4, 4)}},
                ):
                    with patch.object(spawn, "elf_functions", return_value=bad_symbols):
                        with self.assertRaises(ValueError):
                            spawn.compose_spawn_asset_type(base, elf, rev)
                for kind, value in [
                    ("functionHooks", {**hook, "text": "unknown owner"}),
                    ("instructionPatches", {"vram": hex(pc), "value": "0x0"}),
                ]:
                    conflict = copy.deepcopy(base)
                    conflict[kind].append(value)
                    with self.assertRaises(ValueError):
                        spawn.compose_spawn_asset_type(conflict, elf, rev)

    def test_asset_capacity_pairs_allocation_limit_and_prewrite_guards(self):
        import sys

        with patch.object(sys, "path", [str(ROOT / "scripts"), *sys.path]):
            import legacy_asset_capacity_policy as capacity

        class Elf:
            def read_bytes(self):
                return b"isolated capacity fixture"

        elf = Elf()
        for rev in ("us.v77", "us.v80"):
            words = {}
            bounds = {}

            def put(name, pc, word):
                words[pc] = word
                lo, hi = bounds.get(name, (pc, pc))
                bounds[name] = (min(lo, pc), max(hi, pc))

            for name, v77, v80, word, kind, stride in capacity.ALLOCATIONS:
                put(name, v77 if rev == "us.v77" else v80, word)
            for name, pc, word, branch, *_ in capacity.COMPARISONS[rev]:
                put(name, pc, word)
                put(name, pc + 4, branch)
            for name, pc, word, *_ in capacity.STORES[rev]:
                put(name, pc, word)
            put("track_setup_racers", 0x8000D7A4, 0xA44F0000)
            symbols = {n: {(lo, hi - lo + 4)} for n, (lo, hi) in bounds.items()}
            sections = [(pc, struct.pack(">I", word)) for pc, word in words.items()]
            base = {"functionHooks": [], "instructionPatches": []}
            with self.assertRaises(ValueError):
                capacity.compose_asset_capacity(base, elf, rev, sections, symbols)
            with patch.object(capacity, "reviewed_revision", return_value=rev):
                result = capacity.compose_asset_capacity(base, elf, rev, sections, symbols)
                self.assertEqual(base, {"functionHooks": [], "instructionPatches": []})
                self.assertEqual(len(result["functionHooks"]), 11)
                self.assertEqual(len(result["instructionPatches"]), 4)
                self.assertEqual(result, capacity.compose_asset_capacity(result, elf, rev, sections, symbols))
                for i, (pc, data) in enumerate(sections):
                    bad = sections.copy()
                    bad[i] = (pc, struct.pack(">I", words[pc] ^ 1))
                    with self.assertRaises(ValueError):
                        capacity.compose_asset_capacity(base, elf, rev, bad, symbols)
                for h in result["functionHooks"]:
                    conflict = copy.deepcopy(base)
                    conflict["functionHooks"].append({**h, "text": "unknown owner"})
                    with self.assertRaises(ValueError):
                        capacity.compose_asset_capacity(conflict, elf, rev, sections, symbols)
                for p in result["instructionPatches"]:
                    conflict = copy.deepcopy(base)
                    conflict["instructionPatches"].append({**p, "value": "0x0"})
                    with self.assertRaises(ValueError):
                        capacity.compose_asset_capacity(conflict, elf, rev, sections, symbols)

    def test_cache_failure_policy_is_hash_pinned_and_conflict_checked(self):
        import sys

        with patch.object(sys, "path", [str(ROOT / "scripts"), *sys.path]):
            import legacy_model_cache_policy as cache
            from legacy_model_cache_policy import compose_model_cache

        class Elf:
            def read_bytes(self):
                return b"isolated cache failure fixture"

        elf = Elf()
        for rev in ("us.v77", "us.v80"):
            words = {0x80001000: 0x27BDFFE0}
            symbols = {"model_instance_init": {(0x80001000, 4)}}
            heap = 0x80070B50 if rev == "us.v77" else 0x80070D90
            hud = 0x800AA7AC if rev == "us.v77" else 0x800AAD08
            words.update({heap: 0x01E42823, hud: 0})
            symbols.update({"mempool_init_main": {(heap, 4)}, "hud_element_render": {(hud, 4)}})
            if rev == "us.v77":
                words.update({0x8005F99C: 0x27BDFFA8, 0x8005FCB4: 0x8FBF0024})
                symbols.update(
                    {
                        "object_model_init": {(0x8005F99C, 0x400)},
                        "gModelCacheCount": {(0x8011D62C, 4)},
                        "D_8011D634": {(0x8011D634, 4)},
                    }
                )
            sections = [(pc, struct.pack(">I", word)) for pc, word in words.items()]
            base = {"functionHooks": [], "instructionPatches": []}
            with self.assertRaises(ValueError):
                compose_model_cache(base, elf, rev, sections, symbols)
            with patch.object(cache, "reviewed_revision", return_value=rev):
                result = compose_model_cache(base, elf, rev, sections, symbols)
                self.assertEqual(base, {"functionHooks": [], "instructionPatches": []})
                self.assertEqual(len(result["functionHooks"]), 5 if rev == "us.v77" else 3)
                for site in result["functionHooks"]:
                    for key, field in [("functionHooks", "beforeVram"), ("instructionPatches", "vram")]:
                        conflict = copy.deepcopy(base)
                        conflict[key].append({field: site["beforeVram"]})
                        with self.assertRaises(ValueError):
                            compose_model_cache(conflict, elf, rev, sections, symbols)
                for i, (pc, data) in enumerate(sections):
                    bad = sections.copy()
                    bad[i] = (pc, bytes([data[0] ^ 1]) + data[1:])
                    with self.assertRaises(ValueError):
                        compose_model_cache(base, elf, rev, bad, symbols)

    def test_presentation_rejects_conflicts_and_changed_signatures(self):
        class FixtureElf:
            def read_bytes(self):
                return b"isolated synthetic presentation fixture"

        elf = FixtureElf()
        for rev in ("us.v77", "us.v80"):
            words = {}
            bounds = {}

            def put(name, pc, word):
                words[pc] = word
                lo, hi = bounds.get(name, (pc, pc))
                bounds[name] = min(lo, pc), max(hi, pc)

            for name, pc, subject, lookup, expected in presentation.PORTRAITS[rev]:
                put(name, pc, expected)
            voice, horn = (0x800571F0, 0x8005708C) if rev == "us.v77" else (0x80057230, 0x800570CC)
            entries = ("audspat_play_sound_at_position", "sound_play_direct", "sound_play", "sound_play_spatial")
            for i, name in enumerate(entries):
                put(name, 0x80001000 + i * 0x100, 0x27BDFFE0)
            put("play_random_character_voice", voice, 0x0C000400)
            put("play_random_character_voice", voice + 4, 0x3104FFFF)
            put("racer_play_sound", horn, 0x0C0004C0)
            put("racer_play_sound", horn + 4, 0xAFA00010)
            bonus, banana = (0x8003B30C, 0x8003DB10) if rev == "us.v77" else (0x8003B34C, 0x8003DB50)
            for name, pc, delay in [("obj_loop_bonus", bonus, 0x01202025), ("obj_loop_banana", banana, 0xAFA00010)]:
                put(name, pc, 0x0C0004C0)
                put(name, pc + 4, delay)
            renderer = 0x800AA600 if rev == "us.v77" else 0x800AAB5C
            put("hud_element_render", renderer, 0x27BDFF48)
            for name, pc, owner, offset, delay in presentation.HUD_CALLS[rev]:
                put(name, pc, 0x0C000000 | ((renderer >> 2) & 0x3FFFFFF))
                put(name, pc + 4, delay)
                put(name, pc + 8, 0)
            for pc, lookup, expected in presentation.HUD_LOADS[rev]:
                put("hud_element_render", pc, expected)
            capture, draw = presentation.CINEMATIC[rev]
            put("menu_trophy_race_rankings_loop", capture - 4, 0x80820059)
            put("menu_trophy_race_rankings_loop", capture, 0x14600005)
            put("menu_cinematic_loop", draw, 0x8F050000)
            sections = [(pc, struct.pack(">I", word)) for pc, word in words.items()]
            symbols = {name: {(lo, hi - lo + 4)} for name, (lo, hi) in bounds.items()}
            base = {"instructionPatches": [], "functionHooks": []}
            with self.assertRaises(ValueError):
                presentation.compose_presentation(base, elf, rev, sections, symbols)
            with patch.object(presentation, "reviewed_revision", return_value=rev):
                result = presentation.compose_presentation(base, elf, rev, sections, symbols)
                self.assertEqual(base, {"instructionPatches": [], "functionHooks": []})
                self.assertEqual(len(result["functionHooks"]), 25)
                self.assertEqual(result, presentation.refresh_presentation(result, elf, rev, sections, symbols))
                legacy = presentation.compose_presentation(base, elf, rev, sections, symbols, extended=False)
                self.assertEqual(result, presentation.refresh_presentation(legacy, elf, rev, sections, symbols))
                for site in result["functionHooks"]:
                    for key, address in (("functionHooks", "beforeVram"), ("instructionPatches", "vram")):
                        bad = copy.deepcopy(base)
                        bad[key].append(
                            {address: site["beforeVram"], "function": site["function"], "text": "unreviewed"}
                        )
                        with self.assertRaises(ValueError):
                            presentation.compose_presentation(bad, elf, rev, sections, symbols)
                bad = copy.deepcopy(sections)
                pc, data = bad[0]
                bad[0] = pc, bytes([data[0] ^ 1]) + data[1:]
                with self.assertRaises(ValueError):
                    presentation.compose_presentation(base, elf, rev, bad, symbols)
                owned = copy.deepcopy(base)
                text = "{ extern int dkr_legacy_character_menu(uint8_t*, recomp_context*, unsigned, const uint32_t*); if (dkr_legacy_character_menu(rdram, ctx, 8U, dkr_character_menu_fields)) return; }"
                owned["functionHooks"].append({"function": "sound_play", "beforeVram": "0x80001200", "text": text})
                merged = presentation.compose_presentation(owned, elf, rev, sections, symbols)
                self.assertTrue(merged["functionHooks"][0]["text"].startswith(text + " "))

    def test_sidebar_visual_and_navigation_order_match(self):
        source = (ROOT / "runtime-recomp/src/game/runtime_ui.cpp").read_text()
        policy = (ROOT / "runtime-recomp/src/game/library_ui/policy.hpp").read_text()
        # The walk order and the Mod Library page belong to the library UI policy.
        self.assertRegex(source, r"constexpr auto kSidebarOrder\s*=\s*dkr::library_ui::SidebarOrder;")
        self.assertRegex(source, r"constexpr int kPageModLibrary\s*=\s*dkr::library_ui::LibraryPage;")
        library_page = int(re.search(r"\bLibraryPage\s*=\s*(\d+)", policy).group(1))
        pages = {name: int(value) for name, value in re.findall(r"constexpr int (kPage\w+) = (\d+);", source)}
        pages["kPageModLibrary"] = library_page
        order = re.search(r"\bSidebarOrder\{([\w,\s]+)\}", policy).group(1)
        order = [library_page if page.strip() == "LibraryPage" else int(page) for page in order.split(",")]
        # Launcher and in-game overlay draw their buttons in the order the D-pad
        # walks; the entries after the pages are the actions below them.
        for button in ("LauncherSidebarButton", "SidebarButton"):
            drawn = [
                int(page) if page.isdigit() else pages[page]
                for page in re.findall(r"\b" + button + r'\("[^"]+",\s*(\w+)', source)
            ]
            self.assertTrue(drawn, button)
            self.assertEqual(drawn, order[: len(drawn)], button)

    def test_track_lab_is_in_mods_and_keeps_its_texture_modal(self):
        source = (ROOT / "runtime-recomp/src/game/runtime_ui.cpp").read_text()
        details = (ROOT / "runtime-recomp/src/game/launcher/runtime_details_ui.inl").read_text()
        mods = source.split("void DrawModsHacks(", 1)[1].split("std::string FormatRecordTime", 1)[0]
        textures = details.split("void DrawTexturesPage(float width, bool embedded = false) {", 1)[1].split("\n}\n", 1)[
            0
        ]
        # Track Lab is a section of the mods page and never of the textures page.
        self.assertIn("kModsSectionTrackLab", mods)
        self.assertIn("DrawTrackLabSection(", mods)
        self.assertNotIn("DrawTrackLabSection", textures)
        # One shared single-pack modal, rendered once by each page that reaches it.
        for page in (mods, textures):
            self.assertEqual(page.count("DrawSharedTexturePackModal();"), 1)
        section = source.split("void DrawTrackLabSection(float width, bool locked,", 1)[1]
        section = section.split("void DrawSharedTexturePackModal", 1)[0]
        # The section still owns arming and the auto-boot switch.
        self.assertIn("armed_track_id()", section)
        self.assertIn("set_auto_boot(", section)

    def test_custom_stage_reuses_stock_clock_and_revision_camera(self):
        # The custom early-return hook must not bypass the stock beat override.
        source = ROOT / "runtime-recomp/src/game"
        owner = Source((source / "runtime_legacy_mods.cpp").read_text())
        self.assertIn("dkr_character_select_animation_fraction,p->stage_camera", owner)
        stage = Source((source / "mods/legacy_character_stage.cpp").read_text())
        self.assertLess(
            stage.index("calls.animation_fraction(memory.data(),music.get())"),
            stage.index("calls.animation_override(memory.data(),music.get())"),
        )
        self.assertNotIn("advance_character_select_phase", stage)  # never tick per actor
        for rev in (77, 80):
            payload = Source((source / f"game_payload_v{rev}.cpp").read_text())
            self.assertIn(".stage_camera = cam_get_active_camera,", payload)
            policy = json.loads((ROOT / f"runtime-recomp/dkr.us.v{rev}.recomp-policy.json").read_text())
            clocks = [
                h
                for h in policy["functionHooks"]
                if h["function"] == "obj_loop_char_select" and "dkr_character_select_animation_fraction" in h["text"]
            ]
            self.assertEqual(len(clocks), 1)

    def test_character_menu_composes_without_replacing_native_owners(self):
        for rev in (77, 80):
            fragment = json.loads(
                (ROOT / f"runtime-recomp/legacy-character-menu.v{rev}.recomp-fragment.json").read_text()
            )
            symbols = {f["name"]: {(int(f["address"], 0), f["size"])} for f in fragment["fields"]}
            sections = []
            for name, body in fragment["functions"].items():
                start = int(body["vram"], 0)
                data = bytearray(body["size"])
                for site in fragment["hooks"]:
                    if site["function"] == name:
                        for i, word in enumerate(site["expected"]):
                            struct.pack_into(">I", data, int(site["expectedAt"], 0) - start + 4 * i, int(word, 0))
                body["sha256"] = hashlib.sha256(data).hexdigest()
                sections.append((start, bytes(data)))
                symbols[name] = {(start, len(data))}
            policy = json.loads((ROOT / f"runtime-recomp/dkr.us.v{rev}.recomp-policy.json").read_text())
            # Exact resource commit already authored/validated by its own tests.
            owner = next(h for h in policy["functionHooks"] if h["function"] == "charselect_assign_ai")
            owner["text"] += (
                " extern void dkr_legacy_character_event(uint8_t*, recomp_context*, unsigned, uint32_t); "
                + f"dkr_legacy_character_event(rdram, ctx, 1U, {int(fragment['fields'][3]['address'], 0):#x}U);"
            )
            before = copy.deepcopy(policy)
            result = compose.compose_character_menu(policy, fragment, sections, symbols)
            self.assertEqual(policy, before)
            self.assertEqual(result["instructionPatches"], policy["instructionPatches"])
            for old, new in zip(policy["functionHooks"], result["functionHooks"]):
                if old["function"] == "charselect_assign_ai":
                    self.assertTrue(new["text"].endswith(old["text"]))
                elif old["function"] == "menu_character_select_loop":
                    self.assertTrue(new["text"].startswith(old["text"]))
                else:
                    self.assertEqual(old, new)
            self.assertEqual(len(result["functionHooks"]), len(policy["functionHooks"]) + 7)
            with self.assertRaises(ValueError):
                compose.compose_character_menu(result, fragment, sections, symbols)
            for i in range(len(sections)):
                bad = copy.deepcopy(sections)
                data = bytearray(bad[i][1])
                data[-1] ^= 1
                bad[i] = (bad[i][0], bytes(data))
                with self.assertRaises(ValueError):
                    compose.compose_character_menu(policy, fragment, bad, symbols)
            for site in fragment["hooks"]:
                bad = copy.deepcopy(policy)
                bad["instructionPatches"].append({"vram": site["vram"]})
                with self.assertRaises(ValueError):
                    compose.compose_character_menu(bad, fragment, sections, symbols)
            for field in fragment["fields"]:
                bad = copy.deepcopy(symbols)
                bad[field["name"]] = {(int(field["address"], 0) + 4, field["size"])}
                with self.assertRaises(ValueError):
                    compose.compose_character_menu(policy, fragment, sections, bad)

    def test_character_boundaries_and_original_owners(self):
        for rev in (77, 80):
            fragment = json.loads((ROOT / f"runtime-recomp/legacy-characters.v{rev}.recomp-fragment.json").read_text())
            symbols = {f["name"]: {(int(f["address"], 0), f["size"])} for f in fragment["fields"]}
            sections = []
            for name, body in fragment["functions"].items():
                start = int(body["vram"], 0)
                data = bytearray(body["size"])
                for site in fragment["hooks"]:
                    if site["function"] == name:
                        for i, word in enumerate(site["expected"]):
                            struct.pack_into(">I", data, int(site["vram"], 0) - start + i * 4, int(word, 0))
                body["sha256"] = hashlib.sha256(data).hexdigest()
                sections.append((start, bytes(data)))
                symbols[name] = {(start, len(data))}
            policy = json.loads((ROOT / f"runtime-recomp/dkr.us.v{rev}.recomp-policy.json").read_text())
            before = copy.deepcopy(policy)
            result = compose.compose_characters(policy, fragment, sections, symbols)
            self.assertEqual(policy, before)
            self.assertEqual(result["instructionPatches"], policy["instructionPatches"])
            self.assertEqual(len(result["functionHooks"]), len(policy["functionHooks"]) + 2)
            for old, new in zip(policy["functionHooks"], result["functionHooks"]):
                if old["function"] == "charselect_assign_ai":
                    self.assertTrue(new["text"].startswith(old["text"] + " "))
                else:
                    self.assertEqual(old, new)
            with self.assertRaises(ValueError):
                compose.compose_characters(result, fragment, sections, symbols)
            for index in range(len(sections)):
                bad = copy.deepcopy(sections)
                data = bytearray(bad[index][1])
                data[-1] ^= 1
                bad[index] = (bad[index][0], bytes(data))
                with self.assertRaises(ValueError):
                    compose.compose_characters(policy, fragment, bad, symbols)
            for site in fragment["hooks"]:
                bad = copy.deepcopy(policy)
                bad["instructionPatches"].append({"vram": site["vram"]})
                with self.assertRaises(ValueError):
                    compose.compose_characters(bad, fragment, sections, symbols)
            for field in fragment["fields"]:
                bad = copy.deepcopy(symbols)
                bad[field["name"]] = {(int(field["address"], 0) + 4, field["size"])}
                with self.assertRaises(ValueError):
                    compose.compose_characters(policy, fragment, sections, bad)

    def menu_fixture(self, revision):
        fragment = json.loads((ROOT / f"runtime-recomp/legacy-track-menu.v{revision}.recomp-fragment.json").read_text())
        # No ROM dependency in CI: exercise guards with bounded synthetic
        # bodies, and keep the committed real-input hashes unchanged.
        sections = []
        symbols = {f["name"]: {(int(f["address"], 0), f["size"])} for f in fragment["fields"]}
        for name, body in fragment["functions"].items():
            start = int(body["vram"], 0)
            data = bytearray(body["size"])
            for site in fragment["hooks"]:
                if site["function"] == name:
                    for i, word in enumerate(site["expected"]):
                        struct.pack_into(">I", data, int(site["expectedAt"], 0) - start + i * 4, int(word, 0))
            body["sha256"] = hashlib.sha256(data).hexdigest()
            sections.append((start, bytes(data)))
            symbols[name] = {(start, len(data))}
        policy = json.loads((ROOT / f"runtime-recomp/dkr.us.v{revision}.recomp-policy.json").read_text())
        return policy, fragment, sections, symbols

    def test_menu_preserves_native_owners_and_data_abi(self):
        for rev in (77, 80):
            policy, fragment, sections, symbols = self.menu_fixture(rev)
            before = copy.deepcopy(policy)
            result = compose.compose_track_menu(policy, fragment, sections, symbols)
            self.assertEqual(policy, before)
            self.assertEqual(policy["instructionPatches"], result["instructionPatches"])
            for old, new in zip(policy["functionHooks"], result["functionHooks"]):
                if old["function"] == "load_level_game" and "gameplay_level_begin" in old["text"]:
                    self.assertTrue(new["text"].startswith(old["text"]))
                    self.assertIn("14U, dkr_legacy_fields", new["text"])
                else:
                    self.assertEqual(old, new)
            with self.assertRaises(ValueError):
                compose.compose_track_menu(result, fragment, sections, symbols)
            for old_abi in (1, 2):
                bad = copy.deepcopy(fragment)
                bad["abi"] = old_abi
                with self.assertRaises(ValueError):
                    compose.compose_track_menu(policy, bad, sections, symbols)
            for index in range(len(fragment["fields"]) - 1):
                bad = copy.deepcopy(fragment)
                bad["fields"][index], bad["fields"][index + 1] = bad["fields"][index + 1], bad["fields"][index]
                with self.assertRaises(ValueError):
                    compose.compose_track_menu(policy, bad, sections, symbols)
            for index in range(len(sections)):
                bad = copy.deepcopy(sections)
                data = bytearray(bad[index][1])
                data[-1] ^= 1
                bad[index] = (bad[index][0], bytes(data))
                with self.assertRaises(ValueError):
                    compose.compose_track_menu(policy, fragment, bad, symbols)
            for site in fragment["hooks"]:
                bad = copy.deepcopy(policy)
                bad["instructionPatches"].append({"vram": site["vram"]})
                with self.assertRaises(ValueError):
                    compose.compose_track_menu(bad, fragment, sections, symbols)
            for field in fragment["fields"]:
                bad = copy.deepcopy(symbols)
                bad[field["name"]] = {(int(field["address"], 0), field["size"] + 4)}
                with self.assertRaises(ValueError):
                    compose.compose_track_menu(policy, fragment, sections, bad)

    def fixture(self, revision):
        fragment = json.loads((ROOT / f"runtime-recomp/legacy-mods.v{revision}.recomp-fragment.json").read_text())
        sections = [
            (int(site["vram"], 0), b"".join(struct.pack(">I", int(v, 0)) for v in site["expected"]))
            for site in fragment["sites"] + fragment["assetApis"]
        ]
        return fragment, sections

    def test_verified_entries_compose_without_changing_existing_policy(self):
        for revision in (77, 80):
            fragment, sections = self.fixture(revision)
            policy = json.loads((ROOT / f"runtime-recomp/dkr.us.v{revision}.recomp-policy.json").read_text())
            before = copy.deepcopy(policy)
            after = compose.compose(policy, fragment, sections)
            self.assertEqual(before, policy)
            self.assertEqual(after["instructionPatches"][:-2], before["instructionPatches"])
            for old in before["functionHooks"]:
                matches = [
                    h
                    for h in after["functionHooks"]
                    if h["function"] == old["function"] and h["beforeVram"] == old["beforeVram"]
                ]
                self.assertEqual(len(matches), 1)
                new = matches[0]
                if old["function"] in ("asset_table_load", "asset_load") and "_begin(rdram, ctx)" in old["text"]:
                    self.assertTrue(new["text"].endswith(" " + old["text"]))
                    self.assertEqual(new["reason"], old["reason"])
                else:
                    self.assertEqual(new, old)
            self.assertTrue(all(p["value"] == "0x00000000" for p in after["instructionPatches"][-2:]))
            bridges = [h for h in after["functionHooks"] if "dkr_legacy_pi_start_dma" in h["text"]]
            for site, hook in zip(fragment["sites"], bridges, strict=True):
                self.assertEqual(int(hook["beforeVram"], 0), int(site["vram"], 0) + 8)

    def test_every_instruction_signature_is_required(self):
        for revision in (77, 80):
            fragment, sections = self.fixture(revision)
            for index in range(len(sections)):
                for word in range(3):
                    bad = copy.deepcopy(sections)
                    data = bytearray(bad[index][1])
                    data[word * 4 + 3] ^= 1
                    bad[index] = (bad[index][0], bytes(data))
                    with self.subTest(revision=revision, entry=index, word=word):
                        with self.assertRaises(ValueError):
                            compose.compose({"schemaVersion": 1}, fragment, bad)

    def test_conflicting_sites_and_incomplete_coverage_fail(self):
        for revision in (77, 80):
            fragment, sections = self.fixture(revision)
            for site in fragment["sites"]:
                for offset in (0, 4, 8):
                    address = hex(int(site["vram"], 0) + offset)
                    for field, key in (("instructionPatches", "vram"), ("functionHooks", "beforeVram")):
                        with self.assertRaises(ValueError):
                            compose.compose({"schemaVersion": 1, field: [{key: address}]}, fragment, sections)
            extra = sections + [(0x80001000, sections[0][1][:4])]
            with self.assertRaises(ValueError):
                compose.compose({"schemaVersion": 1}, fragment, extra)
            for key in ("sites", "assetApis"):
                bad = copy.deepcopy(fragment)
                bad[key].pop()
                with self.assertRaises(ValueError):
                    compose.compose({"schemaVersion": 1}, bad, sections)
            for site in fragment["assetApis"]:
                with self.assertRaises(ValueError):
                    compose.compose(
                        {"schemaVersion": 1, "functionHooks": [{"beforeVram": site["vram"]}]}, fragment, sections
                    )

    def test_unmodelled_branch_into_bridge_fails(self):
        for revision in (77, 80):
            fragment, sections = self.fixture(revision)
            for offset in (4, 8):
                destination = int(fragment["sites"][0]["vram"], 0) + offset
                jump = 0x08000000 | ((destination >> 2) & 0x03FFFFFF)
                with self.assertRaises(ValueError):
                    compose.compose({"schemaVersion": 1}, fragment, sections + [(0x80001000, struct.pack(">I", jump))])

    def test_function_bounds_and_manual_function_identity(self):
        for revision in (77, 80):
            fragment, _ = self.fixture(revision)
            symbols = {
                site["function"]: {(int(site["vram"], 0), 12)} for site in fragment["sites"] + fragment["assetApis"]
            }
            symbols[fragment["callTarget"]] = {(int(fragment["callTargetVram"], 0), 12)}
            compose.verify_function_bounds({}, fragment, symbols)
            for name in symbols:
                bad = copy.deepcopy(symbols)
                address, size = next(iter(bad[name]))
                bad[name] = {(address + 4, size)}
                with self.assertRaises(ValueError):
                    compose.verify_function_bounds({}, fragment, bad)
            site = fragment["sites"][1]
            del symbols[site["function"]]
            manual = {"name": site["function"], "vram": site["vram"], "size": "0xC"}
            compose.verify_function_bounds({"manualFunctions": [manual]}, fragment, symbols)

    def test_scene_composition_preserves_existing_owner_and_checks_signatures(self):
        for revision, level, menu, word in (
            (77, 0x8006B250, 0x8006E2E8, 0x81CE3514),
            (80, 0x8006B490, 0x8006E528, 0x81CE3A94),
        ):
            fragment, sections = self.fixture(revision)
            sections += [
                (level, struct.pack(">III", 0x27BDFFA0, 0xAFBF002C, 0xAFB10028)),
                (menu, struct.pack(">III", 0x27BDFFE0, 0x3C0E8012, word)),
            ]
            symbols = {"level_load": {(level, 64)}, "load_level_for_menu": {(menu, 64)}}
            base = json.loads((ROOT / f"runtime-recomp/dkr.us.v{revision}.recomp-policy.json").read_text())
            before = copy.deepcopy(base)
            after = compose.compose_scene_runtime(base, fragment, sections, symbols)
            self.assertEqual(base, before)
            self.assertEqual(len(after["functionHooks"]), len(base["functionHooks"]))
            for old, new in zip(base["functionHooks"], after["functionHooks"], strict=True):
                if int(old["beforeVram"], 0) == level:
                    self.assertTrue(new["text"].startswith(old["text"]))
                    self.assertEqual(new["text"].count("dkr_legacy_scene_begin(rdram, ctx)"), 1)
                else:
                    self.assertEqual(old, new)
            self.assertEqual(base["instructionPatches"], after["instructionPatches"])
            probe = compose.compose_scene_runtime(base, fragment, sections, symbols, True)
            self.assertEqual(probe["functionHooks"][:-1], after["functionHooks"])
            self.assertEqual(probe["functionHooks"][-1]["function"], "load_level_for_menu")
            with self.assertRaises(ValueError):
                compose.compose_scene_runtime(after, fragment, sections, symbols)
            for index in (-1, -2):
                for offset in range(12):
                    broken = copy.deepcopy(sections)
                    data = bytearray(broken[index][1])
                    data[offset] ^= 1
                    broken[index] = (broken[index][0], bytes(data))
                    with self.assertRaises(ValueError):
                        compose.compose_scene_runtime(base, fragment, broken, symbols, True)
            for name in symbols:
                broken = copy.deepcopy(symbols)
                broken[name].add((0x80001000, 64))
                with self.assertRaises(ValueError):
                    compose.compose_scene_runtime(base, fragment, sections, broken, True)
            conflicting = copy.deepcopy(base)
            conflicting["instructionPatches"].append({"vram": hex(menu)})
            with self.assertRaises(ValueError):
                compose.compose_scene_runtime(conflicting, fragment, sections, symbols, True)


if __name__ == "__main__":
    unittest.main()
