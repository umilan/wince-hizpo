/*
 * Home - our own start screen for the RAV4 head unit (Windows CE 6.0, MTK, 800x480).
 * Shipped as \SDMMC\GOCE.exe, so the car's NAVI button opens it. Tiles: Navigation (Navit),
 * Apps (every program on the SD card), Stopwatch, Timer, CE Probe, Settings (themes), Car UI.
 *
 * Built like CE Probe: freestanding C, clang armv4t + ld.lld + tools/build.py; it shares
 * apps/ceprobe/base.h (runtime, strings, files, log) and the same static imports.
 */
#include "../ceprobe/base.h"

#define VERSION L"v0.29"
#define RGBc(r, g, b) ((DWORD)((r) | ((g) << 8) | ((b) << 16)))
#define DT_ONE 0x8824      /* SINGLELINE | VCENTER | NOPREFIX | END_ELLIPSIS */
#define DT_C   0x8825      /* ... centred */
#define DT_R   0x8826      /* ... right */
#define HDR_H 72           /* the unit ignores touches above y = 70: header shows, never takes taps */
#define BAR_H 72
#define VOL_H 56          /* the car-volume strip, always along the bottom of every page */
#define WM_COMEBACK 0x8001 /* WM_APP + 1: a second GOCE.exe (NAVI pressed again) asks us to show */

static HANDLE g_hwnd;
static volatile int g_job_running;                     /* the browser preview asks for it */
static WCHAR g_exe[MAXP], g_root[MAXP], g_dir[MAXP];   /* our exe, its volume (\SDMMC), \SDMMC\Home */
static int g_sw = 800, g_sh = 480;

/* ---------------- themes ---------------- */
/* Every colour in Home comes from the theme (T->...), in the style of the owner's black BT screen (Dec 10):
     bg      page background             panel   header line / panels
     tile    tile and list-row fill      btn     button fill (both dark grey, no borders)
     accent  active things: selected tab, preset, input, lit volume ticks, progress; on_accent = text on it
     text    main text                   light   second text (artist, button labels)
     dim     quiet text (hints, tabs)    mute    very quiet text
     icon    outline icons at rest       line    outlines of buttons and tiles, unlit ticks
     track   slider tracks, separators
   Outline icons get a soft edge: the same colour blended 40 % into bg (b_h*). */
typedef struct { const WCHAR *name; DWORD bg, panel, tile, btn, accent, on_accent, text, light, dim, mute, icon, line, track; } Theme;
static const Theme g_themes[] = {
    { L"Black",     RGBc(0, 0, 0),    RGBc(0, 0, 0),    RGBc(32, 32, 32), RGBc(32, 32, 32), RGBc(255, 255, 255), RGBc(0, 0, 0),
      RGBc(255, 255, 255), RGBc(196, 196, 196), RGBc(138, 138, 138), RGBc(110, 110, 110), RGBc(128, 128, 128), RGBc(70, 70, 70), RGBc(28, 28, 28) },
    { L"Black red", RGBc(0, 0, 0),    RGBc(0, 0, 0),    RGBc(32, 32, 32), RGBc(32, 32, 32), RGBc(235, 40, 50),   RGBc(255, 255, 255),
      RGBc(255, 255, 255), RGBc(196, 196, 196), RGBc(138, 138, 138), RGBc(110, 110, 110), RGBc(128, 128, 128), RGBc(70, 70, 70), RGBc(28, 28, 28) },
    { L"Black blue", RGBc(0, 0, 0),   RGBc(0, 0, 0),    RGBc(32, 32, 32), RGBc(32, 32, 32), RGBc(40, 150, 255),  RGBc(255, 255, 255),
      RGBc(255, 255, 255), RGBc(196, 196, 196), RGBc(138, 138, 138), RGBc(110, 110, 110), RGBc(128, 128, 128), RGBc(70, 70, 70), RGBc(28, 28, 28) },
    { L"Graphite",  RGBc(18, 20, 24), RGBc(18, 20, 24), RGBc(44, 48, 58), RGBc(44, 48, 58), RGBc(255, 145, 30),  RGBc(20, 20, 20),
      RGBc(238, 240, 245), RGBc(200, 204, 212), RGBc(145, 150, 162), RGBc(112, 116, 126), RGBc(140, 144, 152), RGBc(84, 88, 98), RGBc(40, 44, 52) },
    { L"Midnight",  RGBc(8, 13, 26),  RGBc(8, 13, 26),  RGBc(24, 38, 66), RGBc(24, 38, 66), RGBc(40, 150, 255),  RGBc(255, 255, 255),
      RGBc(235, 242, 255), RGBc(190, 204, 228), RGBc(130, 150, 185), RGBc(100, 116, 146), RGBc(130, 150, 185), RGBc(60, 78, 112), RGBc(26, 38, 62) },
};
#define NTHEME ((int)(sizeof g_themes / sizeof g_themes[0]))
#define MAXST 40
static WORD g_stf[MAXST];                              /* Radio page: the station list (FM, 10 kHz units), sorted */
static int g_nst = -1, g_ta = 1;                         /* -1: not loaded (the default list); g_ta: traffic info (RDS) */
static int g_theme, g_clock24 = 1, g_vport, g_mvol = 8, g_shuffle, g_repeat = 1;   /* g_repeat: SD player 0 off, 1 all, 2 one */  /* g_mvol: music volume 0..10 */     /* g_vport: video input (CVBS port 0..4) last used */
static HANDLE b_bg, b_panel, b_tile, b_btn, b_accent, b_on, b_text, b_light, b_dim, b_mute, b_icon, b_line, b_track;
static HANDLE b_hicon, b_htext, b_hline, b_haccent;    /* soft edges of outline strokes */
static HANDLE f_small, f_text, f_bold, f_title, f_clock, f_huge, f_song, f_song2, f_artist, f_mtab, f_mhdr, f_mclk, f_mtime;   /* f_song..: Media page */
#define T (&g_themes[g_theme])
#define b_grid b_line
static DWORD blend40(DWORD c, DWORD bg) {              /* 40 % c over bg */
    DWORD r = ((c & 0xFF) * 4 + (bg & 0xFF) * 6) / 10, g = ((c >> 8 & 0xFF) * 4 + (bg >> 8 & 0xFF) * 6) / 10, b = ((c >> 16 & 0xFF) * 4 + (bg >> 16 & 0xFF) * 6) / 10;
    return r | g << 8 | b << 16;
}
static void make_brushes(void) {
    HANDLE *b[] = { &b_bg, &b_panel, &b_tile, &b_btn, &b_accent, &b_on, &b_text, &b_light, &b_dim, &b_mute, &b_icon, &b_line, &b_track,
                    &b_hicon, &b_htext, &b_hline, &b_haccent };
    DWORD c[] = { T->bg, T->panel, T->tile, T->btn, T->accent, T->on_accent, T->text, T->light, T->dim, T->mute, T->icon, T->line, T->track,
                  blend40(T->icon, T->bg), blend40(T->text, T->bg), blend40(T->line, T->bg), blend40(T->accent, T->bg) };
    for (int i = 0; i < (int)(sizeof c / sizeof c[0]); i++) { if (*b[i]) __imp_DeleteObject(*b[i]); *b[i] = __imp_CreateSolidBrush(c[i]); }
}
/* themes whose tiles have no fill separate cells with thin lines, like a table */
#define LINES (T->tile == T->bg)

/* ---------------- settings (\SDMMC\Home\settings.txt, key=value) ---------------- */
static int ini_int(const char *buf, const char *key, int def) {
    for (const char *p = buf; *p; p++) {
        if (p != buf && p[-1] != '\n') continue;
        int i = 0;
        while (key[i] && p[i] == key[i]) i++;
        if (key[i] || p[i] != '=') continue;
        int v = 0, any = 0;
        for (p += i + 1; *p >= '0' && *p <= '9'; p++) { v = v * 10 + (*p - '0'); any = 1; }
        return any ? v : def;
    }
    return def;
}
static int ini_list(const char *buf, const char *key, WORD *out, int max) {   /* key=8930,9380,... */
    int n = 0;
    for (const char *p = buf; *p; p++) {
        if (p != buf && p[-1] != '\n') continue;
        int i = 0;
        while (key[i] && p[i] == key[i]) i++;
        if (key[i] || p[i] != '=') continue;
        for (p += i + 1; *p && *p != '\r' && *p != '\n' && n < max; ) {
            int v = 0;
            while (*p >= '0' && *p <= '9') v = v * 10 + (*p++ - '0');
            if (v >= 6000 && v <= 11000) out[n++] = (WORD)v;
            if (*p == ',') p++; else if (*p < '0' || *p > '9') break;
        }
        return n;
    }
    return -1;
}
static void load_settings(void) {
    WCHAR p[MAXP];
    char buf[1024];
    DWORD got = 0;
    HANDLE h;
    path_join(p, g_dir, L"settings.txt");
    h = fopen_r(p);
    if (h == INVALID_HANDLE) return;
    __imp_ReadFile(h, buf, sizeof buf - 1, &got, NULL);
    __imp_CloseHandle(h);
    buf[got] = 0;
    g_theme = ini_int(buf, "theme", 0);
    if (g_theme < 0 || g_theme >= NTHEME) g_theme = 0;
    g_clock24 = ini_int(buf, "clock24", 1) != 0;
    g_vport = ini_int(buf, "video_in", 0);
    if (g_vport < 0 || g_vport > 4) g_vport = 0;
    g_mvol = ini_int(buf, "volume", 8);
    if (g_mvol < 0 || g_mvol > 10) g_mvol = 8;
    g_shuffle = ini_int(buf, "shuffle", 0) != 0;
    g_repeat = ini_int(buf, "repeat", 1); if (g_repeat < 0 || g_repeat > 2) g_repeat = 1;
    g_ta = ini_int(buf, "traffic", 1) != 0;
    g_nst = ini_list(buf, "stations", g_stf, MAXST);  /* -1 (none saved): the default list */
}
static void save_settings(void) {
    WCHAR p[MAXP], t[80];
    HANDLE h;
    path_join(p, g_dir, L"settings.txt");
    h = fopen_w(p, 0);
    if (h == INVALID_HANDLE) { LOGERR(L"Saving settings"); return; }
    __imp_wsprintfW(t, L"theme=%d\r\nclock24=%d\r\nvideo_in=%d\r\nvolume=%d\r\nshuffle=%d\r\nrepeat=%d\r\n", g_theme, g_clock24, g_vport, g_mvol, g_shuffle, g_repeat);
    fput(h, t);
    __imp_wsprintfW(t, L"traffic=%d\r\n", g_ta);
    fput(h, t);
    if (g_nst >= 0) {                                   /* the station list, when it is not the default one */
        int i;
        fput(h, L"stations=");
        for (i = 0; i < g_nst; i++) { __imp_wsprintfW(t, i ? L",%u" : L"%u", (unsigned)g_stf[i]); fput(h, t); }
        fput(h, L"\r\n");
    }
    __imp_CloseHandle(h);
}

/* ---------------- programs on the SD card ---------------- */
#define MAXAPP 120
typedef struct { WCHAR path[MAXP]; WCHAR name[48]; } App;
static App g_apps[MAXAPP];
static int g_napp, g_scanned, g_navit = -1, g_ceprobe = -1, g_visits;
#define MAXSONG 500
typedef struct { WCHAR path[MAXP]; } Song;
static Song g_songs[MAXSONG];
static int g_nsong;
static int is_audio(const WCHAR *name) { const WCHAR *e = wext(name); return wieq(e, L"mp3") || wieq(e, L"wma") || wieq(e, L"wav"); }
static void scan_dir(const WCHAR *dir, int depth) {
    WIN32_FIND_DATAW fd;
    WCHAR pat[MAXP], p[MAXP];
    HANDLE h;
    path_join(pat, dir, L"*");
    h = __imp_FindFirstFileW(pat, &fd);
    if (h == INVALID_HANDLE) return;
    do {
        if (++g_visits > 12000) break;
        if (fd.name[0] == '.') continue;
        path_join(p, dir, fd.name);
        if (fd.attr & 0x10) {
            /* CE Probe's exports hold copies of the car's own programs: never offer those */
            if (depth < 4 && !wieq(fd.name, L"CEProbe") && !wieq(fd.name, L"Home") && !wieq(fd.name, L"System Volume Information"))
                scan_dir(p, depth + 1);
        } else if (is_audio(fd.name)) {
            if (g_nsong < MAXSONG) wcpy(g_songs[g_nsong++].path, p, MAXP);
        } else if (g_napp < MAXAPP && wieq(wext(fd.name), L"exe") && !wieq(p, g_exe)) {
            App *a = &g_apps[g_napp++];
            int n;
            wcpy(a->path, p, MAXP);
            wcpy(a->name, fd.name, 48);
            n = wlen(a->name);
            if (n > 4) a->name[n - 4] = 0;                 /* drop ".exe" */
        }
    } while (__imp_FindNextFileW(h, &fd));
    __imp_FindClose(h);
}
static void scan_apps(void) {
    int i, j;
    g_napp = 0; g_nsong = 0; g_visits = 0; g_navit = g_ceprobe = -1;
    scan_dir(g_root[1] ? g_root : L"\\", 0);
    for (i = 1; i < g_napp; i++)                          /* sort by name */
        for (j = i; j > 0 && wicmp(g_apps[j - 1].name, g_apps[j].name) > 0; j--) { App t = g_apps[j]; g_apps[j] = g_apps[j - 1]; g_apps[j - 1] = t; }
    for (i = 1; i < g_nsong; i++)                         /* songs by path: folders (albums) stay together */
        for (j = i; j > 0 && wicmp(g_songs[j - 1].path, g_songs[j].path) > 0; j--) { Song t = g_songs[j]; g_songs[j] = g_songs[j - 1]; g_songs[j - 1] = t; }
    for (i = 0; i < g_napp; i++) {
        if (g_navit < 0 && whas_i(g_apps[i].name, L"navit")) g_navit = i;
        if (g_ceprobe < 0 && wieq(g_apps[i].name, L"CEProbe")) g_ceprobe = i;
    }
    g_scanned = 1;
    LOG(LV_INFO, L"Programs found on %s: %d (Navit: %s), songs: %d", g_root, g_napp, g_navit >= 0 ? g_apps[g_navit].path : L"no", g_nsong);
}

/* ---------------- pages, buttons ---------------- */
enum { PG_HOME, PG_APPS, PG_CLOCKS, PG_SETTINGS, PG_VIDEO, PG_MUSIC, PG_BT, PG_PHONE, PG_TOUCH, PG_RADIO, PG_CD, PG_AUX };   /* PG_BT: the Media page (start page) */
enum { A_NONE, A_CVOL, A_NAV, A_APPS, A_STOPWATCH, A_TIMER, A_CLOCKS, A_CTAB, A_CEPROBE, A_SETTINGS, A_CAR, A_HOME,
       A_SW_GO, A_SW_LAP, A_SW_RESET, A_TM_GO, A_TM_RESET, A_TM_MINUS, A_TM_PLUS, A_TM_PRESET,
       A_THEME, A_CLOCK, A_RESCAN, A_CLOSE, A_UP, A_DOWN, A_APP, A_VIDEO, A_VPORT, A_VSHOW, A_VSNAP, A_VSIZE, A_VBOX,
       A_MUSIC, A_MSRC, A_SONG, A_MPLAY, A_MPREV, A_MNEXT, A_MVOL, A_MSHUF, A_MSEEK, A_MUP, A_MDOWN, A_MCAR,
       A_BT, A_MEDIA, A_SRC, A_MREP, A_CMUTE, A_BSET, A_BTAB, A_BCLIST, A_BPLAY, A_BPREV, A_BNEXT, A_BCONN, A_BPBSYNC, A_BROW,
       A_BKEY, A_BDEL, A_BDIAL, A_BANS, A_BHANG, A_BMIC, A_BAUDIO, A_TOUCH, A_TCLEAR,
       A_RSEEK, A_RTUNE, A_RPRE, A_RBAND, A_RSCAN, A_CDKEY, A_CARSCR, A_MLIST, A_SHEET,
       A_RST, A_RROW, A_RLIST, A_RSHEET };
typedef struct { RECT r; int id, arg; } Btn;
static Btn g_btn[48];
static int g_nbtn, g_page = PG_BT, g_press = -1, g_scroll, g_ctab;   /* g_ctab: Clock page tab 0 clock, 1 stopwatch, 2 timer */
static int g_tap_x;                                    /* x of the last tap (progress bar seeking) */
static int g_sheet;                                    /* BT page: the settings sheet is open */
static DWORD g_down_t;                                 /* when the finger went down (hold = store a preset...) */
static WCHAR g_banner[200];                            /* message line above the bar / on the home screen */
static DWORD g_banner_until;
static HANDLE g_backdc, g_backbmp;
enum { V_IDLE, V_STARTING, V_SHOWING, V_BOX, V_QUITTING };   /* video input (see the video section) */
static int g_vstate;

static void add_btn(int l, int t, int r, int b, int id, int arg) {
    if (g_nbtn >= 48) return;
    g_btn[g_nbtn].r.left = l; g_btn[g_nbtn].r.top = t; g_btn[g_nbtn].r.right = r; g_btn[g_nbtn].r.bottom = b;
    g_btn[g_nbtn].id = id; g_btn[g_nbtn].arg = arg;
    g_nbtn++;
}
static void say(const WCHAR *msg) { wcpy(g_banner, msg, 200); g_banner_until = __imp_GetTickCount() + 6000; LOG(LV_INFO, L"%s", msg); }
static void redraw(void) { if (g_hwnd) __imp_InvalidateRect(g_hwnd, NULL, 0); }

/* ---------------- drawing helpers ---------------- */
static HANDLE mkfont(int h, int weight) {
    LOGFONTW lf;
    memset(&lf, 0, sizeof lf);
    lf.height = -h; lf.weight = weight; lf.quality = 5;
    wcpy(lf.face, L"Tahoma", 32);
    return __imp_CreateFontIndirectW(&lf);
}
static void text(HANDLE dc, const WCHAR *s, int l, int t, int r, int b, HANDLE font, DWORD col, UINT fmt) {
    RECT rc;
    rc.left = l; rc.top = t; rc.right = r; rc.bottom = b;
    __imp_SelectObject(dc, font);
    __imp_SetTextColor(dc, col);
    __imp_DrawTextW(dc, s, -1, &rc, fmt);
}
static void fill(HANDLE dc, int l, int t, int r, int b, HANDLE br) {
    RECT rc;
    rc.left = l; rc.top = t; rc.right = r; rc.bottom = b;
    __imp_FillRect(dc, &rc, br);
}
static void rrect(HANDLE dc, int l, int t, int r, int b, HANDLE br, int rad) {
    __imp_SelectObject(dc, br);
    __imp_RoundRect(dc, l, t, r + 1, b + 1, rad, rad);
}
static void disc(HANDLE dc, int cx, int cy, int rad, HANDLE br) { rrect(dc, cx - rad, cy - rad, cx + rad, cy + rad, br, rad * 2); }
static void ring(HANDLE dc, int cx, int cy, int rad, int w, HANDLE br, HANDLE inner) { disc(dc, cx, cy, rad, br); disc(dc, cx, cy, rad - w, inner); }
static void trap(HANDLE dc, int cx, int y0, int h, int w0, int w1, HANDLE br) {  /* rows from half-width w0 to w1 */
    for (int k = 0; k < h; k++) { int w = w0 + (w1 - w0) * k / (h > 1 ? h - 1 : 1); fill(dc, cx - w, y0 + k, cx + w + 1, y0 + k + 1, br); }
}
static void grid_cell(HANDLE dc, int l, int t, int r, int b) {   /* line above the cell and right of it, in the gaps */
    fill(dc, l - 6, t - 7, r + 7, t - 5, b_grid);
    if (r < g_sw - 20) fill(dc, r + 5, t - 6, r + 7, b + 6, b_grid);
}
/* a filled cell: rounded normally, square in the lines theme so it fits the table */
static void box(HANDLE dc, int l, int t, int r, int b, HANDLE br, int rad) { if (LINES) fill(dc, l, t, r + 1, b + 1, br); else rrect(dc, l, t, r, b, br, rad); }
/* a panel: filled normally, only divided by lines in the lines theme */
static void m_box(HANDLE dc, int l, int t, int r, int b, int col);
static void panel(HANDLE dc, int l, int t, int r, int b, int rad) { (void)rad; rrect(dc, l, t, r, b, b_tile, 12); }
#define MC(r, g, b) ((DWORD)(r) | (DWORD)(g) << 8 | (DWORD)(b) << 16)
/* the Media pages' names for the theme's brushes */
#define mb_black b_bg
#define mb_white b_text
#define mb_grey b_icon
#define mb_dim b_line
#define mb_track b_track
#define mb_off b_line
static void m_brushes(void) {}
static void m_line(HANDLE dc, int x0, int y0, int x1, int y1, int w, HANDLE br) {   /* thick line from w x w squares */
    int dx = x1 - x0, dy = y1 - y0, n = dx < 0 ? -dx : dx, k, h = w / 2;
    if ((dy < 0 ? -dy : dy) > n) n = dy < 0 ? -dy : dy;
    if (!n) n = 1;
    for (k = 0; k <= n; k++) { int x = x0 + dx * k / n, y = y0 + dy * k / n; fill(dc, x - h, y - h, x - h + w, y - h + w, br); }
}
/* Every outline icon on the Media page is drawn with one pen: 3 px strokes with a 1 px soft edge (a darker grey
   around the stroke, drawn first), in a 30 px tall box, so previous / mute / play-pause / settings / next, the
   volume - / + and the link mark all match. Shapes are lists of points; a stroke is open or closed. */
#define M_PEN 3
static void m_strokes(HANDLE dc, const int *p, int n, int closed, int col) {   /* col 0 icon, 1 text, 2 line, 3 accent */
    HANDLE core = col == 1 ? b_text : col == 2 ? b_line : col == 3 ? b_accent : b_icon, halo = col == 1 ? b_htext : col == 2 ? b_hline : col == 3 ? b_haccent : b_hicon;
    int pass, i, m = closed ? n : n - 1;
    for (pass = 0; pass < 2; pass++)
        for (i = 0; i < m; i++) {
            int j = (i + 1) % n;
            m_line(dc, p[2 * i], p[2 * i + 1], p[2 * j], p[2 * j + 1], pass ? M_PEN : M_PEN + 2, pass ? core : halo);
        }
}
static void m_seg(HANDLE dc, int x0, int y0, int x1, int y1, int col) { int p[4]; p[0] = x0; p[1] = y0; p[2] = x1; p[3] = y1; m_strokes(dc, p, 2, 0, col); }
static void m_circle(HANDLE dc, int cx, int cy, int r, int col) {   /* 16-gon, same pen */
    static const int c16[16][2] = { {100,0},{92,38},{71,71},{38,92},{0,100},{-38,92},{-71,71},{-92,38},{-100,0},{-92,-38},{-71,-71},{-38,-92},{0,-100},{38,-92},{71,-71},{92,-38} };
    int p[32], i;
    for (i = 0; i < 16; i++) { p[2 * i] = cx + c16[i][0] * r / 100; p[2 * i + 1] = cy + c16[i][1] * r / 100; }
    m_strokes(dc, p, 16, 1, col);
}
static void m_box(HANDLE dc, int l, int t, int r, int b, int col) {   /* rectangle with cut corners: reads as rounded */
    int p[16];
    p[0] = l + 2; p[1] = t; p[2] = r - 2; p[3] = t; p[4] = r; p[5] = t + 2; p[6] = r; p[7] = b - 2;
    p[8] = r - 2; p[9] = b; p[10] = l + 2; p[11] = b; p[12] = l; p[13] = b - 2; p[14] = l; p[15] = t + 2;
    m_strokes(dc, p, 8, 1, col);
}
static int m_pressed(int id) { return g_press >= 0 && g_btn[g_press].id == id; }
static void m_upper(WCHAR *d, const WCHAR *s, int n) {   /* upper case for Latin-1 and Latin Extended-A (Slovak, Czech...) */
    int i;
    for (i = 0; i < n - 1 && s[i]; i++) {
        WCHAR c = s[i];
        if ((c >= 'a' && c <= 'z') || (c >= 0xE0 && c <= 0xFE && c != 0xF7)) c -= 0x20;
        else if ((c >= 0x100 && c <= 0x137 && (c & 1)) || (c >= 0x14A && c <= 0x177 && (c & 1))) c--;
        else if ((c >= 0x139 && c <= 0x148 && !(c & 1)) || (c >= 0x179 && c <= 0x17E && !(c & 1))) c--;
        else if (c == 0xFF) c = 0x178;
        d[i] = c;
    }
    d[i] = 0;
}
static int m_width(HANDLE dc, const WCHAR *s, HANDLE font) {
    RECT rc;
    rc.left = 0; rc.top = 0; rc.right = 4000; rc.bottom = 200;
    __imp_SelectObject(dc, font);
    __imp_DrawTextW(dc, s, -1, &rc, 0x0C20);              /* CALCRECT | SINGLELINE | NOPREFIX */
    return rc.right;
}
/* buttons: dark grey fill (T->btn), upper-case label; primary / on = accent label, pressed = lighter fill */
static void button(HANDLE dc, int l, int t, int r, int b, const WCHAR *label, int id, int arg, int primary) {
    WCHAR u[48];
    int pressed = g_press >= 0 && g_btn[g_press].id == id && g_btn[g_press].arg == arg;
    add_btn(l, t, r, b, id, arg);
    rrect(dc, l + 2, t + 2, r - 2, b - 2, pressed ? b_line : primary ? b_hicon : b_btn, 10);   /* dark grey, no border; lighter when on */
    m_upper(u, label, 48);
    text(dc, u, l + 4, t, r - 4, b, m_width(dc, u, f_mtab) > r - l - 12 ? f_mtime : f_mtab, pressed ? T->text : primary ? T->accent : T->light, DT_C);
}

/* icons: simple shapes (Tahoma has no symbol glyphs on the unit); ic = icon colour, bg = tile colour */
static void icon(HANDLE dc, int id, int cx, int cy, HANDLE ic, HANDLE bg) {
    int i;
    switch (id) {
    case A_NAV:                                            /* map pin */
        disc(dc, cx, cy - 10, 24, ic);
        trap(dc, cx, cy + 4, 26, 17, 0, ic);
        disc(dc, cx, cy - 10, 9, bg);
        break;
    case A_APPS:                                           /* 3x3 squares */
        for (i = 0; i < 9; i++) rrect(dc, cx - 32 + (i % 3) * 23, cy - 32 + (i / 3) * 23, cx - 15 + (i % 3) * 23, cy - 15 + (i / 3) * 23, ic, 6);
        break;
    case A_CLOCKS:                                         /* clock face */
        ring(dc, cx, cy, 36, 7, ic, bg);
        fill(dc, cx - 3, cy - 24, cx + 3, cy + 2, ic);
        fill(dc, cx - 2, cy - 3, cx + 18, cy + 3, ic);
        disc(dc, cx, cy, 5, ic);
        break;
    case A_STOPWATCH:
        fill(dc, cx - 6, cy - 38, cx + 7, cy - 30, ic);
        ring(dc, cx, cy + 4, 31, 6, ic, bg);
        fill(dc, cx - 2, cy - 16, cx + 3, cy + 6, ic);
        disc(dc, cx, cy + 4, 5, ic);
        break;
    case A_TIMER:                                          /* hourglass */
        fill(dc, cx - 26, cy - 36, cx + 27, cy - 30, ic);
        fill(dc, cx - 26, cy + 31, cx + 27, cy + 37, ic);
        trap(dc, cx, cy - 30, 30, 21, 2, ic);
        trap(dc, cx, cy + 1, 30, 2, 21, ic);
        trap(dc, cx, cy - 25, 12, 14, 7, bg);
        break;
    case A_CEPROBE:                                        /* magnifier */
        ring(dc, cx - 8, cy - 8, 24, 6, ic, bg);
        for (i = 0; i < 18; i++) fill(dc, cx + 8 + i, cy + 8 + i, cx + 18 + i, cy + 18 + i, ic);
        break;
    case A_SETTINGS:                                       /* gear */
        fill(dc, cx - 7, cy - 34, cx + 8, cy + 35, ic);
        fill(dc, cx - 34, cy - 7, cx + 35, cy + 8, ic);
        for (i = -1; i <= 1; i += 2) for (int j = -1; j <= 1; j += 2) disc(dc, cx + i * 20, cy + j * 20, 8, ic);
        ring(dc, cx, cy, 26, 26, ic, ic);
        disc(dc, cx, cy, 10, bg);
        break;
    case A_MUSIC: case A_MEDIA:                            /* two notes with a beam */
        disc(dc, cx - 18, cy + 22, 12, ic);
        disc(dc, cx + 22, cy + 14, 12, ic);
        fill(dc, cx - 9, cy - 30, cx - 3, cy + 22, ic);
        fill(dc, cx + 31, cy - 38, cx + 37, cy + 14, ic);
        for (i = 0; i < 46; i++) fill(dc, cx - 9 + i, cy - 30 - i * 8 / 46, cx - 8 + i, cy - 20 - i * 8 / 46, ic);   /* slanted beam */
        break;
    case A_VIDEO:                                          /* screen with a play triangle */
        rrect(dc, cx - 40, cy - 28, cx + 40, cy + 26, ic, 10);
        rrect(dc, cx - 33, cy - 21, cx + 33, cy + 19, bg, 6);
        for (i = 0; i < 22; i++) fill(dc, cx - 9 + i, cy - 12 + i / 2, cx - 8 + i, cy + 10 - i / 2, ic);
        fill(dc, cx - 14, cy + 30, cx + 15, cy + 36, ic);
        break;
    case A_BT:                                             /* phone with a screen */
        rrect(dc, cx - 22, cy - 38, cx + 22, cy + 38, ic, 12);
        rrect(dc, cx - 16, cy - 28, cx + 16, cy + 22, bg, 4);
        disc(dc, cx, cy + 30, 4, bg);
        break;
    case A_TOUCH:                                          /* target: ring with a cross */
        ring(dc, cx, cy, 30, 6, ic, bg);
        fill(dc, cx - 3, cy - 40, cx + 3, cy + 41, ic);
        fill(dc, cx - 40, cy - 3, cx + 41, cy + 3, ic);
        disc(dc, cx, cy, 8, ic);
        break;
    case A_CAR:
        rrect(dc, cx - 40, cy - 6, cx + 40, cy + 18, ic, 12);
        trap(dc, cx, cy - 26, 21, 16, 28, ic);
        fill(dc, cx - 13, cy - 21, cx - 2, cy - 7, bg);
        fill(dc, cx + 3, cy - 21, cx + 14, cy - 7, bg);
        disc(dc, cx - 22, cy + 19, 10, bg); disc(dc, cx - 22, cy + 19, 7, ic);
        disc(dc, cx + 22, cy + 19, 10, bg); disc(dc, cx + 22, cy + 19, 7, ic);
        break;
    }
}

/* ---------------- music: SD card player (DirectShow) ----------------
   The unit registers quartz.dll's Filter Graph with the MPEG-1 Layer-3 and WMAudio decoders, so
   IGraphBuilder::RenderFile plays MP3 / WMA / WAV through the normal wave output (the speaker test proved that
   output reaches the car's speakers). COM is called through the vtables by slot number. */
typedef struct { DWORD d1; WORD d2, d3; BYTE d4[8]; } GUID;
static const GUID CLSID_FilterGraph = { 0xE436EBB3, 0x524F, 0x11CE, { 0x9F, 0x53, 0x00, 0x20, 0xAF, 0x0B, 0xA7, 0x70 } };
static const GUID IID_IGraphBuilder = { 0x56A868A9, 0x0AD4, 0x11CE, { 0xB0, 0x3A, 0x00, 0x20, 0xAF, 0x0B, 0xA7, 0x70 } };
static const GUID IID_IMediaControl = { 0x56A868B1, 0x0AD4, 0x11CE, { 0xB0, 0x3A, 0x00, 0x20, 0xAF, 0x0B, 0xA7, 0x70 } };
static const GUID IID_IMediaEvent   = { 0x56A868B6, 0x0AD4, 0x11CE, { 0xB0, 0x3A, 0x00, 0x20, 0xAF, 0x0B, 0xA7, 0x70 } };
static const GUID IID_IBasicAudio   = { 0x56A868B3, 0x0AD4, 0x11CE, { 0xB0, 0x3A, 0x00, 0x20, 0xAF, 0x0B, 0xA7, 0x70 } };
static const GUID IID_IMediaSeeking = { 0x36B73880, 0xC2C8, 0x11CF, { 0x8B, 0x46, 0x00, 0x80, 0x5F, 0x6C, 0xEF, 0x60 } };
#define VT(o, i) ((*(void ***)(o))[i])
typedef LONG (*com_qi)(void *, const GUID *, void **);
typedef LONG (*com_0)(void *);
typedef LONG (*com_l)(void *, LONG);
typedef LONG (*com_ll)(void *, U64 *);
typedef LONG (*gb_renderfile)(void *, const WCHAR *, const WCHAR *);
typedef LONG (*me_getevent)(void *, LONG *, LONG *, LONG *, LONG);
typedef LONG (*me_free)(void *, LONG, LONG, LONG);
typedef LONG (*ms_setpos)(void *, U64 *, DWORD, U64 *, DWORD);
static void *g_gb, *g_mc, *g_me, *g_ms, *g_ba;          /* graph and its interfaces, NULL when stopped */
static int g_cur = -1, g_mplaying, g_mscroll, g_com_ok;
static int g_order[MAXSONG], g_opos;                    /* play order (shuffled or not) and where we are in it */
static DWORD g_rand = 12345;
static void com_release(void **o) { if (*o) { ((com_0)VT(*o, 2))(*o); *o = NULL; } }
static void music_stop(void) {
    if (g_mc) ((com_0)VT(g_mc, 9))(g_mc);              /* IMediaControl::Stop */
    com_release(&g_ba); com_release(&g_ms); com_release(&g_me); com_release(&g_mc); com_release(&g_gb);
    g_mplaying = 0;
}
static void song_name(WCHAR *o, int i, int n) {         /* file name without folder and extension */
    int k;
    wcpy(o, wbase(g_songs[i].path), n);
    k = wlen(o);
    if (k > 4 && o[k - 4] == '.') o[k - 4] = 0;
}
static void song_folder(WCHAR *o, int i, int n) {
    wcpy(o, g_songs[i].path, n);
    path_parent(o);
    wcpy(o, wbase(o), n);
}
static void music_volume(void) {                        /* 0..10 -> -40 dB..0 dB, 0 = silent (1/100 dB) */
    if (g_ba) ((com_l)VT(g_ba, 7))(g_ba, g_mvol ? (g_mvol - 10) * 400 : -10000);
}
static void make_order(int first) {
    int i;
    for (i = 0; i < g_nsong; i++) g_order[i] = i;
    if (g_shuffle)
        for (i = g_nsong - 1; i > 0; i--) {
            int j; g_rand = g_rand * 1103515245u + 12345u; j = (int)((g_rand >> 8) % (DWORD)(i + 1));
            { int t = g_order[i]; g_order[i] = g_order[j]; g_order[j] = t; }
        }
    if (!g_shuffle) { g_opos = first >= 0 && first < g_nsong ? first : 0; return; }   /* in order: carry on from the song picked */
    g_opos = 0;
    for (i = 0; i < g_nsong; i++) if (g_order[i] == first) { int t = g_order[0]; g_order[0] = g_order[i]; g_order[i] = t; break; }
}
static int music_play(int i) {
    WCHAR t[MAXP + 60];
    LONG hr;
    music_stop();
    if (i < 0 || i >= g_nsong) return 0;
    g_cur = i;
    if (!g_com_ok) {
        if (p_CoInitializeEx) p_CoInitializeEx(NULL, 0);
        g_com_ok = 1;
    }
    if (!p_CoCreateInstance || (hr = p_CoCreateInstance(&CLSID_FilterGraph, NULL, 1, &IID_IGraphBuilder, &g_gb)) != 0 || !g_gb) {
        g_gb = NULL;
        say(L"This unit has no DirectShow player (quartz.dll): can't play music files.");
        return 0;
    }
    hr = ((gb_renderfile)VT(g_gb, 13))(g_gb, g_songs[i].path, NULL);
    if (hr < 0) {
        __imp_wsprintfW(t, L"Can't play %s (error %x)", wbase(g_songs[i].path), (DWORD)hr);
        say(t);
        music_stop();
        return 0;
    }
    ((com_qi)VT(g_gb, 0))(g_gb, &IID_IMediaControl, &g_mc);
    ((com_qi)VT(g_gb, 0))(g_gb, &IID_IMediaEvent, &g_me);
    ((com_qi)VT(g_gb, 0))(g_gb, &IID_IMediaSeeking, &g_ms);
    ((com_qi)VT(g_gb, 0))(g_gb, &IID_IBasicAudio, &g_ba);
    music_volume();
    if (!g_mc || ((com_0)VT(g_mc, 7))(g_mc) < 0) { say(L"The player did not start."); music_stop(); return 0; }
    g_mplaying = 1;
    if (i < g_mscroll || i >= g_mscroll + 5) g_mscroll = i > 1 ? i - 1 : 0;   /* keep the playing song in view */
    LOG(LV_OK, L"Music: %s", g_songs[i].path);
    return 1;
}
static void music_step(int dir) {                       /* next / previous in the play order; skips files that fail */
    int tries;
    if (!g_nsong) return;
    for (tries = 0; tries < 8 && tries < g_nsong; tries++) {
        g_opos = (g_opos + dir + g_nsong) % g_nsong;
        if (music_play(g_order[g_opos])) return;
    }
}
static void music_toggle(void) {
    if (g_mc && g_mplaying) { ((com_0)VT(g_mc, 8))(g_mc); g_mplaying = 0; }          /* Pause */
    else if (g_mc) { if (((com_0)VT(g_mc, 7))(g_mc) >= 0) g_mplaying = 1; }         /* Run */
    else if (g_nsong) { if (g_cur < 0) make_order(g_shuffle ? (int)(__imp_GetTickCount() % (DWORD)g_nsong) : 0); music_play(g_order[g_opos]); }
}
static DWORD ll_secs(U64 t) { return (DWORD)(t >> 7) / 78125u; }   /* 100 ns units -> s (10^7 = 2^7 * 78125) */
static int music_pos(DWORD *pos, DWORD *dur) {
    U64 a = 0, b = 0;
    *pos = *dur = 0;
    if (!g_ms) return 0;
    if (((com_ll)VT(g_ms, 12))(g_ms, &a) < 0 || ((com_ll)VT(g_ms, 10))(g_ms, &b) < 0) return 0;
    *pos = ll_secs(a); *dur = ll_secs(b);
    return 1;
}
static void music_seek(DWORD secs) {
    U64 t = (U64)secs * 10000000u;
    if (g_ms) ((ms_setpos)VT(g_ms, 14))(g_ms, &t, 1 /* AM_SEEKING_AbsolutePositioning */, NULL, 0);
}
static int music_tick(void) {                           /* 100 ms timer: next song at the end; returns 1 to redraw */
    LONG code, p1, p2;
    int done = 0;
    if (!g_me) return 0;
    while (((me_getevent)VT(g_me, 8))(g_me, &code, &p1, &p2, 0) == 0) {
        ((me_free)VT(g_me, 12))(g_me, code, p1, p2);
        if (code == 1 /* EC_COMPLETE */ || code == 3 /* EC_ERRORABORT */) done = 1;
    }
    if (done) {
        if (g_repeat == 2 && g_cur >= 0) music_play(g_cur);
        else if (g_repeat == 0 && g_opos >= g_nsong - 1) { music_stop(); g_mplaying = 0; }
        else music_step(1);
        return 1;
    }
    if (g_mplaying) {                                   /* redraw when the shown second changes */
        static DWORD last = 0xFFFFFFFF;
        DWORD pos, dur;
        music_pos(&pos, &dur);
        if (pos != last) { last = pos; return 1; }
    }
    return 0;
}
static void fmt_secs(WCHAR *o, DWORD s) { __imp_wsprintfW(o, L"%u:%02u", s / 60, s % 60); }

/* ---------------- stopwatch & timer state ---------------- */
static int g_sw_run;
static DWORD g_sw_t0, g_sw_acc, g_laps[60];
static int g_nlap;
static DWORD sw_ms(void) { return g_sw_acc + (g_sw_run ? __imp_GetTickCount() - g_sw_t0 : 0); }
static void fmt_ms(WCHAR *o, DWORD ms, int tenths) {
    DWORD s = ms / 1000, h = s / 3600;
    if (h) __imp_wsprintfW(o, L"%u:%02u:%02u", h, (s / 60) % 60, s % 60);
    else if (tenths) __imp_wsprintfW(o, L"%02u:%02u.%u", s / 60, s % 60, (ms / 100) % 10);
    else __imp_wsprintfW(o, L"%02u:%02u", s / 60, s % 60);
}
static int g_tm_run, g_tm_alarm;
static DWORD g_tm_set = 5 * 60, g_tm_end, g_tm_left = 5 * 60 * 1000, g_tm_alarm_t;
static DWORD tm_left(void) {
    DWORD now = __imp_GetTickCount();
    if (!g_tm_run) return g_tm_left;
    return (int)(g_tm_end - now) > 0 ? g_tm_end - now : 0;
}

/* alarm sound: three short beeps (waveOut, optional) */
static short g_beep[22050];
static DWORD beep_thread(void *arg) {
    static const short q[8] = { 0, 8485, 12000, 8485, 0, -8485, -12000, -8485 };   /* 1378 Hz at 11025 Hz */
    DWORD wfw[5], hdr[8];
    BYTE *wf = (BYTE *)wfw;
    HANDLE wo = NULL;
    int i, t;
    (void)arg;
    if (!p_waveOutOpen) return 0;
    for (i = 0; i < 22050; i++) g_beep[i] = ((i / 2205) & 1) || i >= 6 * 2205 ? 0 : q[i & 7];
    memset(wf, 0, 20);
    *(WORD *)wf = 1; *(WORD *)(wf + 2) = 1; *(DWORD *)(wf + 4) = 11025; *(DWORD *)(wf + 8) = 22050;
    *(WORD *)(wf + 12) = 2; *(WORD *)(wf + 14) = 16;
    if (p_waveOutOpen(&wo, 0xFFFFFFFFu, wf, 0, 0, 0)) return 0;
    memset(hdr, 0, sizeof hdr);
    hdr[0] = (DWORD)g_beep; hdr[1] = sizeof g_beep;
    if (!p_waveOutPrepareHeader(wo, hdr, 32) && !p_waveOutWrite(wo, hdr, 32))
        for (t = 0; !(hdr[4] & 1) && t < 60; t++) __imp_Sleep(50);
    p_waveOutReset(wo);
    p_waveOutUnprepareHeader(wo, hdr, 32);
    p_waveOutClose(wo);
    return 0;
}

/* ---------------- painting ---------------- */
static void clock_text(WCHAR *o) {
    SYSTEMTIME t;
    __imp_GetLocalTime(&t);
    if (g_clock24) __imp_wsprintfW(o, L"%d:%02d", t.hour, t.minute);
    else __imp_wsprintfW(o, L"%d:%02d %s", t.hour % 12 ? t.hour % 12 : 12, t.minute, t.hour < 12 ? L"AM" : L"PM");
}
static void clock_text_s(WCHAR *o) {                    /* with seconds, for the big clock */
    SYSTEMTIME t;
    __imp_GetLocalTime(&t);
    if (g_clock24) __imp_wsprintfW(o, L"%d:%02d:%02d", t.hour, t.minute, t.second);
    else __imp_wsprintfW(o, L"%d:%02d:%02d", t.hour % 12 ? t.hour % 12 : 12, t.minute, t.second);
}
static void date_text(WCHAR *o) {
    static const WCHAR *const dn[7] = { L"Sunday", L"Monday", L"Tuesday", L"Wednesday", L"Thursday", L"Friday", L"Saturday" };
    static const WCHAR *const mn[12] = { L"January", L"February", L"March", L"April", L"May", L"June", L"July", L"August", L"September", L"October", L"November", L"December" };
    SYSTEMTIME t;
    __imp_GetLocalTime(&t);
    if (t.year < 2020) { o[0] = 0; return; }            /* clock not set yet (starts at 2013-08-08 after power-on) */
    __imp_wsprintfW(o, L"%s, %d %s", dn[t.dow % 7], t.day, mn[(t.month + 11) % 12]);
}
static void m_top(HANDLE dc, const WCHAR *left, int mark, const WCHAR *right);
static void header(HANDLE dc, const WCHAR *title) {    /* every page: the Media pages' top line (title | clock | date) */
    WCHAR d[60], u[60];
    date_text(d);
    m_upper(u, title ? title : L"", 60);
    m_top(dc, u, 0, d);
}
static int media_page(void) { return g_page == PG_BT || g_page == PG_MUSIC || g_page == PG_RADIO || g_page == PG_CD || g_page == PG_AUX || g_page == PG_VIDEO; }
static int cbot(void) { return media_page() || g_page == PG_TOUCH ? g_sh : g_sh - VOL_H; }   /* bottom of a page's own content: the volume strip is below (not on the Media pages) */
static int bar_y(void) { return cbot() - BAR_H + 8; }
static void bar(HANDLE dc, int n, const WCHAR *const *labels, const int *ids, int primary) {
    int gap = 12, w = (g_sw - 24 - gap * (n - 1)) / n, y = bar_y(), i;
    for (i = 0; i < n; i++) button(dc, 12 + i * (w + gap), y, 12 + i * (w + gap) + w, cbot() - 8, labels[i], ids[i], 0, i == primary);
}
static void banner(HANDLE dc, int y) {
    if (!g_banner[0] || (int)(__imp_GetTickCount() - g_banner_until) > 0) { g_banner[0] = 0; return; }
    rrect(dc, 12, y, g_sw - 12, y + 44, b_btn, 10);
    text(dc, g_banner, 28, y, g_sw - 28, y + 44, f_mtab, T->text, DT_ONE);
}

static void tile(HANDLE dc, int l, int t, int r, int b, int id, const WCHAR *label, const WCHAR *sub) {
    int pressed = g_press >= 0 && g_btn[g_press].id == id;
    HANDLE bg = b_tile, ic = pressed ? b_text : b_icon;
    WCHAR u[40];
    add_btn(l, t, r, b, id, 0);
    rrect(dc, l + 2, t + 2, r - 2, b - 2, pressed ? b_line : bg, 12);   /* dark grey, no border */
    icon(dc, id, (l + r) / 2, t + (b - t - 66) / 2, ic, bg);
    m_upper(u, label, 40);
    text(dc, u, l + 2, b - 72, r - 2, b - 40, f_mtab, pressed ? T->text : T->light, DT_C);
    if (sub && sub[0]) text(dc, sub, l + 2, b - 42, r - 2, b - 14, f_mtime, T->dim, DT_C);
}
static void paint_home(HANDLE dc) {
    WCHAR s1[40], s2[40], s3[40], t[40], d[60];
    int g = 12, top = HDR_H + 12, fy = cbot() - 2, h = (fy - 10 - top - g) / 2, w4 = (g_sw - 2 * g - 3 * g) / 4, i;
    WCHAR s4[48];
    date_text(d);
    m_top(dc, d, 0, VERSION);                          /* the Media pages' top line: date | clock | version */
    (void)t;
    if (!g_scanned) wcpy(s1, L"looking...", 40);
    else if (g_navit >= 0) wcpy(s1, L"Navit", 40);
    else wcpy(s1, L"not on SD card", 40);
    __imp_wsprintfW(s2, L"%d on SD card", g_napp);
    if (g_tm_alarm) wcpy(s3, L"timer done!", 40);
    else if (g_tm_run) { fmt_ms(s1, tm_left() + 999, 0); __imp_wsprintfW(s3, L"timer %s", s1); }
    else if (g_sw_run || g_sw_acc) { fmt_ms(s1, sw_ms(), 0); __imp_wsprintfW(s3, L"stopwatch %s", s1); }
    else wcpy(s3, L"timer, stopwatch", 40);
    if (!g_scanned) wcpy(s1, L"looking...", 40);
    else if (g_navit >= 0) wcpy(s1, L"Navit", 40);
    else wcpy(s1, L"not on SD card", 40);
    if (g_cur >= 0 && g_gb) song_name(s4, g_cur, 48); else wcpy(s4, L"BT, SD, radio", 48);
    {
        int w5 = (g_sw - 2 * g - 4 * g) / 5, k;
        static const int ids[5] = { A_NAV, A_MEDIA, A_BT, A_VIDEO, A_CLOCKS };
        for (k = 0; k < 5; k++) {
            int l = g + k * (w5 + g), r = k == 4 ? g_sw - g : l + w5;
            const WCHAR *lab = k == 0 ? L"Navigation" : k == 1 ? L"Media" : k == 2 ? L"Phone" : k == 3 ? L"Video in" : L"Clock";
            const WCHAR *sub = k == 0 ? s1 : k == 1 ? s4 : k == 2 ? L"calls, contacts" : k == 3 ? L"camera / AV-in" : s3;
            tile(dc, l, top, r, top + h, ids[k], lab, sub);
        }
    }
    i = top + h + g;
    {
        int w5 = (g_sw - 2 * g - 4 * g) / 5, k;
        static const int ids[5] = { A_APPS, A_SETTINGS, A_CAR, A_CEPROBE, A_TOUCH };
        (void)w4;
        for (k = 0; k < 5; k++) {
            int l = g + k * (w5 + g), r = k == 4 ? g_sw - g : l + w5;
            const WCHAR *lab = k == 0 ? L"Apps" : k == 1 ? L"Settings" : k == 2 ? L"Car UI" : k == 3 ? L"CE Probe" : L"Touch test";
            const WCHAR *sub = k == 0 ? (g_scanned ? s2 : L"") : k == 1 ? T->name : k == 2 ? L"radio, setup"
                             : k == 3 ? (g_ceprobe >= 0 ? L"explore the unit" : g_scanned ? L"CEProbe.exe missing" : L"") : L"screen check";
            tile(dc, l, i, r, fy - 10, ids[k], lab, sub);
        }
    }
    banner(dc, fy - 54);
}
#define ROW_H 64
static int apps_top(void) { return HDR_H + 8; }
static int apps_rows(void) { return (bar_y() - 8 - apps_top()) / ROW_H; }
static void paint_apps(HANDLE dc) {
    static const WCHAR *const L3[] = { L"Menu", L"Up", L"Down", L"Search again" };
    static const int I3[] = { A_HOME, A_UP, A_DOWN, A_RESCAN };
    int top = apps_top(), rows = apps_rows(), i;
    WCHAR t[MAXP];
    header(dc, L"Apps on the SD card");
    if (!g_napp) text(dc, L"No programs (.exe) found on the SD card. Copy Windows CE programs for ARM onto it.", 24, top, g_sw - 24, top + ROW_H, f_text, T->dim, DT_ONE);
    for (i = 0; i < rows && g_scroll + i < g_napp; i++) {
        App *a = &g_apps[g_scroll + i];
        int y = top + i * ROW_H, pressed = g_press >= 0 && g_btn[g_press].id == A_APP && g_btn[g_press].arg == g_scroll + i;
        add_btn(12, y, g_sw - 12, y + ROW_H - 8, A_APP, g_scroll + i);
        if (LINES) grid_cell(dc, 12, y, g_sw - 12, y + ROW_H - 8);
        if (!LINES || pressed) box(dc, 12, y, g_sw - 12, y + ROW_H - 8, pressed ? b_accent : b_tile, 14);
        rrect(dc, 26, y + 12, 58, y + ROW_H - 20, pressed ? b_text : b_icon, 6);   /* app mark */
        text(dc, a->name, 76, y, 420, y + ROW_H - 8, f_bold, pressed ? T->on_accent : T->text, DT_ONE);
        wcpy(t, a->path, MAXP);
        path_parent(t);
        text(dc, t, 420, y, g_sw - 30, y + ROW_H - 8, f_small, pressed ? T->on_accent : T->dim, DT_R);
    }
    if (g_napp > rows) {
        __imp_wsprintfW(t, L"%d-%d of %d", g_scroll + 1, g_scroll + i, g_napp);
        text(dc, t, 520, 0, g_sw - 140, HDR_H, f_small, T->dim, DT_R);
    }
    bar(dc, 4, L3, I3, -1);
}
/* Clock page: no top bar (the time itself fills the top); every button along the bottom:
   an action row (stopwatch / timer) above the tab row [Home | Clock | Stopwatch | Timer]. */
#define ACT_Y (bar_y() - 64)                           /* action row */
static void row(HANDLE dc, int y, int n, const WCHAR *const *labels, const int *ids, int primary) {
    int gap = 12, w = (g_sw - 24 - gap * (n - 1)) / n, i;
    for (i = 0; i < n; i++) button(dc, 12 + i * (w + gap), y, 12 + i * (w + gap) + w, y + 56, labels[i], ids[i], 0, i == primary);
}
static void clock_tabs(HANDLE dc) {
    static const WCHAR *const tabs[3] = { L"Clock", L"Stopwatch", L"Timer" };
    int gap = 12, w = (g_sw - 24 - 3 * gap) / 4, y = bar_y(), i;
    button(dc, 12, y, 12 + w, cbot() - 8, L"Menu", A_HOME, 0, 0);
    for (i = 0; i < 3; i++) {
        int l = 12 + (i + 1) * (w + gap);
        button(dc, l, y, l + w, cbot() - 8, tabs[i], A_CTAB, i, i == g_ctab);
    }
}
static void paint_stopwatch(HANDLE dc) {
    static const WCHAR *const Lrun[] = { L"Lap", L"Stop" }, *const Lstop[] = { L"Reset", L"Start" };
    static const int Irun[] = { A_SW_LAP, A_SW_GO }, Istop[] = { A_SW_RESET, A_SW_GO };
    WCHAR t[40], l[60];
    int i, n, y;
    fmt_ms(t, sw_ms(), 1);
    text(dc, t, 0, 16, g_nlap ? 520 : g_sw, ACT_Y - 12, f_huge, g_sw_run ? T->text : T->dim, DT_C);
    if (g_nlap) {                                       /* last laps, newest first */
        panel(dc, 530, 16, g_sw - 16, ACT_Y - 12, 16);
        n = (ACT_Y - 12 - 26) / 50;                          /* as many as fit above the buttons */
        if (n > g_nlap) n = g_nlap;
        for (i = 0, y = 26; i < n; i++, y += 50) {
            int k = g_nlap - 1 - i;
            DWORD prev = k ? g_laps[k - 1] : 0;
            fmt_ms(t, g_laps[k] - prev, 1);
            __imp_wsprintfW(l, L"Lap %d", k + 1);
            text(dc, l, 548, y, 640, y + 44, f_text, T->dim, DT_ONE);
            text(dc, t, 640, y, g_sw - 32, y + 44, f_bold, T->text, DT_R);
        }
    }
    row(dc, ACT_Y, 2, g_sw_run ? Lrun : Lstop, g_sw_run ? Irun : Istop, 1);
}
static void paint_timer(HANDLE dc) {
    static const WCHAR *const Lgo[] = { L"Reset", L"Start" }, *const Lrun[] = { L"Reset", L"Pause" }, *const Lok[] = { L"Reset", L"OK" };
    static const int I[] = { A_TM_RESET, A_TM_GO };
    static const int pre[6] = { 1, 3, 5, 10, 15, 30 };
    WCHAR t[40];
    int i, w = (g_sw - 24 - 5 * 12) / 6, y = ACT_Y - 68;
    DWORD left = tm_left();
    int flash = g_tm_alarm && ((__imp_GetTickCount() - g_tm_alarm_t) / 500) % 2 == 0;
    if (flash) fill(dc, 0, 0, g_sw, ACT_Y - 8, b_accent);
    fmt_ms(t, (left + 999) / 1000 * 1000, 0);
    if (!g_tm_run && !g_tm_alarm) {                     /* -1 / +1 beside the time, below the no-touch strip */
        button(dc, 24, HDR_H + 20, 124, HDR_H + 110, L"-1", A_TM_MINUS, 0, 0);
        button(dc, g_sw - 124, HDR_H + 20, g_sw - 24, HDR_H + 110, L"+1", A_TM_PLUS, 0, 0);
    }
    text(dc, g_tm_alarm ? L"Time is up" : t, 136, 16, g_sw - 136, y - 8, g_tm_alarm ? f_title : f_huge, flash ? T->on_accent : T->text, DT_C);
    if (!g_tm_run && !g_tm_alarm)
        for (i = 0; i < 6; i++) {
            __imp_wsprintfW(t, L"%d min", pre[i]);
            button(dc, 12 + i * (w + 12), y, 12 + i * (w + 12) + w, y + 56, t, A_TM_PRESET, pre[i], g_tm_set == (DWORD)pre[i] * 60);
        }
    row(dc, ACT_Y, 2, g_tm_alarm ? Lok : g_tm_run ? Lrun : Lgo, I, 1);
}
static void paint_bigclock(HANDLE dc) {
    WCHAR t[40], d[60];
    clock_text_s(t);
    date_text(d);
    text(dc, t, 0, 24, g_sw, bar_y() - 110, f_huge, T->text, DT_C);
    text(dc, d, 0, bar_y() - 110, g_sw, bar_y() - 40, f_title, T->dim, DT_C);
}
static void paint_clocks(HANDLE dc) {                 /* one page: big clock, stopwatch, timer */
    if (g_ctab == 1) paint_stopwatch(dc);
    else if (g_ctab == 2) paint_timer(dc);
    else paint_bigclock(dc);
    clock_tabs(dc);
}
static void paint_settings(HANDLE dc) {
    static const WCHAR *const L2[] = { L"Menu", L"Close Home" };
    static const int I2[] = { A_HOME, A_CLOSE };
    WCHAR t[300];
    int i, y = HDR_H + 16, w = (g_sw - 24 - (NTHEME - 1) * 12) / NTHEME;
    header(dc, L"Settings");
    text(dc, L"Theme", 24, y, 300, y + 34, f_bold, T->text, DT_ONE);
    y += 40;
    for (i = 0; i < NTHEME; i++) {
        const Theme *th = &g_themes[i];
        HANDLE b1 = __imp_CreateSolidBrush(th->tile), b2 = __imp_CreateSolidBrush(th->accent), b3 = __imp_CreateSolidBrush(th->bg);
        int l = 12 + i * (w + 12);
        add_btn(l, y, l + w, y + 96, A_THEME, i);
        box(dc, l, y, l + w, y + 96, i == g_theme ? b_accent : b_btn, 16);
        box(dc, l + 5, y + 5, l + w - 5, y + 91, b3, 12);
        box(dc, l + 14, y + 14, l + 50, y + 46, b1, 8);   /* tile swatch, accent dot and bar, name below */
        disc(dc, l + 32, y + 30, 8, b2);
        fill(dc, l + 60, y + 26, l + w - 14, y + 34, b2);
        text(dc, th->name, l + 8, y + 52, l + w - 8, y + 86, f_small, th->text, DT_C);
        __imp_DeleteObject(b1); __imp_DeleteObject(b2); __imp_DeleteObject(b3);
    }
    y += 112;
    text(dc, L"Clock", 24, y, 300, y + 54, f_bold, T->text, DT_ONE);
    button(dc, 300, y, 470, y + 54, L"24 hours", A_CLOCK, 1, g_clock24);
    button(dc, 482, y, 652, y + 54, L"12 hours", A_CLOCK, 0, !g_clock24);
    y += 70;
    __imp_wsprintfW(t, L"Home %s  -  settings and log in %s", VERSION, g_dir);
    text(dc, t, 24, y, g_sw - 24, y + 30, f_small, T->dim, DT_ONE);
    banner(dc, bar_y() - 56);
    bar(dc, 2, L2, I2, -1);
}
/* The Media pages' bottom row: Home, then the sources. BT and SD are Home's own pages, Video is the Video page;
   Radio / CD / USB / AUX open the car's own screens (car_source below). */
static const WCHAR *const SRC_L[7] = { L"Menu", L"BT", L"Radio", L"CD", L"AUX", L"SD", L"AV" };   /* the owner's design order */
static const int SRC_A[7] = { 0, 1, 3, 4, 6, 2, 7 };   /* A_SRC args: 1 BT, 2 SD, 3 Radio, 4 CD, 5 USB, 6 AUX, 7 Video */
static void src_bar(HANDLE dc, int active) {
    int gap = 8, w = (g_sw - 24 - 6 * gap) / 7, y = bar_y(), i;
    for (i = 0; i < 7; i++)
        button(dc, 12 + i * (w + gap), y, i == 6 ? g_sw - 12 : 12 + i * (w + gap) + w, cbot() - 8, SRC_L[i], i ? A_SRC : A_HOME, SRC_A[i], SRC_A[i] == active);
}
#define MROW 46                                         /* SD page song list: 6 rows from y 124 */
static int music_top(void) { return 124; }
static int music_rows(void) { return (404 - music_top()) / MROW; }
static void tri_right(HANDLE dc, int x, int cy, int w, int hh, HANDLE br) {   /* triangle pointing right */
    for (int i = 0; i < w; i++) { int k = hh - hh * i / w; fill(dc, x + i, cy - k, x + i + 1, cy + k + 1, br); }
}
static void tri_left(HANDLE dc, int x, int cy, int w, int hh, HANDLE br) {    /* x = right edge */
    for (int i = 0; i < w; i++) { int k = hh - hh * i / w; fill(dc, x - i - 1, cy - k, x - i, cy + k + 1, br); }
}
static void round_btn(HANDLE dc, int cx, int cy, int r, int id, int primary) {
    int pressed = g_press >= 0 && g_btn[g_press].id == id;
    HANDLE bg = (pressed || primary) ? b_accent : b_btn, ic = (pressed || primary) ? b_on : b_text;
    add_btn(cx - r, cy - r, cx + r, cy + r, id, 0);
    disc(dc, cx, cy, r, bg);
    if (id == A_MPLAY) {
        if (g_mplaying) { fill(dc, cx - 11, cy - 14, cx - 3, cy + 15, ic); fill(dc, cx + 4, cy - 14, cx + 12, cy + 15, ic); }
        else tri_right(dc, cx - 8, cy, 22, 15, ic);
    } else if (id == A_MNEXT) { tri_right(dc, cx - 11, cy, 14, 11, ic); fill(dc, cx + 4, cy - 11, cx + 9, cy + 12, ic); }
    else { tri_left(dc, cx + 11, cy, 14, 11, ic); fill(dc, cx - 9, cy - 11, cx - 4, cy + 12, ic); }
}
static int g_mlist;                                     /* SD page shows the song list */
static int g_rlist = 1;                                 /* radio page shows the station list */
/* Box sizes to try (Dec 2026: the 368 x 272 box showed no picture although PAL was found on input 2; maybe the overlay
   refuses to scale down that far). Each size has its own copy: tvd_box.exe (the first), tvd_box1.exe ... Sizes that
   cover the button bar stop by themselves after VBIG_MS. */
#define NVBOX 5
#define VBIG_MS 10000
static const DWORD VBOXES[NVBOX][4] = {                /* left, top, right, bottom */
    { 16, 124, 384, 404 },                             /* 368 x 280: the AV page's box */
    { 0, 0, 800, 480 },                                /* whole screen, through the patched copy */
    { 40, 0, 760, 480 },                               /* 720 x 480: no sideways scaling */
    { 40, 0, 760, 384 },                               /* 720 x 384: above the button bar */
    { 200, 80, 600, 380 },                             /* 400 x 300 */
};
static const WCHAR *const VBOX_L[NVBOX] = { L"368x280", L"800x480", L"720x480", L"720x384", L"400x300" };
static int g_vsz, g_vsz_run;                           /* chosen size; size of the running box */
static int g_vauto;                                    /* show the box by itself on the AV page (set on entering it) */
#define VBOX VBOXES[g_vsz]
/* ---------------- touch screen test ----------------
   Every WM_LBUTTONDOWN / MOUSEMOVE / UP the window gets is kept (the last TP_MAX) and drawn where it landed:
   downs as big dots, moves as small ones (gaps between them show the sampling rate), ups as red squares. Nine
   targets show how far a tap lands from where it was aimed. Taps along the top strip (y < 72) are counted too:
   the unit seems to drop them, this shows whether any arrive. */
#define TP_MAX 1500
typedef struct { short x, y; BYTE kind; } TPt;         /* kind 0 down, 1 move, 2 up */
static TPt g_tp[TP_MAX];
static int g_tpn, g_tph;                               /* count kept, next slot */
static DWORD g_tdowns, g_tmoves, g_tups, g_ttop, g_tstroke, g_tt0, g_tlast_ms, g_tlast_n;
static int g_tx = -1, g_ty, g_tminx, g_tmaxx, g_tminy, g_tmaxy, g_tdown;
static int g_tgt_dx[9], g_tgt_dy[9];
static BYTE g_tgt_hit[9];
static const short TGT_X[3] = { 30, 400, 770 }, TGT_Y[3] = { 30, 240, 450 };
static HANDLE tb_grid, tb_move, tb_down, tb_up, tb_cross, tb_tgt, tb_hit, tb_top;
static void touch_clear(void) {
    g_tpn = g_tph = 0; g_tdowns = g_tmoves = g_tups = g_ttop = 0; g_tx = -1; g_tdown = 0; g_tlast_n = 0;
    memset(g_tgt_hit, 0, sizeof g_tgt_hit);
}
static void touch_event(int x, int y, int kind) {
    TPt *p = &g_tp[g_tph];
    p->x = (short)x; p->y = (short)y; p->kind = (BYTE)kind;
    g_tph = (g_tph + 1) % TP_MAX;
    if (g_tpn < TP_MAX) g_tpn++;
    if (g_tdowns + g_tmoves + g_tups == 0) { g_tminx = g_tmaxx = x; g_tminy = g_tmaxy = y; }
    if (x < g_tminx) g_tminx = x;
    if (x > g_tmaxx) g_tmaxx = x;
    if (y < g_tminy) g_tminy = y;
    if (y > g_tmaxy) g_tmaxy = y;
    g_tx = x; g_ty = y;
    if (kind == 0) {
        int i, best = -1, bd = 45 * 45;
        g_tdowns++; g_tdown = 1; g_tstroke = 1; g_tt0 = __imp_GetTickCount();
        if (y < HDR_H) g_ttop++;
        for (i = 0; i < 9; i++) {                       /* the nearest target within 45 px takes the tap */
            int dx = x - TGT_X[i % 3], dy = y - TGT_Y[i / 3], d = dx * dx + dy * dy;
            if (d < bd) { bd = d; best = i; }
        }
        if (best >= 0) { g_tgt_hit[best] = 1; g_tgt_dx[best] = x - TGT_X[best % 3]; g_tgt_dy[best] = y - TGT_Y[best / 3]; }
    } else if (kind == 1) { g_tmoves++; g_tstroke++; }
    else { g_tups++; g_tdown = 0; g_tstroke++; g_tlast_n = g_tstroke; g_tlast_ms = __imp_GetTickCount() - g_tt0; }
}
static void paint_touch(HANDLE dc) {
    WCHAR t[80];
    int i, k, n, bw = 140, by = 424;
    if (!tb_down) {                                    /* data colours: down, up, hit (the rest is the theme) */
        tb_down = __imp_CreateSolidBrush(0x00FFB040); tb_up = __imp_CreateSolidBrush(0x003030F0); tb_hit = __imp_CreateSolidBrush(0x0040D040);
    }
    tb_grid = b_track; tb_move = b_light; tb_cross = b_line; tb_tgt = b_dim; tb_top = b_tile;
    fill(dc, 0, 0, g_sw, g_sh, b_bg);
    fill(dc, 0, 0, g_sw, HDR_H, tb_top);               /* the top strip the unit seems to ignore */
    for (i = 80; i < g_sw; i += 80) fill(dc, i, 0, i + 1, g_sh, tb_grid);
    for (i = 80; i < g_sh; i += 80) fill(dc, 0, i, g_sw, i + 1, tb_grid);
    fill(dc, 0, HDR_H, g_sw, HDR_H + 1, tb_cross);
    __imp_wsprintfW(t, L"Top strip (y < %d): %u taps", HDR_H, g_ttop);
    text(dc, t, 130, 0, 380, HDR_H, f_small, T->dim, DT_ONE);
    for (i = 0; i < 9; i++) {                           /* targets */
        int cx = TGT_X[i % 3], cy = TGT_Y[i / 3];
        HANDLE c = g_tgt_hit[i] ? tb_hit : tb_tgt;
        fill(dc, cx - 18, cy, cx + 19, cy + 1, c);
        fill(dc, cx, cy - 18, cx + 1, cy + 19, c);
        ring(dc, cx, cy, 10, 2, c, b_bg);
        if (g_tgt_hit[i]) {
            int tl = cx + 16, tr = cx + 120;
            __imp_wsprintfW(t, L"%d, %d", g_tgt_dx[i], g_tgt_dy[i]);
            if (cx > 600) { tl = cx - 120; tr = cx - 16; }
            text(dc, t, tl, cy + (cy > 400 ? -34 : 6), tr, cy + (cy > 400 ? -8 : 32), f_small, RGBc(64, 208, 64), cx > 600 ? DT_R : DT_ONE);
        }
    }
    if (g_tx >= 0) {                                    /* crosshair through the last point */
        fill(dc, 0, g_ty, g_sw, g_ty + 1, tb_cross);
        fill(dc, g_tx, 0, g_tx + 1, g_sh, tb_cross);
    }
    n = g_tpn;
    for (k = 0; k < n; k++) {                           /* oldest first, so the newest is on top */
        const TPt *p = &g_tp[(g_tph - n + k + TP_MAX) % TP_MAX];
        int r = p->kind == 0 ? 5 : p->kind == 2 ? 4 : 1;
        fill(dc, p->x - r, p->y - r, p->x + r + 1, p->y + r + 1, p->kind == 0 ? tb_down : p->kind == 2 ? tb_up : tb_move);
    }
    /* readout in the middle */
    if (g_tx >= 0) __imp_wsprintfW(t, L"x %d   y %d   %s", g_tx, g_ty, g_tdown ? L"down" : L"up");
    else wcpy(t, L"Touch anywhere. Tap the targets.", 80);
    text(dc, t, 100, 120, g_sw - 100, 160, f_bold, T->text, DT_C);
    __imp_wsprintfW(t, L"downs %u   moves %u   ups %u", g_tdowns, g_tmoves, g_tups);
    text(dc, t, 100, 290, g_sw - 100, 318, f_small, T->light, DT_C);
    if (g_tdowns) {
        __imp_wsprintfW(t, L"seen x %d..%d   y %d..%d", g_tminx, g_tmaxx, g_tminy, g_tmaxy);
        text(dc, t, 100, 318, g_sw - 100, 346, f_small, T->light, DT_C);
    }
    if (g_tlast_n && g_tlast_ms) {
        __imp_wsprintfW(t, L"last stroke: %u points in %u ms (%u per second)", g_tlast_n, g_tlast_ms, g_tlast_n * 1000 / g_tlast_ms);
        text(dc, t, 100, 346, g_sw - 100, 374, f_small, T->light, DT_C);
    }
    button(dc, 70, by, 70 + bw, g_sh - 8, L"Menu", A_HOME, 0, 0);
    button(dc, 80 + bw, by, 80 + 2 * bw, g_sh - 8, L"Clear", A_TCLEAR, 0, 0);
}
static void vol_strip(HANDLE dc);
static void paint_bt(HANDLE dc);
static void paint_sd(HANDLE dc);
static void paint_av(HANDLE dc);
static void paint_radio(HANDLE dc);
static void paint_cd(HANDLE dc);
static void paint_aux(HANDLE dc);
static void paint(HANDLE dc) {
    g_nbtn = 0;
    __imp_SelectObject(dc, __imp_GetStockObject(8));    /* NULL_PEN: shapes without outlines */
    fill(dc, 0, 0, g_sw, g_sh, b_bg);
    switch (g_page) {
    case PG_APPS: paint_apps(dc); break;
    case PG_CLOCKS: paint_clocks(dc); break;
    case PG_SETTINGS: paint_settings(dc); break;
    case PG_VIDEO: paint_av(dc); break;
    case PG_RADIO: paint_radio(dc); break;
    case PG_CD: paint_cd(dc); break;
    case PG_AUX: paint_aux(dc); break;
    case PG_TOUCH: paint_touch(dc); break;
    case PG_MUSIC: paint_sd(dc); break;
    case PG_BT: case PG_PHONE: paint_bt(dc); break;
    default: paint_home(dc); break;
    }
    if (g_page == PG_APPS) banner(dc, bar_y() - 56);
    if (!media_page() && g_page != PG_TOUCH) vol_strip(dc);
}
static void on_paint(HANDLE hwnd) {
    PAINTSTRUCT ps;
    HANDLE dc = __imp_BeginPaint(hwnd, &ps);
    if (!g_backdc) {
        g_backdc = __imp_CreateCompatibleDC(dc);
        g_backbmp = __imp_CreateCompatibleBitmap(dc, g_sw, g_sh);
        if (g_backdc && g_backbmp) __imp_SelectObject(g_backdc, g_backbmp);
        else { if (g_backdc) __imp_DeleteDC(g_backdc); g_backdc = NULL; }
    }
    if (g_backdc) {
        __imp_SetBkMode(g_backdc, 1);
        paint(g_backdc);
        __imp_BitBlt(dc, 0, 0, g_sw, g_sh, g_backdc, 0, 0, 0x00CC0020);
    } else { __imp_SetBkMode(dc, 1); paint(dc); }
    __imp_EndPaint(hwnd, &ps);
}

/* ---------------- showing / hiding ---------------- */
static DWORD g_hidden_at, g_away_until;                 /* when we hid; ignore NAVI re-launches until (programs) */
static int g_away_for_car;
static DWORD g_shown_at;                               /* when Home was last shown */
static void show_again(void) {
    g_shown_at = __imp_GetTickCount();
    if (g_page == PG_VIDEO) g_vauto = 1;               /* back on the AV page (also after full screen): the box again */
    __imp_ShowWindow(g_hwnd, 5);
    if (p_SetWindowPos) p_SetWindowPos(g_hwnd, (HANDLE)-1, 0, 0, 0, 0, 0x43 /* NOMOVE|NOSIZE|SHOWWINDOW */);
    __imp_SetForegroundWindow(g_hwnd);
    redraw();
}
static void video_box_off(void);
static void hide(int for_car, DWORD keep_hidden_ms) {
    video_box_off();                                   /* the overlay would stay on screen over the car */
    g_hidden_at = __imp_GetTickCount();
    g_away_until = g_hidden_at + keep_hidden_ms;
    g_away_for_car = for_car;
    __imp_ShowWindow(g_hwnd, 0);
}
static void launch(int i) {
    PROCESS_INFORMATION pi;
    if (i < 0 || i >= g_napp) return;
    memset(&pi, 0, sizeof pi);
    if (!__imp_CreateProcessW(g_apps[i].path, NULL, NULL, NULL, 0, 0, NULL, NULL, NULL, &pi)) {
        WCHAR t[200];
        __imp_wsprintfW(t, L"Could not start %s (error %u)", g_apps[i].name, __imp_GetLastError());
        say(t);
        return;
    }
    if (pi.hThread) __imp_CloseHandle(pi.hThread);
    if (pi.hProcess) __imp_CloseHandle(pi.hProcess);
    LOG(LV_OK, L"Started %s", g_apps[i].path);
    hide(0, 8000);                                     /* the car app may re-launch us right away: stay away for 8 s */
}

/* ---------------- video input ----------------
   The unit's ROM has MTK's CVBS-in demo, \Windows\tvd_service.exe (window class "tvd_demo"). It drives
   only the video decoder (TVD1:) and the display overlay, never the audio, so Bluetooth music keeps
   playing (the car's own AV-IN screen switches the audio source too). It takes the registered message
   "tvdctrlmsg": wParam = CHA port << 16 | CHB port, lParam = CHA output << 16 | CHB output
   (output 1 = front screen, 0 = none; port 5 = none); 0xFFFF, 0xFFFF makes it quit. A tap on its
   window stops the picture and hides the window. Worked out from tvd_service.exe and its test GUI
   tvd_tc_vfy.exe (Dec 2026); see docs/device.md. */
#define TVD_EXE L"\\Windows\\tvd_service.exe"
/* Picture in a box: tvd_service shows its overlay with IDirectDrawSurface::UpdateOverlay(NULL, primary, NULL, SHOW)
   (VA 0x12f40, the only call that shows it): no destination rectangle, so full screen. Home keeps a copy on the card,
   \SDMMC\Home\tvd_box.exe, where that `mov r3, #0` (file 0x2340) is `sub r3, pc, #0x1c20`, a pointer to VBOX below,
   stored over the debug string "Release Rear end video Surface Success!" (VA 0x11328, file 0x728; only ever logged).
   The ROM program is never changed; the copy is only made when both original words match. In the box mode Home
   hides tvd's window (its window procedure only reacts to taps, double clicks and "tvdctrlmsg") and keeps the screen
   and the taps; the overlay covers just the box. */
#define TVD_SIZE  17920
#define TVD_INS   0x2340
#define TVD_RECT  0x728
static int g_vmode, g_vwant_mode = -1;                 /* g_vmode: what we started, 0 full screen, 1 box */
static DWORD g_vt0, g_vfound;
static UINT g_tvdmsg;
static DWORD g_tvdw[(TVD_SIZE + 3) / 4];
static HANDLE tvd_window(void) { return __imp_FindWindowW(L"tvd_demo", NULL); }
static void video_quit(HANDLE w) {                     /* let tvd_service release the decoder (the reversing camera needs it) */
    if (w && g_tvdmsg && p_PostMessageW) p_PostMessageW(w, g_tvdmsg, 0xFFFF, 0xFFFF);
}
static DWORD le32(const BYTE *p) { return (DWORD)p[0] | (DWORD)p[1] << 8 | (DWORD)p[2] << 16 | (DWORD)p[3] << 24; }
static int tvd_box_exe(WCHAR *out) {                   /* the patched copy, made (or checked) on the card */
    static const char rel[8] = { 'R', 'e', 'l', 'e', 'a', 's', 'e', ' ' };
    BYTE *b = (BYTE *)g_tvdw;
    DWORD got = 0;
    HANDLE h;
    int i, ok;
    WCHAR nm[40];
    __imp_wsprintfW(nm, L"tvd_box_%d_%d_%d_%d.exe", VBOX[0], VBOX[1], VBOX[2], VBOX[3]);   /* one copy per rectangle */
    path_join(out, g_dir, nm);
    h = fopen_r(out);
    if (h != INVALID_HANDLE) {                         /* already made: use it only if it is ours with this size, never replace it */
        ok = __imp_ReadFile(h, b, TVD_SIZE, &got, NULL) && got == TVD_SIZE && le32(b + TVD_INS) == 0xE24F3D70u;
        for (i = 0; ok && i < 4; i++) ok = le32(b + TVD_RECT + 4 * i) == VBOX[i];
        __imp_CloseHandle(h);
        if (!ok) LOG(LV_WARN, L"Video: %s is not the expected copy: left as it is", out);
        return ok;
    }
    h = fopen_r(TVD_EXE);
    if (h == INVALID_HANDLE) return 0;
    ok = __imp_ReadFile(h, b, TVD_SIZE + 1, &got, NULL) && got == TVD_SIZE;
    __imp_CloseHandle(h);
    if (!ok || le32(b + TVD_INS) != 0xE3A03000u) { LOG(LV_WARN, L"Video: tvd_service.exe is not the known one: no picture in a box"); return 0; }
    for (i = 0; i < 8; i++) if (b[TVD_RECT + 2 * i] != (BYTE)rel[i] || b[TVD_RECT + 2 * i + 1]) { LOG(LV_WARN, L"Video: tvd_service.exe text differs: no box"); return 0; }
    b[TVD_INS] = 0x70; b[TVD_INS + 1] = 0x3D; b[TVD_INS + 2] = 0x4F; b[TVD_INS + 3] = 0xE2;   /* sub r3, pc, #0x1c20 */
    for (i = 0; i < 16; i++) b[TVD_RECT + i] = (BYTE)(VBOX[i / 4] >> (8 * (i % 4)));
    h = fopen_w(out, 0);
    if (h == INVALID_HANDLE) { LOGERR(L"Video: writing tvd_box.exe"); return 0; }
    ok = __imp_WriteFile(h, b, TVD_SIZE, &got, NULL) && got == TVD_SIZE;
    __imp_CloseHandle(h);
    LOG(ok ? LV_OK : LV_ERR, L"Video: made %s (picture in a box)", out);
    return ok;
}
static void video_send(HANDLE w) {
    if (!p_PostMessageW(w, g_tvdmsg, ((DWORD)g_vport << 16) | 5, 1u << 16)) {
        LOGERR(L"Video: sending the start message");
        say(L"The video program did not take the command.");
        g_vstate = V_IDLE;
        return;
    }
    if (g_vmode) LOG(LV_OK, L"Video: input %d in the box %s", g_vport, VBOX_L[g_vsz_run]);
    else LOG(LV_OK, L"Video: input %d on the front screen", g_vport);
    g_banner[0] = 0;
    g_vt0 = __imp_GetTickCount();
    if (g_vmode) {                                     /* box: Home stays in front and gets the taps */
        __imp_ShowWindow(w, 0);
        if (p_SetWindowPos) p_SetWindowPos(g_hwnd, (HANDLE)-1, 0, 0, 0, 0, 0x43);
        __imp_SetForegroundWindow(g_hwnd);
        g_vstate = V_BOX;
        redraw();
        return;
    }
    if (p_SetWindowPos) p_SetWindowPos(w, (HANDLE)-1, 0, 0, 0, 0, 0x43);    /* above the car app, so it gets the tap */
    __imp_SetForegroundWindow(w);
    g_vstate = V_SHOWING;
    hide(0, 2000);
}
static void video_start(int box) {
    PROCESS_INFORMATION pi;
    WCHAR exe[MAXP];
    HANDLE w;
    if (!exists(TVD_EXE)) { say(L"This unit has no \\Windows\\tvd_service.exe: video input is not available."); return; }
    if (!g_tvdmsg && p_RegisterWindowMessageW) g_tvdmsg = p_RegisterWindowMessageW(L"tvdctrlmsg");
    if (!g_tvdmsg || !p_PostMessageW) { say(L"Video input: the system lacks RegisterWindowMessage / PostMessage."); return; }
    save_settings();
    w = tvd_window();
    if (w) {                                           /* running: reuse it if it is the right one, else restart */
        if (g_vstate != V_IDLE && g_vmode == box) { video_send(w); return; }
        video_quit(w);
        g_vwant_mode = box; g_vstate = V_QUITTING; g_vt0 = __imp_GetTickCount();
        return;
    }
    if (box) { if (!tvd_box_exe(exe)) { say(L"Can't make the picture-in-a-box copy (see the log): use Full screen."); return; } }
    else wcpy(exe, TVD_EXE, MAXP);
    memset(&pi, 0, sizeof pi);
    if (!__imp_CreateProcessW(exe, NULL, NULL, NULL, 0, 0, NULL, NULL, NULL, &pi)) {
        WCHAR t[120];
        __imp_wsprintfW(t, L"Could not start the video program (error %u)", __imp_GetLastError());
        say(t);
        return;
    }
    if (pi.hThread) __imp_CloseHandle(pi.hThread);
    if (pi.hProcess) __imp_CloseHandle(pi.hProcess);
    LOG(LV_INFO, L"Video: started %s", exe);
    g_vmode = box;
    g_vsz_run = g_vsz;
    g_vstate = V_STARTING;
    g_vt0 = __imp_GetTickCount();
    g_vfound = 0;
    say(L"Starting the video input...");
}
static void video_stop(void);
static void video_box_off(void) { if (g_vstate == V_BOX) video_stop(); }
static void video_stop(void) {                         /* end the picture (box or full screen) */
    if (g_vstate == V_IDLE) return;
    video_quit(tvd_window());
    g_vstate = V_IDLE;
    g_vwant_mode = -1;
    LOG(LV_INFO, L"Video: stopped");
}
/* Snapshot: the overlay is not in any window, so a screen grab can't see it. tvd_service keeps its frame buffer
   description in .data (the same in tvd_box.exe): 0x152A0 = 60 bytes from the decoder driver, logged as PhyY, VirY,
   PhyC, VirC; 0x15168 = width, height (720 x 576 PAL / 480 NTSC). Home only reads them with ReadProcessMemory
   (passive, no IOCTL) and writes snap_<time>.bmp (colour assumes a Y plane plus interleaved CbCr), the raw planes
   (.yuv) and the descriptor (.txt) to \SDMMC\Home\snapshots, so the colour order can be fixed from a device run. */
#define TVD_DESC 0x152A0u
#define TVD_SIZEV 0x15168u
#define SNAP_W 720
#define SNAP_H 576
static BYTE g_snapy[SNAP_W * SNAP_H], g_snapc[SNAP_W * SNAP_H];
static BYTE clamp8(int v) { return (BYTE)(v < 0 ? 0 : v > 255 ? 255 : v); }
static int snap_read(HANDLE p, DWORD at, BYTE *out, DWORD n) {   /* in 4 KB pieces so one bad page only loses its part */
    DWORD off, got, ok = 0;
    for (off = 0; off < n; off += 4096) {
        DWORD k = n - off < 4096 ? n - off : 4096;
        got = 0;
        if (p_ReadProcessMemory(p, (const void *)(at + off), out + off, k, &got) && got == k) ok += k;
    }
    return ok == n;
}
static void video_snap(void) {
    HANDLE w = tvd_window(), p;
    DWORD pid = 0, d[15], sz[3], i, x, y, ny, nc;
    WCHAR dir[MAXP], base[MAXP], f[MAXP], t[200], st[24];
    HANDLE h;
    int okc;
    if (!w || !p_GetWindowThreadProcessId || !p_OpenProcess || !p_ReadProcessMemory) { say(L"Snapshot: no video running."); return; }
    p_GetWindowThreadProcessId(w, &pid);
    p = pid ? p_OpenProcess(0x1F0FFF, 0, pid) : NULL;
    if (!p) { LOGERR(L"Snapshot: opening tvd_service"); say(L"Snapshot: can't open the video program."); return; }
    if (!snap_read(p, TVD_DESC, (BYTE *)d, 60) || !snap_read(p, TVD_SIZEV, (BYTE *)sz, 12)) {
        __imp_CloseHandle(p); say(L"Snapshot: can't read the video program's frame info."); return;
    }
    if (sz[0] != SNAP_W || (sz[1] != 480 && sz[1] != 576)) { sz[0] = SNAP_W; sz[1] = 480; }
    path_join(dir, g_dir, L"snapshots"); make_dirs(dir);
    stamp(st); __imp_wsprintfW(f, L"snap_%s", st); path_join(base, dir, f);
    wcpy(f, base, MAXP); wcat(f, L".txt", MAXP);
    if ((h = fopen_w(f, 0)) != INVALID_HANDLE) {
        __imp_wsprintfW(t, L"tvd frame info (0x152A0), size %dx%d mode %d", sz[0], sz[1], sz[2]); fputln(h, t);
        for (i = 0; i < 15; i++) { __imp_wsprintfW(t, L"+%02x %08x", i * 4, d[i]); fputln(h, t); }
        __imp_CloseHandle(h);
    }
    ny = sz[0] * sz[1]; nc = ny;                       /* read up to a 4:2:2 chroma plane; 4:2:0 uses half */
    if (!d[1] || !snap_read(p, d[1], g_snapy, ny)) {
        __imp_CloseHandle(p);
        LOG(LV_WARN, L"Snapshot: frame memory at %x not readable", d[1]);
        say(L"Snapshot: frame memory not readable here (info saved in Home\\snapshots)."); return;
    }
    okc = d[3] && snap_read(p, d[3], g_snapc, nc / 2);
    if (okc && !snap_read(p, d[3] + nc / 2, g_snapc + nc / 2, nc / 2)) memset(g_snapc + nc / 2, 128, nc / 2);
    __imp_CloseHandle(p);
    if (!okc) memset(g_snapc, 128, nc);                /* grey picture when the colour plane can't be read */
    wcpy(f, base, MAXP); wcat(f, L".yuv", MAXP);
    if ((h = fopen_w(f, 0)) != INVALID_HANDLE) {
        __imp_WriteFile(h, g_snapy, ny, &x, NULL); __imp_WriteFile(h, g_snapc, nc, &x, NULL); __imp_CloseHandle(h);
    }
    wcpy(f, base, MAXP); wcat(f, L".bmp", MAXP);
    if ((h = fopen_w(f, 0)) == INVALID_HANDLE) { LOGERR(L"Snapshot: writing the picture"); say(L"Snapshot: can't write to the card."); return; }
    {
        DWORD hd[14], row = sz[0] * 3;
        BYTE line[SNAP_W * 3], *b = (BYTE *)hd;
        memset(hd, 0, sizeof hd);
        hd[0] = 0x4D420000u;                           /* "BM" at bytes 2..3 of hd[0]; written from byte 2 */
        hd[1] = 54 + row * sz[1]; hd[3] = 54; hd[4] = 40; hd[5] = sz[0]; hd[6] = sz[1]; hd[7] = 1 | 24 << 16;
        hd[9] = row * sz[1];
        __imp_WriteFile(h, b + 2, 54, &x, NULL);
        for (y = sz[1]; y-- > 0;) {                   /* bottom-up */
            const BYTE *py = g_snapy + y * sz[0], *pc = g_snapc + (y / 2) * sz[0];
            for (x = 0; x < sz[0]; x++) {
                int Y = py[x], U = pc[x & ~1u] - 128, V = pc[x | 1] - 128;
                line[3 * x]     = clamp8(Y + ((454 * U) >> 8));
                line[3 * x + 1] = clamp8(Y - ((88 * U + 183 * V) >> 8));
                line[3 * x + 2] = clamp8(Y + ((359 * V) >> 8));
            }
            __imp_WriteFile(h, line, row, &x, NULL);
        }
        __imp_CloseHandle(h);
    }
    __imp_wsprintfW(t, L"Snapshot saved in Home\\snapshots as snap_%s.bmp%s", st, okc ? L"" : L" (no colour)");
    say(t);
}
static void video_tick(DWORD now) {                    /* 100 ms timer */
    HANDLE w;
    if (g_vstate == V_IDLE) {                          /* AV page just opened: start the picture in the box once */
        if (g_vauto && g_page == PG_VIDEO && p_IsWindowVisible && p_IsWindowVisible(g_hwnd)) { g_vauto = 0; video_start(1); redraw(); }
        return;
    }
    w = tvd_window();
    if (g_vstate == V_QUITTING) {                      /* switching programs: wait until the old one is gone */
        if (!w) { int m = g_vwant_mode; g_vstate = V_IDLE; g_vwant_mode = -1; if (m >= 0) video_start(m); }
        else if (now - g_vt0 > 4000) { g_vstate = V_IDLE; say(L"The video program did not close: try again."); }
        return;
    }
    if (g_vstate == V_STARTING) {
        if (w) {                                       /* it hides its window once while starting: wait a moment */
            if (!g_vfound) g_vfound = now;
            if (now - g_vfound > 800) video_send(w);
        } else if (now - g_vt0 > 6000) { g_vstate = V_IDLE; say(L"The video program did not open a window."); }
        return;
    }
    if (g_vstate == V_BOX) {                           /* the box lives only on the Video page while Home shows */
        if (!w) { g_vstate = V_IDLE; redraw(); return; }
        if (g_page != PG_VIDEO || !(p_IsWindowVisible && p_IsWindowVisible(g_hwnd))) video_stop();
        else if (VBOXES[g_vsz_run][3] > 410 && now - g_vt0 > VBIG_MS) {   /* it covers the buttons: end the test */
            video_stop();
            say(L"Test size ended after 10 s. Did you see a picture?");
        }
        return;
    }
    /* full screen: done when the user tapped the picture (window hidden) or the program ended */
    if (w && now - g_vt0 < 1500) return;               /* give it time to show its window */
    if (w && p_IsWindowVisible && p_IsWindowVisible(w)) return;
    video_quit(w);
    g_vstate = V_IDLE;
    LOG(LV_INFO, L"Video: closed");
    g_page = PG_VIDEO;
    g_away_until = 0;
    show_again();
}

/* ---------------- car volume ----------------
   The car app (window class MtkGps, \Windows\MTK_v1.exe or CE Probe's copy) keeps its volume at 0x31CDD68:
   +0xA4 level, +0xA8 maximum, +0x88 mute. Its key handler (0x1CDAC, run from its timer) takes a key from the MCU
   buffer at 0x31CD770: +0x13 | +0x15 | +0x14 << 8 once +0x12 is 1, then clears +0x12. Volume down = 0x224,
   up = 0x234: the same keys the knob sends, so the car changes the level, saves it and shows its sheet as usual.
   Home reads the level, and (owner's OK, Dec 9 2026) writes one key at a time into that buffer. All addresses are
   in the app's .data (no ASLR, the same in the copy); before writing anything Home checks that the handler's
   literal pool really points at 0x31CD770, so another firmware is only ever read, never written. docs/device.md 12. */
#define CAR_VOL   0x31CDD68u
#define CAR_KEYS  0x31CD770u
#define CAR_CHECK 0x1D920u                                  /* ldr r5, =0x31CD770 in the key handler */
static HANDLE g_carproc;
static DWORD g_carpid, g_vsent, g_vwant_t;
static int g_vlev = -1, g_vmax, g_vmute, g_vok, g_vwant = -1, g_vdrag, g_carknown;
static int car_read(DWORD at, void *out, DWORD n) {
    DWORD got = 0;
    return g_carproc && p_ReadProcessMemory && p_ReadProcessMemory(g_carproc, (const void *)at, out, n, &got) && got == n;
}
static void car_open(void) {                           /* find the car app, (re)open it when it changed */
    HANDLE w = __imp_FindWindowW(L"MtkGps", NULL);
    DWORD pid = 0, lit = 0;
    if (w && p_GetWindowThreadProcessId) p_GetWindowThreadProcessId(w, &pid);
    if (pid == g_carpid && g_carproc) return;
    if (g_carproc) __imp_CloseHandle(g_carproc);
    g_carproc = NULL; g_carpid = pid; g_vok = 0; g_vwant = -1; g_carknown = 0;
    if (!pid || !p_OpenProcess) return;
    g_carproc = p_OpenProcess(0x1F0FFF, 0, pid);
    if (!g_carproc) { LOGERR(L"Car volume: opening the car app"); return; }
    g_carknown = car_read(CAR_CHECK, &lit, 4) && lit == CAR_KEYS;
    g_vok = g_carknown && p_WriteProcessMemory;
    LOG(LV_INFO, L"Car volume: car app %x found, volume keys %s", pid, g_vok ? L"on" : L"off (not the known car app: level read only)");
}
static int car_vol_read(void) {                         /* 1 when what is shown changed */
    DWORD lev = 0, max = 0, mute = 0;
    int l = -1, m = 0, mu = 0;
    car_open();
    if (car_read(CAR_VOL + 0xA4, &lev, 4) && car_read(CAR_VOL + 0xA8, &max, 4) && car_read(CAR_VOL + 0x88, &mute, 4)
        && max >= 1 && max <= 100 && lev <= max) { l = (int)lev; m = (int)max; mu = (mute & 0xFF) != 0; }
    if (l == g_vlev && m == g_vmax && mu == g_vmute) return 0;
    g_vlev = l; g_vmax = m; g_vmute = mu;
    return 1;
}
static void car_vol_step(DWORD now) {                   /* one key toward g_vwant once the car took the last one */
    BYTE busy = 1, key[3];
    if (g_vwant < 0) return;
    if (!g_vok || g_vlev < 0 || (g_vwant == g_vlev && !g_vmute) || now - g_vwant_t > 4000) { g_vwant = -1; return; }
    if (now - g_vsent < 90 || !car_read(CAR_KEYS + 0x12, &busy, 1) || busy) return;
    key[0] = g_vwant > g_vlev || (g_vmute && g_vwant >= g_vlev) ? 0x34 : 0x24;   /* +0x13: 0x234 up / 0x224 down */
    key[1] = 0x02; key[2] = 0;                                                   /* +0x14, +0x15 */
    busy = 1;
    if (p_WriteProcessMemory(g_carproc, (void *)(CAR_KEYS + 0x13), key, 3, NULL)
        && p_WriteProcessMemory(g_carproc, (void *)(CAR_KEYS + 0x12), &busy, 1, NULL)) g_vsent = now;
    else { LOGERR(L"Car volume: writing the key"); g_vwant = -1; }
}
static void car_vol_set(int want) {
    if (!g_vok || g_vlev < 0) { say(g_carpid ? L"Volume: this car app is not the known one; Home only shows its level." : L"Volume: the car app is not running."); return; }
    if (want < 0) want = 0;
    if (want > g_vmax) want = g_vmax;
    g_vwant = want;
    g_vwant_t = __imp_GetTickCount();
    car_vol_step(g_vwant_t);
}
/* Car sources [likely, from code, Dec 10; docs/device.md 12]. The car app's key handler (0x1cdac) opens screens with
   GotoWin (0x27d7c, window ids 1 Navi, 2 Radio, 3 Disc, 4 USB, 5 USB2, 6 SD, 7 BT, 9 AUX, 10 AV-in) for these MCU key
   codes: 0xC11 Radio, 0xA11 Disc, 0x17FF USB (USB2 when USB is missing), 0x18FF SD, 0x912 MODE (next source that is
   on). 0x31CDD68 +0 holds the current source (1 radio, 2 disc, 3 USB, 4 SD, 5 BT, 6 DTV, 8 AUX, 9 AV-in, 10 iPod,
   15 USB2). AUX has no key: MODE until the source is 8, only if the car's main-icon list (0x31CFA60 +0x10, 30 window
   ids, Factory set: Main icon) has AUX (9). Keys go through the same buffer as the volume keys (only the known car app). */
#define CAR_SRC_CFG 0x31CFA60u
static DWORD g_ckey, g_ckey_t, g_auxt;
static int g_auxwant, g_auxtries;
static int car_key_put(DWORD code) {                    /* 1 written, 0 the car has not taken the last key yet, -1 failed */
    BYTE busy = 1, key[3];
    if (!g_vok || !car_read(CAR_KEYS + 0x12, &busy, 1)) return -1;
    if (busy) return 0;
    key[0] = (BYTE)code; key[1] = (BYTE)(code >> 8); key[2] = 0;
    busy = 1;
    if (p_WriteProcessMemory(g_carproc, (void *)(CAR_KEYS + 0x13), key, 3, NULL)
        && p_WriteProcessMemory(g_carproc, (void *)(CAR_KEYS + 0x12), &busy, 1, NULL)) { g_vsent = __imp_GetTickCount(); return 1; }
    LOGERR(L"Car key: writing");
    return -1;
}
static void car_src_tick(DWORD now);
/* A queue of car keys for the Radio / CD / AUX pages. Besides keys it holds steps: wait until the car's source is n,
   wait some ms, and NAVI. NAVI (0x811) makes the car go to its navigation screen, which starts GOCE.exe: Home
   comes back (WM_COMEBACK) on the page it was on. The car shows its own screen on the OSD layer above every window
   whenever it changes source or band, so those go: hide Home, keys, NAVI. */
#define KQ_WAITSRC 0x10000u                             /* | source: wait until 0x31CDD68 +0 is that (at most 4 s) */
#define KQ_DELAY   0x20000u                             /* | ms */
#define KQ_NAVI    0x30000u
#define KQ_BAND    0x40000u                             /* | 0 FM, 1 AM: band key 0xC11 until the band is that (car radio screen up) */
#define CAR_RADIO 0x31CFFC8u
#define RADIO_LIT 0x1D8D8u
static int g_kq_bands;
static DWORD g_kq[10], g_kq_t;
static int g_kqn;
static void kq_add(DWORD c) {
    if (g_kqn >= 10) return;
    if (!g_kqn) g_kq_t = __imp_GetTickCount();
    g_kq[g_kqn++] = c;
}
static void kq_pop(DWORD now) {
    int i;
    for (i = 1; i < g_kqn; i++) g_kq[i - 1] = g_kq[i];
    if (g_kqn) g_kqn--;
    g_kq_t = now;
}
static void kq_tick(DWORD now) {
    DWORD c, el;
    int r;
    if (!g_kqn || g_ckey || g_auxwant) return;          /* a source key / the AUX MODE steps go first */
    c = g_kq[0]; el = now - g_kq_t;
    if ((c & 0xF0000u) == KQ_WAITSRC) {
        DWORD src = 0;
        car_read(CAR_VOL, &src, 4);
        if (src == (c & 0xFFFF)) kq_pop(now);
        else if (el > 4000) { LOG(LV_WARN, L"Car keys: the source did not become %u (it is %u)", c & 0xFFFF, src); kq_pop(now); }
        return;
    }
    if ((c & 0xF0000u) == KQ_DELAY) { if (el >= (c & 0xFFFF)) kq_pop(now); return; }
    if ((c & 0xF0000u) == KQ_BAND) {                    /* one band key at a time, until FM / AM */
        BYTE b = 0;
        if (!car_read(CAR_RADIO + 0x4E, &b, 1)) { kq_pop(now); return; }
        if ((c & 1) ? b >= 3 : b < 3) { LOG(LV_OK, L"Car keys: band %u after %d band keys", b, g_kq_bands); g_kq_bands = 0; kq_pop(now); return; }
        if (g_kq_bands >= 8) { LOG(LV_WARN, L"Car keys: the band did not become %s (it is %u)", (c & 1) ? L"AM" : L"FM", b); g_kq_bands = 0; kq_pop(now); return; }
        if (el < 900) return;                           /* let the car change the band first */
        if (car_key_put(0xC11) > 0) { g_kq_bands++; g_kq_t = now; }
        return;
    }
    r = car_key_put(c == KQ_NAVI ? 0x811 : c);
    if (r > 0) {
        if (c == KQ_NAVI) { g_away_for_car = 0; LOG(LV_INFO, L"Car keys: NAVI, back to Home"); }
        else LOG(LV_INFO, L"Car key %x", c);
        kq_pop(now);
    } else if (r < 0 || el > 2000) { LOG(LV_WARN, L"Car keys: key %x not taken", c); kq_pop(now); }
}
static int car_source(int which) {                      /* src_bar index 3 Radio, 4 CD, 5 USB, 6 AUX; 1 = the car takes over */
    static const DWORD keys[3] = { 0xC11, 0xA11, 0x17FF };
    car_open();
    if (!g_vok) { say(g_carpid ? L"This car app is not the known one: use Car UI on the Home screen." : L"The car app is not running."); return 0; }
    if (which == 6) {
        BYTE cfg[30];
        DWORD src = 0;
        int k, on = 0;
        if (car_read(CAR_SRC_CFG + 0x10, cfg, 30)) for (k = 0; k < 30; k++) on |= cfg[k] == 9;
        if (!on) { say(L"AUX is off in the car (Factory set, Main icon: AUX)."); return 0; }
        car_read(CAR_VOL, &src, 4);
        LOG(LV_INFO, L"Car source: AUX (now source %d)", src);
        if (src == 8) return 1;                         /* already AUX: just show the car */
        g_auxwant = 1; g_auxtries = 0; g_auxt = 0;
        return 1;
    }
    if (which < 3 || which > 5) return 0;
    g_ckey = keys[which - 3]; g_ckey_t = __imp_GetTickCount(); g_auxwant = 0;
    LOG(LV_INFO, L"Car source: key %x", g_ckey);
    car_src_tick(g_ckey_t);
    return 1;
}
static void tune_tick(DWORD now);
static void car_src_tick(DWORD now) {                   /* 100 ms timer, also while Home is hidden */
    kq_tick(now);
    tune_tick(now);
    if (g_ckey) {
        int r = car_key_put(g_ckey);
        if (r) g_ckey = 0;
        else if (now - g_ckey_t > 2000) { g_ckey = 0; LOG(LV_WARN, L"Car source: the car did not take the key"); }
    }
    if (g_auxwant) {
        DWORD src = 0;
        if (!car_read(CAR_VOL, &src, 4)) { g_auxwant = 0; return; }
        if (src == 8) { g_auxwant = 0; LOG(LV_OK, L"Car source: AUX after %d MODE keys", g_auxtries); return; }
        if (g_auxtries >= 16) { g_auxwant = 0; LOG(LV_WARN, L"Car source: MODE did not reach AUX"); return; }
        if (now - g_auxt < 900) return;                 /* let the car switch before the next MODE */
        if (car_key_put(0x912) > 0) { g_auxtries++; g_auxt = now; }
    }
}
static DWORD g_csrc;                                   /* the car's source as last read (0x31CDD68 +0) */
static int car_go(int which) {                          /* switch the car to Radio (3) / CD (4) / AUX (6), then NAVI back */
    static const int want[7] = { 0, 0, 0, 1, 2, 3, 8 };
    if (!car_source(which)) return 0;
    if (which != 6) kq_add(KQ_WAITSRC | (DWORD)want[which]);
    kq_add(KQ_DELAY | 800);
    kq_add(KQ_NAVI);
    if (g_mplaying) music_toggle();
    hide(0, 0);                                         /* the car's screen is on top until NAVI */
    return 1;
}
/* Radio [likely, from code, Dec 12; docs/device.md 12]: the car app's radio object 0x31CFFC8 (.data, fixed; the key
   handler's literal at 0x1D8D8 must hold it). +0x4E band byte (0..2 FM1..FM3, 3.. AM), +0xA0 record index, records of
   0x20 bytes at +0xA4: [0] frequency (FM in 10 kHz, AM in kHz; the car's own getter 0x1333B0), [1] preset 1..6,
   [2..7] the presets [unknown: checked before use]. Keys (radio handler 0x24F0C, taken while the source is radio):
   presets 0x21FF.. recall / 0x27FF.. save, seek 0x443 / 0x543, tune 0x434 / 0x334, AMS 0x51FF, band = 0xC11 on the
   car's radio screen. */
static DWORD g_rad[0x1A4 / 4], g_rad_t;
static int g_radok, g_rad_dumps;
static void radio_read(DWORD now) {
    DWORD lit = 0;
    if (now - g_rad_t < 400) return;
    g_rad_t = now;
    car_open();
    car_read(CAR_VOL, &g_csrc, 4);
    g_radok = g_carknown && car_read(RADIO_LIT, &lit, 4) && lit == CAR_RADIO && car_read(CAR_RADIO, g_rad, sizeof g_rad);
    if (g_radok && g_rad_dumps < 2 && g_csrc == 1) {    /* first runs: the raw object in the log, to check the fields */
        int i;
        g_rad_dumps++;
        for (i = 0x40 / 4; i < 0x1A4 / 4; i += 8)
            LOG(LV_INFO, L"Radio +%03x: %08x %08x %08x %08x %08x %08x %08x %08x", i * 4, g_rad[i], g_rad[i + 1], g_rad[i + 2], g_rad[i + 3],
                g_rad[i + 4], g_rad[i + 5], i + 6 < 0x1A4 / 4 ? g_rad[i + 6] : 0, i + 7 < 0x1A4 / 4 ? g_rad[i + 7] : 0);
    }
}
static const DWORD *radio_rec(void) { DWORD k = g_rad[0xA0 / 4]; return k < 8 ? &g_rad[(0xA4 + k * 0x20) / 4] : NULL; }
static int radio_fm(DWORD f) { return f >= 6000 && f <= 11000; }
static int radio_am(DWORD f) { return f >= 100 && f < 6000; }
static void radio_ftext(WCHAR *t, DWORD f, int two) {  /* 10350 -> 103.5 (103.55 with two decimals), 1458 -> 1458 */
    if (radio_fm(f)) {
        if (f % 10 && two) __imp_wsprintfW(t, L"%u.%02u", f / 100, f % 100);
        else __imp_wsprintfW(t, L"%u.%u", f / 100, (f % 100) / 10);
    } else if (radio_am(f)) __imp_wsprintfW(t, L"%u", f);
    else wcpy(t, L"---", 8);
}
static int vs_l(void) { return 114; }     /* volume track: the strip's, or the Media page's tick bar */
static int vs_r(void) { return 686; }
#define VS_L vs_l()
static int vol_from_x(int x) { int w = vs_r() - VS_L; x -= VS_L; if (x < 0) x = 0; if (x > w) x = w; return (x * g_vmax + w / 2) / w; }
static void m_volbar_at(HANDLE dc, int cy) {             /* the car volume: - ticks +, centred on cy */
    int i, shown = g_vwant >= 0 ? g_vwant : g_vlev;
    int cm = g_press >= 0 && g_btn[g_press].id == A_CVOL && g_btn[g_press].arg < 0, cp = g_press >= 0 && g_btn[g_press].id == A_CVOL && g_btn[g_press].arg > 0;
    add_btn(20, cy - 27, 100, cy + 29, A_CVOL, -1);
    add_btn(700, cy - 27, 780, cy + 29, A_CVOL, 1);
    m_seg(dc, 49, cy, 73, cy, cm);
    m_seg(dc, 727, cy, 751, cy, cp); m_seg(dc, 739, cy - 12, 739, cy + 12, cp);
    rrect(dc, vs_l(), cy - 6, vs_r(), cy + 7, b_track, 12);
    for (i = 0; i < 64; i++) {
        int x = vs_l() + 6 + (vs_r() - vs_l() - 12) * i / 63, lit = g_vlev >= 0 && g_vmax && shown > 0 && i * g_vmax <= shown * 63;
        fill(dc, x, cy - 3, x + 2, cy + 4, lit ? (g_vmute ? b_icon : b_accent) : b_line);
    }
}
static void vol_strip(HANDLE dc) {                    /* other pages: the same tick bar along the bottom */
    fill(dc, 0, cbot(), g_sw, g_sh, b_bg);
    m_volbar_at(dc, cbot() + VOL_H / 2);
}

/* ---------------- Bluetooth page ----------------
   Everything the car app knows about the phone, read with ReadProcessMemory from its object at 0x32D508 (in its
   .data, the same in every run; only once the key-handler check above says it is the known car app). Worked out
   from MTK_v1.exe and BtServer.exe (Dec 9 2026, docs/device.md 13):
     +0xB5A98  state block: +1 state (7 connected, above 7 in a call)
     +0xB5B50  phone: +0x48 its name;  +0xB5BD8  this unit: +0x48 name, +0x88 PIN
     +0xB61A4  play info: +4 length ms, +8 position ms, +0xC status (1 playing, 2 paused)
     +0xB61B4  ID3: title / artist / album, WCHAR[128] each at +0x10 / +0x110 / +0x210
     +0x0      phonebook (BtServer's PBAP download): +4 count, up to 3000 records of 0xF8 from +0x58,
               name at +0x58, number at +0xA8 (WCHAR[40] each)
     +0xB65D4  call-list counts (3), lists at +0xB65EC: 30 records of 0x80 each, newest first,
               number at +0, "yyyy/mm/dd hh:mm" at +0x50; list 0 / 1 incoming (0 = still ringing at the end:
               missed [likely]), 2 dialled. The car app keeps them itself (bt.bin).
   Commands go to BtServer like the car app's own (0x125DC): a 60-byte slot at BT_MAP +0x2C {size 60, cmd, tick,
   WCHAR params[24]} written under the map's mutex, only when BtServer took the last one (size back to 0).
   Home opens the map and the mutex only if they already exist (BtServer quits when it finds its mutex). Names and
   numbers are shown, never logged. */
#define CAR_OBJ   0x32D508u
#define BT_NAME   L"BT_MAP_2EB00746-AE23-431b-A241-B6BA8151BD38"
#define PB_MAX    3000
#define PB_REC    0xF8
#define CL_REC    0x80
enum { BT_MUSIC, BT_CALLS, BT_CONTACTS, BT_KEYPAD, BT_PHONE };
static int g_btab, g_clist, g_bscroll, g_bst = -1, g_npb, g_ncall[3], g_dial_i = -1;
static DWORD g_blen, g_bpos, g_bplay, g_bread_t, g_binfo_t, g_dial_t;
static DWORD g_id3w[0x410 / 4], g_phonew[0x88 / 4], g_localw[0xC0 / 4], g_statew[0xB8 / 4], g_call_t0;
static WCHAR g_dialed[32];                             /* the keypad's number */
static int g_call_mic;                                 /* mic muted by us (the car keeps the real state) */
#define CALL_NUM ((WCHAR *)((BYTE *)g_statew + 0x60))
static DWORD g_pbw[PB_MAX * PB_REC / 4], g_clw[3 * 30 * CL_REC / 4];
static HANDLE g_btmap, g_btmtx;
static BYTE *g_btview;
#define ID3_STR(o) ((WCHAR *)((BYTE *)g_id3w + (o)))
static WCHAR *pb_name(int i) { return (WCHAR *)((BYTE *)g_pbw + i * PB_REC + 0x58); }
static WCHAR *pb_num(int i) { return (WCHAR *)((BYTE *)g_pbw + i * PB_REC + 0xA8); }
static WCHAR *cl_num(int l, int i) { return (WCHAR *)((BYTE *)g_clw + (l * 30 + i) * CL_REC); }
static WCHAR *cl_time(int l, int i) { return (WCHAR *)((BYTE *)g_clw + (l * 30 + i) * CL_REC + 0x50); }
static void wterm(WCHAR *s, int n) { s[n - 1] = 0; }
static int bt_connected(void) { return g_bst >= 7; }
static void bt_read(DWORD now, int all) {           /* state + song often, the rest every 2 s (or now) */
    DWORD pl[4], n = 0, cn[3];
    int i, was = g_bst;
    car_open();
    if (!g_carknown) { g_bst = -1; return; }
    if (!car_read(CAR_OBJ + 0xB5A98, g_statew, sizeof g_statew)) { g_bst = -1; return; }
    g_bst = (int)((g_statew[0] >> 8) & 0xFF);              /* 7 connected, 8 calling out, 9 ringing, 10 in a call */
    CALL_NUM[43] = 0;
    if (g_bst == 10 && was != 10) g_call_t0 = now;
    if (g_bst <= 7) g_call_mic = 0;
    if (g_bst <= 7 && was >= 8 && was <= 10) g_dialed[0] = 0;   /* call over: the keypad starts empty (tones were typed into it) */
    if (car_read(CAR_OBJ + 0xB61A4, pl, 16)) { g_blen = pl[1]; g_bpos = pl[2]; g_bplay = pl[3]; }
    if (car_read(CAR_OBJ + 0xB61B4, g_id3w, sizeof g_id3w)) { wterm(ID3_STR(0x10), 128); wterm(ID3_STR(0x110), 128); wterm(ID3_STR(0x210), 128); }
    if (!all && now - g_binfo_t < 2000) return;
    g_binfo_t = now;
    if (car_read(CAR_OBJ + 0xB5B50, g_phonew, sizeof g_phonew)) wterm((WCHAR *)((BYTE *)g_phonew + 0x48), 32);
    if (car_read(CAR_OBJ + 0xB5BD8, g_localw, sizeof g_localw)) { wterm((WCHAR *)((BYTE *)g_localw + 0x48), 32); wterm((WCHAR *)((BYTE *)g_localw + 0x88), 28); }
    if (car_read(CAR_OBJ + 4, &n, 4) && n <= PB_MAX && ((int)n != g_npb || all)) {
        if (!n || car_read(CAR_OBJ + 0x58, g_pbw, n * PB_REC)) {
            g_npb = (int)n;
            for (i = 0; i < g_npb; i++) { wterm(pb_name(i), 40); wterm(pb_num(i), 40); }
            LOG(LV_INFO, L"Bluetooth: %d contacts", g_npb);
        }
    }
    if (car_read(CAR_OBJ + 0xB65D4, cn, 12) && car_read(CAR_OBJ + 0xB65EC, g_clw, sizeof g_clw))
        for (i = 0; i < 3; i++) {
            int k;
            g_ncall[i] = cn[i] <= 30 ? (int)cn[i] : 0;
            for (k = 0; k < 30; k++) { wterm(cl_num(i, k), 40); wterm(cl_time(i, k), 24); }
        }
}
static int digits_tail(const WCHAR *s, WCHAR *o) {     /* last 9 digits of a number, for matching */
    WCHAR d[48];
    int n = 0, k;
    for (; *s && n < 47; s++) if (*s >= '0' && *s <= '9') d[n++] = *s;
    d[n] = 0;
    k = n > 9 ? n - 9 : 0;
    wcpy(o, d + k, 10);
    return n - k;
}
static const WCHAR *pb_lookup(const WCHAR *num) {      /* contact name for a number, or NULL */
    WCHAR a[12], b[12];
    int i, n = digits_tail(num, a);
    if (n < 6) return NULL;
    for (i = 0; i < g_npb; i++) if (digits_tail(pb_num(i), b) == n && !wicmp(a, b) && pb_name(i)[0]) return pb_name(i);
    return NULL;
}
static int bt_open_map(void) {                         /* the car app's BT_MAP and its mutex, never created by us */
    WCHAR m[80];
    if (g_btview && g_btmtx) return 1;
    if (!p_CreateFileMappingW || !p_MapViewOfFile || !p_CreateMutexW || !p_WaitForSingleObject || !p_ReleaseMutex) return 0;
    if (!g_btmap) {
        g_btmap = p_CreateFileMappingW((HANDLE)-1, NULL, 4, 0, 0xB66B0, BT_NAME);
        if (g_btmap && __imp_GetLastError() != 183) { __imp_CloseHandle(g_btmap); g_btmap = NULL; }   /* we made it: not ours */
        if (!g_btmap) return 0;
        g_btview = (BYTE *)p_MapViewOfFile(g_btmap, 2, 0, 0, 0xB66B0);
        if (!g_btview) { __imp_CloseHandle(g_btmap); g_btmap = NULL; return 0; }
    }
    if (!g_btmtx) {
        wcpy(m, BT_NAME, 80);
        wcpy(m + wlen(m), L"_Mutex", 10);
        g_btmtx = p_CreateMutexW(NULL, 0, m);
        if (g_btmtx && __imp_GetLastError() != 183) { __imp_CloseHandle(g_btmtx); g_btmtx = NULL; }
        if (!g_btmtx) return 0;
    }
    return 1;
}
static int bt_cmd(DWORD cmd, const WCHAR *param) {
    DWORD *slot;
    int ok = 0, i;
    if (!g_carknown || !bt_open_map()) { say(L"Bluetooth: the car's Bluetooth service is not running."); return 0; }
    slot = (DWORD *)(g_btview + 0x2C);
    if (p_WaitForSingleObject(g_btmtx, 300) != 0) { say(L"Bluetooth: busy, try again."); return 0; }
    if (!slot[0]) {
        for (i = 1; i < 15; i++) slot[i] = 0;
        slot[1] = cmd;
        slot[2] = __imp_GetTickCount();
        if (param) wcpy((WCHAR *)(slot + 3), param, 24);
        slot[0] = 60;
        ok = 1;
    }
    p_ReleaseMutex(g_btmtx);
    if (ok) LOG(LV_INFO, L"Bluetooth: command %u", cmd);
    else say(L"Bluetooth: the last command is still pending, try again.");
    return ok;
}
#define BT_ROW 54
static int bt_top(void) { return g_btab == BT_CALLS ? HDR_H + 64 : HDR_H + 8; }
static int bt_rows(void) { return (bar_y() - 8 - bt_top()) / BT_ROW; }
static int bt_count(void) { return g_btab == BT_CALLS ? g_ncall[g_clist] : g_btab == BT_CONTACTS ? g_npb : 0; }
static void link_icon(HANDLE dc, int cx, int cy, int on) {   /* two chain links; red and struck through when off */
    HANDLE c = __imp_CreateSolidBrush(on ? RGBc(40, 220, 80) : RGBc(140, 30, 30));
    rrect(dc, cx - 30, cy - 11, cx - 2, cy + 11, c, 22); rrect(dc, cx - 25, cy - 6, cx - 7, cy + 6, b_panel, 12);
    rrect(dc, cx + 2, cy - 11, cx + 30, cy + 11, c, 22); rrect(dc, cx + 7, cy - 6, cx + 25, cy + 6, b_panel, 12);
    if (on) fill(dc, cx - 14, cy - 3, cx + 15, cy + 3, c);
    else for (int i = 0; i < 40; i++) fill(dc, cx - 20 + i, cy - 20 + i, cx - 16 + i, cy - 16 + i, c);
    __imp_DeleteObject(c);
}
static void media_tile(HANDLE dc, int l, int t, int r, int b, int id) {
    int pressed = g_press >= 0 && g_btn[g_press].id == id, cx = (l + r) / 2, cy = (t + b) / 2;
    HANDLE ic = pressed ? b_on : b_text;
    add_btn(l, t, r, b, id, 0);
    if (LINES) grid_cell(dc, l, t, r, b);
    if (!LINES || pressed) box(dc, l, t, r, b, pressed ? b_accent : b_tile, 18);
    if (id == A_BPLAY) {
        if (g_bplay == 1) { fill(dc, cx - 14, cy - 20, cx - 4, cy + 21, ic); fill(dc, cx + 5, cy - 20, cx + 15, cy + 21, ic); }
        else tri_right(dc, cx - 12, cy, 32, 21, ic);
    } else if (id == A_BNEXT) { tri_right(dc, cx - 16, cy, 24, 17, ic); fill(dc, cx + 9, cy - 17, cx + 16, cy + 18, ic); }
    else { tri_left(dc, cx + 16, cy, 24, 17, ic); fill(dc, cx - 16, cy - 17, cx - 9, cy + 18, ic); }
}
static void bt_header(HANDLE dc) {
    WCHAR t[40], u[90];
    const WCHAR *ph = (const WCHAR *)((BYTE *)g_phonew + 0x48), *ln = (const WCHAR *)((BYTE *)g_localw + 0x48), *pin = (const WCHAR *)((BYTE *)g_localw + 0x88);
    /* the Media pages' top line: tick / cross + phone | clock | unit name, PIN; messages replace it */
    (void)t;
    u[0] = 0;
    if (ln[0]) { wcpy(u, ln, 40); if (pin[0]) { wcpy(u + wlen(u), L"   PIN:", 10); wcpy(u + wlen(u), pin, 20); } }
    m_top(dc, !g_carknown ? L"Car app not found" : bt_connected() ? (ph[0] ? ph : L"Phone") : L"No phone", bt_connected() ? 1 : 2, u);
    if (g_banner[0] && (int)(__imp_GetTickCount() - g_banner_until) < 0) {   /* messages go here: nothing to tap up here */
        fill(dc, 0, 0, g_sw, HDR_H, b_bg);
        text(dc, g_banner, 22, 0, g_sw - 22, HDR_H, f_mtab, T->text, DT_ONE);
    }
}
static void bt_music(HANDLE dc) {
    WCHAR t[80], a[24], b[24];
    const WCHAR *ti = ID3_STR(0x10), *ar = ID3_STR(0x110), *al = ID3_STR(0x210);
    int y = HDR_H + 12, w = (g_sw - 24 - 2 * 16) / 3, ty = y + 156, th = bar_y() - 12 - ty, i;   /* tiles fill the space above the bar */
    if (!bt_connected()) {
        text(dc, L"No phone connected", 24, y + 20, g_sw - 24, y + 80, f_clock, T->dim, DT_C);
        text(dc, L"Connect it on the phone, or in Menu: Phone, Device.", 24, y + 90, g_sw - 24, y + 120, f_text, T->dim, DT_C);
        return;
    }
    text(dc, ti[0] ? ti : L"Bluetooth music", 24, y, g_sw - 24, y + 60, f_clock, T->text, DT_C);
    text(dc, ar[0] ? ar : L"", 24, y + 60, g_sw - 24, y + 96, f_title, T->text, DT_C);
    t[0] = 0;
    if (al[0]) { wcpy(t, al, 50); wcpy(t + wlen(t), L"   ", 4); }
    if (g_blen && g_blen < 36000000u) { fmt_secs(a, g_bpos / 1000); fmt_secs(b, g_blen / 1000); __imp_wsprintfW(t + wlen(t), L"%s / %s", a, b); }
    text(dc, t, 24, y + 96, g_sw - 24, y + 122, f_small, T->dim, DT_C);
    if (g_blen && g_blen < 36000000u) {
        int x = 24 + (int)((DWORD)(g_sw - 48) * (g_bpos > g_blen ? g_blen : g_bpos) / g_blen);
        box(dc, 24, y + 128, g_sw - 24, y + 134, LINES ? b_grid : b_btn, 6);
        box(dc, 24, y + 128, x, y + 134, b_dim, 6);
    }
    for (i = 0; i < 3; i++) media_tile(dc, 12 + i * (w + 16), ty, 12 + i * (w + 16) + w, ty + th, i == 0 ? A_BPREV : i == 1 ? A_BPLAY : A_BNEXT);
}
static void bt_list(HANDLE dc) {
    static const WCHAR *const cl[3] = { L"Missed", L"Received", L"Dialled" };
    WCHAR t[80];
    int top = bt_top(), rows = bt_rows(), n = bt_count(), i;
    if (g_btab == BT_CALLS) {
        int w = (g_sw - 24 - 2 * 12) / 3;
        for (i = 0; i < 3; i++) {
            __imp_wsprintfW(t, L"%s (%d)", cl[i], g_ncall[i]);
            button(dc, 12 + i * (w + 12), HDR_H + 8, 12 + i * (w + 12) + w, HDR_H + 56, t, A_BCLIST, i, i == g_clist);
        }
    }
    if (!n) {
        text(dc, g_btab == BT_CALLS ? L"No calls in this list yet (the car keeps calls made while the phone is connected)." :
                 !bt_connected() ? L"Connect the phone to see its contacts." : L"No contacts from the phone yet.",
             24, top, g_sw - 24, top + 40, f_text, T->dim, DT_ONE);
        if (g_btab == BT_CONTACTS && bt_connected())
            button(dc, 24, top + 56, 440, top + 116, L"Download contacts from the phone", A_BPBSYNC, 0, 1);
        return;
    }
    if (g_bscroll > n - 1) g_bscroll = n > rows ? n - rows : 0;
    for (i = 0; i < rows && g_bscroll + i < n; i++) {
        int k = g_bscroll + i, y = top + i * BT_ROW, armed = g_dial_i == k && __imp_GetTickCount() - g_dial_t < 4000;
        int pressed = (g_press >= 0 && g_btn[g_press].id == A_BROW && g_btn[g_press].arg == k) || armed;
        const WCHAR *name, *num, *when = L"";
        if (g_btab == BT_CALLS) { num = cl_num(g_clist, k); name = pb_lookup(num); when = cl_time(g_clist, k); }
        else { num = pb_num(k); name = pb_name(k); }
        add_btn(12, y, g_sw - 12, y + BT_ROW - 6, A_BROW, k);
        if (LINES) grid_cell(dc, 12, y, g_sw - 12, y + BT_ROW - 6);
        if (!LINES || pressed) box(dc, 12, y, g_sw - 12, y + BT_ROW - 6, pressed ? b_accent : b_tile, 12);
        text(dc, name && name[0] ? name : num[0] ? num : L"Unknown number", 28, y, 430, y + BT_ROW - 6, f_bold, pressed ? T->on_accent : T->text, DT_ONE);
        if (armed) wcpy(t, L"tap again to call", 40);
        else if (g_btab == BT_CALLS) wcpy(t, when, 40);
        else wcpy(t, name && name[0] ? num : L"", 40);
        if (g_btab == BT_CALLS && !armed && name && name[0]) { wcpy(t, num, 40); wcpy(t + wlen(t), L"   ", 4); wcpy(t + wlen(t), when, 24); }
        text(dc, t, 430, y, g_sw - 28, y + BT_ROW - 6, f_small, pressed ? T->on_accent : T->dim, DT_R);
    }
    if (n > rows) { __imp_wsprintfW(t, L"%d-%d of %d", g_bscroll + 1, g_bscroll + i, n); text(dc, t, 480, bar_y() - 34, g_sw - 24, bar_y() - 8, f_small, T->dim, DT_R); }
}
static void bt_phone(HANDLE dc) {
    const WCHAR *ph = (const WCHAR *)((BYTE *)g_phonew + 0x48), *ln = (const WCHAR *)((BYTE *)g_localw + 0x48), *pin = (const WCHAR *)((BYTE *)g_localw + 0x88);
    WCHAR t[60];
    int y = HDR_H + 16;
    text(dc, L"Phone", 24, y, 220, y + 34, f_text, T->dim, DT_ONE);
    text(dc, ph[0] ? ph : L"-", 220, y, g_sw - 24, y + 34, f_bold, T->text, DT_ONE);
    y += 38;
    text(dc, L"Status", 24, y, 220, y + 34, f_text, T->dim, DT_ONE);
    __imp_wsprintfW(t, L"%s (state %d)", g_bst < 0 ? L"unknown" : g_bst > 7 ? L"in a call" : g_bst == 7 ? L"connected" : L"not connected", g_bst);
    text(dc, t, 220, y, g_sw - 24, y + 34, f_bold, T->text, DT_ONE);
    y += 38;
    text(dc, L"This unit", 24, y, 220, y + 34, f_text, T->dim, DT_ONE);
    __imp_wsprintfW(t, L"%s   PIN %s", ln[0] ? ln : L"-", pin[0] ? pin : L"-");
    text(dc, t, 220, y, g_sw - 24, y + 34, f_bold, T->text, DT_ONE);
    y += 38;
    __imp_wsprintfW(t, L"Contacts: %d    Calls: %d / %d / %d", g_npb, g_ncall[0], g_ncall[1], g_ncall[2]);
    text(dc, t, 220, y, g_sw - 24, y + 34, f_text, T->dim, DT_ONE);
    y += 46;
    button(dc, 24, y, 254, y + 60, L"Connect", A_BCONN, 5, !bt_connected());
    button(dc, 270, y, 500, y + 60, L"Disconnect", A_BCONN, 6, 0);
    button(dc, 516, y, g_sw - 24, y + 60, L"Download contacts", A_BPBSYNC, 0, 0);
}

static const WCHAR *const KEYS = L"123456789*0#";
static void bt_keypad(HANDLE dc) {                    /* number field, 3 x 4 keys, Call / + / Delete; tones in a call */
    int x0 = 12, y0 = HDR_H + 60, kw = (560 - x0 - 2 * 10) / 3, kh = (bar_y() - 8 - y0 - 3 * 8) / 4, i;
    WCHAR k[2];
    const WCHAR *name = pb_lookup(g_dialed);
    box(dc, 12, HDR_H + 8, g_sw - 12, HDR_H + 52, LINES ? b_bg : b_panel, 12);
    if (LINES) grid_cell(dc, 12, HDR_H + 8, g_sw - 12, HDR_H + 52);
    text(dc, g_dialed[0] ? g_dialed : g_bst == 10 ? L"Keypad tones go to the call" : L"Enter a number", 28, HDR_H + 8, 520, HDR_H + 52, g_dialed[0] ? f_title : f_text, g_dialed[0] ? T->text : T->dim, DT_ONE);
    if (name) text(dc, name, 520, HDR_H + 8, g_sw - 28, HDR_H + 52, f_text, T->dim, DT_R);
    for (i = 0; i < 12; i++) {
        int l = x0 + (i % 3) * (kw + 10), t = y0 + (i / 3) * (kh + 8);
        k[0] = KEYS[i]; k[1] = 0;
        button(dc, l, t, l + kw, t + kh, k, A_BKEY, KEYS[i], 0);
    }
    i = (bar_y() - 8 - y0 - 2 * 8) / 3;
    if (g_bst == 10) button(dc, 572, y0, g_sw - 12, y0 + i, L"Hang up", A_BHANG, 0, 1);
    else button(dc, 572, y0, g_sw - 12, y0 + i, L"Call", A_BDIAL, 0, 1);
    button(dc, 572, y0 + i + 8, g_sw - 12, y0 + 2 * i + 8, L"+", A_BKEY, '+', 0);
    button(dc, 572, y0 + 2 * i + 16, g_sw - 12, bar_y() - 8, L"Delete", A_BDEL, 0, 0);
}
static void bt_call(HANDLE dc) {                      /* ringing / calling / in a call */
    WCHAR t[60];
    const WCHAR *name = pb_lookup(CALL_NUM), *num = CALL_NUM[0] ? CALL_NUM : L"Unknown number";
    int y = HDR_H + 16, w, by = bar_y() - 8 - 96;
    if (g_bst == 9) wcpy(t, L"Incoming call", 60);
    else if (g_bst == 8) wcpy(t, L"Calling...", 60);
    else { DWORD sec = (__imp_GetTickCount() - g_call_t0) / 1000; __imp_wsprintfW(t, L"In a call  %u:%02u", sec / 60, sec % 60); }
    text(dc, t, 24, y, g_sw - 24, y + 32, f_text, T->dim, DT_C);
    text(dc, name ? name : num, 24, y + 34, g_sw - 24, y + 94, f_clock, T->text, DT_C);
    if (name) text(dc, num, 24, y + 94, g_sw - 24, y + 124, f_title, T->dim, DT_C);
    if (g_bst == 9) {
        w = (g_sw - 24 - 16) / 2;
        button(dc, 12, by, 12 + w, by + 96, L"Answer", A_BANS, 0, 1);
        button(dc, 28 + w, by, g_sw - 12, by + 96, L"Reject", A_BHANG, 0, 0);
        return;
    }
    w = (g_sw - 24 - 3 * 12) / 4;
    button(dc, 12, by, 12 + w, by + 96, L"Hang up", A_BHANG, 0, 1);
    button(dc, 24 + w, by, 24 + 2 * w, by + 96, g_call_mic ? L"Mic off" : L"Mute mic", A_BMIC, 0, g_call_mic);
    button(dc, 36 + 2 * w, by, 36 + 3 * w, by + 96, L"Switch audio", A_BAUDIO, 0, 0);
    button(dc, 48 + 3 * w, by, g_sw - 12, by + 96, L"Keypad", A_BTAB, BT_KEYPAD, 0);
}
/* ---- Media page, BT source: the owner's design (Dec 10, "BT screen" mock-up, 1816 x 1094 scaled to 800 x 480).
   Black, no tiles: phone + clock + unit name / PIN on top, the source names as a text row, big song / artist, time,
   outline icons (previous, mute, play-pause, Bluetooth settings, next) and the car volume as a tick bar with - / +.
   The tab row sits at y 72..116 instead of the mock-up's ~71: the unit ignores taps above y = 72. */
static int g_icon_hw = 62;                              /* half the width an icon takes taps in (narrower in rows of small icons) */
static void m_icon(HANDLE dc, int id, int arg, int cx, int cy) {   /* all in a 30 px tall box around (cx, cy), one pen */
    int c = g_press >= 0 && g_btn[g_press].id == id && g_btn[g_press].arg == arg ? 1 : 0, i, p[12];
    add_btn(cx - g_icon_hw, cy - 40, cx + g_icon_hw, cy + 40, id, arg);
    if (id == A_BPREV || id == A_BNEXT || id == A_MPREV || id == A_MNEXT || id == A_CDKEY || id == A_RST) {   /* bar + triangle, mirrored for next */
        int s = id == A_BPREV || id == A_MPREV || ((id == A_CDKEY || id == A_RST) && arg < 0) ? 1 : -1;
        m_seg(dc, cx - s * 11, cy - 14, cx - s * 11, cy + 14, c);
        p[0] = cx + s * 12; p[1] = cy - 14; p[2] = cx - s * 5; p[3] = cy; p[4] = cx + s * 12; p[5] = cy + 14;
        m_strokes(dc, p, 3, 1, c);
    } else if (id == A_CMUTE) {                         /* speaker + x; white while the car is muted */
        if (g_vmute) c = 1;
        p[0] = cx - 19; p[1] = cy - 6; p[2] = cx - 12; p[3] = cy - 6; p[4] = cx - 2; p[5] = cy - 14;
        p[6] = cx - 2; p[7] = cy + 14; p[8] = cx - 12; p[9] = cy + 6; p[10] = cx - 19; p[11] = cy + 6;
        m_strokes(dc, p, 6, 1, c);
        m_seg(dc, cx + 7, cy - 6, cx + 19, cy + 6, c);
        m_seg(dc, cx + 19, cy - 6, cx + 7, cy + 6, c);
    } else if (id == A_RSEEK) {                         /* two triangles + bar: seek to the next station */
        int d = arg > 0 ? 1 : -1;
        p[0] = cx - d * 24; p[1] = cy - 13; p[2] = cx - d * 8; p[3] = cy; p[4] = cx - d * 24; p[5] = cy + 13;
        m_strokes(dc, p, 3, 1, c);
        p[0] = cx - d * 6; p[1] = cy - 13; p[2] = cx + d * 10; p[3] = cy; p[4] = cx - d * 6; p[5] = cy + 13;
        m_strokes(dc, p, 3, 1, c);
        m_seg(dc, cx + d * 16, cy - 14, cx + d * 16, cy + 14, c);
    } else if (id == A_RTUNE) {                         /* one chevron: a small step */
        int d = arg > 0 ? 1 : -1;
        p[0] = cx - d * 6; p[1] = cy - 14; p[2] = cx + d * 7; p[3] = cy; p[4] = cx - d * 6; p[5] = cy + 14;
        m_strokes(dc, p, 3, 0, c);
    } else if (id == A_RSCAN) {                         /* magnifier: scan and store */
        m_circle(dc, cx - 4, cy - 4, 10, c);
        m_seg(dc, cx + 4, cy + 4, cx + 14, cy + 14, c);
    } else if (id == A_CARSCR) {                        /* a screen: the car's own page */
        m_box(dc, cx - 19, cy - 14, cx + 19, cy + 8, c);
        m_seg(dc, cx - 8, cy + 15, cx + 8, cy + 15, c);
    } else if (id == A_MLIST || id == A_RLIST) {        /* three lines: the song / station list; white while it is open */
        if ((id == A_MLIST && g_mlist) || (id == A_RLIST && g_rlist)) c = 1;
        for (i = -1; i <= 1; i++) m_seg(dc, cx - 14, cy + i * 9, cx + 14, cy + i * 9, c);
    } else if (id == A_MSHUF) {                         /* crossing arrows; white when on */
        if (!c) c = g_shuffle ? 1 : 2;
        m_seg(dc, cx - 18, cy - 10, cx + 14, cy + 10, c);
        m_seg(dc, cx - 18, cy + 10, cx + 14, cy - 10, c);
        m_seg(dc, cx + 8, cy + 10, cx + 16, cy + 10, c); m_seg(dc, cx + 14, cy + 4, cx + 16, cy + 10, c);
        m_seg(dc, cx + 8, cy - 10, cx + 16, cy - 10, c); m_seg(dc, cx + 14, cy - 4, cx + 16, cy - 10, c);
    } else if (id == A_MREP) {                          /* a loop; "1" inside for repeat one; white when on */
        if (!c) c = g_repeat ? 1 : 2;
        p[0] = cx + 16; p[1] = cy - 2; p[2] = cx + 16; p[3] = cy - 11; p[4] = cx - 16; p[5] = cy - 11;
        p[6] = cx - 16; p[7] = cy + 11; p[8] = cx + 8; p[9] = cy + 11;
        m_strokes(dc, p, 5, 0, c);
        m_seg(dc, cx + 3, cy + 6, cx + 8, cy + 11, c); m_seg(dc, cx + 8, cy + 11, cx + 3, cy + 16, c);
        if (g_repeat == 2) m_seg(dc, cx, cy - 5, cx, cy + 5, c);
    } else if (id == A_BPLAY || id == A_MPLAY) {        /* one play-pause icon, one colour (owner, Dec 10) */
        p[0] = cx - 27; p[1] = cy - 14; p[2] = cx - 5; p[3] = cy; p[4] = cx - 27; p[5] = cy + 14;
        m_strokes(dc, p, 3, 1, c);
        m_box(dc, cx + 4, cy - 14, cx + 12, cy + 14, c);
        m_box(dc, cx + 19, cy - 14, cx + 27, cy + 14, c);
    } else if (id == A_BSET) {                          /* hexagon + circle: Bluetooth settings */
        static const int hx[6] = { 0, 13, 13, 0, -13, -13 }, hy[6] = { -15, -7, 7, 15, 7, -7 };
        for (i = 0; i < 6; i++) { p[2 * i] = cx + hx[i]; p[2 * i + 1] = cy + hy[i]; }
        m_strokes(dc, p, 6, 1, c);
        m_circle(dc, cx, cy, 6, c);
    }
}
/* The frame every source page shares (BT, Radio, CD, AUX, SD, AV): black, a top line (nothing to tap up there), the
   source names as a text row (act = the SRC_A value lit), the car volume as a tick bar with - / +. */
static void m_top(HANDLE dc, const WCHAR *left, int mark, const WCHAR *right) {   /* mark 0 none, 1 tick, 2 cross (dim) */
    WCHAR t[20];
    const DWORD grey = T->dim, dimt = T->dim;
    m_brushes();
    fill(dc, 0, 0, g_sw, g_sh, mb_black);
    if (mark == 1) { int ck[6] = { 27, 28, 33, 34, 45, 21 }; m_strokes(dc, ck, 3, 0, 0); }
    else if (mark == 2) { m_seg(dc, 29, 22, 41, 34, 2); m_seg(dc, 41, 22, 29, 34, 2); }
    text(dc, left, mark ? 58 : 22, 6, 320, 50, f_mhdr, mark == 2 ? dimt : grey, DT_ONE);
    clock_text(t);
    text(dc, t, 300, 4, 500, 52, f_mclk, T->text, DT_C);
    if (right) text(dc, right, 500, 6, g_sw - 22, 50, f_mhdr, grey, DT_R);
}
static void m_tabs(HANDLE dc, int act) {
    WCHAR t[12];
    int i, tw = g_sw / 7;
    for (i = 0; i < 7; i++) {
        int l = i * tw, r = i == 6 ? g_sw : l + tw, pr = g_press >= 0 && g_btn[g_press].id == (i ? A_SRC : A_HOME) && g_btn[g_press].arg == SRC_A[i];
        add_btn(l, 72, r, 118, i ? A_SRC : A_HOME, SRC_A[i]);
        m_upper(t, SRC_L[i], 12);
        text(dc, t, l, 72, r, 116, f_mtab, SRC_A[i] == act || pr ? T->accent : T->dim, DT_C);
    }
}
static void m_volbar(HANDLE dc) { m_volbar_at(dc, 437); }
/* the info line under the big text: a message, the volume while it changes, else def */
static void m_info(HANDLE dc, int l, int t, int r, int b, const WCHAR *def) {
    WCHAR u[24];
    if (g_banner[0] && (int)(__imp_GetTickCount() - g_banner_until) < 0) text(dc, g_banner, l, t, r, b, f_mtime, T->text, DT_C);
    else if (g_vdrag || g_vwant >= 0) { __imp_wsprintfW(u, L"VOLUME %d", g_vwant >= 0 ? g_vwant : g_vlev); text(dc, u, l, t, r, b, f_mtime, T->text, DT_C); }
    else if (def) text(dc, def, l, t, r, b, f_mtime, T->dim, DT_C);
}
static void m_big(HANDLE dc, const WCHAR *s, int t, int b) {   /* the big line (song, frequency...), smaller when too wide */
    WCHAR u[140];
    m_upper(u, s, 140);
    text(dc, u, 20, t, g_sw - 20, b, m_width(dc, u, f_song) > g_sw - 40 ? f_song2 : f_song, T->text, DT_C);
}
static void m_sub(HANDLE dc, const WCHAR *s, int t, int b) {
    WCHAR u[140];
    m_upper(u, s, 140);
    text(dc, u, 20, t, g_sw - 20, b, f_artist, T->light, DT_C);
}
static void m_tbtn(HANDLE dc, int l, int t, int r, int b, const WCHAR *label, int id, int arg, int on) {   /* outlined text button */
    WCHAR u[40];
    int pr = g_press >= 0 && g_btn[g_press].id == id && g_btn[g_press].arg == arg;
    add_btn(l, t, r, b, id, arg);
    rrect(dc, l + 2, t + 2, r - 2, b - 2, pr ? b_line : b_btn, 10);   /* dark grey, no border */
    m_upper(u, label, 40);
    text(dc, u, l, t, r, b, f_mtab, pr || on ? T->text : T->dim, DT_C);
}
/* A menu sheet (the owner's design, Dec 12): the whole screen black, the options as dark grey tiles, one column for up
   to four, two columns for more, and Cancel under them. The rows and Cancel share the height evenly (2 options:
   a third each), from y = 76 (the unit ignores taps above 72) to the bottom. A tap on Cancel or beside the tiles closes it (action id,
   arg 0); a tile is arg 1..n. Tile `check` (0-based, -1 none) has a check box showing g_ta. Nothing above y = 72. */
static void m_sheet(HANDLE dc, const WCHAR *const *opt, int n, int check, int id) {
    int i, cols = n > 4 ? 2 : 1, rows = (n + cols - 1) / cols, l = 43, r = g_sw - 43, gap = 8, t0 = 76;
    int slot = (g_sh - 8 - t0) / (rows + 1), h = slot - gap, cw = (r - l - gap * (cols - 1)) / cols, cb = t0 + rows * slot;
    add_btn(0, 0, g_sw, g_sh, id, 0);
    fill(dc, 0, 0, g_sw, g_sh, b_bg);
    for (i = 0; i < n; i++) {
        int x = l + (i % cols) * (cw + gap), t = t0 + (i / cols) * slot, pr = g_press >= 0 && g_btn[g_press].id == id && g_btn[g_press].arg == i + 1;
        add_btn(x, t, x + cw, t + h, id, i + 1);
        rrect(dc, x, t, x + cw, t + h, pr ? b_line : b_btn, 8);
        if (i == check) {                               /* check box, then the label */
            int w = m_width(dc, opt[i], f_mhdr) + 36, bx = x + (cw - w) / 2, bt = t + h / 2 - 11;
            m_box(dc, bx, bt, bx + 22, bt + 22, pr ? 1 : 0);
            if (g_ta) fill(dc, bx + 5, bt + 5, bx + 18, bt + 18, b_accent);
            text(dc, opt[i], bx + 36, t, x + cw, t + h, f_mhdr, pr || g_ta ? T->text : T->dim, DT_ONE);
        } else text(dc, opt[i], x, t, x + cw, t + h, f_mhdr, pr ? T->text : T->dim, DT_C);
    }
    text(dc, L"Cancel", l, cb, r, cb + h, f_mhdr, T->text, DT_C);
}
static void bt_media(HANDLE dc) {
    WCHAR t[140], u[140], a[24], b[24];
    const WCHAR *ph = (const WCHAR *)((BYTE *)g_phonew + 0x48), *ln = (const WCHAR *)((BYTE *)g_localw + 0x48), *pin = (const WCHAR *)((BYTE *)g_localw + 0x88);
    const WCHAR *ti = ID3_STR(0x10), *ar = ID3_STR(0x110);
    const DWORD white = T->text, grey = T->dim, light = T->light, dimt = T->dim;
    int on = bt_connected();
    (void)grey;
    /* top line (nothing to tap up here): link, phone name | clock | unit name, PIN */
    u[0] = 0;
    if (ln[0]) { wcpy(u, ln, 40); if (pin[0]) { wcpy(u + wlen(u), L"   PIN:", 10); wcpy(u + wlen(u), pin, 20); } }
    m_top(dc, !g_carknown ? L"Car app not found" : on ? (ph[0] ? ph : L"Phone") : L"No phone", on ? 1 : 2, u);
    m_tabs(dc, 1);
    /* song */
    if (!on) {
        text(dc, g_carknown ? L"NO PHONE CONNECTED" : L"CAR APP NOT FOUND", 20, 140, g_sw - 20, 210, f_song2, T->mute, DT_C);
        text(dc, L"Connect it on the phone, or Menu: Phone, Device", 20, 214, g_sw - 20, 250, f_mtab, dimt, DT_C);
    } else {
        m_upper(t, ti[0] ? ti : L"Bluetooth music", 140);
        text(dc, t, 20, 140, g_sw - 20, 218, m_width(dc, t, f_song) > g_sw - 40 ? f_song2 : f_song, white, DT_C);
        m_upper(u, ar, 140);
        text(dc, u, 20, 212, g_sw - 20, 254, f_artist, light, DT_C);
        t[0] = 0;
        if (g_blen && g_blen < 36000000u) { fmt_secs(a, g_bpos / 1000); fmt_secs(b, g_blen / 1000); __imp_wsprintfW(t, L"%s  /  %s", a, b); }
    }
    m_info(dc, 20, 252, g_sw - 20, 280, on ? t : NULL);
    /* controls */
    m_icon(dc, A_BPREV, 0, 58, 345);
    m_icon(dc, A_CMUTE, 0, 220, 345);
    m_icon(dc, A_BPLAY, 0, 400, 345);
    m_icon(dc, A_BSET, 0, 580, 345);
    m_icon(dc, A_BNEXT, 0, 742, 345);
    m_volbar(dc);
    if (g_sheet) {
        static const WCHAR *const opt[2] = { L"Default BT screen", L"Main menu" };
        m_sheet(dc, opt, 2, -1, A_SHEET);
    }
}
/* ---- Radio (the owner's design, Dec 12): Home's own FM station list on the right (tap = tune), the station's logo,
   name and kind on the left, then previous / settings / mute / list / next station. Home tunes the car with its own
   keys and checks the frequency after each one (tune_tick): a preset when the car has the station on one, else seek
   toward it while far, then single steps. The settings sheet scans the band into the list, resets it to the owner's
   list, switches to AM / FM and turns traffic info (RDS) on / off. AM keeps a plain frequency page. ---- */
typedef struct { WORD f; const WCHAR *name, *kind, *logo; int def; } Station;   /* def: in the default list */
static const Station KNOWN[] = {                       /* the owner's list (Bratislava) and Vienna's stations nearby */
    { 8930, L"Rádio_FM", L"alternative / indie / electronic", L"radio_fm", 1 },
    { 8990, L"Radio Wien", L"regional, Vienna", L"radio_wien", 1 },
    { 9200, L"Ö1", L"culture / news / classical", L"oe1", 1 },
    { 9380, L"Rádio Lumen", L"Christian / talk", L"radio_lumen", 1 },
    { 9430, L"Fun Rádio", L"pop / hits", L"fun_radio", 1 },
    { 9660, L"Rádio Slovensko", L"news / talk", L"radio_slovensko", 1 },
    { 9930, L"Rádio Regina Západ", L"regional, western Slovakia", L"radio_regina_zapad", 1 },
    { 9990, L"Hitradio Ö3", L"pop / hits", L"oe3", 1 },
    { 10180, L"Rádio Vlna", L"oldies / hits", L"radio_vlna", 1 },
    { 10380, L"FM4", L"alternative / indie", L"fm4", 1 },
    { 10440, L"Rádio Devín", L"culture / arts / classical", L"radio_devin", 1 },
    { 10480, L"Europa 2", L"hits / dance", L"europa_2", 1 },
    { 10580, L"Kronehit", L"hits", L"kronehit", 1 },
    { 10660, L"Rádio Melody", L"pop / hits", L"radio_melody", 1 },
    { 10760, L"Rádio Expres", L"news / pop / hits", L"radio_expres", 1 },
    /* known names and logos for stations a scan may find (not in the default list) */
    { 9330, L"R\u00e1dio Viva", L"pop / hits", L"radio_viva", 0 },
    { 9490, L"R\u00e1dio Viva", L"pop / hits", L"radio_viva", 0 },
    { 10110, L"R\u00e1dio Viva", L"pop / hits", L"radio_viva", 0 },
};
#define NKNOWN (int)(sizeof KNOWN / sizeof KNOWN[0])
#define RL_L 390                                        /* the station list: x from RL_L */
static HANDLE g_logo[NKNOWN];
static BYTE g_logo_try[NKNOWN];
static int g_rscroll;
static int known_at(DWORD f) { int i; for (i = 0; i < NKNOWN; i++) if (KNOWN[i].f == f) return i; return -1; }
static void st_default(void) { int i; g_nst = 0; for (i = 0; i < NKNOWN; i++) if (KNOWN[i].def) g_stf[g_nst++] = KNOWN[i].f; }
static void st_ready(void) { if (g_nst < 0) st_default(); }
static int st_index(DWORD f) { int i; for (i = 0; i < g_nst; i++) if (g_stf[i] == f) return i; return -1; }
static void st_name(WCHAR *t, DWORD f) {               /* "Fun Rádio", or "FM 95.1" for a station not in KNOWN */
    int k = known_at(f);
    WCHAR fq[16];
    if (k >= 0) { wcpy(t, KNOWN[k].name, 40); return; }
    radio_ftext(fq, f, 1);
    __imp_wsprintfW(t, L"FM %s", fq);
}
static HANDLE logo_get(int k) {                         /* \SDMMC\Home\Radio\<logo>.bmp, loaded once */
    WCHAR p[MAXP], nm[40];
    if (k < 0 || !p_SHLoadDIBitmap) return NULL;
    if (!g_logo_try[k]) {
        g_logo_try[k] = 1;
        __imp_wsprintfW(nm, L"Radio\\%s.bmp", KNOWN[k].logo);
        path_join(p, g_dir, nm);
        if (exists(p)) { g_logo[k] = p_SHLoadDIBitmap(p); if (!g_logo[k]) LOG(LV_WARN, L"Radio: %s is not a BMP Windows CE can read", p); }
    }
    return g_logo[k];
}
typedef struct { LONG type, w, h, wb; WORD planes, bpp; void *bits; } BMPINFO_;
static void draw_logo(HANDLE dc, DWORD f, int l, int t, int r, int b) {   /* the logo in a rounded box, else the name */
    HANDLE bm = logo_get(known_at(f));
    BMPINFO_ bi;
    rrect(dc, l, t, r, b, b_line, 14);
    rrect(dc, l + 2, t + 2, r - 2, b - 2, b_bg, 12);
    if (bm && p_GetObjectW && p_StretchBlt && p_GetObjectW(bm, sizeof bi, &bi) && bi.w > 0 && bi.h != 0) {
        int bh = bi.h < 0 ? -bi.h : bi.h, mw = r - l - 4, mh = b - t - 4, w = mw, h = mh;   /* 96 x 96 logos: 1:1 */
        HANDLE mdc = __imp_CreateCompatibleDC(dc), old;
        if (bi.w * mh > bh * mw) h = bh * mw / bi.w; else w = bi.w * mh / bh;   /* fit, keep the shape */
        if (mdc) {
            old = __imp_SelectObject(mdc, bm);
            p_StretchBlt(dc, (l + r - w) / 2, (t + b - h) / 2, w, h, mdc, 0, 0, bi.w, bh, 0x00CC0020);
            __imp_SelectObject(mdc, old);
            __imp_DeleteDC(mdc);
            return;
        }
    }
    {   WCHAR n[40];
        st_name(n, f);
        text(dc, n, l + 6, (t + b) / 2 - 20, r - 6, b - 6, f_mtime, T->dim, 0x0811); }   /* CENTER | WORDBREAK | NOPREFIX: two lines */
}
/* Tuning and scanning with the car's keys, closed loop (100 ms timer, also while Home is hidden). */
static DWORD g_tune, g_tune_t0, g_tune_kt, g_tune_from, g_tune_seen, g_tune_chg, g_tune_step;
static int g_tune_keys, g_tune_wait, g_tune_noseek, g_tune_dir, g_scan, g_scan_wrap, g_ta_send = -1;
static WORD g_scan_f[MAXST];
static int g_scan_n;
static DWORD g_scan_back;
static void tune_stop(const WCHAR *why) {
    if (why) say(why);
    g_tune = 0; g_scan = 0; g_tune_wait = 0;
    redraw();
}
static void st_show(DWORD f) {                          /* scroll the station list so f is in view */
    int i = st_index(f), rows = music_rows();
    if (i < 0 || (i >= g_rscroll && i < g_rscroll + rows)) return;
    g_rscroll = i - rows / 2;
    if (g_rscroll > g_nst - rows) g_rscroll = g_nst - rows;
    if (g_rscroll < 0) g_rscroll = 0;
}
static void tune_to(DWORD f) {
    WCHAR n[40];
    st_show(f);
    g_tune = f; g_tune_t0 = __imp_GetTickCount(); g_tune_keys = 0; g_tune_wait = 0; g_tune_noseek = 0; g_tune_dir = 0;
    st_name(n, f);
    LOG(LV_INFO, L"Radio: tuning to %u (%s)", f, n);
}
static void scan_end(void) {
    int i, j;
    for (i = 1; i < g_scan_n; i++) for (j = i; j > 0 && g_scan_f[j - 1] > g_scan_f[j]; j--) { WORD t = g_scan_f[j]; g_scan_f[j] = g_scan_f[j - 1]; g_scan_f[j - 1] = t; }
    g_scan = 0;
    if (g_scan_n) {
        WCHAR t[60];
        for (i = 0; i < g_scan_n; i++) g_stf[i] = g_scan_f[i];
        g_nst = g_scan_n; g_rscroll = 0;
        save_settings();
        __imp_wsprintfW(t, L"Scan: %d stations found", g_scan_n);
        say(t);
        LOG(LV_OK, L"Radio: scan found %d stations", g_scan_n);
    } else say(L"Scan: no stations found; the list stays as it was.");
    if (g_scan_back) tune_to(g_scan_back);
    redraw();
}
static void tune_tick(DWORD now) {
    const DWORD *rec;
    DWORD f, k = 0;
    int d, i;
    if (!g_tune && !g_scan && g_ta_send < 0) return;
    if (g_kqn || g_ckey || g_auxwant) return;           /* source / band keys still going out */
    g_rad_t = now - 1000; radio_read(now);
    rec = g_radok && g_csrc == 1 ? radio_rec() : NULL;
    if (!rec) { if ((g_tune || g_scan) && now - g_tune_t0 > 10000) tune_stop(L"Radio: the car's radio is not answering."); return; }
    if (g_ta_send >= 0) {                               /* traffic info: RDS on 0x55FF / off 0x56FF */
        if (car_key_put(g_ta_send ? 0x55FF : 0x56FF) > 0) { LOG(LV_INFO, L"Radio: RDS / traffic info %s", g_ta_send ? L"on" : L"off"); g_ta_send = -1; g_tune_kt = now; }
        return;
    }
    f = rec[0];
    if (f != g_tune_seen) { g_tune_seen = f; g_tune_chg = now; if (g_page == PG_RADIO) redraw(); }
    if (g_tune_wait) {                                  /* the last key: a step / preset moves once, a seek settles */
        if (g_tune_wait == 2) { if ((f == g_tune_from || now - g_tune_chg < 700) && now - g_tune_kt < 6000) return; }
        else if (f == g_tune_from && now - g_tune_kt < 900) return;
        if (g_tune_wait == 1 && f != g_tune_from) { DWORD st = f > g_tune_from ? f - g_tune_from : g_tune_from - f; if (st <= 50) g_tune_step = st; }
        g_tune_wait = 0;
        if (g_scan) {                                   /* a seek ended: keep the station, stop after one round */
            if (f == g_tune_from) { scan_end(); return; }
            if (f < g_tune_from) g_scan_wrap = 1;
            if (g_scan_n && (f == g_scan_f[0] || (g_scan_wrap && f >= g_scan_f[0]))) { scan_end(); return; }
            for (i = 0; i < g_scan_n && g_scan_f[i] != f; i++) {}
            if (i == g_scan_n && g_scan_n < MAXST && radio_fm(f)) g_scan_f[g_scan_n++] = (WORD)f;
            if (g_scan_n >= MAXST || now - g_tune_t0 > 180000) { scan_end(); return; }
        }
    }
    if (!radio_fm(f)) { tune_stop(L"Radio: switch to FM first (settings)."); return; }
    if (g_scan) { k = 0x443; g_tune_wait = 2; }
    else if (g_tune) {
        d = (int)g_tune - (int)f;
        if (!d || (g_tune_step && (d < 0 ? -d : d) < (int)g_tune_step)) {
            LOG(LV_OK, L"Radio: on %u after %d keys", f, g_tune_keys);
            st_show(f);
            g_tune = 0; redraw(); return;
        }
        if (g_tune_keys >= 80 || now - g_tune_t0 > 60000) {
            LOG(LV_WARN, L"Radio: gave up tuning to %u (at %u)", g_tune, f);
            tune_stop(L"Radio: could not reach that station."); return;
        }
        if (g_tune_dir && (d > 0) != (g_tune_dir > 0)) g_tune_noseek = 1;   /* passed it: single steps from here */
        g_tune_dir = d > 0 ? 1 : -1;
        if (!g_tune_keys)                               /* on one of this band's presets: one key */
            for (i = 2; i < 8; i++) if (rec[i] == g_tune) { k = 0x21FF + 0x100 * (DWORD)(i - 2); g_tune_wait = 1; break; }
        if (!k) {
            if (!g_tune_noseek && (d > 60 || d < -60)) { k = d > 0 ? 0x443 : 0x543; g_tune_wait = 2; }
            else { k = d > 0 ? 0x434 : 0x334; g_tune_wait = 1; }
        }
    } else return;
    if (car_key_put(k) <= 0) { g_tune_wait = 0; return; }   /* the car has not taken the last key: next tick */
    g_tune_keys++; g_tune_kt = now; g_tune_from = f; g_tune_chg = now;
}
static void scan_start(void) {
    const DWORD *rec = g_radok ? radio_rec() : NULL;
    g_scan = 1; g_scan_n = 0; g_scan_wrap = 0; g_tune = 0; g_tune_wait = 0; g_tune_keys = 0;
    g_tune_t0 = __imp_GetTickCount();
    g_scan_back = rec && radio_fm(rec[0]) ? rec[0] : 0;
    LOG(LV_INFO, L"Radio: scanning the band");
}
static void paint_radio(HANDLE dc) {
    WCHAR t[60], u[60], f[16];
    const DWORD *rec = g_radok ? radio_rec() : NULL;
    DWORD fq = rec ? rec[0] : 0, pre = rec ? rec[1] : 0;
    int band = g_radok ? ((const BYTE *)g_rad)[0x4E] : 0, fm = radio_fm(fq), i, busy = g_kqn > 0, lst = g_rlist, cur;
    st_ready();
    t[0] = u[0] = 0;
    if (rec && (fm || radio_am(fq))) __imp_wsprintfW(t, fm ? L"FM%d" : L"AM%d", fm ? (band < 3 ? band + 1 : 1) : (band >= 3 ? band - 2 : 1));
    if (rec && pre >= 1 && pre <= 6) __imp_wsprintfW(u, L"PRESET %u", pre);
    m_top(dc, t[0] ? t : L"Radio", 0, u);
    m_tabs(dc, 3);
    if (!g_carknown) { m_big(dc, L"Car app not found", 130, 206); m_volbar(dc); return; }
    if (g_csrc != 1) {                                  /* not on radio (yet) */
        m_big(dc, busy ? L"Switching..." : L"Radio is off", 130, 206);
        if (!busy) m_sub(dc, L"tap RADIO above or a station to switch to it", 204, 244);
        m_info(dc, 20, 244, g_sw - 20, 270, NULL);
        m_icon(dc, A_CMUTE, 0, 400, 352);
        m_volbar(dc);
        return;
    }
    if (rec && radio_am(fq)) {                          /* AM: the frequency, seek down / settings / mute / seek up */
        radio_ftext(f, fq, 0);
        __imp_wsprintfW(t, L"%s kHz", f);
        m_big(dc, t, 140, 218);
        m_info(dc, 20, 252, g_sw - 20, 280, L"AM: seek with the arrows; FM again in settings");
        m_icon(dc, A_RSEEK, -1, 58, 352);
        m_icon(dc, A_BSET, 0, 290, 352);
        m_icon(dc, A_CMUTE, 0, 510, 352);
        m_icon(dc, A_RSEEK, 1, 742, 352);
    } else {
        int cx = lst ? RL_L / 2 : g_sw / 2, k = known_at(fq);
        cur = st_index(fq);
        if (lst) {                                      /* the list on the right: tap = tune; drag to scroll */
            int rows = music_rows();
            for (i = 0; i < rows && g_rscroll + i < g_nst; i++) {
                int j = g_rscroll + i, y = music_top() + i * MROW, pr = g_press >= 0 && g_btn[g_press].id == A_RROW && g_btn[g_press].arg == j;
                int on = j == cur, go = g_tune && g_tune == g_stf[j];
                add_btn(RL_L, y, g_sw - 20, y + MROW, A_RROW, j);
                if (on || pr || go) rrect(dc, RL_L + 10, y + 1, g_sw - 28, y + MROW - 1, pr || go ? b_line : b_btn, 8);
                st_name(t, g_stf[j]);
                text(dc, t, RL_L + 22, y, g_sw - 150, y + MROW, f_mtab, on || pr ? T->text : T->light, DT_ONE);
                radio_ftext(f, g_stf[j], 1);
                __imp_wsprintfW(u, L"%s MHz", f);
                text(dc, u, g_sw - 155, y, g_sw - 36, y + MROW, f_mtab, on || pr ? T->text : T->dim, DT_R);
            }
            if (g_nst > rows) {
                int h = 404 - music_top(), th = h * rows / g_nst, ty = music_top() + h * g_rscroll / g_nst;
                fill(dc, g_sw - 14, music_top(), g_sw - 11, 404, mb_track);
                fill(dc, g_sw - 14, ty, g_sw - 11, ty + (th < 12 ? 12 : th), mb_grey);
            }
        }
        if (fm) {
            radio_ftext(f, fq, 1);
            draw_logo(dc, fq, cx - 50, 126, cx + 50, 226);
            st_name(t, fq);
            m_upper(u, t, 60);
            if (lst) text(dc, u, 10, 230, RL_L - 10, 268, m_width(dc, u, f_artist) > RL_L - 20 ? f_mtab : f_artist, T->text, DT_C);
            else text(dc, u, 20, 228, g_sw - 20, 274, m_width(dc, u, f_song2) > g_sw - 40 ? f_artist : f_song2, T->text, DT_C);
            if (k >= 0) __imp_wsprintfW(t, L"%s MHz  ·  %s", f, KNOWN[k].kind); else __imp_wsprintfW(t, L"%s MHz", f);
            m_upper(u, t, 60);
            text(dc, u, lst ? 10 : 20, lst ? 268 : 274, lst ? RL_L - 10 : g_sw - 20, lst ? 292 : 302, f_mtime, T->light, DT_C);
        } else m_big(dc, g_radok ? L"---" : L"No radio data", 140, 218);
        if (g_scan) { WCHAR g[16]; radio_ftext(g, g_tune_seen, 1); __imp_wsprintfW(t, L"SCANNING... %s  (%d FOUND)", g, g_scan_n); text(dc, t, lst ? 10 : 20, lst ? 294 : 304, lst ? RL_L - 10 : g_sw - 20, lst ? 316 : 326, f_mtime, T->text, DT_C); }
        else if (g_tune) { st_name(t, g_tune); m_upper(u, t, 60); __imp_wsprintfW(t, L"TUNING TO %s...", u); text(dc, t, lst ? 10 : 20, lst ? 294 : 304, lst ? RL_L - 10 : g_sw - 20, lst ? 316 : 326, f_mtime, T->text, DT_C); }
        else m_info(dc, lst ? 10 : 20, lst ? 294 : 304, lst ? RL_L - 10 : g_sw - 20, lst ? 316 : 326, NULL);
        if (lst) {                                      /* five small icons; the list one on a grey square (on) */
            static const int X[5] = { 52, 120, 195, 270, 338 };
            int y = 368;
            g_icon_hw = 33;
            rrect(dc, X[3] - 24, y - 24, X[3] + 24, y + 24, b_btn, 10);
            m_icon(dc, A_RST, -1, X[0], y); m_icon(dc, A_BSET, 0, X[1], y); m_icon(dc, A_CMUTE, 0, X[2], y);
            m_icon(dc, A_RLIST, 0, X[3], y); m_icon(dc, A_RST, 1, X[4], y);
            g_icon_hw = 62;
        } else {
            m_icon(dc, A_RST, -1, 58, 362);
            m_icon(dc, A_BSET, 0, 220, 362);
            m_icon(dc, A_CMUTE, 0, 400, 362);
            m_icon(dc, A_RLIST, 0, 580, 362);
            m_icon(dc, A_RST, 1, 742, 362);
        }
    }
    m_volbar(dc);
    if (g_sheet) {
        const WCHAR *opt[5];
        opt[0] = g_scan ? L"Stop scan" : L"Scan stations";
        opt[1] = L"Reset to my list";
        opt[2] = rec && radio_am(fq) ? L"Switch to FM" : L"Switch to AM";
        opt[3] = L"Traffic info (RDS)";
        opt[4] = L"Car radio screen";
        m_sheet(dc, opt, 5, 3, A_RSHEET);
    }
}
/* ---- CD: the car's disc player. Next / previous use the steering-wheel codes (0x442 / 0x542) [unknown for the disc
   source: the disc key handler 0x3B278 is not mapped yet]; the track list stays on the car's own CD screen. ---- */
static void paint_cd(HANDLE dc) {
    int on = g_csrc == 2;
    m_top(dc, L"CD", 0, NULL);
    m_tabs(dc, 4);
    m_big(dc, on ? L"CD" : g_kqn ? L"Switching..." : L"CD is off", 130, 206);
    if (!on) m_sub(dc, g_kqn ? L"to the car's CD player" : L"tap CD above to switch to it", 204, 244);
    m_info(dc, 20, 252, g_sw - 20, 280, on ? L"track list and details: the car's CD screen (middle icon)" : NULL);
    m_icon(dc, A_CDKEY, -1, 100, 345);
    m_icon(dc, A_CMUTE, 0, 300, 345);
    m_icon(dc, A_CARSCR, 4, 500, 345);
    m_icon(dc, A_CDKEY, 1, 700, 345);
    m_volbar(dc);
}
/* ---- AUX: the AUX socket; nothing to control but the volume ---- */
static void paint_aux(HANDLE dc) {
    int on = g_csrc == 8;
    m_top(dc, L"AUX", 0, NULL);
    m_tabs(dc, 6);
    m_big(dc, on ? L"AUX in" : g_kqn || g_auxwant ? L"Switching..." : L"AUX is off", 130, 206);
    if (!on) m_sub(dc, g_kqn || g_auxwant ? L"to the AUX input" : L"tap AUX above to switch to it", 204, 244);
    m_info(dc, 20, 252, g_sw - 20, 280, NULL);
    m_icon(dc, A_CMUTE, 0, 400, 345);
    m_volbar(dc);
}
/* ---- SD: Home's own player (DirectShow), the owner's design (Dec 12). Song big, folder under it, the time, then
   previous / mute / play-pause / list / next. The list icon (or SD again) toggles the song list on the right; the
   player then moves into the left part with small icons. ---- */
#define ML_L 390                                        /* the side list: x from ML_L */
static void paint_sd(HANDLE dc) {
    WCHAR t[MAXP], u[MAXP], a[24], b[24];
    DWORD pos = 0, dur = 0;
    int i, lst = g_mlist;
    __imp_wsprintfW(t, L"%d songs", g_nsong);
    m_top(dc, L"SD card", 0, g_nsong ? t : NULL);
    m_tabs(dc, 2);
    if (lst) {                                          /* the list on the right: tap a song to play it; drag to scroll */
        int rows = music_rows();
        if (!g_nsong) text(dc, g_scanned ? L"NO MUSIC ON THE SD CARD" : L"LOOKING FOR MUSIC...", ML_L, 200, g_sw - 20, 240, f_mtab, T->dim, DT_C);
        for (i = 0; i < rows && g_mscroll + i < g_nsong; i++) {
            int k = g_mscroll + i, y = music_top() + i * MROW, pr = g_press >= 0 && g_btn[g_press].id == A_SONG && g_btn[g_press].arg == k, cur = k == g_cur;
            add_btn(ML_L, y, g_sw - 20, y + MROW, A_SONG, k);
            if (cur || pr) rrect(dc, ML_L + 10, y + 1, g_sw - 28, y + MROW - 1, pr ? b_line : b_btn, 8);
            else if (i && k - 1 != g_cur) fill(dc, ML_L + 22, y, g_sw - 40, y + 1, mb_track);
            song_name(t, k, 80);
            text(dc, t, ML_L + 22, y, g_sw - 130, y + MROW, f_mtab, pr || cur ? T->text : T->light, DT_ONE);
            song_folder(t, k, 60);
            text(dc, t, g_sw - 130, y, g_sw - 40, y + MROW, f_mtime, T->mute, DT_R);
        }
        if (g_nsong > rows) {                           /* where in the list: a thin bar on the right */
            int h = 404 - music_top(), th = h * rows / g_nsong, ty = music_top() + h * g_mscroll / g_nsong;
            fill(dc, g_sw - 14, music_top(), g_sw - 11, 404, mb_track);
            fill(dc, g_sw - 14, ty, g_sw - 11, ty + (th < 12 ? 12 : th), mb_grey);
        }
    } else add_btn(20, 130, g_sw - 20, 250, A_MLIST, 0);   /* the title opens the list too */
    t[0] = 0;
    if (g_cur >= 0) song_name(t, g_cur, 140);
    else wcpy(t, g_nsong ? L"SD card music" : g_scanned ? L"No music" : L"Looking...", MAXP);
    m_upper(u, t, 140);
    if (lst) {                                          /* left part: smaller lines */
        text(dc, u, 10, 186, ML_L - 10, 226, m_width(dc, u, f_artist) > ML_L - 20 ? f_mtab : f_artist, T->text, DT_C);
        if (g_cur >= 0) { song_folder(t, g_cur, 140); m_upper(u, t, 140); text(dc, u, 10, 226, ML_L - 10, 248, f_mtab, T->light, DT_C); }
    } else {
        m_big(dc, t, 140, 218);
        if (g_cur >= 0) { song_folder(t, g_cur, 140); m_sub(dc, t, 212, 254); }
        else if (!g_nsong) m_sub(dc, L"mp3, wma or wav on the SD card", 212, 254);
    }
    t[0] = 0;
    if (g_gb && music_pos(&pos, &dur)) { fmt_secs(a, pos); fmt_secs(b, dur); __imp_wsprintfW(t, L"%s  /  %s", a, b); }
    if (lst) m_info(dc, 10, 248, ML_L - 10, 270, t);
    else m_info(dc, 20, 252, g_sw - 20, 280, t);
    if (lst) {                                          /* five small icons; the list one on a grey square (on) */
        static const int X[5] = { 51, 118, 195, 272, 339 };
        int y = 371;
        g_icon_hw = 33;
        rrect(dc, X[3] - 24, y - 24, X[3] + 24, y + 24, b_btn, 10);
        m_icon(dc, A_MPREV, 0, X[0], y); m_icon(dc, A_CMUTE, 0, X[1], y); m_icon(dc, A_MPLAY, 0, X[2], y);
        m_icon(dc, A_MLIST, 0, X[3], y); m_icon(dc, A_MNEXT, 0, X[4], y);
        g_icon_hw = 62;
    } else {
        m_icon(dc, A_MPREV, 0, 58, 345);
        m_icon(dc, A_CMUTE, 0, 220, 345);
        m_icon(dc, A_MPLAY, 0, 400, 345);
        m_icon(dc, A_MLIST, 0, 580, 345);
        m_icon(dc, A_MNEXT, 0, 742, 345);
    }
    m_volbar(dc);
}
/* ---- AV: the video input (tvd_service). The picture starts by itself in the box on the left; a tap on it goes
   full screen, a tap on the full-screen picture comes back here (and the box starts again). Holding the box 2 s
   tries the next box size. ---- */
static void paint_av(HANDLE dc) {
    WCHAR t[40];
    const DWORD *bx = VBOXES[0];
    int i, on = g_vstate == V_BOX, x0 = 410, h = 50, gap = 6;
    __imp_wsprintfW(t, L"Input %d", g_vport);
    m_top(dc, L"Video in", 0, t);
    m_tabs(dc, 7);
    add_btn(bx[0], bx[1], bx[2], bx[3], A_VBOX, 0);
    if (!on) {                                          /* the overlay draws over this box */
        int busy = g_vstate == V_STARTING || g_vstate == V_QUITTING;
        m_box(dc, bx[0], bx[1], bx[2] - 1, bx[3] - 1, 2);
        text(dc, busy ? L"STARTING..." : L"PICTURE", bx[0], (bx[1] + bx[3]) / 2 - 30, bx[2], (bx[1] + bx[3]) / 2, f_mtab, T->dim, DT_C);
        text(dc, busy ? L"camera / AV-in" : L"tap to show", bx[0], (bx[1] + bx[3]) / 2, bx[2], (bx[1] + bx[3]) / 2 + 26, f_mtime, T->mute, DT_C);
        if (g_vsz) { __imp_wsprintfW(t, L"box %s", VBOX_L[g_vsz]); text(dc, t, bx[0], bx[3] - 34, bx[2], bx[3] - 8, f_mtime, T->mute, DT_C); }
    }
    for (i = 0; i < 5; i++) {                           /* the five inputs, the current one in white */
        int top = bx[1] + i * (h + gap), pr = g_press >= 0 && g_btn[g_press].id == A_VPORT && g_btn[g_press].arg == i;
        __imp_wsprintfW(t, L"Video source %d", i);
        add_btn(x0, top, g_sw - 20, top + h, A_VPORT, i);
        rrect(dc, x0 + 2, top + 2, g_sw - 22, top + h - 2, pr ? b_line : b_btn, 10);
        text(dc, t, x0, top, g_sw - 20, top + h, f_artist, i == g_vport || pr ? T->text : T->mute, DT_C);
    }
    m_volbar(dc);
}
static void paint_bt(HANDLE dc) {                    /* PG_BT: Media page (BT music + sources), PG_PHONE: calls etc. */
    static const WCHAR *const L5[] = { L"Menu", L"Calls", L"Contacts", L"Keypad", L"Device" };
    int gap = 10, w = (g_sw - 24 - gap * 4) / 5, y = bar_y(), i;
    if (g_page == PG_BT && g_bst >= 8 && g_bst <= 10) { g_page = PG_PHONE; g_btab = BT_CALLS; }   /* calls live on the Phone page */
    if (g_page == PG_BT) { bt_media(dc); return; }
    if (g_page == PG_PHONE && g_btab == BT_MUSIC) g_btab = BT_CALLS;
    bt_header(dc);
    if (g_page == PG_PHONE && g_btab == BT_KEYPAD) bt_keypad(dc);
    else if (g_bst >= 8 && g_bst <= 10) bt_call(dc);         /* a call takes over both pages */
    else if (g_page == PG_BT) bt_music(dc);
    else if (g_btab == BT_PHONE) bt_phone(dc);
    else bt_list(dc);
    if (g_page == PG_BT) { src_bar(dc, 1); return; }
    button(dc, 12, y, 12 + w, cbot() - 8, L5[0], A_HOME, 0, 0);
    for (i = 1; i < 5; i++) button(dc, 12 + i * (w + gap), y, i == 4 ? g_sw - 12 : 12 + i * (w + gap) + w, cbot() - 8, L5[i], A_BTAB, i, g_btab == i);
}
static void bt_action(int id, int arg) {
    switch (id) {
    case A_BTAB: g_page = PG_PHONE; g_btab = arg; g_bscroll = 0; g_dial_i = -1; bt_read(__imp_GetTickCount(), 1); break;
    case A_BCLIST: g_clist = arg; g_bscroll = 0; g_dial_i = -1; break;
    case A_BPLAY: if (bt_connected()) bt_cmd(17, NULL); break;
    case A_BPREV: if (bt_connected()) bt_cmd(15, NULL); break;
    case A_BNEXT: if (bt_connected()) bt_cmd(16, NULL); break;
    case A_BCONN:
        if (arg == 5 && bt_connected()) { say(L"The phone is already connected."); break; }
        bt_cmd((DWORD)arg, NULL);
        break;
    case A_BPBSYNC: if (bt_connected() && bt_cmd(18, NULL)) say(L"Asked the phone for its contacts: allow it on the phone if it asks."); break;
    case A_BKEY: {
        int n = wlen(g_dialed);
        if (g_bst == 10 && arg != '+') { WCHAR k[2]; k[0] = (WCHAR)arg; k[1] = 0; bt_cmd(10, k); }   /* tone into the call */
        if (n < 23) { g_dialed[n] = (WCHAR)arg; g_dialed[n + 1] = 0; }
        break;
    }
    case A_BDEL: { int n = wlen(g_dialed); if (n) g_dialed[n - 1] = 0; break; }
    case A_BDIAL:
        if (!bt_connected()) { say(L"No phone connected."); break; }
        if (!g_dialed[0]) { say(L"Enter a number first."); break; }
        if (bt_cmd(9, g_dialed)) say(L"Calling...");
        break;
    case A_BANS: if (g_bst == 9) bt_cmd(8, NULL); break;
    case A_BHANG: if (g_bst >= 8) bt_cmd(11, NULL); break;      /* rejects when ringing, ends otherwise */
    case A_BMIC: if (g_bst >= 8 && bt_cmd(13, NULL)) g_call_mic = !g_call_mic; break;
    case A_BAUDIO: if (g_bst >= 8 && bt_cmd(12, NULL)) say(L"Call audio switched (car <-> phone)."); break;
    case A_BROW: {
        DWORD now = __imp_GetTickCount();
        const WCHAR *num = g_btab == BT_CALLS ? cl_num(g_clist, arg) : pb_num(arg);
        if (!num[0] || !bt_connected()) { g_dial_i = -1; break; }
        if (g_dial_i == arg && now - g_dial_t < 4000) {
            WCHAR d[24];
            int n = 0;
            for (; *num && n < 23; num++) if ((*num >= '0' && *num <= '9') || *num == '+' || *num == '*' || *num == '#') d[n++] = *num;
            d[n] = 0;                                         /* like the car's keypad: digits only, no spaces */
            g_dial_i = -1;
            if (n && bt_cmd(9, d)) say(L"Calling...");
        }
        else { g_dial_i = arg; g_dial_t = now; }                  /* two taps: no calls from a stray touch */
        break;
    }
    }
}

/* ---------------- actions ---------------- */
static void action(int id, int arg) {
    DWORD now = __imp_GetTickCount();
    switch (id) {
    case A_HOME: g_page = PG_HOME; break;
    case A_CMUTE:                                       /* the car's mute key 0x712 (toggles, like the panel) */
        car_open();
        if (!g_vok) { say(g_carpid ? L"This car app is not the known one: mute with the knob." : L"The car app is not running."); break; }
        g_ckey = 0x712; g_ckey_t = now; car_src_tick(now);
        break;
    case A_BSET: g_sheet = 1; break;                    /* BT page: the sheet with the car's screens */
    case A_SHEET:
        g_sheet = 0;
        if (!arg) break;
        car_open();
        if (!g_vok) { say(L"The car app is not the known one (or not running): use Car UI on the Menu."); break; }
        /* 1: the car's own BT screen. Its key is not known yet (GotoWin 7 sits in the key path 0x39990, not mapped):
           until then the car's main menu, where BT is one tap. 2: the car's main menu (0x511). */
        kq_add(0x511);
        if (g_mplaying) music_toggle();
        LOG(LV_INFO, L"BT sheet: %s", arg == 1 ? L"car's BT screen (main menu for now)" : L"car's main menu");
        hide(1, 0);
        return;
    case A_CVOL: car_vol_set((g_vwant >= 0 ? g_vwant : g_vlev) + arg); break;
    case A_NAV:
        if (g_navit >= 0) launch(g_navit);
        else say(L"No Navit found on the SD card. Unpack navit for Windows CE onto the card (any folder).");
        break;
    case A_APPS: g_page = PG_APPS; g_scroll = 0; break;
    case A_CLOCKS: g_page = PG_CLOCKS; break;
    case A_CTAB: g_ctab = arg; break;
    case A_SETTINGS: g_page = PG_SETTINGS; break;
    case A_VIDEO: g_page = PG_VIDEO; g_vauto = 1; break;
    case A_MUSIC: g_page = PG_MUSIC; break;
    case A_MEDIA: g_page = PG_BT; bt_read(now, 1); break;
    case A_BT: g_page = PG_PHONE; if (g_btab == BT_MUSIC) g_btab = BT_CALLS; g_bscroll = 0; bt_read(now, 1); break;
    case A_MREP: g_repeat = (g_repeat + 1) % 3; save_settings(); break;
    case A_SRC:
        if (arg == 1) { g_page = PG_BT; bt_read(now, 1); }
        else if (arg == 2) { if (g_page == PG_MUSIC) g_mlist = !g_mlist; g_page = PG_MUSIC; }   /* SD again: the song list */
        else if (arg == 7) { g_page = PG_VIDEO; g_vauto = 1; }
        else if (arg == 3 || arg == 4 || arg == 6) {    /* Radio / CD / AUX: our page; switch the car's source if needed */
            static const DWORD want[7] = { 0, 0, 0, 1, 2, 0, 8 };
            g_page = arg == 3 ? PG_RADIO : arg == 4 ? PG_CD : PG_AUX;
            g_rad_t = now - 1000; radio_read(now);
            if (g_kqn) break;                           /* already switching */
            if (g_vok && g_csrc != want[arg] && car_go(arg)) return;
            if (!g_vok) say(g_carpid ? L"This car app is not the known one: use Car UI on the Menu." : L"The car app is not running.");
        } else if (car_source(arg)) {                   /* USB: the car's own screen comes up: step aside like Car UI */
            if (g_mplaying) music_toggle();
            hide(1, 0);
            return;
        }
        break;
    case A_RSEEK: case A_RTUNE: case A_RPRE: case A_RSCAN: case A_CDKEY: {   /* car keys, Home stays in front */
        DWORD held = now - g_down_t, k;
        car_open();
        if (!g_vok) { say(L"The car app is not the known one (or not running)."); break; }
        if (id == A_RSCAN && held < 1500) { say(L"Hold the magnifier 2 s: it scans and stores stations over the presets."); break; }
        k = id == A_RSEEK ? (arg > 0 ? 0x443 : 0x543) : id == A_RTUNE ? (arg > 0 ? 0x434 : 0x334)
          : id == A_RPRE ? (held >= 1500 ? 0x27FF : 0x21FF) + 0x100 * (DWORD)(arg - 1) : id == A_RSCAN ? 0x51FF : arg > 0 ? 0x442 : 0x542;
        if (id == A_RPRE && held >= 1500) { WCHAR t[40]; __imp_wsprintfW(t, L"Stored on preset %d", arg); say(t); }
        if (id == A_RSCAN) say(L"Scanning: the presets fill with the stations found.");
        kq_add(k);
        break;
    }
    case A_RST: case A_RROW: {                          /* a station: the next / previous one in the list, or a row */
        const DWORD *rec = g_radok ? radio_rec() : NULL;
        DWORD fq = rec ? rec[0] : 0, want = 0;
        st_ready();
        if (!g_nst) { say(L"The station list is empty: scan or reset it in settings."); break; }
        if (id == A_RROW) { if (arg >= 0 && arg < g_nst) want = g_stf[arg]; }
        else if (arg > 0) { int j; for (j = 0; j < g_nst && g_stf[j] <= fq; j++) {} want = g_stf[j < g_nst ? j : 0]; }
        else { int j; for (j = g_nst - 1; j >= 0 && g_stf[j] >= fq; j--) {} want = g_stf[j >= 0 ? j : g_nst - 1]; }
        if (!want) break;
        g_scan = 0;
        car_open();
        if (!g_vok) { say(L"The car app is not the known one (or not running)."); break; }
        tune_to(want);
        if (g_csrc != 1 && !g_kqn && car_go(3)) return;  /* radio first: the car's screen, then NAVI back */
        break;
    }
    case A_RLIST: g_rlist = !g_rlist; break;
    case A_RSHEET:
        if (arg != 4) g_sheet = 0;                      /* the check box row keeps the sheet open */
        if (!arg) break;
        car_open();
        if (!g_vok && arg != 2) { say(L"The car app is not the known one (or not running)."); break; }
        if (arg == 1) { if (g_scan) { scan_end(); } else if (g_csrc == 1) { scan_start(); say(L"Scanning the FM band: the list fills with what is found."); } else say(L"Switch to the radio first."); }
        else if (arg == 2) { g_scan = 0; g_tune = 0; st_default(); g_nst = -1; save_settings(); st_ready(); g_rscroll = 0; say(L"Station list reset to your list."); }
        else if (arg == 3) {                            /* AM / FM: band keys on the car's radio screen, then NAVI */
            const DWORD *rec = g_radok ? radio_rec() : NULL;
            int am = !(rec && radio_am(rec[0]));
            if (g_kqn || g_csrc != 1) { say(L"Switch to the radio first."); break; }
            g_tune = 0; g_scan = 0;
            kq_add(0xC11); kq_add(KQ_DELAY | 900); kq_add(KQ_BAND | (DWORD)am); kq_add(KQ_DELAY | 700); kq_add(KQ_NAVI);
            LOG(LV_INFO, L"Radio: switching to %s", am ? L"AM" : L"FM");
            hide(0, 0);
            return;
        } else if (arg == 4) { g_ta = !g_ta; save_settings(); g_ta_send = g_ta; }
        else if (arg == 5) { if (car_source(3)) { hide(1, 0); return; } }
        break;
    case A_RBAND:                                       /* band: 0xC11 opens the car's radio screen, 0xC11 again = next band */
        car_open();
        if (!g_vok || g_kqn) break;
        kq_add(0xC11); kq_add(KQ_DELAY | 900); kq_add(0xC11); kq_add(KQ_DELAY | 700); kq_add(KQ_NAVI);
        hide(0, 0);
        return;
    case A_CARSCR:                                      /* the car's own screen for this source (CD: track list) */
        if (car_source(arg)) { hide(1, 0); return; }
        break;
    case A_MLIST:
        g_mlist = !g_mlist;
        if (!g_mlist) break;
        if (g_cur >= 0 && (g_cur < g_mscroll || g_cur >= g_mscroll + music_rows())) {
            g_mscroll = g_cur;
            if (g_mscroll > g_nsong - music_rows()) g_mscroll = g_nsong - music_rows();
            if (g_mscroll < 0) g_mscroll = 0;
        }
        break;
    case A_BTAB: case A_BCLIST: case A_BPLAY: case A_BPREV: case A_BNEXT: case A_BCONN: case A_BPBSYNC: case A_BROW:
    case A_BKEY: case A_BDEL: case A_BDIAL: case A_BANS: case A_BHANG: case A_BMIC: case A_BAUDIO: bt_action(id, arg); break;
    case A_SONG: make_order(arg); music_play(arg); break;   /* the side list stays */
    case A_MPLAY: music_toggle(); break;
    case A_MNEXT: if (g_cur < 0) music_toggle(); else music_step(1); break;
    case A_MPREV: {
        DWORD pos, dur;
        if (music_pos(&pos, &dur) && pos > 3) music_seek(0);            /* like every player: restart first */
        else if (g_cur >= 0) music_step(-1);
        break;
    }
    case A_MVOL: g_mvol += arg; if (g_mvol < 0) g_mvol = 0; if (g_mvol > 10) g_mvol = 10; music_volume(); save_settings(); break;
    case A_MSHUF: g_shuffle = !g_shuffle; make_order(g_cur >= 0 ? g_cur : 0); save_settings(); break;
    case A_MSEEK: {
        DWORD pos, dur;
        int w = g_sw - 40 - 470;
        if (music_pos(&pos, &dur) && dur && w > 0) {
            int x = g_tap_x - 484;
            if (x < 0) x = 0;
            if (x > w) x = w;
            music_seek(dur * (DWORD)x / (DWORD)w);
        }
        break;
    }
    case A_MUP: g_mscroll -= music_rows(); if (g_mscroll < 0) g_mscroll = 0; break;
    case A_MDOWN: if (g_mscroll + music_rows() < g_nsong) g_mscroll += music_rows(); break;
    case A_MCAR:
        if (g_mplaying) music_toggle();
        LOG(LV_INFO, L"Music: opening the car's %s", arg == 1 ? L"Bluetooth music" : L"radio");
        hide(1, 0);
        return;
    case A_VPORT:
        g_vport = arg;
        if (g_vstate == V_BOX) { HANDLE w = tvd_window(); if (w) video_send(w); }   /* new input in the running box */
        break;
    case A_VSNAP: video_snap(); break;
    case A_VBOX:                                       /* the box: tap = full screen (or start), hold 2 s = next size */
        if (now - g_down_t >= 2000) { action(A_VSIZE, 0); return; }
        if (g_vstate == V_BOX) video_start(0);
        else if (g_vstate == V_IDLE) video_start(1);
        break;
    case A_VSIZE:
        g_vsz = (g_vsz + 1) % NVBOX;
        LOG(LV_INFO, L"Video: box size %s", VBOX_L[g_vsz]);
        if (g_vstate == V_BOX) {                       /* running: restart it with the new size */
            video_quit(tvd_window());
            g_vwant_mode = 1; g_vstate = V_QUITTING; g_vt0 = __imp_GetTickCount();
        } else if (VBOXES[g_vsz][3] > 410) say(L"This size covers the buttons: it stops by itself after 10 s.");
        redraw();
        break;
    case A_VSHOW: if (arg == 1 && (g_vstate == V_BOX || g_vstate == V_STARTING)) video_stop(); else video_start(arg); break;
    case A_CEPROBE:
        if (g_ceprobe >= 0) launch(g_ceprobe);
        else say(L"CEProbe.exe is not on the SD card: copy it next to GOCE.exe.");
        break;
    case A_TOUCH: touch_clear(); g_page = PG_TOUCH; break;
    case A_TCLEAR: touch_clear(); break;
    case A_CAR:
        LOG(LV_INFO, L"Car UI: hiding");
        hide(1, 0);
        return;
    case A_APP: launch(arg); break;
    case A_UP: g_scroll -= apps_rows(); if (g_scroll < 0) g_scroll = 0; break;
    case A_DOWN: if (g_scroll + apps_rows() < g_napp) g_scroll += apps_rows(); break;
    case A_RESCAN: scan_apps(); g_scroll = 0; break;
    case A_SW_GO:
        if (g_sw_run) { g_sw_acc += now - g_sw_t0; g_sw_run = 0; }
        else { g_sw_t0 = now; g_sw_run = 1; }
        break;
    case A_SW_LAP: if (g_sw_run && g_nlap < 60) g_laps[g_nlap++] = sw_ms(); break;
    case A_SW_RESET: g_sw_run = 0; g_sw_acc = 0; g_nlap = 0; break;
    case A_TM_PRESET: g_tm_set = (DWORD)arg * 60; g_tm_left = g_tm_set * 1000; break;
    case A_TM_MINUS: if (g_tm_set > 60) g_tm_set -= 60; g_tm_left = g_tm_set * 1000; break;
    case A_TM_PLUS: if (g_tm_set < 180 * 60) g_tm_set += 60; g_tm_left = g_tm_set * 1000; break;
    case A_TM_GO:
        if (g_tm_alarm) { g_tm_alarm = 0; g_tm_left = g_tm_set * 1000; }
        else if (g_tm_run) { g_tm_left = tm_left(); g_tm_run = 0; }
        else { if (!g_tm_left) g_tm_left = g_tm_set * 1000; g_tm_end = now + g_tm_left; g_tm_run = 1; }
        break;
    case A_TM_RESET: g_tm_run = g_tm_alarm = 0; g_tm_left = g_tm_set * 1000; break;
    case A_THEME: g_theme = arg; make_brushes(); save_settings(); LOG(LV_INFO, L"Theme: %s", T->name); break;
    case A_CLOCK: g_clock24 = arg; save_settings(); break;
    case A_CLOSE: LOG(LV_INFO, L"Home closed"); __imp_DestroyWindow(g_hwnd); return;
    }
    redraw();
}
static int hit(int x, int y) {
    for (int i = g_nbtn - 1; i >= 0; i--)
        if (x >= g_btn[i].r.left && x < g_btn[i].r.right && y >= g_btn[i].r.top && y < g_btn[i].r.bottom) return i;
    return -1;
}

/* ---------------- window procedure ---------------- */
static int g_down_y, g_down_x, g_down_scroll, g_dragged;
static LRESULT wndproc(HANDLE hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    int x = (short)(lp & 0xFFFF), y = (short)((unsigned)lp >> 16);
    switch (msg) {
    case 0x0014: return 1;                                 /* WM_ERASEBKGND */
    case 0x000F: on_paint(hwnd); return 0;                 /* WM_PAINT */
    case 0x0201:                                           /* WM_LBUTTONDOWN */
        __imp_SetCapture(hwnd);
        if (g_page == PG_TOUCH) touch_event(x, y, 0);
        g_down_t = __imp_GetTickCount();
        g_down_y = y; g_down_x = x; g_down_scroll = g_page == PG_RADIO ? g_rscroll : g_page == PG_MUSIC ? g_mscroll : g_page == PG_PHONE ? g_bscroll : g_scroll; g_dragged = 0;
        if (g_tm_alarm) { action(A_TM_GO, 0); g_press = -1; return 0; }   /* any tap stops the alarm */
        g_press = y >= HDR_H ? hit(x, y) : -1;
        if (!g_sheet && y >= (media_page() ? 410 : cbot()) && x >= VS_L - 16 && x < vs_r() + 16 && g_vlev >= 0) { g_vdrag = 1; g_press = -1; car_vol_set(vol_from_x(x)); }
        redraw();
        return 0;
    case 0x0200:                                           /* WM_MOUSEMOVE: drag the app list, the volume */
        if (g_page == PG_TOUCH) { if (wp & 1) { touch_event(x, y, 1); redraw(); } return 0; }
        if ((wp & 1) && g_vdrag && g_vok) { int v = vol_from_x(x); if (v != g_vwant) { car_vol_set(v); redraw(); } return 0; }
        if ((wp & 1) && g_page == PG_RADIO && g_rlist && !g_sheet && g_down_x >= RL_L && g_down_y >= music_top() && g_down_y < 404) {
            int dy = y - g_down_y, s;
            if (dy > 20 || dy < -20) { g_dragged = 1; g_press = -1; }
            if (g_dragged) {
                s = g_down_scroll - dy / MROW;
                if (s > g_nst - music_rows()) s = g_nst - music_rows();
                if (s < 0) s = 0;
                if (s != g_rscroll) { g_rscroll = s; redraw(); }
            }
        }
        if ((wp & 1) && g_page == PG_MUSIC && g_mlist && g_down_x >= ML_L && g_down_y >= music_top() && g_down_y < 404) {
            int dy = y - g_down_y, s;
            if (dy > 20 || dy < -20) { g_dragged = 1; g_press = -1; }
            if (g_dragged) {
                s = g_down_scroll - dy / MROW;
                if (s > g_nsong - music_rows()) s = g_nsong - music_rows();
                if (s < 0) s = 0;
                if (s != g_mscroll) { g_mscroll = s; redraw(); }
            }
        }
        if ((wp & 1) && g_page == PG_PHONE && (g_btab == BT_CALLS || g_btab == BT_CONTACTS) && g_down_y >= bt_top() && g_down_y < bar_y()) {
            int dy = y - g_down_y, s, n = bt_count();
            if (dy > 20 || dy < -20) { g_dragged = 1; g_press = -1; }
            if (g_dragged) {
                s = g_down_scroll - dy * (n > 200 ? 3 : 1) / BT_ROW;  /* long contact lists scroll faster */
                if (s > n - bt_rows()) s = n - bt_rows();
                if (s < 0) s = 0;
                if (s != g_bscroll) { g_bscroll = s; redraw(); }
            }
        }
        if ((wp & 1) && g_page == PG_APPS && g_down_y < bar_y()) {
            int dy = y - g_down_y, s;
            if (dy > 20 || dy < -20) { g_dragged = 1; g_press = -1; }
            if (g_dragged) {
                s = g_down_scroll - dy / ROW_H;
                if (s > g_napp - apps_rows()) s = g_napp - apps_rows();
                if (s < 0) s = 0;
                if (s != g_scroll) { g_scroll = s; redraw(); }
            }
        }
        return 0;
    case 0x0202: {                                         /* WM_LBUTTONUP */
        int i = g_press;
        __imp_ReleaseCapture();
        g_press = -1;
        if (g_page == PG_TOUCH) touch_event(x, y, 2);
        if (g_vdrag) { g_vdrag = 0; redraw(); return 0; }
        g_tap_x = x;
        if (i >= 0 && !g_dragged && hit(x, y) == i && y >= HDR_H) action(g_btn[i].id, g_btn[i].arg);
        else redraw();
        return 0;
    }
    case WM_COMEBACK: {                                    /* NAVI pressed again, or the car app re-launched us */
        DWORD now = __imp_GetTickCount();
        if ((int)(g_away_until - now) > 0) return 0;     /* just started a program: let it have the screen */
        if (g_vstate == V_SHOWING) {                     /* NAVI during the video: close it and come back */
            HANDLE w = tvd_window();
            if (w) __imp_ShowWindow(w, 0);
            video_quit(w);
            g_vstate = V_IDLE;
            g_page = PG_VIDEO;
            LOG(LV_INFO, L"Video: closed by NAVI");
        }
        if (g_away_for_car && now - g_hidden_at < 5000)
            say(L"To reach the car screens, press the car's MENU key.");
        g_away_for_car = 0;
        LOG(LV_INFO, L"Shown again (NAVI)");
        show_again();
        return 0;
    }
    case 0x0113:                                           /* WM_TIMER */
        if (wp == 1) {
            /* Right after NAVI the car brings its own (navi host) screen to the front once, while the copy it started
               is still running; hiding then lost Home 2 s after NAVI (unit, Dec 8 2026). For the first 4 s after
               showing, take the front back instead; later a car screen in front (MENU key, call, camera) means the
               user went to the car: hide, so its taps reach it. */
            DWORD now = __imp_GetTickCount();
            int grace = now - g_shown_at < 4000;
            if (car_took_over(g_hwnd, !grace)) {             /* car screen in front: get out of the way of its taps */
                LOG(LV_INFO, L"Car screen came to the front - Home hidden");
                hide(1, 0);
                return 0;
            }
            if (grace && p_GetForegroundWindow && p_IsWindowVisible && p_IsWindowVisible(g_hwnd)) {
                HANDLE fg = p_GetForegroundWindow();
                if (fg && fg != g_hwnd) {
                    static DWORD last_log;
                    if (now - last_log > 4000) { last_log = now; LOG(LV_INFO, L"Car screen came to the front right after NAVI - taking it back"); }
                    if (p_SetWindowPos) p_SetWindowPos(g_hwnd, (HANDLE)-1, 0, 0, 0, 0, 0x43);
                    __imp_SetForegroundWindow(g_hwnd);
                }
            }
        }
        if (wp == 1) {
            DWORD now = __imp_GetTickCount();
            static DWORD last_min = 99;
            SYSTEMTIME st;
            video_tick(now);
            car_src_tick(now);                         /* also while hidden: AUX steps through MODE on the car's screens */
            if (p_IsWindowVisible && p_IsWindowVisible(hwnd)) {   /* car volume: only while Home is on screen */
                car_vol_step(now);
                if (car_vol_read() || g_vwant >= 0) redraw();
                if ((g_page == PG_BT || g_page == PG_PHONE) && now - g_bread_t >= 500) { g_bread_t = now; bt_read(now, 0); redraw(); }
                if ((g_page == PG_RADIO || g_page == PG_CD || g_page == PG_AUX) && now - g_rad_t >= 500) { radio_read(now); redraw(); }
            }
            if (music_tick() && (g_page == PG_MUSIC || g_page == PG_HOME) && p_IsWindowVisible && p_IsWindowVisible(hwnd)) redraw();
            if ((int)(g_away_until - now) > 0 && p_IsWindowVisible && p_IsWindowVisible(g_hwnd)) __imp_ShowWindow(g_hwnd, 0);
            if (g_tm_run && !tm_left()) {                  /* timer done: come to the front, flash, beep */
                g_tm_run = 0; g_tm_alarm = 1; g_tm_left = 0; g_tm_alarm_t = now;
                g_page = PG_CLOCKS; g_ctab = 2;
                LOG(LV_OK, L"Timer: %u min done", g_tm_set / 60);
                show_again();
                __imp_CreateThread(NULL, 0, beep_thread, NULL, 0, NULL);
            }
            if (g_tm_alarm && now - g_tm_alarm_t > 60000) g_tm_alarm = 0;
            __imp_GetLocalTime(&st);
            {
                static WORD last_sec = 99;               /* the big clock shows seconds */
                int sec_tick = g_page == PG_CLOCKS && g_ctab == 0 && st.second != last_sec;
                last_sec = st.second;
                if (g_sw_run || g_tm_run || g_tm_alarm || g_banner[0] || st.minute != last_min || sec_tick) redraw();
            }
            last_min = st.minute;
        } else if (wp == 2) {                               /* startup work after the first paint */
            __imp_KillTimer(hwnd, 2);
            scan_apps();
            redraw();
        }
        return 0;
    case 0x0002:                                           /* WM_DESTROY */
        if (g_vstate != V_IDLE) video_quit(tvd_window());
        music_stop();
        g_hwnd = NULL;
        __imp_PostQuitMessage(0);
        return 0;
    }
    return __imp_DefWindowProcW(hwnd, msg, wp, lp);
}

/* ---------------- startup ---------------- */
__attribute__((section(".text.entry")))
int entry(HANDLE hInst, HANDLE hPrev, WCHAR *cmdline, int show) {
    WNDCLASSW wc;
    MSG m;
    HANDLE inst, other;
    WCHAR p[MAXP];
    int i;
    (void)hPrev; (void)show; (void)cmdline;

    __imp_InitializeCriticalSection(g_cs);
    __imp_InitializeCriticalSection(g_gencs);
    resolve_apis();
    other = __imp_FindWindowW(L"CarHomeWnd", NULL);
    if (other) {                                           /* already running (maybe hidden): ask it to come back */
        if (p_PostMessageW && p_PostMessageW(other, WM_COMEBACK, 0, 0)) {
            /* The car app started us for its NAVI key and watches this process: if it ends at once, the car takes
               the screen back (its UI drawn over Home while Home still gets the taps; Dec 7 2026), and while its
               navi screen is up it starts GOCE.exe again every time the copy ends (Dec 9: a copy that ended when
               Home hid behind CE Probe was restarted every 2-4 s, each start pushing CE Probe away). But a copy that
               stays alive too long hides NAVI: with its process still running the car only shows its black navi
               screen and starts nothing (Dec 9, 11:38). So this copy stays alive while Home or CE Probe is on screen
               (and a newer NAVI copy replaces it), and ends when the user went to the car (both hidden). */
            HANDLE map = p_CreateFileMappingW ? p_CreateFileMappingW((HANDLE)-1, NULL, 4 /* PAGE_READWRITE */, 0, 4, L"GOCE_navi_copy") : NULL;
            volatile DWORD *gen = map && p_MapViewOfFile ? (volatile DWORD *)p_MapViewOfFile(map, 2 /* FILE_MAP_WRITE */, 0, 0, 4) : NULL;
            DWORD mine;
            if (!gen) {                                  /* no shared memory: the old rule (alive while Home shows) */
                int k;
                for (k = 0; k < 8; k++) __imp_Sleep(250);
                while (p_IsWindowVisible && p_IsWindowVisible(other)) __imp_Sleep(500);
                return 0;
            }
            mine = ++*gen;
            {
                int k;
                for (k = 0; k < 8; k++) __imp_Sleep(250);   /* let Home show itself */
            }
            while (*gen == mine && p_IsWindowVisible) {
                HANDLE home = __imp_FindWindowW(L"CarHomeWnd", NULL), probe = __imp_FindWindowW(L"CEProbeWnd", NULL);
                if (!(home && p_IsWindowVisible(home)) && !(probe && p_IsWindowVisible(probe))) break;
                __imp_Sleep(500);
            }
            return 0;
        }
        __imp_ShowWindow(other, 5);
        __imp_SetForegroundWindow(other);
        return 0;
    }
    inst = __imp_GetModuleHandleW(NULL);
    if (!inst) inst = hInst;
    __imp_GetModuleFileNameW(inst, g_exe, MAXP);
    g_root[0] = '\\';                                      /* the volume we run from, e.g. \SDMMC */
    for (i = 1; g_exe[i] && g_exe[i] != '\\' && i < MAXP - 1; i++) g_root[i] = g_exe[i];
    g_root[i] = 0;
    if (!g_exe[i]) wcpy(g_root, L"\\", MAXP);
    path_join(g_dir, g_root, L"Home");
    wcpy(g_outdir, g_dir, MAXP);
    make_dirs(g_dir);
    path_join(p, g_dir, L"log.txt");
    g_logf = fopen_w(p, 1);
    LOG(LV_INFO, L"===== Home %s started from %s", VERSION, g_exe);
    load_settings();

    g_sw = __imp_GetSystemMetrics(0);
    g_sh = __imp_GetSystemMetrics(1);
    if (g_sw < 320) g_sw = 800;
    if (g_sh < 240) g_sh = 480;
    f_small = mkfont(17, 400);
    f_text = mkfont(21, 400);
    f_bold = mkfont(22, 700);
    f_title = mkfont(28, 700);
    f_clock = mkfont(46, 700);
    f_huge = mkfont(118, 700);
    f_song = mkfont(58, 700); f_song2 = mkfont(42, 700); f_artist = mkfont(32, 700);
    f_mtab = mkfont(19, 700); f_mhdr = mkfont(20, 700); f_mclk = mkfont(26, 700); f_mtime = mkfont(17, 700);
    make_brushes();

    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = wndproc;
    wc.hInstance = inst;
    wc.lpszClassName = L"CarHomeWnd";
    __imp_RegisterClassW(&wc);
    g_hwnd = __imp_CreateWindowExW(0x8 /*TOPMOST*/, L"CarHomeWnd", L"Home", 0x90000000u /*POPUP|VISIBLE*/,
                                   0, 0, g_sw, g_sh, NULL, NULL, inst, NULL);
    if (!g_hwnd) { LOGERR(L"CreateWindow"); return 1; }
    g_shown_at = __imp_GetTickCount();
    __imp_ShowWindow(g_hwnd, 5);
    __imp_UpdateWindow(g_hwnd);
    __imp_SetForegroundWindow(g_hwnd);
    __imp_SetTimer(g_hwnd, 1, 100, NULL);
    __imp_SetTimer(g_hwnd, 2, 50, NULL);

    while (__imp_GetMessageW(&m, NULL, 0, 0) > 0) {
        __imp_TranslateMessage(&m);
        __imp_DispatchMessageW(&m);
    }
    if (g_logf != INVALID_HANDLE) __imp_CloseHandle(g_logf);
    return 0;
}
