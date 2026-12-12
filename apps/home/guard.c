/* Home: start guard and log size. Part of home.c (a single translation unit: it #includes every part in order).

   Each start of the main copy counts up in Home\starts.txt; once Home has run for 15 s (or ends normally) the count
   goes back to 0. When the last two starts both died before that and Home\GOCE_prev.exe exists (the previous build,
   copied there when GOCE.exe is replaced), this copy starts GOCE_prev.exe instead and stays alive like a second NAVI
   copy. GOCE_prev.exe itself never counts and never falls back. A build that cannot load at all (a missing COREDLL
   import) runs none of this code: the car then shows its black navi screen, and the card has to go back to the Mac. */
#define GUARD_OK_MS 15000
#define LOG_MAX (256 * 1024)                           /* log.txt over this at start: kept as log_old.txt, new log.txt */
static DWORD g_start_t;
static int g_start_ok;

static int starts_read(void) {
    WCHAR p[MAXP];
    BYTE b[8];
    HANDLE h;
    int n = 0, got, i;
    path_join(p, g_dir, L"starts.txt");
    h = fopen_r(p);
    if (h == INVALID_HANDLE) return 0;
    got = read_at(h, 0, b, sizeof b);
    __imp_CloseHandle(h);
    for (i = 0; i < got && b[i] >= '0' && b[i] <= '9'; i++) n = n * 10 + (b[i] - '0');
    return n;
}
static void starts_write(int n) {
    WCHAR p[MAXP], t[16];
    HANDLE h;
    path_join(p, g_dir, L"starts.txt");
    h = fopen_w(p, 0);
    if (h == INVALID_HANDLE) return;
    __imp_wsprintfW(t, L"%d\r\n", n);
    fput(h, t);
    __imp_CloseHandle(h);
}
static void start_ok_tick(DWORD now) {                 /* WM_TIMER 1: this start counts as good after 15 s */
    if (g_start_ok || now - g_start_t < GUARD_OK_MS) return;
    g_start_ok = 1;
    starts_write(0);
}
static int is_fallback_copy(void) {                    /* running as Home\GOCE_prev.exe */
    const WCHAR *f = g_exe, *s;
    for (s = g_exe; *s; s++) if (*s == '\\') f = s + 1;
    return wieq(f, L"GOCE_prev.exe");
}
static int start_guard(void) {                         /* 1: GOCE_prev.exe was started in our place */
    WCHAR p[MAXP];
    int n;
    g_start_t = __imp_GetTickCount();
    if (is_fallback_copy()) {
        g_start_ok = 1;
        LOG(LV_WARN, L"This is the previous build (GOCE_prev.exe): GOCE.exe failed to start twice");
        return 0;
    }
    n = starts_read();
    if (n >= 2) {
        path_join(p, g_dir, L"GOCE_prev.exe");
        if (__imp_GetFileAttributesW(p) != 0xFFFFFFFFu) {
            PROCESS_INFORMATION pi;
            LOG(LV_ERR, L"The last %d starts ended within 15 s: starting %s instead", n, p);
            starts_write(0);                           /* the next start (after a reboot) tries the new build again */
            memset(&pi, 0, sizeof pi);
            if (__imp_CreateProcessW(p, NULL, NULL, NULL, 0, 0, NULL, NULL, NULL, &pi)) {
                if (pi.hThread) __imp_CloseHandle(pi.hThread);
                if (pi.hProcess) __imp_CloseHandle(pi.hProcess);
                return 1;
            }
            LOGERR(L"Starting GOCE_prev.exe");
        } else LOG(LV_WARN, L"The last %d starts ended within 15 s (no Home\\GOCE_prev.exe to fall back to)", n);
    }
    starts_write(n + 1);
    return 0;
}
static void open_log(void) {                           /* Home\log.txt, appended; moved to log_old.txt when large */
    WCHAR p[MAXP], o[MAXP];
    HANDLE h;
    DWORD size = 0;
    path_join(p, g_dir, L"log.txt");
    h = fopen_r(p);
    if (h != INVALID_HANDLE) { size = __imp_GetFileSize(h, NULL); __imp_CloseHandle(h); }
    if (size != 0xFFFFFFFFu && size > LOG_MAX) {
        path_join(o, g_dir, L"log_old.txt");
        if (__imp_CopyFileW(p, o, 0)) { g_logf = fopen_w(p, 0); return; }
    }
    g_logf = fopen_w(p, 1);
}
