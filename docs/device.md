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
| SoC | **MediaTek MT3360**, ARM1176JZF-S @ 756 MHz, 1 core [confirmed] |
| OEM string | `MT3360_CE60_W1350_74444`, platform `MT33XX` [confirmed] |
| GPU | Mali (`MaliDrv.dll`; `libEGL`, `libGLESv2`, `libOpenVG`, `ddraw` present) [confirmed] |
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
- **Screen:** 800 × 480, touch [confirmed]. **Taps along the top edge (the top 70 px) don't reach
  our window** [confirmed: Exit in the touch test could not be tapped; second run: the highest touch the
  touch test saw was y = 70, after many tries along the top]. Keep every button below y = 72.
  Cause [likely, owner's touch-test photo Dec 13]: the panel's mapping squeezes y: physical 0..480 is reported as
  ~68..469 (top taps +38..43 px low, middle +26, bottom −13; x within ±10). Home v0.37 has a touch calibration that
  corrects taps in Home only.
  **The car's own calibration fixes it, until ignition off** [confirmed by the owner, Dec 23]: Setup > Common >
  Calibration (the OS 5-point tool: centre, then the four corners) makes the top row reachable everywhere; after
  ignition off the old mapping is back. Likely: the tool writes `HKLM\HARDWARE\DEVICEMAP\TOUCH` `CalibrationData` in
  RAM and nothing flushes the registry hive (`\Registry\`) [unknown]. Home v0.60 logs that value at start and when it
  changes (read only) and switches its own correction off while a different system calibration is active.
  **Values, Dec 23 car run (v0.61)** [confirmed]: at start `CalibrationData` = `512,300 102,60 102,540 922,540 922,60`
  (centre, then the four corner points; evenly spaced, so a built-in default, not a measured one). After the car's
  Calibration: `513,311 107,89 104,546 927,540 918,91` (the top points moved from 60 to ~90: the y squeeze). Touch test
  then saw taps at y 48..52 (before: never under 70). After an ignition off / on (13:17) the default was back. Next
  step (owner's OK first): flush the registry after calibrating (`RegFlushKey(HKEY_LOCAL_MACHINE)`), so the hive in
  `\Registry\` keeps the measured value; if the driver reloads a default at boot (`\Windows\i2c_touch.cfg`?), Home
  can instead write the measured value back at each start. Home v0.62 has the flush (Touch test > Keep calibration) [not run on the unit yet].
- **RAM:** 143,120 KB total (139 MB); ~92–96 MB free with the car app running [confirmed]
- **Display:** 16 bits per pixel, 96 DPI [confirmed]
- **System language:** 0x0804 (Chinese, simplified); fonts `tahoma.ttf`, `msyh.ttf` only [confirmed].
  Tahoma here has **no arrow glyphs** (U+25B2/25BC drew as boxes): draw symbols as shapes.
- **Clock:** starts at **2013-08-08 00:00** after power-on (no battery-backed RTC); it later
  jumps to the real time (GPS or MCU sets it) [confirmed]. Don't trust file dates from the first minutes.
- **Libraries in `\Windows`:** ole32, oleaut32, imaging (PNG/JPG decoding works), aygshell, toolhelp,
  commctrl, ws2, winsock, wininet, ddraw, libEGL, libGLESv2, libOpenVG, quartz (DirectShow),
  wmvdmod, btdrt, shdocvw, msxml3 [confirmed]
- **Missing APIs:** `waveOutGetDevCapsW`, `waveInGetDevCapsW` (audio still works) [confirmed]
- **Launch:** `\SDMMC\GOCE.exe` with an empty command line [confirmed]

## 4. Starting our own programs

- There is **no standard shell**: the car's HMI app *is* the shell [confirmed].
- The unit's settings have a **navigation program path** pointing to `\SDMMC\GOCE.exe`;
  pressing **NAVI** starts it [confirmed]. That is the only entry point we use.
- Our window must be **`WS_EX_TOPMOST`**: the car UI is a full-screen window that otherwise
  stays on top [confirmed].
  Third-party programs (Total Commander, XnView, ITaskMgr) open ordinary windows and stay hidden under it: started
  from Home they showed nothing, only the car's black navi screen (Dec 17) [confirmed]. Home v0.46 raises their window.
  Something sent Home a WM_CLOSE after a Task manager / XnView start (Home quit, Dec 17) [likely]; v0.46 ignores it.
  Listing windows [confirmed, Dec 20 car log]: `GetWindow(GetDesktopWindow(), GW_CHILD)` + `GW_HWNDNEXT` shows only 1 of
  21 top-level windows (explorer's SysListView32); `EnumWindows` (COREDLL) shows all, e.g. Total Commander's `CECMD`
  (visible, owned by the pid CreateProcess returned), `MtkGps` (the car, not WS_EX_TOPMOST), `CarHomeWnd`, `MediaClass`,
  `FastcamerUI`, `HHTaskBar`, `DesktopExplorerWindow`. Use EnumWindows (Home: `win_all` in touch.c).
  Starting a program [confirmed, Dec 21 car run]: if Home hides before the program's window exists, the car takes the
  screen back (its main menu over everything) and the program shows only after NAVI; Home v0.53 waits for the window.
  `CarHomeWnd` is Home's own window class (a second copy started by NAVI shows up as another CarHomeWnd process).
- **No PATH search, no current directory.** `CreateProcess` needs a full path such as
  `L"\\SDMMC\\TotalCmd\\cecmd.exe"`; a bare name fails with `ERROR_FILE_NOT_FOUND (2)`.
- When our process exits, the firmware returns to the car UI. Don't exit just because a
  launch failed.
- **`explorer.exe`: conflicting notes.** One observation: starting `\Windows\explorer.exe`
  opens the shell *behind* the car UI (unusable). Another: it is not in ROM and fails.
  Either way it is useless; CE Probe has its own file browser. Verify which is true with
  CE Probe → Files → `\Windows`. Later CE Probe run: explorer.exe runs (§10). Home v0.31 (Menu → Windows) tries to
  bring its window to the front while NAVI has the car's layer off, and to open a folder window (`fexplore.exe`, else
  `explorer.exe \`); log.txt lists every explorer window (class, title, rect) [unknown: first unit run pending].

## 5. Filesystem map [confirmed, first CE Probe run]

| Path | Size | What |
|---|---|---|
| `\` (object store) | 9 MB | RAM root: `\Windows`, `\My Documents`, `\Program Files`, `\mtkfactory.cfg` |
| `\Windows` | ROM | system **and the car programs** (`MTK_v1.exe`, `fastcameraui.exe`, `MMP.EXE`, `BtServer.exe`) |
| `\APP Disk` | 122 MB, 2 MB used | internal flash: `carbit\collect.dat`, `Media\lastMem_dvp.txt` (media last position) |
| `\BT Disk` | 7 MB, 4 MB used | internal flash: `BT_init\` (BlueTooth.ini, APN.ini, BTLinkInfo.ini), `gps\mtkgps.dat` |
| `\SDMMC` | 1.9 GB | the GPS/nav SD card: our code + output |

There is **no** `\ResidentFlash` / `\NandFlash` / `\StaticStore` on this unit. Only 8 loose
images exist outside the SD card (all stock CE ones in `\Windows`), so the **car UI graphics are
not loose BMP/PNG files**: they are inside the ROM programs (resources) or in packed files.
Next step: the file list from the Full RE pack (`files_<date>.txt`) and the exported `MTK_v1.exe`.

## 6. Access and passwords

- **Factory Settings PIN: `5839`** [confirmed by the owner, Dec 2026] (Setup → About → Factory Settings). Generic
  codes failed earlier (3368, 8888, 1234, 0000, 1617, 8288, 888888, …).
- **Factory Set menu** [confirmed, owner's photo Dec 2026]: language buttons 简 / 繁 / EN, **Import**, **Save**, back;
  items Radio, Language, Vol gain, Time zone, Others (left), Can type, **Main icon**, ATV, Display, MP (right).
  Not changed yet. Import is probably the `factoryset.bin` import from SD / USB (§5); what Save writes is unknown
  (don't press either without a backup plan).
- **Factory Set contents** [owner's photos, Dec 2026; read from small photos, some words uncertain (?)]:
  - *Radio*: radio IC, RDS, radio area, bands, FM / AM sensitivity, car load.
  - *ATV*: TV mode (TV_PAL_I selected; PAL_BG, PAL_N, SECAM_BG, PAL_DK, PAL_M, SECAM_DK, NTSC_M).
  - *Main icon*: a grid that picks which icons the car's main menu shows: Navi, Radio, Disc, USB, SD, USB2,
    Mobile C(onnect), Explorer, AV IN, Setup, DAB, TPMS, VMCD, F-CAM, Service, Car Info, Car Radio, AUX, **DTV**,
    CarPlayer, TV, DVR, iPod, APPS, … plus a side list (Clock, Calendar, Game, Photo, Light, Chess, …).
  - *Can type*: CANBUS number with a list of car makes (00 none, 01 Volkswagen, …, 06 Camry 2012, …).
  - *Others* (6 pages): CW fixed type 0, frame setting 4, external UART 5, BL color 2, DVR / DTV / MCU type 0;
    default wallpaper 1, reverse camera On, Auto NAVI Off, park mode Off, **Logo option Disable**, SWC option
    Enable, boot warning Enable, last memory Remember; USB1 / USB2 speed USB 2.0, USB navi Off, DVD swap Normal,
    **Debug output On**, GPS COM2, **Wallpaper option Disable**; touch option Enable, FM sort Freq, USB NAVI swap,
    video out PAL, left driver, TouchXY 0, 24 hours, beep Off; SD/MCU swap Normal, door / hood / trunk display,
    CTP type 0, door swaps none; SW swap none, track type, camera line 2.
  - *Display*: "Tune for user" Disable; brightness / contrast / hue / saturation per source (ARM, camera, DVD, USB,
    AUX; TV, FCAM).
  - *MP*: a single button picture (gear → file); probably copies the settings to a file. Not pressed.
  - Likely meaning: the user Setup has no wallpaper or logo item because **Wallpaper option** and **Logo option**
    are disabled here; **Main icon** decides the car home screen icons (DTV can be removed there).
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

- [x] OEM / platform strings, CPU name and clock (§1)
- [x] Which internal volumes exist and their free space (§5)
- [x] `explorer.exe` runs (pid seen, owns a full-screen `SysListView32` behind the car UI) [confirmed]
- [x] Car programs (§11): `MTK_v1.exe` (main HMI), `fastcameraui.exe`, `MMP.EXE`, `BtServer.exe`, all in ROM
- [ ] Their DLLs: toolhelp's module list came back empty on the unit; read the import tables of the exported exe instead
- [x] ROM programs **can be copied as files**: `MTK_v1.exe` (3,801,600 bytes, dated 2017-07-11), `MMP.exe` (512,000),
  `BtServer.exe` (131,072), `fastcameraui.exe` (18,432) all copied [confirmed, second run]. Many other `\Windows`
  modules fail with error 5 (execute-in-place) or 2.
- [x] UI images: **`\Windows\TgaOsd.bin`** (31 MB, 5104 images: every button, icon, background and
  animation frame of the car UI) [confirmed, decoded]. Boot logos: **`\Windows\MtkStore.bin`** (120 logos
  800×480 + 119 previews 188×188). Both decode with `tools/osdpack.py`; formats in §12.
  The car programs themselves have no resources.
- [ ] How button positions are defined: dialog resources, config files (ini/xml), or hard-coded
- [~] Serial ports (§11): GPS on COM1/COM2; MCU is one of the busy ports COM3/4/5/9
- [x] Video input drivers: `TVD1:` (`tvd_drv.dll`), `FSC1:` (`fastcamera.dll`) answer [confirmed]
- [~] Do steering-wheel / panel keys reach normal Windows key messages? The keys test logged **no key at all** [second run]:
  they seem to go only to the car app (via `adckey.dll`/`knob.dll` or the MCU). Retry the keys test once to be sure.
- [x] Bluetooth: `BlueCastle.dll` stack (`BCT1:`), `btd.dll`, A2DP + AVRCP, `BtServer.exe` [confirmed]
- [~] Can the car UI be captured? No: all 12 GDI screenshots of the second run are **completely black**. `MTK_v1.exe`
  draws on its own OSD layer (`OSD_*`, `MapViewOfOsdFile` in its strings), which GDI doesn't see. Use phone photos.

## 11. Car programs, drivers and ports [confirmed, first CE Probe run]

**Startup (`HKLM\Init`):** `device.dll` (20) → `gwes.dll` (30) → `fastcameraui.exe` (40) →
`servicesStart.exe` (60) → `mtkdaemon.exe` (90) → `MTK_v1.exe` (95).

| Process | Role |
|---|---|
| `MTK_v1.exe` | the car HMI (main UI, 12 threads); owns the **`MtkGps`** window = the navi screen that hosts `GOCE.exe` |
| `fastcameraui.exe` | reversing-camera UI, started before the HMI for a fast camera picture |
| `MMP.EXE` | media player core ("MEDIA MMP.2015.9.16" in About) |
| `BtServer.exe` | Bluetooth / phone service |

**Navi screen behaviour:** when `GOCE.exe` hides, the black `MtkGps` navi screen comes to the front and
the HMI **re-launches / re-shows the navi program within ~2 s**. CE Probe ≥ this version ignores that while
taking screenshots; press the car's MENU key after it hides to reach the car screens.

| Ports | Driver | Seen |
|---|---|---|
| COM1 | `virtual_serial1.dll` | free; **GPS NMEA at 4800 baud** (copy of COM2) |
| COM2 | `gpscomm.dll` (GPS1: `gps.dll`, MT3336 GPS, driver 20140115) | free; **GPS NMEA at 4800 baud** |
| COM3, COM4, COM5, COM9 | `uart1.dll` | busy (car app): the MCU link is one of these |
| COM6, COM7 | `uart1.dll` | free, 9600, silent |
| COM8 | — | free, 115200, silent |

**Video:** `TVD1:` (`tvd_drv.dll`, TV decoder = AV-in / camera) and `FSC1:` (`fastcamera.dll`) answer;
`CAM1:`/`VIN1:` etc. don't exist (error 55). `quartz.dll` (DirectShow) is present.
**Other notable drivers:** `adckey.dll` (keys, AKB1:), `knob.dll` (KOB1:), `MTKMiscDrv.dll`,
`mtk_ImgDec_drv.dll` (hardware GIF/PNG/JPG decode), `vdec.dll`, `demuxer.dll`, `dvpagent_drv.dll` (DVP1:).
**Files on the internal disks** [confirmed, second run]:
`\APP Disk\BackPic\TgaJpg.bin` (1,920,032 bytes, locked while the car app runs: probably the boot/background
picture), `\APP Disk\APP Data\*.bin` (settings, tuner, volume, navi path), `\BT Disk\Phone.bin` (2.4 MB,
a GBK-text phone-number → city table, no images), `\BT Disk\gps\` (GPS almanac), `\BT Disk\BthData\` (paired
phones, phone book: personal data), `\Windows\MTKProtocol.ini` (Bluetooth phone compatibility table, not the MCU
protocol), `\Windows\BlueTooth.ini` (BT name `CAR_KIT`, PIN 0000), `\Windows\i2c_touch.cfg`, `\Windows\version.txt`
(= NKV string). Registry hive files in `\Registry\` are locked (use CE Probe's registry dump).
**Audio:** 1 output, 1 input; speaker tone and microphone recording work (peak ~9–11k of 32767).

## 12. UI image packs [confirmed, second run]

`MTK_v1.exe` builds the path `\Windows\` + `TgaOsd.bin` and memory-maps the file
(`CreateTgaOsdFile`, `CreateTgaOsdMapping`, `MapViewOfOsdFile`); the boot logos come from
`/Windows/mtkstore.bin`. Both are in ROM. `tools/osdpack.py <file> <outdir>` turns either into PNGs + `index.html`.

| File | Layout |
|---|---|
| `TgaOsd.bin` (31,120,225 bytes) | header `u32 0, u32 -1, u32 count (5104), u32 ~count`; then 16-byte entries `u16 w, u16 ~w, u16 h, u16 ~h, u32 offset, u32 size \| type<<24`; each image is a zlib stream. Type `0xB4` (4168 images) and `0x30` (32, full-screen backgrounds): w×h pixels B,G,R,A. Type `0xB8` (904, sparse, e.g. 334×334 knob animations): per row `u16 x0, u16 x1` then (x1−x0) pixels A,R,G,B; empty rows are `x0 = x1 = w` |
| `MtkStore.bin` (7,340,032 bytes) | `"LOGO"`, u32, u32 first offset (0x788), then u32 chunk offsets (each written twice); every chunk is zlib of RGB565 pixels: 768,000 bytes = 800×480 logo, 70,688 bytes = 188×188 preview |
| `\APP Disk\BackPic\TgaJpg.bin` | the user's own background picture (`CreateTgaJpgFile`, `Scr_DrawBmp_pTgaJpg…_USE_Default`); on the writable APP Disk |

Other files `MTK_v1.exe` reads: `\SDMMC\factoryset.bin` (also `HCD0/HCD1 USB Hard Disk\factoryset.bin`; factory
settings import), `CarBelongData.bin`, `ResidentFlash\Fiesta.bin` / `Prado.bin` (car profiles; no ResidentFlash on
this unit), and the `\APP Disk\APP Data\*.bin` settings. `\Windows\easyconnected.zip` holds the phone-mirroring app
with its own PNG skins (`skin.zip`, `skin480.zip`).

**Music screen picture (Dec 2026, from `MTK_v1.exe` code)** [likely: not yet run on the unit]. Image ids in the
code count from 1: **program id = TgaOsd.bin image number + 1** (osdpack names images from 0). The screen with the
big red guitar (image #2890, 520×239) is built at VA 0x38200–0x38488:

| Element | Function | x, y | w × h | Images (normal / pressed) |
|---|---|---|---|---|
| picture | `0xddef8` (picture element) | 190, 88 | 520 × 239 | #2890 (id 2891) |
| previous | `0xddd64` (button) | 204, 376 | 160 × 69 | #2886 / #2885 |
| play / pause | `0xddd64` | 386, 376 | 160 × 69 | #2882 / #2881 |
| next | `0xddd64` | 567, 376 | 160 × 69 | #2884 / #2883 |
| (empty picture) | `0xddef8` | 787, 180 | 12 × 300 | id 0 |

The car app finds `TgaOsd.bin` and `CarBelongData.bin` **in its own folder** (`GetModuleFileNameW` (ordinal 537), cut
after the last `\`, + name; `\Windows\` only if that fails) and starts `MMP.EXE` / `BtServer.exe` from there too.
So a copy run from the SD card uses the image pack next to it: a custom picture needs only an edited pack copy, no
exe patch. CE Probe's Guide step "Start the new BT page" stops the ROM car app and runs a patched copy
from `\SDMMC\CEProbe\mod` until the next power-off (exes are not copied, so the running MMP / BtServer stay).

Ids are built in code (`mov r5, #2816` + `orr r3, r5, #75`), so a search for the number finds nothing. The
image draw routine (`0xdcbb4`, id in r0) returns at once for id 0. `tools/mtkpatch.py --music-art blank|N`
changes only the instruction at file offset 0x27664 in a **copy** of `MTK_v1.exe`. The copy still has to be started
instead of the ROM car app, which changes how the unit boots: not done.

**Bluetooth pages** [likely, from code; Dec 2026]. The BT screen has five tabs down the left: pairing, keypad, contacts,
call log, music = pages 0–4; page 5 is the call screen. `0x351dc(page)` switches pages (forces 0 if the phone check
`0x1283c` fails) and stores the page at `0x5b0450+4`. Opening BT from the menu (`0x393d0` → `0x3936c(mode)`) picks:
BT state byte (`0x32d508+0xb5a99`) below 7 → 0 pairing; mode 1 (opened as music source) → 4; state 7 (connected,
idle) → **0 pairing**, via `bls` at VA 0x39398 (file 0x28798); above 7 → 5. Re-pointing that branch two instructions
back (`0700009a` → `0500009a`) lands on `mov r0, #4`: a connected phone opens on music (`tools/mtkpatch.py --bt-start music`). Pairing page elements (group 0x371d0):
phone picture #2833 at 253,91; connect #2835/#2834 at 449,321 and disconnect #2837/#2836 at 601,321 (144×72);
info box (Dev / PIN) 273×172 at 456,126. Objects: connect 0x5afc30 (tap → `0x1280c`), disconnect 0x5afb88 (tap →
`0x12824`; neither handler checks the page), phone 0x5afde8, info 0x5afcd8, 0x5afd60. Page 0 shows them by `strb 1` to
byte 0 of each (VA 0x35434); page 4 shows 0x5a77e8 and the music buttons (VA 0x352d0); the switcher first clears
every object listed at 0x2c6190.

**Working files (owner's Mac, not in git):** the unit's export is in Dropbox `CODE/WinCE rav4/CEProbe/export/Windows/`
(`MTK_v1.exe`, `TgaOsd.bin`, extracted pictures in `TgaOsd_extract/ui_images/`); RE scratch in `/tmp/vin` (`mtk.asm`
full disassembly, `sheet.py` contact sheets; temporary). The car SD card mounts as `/Volumes/2GB`. Bluetooth memory
snapshots hold phone numbers: analyse them on the Mac only, print offsets, not contents.

**One BT page mod** (`tools/btmod.py`, applied by the Guide's mod copy; copy CRC 0xC44781E0) [built and every original
word checked against the owner's exe on the computer, not yet run on the unit]. The owner's Frame 23 / 24 design.
78 words + .text VirtualSize (file 0x1f8) 0x1a091c → 0x1a098c:
- A routine in the free bytes after .text (VA 0x1b1920, 19 words + 6 literals + "%s") runs after every page switch
  (the `bl 0x39f50` at VA 0x35480 now calls it; it ends in `b 0x39f50`): connect / disconnect visible on page 4 only;
  the info box (header) and the phone picture (pill) on pages 0 and 4; the car's status title object 0x5afe70
  ("⇄ Not connected") on the others.
- Opens on page 4 (VA 0x393bc `mov r0, #4`); no-phone no longer forces page 0 (VA 0x35200 `moveq r4, r4`); no guitar.
- Pill: the phone picture 0x5afde8 (created by `0xddef8` at VA 0x37410–0x37438 at 253,91 162×354; draw callback
  0x36708 draws id 2833 = #2832 if `0x1283c` says connected, else id 2834 = #2833) moved to 340,144 280×96; #2832 /
  #2833 replaced by the green / red pills. 0x5afd60 (callback 0x3673c, id 0, shares the height register) sits at the
  same spot. Connect (right half, 480,144) and disconnect (left half, 340,144) become 140×96 tap areas: normal
  picture 1×1 clear, pressed a light veil over that half.
- Header: the info box (0x5afcd8, draw routine 0x36630: frame id 2839 at 0,0, then `wsprintf(buf, "%s: %s", "Dev",
  name)` + text draw `0xdb738(buf, x, y, colour r3, [sp] size)` at 40,45, then "PIN: %s" at 40,95, size 32, colour
  `mvn r3, #0xff000000`) moved to 160,76 640×60 (below the car's title bar, which is opaque down to y ≈ 72 and hid "BLUETOOTH" at y 30 on the unit). Its frame #2838 becomes "BLUETOOTH" + a grey bar. The name goes in r2
  (`add r2, r5, r3` at VA 0x3666c, the `ldr r2, ="Dev"` at 0x36660 a nop), both formats point at "%s", the freed "Dev"
  literal (VA 0x366f8) holds grey 0x8c8c8c, loaded as the colour of both texts (VA 0x36684, 0x366c0); size 24, name at
  241,34, PIN at 336,34 (box-relative; not seen on the unit yet). The name x assumes "BT0045" is about 64 px wide at size 24.
- Prev / play / next 178×84 at 199 / 391 / 584, 252 (above the car's volume popup, y ≈ 342–460).
- Tabs: objects 0x5b0118 + k·164, drawn by 0x365ec from the id tables at VA 0x2c652c (normal) / 0x2c6538 (selected)
  at 0,0 of each tab's rectangle; the rectangles come from the table at VA 0x2c63d8 (file 0x2b51d8), now
  0,80 / 0,161 / 0,241 / 0,322 / 0,402, 157×77. Tab pictures: pairing #2866/#2867, keypad #2868/#2869, contacts
  #2862/#2863, call log #2876/#2877, music #2874/#2875 (selected / normal).
- 23 pictures are drawn by the tool (Inter Bold, flat #1b1b1b tiles, green #34c759 / red #ff3b30 pill) and appended
  to the pack copy, entries re-pointed.
- First unit run (Dec 7): the red pill (no phone) and the media row showed, but nothing on the page took taps: CE Probe's own
  window was still topmost under the car's OSD and got them (its log shows the taps). CE Probe now hides after
  Switch, and both apps hide when the car screen takes the foreground.
- Second unit run (Dec 7, 19:22): BLUETOOTH header, tabs and the media pills show; prev / play / next work with
  their pressed pictures. The pill showed "not connected" (red, knob left) while the phone was connected and
  playing, and a tap on it did not disconnect. Likely the restarted car app never got the connect event (the
  connection was made before it started); to be checked by reconnecting the phone while the copy runs. Name and
  PIN texts under BLUETOOTH did not show (only the bar).
- NAVI and a running Home: the car starts `GOCE.exe` and apparently watches that process; our second copy ended at
  once (it only wakes the running Home), the car then took the screen back ~2 s later and Home, still on top
  underneath, caught the car's taps. The second copy now stays alive while Home is visible.
- Third unit run (Dec 8, 09:39): same picture. The original page (photo before the switch) shows "Connected" in the title
  bar and "Dev: BT2943 / PIN: 0000" in the info box. After the switch the copy's title shows only "BT", the pill is
  red and both pill halves answer the car's own "Not connected" message, while prev / play / next **do** control
  the phone's music (the owner heard it). So `BtServer.exe` (never restarted) still has the link, and only the car
  app's own connected flag (`0x1283c(0x32d508)`) is unset: the copy missed the connect message. Fix candidates:
  reconnect the phone after the switch (next run tests it), or restart `BtServer.exe` after the switch (needs the
  owner's OK), or read the state from `BT_MAP` (§13). Name / PIN still not drawn (only the grey bar). After NAVI
  (09:47:29) Home was shown, the car's `MtkGps` came to the front at :31 while the NAVI copy was still alive, Home
  hid: Home now takes the front back during the first 4 s after it is shown. The panel has no BT key (owner);
  whether CALL opens BT is asked in the next run. The Windows CE desktop shows for ~1 s during the switch (between
  the original app ending and the copy drawing): expected.
- Fourth unit run (Dec 9, 10:43): the owner reconnected the phone (Bluetooth off / on) while the copy ran: the pill stayed
  red, the title "BT", pill taps "Not connected". So the copy doesn't miss a one-time message: it never takes the
  connected state from `BtServer` at all. `BtServer.exe` has no window code (imports COREDLL + BLUEZMW only); it talks
  to the car app only through `BT_MAP` ("BthNeedUpdate..." flags, "Cmd Module Start / Stop", "Start module, Old step"),
  so restarting it alone is unlikely to help; next: compare the `BT_MAP` state words (original app vs copy) — needs the
  owner's OK, the snapshots hold phone data. Home after NAVI: taking the front back worked (10:44:38). New problem:
  while the car's navi screen is up it restarts `GOCE.exe` each time the copy it started ends; a copy that ended
  because Home hid behind CE Probe was restarted every 2-4 s (20+ times), each start pushing CE Probe away. That version kept the NAVI
  copy alive as long as Home ran: then (Dec 9, 11:38) the next NAVI presses showed only the car's black navi screen,
  because the car starts nothing while its earlier navi process still runs. Now the copy lives while Home or CE Probe
  is visible and ends when both are hidden; a newer NAVI copy replaces it (shared counter `GOCE_navi_copy`).
- Dec 9, 11:37 run: phone Bluetooth off and on again while the copy ran (owner's videos): pill stays red, title "BT",
  "Not connected" — the reconnect doesn't reach the copy's connected state.
- `BT_MAP` snapshots compared (owner's OK, Dec 9; offsets and small values only, contents not printed): original app
  Dec 7 13:22 + 19:18 (phone connected) vs the copy Dec 9 10:47 (two snapshots, identical). Only 52 dwords differ.
  (a) Header 0x8..0x26c: ~30 dwords differ (text-like values; 0x208 = 67 in both originals, 0 in the copy; 0xbc 0 → 17,
  0x118 0 → 48, 0x158 0 → 1 in the copy): the car app writes this part at start, the copy wrote it differently.
  (b) 0xb623c..0xb6274: zero in the originals, filled in the copy (0xb623c, 0xb6248, 0xb624c, 0xb6254 = 1, 0xb6258 = 4,
  text-like words around them); same for 0xb6364..0xb6374 and 0xb6464..0xb646c. Reading: records / flags that one side
  posted and the other never consumed (the original app keeps them cleared). Explained by the code (next bullet):
  0xa0 = 1 / 0xa1 = 7 (connected), 0x158 = 1 and 0xb623c = 1 are BtServer's posts the copy never took.
  Within one run of the original app only the heartbeat at 0x8 changes, because the app takes each post at once
  (clears its flag) and the Dec 7 series got no play-info posts; in the copy the play post at 0xb623c.. is live
  (length 168886 ms, position 69020 → 87247 ms in 19 s, status 1 = playing).
- **Why the copy never got the BT state** [likely, from code, Dec 9; fix waits for a unit run]. The app's BT start-up
  is a step machine at `obj+0xb9440` (obj = 0x32d508), run from the app's timer (`0x13b8c`): step 0 reads `bt.bin`,
  2 creates `BT_MAP` and its mutex (`<name>_Mutex`) and **zeroes the whole block** before writing the header (`0x12ea0`:
  +0 = 0, +4 = 0xB6670, +8 = tick, +0xc = 0xc0, +0x10 = 0xb8, +0x14 = 0x88, +0x18 = 0xb5a98), 3 starts `BtServer.exe`
  **from the app's own folder** (`0x2971c` → `0x295fc`: GetFileAttributes, CreateProcess, a thread that watches it),
  4 = every tick `0x133c4` takes BtServer's posts. The copy runs from `\SDMMC\CEProbe\mod` where there is no
  BtServer.exe, so it stayed at step 3 for good. (A second BtServer would quit anyway: it exits when its mutex already
  exists.) Fix: `bl 0x2971c` at VA 0x13c4c → `mov r0, #1` (btmod.py). BtServer keeps running through the switch; it
  writes its heartbeat (+0 = 1, +8 = tick, +0x1c = its step, 4) every loop and posts blocks only on change, each with
  a flag the app clears:
  | Block in `BT_MAP` | Flag | → app object | Content |
  |---|---|---|---|
  | +0xa0, 0xb8 bytes | byte +0xa0 | +0xb5a98 | BT state: **+0xa1 = state** (≥ 7 connected, > 7 in a call; `0x1283c` = connected test), old state kept at +0xb5a9a |
  | +0x158, 0x88 bytes | byte +0x158 | +0xb5b50 | local device info (likely the name / PIN the header shows) |
  | +0x1e0, 0xc0 bytes | byte +0x1e0 | +0xb5bd8 | (one of the info blocks) |
  | +0x2a0, 0xb5a98 bytes | dword +0x2a0 | +0x0 | phonebook / call lists |
  | +0xb623c, 4 dwords | dword +0xb623c | +0xb61a4 | **play info**: track length ms, position ms, AVRCP status (0 stop, 1 play, 2 pause, 3 / 4 seek, 5 error) |
  | +0xb624c, 2 dwords | dword +0xb624c | +0xb619c | |
  | +0xb6254, 0x410 bytes | dword +0xb6254 | +0xb61b4 | ID3 (title / artist / album) |
  | +0xb6664, 2 dwords | dword +0xb6664 | +0xb65c4 | SPP state |
  The app's commands go the other way into the 60-byte slot at map +0x2c (`0x125dc(obj, cmd, param)`; BtServer copies
  it to its own `+0xB6604`); module start / stop goes through map +0x9c (`0xff00 | 1 / 2`).
- Fifth unit run (Dec 9, 15:34 and 15:39): the copy with the step-3 fix (CRC 8305FD44, 96 words) ran, one car app
  after 90 s, but the owner saw no change (pill red, no name / PIN). So the step-3 stall was not the whole story (or
  not the story). CE Probe's switch now logs a read-only "BT check" (the running app's start-up step, BT state, play
  status, its view of BT_MAP, and the map's "new post" flags) for the original app before it is stopped and every
  10 s for the copy: the next run says where the copy stops.
- **Play / pause picture** [likely, from code]: the car app copies the play info but never reads it (its own music page
  has one fixed ▶‖ button; tap = command 17, BtServer toggles by `BZ_GetMusicPlayStatus`). The play button is object
  0x5a7914 (pictures: +0x78 normal #2883, +0x7a pressed #2882; ids are pack slot + 1). btmod.py replaces
  `str r3, [r1, #0xc]` at VA 0x138a8 (status into the object) with a branch to a routine after the visibility routine:
  status 1 → ids #2891 / #2891 (the guitar's id, no longer drawn; its pack slot 2890 now holds a pause picture), else
  the play ids; on a change it sets byte +2 of 0x62a8f8 (BT screen redraw, as the car's own BT callbacks do). Open:
  whether BtServer posts a pause (the Dec 7 series had no play posts at all; on Dec 9 they came while playing).
- **The car's top bar** [likely, from code + pictures, Dec 9]: built once at VA 0x30300 and shown on every car screen:
  home button 0x59f518 at 0,0 79×53 (#3312 normal, #3311 pressed; pack slots 3311 / 3310), the bar picture 0x59f340
  at 79,0 642×53 (#3347, slot 3346: grey with the red glowing line) and back 0x59f470 / 0x59f3c8 at 721,0 79×53
  (#3340 / #3339, slots 3339 / 3338; pressed ones glow red). The screen's title text ("BT", per language, table
  0x2b7a18, 128 bytes a screen) is object 0x5afef8. btmod.py replaces the five pictures in the pack copy: black bar,
  white home / back icons, grey tile when pressed (on every car screen while the copy runs).
- **Volume** [likely, from code, Dec 9]. The level lives in the car app at 0x31cdd68 +0xa4 (0..max, max at +0xa8;
  +0x88 = mute). Keys come from the MCU: its packet parser (near VA 0x12761c) copies three key bytes into 0x31cd770
  +0x13..+0x15 and sets +0x12 = 1; the key handler (`0x1cdac`, from the app's timer) builds the code
  (+0x13 | +0x15) | +0x14 << 8. Volume down = 0x224, 0x314 (0x311 / 0x341 first unmute); volume up = 0x234, 0x244
  (0x241 first unmutes). Each calls `0x12b3ec(0x31cdd68, up)` (level ± 1, 0 = mute) and `0x12b988` (mute flag),
  then shows the volume sheet. The sheet is the overlay 0xc117d8 ("%d" from +0xa4): shown by `0xd06cc`, hidden by
  `0xd0370` after a timeout; a timer routine `0xd0740` also shows it whenever +0xa4 or +0x88 changed (any source).
  The level is saved in `\APP Disk\APP Data\volume.bin`; "evol ..." routines (`0x12bdfc`) set the audio chip per
  source. `WM_TKEYMSG` and the other registered messages (`_UIGEAR_BOX_NOTIFY_`, `MX_NAVI_HAS_MINIMUM`,
  `EX_NOTIFY_HOME`...) are registered at 0x1b490 but no handler compares them: likely sent to other apps, not a way
  in. `WM_NAVI_SET_VOLUME` (`0x12e40c`) sets only the navigation mix level.
  Ways for Home: read +0xa4 / +0xa8 with ReadProcessMemory (read-only) for a level bar; change it by putting a
  volume key into the key buffer (WriteProcessMemory into the car app, owner's OK first), so the car does exactly
  what the knob does. Both addresses are in the app's `.data` (0x236000..0x31d09f4), so fixed. The handler clears
  +0x12 once it took the key (also when it drops one, e.g. +0x5 = 0). Its literal `ldr r5, =0x31cd770` sits at
  VA 0x1d920. **Home v0.5 does this** (owner's OK Dec 9): finds the window class `MtkGps`, opens its process, writes
  keys only if 0x1d920 holds 0x31cd770, one key at a time after +0x12 went back to 0 [not run on the unit yet]. Hiding the sheet needs the car-app copy (e.g. `0xd06cc` returns at once).
  **The volume sheet in detail** [likely, from code, Dec 13; read on the Mac with macOS `objdump --triple=armv5te`].
  The sheet is overlay object 0xc117d8 (800×100 at 0,376; init `0xd042c`): level text 0xc116a8 (7,376 89×100),
  bar 0xc11600 (96,376 563×100), 0xc11750 (659,376 55×100, pictures 0x12a1), **minimize button** 0xc11558
  (714,376 84×100, pictures 0x12a4 / 0x12a5, tap → `0xd0408`). 0xc61958 = the overlay that is up now (the show
  routine `0xd06cc` does nothing while another overlay is up). Show: `0xd014c` sets the slide-in animation
  (+0x324 of base 0xc11518 = 0x20000002, run by the timer through `0xe0244`), then `0xde884` opens it. The timer
  `0xd0740` (called from 0x1dd10) keeps the last level / mute at 0xc1189c / 0xc11898 and calls the show routine when
  they change, resetting the tick count 0xc11518 +0x360 to 0; while the sheet is up and not hiding (+0x36c = 0) it
  counts ticks and after 50 calls `0xd0248` (slide-out, same animation slot) and sets +0x36c = 1; the animation's end
  callback `0xd0370` closes it. The minimize handler `0xd0408` does the same at once (count 0, `0xd0248`, +0x36c = 1).
  **Home v0.44** (owner's OK, Dec 13), while Home is on screen, Settings > Volume sheet: *Close* writes 50 into the
  count once the slide-in is over, so the car's own timer hides it on its next tick; *Minimize* posts a tap at
  756,426 to the `MtkGps` window (works only if the car reads taps from window messages). Both only after checking the
  literals 0xd0874 = 0xc11518, 0xd0878 = 0xc61958, 0xd0734 = 0xc117d8 [not run on the unit yet].
- **Car sources by key** [likely, from code, Dec 10; Home v0.10, not run on the unit yet]. The key handler `0x1cdac`
  opens screens with GotoWin `0x27d7c(win, param, flags)` (log "GotoWin in!! WinName = %d"). Window ids (titles at
  0x2b7a18, 128 bytes = 32 language pointers per screen, title = table[win - 1]): 1 Navi, 2 Radio, 3 Disc, 4 USB,
  5 USB2, 6 SD, 7 BT, 8 DTV, 9 AUX, 10 AV_IN, 11 Setup, 12 Clock... Keys: 0xc11 / 0x8221 Radio (2), 0xa11 / 0x16ff
  Disc (3), 0x17ff / 0x53ff USB (4, else USB2), 0x18ff / 0x54ff SD (6), 0x811 / 0xba21 Navi, 0x511 / 0x95ff main
  menu, 0x1111 / 0x61ff Setup pages, 0x712 / 0x841 / 0x1221 / 0x1aff mute (`0x12b988(vol, 2)`, a toggle [likely]; Home v0.12's mute icon sends 0x712); **MODE** 0x912 / 0x941 / 0x19ff / 0x3021
  = next source that is on. 0x31cdd68 +0 is the current source (1 radio, 2 disc, 3 USB, 4 SD, 5 BT, 6 DTV, 7 TV,
  8 AUX, 9 AV_IN, 10 iPod, 11 Car CD, 15 USB2; `0x1ae50` maps it to a window, `0x2b77b4` the same as a byte table);
  a source is on when its window id is in the main-icon list 0x31cfa60 +0x10 (30 bytes, Factory set → Main icon,
  `0x1acbc`). AUX / AV_IN have no key of their own. Home v0.10 sends Radio / Disc / USB keys and reaches AUX with
  MODE keys until +0 reads 8. BtServer has no shuffle / repeat (no AVRCP player-setting calls in BtServer.exe or
  BlueZMW.dll), no seek / fast-forward (the car app only ever sends commands 3 and 5..18; AVRCP 1.3 has no set-position)
  and no cover art (no BIP / AVRCP 1.6 imaging; the car app's artwork code is for iPod over USB only).
- **Radio by key** [likely, from code, Dec 12; not tried]. The tuner is driven by the car app itself (`TuneIcSetFreq`,
  "fm ams", RDS PI / TA / PTY seek strings). Radio object **0x31cffc8** (.data, fixed; built by `0x13293c`): +0xa0 = band
  index (FM 0..2, AM 3+ [likely]), per band a 0x20-byte record at +0xa4 + band × 0x20 (+4 = current preset 1..6, then
  [likely] the preset list), +0x18 / +0x1c = pending action / argument for the radio thread (5 band, 6..8 seek / tune,
  0xb preset recall, 0xc preset save, 0xd AMS, 0xe preset scan). Keys the main handler does not take go, while the
  source (0x31cdd68 +0) is 1, to the radio key handler `0x24f0c` (jump table at 0x1d804 by source), which first
  returns when `0x35038()` says so. Its keys (none of them taken by the main handler):
  preset recall 1..6 = 0x21ff..0x26ff (also 0x6222 / 0xb022...), preset save 1..6 = 0x27ff..0x2cff (also 0x6223...);
  0x442 / 0x641 / 0x1212 / 0x30ff / 0xe021 -> `0x133c7c` (next preset [likely]); 0x542 / 0x741 / 0x1312 / 0x31ff /
  0x8021 -> `0x133d34` (previous preset [likely]); 0x443 / 0x1213 / 0x2eff -> `0x1334ac(1)` and 0x543 / 0x1313 / 0x2fff
  -> `0x1334ac(0)` (seek up / down [likely]); 0x432 / 0x434 / 0xa021 -> `0x133480(1)`, 0x332 / 0x334 / 0x5221 ->
  `0x133480(0)` (tune step up / down [likely]); 0xc11 / 0x8221 (Radio key while on radio) -> `0x13377c(1)` (next band);
  0x51ff -> `0x133dec` (AMS), 0x52ff -> `0x133e18`, 0x8a21 -> `0x133e38`, 0x55ff / 0x56ff -> RDS on / off (`0x137e3c` /
  `0x137e5c`). The car's own radio getter (`0x754ec`, used by the CAN / dashboard code) reads band = byte +0x4e
  (0..2 FM1..3, 3.. AM), +0x80, +0x81 (bytes, unknown) and the frequency from `0x1333b0`: record [+0xa0] at
  +0xa4 + n × 0x20, dword 0 (or the live value while seeking); FM in 10 kHz (8750 = 87.50 MHz; the CAN code subtracts
  8750 and divides by 10), AM in kHz. **Home v0.18** reads 0x31cffc8..+0x1a4 (only when the key handler's literal at
  0x1d8d8 holds 0x31cffc8), shows frequency / band / preset and assumes record dwords 2..7 are the presets (shown only
  when they look like frequencies); it logs the raw object twice per run (`Radio +xxx:` lines) to check the fields.
  Band from the navigation screen: 0xc11 opens the car's radio screen (main handler 0x1d778: GotoWin 2 unless the radio
  screen is up), so Home sends 0xc11, 0xc11, then NAVI (0x811, which starts GOCE.exe: Home comes back). Source changes
  do the same: source key (or MODE for AUX), wait for 0x31cdd68 +0 to change, NAVI. Not tried on the unit yet.
  **Home v0.25** tunes its own station list with these keys, closed loop: it reads record dword 0 after each key
  (preset recall when the station is on one of the band's presets, seek 0x443 / 0x543 while more than 0.6 MHz away and
  until it passes the station, then tune steps 0x434 / 0x334; a seek counts as done once the frequency has not changed
  for 0.7 s). Its scan seeks up once round the band. AM / FM: 0xc11 (radio screen), then 0xc11 until byte +0x4e is
  < 3 / >= 3, then NAVI. Traffic info: 0x55ff / 0x56ff.
  **[confirmed Dec 13, Home v0.36 run]: the radio keys only act while the car's radio screen is up.** With Home in front
  (the car on its navigation screen) 80 seek / step keys were all taken (busy flag cleared) but the frequency stayed
  8750; the band key, sent on the radio screen, worked. (Probably the `0x35038()` check in the radio key handler.)
  **[confirmed Dec 21 car log, Home v0.53]: the record's dword 0 is the stored frequency, not the live one**: it stayed
  9045 through 10 seek-down keys while the radio moved to 98.95. The live frequency is the display text at +0x49..+0x4d,
  ASCII digits least significant first ("5409" = 90.45, "58401" = 104.85, then 0x00); Home v0.54 reads it (`radio_now`).
  Home v0.38 opens the radio screen (0xc11) for tuning, sends the keys there and goes back with NAVI. RDS text (station name, radiotext) is not located yet.
- Not done: the design's BACK tile (top-left); moving / hiding the bar's buttons (positions are in the 0x30300 code).

Ways into the car UI through writable storage (from `MTK_v1.exe` strings, Dec 2026) [likely, to be tried in the Guide's 4b run]:
- **Picture wallpaper** [confirmed Dec 7 2026: with Factory Set → Others → Wallpaper option Enable, Setup offers a wallpaper from the SD card; `\SDMMC\Wallpaper\test.jpg` (800×480 JPEG) became the car home screen background, drawn under the clock, date and icons.  after Factory Set → Others → Wallpaper option Enable, `TgaJpg.bin` appeared; the car app keeps it open (CopyFile error 32, sharing violation), so CE Probe now copies it with a shared read]: Setup → Wallpaper (`StSet.stsetting.WallPaper`) saves a JPEG as `\APP Disk\BackPic\TgaJpg.bin`
  (`CreateTgaJpgFile`, `IsJpgFileOk`); without it the default image is drawn. Not set on this unit yet.
- **Own screenshots** [owner, Dec 2026: no way found to trigger it; the panel has no HOME or MUTE key, only MENU, BAND/CALL ▲▼, NAVI, eject, ▶▶| / |◀◀, ▶‖ and the two knobs]: `CopyScreen2mem` writes `%s\ScreenNap%08d.bmp`: captures the OSD layer that GDI can't.
  How it is triggered is unknown.
- **Car app from SD / USB**: the strings `No find SD/MTK_v1.exe!` and `HCD1 USB Hard Disk\MTK_v1.exe` sit next to a
  `Password` string: probably a factory path that runs a copy of the car app from external storage. Not analysed;
  nothing to be tried on the unit without the owner's go-ahead.
- `\SDMMC\AutoBox.zip` → `\App Disk\AutoBox\AutoPlayBox.exe` (an add-on app the car app installs and starts), and
  `touch.upd` on SD / USB (touch-panel update: leave alone).

## 13. Video input and Bluetooth (from the ROM programs, Dec 2026) [likely: not yet run on the unit]

**Video input.** ROM has MTK's CVBS-in demo `\Windows\tvd_service.exe` (built from `cvbsin_test\cvbsin_tvd.cpp`) and
its test GUI `tvd_tc_vfy.exe`. `tvd_service` opens only `TVD1:` (decoder) and `WCH1:` (write channel), shows the
picture on a DirectDraw overlay, and never touches audio. The car's own AV-IN screen instead goes through
`AVIN.dll` (MSDK `AVIN_*`, which switches audio *and* video), which is why it stops BT music.
- Window class `tvd_demo`, one instance only (mutex `TVD_TestInstance`; a second copy shows an error box).
- Control: registered message `"tvdctrlmsg"`, `wParam = CHA port << 16 | CHB port`, `lParam = CHA output << 16 | CHB output`.
  Ports 0..4 = `CVBSIN_0P`..`CVBSIN_4P`, 5 = none; output 1 = front screen, 2 = rear output, 0 = none.
  `wParam` low word `'A'` / `'B'` stops channel A / B; `0xFFFF, 0xFFFF` quits (TvdDeinit).
- A tap (`WM_LBUTTONUP`) on its window stops channel A and hides the window.
- Which port is the AV-in socket and which the reversing camera is **unknown** (`MTK_v1` picks it at run time):
  Home's Video in page lets the owner try 0..4 and remembers the choice (`video_in=` in `\SDMMC\Home\settings.txt`).
- **Picture in a box** [likely, from code, Dec 9; Home v0.8, not yet run on the unit]. `tvd_service` shows the picture
  with `IDirectDrawSurface::UpdateOverlay(NULL, primary, NULL, 0x400 = show, NULL)` at VA 0x12f40 (the only show;
  0x20 = hide at 0x12cd0 / 0x12fc4 / creation): no destination rectangle, so full screen; nothing (message,
  registry) sets one. Home's copy `\SDMMC\Home\tvd_box.exe` changes that `mov r3, #0` (file 0x2340, e3a03000) to
  `sub r3, pc, #0x1c20` (e24f3d70) → VA 0x11328 (file 0x728), where the debug string "Release Rear end video Surface
  Success!" (only logged) now holds the RECT {16, 80, 384, 352}; both original values are checked first. Its window
  procedure handles only WM_LBUTTONUP (stop A + hide), double clicks, 0x208 and "tvdctrlmsg" (also `'A'` / `'B'` in
  the low word = stop that channel), so Home hides its window and keeps the taps. Open on the unit: whether the
  overlay scales down to 368×272 (it scales the PAL / NTSC frame to 800×480 already) and whether a second start
  message with another port switches the input while it runs.
- **Snapshots** [likely, from code, Dec 9; Home v0.9, not yet run on the unit]. The overlay is not in any window, so a
  screen grab can't see the picture. In `tvd_service`'s .data (the same in `tvd_box.exe`): `0x15198` is its main object;
  TvdInit (around VA 0x13868) copies a 0x3c-byte answer of the decoder driver (DeviceIoControl, code 0x100) to
  object +0x108 = **0x152A0** and logs "Buf %d PhyYAddr, dwVirYAddr, dwPhyCAddr, dwVirCAddr" = words +0, +4, +8, +0xc.
  **0x15168** = width, height, signal mode (0x13a34: 720 × 576 PAL / 720 × 480 NTSC, default 720 × 480). Home's
  *Snapshot* reads both and the planes at VirY / VirC with ReadProcessMemory only (no IOCTL) and writes
  `\SDMMC\Home\snapshots\snap_<time>.bmp` (colour assumes Y plane + interleaved Cb/Cr 4:2:0), `.yuv` (Y, then
  width × height bytes from VirC) and `.txt` (the 15 words). Open: whether VirY is readable from another process
  (a kernel address would fail: the .txt is still written), how many buffers there are (the rest of the 0x3c bytes)
  and the chroma layout; the .yuv / .txt from a device run settle it.
  **Dec 10 run (v0.9):** 720 × 480 NTSC (mode 1); PhyY 0x0A000000, VirY **0xD0CD0000**, PhyC 0x0A065400 (Y plane
  0x65400 = 720 × 576 bytes: sized for PAL), VirC 0xD0D35400, +0x10 = 1, +0x2C..+0x33 = ASCII "YCBUFID0". VirY is a
  kernel address: ReadProcessMemory fails, so the snapshot only wrote the .txt [confirmed]. A snapshot needs the
  physical buffer mapped (VirtualCopy, not allowed for a user app on CE 6) or a kernel-mode helper: open.
  The box started and switched inputs 0..4 without errors, but the owner saw **no picture in the box** [confirmed].
  Guess [unknown]: the overlay refuses the downscale 720 × 576 → 368 × 272, or the patched copy shows nothing at all.
  v0.16 adds a **Box size** test: copies `tvd_box1.exe`..`tvd_box4.exe` with the RECTs 800 × 480, 720 × 480 (40,0),
  720 × 384 (40,0) and 400 × 300 (200,80); `tvd_box.exe` stays the 368 × 272 one. If 800 × 480 through the copy
  shows a picture the patch works and the size is the limit; if nothing shows at any size, the patch itself fails.
- `fastcameraui.exe` (reversing camera, starts before the HMI) uses `FSC1:` + `TVD1:` and a resource hand-over
  (`MTK_BACKCAR_START_EVENT`, `SYSTECH_BACKCAR_FILEMAP`). Home quits `tvd_service` when the picture closes so the
  decoder is free again. Still to check on the unit: reversing while Home's video is on screen.

**Media playback.** The registry has DirectShow (`quartz.dll` Filter Graph) with "MPEG-1 Layer-3 Decoder" and the
"WMAudio Decoder DMO" (`wmadmod.dll`), plus MTK's own filters (`FileParserFilter`, `Mp3ParserFilter`, `AudioRenderFilter`
thread priorities under `HKLM\SOFTWARE\Microsoft\DirectShow\ThreadPriority`). Home's Music page plays SD files through
`IGraphBuilder::RenderFile` [likely: not yet run on the unit].

**Bluetooth.** `BtServer.exe` uses `BLUEZMW.dll` (`BZ_*`). `MTK_v1` creates the shared memory
`BT_MAP_2EB00746-AE23-431b-A241-B6BA8151BD38` (0xB66B0 bytes, `[+4] = 0xB6670`), which `BtServer` maps.
Commands reach `BtServer` through a 60-byte slot at map offset `+0x2c` (`u32 size = 60, u32 cmd, u32 tick, params`),
which it copies to its own object at `+0xB6604` (the offsets below `+0xB6...` are BtServer's object, not the map); it
acts only while its step (`+0xB65CC`, mirrored at map `+0x1c`) is ≥ 4. Map layout: see §12 "Why the copy never got
the BT state". The command → `BLUEZMW.dll` call map:

| Cmd | Action | Cmd | Action |
|---|---|---|---|
| 3 | `BZ_SetPinCode(params)` | 15 / 16 | previous / next track |
| 4 | `BZ_SetLocalDevName(params)` | 17 | play/pause toggle (`BZ_GetMusicPlayStatus`) |
| 5 | `BZ_Connect` | 18 | (internal, clears `+0xB6600` first) |
| 6 | `BZ_MusicStop`, 500 ms, `BZ_DisConnect` | 20 / 21 | A2DP channel off / on |
| 7 | toggle auto-connect | 22 / 23 | command-module on / off flag |
| 8 | `BZ_AnswerCall` | 24 / 25 | start / stop device search |
| 9 | `BZ_Dial(params, 0)`: number in the parameters | 26 / 27 | SPP connect / disconnect |
| 10 | `BZ_SendDtmf(params)` | 28 / 29 | `BZ_MusicPlay` / `BZ_MusicPause` |
| 11 | `BZ_RejectCall` or `BZ_TerminateCall` (by call state) | 12 | toggle call audio car ↔ phone (`BZ_SetAudioOutput`) |
| 13 | toggle mic mute | 14 | toggle auto-answer |

`BtServer` also imports `BZ_GetCallStatus`, `BZ_GetCallTelNum`, `BZ_GetID3Info`, `BZ_GetPlayStateInfo` and the
phonebook manager `BZ_PBMGR*` (PBAP paths: contacts and call lists). It copies such status into the block in a
periodic loop (map layout in §12). CE Probe *RE tools → Bluetooth memory* saves read-only
snapshots while the owner plays music and makes a call (`\SDMMC\CEProbe\btmap\`, personal data: not committed).

**What the car app keeps about the phone** [likely, from MTK_v1.exe + BtServer.exe code and the snapshots' layout, Dec 9;
read by Home v0.6's Phone page, not yet run on the unit]. All in the car app object 0x32d508 (`.data`, fixed):
- `+0xb5a98` state block (BT_MAP +0xa0): +1 state (7 connected, 8 outgoing call, 9 incoming ringing [likely], above
  7 = in a call), +2 previous state, +0xc call direction (BtServer: 1 when it went to 9, 2 when it went to 8),
  +0x10 SYSTEMTIME of the call, +0x60 the call's number (WCHAR).
- `+0xb5b50` (BT_MAP +0x158) the connected phone: +8 its address "xx:xx:xx:xx:xx:xx", +0x48 its name (WCHAR).
- `+0xb5bd8` (BT_MAP +0x1e0) this unit: +8 address, +0x48 name, +0x88 PIN (WCHAR).
- `+0xb61a4` play info {flag, length ms, position ms, status}; `+0xb61b4` ID3 (BT_MAP +0xb6254, 0x410 bytes):
  +0xc length ms, title / artist / album WCHAR[128] at +0x10 / +0x110 / +0x210.
- `+0x0` phonebook (BT_MAP +0x2a0, 0xb5a98 bytes, saved as `\BT Disk\BthData\btpb.bin`): +0 posted, +4 / +8
  count, +0xc download status (1 asked, 2 done, 3 reset), +0x18 the phone's address (a different phone clears the
  book), records from +0x58, 0xf8 bytes each, up to 3000 (0x58 + 3000 × 0xf8 = 0xb5a98), sorted: +4 a flag,
  +0x58 name, +0xa8 number (WCHAR[40], 39 characters kept). BtServer fills it from `BZ_PBMGRGetRecs(2, ...)` after
  `BZ_PBMGRStartSync(2)`, which command 18 starts (the car's `0x12c1c` sends 18 and sets +0 / +0xc to 1).
- `+0xb65d4` three call-list counts, lists at `+0xb65ec` (3 × 0xf00): 30 records of 0x80, newest first: +0 number
  (WCHAR), +0x50 "%04d/%02d/%02d %02d:%02d". The car app fills them itself when a call ends (`0x13154`, from the
  state change at 0x13618): direction 1 (incoming) → list 0 if the state was still 9 (ringing: **missed** [likely]),
  else list 1 (**received**); direction 2 → list 2 (**dialled**). Saved in `\BT Disk\BthData\bt.bin`.
- The unit's exported `btpb.bin` / `bt.bin` (Dec 4) were empty: no phonebook was ever downloaded, no call kept.
- Call states (from the car's own key handling, 0x39a48 / 0x39158 / 0x74ed4): 7 connected, 8 calling out, 9 ringing
  (a key answers: `0x12890` = command 8), 10 in a call (keypad keys go out as tones: `0x128b0` = command 10 with
  a one-character WCHAR string). Hang up / reject `0x12900` = 11, mic mute `0x12918` = 13, audio car ↔ phone
  `0x12930` = 12, dial `0x12878` = 9 (WCHAR number). Home v0.7 uses exactly these.
- Command slot details: the car writes {60, cmd, GetTickCount, params} under the mutex `BT_MAP_..._Mutex`
  (params: a WCHAR string, 23 characters at most, e.g. the number for 9); BtServer copies the slot and zeroes it
  every loop, so a writer waits until +0x2c is 0 again.

## History

- `hello` (shipped as `GOCE.exe`) ran on the unit: confirmed CE 6.0, 800×480, ~140 MB RAM.
- CE Probe v1.0: built and host-tested.
- 2026-12-03 first CE Probe run on the unit (dump not committed: personal data). Filled §1, §3, §5, §10, §11.
  Found: arrows drawn as boxes (fixed: shapes), CE Probe re-shown during screenshots (fixed),
  copy error 5 on a second export (read-only ROM attributes, fixed), car app not exported because it
  is in ROM (fixed: ROM programs included), toolhelp module lists empty on the unit (open).
- 2026-12-04 second run (Guide, Full RE pack, exports). ROM car programs copied fine but contain no
  resources; dead top strip is 70 px (header raised to 72 px); keys test saw no keys; video probe listed
  `TVD1:` twice (fixed). Found and decoded the UI image pack `TgaOsd.bin` and boot logos `MtkStore.bin` (§12);
  screenshots of the car UI are black (OSD layer).
- 2026-12-04 (desk RE, ROM copies): video input via `tvd_service.exe` and the BT command slot (§13). Home v0.2
  adds a Video in page built on it; needs a device run.
