/* Home: stopwatch and timer, painting of the Home, Apps, Clocks and Settings pages. Part of home.c (a single translation unit: it #includes every part in order). */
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
static int cbot(void) { return media_page() || g_page == PG_TOUCH || g_page == PG_CAL ? g_sh : g_sh - VOL_H; }   /* bottom of a page's own content: the volume strip is below (not on the Media pages) */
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
    WCHAR u[40];
    add_btn(l, t, r, b, id, 0);
    rrect(dc, l + 2, t + 2, r - 2, b - 2, pressed ? b_line : b_tile, 12);   /* dark grey, no border */
    {   /* icon (80 px) + 8 + name (30) [+ second line (26)], centred both ways in the tile (owner, Dec 13) */
        int has = sub && sub[0], gh = 80 + 8 + 30 + (has ? 26 : 0), y0 = t + (b - t - gh) / 2;
        /* icon full white, name and second line dimmed (owner, Dec 13) */
        icon(dc, id, (l + r) / 2, y0 + 40, T->text, pressed ? T->line : T->tile);
        m_upper(u, label, 40);
        text(dc, u, l + 2, y0 + 88, r - 2, y0 + 118, f_mtab, pressed ? T->text : T->dim, DT_C);
        if (has) text(dc, sub, l + 2, y0 + 116, r - 2, y0 + 142, f_mtime, pressed ? T->light : T->mute, DT_C);
    }
}
static void m_sheet(HANDLE dc, const WCHAR *const *opt, int n, int check, int id);
static void paint_home(HANDLE dc) {
    WCHAR s1[40], s2[40], s3[40], t[40], d[60];
    /* tiles from y 60, right under the header line (owner, Dec 13); the unit takes no taps above y 72 (HDR_H), so their
       top 12 px only show */
    int g = 12, top = 60, fy = cbot() - 2, h = (fy - 10 - top - g) / 2, i;
    WCHAR s4[48];
    date_text(d);
    m_top(dc, d, 0, VERSION);                          /* the Media pages' top line: date | clock | version */
    (void)t;
    if (!g_scanned) wcpy(s1, L"looking...", 40);
    else if (nav_app() >= 0) wcpy(s1, g_reg[nav_app()].desc[0] ? g_reg[nav_app()].desc : L"our maps", 40);
    else wcpy(s1, L"not on SD card", 40);
    if (g_nreg) __imp_wsprintfW(s2, L"%d app%s", g_nreg, g_nreg == 1 ? L"" : L"s"); else __imp_wsprintfW(s2, L"%d on SD card", g_napp);
    if (g_tm_alarm) wcpy(s3, L"timer done!", 40);
    else if (g_tm_run) { fmt_ms(s1, tm_left() + 999, 0); __imp_wsprintfW(s3, L"timer %s", s1); }
    else if (g_sw_run || g_sw_acc) { fmt_ms(s1, sw_ms(), 0); __imp_wsprintfW(s3, L"stopwatch %s", s1); }
    else wcpy(s3, L"timer, stopwatch", 40);
    if (!g_scanned) wcpy(s1, L"looking...", 40);
    else if (nav_app() >= 0) wcpy(s1, g_reg[nav_app()].desc[0] ? g_reg[nav_app()].desc : L"our maps", 40);
    else wcpy(s1, L"not on SD card", 40);
    if (g_cur >= 0 && g_gb) song_name(s4, g_cur, 48); else wcpy(s4, L"BT, SD, radio", 48);
    {
        int k, w3 = (g_sw - 4 * g) / 3;                 /* Phone, Clock, CE Probe, Car UI: on the Tools page (owner, Dec 13) */
        static const int ids[3] = { A_MEDIA, A_NAV, A_VIDEO };   /* Media first; no second lines (owner, Dec 13) */
        for (k = 0; k < 3; k++) {
            int l = g + k * (w3 + g), r = k == 2 ? g_sw - g : l + w3;
            const WCHAR *lab = k == 0 ? L"Media" : k == 1 ? L"Navigation" : L"Video in";
            const WCHAR *sub = L"";
            tile(dc, l, top, r, top + h, ids[k], lab, sub);
        }
    }
    i = top + h + g;
    {
        int k, clk = g_tm_alarm || g_tm_run || g_sw_run || g_sw_acc;   /* a running timer shows on the Tools tile */
        static const int ids[3] = { A_APPS, A_TOOLS, A_SETTINGS };   /* Windows: on the Tools page (owner, Dec 13) */
        int w3 = (g_sw - 4 * g) / 3;
        for (k = 0; k < 3; k++) {
            int l = g + k * (w3 + g), r = k == 2 ? g_sw - g : l + w3;
            const WCHAR *lab = k == 0 ? L"Apps" : k == 1 ? L"Tools" : L"Settings";
            const WCHAR *sub = k == 1 && clk ? s3 : L"";   /* only a running timer / stopwatch shows (on Tools) */
            tile(dc, l, i, r, fy - 10, ids[k], lab, sub);
        }
    }
    banner(dc, fy - 54);
}
/* Tools page (Menu > Tools): the unit's helpers, 4 x 2 tiles. */
static int guide_tried(void);                          /* guide.c: steps marked Works / Problem, steps to try */
static int guide_steps(void);
static void paint_tools(HANDLE dc) {                    /* 5 x 2 tiles (owner: Test guide and Log added Dec 13) */
    static const int ids[10] = { A_GUIDE, A_BT, A_CLOCKS, A_CAL, A_TOUCH, A_LOG, A_CEPROBE, A_CAR, A_WDESK, A_WFILES };
    static const WCHAR *const LB[10] = { L"Test guide", L"Phone", L"Clock", L"Calibrate", L"Touch test", L"Log", L"CE Probe", L"Car UI", L"Desktop", L"Explorer" };
    int g = 12, top = 60, bot = cbot() - 10, h = (bot - top - g) / 2, w = (g_sw - 6 * g) / 5, k;   /* Home: the strip's */
    WCHAR s3[40], t[20], gs[40];
    int tried = 0;
    if (g_tm_alarm) wcpy(s3, L"timer done!", 40);
    else if (g_tm_run) { fmt_ms(t, tm_left() + 999, 0); __imp_wsprintfW(s3, L"timer %s", t); }
    else if (g_sw_run || g_sw_acc) { fmt_ms(t, sw_ms(), 0); __imp_wsprintfW(s3, L"stopwatch %s", t); }
    else wcpy(s3, L"timers", 40);
    tried = guide_tried();
    if (tried) __imp_wsprintfW(gs, L"%d / %d tried", tried, guide_steps()); else __imp_wsprintfW(gs, L"what to try");
    header(dc, L"Tools");
    for (k = 0; k < 10; k++) {
        int l = g + (k % 5) * (w + g), tp = top + (k / 5) * (h + g), r = k % 5 == 4 ? g_sw - g : l + w;
        const WCHAR *sub = k == 0 ? gs : k == 1 ? L"calls, contacts" : k == 2 ? s3 : k == 3 ? (g_cal ? L"touch: on" : L"touch: off")
                         : k == 4 ? L"tap dots" : k == 5 ? L"Home's log" : k == 6 ? L"the unit" : k == 7 ? L"radio, setup"
                         : k == 8 ? L"Windows CE" : L"the unit's files";
        tile(dc, l, tp, r, tp + h, ids[k], LB[k], sub);
    }
    banner(dc, cbot() - 56);
}
#define ROW_H 64
static int apps_top(void) { return HDR_H + 8; }
static int apps_rows(void) { return (bar_y() - 8 - apps_top()) / ROW_H; }
static int g_apps_all;                                 /* Apps page: every exe on the card instead of our apps */
#define GRID_C 4
#define GRID_N 8                                       /* our apps: 4 x 2 tiles a page */
static int apps_grid(void) { return g_nreg && !g_apps_all; }
static void paint_grid(HANDLE dc) {
    static const WCHAR *const L5[] = { L"Menu", L"Up", L"Down", L"All .exe", L"Rescan" };
    static const int I5[] = { A_HOME, A_UP, A_DOWN, A_APPVIEW, A_RESCAN };
    int g = 12, top = apps_top(), bot = bar_y() - 10, h = (bot - top - g) / 2, w = (g_sw - 2 * g - (GRID_C - 1) * g) / GRID_C, i;
    WCHAR t[40], u[40];
    __imp_wsprintfW(t, L"Apps (%d)", g_nreg);
    header(dc, t);
    for (i = 0; i < GRID_N && g_scroll + i < g_nreg; i++) {
        RegApp *a = &g_reg[g_scroll + i];
        int l = g + (i % GRID_C) * (w + g), tp = top + (i / GRID_C) * (h + g), r = l + w, b = tp + h, cx = (l + r) / 2, s = 72, y0;
        int pressed = g_press >= 0 && g_btn[g_press].id == A_RAPP && g_btn[g_press].arg == g_scroll + i;
        HANDLE bm = reg_icon(a);
        BMPINFO_ bi;
        if (h - 62 < s) s = h - 62;
        {   /* icon + name [+ description], centred both ways in the tile (owner, Dec 13) */
            int gh = s + 6 + 26 + (a->desc[0] ? 24 : 0);
            y0 = tp + (h - gh) / 2;
        }
        add_btn(l, tp, r, b, A_RAPP, g_scroll + i);
        rrect(dc, l + 2, tp + 2, r - 2, b - 2, pressed ? b_line : b_tile, 12);
        if (bm && p_GetObjectW && p_StretchBlt && p_GetObjectW(bm, sizeof bi, &bi) && bi.w > 0 && bi.h != 0) {
            HANDLE mdc = __imp_CreateCompatibleDC(dc), old;
            if (mdc) {
                old = __imp_SelectObject(mdc, bm);
                p_StretchBlt(dc, cx - s / 2, y0, s, s, mdc, 0, 0, bi.w, bi.h < 0 ? -bi.h : bi.h, 0x00CC0020);
                __imp_SelectObject(mdc, old);
                __imp_DeleteDC(mdc);
            }
        } else if (a->bicon) {                         /* one of Home's own icons (CE Probe: the magnifier) */
            ico(dc, a->bicon == 2 ? ICO_MAP : ICO_PROBE, 72, cx, y0 + s / 2, T->text, pressed ? T->line : T->tile);
        } else {                                       /* no icon: a rounded square with the first letter */
            rrect(dc, cx - s / 2, y0, cx + s / 2, y0 + s, pressed ? b_light : b_text, 16);
            t[0] = a->name[0] >= 'a' && a->name[0] <= 'z' ? (WCHAR)(a->name[0] - 32) : a->name[0]; t[1] = 0;
            text(dc, t, cx - s / 2, y0, cx + s / 2, y0 + s, f_title, T->bg, DT_C);
        }
        m_upper(u, a->name, 40);
        text(dc, u, l + 4, y0 + s + 6, r - 4, y0 + s + 32, f_mtab, pressed ? T->text : T->dim, DT_C);
        if (a->desc[0]) text(dc, a->desc, l + 4, y0 + s + 32, r - 4, y0 + s + 56, f_mtime, pressed ? T->light : T->mute, DT_C);
    }
    bar(dc, 5, L5, I5, -1);
}
static void paint_apps(HANDLE dc) {
    static const WCHAR *const L3[] = { L"Menu", L"Up", L"Down", L"Our apps", L"Rescan" };
    static const int I3[] = { A_HOME, A_UP, A_DOWN, A_APPVIEW, A_RESCAN };
    int top = apps_top(), rows = apps_rows(), i;
    WCHAR t[MAXP];
    if (apps_grid()) { paint_grid(dc); return; }
    __imp_wsprintfW(t, L"All programs (%d)", g_napp);
    header(dc, t);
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
    if (g_nreg) bar(dc, 5, L3, I3, -1);
    else {
        static const WCHAR *const L4[] = { L"Menu", L"Up", L"Down", L"Search again" };
        static const int I4[] = { A_HOME, A_UP, A_DOWN, A_RESCAN };
        bar(dc, 4, L4, I4, -1);
    }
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
    button(dc, 12, y, 12 + w, cbot() - 8, L"Back", A_TOOLS, 0, 0);   /* the Clock is on the Tools page */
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
static DWORD g_localw[0xC0 / 4];                   /* bt.c: this unit's BT name / PIN (declared again there) */
static void paint_settings(HANDLE dc) {
    static const WCHAR *const L2[] = { L"Menu", L"Close Home" };
    static const int I2[] = { A_HOME, A_CLOSE };
    WCHAR t[300];
    int i, y = HDR_H + 14;
    __imp_wsprintfW(t, L"Settings   Home %s", VERSION);
    header(dc, t);
    text(dc, L"Background", 24, y, 200, y + 40, f_bold, T->text, DT_ONE);   /* tint swatches: the tile colour on its background */
    for (i = 0; i < NTINT; i++) {
        int l = 206 + i * 62, sel = i == g_tint;
        HANDLE bt, bb;
        DWORD c = TINTS[i].c;
        bt = __imp_CreateSolidBrush(i ? mixc(32, c, 30) : RGBc(40, 40, 40));
        bb = __imp_CreateSolidBrush(i ? mixc(0, c, 12) : 0);
        add_btn(l, y, l + 54, y + 40, A_TINT, i);
        box(dc, l, y, l + 54, y + 40, sel ? b_accent : b_line, 12);
        box(dc, l + 3, y + 3, l + 51, y + 37, bb, 10);
        box(dc, l + 12, y + 9, l + 42, y + 31, bt, 6);
        __imp_DeleteObject(bt); __imp_DeleteObject(bb);
    }
    {   /* check box: tint the text too */
        int l = 652, pr = g_press >= 0 && g_btn[g_press].id == A_TTEXT;
        add_btn(l - 6, y, g_sw - 8, y + 40, A_TTEXT, 0);
        box(dc, l, y + 8, l + 24, y + 32, g_ttext ? b_accent : b_line, 5);
        if (!g_ttext) box(dc, l + 3, y + 11, l + 21, y + 29, b_bg, 3);
        else { int k; for (k = 0; k < 4; k++) { fill(dc, l + 5 + k, y + 19 + k, l + 7 + k, y + 22 + k, b_on); } for (k = 0; k < 9; k++) fill(dc, l + 9 + k, y + 22 - k, l + 11 + k, y + 25 - k, b_on); }
        text(dc, L"Tint text", l + 32, y, g_sw - 8, y + 40, f_mtab, pr ? T->accent : T->text, DT_ONE);
    }
    y += 46;
    text(dc, L"Accent", 24, y, 200, y + 40, f_bold, T->text, DT_ONE);
    for (i = 0; i < NACCENT; i++) {
        int cx = 233 + i * 62, sel = i == g_accent;
        HANDLE ba = __imp_CreateSolidBrush(ACCENTS[i].c);
        add_btn(cx - 29, y, cx + 29, y + 40, A_ACCENT, i);
        if (sel) ring(dc, cx, y + 20, 22, 3, b_text, b_bg);
        disc(dc, cx, y + 20, 15, ba);
        __imp_DeleteObject(ba);
    }
    y += 46;
    text(dc, L"Clock", 24, y, 300, y + 40, f_bold, T->text, DT_ONE);
    button(dc, 300, y, 470, y + 40, L"24 hours", A_CLOCK, 1, g_clock24);
    button(dc, 482, y, 652, y + 40, L"12 hours", A_CLOCK, 0, !g_clock24);
    y += 46;
    text(dc, L"Bottom strip", 24, y, 300, y + 40, f_bold, T->text, DT_ONE);
    button(dc, 300, y, 470, y + 40, L"Player", A_STRIP, 0, !g_strip);
    button(dc, 482, y, 652, y + 40, L"Compact", A_STRIP, 1, g_strip);
    y += 46;
    text(dc, L"Volume sheet", 24, y, 300, y + 40, f_bold, T->text, DT_ONE);   /* the car's, while Home is up */
    button(dc, 220, y, 352, y + 40, L"Normal", A_VSHEET, 0, g_vsheet == 0);
    button(dc, 362, y, 494, y + 40, L"Close", A_VSHEET, 1, g_vsheet == 1);
    button(dc, 504, y, 636, y + 40, L"At once", A_VSHEET, 3, g_vsheet == 3);
    button(dc, 646, y, 780, y + 40, L"Minimize", A_VSHEET, 2, g_vsheet == 2);
    y += 46;
    {   /* info only (nothing to tap): the BT PIN is the car's own (live, bt.c), the Factory Settings one from device.md */
        const WCHAR *pin = (const WCHAR *)((BYTE *)g_localw + 0x88);
        __imp_wsprintfW(t, L"Bluetooth %s     Factory settings 5839", pin[0] ? pin : L"0000");
        text(dc, L"PINs", 24, y, 300, y + 34, f_bold, T->text, DT_ONE);
        text(dc, t, 300, y, g_sw - 24, y + 34, f_text, T->dim, DT_ONE);
    }
    banner(dc, bar_y() - 56);
    bar(dc, 2, L2, I2, -1);
}
/* The Media pages' bottom row: Home, then the sources. BT and SD are Home's own pages, Video is the Video page;
   Radio / CD / USB / AUX open the car's own screens (car_source below). */
#define NSRC 6                                          /* the video input is not a player tab (owner, Dec 13): Menu tile */
static const WCHAR *const SRC_L[NSRC] = { L"Menu", L"BT", L"Radio", L"CD", L"AUX", L"SD" };   /* the owner's design order */
static const int SRC_A[NSRC] = { 0, 1, 3, 4, 6, 2 };   /* A_SRC args: 1 BT, 2 SD, 3 Radio, 4 CD, 5 USB, 6 AUX, 7 Video */
static void src_bar(HANDLE dc, int active) {
    int gap = 8, w = (g_sw - 24 - (NSRC - 1) * gap) / NSRC, y = bar_y(), i;
    for (i = 0; i < NSRC; i++)
        button(dc, 12 + i * (w + gap), y, i == NSRC - 1 ? g_sw - 12 : 12 + i * (w + gap) + w, cbot() - 8, SRC_L[i], i ? A_SRC : A_HOME, SRC_A[i], SRC_A[i] == active);
}
#define MROW 46                                         /* SD page song list: 6 rows from y 124 */
static int music_top(void) { return 124; }
static int music_rows(void) { return (404 - music_top()) / MROW; }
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
