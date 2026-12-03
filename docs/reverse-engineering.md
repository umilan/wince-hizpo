# Reverse-engineering plan: changing the car UI

Target: change the head unit's UI images (e.g. the Bluetooth screen) and button positions,
from the SD card, without flashing firmware, and always with a way back.

## 1. Collect (CE Probe, read-only)

Run on the unit, then copy `\SDMMC\CEProbe\` to `device-dumps/<date>/` on the Mac.

1. **Info / I/O → Save report.** Hardware, drivers, processes with their DLLs, windows.
2. **RE tools → Screenshot series.** CE Probe hides and saves a screenshot plus a window tree
   every 5 s for a minute; meanwhile click through the car screens (main menu, Bluetooth,
   radio, settings). This maps each screen to the window class and process that draws it.
3. **RE tools → Processes → select the car app → Export app.** Copies its program folder
   and every non-ROM DLL it loads to `CEProbe\apps\`.
4. **Images → Scan → Export all.** Every BMP/PNG/JPG/GIF/ICO on the unit, plus
   `ui_images/gallery.html` to browse them on the Mac.
5. **RE tools → Full RE pack.** Registry dump + all config files (ini/xml/cfg/...).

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
