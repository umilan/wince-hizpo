# Navit on the unit

Home's **Navigation** tile starts `navit.exe` wherever it is on the card. Our setup: `\SDMMC\Navit\`.

## What goes on the card (302 MB)

- Navit 0.5.8 for Windows CE (the newest WinCE build; 0.5.9 has none):
  https://sourceforge.net/projects/navit/files/v0.5.8/navit-wince-v0.5.8.zip/download, unpacked to `\SDMMC\Navit\`.
- `maps\slovakia.bin` (287 MB): `europe-slovakia-2026-11-12.bin` from
  https://github.com/navit-gps/gh-actions-mapserver/releases (rebuilt daily from Geofabrik; files are named
  `<continent>-<country>-<date>.bin`, e.g. `europe-austria-<date>.bin`). This Navit build can't open files over 2 GB.
- `navit.xml` changed from the zip's own (the original stays in the zip). It is not in this repo; these are the changes:

| Setting | Value | Why |
|---|---|---|
| `<config language=...>` | `en_GB` | menus and the voice in English (`sk_SK` for Slovak) |
| `<navit center zoom default_layout autozoom_active>` | Bratislava `17.1077 48.1486`, zoom 64, `Car-dark`, auto zoom on | first start over Bratislava; dark map like Home |
| `<gui type="internal">` | `fullscreen="1" font_size="300" icon_xs="32" icon_s="64" icon_l="96"` | touch sizes for 800 x 480 |
| map buttons (zoom, auto zoom, follow, voice on/off) | 56 x 56 px along the bottom left; the two 96 px zoom buttons off | big enough for a finger, not duplicated |
| `<vehicle>` | `source="wince:COM1:" baudrate="4800" follow="1"` | GPS: COM1 is the virtual copy of the GPS on COM2 (device.md §11); COM2 stays the car's |
| `<speech>` | `type="espeak" cps="15"` | the zip's file has a desktop PowerShell line; espeak-data is in the folder |
| mapsets | the Munich sample off; `binfile` `\SDMMC\Navit\maps\slovakia.bin` on | our map |
| `xi:include $NAVIT_USER_DATADIR/...` | removed | that folder does not exist on CE (an error in every log) |

## First run (still to do)

- Navigation tile → Navit full screen; does the GPS fix come (vehicle arrow, `Settings → Vehicle`)? No position after a
  few minutes outdoors: set `source="wince:COM2:"` in `navit.xml`.
- Back to Home: **NAVI**. Navit keeps running (and keeps the route) until its menu → Quit.
- Navit writes `navit.log` and `center.txt` (last position) next to `navit.exe`: bring the log back after the first drive.
