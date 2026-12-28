#!/usr/bin/env python3
"""Automated check that OBS instantiates our ASR filter.

Injects the filter into the saved scene collection (on the mic source),
launches OBS, greps the new log for our channel-creation line, closes OBS,
checks for crashes, and restores the original scene file.

Usage: python -I tools/test_filter_inject.py [lang]
  lang: language code for the injected filter (default: ru; e.g. fr for an
        extra model from models/other/).
"""
import json
import os
import shutil
import subprocess
import sys
import time
import uuid

try:
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
except Exception:
    pass

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SCENE_DIR = os.path.join(os.environ.get("APPDATA", ""), "obs-studio", "basic", "scenes")
SCENE_NAME = "Без названия.json"
SCENE = os.path.join(SCENE_DIR, SCENE_NAME)
BACKUP = os.path.join(ROOT, "tools", "scene_backup.json")
OBS_EXE = r"C:\Program Files\obs-studio\bin\64bit\obs64.exe"
OBS_DIR = os.path.dirname(OBS_EXE)
LOG_DIR = os.path.join(os.environ.get("APPDATA", ""), "obs-studio", "logs")
CRASH_DIR = os.path.join(os.environ.get("APPDATA", ""), "obs-studio", "crashes")


def kill_obs():
    subprocess.run(["taskkill", "/IM", "obs64.exe", "/F"], capture_output=True)


def filter_obj(lang="ru"):
    return {
        "prev_ver": 553648131,
        "name": "Speech to Text (TinyASR)",
        "uuid": str(uuid.uuid4()),
        "id": "obs_subtitles_asr_filter",
        "versioned_id": "obs_subtitles_asr_filter",
        "settings": {"lang": lang, "quality": 1, "color": 0xFF6EE7B7, "label": ""},
        "mixers": 255,
        "sync": 0,
        "flags": 0,
        "volume": 1.0,
        "balance": 0.5,
        "enabled": True,
        "muted": False,
        "push-to-mute": False,
        "push-to-mute-delay": 0,
        "push-to-talk": False,
        "push-to-talk-delay": 0,
        "hotkeys": {},
        "deinterlace_mode": 0,
        "deinterlace_field_order": 0,
        "monitoring_type": 0,
        "monitoring_enabled": False,
        "private_settings": {},
    }


def main():
    lang = sys.argv[1] if len(sys.argv) > 1 else "ru"
    if not os.path.exists(SCENE):
        print("scene file not found:", SCENE)
        return 2
    kill_obs()
    time.sleep(1)
    if not os.path.exists(BACKUP):
        shutil.copy2(SCENE, BACKUP)
    d = json.load(open(SCENE, encoding="utf-8"))
    mic = d.get("AuxAudioDevice1")
    if not mic:
        print("no AuxAudioDevice1 in scene")
        return 2
    filters = [f for f in (mic.get("filters") or []) if f.get("id") != "obs_subtitles_asr_filter"]
    filters.append(filter_obj(lang))
    mic["filters"] = filters
    with open(SCENE, "w", encoding="utf-8") as f:
        json.dump(d, f, ensure_ascii=False, indent=4)
    print(f"[ok] filter injected into mic source (lang={lang})")

    crash_before = set(os.listdir(CRASH_DIR)) if os.path.isdir(CRASH_DIR) else set()
    log_before = set(os.listdir(LOG_DIR)) if os.path.isdir(LOG_DIR) else set()

    p = subprocess.Popen([OBS_EXE], cwd=OBS_DIR)
    time.sleep(16)
    # close gracefully
    subprocess.run(["powershell", "-NoProfile", "-Command",
                    f"$p=Get-Process -Id {p.pid} -ErrorAction SilentlyContinue; if($p){{[void]$p.CloseMainWindow()}}"],
                   capture_output=True)
    try:
        p.wait(timeout=25)
    except subprocess.TimeoutExpired:
        subprocess.run(["taskkill", "/IM", "obs64.exe", "/F"], capture_output=True)

    time.sleep(1)
    log_after = set(os.listdir(LOG_DIR)) if os.path.isdir(LOG_DIR) else set()
    new_logs = sorted(log_after - log_before)
    crash_after = set(os.listdir(CRASH_DIR)) if os.path.isdir(CRASH_DIR) else set()
    new_crashes = sorted(crash_after - crash_before)

    print("exit_code:", p.returncode)
    print("new_crashes:", new_crashes or "none")
    if new_logs:
        lp = os.path.join(LOG_DIR, new_logs[-1])
        print("log:", lp)
        with open(lp, encoding="utf-8", errors="replace") as f:
            for line in f:
                ll = line.lower()
                if "obs-subtitles" in ll or "tinyasr" in ll or ("filter" in ll and "error" in ll):
                    print("  ", line.rstrip()[:200])

    # restore the original scene file
    if os.path.exists(BACKUP):
        shutil.copy2(BACKUP, SCENE)
        print("[ok] scene restored")
    return 0


if __name__ == "__main__":
    sys.exit(main())
