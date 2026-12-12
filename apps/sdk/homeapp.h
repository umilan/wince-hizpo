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
static void ha_theme_load(void) {
    static const char *const k[13] = { "bg", "panel", "tile", "btn", "accent", "on_accent", "text", "light", "dim", "mute", "icon", "line", "track" };
    DWORD *f = &HA.bg;
    char buf[1024];
    DWORD got = 0;
    HANDLE h = fopen_r(L"\\SDMMC\\Home\\theme.txt");
    int i, j;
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
static int ha_start(const WCHAR *cls) {                 /* 0: already running, brought to the front: just return */
    HANDLE other;
    resolve_apis();
    other = __imp_FindWindowW(cls, NULL);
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

#endif
