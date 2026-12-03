# The head unit: device reference

Single source of truth for what we know about the unit. Update it after every device run.

Legend: **[confirmed]** seen on the device · **[likely]** standard for this platform, verify ·
**[unknown]** not yet determined

## 1. Identity

| | |
|---|---|
| Car | Toyota RAV4 2006–2012 (XA30, 3rd gen), 7" double-DIN [confirmed] |
| Sold as | HIZPO / Saiyeeka (also NVGOTEV, Amaseaudio: same body) [confirmed] |
| Platform | generic Chinese **MTK-based** WinCE unit, *not* Roadrover / SiRF Prima [confirmed] |
| Part no. | possibly HIZPO SK21018 / "21018" [unknown] |
| CPU | ARM11 per the seller's specs; exact MTK SoC [unknown] (CE Probe → Info) |
| Look | GUI is very close to the VMS Touring X series |

## 2. Version strings (verbatim from Setup → About) [confirmed]

| Field | Value | Decoded |
|---|---|---|
| HMI | `ZYC010.1.1  18.10.16.13.36` | UI shell, build 2018-10-16 13:36 |
| MCU | `YC801.151211(86)` | MCU firmware, 2015-12-11, rev 86 |
| MEDIA | `MMP.2015.9.16.14.2` | media player core, 2015-09-16 |
| NKV | `A10.2.0  2017.08.15.10.22` | kernel / NK image, 2017-08-15 |
| BTV | `BT201806051301 (CE:39:F2:09:E0:6C)` | BT firmware 2018-06-05; BT MAC `CE:39:F2:09:E0:6C` |
| DVDROM | `13.42.1.FLASH.860C.c.0` | DVD drive firmware |

`ZYC` / `YC` are the manufacturer's codes: quote them when asking a seller for firmware or the
Factory-settings password.

## 3. Runtime environment

- **OS:** Windows CE 6.0, `GetVersionEx` reports build 0 [confirmed]
- **Screen:** 800 × 480, touch [confirmed]
- **RAM:** 143,120 KB total; ~92,000 KB free with the car app running [confirmed]
- **Launch:** `\SDMMC\GOCE.exe` with an empty command line [confirmed]

## 4. Starting our own programs

- There is **no standard shell**: the car's HMI app *is* the shell [confirmed].
- The unit's settings have a **navigation program path** pointing to `\SDMMC\GOCE.exe`;
  pressing **NAVI** starts it [confirmed]. That is the only entry point we use.
- Our window must be **`WS_EX_TOPMOST`**: the car UI is a full-screen window that otherwise
  stays on top [confirmed].
- **No PATH search, no current directory.** `CreateProcess` needs a full path such as
  `L"\\SDMMC\\TotalCmd\\cecmd.exe"`; a bare name fails with `ERROR_FILE_NOT_FOUND (2)`.
- When our process exits, the firmware returns to the car UI. Don't exit just because a
  launch failed.
- **`explorer.exe`: conflicting notes.** One observation: starting `\Windows\explorer.exe`
  opens the shell *behind* the car UI (unusable). Another: it is not in ROM and fails.
  Either way it is useless; CE Probe has its own file browser. Verify which is true with
  CE Probe → Files → `\Windows`.

## 5. Filesystem map

| Path | What | Status |
|---|---|---|
| `\SDMMC` | the GPS/nav SD card: our code + output | [confirmed] |
| `\Windows` | ROM system dir (read-only) | [likely] |
| `\ResidentFlash` | internal flash: HMI app + its images | [likely] |
| `\ResidentFlash2` | second internal partition | [likely] |
| `\NandFlash` | internal storage | [likely] |
| `\StaticStore` | persistent store | [likely] |
| `\Storage Card` | secondary SD slot (if present) | [likely] |
| `\USBDisk` | USB stick | [likely] |

CE Probe's system report lists the real volumes; the Bluetooth-screen images are expected in
one of the internal dirs, in a sub-folder like `skin / res / image / bt / phone / ui`.

## 6. Access and passwords

- **Factory Settings PIN:** [unknown]. Generic codes failed (3368, 8888, 1234, 0000, 1617,
  8288, 888888, …); set per batch in the MCU.
- **Boot-logo password:** `9981` [likely, from a manual for the same interface]
- Factory Settings controls CAN bus / amp / boot logo only; it does **not** touch the BT
  screen graphics (those are files, see §5).

## 7. Firmware

- Not a Roadrover unit, so Roadrover / EN-PRIMA firmware does **not** apply.
- out-club.ru has an `update.exe` for this family (download was blocked for a new account).
- **We don't flash firmware**: all changes are made from the SD card with our own apps.

## 8. Safe vs risky

- **Safe:** reading files, copying out to `\SDMMC`, running our own exe, dumping listings.
- **Risky:** writing to `\ResidentFlash`, `\NandFlash`, `\StaticStore`; flashing OS/MCU.
  Back up (copy the whole internal dir to SD) before writing anything internal.

## 9. Constants for code

```
SCREEN_W  = 800            SCREEN_H = 480
SD_ROOT   = "\\SDMMC"      SELF_PATH = "\\SDMMC\\GOCE.exe"
OUT_DIR   = "\\SDMMC\\CEProbe"
BT_MAC    = "CE:39:F2:09:E0:6C"
FW_HMI    = "ZYC010.1.1 / 2018-10-16"
FW_MCU    = "YC801.151211(86) / 2015-12-11"
FW_NK     = "A10.2.0 / 2017-08-15"
```

## 10. Still unknown (CE Probe's first run should answer these)

- [ ] OEM / platform strings, CPU name and clock
- [ ] Which internal volumes exist (§5) and their free space
- [ ] Is `explorer.exe` in ROM? (§4)
- [ ] Name and location of the car's main program and its DLLs
- [ ] Where the UI images live: loose files (BMP/PNG) or inside the program as resources/packs
- [ ] How button positions are defined: dialog resources, config files (ini/xml), or hard-coded
- [ ] Which COM port talks to the MCU (YC801) and which to GPS; baud rates
- [ ] Video input (reversing camera / AV-in) driver names
- [ ] Do steering-wheel / panel keys reach normal Windows key messages, or only the car app?
- [ ] Bluetooth stack (the BT screen is a modding target)

## History

- `hello` (shipped as `GOCE.exe`) ran on the unit: confirmed CE 6.0, 800×480, ~140 MB RAM.
- CE Probe v1.0: built and host-tested; first device run pending.
