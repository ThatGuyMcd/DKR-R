#!/usr/bin/env python3
"""Score an externally anchored 30 Hz rendering window from a frame trace."""

import argparse
from bisect import bisect_right
import csv
from decimal import Decimal, InvalidOperation
import json
from pathlib import Path

COLUMNS = ("event", "steady_ns", "id", "dependency", "value0", "value1", "value2", "value3")
SECOND_NS = 1_000_000_000
RATE = 30
PRESENTMON_COLUMNS = {
    "ProcessID",
    "SwapChainAddress",
    "Dropped",
    "QPCTime",
    "msUntilDisplayed",
    "EtwEventsLost",
    "EtwBuffersLost",
    "OverflowedPresents",
}


def match_presentmon(rows, presentmon, process_id, frequency):
    """Join v1 ETW display events to a unique runtime swap invocation."""
    if process_id <= 0 or frequency <= 0:
        raise ValueError("Expected a positive PID and QueryPerformanceCounter frequency")
    ends = {}
    intervals = []
    for row in sorted(rows, key=lambda row: int(row["steady_ns"])):
        key = (row["id"], row["dependency"], row["value2"])
        time_ns = int(row["steady_ns"])
        if row["event"] == "present_submit":
            ends[key] = time_ns
        elif row["event"] == "present_return" and key in ends:
            start = ends.pop(key)
            if (int(row["value3"]) & 4) == 0:
                intervals.append((start, time_ns, row))
    intervals.sort(key=lambda interval: interval[0])
    if any(next_start < end for (_, end, _), (next_start, _, _) in zip(intervals, intervals[1:])):
        raise ValueError("Overlapping runtime swaps cannot be matched by time")
    starts = [start for start, _, _ in intervals]
    matched = {}
    swapchain = None
    for row in presentmon:
        if any(int(row[key]) for key in ("EtwEventsLost", "EtwBuffersLost", "OverflowedPresents")):
            raise ValueError("PresentMon reported missing ETW data")
        if int(row["ProcessID"]) != process_id or row["Dropped"] != "0":
            continue
        qpc = int(row["QPCTime"])
        start_ns = qpc * SECOND_NS // frequency
        i = bisect_right(starts, start_ns) - 1
        if i < 0 or start_ns > intervals[i][1]:
            continue
        if i in matched or (swapchain is not None and row["SwapChainAddress"] != swapchain):
            raise ValueError("Ambiguous ETW presentation during the runtime swap")
        display_delay = Decimal(row["msUntilDisplayed"])
        if not display_delay.is_finite() or display_delay <= 0:
            continue
        swapchain = row["SwapChainAddress"]
        displayed_ns = start_ns + int(display_delay * 1_000_000)
        matched[i] = dict(intervals[i][2], event="display", steady_ns=displayed_ns)
    return list(matched.values())


def score(rows, start_ns, expected, tolerance_us, event):
    if start_ns < 0 or expected <= 0 or not 0 <= tolerance_us < SECOND_NS // (2_000 * RATE):
        raise ValueError("Expected a non-negative start, a positive frame count and a tolerance below half a frame")
    window_tolerance = tolerance_us * 1_000 * RATE
    slots = set()
    duplicate_sources = late = unknown = reordered = extra = 0
    last_version = 0
    end_in_rate_ns = (expected - 1) * SECOND_NS + SECOND_NS // 2

    for row in sorted((row for row in rows if row["event"] == event), key=lambda row: int(row["steady_ns"])):
        phase = (int(row["steady_ns"]) - start_ns) * RATE
        if phase < -window_tolerance or phase >= end_in_rate_ns:
            continue
        version = int(row["value0"])
        flags = int(row["value3"])
        if version <= 0 or flags or int(row["value2"]):
            unknown += 1
            continue
        if version == last_version:
            duplicate_sources += 1
            continue
        if version < last_version:
            reordered += 1
            continue
        last_version = version
        slot = (phase + SECOND_NS // 2) // SECOND_NS
        if abs(phase - slot * SECOND_NS) > window_tolerance:
            late += 1
            continue
        if slot in slots:
            extra += 1
            continue
        slots.add(slot)
    missed = sorted(set(range(expected)) - slots)
    cadence_passed = not (missed or duplicate_sources or late or unknown or reordered or extra)
    return {
        "source": event,
        "expected_frames": expected,
        "on_time_frames": len(slots),
        "missed_slots": missed,
        "late_or_early_frames": late,
        "repeated_sources": duplicate_sources,
        "out_of_order_sources": reordered,
        "unusable_frames": unknown,
        "extra_frames_in_slot": extra,
        "cadence_passed": cadence_passed,
        "display_qualified": event == "display" and cadence_passed,
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("trace", type=Path)
    parser.add_argument("--start-ns", type=int, required=True, help="Intended display slot zero in trace clock")
    parser.add_argument("--frames", type=int, required=True)
    parser.add_argument("--tolerance-us", type=int, default=1_000)
    source = parser.add_mutually_exclusive_group()
    source.add_argument("--diagnostic-swapchain", action="store_true", help="Score submit returns for diagnosis only")
    source.add_argument("--presentmon-v1", type=Path, help="Join Windows QPC display events from a v1 CSV")
    parser.add_argument("--process-id", type=int, default=0)
    parser.add_argument("--qpc-frequency", type=int, default=0)
    args = parser.parse_args()
    event = "present_return" if args.diagnostic_swapchain else "display"
    try:
        with args.trace.open(newline="", encoding="utf-8-sig") as stream:
            rows = csv.DictReader(stream)
            if tuple(rows.fieldnames or ()) != COLUMNS:
                raise ValueError("Unrecognized renderer trace columns")
            trace = list(rows)
        if args.presentmon_v1:
            with args.presentmon_v1.open(newline="", encoding="utf-8-sig") as stream:
                presentmon = csv.DictReader(stream)
                if not PRESENTMON_COLUMNS.issubset(presentmon.fieldnames or ()):
                    raise ValueError("Expected PresentMon v1 CSV with --qpc_time and --track_etw_status")
                trace = match_presentmon(trace, presentmon, args.process_id, args.qpc_frequency)
        result = score(trace, args.start_ns, args.frames, args.tolerance_us, event)
    except (OSError, ValueError, TypeError, InvalidOperation) as error:
        parser.error(str(error))
    print(json.dumps(result, indent=2))
    return 0 if result["cadence_passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
