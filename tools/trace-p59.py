#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Verify P59 hotspot transitions against the Italian PE with pefile and Unicorn."""

import argparse
import hashlib
import struct
from pathlib import Path

import pefile
from unicorn import Uc, UC_ARCH_X86, UC_HOOK_CODE, UC_MODE_32
from unicorn import x86_const


IMAGE_SHA256 = "df9a2634e3f6403d37a019a28b2a16ea53e66fbbdbd1fb647fb29cde810c9c43"
IMAGE_BASE = 0x400000
STACK = 0x800000
HOTSPOT_COUNT = 20
HOTSPOT_FLAGS = 0x32
HOTSPOT_STRIDE = 0x4A
POSITIONS = 0x16A4
INITIALIZE_COORDINATES = 0x42E31A
HANDLE_HOTSPOT = 0x42E54D
POLL_INPUT = 0x42E4C6
SET_RESULT = 0x430C6A
LEAVE = 0x430C7C
SOLUTION = (0, 7, 1, 8, 5, 19, 5, 6, 1, 14, 4, 0, 13, 2, 7, 3, 18, 2, 11)
SPRITE_TABLES = ((0x18E4, "I"), (0x18E8, "HS"), (0x18EC, "EX"))
HOTSPOT_TABLES = ((0x4990E0, 7), (0x4993A0, 13))


class PuzzleTrace:
    def __init__(self, data, show_draws, show_hitboxes=False):
        image = pefile.PE(data=data).get_memory_mapped_image()
        self.cpu = Uc(UC_ARCH_X86, UC_MODE_32)
        self.cpu.mem_map(IMAGE_BASE, 0x200000)
        self.cpu.mem_write(IMAGE_BASE, image)
        self.cpu.mem_map(STACK - 0x10000, 0x20000)
        self.cpu.mem_map(0x900000, 0x100000)
        self.stop = None
        self.show_draws = show_draws
        self.show_hitboxes = show_hitboxes
        self.cpu.hook_add(UC_HOOK_CODE, self._intercept)

        # Stack offsets and source tables from the initialization at 0x42db04.
        for offset, address, count in (
            (0x17F4, 0x4990E0, 14), (POSITIONS, 0x499118, 20),
            (0x164C, 0x499168, 22), (0x1494, 0x4991C0, 35),
            (0x137C, 0x49924C, 70), (0x1520, 0x4993A0, 26),
            (0x1040, 0x499408, 132), (0x15EC, 0x499618, 24),
            (0x1734, 0x499678, 16),
        ):
            start = address - IMAGE_BASE
            self.cpu.mem_write(STACK + offset, image[start:start + count * 4])
        for i, offset in enumerate((0x18B0, 0x18B4, 0x18B8, 0x18BC, 0x18C0, 0x18E4, 0x18E8, 0x18EC)):
            self._write(offset, 0x910000 + i * 0x1000)
        origins = []
        for address, count in HOTSPOT_TABLES:
            entries = struct.unpack_from(f"<{count * 2}i", image, address - IMAGE_BASE)
            origins.extend(zip(entries[::2], entries[1::2]))
        for index, (y, x) in enumerate(origins):
            enabled = self._read(STACK + 0x164C + index * 4) & 1
            address = STACK + index * HOTSPOT_STRIDE
            self.cpu.mem_write(address + 4, struct.pack("<hh", y + 15, x + 20))
            self._write(index * HOTSPOT_STRIDE + 0x1C, self._read(STACK + 0x18E8) + index * 32)
            address += HOTSPOT_FLAGS
            self.cpu.mem_write(address, bytes([enabled]))
        self._write(0x18D8, 1)
        self._write(0x1920, 15)
        self._write(0x1924, 20)
        self.cpu.reg_write(x86_const.UC_X86_REG_ESP, STACK)
        self.cpu.emu_start(INITIALIZE_COORDINATES, POLL_INPUT)

    def _read(self, address):
        return struct.unpack("<I", self.cpu.mem_read(address, 4))[0]

    def _write(self, offset, value):
        self.cpu.mem_write(STACK + offset, struct.pack("<I", value))

    def _intercept(self, cpu, address, size, data):
        if address in (POLL_INPUT, SET_RESULT, LEAVE):
            self.stop = address
            cpu.emu_stop()
            return
        if INITIALIZE_COORDINATES <= address < 0x430D61:
            return
        # Substitute screen, sound and input calls. Close the box inspection
        # immediately after its hotspot has enabled the third movable piece.
        if address == 0x44ED14:
            cpu.reg_write(x86_const.UC_X86_REG_EAX, 0x3FE)
        elif address == 0x467BEC:
            cpu.reg_write(x86_const.UC_X86_REG_EAX, 0xFFFFFFFF)
        elif address == 0x4527D0 and self.show_draws:
            sprite = cpu.reg_read(x86_const.UC_X86_REG_EBX)
            for offset, prefix in SPRITE_TABLES:
                delta = sprite - self._read(STACK + offset)
                if 0 <= delta < 0x1000 and delta % 32 == 0:
                    first = cpu.reg_read(x86_const.UC_X86_REG_ECX)
                    second = cpu.reg_read(x86_const.UC_X86_REG_EDX)
                    print(f"    P59_{prefix}{delta // 32}: blit operands {first}, {second}")
                    break
        callee_bytes = {0x4504F4: 24, 0x403779: 52, 0x45EA10: 16}
        esp = cpu.reg_read(x86_const.UC_X86_REG_ESP)
        cpu.reg_write(x86_const.UC_X86_REG_EIP, self._read(esp))
        cpu.reg_write(x86_const.UC_X86_REG_ESP, esp + 4 + callee_bytes.get(address, 0))

    def enabled(self):
        return [
            index for index in range(HOTSPOT_COUNT)
            if self._read(STACK + HOTSPOT_FLAGS + index * HOTSPOT_STRIDE) & 1
        ]

    def hitboxes(self):
        """Return the mask and screen origin currently installed for each hotspot."""
        for index in self.enabled():
            base = STACK + index * HOTSPOT_STRIDE
            y, x = struct.unpack("<hh", self.cpu.mem_read(base + 4, 4))
            address = self._read(base + 0x1C)
            for offset, prefix in SPRITE_TABLES:
                delta = address - self._read(STACK + offset)
                if 0 <= delta < 0x1000 and delta % 32 == 0:
                    yield (index, f"{prefix}{delta // 32}", x, y)
                    break

    def click(self, hotspot):
        enabled = self.enabled()
        if hotspot not in enabled:
            raise ValueError(f"Hotspot {hotspot} is disabled. Active hotspots: {enabled}")
        self.stop = None
        for register in (x86_const.UC_X86_REG_EBX, x86_const.UC_X86_REG_ECX,
                         x86_const.UC_X86_REG_EDX, x86_const.UC_X86_REG_ESI,
                         x86_const.UC_X86_REG_EDI, x86_const.UC_X86_REG_EBP):
            self.cpu.reg_write(register, 0)
        self.cpu.reg_write(x86_const.UC_X86_REG_ESP, STACK)
        self.cpu.reg_write(x86_const.UC_X86_REG_EAX, 1000 + hotspot)
        self.cpu.emu_start(HANDLE_HOTSPOT, 0x430D60, count=50000)
        if self.stop is None:
            address = self.cpu.reg_read(x86_const.UC_X86_REG_EIP)
            raise ValueError(f"Hotspot {hotspot} did not return to a known address ({address:#x})")
        positions = struct.unpack("<20i", self.cpu.mem_read(STACK + POSITIONS, 80))
        print(f"{hotspot:2}  {positions[:7]}  active {self.enabled()}")
        if self.show_hitboxes:
            print("    masks", *self.hitboxes())
        return self.stop == SET_RESULT


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=Path)
    parser.add_argument("hotspots", nargs="*", type=int, help="Override the verified hotspot sequence")
    parser.add_argument("--draws", action="store_true", help="Show the direct sprite blits during each hotspot")
    parser.add_argument("--hitboxes", action="store_true", help="Show the current masks and their screen origins")
    args = parser.parse_args()
    data = args.image.read_bytes()
    if hashlib.sha256(data).hexdigest() != IMAGE_SHA256:
        parser.error("this trace uses addresses from the Italian BD_WIN executable")
    trace = PuzzleTrace(data, args.draws, args.hitboxes)
    if args.hitboxes:
        print("Initial masks", *trace.hitboxes())
    for hotspot in args.hotspots or SOLUTION:
        if trace.click(hotspot):
            print(f"Reached the result handler at {SET_RESULT:#x}")
            return
    if not args.hotspots:
        raise SystemExit("The solution did not reach the result handler")


if __name__ == "__main__":
    main()
