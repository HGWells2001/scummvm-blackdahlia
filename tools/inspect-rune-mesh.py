# SPDX-License-Identifier: GPL-3.0-or-later
"""Verify Black Dahlia puzzle mesh records without extracting assets."""

import argparse
import collections
import math
import pathlib
import struct


def members(path):
    data = path.read_bytes()
    count, directory = struct.unpack_from("<HI", data)
    if directory + count * 20 != len(data):
        raise ValueError("Invalid puzzle archive directory")
    entries = list(struct.iter_unpack("<I8s4sI", data[directory:]))
    for index, (start, name, suffix, _) in enumerate(entries):
        end = entries[index + 1][0] if index + 1 < count else directory
        if not 10 <= start < end <= directory:
            raise ValueError("Invalid puzzle archive member")
        filename = name.rstrip(b"\0") + b"." + suffix.rstrip(b"\0")
        yield filename.decode("ascii").upper(), data[start:end]


class Mesh:
    def __init__(self, data):
        self.data = data
        self.offset = 0

    def read(self, size):
        if not 0 <= size <= len(self.data) - self.offset:
            raise ValueError("Truncated GS record")
        start = self.offset
        self.offset += size
        return self.data[start:self.offset]

    def number(self):
        return struct.unpack("<I", self.read(4))[0]

    def entries(self, fmt):
        count = self.number()
        bitmap = self.read(((count + 31) // 32) * 4)
        if any(bitmap):
            raise ValueError("GS array contains inactive entries")
        return list(struct.iter_unpack(fmt, self.read(count * struct.calcsize(fmt))))

    def parts(self):
        if self.read(4) != b"PHSG":
            raise ValueError("Missing GS mesh header")
        part_count = self.number()
        if self.number() or self.number() != 0xFFFFFFFC:
            raise ValueError("Unsupported GS mesh version")
        for _ in range(part_count):
            if self.read(4) != b"TRAP":
                raise ValueError("Missing GS part header")
            radius, *center_and_bounds = struct.unpack("<10i", self.read(40))
            yield self.part(radius, center_and_bounds[:3])
        if self.offset != len(self.data):
            raise ValueError("Trailing GS records")

    def part(self, radius, center):
        vertices = self.entries("<3i")
        faces = self.entries("<10I")
        normals = self.entries("<3i")
        materials = self.entries("<IHHII")
        textures = [name.split(b"\0")[0].decode("ascii") for (name,) in self.entries("<8s")]
        mappings = self.entries("<8f")
        trailing = self.number()
        for face in faces:
            if not all(1 <= i <= len(vertices) for i in face[2:5]):
                raise ValueError("GS face references an invalid vertex")
            if face[7] >= len(normals) or face[8] >= len(materials):
                raise ValueError("GS face references an invalid normal or material")
            _, texture, second, mapping, _ = materials[face[8]]
            if max(texture, second) > len(textures) or mapping >= len(mappings):
                raise ValueError("GS material references an invalid texture or mapping")
        if any(not math.isfinite(value) for mapping in mappings for value in mapping):
            raise ValueError("GS texture mapping contains a nonfinite coefficient")
        return radius, center, len(vertices), len(faces), textures, trailing


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=pathlib.Path, help="path to RUNES.PL or FOLDING.PL")
    parser.add_argument("--parts", action="store_true", help="list geometry counts for each part")
    args = parser.parse_args()
    archive = dict(members(args.archive))
    meshes = {name: data for name, data in archive.items() if name.endswith(".GS")}
    if not meshes:
        raise ValueError("Archive contains no GS meshes")
    for name, data in sorted(meshes.items()):
        parts = list(Mesh(data).parts())
        textures = collections.Counter(texture for part in parts for texture in part[4])
        missing = {texture for texture in textures if texture.upper() + ".MCG" not in archive}
        if missing:
            raise ValueError(f"{name} references missing textures {sorted(missing)}")
        vertices = sum(part[2] for part in parts)
        faces = sum(part[3] for part in parts)
        print(f"{name:10} {len(parts):2} parts, {vertices:3} vertices, {faces:3} faces, {len(textures):2} textures")
        if args.parts:
            for index, (radius, center, vertices, faces, textures, trailing) in enumerate(parts):
                print(f"  {index:2} center={tuple(center)} radius={radius} vertices={vertices} "
                      f"faces={faces} textures={','.join(textures)} tail=0x{trailing:08x}")


if __name__ == "__main__":
    main()
