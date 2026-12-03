#!/usr/bin/env python3
"""Generate do-nothing stand-ins for every COREDLL import of CE Probe, except the ones
the host harness implements itself (file I/O, wsprintfW, ...). Output: build/host/stubs.inc"""
import re, sys
imports, out = sys.argv[1], sys.argv[2]
own = {"CreateFileW", "ReadFile", "SetFilePointer", "CloseHandle", "GetLastError", "wsprintfW", "GetFileSize",
       "WriteFile", "EnterCriticalSection", "LeaveCriticalSection", "InitializeCriticalSection", "GetLocalTime",
       "CreateThread"}
lines = []
for ret, name, args in re.findall(r'^IMP\(([^,]+),\s*(\w+)\s*,\s*(\(.*\))\)\s*$', open(imports).read(), re.M):
    if name in own:
        continue
    inner = args.strip()[1:-1].strip()
    if inner in ("", "void"):
        params = "void"
    else:
        params = ", ".join("..." if t.strip() == "..." else f"{t.strip()} a{i}" for i, t in enumerate(inner.split(",")))
    body = "" if ret.strip() == "void" else " return 0;"
    lines.append(f"static {ret} stub_{name}({params}) {{{body}}}\n{ret} (*__imp_{name}){args} = stub_{name};")
lines.append("static HANDLE stub_CreateThread(void *a, DWORD b, DWORD (*c)(void *), void *d, DWORD e, DWORD *f) { return 0; }")
lines.append("HANDLE (*__imp_CreateThread)(void *, DWORD, DWORD (*)(void *), void *, DWORD, DWORD *) = stub_CreateThread;")
open(out, "w").write("\n".join(lines) + "\n")
