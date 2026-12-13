# Brief: building a separate app for the RAV4 head unit

Paste this at the start of a new project. It describes the unit, how our launcher (**Home**) starts separate apps,
and the rules every app must follow. The source of truth is the public repo **github.com/umilan/wince-hizpo**
(Home, CE Probe, the toolchain, `docs/device.md`, `docs/apps.md`).

## The unit

- Car head unit (HIZPO / Saiyeeka) in a Toyota RAV4: **Windows CE 6.0**, MTK board, **ARM11 CPU**, built for
  **ARMv4T**. Screen **800 x 480**, resistive touch. No keyboard, no mouse.
- The car's own UI (`MTK_v1.exe`) runs full-screen and topmost and draws on an **OSD layer above every window**.
  The NAVI key starts `\SDMMC\GOCE.exe`. That is **Home**, our launcher; while it runs the car's layer is off.
- The SD card is `\SDMMC`. Our files live there; nothing is installed on the unit itself.
- Home's **Apps** tile lists our separate apps and starts them. Each app is its own exe, so Home stays small.

## How an app is installed and started

```
\SDMMC\Apps\<Folder>\
    <Name>.exe   the app
    app.txt      optional, UTF-8:  name=Trip computer / desc=fuel, distance / exe=Trip.exe / icon=icon.bmp
    icon.bmp     optional, 96 x 96, 24-bit BMP: a Phosphor (regular) icon, white FFFFFF on 202020 (`make icons` makes it)
```

1. Home starts the exe with no command line and hides.
2. The app shows a **full-screen `WS_EX_TOPMOST` popup window**.
3. Its **Home** button hides the app and posts `0x8002` to Home's window (class `CarHomeWnd`). Home comes back.
4. Every 100 ms the app checks the screen. If the car's screen came to the front (foreground window class `MtkGps`:
   MENU key, phone call, reversing camera) or Home is visible again, the app **hides**.
   - Why: a hidden-but-topmost window under the car's OSD would still take every tap meant for the car.
5. Single instance. A second start posts `0x8003` to the running copy (found by its window class) and ends. The running
   copy shows itself again.
6. Use Home's colours from `\SDMMC\Home\theme.txt`: lines `bg=RRGGBB`, `tile`, `btn`, `accent`, `text`, `light`,
   `dim`, `mute`, `icon`, `line`, `track`, ...

`apps/sdk/homeapp.h` does steps 2-6:

| Function | What it does |
|---|---|
| `ha_start(cls)` | once at start: 0 = the app already runs, just return from `entry()` |
| `ha_window` | creates the full-screen topmost window |
| `ha_tick` | call from a 100 ms `WM_TIMER`: hides the app when the car or Home takes the screen |
| `ha_home` | the app's Home button |
| `ha_show` | handle `0x8003`: show the app again |
| `ha_theme_load` | fills `HA.bg`, `HA.text`, ... from theme.txt |
| `ha_font`, `ha_fill`, `ha_tile`, `ha_text` | basic drawing |
| `ha_fonts`, `ha_top`, `ha_button`, `ha_stroke`, `ha_upper` | Home's fonts, top line, buttons, plain lines (check boxes), upper case |
| `ico(dc, ICO_x, box, cx, cy, fg, bg)` | an icon from the icon set (`apps/sdk/icons.h` + the app's generated `icons.gen.h`) |

`apps/template/template.c` is a complete app built this way. Start new apps from a copy of it.

## Toolchain (no Windows CE SDK)

- **Freestanding C, no C runtime.**
  - `clang --target=armv4t-none-eabi -marm`, linked with `ld.lld`.
  - `tools/build.py` packs the result into a CE PE: machine 0x01C0, subsystem 9, image base 0x10000, relocations.
  - Usage: `python3 tools/build.py app.c dist/App.exe`.
  - Needs `clang`, `ld.lld`, Python with `pyelftools` and `pefile`.
  - macOS: `brew install llvm lld`, `pip3 install pyelftools pefile`, then pass
    `CLANG=$(brew --prefix llvm)/bin/clang LLD=$(brew --prefix lld)/bin/ld.lld`.
- **Copy these files from wince-hizpo** into the new project, keeping the same relative paths:
  - `tools/build.py`
  - `apps/ceprobe/base.h`: types, runtime, dynamic APIs, strings, files, log
  - `apps/ceprobe/imports.h`
  - `apps/sdk/homeapp.h`, `apps/sdk/icons.h`
  - `apps/template/`: `template.c`, `app.txt`, `icon.bmp`, `icons.gen.h`, `imports.h` (a symlink to `../ceprobe/imports.h`)
  - for icons: `tools/icons.js`, `tools/icons.txt` (trim it to your app) and `third_party/phosphor/` (the SVGs
    and their MIT LICENSE); add more SVGs from the same set when you need them
- The program defines `int entry(HANDLE hInst, HANDLE hPrev, WCHAR *cmdline, int show)` in section `.text.entry`.
- **Imports:**
  - Static COREDLL imports are only those listed in `imports.h`. If one is missing on the unit, the app doesn't start at
    all. Don't add new static imports.
  - Everything else goes through the `DYNLIST` in `base.h`: `p_Name` pointers resolved at runtime by `resolve_apis()`.
    Every call must check the pointer for NULL.
- **Code rules:**
  - No floating point. Integer division works through the `__aeabi_*` helpers in `base.h`.
  - No unaligned 16/32-bit loads: read file data byte by byte (`rd16`/`rd32`), and keep DWORD buffers as DWORD arrays.
  - `wsprintfW` writes at most ~1024 characters and has no bounds check: never format several paths in one call.
  - Strings are UTF-16 (`-fshort-wchar`). Files written for people are UTF-8 (`fput`).
- **After each build**, check the instructions:
  `llvm-objdump -d build/obj_<Name>/prog.elf | grep -cE '\s(blx|clz|ldrd|strd)\s'` must print **0**.
  No VFP either.
- Useful system pieces on the unit:
  - GDI drawing: brushes, `RoundRect`, `DrawTextW` with the Tahoma font, `BitBlt` / `StretchBlt` from memory DCs.
  - `SHLoadDIBitmap`, which loads BMP only.
  - DirectShow, used for MP3/WMA/WAV playback (see wince-hizpo's `apps/home/music.c`).
  - Files with `CreateFileW` and friends; the registry (read only).

## UI style (look like Home)

Home's look is the owner's design. New apps copy it exactly. `homeapp.h` has the pieces: `ha_fonts`, `ha_top`,
`ha_button`, `ha_tile`, `ha_text`, `ha_upper`, `ico` (icons), and `HA.*` colours from Home's theme.

**Colours** (Home's default "Black" theme; always read them with `ha_theme_load`, the owner can pick another theme):

| Key | Black | Used for |
|---|---|---|
| `bg` | 000000 | every page background |
| `tile`, `btn` | 202020 | tiles, buttons, list highlight |
| `line` | 464646 | pressed fill, unlit ticks, thin separators |
| `track` | 1C1C1C | slider tracks |
| `text` | FFFFFF | main text, the clock, pressed / active things |
| `light` | C4C4C4 | button labels, second lines |
| `dim` | 8A8A8A | title line, quiet info, inactive tabs |
| `mute` | 6E6E6E | disabled / very quiet |
| `icon` | 808080 | icons at rest |
| `accent` | FFFFFF | selected tab, lit volume ticks (red / blue in other themes) |

**Screen layout** (800 x 480):
- **y 0-72: top line.** It only shows things; the unit ignores taps up here.
  - Left (x 22): the page title, upper case, 20 px bold, `dim`.
  - Middle: the clock, 26 px bold, `text`.
  - Right: the date or a status, 20 px bold, `dim`, right-aligned.
- **y 72-118: tab row** (optional, for apps with sections).
  - Equal-width text tabs, 19 px bold, upper case.
  - The current tab is `accent`, the others `dim`.
  - No boxes and no underline.
- **y 124-404: content.**
- **Bottom row:**
  - Buttons from y 360 to 416, 12 px margins and gaps, equal widths.
  - **Home is the leftmost**, then the page's actions.
- Home's car-volume strip runs along the very bottom (y ~437). Apps leave the bottom 56 px free, or draw nothing there.

**Text:**
- Tahoma, bold almost everywhere.
- Upper case for titles, button labels, tile titles and the big line. Mixed case for list items and descriptions.
- Sizes:

| Size | Used for |
|---|---|
| 58 px | the one big line of a page (a value, a song) |
| 42 px | the big line when 58 px doesn't fit |
| 32 px | the line under the big line (`light`) |
| 20 px | top line, sheet options |
| 19 px | buttons, tabs, tile titles |
| 17 px | info line, tile second lines, list notes |

- Too long: shrink the big line once (58 to 42 px), then end with an ellipsis. Never wrap button labels.

**Controls** (all owner-drawn; no Windows buttons, list boxes or message boxes):
- **Button:**
  - Rounded rectangle, radius 10, `btn` fill, no border; label upper case, `light`.
  - Pressed: `line` fill, white label.
  - "On" (a toggle that is active): white label.
  - Act on release over the same button.
- **Tile:**
  - Radius 12, `tile` fill, no border.
  - Icon centred in the upper part (72-96 px) in `text` (full white), title 19 px upper case `dim`, second line 17 px `mute`;
    while pressed: `line` fill, title `text`, second line `light`.
  - Grids use 12 px gaps: 4 or 5 columns, 2 rows.
- **Icons: one set, Phosphor, regular weight** (phosphoricons.com, MIT): no other set, no other weight (no fill,
  duotone, bold...) and no hand-drawn icons, so every app looks the same. Browse it at https://phosphoricons.com.
  - How: copy the icon's SVG from the npm package `@phosphor-icons/core` (`assets/regular/<name>.svg`) to
    `third_party/phosphor/regular/`, add a line to `tools/icons.txt` (`app  NAME  phosphor-name  box sizes`), run `make icons` (Node + Playwright render them into the app's
    `icons.gen.h` as 4-bit alpha), then `ico(dc, ICO_NAME, box, cx, cy, fg, bg)` from `apps/sdk/icons.h`.
  - Box sizes (the glyph is about 13/16 of the box): **96** tiles, **72** Apps-grid icons and big player tiles,
    **48** icon rows on a page (player controls, - / +), **36** the bottom strip, **24** small marks in the top line,
    **120** one big hero icon (Navigation's next turn).
  - `bg` must be the colour under the icon (it is drawn as one block mixed from `bg` to `fg`): the page (`bg`), a tile
    (`tile`, `line` while pressed) or a button (`btn`).
  - Grey (`icon`) at rest; **pure white (`text`) while pressed or while the thing it stands for is on** (mute active,
    list open). Tile icons: `icon`, white while pressed.
  - Icon rows: 5 icons evenly spread (x 58, 220, 400, 580, 742), each taking taps ±62 px wide and ±40 px high.
  - The font has no symbol glyphs, so never use characters as icons.
  - Check boxes are controls, not icons: a 22 px box drawn with `ha_stroke`, filled with `accent` when on.
- **Lists:**
  - Rows 46 px (dense) or 64 px (with a second column), text 20 px bold `light`, a right-aligned `dim` column.
  - The current or playing row: `tile` fill and white text.
  - Scroll by dragging (no scroll buttons needed), with a thin `line`-coloured bar at the right edge.
- **Menus ("sheets"):**
  - Black over the whole screen, option tiles from x 43 to w-43 starting at y 76.
  - Radius 8, `btn` fill, label 20 px bold `dim` (white while pressed).
  - The options and a final **Cancel** text row (white, no tile) share the height evenly, 8 px apart.
  - 1 column up to 4 options, 2 columns above that.
  - Options with a check box show a small box filled with `accent` when on.
- **Messages:**
  - No pop-ups. A one-line message replaces the info line (17 px, white) for about 6 s, then the line goes back to its
    normal `dim` text.
  - Errors also go to `log.txt`.
- **Images:**
  - 24-bit BMP only (`SHLoadDIBitmap`), on a black background, rounded corners drawn into the picture.
  - The app's `icon.bmp` (96 x 96) for Home's Apps grid comes from the same icon set (`bmp:` lines in `tools/icons.txt`).
- **Drawing:** paint the whole page into a memory bitmap, then one `BitBlt`. Taps show a pressed state at once.

## Safety rules (never break these)

- **Passive only:**
  - Never write to serial ports or send anything to the car's MCU.
  - Never send `DeviceIoControl` codes to drivers.
  - Never send key codes to the car app.
  - The owner may ask for one of these explicitly, for one specific action.
- Don't write outside the SD card. Before overwriting any device file, copy the original to a backup folder on the card.
- Don't change the car's own programs. Patches only ever go to copies.
- Bluetooth: no commands without the owner's OK. Never log phone names or numbers.
- Keep the app's files in its own folder (`\SDMMC\Apps\<Folder>\`): settings, `log.txt`. Flush the log after every
  line, because the unit can lose power at any moment.

## Testing and deploying

- There is no emulator for this. Builds run on the host; the real test is in the car. Always say clearly what was
  only built and what still needs a run on the unit, and log enough to `log.txt` to learn from one drive.
- The owner's car SD card mounts on the Mac as `/Volumes/2GB`. Never touch `/Volumes/SD`, which is a different card.
- On the car card, **add only**:
  - Never delete or move anything already there.
  - Copy the app folder to `Apps/<Folder>/` on the card, then eject.
  - On the unit: NAVI, then MENU, then Apps, then **Rescan**, then the tile.
- Replacing an app's exe: copy the old one to a backup first.

## Working with the owner

- End every reply with the sentence "DONE".
- Commit and push only when asked. Never commit device dumps, photos from the car, or third-party logos to a public repo.
