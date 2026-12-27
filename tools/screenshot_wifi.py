"""Take a screenshot of an Open Deck display over WiFi (personal build).

usage: python3 tools/screenshot_wifi.py out.png [host]     host: default open-deck.local

The panel's pixels are not square, so the picture is stretched to look like the real screen
(7: 862 x 480, 7B: 1077 x 600). Python's standard library only.
"""
import struct
import sys
import urllib.request
import zlib

out = sys.argv[1]
host = sys.argv[2] if len(sys.argv) > 2 else "open-deck.local"
with urllib.request.urlopen(f"http://{host}/screen", timeout=30) as r:
    w, h = map(int, r.headers["X-Size"].split("x"))
    data = r.read()
if len(data) != w * h * 2:
    sys.exit(f"incomplete picture: {len(data)} of {w * h * 2} bytes")
px = struct.unpack(f"<{w * h}H", data)
rgb = [((p >> 11) * 255 // 31, (p >> 5 & 63) * 255 // 63, (p & 31) * 255 // 31) for p in px]
ow = round(w / (0.951 if w == 1024 else 0.9286))
raw = bytearray()
for y in range(h):
    row = rgb[y * w:(y + 1) * w]
    raw.append(0)
    for x in range(ow):   # linear interpolation
        f = x * (w - 1) / (ow - 1)
        i = min(int(f), w - 2)
        f -= i
        raw += bytes(round(a + (b - a) * f) for a, b in zip(row[i], row[i + 1]))


def chunk(t, d):
    return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))


with open(out, "wb") as f:
    f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", ow, h, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b""))
print(f"{out}: {ow} x {h}")
