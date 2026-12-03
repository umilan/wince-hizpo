# RAV4 WinCE head unit

My own software for the HIZPO / Saiyeeka 7" Windows CE 6.0 head unit in my Toyota RAV4 (2006–2012).
The car's own software stays in place; my programs start from the SD card through the unit's
"navigation program" setting (the NAVI button runs `\SDMMC\GOCE.exe`).

Goals:

1. **Know the device:** hardware, drivers, inputs and outputs, what is reachable from my own code.
2. **Modify the car UI:** replace its images (e.g. the Bluetooth screen) and move buttons.
3. **Understand the car's main program** well enough to do 2 safely, without flashing firmware.

## What's here

| Path | What it is |
|---|---|
| `apps/ceprobe/` | **CE Probe**: touch app for exploring the unit (system report, I/O detection, tests, file browser with preview/copy/replace, UI image crawler, RE tools, event log). Ships as `GOCE.exe`. |
| `apps/hello/` | Minimal template app (the first program that ran on the unit). Copy it to start a new app. |
| `tools/build.py` | Builds Windows CE ARM `.exe` files with plain clang + lld, with no CE SDK or Visual Studio. |
| `tests/host/` | Tests that run the device code on the Mac/Linux with stand-ins for the Windows CE functions. |
| `docs/` | Device notes, toolchain details, reverse-engineering plan, CE Probe manual. |

## Build

```sh
# macOS
brew install llvm lld
pip3 install pyelftools pefile pillow
make CLANG=$(brew --prefix llvm)/bin/clang LLD=$(brew --prefix lld)/bin/ld.lld
make test CLANG=$(brew --prefix llvm)/bin/clang LLD=$(brew --prefix lld)/bin/ld.lld
```

On Linux with `clang` and `lld` installed, `make` and `make test` work as is.
Output: `dist/GOCE.exe` (CE Probe) and `dist/Hello.exe`.

## Run on the head unit

1. Copy `dist/GOCE.exe` to the root of the SD card.
2. Insert the card and press **NAVI**: the unit starts `\SDMMC\GOCE.exe`.
3. CE Probe writes everything to `\SDMMC\CEProbe\` (report, log, exports, screenshots).
   Bring that folder back to the Mac for analysis; keep dumps in `device-dumps/` (git-ignored).

See [docs/ceprobe.md](docs/ceprobe.md) for what each page does,
[docs/device.md](docs/device.md) and [docs/device-reference.md](docs/device-reference.md) for what we know about the unit and
[docs/reverse-engineering.md](docs/reverse-engineering.md) for the plan.

## Status

- `hello` runs on the unit (confirmed: CE 6.0, 800×480, ~140 MB RAM).
- CE Probe v1.0 builds and passes host tests; **first run on the unit pending**.
