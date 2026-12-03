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

## 3. Modify (one small change at a time)

| UI is built from | How to change it |
|---|---|
| loose image files | CE Probe → Files → copy the new image → preview the original → **Replace** (original is backed up to `CEProbe\backup\` first) |
| config files with positions | edit a copy on the Mac, replace the same way |
| resources inside the exe/dll | patch a copy of the program on the Mac (resource editor), test it by pointing the NAVI path at the copy before touching the original |
| hard-coded positions | binary patch on a copy; same testing rule |

Rules: keep the image size and format identical to the original, change one thing per test,
and keep the backups. If the unit won't boot to the car UI, the originals in `CEProbe\backup\`
(copied back with CE Probe started from the NAVI button) are the way back.
