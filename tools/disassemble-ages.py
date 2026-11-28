#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Print AGES 2.50 instruction records in a selected half-open file range."""

import argparse
import struct
from pathlib import Path


OPERAND_SIZES = (0, 4, 2, 2, 2, 2, 4, 2, 2, 1, 2, 3, 1, 0, 2, 3)


def disassemble(data, start, stop):
    if len(data) < 0x79 or data[0x1f:0x39] != b"AGES Game Script Ver: 2.50":
        raise ValueError("expected an AGES 2.50 script")
    schema_offset, row_size, opcode_count = struct.unpack_from("<IBH", data, 0x46)
    code_start = struct.unpack_from("<I", data, 0x71)[0]
    if not (0x79 <= schema_offset <= code_start <= start <= stop <= len(data)):
        raise ValueError("invalid code or schema range")
    if not row_size or schema_offset + row_size * opcode_count > code_start:
        raise ValueError("invalid opcode table")
    while start < stop:
        opcode = data[start]
        if opcode >= opcode_count:
            raise ValueError(f"invalid opcode at {start:#x}")
        row = schema_offset + row_size * opcode
        schema = data[row:row + row_size]
        operands, separator, _ = schema.partition(b"\0")
        if not separator or any(operand >= len(OPERAND_SIZES) for operand in operands):
            raise ValueError(f"invalid descriptor for opcode {opcode:#x}")
        end = start + 3 + sum(OPERAND_SIZES[operand] for operand in operands)
        if end > stop:
            raise ValueError(f"truncated record at {start:#x}")
        print(f"{start:04x}  {data[start:end].hex(' '):48}  {list(operands)}")
        start = end


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("script", type=Path)
    parser.add_argument("start", type=lambda text: int(text, 0), help="file offset of an instruction")
    parser.add_argument("stop", type=lambda text: int(text, 0), help="exclusive end offset")
    options = parser.parse_args()
    try:
        disassemble(options.script.read_bytes(), options.start, options.stop)
    except (OSError, ValueError) as error:
        parser.error(str(error))


if __name__ == "__main__":
    main()
