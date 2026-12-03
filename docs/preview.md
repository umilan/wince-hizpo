# Browser preview (simulator)

`release/preview.html` runs CE Probe in any modern browser (Mac, PC, phone). Open the file, or
use the published link. Nothing is installed and nothing leaves the browser.

## What it is

- **The real app.** The unchanged CE Probe C source (`apps/ceprobe/`) is compiled to
  WebAssembly. Every screen, button, list, preview, export and log line is CE Probe's own code.
- **A simulated head unit.** `preview/host.js` answers every Windows CE call the app makes:
  drawing (GDI on an 800×480 canvas), files, registry, processes, windows, timers, serial ports.
- **Sample data.** Drivers, processes, registry, files and the stand-in car UI are made up
  for the preview. Confirmed device facts are used where known (CE 6.0, 800×480, RAM, BT MAC,
  firmware versions; see `device.md`). Replace the samples with real data once a device dump exists.

## Using it

- Click/tap the screen; drag (or use the mouse wheel) to scroll lists.
- **NAVI** starts `\SDMMC\GOCE.exe` like the unit does, or brings CE Probe back.
- Side keys and the keyboard send key presses (try **Tests → Hardware keys test**).
- When CE Probe is hidden (screenshots) or closed (**Exit**), a **stand-in car UI** is shown.
  It draws its images from `\ResidentFlash\CarHMI\skin\` in the simulated flash, so a
  **Replace** done in CE Probe changes it. That's how to rehearse the UI-modding workflow:
  1. *Add files to SD card…* → your image lands in `\SDMMC\Import\`.
  2. CE Probe → Files → `SDMMC\Import` → tap the image → **Copy**.
  3. Files → `ResidentFlash\CarHMI\skin\bt` → tap `btn_call.png` → **Replace** → **Close** → **Confirm!**
  4. **Exit**, tap **Bluetooth** in the car UI: your image is there; the original is in `\SDMMC\CEProbe\backup\`.
- The panel under the screen lists what CE Probe wrote to `\SDMMC\CEProbe` (download single
  files or the folder as .zip: reports, logs, screenshots as BMP, gallery.html, exports).

## Limits

- No sound, microphone or video input; KernelIoControl (OEM/CPU info) and power status are absent,
  so those Info lines show "not available".
- Background jobs run in one go: the screen pauses during long jobs instead of showing progress.
- Fonts: the unit draws with its own Tahoma; the browser uses Tahoma if installed (macOS has it),
  otherwise Verdana/DejaVu, which are wider. Button labels may be cut differently than on the unit.
- Timing, memory limits and driver behaviour of the real unit are not simulated. The preview
  shows how the app looks and flows; device behaviour still needs a run on the unit.

## How it is built

```sh
make preview        # dist/preview.html; also part of `make release` (-> release/preview.html)
```

| File | Role |
|---|---|
| `preview/sim.c` | Includes the CE Probe sources; routes each COREDLL import to a JS function; implements `wsprintfW`, the message-loop glue, threads (JS timers), runtime API lookup and a small COM imaging factory |
| `preview/host.js` | The simulated unit: GDI, file system, registry, toolhelp, windows, serial ports, stand-in car UI, sample content |
| `preview/index.html` | Page around it: bezel, hardware keys, SD card panel; the build inlines host.js, the wasm and `GOCE.exe` |
| `tools/build_preview.py` | `clang --target=wasm32` + `wasm-ld`, then writes the single HTML file |

`entry()` runs unchanged: in the preview `GetMessageW` returns 0 at once, so `entry()` sets up
the window and returns; the browser then delivers messages through the exported `sim_msg()`.
The only special case in the app sources is `#define section(x) annotate(x)` in `sim.c`
(wasm has no `.text.entry` section).
