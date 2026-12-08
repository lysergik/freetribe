#!/usr/bin/env python3
"""Attribute an icount histogram to functions and operations.

icount reports every instruction address it stepped on and how often it was
there; this joins that against the disassembly of the same binary and answers
three questions about the counted region:

  * how many instructions it was,
  * which functions they were in,
  * how many of them were floating point arithmetic.

The last one is the number the target cares about: the Blackfin has no FPU,
so every mulss here is a library call there. The ARM side is the same story.

    python3 icount_report.py bench_pcs pcs.txt [--top 15]
"""

import argparse
import collections
import re
import subprocess
import sys

FLOAT_ARITH = {
    "addss", "subss", "mulss", "divss", "sqrtss", "minss", "maxss",
    "addps", "subps", "mulps", "divps", "sqrtps", "minps", "maxps",
    "addsd", "subsd", "mulsd", "divsd", "sqrtsd", "minsd", "maxsd",
}

LIBM = {"sinf", "cosf", "tanf", "expf", "logf", "powf", "sinf@plt",
        "sin", "cos", "exp", "pow", "log", "sqrt", "sqrtf"}

# gcc -O1 emits the SSE scalar opcodes above; anything else is integer work,
# moves or branches.


def load_symbols(binary):
    """(start, size, name) for every function, sorted by address."""
    out = subprocess.run(["nm", "-n", "-S", "--defined-only", binary],
                         capture_output=True, text=True, check=True)
    symbols = []
    for line in out.stdout.splitlines():
        parts = line.split()
        if len(parts) == 4 and parts[2] in ("T", "t", "W", "w"):
            symbols.append((int(parts[0], 16), int(parts[1], 16), parts[3]))
    symbols.sort()
    return symbols


def load_instructions(binary):
    """address -> (mnemonic, target) from objdump."""
    out = subprocess.run(["objdump", "-d", "--no-show-raw-insn", binary],
                         capture_output=True, text=True, check=True)
    instructions = {}
    pattern = re.compile(r"^\s*([0-9a-f]+):\s+(\S+)\s*(.*)$")
    for line in out.stdout.splitlines():
        match = pattern.match(line)
        if not match:
            continue
        address = int(match.group(1), 16)
        mnemonic = match.group(2)
        operand = match.group(3).strip()
        instructions[address] = (mnemonic, operand)
    return instructions


def symbol_for(symbols, address):
    """The function an address falls in, by binary search."""
    low, high = 0, len(symbols) - 1
    found = "<unknown>"
    while low <= high:
        mid = (low + high) // 2
        start, size, name = symbols[mid]
        if address < start:
            high = mid - 1
        elif address >= start + max(size, 1):
            low = mid + 1
        else:
            found = name
            break
    return found


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("binary")
    parser.add_argument("histogram")
    parser.add_argument("--top", type=int, default=12)
    args = parser.parse_args()

    symbols = load_symbols(args.binary)
    instructions = load_instructions(args.binary)

    total = 0
    float_ops = 0
    libm_calls = 0
    per_function = collections.Counter()
    float_per_function = collections.Counter()
    distinct = 0

    with open(args.histogram) as handle:
        for line in handle:
            parts = line.split()
            if not parts or parts[0] != "pc":
                continue
            address = int(parts[1], 16)
            hits = int(parts[2])
            distinct += 1
            total += hits
            name = symbol_for(symbols, address)
            per_function[name] += hits

            mnemonic, operand = instructions.get(address, ("?", ""))
            base = mnemonic.split("\t")[0]

            if base in FLOAT_ARITH:
                float_ops += hits
                float_per_function[name] += hits
            elif base.startswith("call"):
                target = operand.split("<")[-1].rstrip(">").split("@")[0]
                if target in LIBM:
                    libm_calls += hits

    if total == 0:
        print("no instructions in the histogram")
        return 1

    print(f"instructions   {total}")
    print(f"distinct       {distinct}")
    print(f"float arith    {float_ops}  ({100.0 * float_ops / total:.1f} %)")
    print(f"libm calls     {libm_calls}")
    print()
    print(f"{'function':40s} {'instr':>12s} {'%':>6s} {'float':>12s}")
    for name, hits in per_function.most_common(args.top):
        print(f"{name:40s} {hits:12d} {100.0 * hits / total:5.1f}% "
              f"{float_per_function[name]:12d}")

    return 0


if __name__ == "__main__":
    sys.exit(main())
