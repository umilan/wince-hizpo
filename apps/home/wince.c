/* Home: the Windows CE desktop and file explorer (experimental). Part of home.c (a single translation unit: it
   #includes every part in order).

   explorer.exe runs on the unit and owns a full-screen window (SysListView32 inside) behind the car UI [confirmed,
   CE Probe]; it shows for about a second when the car app switches. While NAVI has the car's own layer off (Home is
   visible), Home hides and brings that window to the front, like it does for programs on the SD card: no topmost, so
   the car's screens still come over it. File explorer: \Windows\fexplore.exe if the ROM has it, else explorer.exe
   started again with a folder (the CE shell opens a folder window then). Only windows are moved and programs started:
   nothing goes to the MCU or to drivers. Every step and every explorer window is written to log.txt.
   Back: NAVI (Home), MENU (the car). */
#define WX_MAXW 32
static DWORD g_wx_pid, g_wx_spid, g_wx_until;          /* explorer.exe, the program we started; waiting until */
static HANDLE g_wx_old[WX_MAXW];                       /* explorer windows before a start (to find the new one) */
static int g_wx_nold, g_wx_mode;                       /* 1: desktop, 2: file explorer */

static DWORD wx_explorer_pid(void) {
    DWORD pew[150];
    BYTE *pe = (BYTE *)pew;
    HANDLE s;
    DWORD pid = 0;
    if (!p_CreateToolhelp32Snapshot || !p_Process32First || !p_Process32Next) return 0;
    s = p_CreateToolhelp32Snapshot(0x40000002u /* SNAPPROCESS | SNAPNOHEAPS */, 0);
    if (s == INVALID_HANDLE || !s) return 0;
    memset(pe, 0, sizeof pew);
    pew[0] = 564;
    if (p_Process32First(s, pe)) {
        do {
            if (wieq((WCHAR *)(pe + 36), L"explorer.exe")) { pid = pew[2]; break; }
            pew[0] = 564;
        } while (p_Process32Next(s, pe));
    }
    if (p_CloseToolhelp32Snapshot) p_CloseToolhelp32Snapshot(s); else __imp_CloseHandle(s);
    return pid;
}
static int wx_windows(HANDLE *out, int max, int log) {  /* top-level windows of explorer.exe, in z order */
    HANDLE w;
    int n = 0, k, all;
    if ((!g_wx_pid && !g_wx_spid) || !p_GetWindowThreadProcessId) return 0;
    all = win_all();                                   /* EnumWindows: the desktop's child list misses most windows */
    for (k = 0; k < all && n < max; k++) {
        DWORD pid = 0;
        w = g_wl[k];
        p_GetWindowThreadProcessId(w, &pid);
        if (!pid || (pid != g_wx_pid && pid != g_wx_spid)) continue;
        out[n++] = w;
        if (log) {
            WCHAR c[48], t[48];
            RECT r;
            c[0] = t[0] = 0;
            memset(&r, 0, sizeof r);
            if (p_GetClassNameW) p_GetClassNameW(w, c, 48);
            if (p_GetWindowTextW) p_GetWindowTextW(w, t, 48);
            if (p_GetWindowRect) p_GetWindowRect(w, &r);
            LOG(LV_INFO, L"Window %x (pid %x): class \"%s\", title \"%s\", %d,%d-%d,%d, %s", (unsigned)w, (unsigned)pid, c, t,
                r.left, r.top, r.right, r.bottom, p_IsWindowVisible && p_IsWindowVisible(w) ? L"visible" : L"hidden");
        }
    }
    return n;
}
static HANDLE wx_desktop(HANDLE *w, int n) {           /* the desktop: its class, else the largest explorer window */
    HANDLE best = NULL;
    int i, area = 0;
    for (i = 0; i < n; i++) {
        WCHAR c[32];
        RECT r;
        c[0] = 0;
        if (p_GetClassNameW) p_GetClassNameW(w[i], c, 32);
        if (wieq(c, L"DesktopExplorerWindow")) return w[i];
        if (p_GetWindowRect && p_GetWindowRect(w[i], &r) && (r.right - r.left) * (r.bottom - r.top) > area) {
            area = (r.right - r.left) * (r.bottom - r.top);
            best = w[i];
        }
    }
    return best;
}
static void wx_front(HANDLE w, const WCHAR *what) {
    hide(0, 8000);                                     /* like starting a program: let it have the screen */
    __imp_ShowWindow(w, 5);
    if (p_SetWindowPos) p_SetWindowPos(w, NULL /* HWND_TOP */, 0, 0, 0, 0, 0x43 /* NOMOVE|NOSIZE|SHOWWINDOW */);
    __imp_SetForegroundWindow(w);
    LOG(LV_OK, L"%s: window %x to the front (foreground now %x)", what, (unsigned)w,
        p_GetForegroundWindow ? (unsigned)p_GetForegroundWindow() : 0u);
}
static int wx_start(const WCHAR *exe, WCHAR *args) {
    PROCESS_INFORMATION pi;
    memset(&pi, 0, sizeof pi);
    if (!__imp_CreateProcessW(exe, args, NULL, NULL, 0, 0, NULL, NULL, NULL, &pi)) {
        LOG(LV_WARN, L"Starting %s %s failed (error %u; 2 = not on the unit)", exe, args ? args : L"", __imp_GetLastError());
        return 0;
    }
    if (pi.hThread) __imp_CloseHandle(pi.hThread);
    if (pi.hProcess) __imp_CloseHandle(pi.hProcess);
    g_wx_spid = pi.pid;
    LOG(LV_OK, L"Started %s %s (pid %x)", exe, args ? args : L"", (unsigned)pi.pid);
    return 1;
}
static void wx_wait(int mode) {                        /* a window should come: wince_tick looks for it */
    g_wx_mode = mode;
    g_wx_until = __imp_GetTickCount() + 4000;
    say(mode == 1 ? L"Starting the Windows desktop..." : L"Starting the file explorer...");
}
static void wince_desktop(void) {
    HANDLE w[WX_MAXW], d;
    int n;
    LOG(LV_INFO, L"Windows desktop (experimental)");
    g_wx_pid = wx_explorer_pid();
    if (!g_wx_pid) {                                   /* not running: start the shell */
        LOG(LV_INFO, L"explorer.exe is not running");
        g_wx_spid = 0;
        g_wx_nold = 0;
        if (wx_start(L"\\Windows\\explorer.exe", NULL)) wx_wait(1);
        else say(L"No Windows desktop: explorer.exe is missing.");
        return;
    }
    n = wx_windows(w, WX_MAXW, 1);
    d = wx_desktop(w, n);
    if (!d) { say(L"explorer.exe runs but has no window."); return; }
    wx_front(d, L"Windows desktop");
}
static void wince_files(void) {
    static WCHAR root[] = L"\\";                       /* CreateProcess may write into the command line */
    static DWORD last;
    DWORD now = __imp_GetTickCount();
    if (g_wx_mode || (last && now - last < 15000)) {   /* Dec 21: three taps started three explorer.exe copies */
        say(L"The file explorer is starting: wait a moment.");
        return;
    }
    last = now;
    LOG(LV_INFO, L"File explorer (experimental)");
    g_wx_pid = wx_explorer_pid();
    g_wx_spid = 0;
    g_wx_nold = wx_windows(g_wx_old, WX_MAXW, 1);
    if (wx_start(L"\\Windows\\fexplore.exe", NULL) || wx_start(L"\\Windows\\explorer.exe", root)) { wx_wait(2); return; }
    say(L"No file explorer on this unit (fexplore.exe / explorer.exe).");
}
static void wince_tick(DWORD now) {                    /* WM_TIMER 1: bring the new window to the front */
    HANDLE w[WX_MAXW], pick = NULL;
    int n, i, j;
    if (!g_wx_mode) return;
    if (!g_wx_pid) g_wx_pid = wx_explorer_pid();
    n = wx_windows(w, WX_MAXW, 0);
    for (i = 0; i < n && !pick; i++) {                 /* the first explorer window that wasn't there before */
        for (j = 0; j < g_wx_nold && g_wx_old[j] != w[i]; j++) {}
        if (j == g_wx_nold && p_IsWindowVisible && p_IsWindowVisible(w[i])) pick = w[i];
    }
    if (g_wx_mode == 1 && !pick) pick = wx_desktop(w, n);
    if (pick) {
        wx_windows(w, WX_MAXW, 1);
        wx_front(pick, g_wx_mode == 1 ? L"Windows desktop" : L"File explorer");
        g_wx_mode = 0;
        return;
    }
    if ((int)(now - g_wx_until) >= 0) {
        LOG(LV_WARN, L"%s: no new window within 4 s (explorer.exe pid %x)", g_wx_mode == 1 ? L"Windows desktop" : L"File explorer", (unsigned)g_wx_pid);
        wx_windows(w, WX_MAXW, 1);
        say(g_wx_mode == 1 ? L"The Windows desktop did not come up (see log.txt)." : L"No file explorer window came up (see log.txt).");
        g_wx_mode = 0;
    }
}
