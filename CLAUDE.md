# Project context for Claude

Software for a **HIZPO / Saiyeeka Windows CE 6.0 head unit** (MTK board, ARM11, 800×480) in a
Toyota RAV4. Apps run from the SD card; the unit's NAVI button starts `\SDMMC\GOCE.exe`.
The owner's goals: explore the device, then change the car UI (images, button positions)
without flashing firmware. Read `docs/device.md` before changing anything device-related.

## Knowledge base (`docs/`, index in `docs/README.md`)

- `docs/device.md`: **the** device reference, with confidence tags ([confirmed]/[likely]/[unknown]):
  identity, firmware version strings, BT MAC, launch rules, filesystem map, passwords,
  safe vs risky, open questions. Keep everything device-related in this one file.
- `docs/sd-card-guide.md`: owner's guide; rendered to `release/CEProbe-instructions.pdf`.
- `docs/ceprobe.md`, `docs/reverse-engineering.md`, `docs/toolchain.md`.
- `docs/roadmap.md` (Status section first): what the owner is focused on now; the owner's goals for the unit (launcher, music, navigation, button mapping...) with feasibility; check it before planning features.
- Where notes disagree, trust the newest on-device observation and update the tag.

## Build & test

- `make` builds `dist/GOCE.exe` (Home, the launcher NAVI opens), `dist/CEProbe.exe` and `dist/Hello.exe`; `make test` runs host tests.
- `make release` refreshes the committed `release/` folder (GOCE.exe, CEProbe.exe, SD zip, instructions PDF,
  SHA256SUMS). Run it and commit `release/` whenever app code or `docs/sd-card-guide.md` changes.
- On macOS pass `CLANG=$(brew --prefix llvm)/bin/clang LLD=$(brew --prefix lld)/bin/ld.lld`.
- `make preview` builds the browser previews (`dist/preview.html` for CE Probe, `dist/home-preview.html` for Home): the same sources compiled
  to wasm32 on a simulated unit (`preview/`, see `docs/preview.md`). Use it to check UI and flow after
  UI changes (drive it with Playwright). It is not an emulator: the hardware data is sample data.
  Code that touches the device can only be verified on the unit itself: say clearly what was tested
  on the host / in the preview and what still needs a device run.
- Keep CE Probe sources buildable for both targets: no new COREDLL import without a matching
  function in `preview/host.js` (unknown imports return 0 there).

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
- **NULL is not harmless on the unit.** The wasm preview reads address 0 as zeros; the unit faults (Home v0.38–v0.44
  died at start writing a not-yet-built theme name). A clean preview run does not prove a pointer was set.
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
- The unit ignores taps along the top ~70 px of the screen: put nothing interactive above y = 72 (no buttons in headers).
- Home UI: buttons go along the bottom of a page, with **Home / Back always the leftmost** button.
- The car UI is drawn on an **OSD layer above every window**. A window of ours left on top underneath it is
  invisible but takes every tap meant for the car. Our apps hide when the car takes the foreground
  (`car_took_over` in base.h) and CE Probe hides after starting the car app copy. Keep it that way.
- When NAVI starts `GOCE.exe` while Home already runs, the second copy must stay alive while Home or CE Probe is on
  screen and end once both are hidden: the car takes the screen back / restarts it when it ends too early, and while it
  still runs the next NAVI press only shows the car's black navi screen.
- Car-app patches (`tools/btmod.py`, `tools/mtkpatch.py`) only ever change **copies**; every original word is
  checked first. After changing `btmod.py`: regenerate `apps/ceprobe/btmod.h` (`--header`), run `--apply` on the
  owner's dump on the Mac and put the new exe CRC in `MOD_CRC` (apps/ceprobe/jobs.c). Car-app facts and addresses:
  device.md §12.

## Layout

- `apps/ceprobe/`: `base.h` (types, runtime, dynamic APIs, strings, files, log, list model),
  `info.c` (system/devices/processes/windows/registry), `jobs.c` (background jobs, tests,
  copying, crawlers, PE reader), `ui.c` (touch UI, monitor, entry point), `ceprobe.c` includes them.
- `apps/home/`: **Home**, the launcher; shares `apps/ceprobe/base.h` and `imports.h` (symlink). `home.c` is the one translation
  unit: globals, the `#include` list of its parts (in order, each uses the earlier ones) and startup. Parts: `theme.c`
  (themes, settings.txt), `draw.c` (SD programs, buttons, drawing), `music.c`, `pages.c` (Home/Apps/Clocks/Settings),
  `touch.c` (touch test, show/hide), `video.c`, `car.c` (volume, keys, key queue, radio data), `bt.c`, `media.c`
  (icons, tabs, sheet, BT source), `radio.c`, `sources.c` (CD, AUX, SD, AV), `guard.c` (start guard, log size),
  `lab.c` (Window lab: one car visit tries every way to find / show a third-party program's window), `guide.c` (Tools > Test guide and Log), `actions.c` (actions, window procedure). New pages go in a new part, included before
  `guard.c`. **Test guide**: when a build changes something to try in the car, update `GSTEPS` in guide.c (one step per
  change, with an Open action and an automatic check); results come back in `Home\tests.txt`.
- Start guard: `Home\starts.txt` counts starts that died within 15 s; after two, `Home\GOCE_prev.exe` (the previous
  build, copied there before GOCE.exe is replaced) starts instead. Deploys: copy the old GOCE.exe there first.
- Separate apps (`docs/apps.md`): `\SDMMC\Apps\<folder>\` with the exe, `app.txt`, `icon.bmp`; Home's Apps tile starts them.
  `apps/sdk/homeapp.h` is their kit (topmost window, hide for car/Home, Home button = post 0x8002, theme.txt), `apps/template/`
  the starting point; `docs/app-project-brief.md` is the brief for a separate project that builds one.
- Icons: **one set for every app, Phosphor, regular weight** (phosphoricons.com, MIT; owner's choice Dec 13); no
  hand-drawn icons, no other set or weight. `tools/icons.txt` lists them per app, `make icons` (`tools/icons.js`, Node +
  Playwright) renders the SVGs in `third_party/phosphor/regular/` into each app's `icons.gen.h`; `apps/sdk/icons.h` draws them with
  `ico(dc, ICO_x, box, cx, cy, fg, bg)` (bg = the colour under it). Sizes: docs/app-project-brief.md, Icons.
- `apps/nav/`: our Navigation app (docs/nav.md), a separate app; its map `home.map` comes from `tools/navmap.py` (OSM roads +
  the route to one destination precomputed for every road node), `make navmap` rebuilds it.
- `apps/files/`: **Files**, a separate app (`\SDMMC\Apps\Files\`): touch file browser, picture and text viewers;
  videos / music / PDFs go to the third-party apps `tools/extras.py` downloads (Total Commander, TCPMP, PocketXpdf;
  never committed; `tools/cabx.py` unpacks CE CABs); Foxit Reader, XnView, ITaskMgr come from the owner's MioPocket copy
  (`tools/mioapps.py`). docs/apps.md, "The apps on the card".
- `apps/drums/`: **Drum Seq**, a separate app (`\SDMMC\Apps\Drums\`): 4-track 16-step drum sequencer; drums synthesised at
  start, mixed by an audio thread into waveOut (the sequencer counts samples); `make dist/drums-preview.html` (silent).
  `apps/sdk/carvol.h` gives separate apps Home's car-volume strip (same checks as Home's car.c: only the known car app).
- `apps/hello/`: minimal single-file app (the first one that ran on the unit).
- `preview/`: browser preview (`sim.c` glue, `host.js` simulated unit, `index.html` page).
- `docs/`: device notes and plans. Update `docs/device.md` when a device run teaches us something.
