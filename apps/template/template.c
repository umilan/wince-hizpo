/*
 * template.c - the starting point for a separate app that Home starts from \SDMMC\Apps\Template\ (docs/apps.md).
 *
 * A full-screen page in Home's style: the title line on top (no taps there: the unit ignores y < 72), a counter in
 * the middle and the button row along the bottom, Home leftmost. Copy this folder (template.c, imports.h, app.txt),
 * rename things, keep the ha_* calls. Build: python3 tools/build.py apps/template/template.c dist/Template.exe
 */
#include "../ceprobe/base.h"
#include "../sdk/homeapp.h"
#include "../sdk/icons.h"                              /* the icon set: Material Symbols Rounded (tools/icons.txt) */
#include "icons.gen.h"

#define CLS L"TemplateAppWnd"                           /* unique per app: ha_start finds a running copy by it */
static HANDLE f_big;
static int g_count, g_press = -1;                       /* pressed button: 0 Home, 1 Count */
static int g_w = 800, g_h = 480;

static int btn_at(int x, int y) {                       /* bottom row: [Home] [Count] */
    if (y < g_h - 80 || y >= g_h - 12) return -1;
    if (x >= 12 && x < 212) return 0;
    if (x >= 224 && x < 524) return 1;
    return -1;
}
static void paint(HANDLE dc) {
    WCHAR t[40];
    ha_fill(dc, 0, 0, g_w, g_h, HA.bg);
    ha_top(dc, g_w, L"Template", NULL);               /* y 0..72: title | clock; shows, never takes taps */
    __imp_wsprintfW(t, L"%d", g_count);
    ha_text(dc, t, 0, 100, g_w, g_h - 100, f_big, HA.text, HA_DT_C);
    ha_button(dc, 12, g_h - 80, 212, g_h - 12, L"Home", g_press == 0, 0);
    ha_button(dc, 224, g_h - 80, 524, g_h - 12, L"Count", g_press == 1, 0);
    /* an icon from the set (tools/icons.txt, box 48) on the page background: grey, white while pressed */
    ico(dc, ICO_PLUS, 48, 660, g_h - 46, g_press == 1 ? HA.text : HA.icon, HA.bg);
}
static LRESULT wndproc(HANDLE hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    int x, y;
    ha_touch(lp, &x, &y);                               /* Home's touch calibration, if set */
    switch (msg) {
    case 0x000F: {                                      /* WM_PAINT: draw into a bitmap, then one copy (no flicker) */
        PAINTSTRUCT ps;
        HANDLE dc = __imp_BeginPaint(hwnd, &ps), mdc = __imp_CreateCompatibleDC(dc), bm = __imp_CreateCompatibleBitmap(dc, g_w, g_h), old;
        old = __imp_SelectObject(mdc, bm);
        paint(mdc);
        __imp_BitBlt(dc, 0, 0, g_w, g_h, mdc, 0, 0, 0x00CC0020 /* SRCCOPY */);
        __imp_SelectObject(mdc, old);
        __imp_DeleteObject(bm);
        __imp_DeleteDC(mdc);
        __imp_EndPaint(hwnd, &ps);
        return 0;
    }
    case 0x0014: return 1;                              /* WM_ERASEBKGND: paint does it all */
    case 0x0201:                                        /* WM_LBUTTONDOWN */
        g_press = btn_at(x, y);
        __imp_InvalidateRect(hwnd, NULL, 0);
        return 0;
    case 0x0202: {                                      /* WM_LBUTTONUP: act on release, on the same button */
        int b = btn_at(x, y), was = g_press;
        g_press = -1;
        if (b >= 0 && b == was) {
            if (b == 0) ha_home();
            else g_count++;
        }
        __imp_InvalidateRect(hwnd, NULL, 0);
        return 0;
    }
    case 0x0113: ha_tick(); return 0;                   /* WM_TIMER: step aside for the car / Home */
    case HA_WM_APPSHOW: ha_show(); return 0;            /* started again from Home's Apps page */
    case 0x0002: __imp_PostQuitMessage(0); return 0;    /* WM_DESTROY */
    }
    return __imp_DefWindowProcW(hwnd, msg, wp, lp);
}

__attribute__((section(".text.entry")))
int entry(HANDLE hInst, HANDLE hPrev, WCHAR *cmdline, int show) {
    MSG m;
    HANDLE inst;
    (void)hPrev; (void)cmdline; (void)show;
    if (!ha_start(CLS)) return 0;                       /* already running: it shows itself */
    inst = __imp_GetModuleHandleW(NULL);
    if (!inst) inst = hInst;
    g_w = __imp_GetSystemMetrics(0); g_h = __imp_GetSystemMetrics(1);
    if (g_w < 320) g_w = 800;
    if (g_h < 240) g_h = 480;
    ha_fonts();
    f_big = ha_font(118, 1);
    if (!ha_window(CLS, L"Template", wndproc, inst)) return 1;
    __imp_SetTimer(ha_hwnd, 1, 100, NULL);
    while (__imp_GetMessageW(&m, NULL, 0, 0) > 0) {
        __imp_TranslateMessage(&m);
        __imp_DispatchMessageW(&m);
    }
    return 0;
}
