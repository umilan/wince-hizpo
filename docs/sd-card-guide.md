# Home + CE Probe — SD card guide

For the HIZPO / Saiyeeka 7" Windows CE 6.0 head unit in the Toyota RAV4 (2006–2012).
Two programs run from the SD card; neither flashes or changes the firmware:

- **Home** (`GOCE.exe`): our own start screen, opened by the **NAVI** button. Tiles for
  Navigation (Navit), Music, Video in, Clock (big clock, stopwatch, timer) on the top row; Apps on the SD card,
  Settings (themes), Car UI and CE Probe below.
- **CE Probe** (`CEProbe.exe`): explores the unit (hardware, drivers, files, UI images) and saves
  everything it finds to the SD card. Start it from Home's **Tools** page (the **CE Probe** tile there).

## What you need

- The unit's **GPS/nav SD card** (the slot the unit mounts as `\SDMMC`) and a computer with a card reader.
- **`GOCE.exe`** and **`CEProbe.exe`** from the repository's `release/` folder (or the SD zip).
- Some free space on the card: 50 MB is enough for reports; image exports and app exports
  can need a few hundred MB.

## 1. Prepare the SD card (on the computer)

1. Put the SD card in the computer. **Don't delete or move anything already on it**: the
   map and navigation files may live there.
2. If the card already has a `GOCE.exe` in its root (CE Probe or the Hello test app),
   rename it to `GOCE_old.exe` so you can go back to it. When you **update** Home, copy the
   old `GOCE.exe` to `Home\GOCE_prev.exe` first: if the new one fails to start twice in a row,
   NAVI starts that copy instead (see the log).
3. Copy **`GOCE.exe`** and **`CEProbe.exe`** to the **root** of the card (not into a folder).
   The names must be exactly these. Also copy the **`Wallpaper`** folder from the zip to the card
   root (a test picture for the Guide's wallpaper step).
4. Optional: other Windows CE programs for ARM (Navit, games, ...) can go anywhere on the card;
   Home's **Apps** tile finds them. Navit is found by its name (`navit.exe`).
   Our own **Navigation** app: copy the folder `Apps\Navigation` (Nav.exe, home.map, app.txt, icon.bmp) to
   `\Apps\Navigation\` on the card; it shows in Home's Apps grid and always guides to Trnavská 47, Pezinok (docs/nav.md).
   **Files** (`Apps\Files`): a touch file browser with a picture and a text viewer. For videos, music and PDFs, and
   for **Total Commander**, run `python3 tools/extras.py OUT` on the Mac and copy `OUT/Apps/Video`, `OUT/Apps/PDF`
   and `OUT/Apps/TotalCmd` to `\Apps\` on the card (docs/apps.md).
5. Eject the card safely and put it back in the unit's GPS/nav slot.

## 2. Start it in the car

1. Turn the ignition on and wait until the car UI is fully started (about 30 s).
2. Press **NAVI**. The unit starts `\SDMMC\GOCE.exe`, and **Home** opens full-screen.
3. If NAVI opens something else, go to the unit's **Setup → Navigation (GPS) path** and select
   `\SDMMC\GOCE.exe`, then press NAVI again.

## 2b. Home

Home opens on the Media page. **Menu** (top-left on the Media page, the house bottom-left everywhere else) leads to the tile screen below: **Media**, **Navigation**, **Video in** / **Apps**, **Tools**, **Settings**, names only (a running timer or stopwatch shows under Tools). On the Menu itself the strip's first icon is **‹**, back to the Media page.

**Bottom strip** (every page except the Media player): the **house** icon (Menu), the car volume (**−**, a tick bar you can drag, **+**), then what is playing between **previous** / **next**: the source on top (SD CARD, BLUETOOTH, RADIO, CD, AUX) and the artist and song (or the station) under it. Previous / next skip a song or a station of that source; tapping what is playing opens that source's player tab. Home's own SD music counts first while it plays, otherwise the car's source. **Settings → Bottom strip** picks the style: **Player** (as above) or **Compact**, one line: house, **−**, **+**, *VOL 23%*, the source (SD, BT, FM, CD, AUX), artist, song, then previous / next.

| Tile | What it does |
|---|---|
| **Navigation** | Starts our own Navigation app (`\Apps\Navigation\`, see `docs/nav.md`): it guides to Trnavská 47, Pezinok. Its **Home** button comes back. |
| **Apps** | Our own apps from `\Apps\<folder>\` on the card as tiles with their icons (see `docs/apps.md`); tap one to start it, its **Home** button comes back here. **Navit** is a tile here too when it is on the card (any folder; ours is `\Navit\` with the Slovakia map, see `docs/navit.md`): Home steps aside, **NAVI** brings Home back. **All .exe** lists every program on the card instead. **Rescan** after copying new ones. |
| **Media** | Home opens here. Every source has the same black page: a line along the top (left: phone / band / source, middle: the clock), the sources as a row of names (**MENU** = the tile screen, **BT**, **RADIO**, **CD**, **AUX**, **SD**), big text in the middle, outline icons, and the car volume as a tick bar at the bottom (drag it, or tap − / +). **BT**: song, artist, time; previous / **mute** (the car's mute) / play-pause / **settings** (a menu over the whole screen, Cancel under the options: **Default BT screen** and **Main menu**, the car's own screens; for now both open the car's main menu, where BT is one tap; the phone's Bluetooth settings are in Menu → Phone → Device) / next. **RADIO**: the car's FM radio with Home's own station list on the right (Bratislava's stations plus Vienna's Ö1, Ö3, FM4, Radio Wien and Kronehit; drag to scroll). Tap a station to tune it: Home drives the car's own keys (a preset if the car has the station on one, else seek toward it, then single steps). The car only takes these keys on its own radio screen, so that screen shows while it tunes, and Home comes back by itself when the station is reached; tapping a station while the car plays something else switches to the radio first. This list screen is always the Radio page, also while the car is on another source or its radio data can't be read (the line under the station name then says so, e.g. *Radio is off: tap a station*). On AM it shows the AM frequency; a tapped station switches the car to FM first (its radio screen shows for a moment). On the left: the station's logo, name and kind, then previous station / **settings** / mute / **list** (hides the list; the player moves to the middle) / next station. **Settings**: *Scan stations* (Home seeks once through the band and makes the list from what it finds, e.g. away from Bratislava; *Stop scan* keeps what was found so far), *Reset to my list* (the default list again), *Switch to AM* / *Switch to FM* (the car's band key; its radio screen shows for a moment), *Traffic info (RDS)* (a check box: the car's RDS on / off key), *Car radio screen*. AM is a plain page: the frequency, seek down / settings / mute / seek up. **Logos**: 24-bit 96 x 96 BMPs in `\SDMMC\Home\Radio\` named after the station (`fun_radio.bmp`, `fm4.bmp`...; `tools/radio_logos.py` lists the names and converts PNG / JPG pictures into them); without one the box shows the name. **CD**: the car's CD player: previous / mute / the car's CD screen (track list) / next. **AUX**: the AUX socket, just the volume and mute. Picking RADIO, CD or AUX when the car plays something else switches the car's source: the car's screen shows for a moment, then the car's NAVI brings Home back on that page (SD music pauses). AUX needs AUX on in the car's Factory set → Main icon. **SD** is Home's own player: every MP3 / WMA / WAV on the card. Song and folder big, the time, then previous / **mute** (the car's mute) / play-pause / **list** / next. The list icon (or SD again, or the song name) shows the song list on the right and moves the player into the left part; the list icon again hides it. In the list, drag to scroll and tap a song to play it; the list stays open. Songs play in list order from the one you picked. Music keeps playing while you use other pages or Navit. The video input is not a tab: it is the **Video in** tile on the Menu (its page has **MENU** where the tabs are). A call switches to the Phone page. Shuffle / repeat and jumping to a position in phone music aren't possible: the car's Bluetooth has no such commands. |
| **Phone** (in **Tools**) | Your phone over the car's Bluetooth, read from the car app. Status and the phone's name along the top. **Calls**: missed / received / dialled (the car keeps calls made while the phone was connected); **Contacts**: the phone's contacts once downloaded (**Download contacts**, allow it on the phone). Tap a call or contact **twice** to call it. **Keypad**: type a number, **Call**; during a call the keys send tones. **A call** (incoming, calling, in a call) takes over the page: **Answer** / **Reject**, **Hang up**, **Mute mic**, **Switch audio** (car ↔ phone), **Keypad**. The car may still show its own call screen on top: then use that one. **Device** tab: connect / disconnect, this unit's Bluetooth name and PIN. Messages show in the top bar. |
| **Tools** | **Test guide**, **Phone**, **Clock**, **Calibrate** (touch), **Touch test**, **Log**, **CE Probe**, **Car UI**, **Desktop**, **Explorer** (below); the strip's house goes back. **Back** on Phone and Clock returns here. A running timer or stopwatch shows on the Tools tile. |
| **Test guide** (in **Tools**) | What to try in the car after a new Home build, one screen per thing (like CE Probe's Guide). Each step says what to do and shows an automatic check underneath (e.g. the last tuning result from the log, whether touch is calibrated, whether a phone is connected). **Open** goes to the page or app to try; come back through Menu → Tools → Test guide (the guide keeps its place until the unit powers off). **Works** / **Problem** note the result and move on; each result is a line in `\SDMMC\Home\tests.txt` with the date, the Home version and the automatic check, so the next look at the card shows what was tried. **Back** / **Next** move without noting anything; **Tools** (left) goes back. The tile shows how many steps were tried. |
| **Log** (in **Tools**) | Home's log, newest line on top (warnings yellow, errors red): **Newer** / **Older** page through it, **Newest** goes back to the top. The same lines are in `\SDMMC\Home\log.txt`. |
| **Calibrate** (in **Tools**) | The unit's touch screen reports taps off (at the top up to ~40 px too low). Tap five targets one after another (the four corners, then the middle), aiming at the exact centre with a fingertip. The result says how far off the taps were; **Save** makes Home correct every tap from then on (saved as `calx=` / `caly=` in `\SDMMC\Home\settings.txt`), **Again** repeats it, **Cancel** keeps the old setting. Taps that don't fit together (a missed target) are refused. When calibrated, the first target screen also has **Turn off**. Check the result with **Touch test**. If a bad calibration ever makes Home hard to use, delete the `calx` / `caly` lines from `settings.txt` on a computer. Only Home uses the correction (not the car UI, Navit or our other apps yet). |
| **Touch test** (in **Tools**) | A touch screen check. Every touch is drawn where it lands: blue dot = finger down, small grey dots = the finger moving (gaps between them show how often the screen reports), red square = finger up. Tap the nine targets: each turns green and shows how far the tap landed from its centre, in pixels (x, y). The readout shows the last position, the counts, the range of x / y seen and, after a swipe, how many points per second the screen sent. The dark strip at the top counts taps that arrive there. Once touch is calibrated, the touch test shows the corrected positions (the top strip becomes reachable). **Clear** starts again, **Back** goes to Tools. |
| **Clock** (in **Tools**) | One full-screen page; every button is along the bottom (**Back** to Tools always at the left, then the tabs). **Clock**: big clock with seconds and the date. **Stopwatch**: Start / Stop, Lap (last 5 laps shown), Reset. **Timer**: 1–30 min presets, −1 / +1 min, Start / Pause; when it ends Home comes to the front, flashes and beeps (tap anywhere to stop it). Stopwatch and timer keep running in the background. |
| **CE Probe** (in **Tools**) | Starts `CEProbe.exe` (section 3). |
| **Car UI** (in **Tools**) | Steps aside for the car's own screens. The car app usually shows its NAVI screen again after ~2 s, so press the car's **MENU** key to reach radio, phone and setup. |
| **Desktop**, **Explorer** (in **Tools**) | **Desktop** (experimental) brings the Windows CE desktop to the front, **Explorer** (experimental) opens the unit's file browser. **NAVI** brings Home back, **MENU** the car. What happened is in `Home\log.txt`. |
| **Video in** (AV on the Media row) | The camera / AV-in picture, while Bluetooth music keeps playing. The picture starts by itself in the box on the left when you open the page (leaving the page ends it). On the right, **Video source 0–4** picks the input (the current one is white; try them once to find yours; Home remembers it). **Tap the picture** for full screen; tap the full-screen picture (or press **NAVI**) to come back, and the box starts again. Holding the box 2 s tries the next box size (368x280, 800x480, 720x480, 720x384, 400x300; sizes that cover the volume bar stop by themselves after 10 s); each size has its own copy of the unit's video program, made once in `\SDMMC\Home\` (`tvd_box_<left>_<top>_<right>_<bottom>.exe`). |
| **Settings** | **Background**: a tint for the background, tiles and buttons (Black = the black style of the Media pages, Slate, Blue, Red, Green, Purple, Amber); **Tint text** (check box) tints the text with it too. **Accent**: the colour of active things: the selected tab, preset, input, button and the lit volume ticks (White, Red, Orange, Yellow, Green, Teal, Blue, Purple, Pink). Then 24 / 12 hour clock, the bottom strip's style (Player / Compact), **Volume sheet** (the car's own volume sheet while Home is up: **Normal** = the car's timeout, **Close** = Home makes it slide away right after it appears, **Minimize** = Home taps its minimize button instead; try Minimize if Close does nothing), **Close Home**. Saved in `\SDMMC\Home\settings.txt` (`tint=`, `accent=`, `tinttext=`; an older `theme=` is converted); our other apps take the same colours from `theme.txt`. |

**Car volume (every page, along the bottom).** The strip shows the car's own volume (the same number the
car's volume popup shows). **−** / **+** and dragging the slider change it exactly like turning the volume
knob: Home hands the car app its own volume-down / volume-up key, one step at a time, so the car saves the
level and shows its popup as usual. "no car app" means the car app wasn't found; if the car app isn't the one
Home knows, the strip only shows the level and the buttons say so. The **Player** −/+ on the Music page is
only the SD player's own level.

Nothing along the top strip of the screen reacts to touch (the unit ignores the top 70 px), so
every button is below it: on the start screen it shows the time and the date. Home writes a log to `\SDMMC\Home\log.txt`.

Starting CE Probe: **Tools**, then the **CE Probe** tile. At every start CE Probe writes a full system report to
`\SDMMC\CEProbe\`, so even just starting it once and pressing **Exit** gives us useful data.

## 3. The screen

The menu on the left switches pages; buttons along the bottom act on the current page.
Tap a list row to open it. **Exit** (bottom of the menu) closes CE Probe. Pressing NAVI brings **Home** back.

| Page | What to do there |
|---|---|
| **Guide** | Making and switching the modified car app (the BT page copy). Test runs of a new build are in Home: Tools → **Test guide**. |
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

## 4b. Next run: green pill, name / PIN and a play / pause button (Guide, 4 steps, ≈ 10 minutes)

Last runs (Dec 8–9): the new BT page drew and prev / play / next controlled the music, but the pill stayed red, even
after a reconnect. Found the cause: the copy waited for good at a start-up step that starts its own BtServer.exe (there
is none next to the copy; the car's BtServer already runs), so it never read the phone state. The new copy skips that
step. It also turns the middle button into **pause** (two bars) while music plays and back into **play** when stopped.
Dec 9 15:34: that copy ran but nothing changed. This CE Probe writes a "BT check" line to its log during the
switch (read-only: which start-up step the car app is at, connected or not, play status); keep music playing and
leave the car on for 2 minutes after **Switch**, then bring the card back. New too: the car's top bar (home, title,
back) is black with white icons instead of the red line (CE Probe asks to **Make copy** once for it). A video is only needed if something changes.
Open CE Probe (NAVI, then **Apps** → **CE Probe**); it opens on the Guide.
To get back to CE Probe from a car screen: **NAVI**, then **Apps** → **CE Probe**.

1. **Before you start**: phone connected to the car, music playing over Bluetooth. Press the car's **CALL** key
   (BAND / CALL) once: does the BT page open? Back with NAVI: does Home stay on screen? Apps → CE Probe, **Next**.
2. **Read the test list** and photograph it; you do it after the switch:
   - **A.** Is the pill green straight away? Are name and PIN shown under BLUETOOTH?
   - **B.** With music playing: does the middle button show **pause** (two bars)?
   - **C.** Tap it: does the music stop and the button turn to **play**? Tap again: music and pause back?
   - **D.** Tap the pill's **left** half (should disconnect), then its **right** half (should connect).
   - **E.** NAVI: does Home stay on screen (count 10 s)? Then MENU → BT again.
3. **Start the new BT page**: **Make copy** if it asks, then **Switch** and **Tap again** within 5 s. The car screen
   restarts (the Windows CE desktop flashes for a second: normal) and CE Probe hides by itself. Wait 10 s, MENU → BT,
   do A–E. Afterwards NAVI → Apps → CE Probe → **Next**.
   **Way back:** ignition off and on: the original car app starts as always.
4. **Finish**: **Exit**, ignition off. Bring the SD card to the computer with the video and what the CALL key did.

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
| Video in shows a black picture | That input has no signal: tap the next **Video source** on the right. |
| CE Probe tile says it is missing | Copy `CEProbe.exe` to the card root next to `GOCE.exe`. |
| Log says output folder is NOT writable | The card is full or write-protected: check the lock switch, free some space. |
| Screen looks frozen during Export | Big exports take minutes. Wait; the log line updates when it's done. |
| Want the old app back | Delete `GOCE.exe`, rename `GOCE_old.exe` to `GOCE.exe`. |
| Log says "starting GOCE_prev.exe instead" | The new `GOCE.exe` ended within 15 s twice: the previous build runs. Send `Home\log.txt` (old lines move to `log_old.txt` above 256 KB). The next start after the unit restarts tries the new build again. |
