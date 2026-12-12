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
modes = parser.add_mutually_exclusive_group()
modes.add_argument("--hotspot-labels", action="store_true", help="count labelled hotspots by AGES block")
modes.add_argument("--static-cursors", action="store_true", help="list still backgrounds and authored cursor slots by AGES block")
modes.add_argument("--panorama-input", action="store_true", help="list panorama mouse regions and their startup handlers")
modes.add_argument("--shift-hotspots", action="store_true", help="list click handlers whose first condition reads Shift")
modes.add_argument("--commands", action="store_true", help="list AGES 0x1a calls by command and source block")
args = parser.parse_args()
sizes = runpy.run_path(str(Path(__file__).with_name("disassemble-ages.py")))["OPERAND_SIZES"]
counts = Counter()
labels = Counter()
still_views = {}
cursor_slots = {}
panorama_events = {}
shift_hotspots = []
command_calls = []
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
        if args.commands:
            if opcode <= 5:
                symbol = struct.unpack_from("<H", data, pos + 3)[0]
                block = data[symbol:data.index(0, symbol, code)].decode("cp1252")
            elif opcode == 0x1a:
                if end - pos != 11:
                    parser.error(f"unexpected command record: {path.name}:{pos:#x}")
                command, type1, operand1, type2, operand2 = struct.unpack_from("<HBHBH", data, pos + 3)
                command_calls.append((command, path.stem, block, pos, type1, operand1, type2, operand2))
        if args.shift_hotspots:
            if opcode <= 5:
                symbol = struct.unpack_from("<H", data, pos + 3)[0]
                block = data[symbol:data.index(0, symbol, code)].decode("cp1252")
            elif opcode == 9:
                body = struct.unpack_from("<H", data, pos + 21)[0]
                if body + 10 <= len(data) and data[body] == 0x0d and data[body + 3:body + 6] == b"\x01\xfa\x00":
                    symbol = struct.unpack_from("<H", data, pos + 3)[0]
                    name = data[symbol:data.index(0, symbol, code)].decode("cp1252")
                    shift_hotspots.append((path.stem, block, pos, name))
        if args.panorama_input:
            if opcode <= 5:
                block = None
                if opcode == 3:
                    symbol = struct.unpack_from("<H", data, pos + 3)[0]
                    name = data[symbol:data.index(0, symbol, code)].decode("cp1252")
                    block = (path.stem, pos, name)
                    panorama_events[block] = Counter()
            elif block and opcode in (6, 8, 9):
                panorama_events[block][opcode] += 1
        if args.hotspot_labels or args.static_cursors:
            if opcode <= 5:
                symbol = struct.unpack_from("<H", data, pos + 3)[0]
                name = data[symbol:data.index(0, symbol, code)].decode("cp1252")
                block = (path.stem, pos, opcode, name)
                if args.static_cursors and opcode in (0, 3, 4):
                    resource = struct.unpack_from("<H", data, pos + 5)[0]
                    media = data[resource:data.index(0, resource, literals)].decode("cp1252")
                    if media.lower().endswith(".pcx"):
                        still_views.setdefault(block, set()).add(media.lower())
            elif opcode == 9 and args.hotspot_labels:
                cursor, _, offset = struct.unpack_from("<HHH", data, pos + 15)
                if cursor not in (0, 0xFFFF) and literals <= offset < code and data.find(b"\0", offset, code) > offset:
                    labels[block] += 1
            elif args.static_cursors and block:
                if opcode == 9:
                    cursor = struct.unpack_from("<H", data, pos + 15)[0]
                    cursor_slots.setdefault(block, Counter())[cursor] += 1
                elif opcode == 0x1b and block[2] in (0, 1, 2):
                    resource = struct.unpack_from("<H", data, pos + 5)[0]
                    media = data[resource:data.index(0, resource, literals)].decode("cp1252")
                    if media.lower().endswith(".pcx"):
                        still_views.setdefault(block, set()).add(media.lower())
        counts[opcode] += 1
        pos = end
print(f"Scripts: {len(files)}; records including headers: {sum(counts.values())}")
if args.commands:
    print(f"Command calls: {len(command_calls)}; distinct commands: {len({call[0] for call in command_calls})}")
    for command, script, block, offset, type1, operand1, type2, operand2 in sorted(command_calls):
        print(f"{command:3} {script}/{block} {offset:#06x} ({type1}:{operand1}, {type2}:{operand2})")
elif args.shift_hotspots:
    for script, block, offset, name in shift_hotspots:
        print(f"{script}/{block} {offset:#06x} {name}")
    print(f"Hotspots that read Shift: {len(shift_hotspots)}")
elif args.panorama_input:
    rooms = {block: events for block, events in panorama_events.items() if events[9]}
    print(f"Panorama blocks with hotspots: {len(rooms)}; hotspots: {sum(events[9] for events in rooms.values())}")
    for (script, offset, name), events in rooms.items():
        print(f"{script} {offset:#06x} {name}: {events[9]} hotspots, {events[6]} INIT, {events[8]} ACTIVE")
elif args.static_cursors:
    slots_used = set().union(*(cursor_slots.get(block, {}).keys() for block in still_views))
    cursor_dir = args.scripts.parent / "INTERFAC" / "MOUSE"
    cursor_files = {file.name.upper() for file in cursor_dir.iterdir() if file.is_file()}
    original_slots = {0: 9, 9: 0}
    expected = {f"MOUSE{original_slots.get(slot, slot)}.BBM" for slot in slots_used if slot < 24}
    if expected - cursor_files:
        parser.error(f"missing original cursor assets: {', '.join(sorted(expected - cursor_files))}")
    print(f"Blocks using still backgrounds: {len(still_views)}; hotspots: "
          f"{sum(sum(cursor_slots.get(block, {}).values()) for block in still_views)}")
    print(f"Original cursor assets found: {len(expected)}; other cursor slots: "
          f"{', '.join(str(slot) for slot in sorted(slot for slot in slots_used if slot >= 24)) or 'none'}")
    for kind, count in sorted(Counter(block[2] for block in still_views).items()):
        print(f"Type {kind}: {count}")
    for (script, offset, kind, name), media in sorted(still_views.items()):
        slots = ", ".join(f"{slot}:{count}" for slot, count in sorted(cursor_slots.get((script, offset, kind, name), {}).items()))
        print(f"{script} {offset:#06x} type {kind} {name}: {', '.join(sorted(media))}; cursor slots [{slots}]")
elif args.hotspot_labels:
    print(f"Labelled hotspots: {sum(labels.values())}/{counts[9]} in {len(labels)} blocks")
    for (script, offset, kind, name), count in sorted(labels.items()):
        print(f"{script} {offset:#06x} type {kind} {name}: {count}")
else:
    for opcode, count in sorted(counts.items()):
        print(f"{opcode:02x}: {count}")
