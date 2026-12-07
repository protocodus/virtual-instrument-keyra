#!/usr/bin/env python3
"""Render tier: keyra_editor_preview renders the editor screenshot; check what it wrote.

The preview writes the PNG to the path it is given. This check requires a
complete PNG at the committed screenshot's pixel size whose pixels are not one
flat colour. Pixels are not compared with the committed image: font
rasterisation differs between platforms.
"""
import argparse
import hashlib
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import zlib

ROOT = Path(__file__).resolve().parents[1]
COMMITTED = ROOT / "Docs/screenshots/keyra.png"


def read_png(path: Path):
    data = path.read_bytes()
    if data[:8] != b"\x89PNG\r\n\x1a\n" or data[-12:] != b"\0\0\0\0IEND\xaeB`\x82":
        raise AssertionError(f"{path} is not a complete PNG")
    width, height, depth, colour = struct.unpack(">IIBB", data[16:26])
    position, idat = 8, b""
    while position < len(data):
        length, kind = struct.unpack(">I4s", data[position:position + 8])
        if kind == b"IDAT":
            idat += data[position + 8:position + 8 + length]
        position += length + 12
    return width, height, depth, colour, zlib.decompress(idat)


def decode_pixels(width, height, depth, colour, raw):
    # Unfilter scanlines (PNG filter types 0-4) and return pixel rows and digest.
    channels = {0: 1, 2: 3, 4: 2, 6: 4}[colour]
    stride = width * channels * depth // 8
    pixel = max(1, channels * depth // 8)
    previous, rows = bytearray(stride), set()
    hasher = hashlib.sha256()
    for row in range(height):
        start = row * (stride + 1)
        kind, line = raw[start], bytearray(raw[start + 1:start + 1 + stride])
        for i in range(stride):
            left = line[i - pixel] if i >= pixel else 0
            up, corner = previous[i], previous[i - pixel] if i >= pixel else 0
            if kind == 1: line[i] = (line[i] + left) & 255
            elif kind == 2: line[i] = (line[i] + up) & 255
            elif kind == 3: line[i] = (line[i] + (left + up) // 2) & 255
            elif kind == 4:
                p = left + up - corner
                pa, pb, pc = abs(p - left), abs(p - up), abs(p - corner)
                line[i] = (line[i] + (left if pa <= pb and pa <= pc else up if pb <= pc else corner)) & 255
        row_bytes = bytes(line)
        rows.add(row_bytes)
        hasher.update(row_bytes)
        previous = line
    return len(rows), hasher.hexdigest()


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--editor-preview", type=Path, required=True)
    args = parser.parse_args()
    expected = read_png(COMMITTED)[:2]
    digests = {}
    summary_size = expected
    summary_rows = 0
    with tempfile.TemporaryDirectory(prefix="keyra-render-tier-") as folder:
        views = [("piano", []), ("body", ["--body"]), ("mics", ["--mics"]), ("prep", ["--prep"])]
        for name, extra_args in views:
            snapshot = Path(folder, f"keyra-{name}.png")
            subprocess.run([str(args.editor_preview), str(snapshot), *extra_args], check=True,
                           stdout=subprocess.DEVNULL, timeout=600)
            width, height, *image = read_png(snapshot)
            if (width, height) != expected:
                raise AssertionError(f"{name}: rendered {width}x{height}, the committed screenshot is "
                                     f"{expected[0]}x{expected[1]}")
            rows, digest = decode_pixels(width, height, *image)
            if rows < height // 4:
                raise AssertionError(f"{name}: only {rows} distinct rows in {height}: the render looks blank")
            digests[name] = digest
            if name == "piano":
                summary_size = (width, height)
                summary_rows = rows
    if len(set(digests.values())) != len(views):
        raise AssertionError(f"editor views rendered duplicate pixel buffers: {digests}")
    print(f"Keyra: all {len(views)} editor views rendered at {summary_size[0]}x{summary_size[1]} "
          f"(piano: {summary_rows} distinct rows)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
