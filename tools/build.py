#!/usr/bin/env python3
"""
Build a Windows CE (ARM) .exe without CeGCC:
  clang (armv4t, ARM mode, freestanding) -> ld.lld (ELF at 0x11000) -> this script packs a PE.

Usage: python3 tools/build.py apps/ceprobe/ceprobe.c dist/GOCE.exe
Tools: CLANG and LLD environment variables (default: clang, ld.lld).
The C file must define `entry` (WinMain-style) and include imports.h (IMP(...) list of COREDLL functions).
"""
import os, re, struct, subprocess, sys, time
CLANG = os.environ.get("CLANG", "clang")
LLD = os.environ.get("LLD", "ld.lld")
from elftools.elf.elffile import ELFFile

IMAGE_BASE = 0x10000
TEXT_RVA = 0x1000
SECT_ALIGN = 0x1000
FILE_ALIGN = 0x200
DLL = "COREDLL.dll"

def align(x, a): return (x + a - 1) & ~(a - 1)

def run(cmd):
    print("+", " ".join(cmd))
    subprocess.run(cmd, check=True)

def gen_imports(names, path):
    L = ['.section .idata,"aw",%progbits', '.balign 4', '.globl __idata_desc', '__idata_desc:',
         f'.word __ilt - {IMAGE_BASE}', '.word 0', '.word 0',
         f'.word __dllname - {IMAGE_BASE}', f'.word __iat - {IMAGE_BASE}',
         '.word 0,0,0,0,0',                       # null descriptor
         '__ilt:']
    L += [f'.word __hn_{n} - {IMAGE_BASE}' for n in names] + ['.word 0']
    L += ['.globl __iat', '__iat:']
    for n in names:
        L += [f'.globl __imp_{n}', f'__imp_{n}:', f'.word __hn_{n} - {IMAGE_BASE}']
    L += ['.word 0', '.globl __iat_end', '__iat_end:']
    for n in names:
        L += [f'__hn_{n}:', '.hword 0', f'.asciz "{n}"', '.balign 2']
    L += ['__dllname:', f'.asciz "{DLL}"', '.balign 4', '.globl __idata_end', '__idata_end:']
    open(path, "w").write("\n".join(L) + "\n")

def main(src, out):
    srcdir = os.path.dirname(os.path.abspath(src))
    work = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(out))), "build", "obj_" + os.path.splitext(os.path.basename(out))[0])
    os.makedirs(work, exist_ok=True)
    names = re.findall(r'^IMP\([^,]+,\s*(\w+)\s*,', open(os.path.join(srcdir, "imports.h")).read(), re.M)

    gen_imports(names, f"{work}/imports.s")
    open(f"{work}/link.ld", "w").write(f"""
ENTRY(entry)
SECTIONS {{
  . = {IMAGE_BASE + TEXT_RVA:#x};
  .text : {{ *(.text.entry) *(.text*) *(.rodata*) *(.idata) *(.data*) }}
  .bss (NOLOAD) : {{ *(.bss*) *(COMMON) }}
  /DISCARD/ : {{ *(.ARM.exidx*) *(.ARM.extab*) *(.comment) *(.note*) }}
}}
""")
    cflags = ["--target=armv4t-none-eabi", "-marm", "-mfloat-abi=soft", "-Os", "-ffreestanding",
              "-fno-builtin", "-fshort-wchar", "-fno-pic", "-fno-stack-protector", "-fno-exceptions",
              "-fno-unwind-tables", "-fno-asynchronous-unwind-tables", "-Wall", "-Wno-unused-function"]
    run([CLANG, *cflags, "-I", srcdir, "-c", src, "-o", f"{work}/main.o"])
    run([CLANG, "--target=armv4t-none-eabi", "-c", f"{work}/imports.s", "-o", f"{work}/imports.o"])
    run([LLD, "-T", f"{work}/link.ld", "--emit-relocs", "-nostdlib",
         "-o", f"{work}/prog.elf", f"{work}/main.o", f"{work}/imports.o"])

    elf = ELFFile(open(f"{work}/prog.elf", "rb"))
    text = elf.get_section_by_name(".text")
    assert text["sh_addr"] == IMAGE_BASE + TEXT_RVA
    image = bytearray(text.data())
    syms = {s.name: s["st_value"] for s in elf.get_section_by_name(".symtab").iter_symbols()}
    for s in elf.iter_sections():
        if s["sh_flags"] & 2 and s.name not in (".text", ".bss") and s["sh_size"]:
            sys.exit(f"unexpected allocated section {s.name}")
    undef = [s.name for s in elf.get_section_by_name(".symtab").iter_symbols()
             if s["st_shndx"] == "SHN_UNDEF" and s.name]
    if undef: sys.exit(f"undefined symbols: {undef}")

    # base relocations: every absolute 32-bit address outside the import table
    idata_lo, idata_hi = syms["__idata_desc"], syms["__idata_end"]
    fixups, types = [], {}
    rel = elf.get_section_by_name(".rel.text")
    for r in rel.iter_relocations():
        t = r["r_info_type"]; types[t] = types.get(t, 0) + 1
        if t == 2:  # R_ARM_ABS32
            if not (idata_lo <= r["r_offset"] < idata_hi):
                fixups.append(r["r_offset"] - IMAGE_BASE)
        elif t not in (28, 29, 3, 42):  # CALL, JUMP24, REL32, PREL31 are PC-relative
            sys.exit(f"unhandled relocation type {t} at {r['r_offset']:#x}")
    print("relocation types:", types, "-> base fixups:", len(fixups))

    reloc = bytearray()
    pages = {}
    for f in sorted(set(fixups)): pages.setdefault(f & ~0xFFF, []).append(f & 0xFFF)
    for page, offs in sorted(pages.items()):
        entries = [(3 << 12) | o for o in offs]          # IMAGE_REL_BASED_HIGHLOW
        if len(entries) % 2: entries.append(0)
        reloc += struct.pack("<II", page, 8 + 2 * len(entries)) + struct.pack(f"<{len(entries)}H", *entries)

    bss = elf.get_section_by_name(".bss")
    end = text["sh_addr"] + len(image)
    if bss is not None and bss["sh_size"]:
        assert bss["sh_addr"] >= end, "bss must follow text"
        end = bss["sh_addr"] + bss["sh_size"]
    text_vsize = end - text["sh_addr"]          # loader zero-fills past the raw data
    text_rawlen = len(image)
    reloc_rva = align(TEXT_RVA + text_vsize, SECT_ALIGN)
    size_of_image = align(reloc_rva + len(reloc), SECT_ALIGN)
    hdr_size = 0x400
    text_raw = align(text_rawlen, FILE_ALIGN)
    reloc_raw = align(len(reloc), FILE_ALIGN)
    entry_rva = syms["entry"] - IMAGE_BASE
    imp_rva = idata_lo - IMAGE_BASE
    iat_rva, iat_size = syms["__iat"] - IMAGE_BASE, syms["__iat_end"] - syms["__iat"]

    dos = bytearray(0x40); dos[0:2] = b"MZ"; struct.pack_into("<I", dos, 0x3C, 0x40)
    coff = struct.pack("<HHIIIHH", 0x01C0, 2, int(time.time()), 0, 0, 224, 0x010E)
    dirs = [(0, 0)] * 16
    dirs[1] = (imp_rva, 40)
    dirs[5] = (reloc_rva, len(reloc))
    dirs[12] = (iat_rva, iat_size)
    opt = struct.pack("<HBBIIIIIIIIIHHHHHHIIIIHHIIIIII",
                      0x10B, 9, 0, text_raw, reloc_raw, text_vsize - text_rawlen, entry_rva, TEXT_RVA, TEXT_RVA,
                      IMAGE_BASE, SECT_ALIGN, FILE_ALIGN,
                      4, 0, 0, 0, 4, 0,          # OS 4.0, image 0.0, subsystem 4.0
                      0, size_of_image, hdr_size, 0,
                      9, 0,                      # IMAGE_SUBSYSTEM_WINDOWS_CE_GUI
                      0x40000, 0x2000, 0x100000, 0x1000, 0, 16)   # 256 KB stack
    opt += b"".join(struct.pack("<II", *d) for d in dirs)
    assert len(opt) == 224
    sect = lambda name, vs, va, rs, rp, ch: struct.pack("<8sIIIIIIHHI", name, vs, va, rs, rp, 0, 0, 0, 0, ch)
    sects = sect(b".text", text_vsize, TEXT_RVA, text_raw, hdr_size, 0xE0000060)
    sects += sect(b".reloc", len(reloc), reloc_rva, reloc_raw, hdr_size + text_raw, 0x42000040)

    headers = bytearray(dos + b"PE\0\0" + coff + opt + sects)
    headers += bytes(hdr_size - len(headers))
    pe = headers + image + bytes(text_raw - text_rawlen) + reloc + bytes(reloc_raw - len(reloc))
    open(out, "wb").write(pe)
    print(f"wrote {out}: {len(pe)} bytes, entry RVA {entry_rva:#x}, {len(names)} imports from {DLL}")

if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
