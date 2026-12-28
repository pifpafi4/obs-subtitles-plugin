#!/usr/bin/env python3
"""Automated repro of the caption box resize crash.

Temporarily enables obs-websocket (auth off), launches OBS, finds the
"obs_subtitles_caption_source" input and repeatedly changes its box size via
SetInputSettings (which calls our source's update() -> texture rebuild),
verifying OBS stays alive and no crash dump appears. Restores config after.
"""
import json
import os
import shutil
import subprocess
import sys
import time

try:
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
except Exception:
    pass

import websocket

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
WS_CFG = os.path.join(os.environ.get("APPDATA", ""), "obs-studio", "plugin_config",
                      "obs-websocket", "config.json")
WS_BAK = os.path.join(ROOT, "tools", "obs_ws_backup.json")
OBS_EXE = r"C:\Program Files\obs-studio\bin\64bit\obs64.exe"
OBS_DIR = os.path.dirname(OBS_EXE)
CRASH_DIR = os.path.join(os.environ.get("APPDATA", ""), "obs-studio", "crashes")
LOG_DIR = os.path.join(os.environ.get("APPDATA", ""), "obs-studio", "logs")


def kill_obs():
    subprocess.run(["taskkill", "/IM", "obs64.exe", "/F"], capture_output=True)


def ws_send(ws, op, d):
    ws.send(json.dumps({"op": op, "d": d}))


def ws_req(ws, rtype, data=None, rid="1"):
    ws_send(ws, 6, {"requestType": rtype, "requestId": rid, "requestData": data or {}})
    deadline = time.time() + 5
    while time.time() < deadline:
        msg = json.loads(ws.recv())
        if msg.get("op") == 7 and msg["d"].get("requestId") == rid:
            return msg["d"]
    raise TimeoutError(rtype)


def main():
    kill_obs()
    time.sleep(1)
    # backup + enable websocket without auth
    if os.path.exists(WS_CFG) and not os.path.exists(WS_BAK):
        shutil.copy2(WS_CFG, WS_BAK)
    cfg = {}
    if os.path.exists(WS_CFG):
        cfg = json.load(open(WS_CFG, encoding="utf-8"))
    cfg["server_enabled"] = True
    cfg["auth_required"] = False
    cfg.setdefault("server_port", 4455)
    with open(WS_CFG, "w", encoding="utf-8") as f:
        json.dump(cfg, f)
    print("[ok] websocket enabled temporarily")

    crash_before = set(os.listdir(CRASH_DIR)) if os.path.isdir(CRASH_DIR) else set()
    p = subprocess.Popen([OBS_EXE], cwd=OBS_DIR)

    ws = None
    try:
        for _ in range(40):
            time.sleep(0.5)
            try:
                ws = websocket.create_connection("ws://127.0.0.1:4455", timeout=3)
                break
            except Exception:
                ws = None
        if not ws:
            print("could not connect to obs-websocket")
            return 1
        hello = json.loads(ws.recv())
        if hello.get("op") != 0:
            print("unexpected first message:", hello)
            return 1
        ws_send(ws, 1, {"rpcVersion": 1})
        ident = json.loads(ws.recv())
        if ident.get("op") != 2:
            print("identify failed:", ident)
            return 1
        print("[ok] websocket connected")

        # find our caption source
        resp = ws_req(ws, "GetInputList")
        inputs = resp["responseData"]["inputs"]
        name = None
        for inp in inputs:
            if inp.get("inputKind") == "obs_subtitles_caption_source":
                name = inp["inputName"]
                break
        if not name:
            print("caption source not found; inputs:", [(i.get("inputName"), i.get("inputKind")) for i in inputs])
            return 1
        print("[ok] caption source:", name)

        sizes = [(700, 150), (400, 100), (1500, 420), (900, 260), (1100, 220)]
        for i, (w, h) in enumerate(sizes):
            resp = ws_req(ws, "SetInputSettings",
                          {"inputName": name,
                           "inputSettings": {"width": w, "height": h,
                                             "corner_radius": 8 + i * 10,
                                             "border_width": i * 2,
                                             "border_color": 0xFF6EE7B7,
                                             "padding": 6 + i * 3,
                                             "bg_enabled": True},
                           "overlay": True})
            st = resp.get("requestStatus", {})
            time.sleep(0.5)
            alive = p.poll() is None
            # health check
            ok = False
            if alive:
                try:
                    v = ws_req(ws, "GetVersion", rid=f"v{w}")
                    ok = v.get("requestStatus", {}).get("result", False)
                except Exception as e:
                    ok = False
            print(f"  set {w}x{h}: result={st.get('result')} alive={alive} ws_ok={ok}")
            if not alive:
                break
    finally:
        try:
            if ws:
                ws.close()
        except Exception:
            pass

    # close gracefully
    if p.poll() is None:
        subprocess.run(["powershell", "-NoProfile", "-Command",
                        f"$p=Get-Process -Id {p.pid} -ErrorAction SilentlyContinue; if($p){{[void]$p.CloseMainWindow()}}"],
                       capture_output=True)
        try:
            p.wait(timeout=25)
        except subprocess.TimeoutExpired:
            kill_obs()
    time.sleep(0.5)
    crash_after = set(os.listdir(CRASH_DIR)) if os.path.isdir(CRASH_DIR) else set()
    new_crashes = sorted(crash_after - crash_before)
    print("obs exit:", p.returncode)
    print("new_crashes:", new_crashes or "none")

    # restore websocket config
    if os.path.exists(WS_BAK):
        shutil.copy2(WS_BAK, WS_CFG)
        os.remove(WS_BAK)
        print("[ok] websocket config restored")
    return 0 if not new_crashes else 1


if __name__ == "__main__":
    sys.exit(main())
