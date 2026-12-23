# Roadmap: what the owner wants the unit to do

The owner's wish list, with how feasible each item looks after the first CE Probe run
(`device.md` §1, §3, §5, §11). Feasibility: **ready** (exists in CE Probe) · **doable** (known APIs,
no unknowns) · **needs RE** (depends on reverse engineering a car program or the MCU) · **unknown**.

## Status (Dec 7 2026)

- Dec 23: **Home v0.62**: the second Dec 23 run (v0.61): the car's Calibration works until ignition off (values in
  device.md, Screen). Navigation tapped 4 times while its map loaded: two copies, both hidden (the car took the screen);
  Home saw no visible window. Now: our apps start only once (a named mutex in apps/sdk/homeapp.h), Home asks a hidden
  app window to show itself, and a tap on a running app shows it instead of starting another copy.
  Also (owner's OK, Dec 23): Touch test > **Keep calibration**, shown once the car's Calibration changed the value:
  `RegFlushKey(HKEY_LOCAL_MACHINE)` writes the registry (with the new CalibrationData) to the unit's flash. Not run yet.
- Dec 23: **Home v0.61**: the Dec 23 run (v0.56): the volume sheet stays up ~700 ms with Close, ~300 ms with At once
  (Minimize did nothing). At once is the default now (settings key vsheet=, Home and the apps), Minimize removed.
  Carries v0.60's touch-calibration logging for the safer plan: one trip to see the values, then the keep button.
- Dec 23: **Home v0.60**: the owner found that the car's Setup > Calibration makes the top row reachable until ignition
  off. Home logs the system calibration (HKLM\HARDWARE\DEVICEMAP\TOUCH CalibrationData) at start and when it changes,
  and its own correction (and the apps') turns off while another one is active. Test guide step. Next: keep it (owner's OK).
- Dec 23: **Home v0.59**: the BT page's Bluetooth icon goes straight to the car's screens, no sheet (owner). The car's BT
  screen key is still unknown, so it lands on the car's main menu (BT is one tap there).
- Dec 23: **Home v0.58**: Apps: no Menu button (the strip's < goes back), Up / Down as caret icons; Settings: the Menu /
  Close Home row removed (owner).
- Dec 23: **Home v0.57**: the bottom strip's left button is a back chevron < on every page (was a house; owner). **Drum Seq
  v1.1.0**: play / stop, clear and - BPM + moved into the bottom bar with the car volume (owner); the grid moved up.
- Dec 23: **Home v0.56**: the car's volume sheet still shows for about a second (owner, Dec 23). Test: Settings > Volume sheet
  gets *At once* (the count written during the slide-in, no 800 ms wait); Home checks the sheet every 30 ms (was 100 ms)
  and logs how long it stayed up in each mode ("gone after N ms"). Test guide: Volume sheet, PINs, Radio with antenna.
- Dec 22: **Home v0.55**: the Dec 22 run (v0.54): radio tuning works (live frequency read; Rádio Slovensko 96.60 reached
  after 1 seek, no antenna). Settings now shows the PINs: Bluetooth (live from the car, 0000) and Factory settings 5839.
- Dec 21: **Home v0.54**: the second Dec 21 run (v0.53): apps open without NAVI (Home stepped aside 301 ms after the
  window came up) and Explorer works. Radio: every key logged showed the read frequency never moving (9045) while the
  car's display text moved to 98.95: Home read the stored frequency. v0.54 reads the live one (display digits at +0x49).
- Dec 21: **Home v0.53**: the Dec 21 run (v0.52): Total Commander, XnView, Navit, Task manager found (EnumWindows) and
  shown. But every app opened under the car's main menu until NAVI: Home hid at once and in the second before the app's
  window existed the car took the screen back. Home now stays up ("Starting ...") until the started process has a visible
  window, then steps aside (6 s at most). Explorer tile: EnumWindows, one start per 15 s. Radio: every tuning key and
  its result logged. Test guide: apps without NAVI, Explorer, radio.
- Dec 20: **Home v0.52**: the Dec 20 car run (v0.51 lab) found the cause: the desktop child list shows 1 of 21 windows,
  EnumWindows shows all, Total Commander's `CECMD` window with the started pid. Home now lists windows with EnumWindows,
  takes only windows of the started process and never moves the car's windows (the v0.51 lab had moved MtkGps). Drum Seq,
  Menu icon, NAVI / car screens: work. Radio tuning: gave up tuning to 93.8 (stuck at 87.5), still open.
- Dec 19: **Home v0.51**: one car visit for everything untested. Tools > Test guide step 2 opens the **Window lab**: 3
  automatic 12 s trials with Total Commander (Home hides / Home stays under it / Home steps back), five ways to find its
  window at once (desktop child list, z-order from Home, EnumWindows, foreground, class names), full window lists in the
  log, Seen / Not seen answers to tests.txt. The Test guide now lists only untried things: lab, Apps programs, Drum Seq,
  Menu icon, radio tuning, NAVI / car screens. EnumWindows added to DYNLIST (all apps rebuilt).
- Dec 19: **Home v0.50**: the Dec 19 car log (v0.48): the CreateProcess id and the process-list id are the same, yet no
  window with that id is ever listed. Home now remembers which processes had windows before a start and takes the largest
  new visible, non-topmost window of a new process; on a miss it logs every top-level window (class, pid). Wait: 20 s.
- Dec 19: **Home v0.49**: the Menu icon (bottom left on the player pages) uses the same colours as the - and + icons.
- Dec 18: **Home v0.48**: the Dec 18 car log showed v0.46 never found a started program's window (no window carried the
  CreateProcess id, not even Navigation's), so Total Commander etc. stayed under the car. Windows are now matched by the
  id from the process list (by exe name) too; the log shows both ids. Needs a car run.
- Dec 18: **Home v0.47**: the player pages (BT, Radio, CD, AUX, SD, Video in) lose the MENU text tab; Menu is an icon
  (dots, as the Apps tile) leftmost in the volume row, like the back arrow on the Menu page (owner's photos).
- Dec 17 car run (2GB card): **Home v0.45 starts** and Drum Seq, Navigation, Files, CE Probe, the volume sheet (timer
  and button) work. Total Commander, Task manager and XnView never showed: their ordinary windows stay under the car's
  full-screen topmost window (black screen; NAVI flipped between car menu and black). Home quit at 13:06 after an
  outside WM_CLOSE. **Home v0.46**: after starting a program Home finds its window, logs it and raises it above the
  car (topmost, foreground; 4 s of taking it back from the car), lowers it again when Home or the car take the
  screen, raises the same window on the next tap instead of a second copy; WM_CLOSE from others is logged and
  ignored. Test guide step "Other programs over the car". Needs a car run.
- Dec 15: **Home v0.45** fixes the start: v0.38–v0.44 died on the unit right after the start line (2GB card log:
  three starts, then the start guard ran GOCE_prev v0.32). Cause: `write_theme()` ran before `build_theme()` and wrote the
  theme name through a NULL pointer; the preview reads address 0 as zeros, the unit faults. Also: `fput(NULL)` is a
  no-op now, and a "Window up, first page drawn" log line brackets the next start problem.
- Owner's focus: **the car's own BT screen** in their design (Frame 23 / 24: tile tabs, BLUETOOTH header, green /
  red link pill, prev / play / next pills, black background). Done by patching a *copy* of `MTK_v1.exe` +
  `TgaOsd.bin` that CE Probe starts instead of the ROM car app until the next power-off. Not interested in
  wallpapers or networking (3G stick / Wi-Fi dongle pages exist in Setup; no adapter driver seen; dropped).
- Works on the unit: the patched copy starts (one car app), header / tabs / media pills draw, prev / play / next
  work with pressed pictures. Dec 8–9: media works after the switch, but the pill stayed red (even after a reconnect).
  Cause found in the code (Dec 9): the copy waited for good at the start-up step that starts its own BtServer.exe, so it
  never took the phone state. Fixed in the copy, plus a play / pause picture from BtServer's play status: next run.
- Dec 9: **Home v0.5 car-volume strip** on every page (level read from the car app, −/+ and drag send the car's own
  volume keys into its key buffer; owner's OK). Pages moved up to make room. Needs a device run.
- Dec 9: **Home v0.6 Phone page** (owner's design, Frame "custom BT app"): our own BT screen instead of patching the
  car's. Reads the car app's BT data (state, phone / unit name and PIN, song, contacts, call lists) and sends
  play / pause / prev / next, dial, connect / disconnect, contacts download to BtServer the way the car app does.
  Tabs moved to the bottom bar (no taps in the top strip). v0.7: Keypad tab and a call view (answer / reject /
  hang up / mic / audio / tones). Not possible: SMS (BtServer has no messaging calls). Needs a device run.
- Dec 10: **Home v0.10 Media page** is the start page (owner's photo of v0.9): BT music with a source row
  (BT, SD, Radio, CD, USB, AUX, Video), no volume strip there; calls / contacts / keypad / device moved to the Phone
  page; Music tile gone (SD player is the SD source, now with Repeat). Car sources go through the car's own key
  codes (device.md §12). Needs a device run.
- Dec 13: **Home v0.41**: icons switched to **Phosphor, regular weight** (MIT; owner's pick from a 13-set comparison of
  the Menu) in Home, Navigation (turn arrows, roundabout as a circular arrow + exit number) and the template, plus
  the app icon.bmp files. The handoff (app-project-brief.md, apps.md, CLAUDE.md) names Phosphor regular as the one set.
- Dec 13: **Home v0.42**: tiles (Menu, Tools, Apps) draw the icon full white and the name / second line dimmed
  (`dim` / `mute`); app icon.bmp files are white on 202020. Handoff updated.
- Dec 13: **Files** app (`Apps\Files`, apps/files): touch file browser (64 px rows, drag to scroll), picture viewer
  (imaging.dll; Prev / Next, swipe), text viewer, info page; videos / music / PDFs open in TCPMP (HPC Media Player
  1.05) / PocketXpdf. **Total Commander 2.51** for the card. Third-party apps come from `tools/extras.py` (hash-checked
  downloads, CABs unpacked by `tools/cabx.py`), not the repo. Home v0.43: Test guide step for them. Preview-tested
  (Files); the car run is pending.
- Dec 13: **Home v0.44**: the car's volume sheet closes right after it appears while Home is up (owner's OK): Home
  sets the car's own sheet countdown to its end (Settings > Volume sheet: Normal / Close / Minimize; Minimize taps the
  sheet's minimize button instead). Test guide step. Needs a device run.
- Dec 13: owner's "NO NAME" card scanned (read-only): **Foxit Reader**, **XnView Pocket**, **ITaskMgr** packaged as Apps
  (`tools/mioapps.py`); Files opens PDFs in Foxit when it is there. AutoKit (Carlinkit CarPlay / Android Auto dongle)
  fits the unit too, needs the dongle. iGO Primo there: licence files not genuine, not set up.
- Dec 13: **Drums** (`apps/drums`, `\SDMMC\Apps\Drums\`): 4-track 16-step drum sequencer (BD, SD, open / closed
  hi-hat), tempo slider 60–200 BPM and Clear on top, drums synthesised in code, waveOut 22050 Hz from an audio thread;
  pattern kept in `pattern.txt`. Checked in the preview (silent there) and the sounds rendered on the host; needs a
  device run (sound, timing, playhead).
- Dec 14: **Drum Seq v1.0.0**: the owner's layout (text buttons PLAY / − BPM + / CLEAR, BD SD CH OH grid with an
  outlined playhead, Home's car-volume strip at the bottom via the new `apps/sdk/carvol.h`). Needs a device run.
  Tap a track name to mute / unmute it (name and steps go dark; `mute=` in pattern.txt).
- Dec 13: **Home v0.40**: Tools has a **Test guide** (what to try after a build, one screen a step, Open / Works /
  Problem, results and automatic checks in `Home\tests.txt`) and a **Log** page; Tools is 5 x 2 tiles. CE Probe's
  Guide keeps only the car-app copy step and points to Home's Test guide.
- Dec 13: **Home v0.39**: every icon in Home, Navigation and the template comes from one set, Material Symbols
  Rounded (outlined, weight 400): tiles, player controls, the bottom strip, the turn arrows, the app icons. Rendered at
  build time (`make icons`), drawn anti-aliased in the theme's colours. Preview-checked; needs a look on the unit.
- Dec 13: **Home v0.38 Menu**: Media first (Media, Navigation, Video in / Apps, Tools, Settings), no second lines on
  the tiles; on the Menu the strip's house is a ‹ back to the Media page (owner's mock-up).
- Dec 13: **Home v0.38 colours**: the five fixed themes are replaced by a background tint (7), an accent (9) and a
  "Tint text" check box in Settings (owner's request); the theme is built from them (settings.txt tint= / accent= /
  tinttext=, old theme= converted).
- Dec 13: **Navigation**: arrival within 60 m (road or straight line), GPS jumps the speed can't explain ignored (up
  to 3 fixes), taps through Home's touch calibration (also in the app kit / Template). Home: when radio tuning gives
  up, the log has the record, band, source and key state plus one more raw dump. Needs a device run.
- Dec 13: **Home v0.38**: new bottom strip on every page outside the Media player (owner's design): Home icon, car
  volume (- ticks +), now playing (source over artist / song or station) between previous / next; tapping it opens
  that source's player tab. The Tools page lost its Menu button (the strip's Home icon is the leftmost). A second
  style, Compact (owner's second mock-up: house - + VOL 23% BT artist song prev next on one line), in Settings (strip=).
  Phone moved to the Tools page too; the Menu is Navigation, Media, Video in / Apps, Tools, Settings.
- Dec 13: **Home v0.38**: radio tuning fixed: the car takes its radio keys only on its radio screen (v0.36 run: stuck at
  87.50). Tuning, scanning and the seek / step / preset buttons open the car's radio screen, send the keys, then NAVI
  back. The preview's simulated car now ignores radio keys off the radio screen too. Needs a device run.
- Dec 13: **Home v0.37**: Menu tile **Tools** (owner's request): Calibrate (touch, new), Touch test, CE Probe, Clock, Car UI,
  Desktop, Explorer (the old Windows sheet). The Menu is now Navigation, Media, Phone, Video in / Apps, Tools, Settings.
  The Navigation tile starts our Navigation app (Apps\Navigation); Navit is a tile on the Apps page. Touch calibration: five taps give a
  piecewise-linear correction per axis that Home applies to every tap (settings.txt calx= / caly=); with it the top strip
  is reachable in Home (buttons there come later, after a device check). Needs a device run.
- Dec 13: **Home v0.36**: CE Probe moved from the Menu to the Apps page (a tile with the magnifier); the Menu's bottom
  row is Apps, Settings, Car UI, Windows.
- Dec 13: **Home v0.35**: the AV tab is out of the player tabs (MENU BT RADIO CD AUX SD); the video input is the Menu's
  Video in tile, its page has MENU where the tabs were.
- Dec 13: **Home v0.34**: also on AM (the unit was on AM 522 kHz in the Dec 13 log, the reason the list was missing):
  the list screen shows "AM 522 kHz", and a tapped station switches the car to FM (band key) and tunes it.
- Dec 13: **Home v0.33**: the Radio page is always the station-list screen (owner's design), also while the car is on another
  source or its radio data is missing (before: a bare "Radio is off" page without the list or the list icon).
- Dec 13: **Navigation app** (docs/nav.md): own OSM map, guidance to Trnavská 47, preview-tested.
- Dec 12: **Home v0.32**: separate apps: `\SDMMC\Apps\<folder>\` (exe, app.txt, icon.bmp) as a tile grid on Apps (All .exe:
  every exe), WM_HOMESHOW (0x8002) brings Home back, `Home\theme.txt` for the apps; `apps/sdk/homeapp.h` + `apps/template/`.
- Dec 12: **Home v0.31**: Menu tile **Windows** (sheet: Windows desktop, File explorer, Touch test). Experimental: brings
  explorer.exe's window to the front / starts `fexplore.exe` or `explorer.exe \`, logs every explorer window. Needs a unit run.
- Dec 12: **Home v0.30**: start guard (two starts that die within 15 s: `Home\GOCE_prev.exe` starts instead), log.txt
  moved to log_old.txt above 256 KB, "Home ended normally" line; home.c split into one file per page (same code).
- Dec 12: **Home v0.29**: the list icon (SD and radio players) is pure white while the list is open.
- Dec 12: **Home v0.28**: station logos drawn 1:1 (96 x 96 BMPs, rounded corners made by `tools/radio_logos.py`);
  Rádio Viva (93.3 / 94.9 / 101.1) known for scans. The owner's logo files go on the card, not into this repo.
- Dec 12: **Home v0.27**: sheet rows and Cancel share the screen height evenly (2 options: a third each).
- Dec 12: **Home v0.26**: menu sheets in the owner's design: full black screen, dark grey option tiles (one column up
  to four options, two columns above), Cancel under them.
- Dec 12: **Home v0.25**: new Radio page (owner's design): Home's own FM station list (owner's Bratislava list +
  Vienna: Ö1, Ö3, FM4, Radio Wien, Kronehit), tuned closed loop with the car's preset / seek / step keys; settings
  sheet: scan the band into the list, reset to the default list, AM / FM, traffic info (RDS on / off key), car radio
  screen; station logos from `\SDMMC\Home\Radio\*.bmp` (`tools/radio_logos.py`). Needs a device run: the radio
  object fields, the step size and how fast the car takes seek keys are not checked on the unit yet.
- Dec 12: **Home v0.24**: new SD player (owner's design): previous / mute / play-pause / list / next, no position
  bar, shuffle or repeat buttons; the list icon toggles a song list on the right. Fixed: "next" after picking a song
  went back to the previous one in the list.
- Dec 12: **Home v0.23**: CD page too.
- Dec 12: **Home v0.22**: SD and AUX pages without the second description line.
- Dec 12: **Home v0.21**: new AV page: the picture starts by itself in the box on the left, five **Video source**
  buttons on the right; tap the picture for full screen, tap again to come back (box restarts); hold the box 2 s
  for the next box size. Needs a device run.
- Dec 12: **Home v0.20**: buttons and tiles dark grey without borders; the BT page's settings icon opens a sheet with
  the car's screens (Default BT screen, Main menu; the car's BT-screen key is not known yet, both send MENU 0x511).
- Dec 12: **Home v0.19: one style for the whole app** (the BT page's black look: top line, outlined buttons and tiles,
  tick volume bar) and every colour from the theme's named slots (bg, panel, tile, btn, accent, text, light, dim, mute,
  icon, line, track). Five themes in that style.
- Dec 12: **Home v0.18 own Radio, CD and AUX pages**, and SD / AV redone in the BT page's black style (one frame for
  every source). Radio: frequency, band, six presets (tap / hold to store), seek, step, scan, all with the car's own keys;
  source and band changes show the car's screen briefly, then NAVI brings Home back. CD next / previous keys are a
  guess. Needs a device run.
- Dec 12: **Home v0.17 Touch test** tile on the menu: touches drawn where they land, nine targets with the offset,
  top-strip counter, points per second. Needs a device run.
- Dec 12: **Home v0.16 box size test** on the Video page (no picture showed in the 368 × 272 box on Dec 10): five
  sizes, each through its own patched copy. Needs a device run.
- Dec 10: **Home v0.12 BT screen in the owner's design** (black, text tabs HOME BT RADIO CD AUX SD AV, big song /
  artist, outline icons, tick-bar volume, car mute key 0x712). Tabs sit at y 72+ (the design had them at ~71, in the
  dead strip). USB left out as in the design (still in the code). Needs a device run.
- Unit facts learned the hard way (device.md): the car UI is on an OSD layer above all windows, so our topmost
  windows must step aside when the car takes the foreground; the car watches the `GOCE.exe` it starts for NAVI;
  its title bar is opaque down to y ≈ 72; its volume popup covers y ≈ 342–460.

## Big picture

The car UI (`MTK_v1.exe`) and its graphics live in ROM (`\Windows`), which can't be written, so
restyling the original UI in place is unlikely. The realistic route is **our own full-screen app
suite on the SD card**, started with NAVI: a launcher + pages below, with our own themes. The car
app keeps running underneath for what only it can do (radio, MCU, camera switching) until we learn
its interfaces.

## Items

| Feature | Feasibility | Notes |
|---|---|---|
| System info: full report, I/O tester | **ready** | CE Probe Info / I/O / Tests |
| System info: update | see Updater | |
| File browser, Total Commander style / easy copy to SD | **doable** | CE Probe Files has copy/paste/To SD; a two-pane view is UI work |
| Mic tester: level meter, record + playback | **doable** (record + playback **ready**) | `waveIn` works (peak ~9–11k); live meter is UI work. Only 1 input device: internal vs external mic switching is probably MCU-controlled (**needs RE**) |
| Wi-Fi connect page (own UI) | **unknown** | WZC (`WZCSVC.dll`) and NDIS exist, but no Wi-Fi adapter driver was seen. BT dial-up / tethering pieces exist (`autoras`, `PPP`, `TAPI`, `APN.ini`) |
| Music player: SD files | **ready** (Home v0.3 Music, needs a device run) | MP3 / WMA / WAV anywhere on the card, grouped by folder; play/pause, prev/next, seek bar, volume, shuffle, next song automatically; keeps playing in the background. DirectShow (`quartz.dll` Filter Graph, MPEG-1 Layer-3 and WMAudio decoders are registered) |
| Music player: BT media + now-playing | **needs RE** (mostly done) | command slot and Play/Pause/Next/Prev codes, play status (length, position, AVRCP state) and the ID3 block found in `BT_MAP` (device.md §12–13) |
| Music player: switch radio / BT / CD / SD in one app | **started** (tabs in Home's Music page) | SD plays in Home; the Bluetooth and Radio tabs open the car's own screens (and pause SD music) until their controls are known. Radio tuner is not a CE driver (switched through the MCU, YC801): **needs RE**. Still to see on the unit: whether SD music mixes with the car's current source or the car must be on a "navi audio" source |
| Video input preview (keep music playing) | **started** (Home v0.2 full screen, v0.8 picture in a box on the page, v0.9 Snapshot to BMP; needs a device run) | starts the ROM's own video-only demo `tvd_service.exe` (device.md §13), so audio isn't switched; input port 0..4 chosen on the page; the box comes from a patched copy on the card (one instruction: a destination rectangle for the overlay) |
| Navigation on OpenStreetMap, "take me home" | **doable** | GPS NMEA on COM1/COM2 @ 4800 confirmed. Navit 0.5.8 for WinCE + Slovakia map prepared for `\SDMMC\Navit\` (docs/navit.md); Home's Navigation tile starts it. **Our own app** (docs/nav.md): OSM map + the route to Trnavská 47 precomputed, turn by turn, in `\SDMMC\Apps\Navigation\` (preview-tested) |
| Dialer: dial a number, keypad tones during a call | **needs RE** (commands known) | `BtServer` commands 9 = dial (number in the parameters), 10 = DTMF; sent through the shared-memory command slot (device.md §13). Still open: the number format and how the slot is handed over (sequence / mutex) |
| Dialer: incoming call with caller ID (number + name), Accept / Reject | **needs RE** | 8 = answer, 11 = reject / hang up. Call state and caller number are kept by `BtServer` (`BZ_GetCallStatus`, `BZ_GetCallTelNum`); where they land in `BT_MAP` comes from the CE Probe *Bluetooth memory* snapshots. Name = number looked up in the synced phonebook |
| Dialer: in-call screen with call timer, End call | **doable** once call state is readable | timer is ours (from the state change); End = command 11 |
| Dialer: keep the call on the phone's speaker | **needs RE** (command known) | command 12 toggles call audio between car and phone (`BZ_SetAudioOutput`); 13 = mic mute |
| Dialer: recent calls, tap a row to call back | **needs RE** | phonebook / call lists come over PBAP (`BZ_PBMGR*`, paths for contacts, incoming, outgoing, missed); location in `BT_MAP` from the snapshots |
| Dialer: search in contacts | **needs RE** | same phonebook records as above; search itself is our UI |
| Navigation: data from BT / phone | **unknown** | needs a BT data link (SPP/PAN) from the phone |
| OBD2 data | **doable if** a BT ELM327 adapter pairs as a serial port | depends on the BlueCastle stack exposing SPP as a COM port |
| Tyre pressure | **unknown** | depends on which TPMS receiver (USB / serial / BT) |
| HW buttons (knob, next/prev) for own functions | **unknown** | Guide step 4 (keys test) answers it: keys that reach our window can be mapped; MCU-only keys need RE. Drivers: `adckey.dll`, `knob.dll` |
| Updater: new app from the repo link | **doable, with a catch** | needs a network (BT tethering or Wi-Fi). CE 6 `wininet` can't do modern TLS (GitHub needs TLS 1.2): download via a plain-HTTP mirror or our own small server |
| Web browser + own bookmarks (FTP sync) | **doable, limited** | Opera is registered (`HKLM\Software\Opera`), IE components (`shdocvw`) present; old TLS limits modern sites |
| Launcher of other apps | **ready** (Home v0.1, needs a device run) | Home's Apps tile lists every `.exe` on the SD card and starts it; Home steps aside for 8 s so the car app's NAVI re-launch doesn't cover it |
| Which apps can go on the SD | — | Windows CE 5/6 programs for ARM (ARMV4/ARMV4I), GUI subsystem 9; not Windows Mobile-only or x86/MIPS builds; .NET CF apps only if the runtime is installed (not seen yet) |
| Solitaire, Doom | **doable** | existing CE ARM ports run from the launcher |
| Own small apps: big clock, stopwatch, timer | **ready** (Home v0.4: one Clock page with tabs) | Big clock with seconds + date; stopwatch with laps; timer with presets, comes to the front + flashes + beeps when done |
| Settings: HW button mapping (panel + steering wheel) | depends on the keys test | see HW buttons |
| Car UI: blank or swap the music screen picture (#2890) | **built, not run** | CE Probe Guide step 7 makes the patched copy on the SD card and runs it instead of the ROM car app until the next power-off (device.md §12). Custom picture next: an edited `TgaOsd.bin` next to the copy |
| Settings: own themes, button placement, navigation, backgrounds | **started** (car home wallpaper from SD works, Dec 7): 5 colour themes (incl. high-contrast black) + 12/24 h clock in Home | themes for our launcher/pages; the original car UI stays as it is (ROM) |

## Suggested order

1. ~~Next car run (Guide page): Full RE pack with `MTK_v1.exe` + file list, touch edge, keys test.~~ done (2nd run)
1. ~~Car settings / files run~~ done Dec 7: Factory Settings PIN 5839, wallpaper from SD works (owner doesn't
   want one), car files copied, two full sets of Bluetooth memory snapshots (8 each) on the 2 GB card.
1. **Now (owner's priority): the original car BT screen restyled** (`tools/btmod.py`, device.md §12 "One BT page
   mod"). Next car run = Guide (sd-card-guide §4b): pill green and name / PIN after the switch (start-up step fix),
   play button turns to pause while playing, pill halves, Home after NAVI, CALL key. Open: the design's BACK tile; the
   car's top bar is restyled black (pictures only), its buttons not moved. Owner wants a quicker way into BT (no BT key): Home tile or
   "NAVI opens BT" option, not decided.
2. ~~Launcher shell with themes + stopwatch/timer + start Navit / Doom / other SD apps.~~ **Home v0.1** (`apps/home`), waiting for its first device run.
3. Mic level meter, SD music player, two-pane file manager.
4. Button mapping (if keys reach us), then network: BT tethering → updater, browser.
5. RE track: `BtServer.exe` (now playing, **dialer**), MCU protocol (radio / sources), only with the owner's OK.
   Dialer + BT music: next car run uses CE Probe *RE tools → Bluetooth memory* (read-only snapshots while
   playing music and making a call); from those we build Home's Phone page: first read-only (call state,
   caller ID, call lists), then the buttons (commands), after the owner's OK on a first test call.
