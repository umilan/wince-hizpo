#!/usr/bin/env python3
"""Build the map for our Navigation app (apps/nav) from OpenStreetMap data: roads + the route to ONE destination.

  python3 tools/navmap.py OUT.map IN.osm.pbf [IN2.osm.pbf ...] [--dest LAT,LON] [--street NAME] [--label TEXT]
                          [--track TRACK.json]   (a demo drive for the browser preview: the last 3.6 km of the route
                                                  from Bratislava, as [[lat, lon], ...]; preview/nav-track.json)

Needs: pip3 install osmium.  Input: OSM extracts, e.g. the Bratislava + Trnava regions from
https://download.openstreetmap.fr/extracts/europe/slovakia/ (bratislavsky-latest.osm.pbf, trnavsky-latest.osm.pbf).

The app does no routing on the unit: this tool runs one Dijkstra backwards from the destination over the whole road
network and stores, for every road node, the next node towards the destination plus the distance and time left
("shortest-path tree"). The unit then only snaps the GPS position to a road and follows the stored next-pointers, so
leaving the route re-routes at once. Travel time by road class (or maxspeed), one-way streets and roundabouts are
respected; turn restrictions and traffic are not (MVP).

File layout (little endian, every table 4-byte aligned; see apps/nav/nav.c, struct NavHdr):
  header 128 bytes
  nodes  n_nodes x 24: int32 x, y (metres east / north of the destination), int32 next (-1: destination / no route),
         uint32 dist (m to the destination), uint32 time (s), int32 seg (segment of the step to next, -1 none)
  segs   n_segs x 12: uint32 a, b; uint16 name; uint8 class; uint8 flags (1 one-way a->b, 2 roundabout)
  deg    n_nodes bytes (number of segments at the node), padded to 4
  cells  gw*gh x 8: uint32 first, count  -> refs (uint32 segment numbers); cell = CELL m square from (gx0, gy0)
  refs
  names  n_names x uint32 offset into the text block, then the text block (UTF-8, 0-terminated)
Map data (c) OpenStreetMap contributors, ODbL 1.0.
"""
import heapq, math, struct, sys, time

import osmium

CLASSES = {  # class number (drawing order / width on the unit), speed km/h
    "motorway": (0, 110), "trunk": (1, 90), "primary": (2, 70), "secondary": (3, 60), "tertiary": (4, 50),
    "motorway_link": (5, 60), "trunk_link": (5, 50), "primary_link": (5, 45), "secondary_link": (5, 40),
    "tertiary_link": (5, 35), "unclassified": (6, 45), "residential": (7, 30), "living_street": (8, 10),
}
CELL = 256            # grid cell, metres
SIMPLIFY = 3.0        # Douglas-Peucker tolerance, metres
MAXSEG = 800          # longer segments are cut (keeps screen maths in 32 bits on the unit)
DEFAULT_DEST = (48.2948894, 17.2739496)   # Trnavska 2291/47, Pezinok (Nominatim: OSM way 49920547)


def kxy(lat0):
    """Fixed-point metres per micro-degree * 65536, the same numbers the unit uses (header kx, ky)."""
    return round(math.cos(math.radians(lat0)) * 111319.49 / 1e6 * 65536), round(111132.95 / 1e6 * 65536)


class Ways(osmium.SimpleHandler):
    def __init__(self):
        super().__init__()
        self.ways = {}

    def way(self, w):
        hw = w.tags.get("highway")
        if hw not in CLASSES or w.id in self.ways:
            return
        t = w.tags
        if t.get("area") == "yes" or t.get("access") in ("no", "private") or t.get("motor_vehicle") in ("no", "private") \
                or t.get("motorcar") in ("no", "private"):
            return
        try:
            pts = [(n.ref, n.location.lat, n.location.lon) for n in w.nodes]
        except osmium.InvalidLocationError:
            pts = [(n.ref, n.location.lat, n.location.lon) for n in w.nodes if n.location.valid()]
        if len(pts) < 2:
            return
        ow = t.get("oneway", "")
        rb = t.get("junction") in ("roundabout", "circular")
        oneway = 1 if ow in ("yes", "1", "true") or (ow == "" and (rb or hw in ("motorway", "motorway_link"))) else \
            -1 if ow == "-1" else 0
        speed = CLASSES[hw][1]
        ms = t.get("maxspeed", "")
        if ms.isdigit() and 5 <= int(ms) <= 130:
            speed = min(speed, int(int(ms) * 0.9)) if hw not in ("motorway", "trunk") else int(ms) * 0.95
        name = t.get("name") or t.get("ref") or ""
        self.ways[w.id] = (CLASSES[hw][0], oneway, rb, speed, name, pts)


def dp(pts, tol):
    """Douglas-Peucker on [(x, y)], keeps first and last."""
    if len(pts) < 3:
        return list(range(len(pts)))
    keep, stack = {0, len(pts) - 1}, [(0, len(pts) - 1)]
    while stack:
        i, j = stack.pop()
        (x1, y1), (x2, y2) = pts[i], pts[j]
        dx, dy = x2 - x1, y2 - y1
        L = math.hypot(dx, dy) or 1e-9
        best, bi = -1, -1
        for k in range(i + 1, j):
            d = abs(dy * (pts[k][0] - x1) - dx * (pts[k][1] - y1)) / L
            if d > best:
                best, bi = d, k
        if best > tol:
            keep.add(bi)
            stack += [(i, bi), (bi, j)]
    return sorted(keep)


def main():
    args, files, dest, street, label, track = sys.argv[1:], [], DEFAULT_DEST, "Trnavská", "Trnavská 47, Pezinok", None
    out = args.pop(0)
    while args:
        a = args.pop(0)
        if a == "--dest":
            dest = tuple(float(v) for v in args.pop(0).split(","))
        elif a == "--street":
            street = args.pop(0)
        elif a == "--track":
            track = args.pop(0)
        elif a == "--label":
            label = args.pop(0)
        else:
            files.append(a)
    t0 = time.time()
    h = Ways()
    for f in files:
        h.apply_file(f, locations=True, idx="flex_mem")
    print(f"{len(h.ways)} roads read ({time.time() - t0:.0f} s)")

    lat0e6, lon0e6 = round(dest[0] * 1e6), round(dest[1] * 1e6)
    KX, KY = kxy(dest[0])
    loc = lambda lat, lon: ((round(lon * 1e6) - lon0e6) * KX >> 16, (round(lat * 1e6) - lat0e6) * KY >> 16)

    use = {}
    for cls, ow, rb, sp, name, pts in h.ways.values():
        for k, (ref, _, _) in enumerate(pts):
            use[ref] = use.get(ref, 0) + (2 if k in (0, len(pts) - 1) else 1)

    X, Y = [], []
    junction = {}                       # OSM node id -> our node (only shared nodes / way ends)
    def node_for(ref, x, y):
        if ref is not None and ref in junction:
            return junction[ref]
        X.append(x); Y.append(y)
        if ref is not None:
            junction[ref] = len(X) - 1
        return len(X) - 1

    names, name_ix = [""], {"": 0}
    segs = []                           # [a, b, class, flags, name, speed]
    for cls, ow, rb, sp, name, pts in h.ways.values():
        if ow == -1:
            pts = pts[::-1]
        ni = name_ix.setdefault(name, len(names))
        if ni == len(names):
            names.append(name)
        xy = [loc(lat, lon) for _, lat, lon in pts]
        cut = [k for k, (ref, _, _) in enumerate(pts) if k in (0, len(pts) - 1) or use[ref] > 1]
        flags = (1 if ow else 0) | (2 if rb else 0)
        for i, j in zip(cut, cut[1:]):
            part = xy[i:j + 1]
            keep = [i + k for k in dp(part, SIMPLIFY)]
            prev = node_for(pts[keep[0]][0], *xy[keep[0]])
            for k in keep[1:]:
                last = k == keep[-1]
                x1, y1 = X[prev], Y[prev]
                x2, y2 = xy[k]
                L = math.hypot(x2 - x1, y2 - y1)
                n = max(1, math.ceil(L / MAXSEG))
                for s in range(1, n + 1):
                    if s == n:
                        nb = node_for(pts[k][0] if last else None, x2, y2)
                    else:
                        nb = node_for(None, round(x1 + (x2 - x1) * s / n), round(y1 + (y2 - y1) * s / n))
                    if nb != prev:
                        segs.append([prev, nb, cls, flags, ni, sp])
                    prev = nb
    print(f"{len(X)} nodes, {len(segs)} segments, {len(names)} names")

    # destination: the nearest point on a road of that name (else any road), split that segment there
    def proj(s):
        ax, ay, bx, by = X[s[0]], Y[s[0]], X[s[1]], Y[s[1]]
        dx, dy = bx - ax, by - ay
        L2 = dx * dx + dy * dy or 1
        t = max(0.0, min(1.0, ((0 - ax) * dx + (0 - ay) * dy) / L2))
        px, py = ax + t * dx, ay + t * dy
        return math.hypot(px, py), t, px, py
    cand = [s for s in segs if names[s[4]] == street] or segs
    best = min(cand, key=lambda s: proj(s)[0])
    d, t, px, py = proj(best)
    print(f"destination road: {names[best[4]]!r}, {d:.0f} m from the address")
    if t <= 0.01:
        D = best[0]
    elif t >= 0.99:
        D = best[1]
    else:
        X.append(round(px)); Y.append(round(py)); D = len(X) - 1
        segs.append([D, best[1]] + best[2:])
        best[1] = D

    # reverse Dijkstra over travel time from D
    n = len(X)
    rev = [[] for _ in range(n)]        # rev[v] = [(u, seg)] : one can drive u -> v
    seglen = []
    for i, (a, b, cls, fl, ni, sp) in enumerate(segs):
        L = math.hypot(X[b] - X[a], Y[b] - Y[a])
        seglen.append(L)
        rev[b].append((a, i))
        if not fl & 1:
            rev[a].append((b, i))
    INF = float("inf")
    cost, dist, nxt, nseg = [INF] * n, [0.0] * n, [-1] * n, [-1] * n
    cost[D] = 0.0
    pq = [(0.0, D)]
    while pq:
        c, v = heapq.heappop(pq)
        if c > cost[v]:
            continue
        for u, i in rev[v]:
            nc = c + seglen[i] * 3.6 / segs[i][5]
            if nc < cost[u]:
                cost[u], dist[u], nxt[u], nseg[u] = nc, dist[v] + seglen[i], v, i
                heapq.heappush(pq, (nc, u))
    reach = sum(1 for c in cost if c < INF)
    print(f"{reach} of {n} nodes have a route ({time.time() - t0:.0f} s)")

    deg = bytearray(n)
    for a, b, *_ in segs:
        deg[a] = min(255, deg[a] + 1)
        deg[b] = min(255, deg[b] + 1)

    gx0, gy0 = (min(X) // CELL) * CELL, (min(Y) // CELL) * CELL
    gw, gh = (max(X) - gx0) // CELL + 1, (max(Y) - gy0) // CELL + 1
    cells = [[] for _ in range(gw * gh)]
    for i, (a, b, *_) in enumerate(segs):
        c0, c1 = sorted(((X[a] - gx0) // CELL, (X[b] - gx0) // CELL))
        r0, r1 = sorted(((Y[a] - gy0) // CELL, (Y[b] - gy0) // CELL))
        for r in range(r0, r1 + 1):
            for c in range(c0, c1 + 1):
                cells[r * gw + c].append(i)

    out_nodes = b"".join(struct.pack("<iiiIIi", X[i], Y[i], nxt[i], round(dist[i]) if cost[i] < INF else 0xFFFFFFFF,
                                     round(cost[i]) if cost[i] < INF else 0xFFFFFFFF, nseg[i]) for i in range(n))
    out_segs = b"".join(struct.pack("<IIHBB", a, b, ni, cls, fl) for a, b, cls, fl, ni, sp in segs)
    out_deg = bytes(deg) + b"\0" * (-n % 4)
    refs, cell_tab = [], []
    for c in cells:
        cell_tab.append(struct.pack("<II", len(refs), len(c)))
        refs += c
    out_cells, out_refs = b"".join(cell_tab), struct.pack(f"<{len(refs)}I", *refs)
    blob, offs = bytearray(), []
    for nm in names:
        offs.append(len(blob))
        blob += nm.encode("utf-8") + b"\0"
    blob += b"\0" * (-len(blob) % 4)
    out_names = struct.pack(f"<{len(offs)}I", *offs) + bytes(blob)

    parts = [out_nodes, out_segs, out_deg, out_cells, out_refs, out_names]
    offsets, pos = [], 128
    for p in parts:
        offsets.append(pos)
        pos += len(p)
    lab = label.encode("utf-8")[:43] + b"\0"
    hdr = struct.pack("<4sIiiiiIIiiiiiI", b"NAVM", 1, lat0e6, lon0e6, KX, KY, n, len(segs), gx0, gy0, CELL, gw, gh,
                      D) + struct.pack("<6I", *offsets) + struct.pack("<I", len(names))
    hdr += lab + b"\0" * (128 - len(hdr) - len(lab))
    assert len(hdr) == 128, len(hdr)
    data = hdr + b"".join(parts)
    open(out, "wb").write(data)
    print(f"wrote {out}: {len(data) / 1e6:.1f} MB, grid {gw} x {gh} cells of {CELL} m")
    if track:                           # follow the stored route from central Bratislava, keep its last 3.6 km
        import json
        sx, sy = loc(48.221733, 17.114567)
        v = min((i for i in range(n) if cost[i] < INF), key=lambda i: (X[i] - sx) ** 2 + (Y[i] - sy) ** 2)
        while dist[v] > 3600 and nxt[v] >= 0:
            v = nxt[v]
        pts = []
        while v >= 0:
            pts.append([round((lat0e6 + Y[v] * 65536 / KY) / 1e6, 6), round((lon0e6 + X[v] * 65536 / KX) / 1e6, 6)])
            v = nxt[v]
        json.dump(pts, open(track, "w"))
        print(f"wrote {track}: {len(pts)} points")


if __name__ == "__main__":
    main()
