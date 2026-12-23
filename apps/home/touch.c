/* Home: touch screen test, showing and hiding Home. Part of home.c (a single translation unit: it #includes every part in order). */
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
        if (g_tdowns <= 40) LOG(LV_INFO, L"Touch test: tap %d,%d%s", x, y, y < 72 ? L" (top strip)" : L"");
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
    button(dc, 70, by, 70 + bw, g_sh - 8, L"Back", A_TOOLS, 0, 0);
    button(dc, 80 + bw, by, 80 + 2 * bw, g_sh - 8, L"Clear", A_TCLEAR, 0, 0);
    if (g_tsys && g_tsys != g_tsys0 && g_tsys != g_tkept)   /* the car's Calibration ran: keep it (owner's OK, Dec 23) */
        button(dc, 470, by, 730, g_sh - 8, L"Keep calibration", A_TKEEP, 0, 1);
    else if (g_tkept && g_tsys == g_tkept)
        text(dc, L"Kept: check after the next ignition on", 470, by, 740, g_sh - 8, f_small, T->dim, DT_ONE);
}
/* ---------------- touch calibration (Tools > Calibrate touch) ----------------
   Five targets one after another (four corners, then the middle); taps are taken raw (no correction on this page).
   Corners give the outer knots (left = mean of both left corners...), the middle the inner one. Then Cancel | Again | Save. */
static int hit(int x, int y);
static void cal_off(WCHAR *o, const WCHAR *where, int v, const WCHAR *neg, const WCHAR *pos) {   /* "top 40 px low" */
    if (v < 3 && v > -3) __imp_wsprintfW(o, L"%s ok", where);
    else __imp_wsprintfW(o, L"%s %d px %s", where, v < 0 ? -v : v, v < 0 ? neg : pos);
}
static const short CALT_X[5] = { 60, 740, 740, 60, 400 }, CALT_Y[5] = { 40, 40, 440, 440, 240 };
static int g_cstep, g_crx[5], g_cry[5], g_ckx[3], g_cky[3], g_cvalid;
static void cal_start(void) { g_cstep = 0; g_cvalid = 0; g_page = PG_CAL; }
static int cal_down(int x, int y) {                    /* PG_CAL: a raw tap; 1 = taken for a target */
    int dx, dy;
    if (g_cstep >= 5) return 0;
    if (hit(x, y) >= 0) return 0;                       /* Cancel / Turn off */
    dx = x - CALT_X[g_cstep]; dy = y - CALT_Y[g_cstep];
    if (dx * dx + dy * dy > 130 * 130) { say(L"Tap the centre of the target."); return 1; }
    g_crx[g_cstep] = x; g_cry[g_cstep] = y;
    if (++g_cstep == 5) {
        g_ckx[0] = (g_crx[0] + g_crx[3]) / 2; g_ckx[1] = g_crx[4]; g_ckx[2] = (g_crx[1] + g_crx[2]) / 2;
        g_cky[0] = (g_cry[0] + g_cry[1]) / 2; g_cky[1] = g_cry[4]; g_cky[2] = (g_cry[2] + g_cry[3]) / 2;
        g_cvalid = cal_ok(g_ckx, CAL_SX) && cal_ok(g_cky, CAL_SY);
        LOG(LV_INFO, L"Touch calibration: x %d,%d,%d  y %d,%d,%d (%s)", g_ckx[0], g_ckx[1], g_ckx[2], g_cky[0], g_cky[1], g_cky[2],
            g_cvalid ? L"ok" : L"rejected");
    }
    return 1;
}
static void cal_save(void) {
    int i;
    for (i = 0; i < 3; i++) { g_calx[i] = g_ckx[i]; g_caly[i] = g_cky[i]; }
    g_cal = 1;
    g_calsys = g_tsys;
    save_settings();
    g_page = PG_TOOLS;
    say(L"Touch calibration saved.");
}
static void paint_cal(HANDLE dc) {
    WCHAR t[120];
    int i;
    fill(dc, 0, 0, g_sw, g_sh, b_bg);
    if (g_cstep < 5) {
        int cx = CALT_X[g_cstep], cy = CALT_Y[g_cstep];
        for (i = 0; i < g_cstep; i++) disc(dc, CALT_X[i], CALT_Y[i], 6, b_dim);   /* the ones done */
        ring(dc, cx, cy, 26, 5, b_accent, b_bg);
        fill(dc, cx - 40, cy - 2, cx + 41, cy + 3, b_accent);
        fill(dc, cx - 2, cy - 40, cx + 3, cy + 41, b_accent);
        disc(dc, cx, cy, 5, b_text);
        __imp_wsprintfW(t, L"Tap the centre of the target (%d of 5)", g_cstep + 1);
        text(dc, t, 120, 106, g_sw - 120, 144, f_bold, T->text, DT_C);
        text(dc, L"Aim exactly with a fingertip.", 120, 146, g_sw - 120, 176, f_small, T->dim, DT_C);
        banner(dc, 290);
        if (g_cal) {
            button(dc, 210, 380, 390, 460, L"Cancel", A_TOOLS, 0, 0);
            button(dc, 410, 380, 590, 460, L"Turn off", A_CALOFF, 0, 0);
        } else button(dc, 300, 380, 500, 460, L"Cancel", A_TOOLS, 0, 0);
        return;
    }
    header(dc, L"Touch calibration");
    if (g_cvalid) {
        WCHAR p1[40], p2[40], p3[40];
        text(dc, L"Done. Before, your taps were reported:", 40, 96, g_sw - 40, 130, f_bold, T->text, DT_ONE);
        cal_off(p1, L"top", g_cky[0] - CAL_SY[0], L"high", L"low"); cal_off(p2, L"middle", g_cky[1] - CAL_SY[1], L"high", L"low");
        cal_off(p3, L"bottom", g_cky[2] - CAL_SY[2], L"high", L"low");
        __imp_wsprintfW(t, L"%s, %s, %s", p1, p2, p3);
        text(dc, t, 40, 140, g_sw - 40, 172, f_text, T->light, DT_ONE);
        cal_off(p1, L"left", g_ckx[0] - CAL_SX[0], L"to the left", L"to the right"); cal_off(p2, L"middle", g_ckx[1] - CAL_SX[1], L"to the left", L"to the right");
        cal_off(p3, L"right", g_ckx[2] - CAL_SX[2], L"to the left", L"to the right");
        __imp_wsprintfW(t, L"%s, %s, %s", p1, p2, p3);
        text(dc, t, 40, 176, g_sw - 40, 208, f_text, T->light, DT_ONE);
        text(dc, L"Save: Home corrects every tap. Check with Touch test.", 40, 230, g_sw - 40, 262, f_text, T->dim, DT_ONE);
    } else {
        text(dc, L"These taps do not fit together (a target was missed?).", 40, 110, g_sw - 40, 144, f_bold, T->text, DT_ONE);
        text(dc, L"Nothing was changed. Tap Again and aim at each target's centre.", 40, 150, g_sw - 40, 182, f_text, T->dim, DT_ONE);
    }
    button(dc, 40, 330, 260, 420, L"Cancel", A_TOOLS, 0, 0);
    button(dc, 290, 330, 510, 420, L"Again", A_CAL, 0, 0);
    if (g_cvalid) button(dc, 540, 330, 760, 420, L"Save", A_CALSAVE, 0, 1);
}
static void vol_strip(HANDLE dc);
static void paint_bt(HANDLE dc);
static void paint_sd(HANDLE dc);
static void paint_av(HANDLE dc);
static void paint_radio(HANDLE dc);
static void paint_cd(HANDLE dc);
static void paint_aux(HANDLE dc);
static void paint_guide(HANDLE dc);
static void paint_log(HANDLE dc);
static void paint_lab(HANDLE dc);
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
    case PG_CAL: paint_cal(dc); break;
    case PG_TOOLS: paint_tools(dc); break;
    case PG_GUIDE: paint_guide(dc); break;
    case PG_LOG: paint_log(dc); break;
    case PG_LAB: paint_lab(dc); break;
    case PG_MUSIC: paint_sd(dc); break;
    case PG_BT: case PG_PHONE: paint_bt(dc); break;
    default: paint_home(dc); break;
    }
    if (g_page == PG_APPS) banner(dc, bar_y() - 56);
    if (!media_page() && g_page != PG_TOUCH && g_page != PG_CAL && !g_sheet) vol_strip(dc);   /* a sheet covers the page */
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
static DWORD g_ext_hide_t;                              /* Home steps aside once the started program's window is up */
static void show_again(void) {
    g_shown_at = __imp_GetTickCount();
    g_ext_hide_t = 0;                                  /* shown again (NAVI, an app's Home): no pending step aside */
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
/* ---------------- programs that are not ours (Total Commander, XnView, ...) [Dec 17 car run] ----------------
   They open ordinary windows, and the car's full-screen topmost window (MtkGps) stays above them: the screen went
   black (the car's navi screen) and NAVI flipped between the car menu and black. Home now looks for the started
   program's window (up to 10 s), logs it and brings it above the car (topmost + foreground). It must not stay above
   when the car or Home take the screen (under the car's OSD layer it would take the car's taps): then Home makes it
   an ordinary window again. Starting the same program again while its window still exists raises that window. */
static DWORD g_ext_t0;                                  /* when it was started */
static int g_ext_asked;                                 /* one of our apps hidden: asked it to show (once) */
static DWORD g_ext_pid, g_ext_spid, g_ext_until, g_ext_up_t; /* g_ext_spid: its id in the process list; g_ext_up_t: raised */
static HANDLE g_ext_win;
static int g_ext_top;                                   /* 1 while we keep it topmost */
static int g_lab;                                       /* the Window lab (lab.c) runs a trial: it moves the window */
static WCHAR g_ext_exe[MAXP];
static DWORD g_ext_wpid;                                /* the process that owns g_ext_win */
static int ext_alive(void) {                        /* the window still belongs to the program (handles get reused) */
    DWORD pid = 0;
    if (!g_ext_win || !p_GetWindowThreadProcessId) return 0;
    p_GetWindowThreadProcessId(g_ext_win, &pid);
    return pid && pid == g_ext_wpid;
}
#define WIN_MAX 160
static HANDLE g_wl[WIN_MAX];
static int g_wln;
static BOOL win_cb(HANDLE w, LPARAM l) { (void)l; if (g_wln < WIN_MAX) g_wl[g_wln++] = w; return 1; }
static int win_all(void) {                             /* every top-level window into g_wl. Dec 20 car log: the desktop's
                                                          child list (GetWindow(desktop, GW_CHILD)) shows 1 of 21 windows;
                                                          EnumWindows shows them all (Total Commander's "CECMD" too) */
    HANDLE w;
    g_wln = 0;
    if (p_EnumWindows) { p_EnumWindows(win_cb, 0); if (g_wln) return g_wln; }
    if (p_GetWindow && g_hwnd)
        for (w = p_GetWindow(g_hwnd, 0 /* GW_HWNDFIRST */); w && g_wln < WIN_MAX; w = p_GetWindow(w, 2)) g_wl[g_wln++] = w;
    if (!g_wln && p_GetWindow && p_GetDesktopWindow)
        for (w = p_GetWindow(p_GetDesktopWindow(), 5); w && g_wln < WIN_MAX; w = p_GetWindow(w, 2)) g_wl[g_wln++] = w;
    return g_wln;
}
static int is_car_win(HANDLE w) {                      /* the car app's windows: never moved (Dec 20: the v0.51 lab took
                                                          MtkGps for the program's window and set it topmost / not topmost) */
    static DWORD carpid;
    WCHAR c[24];
    DWORD pid = 0;
    HANDLE m;
    if (!w) return 0;
    c[0] = 0;
    if (p_GetClassNameW) p_GetClassNameW(w, c, 24);
    if (wieq(c, L"MtkGps") || wieq(c, L"CarHomeWnd") || (c[0] == 'C' && c[1] == 'a' && c[2] == 'r')) return 1;
    m = __imp_FindWindowW(L"MtkGps", NULL);
    if (m && p_GetWindowThreadProcessId) { carpid = 0; p_GetWindowThreadProcessId(m, &carpid); }
    if (p_GetWindowThreadProcessId) p_GetWindowThreadProcessId(w, &pid);
    return pid && pid == carpid;
}
static void ext_raise(const WCHAR *why) {
    if (!g_ext_win || is_car_win(g_ext_win)) return;
    __imp_ShowWindow(g_ext_win, 5);
    if (p_SetWindowPos) p_SetWindowPos(g_ext_win, (HANDLE)-1 /* HWND_TOPMOST */, 0, 0, 0, 0, 0x43 /* NOMOVE|NOSIZE|SHOWWINDOW */);
    __imp_SetForegroundWindow(g_ext_win);
    g_ext_top = 1;
    g_ext_up_t = __imp_GetTickCount();
    LOG(LV_OK, L"Program window %x %s: above the car (foreground now %x)", (unsigned)g_ext_win, why,
        p_GetForegroundWindow ? (unsigned)p_GetForegroundWindow() : 0u);
}
static void ext_lower(const WCHAR *why) {
    if (!g_ext_top) return;
    g_ext_top = 0;
    if (g_ext_win && !is_car_win(g_ext_win) && p_SetWindowPos) p_SetWindowPos(g_ext_win, (HANDLE)-2 /* HWND_NOTOPMOST */, 0, 0, 0, 0, 0x13 /* NOMOVE|NOSIZE|NOACTIVATE */);
    LOG(LV_INFO, L"Program window %x back under the car (%s)", (unsigned)g_ext_win, why);
}
#define WM_APPSHOW 0x8003                               /* apps/sdk/homeapp.h HA_WM_APPSHOW: one of our apps shows itself */
static HANDLE app_window(DWORD pid) {                   /* one of our apps' windows (class ...AppWnd) of this process, hidden too */
    int n = win_all(), i, k;
    for (i = 0; i < n; i++) {
        DWORD p = 0;
        WCHAR c[40];
        if (p_GetWindowThreadProcessId) p_GetWindowThreadProcessId(g_wl[i], &p);
        if (!p || p != pid || is_car_win(g_wl[i]) || !p_GetClassNameW) continue;
        c[0] = 0;
        p_GetClassNameW(g_wl[i], c, 40);
        k = wlen(c);
        if (k > 6 && wieq(c + k - 6, L"AppWnd")) return g_wl[i];
    }
    return NULL;
}
static int ext_again(const WCHAR *exe) {               /* 1: the program's window is still there and was raised */
    if (!ext_alive() || !wieq(exe, g_ext_exe)) return 0;
    LOG(LV_OK, L"Started again: %s", exe);
    ext_raise(L"(already running)");
    hide(0, 8000);
    return 1;
}
static DWORD ext_snap_pid(const WCHAR *exe) {         /* the program's id in the process list (by file name) */
    DWORD pew[150];
    BYTE *pe = (BYTE *)pew;
    HANDLE s;
    DWORD pid = 0;
    const WCHAR *b = exe, *q;
    for (q = exe; *q; q++) if (*q == '\\') b = q + 1;
    if (!p_CreateToolhelp32Snapshot || !p_Process32First || !p_Process32Next) return 0;
    s = p_CreateToolhelp32Snapshot(0x40000002u /* SNAPPROCESS | SNAPNOHEAPS */, 0);
    if (s == INVALID_HANDLE || !s) return 0;
    memset(pe, 0, sizeof pew);
    pew[0] = 564;
    if (p_Process32First(s, pe)) {
        do {
            if (wieq((WCHAR *)(pe + 36), b)) pid = pew[2];  /* the newest copy is listed last */
            pew[0] = 564;
        } while (p_Process32Next(s, pe));
    }
    if (p_CloseToolhelp32Snapshot) p_CloseToolhelp32Snapshot(s); else __imp_CloseHandle(s);
    return pid;
}
static void ext_started(DWORD pid, const WCHAR *exe) {
    if (g_ext_top) ext_lower(L"another program");
    g_ext_pid = pid; g_ext_spid = 0; g_ext_win = NULL; g_ext_until = __imp_GetTickCount() + 20000;
    g_ext_t0 = __imp_GetTickCount(); g_ext_asked = 0;
    wcpy(g_ext_exe, exe, MAXP);
}
static HANDLE ext_find(int log) {                      /* the program's largest visible top-level window; log 2: all */
    HANDLE w, best = NULL;
    int area = -1, n = win_all(), i;
    if (!p_GetWindowThreadProcessId) {
        if (log) LOG(LV_WARN, L"Program windows: window functions missing");
        return NULL;
    }
    for (i = 0; i < n; i++) {                           /* only the started process (Dec 20: its id is right) */
        DWORD pid = 0;
        RECT r;
        int a;
        w = g_wl[i];
        p_GetWindowThreadProcessId(w, &pid);
        if (!pid) continue;
        if (log < 2 && pid != g_ext_pid && pid != g_ext_spid) continue;
        memset(&r, 0, sizeof r);
        if (p_GetWindowRect) p_GetWindowRect(w, &r);
        if (log && i < 60) {
            WCHAR c[48], t[48];
            c[0] = t[0] = 0;
            if (p_GetClassNameW) p_GetClassNameW(w, c, 48);
            if (p_GetWindowTextW) p_GetWindowTextW(w, t, 48);
            LOG(LV_INFO, L"Program window %x (pid %x): class \"%s\", title \"%s\", %d,%d-%d,%d, %s", (unsigned)w, (unsigned)pid, c, t,
                r.left, r.top, r.right, r.bottom, p_IsWindowVisible && p_IsWindowVisible(w) ? L"visible" : L"hidden");
        }
        if (!p_IsWindowVisible || !p_IsWindowVisible(w)) continue;
        if (pid != g_ext_pid && pid != g_ext_spid) continue;
        if (is_car_win(w)) continue;
        a = (r.right - r.left) * (r.bottom - r.top);
        if (a > area) { area = a; best = w; g_ext_wpid = pid; }
    }
    if (log) LOG(LV_INFO, L"Program windows: %d top-level windows (%s)", n, p_EnumWindows ? L"EnumWindows" : L"GetWindow");
    return best;
}
static int car_in_front(void) {                        /* the car's window (MtkGps) is the foreground one */
    WCHAR c[16];
    HANDLE fg = p_GetForegroundWindow ? p_GetForegroundWindow() : NULL;
    c[0] = 0;
    return fg && p_GetClassNameW && p_GetClassNameW(fg, c, 16) && wieq(c, L"MtkGps");
}
static void ext_hide_now(const WCHAR *why) {          /* the delayed hide of a program start */
    if (!g_ext_hide_t) return;
    LOG(LV_INFO, L"Home steps aside after %u ms (%s)", (unsigned)(__imp_GetTickCount() - g_ext_hide_t), why);
    g_ext_hide_t = 0;
    hide(0, 8000);                                     /* the car app may re-launch us right away: stay away for 8 s */
}
static void ext_tick(DWORD now) {                      /* 100 ms, also while Home is hidden */
    if (g_ext_hide_t && now - g_ext_hide_t > 6000) ext_hide_now(L"no window after 6 s");
    if (!g_ext_pid || g_lab) return;
    if (!g_ext_win) {
        if (!g_ext_spid) {                              /* Dec 18 car run: windows never matched the CreateProcess id */
            g_ext_spid = ext_snap_pid(g_ext_exe);
            if (g_ext_spid) LOG(LV_INFO, L"Program %x: id %x in the process list%s", (unsigned)g_ext_pid,
                                (unsigned)g_ext_spid, g_ext_spid == g_ext_pid ? L" (the same)" : L" (differs)");
        }
        if ((int)(now - g_ext_until) > 0) {
            ext_find(2);
            LOG(LV_WARN, L"Program %x / %x: no visible window within 20 s (ended, or it shows none)",
                (unsigned)g_ext_pid, (unsigned)g_ext_spid);
            g_ext_pid = 0;
            return;
        }
        if (!g_ext_asked && now - g_ext_t0 > 1500) {    /* one of our apps hid itself (the car took the screen while it started) */
            HANDLE w = app_window(g_ext_spid ? g_ext_spid : g_ext_pid);
            if (!w && g_ext_spid != g_ext_pid) w = app_window(g_ext_pid);
            if (w && p_IsWindowVisible && !p_IsWindowVisible(w) && p_PostMessageW) {
                g_ext_asked = 1;
                p_PostMessageW(w, WM_APPSHOW, 0, 0);
                LOG(LV_OK, L"Program window %x is hidden (one of our apps): asked it to show", (unsigned)w);
            }
        }
        if ((g_ext_win = ext_find(0)) != NULL) {
            HANDLE keep = g_ext_win;
            DWORD kp = g_ext_wpid;
            ext_find(1);
            g_ext_win = keep; g_ext_wpid = kp;
            if (kp != g_ext_pid) LOG(LV_INFO, L"Program %x: its window %x belongs to process %x (the process-list id)",
                                     (unsigned)g_ext_pid, (unsigned)keep, (unsigned)kp);
            if (p_GetWindowLongW && (p_GetWindowLongW(g_ext_win, -20 /* GWL_EXSTYLE */) & 8 /* WS_EX_TOPMOST */)) {
                LOG(LV_INFO, L"Program window %x is topmost already (one of ours): it manages itself", (unsigned)g_ext_win);
                g_ext_win = NULL; g_ext_pid = 0;
                ext_hide_now(L"its window is up");
                return;
            }
            ext_hide_now(L"its window is up");             /* first: ext_tick lowers the program while Home is up */
            ext_raise(L"found");
        }
        return;
    }
    if (!g_ext_top) return;
    if (!ext_alive()) { g_ext_top = 0; g_ext_win = NULL; g_ext_pid = 0; LOG(LV_INFO, L"Program window closed"); return; }
    if (p_IsWindowVisible && p_IsWindowVisible(g_hwnd)) ext_lower(L"Home is up");
    else if (car_in_front()) {
        if (now - g_ext_up_t < 4000) {                  /* right after a start the car's window comes to the front once */
            static DWORD last;
            if (now - last > 1000) { last = now; LOG(LV_INFO, L"Car screen came to the front right after the start - taking it back"); }
            if (p_SetWindowPos) p_SetWindowPos(g_ext_win, (HANDLE)-1, 0, 0, 0, 0, 0x43);
            __imp_SetForegroundWindow(g_ext_win);
        } else ext_lower(L"the car's screen came to the front");
    }
}
static void ext_hide_later(void) {                     /* Dec 21 car run: Home hid at once, and in the second before the
                                                          program's window existed the car took the screen back (its main
                                                          menu; the program showed only after NAVI). Home now stays up,
                                                          not fighting for the front, until ext_tick sees the window. */
    g_ext_hide_t = __imp_GetTickCount();
    if (!g_ext_hide_t) g_ext_hide_t = 1;
    g_shown_at = g_ext_hide_t - 10000;                 /* no "taking the front back" from the program */
}
static void launch(int i) {
    PROCESS_INFORMATION pi;
    if (i < 0 || i >= g_napp) return;
    if (ext_again(g_apps[i].path)) return;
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
    ext_started(pi.pid, g_apps[i].path);
    ext_hide_later();
}
static void launch_reg(int i) {                        /* one of our apps (\SDMMC\Apps): Home steps aside; the app's
                                                          Home button posts WM_HOMESHOW to bring Home back (docs/apps.md) */
    PROCESS_INFORMATION pi;
    WCHAR t[120];
    if (i < 0 || i >= g_nreg) return;
    if (ext_again(g_reg[i].exe)) return;
    {   /* already running (maybe hidden: the car took the screen while it started, Dec 23): ask it to show, no second copy */
        DWORD pid = ext_snap_pid(g_reg[i].exe);
        HANDLE w = pid ? app_window(pid) : NULL;
        if (w && p_PostMessageW) {
            p_PostMessageW(w, WM_APPSHOW, 0, 0);
            LOG(LV_OK, L"App %s is running already: asked its window %x to show", g_reg[i].name, (unsigned)w);
            hide(0, 8000);
            return;
        }
    }
    memset(&pi, 0, sizeof pi);
    if (!__imp_CreateProcessW(g_reg[i].exe, NULL, NULL, NULL, 0, 0, NULL, NULL, NULL, &pi)) {
        __imp_wsprintfW(t, L"Could not start %s (error %u)", g_reg[i].name, __imp_GetLastError());
        say(t);
        return;
    }
    if (pi.hThread) __imp_CloseHandle(pi.hThread);
    if (pi.hProcess) __imp_CloseHandle(pi.hProcess);
    LOG(LV_OK, L"Started app %s: %s", g_reg[i].name, g_reg[i].exe);
    ext_started(pi.pid, g_reg[i].exe);
    ext_hide_later();
    __imp_wsprintfW(t, L"Starting %s...", g_reg[i].name);
    wcpy(g_banner, t, 200); g_banner_until = __imp_GetTickCount() + 6000;
    redraw();
}
