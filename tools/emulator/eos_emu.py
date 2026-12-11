#!/usr/bin/env python3
"""
ElectribeOS firmware emulator.

Runs the ARM kernel image under Unicorn with just enough of the AM1802
peripherals to reach the scheduler and the panel/display tasks.  Debug logs
are captured from both the semihosting SVC path and the TRS MIDI UART.

The emulator is deliberately a host-side development tool: it is not a
cycle-accurate model of the AM1802 and it does not emulate the Blackfin DSP.
"""

from __future__ import annotations

import argparse
import os
import struct
import sys
from dataclasses import dataclass, field
from typing import Callable

try:
    from unicorn import (
        Uc,
        UcError,
        UC_ARCH_ARM,
        UC_MODE_ARM,
        UC_HOOK_CODE,
        UC_HOOK_INTR,
        UC_HOOK_MEM_READ,
        UC_HOOK_MEM_WRITE,
        UC_MEM_READ,
        UC_MEM_WRITE,
        UC_PROT_ALL,
    )
    from unicorn import arm_const as arm
except ImportError as exc:  # pragma: no cover - dependency message
    raise SystemExit("unicorn is required: python3 -m pip install unicorn") from exc


RAM_BASE = 0xC0000000
RAM_SIZE = 0x04000000
SRAM_BASE = 0x80000000
SRAM_SIZE = 0x00020000
HIGH_VECTOR_BASE = 0xFFFF0000
HIGH_VECTOR_SIZE = 0x00002000
LOW_VECTOR_BASE = 0x00000000
LOW_VECTOR_SIZE = 0x00001000
MMIO_BASE = 0x01C00000
MMIO_SIZE = 0x00400000
AINTC_BASE = 0xFFFEE000
AINTC_SIZE = 0x00002000
EMIFA_BASE = 0x66000000
EMIFA_SIZE = 0x00001000
EMIFA_CTRL_BASE = 0x68000000
EMIFA_CTRL_SIZE = 0x00001000
DSP_HOST_BASE = 0x60000000
DSP_HOST_SIZE = 0x00001000

UART0_BASE = 0x01C42000
UART1_BASE = 0x01D0C000
TIMER0_BASE = 0x01C20000
TIMER1_BASE = 0x01C21000
TIMER2_BASE = 0x01F0C000
TIMER3_BASE = 0x01F0D000
SPI0_BASE = 0x01C41000
SPI1_BASE = 0x01F0E000
GPIO_BASE = 0x01E26000

SYS_INT_UART0 = 25
SYS_INT_UART1 = 53
SYS_INT_TIMER0_12 = 21

SH_SYS_WRITE0 = 0x04
SH_SYS_EXIT = 0x18
SH_SEMIHOSTING_MAGIC = 0x123456

UART_RBR = 0x00
UART_THR = 0x00
UART_IER = 0x04
UART_IIR = 0x08
UART_FCR = 0x08
UART_LCR = 0x0C
UART_MCR = 0x10
UART_LSR = 0x14
UART_MSR = 0x18
UART_SCR = 0x1C
UART_DLL = 0x20
UART_DLH = 0x24
UART_PWREMU = 0x30

UART_IER_ERBI = 0x01
UART_IER_ETBEI = 0x02
UART_IER_ELSI = 0x04

SPI_SPIGCR0 = 0x00
SPI_SPIGCR1 = 0x04
SPI_SPIINT0 = 0x08
SPI_SPIFLG = 0x10
SPI_SPIDAT0 = 0x38
SPI_SPIDAT1 = 0x3C
SPI_SPIBUF = 0x40

GPIO_DIR = 0x10
GPIO_OUT_DATA = 0x14
GPIO_SET_DATA = 0x18
GPIO_CLR_DATA = 0x1C
GPIO_IN_DATA = 0x20
GPIO_BANK_STRIDE = 0x28

TIMER_TIM12 = 0x10
TIMER_TIM34 = 0x14
TIMER_PRD12 = 0x18
TIMER_PRD34 = 0x1C
TIMER_TCR = 0x20
TIMER_TGCR = 0x24
TIMER_INTCTLSTAT = 0x44


@dataclass
class Uart:
    base: int
    name: str
    ier: int = 0
    lcr: int = 0
    fcr: int = 0
    rx_fifo: bytearray = field(default_factory=bytearray)
    tx_stream: bytearray = field(default_factory=bytearray)
    tx_pending: bool = False

    def iir(self) -> int:
        if (self.ier & UART_IER_ETBEI) and self.tx_pending:
            return 0x02  # THR empty
        if (self.ier & UART_IER_ERBI) and self.rx_fifo:
            return 0x04  # received data available
        return 0x01  # no interrupt pending

    def lsr(self) -> int:
        value = 0x60  # THRE | TEMT
        if self.rx_fifo:
            value |= 0x01
        return value


@dataclass
class Timer:
    base: int
    name: str
    prd12: int = 0
    tim12: int = 0
    tcr: int = 0
    tgcr: int = 0
    intctlstat: int = 0
    prd12_pending: bool = False

    @property
    def enabled(self) -> bool:
        return (self.tcr & 0xC0) != 0


class Lcd:
    WIDTH = 128
    HEIGHT = 64

    def __init__(self) -> None:
        self.page = 0
        self.column = 0
        self.command_mode = True
        self.display_on = False
        self.framebuffer = bytearray(self.WIDTH * self.HEIGHT // 8)

    def set_command_mode(self, command: bool) -> None:
        self.command_mode = command

    def write(self, byte: int) -> None:
        if self.command_mode:
            self.command(byte)
        else:
            self.data(byte)

    def command(self, command: int) -> None:
        if 0xB0 <= command <= 0xB7:
            self.page = command & 0x07
        elif 0x10 <= command <= 0x1F:
            self.column = (self.column & 0x0F) | ((command & 0x0F) << 4)
        elif 0x00 <= command <= 0x0F:
            self.column = (self.column & 0xF0) | (command & 0x0F)
        elif command == 0xAF:
            self.display_on = True
        elif command == 0xAE:
            self.display_on = False

    def data(self, byte: int) -> None:
        if self.page < 8 and self.column < self.WIDTH:
            self.framebuffer[self.page * self.WIDTH + self.column] = byte
        self.column = (self.column + 1) & 0x7F

    def write_pbm(self, path: str) -> None:
        with open(path, "wb") as handle:
            handle.write(b"P1\n# ElectribeOS LCD\n128 64\n")
            for y in range(self.HEIGHT):
                row = []
                for x in range(self.WIDTH):
                    page = y // 8
                    bit = y % 8
                    value = self.framebuffer[page * self.WIDTH + x]
                    row.append("1" if value & (1 << bit) else "0")
                handle.write((" ".join(row) + "\n").encode("ascii"))


class SysExLog:
    """Incremental F0..F7 parser for the debug log stream."""

    def __init__(self, raw_path: str | None = None) -> None:
        self.buffer = bytearray()
        self.raw_path = raw_path
        self.raw = open(raw_path, "wb") if raw_path else None
        self.messages: list[bytes] = []

    def feed(self, byte: int) -> str | None:
        if self.raw:
            self.raw.write(bytes([byte]))
            self.raw.flush()
        if byte == 0xF0:
            self.buffer = bytearray([byte])
            return None
        if not self.buffer:
            return None
        self.buffer.append(byte)
        if byte == 0xF7:
            message = bytes(self.buffer)
            self.buffer = bytearray()
            self.messages.append(message)
            return self.format(message)
        if len(self.buffer) > 4096:
            self.buffer = bytearray()
        return None

    @staticmethod
    def format(message: bytes) -> str | None:
        if len(message) < 5 or message[1] != 0x7D or message[2] != 0x01:
            return None
        kind = message[3]
        if kind == 0x01 and len(message) >= 7:
            text = message[6:-1].decode("utf-8", "replace")
            return f"[log {message[4]:02x}] {text}"
        if kind == 0x05:
            return "[pong] " + message[4:-1].decode("ascii", "replace")
        return None

    def close(self) -> None:
        if self.raw:
            self.raw.close()


class ElectribeEmulator:
    def __init__(self, elf_path: str, trace: bool = False) -> None:
        self.elf_path = elf_path
        self.trace = trace
        self.uc = Uc(UC_ARCH_ARM, UC_MODE_ARM)
        try:
            self.uc.ctl_set_cpu_model(arm.UC_CPU_ARM_926)
        except Exception:
            pass

        self.symbols = self._load_symbols()
        self.uart = {
            UART0_BASE: Uart(UART0_BASE, "uart0"),
            UART1_BASE: Uart(UART1_BASE, "uart1"),
        }
        self.timers = {
            TIMER0_BASE: Timer(TIMER0_BASE, "timer0"),
            TIMER1_BASE: Timer(TIMER1_BASE, "timer1"),
            TIMER2_BASE: Timer(TIMER2_BASE, "timer2"),
            TIMER3_BASE: Timer(TIMER3_BASE, "timer3"),
        }
        self.lcd = Lcd()
        self.logs = SysExLog()
        self.gpio_out = [0] * 9
        self.gpio_in = [0] * 9
        self.gpio_in[4] = 1 << 15  # GP8.15 high: board is ready
        self.spi_buf = 0
        self.spi_flg = 0x200
        self.cycles = 0
        self.last_cycles = 0
        self.pending_irqs: list[int] = []
        self.active_irq: int | None = None
        self.timer_accum: dict[int, float] = {}
        self.irq_count = 0
        self.svc_count = 0
        self.exited = False
        self.exit_code = 0
        self.pc = 0
        self._code_handlers: dict[int, Callable[[int], None]] = {}
        self._tick_switch: int | None = None

        self._map_memory()
        self._load_elf()
        self._install_hooks()

    # ------------------------------------------------------------------
    # Loading

    def _load_symbols(self) -> dict[str, int]:
        import subprocess

        symbols: dict[str, int] = {}
        try:
            output = subprocess.check_output(
                ["arm-none-eabi-nm", self.elf_path],
                stderr=subprocess.DEVNULL,
                text=True,
            )
        except Exception:
            return symbols
        for line in output.splitlines():
            parts = line.split()
            if len(parts) == 3:
                try:
                    symbols[parts[2]] = int(parts[0], 16)
                except ValueError:
                    pass
        return symbols

    def _map_memory(self) -> None:
        for base, size in (
            (LOW_VECTOR_BASE, LOW_VECTOR_SIZE),
            (SRAM_BASE, SRAM_SIZE),
            (RAM_BASE, RAM_SIZE),
            (HIGH_VECTOR_BASE, HIGH_VECTOR_SIZE),
            (MMIO_BASE, MMIO_SIZE),
            (AINTC_BASE, AINTC_SIZE),
            (EMIFA_BASE, EMIFA_SIZE),
            (EMIFA_CTRL_BASE, EMIFA_CTRL_SIZE),
            (DSP_HOST_BASE, DSP_HOST_SIZE),
        ):
            self.uc.mem_map(base, size, UC_PROT_ALL)

    def _load_elf(self) -> None:
        with open(self.elf_path, "rb") as handle:
            data = handle.read()
        if data[:4] != b"\x7fELF" or data[4] != 1 or data[5] != 1:
            raise SystemExit(f"{self.elf_path}: not a 32-bit little-endian ELF")
        phoff = struct.unpack_from("<I", data, 28)[0]
        phentsize = struct.unpack_from("<H", data, 42)[0]
        phnum = struct.unpack_from("<H", data, 44)[0]
        for index in range(phnum):
            offset = phoff + index * phentsize
            p_type, p_offset, p_vaddr, _p_paddr, p_filesz, p_memsz, _flags, _align = (
                struct.unpack_from("<IIIIIIII", data, offset)
            )
            if p_type != 1:
                continue
            if p_filesz:
                self.uc.mem_write(p_vaddr, data[p_offset : p_offset + p_filesz])
        self.entry = struct.unpack_from("<I", data, 24)[0]

    def _install_hooks(self) -> None:
        self.uc.hook_add(UC_HOOK_INTR, self._hook_intr)
        self.uc.hook_add(
            UC_HOOK_MEM_READ,
            self._hook_mem_read,
            begin=MMIO_BASE,
            end=MMIO_BASE + MMIO_SIZE - 1,
        )
        self.uc.hook_add(
            UC_HOOK_MEM_WRITE,
            self._hook_mem_write,
            begin=MMIO_BASE,
            end=MMIO_BASE + MMIO_SIZE - 1,
        )
        self.uc.hook_add(
            UC_HOOK_MEM_READ | UC_HOOK_MEM_WRITE,
            self._hook_aintc,
            begin=AINTC_BASE,
            end=AINTC_BASE + AINTC_SIZE - 1,
        )
        self._install_port_handlers()
        self.uc.hook_add(UC_HOOK_CODE, self._hook_code)

    def _find_insns(self, start: int, end: int, opcode: int) -> list[int]:
        found = []
        for address in range(start, end, 4):
            try:
                insn = int.from_bytes(self.uc.mem_read(address, 4), "little")
            except UcError:
                break
            if insn == opcode:
                found.append(address)
        return found

    def _find_tick_switch(self, start: int, target: int) -> int | None:
        for address in range(start, start + 0x40, 4):
            try:
                insn = int.from_bytes(self.uc.mem_read(address, 4), "little")
            except UcError:
                break
            if (insn & 0x0F000000) != 0x0B000000:
                continue
            offset = insn & 0xFFFFFF
            if offset & 0x800000:
                offset -= 0x1000000
            if address + 8 + (offset << 2) == target:
                return address
        return None

    def _install_port_handlers(self) -> None:
        start = self.symbols.get("xPortStartScheduler")
        end = self.symbols.get("vPortPauseTick")
        if start is None or end is None:
            return
        for opcode, handler in (
            (0xE8DE7FFF, self._emulate_restore_context),
            (0xE9CE7FFE, self._emulate_save_context),
            (0xE94D2000, self._emulate_store_user_sp),
        ):
            for address in self._find_insns(start, end, opcode):
                self._code_handlers[address] = handler
        tick = self.symbols.get("vPortTickISR")
        target = self.symbols.get("vTaskSwitchContext")
        if tick is not None and target is not None:
            self._tick_switch = self._find_tick_switch(tick, target)

    # ------------------------------------------------------------------
    # CPU helpers

    def read_reg(self, reg: int) -> int:
        return self.uc.reg_read(reg)

    def write_reg(self, reg: int, value: int) -> None:
        self.uc.reg_write(reg, value & 0xFFFFFFFF)

    def _hook_code(self, uc, address, size, user_data) -> None:
        if self.trace and address == self.symbols.get("main"):
            print(f"[emu] reached main at 0x{address:08x}", file=sys.stderr)
        handler = self._code_handlers.get(address)
        if handler is not None:
            handler(address)
            return
        if self._tick_switch is not None and address == self._tick_switch:
            # The port's tick ISR updates pxCurrentTCB but does not restore the
            # new task's stack. Let the idle task's yield perform the switch.
            self.write_reg(arm.UC_ARM_REG_PC, address + 4)

    def _emulate_restore_context(self, address: int) -> None:
        base = self.read_reg(arm.UC_ARM_REG_LR)
        words = [int.from_bytes(self.uc.mem_read(base + i * 4, 4), "little") for i in range(15)]
        for index, value in enumerate(words[:13]):
            self.write_reg(getattr(arm, f"UC_ARM_REG_R{index}"), value)
        cpsr = self.read_reg(arm.UC_ARM_REG_CPSR)
        sys_cpsr = (cpsr & ~0x1F) | 0x1F
        self.write_reg(arm.UC_ARM_REG_CPSR, sys_cpsr)
        self.write_reg(arm.UC_ARM_REG_SP, words[13])
        self.write_reg(arm.UC_ARM_REG_LR, words[14])
        self.write_reg(arm.UC_ARM_REG_CPSR, cpsr)
        self.write_reg(arm.UC_ARM_REG_LR, base)
        self.write_reg(arm.UC_ARM_REG_PC, address + 4)

    def _emulate_store_user_sp(self, address: int) -> None:
        svc_sp = self.read_reg(arm.UC_ARM_REG_SP)
        cpsr = self.read_reg(arm.UC_ARM_REG_CPSR)
        self.write_reg(arm.UC_ARM_REG_CPSR, (cpsr & ~0x1F) | 0x1F)
        user_sp = self.read_reg(arm.UC_ARM_REG_SP)
        self.write_reg(arm.UC_ARM_REG_CPSR, cpsr)
        self.uc.mem_write(svc_sp - 4, user_sp.to_bytes(4, "little"))
        self.write_reg(arm.UC_ARM_REG_PC, address + 4)

    def _emulate_save_context(self, address: int) -> None:
        base = self.read_reg(arm.UC_ARM_REG_LR)
        words = [0] * 15
        for index in range(1, 15):
            words[index] = self.read_reg(getattr(arm, f"UC_ARM_REG_R{index}"))
        cpsr = self.read_reg(arm.UC_ARM_REG_CPSR)
        sys_cpsr = (cpsr & ~0x1F) | 0x1F
        self.write_reg(arm.UC_ARM_REG_CPSR, sys_cpsr)
        words[13] = self.read_reg(arm.UC_ARM_REG_SP)
        words[14] = self.read_reg(arm.UC_ARM_REG_LR)
        self.write_reg(arm.UC_ARM_REG_CPSR, cpsr)
        for index in range(1, 15):
            self.uc.mem_write(base + index * 4, words[index].to_bytes(4, "little"))
        self.write_reg(arm.UC_ARM_REG_PC, address + 4)

    def _hook_intr(self, uc, intno, user_data) -> None:
        if intno == 2:  # SVC
            self._handle_svc()
            return
        if intno in (3, 4):  # prefetch / data abort
            pc = self.read_reg(arm.UC_ARM_REG_PC)
            print(f"\n[emu] abort {intno} at 0x{pc:08x}", file=sys.stderr)
            raise SystemExit(2)

    def _handle_svc(self) -> None:
        pc = self.read_reg(arm.UC_ARM_REG_PC)
        r0 = self.read_reg(arm.UC_ARM_REG_R0)
        r1 = self.read_reg(arm.UC_ARM_REG_R1)
        r12 = self.read_reg(arm.UC_ARM_REG_R12)
        self.svc_count += 1
        try:
            insn = int.from_bytes(self.uc.mem_read(pc, 4), "little")
        except UcError:
            insn = 0
        # Unicorn reports the SVC instruction address; the architectural return
        # address is the following instruction.
        return_pc = pc + 4 if (insn & 0x0F000000) == 0x0F000000 else pc
        if r12 == SH_SEMIHOSTING_MAGIC:
            if r0 == SH_SYS_WRITE0:
                text = self._read_c_string(r1)
                if text:
                    print(text, end="", flush=True)
            elif r0 == SH_SYS_EXIT:
                self.exited = True
                self.exit_code = 0
            self.write_reg(arm.UC_ARM_REG_PC, return_pc)
            return
        # FreeRTOS taskYIELD is a real SWI: the CPU enters SVC mode, saves the
        # caller's CPSR in SPSR and puts the return address in LR_svc.  Do the
        # same here; jumping to vPortYield in System mode corrupts the task
        # frame because portSAVE_CONTEXT expects a banked SVC stack.
        yield_addr = self.symbols.get("vPortYield")
        if yield_addr:
            cpsr = self.read_reg(arm.UC_ARM_REG_CPSR)
            self.write_reg(arm.UC_ARM_REG_CPSR, (cpsr & ~0x1F) | 0x13 | 0x80)
            self.write_reg(arm.UC_ARM_REG_SPSR, cpsr)
            self.write_reg(arm.UC_ARM_REG_LR, return_pc)
            self.write_reg(arm.UC_ARM_REG_PC, yield_addr)
        else:
            self.write_reg(arm.UC_ARM_REG_PC, return_pc)

    def _read_c_string(self, address: int, limit: int = 512) -> str:
        data = bytearray()
        for offset in range(limit):
            try:
                byte = self.uc.mem_read(address + offset, 1)[0]
            except UcError:
                break
            if byte == 0:
                break
            data.append(byte)
        return data.decode("utf-8", "replace")

    # ------------------------------------------------------------------
    # Memory-mapped peripherals

    def _hook_mem_read(self, uc, access, address, size, value, user_data):
        data = self._read_mmio(address, size)
        if data is None:
            return False
        uc.mem_write(address, data)
        return True

    def _hook_mem_write(self, uc, access, address, size, value, user_data):
        self._write_mmio(address, size, value & ((1 << (size * 8)) - 1))
        return False

    def _queue_irq(self, number: int) -> None:
        if number not in self.pending_irqs:
            self.pending_irqs.append(number)

    @staticmethod
    def _uart_irq(uart: Uart) -> int:
        return SYS_INT_UART1 if uart.base == UART1_BASE else SYS_INT_UART0

    def _hook_aintc(self, uc, access, address, size, value, user_data):
        if access == UC_MEM_WRITE:
            self.active_irq = None
            return False
        offset = address - AINTC_BASE
        if offset == 0x904:  # HIPIR2
            value = self.active_irq if self.active_irq is not None else 0xFFFFFFFF
            uc.mem_write(address, self._pack(value, size))
            return True
        return False

    def _read_mmio(self, address: int, size: int) -> bytes | None:
        self._advance()

        if UART0_BASE <= address < UART0_BASE + 0x1000:
            return self._read_uart(self.uart[UART0_BASE], address - UART0_BASE, size)
        if UART1_BASE <= address < UART1_BASE + 0x1000:
            return self._read_uart(self.uart[UART1_BASE], address - UART1_BASE, size)

        if SPI0_BASE <= address < SPI0_BASE + 0x1000:
            return self._read_spi(address - SPI0_BASE, size)

        if GPIO_BASE <= address < GPIO_BASE + 0x1000:
            return self._read_gpio(address - GPIO_BASE, size)

        for base, timer in self.timers.items():
            if base <= address < base + 0x1000:
                return self._read_timer(timer, address - base, size)

        if AINTC_BASE <= address < AINTC_BASE + AINTC_SIZE:
            offset = address - AINTC_BASE
            if offset == 0x904:  # HIPIR2
                value = self.active_irq if self.active_irq is not None else 0xFFFFFFFF
                return self._pack(value, size)
            return None

        if DSP_HOST_BASE <= address < DSP_HOST_BASE + DSP_HOST_SIZE:
            return self._pack(0, size)
        if EMIFA_BASE <= address < EMIFA_BASE + EMIFA_SIZE:
            return self._pack(0, size)
        if EMIFA_CTRL_BASE <= address < EMIFA_CTRL_BASE + EMIFA_CTRL_SIZE:
            return None

        return None

    def _write_mmio(self, address: int, size: int, value: int) -> None:
        self._advance()

        if UART0_BASE <= address < UART0_BASE + 0x1000:
            self._write_uart(self.uart[UART0_BASE], address - UART0_BASE, value)
            return
        if UART1_BASE <= address < UART1_BASE + 0x1000:
            self._write_uart(self.uart[UART1_BASE], address - UART1_BASE, value)
            return

        if SPI0_BASE <= address < SPI0_BASE + 0x1000:
            self._write_spi(address - SPI0_BASE, value)
            return

        if GPIO_BASE <= address < GPIO_BASE + 0x1000:
            self._write_gpio(address - GPIO_BASE, value)
            return

        for base, timer in self.timers.items():
            if base <= address < base + 0x1000:
                self._write_timer(timer, address - base, value)
                return

    @staticmethod
    def _pack(value: int, size: int) -> bytes:
        return int(value & 0xFFFFFFFF).to_bytes(4, "little")[:size]

    # UART -------------------------------------------------------------

    def _read_uart(self, uart: Uart, offset: int, size: int) -> bytes:
        if offset == UART_RBR:
            if uart.rx_fifo:
                value = uart.rx_fifo.pop(0)
                if uart.rx_fifo and (uart.ier & UART_IER_ERBI):
                    self._queue_irq(self._uart_irq(uart))
            else:
                value = 0
        elif offset == UART_IIR:
            value = uart.iir()
        elif offset == UART_LSR:
            value = uart.lsr()
        elif offset == UART_IER:
            value = uart.ier
        elif offset == UART_LCR:
            value = uart.lcr
        elif offset == UART_FCR:
            value = uart.fcr
        else:
            value = 0
        return self._pack(value, size)

    def _write_uart(self, uart: Uart, offset: int, value: int) -> None:
        if offset == UART_THR:
            byte = value & 0xFF
            uart.tx_stream.append(byte)
            if uart.base == UART1_BASE:
                line = self.logs.feed(byte)
                if line:
                    print(line, flush=True)
            else:
                sys.stdout.buffer.write(bytes([byte]))
                sys.stdout.buffer.flush()
            if uart.ier & UART_IER_ETBEI:
                uart.tx_pending = True
                self._queue_irq(self._uart_irq(uart))
        elif offset == UART_IER:
            uart.ier = value & 0xFF
            uart.tx_pending = bool(uart.ier & UART_IER_ETBEI)
            if uart.tx_pending:
                self._queue_irq(self._uart_irq(uart))
            if (uart.ier & UART_IER_ERBI) and uart.rx_fifo:
                self._queue_irq(self._uart_irq(uart))
        elif offset == UART_FCR:
            uart.fcr = value
            if value & 0x02:  # RX FIFO reset
                uart.rx_fifo.clear()
        elif offset == UART_LCR:
            uart.lcr = value
        elif offset in (UART_DLL, UART_DLH, UART_MCR, UART_SCR, UART_PWREMU):
            pass

    def inject_uart_rx(self, base: int, data: bytes) -> None:
        uart = self.uart[base]
        uart.rx_fifo.extend(data)
        if uart.ier & UART_IER_ERBI:
            self._queue_irq(self._uart_irq(uart))

    # SPI --------------------------------------------------------------

    def _read_spi(self, offset: int, size: int) -> bytes:
        if offset == SPI_SPIBUF:
            value = self.spi_buf & 0x7FFFFFFF
        elif offset == SPI_SPIFLG:
            value = self.spi_flg
        else:
            value = 0
        return self._pack(value, size)

    def _write_spi(self, offset: int, value: int) -> None:
        if offset == SPI_SPIDAT0:
            byte = value & 0xFF
            self.spi_buf = byte
            self.spi_flg = 0x200
            # LCD command/data is pin 130: GPIO register 4, bit 1.
            command = not bool(self.gpio_out[4] & (1 << 1))
            self.lcd.set_command_mode(command)
            self.lcd.write(byte)

    # GPIO -------------------------------------------------------------

    def _read_gpio(self, offset: int, size: int) -> bytes:
        if offset == GPIO_IN_DATA:
            value = self.gpio_in[0]
        elif offset >= GPIO_IN_DATA and (offset - GPIO_IN_DATA) % GPIO_BANK_STRIDE == 0:
            bank = (offset - GPIO_IN_DATA) // GPIO_BANK_STRIDE
            if 0 <= bank < len(self.gpio_in):
                value = self.gpio_in[bank] | self.gpio_out[bank]
            else:
                value = 0
        elif offset == GPIO_OUT_DATA:
            value = self.gpio_out[0]
        elif offset >= GPIO_OUT_DATA and (offset - GPIO_OUT_DATA) % GPIO_BANK_STRIDE == 0:
            bank = (offset - GPIO_OUT_DATA) // GPIO_BANK_STRIDE
            value = self.gpio_out[bank] if bank < len(self.gpio_out) else 0
        else:
            value = 0
        return self._pack(value, size)

    def _write_gpio(self, offset: int, value: int) -> None:
        for bank in range(len(self.gpio_out)):
            set_addr = GPIO_SET_DATA + bank * GPIO_BANK_STRIDE
            clr_addr = GPIO_CLR_DATA + bank * GPIO_BANK_STRIDE
            out_addr = GPIO_OUT_DATA + bank * GPIO_BANK_STRIDE
            if offset == set_addr:
                self.gpio_out[bank] |= value
            elif offset == clr_addr:
                self.gpio_out[bank] &= ~value
            elif offset == out_addr:
                self.gpio_out[bank] = value

    # Timers -----------------------------------------------------------

    def _read_timer(self, timer: Timer, offset: int, size: int) -> bytes:
        if offset == TIMER_TIM12:
            value = timer.tim12
        elif offset == TIMER_PRD12:
            value = timer.prd12
        elif offset == TIMER_TCR:
            value = timer.tcr
        elif offset == TIMER_TGCR:
            value = timer.tgcr
        elif offset == TIMER_INTCTLSTAT:
            value = (timer.intctlstat & 0xF) | (0x2 if timer.prd12_pending else 0)
        else:
            value = 0
        return self._pack(value, size)

    def _write_timer(self, timer: Timer, offset: int, value: int) -> None:
        if offset == TIMER_PRD12:
            timer.prd12 = value
        elif offset == TIMER_TCR:
            timer.tcr = value
        elif offset == TIMER_TGCR:
            timer.tgcr = value
        elif offset == TIMER_TIM12:
            timer.tim12 = value
        elif offset == TIMER_INTCTLSTAT:
            timer.intctlstat = (timer.intctlstat & ~0xF) | (value & 0xF)
            if value & 0x2:
                timer.prd12_pending = False

    def _advance(self) -> None:
        delta = self.cycles - self.last_cycles
        if delta <= 0:
            return
        self.last_cycles = self.cycles
        # Timer0 input is 24 MHz, Timer3 input is 150 MHz, CPU is 300 MHz.
        for base, rate in ((TIMER0_BASE, 24.0), (TIMER3_BASE, 150.0)):
            timer = self.timers[base]
            if not timer.enabled or timer.prd12 == 0:
                continue
            self.timer_accum[base] = self.timer_accum.get(base, 0.0) + delta * rate / 300.0
            ticks = int(self.timer_accum[base])
            if ticks:
                self.timer_accum[base] -= ticks
                total = timer.tim12 + ticks
                period = timer.prd12 + 1
                if total >= period:
                    timer.tim12 = total % period
                    timer.prd12_pending = True
                    if base == TIMER0_BASE:
                        self._queue_irq(SYS_INT_TIMER0_12)
                else:
                    timer.tim12 = total

    def _inject_irq(self) -> None:
        if self.active_irq is None:
            if not self.pending_irqs:
                return
            self.active_irq = self.pending_irqs.pop(0)
        cpsr = self.read_reg(arm.UC_ARM_REG_CPSR)
        if cpsr & 0x80:  # IRQ masked
            return
        mode = cpsr & 0x1F
        if mode not in (0x10, 0x1F):  # only preempt user/system code
            return
        return_pc = self.read_reg(arm.UC_ARM_REG_PC)
        self.write_reg(arm.UC_ARM_REG_CPSR, (cpsr & ~0x1F) | 0x12 | 0xC0)
        self.write_reg(arm.UC_ARM_REG_SPSR, cpsr)
        self.write_reg(arm.UC_ARM_REG_LR, return_pc + 4)
        self.write_reg(arm.UC_ARM_REG_PC, 0x18)
        self.irq_count += 1

    # ------------------------------------------------------------------
    # Main loop

    def run(self, max_instructions: int | None = None, slice_size: int = 20000) -> int:
        executed = 0
        self.write_reg(arm.UC_ARM_REG_CPSR, 0x13 | 0xC0)
        self.write_reg(arm.UC_ARM_REG_PC, self.entry)

        while not self.exited:
            if max_instructions is not None and executed >= max_instructions:
                break
            self._advance()
            self._inject_irq()
            count = slice_size
            if max_instructions is not None:
                count = min(count, max_instructions - executed)
            pc = self.read_reg(arm.UC_ARM_REG_PC)
            try:
                self.uc.emu_start(pc, 0, count=count)
            except UcError as exc:
                pc = self.read_reg(arm.UC_ARM_REG_PC)
                print(f"\n[emu] stopped at 0x{pc:08x}: {exc}", file=sys.stderr)
                return 2
            executed += count
            self.cycles += count
            self.pc = self.read_reg(arm.UC_ARM_REG_PC)

        return self.exit_code


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Run the ElectribeOS ARM kernel under Unicorn")
    parser.add_argument("elf", nargs="?", default="build-emulator/kernel/kernel.elf")
    parser.add_argument("--max-instructions", type=int, default=20_000_000)
    parser.add_argument("--trace-main", action="store_true")
    parser.add_argument("--lcd-out", default=None)
    parser.add_argument("--sysex-raw", default=None)
    parser.add_argument("--panel-hex", default=None, help="bytes to inject on UART0")
    args = parser.parse_args(argv)

    if not os.path.exists(args.elf):
        raise SystemExit(f"{args.elf}: no such file")

    emu = ElectribeEmulator(args.elf, trace=args.trace_main)
    if args.sysex_raw:
        emu.logs.close()
        emu.logs = SysExLog(args.sysex_raw)
    if args.panel_hex:
        emu.inject_uart_rx(UART0_BASE, bytes.fromhex(args.panel_hex))

    code = emu.run(max_instructions=args.max_instructions)
    if args.lcd_out:
        emu.lcd.write_pbm(args.lcd_out)
        print(f"[emu] LCD written to {args.lcd_out}", file=sys.stderr)
    emu.logs.close()
    print(
        f"[emu] pc=0x{emu.pc:08x} svc={emu.svc_count} irq={emu.irq_count}",
        file=sys.stderr,
    )
    return code


if __name__ == "__main__":
    sys.exit(main())
