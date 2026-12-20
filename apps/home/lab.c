/* Home: Tools > Test guide > Window lab (Dec 19). Part of home.c (a single translation unit: it #includes every part in
   order). One car visit tries every idea for showing a program that is not ours (Total Commander) over the car:

   Dec 20 car run (v0.51): D lists 1 window of 21, E lists all (Total Commander's "CECMD", visible, with the started
   process id); v0.51 also took the car's MtkGps for the program (a "new" process, because D missed it): since v0.52
   only windows of the started process count and the car's windows are never moved (is_car_win, touch.c).
   Finding its window, five ways at once, every 100 ms (each logs the first time it sees a window of the started
   process):
     D  GetWindow(desktop, GW_CHILD) + GW_HWNDNEXT   (what v0.46-v0.50 used)
     H  GetWindow(Home's window, GW_HWNDFIRST) + GW_HWNDNEXT
     E  EnumWindows (if COREDLL has it)
     F  the foreground window
     N  FindWindowW with Total Commander's / XnView's usual class names
   Showing it, one way per trial (Home comes back after 12 s and asks Seen / Not seen):
     1  Home hides, the window goes topmost + foreground   (what our own apps do: they show)
     2  Home stays on screen, the window goes topmost + foreground above Home
     3  as 2, and Home also steps back (not topmost, bottom of the z order)
   Only our window and the program's window are moved; nothing goes to the car app, the MCU or drivers. Every finding,
   the full window lists (D and E) and the answers go to log.txt; the answers also to tests.txt. */
#define LAB_N 3
#define LAB_MS 12000
static const WCHAR *const LAB_WHAT[LAB_N] = {
    L"Home hides, the program goes on top",
    L"Home stays, the program goes on top of Home",
    L"Home stays but steps back, the program on top" };
static int g_lab_trial = -1, g_lab_ask = -1, g_lab_res[LAB_N];   /* g_lab: a trial runs; res 1 seen, 2 not */
static DWORD g_lab_t0, g_lab_lastfg;
static HANDLE g_lab_win;                                /* the window the trial shows */
static DWORD g_lab_seen;                                /* bit per method (D H E F N) that found a window */
static int g_lab_app = -2;                              /* g_reg index of the program (-1: none on the card) */

static int lab_app(void) {
    static const WCHAR *const pref[] = { L"cecmd.exe", L"xnpocket.exe", L"ITaskMgr.exe", L"FoxitReader.exe" };
    int i, k;
    if (g_lab_app != -2) return g_lab_app;
    g_lab_app = -1;
    for (k = 0; k < 4 && g_lab_app < 0; k++)
        for (i = 0; i < g_nreg; i++) if (wieq(wbase(g_reg[i].exe), pref[k])) { g_lab_app = i; break; }
    return g_lab_app;
}
static int lab_candidate(HANDLE w, DWORD *pidp) {      /* 1: a window of the program (started process or a new one) */
    DWORD pid = 0;
    if (!w || w == g_hwnd || !p_GetWindowThreadProcessId) return 0;
    p_GetWindowThreadProcessId(w, &pid);
    if (pidp) *pidp = pid;
    if (!pid) return 0;
    if (is_car_win(w)) return 0;                       /* v0.51 took the car's MtkGps for it: never again */
    return pid == g_ext_pid || pid == g_ext_spid;       /* Dec 20: the started id is right (Total Commander's CECMD) */
}
static void lab_found(int m, HANDLE w) {               /* a method saw a window of the program */
    static const WCHAR *const MN = L"DHEFN";
    WCHAR c[48], t[48];
    RECT r;
    DWORD pid = 0;
    int vis, top;
    if (!lab_candidate(w, &pid)) return;
    vis = p_IsWindowVisible && p_IsWindowVisible(w);
    top = p_GetWindowLongW && (p_GetWindowLongW(w, -20) & 8);
    if (!(g_lab_seen & (1u << m))) {
        g_lab_seen |= 1u << m;
        c[0] = t[0] = 0;
        memset(&r, 0, sizeof r);
        if (p_GetClassNameW) p_GetClassNameW(w, c, 48);
        if (p_GetWindowTextW) p_GetWindowTextW(w, t, 48);
        if (p_GetWindowRect) p_GetWindowRect(w, &r);
        LOG(LV_OK, L"Lab: method %c found window %x (pid %x%s) class \"%s\" title \"%s\" %d,%d-%d,%d %s%s, after %u ms",
            MN[m], (unsigned)w, (unsigned)pid, pid == g_ext_pid ? L", the started one" : L", process-list id", c, t,
            r.left, r.top, r.right, r.bottom, vis ? L"visible" : L"hidden", top ? L" topmost" : L"",
            (unsigned)(__imp_GetTickCount() - g_lab_t0));
    }
    if (vis && !top && !g_lab_win) {                 /* already topmost: the car's or ours, not it */
        g_lab_win = w; g_ext_win = w; g_ext_wpid = pid; }
}
static BOOL lab_enum_cb(HANDLE w, LPARAM log) {
    if (log) {
        WCHAR c[40];
        DWORD pid = 0;
        c[0] = 0;
        if (p_GetClassNameW) p_GetClassNameW(w, c, 40);
        if (p_GetWindowThreadProcessId) p_GetWindowThreadProcessId(w, &pid);
        LOG(LV_INFO, L"Lab E: %x pid %x \"%s\" %s", (unsigned)w, (unsigned)pid, c,
            p_IsWindowVisible && p_IsWindowVisible(w) ? L"visible" : L"hidden");
    } else lab_found(2, w);
    return 1;
}
static void lab_find(int log) {                        /* all five methods; log: also list every window (D and E) */
    static const WCHAR *const CLS[] = { L"CECMD", L"TTOTAL_CMD", L"TotalCommander", L"XnView", L"xnpocket", NULL };
    HANDLE w;
    int n = 0, k;
    if (p_GetWindow && p_GetDesktopWindow)
        for (w = p_GetWindow(p_GetDesktopWindow(), 5); w && n < 200; w = p_GetWindow(w, 2), n++) {
            lab_found(0, w);
            if (log && n < 50) {
                WCHAR c[40];
                DWORD pid = 0;
                c[0] = 0;
                if (p_GetClassNameW) p_GetClassNameW(w, c, 40);
                if (p_GetWindowThreadProcessId) p_GetWindowThreadProcessId(w, &pid);
                LOG(LV_INFO, L"Lab D: %x pid %x \"%s\" %s", (unsigned)w, (unsigned)pid, c,
                    p_IsWindowVisible && p_IsWindowVisible(w) ? L"visible" : L"hidden");
            }
        }
    if (log) LOG(LV_INFO, L"Lab D: %d windows", n);
    n = 0;
    if (p_GetWindow && g_hwnd)
        for (w = p_GetWindow(g_hwnd, 0 /* GW_HWNDFIRST */); w && n < 200; w = p_GetWindow(w, 2), n++) lab_found(1, w);
    if (log) LOG(LV_INFO, L"Lab H: %d windows", n);
    if (p_EnumWindows) p_EnumWindows(lab_enum_cb, log);
    else if (log) LOG(LV_INFO, L"Lab E: EnumWindows not in COREDLL");
    if (p_GetForegroundWindow) {
        w = p_GetForegroundWindow();
        if (w != (HANDLE)g_lab_lastfg) {
            WCHAR c[40];
            DWORD pid = 0;
            g_lab_lastfg = (DWORD)w;
            c[0] = 0;
            if (w && p_GetClassNameW) p_GetClassNameW(w, c, 40);
            if (w && p_GetWindowThreadProcessId) p_GetWindowThreadProcessId(w, &pid);
            LOG(LV_INFO, L"Lab F: foreground now %x pid %x \"%s\" (%u ms)", (unsigned)w, (unsigned)pid, c,
                (unsigned)(__imp_GetTickCount() - g_lab_t0));
        }
        lab_found(3, w);
    }
    for (k = 0; CLS[k]; k++) lab_found(4, __imp_FindWindowW(CLS[k], NULL));
}
static void lab_show(void) {                           /* put the program's window on top the trial's way */
    if (!g_lab_win || is_car_win(g_lab_win)) return;
    __imp_ShowWindow(g_lab_win, 5);
    if (g_lab_trial == 2 && p_SetWindowPos)            /* Home steps back */
        p_SetWindowPos(g_hwnd, (HANDLE)1 /* HWND_BOTTOM */, 0, 0, 0, 0, 0x13 /* NOMOVE|NOSIZE|NOACTIVATE */);
    if (p_SetWindowPos) p_SetWindowPos(g_lab_win, (HANDLE)-1, 0, 0, 0, 0, 0x43);
    __imp_SetForegroundWindow(g_lab_win);
}
static void lab_start(void) {                          /* Run: the next trial */
    int a = lab_app(), k;
    if (a < 0) { say(L"Window lab: Total Commander / XnView / Task manager is not in \\SDMMC\\Apps."); return; }
    for (k = 0; k < LAB_N && g_lab_res[k]; k++) {}
    if (k == LAB_N) { for (k = 0; k < LAB_N; k++) g_lab_res[k] = 0; k = 0; }
    g_lab_trial = k; g_lab_ask = -1;
    g_shown_at = __imp_GetTickCount() - 10000;          /* no "taking the front back" grace while the lab runs */
    g_lab = 1; g_lab_t0 = __imp_GetTickCount(); g_lab_seen = 0; g_lab_win = NULL; g_lab_lastfg = 0;
    LOG(LV_INFO, L"Lab: trial %d of %d: %s (%s)", k + 1, LAB_N, LAB_WHAT[k], g_reg[a].name);
    if (!ext_alive() && !(g_ext_pid && wieq(g_ext_exe, g_reg[a].exe) && ext_snap_pid(g_reg[a].exe))) {
                                                        /* start the program once; later trials reuse it (or its window) */
        PROCESS_INFORMATION pi;
        memset(&pi, 0, sizeof pi);
        if (!__imp_CreateProcessW(g_reg[a].exe, NULL, NULL, NULL, 0, 0, NULL, NULL, NULL, &pi)) {
            WCHAR t[160];
            __imp_wsprintfW(t, L"Window lab: could not start %s (error %u)", g_reg[a].name, __imp_GetLastError());
            say(t);
            g_lab = 0; g_lab_trial = -1;
            return;
        }
        if (pi.hThread) __imp_CloseHandle(pi.hThread);
        if (pi.hProcess) __imp_CloseHandle(pi.hProcess);
        g_ext_pid = pi.pid; g_ext_spid = 0; g_ext_win = NULL; g_ext_top = 0;
        wcpy(g_ext_exe, g_reg[a].exe, MAXP);
        LOG(LV_OK, L"Lab: started %s, pid %x", g_reg[a].exe, (unsigned)pi.pid);
    } else {
        if (ext_alive()) g_lab_win = g_ext_win;
        LOG(LV_INFO, L"Lab: %s is still running (pid %x), window %x", g_reg[a].name, (unsigned)g_ext_pid, (unsigned)g_lab_win);
    }
    if (k == 0) hide(0, LAB_MS + 2000);
    lab_show();
}
static void lab_end(void) {                            /* 12 s up: the program back to normal, Home back, ask */
    g_lab = 0;
    if (!g_ext_spid) g_ext_spid = ext_snap_pid(g_ext_exe);
    lab_find(1);                                       /* the full window lists, once per trial */
    LOG(g_lab_seen ? LV_OK : LV_WARN, L"Lab: trial %d ended; methods that found it: %s%s%s%s%s%s; process-list id %x",
        g_lab_trial + 1, g_lab_seen & 1 ? L"D " : L"", g_lab_seen & 2 ? L"H " : L"", g_lab_seen & 4 ? L"E " : L"",
        g_lab_seen & 8 ? L"F " : L"", g_lab_seen & 16 ? L"N " : L"", g_lab_seen ? L"" : L"none", (unsigned)g_ext_spid);
    if (g_lab_win && !is_car_win(g_lab_win) && p_SetWindowPos)
        p_SetWindowPos(g_lab_win, (HANDLE)-2, 0, 0, 0, 0, 0x13);   /* not topmost: under the car's layer it would take taps */
    g_ext_top = 0;
    g_lab_ask = g_lab_trial;
    g_page = PG_LAB;
    g_away_until = 0;                                  /* else the timer hides Home again (it was told to stay away) */
    show_again();
}
static void lab_tick(DWORD now) {                      /* 100 ms, also while Home is hidden */
    if (!g_lab) return;
    lab_find(0);
    if (g_lab_win) {
        HANDLE fg = p_GetForegroundWindow ? p_GetForegroundWindow() : NULL;
        if (fg != g_lab_win && now - g_lab_t0 < LAB_MS - 500) {
            static DWORD last;
            if (now - last > 1500) { last = now; lab_show(); }   /* something took the front: once per 1.5 s, not a fight */
        }
    }
    if (now - g_lab_t0 >= LAB_MS) lab_end();
}
static void lab_answer(int seen) {
    WCHAR p[MAXP], t[300];
    SYSTEMTIME st;
    HANDLE h;
    if (g_lab_ask < 0) return;
    g_lab_res[g_lab_ask] = seen ? 1 : 2;
    __imp_GetLocalTime(&st);
    __imp_wsprintfW(t, L"%04d-%02d-%02d %02d:%02d  Home %s  Window lab trial %d (%s): %s, found by %s%s%s%s%s",
                    st.year, st.month, st.day, st.hour, st.minute, VERSION, g_lab_ask + 1, LAB_WHAT[g_lab_ask],
                    seen ? L"SEEN" : L"NOT SEEN", g_lab_seen & 1 ? L"D" : L"", g_lab_seen & 2 ? L"H" : L"",
                    g_lab_seen & 4 ? L"E" : L"", g_lab_seen & 8 ? L"F" : L"", g_lab_seen & 16 ? L"N" : L"");
    wcpy(p, g_dir, MAXP); wcat(p, L"\\tests.txt", MAXP);
    h = fopen_w(p, 1);
    if (h != INVALID_HANDLE) { fputln(h, t); __imp_CloseHandle(h); }
    LOG(seen ? LV_OK : LV_WARN, L"Lab: trial %d: %s", g_lab_ask + 1, seen ? L"SEEN" : L"NOT SEEN");
    g_lab_ask = -1;
}
static void paint_lab(HANDLE dc) {
    WCHAR t[200];
    int i, y = HDR_H + 4, a = lab_app();
    header(dc, L"Window lab");
    __imp_wsprintfW(t, L"Program: %s", a >= 0 ? g_reg[a].name : L"none found in \\SDMMC\\Apps");
    text(dc, t, 22, y, g_sw - 22, y + 30, f_mtab, T->accent, DT_ONE);
    y += 36;
    for (i = 0; i < LAB_N; i++, y += 34) {
        __imp_wsprintfW(t, L"%d.  %s", i + 1, LAB_WHAT[i]);
        text(dc, t, 22, y, g_sw - 170, y + 30, f_mtab, T->text, DT_ONE);
        if (g_lab_res[i]) text(dc, g_lab_res[i] == 1 ? L"SEEN" : L"NOT SEEN", g_sw - 170, y, g_sw - 22, y + 30, f_mtab,
                               g_lab_res[i] == 1 ? RGBc(60, 200, 90) : RGBc(235, 60, 60), DT_R);
    }
    y += 6;
    if (g_lab_ask >= 0) __imp_wsprintfW(t, L"Trial %d: did you see %s on the screen?", g_lab_ask + 1, a >= 0 ? g_reg[a].name : L"it");
    else wcpy(t, L"Run: the program shows for 12 s, then Home is back here.", 200);
    text(dc, t, 22, y, g_sw - 22, y + 30, f_mtab, g_lab_ask >= 0 ? T->accent : T->light, DT_ONE);
    {
        static const WCHAR *const LA[] = { L"Tools", L"Not seen", L"Seen" };
        static const int IA[] = { A_TOOLS, A_LNO, A_LYES };
        static const WCHAR *const LR[] = { L"Tools", L"Run trial" };
        static const int IR[] = { A_TOOLS, A_LRUN };
        if (g_lab_ask >= 0) bar(dc, 3, LA, IA, 2);
        else bar(dc, 2, LR, IR, 1);
    }
}
static void lab_action(int id) {
    switch (id) {
    case A_LAB: g_page = PG_LAB; break;
    case A_LRUN: lab_start(); break;
    case A_LYES: lab_answer(1); break;
    case A_LNO: lab_answer(0); break;
    }
}
