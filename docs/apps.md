# Separate apps (started from Home)

Home (`\SDMMC\GOCE.exe`) stays small; other features ship as **their own exes** that Home lists and starts.
For a new project that builds such an app, hand it [app-project-brief.md](app-project-brief.md).

## On the SD card

```
\SDMMC\Apps\<Folder>\
    <Name>.exe      the app (any name)
    app.txt         optional, UTF-8, key=value lines
    icon.bmp        optional, 96 x 96, 24-bit BMP; ours: a Phosphor (regular) icon, FFFFFF on 202020 (`make icons`)
    ...             anything else the app needs (its settings, log.txt, data)
```

`app.txt` keys (all optional):

| Key | Meaning | Default |
|---|---|---|
| `name` | tile title (up to 31 characters) | the folder name |
| `desc` | second line on the tile (up to 39) | none |
| `exe` | the exe to start, file name in the folder | the first `*.exe` in the folder |
| `icon` | the icon, file name in the folder | `icon.bmp`; missing: a tile with the first letter |

Home's **Apps** tile shows these as a grid, plus **CE Probe** (`\CEProbe.exe` at the card root, magnifier icon) (4 x 2 a page, **Up** / **Down**); **All .exe** lists every exe on the card
instead (Navit, games, ...). **Rescan** after copying a new app. Home logs each app it finds (`Home\log.txt`, `App: ...`).

## What Home does, what the app must do

1. Tap a tile: Home starts the exe (no command line) and hides. For 8 s it ignores NAVI re-launches (the car may
   re-start GOCE.exe once), so the app gets the screen.
2. The app shows a **full-screen `WS_EX_TOPMOST` window** (the car app is full-screen and topmost too).
3. The app's **Home** button (leftmost on its bottom row) hides the app and posts `WM_HOMESHOW` (`0x8002`) to Home's
   window (class `CarHomeWnd`): Home shows its Apps page at once.
4. While running, every 100 ms (`ha_tick`): when the car's screen came to the front (MENU, a call, the reversing
   camera: foreground class `MtkGps`) or Home is visible again (NAVI), the app **hides**. A hidden-but-topmost window
   would stay under the car's OSD layer and take the taps meant for the car.
5. Taps: decode mouse messages with `ha_touch(lp, &x, &y)`: it applies Home's touch calibration (Tools > Calibrate,
   `calx=` / `caly=` in `\SDMMC\Home\settings.txt`, loaded by `ha_theme_load`), so taps land where the finger was.
6. Started again while it runs (tile tapped again): the new copy posts `0x8003` to the running one (found by its window
   class) and ends; the running one shows itself (`ha_show`). Apps keep running hidden until the unit powers off,
   unless they end themselves.
6. Colours: `\SDMMC\Home\theme.txt` holds Home's current theme (`name=`, then `bg`, `panel`, `tile`, `btn`, `accent`,
   `on_accent`, `text`, `light`, `dim`, `mute`, `icon`, `line`, `track` as `RRGGBB`). Home writes it at start and on
   every theme change; `ha_theme_load` reads it (Black if missing).

All of this is in `apps/sdk/homeapp.h`; `apps/template/` is a complete app using it (`make` builds `dist/Template.exe`).

## Icons: one set for every app

All our apps (Home, Navigation, the template, new ones) use **Phosphor, regular weight** (phosphoricons.com, MIT;
the owner's choice, Dec 13) and nothing else: no hand-drawn icons, no second set, no other weight.
- `tools/icons.txt` lists, per app, each icon (C name, Phosphor name, box sizes). `make icons` (`tools/icons.js`,
  Node + Playwright's Chromium) renders the SVGs from `third_party/phosphor/regular/` into the app's
  `icons.gen.h` as 4-bit alpha masks cut to their ink, and writes the `icon.bmp` files (`bmp:` lines). The output is
  committed, so a normal `make` needs no Node.
- `apps/sdk/icons.h` draws them: `ico(dc, ICO_NAME, box, cx, cy, fg, bg)`, mixed from `bg` to `fg` into a 24-bit DIB
  section and copied as one block (solid runs if `CreateDIBSection` is missing). `bg` must be the colour under it.
- Sizes and colours: [app-project-brief.md](app-project-brief.md), UI style, Icons.

## The apps on the card

| Folder | What | From |
|---|---|---|
| `Apps\Navigation` | our Navigation (docs/nav.md) | `release/Apps/Navigation` |
| `Apps\Template` | the template | `release/Apps/Template` |
| `Apps\Files` | **Files**: touch file browser; picture viewer (Prev / Next, swipe), text viewer (UTF-8 / UTF-16 / Latin-1, wrapped); videos, music and PDFs open in the two apps below; an info page for other files (programs on the SD card can be started). Reads only. | `release/Apps/Files` (apps/files) |
| `Apps\Drums` | **Drum Seq**: 4-track, 16-step drum sequencer (BD, SD, closed hi-hat, open hi-hat; a closed hat cuts the open one), owner's design (Dec 14). Tap a step to switch it, drag along a row to paint, tap a track name to mute / unmute it; the bottom bar (Dec 23): < back to Home, play / stop, clear, tempo − / + (60–200 BPM, hold to repeat) and the car volume as on Home's pages (`apps/sdk/carvol.h`: the car's own volume keys, its volume sheet closed early per Home's Settings). Sounds made in code, played through waveOut (22050 Hz mono); stops when the app hides. Pattern and tempo in `pattern.txt` next to the exe. | `release/Apps/Drums` (apps/drums) |
| `Apps\TotalCmd` | Total Commander for Windows CE 2.51 (freeware, C. Ghisler): two panes, copy / move / delete, zip, FTP, registry. Stylus-sized. | `python3 tools/extras.py OUT` |
| `Apps\Video` | HPC Media Player 1.05 (TCPMP 0.72 RC1, GPL): video and music | `python3 tools/extras.py OUT` |
| `Apps\PDF` | PocketXpdf 0.5.0 (GPL): PDF reader | `python3 tools/extras.py OUT` |
| `Apps\Foxit` | Foxit Reader for Windows CE (freeware): PDF reader; Files prefers it over PocketXpdf | `python3 tools/mioapps.py <MioPocket folder> OUT` |
| `Apps\XnView` | XnView Pocket (freeware): pictures with zoom and slideshow (+ aygshel2 / ceshell / commdlg from MioPocket next to it) | `tools/mioapps.py` |
| `Apps\TaskMgr` | ITaskMgr (freeware): running programs, close one that hangs | `tools/mioapps.py` |

`tools/mioapps.py` takes the last three from the owner's own MioPocket 4.0 copy (the "NO NAME" card, Dec 13; a
read-only scan of that card found them, and AutoKit for a Carlinkit CarPlay / Android Auto USB dongle, as fit for
the unit: ARM, Windows CE GUI, DLLs the unit has). None of these is committed.

The three downloaded third-party apps are **not in the repository** either. `tools/extras.py` (standard library only; `make extras`)
downloads them from their authors' pages or archive.org, checks each against a fixed SHA-256, unpacks the Windows CE
install CABs with `tools/cabx.py` (the real file names from `_setup.xml` / the `.000` setup file; registry entries and
shortcuts are skipped) and adds `app.txt` and a Phosphor `icon.bmp` (`tools/extras/`). Files starts
`\SDMMC\Apps\Video\player.exe "<file>"` and `\SDMMC\Apps\PDF\PocketXpdf.exe "<file>"`; if one is missing it says so.
They are ordinary (not topmost) programs, like Navit: Home steps aside, NAVI brings Home back. Whether each starts
from the card and shows over the car's screen still needs a run in the car (Test guide, "Files, Total Commander").

## Status

Home v0.32: tested in the browser preview (grid, icons, app.txt, All .exe, start, theme.txt). The template only
builds (the preview runs GOCE.exe only). First unit run pending: `\SDMMC\Apps\Template\` is on the car card.
