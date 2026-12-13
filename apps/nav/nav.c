/*
 * nav.c - Navigation (MVP): our own map from OpenStreetMap and turn-by-turn guidance to ONE fixed destination
 * (Trnavska 47, Pezinok). A separate app Home starts from \SDMMC\Apps\Navigation\ (docs/apps.md, docs/nav.md).
 *
 * The route is not computed here: tools/navmap.py builds home.map with, for every road node, the next node towards the
 * destination and the distance / time left (a shortest-path tree). This app reads GPS NMEA from COM1 (else COM2),
 * snaps the position to the nearest road (heading-aware), follows the next-pointers to draw the route and find the next
 * turn. Off the route = simply a different start node, so it "re-routes" at once.
 * Screen (owner's layout): panel on the left (speed, turn, distance, to go, zoom, Home), the map course-up on the right.
 * GPS: read only (no writes to the port); the port is polled from the 100 ms timer, nothing blocks.
 */
#include "../ceprobe/base.h"
#include "../sdk/homeapp.h"

#define CLS L"NavAppWnd"
#define MAPMAX (12u * 1024 * 1024)

typedef struct {
    BYTE magic[4]; DWORD ver; int lat0, lon0, kx, ky; DWORD nn, ns; int gx0, gy0, cell, gw, gh, dest;
    DWORD o_nodes, o_segs, o_deg, o_cells, o_refs, o_names, nnames; char label[44];
} NavHdr;
typedef struct { int x, y, next; DWORD dist, time; int seg; } NNode;
typedef struct { DWORD a, b; WORD name; BYTE cls, fl; } NSeg;

static DWORD g_map[MAPMAX / 4];
static DWORD g_mapsize;
static NavHdr *H;
static NNode *ND;
static NSeg *SG;
static BYTE *DEG;
static DWORD *CELLS, *REFS, *NAMEOFF;
static const char *NAMES;
static WORD *g_stamp;                                   /* per segment: frame number it was drawn in */
static WORD g_stamp_mem[400000];
static WORD g_frame;
static WCHAR g_dir[MAXP], g_err[120];

/* ---------------- maths ---------------- */
static const short SIN[91] = { 0, 71, 143, 214, 286, 357, 428, 499, 570, 641, 711, 782, 852, 921, 991, 1060, 1129, 1198,
    1266, 1334, 1401, 1468, 1534, 1600, 1666, 1731, 1796, 1860, 1923, 1986, 2048, 2110, 2171, 2231, 2290, 2349, 2408, 2465,
    2522, 2578, 2633, 2687, 2741, 2793, 2845, 2896, 2946, 2996, 3044, 3091, 3138, 3183, 3228, 3271, 3314, 3355, 3396, 3435,
    3474, 3511, 3547, 3582, 3617, 3650, 3681, 3712, 3742, 3770, 3798, 3824, 3849, 3873, 3896, 3917, 3937, 3956, 3974, 3991,
    4006, 4021, 4034, 4046, 4056, 4065, 4074, 4080, 4086, 4090, 4094, 4095, 4096 };
static int isin(int d) {                                /* degrees -> sin * 4096 */
    d %= 360;
    if (d < 0) d += 360;
    if (d <= 90) return SIN[d];
    if (d <= 180) return SIN[180 - d];
    if (d <= 270) return -SIN[d - 180];
    return -SIN[360 - d];
}
static int icos(int d) { return isin(d + 90); }
static int iabs(int v) { return v < 0 ? -v : v; }
static int bearing(int dx, int dy) {                    /* 0 = north, 90 = east, 0..359 */
    int ax = iabs(dx), ay = iabs(dy), mn, mx, t, a;
    if (!ax && !ay) return 0;
    while (ax > (1 << 20) || ay > (1 << 20)) { ax >>= 1; ay >>= 1; }
    mn = ax < ay ? ax : ay; mx = ax < ay ? ay : ax;
    t = mn * 1024 / mx;                                 /* atan(x) ~ 45x + 15.6x(1-x) degrees, x = t / 1024 */
    a = (720 * t + ((250 * t * (1024 - t)) >> 10)) >> 14;
    if (ax > ay) a = 90 - a;                            /* a: angle from the north axis */
    if (dy >= 0) return dx >= 0 ? a : (360 - a) % 360;
    return dx >= 0 ? 180 - a : 180 + a;
}
static int angdiff(int a, int b) {                      /* b - a in -180..179 */
    int d = (b - a) % 360;
    if (d < -180) d += 360;
    if (d >= 180) d -= 360;
    return d;
}
static int isqrt(unsigned v) {
    unsigned r = 0, b = 1u << 30;
    while (b > v) b >>= 2;
    while (b) { if (v >= r + b) { v -= r + b; r = (r >> 1) + b; } else r >>= 1; b >>= 2; }
    return (int)r;
}
static int dist2(int dx, int dy) { return isqrt((unsigned)(dx * dx + dy * dy)); }   /* |d| < 46000 */

/* ---------------- map file ---------------- */
static const WCHAR *g_mapname = L"home.map";
static int map_load(void) {
    WCHAR p[MAXP];
    HANDLE h;
    DWORD got = 0;
    path_join(p, g_dir, g_mapname);
    h = fopen_r(p);
    if (h == INVALID_HANDLE) { wcpy(p, L"\\SDMMC\\Apps\\Navigation\\home.map", MAXP); h = fopen_r(p); }
    if (h == INVALID_HANDLE) { __imp_wsprintfW(g_err, L"No map: %s", p); return 0; }
    g_mapsize = __imp_GetFileSize(h, NULL);
    if (g_mapsize < sizeof(NavHdr) || g_mapsize > MAPMAX) { __imp_CloseHandle(h); __imp_wsprintfW(g_err, L"Map too big / small (%u bytes)", g_mapsize); return 0; }
    __imp_ReadFile(h, g_map, g_mapsize, &got, NULL);
    __imp_CloseHandle(h);
    H = (NavHdr *)g_map;
    if (got != g_mapsize || H->magic[0] != 'N' || H->magic[3] != 'M' || H->ver != 1 || H->o_names >= g_mapsize
        || H->nn == 0 || H->ns > sizeof g_stamp_mem / sizeof g_stamp_mem[0] || (DWORD)H->dest >= H->nn) {
        __imp_wsprintfW(g_err, L"Bad map file (%u of %u bytes read)", got, g_mapsize);
        H = NULL;
        return 0;
    }
    ND = (NNode *)((BYTE *)g_map + H->o_nodes);
    SG = (NSeg *)((BYTE *)g_map + H->o_segs);
    DEG = (BYTE *)g_map + H->o_deg;
    CELLS = (DWORD *)((BYTE *)g_map + H->o_cells);
    REFS = (DWORD *)((BYTE *)g_map + H->o_refs);
    NAMEOFF = (DWORD *)((BYTE *)g_map + H->o_names);
    NAMES = (const char *)(NAMEOFF + H->nnames);
    g_stamp = g_stamp_mem;
    LOG(LV_OK, L"Map: %u nodes, %u roads, %u KB", H->nn, H->ns, g_mapsize / 1024);
    return 1;
}
static void seg_name(int s, WCHAR *o, int n) {          /* UTF-8 -> UTF-16 */
    const BYTE *p;
    int i = 0;
    o[0] = 0;
    if (s < 0 || !H || SG[s].name >= H->nnames) return;
    p = (const BYTE *)NAMES + NAMEOFF[SG[s].name];
    while (*p && i < n - 1) {
        unsigned c = *p++;
        if (c >= 0xE0 && p[0] && p[1]) { c = ((c & 15) << 12) | ((p[0] & 63) << 6) | (p[1] & 63); p += 2; }
        else if (c >= 0xC0 && p[0]) { c = ((c & 31) << 6) | (p[0] & 63); p++; }
        o[i++] = (WCHAR)c;
    }
    o[i] = 0;
}
static void to_local(int lat_e6, int lon_e6, int *x, int *y) {   /* same fixed-point formula as tools/navmap.py */
    *x = (int)(((long long)(lon_e6 - H->lon0) * H->kx) >> 16);
    *y = (int)(((long long)(lat_e6 - H->lat0) * H->ky) >> 16);
}

/* ---------------- GPS (NMEA from COM1 / COM2, read only) ---------------- */
typedef struct { int ok, lat, lon, kmh10, course, sats, hh, mm; DWORD tick; } Fix;
static Fix g_fix;
static HANDLE g_com = INVALID_HANDLE;
static int g_port, g_try;                               /* port open: 1, 2 (0 none); the last one tried */
static DWORD g_port_at, g_rx_at, g_rx;
static char g_nl_buf[100];
static int g_nl_len;

static int nmea_int(const char *s, int *frac4) {        /* "4813.3040" -> 4813, frac 3040 */
    int v = 0, f = 0, k = 0;
    while (*s >= '0' && *s <= '9') v = v * 10 + (*s++ - '0');
    if (*s == '.') for (s++; k < 4; k++) { f = f * 10 + ((*s >= '0' && *s <= '9') ? (*s++ - '0') : 0); }
    if (frac4) *frac4 = f;
    return v;
}
static int nmea_coord(const char *s) {                  /* ddmm.mmmm -> micro-degrees */
    int f, v = nmea_int(s, &f);
    return (v / 100) * 1000000 + ((v % 100) * 10000 + f) * 5 / 3;
}
static void nmea_line(char *l) {
    char *f[16];
    int n = 0, i, ck = 0;
    char *star = 0;
    for (i = 1; l[i]; i++) { if (l[i] == '*') { star = l + i; break; } ck ^= (BYTE)l[i]; }
    if (star) {
        int want = 0;
        for (i = 1; i <= 2; i++) { char c = star[i]; want = want * 16 + (c >= 'A' ? c - 'A' + 10 : c - '0'); }
        if (want != ck) return;
        *star = 0;
    }
    f[n++] = l;
    for (i = 0; l[i] && n < 16; i++) if (l[i] == ',') { l[i] = 0; f[n++] = l + i + 1; }
    if (n < 2 || l[0] != '$' || !l[1] || !l[2]) return;
    if (l[3] == 'R' && l[4] == 'M' && l[5] == 'C' && n >= 9) {
        int f10;
        if (f[2][0] != 'A') { g_fix.ok = 0; return; }
        g_fix.lat = nmea_coord(f[3]); if (f[4][0] == 'S') g_fix.lat = -g_fix.lat;
        g_fix.lon = nmea_coord(f[5]); if (f[6][0] == 'W') g_fix.lon = -g_fix.lon;
        i = nmea_int(f[7], &f10);
        g_fix.kmh10 = (i * 10 + f10 / 1000) * 1852 / 1000;
        if (f[8][0]) g_fix.course = nmea_int(f[8], NULL) % 360;
        i = nmea_int(f[1], NULL);
        g_fix.hh = i / 10000; g_fix.mm = (i / 100) % 100;
        g_fix.ok = 1;
        g_fix.tick = __imp_GetTickCount();
    } else if (l[3] == 'G' && l[4] == 'G' && l[5] == 'A' && n >= 8) {
        g_fix.sats = nmea_int(f[7], NULL);
    }
}
static void gps_open(int port) {
    DWORD to[5], dcb[20];
    g_port_at = __imp_GetTickCount();
    g_try = port;
    g_com = __imp_CreateFileW(port == 1 ? L"COM1:" : L"COM2:", GENERIC_READ, 0, NULL, 3, 0, NULL);
    if (g_com == INVALID_HANDLE) { LOG(LV_WARN, L"COM%d: can't open (error %u)", port, __imp_GetLastError()); g_port = 0; return; }
    g_port = port;
    to[0] = 0xFFFFFFFFu; to[1] = to[2] = to[3] = to[4] = 0;   /* ReadFile returns at once with what is there */
    if (p_SetCommTimeouts) p_SetCommTimeouts(g_com, to);
    memset(dcb, 0, sizeof dcb);
    dcb[0] = 28;
    if (p_GetCommState && p_GetCommState(g_com, dcb) && dcb[1] != 4800 && p_SetCommState) { dcb[1] = 4800; p_SetCommState(g_com, dcb); }
    LOG(LV_INFO, L"COM%d: open, listening for GPS", port);
}
static void gps_poll(void) {
    static BYTE buf[600];
    DWORD got = 0, now = __imp_GetTickCount(), i;
    if (g_com == INVALID_HANDLE) {
        if (now - g_port_at > 3000 || !g_port_at) gps_open(g_try == 1 ? 2 : 1);
        return;
    }
    if (__imp_ReadFile(g_com, buf, sizeof buf, &got, NULL) && got) {
        for (i = 0; i < got; i++) {
            char c = (char)buf[i];
            if (c == '$') g_nl_len = 0;
            if (c == '\r' || c == '\n') {
                if (g_nl_len > 6 && g_nl_buf[0] == '$') { g_nl_buf[g_nl_len] = 0; g_rx++; g_rx_at = now; nmea_line(g_nl_buf); }
                g_nl_len = 0;
            } else if (g_nl_len < (int)sizeof g_nl_buf - 1) g_nl_buf[g_nl_len++] = c;
        }
    }
    if (now - (g_rx_at > g_port_at ? g_rx_at : g_port_at) > 6000) {   /* silent: try the other port */
        LOG(LV_WARN, L"COM%d: no NMEA for 6 s, trying COM%d", g_port, g_port == 1 ? 2 : 1);
        __imp_CloseHandle(g_com);
        g_com = INVALID_HANDLE;
        gps_open(g_port == 1 ? 2 : 1);
    }
    if (g_fix.ok && now - g_fix.tick > 4000) g_fix.ok = 0;
}

/* ---------------- where am I, where next ---------------- */
enum { M_NONE, M_STRAIGHT, M_SLIGHT_L, M_SLIGHT_R, M_LEFT, M_RIGHT, M_SHARP_L, M_SHARP_R, M_UTURN, M_ROUND, M_EXIT_L, M_EXIT_R, M_ARRIVE };
static struct {
    int have;                                           /* a position on the map */
    int x, y, head;                                     /* GPS position (local metres), heading used for the view */
    int seg, px, py, exitn, off;                        /* snapped: segment, point, node we drive to, metres off road */
    DWORD rem, eta_s;                                   /* metres / seconds to go */
    int man, man_d, man_exit, man_seg, arrived;         /* next manoeuvre, metres to it, roundabout exit, road after */
} S;
static int g_last_seg = -1;

static void cells_around(int x, int y, int r, int *c0, int *c1, int *r0, int *r1) {
    *c0 = (x - r - H->gx0) / H->cell; *c1 = (x + r - H->gx0) / H->cell;
    *r0 = (y - r - H->gy0) / H->cell; *r1 = (y + r - H->gy0) / H->cell;
    if (*c0 < 0) *c0 = 0;
    if (*r0 < 0) *r0 = 0;
    if (*c1 >= H->gw) *c1 = H->gw - 1;
    if (*r1 >= H->gh) *r1 = H->gh - 1;
}
static int snap(int x, int y, int moving, int course) {
    static const int radii[3] = { 40, 150, 600 };
    int k, best = -1, bscore = 0x7FFFFFFF, bpx = 0, bpy = 0, bexit = -1, bd = 0;
    for (k = 0; k < 3 && best < 0; k++) {
        int c0, c1, r0, r1, r, c, r2 = radii[k];
        cells_around(x, y, r2, &c0, &c1, &r0, &r1);
        for (r = r0; r <= r1; r++) for (c = c0; c <= c1; c++) {
            DWORD *cl = CELLS + 2 * (r * H->gw + c), i;
            for (i = 0; i < cl[1]; i++) {
                int s = (int)REFS[cl[0] + i];
                NSeg *g = SG + s;
                NNode *a = ND + g->a, *b = ND + g->b;
                int dx = b->x - a->x, dy = b->y - a->y, l2 = dx * dx + dy * dy, t = (x - a->x) * dx + (y - a->y) * dy;
                int px, py, d, score, exitn, pen;
                if (t < 0) t = 0;
                if (t > l2) t = l2;
                if (l2 > 65536) { int f = t / (l2 >> 10); px = a->x + dx * f / 1024; py = a->y + dy * f / 1024; }   /* 32-bit only */
                else { px = a->x + (l2 ? dx * t / l2 : 0); py = a->y + (l2 ? dy * t / l2 : 0); }
                if (iabs(px - x) > r2 || iabs(py - y) > r2) continue;
                d = dist2(px - x, py - y);
                if (moving) {                           /* the direction we drive along this road */
                    int br = bearing(dx, dy), fw = iabs(angdiff(br, course)), bw = 180 - fw;
                    if ((g->fl & 1) || fw <= bw) { exitn = (int)g->b; pen = fw; } else { exitn = (int)g->a; pen = bw; }
                    score = d * 4 + pen;               /* 1 m off the road ~ 4 degrees off the heading */
                } else {                                /* standing: the end with the shorter way to go */
                    int da = dist2(px - a->x, py - a->y), db = dist2(px - b->x, py - b->y);
                    DWORD ra = ND[g->a].dist == 0xFFFFFFFFu ? 0x7FFFFFF : ND[g->a].dist + da;
                    DWORD rb = ND[g->b].dist == 0xFFFFFFFFu ? 0x7FFFFFF : ND[g->b].dist + db;
                    exitn = ((g->fl & 1) || rb <= ra) ? (int)g->b : (int)g->a;
                    score = d * 4;
                }
                if (s == g_last_seg) score -= 40;       /* stay on the road we were on (GPS noise at crossings) */
                if (score < bscore) { bscore = score; best = s; bpx = px; bpy = py; bexit = exitn; bd = d; }
            }
        }
    }
    if (best < 0) return 0;
    S.seg = best; S.px = bpx; S.py = bpy; S.exitn = bexit; S.off = bd;
    g_last_seg = best;
    return 1;
}
static void plan(void) {                                /* distance left + the next manoeuvre */
    NNode *e = ND + S.exitn;
    int along = dist2(e->x - S.px, e->y - S.py), d, steps, v, px, py, in_seg = S.seg;
    S.man = M_ARRIVE; S.man_exit = 0; S.man_seg = -1;
    if (e->dist == 0xFFFFFFFFu) { S.rem = 0; S.man = M_NONE; return; }
    S.rem = e->dist + (DWORD)along;
    S.eta_s = e->time + (DWORD)along / 10;
    {   /* arrived: within 60 m of the destination along the road or in a straight line (Dec 13 drive: standing
           45-55 m short it never said so; the address point itself is 16 m off the road); stays until 150 m away */
        NNode *dn = ND + H->dest;
        int dl = dist2(S.x - dn->x, S.y - dn->y);
        S.arrived = S.rem < 60 || dl < 60 || (S.arrived && S.rem < 150);
    }
    S.man_d = (int)S.rem;
    d = along; px = S.px; py = S.py; v = S.exitn;
    for (steps = 0; steps < 20000 && ND[v].next >= 0; steps++) {
        NNode *n = ND + v, *nx = ND + n->next;
        int out_seg = n->seg;
        if (DEG[v] >= 3 && in_seg >= 0) {
            int bin, bout, turn, a, k, w, bx = px, by = py, fx = nx->x, fy = nx->y;
            NSeg *si = SG + in_seg, *so = SG + out_seg;
            /* look ~15 m back / ahead so a short stub at the crossing doesn't decide the angle */
            for (k = v, w = 0; w < 4 && ND[k].next >= 0 && dist2(fx - n->x, fy - n->y) < 15; w++) { k = ND[k].next; fx = ND[ND[k].next >= 0 ? ND[k].next : k].x; fy = ND[ND[k].next >= 0 ? ND[k].next : k].y; }
            bin = bearing(n->x - bx, n->y - by);
            bout = bearing(fx - n->x, fy - n->y);
            turn = angdiff(bin, bout);
            a = iabs(turn);
            if ((so->fl & 2) && !(si->fl & 2)) {        /* into a roundabout: count the exits we pass */
                int u = n->next, cnt = 1, guard = 0;
                while (u >= 0 && ND[u].seg >= 0 && (SG[ND[u].seg].fl & 2) && guard++ < 200) {
                    if (DEG[u] >= 3) cnt++;
                    u = ND[u].next;
                }
                S.man = M_ROUND; S.man_exit = cnt; S.man_d = d;
                S.man_seg = (u >= 0 && ND[u].seg >= 0) ? ND[u].seg : out_seg;
                return;
            }
            if (!(si->fl & 2) && (a >= 35 || (so->cls == 5 && si->cls != 5 && a >= 8))) {
                if (a < 35) S.man = turn < 0 ? M_EXIT_L : M_EXIT_R;
                else if (a < 60) S.man = turn < 0 ? M_SLIGHT_L : M_SLIGHT_R;
                else if (a < 130) S.man = turn < 0 ? M_LEFT : M_RIGHT;
                else if (a < 170) S.man = turn < 0 ? M_SHARP_L : M_SHARP_R;
                else S.man = M_UTURN;
                S.man_d = d; S.man_seg = out_seg;
                return;
            }
        }
        d += dist2(nx->x - n->x, nx->y - n->y);
        px = n->x; py = n->y; in_seg = out_seg;
        v = n->next;
    }
    S.man = M_ARRIVE; S.man_d = d;
}
static int g_jx, g_jy, g_jn;                           /* the last accepted position, fixes rejected in a row */
static DWORD g_jt;
static void on_fix(void) {
    int moving = g_fix.kmh10 >= 80;                     /* 8 km/h: below that the GPS course is noise */
    int x, y;
    if (!H) return;
    to_local(g_fix.lat, g_fix.lon, &x, &y);
    if (S.have) {                                       /* a jump the speed can't explain: keep the last position (at most 3 times) */
        DWORD dt = g_fix.tick - g_jt;
        int d = iabs(x - g_jx) > 20000 || iabs(y - g_jy) > 20000 ? 99999 : dist2(x - g_jx, y - g_jy), can = (int)((DWORD)g_fix.kmh10 * (dt > 5000 ? 5000 : dt) / 36000) * 2 + 40;
        if (d > can && g_jn < 3) {
            g_jn++;
            LOG(LV_INFO, L"GPS jump of %d m ignored (%d km/h)", d, g_fix.kmh10 / 10);
            return;
        }
    }
    g_jn = 0; g_jx = x; g_jy = y; g_jt = g_fix.tick;
    S.x = x; S.y = y;
    if (moving) S.head = g_fix.course;
    if (!snap(S.x, S.y, moving, S.head)) { S.have = 0; return; }
    S.have = 1;
    plan();
}

/* ---------------- drawing: the map into a 24-bit DIB, the rest with GDI ---------------- */
static int g_w = 800, g_h = 480;
/* the owner's layout (Dec 13): a 232 px panel on the left (speed, turn, distance, to go, zoom, Home), the map
   on the whole height of the rest; no top line */
#define PANEL_W 232
#define MAP_X PANEL_W
#define MAP_Y 0
#define BTN_T 382                                       /* zoom row 382..424, Home 432..474 */
static int MW, MH;                                      /* map size */
static BYTE *g_px;                                      /* DIB bits, top-down, stride MW * 3 */
static HANDLE g_dib;
static int g_zoom = 2;                                  /* index into ZOOMS */
static const int ZOOMS[5] = { 32, 64, 128, 256, 512 };  /* px per 256 m: 8, 4, 2, 1, 0.5 m per px */
static int g_press = -1;
static int g_cx, g_cy, g_rot, g_ox, g_oy, g_scale;      /* view: centre (local m), rotation, screen origin, zoom */

#define RGB(r, g, b) ((DWORD)(r) | ((DWORD)(g) << 8) | ((DWORD)(b) << 16))
static void px_fill(DWORD col) {
    int i, n = MW * MH;
    BYTE r = col & 255, g = (col >> 8) & 255, b = (col >> 16) & 255, *p = g_px;
    for (i = 0; i < n; i++) { p[0] = b; p[1] = g; p[2] = r; p += 3; }
}
static void span(int y, int x0, int x1, BYTE r, BYTE g, BYTE b) {
    BYTE *p;
    if (y < 0 || y >= MH) return;
    if (x0 < 0) x0 = 0;
    if (x1 >= MW) x1 = MW - 1;
    for (p = g_px + (y * MW + x0) * 3; x0 <= x1; x0++) { p[0] = b; p[1] = g; p[2] = r; p += 3; }
}
static void vspan(int x, int y0, int y1, BYTE r, BYTE g, BYTE b) {
    BYTE *p;
    if (x < 0 || x >= MW) return;
    if (y0 < 0) y0 = 0;
    if (y1 >= MH) y1 = MH - 1;
    for (p = g_px + (y0 * MW + x) * 3; y0 <= y1; y0++) { p[0] = b; p[1] = g; p[2] = r; p += MW * 3; }
}
static void line(int x0, int y0, int x1, int y1, int w, DWORD col) {   /* thick line, clipped; |coords| < 16000 */
    BYTE r = col & 255, g = (col >> 8) & 255, b = (col >> 16) & 255;
    int dx = x1 - x0, dy = y1 - y0, h = w / 2, lo, hi, t, s, i;
    if ((x0 < -w && x1 < -w) || (x0 > MW + w && x1 > MW + w) || (y0 < -w && y1 < -w) || (y0 > MH + w && y1 > MH + w)) return;
    if (iabs(dx) >= iabs(dy)) {
        if (dx < 0) { t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; dx = -dx; dy = -dy; }
        s = dx ? dy * 1024 / dx : 0;
        lo = x0 < -h ? -h : x0; hi = x1 > MW + h ? MW + h : x1;
        for (i = lo; i <= hi; i++) { int y = y0 + (s * (i - x0) + 512) / 1024 - h; vspan(i, y, y + w - 1, r, g, b); }
    } else {
        if (dy < 0) { t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; dx = -dx; dy = -dy; }
        s = dy ? dx * 1024 / dy : 0;
        lo = y0 < -h ? -h : y0; hi = y1 > MH + h ? MH + h : y1;
        for (i = lo; i <= hi; i++) { int x = x0 + (s * (i - y0) + 512) / 1024 - h; span(i, x, x + w - 1, r, g, b); }
    }
}
static void disc(int cx, int cy, int rad, DWORD col) {
    int y;
    for (y = -rad; y <= rad; y++) { int x = isqrt((unsigned)(rad * rad - y * y)); span(cy + y, cx - x, cx + x, col & 255, (col >> 8) & 255, (col >> 16) & 255); }
}
static void tri(const int *p, DWORD col) {              /* filled triangle (3 points), scanline */
    int y, y0 = p[1], y1 = p[1], i;
    for (i = 1; i < 3; i++) { if (p[2 * i + 1] < y0) y0 = p[2 * i + 1]; if (p[2 * i + 1] > y1) y1 = p[2 * i + 1]; }
    for (y = y0; y <= y1; y++) {
        int xs[3], n = 0, k;
        for (i = 0; i < 3; i++) {
            int ax = p[2 * i], ay = p[2 * i + 1], bx = p[2 * ((i + 1) % 3)], by = p[2 * ((i + 1) % 3) + 1];
            if ((y >= ay && y < by) || (y >= by && y < ay)) xs[n++] = ax + (bx - ax) * (y - ay) / (by - ay);
        }
        if (n >= 2) { k = xs[0] < xs[1] ? 0 : 1; span(y, xs[k], xs[1 - k], col & 255, (col >> 8) & 255, (col >> 16) & 255); }
    }
}
static void to_screen(int x, int y, int *sx, int *sy) {
    int dx = x - g_cx, dy = y - g_cy, c = icos(g_rot), s = isin(g_rot);
    int rx = (dx * c - dy * s) >> 12, ry = (dx * s + dy * c) >> 12;
    *sx = g_ox + rx * g_scale / 256;
    *sy = g_oy - ry * g_scale / 256;
}
static const DWORD ROADCOL[9] = { RGB(200, 200, 200), RGB(185, 185, 185), RGB(170, 170, 170), RGB(140, 140, 140), RGB(120, 120, 120),
                                  RGB(130, 130, 130), RGB(95, 95, 95), RGB(85, 85, 85), RGB(70, 70, 70) };
static const BYTE ROADW[9] = { 8, 8, 7, 6, 5, 4, 4, 4, 3 };   /* px at 2 m / px */
#define ROUTE_COL RGB(46, 155, 255)
#define ROUTE_EDGE RGB(10, 60, 120)
#define DEST_COL RGB(229, 57, 53)
static void draw_map(void) {
    int c0, c1, r0, r1, r, c, radius, pass, maxcls = g_scale >= 64 ? 8 : 4;
    px_fill(RGB(22, 24, 28));
    if (!H) return;
    radius = (MW + MH) * 256 / g_scale;                 /* metres from the centre that can be on screen */
    cells_around(g_cx, g_cy, radius, &c0, &c1, &r0, &r1);
    for (pass = 8; pass >= 0; pass--) {                 /* small roads first, motorways on top */
        if (pass > maxcls) continue;
        g_frame++;
        if (!g_frame) { memset(g_stamp_mem, 0, sizeof g_stamp_mem); g_frame = 1; }
        for (r = r0; r <= r1; r++) for (c = c0; c <= c1; c++) {
            DWORD *cl = CELLS + 2 * (r * H->gw + c), i;
            for (i = 0; i < cl[1]; i++) {
                int s = (int)REFS[cl[0] + i], ax, ay, bx, by, w;
                NSeg *g = SG + s;
                if (g->cls != pass || g_stamp[s] == g_frame) continue;
                g_stamp[s] = g_frame;
                to_screen(ND[g->a].x, ND[g->a].y, &ax, &ay);
                to_screen(ND[g->b].x, ND[g->b].y, &bx, &by);
                if (iabs(ax) > 16000 || iabs(ay) > 16000 || iabs(bx) > 16000 || iabs(by) > 16000) continue;
                w = ROADW[g->cls] * g_scale / 128;
                if (w < 1) w = 1;
                if (w > 14) w = 14;
                line(ax, ay, bx, by, w, ROADCOL[g->cls]);
            }
        }
    }
    if (S.have && ND[S.exitn].dist != 0xFFFFFFFFu) {    /* the route: car -> exit node -> next ... */
        int w = 10 * g_scale / 128, k, v, lx, ly, sx, sy, total = 0, lim = radius * 2;
        if (w < 5) w = 5;
        if (w > 16) w = 16;
        for (k = 0; k < 2; k++) {
            int x = S.px, y = S.py;
            to_screen(x, y, &lx, &ly);
            total = 0;
            for (v = S.exitn; v >= 0 && total < lim; v = ND[v].next) {
                to_screen(ND[v].x, ND[v].y, &sx, &sy);
                if (iabs(sx) > 16000 || iabs(sy) > 16000) break;
                line(lx, ly, sx, sy, k ? w - 4 : w, k ? ROUTE_COL : ROUTE_EDGE);
                total += dist2(ND[v].x - x, ND[v].y - y);
                x = ND[v].x; y = ND[v].y; lx = sx; ly = sy;
            }
        }
    }
    {                                                   /* the destination */
        int dx, dy;
        to_screen(0, 0, &dx, &dy);
        if (dx > -20 && dx < MW + 20 && dy > -20 && dy < MH + 20) { disc(dx, dy, 11, RGB(255, 255, 255)); disc(dx, dy, 8, DEST_COL); }
    }
    if (S.have) {                                       /* the car: an arrow pointing along the heading */
        int cx, cy, hd = angdiff(g_rot, S.head), i;
        static const int shape[2][8] = { { 0, -22, 16, 17, 0, 8, -16, 17 }, { 0, -16, 11, 12, 0, 6, -11, 12 } };
        to_screen(S.px, S.py, &cx, &cy);
        for (i = 0; i < 2; i++) {
            int q[8], k, t1[6], t2[6];
            for (k = 0; k < 4; k++) {
                int x = shape[i][2 * k], y = shape[i][2 * k + 1];
                q[2 * k] = cx + (x * icos(hd) - y * isin(hd)) / 4096;
                q[2 * k + 1] = cy + (x * isin(hd) + y * icos(hd)) / 4096;
            }
            t1[0] = q[0]; t1[1] = q[1]; t1[2] = q[2]; t1[3] = q[3]; t1[4] = q[4]; t1[5] = q[5];
            t2[0] = q[0]; t2[1] = q[1]; t2[2] = q[4]; t2[3] = q[5]; t2[4] = q[6]; t2[5] = q[7];
            tri(t1, i ? RGB(255, 255, 255) : RGB(0, 0, 0));
            tri(t2, i ? RGB(255, 255, 255) : RGB(0, 0, 0));
        }
    }
}

/* big manoeuvre icons in Home's pen style, ~110 px box centred at (cx, cy) */
static void pen(HANDLE dc, const int *p, int n, int w, DWORD col) {
    HANDLE br = __imp_CreateSolidBrush(col);
    int i, h = w / 2;
    for (i = 0; i + 1 < n; i++) {
        int x0 = p[2 * i], y0 = p[2 * i + 1], dx = p[2 * i + 2] - x0, dy = p[2 * i + 3] - y0, k, s = iabs(dx) > iabs(dy) ? iabs(dx) : iabs(dy);
        RECT rc;
        if (!s) s = 1;
        for (k = 0; k <= s; k += 2) {
            rc.left = x0 + dx * k / s - h; rc.top = y0 + dy * k / s - h; rc.right = rc.left + w; rc.bottom = rc.top + w;
            __imp_FillRect(dc, &rc, br);
        }
    }
    __imp_DeleteObject(br);
}
static void arrow_head(HANDLE dc, int x, int y, int dir, DWORD col) {   /* chevron at (x, y) pointing along dir (deg) */
    int p[6], a1 = dir + 145, a2 = dir - 145;
    p[0] = x + 30 * isin(a1) / 4096; p[1] = y - 30 * icos(a1) / 4096;
    p[2] = x; p[3] = y;
    p[4] = x + 30 * isin(a2) / 4096; p[5] = y - 30 * icos(a2) / 4096;
    pen(dc, p, 3, 12, col);
}
static void man_icon(HANDLE dc, int cx, int cy, int man, int ex) {
    DWORD col = HA.text;
    int a = 0, p[8];
    if (man == M_ARRIVE || man == M_NONE) {             /* a target: ring + dot */
        int k, q[2 * 37];
        for (k = 0; k <= 36; k++) { q[2 * k] = cx + 38 * isin(k * 10) / 4096; q[2 * k + 1] = cy - 38 * icos(k * 10) / 4096; }
        pen(dc, q, 37, 10, man == M_NONE ? HA.dim : col);
        p[0] = cx; p[1] = cy; p[2] = cx; p[3] = cy;
        pen(dc, p, 2, 22, man == M_NONE ? HA.dim : col);
        return;
    }
    if (man == M_ROUND) {                               /* a ring, the stem coming in from below, the exit arrow */
        int k, q[2 * 37];
        WCHAR t[8];
        for (k = 0; k <= 36; k++) { q[2 * k] = cx + 26 * isin(k * 10) / 4096; q[2 * k + 1] = cy - 26 * icos(k * 10) / 4096; }
        pen(dc, q, 37, 9, col);
        p[0] = cx; p[1] = cy + 62; p[2] = cx; p[3] = cy + 27;
        pen(dc, p, 2, 12, col);
        __imp_wsprintfW(t, L"%d", ex);
        ha_text(dc, t, cx - 30, cy - 24, cx + 30, cy + 26, HA_F_SUB, col, HA_DT_C);
        return;
    }
    switch (man) {
    case M_STRAIGHT: a = 0; break;
    case M_SLIGHT_L: case M_EXIT_L: a = -45; break;
    case M_SLIGHT_R: case M_EXIT_R: a = 45; break;
    case M_LEFT: a = -90; break;
    case M_RIGHT: a = 90; break;
    case M_SHARP_L: a = -135; break;
    case M_SHARP_R: a = 135; break;
    }
    if (man == M_UTURN) {                               /* up, over, down */
        int q[12] = { cx + 24, cy + 55, cx + 24, cy - 20, cx + 12, cy - 40, cx - 12, cy - 40, cx - 24, cy - 20, cx - 24, cy + 20 };
        pen(dc, q, 6, 12, col);
        arrow_head(dc, cx - 24, cy + 24, 180, col);
        return;
    }
    p[0] = cx; p[1] = cy + 60; p[2] = cx; p[3] = cy;   /* stem from below to the turn point, then the new direction */
    p[4] = cx + 52 * isin(a) / 4096; p[5] = cy - 52 * icos(a) / 4096;
    pen(dc, p, 3, 12, col);
    arrow_head(dc, p[4], p[5], a, col);
}
static void fmt_dist(WCHAR *o, int m) {
    if (m < 0) m = 0;
    if (m >= 10000) __imp_wsprintfW(o, L"%d km", (m + 500) / 1000);
    else if (m >= 1000) __imp_wsprintfW(o, L"%d.%d km", m / 1000, (m % 1000 + 50) / 100 > 9 ? 9 : (m % 1000 + 50) / 100);
    else if (m >= 200) __imp_wsprintfW(o, L"%d m", (m + 25) / 50 * 50);
    else __imp_wsprintfW(o, L"%d m", (m + 5) / 10 * 10);
}
static const WCHAR *man_text(int m) {
    switch (m) {
    case M_STRAIGHT: return L"Straight on";
    case M_SLIGHT_L: return L"Bear left";
    case M_SLIGHT_R: return L"Bear right";
    case M_LEFT: return L"Turn left";
    case M_RIGHT: return L"Turn right";
    case M_SHARP_L: return L"Sharp left";
    case M_SHARP_R: return L"Sharp right";
    case M_UTURN: return L"Turn around";
    case M_ROUND: return L"Roundabout";
    case M_EXIT_L: return L"Keep left";
    case M_EXIT_R: return L"Keep right";
    case M_ARRIVE: return L"Destination";
    }
    return L"";
}
static int btn_at(int x, int y) {                       /* [-] [+] over a wide [Home] (owner's layout) */
    if (x < 6 || x >= PANEL_W - 6) return -1;
    if (y >= 432 && y < 474) return 0;
    if (y >= BTN_T && y < 424) return x < PANEL_W / 2 ? 1 : 2;
    return -1;
}
static void paint(HANDLE dc) {
    WCHAR t[96], u[96];
    DWORD now = __imp_GetTickCount();
    int cx = PANEL_W / 2;
    ha_fill(dc, 0, 0, g_w, g_h, HA.bg);
    /* the map, right of the panel, full height */
    if (S.have) {
        g_cx = S.px; g_cy = S.py; g_rot = S.head;
        g_ox = MW / 2; g_oy = MH * 3 / 4;
    } else {
        g_cx = 0; g_cy = 0; g_rot = 0;                   /* no position yet: the destination, north up */
        g_ox = MW / 2; g_oy = MH / 2;
    }
    g_scale = ZOOMS[g_zoom];
    if (g_px && g_dib) {
        HANDLE mdc = __imp_CreateCompatibleDC(dc), old;
        draw_map();
        old = __imp_SelectObject(mdc, g_dib);
        __imp_BitBlt(dc, MAP_X, MAP_Y, MW, MH, mdc, 0, 0, 0x00CC0020);
        __imp_SelectObject(mdc, old);
        __imp_DeleteDC(mdc);
    }
    if (!S.have) {
        ha_tile(dc, MAP_X + 30, 18, MAP_X + MW - 30, 70, HA.tile);
        ha_text(dc, H ? (g_fix.ok ? L"No road near the position" : L"Waiting for the GPS position...") : g_err,
                MAP_X + 40, 18, MAP_X + MW - 40, 70, HA_F_LABEL, HA.text, HA_DT_C);
    }
    ha_text(dc, L"© OpenStreetMap", MAP_X, g_h - 26, g_w - 8, g_h - 4, HA_F_SMALL, HA.mute, 0x8826);
    /* the panel: clock and speed (or the GPS state) on top, no taps there */
    if (!g_port) wcpy(t, L"NO GPS PORT", 96);
    else if (!g_rx_at || now - g_rx_at > 3000) __imp_wsprintfW(t, L"COM%d: NO DATA", g_port);
    else if (!g_fix.ok) __imp_wsprintfW(t, L"NO GPS FIX (%d)", g_fix.sats);
    else __imp_wsprintfW(t, L"%d KM/H", g_fix.kmh10 / 10);
    ha_text(dc, t, 0, 36, PANEL_W, 66, HA_F_HDR, HA.light, HA_DT_C);
    {                                                   /* the clock above it */
        SYSTEMTIME st;
        __imp_GetLocalTime(&st);
        __imp_wsprintfW(u, L"%d:%02d", st.hour, st.minute);
        ha_text(dc, u, 0, 2, PANEL_W, 38, HA_F_CLK, HA.text, HA_DT_C);
    }
    if (S.have) {
        if (S.arrived) {
            man_icon(dc, cx, 118, M_ARRIVE, 0);
            ha_text(dc, L"ARRIVED", 0, 182, PANEL_W, 228, HA_F_BIG2, HA.text, HA_DT_C);
            ha_text(dc, L"Trnavská 47", 6, 233, PANEL_W - 6, 259, HA_F_LABEL, HA.light, HA_DT_C);
        } else {
            man_icon(dc, cx, 118, S.man, S.man_exit);
            fmt_dist(t, S.man_d);
            ha_text(dc, t, 0, 182, PANEL_W, 228, HA_F_BIG2, HA.text, HA_DT_C);
            if (S.man == M_ROUND) __imp_wsprintfW(u, L"Exit %d", S.man_exit);
            else wcpy(u, man_text(S.man), 96);
            ha_text(dc, u, 6, 233, PANEL_W - 6, 259, HA_F_LABEL, HA.light, HA_DT_C);
            seg_name(S.man == M_ARRIVE ? -1 : S.man_seg, t, 96);
            if (S.man == M_ARRIVE) wcpy(t, L"Trnavská 47", 96);
            ha_text(dc, t, 6, 260, PANEL_W - 6, 286, HA_F_LABEL, HA.text, HA_DT_C);
        }
        if (S.off > 60) {
            __imp_wsprintfW(u, L"%d m from the road", S.off);
            ha_text(dc, u, 0, 286, PANEL_W, 306, HA_F_SMALL, HA.dim, HA_DT_C);
        }
        {                                               /* to go: distance, minutes, arrival time */
            SYSTEMTIME st;
            int mins = (int)(S.eta_s + 30) / 60, at;
            __imp_GetLocalTime(&st);
            at = st.hour * 60 + st.minute + mins;
            fmt_dist(t, (int)S.rem);
            __imp_wsprintfW(u, L"%s  %d min", t, mins);
            ha_text(dc, u, 0, 308, PANEL_W, 336, HA_F_LABEL, HA.light, HA_DT_C);
            __imp_wsprintfW(u, L"arrive %d:%02d", (at / 60) % 24, at % 60);
            ha_text(dc, u, 0, 337, PANEL_W, 361, HA_F_SMALL, HA.dim, HA_DT_C);
        }
    } else {
        man_icon(dc, cx, 118, M_NONE, 0);
        ha_text(dc, L"TRNAVSKÁ 47", 0, 190, PANEL_W, 222, HA_F_LABEL, HA.text, HA_DT_C);
        ha_text(dc, L"Pezinok", 0, 222, PANEL_W, 248, HA_F_SMALL, HA.dim, HA_DT_C);
    }
    /* zoom - / +, then Home along the bottom (the only button on the bottom row) */
    ha_button(dc, 4, BTN_T - 2, cx - 2, 426, L"", g_press == 1, 0);
    ha_button(dc, cx + 2, BTN_T - 2, PANEL_W - 4, 426, L"", g_press == 2, 0);
    ha_button(dc, 4, 430, PANEL_W - 4, 476, L"Home", g_press == 0, 0);
    {
        int ym = (BTN_T + 424) / 2, mx = (6 + cx) / 2, px2 = (cx + PANEL_W - 6) / 2;
        int m[4] = { mx - 14, ym, mx + 14, ym }, pv[4] = { px2 - 14, ym, px2 + 14, ym }, ph[4] = { px2, ym - 14, px2, ym + 14 };
        ha_stroke(dc, m, 2, 0, g_press == 1);
        ha_stroke(dc, pv, 2, 0, g_press == 2);
        ha_stroke(dc, ph, 2, 0, g_press == 2);
    }
}

static void make_dib(HANDLE dc) {
    DWORD bmi[10];
    void *bits = NULL;
    if (!p_CreateDIBSection) return;
    memset(bmi, 0, sizeof bmi);
    bmi[0] = 40; bmi[1] = (DWORD)MW; bmi[2] = (DWORD)-MH;   /* top-down */
    bmi[3] = 1 | (24 << 16);                            /* planes 1, 24 bits */
    g_dib = p_CreateDIBSection(dc, bmi, 0, &bits, NULL, 0);
    g_px = (BYTE *)bits;
    if (!g_dib || !g_px) { g_dib = NULL; g_px = NULL; LOG(LV_ERR, L"CreateDIBSection failed (error %u)", __imp_GetLastError()); }
}

static DWORD g_last_fix_tick, g_last_paint, g_last_log;
static LRESULT wndproc(HANDLE hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    int x, y;
    ha_touch(lp, &x, &y);                               /* Home's touch calibration, if set */
    switch (msg) {
    case 0x000F: {                                      /* WM_PAINT: into a bitmap, then one copy */
        PAINTSTRUCT ps;
        HANDLE dc = __imp_BeginPaint(hwnd, &ps), mdc = __imp_CreateCompatibleDC(dc), bm = __imp_CreateCompatibleBitmap(dc, g_w, g_h), old;
        if (!g_dib) make_dib(dc);
        old = __imp_SelectObject(mdc, bm);
        paint(mdc);
        __imp_BitBlt(dc, 0, 0, g_w, g_h, mdc, 0, 0, 0x00CC0020);
        __imp_SelectObject(mdc, old);
        __imp_DeleteObject(bm);
        __imp_DeleteDC(mdc);
        __imp_EndPaint(hwnd, &ps);
        g_last_paint = __imp_GetTickCount();
        return 0;
    }
    case 0x0014: return 1;
    case 0x0201:
        g_press = btn_at(x, y);
        __imp_InvalidateRect(hwnd, NULL, 0);
        return 0;
    case 0x0202: {
        int b = btn_at(x, y), was = g_press;
        g_press = -1;
        if (b >= 0 && b == was) {
            if (b == 0) ha_home();
            else if (b == 1 && g_zoom > 0) g_zoom--;
            else if (b == 2 && g_zoom < 4) g_zoom++;
        }
        __imp_InvalidateRect(hwnd, NULL, 0);
        return 0;
    }
    case 0x0113: {                                      /* WM_TIMER, 100 ms */
        DWORD now = __imp_GetTickCount();
        ha_tick();
        gps_poll();
        if (g_fix.ok && g_fix.tick != g_last_fix_tick) {
            g_last_fix_tick = g_fix.tick;
            on_fix();
            if (now - g_last_log > 10000) {             /* a trail in the log: position, road, distance left */
                WCHAR nm[48];
                g_last_log = now;
                seg_name(S.seg, nm, 48);
                LOG(LV_INFO, L"fix %d,%d %dkm/h c%d -> x%d y%d road '%s' off %dm, %um to go, next %d in %dm",
                    g_fix.lat, g_fix.lon, g_fix.kmh10 / 10, g_fix.course, S.x, S.y, nm, S.off, S.rem, S.man, S.man_d);
            }
            if (p_IsWindowVisible && p_IsWindowVisible(hwnd)) __imp_InvalidateRect(hwnd, NULL, 0);
        } else if (now - g_last_paint > 2000 && p_IsWindowVisible && p_IsWindowVisible(hwnd)) __imp_InvalidateRect(hwnd, NULL, 0);
        return 0;
    }
    case HA_WM_APPSHOW: ha_show(); return 0;
    case 0x0002:
        if (g_com != INVALID_HANDLE) __imp_CloseHandle(g_com);
        __imp_PostQuitMessage(0);
        return 0;
    }
    return __imp_DefWindowProcW(hwnd, msg, wp, lp);
}

__attribute__((section(".text.entry")))
int entry(HANDLE hInst, HANDLE hPrev, WCHAR *cmdline, int show) {
    MSG m;
    HANDLE inst;
    WCHAR p[MAXP];
    (void)hPrev; (void)cmdline; (void)show;
    if (!ha_start(CLS)) return 0;
    __imp_InitializeCriticalSection(g_cs);
    inst = __imp_GetModuleHandleW(NULL);
    if (!inst) inst = hInst;
    __imp_GetModuleFileNameW(NULL, g_dir, MAXP);
    path_parent(g_dir);
    wcpy(g_outdir, g_dir, MAXP);
    path_join(p, g_dir, L"log.txt");
    g_logf = fopen_w(p, 1);
    LOG(LV_INFO, L"Navigation start (folder %s)", g_dir);
    g_w = __imp_GetSystemMetrics(0); g_h = __imp_GetSystemMetrics(1);
    if (g_w < 320) g_w = 800;
    if (g_h < 240) g_h = 480;
    MW = (g_w - PANEL_W) & ~3; MH = g_h - MAP_Y;
    ha_fonts();
    if (!map_load()) LOG(LV_ERR, L"%s", g_err);
    if (!ha_window(CLS, L"Navigation", wndproc, inst)) return 1;
    __imp_SetTimer(ha_hwnd, 1, 100, NULL);
    while (__imp_GetMessageW(&m, NULL, 0, 0) > 0) {
        __imp_TranslateMessage(&m);
        __imp_DispatchMessageW(&m);
    }
    if (g_logf != INVALID_HANDLE) { __imp_CloseHandle(g_logf); g_logf = INVALID_HANDLE; }
    return 0;
}
