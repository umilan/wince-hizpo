#!/usr/bin/env python3
"""Build the CE Probe browser preview: one self-contained HTML file.

  apps/ceprobe/*  +  preview/sim.c  --clang/wasm-ld-->  sim.wasm
  preview/index.html  +  preview/host.js  +  sim.wasm  +  dist/GOCE.exe  -->  OUTPUT

usage: build_preview.py OUTPUT.html [GOCE.exe]
Env: CLANG (default clang), WASMLD (default wasm-ld).
"""
import base64, os, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
out = sys.argv[1]
goce = sys.argv[2] if len(sys.argv) > 2 else os.path.join(ROOT, "dist", "GOCE.exe")
clang = os.environ.get("CLANG", "clang")
wasmld = os.environ.get("WASMLD", "wasm-ld")
bdir = os.path.join(ROOT, "build", "preview")
os.makedirs(bdir, exist_ok=True)
obj, wasm = os.path.join(bdir, "sim.o"), os.path.join(bdir, "sim.wasm")

def run(cmd):
    print("+", " ".join(cmd))
    subprocess.run(cmd, check=True)

run([clang, "--target=wasm32", "-O2", "-ffreestanding", "-nostdlib", "-fshort-wchar", "-fno-builtin", "-w",
     "-I" + os.path.join(ROOT, "apps", "ceprobe"), "-c", os.path.join(ROOT, "preview", "sim.c"), "-o", obj])
run([wasmld, "--no-entry", "--export-table", "--growable-table", "-z", "stack-size=1048576",
     "--initial-memory=16777216", obj, "-o", wasm])

page = open(os.path.join(ROOT, "preview", "index.html"), encoding="utf-8").read()
host = open(os.path.join(ROOT, "preview", "host.js"), encoding="utf-8").read()
b64 = lambda p: base64.b64encode(open(p, "rb").read()).decode()
page = page.replace("/*HOST_JS*/", host).replace("__WASM_B64__", b64(wasm)).replace("__GOCE_B64__", b64(goce))
os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
open(out, "w", encoding="utf-8").write(page)
print(f"wrote {out}: {len(page) // 1024} KB")
