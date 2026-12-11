#!/usr/bin/env python3
"""Print ElectribeOS debug lines from a MIDI input.

The firmware sends each line as a MIDI sysex message: F0 <text> F7.
Install mido and a MIDI backend first:

    pip install mido python-rtmidi

Usage:

    python3 tools/sysex_monitor.py [port-name-substring]
"""

import sys

try:
    import mido
except ImportError:
    sys.exit("pip install mido python-rtmidi")


def main() -> int:
    wanted = sys.argv[1] if len(sys.argv) > 1 else None
    names = mido.get_input_names()
    if not names:
        sys.exit("no MIDI input found")
    if wanted:
        names = [name for name in names if wanted.lower() in name.lower()]
        if not names:
            sys.exit(f"no MIDI input matches {wanted!r}")

    with mido.open_input(names[0]) as port:
        print(f"listening on {port.name}", flush=True)
        for message in port:
            if message.type == "sysex":
                text = bytes(message.data).decode("ascii", "replace")
                print(text, flush=True)

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
