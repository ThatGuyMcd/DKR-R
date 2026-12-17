import unittest

from scripts.render_frame_gate import match_presentmon, score

START = 17_000_000_000


def sample(slot, version, *, source="display", delay=0, flags=0):
    return {
        "event": source,
        "steady_ns": START + round(slot * 1_000_000_000 / 30) + delay,
        "id": slot,
        "dependency": slot,
        "value0": version,
        "value2": 0,
        "value3": flags,
    }


class RenderFrameGateTests(unittest.TestCase):
    def test_rational_30hz_cadence_stays_on_schedule(self):
        frames = 180
        report = score([sample(i, i + 1) for i in range(frames)], START, frames, 1000, "display")
        self.assertTrue(report["display_qualified"])
        self.assertEqual(frames, report["on_time_frames"])

    def test_late_frame_and_repeated_source_fail(self):
        frames = [sample(0, 1), sample(1, 2, delay=7_000_000), sample(2, 2), sample(3, 3)]
        report = score(frames, START, 4, 1000, "display")
        self.assertFalse(report["display_qualified"])
        self.assertEqual([1, 2], report["missed_slots"])
        self.assertEqual(1, report["late_or_early_frames"])
        self.assertEqual(1, report["repeated_sources"])

    def test_missing_display_provenance_and_unknown_source_fail(self):
        samples = [sample(0, 1, source="present_return"), sample(1, 0, flags=2)]
        report = score(samples, START, 2, 1000, "display")
        self.assertEqual([0, 1], report["missed_slots"])
        self.assertEqual(1, report["unusable_frames"])
        self.assertFalse(report["display_qualified"])

    def test_successful_returns_are_diagnostic_only(self):
        report = score([sample(0, 1, source="present_return")], START, 1, 1000, "present_return")
        self.assertTrue(report["cadence_passed"])
        self.assertFalse(report["display_qualified"])

    def test_phase_slip_does_not_reanchor_the_clock(self):
        frames = [sample(0, 1)] + [sample(i + 1, i + 2) for i in range(1, 8)]
        report = score(frames, START, 9, 1000, "display")
        self.assertEqual([1], report["missed_slots"])
        self.assertFalse(report["cadence_passed"])

    def test_presentmon_requires_a_displayed_match_inside_the_swap(self):
        rows = [
            sample(0, 40, source="present_submit", delay=-4_000_000),
            sample(0, 40, source="present_return", delay=-2_000_000),
        ]
        etw = {
            "ProcessID": "51",
            "SwapChainAddress": "0x9010",
            "Dropped": "0",
            "QPCTime": str((START - 3_000_000) // 100),
            "msUntilDisplayed": "3.0",
            "EtwEventsLost": "0",
            "EtwBuffersLost": "0",
            "OverflowedPresents": "0",
        }
        visible = match_presentmon(rows, [etw], 51, 10_000_000)
        self.assertTrue(score(visible, START, 1, 1000, "display")["display_qualified"])
        self.assertEqual([], match_presentmon(rows, [dict(etw, Dropped="1")], 51, 10_000_000))
        self.assertEqual([], match_presentmon(rows, [dict(etw, QPCTime=str(START // 100))], 51, 10_000_000))
        with self.assertRaisesRegex(ValueError, "Ambiguous"):
            match_presentmon(rows, [etw, etw], 51, 10_000_000)
        with self.assertRaisesRegex(ValueError, "missing ETW data"):
            match_presentmon(rows, [dict(etw, EtwEventsLost="1")], 51, 10_000_000)
