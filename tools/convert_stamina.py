"""Build private C++ sprite runs from a local ParCool 4.0.2.0 JAR, using Python 3.11+."""

import argparse
import struct
import zlib
from itertools import groupby
from pathlib import Path
from zipfile import ZipFile

PREFIX = "assets/parcool/textures/gui/sprites/hud/"
OUTPUT = Path(__file__).resolve().parents[1] / "build/art/StaminaSprites.h"
NAMES = tuple("stamina_" + style + level
              for style in ("", "exhausted_", "inexhaustible_")
              for level in ("full", "half", "empty")) + ("stamina_flush", "stamina_bright_overlay")


def decode(data):
    """Decode only the unfiltered 9x9 indexed PNG format used by these sprites."""
    if not data.startswith(b"\x89PNG\r\n\x1a\n"):
        raise ValueError("Invalid PNG signature")
    pos = 8
    chunks = {}
    while pos < len(data):
        length, kind = struct.unpack_from(">I4s", data, pos)
        end = pos + 8 + length
        crc, = struct.unpack_from(">I", data, end)
        if zlib.crc32(data[pos + 4:end]) != crc:
            raise ValueError("Invalid PNG chunk CRC")
        chunks[kind] = chunks.get(kind, b"") + data[pos + 8:end]
        pos = end + 4
    if struct.unpack(">IIBBBBB", chunks[b"IHDR"]) != (9, 9, 8, 3, 0, 0, 0):
        raise ValueError("Expected a 9x9 non-interlaced indexed sprite")
    rgb = chunks[b"PLTE"]
    alpha = chunks.get(b"tRNS", b"").ljust(256, b"\xff")
    palette = [(alpha[i] << 24) | int.from_bytes(rgb[i * 3:i * 3 + 3], "big")
               for i in range(len(rgb) // 3)]
    decoder = zlib.decompressobj()
    raw = decoder.decompress(chunks[b"IDAT"], 91)
    if len(raw) != 90 or not decoder.eof or any(raw[::10]):
        raise ValueError("Expected nine unfiltered scanlines")
    return [[palette[p] for p in raw[row + 1:row + 10]] for row in range(0, 90, 10)]


def runs(rows):
    for y, row in enumerate(rows):
        x = 0
        for color, group in groupby(row):
            width = sum(1 for _ in group)
            if color >> 24:
                yield x, y, width, color
            x += width


def convert(jar):
    lines = ["// Generated locally by tools/convert_stamina.py. Do not commit.",
             "#pragma once", "#include <span>", "#include <string_view>",
             "namespace parcool::art {", "struct Run { int x, y, w; unsigned argb; };"]
    with ZipFile(jar) as archive:
        for name in NAMES:
            entry = archive.getinfo(PREFIX + name + ".png")
            if entry.file_size > 65536:
                raise ValueError(f"Unexpected sprite size for {name}")
            rows = decode(archive.read(entry))
            lines.append(f"inline constexpr Run {name}[] = {{")
            rebuilt = [[0] * 9 for _ in range(9)]
            for x, y, width, color in runs(rows):
                rebuilt[y][x:x + width] = [color] * width
                lines.append(f"    {{{x}, {y}, {width}, 0x{color:08X}u}},")
            if any((a if a >> 24 else 0) != b for row, out in zip(rows, rebuilt)
                   for a, b in zip(row, out)):
                raise ValueError(f"Failed pixel round trip for {name}")
            lines.append("};")
    lines.append("inline constexpr std::span<const Run> get(std::string_view name) noexcept {")
    lines.extend(f'    if (name == "{name}") return {name};' for name in NAMES)
    lines.extend(["    return {};", "}", "} // namespace parcool::art", ""])
    return "\n".join(lines)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("jar", type=Path)
    args = parser.parse_args()
    header = convert(args.jar)
    OUTPUT.parent.mkdir(parents=True, exist_ok=True)
    if not OUTPUT.exists() or OUTPUT.read_bytes() != header.encode("ascii"):
        OUTPUT.write_text(header, encoding="ascii", newline="\n")
    print(f"Verified {len(NAMES)} stamina sprites in {OUTPUT}")
