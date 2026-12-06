# Home + CE Probe — SD card guide

For the HIZPO / Saiyeeka 7" Windows CE 6.0 head unit in the Toyota RAV4 (2006–2012).
Two programs run from the SD card; neither flashes or changes the firmware:

- **Home** (`GOCE.exe`): our own start screen, opened by the **NAVI** button. Tiles for
  Navigation (Navit), Music, Video in, Clock (big clock, stopwatch, timer) on the top row; Apps on the SD card,
  Settings (themes), Car UI and CE Probe below.
- **CE Probe** (`CEProbe.exe`): explores the unit (hardware, drivers, files, UI images) and saves
  everything it finds to the SD card. Start it from Home's **CE Probe** tile.

## What you need

- The unit's **GPS/nav SD card** (the slot the unit mounts as `\SDMMC`) and a computer with a card reader.
- **`GOCE.exe`** and **`CEProbe.exe`** from the repository's `release/` folder (or the SD zip).
- Some free space on the card: 50 MB is enough for reports; image exports and app exports
  can need a few hundred MB.

## 1. Prepare the SD card (on the computer)

1. Put the SD card in the computer. **Don't delete or move anything already on it**: the
   map and navigation files may live there.
2. If the card already has a `GOCE.exe` in its root (CE Probe or the Hello test app),
   rename it to `GOCE_old.exe` so you can go back to it.
3. Copy **`GOCE.exe`** and **`CEProbe.exe`** to the **root** of the card (not into a folder).
   The names must be exactly these. Also copy the **`Wallpaper`** folder from the zip to the card
   root (a test picture for the Guide's wallpaper step).
4. Optional: other Windows CE programs for ARM (Navit, games, ...) can go anywhere on the card;
   Home's **Apps** tile finds them. Navit is found by its name (`navit.exe`).
5. Eject the card safely and put it back in the unit's GPS/nav slot.

## 2. Start it in the car

1. Turn the ignition on and wait until the car UI is fully started (about 30 s).
2. Press **NAVI**. The unit starts `\SDMMC\GOCE.exe`, and **Home** opens full-screen.
3. If NAVI opens something else, go to the unit's **Setup → Navigation (GPS) path** and select
   `\SDMMC\GOCE.exe`, then press NAVI again.

## 2b. Home

| Tile | What it does |
|---|---|
| **Navigation** | Starts Navit if it is on the card (any folder). Home steps aside; **NAVI** brings Home back. |
| **Apps** | Every program (`.exe`) on the card; tap one to start it. **Search again** after copying new ones. |
| **Clock** | One full-screen page; every button is along the bottom (**Home** always at the left, then the tabs). **Clock**: big clock with seconds and the date. **Stopwatch**: Start / Stop, Lap (last 5 laps shown), Reset. **Timer**: 1–30 min presets, −1 / +1 min, Start / Pause; when it ends Home comes to the front, flashes and beeps (tap anywhere to stop it). Stopwatch and timer keep running in the background. |
| **Music** | **SD card** tab: every MP3 / WMA / WAV on the card (copy them anywhere, e.g. a `Music` folder; **Search again** in Apps after adding songs). Tap a song; play/pause, previous/next, tap the bar to jump, volume −/+, **Shuffle**. Music keeps playing while you use other pages or Navit. **Bluetooth** and **Radio** tabs open the car's own screens for now (SD music pauses; NAVI comes back). |
| **Video in** | Shows the camera / AV-in picture full screen, while Bluetooth music keeps playing. Pick **Input 0–4** (try them once to find yours; Home remembers it), then **Show video**. Tap the picture or press **NAVI** to come back. |
| **CE Probe** | Starts `CEProbe.exe` (section 3). |
| **Settings** | Five colour themes (one is high contrast: white on black, tiles and buttons divided by thin grey lines), 24 / 12 hour clock, **Close Home**. Saved in `\SDMMC\Home\settings.txt`. |
| **Car UI** | Steps aside for the car's own screens. The car app usually shows its NAVI screen again after ~2 s, so press the car's **MENU** key to reach radio, phone and setup. |

Nothing along the top strip of the screen reacts to touch (the unit ignores the top 70 px), so
every button is below it: on the start screen it shows the time and the date. Home writes a log to `\SDMMC\Home\log.txt`.

Starting CE Probe: tap the **CE Probe** tile. At every start CE Probe writes a full system report to
`\SDMMC\CEProbe\`, so even just starting it once and pressing **Exit** gives us useful data.

## 3. The screen

The menu on the left switches pages; buttons along the bottom act on the current page.
Tap a list row to open it. **Exit** (bottom of the menu) closes CE Probe. Pressing NAVI brings **Home** back.

| Page | What to do there |
|---|---|
| **Guide** | Step-by-step instructions for the next run, with a Start button for each step. |
| **Info** | CPU, RAM, OS, display, storage, startup programs. **Save report** writes `report_<date>.txt`. |
| **I/O** | Drivers sorted into inputs/outputs (video in, GPS, BT, radio, DVD, audio, touch, keys, MCU, serial…). Tap a driver for its settings. |
| **Tests** | Touch & colour bars, hardware keys, beep, microphone, serial ports (listen only), video-in probe, SD speed. Nothing is sent to the car's controller. |
| **Files** | Browse the whole unit. Tap a file to preview it (image, text, hex, program details). Copy to SD, run `.exe` files, and **Replace** (always backs up the original first and asks to confirm). |
| **Images** | **Scan** finds every image on the unit; **Export all** copies them to the SD card with a `gallery.html` to browse on the computer. |
| **RE tools** | **Full RE pack** (everything below in one tap, with a summary file), window tree, screenshots, processes, export of the car app + its DLLs, registry dump, config files. |
| **Log** | Everything CE Probe and the system do (windows opening, programs starting, keys, power). **Monitor: on/off** turns system watching on/off. |

## 4. First run: collect everything (≈ 10 minutes, engine running)

This was the first two runs (done). The Guide page now shows the next run's steps instead (section 4b);
everything below is still in **RE tools** and **Tests**.

Everything here only reads from the unit and writes to the SD card.

1. **RE tools → Full RE pack.** One tap does it all:
   - **First minute:** CE Probe hides and takes a screenshot every 5 s. The black navi screen
     shows first: press the car's **MENU** key, then tap through the car screens: main menu,
     **Bluetooth**, radio, media, settings. CE Probe stays hidden for the whole minute (pressing
     NAVI doesn't bring it back early) and returns by itself.
   - **Then** CE Probe comes back and exports on its own: windows and processes, the car app
     and its DLLs (found automatically), the registry, config files, and every image with a
     `gallery.html`. The header shows the step (1/5 … 5/5).
   - **At the end** it writes **`RE_SUMMARY_<date>.txt`** to `CEProbe\`: what was saved,
     which car app was exported, and the window on screen for each screenshot.
     The log shows "Full RE pack: finished".
2. **Tests:** open **Hardware keys test** (press panel and steering-wheel buttons) and
   **Touch & display test**; tap **Exit** at the bottom right to leave a test.
3. Press **Exit**.

**Bluetooth memory (for the music and phone pages):** with the phone connected to the car, tap
**RE tools → Bluetooth memory**. CE Probe takes a snapshot every 20 s and tells you on screen what to do
on the phone: play music, pause, next track, call someone (voicemail is fine), hang up, and if possible
let someone call you. It only reads; the files (`CEProbe\btmap\`) contain phone numbers, so they stay private.

Don't turn the ignition off while the pack is running. The rest of RE tools (single screenshots,
*Processes → Export app*, registry or config export alone) is for repeating one part later.

## 4b. Next run: car settings, files, BT (Guide, 6 steps, ≈ 15 minutes)

The Guide now walks through what's needed to change the **original car UI**. Its images are in ROM,
so we look for what the car app reads from storage we *can* write. Keep the phone ready and
**photograph every car menu you open**. To get back to CE Probe from a car screen: **NAVI**, then
Home's **CE Probe** tile (it comes back on the same step).

1. **Before you start**: SD card check.
2. **Car settings: wallpaper, logo, icons** (in the car menus): MENU → Setup → About → **Factory Settings**,
   PIN **5839**. In **Others**, set **Wallpaper option** and **Logo option** to **Enable**; optionally turn
   **DTV** off in **Main icon**. Leave with the back arrow (don't tap Import or Save). Then look in Setup for new
   Wallpaper / Logo items and photograph them; if Wallpaper can take a picture from the SD card, pick
   `Wallpaper\test.jpg`. The step shows when the car has saved it (`\APP Disk\BackPic\TgaJpg.bin`).
3. **Save the car's own files** (Start): copies `\APP Disk\BackPic`, `APP Data`, `Media` and every
   car screenshot (if any) to `CEProbe\carfiles\`. Read-only for the unit.
4. **Bluetooth memory** (Start, phone connected): as described above. Stay on the screen until it says
   Done (about 3 minutes, 8 snapshots); last time it stopped after 2.
5. **One BT page (new design)** (your request; test until the next power-off):
   - **Make copy** checks the car app is the known version, copies it with its image pack to
     `CEProbe\mod\` (≈ 35 MB, 1–2 minutes) and changes the copies: the BT music tab becomes one page with
     **BLUETOOTH**, the unit's name and PIN, a **pill** (green with a link = phone connected, red with a broken
     link = not; tap its right half to connect, its left half to disconnect) and **PREV / PLAY / NEXT** pills;
     the tabs become plain text tiles; BT always opens on music; the guitar is gone. Nothing in
     `\Windows` or the registry changes.
   - **Switch**, then **Tap again** within 5 s: CE Probe stops the car app and starts the copy. The car
     screen goes away for a few seconds and comes back.
   - Open BT: it should open on the new page. Try every button (with and without the phone connected),
     the other tabs, radio, the camera and a phone call. Photograph anything that looks wrong.
   - **Way back:** switch the ignition off and on: the original car app starts as always. (Or
     **Original**, then **Tap again**, in this step.)
   - If the car app comes back by itself, CE Probe does not start the copy; and for 90 s after starting
     the copy it watches for a second car app and stops the copy if one appears (two car apps fight over the
     screen and the touch panel). Stay in this step until it says "one car app running after 90 s".
6. **Finish**: Exit; switch the ignition off and on and check whether step 2's settings stayed; then in Home try **Music → SD card** (do you hear it with the radio or BT music on?). Then copy the
   `CEProbe` folder to the computer and send it with the photos and your notes.

## 5. Bring the results back

1. Take the SD card out and put it in the computer.
2. Copy the whole **`CEProbe`** folder from the card into the project at
   `device-dumps/<today's date>/`.
3. Open `CEProbe/ui_images/gallery.html` in a browser to see every image on the unit.

```
\SDMMC\CEProbe\
  RE_SUMMARY_<date>.txt   what the Full RE pack saved (start here)
  log.txt                 every event and error
  report_<date>.txt       full system report
  registry_<date>.txt     registry dump
  re_<date>.txt           windows + processes + modules
  images.txt              list of all images found
  ui_images\gallery.html  exported images + gallery
  configs\                exported config files
  apps\                   exported car app + its DLLs
  snaps\                  screenshots (.bmp) + window info
  serial\                 data captured from serial ports
  export\                 files you exported from the browser
  backup\                 originals saved before Replace
```

## 6. Safety

- Collecting (section 4) is **read-only** for the unit.
- **Replace** is the only action that changes the unit. It copies the original to
  `CEProbe\backup\` first and asks for confirmation. Don't use it until we know what to change.
- Never delete the `CEProbe\backup\` folder.
- Use CE Probe while parked.

## 7. Troubleshooting

| Problem | Fix |
|---|---|
| NAVI shows the map program or nothing | Check the file is named `GOCE.exe`, is in the card root, and the nav path in Setup points to `\SDMMC\GOCE.exe`. |
| CE Probe closes straight away / car UI comes back | Look at `\SDMMC\CEProbe\log.txt` (and `\SDMMC\Home\log.txt`) on the computer and send it. |
| Video in shows a black picture | That input has no signal: tap the picture, choose the next input, **Show video** again. |
| Home's CE Probe tile says CEProbe.exe is missing | Copy `CEProbe.exe` to the card root next to `GOCE.exe`. |
| Log says output folder is NOT writable | The card is full or write-protected: check the lock switch, free some space. |
| Screen looks frozen during Export | Big exports take minutes. Wait; the log line updates when it's done. |
| Want the old app back | Delete `GOCE.exe`, rename `GOCE_old.exe` to `GOCE.exe`. |
