# RAV4 WinCE head unit

My own software for the HIZPO / Saiyeeka 7" Windows CE 6.0 head unit in my Toyota RAV4 (2006–2012).
The car's own software stays in place; my programs start from the SD card through the unit's
"navigation program" setting (the NAVI button runs `\SDMMC\GOCE.exe`).

Goals:

1. **Know the device:** hardware, drivers, inputs and outputs, what is reachable from my own code.
2. **Modify the car UI:** replace its images (e.g. the Bluetooth screen) and move buttons.
3. **Understand the car's main program** well enough to do 2 safely, without flashing firmware.

## Put it on the SD card

Ready-made files are in [`release/`](release/):

| File | What |
|---|---|
| [`GOCE.exe`](release/GOCE.exe) | **Home** (our launcher): copy to the **root** of the SD card, press **NAVI** |
| [`CEProbe.exe`](release/CEProbe.exe) | CE Probe: copy next to `GOCE.exe`; started from Home's Tools page |
| [`CEProbe-instructions.pdf`](release/CEProbe-instructions.pdf) | step-by-step guide (source: [docs/sd-card-guide.md](docs/sd-card-guide.md)) |
| [`CEProbe-sdcard.zip`](release/CEProbe-sdcard.zip) | `GOCE.exe` + `CEProbe.exe` + guide as one download |
| [`home-preview.html`](release/home-preview.html) | **browser preview** of Home on a simulated unit |
| [`preview.html`](release/preview.html) | **browser preview**: CE Probe running on a simulated unit, see [docs/preview.md](docs/preview.md) |
| [`SHA256SUMS`](release/SHA256SUMS) | checksums |

## What's here

| Path | What it is |
|---|---|
| `apps/home/` | **Home**: our start screen (Navigation, Apps, Stopwatch, Timer, CE Probe, themes). Ships as `GOCE.exe`, so NAVI opens it. |
| `apps/ceprobe/` | **CE Probe**: touch app for exploring the unit (system report, I/O detection, tests, file browser with preview/copy/replace, UI image crawler, RE tools, event log). Ships as `CEProbe.exe`. |
| `apps/hello/` | Minimal template app (the first program that ran on the unit). Copy it to start a new app. |
| `tools/build.py` | Builds Windows CE ARM `.exe` files with plain clang + lld, with no CE SDK or Visual Studio. |
| `preview/` | Browser preview: CE Probe compiled to WebAssembly + a simulated head unit (`make preview`). |
| `tests/host/` | Tests that run the device code on the Mac/Linux with stand-ins for the Windows CE functions. |
| `docs/` | Knowledge base, see [docs/README.md](docs/README.md): device reference, SD-card guide, CE Probe manual, RE plan, toolchain. |
| `release/` | Built files for the SD card + instructions PDF (`make release`). |

## Build

```sh
# macOS
brew install llvm lld
pip3 install pyelftools pefile pillow
make CLANG=$(brew --prefix llvm)/bin/clang LLD=$(brew --prefix lld)/bin/ld.lld
make test CLANG=$(brew --prefix llvm)/bin/clang LLD=$(brew --prefix lld)/bin/ld.lld
```

On Linux with `clang` and `lld` installed, `make` and `make test` work as is.
Output: `dist/GOCE.exe` (Home), `dist/CEProbe.exe` (CE Probe) and `dist/Hello.exe`.
`make release` refreshes `release/` (also needs `pip3 install markdown` and Chrome/Chromium).

## Run on the head unit

1. Copy `dist/GOCE.exe` and `dist/CEProbe.exe` to the root of the SD card.
2. Insert the card and press **NAVI**: the unit starts `\SDMMC\GOCE.exe` (Home); Menu → Tools → CE Probe starts CE Probe.
3. CE Probe writes everything to `\SDMMC\CEProbe\` (report, log, exports, screenshots).
   Bring that folder back to the Mac for analysis; keep dumps in `device-dumps/` (git-ignored).

See [docs/ceprobe.md](docs/ceprobe.md) for what each page does,
[docs/device.md](docs/device.md) for what we know about the unit and
[docs/reverse-engineering.md](docs/reverse-engineering.md) for the plan.

## Status

- `hello` runs on the unit (confirmed: CE 6.0, 800×480, ~140 MB RAM).
- CE Probe v1.0 builds and passes host tests; every page also runs in the browser preview.
  **First run on the unit pending**.
