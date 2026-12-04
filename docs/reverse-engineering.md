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

## 2b. Where the BT screen images are (first device run)

The car programs are in ROM (`\Windows\MTK_v1.exe`, `BtServer.exe`, …) and no loose UI images
exist, so the BT screen's graphics are **resources inside a ROM program or DLL**. CE Probe saves
them: the Full RE pack does it for every car program, and Files → tap any `.exe`/`.dll` →
**Save resources to SD** does it for one file. Output: `CEProbe\resources\<file>\index.html`
(gallery), `_list.txt`, and every resource as `bitmap_<id>.bmp`, `rcdata_<id>.png`,
`dialog_<id>.bin` (screen layouts), `string_<id>.bin`. If a ROM module can't be read as a
file, CE Probe loads it as data and asks for numbered BITMAP / RCDATA / ICON / DIALOG ids 1–4000.

**Second run result:** the car programs copied fine but have **no resource section at all**, so
resource extraction finds nothing. The graphics are stored as plain data inside the program
(most likely `MTK_v1.exe`, 3.8 MB, whose `.data` section is 1 MB) or in a packed file. Next step
is offline: scan the copied `apps\Windows\MTK_v1.exe` for PNG/JPG/GIF signatures and for raw
RGB565 / RLE pixel blocks, and turn them into a gallery.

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
