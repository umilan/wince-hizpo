# Navigation app (our own, MVP): always to Trnavská 47, Pezinok

A separate app (`apps/nav/nav.c` → `Nav.exe`) that Home starts from `\SDMMC\Apps\Navigation\`. It uses our own map
built from OpenStreetMap and guides turn by turn to **one fixed destination**. It is a small alternative to Navit
(docs/navit.md): 35 KB plus a 5.5 MB map, nothing to set up, and Home's look.

## On the card

```
\SDMMC\Apps\Navigation\
    Nav.exe      release/Apps/Navigation/
    home.map     release/Apps/Navigation/ (the map + the precomputed route)
    app.txt, icon.bmp
    log.txt      written by the app: start, map, GPS port, a line every 10 s while driving (position, road, distance left)
```

## How it works

- **No routing on the unit.** `tools/navmap.py` reads the OSM roads (Bratislava + Trnava regions, 91k nodes, 100k road
  segments, 86 × 129 km), finds the road point nearest the address (Trnavská, 16 m from the building) and runs one
  Dijkstra **backwards from the destination** over travel time (speed per road class, or maxspeed; one-way streets and
  roundabouts respected). Every road node stores the next node towards the destination, the distance and time left.
- **On the unit:** GPS NMEA (`$GPRMC` position, speed, course; `$GPGGA` satellites) from **COM1** (the virtual copy of the
  GPS, device.md §11), else **COM2**. Read only, polled from the 100 ms timer. The position is snapped to the nearest
  road within 40 m (then 150 m, then 600 m), preferring the road whose direction matches the GPS course. From there the
  app follows the next-pointers: the blue route on the map, the distance and time left, and the next manoeuvre (turn
  left/right, bear, sharp, keep left/right at exits, roundabout with exit number, destination).
- **Off the route** is just a different start node: the guidance changes at the next GPS fix (no "recalculating").
- **GPS jumps** (Dec 13 drive: 150 m jumps while driving at 7-10 km/h): a fix farther from the last one than the speed
  allows (2 x the distance driven + 40 m) is ignored, at most 3 in a row; then the new position counts (logged as
  "GPS jump of N m ignored").
- **Arrival**: within 60 m of the destination along the road or in a straight line (the drive stood 45-55 m short
  without it); "ARRIVED" stays until 150 m away.
- **Taps** go through Home's touch calibration (Tools > Calibrate) when it is set (`ha_touch`, homeapp.h).
- **Screen** (owner's layout, Dec 13): no top line. A 232 px panel on the left: the clock, then the speed (or the GPS state) on top, the
  manoeuvre arrow, the distance to it, what to do and the road after it, then the km / minutes left and the arrival
  time; zoom **−** / **+** (8, 4, 2, 1, 0.5 m per pixel) and a wide **Home** at the bottom. The map fills the rest,
  full height: course-up, car at the bottom third, the route blue, the destination a red dot, "© OpenStreetMap" in
  its corner.

## Not in the MVP

Turn restrictions and traffic; voice; a destination chosen on the unit (the route tree is for one destination: another
one = another `home.map`); house-number search; roads outside the two regions (Austria, the rest of Slovakia).

## Rebuild the map (fresh OSM data or another destination)

```
pip3 install osmium
make navmap                     # downloads the two region extracts, writes release/Apps/Navigation/home.map
python3 tools/navmap.py out.map a.osm.pbf b.osm.pbf --dest 48.29489,17.27395 --street "Trnavská" --label "Trnavská 47, Pezinok"
```

Extracts: https://download.openstreetmap.fr/extracts/europe/slovakia/ (`<region>-latest.osm.pbf`). The map is
© OpenStreetMap contributors (ODbL 1.0); the app shows that line.

## Preview

`make preview` also builds `dist/nav-preview.html`: the app with the map, and the simulated GPS drives the last 3.6 km
of the route from Bratislava (`preview/nav-track.json`) at 50 km/h. Tested there: the map, route, turn panel,
roundabout, arrival, zoom, COM1 busy → COM2.

## Status

Built and tested in the browser preview only. On the unit, still to check: the GPS port (COM1 / COM2) and fix, the map
drawing speed, the snapping while driving. Bring back `Apps\Navigation\log.txt` after the first drive.
