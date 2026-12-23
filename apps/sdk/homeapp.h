/*
 * homeapp.h - the small kit for our separate apps that Home starts from \SDMMC\Apps\<folder>\ (docs/apps.md).
 *
 * Include after "base.h" (apps/ceprobe/base.h: types, COREDLL imports, dynamic APIs, strings, files, log).
 *   ha_start(cls)        once at start: 0 = the app already runs (it was brought to the front): return from entry()
 *   ha_window(...)       the full-screen WS_EX_TOPMOST window every app needs (the car UI covers anything else)
 *   ha_theme_load()      Home's current colours from \SDMMC\Home\theme.txt (HA.bg, HA.text, ...; Black if missing)
 *   ha_tick()            call from a 100 ms WM_TIMER: hides the app when the car or Home takes the screen
 *   ha_home()            the app's Home button: hide and ask Home to show (WM_HOMESHOW)
 *   ha_show()            show the app again (e.g. when started a second time)
 *   ha_touch(lp, &x, &y) mouse messages: the tap position, corrected with Home's touch calibration (Tools > Calibrate,
 *                        calx= / caly= in \SDMMC\Home\settings.txt; loaded by ha_theme_load)
 * Icons: apps/sdk/icons.h (include it and the app's icons.gen.h after this file): ico(dc, ICO_x, box, cx, cy, fg, bg),
 * the one icon set every app uses (Phosphor, regular weight; tools/icons.txt, make icons). ha_stroke is for lines
 * that are not icons (check boxes).
 * Rules that keep the car usable: nothing interactive above y = 72, the Home button is the leftmost one on the bottom
 * row, the window hides whenever it is not in front (a hidden-but-topmost window under the car's OSD layer would take
 * every tap meant for the car).
 */
#ifndef HOMEAPP_H
#define HOMEAPP_H

#define HA_WM_HOMESHOW 0x8002                           /* to Home's window (class CarHomeWnd): show yourself */
#define HA_WM_APPSHOW  0x8003                           /* to our own window: a second start asks us to show */

typedef struct { DWORD bg, panel, tile, btn, accent, on_accent, text, light, dim, mute, icon, line, track; } HaTheme;
static HaTheme HA = { 0x000000, 0x000000, 0x202020, 0x202020, 0xFFFFFF, 0x000000,
                      0xFFFFFF, 0xC4C4C4, 0x8A8A8A, 0x6E6E6E, 0x808080, 0x464646, 0x1C1C1C };   /* COLORREF (0x00BBGGRR): Home's Black */
static HANDLE ha_hwnd;
static DWORD ha_shown_at;

static int ha_hex(const char *p, DWORD *out) {          /* RRGGBB -> COLORREF */
    DWORD v = 0;
    int i;
    for (i = 0; i < 6; i++) {
        char c = p[i];
        int d = c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
        if (d < 0) return 0;
        v = v * 16 + (DWORD)d;
    }
    *out = ((v >> 16) & 255) | (v & 0xFF00) | ((v & 255) << 16);
    return 1;
}
static void ha_cal_load(void);
static void ha_theme_load(void) {
    static const char *const k[13] = { "bg", "panel", "tile", "btn", "accent", "on_accent", "text", "light", "dim", "mute", "icon", "line", "track" };
    DWORD *f = &HA.bg;
    char buf[1024];
    DWORD got = 0;
    HANDLE h = fopen_r(L"\\SDMMC\\Home\\theme.txt");
    int i, j;
    ha_cal_load();                                      /* the touch calibration comes with the theme */
    if (h == INVALID_HANDLE) return;
    __imp_ReadFile(h, buf, sizeof buf - 1, &got, NULL);
    __imp_CloseHandle(h);
    buf[got] = 0;
    for (const char *p = buf; *p; p++) {
        if (p != buf && p[-1] != '\n') continue;
        for (i = 0; i < 13; i++) {
            for (j = 0; k[i][j] && p[j] == k[i][j]; j++) {}
            if (!k[i][j] && p[j] == '=') { ha_hex(p + j + 1, &f[i]); break; }
        }
    }
}
/* Home's touch calibration: the raw position the panel reports at screen x 60/400/740 and y 40/240/440 (Home's
   theme.c has the same mapping); piecewise linear between them. */
static const short HA_CSX[3] = { 60, 400, 740 }, HA_CSY[3] = { 40, 240, 440 };
static int ha_cal_on, ha_calx[3], ha_caly[3];
static int ha_cal_ints(const char *buf, const char *key, int *out) {
    int n = 0;
    for (const char *p = buf; *p; p++) {
        int i = 0;
        if (p != buf && p[-1] != '\n') continue;
        while (key[i] && p[i] == key[i]) i++;
        if (key[i] || p[i] != '=') continue;
        for (p += i + 1; n < 3; ) {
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
static int ha_cal_ok(const int *raw, const short *scr) {
    for (int i = 0; i < 2; i++) { int d = raw[i + 1] - raw[i], s = scr[i + 1] - scr[i]; if (d * 10 < s * 6 || d * 10 > s * 16) return 0; }
    return 1;
}
static void ha_cal_load(void) {
    char buf[2048];
    DWORD got = 0;
    HANDLE h = fopen_r(L"\\SDMMC\\Home\\settings.txt");
    ha_cal_on = 0;
    if (h == INVALID_HANDLE) return;
    __imp_ReadFile(h, buf, sizeof buf - 1, &got, NULL);
    __imp_CloseHandle(h);
    buf[got] = 0;
    ha_cal_on = ha_cal_ints(buf, "calx", ha_calx) == 3 && ha_cal_ints(buf, "caly", ha_caly) == 3
                && ha_cal_ok(ha_calx, HA_CSX) && ha_cal_ok(ha_caly, HA_CSY);
    {   /* Home's correction was made under one system calibration (calsys=): off while the car's Calibration replaced it */
        int cs[3];
        if (ha_cal_on && ha_cal_ints(buf, "calsys", cs) >= 1 && cs[0] && cs[0] != touch_sys(NULL, 0)) ha_cal_on = 0;
    }
}
static int ha_cal_map(int r, const int *raw, const short *scr, int max) {
    int k = r < raw[1] ? 0 : 1, v = scr[k] + (r - raw[k]) * (scr[k + 1] - scr[k]) / (raw[k + 1] - raw[k]);
    return v < 0 ? 0 : v >= max ? max - 1 : v;
}
static void ha_touch(LPARAM lp, int *x, int *y) {
    *x = (short)(lp & 0xFFFF); *y = (short)((unsigned)lp >> 16);
    if (ha_cal_on) { *x = ha_cal_map(*x, ha_calx, HA_CSX, 800); *y = ha_cal_map(*y, ha_caly, HA_CSY, 480); }
}
static int ha_start(const WCHAR *cls) {                 /* 0: already running, brought to the front: just return */
    HANDLE other;
    resolve_apis();
    other = __imp_FindWindowW(cls, NULL);
    if (!other && p_CreateMutexW && p_SetLastError && (p_SetLastError(0), p_CreateMutexW(NULL, 0, cls)) && __imp_GetLastError() == 183 /* ALREADY_EXISTS */) {
        int i;                                          /* a copy is still starting (Dec 23: Navigation tapped 4 times while
                                                           its map loaded): wait for its window, then ask it to show */
        for (i = 0; i < 40 && !(other = __imp_FindWindowW(cls, NULL)); i++) __imp_Sleep(250);
        if (!other) return 0;
    }
    if (other) {
        if (p_PostMessageW) p_PostMessageW(other, HA_WM_APPSHOW, 0, 0);
        return 0;
    }
    ha_theme_load();
    return 1;
}
static HANDLE ha_window(const WCHAR *cls, const WCHAR *title, WNDPROC proc, HANDLE inst) {
    WNDCLASSW wc;
    int w = __imp_GetSystemMetrics(0), h = __imp_GetSystemMetrics(1);
    if (w < 320) w = 800;
    if (h < 240) h = 480;
    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = proc;
    wc.hInstance = inst;
    wc.lpszClassName = cls;
    __imp_RegisterClassW(&wc);
    ha_hwnd = __imp_CreateWindowExW(0x8 /* WS_EX_TOPMOST */, cls, title, 0x90000000u /* POPUP | VISIBLE */, 0, 0, w, h, NULL, NULL, inst, NULL);
    if (!ha_hwnd) return NULL;
    ha_shown_at = __imp_GetTickCount();
    __imp_ShowWindow(ha_hwnd, 5);
    __imp_UpdateWindow(ha_hwnd);
    __imp_SetForegroundWindow(ha_hwnd);
    return ha_hwnd;
}
static void ha_show(void) {
    if (!ha_hwnd) return;
    ha_theme_load();                                    /* the theme may have changed in Home meanwhile */
    ha_shown_at = __imp_GetTickCount();
    __imp_ShowWindow(ha_hwnd, 5);
    if (p_SetWindowPos) p_SetWindowPos(ha_hwnd, (HANDLE)-1 /* HWND_TOPMOST */, 0, 0, 0, 0, 0x43 /* NOMOVE|NOSIZE|SHOWWINDOW */);
    __imp_SetForegroundWindow(ha_hwnd);
    __imp_InvalidateRect(ha_hwnd, NULL, 0);
}
static void ha_hide(void) { if (ha_hwnd) __imp_ShowWindow(ha_hwnd, 0); }
static void ha_home(void) {                             /* the app's Home button */
    HANDLE home = __imp_FindWindowW(L"CarHomeWnd", NULL);
    ha_hide();
    if (home && p_PostMessageW) p_PostMessageW(home, HA_WM_HOMESHOW, 0, 0);
}
static void ha_tick(void) {                             /* 100 ms timer: step aside when something else came to the front */
    HANDLE fg, home;
    if (!ha_hwnd || !p_IsWindowVisible || !p_IsWindowVisible(ha_hwnd) || !p_GetForegroundWindow) return;
    if (__imp_GetTickCount() - ha_shown_at < 4000) {    /* right after a start the car's navi host comes to the front once: */
        fg = p_GetForegroundWindow();                   /* take the front back instead (as Home does) */
        if (fg && fg != ha_hwnd) __imp_SetForegroundWindow(ha_hwnd);
        return;
    }
    home = __imp_FindWindowW(L"CarHomeWnd", NULL);
    if (home && p_IsWindowVisible(home)) { ha_hide(); return; }   /* NAVI brought Home back */
    if (car_took_over(ha_hwnd, 1)) ha_hide();           /* MENU, a call, the camera: the car's screen came to the front */
}

/* ---- drawing in Home's style: black page, dark grey rounded tiles, Tahoma bold, white / grey text ---- */
#define HA_DT_C 0x8825                                  /* single line, centred both ways, ellipsis */
#define HA_DT_L 0x8824                                  /* single line, left, centred vertically */
static HANDLE ha_font(int px, int bold) {
    LOGFONTW lf;
    memset(&lf, 0, sizeof lf);
    lf.height = -px; lf.weight = bold ? 700 : 400; lf.quality = 5;
    wcpy(lf.face, L"Tahoma", 32);
    return __imp_CreateFontIndirectW(&lf);
}
static void ha_fill(HANDLE dc, int l, int t, int r, int b, DWORD col) {
    RECT rc;
    HANDLE br = __imp_CreateSolidBrush(col);
    rc.left = l; rc.top = t; rc.right = r; rc.bottom = b;
    __imp_FillRect(dc, &rc, br);
    __imp_DeleteObject(br);
}
static void ha_tile(HANDLE dc, int l, int t, int r, int b, DWORD col) {   /* rounded, no border */
    HANDLE br = __imp_CreateSolidBrush(col), pen = __imp_GetStockObject(8 /* NULL_PEN */), ob, op;
    ob = __imp_SelectObject(dc, br);
    op = __imp_SelectObject(dc, pen);
    __imp_RoundRect(dc, l, t, r + 1, b + 1, 16, 16);
    __imp_SelectObject(dc, ob);
    __imp_SelectObject(dc, op);
    __imp_DeleteObject(br);
}
static void ha_text(HANDLE dc, const WCHAR *s, int l, int t, int r, int b, HANDLE font, DWORD col, UINT fmt) {
    RECT rc;
    rc.left = l; rc.top = t; rc.right = r; rc.bottom = b;
    __imp_SelectObject(dc, font);
    __imp_SetBkMode(dc, 1 /* TRANSPARENT */);
    __imp_SetTextColor(dc, col);
    __imp_DrawTextW(dc, s, -1, &rc, fmt);
}

/* ---- Home's patterns (same sizes as Home; see docs/app-project-brief.md "UI style") ---- */
static HANDLE HA_F_HDR, HA_F_CLK, HA_F_LABEL, HA_F_SMALL, HA_F_BIG, HA_F_BIG2, HA_F_SUB;
static void ha_fonts(void) {                            /* once, after ha_start: Home's font set (Tahoma bold) */
    HA_F_HDR = ha_font(20, 1);                          /* top line: title, date */
    HA_F_CLK = ha_font(26, 1);                          /* top line: clock */
    HA_F_LABEL = ha_font(19, 1);                        /* buttons, tabs, tile titles (upper case) */
    HA_F_SMALL = ha_font(17, 1);                        /* info line, tile second line, list notes */
    HA_F_BIG = ha_font(58, 1);                          /* the one big line of a page (song, value) */
    HA_F_BIG2 = ha_font(42, 1);                         /* ... when it does not fit */
    HA_F_SUB = ha_font(32, 1);                          /* the line under it */
}
static void ha_upper(WCHAR *d, const WCHAR *s, int n) { /* labels and titles are upper case (Slovak / Czech letters too) */
    int i;
    for (i = 0; i < n - 1 && s[i]; i++) {
        WCHAR c = s[i];
        if ((c >= 'a' && c <= 'z') || (c >= 0xE0 && c <= 0xFE && c != 0xF7)) c -= 0x20;
        else if ((c >= 0x100 && c <= 0x137 && (c & 1)) || (c >= 0x14A && c <= 0x177 && (c & 1))) c--;
        else if ((c >= 0x139 && c <= 0x148 && !(c & 1)) || (c >= 0x179 && c <= 0x17E && !(c & 1))) c--;
        d[i] = c;
    }
    d[i] = 0;
}
static void ha_top(HANDLE dc, int w, const WCHAR *title, const WCHAR *right) {   /* y 0..72: shows, never takes taps */
    WCHAR t[48];
    SYSTEMTIME st;
    ha_upper(t, title ? title : L"", 48);
    ha_text(dc, t, 22, 6, 320, 50, HA_F_HDR, HA.dim, HA_DT_L);
    __imp_GetLocalTime(&st);
    __imp_wsprintfW(t, L"%d:%02d", st.hour, st.minute);
    ha_text(dc, t, 300, 4, 500, 52, HA_F_CLK, HA.text, HA_DT_C);
    if (right) ha_text(dc, right, 500, 6, w - 22, 50, HA_F_HDR, HA.dim, 0x8826 /* right */);
}
static void ha_button(HANDLE dc, int l, int t, int r, int b, const WCHAR *label, int pressed, int on) {
    WCHAR u[48];                                        /* bottom-row button: dark grey, radius 10, upper-case label */
    ha_tile(dc, l + 2, t + 2, r - 2, b - 2, pressed ? HA.line : HA.btn);
    ha_upper(u, label, 48);
    ha_text(dc, u, l + 4, t, r - 4, b, HA_F_LABEL, pressed || on ? HA.text : HA.light, HA_DT_C);
}
static void ha_stroke(HANDLE dc, const int *p, int n, int closed, int lit) {      /* lines (check boxes); icons: icons.h */
    /* points p[0..2n-1]; 3 px core over a 5 px edge in the colour 40 % of the way to the background;
       grey (HA.icon) at rest, white (HA.text) when pressed or active. Keep icons inside a 30 px tall box. */
    DWORD core = lit ? HA.text : HA.icon, edge, bg = HA.bg;
    int pass, i, m = closed ? n : n - 1;
    edge = (((core & 255) * 6 + (bg & 255) * 4) / 10) | (((((core >> 8) & 255) * 6 + ((bg >> 8) & 255) * 4) / 10) << 8)
         | (((((core >> 16) & 255) * 6 + ((bg >> 16) & 255) * 4) / 10) << 16);
    for (pass = 0; pass < 2; pass++) {
        int w = pass ? 3 : 5, h = w / 2;
        HANDLE br = __imp_CreateSolidBrush(pass ? core : edge);
        for (i = 0; i < m; i++) {
            int x0 = p[2 * i], y0 = p[2 * i + 1], x1 = p[2 * ((i + 1) % n)], y1 = p[2 * ((i + 1) % n) + 1];
            int dx = x1 - x0, dy = y1 - y0, k, s = dx < 0 ? -dx : dx;
            RECT rc;
            if ((dy < 0 ? -dy : dy) > s) s = dy < 0 ? -dy : dy;
            if (!s) s = 1;
            for (k = 0; k <= s; k++) {
                rc.left = x0 + dx * k / s - h; rc.top = y0 + dy * k / s - h; rc.right = rc.left + w; rc.bottom = rc.top + w;
                __imp_FillRect(dc, &rc, br);
            }
        }
        __imp_DeleteObject(br);
    }
}

#endif
