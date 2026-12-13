# CE Probe v1.0

All-in-one explorer for the RAV4 head unit. Copy `CEProbe.exe` (and Home as `GOCE.exe`) to the SD card root, press NAVI, then Menu → Tools → CE Probe.
Everything CE Probe writes goes to `\SDMMC\CEProbe\`. A full system report is saved at every start.

| Page | What it does |
|---|---|
| **Guide** | Opens first. SD check, then making / switching the modified car app (BT page copy), then how to finish. *Back* / *Start* / *Next*. Test runs of a new build moved to Home (Tools → Test guide, `apps/home/guide.c`, results in `Home\tests.txt`). |
| **Info** | CPU, RAM, OS, display, power, storage, startup programs, libraries, fonts. *Save report* writes `report_<date>.txt` (system, drivers, processes with DLLs, windows). |
| **I/O** | Summary per category (TRUE/FALSE where one driver is expected, a count otherwise; tap a row for its drivers). Every running driver sorted into inputs/outputs: video in, GPS, Bluetooth, radio, DVD, audio, touch, keys, display, storage, USB, power, MCU, serial, GPIO, network. Tap a driver for its registry settings. Also audio devices and storage volumes. |
| **Tests** | Touch & colour bars, hardware keys, speaker beep, microphone record + playback, serial ports free/busy, serial listening at 4800–115200 baud (saves data, recognises GPS NMEA), video-in driver probe (plus DLLs the car app loads for video), SD speed. Read/listen only: nothing is sent to the MCU. |
| **Files** | Browse everything. Tap a file to preview it: images, text (UTF-8/UTF-16), hex, program files (sections, resources, imported functions). *Copy* / *Paste*, *Folder > SD*, *To SD*, *Run* for `.exe`. For `.exe`/`.dll` the preview lists sections, resources and imports, with a **Save resources to SD** row (images, dialogs, texts to `CEProbe\resources\<file>\` with an `index.html` gallery). *Replace* puts the clipboard file over the previewed one after backing up the original to `CEProbe\backup\` (asks for confirmation). |
| **Images** | *Scan* finds every BMP/PNG/JPG/GIF/ICO file with its size. *Grid* / *List* switches between the list and a grid of square previews (3 per row, decoded as you scroll); tap one to open it. *Export all* copies them to `CEProbe\ui_images\` with `gallery.html` (filterable) for the Mac. |
| **RE tools** | Window tree (classes, positions, owning process); screenshot in 5 s or a series every 5 s for 1 min while CE Probe hides (`CEProbe\snaps\`, with window info); processes + *Export app* (program folder + loaded DLLs to `CEProbe\apps\`); registry dump; config file export. **Full RE pack** does it all in one tap: 1 min of screenshots, then windows/processes, a list of every file, the car app(s) found automatically (ROM programs included), registry, configs, images + gallery, and `RE_SUMMARY_<date>.txt`. **Bluetooth memory**: read-only snapshots of the `BT_MAP_…` shared memory (8 files, 20 s apart, on-screen steps: music, pause, next, call, hang up, incoming call) to `CEProbe\btmap\`. |
| **Log** | Everything CE Probe does, newest on top, plus what the system does: screens/windows opening, programs starting/ending, cards in/out, power changes, key presses. Also `CEProbe\log.txt`. *Monitor* switches the system watching on/off. |

## Output folder

```
\SDMMC\CEProbe\
  RE_SUMMARY_<date>.txt   what the Full RE pack saved
  resources\<file>\       images/dialogs/strings inside car programs (index.html gallery)
  files_<date>.txt        every file on the unit with its size (Full RE pack)
  log.txt                 every event and error
  report_<date>.txt       full system report (one per start / Save report)
  registry_<date>.txt     registry dump
  re_<date>.txt           windows + processes + modules
  images.txt              list of all images found
  ui_images\gallery.html  exported images + gallery
  configs\                exported config files (_list.txt)
  apps\                   exported car app + its DLLs
  snaps\                  screenshots (.bmp) + window info (.txt)
  serial\                 data captured from serial ports
  export\                 files/folders exported from the browser
  backup\                 originals saved before Replace
```

Running it again while it's open (NAVI again) brings the existing window back.
