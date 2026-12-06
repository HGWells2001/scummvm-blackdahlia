#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Count AGES records, including structural headers, without exporting game data."""
import argparse
from collections import Counter
from pathlib import Path
import runpy
import struct

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("scripts", type=Path, help="original BDAHLIA/SCRIPT directory")
parser.add_argument("--hotspot-labels", action="store_true", help="count labelled hotspots by AGES block")
args = parser.parse_args()
sizes = runpy.run_path(str(Path(__file__).with_name("disassemble-ages.py")))["OPERAND_SIZES"]
counts = Counter()
labels = Counter()
files = sorted(args.scripts.glob("*.AEX"))
if not files:
    parser.error("no AEX scripts found")
for path in files:
    data = path.read_bytes()
    if len(data) < 0x79 or data[0x1f:0x39] != b"AGES Game Script Ver: 2.50":
        parser.error(f"invalid AGES script: {path.name}")
    table, row, opcodes = struct.unpack_from("<IBH", data, 0x46)
    code = struct.unpack_from("<I", data, 0x71)[0]
    resources, _, resource_size = struct.unpack_from("<III", data, 0x51)
    literals = resources + resource_size
    block = None
    pos = code
    while pos < len(data):
        opcode = data[pos]
        if opcode >= opcodes:
            parser.error(f"invalid opcode: {path.name}:{pos:#x}")
        schema = data[table + row * opcode:table + row * (opcode + 1)].split(b"\0")[0]
        end = pos + 3 + sum(sizes[operand] for operand in schema)
        if end > len(data):
            parser.error(f"truncated record: {path.name}:{pos:#x}")
        if args.hotspot_labels:
            if opcode <= 5:
                symbol = struct.unpack_from("<H", data, pos + 3)[0]
                name = data[symbol:data.index(0, symbol, code)].decode("cp1252")
                block = (path.stem, pos, opcode, name)
            elif opcode == 9:
                cursor, _, offset = struct.unpack_from("<HHH", data, pos + 15)
                if cursor not in (0, 0xFFFF) and literals <= offset < code and data.find(b"\0", offset, code) > offset:
                    labels[block] += 1
        counts[opcode] += 1
        pos = end
print(f"Scripts: {len(files)}; records including headers: {sum(counts.values())}")
if args.hotspot_labels:
    print(f"Labelled hotspots: {sum(labels.values())}/{counts[9]} in {len(labels)} blocks")
    for (script, offset, kind, name), count in sorted(labels.items()):
        print(f"{script} {offset:#06x} type {kind} {name}: {count}")
else:
    for opcode, count in sorted(counts.items()):
        print(f"{opcode:02x}: {count}")
