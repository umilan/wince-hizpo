# Project context for Claude

Software for a **HIZPO / Saiyeeka Windows CE 6.0 head unit** (MTK board, ARM11, 800×480) in a
Toyota RAV4. Apps run from the SD card; the unit's NAVI button starts `\SDMMC\GOCE.exe`.
The owner's goals: explore the device, then change the car UI (images, button positions)
without flashing firmware. Read `docs/device.md` and `docs/device-reference.md` before changing anything device-related.

## Knowledge base

- `docs/device.md`: device notes, open questions (update after each device run).
- `docs/device-reference.md`: device reference with confidence tags ([confirmed]/[likely]/[unknown]):
  version strings, BT MAC, filesystem map, launch rules, passwords, safe vs risky actions.
- `docs/toolchain.md`, `docs/ceprobe.md`, `docs/reverse-engineering.md`.
- Where sources disagree, trust a newer on-device observation and record it in `docs/device.md`.

## Build & test

- `make` builds `dist/GOCE.exe` (CE Probe) and `dist/Hello.exe`; `make test` runs host tests.
- On macOS pass `CLANG=$(brew --prefix llvm)/bin/clang LLD=$(brew --prefix lld)/bin/ld.lld`.
- There is no emulator. Code that touches the device can only be verified on the unit itself:
  say clearly what was tested on the host and what still needs a device run.

## How the binaries are made (don't break these rules)

- **Freestanding C, no C runtime.** `clang --target=armv4t-none-eabi -marm`, linked with
  `ld.lld`, packed into a PE by `tools/build.py` (machine 0x01C0, subsystem 9 = CE GUI,
  image base 0x10000, base relocations, zero-filled `.bss`, 256 KB stack).
- **Imports:** each app's `imports.h` lists static COREDLL imports. If one is missing on the
  device the app does not start at all, so keep that list to long-standing core functions.
  Everything optional goes in `DYNLIST` (apps/ceprobe/base.h), resolved at runtime with
  `GetProcAddressW`, and every call site must handle a NULL pointer.
- **No unaligned 32/16-bit loads.** ARMv4/v5 cores fault or return rotated data. Buffers read
  as `DWORD` must be `DWORD` arrays; parsed file data uses byte-wise `rd16`/`rd32`.
- **No floating point.** Integer division works through the `__aeabi_*` helpers in base.h.
- **`wsprintfW` writes at most ~1024 characters and has no bounds check.** Never format several
  paths into one call; write pieces with `fput` instead.
- **Threads:** the UI thread owns the list (`g_ln`); background jobs (`start_job`) only log and
  write files. Generating into a file from a job goes through `gen_to_file` (takes `g_gencs`).
- Check the output for instructions newer than ARMv4T (`llvm-objdump -d`): no `blx`, `clz`,
  `ldrd`/`strd` or VFP. `mul`/`mla`/`umull`/`smull` are fine (llvm-objdump shows some as `<unknown>`).

## Safety rules for device code

- Tests and probes must be **passive**: never write to serial ports or send data to the MCU,
  and never send unknown `DeviceIoControl` codes to drivers, unless the owner asks for that
  specific action.
- Never overwrite a device file without first copying the original to `\SDMMC\CEProbe\backup\`.
- Don't write outside the SD card unless that is the point of the feature (e.g. replacing a UI image).
- The car app runs full-screen and topmost: our windows must be `WS_EX_TOPMOST` to be seen.

## Layout

- `apps/ceprobe/`: `base.h` (types, runtime, dynamic APIs, strings, files, log, list model),
  `info.c` (system/devices/processes/windows/registry), `jobs.c` (background jobs, tests,
  copying, crawlers, PE reader), `ui.c` (touch UI, monitor, entry point), `ceprobe.c` includes them.
- `apps/hello/`: minimal single-file app, the template for new apps.
- `docs/`: device notes and plans. Update `docs/device.md` when a device run teaches us something.
