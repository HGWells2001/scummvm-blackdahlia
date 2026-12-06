#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Verify panoramic sampling against the Italian PE using pefile and Unicorn."""

import argparse
import hashlib
import math
import struct
from pathlib import Path

import pefile
from unicorn import Uc, UC_ARCH_X86, UC_MODE_32
from unicorn import x86_const


IMAGE_SHA256 = "df9a2634e3f6403d37a019a28b2a16ea53e66fbbdbd1fb647fb29cde810c9c43"
IMAGE_BASE = 0x400000
TABLE_ENTRY = 0x40A460
VIEW = 0x700000
TABLE = 0x710000
STACK = 0x960000
RETURN = 0x980000
TABLE_HEIGHT = 512
WINDOW_WIDTH = 600
WINDOW_HEIGHT = 300


def read_native_table(image, width, angular_width, focal):
    cpu = Uc(UC_ARCH_X86, UC_MODE_32)
    cpu.mem_map(IMAGE_BASE, 0x200000)
    cpu.mem_write(IMAGE_BASE, image)
    cpu.mem_map(VIEW, 0x300000)
    entries = TABLE_HEIGHT * WINDOW_WIDTH
    header = (TABLE_HEIGHT, WINDOW_WIDTH, 0, 0, 0, 0, 0, TABLE, 0, TABLE + entries * 4)
    cpu.mem_write(VIEW, struct.pack("<10I", *header))
    cpu.mem_write(STACK, struct.pack("<I", RETURN))
    cpu.reg_write(x86_const.UC_X86_REG_EAX, VIEW)
    cpu.reg_write(x86_const.UC_X86_REG_EBX, width)
    cpu.reg_write(x86_const.UC_X86_REG_ECX, focal)
    cpu.reg_write(x86_const.UC_X86_REG_EDX, angular_width)
    cpu.reg_write(x86_const.UC_X86_REG_ESP, STACK)
    cpu.reg_write(x86_const.UC_X86_REG_FPCW, 0x37F)
    cpu.emu_start(TABLE_ENTRY, RETURN, count=70_000_000)
    if cpu.reg_read(x86_const.UC_X86_REG_EIP) != RETURN:
        raise RuntimeError("The projection routine did not return")
    return struct.unpack(f"<{entries}i", cpu.mem_read(TABLE, entries * 4))


def verify(image, width, height, angular_width, focal):
    table = read_native_table(image, width, angular_width, focal)
    pad = (TABLE_HEIGHT - height) // 2
    center_y = TABLE_HEIGHT // 2 - pad
    base = pad * width + width // 2
    columns = []
    for x in range(WINDOW_WIDTH):
        ray = (x - WINDOW_WIDTH // 2) / focal
        columns.append((round(angular_width / math.tau * math.atan(ray)), 1.0 / math.sqrt(1 + ray * ray)))
    last_row = height - WINDOW_HEIGHT
    for start in (0, last_row // 2, last_row):
        for y in range(WINDOW_HEIGHT):
            row = (start + y + pad) * WINDOW_WIDTH
            for x, (column, factor) in enumerate(columns):
                source_y = center_y + round((start + y - center_y) * factor)
                expected = source_y * width + column
                if expected != table[row + x] - base:
                    raise ValueError(f"{width}x{height}, start {start}, pixel ({x},{y}) disagrees with the PE")
    print(f"{width}x{height}, angular width {angular_width}, focal {focal}: verified all pixels at three vertical positions")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path)
    args = parser.parse_args()
    payload = args.executable.read_bytes()
    if hashlib.sha256(payload).hexdigest() != IMAGE_SHA256:
        parser.error("this test uses the documented Italian Windows executable")
    image = pefile.PE(data=payload).get_memory_mapped_image()
    for width, height, angular_width, focal in (
        (2560, 512, 2560, 400), (2432, 512, 2432, 380),
        (2048, 512, 2048, 332), (3072, 512, 3072, 498),
        (1300, 512, 2560, 400), (1340, 512, 2560, 400),
        (1280, 512, 2560, 400), (1784, 512, 2560, 400),
        (2560, 451, 2560, 400),
    ):
        verify(image, width, height, angular_width, focal)


if __name__ == "__main__":
    main()
