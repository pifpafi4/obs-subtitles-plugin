#!/usr/bin/env python3
"""Package the built plugin into a release-ready folder and zip.

Produces:
  output/<variant>/obs-subtitles-plugin/
      obs-subtitles-plugin.dll
      data/locale/{en-US,ru-RU}.ini
      data/models/{en-ru-uk.tzf, silero_vad.onnx, tinypar.tpar}
      data/models/other/{<selected>.tzf, languages.json}   (if extra models selected)
  output/obs-subtitles-plugin-<variant>.zip   (same tree, for GitHub Releases)

The base model (en-ru-uk) is always included. Extra models are unpacked on
demand from third_party/tinyasr/models/<model>.tzf.gz and the manifest is
generated only for the selected models.

Usage:
  python tools/package_plugin.py --variant en-ru-uk --models base
  python tools/package_plugin.py --variant multi --models fr-de zh
  python tools/package_plugin.py --variant all --models all
"""

import argparse
import gzip
import os
import shutil
import sys
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)

import prepare_models as pm  # noqa: E402

DLL = os.path.join(ROOT, "build", "obs-subtitles-plugin.dll")
LOCALE = os.path.join(ROOT, "data", "obs-plugins", "obs-subtitles-plugin", "locale")
OUT_ROOT = os.path.join(ROOT, "output")
PLUGIN_DIR_NAME = "obs-subtitles-plugin"
STORED_EXTS = (".tzf", ".onnx", ".tpar")


def list_extra_gz():
    return sorted(f for f in os.listdir(pm.SRC)
                  if f.endswith(".tzf.gz") and f[:-len(".gz")] != pm.BASE_ASR + ".tzf")


def normalize_model(token):
    """'fr-de' / 'fr-de.tzf' / 'fr-de.tzf.gz' -> 'fr-de.tzf'."""
    name = os.path.basename(token.strip().replace("\\", "/"))
    for suffix in (".gz",):
        if name.endswith(suffix):
            name = name[:-len(suffix)]
    if not name.endswith(".tzf"):
        name += ".tzf"
    return name


def resolve_models(tokens):
    """Return the list of extra .tzf stems (file names) to include."""
    tokens = [t for t in tokens if t]
    if not tokens or tokens == ["base"]:
        return []
    if tokens == ["all"]:
        return [f[:-len(".gz")] for f in list_extra_gz()]

    extra = []
    base = pm.BASE_ASR + ".tzf"
    for t in tokens:
        if t == "all":
            raise SystemExit("--models all cannot be combined with other model names")
        stem = normalize_model(t)
        if stem == base:
            continue
        if stem not in extra:
            extra.append(stem)
    return extra


def copy_file_dedup(src, dst):
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    shutil.copy2(src, dst)


def unzip_gz(gz_path, dst_path):
    os.makedirs(os.path.dirname(dst_path), exist_ok=True)
    with gzip.open(gz_path, "rb") as f_in:
        with open(dst_path, "wb") as f_out:
            while True:
                chunk = f_in.read(4 * 1024 * 1024)
                if not chunk:
                    break
                f_out.write(chunk)


def zip_tree(src_dir, zip_path, arc_root):
    tmp = zip_path + ".tmp"
    with zipfile.ZipFile(tmp, "w", allowZip64=True) as zf:
        for root, dirs, files in os.walk(src_dir):
            dirs.sort()
            files.sort()
            for name in files:
                full = os.path.join(root, name)
                rel = os.path.relpath(full, src_dir).replace("\\", "/")
                arcname = arc_root + "/" + rel
                zi = zipfile.ZipInfo.from_file(full, arcname=arcname)
                if name.lower().endswith(STORED_EXTS):
                    zi.compress_type = zipfile.ZIP_STORED
                else:
                    zi.compress_type = zipfile.ZIP_DEFLATED
                with open(full, "rb") as f, zf.open(zi, "w") as dst:
                    shutil.copyfileobj(f, dst, 4 * 1024 * 1024)
    os.replace(tmp, zip_path)


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--variant", default="custom",
                    help="output name: output/<variant>/ and output/obs-subtitles-plugin-<variant>.zip")
    ap.add_argument("--models", nargs="+", default=["base"],
                    help="'base' (only en-ru-uk, default), 'all', or one/more model names "
                         "like fr-de zh en-es-it-pt")
    ap.add_argument("--out-root", default=OUT_ROOT, help="output root directory (default: output/)")
    args = ap.parse_args()

    if not os.path.exists(DLL):
        raise SystemExit(f"DLL not built: {DLL}\nRun tools\\build_plugin.bat first.")
    if not os.path.isdir(LOCALE):
        raise SystemExit(f"locale dir not found: {LOCALE}")

    extra = resolve_models(args.models)

    # Validate every requested model exists before doing any heavy work.
    for stem in extra:
        gz = os.path.join(pm.SRC, stem + ".gz")
        if not os.path.exists(gz):
            pm.ensure_src(stem + ".gz")  # downloads from GitHub if missing

    out_root = os.path.abspath(args.out_root)
    variant_dir = os.path.join(out_root, args.variant)
    plugin_root = os.path.join(variant_dir, PLUGIN_DIR_NAME)
    zip_path = os.path.join(out_root, f"obs-subtitles-plugin-{args.variant}.zip")

    if os.path.isdir(variant_dir):
        shutil.rmtree(variant_dir)
    os.makedirs(os.path.join(plugin_root, "data", "models", "other"), exist_ok=True)
    os.makedirs(os.path.join(plugin_root, "data", "locale"), exist_ok=True)

    # DLL + locale
    copy_file_dedup(DLL, os.path.join(plugin_root, "obs-subtitles-plugin.dll"))
    for name in sorted(os.listdir(LOCALE)):
        if name.lower().endswith(".ini"):
            copy_file_dedup(os.path.join(LOCALE, name),
                            os.path.join(plugin_root, "data", "locale", name))

    # Base runtime model files (always).
    for gz_name, dst_name in pm.FILES.items():
        src = pm.ensure_src(gz_name)
        dst = os.path.join(plugin_root, "data", "models", dst_name)
        print(f"[base]   {dst_name}")
        unzip_gz(src, dst)

    # Selected extra models.
    models_info = []
    for stem in extra:
        gz_name = stem + ".gz"
        src = pm.ensure_src(gz_name)
        dst = os.path.join(plugin_root, "data", "models", "other", stem)
        print(f"[extra]  {stem}")
        unzip_gz(src, dst)
        models_info.append((stem, pm.model_languages(pm.gz_header(src))))

    entries = pm.manifest_entries(models_info)
    pm.write_manifest(os.path.join(plugin_root, "data", "models", "other", "languages.json"),
                      entries)

    zip_tree(plugin_root, zip_path, PLUGIN_DIR_NAME)

    def dir_size(p):
        return sum(os.path.getsize(os.path.join(r, f))
                   for r, _, fs in os.walk(p) for f in fs)

    print()
    print(f"[done] variant : {args.variant}")
    print(f"[done] models  : base en-ru-uk" + (f" + {len(extra)} extra" if extra else ""))
    print(f"[done] languages in manifest: {len(entries)}")
    print(f"[done] folder  : {plugin_root}  ({dir_size(plugin_root) / 1048576:.2f} MB)")
    print(f"[done] zip     : {zip_path}  ({os.path.getsize(zip_path) / 1048576:.2f} MB)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
