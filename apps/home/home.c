/*
 * Home - our own start screen for the RAV4 head unit (Windows CE 6.0, MTK, 800x480).
 * Shipped as \SDMMC\GOCE.exe, so the car's NAVI button opens it. Tiles: Navigation (Navit),
 * Apps (every program on the SD card), Stopwatch, Timer, CE Probe, Settings (themes), Car UI.
 *
 * Built like CE Probe: freestanding C, clang armv4t + ld.lld + tools/build.py; it shares
 * apps/ceprobe/base.h (runtime, strings, files, log) and the same static imports.
 */
#include "../ceprobe/base.h"

#define VERSION L"v0.62"
#define RGBc(r, g, b) ((DWORD)((r) | ((g) << 8) | ((b) << 16)))
#define DT_ONE 0x8824      /* SINGLELINE | VCENTER | NOPREFIX | END_ELLIPSIS */
#define DT_C   0x8825      /* ... centred */
#define DT_R   0x8826      /* ... right */
#define HDR_H 72           /* the unit ignores touches above y = 70: header shows, never takes taps */
#define BAR_H 72
#define VOL_H 64          /* the car-volume strip, always along the bottom of every page */
#define WM_COMEBACK 0x8001 /* WM_APP + 1: a second GOCE.exe (NAVI pressed again) asks us to show */
#define WM_HOMESHOW 0x8002 /* WM_APP + 2: one of our apps (its Home button) asks us to show, at once (docs/apps.md) */

static HANDLE g_hwnd;
static WCHAR g_exe[MAXP], g_root[MAXP], g_dir[MAXP];   /* our exe, its volume (\SDMMC), \SDMMC\Home */
static int g_sw = 800, g_sh = 480;


/* The parts, in this order (each uses what the earlier ones define): */
#include "../sdk/icons.h"                              /* the icon set (Phosphor, regular) */
#include "icons.gen.h"
#include "theme.c"
#include "draw.c"
#include "music.c"
#include "pages.c"
#include "touch.c"
#include "video.c"
#include "car.c"
#include "bt.c"
#include "media.c"
#include "radio.c"
#include "sources.c"
#include "wince.c"
#include "lab.c"
#include "guide.c"
#include "guard.c"
#include "actions.c"

/* ---------------- startup ---------------- */
static int second_copy(HANDLE other) {              /* Home already runs (maybe hidden): ask it to come back */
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

__attribute__((section(".text.entry")))
int entry(HANDLE hInst, HANDLE hPrev, WCHAR *cmdline, int show) {
    WNDCLASSW wc;
    MSG m;
    HANDLE inst, other;
    int i;
    (void)hPrev; (void)show; (void)cmdline;

    __imp_InitializeCriticalSection(g_cs);
    __imp_InitializeCriticalSection(g_gencs);
    resolve_apis();
    other = __imp_FindWindowW(L"CarHomeWnd", NULL);
    if (other) return second_copy(other);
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
    open_log();
    LOG(LV_INFO, L"===== Home %s started from %s", VERSION, g_exe);
    if (start_guard()) {                               /* GOCE_prev.exe runs in our place: be its NAVI copy */
        for (i = 0; i < 40 && !(other = __imp_FindWindowW(L"CarHomeWnd", NULL)); i++) __imp_Sleep(250);
        if (g_logf != INVALID_HANDLE) __imp_CloseHandle(g_logf);
        return other ? second_copy(other) : 0;
    }
    load_settings();
    {   /* the system touch calibration (the car's Setup > Calibration): logged, and tied to Home's own (v0.60) */
        WCHAR ts[160];
        g_tsys0 = g_tsys = touch_sys(ts, 160);
        LOG(LV_INFO, L"Touch: system calibration %s (%d)", ts[0] ? ts : L"not readable", g_tsys);
        if (g_cal && !g_calsys && g_tsys) { g_calsys = g_tsys; save_settings(); }   /* made before v0.60: under this one */
    }
    build_theme();                                     /* before write_theme: it writes T->name (NULL until built: v0.38..v0.44 died here on the unit) */
    write_theme();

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
    LOG(LV_INFO, L"Window up, first page drawn");         /* a start that dies before this line died in setup or the first paint */
    __imp_SetTimer(g_hwnd, 1, 100, NULL);
    __imp_SetTimer(g_hwnd, 2, 50, NULL);
    __imp_SetTimer(g_hwnd, 3, 30, NULL);                /* the car's volume sheet: seen within 30 ms (v0.56) */

    while (__imp_GetMessageW(&m, NULL, 0, 0) > 0) {
        __imp_TranslateMessage(&m);
        __imp_DispatchMessageW(&m);
    }
#ifndef __wasm__                                       /* the browser preview returns here at once and runs the window itself */
    if (!g_start_ok) starts_write(0);                  /* ended normally: not a failed start */
    LOG(LV_INFO, L"Home ended normally");
#endif
    if (g_logf != INVALID_HANDLE) __imp_CloseHandle(g_logf);
    return 0;
}
