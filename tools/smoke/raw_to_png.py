#!/usr/bin/env python3
"""Convert a raw premultiplied-RGBA dump (w,h,data) from test_text_render into
a PNG composited over a checkerboard, so transparency and shapes are visible."""
import struct
import sys
import zlib


def write_png(path, w, h, rgba):
    raw = b"".join(b"\x00" + rgba[y * w * 4:(y + 1) * w * 4] for y in range(h))

    def chunk(t, d):
        return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)

    ihdr = struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b"")
    open(path, "wb").write(png)


def main(src, dst):
    data = open(src, "rb").read()
    w, h = struct.unpack_from("<II", data, 0)
    px = data[8:8 + w * h * 4]
    out = bytearray(w * h * 4)
    for y in range(h):
        for x in range(w):
            i = (y * w + x) * 4
            r, g, b, a = px[i], px[i + 1], px[i + 2], px[i + 3]
            # checkerboard bg
            c = 90 if ((x // 16 + y // 16) & 1) else 60
            # premultiplied source-over: out = src + bg*(1 - a/255)
            inv = 255 - a
            out[i] = min(255, r + (c * inv + 127) // 255)
            out[i + 1] = min(255, g + (c * inv + 127) // 255)
            out[i + 2] = min(255, b + (c * inv + 127) // 255)
            out[i + 3] = 255
    write_png(dst, w, h, bytes(out))
    print(f"{src} -> {dst} ({w}x{h})")


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
