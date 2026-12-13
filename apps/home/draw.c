/* Home: programs on the SD card, pages and buttons, drawing helpers. Part of home.c (a single translation unit: it #includes every part in order). */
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
/* ---------------- our own apps: \SDMMC\Apps\<folder>\ (separate exes, see docs/apps.md) ----------------
   Each folder holds one app: its exe, optional app.txt (UTF-8 key=value: name, desc, exe, icon) and icon.bmp
   (96 x 96, 24-bit BMP, black background). Without app.txt: the folder name and the first exe in it. */
#define MAXREG 40
typedef struct { LONG type, w, h, wb; WORD planes, bpp; void *bits; } BMPINFO_;   /* GetObject on a bitmap */
typedef struct { WCHAR exe[MAXP], icon[MAXP], name[32], desc[40]; HANDLE bmp; int tried, bicon; } RegApp;   /* bicon: Home's own icon (action id) */
static RegApp g_reg[MAXREG];
static int g_nreg;
static void ini_str(const char *buf, const char *key, WCHAR *out, int max) {   /* key=text (UTF-8) -> out; untouched if missing */
    for (const char *p = buf; *p; p++) {
        if (p != buf && p[-1] != '\n') continue;
        int i = 0, n = 0;
        while (key[i] && p[i] == key[i]) i++;
        if (key[i] || p[i] != '=') continue;
        const unsigned char *s = (const unsigned char *)p + i + 1;
        while (*s == ' ') s++;
        while (*s && *s != '\r' && *s != '\n' && n < max - 1) {
            unsigned c = *s++;
            if (c >= 0xE0 && s[0] && s[1]) { c = ((c & 15) << 12) | ((s[0] & 63) << 6) | (s[1] & 63); s += 2; }
            else if (c >= 0xC0 && s[0]) { c = ((c & 31) << 6) | (s[0] & 63); s++; }
            out[n++] = (WCHAR)c;
        }
        while (n && out[n - 1] == ' ') n--;
        out[n] = 0;
        return;
    }
}
static void reg_folder(const WCHAR *dir, const WCHAR *folder) {
    WIN32_FIND_DATAW fd;
    WCHAR p[MAXP], f[48];
    char buf[1024];
    HANDLE h;
    DWORD got = 0;
    RegApp *a;
    if (g_nreg >= MAXREG) return;
    a = &g_reg[g_nreg];
    memset(a, 0, sizeof *a);
    wcpy(a->name, folder, 32);
    buf[0] = 0;
    path_join(p, dir, L"app.txt");
    h = fopen_r(p);
    if (h != INVALID_HANDLE) { __imp_ReadFile(h, buf, sizeof buf - 1, &got, NULL); __imp_CloseHandle(h); buf[got] = 0; }
    ini_str(buf, "name", a->name, 32);
    ini_str(buf, "desc", a->desc, 40);
    f[0] = 0;
    ini_str(buf, "exe", f, 48);
    if (f[0]) path_join(a->exe, dir, f);
    else {                                             /* the first exe in the folder */
        path_join(p, dir, L"*.exe");
        h = __imp_FindFirstFileW(p, &fd);
        if (h != INVALID_HANDLE) { path_join(a->exe, dir, fd.name); __imp_FindClose(h); }
    }
    if (!a->exe[0] || !exists(a->exe)) { LOG(LV_WARN, L"Apps: %s has no exe (or app.txt names a missing one)", dir); return; }
    wcpy(f, L"icon.bmp", 48);
    ini_str(buf, "icon", f, 48);
    path_join(a->icon, dir, f);
    g_nreg++;
}
static void scan_reg(void) {
    WIN32_FIND_DATAW fd;
    WCHAR dir[MAXP], pat[MAXP], p[MAXP];
    HANDLE h;
    int i, j;
    for (i = 0; i < g_nreg; i++) if (g_reg[i].bmp) __imp_DeleteObject(g_reg[i].bmp);
    g_nreg = 0;
    path_join(dir, g_root[1] ? g_root : L"\\", L"Apps");
    path_join(pat, dir, L"*");
    h = __imp_FindFirstFileW(pat, &fd);
    if (h != INVALID_HANDLE) {
        do {
            if (fd.name[0] == '.' || !(fd.attr & 0x10)) continue;
            path_join(p, dir, fd.name);
            reg_folder(p, fd.name);
        } while (__imp_FindNextFileW(h, &fd));
        __imp_FindClose(h);
    }
    if (g_navit >= 0 && g_nreg < MAXREG) {             /* Navit (any folder on the card) is a tile here (owner, Dec 13) */
        RegApp *a = &g_reg[g_nreg++];
        memset(a, 0, sizeof *a);
        wcpy(a->exe, g_apps[g_navit].path, MAXP); wcpy(a->name, L"Navit", 32); wcpy(a->desc, L"maps of Slovakia", 40);
        a->tried = 1; a->bicon = 2;                   /* 2: the map pin */
    }
    for (i = 1; i < g_nreg; i++)
        for (j = i; j > 0 && wicmp(g_reg[j - 1].name, g_reg[j].name) > 0; j--) { RegApp t = g_reg[j]; g_reg[j] = g_reg[j - 1]; g_reg[j - 1] = t; }
    for (i = 0; i < g_nreg; i++) LOG(LV_INFO, L"App: %s (%s)", g_reg[i].name, g_reg[i].exe);
}
static HANDLE reg_icon(RegApp *a) {
    if (!a->tried) { a->tried = 1; if (p_SHLoadDIBitmap && exists(a->icon)) a->bmp = p_SHLoadDIBitmap(a->icon); }
    return a->bmp;
}
static int nav_app(void) {                             /* the Menu's Navigation tile: our app in \Apps\Navigation */
    for (int i = 0; i < g_nreg; i++) if (!g_reg[i].bicon && wieq(g_reg[i].name, L"Navigation")) return i;
    return -1;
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
    scan_reg();                                        /* after g_navit: Navit is one of its tiles */
    g_scanned = 1;
    LOG(LV_INFO, L"Programs found on %s: %d (Navit: %s), songs: %d", g_root, g_napp, g_navit >= 0 ? g_apps[g_navit].path : L"no", g_nsong);
}

/* ---------------- pages, buttons ---------------- */
enum { PG_HOME, PG_APPS, PG_CLOCKS, PG_SETTINGS, PG_VIDEO, PG_MUSIC, PG_BT, PG_PHONE, PG_TOUCH, PG_RADIO, PG_CD, PG_AUX, PG_TOOLS, PG_CAL };   /* PG_BT: the Media page (start page) */
enum { A_NONE, A_CVOL, A_NAV, A_APPS, A_STOPWATCH, A_TIMER, A_CLOCKS, A_CTAB, A_CEPROBE, A_SETTINGS, A_CAR, A_HOME,
       A_SW_GO, A_SW_LAP, A_SW_RESET, A_TM_GO, A_TM_RESET, A_TM_MINUS, A_TM_PLUS, A_TM_PRESET,
       A_THEME, A_CLOCK, A_RESCAN, A_CLOSE, A_UP, A_DOWN, A_APP, A_VIDEO, A_VPORT, A_VSHOW, A_VSNAP, A_VSIZE, A_VBOX,
       A_MUSIC, A_MSRC, A_SONG, A_MPLAY, A_MPREV, A_MNEXT, A_MVOL, A_MSHUF, A_MSEEK, A_MUP, A_MDOWN, A_MCAR,
       A_BT, A_MEDIA, A_SRC, A_MREP, A_CMUTE, A_BSET, A_BTAB, A_BCLIST, A_BPLAY, A_BPREV, A_BNEXT, A_BCONN, A_BPBSYNC, A_BROW,
       A_BKEY, A_BDEL, A_BDIAL, A_BANS, A_BHANG, A_BMIC, A_BAUDIO, A_TOUCH, A_TCLEAR,
       A_RSEEK, A_RTUNE, A_RPRE, A_RBAND, A_RSCAN, A_CDKEY, A_CARSCR, A_MLIST, A_SHEET,
       A_RST, A_RROW, A_RLIST, A_RSHEET, A_WIN, A_WSHEET, A_RAPP, A_APPVIEW,
       A_TOOLS, A_CAL, A_CALSAVE, A_CALOFF, A_WDESK, A_WFILES, A_STRIP, A_TINT, A_ACCENT, A_TTEXT };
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
    case A_WFILES:                                         /* a folder */
        rrect(dc, cx - 38, cy - 30, cx - 4, cy - 14, ic, 6);
        rrect(dc, cx - 38, cy - 22, cx + 38, cy + 30, ic, 8);
        fill(dc, cx - 32, cy - 14, cx + 33, cy - 10, bg);
        break;
    case A_WIN: case A_WDESK:                              /* a window: title bar and four panes */
        rrect(dc, cx - 36, cy - 32, cx + 36, cy + 32, ic, 8);
        fill(dc, cx - 30, cy - 16, cx - 3, cy + 6, bg); fill(dc, cx + 3, cy - 16, cx + 30, cy + 6, bg);
        fill(dc, cx - 30, cy + 10, cx - 3, cy + 26, bg); fill(dc, cx + 3, cy + 10, cx + 30, cy + 26, bg);
        break;
    case A_TOUCH:                                          /* target: ring with a cross */
        ring(dc, cx, cy, 30, 6, ic, bg);
        fill(dc, cx - 3, cy - 40, cx + 3, cy + 41, ic);
        fill(dc, cx - 40, cy - 3, cx + 41, cy + 3, ic);
        disc(dc, cx, cy, 8, ic);
        break;
    case A_CAL:                                            /* four corner brackets around a dot */
        for (i = 0; i < 4; i++) {
            int sx = i & 1 ? 1 : -1, sy = i & 2 ? 1 : -1, x0 = cx + sx * 36, y0 = cy + sy * 32;
            fill(dc, sx < 0 ? x0 : x0 - 20, sy < 0 ? y0 : y0 - 6, sx < 0 ? x0 + 20 : x0, sy < 0 ? y0 + 6 : y0, ic);
            fill(dc, sx < 0 ? x0 : x0 - 6, sy < 0 ? y0 : y0 - 20, sx < 0 ? x0 + 6 : x0, sy < 0 ? y0 + 20 : y0, ic);
        }
        disc(dc, cx, cy, 9, ic);
        break;
    case A_TOOLS:                                          /* wrench: a slanted handle, an open ring at the top right */
        for (i = 0; i < 40; i++) fill(dc, cx - 30 + i, cy + 26 - i, cx - 18 + i, cy + 38 - i, ic);
        ring(dc, cx + 14, cy - 14, 22, 10, ic, bg);
        for (i = 0; i < 16; i++) fill(dc, cx + 14 + i, cy - 38 + i, cx + 26 + i, cy - 26 + i, bg);   /* the opening */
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
