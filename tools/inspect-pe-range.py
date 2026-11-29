#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Disassemble a bounded PE virtual-address range; requires pefile and capstone.

Reads the supplied image without executing or changing it. Keep generated output
outside the repository: the original executable and complete dumps are not assets.
"""
import argparse
import hashlib
from pathlib import Path

import capstone
import pefile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=Path)
    parser.add_argument("address", type=lambda s: int(s, 0), help="virtual address")
    parser.add_argument("length", type=lambda s: int(s, 0), help="1 to 4096 bytes")
    args = parser.parse_args()
    if not 1 <= args.length <= 4096:
        parser.error("length must be between 1 and 4096")
    raw = args.image.read_bytes()
    image = pefile.PE(data=raw)
    if image.FILE_HEADER.Machine != 0x14c:
        parser.error("expected a 32-bit x86 PE")
    rva = args.address - image.OPTIONAL_HEADER.ImageBase
    section = image.get_section_by_rva(rva)
    if section is None or rva + args.length > section.VirtualAddress + section.SizeOfRawData:
        parser.error("range must lie within initialized bytes of one section")
    print("SHA256", hashlib.sha256(raw).hexdigest())
    decoder = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    for instruction in decoder.disasm(image.get_data(rva, args.length), args.address):
        print(f"{instruction.address:#010x}: {instruction.mnemonic:8} {instruction.op_str}")


if __name__ == "__main__":
    main()
