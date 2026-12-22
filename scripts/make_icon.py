#!/usr/bin/env python3
"""Generate a deterministic 512x512 RGB icon0.png for Horizon Launcher."""
import struct
import zlib
from pathlib import Path

W = H = 512
rows = []
for y in range(H):
    row = bytearray([0])
    for x in range(W):
        # Deep navy background with a restrained blue vertical glow.
        glow = max(0, 110 - abs(x - 90) // 5 - abs(y - 80) // 7)
        r, g, b = 10 + glow // 8, 16 + glow // 3, 29 + glow
        # Cyan outer frame.
        if 24 <= x < 32 or 24 <= y < 32 or 480 <= x < 488 or 480 <= y < 488:
            r, g, b = 55, 170, 235
        # Geometric H mark, centered.
        if (150 <= x < 215 and 125 <= y < 387) or (297 <= x < 362 and 125 <= y < 387) or (215 <= x < 297 and 232 <= y < 297):
            r, g, b = 100, 205, 255
        # Dark inset to give the mark a crisp, simple shape.
        if 165 <= x < 200 and 140 <= y < 372:
            r, g, b = 10, 16, 29
        if 312 <= x < 347 and 140 <= y < 372:
            r, g, b = 10, 16, 29
        row.extend((r, g, b))
    rows.append(bytes(row))

def chunk(kind, data):
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xffffffff)

raw = b"".join(rows)
png = b"\x89PNG\r\n\x1a\n"
png += chunk(b"IHDR", struct.pack(">IIBBBBB", W, H, 8, 2, 0, 0, 0))
png += chunk(b"IDAT", zlib.compress(raw, 9))
png += chunk(b"IEND", b"")
out = Path("out/icon0.png")
out.parent.mkdir(parents=True, exist_ok=True)
out.write_bytes(png)
print(f"Generated {out}: {W}x{H}, RGB, {len(png)} bytes")
