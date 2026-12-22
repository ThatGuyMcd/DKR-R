#!/usr/bin/env python3
"""scripts/guest_hooks.py on small recompiler-shaped fixtures (no ROM content):
each edit kind, the exactly-once rule, revision values, and the real spec."""

import importlib.util
from pathlib import Path
import shutil
from string import Template
import subprocess
import sys
import tempfile
import textwrap
import unittest

ROOT = Path(__file__).resolve().parents[2]
SPEC = importlib.util.spec_from_file_location("guest_hooks", ROOT / "scripts/guest_hooks.py")
guest_hooks = importlib.util.module_from_spec(SPEC)
sys.modules[SPEC.name] = guest_hooks
SPEC.loader.exec_module(guest_hooks)

GUEST = textwrap.dedent(
    """\
    #include "funcs.h"

    RECOMP_FUNC void draw_thing(uint8_t* rdram, recomp_context* ctx) {
        if (dkr_code_dispatch(rdram, ctx)) return;
        dkr_code_body_draw_thing(rdram, ctx);
    }
    static void dkr_code_body_draw_thing(uint8_t* rdram, recomp_context* ctx) {
        uint64_t hi = 0, lo = 0, result = 0;
        // 0x80001000: beq         $t5, $at, L_80001020
        if (ctx->r13 == ctx->r1) {
            goto L_80001020;
        }
        /* a comment with a } brace */
    L_80001020:
        ctx->r29 = ADD32(ctx->r29, 0X18);
        return;
    }
    RECOMP_FUNC void plain(uint8_t* rdram, recomp_context* ctx) {
        ctx->r2 = 0;
        return;
    }
    """
)


def write(directory: Path, files: dict[str, str]) -> list[Path]:
    for name, text in files.items():
        (directory / name).write_text(text, encoding="utf-8")
    return sorted(directory / name for name in files)


class GuestHookTests(unittest.TestCase):
    def setUp(self):
        self.scratch = tempfile.TemporaryDirectory()
        self.root = Path(self.scratch.name)
        for revision, vram in (("77", 0x8012350C), ("80", 0x80123A8C)):
            kit = self.root / f"modding/reference-us-v{revision}"
            kit.mkdir(parents=True)
            (kit / "data.toml").write_text(
                f'[[section]]\nsymbols = [{{ name = "gCounter", vram = 0x{vram:08X} }}]\n', encoding="utf-8"
            )
        self.guest = self.root / "guest"
        self.guest.mkdir()

    def tearDown(self):
        self.scratch.cleanup()

    def hooks(self, spec: str, revision="77", payload="funcs"):
        path = self.root / "hooks.toml"
        path.write_text("schema = 1\n" + textwrap.dedent(spec), encoding="utf-8")
        return guest_hooks.load(path, revision, payload, self.root)

    def test_entry_returns_and_edits_change_only_the_body(self):
        hooks = self.hooks(
            """
            [[hook]]
            id = "thing"
            function = "draw_thing"
            payloads = ["funcs"]
            entry = '''    int seen=0;
            '''
            returns = 'observe(rdram,{revision}); '
            [[hook.edits]]
            match = "if (ctx->r13 == ctx->r1) {"
            replace = "if (seen || (ctx->r13 == ctx->r1)) {"
            """
        )
        out, problems = guest_hooks.apply(write(self.guest, {"funcs_1.c": GUEST}), hooks)
        self.assertEqual(problems, [])
        text = out["funcs_1.c"]
        self.assertIn(
            "static void dkr_code_body_draw_thing(uint8_t* rdram, recomp_context* ctx) {\n    int seen=0;\n\n", text
        )
        self.assertIn("    observe(rdram,77); return;\n}\nRECOMP_FUNC void plain", text)
        self.assertIn("if (seen || (ctx->r13 == ctx->r1)) {", text)
        # The dispatcher's own early return and the next function are untouched.
        self.assertIn("if (dkr_code_dispatch(rdram, ctx)) return;", text)
        self.assertIn("    ctx->r2 = 0;\n    return;\n}", text)

    def test_function_without_dispatcher_hooks_the_function_itself(self):
        hooks = self.hooks(
            """
            [[hook]]
            id = "plain"
            function = "plain"
            payloads = ["funcs"]
            returns = 'done(); '
            """
        )
        out, problems = guest_hooks.apply(write(self.guest, {"funcs_1.c": GUEST}), hooks)
        self.assertEqual(problems, [])
        self.assertIn("    ctx->r2 = 0;\n    done(); return;\n}", out["funcs_1.c"])

    def test_revision_values_and_symbols(self):
        spec = """
            [[hook]]
            id = "values"
            function = "plain"
            payloads = ["funcs"]
            entry = '''    read({symbol:gCounter}U,{label});
            '''
            [hook.vars.77]
            label = "L_77"
            [hook.vars.80]
            label = "L_80"
            """
        for revision, expected in (("77", "read(0x8012350CU,L_77);"), ("80", "read(0x80123A8CU,L_80);")):
            with self.subTest(revision=revision):
                (hook,) = self.hooks(spec, revision)
                self.assertEqual(hook.entry, f"    {expected}\n")

    def test_unknown_values_fail(self):
        for value in ("{symbol:gMissing}", "{undefined}"):
            with self.subTest(value=value), self.assertRaises(guest_hooks.HookError):
                self.hooks(f"""
                    [[hook]]
                    id = "bad"
                    function = "plain"
                    payloads = ["funcs"]
                    entry = '{value}'
                    """)

    def test_payloads_select_hooks(self):
        spec = """
            [[hook]]
            id = "owned-only"
            function = "plain"
            payloads = ["owned"]
            returns = 'x(); '
            """
        self.assertEqual(self.hooks(spec, payload="funcs"), [])
        self.assertEqual(len(self.hooks(spec, payload="owned")), 1)

    def test_exactly_once(self):
        cases = {
            "missing function": ("absent", {"funcs_1.c": GUEST}, "found 0 times"),
            "function in two files": ("plain", {"funcs_1.c": GUEST, "funcs_2.c": GUEST}, "found 2 times"),
        }
        for label, (function, files, message) in cases.items():
            with self.subTest(label), tempfile.TemporaryDirectory() as directory:
                hooks = self.hooks(f"""
                    [[hook]]
                    id = "once"
                    function = "{function}"
                    payloads = ["funcs"]
                    returns = 'x(); '
                    """)
                _, problems = guest_hooks.apply(write(Path(directory), files), hooks)
                self.assertTrue(any(message in problem for problem in problems), problems)

    def test_edit_must_match_once(self):
        for match in ("not there", "ctx->r"):
            with self.subTest(match=match):
                hooks = self.hooks(f"""
                    [[hook]]
                    id = "edit"
                    function = "draw_thing"
                    payloads = ["funcs"]
                    [[hook.edits]]
                    match = "{match}"
                    replace = "y"
                    """)
                _, problems = guest_hooks.apply(write(self.guest, {"funcs_1.c": GUEST}), hooks)
                self.assertTrue(any("not once" in problem for problem in problems), problems)

    def test_returns_skip_comments_and_literals(self):
        hooks = self.hooks(
            """
            [[hook]]
            id = "fence"
            function = "plain"
            payloads = ["funcs"]
            returns = 'x(); '
            """
        )
        head, tail = GUEST.split("    ctx->r2 = 0;\n")
        text = head + "    // return; in a comment\n    log(\"return;\"); log('r');\n    ctx->r2 = 0;\n" + tail
        out, problems = guest_hooks.apply(write(self.guest, {"funcs_1.c": text}), hooks)
        self.assertEqual(problems, [])
        hooked = out["funcs_1.c"]
        self.assertIn('    // return; in a comment\n    log("return;");', hooked)
        self.assertEqual(hooked.count("x(); return;"), 1)

    def test_unbraced_return_is_refused(self):
        hooks = self.hooks(
            """
            [[hook]]
            id = "fence"
            function = "plain"
            payloads = ["funcs"]
            returns = 'x(); '
            """
        )
        head, tail = GUEST.split("    ctx->r2 = 0;\n")
        for statement in ("if (ctx->r4 == 0) return;", "if (ctx->r4 == 0)\n        return;", "else return;"):
            with self.subTest(statement=statement):
                text = head + "    " + statement + "\n    ctx->r2 = 0;\n" + tail
                _, problems = guest_hooks.apply(write(self.guest, {"funcs_1.c": text}), hooks)
                self.assertTrue(any("unbraced return" in problem for problem in problems), problems)

    def test_returns_needs_a_return(self):
        hooks = self.hooks(
            """
            [[hook]]
            id = "fence"
            function = "draw_thing"
            payloads = ["funcs"]
            returns = 'x(); '
            """
        )
        head, tail = GUEST.split("    return;\n}\nRECOMP_FUNC void plain")
        text = head + "}\nRECOMP_FUNC void plain" + tail
        _, problems = guest_hooks.apply(write(self.guest, {"funcs_1.c": text}), hooks)
        self.assertTrue(any("has no return" in problem for problem in problems), problems)

    def test_apply_writes_hooked_files_and_list(self):
        (self.root / "hooks.toml").write_text(
            'schema = 1\n[[hook]]\nid = "p"\nfunction = "plain"\npayloads = ["funcs"]\nreturns = "x(); "\n',
            encoding="utf-8",
        )
        write(self.guest, {"funcs_1.c": GUEST, "funcs_2.c": "int unrelated;\n"})
        out = self.root / "out"
        original = guest_hooks.ROOT
        guest_hooks.ROOT = self.root
        try:
            status = guest_hooks.main(
                [
                    "apply",
                    "--spec",
                    str(self.root / "hooks.toml"),
                    "--in",
                    str(self.guest),
                    "--out",
                    str(out),
                    "--revision",
                    "77",
                    "--payload",
                    "funcs",
                ]
            )
        finally:
            guest_hooks.ROOT = original
        self.assertEqual(status, 0)
        self.assertEqual((out / "hooked.txt").read_text(encoding="utf-8"), "funcs_1.c\n")
        self.assertFalse((out / "funcs_2.c").exists())
        self.assertEqual((self.guest / "funcs_1.c").read_text(encoding="utf-8"), GUEST)


# Synthetic filter chain and command list. The original pull is a counting
# stub, so the test can detect both a spurious read and a lost playback call.
VOICE = Template("""
#include <stdint.h>
#define RECOMP_FUNC
typedef int32_t gpr;
typedef struct { gpr r2, r4, r5, r7, r29; } recomp_context;
static gpr words[160], pulls, resumed;
#define MEM_W(offset, base) words[((base) + (offset)) / 4]
enum { ENV = 64, RESAMPLE = 160, DECODER = 256, STACK = 352, CURSOR = 432, TABLE = 512, STALE = 12345 };

static void $pull(uint8_t* rdram, recomp_context* ctx) {
    ++pulls;
    ctx->r2 = MEM_W(0x14, ctx->r29) + (ctx->r7 ? 8 : 0);
}
RECOMP_FUNC void alEnvmixerPull(uint8_t* rdram, recomp_context* ctx) {
    switch (ctx->r5) {
$branches
    }
}
RECOMP_FUNC void alLoadParam(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = MEM_W(0x28, ctx->r4);
}

static int check(int branch, int playing, int first, int memin, int table, int samples, int expected_pulls) {
    recomp_context ctx = {-1, ENV, branch, samples, STACK};
    MEM_W(0, ENV) = RESAMPLE;
    MEM_W(0, RESAMPLE) = DECODER;
    MEM_W(0x3C, ENV) = 1;
    MEM_W(0x48, ENV) = playing;
    MEM_W(0x28, DECODER) = table;
    MEM_W(0x40, DECODER) = first;
    MEM_W(0x44, DECODER) = memin;
    MEM_W(0x14, STACK) = CURSOR;
    pulls = resumed = 0;
    alEnvmixerPull(0, &ctx);
    return pulls == expected_pulls && resumed == branch && ctx.r2 == CURSOR + (samples ? 8 * expected_pulls : 0)
        && MEM_W(0x28, DECODER) == table;
}
static int parameter(int op, int first, int memin, int table, int expected) {
    recomp_context ctx = {-1, DECODER, op, 0, STACK};
    MEM_W(0x28, DECODER) = table;
    MEM_W(0x40, DECODER) = first;
    MEM_W(0x44, DECODER) = memin;
    alLoadParam(0, &ctx);
    return ctx.r2 == expected && MEM_W(0x28, DECODER) == expected
        && MEM_W(0x40, DECODER) == first && MEM_W(0x44, DECODER) == memin;
}
int main(void) {
    const int branches[] = {6, 12, 15};
    for (int i = 0; i < 3; ++i) {
        int site = branches[i];
        if (!check(site, 0, 1, 0, STALE, 48, 0)) return 1;
        if (!check(site, 0, 1, 0, 0, 48, 0)) return 2;
        if (!check(site, 1, 1, 0, TABLE, 48, 1)) return 3;
        if (!check(site, 0, 1, 24, TABLE, 48, 1)) return 4;
        if (!check(site, 0, 0, 0, TABLE, 48, 1)) return 5;
        if (!check(site, 0, 1, 0, STALE, 0, 1)) return 6;
    }
    if (!check(18, 1, 0, 24, TABLE, 48, 1)) return 7;

    if (!parameter(4, 1, 24, TABLE, TABLE)) return 8;
    if (!parameter(5, 1, 0, STALE, STALE)) return 9;
    if (!parameter(4, 1, 0, STALE, 0)) return 10;
    if (!parameter(4, 1, 0, 0, 0)) return 11;
    if (!parameter(4, 0, 0, TABLE, TABLE)) return 12;
    return 0;
}
""")


class RepositorySpecTests(unittest.TestCase):
    def test_unstarted_voice_controls(self):
        compiler = shutil.which("clang") or shutil.which("cc") or shutil.which("gcc")
        if not compiler:
            self.skipTest("needs a C compiler for the synthetic voice controls")
        spec = ROOT / "runtime-recomp/guest-hooks/hooks.toml"
        ids = {"unstarted-voice-subframe", "unstarted-voice-reset"}
        for revision, pull in (("77", "static_3_800CAC5C"), ("80", "static_3_800CB1BC")):
            branches = "\n".join(
                f"    case {site}: {pull}(rdram, ctx);\n        goto after_{site};\n"
                f"    after_{site}: resumed = {site}; return;"
                for site in (6, 12, 15, 18)
            )
            fixture = VOICE.substitute(pull=pull, branches=branches)
            for payload in ("funcs", "owned"):
                with self.subTest(revision=revision, payload=payload), tempfile.TemporaryDirectory() as tmp:
                    hooks = [h for h in guest_hooks.load(spec, revision, payload) if h.id in ids]
                    self.assertEqual({h.id for h in hooks}, ids)
                    out, problems = guest_hooks.apply(write(Path(tmp), {"voice.c": fixture}), hooks)
                    self.assertEqual(problems, [])
                    source = Path(tmp) / "checked.c"
                    source.write_text(out["voice.c"], encoding="utf-8")
                    exe = Path(tmp) / ("voice.exe" if sys.platform == "win32" else "voice")
                    subprocess.run([compiler, "-std=c11", str(source), "-o", str(exe)], cwd=tmp, check=True, timeout=30)
                    subprocess.run([str(exe)], cwd=tmp, check=True, timeout=10)

    def test_top_four_is_an_ordinary_race_draw_only(self):
        spec = ROOT / "runtime-recomp/guest-hooks/hooks.toml"
        for revision in guest_hooks.REVISIONS:
            for payload in guest_hooks.PAYLOADS:
                hooks = [h for h in guest_hooks.load(spec, revision, payload) if h.id == "offline-top-four"]
                if payload != "funcs":
                    self.assertEqual(hooks, [])
                    continue
                (hook,) = hooks
                self.assertEqual(hook.function, "hud_main_race")
                position = "    hud_race_position(rdram, ctx);"
                body = guest_hooks.hooked_body(position, hook)
                self.assertEqual(body.count(position), 1)
                self.assertEqual(body.count("dkr_offline_top_four("), 1)
                self.assertLess(body.index(position), body.index("dkr_offline_top_four("))
                self.assertIn(f"#if {revision} == 77 || {revision} == 80", body[body.index(position) :])
                self.assertIn(f", {revision}U", body[body.index(position) :])
                self.assertIn("top_four_viewer, &top_four, hud_element_render);", body)
                self.assertIn(f"0x{guest_hooks.symbols(revision)['gHudSilverCoinRace']:08X}U", body)
                self.assertNotIn("{symbol:", body)
                for invalid in ("", position + position):
                    with self.assertRaises(guest_hooks.HookError):
                        guest_hooks.hooked_body(invalid, hook)

    def test_top_four_preserves_the_viewer_across_the_retail_call(self):
        compiler = shutil.which("clang") or shutil.which("cc") or shutil.which("gcc")
        if not compiler:
            self.skipTest("needs a C compiler for the two US HUD callers")
        spec = ROOT / "runtime-recomp/guest-hooks/hooks.toml"
        # Compile the real hook with its header first seen at block scope, just
        # like the ordinary guest C translation unit. The owner is separate.
        caller = """#include "recomp.h"
#define RECOMP_FUNC
void hud_element_render(uint8_t *ram, recomp_context *ctx) { ++ctx->draws; }
void hud_race_position(uint8_t *ram, recomp_context *ctx) { ++ctx->positions; ctx->r5 = 99; }
RECOMP_FUNC void hud_main_race(uint8_t* rdram, recomp_context* ctx) {
    hud_race_position(rdram, ctx);
}
"""
        owner = Template("""#include "mods/offline_top_four.h"
extern void hud_main_race(uint8_t*, recomp_context*);
extern void hud_element_render(uint8_t*, recomp_context*);
void dkr_offline_top_four(uint8_t *ram, recomp_context *ctx, uint32_t viewer,
                          const dkr_top_four_symbols *s, dkr_race_hud_draw draw) {
    if (viewer != 42 || ctx->r5 != 99 || ctx->positions != 1 ||
        draw != hud_element_render || s->revision != $revision ||
        s->order != $gRacersByPosition || s->participants != $gRacersByPort ||
        s->player_hud != $gPlayerHud || s->assets != $gAssetHudElements ||
        s->stale != $gAssetHudElementStaleCounter || s->task != $gSPTaskNum || s->matrices != $gMatrixHeap)
        return;
    draw(ram, ctx);
}
int main(void) {
    recomp_context ctx = {42, 0, 0};
    hud_main_race(0, &ctx);
    return ctx.positions != 1 || ctx.draws != 1 || ctx.r5 != 99;
}
""")
        for revision in guest_hooks.REVISIONS:
            with self.subTest(revision=revision), tempfile.TemporaryDirectory() as tmp:
                work = Path(tmp)
                hooks = [h for h in guest_hooks.load(spec, revision, "funcs") if h.id == "offline-top-four"]
                out, problems = guest_hooks.apply(write(work, {"caller.c": caller}), hooks)
                self.assertEqual(problems, [])
                symbols = {k: f"0x{v:08X}U" for k, v in guest_hooks.symbols(revision).items()}
                write(
                    work,
                    {
                        "recomp.h": (
                            "#pragma once\n#include <stdint.h>\n"
                            "typedef struct { uint32_t r5, positions, draws; } recomp_context;\n"
                        ),
                        "checked.c": out["caller.c"],
                        "owner.c": owner.substitute(symbols, revision=revision),
                    },
                )
                exe = work / ("hud.exe" if sys.platform == "win32" else "hud")
                includes = ["-I.", "-I", str(ROOT / "runtime-recomp/src/game")]
                subprocess.run(
                    [compiler, "-std=c11", *includes, "checked.c", "owner.c", "-o", str(exe)],
                    cwd=work,
                    check=True,
                    timeout=30,
                )
                subprocess.run([str(exe)], cwd=work, check=True, timeout=10)

    def test_eight_drivers_finish_all_laps(self):
        spec = ROOT / "runtime-recomp/guest-hooks/hooks.toml"
        for revision in guest_hooks.REVISIONS:
            for payload in guest_hooks.PAYLOADS:
                with self.subTest(revision=revision, payload=payload):
                    hooks = guest_hooks.load(spec, revision, payload)
                    selected = [h for h in hooks if h.id == "owned-eight-wait-for-last-driver"]
                    if payload != "owned":
                        self.assertFalse(selected)
                        continue
                    self.assertEqual(len(selected), 1)
                    self.assertEqual(selected[0].function, "race_check_finish")
                    self.assertEqual(len(selected[0].edits), 1)
                    before, after = selected[0].edits[0]
                    self.assertEqual(before, "ctx->r15 = ADD32(ctx->r24, -0X1);")
                    self.assertEqual(
                        after, "ctx->r15 = ADD32(ctx->r24, (ctx->r25 == 8 && ctx->r24 == 8) ? 0 : -0X1);"
                    )

    def test_spec_loads_for_every_payload_and_revision(self):
        spec = ROOT / "runtime-recomp/guest-hooks/hooks.toml"
        for revision in guest_hooks.REVISIONS:
            for payload in guest_hooks.PAYLOADS:
                with self.subTest(revision=revision, payload=payload):
                    self.assertTrue(guest_hooks.load(spec, revision, payload))


if __name__ == "__main__":
    unittest.main()
