#!/usr/bin/env python3
"""Build the CE Probe browser preview: one self-contained HTML file.

  apps/ceprobe/*  +  preview/sim.c  --clang/wasm-ld-->  sim.wasm
  preview/index.html  +  preview/host.js  +  sim.wasm  +  dist/GOCE.exe  -->  OUTPUT

usage: build_preview.py OUTPUT.html [GOCE.exe] [home | files | drums | nav MAP]
  "home": preview the Home launcher (apps/home) instead of CE Probe.
  "nav MAP": the Navigation app (apps/nav, pass its exe) with MAP on the simulated card and the GPS driving
  preview/nav-track.json.
Env: CLANG (default clang), WASMLD (default wasm-ld).
"""
import base64, os, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
out = sys.argv[1]
goce = sys.argv[2] if len(sys.argv) > 2 else os.path.join(ROOT, "dist", "GOCE.exe")
mode = sys.argv[3] if len(sys.argv) > 3 else ""
home = mode in ("home", "nav", "files", "drums")             # nav: the Navigation app (apps/nav) + its map, worded like Home
nav = mode == "nav"
files = mode == "files"
drums = mode == "drums"
navmap = sys.argv[4] if nav and len(sys.argv) > 4 else ""
clang = os.environ.get("CLANG", "clang")
wasmld = os.environ.get("WASMLD", "wasm-ld")
bdir = os.path.join(ROOT, "build", "preview-nav" if nav else "preview-files" if files else "preview-drums" if drums else "preview-home" if home else "preview")
os.makedirs(bdir, exist_ok=True)
obj, wasm = os.path.join(bdir, "sim.o"), os.path.join(bdir, "sim.wasm")

def run(cmd):
    print("+", " ".join(cmd))
    subprocess.run(cmd, check=True)

run([clang, "--target=wasm32", "-O2", "-ffreestanding", "-nostdlib", "-fshort-wchar", "-fno-builtin", "-w"] + (["-DAPP_NAV"] if nav else ["-DAPP_FILES"] if files else ["-DAPP_DRUMS"] if drums else ["-DAPP_HOME"] if home else []) + [
     "-I" + os.path.join(ROOT, "apps", "ceprobe"), "-c", os.path.join(ROOT, "preview", "sim.c"), "-o", obj])
run([wasmld, "--no-entry", "--export-table", "--growable-table", "-z", "stack-size=1048576",
     "--initial-memory=" + str(33554432 if nav else 16777216), obj, "-o", wasm])

page = open(os.path.join(ROOT, "preview", "index.html"), encoding="utf-8").read()
host = open(os.path.join(ROOT, "preview", "host.js"), encoding="utf-8").read()
b64 = lambda p: base64.b64encode(open(p, "rb").read()).decode()
if home:                                    # same page, worded for the launcher
    page = page.replace("\\SDMMC\\CEProbe", "\\SDMMC\\Home").replace("\\\\SDMMC\\\\CEProbe", "\\\\SDMMC\\\\Home")
    page = page.replace(" Try it with a new image: in CE Probe open", "<!--").replace("stand-in car UI uses your image.</p>", "--></p>")
    page = page.replace("(try <b>Tests → Hardware keys test</b>)", "").replace("CE Probe", "Home")
extra = "[]"
if navmap:                                  # the map goes on the simulated card, plus a demo drive for the GPS
    tp = os.path.join(ROOT, "preview", "nav-track.json")    # tools/navmap.py --track
    track = open(tp).read() if os.path.exists(tp) else "null"
    extra = '[["\\\\SDMMC\\\\Apps\\\\Navigation\\\\home.map", b64("' + b64(navmap) + '")]]'
    page = page.replace("/*GPS_TRACK*/null", track)
page = page.replace("/*EXTRA_FILES*/[]", extra)
page = page.replace("/*HOST_JS*/", host).replace("__WASM_B64__", b64(wasm)).replace("__GOCE_B64__", b64(goce))
os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
open(out, "w", encoding="utf-8").write(page)
print(f"wrote {out}: {len(page) // 1024} KB")
