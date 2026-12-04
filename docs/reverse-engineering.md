# Reverse-engineering plan: changing the car UI

Target: change the head unit's UI images (e.g. the Bluetooth screen) and button positions,
from the SD card, without flashing firmware, and always with a way back.

## 1. Collect (CE Probe, read-only)

Run on the unit, then copy `\SDMMC\CEProbe\` to `device-dumps/<date>/` on the Mac.

**RE tools → Full RE pack** does all of this in one tap and writes `RE_SUMMARY_<date>.txt`:

1. **Screenshot series** (first minute, CE Probe hidden): a screenshot plus a window tree every
   5 s while the owner clicks through the car screens. Maps each screen to the window class
   and process that draws it.
2. **Windows + processes with their DLLs** (`re_<date>.txt`) and **every file with its size** (`files_<date>.txt`).
3. **Car app export:** every running program that is not a CE system process gets copied to
   `CEProbe\apps\` (its folder, or just the `.exe` for programs in ROM like `MTK_v1.exe`).
4. **Registry dump** and **config files** (ini/xml/cfg/...).
5. **Images:** every BMP/PNG/JPG/GIF/ICO plus `ui_images/gallery.html`.

The system report (`report_<date>.txt`) is saved at every start. The single RE tools buttons
repeat one part (e.g. *Processes → Export app* if the automatic pick missed the car app).

## 2. Analyse (on the Mac)

- Match screenshots against `gallery.html`: are the screens built from loose image files?
- Open the exported program in CE Probe's preview or with `pefile`: **BITMAP** resources mean
  images inside the exe/dll; **DIALOG** resources mean screen layouts with control positions.
- Look for custom pack formats (large `.bin`/`.dat`/`.res` files next to the program).
- Search config files for coordinates (`x=`, `left=`, `pos=`) and image file names.
- Disassemble only if needed (Ghidra handles ARM PE files well).

## 2b. Where the car UI images are (second device run)

All car UI graphics, the BT screens included, are in **`\Windows\TgaOsd.bin`**: 5104 images in one
31 MB pack (format in device.md §12). The boot logos are in `\Windows\MtkStore.bin`. The car
programs themselves have no resources, so CE Probe's "Save resources to SD" finds nothing in them.

To look at them: on the unit, Files → `\Windows` → Export folder to SD; on the Mac:

```bash
python3 tools/osdpack.py CEProbe/export/Windows/TgaOsd.bin ui_images
```

then open `ui_images/index.html`. Images are named `<index>_<w>x<h>.png`; the index is what a
modified pack has to keep.

**Changing them.** `MTK_v1.exe` opens the fixed path `\Windows\TgaOsd.bin`, which is in ROM.
Ways to get a modified pack used, from least to most invasive:
1. **Repack** (offline, safe): `tools/osdpack.py` can be extended to write a pack with some PNGs
   replaced (same index and size, zlib again). Needed by every option below.
2. **RAM copy in `\Windows`**: CE lets a RAM file shadow a ROM file of the same name, but the RAM
   object store is only 9 MB and the pack is 31 MB, so this does not fit.
3. **Patched `MTK_v1.exe` on the SD card** that reads `\SDMMC\TgaOsd.bin`, started instead of the ROM
   copy (HKLM\Init `Launch95`), with a fallback to the ROM program if the card is missing. Changes how
   the unit boots: only with the owner's go-ahead, after a registry backup.

**Patching one picture without repacking:** a picture's image id is set in code, so a one-instruction patch in a
copy of `MTK_v1.exe` can blank it (id 0) or point it at another pack image. Done for the music screen's guitar:
`python3 tools/mtkpatch.py MTK_v1.exe MTK_v1_noart.exe --music-art blank` (layout and offsets in device.md §12).
Never commit the car app or its images to the repo.

## 3. Modify (one small change at a time)

**ROM can't be written.** Changing BT images inside `MTK_v1.exe` needs one of these, in order
of risk (each needs the owner's go-ahead before it runs on the unit):

1. **Shadow file in RAM** [to test]: on CE, a file copied into `\Windows` in RAM can hide a ROM
   *file* with the same name (not a ROM *module*). Works only if the images are a separate file
   (e.g. a skin pack). The RAM object store is cleared at every power-on, so CE Probe would
   re-apply it each time; a reboot always restores the original.
2. **Patched copy from the SD:** run a copy of the car program with new resources from the SD
   instead of the ROM one. Risky (the program talks to the MCU); test only with the engine running
   and a known way back (power cycle = ROM version starts again).
3. **Own BT screen:** draw our own BT page in our app; needs `BtServer.exe`'s interface for the
   functions (pairing, calls, music).

Original rules for files that are writable:

| UI is built from | How to change it |
|---|---|
| loose image files | CE Probe → Files → copy the new image → preview the original → **Replace** (original is backed up to `CEProbe\backup\` first) |
| config files with positions | edit a copy on the Mac, replace the same way |
| resources inside the exe/dll | patch a copy of the program on the Mac (resource editor), test it by pointing the NAVI path at the copy before touching the original |
| hard-coded positions | binary patch on a copy; same testing rule |

Rules: keep the image size and format identical to the original, change one thing per test,
and keep the backups. If the unit won't boot to the car UI, the originals in `CEProbe\backup\`
(copied back with CE Probe started from the NAVI button) are the way back.
