#!/usr/bin/env python3
"""Prepare the TinyASR runtime models for the plugin data dir.

Layout created under data/obs-plugins/obs-subtitles-plugin/models/:
  en-ru-uk.tzf        base model (ru / uk / en)
  silero_vad.onnx     VAD (required by every model)
  tinypar.tpar        optional paragraph model
  other/*.tzf         models for all other languages (one folder)
  other/languages.json  manifest: language code -> display name -> model file

The plugin reads other/languages.json to populate the language picker and
loads the matching model when a channel uses that language.

Sources: third_party/tinyasr/models/*.gz (the tinyasr repository checkout).
If a source archive is missing, it is downloaded from
https://raw.githubusercontent.com/dkaraush/tinyasr/main/models/<name>
(first run only; models are ~32-39 MB compressed each).
"""

import gzip
import json
import os
import struct
import sys
import urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
SRC = os.path.join(ROOT, "third_party", "tinyasr", "models")
DST = os.path.join(ROOT, "data", "obs-plugins", "obs-subtitles-plugin", "models")
EXTRA_DIR = os.path.join(DST, "other")
MANIFEST = os.path.join(EXTRA_DIR, "languages.json")
MODELS_URL = "https://raw.githubusercontent.com/dkaraush/tinyasr/main/models/{}"

BASE_ASR = "en-ru-uk"
# Languages provided by the bundled base model (always loaded from models/).
BASE_LANGS = {"en", "ru", "uk"}

FILES = {
    "en-ru-uk.tzf.gz": "en-ru-uk.tzf",
    "silero_vad.onnx.gz": "silero_vad.onnx",
    "tinypar.tpar.gz": "tinypar.tpar",
}

# Display names for TinyASR language codes (used in the OBS language picker
# and in the manifest). Unknown codes fall back to the code itself.
LANG_NAMES = {
    "af": "Afrikaans",
    "am": "Amharic",
    "ar": "Arabic",
    "ar-EG": "Arabic (Egyptian)",
    "ar-Levantine": "Arabic (Levantine)",
    "ar-Gulf": "Arabic (Gulf)",
    "ar-IQ": "Arabic (Iraqi)",
    "ar-MA": "Arabic (Moroccan)",
    "ar-DZ": "Arabic (Algerian)",
    "ar-TN": "Arabic (Tunisian)",
    "ar-LY": "Arabic (Libyan)",
    "ar-SD": "Arabic (Sudanese)",
    "ar-YE": "Arabic (Yemeni)",
    "ar-MR": "Arabic (Mauritanian)",
    "as": "Assamese",
    "az": "Azerbaijani",
    "ba": "Bashkir",
    "be": "Belarusian",
    "bg": "Bulgarian",
    "bn": "Bengali",
    "bs": "Bosnian",
    "cs": "Czech",
    "da": "Danish",
    "de": "German",
    "el": "Greek",
    "en": "English",
    "es": "Spanish",
    "et": "Estonian",
    "fa": "Persian",
    "fi": "Finnish",
    "fr": "French",
    "gu": "Gujarati",
    "he": "Hebrew",
    "hi": "Hindi",
    "hi-Deva": "Hindi (Devanagari)",
    "hr": "Croatian",
    "hu": "Hungarian",
    "hy": "Armenian",
    "id": "Indonesian",
    "is": "Icelandic",
    "it": "Italian",
    "ja": "Japanese",
    "ja-Hira": "Japanese (Hiragana)",
    "ja-Kana": "Japanese (Katakana)",
    "ka": "Georgian",
    "kk": "Kazakh",
    "km": "Khmer",
    "kn": "Kannada",
    "ko": "Korean",
    "ku-Kurmanji": "Kurdish (Kurmanji)",
    "ku-Sorani": "Kurdish (Sorani)",
    "ky": "Kyrgyz",
    "lo": "Lao",
    "lt": "Lithuanian",
    "lv": "Latvian",
    "mk": "Macedonian",
    "ml": "Malayalam",
    "mn": "Mongolian",
    "mr": "Marathi",
    "mr-Deva": "Marathi (Devanagari)",
    "ms": "Malay",
    "my": "Burmese",
    "nl": "Dutch",
    "no-Bokmål": "Norwegian (Bokmål)",
    "no-Nynorsk": "Norwegian (Nynorsk)",
    "or": "Odia",
    "pa": "Punjabi",
    "pl": "Polish",
    "pt": "Portuguese",
    "ro": "Romanian",
    "ru": "Russian",
    "si": "Sinhala",
    "sk": "Slovak",
    "sl": "Slovenian",
    "sq": "Albanian",
    "sr": "Serbian",
    "sr_latn": "Serbian (Latin)",
    "sv": "Swedish",
    "ta": "Tamil",
    "te": "Telugu",
    "tg": "Tajik",
    "th": "Thai",
    "tk": "Turkmen",
    "tr": "Turkish",
    "tt": "Tatar",
    "uk": "Ukrainian",
    "ur": "Urdu",
    "uz-Cyrl": "Uzbek (Cyrillic)",
    "uz-Latn": "Uzbek (Latin)",
    "uz-Latin-Russian": "Uzbek (Mixed)",
    "vi": "Vietnamese",
    "yue": "Cantonese",
    "zh-Hans": "Chinese (Simplified)",
    "zh-Hant": "Chinese (Traditional)",
}


def ensure_src(name):
    """Return the local path of a .gz model, downloading it if missing."""
    src = os.path.join(SRC, name)
    if not os.path.exists(src):
        os.makedirs(SRC, exist_ok=True)
        url = MODELS_URL.format(name)
        print(f"[download] {url}")
        tmp = src + ".part"
        urllib.request.urlretrieve(url, tmp)
        os.replace(tmp, src)
    return src


def decompress(src, dst):
    if os.path.exists(dst) and os.path.getmtime(dst) >= os.path.getmtime(src):
        return False
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    with gzip.open(src, "rb") as f_in:
        with open(dst, "wb") as f_out:
            while True:
                chunk = f_in.read(1024 * 1024)
                if not chunk:
                    break
                f_out.write(chunk)
    return True


def parse_tzf_header(data):
    """Parse the TZF3..TZF7 header: magic, cfg map and text settings map."""
    off = 4

    def u32():
        nonlocal off
        v = struct.unpack_from("<I", data, off)[0]
        off += 4
        return v

    def i32():
        nonlocal off
        v = struct.unpack_from("<i", data, off)[0]
        off += 4
        return v

    def s():
        nonlocal off
        n = struct.unpack_from("<H", data, off)[0]
        off += 2
        v = data[off:off + n].decode("utf-8")
        off += n
        return v

    magic = data[:4].decode("ascii", "replace")
    cfg = {}
    for _ in range(u32()):
        k = s()
        cfg[k] = i32()
    text = {}
    if magic in ("TZF3", "TZF4", "TZF5", "TZF6", "TZF7"):
        for _ in range(u32()):
            k = s()
            text[k] = s()
    return magic, cfg, text


def model_languages(head):
    """Extract the model's language codes (lang.0, lang.1, ...) from header bytes."""
    magic, cfg, text = parse_tzf_header(head)
    n = cfg.get("n_langs", 0)
    langs = []
    for k in range(n):
        code = text.get(f"lang.{k}", "")
        if code:
            langs.append(code)
    return langs


def gz_header(path, size=1024 * 1024):
    with gzip.open(path, "rb") as f:
        return f.read(size)


def file_header(path, size=1024 * 1024):
    with open(path, "rb") as f:
        return f.read(size)


def manifest_entries(models):
    """Build manifest entries for a list of (stem, [lang codes]) models.

    Base languages (ru/uk/en) are always served by the base model and are
    skipped here. When several selected models provide the same code, prefer a
    dedicated single-language file (bn.tzf over gu-bn-pa-...), then models not
    shared with English, then the shortest name.
    """
    def priority(stem, code):
        name = stem[:-len(".tzf")]
        if name == code:
            return 0
        if not name.startswith("en-"):
            return 1
        return 2

    owners = {}
    for stem, langs in models:
        for code in langs:
            if code in BASE_LANGS:
                continue
            cur = owners.get(code)
            key = (priority(stem, code), len(stem), stem)
            if cur is None or key < cur[0]:
                owners[code] = (key, stem)

    entries = []
    for code, (_, stem) in owners.items():
        entries.append({
            "code": code,
            "name": LANG_NAMES.get(code, code),
            "model": "models/other/" + stem,
        })
    entries.sort(key=lambda e: (e["name"].lower(), e["code"]))
    return entries


def write_manifest(path, entries):
    manifest = {
        "version": 1,
        "source": "https://github.com/dkaraush/tinyasr",
        "note": "Generated by tools/prepare_models.py from model headers.",
        "languages": entries,
    }
    os.makedirs(os.path.dirname(path), exist_ok=True)
    tmp = path + ".tmp"
    with open(tmp, "w", encoding="utf-8", newline="\n") as f:
        json.dump(manifest, f, ensure_ascii=False, indent=2)
        f.write("\n")
    os.replace(tmp, path)


def build_extra_models():
    """Decompress every other *.tzf.gz into models/other and build the manifest."""
    os.makedirs(EXTRA_DIR, exist_ok=True)

    models = []  # (file_name, [lang codes])
    gz_files = sorted(f for f in os.listdir(SRC) if f.endswith(".tzf.gz"))
    for gz_name in gz_files:
        stem = gz_name[:-len(".gz")]
        if stem == BASE_ASR + ".tzf":
            continue
        src = ensure_src(gz_name)
        dst = os.path.join(EXTRA_DIR, stem)
        if decompress(src, dst):
            print(f"[wrote] other/{stem}")
        langs = model_languages(gz_header(src))
        models.append((stem, langs))

    entries = manifest_entries(models)
    write_manifest(MANIFEST, entries)
    print(f"[manifest] other/languages.json: {len(entries)} languages, {len(models)} models")
    return len(entries), len(models)


def main():
    os.makedirs(DST, exist_ok=True)
    for src_name, dst_name in FILES.items():
        src = ensure_src(src_name)
        dst = os.path.join(DST, dst_name)
        if decompress(src, dst):
            print(f"[wrote] {dst_name}")
        else:
            print(f"[ok]   {dst_name}")

    build_extra_models()
    print("Done. Plugin data/models/ populated (base + other/).")
    return 0


if __name__ == "__main__":
    sys.exit(main())
