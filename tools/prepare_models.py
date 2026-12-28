#!/usr/bin/env python3
"""Decompress the needed TinyASR model files into the plugin data dir.

The plugin bundles the uncompressed runtime models (en-ru-uk.tzf,
silero_vad.onnx, tinypar.tpar) under data/obs-plugins/obs-subtitles-plugin/models/
so that tinyasr_load_file() can read them directly at runtime — no
decompression dependency in the plugin.
Sources: third_party/tinyasr/models/*.gz
"""

import gzip
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
SRC = os.path.join(ROOT, "third_party", "tinyasr", "models")
DST = os.path.join(ROOT, "data", "obs-plugins", "obs-subtitles-plugin", "models")

FILES = {
    "en-ru-uk.tzf.gz": "en-ru-uk.tzf",
    "silero_vad.onnx.gz": "silero_vad.onnx",
    "tinypar.tpar.gz": "tinypar.tpar",
}


def main():
    os.makedirs(DST, exist_ok=True)
    for src_name, dst_name in FILES.items():
        src = os.path.join(SRC, src_name)
        dst = os.path.join(DST, dst_name)
        if not os.path.exists(src):
            print(f"[skip] missing {src}")
            continue
        if os.path.exists(dst) and os.path.getmtime(dst) >= os.path.getmtime(src):
            print(f"[ok]   {dst_name}")
            continue
        with gzip.open(src, "rb") as f_in:
            data = f_in.read()
        with open(dst, "wb") as f_out:
            f_out.write(data)
        print(f"[wrote] {dst_name} ({len(data)} bytes)")
    print("Done. Plugin data/models/ populated.")


if __name__ == "__main__":
    sys.exit(main())
