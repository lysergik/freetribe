#!/usr/bin/env python3
"""Verify an ElectribeOS sysex log against the P1 hardware gates.

Capture a log with:

    python3 tools/sysex_monitor.py > /tmp/eos-boot.log

Then check a normal boot:

    python3 tools/verify_bringup_log.py /tmp/eos-boot.log

A fault run (DSP held in reset) should be checked with:

    python3 tools/verify_bringup_log.py /tmp/eos-fault.log \
        --require-fault --allow-no-ready

A fallback run should be checked with:

    python3 tools/verify_bringup_log.py /tmp/eos-fallback.log \
        --require-fallback

The script is evidence collection, not a substitute for the board run. A
passing host suite never turns a blocked task into TARGET-VERIFIED.
"""

from __future__ import annotations

import argparse
import contextlib
import io
import re
import sys
from pathlib import Path

BOOT_LINES = (
    ("eos boot", "kernel entered main"),
    ("boot board devices: ok", "board devices"),
    ("boot startup scheduler: ok", "startup task"),
    ("boot tasks display: ok", "display task creation"),
    ("boot tasks panel: ok", "panel task creation"),
    ("boot tasks dsp: ok", "DSP task creation"),
    ("boot tasks midi: ok", "MIDI task creation"),
    ("boot tasks services: ok", "service task set"),
    ("boot panel: ok", "panel task running"),
    ("boot dsp: ok", "DSP task running"),
)

PROFILE = re.compile(r"eos dsp profile period=(\d+) cycles=(\d+)")
ANSI = re.compile(r"\x1b\[[0-9;]*[A-Za-z]")


def load_lines(path: Path) -> list[str]:
    lines = []
    for raw in path.read_text(encoding="utf-8", errors="replace").splitlines():
        line = ANSI.sub("", raw).strip()
        if line and not line.startswith("listening on "):
            lines.append(line)
    return lines


def evaluate(
    lines: list[str],
    require_fallback: bool = False,
    require_fault: bool = False,
    allow_no_ready: bool = False,
    allow_no_profile: bool = False,
) -> int:
    text = "\n".join(lines)
    failures = 0

    missing = [label for needle, label in BOOT_LINES if needle not in text]
    if missing:
        failures += 1
        print("P1.0a/P1.1 boot log: FAIL")
        for label in missing:
            print(f"  missing: {label}")
    else:
        print(f"P1.0a/P1.1 boot log: PASS ({len(BOOT_LINES)} lines)")

    if "eos dsp boot" not in text:
        failures += 1
        print("P1.2 DSP boot start: FAIL (missing eos dsp boot)")
    elif "eos dsp ready" in text or "eos dsp fallback ready" in text:
        print("P1.2 DSP ready: PASS")
    elif allow_no_ready:
        print("P1.2 DSP ready: SKIP (fault run allowed)")
    else:
        failures += 1
        print("P1.2 DSP ready: FAIL (missing eos dsp ready)")

    match = PROFILE.search(text)
    if match:
        print(
            "P1.3 DSP profile: PASS "
            f"(period={match.group(1)}, cycles={match.group(2)})"
        )
    elif allow_no_profile or allow_no_ready:
        print("P1.3 DSP profile: SKIP (fault/fallback run allowed)")
    else:
        failures += 1
        print("P1.3 DSP profile: FAIL (missing eos dsp profile line)")

    has_fallback = "eos dsp fallback:" in text
    has_fallback_ready = "eos dsp fallback ready" in text
    if require_fallback and not (has_fallback and has_fallback_ready):
        failures += 1
        print("P1.2a fallback: FAIL (missing fallback attempt/ready)")
    elif has_fallback and has_fallback_ready:
        print("P1.2a fallback: PASS")
    elif has_fallback:
        print("P1.2a fallback: PARTIAL (attempt seen, no fallback ready)")
    else:
        print("P1.2a fallback: SKIP (no fallback attempt in this run)")

    has_fault = "eos dsp failed" in text or "eos dsp protocol" in text
    if require_fault and not has_fault:
        failures += 1
        print("P1.2 fault: FAIL (missing fault line)")
    elif has_fault:
        print("P1.2 fault: PASS (fault line seen)")
    else:
        print("P1.2 fault: SKIP (no fault in this run)")

    if failures:
        print(f"\n{failures} check(s) failed")
        return 1

    print("\nAll required checks passed for this run")
    return 0


def self_test() -> int:
    normal = [
        "eos boot",
        "boot board devices: ok",
        "boot startup scheduler: ok",
        "boot tasks display: ok",
        "boot tasks panel: ok",
        "boot tasks dsp: ok",
        "boot tasks midi: ok",
        "boot tasks services: ok",
        "boot panel: ok",
        "boot dsp: ok",
        "eos dsp boot",
        "eos dsp ready",
        "eos dsp profile period=48000 cycles=12345",
    ]
    broken = [line for line in normal if line != "boot tasks midi: ok"]
    fault = [
        line
        for line in normal
        if line != "eos dsp ready" and not line.startswith("eos dsp profile")
    ]
    fault.append("eos dsp failed: no ready")
    fallback = normal + [
        "eos dsp fallback: no ready (19764 bytes)",
        "eos dsp fallback ready",
    ]

    with contextlib.redirect_stdout(io.StringIO()):
        normal_rc = evaluate(normal)
        broken_rc = evaluate(broken)
        fault_rc = evaluate(fault, require_fault=True, allow_no_ready=True)
        fallback_rc = evaluate(fallback, require_fallback=True)

    if normal_rc != 0:
        print("self-test: normal boot failed", file=sys.stderr)
        return 1
    if broken_rc == 0:
        print("self-test: missing MIDI line was not detected", file=sys.stderr)
        return 1
    if fault_rc != 0:
        print("self-test: fault run failed", file=sys.stderr)
        return 1
    if fallback_rc != 0:
        print("self-test: fallback run failed", file=sys.stderr)
        return 1

    print("self-test: PASS")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", nargs="?", type=Path, help="captured sysex log")
    parser.add_argument("--self-test", action="store_true")
    parser.add_argument("--require-fallback", action="store_true")
    parser.add_argument("--require-fault", action="store_true")
    parser.add_argument("--allow-no-ready", action="store_true")
    parser.add_argument("--allow-no-profile", action="store_true")
    args = parser.parse_args()

    if args.self_test:
        return self_test()
    if args.log is None:
        parser.error("provide a log file or --self-test")

    return evaluate(
        load_lines(args.log),
        require_fallback=args.require_fallback,
        require_fault=args.require_fault,
        allow_no_ready=args.allow_no_ready,
        allow_no_profile=args.allow_no_profile,
    )


if __name__ == "__main__":
    raise SystemExit(main())
