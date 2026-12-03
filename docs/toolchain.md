# Toolchain: Windows CE ARM programs without the CE SDK

Microsoft's tools for CE 6.0 (Visual Studio 2008 + platform SDK) are Windows-only and hard
to get. This project builds CE programs with standard LLVM tools instead.

## Pipeline (`tools/build.py`)

1. **clang** compiles one C file per app: `--target=armv4t-none-eabi -marm -mfloat-abi=soft
   -ffreestanding -fshort-wchar -fno-pic -Os`. ARMv4T in ARM mode runs on every ARM core that
   Windows CE 6.0 supports; `-fshort-wchar` makes `L"..."` 16-bit like Windows.
2. The script reads the app's `imports.h` (`IMP(ret, name, args)`) and generates an import
   table (descriptors, lookup table, IAT) for `COREDLL.dll` as assembly. The C code calls
   functions through `__imp_<name>` pointers, which the CE loader fills in.
3. **ld.lld** links everything at address 0x11000 into one ELF with `--emit-relocs`.
4. The script writes the PE: DOS stub, PE/COFF headers (machine 0x01C0 ARM, subsystem 9
   WINDOWS_CE_GUI 4.0, image base 0x10000), one RWX `.text` section (code, data, import
   table; `.bss` is zero-filled by the loader past the raw data) and a `.reloc` section built
   from the ELF's absolute relocations (import-table RVAs excluded).

## The entry point

Windows CE calls the exe's entry point like `WinMain(hInstance, hPrev, cmdline, show)`,
so each app defines `int entry(HANDLE, HANDLE, WCHAR *, int)` in section `.text.entry`.

## No C runtime

`base.h` provides `memset`/`memcpy`/`memmove`, the `__aeabi_mem*` aliases and the
`__aeabi_[u]idiv[mod]` division helpers (the CPU has no divide instruction). There is no
`printf`, no `malloc` (use static buffers; `.bss` is free) and no floating point.

## Checking a build

```sh
llvm-objdump -d --triple=armv4t build/obj_GOCE/prog.elf | grep -E "\bblx\b|\bclz\b|ldrd|strd|vmov"
python3 -c "import pefile; pe=pefile.PE('dist/GOCE.exe'); print(hex(pe.FILE_HEADER.Machine), pe.OPTIONAL_HEADER.Subsystem)"
```

The first command must print nothing; the second prints `0x1c0 9`.
