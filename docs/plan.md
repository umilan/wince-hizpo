# Plan (Dec 13 2026)

Ordered by effort: quick wins first. "Car" = needs a run on the unit; everything else can be done and checked in the
preview first. Done items move to `roadmap.md` (Status).

## Step 1: deploy and one car session (≈ 20 min in the car)

1. Copy Home v0.38 to the card (`GOCE.exe`; `Home\GOCE_prev.exe` stays v0.32).
2. In the car, in this order:
   - Tools → **Calibrate**, then **Touch test**: tap along the top edge (does the top-strip counter go up?).
   - Radio: tap 3 stations (the car's radio screen shows, Home comes back on the station?).
   - Menu → **Navigation** (our app starts?), Apps → **Navit** (does it start, does the map show?).
   - Bottom strip: previous / next, tap now playing, then Settings → Compact.
3. Card back to the Mac: read `Home\log.txt`, `Apps\Navigation\log.txt`, `Navit\navit.log`.

## Step 2: quick fixes (small code changes, preview-checked)

2a–2d done Dec 13 (in the v0.38 deploy with Nav.exe and Template.exe; still need the car run).

| # | Item | Why | Effort |
|---|---|---|---|
| 2a ✅ | Navigation: arrival at ≤ 60 m (or when the remaining route is shorter than the GPS error) | never said "arrived" at 45–55 m | S |
| 2b ✅ | Navigation: keep the last good road when the GPS jumps > 50 m off it for one fix | jumped to side streets on Slnečná | S |
| 2c ✅ | Navigation and app kit (`homeapp.h`): read `calx` / `caly` from Home's settings.txt and correct taps | same touch fix in our apps | S |
| 2d ✅ | Radio: if a tune still fails on the radio screen, log the raw radio object once (fields for the next guess) | cheap diagnostics | S |
| 2e | Whatever the Step 1 logs show broken | | S–M |

## Step 3: top bar (after calibration is confirmed in Step 1)

- Let Home take taps above y = 72 when calibration is on (the rule in CLAUDE.md changes with it).
- Move Back / Home into the top line of the pages that have room (owner's earlier designs had a BACK tile top-left).
- Effort M; needs the Step 1 touch-test result.

## Step 4: medium items

| Item | Notes | Effort |
|---|---|---|
| Navigation: a few saved destinations (home, work...) | one map per destination from `tools/navmap.py`, a picker in the app | M |
| Navigation: voice prompts | WAV files per maneuver, played with `PlaySound` / the music engine | M |
| CD: track number / time in the strip and the CD page | find the fields in the car app (passive read) | M |
| Radio: RDS station name / radiotext | locate in the car app's memory (passive read) | M |

## Step 5: confirm the older untested features (whenever convenient in the car)

Phone page (calls, contacts, keypad, call screen) · source switching (CD / AUX / USB) · SD music player ·
Video in box sizes and snapshot · Desktop / Explorer · patched car BT screen copy.

## Parked

Wallpapers and networking (owner not interested) · SD/USB "Password" path · MCU writes or unknown driver commands
(only on the owner's request) · BT shuffle / repeat / seek (not in the car's Bluetooth).
