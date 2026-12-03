# RAV4 head unit — device reference

Target device for the custom WinCE project. Everything here is from the unit's
own About screen and from running a custom app (`GOCE.exe`) off the SD card.

Legend: **[confirmed]** seen on-device · **[likely]** standard for this platform, verify on-device · **[unknown]** not yet determined

---

## 1. Identity

- **Form factor:** 7" double-DIN, Toyota RAV4 2006–2012 (XA30, 3rd gen) [confirmed]
- **Platform:** generic Chinese **MTK-based** WinCE head unit — *not* Roadrover/SiRF Prima [confirmed]
- **Sold as:** HIZPO / Saiyeeka (also NVGOTEV, Amaseaudio — same body) [confirmed]
- **Possible HIZPO part no.:** SK21018 / "21018" [unknown — unconfirmed]

## 2. Version strings (verbatim from Setup/About)

| Field   | Value                                   | Decoded                               |
|---------|-----------------------------------------|---------------------------------------|
| HMI     | `ZYC010.1.1  18.10.16.13.36`            | UI shell, build 2018-10-16 13:36      |
| MCU     | `YC801.151211(86)`                      | MCU fw, build 2015-12-11, rev 86      |
| MEDIA   | `MMP.2015.9.16.14.2`                    | media player core, 2015-09-16         |
| NKV     | `A10.2.0  2017.08.15.10.22`             | kernel/NK image, 2017-08-15 10:22     |
| BTV     | `BT201806051301 (CE:39:F2:09:E0:6C)`    | BT fw 2018-06-05; **BT MAC** CE:39:F2:09:E0:6C |
| DVDROM  | `13.42.1.FLASH.860C.c.0`                | DVD drive firmware                    |

The `ZYC` / `YC` prefixes are the manufacturer's codes; use them when asking a
seller for firmware or the Factory-settings password.

## 3. Runtime environment (from GOCE.exe)

- **OS:** Windows CE 6.0 (build 0) [confirmed]
- **Screen:** 800 × 480 px [confirmed]
- **RAM:** 143,120 KB total (~140 MB); ~92,076 KB free at app start [confirmed]
- **CPU:** ARM (MTK SoC) — exact model [unknown]; query `SYSTEM_INFO` at runtime
- **App launched as:** `\SDMMC\GOCE.exe`, started with empty command line `""` [confirmed]

## 4. How custom code gets launched

The unit has **no standard shell** — `explorer.exe` and the CE desktop are
stripped from the ROM. The car's HMI app *is* the shell. [confirmed]

Entry point for your code: the **navigation path**. The HMI launches whatever
exe the nav/GPS path points at when **NAVI** is pressed. Point it at your exe on
the SD card. [confirmed — this is how GOCE.exe runs]

Consequences for your code:
- **No PATH search, no current directory.** `CreateProcess` needs a *full* path,
  e.g. `L"\\SDMMC\\TotalCmd\\cecmd.exe"`. A bare name fails with
  `ERROR_FILE_NOT_FOUND (2)`.
- **Don't exit on a failed launch** — when your process exits, the firmware
  watchdog relaunches the native UI ("returns to OS").
- Launching `explorer.exe` fails for the same reason (not in ROM). Enumerate the
  filesystem yourself instead (`FindFirstFile(L"\\*")` → recurse).

## 5. Filesystem map

| Path                    | What                                  | Status   |
|-------------------------|---------------------------------------|----------|
| `\SDMMC`                | the GPS/nav SD card (your code + logs)| [confirmed] |
| `\Windows`              | ROM system dir (read-only)            | [likely] |
| `\ResidentFlash`        | internal flash — HMI app + its images | [likely] |
| `\ResidentFlash2`       | second internal partition             | [likely] |
| `\NandFlash`            | internal storage                      | [likely] |
| `\StaticStore`          | persistent store                      | [likely] |
| `\Storage Card`         | secondary SD slot (if present)        | [likely] |
| `\USBDisk`              | USB stick                             | [likely] |

**To confirm which exist:** have GOCE.exe `FindFirstFile(L"\\*")` and write the
root listing (then a recursive tree) to `\SDMMC\tree.txt`. The Bluetooth-screen
images live in one of the internal dirs above as `.bmp`/`.png` files, likely in
a sub-folder named like `skin / res / image / bt / phone / ui`.

## 6. Access / passwords

- **Factory Settings PIN:** [unknown] — none of the generic codes worked
  (3368, 8888, 1234, 0000, 1617, 8288, 888888, …). Set per-batch in the MCU.
- **Boot-logo password:** `9981` [likely — from a same-interface manual]
- Factory Settings controls CAN-bus / amp / boot-logo-from-preset only; it does
  **not** touch the BT screen graphics (those are files — see §5).

## 7. Known-safe vs risky

- **Safe:** reading files, `CopyFile` out to `\SDMMC`, running your own exe, dumping listings.
- **Risky:** writing to `\ResidentFlash` / `\NandFlash` / `\StaticStore`; flashing OS/MCU.
  Back up (copy the whole internal dir to SD) before writing anything internal.

## 8. Constants for your code (adapt to your language)

```
SCREEN_W        = 800
SCREEN_H        = 480
SD_ROOT         = "\\SDMMC"
SELF_PATH       = "\\SDMMC\\GOCE.exe"
LOG_PATH        = "\\SDMMC\\device_info.txt"
TREE_PATH       = "\\SDMMC\\tree.txt"
BT_MAC          = "CE:39:F2:09:E0:6C"
FW_HMI          = "ZYC010.1.1 / 2018-10-16"
FW_MCU          = "YC801.151211(86) / 2015-12-11"
FW_NK           = "A10.2.0 / 2017-08-15"
```
