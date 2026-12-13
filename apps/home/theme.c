/* Home: themes and settings.txt. Part of home.c (a single translation unit: it #includes every part in order). */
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
/* Touch calibration (Tools > Calibrate touch). The panel's own mapping is off (owner's touch test, Dec 13: y squeezed,
   a tap at the physical top edge comes in at y ~68, taps land up to 40 px low at the top and 13 px high at the bottom).
   Five taps give three knots per axis (the raw position the panel reports at screen x 60/400/740, y 40/240/440);
   Home maps every tap through them, piecewise linear. Kept in settings.txt as calx= / caly=. */
static const short CAL_SX[3] = { 60, 400, 740 }, CAL_SY[3] = { 40, 240, 440 };
static int g_cal, g_calx[3], g_caly[3];
static int g_strip;                                    /* bottom strip style: 0 player, 1 compact */
static int cal_ok(const int *raw, const short *scr) {  /* increasing, each step 0.6..1.6 of the screen step */
    for (int i = 0; i < 2; i++) {
        int d = raw[i + 1] - raw[i], s = scr[i + 1] - scr[i];
        if (d * 10 < s * 6 || d * 10 > s * 16) return 0;
    }
    return 1;
}
static int cal_map(int r, const int *raw, const short *scr, int max) {
    int k = r < raw[1] ? 0 : 1, v = scr[k] + (r - raw[k]) * (scr[k + 1] - scr[k]) / (raw[k + 1] - raw[k]);
    return v < 0 ? 0 : v >= max ? max - 1 : v;
}
static int ini_ints(const char *buf, const char *key, int *out, int max) {   /* key=1,2,3 (may be negative) */
    int n = 0;
    for (const char *p = buf; *p; p++) {
        if (p != buf && p[-1] != '\n') continue;
        int i = 0;
        while (key[i] && p[i] == key[i]) i++;
        if (key[i] || p[i] != '=') continue;
        for (p += i + 1; n < max; ) {
            int v = 0, neg = *p == '-', any = 0;
            if (neg) p++;
            while (*p >= '0' && *p <= '9') { v = v * 10 + (*p++ - '0'); any = 1; }
            if (!any) break;
            out[n++] = neg ? -v : v;
            if (*p == ',') p++; else break;
        }
        return n;
    }
    return 0;
}
static void load_settings(void) {
    WCHAR p[MAXP];
    char buf[2048];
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
    g_strip = ini_int(buf, "strip", 0) == 1;
    g_cal = ini_ints(buf, "calx", g_calx, 3) == 3 && ini_ints(buf, "caly", g_caly, 3) == 3
            && cal_ok(g_calx, CAL_SX) && cal_ok(g_caly, CAL_SY);
}
static void save_settings(void) {
    WCHAR p[MAXP], t[80];
    HANDLE h;
    path_join(p, g_dir, L"settings.txt");
    h = fopen_w(p, 0);
    if (h == INVALID_HANDLE) { LOGERR(L"Saving settings"); return; }
    __imp_wsprintfW(t, L"theme=%d\r\nclock24=%d\r\nvideo_in=%d\r\nvolume=%d\r\nshuffle=%d\r\nrepeat=%d\r\n", g_theme, g_clock24, g_vport, g_mvol, g_shuffle, g_repeat);
    fput(h, t);
    __imp_wsprintfW(t, L"traffic=%d\r\nstrip=%d\r\n", g_ta, g_strip);
    fput(h, t);
    if (g_cal) {
        __imp_wsprintfW(t, L"calx=%d,%d,%d\r\ncaly=%d,%d,%d\r\n", g_calx[0], g_calx[1], g_calx[2], g_caly[0], g_caly[1], g_caly[2]);
        fput(h, t);
    }
    if (g_nst >= 0) {                                   /* the station list, when it is not the default one */
        int i;
        fput(h, L"stations=");
        for (i = 0; i < g_nst; i++) { __imp_wsprintfW(t, i ? L",%u" : L"%u", (unsigned)g_stf[i]); fput(h, t); }
        fput(h, L"\r\n");
    }
    __imp_CloseHandle(h);
}
/* \SDMMC\Home\theme.txt: the current theme's colours as RRGGBB hex, for our separate apps (docs/apps.md).
   Written at start and on every theme change. */
static void write_theme(void) {
    static const char *const k[13] = { "bg", "panel", "tile", "btn", "accent", "on_accent", "text", "light", "dim", "mute", "icon", "line", "track" };
    DWORD c[13];
    WCHAR p[MAXP], t[40];
    HANDLE h;
    int i, j;
    c[0] = T->bg; c[1] = T->panel; c[2] = T->tile; c[3] = T->btn; c[4] = T->accent; c[5] = T->on_accent; c[6] = T->text;
    c[7] = T->light; c[8] = T->dim; c[9] = T->mute; c[10] = T->icon; c[11] = T->line; c[12] = T->track;
    path_join(p, g_dir, L"theme.txt");
    h = fopen_w(p, 0);
    if (h == INVALID_HANDLE) return;
    fput(h, L"name="); fput(h, T->name); fput(h, L"\r\n");
    for (i = 0; i < 13; i++) {
        for (j = 0; k[i][j] && j < 20; j++) t[j] = (WCHAR)k[i][j];
        __imp_wsprintfW(t + j, L"=%02X%02X%02X\r\n", c[i] & 255, (c[i] >> 8) & 255, (c[i] >> 16) & 255);
        fput(h, t);
    }
    __imp_CloseHandle(h);
}
