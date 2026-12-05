/* ui.c - touch UI (custom drawn, 800x480 first), input, monitor, startup */

#define RGBc(r, g, b) ((DWORD)((r) | ((g) << 8) | ((b) << 16)))
#define C_BG      RGBc(18, 20, 26)
#define C_PANEL   RGBc(28, 31, 40)
#define C_LINE    RGBc(44, 48, 60)
#define C_TILE    RGBc(38, 43, 56)
#define C_BUTTON  RGBc(54, 61, 78)
#define C_PRESS   RGBc(255, 140, 0)
#define C_SELBG   RGBc(60, 72, 100)
#define C_TEXT    RGBc(235, 238, 245)
#define C_DIMT    RGBc(140, 146, 160)
#define C_ACCENT  RGBc(255, 150, 30)
#define C_WHITE   RGBc(255, 255, 255)   /* section headings, the clock, values in label-value rows */
#define C_HALF    RGBc(136, 137, 140)   /* 50% white over C_BG: labels in label-value rows */
#define C_ZEBRA   RGBc(27, 30, 38)      /* every second label-value row, a bit lighter than C_BG */
#define C_OKT     RGBc(110, 215, 130)
#define C_WARNT   RGBc(255, 190, 70)
#define C_ERRT    RGBc(255, 100, 100)
#define C_DIRC    RGBc(240, 190, 60)
#define C_FILEC   RGBc(120, 130, 150)
#define C_IMGC    RGBc(80, 170, 255)

#define NAV_W 150
#define HDR_H 72   /* the unit ignores touches above y = 70 (touch test, Dec 2026) */
#define BAR_H 66
#define LH 44
#define DT_ONE 0x8824      /* SINGLELINE | VCENTER | NOPREFIX | END_ELLIPSIS */

enum { P_GUIDE, P_INFO, P_IO, P_TESTS, P_FILES, P_IMAGES, P_RE, P_LOG, P_EXIT, P_COUNT };
static const WCHAR *const nav_label[P_COUNT] = { L"Guide", L"Info", L"I/O", L"Tests", L"Files", L"Images", L"RE tools", L"Log", L"Exit" };
enum { M_LIST, M_PREVIEW, M_TOUCH, M_KEYS };
enum { B_NONE, B_SUP, B_SDN, B_REFRESH, B_SAVE, B_UP, B_COPY, B_PASTE, B_TOSD, B_BACK, B_REPLACE, B_RUN,
       B_HEX, B_SCAN, B_EXPORT, B_EXPAPP, B_CLEAR, B_MON, B_PAGE, B_VIEW, B_STOP, B_GPREV, B_GRUN, B_GNEXT };
enum { R_WIN = 100, R_SNAP, R_SERIES, R_PROC, R_REG, R_CFG, R_PACK, R_RES, R_BT };

static int g_sw = 800, g_sh = 480, g_page = P_GUIDE, g_mode = M_LIST;
static HANDLE f_nav, f_title, f_text, f_bold, f_small, f_big;
static HANDLE b_text, b_half, b_zebra, b_bg, b_panel, b_line, b_tile, b_button, b_press, b_sel, b_dir, b_file, b_img, b_accent;
static HANDLE g_backdc, g_backbmp;
static int g_down_x, g_down_y, g_down_scroll, g_dragging, g_pressed_bar = -1, g_pressing;
static WCHAR g_overlay[3000];
static int g_monitor = 1, g_confirm;
static WCHAR g_cwd[MAXP] = L"\\";
static WCHAR g_prev_path[MAXP];
static int g_prev_from, g_prev_hex, g_prev_img;
static HANDLE g_prev_bmp;
static int g_prev_iw, g_prev_ih;
static DWORD g_re_sel;
static WCHAR g_re_selname[64];
static int g_re_view;
#define WM_COMEBACK 0x8001                             /* WM_APP + 1: sent by a second GOCE.exe */
static int g_snap_relaunch, g_snap_reshown;
static int g_snap_left, g_pack_pending;              /* pack: run the RE pack job after the screenshots */
static DWORD g_last_minute = 99;

typedef struct { int id; const WCHAR *label; int on; } Bar;
static Bar g_bar[10];
static int g_grid;                                     /* Images page: 0 = list, 1 = grid of thumbnails */
static WCHAR g_pageinfo[16];                           /* "n/#" between the arrows */
static int g_nbar;

/* touch & key test state */
static short g_tx[96], g_ty[96];
static int g_tn, g_tminy = 9999, g_touch_ok, g_keys_ok;   /* touch / keys test results (Guide) */
static WCHAR g_keys[12][80];
static int g_nkeys;

/* ---------------- helpers ---------------- */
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
    __imp_RoundRect(dc, l, t, r, b, rad, rad);
}
static int list_top(void) { return HDR_H + (g_mode == M_PREVIEW && g_prev_img ? 44 : 0); }
static int list_h(void) { return g_sh - BAR_H - list_top(); }
/* Images grid: 3 square tiles per row under a heading row */
#define GCOLS 3
#define GGAP 10
static int grid_on(void) { return g_page == P_IMAGES && g_mode == M_LIST && g_grid && g_nimg > 0; }
static int grid_tw(void) { return (g_sw - NAV_W - GGAP * (GCOLS + 1)) / GCOLS; }
static int content_h(void) {
    if (grid_on()) return LH + ((g_nimg + GCOLS - 1) / GCOLS) * (grid_tw() + GGAP) + GGAP;
    return g_nl * LH;
}
static int max_scroll(void) { int m = content_h() - list_h(); return m > 0 ? m : 0; }
static void clamp_scroll(void) { if (g_scroll > max_scroll()) g_scroll = max_scroll(); if (g_scroll < 0) g_scroll = 0; }
static void redraw(void) { if (g_hwnd) __imp_InvalidateRect(g_hwnd, NULL, 0); }

/* ---------------- page builders ---------------- */
static int cmp_lines(const Line *a, const Line *b) {
    if (a->kind != b->kind) return a->kind == K_DIR ? -1 : 1;
    return wicmp(a->t, b->t);
}
static void build_files(void) {
    WIN32_FIND_DATAW fd;
    WCHAR pat[MAXP], sz[32];
    HANDLE h;
    int first, i, j;
    if (!(g_cwd[0] == '\\' && g_cwd[1] == 0)) add_line(K_DIR, L"..  (up one folder)", NULL, -1);
    first = g_nl;
    path_join(pat, g_cwd, L"*");
    h = __imp_FindFirstFileW(pat, &fd);
    if (h != INVALID_HANDLE) {
        do {
            if (fd.name[0] == '.' && (fd.name[1] == 0 || fd.name[1] == '.')) continue;
            if (fd.attr & 0x10) add_line(K_DIR, fd.name, (fd.attr & 0x100) ? L"volume" : NULL, (int)fd.attr);
            else { fmt_size(sz, fd.sizeLow); add_line(ext_in(fd.name, img_exts) ? K_IMG : K_FILE, fd.name, sz, (int)fd.attr); }
        } while (__imp_FindNextFileW(h, &fd) && g_nl < MAXL - 2);
        __imp_FindClose(h);
    }
    for (i = first + 1; i < g_nl; i++) {                 /* folders first, then by name */
        Line t = g_ln[i];
        for (j = i; j > first && cmp_lines(&t, &g_ln[j - 1]) < 0; j--) g_ln[j] = g_ln[j - 1];
        g_ln[j] = t;
    }
    if (g_nl == first) add_line(K_DIM, L"(empty folder)", NULL, -2);
}
static void build_tests(void) {
    static const WCHAR *const tn[T_COUNT] = {
        L"Touch & display test", L"Hardware keys test", L"Speaker test (beep)", L"Microphone test (record + play back)",
        L"Serial ports: which are free / busy", L"Serial ports: listen for data (GPS / MCU)",
        L"Video input: look for camera / AV-in drivers", L"SD card speed test" };
    for (int i = 0; i < T_COUNT; i++) add_line(K_BTN, tn[i], g_tres[i][0] ? g_tres[i] : L"tap to run", i);
    add_line(K_DIM, L"Tests only read or listen. Nothing is sent to the car's MCU.", NULL, 0);
    add_line(K_DIM, L"Busy serial ports belong to the car app; they are not touched.", NULL, 0);
}
static void build_images(void) {
    WCHAR t[80], d[60], sz[32];
    if (!g_nimg) {
        add_line(K_DIM, L"Tap Scan to search every folder for BMP / PNG / JPG / GIF / ICO files.", NULL, 0);
        add_line(K_DIM, L"Export copies them to the SD card with a gallery.html you can open on the Mac.", NULL, 0);
        return;
    }
    __imp_wsprintfW(t, L"%d images found", g_nimg);
    add_line(K_HEAD, t, NULL, 0);
    for (int i = 0; i < g_nimg && g_nl < MAXL - 1; i++) {
        fmt_size(sz, g_img[i].size);
        __imp_wsprintfW(d, L"%dx%d  %s", g_img[i].w, g_img[i].h, sz);
        add_line(K_IMG, img_path(i), d, i);
    }
}
static void build_re(void) {
    add_line(K_BTN, L"Window tree (what is on screen now)", L"lists windows, classes, positions", R_WIN);
    add_line(K_BTN, L"Screenshot in 5 s", L"CE Probe hides, you open a car screen", R_SNAP);
    add_line(K_BTN, L"Screenshot series: every 5 s for 1 min", L"walk through the car menus", R_SERIES);
    add_line(K_BTN, L"Processes (tap one, then Export app)", L"find the car's main program", R_PROC);
    add_line(K_BTN, L"Dump the whole registry to SD", L"text file", R_REG);
    add_line(K_BTN, L"Export config files (ini, xml, cfg...)", L"keeps folder structure", R_CFG);
    add_line(K_BTN, L"Full RE pack: everything in one tap", L"1 min screenshots, then exports", R_PACK);
    add_line(K_BTN, L"Bluetooth memory (music, calls)", L"phone connected, read-only", R_BT);
    if (g_re_view == 1) { HEAD(L"Windows"); gen_windows(); }
    if (g_re_view == 2) { HEAD(L"Running processes"); gen_procs(0, K_PROC); }
}
/* ---------------- Guide: what to do next, step by step ---------------- */
/* next run: what the car app reads from writable storage (wallpaper, its own screenshots, menus) + BT memory */
enum { G_CHECK, G_WALL, G_SNAP, G_MENUS, G_FILES, G_BT, G_MOD, G_SEND, G_COUNT };
static int g_gstep;
static void build_guide(void) {
    WCHAR t[160];
    int i, sdfree = -1, done = 0;
    static const WCHAR *const title[G_COUNT] = { L"Before you start", L"Car wallpaper from a picture",
        L"The car's own screenshot", L"Logo and factory menus (look only)", L"Save the car's own files",
        L"Bluetooth memory (phone needed)", L"One BT page (new design)", L"Finish: check Home, bring results back" };
    HANDLE f;
    DWORD sz;
    __imp_wsprintfW(t, L"Step %d of %d:  %s", g_gstep + 1, G_COUNT, title[g_gstep]);
    add_line(K_HEAD, t, NULL, 0);
    switch (g_gstep) {
    case G_CHECK:
        for (i = 0; i < g_nvol; i++) if (g_outroot[0] && wieq(g_vol[i].name, g_outroot)) sdfree = (int)g_vol[i].freeMB;
        add_line(g_logf != INVALID_HANDLE ? K_OK : K_ERR, g_logf != INVALID_HANDLE ? L"SD card is writable: results go to \\SDMMC\\CEProbe" : L"SD card is NOT writable: check the card", NULL, 0);
        if (sdfree >= 0) { __imp_wsprintfW(t, L"Free space on the SD card: %d MB (need about 50 MB)", sdfree); add_line(sdfree >= 50 ? K_OK : K_WARN, t, NULL, 0); }
        add_line(K_TEXT, L"1. Keep the engine running so the unit stays on.", NULL, 0);
        add_line(K_TEXT, L"2. Don't turn the ignition off while a step is running.", NULL, 0);
        add_line(K_TEXT, L"3. Phone ready: photograph every car menu you open.", NULL, 0);
        add_line(K_TEXT, L"4. Tap Next. Steps 2-4 are done in car menus (no Start).", NULL, 0);
        done = g_logf != INVALID_HANDLE;
        break;
    case G_WALL:
        add_line(K_TEXT, L"1. Car: HOME/MENU key, Setup - Wallpaper.", NULL, 0);
        add_line(K_TEXT, L"2. Photograph the options. If one takes a picture", NULL, 0);
        add_line(K_TEXT, L"   from SD, pick SDMMC\\Wallpaper\\test.jpg.", NULL, 0);
        add_line(K_TEXT, L"3. Back here: NAVI, then the CE Probe tile.", NULL, 0);
        f = fopen_r(BACKPIC);
        if (f != INVALID_HANDLE) {
            sz = __imp_GetFileSize(f, NULL); __imp_CloseHandle(f);
            __imp_wsprintfW(t, L"Car saved a picture wallpaper: TgaJpg.bin, %u KB", sz / 1024);
            add_line(K_OK, t, NULL, 0);
            done = 1;
        } else add_line(K_DIM, L"No picture wallpaper on the unit yet (TgaJpg.bin)", NULL, 0);
        break;
    case G_SNAP:
        add_line(K_TEXT, L"The car app can save its own screenshots.", NULL, 0);
        add_line(K_TEXT, L"1. Look in Setup for snap / capture / screenshot.", NULL, 0);
        add_line(K_TEXT, L"2. Try a long press on HOME, MENU and MUTE.", NULL, 0);
        add_line(K_TEXT, L"3. If one works, capture home, BT and radio.", NULL, 0);
        add_line(K_TEXT, L"4. Not found? Fine. Step 5 looks for the files.", NULL, 0);
        done = g_nnap > 0 ? 1 : 2;
        break;
    case G_MENUS:
        add_line(K_TEXT, L"Look and photograph only: don't change or save.", NULL, 0);
        add_line(K_TEXT, L"1. Setup - Logo option: any logo from SD / USB?", NULL, 0);
        add_line(K_TEXT, L"   If it asks a password, try 9981.", NULL, 0);
        add_line(K_TEXT, L"2. Factory settings: photograph the password screen.", NULL, 0);
        add_line(K_TEXT, L"3. Any menu with update, SD or USB: photograph it.", NULL, 0);
        add_line(K_TEXT, L"4. Back here: NAVI, then the CE Probe tile.", NULL, 0);
        done = 2;
        break;
    case G_FILES:
        add_line(K_TEXT, L"Copies to the SD (nothing on the unit changes):", NULL, 0);
        add_line(K_TEXT, L"   APP Disk BackPic (wallpaper), APP Data, Media", NULL, 0);
        add_line(K_TEXT, L"   and the car's screenshots (ScreenNap*.bmp).", NULL, 0);
        add_line(K_TEXT, L"1. Tap Start and wait for Done (about 1 minute).", NULL, 0);
        if (g_carfiles_ok) { __imp_wsprintfW(t, L"Copied %d files, %d car screenshots", g_copied, g_nnap); add_line(K_OK, t, NULL, 0); }
        done = g_carfiles_ok;
        break;
    case G_BT:
        add_line(K_TEXT, L"1. Connect the phone to the car (music + calls).", NULL, 0);
        add_line(K_TEXT, L"2. Tap Start. Every 20 s the header says what to do:", NULL, 0);
        add_line(K_TEXT, L"   play, pause, next, call out, hang up, call in.", NULL, 0);
        add_line(K_TEXT, L"3. Stay on this screen (about 3 minutes).", NULL, 0);
        add_line(K_TEXT, L"Read-only; the files hold phone numbers (private).", NULL, 0);
        done = g_btmap_ok;
        break;
    case G_MOD:
        if (!g_mod_ready && mod_files_ok()) g_mod_ready = 1;
        add_line(K_TEXT, L"Copy of the car app until off: BT music tab = BLUETOOTH", NULL, 0);
        add_line(K_TEXT, L"header, link pill (tap halves), PREV/PLAY/NEXT pills.", NULL, 0);
        add_line(K_TEXT, L"1. Make copy: puts it on the SD card (1-2 minutes).", NULL, 0);
        add_line(K_TEXT, L"2. Switch, then Tap again: the car screen restarts.", NULL, 0);
        add_line(K_TEXT, L"3. Open BT, try every button. Way back: ignition off/on.", NULL, 0);
        add_line(g_mod_running ? K_OK : g_mod_ready ? K_TEXT : K_DIM, g_mod_running ? L"The modified copy is running"
                 : g_mod_ready ? L"Copy ready: Switch, then Tap again" : L"No copy yet", NULL, 0);
        return;
    case G_SEND:
        add_line(K_TEXT, L"1. Tap Exit below; NAVI then opens Home.", NULL, 0);
        add_line(K_TEXT, L"2. Video in: try each input. BT music still playing?", NULL, 0);
        add_line(K_TEXT, L"3. Music - SD card: do you hear it (radio / BT on)?", NULL, 0);
        add_line(K_TEXT, L"4. Copy the SD card's CEProbe folder to the computer;", NULL, 0);
        add_line(K_TEXT, L"   send it with the photos and your notes.", NULL, 0);
        __imp_wsprintfW(t, L"Car files %s, BT memory %s, wallpaper %s", g_carfiles_ok ? L"done" : L"NOT done",
                        g_btmap_ok ? L"done" : L"NOT done", exists(BACKPIC) ? L"set" : L"not set");
        add_line(g_carfiles_ok && g_btmap_ok ? K_OK : K_WARN, t, NULL, 0);
        return;
    }
    if (done == 2) add_line(K_DIM, L"Nothing to run here - tap Next when you're done", NULL, 0);   /* look-only steps */
    else add_line(done ? K_OK : K_DIM, done ? L"Done - tap Next" : L"Not done yet", NULL, 0);
}
static void re_action(int a);
static void run_test(int t);
static DWORD g_mod_arm;                                /* first tap on Start in the music mod step */
static const WCHAR *mod_label(void) {
    int armed = g_mod_arm && __imp_GetTickCount() - g_mod_arm <= 5000;
    if (!g_mod_ready) return L"Make copy";
    if (armed) return L"Tap again";
    return g_mod_running ? L"Original" : L"Switch";
}
static void guide_run(void) {
    switch (g_gstep) {
        case G_FILES: start_job(L"Car files", job_carfiles, 0); break;
        case G_BT: re_action(R_BT); break;
        case G_MOD:                                    /* switching asks for a second tap within 5 s */
            if (!g_mod_ready) { start_job(L"BT mod: make the copy", job_makemod, 0); break; }
            if (!g_mod_arm || __imp_GetTickCount() - g_mod_arm > 5000) { g_mod_arm = __imp_GetTickCount(); break; }
            g_mod_arm = 0;
            start_job(g_mod_running ? L"BT mod: back to the original" : L"BT mod: switch", job_switchmod, !g_mod_running);
            break;
        case G_SEND: LOG(LV_INFO, L"CE Probe closed"); __imp_DestroyWindow(g_hwnd); break;
    }
}
static void build_log(void) {
    __imp_EnterCriticalSection(g_cs);
    int n = g_log_count;
    for (int i = n - 1; i >= 0; i--) {                 /* newest on top */
        int s = (g_log_head + i) % LOGN, lv = g_loglv[s];
        add_line(lv == LV_ERR ? K_ERR : lv == LV_WARN ? K_WARN : lv == LV_OK ? K_OK : K_TEXT, g_log[s], NULL, 0);
    }
    __imp_LeaveCriticalSection(g_cs);
    g_log_dirty = 0;
}
static void build_preview(void) {
    WCHAR t[MAXP + 60], sz[32];
    HANDLE f;
    DWORD size = 0;
    f = fopen_r(g_prev_path);
    if (f != INVALID_HANDLE) { size = __imp_GetFileSize(f, NULL); __imp_CloseHandle(f); }
    fmt_size(sz, size);
    if (g_prev_img) return;                             /* image is drawn, not listed */
    __imp_wsprintfW(t, L"%s  (%s)", g_prev_path, sz);
    add_line(K_HEAD, t, NULL, 0);
    if (g_prev_hex) { preview_hex(g_prev_path, g_prev_from); return; }
    if (ext_in(g_prev_path, txt_exts)) preview_text(g_prev_path);
    else {
        preview_pe(g_prev_path);
        add_line(K_HEAD, L"First 4 KB (hex)", NULL, 0);
        preview_hex(g_prev_path, 0);
    }
}
static void build_bar(void);
static void thumbs_clear(void);
static void rebuild(int keep_scroll) {
    int sc = g_scroll, sel = g_sel;
    int nl_before = g_nl;
    __imp_EnterCriticalSection(g_gencs);
    if (!keep_scroll && g_page == P_IMAGES && g_mode == M_LIST) thumbs_clear();   /* files may have changed */
    list_clear();
    g_emit_list = 1;
    if (g_mode == M_PREVIEW) build_preview();
    else switch (g_page) {
        case P_INFO: gen_info(); break;
        case P_IO: gen_io(); break;
        case P_TESTS: build_tests(); break;
        case P_FILES: build_files(); break;
        case P_IMAGES: build_images(); break;
        case P_RE: build_re(); break;
        case P_GUIDE: build_guide(); break;
        case P_LOG: build_log(); break;
    }
    g_emit_list = 0;
    __imp_LeaveCriticalSection(g_gencs);
    if (keep_scroll) { g_scroll = sc; g_sel = sel; }
    /* Log is newest on top: at the top, new lines show up; scrolled down, the visible lines stay put */
    if (g_page == P_LOG && g_mode == M_LIST && keep_scroll && g_scroll > 0 && g_nl > nl_before) g_scroll += (g_nl - nl_before) * LH;
    clamp_scroll();
    build_bar();
    redraw();
}

/* ---------------- bottom bar ---------------- */
static void bar_add(int id, const WCHAR *label, int on) {
    if (g_nbar < 10) { g_bar[g_nbar].id = id; g_bar[g_nbar].label = label; g_bar[g_nbar].on = on; g_nbar++; }
}
static void build_bar(void) {
    g_nbar = 0;
    if (g_mode == M_TOUCH || g_mode == M_KEYS) return;
    if (g_job_running) bar_add(B_STOP, L"Stop", 1);    /* while a job runs: Stop + scrolling only */
    else if (g_mode == M_PREVIEW) {
        bar_add(B_BACK, L"Back", 1);
        bar_add(B_COPY, L"Copy", 1);
        bar_add(B_TOSD, L"To SD", 1);
        bar_add(B_REPLACE, g_confirm ? L"Confirm!" : L"Replace", g_clip[0] && !g_clip_dir && !wieq(g_clip, g_prev_path));
        if (wieq(wext(g_prev_path), L"exe")) bar_add(B_RUN, L"Run", 1);
        else if (!g_prev_img) bar_add(B_HEX, g_prev_hex ? L"Text" : L"Hex", 1);
    } else switch (g_page) {
        case P_INFO: case P_IO: bar_add(B_REFRESH, L"Refresh", 1); bar_add(B_SAVE, L"Save report", 1); break;
        case P_FILES:
            bar_add(B_UP, L"Up", !(g_cwd[0] == '\\' && !g_cwd[1]));
            bar_add(B_COPY, L"Copy folder", !(g_cwd[0] == '\\' && !g_cwd[1]));
            bar_add(B_PASTE, L"Paste", g_clip[0] != 0);
            bar_add(B_TOSD, L"Folder > SD", !(g_cwd[0] == '\\' && !g_cwd[1]));
            break;
        case P_IMAGES:
            bar_add(B_SCAN, L"Scan", 1);
            bar_add(B_EXPORT, L"Export all", g_nimg > 0);
            bar_add(B_VIEW, g_grid ? L"List" : L"Grid", g_nimg > 0);   /* switches the view */
            break;
        case P_GUIDE:
            bar_add(B_GPREV, L"Back", g_gstep > 0);
            if (g_gstep >= G_FILES)                        /* steps 1-4 are done in the car menus: no Start there */
                bar_add(B_GRUN, g_gstep == G_SEND ? L"Exit" : g_gstep == G_MOD ? mod_label() : L"Start", 1);
            bar_add(B_GNEXT, L"Next", g_gstep < G_COUNT - 1);
            return;                                        /* one screen per step: no scroll buttons */
        case P_RE: bar_add(B_EXPAPP, L"Export app", g_re_view == 2 && g_re_sel != 0); break;
        case P_LOG: bar_add(B_CLEAR, L"Clear", 1); bar_add(B_MON, g_monitor ? L"Monitor: on" : L"Monitor: off", 1); break;
    }
    {                                                    /* page n of #: one page = one arrow jump */
        int step = list_h() - LH, ms = max_scroll();
        if (step < LH) step = LH;
        __imp_wsprintfW(g_pageinfo, L"%d/%d", (g_scroll + step - 1) / step + 1, (ms + step - 1) / step + 1);
    }
    bar_add(B_SUP, L"\x25B2", g_scroll > 0);              /* up arrow, page info, down arrow */
    bar_add(B_PAGE, g_pageinfo, 0);
    bar_add(B_SDN, L"\x25BC", g_scroll < max_scroll());
}
static int bar_fixed_w(int id) { return id == B_PAGE ? 60 : 0; }   /* buttons share the width equally */
static void bar_rect(int i, RECT *r) {           /* all buttons equally wide; the page info has a fixed width */
    int gap = 10, fixed = 0, nflex = 0, flexw, x = NAV_W + gap, j;
    for (j = 0; j < g_nbar; j++) { int f = bar_fixed_w(g_bar[j].id); if (f) fixed += f; else nflex++; }
    flexw = nflex ? (g_sw - NAV_W - gap * (g_nbar + 1) - fixed) / nflex : 0;
    for (j = 0; j < i; j++) x += (bar_fixed_w(g_bar[j].id) ? bar_fixed_w(g_bar[j].id) : flexw) + gap;
    r->left = x;
    r->right = x + (bar_fixed_w(g_bar[i].id) ? bar_fixed_w(g_bar[i].id) : flexw);
    r->top = g_sh - BAR_H + 8;
    r->bottom = g_sh - 8;
}

/* ---------------- image preview (Windows imaging, or BMP fallback) ---------------- */
typedef struct { DWORD d1; WORD d2, d3; BYTE d4[8]; } GUID;
static const GUID CLSID_ImagingFactory = { 0x327ABDA8, 0x072B, 0x11D3, { 0x9D, 0x7B, 0x00, 0x00, 0xF8, 0x1E, 0xF3, 0x2E } };
static const GUID IID_IImagingFactory = { 0x327ABDA7, 0x072B, 0x11D3, { 0x9D, 0x7B, 0x00, 0x00, 0xF8, 0x1E, 0xF3, 0x2E } };
static void *g_fac;
static int g_fac_tried;
#define VFN(obj, idx) ((*(void ***)(obj))[idx])
/* decode path and draw it fitted and centred into mdc (a memory DC with an aw x ah bitmap) */
static int draw_image_fit(HANDLE mdc, const WCHAR *path, int aw, int ah, int *pw, int *ph) {
    RECT dst;
    int w = 0, h = 0, dw, dh, ok = 0;
    if (!g_fac_tried && p_CoCreateInstance) {
        g_fac_tried = 1;
        if (p_CoInitializeEx) p_CoInitializeEx(NULL, 0);
        if (p_CoCreateInstance(&CLSID_ImagingFactory, NULL, 1, &IID_IImagingFactory, &g_fac) != 0) g_fac = NULL;
        LOG(g_fac ? LV_INFO : LV_WARN, L"Image decoder (imaging.dll): %s", g_fac ? L"available" : L"not available, BMP only");
    }
    if (g_fac) {
        void *img = NULL;
        if (((LONG (*)(void *, const WCHAR *, void **))VFN(g_fac, 4))(g_fac, path, &img) == 0 && img) {
            DWORD info[16];
            memset(info, 0, sizeof info);
            if (((LONG (*)(void *, void *))VFN(img, 4))(img, info) == 0) { w = (int)info[5]; h = (int)info[6]; }
            if (w > 0 && h > 0) {
                if (w <= aw && h <= ah) { int k = 1; while (k < 4 && w * (k + 1) <= aw && h * (k + 1) <= ah) k++; dw = w * k; dh = h * k; }
                else if (w * ah > h * aw) { dw = aw; dh = h * aw / w; }
                else { dh = ah; dw = w * ah / h; }
                dst.left = (aw - dw) / 2; dst.top = (ah - dh) / 2; dst.right = dst.left + dw; dst.bottom = dst.top + dh;
                ok = ((LONG (*)(void *, HANDLE, const RECT *, const RECT *))VFN(img, 6))(img, mdc, &dst, NULL) == 0;
            }
            ((DWORD (*)(void *))VFN(img, 2))(img);
        }
    }
    if (!ok && p_SHLoadDIBitmap && wieq(wext(path), L"bmp")) {
        HANDLE hb = p_SHLoadDIBitmap(path);
        if (hb) {
            DWORD bm[6];
            HANDLE sdc = __imp_CreateCompatibleDC(mdc), so;
            memset(bm, 0, sizeof bm);
            if (p_GetObjectW) p_GetObjectW(hb, 24, bm);
            w = (int)bm[1]; h = (int)bm[2];
            so = __imp_SelectObject(sdc, hb);
            if (w > 0 && h > 0) {
                if (w <= aw && h <= ah) { dw = w; dh = h; }
                else if (w * ah > h * aw) { dw = aw; dh = h * aw / w; }
                else { dh = ah; dw = w * ah / h; }
                if (p_StretchBlt && (dw != w || dh != h)) p_StretchBlt(mdc, (aw - dw) / 2, (ah - dh) / 2, dw, dh, sdc, 0, 0, w, h, 0x00CC0020);
                else __imp_BitBlt(mdc, (aw - w) / 2, (ah - h) / 2, w, h, sdc, 0, 0, 0x00CC0020);
                ok = 1;
            }
            __imp_SelectObject(sdc, so);
            __imp_DeleteDC(sdc);
            __imp_DeleteObject(hb);
        }
    }
    *pw = w; *ph = h;
    return ok;
}
static int load_image(const WCHAR *path, int aw, int ah) {
    HANDLE dc = g_backdc, mdc, old;
    int w = 0, h = 0, ok;
    if (g_prev_bmp) { __imp_DeleteObject(g_prev_bmp); g_prev_bmp = NULL; }
    if (!dc) return 0;
    g_prev_bmp = __imp_CreateCompatibleBitmap(dc, aw, ah);
    mdc = __imp_CreateCompatibleDC(dc);
    old = __imp_SelectObject(mdc, g_prev_bmp);
    fill(mdc, 0, 0, aw, ah, b_panel);
    ok = draw_image_fit(mdc, path, aw, ah, &w, &h);
    __imp_SelectObject(mdc, old);
    __imp_DeleteDC(mdc);
    g_prev_iw = w; g_prev_ih = h;
    if (!ok) { __imp_DeleteObject(g_prev_bmp); g_prev_bmp = NULL; }
    return ok;
}

/* thumbnail cache for the Images grid: decoded on demand, least recently used slot is reused */
#define NTHUMB 15
typedef struct { WCHAR path[MAXP]; HANDLE bmp; int ok; DWORD used; } Thumb;
static Thumb g_th[NTHUMB];
static DWORD g_th_tick;
static void thumbs_clear(void) {
    for (int i = 0; i < NTHUMB; i++) { if (g_th[i].bmp) __imp_DeleteObject(g_th[i].bmp); memset(&g_th[i], 0, sizeof g_th[i]); }
}
static Thumb *thumb_get(const WCHAR *path, int aw, int ah, int *budget) {
    int i, slot = 0, w, h;
    HANDLE mdc, old;
    for (i = 0; i < NTHUMB; i++) if (g_th[i].path[0] && wieq(g_th[i].path, path)) { g_th[i].used = ++g_th_tick; return &g_th[i]; }
    if (*budget <= 0 || !g_backdc) return NULL;             /* decode later: keeps scrolling smooth */
    (*budget)--;
    for (i = 1; i < NTHUMB; i++) if (g_th[i].used < g_th[slot].used) slot = i;
    if (g_th[slot].bmp) __imp_DeleteObject(g_th[slot].bmp);
    wcpy(g_th[slot].path, path, MAXP);
    g_th[slot].bmp = __imp_CreateCompatibleBitmap(g_backdc, aw, ah);
    g_th[slot].ok = 0;
    if (g_th[slot].bmp) {
        mdc = __imp_CreateCompatibleDC(g_backdc);
        old = __imp_SelectObject(mdc, g_th[slot].bmp);
        fill(mdc, 0, 0, aw, ah, b_tile);
        g_th[slot].ok = draw_image_fit(mdc, path, aw, ah, &w, &h);
        __imp_SelectObject(mdc, old);
        __imp_DeleteDC(mdc);
    }
    g_th[slot].used = ++g_th_tick;
    return &g_th[slot];
}
static int g_prev_return;
static void open_preview(const WCHAR *path) {
    wcpy(g_prev_path, path, MAXP);
    g_prev_hex = 0; g_prev_from = 0; g_confirm = 0;
    g_prev_return = g_page;
    g_mode = M_PREVIEW;
    g_prev_img = ext_in(path, img_exts) && load_image(path, g_sw - NAV_W - 20, g_sh - BAR_H - HDR_H - 54);
    if (ext_in(path, img_exts) && !g_prev_img) LOG(LV_WARN, L"No decoder for %s - showing hex", wbase(path));
    LOG(LV_INFO, L"Preview %s", path);
    rebuild(0);
}
static void close_preview(void) {
    g_mode = M_LIST;
    g_confirm = 0;
    if (g_prev_bmp) { __imp_DeleteObject(g_prev_bmp); g_prev_bmp = NULL; }
    g_page = g_prev_return;
    rebuild(1);
}

/* ---------------- reports ---------------- */
static void gen_procs_plain(void) { gen_procs(1, K_TEXT); }
static void save_report(void) {
    WCHAR p[MAXP], st[32];
    HANDLE f;
    stamp(st);
    __imp_wsprintfW(p, L"%s\\report_%s.txt", g_outdir, st);
    f = fopen_w(p, 0);
    if (f == INVALID_HANDLE) { LOG(LV_ERR, L"Cannot write report to %s (error %u)", p, __imp_GetLastError()); return; }
    fputln(f, L"CE Probe " VERSION L" - system report");
    gen_to_file(f, gen_info);
    gen_to_file(f, gen_io);
    fput(f, L"\r\n=== Running processes and their DLLs ===\r\n");
    gen_to_file(f, gen_procs_plain);
    fput(f, L"\r\n=== Windows on screen ===\r\n");
    gen_to_file(f, gen_windows);
    __imp_CloseHandle(f);
    LOG(LV_OK, L"Report saved: %s", p);
}

/* ---------------- monitor: logs what happens on the system ---------------- */
static HANDLE g_mon_fg;
static WCHAR g_mon_title[100];
static Proc g_mon_proc[MAXPROC], g_mon_tmp[MAXPROC];
static int g_mon_np = -1;
static WCHAR g_mon_vols[300];
static int g_mon_ac = -1;
static void monitor_tick(void) {
    int i, j, n;
    if (p_GetForegroundWindow) {
        HANDLE fg = p_GetForegroundWindow();
        WCHAR title[100], cls[64];
        title[0] = cls[0] = 0;
        if (fg && p_GetWindowTextW) p_GetWindowTextW(fg, title, 100);
        if (fg != g_mon_fg || wicmp(title, g_mon_title)) {
            DWORD pid = 0;
            if (fg && p_GetClassNameW) p_GetClassNameW(fg, cls, 64);
            if (fg && p_GetWindowThreadProcessId) p_GetWindowThreadProcessId(fg, &pid);
            if (g_mon_np > 0) { for (i = 0; i < g_mon_np && g_mon_proc[i].pid != pid; i++) ; }
            LOG(LV_INFO, L"Screen: window [%s] \"%s\" of %s", cls, title,
                (g_mon_np > 0 && i < g_mon_np) ? g_mon_proc[i].name : L"?");
            g_mon_fg = fg;
            wcpy(g_mon_title, title, 100);
        }
    }
    n = snap_procs(g_mon_tmp, MAXPROC);
    if (n >= 0) {
        if (g_mon_np >= 0) {
            for (i = 0; i < n; i++) {
                for (j = 0; j < g_mon_np && g_mon_proc[j].pid != g_mon_tmp[i].pid; j++) ;
                if (j == g_mon_np) LOG(LV_INFO, L"Program started: %s", g_mon_tmp[i].name);
            }
            for (j = 0; j < g_mon_np; j++) {
                for (i = 0; i < n && g_mon_tmp[i].pid != g_mon_proc[j].pid; i++) ;
                if (i == n) LOG(LV_INFO, L"Program ended: %s", g_mon_proc[j].name);
            }
        }
        memcpy(g_mon_proc, g_mon_tmp, sizeof(Proc) * n);
        g_mon_np = n;
    }
    {
        WIN32_FIND_DATAW fd;
        WCHAR v[300];
        HANDLE h = __imp_FindFirstFileW(L"\\*", &fd);
        v[0] = 0;
        if (h != INVALID_HANDLE) {
            do if ((fd.attr & 0x110) == 0x110) { wcat(v, fd.name, 300); wcat(v, L", ", 300); }
            while (__imp_FindNextFileW(h, &fd));
            __imp_FindClose(h);
        }
        if (g_mon_vols[0] && wicmp(v, g_mon_vols)) LOG(LV_WARN, L"Storage changed: now %s", v[0] ? v : L"(none)");
        wcpy(g_mon_vols, v[0] ? v : L"-", 300);
    }
    if (p_GetSystemPowerStatusEx2) {
        DWORD ps[16];
        memset(ps, 0, sizeof ps);
        if (p_GetSystemPowerStatusEx2(ps, 56, 0)) {
            int ac = ((BYTE *)ps)[0];
            if (g_mon_ac >= 0 && ac != g_mon_ac) LOG(LV_WARN, L"Power: external power %s", ac == 1 ? L"connected" : L"disconnected");
            g_mon_ac = ac;
        }
    }
}

/* ---------------- painting ---------------- */
static void paint_grid(HANDLE dc) {
    int top = list_top(), bottom = g_sh - BAR_H, tw = grid_tw(), ia = tw - 12, ih = tw - 12 - 26;
    int budget = 2, pending = 0, i, x, y;
    HANDLE mdc = __imp_CreateCompatibleDC(dc), old = NULL;
    WCHAR d[40];
    y = top - g_scroll;
    if (g_nl && g_ln[0].kind == K_HEAD && y + LH > top) text(dc, g_ln[0].t, NAV_W + 18, y, g_sw - 16, y + LH, f_bold, C_WHITE, DT_ONE);
    for (i = 0; i < g_nimg; i++) {
        Thumb *t;
        x = NAV_W + GGAP + (i % GCOLS) * (tw + GGAP);
        y = top + LH + (i / GCOLS) * (tw + GGAP) - g_scroll;
        if (y >= bottom) break;
        if (y + tw <= top) continue;
        rrect(dc, x, y, x + tw, y + tw, b_tile, 14);
        t = thumb_get(img_path(i), ia, ih, &budget);
        if (t && t->ok && mdc) {
            HANDLE o = __imp_SelectObject(mdc, t->bmp);
            if (!old) old = o;
            __imp_BitBlt(dc, x + 6, y + 6, ia, ih, mdc, 0, 0, 0x00CC0020);
        } else text(dc, t ? L"no preview" : L"\x2026", x, y + 6, x + tw, y + 6 + ih, f_small, C_DIMT, DT_ONE | 1);
        if (!t) pending = 1;
        __imp_wsprintfW(d, L"%dx%d", g_img[i].w, g_img[i].h);
        text(dc, d, x + tw - 96, y + tw - 28, x + tw - 8, y + tw - 4, f_small, C_WHITE, DT_ONE | 2);
        text(dc, wbase(img_path(i)), x + 8, y + tw - 28, x + tw - 100, y + tw - 4, f_small, C_HALF, DT_ONE);
    }
    if (mdc) { if (old) __imp_SelectObject(mdc, old); __imp_DeleteDC(mdc); }
    if (pending) redraw();                               /* more thumbnails to decode: next frame */
    if (max_scroll() > 0) {
        int h = list_h(), th = h * h / content_h();
        if (th < 30) th = 30;
        int ty = top + (h - th) * g_scroll / max_scroll();
        fill(dc, g_sw - 6, ty, g_sw - 2, ty + th, b_button);
    }
}
/* shapes drawn with rectangles: no glyph needed from the unit's fonts */
static void tri(HANDLE dc, int cx, int cy, int up, HANDLE br) {        /* filled triangle, 18 wide, 10 high */
    for (int k = 0; k < 10; k++) {
        int w = up ? k : 9 - k, yy = cy - 5 + k;
        fill(dc, cx - w - 1, yy, cx + w + 1, yy + 1, br);
    }
}
static void chevron(HANDLE dc, int x, int cy, HANDLE br) {             /* '>' 6 wide, 13 high, 2 px stroke */
    for (int k = 0; k <= 6; k++) {
        fill(dc, x + k, cy - 6 + k, x + k + 2, cy - 5 + k, br);
        fill(dc, x + k, cy + 6 - k, x + k + 2, cy + 7 - k, br);
    }
}
static int is_kv(const Line *l) { return (l->kind == K_TEXT || l->kind == K_DEV || l->kind == K_CAT) && l->t2; }
static int has_chevron(const Line *l) { return l->kind == K_DEV || l->kind == K_CAT; }   /* opens a detail modal */   /* label-value row (info, drivers) */
static void paint_list(HANDLE dc) {
    int top = list_top(), bottom = g_sh - BAR_H, x0 = NAV_W, x1 = g_sw;
    int first = g_scroll / LH, i, y;
    for (i = first; i < g_nl; i++) {
        Line *l = &g_ln[i];
        DWORD col = C_TEXT;
        HANDLE font = f_text;
        int tx = x0 + 18, split = x1 - 16;
        y = top + i * LH - g_scroll;
        if (y >= bottom) break;
        if (y + LH <= top) continue;
        if (i == g_sel || (l->kind == K_PROC && (DWORD)l->data == g_re_sel && g_re_sel)) fill(dc, x0, y, x1, y + LH, b_sel);
        else if (is_kv(l)) {                             /* zebra: every second row of a label-value block */
            int k = i;
            while (k > 0 && is_kv(&g_ln[k - 1])) k--;
            if ((i - k) & 1) fill(dc, x0, y, x1, y + LH, b_zebra);
        }
        switch (l->kind) {
            case K_HEAD: col = C_WHITE; font = f_bold; break;
            case K_DIM: col = C_DIMT; font = f_small; break;
            case K_OK: col = C_OKT; break;
            case K_WARN: col = C_WARNT; break;
            case K_ERR: col = C_ERRT; break;
            case K_MONO: font = f_small; col = RGBc(200, 210, 220); break;
            case K_BTN:
                rrect(dc, x0 + 10, y + 4, x1 - 10, y + LH - 2, (g_pressing && g_sel == i) ? b_press : b_tile, 16);
                font = f_bold; tx = x0 + 26;
                break;
            case K_DIR: case K_FILE: case K_IMG:
                fill(dc, x0 + 16, y + 14, x0 + 34, y + LH - 14, l->kind == K_DIR ? b_dir : l->kind == K_IMG ? b_img : b_file);
                tx = x0 + 46;
                if (l->kind == K_DIR) font = f_bold;
                break;
        }
        if (l->t2) {
            DWORD vcol = l->kind == K_BTN ? C_ACCENT : C_DIMT;
            if (is_kv(l)) { col = C_HALF; vcol = C_WHITE; }   /* label-value row */
            split = x1 - 16 - (l->kind == K_BTN ? 300 : 230);
            text(dc, l->t2, split, y, x1 - (l->kind == K_BTN ? 26 : has_chevron(l) ? 40 : 16), y + LH, f_small, vcol, DT_ONE | 2 /*RIGHT*/);
        }
        if (has_chevron(l)) chevron(dc, x1 - 28, y + LH / 2, b_half);
        text(dc, l->t, tx, y, split - 8, y + LH, font, col, DT_ONE);
        if (l->kind != K_BTN && l->kind != K_HEAD) fill(dc, x0 + 12, y + LH - 1, x1 - 12, y + LH, b_line);
    }
    if (max_scroll() > 0) {                              /* scroll indicator */
        int h = list_h(), th = h * h / (g_nl * LH);
        if (th < 30) th = 30;
        int ty = top + (h - th) * g_scroll / max_scroll();
        fill(dc, g_sw - 6, ty, g_sw - 2, ty + th, b_button);
    }
}
/* tests: Exit sits bottom right (the unit ignores touches along the top edge) */
static int in_exit(int x, int y) { return x > g_sw - 150 && y > g_sh - 60; }
static void exit_button(HANDLE dc) {
    rrect(dc, g_sw - 140, g_sh - 52, g_sw - 10, g_sh - 8, b_press, 14);
    text(dc, L"Exit", g_sw - 140, g_sh - 52, g_sw - 10, g_sh - 8, f_bold, C_BG, DT_ONE | 1);
}
static void paint_touch(HANDLE dc) {
    static const DWORD bars[8] = { RGBc(255,255,255), RGBc(255,255,0), RGBc(0,255,255), RGBc(0,255,0),
                                   RGBc(255,0,255), RGBc(255,0,0), RGBc(0,0,255), RGBc(0,0,0) };
    WCHAR t[80];
    int i;
    for (i = 0; i < 8; i++) {
        HANDLE b = __imp_CreateSolidBrush(bars[i]);
        fill(dc, i * g_sw / 8, 0, (i + 1) * g_sw / 8, g_sh, b);
        __imp_DeleteObject(b);
    }
    for (i = 0; i < g_tn; i++) {
        fill(dc, g_tx[i] - 14, g_ty[i] - 1, g_tx[i] + 15, g_ty[i] + 2, b_press);
        fill(dc, g_tx[i] - 1, g_ty[i] - 14, g_tx[i] + 2, g_ty[i] + 15, b_press);
    }
    fill(dc, 0, 0, g_sw, 60, b_panel);
    __imp_wsprintfW(t, L"Touch test  %dx%d   last: %d, %d   (%d points)", g_sw, g_sh,
                    g_tn ? g_tx[g_tn - 1] : 0, g_tn ? g_ty[g_tn - 1] : 0, g_tn);
    text(dc, t, 16, 0, g_sw - 16, 60, f_bold, C_TEXT, DT_ONE);
    fill(dc, 0, g_sh - 60, g_sw, g_sh, b_panel);
    text(dc, L"Tap and drag anywhere. Corners and edges show calibration.", 16, g_sh - 60, g_sw - 160, g_sh, f_small, C_TEXT, DT_ONE);
    exit_button(dc);
}
static void paint_keys(HANDLE dc) {
    int i;
    fill(dc, 0, 0, g_sw, g_sh, b_bg);
    fill(dc, 0, 0, g_sw, 60, b_panel);
    text(dc, L"Keys test - press the car's buttons and steering-wheel keys", 16, 0, g_sw - 16, 60, f_bold, C_TEXT, DT_ONE);
    fill(dc, 0, g_sh - 60, g_sw, g_sh, b_panel);
    exit_button(dc);
    if (!g_nkeys) text(dc, L"No key events yet. Keys handled only by the car's MCU will not appear here.", 20, 80, g_sw - 20, 120, f_text, C_DIMT, DT_ONE);
    for (i = 0; i < g_nkeys; i++) text(dc, g_keys[i], 20, 70 + i * 28, g_sw - 20, 98 + i * 28, f_text, C_TEXT, DT_ONE);
}
static void paint(HANDLE dc) {
    WCHAR t[600];
    SYSTEMTIME st;
    int i, nh = (g_sh - HDR_H) / P_COUNT;
    RECT r;

    if (g_mode == M_TOUCH) { paint_touch(dc); return; }
    if (g_mode == M_KEYS) { paint_keys(dc); return; }
    fill(dc, 0, 0, g_sw, g_sh, b_bg);
    __imp_SetBkMode(dc, 1);
    __imp_SelectObject(dc, __imp_GetStockObject(8));     /* NULL_PEN */

    /* navigation */
    fill(dc, 0, 0, NAV_W, g_sh, b_panel);
    text(dc, L"CE Probe", 8, 0, NAV_W - 8, HDR_H, f_small, C_HALF, DT_ONE | 1);   /* top row: nothing to tap */
    for (i = 0; i < P_COUNT; i++) {
        int sel = (i == g_page && g_mode != M_PREVIEW) || (g_mode == M_PREVIEW && i == g_prev_return), y0 = HDR_H + i * nh;
        if (sel) rrect(dc, 8, y0 + 4, NAV_W - 8, y0 + nh - 4, b_accent, 14);
        text(dc, nav_label[i], 8, y0, NAV_W - 8, y0 + nh, f_nav, sel ? C_BG : (i == P_EXIT ? C_DIMT : C_TEXT), DT_ONE | 1);
    }

    /* content */
    if (g_mode == M_PREVIEW && g_prev_img) {
        HANDLE mdc = __imp_CreateCompatibleDC(dc), old = __imp_SelectObject(mdc, g_prev_bmp);
        WCHAR sz[32];
        HANDLE f = fopen_r(g_prev_path);
        DWORD size = 0;
        if (f != INVALID_HANDLE) { size = __imp_GetFileSize(f, NULL); __imp_CloseHandle(f); }
        fmt_size(sz, size);
        __imp_wsprintfW(t, L"%dx%d  %s  %s", g_prev_iw, g_prev_ih, sz, g_prev_path);
        text(dc, t, NAV_W + 16, HDR_H, g_sw - 16, HDR_H + 40, f_small, C_DIMT, DT_ONE);
        __imp_BitBlt(dc, NAV_W + 10, HDR_H + 44, g_sw - NAV_W - 20, g_sh - BAR_H - HDR_H - 54, mdc, 0, 0, 0x00CC0020);
        __imp_SelectObject(mdc, old);
        __imp_DeleteDC(mdc);
    } else if (grid_on()) paint_grid(dc);
    else paint_list(dc);

    /* header: drawn after the content so a half-scrolled top row can't cover it */
    fill(dc, NAV_W, 0, g_sw, HDR_H, b_bg);
    if (g_mode == M_PREVIEW) wcpy(t, wbase(g_prev_path), 260);
    else if (g_page == P_FILES) wcpy(t, g_cwd, 260);
    else wcpy(t, nav_label[g_page], 260);
    text(dc, t, NAV_W + 16, 0, g_sw - 330, HDR_H, f_title, C_TEXT, DT_ONE);
    if (g_job_running) {
        __imp_wsprintfW(t, L"%s: %s", g_job_name, g_job_status[0] ? g_job_status : L"working...");
        text(dc, t, g_sw - 400, 0, g_sw - 16, HDR_H, f_small, C_WARNT, DT_ONE | 2);
    } else {
        __imp_GetLocalTime(&st);
        __imp_wsprintfW(t, L"%02d:%02d", st.hour, st.minute);
        text(dc, t, g_sw - 120, 0, g_sw - 16, HDR_H, f_title, C_WHITE, DT_ONE | 2);
        if (g_clip[0]) { __imp_wsprintfW(t, L"Clipboard: %s", wbase(g_clip)); text(dc, t, g_sw - 330, 0, g_sw - 130, HDR_H, f_small, C_DIMT, DT_ONE | 2); }
    }
    fill(dc, NAV_W, HDR_H - 1, g_sw, HDR_H, b_line);

    /* bottom bar (cleared first: the last list row may reach into it) */
    build_bar();                                        /* jobs start/stop between rebuilds: Stop must show */
    fill(dc, NAV_W, g_sh - BAR_H, g_sw, g_sh, b_bg);
    fill(dc, NAV_W, g_sh - BAR_H, g_sw, g_sh - BAR_H + 1, b_line);
    for (i = 0; i < g_nbar; i++) {
        bar_rect(i, &r);
        if (g_bar[i].id == B_SUP || g_bar[i].id == B_SDN) {
            rrect(dc, r.left, r.top, r.right, r.bottom, g_pressed_bar == i ? b_press : b_button, 16);
            tri(dc, (r.left + r.right) / 2, (r.top + r.bottom) / 2, g_bar[i].id == B_SUP, g_bar[i].on ? b_text : b_line);
            continue;
        }
        if (g_bar[i].id == B_PAGE) { text(dc, g_bar[i].label, r.left, r.top, r.right, r.bottom, f_text, C_HALF, DT_ONE | 1); continue; }
        rrect(dc, r.left, r.top, r.right, r.bottom, g_pressed_bar == i ? b_press : b_button, 16);
        text(dc, g_bar[i].label, r.left, r.top, r.right, r.bottom, f_bold, g_bar[i].on ? C_TEXT : C_LINE, DT_ONE | 1);
    }

    /* overlay */
    if (g_overlay[0]) {
        int l = NAV_W + 20, tp = 20, rr = g_sw - 20, bt = g_sh - 20;
        rrect(dc, l, tp, rr, bt, b_tile, 20);
        r.left = l + 20; r.top = tp + 16; r.right = rr - 20; r.bottom = bt - 70;
        __imp_SelectObject(dc, f_text);
        __imp_SetTextColor(dc, C_TEXT);
        __imp_DrawTextW(dc, g_overlay, -1, &r, 0x0810 /* WORDBREAK | NOPREFIX */);
        rrect(dc, rr - 160, bt - 62, rr - 16, bt - 14, b_press, 14);
        text(dc, L"Close", rr - 160, bt - 62, rr - 16, bt - 14, f_bold, C_BG, DT_ONE | 1);
    }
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

/* ---------------- actions ---------------- */
static void show_window_again(void) {
    __imp_ShowWindow(g_hwnd, 5);
    if (p_SetWindowPos) p_SetWindowPos(g_hwnd, (HANDLE)-1, 0, 0, 0, 0, 0x43 /* NOMOVE|NOSIZE|SHOWWINDOW */);
    __imp_SetForegroundWindow(g_hwnd);
    redraw();
}
static void start_snaps(int count) {
    g_snap_left = count;
    g_snap_relaunch = g_snap_reshown = 0;
    LOG(LV_INFO, L"Hiding for screenshots: %d shot(s), every 5 s. Open the car screens you want now.", count);
    __imp_ShowWindow(g_hwnd, 0);
    __imp_SetTimer(g_hwnd, 3, 5000, NULL);
}
static void run_test(int t) {
    switch (t) {
        case T_TOUCH: g_tn = 0; g_tminy = 9999; g_mode = M_TOUCH; LOG(LV_INFO, L"Touch test opened"); break;
        case T_KEYS: g_nkeys = 0; g_mode = M_KEYS; LOG(LV_INFO, L"Keys test opened"); break;
        case T_TONE: start_job(L"Speaker test", job_tone, 0); break;
        case T_MIC: start_job(L"Microphone test", job_mic, 0); break;
        case T_COM: start_job(L"Serial port check", job_com, 0); break;
        case T_SNIFF: start_job(L"Serial listen", job_sniff, 0); break;
        case T_VIDEO: start_job(L"Video input probe", job_video, 0); break;
        case T_STORAGE: start_job(L"SD speed test", job_storage, 0); break;
    }
    build_bar();
    redraw();
}
static void re_action(int a) {
    switch (a) {
        case R_WIN: g_re_view = 1; rebuild(0); g_scroll = 7 * LH; clamp_scroll(); break;
        case R_SNAP: start_snaps(1); break;
        case R_SERIES: start_snaps(12); break;
        case R_PROC: g_re_view = 2; g_re_sel = 0; rebuild(0); g_scroll = 7 * LH; clamp_scroll(); break;
        case R_REG: start_job(L"Registry dump", job_registry, 0); break;
        case R_CFG: start_job(L"Config export", job_configs, 0); break;
        case R_BT: start_job(L"Bluetooth memory", job_btmap, 0); break;
        case R_PACK:
            if (g_job_running) { LOG(LV_WARN, L"Still busy with \"%s\" - wait or press Stop", g_job_name); break; }
            g_pack_pending = 1; g_nshot = 0; g_pack_t0 = __imp_GetTickCount();
            LOG(LV_INFO, L"Full RE pack: 1 minute of screenshots first - open the car screens now");
            start_snaps(12);
            break;
    }
    build_bar();
}
static void tap_line(int i) {
    Line *l = &g_ln[i];
    WCHAR p[MAXP];
    g_sel = i;
    if (g_mode == M_PREVIEW) {                           /* program preview: "Save all resources" row */
        if (l->kind == K_BTN && l->data == R_RES) { wcpy(g_res_path, g_prev_path, MAXP); start_job(L"Save resources", job_extract_res, 0); build_bar(); }
        return;
    }
    switch (g_page) {
        case P_TESTS: if (l->kind == K_BTN) run_test(l->data); return;
        case P_RE:
            if (l->kind == K_BTN) re_action(l->data);
            else if (l->kind == K_PROC) { g_re_sel = (DWORD)l->data; wcpy(g_re_selname, l->t, 64); build_bar(); }
            return;
        case P_FILES:
            if (l->data == -1) { path_parent(g_cwd); rebuild(0); return; }
            if (l->kind == K_DIR) { path_join(p, g_cwd, l->t); wcpy(g_cwd, p, MAXP); rebuild(0); return; }
            if (l->kind == K_FILE || l->kind == K_IMG) { path_join(p, g_cwd, l->t); open_preview(p); }
            return;
        case P_IMAGES: if (l->kind == K_IMG) open_preview(img_path(l->data)); return;
        case P_IO:
            if (l->kind == K_DEV) { dev_detail(l->data, g_overlay, 3000); return; }
            if (l->kind == K_CAT) { cat_detail(l->data, g_overlay, 3000); return; }
            break;
    }
    if (l->kind == K_BTN || l->kind == K_HEAD) return;
    wcpy(g_overlay, l->t, 3000);
    if (l->t2) { wcat(g_overlay, L"\n\n", 3000); wcat(g_overlay, l->t2, 3000); }
}
static void bar_action(int id) {
    WCHAR p[MAXP];
    PROCESS_INFORMATION pi;
    if (id != B_REPLACE) g_confirm = 0;
    if (g_job_running && (id == B_PASTE || id == B_TOSD || id == B_REPLACE || id == B_SCAN || id == B_EXPORT || id == B_EXPAPP)) {
        LOG(LV_WARN, L"Busy with \"%s\" - wait or tap Stop", g_job_name);
        redraw();
        return;
    }
    switch (id) {
        case B_SUP: g_scroll -= list_h() - LH; clamp_scroll(); break;
        case B_SDN: g_scroll += list_h() - LH; clamp_scroll(); break;
        case B_REFRESH: if (g_page == P_IO) scan_devices(); rebuild(1); return;
        case B_SAVE: save_report(); break;
        case B_UP: path_parent(g_cwd); rebuild(0); return;
        case B_COPY:
            if (g_mode == M_PREVIEW) { wcpy(g_clip, g_prev_path, MAXP); g_clip_dir = 0; }
            else { wcpy(g_clip, g_cwd, MAXP); g_clip_dir = 1; }
            LOG(LV_INFO, L"Copied to clipboard: %s (go to a folder and tap Paste)", g_clip);
            break;
        case B_PASTE:
            wcpy(g_paste_dst, g_cwd, MAXP); g_paste_replace = 0;
            if (g_clip_dir && wstarts_i(g_cwd, g_clip)) { LOG(LV_ERR, L"Cannot paste a folder into itself"); break; }
            start_job(L"Paste", job_paste, 0);
            break;
        case B_TOSD:
            if (g_mode == M_PREVIEW) { wcpy(g_paste_dst, g_prev_path, MAXP); start_job(L"Export to SD", job_export_path, 0); }
            else { wcpy(g_paste_dst, g_cwd, MAXP); start_job(L"Export folder to SD", job_export_path, 1); }
            break;
        case B_REPLACE:
            if (!g_confirm) {
                g_confirm = 1;
                __imp_wsprintfW(g_overlay, L"Replace this file?\n\n%s\n\nwith\n\n%s\n\nThe original is copied to %s\\backup first. "
                                L"Tap Confirm! to do it.", g_prev_path, g_clip, g_outdir);
                break;
            }
            g_confirm = 0;
            wcpy(g_paste_dst, g_prev_path, MAXP);
            path_parent(g_paste_dst);
            g_paste_replace = 1;
            /* job_paste copies clip into dst folder under the clip's own name: use a temp clip with the target name */
            {
                WCHAR target[MAXP];
                wcpy(target, g_prev_path, MAXP);
                if (!wieq(wbase(g_clip), wbase(target))) {     /* different names: copy straight over the target */
                    WCHAR bak[MAXP];
                    export_dst(bak, L"backup", target);
                    g_copied = g_copyfail = 0;
                    if (copy_one(target, bak) && copy_one(g_clip, target)) LOG(LV_OK, L"Replaced %s (backup in %s)", target, bak);
                    else LOG(LV_ERR, L"Replace failed - see errors above");
                    if (g_prev_img) open_preview(target);
                    break;
                }
            }
            start_job(L"Replace file", job_paste, 0);
            break;
        case B_RUN:
            memset(&pi, 0, sizeof pi);
            if (__imp_CreateProcessW(g_prev_path, NULL, NULL, NULL, 0, 0, NULL, NULL, NULL, &pi)) {
                __imp_CloseHandle(pi.hThread); __imp_CloseHandle(pi.hProcess);
                LOG(LV_OK, L"Started %s - CE Probe hides; start CE Probe again to come back", g_prev_path);
                __imp_ShowWindow(g_hwnd, 0);
            } else LOGERR(L"Run program");
            break;
        case B_HEX: g_prev_hex = !g_prev_hex; rebuild(0); return;
        case B_BACK: close_preview(); return;
        case B_SCAN: start_job(L"Image scan", job_scan_images, 0); break;
        case B_EXPORT: start_job(L"Image export", job_export_images, 0); break;
        case B_EXPAPP:
            wcpy(g_exp_name, g_re_selname, 64);
            g_exp_pid = g_re_sel;
            start_job(L"App export", job_export_app, 0);
            break;
        case B_CLEAR:
            __imp_EnterCriticalSection(g_cs); g_log_count = 0; __imp_LeaveCriticalSection(g_cs);
            rebuild(0); return;
        case B_GPREV: if (g_gstep > 0) g_gstep--; rebuild(0); return;
        case B_GNEXT: if (g_gstep < G_COUNT - 1) g_gstep++; rebuild(0); return;
        case B_GRUN: guide_run(); if (g_hwnd) rebuild(1); return;
        case B_STOP: g_cancel = 1; LOG(LV_WARN, L"Stop requested"); break;
        case B_VIEW: g_grid = !g_grid; g_scroll = 0; LOG(LV_INFO, L"Images: %s view", g_grid ? L"grid" : L"list"); break;
        case B_MON: g_monitor = !g_monitor; LOG(LV_INFO, L"Monitor %s", g_monitor ? L"on" : L"off"); break;
    }
    (void)p;
    build_bar();
    redraw();
}
static void tap(int x, int y) {
    RECT r;
    int i;
    if (g_mode == M_TOUCH || g_mode == M_KEYS) {
        if (in_exit(x, y)) {
            if (g_mode == M_TOUCH && g_tn) { g_touch_ok = 1; LOG(LV_OK, L"Touch test: %d points, topmost touch at y = %d", g_tn, g_tminy); }
            else if (g_mode == M_KEYS && g_nkeys) { g_keys_ok = 1; LOG(LV_OK, L"Keys test: %d key events (details above in the Log)", g_nkeys); }
            else LOG(LV_INFO, L"Test closed");
            g_mode = M_LIST; rebuild(1);
        }
        return;
    }
    if (g_overlay[0]) { g_overlay[0] = 0; redraw(); return; }
    if (x < NAV_W) {
        if (y < HDR_H) return;                             /* top row is not interactive */
        i = (y - HDR_H) / ((g_sh - HDR_H) / P_COUNT);
        if (i >= P_COUNT) i = P_COUNT - 1;
        if (i == P_EXIT) { LOG(LV_INFO, L"CE Probe closed"); __imp_DestroyWindow(g_hwnd); return; }
        if (g_mode == M_PREVIEW) close_preview();
        g_page = i;
        g_mode = M_LIST;
        rebuild(0);
        return;
    }
    if (y >= g_sh - BAR_H) {
        for (i = 0; i < g_nbar; i++) {
            bar_rect(i, &r);
            if (x >= r.left && x < r.right && g_bar[i].on) { bar_action(g_bar[i].id); return; }
        }
        return;
    }
    if (grid_on() && y >= list_top()) {                  /* Images grid: tap a tile to preview it */
        int tw = grid_tw(), yy = y - list_top() + g_scroll - LH, xx = x - NAV_W - GGAP, col = xx / (tw + GGAP);
        if (yy >= 0 && xx >= 0 && yy % (tw + GGAP) < tw && xx % (tw + GGAP) < tw && col < GCOLS) {
            i = yy / (tw + GGAP) * GCOLS + col;
            if (i < g_nimg) open_preview(img_path(i));
        }
        return;
    }
    if (y >= list_top() && !(g_mode == M_PREVIEW && g_prev_img)) {
        i = (y - list_top() + g_scroll) / LH;
        if (i >= 0 && i < g_nl) { tap_line(i); redraw(); }
    }
}

/* ---------------- window procedure ---------------- */
static LRESULT wndproc(HANDLE hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    int x = (short)(lp & 0xFFFF), y = (short)((unsigned)lp >> 16);
    switch (msg) {
    case 0x0014: return 1;                                 /* WM_ERASEBKGND */
    case 0x000F: on_paint(hwnd); return 0;                 /* WM_PAINT */
    case 0x0201:                                           /* WM_LBUTTONDOWN */
        __imp_SetCapture(hwnd);
        g_down_x = x; g_down_y = y; g_down_scroll = g_scroll; g_dragging = 0;
        if (g_mode == M_TOUCH) {
            if (g_tn < 96) { g_tx[g_tn] = (short)x; g_ty[g_tn] = (short)y; g_tn++; } if (y < g_tminy) g_tminy = y;
            LOG(LV_INFO, L"Touch at %d, %d", x, y);
            redraw();
            return 0;
        }
        g_pressed_bar = -1;
        if (y >= g_sh - BAR_H && !g_overlay[0]) {
            RECT r;
            for (int i = 0; i < g_nbar; i++) { bar_rect(i, &r); if (x >= r.left && x < r.right && g_bar[i].on) g_pressed_bar = i; }
            redraw();
        } else if (x >= NAV_W && y >= list_top() && y < g_sh - BAR_H && !g_overlay[0]) {
            int i = (y - list_top() + g_scroll) / LH;
            if (i >= 0 && i < g_nl && g_ln[i].kind == K_BTN) { g_sel = i; g_pressing = 1; redraw(); }
        }
        return 0;
    case 0x0200:                                           /* WM_MOUSEMOVE */
        if (!(wp & 1)) return 0;
        if (g_mode == M_TOUCH) {
            if (g_tn < 96) { g_tx[g_tn] = (short)x; g_ty[g_tn] = (short)y; g_tn++; } if (y < g_tminy) g_tminy = y;
            else { memmove(g_tx, g_tx + 1, 95 * 2); memmove(g_ty, g_ty + 1, 95 * 2); g_tx[95] = (short)x; g_ty[95] = (short)y; }
            redraw();
            return 0;
        }
        if (g_down_x >= NAV_W && g_down_y >= list_top() && g_down_y < g_sh - BAR_H && !g_overlay[0]) {
            int dy = y - g_down_y;
            if (dy > 12 || dy < -12) { g_dragging = 1; g_pressing = 0; }
            if (g_dragging) { g_scroll = g_down_scroll - dy; clamp_scroll(); build_bar(); redraw(); }
        }
        return 0;
    case 0x0202:                                           /* WM_LBUTTONUP */
        __imp_ReleaseCapture();
        g_pressing = 0;
        g_pressed_bar = -1;
        if (g_mode == M_TOUCH && !in_exit(x, y)) return 0;
        if (!g_dragging) tap(x, y); else redraw();
        g_dragging = 0;
        return 0;
    case 0x0100: case 0x0104: case 0x0101: case 0x0105: { /* key down/up (incl. system keys) */
        WCHAR t[80];
        __imp_wsprintfW(t, L"%s  VK 0x%02X (%u)  scan %u", (msg == 0x0100 || msg == 0x0104) ? L"down" : L"up  ",
                        wp, wp, (unsigned)(lp >> 16) & 0xFF);
        if (msg == 0x0100 || msg == 0x0104) LOG(LV_INFO, L"Key %s", t);
        if (g_mode == M_KEYS) {
            if (g_nkeys == 12) { memmove(g_keys, g_keys + 1, sizeof g_keys[0] * 11); g_nkeys = 11; }
            wcpy(g_keys[g_nkeys++], t, 80);
            redraw();
        }
        return 0;
    }
    case WM_COMEBACK:                                      /* NAVI pressed again / the car app restarted GOCE.exe */
        if (g_snap_left > 0) {                             /* taking screenshots: the car app re-launches navi when its */
            if (!g_snap_relaunch++) LOG(LV_INFO, L"Re-launch ignored while taking screenshots");   /* empty navi screen shows */
            __imp_ShowWindow(g_hwnd, 0);
        } else show_window_again();
        return 0;
    case 0x0113:                                           /* WM_TIMER */
        if (wp == 1 && g_snap_left > 0) {                  /* hidden for screenshots: stay hidden even if the car app shows us */
            if (p_IsWindowVisible && p_IsWindowVisible(g_hwnd)) {
                if (!g_snap_reshown++) LOG(LV_INFO, L"Something showed CE Probe during screenshots - hidden again");
                __imp_ShowWindow(g_hwnd, 0);
            }
        } else if (wp == 1) {                               /* UI refresh */
            SYSTEMTIME st;
            __imp_GetLocalTime(&st);
            if (g_job_finished) { g_job_finished = 0; if (g_mode == M_LIST) rebuild(1); else redraw(); }
            else if (g_job_running) redraw();
            else if (g_page == P_LOG && g_mode == M_LIST && g_log_dirty) rebuild(1);
            else if (st.minute != g_last_minute) redraw();
            g_last_minute = st.minute;
        } else if (wp == 2) {                               /* monitor */
            if (g_monitor) monitor_tick();
        } else if (wp == 3) {                               /* screenshot series */
            snap_capture();
            if (--g_snap_left <= 0) {
                __imp_KillTimer(hwnd, 3);
                LOG(LV_OK, L"Screenshots done - files are in %s\\snaps", g_outdir);
                show_window_again();
                if (g_pack_pending) { g_pack_pending = 0; start_job(L"Full RE pack", job_re_pack, 0); }
            }
        } else if (wp == 4) {                               /* startup work, after the first paint */
            __imp_KillTimer(hwnd, 4);
            save_report();
            rebuild(0);
        }
        return 0;
    case 0x0002:                                           /* WM_DESTROY */
        g_hwnd = NULL;
        __imp_PostQuitMessage(0);
        return 0;
    }
    return __imp_DefWindowProcW(hwnd, msg, wp, lp);
}

/* ---------------- startup ---------------- */
static void choose_outdir(void) {
    WCHAR root[MAXP];
    int i;
    root[0] = '\\';
    for (i = 1; g_exe[i] && g_exe[i] != '\\' && i < MAXP - 1; i++) root[i] = g_exe[i];
    root[i] = 0;
    if (!g_exe[i]) wcpy(root, L"\\", MAXP);              /* exe in the root folder */
    if (root[1] && is_removable_name(root)) wcpy(g_outroot, root, MAXP);
    else {
        scan_volumes();
        g_outroot[0] = 0;
        for (i = 1; i < g_nvol; i++) if (is_removable_name(g_vol[i].name)) { wcpy(g_outroot, g_vol[i].name, MAXP); break; }
        if (!g_outroot[0]) wcpy(g_outroot, root[1] ? root : L"", MAXP);
    }
    path_join(g_outdir, g_outroot[0] ? g_outroot : L"\\", L"CEProbe");
}

__attribute__((section(".text.entry")))
int entry(HANDLE hInst, HANDLE hPrev, WCHAR *cmdline, int show) {
    WNDCLASSW wc;
    MSG m;
    HANDLE inst, other;
    WCHAR p[MAXP];
    (void)hPrev; (void)show;

    if (cmdline && wieq(cmdline, L"uninstall")) return 0;
    __imp_InitializeCriticalSection(g_cs);
    __imp_InitializeCriticalSection(g_gencs);
    resolve_apis();

    other = __imp_FindWindowW(L"CEProbeWnd", NULL);
    if (other) {                                           /* already running (maybe hidden): ask it to come back */
        if (p_PostMessageW && p_PostMessageW(other, WM_COMEBACK, 0, 0)) return 0;
        __imp_ShowWindow(other, 5);
        if (p_SetWindowPos) p_SetWindowPos(other, (HANDLE)-1, 0, 0, 0, 0, 0x43);
        __imp_SetForegroundWindow(other);
        return 0;
    }
    inst = __imp_GetModuleHandleW(NULL);
    if (!inst) inst = hInst;
    __imp_GetModuleFileNameW(inst, g_exe, MAXP);
    choose_outdir();
    make_dirs(g_outdir);
    path_join(p, g_outdir, L"log.txt");
    g_logf = fopen_w(p, 1);
    LOG(LV_INFO, L"===== CE Probe %s started from %s", VERSION, g_exe);
    LOG(g_logf != INVALID_HANDLE ? LV_OK : LV_ERR, L"Output folder: %s%s", g_outdir, g_logf != INVALID_HANDLE ? L"" : L" (NOT writable!)");
    scan_devices();
    scan_volumes();

    g_sw = __imp_GetSystemMetrics(0);
    g_sh = __imp_GetSystemMetrics(1);
    if (g_sw < 320) g_sw = 800;
    if (g_sh < 240) g_sh = 480;
    f_nav = mkfont(22, 700);
    f_title = mkfont(25, 700);
    f_text = mkfont(20, 400);
    f_bold = mkfont(20, 700);
    f_small = mkfont(16, 400);
    f_big = mkfont(34, 700);
    b_bg = __imp_CreateSolidBrush(C_BG);
    b_zebra = __imp_CreateSolidBrush(C_ZEBRA);
    b_text = __imp_CreateSolidBrush(C_TEXT);
    b_half = __imp_CreateSolidBrush(C_HALF);
    b_panel = __imp_CreateSolidBrush(C_PANEL);
    b_line = __imp_CreateSolidBrush(C_LINE);
    b_tile = __imp_CreateSolidBrush(C_TILE);
    b_button = __imp_CreateSolidBrush(C_BUTTON);
    b_press = __imp_CreateSolidBrush(C_PRESS);
    b_sel = __imp_CreateSolidBrush(C_SELBG);
    b_dir = __imp_CreateSolidBrush(C_DIRC);
    b_file = __imp_CreateSolidBrush(C_FILEC);
    b_img = __imp_CreateSolidBrush(C_IMGC);
    b_accent = __imp_CreateSolidBrush(C_ACCENT);

    add_line(K_DIM, L"Collecting system information...", NULL, 0);
    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = wndproc;
    wc.hInstance = inst;
    wc.lpszClassName = L"CEProbeWnd";
    __imp_RegisterClassW(&wc);
    g_hwnd = __imp_CreateWindowExW(0x8 /*TOPMOST*/, L"CEProbeWnd", L"CE Probe", 0x90000000u /*POPUP|VISIBLE*/,
                                   0, 0, g_sw, g_sh, NULL, NULL, inst, NULL);
    if (!g_hwnd) { LOGERR(L"CreateWindow"); return 1; }
    __imp_ShowWindow(g_hwnd, 5);
    __imp_UpdateWindow(g_hwnd);
    __imp_SetForegroundWindow(g_hwnd);
    __imp_SetTimer(g_hwnd, 1, 400, NULL);
    __imp_SetTimer(g_hwnd, 2, 2000, NULL);
    __imp_SetTimer(g_hwnd, 4, 150, NULL);

    while (__imp_GetMessageW(&m, NULL, 0, 0) > 0) {
        __imp_TranslateMessage(&m);
        __imp_DispatchMessageW(&m);
    }
    if (g_logf != INVALID_HANDLE) __imp_CloseHandle(g_logf);
    return 0;
}
