#!/usr/bin/env python3
"""Load the SysEx bootloader, then a kernel, through an Electribe 2.

The first stage is the Hacktribe Freetribe loader: it receives a small raw
image at 0x80000000 and executes it. The second stage is this repository's
`sysex_boot` image, which receives a flat kernel image in DDR at 0xC0000000
and jumps there.

Usage:
    python3 tools/sysex_boot.py build/sysex_boot/sysex_boot.bin \
        build/kernel/kernel.raw.bin

The loader is deliberately a separate tool from the kernel. The kernel image
is not a firmware update file and must not be sent through the normal Korg
pattern/global SysEx path.
"""

from __future__ import annotations

import argparse
import hashlib
import struct
import sys
import time
from pathlib import Path

SYSEX_SOX = 0xF0
SYSEX_EOX = 0xF7
HEADER = bytes([0x42, 0x30, 0x00, 0x01, 0x24])

CMD_SEARCH = 0x50
CMD_SET_ADDRESS = 0x53
CMD_WRITE = 0x54
CMD_EXECUTE = 0x57
CMD_READY = 0x59
CMD_ACK = 0x21
CMD_ERROR = 0x22

BOOT_ENTRY = 0x80000000
KERNEL_ENTRY = 0xC0000000
KERNEL_END = 0xC4000000
BOOT_MAX_SIZE = 0x1C000
KERNEL_MAX_SIZE = KERNEL_END - KERNEL_ENTRY


def syx_enc(data: bytes) -> bytes:
    """Encode bytes the way the Korg SysEx codec does (7 data bits/byte)."""
    if not data:
        return b""

    out = bytearray()
    block = bytearray()
    header = 0
    count = 0

    for value in data:
        header |= (value >> 7) << count
        block.append(value & 0x7F)
        count += 1
        if count == 7:
            out.append(header)
            out.extend(block)
            block.clear()
            header = 0
            count = 0

    if count:
        out.append(header)
        out.extend(block)

    return bytes(out)


def _strip_kernel_trailer(data: bytes) -> bytes:
    if len(data) < 64 or data[-64:-56] != b"FTKERNL1":
        return data

    trailer = data[-64:]
    size_text = trailer[16:24]
    checksum_text = trailer[24:32]

    try:
        payload_size = int(size_text, 16)
    except ValueError as exc:
        raise ValueError("kernel trailer has an invalid payload size") from exc

    payload = data[:-64]
    if payload_size != len(payload):
        raise ValueError(
            f"kernel trailer says {payload_size} bytes, file has {len(payload)}"
        )

    checksum = hashlib.sha256(payload).hexdigest()[:8].upper().encode("ascii")
    if checksum != checksum_text:
        raise ValueError(
            "kernel trailer checksum does not match the payload "
            f"({checksum_text.decode(errors='replace')} != {checksum.decode()})"
        )

    return payload


def load_bootloader(path: Path) -> bytes:
    data = path.read_bytes()
    if not data:
        raise ValueError(f"bootloader is empty: {path}")
    if len(data) > BOOT_MAX_SIZE:
        raise ValueError(
            f"bootloader is {len(data)} bytes, larger than the {BOOT_MAX_SIZE} "
            "byte on-chip image window"
        )
    return data


def load_kernel(path: Path) -> bytes:
    data = path.read_bytes()
    data = _strip_kernel_trailer(data)

    if not data:
        raise ValueError(f"kernel is empty: {path}")
    if len(data) > KERNEL_MAX_SIZE:
        raise ValueError(
            f"kernel is {len(data)} bytes, larger than the {KERNEL_MAX_SIZE} "
            "byte DDR load window"
        )
    if data[:4] == b"\x7fELF":
        raise ValueError("kernel is an ELF file; use the flat .bin image")

    return data


def _chunks(data: bytes, size: int):
    for offset in range(0, len(data), size):
        yield offset, data[offset : offset + size]


class ElectribeLoader:
    def __init__(self, in_port: str | None, out_port: str | None):
        try:
            import mido
        except ImportError as exc:
            raise SystemExit(
                "mido is required: python3 -m pip install mido python-rtmidi"
            ) from exc

        self.mido = mido
        self.in_name = in_port or self._choose_port(mido, "input")
        self.out_name = out_port or self._choose_port(mido, "output")
        self.inport = mido.open_input(self.in_name)
        self.outport = mido.open_output(self.out_name)

    @staticmethod
    def _choose_port(mido, direction: str) -> str:
        if direction == "input":
            names = mido.get_input_names()
        else:
            names = mido.get_output_names()

        if not names:
            raise SystemExit(f"no MIDI {direction} ports found")

        for name in names:
            if "electribe" in name.lower():
                return name
        return names[0]

    def close(self) -> None:
        self.inport.close()
        self.outport.close()

    def send(self, data: bytes) -> None:
        self.outport.send(self.mido.Message("sysex", data=list(data)))

    def wait(self, timeout: float = 10.0) -> bytes:
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            for message in self.inport.iter_pending():
                if message.type == "sysex":
                    return bytes(message.bytes())
            time.sleep(0.005)
        raise TimeoutError("timed out waiting for a SysEx response")

    def search(self) -> bytes:
        self.send(bytes([0x42, CMD_SEARCH, 0x00, 0x00]))
        response = self.wait(5.0)
        if response[:4] != bytes([SYSEX_SOX, 0x42, CMD_SEARCH, 0x01]):
            raise RuntimeError(
                f"unexpected search response: {response.hex(' ')}"
            )
        return response

    def pivot(self) -> None:
        self.send(HEADER + bytes([0x58]) + syx_enc(bytes(8)))
        time.sleep(1.0)

    def test_magic(self) -> None:
        self.send(HEADER + bytes([0x64, 0x01, 0x23, 0x45, 0x67]))
        response = self.wait(5.0)
        if response[5:9] != bytes([0x76, 0x54, 0x32, 0x10]):
            raise RuntimeError(
                "Hacktribe Freetribe loader did not answer the magic word; "
                f"got {response.hex(' ')}"
            )

    def _expect_ack(self, response: bytes, what: str) -> None:
        if len(response) < 6 or response[5] != CMD_ACK:
            raise RuntimeError(f"{what} failed: {response.hex(' ')}")

    def load_first_stage(self, image: bytes, chunk_size: int = 256) -> None:
        padded = image
        if len(padded) % chunk_size:
            padded += bytes(chunk_size - (len(padded) % chunk_size))

        total = len(padded) // chunk_size
        for index, offset in enumerate(range(0, len(padded), chunk_size)):
            chunk = padded[offset : offset + chunk_size]
            self.send(HEADER + bytes([CMD_WRITE]) + syx_enc(chunk))
            self._expect_ack(self.wait(), f"first-stage chunk {index + 1}/{total}")

    def execute_bootloader(self) -> None:
        self.send(
            HEADER
            + bytes([CMD_EXECUTE])
            + syx_enc(struct.pack("<II", BOOT_ENTRY, 0))
        )

        deadline = time.monotonic() + 15.0
        while time.monotonic() < deadline:
            try:
                response = self.wait(deadline - time.monotonic())
            except TimeoutError:
                break
            if len(response) > 5 and response[5] == CMD_READY:
                return

        raise RuntimeError("bootloader did not send its ready message")

    def set_address(self, address: int, length: int) -> None:
        self.send(
            HEADER
            + bytes([CMD_SET_ADDRESS])
            + syx_enc(struct.pack("<II", address, length))
        )
        self._expect_ack(self.wait(), f"set address 0x{address:08X}")

    def write_chunk(self, address: int, chunk: bytes) -> None:
        self.set_address(address, len(chunk))
        self.send(HEADER + bytes([CMD_WRITE]) + syx_enc(chunk))
        self._expect_ack(self.wait(), f"write 0x{address:08X}")

    def load_kernel(self, image: bytes, chunk_size: int = 256) -> None:
        total = (len(image) + chunk_size - 1) // chunk_size
        for index, (offset, chunk) in enumerate(_chunks(image, chunk_size), 1):
            self.write_chunk(KERNEL_ENTRY + offset, chunk)
            if index == 1 or index == total or index % 100 == 0:
                print(f"  kernel chunk {index}/{total}")

    def execute_kernel(self) -> None:
        self.send(
            HEADER
            + bytes([CMD_EXECUTE])
            + syx_enc(struct.pack("<II", KERNEL_ENTRY, 0))
        )
        self._expect_ack(self.wait(), "kernel execute")


def _self_test() -> None:
    assert syx_enc(b"") == b""
    assert syx_enc(bytes(7)) == bytes(8)
    assert syx_enc(bytes(8)) == bytes(10)
    assert syx_enc(bytes([0x80])) == bytes([0x01, 0x00])
    assert syx_enc(bytes([0x80]) + bytes(7)) == bytes([0x01]) + bytes(9)
    assert syx_enc(bytes(7) + bytes([0x80])) == bytes(8) + bytes([0x01, 0x00])

    payload = b"ABC" * 10
    trailer = (
        b"FTKERNL1"
        + b"00000001"
        + f"{len(payload):08X}".encode("ascii")
        + hashlib.sha256(payload).hexdigest()[:8].upper().encode("ascii")
        + b" " * 32
    )
    assert _strip_kernel_trailer(payload + trailer) == payload

    bad_checksum = trailer[:24] + b"00000000" + trailer[32:]
    try:
        _strip_kernel_trailer(payload + bad_checksum)
    except ValueError:
        pass
    else:
        raise AssertionError("bad kernel trailer was accepted")

    print("sysex_boot self-test: PASS")


def _list_ports() -> None:
    try:
        import mido
    except ImportError as exc:
        raise SystemExit(
            "mido is required: python3 -m pip install mido python-rtmidi"
        ) from exc

    print("MIDI inputs:")
    for name in mido.get_input_names():
        print(f"  {name}")
    print("MIDI outputs:")
    for name in mido.get_output_names():
        print(f"  {name}")


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("bootloader", nargs="?", type=Path,
                        default=Path("build/sysex_boot/sysex_boot.bin"))
    parser.add_argument("kernel", nargs="?", type=Path,
                        default=Path("build/kernel/kernel.raw.bin"))
    parser.add_argument("--in-port")
    parser.add_argument("--out-port")
    parser.add_argument("--chunk", type=int, default=256,
                        help="kernel chunk size in bytes (default: 256)")
    parser.add_argument("--first-stage-chunk", type=int, default=256,
                        help="Hacktribe loader chunk size (default: 256)")
    parser.add_argument("--dry-run", action="store_true")
    parser.add_argument("--self-test", action="store_true")
    parser.add_argument("--list-ports", action="store_true")
    args = parser.parse_args(argv)

    if args.self_test:
        _self_test()
        return 0
    if args.list_ports:
        _list_ports()
        return 0

    if not args.bootloader.is_file():
        parser.error(f"bootloader not found: {args.bootloader}")
    if not args.kernel.is_file():
        parser.error(f"kernel not found: {args.kernel}")
    if args.chunk < 1 or args.chunk > 1024:
        parser.error("--chunk must be between 1 and 1024")
    if args.first_stage_chunk < 1 or args.first_stage_chunk > 1024:
        parser.error("--first-stage-chunk must be between 1 and 1024")

    boot = load_bootloader(args.bootloader)
    kernel = load_kernel(args.kernel)

    print(f"bootloader: {args.bootloader} ({len(boot)} bytes)")
    print(f"kernel:     {args.kernel} ({len(kernel)} bytes)")
    print(f"entry:      0x{KERNEL_ENTRY:08X}")

    if args.dry_run:
        return 0

    loader = ElectribeLoader(args.in_port, args.out_port)
    try:
        print(f"MIDI input:  {loader.in_name}")
        print(f"MIDI output: {loader.out_name}")

        print("searching for the Electribe...")
        loader.search()
        print("pivoting to the Hacktribe Freetribe loader...")
        loader.pivot()
        loader.test_magic()
        print("loading the SysEx bootloader...")
        loader.load_first_stage(boot, args.first_stage_chunk)
        print("executing the SysEx bootloader...")
        loader.execute_bootloader()
        print("loading the kernel...")
        loader.load_kernel(kernel, args.chunk)
        print("executing the kernel...")
        loader.execute_kernel()
        print("done")
    finally:
        loader.close()

    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, RuntimeError, TimeoutError, ValueError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        raise SystemExit(1)
